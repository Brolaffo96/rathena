// Project NT: mercato (negozi dei giocatori tenuti da un clone). Spiegazione in projectnt_mercato.hpp.

#include "projectnt_mercato.hpp"
#include "projectnt_impostazioni.hpp"

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "common/malloc.hpp"
#include "common/mmo.hpp"
#include "common/random.hpp"
#include "common/showmsg.hpp"
#include "common/socket.hpp"
#include "common/sql.hpp"
#include "common/strlib.hpp"
#include "common/timer.hpp"
#include "map/achievement.hpp"
#include "map/battle.hpp"
#include "map/buyingstore.hpp"
#include "map/chrif.hpp"
#include "map/clif.hpp"
#include "map/intif.hpp"
#include "map/itemdb.hpp"
#include "map/log.hpp"
#include "map/map.hpp"
#include "map/npc.hpp"
#include "map/path.hpp"
#include "map/pc.hpp"
#include "map/searchstore.hpp"
#include "map/skill.hpp"
#include "map/unit.hpp"
#include "map/vending.hpp"

#include "projectnt_dll.hpp"
#include "projectnt_viaggi.hpp"

namespace projectnt::mercato {

// Nome dell'NPC modello (npc/custom/projectnt/mercato.txt): i cloni sono suoi duplicati.
static const char* NPC_MODELLO = "PNT_Negozio";
// Mittente delle mail del mercato.
static const char* MITTENTE = "Market";
// Id finti degli effetti a terra (visti solo dal giocatore che sceglie la cella).
static const int32 ID_CELLE = 2000000000;
static const int32 ID_PROVA = 2100000000;

struct s_oggetto {
	item it;          // it.amount = quantita' ancora in vendita (0 = finito)
	uint32 prezzo;
};

struct s_negozio {
	uint32 id;
	uint32 account_id, char_id;
	std::string nome, titolo, mappa;
	int16 m, x, y;
	uint8 dir;
	view_data vd;
	time_t scade;
	int32 npc_id = 0;
	std::vector<s_oggetto> oggetti; // posizione nel vettore = slot (indice per il client)
	bool in_chiusura = false;
	// "Edit the shop": gli oggetti sono tornati nel carrello e il negozio non vende finche' il proprietario non
	// conferma la finestra del Vending (entro modifica_scade, poi si chiude).
	bool in_modifica = false;
	time_t modifica_scade = 0;
	std::vector<s_oggetto> prima; // oggetti e prezzi prima della modifica (Cancel li rimette)
	bool finto = false; // negozio di prova di @provanegozi: solo in memoria, niente database, banca e mail
	// Buying store: oggetti = cosa compra (it.amount = quanti ne vuole ancora), budget = zeny rimasti per comprare
	// (tolti al personaggio all'apertura, tabella pnt_mercato_acquisti).
	bool acquisto = false;
	int64 budget = 0;
};

// Quanto puo' durare una modifica del negozio prima che si chiuda.
static const time_t DURATA_MODIFICA = 10 * 60;
static TIMER_FUNC(modifica_rimandata);
static void aiuto_cella(map_session_data& sd, bool acquisto); // come si sceglie la cella (due clic)

// Negozio impostato nella finestra del Vending, in attesa della cella.
struct s_scelta {
	struct s_riga {
		int16 idx;        // indice nel carrello
		int32 cart_id;    // id dell'oggetto nel database del carrello (per riconoscerlo)
		t_itemid nameid;
		int16 amount;
		uint32 prezzo;
	};
	std::string titolo;
	std::vector<s_riga> righe;
	uint16 skill_lv = 1;
	int32 celle = 0;      // effetti a terra mostrati (da togliere)
	int16 m = -1;         // mappa dove si sceglie la cella (cambiando mappa la scelta finisce)
	time_t inizio = 0;    // la scelta scade dopo DURATA_SCELTA secondi
	bool rimando = false; // cursore gia' in arrivo (timer cursore_rimandato)
	int16 sel_x = -1, sel_y = -1; // cella scelta col primo clic: il secondo clic sulla stessa la usa (06/12/2026)
	// Buying store: cosa compra e limite di zeny (finestra del buying store).
	bool acquisto = false;
	struct s_richiesta {
		t_itemid nameid;
		uint16 amount;
		uint32 prezzo;
	};
	std::vector<s_richiesta> richieste;
	int64 zeny_limite = 0;
};
// Skill del cursore a terra: Vending o Open Buying Store.
static uint16 skill_scelta(const s_scelta& s) {
	return s.acquisto ? ALL_BUYING_STORE : MC_VENDING;
}
static const time_t DURATA_SCELTA = 10 * 60;

static std::unordered_map<uint32, std::shared_ptr<s_negozio>> negozi;   // id -> negozio
static std::unordered_map<int32, uint32> negozio_di_npc;                 // id dell'NPC clone -> id del negozio
static std::unordered_map<uint32, s_scelta> scelte;                      // char_id -> negozio da piazzare
static s_scelta* scelta_valida(map_session_data& sd);
static int32 timer_scadenze = INVALID_TIMER;

bool attivo() {
	return battle_config.projectnt_mercato != 0;
}

// ---------------------------------------------------------------- database

static const char* COLONNE_OGGETTO =
	"`nameid`,`amount`,`refine`,`attribute`,`identify`,`card0`,`card1`,`card2`,`card3`,"
	"`option_id0`,`option_val0`,`option_parm0`,`option_id1`,`option_val1`,`option_parm1`,"
	"`option_id2`,`option_val2`,`option_parm2`,`option_id3`,`option_val3`,`option_parm3`,"
	"`option_id4`,`option_val4`,`option_parm4`,`expire_time`,`bound`,`unique_id`,`enchantgrade`";
static const int32 N_COLONNE_OGGETTO = 28;

static std::string valori_oggetto(const item& it) {
	char buf[512];
	std::string s;
	snprintf(buf, sizeof(buf), "%u,%d,%d,%d,%d,%u,%u,%u,%u", it.nameid, it.amount, it.refine, it.attribute, it.identify,
		it.card[0], it.card[1], it.card[2], it.card[3]);
	s = buf;
	for (int32 i = 0; i < MAX_ITEM_RDM_OPT; i++) {
		snprintf(buf, sizeof(buf), ",%d,%d,%d", it.option[i].id, it.option[i].value, it.option[i].param);
		s += buf;
	}
	snprintf(buf, sizeof(buf), ",%u,%d,%" PRIu64 ",%u", it.expire_time, it.bound, it.unique_id, it.enchantgrade);
	s += buf;
	return s;
}

// Legge un oggetto dalle colonne [primo, primo + N_COLONNE_OGGETTO) della riga corrente.
static item leggi_oggetto(int32 primo) {
	item it = {};
	char* d;
	auto num = [&](int32 c) -> int64 { Sql_GetData(mmysql_handle, primo + c, &d, nullptr); return d ? strtoll(d, nullptr, 10) : 0; };
	it.nameid = static_cast<t_itemid>(num(0));
	it.amount = static_cast<int16>(num(1));
	it.refine = static_cast<char>(num(2));
	it.attribute = static_cast<char>(num(3));
	it.identify = static_cast<char>(num(4));
	for (int32 i = 0; i < MAX_SLOTS; i++)
		it.card[i] = static_cast<t_itemid>(num(5 + i));
	for (int32 i = 0; i < MAX_ITEM_RDM_OPT; i++) {
		it.option[i].id = static_cast<int16>(num(9 + i * 3));
		it.option[i].value = static_cast<int16>(num(10 + i * 3));
		it.option[i].param = static_cast<char>(num(11 + i * 3));
	}
	it.expire_time = static_cast<uint32>(num(24));
	it.bound = static_cast<char>(num(25));
	Sql_GetData(mmysql_handle, primo + 26, &d, nullptr);
	it.unique_id = d ? strtoull(d, nullptr, 10) : 0;
	it.enchantgrade = static_cast<uint8>(num(27));
	return it;
}

// Le tabelle si creano una volta con sql-files/projectnt_mercato.sql (l'utente del server non puo' crearle).
static bool tabelle_ok = false;
static bool vendite_ok = false;
static bool acquisti_ok = false; // tabella pnt_mercato_acquisti (buying store)
static bool preferiti_ok = false; // tabella pnt_mercato_preferiti (preferiti del catalogo della DLL)
static bool registro_ok = false;  // tabella pnt_mercato_registro (registro delle vendite per i GM, @marketlog)
static void avvisi_prezzo(const struct s_negozio& n); // avvisi di prezzo dei preferiti (catalogo, fase 3)
// Avvisi gia' mandati per ogni negozio: id del negozio -> ((account << 32) | (nameid << 8) | raff -> prezzo segnalato)
static std::unordered_map<uint32, std::unordered_map<uint64, uint32>> avvisi_negozio;
static void preferiti_dll(map_session_data& sd);
static void avviso_dll(map_session_data& sd, const std::string& testo);

static void controlla_tabelle() {
	static const char* tabelle[] = { "pnt_mercato", "pnt_mercato_oggetti", "pnt_mercato_ultimo", "pnt_mercato_accrediti" };
	tabelle_ok = true;
	for (const char* t : tabelle) {
		if (Sql_Query(mmysql_handle, "SHOW TABLES LIKE '%s'", t) != SQL_SUCCESS) {
			Sql_ShowDebug(mmysql_handle);
			tabelle_ok = false;
			continue;
		}
		if (Sql_NumRows(mmysql_handle) == 0) {
			ShowError("Mercato: manca la tabella '%s'. Esegui sql-files/projectnt_mercato.sql nel database (HeidiSQL, come root).\n", t);
			tabelle_ok = false;
		}
		Sql_FreeResult(mmysql_handle);
	}

	// Storico delle vendite (@pricecheck): se manca il mercato funziona lo stesso, solo senza i prezzi venduti.
	vendite_ok = false;
	if (Sql_Query(mmysql_handle, "SHOW TABLES LIKE 'pnt_mercato_vendite'") == SQL_SUCCESS) {
		vendite_ok = Sql_NumRows(mmysql_handle) > 0;
		Sql_FreeResult(mmysql_handle);
	}
	if (!vendite_ok)
		ShowWarning("Mercato: manca la tabella 'pnt_mercato_vendite' (sql-files/projectnt_mercato.sql): @pricecheck senza le vendite.\n");
	else if (Sql_Query(mmysql_handle, "SHOW COLUMNS FROM `pnt_mercato_vendite` LIKE 'carte'") == SQL_SUCCESS) {
		// Colonna aggiunta il 05/12/2026 (Price history senza le vendite con carte): si crea da sola se manca.
		bool c = Sql_NumRows(mmysql_handle) > 0;
		Sql_FreeResult(mmysql_handle);
		if (!c && Sql_Query(mmysql_handle, "ALTER TABLE `pnt_mercato_vendite` ADD COLUMN `carte` tinyint(3) unsigned NOT NULL DEFAULT 0 AFTER `refine`") != SQL_SUCCESS)
			Sql_ShowDebug(mmysql_handle);
	}

	// Buying store: senza la tabella il buying store dei cloni non si apre (il vending funziona lo stesso).
	acquisti_ok = false;
	if (Sql_Query(mmysql_handle, "SHOW TABLES LIKE 'pnt_mercato_acquisti'") == SQL_SUCCESS) {
		acquisti_ok = Sql_NumRows(mmysql_handle) > 0;
		Sql_FreeResult(mmysql_handle);
	}
	if (!acquisti_ok)
		ShowWarning("Mercato: manca la tabella 'pnt_mercato_acquisti' (sql-files/projectnt_mercato.sql): niente buying store.\n");

	// Preferiti del catalogo (05/12/2026): senza la tabella il catalogo funziona lo stesso, senza preferiti.
	preferiti_ok = false;
	if (Sql_Query(mmysql_handle, "SHOW TABLES LIKE 'pnt_mercato_preferiti'") == SQL_SUCCESS) {
		preferiti_ok = Sql_NumRows(mmysql_handle) > 0;
		Sql_FreeResult(mmysql_handle);
	}
	// Registro delle vendite per i GM (06/12/2026): senza la tabella il mercato funziona lo stesso, senza registro.
	registro_ok = false;
	if (Sql_Query(mmysql_handle, "SHOW TABLES LIKE 'pnt_mercato_registro'") == SQL_SUCCESS) {
		registro_ok = Sql_NumRows(mmysql_handle) > 0;
		Sql_FreeResult(mmysql_handle);
	}
	if (!registro_ok)
		ShowWarning("Mercato: manca la tabella 'pnt_mercato_registro' (sql-files/projectnt_mercato.sql, come root): niente registro delle vendite (@marketlog).\n");

	if (!preferiti_ok)
		ShowWarning("Mercato: manca la tabella 'pnt_mercato_preferiti' (sql-files/projectnt_mercato.sql, come root): niente preferiti nel catalogo.\n");
	else if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato_vendite` WHERE `data` < %" PRId64, static_cast<int64>(time(nullptr)) - 30 * 86400) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
}

// Carte incastonate in un oggetto (0 per gli oggetti forgiati, creati, uova di pet).
static int32 carte_dentro(const item& it) {
	if (itemdb_isspecial(it.card[0]))
		return 0;
	int32 c = 0;
	for (int32 k = 0; k < MAX_SLOTS; k++)
		if (it.card[k] != 0)
			c++;
	return c;
}

// Una vendita nello storico (prezzo di un pezzo), con raffinamento e numero di carte (la Price history non conta
// i pezzi con carte: il prezzo lo fanno le carte, non l'oggetto).
static void registra_vendita(const item& it, int32 amount, uint32 prezzo) {
	if (!vendite_ok)
		return;
	if (Sql_Query(mmysql_handle, "INSERT INTO `pnt_mercato_vendite` (`nameid`,`refine`,`carte`,`amount`,`prezzo`,`data`) VALUES (%u, %d, %d, %d, %u, %" PRId64 ")",
		it.nameid, static_cast<int32>(it.refine), carte_dentro(it), amount, prezzo, static_cast<int64>(time(nullptr))) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
}

static void salva_quantita(const s_negozio& n, int32 slot) {
	if (Sql_Query(mmysql_handle, "UPDATE `pnt_mercato_oggetti` SET `amount` = %d WHERE `negozio_id` = %u AND `slot` = %d",
		n.oggetti[slot].it.amount, n.id, slot) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
}

// ---------------------------------------------------------------- testi

static std::string zeny_testo(int64 z) {
	std::string s = std::to_string(z);
	for (int32 i = static_cast<int32>(s.size()) - 3; i > 0; i -= 3)
		s.insert(static_cast<size_t>(i), ",");
	return s;
}

static std::string nome_oggetto(const item& it) {
	std::string s;
	if (it.refine > 0)
		s = "+" + std::to_string(static_cast<int32>(it.refine)) + " ";
	s += itemdb_ename(it.nameid);
	return s;
}

static void messaggio(map_session_data& sd, const std::string& testo) {
	clif_messagecolor(&sd, color_table[COLOR_LIGHT_GREEN], testo.c_str(), false, SELF);
}

// ---------------------------------------------------------------- registro delle vendite per i GM (06/12/2026)
//
// Ogni pezzo venduto o comprato nei negozi dei cloni: chi vende, chi compra, oggetto (raffinamento, carte, unique_id),
// prezzo, fee del viaggio e tassa, a distanza o di persona, da quale mappa. Per le truffe e le duplicazioni quando il
// server sara' pubblico. fee e tassa sono quelle di tutta la transazione e stanno solo sulla sua prima riga (le altre
// righe della stessa `transazione` hanno 0). Si legge con @marketlog o da HeidiSQL. Non si cancella mai da solo.
enum : uint8 { REGISTRO_NEGOZIO = 0, REGISTRO_BUYING = 1 };

static uint64 nuova_transazione() {
	static uint32 contatore = 0;
	return (static_cast<uint64>(time(nullptr)) << 20) | (++contatore & 0xfffff);
}

static void registra_scambio(uint8 tipo, const s_negozio& n, const map_session_data& sd, const item& it, int32 amount, uint32 prezzo,
	int64 fee, int64 tassa_totale, bool remoto, uint64 transazione) {
	if (!registro_ok)
		return;
	// tipo 0: il giocatore compra dal negozio; tipo 1: il giocatore vende al buying store
	uint32 v_acc = tipo == REGISTRO_NEGOZIO ? n.account_id : sd.status.account_id;
	uint32 v_char = tipo == REGISTRO_NEGOZIO ? n.char_id : sd.status.char_id;
	std::string v_nome = tipo == REGISTRO_NEGOZIO ? n.nome : std::string(sd.status.name);
	uint32 c_acc = tipo == REGISTRO_NEGOZIO ? sd.status.account_id : n.account_id;
	uint32 c_char = tipo == REGISTRO_NEGOZIO ? sd.status.char_id : n.char_id;
	std::string c_nome = tipo == REGISTRO_NEGOZIO ? std::string(sd.status.name) : n.nome;
	if (n.finto)
		(tipo == REGISTRO_NEGOZIO ? v_nome : c_nome) += " (test shop)";
	char ev[2 * NAME_LENGTH + 40], ec[2 * NAME_LENGTH + 40], em[2 * MAP_NAME_LENGTH + 1], ed[2 * MAP_NAME_LENGTH + 1];
	Sql_EscapeStringLen(mmysql_handle, ev, v_nome.c_str(), std::min<size_t>(v_nome.size(), NAME_LENGTH + 18));
	Sql_EscapeStringLen(mmysql_handle, ec, c_nome.c_str(), std::min<size_t>(c_nome.size(), NAME_LENGTH + 18));
	Sql_EscapeStringLen(mmysql_handle, em, n.mappa.c_str(), std::min<size_t>(n.mappa.size(), MAP_NAME_LENGTH - 1));
	const char* da = map_getmapdata(sd.m) != nullptr ? map_getmapdata(sd.m)->name : "";
	Sql_EscapeStringLen(mmysql_handle, ed, da, strnlen(da, MAP_NAME_LENGTH - 1));
	if (Sql_Query(mmysql_handle,
		"INSERT INTO `pnt_mercato_registro` (`data`,`transazione`,`tipo`,`negozio_id`,`negozio_mappa`,`remoto`,`da_mappa`,"
		"`venditore_account`,`venditore_char`,`venditore_nome`,`compratore_account`,`compratore_char`,`compratore_nome`,"
		"`nameid`,`refine`,`card0`,`card1`,`card2`,`card3`,`unique_id`,`amount`,`prezzo`,`fee`,`tassa`) VALUES "
		"(%" PRId64 ", %" PRIu64 ", %u, %u, '%s', %d, '%s', %u, %u, '%s', %u, %u, '%s', %u, %d, %u, %u, %u, %u, %" PRIu64 ", %d, %u, %" PRId64 ", %" PRId64 ")",
		static_cast<int64>(time(nullptr)), transazione, tipo, n.id, em, remoto ? 1 : 0, ed,
		v_acc, v_char, ev, c_acc, c_char, ec,
		it.nameid, static_cast<int32>(it.refine), it.card[0], it.card[1], it.card[2], it.card[3], it.unique_id,
		amount, prezzo, fee, tassa_totale) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
}

// ---------------------------------------------------------------- mail e banca

// Manda una o piu' mail (al massimo MAIL_MAX_ITEM oggetti per mail).
static bool manda_mail(uint32 char_id, const std::string& titolo, const std::string& testo, const std::vector<item>& oggetti, int32 zeny = 0) {
	// Senza char-server intif_Mail_send butta via la mail (e gli oggetti): chi chiama deve controllare prima.
	if (CheckForCharServer())
		return false;
	size_t i = 0;
	do {
		mail_message msg = {};
		msg.dest_id = char_id;
		safestrncpy(msg.send_name, MITTENTE, NAME_LENGTH);
		safestrncpy(msg.title, titolo.c_str(), MAIL_TITLE_LENGTH);
		safestrncpy(msg.body, testo.c_str(), MAIL_BODY_LENGTH);
		msg.zeny = (i == 0) ? zeny : 0;
		for (int32 k = 0; k < MAIL_MAX_ITEM && i < oggetti.size(); k++, i++)
			msg.item[k] = oggetti[i];
		msg.status = MAIL_NEW;
		msg.type = MAIL_INBOX_NORMAL;
		msg.timestamp = time(nullptr);
		intif_Mail_send(0, &msg);
	} while (i < oggetti.size());
	return true;
}

// Mette zeny nella banca di un giocatore online; quello che non ci sta arriva per mail.
static void versa_in_banca(map_session_data& sd, int64 zeny) {
	int64 spazio = static_cast<int64>(MAX_BANK_ZENY) - sd.bank_vault;
	int64 in_banca = std::max<int64>(0, std::min(zeny, spazio));
	if (in_banca > 0) {
		sd.bank_vault += static_cast<int32>(in_banca);
		pc_setreg2(&sd, BANK_VAULT_VAR, sd.bank_vault);
		log_zeny(sd, LOG_TYPE_BANK, sd.status.char_id, static_cast<int32>(in_banca));
		if (save_settings & CHARSAVE_BANK)
			chrif_save(&sd, CSAVE_NORMAL);
	}
	int64 resto = zeny - in_banca;
	while (resto > 0) {
		int32 parte = static_cast<int32>(std::min<int64>(resto, MAX_ZENY));
		if (!manda_mail(sd.status.char_id, "Bank full", "Your bank is full: the zeny of your shop sales are attached.", {}, parte)) {
			// Non dovrebbe succedere (la vendita richiede il char-server): resta nel log per un GM.
			ShowError("Mercato: %" PRId64 " zeny per l'account %u non consegnati (banca piena, char-server assente).\n", resto, sd.status.account_id);
			break;
		}
		resto -= parte;
	}
}

static void accredita(uint32 account_id, uint32 char_id, int64 zeny) {
	if (zeny <= 0)
		return;
	map_session_data* sd = map_id2sd(account_id);
	// Solo a un personaggio gia' in gioco: durante il login un salvataggio scriverebbe HP 0 e niente carretto.
	if (sd != nullptr && sd->state.active && sd->vars_ok) {
		versa_in_banca(*sd, zeny);
		return;
	}
	if (Sql_Query(mmysql_handle, "INSERT INTO `pnt_mercato_accrediti` (`account_id`, `zeny`) VALUES (%u, %" PRId64 ")", account_id, zeny) == SQL_SUCCESS)
		return;
	Sql_ShowDebug(mmysql_handle);
	// Il database non risponde: gli zeny arrivano per mail al personaggio.
	if (zeny > MAX_ZENY || !manda_mail(char_id, "Shop sale", "The zeny of your shop sale are attached.", {}, static_cast<int32>(zeny)))
		ShowError("Mercato: %" PRId64 " zeny per l'account %u non consegnati (database e char-server assenti).\n", zeny, account_id);
}

static void riscuoti(map_session_data& sd) {
	if (Sql_Query(mmysql_handle, "SELECT `id`, `zeny` FROM `pnt_mercato_accrediti` WHERE `account_id` = %u", sd.status.account_id) != SQL_SUCCESS) {
		Sql_ShowDebug(mmysql_handle);
		return;
	}
	std::vector<uint32> ids;
	int64 totale = 0;
	char* d;
	while (Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
		Sql_GetData(mmysql_handle, 0, &d, nullptr);
		ids.push_back(static_cast<uint32>(strtoul(d, nullptr, 10)));
		Sql_GetData(mmysql_handle, 1, &d, nullptr);
		totale += strtoll(d, nullptr, 10);
	}
	Sql_FreeResult(mmysql_handle);
	if (ids.empty())
		return;
	for (uint32 id : ids)
		if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato_accrediti` WHERE `id` = %u", id) != SQL_SUCCESS)
			Sql_ShowDebug(mmysql_handle);
	versa_in_banca(sd, totale);
	messaggio(sd, "Your shop sold items while you were away: " + zeny_testo(totale) + " zeny went to your bank.");
}

// Gli accrediti si versano quando il personaggio e' entrato in gioco (state.active), non durante il login.
static TIMER_FUNC(accrediti_rimandati) {
	map_session_data* sd = map_id2sd(id);
	if (sd == nullptr)
		return 0;
	if (!sd->state.active || !sd->vars_ok) {
		if (data < 60)
			add_timer(tick + 2000, accrediti_rimandati, id, data + 1);
		return 0;
	}
	riscuoti(*sd);
	return 0;
}

bool mail_oggetti_ok(map_session_data& sd, bool ritiro) {
	if (map_getmapflag(sd.m, MF_TOWN))
		return true;
	messaggio(sd, ritiro ? "You can take the items of a mail only in a town (zeny anywhere)." : "You can attach items to a mail only in a town.");
	return false;
}

void accrediti_login(map_session_data& sd) {
	if (!attivo() || !tabelle_ok)
		return;
	add_timer(gettick() + 2000, accrediti_rimandati, sd.status.account_id, 0);
}

// ---------------------------------------------------------------- cloni

static std::shared_ptr<s_negozio> negozio_da_npc(int32 npc_id) {
	auto it = negozio_di_npc.find(npc_id);
	if (it == negozio_di_npc.end())
		return nullptr;
	auto n = negozi.find(it->second);
	return n == negozi.end() ? nullptr : n->second;
}

static bool spawna(s_negozio& n) {
	npc_data* modello = npc_name2id(NPC_MODELLO);
	if (modello == nullptr) {
		ShowError("Mercato: manca l'NPC modello '%s' (npc/custom/projectnt/mercato.txt).\n", NPC_MODELLO);
		return false;
	}
	char nome[NPC_NAME_LENGTH + 1];
	safestrncpy(nome, n.nome.c_str(), sizeof(nome));
	npc_data* nd = npc_duplicate_npc(*modello, nome, n.m, n.x, n.y, n.vd.look[LOOK_BASE], n.dir, -1, -1);
	if (nd == nullptr) {
		ShowError("Mercato: impossibile creare il clone del negozio %u.\n", n.id);
		return false;
	}
	nd->class_ = static_cast<int16>(n.vd.look[LOOK_BASE]);
	nd->vd = n.vd;
	nd->vd.dead_sit = 0;
	// Prima si registra il clone, poi si rimanda al client: cosi' arriva gia' come giocatore (clif_bl_type).
	n.npc_id = nd->id;
	negozio_di_npc[nd->id] = n.id;
	unit_refresh(nd);
	clif_pnt_insegna(*nd, n.titolo.c_str(), AREA, nullptr, n.acquisto);
	return true;
}

static void togli_clone(s_negozio& n) {
	if (n.npc_id == 0)
		return;
	negozio_di_npc.erase(n.npc_id);
	npc_data* nd = map_id2nd(n.npc_id);
	n.npc_id = 0;
	if (nd != nullptr) {
		// Chi ha ancora aperto il dialogo del clone resterebbe bloccato (npc_id di un NPC che non c'e' piu').
		s_mapiterator* iter = mapit_geteachpc();
		for (map_session_data* sd = (map_session_data*)mapit_first(iter); mapit_exists(iter); sd = (map_session_data*)mapit_next(iter)) {
			if (sd->npc_id == nd->id) {
				clif_scriptclose(*sd, nd->id);
				npc_event_dequeue(sd, true);
			}
		}
		mapit_free(iter);
		if (n.acquisto)
			clif_pnt_togli_insegna_acquisto(*nd);
		else
			clif_closevendingboard(*nd, AREA, nullptr);
		npc_unload(nd, true);
	}
}

void mostra_insegna(map_session_data& sd, npc_data& nd) {
	auto n = negozio_da_npc(nd.id);
	if (n != nullptr)
		clif_pnt_insegna(nd, n->titolo.c_str(), SELF, &sd, n->acquisto);
}

uint32 proprietario(int32 npc_id) {
	auto n = negozio_da_npc(npc_id);
	return n != nullptr ? n->account_id : 0;
}

void insegna_per(map_session_data& sd, npc_data& nd, bool mostra) {
	auto n = negozio_da_npc(nd.id);
	if (n == nullptr)
		return;
	if (mostra) {
		clif_pnt_insegna(nd, n->titolo.c_str(), SELF, &sd, n->acquisto);
		return;
	}
	if (n->acquisto) {
		PACKET_ZC_DISAPPEAR_BUYING_STORE_ENTRY p = {};
		p.packetType = HEADER_ZC_DISAPPEAR_BUYING_STORE_ENTRY;
		p.makerAID = nd.id;
		clif_send(&p, sizeof(p), &sd, SELF);
	} else
		clif_closevendingboard(nd, SELF, &sd);
}

// Ricorda oggetti e prezzi per il pulsante "Import" della finestra del Vending (web-server, projectnt_mercato_web.hpp).
static void salva_ultimo(const s_negozio& n, const std::vector<item>& oggetti, const std::vector<uint32>& prezzi) {
	if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato_ultimo` WHERE `char_id` = %u", n.char_id) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
	if (oggetti.empty())
		return;
	char titolo_sql[MESSAGE_SIZE * 2 + 1];
	Sql_EscapeString(mmysql_handle, titolo_sql, n.titolo.c_str());
	std::string q = std::string("INSERT INTO `pnt_mercato_ultimo` (`char_id`,`slot`,`titolo`,`prezzo`,") + COLONNE_OGGETTO + ") VALUES ";
	for (size_t i = 0; i < oggetti.size(); i++) {
		if (i > 0)
			q += ",";
		q += "(" + std::to_string(n.char_id) + "," + std::to_string(i) + ",'" + titolo_sql + "'," + std::to_string(prezzi[i]) + "," + valori_oggetto(oggetti[i]) + ")";
	}
	if (Sql_QueryStr(mmysql_handle, q.c_str()) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
}

// Chiude un negozio: toglie il clone, rimanda per mail gli oggetti rimasti, li ricorda per la prossima apertura.
// false (e il negozio resta aperto) se gli oggetti non si possono spedire perche' manca il char-server.
static bool chiudi(std::shared_ptr<s_negozio> n, const std::string& motivo) {
	avvisi_negozio.erase(n->id);
	if (n->finto) { // negozio di prova: niente da restituire
		togli_clone(*n);
		negozi.erase(n->id);
		return true;
	}
	if (n->acquisto) { // buying store: gli oggetti comprati sono gia' arrivati per mail, gli zeny avanzati vanno in banca
		togli_clone(*n);
		int64 resto = n->budget;
		n->budget = 0;
		if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato_acquisti` WHERE `negozio_id` = %u", n->id) != SQL_SUCCESS ||
			Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato_oggetti` WHERE `negozio_id` = %u", n->id) != SQL_SUCCESS ||
			Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato` WHERE `id` = %u", n->id) != SQL_SUCCESS)
			Sql_ShowDebug(mmysql_handle);
		accredita(n->account_id, n->char_id, resto);
		map_session_data* sd = map_charid2sd(n->char_id);
		if (sd != nullptr)
			messaggio(*sd, "Your buying store closed (" + motivo + ")." + (resto > 0 ? " The " + zeny_testo(resto) + " zeny left went to your bank." : std::string()));
		negozi.erase(n->id);
		return true;
	}
	bool ha_oggetti = std::any_of(n->oggetti.begin(), n->oggetti.end(), [](const s_oggetto& o) { return o.it.amount > 0; });
	if (ha_oggetti && CheckForCharServer())
		return false; // si riprova dopo (scadenze ogni 30 secondi)
	togli_clone(*n);

	std::vector<item> resto;
	std::vector<uint32> prezzi;
	for (const s_oggetto& o : n->oggetti) {
		if (o.it.amount > 0) {
			resto.push_back(o.it);
			prezzi.push_back(o.prezzo);
		}
	}

	// Se non e' rimasto niente (tutto venduto, o chiuso durante una modifica) l'ultimo negozio salvato resta quello di prima.
	if (!resto.empty()) {
		salva_ultimo(*n, resto, prezzi);
		manda_mail(n->char_id, "Shop closed", "Your shop \"" + n->titolo + "\" closed (" + motivo + "). The unsold items are attached.", resto);
	}

	if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato_oggetti` WHERE `negozio_id` = %u", n->id) != SQL_SUCCESS ||
		Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato` WHERE `id` = %u", n->id) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);

	map_session_data* sd = map_charid2sd(n->char_id);
	if (sd != nullptr)
		messaggio(*sd, "Your shop closed (" + motivo + ")." + (resto.empty() ? std::string() : " The unsold items were sent to your mailbox."));

	negozi.erase(n->id);
	return true;
}

static TIMER_FUNC(scadenze) {
	time_t ora = time(nullptr);
	std::vector<std::shared_ptr<s_negozio>> finiti, modifiche_finite;
	for (auto& [id, n] : negozi) {
		if (n->in_chiusura)
			continue;
		if (n->scade <= ora)
			finiti.push_back(n);
		else if (n->in_modifica && n->modifica_scade <= ora)
			modifiche_finite.push_back(n);
	}
	for (auto& n : finiti)
		chiudi(n, "time is up");
	for (auto& n : modifiche_finite)
		chiudi(n, "the edit was not confirmed in time");
	return 0;
}

// Chiusura chiesta dal clone stesso (script): si fa subito dopo, non mentre il suo script e' ancora in corso.
static TIMER_FUNC(chiusura_rimandata) {
	auto it = negozi.find(static_cast<uint32>(id));
	if (it != negozi.end() && !chiudi(it->second, "closed by you")) {
		it->second->in_chiusura = false;
		map_session_data* sd = map_charid2sd(it->second->char_id);
		if (sd != nullptr)
			messaggio(*sd, "The market is not available right now: your shop stays open, try again later.");
	}
	return 0;
}

// ---------------------------------------------------------------- avvio

static std::string aspetto_testo(const view_data& vd) {
	std::string s;
	for (int32 i = 0; i < LOOK_MAX; i++)
		s += std::to_string(vd.look[i]) + " ";
	s += std::to_string(static_cast<int32>(vd.sex));
	return s;
}

static view_data aspetto_da_testo(const char* t) {
	view_data vd = {};
	const char* p = t;
	char* fine;
	for (int32 i = 0; i < LOOK_MAX; i++) {
		vd.look[i] = static_cast<int32>(strtol(p, &fine, 10));
		p = fine;
	}
	vd.sex = static_cast<char>(strtol(p, &fine, 10));
	return vd;
}

void init() {
	if (timer_scadenze == INVALID_TIMER) {
		add_timer_func_list(scadenze, "projectnt_mercato_scadenze");
		add_timer_func_list(chiusura_rimandata, "projectnt_mercato_chiusura");
		add_timer_func_list(modifica_rimandata, "projectnt_mercato_modifica");
		add_timer_func_list(accrediti_rimandati, "projectnt_mercato_accrediti");
		timer_scadenze = add_timer_interval(gettick() + 30000, scadenze, 0, 0, 30000);
	}
	controlla_tabelle();
	if (!tabelle_ok)
		return;

	if (Sql_Query(mmysql_handle, "SELECT `id`,`account_id`,`char_id`,`nome`,`titolo`,`map`,`x`,`y`,`dir`,`aspetto`,`scade` FROM `pnt_mercato`") != SQL_SUCCESS) {
		Sql_ShowDebug(mmysql_handle);
		return;
	}
	std::vector<std::shared_ptr<s_negozio>> letti;
	char* d;
	while (Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
		auto n = std::make_shared<s_negozio>();
		Sql_GetData(mmysql_handle, 0, &d, nullptr); n->id = static_cast<uint32>(strtoul(d, nullptr, 10));
		Sql_GetData(mmysql_handle, 1, &d, nullptr); n->account_id = static_cast<uint32>(strtoul(d, nullptr, 10));
		Sql_GetData(mmysql_handle, 2, &d, nullptr); n->char_id = static_cast<uint32>(strtoul(d, nullptr, 10));
		Sql_GetData(mmysql_handle, 3, &d, nullptr); n->nome = d;
		Sql_GetData(mmysql_handle, 4, &d, nullptr); n->titolo = d;
		Sql_GetData(mmysql_handle, 5, &d, nullptr); n->mappa = d;
		Sql_GetData(mmysql_handle, 6, &d, nullptr); n->x = static_cast<int16>(atoi(d));
		Sql_GetData(mmysql_handle, 7, &d, nullptr); n->y = static_cast<int16>(atoi(d));
		Sql_GetData(mmysql_handle, 8, &d, nullptr); n->dir = static_cast<uint8>(atoi(d));
		Sql_GetData(mmysql_handle, 9, &d, nullptr); n->vd = aspetto_da_testo(d);
		Sql_GetData(mmysql_handle, 10, &d, nullptr); n->scade = static_cast<time_t>(strtoll(d, nullptr, 10));
		letti.push_back(n);
	}
	Sql_FreeResult(mmysql_handle);

	int32 n_oggetti = 0;
	for (auto& n : letti) {
		std::string q = std::string("SELECT `slot`,`prezzo`,") + COLONNE_OGGETTO + " FROM `pnt_mercato_oggetti` WHERE `negozio_id` = " + std::to_string(n->id) + " ORDER BY `slot`";
		if (Sql_QueryStr(mmysql_handle, q.c_str()) != SQL_SUCCESS) {
			Sql_ShowDebug(mmysql_handle);
			continue;
		}
		while (Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
			Sql_GetData(mmysql_handle, 0, &d, nullptr);
			size_t slot = static_cast<size_t>(atoi(d));
			Sql_GetData(mmysql_handle, 1, &d, nullptr);
			uint32 prezzo = static_cast<uint32>(strtoul(d, nullptr, 10));
			if (n->oggetti.size() <= slot)
				n->oggetti.resize(slot + 1, s_oggetto{ {}, 0 });
			n->oggetti[slot] = { leggi_oggetto(2), prezzo };
			n_oggetti++;
		}
		Sql_FreeResult(mmysql_handle);
		negozi[n->id] = n;
	}

	// Buying store: zeny rimasti per comprare.
	if (acquisti_ok && Sql_Query(mmysql_handle, "SELECT `negozio_id`, `budget` FROM `pnt_mercato_acquisti`") == SQL_SUCCESS) {
		while (Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
			Sql_GetData(mmysql_handle, 0, &d, nullptr);
			auto n = negozi.find(static_cast<uint32>(strtoul(d, nullptr, 10)));
			if (n == negozi.end())
				continue;
			Sql_GetData(mmysql_handle, 1, &d, nullptr);
			n->second->acquisto = true;
			n->second->budget = strtoll(d, nullptr, 10);
		}
		Sql_FreeResult(mmysql_handle);
	} else if (acquisti_ok)
		Sql_ShowDebug(mmysql_handle);

	// Cloni sulla mappa (i negozi su mappe che non esistono piu' si chiudono e rimandano gli oggetti).
	// Un negozio vuoto era in modifica quando il server si e' fermato (gli oggetti erano gia' nel carrello): si chiude.
	std::vector<std::shared_ptr<s_negozio>> senza_mappa, vuoti, acquisti_finiti;
	for (auto& n : letti) {
		n->m = static_cast<int16>(map_mapname2mapid(n->mappa.c_str()));
		bool vuoto = std::none_of(n->oggetti.begin(), n->oggetti.end(), [](const s_oggetto& o) { return o.it.amount > 0; });
		if (vuoto && !n->acquisto)
			vuoti.push_back(n);
		else if (vuoto) // buying store che aveva finito: si chiude (zeny avanzati in banca)
			acquisti_finiti.push_back(n);
		else if (n->m < 0)
			senza_mappa.push_back(n);
		else
			spawna(*n);
	}
	for (auto& n : senza_mappa)
		chiudi(n, "the map is closed");
	for (auto& n : vuoti)
		chiudi(n, "the edit was interrupted");
	for (auto& n : acquisti_finiti)
		chiudi(n, "everything was bought");

	ShowStatus("Mercato: caricati '" CL_WHITE "%d" CL_RESET "' negozi con '" CL_WHITE "%d" CL_RESET "' oggetti.\n", static_cast<int32>(letti.size()), n_oggetti);
}

void dopo_reload() {
	negozio_di_npc.clear();
	projectnt::viaggi::azzera(); // i warp possono essere cambiati
	for (auto& [id, n] : negozi) {
		n->npc_id = 0; // gli NPC sono gia' stati tolti dal reload
		if (n->m >= 0)
			spawna(*n);
	}
}

// ---------------------------------------------------------------- apertura

static int32 negozi_permessi(map_session_data& sd) {
	int32 extra = static_cast<int32>(pc_readaccountreg(&sd, add_str("#PNT_NEGOZI")));
	return std::max(battle_config.projectnt_mercato_negozi, extra);
}

static int32 negozi_aperti(uint32 account_id, bool acquisto) {
	int32 c = 0;
	for (auto& [id, n] : negozi)
		if (n->account_id == account_id && n->acquisto == acquisto)
			c++;
	return c;
}

// Il mercato funziona solo con le tabelle e con il char-server (salvataggi e mail).
static bool disponibile(map_session_data& sd) {
	if (!tabelle_ok || CheckForCharServer()) {
		messaggio(sd, "The market is not available right now, try again later.");
		return false;
	}
	return true;
}

bool puo_aprire(map_session_data& sd, bool acquisto) {
	if (!disponibile(sd))
		return false;
	if (acquisto && !acquisti_ok) {
		messaggio(sd, "Buying stores are not available right now, try again later.");
		return false;
	}
	int32 permessi = negozi_permessi(sd);
	if (negozi_aperti(sd.status.account_id, acquisto) >= permessi) {
		const char* tipo = acquisto ? " buying store" : " shop";
		messaggio(sd, permessi == 1 ? std::string("You already have an open") + tipo + " on this account." :
			"You already have " + std::to_string(permessi) + " open" + tipo + "s on this account.");
		return false;
	}
	return true;
}

// Perche' una cella della mappa m non va bene per un negozio, a parte la distanza dal giocatore (nullptr = va bene).
// Zone senza negozi: celle cell_novending (setcell negli script) e mappe con il mapflag novending.
// I buying store seguono le stesse zone dei negozi, piu' nobuyingstore (mapflag e celle).
// NPC troppo vicino alla cella (x, y): i cloni dei negozi contano solo entro projectnt_mercato_distanza_negozi,
// gli altri NPC entro min_npc_vendchat_distance (come npc_isnear_sub: niente NPC nascosti o dinamici).
static int32 vicino_sub(block_list* bl, va_list ap) {
	npc_data* nd = reinterpret_cast<npc_data*>(bl);
	int32 x = va_arg(ap, int32), y = va_arg(ap, int32);
	if ((nd->sc.option & OPTION_HIDE) || nd->dynamicnpc.owner_char_id != 0)
		return 0;
	int32 d = negozio_da_npc(bl->id) != nullptr ? battle_config.projectnt_mercato_distanza_negozi : battle_config.min_npc_vendchat_distance;
	return std::abs(bl->x - x) <= d && std::abs(bl->y - y) <= d ? 1 : 0;
}

static const char* cella_vietata(int16 m, int16 x, int16 y, bool acquisto = false) {
	if (x < 0 || y < 0 || x >= map_getmapdata(m)->xs || y >= map_getmapdata(m)->ys || !map_getcell(m, x, y, CELL_CHKPASS))
		return "You can't open a shop on that cell.";
	if (map_getmapflag(m, MF_NOVENDING) || map_getcell(m, x, y, CELL_CHKNOVENDING))
		return "Shops are not allowed here.";
	if (acquisto && (map_getmapflag(m, MF_NOBUYINGSTORE) || map_getcell(m, x, y, CELL_CHKNOBUYINGSTORE)))
		return "Buying stores are not allowed here.";
	if (map_getcell(m, x, y, CELL_CHKNPC))
		return "You can't open a shop on that cell.";
	// NPC veri: min_npc_vendchat_distance celle (3); negozi dei giocatori (cloni): projectnt_mercato_distanza_negozi
	// (1 = almeno una cella libera in tutte le direzioni, deciso da Simone il 06/12/2026; prima anche 3).
	int32 d = std::max(battle_config.min_npc_vendchat_distance, battle_config.projectnt_mercato_distanza_negozi);
	if (d > 0 && map_foreachinallarea(vicino_sub, m, x - d, y - d, x + d, y + d, BL_NPC, static_cast<int32>(x), static_cast<int32>(y)) > 0)
		return "Too close to another shop or to an NPC.";
	return nullptr;
}

// Perche' una cella non va bene per il negozio del giocatore (nullptr = va bene).
static const char* cella_no(map_session_data& sd, int16 x, int16 y, bool acquisto) {
	if (distance_xy(sd.x, sd.y, x, y) > battle_config.projectnt_mercato_raggio + 1)
		return "That cell is too far away.";
	return cella_vietata(sd.m, x, y, acquisto);
}

static void togli_celle(map_session_data& sd, s_scelta& s) {
	projectnt::dll::togli_celle(sd); // celle verdi/rosse disegnate dalla DLL
	for (int32 i = 0; i < s.celle; i++)
		clif_pnt_togli_cella(sd, ID_CELLE + i);
	s.celle = 0;
}

static void mostra_celle(map_session_data& sd, s_scelta& s) {
	togli_celle(sd, s);
	int32 r = battle_config.projectnt_mercato_raggio;
	// Con la DLL: il client colora le celle intorno (verde = si puo', rosso = no), senza effetti a terra.
	if (projectnt::dll::versione(sd) != 0) {
		const int32 lato = 2 * r + 1;
		std::vector<uint8> stati(static_cast<size_t>(lato * lato), projectnt::dll::CELLA_NIENTE);
		for (int32 dy = -r; dy <= r; dy++) {
			for (int32 dx = -r; dx <= r; dx++) {
				int16 x = static_cast<int16>(sd.x + dx), y = static_cast<int16>(sd.y + dy);
				if (x < 0 || y < 0 || x >= map_getmapdata(sd.m)->xs || y >= map_getmapdata(sd.m)->ys || !map_getcell(sd.m, x, y, CELL_CHKPASS))
					continue;
				stati[(dy + r) * lato + (dx + r)] = cella_no(sd, x, y, s.acquisto) != nullptr ? projectnt::dll::CELLA_NO
					: (x == s.sel_x && y == s.sel_y) ? projectnt::dll::CELLA_SCELTA : projectnt::dll::CELLA_SI;
			}
		}
		projectnt::dll::manda_celle(sd, static_cast<int16>(sd.x - r), static_cast<int16>(sd.y - r), static_cast<uint8>(lato), stati.data());
		return;
	}
	int32 si = battle_config.projectnt_mercato_cella_si, no = battle_config.projectnt_mercato_cella_no;
	if (si == 0 && no == 0)
		return;
	for (int32 dy = -r; dy <= r; dy++) {
		for (int32 dx = -r; dx <= r; dx++) {
			int16 x = static_cast<int16>(sd.x + dx), y = static_cast<int16>(sd.y + dy);
			if (x < 0 || y < 0 || x >= map_getmapdata(sd.m)->xs || y >= map_getmapdata(sd.m)->ys || !map_getcell(sd.m, x, y, CELL_CHKPASS))
				continue;
			int32 unit = cella_no(sd, x, y, s.acquisto) == nullptr ? si : no;
			if (unit != 0)
				clif_pnt_cella(sd, ID_CELLE + s.celle++, x, y, unit);
		}
	}
}

// Negozio del personaggio in modifica (nullptr se nessuno).
static std::shared_ptr<s_negozio> negozio_in_modifica(uint32 char_id) {
	for (auto& [id, n] : negozi)
		if (n->char_id == char_id && n->in_modifica && !n->in_chiusura)
			return n;
	return nullptr;
}

// Chiude la finestra del Vending. Con l'esito "successo" il client aprirebbe anche "My Shop" (la finestra di chi vende
// restando nel gioco), che qui non serve: l'esito 3 (eseguibile 2022, 0x7a6ad3) chiude le finestre del Vending senza
// aprirla e scrive in chat il messaggio 3229, che nel nostro client e' "Your shop is open." (crea_patch_client.py).
static void chiudi_finestre(map_session_data& sd) {
	clif_openvending_ack(sd, OPENSTORE2_NOVENDING);
}

// Gli oggetti scelti passano dal carrello al negozio (database e memoria). false se il database non risponde.
static bool metti_oggetti(map_session_data& sd, s_negozio& n, const std::vector<s_scelta::s_riga>& righe) {
	std::vector<s_oggetto> nuovi;
	std::string q = std::string("INSERT INTO `pnt_mercato_oggetti` (`negozio_id`,`slot`,`prezzo`,") + COLONNE_OGGETTO + ") VALUES ";
	for (size_t i = 0; i < righe.size(); i++) {
		const auto& r = righe[i];
		item it_negozio = sd.cart.u.items_cart[r.idx];
		it_negozio.amount = r.amount;
		it_negozio.id = 0;
		it_negozio.equip = 0;
		it_negozio.equipSwitch = 0;
		it_negozio.favorite = 0;
		nuovi.push_back({ it_negozio, r.prezzo });
		if (i > 0)
			q += ",";
		q += "(" + std::to_string(n.id) + "," + std::to_string(i) + "," + std::to_string(r.prezzo) + "," + valori_oggetto(it_negozio) + ")";
	}
	if (Sql_QueryStr(mmysql_handle, q.c_str()) != SQL_SUCCESS) {
		Sql_ShowDebug(mmysql_handle);
		return false;
	}
	n.oggetti = nuovi;
	for (const auto& r : righe)
		pc_cart_delitem(&sd, r.idx, r.amount, 0, LOG_TYPE_VENDING);
	chrif_save(&sd, CSAVE_INVENTORY | CSAVE_CART);
	return true;
}

// Finestra del Vending confermata durante una modifica: il negozio riparte con i nuovi oggetti, stessa cella e scadenza.
static void conferma_modifica(map_session_data& sd, s_negozio& n, const s_scelta& s) {
	if (!metti_oggetti(sd, n, s.righe)) {
		clif_openvending_ack(sd, OPENSTORE2_FAILED);
		messaggio(sd, "The shop could not be saved (database error): try again.");
		return;
	}
	char titolo_sql[MESSAGE_SIZE * 2 + 1];
	Sql_EscapeString(mmysql_handle, titolo_sql, s.titolo.c_str());
	if (Sql_Query(mmysql_handle, "UPDATE `pnt_mercato` SET `titolo` = '%s' WHERE `id` = %u", titolo_sql, n.id) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
	n.titolo = s.titolo;
	n.in_modifica = false;
	n.modifica_scade = 0;
	n.prima.clear();

	npc_data* nd = map_id2nd(n.npc_id);
	if (nd != nullptr)
		clif_pnt_insegna(*nd, n.titolo.c_str(), AREA, nullptr);
	chiudi_finestre(sd);
	avvisi_prezzo(n);
	messaggio(sd, "Your changes are saved: same place, same closing time.");
}

int8 apri_vendita(map_session_data& sd, const char* titolo, const uint8* data, int32 count) {
	auto fallisci = [&](int8 codice) -> int8 {
		clif_skill_fail(sd, MC_VENDING);
		sd.state.prevend = 0;
		sd.state.workinprogress = WIP_DISABLE_NONE;
		clif_openvending_ack(sd, OPENSTORE2_FAILED);
		return codice;
	};

	// OK premuto di nuovo mentre si sceglie la cella (prevend e' gia' 0): il client puo' aver perso il cursore a terra
	// (es. clic sull'interfaccia, che lo annulla senza dirlo al server): si riparte con la nuova conferma.
	s_scelta* in_corso = scelta_valida(sd);
	bool sceglie = in_corso != nullptr && !in_corso->acquisto;
	if (pc_isdead(&sd) || (!sd.state.prevend && !sceglie) || pc_istrading(&sd))
		return 1;
	int32 lv = pc_checkskill(&sd, MC_VENDING);
	if (lv <= 0 || !pc_iscarton(&sd))
		return fallisci(2);
	if (count < 1 || count > MAX_VENDING || count > 2 + lv)
		return fallisci(3);
	// Durante una modifica il negozio c'e' gia' (e conta nel limite dell'account).
	auto in_modifica = negozio_in_modifica(sd.status.char_id);
	if (in_modifica == nullptr && !puo_aprire(sd))
		return fallisci(1);
	if (in_modifica != nullptr && !disponibile(sd))
		return fallisci(1);

	s_scelta s;
	s.titolo = titolo;
	s.skill_lv = static_cast<uint16>(lv);
	for (int32 j = 0; j < count; j++) {
		int16 index = static_cast<int16>(*(uint16*)(data + 8 * j + 0)) - 2;
		int16 amount = static_cast<int16>(*(uint16*)(data + 8 * j + 2));
		uint32 value = *(uint32*)(data + 8 * j + 4);

		bool doppio = std::any_of(s.righe.begin(), s.righe.end(), [&](const s_scelta::s_riga& r) { return r.idx == index; });
		if (doppio || index < 0 || index >= MAX_CART || amount <= 0
			|| pc_cartitem_amount(&sd, index, amount) < 0
			|| !sd.cart.u.items_cart[index].identify
			|| sd.cart.u.items_cart[index].attribute == 1
			|| sd.cart.u.items_cart[index].expire_time
			|| (sd.cart.u.items_cart[index].bound && !pc_can_give_bounded_items(&sd))
			|| !itemdb_cantrade(&sd.cart.u.items_cart[index], pc_get_group_level(&sd), pc_get_group_level(&sd))) {
			clif_displaymessage(sd.fd, msg_txt(&sd, 266)); // Some of your items cannot be vended and were removed from the shop.
			return fallisci(5);
		}
		const item& it = sd.cart.u.items_cart[index];
		s.righe.push_back({ index, it.id, it.nameid, amount, std::min(value, static_cast<uint32>(battle_config.vending_max_value)) });
	}

	sd.state.prevend = 0;
	sd.state.workinprogress = WIP_DISABLE_NONE;

	if (in_modifica != nullptr) {
		conferma_modifica(sd, *in_modifica, s);
		return 0;
	}

	auto vecchia = scelte.find(sd.status.char_id);
	if (vecchia != scelte.end())
		togli_celle(sd, vecchia->second);
	s.m = sd.m;
	s.inizio = time(nullptr);
	scelte[sd.status.char_id] = s;
	mostra_celle(sd, scelte[sd.status.char_id]);
	clif_pnt_scegli_cella(sd, MC_VENDING, static_cast<uint16>(lv), static_cast<int16>(battle_config.projectnt_mercato_raggio));
	aiuto_cella(sd, false);
	return 0;
}

// Negozio in attesa della cella, se la scelta vale ancora (stessa mappa, non scaduta); altrimenti la toglie.
static s_scelta* scelta_valida(map_session_data& sd) {
	auto it = scelte.find(sd.status.char_id);
	if (it == scelte.end())
		return nullptr;
	if (it->second.m != sd.m || time(nullptr) - it->second.inizio > DURATA_SCELTA) {
		if (it->second.m == sd.m)
			togli_celle(sd, it->second);
		scelte.erase(it);
		return nullptr;
	}
	return &it->second;
}

// Cella rifiutata: il cursore a terra si rimanda dopo un attimo. Mandato subito, il client a volte lo ignora (sta
// ancora chiudendo quello del clic) e il giocatore restava senza cursore, costretto a rifare il Vending.
// Come si sceglie la cella (06/12/2026, Simone: due clic, cosi' si cammina anche sulle celle verdi). In chat e sopra
// la testa (solo a lui), cosi' lo vedono sicuro.
static void aiuto_cella(map_session_data& sd, bool acquisto) {
	const char* cosa = acquisto ? "buying store" : "shop";
	// due righe: clif_messagecolor taglia i messaggi oltre ~240 caratteri (avviso nella console)
	messaggio(sd, std::string("Choose where to open your ") + cosa + ": click a green cell to walk there and select it (it turns yellow), "
		"then click the yellow cell again to open the " + cosa + ".");
	messaggio(sd, std::string("Red cells are not allowed; you can walk anywhere.") +
		(acquisto ? "" : " To give up, press Cancel in the Vending window."));
	clif_disp_overhead_(&sd, (std::string("Click a green cell twice to open your ") + cosa).c_str(), SELF);
}

static TIMER_FUNC(cursore_rimandato) {
	map_session_data* sd = map_charid2sd(static_cast<uint32>(id));
	if (sd == nullptr)
		return 0;
	s_scelta* s = scelta_valida(*sd);
	if (s == nullptr)
		return 0;
	s->rimando = false;
	mostra_celle(*sd, *s);
	clif_pnt_scegli_cella(*sd, skill_scelta(*s), s->skill_lv, static_cast<int16>(battle_config.projectnt_mercato_raggio));
	return 0;
}

static void rimanda_cursore(map_session_data& sd, s_scelta& s) {
	if (s.rimando)
		return;
	s.rimando = true;
	add_timer(gettick() + 300, cursore_rimandato, static_cast<int32>(sd.status.char_id), 0);
}

void passo(map_session_data& sd) {
	if (!attivo())
		return;
	if (s_scelta* s = scelta_valida(sd); s != nullptr)
		rimanda_cursore(sd, *s);
}

static bool piazza_acquisto(map_session_data& sd, const s_scelta& scelta, int16 x, int16 y);

bool scegli_cella(map_session_data& sd, uint16 skill_id, int16 x, int16 y) {
	if ((skill_id != MC_VENDING && skill_id != ALL_BUYING_STORE) || !attivo())
		return false;
	if (scelta_valida(sd) == nullptr)
		return true; // nessun negozio da piazzare: si ignora
	auto it = scelte.find(sd.status.char_id);
	s_scelta& s = it->second;
	if (skill_scelta(s) != skill_id)
		return true; // cursore di un'altra scelta (vecchio): si ignora

	const char* perche = cella_no(sd, x, y, s.acquisto);
	if (perche == nullptr && map_getmapflag(sd.m, s.acquisto ? MF_NOBUYINGSTORE : MF_NOVENDING))
		perche = msg_txt(&sd, 276); // You can't open a shop on this map
	if (perche == nullptr && (pc_isdead(&sd) || pc_istrading(&sd) || (!s.acquisto && !pc_iscarton(&sd))))
		perche = "You can't open a shop now.";
	if (perche == nullptr && s.acquisto && sd.status.zeny < s.zeny_limite)
		perche = "You don't have the zeny of your buying limit any more.";
	if (perche != nullptr) {
		messaggio(sd, perche);
		// Si cammina fin li' (si cerca il posto girando con il cursore attivo) e il cursore torna.
		if (map_getcell(sd.m, x, y, CELL_CHKPASS) && !pc_isdead(&sd))
			unit_walktoxy(&sd, x, y, 4);
		rimanda_cursore(sd, s);
		return true;
	}

	// Primo clic su una cella buona: ci si cammina e la cella diventa la scelta (gialla). Il negozio si apre solo con un
	// secondo clic sulla stessa cella: cosi' si puo' camminare anche sulle celle verdi (06/12/2026, Simone).
	if (x != s.sel_x || y != s.sel_y) {
		s.sel_x = x;
		s.sel_y = y;
		if (sd.x != x || sd.y != y)
			unit_walktoxy(&sd, x, y, 4);
		const char* cosa = s.acquisto ? "buying store" : "shop";
		messaggio(sd, std::string("Cell selected (yellow): click it again to open your ") + cosa + " here, or click another cell.");
		clif_disp_overhead_(&sd, (std::string("Click the yellow cell again to open your ") + cosa).c_str(), SELF);
		mostra_celle(sd, s);
		rimanda_cursore(sd, s);
		return true;
	}

	togli_celle(sd, s);
	s_scelta scelta = s;
	scelte.erase(it);

	if (scelta.acquisto)
		return piazza_acquisto(sd, scelta, x, y);
	if (!puo_aprire(sd))
		return true;
	// Il carrello potrebbe essere cambiato mentre sceglieva la cella.
	for (const auto& r : scelta.righe) {
		const item& c = sd.cart.u.items_cart[r.idx];
		if (c.nameid != r.nameid || c.id != r.cart_id || pc_cartitem_amount(&sd, r.idx, r.amount) < 0) {
			messaggio(sd, "Your cart changed: open the shop again.");
			return true;
		}
	}

	auto n = std::make_shared<s_negozio>();
	n->account_id = sd.status.account_id;
	n->char_id = sd.status.char_id;
	n->nome = sd.status.name;
	n->titolo = scelta.titolo;
	n->m = sd.m;
	n->mappa = map_getmapdata(sd.m)->name;
	n->x = x;
	n->y = y;
	n->dir = static_cast<uint8>(sd.ud.dir);
	n->vd = sd.vd;
	n->scade = time(nullptr) + static_cast<time_t>(battle_config.projectnt_mercato_durata) * 60;

	char titolo_sql[MESSAGE_SIZE * 2 + 1], nome_sql[NAME_LENGTH * 2 + 1];
	Sql_EscapeString(mmysql_handle, titolo_sql, n->titolo.c_str());
	Sql_EscapeString(mmysql_handle, nome_sql, n->nome.c_str());
	if (Sql_Query(mmysql_handle, "INSERT INTO `pnt_mercato` (`account_id`,`char_id`,`nome`,`titolo`,`map`,`x`,`y`,`dir`,`aspetto`,`scade`) "
		"VALUES (%u, %u, '%s', '%s', '%s', %d, %d, %d, '%s', %" PRId64 ")",
		n->account_id, n->char_id, nome_sql, titolo_sql, n->mappa.c_str(), n->x, n->y, n->dir, aspetto_testo(n->vd).c_str(), static_cast<int64>(n->scade)) != SQL_SUCCESS) {
		Sql_ShowDebug(mmysql_handle);
		messaggio(sd, "The shop could not be opened (database error).");
		return true;
	}
	n->id = static_cast<uint32>(Sql_LastInsertId(mmysql_handle));

	// Gli oggetti passano dal carrello al negozio.
	if (!metti_oggetti(sd, *n, scelta.righe)) {
		if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato` WHERE `id` = %u", n->id) != SQL_SUCCESS)
			Sql_ShowDebug(mmysql_handle);
		messaggio(sd, "The shop could not be opened (database error).");
		return true;
	}

	negozi[n->id] = n;
	spawna(*n);
	avvisi_prezzo(*n);
	chiudi_finestre(sd);

	int32 ore = battle_config.projectnt_mercato_durata / 60, minuti = battle_config.projectnt_mercato_durata % 60;
	std::string durata = ore > 0 ? std::to_string(ore) + (ore == 1 ? " hour" : " hours") : "";
	if (minuti > 0)
		durata += (durata.empty() ? "" : " ") + std::to_string(minuti) + " min";
	messaggio(sd, "It will stay open for " + durata + ". Sales go to your bank.");
	return true;
}

// ---------------------------------------------------------------- vendita

bool e_clone(int32 id) {
	return negozio_di_npc.find(id) != negozio_di_npc.end();
}

bool lista(map_session_data& sd, int32 id) {
	auto n = negozio_da_npc(id);
	if (n == nullptr)
		return false;
	npc_data* nd = map_id2nd(id);
	// Il clone si presenta come un giocatore, quindi cliccarlo non apre il suo script: lo apre l'insegna.
	if (n->char_id == sd.status.char_id && nd != nullptr && !searchstore_queryremote(sd, id)) {
		if (sd.m == nd->m && check_distance_bl(&sd, nd, AREA_SIZE))
			npc_click(&sd, nd);
		return true;
	}
	mostra_lista(sd, id);
	return true;
}

// Acquisto o vendita a distanza: aperto dal catalogo, da un'altra mappa. Sulla stessa mappa vale come di persona
// (niente costo, oggetti nell'inventario), anche se il negozio e' lontano.
static bool a_distanza(map_session_data& sd, int32 id_remoto, const npc_data* nd) {
	return searchstore_queryremote(sd, id_remoto) && nd != nullptr && sd.m != nd->m;
}

static std::string nome_mappa(int16 m) {
	map_data* md = map_getmapdata(m);
	return md != nullptr ? md->name : "?";
}

// Costo a distanza e percorso, per la conferma d'acquisto della DLL (tooltip del "?"), a ogni lista aperta:
// <npc_id>.L <costo>.L <a distanza>.B <n>.B (<da>.16B <a>.16B <costo>.L <mappe>.W <tipo>.B) * n
// tipo: 0 a piedi, 1 Kafra, 2 NPC (nave, guida...), 3 nessun percorso (costo fisso).
static void fee_dll(map_session_data& sd, int32 npc_id, bool remoto, int16 m) {
	if (projectnt::dll::versione(sd) < 3)
		return;
	std::vector<projectnt::viaggi::s_tratto> tratti;
	int32 costo = 0;
	if (remoto) {
		costo = projectnt::viaggi::costo(sd.m, m);
		tratti = projectnt::viaggi::percorso(sd.m, m);
	}
	if (tratti.size() > 20)
		tratti.resize(20);
	std::vector<uint8> buf(10 + tratti.size() * 39);
	memcpy(&buf[0], &npc_id, 4);
	memcpy(&buf[4], &costo, 4);
	buf[8] = remoto ? 1 : 0;
	buf[9] = static_cast<uint8>(tratti.size());
	for (size_t i = 0; i < tratti.size(); i++) {
		uint8* r = &buf[10 + i * 39];
		const auto& t = tratti[i];
		safestrncpy(reinterpret_cast<char*>(r), nome_mappa(t.da).c_str(), 16);
		safestrncpy(reinterpret_cast<char*>(r + 16), nome_mappa(t.a).c_str(), 16);
		memcpy(r + 32, &t.costo, 4);
		memcpy(r + 36, &t.mappe, 2);
		r[38] = t.etichetta.empty() ? 0 : t.etichetta == "Kafra" ? 1 : t.etichetta == "?" ? 3 : 2;
	}
	projectnt::dll::manda(sd, projectnt::dll::ZC_CAT_FEE, buf.data(), buf.size());
}

void mostra_lista(map_session_data& sd, int32 id) {
	auto n = negozio_da_npc(id);
	if (n == nullptr)
		return;
	npc_data* nd = map_id2nd(id);
	if (!searchstore_queryremote(sd, id) && (nd == nullptr || sd.m != nd->m || !check_distance_bl(&sd, nd, AREA_SIZE)))
		return;
	if (!pc_can_give_items(&sd)) {
		clif_displaymessage(sd.fd, msg_txt(&sd, 246)); // Your GM level doesn't authorize you to perform this action.
		return;
	}
	if (n->in_modifica) {
		messaggio(sd, "This shop is being edited, try again in a moment.");
		return;
	}
	fee_dll(sd, id, a_distanza(sd, id, nd), n->m);
	if (n->acquisto) {
		std::vector<t_itemid> ids;
		std::vector<uint16> quanti;
		std::vector<uint32> prezzi;
		for (const s_oggetto& o : n->oggetti) {
			if (o.it.amount <= 0)
				continue;
			ids.push_back(o.it.nameid);
			quanti.push_back(static_cast<uint16>(o.it.amount));
			prezzi.push_back(o.prezzo);
		}
		clif_pnt_lista_acquisto(sd, id, static_cast<int32>(n->id), static_cast<uint32>(std::min<int64>(n->budget, MAX_ZENY)),
			ids.data(), quanti.data(), prezzi.data(), static_cast<int32>(ids.size()));
		return;
	}

	std::vector<item> oggetti;
	std::vector<uint32> prezzi;
	std::vector<int16> slot;
	for (size_t i = 0; i < n->oggetti.size(); i++) {
		if (n->oggetti[i].it.amount <= 0)
			continue;
		oggetti.push_back(n->oggetti[i].it);
		prezzi.push_back(n->oggetti[i].prezzo);
		slot.push_back(static_cast<int16>(i));
	}
	sd.vended_id = static_cast<int32>(n->id);
	clif_pnt_vendinglist(sd, id, static_cast<int32>(n->id), oggetti.data(), prezzi.data(), slot.data(), static_cast<int32>(oggetti.size()));
}

static int64 tassa(int64 zeny) {
	if (battle_config.projectnt_mercato_tassa <= 0 || zeny < battle_config.projectnt_mercato_tassa_min)
		return 0;
	return zeny * battle_config.projectnt_mercato_tassa / 10000;
}

bool compra(map_session_data& sd, int32 id, int32 uid, const uint8* data, int32 count) {
	auto n = negozio_da_npc(id);
	if (n == nullptr)
		return false;
	if (n->in_chiusura || !disponibile(sd) || n->acquisto)
		return true;
	if (n->in_modifica) {
		// Lista vista prima della modifica: gli oggetti non ci sono piu'.
		clif_buyvending(sd, 0, 0, PURCHASEMC_STORE_INCORRECT);
		messaggio(sd, "This shop is being edited, try again in a moment.");
		return true;
	}
	if (uid != static_cast<int32>(n->id)) {
		clif_buyvending(sd, 0, 0, PURCHASEMC_STORE_INCORRECT);
		return true;
	}
	if (n->account_id == sd.status.account_id) {
		messaggio(sd, "You can't buy from your own shop.");
		return true;
	}
	npc_data* nd = map_id2nd(id);
	if (!searchstore_queryremote(sd, id) && (nd == nullptr || sd.m != nd->m || !check_distance_bl(&sd, nd, AREA_SIZE)))
		return true;
	// A distanza (dal catalogo, da un'altra mappa): gli oggetti arrivano per mail (si ritirano solo in citta') e si
	// paga il viaggio. Cosi' il catalogo non rifornisce chi caccia lontano dalla citta' (deciso il 05/12/2026).
	bool remoto = a_distanza(sd, id, nd);
	int64 fee = remoto ? projectnt::viaggi::costo(sd.m, n->m) : 0;
	searchstore_clearremote(sd);
	if (!pc_can_give_items(&sd) || count < 1 || count > static_cast<int32>(n->oggetti.size()))
		return true;

	// Controlli (niente cambia finche' tutto non va bene).
	std::vector<int16> rimasti;
	for (const s_oggetto& o : n->oggetti)
		rimasti.push_back(o.it.amount);
	int64 totale = 0;
	int32 peso = 0, nuovi = 0, liberi = pc_inventoryblank(&sd);
	for (int32 i = 0; i < count; i++) {
		int16 amount = static_cast<int16>(*(uint16*)(data + 4 * i + 0));
		int16 slot = static_cast<int16>(*(uint16*)(data + 4 * i + 2)) - 2;
		if (amount <= 0 || slot < 0 || slot >= static_cast<int16>(n->oggetti.size()) || rimasti[slot] <= 0)
			return true;
		const s_oggetto& o = n->oggetti[slot];
		totale += static_cast<int64>(o.prezzo) * amount;
		if (totale + fee > sd.status.zeny || totale > MAX_ZENY) {
			clif_buyvending(sd, slot, amount, PURCHASEMC_NO_ZENY);
			if (fee > 0 && totale <= sd.status.zeny)
				messaggio(sd, "Not enough zeny for the items and the remote fee (" + zeny_testo(fee) + " zeny).");
			return true;
		}
		if (rimasti[slot] < amount) {
			clif_buyvending(sd, slot, rimasti[slot], PURCHASEMC_OUT_OF_STOCK);
			return true;
		}
		if (remoto) { // per mail: niente peso ne' posti nell'inventario
			rimasti[slot] -= amount;
			continue;
		}
		peso += itemdb_weight(o.it.nameid) * amount;
		if (peso + sd.weight > sd.max_weight) {
			clif_buyvending(sd, slot, amount, PURCHASEMC_OVERWEIGHT);
			return true;
		}
		if (rimasti[slot] < amount) {
			clif_buyvending(sd, slot, rimasti[slot], PURCHASEMC_OUT_OF_STOCK);
			return true;
		}
		rimasti[slot] -= amount;
		switch (pc_checkadditem(&sd, o.it.nameid, amount)) {
			case CHKADDITEM_EXIST:
				break;
			case CHKADDITEM_NEW:
				if (++nuovi > liberi)
					return true;
				break;
			case CHKADDITEM_OVERAMOUNT:
				return true;
		}
	}

	pc_payzeny(&sd, static_cast<int32>(totale), LOG_TYPE_VENDING, n->char_id);
	achievement_update_objective(&sd, AG_SPEND_ZENY, 1, static_cast<int32>(totale));
	if (fee > 0) // gli zeny del viaggio spariscono (escono dal gioco)
		pc_payzeny(&sd, static_cast<int32>(fee), LOG_TYPE_OTHER, 0);

	std::string righe;
	std::vector<item> per_mail;
	uint64 transazione = nuova_transazione();
	int64 tassa_tutto = n->finto ? 0 : tassa(totale);
	for (int32 i = 0; i < count; i++) {
		int16 amount = static_cast<int16>(*(uint16*)(data + 4 * i + 0));
		int16 slot = static_cast<int16>(*(uint16*)(data + 4 * i + 2)) - 2;
		s_oggetto& o = n->oggetti[slot];
		item it = o.it;
		if (remoto) {
			it.amount = amount;
			per_mail.push_back(it);
		} else if (pc_additem(&sd, &it, amount, LOG_TYPE_VENDING) != ADDITEM_SUCCESS) {
			// Non dovrebbe succedere dopo i controlli: l'oggetto pagato arriva comunque, per mail.
			it.amount = amount;
			manda_mail(sd.status.char_id, "Your purchase", "Your inventory was full: the item you bought is attached.", { it });
			messaggio(sd, "Your inventory is full: the item was sent to your mailbox.");
		}
		o.it.amount -= amount;
		if (!n->finto)
			salva_quantita(*n, slot);
		registra_vendita(o.it, amount, o.prezzo); // anche dai negozi di prova, per provare @pricecheck
		{
			item reg = o.it;
			reg.amount = amount;
			registra_scambio(REGISTRO_NEGOZIO, *n, sd, reg, amount, o.prezzo, i == 0 ? fee : 0, i == 0 ? tassa_tutto : 0, remoto, transazione);
		}
		// La finestra delle mail non va a capo: gli oggetti sono separati da " | ".
		if (!righe.empty())
			righe += "  |  ";
		righe += std::to_string(amount) + " x " + nome_oggetto(o.it) + " = " + zeny_testo(static_cast<int64>(o.prezzo) * amount) + " zeny";
	}
	if (remoto) {
		manda_mail(sd.status.char_id, "Your purchase", "You bought from \"" + n->titolo + "\" (" + n->mappa + "):   " + righe +
			".   Remote fee: " + zeny_testo(fee) + " zeny.   Take the items in a town.", per_mail);
		messaggio(sd, "Remote purchase: " + zeny_testo(totale) + " zeny + " + zeny_testo(fee) + " zeny remote fee. The items were sent to your mailbox.");
	}
	chrif_save(&sd, CSAVE_INVENTORY);

	if (n->finto) { // negozio di prova: gli zeny spariscono
		if (std::none_of(n->oggetti.begin(), n->oggetti.end(), [](const s_oggetto& o) { return o.it.amount > 0; }))
			chiudi(n, "everything was sold");
		return true;
	}
	int64 t = tassa(totale), netto = totale - t;
	accredita(n->account_id, n->char_id, netto);

	std::string testo = std::string(sd.status.name) + " bought from your shop:   " + righe + ".   TOTAL: " + zeny_testo(totale) + " zeny";
	if (t > 0)
		testo += " (tax " + zeny_testo(t) + " zeny)";
	testo += ".   " + zeny_testo(netto) + " zeny went to your bank.";
	manda_mail(n->char_id, "Item sold", testo, {});

	map_session_data* proprietario = map_charid2sd(n->char_id);
	if (proprietario != nullptr)
		messaggio(*proprietario, "Shop: " + std::string(sd.status.name) + " paid " + zeny_testo(totale) + " zeny (" + zeny_testo(netto) + " to your bank).");

	bool vuoto = std::none_of(n->oggetti.begin(), n->oggetti.end(), [](const s_oggetto& o) { return o.it.amount > 0; });
	if (vuoto)
		chiudi(n, "everything was sold");
	return true;
}

// ---------------------------------------------------------------- buying store

// Limiti del client (come buyingstore.cpp).
static const uint32 ACQUISTO_PREZZO_MAX = 99990000;
static const uint16 ACQUISTO_QUANTITA_MAX = 9999;

// Testo della durata di apertura ("24 hours", "1 hour 30 min").
static std::string durata_testo() {
	int32 ore = battle_config.projectnt_mercato_durata / 60, minuti = battle_config.projectnt_mercato_durata % 60;
	std::string durata = ore > 0 ? std::to_string(ore) + (ore == 1 ? " hour" : " hours") : "";
	if (minuti > 0)
		durata += (durata.empty() ? "" : " ") + std::to_string(minuti) + " min";
	return durata;
}

int8 apri_acquisto(map_session_data& sd, int32 zenylimit, uint8 result, const char* titolo, const PACKET_CZ_REQ_OPEN_BUYING_STORE_sub* lista, uint32 count) {
	auto fallisci = [&](int8 codice, const char* perche) -> int8 {
		sd.buyingstore.slots = 0;
		clif_buyingstore_open_failed(&sd, 1, 0); // "Failed to open buying store."
		if (perche != nullptr)
			messaggio(sd, perche);
		return codice;
	};

	if (!result || count == 0) { // finestra annullata: niente scelta della cella
		sd.buyingstore.slots = 0;
		if (auto s = scelte.find(sd.status.char_id); s != scelte.end() && s->second.acquisto) {
			togli_celle(sd, s->second);
			scelte.erase(s);
		}
		return 5;
	}
	// slots: messi dalla skill (buyingstore_setup), cosi' la finestra vale una volta sola per ogni licenza usata.
	if (!battle_config.feature_buying_store || pc_istrading(&sd) || sd.buyingstore.slots == 0 || count > sd.buyingstore.slots || titolo[0] == '\0')
		return fallisci(1, nullptr);
	if (zenylimit <= 0 || zenylimit > sd.status.zeny)
		return fallisci(1, "You don't have the zeny of your buying limit.");
	if (!pc_can_give_items(&sd)) {
		clif_displaymessage(sd.fd, msg_txt(&sd, 246)); // Your GM level doesn't authorize you to perform this action.
		return fallisci(6, nullptr);
	}
	if (sd.sc.getSCE(SC_NOCHAT) && (sd.sc.getSCE(SC_NOCHAT)->val1 & MANNER_NOROOM))
		return fallisci(2, nullptr);
	if (map_getmapflag(sd.m, MF_NOBUYINGSTORE))
		return fallisci(3, msg_txt(&sd, 276)); // You can't open a shop on this map
	if (!puo_aprire(sd, true))
		return fallisci(1, nullptr);

	// Oggetti: le regole di Gravity (lista ufficiale del buying store, scambiabili, almeno uno nell'inventario).
	// Niente controllo del peso: gli oggetti comprati arrivano per mail.
	s_scelta s;
	s.acquisto = true;
	s.titolo = titolo;
	s.zeny_limite = zenylimit;
	int64 serve = 0;
	for (uint32 i = 0; i < count; i++) {
		const PACKET_CZ_REQ_OPEN_BUYING_STORE_sub& r = lista[i];
		std::shared_ptr<item_data> id = item_db.find(r.itemId);
		if (id == nullptr || r.amount == 0 || r.amount > ACQUISTO_QUANTITA_MAX || r.price <= 0 || r.price > ACQUISTO_PREZZO_MAX)
			return fallisci(5, nullptr);
		if (!id->flag.buyingstore || !itemdb_cantrade_sub(id.get(), pc_get_group_level(&sd), pc_get_group_level(&sd)))
			return fallisci(5, (std::string(itemdb_ename(r.itemId)) + " can't be bought with a buying store.").c_str());
		if (pc_search_inventory(&sd, r.itemId) < 0)
			return fallisci(5, ("You need at least one " + std::string(itemdb_ename(r.itemId)) + " in your inventory to buy it.").c_str());
		bool doppio = std::any_of(s.richieste.begin(), s.richieste.end(), [&](const s_scelta::s_richiesta& q) { return q.nameid == r.itemId; });
		if (doppio)
			return fallisci(5, nullptr);
		s.richieste.push_back({ r.itemId, r.amount, r.price });
		serve += static_cast<int64>(r.amount) * r.price;
	}
	// Il negozio non tiene piu' zeny di quanti ne servono per comprare tutto.
	s.zeny_limite = std::min<int64>(s.zeny_limite, serve);
	sd.buyingstore.slots = 0;

	auto vecchia = scelte.find(sd.status.char_id);
	if (vecchia != scelte.end())
		togli_celle(sd, vecchia->second);
	s.m = sd.m;
	s.inizio = time(nullptr);
	scelte[sd.status.char_id] = s;
	mostra_celle(sd, scelte[sd.status.char_id]);
	clif_pnt_scegli_cella(sd, ALL_BUYING_STORE, 1, static_cast<int16>(battle_config.projectnt_mercato_raggio));
	aiuto_cella(sd, true);
	return 0;
}

// Cella scelta per il buying store: il limite di zeny esce dal personaggio e resta nel negozio.
static bool piazza_acquisto(map_session_data& sd, const s_scelta& scelta, int16 x, int16 y) {
	if (!puo_aprire(sd, true))
		return true;
	if (sd.status.zeny < scelta.zeny_limite) {
		messaggio(sd, "You don't have the zeny of your buying limit any more.");
		return true;
	}

	auto n = std::make_shared<s_negozio>();
	n->acquisto = true;
	n->budget = scelta.zeny_limite;
	n->account_id = sd.status.account_id;
	n->char_id = sd.status.char_id;
	n->nome = sd.status.name;
	n->titolo = scelta.titolo;
	n->m = sd.m;
	n->mappa = map_getmapdata(sd.m)->name;
	n->x = x;
	n->y = y;
	n->dir = static_cast<uint8>(sd.ud.dir);
	n->vd = sd.vd;
	n->scade = time(nullptr) + static_cast<time_t>(battle_config.projectnt_mercato_durata) * 60;
	for (const auto& r : scelta.richieste) {
		item it = {};
		it.nameid = r.nameid;
		it.amount = static_cast<int16>(r.amount);
		it.identify = 1;
		n->oggetti.push_back({ it, r.prezzo });
	}

	char titolo_sql[MESSAGE_SIZE * 2 + 1], nome_sql[NAME_LENGTH * 2 + 1];
	Sql_EscapeString(mmysql_handle, titolo_sql, n->titolo.c_str());
	Sql_EscapeString(mmysql_handle, nome_sql, n->nome.c_str());
	if (Sql_Query(mmysql_handle, "INSERT INTO `pnt_mercato` (`account_id`,`char_id`,`nome`,`titolo`,`map`,`x`,`y`,`dir`,`aspetto`,`scade`) "
		"VALUES (%u, %u, '%s', '%s', '%s', %d, %d, %d, '%s', %" PRId64 ")",
		n->account_id, n->char_id, nome_sql, titolo_sql, n->mappa.c_str(), n->x, n->y, n->dir, aspetto_testo(n->vd).c_str(), static_cast<int64>(n->scade)) != SQL_SUCCESS) {
		Sql_ShowDebug(mmysql_handle);
		messaggio(sd, "The buying store could not be opened (database error).");
		return true;
	}
	n->id = static_cast<uint32>(Sql_LastInsertId(mmysql_handle));

	std::string q = std::string("INSERT INTO `pnt_mercato_oggetti` (`negozio_id`,`slot`,`prezzo`,") + COLONNE_OGGETTO + ") VALUES ";
	for (size_t i = 0; i < n->oggetti.size(); i++)
		q += (i > 0 ? "," : "") + std::string("(") + std::to_string(n->id) + "," + std::to_string(i) + "," + std::to_string(n->oggetti[i].prezzo) + "," + valori_oggetto(n->oggetti[i].it) + ")";
	if (Sql_QueryStr(mmysql_handle, q.c_str()) != SQL_SUCCESS ||
		Sql_Query(mmysql_handle, "INSERT INTO `pnt_mercato_acquisti` (`negozio_id`, `budget`) VALUES (%u, %" PRId64 ")", n->id, n->budget) != SQL_SUCCESS) {
		Sql_ShowDebug(mmysql_handle);
		if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato_oggetti` WHERE `negozio_id` = %u", n->id) != SQL_SUCCESS ||
			Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato` WHERE `id` = %u", n->id) != SQL_SUCCESS)
			Sql_ShowDebug(mmysql_handle);
		messaggio(sd, "The buying store could not be opened (database error).");
		return true;
	}

	pc_payzeny(&sd, static_cast<int32>(n->budget), LOG_TYPE_BUYING_STORE, 0);
	chrif_save(&sd, CSAVE_NORMAL);

	negozi[n->id] = n;
	spawna(*n);
	// Chiude la finestra del buying store: l'esito 10 di 0x0812 (eseguibile 2022, 0x7bd60f) chiude le finestre 0xae e
	// 0xaf e scrive il messaggio 3229, che nel nostro client e' "Your shop is open." (come l'esito 3 del Vending).
	clif_buyingstore_open_failed(&sd, 10, 0);
	messaggio(sd, "Your buying store is open: " + zeny_testo(n->budget) + " zeny are in it. It will stay open for " + durata_testo() +
		". The items you buy arrive in your mailbox; the zeny left go to your bank when it closes.");
	return true;
}

bool vendi(map_session_data& sd, uint32 account_id, uint32 store_id, const PACKET_CZ_REQ_TRADE_BUYING_STORE_sub* lista, uint32 count) {
	auto n = negozio_da_npc(static_cast<int32>(account_id));
	if (n == nullptr)
		return false;
	auto rifiuta = [&](int16 codice, t_itemid nameid) {
		clif_buyingstore_trade_failed_seller(&sd, codice, nameid); // 5 = "The deal has failed."
		return true;
	};
	if (!n->acquisto || n->in_chiusura || n->id != store_id || !disponibile(sd))
		return rifiuta(5, 0);
	if (n->account_id == sd.status.account_id) {
		messaggio(sd, "You can't sell to your own buying store.");
		return rifiuta(5, 0);
	}
	npc_data* nd = map_id2nd(n->npc_id);
	if (!searchstore_queryremote(sd, account_id) && (nd == nullptr || sd.m != nd->m || !check_distance_bl(&sd, nd, AREA_SIZE)))
		return rifiuta(5, 0);
	// A distanza (dal catalogo, da un'altra mappa): solo da una citta' (niente inventario svuotato in dungeon) e il
	// viaggio si paga con quello che si incassa.
	bool remoto = a_distanza(sd, static_cast<int32>(account_id), nd);
	int64 fee = remoto ? projectnt::viaggi::costo(sd.m, n->m) : 0;
	searchstore_clearremote(sd);
	if (remoto && !map_getmapflag(sd.m, MF_TOWN)) {
		messaggio(sd, "You can sell to a buying store far away only from a town. Here you can sell only to stores on this map.");
		avviso_dll(sd, "Sell from a town (or go to the store's map)");
		return rifiuta(5, 0);
	}
	if (!pc_can_give_items(&sd)) {
		clif_displaymessage(sd.fd, msg_txt(&sd, 246)); // Your GM level doesn't authorize you to perform this action.
		return rifiuta(5, 0);
	}

	// Controlli (niente cambia finche' tutto non va bene).
	static const t_itemid senza_carte[MAX_SLOTS] = {};
	std::vector<int32> voluti;
	for (const s_oggetto& o : n->oggetti)
		voluti.push_back(o.it.amount);
	int64 totale = 0;
	for (uint32 i = 0; i < count; i++) {
		const PACKET_CZ_REQ_TRADE_BUYING_STORE_sub& r = lista[i];
		for (uint32 k = 0; k < i; k++)
			if (lista[k].index == r.index)
				return rifiuta(5, r.itemId);
		int32 index = r.index - 2;
		if (index < 0 || index >= MAX_INVENTORY || sd.inventory_data[index] == nullptr || r.amount == 0)
			return rifiuta(5, r.itemId);
		const item& it = sd.inventory.u.items_inventory[index];
		if (it.nameid != r.itemId || it.amount < r.amount || it.expire_time || it.equip
			|| (it.bound && !pc_can_give_bounded_items(&sd))
			|| !itemdb_cantrade(&it, pc_get_group_level(&sd), pc_get_group_level(&sd))
			|| memcmp(it.card, senza_carte, sizeof(senza_carte)))
			return rifiuta(5, r.itemId);
		size_t slot = 0;
		while (slot < n->oggetti.size() && n->oggetti[slot].it.nameid != r.itemId)
			slot++;
		if (slot == n->oggetti.size() || voluti[slot] <= 0)
			return rifiuta(5, r.itemId);
		if (voluti[slot] < r.amount)
			return rifiuta(6, r.itemId); // vuole meno pezzi di quelli offerti
		voluti[slot] -= r.amount;
		totale += static_cast<int64>(r.amount) * n->oggetti[slot].prezzo;
		if (totale > n->budget)
			return rifiuta(7, r.itemId); // il compratore non ha abbastanza zeny
	}
	if (totale <= 0)
		return rifiuta(5, 0);
	int64 t = tassa(totale), netto = totale - t;
	if (netto <= fee) {
		messaggio(sd, "The remote fee (" + zeny_testo(fee) + " zeny) is higher than what you would get.");
		return rifiuta(5, 0);
	}
	netto -= fee;
	if (static_cast<int64>(sd.status.zeny) + netto > MAX_ZENY) {
		messaggio(sd, "You can't carry that many zeny.");
		return rifiuta(5, 0);
	}

	// Scambio: gli oggetti escono dall'inventario e vanno per mail al compratore, gli zeny al venditore.
	std::vector<item> comprati;
	std::string righe;
	uint64 transazione = nuova_transazione();
	for (uint32 i = 0; i < count; i++) {
		const PACKET_CZ_REQ_TRADE_BUYING_STORE_sub& r = lista[i];
		int32 index = r.index - 2;
		size_t slot = 0;
		while (n->oggetti[slot].it.nameid != r.itemId)
			slot++;
		s_oggetto& o = n->oggetti[slot];

		item it = sd.inventory.u.items_inventory[index];
		it.amount = static_cast<int16>(r.amount);
		it.id = 0;
		it.equip = 0;
		it.equipSwitch = 0;
		it.favorite = 0;
		comprati.push_back(it);
		registra_scambio(REGISTRO_BUYING, *n, sd, it, r.amount, n->oggetti[slot].prezzo, i == 0 ? fee : 0, i == 0 ? t : 0, remoto, transazione);
		pc_delitem(&sd, index, r.amount, 1, 0, LOG_TYPE_BUYING_STORE);
		clif_buyingstore_delete_item(&sd, static_cast<int16>(index), r.amount, static_cast<int32>(o.prezzo));

		o.it.amount -= static_cast<int16>(r.amount);
		salva_quantita(*n, static_cast<int32>(slot));
		if (!righe.empty())
			righe += "  |  ";
		righe += std::to_string(r.amount) + " x " + nome_oggetto(it) + " = " + zeny_testo(static_cast<int64>(o.prezzo) * r.amount) + " zeny";
	}
	n->budget -= totale;
	if (Sql_Query(mmysql_handle, "UPDATE `pnt_mercato_acquisti` SET `budget` = %" PRId64 " WHERE `negozio_id` = %u", n->budget, n->id) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
	pc_getzeny(&sd, static_cast<int32>(netto), LOG_TYPE_BUYING_STORE, n->char_id);
	chrif_save(&sd, CSAVE_NORMAL | CSAVE_INVENTORY);
	if (t > 0)
		messaggio(sd, "Tax: " + zeny_testo(t) + " zeny.");
	if (fee > 0)
		messaggio(sd, "Remote sale: " + zeny_testo(totale) + " zeny - " + zeny_testo(fee) + " zeny remote fee = " + zeny_testo(netto) + " zeny.");

	// La finestra delle mail non va a capo: gli oggetti sono separati da " | ".
	manda_mail(n->char_id, "Item bought", std::string(sd.status.name) + " sold to your buying store:   " + righe + ".   TOTAL: " +
		zeny_testo(totale) + " zeny.   Zeny left in the store: " + zeny_testo(n->budget) + ".", comprati);
	map_session_data* proprietario = map_charid2sd(n->char_id);
	if (proprietario != nullptr)
		messaggio(*proprietario, "Buying store: you bought from " + std::string(sd.status.name) + " for " + zeny_testo(totale) +
			" zeny. The items are in your mailbox.");

	// Finito: tutto comprato, o gli zeny rimasti non bastano per un pezzo di niente.
	bool tutto = true, zeny_finiti = true;
	for (const s_oggetto& o : n->oggetti) {
		if (o.it.amount <= 0)
			continue;
		tutto = false;
		if (o.prezzo <= n->budget)
			zeny_finiti = false;
	}
	if (tutto)
		chiudi(n, "everything was bought");
	else if (zeny_finiti)
		chiudi(n, "the zeny limit was reached");
	return true;
}

// ---------------------------------------------------------------- script e comandi

int32 secondi_rimasti(map_session_data& sd, int32 npc_id) {
	auto n = negozio_da_npc(npc_id);
	if (n == nullptr || n->char_id != sd.status.char_id)
		return -1;
	return static_cast<int32>(std::max<int64>(0, static_cast<int64>(n->scade - time(nullptr))));
}

bool chiudi_dal_proprietario(map_session_data& sd, int32 npc_id) {
	auto n = negozio_da_npc(npc_id);
	if (n == nullptr || n->char_id != sd.status.char_id || n->in_chiusura)
		return false;
	n->in_chiusura = true;
	add_timer(gettick() + 1, chiusura_rimandata, static_cast<int32>(n->id), 0);
	return true;
}

int32 stato_negozio(map_session_data& sd, int32 npc_id) {
	auto n = negozio_da_npc(npc_id);
	if (n == nullptr || n->char_id != sd.status.char_id)
		return -1;
	if (n->acquisto)
		return 2;
	return n->in_modifica ? 1 : 0;
}

// Apre la finestra del Vending come la skill (skills/merchant/skill_vending.cpp): se nel carrello ci sono oggetti
// appena aggiunti (senza id nel database) prima si salva il carrello e la finestra si apre quando ha finito.
// Il numero di oggetti + IMPORT_AUTO fa premere al client il pulsante Import da solo
// (tools/projectnt/client/patch_import.py; vend_skill_lv serve solo a quel numero, intif.cpp).
static const uint16 IMPORT_AUTO = 100;
static void apri_finestra_vending(map_session_data& sd, uint16 lv) {
	sd.state.prevend = 1;
	sd.state.workinprogress = WIP_DISABLE_ALL;
	lv += IMPORT_AUTO;
	sd.vend_skill_lv = lv;
	int32 i = 0;
	ARR_FIND(0, MAX_CART, i, sd.cart.u.items_cart[i].nameid && sd.cart.u.items_cart[i].id == 0);
	if (i < MAX_CART) {
		sd.state.pending_vending_ui = true;
		intif_storage_save(&sd, &sd.cart);
	} else {
		sd.state.pending_vending_ui = false;
		clif_openvendingreq(sd, 2 + lv);
	}
}

// "Edit the shop": gli oggetti tornano nel carrello, il negozio smette di vendere e si apre la finestra del Vending
// (con Import si ritrovano oggetti e prezzi). Se era gia' in modifica, riapre solo la finestra.
static void avvia_modifica(map_session_data& sd, s_negozio& n) {
	int32 lv = pc_checkskill(&sd, MC_VENDING);
	if (lv <= 0 || !pc_iscarton(&sd)) {
		messaggio(sd, "You need Vending and a cart to edit your shop.");
		return;
	}
	if (pc_isdead(&sd) || pc_istrading(&sd) || sd.state.vending || sd.state.buyingstore || sd.state.prevend) {
		messaggio(sd, "You can't edit your shop now.");
		return;
	}
	if (n.in_modifica) {
		apri_finestra_vending(sd, static_cast<uint16>(lv));
		return;
	}
	if (!disponibile(sd))
		return;

	std::vector<item> resto;
	std::vector<uint32> prezzi;
	int32 peso = 0;
	for (const s_oggetto& o : n.oggetti) {
		if (o.it.amount <= 0)
			continue;
		resto.push_back(o.it);
		prezzi.push_back(o.prezzo);
		peso += itemdb_weight(o.it.nameid) * o.it.amount;
	}
	// Spazio nel carrello (conto prudente: un posto per ogni oggetto, anche se si potrebbe sommare a uno uguale).
	if (static_cast<int32>(resto.size()) > MAX_CART - sd.cart_num || sd.cart_weight + peso > sd.cart_weight_max) {
		messaggio(sd, "Not enough room in your cart for the items of your shop.");
		return;
	}

	n.in_modifica = true;
	n.modifica_scade = time(nullptr) + DURATA_MODIFICA;
	salva_ultimo(n, resto, prezzi); // per il pulsante Import
	if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato_oggetti` WHERE `negozio_id` = %u", n.id) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
	n.prima.clear();
	for (size_t i = 0; i < resto.size(); i++)
		n.prima.push_back({ resto[i], prezzi[i] });
	n.oggetti.clear();

	std::vector<item> per_mail;
	for (item& it : resto) {
		if (pc_cart_additem(&sd, &it, it.amount, LOG_TYPE_VENDING) != ADDITEM_SUCCESS)
			per_mail.push_back(it);
	}
	if (!per_mail.empty())
		manda_mail(sd.status.char_id, "Shop items", "These items of your shop did not fit in your cart.", per_mail);
	chrif_save(&sd, CSAVE_INVENTORY | CSAVE_CART);

	messaggio(sd, "Change what you want and confirm. Cancel puts your shop back as it was.");
	apri_finestra_vending(sd, static_cast<uint16>(lv));
}

// La modifica parte dopo la fine dello script del clone (come la chiusura).
static TIMER_FUNC(modifica_rimandata) {
	auto it = negozi.find(static_cast<uint32>(id));
	map_session_data* sd = map_charid2sd(static_cast<uint32>(data));
	if (it == negozi.end() || sd == nullptr || it->second->in_chiusura || it->second->char_id != sd->status.char_id)
		return 0;
	avvia_modifica(*sd, *it->second);
	return 0;
}

bool modifica_dal_proprietario(map_session_data& sd, int32 npc_id) {
	auto n = negozio_da_npc(npc_id);
	if (n == nullptr || n->char_id != sd.status.char_id || n->in_chiusura || n->acquisto)
		return false;
	add_timer(gettick() + 1, modifica_rimandata, static_cast<int32>(n->id), static_cast<intptr_t>(sd.status.char_id));
	return true;
}

// Stesso oggetto (a parte quantita' e dati del carrello come id e posizione).
static bool stesso_oggetto(const item& a, const item& b) {
	if (a.nameid != b.nameid || a.refine != b.refine || a.attribute != b.attribute || a.identify != b.identify
		|| a.bound != b.bound || a.unique_id != b.unique_id || a.enchantgrade != b.enchantgrade || a.expire_time != b.expire_time)
		return false;
	for (int32 i = 0; i < MAX_SLOTS; i++)
		if (a.card[i] != b.card[i])
			return false;
	for (int32 i = 0; i < MAX_ITEM_RDM_OPT; i++)
		if (a.option[i].id != b.option[i].id || a.option[i].value != b.option[i].value || a.option[i].param != b.option[i].param)
			return false;
	return true;
}

void annulla_modifica(map_session_data& sd) {
	// Cancel mentre si sceglie la cella: niente negozio (senza questo, apri_vendita rimetterebbe il cursore).
	if (auto s = scelte.find(sd.status.char_id); s != scelte.end()) {
		togli_celle(sd, s->second);
		scelte.erase(s);
	}

	auto n = negozio_in_modifica(sd.status.char_id);
	if (n == nullptr || !disponibile(sd))
		return;

	// Gli oggetti di prima, presi dal carrello (quelli che ci sono ancora), con i prezzi di prima.
	std::vector<s_scelta::s_riga> righe;
	std::vector<int32> usati(MAX_CART, 0);
	bool mancano = false;
	for (const s_oggetto& p : n->prima) {
		int32 idx = -1;
		for (int32 i = 0; i < MAX_CART; i++) {
			const item& c = sd.cart.u.items_cart[i];
			if (c.nameid != 0 && stesso_oggetto(c, p.it) && c.amount - usati[i] >= p.it.amount) {
				idx = i;
				break;
			}
		}
		if (idx < 0) {
			mancano = true;
			continue;
		}
		usati[idx] += p.it.amount;
		const item& c = sd.cart.u.items_cart[idx];
		righe.push_back({ static_cast<int16>(idx), c.id, c.nameid, p.it.amount, p.prezzo });
	}
	if (righe.empty()) {
		messaggio(sd, "Your items are not in your cart any more: click your shop sign to edit or close it.");
		return;
	}
	if (!metti_oggetti(sd, *n, righe)) {
		messaggio(sd, "The shop could not be saved (database error): click your shop sign to try again.");
		return;
	}
	n->in_modifica = false;
	n->modifica_scade = 0;
	n->prima.clear();
	messaggio(sd, mancano ? "Edit cancelled: your shop is open again, without the items that are no longer in your cart."
		: "Edit cancelled: your shop is open again as before.");
}

// ---------------------------------------------------------------- catalogo (ricerca universale degli shop)

// Offerte di un oggetto: (prezzo di un pezzo, quantita').
using t_offerte = std::vector<std::pair<uint32, int64>>;

// Mediana per pezzo: il prezzo a cui si arriva a meta' dei pezzi in vendita, dal piu' basso. Media: per pezzo.
static uint32 mediana(t_offerte v) {
	if (v.empty())
		return 0;
	std::sort(v.begin(), v.end());
	int64 totale = 0, contati = 0;
	for (auto& [p, q] : v)
		totale += q;
	for (auto& [p, q] : v) {
		contati += q;
		if (contati * 2 >= totale)
			return p;
	}
	return v.back().first;
}

static int64 pezzi_di(const t_offerte& v) {
	int64 pezzi = 0;
	for (auto& [p, q] : v)
		pezzi += q;
	return pezzi;
}

// Nomi senza maiuscole, spazi e punteggiatura: "Red Potion", "red potion" e "redpotion" diventano uguali.
static std::string normalizza(const std::string& s) {
	std::string r;
	for (unsigned char c : s)
		if (ISALNUM(c))
			r += static_cast<char>(TOLOWER(c));
	return r;
}

// Oggetti che corrispondono al testo cercato: l'id esatto se e' un numero, altrimenti i nomi che contengono il
// testo (senza maiuscole e spazi). Se qualche nome e' proprio uguale al testo valgono solo quelli
// ("red potion" -> Red Potion, non anche Condensed Red Potion). Se solo != nullptr si guarda solo in quella lista.
static std::vector<t_itemid> oggetti_per_testo(const std::string& testo, const std::vector<t_itemid>* solo = nullptr) {
	std::vector<t_itemid> uguali, simili;
	std::string q = normalizza(testo);
	if (q.empty())
		return {};
	bool numero = std::all_of(q.begin(), q.end(), [](unsigned char c) { return ISDIGIT(c); });
	auto prova = [&](const item_data& id) {
		if (numero) {
			if (std::to_string(id.nameid) == q)
				uguali.push_back(id.nameid);
			return;
		}
		std::string en = normalizza(id.ename), nn = normalizza(id.name);
		if (en == q || nn == q)
			uguali.push_back(id.nameid);
		else if (en.find(q) != std::string::npos || nn.find(q) != std::string::npos)
			simili.push_back(id.nameid);
	};
	if (solo != nullptr) {
		for (t_itemid nameid : *solo)
			if (auto id = item_db.find(nameid); id != nullptr)
				prova(*id);
	} else {
		for (auto& [nameid, id] : item_db)
			prova(*id);
	}
	std::vector<t_itemid>& r = uguali.empty() ? simili : uguali;
	std::sort(r.begin(), r.end());
	return r;
}

static std::string nome_con_id(t_itemid nameid) {
	return std::string(itemdb_ename(nameid)) + " (" + std::to_string(nameid) + ")";
}

// Offerte di nameid in tutti i negozi aperti (anche del giocatore stesso). negozi_con: quanti negozi lo vendono.
// acquisto = true: buying store (prezzo che pagano, quanti ne vogliono ancora).
// escludi: account da non contare (06/12/2026: chi guarda non vede i propri negozi nella ricerca, quindi non li conta
// neanche nei numeri; prima i suggerimenti dicevano "2 shops" e la ricerca ne trovava 1).
static t_offerte offerte(t_itemid nameid, int32* negozi_con = nullptr, bool acquisto = false, uint32 escludi = 0) {
	t_offerte v;
	int32 c = 0;
	for (auto& [id, n] : negozi) {
		if (n->in_modifica || n->in_chiusura || n->npc_id == 0 || n->acquisto != acquisto)
			continue;
		if (escludi != 0 && n->account_id == escludi)
			continue;
		if (acquisto && n->budget <= 0)
			continue;
		bool trovato = false;
		for (const s_oggetto& o : n->oggetti)
			if (o.it.amount > 0 && o.it.nameid == nameid) {
				v.push_back({ o.prezzo, o.it.amount });
				trovato = true;
			}
		if (trovato)
			c++;
	}
	if (negozi_con != nullptr)
		*negozi_con = c;
	return v;
}

// Nel risultato della ricerca: account_id = id dell'NPC clone, store_id = id del negozio. Il client li rimanda
// uguali al clic (searchstore_click), cosi' si ritrova il clone.
void cerca(map_session_data& sd, const s_search_store_search& s, bool acquisto, bool chat, size_t massimo_dll, const s_cerca_extra* extra) {
	s_cerca_extra nessuno;
	const s_cerca_extra& ex = extra != nullptr ? *extra : nessuno;
	std::vector<std::shared_ptr<s_search_store_info_item>> trovati;
	// Oggetti cercati: con il catalogo della DLL possono essere migliaia (tutto quello in vendita), quindi un insieme.
	std::unordered_set<t_itemid> cercati;
	for (uint32 i = 0; i < s.item_count; i++)
		cercati.insert(s.itemlist[i].itemId);
	for (auto& [id, n] : negozi) {
		if (n->in_modifica || n->in_chiusura || n->npc_id == 0 || n->account_id == sd.status.account_id || n->acquisto != acquisto)
			continue;
		if (acquisto && n->budget <= 0)
			continue;
		if (sd.searchstore.mapid != 0 && n->m != sd.searchstore.mapid)
			continue;
		if (ex.mappa >= 0 && n->m != ex.mappa)
			continue;
		// Un solo risultato per negozio e per oggetto uguale (stesso raffinamento e carte), il piu' economico:
		// dividere una pila in tante righe non da' piu' posti nel catalogo.
		std::unordered_map<std::string, size_t> visti;
		for (const s_oggetto& o : n->oggetti) {
			const item& it = o.it;
			if (it.amount <= 0)
				continue;
			if (cercati.count(it.nameid) == 0)
				continue;
			if (it.refine < ex.raff_min || it.refine > ex.raff_max)
				continue;
			if (ex.modo_carte == 1 && carte_dentro(it) == 0) // With cards
				continue;
			if (ex.modo_carte == 2 && carte_dentro(it) > 0)  // No cards
				continue;
			if ((s.min_price && o.prezzo < s.min_price) || (s.max_price && o.prezzo > s.max_price))
				continue;
			if (s.card_count && !acquisto) { // come vending_searchall: almeno una delle carte cercate
				if (itemdb_isspecial(it.card[0]))
					continue;
				bool carta = false;
				for (int32 c = 0; c < MAX_SLOTS && it.card[c] && !carta; c++)
					for (uint32 k = 0; k < s.card_count && !carta; k++)
						carta = (s.cardlist[k].itemId == it.card[c]);
				if (!carta)
					continue;
			}
			std::string chiave = std::to_string(it.nameid) + "/" + std::to_string(static_cast<int32>(it.refine)) + "/" +
				std::to_string(it.enchantgrade);
			for (int32 c = 0; c < MAX_SLOTS; c++)
				chiave += "/" + std::to_string(it.card[c]);
			auto v = visti.find(chiave);
			if (v != visti.end()) {
				auto& r = trovati[v->second];
				if (o.prezzo < r->price) {
					r->price = o.prezzo;
					r->amount = static_cast<uint16>(it.amount);
				}
				continue;
			}
			auto r = std::make_shared<s_search_store_info_item>();
			r->store_id = static_cast<int32>(n->id);
			r->account_id = static_cast<uint32>(n->npc_id);
			// Solo il titolo: la colonna del client e' stretta. Mappa e coordinate in chat al clic.
			safestrncpy(r->store_name, n->titolo.c_str(), sizeof(r->store_name));
			r->nameid = it.nameid;
			r->amount = static_cast<uint16>(it.amount);
			r->price = o.prezzo;
			for (int32 c = 0; c < MAX_SLOTS; c++)
				r->card[c] = it.card[c];
			r->refine = static_cast<unsigned char>(it.refine);
			r->enchantgrade = it.enchantgrade;
			visti[chiave] = trovati.size();
			trovati.push_back(r);
		}
	}

	// Ordine casuale (deciso da Simone): non per prezzo, cosi' non si vende sempre al ribasso. Si mescola una volta
	// per ricerca: le pagine successive sono il seguito della stessa lista, senza ripetizioni.
	for (size_t i = trovati.size(); i > 1; i--)
		std::swap(trovati[i - 1], trovati[rnd_value<size_t>(0, i - 1)]);
	// Catalogo della DLL (06/12/2026, Simone): prima i negozi con la fee piu' bassa (sulla stessa mappa 0), e fra quelli
	// con la stessa fee l'ordine resta casuale (stable_sort dopo il mescolamento). Mai per prezzo.
	if (massimo_dll > 0) {
		std::unordered_map<uint32, int32> fee_negozio;
		for (auto& [id, n] : negozi)
			fee_negozio[static_cast<uint32>(n->npc_id)] = projectnt::viaggi::costo(sd.m, n->m);
		auto fee_di = [&](const std::shared_ptr<s_search_store_info_item>& r) {
			auto f = fee_negozio.find(r->account_id);
			return f != fee_negozio.end() ? f->second : INT32_MAX;
		};
		std::stable_sort(trovati.begin(), trovati.end(), [&](const auto& a, const auto& b) { return fee_di(a) < fee_di(b); });
	}

	// Oltre il massimo (searchstore_maxresults) niente finestra d'errore: si mostra una parte a caso e lo si dice in chat.
	size_t massimo = massimo_dll > 0 ? massimo_dll : static_cast<size_t>(std::max(battle_config.searchstore_maxresults, 1));
	size_t prima = sd.searchstore.items.size(), totale = prima + trovati.size();
	for (auto& r : trovati) {
		if (sd.searchstore.items.size() >= massimo)
			break;
		sd.searchstore.items.push_back(r);
	}
	size_t mostrati = sd.searchstore.items.size();
	if (!chat) // finestra della DLL: i numeri li mostra lei
		return;
	if (mostrati > 0) {
		size_t pagine = (mostrati + SEARCHSTORE_RESULTS_PER_PAGE - 1) / SEARCHSTORE_RESULTS_PER_PAGE;
		std::string p = std::to_string(pagine) + (pagine == 1 ? " page" : " pages");
		if (totale > mostrati)
			messaggio(sd, "Found " + std::to_string(totale) + " offers: showing " + std::to_string(mostrati) + " at random (" + p +
				"). Search a more precise name to see the others.");
		else
			messaggio(sd, "Found " + std::to_string(mostrati) + (mostrati == 1 ? " offer (" : " offers (") + p + "), in random order." +
				(acquisto ? " Click one to sell to that buying store." : ""));
	}

	// In chat, per ogni oggetto cercato: quanti negozi (niente prezzo delle offerte, vedi @pricecheck).
	for (uint32 i = 0; i < s.item_count && i < 5 && !acquisto; i++) {
		int32 quanti_negozi = 0;
		t_offerte v = offerte(s.itemlist[i].itemId, &quanti_negozi, false, sd.status.account_id);
		if (v.empty())
			continue;
		messaggio(sd, std::string(itemdb_ename(s.itemlist[i].itemId)) + ": " + std::to_string(quanti_negozi) +
			(quanti_negozi == 1 ? " shop" : " shops") + ". Past sales: @pricecheck " +
			std::to_string(s.itemlist[i].itemId));
	}
}

// Mezzanotte di oggi (ora del server): le vendite si contano solo fino a ieri, cosi' non si vede il mercato di oggi
// (deciso da Simone il 05/12/2026).
static time_t mezzanotte_oggi() {
	time_t ora = time(nullptr);
	tm l = {};
#ifdef _WIN32
	localtime_s(&l, &ora);
#else
	localtime_r(&ora, &l);
#endif
	l.tm_hour = l.tm_min = l.tm_sec = 0;
	l.tm_isdst = -1;
	return mktime(&l);
}

// Prezzo mediano per pezzo delle vendite degli ultimi `giorni` giorni (fino a ieri), senza i pezzi con carte.
// raff 255 = tutti i raffinamenti. 0 se non c'e' nessuna vendita. Per l'avviso della conferma d'acquisto (DLL).
static uint32 mediana_vendite(t_itemid nameid, uint8 raff, int32 giorni = 7, int64* pezzi = nullptr) {
	if (pezzi != nullptr)
		*pezzi = 0;
	if (!vendite_ok)
		return 0;
	time_t fine = mezzanotte_oggi(), inizio = fine - static_cast<time_t>(giorni) * 86400;
	std::string filtro_raff = raff == 255 ? "" : " AND `refine` = " + std::to_string(raff);
	if (Sql_Query(mmysql_handle, "SELECT `prezzo`, `amount` FROM `pnt_mercato_vendite` WHERE `nameid` = %u AND `data` >= %" PRId64
		" AND `data` < %" PRId64 " AND `carte` = 0%s", nameid, static_cast<int64>(inizio), static_cast<int64>(fine), filtro_raff.c_str()) != SQL_SUCCESS) {
		Sql_ShowDebug(mmysql_handle);
		return 0;
	}
	t_offerte v;
	char* d;
	while (Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
		Sql_GetData(mmysql_handle, 0, &d, nullptr);
		uint32 p = static_cast<uint32>(strtoul(d, nullptr, 10));
		Sql_GetData(mmysql_handle, 1, &d, nullptr);
		v.push_back({ p, strtoll(d, nullptr, 10) });
	}
	Sql_FreeResult(mmysql_handle);
	if (pezzi != nullptr)
		*pezzi = pezzi_di(v);
	return v.empty() ? 0 : mediana(v);
}

static bool raffinabile(t_itemid nameid) {
	std::shared_ptr<item_data> id = item_db.find(nameid);
	return id != nullptr && (id->type == IT_WEAPON || id->type == IT_ARMOR) && !id->flag.no_refine;
}

// @pricecheck: pezzi in vendita adesso (senza prezzi: deciso da Simone il 05/12/2026, il prezzo delle offerte spinge
// a cercare il piu' basso) e vendite degli ultimi 7 giorni fino a ieri, senza i pezzi con carte. Una volta ogni 3 s.
// "Average price" per i giocatori, ma e' la mediana per pezzo: meta' dei pezzi costa meno, meta' di piu' (non la
// fanno salire pochi prezzi assurdi). Niente prezzo piu' basso (scelta di Simone: si cercherebbe sempre quello).
// @marketlog [nome del personaggio | id dell'oggetto] [quante]: ultime righe del registro delle vendite (GM).
// Senza filtro le ultime di tutto il server; con un nome quelle dove quel personaggio vende o compra; con un numero
// quelle di quell'oggetto. Dalla piu' vecchia alla piu' recente.
void registro(map_session_data& sd, const char* testo) {
	if (!registro_ok) {
		messaggio(sd, "Market log not available: create the table pnt_mercato_registro (sql-files/projectnt_mercato.sql, as root).");
		return;
	}
	std::string t = testo != nullptr ? testo : "";
	while (!t.empty() && t.back() == ' ')
		t.pop_back();
	while (!t.empty() && t.front() == ' ')
		t.erase(0, 1);
	int32 quante = 15;
	// numero finale separato da uno spazio = quante righe (es. "@marketlog Bob 30")
	size_t sp = t.find_last_of(' ');
	if (sp != std::string::npos && t.find_first_not_of("0123456789", sp + 1) == std::string::npos && sp + 1 < t.size()) {
		quante = std::clamp(atoi(t.c_str() + sp + 1), 1, 50);
		t.erase(sp);
		while (!t.empty() && t.back() == ' ')
			t.pop_back();
	}
	std::string dove;
	if (!t.empty() && t.find_first_not_of("0123456789") == std::string::npos)
		dove = "WHERE `nameid` = " + std::to_string(strtoul(t.c_str(), nullptr, 10));
	else if (!t.empty()) {
		char e[2 * NAME_LENGTH + 1];
		Sql_EscapeStringLen(mmysql_handle, e, t.c_str(), std::min<size_t>(t.size(), NAME_LENGTH - 1));
		dove = std::string("WHERE `venditore_nome` = '") + e + "' OR `compratore_nome` = '" + e + "'";
	}
	if (Sql_Query(mmysql_handle,
		"SELECT `data`,`transazione`,`tipo`,`negozio_mappa`,`remoto`,`da_mappa`,`venditore_nome`,`compratore_nome`,"
		"`nameid`,`refine`,`card0`,`card1`,`card2`,`card3`,`amount`,`prezzo`,`fee`,`tassa`,`unique_id` "
		"FROM `pnt_mercato_registro` %s ORDER BY `id` DESC LIMIT %d", dove.c_str(), quante) != SQL_SUCCESS) {
		Sql_ShowDebug(mmysql_handle);
		messaggio(sd, "Market log: database error (see the map-server console).");
		return;
	}
	std::vector<std::string> righe;
	while (Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
		char* d;
		auto testo_col = [&](int32 c) { Sql_GetData(mmysql_handle, c, &d, nullptr); return std::string(d ? d : ""); };
		auto num = [&](int32 c) -> int64 { Sql_GetData(mmysql_handle, c, &d, nullptr); return d ? strtoll(d, nullptr, 10) : 0; };
		time_t quando = static_cast<time_t>(num(0));
		char ora[32];
		strftime(ora, sizeof(ora), "%d/%m %H:%M", localtime(&quando));
		item it = {};
		it.nameid = static_cast<t_itemid>(num(8));
		it.refine = static_cast<char>(num(9));
		for (int32 c = 0; c < MAX_SLOTS; c++)
			it.card[c] = static_cast<t_itemid>(num(10 + c));
		int64 amount = num(14), prezzo = num(15), fee = num(16), tassa_r = num(17);
		uint64 uid = static_cast<uint64>(strtoull(testo_col(18).c_str(), nullptr, 10));
		bool buying = num(2) == REGISTRO_BUYING;
		std::string r = std::string("[") + ora + "] " + testo_col(7) + " bought " + std::to_string(amount) + " x " + nome_oggetto(it) +
			" (" + std::to_string(it.nameid) + ") from " + testo_col(6) + (buying ? " (buying store, " : " (shop, ") + testo_col(3) + ") at " +
			zeny_testo(prezzo) + " = " + zeny_testo(prezzo * amount) + " z";
		if (num(4) != 0)
			r += ", remote from " + testo_col(5);
		if (fee > 0)
			r += ", fee " + zeny_testo(fee) + " z";
		if (tassa_r > 0)
			r += ", tax " + zeny_testo(tassa_r) + " z";
		if (uid != 0)
			r += ", uid " + std::to_string(uid);
		r += ", tx " + std::to_string(static_cast<uint64>(num(1)) & 0xfffff);
		righe.push_back(r);
	}
	Sql_FreeResult(mmysql_handle);
	if (righe.empty()) {
		messaggio(sd, t.empty() ? "Market log: no sales yet." : "Market log: no sales for \"" + t + "\" (character name or item id).");
		return;
	}
	messaggio(sd, "Market log" + (t.empty() ? std::string() : " for \"" + t + "\"") + ": last " + std::to_string(righe.size()) +
		(righe.size() == 1 ? " line" : " lines") + " (oldest first).");
	for (auto it = righe.rbegin(); it != righe.rend(); ++it)
		messaggio(sd, *it);
}

void controlla_prezzo(map_session_data& sd, const char* testo) {
	static std::unordered_map<uint32, t_tick> ultima;
	t_tick ora = gettick();
	auto u = ultima.find(sd.status.char_id);
	if (u != ultima.end() && DIFF_TICK(ora, u->second) < 3000) {
		messaggio(sd, "Wait a moment before the next price check.");
		return;
	}
	ultima[sd.status.char_id] = ora;

	std::vector<t_itemid> trovati = oggetti_per_testo(testo != nullptr ? testo : "");
	if (trovati.empty()) {
		messaggio(sd, "Item not found. Write part of its name or its id (e.g. @pricecheck red pot, @pricecheck 501).");
		return;
	}
	if (trovati.size() > 1) {
		std::string elenco;
		for (size_t k = 0; k < trovati.size() && k < 6; k++)
			elenco += (k > 0 ? ", " : "") + nome_con_id(trovati[k]);
		if (trovati.size() > 6)
			elenco += " and " + std::to_string(trovati.size() - 6) + " more";
		messaggio(sd, "Several items match: " + elenco + ". Write more of the name or use the id.");
		return;
	}
	t_itemid nameid = trovati[0];
	messaggio(sd, "Price check: " + nome_con_id(nameid));

	int32 quanti_negozi = 0;
	t_offerte v = offerte(nameid, &quanti_negozi, false, sd.status.account_id);
	if (v.empty())
		messaggio(sd, "- In shops now: nobody is selling it.");
	else {
		int64 pezzi = pezzi_di(v);
		messaggio(sd, "- In shops now: " + zeny_testo(pezzi) + (pezzi == 1 ? " piece in " : " pieces in ") + std::to_string(quanti_negozi) +
			(quanti_negozi == 1 ? " shop." : " shops."));
	}

	if (!vendite_ok)
		return;
	t_offerte vendute;
	int32 vendite = 0;
	time_t fine = mezzanotte_oggi();
	if (Sql_Query(mmysql_handle, "SELECT `prezzo`, `amount` FROM `pnt_mercato_vendite` WHERE `nameid` = %u AND `data` >= %" PRId64
		" AND `data` < %" PRId64 " AND `carte` = 0", nameid, static_cast<int64>(fine) - 7 * 86400, static_cast<int64>(fine)) != SQL_SUCCESS) {
		Sql_ShowDebug(mmysql_handle);
		return;
	}
	char* d;
	while (Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
		Sql_GetData(mmysql_handle, 0, &d, nullptr);
		uint32 p = static_cast<uint32>(strtoul(d, nullptr, 10));
		Sql_GetData(mmysql_handle, 1, &d, nullptr);
		vendute.push_back({ p, strtoll(d, nullptr, 10) });
		vendite++;
	}
	Sql_FreeResult(mmysql_handle);
	if (vendute.empty())
		messaggio(sd, "- Sold in the last 7 days (until yesterday, without cards): nothing.");
	else {
		int64 pezzi = pezzi_di(vendute);
		messaggio(sd, "- Sold in the last 7 days (until yesterday, without cards): " + zeny_testo(pezzi) + (pezzi == 1 ? " piece in " : " pieces in ") + zeny_testo(vendite) +
			(vendite == 1 ? " sale" : " sales") + ". Average selling price " + zeny_testo(mediana(vendute)) + " zeny.");
	}
}

bool clic(map_session_data& sd, uint32 account_id, int32 store_id, t_itemid nameid) {
	auto n = negozio_da_npc(static_cast<int32>(account_id));
	if (n == nullptr)
		return false;
	bool ok = n->id == static_cast<uint32>(store_id) && !n->in_modifica && !n->in_chiusura
		&& std::any_of(n->oggetti.begin(), n->oggetti.end(), [nameid](const s_oggetto& o) { return o.it.amount > 0 && o.it.nameid == nameid; });
	if (!ok) { // venduto, chiuso o in modifica
		clif_search_store_info_failed(sd, SSI_FAILED_SSILIST_CLICK_TO_OPEN_STORE);
		return true;
	}
	messaggio(sd, std::string(n->acquisto ? "Buying store" : "Shop") + " \"" + n->titolo + "\" of " + n->nome + ": " + n->mappa + " (" + std::to_string(n->x) + ", " + std::to_string(n->y) + ").");
	// X sulla minimappa se il negozio e' sulla stessa mappa
	if (sd.m == n->m)
		clif_search_store_info_click_ack(sd, n->x, n->y);
	else
		clif_search_store_info_click_ack(sd, -1, -1);
	if (sd.searchstore.effect == SEARCHSTORE_EFFECT_REMOTE) {
		// Acquisto a distanza: la lista si apre da qualunque posto (mostra_lista e compra guardano remote_id).
		sd.searchstore.remote_id = n->npc_id;
		mostra_lista(sd, n->npc_id);
	}
	return true;
}

// ---------------------------------------------------------------- prova del catalogo

// @provanegozi <quanti>: negozi finti con oggetti a caso nelle citta', per provare il catalogo con tante pagine.
// Restano solo in memoria (niente database: spariscono al riavvio), comprando gli zeny non vanno a nessuno.
// @provanegozi 0 li toglie tutti. Restituisce quanti ne ha creati (o tolti).
int32 prova_negozi(map_session_data& sd, int32 quanti) {
	if (quanti <= 0) {
		std::vector<std::shared_ptr<s_negozio>> finti;
		for (auto& [id, n] : negozi)
			if (n->finto)
				finti.push_back(n);
		for (auto& n : finti)
			chiudi(n, "test");
		return static_cast<int32>(finti.size());
	}
	static const char* citta[] = { "prontera", "geffen", "payon", "morocc", "alberta", "izlude", "aldebaran", "comodo" };
	// Pochi oggetti ripetuti, cosi' una ricerca da' tante pagine.
	static const t_itemid oggetti[] = { 501, 502, 503, 504, 505, 506, 601, 602, 645, 656, 657, 909, 914, 938, 984, 985,
		1010, 1011, 7135, 7136, 7137, 2301, 2501, 1201, 4001,
		1102, 1202, 2102, 2302, 2402, 2502, 2602 }; // equipaggiamenti con slot: a volte con carte dentro
	static const int32 classi[] = { 5, 10, 18, 4006, 4011, 4019 }; // Merchant, Blacksmith, Alchemist e i trans
	static uint32 prossimo = 2000000000u; // id dei negozi finti (lontani da quelli del database)
	static std::vector<std::shared_ptr<item_data>> carte; // tutte le carte, per riempire gli slot
	if (carte.empty())
		for (auto& [cid, c] : item_db)
			if (c->type == IT_CARD && c->equip != 0)
				carte.push_back(c);

	int32 fatti = 0;
	for (int32 k = 0; k < quanti && k < 1000; k++) {
		int16 m = static_cast<int16>(map_mapname2mapid(citta[rnd_value<size_t>(0, std::size(citta) - 1)]));
		if (m < 0)
			continue;
		map_data* md = map_getmapdata(m);
		int16 x = -1, y = -1;
		for (int32 t = 0; t < 100; t++) {
			int16 cx = static_cast<int16>(rnd_value<int32>(1, md->xs - 2)), cy = static_cast<int16>(rnd_value<int32>(1, md->ys - 2));
			if (cella_vietata(m, cx, cy) == nullptr) { // come i negozi veri: niente zone senza negozi, NPC vicini
				x = cx;
				y = cy;
				break;
			}
		}
		if (x < 0)
			continue;

		auto n = std::make_shared<s_negozio>();
		n->finto = true;
		n->id = prossimo++;
		n->nome = "Tester " + std::to_string(n->id - 2000000000u + 1);
		n->titolo = "Test shop " + std::to_string(n->id - 2000000000u + 1);
		n->m = m;
		n->mappa = md->name;
		n->x = x;
		n->y = y;
		n->dir = static_cast<uint8>(rnd_value<int32>(0, 7));
		n->vd = sd.vd;
		n->vd.look[LOOK_BASE] = classi[rnd_value<size_t>(0, std::size(classi) - 1)];
		n->vd.look[LOOK_WEAPON] = 0;
		n->vd.look[LOOK_SHIELD] = 0;
		n->vd.look[LOOK_HEAD_TOP] = n->vd.look[LOOK_HEAD_MID] = n->vd.look[LOOK_HEAD_BOTTOM] = 0;
		n->vd.look[LOOK_HAIR] = rnd_value<int32>(1, 20);
		n->vd.look[LOOK_HAIR_COLOR] = rnd_value<int32>(0, 8);
		n->vd.look[LOOK_CLOTHES_COLOR] = 0;
		n->vd.look[LOOK_ROBE] = 0;
		n->vd.sex = static_cast<char>(rnd_value<int32>(0, 1));
		n->scade = time(nullptr) + 7 * 24 * 3600;

		int32 righe = rnd_value<int32>(3, 12);
		for (int32 r = 0; r < righe; r++) {
			t_itemid nameid = oggetti[rnd_value<size_t>(0, std::size(oggetti) - 1)];
			std::shared_ptr<item_data> id = item_db.find(nameid);
			if (id == nullptr)
				continue;
			item it = {};
			it.nameid = nameid;
			it.identify = 1;
			it.amount = static_cast<int16>(itemdb_isstackable2(id.get()) ? rnd_value<int32>(1, 100) : 1);
			if (!itemdb_isstackable2(id.get()) && id->type != IT_CARD)
				it.refine = static_cast<char>(rnd_value<int32>(0, 7));
			// Slot: ognuno pieno a meta' delle volte, con una carta della posizione giusta (per provare il filtro Card)
			if ((id->type == IT_WEAPON || id->type == IT_ARMOR) && !carte.empty()) {
				for (int32 sl = 0; sl < id->slots && sl < MAX_SLOTS; sl++) {
					if (rnd_value<int32>(0, 1) == 0)
						continue;
					for (int32 t = 0; t < 30; t++) {
						auto& c = carte[rnd_value<size_t>(0, carte.size() - 1)];
						if (c->equip & id->equip) {
							it.card[sl] = c->nameid;
							break;
						}
					}
				}
			}
			// prezzo base come le vendite finte di @provavendite (anche il raffinamento: +35% per livello), cosi'
			// l'esagerato (5-8 volte) supera davvero la soglia dell'avviso (+300%) anche per gli oggetti raffinati
			uint32 base = static_cast<uint32>(std::max<uint32>(id->value_buy, 10) * (1.0 + 0.35 * it.refine));
			// Un oggetto su 10 a un prezzo esagerato (5-8 volte): per provare l'avviso della conferma d'acquisto (+300%).
			int32 per_cento = rnd_value<int32>(1, 10) == 1 ? rnd_value<int32>(500, 800) : rnd_value<int32>(50, 300);
			uint32 prezzo = static_cast<uint32>(static_cast<uint64>(base) * per_cento / 100);
			n->oggetti.push_back({ it, std::max<uint32>(prezzo, 1) });
		}
		if (n->oggetti.empty())
			continue;
		negozi[n->id] = n;
		if (spawna(*n)) {
			fatti++;
			avvisi_prezzo(*n); // anche i negozi finti: servono per provare gli avvisi
		} else
			negozi.erase(n->id);
	}
	return fatti;
}

// @provavendite <giorni>: vendite finte nello storico (pnt_mercato_vendite) per i `giorni` giorni prima di oggi, per
// provare la Price history, @pricecheck e l'avviso della conferma. Oggetti dei negozi finti di @provanegozi, prezzi
// intorno al prezzo di vendita all'NPC (piu' alti con il raffinamento), a volte con carte. Mai oggi (non si mostra).
// @provavendite 0 svuota TUTTO lo storico (anche le vendite vere): solo per il server di prova.
// Restituisce quante vendite ha scritto (o -1 se la tabella non c'e').
int32 prova_vendite(int32 giorni) {
	if (!vendite_ok)
		return -1;
	if (giorni <= 0) {
		if (Sql_Query(mmysql_handle, "TRUNCATE TABLE `pnt_mercato_vendite`") != SQL_SUCCESS) {
			Sql_ShowDebug(mmysql_handle);
			return -1;
		}
		return 0;
	}
	giorni = std::min(giorni, 30);
	static const t_itemid oggetti[] = { 501, 502, 503, 504, 505, 506, 601, 602, 645, 656, 657, 909, 914, 938, 984, 985,
		1010, 1011, 7135, 7136, 7137, 2301, 2501, 1201, 4001, 1102, 1202, 2102, 2302, 2402, 2502, 2602 };
	std::vector<std::shared_ptr<item_data>> carte;
	for (auto& [cid, c] : item_db)
		if (c->type == IT_CARD && c->equip != 0)
			carte.push_back(c);
	time_t fine = mezzanotte_oggi();
	int32 scritte = 0;
	for (int32 g = 1; g <= giorni; g++) {
		std::string valori;
		for (t_itemid nameid : oggetti) {
			std::shared_ptr<item_data> id = item_db.find(nameid);
			if (id == nullptr)
				continue;
			bool equip = id->type == IT_WEAPON || id->type == IT_ARMOR;
			bool raffinabile = equip && !id->flag.no_refine;
			// andamento: il prezzo sale e scende un po' da un giorno all'altro (onda + caso)
			double onda = 1.0 + 0.15 * sin((g + nameid % 7) * 0.9);
			int32 quante = rnd_value<int32>(0, equip ? 4 : 8);
			for (int32 v = 0; v < quante; v++) {
				int32 raff = raffinabile ? std::min(rnd_value<int32>(0, 4) + rnd_value<int32>(0, 3), 10) : 0;
				int32 n_carte = 0;
				if (equip && id->slots > 0 && !carte.empty() && rnd_value<int32>(1, 100) <= 25)
					n_carte = rnd_value<int32>(1, std::min<int32>(id->slots, MAX_SLOTS));
				double base = std::max<uint32>(id->value_buy, 10) * onda * (1.0 + 0.35 * raff) * (n_carte > 0 ? 4.0 : 1.0);
				uint32 prezzo = static_cast<uint32>(std::max(1.0, base * rnd_value<int32>(80, 125) / 100.0));
				int32 amount = itemdb_isstackable2(id.get()) ? rnd_value<int32>(1, 30) : 1;
				int64 quando = static_cast<int64>(fine) - static_cast<int64>(g) * 86400 + rnd_value<int32>(0, 86399);
				if (!valori.empty())
					valori += ",";
				valori += "(" + std::to_string(nameid) + "," + std::to_string(raff) + "," + std::to_string(n_carte) + "," +
					std::to_string(amount) + "," + std::to_string(prezzo) + "," + std::to_string(quando) + ")";
				scritte++;
			}
		}
		if (!valori.empty() && Sql_Query(mmysql_handle, "INSERT INTO `pnt_mercato_vendite` (`nameid`,`refine`,`carte`,`amount`,`prezzo`,`data`) VALUES %s",
			valori.c_str()) != SQL_SUCCESS) {
			Sql_ShowDebug(mmysql_handle);
			return -1;
		}
	}
	return scritte;
}

// Oggetti in vendita adesso (cloni e negozi normali), senza ripetizioni. acquisto = true: quelli che i buying
// store (cloni) vogliono comprare.
static std::vector<t_itemid> oggetti_in_vendita(bool acquisto = false) {
	std::vector<t_itemid> v;
	for (auto& [id, n] : negozi) {
		if (n->in_modifica || n->in_chiusura || n->npc_id == 0 || n->acquisto != acquisto)
			continue;
		if (acquisto && n->budget <= 0)
			continue;
		for (const s_oggetto& o : n->oggetti)
			if (o.it.amount > 0)
				v.push_back(o.it.nameid);
	}
	if (!acquisto) {
		DBIterator* iter = db_iterator(vending_getdb());
		for (map_session_data* pl = (map_session_data*)dbi_first(iter); dbi_exists(iter); pl = (map_session_data*)dbi_next(iter))
			for (int32 k = 0; k < pl->vend_num; k++)
				if (pl->vending[k].amount > 0 && pl->vending[k].index >= 0 && pl->vending[k].index < MAX_CART)
					v.push_back(pl->cart.u.items_cart[pl->vending[k].index].nameid);
		dbi_destroy(iter);
	}
	std::sort(v.begin(), v.end());
	v.erase(std::unique(v.begin(), v.end()), v.end());
	return v;
}

// Ricerca fatta dal server (nome parziale o id) con i risultati nella finestra del catalogo.
static void cerca_testo(map_session_data& sd, const std::string& testo) {
	std::vector<t_itemid> in_vendita = oggetti_in_vendita();
	std::vector<t_itemid> trovati = oggetti_per_testo(testo, &in_vendita);
	if (trovati.empty()) {
		if (oggetti_per_testo(testo).empty())
			messaggio(sd, "No item is called \"" + testo + "\". Write part of its name or its id.");
		else
			messaggio(sd, "Nobody is selling \"" + testo + "\" right now.");
		return;
	}
	const size_t MASSIMO_OGGETTI = 50;
	if (trovati.size() > MASSIMO_OGGETTI)
		trovati.resize(MASSIMO_OGGETTI);
	if (trovati.size() > 1) {
		std::string elenco;
		for (size_t k = 0; k < trovati.size() && k < 5; k++)
			elenco += (k > 0 ? ", " : "") + std::string(itemdb_ename(trovati[k]));
		if (trovati.size() > 5)
			elenco += " and " + std::to_string(trovati.size() - 5) + " more";
		messaggio(sd, "Items found: " + elenco + ".");
	}
	std::vector<PACKET_CZ_SEARCH_STORE_INFO_item> lista(trovati.size());
	for (size_t k = 0; k < trovati.size(); k++) {
		memset(&lista[k], 0, sizeof(lista[k]));
		lista[k].itemId = trovati[k];
	}
	searchstore_query(sd, SEARCHTYPE_VENDING, 0, 0, lista.data(), static_cast<uint32>(lista.size()), nullptr, 0);
}

struct s_filtri_dll;
static void apri_stato_dll(map_session_data& sd);
static void zeny_dll(map_session_data& sd);

// Oggetti che un buying store puo' comprare: flag BuyingStore dell'item_db (rAthena lo permette solo agli oggetti
// impilabili: niente equipaggiamenti) e scambiabili. La DLL li usa per i suggerimenti e la ricerca di "Sell to
// stores" (chiesto da Simone il 05/12/2026). A pezzi: un pacchetto per la DLL tiene al massimo 2000 byte.
static void comprabili_dll(map_session_data& sd) {
	static std::vector<t_itemid> lista;
	static size_t quanti_db = 0;
	if (lista.empty() || quanti_db != item_db.size()) { // rifatta dopo @reloaditemdb
		lista.clear();
		for (auto& [nameid, id] : item_db)
			if (id->flag.buyingstore && itemdb_cantrade_sub(id.get(), 0, 0))
				lista.push_back(nameid);
		quanti_db = item_db.size();
	}
	const size_t PER_PEZZO = 450;
	size_t pezzi = std::max<size_t>(1, (lista.size() + PER_PEZZO - 1) / PER_PEZZO);
	for (size_t p = 0; p < pezzi; p++) {
		size_t da = p * PER_PEZZO, n = std::min(PER_PEZZO, lista.size() - std::min(da, lista.size()));
		std::vector<uint8> buf(4 + 4 * n);
		buf[0] = static_cast<uint8>(p);
		buf[1] = p + 1 == pezzi ? 1 : 0;
		uint16 n16 = static_cast<uint16>(n);
		memcpy(&buf[2], &n16, 2);
		for (size_t k = 0; k < n; k++)
			memcpy(&buf[4 + 4 * k], &lista[da + k], 4);
		projectnt::dll::manda(sd, projectnt::dll::ZC_CAT_COMPRABILI, buf.data(), buf.size());
	}
}
static void cerca_dll(map_session_data& sd, bool acquisto, std::vector<t_itemid> ids, const s_filtri_dll* filtri = nullptr);

bool apri_catalogo(map_session_data& sd, const char* testo) {
	if (!attivo() || !battle_config.feature_search_stores) {
		messaggio(sd, "The market catalog is not available.");
		return false;
	}
	// Non pc_istrading: conta anche il dialogo con un NPC, e il catalogo si apre proprio da un NPC.
	if (sd.state.vending || sd.state.buyingstore || sd.state.prevend || sd.state.trading) {
		messaggio(sd, "You can't open the market catalog now.");
		return false;
	}
	std::string cosa = testo != nullptr ? testo : "";
	if (projectnt::dll::versione(sd) >= 3) { // 3: righe con il costo a distanza (una DLL vecchia usa il catalogo di Gravity)
		// Finestra della DLL: si apre la nostra; con un testo il server cerca subito (nomi del server).
		searchstore_close(sd);
		apri_stato_dll(sd);
		std::string t = cosa.substr(0, 60);
		std::vector<uint8> buf(1 + t.size());
		buf[0] = 0;
		memcpy(buf.data() + 1, t.data(), t.size());
		projectnt::dll::manda(sd, projectnt::dll::ZC_CAT_APRI, buf.data(), buf.size());
		zeny_dll(sd);
		comprabili_dll(sd);
		preferiti_dll(sd); // per le stelline (e la lista dei preferiti)
		if (!normalizza(cosa).empty()) {
			std::vector<t_itemid> in_vendita = oggetti_in_vendita();
			cerca_dll(sd, false, oggetti_per_testo(cosa, &in_vendita));
		}
		return true;
	}
	if (cosa.empty() || !sd.searchstore.open) {
		searchstore_close(sd); // se era gia' aperto si riapre con le ricerche piene
		searchstore_open(sd, static_cast<uint16>(ricerche_catalogo()), SEARCHSTORE_EFFECT_REMOTE, 0);
	}
	if (!normalizza(cosa).empty())
		cerca_testo(sd, cosa);
	return true;
}

// ---------------------------------------------------------------- catalogo della DLL (finestra nostra)
//
// Con la DLL (sd.pnt_dll) il catalogo e' una finestra disegnata dal client (tools/projectnt/dll/catalogo.cpp) al
// posto della ricerca universale di Gravity. La DLL trova gli oggetti per nome nella tabella del client e manda gli
// id; il server cerca nei cloni come sempre (cerca, ordine casuale) e manda le pagine con piu' informazioni:
// mappa, coordinate, ore rimaste, prezzo abituale (mediana per pezzo dei negozi aperti). Mai il prezzo piu' basso.
// Lo stato resta quello della ricerca di Gravity (sd.searchstore, effetto REMOTE): clic, mostra_lista e compra
// funzionano uguali ("Open shop" apre la finestra del Vending a distanza).

static const size_t DLL_RIGHE_PAGINA = 10;
static const size_t DLL_RISULTATI_MAX = 500;
static const size_t DLL_OGGETTI_MAX = 200; // id per ricerca
static const t_tick DLL_PAUSA = 1000;      // ms fra due ricerche

#pragma pack(push, 1)
struct s_dll_riga {
	uint32 npc_id, store_id, nameid;
	uint16 amount;
	uint32 price;
	uint8 refine, grade;
	uint32 card[4];
	uint32 abituale;  // mediana delle vendite (7 giorni fino a ieri, stesso raffinamento, senza carte); 0 con carte.
	                  // Non si mostra: serve solo all'avviso "+50%" della conferma d'acquisto (DLL).
	uint16 negozi;    // negozi che lo vendono (o comprano)
	char mappa[16];
	int16 x, y;
	uint16 minuti;    // minuti prima che il negozio chiuda
	char titolo[35];
	uint8 tipo;       // tipo dell'oggetto come lo vede il client (finestra delle informazioni di Gravity, tasto destro)
	uint32 posizione; // posizione dell'equipaggiamento (per il confronto con quello indossato)
	char nome[24];    // proprietario
	uint32 fee;       // costo a distanza da dove si trova il giocatore (0 sulla stessa mappa)
	uint8 qui;        // 1 = negozio sulla mappa del giocatore (si compra di persona)
	uint8 riserva[3];
};
#pragma pack(pop)
static_assert(sizeof(s_dll_riga) == 136, "riga del catalogo della DLL: 136 byte (uguale nella DLL)");

static void avviso_dll(map_session_data& sd, const std::string& testo) {
	projectnt::dll::manda(sd, projectnt::dll::ZC_CAT_AVVISO, testo.c_str(), std::min<size_t>(testo.size(), 200));
}

// Zeny del personaggio, accanto alla ricerca (all'apertura e a ogni pagina: dopo un acquisto cambiano).
// Dopo gli zeny: 1 se il personaggio e' in una citta' (mapflag town). Fuori citta' "Sell to stores" vende solo ai
// buying store della stessa mappa: la DLL spegne "Open" sugli altri (06/12/2026, Simone).
static void zeny_dll(map_session_data& sd) {
	uint8 d[5];
	int32 z = sd.status.zeny;
	memcpy(d, &z, 4);
	d[4] = map_getmapflag(sd.m, MF_TOWN) ? 1 : 0;
	projectnt::dll::manda(sd, projectnt::dll::ZC_CAT_ZENY, d, sizeof(d));
}

// Stato della ricerca come se il catalogo di Gravity fosse aperto (senza mandare la sua finestra).
static void apri_stato_dll(map_session_data& sd) {
	if (!sd.searchstore.open) {
		searchstore_clear(sd);
		sd.searchstore.open = true;
	}
	sd.searchstore.uses = 255;
	sd.searchstore.effect = SEARCHSTORE_EFFECT_REMOTE;
	sd.searchstore.mapid = 0;
}

static void manda_pagina_dll(map_session_data& sd, size_t pagina) {
	zeny_dll(sd);
	auto& items = sd.searchstore.items;
	bool acquisto = sd.searchstore.type == SEARCHTYPE_BUYING_STORE;
	size_t totale = items.size();
	size_t pagine = (totale + DLL_RIGHE_PAGINA - 1) / DLL_RIGHE_PAGINA;
	if (pagine == 0)
		pagina = 0;
	else if (pagina >= pagine)
		pagina = pagine - 1;
	std::vector<uint8> buf(8 + DLL_RIGHE_PAGINA * sizeof(s_dll_riga));
	buf[0] = acquisto ? 1 : 0;
	uint16 v16 = static_cast<uint16>(pagina);
	memcpy(&buf[1], &v16, 2);
	v16 = static_cast<uint16>(pagine);
	memcpy(&buf[3], &v16, 2);
	v16 = static_cast<uint16>(std::min<size_t>(totale, 65535));
	memcpy(&buf[5], &v16, 2);
	std::unordered_map<uint64, std::pair<uint32, uint16>> abituali; // (nameid << 8 | raffinamento) -> (mediana vendite, negozi)
	time_t ora = time(nullptr);
	uint8 n = 0;
	for (size_t k = pagina * DLL_RIGHE_PAGINA; k < totale && n < DLL_RIGHE_PAGINA; k++, n++) {
		const s_search_store_info_item& r = *items[k];
		s_dll_riga riga = {};
		riga.npc_id = r.account_id;
		riga.store_id = static_cast<uint32>(r.store_id);
		riga.nameid = r.nameid;
		riga.amount = r.amount;
		riga.price = r.price;
		riga.refine = r.refine;
		riga.grade = r.enchantgrade;
		for (int32 c = 0; c < MAX_SLOTS && c < 4; c++)
			riga.card[c] = r.card[c];
		bool con_carte = false;
		if (!itemdb_isspecial(r.card[0]))
			for (int32 c = 0; c < MAX_SLOTS; c++)
				con_carte = con_carte || r.card[c] != 0;
		uint8 raff = raffinabile(r.nameid) ? static_cast<uint8>(r.refine) : 255;
		uint64 chiave = (static_cast<uint64>(r.nameid) << 8) | raff;
		auto a = abituali.find(chiave);
		if (a == abituali.end()) {
			int32 quanti = 0;
			offerte(r.nameid, &quanti, acquisto, sd.status.account_id);
			a = abituali.emplace(chiave, std::make_pair(acquisto ? 0u : mediana_vendite(r.nameid, raff), static_cast<uint16>(quanti))).first;
		}
		riga.abituale = con_carte ? 0 : a->second.first;
		riga.negozi = a->second.second;
		safestrncpy(riga.titolo, r.store_name, sizeof(riga.titolo));
		if (std::shared_ptr<item_data> id = item_db.find(r.nameid); id != nullptr) {
			// come itemtype() di clif.cpp
			int32 t = id->type;
			if (t == IT_SHADOWGEAR)
				t = (id->equip & EQP_SHADOW_WEAPON) ? IT_WEAPON : IT_ARMOR;
			else if (t == IT_PETEGG)
				t = IT_ARMOR;
			riga.tipo = static_cast<uint8>(t);
			riga.posizione = static_cast<uint32>(pc_equippoint_sub(&sd, id.get()));
		}
		if (auto neg = negozio_da_npc(static_cast<int32>(r.account_id)); neg != nullptr) {
			safestrncpy(riga.mappa, neg->mappa.c_str(), sizeof(riga.mappa));
			riga.x = neg->x;
			riga.y = neg->y;
			riga.minuti = static_cast<uint16>(std::clamp<int64>((static_cast<int64>(neg->scade) - ora) / 60, 0, 65535));
			safestrncpy(riga.nome, neg->nome.c_str(), sizeof(riga.nome));
			riga.qui = sd.m == neg->m ? 1 : 0;
			riga.fee = static_cast<uint32>(projectnt::viaggi::costo(sd.m, neg->m));
		}
		memcpy(&buf[8 + n * sizeof(s_dll_riga)], &riga, sizeof(riga));
	}
	buf[7] = n;
	projectnt::dll::manda(sd, projectnt::dll::ZC_CAT_RISULTATI, buf.data(), 8 + n * sizeof(s_dll_riga));
}

// Filtri della vista Advanced. Dopo gli id di CZ_CAT_CERCA, se ci sono:
// <tipi>.B <raff. minimo>.B <raff. massimo>.B <prezzo minimo>.L <prezzo massimo>.L <solo il mio job>.B <n carte>.B <carta>.L * n
// [<tipi d'arma>.L <modo carte>.B <mappa>.16B]   (parte 2, facoltativa: bit = 1 << weapon_type, 0 = tutte;
// modo carte 0 tutto / 1 con carte / 2 senza carte; mappa "" = ovunque)
// [<solo questa mappa>.B]   (parte 3, facoltativa: 1 = "On this map", i negozi della mappa del personaggio)
// tipi: bit dei tipi (0 = tutti); raff. massimo 255 e prezzo massimo 0 = nessun limite; carte: almeno una di queste
// incastonata nell'equipaggiamento. Senza oggetti cercati ma con un filtro si cerca fra tutti gli oggetti in vendita.
// Tutti i filtri valgono prima del limite dei risultati (DLL_RISULTATI_MAX), non dopo.
enum : uint8 { F_ARMA = 1, F_ARMATURA = 2, F_COSTUME = 4, F_CARTA = 8, F_USABILE = 16, F_MUNIZIONI = 32, F_ALTRO = 64 };
static const size_t DLL_CARTE_MAX = 50;
static const size_t DLL_OGGETTI_FILTRI_MAX = 20000; // oggetti diversi in vendita guardati con i soli filtri

struct s_filtri_dll {
	uint8 tipi = 0;
	uint8 raff_min = 0, raff_max = 255;
	uint32 prezzo_min = 0, prezzo_max = 0;
	bool classe = false;
	std::vector<t_itemid> carte;
	uint32 armi = 0;
	uint8 modo_carte = 0;
	int16 mappa = -1;

	bool vuoti() const {
		return tipi == 0 && raff_min == 0 && raff_max == 255 && prezzo_min == 0 && prezzo_max == 0 && !classe && carte.empty() &&
			armi == 0 && modo_carte == 0 && mappa < 0;
	}
};

// Tipo dell'oggetto per i filtri (gli stessi della DLL: Weapon, Armor, Costume, Card, Usable, Ammo, Misc).
static uint8 tipo_dll(const item_data& id) {
	switch (id.type) {
		case IT_WEAPON:
			return F_ARMA;
		case IT_ARMOR:
		case IT_SHADOWGEAR:
		case IT_PETARMOR:
			return (id.equip & EQP_COSTUME) ? F_COSTUME : F_ARMATURA;
		case IT_CARD:
			return F_CARTA;
		case IT_HEALING:
		case IT_USABLE:
		case IT_DELAYCONSUME:
		case IT_CASH:
			return F_USABILE;
		case IT_AMMO:
			return F_MUNIZIONI;
		default:
			return F_ALTRO;
	}
}

// "Solo per la mia classe": equipaggiamenti che la classe (e il sesso) del personaggio puo' mettere. Stessa regola
// di pc_job_can_use_item (pc.cpp, static: non si puo' chiamare da qui). Gli altri oggetti passano sempre.
static bool per_la_classe(const map_session_data& sd, const item_data& id) {
	if (id.type != IT_WEAPON && id.type != IT_ARMOR && id.type != IT_SHADOWGEAR)
		return true;
	uint64 job = 1ULL << (sd.class_ & MAPID_FIRSTMASK);
	size_t i = (sd.class_ & JOBL_2_1) ? 1 : (sd.class_ & JOBL_2_2) ? 2 : 0;
	if ((id.class_base[i] & job) == 0)
		return false;
	return id.sex == SEX_BOTH || id.sex == sd.status.sex;
}

// Ricerca della DLL: offerte (o buying store) degli oggetti dati, in ordine casuale, poi la prima pagina.
static void cerca_dll(map_session_data& sd, bool acquisto, std::vector<t_itemid> ids, const s_filtri_dll* filtri) {
	static std::unordered_map<uint32, t_tick> ultima;
	t_tick ora = gettick();
	auto u = ultima.find(sd.status.char_id);
	if (u != ultima.end() && DIFF_TICK(ora, u->second) < DLL_PAUSA) {
		avviso_dll(sd, "You are searching too fast: wait a moment.");
		return;
	}
	ultima[sd.status.char_id] = ora;
	if (sd.state.vending || sd.state.buyingstore || sd.state.prevend || sd.state.trading) {
		avviso_dll(sd, "You can't search the market now.");
		return;
	}
	apri_stato_dll(sd);
	searchstore_clear(sd);
	sd.searchstore.type = acquisto ? SEARCHTYPE_BUYING_STORE : SEARCHTYPE_VENDING;
	bool con_filtri = filtri != nullptr && !filtri->vuoti();
	if (ids.empty() && con_filtri) // solo filtri: tutto quello che c'e' nei negozi
		ids = oggetti_in_vendita(acquisto);
	std::vector<PACKET_CZ_SEARCH_STORE_INFO_item> lista;
	for (t_itemid nameid : ids) {
		if (lista.size() >= (con_filtri ? DLL_OGGETTI_FILTRI_MAX : DLL_OGGETTI_MAX))
			break;
		std::shared_ptr<item_data> id = item_db.find(nameid);
		if (id == nullptr)
			continue;
		if (con_filtri && filtri->tipi != 0 && (tipo_dll(*id) & filtri->tipi) == 0)
			continue;
		if (con_filtri && filtri->classe && !per_la_classe(sd, *id))
			continue;
		if (con_filtri && filtri->armi != 0 && id->type == IT_WEAPON && id->subtype < 32 && (filtri->armi & (1u << id->subtype)) == 0)
			continue;
		PACKET_CZ_SEARCH_STORE_INFO_item it = {};
		it.itemId = nameid;
		lista.push_back(it);
	}
	std::vector<PACKET_CZ_SEARCH_STORE_INFO_item> carte;
	if (con_filtri)
		for (t_itemid c : filtri->carte) {
			PACKET_CZ_SEARCH_STORE_INFO_item it = {};
			it.itemId = c;
			carte.push_back(it);
		}
	if (!lista.empty()) {
		s_search_store_search s = {};
		s.search_sd = &sd;
		s.itemlist = lista.data();
		s.item_count = static_cast<uint32>(lista.size());
		if (con_filtri) {
			s.min_price = filtri->prezzo_min;
			s.max_price = filtri->prezzo_max;
			s.cardlist = carte.empty() ? nullptr : carte.data();
			s.card_count = static_cast<uint32>(carte.size());
		}
		s_cerca_extra ex;
		if (con_filtri) {
			ex.raff_min = filtri->raff_min;
			ex.raff_max = filtri->raff_max;
			ex.modo_carte = filtri->modo_carte;
			ex.mappa = filtri->mappa;
		}
		cerca(sd, s, acquisto, false, DLL_RISULTATI_MAX, &ex);
	}
	if (sd.searchstore.items.empty())
		avviso_dll(sd, con_filtri ? "Nothing matches these filters right now." :
			acquisto ? "Nobody is buying that right now." : "Nobody is selling that right now.");
	manda_pagina_dll(sd, 0);
}

// Price history: pezzi in vendita adesso (senza prezzo), vendite degli ultimi 7 o 30 giorni FINO A IERI con, per ogni giorno,
// prezzo medio (mediana per pezzo, come @pricecheck) e pezzi venduti. Mai il prezzo piu' basso (regola di Simone).
// Equipaggiamento raffinabile: solo quel raffinamento; mai i pezzi con carte (contati a parte, "con carte").
// -> <nameid>.L <giorni>.B <abituale>.L <negozi>.W <in vendita>.L <venduti>.L <vendite>.W <medio delle vendite>.L
//    <raffinamento>.B (255 = oggetto non raffinabile) <pezzi venduti con carte>.L
//    <n>.B (<prezzo medio>.L <pezzi>.L) * n   (dal giorno piu' vecchio a oggi; 0 0 = nessuna vendita quel giorno)
static void storia_dll(map_session_data& sd, t_itemid nameid, uint8 giorni, uint8 raff) {
	static std::unordered_map<uint32, t_tick> ultima;
	t_tick ora_tick = gettick();
	auto u = ultima.find(sd.status.char_id);
	if (u != ultima.end() && DIFF_TICK(ora_tick, u->second) < 200) { // tabella con indice (nameid, data): basta poco
		avviso_dll(sd, "Wait a moment and click again.");
		return;
	}
	ultima[sd.status.char_id] = ora_tick;
	std::shared_ptr<item_data> id = item_db.find(nameid);
	if (id == nullptr)
		return;
	giorni = giorni >= 30 ? 30 : 7;
	// Equipaggiamento raffinabile: storia di un raffinamento (0-10, predefinito +0); gli altri oggetti: tutto.
	bool raffinabile = (id->type == IT_WEAPON || id->type == IT_ARMOR) && !id->flag.no_refine;
	if (!raffinabile)
		raff = 255;
	else if (raff > 10)
		raff = 0;

	// Offerte di adesso dello stesso raffinamento e senza carte
	int32 negozi_con = 0;
	t_offerte adesso;
	for (auto& [nid, n] : negozi) {
		if (n->in_modifica || n->in_chiusura || n->npc_id == 0 || n->acquisto)
			continue;
		bool trovato = false;
		for (const s_oggetto& o : n->oggetti)
			if (o.it.amount > 0 && o.it.nameid == nameid && (raff == 255 || o.it.refine == raff) && carte_dentro(o.it) == 0) {
				adesso.push_back({ o.prezzo, o.it.amount });
				trovato = true;
			}
		if (trovato)
			negozi_con++;
	}
	int64 con_carte = 0; // pezzi venduti con carte, non contati
	std::vector<t_offerte> per_giorno(giorni);
	t_offerte tutte;
	int32 vendite = 0;
	time_t fine = mezzanotte_oggi(), inizio = fine - static_cast<time_t>(giorni) * 86400; // fino a ieri
	if (vendite_ok) {
		if (Sql_Query(mmysql_handle, "SELECT `prezzo`, `amount`, `data`, `refine`, `carte` FROM `pnt_mercato_vendite` WHERE `nameid` = %u AND `data` >= %" PRId64
			" AND `data` < %" PRId64, nameid, static_cast<int64>(inizio), static_cast<int64>(fine)) != SQL_SUCCESS)
			Sql_ShowDebug(mmysql_handle);
		else {
			char* d;
			while (Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
				Sql_GetData(mmysql_handle, 0, &d, nullptr);
				uint32 p = static_cast<uint32>(strtoul(d, nullptr, 10));
				Sql_GetData(mmysql_handle, 1, &d, nullptr);
				int64 q = strtoll(d, nullptr, 10);
				Sql_GetData(mmysql_handle, 2, &d, nullptr);
				int64 quando = strtoll(d, nullptr, 10);
				Sql_GetData(mmysql_handle, 3, &d, nullptr);
				int32 r = atoi(d);
				Sql_GetData(mmysql_handle, 4, &d, nullptr);
				int32 c = atoi(d);
				if (raff != 255 && r != raff)
					continue;
				if (c > 0) {
					con_carte += q;
					continue;
				}
				int64 k = std::clamp<int64>((quando - inizio) / 86400, 0, giorni - 1);
				per_giorno[k].push_back({ p, q });
				tutte.push_back({ p, q });
				vendite++;
			}
			Sql_FreeResult(mmysql_handle);
		}
	}

	std::vector<uint8> buf(31 + 8 * giorni);
	auto metti = [&](size_t o, const void* v, size_t l) { memcpy(&buf[o], v, l); };
	uint32 v32 = nameid;
	metti(0, &v32, 4);
	buf[4] = giorni;
	v32 = 0; // prezzo delle offerte di adesso: non si manda piu' (deciso da Simone il 05/12/2026)
	metti(5, &v32, 4);
	uint16 v16 = static_cast<uint16>(std::min<int32>(negozi_con, 65535));
	metti(9, &v16, 2);
	v32 = static_cast<uint32>(std::min<int64>(pezzi_di(adesso), UINT32_MAX));
	metti(11, &v32, 4);
	v32 = static_cast<uint32>(std::min<int64>(pezzi_di(tutte), UINT32_MAX));
	metti(15, &v32, 4);
	v16 = static_cast<uint16>(std::min<int32>(vendite, 65535));
	metti(19, &v16, 2);
	v32 = mediana(tutte);
	metti(21, &v32, 4);
	buf[25] = raffinabile ? raff : 255;
	v32 = static_cast<uint32>(std::min<int64>(con_carte, UINT32_MAX));
	metti(26, &v32, 4);
	buf[30] = giorni;
	for (uint8 k = 0; k < giorni; k++) {
		v32 = mediana(per_giorno[k]);
		metti(31 + 8 * k, &v32, 4);
		v32 = static_cast<uint32>(std::min<int64>(pezzi_di(per_giorno[k]), UINT32_MAX));
		metti(35 + 8 * k, &v32, 4);
	}
	projectnt::dll::manda(sd, projectnt::dll::ZC_CAT_STORIA, buf.data(), buf.size());
}

// ---------------------------------------------------------------- catalogo della DLL, parte B (05/12/2026)

// Preferiti: al massimo 20 per account, salvati nel database (pnt_mercato_preferiti). Un preferito e' un oggetto con un
// raffinamento (255 = non raffinabile). Per ognuno la DLL riceve le vendite (7 giorni fino a ieri, senza carte: mediana
// e pezzi) e quanti pezzi sono in vendita adesso (stesso raffinamento, senza carte). Mai il prezzo delle offerte.
static const size_t PREFERITI_MAX = 20;

static uint8 raff_preferito(t_itemid nameid, uint8 raff) {
	return raffinabile(nameid) ? std::min<uint8>(raff, 10) : 255;
}

static void preferiti_dll(map_session_data& sd) {
	using namespace projectnt::dll;
	struct s_pref { t_itemid nameid; uint8 raff; uint32 soglia; };
	std::vector<s_pref> lista;
	if (preferiti_ok) {
		if (Sql_Query(mmysql_handle, "SELECT `nameid`, `refine`, `soglia` FROM `pnt_mercato_preferiti` WHERE `account_id` = %u ORDER BY `aggiunto`, `nameid` LIMIT %d",
			sd.status.account_id, static_cast<int32>(PREFERITI_MAX)) != SQL_SUCCESS)
			Sql_ShowDebug(mmysql_handle);
		else {
			char* d;
			while (Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
				Sql_GetData(mmysql_handle, 0, &d, nullptr);
				t_itemid id = static_cast<t_itemid>(strtoul(d, nullptr, 10));
				Sql_GetData(mmysql_handle, 1, &d, nullptr);
				uint8 raff = static_cast<uint8>(atoi(d));
				Sql_GetData(mmysql_handle, 2, &d, nullptr);
				lista.push_back({ id, raff, static_cast<uint32>(strtoul(d, nullptr, 10)) });
			}
			Sql_FreeResult(mmysql_handle);
		}
	}
	std::vector<uint8> buf(1 + 23 * lista.size());
	buf[0] = static_cast<uint8>(lista.size());
	for (size_t k = 0; k < lista.size(); k++) {
		t_itemid nameid = lista[k].nameid;
		uint8 raff = lista[k].raff;
		int64 venduti = 0;
		uint32 med = mediana_vendite(nameid, raff, 7, &venduti);
		int64 in_vendita = 0;
		uint16 negozi_con = 0;
		for (auto& [nid, ng] : negozi) {
			if (ng->in_modifica || ng->in_chiusura || ng->npc_id == 0 || ng->acquisto)
				continue;
			bool trovato = false;
			for (const s_oggetto& o : ng->oggetti)
				if (o.it.amount > 0 && o.it.nameid == nameid && (raff == 255 || o.it.refine == raff) && carte_dentro(o.it) == 0) {
					in_vendita += o.it.amount;
					trovato = true;
				}
			if (trovato && negozi_con < UINT16_MAX)
				negozi_con++;
		}
		uint8* p = &buf[1 + 23 * k];
		uint32 v32 = nameid;
		memcpy(p, &v32, 4);
		p[4] = raff;
		memcpy(p + 5, &med, 4);
		v32 = static_cast<uint32>(std::min<int64>(venduti, UINT32_MAX));
		memcpy(p + 9, &v32, 4);
		v32 = static_cast<uint32>(std::min<int64>(in_vendita, UINT32_MAX));
		memcpy(p + 13, &v32, 4);
		memcpy(p + 17, &negozi_con, 2);
		memcpy(p + 19, &lista[k].soglia, 4);
	}
	manda(sd, ZC_CAT_PREFERITI, buf.data(), buf.size());
}

// Avviso di prezzo su un preferito (fase 3): soglia 0 = nessun avviso.
static const int32 AVVISI_MAX = 5;
static void preferito_soglia(map_session_data& sd, t_itemid nameid, uint8 raff, uint32 soglia) {
	if (!preferiti_ok) {
		avviso_dll(sd, "Favorites are not available right now.");
		return;
	}
	raff = raff_preferito(nameid, raff);
	soglia = std::min<uint32>(soglia, MAX_ZENY);
	if (soglia > 0) { // al massimo AVVISI_MAX avvisi per account (deciso da Simone il 05/12/2026)
		int32 altri = 0;
		if (Sql_Query(mmysql_handle, "SELECT COUNT(*) FROM `pnt_mercato_preferiti` WHERE `account_id` = %u AND `soglia` > 0 AND NOT (`nameid` = %u AND `refine` = %u)",
			sd.status.account_id, nameid, raff) == SQL_SUCCESS && Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
			char* d;
			Sql_GetData(mmysql_handle, 0, &d, nullptr);
			altri = atoi(d);
		}
		Sql_FreeResult(mmysql_handle);
		if (altri >= AVVISI_MAX) {
			avviso_dll(sd, "You can have up to " + std::to_string(AVVISI_MAX) + " price alerts: remove one first.");
			preferiti_dll(sd);
			return;
		}
	}
	if (Sql_Query(mmysql_handle, "UPDATE `pnt_mercato_preferiti` SET `soglia` = %u WHERE `account_id` = %u AND `nameid` = %u AND `refine` = %u",
		soglia, sd.status.account_id, nameid, raff) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
	preferiti_dll(sd);
}

// Avvisi di prezzo (fase 3, 05/12/2026): quando un negozio di vendita apre (o riparte dopo una modifica) con un
// oggetto a un prezzo uguale o piu' basso della soglia di un preferito, il padrone del preferito riceve una mail
// (oggetto, prezzo, negozio, posizione). Una mail per negozio e account con tutti gli oggetti trovati; mai per i
// propri negozi. La mail va al personaggio online dell'account, altrimenti a quello che ha giocato per ultimo.
// Contro lo spam (deciso da Simone il 05/12/2026, al posto della pausa di un'ora):
// - lo stesso negozio avvisa una volta sola per un preferito; dopo un Edit di nuovo solo se il prezzo e' sceso sotto
//   quello gia' segnalato (avvisi_negozio, in memoria, si svuota alla chiusura del negozio);
// - al massimo AVVISI_GIORNO mail di avviso al giorno per account (giorno del server, da mezzanotte).
static const int32 AVVISI_GIORNO = 20;
static std::unordered_map<uint32, std::pair<time_t, int32>> avvisi_oggi; // account -> (mezzanotte del giorno, mail mandate)

static void avvisi_prezzo(const s_negozio& n) {
	if (!preferiti_ok || n.acquisto || n.in_modifica || n.in_chiusura)
		return;
	std::string ids;
	std::unordered_set<t_itemid> visti;
	for (const s_oggetto& o : n.oggetti)
		if (o.it.amount > 0 && visti.insert(o.it.nameid).second)
			ids += (ids.empty() ? "" : ",") + std::to_string(o.it.nameid);
	if (ids.empty())
		return;
	if (Sql_Query(mmysql_handle, "SELECT `account_id`, `nameid`, `refine`, `soglia` FROM `pnt_mercato_preferiti` WHERE `soglia` > 0 AND `nameid` IN (%s) AND `account_id` <> %u",
		ids.c_str(), n.account_id) != SQL_SUCCESS) {
		Sql_ShowDebug(mmysql_handle);
		return;
	}
	struct s_riga { uint32 account_id; t_itemid nameid; uint8 raff; uint32 soglia; };
	std::vector<s_riga> righe;
	char* d;
	while (Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
		s_riga r;
		Sql_GetData(mmysql_handle, 0, &d, nullptr);
		r.account_id = static_cast<uint32>(strtoul(d, nullptr, 10));
		Sql_GetData(mmysql_handle, 1, &d, nullptr);
		r.nameid = static_cast<t_itemid>(strtoul(d, nullptr, 10));
		Sql_GetData(mmysql_handle, 2, &d, nullptr);
		r.raff = static_cast<uint8>(atoi(d));
		Sql_GetData(mmysql_handle, 3, &d, nullptr);
		r.soglia = static_cast<uint32>(strtoul(d, nullptr, 10));
		righe.push_back(r);
	}
	Sql_FreeResult(mmysql_handle);
	if (righe.empty())
		return;

	std::unordered_map<uint32, std::vector<std::string>> per_account; // account -> righe della mail
	std::unordered_map<uint32, std::vector<std::pair<uint64, uint32>>> da_segnare; // account -> (chiave, prezzo) da ricordare
	auto& gia = avvisi_negozio[n.id];
	std::unordered_map<uint32, std::string> primo;                    // account -> primo oggetto (titolo della mail)
	for (const s_riga& r : righe) {
		// l'offerta piu' bassa di quel preferito in questo negozio
		const s_oggetto* migliore = nullptr;
		for (const s_oggetto& o : n.oggetti)
			if (o.it.amount > 0 && o.it.nameid == r.nameid && (r.raff == 255 || o.it.refine == r.raff) && o.prezzo <= r.soglia &&
				(migliore == nullptr || o.prezzo < migliore->prezzo))
				migliore = &o;
		if (migliore == nullptr)
			continue;
		uint64 chiave = (static_cast<uint64>(r.account_id) << 32) | (static_cast<uint64>(r.nameid & 0xFFFFFF) << 8) | r.raff;
		auto m = gia.find(chiave);
		if (m != gia.end() && migliore->prezzo >= m->second)
			continue; // questo negozio l'ha gia' segnalato a questo prezzo (o meno)
		da_segnare[r.account_id].push_back({ chiave, migliore->prezzo });
		std::string nome = nome_oggetto(migliore->it);
		if (carte_dentro(migliore->it) > 0)
			nome += " (with cards)";
		per_account[r.account_id].push_back(nome + " for " + zeny_testo(migliore->prezzo) + " z (your alert: " + zeny_testo(r.soglia) + " z or less)");
		if (primo.find(r.account_id) == primo.end())
			primo[r.account_id] = nome;
	}
	std::string dove = "Shop \"" + n.titolo + "\" of " + n.nome + " in " + n.mappa + " (" + std::to_string(n.x) + ", " + std::to_string(n.y) + ").";
	time_t oggi = mezzanotte_oggi();
	for (auto& [account_id, testi] : per_account) {
		auto& [giorno, mandate] = avvisi_oggi[account_id];
		if (giorno != oggi) {
			giorno = oggi;
			mandate = 0;
		}
		if (mandate >= AVVISI_GIORNO)
			continue; // tetto di oggi raggiunto (non si segna niente: domani questo negozio puo' ancora avvisare)
		// Project NT Settings, scheda Market: "Price alert mails" On (0) / Off (1). Spente: niente mail e niente
		// segno, cosi' riaccendendole i negozi aperti adesso possono ancora avvisare.
		if (projectnt::impostazioni::leggi_account(account_id, "avvisi_mail", 0) != 0)
			continue;
		uint32 char_id = 0;
		map_session_data* sd = map_id2sd(account_id);
		if (sd != nullptr)
			char_id = sd->status.char_id;
		else if (Sql_Query(mmysql_handle, "SELECT `char_id` FROM `char` WHERE `account_id` = %u ORDER BY `last_login` DESC LIMIT 1", account_id) == SQL_SUCCESS) {
			if (Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
				Sql_GetData(mmysql_handle, 0, &d, nullptr);
				char_id = static_cast<uint32>(strtoul(d, nullptr, 10));
			}
			Sql_FreeResult(mmysql_handle);
		} else
			Sql_ShowDebug(mmysql_handle);
		if (char_id == 0)
			continue;
		std::string titolo = testi.size() == 1 ? "Price alert: " + primo[account_id] : "Price alert: " + std::to_string(testi.size()) + " items";
		std::string corpo; // la finestra delle mail non va a capo con \n: separatori
		for (const std::string& t : testi)
			corpo += t + " | ";
		corpo += dove + " | Open the Market Catalog (@market) to buy it.";
		if (mandate + 1 >= AVVISI_GIORNO)
			corpo += " | This is your last price alert mail for today (max " + std::to_string(AVVISI_GIORNO) + " a day).";
		if (!manda_mail(char_id, titolo, corpo, {}))
			continue;
		mandate++;
		for (auto& [chiave, prezzo] : da_segnare[account_id])
			gia[chiave] = prezzo;
		if (sd != nullptr)
			messaggio(*sd, titolo + " (" + testi.front() + "). Details in your mailbox.");
	}
}

static void preferito_cambia(map_session_data& sd, bool aggiungi, t_itemid nameid, uint8 raff) {
	if (!preferiti_ok) {
		avviso_dll(sd, "Favorites are not available right now.");
		return;
	}
	if (item_db.find(nameid) == nullptr)
		return;
	raff = raff_preferito(nameid, raff);
	if (aggiungi) {
		int32 quanti = 0;
		if (Sql_Query(mmysql_handle, "SELECT COUNT(*) FROM `pnt_mercato_preferiti` WHERE `account_id` = %u", sd.status.account_id) == SQL_SUCCESS &&
			Sql_NextRow(mmysql_handle) == SQL_SUCCESS) {
			char* d;
			Sql_GetData(mmysql_handle, 0, &d, nullptr);
			quanti = atoi(d);
		}
		Sql_FreeResult(mmysql_handle);
		if (quanti >= static_cast<int32>(PREFERITI_MAX))
			avviso_dll(sd, "You can have up to 20 favorites: remove one first.");
		else if (Sql_Query(mmysql_handle, "INSERT IGNORE INTO `pnt_mercato_preferiti` (`account_id`, `nameid`, `refine`, `aggiunto`) VALUES (%u, %u, %u, %" PRId64 ")",
			sd.status.account_id, nameid, raff, static_cast<int64>(time(nullptr))) != SQL_SUCCESS)
			Sql_ShowDebug(mmysql_handle);
	} else if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato_preferiti` WHERE `account_id` = %u AND `nameid` = %u AND `refine` = %u",
		sd.status.account_id, nameid, raff) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
	preferiti_dll(sd);
}

// My shops: i negozi dell'account (tutti i personaggi), uno per pacchetto ZC_CAT_MIEI:
// <indice>.B <totale>.B <id>.L <acquisto>.B <stato>.B <secondi rimasti>.L <budget>.L <mappa>.16B <x>.W <y>.W
// <personaggio>.24B <titolo>.40B <mio>.B <n>.B (<nameid>.L <raffinamento>.B <carte>.B <quantita'>.W <prezzo>.L) * n
// stato: 0 aperto, 1 in modifica, 2 in chiusura. mio: 1 se e' di questo personaggio (solo lui puo' modificarlo).
static void miei_dll(map_session_data& sd) {
	using namespace projectnt::dll;
	std::vector<std::shared_ptr<s_negozio>> miei;
	for (auto& [id, n] : negozi)
		if (n->account_id == sd.status.account_id && !n->finto)
			miei.push_back(n);
	std::sort(miei.begin(), miei.end(), [](const auto& a, const auto& b) { return a->id < b->id; });
	if (miei.empty()) {
		uint8 vuoto[2] = { 0, 0 };
		manda(sd, ZC_CAT_MIEI, vuoto, sizeof(vuoto));
		return;
	}
	size_t totale = std::min<size_t>(miei.size(), 50);
	time_t ora = time(nullptr);
	for (size_t k = 0; k < totale; k++) {
		const s_negozio& n = *miei[k];
		size_t righe = std::min<size_t>(n.oggetti.size(), 100);
		std::vector<uint8> buf(104 + 12 * righe);
		buf[0] = static_cast<uint8>(k);
		buf[1] = static_cast<uint8>(totale);
		memcpy(&buf[2], &n.id, 4);
		buf[6] = n.acquisto ? 1 : 0;
		buf[7] = n.in_chiusura ? 2 : n.in_modifica ? 1 : 0;
		uint32 v32 = static_cast<uint32>(std::max<int64>(0, static_cast<int64>(n.scade - ora)));
		memcpy(&buf[8], &v32, 4);
		v32 = static_cast<uint32>(std::min<int64>(std::max<int64>(n.budget, 0), UINT32_MAX));
		memcpy(&buf[12], &v32, 4);
		memcpy(&buf[16], n.mappa.c_str(), std::min<size_t>(n.mappa.size(), 15));
		memcpy(&buf[32], &n.x, 2);
		memcpy(&buf[34], &n.y, 2);
		memcpy(&buf[36], n.nome.c_str(), std::min<size_t>(n.nome.size(), 23));
		memcpy(&buf[60], n.titolo.c_str(), std::min<size_t>(n.titolo.size(), 39));
		// bit 0: e' il personaggio che l'ha aperto; bit 1: e' sulla mappa del negozio (Edit solo li', Simone 05/12/2026)
		buf[100] = (n.char_id == sd.status.char_id ? 1 : 0) | (sd.m == n.m ? 2 : 0);
		buf[101] = static_cast<uint8>(righe);
		for (size_t i = 0; i < righe; i++) {
			const s_oggetto& o = n.oggetti[i];
			uint8* p = &buf[102 + 12 * i];
			v32 = o.it.nameid;
			memcpy(p, &v32, 4);
			p[4] = static_cast<uint8>(o.it.refine);
			p[5] = carte_dentro(o.it) > 0 ? 1 : 0;
			uint16 q = static_cast<uint16>(std::max<int32>(0, o.it.amount));
			memcpy(p + 6, &q, 2);
			memcpy(p + 8, &o.prezzo, 4);
		}
		buf.resize(102 + 12 * righe);
		manda(sd, ZC_CAT_MIEI, buf.data(), buf.size());
	}
}

void catalogo_dll(map_session_data& sd, uint16 tipo, const uint8* dati, int32 n) {
	using namespace projectnt::dll;
	if (!attivo() || sd.state.active == 0)
		return;
	switch (tipo) {
		case CZ_CAT_CERCA: { // <scheda>.B <n>.B <id>.L * n [filtri, vedi s_filtri_dll]
			if (n < 2 || n < 2 + 4 * dati[1])
				return;
			std::vector<t_itemid> ids(dati[1]);
			for (size_t k = 0; k < ids.size(); k++)
				memcpy(&ids[k], dati + 2 + 4 * k, 4);
			int32 o = 2 + 4 * dati[1];
			if (n < o + 13) {
				cerca_dll(sd, dati[0] == 1, ids);
				break;
			}
			s_filtri_dll f;
			f.tipi = dati[o];
			f.raff_min = dati[o + 1];
			f.raff_max = dati[o + 2];
			memcpy(&f.prezzo_min, dati + o + 3, 4);
			memcpy(&f.prezzo_max, dati + o + 7, 4);
			f.classe = dati[o + 11] != 0;
			uint8 nc = dati[o + 12];
			for (int32 k = 0; k < nc && k < static_cast<int32>(DLL_CARTE_MAX) && o + 13 + 4 * (k + 1) <= n; k++) {
				t_itemid c;
				memcpy(&c, dati + o + 13 + 4 * k, 4);
				f.carte.push_back(c);
			}
			if (nc > 0 && f.carte.empty()) // carta cercata ma nessuna valida: niente risultati, non "tutte"
				f.carte.push_back(0);
			int32 o2 = o + 13 + 4 * nc;
			if (n >= o2 + 21) { // parte 2: tipi d'arma, carte/slot liberi, citta'
				memcpy(&f.armi, dati + o2, 4);
				f.modo_carte = dati[o2 + 4] <= 2 ? dati[o2 + 4] : 0;
				char mappa[MAP_NAME_LENGTH] = {};
				memcpy(mappa, dati + o2 + 5, std::min<size_t>(16, sizeof(mappa) - 1));
				if (mappa[0] != '\0') {
					f.mappa = static_cast<int16>(map_mapname2mapid(mappa));
					if (f.mappa < 0) {
						avviso_dll(sd, "Nobody has a shop there.");
						break;
					}
				}
			}
			if (n >= o2 + 22 && dati[o2 + 21] != 0) // parte 3 (06/12/2026): "On this map", solo i negozi della mappa dove si e'
				f.mappa = sd.m;
			if (ids.empty() && f.vuoti()) {
				avviso_dll(sd, "Write an item name or choose a filter.");
				break;
			}
			cerca_dll(sd, dati[0] == 1, ids, &f);
			break;
		}
		case CZ_CAT_STORIA: { // <nameid>.L <giorni>.B [<raffinamento>.B, 255 = predefinito]
			if (n < 5)
				return;
			t_itemid nameid;
			memcpy(&nameid, dati, 4);
			storia_dll(sd, nameid, dati[4], n >= 6 ? dati[5] : 255);
			break;
		}
		case CZ_CAT_PAGINA: { // <pagina>.W
			if (n < 2 || !sd.searchstore.open)
				return;
			uint16 p;
			memcpy(&p, dati, 2);
			manda_pagina_dll(sd, p);
			break;
		}
		case CZ_CAT_NEGOZIO: { // <npc_id>.L <store_id>.L <nameid>.L
			if (n < 12)
				return;
			uint32 npc_id, store_id, nameid;
			memcpy(&npc_id, dati, 4);
			memcpy(&store_id, dati + 4, 4);
			memcpy(&nameid, dati + 8, 4);
			auto neg = negozio_da_npc(static_cast<int32>(npc_id));
			bool ok = neg != nullptr && neg->id == store_id && !neg->in_modifica && !neg->in_chiusura &&
				std::any_of(neg->oggetti.begin(), neg->oggetti.end(), [nameid](const s_oggetto& o) { return o.it.amount > 0 && o.it.nameid == nameid; });
			if (!ok || !sd.searchstore.open || sd.searchstore.items.empty()) {
				avviso_dll(sd, "This offer is no longer available: search again.");
				return;
			}
			if (sd.state.vending || sd.state.buyingstore || sd.state.prevend || sd.state.trading) {
				avviso_dll(sd, "You can't open a shop now.");
				return;
			}
			sd.searchstore.effect = SEARCHSTORE_EFFECT_REMOTE;
			clic(sd, npc_id, static_cast<int32>(store_id), nameid);
			break;
		}
		case CZ_CAT_PREFERITI: { // <azione>.B [<nameid>.L <raffinamento>.B]
			static std::unordered_map<uint32, t_tick> ultima; // la lista fa una query per preferito: non troppo spesso
			t_tick ora_tick = gettick();
			auto u = ultima.find(sd.status.char_id);
			if (u != ultima.end() && DIFF_TICK(ora_tick, u->second) < 300) {
				avviso_dll(sd, "Wait a moment and click again.");
				return;
			}
			ultima[sd.status.char_id] = ora_tick;
			if (n < 1)
				return;
			if (dati[0] == 0) {
				preferiti_dll(sd);
			} else if ((dati[0] == 1 || dati[0] == 2) && n >= 6) {
				t_itemid id;
				memcpy(&id, dati + 1, 4);
				preferito_cambia(sd, dati[0] == 1, id, dati[5]);
			} else if (dati[0] == 3 && n >= 10) {
				t_itemid id;
				uint32 soglia;
				memcpy(&id, dati + 1, 4);
				memcpy(&soglia, dati + 6, 4);
				preferito_soglia(sd, id, dati[5], soglia);
			}
			break;
		}
		case CZ_CAT_APRI: // <scheda>.B <nameid>.L: pulsanti Who sells / Who buys (06/12/2026). Si apre come @market senza
		                  // testo (stessi controlli e messaggi); la scheda e l'oggetto li sceglie la DLL all'arrivo di ZC_CAT_APRI.
			apri_catalogo(sd, nullptr);
			break;
		case CZ_CAT_MIEI: { // <azione>.B [<id del negozio>.L]
			if (n < 1)
				return;
			if (dati[0] == 0) {
				miei_dll(sd);
				break;
			}
			if (n < 5)
				return;
			uint32 id;
			memcpy(&id, dati + 1, 4);
			auto it = negozi.find(id);
			if (it == negozi.end() || it->second->account_id != sd.status.account_id || it->second->finto) {
				avviso_dll(sd, "This shop is already closed.");
				miei_dll(sd);
				break;
			}
			std::shared_ptr<s_negozio> ng = it->second;
			if (ng->in_chiusura) {
				avviso_dll(sd, "This shop is already closing.");
				break;
			}
			if (dati[0] == 1) { // chiudi: da qualunque personaggio dell'account (oggetti e zeny vanno a chi l'ha aperto)
				ng->in_chiusura = true;
				add_timer(gettick() + 1, chiusura_rimandata, static_cast<int32>(ng->id), 0);
				avviso_dll(sd, "Closing the shop...");
			} else if (dati[0] == 2) { // modifica: solo il personaggio che l'ha aperto (gli oggetti tornano nel suo carrello)
				if (ng->acquisto)
					avviso_dll(sd, "Buying stores can't be edited: close it and open a new one.");
				else if (ng->char_id != sd.status.char_id)
					avviso_dll(sd, "Only " + ng->nome + " can edit this shop.");
				else if (sd.m != ng->m)
					avviso_dll(sd, "Go to the shop (" + ng->mappa + " " + std::to_string(ng->x) + ", " + std::to_string(ng->y) + ") to edit it.");
				else
					add_timer(gettick() + 1, modifica_rimandata, static_cast<int32>(ng->id), static_cast<intptr_t>(sd.status.char_id));
			}
			break;
		}
		case CZ_CAT_ABITUALI: { // <n>.B (<id>.L <raff>.B) * n -> <mezzanotte>.L <n>.B (<id>.L <raff>.B <mediana>.L) * n
			// La DLL le tiene fino alla prossima mezzanotte del server (le vendite contano fino a ieri) e chiede solo
			// gli oggetti che non conosce ancora.
			// la DLL li chiede quando si apre un negozio: per l'avviso "prezzo molto piu' alto del solito" della
			// conferma d'acquisto (la DLL non mostra mai il numero). Mediana delle vendite: 7 giorni fino a ieri.
			if (n < 1 || n < 1 + 5 * dati[0])
				return;
			uint8 quanti = std::min<uint8>(dati[0], 100);
			std::vector<uint8> buf(5 + 9 * quanti);
			uint32 fine = static_cast<uint32>(mezzanotte_oggi() + 86400);
			memcpy(&buf[0], &fine, 4);
			buf[4] = quanti;
			for (uint8 k = 0; k < quanti; k++) {
				t_itemid id;
				memcpy(&id, dati + 1 + 5 * k, 4);
				uint8 raff = dati[5 + 5 * k];
				uint32 med = mediana_vendite(id, raffinabile(id) ? raff : 255);
				memcpy(&buf[5 + 9 * k], &id, 4);
				buf[9 + 9 * k] = raff;
				memcpy(&buf[10 + 9 * k], &med, 4);
			}
			manda(sd, ZC_CAT_ABITUALI, buf.data(), buf.size());
			break;
		}
		case CZ_CAT_CONTA: { // <scheda>.B <n>.B <id>.L * n -> <scheda>.B <n>.B (<id>.L <negozi>.W <pezzi>.L) * n
			if (n < 2 || n < 2 + 4 * dati[1])
				return;
			bool acquisto = dati[0] == 1;
			uint8 quanti = std::min<uint8>(dati[1], 30);
			std::vector<uint8> buf(2 + 10 * quanti);
			buf[0] = dati[0];
			buf[1] = quanti;
			for (uint8 k = 0; k < quanti; k++) {
				t_itemid id;
				memcpy(&id, dati + 2 + 4 * k, 4);
				int32 negozi_con = 0;
				t_offerte v = offerte(id, &negozi_con, acquisto, sd.status.account_id);
				uint16 ng = static_cast<uint16>(negozi_con);
				uint32 pezzi = static_cast<uint32>(std::min<int64>(pezzi_di(v), UINT32_MAX));
				memcpy(&buf[2 + 10 * k], &id, 4);
				memcpy(&buf[6 + 10 * k], &ng, 2);
				memcpy(&buf[8 + 10 * k], &pezzi, 4);
			}
			manda(sd, ZC_CAT_CONTE, buf.data(), buf.size());
			break;
		}
		default:
			break;
	}
}

void ricerca_rifiutata(map_session_data& sd, int32 secondi) {
	if (secondi > 0)
		messaggio(sd, "You are searching too fast: wait " + std::to_string(secondi) + (secondi == 1 ? " second." : " seconds."));
	else
		messaggio(sd, "No searches left: open the catalog again (@market) to search more.");
}

int32 ricerche_catalogo() {
	return std::clamp(battle_config.projectnt_mercato_ricerche, 1, 255);
}

void prova_celle(map_session_data& sd, int32 da, int32 a) {
	if (a < da)
		std::swap(da, a);
	a = std::min(a, da + 59);
	std::string testo;
	for (int32 u = da, k = 0; u <= a; u++, k++) {
		int16 x = static_cast<int16>(sd.x + 1 + (k % 10) * 2), y = static_cast<int16>(sd.y + (k / 10) * 2);
		clif_pnt_cella(sd, ID_PROVA + k, x, y, u);
		if (k % 10 == 0) {
			if (!testo.empty()) {
				clif_displaymessage(sd.fd, testo.c_str());
				testo.clear();
			}
			testo = "Row " + std::to_string(k / 10 + 1) + " (y " + std::to_string(y) + "): ids " + std::to_string(u) + "-" + std::to_string(std::min(a, u + 9)) + ", one every 2 cells from x " + std::to_string(x);
		}
	}
	if (!testo.empty())
		clif_displaymessage(sd.fd, testo.c_str());
}

} // namespace projectnt::mercato
