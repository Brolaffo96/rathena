// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#include "melodystrike.hpp"

#include <config/core.hpp>

#include <custom/projectnt_skills.hpp>

SkillMelodyStrike::SkillMelodyStrike() : SkillImplRecursiveDamageSplash(BA_MUSICALSTRIKE) {
}

void SkillMelodyStrike::calculateSkillRatio(const Damage *wd, const block_list *src, const block_list *target, uint16 skill_lv, int32 &base_skillratio, int32 mflag) const {
#ifdef RENEWAL
	base_skillratio += 10 + 40 * skill_lv;
#else
	base_skillratio += -40 + 40 * skill_lv;
	// Project NT: +50% a ogni livello per i giocatori
	if (projectnt::is_player(src))
		base_skillratio += projectnt::MUSICALSTRIKE_BONUS_PER_LV;
#endif
}
