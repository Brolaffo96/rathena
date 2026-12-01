// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

#include "resistantsouls.hpp"

#include "map/clif.hpp"
#include "map/pc.hpp"
#include "map/status.hpp"

#include <custom/projectnt_skills.hpp>

SkillResistantSouls::SkillResistantSouls() : SkillImpl(CR_PROVIDENCE) {
}

void SkillResistantSouls::castendNoDamageId(block_list* src, block_list* target, uint16 skill_lv, t_tick tick, int32& flag) const {
	map_session_data* sd = BL_CAST(BL_PC, src);
	map_session_data* dstsd = BL_CAST(BL_PC, target);

	// Project NT (01/12/2026): buff su se stessi che va a tutto il party a schermo, sempre con l'effetto del
	// livello 5. Chi lo lancia e gli altri Crusader/Paladin lo ricevono a meta' (val4 = 1, vedi status.cpp).
	if (sd != nullptr && projectnt::buff_party(src, target, getSkillId(), skill_lv, tick, flag))
		return;
	uint16 lv = sd != nullptr ? projectnt::PROVIDENCE_LV : skill_lv;
	int32 meta = (sd != nullptr && (target == src || (dstsd != nullptr && (dstsd->class_&MAPID_SECONDMASK) == MAPID_CRUSADER))) ? 1 : 0;
	clif_skill_nodamage(src,*target,getSkillId(),skill_lv,
		sc_start4(src,target,skill_get_sc(getSkillId()), 100, lv, 0, 0, meta, skill_get_time(getSkillId(), skill_lv)));
}
