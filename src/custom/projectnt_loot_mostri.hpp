// Project NT: ricerca dei mostri della scheda Loot (gruppo E2): si cerca un mostro e si vedono i suoi drop, con Loot
// (Always loot) e Ignore (Never loot) accanto a ogni oggetto. La finestra e' della DLL (tools/projectnt/dll/loot_mostri.cpp);
// qui il server risponde alle sue due domande. Non dipende da projectnt_dll.hpp (che lo include e manda le risposte).
//
// Leggero (richiesta di Simone): niente lavoro periodico. La DLL chiede solo mentre si scrive (300 ms dopo l'ultimo tasto,
// almeno 2 lettere) e quando si sceglie un mostro; il server accetta al massimo una domanda ogni 100 ms per giocatore.
// L'elenco dei mostri cercabili si rifa' al massimo una volta al minuto (~2000 mostri, pochi microsecondi).
//
// Mostri cercabili: quelli che spawnano davvero su una mappa (mob_has_spawn, come @whereis) e quelli che questi
// evocano (NPC_SUMMONSLAVE / NPC_SUMMONMONSTER). Restano fuori i mostri delle quest, degli eventi e delle prove senza
// spawn. Due mostri con lo stesso nome e gli stessi drop si mostrano una volta sola; con drop diversi tutti e due, con
// la mappa dove spawnano di piu' (cosi' si capisce quale si sta guardando).
//
// Pacchetti (tipi in projectnt_dll.hpp):
//  CZ_LOOT_CERCA  <testo>.24B                        -> ZC_LOOT_MOSTRI <n>.B (<mob_id>.L <lv>.W <nome>.24B <mappa>.16B) * n
//  CZ_LOOT_MOSTRO <mob_id>.L                         -> ZC_LOOT_DROP   <mob_id>.L <lv>.W <hp>.L <razza>.B <elemento>.B
//     <livello elemento>.B <taglia>.B <boss>.B <nome>.24B <mappa>.16B <n>.B (<nameid>.L <probabilita'>.W <per l'autoloot>.W
//     <categoria>.B <mvp>.B) * n <sprite>.24B (minuscolo, vuoto = niente immagine)
//  probabilita' in centesimi di % con i rate del server (come @mobinfo); "per l'autoloot" = quella che confronta la soglia
//  (mob_item_drop: la base, o quella vera con autoloot_adjust). categoria = indice dei tipi della scheda (0 Healing ...
//  6 Ammo, 255 nessuno). mvp = 1 premio MVP (va sempre nell'inventario: niente Loot/Ignore).
#pragma once

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include <common/mapindex.hpp>
#include <common/timer.hpp>

#include "map/battle.hpp"
#include "map/itemdb.hpp"
#include "map/mob.hpp"
#include "map/pc.hpp"
#include "map/skill.hpp"

namespace projectnt::loot_mostri {

// Categoria della scheda Loot di un tipo di rAthena (= ordine di TIPI in projectnt_loot.hpp), 255 = nessuna
inline uint8 categoria(item_types t) {
	switch (t) {
		case IT_HEALING: return 0;
		case IT_USABLE: case IT_DELAYCONSUME: case IT_CASH: return 1;
		case IT_ETC: case IT_PETEGG: return 2;
		case IT_ARMOR: case IT_PETARMOR: case IT_SHADOWGEAR: return 3;
		case IT_WEAPON: return 4;
		case IT_CARD: return 5;
		case IT_AMMO: return 6;
		default: return 255;
	}
}

inline const std::vector<uint16>& cercabili() {
	static std::vector<uint16> v;
	static t_tick quando = 0;
	t_tick ora = gettick();
	if (!v.empty() && DIFF_TICK(ora, quando) < 60 * 1000)
		return v;
	quando = ora;
	v.clear();
	std::vector<bool> dentro(0x10000, false);
	auto metti = [&](int32 id) {
		if (id > 0 && id <= 0xFFFF && !dentro[id] && mob_db.find(static_cast<uint16>(id)) != nullptr) {
			dentro[id] = true;
			v.push_back(static_cast<uint16>(id));
		}
	};
	for (const auto& p : mob_db) {
		if (!mob_has_spawn(p.first))
			continue;
		metti(p.first);
		for (const auto& s : p.second->skill)
			if (s != nullptr && (s->skill_id == NPC_SUMMONSLAVE || s->skill_id == NPC_SUMMONMONSTER))
				for (int32 k = 0; k < 5; k++)
					metti(s->val[k]);
	}
	return v;
}

// Mappa dove spawna di piu' ("" = solo evocato)
inline std::string mappa(uint16 mob_id) {
	uint16 migliore = 0, qta = 0;
	for (const spawn_info& s : mob_get_spawns(mob_id))
		if (s.qty > qta) {
			qta = s.qty;
			migliore = s.mapindex;
		}
	return migliore != 0 ? mapindex_id2name(migliore) : "";
}

inline std::string minuscolo(std::string s) {
	for (char& c : s)
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
	return s;
}

inline bool stessi_drop(const s_mob_db& a, const s_mob_db& b) {
	auto uguali = [](const std::vector<std::shared_ptr<s_mob_drop>>& x, const std::vector<std::shared_ptr<s_mob_drop>>& y) {
		if (x.size() != y.size())
			return false;
		for (size_t i = 0; i < x.size(); i++)
			if (x[i]->nameid != y[i]->nameid || x[i]->rate != y[i]->rate)
				return false;
		return true;
	};
	return uguali(a.dropitem, b.dropitem) && uguali(a.mvpitem, b.mvpitem);
}

inline void scrivi(std::vector<char>& r, const void* d, size_t n) {
	const char* c = static_cast<const char*>(d);
	r.insert(r.end(), c, c + n);
}

inline void scrivi_testo(std::vector<char>& r, const std::string& t, size_t n) {
	size_t k = r.size();
	r.resize(k + n, 0);
	memcpy(r.data() + k, t.c_str(), std::min(t.size(), n - 1));
}

inline void cerca(const char* testo, std::vector<char>& r) {
	std::string q = minuscolo(testo);
	while (!q.empty() && q.back() == ' ')
		q.pop_back();
	struct Trovato {
		int punti;
		std::shared_ptr<s_mob_db> db;
	};
	std::vector<Trovato> t;
	if (q.size() >= 1) {
		bool numero = std::all_of(q.begin(), q.end(), [](char c) { return c >= '0' && c <= '9'; });
		for (uint16 id : cercabili()) {
			std::shared_ptr<s_mob_db> db = mob_db.find(id);
			std::string n = minuscolo(db->name);
			int punti = -1;
			if (numero && std::to_string(id) == q)
				punti = 0;
			else if (n == q)
				punti = 1;
			else if (n.compare(0, q.size(), q) == 0)
				punti = 2;
			else if (q.size() >= 2 && n.find(q) != std::string::npos)
				punti = 3;
			if (punti < 0)
				continue;
			// stesso nome e stessi drop di uno gia' trovato: uno solo (quello che spawna, se l'altro no)
			auto doppio = std::find_if(t.begin(), t.end(), [&](const Trovato& x) { return strcmpi(x.db->name.c_str(), db->name.c_str()) == 0 && stessi_drop(*x.db, *db); });
			if (doppio != t.end()) {
				if (!mob_has_spawn(doppio->db->id) && mob_has_spawn(id))
					doppio->db = db;
				continue;
			}
			t.push_back({ punti, db });
		}
	}
	std::sort(t.begin(), t.end(), [](const Trovato& a, const Trovato& b) {
		if (a.punti != b.punti)
			return a.punti < b.punti;
		if (a.db->lv != b.db->lv)
			return a.db->lv < b.db->lv;
		return a.db->name < b.db->name;
	});
	uint8 n = static_cast<uint8>(std::min<size_t>(t.size(), 8));
	scrivi(r, &n, 1);
	for (uint8 i = 0; i < n; i++) {
		uint32 id = t[i].db->id;
		uint16 lv = t[i].db->lv;
		scrivi(r, &id, 4);
		scrivi(r, &lv, 2);
		scrivi_testo(r, t[i].db->name, 24);
		scrivi_testo(r, mappa(static_cast<uint16>(id)), 16);
	}
}

inline bool drop(map_session_data& sd, uint32 mob_id, std::vector<char>& r) {
	std::shared_ptr<s_mob_db> db = mob_db.find(static_cast<uint16>(mob_id));
	if (mob_id == 0 || mob_id > 0xFFFF || db == nullptr)
		return false;
	const auto& c = cercabili();
	if (std::find(c.begin(), c.end(), static_cast<uint16>(mob_id)) == c.end())
		return false; // solo i mostri che si possono cercare
	uint16 lv = db->lv;
	uint32 hp = db->status.max_hp;
	uint8 razza = static_cast<uint8>(db->status.race), ele = static_cast<uint8>(db->status.def_ele), elv = static_cast<uint8>(db->status.ele_lv),
	      taglia = static_cast<uint8>(db->status.size), boss = static_cast<uint8>(db->get_bosstype());
	scrivi(r, &mob_id, 4);
	scrivi(r, &lv, 2);
	scrivi(r, &hp, 4);
	scrivi(r, &razza, 1);
	scrivi(r, &ele, 1);
	scrivi(r, &elv, 1);
	scrivi(r, &taglia, 1);
	scrivi(r, &boss, 1);
	scrivi_testo(r, db->name, 24);
	scrivi_testo(r, mappa(static_cast<uint16>(mob_id)), 16);
	size_t pos_n = r.size();
	uint8 n = 0;
	scrivi(r, &n, 1);
	auto riga = [&](t_itemid nameid, int32 prob, int32 per_loot, bool mvp) {
		if (n >= 40)
			return;
		uint32 id = nameid;
		uint16 p = static_cast<uint16>(std::min(std::max(prob, 0), 10000)), pl = static_cast<uint16>(std::min(std::max(per_loot, 0), 10000));
		uint8 cat = categoria(itemdb_type(nameid)), m = mvp ? 1 : 0;
		scrivi(r, &id, 4);
		scrivi(r, &p, 2);
		scrivi(r, &pl, 2);
		scrivi(r, &cat, 1);
		scrivi(r, &m, 1);
		n++;
	};
	for (const auto& e : db->dropitem) {
		if (e->nameid == 0 || e->rate < 1 || item_db.find(e->nameid) == nullptr)
			continue;
		int32 vera = mob_getdroprate(&sd, db, e->rate, 100); // come @mobinfo
		riga(e->nameid, vera, battle_config.autoloot_adjust ? vera : static_cast<int32>(e->rate), false);
	}
	if (db->get_bosstype() == BOSSTYPE_MVP) {
		float resto = 100.0f; // come @mobinfo: con 3 premi al 50% il secondo e' 25%, il terzo 12,5%
		for (const auto& e : db->mvpitem) {
			if (e->nameid == 0 || item_db.find(e->nameid) == nullptr)
				continue;
			float pct = static_cast<float>(e->rate) * resto / 10000.0f;
			if (battle_config.item_drop_mvp_mode == 0)
				resto -= pct;
			if (pct > 0)
				riga(e->nameid, static_cast<int32>(pct * 100 + 0.5f), 0, true);
		}
	}
	r[pos_n] = static_cast<char>(n);
	// Sprite per l'immagine della DLL (data\sprite\<mostri>\<nome>.spr): quello dell'aspetto (View) se e' un altro
	// mostro, niente se il mostro ha l'aspetto di un personaggio.
	std::string sprite;
	int32 vista = db->vd.look[LOOK_BASE];
	if (vista <= 0 || static_cast<uint32>(vista) == db->id)
		sprite = db->sprite;
	else if (std::shared_ptr<s_mob_db> v = mob_db.find(static_cast<uint16>(vista)); v != nullptr && vista <= 0xFFFF)
		sprite = v->sprite;
	scrivi_testo(r, minuscolo(sprite), 24);
	return true;
}

// Domanda della DLL: true = risposta in r con il tipo in tipo_risposta
inline bool rispondi(map_session_data& sd, uint16 tipo, const uint8* d, size_t len, uint16 tipo_cerca, uint16 tipo_mostro,
                     std::vector<char>& r) {
	static std::unordered_map<uint64, t_tick> ultima; // per personaggio e per tipo di domanda
	t_tick ora = gettick();
	t_tick& u = ultima[(static_cast<uint64>(sd.status.char_id) << 16) | tipo];
	if (u != 0 && DIFF_TICK(ora, u) < 100)
		return false;
	u = ora;
	if (tipo == tipo_cerca && len >= 24) {
		char testo[25] = {};
		memcpy(testo, d, 24);
		cerca(testo, r);
		return true;
	}
	if (tipo == tipo_mostro && len >= 4) {
		uint32 id;
		memcpy(&id, d, 4);
		return drop(sd, id, r);
	}
	return false;
}

} // namespace projectnt::loot_mostri
