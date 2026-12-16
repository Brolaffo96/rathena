// Project NT: dati di 0x0CFE e 0x0CFF condivisi dal map-server e da projectnt.dll.
// Interi little endian, nessun puntatore. La DLL rimanda solo scelte e il codice del preventivo.
#pragma once

#include <cstddef>
#include <cstdint>

namespace projectnt::raffina::rete {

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
constexpr uint16_t ZC_COPIE = 54;
constexpr uint16_t CZ_SCELTA = 50, CZ_CONFERMA = 51, CZ_ANNULLA = 52, CZ_RITORNO = 53;
constexpr uint16_t ZC_LISTA = 50, ZC_PREVENTIVO = 51, ZC_ESITO = 52, ZC_RITORNO = 53;
constexpr int LIVELLI = 20, BLOCCO = 32;
constexpr char SCADUTO[] = "Refine session expired. Talk to the refiner again.";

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
	uint32_t sessione;
	struct { uint16_t posizione, riga; } copie[BLOCCO]; // solo le copie oltre la prima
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

constexpr std::size_t dimensione_riepilogo(uint16_t versione) {
	if (versione < VERSIONE_SCORTE) return offsetof(Riepilogo, disponibili);
	if (versione < VERSIONE_TASSI) return offsetof(Riepilogo, livello_equip);
	if (versione < VERSIONE_CONSENSO) return offsetof(Riepilogo, garantito);
	if (versione < VERSIONE_STATO) return offsetof(Riepilogo, carte_diverse);
	return sizeof(Riepilogo);
}

constexpr bool dimensione_riepilogo_valida(std::size_t n) {
	return n == dimensione_riepilogo(VERSIONE) || n == dimensione_riepilogo(VERSIONE_SCORTE) ||
	       n == dimensione_riepilogo(VERSIONE_TASSI) || n == dimensione_riepilogo(VERSIONE_CONSENSO) ||
	       n == dimensione_riepilogo(VERSIONE_STATO);
}

constexpr std::size_t dimensione_esito(uint16_t versione) {
	if (versione < VERSIONE_STORICO) return offsetof(Esito, riuscite);
	if (versione < VERSIONE_RITORNO) return offsetof(Esito, ritorno);
	if (versione < VERSIONE_ZENY) return offsetof(Esito, zeny_spesi);
	if (versione < VERSIONE_CARTE) return offsetof(Esito, carte_uniformi);
	if (versione < VERSIONE_STATO) return offsetof(Esito, scaduto);
	return sizeof(Esito);
}

constexpr bool dimensione_esito_valida(std::size_t n) {
	return n == dimensione_esito(0) || n == dimensione_esito(VERSIONE_STORICO) ||
	       n == dimensione_esito(VERSIONE_RITORNO) || n == dimensione_esito(VERSIONE_ZENY) ||
	       n == dimensione_esito(VERSIONE_CARTE) || n == dimensione_esito(VERSIONE_STATO);
}

static_assert(sizeof(Lista) <= 2000 && sizeof(Riepilogo) <= 2000 && sizeof(Esito) <= 2000);
} // namespace projectnt::raffina::rete
