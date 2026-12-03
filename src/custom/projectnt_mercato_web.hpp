// Project NT: mercato, parte del web-server (pulsante "Import" della finestra del Vending).
//
// Il client salva titolo e oggetti del negozio con /MerchantStore/save e li rilegge con /MerchantStore/load.
// Con i negozi tenuti dai cloni (src/custom/projectnt_mercato.cpp) il client non sa quali oggetti c'erano
// (salva "Item": null), quindi la lista la costruisce il web-server dall'ultimo negozio chiuso del personaggio
// (tabella pnt_mercato_ultimo: oggetti non venduti e prezzi).
// Formato letto dal client (eseguibile 2022-04-06, funzioni a 0x8edb40 e 0x8eeb40):
//   {"Title": "...", "Item": [{"ID", "Count", "Identified" (bool), "RefiningLevel", "Slot_1".."Slot_4",
//     "RandomOptionCount", "RandomOptionList": [{"OptIndex", "Value", "Parm1"}], "Price"}]}
#pragma once

#include <string>
#include <nlohmann/json.hpp>

#include <common/cbasetypes.hpp>
#include <common/sql.hpp>

namespace projectnt::mercato_web {

// Oggetti dell'ultimo negozio chiuso di char_id. titolo: riempito se c'e' almeno un oggetto.
// Restituisce un array vuoto se non c'e' niente (o le tabelle del mercato mancano).
inline nlohmann::json ultimo_negozio(Sql* handle, int32 char_id, std::string& titolo) {
	nlohmann::json oggetti = nlohmann::json::array();

	if (SQL_SUCCESS != Sql_Query(handle,
			"SELECT `titolo`, `prezzo`, `nameid`, `amount`, `refine`, `identify`, `card0`, `card1`, `card2`, `card3`, "
			"`option_id0`, `option_val0`, `option_parm0`, `option_id1`, `option_val1`, `option_parm1`, "
			"`option_id2`, `option_val2`, `option_parm2`, `option_id3`, `option_val3`, `option_parm3`, "
			"`option_id4`, `option_val4`, `option_parm4` "
			"FROM `pnt_mercato_ultimo` WHERE `char_id` = %d ORDER BY `slot`", char_id)) {
		// Tabella mancante o errore: nessuna lista, il client usa quello che ha salvato lui.
		Sql_FreeResult(handle);
		return oggetti;
	}

	while (SQL_SUCCESS == Sql_NextRow(handle)) {
		auto campo = [handle](int col) -> long long {
			char* dato = nullptr;
			Sql_GetData(handle, col, &dato, nullptr);
			return dato ? strtoll(dato, nullptr, 10) : 0;
		};

		if (titolo.empty()) {
			char* dato = nullptr;
			Sql_GetData(handle, 0, &dato, nullptr);
			if (dato)
				titolo = dato;
		}

		nlohmann::json opzioni = nlohmann::json::array();
		for (int o = 0; o < 5; o++) {
			long long id = campo(10 + o * 3);
			if (id == 0)
				continue;
			opzioni.push_back({ { "OptIndex", id }, { "Value", campo(11 + o * 3) }, { "Parm1", campo(12 + o * 3) } });
		}

		oggetti.push_back({
			{ "ID", campo(2) },
			{ "Count", campo(3) },
			{ "Identified", campo(5) != 0 },
			{ "RefiningLevel", campo(4) },
			{ "Slot_1", campo(6) },
			{ "Slot_2", campo(7) },
			{ "Slot_3", campo(8) },
			{ "Slot_4", campo(9) },
			{ "RandomOptionCount", opzioni.size() },
			{ "RandomOptionList", opzioni },
			{ "Price", campo(1) },
		});
	}
	Sql_FreeResult(handle);
	return oggetti;
}

// Completa la risposta di /MerchantStore/load (Type 0 = Vending) con gli oggetti dell'ultimo negozio.
// risposta: il JSON salvato dal client ({"data": {...}}) o un oggetto vuoto se non c'era.
inline void completa_load(Sql* handle, int32 char_id, int32 store_type, nlohmann::json& risposta) {
	if (store_type != 0)
		return;
	std::string titolo;
	nlohmann::json oggetti = ultimo_negozio(handle, char_id, titolo);
	if (oggetti.empty())
		return;
	nlohmann::json& data = risposta["data"];
	if (!data.is_object())
		data = nlohmann::json::object();
	// Anche il titolo: il client salva solo con l'esito "successo", che il mercato non manda (finestra My Shop).
	data["Item"] = oggetti;
	data["Title"] = titolo;
}

}
