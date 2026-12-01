// Project NT: skill platinum del Monk (foglio "Project NT - Skill", accettate il 01/12/2026).
//  - Combo Save (MO_COMBOSAVE, interruttore): registra la combo che fai dopo un Triple Attack (da Chain Combo in poi).
//    Quando la spegni la combo resta salvata (variabile PNT_COMBO$) e te la scrive in chat.
//  - Combo Repeat (MO_COMBOREPEAT): dopo un Triple Attack esegue la combo salvata, ogni skill appena possibile
//    (finito il ritardo della precedente). Si ferma se la combo si spezza (sfere, SP, bersaglio...).
//  - Relocation Target Attack (MO_RELOCATIONATTACK, interruttore): Body Relocation si lancia su un mostro; il Monk
//    va nella cella libera accanto al mostro piu' vicina a lui e comincia subito ad attaccarlo.
// Tutte e tre si usano dal pacchetto della skill (clif_parse_skill_toid), senza passare da unit_skilluse.
// Il client le conosce da tools/projectnt/skill_client.py (NUOVE): stessi id e nomi.
#pragma once

#include <string>

#include <common/timer.hpp>

#include "map/battle.hpp"
#include "map/clif.hpp"
#include "map/map.hpp"
#include "map/pc.hpp"
#include "map/skill.hpp"
#include "map/status.hpp"
#include "map/unit.hpp"

namespace projectnt {
	// Id sotto 5500: il client scarta dall'elenco delle skill del login gli id piu' alti (0x79ee6f), e le skill
	// sparivano a ogni relog (01/12/2026: prima erano 9901-9903).
	inline constexpr uint16 MO_COMBOREPEAT = 4901;
	inline constexpr uint16 MO_COMBOSAVE = 4902;
	inline constexpr uint16 MO_RELOCATIONATTACK = 4903;

	inline constexpr int32 COMBO_REPEAT_ATTESA_MAX = 3000; // ms massimi di attesa per una skill della combo
	inline const char* COMBO_VAR = "PNT_COMBO$";

	// Skill che fanno parte di una combo dopo Triple Attack
	inline bool skill_di_combo(uint16 skill_id) {
		switch (skill_id) {
			case MO_CHAINCOMBO: case MO_COMBOFINISH: case MO_INVESTIGATE: case MO_FINGEROFFENSIVE:
			case MO_EXTREMITYFIST: case CH_TIGERFIST: case CH_CHAINCRUSH:
				return true;
		}
		return false;
	}

	inline std::string combo_testo(const std::vector<uint16>& combo) {
		std::string s;
		for (uint16 id : combo) {
			if (!s.empty())
				s += " > ";
			switch (id) {
				case MO_CHAINCOMBO: s += "Chain Combo"; break;
				case MO_COMBOFINISH: s += "Combo Finish"; break;
				case MO_INVESTIGATE: s += "Investigate"; break;
				case MO_FINGEROFFENSIVE: s += "Finger Offensive"; break;
				case MO_EXTREMITYFIST: s += "Asura Strike"; break;
				case CH_TIGERFIST: s += "Tiger Fist"; break;
				case CH_CHAINCRUSH: s += "Chain Crush"; break;
				default: s += skill_get_desc(id); break;
			}
		}
		return s;
	}

	inline std::vector<uint16> combo_salvata(map_session_data* sd) {
		std::vector<uint16> out;
		const char* v = pc_readglobalreg_str(sd, add_str(COMBO_VAR));
		for (const char* p = v; p != nullptr && *p; ) {
			int32 id = atoi(p);
			if (id > 0)
				out.push_back(static_cast<uint16>(id));
			p = strchr(p, ',');
			if (p) p++;
		}
		return out;
	}

	inline void messaggio(map_session_data* sd, const std::string& testo) {
		clif_displaymessage(sd->fd, testo.c_str());
	}

	// ---------------------------------------------------------------- Combo Save: chiamata da skill_combo()
	inline void registra_combo(map_session_data* sd, const status_change* sc, uint16 skill_id) {
		MonkState& st = sd->pnt_monk;
		if (!st.registra || st.timer != INVALID_TIMER) // durante Combo Repeat non si registra
			return;
		if (skill_id == MO_TRIPLEATTACK) {
			st.catena_aperta = true;
			st.catena.clear();
			return;
		}
		if (st.catena_aperta && skill_di_combo(skill_id) && sc != nullptr && sc->getSCE(SC_COMBO) != nullptr) {
			st.catena.push_back(skill_id);
			st.ultima = st.catena;
		}
		else if (!skill_di_combo(skill_id))
			st.catena_aperta = false;
	}

	inline void combo_save(map_session_data* sd) {
		MonkState& st = sd->pnt_monk;
		st.registra = !st.registra;
		if (st.registra) {
			st.catena_aperta = false;
			st.catena.clear();
			st.ultima.clear();
			messaggio(sd, "Combo Save ON: do a Triple Attack and your combo, then use Combo Save again to save it.");
			return;
		}
		if (st.ultima.empty()) {
			std::vector<uint16> vecchia = combo_salvata(sd);
			messaggio(sd, "Combo Save OFF: no new combo recorded." + (vecchia.empty() ? std::string() :
				" Saved combo: Triple Attack > " + combo_testo(vecchia)));
			return;
		}
		std::string v;
		for (uint16 id : st.ultima)
			v += (v.empty() ? "" : ",") + std::to_string(id);
		pc_setglobalreg_str(sd, add_str(COMBO_VAR), v.c_str());
		messaggio(sd, "Combo Save OFF. Saved combo: Triple Attack > " + combo_testo(st.ultima));
	}

	// ---------------------------------------------------------------- Combo Repeat
	inline TIMER_FUNC(combo_repeat_timer);

	inline void combo_repeat_fine(map_session_data* sd, const char* perche) {
		MonkState& st = sd->pnt_monk;
		if (st.timer != INVALID_TIMER)
			delete_timer(st.timer, combo_repeat_timer);
		st.timer = INVALID_TIMER;
		st.coda.clear();
		if (perche != nullptr)
			messaggio(sd, std::string("Combo Repeat stopped: ") + perche);
	}

	inline void combo_repeat_programma(map_session_data* sd, t_tick quando) {
		sd->pnt_monk.timer = add_timer(quando, combo_repeat_timer, sd->id, 0);
	}

	inline TIMER_FUNC(combo_repeat_timer) {
		map_session_data* sd = map_id2sd(id);
		if (sd == nullptr)
			return 0;
		MonkState& st = sd->pnt_monk;
		if (st.timer != tid)
			return 0;
		st.timer = INVALID_TIMER;
		if (st.passo >= st.coda.size() || status_isdead(*sd)) {
			combo_repeat_fine(sd, nullptr);
			return 0;
		}
		// aspetta la fine del lancio e del ritardo della skill precedente (come un giocatore velocissimo)
		if (sd->ud.skilltimer != INVALID_TIMER || DIFF_TICK(tick, sd->ud.canact_tick) < 0) {
			if (DIFF_TICK(tick, st.attesa_da) > COMBO_REPEAT_ATTESA_MAX) {
				combo_repeat_fine(sd, "too long to wait.");
				return 0;
			}
			combo_repeat_programma(sd, i64max(sd->ud.canact_tick + 1, tick + 20));
			return 0;
		}
		const status_change_entry* combo = sd->sc.getSCE(SC_COMBO);
		uint16 skill_id = st.coda[st.passo];
		uint16 lv = static_cast<uint16>(pc_checkskill(sd, skill_id));
		if (combo == nullptr) {
			combo_repeat_fine(sd, "the combo was broken.");
			return 0;
		}
		if (lv == 0) {
			combo_repeat_fine(sd, "you don't have a skill of the combo.");
			return 0;
		}
		block_list* t = map_id2bl(st.bersaglio);
		if (t == nullptr || t->m != sd->m || status_isdead(*t)) {
			combo_repeat_fine(sd, nullptr);
			return 0;
		}
		if (!unit_skilluse_id(sd, st.bersaglio, skill_id, lv)) {
			combo_repeat_fine(sd, "a skill of the combo could not be used.");
			return 0;
		}
		st.passo++;
		st.attesa_da = tick;
		combo_repeat_programma(sd, tick + 20);
		return 0;
	}

	inline void combo_repeat(map_session_data* sd) {
		MonkState& st = sd->pnt_monk;
		const status_change_entry* combo = sd->sc.getSCE(SC_COMBO);
		if (combo == nullptr || combo->val1 != MO_TRIPLEATTACK) {
			clif_skill_fail(*sd, MO_COMBOREPEAT);
			return;
		}
		std::vector<uint16> coda = combo_salvata(sd);
		if (coda.empty()) {
			messaggio(sd, "Combo Repeat: no saved combo. Record one with Combo Save first.");
			clif_skill_fail(*sd, MO_COMBOREPEAT);
			return;
		}
		combo_repeat_fine(sd, nullptr);
		st.coda = coda;
		st.passo = 0;
		st.bersaglio = combo->val2 ? combo->val2 : sd->ud.target;
		st.attesa_da = gettick();
		combo_repeat_programma(sd, st.attesa_da + 1);
	}

	// ---------------------------------------------------------------- Relocation Target Attack
	// inf di una skill come la vede il client (Body Relocation diventa "su bersaglio" con l'interruttore acceso)
	inline int32 inf_vista(const map_session_data* sd, uint16 skill_id, int32 inf) {
		if (skill_id == MO_BODYRELOCATION && sd != nullptr && sd->pnt_monk.relocation_attacco)
			return INF_ATTACK_SKILL;
		return inf;
	}

	inline void relocation_interruttore(map_session_data* sd) {
		MonkState& st = sd->pnt_monk;
		st.relocation_attacco = !st.relocation_attacco;
		if (pc_checkskill(sd, MO_BODYRELOCATION) > 0)
			clif_skillinfo(*sd, MO_BODYRELOCATION, st.relocation_attacco ? INF_ATTACK_SKILL : INF_PASSIVE_SKILL);
		messaggio(sd, st.relocation_attacco ? "Relocation Target Attack ON: use Body Relocation on a monster."
			: "Relocation Target Attack OFF: Body Relocation targets the ground again.");
	}

	inline void relocation_su_bersaglio(map_session_data* sd, uint16 skill_lv, int32 target_id) {
		block_list* t = map_id2bl(target_id);
		if (t == nullptr || t->m != sd->m || battle_check_target(sd, t, BCT_ENEMY) <= 0) {
			clif_skill_fail(*sd, MO_BODYRELOCATION);
			return;
		}
		if (DIFF_TICK(gettick(), sd->ud.canact_tick) < 0) {
			clif_skill_fail(*sd, MO_BODYRELOCATION, USESKILL_FAIL_SKILLINTERVAL);
			return;
		}
		// cella libera accanto al bersaglio, la piu' vicina al Monk
		int16 bx = -1, by = -1;
		int32 migliore = INT32_MAX;
		for (int16 dy = -1; dy <= 1; dy++) {
			for (int16 dx = -1; dx <= 1; dx++) {
				int16 x = t->x + dx, y = t->y + dy;
				if ((dx == 0 && dy == 0) || !map_getcell(t->m, x, y, CELL_CHKPASS) || map_count_oncell(t->m, x, y, BL_CHAR | BL_NPC, 1) > 0)
					continue;
				int32 d = distance_xy(sd->x, sd->y, x, y);
				if (d < migliore) {
					migliore = d;
					bx = x;
					by = y;
				}
			}
		}
		if (bx < 0) {
			clif_skill_fail(*sd, MO_BODYRELOCATION);
			return;
		}
		sd->pnt_monk.relocation_bersaglio = target_id;
		if (!unit_skilluse_pos(sd, bx, by, MO_BODYRELOCATION, skill_lv))
			sd->pnt_monk.relocation_bersaglio = 0;
	}

	// L'attacco parte appena Body Relocation e' finita: dentro la skill unit_attack non attacca ("sta lanciando")
	// e il colpo arrivava solo quando il client lo richiedeva da solo, in ritardo.
	inline TIMER_FUNC(relocation_attacca_timer) {
		map_session_data* sd = map_id2sd(id);
		if (sd == nullptr)
			return 0;
		int32 bersaglio = static_cast<int32>(data);
		block_list* t = map_id2bl(bersaglio);
		if (t == nullptr || t->m != sd->m || status_isdead(*t) || status_isdead(*sd))
			return 0;
		if (sd->ud.skilltimer != INVALID_TIMER) { // la skill non e' ancora finita
			add_timer(tick + 10, relocation_attacca_timer, id, data);
			return 0;
		}
		// rAthena tratta l'uso di una skill come un attacco: dopo Body Relocation il Monk aspetterebbe tutto il suo
		// ritardo d'attacco (ASPD) prima del primo colpo. Con Relocation Target Attack il primo colpo parte subito.
		if (DIFF_TICK(sd->ud.attackabletime, tick) > 0)
			sd->ud.attackabletime = tick;
		if (DIFF_TICK(sd->ud.canact_tick, tick) > 0)
			sd->ud.canact_tick = tick;
		unit_attack(sd, bersaglio, 1);
		return 0;
	}

	// Body Relocation riuscita (snap.cpp): se veniva da Relocation Target Attack, si attacca il bersaglio
	inline void relocation_attacca(map_session_data* sd) {
		int32 id = sd->pnt_monk.relocation_bersaglio;
		sd->pnt_monk.relocation_bersaglio = 0;
		block_list* t = map_id2bl(id);
		if (id != 0 && t != nullptr && t->m == sd->m && !status_isdead(*t))
			add_timer(gettick() + 1, relocation_attacca_timer, sd->id, id);
	}

	// ---------------------------------------------------------------- Pacchetto della skill (clif_parse_skill_toid)
	// true = gestita qui (il resto di clif_parse_skill_toid si salta)
	inline bool skill_monk_toid(map_session_data* sd, uint16 skill_id, uint16 skill_lv, int32 target_id) {
		switch (skill_id) {
			case MO_COMBOREPEAT:
			case MO_COMBOSAVE:
			case MO_RELOCATIONATTACK:
				if (pc_checkskill(sd, skill_id) <= 0 || status_isdead(*sd) || pc_cant_act(sd))
					return true;
				if (skill_id == MO_COMBOREPEAT)
					combo_repeat(sd);
				else if (skill_id == MO_COMBOSAVE)
					combo_save(sd);
				else
					relocation_interruttore(sd);
				return true;
			case MO_BODYRELOCATION:
				if (!sd->pnt_monk.relocation_attacco)
					return false;
				if (pc_checkskill(sd, MO_BODYRELOCATION) <= 0 || status_isdead(*sd) || pc_cant_act(sd))
					return true;
				relocation_su_bersaglio(sd, static_cast<uint16>(pc_checkskill(sd, MO_BODYRELOCATION)), target_id);
				return true;
		}
		return false;
	}
}
