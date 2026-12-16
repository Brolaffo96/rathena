// Project NT: annuncio dei raffinamenti riusciti (segnalato dagli amici di Simone il 14/12/2026: un +10 dall'NPC o dal
// Blacksmith non veniva annunciato).
//
// In rAthena l'annuncio a tutto il server (ZC_BROADCAST_ITEMREFINING_RESULT, clif_broadcast_refine_result) parte solo
// dalla finestra di raffinamento nuova (Refine UI) e solo per i livelli con BroadcastSuccess in refine.yml. Qui lo
// fanno anche il comando di script successrefitem (NPC dei raffinamenti) e Weapon Refine del Blacksmith
// (skill_weaponrefine). Quali livelli si annunciano lo decide db/import/refine.yml (BroadcastSuccess). L'annuncio passa
// dalla categoria Raffinamenti di projectnt_annunci.hpp: chi l'ha nascosto non lo vede.
#pragma once

#include "map/clif.hpp"
#include "map/itemdb.hpp"
#include "map/pc.hpp"
#include "map/status.hpp"

namespace projectnt::raffina {

// L'oggetto e' passato da `prima` a it.refine: si annuncia una volta, col livello nuovo, se uno dei livelli appena
// raggiunti ha BroadcastSuccess (successrefitem puo' salire di piu' livelli insieme).
inline void annuncia_riuscito(const map_session_data& sd, const item_data& data, const item& it, int32 prima) {
	for (int32 r = prima; r < it.refine; r++) {
		item tmp = it;
		tmp.refine = static_cast<uint8>(r); // livello del tentativo (refine.yml: Level r + 1)
		std::shared_ptr<s_refine_level_info> info = refine_db.findLevelInfo(data, tmp);
		if (info != nullptr && info->broadcast_success) {
			clif_broadcast_refine_result(sd, it.nameid, static_cast<int8>(it.refine), true);
			return;
		}
	}
}

} // namespace projectnt::raffina
