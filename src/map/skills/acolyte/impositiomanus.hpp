// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#pragma once

#include <config/core.hpp>

#include "../skill_impl.hpp"

// Project NT: buff di party anche in Pre-Renewal
class SkillImpositioManus : public SkillImpl {
public:
	SkillImpositioManus();

	void castendNoDamageId(block_list* src, block_list* target, uint16 skill_lv, t_tick tick, int32& flag) const override;
};
