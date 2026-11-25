// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#include "spearboomerang.hpp"

#include <custom/projectnt_skills.hpp>

SkillSpearBoomerang::SkillSpearBoomerang() : WeaponSkillImpl(KN_SPEARBOOMERANG) {
}

void SkillSpearBoomerang::calculateSkillRatio(const Damage* wd, const block_list* src, const block_list* target, uint16 skill_lv, int32& base_skillratio, int32 mflag) const {
	// Project NT
	if (projectnt::is_player(src)) {
		base_skillratio += projectnt::by_level(projectnt::SPEARBOOMERANG_RATIO, skill_lv) - 100;
		return;
	}

	base_skillratio += 50 * skill_lv;
}
