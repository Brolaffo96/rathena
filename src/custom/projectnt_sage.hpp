// Project NT: skill del Sage cambiate dal foglio "Project NT - Skill" (proposte accettate, 15/12/2026)
//  - Advanced Book: MATK +3 per livello con i libri (niente piu' danno aggiunto alla fine), ASPD invariata
//  - Free Cast: velocita' di movimento mentre si lancia +10% a ogni livello (40% al Lv 1, 85% al Lv 10)
//  - Auto Spell: tabella nuova (sotto), probabilita' raddoppiata; tolti Napalm Beat e Frost Diver
//  - Endow (Flare Launcher, Frost Weapon, Lightning Loader, Seismic Weapon): 1 livello, come il vecchio Lv 5
//    (100%, 30 minuti; durata in db/import/skill_db.yml, livelli in db/import/skill_tree.yml)
//  - Dispell: sui giocatori 10/15/20/25/30%; toglie anche Chemical Protection
#pragma once

#include <common/cbasetypes.hpp>

#include <map/map.hpp>
#include <map/pc.hpp>
#include <map/skill.hpp>
#include <map/status.hpp>

namespace projectnt::sage {

	// Advanced Book: MATK aggiunta con i libri (in sd->bonus.ematk, chiamata da status_calc_pc)
	inline void advanced_book_matk(map_session_data* sd) {
		int32 lv = pc_checkskill(sd, SA_ADVANCEDBOOK);
		if (lv > 0 && sd->status.weapon == W_BOOK)
			sd->bonus.ematk += 3 * lv;
	}

	// Free Cast: speed_rate di status_calc_speed (100 = velocita' normale, 200 = meta')
	// Originale: 175 - 5 * lv (30% al Lv 1 ... 75% al Lv 10); ora 10% in piu' a ogni livello.
	inline int32 free_cast_speed_rate(int32 lv) {
		return 165 - 5 * lv;
	}

	// Auto Spell: livello di Auto Spell da cui la skill compare nella lista e livello lanciato
	// (sempre limitato al livello che il giocatore conosce, skill_autospell).
	struct AutoSpell {
		uint16 skill_id;
		uint16 da_livello;        // compare nella lista da questo livello di Auto Spell
		uint16 livelli[10];       // livello lanciato per Auto Spell 1..10 (0 = non disponibile)
	};

	inline constexpr AutoSpell AUTOSPELL[] = {
		{ MG_COLDBOLT,      1, { 4, 7, 7, 7, 7, 7, 7, 7, 7, 7 } },
		{ MG_FIREBOLT,      1, { 4, 7, 7, 7, 7, 7, 7, 7, 7, 7 } },
		{ MG_LIGHTNINGBOLT, 1, { 4, 7, 7, 7, 7, 7, 7, 7, 7, 7 } },
		{ WZ_EARTHSPIKE,    3, { 0, 0, 2, 4, 4, 4, 4, 4, 4, 4 } },
		{ MG_SOULSTRIKE,    5, { 0, 0, 0, 0, 5, 10, 10, 10, 10, 10 } },
		{ MG_FIREBALL,      7, { 0, 0, 0, 0, 0, 0, 2, 4, 4, 4 } }, // Fire Ball ha 5 livelli (Simone, 15/12/2026)
		{ MG_THUNDERSTORM,  9, { 0, 0, 0, 0, 0, 0, 0, 0, 5, 5 } },
		{ WZ_HEAVENDRIVE,  10, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 2 } },
	};

	// Livello lanciato da Auto Spell, 0 se la skill non e' nella lista a quel livello
	inline uint16 autospell_livello(uint16 skill_id, uint16 autospell_lv) {
		if (autospell_lv < 1)
			return 0;
		uint16 i = autospell_lv > 10 ? 9 : autospell_lv - 1;
		for (const AutoSpell& a : AUTOSPELL)
			if (a.skill_id == skill_id)
				return a.livelli[i];
		return 0;
	}

	// Probabilita' di lancio (val4 di SC_AUTOSPELL): l'originale 5 + 2 * lv raddoppiata
	inline int32 autospell_probabilita(int32 lv) {
		return 10 + 4 * lv;
	}

	// Endow: un solo livello, riesce sempre (era 60 + 10 * lv: 100% solo dal Lv 4)
	inline int32 endow_probabilita(uint16 /*skill_lv*/) {
		return 100;
	}

	// Dispell: probabilita' (era 50 + 10 * lv per tutti); sui giocatori 10% + 5% per livello
	inline int32 dispell_probabilita(const block_list* target, uint16 skill_lv) {
		if (target != nullptr && target->type == BL_PC)
			return 5 + 5 * skill_lv;
		return 50 + 10 * skill_lv;
	}

	// Dispell toglie anche le protezioni dell'Alchemist e del Creator (normalmente NoDispell)
	inline bool dispell_anche(sc_type type) {
		switch (type) {
			case SC_CP_WEAPON:
			case SC_CP_SHIELD:
			case SC_CP_ARMOR:
			case SC_CP_HELM:
				return true;
			default:
				return false;
		}
	}

}
