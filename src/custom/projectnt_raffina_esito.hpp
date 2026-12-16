// Project NT: esito della raffinazione condiviso tra finestra e dialogo.
#pragma once

#include "projectnt_raffina_pacchetti.hpp"
#include <array>
#include <map>
#include <algorithm>
#include <iterator>
#include <cstdint>
#include <string>

namespace projectnt::raffina {

struct Passo {
	uint16_t probabilita; // su 10000
	uint32_t materiale;
	uint32_t zeny;

	bool operator==(const Passo& altro) const {
		return probabilita == altro.probabilita && materiale == altro.materiale && zeny == altro.zeny;
	}
};
using Passi = std::array<Passo, rete::LIVELLI>;

inline bool completato(const rete::Esito& e) {
	return e.riuscite || std::any_of(std::begin(e.rotte), std::end(e.rotte), [](uint16_t n) { return n != 0; });
}

struct Consumo {
	std::map<uint32_t, int32_t> materiali;
	int64_t zeny = 0;

	void aggiungi(const Passo& passo) {
		zeny += passo.zeny;
		if (passo.materiale)
			++materiali[passo.materiale];
	}
};

// Un solo tiro per copia. Il costo comprende il passo fallito e si ferma alla prima rottura.
inline bool risolvi(const Passi& passi, int da, int obiettivo, double tiro, Consumo& consumo, rete::Esito& esito) {
	double soglia = 1;
	for (int k = da; k < obiettivo; ++k) {
		const auto& passo = passi[k];
		consumo.aggiungi(passo);
		soglia *= passo.probabilita / 10000.0;
		if (tiro >= soglia) {
			++esito.rotte[k];
			return false;
		}
		if (passo.probabilita < 10000)
			++esito.raggiunte[k];
	}
	++esito.riuscite;
	return true;
}

inline std::string riepilogo(size_t totale, size_t riuscite, int da, int obiettivo) {
	return "Total " + std::to_string(totale) + "    Succeeded " + std::to_string(riuscite) +
	       "\nDestroyed " + std::to_string(totale - riuscite) + "    From +" + std::to_string(da) + " to +" + std::to_string(obiettivo);
}

inline std::string ricevuta_zeny(int64_t massimo, uint32_t spesi) {
	auto importo = [](int64_t n) {
		auto testo = std::to_string(n);
		for (auto i = testo.size(); i > 3; i -= 3)
			testo.insert(i - 3, ",");
		return testo;
	};
	return "Zeny: " + importo(spesi) + " spent, " + importo(massimo - spesi) + " kept";
}

} // namespace projectnt::raffina
