// Project NT: costo del mercato a distanza ("teletrasporto virtuale", deciso da Simone il 05/12/2026).
//
// Chi compra dal catalogo da un negozio su un'altra mappa (o vende a un buying store lontano) paga quanto costerebbe
// andarci: il percorso piu' economico fra
//  - i warp caricati (NPC "warp"): projectnt_mercato_fee_mappa zeny per ogni mappa attraversata;
//  - i viaggi di db/import/projectnt_viaggi.txt (Kafra, navi, NPC che portano nei dungeon), scritto da
//    tools/projectnt/viaggi_mercato.py: costo = il loro prezzo (almeno fee_mappa).
// Le mappe senza percorso costano projectnt_mercato_fee_max. Sulla stessa mappa: niente.
// Usato solo da projectnt_mercato.cpp.
#pragma once

#include <algorithm>
#include <climits>
#include <cstdio>
#include <functional>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>

#include "common/showmsg.hpp"
#include "map/battle.hpp"
#include "map/map.hpp"
#include "map/npc.hpp"

namespace projectnt::viaggi {

static const char* FILE_VIAGGI = "db/import/projectnt_viaggi.txt";

struct s_arco {
	int16 a;
	int32 zeny;            // prezzo del viaggio (0 = warp o NPC gratis: costa fee_mappa)
	std::string etichetta; // "" = a piedi (warp o NPC gratis), "Kafra", "NPC" (nave, guida...)
};

// Un tratto del percorso, per il tooltip della conferma: piu' mappe a piedi di fila diventano un tratto solo.
struct s_tratto {
	int16 da, a;
	int32 costo;
	uint16 mappe;          // mappe attraversate (tratti a piedi), 0 per i viaggi
	std::string etichetta; // "" a piedi, "Kafra", "NPC"; "?" = nessun percorso (costo fisso)
};

struct s_cammini {
	std::vector<int32> dist;
	std::vector<int32> prima; // mappa precedente
	std::vector<int32> arco;  // indice dell'arco usato in archi[prima]
};

struct s_dati {
	bool pronto = false;
	int32 fee = -1; // fee_mappa con cui e' stata riempita la cache
	std::vector<std::vector<s_arco>> archi;
	std::unordered_map<int16, s_cammini> cache;
};

static s_dati& dati() {
	static s_dati d;
	return d;
}

// Da rifare dopo @reloadscript (warp cambiati).
static void azzera() {
	dati() = s_dati();
}

static int32 costo_arco(const s_arco& a) {
	return std::max(a.zeny, battle_config.projectnt_mercato_fee_mappa);
}

static void aggiungi(int16 da, int16 a, int32 zeny, const std::string& etichetta) {
	auto& v = dati().archi[da];
	for (s_arco& x : v)
		if (x.a == a) {
			if (zeny < x.zeny || (zeny == x.zeny && etichetta.empty())) {
				x.zeny = zeny;
				x.etichetta = etichetta;
			}
			return;
		}
	v.push_back({ a, zeny, etichetta });
}

static void costruisci() {
	s_dati& d = dati();
	d.archi.assign(map_num, {});
	int32 warp = 0, viaggi = 0;
	for (int16 m = 0; m < map_num; m++) {
		map_data* md = map_getmapdata(m);
		if (md == nullptr)
			continue;
		for (int32 i = 0; i < md->npc_num; i++) {
			npc_data* nd = md->npc[i];
			if (nd == nullptr || nd->subtype != NPCTYPE_WARP)
				continue;
			int16 a = map_mapindex2mapid(nd->u.warp.mapindex);
			if (a >= 0 && a != m) {
				aggiungi(m, a, 0, "");
				warp++;
			}
		}
	}
	if (FILE* f = fopen(FILE_VIAGGI, "r"); f != nullptr) {
		char riga[256], da[MAP_NAME_LENGTH_EXT], a[MAP_NAME_LENGTH_EXT], et[32];
		int32 zeny;
		while (fgets(riga, sizeof(riga), f) != nullptr) {
			if (riga[0] == '/' || sscanf(riga, "%15[^,],%15[^,],%d,%31[^\r\n]", da, a, &zeny, et) != 4)
				continue;
			int16 m1 = map_mapname2mapid(da), m2 = map_mapname2mapid(a);
			if (m1 < 0 || m2 < 0 || m1 == m2)
				continue;
			// NPC gratis o piu' economico di una mappa: come un warp (si unisce ai tratti a piedi)
			std::string e = et;
			if (e == "NPC" && zeny <= battle_config.projectnt_mercato_fee_mappa)
				e = "";
			aggiungi(m1, m2, zeny, e);
			viaggi++;
		}
		fclose(f);
	} else
		ShowWarning("Project NT: manca %s (tools/projectnt/viaggi_mercato.py): il costo a distanza conta solo i warp.\n", FILE_VIAGGI);
	d.pronto = true;
	d.fee = battle_config.projectnt_mercato_fee_mappa;
	ShowInfo("Project NT: viaggi del mercato pronti (%d warp, %d viaggi a pagamento o NPC).\n", warp, viaggi);
}

static const s_cammini& cammini(int16 da) {
	s_dati& d = dati();
	if (!d.pronto)
		costruisci();
	if (d.fee != battle_config.projectnt_mercato_fee_mappa) { // @reloadbattleconf
		d.cache.clear();
		d.fee = battle_config.projectnt_mercato_fee_mappa;
	}
	if (auto c = d.cache.find(da); c != d.cache.end())
		return c->second;
	s_cammini& c = d.cache[da];
	size_t n = d.archi.size();
	c.dist.assign(n, INT_MAX);
	c.prima.assign(n, -1);
	c.arco.assign(n, -1);
	using t_coda = std::pair<int32, int16>;
	std::priority_queue<t_coda, std::vector<t_coda>, std::greater<t_coda>> coda;
	c.dist[da] = 0;
	coda.push({ 0, da });
	while (!coda.empty()) {
		auto [dist, m] = coda.top();
		coda.pop();
		if (dist > c.dist[m])
			continue;
		const auto& v = d.archi[m];
		for (size_t i = 0; i < v.size(); i++) {
			int32 nd = dist + costo_arco(v[i]);
			if (nd < c.dist[v[i].a]) {
				c.dist[v[i].a] = nd;
				c.prima[v[i].a] = m;
				c.arco[v[i].a] = static_cast<int32>(i);
				coda.push({ nd, v[i].a });
			}
		}
	}
	return c;
}

static bool valida(int16 m) {
	return m >= 0 && m < map_num;
}

// Costo del viaggio da una mappa all'altra (0 sulla stessa mappa).
static int32 costo(int16 da, int16 a) {
	if (da == a)
		return 0;
	if (!valida(da) || !valida(a))
		return battle_config.projectnt_mercato_fee_max;
	const s_cammini& c = cammini(da);
	return c.dist[a] == INT_MAX ? battle_config.projectnt_mercato_fee_max : c.dist[a];
}

// Il percorso, a tratti (vuoto sulla stessa mappa).
static std::vector<s_tratto> percorso(int16 da, int16 a) {
	std::vector<s_tratto> out;
	if (da == a)
		return out;
	if (!valida(da) || !valida(a) || cammini(da).dist[a] == INT_MAX) {
		out.push_back({ da, a, battle_config.projectnt_mercato_fee_max, 0, "?" });
		return out;
	}
	const s_cammini& c = cammini(da);
	std::vector<s_tratto> passi;
	for (int16 m = a; m != da; m = static_cast<int16>(c.prima[m])) {
		const s_arco& x = dati().archi[c.prima[m]][c.arco[m]];
		passi.push_back({ static_cast<int16>(c.prima[m]), m, costo_arco(x), static_cast<uint16>(x.etichetta.empty() ? 1 : 0), x.etichetta });
	}
	std::reverse(passi.begin(), passi.end());
	for (const s_tratto& p : passi) {
		if (!out.empty() && p.etichetta.empty() && out.back().etichetta.empty()) {
			out.back().a = p.a;
			out.back().costo += p.costo;
			out.back().mappe += p.mappe;
		} else
			out.push_back(p);
	}
	return out;
}

} // namespace projectnt::viaggi
