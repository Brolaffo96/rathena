// Project NT: valori delle skill delle prime classi (decisioni del 21 novembre 2026).
// Per cambiare un numero basta modificare questo file e ricompilare.
// Valgono solo per i giocatori: i mostri che usano le stesse skill restano invariati.
#pragma once

#include <algorithm>

#include <common/cbasetypes.hpp>
#include <common/showmsg.hpp>

#include "map/map.hpp"
#include "map/battle.hpp"
#include "map/party.hpp"
#include "map/pc.hpp"
#include "map/skill.hpp"
#include "map/status.hpp"

namespace projectnt {
	// Danno in % per livello (1-10)
	inline constexpr int32 BASH_RATIO[10] = { 200, 240, 280, 320, 360, 400, 440, 480, 520, 560 }; // 13/12/2026
	inline constexpr int32 MAGNUM_RATIO[10] = { 220, 240, 260, 280, 300, 320, 340, 360, 380, 400 }; // 13/12/2026
	// 13/12/2026: livello massimo 5 (db/import/skill_tree.yml)
	inline constexpr int32 FIREBALL_RATIO[5] = { 120, 165, 210, 255, 300 };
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
	// 13/12/2026: 1 = 3x3 (prima 5x5)
	inline constexpr int16 CARTREVOLUTION_SPLASH = 1;
	inline constexpr int16 ENVENOM_SPLASH = 1;
	inline constexpr int16 HOLYLIGHT_SPLASH = 1;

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
	// 13/12/2026: % per colpo, 2 colpi; il Rogue si sposta dietro al bersaglio (backstab.cpp)
	inline constexpr int32 BACKSTAB_RATIO[10] = { 250, 270, 290, 310, 330, 350, 370, 390, 410, 430 };

	// Spiral Pierce. FORMULA PROVVISORIA: (80% del peso dell'arma x coefficiente) + (DEX / 10)^2
	inline constexpr int32 SPIRALPIERCE_RATIO[5] = { 180, 240, 300, 360, 420 };

	// Cavalier Mastery: % di After Cast Delay in meno per livello
	inline constexpr int32 CAVALIERMASTERY_DELAY_PER_LV = 2;
	// Spear Quicken: CRIT e FLEE per livello
	inline constexpr int32 SPEARQUICKEN_CRIT_PER_LV = 2;
	inline constexpr int32 SPEARQUICKEN_FLEE_PER_LV = 2;

	// Angelus: solo Max HP (13/12/2026: tolta la riduzione dei danni, niente DEF da VIT)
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
	// Musical Strike (e dal 13/12/2026 Throw Arrow): +50% per livello, ignora il 5% di DEF per livello
	// (01/12/2026: era il 10%). Area 3x3 con il danno diviso fra i bersagli (db/import/skill_db.yml)
	inline constexpr int32 MUSICALSTRIKE_BONUS_PER_LV = 50;
	inline constexpr int32 MUSICALSTRIKE_IGNOREDEF_PER_LV = 5;
	// Providence e Gospel hanno un solo livello, con l'effetto del vecchio livello massimo
	inline constexpr uint16 PROVIDENCE_LV = 5;
	// Providence su Crusader e Paladin (chi la lancia compreso): % dell'effetto (01/12/2026: 50%, cioe' 12%)
	inline constexpr int32 PROVIDENCE_CRUSADER_PERC = 50;
	inline constexpr uint16 GOSPEL_LV = 10;
	// 16/12/2026: buff che restano a chi lancia Gospel (gli altri buff e i malus, Full Strip compreso, si tolgono
	// come prima: status_change_clear_buffs con SCCB_PNT_GOSPEL)
	inline bool gospel_tiene(sc_type type) {
		switch (type) {
			case SC_MAGNIFICAT: case SC_ASSUMPTIO: case SC_KYRIE: case SC_ASPERSIO:
			case SC_SUFFRAGIUM: case SC_IMPOSITIO: case SC_BLESSING: case SC_INCREASEAGI:
				return true;
			default:
				return false;
		}
	}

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
	// 01/12/2026: prima erano dopo Triple Attack. 16/12/2026: anche dopo Chain Crush Combo.
	inline bool combo_dopo_finish(const status_change* sc, uint16 skill_id) {
		return (skill_id == MO_INVESTIGATE || skill_id == MO_FINGEROFFENSIVE) && sc != nullptr
			&& sc->getSCE(SC_COMBO) != nullptr && (sc->getSCE(SC_COMBO)->val1 == MO_COMBOFINISH
			|| sc->getSCE(SC_COMBO)->val1 == CH_CHAINCRUSH);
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

	// ----- Proposte accettate il 13/12/2026 -----
	// Skill tolte dall'albero o con il livello massimo ridotto: al login (pc_calc_skilltree) chi le ha piu'
	// alte scende al nuovo massimo e riprende i punti. Solo questa lista: le skill delle quest, delle carte o
	// copiate con Plagiarism non vanno toccate.
	// 15/12/2026: le quattro Endow del Sage a 1 livello
	// 16/12/2026: Weapon Refine a 5 livelli; Sharp Shooting tolta a Clown e Gypsy (per lo Sniper il massimo resta 5)
	inline constexpr uint16 SKILL_RIDOTTE[] = { MG_FIREBALL, BD_ADAPTATION, NC_AXEBOOMERANG, NC_AXETORNADO,
		SA_FLAMELAUNCHER, SA_FROSTWEAPON, SA_LIGHTNINGLOADER, SA_SEISMICWEAPON,
		WS_WEAPONREFINE, SN_SHARPSHOOTING };

	inline void punti_skill_ridotte(map_session_data* sd) {
		for (uint16 skill_id : SKILL_RIDOTTE) {
			uint16 idx = skill_get_index(skill_id);
			s_skill& sk = sd->status.skill[idx];
			if (idx == 0 || sk.flag != SKILL_FLAG_PERMANENT || sk.lv == 0)
				continue;
			int32 max = skill_tree_get_max(skill_id, sd->status.class_);
			if (sk.lv <= max)
				continue;
			ShowInfo("Project NT: %s (%d:%d) %s da %d a %d, %d punti restituiti.\n", sd->status.name,
				sd->status.account_id, sd->status.char_id, skill_get_name(skill_id), sk.lv, max, sk.lv - max);
			sd->status.skill_point += sk.lv - max;
			sk.lv = static_cast<uint8>(max);
			if (max == 0)
				sk.id = 0;
		}
	}

	// Demonstration e Acid Terror dei giocatori (13/12/2026): danno = parte fisica (% ATK) + parte magica (% MATK),
	// sommate in battle_calc_attack. Niente Fire Bottle / Acid Bottle (skill.cpp).
	inline constexpr int32 DEMONSTRATION_ATK[5] = { 120, 140, 160, 180, 200 };
	inline constexpr int32 DEMONSTRATION_MATK[5] = { 200, 230, 260, 290, 320 };
	inline constexpr int32 ACIDTERROR_ATK[5] = { 140, 180, 220, 260, 300 };
	inline constexpr int32 ACIDTERROR_MATK[5] = { 300, 330, 360, 390, 420 };
	inline bool skill_ibrida(uint16 skill_id) {
		return skill_id == AM_DEMONSTRATION || skill_id == AM_ACIDTERROR;
	}

	// Venom Splasher: probabilita' (% per livello) che un nemico che esplode sparga il veleno nel 3x3 (venomsplasher.cpp)
	inline constexpr int32 SPLASHER_SPARGE_PER_LV = 4;
	// Venom Splasher (14/12/2026): ogni nemico avvelenato esplode nel 3x3; un nemico prende un colpo per esplosione
	// che lo tocca, al massimo SPLASHER_COLPI_MAX. Danno per colpo in centesimi di %: base + per livello + per livello
	// di Poison React, solo con il buff di Poison React attivo, al livello con cui e' stato lanciato
	// (Lv 10 + Poison React 10 = 312,5% a colpo, 1250% con 4 colpi).
	inline constexpr int32 SPLASHER_COLPI_MAX = 4;
	inline constexpr int32 SPLASHER_BASE = 20000;
	inline constexpr int32 SPLASHER_PER_LV = 1000;
	inline constexpr int32 SPLASHER_PER_POISONREACT = 125;
	// Poison React (14/12/2026): contrattacchi con Envenom = livello (1..10; in rAthena livello / 2). Durata in skill_db.
	inline constexpr int32 POISONREACT_CONTATORI_PER_LV = 1;
	// Napalm Beat: % MATK per livello, +50% contro i non morti (come Soul Strike)
	inline constexpr int32 NAPALMBEAT_RATIO[10] = { 210, 220, 230, 240, 250, 260, 270, 280, 290, 300 };
	inline constexpr int32 NAPALMBEAT_UNDEAD_BONUS = 50;
	// Soul Strike: % MATK per colpo
	inline constexpr int32 SOULSTRIKE_RATIO = 150;
	// Fire Pillar: danno in piu' in % (esplosione 5x5 in db/import/skill_db.yml)
	inline constexpr int32 FIREPILLAR_BONUS = 25;
	// Sightrasher: 220% ... 400% MATK
	inline constexpr int32 SIGHTRASHER_BASE = 200;
	inline constexpr int32 SIGHTRASHER_PER_LV = 20;
	// Weaponry Research: ATK per livello, all'inizio della formula come le altre mastery (con tutte le armi)
	inline constexpr int32 WEAPONRESEARCH_ATK_PER_LV = 2;

	// ----- Proposte accettate il 16/12/2026 -----
	// Napalm Vulcan: % MATK per colpo (rAthena: 125%)
	inline constexpr int32 NAPALMVULCAN_RATIO = 200;
	// Mind Breaker dei giocatori: MATK in piu' per livello (10 ... 30%), riesce sempre (mindbreaker.cpp)
	inline constexpr int32 MINDBREAKER_MATK_BASE = 5;
	inline constexpr int32 MINDBREAKER_MATK_PER_LV = 5;
	// Skill su cui Poem of Bragi toglie al massimo questa % del ritardo
	inline constexpr int32 BRAGI_RITARDO_MAX = 50;
	// Acid Demonstration: Bragi non ha effetto, ne' sul lancio ne' sul ritardo (0,75 s fissi in skill_db)
	inline bool bragi_escluso(uint16 skill_id) {
		return skill_id == CR_ACIDDEMONSTRATION;
	}
	inline int32 bragi_lancio(uint16 skill_id, int32 riduzione) {
		return bragi_escluso(skill_id) ? 0 : riduzione;
	}
	inline int32 bragi_ritardo(uint16 skill_id, int32 riduzione) {
		if (bragi_escluso(skill_id))
			return 0;
		return skill_id == CG_ARROWVULCAN ? std::min(riduzione, BRAGI_RITARDO_MAX) : riduzione;
	}
	// Weapon Refine: 5 livelli, ognuno arriva a +2 (Lv 1: +2 ... Lv 5: +10)
	inline int32 weaponrefine_max(int32 skill_lv) {
		return std::min(2 * skill_lv, 10);
	}

	// Fluid Harmony: una skill per il Bard e una per la Dancer, con l'area, l'animazione e la musica di Poem of Bragi
	// o di Service for You, ma da' tutti e due i buff al livello 10 (skill_unitsetting, skill_unit_onplace/onleft)
	inline constexpr uint16 BA_FLUIDHARMONY = 4904;
	inline constexpr uint16 DC_FLUIDHARMONY = 4905;
	inline constexpr uint16 FLUIDHARMONY_LV = 10;
	inline bool fluid_harmony(uint16 skill_id) {
		return skill_id == BA_FLUIDHARMONY || skill_id == DC_FLUIDHARMONY;
	}
	// Skill che il client deve mostrare quando parte (animazione e musica)
	inline uint16 canzone_vista(uint16 skill_id) {
		if (skill_id == BA_FLUIDHARMONY)
			return BA_POEMBRAGI;
		return skill_id == DC_FLUIDHARMONY ? DC_SERVICEFORYOU : skill_id;
	}

	// Canzoni e danze classiche (13/12/2026, Adaptation tolta): mentre si canta il giocatore puo' usare
	// un'altra canzone o danza o una skill d'attacco, e la canzone in corso si ferma.
	// Encore (16/12/2026) mentre si canta ferma la canzone e basta; da fermi rifa' l'ultima, come sempre.
	// Musical Strike e Throw Arrow si usano cantando senza fermarla; rilanciare la stessa canzone la ferma.
	inline bool canzone_ferma_con(uint16 skill_id) {
		if (skill_get_inf2_(skill_id, { INF2_ISSONG, INF2_ISENSEMBLE }))
			return true;
		if (skill_id == BA_MUSICALSTRIKE || skill_id == DC_THROWARROW)
			return false;
		return skill_get_type(skill_id) != BF_NONE && !skill_get_nk(skill_id, NK_NODAMAGE);
	}

	// Chiamata quando una skill del giocatore sta per partire (unit_skilluse_id2 / pos2, controlli superati).
	// false = la skill non parte (era la stessa canzone o Encore: e' bastato fermarla).
	inline bool canzone_prima_della_skill(map_session_data& sd, uint16 skill_id) {
		status_change_entry* dancing = sd.sc.getSCE(SC_DANCING);
		if (dancing == nullptr)
			return true;
		bool stessa = static_cast<uint16>(dancing->val1 & 0xFFFF) == skill_id || skill_id == BD_ENCORE;
		if (stessa || canzone_ferma_con(skill_id))
			status_change_end(&sd, SC_DANCING);
		return !stessa;
	}

	// Le canzoni di supporto valgono anche per chi le canta (solo giocatori)
	inline bool canzone_su_se_stessi(const block_list* bl, int32 unit_id) {
		return bl->type == BL_PC && unit_id != UNT_DISSONANCE && unit_id != UNT_UGLYDANCE;
	}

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
			// 13/12/2026: Iron Hand (knuckle e mani nude), Dancing Lesson, Axe Mastery, Katar Mastery
			case W_FIST:
			case W_KNUCKLE:
				lv = pc_checkskill(sd, MO_IRONHAND);
				break;
			case W_WHIP:
				lv = pc_checkskill(sd, DC_DANCINGLESSON);
				break;
			case W_1HAXE:
			case W_2HAXE:
				lv = pc_checkskill(sd, AM_AXEMASTERY);
				break;
			case W_KATAR:
				lv = pc_checkskill(sd, AS_KATAR);
				break;
		}
		return MASTERY_ATK_PER_LV * lv + WEAPONRESEARCH_ATK_PER_LV * pc_checkskill(sd, BS_WEAPONRESEARCH);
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
