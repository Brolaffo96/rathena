// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#include "envenom.hpp"

#include <custom/projectnt_skills.hpp>

#include "map/clif.hpp"
#include "map/pc.hpp"
#include "map/status.hpp"

SkillEnvenom::SkillEnvenom() : SkillImplRecursiveDamageSplash(TF_POISON) {
}

void SkillEnvenom::castendDamageId(block_list* src, block_list* target, uint16 skill_lv, t_tick tick, int32& flag) const {
	// Project NT: area 5x5 attorno al bersaglio, solo per i giocatori
	if (projectnt::is_player(src))
		SkillImplRecursiveDamageSplash::castendDamageId(src, target, skill_lv, tick, flag);
	else
		skill_attack(BF_WEAPON, src, src, target, getSkillId(), skill_lv, tick, flag);
}

int16 SkillEnvenom::getSplashSearchSize(block_list* src, uint16 skill_lv) const {
	return projectnt::ENVENOM_SPLASH;
}

void SkillEnvenom::applyAdditionalEffects(block_list *src, block_list *target, uint16 skill_lv, t_tick tick, int32 attack_type, enum damage_lv dmg_lv) const {
	map_session_data *sd = BL_CAST(BL_PC, src);
	// Project NT: il messaggio di fallimento appare solo per il bersaglio principale
	if (!sc_start2(src, target, SC_POISON, (4 * skill_lv + 10), skill_lv, src->id, skill_get_time2(getSkillId(), skill_lv)) && sd && skill_area_temp[1] == target->id)
		clif_skill_fail(*sd, getSkillId());
}
