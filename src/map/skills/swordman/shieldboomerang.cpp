// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#include "shieldboomerang.hpp"

#include <config/core.hpp>

#include <custom/projectnt_skills.hpp>

SkillShieldBoomerang::SkillShieldBoomerang() : WeaponSkillImpl(CR_SHIELDBOOMERANG) {
}

void SkillShieldBoomerang::calculateSkillRatio(const Damage* wd, const block_list* src, const block_list* target, uint16 skill_lv, int32& base_skillratio, int32 mflag) const {
	// Project NT
	if (projectnt::is_player(src)) {
		base_skillratio += projectnt::by_level(projectnt::SHIELDBOOMERANG_RATIO, skill_lv) - 100;
		return;
	}

#ifdef RENEWAL
	base_skillratio += -100 + skill_lv * 80;
#else
	base_skillratio += 30 * skill_lv;
#endif
}

void SkillShieldBoomerang::modifyElement(const Damage& dmg, const block_list& src, const block_list& target, uint16 skill_lv, int32& element, int32 flag) const {
#ifdef RENEWAL
	// flag 1 means the element should be calculated for damage only
	if (flag & 1)
		element = ELE_NEUTRAL;
#endif
}
