// Project NT: scheda "Loot" della finestra Project NT Settings (gruppo E di tools/projectnt/client/impostazioni_piano.md).
// Le voci le registra la DLL (tools/projectnt/dll/voci_loot.cpp); qui il server le usa. Prendono il posto dello stato
// di @autoloot / @alootid / @autoloottype di rAthena, che si perdeva a ogni uscita: ora tutto e' salvato e vale
// PER PERSONAGGIO (chiavi "pg_", vedi projectnt_impostazioni.hpp), anche per chi non ha la DLL (comandi).
//
// Voci (variabili del personaggio PNTI_<chiave>, si salva la differenza dal predefinito):
// - pg_loot: auto loot acceso (0/1). Vale solo per la soglia: tipi e Always loot funzionano anche da spento,
//   come @alootid e @autoloottype in rAthena.
// - pg_loot_soglia: probabilita' massima del drop, in centesimi di % come @autoloot (1 = 0.01%, 10000 = 100%, predefinito).
// - pg_loot_cura, _usabili, _etc, _armature, _armi, _carte, _munizioni: tipi sempre raccolti.
// Liste del personaggio (pnt_impostazioni_liste, char_id nella colonna account_id): pg_loot_sempre (max 50),
// pg_loot_mai (max 40), id degli oggetti come testo.
//
// Regole (mob_item_drop in mob.cpp, al posto del controllo di rAthena), in ordine:
//   1. Never loot -> resta a terra;  2. Always loot -> si raccoglie;  3. tipo spuntato -> si raccoglie;
//   4. auto loot acceso e probabilita' <= soglia -> si raccoglie.
// Il resto non cambia: chi e' troppo carico lascia l'oggetto a terra (party_share_loot -> pc_additem), il party divide
// come prima (anche "Don't receive party loot" del gruppo B), idle_no_autoloot, AUTOLOOT_DISTANCE, homunculus.
//
// Comandi (ACMD_DEF2 in atcommand.cpp): @autoloot, @alootid e @autoloottype cambiano queste stesse voci e rimandano
// i valori alla DLL, cosi' la finestra aperta si aggiorna. @alootid non ha piu' il limite di 10 (AUTOLOOTITEM_SIZE).
#pragma once

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>

#include <common/showmsg.hpp>
#include <common/strlib.hpp>

#include "map/atcommand.hpp"
#include "map/battle.hpp"
#include "map/clif.hpp"
#include "map/itemdb.hpp"
#include "map/pc.hpp"

#include "projectnt_dll.hpp"
#include "projectnt_impostazioni.hpp"

namespace projectnt::loot {

inline constexpr const char* ACCESO = "pg_loot";
inline constexpr const char* SOGLIA = "pg_loot_soglia";
inline constexpr int32 SOGLIA_PREDEFINITA = 10000; // 100%
inline constexpr const char* SEMPRE = "pg_loot_sempre";
inline constexpr const char* MAI = "pg_loot_mai";
inline constexpr size_t SEMPRE_MAX = 50; // = massimo delle liste in voci_loot.cpp
inline constexpr size_t MAI_MAX = 40;

// Tipi della scheda: chiave, nome per i comandi (come @autoloottype), numero di @autoloottype
struct Tipo {
	const char* chiave;
	const char* nome;
	int32 numero;
};
inline constexpr Tipo TIPI[] = {
	{ "pg_loot_cura", "healing", IT_HEALING },  { "pg_loot_usabili", "usable", IT_USABLE },
	{ "pg_loot_etc", "etc", IT_ETC },           { "pg_loot_armature", "armor", IT_ARMOR },
	{ "pg_loot_armi", "weapon", IT_WEAPON },    { "pg_loot_carte", "card", IT_CARD },
	{ "pg_loot_munizioni", "ammo", IT_AMMO },
};

// Voce del tipo di un oggetto (nullptr = nessuna). Tipi di rAthena senza casella messi con il piu' vicino.
inline const char* chiave_tipo(item_types t) {
	switch (t) {
		case IT_HEALING: return "pg_loot_cura";
		case IT_USABLE: case IT_DELAYCONSUME: case IT_CASH: return "pg_loot_usabili";
		case IT_ETC: case IT_PETEGG: return "pg_loot_etc";
		case IT_ARMOR: case IT_PETARMOR: case IT_SHADOWGEAR: return "pg_loot_armature";
		case IT_WEAPON: return "pg_loot_armi";
		case IT_CARD: return "pg_loot_carte";
		case IT_AMMO: return "pg_loot_munizioni";
		default: return nullptr;
	}
}

inline int32 soglia(map_session_data& sd) {
	int32 s = impostazioni::leggi(sd, SOGLIA, SOGLIA_PREDEFINITA);
	return s < 1 ? 1 : s > 10000 ? 10000 : s;
}

inline bool acceso(map_session_data& sd) {
	return impostazioni::leggi(sd, ACCESO, 0) != 0;
}

inline const std::vector<std::string>& lista(map_session_data& sd, const char* chiave) {
	return impostazioni::lista(sd.status.char_id, chiave);
}

// mob_item_drop: questo oggetto va direttamente nell'inventario? drop_rate in centesimi di % (come @autoloot)
inline bool raccoglie(map_session_data& sd, t_itemid nameid, int32 drop_rate) {
	if (!sd.vars_ok)
		return false;
	std::string id = std::to_string(nameid);
	if (impostazioni::in_lista(sd.status.char_id, MAI, id))
		return false;
	if (impostazioni::in_lista(sd.status.char_id, SEMPRE, id))
		return true;
	const char* t = chiave_tipo(itemdb_type(nameid));
	if (t != nullptr && impostazioni::leggi(sd, t, 0) != 0)
		return true;
	if (battle_config.item_auto_get) // configurazione del server: tutti raccolgono tutto
		return true;
	return acceso(sd) && drop_rate <= soglia(sd);
}

// Lo stato di rAthena segue le voci (lo leggono solo gli script, has_autoloot)
inline void sincronizza(map_session_data& sd) {
	if (!sd.vars_ok)
		return;
	sd.state.autoloot = static_cast<uint16>(acceso(sd) ? soglia(sd) : 0);
	uint16 tipi = 0;
	for (const Tipo& t : TIPI)
		if (impostazioni::leggi(sd, t.chiave, 0) != 0)
			tipi |= static_cast<uint16>(1 << t.numero);
	sd.state.autoloottype = tipi;
	sd.state.autolooting = 0; // l'elenco di rAthena (autolootid) non si usa piu'
}

inline void al_cambio_voce(map_session_data& sd, const char*) {
	sincronizza(sd);
}

inline const bool registrato = [] {
	impostazioni::al_cambio(ACCESO, al_cambio_voce);
	impostazioni::al_cambio(SOGLIA, al_cambio_voce);
	for (const Tipo& t : TIPI)
		impostazioni::al_cambio(t.chiave, al_cambio_voce);
	return true;
}();

// pc_reg_received: variabili arrivate. Le liste si leggono subito dal database (non al primo drop).
inline void login(map_session_data& sd) {
	(void)registrato;
	sincronizza(sd);
	lista(sd, SEMPRE);
	lista(sd, MAI);
}

// --- Comandi --------------------------------------------------------------------------------------------------------

// Rimanda alla DLL (se c'e') i valori di queste voci: la finestra aperta mostra subito il cambio
inline void manda_valori(map_session_data& sd, std::initializer_list<const char*> chiavi) {
	if (sd.pnt_dll < 4)
		return;
	char dati[1 + 16 * 28] = {};
	size_t k = 0;
	for (const char* c : chiavi) {
		if (k >= 16)
			break;
		strncpy(dati + 1 + k * 28, c, 24);
		int32 d = impostazioni::differenza(sd, c);
		memcpy(dati + 1 + k * 28 + 24, &d, 4);
		k++;
	}
	dati[0] = static_cast<char>(k);
	dll::manda(sd, dll::ZC_IMP_VALORI, dati, 1 + k * 28);
}

inline void imposta(map_session_data& sd, const char* chiave, int32 valore, int32 predefinito) {
	impostazioni::salva(sd, chiave, valore - predefinito);
	impostazioni::avvisa(sd, chiave);
	manda_valori(sd, { chiave });
}

inline bool cambia_lista(map_session_data& sd, uint8 azione, const char* chiave, const std::string& valore) {
	bool ok = impostazioni::cambia_lista(sd.status.char_id, azione, chiave, valore);
	if (ok)
		impostazioni::avvisa(sd, chiave);
	if (sd.pnt_dll >= 5)
		dll::manda_lista(sd, chiave);
	return ok;
}

inline const char* SUGGERIMENTO = "All loot settings: @settings Loot (Project NT client).";

inline bool pronto(int32 fd, map_session_data& sd) {
	if (sd.vars_ok)
		return true;
	clif_displaymessage(fd, "Your settings are still loading, try again in a moment.");
	return false;
}

// @autoloot [on | off | <% 0.01-100>]: senza niente accende/spegne, 0 spegne
inline int32 cmd_autoloot(int32 fd, map_session_data& sd, const char* message) {
	if (!pronto(fd, sd))
		return -1;
	bool on;
	int32 rate = soglia(sd);
	if (message == nullptr || *message == '\0')
		on = !acceso(sd);
	else if (strcmpi(message, "on") == 0)
		on = true;
	else if (strcmpi(message, "off") == 0)
		on = false;
	else {
		rate = static_cast<int32>(std::lround(atof(message) * 100));
		on = rate > 0;
		rate = rate < 1 ? soglia(sd) : rate > 10000 ? 10000 : rate;
	}
	impostazioni::salva(sd, SOGLIA, rate - SOGLIA_PREDEFINITA);
	impostazioni::salva(sd, ACCESO, on ? 1 : 0);
	impostazioni::avvisa(sd, ACCESO);
	manda_valori(sd, { ACCESO, SOGLIA });
	char testo[CHAT_SIZE_MAX];
	if (on) {
		safesnprintf(testo, sizeof(testo), msg_txt(&sd, 1187), rate / 100.); // Autolooting items with drop rates of %0.02f%% and below.
		clif_displaymessage(fd, testo);
	} else
		clif_displaymessage(fd, msg_txt(&sd, 1188)); // Autoloot is now off.
	return 0;
}

inline void scrivi_oggetto(int32 fd, std::shared_ptr<item_data> d, const char* prima) {
	char testo[CHAT_SIZE_MAX];
	safesnprintf(testo, sizeof(testo), "%s'%s'/'%s' {%u}", prima, d->name.c_str(), item_db.create_item_link(d).c_str(), d->nameid);
	clif_displaymessage(fd, testo);
}

// @alootid [+<oggetto> | -<oggetto> | reset]: lista Always loot
inline int32 cmd_alootid(int32 fd, map_session_data& sd, const char* message) {
	if (!pronto(fd, sd))
		return -1;
	int32 azione = 3; // 1 aggiungi, 2 togli, 3 aiuto e lista, 4 svuota
	if (message != nullptr && *message != '\0') {
		if (message[0] == '+') {
			message++;
			azione = 1;
		} else if (message[0] == '-') {
			message++;
			azione = 2;
		} else if (strcmpi(message, "reset") == 0)
			azione = 4;
	}
	std::shared_ptr<item_data> d;
	if (azione <= 2) {
		d = item_db.find(strtoul(message, nullptr, 10));
		if (d == nullptr)
			d = item_db.searchname(message);
		if (d == nullptr) {
			clif_displaymessage(fd, msg_txt(&sd, 1189)); // Item not found.
			return -1;
		}
	}
	const auto& v = lista(sd, SEMPRE);
	char testo[CHAT_SIZE_MAX];
	switch (azione) {
		case 1: {
			std::string id = std::to_string(d->nameid);
			if (impostazioni::in_lista(sd.status.char_id, SEMPRE, id)) {
				clif_displaymessage(fd, msg_txt(&sd, 1190)); // You're already autolooting this item.
				return -1;
			}
			if (v.size() >= SEMPRE_MAX) {
				safesnprintf(testo, sizeof(testo), "Your Always loot list is full (%d items). Remove some items first with @alootid -<item name or ID>.", static_cast<int32>(SEMPRE_MAX));
				clif_displaymessage(fd, testo);
				return -1;
			}
			if (!cambia_lista(sd, 1, SEMPRE, id)) {
				clif_displaymessage(fd, "The item could not be added (server error).");
				return -1;
			}
			scrivi_oggetto(fd, d, "Autolooting item: ");
			if (impostazioni::in_lista(sd.status.char_id, MAI, id))
				clif_displaymessage(fd, "This item is also on your Never loot list, which wins: it stays on the ground until you remove it from there (@settings Loot).");
			break;
		}
		case 2:
			if (!cambia_lista(sd, 2, SEMPRE, std::to_string(d->nameid))) {
				clif_displaymessage(fd, msg_txt(&sd, 1193)); // You're currently not autolooting this item.
				return -1;
			}
			scrivi_oggetto(fd, d, "Removed from your Always loot list: ");
			break;
		case 3:
			safesnprintf(testo, sizeof(testo), "You can have %d items on your Always loot list. They are picked up even with @autoloot off.", static_cast<int32>(SEMPRE_MAX));
			clif_displaymessage(fd, testo);
			clif_displaymessage(fd, msg_txt(&sd, 1196)); // To add an item to the list, use "@alootid +<item name or ID>". To remove an item, use "@alootid -<item name or ID>".
			clif_displaymessage(fd, msg_txt(&sd, 1197)); // "@alootid reset" will clear your autolootitem list.
			clif_displaymessage(fd, SUGGERIMENTO);
			if (v.empty())
				clif_displaymessage(fd, "Your Always loot list is empty.");
			else {
				safesnprintf(testo, sizeof(testo), "Items on your Always loot list (%d / %d):", static_cast<int32>(v.size()), static_cast<int32>(SEMPRE_MAX));
				clif_displaymessage(fd, testo);
				for (const std::string& e : v) {
					std::shared_ptr<item_data> o = item_db.find(strtoul(e.c_str(), nullptr, 10));
					if (o != nullptr)
						scrivi_oggetto(fd, o, "  ");
				}
			}
			break;
		case 4:
			cambia_lista(sd, 3, SEMPRE, "");
			clif_displaymessage(fd, "Your Always loot list has been reset.");
			break;
	}
	return 0;
}

// @autoloottype [+<tipo> | -<tipo> | reset]: tipi sempre raccolti (nome o numero di rAthena)
inline int32 cmd_autoloottype(int32 fd, map_session_data& sd, const char* message) {
	if (!pronto(fd, sd))
		return -1;
	int32 azione = 3;
	if (message != nullptr && *message != '\0') {
		if (message[0] == '+') {
			message++;
			azione = 1;
		} else if (message[0] == '-') {
			message++;
			azione = 2;
		} else if (strcmpi(message, "reset") == 0)
			azione = 4;
	}
	const Tipo* tipo = nullptr;
	if (azione <= 2) {
		bool numero = *message >= '0' && *message <= '9';
		for (const Tipo& t : TIPI)
			if (numero ? atoi(message) == t.numero : (strlen(message) >= 3 && strncmpi(message, t.nome, strlen(message)) == 0))
				tipo = &t;
		if (tipo == nullptr) {
			clif_displaymessage(fd, "Item type not found. Types: healing = 0, usable = 2, etc = 3, armor = 4, weapon = 5, card = 6, ammo = 10.");
			return -1;
		}
	}
	char testo[CHAT_SIZE_MAX];
	switch (azione) {
		case 1:
		case 2: {
			bool attuale = impostazioni::leggi(sd, tipo->chiave, 0) != 0;
			if (attuale == (azione == 1)) {
				clif_displaymessage(fd, msg_txt(&sd, azione == 1 ? 1481 : 1484)); // You're already / currently not autolooting this item type.
				return -1;
			}
			imposta(sd, tipo->chiave, azione == 1 ? 1 : 0, 0);
			safesnprintf(testo, sizeof(testo), azione == 1 ? "Autolooting item type: '%s' {%d}" : "Removed item type: '%s' {%d} from your autoloot types.", tipo->nome, tipo->numero);
			clif_displaymessage(fd, testo);
			break;
		}
		case 3: {
			clif_displaymessage(fd, msg_txt(&sd, 1486)); // To add an item type to the list, use "@aloottype +<type name or ID>". ...
			clif_displaymessage(fd, "Types: healing = 0, usable = 2, etc = 3, armor = 4, weapon = 5, card = 6, ammo = 10. They are picked up even with @autoloot off.");
			clif_displaymessage(fd, msg_txt(&sd, 1488)); // "@aloottype reset" will clear your autoloottype list.
			clif_displaymessage(fd, SUGGERIMENTO);
			std::string elenco;
			for (const Tipo& t : TIPI)
				if (impostazioni::leggi(sd, t.chiave, 0) != 0)
					elenco += std::string(elenco.empty() ? "" : ", ") + t.nome;
			if (elenco.empty())
				clif_displaymessage(fd, msg_txt(&sd, 1489)); // Your autoloottype list is empty.
			else {
				safesnprintf(testo, sizeof(testo), "Item types you always loot: %s", elenco.c_str());
				clif_displaymessage(fd, testo);
			}
			break;
		}
		case 4:
			for (const Tipo& t : TIPI)
				impostazioni::salva(sd, t.chiave, 0);
			impostazioni::avvisa(sd, TIPI[0].chiave);
			manda_valori(sd, { TIPI[0].chiave, TIPI[1].chiave, TIPI[2].chiave, TIPI[3].chiave, TIPI[4].chiave, TIPI[5].chiave, TIPI[6].chiave });
			clif_displaymessage(fd, msg_txt(&sd, 1491)); // Your autoloottype list has been reset.
			break;
	}
	return 0;
}

} // namespace projectnt::loot
