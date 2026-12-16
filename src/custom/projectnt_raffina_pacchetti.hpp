// Project NT: dati di 0x0CFE e 0x0CFF condivisi dal map-server e da projectnt.dll.
// Interi little endian, nessun puntatore. La DLL rimanda solo scelte e il codice del preventivo.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace projectnt::raffina::rete {

// Stessa regola per il conteggio locale e per il preventivo verificato dal server.
inline bool stesso_lotto(uint32_t id, int livello, const uint32_t (&carte)[4],
                         uint32_t altro_id, int altro_livello, const uint32_t (&altre_carte)[4]) {
	return id == altro_id && livello == altro_livello && std::memcmp(carte, altre_carte, sizeof(carte)) == 0;
}

// La DLL originale usa il protocollo 6 per il ping e ignora i pacchetti del fabbro.
constexpr uint16_t VERSIONE = 7;
constexpr uint16_t VERSIONE_STORICO = VERSIONE;
constexpr uint16_t VERSIONE_RITORNO = 8;
constexpr uint16_t VERSIONE_SCORTE = 9;
constexpr uint16_t VERSIONE_COPIE = 10;
constexpr uint16_t VERSIONE_ZENY = 11;
constexpr uint16_t VERSIONE_TASSI = 12;
constexpr uint16_t VERSIONE_CONSENSO = 13;
constexpr uint16_t VERSIONE_CARTE = 14;
constexpr uint16_t VERSIONE_STATO = 15;
constexpr uint16_t VERSIONE_CLASSICO = 16;

// CZ: client -> server
constexpr uint16_t CZ_SCELTA = 50; // <sessione>.L <riga>.W <livello>.B <tipo>.B <tutte>.B [ <posizione>.W ] (posizione da v10)
constexpr uint16_t CZ_CONFERMA = 51; // <sessione>.L <codice>.L [ <consenso carte>.B ] (consenso da v13)
constexpr uint16_t CZ_ANNULLA = 52; // <sessione>.L
constexpr uint16_t CZ_RITORNO = 53; // <sessione>.L (v8+)
constexpr uint16_t CZ_CLASSICO = 54; // <sessione>.L (v16+, passa alla finestra originale)

// ZC: server -> client
constexpr uint16_t ZC_LISTA = 50; // <sessione>.L <inizio>.W <totale>.W { <voce>.29B }*
constexpr uint16_t ZC_PREVENTIVO = 51; // <riepilogo>.?B (dimensione_riepilogo)
constexpr uint16_t ZC_ESITO = 52; // <esito>.?B (dimensione_esito)
constexpr uint16_t ZC_RITORNO = 53; // <sessione>.L [ <inizio>.W <totale>.W { <voce>.29B }* ] (v8+, solo id se scaduta)
constexpr uint16_t ZC_COPIE = 54; // <sessione>.L { <posizione>.W <riga>.W }* (v10+)
constexpr uint16_t ZC_LISTA_CLASSICO = 55; // come ZC_LISTA, con la scelta della finestra originale (v16+)

constexpr uint16_t tipo_lista(uint16_t versione, bool classico) {
	return versione >= VERSIONE_CLASSICO && classico ? ZC_LISTA_CLASSICO : ZC_LISTA;
}

constexpr int LIVELLI = 20, BLOCCO = 32;
constexpr char SCADUTO[] = "Refine session expired. Talk to the refiner again.";

// Voce::speciale occupa sempre un byte. Le DLL precedenti verificano solo il valore non nullo.
enum Caratteristica : uint8_t {
	Speciale = 1, // valore generico precedente (carte o altre caratteristiche)
	Preferito = 2,
	Vincolato = 4,
	ConOpzioni = 8,
	ConGrado = 16,
};

#pragma pack(push, 1)
enum Categoria : uint8_t { Sconosciuta, Arma, Armatura, Testa, Mantello, Scudo, Scarpe, Categorie };
struct Voce {
	uint32_t id;
	uint16_t posizione, numero;
	uint8_t livello, speciale, massimo;
	Categoria categoria; // primo byte riservato, zero sui server precedenti
	uint8_t parte; // Categoria specifica dell'armatura, zero sui server precedenti
	uint32_t carte[4];
};

struct Lista {
	uint32_t sessione;
	uint16_t inizio, totale;
	Voce voci[BLOCCO]; // si inviano solo le voci presenti
};

struct Posizioni {
	struct Copia {
		uint16_t posizione, riga;
	};
	uint32_t sessione;
	Copia copie[BLOCCO]; // solo le copie oltre la prima
};

struct Richiesta {
	uint32_t sessione;
	uint16_t riga;
	uint8_t livello, tipo, tutte; // tipo sempre zero
	uint16_t posizione; // dal protocollo 10, zero per la prima copia della riga
};

struct Conferma {
	uint32_t sessione, codice;
	uint8_t consenso_carte; // dal protocollo 13
};

struct Gruppo {
	uint16_t numero;
	uint8_t da;
	char probabilita[24];
};

struct Materiale {
	uint32_t id, numero;
};

struct Riepilogo {
	uint32_t sessione, codice; // zero se non si puo' procedere
	uint16_t compatibili, totale, speciali;
	int64_t zeny;
	uint8_t gruppi, materiali;
	Gruppo da[LIVELLI];
	Materiale costo[LIVELLI];
	char errore[96];
	uint32_t disponibili[LIVELLI]; // dal protocollo 9, stesso ordine di costo
	// Dal protocollo 12. L'indice k indica il passo da +k a +(k+1).
	uint16_t livello_equip, tassi[LIVELLI]; // su 10000, 65535 se non configurato
	// Dal protocollo 13. Tutte le copie hanno lo stesso livello iniziale e obiettivo.
	uint8_t garantito, con_carte, manca_materiale, scaduto;
	uint8_t carte_diverse; // dal protocollo 15, calcolato sulle copie del preventivo
};

struct Esito {
	uint32_t sessione;
	char testo[128];
	// Dal protocollo 7. L'indice k descrive il tentativo verso +(k+1). Si omettono i passi garantiti.
	uint16_t riuscite, rotte[LIVELLI], raggiunte[LIVELLI];
	uint32_t usati[LIVELLI]; // stesso ordine di Riepilogo::costo
	uint32_t ritorno; // dal protocollo 8: nuova sessione per tornare alla lista, zero se non disponibile
	uint32_t zeny_spesi; // dal protocollo 11: addebito effettivo, inclusi i tentativi falliti
	uint8_t carte_uniformi; // dal protocollo 14: solo le copie riuscite
	uint32_t carte[4];
	uint8_t scaduto; // dal protocollo 15
};
#pragma pack(pop)

// Il ritorno dopo un esito esiste dalla v8. Il rinnovo di una lista aperta dalla v14.
constexpr bool supporta_aggiornamento_lista(uint16_t versione) { return versione >= 14; }

// Una sola copia riuscita puo' essere raffinata ancora se non ha raggiunto il massimo.
constexpr bool puo_ripetere(const Esito& esito, std::size_t totale, int livello, int massimo) {
	return esito.riuscite == 1 && totale == 1 && livello < massimo;
}

// Anche le DLL recenti omettono la posizione per la prima copia di una riga.
constexpr std::size_t SCELTA_BASE = offsetof(Richiesta, posizione);
constexpr std::size_t dimensione_conferma(bool supporta_consenso) {
	return supporta_consenso ? sizeof(Conferma) : offsetof(Conferma, consenso_carte);
}

// Dal formato piu' recente al piu' vecchio. La stessa tabella serve in invio e ricezione.
struct Formato {
	uint16_t versione;
	std::size_t byte;
};
constexpr Formato RIEPILOGHI[] = {
	{VERSIONE_STATO, sizeof(Riepilogo)},
	{VERSIONE_CONSENSO, offsetof(Riepilogo, carte_diverse)},
	{VERSIONE_TASSI, offsetof(Riepilogo, garantito)},
	{VERSIONE_SCORTE, offsetof(Riepilogo, livello_equip)},
	{0, offsetof(Riepilogo, disponibili)},
};
constexpr Formato ESITI[] = {
	{VERSIONE_STATO, sizeof(Esito)},
	{VERSIONE_CARTE, offsetof(Esito, scaduto)},
	{VERSIONE_ZENY, offsetof(Esito, carte_uniformi)},
	{VERSIONE_RITORNO, offsetof(Esito, zeny_spesi)},
	{VERSIONE_STORICO, offsetof(Esito, ritorno)},
	{0, offsetof(Esito, riuscite)},
};

template<std::size_t N>
constexpr std::size_t dimensione(const Formato (&formati)[N], uint16_t versione) {
	for (auto f : formati)
		if (versione >= f.versione)
			return f.byte;
	return 0;
}

template<std::size_t N>
constexpr bool dimensione_valida(const Formato (&formati)[N], std::size_t n) {
	for (auto f : formati)
		if (n == f.byte)
			return true;
	return false;
}

constexpr std::size_t dimensione_riepilogo(uint16_t versione) { return dimensione(RIEPILOGHI, versione); }
constexpr std::size_t dimensione_esito(uint16_t versione) { return dimensione(ESITI, versione); }

static_assert(sizeof(Lista) <= 2000 && sizeof(Riepilogo) <= 2000 && sizeof(Esito) <= 2000);
} // namespace projectnt::raffina::rete
