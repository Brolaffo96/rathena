// Project NT: valori delle skill delle prime classi (decisioni del 21 novembre 2026).
// Per cambiare un numero basta modificare questo file e ricompilare.
// Valgono solo per i giocatori: i mostri che usano le stesse skill restano invariati.
#pragma once

#include <algorithm>

#include <common/cbasetypes.hpp>

#include "map/map.hpp"
#include "map/battle.hpp"
#include "map/party.hpp"
#include "map/pc.hpp"
#include "map/skill.hpp"
#include "map/status.hpp"

namespace projectnt {
	// Danno in % per livello (1-10)
	inline constexpr int32 BASH_RATIO[10] = { 200, 260, 320, 380, 440, 500, 560, 620, 650, 700 };
	inline constexpr int32 MAGNUM_RATIO[10] = { 200, 240, 280, 320, 360, 400, 440, 480, 520, 560 };
	inline constexpr int32 FIREBALL_RATIO[10] = { 120, 150, 180, 210, 240, 270, 300, 330, 360, 390 };
	// Da MATK x 0,5 a MATK x 1, crescita lineare
	inline constexpr int32 FIREWALL_RATIO[10] = { 50, 56, 61, 67, 72, 78, 83, 89, 94, 100 };
	inline constexpr int32 ARROWSHOWER_RATIO[10] = { 70, 80, 90, 100, 105, 115, 130, 155, 170, 205 };
	inline constexpr int32 HOLYLIGHT_RATIO = 250;
	inline constexpr int32 CARTREVOLUTION_RATIO = 250; // piu' il bonus del carrello, fino a +100

	// Envenom: ATK aggiuntivo per livello
	inline constexpr int32 ENVENOM_ATK[10] = { 60, 75, 90, 105, 120, 135, 150, 165, 180, 195 };
	// Signum Crucis: probabilita' in % per livello (piu' la differenza di livello, come prima)
	inline constexpr int32 CRUCIS_RATE[10] = { 24, 27, 30, 34, 37, 40, 45, 50, 69, 80 };

	// Raggio dell'area: 2 = 5x5
	inline constexpr int16 CARTREVOLUTION_SPLASH = 2;
	inline constexpr int16 ENVENOM_SPLASH = 2;
	inline constexpr int16 HOLYLIGHT_SPLASH = 2;

	// ----- Seconde classi e trascendenti (Skill_Rework_PreRenewal.txt) -----
	// Danno in % per livello. I valori con la virgola sono arrotondati all'intero.
	inline constexpr int32 PIERCE_RATIO[10] = { 120, 140, 160, 180, 200, 220, 240, 260, 280, 300 };
	inline constexpr int32 SPEARBOOMERANG_RATIO[5] = { 195, 260, 325, 390, 455 };
	inline constexpr int32 BOWLINGBASH_RATIO[10] = { 154, 198, 242, 286, 330, 374, 418, 462, 506, 550 };
	inline constexpr int32 SHIELDBOOMERANG_RATIO[5] = { 169, 208, 247, 286, 325 };
	inline constexpr int32 SHIELDCHAIN_RATIO[5] = { 143, 176, 209, 242, 275 };
	inline constexpr int32 GRIMTOOTH_RATIO[5] = { 156, 182, 208, 234, 260 };
	inline constexpr int32 FINGEROFFENSIVE_RATIO[5] = { 158, 210, 263, 315, 368 };
	inline constexpr int32 RAID_RATIO[5] = { 280, 360, 440, 520, 600 };
	inline constexpr int32 RAID_STUN[5] = { 8, 11, 14, 17, 20 };
	inline constexpr int32 BACKSTAB_RATIO[10] = { 374, 418, 462, 506, 550, 594, 638, 682, 726, 770 };
	// Axe Tornado: base, a cui si aggiunge VIT x 2; il totale si moltiplica per livello base / 100
	inline constexpr int32 AXETORNADO_RATIO[5] = { 200, 300, 400, 500, 600 };
	// Axe Boomerang: base, a cui si aggiunge il peso dell'arma
	inline constexpr int32 AXEBOOMERANG_RATIO[5] = { 240, 280, 320, 360, 400 };

	// Spiral Pierce. FORMULA PROVVISORIA: (80% del peso dell'arma x coefficiente) + (DEX / 10)^2
	inline constexpr int32 SPIRALPIERCE_RATIO[5] = { 180, 240, 300, 360, 420 };

	// Soul Destroyer: 1 = 3x3
	inline constexpr int16 SOULDESTROYER_SPLASH = 1;

	// Cavalier Mastery: % di After Cast Delay in meno per livello
	inline constexpr int32 CAVALIERMASTERY_DELAY_PER_LV = 2;
	// Spear Quicken: CRIT e FLEE per livello
	inline constexpr int32 SPEARQUICKEN_CRIT_PER_LV = 2;
	inline constexpr int32 SPEARQUICKEN_FLEE_PER_LV = 2;

	// Angelus
	inline constexpr int32 ANGELUS_REDUCTION_PER_LV = 1; // % di danno subito in meno
	inline constexpr int32 ANGELUS_REDUCTION_MAX = 10;
	inline constexpr int32 ANGELUS_HP_PER_LV = 50;

	// ----- Proposte del foglio "Project NT - Skill" accettate (30/11/2026) -----
	// Mastery: ATK aggiunto all'inizio della formula (moltiplicato dalle skill), non piu' danno alla fine.
	// Sword, Two-Handed Sword, Spear Mastery e Musical Lesson: ATK del personaggio con l'arma giusta;
	// Demon Bane e Beast Bane: solo contro le razze giuste (sommato al danno base).
	inline constexpr int32 MASTERY_ATK_PER_LV = 3;
	// Increase HP Recovery: % in piu' di Heal e Sanctuary ricevuti, per livello
	inline constexpr int32 RECOVERY_HEAL_PER_LV = 2;
	// Mammonite: +150% su ogni livello (300% ... 750%)
	inline constexpr int32 MAMMONITE_BONUS = 150;
	// Brandish Spear: danno e profondita' dell'area (celle oltre la prima fila) per livello
	inline constexpr int32 BRANDISH_RATIO[10] = { 400, 430, 460, 490, 520, 550, 580, 610, 640, 670 };
	inline constexpr int32 BRANDISH_DEPTH[10] = { 2, 2, 2, 3, 3, 3, 4, 4, 4, 5 };
	// Holy Cross (cambia i valori precedenti); con lancia a due mani resta il doppio
	inline constexpr int32 HOLYCROSS2_RATIO[10] = { 120, 150, 180, 210, 240, 270, 300, 330, 360, 400 };
	// Musical Strike: +50% per livello, ignora il 5% di DEF per livello (01/12/2026: era il 10%)
	inline constexpr int32 MUSICALSTRIKE_BONUS_PER_LV = 50;
	inline constexpr int32 MUSICALSTRIKE_IGNOREDEF_PER_LV = 5;
	// Providence e Gospel hanno un solo livello, con l'effetto del vecchio livello massimo
	inline constexpr uint16 PROVIDENCE_LV = 5;
	// Providence su Crusader e Paladin (chi la lancia compreso): % dell'effetto (01/12/2026: 50%, cioe' 12%)
	inline constexpr int32 PROVIDENCE_CRUSADER_PERC = 50;
	inline constexpr uint16 GOSPEL_LV = 10;

	// ----- Proposte accettate il 01/12/2026 (Monk) -----
	// Steel Body ha un solo livello con la durata del vecchio livello 5: solo db/import (skill_db, skill_tree)
	// Absorb Spirits sui mostri: probabilita' in % (rAthena: 20%); se riesce il mostro non si arrabbia
	inline constexpr int32 ABSORBSPIRITS_MOB_RATE = 50;

	// Skill che si rilanciano finche' il tasto resta premuto (CZ_USE_SKILL_START, come Rolling Cutter).
	// Il client le deve conoscere: CONTINUE in tools/projectnt/client/patch_continuo.py (stessa lista).
	inline bool skill_continua(uint16 skill_id) {
		return skill_id == MO_CALLSPIRITS;
	}

	// Investigate e Finger Offensive come combo dopo Combo Finish (lancio immediato, bersaglio automatico).
	// 01/12/2026: prima erano dopo Triple Attack.
	inline bool combo_dopo_finish(const status_change* sc, uint16 skill_id) {
		return (skill_id == MO_INVESTIGATE || skill_id == MO_FINGEROFFENSIVE) && sc != nullptr
			&& sc->getSCE(SC_COMBO) != nullptr && sc->getSCE(SC_COMBO)->val1 == MO_COMBOFINISH;
	}

	// Skill fisiche che hanno fatto critico: skill_attack le mostra come attacco critico (vedi skill.cpp)
	inline bool skill_critica(const Damage& dmg, int64 damage) {
		return (dmg.type == DMG_CRITICAL || dmg.type == DMG_MULTI_HIT_CRITICAL) && (dmg.flag & BF_WEAPON) && damage > 0;
	}

	// Triple Attack: probabilita' 20% + 1% per livello (21% ... 30%); rAthena Pre-Renewal: 30% - livello
	inline constexpr int32 TRIPLEATTACK_RATE_BASE = 20;

	// ----- Proposte accettate il 01/12/2026 (Gunslinger) -----
	// Flip the Coin: un solo livello (skill_tree.yml), probabilita' fissa; se fallisce non toglie monete
	inline constexpr int32 GLITTERING_RATE = 80;
	// Triple Action: % di ATK per ognuno dei 3 colpi (rAthena: 150%)
	inline constexpr int32 TRIPLEACTION_RATIO = 200;
	// Piercing Shot: 200% + 80% per livello (280% ... 600%); rAthena Pre-Renewal: 100% + 20% per livello
	inline constexpr int32 PIERCINGSHOT_BASE = 200;
	inline constexpr int32 PIERCINGSHOT_PER_LV = 80;
	// Madness Canceller: CRIT in piu' (si puo' gia' usare le skill; resta fermo)
	inline constexpr int32 MADNESSCANCEL_CRIT = 10;
	// Rapid Shower: After Cast Delay = ritardo dell'attacco normale (1 s ad ASPD 100), che smette di
	// scendere a questa ASPD (180 = 0,2 s)
	inline constexpr int32 RAPIDSHOWER_ASPD_MAX = 180;
	// Magical Bullet: interruttore (status SC_MAGICALBULLET, db/import), gli attacchi con proiettili
	// diventano Ghost (battle_get_weapon_element)

	template <size_t N> inline int32 by_level(const int32 (&table)[N], int32 skill_lv) {
		return table[std::clamp<int32>(skill_lv, 1, N) - 1];
	}

	inline bool is_player(const block_list* src) {
		return src != nullptr && src->type == BL_PC;
	}

	// Mastery delle armi: ATK del personaggio (status_calc_pc), solo con l'arma giusta nella mano destra
	inline int32 mastery_arma(map_session_data* sd) {
		int32 lv = 0;
		switch (sd->status.weapon) {
			case W_DAGGER:
			case W_1HSWORD:
				lv = pc_checkskill(sd, SM_SWORD);
				break;
			case W_2HSWORD:
				lv = pc_checkskill(sd, SM_TWOHAND);
				break;
			case W_1HSPEAR:
			case W_2HSPEAR:
				lv = pc_checkskill(sd, KN_SPEARMASTERY);
				break;
			case W_MUSICAL:
				lv = pc_checkskill(sd, BA_MUSICALLESSON);
				break;
		}
		return MASTERY_ATK_PER_LV * lv;
	}

	// Demon Bane (non morti e demoni, solo mostri come prima) e Beast Bane (insetti e bruti)
	inline int32 mastery_razza(map_session_data* sd, block_list* target) {
		const status_data* ts = status_get_status_data(*target);
		int32 atk = 0, lv;
		if ((lv = pc_checkskill(sd, AL_DEMONBANE)) > 0 && target->type == BL_MOB
				&& (battle_check_undead(ts->race, ts->def_ele) || ts->race == RC_DEMON))
			atk += MASTERY_ATK_PER_LV * lv;
		if ((lv = pc_checkskill(sd, HT_BEASTBANE)) > 0
				&& (ts->race == RC_INSECT || ts->race == RC_BRUTE || ts->race == RC_PLAYER_DORAM))
			atk += MASTERY_ATK_PER_LV * lv;
		return atk;
	}

	// Buff di party "a schermo" (Increase AGI, Blessing, Providence): se il bersaglio e' chi lancia o un
	// membro del suo party, la skill si rilancia (flag & 1) su tutti i membri del party vicini (AREA_SIZE).
	// Ritorna false quando va applicata come prima al solo bersaglio (mostri, giocatori fuori dal party).
	inline bool buff_party(block_list* src, block_list* target, uint16 skill_id, uint16 skill_lv, t_tick tick, int32 flag) {
		map_session_data* sd = BL_CAST(BL_PC, src);
		if (sd == nullptr || (flag & 1) || sd->status.party_id == 0)
			return false;
		map_session_data* tsd = BL_CAST(BL_PC, target);
		if (target != src && (tsd == nullptr || tsd->status.party_id != sd->status.party_id))
			return false;
		party_foreachsamemap(skill_area_sub, sd, AREA_SIZE, src, skill_id, skill_lv, tick, flag | BCT_PARTY | 1, skill_castend_nodamage_id);
		return true;
	}
}
