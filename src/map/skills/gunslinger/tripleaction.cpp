// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#include "tripleaction.hpp"

#include <custom/projectnt_skills.hpp>

SkillTripleAction::SkillTripleAction() : WeaponSkillImpl(GS_TRIPLEACTION) {
}

void SkillTripleAction::calculateSkillRatio(const Damage *wd, const block_list *src, const block_list *target, uint16 skill_lv, int32 &base_skillratio, int32 mflag) const {
	if (projectnt::is_player(src)) // Project NT: 200% per colpo
		base_skillratio += projectnt::TRIPLEACTION_RATIO - 100;
	else
		base_skillratio += 50 * skill_lv;
}
