// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#include "napalmbeat.hpp"

#include <custom/projectnt_skills.hpp>

#include "map/status.hpp"

SkillNapalmBeat::SkillNapalmBeat() : SkillImplRecursiveDamageSplash(MG_NAPALMBEAT) {
}

void SkillNapalmBeat::calculateSkillRatio(const Damage *wd, const block_list *src, const block_list *target, uint16 skill_lv, int32 &base_skillratio, int32 mflag) const {
	// Project NT: 210% ... 300% MATK per i giocatori, +50% contro i non morti (13/12/2026)
	if (projectnt::is_player(src)) {
		base_skillratio += projectnt::by_level(projectnt::NAPALMBEAT_RATIO, skill_lv) - 100;
		const status_data* tstatus = status_get_status_data(*target);
		if (battle_check_undead(tstatus->race, tstatus->def_ele))
			base_skillratio += projectnt::NAPALMBEAT_UNDEAD_BONUS;
		return;
	}
	base_skillratio += -30 + 10 * skill_lv;
}

void SkillNapalmBeat::castendDamageId(block_list *src, block_list *target, uint16 skill_lv, t_tick tick, int32 &flag) const {
	SkillImplRecursiveDamageSplash::castendDamageId(src, target, skill_lv, tick, flag);
}
