// Project NT: effetti delle carte che i bonus di rAthena non permettono.
//
// - Evolved Sidewinder Card (490117, tools/projectnt/carte_evolved.py): i colpi di Double Attack possono essere
//   critici. In Pre-Renewal battle.cpp (is_attack_critical) lo vieta a chi ha Double Attack; con questa carta
//   nell'arma (mano destra o sinistra) il divieto non vale.
//   Il colpo parte come DMG_CRITICAL (non DMG_MULTI_HIT_CRITICAL, che il client disegna giallo come un doppio normale).
// Il codice nei file originali e' segnato con "Project NT: carte".
#pragma once

#include "common/mmo.hpp"
#include "map/itemdb.hpp"
#include "map/pc.hpp"

namespace projectnt {
	inline constexpr t_itemid EVOLVED_SIDEWINDER_CARD = 490117;

	// true se una delle armi impugnate ha la carta nei suoi slot
	inline bool arma_con_carta(const map_session_data* sd, t_itemid carta) {
		if (sd == nullptr)
			return false;
		for (equip_index eq : { EQI_HAND_R, EQI_HAND_L }) {
			int16 i = sd->equip_index[eq];
			if (i < 0 || sd->inventory_data[i] == nullptr || sd->inventory_data[i]->type != IT_WEAPON)
				continue;
			const item& it = sd->inventory.u.items_inventory[i];
			if (itemdb_isspecial(it.card[0]))  // armi forgiate o con il nome: niente carte
				continue;
			for (int32 k = 0; k < MAX_SLOTS; k++)
				if (it.card[k] == carta)
					return true;
		}
		return false;
	}

	// is_attack_critical: i doppi colpi possono essere critici?
	inline bool doppio_critico(const map_session_data* sd) {
		return arma_con_carta(sd, EVOLVED_SIDEWINDER_CARD);
	}
}
