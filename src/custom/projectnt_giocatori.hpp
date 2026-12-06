// Project NT: opzioni "Players" della finestra Project NT Settings (gruppo C di tools/projectnt/client/impostazioni_piano.md;
// voci nella DLL: tools/projectnt/dll/voci_giocatori.cpp). Chi guarda puo' vedere gli ALTRI giocatori:
// - senza costumi (copricapi alti/medi/bassi, ali/mantelli, aure; anche senza armi e scudi), con l'eccezione del party;
// - con lo sprite della classe vera al posto della skin di 3a/4a classe dello Stylist (PNT_LOOK, projectnt_aspetto.hpp);
// - senza cavalcature (Peco, grifone, drago, lupo, cavalcature a noleggio);
// - senza il font speciale del nome (@font).
//
// Come funziona: il server costruisce i pacchetti dell'aspetto una volta e li copia a ogni giocatore vicino (clif_send_sub)
// o a uno solo (clif_send SELF). filtra() lavora sulla COPIA di chi guarda, subito prima dell'invio: cambia solo i campi
// dell'aspetto, ricalcolati dallo stato del giocatore guardato. Il proprio personaggio non cambia mai.
// Le voci sono dell'account (#PNTI_<chiave>, projectnt_impostazioni.hpp); a ogni cambio si rimandano i vicini.
// In clif.cpp le righe sono segnate con "Project NT: opzioni Players".
#pragma once

#include <unordered_map>

#include <common/cbasetypes.hpp>
#include <common/mmo.hpp>

#include "map/clif.hpp"
#include "map/itemdb.hpp"
#include "map/map.hpp"
#include "map/packets.hpp"
#include "map/packets_struct.hpp"
#include "map/pc.hpp"
#include "map/status.hpp"

#include "projectnt_aspetto.hpp"
#include "projectnt_impostazioni.hpp"

void clif_getareachar_unit(map_session_data* sd, block_list* bl); // clif.cpp (non e' in clif.hpp)

namespace projectnt::giocatori {

enum : uint32 {
	F_ALTO = 1 << 0,        // copricapi costume che usano il posto alto (Costume_Head_Top)
	F_MEDIO = 1 << 1,       // ... il posto medio (Costume_Head_Mid)
	F_ALI = 1 << 2,         // ali e mantelli (posto Costume_Garment)
	F_AURE = 1 << 3,        // aure: effetti dei copricapi (hat effect) e costumi "Aura"
	F_ARMI = 1 << 4,        // sprite delle armi
	F_SCUDI = 1 << 5,       // sprite degli scudi
	F_PARTY = 1 << 6,       // ai membri del proprio party i costumi restano
	F_CLASSE = 1 << 7,      // classe vera al posto dell'aspetto dello Stylist
	F_CAVALCATURE = 1 << 8, // niente cavalcature
	F_NOMI = 1 << 9,        // niente font speciale del nome
	F_BASSO = 1 << 10,      // ... il posto basso (Costume_Head_Low)
	F_TESTE = F_ALTO | F_MEDIO | F_BASSO,
	F_COSTUMI = F_TESTE | F_ALI | F_AURE | F_ARMI | F_SCUDI,
};

// Chiavi e predefiniti: devono essere UGUALI a quelli di tools/projectnt/dll/voci_giocatori.cpp
struct s_voce {
	const char* chiave;
	int32 predefinito;
	uint32 bit; // 0 = voce principale dei costumi
};
inline constexpr s_voce VOCI[] = {
	{ "gioc_costumi", 0, 0 },
	{ "gioc_alto", 1, F_ALTO },
	{ "gioc_medio", 1, F_MEDIO },
	{ "gioc_basso", 1, F_BASSO },
	{ "gioc_ali", 1, F_ALI },
	{ "gioc_aure", 1, F_AURE },
	{ "gioc_armi", 0, F_ARMI },
	{ "gioc_scudi", 0, F_SCUDI },
	{ "gioc_party", 1, F_PARTY },
	{ "gioc_classe", 0, F_CLASSE },
	{ "gioc_cavalcature", 0, F_CAVALCATURE },
	{ "gioc_nomi", 0, F_NOMI },
};

// --- Opzioni di chi guarda (in memoria per account; si ricalcolano quando cambia una voce) -------------------------

inline std::unordered_map<uint32, uint32>& memoria() {
	static std::unordered_map<uint32, uint32> m;
	return m;
}

inline uint32 calcola(map_session_data& sd) {
	uint32 f = 0;
	bool costumi = impostazioni::leggi(sd, "gioc_costumi", 0) != 0;
	for (const s_voce& v : VOCI) {
		if (v.bit == 0 || ((v.bit & (F_COSTUMI | F_PARTY)) && !costumi))
			continue;
		if (impostazioni::leggi(sd, v.chiave, v.predefinito) != 0)
			f |= v.bit;
	}
	return f;
}

inline uint32 opzioni(const map_session_data& chi) {
	if (!chi.vars_ok)
		return 0; // variabili dell'account non ancora arrivate: tutto normale (non si ricorda)
	auto it = memoria().find(chi.status.account_id);
	if (it != memoria().end())
		return it->second;
	uint32 f = calcola(const_cast<map_session_data&>(chi));
	memoria()[chi.status.account_id] = f;
	return f;
}

// --- Classificazione dei costumi -----------------------------------------------------------------------------------

// Aura: "Aura" (A maiuscola) nel nome Aegis, es. C_Subject_Aura, Fantastic_Aura, C_2019RTC_CeleAura_TW
inline bool e_aura(const item_data& id) {
	return id.name.find("Aura") != std::string::npos;
}

inline bool nascondi(const item_data& id, uint32 f) {
	if ((f & F_AURE) && e_aura(id))
		return true;
	if (id.equip & EQP_COSTUME_GARMENT)
		return (f & F_ALI) != 0;
	// Un copricapo su piu' posti (es. alto + basso) sparisce se ALMENO UNO dei suoi posti e' da nascondere
	return ((f & F_ALTO) && (id.equip & EQP_COSTUME_HEAD_TOP)) || ((f & F_MEDIO) && (id.equip & EQP_COSTUME_HEAD_MID))
		|| ((f & F_BASSO) && (id.equip & EQP_COSTUME_HEAD_LOW));
}

struct s_testa {
	int32 basso, medio, alto, mantello;
};

// Come pc_set_costume_view (pc.cpp), ma saltando i costumi da nascondere: resta l'equipaggiamento vero
inline s_testa testa(const map_session_data& s, uint32 f) {
	s_testa t = { 0, 0, 0, 0 };
	int16 i;
	item_data* id;
	if ((i = s.equip_index[EQI_HEAD_LOW]) != -1 && (id = s.inventory_data[i]) != nullptr)
		t.basso = (id->equip & (EQP_HEAD_MID | EQP_HEAD_TOP)) ? 0 : id->look;
	if ((i = s.equip_index[EQI_HEAD_MID]) != -1 && (id = s.inventory_data[i]) != nullptr)
		t.medio = (id->equip & EQP_HEAD_TOP) ? 0 : id->look;
	if ((i = s.equip_index[EQI_HEAD_TOP]) != -1 && (id = s.inventory_data[i]) != nullptr)
		t.alto = id->look;
	if ((i = s.equip_index[EQI_GARMENT]) != -1 && (id = s.inventory_data[i]) != nullptr)
		t.mantello = id->look;
	if (!map_getmapflag(s.m, MF_NOCOSTUME) && !s.status.disable_showcostumes) {
		if ((i = s.equip_index[EQI_COSTUME_HEAD_LOW]) != -1 && (id = s.inventory_data[i]) != nullptr && !nascondi(*id, f))
			t.basso = (id->equip & (EQP_COSTUME_HEAD_MID | EQP_COSTUME_HEAD_TOP)) ? 0 : id->look;
		if ((i = s.equip_index[EQI_COSTUME_HEAD_MID]) != -1 && (id = s.inventory_data[i]) != nullptr && !nascondi(*id, f))
			t.medio = (id->equip & EQP_COSTUME_HEAD_TOP) ? 0 : id->look;
		if ((i = s.equip_index[EQI_COSTUME_HEAD_TOP]) != -1 && (id = s.inventory_data[i]) != nullptr && !nascondi(*id, f))
			t.alto = id->look;
		if ((i = s.equip_index[EQI_COSTUME_GARMENT]) != -1 && (id = s.inventory_data[i]) != nullptr && !nascondi(*id, f))
			t.mantello = id->look;
	}
	if (s.setlook_head_bottom)
		t.basso = s.setlook_head_bottom;
	if (s.setlook_head_mid)
		t.medio = s.setlook_head_mid;
	if (s.setlook_head_top)
		t.alto = s.setlook_head_top;
	if (s.setlook_robe)
		t.mantello = s.setlook_robe;
	return t;
}

// --- Classe e cavalcature ------------------------------------------------------------------------------------------

inline int32 a_piedi(int32 c) {
	switch (c) {
		case JOB_RUNE_KNIGHT2: return JOB_RUNE_KNIGHT;
		case JOB_RUNE_KNIGHT_T2: return JOB_RUNE_KNIGHT_T;
		case JOB_BABY_RUNE_KNIGHT2: return JOB_BABY_RUNE_KNIGHT;
		case JOB_ROYAL_GUARD2: return JOB_ROYAL_GUARD;
		case JOB_ROYAL_GUARD_T2: return JOB_ROYAL_GUARD_T;
		case JOB_BABY_ROYAL_GUARD2: return JOB_BABY_ROYAL_GUARD;
		case JOB_DRAGON_KNIGHT2: return JOB_DRAGON_KNIGHT;
		case JOB_IMPERIAL_GUARD2: return JOB_IMPERIAL_GUARD;
	}
	return classe_a_piedi(c); // Knight, Crusader e versioni trans/baby sul Peco
}

// LOOK_BASE che vede chi guarda. marca = val2 del pacchetto (MARCA_ASPETTO se e' l'aspetto dello Stylist)
inline int32 classe(map_session_data& s, int32 job, uint32& marca, uint32 f) {
	if ((f & F_CLASSE) && (marca == static_cast<uint32>(MARCA_ASPETTO) || e_aspetto(&s, job))) {
		job = classe_vera_vista(&s);
		marca = 0;
	}
	if (f & F_CAVALCATURE)
		job = a_piedi(job);
	return job;
}

inline int32 opzione(const map_session_data& s, int32 opt, uint32 f) {
	if ((f & F_CLASSE) && !(s.sc.option & OPTION_DRAGON1))
		opt &= ~OPTION_DRAGON1; // il drago verde lo aggiunge solo l'aspetto Rune Knight / Dragon Knight (opzione_vista)
	if (f & F_CAVALCATURE)
		opt &= ~(OPTION_RIDING | OPTION_DRAGON | OPTION_WUGRIDER);
	return opt;
}

// --- Filtro dei pacchetti ------------------------------------------------------------------------------------------

// Giocatore guardato (nullptr = pacchetto da non toccare: se stesso, non un giocatore, travestito)
inline map_session_data* guardato(const map_session_data& chi, uint32 aid) {
	if (aid == chi.id)
		return nullptr;
	map_session_data* s = map_id2sd(aid);
	if (s == nullptr || s->disguise)
		return nullptr;
	return s;
}

// Costumi da nascondere per questo giocatore guardato (0 se fa parte del party di chi guarda e c'e' l'eccezione)
inline uint32 costumi(const map_session_data& chi, const map_session_data& s, uint32 f) {
	if ((f & F_PARTY) && chi.status.party_id != 0 && chi.status.party_id == s.status.party_id)
		return 0;
	return f & F_COSTUMI;
}

// Pacchetti di un'unita' che entra nella vista (ferma, appena comparsa, in cammino)
template <typename P>
inline void unita(const map_session_data& chi, P& p, uint32 f) {
	map_session_data* s = guardato(chi, p.AID);
	if (s == nullptr)
		return;
	uint32 c = costumi(chi, *s, f);
	if (c & (F_TESTE | F_ALI | F_AURE)) {
		s_testa t = testa(*s, c);
		p.accessory = static_cast<decltype(p.accessory)>(t.basso);
		p.accessory3 = static_cast<decltype(p.accessory3)>(t.medio);
		p.accessory2 = static_cast<decltype(p.accessory2)>(t.alto);
		p.robe = static_cast<decltype(p.robe)>(t.mantello);
	}
	if (c & F_ARMI)
		p.weapon = 0;
	if (c & F_SCUDI)
		p.shield = 0;
	uint32 marca = 0;
	p.job = static_cast<decltype(p.job)>(classe(*s, p.job, marca, f));
	p.effectState = static_cast<decltype(p.effectState)>(opzione(*s, p.effectState, f));
	if (f & F_NOMI)
		p.font = 0;
}

// Chiamata con la copia del pacchetto per chi guarda, prima dell'invio. false = non mandarlo a lui.
inline bool filtra(const map_session_data& chi, uint8* buf, int32 len) {
	if (len < 8)
		return true;
	uint16 tipo = *reinterpret_cast<uint16*>(buf);
	switch (tipo) { // la prima cosa: tutti gli altri pacchetti escono subito
		case idle_unitType:
		case spawn_unitType:
		case unit_walkingType:
		case sendLookType:
		case HEADER_ZC_STATE_CHANGE:
		case HEADER_ZC_EQUIPMENT_EFFECT:
		case HEADER_ZC_EFST_SET_ENTER:
		case 0x0983: // ZC_MSG_STATE_CHANGE2 (clif_status_change_sub)
		case 0x0196: // ZC_MSG_STATE_CHANGE (fine di uno stato)
		case 0x02ef: // ZC_NOTIFY_FONT
			break;
		default:
			return true;
	}
	uint32 f = opzioni(chi);
	if (f == 0)
		return true;

	switch (tipo) {
		case idle_unitType:
			if (len >= static_cast<int32>(sizeof(packet_idle_unit)))
				unita(chi, *reinterpret_cast<packet_idle_unit*>(buf), f);
			break;
		case spawn_unitType:
			if (len >= static_cast<int32>(sizeof(packet_spawn_unit)))
				unita(chi, *reinterpret_cast<packet_spawn_unit*>(buf), f);
			break;
		case unit_walkingType:
			if (len >= static_cast<int32>(sizeof(packet_unit_walking)))
				unita(chi, *reinterpret_cast<packet_unit_walking*>(buf), f);
			break;
		case sendLookType: {
			if (len < static_cast<int32>(sizeof(PACKET_ZC_SPRITE_CHANGE)))
				break;
			PACKET_ZC_SPRITE_CHANGE& p = *reinterpret_cast<PACKET_ZC_SPRITE_CHANGE*>(buf);
			map_session_data* s = guardato(chi, p.AID);
			if (s == nullptr)
				break;
			uint32 c = costumi(chi, *s, f);
			switch (p.type) {
				case LOOK_BASE: {
					uint32 marca = p.val2;
					p.val = classe(*s, p.val, marca, f);
					p.val2 = marca;
					break;
				}
				case LOOK_WEAPON: // val = arma, val2 = scudo (clif_changelook)
					if (c & F_ARMI)
						p.val = 0;
					if (c & F_SCUDI)
						p.val2 = 0;
					break;
				case LOOK_SHIELD:
					if (c & F_SCUDI)
						p.val = 0;
					break;
				case LOOK_HEAD_BOTTOM:
				case LOOK_HEAD_MID:
				case LOOK_HEAD_TOP:
				case LOOK_ROBE:
					if (c & (F_TESTE | F_ALI | F_AURE)) {
						s_testa t = testa(*s, c);
						p.val = p.type == LOOK_HEAD_BOTTOM ? t.basso : p.type == LOOK_HEAD_MID ? t.medio : p.type == LOOK_HEAD_TOP ? t.alto : t.mantello;
					}
					break;
			}
			break;
		}
		case HEADER_ZC_STATE_CHANGE: {
			PACKET_ZC_STATE_CHANGE& p = *reinterpret_cast<PACKET_ZC_STATE_CHANGE*>(buf);
			if (map_session_data* s = guardato(chi, p.AID); s != nullptr)
				p.effectState = opzione(*s, p.effectState, f);
			break;
		}
		case HEADER_ZC_EQUIPMENT_EFFECT: { // effetti dei copricapi (aure, scintille...)
			PACKET_ZC_EQUIPMENT_EFFECT& p = *reinterpret_cast<PACKET_ZC_EQUIPMENT_EFFECT*>(buf);
			if (map_session_data* s = guardato(chi, p.aid); s != nullptr && (costumi(chi, *s, f) & F_AURE))
				return false;
			break;
		}
		case HEADER_ZC_EFST_SET_ENTER: { // stati visibili all'arrivo: la cavalcatura a noleggio
			PACKET_ZC_EFST_SET_ENTER& p = *reinterpret_cast<PACKET_ZC_EFST_SET_ENTER*>(buf);
			if ((f & F_CAVALCATURE) && p.type == EFST_ALL_RIDING && guardato(chi, p.targetID) != nullptr)
				return false;
			break;
		}
		case 0x0983:
		case 0x0196: { // <tipo>.W <id>.L ...
			uint16 efst = *reinterpret_cast<uint16*>(buf + 2);
			uint32 aid = *reinterpret_cast<uint32*>(buf + 4);
			if ((f & F_CAVALCATURE) && efst == EFST_ALL_RIDING && guardato(chi, aid) != nullptr)
				return false;
			break;
		}
		case 0x02ef: // <id>.L <font>.W
			if ((f & F_NOMI) && guardato(chi, *reinterpret_cast<uint32*>(buf + 2)) != nullptr)
				*reinterpret_cast<int16*>(buf + 6) = 0;
			break;
	}
	return true;
}

// --- Cambio di una voce: si rimandano i giocatori intorno ----------------------------------------------------------

inline int32 rimanda_sub(block_list* bl, va_list ap) {
	map_session_data* chi = va_arg(ap, map_session_data*);
	map_session_data* s = reinterpret_cast<map_session_data*>(bl);
	if (s == chi || (s->sc.option & (OPTION_HIDE | OPTION_CLOAK | OPTION_CHASEWALK | OPTION_INVISIBLE)))
		return 0;
	clif_clearunit_single(s->id, CLR_OUTSIGHT, *chi); // il client dimentica il vecchio aspetto...
	clif_getareachar_unit(chi, s);                    // ...e riceve quello nuovo (passa da filtra)
	return 0;
}

inline void cambiata(map_session_data& sd, const char*) {
	memoria().erase(sd.status.account_id);
	if (sd.prev == nullptr)
		return; // non ancora sulla mappa
	map_foreachinallarea(rimanda_sub, sd.m, sd.x - AREA_SIZE, sd.y - AREA_SIZE, sd.x + AREA_SIZE, sd.y + AREA_SIZE, BL_PC, &sd);
}

inline const bool registrato = [] {
	for (const s_voce& v : VOCI)
		impostazioni::al_cambio(v.chiave, cambiata);
	return true;
}();

} // namespace projectnt::giocatori
