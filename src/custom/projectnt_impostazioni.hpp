// Project NT: impostazioni dell'account della finestra "Project NT Settings" dell'estensione del client
// (tools/projectnt/dll/impostazioni.cpp). Le impostazioni del PC le salva la DLL (projectnt_impostazioni.ini nel client);
// qui stanno quelle che devono seguire l'account su ogni PC, o che servono al server (es. le mail degli avvisi di prezzo).
//
// - Ogni voce e' una variabile dell'account (acc_reg_num): #PNTI_<chiave>, chiave di [a-z0-9_], al massimo 24 caratteri.
// - Si salva la DIFFERENZA dal valore predefinito: 0 = predefinito, cosi' la variabile c'e' solo se il giocatore ha
//   cambiato qualcosa e cambiare un predefinito non tocca chi non l'ha mai cambiato. Chi legge (server o script)
//   aggiunge il predefinito: projectnt::impostazioni::leggi(sd, "chiave", predefinito).
// - Pacchetti (src/custom/projectnt_dll.hpp): la DLL chiede i valori delle chiavi che conosce (CZ_IMP_CHIEDI), il server
//   risponde quando le variabili dell'account sono caricate (ZC_IMP_VALORI); a ogni cambio CZ_IMP_SALVA.
//   @settings apre la finestra (ZC_IMP_APRI).
// - Liste dell'account (fase 1b, 06/12/2026: lista nera del loot, ignorati, beam...): tabella pnt_impostazioni_liste
//   (sql-files/projectnt_impostazioni.sql, da creare con root), in memoria per account dopo la prima lettura.
//   CZ_IMP_LISTA_CHIEDI -> ZC_IMP_LISTA, CZ_IMP_LISTA_CAMBIA (aggiungi, togli, svuota). Il server legge con lista().
// - Un modulo del server che deve reagire subito a un cambio (es. rimandare l'aspetto ai vicini) si registra con
//   al_cambio("chiave", funzione): viene chiamata dopo ogni CZ_IMP_SALVA / CZ_IMP_LISTA_CAMBIA di quella chiave.
#pragma once

#include <algorithm>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include <common/showmsg.hpp>
#include <common/sql.hpp>
#include <common/strlib.hpp>

#include "map/map.hpp"
#include "map/pc.hpp"
#include "map/script.hpp"

namespace projectnt::impostazioni {

inline constexpr size_t CHIAVE_MAX = 24; // "#PNTI_" + 24 = 30 caratteri: le variabili ne tengono 32
inline constexpr int32 VOCI_MAX = 64;    // chiavi per richiesta
inline constexpr size_t VALORE_MAX = 32; // un elemento di una lista (id di un oggetto, nome di un personaggio...)
inline constexpr size_t LISTA_MAX = 200; // elementi per lista (la DLL ha il suo massimo per ogni voce)

inline bool chiave_ok(const char* c, size_t n) {
	if (n == 0 || n > CHIAVE_MAX)
		return false;
	for (size_t i = 0; i < n; i++)
		if (!((c[i] >= 'a' && c[i] <= 'z') || (c[i] >= '0' && c[i] <= '9') || c[i] == '_'))
			return false;
	return true;
}

// Voci del personaggio sul server (gruppo B, 06/12/2026): una chiave che comincia con "pg_" (es. pg_blocco_exp) la DLL
// la registra come Account (stessi pacchetti), ma il server la salva nella variabile del PERSONAGGIO PNTI_<chiave>
// (senza #): ogni personaggio ha la sua, su ogni PC. La DLL richiede i valori a ogni ingresso in gioco, quindi a ogni
// cambio di personaggio. leggi_account() non le legge (sono del personaggio, non dell'account).
inline bool del_personaggio(const char* chiave) {
	return strncmp(chiave, "pg_", 3) == 0;
}

inline std::string variabile(const char* chiave) {
	return std::string(del_personaggio(chiave) ? "PNTI_" : "#PNTI_") + chiave;
}

// Differenza salvata (0 = predefinito) di un giocatore online con le variabili caricate
inline int32 differenza(map_session_data& sd, const char* chiave) {
	if (del_personaggio(chiave))
		return static_cast<int32>(pc_readglobalreg(&sd, add_str(variabile(chiave).c_str())));
	return static_cast<int32>(pc_readaccountreg(&sd, add_str(variabile(chiave).c_str())));
}

// Salva la differenza (0 = la variabile si cancella): CZ_IMP_SALVA
inline void salva(map_session_data& sd, const char* chiave, int32 d) {
	if (del_personaggio(chiave))
		pc_setglobalreg(&sd, add_str(variabile(chiave).c_str()), d);
	else
		pc_setaccountreg(&sd, add_str(variabile(chiave).c_str()), d);
}

// Valore di una voce per un giocatore online
inline int32 leggi(map_session_data& sd, const char* chiave, int32 predefinito) {
	return predefinito + differenza(sd, chiave);
}

// Valore di una voce per un account anche offline (dal database; online dalla memoria, che e' piu' aggiornata)
inline int32 leggi_account(uint32 account_id, const char* chiave, int32 predefinito) {
	map_session_data* sd = map_id2sd(account_id);
	if (sd != nullptr && sd->vars_ok)
		return leggi(*sd, chiave, predefinito);
	int32 d = 0;
	std::string v = variabile(chiave);
	if (Sql_Query(mmysql_handle, "SELECT `value` FROM `acc_reg_num` WHERE `account_id` = %u AND `key` = '%s' AND `index` = 0", account_id, v.c_str()) == SQL_SUCCESS) {
		char* dato;
		if (Sql_NextRow(mmysql_handle) == SQL_SUCCESS && Sql_GetData(mmysql_handle, 0, &dato, nullptr) == SQL_SUCCESS)
			d = static_cast<int32>(strtol(dato, nullptr, 10));
		Sql_FreeResult(mmysql_handle);
	} else
		Sql_ShowDebug(mmysql_handle);
	return predefinito + d;
}

// --- Avvisi ai moduli del server ----------------------------------------------------------------------------------

using t_al_cambio = void (*)(map_session_data& sd, const char* chiave);

inline std::unordered_map<std::string, std::vector<t_al_cambio>>& ascoltatori() {
	static std::unordered_map<std::string, std::vector<t_al_cambio>> a;
	return a;
}

// Da chiamare una volta (es. all'avvio del modulo): f viene chiamata quando il giocatore cambia quella voce o lista
inline void al_cambio(const char* chiave, t_al_cambio f) {
	ascoltatori()[chiave].push_back(f);
}

inline void avvisa(map_session_data& sd, const char* chiave) {
	auto it = ascoltatori().find(chiave);
	if (it != ascoltatori().end())
		for (t_al_cambio f : it->second)
			f(sd, chiave);
}

// --- Liste dell'account --------------------------------------------------------------------------------------------

inline bool valore_ok(const char* v, size_t n) {
	if (n == 0 || n > VALORE_MAX)
		return false;
	for (size_t i = 0; i < n; i++)
		if (static_cast<unsigned char>(v[i]) < 32)
			return false;
	return true;
}

// Tabella presente? (si controlla una volta)
inline bool liste_ok() {
	static int32 ok = -1;
	if (ok < 0) {
		ok = 0;
		if (Sql_Query(mmysql_handle, "SHOW TABLES LIKE 'pnt_impostazioni_liste'") == SQL_SUCCESS) {
			ok = Sql_NumRows(mmysql_handle) > 0 ? 1 : 0;
			Sql_FreeResult(mmysql_handle);
		}
		if (ok == 0)
			ShowWarning("Project NT: manca la tabella 'pnt_impostazioni_liste' (sql-files/projectnt_impostazioni.sql, come root): niente liste nelle impostazioni.\n");
	}
	return ok == 1;
}

// account -> chiave -> valori (in ordine di inserimento)
inline std::unordered_map<uint32, std::unordered_map<std::string, std::vector<std::string>>>& liste_in_memoria() {
	static std::unordered_map<uint32, std::unordered_map<std::string, std::vector<std::string>>> m;
	return m;
}

inline std::string sql_testo(const std::string& t) {
	std::vector<char> buf(t.size() * 2 + 1);
	Sql_EscapeString(mmysql_handle, buf.data(), t.c_str());
	return buf.data();
}

// Valori di una lista dell'account (dal database la prima volta)
inline const std::vector<std::string>& lista(uint32 account_id, const char* chiave) {
	auto& acc = liste_in_memoria()[account_id];
	auto it = acc.find(chiave);
	if (it != acc.end())
		return it->second;
	std::vector<std::string>& v = acc[chiave];
	if (liste_ok() && Sql_Query(mmysql_handle, "SELECT `valore` FROM `pnt_impostazioni_liste` WHERE `account_id` = %u AND `chiave` = '%s' ORDER BY `id`",
		account_id, sql_testo(chiave).c_str()) == SQL_SUCCESS) {
		char* d;
		while (Sql_NextRow(mmysql_handle) == SQL_SUCCESS && v.size() < LISTA_MAX)
			if (Sql_GetData(mmysql_handle, 0, &d, nullptr) == SQL_SUCCESS && d != nullptr)
				v.emplace_back(d);
		Sql_FreeResult(mmysql_handle);
	}
	return v;
}

// Liste del personaggio (gruppo E, 06/12/2026): come per le voci, una lista con la chiave che comincia con "pg_" e'
// del PERSONAGGIO. Stessa tabella e stesse funzioni: nella colonna account_id va il char_id (gli id dei personaggi e
// degli account non si scontrano, perche' una lista dell'account non ha mai la chiave "pg_"). I pacchetti chiamano
// lista()/cambia_lista() con proprietario(sd, chiave).
inline uint32 proprietario(const map_session_data& sd, const char* chiave) {
	return del_personaggio(chiave) ? sd.status.char_id : sd.status.account_id;
}

inline bool in_lista(uint32 account_id, const char* chiave, const std::string& valore) {
	const auto& v = lista(account_id, chiave);
	return std::find(v.begin(), v.end(), valore) != v.end();
}

// azione: 1 aggiungi, 2 togli, 3 svuota. false = niente cambiato (gia' presente, piena, tabella mancante)
inline bool cambia_lista(uint32 account_id, uint8 azione, const char* chiave, const std::string& valore) {
	if (!liste_ok())
		return false;
	std::vector<std::string>& v = const_cast<std::vector<std::string>&>(lista(account_id, chiave));
	std::string c = sql_testo(chiave), val = sql_testo(valore);
	if (azione == 1) {
		if (v.size() >= LISTA_MAX || std::find(v.begin(), v.end(), valore) != v.end())
			return false;
		if (Sql_Query(mmysql_handle, "INSERT INTO `pnt_impostazioni_liste` (`account_id`, `chiave`, `valore`) VALUES (%u, '%s', '%s')",
			account_id, c.c_str(), val.c_str()) != SQL_SUCCESS) {
			Sql_ShowDebug(mmysql_handle);
			return false;
		}
		v.push_back(valore);
	} else if (azione == 2) {
		auto it = std::find(v.begin(), v.end(), valore);
		if (it == v.end())
			return false;
		if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_impostazioni_liste` WHERE `account_id` = %u AND `chiave` = '%s' AND `valore` = '%s'",
			account_id, c.c_str(), val.c_str()) != SQL_SUCCESS)
			Sql_ShowDebug(mmysql_handle);
		v.erase(it);
	} else if (azione == 3) {
		if (v.empty())
			return false;
		if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_impostazioni_liste` WHERE `account_id` = %u AND `chiave` = '%s'", account_id, c.c_str()) != SQL_SUCCESS)
			Sql_ShowDebug(mmysql_handle);
		v.clear();
	} else
		return false;
	return true;
}

} // namespace projectnt::impostazioni
