// Project NT: voci "Pets" e "Monster size" della scheda Monsters di Project NT Settings (gruppo D di
// tools/projectnt/client/impostazioni_piano.md; voci nella DLL: tools/projectnt/dll/voci_pet.cpp). Chi guarda puo':
// - vedere tutti i pet, solo il proprio o nessuno (gli altri giocatori non sanno niente: decide solo chi guarda);
// - nascondere le frasi e le faccine dei pet (ZC_PET_ACT, ZC_EMOTION);
// - vedere i pet piccoli o grandi, gli schiavi dei mostri piccoli, gli MVP grandi.
//
// Come funziona: come projectnt_giocatori.hpp. filtra() lavora sulla COPIA del pacchetto di chi guarda, subito prima
// dell'invio (clif_send_sub e clif_send SELF in clif.cpp, righe segnate "Project NT: Monsters & pets"):
// - pet nascosto: non si mandano i pacchetti che lo fanno comparire (idle/spawn/walking) ne' quelli che lo riguardano
//   (faccine, frasi, accessorio, effetti, fermata). Il client non lo crea e ignora il resto;
// - dimensione: e' un effetto del client (EF_BABYBODY2 = piccolo, EF_GIANTBODY2 = grande, gli stessi di @size e dei
//   mostri piccoli/grandi del server), che si puo' mandare a un solo giocatore. filtra() lo segna quando passa il
//   pacchetto che fa comparire o muovere l'unita' e dopo() lo manda subito dopo, solo a chi guarda.
//   Per tornare alla dimensione normale il client deve dimenticare l'unita': cambiata() la toglie e la rimanda.
// Le voci sono dell'account (#PNTI_<chiave>, projectnt_impostazioni.hpp); a ogni cambio si rimandano pet e mostri vicini.
#pragma once

#include <cstring>
#include <unordered_map>

#include <common/cbasetypes.hpp>
#include <common/socket.hpp>

#include "map/clif.hpp"
#include "map/map.hpp"
#include "map/mob.hpp"
#include "map/packets.hpp"
#include "map/packets_struct.hpp"
#include "map/pc.hpp"
#include "map/pet.hpp"
#include "map/script.hpp" // EF_BABYBODY2, EF_GIANTBODY2
#include "map/status.hpp"

#include "projectnt_impostazioni.hpp"

void clif_getareachar_unit(map_session_data* sd, block_list* bl); // clif.cpp (non e' in clif.hpp)

namespace projectnt::pet {

// Chiavi e predefiniti: UGUALI a tools/projectnt/dll/voci_pet.cpp
// - pet_vista: 0 tutti, 1 solo il mio, 2 nessuno
// - pet_frasi: 1 = niente frasi e faccine dei pet
// - pet_dim: 0 normale, 1 piccoli, 2 grandi
// - mostri_dim: 0 normale, 1 schiavi piccoli, 2 MVP grandi, 3 entrambi
struct s_opzioni {
	uint8 vista = 0, frasi = 0, pet_dim = 0, mostri_dim = 0;
	bool niente() const { return vista == 0 && frasi == 0 && pet_dim == 0 && mostri_dim == 0; }
};

inline std::unordered_map<uint32, s_opzioni>& memoria() {
	static std::unordered_map<uint32, s_opzioni> m;
	return m;
}

inline s_opzioni opzioni(const map_session_data& chi) {
	if (!chi.vars_ok)
		return {}; // variabili dell'account non ancora arrivate: tutto normale (non si ricorda)
	auto it = memoria().find(chi.status.account_id);
	if (it != memoria().end())
		return it->second;
	map_session_data& sd = const_cast<map_session_data&>(chi);
	s_opzioni o;
	o.vista = static_cast<uint8>(impostazioni::leggi(sd, "pet_vista", 0));
	o.frasi = static_cast<uint8>(impostazioni::leggi(sd, "pet_frasi", 0));
	o.pet_dim = static_cast<uint8>(impostazioni::leggi(sd, "pet_dim", 0));
	o.mostri_dim = static_cast<uint8>(impostazioni::leggi(sd, "mostri_dim", 0));
	memoria()[chi.status.account_id] = o;
	return o;
}

// --- Pet ---------------------------------------------------------------------------------------------------------

// Pet nascosto a chi guarda?
inline bool pet_nascosto(const map_session_data& chi, const pet_data& pd, const s_opzioni& o) {
	if (o.vista == 0)
		return false;
	if (o.vista == 1)
		return pd.master != &chi;
	return true;
}

// --- Dimensione --------------------------------------------------------------------------------------------------

inline constexpr int32 NORMALE = 0;

// Effetto della dimensione che vede chi guarda (0 = nessuno: dimensione del server)
inline int32 dimensione(block_list& bl, const s_opzioni& o) {
	if (bl.type == BL_PET) {
		if (o.pet_dim == 1)
			return EF_BABYBODY2;
		if (o.pet_dim == 2)
			return EF_GIANTBODY2;
		return NORMALE;
	}
	if (bl.type != BL_MOB || o.mostri_dim == 0)
		return NORMALE;
	mob_data& md = static_cast<mob_data&>(bl);
	if (md.special_state.size != SZ_SMALL)
		return NORMALE; // gia' piccolo o grande sul server (es. @monstersmall): resta com'e'
	if ((o.mostri_dim & 2) && md.get_bosstype() == BOSSTYPE_MVP)
		return EF_GIANTBODY2;
	if ((o.mostri_dim & 1) && md.master_id != 0) {
		block_list* m = map_id2bl(md.master_id);
		if (m != nullptr && m->type == BL_MOB)
			return EF_BABYBODY2; // schiavo evocato da un mostro (non le piante e le sfere degli Alchemist)
	}
	return NORMALE;
}

// Effetto da mandare dopo il pacchetto appena filtrato (uno alla volta: filtra e dopo sono una di seguito all'altra)
struct s_dopo {
	uint32 id = 0;
	int32 effetto = 0;
};
inline s_dopo& in_attesa() {
	static s_dopo d;
	return d;
}

// --- Filtro dei pacchetti ----------------------------------------------------------------------------------------

// Unita' che compare o si muove: nascosta (false) o con la dimensione da mandare dopo
inline bool unita(const map_session_data& chi, uint32 id, const s_opzioni& o) {
	block_list* bl = map_id2bl(id);
	if (bl == nullptr)
		return true;
	if (bl->type == BL_PET && pet_nascosto(chi, *static_cast<pet_data*>(bl), o))
		return false;
	int32 e = dimensione(*bl, o);
	if (e != NORMALE)
		in_attesa() = { id, e };
	return true;
}

// Chiamata con la copia del pacchetto per chi guarda, prima dell'invio. false = non mandarlo a lui.
inline bool filtra(const map_session_data& chi, uint8* buf, int32 len) {
	in_attesa() = {};
	if (len < 6)
		return true;
	uint16 tipo = *reinterpret_cast<uint16*>(buf);
	switch (tipo) { // la prima cosa: tutti gli altri pacchetti escono subito
		case idle_unitType:
		case spawn_unitType:
		case unit_walkingType:
		case 0x00c0: // ZC_EMOTION <id>.L <tipo>.B
		case 0x01aa: // ZC_PET_ACT <id>.L <dato>.L (frase o faccina del pet)
		case 0x01a4: // ZC_CHANGESTATE_PET <tipo>.B <id>.L <dato>.L
		case 0x0088: // ZC_STOPMOVE <id>.L ...
		case 0x01f3: // ZC_NOTIFY_EFFECT2 <id>.L <effetto>.L
		case 0x0284: // ZC_NOTIFY_EFFECT3 <id>.L ...
			break;
		default:
			return true;
	}
	s_opzioni o = opzioni(chi);
	if (o.niente())
		return true;

	switch (tipo) {
		case idle_unitType:
			if (len >= static_cast<int32>(sizeof(packet_idle_unit)))
				return unita(chi, reinterpret_cast<packet_idle_unit*>(buf)->AID, o);
			break;
		case spawn_unitType:
			if (len >= static_cast<int32>(sizeof(packet_spawn_unit)))
				return unita(chi, reinterpret_cast<packet_spawn_unit*>(buf)->AID, o);
			break;
		case unit_walkingType:
			if (len >= static_cast<int32>(sizeof(packet_unit_walking)))
				return unita(chi, reinterpret_cast<packet_unit_walking*>(buf)->AID, o);
			break;
		case 0x01a4: { // il proprio pet: i dati della finestra del pet (init, intimita', fame) arrivano sempre
			if (len < 7)
				break;
			pet_data* pd = map_id2pd(*reinterpret_cast<int32*>(buf + 3));
			if (pd == nullptr || !pet_nascosto(chi, *pd, o))
				break;
			uint8 t = buf[2];
			return pd->master == &chi && t <= CHANGESTATEPET_HUNGER;
		}
		default: { // <id>.L subito dopo il tipo
			pet_data* pd = map_id2pd(*reinterpret_cast<int32*>(buf + 2));
			if (pd == nullptr)
				break;
			if (pet_nascosto(chi, *pd, o))
				return false;
			if (o.frasi && (tipo == 0x01aa || tipo == 0x00c0))
				return false;
			break;
		}
	}
	return true;
}

// Subito dopo l'invio del pacchetto filtrato: l'effetto della dimensione, solo a chi guarda
inline void dopo(const map_session_data& chi) {
	s_dopo d = in_attesa();
	if (d.id == 0)
		return;
	in_attesa() = {};
	int32 fd = chi.fd;
	if (!session_isActive(fd))
		return;
	WFIFOHEAD(fd, 10);
	WFIFOW(fd, 0) = 0x1f3; // ZC_NOTIFY_EFFECT2 (come clif_specialeffect_single)
	WFIFOL(fd, 2) = d.id;
	WFIFOL(fd, 6) = d.effetto;
	WFIFOSET(fd, 10);
}

// --- Cambio di una voce: si rimandano pet e mostri intorno ---------------------------------------------------------

inline int32 rimanda_sub(block_list* bl, va_list ap) {
	map_session_data* chi = va_arg(ap, map_session_data*);
	if (status_change* sc = status_get_sc(bl); sc != nullptr && (sc->option & (OPTION_HIDE | OPTION_CLOAK | OPTION_CHASEWALK | OPTION_INVISIBLE)))
		return 0;
	clif_clearunit_single(bl->id, CLR_OUTSIGHT, *chi); // il client dimentica l'unita' (e la sua dimensione)...
	clif_getareachar_unit(chi, bl);                   // ...e la riceve di nuovo (passa da filtra)
	return 0;
}

inline void cambiata(map_session_data& sd, const char* chiave) {
	memoria().erase(sd.status.account_id);
	if (sd.prev == nullptr || strcmp(chiave, "pet_frasi") == 0)
		return; // non ancora sulla mappa; le frasi non cambiano quello che si vede
	int32 tipi = strcmp(chiave, "mostri_dim") == 0 ? BL_MOB : BL_PET;
	map_foreachinallarea(rimanda_sub, sd.m, sd.x - AREA_SIZE, sd.y - AREA_SIZE, sd.x + AREA_SIZE, sd.y + AREA_SIZE, tipi, &sd);
}

inline const bool registrato = [] {
	for (const char* c : { "pet_vista", "pet_frasi", "pet_dim", "mostri_dim" })
		impostazioni::al_cambio(c, cambiata);
	return true;
}();

} // namespace projectnt::pet
