// Project NT: mercato (negozi dei giocatori tenuti da un clone). Spiegazione in projectnt_mercato.hpp.

#include "projectnt_mercato.hpp"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <ctime>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "common/malloc.hpp"
#include "common/mmo.hpp"
#include "common/showmsg.hpp"
#include "common/socket.hpp"
#include "common/sql.hpp"
#include "common/strlib.hpp"
#include "common/timer.hpp"
#include "map/achievement.hpp"
#include "map/battle.hpp"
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
};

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
};

static std::unordered_map<uint32, std::shared_ptr<s_negozio>> negozi;   // id -> negozio
static std::unordered_map<int32, uint32> negozio_di_npc;                 // id dell'NPC clone -> id del negozio
static std::unordered_map<uint32, s_scelta> scelte;                      // char_id -> negozio da piazzare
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

static const char* TABELLA_OGGETTO =
	"`nameid` int(10) unsigned NOT NULL, `amount` int(11) NOT NULL, `refine` tinyint(3) unsigned NOT NULL DEFAULT 0,"
	"`attribute` tinyint(4) unsigned NOT NULL DEFAULT 0, `identify` tinyint(1) NOT NULL DEFAULT 1,"
	"`card0` int(10) unsigned NOT NULL DEFAULT 0, `card1` int(10) unsigned NOT NULL DEFAULT 0,"
	"`card2` int(10) unsigned NOT NULL DEFAULT 0, `card3` int(10) unsigned NOT NULL DEFAULT 0,"
	"`option_id0` smallint(5) NOT NULL DEFAULT 0, `option_val0` smallint(5) NOT NULL DEFAULT 0, `option_parm0` tinyint(3) NOT NULL DEFAULT 0,"
	"`option_id1` smallint(5) NOT NULL DEFAULT 0, `option_val1` smallint(5) NOT NULL DEFAULT 0, `option_parm1` tinyint(3) NOT NULL DEFAULT 0,"
	"`option_id2` smallint(5) NOT NULL DEFAULT 0, `option_val2` smallint(5) NOT NULL DEFAULT 0, `option_parm2` tinyint(3) NOT NULL DEFAULT 0,"
	"`option_id3` smallint(5) NOT NULL DEFAULT 0, `option_val3` smallint(5) NOT NULL DEFAULT 0, `option_parm3` tinyint(3) NOT NULL DEFAULT 0,"
	"`option_id4` smallint(5) NOT NULL DEFAULT 0, `option_val4` smallint(5) NOT NULL DEFAULT 0, `option_parm4` tinyint(3) NOT NULL DEFAULT 0,"
	"`expire_time` int(11) unsigned NOT NULL DEFAULT 0, `bound` tinyint(3) unsigned NOT NULL DEFAULT 0,"
	"`unique_id` bigint(20) unsigned NOT NULL DEFAULT 0, `enchantgrade` tinyint(3) unsigned NOT NULL DEFAULT 0";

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

static void crea_tabelle() {
	std::string q;
	q = "CREATE TABLE IF NOT EXISTS `pnt_mercato` ("
		"`id` int(11) unsigned NOT NULL AUTO_INCREMENT, `account_id` int(11) unsigned NOT NULL, `char_id` int(11) unsigned NOT NULL,"
		"`nome` varchar(30) NOT NULL, `titolo` varchar(80) NOT NULL, `map` varchar(20) NOT NULL,"
		"`x` smallint(5) NOT NULL, `y` smallint(5) NOT NULL, `dir` tinyint(3) NOT NULL DEFAULT 0,"
		"`aspetto` varchar(255) NOT NULL DEFAULT '', `scade` int(11) unsigned NOT NULL,"
		"PRIMARY KEY (`id`), KEY `account_id` (`account_id`)) ENGINE=InnoDB";
	if (Sql_QueryStr(mmysql_handle, q.c_str()) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
	q = std::string("CREATE TABLE IF NOT EXISTS `pnt_mercato_oggetti` (`negozio_id` int(11) unsigned NOT NULL, `slot` tinyint(3) unsigned NOT NULL,"
		"`prezzo` int(11) unsigned NOT NULL,") + TABELLA_OGGETTO + ", PRIMARY KEY (`negozio_id`,`slot`)) ENGINE=InnoDB";
	if (Sql_QueryStr(mmysql_handle, q.c_str()) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
	// Ultimo negozio chiuso di ogni personaggio (per riaprirlo in fretta con gli stessi prezzi).
	q = std::string("CREATE TABLE IF NOT EXISTS `pnt_mercato_ultimo` (`char_id` int(11) unsigned NOT NULL, `slot` tinyint(3) unsigned NOT NULL,"
		"`titolo` varchar(80) NOT NULL DEFAULT '', `prezzo` int(11) unsigned NOT NULL,") + TABELLA_OGGETTO + ", PRIMARY KEY (`char_id`,`slot`)) ENGINE=InnoDB";
	if (Sql_QueryStr(mmysql_handle, q.c_str()) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
	// Zeny delle vendite per account offline: vanno in banca al prossimo login.
	q = "CREATE TABLE IF NOT EXISTS `pnt_mercato_accrediti` (`id` int(11) unsigned NOT NULL AUTO_INCREMENT,"
		"`account_id` int(11) unsigned NOT NULL, `zeny` bigint(20) NOT NULL, PRIMARY KEY (`id`), KEY `account_id` (`account_id`)) ENGINE=InnoDB";
	if (Sql_QueryStr(mmysql_handle, q.c_str()) != SQL_SUCCESS)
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

// ---------------------------------------------------------------- mail e banca

// Manda una o piu' mail (al massimo MAIL_MAX_ITEM oggetti per mail).
static void manda_mail(uint32 char_id, const std::string& titolo, const std::string& testo, const std::vector<item>& oggetti, int32 zeny = 0) {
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
}

// Mette zeny nella banca di un giocatore online; quello che non ci sta arriva per mail.
static void versa_in_banca(map_session_data& sd, int64 zeny) {
	int64 spazio = static_cast<int64>(MAX_BANK_ZENY) - sd.bank_vault;
	int64 in_banca = std::max<int64>(0, std::min(zeny, spazio));
	if (in_banca > 0) {
		sd.bank_vault += static_cast<int32>(in_banca);
		pc_setreg2(&sd, BANK_VAULT_VAR, sd.bank_vault);
		log_zeny(sd, LOG_TYPE_BANK, sd.status.char_id, static_cast<int32>(in_banca));
		chrif_save(&sd, CSAVE_NORMAL);
	}
	int64 resto = zeny - in_banca;
	while (resto > 0) {
		int32 parte = static_cast<int32>(std::min<int64>(resto, MAX_ZENY));
		manda_mail(sd.status.char_id, "Bank full", "Your bank is full: the zeny of your shop sales are attached.", {}, parte);
		resto -= parte;
	}
}

static void accredita(uint32 account_id, int64 zeny) {
	if (zeny <= 0)
		return;
	map_session_data* sd = map_id2sd(account_id);
	if (sd != nullptr && sd->vars_ok) {
		versa_in_banca(*sd, zeny);
		return;
	}
	if (Sql_Query(mmysql_handle, "INSERT INTO `pnt_mercato_accrediti` (`account_id`, `zeny`) VALUES (%u, %" PRId64 ")", account_id, zeny) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
}

void accrediti_login(map_session_data& sd) {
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
	unit_refresh(nd);
	clif_pnt_insegna(*nd, n.titolo.c_str(), AREA, nullptr);
	n.npc_id = nd->id;
	negozio_di_npc[nd->id] = n.id;
	return true;
}

static void togli_clone(s_negozio& n) {
	if (n.npc_id == 0)
		return;
	negozio_di_npc.erase(n.npc_id);
	npc_data* nd = map_id2nd(n.npc_id);
	n.npc_id = 0;
	if (nd != nullptr) {
		clif_closevendingboard(*nd, AREA, nullptr);
		npc_unload(nd, true);
	}
}

void mostra_insegna(map_session_data& sd, npc_data& nd) {
	auto n = negozio_da_npc(nd.id);
	if (n != nullptr)
		clif_pnt_insegna(nd, n->titolo.c_str(), SELF, &sd);
}

// Chiude un negozio: toglie il clone, rimanda per mail gli oggetti rimasti, li ricorda per la prossima apertura.
static void chiudi(std::shared_ptr<s_negozio> n, const std::string& motivo) {
	togli_clone(*n);

	std::vector<item> resto;
	std::vector<uint32> prezzi;
	for (const s_oggetto& o : n->oggetti) {
		if (o.it.amount > 0) {
			resto.push_back(o.it);
			prezzi.push_back(o.prezzo);
		}
	}

	if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato_ultimo` WHERE `char_id` = %u", n->char_id) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);
	if (!resto.empty()) {
		char titolo_sql[MESSAGE_SIZE * 2 + 1];
		Sql_EscapeString(mmysql_handle, titolo_sql, n->titolo.c_str());
		std::string q = std::string("INSERT INTO `pnt_mercato_ultimo` (`char_id`,`slot`,`titolo`,`prezzo`,") + COLONNE_OGGETTO + ") VALUES ";
		for (size_t i = 0; i < resto.size(); i++) {
			if (i > 0)
				q += ",";
			q += "(" + std::to_string(n->char_id) + "," + std::to_string(i) + ",'" + titolo_sql + "'," + std::to_string(prezzi[i]) + "," + valori_oggetto(resto[i]) + ")";
		}
		if (Sql_QueryStr(mmysql_handle, q.c_str()) != SQL_SUCCESS)
			Sql_ShowDebug(mmysql_handle);
		manda_mail(n->char_id, "Shop closed", "Your shop \"" + n->titolo + "\" closed (" + motivo + "). The unsold items are attached.", resto);
	}

	if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato_oggetti` WHERE `negozio_id` = %u", n->id) != SQL_SUCCESS ||
		Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato` WHERE `id` = %u", n->id) != SQL_SUCCESS)
		Sql_ShowDebug(mmysql_handle);

	map_session_data* sd = map_charid2sd(n->char_id);
	if (sd != nullptr)
		messaggio(*sd, "Your shop closed (" + motivo + ")." + (resto.empty() ? std::string() : " The unsold items were sent to your mailbox."));

	negozi.erase(n->id);
}

static TIMER_FUNC(scadenze) {
	time_t ora = time(nullptr);
	std::vector<std::shared_ptr<s_negozio>> finiti;
	for (auto& [id, n] : negozi)
		if (n->scade <= ora && !n->in_chiusura)
			finiti.push_back(n);
	for (auto& n : finiti)
		chiudi(n, "time is up");
	return 0;
}

// Chiusura chiesta dal clone stesso (script): si fa subito dopo, non mentre il suo script e' ancora in corso.
static TIMER_FUNC(chiusura_rimandata) {
	auto it = negozi.find(static_cast<uint32>(id));
	if (it != negozi.end())
		chiudi(it->second, "closed by you");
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
		timer_scadenze = add_timer_interval(gettick() + 30000, scadenze, 0, 0, 30000);
	}
	crea_tabelle();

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

	// Cloni sulla mappa (i negozi su mappe che non esistono piu' si chiudono e rimandano gli oggetti).
	std::vector<std::shared_ptr<s_negozio>> senza_mappa;
	for (auto& n : letti) {
		n->m = static_cast<int16>(map_mapname2mapid(n->mappa.c_str()));
		if (n->m < 0)
			senza_mappa.push_back(n);
		else
			spawna(*n);
	}
	for (auto& n : senza_mappa)
		chiudi(n, "the map is closed");

	ShowStatus("Mercato: caricati '" CL_WHITE "%d" CL_RESET "' negozi con '" CL_WHITE "%d" CL_RESET "' oggetti.\n", static_cast<int32>(letti.size()), n_oggetti);
}

void dopo_reload() {
	negozio_di_npc.clear();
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

static int32 negozi_aperti(uint32 account_id) {
	int32 c = 0;
	for (auto& [id, n] : negozi)
		if (n->account_id == account_id)
			c++;
	return c;
}

bool puo_aprire(map_session_data& sd) {
	int32 permessi = negozi_permessi(sd);
	if (negozi_aperti(sd.status.account_id) >= permessi) {
		messaggio(sd, permessi == 1 ? "You already have an open shop on this account." :
			"You already have " + std::to_string(permessi) + " open shops on this account.");
		return false;
	}
	return true;
}

// Perche' una cella non va bene per un negozio (nullptr = va bene).
static const char* cella_no(map_session_data& sd, int16 x, int16 y) {
	int16 m = sd.m;
	if (x < 0 || y < 0 || x >= map_getmapdata(m)->xs || y >= map_getmapdata(m)->ys || !map_getcell(m, x, y, CELL_CHKPASS))
		return "You can't open a shop on that cell.";
	if (distance_xy(sd.x, sd.y, x, y) > battle_config.projectnt_mercato_raggio + 1)
		return "That cell is too far away.";
	if (map_getcell(m, x, y, CELL_CHKNOVENDING) || map_getcell(m, x, y, CELL_CHKNPC))
		return "You can't open a shop on that cell.";
	int32 d = battle_config.min_npc_vendchat_distance;
	if (d > 0 && map_foreachinallarea(npc_isnear_sub, m, x - d, y - d, x + d, y + d, BL_NPC, 0) > 0)
		return "Too close to another shop or to an NPC.";
	return nullptr;
}

static void togli_celle(map_session_data& sd, s_scelta& s) {
	for (int32 i = 0; i < s.celle; i++)
		clif_pnt_togli_cella(sd, ID_CELLE + i);
	s.celle = 0;
}

static void mostra_celle(map_session_data& sd, s_scelta& s) {
	togli_celle(sd, s);
	int32 si = battle_config.projectnt_mercato_cella_si, no = battle_config.projectnt_mercato_cella_no;
	if (si == 0 && no == 0)
		return;
	int32 r = battle_config.projectnt_mercato_raggio;
	for (int32 dy = -r; dy <= r; dy++) {
		for (int32 dx = -r; dx <= r; dx++) {
			int16 x = static_cast<int16>(sd.x + dx), y = static_cast<int16>(sd.y + dy);
			if (x < 0 || y < 0 || x >= map_getmapdata(sd.m)->xs || y >= map_getmapdata(sd.m)->ys || !map_getcell(sd.m, x, y, CELL_CHKPASS))
				continue;
			int32 unit = cella_no(sd, x, y) == nullptr ? si : no;
			if (unit != 0)
				clif_pnt_cella(sd, ID_CELLE + s.celle++, x, y, unit);
		}
	}
}

int8 apri_vendita(map_session_data& sd, const char* titolo, const uint8* data, int32 count) {
	auto fallisci = [&](int8 codice) -> int8 {
		clif_skill_fail(sd, MC_VENDING);
		sd.state.prevend = 0;
		sd.state.workinprogress = WIP_DISABLE_NONE;
		clif_openvending_ack(sd, OPENSTORE2_FAILED);
		return codice;
	};

	if (pc_isdead(&sd) || !sd.state.prevend || pc_istrading(&sd))
		return 1;
	int32 lv = pc_checkskill(&sd, MC_VENDING);
	if (lv <= 0 || !pc_iscarton(&sd))
		return fallisci(2);
	if (count < 1 || count > MAX_VENDING || count > 2 + lv)
		return fallisci(3);
	if (!puo_aprire(sd))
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

	auto vecchia = scelte.find(sd.status.char_id);
	if (vecchia != scelte.end())
		togli_celle(sd, vecchia->second);
	scelte[sd.status.char_id] = s;
	mostra_celle(sd, scelte[sd.status.char_id]);
	clif_pnt_scegli_cella(sd, MC_VENDING, static_cast<uint16>(lv), static_cast<int16>(battle_config.projectnt_mercato_raggio));
	messaggio(sd, "Click the cell where you want your shop (right click to cancel, then use Vending again).");
	return 0;
}

bool scegli_cella(map_session_data& sd, uint16 skill_id, int16 x, int16 y) {
	if (skill_id != MC_VENDING || !attivo())
		return false;
	auto it = scelte.find(sd.status.char_id);
	if (it == scelte.end())
		return true; // nessun negozio da piazzare: si ignora
	s_scelta& s = it->second;

	const char* perche = cella_no(sd, x, y);
	if (perche == nullptr && map_getmapflag(sd.m, MF_NOVENDING))
		perche = msg_txt(&sd, 276); // You can't open a shop on this map
	if (perche == nullptr && (pc_isdead(&sd) || pc_istrading(&sd) || !pc_iscarton(&sd)))
		perche = "You can't open a shop now.";
	if (perche != nullptr) {
		messaggio(sd, perche);
		mostra_celle(sd, s);
		clif_pnt_scegli_cella(sd, MC_VENDING, s.skill_lv, static_cast<int16>(battle_config.projectnt_mercato_raggio));
		return true;
	}

	togli_celle(sd, s);
	s_scelta scelta = s;
	scelte.erase(it);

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
	std::string q = std::string("INSERT INTO `pnt_mercato_oggetti` (`negozio_id`,`slot`,`prezzo`,") + COLONNE_OGGETTO + ") VALUES ";
	for (size_t i = 0; i < scelta.righe.size(); i++) {
		const auto& r = scelta.righe[i];
		item it_negozio = sd.cart.u.items_cart[r.idx];
		it_negozio.amount = r.amount;
		it_negozio.id = 0;
		it_negozio.equip = 0;
		it_negozio.equipSwitch = 0;
		it_negozio.favorite = 0;
		n->oggetti.push_back({ it_negozio, r.prezzo });
		if (i > 0)
			q += ",";
		q += "(" + std::to_string(n->id) + "," + std::to_string(i) + "," + std::to_string(r.prezzo) + "," + valori_oggetto(it_negozio) + ")";
	}
	if (Sql_QueryStr(mmysql_handle, q.c_str()) != SQL_SUCCESS) {
		Sql_ShowDebug(mmysql_handle);
		if (Sql_Query(mmysql_handle, "DELETE FROM `pnt_mercato` WHERE `id` = %u", n->id) != SQL_SUCCESS)
			Sql_ShowDebug(mmysql_handle);
		messaggio(sd, "The shop could not be opened (database error).");
		return true;
	}
	for (const auto& r : scelta.righe)
		pc_cart_delitem(&sd, r.idx, r.amount, 0, LOG_TYPE_VENDING);
	chrif_save(&sd, CSAVE_INVENTORY | CSAVE_CART);

	negozi[n->id] = n;
	spawna(*n);

	int32 ore = battle_config.projectnt_mercato_durata / 60, minuti = battle_config.projectnt_mercato_durata % 60;
	std::string durata = ore > 0 ? std::to_string(ore) + (ore == 1 ? " hour" : " hours") : "";
	if (minuti > 0)
		durata += (durata.empty() ? "" : " ") + std::to_string(minuti) + " min";
	messaggio(sd, "Your shop is open and will stay open for " + durata + ". Sales go to your bank.");
	return true;
}

// ---------------------------------------------------------------- vendita

bool lista(map_session_data& sd, int32 id) {
	auto n = negozio_da_npc(id);
	if (n == nullptr)
		return false;
	npc_data* nd = map_id2nd(id);
	if (!searchstore_queryremote(sd, id) && (nd == nullptr || sd.m != nd->m || !check_distance_bl(&sd, nd, AREA_SIZE)))
		return true;
	if (!pc_can_give_items(&sd)) {
		clif_displaymessage(sd.fd, msg_txt(&sd, 246)); // Your GM level doesn't authorize you to perform this action.
		return true;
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
	return true;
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
	if (n->in_chiusura)
		return true;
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
		if (totale > sd.status.zeny || totale > MAX_ZENY) {
			clif_buyvending(sd, slot, amount, PURCHASEMC_NO_ZENY);
			return true;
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

	std::string righe;
	for (int32 i = 0; i < count; i++) {
		int16 amount = static_cast<int16>(*(uint16*)(data + 4 * i + 0));
		int16 slot = static_cast<int16>(*(uint16*)(data + 4 * i + 2)) - 2;
		s_oggetto& o = n->oggetti[slot];
		item it = o.it;
		pc_additem(&sd, &it, amount, LOG_TYPE_VENDING);
		o.it.amount -= amount;
		salva_quantita(*n, slot);
		righe += std::to_string(amount) + " x " + nome_oggetto(o.it) + " (" + zeny_testo(static_cast<int64>(o.prezzo) * amount) + "z)\n";
	}
	chrif_save(&sd, CSAVE_INVENTORY);

	int64 t = tassa(totale), netto = totale - t;
	accredita(n->account_id, netto);

	std::string testo = std::string(sd.status.name) + " bought from your shop:\n" + righe + "Total: " + zeny_testo(totale) + " zeny";
	if (t > 0)
		testo += ", tax " + zeny_testo(t) + " zeny";
	testo += ".\n" + zeny_testo(netto) + " zeny went to your bank.";
	manda_mail(n->char_id, "Item sold", testo, {});

	map_session_data* proprietario = map_charid2sd(n->char_id);
	if (proprietario != nullptr)
		messaggio(*proprietario, "Shop: " + std::string(sd.status.name) + " paid " + zeny_testo(totale) + " zeny (" + zeny_testo(netto) + " to your bank).");

	bool vuoto = std::none_of(n->oggetti.begin(), n->oggetti.end(), [](const s_oggetto& o) { return o.it.amount > 0; });
	if (vuoto)
		chiudi(n, "everything was sold");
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
