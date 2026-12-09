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

// vertici nel mondo, 5 float ciascuno (x, y, z, u, v), 3 per triangolo
struct OmbreModelli {
	std::vector<OmbreModelliTex> tex;
	std::vector<std::vector<float>> v; // per texture con trasparenza (stesso indice di tex; vuoti per quelle opache)
	std::vector<float> opachi;         // tutti i triangoli con texture opache
	int modelli = 0, modelli_falliti = 0, istanze = 0;
};

// Struttura di un RSW 2.x (2.1 fino a 2.6, come roBrowser): dove stanno la luce globale e gli oggetti
struct RswStruttura {
	int versione = 0;      // 21 = 2.1, 26 = 2.6
	size_t luce = 0;       // longitudine, latitudine, diffusa, ambiente
	size_t oggetti = 0;    // numero degli oggetti, poi gli oggetti
	size_t extra_modello = 0; // byte in piu' nei modelli (2.6 dalla build 186), dopo i primi 52
};
bool rsw_struttura(const uint8_t* d, size_t n, RswStruttura& s);

bool ombre_modelli_da_rsw_sicuro(const uint8_t* d, size_t n, OmbreModelli& out);
