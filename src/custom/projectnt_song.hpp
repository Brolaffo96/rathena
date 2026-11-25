// Project NT: Poem of Bragi e Service for You uniti in un solo buff di party.
// Ogni bonus e' uno status separato, con la propria durata. La forza del bonus e' in val1:
// il server scarta da solo un valore piu' debole, sostituisce con uno piu' forte e rinnova a parita'.
#pragma once

#include "map/clif.hpp"
#include "map/party.hpp"
#include "map/pc.hpp"
#include "map/skill.hpp"
#include "map/status.hpp"

namespace projectnt {
	struct s_song_bonus {
		int32 cast, delay, max_sp, sp_cost;
	};

	inline int32 song_sub(block_list* bl, va_list ap) {
		block_list* src = va_arg(ap, block_list*);
		const s_song_bonus* bonus = va_arg(ap, const s_song_bonus*);
		t_tick duration = va_arg(ap, t_tick);

		if (status_isdead(*bl))
			return 0;

		sc_start(src, bl, SC_NT_BRAGICAST, 100, bonus->cast, duration);
		sc_start(src, bl, SC_NT_BRAGIDELAY, 100, bonus->delay, duration);
		sc_start(src, bl, SC_NT_SERVICEMAXSP, 100, bonus->max_sp, duration);
		sc_start(src, bl, SC_NT_SERVICECOST, 100, bonus->sp_cost, duration);
		return 1;
	}

	inline int32 song_single(int32 (*func)(block_list*, va_list), block_list* bl, ...) {
		va_list ap;

		va_start(ap, bl);
		int32 result = func(bl, ap);
		va_end(ap);
		return result;
	}

	inline void cast_song(block_list* src, uint16 skill_id, uint16 skill_lv) {
		map_session_data* sd = BL_CAST(BL_PC, src);

		if (sd == nullptr)
			return;

		const status_data* status = status_get_status_data(*src);
		// Vale la maestria della propria classe
		int32 lesson = std::max<int32>(pc_checkskill(sd, BA_MUSICALLESSON), pc_checkskill(sd, DC_DANCINGLESSON));
		s_song_bonus bonus;

		// Stesse formule delle due skill originali
		bonus.cast = 3 * skill_lv + status->dex / 10 + lesson;
		bonus.delay = (skill_lv < 10 ? 3 * skill_lv : 50) + status->int_ / 5 + 2 * lesson;
		bonus.max_sp = 15 + skill_lv + status->int_ / 10 + lesson / 2;
		bonus.sp_cost = 20 + 3 * skill_lv + status->int_ / 10 + lesson / 2;

		t_tick duration = skill_get_time(skill_id, skill_lv);
		const s_song_bonus* bonus_ptr = &bonus;

		clif_skill_nodamage(src, *src, skill_id, skill_lv);
		// Serve a Encore
		sd->skill_id_dance = skill_id;
		sd->skill_lv_dance = skill_lv;

		if (sd->status.party_id == 0)
			song_single(song_sub, src, src, bonus_ptr, duration);
		else
			party_foreachsamemap(song_sub, sd, AREA_SIZE, src, bonus_ptr, duration);
	}
}
