// Project NT: mostri "Angry" (Progetti futuri, punto 11; prova del 28/11/2026).
//
// Sulle mappe con il mapflag "angry" (oggi le mappe hardcore di Thor, npc/custom/projectnt/mappe_hardcore.txt)
// ogni mostro che nasce da uno spawn fisso ha una probabilita' di essere Angry:
// - nome "Angry <nome>", sprite grande, aura di Fury e corpo rosso di Berserk (solo effetti visivi);
// - HP, ATK, DEF e MDEF moltiplicati;
// - alla morte piu' EXP e piu' probabilita' di drop.
// Gli MVP non diventano mai Angry. Alla rinascita il tiro si rifa': un Angry puo' tornare normale.
// Tutti i valori sono in battle_conf (conf/import/battle_conf.txt, @reloadbattleconf), in percentuale:
//   projectnt_angry_chance (su 10000), projectnt_angry_hp_rate, projectnt_angry_atk_rate,
//   projectnt_angry_def_rate, projectnt_angry_exp_rate, projectnt_angry_drop_rate.
// Il codice nei file originali e' segnato con "Project NT: mostri Angry".
#pragma once

#include "common/random.hpp"
#include "common/strlib.hpp"
#include "common/utilities.hpp"
#include "common/utils.hpp"
#include "map/battle.hpp"
#include "map/clif.hpp"
#include "map/map.hpp"
#include "map/mob.hpp"
#include "map/pc.hpp"
#include "map/script.hpp"
#include "map/status.hpp"

// Definita in map/clif.cpp ma non dichiarata in clif.hpp
void clif_efst_status_change( const block_list& bl, const block_list& tbl, enum send_target target, efst_type type, t_tick tick, int32 val1, int32 val2, int32 val3 );

namespace projectnt {
	// Aspetto dei mostri Angry: gli effetti visivi di Fury (aura) e Berserk (corpo rosso), mandati al
	// client come status (pacchetto EFST) senza dare davvero lo status al mostro. Il server li manda
	// quando il mostro nasce (mob_spawn) e a ogni giocatore che lo vede arrivare (clif_getareachar_unit).
	// Provati e scartati (28/11/2026), il client 2022 non li disegna sui mostri:
	// l'hat effect HAT_EF_LEVEL99_RED e il campo opt3 (OPT3_EXPLOSIONSPIRITS) dei pacchetti di comparsa.
	inline constexpr efst_type ANGRY_EFST[] = { EFST_EXPLOSIONSPIRITS, EFST_BERSERK };
	inline constexpr t_tick ANGRY_EFST_DURATA = 24 * 60 * 60 * 1000;  // "per sempre": il mostro muore prima

	// sd == nullptr: a tutti i giocatori vicini; altrimenti solo a sd
	inline void angry_show(const mob_data* md, const map_session_data* sd) {
		if (!md->angry)
			return;
		for (efst_type t : ANGRY_EFST) {
			if (sd)
				clif_efst_status_change(*sd, *md, SELF, t, ANGRY_EFST_DURATA, 1, 0, 0);
			else
				clif_efst_status_change(*md, *md, AREA, t, ANGRY_EFST_DURATA, 1, 0, 0);
		}
	}

	// mob_spawn: decide se il mostro che sta nascendo e' Angry (prima del calcolo delle statistiche)
	inline void angry_roll(mob_data* md) {
		bool era_angry = md->angry;

		md->angry = md->spawn != nullptr
			&& map_getmapflag(md->m, MF_ANGRY)
			&& md->get_bosstype() != BOSSTYPE_MVP
			&& rnd_chance<int32>(battle_config.projectnt_angry_chance, 10000);

		if (md->angry) {
			safesnprintf(md->name, NAME_LENGTH, "Angry %s", md->db->jname.c_str());
			md->special_state.size = SZ_BIG;
		} else if (era_angry) {
			// Torna normale: nome e taglia dello spawn (gli effetti visivi spariscono con la morte)
			safestrncpy(md->name, md->spawn->name, NAME_LENGTH);
			md->special_state.size = md->spawn->state.size;
		}
	}

	// status_calc_mob_: statistiche piu' alte (status sono le statistiche di base del mostro)
	inline void angry_status(status_data* status) {
		status->max_hp = static_cast<uint32>(cap_value(static_cast<int64>(status->max_hp) * battle_config.projectnt_angry_hp_rate / 100, 1, INT32_MAX));
		status->hp = status->max_hp;
		status->rhw.atk = static_cast<uint16>(cap_value(status->rhw.atk * battle_config.projectnt_angry_atk_rate / 100, 0, UINT16_MAX));
		status->rhw.atk2 = static_cast<uint16>(cap_value(status->rhw.atk2 * battle_config.projectnt_angry_atk_rate / 100, 0, UINT16_MAX));
		status->def = static_cast<defType>(cap_value(status->def * battle_config.projectnt_angry_def_rate / 100, 0, DEFTYPE_MAX));
		status->mdef = static_cast<defType>(cap_value(status->mdef * battle_config.projectnt_angry_def_rate / 100, 0, DEFTYPE_MAX));
	}
}
