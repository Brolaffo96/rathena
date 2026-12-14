// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#include "venomsplasher.hpp"

#include <config/core.hpp>

#include "map/clif.hpp"
#include "map/pc.hpp"
#include "map/status.hpp"

#include <algorithm>
#include <cstdlib>
#include <vector>

#include <custom/projectnt_skills.hpp>

// Project NT: per i giocatori Venom Splasher fa esplodere subito tutti i nemici avvelenati nell'area attorno
// all'assassino (SplashArea 7 = 15x15 in db/import/skill_db.yml), senza Red Gemstone e senza attesa.
// (14/12/2026) Ogni esplosione colpisce il 3x3 attorno al nemico avvelenato (anche i nemici non avvelenati); un nemico
// prende un colpo per ogni esplosione che lo tocca, al massimo SPLASHER_COLPI_MAX, mostrati come combo. Il veleno di
// chi esplode resta. Ogni esplosione ha il 4% per livello di spargere il veleno nel 3x3 attorno a se'.
namespace {
	int32 g_colpi = 0; // colpi del bersaglio di skill_attack in corso (modifyDamageData)

	int32 splasher_veleno_sub(block_list* bl, va_list ap) {
		block_list* src = va_arg(ap, block_list*);
		int32 skill_lv = va_arg(ap, int32);
		if (status_isdead(*bl) || battle_check_target(src, bl, BCT_ENEMY) <= 0)
			return 0;
		sc_start2(src, bl, SC_POISON, 100, skill_lv, src->id, skill_get_time2(AS_SPLASHER, skill_lv));
		return 1;
	}

	// Nemici vivi attorno all'assassino: tutti in "nemici", gli avvelenati anche in "esplosioni"
	int32 splasher_raccogli_sub(block_list* bl, va_list ap) {
		block_list* src = va_arg(ap, block_list*);
		std::vector<block_list*>* nemici = va_arg(ap, std::vector<block_list*>*);
		std::vector<block_list*>* esplosioni = va_arg(ap, std::vector<block_list*>*);
		int32 raggio = va_arg(ap, int32);
		if (status_isdead(*bl) || battle_check_target(src, bl, BCT_ENEMY) <= 0)
			return 0;
		nemici->push_back(bl);
		status_change* tsc = status_get_sc(bl);
		if (tsc != nullptr && (tsc->getSCE(SC_POISON) || tsc->getSCE(SC_DPOISON))
				&& std::abs(bl->x - src->x) <= raggio && std::abs(bl->y - src->y) <= raggio)
			esplosioni->push_back(bl);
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
	if (sd != nullptr) { // Project NT: danno di un colpo (i colpi li conta castendNoDamageId)
		// bonus di Poison React solo con il suo buff attivo, al livello con cui e' stato lanciato
		const status_change* sc = status_get_sc(src);
		const status_change_entry* pr = sc != nullptr ? sc->getSCE(SC_POISONREACT) : nullptr;
		int32 pr_lv = pr != nullptr ? pr->val1 : 0;
		base_skillratio += (projectnt::SPLASHER_BASE + projectnt::SPLASHER_PER_LV * skill_lv
			+ projectnt::SPLASHER_PER_POISONREACT * pr_lv) / 100 - 100;
		return;
	}
	base_skillratio += 400 + 50 * skill_lv;
#endif
	if(sd)
		base_skillratio += 20 * pc_checkskill(sd,AS_POISONREACT);
}

void SkillVenomSplasher::modifyDamageData(Damage& dmg, const block_list& src, const block_list& target, uint16 skill_lv) const {
	if (src.type == BL_PC && g_colpi > 1)
		dmg.div_ = g_colpi; // Project NT: piu' esplosioni = un colpo con la combo (danno x colpi)
}

void SkillVenomSplasher::castendNoDamageId(block_list *src, block_list *target, uint16 skill_lv, t_tick tick, int32& flag) const {
	status_data* tstatus = status_get_status_data(*target);
	sc_type type = skill_get_sc(getSkillId());
	map_session_data* sd = BL_CAST( BL_PC, src );

	if (sd != nullptr) { // Project NT
		clif_skill_nodamage(src, *src, getSkillId(), skill_lv);
		int32 raggio = skill_get_splash(getSkillId(), skill_lv);
		std::vector<block_list*> nemici, esplosioni;
		// +1: un'esplosione sul bordo dell'area colpisce anche la cella appena fuori
		map_foreachinallrange(splasher_raccogli_sub, src, raggio + 1, BL_CHAR, src, &nemici, &esplosioni, raggio);
		if (esplosioni.empty())
			return;
		for (block_list* bl : nemici) {
			int32 colpi = 0;
			for (block_list* e : esplosioni)
				if (e->m == bl->m && std::abs(e->x - bl->x) <= 1 && std::abs(e->y - bl->y) <= 1)
					++colpi;
			if (colpi == 0)
				continue;
			g_colpi = std::min(colpi, projectnt::SPLASHER_COLPI_MAX);
			skill_attack(BF_WEAPON, src, src, bl, getSkillId(), skill_lv, tick, SD_ANIMATION);
			g_colpi = 0;
		}
		for (block_list* e : esplosioni)
			if (!status_isdead(*e) && rnd() % 100 < projectnt::SPLASHER_SPARGE_PER_LV * skill_lv)
				map_foreachinallrange(splasher_veleno_sub, e, 1, BL_CHAR, src, static_cast<int32>(skill_lv));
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
