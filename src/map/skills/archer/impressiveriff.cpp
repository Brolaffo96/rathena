// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#include "impressiveriff.hpp"

#include <config/core.hpp>

#include <custom/projectnt_song.hpp>

SkillImpressiveRiff::SkillImpressiveRiff() : SkillImpl(BA_ASSASSINCROSS) {
}

void SkillImpressiveRiff::castendNoDamageId(block_list *src, block_list *target, uint16 skill_lv, t_tick tick, int32& flag) const {
#ifdef RENEWAL
	skill_castend_song(src, getSkillId(), skill_lv, tick);
#else
	projectnt::cast_song(src, getSkillId(), skill_lv);
#endif
}

void SkillImpressiveRiff::castendPos2(block_list* src, int32 x, int32 y, uint16 skill_lv, t_tick tick, int32& flag) const {
#ifndef RENEWAL
	// Project NT: niente area, buff di party
	projectnt::cast_song(src, getSkillId(), skill_lv);
#endif
}
