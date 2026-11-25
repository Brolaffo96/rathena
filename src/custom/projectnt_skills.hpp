// Project NT: valori delle skill delle prime classi (decisioni del 21 novembre 2026).
// Per cambiare un numero basta modificare questo file e ricompilare.
// Valgono solo per i giocatori: i mostri che usano le stesse skill restano invariati.
#pragma once

#include <algorithm>

#include <common/cbasetypes.hpp>

#include "map/map.hpp"

namespace projectnt {
	// Danno in % per livello (1-10)
	inline constexpr int32 BASH_RATIO[10] = { 200, 260, 320, 380, 440, 500, 560, 620, 650, 700 };
	inline constexpr int32 MAGNUM_RATIO[10] = { 200, 240, 280, 320, 360, 400, 440, 480, 520, 560 };
	inline constexpr int32 FIREBALL_RATIO[10] = { 120, 150, 180, 210, 240, 270, 300, 330, 360, 390 };
	// Da MATK x 0,5 a MATK x 1, crescita lineare
	inline constexpr int32 FIREWALL_RATIO[10] = { 50, 56, 61, 67, 72, 78, 83, 89, 94, 100 };
	inline constexpr int32 ARROWSHOWER_RATIO[10] = { 70, 80, 90, 100, 105, 115, 130, 155, 170, 205 };
	inline constexpr int32 HOLYLIGHT_RATIO = 250;
	inline constexpr int32 CARTREVOLUTION_RATIO = 250; // piu' il bonus del carrello, fino a +100

	// Envenom: ATK aggiuntivo per livello
	inline constexpr int32 ENVENOM_ATK[10] = { 60, 75, 90, 105, 120, 135, 150, 165, 180, 195 };
	// Signum Crucis: probabilita' in % per livello (piu' la differenza di livello, come prima)
	inline constexpr int32 CRUCIS_RATE[10] = { 24, 27, 30, 34, 37, 40, 45, 50, 69, 80 };

	// Raggio dell'area: 2 = 5x5
	inline constexpr int16 CARTREVOLUTION_SPLASH = 2;
	inline constexpr int16 ENVENOM_SPLASH = 2;
	inline constexpr int16 HOLYLIGHT_SPLASH = 2;

	// Angelus
	inline constexpr int32 ANGELUS_REDUCTION_PER_LV = 1; // % di danno subito in meno
	inline constexpr int32 ANGELUS_REDUCTION_MAX = 10;
	inline constexpr int32 ANGELUS_HP_PER_LV = 50;

	inline int32 by_level(const int32 (&table)[10], int32 skill_lv) {
		return table[std::clamp<int32>(skill_lv, 1, 10) - 1];
	}

	inline bool is_player(const block_list* src) {
		return src != nullptr && src->type == BL_PC;
	}
}
