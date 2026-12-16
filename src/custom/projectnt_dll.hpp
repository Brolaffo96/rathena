// Project NT: pacchetti fra il server e l'estensione del client (projectnt.dll, tools/projectnt/dll/).
//
// Il client di Gravity non conosce questi pacchetti: li legge e li usa solo la nostra DLL.
//  - 0x0CFE server -> DLL, 0x0CFF DLL -> server. Numeri liberi sia nel client 2022 sia in rAthena (04/12/2026).
//  - Lunghezza variabile: <id>.W <lunghezza>.W <tipo>.W <dati>. Il client 2022 legge cosi' ogni pacchetto che non
//    conosce, e la DLL lo toglie prima che il gioco lo veda.
//  - IMPORTANTE: un client SENZA la DLL, se riceve 0x0CFE, svuota la coda dei pacchetti ricevuti (perde quelli dopo).
//    Per questo il server manda 0x0CFE solo a chi si e' presentato (sd->pnt_dll != 0).
//
// Stretta di mano: appena il map-server accetta il personaggio (ZC_ACCEPT_ENTER), la DLL manda CIAO con la versione
// del protocollo e la sua versione; il server se lo segna in sd->pnt_dll e risponde BENVENUTO. A ogni cambio di
// map-server si ricomincia (sessione nuova).
//
// Prova: @pntping [testo] (GM) manda PING alla DLL, che scrive il testo sullo schermo e risponde PONG; il server
// scrive in chat il tempo di andata e ritorno.
#pragma once

#include <cstring>
#include <ctime>
#include <string>

#include <common/showmsg.hpp>
#include <common/socket.hpp>
#include <common/strlib.hpp>
#include <common/timer.hpp>

#include "map/battle.hpp"
#include "map/clif.hpp"
#include "map/homunculus.hpp"
#include "map/mercenary.hpp"
#include "map/pc.hpp"

#include "projectnt_beam.hpp"
#include "projectnt_impostazioni.hpp"
#include "projectnt_loot_mostri.hpp"
#include "projectnt_mercato.hpp"
#include "projectnt_protocollo.hpp"
#include "projectnt_multi_refiner.hpp"
#include "projectnt_raffina_pacchetti.hpp"

namespace projectnt::dll {

inline constexpr uint16 PACCHETTO_ZC = 0x0CFE; // server -> DLL
inline constexpr uint16 PACCHETTO_CZ = 0x0CFF; // DLL -> server
// Tipi DLL -> server
inline constexpr uint16 CZ_CIAO = 1; // <protocollo>.W <versione della DLL>.?B (testo)
inline constexpr uint16 CZ_PONG = 2; // <numero>.L (quello del PING)
// Catalogo del mercato (finestra della DLL, projectnt_mercato.cpp: catalogo_dll). Scheda 0 = Buy, 1 = Sell to stores.
inline constexpr uint16 CZ_CAT_CERCA = 3;   // <scheda>.B <n>.B <nameid>.L * n
inline constexpr uint16 CZ_CAT_PAGINA = 4;  // <pagina>.W
inline constexpr uint16 CZ_CAT_NEGOZIO = 5; // <npc_id>.L <store_id>.L <nameid>.L: "Open shop"
inline constexpr uint16 CZ_CAT_CONTA = 6;   // <scheda>.B <n>.B <nameid>.L * n: negozi per i suggerimenti
inline constexpr uint16 CZ_CAT_STORIA = 7;  // <nameid>.L <giorni>.B: Price history (7 o 30 giorni)
inline constexpr uint16 CZ_CAT_ABITUALI = 8; // <n>.B (<nameid>.L <raffinamento>.B) * n: mediane per la conferma
inline constexpr uint16 CZ_CAT_PREFERITI = 9; // <azione>.B [<nameid>.L <raffinamento>.B [<soglia>.L]]: 0 lista, 1 aggiungi, 2 togli,
                                              // 3 avviso di prezzo (soglia 0 = nessun avviso)
inline constexpr uint16 CZ_CAT_MIEI = 10;     // <azione>.B [<id del negozio>.L]: 0 lista, 1 chiudi, 2 modifica (My shops)
inline constexpr uint16 CZ_CAT_APRI = 15;       // <scheda>.B <nameid>.L: apri il catalogo (pulsanti Who sells / Who buys della finestra
                                                // delle informazioni di un oggetto; la ricerca la fa la DLL, il server apre come @market)
// Impostazioni dell'account (finestra Project NT Settings, projectnt_impostazioni.hpp). Chiave = 24 byte, zeri in fondo.
inline constexpr uint16 CZ_IMP_CHIEDI = 11; // <n>.B <chiave>.24B * n: valori di queste voci
inline constexpr uint16 CZ_IMP_SALVA = 12;  // <chiave>.24B <differenza dal predefinito>.L (0 = predefinito)
inline constexpr uint16 CZ_IMP_LISTA_CHIEDI = 13; // <n>.B <chiave>.24B * n: liste dell'account
inline constexpr uint16 CZ_LOOT_CERCA = 30;  // <testo>.24B: mostri per la scheda Loot (projectnt_loot_mostri.hpp)
inline constexpr uint16 CZ_LOOT_MOSTRO = 31; // <mob_id>.L: drop di un mostro
inline constexpr uint16 CZ_BEAM = 40;        // <azione>.B <nameid>.L <colore>.B: lista dei beam (projectnt_beam.hpp)
inline constexpr uint16 CZ_LATENZA = 42;     // <tick della DLL>.L: ping e ora sotto la minimappa (tools/projectnt/dll/minimappa.cpp)
inline constexpr uint16 CZ_IMP_LISTA_CAMBIA = 14; // <azione>.B (1 aggiungi, 2 togli, 3 svuota) <chiave>.24B <valore>.32B
// Tipi server -> DLL
inline constexpr uint16 ZC_BENVENUTO = 1; // <protocollo>.W <char_id>.L [ <refineui>.B ] (dalla v16)
inline constexpr uint16 ZC_PING = 2;      // <numero>.L <testo>.?B
inline constexpr uint16 ZC_CELLE = 3;     // <x>.W <y>.W <lato>.B <stato>.B * lato * lato (righe dal basso: y, y+1, ...)
inline constexpr uint16 ZC_CELLE_VIA = 4; // niente: toglie le celle
inline constexpr uint16 ZC_CAT_APRI = 5;      // <scheda>.B <testo cercato>.?B: apre la finestra del catalogo
inline constexpr uint16 ZC_CAT_RISULTATI = 6; // <scheda>.B <pagina>.W <pagine>.W <totale>.W <n>.B <riga>.136B * n
inline constexpr uint16 ZC_CAT_CONTE = 7;     // <scheda>.B <n>.B (<nameid>.L <negozi>.W <pezzi>.L) * n
inline constexpr uint16 ZC_CAT_AVVISO = 8;    // <testo>.?B: riga di stato della finestra
inline constexpr uint16 ZC_CAT_STORIA = 9;    // Price history: vedi storia_dll in projectnt_mercato.cpp
inline constexpr uint16 ZC_CAT_ZENY = 10;     // <zeny>.L <in citta'>.B: zeny del personaggio (accanto alla ricerca), 1 = mapflag town
inline constexpr uint16 ZC_CAT_COMPRABILI = 11; // <parte>.B <ultima>.B <n>.W <nameid>.L * n: oggetti che un buying
                                               // store puo' comprare (flag BuyingStore), per "Sell to stores"
inline constexpr uint16 ZC_CAT_PREFERITI = 13; // <n>.B (<nameid>.L <raff>.B <mediana>.L <venduti>.L <in vendita>.L <negozi>.W <soglia>.L) * n
inline constexpr uint16 ZC_CAT_MIEI = 14;      // <indice>.B <totale>.B <negozio> (uno per pacchetto): vedi miei_dll
inline constexpr uint16 ZC_CAT_FEE = 15;       // costo a distanza e percorso di un negozio aperto: vedi fee_dll in projectnt_mercato.cpp
inline constexpr uint16 ZC_CAT_ABITUALI = 12;  // <prossima mezzanotte, ora unix>.L <n>.B (<nameid>.L <raffinamento>.B <mediana>.L) * n
inline constexpr uint16 ZC_IMP_VALORI = 16;    // <n>.B (<chiave>.24B <differenza>.L) * n: risposta a CZ_IMP_CHIEDI
inline constexpr uint16 ZC_IMP_APRI = 17;      // <scheda>.?B: apre la finestra delle impostazioni (@settings [scheda])
inline constexpr uint16 ZC_LOOT_MOSTRI = 30; // risposta a CZ_LOOT_CERCA (projectnt_loot_mostri.hpp)
inline constexpr uint16 ZC_LOOT_DROP = 31;   // risposta a CZ_LOOT_MOSTRO
inline constexpr uint16 ZC_BEAM = 40;        // <n>.B (<nameid>.L <colore>.B) * n: risposta a CZ_BEAM
inline constexpr uint16 ZC_MIEI = 41;        // <homunculus>.L <mercenario>.L: id dei miei sulla mappa (0 = nessuno), per i
                                             // numeri di danno "solo i miei" (tools/projectnt/dll/numeri_danno.cpp)
inline constexpr uint16 ZC_LATENZA = 42;     // <tick della DLL>.L <secondi dalla mezzanotte del server>.L: risposta subito a CZ_LATENZA
inline constexpr uint16 ZC_IMP_LISTA = 18;     // <chiave>.24B <parte>.B <ultima>.B <n>.B <valore>.32B * n (50 per parte)

// Stati delle celle di ZC_CELLE (mercato: dove si puo' aprire il negozio)
inline constexpr uint8 CELLA_NIENTE = 0; // non si disegna (muro, acqua...)
inline constexpr uint8 CELLA_SI = 1;     // verde
inline constexpr uint8 CELLA_NO = 2;     // rosso
inline constexpr uint8 CELLA_SCELTA = 3; // giallo: cella scelta col primo clic (il secondo apre il negozio)

// Il giocatore ha la DLL? (versione del protocollo, 0 = no)
inline uint16 versione(const map_session_data& sd) {
	return sd.pnt_dll;
}

// Manda un pacchetto 0x0CFE (solo se il giocatore ha la DLL).
inline bool manda(map_session_data& sd, uint16 tipo, const void* dati, size_t n) {
	if (sd.pnt_dll == 0 || !session_isActive(sd.fd) || n > 2000)
		return false;
	const int32 len = static_cast<int32>(6 + n);
	WFIFOHEAD(sd.fd, len);
	WFIFOW(sd.fd, 0) = PACCHETTO_ZC;
	WFIFOW(sd.fd, 2) = static_cast<uint16>(len);
	WFIFOW(sd.fd, 4) = tipo;
	if (n > 0)
		memcpy(WFIFOP(sd.fd, 6), dati, n);
	WFIFOSET(sd.fd, len);
	return true;
}

// Id del mio homunculus e del mio mercenario quando sono sulla mappa (chiamata da clif_pnt_miei quando uno dei due entra
// o esce da una mappa). Si manda solo se cambiano rispetto all'ultimo invio (sd.pnt_miei).
inline void manda_miei(map_session_data& sd) {
	if (sd.pnt_dll == 0)
		return;
	uint32 ids[2] = {
		(sd.hd != nullptr && sd.hd->prev != nullptr) ? static_cast<uint32>(sd.hd->id) : 0,
		(sd.md != nullptr && sd.md->prev != nullptr) ? static_cast<uint32>(sd.md->id) : 0,
	};
	if (ids[0] == sd.pnt_miei[0] && ids[1] == sd.pnt_miei[1])
		return;
	if (manda(sd, ZC_MIEI, ids, sizeof(ids))) {
		sd.pnt_miei[0] = ids[0];
		sd.pnt_miei[1] = ids[1];
	}
}

inline bool manda_ping(map_session_data& sd, const char* testo) {
	char dati[4 + 200] = {};
	uint32 numero = static_cast<uint32>(gettick());
	memcpy(dati, &numero, 4);
	size_t t = strnlen(testo, 199);
	memcpy(dati + 4, testo, t);
	return manda(sd, ZC_PING, dati, 4 + t + 1);
}

// Celle colorate intorno al giocatore: quadrato lato x lato con l'angolo in basso a sinistra in (x, y).
inline bool manda_celle(map_session_data& sd, int16 x, int16 y, uint8 lato, const uint8* stati) {
	char dati[5 + 29 * 29] = {};
	if (lato == 0 || lato > 29)
		return false;
	memcpy(dati, &x, 2);
	memcpy(dati + 2, &y, 2);
	dati[4] = static_cast<char>(lato);
	memcpy(dati + 5, stati, static_cast<size_t>(lato) * lato);
	return manda(sd, ZC_CELLE, dati, 5 + static_cast<size_t>(lato) * lato);
}

inline bool togli_celle(map_session_data& sd) {
	return manda(sd, ZC_CELLE_VIA, nullptr, 0);
}

// Apre la finestra Project NT Settings (scheda: nome di una scheda, vuoto = l'ultima aperta). false = DLL assente o vecchia.
inline bool apri_impostazioni(map_session_data& sd, const char* scheda) {
	if (sd.pnt_dll < 4)
		return false;
	char dati[64] = {};
	size_t t = scheda != nullptr ? strnlen(scheda, 62) : 0;
	if (t > 0)
		memcpy(dati, scheda, t);
	return manda(sd, ZC_IMP_APRI, dati, t + 1);
}

// Una lista dell'account alla DLL, a parti da 50 (anche vuota: una parte con n = 0)
inline void manda_lista(map_session_data& sd, const char* chiave) {
	const auto& v = impostazioni::lista(impostazioni::proprietario(sd, chiave), chiave) /* "pg_": del personaggio */;
	size_t parti = std::max<size_t>(1, (v.size() + 49) / 50);
	for (size_t p = 0; p < parti; p++) {
		char dati[24 + 3 + 50 * 32] = {};
		strncpy(dati, chiave, 24);
		size_t da = p * 50, n = std::min<size_t>(50, v.size() - std::min(v.size(), da));
		dati[24] = static_cast<char>(p);
		dati[25] = p + 1 == parti ? 1 : 0;
		dati[26] = static_cast<char>(n);
		for (size_t k = 0; k < n; k++)
			strncpy(dati + 27 + k * 32, v[da + k].c_str(), 32);
		manda(sd, ZC_IMP_LISTA, dati, 27 + n * 32);
	}
}

// Pacchetto 0x0CFF dalla DLL (registrato in packetdb_readdb, accettato anche prima che il personaggio sia sulla mappa).
inline void ricevi(int32 fd, map_session_data* sd) {
	if (sd == nullptr)
		return;
	const uint16 len = RFIFOW(fd, 2);
	if (len < 6)
		return;
	const uint16 tipo = RFIFOW(fd, 4);
	switch (tipo) {
		case raffina::rete::CZ_SCELTA:
		case raffina::rete::CZ_CONFERMA:
		case raffina::rete::CZ_ANNULLA:
		case raffina::rete::CZ_RITORNO:
		case raffina::rete::CZ_CLASSICO:
			if (sd->state.active && sd->pnt_dll >= raffina::rete::VERSIONE)
				raffina::ricevi(*sd, tipo, RFIFOP(fd, 6), len - 6);
			break;
		case CZ_CIAO: {
			if (len < 8)
				return;
			uint16 protocollo = RFIFOW(fd, 6);
			char versione_dll[16] = {};
			size_t n = len - 8;
			if (n > sizeof(versione_dll) - 1)
				n = sizeof(versione_dll) - 1;
			memcpy(versione_dll, RFIFOP(fd, 8), n);
			const uint16 versione = protocollo != 0 ? protocollo : 1;
			if (sd->pnt_dll != versione)
				sd->pnt_raffina.reset(); // Una conferma deve usare il protocollo del preventivo.
			sd->pnt_dll = versione;
			ShowInfo("Project NT: account %d usa la DLL %s (protocollo %d).\n", sd->status.account_id, versione_dll, protocollo);
			char benvenuto[7];
			uint16 nostro = PROTOCOLLO;
			uint32 char_id = sd->status.char_id;
			memcpy(benvenuto, &nostro, 2);
			memcpy(benvenuto + 2, &char_id, 4);
			benvenuto[6] = battle_config.feature_refineui ? 1 : 0;
			manda(*sd, ZC_BENVENUTO, benvenuto, versione >= raffina::rete::VERSIONE_CLASSICO ? sizeof(benvenuto) : 6);
			sd->pnt_miei[0] = sd->pnt_miei[1] = UINT32_MAX; // sessione nuova della DLL: rimanda sempre
			manda_miei(*sd);
			break;
		}
		case CZ_PONG: {
			if (len < 10 || sd->state.active == 0)
				return;
			uint32 numero = RFIFOL(fd, 6);
			char msg[128];
			safesnprintf(msg, sizeof(msg), "Project NT DLL: risposta arrivata in %u ms.", static_cast<uint32>(gettick()) - numero);
			clif_displaymessage(fd, msg);
			break;
		}
		case CZ_CAT_CERCA:
		case CZ_CAT_PAGINA:
		case CZ_CAT_NEGOZIO:
		case CZ_CAT_CONTA:
		case CZ_CAT_STORIA:
		case CZ_CAT_ABITUALI:
		case CZ_CAT_PREFERITI:
		case CZ_CAT_MIEI:
		case CZ_CAT_APRI:
			projectnt::mercato::catalogo_dll(*sd, tipo, static_cast<const uint8*>(RFIFOP(fd, 6)), len - 6);
			break;
		case CZ_IMP_CHIEDI: {
			// Risposta solo con le variabili dell'account caricate: se non lo sono ancora la DLL richiede dopo un po'
			if (len < 7 || !sd->vars_ok)
				return;
			int32 n = RFIFOB(fd, 6);
			if (n > impostazioni::VOCI_MAX || len < 7 + n * 24)
				return;
			char risposta[1 + impostazioni::VOCI_MAX * 28] = {};
			int32 k = 0;
			for (int32 i = 0; i < n; i++) {
				char chiave[25] = {};
				memcpy(chiave, RFIFOP(fd, 7 + i * 24), 24);
				if (!impostazioni::chiave_ok(chiave, strnlen(chiave, 24)))
					continue;
				int32 d = impostazioni::differenza(*sd, chiave);
				memcpy(risposta + 1 + k * 28, chiave, 24);
				memcpy(risposta + 1 + k * 28 + 24, &d, 4);
				k++;
			}
			risposta[0] = static_cast<char>(k);
			manda(*sd, ZC_IMP_VALORI, risposta, 1 + static_cast<size_t>(k) * 28);
			break;
		}
		case CZ_IMP_SALVA: {
			if (len < 6 + 28 || !sd->vars_ok)
				return;
			char chiave[25] = {};
			memcpy(chiave, RFIFOP(fd, 6), 24);
			if (!impostazioni::chiave_ok(chiave, strnlen(chiave, 24)))
				return;
			int32 d = static_cast<int32>(RFIFOL(fd, 30));
			impostazioni::salva(*sd, chiave, d); // 0 = la variabile si cancella; "pg_..." sul personaggio
			impostazioni::avvisa(*sd, chiave);
			break;
		}
		case CZ_IMP_LISTA_CHIEDI: {
			if (len < 7)
				return;
			int32 n = RFIFOB(fd, 6);
			if (n > impostazioni::VOCI_MAX || len < 7 + n * 24)
				return;
			for (int32 i = 0; i < n; i++) {
				char chiave[25] = {};
				memcpy(chiave, RFIFOP(fd, 7 + i * 24), 24);
				if (impostazioni::chiave_ok(chiave, strnlen(chiave, 24)))
					manda_lista(*sd, chiave);
			}
			break;
		}
		case CZ_IMP_LISTA_CAMBIA: {
			if (len < 6 + 1 + 24 + 32)
				return;
			uint8 azione = RFIFOB(fd, 6);
			char chiave[25] = {}, valore[33] = {};
			memcpy(chiave, RFIFOP(fd, 7), 24);
			memcpy(valore, RFIFOP(fd, 31), 32);
			if (!impostazioni::chiave_ok(chiave, strnlen(chiave, 24)))
				return;
			if (azione != 3 && !impostazioni::valore_ok(valore, strnlen(valore, 32)))
				return;
			if (impostazioni::cambia_lista(impostazioni::proprietario(*sd, chiave), azione, chiave, valore))
				impostazioni::avvisa(*sd, chiave);
			manda_lista(*sd, chiave); // la DLL mostra sempre quello che c'e' davvero sul server
			break;
		}
		case CZ_LOOT_CERCA:
		case CZ_LOOT_MOSTRO: { // scheda Loot: ricerca dei mostri e loro drop
			std::vector<char> r;
			if (sd->state.active && loot_mostri::rispondi(*sd, tipo, RFIFOP(fd, 6), len - 6, CZ_LOOT_CERCA, CZ_LOOT_MOSTRO, r))
				manda(*sd, tipo == CZ_LOOT_CERCA ? ZC_LOOT_MOSTRI : ZC_LOOT_DROP, r.data(), r.size());
			break;
		}
		case CZ_LATENZA: { // Interface > Minimap: si risponde subito (la DLL misura il tempo di andata e ritorno)
			if (len < 10)
				return;
			char r[8];
			uint32 tick = RFIFOL(fd, 6);
			time_t adesso = time(nullptr);
			struct tm ora;
#ifdef _WIN32
			localtime_s(&ora, &adesso);
#else
			localtime_r(&adesso, &ora);
#endif
			uint32 secondi = static_cast<uint32>(ora.tm_hour * 3600 + ora.tm_min * 60 + ora.tm_sec);
			memcpy(r, &tick, 4);
			memcpy(r + 4, &secondi, 4);
			manda(*sd, ZC_LATENZA, r, sizeof(r));
			break;
		}
		case CZ_BEAM: { // scheda Beams: lista personale con il colore di ogni oggetto
			std::vector<char> r;
			if (beam::rispondi(*sd, RFIFOP(fd, 6), len - 6, r))
				manda(*sd, ZC_BEAM, r.data(), r.size());
			break;
		}
		default:
			ShowWarning("Project NT: pacchetto della DLL di tipo sconosciuto %d (account %d).\n", tipo, sd->status.account_id);
			break;
	}
}

} // namespace projectnt::dll
