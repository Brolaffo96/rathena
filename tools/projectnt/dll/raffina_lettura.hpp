// Project NT: decodifica delle risposte del fabbro, senza dipendenze dalla finestra.
#pragma once

#include "../../../src/custom/projectnt_raffina_pacchetti.hpp"
#include <algorithm>
#include <cstring>

namespace projectnt::raffina::rete {

inline bool leggi_lista(const char* dati, int n, Lista& l, int& quanti) {
	constexpr int base = offsetof(Lista, voci);
	if (n < base || n > sizeof(Lista) || (n - base) % sizeof(Voce))
		return false;
	l = {};
	memcpy(&l, dati, n);
	quanti = (n - base) / sizeof(Voce);
	if (!l.sessione || l.inizio + quanti > l.totale || (!quanti && l.totale))
		return false;
	for (int i = 0; i < quanti; ++i) {
		const auto& v = l.voci[i];
		if (!v.id || !v.numero || v.massimo <= v.livello || v.massimo > LIVELLI)
			return false;
	}
	return true;
}

inline bool leggi_copie(const char* dati, int n, Posizioni& p, int& numero) {
	p = {};
	const int base = offsetof(Posizioni, copie);
	if (n <= base || n > sizeof(p) || (n - base) % sizeof(p.copie[0]))
		return false;
	memcpy(&p, dati, n);
	numero = (n - base) / sizeof(p.copie[0]);
	return true;
}

struct PreventivoLetto {
	Riepilogo conto{};
	bool scorte, supporta_consenso, stato_esteso;
};

inline bool leggi_preventivo(const char* dati, std::size_t n, const Richiesta& richiesta, PreventivoLetto& letto) {
	if (!dimensione_valida(RIEPILOGHI, n))
		return false;
	letto = {};
	auto& p = letto.conto;
	memcpy(&p, dati, n);
	if (!richiesta.sessione || p.sessione != richiesta.sessione || p.gruppi > LIVELLI || p.materiali > LIVELLI)
		return false;
	p.errore[sizeof(p.errore) - 1] = 0;
	for (auto& a : p.da)
		a.probabilita[sizeof(a.probabilita) - 1] = 0;
	letto.scorte = n >= dimensione_riepilogo(VERSIONE_SCORTE);
	letto.supporta_consenso = n >= dimensione_riepilogo(VERSIONE_CONSENSO);
	if (!letto.supporta_consenso) {
		// Prima della v13 il server non distingue carte e altre copie speciali.
		p.con_carte = p.speciali != 0;
		if (p.gruppi == 1 && p.da[0].da < richiesta.livello && richiesta.livello <= LIVELLI) {
			// Le v7-11 scrivono %.8g%%: il primo valore a rischio e' al massimo 99.99%.
			if (n < dimensione_riepilogo(VERSIONE_TASSI))
				p.garantito = std::strcmp(p.da[0].probabilita, "100%") == 0;
			else
				p.garantito = std::all_of(p.tassi + p.da[0].da, p.tassi + richiesta.livello, [](uint16_t t) { return t == 10000; });
		}
		for (int i = 0; letto.scorte && i < p.materiali; ++i)
			p.manca_materiale |= p.disponibili[i] < p.costo[i].numero;
		p.scaduto = !std::strcmp(p.errore, SCADUTO);
	}
	// Solo la v15 distingue le carte miste.
	letto.stato_esteso = n >= dimensione_riepilogo(VERSIONE_STATO);
	return true;
}

struct EsitoLetto {
	Esito risultato{};
	bool mostra_zeny;
};

inline bool leggi_esito(const char* dati, std::size_t n, uint32_t sessione, EsitoLetto& letto) {
	if (!dimensione_valida(ESITI, n))
		return false;
	letto = {};
	letto.mostra_zeny = n >= dimensione_esito(VERSIONE_ZENY);
	auto& e = letto.risultato;
	memcpy(&e, dati, n);
	if (e.sessione != sessione)
		return false;
	e.testo[sizeof(e.testo) - 1] = 0;
	// La conferma e' monouso: non ripeterla ne' mostrare un esito vuoto.
	if (n < dimensione_esito(VERSIONE_STATO))
		e.scaduto = !std::strcmp(e.testo, SCADUTO);
	return true;
}

} // namespace projectnt::raffina::rete
