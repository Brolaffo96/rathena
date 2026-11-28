// Project NT: mostri "Angry" (Progetti futuri, punto 11; prova del 28/11/2026).
//
// Sulle mappe con il mapflag "angry" (oggi le mappe hardcore di Thor, npc/custom/projectnt/mappe_hardcore.txt)
// ogni mostro che nasce da uno spawn fisso ha una probabilita' di essere Angry:
// - nome "Angry <nome>", sprite grande e aura rossa (aura del livello 99 in rosso, hat effect);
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
#include "map/map.hpp"
#include "map/mob.hpp"
#include "map/script.hpp"
#include "map/status.hpp"

namespace projectnt {
	// Aura dei mostri Angry: l'aura del livello 99 in rosso (il client 2022 la conosce, HatEffectInfo 59)
	inline constexpr e_hat_effects ANGRY_AURA = HAT_EF_LEVEL99_RED;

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
			// Aura rossa: l'aura del livello 99 in rosso, come "hat effect" (la vede chi entra nella zona)
			if (!rathena::util::vector_exists(md->ud.hatEffects, static_cast<int16>(ANGRY_AURA)))
				md->ud.hatEffects.push_back(static_cast<int16>(ANGRY_AURA));
		} else if (era_angry) {
			// Torna normale: nome, taglia dello spawn e niente aura
			safestrncpy(md->name, md->spawn->name, NAME_LENGTH);
			md->special_state.size = md->spawn->state.size;
			rathena::util::vector_erase_if_exists(md->ud.hatEffects, static_cast<int16>(ANGRY_AURA));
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
