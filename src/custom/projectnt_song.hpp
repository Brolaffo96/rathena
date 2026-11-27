// Project NT: canzoni di Bard e Dancer come buff di party (niente aree di performance).
//
// - Canzoni soliste: chi canta e il suo party vicino (AREA_SIZE) ricevono il buff, anche chi canta.
// - Ensemble (servono Bard e Dancer vicini, nello stesso party, come prima): buff di party.
//   Restano aree come prima quelle contro i nemici: Lullaby, Eternal Chaos, Loki's Veil,
//   Dissonance, Ugly Dance, Don't Forget Me.
// - Una canzone nuova toglie dal bersaglio i buff delle altre canzoni dello stesso gruppo
//   (Bard, Dancer, ensemble). Mr. Kim A Rich Man non toglie nulla e non viene tolto.
// - I valori sono quelli originali del Pre-Renewal (stesse formule di skill_unitsetting).
//
// Poem of Bragi e Service for You sono uniti in un solo buff (quattro status separati, SC_NT_*).
// La forza del bonus e' in val1: il server scarta da solo un valore piu' debole, sostituisce con uno
// piu' forte e rinnova a parita'. In val2 c'e' il gruppo di chi l'ha dato (Bard o Dancer).
#pragma once

#include "map/clif.hpp"
#include "map/party.hpp"
#include "map/pc.hpp"
#include "map/skill.hpp"
#include "map/status.hpp"

namespace projectnt {
	// Durata del buff di Mr. Kim A Rich Man (decisione del 27/11/2026)
	inline constexpr t_tick RICHMANKIM_DURATION = 45000;

	enum e_song_group : int32 {
		SONG_GROUP_NONE = 0,
		SONG_GROUP_BARD = 1,
		SONG_GROUP_DANCER = 2,
		SONG_GROUP_ENSEMBLE = 3,
	};

	inline e_song_group song_group(uint16 skill_id) {
		switch (skill_id) {
			case BA_WHISTLE:
			case BA_ASSASSINCROSS:
			case BA_POEMBRAGI:
			case BA_APPLEIDUN:
				return SONG_GROUP_BARD;
			case DC_HUMMING:
			case DC_FORTUNEKISS:
			case DC_SERVICEFORYOU:
				return SONG_GROUP_DANCER;
			case BD_DRUMBATTLEFIELD:
			case BD_RINGNIBELUNGEN:
			case BD_INTOABYSS:
			case BD_SIEGFRIED:
				return SONG_GROUP_ENSEMBLE;
			default: // BD_RICHMANKIM
				return SONG_GROUP_NONE;
		}
	}

	// Status dato da ogni canzone (Bragi e Service usano i quattro SC_NT_*)
	inline sc_type song_status(uint16 skill_id) {
		switch (skill_id) {
			case BA_WHISTLE:         return SC_WHISTLE;
			case BA_ASSASSINCROSS:   return SC_ASSNCROS;
			case BA_APPLEIDUN:       return SC_APPLEIDUN;
			case DC_HUMMING:         return SC_HUMMING;
			case DC_FORTUNEKISS:     return SC_FORTUNE;
			case BD_RICHMANKIM:      return SC_RICHMANKIM;
			case BD_DRUMBATTLEFIELD: return SC_DRUMBATTLE;
			case BD_RINGNIBELUNGEN:  return SC_NIBELUNGEN;
			case BD_INTOABYSS:       return SC_INTOABYSS;
			case BD_SIEGFRIED:       return SC_SIEGFRIED;
			default:                 return SC_NONE;
		}
	}

	// Vero per le canzoni che qui diventano buff di party
	inline bool is_buff_song(uint16 skill_id) {
		return skill_id == BA_POEMBRAGI || skill_id == DC_SERVICEFORYOU || song_status(skill_id) != SC_NONE;
	}

	// Toglie da bl i buff delle canzoni di un gruppo
	inline void song_clear_group(block_list* bl, e_song_group group) {
		status_change* sc = status_get_sc(bl);

		if (sc == nullptr || sc->empty())
			return;

		switch (group) {
			case SONG_GROUP_BARD:
				status_change_end(bl, SC_WHISTLE);
				status_change_end(bl, SC_ASSNCROS);
				status_change_end(bl, SC_APPLEIDUN);
				break;
			case SONG_GROUP_DANCER:
				status_change_end(bl, SC_HUMMING);
				status_change_end(bl, SC_FORTUNE);
				break;
			case SONG_GROUP_ENSEMBLE:
				status_change_end(bl, SC_DRUMBATTLE);
				status_change_end(bl, SC_NIBELUNGEN);
				status_change_end(bl, SC_INTOABYSS);
				status_change_end(bl, SC_SIEGFRIED);
				return;
			default:
				return;
		}

		// Bragi / Service: solo se li ha dati lo stesso gruppo
		for (sc_type type : { SC_NT_BRAGICAST, SC_NT_BRAGIDELAY, SC_NT_SERVICEMAXSP, SC_NT_SERVICECOST }) {
			status_change_entry* sce = sc->getSCE(type);

			if (sce != nullptr && sce->val2 == group)
				status_change_end(bl, type);
		}
	}

	struct s_song_cast {
		uint16 skill_id, skill_lv;
		e_song_group group;
		int32 val1, val2;                     // valori dello status (come sg->val1, sg->val2)
		int32 cast, delay, max_sp, sp_cost;   // solo Bragi / Service
		t_tick duration;
	};

	inline int32 song_sub(block_list* bl, va_list ap) {
		block_list* src = va_arg(ap, block_list*);
		const s_song_cast* song = va_arg(ap, const s_song_cast*);

		if (status_isdead(*bl))
			return 0;

		song_clear_group(bl, song->group);

		switch (song->skill_id) {
			case BA_POEMBRAGI:
			case DC_SERVICEFORYOU:
				sc_start2(src, bl, SC_NT_BRAGICAST, 100, song->cast, song->group, song->duration);
				sc_start2(src, bl, SC_NT_BRAGIDELAY, 100, song->delay, song->group, song->duration);
				sc_start2(src, bl, SC_NT_SERVICEMAXSP, 100, song->max_sp, song->group, song->duration);
				sc_start2(src, bl, SC_NT_SERVICECOST, 100, song->sp_cost, song->group, song->duration);
				break;
			case BA_APPLEIDUN: {
				// Max HP calcolati da status_change_start; in piu' una cura come un colpo dell'area originale
				sc_start(src, bl, SC_APPLEIDUN, 100, song->skill_lv, song->duration);
				int32 heal = skill_calc_heal(src, bl, BA_APPLEIDUN, song->skill_lv, true);

				if (heal > 0) {
					clif_skill_nodamage(src, *bl, AL_HEAL, heal);
					status_heal(bl, heal, 0, 0);
				}
				break;
			}
			default:
				sc_start4(src, bl, song_status(song->skill_id), 100, song->skill_lv, song->val1, song->val2, 0, song->duration);
				break;
		}
		return 1;
	}

	inline int32 song_single(int32 (*func)(block_list*, va_list), block_list* bl, ...) {
		va_list ap;

		va_start(ap, bl);
		int32 result = func(bl, ap);
		va_end(ap);
		return result;
	}

	// Lancia una canzone come buff di party.
	// ignore_partner: per @buffs, l'ensemble parte anche senza il compagno.
	inline void cast_song(block_list* src, uint16 skill_id, uint16 skill_lv, bool ignore_partner = false) {
		map_session_data* sd = BL_CAST(BL_PC, src);

		if (sd == nullptr || !is_buff_song(skill_id))
			return;

		// Ensemble: il compagno deve essere ancora accanto alla fine del lancio (livello = media dei due)
		if (skill_get_inf2(skill_id, INF2_ISENSEMBLE) && !ignore_partner &&
			skill_check_pc_partner(sd, skill_id, &skill_lv, 1, 0) < 1) {
			clif_skill_fail(*sd, skill_id);
			return;
		}

		const status_data* status = status_get_status_data(*src);
		int32 music = pc_checkskill(sd, BA_MUSICALLESSON);
		int32 dance = pc_checkskill(sd, DC_DANCINGLESSON);
		s_song_cast song = {};

		song.skill_id = skill_id;
		song.skill_lv = skill_lv;
		song.group = song_group(skill_id);
		song.duration = skill_get_time(skill_id, skill_lv);

		// Stesse formule di skill_unitsetting (Pre-Renewal)
		switch (skill_id) {
			case BA_WHISTLE:
				song.val1 = skill_lv + status->agi / 10 + music / 2; // Flee
				song.val2 = (skill_lv + 1) / 2 + status->luk / 30 + music / 5; // Perfect Dodge
				break;
			case BA_ASSASSINCROSS:
				song.val1 = (5 + skill_lv + status->agi / 20 + music / 2) * 10; // ASPD (1000 = 100%)
				break;
			case DC_HUMMING:
				song.val1 = 1 + 2 * skill_lv + status->dex / 10 + dance; // HIT
				break;
			case DC_FORTUNEKISS:
				song.val1 = (10 + skill_lv + status->luk / 10) * 10 + 5 * dance; // Critico (10 = 1)
				break;
			case BA_POEMBRAGI:
			case DC_SERVICEFORYOU: {
				// Vale la maestria della propria classe
				int32 lesson = std::max<int32>(music, dance);

				song.cast = 3 * skill_lv + status->dex / 10 + lesson;
				song.delay = (skill_lv < 10 ? 3 * skill_lv : 50) + status->int_ / 5 + 2 * lesson;
				song.max_sp = 15 + skill_lv + status->int_ / 10 + lesson / 2;
				song.sp_cost = 20 + 3 * skill_lv + status->int_ / 10 + lesson / 2;
				break;
			}
			case BD_DRUMBATTLEFIELD:
				song.val1 = (skill_lv + 1) * 25; // ATK
				song.val2 = (skill_lv + 1) * 2; // DEF
				break;
			case BD_RINGNIBELUNGEN:
				song.val1 = (skill_lv + 2) * 25; // ATK con armi di livello 4
				break;
			case BD_RICHMANKIM:
				song.val1 = 25 + 11 * skill_lv; // EXP in piu' (%)
				song.duration = RICHMANKIM_DURATION;
				break;
			case BD_SIEGFRIED:
				song.val1 = 55 + skill_lv * 5; // Resistenza agli elementi
				song.val2 = skill_lv * 10; // Resistenza agli stati
				break;
			// BA_APPLEIDUN: Max HP calcolati in status_change_start, cura in song_sub
			// BD_INTOABYSS: niente valori
		}

		const s_song_cast* song_ptr = &song;

		clif_skill_nodamage(src, *src, skill_id, skill_lv);
		// Serve a Encore
		sd->skill_id_dance = skill_id;
		sd->skill_lv_dance = skill_lv;

		if (sd->status.party_id == 0)
			song_single(song_sub, src, src, song_ptr);
		else
			party_foreachsamemap(song_sub, sd, AREA_SIZE, src, song_ptr);
	}
}
