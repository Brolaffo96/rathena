// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#include "holylight.hpp"

#include <custom/projectnt_skills.hpp>

#include "../../clif.hpp"
#include "../../pc.hpp"
#include "../../status.hpp"

SkillHolyLight::SkillHolyLight() : SkillImplRecursiveDamageSplash(AL_HOLYLIGHT) {
}

void SkillHolyLight::castendDamageId(block_list *src, block_list *target, uint16 skill_lv, t_tick tick, int32& flag) const {
	// Project NT: area attorno al bersaglio, solo per i giocatori
	if (projectnt::is_player(src))
		SkillImplRecursiveDamageSplash::castendDamageId(src, target, skill_lv, tick, flag);
	else
		splashDamage(src, target, skill_lv, tick, flag);
}

int16 SkillHolyLight::getSplashSearchSize(block_list* src, uint16 skill_lv) const {
	return projectnt::HOLYLIGHT_SPLASH;
}

int64 SkillHolyLight::splashDamage(block_list* src, block_list* target, uint16 skill_lv, t_tick tick, int32 flag) const {
	status_change_end(target, SC_P_ALTER);
	return skill_attack(BF_MAGIC, src, src, target, getSkillId(), skill_lv, tick, flag);
}

void SkillHolyLight::calculateSkillRatio(const Damage* wd, const block_list* src, const block_list* target, uint16 skill_lv, int32& base_skillratio, int32 mflag) const {
	const map_session_data* sd = BL_CAST(BL_PC, src);

	base_skillratio += sd != nullptr ? projectnt::HOLYLIGHT_RATIO - 100 : 25;
	if (sd && sd->sc.getSCE(SC_SPIRIT) && sd->sc.getSCE(SC_SPIRIT)->val2 == SL_PRIEST)
		base_skillratio *= 5; //Does 5x damage include bonuses from other skills?
}
