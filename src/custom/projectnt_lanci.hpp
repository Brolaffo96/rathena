// Project NT: scheda Casts di Project NT Settings (gruppo P, 15/12/2026).
//
// Mentre qualcuno lancia una skill a terra con un tempo di lancio (Storm Gust, Lord of Vermilion, Meteor Storm,
// Quagmire, Fire Wall, ...) chi ha la DLL vede a terra l'area che verra' colpita, che si riempie fino alla fine del
// lancio. Il server manda a ogni giocatore vicino con la DLL:
//   ZC_LANCIO     <chi>.L <tipo>.B <skill>.W <x>.W <y>.W <durata ms>.L <n>.W (<dx>.B <dy>.B) * n
//                 tipo: 0 mostro, 1 io, 2 un altro (giocatore, homunculus, mercenario, ...)
//   ZC_LANCIO_VIA <chi>.L   (lancio interrotto)
// Le celle sono quelle vere della skill a quel livello: le unita' che piazza (layout di skill_db, anche quelli che
// dipendono dalla direzione come Fire Wall e Ice Wall), allargate del raggio di ogni unita' (Unit Range); per le skill
// senza unita' il quadrato del danno (Splash). Cosa mostrare (mostri / miei / altri), colori e stile li sceglie la DLL.
//
// Chiamate da unit.cpp: `inizio` subito dopo clif_skillcasting in unit_skilluse_pos2, `annulla` accanto a
// clif_skillcastcancel in unit_skillcastcancel.
#pragma once

#include <cstring>
#include <vector>

#include "map/clif.hpp"
#include "map/map.hpp"
#include "map/pc.hpp"
#include "map/skill.hpp"

#include "projectnt_dll.hpp"

// skill.cpp: layout delle unita' della skill (non dichiarata in skill.hpp)
s_skill_unit_layout* skill_get_unit_layout(uint16 skill_id, uint16 skill_lv, block_list* src, int32 x, int32 y);

namespace projectnt::lanci {

inline constexpr uint16 ZC_LANCIO = 43;
inline constexpr uint16 ZC_LANCIO_VIA = 44;
inline constexpr int32 LATO_MAX = 15; // celle al massimo a 15 dal centro (31 x 31)

inline int32 manda_sub(block_list* bl, va_list ap) {
	map_session_data* sd = reinterpret_cast<map_session_data*>(bl);
	const block_list* src = va_arg(ap, const block_list*);
	uint8* dati = va_arg(ap, uint8*);
	size_t n = va_arg(ap, size_t);
	if (sd == nullptr || sd->pnt_dll == 0)
		return 0;
	if (dati != nullptr && n > 4) { // ZC_LANCIO: il tipo dipende da chi lo riceve
		dati[4] = src->type == BL_MOB ? 0 : (src->id == sd->id ? 1 : 2);
		dll::manda(*sd, ZC_LANCIO, dati, n);
	} else {
		uint8 via[4];
		memcpy(via, &src->id, 4);
		dll::manda(*sd, ZC_LANCIO_VIA, via, sizeof(via));
	}
	return 1;
}

// Celle colpite dalla skill lanciata in (x, y), rispetto al centro
inline void celle(block_list& src, uint16 skill_id, uint16 skill_lv, int16 x, int16 y, std::vector<int8>& out) {
	static bool griglia[LATO_MAX * 2 + 1][LATO_MAX * 2 + 1];
	memset(griglia, 0, sizeof(griglia));
	auto segna = [](int32 dx, int32 dy, int32 r) {
		for (int32 j = dy - r; j <= dy + r; ++j)
			for (int32 i = dx - r; i <= dx + r; ++i)
				if (i >= -LATO_MAX && i <= LATO_MAX && j >= -LATO_MAX && j <= LATO_MAX)
					griglia[j + LATO_MAX][i + LATO_MAX] = true;
	};
	if (skill_get_unit_id(skill_id) != 0) {
		const s_skill_unit_layout* layout = skill_get_unit_layout(skill_id, skill_lv, &src, x, y);
		int32 r = std::max(0, skill_get_unit_range(skill_id, skill_lv));
		if (layout != nullptr)
			for (int32 k = 0; k < layout->count; ++k)
				segna(layout->dx[k], layout->dy[k], r);
	}
	segna(0, 0, std::max(0, skill_get_splash(skill_id, skill_lv)));
	out.clear();
	for (int32 j = 0; j <= LATO_MAX * 2; ++j)
		for (int32 i = 0; i <= LATO_MAX * 2; ++i)
			if (griglia[j][i]) {
				out.push_back(static_cast<int8>(i - LATO_MAX));
				out.push_back(static_cast<int8>(j - LATO_MAX));
			}
}

inline void inizio(block_list& src, uint16 skill_id, uint16 skill_lv, int16 x, int16 y, int32 casttime) {
	if (casttime <= 0 || src.prev == nullptr)
		return;
	std::vector<int8> c;
	celle(src, skill_id, skill_lv, x, y, c);
	uint16 n = static_cast<uint16>(c.size() / 2);
	if (n == 0)
		return;
	std::vector<uint8> dati(17 + c.size());
	memcpy(&dati[0], &src.id, 4);
	dati[4] = 0; // tipo: lo scrive manda_sub per ogni giocatore
	memcpy(&dati[5], &skill_id, 2);
	memcpy(&dati[7], &x, 2);
	memcpy(&dati[9], &y, 2);
	uint32 durata = static_cast<uint32>(casttime);
	memcpy(&dati[11], &durata, 4);
	memcpy(&dati[15], &n, 2);
	memcpy(&dati[17], c.data(), c.size());
	map_foreachinallarea(manda_sub, src.m, x - AREA_SIZE, y - AREA_SIZE, x + AREA_SIZE, y + AREA_SIZE, BL_PC,
		static_cast<const block_list*>(&src), dati.data(), dati.size());
}

inline void annulla(block_list& src) {
	if (src.prev == nullptr)
		return;
	map_foreachinallarea(manda_sub, src.m, src.x - AREA_SIZE, src.y - AREA_SIZE, src.x + AREA_SIZE, src.y + AREA_SIZE,
		BL_PC, static_cast<const block_list*>(&src), static_cast<uint8*>(nullptr), static_cast<size_t>(0));
}

} // namespace projectnt::lanci
