// Project NT: Interface > Hide shop signs (gruppo N di tools/projectnt/client/impostazioni_piano.md; voce nella DLL:
// tools/projectnt/dll/voci_interfaccia.cpp). Chi la accende non riceve le insegne dei negozi degli altri: vendita
// (ZC_STORE_ENTRY) e acquisto (ZC_BUYING_STORE_ENTRY) dei giocatori e dei cloni del mercato. I propri negozi (anche i
// cloni del proprio account) restano. I negozi si aprono lo stesso dal catalogo (@market).
// Voce dell'account (#PNTI_insegne_nascoste, projectnt_impostazioni.hpp); a ogni cambio le insegne intorno si tolgono o
// si rimandano. In clif.cpp la riga e' segnata con "Project NT: Hide shop signs".
#pragma once

#include <common/cbasetypes.hpp>

#include "map/clif.hpp"
#include "map/map.hpp"
#include "map/npc.hpp"
#include "map/packets.hpp"
#include "map/pc.hpp"

#include "projectnt_impostazioni.hpp"
#include "projectnt_mercato.hpp"

namespace projectnt::insegne {

inline constexpr const char* CHIAVE = "insegne_nascoste";

inline bool nascoste(const map_session_data& sd) {
	return impostazioni::leggi(const_cast<map_session_data&>(sd), CHIAVE, 0) != 0;
}

// L'insegna di id e' di chi guarda? (il suo personaggio o un clone del suo account)
inline bool mia(const map_session_data& chi, uint32 id) {
	return id == chi.status.account_id || mercato::proprietario(static_cast<int32>(id)) == chi.status.account_id;
}

// Chiamata con la copia del pacchetto per chi guarda, prima dell'invio. false = non mandarlo a lui.
inline bool filtra(const map_session_data& chi, const uint8* buf, int32 len) {
	if (len < 6)
		return true;
	uint16 tipo = *reinterpret_cast<const uint16*>(buf);
	if (tipo != HEADER_ZC_STORE_ENTRY && tipo != HEADER_ZC_BUYING_STORE_ENTRY)
		return true;
	if (!nascoste(chi))
		return true;
	return mia(chi, *reinterpret_cast<const uint32*>(buf + 2));
}

// --- Cambio della voce: le insegne intorno si tolgono o tornano ---------------------------------------------------

inline int32 rimanda_sub(block_list* bl, va_list ap) {
	map_session_data* chi = va_arg(ap, map_session_data*);
	bool mostra = va_arg(ap, int32) != 0;
	if (bl->type == BL_PC) {
		map_session_data* s = reinterpret_cast<map_session_data*>(bl);
		if (s == chi)
			return 0;
		if (s->state.vending) {
			if (mostra)
				clif_showvendingboard(*s, SELF, chi);
			else
				clif_closevendingboard(*s, SELF, chi);
		} else if (s->state.buyingstore) {
			if (mostra)
				clif_buyingstore_entry(*s, chi);
			else
				clif_buyingstore_disappear_entry(*s, chi);
		}
	} else if (bl->type == BL_NPC && mercato::e_clone(bl->id) && !mia(*chi, bl->id)) {
		mercato::insegna_per(*chi, *reinterpret_cast<npc_data*>(bl), mostra);
	}
	return 0;
}

inline void cambiata(map_session_data& sd, const char*) {
	if (sd.prev == nullptr)
		return;
	map_foreachinallarea(rimanda_sub, sd.m, sd.x - AREA_SIZE, sd.y - AREA_SIZE, sd.x + AREA_SIZE, sd.y + AREA_SIZE,
		BL_PC | BL_NPC, &sd, nascoste(sd) ? 0 : 1);
}

inline const bool registrato = [] {
	impostazioni::al_cambio(CHIAVE, cambiata);
	return true;
}();

} // namespace projectnt::insegne
