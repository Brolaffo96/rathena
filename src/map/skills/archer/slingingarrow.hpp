// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#pragma once

#include "../skill_impl.hpp"

// Project NT: area 3x3 con il danno diviso fra i bersagli (13/12/2026)
class SkillSlingingArrow : public SkillImplRecursiveDamageSplash {
public:
	SkillSlingingArrow();

	void calculateSkillRatio(const Damage *wd, const block_list *src, const block_list *target, uint16 skill_lv, int32 &base_skillratio, int32 mflag) const override;
};
