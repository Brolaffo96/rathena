// Project NT: scheda "Gameplay" della finestra Project NT Settings (gruppo B di tools/projectnt/client/impostazioni_piano.md).
// Le voci le registra la DLL (tools/projectnt/dll/voci_gameplay.cpp); qui il server le usa.
//
// Voci dell'account (#PNTI_<chiave>, projectnt_impostazioni.hpp):
// - mostra_exp, mostra_zeny, mostra_ritardo: accendono i flag che rAthena ha gia' per @showexp, @showzeny e per i
//   messaggi "skill not ready" (sd->state.showexp / showzeny / showdelay). Si applicano quando arrivano le variabili
//   (pc_reg_received) e a ogni cambio; il valore della configurazione (disp_experience, disp_zeny, display_skill_fail)
//   resta il minimo: se il server li mostra a tutti, la voce spenta non li nasconde.
// - mostra_drain: furto di HP/SP (carte e armi) mostrato come cura (numeri verdi), come show_hp_sp_drain ma per uno solo.
// - ks: protezione dal kill steal di rAthena (@noks): 0 spenta, 1 solo io, 2 il mio party, 3 la mia gilda.
//   Funziona solo se ksprotection (conf/battle/monster.conf, 0 di base) e' > 0: in conf/import/battle_conf.txt.
// - fuori_bottino: con la divisione degli oggetti del party, gli oggetti raccolti dagli altri non vanno a me.
//
// Voce del personaggio (chiave "pg_": variabile PNTI_<chiave> del personaggio, vedi projectnt_impostazioni.hpp):
// - pg_blocco_exp: 0 niente, 1 EXP base, 2 EXP job, 3 tutte e due. Solo l'EXP dei mostri (anche quella divisa nel party):
//   quest, script e comandi la danno sempre.
#pragma once

#include <string>
#include <unordered_map>

#include <common/timer.hpp>

#include "map/battle.hpp"
#include "map/clif.hpp"
#include "map/pc.hpp"

#include "projectnt_impostazioni.hpp"

namespace projectnt::gameplay {

// Rifa' i flag di rAthena dalle voci (al login e a ogni cambio di una di queste voci)
inline void applica(map_session_data& sd) {
	if (!sd.vars_ok)
		return;
	sd.state.showexp = (battle_config.disp_experience || impostazioni::leggi(sd, "mostra_exp", 0) != 0) ? 1 : 0;
	sd.state.showzeny = (battle_config.disp_zeny || impostazioni::leggi(sd, "mostra_zeny", 0) != 0) ? 1 : 0;
	sd.state.showdelay = (!(battle_config.display_skill_fail & 2) || impostazioni::leggi(sd, "mostra_ritardo", 0) != 0) ? 1 : 0;
	int32 ks = impostazioni::leggi(sd, "ks", 0);
	sd.state.noks = (ks >= 1 && ks <= 3) ? ks : 0;
}

inline void al_cambio_voce(map_session_data& sd, const char*) {
	applica(sd);
}

// Registrazione una volta sola all'avvio del map-server (variabile inline: una sola in tutto il programma)
inline const bool registrato = [] {
	for (const char* c : { "mostra_exp", "mostra_zeny", "mostra_ritardo", "ks" })
		impostazioni::al_cambio(c, al_cambio_voce);
	return true;
}();

// pc_reg_received: variabili dell'account e del personaggio arrivate
inline void login(map_session_data& sd) {
	(void)registrato; // usata qui: il compilatore non puo' saltarne l'inizializzazione
	applica(sd);
}

// battle_drain: furto di HP/SP mostrato come cura?
inline bool mostra_drain(map_session_data& sd) {
	return sd.vars_ok && impostazioni::leggi(sd, "mostra_drain", 0) != 0;
}

// party_share_loot: questo membro non riceve gli oggetti raccolti dagli altri
inline bool fuori_dal_bottino(map_session_data& sd) {
	return sd.vars_ok && impostazioni::leggi(sd, "fuori_bottino", 0) != 0;
}

// pc_gainexp: toglie l'EXP bloccata (solo quella dei mostri) e ogni tanto lo ricorda in chat
inline void blocca_exp(map_session_data& sd, block_list* src, t_exp& base_exp, t_exp& job_exp) {
	if (!sd.vars_ok || src == nullptr || src->type != BL_MOB || (base_exp == 0 && job_exp == 0))
		return;
	int32 blocco = impostazioni::leggi(sd, "pg_blocco_exp", 0);
	if (blocco == 0)
		return;
	bool tolta = false;
	if ((blocco & 1) && base_exp != 0) {
		base_exp = 0;
		tolta = true;
	}
	if ((blocco & 2) && job_exp != 0) {
		job_exp = 0;
		tolta = true;
	}
	if (!tolta)
		return;
	// Promemoria al massimo ogni 10 minuti per personaggio
	static std::unordered_map<uint32, t_tick> ultimo;
	t_tick ora = gettick();
	auto it = ultimo.find(sd.status.char_id);
	if (it != ultimo.end() && DIFF_TICK(ora, it->second) < 10 * 60 * 1000)
		return;
	ultimo[sd.status.char_id] = ora;
	const char* cosa = blocco == 1 ? "Base EXP" : blocco == 2 ? "Job EXP" : "EXP";
	std::string testo = std::string(cosa) + " from monsters is blocked for this character (Project NT Settings > Gameplay).";
	clif_messagecolor(&sd, color_table[COLOR_LIGHT_GREEN], testo.c_str(), false, SELF);
}

} // namespace projectnt::gameplay
