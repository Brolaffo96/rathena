// Project NT: scheda "Beams" della finestra Project NT Settings (gruppo F di tools/projectnt/client/impostazioni_piano.md).
// Le voci le registra la DLL (tools/projectnt/dll/voci_beam.cpp); qui il server decide, PER OGNI GIOCATORE CHE GUARDA,
// la colonna di luce (beam) degli oggetti che cadono a terra. Vale anche per chi non ha la DLL (con i predefiniti).
//
// Il client mostra il beam solo dal pacchetto della caduta (0x0ADD, ZC_ITEM_FALL_ENTRY5: <mostra>.B <colore>.W), che
// rAthena manda solo per i drop dei mostri (non per quelli dei giocatori ne' per gli oggetti raccolti dai mostri).
// clif_dropflooritem lo costruisce una volta e clif_send_sub lo copia a ogni vicino: filtra() cambia la copia di chi
// guarda (una riga in clif.cpp, "Project NT: scheda Beams"). Un oggetto che entra nella vista dopo (0x009D) non ha mai
// il beam, come in rAthena e nel gioco ufficiale.
//
// Voci dell'account (#PNTI_<chiave>, si salva la differenza dal predefinito). Colore = indice di COLORI:
// 0 Off, 1 Blue, 2 Yellow, 3 Purple, 4 Green, 5 Red (i beam del client 2022; bianco e arancio non ci sono piu').
// - beam_on (1): tutti i beam; spento = nessun beam, nemmeno quelli fissi dell'item_db.
// - beam_rari (0) + beam_rari_soglia (10 = 0.10%, come rare_drop_announce): drop con probabilita' bassa all'uccisione
//   (la probabilita' vera, dopo i rate del server e degli Angry, in centesimi di %).
// - beam_monete (2), beam_costumi (0), beam_carte (5), beam_armi (3), beam_armature (3): per tipo. I predefiniti
//   rifanno i beam fissi di tools/projectnt/beam_drop.py (carte rosse, armi e armature viola, costumi senza).
// - Lista dell'account "beam_lista" (pnt_impostazioni_liste, max 100): valori "<id>:<colore>"; il colore 0 toglie
//   il beam a quell'oggetto. Pacchetti nostri (projectnt_dll.hpp): CZ_BEAM 40 -> ZC_BEAM 40, vedi rispondi().
// Ordine: beam_on, lista personale, drop rari, monete, costumi, carte, armi, armature, poi l'effetto dell'item_db
// (es. i frammenti delle carte, gialli da frammenti_carte.py).
//
// Cambiando una voce o la lista, gli oggetti a terra intorno (caduti da un mostro) si rimandano a quel giocatore col
// colore nuovo: tolti 20 ms dopo il cambio, rimandati 150 ms dopo (rifanno l'animazione della caduta).
#pragma once

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <common/showmsg.hpp>
#include <common/sql.hpp>
#include <common/timer.hpp>

#include "map/clif.hpp"
#include "map/itemdb.hpp"
#include "map/map.hpp"
#include "map/packets_struct.hpp"
#include "map/path.hpp"
#include "map/pc.hpp"

#include "projectnt_impostazioni.hpp"

namespace projectnt::beam {

inline constexpr const char* ACCESO = "beam_on";
inline constexpr const char* RARI = "beam_rari";
inline constexpr const char* SOGLIA = "beam_rari_soglia";
inline constexpr int32 SOGLIA_PREDEFINITA = 10; // 0.10%
inline constexpr const char* LISTA = "beam_lista";
inline constexpr size_t LISTA_MAX = 100; // = massimo in voci_beam.cpp

// Colori della scheda -> effetto di rAthena (PACKETVER >= 20200304)
inline constexpr e_item_drop_effect COLORI[] = { DROPEFFECT_NONE, DROPEFFECT_BLUE_PILLAR, DROPEFFECT_YELLOW_PILLAR,
                                                 DROPEFFECT_PURPLE_PILLAR, DROPEFFECT_GREEN_PILLAR, DROPEFFECT_RED_PILLAR };
inline constexpr int32 N_COLORI = static_cast<int32>(sizeof(COLORI) / sizeof(COLORI[0]));

struct Tipo {
	const char* chiave;
	int32 predefinito;
};
inline constexpr Tipo MONETE = { "beam_monete", 2 };
inline constexpr Tipo COSTUMI = { "beam_costumi", 0 };
inline constexpr Tipo CARTE = { "beam_carte", 5 };
inline constexpr Tipo ARMI = { "beam_armi", 3 };
inline constexpr Tipo ARMATURE = { "beam_armature", 3 };

// Monete degli eventi: ancora nessuna (07/12/2026). Quando il gruppo le crea, i loro id vanno qui.
inline const std::unordered_set<t_itemid>& monete_evento() {
	static const std::unordered_set<t_itemid> m = {};
	return m;
}

// --- Oggetti a terra caduti da un mostro ---------------------------------------------------------------------------
// id dell'oggetto a terra -> probabilita' del drop (0 = non si sa) e se il beam si puo' mostrare. Ogni oggetto nuovo
// passa da clif_dropflooritem e sovrascrive il suo id; le righe degli oggetti spariti si tolgono quando sono tante.
struct Caduto {
	t_itemid nameid = 0;
	int32 rate = 0;
	bool mostra = false;
	bool raccolto = false; // lo aveva mangiato un mostro (rAthena non gli da' il beam: qui si')
};

inline std::unordered_map<int32, Caduto>& caduti() {
	static std::unordered_map<int32, Caduto> c;
	return c;
}

inline int32& rate_in_corso() { // probabilita' del drop che sta cadendo (mob_process_drop_list)
	static int32 r = 0;
	return r;
}

inline bool& raccolto_in_corso() { // l'oggetto che cade lo aveva mangiato il mostro (mob_process_drop_list, loot)
	static bool r = false;
	return r;
}

// mob_process_drop_list: intorno a map_addflooritem, la probabilita' del drop e se il mostro l'aveva mangiato.
// Gli oggetti mangiati (Poring e altri mostri che raccolgono) rAthena li fa cadere senza beam; Simone (07/12/2026) li
// vuole col beam come prima: valgono la lista personale e i tipi (non Rare drops: la probabilita' non si sa).
struct Drop {
	int32 prima;
	bool prima_r;
	Drop(int32 rate, bool raccolto) : prima(rate_in_corso()), prima_r(raccolto_in_corso()) {
		rate_in_corso() = rate;
		raccolto_in_corso() = raccolto;
	}
	~Drop() {
		rate_in_corso() = prima;
		raccolto_in_corso() = prima_r;
	}
	Drop(const Drop&) = delete;
	Drop& operator=(const Drop&) = delete;
};

struct Invio;
inline Invio*& invio_in_corso() {
	static Invio* i = nullptr;
	return i;
}
inline map_session_data*& solo_per() { // rimando a un solo giocatore (rimanda_intorno)
	static map_session_data* s = nullptr;
	return s;
}

// clif_dropflooritem: intorno a clif_send, l'oggetto che cade
struct Invio {
	const flooritem_data& fitem;
	Caduto dati;
	Invio* prima;
	Invio(const flooritem_data& f, bool mostra) : fitem(f), prima(invio_in_corso()) {
		auto& c = caduti();
		if (solo_per() != nullptr) { // rimando: i dati sono quelli della caduta vera
			auto it = c.find(f.id);
			if (it != c.end())
				dati = it->second;
		} else {
			if (c.size() > 4096)
				for (auto it = c.begin(); it != c.end();) {
					block_list* bl = map_id2bl(it->first);
					it = bl == nullptr || bl->type != BL_ITEM ? c.erase(it) : std::next(it);
				}
			bool r = !mostra && raccolto_in_corso();
			dati = { f.item.nameid, mostra ? rate_in_corso() : 0, mostra || r, r };
			c[f.id] = dati;
		}
		invio_in_corso() = this;
	}
	~Invio() { invio_in_corso() = prima; }
	Invio(const Invio&) = delete;
	Invio& operator=(const Invio&) = delete;
};

// --- Lista personale ------------------------------------------------------------------------------------------------

inline bool leggi_valore(const std::string& v, t_itemid& id, int32& colore) {
	size_t p = v.find(':');
	if (p == std::string::npos)
		return false;
	id = static_cast<t_itemid>(strtoul(v.c_str(), nullptr, 10));
	colore = atoi(v.c_str() + p + 1);
	return id != 0 && colore >= 0 && colore < N_COLORI;
}

// account -> oggetto -> colore (rifatta dalla lista a ogni cambio)
inline std::unordered_map<uint32, std::unordered_map<t_itemid, uint8>>& memoria() {
	static std::unordered_map<uint32, std::unordered_map<t_itemid, uint8>> m;
	return m;
}

inline const std::unordered_map<t_itemid, uint8>& lista_mia(uint32 account_id) {
	auto& m = memoria();
	auto it = m.find(account_id);
	if (it != m.end())
		return it->second;
	auto& out = m[account_id];
	for (const std::string& v : impostazioni::lista(account_id, LISTA)) {
		t_itemid id;
		int32 c;
		if (leggi_valore(v, id, c))
			out[id] = static_cast<uint8>(c);
	}
	return out;
}

// --- Effetto per chi guarda -----------------------------------------------------------------------------------------

inline int32 colore(map_session_data& sd, const Tipo& t) {
	int32 c = impostazioni::leggi(sd, t.chiave, t.predefinito);
	return c >= 0 && c < N_COLORI ? c : t.predefinito;
}

// Colore (indice di COLORI) di questo drop per sd; -1 = quello che ha deciso rAthena (item_db)
inline int32 scelta(map_session_data& sd, const Caduto& d) {
	if (impostazioni::leggi(sd, ACCESO, 1) == 0)
		return 0;
	const auto& mia = lista_mia(sd.status.account_id);
	auto it = mia.find(d.nameid);
	if (it != mia.end())
		return it->second;
	int32 r = impostazioni::leggi(sd, RARI, 0);
	if (r > 0 && r < N_COLORI && d.rate > 0 && d.rate <= impostazioni::leggi(sd, SOGLIA, SOGLIA_PREDEFINITA))
		return r;
	std::shared_ptr<item_data> o = item_db.find(d.nameid);
	if (o == nullptr)
		return -1;
	if (monete_evento().count(d.nameid))
		return colore(sd, MONETE);
	if (o->type == IT_ARMOR && (o->equip & EQP_COSTUME))
		return colore(sd, COSTUMI);
	if (o->type == IT_CARD)
		return colore(sd, CARTE);
	if (o->type == IT_WEAPON)
		return colore(sd, ARMI);
	if (o->type == IT_ARMOR)
		return colore(sd, ARMATURE);
	return -1;
}

// clif_send_sub: copia del pacchetto per sd. false = non mandarlo (rimando per un altro giocatore)
inline bool filtra(map_session_data& sd, uint8* buf, int32 len) {
	Invio* in = invio_in_corso();
	if (in == nullptr || len != static_cast<int32>(sizeof(packet_dropflooritem)) || WBUFW(buf, 0) != dropflooritemType)
		return true;
	if (solo_per() != nullptr && solo_per() != &sd)
		return false;
	if (!in->dati.mostra || !sd.vars_ok)
		return true;
	int32 c = scelta(sd, in->dati);
	packet_dropflooritem* p = reinterpret_cast<packet_dropflooritem*>(buf);
	if (c < 0) {
		if (!in->dati.raccolto)
			return true;
		uint8 e = itemdb_dropeffect(in->dati.nameid); // rAthena non l'ha messo: l'effetto dell'item_db (frammenti...)
		p->showdropeffect = e > 0 ? 1 : 0;
		p->dropeffectmode = e > 0 ? static_cast<int16>(e - 1) : static_cast<int16>(DROPEFFECT_NONE);
		return true;
	}
	p->showdropeffect = c > 0 ? 1 : 0;
	p->dropeffectmode = c > 0 ? static_cast<int16>(COLORI[c] - 1) : static_cast<int16>(DROPEFFECT_NONE);
	return true;
}

// --- Rimando degli oggetti intorno dopo un cambio -------------------------------------------------------------------

// Due tempi (prova di Simone del 07/12/2026: togliere e rimandare subito lasciava a terra il beam vecchio, il client
// creava quello nuovo prima di aver cancellato il vecchio): 1) 0x00A1 a lui per gli oggetti da rifare; 2) poco
// dopo, 0x0ADD solo a lui per quelli ancora a terra e ancora vicini.
inline constexpr t_tick ATTESA_CAMBIO = 20;   // ms fra il cambio e la cancellazione (piu' cambi di fila = un rimando)
inline constexpr t_tick ATTESA_RIMANDO = 150; // ms fra la cancellazione e il rimando (1000 e 250 funzionano ma sembrava un despawn;
                                              // se il beam vecchio ricompare, alzare)

inline std::unordered_map<int32, std::vector<int32>>& da_rimandare() { // account -> oggetti tolti, da rimandare
	static std::unordered_map<int32, std::vector<int32>> m;
	return m;
}

inline bool da_rifare(const flooritem_data& f) {
	auto it = caduti().find(f.id);
	return it != caduti().end() && it->second.mostra && it->second.nameid == f.item.nameid;
}

inline int32 togli_sub(block_list* bl, va_list ap) {
	map_session_data* sd = va_arg(ap, map_session_data*);
	std::vector<int32>* tolti = va_arg(ap, std::vector<int32>*);
	flooritem_data* f = reinterpret_cast<flooritem_data*>(bl);
	if (!da_rifare(*f) || std::find(tolti->begin(), tolti->end(), f->id) != tolti->end())
		return 0;
	clif_clearflooritem(*f, sd);
	tolti->push_back(f->id);
	return 1;
}

inline std::unordered_set<int32>& in_attesa() { // account con un rimando gia' in programma
	static std::unordered_set<int32> s;
	return s;
}

inline TIMER_FUNC(rimanda_timer) {
	map_session_data* sd = map_id2sd(id);
	std::vector<int32> tolti;
	auto it = da_rimandare().find(id);
	if (it != da_rimandare().end()) {
		tolti.swap(it->second);
		da_rimandare().erase(it);
	}
	if (sd == nullptr || !sd->state.active || sd->m < 0)
		return 0;
	map_session_data* prima = solo_per();
	solo_per() = sd;
	for (int32 fid : tolti) {
		block_list* bl = map_id2bl(fid);
		if (bl == nullptr || bl->type != BL_ITEM || bl->m != sd->m || !check_distance_bl(sd, bl, AREA_SIZE))
			continue; // raccolto o lontano: per il client e' gia' sparito, come deve
		flooritem_data* f = reinterpret_cast<flooritem_data*>(bl);
		if (da_rifare(*f))
			clif_dropflooritem(f, true);
	}
	solo_per() = prima;
	return 0;
}

inline TIMER_FUNC(togli_timer) {
	in_attesa().erase(id);
	map_session_data* sd = map_id2sd(id);
	if (sd == nullptr || !sd->state.active || sd->m < 0)
		return 0;
	std::vector<int32>& tolti = da_rimandare()[id];
	bool gia = !tolti.empty(); // un rimando di prima non ancora fatto: si unisce a questo
	map_foreachinallrange(togli_sub, sd, AREA_SIZE, BL_ITEM, sd, &tolti);
	if (!tolti.empty() && !gia)
		add_timer(gettick() + ATTESA_RIMANDO, rimanda_timer, id, 0);
	return 0;
}

inline void rimanda_intorno(map_session_data& sd) {
	if (in_attesa().insert(sd.id).second)
		add_timer(gettick() + ATTESA_CAMBIO, togli_timer, sd.id, 0);
}

inline void al_cambio_voce(map_session_data& sd, const char*) {
	rimanda_intorno(sd);
}

inline const bool registrato = [] {
	for (const char* c : { ACCESO, RARI, SOGLIA, MONETE.chiave, COSTUMI.chiave, CARTE.chiave, ARMI.chiave, ARMATURE.chiave })
		impostazioni::al_cambio(c, al_cambio_voce);
	return true;
}();

// --- Pacchetti della lista (CZ_BEAM 40 -> ZC_BEAM 40) ---------------------------------------------------------------
// CZ_BEAM: <azione>.B <nameid>.L <colore>.B. Azione 0 = solo la lista, 1 = metti (o cambia il colore), 2 = togli,
// 3 = svuota. Risposta, sempre la lista intera: <n>.B (<nameid>.L <colore>.B) * n, nell'ordine di inserimento.
inline bool rispondi(map_session_data& sd, const void* dati, int32 n, std::vector<char>& out) {
	(void)registrato;
	if (n < 6)
		return false;
	const uint8* d = static_cast<const uint8*>(dati);
	uint8 azione = d[0];
	t_itemid nameid;
	memcpy(&nameid, d + 1, 4);
	int32 c = d[5];
	uint32 acc = sd.status.account_id;
	bool cambiata = false;
	if (azione >= 1 && azione <= 3 && impostazioni::liste_ok()) {
		const std::vector<std::string>& v = impostazioni::lista(acc, LISTA);
		std::string vecchio;
		for (const std::string& e : v) {
			t_itemid id;
			int32 k;
			if (leggi_valore(e, id, k) && id == nameid)
				vecchio = e;
		}
		std::string nuovo = std::to_string(nameid) + ":" + std::to_string(c);
		if (azione == 1 && c >= 0 && c < N_COLORI && item_db.find(nameid) != nullptr) {
			if (vecchio.empty()) {
				if (v.size() < LISTA_MAX)
					cambiata = impostazioni::cambia_lista(acc, 1, LISTA, nuovo);
			} else if (vecchio != nuovo) { // nuovo colore: stessa riga, stesso posto nella lista
				if (Sql_Query(mmysql_handle, "UPDATE `pnt_impostazioni_liste` SET `valore` = '%s' WHERE `account_id` = %u AND `chiave` = '%s' AND `valore` = '%s'",
					impostazioni::sql_testo(nuovo).c_str(), acc, LISTA, impostazioni::sql_testo(vecchio).c_str()) != SQL_SUCCESS)
					Sql_ShowDebug(mmysql_handle);
				else {
					auto& lv = const_cast<std::vector<std::string>&>(v);
					for (std::string& e : lv)
						if (e == vecchio)
							e = nuovo;
					cambiata = true;
				}
			}
		} else if (azione == 2 && !vecchio.empty())
			cambiata = impostazioni::cambia_lista(acc, 2, LISTA, vecchio);
		else if (azione == 3)
			cambiata = impostazioni::cambia_lista(acc, 3, LISTA, "");
	}
	if (cambiata) {
		memoria().erase(acc);
		rimanda_intorno(sd);
	}
	const std::vector<std::string>& v = impostazioni::lista(acc, LISTA);
	out.assign(1, 0);
	uint8 k = 0;
	for (const std::string& e : v) {
		t_itemid id;
		int32 col;
		if (k >= LISTA_MAX || !leggi_valore(e, id, col))
			continue;
		char r[5];
		memcpy(r, &id, 4);
		r[4] = static_cast<char>(col);
		out.insert(out.end(), r, r + 5);
		k++;
	}
	out[0] = static_cast<char>(k);
	return true;
}

} // namespace projectnt::beam
