// Project NT: un solo tiro per copia, dal livello attuale a quello scelto.
// L'NPC e la finestra usano lo stesso preventivo. Nessun dato economico arriva dal client.
#include "projectnt_multi_refiner.hpp"
#include "projectnt_raffina_esito.hpp"
#include "projectnt_raffina.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
#include <tuple>
#include <vector>

#include "common/random.hpp"
#include "map/achievement.hpp"
#include "map/battle.hpp"
#include "map/clif.hpp"
#include "map/itemdb.hpp"
#include "map/log.hpp"
#include "map/npc.hpp"
#include "map/pc.hpp"
#include "map/script.hpp"
#include "map/status.hpp"
#include "projectnt_dll.hpp"

namespace projectnt::raffina {

using std::to_string;
static const char* CAMBIATO = "Inventory or rates changed. Talk to the refiner again.";
using rete::SCADUTO;
static_assert(REFINE_COST_NORMAL == 0);

struct Copia {
	int32 indice;
	item oggetto;
	bool operator==(const Copia& altra) const {
		return indice == altra.indice && memcmp(&oggetto, &altra.oggetto, sizeof(item)) == 0;
	}
};

struct Riga {
	Copia prima;
	std::vector<Copia> altre;
	int32 numero = 1;
	int32 massimo = 0;
};

struct Scelta {
	int32 riga, livello;
	bool tutte;
	uint16 posizione = 0;
};

struct Preventivo {
	Scelta scelta = {};
	std::vector<Copia> copie;
	double probabilita = 0; // tutte le copie partono dallo stesso livello
	// Stesso oggetto e tipo di costo per tutte le copie. Conserva anche le soglie dei singoli livelli.
	Consumo massimo;
	Passi passi = {};
	int32 speciali = 0;
	bool scaduto = false;
	bool garantito = true, con_carte = false, manca_materiale = false;
	int32 compatibili = 0;
	// I prelievi si ricalcolano alla conferma, anche se il materiale ha cambiato posto.
	std::vector<std::pair<int32, int32>> prelievi;
	std::string errore;

	bool richiede_consenso() const {
		return con_carte && !garantito;
	}
};

struct Sessione {
	int32 npc;
	uint32 id = 0, codice = 0; // id zero per il dialogo senza DLL
	bool attende_ritorno = false;
	std::optional<Copia> riuscita; // Solo per il primo aggiornamento dopo una riuscita singola.
	std::vector<Riga> righe;
	Preventivo preventivo;
	std::unique_ptr<Preventivo> singola; // Solo per la scelta fra i due preventivi dell'NPC.
};

// La sessione può sopravvivere a Esc. Non estendere il timeout di altri dialoghi dello stesso NPC.
bool dialogo_attivo(const map_session_data& sd) {
	const auto& s = sd.pnt_raffina;
	return s && !s->id && s->npc == sd.npc_id && sd.st && sd.st->script &&
	       sd.st->script == strdb_get(script_get_userfunc_db(), "F_PNT_MultiRefiner");
}

// Solo @refineui2 apre senza NPC. Le sessioni del fabbro restano legate alla sua posizione.
static bool sessione_valida(map_session_data& sd, int32 npc) {
	return sd.state.active && !pc_isdead(&sd) && !pc_cant_act2(&sd) && !sd.state.mail_writing && !sd.chatID &&
	       (!sd.npc_id || sd.npc_id == npc) && (!npc || npc_checknear(&sd, map_id2nd(npc)) != nullptr);
}

static const Riga* cerca(map_session_data& sd, int32 indice) {
	auto& s = sd.pnt_raffina;
	if (!s || indice < 0 || indice >= s->righe.size() || !sessione_valida(sd, s->npc))
		return nullptr;
	return &s->righe[indice];
}

static bool disponibile(const map_session_data& sd, int32 i) {
	const item& it = sd.inventory.u.items_inventory[i];
	return it.nameid && sd.inventory_data[i] && it.amount == 1 && it.identify && !it.equip && !it.equipSwitch &&
	       !it.attribute && !it.expire_time && it.refine >= 0 && it.refine < MAX_REFINE;
}

// La chiave della tabella e' il livello di partenza. findLevelInfo controlla anche tipo, livello e no_refine.
static const s_refine_cost* passo(const item_data& dati, item& prova) {
	auto info = refine_db.findLevelInfo(dati, prova);
	if (!info)
		return nullptr;
	auto it = info->costs.find(REFINE_COST_NORMAL);
	return it == info->costs.end() ? nullptr : it->second.get();
}

static bool identiche(item a, item b) {
	// item e' packed (mmo.hpp). A parita' di carte, opzioni, vincoli, preferito ecc. cambia solo l'identita'.
	a.id = b.id = 0;
	a.unique_id = b.unique_id = 0;
	return memcmp(&a, &b, sizeof(item)) == 0;
}

// Anche i dati di creazione negli slot delle carte indicano un oggetto speciale.
static uint8_t caratteristiche(const item& it) {
	uint8_t flags = 0;
	for (auto carta : it.card)
		if (carta)
			flags |= rete::Speciale;
	if (it.favorite)
		flags |= rete::Preferito;
	if (it.bound)
		flags |= rete::Vincolato;
	for (const auto& op : it.option)
		if (op.id)
			flags |= rete::ConOpzioni;
	if (it.enchantgrade)
		flags |= rete::ConGrado;
	return flags;
}

static bool speciale(const item& it) {
	return caratteristiche(it) != 0;
}

static std::vector<Riga> inventario(map_session_data& sd, const std::optional<Copia>& riuscita = {}) {
	std::vector<Riga> righe;
	for (int32 i = 0; i < MAX_INVENTORY; ++i) {
		if (!disponibile(sd, i))
			continue;
		const item& it = sd.inventory.u.items_inventory[i];
		// Se lo slot e' stato riutilizzato, non proporre la nuova copia per il prossimo livello.
		if (riuscita && riuscita->indice == i && !(*riuscita == Copia{ i, it }))
			continue;
		auto uguale = std::find_if(righe.begin(), righe.end(), [&](const Riga& r) { return identiche(it, r.prima.oggetto); });
		if (uguale != righe.end()) {
			uguale->altre.push_back({ i, it });
			++uguale->numero;
			continue;
		}
		Riga r{ { i, it } };
		item prova = it;
		while (prova.refine < MAX_REFINE && passo(*sd.inventory_data[i], prova))
			r.massimo = ++prova.refine;
		if (r.massimo > it.refine)
			righe.push_back(r);
	}
	return righe;
}

static int32 quantita_materiale(const map_session_data& sd, int32 i, t_itemid id) {
	const item& it = sd.inventory.u.items_inventory[i];
	if (it.nameid != id || !sd.inventory_data[i] || it.amount <= 0 || it.equip || it.equipSwitch || it.expire_time ||
	    !itemdb_isstackable2(sd.inventory_data[i]))
		return 0;
	return it.amount;
}

// Nessun consumo fino alla verifica di TUTTE le pile e di tutti gli zeny. pc_delitem non sposta gli altri indici.
static std::string verifica_costi(map_session_data& sd, Preventivo& p) {
	if (p.massimo.zeny > MAX_ZENY || p.massimo.zeny > sd.status.zeny)
		return "Not enough zeny.";
	for (auto [id, quanti] : p.massimo.materiali) {
		for (int32 i = 0; i < MAX_INVENTORY && quanti > 0; ++i) {
			const int32 n = std::min(quanti, quantita_materiale(sd, i, id));
			if (!n)
				continue;
			p.prelievi.emplace_back(i, n);
			quanti -= n;
		}
		if (quanti) {
			p.manca_materiale = true;
			return "Not enough materials.";
		}
	}
	return "";
}

static std::string calcola(map_session_data& sd, Scelta scelta, Preventivo& p) {
	const Riga* r = cerca(sd, scelta.riga);
	if (!r) {
		p.scaduto = true;
		return SCADUTO;
	}
	const Copia* selezionata = &r->prima;
	if (scelta.posizione) {
		auto copia = std::find_if(r->altre.begin(), r->altre.end(), [&](const Copia& c) {
			return c.indice + 1 == scelta.posizione;
		});
		if (copia == r->altre.end())
			return CAMBIATO;
		selezionata = &*copia;
	}
	const Copia& prima = *selezionata;
	if (scelta.livello <= prima.oggetto.refine ||
	    scelta.livello > r->massimo || !disponibile(sd, prima.indice) ||
	    !(prima == Copia{ prima.indice, sd.inventory.u.items_inventory[prima.indice] }))
		return CAMBIATO;

	p.scelta = scelta;
	bool inclusa = false;
	for (int32 i = 0; i < MAX_INVENTORY; ++i) {
		const item& it = sd.inventory.u.items_inventory[i];
		if (!rete::stesso_lotto(prima.oggetto.nameid, prima.oggetto.refine, prima.oggetto.card,
		                        it.nameid, it.refine, it.card) || !disponibile(sd, i))
			continue;
		item prova = it;
		double probabilita = 1;
		std::array<const s_refine_cost*, MAX_REFINE> costi = {};
		for (; prova.refine < scelta.livello; ++prova.refine) {
			auto costo = passo(*sd.inventory_data[i], prova);
			if (!costo)
				break;
			costi[prova.refine] = costo;
			probabilita *= costo->chance / 10000.0;
		}
		if (prova.refine != scelta.livello)
			continue;
		++p.compatibili;
		if (i != prima.indice && !scelta.tutte)
			continue;
		inclusa |= i == prima.indice;
		p.copie.push_back({ i, it });
		p.speciali += speciale(it);
		if (!itemdb_isspecial(it.card[0]))
			for (auto carta : it.card)
				p.con_carte |= carta != 0;
		p.probabilita = probabilita;
		for (int32 k = it.refine; k < scelta.livello; ++k) {
			p.passi[k] = { costi[k]->chance, costi[k]->nameid, costi[k]->zeny };
			p.garantito &= costi[k]->chance >= 10000;
			p.massimo.aggiungi(p.passi[k]);
		}
	}
	return inclusa ? verifica_costi(sd, p) : CAMBIATO;
}

static std::string percentuale(double probabilita) {
	char testo[32];
	safesnprintf(testo, sizeof(testo), "%.8g%%", probabilita * 100);
	return testo;
}

static std::string esegui(map_session_data& sd, rete::Esito& esito, bool consenso_carte) {
	auto s = sd.pnt_raffina;
	if (!s || s->preventivo.copie.empty() || !s->preventivo.errore.empty()) {
		esito.scaduto = 1;
		return SCADUTO;
	}
	const Preventivo& prima = s->preventivo;
	if (prima.richiede_consenso() && !consenso_carte) {
		s->codice = 0;
		return "Carded items require confirmation.";
	}
	Preventivo p;
	std::string errore = calcola(sd, prima.scelta, p);
	esito.scaduto = p.scaduto;
	sd.pnt_raffina.reset(); // conferma monouso, anche in caso di errore
	if (!errore.empty())
		return errore;
	if (p.copie != prima.copie || p.passi != prima.passi ||
	    p.massimo.materiali != prima.massimo.materiali || p.massimo.zeny != prima.massimo.zeny)
		return CAMBIATO;

	std::uniform_real_distribution<double> tiro(0.0, 1.0);
	Consumo consumo;
	rete::Esito risultato = esito;
	std::vector<bool> successi;
	for (const Copia& c : p.copie) {
		successi.push_back(risolvi(p.passi, c.oggetto.refine, p.scelta.livello, tiro(generator), consumo, risultato));
		if (!successi.back())
			continue;
		if (risultato.riuscite == 1) {
			memcpy(risultato.carte, c.oggetto.card, sizeof(risultato.carte));
			risultato.carte_uniformi = 1;
		} else if (memcmp(risultato.carte, c.oggetto.card, sizeof(risultato.carte)) != 0)
			risultato.carte_uniformi = 0;
	}

	if (pc_payzeny(&sd, static_cast<int32>(consumo.zeny), LOG_TYPE_CONSUME))
		return "Not enough zeny.";
	esito = risultato;
	esito.zeny_spesi = static_cast<uint32>(consumo.zeny);
	auto& usati = consumo.materiali;
	size_t m = 0;
	for (const auto& costo : p.massimo.materiali)
		esito.usati[m++] = usati[costo.first];
	// Preleva dalle sole pile gia' verificate, lasciando in inventario il resto.
	for (auto [i, n] : p.prelievi) {
		auto& residuo = usati[sd.inventory.u.items_inventory[i].nameid];
		int32 quanti = std::min(n, residuo);
		if (quanti > 0) {
			pc_delitem(&sd, i, quanti, 0, 0, LOG_TYPE_CONSUME);
			residuo -= quanti;
		}
	}

	for (size_t j = 0; j < p.copie.size(); ++j) {
		int32 i = p.copie[j].indice;
		item& it = sd.inventory.u.items_inventory[i];
		const auto& dati = *sd.inventory_data[i];
		if (successi[j]) {
			log_pick_pc(&sd, LOG_TYPE_OTHER, -1, &it);
			it.refine = static_cast<char>(p.scelta.livello);
			log_pick_pc(&sd, LOG_TYPE_OTHER, 1, &it);
			clif_refine(sd, i, ITEMREFINING_SUCCESS);
			annuncia_riuscito(sd, dati, it, p.copie[j].oggetto.refine);
			if (dati.type == IT_WEAPON)
				achievement_update_objective(&sd, AG_ENCHANT_SUCCESS, 2, dati.weapon_level, it.refine);
		} else {
			clif_refine(sd, i, ITEMREFINING_FAILURE);
			pc_delitem(&sd, i, 1, 0, 2, LOG_TYPE_CONSUME);
			achievement_update_objective(&sd, AG_ENCHANT_FAIL, 1, 1);
		}
	}
	return riepilogo(p.copie.size(), esito.riuscite, p.copie.front().oggetto.refine, p.scelta.livello);
}

static uint32 nuovo_id() {
	static uint32 ultimo = 0;
	if (++ultimo == 0)
		++ultimo;
	return ultimo;
}

static bool invia_lista(map_session_data& sd, Sessione& s, uint16 tipo) {
	static_assert(MAX_REFINE <= rete::LIVELLI && MAX_SLOTS == 4);
	rete::Lista lista = {};
	lista.sessione = s.id;
	lista.totale = static_cast<uint16>(s.righe.size());
	do {
		int32 n = std::min<int32>(rete::BLOCCO, lista.totale - lista.inizio);
		for (int32 j = 0; j < n; ++j) {
			const Riga& r = s.righe[lista.inizio + j];
			const item& it = r.prima.oggetto;
			auto& v = lista.voci[j];
			v.id = it.nameid;
			v.posizione = r.prima.indice + 1;
			v.numero = r.numero;
			v.livello = it.refine;
			v.speciale = caratteristiche(it);
			v.massimo = r.massimo;
			const auto& dati = *sd.inventory_data[r.prima.indice];
			v.categoria = dati.type == IT_WEAPON ? rete::Arma : rete::Armatura;
			// Mantieni la categoria generale per le DLL precedenti.
			v.parte = rete::Sconosciuta;
			if (v.categoria == rete::Armatura) {
				if (dati.equip & (EQP_HEAD_TOP | EQP_HEAD_MID | EQP_HEAD_LOW))
					v.parte = rete::Testa;
				else if (dati.equip & EQP_GARMENT)
					v.parte = rete::Mantello;
				else if (dati.equip & EQP_HAND_L)
					v.parte = rete::Scudo;
				else if (dati.equip & EQP_SHOES)
					v.parte = rete::Scarpe;
			}
			memcpy(v.carte, it.card, sizeof(v.carte));
		}
		if (!dll::manda(sd, tipo, &lista, offsetof(rete::Lista, voci) + n * sizeof(rete::Voce)))
			return false;
		lista.inizio += n;
	} while (lista.inizio < lista.totale);
	if (sd.pnt_dll >= rete::VERSIONE_COPIE) {
		rete::Posizioni pos = {};
		pos.sessione = s.id;
		int n = 0;
		auto invia = [&]() {
			return dll::manda(sd, rete::ZC_COPIE, &pos, offsetof(rete::Posizioni, copie) + n * sizeof(pos.copie[0]));
		};
		for (uint16 i = 0; i < lista.totale; ++i) {
			for (const auto& c : s.righe[i].altre) {
				pos.copie[n++] = { static_cast<uint16>(c.indice + 1), i };
				if (n == rete::BLOCCO) {
					if (!invia())
						return false;
					n = 0;
				}
			}
		}
		if (n && !invia())
			return false;
	}
	return true;
}

int32 apri(map_session_data& sd, int32 npc) {
	if (!sessione_valida(sd, npc))
		return 0;
	auto s = std::make_shared<Sessione>();
	s->npc = npc;
	s->righe = inventario(sd);
	sd.pnt_raffina = s;
	if (sd.pnt_dll >= rete::VERSIONE) {
		s->id = nuovo_id();
		if (invia_lista(sd, *s, rete::tipo_lista(sd.pnt_dll, battle_config.feature_refineui)))
			return -1;
		s->id = 0;
	}
	return static_cast<int32>(s->righe.size());
}

bool apri_dal_fabbro(map_session_data& sd, int32 npc) {
	// Solo le DLL con il pulsante Classic conservano la scelta dei minerali speciali.
	if (npc <= 0 || sd.pnt_dll < rete::VERSIONE_CLASSICO)
		return false;
	if (apri(sd, npc) < 0)
		return true;
	sd.pnt_raffina.reset();
	return false;
}

std::string voce(map_session_data& sd, int32 indice) {
	const Riga* r = cerca(sd, indice);
	if (!r)
		return "";
	const item& it = r->prima.oggetto;
	const auto dati = item_db.find(it.nameid);
	if (!dati)
		return "";
	std::string nome = "+" + to_string(it.refine) + " " + dati->ename;
	if (dati->slots)
		nome += " [" + to_string(dati->slots) + "]";
	nome += " x" + to_string(r->numero);
	if (speciale(it))
		nome += " * #" + to_string(r->prima.indice + 1);
	std::replace(nome.begin(), nome.end(), ':', ' ');
	return nome;
}

std::string livelli(map_session_data& sd, int32 indice) {
	const Riga* r = cerca(sd, indice);
	std::string menu;
	if (r)
		for (int32 l = r->prima.oggetto.refine + 1; l <= r->massimo; ++l)
			menu += (menu.empty() ? "+" : ":+") + to_string(l);
	return menu;
}

// select() restituisce la posizione a partire da 1.
int32 preventivo(map_session_data& sd, int32 indice, int32 livello, bool tutte) {
	const Riga* r = cerca(sd, indice);
	if (!r || livello <= 0 || livello > MAX_REFINE)
		return 0;
	livello += r->prima.oggetto.refine;

	auto& s = *sd.pnt_raffina;
	if (!tutte)
		s.singola = std::make_unique<Preventivo>();
	auto& p = tutte ? s.preventivo : *s.singola;
	p = {};
	p.errore = calcola(sd, { indice, livello, tutte }, p);
	auto mes = [&](const std::string& testo) { clif_scriptmes(sd, s.npc, testo.c_str()); };
	if (!p.copie.empty()) {
		mes(std::string(itemdb_ename(r->prima.oggetto.nameid)) + " to +" + to_string(livello));
		if (p.con_carte) {
			std::string carte;
			for (auto id : p.copie.front().oggetto.card) {
				if (!id)
					continue;
				if (!carte.empty())
					carte += ", ";
				carte += itemdb_ename(id);
			}
			mes("Cards: " + carte);
		}
		mes(to_string(p.copie.size()) + " from +" + to_string(p.copie.front().oggetto.refine) +
		    " at " + percentuale(p.probabilita) + " each");
		for (auto [id, n] : p.massimo.materiali)
			mes(to_string(n) + " x " + itemdb_ename(id));
		mes("Maximum cost: " + to_string(p.massimo.zeny) + " Zeny");
		mes("Bring the full amount. You keep unused ore and Zeny.");
		if (p.speciali)
			mes("^CC0000Special items included (cards, options, grade, bound or favorite) x" + to_string(p.speciali) + "^000000");
		if (p.richiede_consenso())
			mes("^CC0000This selection includes slotted cards.^000000");
		if (!p.garantito)
			mes("^CC0000Items at risk: " + to_string(p.copie.size()) + ". Failure destroys the item and its cards!^000000");
	}
	if (!p.errore.empty()) {
		mes(p.errore);
		return 0;
	}
	return static_cast<int32>(p.copie.size());
}

int32 rischio(map_session_data& sd, bool tutte) {
	const auto& s = sd.pnt_raffina;
	const auto* p = !s ? nullptr : tutte ? &s->preventivo : s->singola.get();
	if (!p || p->copie.empty())
		return 1;
	return p->richiede_consenso() ? 2 : !p->garantito;
}

std::string conferma(map_session_data& sd, bool tutte, bool consenso_carte) {
	auto s = sd.pnt_raffina;
	if (!s || s->id)
		return SCADUTO;
	if (!tutte) {
		if (!s->singola)
			return SCADUTO;
		s->preventivo = std::move(*s->singola);
	}
	s->singola.reset();
	rete::Esito e = {};
	std::string testo = esegui(sd, e, consenso_carte);
	for (int32 k = 0; k < rete::LIVELLI; ++k) {
		if (e.rotte[k] || e.raggiunte[k]) {
			testo += "\nTrying +" + to_string(k + 1) + ": " + to_string(e.raggiunte[k]) + " reached, " + to_string(e.rotte[k]) + " broken";
		}
	}
	if (completato(e)) {
		size_t m = 0;
		for (auto [id, n] : s->preventivo.massimo.materiali) {
			auto usati = e.usati[m++];
			testo += "\n" + std::string(itemdb_ename(id)) + ": " + to_string(usati) + " used, " + to_string(n - usati) + " kept";
		}
		testo += "\n" + ricevuta_zeny(s->preventivo.massimo.zeny, e.zeny_spesi);
	}
	return testo;
}

static void invia_preventivo(map_session_data& sd, Sessione& s, const rete::Richiesta& q) {
	s.codice = 0;
	auto& p = s.preventivo;
	p = {};
	p.errore = q.tipo == REFINE_COST_NORMAL ? calcola(sd, { q.riga, q.livello, q.tutte != 0, q.posizione }, p) : CAMBIATO;

	rete::Riepilogo r = {};
	if (sd.pnt_dll < rete::VERSIONE_CONSENSO && p.richiede_consenso() && p.errore.empty())
		p.errore = "Update Project NT to refine carded items at risk.";
	r.sessione = s.id;
	r.compatibili = p.compatibili;
	r.totale = static_cast<uint16>(p.copie.size());
	r.speciali = p.speciali;
	r.zeny = p.massimo.zeny;
	if (!p.copie.empty()) {
		auto& g = r.da[r.gruppi++];
		g.da = p.copie.front().oggetto.refine;
		g.numero = r.totale;
		safestrncpy(g.probabilita, percentuale(p.probabilita).c_str(), sizeof(g.probabilita));
	}
	const bool scorte = sd.pnt_dll >= rete::VERSIONE_SCORTE;
	for (auto [id, numero] : p.massimo.materiali) {
		if (scorte)
			for (int32 i = 0; i < MAX_INVENTORY; ++i)
				r.disponibili[r.materiali] += quantita_materiale(sd, i, id);
		r.costo[r.materiali++] = { id, static_cast<uint32>(numero) };
	}
	if (p.errore.empty())
		r.codice = s.codice = nuovo_id();
	else
		safestrncpy(r.errore, p.errore.c_str(), sizeof(r.errore));
	if (sd.pnt_dll >= rete::VERSIONE_TASSI && !p.copie.empty()) {
		const auto& copia = p.copie.front();
		const auto& dati = *sd.inventory_data[copia.indice];
		r.livello_equip = dati.type == IT_WEAPON ? dati.weapon_level : dati.armor_level;
		item prova = copia.oggetto;
		for (prova.refine = 0; prova.refine < MAX_REFINE; ++prova.refine) {
			const auto* costo = passo(dati, prova);
			r.tassi[prova.refine] = costo ? costo->chance : UINT16_MAX;
		}
	}
	if (sd.pnt_dll >= rete::VERSIONE_CONSENSO) {
		r.garantito = p.garantito && !p.copie.empty();
		r.con_carte = p.con_carte;
		r.manca_materiale = p.manca_materiale;
		r.scaduto = p.scaduto;
	}
	dll::manda(sd, rete::ZC_PREVENTIVO, &r, rete::dimensione_riepilogo(sd.pnt_dll));
}

void ricevi(map_session_data& sd, uint16 tipo, const void* dati, size_t n) {
	auto s = sd.pnt_raffina;
	if (!s || !s->id || sd.pnt_dll < rete::VERSIONE)
		return;
	if (tipo == rete::CZ_ANNULLA || tipo == rete::CZ_CLASSICO) {
		if (n != sizeof(uint32))
			return;
		uint32 id;
		memcpy(&id, dati, n);
		if (id != s->id)
			return;
		const bool classico = tipo == rete::CZ_CLASSICO;
		if (classico && (sd.pnt_dll < rete::VERSIONE_CLASSICO || s->attende_ritorno))
			return;
		sd.pnt_raffina.reset(); // Invalida anche il preventivo prima di cambiare finestra.
		if (classico && battle_config.feature_refineui && sessione_valida(sd, s->npc))
			clif_refineui_open(&sd);
		return;
	}
	if (s->attende_ritorno || (tipo == rete::CZ_RITORNO && rete::supporta_aggiornamento_lista(sd.pnt_dll))) {
		if (tipo != rete::CZ_RITORNO || n != sizeof(uint32) || sd.pnt_dll < rete::VERSIONE_RITORNO)
			return;
		uint32 id;
		memcpy(&id, dati, n);
		if (id != s->id)
			return;
		if (!sessione_valida(sd, s->npc)) {
			sd.pnt_raffina.reset();
			dll::manda(sd, rete::ZC_RITORNO, &id, sizeof(id)); // solo id: sessione scaduta
			return;
		}
		// Back puo' seguire l'anteprima del prossimo livello. Invalida il vecchio preventivo.
		s->codice = 0;
		s->preventivo = {};
		s->attende_ritorno = false;
		s->righe = inventario(sd, s->riuscita);
		s->riuscita.reset();
		if (!invia_lista(sd, *s, rete::ZC_RITORNO))
			sd.pnt_raffina.reset();
		return;
	}
	if (tipo == rete::CZ_SCELTA && (n == rete::SCELTA_BASE ||
	    (sd.pnt_dll >= rete::VERSIONE_COPIE && n == sizeof(rete::Richiesta)))) {
		rete::Richiesta q = {};
		memcpy(&q, dati, n);
		if (q.sessione == s->id && q.tutte <= 1)
			invia_preventivo(sd, *s, q);
	} else if (tipo == rete::CZ_CONFERMA) {
		const bool supporta_consenso = sd.pnt_dll >= rete::VERSIONE_CONSENSO;
		if (n != rete::dimensione_conferma(supporta_consenso))
			return;
		rete::Conferma c = {};
		memcpy(&c, dati, n);
		if (c.sessione != s->id || !s->codice || c.codice != s->codice)
			return;
		rete::Esito e = {};
		e.sessione = c.sessione;
		safestrncpy(e.testo, esegui(sd, e, supporta_consenso && c.consenso_carte == 1).c_str(), sizeof(e.testo));
		const size_t lunghezza = rete::dimensione_esito(sd.pnt_dll);
		if (sd.pnt_dll >= rete::VERSIONE_RITORNO && completato(e)) {
			// La conferma precedente resta consumata. Conserva il legame con l'NPC.
			auto nuova = std::make_shared<Sessione>();
			nuova->npc = s->npc;
			nuova->attende_ritorno = true;
			const auto& p = s->preventivo;
			if (rete::puo_ripetere(e, p.copie.size(), p.scelta.livello, s->righe[p.scelta.riga].massimo)) {
				nuova->riuscita = p.copie.front();
				nuova->riuscita->oggetto.refine = static_cast<char>(p.scelta.livello);
			}
			nuova->id = e.ritorno = nuovo_id();
			sd.pnt_raffina = nuova;
		}
		dll::manda(sd, rete::ZC_ESITO, &e, lunghezza);
	}
}

} // namespace projectnt::raffina
