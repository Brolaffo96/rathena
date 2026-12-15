// Project NT: un solo tiro per copia, dal livello attuale a quello scelto.
// L'NPC e la finestra usano lo stesso preventivo. Nessun dato economico arriva dal client.
#include "projectnt_multi_refiner.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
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
	std::map<int32, std::pair<int32, double>> probabilita; // livello iniziale -> numero, probabilita' per copia
	std::map<t_itemid, int32> materiali;
	// Stesso oggetto e tipo di costo per tutte le copie. Conserva anche le soglie dei singoli livelli.
	std::array<std::tuple<uint16, t_itemid, uint32>, MAX_REFINE> passi = {}; // probabilita' su 10000, materiale, Zeny
	int64 zeny = 0;
	int32 speciali = 0;
	bool garantito = true, con_carte = false, manca_materiale = false;
	int32 compatibili = 0;
	// I prelievi si ricalcolano alla conferma, anche se il materiale ha cambiato posto.
	std::vector<std::pair<int32, int32>> prelievi;
	std::string errore;
};

struct Sessione {
	int32 npc;
	uint32 id = 0, codice = 0; // id zero per il dialogo senza DLL
	bool attende_ritorno = false;
	std::vector<Riga> righe;
	Preventivo preventivo;
};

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

static bool speciale(const item& it) {
	for (auto carta : it.card)
		if (carta)
			return true;
	for (const auto& op : it.option)
		if (op.id)
			return true;
	return it.favorite || it.bound || it.enchantgrade;
}

static std::vector<Riga> inventario(map_session_data& sd) {
	std::vector<Riga> righe;
	for (int32 i = 0; i < MAX_INVENTORY; ++i) {
		if (!disponibile(sd, i))
			continue;
		const item& it = sd.inventory.u.items_inventory[i];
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
	if (p.zeny > MAX_ZENY || p.zeny > sd.status.zeny)
		return "Not enough zeny.";
	for (auto [id, quanti] : p.materiali) {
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
	if (!r)
		return SCADUTO;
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
		// "All copies" include solo lo stesso oggetto allo stesso livello di partenza, anche cambiando obiettivo.
		if (it.nameid != prima.oggetto.nameid || it.refine != prima.oggetto.refine || !disponibile(sd, i))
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
		auto& gruppo = p.probabilita[it.refine];
		++gruppo.first;
		gruppo.second = probabilita;
		for (int32 k = it.refine; k < scelta.livello; ++k) {
			p.passi[k] = { costi[k]->chance, costi[k]->nameid, costi[k]->zeny };
			p.garantito &= costi[k]->chance >= 10000;
			p.zeny += costi[k]->zeny;
			if (costi[k]->nameid)
				++p.materiali[costi[k]->nameid];
		}
	}
	return inclusa ? verifica_costi(sd, p) : CAMBIATO;
}

static std::string percentuale(double probabilita) {
	char testo[32];
	safesnprintf(testo, sizeof(testo), "%.8g%%", probabilita * 100);
	return testo;
}

struct Consumo {
	std::map<t_itemid, int32> materiali;
	int64 zeny = 0;
};

// Un solo tiro per copia. Il costo comprende il passo fallito e si ferma alla prima rottura.
static bool risolvi(const Preventivo& p, int32 da, double tiro, Consumo& consumo, rete::Esito& esito) {
	double soglia = 1;
	for (int32 k = da; k < p.scelta.livello; ++k) {
		auto [probabilita, materiale, zeny] = p.passi[k];
		consumo.zeny += zeny;
		if (materiale)
			++consumo.materiali[materiale];
		soglia *= probabilita / 10000.0;
		if (tiro >= soglia) {
			++esito.rotte[k];
			return false;
		}
		if (probabilita < 10000)
			++esito.raggiunte[k];
	}
	++esito.riuscite;
	return true;
}

static std::string esegui(map_session_data& sd, rete::Esito& esito) {
	auto s = sd.pnt_raffina;
	if (!s || s->preventivo.copie.empty() || !s->preventivo.errore.empty())
		return SCADUTO;
	const Preventivo& prima = s->preventivo;
	Preventivo p;
	std::string errore = calcola(sd, prima.scelta, p);
	sd.pnt_raffina.reset(); // conferma monouso, anche in caso di errore
	if (!errore.empty())
		return errore;
	if (p.copie != prima.copie || p.materiali != prima.materiali || p.zeny != prima.zeny || p.passi != prima.passi)
		return CAMBIATO;

	std::uniform_real_distribution<double> tiro(0.0, 1.0);
	Consumo consumo;
	rete::Esito risultato = esito;
	std::vector<bool> successi;
	for (const Copia& c : p.copie)
		successi.push_back(risolvi(p, c.oggetto.refine, tiro(generator), consumo, risultato));

	if (pc_payzeny(&sd, static_cast<int32>(consumo.zeny), LOG_TYPE_CONSUME))
		return "Not enough zeny.";
	esito = risultato;
	esito.zeny_spesi = static_cast<uint32>(consumo.zeny);
	auto& usati = consumo.materiali;
	size_t m = 0;
	for (const auto& costo : p.materiali)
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
			if (dati.type == IT_WEAPON)
				achievement_update_objective(&sd, AG_ENCHANT_SUCCESS, 2, dati.weapon_level, it.refine);
		} else {
			clif_refine(sd, i, ITEMREFINING_FAILURE);
			pc_delitem(&sd, i, 1, 0, 2, LOG_TYPE_CONSUME);
			achievement_update_objective(&sd, AG_ENCHANT_FAIL, 1, 1);
		}
	}
	return "Total " + to_string(p.copie.size()) + "    Succeeded " + to_string(esito.riuscite) +
	       "\nDestroyed " + to_string(p.copie.size() - esito.riuscite) + "    Target +" + to_string(p.scelta.livello);
}

static uint32 nuovo_id() {
	static uint32 ultimo = 0;
	if (++ultimo == 0)
		++ultimo;
	return ultimo;
}

static bool invia_lista(map_session_data& sd, Sessione& s, uint16 tipo = rete::ZC_LISTA) {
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
			v.speciale = speciale(it);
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
		if (invia_lista(sd, *s))
			return -1;
		s->id = 0;
	}
	return static_cast<int32>(s->righe.size());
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
	auto& p = s.preventivo;
	p = {};
	p.errore = calcola(sd, { indice, livello, tutte }, p);
	auto mes = [&](const std::string& testo) { clif_scriptmes(sd, s.npc, testo.c_str()); };
	if (!p.copie.empty()) {
		mes(std::string(itemdb_ename(r->prima.oggetto.nameid)) + " to +" + to_string(livello));
		for (auto [da, gruppo] : p.probabilita)
			mes(to_string(gruppo.first) + " from +" + to_string(da) + " at " + percentuale(gruppo.second) + " each");
		for (auto [id, n] : p.materiali)
			mes(to_string(n) + " x " + itemdb_ename(id));
		mes("Maximum cost: " + to_string(p.zeny) + " Zeny");
		mes("Bring the full amount. You keep unused ore and Zeny.");
		if (p.speciali)
			mes("^CC0000Special items included (cards, options, grade, bound or favorite) x" + to_string(p.speciali) + "^000000");
		if (p.con_carte && !p.garantito)
			mes("^CC0000This selection includes slotted cards.^000000");
		if (!p.garantito)
			mes("^CC0000Items at risk: " + to_string(p.copie.size()) + ". Failure destroys the item and its cards!^000000");
	}
	if (!p.errore.empty()) {
		mes(p.errore);
		return 0;
	}
	// Zero indica errore, un numero negativo evita la conferma per i passi garantiti.
	return (p.garantito ? -1 : 1) * static_cast<int32>(p.copie.size());
}

std::string conferma(map_session_data& sd) {
	auto s = sd.pnt_raffina;
	if (!s || s->id)
		return SCADUTO;
	rete::Esito e = {};
	std::string testo = esegui(sd, e);
	bool completato = e.riuscite > 0;
	for (int32 k = 0; k < rete::LIVELLI; ++k) {
		if (e.rotte[k] || e.raggiunte[k]) {
			completato = true;
			testo += "\nTrying +" + to_string(k + 1) + ": " + to_string(e.raggiunte[k]) + " reached, " + to_string(e.rotte[k]) + " broken";
		}
	}
	if (completato) {
		size_t m = 0;
		for (auto [id, n] : s->preventivo.materiali) {
			auto usati = e.usati[m++];
			testo += "\n" + std::string(itemdb_ename(id)) + ": " + to_string(usati) + " used, " + to_string(n - usati) + " kept";
		}
	}
	return testo;
}

static void invia_preventivo(map_session_data& sd, Sessione& s, const rete::Richiesta& q) {
	s.codice = 0;
	auto& p = s.preventivo;
	p = {};
	p.errore = q.tipo == REFINE_COST_NORMAL ? calcola(sd, { q.riga, q.livello, q.tutte != 0, q.posizione }, p) : CAMBIATO;

	rete::Riepilogo r = {};
	// Le DLL precedenti decidono il consenso dalla lista iniziale. Non aggiungere
	// copie con carte che non figuravano in quella lista.
	if (sd.pnt_dll < rete::VERSIONE_CONSENSO && p.con_carte && !p.garantito && q.tutte && p.errore.empty()) {
		for (const auto& copia : p.copie) {
			if (std::none_of(s.righe.begin(), s.righe.end(), [&](const Riga& riga) {
				return riga.prima == copia || std::find(riga.altre.begin(), riga.altre.end(), copia) != riga.altre.end();
			})) {
				p.errore = CAMBIATO;
				break;
			}
		}
	}
	r.sessione = s.id;
	r.compatibili = p.compatibili;
	r.totale = static_cast<uint16>(p.copie.size());
	r.speciali = p.speciali;
	r.zeny = p.zeny;
	for (auto [livello, gruppo] : p.probabilita) {
		auto& g = r.da[r.gruppi++];
		g.da = livello;
		g.numero = gruppo.first;
		safestrncpy(g.probabilita, percentuale(gruppo.second).c_str(), sizeof(g.probabilita));
	}
	const bool scorte = sd.pnt_dll >= rete::VERSIONE_SCORTE;
	for (auto [id, numero] : p.materiali) {
		if (scorte)
			for (int32 i = 0; i < MAX_INVENTORY; ++i)
				r.disponibili[r.materiali] += quantita_materiale(sd, i, id);
		r.costo[r.materiali++] = { id, static_cast<uint32>(numero) };
	}
	if (p.errore.empty())
		r.codice = s.codice = nuovo_id();
	else
		safestrncpy(r.errore, p.errore.c_str(), sizeof(r.errore));
	size_t lunghezza = scorte ? offsetof(rete::Riepilogo, livello_equip) : offsetof(rete::Riepilogo, disponibili);
	if (sd.pnt_dll >= rete::VERSIONE_TASSI && !p.copie.empty()) {
		const auto& copia = p.copie.front();
		const auto& dati = *sd.inventory_data[copia.indice];
		r.livello_equip = dati.type == IT_WEAPON ? dati.weapon_level : dati.armor_level;
		item prova = copia.oggetto;
		for (prova.refine = 0; prova.refine < MAX_REFINE; ++prova.refine) {
			const auto* costo = passo(dati, prova);
			r.tassi[prova.refine] = costo ? costo->chance : UINT16_MAX;
		}
		lunghezza = offsetof(rete::Riepilogo, garantito);
	}
	if (sd.pnt_dll >= rete::VERSIONE_CONSENSO) {
		r.garantito = p.garantito && !p.copie.empty();
		r.con_carte = p.con_carte;
		r.manca_materiale = p.manca_materiale;
		r.scaduto = p.errore == SCADUTO;
		lunghezza = sizeof(r);
	}
	dll::manda(sd, rete::ZC_PREVENTIVO, &r, lunghezza);
}

void ricevi(map_session_data& sd, uint16 tipo, const void* dati, size_t n) {
	auto s = sd.pnt_raffina;
	if (!s || !s->id || sd.pnt_dll < rete::VERSIONE)
		return;
	if (tipo == rete::CZ_ANNULLA && n == sizeof(uint32)) {
		uint32 id;
		memcpy(&id, dati, n);
		if (id == s->id)
			sd.pnt_raffina.reset();
		return;
	}
	if (s->attende_ritorno) {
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
		s->attende_ritorno = false;
		s->righe = inventario(sd);
		if (!invia_lista(sd, *s, rete::ZC_RITORNO))
			sd.pnt_raffina.reset();
		return;
	}
	if (tipo == rete::CZ_SCELTA && (n == offsetof(rete::Richiesta, posizione) ||
	    (sd.pnt_dll >= rete::VERSIONE_COPIE && n == sizeof(rete::Richiesta)))) {
		rete::Richiesta q = {};
		memcpy(&q, dati, n);
		if (q.sessione == s->id && q.tutte <= 1)
			invia_preventivo(sd, *s, q);
	} else if (tipo == rete::CZ_CONFERMA) {
		const bool consenso = sd.pnt_dll >= rete::VERSIONE_CONSENSO;
		if (n != (consenso ? sizeof(rete::Conferma) : offsetof(rete::Conferma, consenso_carte)))
			return;
		rete::Conferma c = {};
		memcpy(&c, dati, n);
		if (c.sessione != s->id || !s->codice || c.codice != s->codice)
			return;
		rete::Esito e = {};
		e.sessione = c.sessione;
		if (consenso && s->preventivo.con_carte && !s->preventivo.garantito && c.consenso_carte != 1) {
			s->codice = 0;
			safestrncpy(e.testo, "Carded items require confirmation.", sizeof(e.testo));
		} else
			safestrncpy(e.testo, esegui(sd, e).c_str(), sizeof(e.testo));
		size_t lunghezza = sd.pnt_dll >= rete::VERSIONE_STORICO ? offsetof(rete::Esito, ritorno) : offsetof(rete::Esito, riuscite);
		if (sd.pnt_dll >= rete::VERSIONE_RITORNO) {
			lunghezza = sd.pnt_dll >= rete::VERSIONE_ZENY ? sizeof(e) : offsetof(rete::Esito, zeny_spesi);
			if (e.riuscite || std::any_of(std::begin(e.rotte), std::end(e.rotte), [](uint16 n) { return n != 0; })) {
				// La conferma precedente resta consumata. Conserva solo il legame con l'NPC.
				auto nuova = std::make_shared<Sessione>();
				nuova->npc = s->npc;
				nuova->attende_ritorno = true;
				nuova->id = e.ritorno = nuovo_id();
				sd.pnt_raffina = nuova;
			}
		}
		dll::manda(sd, rete::ZC_ESITO, &e, lunghezza);
	}
}

} // namespace projectnt::raffina
