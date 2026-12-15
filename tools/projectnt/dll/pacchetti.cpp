// Project NT: pacchetti fra il server e la DLL (lato server: src/custom/projectnt_dll.hpp, stessi numeri e tipi).
//
// - 0x0CFE server -> DLL, 0x0CFF DLL -> server: <id>.W <lunghezza>.W <tipo>.W <dati>.
// - Ricezione: si aggancia la funzione del client che prende il prossimo pacchetto intero dalla coda
//   (CRagConnection::RecvPacket, 0x90b560). Se e' un nostro 0x0CFE lo si gestisce qui e si passa al pacchetto dopo:
//   il gioco non lo vede mai. (Il client 2022 legge un pacchetto sconosciuto come pacchetto a lunghezza variabile,
//   ma se il gioco lo riceve svuota la coda: per questo va tolto prima.)
// - Invio: CRagConnection::SendPacket (0x90b6c0), la stessa funzione che usa il client per tutti i suoi pacchetti.
//   E' agganciata anche lei: l'acquisto nei negozi (0x0801) passa dalla conferma (conferma.cpp).
// - Stretta di mano: quando arriva ZC_ACCEPT_ENTER (0x02EB, il map-server ha accettato il personaggio) si manda CIAO.
//
// Indirizzi (eseguibile 2022-04-06, trovati il 04/12/2026, appunti in tools/projectnt/client/note_dll.md):
// - 0x90bac0  CRagConnection::instanceR(), cdecl, restituisce la connessione
// - 0x90b560  CRagConnection::RecvPacket(char* buf, int* len) -> bool, thiscall, ret 8
// - 0x90b6c0  CRagConnection::SendPacket(int len, char* buf) -> bool, thiscall, ret 8 (cambia l'id nel buffer)
// - 0x7a0570  CGameMode::PollNetworkStatus: RecvPacket in un ciclo, buffer globale 0x1121a10, poi switch sull'id;
//             un id fuori dallo switch va a 0x7aab1f -> 0x90b650 (svuota la coda)
#include "projectnt.hpp"
#include "../../../src/custom/projectnt_raffina_pacchetti.hpp"

#include <cstring>

void beam_benvenuto();                                         // voci_beam.cpp: scheda Beams
void beam_pacchetto(uint16_t tipo, const char* dati, int n); // voci_beam.cpp: ZC_BEAM

namespace {

const uint16_t PACCHETTO_ZC = 0x0CFE;
const uint16_t PACCHETTO_CZ = 0x0CFF;
const uint16_t PROTOCOLLO = 12; // 2: catalogo, 3: costo a distanza, 4: impostazioni, 5: liste e voci, 6: raffinazione, 7: storico, 8: ritorno alla lista, 9: scorte, 10: copie, 11: Zeny spesi, 12: tassi per livello
// ZC_ACCEPT_ENTER: con PACKETVER 20220406 rAthena manda 0x02EB (0x0A18 solo per i client 2014-2016, 0x0073 i vecchi)
const uint16_t ZC_ACCEPT_ENTER[] = { 0x02EB, 0x0A18, 0x0073 };
const uint16_t EFST_SKE = 160; // notte (src/map/status.hpp, enum efst_type)

const uint16_t CZ_CIAO = 1, CZ_PONG = 2;
const uint16_t ZC_BENVENUTO = 1, ZC_PING = 2, ZC_CELLE = 3, ZC_CELLE_VIA = 4;
const uint16_t ZC_CAT_APRI = 5, ZC_CAT_RISULTATI = 6, ZC_CAT_CONTE = 7, ZC_CAT_AVVISO = 8, ZC_CAT_STORIA = 9, ZC_CAT_ZENY = 10,
               ZC_CAT_COMPRABILI = 11, ZC_CAT_ABITUALI = 12, ZC_CAT_PREFERITI = 13, ZC_CAT_MIEI = 14,
               ZC_CAT_FEE = 15, ZC_IMP_VALORI = 16, ZC_IMP_APRI = 17, ZC_IMP_LISTA = 18;
const uint16_t ZC_LOOT_MOSTRI = 30, ZC_LOOT_DROP = 31; // scheda Loot: ricerca dei mostri (loot_mostri.cpp)
const uint16_t ZC_BEAM = 40; // scheda Beams: lista personale (voci_beam.cpp)
const uint16_t ZC_MIEI = 41; // id del mio homunculus e mercenario (numeri_danno.cpp)

const uintptr_t CONNESSIONE = 0x90bac0;
const uintptr_t RECV_PACKET = 0x90b560;
const uint8_t RECV_PACKET_BYTE[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x18 }; // push ebp; mov ebp,esp; sub esp,0x18
const uintptr_t SEND_PACKET = 0x90b6c0;
const uint8_t SEND_PACKET_BYTE[] = { 0x55, 0x8b, 0xec, 0x56, 0x8b, 0xf1 };

using tConnessione = void*(__cdecl*)();
using tRecvPacket = bool(__thiscall*)(void* conn, char* buf, int* len);
using tSendPacket = bool(__thiscall*)(void* conn, int len, char* buf);
tRecvPacket g_recv = nullptr;
tSendPacket g_send = nullptr; // SendPacket originale (agganciata per la conferma d'acquisto)
bool g_invio_ok = false;

// Connessione persa (05/12/2026: dopo un crash del server il catalogo restava aperto sopra il login).
// Si aggancia recv di ws2_32 (l'eseguibile la importa per numero, 16): 0 = il server ha chiuso, -1 con un errore di
// connessione = caduta. Il controllo vero lo fa interfaccia.cpp, al fotogramma dopo.
using tWsRecv = int(__stdcall*)(uintptr_t s, char* buf, int len, int flags);
tWsRecv g_ws_recv = nullptr;
volatile LONG g_persa = 0;

int __stdcall mio_ws_recv(uintptr_t s, char* buf, int len, int flags)
{
	int r = g_ws_recv(s, buf, len, flags);
	if (r == 0 && len > 0) {
		InterlockedExchange(&g_persa, 1);
	} else if (r < 0) {
		DWORD e = GetLastError(); // = WSAGetLastError
		// WSAENETRESET, WSAECONNABORTED, WSAECONNRESET, WSAESHUTDOWN, WSAETIMEDOUT
		if (e == 10052 || e == 10053 || e == 10054 || e == 10058 || e == 10060)
			InterlockedExchange(&g_persa, 1);
		SetLastError(e);
	}
	return r;
}

template <typename T>
T leggi(const char* p, int offset)
{
	T v;
	memcpy(&v, p + offset, sizeof(T));
	return v;
}

void ricevuto(const char* buf, int len)
{
	if (len < 6)
		return;
	uint16_t tipo = leggi<uint16_t>(buf, 4);
	switch (tipo) {
		case ZC_BENVENUTO: {
			pnt_log("pacchetti: il server ha risposto (protocollo %u)", len >= 8 ? leggi<uint16_t>(buf, 6) : 0);
			// si chiedono le voci dell'account; il char_id (dal protocollo 5) per le voci del personaggio
			uint32_t char_id = len >= 12 ? leggi<uint32_t>(buf, 8) : 0;
			impostazioni_benvenuto(len >= 8 ? leggi<uint16_t>(buf, 6) : 0, char_id);
			raffina_benvenuto(char_id);
			beam_benvenuto(); // voci_beam.cpp: la lista dei beam si richiede (magari e' un altro account)
			break;
		}
		case ZC_PING: {
			if (len < 10)
				return;
			uint32_t numero = leggi<uint32_t>(buf, 6);
			char testo[201] = {};
			int n = len - 10;
			if (n > 200)
				n = 200;
			memcpy(testo, buf + 10, n);
			pnt_log("pacchetti: ping dal server: \"%s\"", testo);
			pnt_avviso(testo, 5000);
			pnt_manda(CZ_PONG, &numero, sizeof(numero));
			break;
		}
		case ZC_CELLE:
			celle_ricevute(buf + 6, len - 6);
			break;
		case ZC_CELLE_VIA:
			celle_via();
			break;
		case ZC_CAT_APRI:
		case ZC_CAT_RISULTATI:
		case ZC_CAT_CONTE:
		case ZC_CAT_AVVISO:
		case ZC_CAT_STORIA:
		case ZC_CAT_ZENY:
		case ZC_CAT_COMPRABILI:
		case ZC_CAT_ABITUALI:
		case ZC_CAT_PREFERITI:
		case ZC_CAT_MIEI:
			catalogo_pacchetto(tipo, buf + 6, len - 6);
			pnt_ridisegna();
			break;
		case ZC_IMP_VALORI:
		case ZC_IMP_APRI:
		case ZC_IMP_LISTA:
			impostazioni_pacchetto(tipo, buf + 6, len - 6);
			break;
		case ZC_LOOT_MOSTRI:
		case ZC_LOOT_DROP:
			loot_mostri_pacchetto(tipo, buf + 6, len - 6);
			break;
		case ZC_MIEI:
			numeri_danno_miei(buf + 6, len - 6);
			break;
		case ZC_BEAM:
			beam_pacchetto(tipo, buf + 6, len - 6);
			break;
		case projectnt::raffina::rete::ZC_LISTA:
		case projectnt::raffina::rete::ZC_PREVENTIVO:
		case projectnt::raffina::rete::ZC_ESITO:
		case projectnt::raffina::rete::ZC_RITORNO:
		case projectnt::raffina::rete::ZC_COPIE:
			raffina_pacchetto(tipo, buf + 6, len - 6);
			break;
		case ZC_CAT_FEE:
			conferma_fee(buf + 6, len - 6);
			pnt_ridisegna();
			break;
		default:
			pnt_log("pacchetti: tipo sconosciuto %u (DLL vecchia?)", tipo);
			break;
	}
}

void manda_ciao()
{
	char dati[2 + 16] = {};
	memcpy(dati, &PROTOCOLLO, 2);
	const char* v = pnt_versione();
	size_t n = strlen(v);
	if (n > 15)
		n = 15;
	memcpy(dati + 2, v, n);
	bool ok = pnt_manda(CZ_CIAO, dati, 2 + n);
	pnt_log("pacchetti: entrati nel map-server, CIAO %s", ok ? "mandato" : "NON mandato");
}

// Solo il menu del fabbro. Lascia al client la normale gestione degli altri close2.
uint32_t fabbro = 0;
bool scelta_fabbro = false;

bool dialogo_fabbro(uint16_t id, const char* buf, int n)
{
	if (id == 0xb4 || id == 0xb7 || id == 0x91 || id == 0x92 || id == 0xac7) {
		constexpr char menu[] = "Yes, a single item:Yes, multiple items";
		fabbro = id == 0xb7 && n == 8 + sizeof(menu) && !memcmp(buf + 8, menu, sizeof(menu))
			? leggi<uint32_t>(buf, 4) : 0;
		scelta_fabbro = false;
	}
	if (id != 0xb6 || !fabbro)
		return false;
	const uint32_t npc = fabbro;
	fabbro = 0;
	if (!scelta_fabbro || n != 6 || leggi<uint32_t>(buf, 2) != npc)
		return false;

	// Client 2022: lo stesso messaggio del tasto Close. Chiude dialogo e menu,
	// libera il mouse e invia CZ_CLOSE_DIALOG per riprendere lo script.
	using Messaggio = int(__thiscall*)(void*, int, uint32_t, int, int, int);
	__try {
		auto modo = *reinterpret_cast<void**>(0xe8e304);
		if (!modo || *reinterpret_cast<uintptr_t*>(modo) != 0xd3246c)
			return false;
		// voci_mostri puo' aver gia' agganciato SendMsg.
		auto invia = (*reinterpret_cast<Messaggio**>(modo))[6];
		invia(modo, 0x59, npc, 0, 0, 0);
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

// thiscall imitata con fastcall: "this" arriva in ecx, edx non si usa
bool __fastcall mio_recv(void* conn, void* /*edx*/, char* buf, int* len)
{
	for (;;) {
		int n = 0;
		if (!g_recv(conn, buf, &n))
			return false;
		if (len != nullptr)
			*len = n;
		uint16_t id = leggi<uint16_t>(buf, 0);
		if (dialogo_fabbro(id, buf, n))
			continue;
		if (id == PACCHETTO_ZC) {
			__try {
				ricevuto(buf, n);
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				pnt_log("pacchetti: errore nel gestire un pacchetto del server (0x%08lX)", GetExceptionCode());
			}
			continue; // il gioco non deve vederlo: si prende il pacchetto dopo
		}
		// Notte (motore_luci.cpp, fase 2): stato EFST_SKE (160) mandato solo a se stessi, <id>.W <stato>.W <aid>.L
		// <acceso>.B ... (ZC_MSG_STATE_CHANGE 0x0196 e le versioni coi tempi 0x043F / 0x0983). Col motore New la notte
		// la disegna il motore: il client non deve vederla (velo rosa di Gravity).
		if ((id == 0x0196 || id == 0x043F || id == 0x0983) && n >= 9 && leggi<uint16_t>(buf, 2) == EFST_SKE) {
			if (motore_notte(buf[8] != 0))
				continue;
		}
		for (uint16_t a : ZC_ACCEPT_ENTER)
			if (id == a) {
				motore_notte(false); // entrando in mappa il server rimanda la notte se c'e'
				manda_ciao();
				motore_d3d11_in_gioco(); // motore_superfici.cpp: l'avvio col motore nuovo si conferma da qui
			}
		__try {
			conferma_visto(buf, n); // lista del negozio e zeny (per la conferma d'acquisto)
			opacita_pacchetto(buf, n); // skill usate: opacita' delle loro animazioni (effetti_opacita.cpp)
			// Cambio di mappa (ZC_NPCACK_MAPMOVE 0x0091, ZC_NPCACK_SERVERMOVE 0x0092 / 0x0AC7): le finestre nostre si
			// chiudono, altrimenti restavano sopra la schermata di caricamento (Simone, 05/12/2026); riaprendole si
			// aggiornano.
			if (id == 0x0091 || id == 0x0092 || id == 0x0AC7) {
				catalogo_chiudi();
				conferma_chiudi();
				impostazioni_chiudi(); // anche Project NT Settings (Simone, 06/12/2026)
				raffina_chiudi();
			}
		} __except (EXCEPTION_EXECUTE_HANDLER) {
		}
		return true;
	}
}

bool __fastcall mio_send(void* conn, void* /*edx*/, int len, char* buf)
{
	bool fermato = false;
	__try {
		if (fabbro && buf && len == 7 && leggi<uint16_t>(buf, 0) == 0xb8)
			scelta_fabbro = leggi<uint32_t>(buf, 2) == fabbro && (buf[6] == 1 || buf[6] == 2);
		// CZ_ITEM_THROW2 (client 2022): termina il trascinamento senza gettare l'oggetto a terra.
		POINT rilascio;
		if (buf && len == 6 && leggi<uint16_t>(buf, 0) == 0x0363 && pnt_annulla_scarto(rilascio)) {
			fermato = true;
			raffina_rilascia(rilascio.x, rilascio.y, leggi<uint16_t>(buf, 2));
			return true;
		}
		fermato = buf != nullptr && conferma_intercetta(buf, len);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		// Anche se la selezione fallisce, non inoltrare lo scarto al server.
		if (fermato)
			return true;
	}
	if (fermato)
		return true; // lo mandera' la conferma (pnt_manda_grezzo)
	return g_send(conn, len, buf);
}

bool manda_vero(int len, char* buf)
{
	void* conn = reinterpret_cast<tConnessione>(CONNESSIONE)();
	if (conn == nullptr)
		return false;
	if (g_send != nullptr)
		return g_send(conn, len, buf);
	return reinterpret_cast<tSendPacket>(SEND_PACKET)(conn, len, buf);
}

} // namespace

bool pnt_connessione_persa()
{
	return InterlockedExchange(&g_persa, 0) != 0;
}

bool pnt_manda_grezzo(const char* dati, int len)
{
	if (!g_invio_ok || len < 2 || len > 4096)
		return false;
	char buf[4096];
	memcpy(buf, dati, len); // SendPacket cambia l'id nel buffer: si passa una copia
	return manda_vero(len, buf);
}

bool pnt_manda(uint16_t tipo, const void* dati, size_t n)
{
	if (!g_invio_ok || n > 2000)
		return false;
	char buf[6 + 2000];
	uint16_t len = static_cast<uint16_t>(6 + n);
	memcpy(buf, &PACCHETTO_CZ, 2);
	memcpy(buf + 2, &len, 2);
	memcpy(buf + 4, &tipo, 2);
	if (n > 0)
		memcpy(buf + 6, dati, n);
	return manda_vero(len, buf);
}

void pacchetti_avvio()
{
	// L'invio si usa senza agganciarlo: si controlla solo che la funzione sia quella attesa.
	g_invio_ok = memcmp(reinterpret_cast<void*>(SEND_PACKET), SEND_PACKET_BYTE, sizeof(SEND_PACKET_BYTE)) == 0;
	if (!g_invio_ok) {
		pnt_log("pacchetti: SendPacket inattesa a 0x%08X, modulo spento", static_cast<unsigned>(SEND_PACKET));
		return;
	}
	g_recv = reinterpret_cast<tRecvPacket>(pnt_aggancia(RECV_PACKET, RECV_PACKET_BYTE, sizeof(RECV_PACKET_BYTE),
	                                                    reinterpret_cast<void*>(&mio_recv), "pacchetti (RecvPacket)"));
	if (g_recv == nullptr) {
		g_invio_ok = false; // senza ricezione niente CIAO: il server non mandera' nulla
		return;
	}
	HMODULE ws = GetModuleHandleA("ws2_32.dll");
	bool ok = ws != nullptr && pnt_aggancia_iat(reinterpret_cast<void*>(GetProcAddress(ws, "recv")), reinterpret_cast<void*>(&mio_ws_recv),
	                                            reinterpret_cast<void**>(&g_ws_recv));
	pnt_log("pacchetti: recv di ws2_32 %s", ok ? "agganciata (connessione persa)" : "NON trovata negli import");
	// Invio agganciato per la conferma d'acquisto (conferma.cpp). Se non riesce si manda lo stesso, senza conferma.
	g_send = reinterpret_cast<tSendPacket>(pnt_aggancia(SEND_PACKET, SEND_PACKET_BYTE, sizeof(SEND_PACKET_BYTE),
	                                                    reinterpret_cast<void*>(&mio_send), "pacchetti (SendPacket)"));
}
