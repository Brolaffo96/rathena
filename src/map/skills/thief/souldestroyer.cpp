// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#include "souldestroyer.hpp"

#include <config/core.hpp>

#include <custom/projectnt_skills.hpp>

#include "map/status.hpp"

SkillSoulDestroyer::SkillSoulDestroyer() : SkillImplRecursiveDamageSplash(ASC_BREAKER) {
}

void SkillSoulDestroyer::castendDamageId(block_list* src, block_list* target, uint16 skill_lv, t_tick tick, int32& flag) const {
	// Project NT: area 3x3 attorno al bersaglio, solo per i giocatori
	if (projectnt::is_player(src))
		SkillImplRecursiveDamageSplash::castendDamageId(src, target, skill_lv, tick, flag);
	else
		skill_attack(BF_WEAPON, src, src, target, getSkillId(), skill_lv, tick, flag);
}

int16 SkillSoulDestroyer::getSplashSearchSize(block_list* src, uint16 skill_lv) const {
	return projectnt::SOULDESTROYER_SPLASH;
}

void SkillSoulDestroyer::calculateSkillRatio(const Damage *wd, const block_list *src, const block_list *target, uint16 skill_lv, int32 &skillratio, int32 mflag) const {
#ifdef RENEWAL
	const status_data* sstatus = status_get_status_data(*src);

	skillratio += -100 + 150 * skill_lv + sstatus->str + sstatus->int_; // !TODO: Confirm stat modifier
	RE_LVL_DMOD(100);
#else
	// Pre-Renewal: skill ratio for weapon part of damage [helvetica]
	skillratio += -100 + 100 * skill_lv;
#endif
}
