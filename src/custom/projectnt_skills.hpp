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

	// ----- Seconde classi e trascendenti (Skill_Rework_PreRenewal.txt) -----
	// Danno in % per livello. I valori con la virgola sono arrotondati all'intero.
	inline constexpr int32 PIERCE_RATIO[10] = { 120, 140, 160, 180, 200, 220, 240, 260, 280, 300 };
	inline constexpr int32 SPEARBOOMERANG_RATIO[5] = { 195, 260, 325, 390, 455 };
	inline constexpr int32 BOWLINGBASH_RATIO[10] = { 154, 198, 242, 286, 330, 374, 418, 462, 506, 550 };
	inline constexpr int32 SHIELDBOOMERANG_RATIO[5] = { 169, 208, 247, 286, 325 };
	inline constexpr int32 SHIELDCHAIN_RATIO[5] = { 143, 176, 209, 242, 275 };
	// Holy Cross: 141,75 ... 472,5; con lancia a due mani il doppio
	inline constexpr int32 HOLYCROSS_RATIO[10] = { 142, 179, 215, 252, 289, 326, 362, 399, 436, 473 };
	inline constexpr int32 HOLYCROSS_2H_RATIO[10] = { 284, 357, 431, 504, 578, 651, 725, 798, 872, 945 };
	inline constexpr int32 GRIMTOOTH_RATIO[5] = { 156, 182, 208, 234, 260 };
	inline constexpr int32 FINGEROFFENSIVE_RATIO[5] = { 158, 210, 263, 315, 368 };
	inline constexpr int32 RAID_RATIO[5] = { 280, 360, 440, 520, 600 };
	inline constexpr int32 RAID_STUN[5] = { 8, 11, 14, 17, 20 };
	inline constexpr int32 BACKSTAB_RATIO[10] = { 374, 418, 462, 506, 550, 594, 638, 682, 726, 770 };
	// Axe Tornado: base, a cui si aggiunge VIT x 2; il totale si moltiplica per livello base / 100
	inline constexpr int32 AXETORNADO_RATIO[5] = { 200, 300, 400, 500, 600 };
	// Axe Boomerang: base, a cui si aggiunge il peso dell'arma
	inline constexpr int32 AXEBOOMERANG_RATIO[5] = { 240, 280, 320, 360, 400 };

	// Spiral Pierce. FORMULA PROVVISORIA: (80% del peso dell'arma x coefficiente) + (DEX / 10)^2
	inline constexpr int32 SPIRALPIERCE_RATIO[5] = { 180, 240, 300, 360, 420 };

	// Soul Destroyer: 1 = 3x3
	inline constexpr int16 SOULDESTROYER_SPLASH = 1;

	// Cavalier Mastery: % di After Cast Delay in meno per livello
	inline constexpr int32 CAVALIERMASTERY_DELAY_PER_LV = 2;
	// Spear Quicken: CRIT e FLEE per livello
	inline constexpr int32 SPEARQUICKEN_CRIT_PER_LV = 2;
	inline constexpr int32 SPEARQUICKEN_FLEE_PER_LV = 2;

	// Angelus
	inline constexpr int32 ANGELUS_REDUCTION_PER_LV = 1; // % di danno subito in meno
	inline constexpr int32 ANGELUS_REDUCTION_MAX = 10;
	inline constexpr int32 ANGELUS_HP_PER_LV = 50;

	template <size_t N> inline int32 by_level(const int32 (&table)[N], int32 skill_lv) {
		return table[std::clamp<int32>(skill_lv, 1, N) - 1];
	}

	inline bool is_player(const block_list* src) {
		return src != nullptr && src->type == BL_PC;
	}
}
