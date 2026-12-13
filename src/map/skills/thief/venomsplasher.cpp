// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#include "venomsplasher.hpp"

#include <config/core.hpp>

#include "map/clif.hpp"
#include "map/pc.hpp"
#include "map/status.hpp"

#include <custom/projectnt_skills.hpp>

// Project NT (13/12/2026): per i giocatori Venom Splasher colpisce subito tutti i nemici avvelenati nell'area
// attorno all'assassino (SplashArea 7 = 15x15 in db/import/skill_db.yml), senza Red Gemstone e senza attesa.
// Ogni nemico colpito ha il 4% per livello di spargere il veleno nel 3x3 attorno a se'.
namespace {
	int32 splasher_veleno_sub(block_list* bl, va_list ap) {
		block_list* src = va_arg(ap, block_list*);
		int32 skill_lv = va_arg(ap, int32);
		if (status_isdead(*bl) || battle_check_target(src, bl, BCT_ENEMY) <= 0)
			return 0;
		sc_start2(src, bl, SC_POISON, 100, skill_lv, src->id, skill_get_time2(AS_SPLASHER, skill_lv));
		return 1;
	}

	int32 splasher_sub(block_list* bl, va_list ap) {
		block_list* src = va_arg(ap, block_list*);
		int32 skill_lv = va_arg(ap, int32);
		t_tick tick = va_arg(ap, t_tick);
		status_change* tsc = status_get_sc(bl);
		if (status_isdead(*bl) || tsc == nullptr || (!tsc->getSCE(SC_POISON) && !tsc->getSCE(SC_DPOISON))
				|| battle_check_target(src, bl, BCT_ENEMY) <= 0)
			return 0;
		skill_attack(BF_WEAPON, src, src, bl, AS_SPLASHER, skill_lv, tick, SD_ANIMATION);
		if (!status_isdead(*bl) && rnd() % 100 < projectnt::SPLASHER_SPARGE_PER_LV * skill_lv)
			map_foreachinallrange(splasher_veleno_sub, bl, 1, BL_CHAR, src, skill_lv);
		return 1;
	}
}

SkillVenomSplasher::SkillVenomSplasher() : SkillImplRecursiveDamageSplash(AS_SPLASHER) {
}

void SkillVenomSplasher::calculateSkillRatio(const Damage *wd, const block_list *src, const block_list *target, uint16 skill_lv, int32 &base_skillratio, int32 mflag) const {
	const map_session_data* sd = BL_CAST( BL_PC, src );

#ifdef RENEWAL
	base_skillratio += -100 + 400 + 100 * skill_lv;
#else
	base_skillratio += 400 + 50 * skill_lv;
#endif
	if(sd)
		base_skillratio += 20 * pc_checkskill(sd,AS_POISONREACT);
}

void SkillVenomSplasher::castendNoDamageId(block_list *src, block_list *target, uint16 skill_lv, t_tick tick, int32& flag) const {
	status_data* tstatus = status_get_status_data(*target);
	sc_type type = skill_get_sc(getSkillId());
	map_session_data* sd = BL_CAST( BL_PC, src );

	if (sd != nullptr) { // Project NT
		clif_skill_nodamage(src, *src, getSkillId(), skill_lv);
		map_foreachinallrange(splasher_sub, src, skill_get_splash(getSkillId(), skill_lv), BL_CHAR, src, static_cast<int32>(skill_lv), tick);
		return;
	}

	if( status_has_mode(tstatus,MD_STATUSIMMUNE)
	// Renewal dropped the 3/4 hp requirement
#ifndef RENEWAL
		|| tstatus-> hp > tstatus->max_hp*3/4
#endif
			) {
		if (sd) {
			clif_skill_fail( *sd, getSkillId() );
		}
		return;
	}
	clif_skill_nodamage(src,*target,getSkillId(),skill_lv,
		sc_start4(src,target,type,100,skill_lv,getSkillId(),src->id,skill_get_time(getSkillId(),skill_lv),1000));
}

void SkillVenomSplasher::castendDamageId(block_list* src, block_list* target, uint16 skill_lv, t_tick tick, int32& flag) const {
	SkillImplRecursiveDamageSplash::castendDamageId(src, target, skill_lv, tick, flag);

	if (!(flag & 1)) {
		// Don't consume a second gemstone.
		flag |= SKILL_NOCONSUME_REQ;
	}
}

int16 SkillVenomSplasher::getSearchSize(block_list* src, uint16 skill_lv) const {
	// Venom Splasher uses a different range for searching than for splashing
	return 1;
}

void SkillVenomSplasher::applyAdditionalEffects(block_list *src, block_list *target, uint16 skill_lv, t_tick tick, int32 attack_type, enum damage_lv dmg_lv) const {
	sc_start2(src, target, SC_POISON, 100, skill_lv, src->id, skill_get_time2(getSkillId(), skill_lv));
}
