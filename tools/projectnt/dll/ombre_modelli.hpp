// Project NT: modelli della mappa per le ombre del sole (fase 4c, ombre_modelli.cpp)
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct OmbreModelliTex {
	std::string nome;
	int w = 0, h = 0;
	std::vector<uint8_t> alfa; // vuota = texture opaca
};

// vertici nel mondo, OMBRE_FLOAT float ciascuno (x, y, z, u, v, oggetto), 3 per triangolo. oggetto = indice
// dell'oggetto nell'RSW (fra tutti gli oggetti, come in analizza di motore_luci.cpp), -1 = terreno: la luce di una
// lampada non fa ombra con la lampada stessa (motore_dispositivo.cpp, ombre dei fuochi)
const int OMBRE_FLOAT = 6;
struct OmbreModelli {
	std::vector<OmbreModelliTex> tex;
	std::vector<std::vector<float>> v; // per texture con trasparenza (stesso indice di tex; vuoti per quelle opache)
	std::vector<float> opachi;         // tutti i triangoli con texture opache
	std::vector<float> terreno;        // terreno dal GND (pavimenti e muri): solo per le ombre dei fuochi
	int modelli = 0, modelli_falliti = 0, istanze = 0;
	bool modelli_ok = false;           // modelli dell'RSW letti (altrimenti si raccolgono quelli inquadrati)
	int celle = 0;                     // celle del terreno lette (0 = GND non letto)
};

// Struttura di un RSW 2.x (2.1 fino a 2.6, come roBrowser): dove stanno la luce globale e gli oggetti
struct RswStruttura {
	int versione = 0;      // 21 = 2.1, 26 = 2.6
	size_t luce = 0;       // longitudine, latitudine, diffusa, ambiente
	size_t oggetti = 0;    // numero degli oggetti, poi gli oggetti
	size_t extra_modello = 0; // byte in piu' nei modelli (2.6 dalla build 186), dopo i primi 52
	size_t suono = 192;    // grandezza di un suono (oggetto 3): 188 prima della 2.0 (niente durata del giro)
};
bool rsw_struttura(const uint8_t* d, size_t n, RswStruttura& s);

bool ombre_modelli_da_rsw_sicuro(const uint8_t* d, size_t n, OmbreModelli& out);

// Altezza del terreno della mappa (GND): per ogni cella il punto piu' alto (y in giu'), NAN = cella vuota
struct TerrenoAltezze {
	int w = 0, h = 0;
	float zoom = 10.0f;
	std::vector<float> alto;
	// parte del terreno disegnato in ombra nella lightmap di Gravity (texel della parte "ombra" sotto 200, celle in
	// alto): le ombre del sole che Gravity ha dipinto (0 = niente, 1 = tutto). Vedi ombre_dipinte in motore_luci.cpp
	float ombra = 0.0f;
};
bool terreno_altezze_da_rsw(const uint8_t* d, size_t n, TerrenoAltezze& t);
