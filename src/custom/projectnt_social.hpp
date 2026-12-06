// Project NT: lista degli ignorati permanente (finestra Project NT Settings, sezione Social, scheda "Ignore list";
// gruppo G di tools/projectnt/client/impostazioni_piano.md). Le voci le registra la DLL (tools/projectnt/dll/voci_social.cpp),
// qui il server le usa. Tutto e' salvato sull'ACCOUNT (projectnt_impostazioni.hpp).
//
// Voci:
// - ign_lista (lista, max 50 nomi di personaggio, maiuscole e minuscole contano come in rAthena):
//   i loro sussurri sono bloccati (chi scrive riceve la risposta ufficiale "non vuole ricevere i tuoi messaggi") e la
//   loro chat pubblica (anche nelle chat room) non arriva al giocatore.
// - ign_party_gilda: nasconde anche i loro messaggi di party e di gilda.
// - ign_richieste: niente richieste di scambio, inviti al party e alla gilda, richieste di amicizia da loro
//   (chi chiede riceve il rifiuto normale, come se il giocatore avesse detto no).
// - ign_tutti: vale anche per gli altri personaggi dello stesso account di un nome in lista. Non si dice mai quali sono
//   (niente nomi, numero o messaggi): si nascondono e basta.
//
// /ex nome e /in nome (CZ_SETTING_WHISPER_PC, lo stesso pacchetto della voce "Ignore" del menu col tasto destro su un
// personaggio, che prima si chiamava "Block Chat (Toggle)") aggiungono e tolgono il nome dalla lista degli ignorati.
// /exall e /inall (CZ_SETTING_WHISPER_STATE) sono spenti (decisione di Simone, 06/12/2026): solo un messaggio che porta
// a @settings. sd->ignore di rAthena resta vuoto.
//
// GM: come rAthena, per i SUSSURRI un GM di livello di gruppo piu' alto del giocatore non viene bloccato. Per chat,
// party, gilda e richieste rAthena non ha niente: li' anche i GM sono nascosti.
//
// Agganci in rAthena (cerca "projectnt::social"):
// - clif.cpp: clif_parse_WisMessage (sussurri), clif_parse_GlobalMessage / PartyMessage / GuildMessage aprono un
//   `Parla` e clif_send (AREA, CHAT, PARTY, GILDA) chiede salta() per ogni destinatario; clif_parse_PMIgnore /
//   PMIgnoreAll (/ex /in); clif_parse_FriendsListAdd (amicizia).
// - trade.cpp (trade_traderequest), party.cpp (party_invite), guild.cpp (guild_invite), intif.cpp (sussurri che
//   arrivano da un altro map-server: ne abbiamo uno solo, ma cosi' il blocco vale sempre).
#pragma once

#include <algorithm>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include <common/showmsg.hpp>
#include <common/sql.hpp>
#include <common/timer.hpp>

#include "map/clif.hpp"
#include "map/map.hpp"
#include "map/pc.hpp"

#include "projectnt_impostazioni.hpp"

namespace projectnt::social {

// Chiavi delle voci (uguali a quelle di voci_social.cpp nella DLL)
inline constexpr const char* CHIAVE_LISTA = "ign_lista";
inline constexpr const char* CHIAVE_PARTY_GILDA = "ign_party_gilda";
inline constexpr const char* CHIAVE_RICHIESTE = "ign_richieste";
inline constexpr const char* CHIAVE_TUTTI = "ign_tutti";
inline constexpr size_t LISTA_MASSIMO = 50;           // come la DLL: oltre il 50esimo nome non conta
inline constexpr t_tick ACCOUNT_VALIDI = 5 * 60 * 1000; // ogni quanto si rileggono gli account dei nomi (nomi cambiati)

enum class Tipo { Sussurro, Pubblica, Party, Gilda, Richiesta };

// --- Account dei nomi in lista (solo per ign_tutti) ----------------------------------------------------------------

struct s_account_lista {
	std::unordered_set<uint32> account;
	t_tick letto = 0;
};

// account di chi ignora -> account dei personaggi della sua lista
inline std::unordered_map<uint32, s_account_lista>& account_in_memoria() {
	static std::unordered_map<uint32, s_account_lista> m;
	return m;
}

inline void dimentica(map_session_data& sd, const char*) {
	account_in_memoria().erase(sd.status.account_id);
}

inline const bool registrato = [] {
	impostazioni::al_cambio(CHIAVE_LISTA, dimentica);
	impostazioni::al_cambio(CHIAVE_TUTTI, dimentica);
	return true;
}();

// Account dei personaggi in lista (dal database, i nomi devono essere uguali anche nelle maiuscole)
inline const std::unordered_set<uint32>& account_ignorati(uint32 account_id) {
	(void)registrato;
	auto& m = account_in_memoria();
	auto it = m.find(account_id);
	if (it != m.end() && DIFF_TICK(gettick(), it->second.letto) < ACCOUNT_VALIDI)
		return it->second.account;
	s_account_lista& a = m[account_id];
	a.account.clear();
	a.letto = gettick();
	const auto& lista = impostazioni::lista(account_id, CHIAVE_LISTA);
	size_t n = std::min(lista.size(), LISTA_MASSIMO);
	if (n == 0)
		return a.account;
	std::string in;
	for (size_t i = 0; i < n; i++) {
		if (i > 0)
			in += ",";
		in += "'" + impostazioni::sql_testo(lista[i]) + "'";
	}
	if (Sql_Query(mmysql_handle, "SELECT `name`, `account_id` FROM `char` WHERE `name` IN (%s)", in.c_str()) == SQL_SUCCESS) {
		char *nome, *acc;
		while (Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
			if (Sql_GetData(mmysql_handle, 0, &nome, nullptr) != SQL_SUCCESS || Sql_GetData(mmysql_handle, 1, &acc, nullptr) != SQL_SUCCESS || nome == nullptr || acc == nullptr)
				continue;
			// il confronto di MySQL ignora le maiuscole: qui si tiene solo il nome scritto uguale
			for (size_t i = 0; i < n; i++)
				if (lista[i] == nome) {
					a.account.insert(static_cast<uint32>(strtoul(acc, nullptr, 10)));
					break;
				}
		}
		Sql_FreeResult(mmysql_handle);
	} else
		Sql_ShowDebug(mmysql_handle);
	return a.account;
}

// --- Chi ignora chi ------------------------------------------------------------------------------------------------

inline bool nome_in_lista(uint32 account_id, const char* nome) {
	const auto& lista = impostazioni::lista(account_id, CHIAVE_LISTA);
	size_t n = std::min(lista.size(), LISTA_MASSIMO);
	for (size_t i = 0; i < n; i++)
		if (lista[i] == nome)
			return true;
	return false;
}

inline bool voce(const map_session_data& sd, const char* chiave) {
	map_session_data& s = const_cast<map_session_data&>(sd);
	return s.vars_ok && impostazioni::leggi(s, chiave, 0) != 0;
}

// `chi` ignora il personaggio `nome` dell'account `account_altro` (0 = account sconosciuto) per questo tipo di messaggio?
inline bool ignora(const map_session_data& chi, const char* nome, uint32 account_altro, Tipo t) {
	if (account_altro != 0 && account_altro == chi.status.account_id)
		return false; // mai i propri personaggi
	if (t == Tipo::Party || t == Tipo::Gilda) {
		if (!voce(chi, CHIAVE_PARTY_GILDA))
			return false;
	} else if (t == Tipo::Richiesta) {
		if (!voce(chi, CHIAVE_RICHIESTE))
			return false;
	}
	if (impostazioni::lista(chi.status.account_id, CHIAVE_LISTA).empty())
		return false;
	if (nome_in_lista(chi.status.account_id, nome))
		return true;
	if (account_altro != 0 && voce(chi, CHIAVE_TUTTI))
		return account_ignorati(chi.status.account_id).count(account_altro) > 0;
	return false;
}

inline bool ignora(const map_session_data& chi, const map_session_data& altro, Tipo t) {
	return ignora(chi, altro.status.name, altro.status.account_id, t);
}

// --- Chat (pubblica, party, gilda): chi parla, fino alla fine del blocco --------------------------------------------

struct s_parla {
	const map_session_data* sd = nullptr;
	Tipo tipo = Tipo::Pubblica;
};

inline s_parla& corrente() {
	static s_parla p;
	return p;
}

struct Parla {
	s_parla prima;
	Parla(const map_session_data& sd, Tipo t) : prima(corrente()) { corrente() = { &sd, t }; }
	~Parla() { corrente() = prima; }
	Parla(const Parla&) = delete;
	Parla& operator=(const Parla&) = delete;
};

// clif_send: true = non mandare a questo giocatore il messaggio di chi sta parlando
inline bool salta(const map_session_data* destinatario) {
	const s_parla& p = corrente();
	if (p.sd == nullptr || destinatario == nullptr || destinatario == p.sd)
		return false;
	return ignora(*destinatario, *p.sd, p.tipo);
}

// --- Sussurri -------------------------------------------------------------------------------------------------------

// clif_parse_WisMessage: come per sd->ignore di rAthena, un GM di livello piu' alto non viene bloccato
inline bool sussurro_bloccato(const map_session_data& chi_scrive, const map_session_data& destinatario) {
	if (pc_get_group_level(&chi_scrive) > pc_get_group_level(&destinatario))
		return false;
	return ignora(destinatario, chi_scrive, Tipo::Sussurro);
}

// intif_parse_WisMessage: sussurro da un altro map-server (si conosce solo il nome e il livello GM di chi scrive)
inline bool sussurro_bloccato(const char* nome, int32 livello_gm, const map_session_data& destinatario) {
	if (livello_gm > pc_get_group_level(&destinatario))
		return false;
	uint32 account = 0;
	if (voce(destinatario, CHIAVE_TUTTI) && !nome_in_lista(destinatario.status.account_id, nome)) {
		std::string n = impostazioni::sql_testo(nome);
		if (Sql_Query(mmysql_handle, "SELECT `name`, `account_id` FROM `char` WHERE `name` = '%s'", n.c_str()) == SQL_SUCCESS) {
			char *d, *acc;
			while (Sql_NextRow(mmysql_handle) == SQL_SUCCESS)
				if (Sql_GetData(mmysql_handle, 0, &d, nullptr) == SQL_SUCCESS && d != nullptr && strcmp(d, nome) == 0
					&& Sql_GetData(mmysql_handle, 1, &acc, nullptr) == SQL_SUCCESS && acc != nullptr)
					account = static_cast<uint32>(strtoul(acc, nullptr, 10));
			Sql_FreeResult(mmysql_handle);
		} else
			Sql_ShowDebug(mmysql_handle);
	}
	return ignora(destinatario, nome, account, Tipo::Sussurro);
}

// --- Richieste (scambio, party, gilda, amicizia) --------------------------------------------------------------------

inline bool richiesta_bloccata(const map_session_data& chi_chiede, const map_session_data& destinatario) {
	return ignora(destinatario, chi_chiede, Tipo::Richiesta);
}

// --- /ex nome, /in nome (e "Ignore" nel menu sul personaggio): la lista degli ignorati ---------------------------------

// tipo 0 = aggiungi (/ex), 1 = togli (/in). Restituisce il codice per clif_wisexin: 0 fatto, 1 fallito, 2 lista piena
inline uint8 ex_nome(map_session_data& sd, const char* nome, uint8 tipo) {
	(void)registrato;
	size_t n = strnlen(nome, NAME_LENGTH);
	if (n == 0 || strcmp(nome, wisp_server_name) == 0 || !impostazioni::valore_ok(nome, n))
		return 1;
	uint32 acc = sd.status.account_id;
	char msg[CHAT_SIZE_MAX];
	if (tipo == 0) {
		if (nome_in_lista(acc, nome))
			return 0;
		if (impostazioni::lista(acc, CHIAVE_LISTA).size() >= LISTA_MASSIMO) {
			clif_displaymessage(sd.fd, "Your ignore list is full (50). Remove someone in @settings > Ignore list.");
			return 2;
		}
		if (!impostazioni::cambia_lista(acc, 1, CHIAVE_LISTA, nome))
			return 1;
		safesnprintf(msg, sizeof(msg), "%s is now in your ignore list (@settings > Ignore list).", nome);
	} else {
		if (!impostazioni::cambia_lista(acc, 2, CHIAVE_LISTA, nome))
			return 0; // non c'era: per il client e' comunque "non bloccato"
		safesnprintf(msg, sizeof(msg), "%s is no longer in your ignore list.", nome);
	}
	impostazioni::avvisa(sd, CHIAVE_LISTA);
	clif_displaymessage(sd.fd, msg);
	return 0;
}

// /exall e /inall: spenti (la lista non ha un "ignora tutti")
inline bool ex_spento(map_session_data& sd) {
	clif_displaymessage(sd.fd, "/exall and /inall are disabled. Use @settings > Ignore list (Social) to ignore players.");
	return true;
}

} // namespace projectnt::social
