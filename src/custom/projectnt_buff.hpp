// Project NT: opzioni "Effects" della finestra Project NT Settings (gruppo I di tools/projectnt/client/impostazioni_piano.md;
// voci nella DLL: tools/projectnt/dll/voci_buff.cpp). Chi guarda puo':
// - non vedere l'animazione di certi buff quando vengono lanciati (Increase AGI, Blessing, Angelus, Kyrie...), su di se'
//   e/o sugli altri. Il buff funziona lo stesso e la sua icona resta: l'icona arriva con un altro pacchetto
//   (ZC_MSG_STATE_CHANGE), qui si toglie solo ZC_USE_SKILL ("skill usata su qualcuno"), che fa partire l'animazione;
// - non vedere la notte (lo schermo scuro): per rAthena la notte e' lo stato EFST_SKE mandato al giocatore
//   (pc_daynight_timer_sub in pc.cpp, LoadEndAck in clif.cpp). Basta il server: con la voce accesa quel pacchetto
//   non gli arriva. Lo stato vero della skill SL_SKE non ha icona (db/pre-re/status.yml), quindi non si tocca altro.
//
// Come funziona: come projectnt_giocatori.hpp. filtra() lavora sulla COPIA del pacchetto di chi guarda, subito prima
// dell'invio (clif_send_sub e clif_send SELF in clif.cpp, righe "Project NT: opzioni Effects"). Gli altri pacchetti
// escono alla prima riga (un confronto del tipo): niente costo per gli FPS ne' per il server.
// Le voci sono dell'account (#PNTI_<chiave>, projectnt_impostazioni.hpp), in memoria per account come bit.
#pragma once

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

enum : uint32 {
	B_SU_ME = 1u << 0,    // animazioni dei buff lanciati su di me
	B_SU_ALTRI = 1u << 1, // ... sugli altri (giocatori, mostri, homunculus)
	B_NOTTE = 1u << 2,    // niente notte
	B_PRIMO_BUFF = 3,     // da qui un bit per ogni voce di BUFF
};

// Voci dei buff: chiave (UGUALE a voci_buff.cpp, predefinito 0) e skill che nasconde.
struct s_buff {
	const char* chiave;
	std::initializer_list<uint16> skill;
};
inline const s_buff BUFF[] = {
	// Acolyte, Priest, High Priest
	{ "buff_agi", { AL_INCAGI } },
	{ "buff_bless", { AL_BLESSING } },
	{ "buff_angelus", { AL_ANGELUS } },
	{ "buff_kyrie", { PR_KYRIE } },
	{ "buff_magnif", { PR_MAGNIFICAT } },
	{ "buff_gloria", { PR_GLORIA } },
	{ "buff_impositio", { PR_IMPOSITIO } },
	{ "buff_suffragium", { PR_SUFFRAGIUM } },
	{ "buff_aspersio", { PR_ASPERSIO } },
	{ "buff_assumptio", { HP_ASSUMPTIO } },
	// Altre classi
	{ "buff_windwalk", { SN_WINDWALK } },
	{ "buff_sight", { SN_SIGHT } },
	{ "buff_conc", { AC_CONCENTRATION } },
	{ "buff_quicken", { KN_TWOHANDQUICKEN, CR_SPEARQUICKEN, KN_ONEHAND } },
	{ "buff_lord", { LK_AURABLADE, LK_CONCENTRATION, LK_PARRYING } },
	{ "buff_fabbro", { BS_ADRENALINE, BS_ADRENALINE2, BS_WEAPONPERFECT, BS_OVERTHRUST, BS_MAXIMIZE, WS_OVERTHRUSTMAX } },
	{ "buff_endow", { SA_FLAMELAUNCHER, SA_FROSTWEAPON, SA_LIGHTNINGLOADER, SA_SEISMICWEAPON } },
	{ "buff_spiriti", { SL_ALCHEMIST, SL_MONK, SL_STAR, SL_SAGE, SL_CRUSADER, SL_SUPERNOVICE, SL_KNIGHT, SL_WIZARD,
		SL_PRIEST, SL_BARDDANCER, SL_ROGUE, SL_ASSASIN, SL_BLACKSMITH, SL_HUNTER, SL_SOULLINKER, SL_HIGH,
		SL_DEATHKNIGHT, SL_COLLECTOR, SL_NINJA, SL_GUNNER, SL_KAIZEL, SL_KAAHI, SL_KAUPE, SL_KAITE } },
	{ "buff_energycoat", { MG_ENERGYCOAT } },
	{ "buff_fury", { MO_EXPLOSIONSPIRITS } },
};
inline constexpr size_t N_BUFF = sizeof(BUFF) / sizeof(BUFF[0]);
static_assert(B_PRIMO_BUFF + N_BUFF <= 32, "troppe voci dei buff per un uint32");

// Voci generali: chiave e predefinito UGUALI a voci_buff.cpp
inline constexpr const char* SU_ME = "buff_su_me";     // predefinito 1
inline constexpr const char* SU_ALTRI = "buff_su_altri"; // predefinito 1
inline constexpr const char* NOTTE = "notte_spenta";   // predefinito 0

// skill -> bit della sua voce (fatta una volta)
inline const std::unordered_map<uint16, uint32>& bit_skill() {
	static const std::unordered_map<uint16, uint32> m = [] {
		std::unordered_map<uint16, uint32> r;
		for (size_t i = 0; i < N_BUFF; i++)
			for (uint16 s : BUFF[i].skill)
				r[s] |= 1u << (B_PRIMO_BUFF + i);
		return r;
	}();
	return m;
}

// --- Opzioni di chi guarda (in memoria per account; si ricalcolano quando cambia una voce) -------------------------

inline std::unordered_map<uint32, uint32>& memoria() {
	static std::unordered_map<uint32, uint32> m;
	return m;
}

inline uint32 calcola(map_session_data& sd) {
	uint32 f = 0;
	for (size_t i = 0; i < N_BUFF; i++)
		if (impostazioni::leggi(sd, BUFF[i].chiave, 0) != 0)
			f |= 1u << (B_PRIMO_BUFF + i);
	if (f != 0) { // senza buff scelti "su di me / sugli altri" non servono
		if (impostazioni::leggi(sd, SU_ME, 1) != 0)
			f |= B_SU_ME;
		if (impostazioni::leggi(sd, SU_ALTRI, 1) != 0)
			f |= B_SU_ALTRI;
		if (!(f & (B_SU_ME | B_SU_ALTRI)))
			f = 0;
	}
	if (impostazioni::leggi(sd, NOTTE, 0) != 0)
		f |= B_NOTTE;
	return f;
}

inline uint32 opzioni(const map_session_data& chi) {
	if (!chi.vars_ok)
		return 0; // variabili dell'account non ancora arrivate: tutto normale (non si ricorda)
	auto it = memoria().find(chi.status.account_id);
	if (it != memoria().end())
		return it->second;
	uint32 f = calcola(const_cast<map_session_data&>(chi));
	memoria()[chi.status.account_id] = f;
	return f;
}

inline bool& lascia_passare() { // true mentre cambiata() rimanda la notte: il pacchetto non va filtrato
	static bool p = false;
	return p;
}

// --- Filtro dei pacchetti ------------------------------------------------------------------------------------------

// Chiamata con la copia del pacchetto per chi guarda, prima dell'invio. false = non mandarlo a lui.
inline bool filtra(const map_session_data& chi, const uint8* buf, int32 len) {
	if (len < 8)
		return true;
	uint16 tipo = *reinterpret_cast<const uint16*>(buf);
	switch (tipo) { // la prima cosa: tutti gli altri pacchetti escono subito
		case HEADER_ZC_USE_SKILL:
		case 0x0983: // ZC_MSG_STATE_CHANGE3 (clif_status_change_sub, inizio di uno stato)
		case 0x043f: // ZC_MSG_STATE_CHANGE2
		case 0x0196: // ZC_MSG_STATE_CHANGE (fine di uno stato)
			break;
		default:
			return true;
	}
	uint32 f = opzioni(chi);
	if (f == 0)
		return true;

	if (tipo == HEADER_ZC_USE_SKILL) {
		if (!(f & (B_SU_ME | B_SU_ALTRI)) || len < static_cast<int32>(sizeof(PACKET_ZC_USE_SKILL)))
			return true;
		const PACKET_ZC_USE_SKILL& p = *reinterpret_cast<const PACKET_ZC_USE_SKILL*>(buf);
		auto it = bit_skill().find(p.SKID);
		if (it == bit_skill().end() || !(f & it->second))
			return true;
		return !(f & (p.targetAID == chi.id ? B_SU_ME : B_SU_ALTRI));
	}

	// <tipo>.W <stato>.W <id>.L <acceso>.B ...: la notte
	if ((f & B_NOTTE) && *reinterpret_cast<const uint16*>(buf + 2) == EFST_SKE && !lascia_passare())
		return false;
	return true;
}

// --- Cambio di una voce ----------------------------------------------------------------------------------------------

inline void cambiata(map_session_data& sd, const char* chiave) {
	uint32 prima = opzioni(sd);
	memoria().erase(sd.status.account_id);
	uint32 dopo = opzioni(sd);
	// Notte in corso e voce cambiata: si accende o si spegne subito (solo per lui)
	if (sd.prev != nullptr && sd.state.night && ((prima ^ dopo) & B_NOTTE)) {
		lascia_passare() = true;
		clif_status_change_sub(&sd, sd.id, EFST_SKE, (dopo & B_NOTTE) ? 0 : 1, 0, 0, 0, 0, SELF);
		lascia_passare() = false;
	}
}

inline const bool registrato = [] {
	for (const s_buff& b : BUFF)
		impostazioni::al_cambio(b.chiave, cambiata);
	impostazioni::al_cambio(SU_ME, cambiata);
	impostazioni::al_cambio(SU_ALTRI, cambiata);
	impostazioni::al_cambio(NOTTE, cambiata);
	return true;
}();

} // namespace projectnt::buff
