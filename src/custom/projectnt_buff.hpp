// Project NT: opzioni "Effects" della finestra Project NT Settings (gruppo I di tools/projectnt/client/impostazioni_piano.md;
// voci nella DLL: tools/projectnt/dll/voci_buff.cpp). Chi guarda puo':
// - scegliere le skill di cui non vedere l'animazione ("Skill animations"): una tabella dell'account con qualsiasi skill
//   dei giocatori e la sua opacita'. 0% = animazione tolta dal server (qui). Fra 10% e 90% l'animazione arriva
//   normale: la trasparenza sara' della DLL (ricerca da fare). Il buff o il danno restano, l'icona dei buff pure;
// - non vedere la notte (lo schermo scuro): per rAthena la notte e' lo stato EFST_SKE mandato al giocatore
//   (pc_daynight_timer_sub in pc.cpp, LoadEndAck in clif.cpp). Con la voce accesa quel pacchetto non gli arriva.
//   Lo stato vero della skill SL_SKE non ha icona (db/pre-re/status.yml), quindi non si tocca altro.
//
// Pacchetti delle skill a 0%:
// - ZC_USE_SKILL (clif_skill_nodamage: buff, cure...): non si manda;
// - ZC_NOTIFY_GROUNDSKILL (clif_skill_poseffect, solo effetto a terra): non si manda;
// - ZC_NOTIFY_SKILL e ZC_NOTIFY_SKILL_POSITION (danni delle skill, es. Asura Strike): si mandano con la skill
//   MC_IDENTIFY al posto di quella vera, che non ha effetto ne' scritta sopra la testa: restano il colpo e i numeri
//   del danno, sparisce l'animazione della skill.
// "My character" = la skill la lancio io o arriva su di me; "Others" = tutte le altre.
// Restano (scelta): il cerchio del lancio (informazione di gioco) e le aree a terra (Storm Gust, trappole...: sono
// unita' sulla mappa, servono per giocare).
//
// Come funziona: come projectnt_giocatori.hpp. filtra() lavora sulla COPIA del pacchetto di chi guarda, subito prima
// dell'invio (clif_send_sub e clif_send SELF in clif.cpp, righe "Project NT: opzioni Effects"). Gli altri pacchetti
// escono alla prima riga (un confronto del tipo): niente costo per gli FPS ne' per il server.
// Voci dell'account (projectnt_impostazioni.hpp): #PNTI_anim_su_me, #PNTI_anim_su_altri, #PNTI_notte_spenta e la
// lista "anim_skill" (tabella pnt_impostazioni_liste) con elementi "<id skill>:<opacita'>", es. "29:0", "271:50".
// In memoria per account, ricalcolate solo quando cambia una voce.
#pragma once

#include <cstdlib>
#include <string>
#include <unordered_map>

#include <common/cbasetypes.hpp>

#include "map/clif.hpp"
#include "map/map.hpp"
#include "map/packets_struct.hpp"
#include "map/pc.hpp"
#include "map/skill.hpp"
#include "map/status.hpp"

#include "projectnt_impostazioni.hpp"

// clif.cpp (non e' in clif.hpp)
void clif_status_change_sub(const block_list* bl, int32 id, int32 type, int32 flag, t_tick tick, int32 val1, int32 val2, int32 val3, enum send_target target_type);

namespace projectnt::buff {

// Chiavi: UGUALI a voci_buff.cpp
inline constexpr const char* SU_ME = "anim_su_me";       // predefinito 1
inline constexpr const char* SU_ALTRI = "anim_su_altri"; // predefinito 1
inline constexpr const char* LISTA = "anim_skill";       // "<id>:<opacita'>"
inline constexpr const char* NOTTE = "notte_spenta";     // predefinito 0
inline constexpr uint16 SKILL_NEUTRA = MC_IDENTIFY;      // al posto delle skill nascoste nei pacchetti dei danni

struct s_opzioni {
	bool skill = false; // c'e' almeno una skill nascosta e "me" o "altri" acceso
	bool su_me = true, su_altri = true, notte = false;
	std::unordered_map<uint16, uint8> opacita; // solo quelle nella tabella
};

inline std::unordered_map<uint32, s_opzioni>& memoria() {
	static std::unordered_map<uint32, s_opzioni> m;
	return m;
}

inline s_opzioni calcola(map_session_data& sd) {
	s_opzioni o;
	o.su_me = impostazioni::leggi(sd, SU_ME, 1) != 0;
	o.su_altri = impostazioni::leggi(sd, SU_ALTRI, 1) != 0;
	o.notte = impostazioni::leggi(sd, NOTTE, 0) != 0;
	bool nascoste = false;
	for (const std::string& e : impostazioni::lista(sd.status.account_id, LISTA)) {
		size_t p = e.find(':');
		int32 id = atoi(e.c_str()), op = p == std::string::npos ? 0 : atoi(e.c_str() + p + 1);
		if (id <= 0 || id > UINT16_MAX)
			continue;
		o.opacita[static_cast<uint16>(id)] = static_cast<uint8>(std::min(std::max(op, 0), 100));
		nascoste |= op <= 0;
	}
	o.skill = nascoste && (o.su_me || o.su_altri);
	return o;
}

inline const s_opzioni* opzioni(const map_session_data& chi) {
	if (!chi.vars_ok)
		return nullptr; // variabili dell'account non ancora arrivate: tutto normale (non si ricorda)
	auto it = memoria().find(chi.status.account_id);
	if (it == memoria().end())
		it = memoria().emplace(chi.status.account_id, calcola(const_cast<map_session_data&>(chi))).first;
	return &it->second;
}

// Animazione da togliere per chi guarda?
inline bool nascosta(const map_session_data& chi, const s_opzioni& o, uint16 skill, uint32 src, uint32 bersaglio) {
	auto it = o.opacita.find(skill);
	if (it == o.opacita.end() || it->second > 0)
		return false;
	return (src == chi.id || bersaglio == chi.id) ? o.su_me : o.su_altri;
}

inline bool& lascia_passare() { // true mentre cambiata() rimanda la notte: il pacchetto non va filtrato
	static bool p = false;
	return p;
}

// --- Filtro dei pacchetti ------------------------------------------------------------------------------------------

// Chiamata con la copia del pacchetto per chi guarda, prima dell'invio. false = non mandarlo a lui.
inline bool filtra(const map_session_data& chi, uint8* buf, int32 len) {
	if (len < 8)
		return true;
	uint16 tipo = *reinterpret_cast<const uint16*>(buf);
	switch (tipo) { // la prima cosa: tutti gli altri pacchetti escono subito
		case HEADER_ZC_USE_SKILL:
		case HEADER_ZC_NOTIFY_GROUNDSKILL:
		case HEADER_ZC_NOTIFY_SKILL:
		case HEADER_ZC_NOTIFY_SKILL_POSITION:
		case 0x0983: // ZC_MSG_STATE_CHANGE3 (clif_status_change_sub, inizio di uno stato)
		case 0x043f: // ZC_MSG_STATE_CHANGE2
		case 0x0196: // ZC_MSG_STATE_CHANGE (fine di uno stato)
			break;
		default:
			return true;
	}
	const s_opzioni* o = opzioni(chi);
	if (o == nullptr)
		return true;

	switch (tipo) {
		case HEADER_ZC_USE_SKILL: {
			if (!o->skill || len < static_cast<int32>(sizeof(PACKET_ZC_USE_SKILL)))
				return true;
			const PACKET_ZC_USE_SKILL& p = *reinterpret_cast<const PACKET_ZC_USE_SKILL*>(buf);
			return !nascosta(chi, *o, p.SKID, p.srcAID, p.targetAID);
		}
		case HEADER_ZC_NOTIFY_GROUNDSKILL: {
			if (!o->skill || len < static_cast<int32>(sizeof(PACKET_ZC_NOTIFY_GROUNDSKILL)))
				return true;
			const PACKET_ZC_NOTIFY_GROUNDSKILL& p = *reinterpret_cast<const PACKET_ZC_NOTIFY_GROUNDSKILL*>(buf);
			return !nascosta(chi, *o, p.SKID, p.AID, 0);
		}
		case HEADER_ZC_NOTIFY_SKILL: {
			if (!o->skill || len < static_cast<int32>(sizeof(PACKET_ZC_NOTIFY_SKILL)))
				return true;
			PACKET_ZC_NOTIFY_SKILL& p = *reinterpret_cast<PACKET_ZC_NOTIFY_SKILL*>(buf);
			if (nascosta(chi, *o, p.SKID, p.AID, p.targetID))
				p.SKID = SKILL_NEUTRA;
			return true;
		}
		case HEADER_ZC_NOTIFY_SKILL_POSITION: {
			if (!o->skill || len < static_cast<int32>(sizeof(PACKET_ZC_NOTIFY_SKILL_POSITION)))
				return true;
			PACKET_ZC_NOTIFY_SKILL_POSITION& p = *reinterpret_cast<PACKET_ZC_NOTIFY_SKILL_POSITION*>(buf);
			if (nascosta(chi, *o, p.SKID, p.AID, p.targetID))
				p.SKID = SKILL_NEUTRA;
			return true;
		}
	}
	// <tipo>.W <stato>.W <id>.L <acceso>.B ...: la notte
	if (o->notte && *reinterpret_cast<const uint16*>(buf + 2) == EFST_SKE && !lascia_passare())
		return false;
	return true;
}

// --- Cambio di una voce ----------------------------------------------------------------------------------------------

inline void cambiata(map_session_data& sd, const char*) {
	bool prima = false;
	if (auto it = memoria().find(sd.status.account_id); it != memoria().end())
		prima = it->second.notte;
	memoria().erase(sd.status.account_id);
	const s_opzioni* o = opzioni(sd);
	bool dopo = o != nullptr && o->notte;
	// Notte in corso e voce cambiata: si accende o si spegne subito (solo per lui)
	if (sd.prev != nullptr && sd.state.night && prima != dopo) {
		lascia_passare() = true;
		clif_status_change_sub(&sd, sd.id, EFST_SKE, dopo ? 0 : 1, 0, 0, 0, 0, SELF);
		lascia_passare() = false;
	}
}

inline const bool registrato = [] {
	impostazioni::al_cambio(SU_ME, cambiata);
	impostazioni::al_cambio(SU_ALTRI, cambiata);
	impostazioni::al_cambio(LISTA, cambiata);
	impostazioni::al_cambio(NOTTE, cambiata);
	return true;
}();

} // namespace projectnt::buff
