// Project NT: Fluid Harmony (16/12/2026), Poem of Bragi e Service for You insieme. Valori ed effetti in skill.cpp
// (skill_unitsetting, skill_unit_onplace, skill_unit_onleft), costanti in projectnt_skills.hpp, dati in
// db/import/skill_db.yml e skill_tree.yml.
#pragma once

#include <custom/projectnt_skills.hpp>

#include "map/skills/skill_impl.hpp"

namespace projectnt {
	class SkillFluidHarmony : public SkillImpl {
	public:
		explicit SkillFluidHarmony(uint16 skill_id) : SkillImpl(static_cast<e_skill>(skill_id)) {}

		void castendPos2(block_list* src, int32 x, int32 y, uint16 skill_lv, t_tick tick, int32& flag) const override {
			flag |= 1; // come le altre canzoni: niente munizioni tolte adesso
			skill_unitsetting(src, getSkillId(), skill_lv, x, y, 0);
		}
	};
}
