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

	if(sd && dstsd){ //Check they are not another crusader [Skotlex]
		if ((dstsd->class_&MAPID_SECONDMASK) == MAPID_CRUSADER || target == src) {
			if (!(flag & 1)) // Project NT: nel giro del party i Crusader si saltano in silenzio
				clif_skill_fail( *sd, getSkillId() );
			return;
		}
	}
	// Project NT: buff per tutto il party a schermo, sempre con l'effetto del livello 5
	if (sd != nullptr && projectnt::buff_party(src, target, getSkillId(), skill_lv, tick, flag))
		return;
	uint16 lv = sd != nullptr ? projectnt::PROVIDENCE_LV : skill_lv;
	clif_skill_nodamage(src,*target,getSkillId(),skill_lv,
		sc_start(src,target,skill_get_sc(getSkillId()), 100, lv, skill_get_time(getSkillId(), skill_lv)));
}
