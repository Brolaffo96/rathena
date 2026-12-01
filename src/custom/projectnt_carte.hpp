// Project NT: effetti delle carte che i bonus di rAthena non permettono.
//
// - Evolved Sidewinder Card (490117, tools/projectnt/carte_evolved.py): i colpi di Double Attack possono essere
//   critici. In Pre-Renewal battle.cpp (is_attack_critical) lo vieta a chi ha Double Attack; con questa carta
//   nell'arma (mano destra o sinistra) il divieto non vale.
// - Evolved Wootan Shooter Card (490260, 01/12/2026): lo stesso per i doppi colpi di Chain Action. E' una carta
//   del copricapo: conta in qualsiasi copricapo indossato (alto, medio, basso).
// - Wootan Shooter Card (4260) ed Evolved (02/12/2026): per il Gunslinger (e il Rebellion) Chain Action funziona con
//   tutte le armi, non solo con il Revolver (battle_calc_multi_attack).
// Il codice nei file originali e' segnato con "Project NT: carte".
#pragma once

#include "common/mmo.hpp"
#include "map/itemdb.hpp"
#include "map/pc.hpp"

namespace projectnt {
	inline constexpr t_itemid EVOLVED_SIDEWINDER_CARD = 490117;
	inline constexpr t_itemid EVOLVED_WOOTANSHOOTER_CARD = 490260;
	inline constexpr t_itemid WOOTANSHOOTER_CARD = 4260;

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

	// true se un copricapo indossato ha la carta nei suoi slot (un copricapo che occupa piu' posti si guarda una volta)
	inline bool copricapo_con_carta(const map_session_data* sd, t_itemid carta) {
		if (sd == nullptr)
			return false;
		int16 visti[3] = { -1, -1, -1 };
		int32 n = 0;
		for (equip_index eq : { EQI_HEAD_TOP, EQI_HEAD_MID, EQI_HEAD_LOW }) {
			int16 i = sd->equip_index[eq];
			if (i < 0 || sd->inventory_data[i] == nullptr || i == visti[0] || i == visti[1])
				continue;
			visti[n++] = i;
			const item& it = sd->inventory.u.items_inventory[i];
			if (itemdb_isspecial(it.card[0]))
				continue;
			for (int32 k = 0; k < MAX_SLOTS; k++)
				if (it.card[k] == carta)
					return true;
		}
		return false;
	}

	// is_attack_critical: i doppi colpi di Chain Action possono essere critici?
	inline bool chain_critico(const map_session_data* sd) {
		return copricapo_con_carta(sd, EVOLVED_WOOTANSHOOTER_CARD);
	}

	// battle_calc_multi_attack: Chain Action anche con armi che non sono il Revolver?
	inline bool chain_ogni_arma(const map_session_data* sd) {
		return sd != nullptr && sd->weapontype1 != W_FIST && (sd->class_ & MAPID_FIRSTMASK) == MAPID_GUNSLINGER
			&& (copricapo_con_carta(sd, WOOTANSHOOTER_CARD) || copricapo_con_carta(sd, EVOLVED_WOOTANSHOOTER_CARD));
	}
}
