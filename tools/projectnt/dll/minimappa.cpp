// Project NT: minimappa (Interface > Minimap, gruppo N di tools/projectnt/client/impostazioni_piano.md).
//
// 1) Minimap size. La minimappa in alto a destra non e' una finestra: la disegna CGameMode (0x76d120) come un
//    quadrato di 128 pixel a 16 pixel dal bordo destro e da quello in alto; i segnalini (freccia, party, gilda, boss,
//    warp...) li mette 0x76e220 con gli stessi numeri. Sopra c'e' una finestra trasparente (UIMinimapZoomWnd, id 0xE,
//    [gestore + 0x1a8]) con le coordinate e i pulsanti +/- in basso, creata in MakeWindow (0x637944) con
//    Resize(128, 140) e Move(larghezza dello schermo - 145, 17). Tutti questi numeri si cambiano qui:
//    - istruzioni (valori immediati): 0x90 = 16 + lato (0x76d16b, 0x76d31f, 0x76e28a), 0x80 = lato (finestra:
//      0x63794c; pulsanti: 0x587f4c; coordinate: 0x592875, 0x59289e), 0x8c = lato + 12 (0x637947),
//      0x91 = lato + 17 (0x637968);
//    - costanti usate solo dalla minimappa: 0xd33274 (float 64 = meta' lato), 0xd33260 (double 64), 0xd33268
//      (double 144 = 16 + lato), 0xd22110 (4 int 128: y dei pulsanti);
//    - 0xd298fc (float 128) e' usata anche altrove: le tre istruzioni della minimappa (0x76e25f, 0x76e317, 0x76e377)
//      leggono invece il nostro g_lato_f (si cambia l'indirizzo dentro l'istruzione).
//    Prima di scrivere si controlla che ogni valore sia quello originale o quello messo da noi.
//    Dopo un cambio la finestrella si ricrea (DeleteWindow + MakeWindow 0xE) con la misura nuova.
//    Intorno alla minimappa ci sono altre cose messe con i numeri della minimappa da 128 (provato da Simone il
//    15/12/2026: con la minimappa grande ci finivano sotto):
//    - due pulsanti di 43 x 43 subito a sinistra (Cash Shop a y 16, [gestore + 0x230]; l'altro a y 71,
//      [gestore + 0x424]), creati in MakeWindow con Move(larghezza - 0xbb, y): 0xbb = 59 + lato (0x638147, 0x63aa67).
//      Quando la misura cambia si spostano anche quelli gia' aperti;
//    - le icone dei buff in colonna a destra: le mette l'effetto 164 (0x707760, [giocatore + 0x528], l'unico che
//      carica le immagini delle icone) a y = 0x96 + riga * 35 (0x707904, 0x70795d); il mouse sopra un'icona lo
//      controlla 0x795650 con la cima a 0xa8 (0x7956c8 = 0xa9, 0x795732, 0x795744, 0x79579e = -0xa8, 0x7957b4,
//      0x7957d3 = -0xa8) e il riquadro della descrizione a 0xab (0x795e26, 0x795e2c). Tutti scendono di
//      (lato - 128), piu' una riga se c'e' la scritta FPS / ping / ora (parte 2). Le icone gia' a schermo si
//      spostano quando il gioco rifa' l'effetto (al prossimo cambio dei buff o di mappa).
// 2) FPS, ping e ora sotto la minimappa (sotto la finestrella delle coordinate; in alto a destra se la minimappa e'
//    spenta). Ping: la DLL manda CZ_LATENZA <tick> ogni 2 s, il server risponde subito ZC_LATENZA <tick> <secondi
//    dalla mezzanotte del server> (src/custom/projectnt_dll.hpp): tempo di andata e ritorno (comprende il fotogramma
//    in cui il client legge la risposta) e ora del server. Info font size: misura della scritta (10-20 pixel, 15
//    come prima della voce); la riga per le icone dei buff e' alta un pixel in piu'.
#include "projectnt.hpp"

#include <cstdio>
#include <cstring>

namespace {

// --- Scala --------------------------------------------------------------------------------------------------------

const int LATO_ORIGINALE = 128;

// BORDO = 16 + lato, LATO = lato, LATO_12 = lato + 12, LATO_17 = lato + 17, SINISTRA = 59 + lato (pulsanti a
// sinistra della minimappa), GIU = originale + spostamento delle icone, SU = originale - spostamento (valori negativi)
enum Formula { BORDO, LATO, LATO_12, LATO_17, SINISTRA, GIU, SU };
struct Immediato {
	uintptr_t indirizzo; // dei 4 byte del valore
	Formula formula;
	int32_t originale;
};
const Immediato IMMEDIATI[] = {
	{ 0x76d16b, BORDO, 0x90 },   // sub eax, 0x90 (centro della minimappa)
	{ 0x76d31f, BORDO, 0x90 },   // mov [ebp-0x14], 0x90 (fondo)
	{ 0x76e28a, BORDO, 0x90 },   // sub eax, 0x90 (segnalini)
	{ 0x63794c, LATO, 0x80 },    // Resize(0x80, ...) della finestrella
	{ 0x637947, LATO_12, 0x8c }, // Resize(..., 0x8c)
	{ 0x637968, LATO_17, 0x91 }, // sub eax, 0x91 (Move)
	{ 0x587f4c, LATO, 0x80 },    // y del primo pulsante
	{ 0x592875, LATO, 0x80 },    // y delle coordinate (ombra)
	{ 0x59289e, LATO, 0x80 },    // y delle coordinate
	{ 0x638147, SINISTRA, 0xbb }, // sub eax, 0xbb (Move del pulsante Cash Shop)
	{ 0x63aa67, SINISTRA, 0xbb }, // sub eax, 0xbb (Move del pulsante sotto)
	{ 0x707904, GIU, 0x96 },     // add ecx, 0x96 (icone dei buff: fine della colonna)
	{ 0x70795d, GIU, 0x96 },     // add eax, 0x96 (icone dei buff: y)
	{ 0x7956c8, GIU, 0xa9 },     // sub ecx, 0xa9 (mouse sulle icone: righe per colonna)
	{ 0x795732, GIU, 0xa8 },     // cmp ecx, 0xa8 (cima)
	{ 0x795744, GIU, 0xa8 },     // add eax, 0xa8 (fondo)
	{ 0x79579e, SU, -0xa8 },     // add ecx, -0xa8 (riga sotto il mouse)
	{ 0x7957b4, SU, -0xa8 },     // lea edx, [edi - 0xa8]
	{ 0x7957d3, SU, -0xa8 },     // lea ecx, [edi - 0xa8]
	{ 0x795e26, GIU, 0xab },     // lea esi, [edx + 0xab] (descrizione dell'icona)
	{ 0x795e2c, GIU, 0xab },     // lea eax, [edi + 0xab]
};
const uintptr_t PULSANTI_SINISTRA[] = { 0x230, 0x424 }; // campi del gestore delle finestre
const int FONT_PREDEFINITO = 15; // pixel della scritta FPS / ping / ora (Info font size), come prima della voce
// Altezza della riga FPS / ping / ora, per le icone dei buff: segue Info font size (16 con il font di 15 pixel).
int altezza_riga()
{
	return pnt_impostazione("minimappa_font") + 1;
}
const uintptr_t META_F = 0xd33274;   // float 64
const uintptr_t META_D = 0xd33260;   // double 64
const uintptr_t FONDO_D = 0xd33268;  // double 144
const uintptr_t PULSANTI_Y = 0xd22110; // int[4] 128
const uintptr_t LATO_F_VERO = 0xd298fc; // float 128 (anche di altri)
const uintptr_t LATO_F_USI[] = { 0x76e263, 0x76e31b, 0x76e37b }; // indirizzo dentro movss/mulss

float g_lato_f = 128.0f; // letto dalle tre istruzioni dei segnalini
bool g_scala_ok = false;
int g_lato = LATO_ORIGINALE;
int g_giu = 0; // spostamento delle icone dei buff

int valore(const Immediato& i, int lato, int giu)
{
	switch (i.formula) {
		case BORDO: return 16 + lato;
		case LATO: return lato;
		case LATO_12: return lato + 12;
		case LATO_17: return lato + 17;
		case SINISTRA: return 59 + lato;
		case GIU: return i.originale + giu;
		default: return i.originale - giu;
	}
}

bool scrivi(uintptr_t indirizzo, const void* dati, size_t n)
{
	void* p = reinterpret_cast<void*>(indirizzo);
	if (memcmp(p, dati, n) == 0)
		return true;
	DWORD vecchia;
	if (!VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &vecchia))
		return false;
	memcpy(p, dati, n);
	VirtualProtect(p, n, vecchia, &vecchia);
	FlushInstructionCache(GetCurrentProcess(), p, n);
	return true;
}

template <typename T>
T in(uintptr_t indirizzo)
{
	T v;
	memcpy(&v, reinterpret_cast<const void*>(indirizzo), sizeof(T));
	return v;
}

// Tutto al suo posto (valori originali o gia' nostri)? Si guarda una volta all'avvio, prima di toccare niente.
bool controlla()
{
	for (const Immediato& i : IMMEDIATI)
		if (in<int32_t>(i.indirizzo) != i.originale || valore(i, LATO_ORIGINALE, 0) != i.originale) {
			pnt_log("minimappa: valore inatteso a 0x%08X, scala spenta", static_cast<unsigned>(i.indirizzo));
			return false;
		}
	if (in<float>(META_F) != 64.0f || in<double>(META_D) != 64.0 || in<double>(FONDO_D) != 144.0 ||
	    in<float>(LATO_F_VERO) != 128.0f) {
		pnt_log("minimappa: costanti inattese, scala spenta");
		return false;
	}
	for (int k = 0; k < 4; ++k)
		if (in<int32_t>(PULSANTI_Y + 4 * k) != LATO_ORIGINALE) {
			pnt_log("minimappa: y dei pulsanti inattese, scala spenta");
			return false;
		}
	for (uintptr_t a : LATO_F_USI)
		if (in<uint32_t>(a) != LATO_F_VERO) {
			pnt_log("minimappa: istruzione inattesa a 0x%08X, scala spenta", static_cast<unsigned>(a));
			return false;
		}
	return true;
}

const uintptr_t GESTORE = 0xee87c8; // UIWindowMgr
const uint32_t GESTORE_VTABLE = 0xd27a48;
const uintptr_t MAKE_WINDOW = 0x6349a0;
const uintptr_t DELETE_WINDOW = 0x62b6c0;
const int ID_FINESTRELLA = 0xE;
const int CAMPO_FINESTRELLA = 0x1a8;
const uint32_t VTABLE_FINESTRELLA = 0xd275b0; // UIMinimapZoomWnd
using tWindowId = void*(__thiscall*)(void* gestore, int id);
using tSetShow = void(__thiscall*)(void* finestra, int visibile);
using tMove = void(__thiscall*)(void* finestra, int x, int y);
const uintptr_t SCHERMO = 0xee5be0; // [+0x24] larghezza

uintptr_t finestrella()
{
	if (in<uint32_t>(GESTORE) != GESTORE_VTABLE)
		return 0;
	uintptr_t f = in<uintptr_t>(GESTORE + CAMPO_FINESTRELLA);
	if (f == 0 || in<uint32_t>(f) != VTABLE_FINESTRELLA)
		return 0;
	return f;
}

bool riga_accesa()
{
	return pnt_impostazione("minimappa_fps") != 0 || pnt_impostazione("minimappa_ping") != 0 ||
	       pnt_impostazione("minimappa_ora") != 0;
}

// I pulsanti a sinistra della minimappa gia' aperti: stessa y, x nuova (quella che MakeWindow darebbe adesso).
void sposta_pulsanti(int lato)
{
	if (in<uint32_t>(GESTORE) != GESTORE_VTABLE)
		return;
	uintptr_t schermo = in<uintptr_t>(SCHERMO);
	if (schermo == 0)
		return;
	int x = in<int>(schermo + 0x24) - (59 + lato);
	for (uintptr_t campo : PULSANTI_SINISTRA) {
		uintptr_t f = in<uintptr_t>(GESTORE + campo);
		if (f == 0)
			continue;
		auto move = reinterpret_cast<tMove>((*reinterpret_cast<uintptr_t**>(f))[0x10 / 4]);
		move(reinterpret_cast<void*>(f), x, in<int>(f + 0x20));
	}
}

void applica_scala(int pct)
{
	if (!g_scala_ok)
		return;
	if (pct < 100)
		pct = 100;
	int lato = (LATO_ORIGINALE * pct + 50) / 100;
	int giu = lato - LATO_ORIGINALE + (riga_accesa() ? altezza_riga() : 0);
	if (lato == g_lato && giu == g_giu)
		return;
	bool lato_cambiato = lato != g_lato;
	g_lato = lato;
	g_giu = giu;
	for (const Immediato& i : IMMEDIATI) {
		int32_t v = valore(i, lato, giu);
		scrivi(i.indirizzo, &v, 4);
	}
	pnt_log("minimappa: lato %d pixel (%d%%), icone dei buff %+d", lato, pct, giu);
	if (!lato_cambiato)
		return;
	sposta_pulsanti(lato);
	float meta_f = lato / 2.0f;
	double meta_d = lato / 2.0, fondo_d = 16.0 + lato;
	scrivi(META_F, &meta_f, 4);
	scrivi(META_D, &meta_d, 8);
	scrivi(FONDO_D, &fondo_d, 8);
	for (int k = 0; k < 4; ++k)
		scrivi(PULSANTI_Y + 4 * k, &lato, 4);
	g_lato_f = static_cast<float>(lato);
	uint32_t nostro = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_lato_f));
	for (uintptr_t a : LATO_F_USI)
		scrivi(a, &nostro, 4);

	// La finestrella (coordinate e pulsanti) prende la misura solo quando nasce: se c'e' gia' si ricrea.
	uintptr_t f = finestrella();
	if (f != 0) {
		bool visibile = in<int>(f + 0x28) != 0;
		reinterpret_cast<tWindowId>(DELETE_WINDOW)(reinterpret_cast<void*>(GESTORE), ID_FINESTRELLA);
		void* nuova = reinterpret_cast<tWindowId>(MAKE_WINDOW)(reinterpret_cast<void*>(GESTORE), ID_FINESTRELLA);
		if (nuova != nullptr && !visibile) {
			auto set_show = reinterpret_cast<tSetShow>((*reinterpret_cast<uintptr_t**>(nuova))[0x34 / 4]);
			set_show(nuova, 0);
		}
	}
}

void scala_cambiata(int pct)
{
	__try {
		applica_scala(pct);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		pnt_log("minimappa: errore nel cambiare la misura (0x%08lX)", GetExceptionCode());
	}
}

// FPS / ping / ora accesi o spenti, o un'altra misura del font: le icone dei buff scendono o salgono
void riga_cambiata(int)
{
	__try {
		applica_scala(pnt_impostazione("minimappa_pct"));
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		pnt_log("minimappa: errore nel cambiare la misura (0x%08lX)", GetExceptionCode());
	}
}

// --- FPS, ping e ora ------------------------------------------------------------------------------------------------

const uintptr_t MODALITA = 0xe8e300; // [+0x58] == 1: in gioco
const DWORD OGNI_PING = 2000;
const uint16_t CZ_LATENZA = 42; // <tick>.L (src/custom/projectnt_dll.hpp)

uint16_t g_protocollo = 0;   // del server (ZC_BENVENUTO); il ping serve il 6
DWORD g_ultimo_ping = 0;
int g_ping = -1;             // ms, -1 = non ancora
uint32_t g_server_sec = 0;   // secondi dalla mezzanotte del server alla risposta
DWORD g_server_tick = 0;     // GetTickCount alla risposta (0 = mai)

// Font della scritta (Tahoma grassetto, come la riga in alto della DLL), rifatto solo quando cambia la misura.
HFONT font_info()
{
	static HFONT font = nullptr;
	static int misura = 0;
	int px = pnt_impostazione("minimappa_font");
	if (px < 10 || px > 20)
		px = FONT_PREDEFINITO;
	if (font == nullptr || px != misura) {
		HFONT nuovo = CreateFontA(-px, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_DEFAULT_PRECIS,
		                          CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, "Tahoma");
		if (nuovo == nullptr)
			return font;
		if (font != nullptr)
			DeleteObject(font);
		font = nuovo;
		misura = px;
	}
	return font;
}

bool in_gioco()
{
	return in<int>(MODALITA + 0x58) == 1;
}

void chiedi_ping()
{
	if (g_protocollo < 6 || !in_gioco())
		return;
	bool serve = pnt_impostazione("minimappa_ping") != 0 || pnt_impostazione("minimappa_ora") == 2;
	DWORD ora = GetTickCount();
	if (!serve || (g_ultimo_ping != 0 && ora - g_ultimo_ping < OGNI_PING))
		return;
	g_ultimo_ping = ora;
	pnt_manda(CZ_LATENZA, &ora, sizeof(ora));
}

// Sotto la finestrella delle coordinate, allineata al suo bordo destro (= bordo destro della minimappa).
// Se la minimappa e' spenta (Ctrl + Tab) restano i valori dati (in alto a destra).
void posizione(int& destra, int& y)
{
	__try {
		uintptr_t f = finestrella();
		if (f != 0 && in<int>(f + 0x28) != 0) {
			destra = in<int>(f + 0x1c) + in<int>(f + 0x14);
			y = in<int>(f + 0x20) + in<int>(f + 0x18) + 2;
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

} // namespace

void minimappa_benvenuto(uint16_t protocollo)
{
	g_protocollo = protocollo;
	g_ultimo_ping = 0; // subito
	g_ping = -1;
}

void minimappa_latenza(const char* dati, int n)
{
	if (n < 8)
		return;
	DWORD ora = GetTickCount();
	uint32_t mandato, secondi;
	memcpy(&mandato, dati, 4);
	memcpy(&secondi, dati + 4, 4);
	g_ping = static_cast<int>(ora - mandato);
	g_server_sec = secondi + static_cast<uint32_t>(g_ping / 2000); // la risposta e' partita a meta' strada
	g_server_tick = ora;
}

void minimappa_disegna(HDC dc, int larghezza, int fps)
{
	chiedi_ping();
	bool mostra_fps = pnt_impostazione("minimappa_fps") != 0;
	bool mostra_ping = pnt_impostazione("minimappa_ping") != 0;
	int orologio = pnt_impostazione("minimappa_ora"); // 0 no, 1 PC, 2 server
	if (!mostra_fps && !mostra_ping && orologio == 0)
		return;
	if (!in_gioco())
		return;

	char testo[96] = "";
	auto aggiungi = [&](const char* pezzo) {
		if (testo[0] != '\0')
			strcat_s(testo, "  \xB7  ");
		strcat_s(testo, pezzo);
	};
	char pezzo[32];
	if (mostra_fps) {
		sprintf_s(pezzo, "%d FPS", fps);
		aggiungi(pezzo);
	}
	if (mostra_ping) {
		if (g_ping >= 0)
			sprintf_s(pezzo, "%d ms", g_ping);
		else
			strcpy_s(pezzo, "-- ms");
		aggiungi(pezzo);
	}
	if (orologio == 1) {
		SYSTEMTIME t;
		GetLocalTime(&t);
		sprintf_s(pezzo, "%02d:%02d", t.wHour, t.wMinute);
		aggiungi(pezzo);
	} else if (orologio == 2) {
		if (g_server_tick != 0) {
			uint32_t s = (g_server_sec + (GetTickCount() - g_server_tick) / 1000) % 86400;
			sprintf_s(pezzo, "Server %02u:%02u", s / 3600, (s / 60) % 60);
		} else
			strcpy_s(pezzo, "Server --:--");
		aggiungi(pezzo);
	}

	int destra = larghezza - 17, y = 17;
	posizione(destra, y);
	HFONT font = font_info();
	HGDIOBJ prima = font != nullptr ? SelectObject(dc, font) : nullptr;
	int n = static_cast<int>(strlen(testo));
	SIZE dim;
	GetTextExtentPoint32A(dc, testo, n, &dim);
	int x = destra - dim.cx;
	pnt_strato_area(x - 2, y - 2, x + dim.cx + 3, y + dim.cy + 3);
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, RGB(0, 0, 0));
	TextOutA(dc, x + 1, y + 1, testo, n);
	SetTextColor(dc, RGB(255, 255, 255));
	TextOutA(dc, x, y, testo, n);
	if (prima != nullptr)
		SelectObject(dc, prima);
}

void minimappa_avvio()
{
	g_scala_ok = controlla();

	PntVoce v;
	v.scheda = "Interface";
	v.gruppo = "Minimap";
	v.chiave = "minimappa_pct";
	v.titolo = "Minimap size";
	v.tipo = PntVoceTipo::Cursore;
	v.predefinito = 100;
	v.minimo = 100;
	v.massimo = 250;
	v.passo = 25;
	v.unita = "%";
	v.cambiata = &scala_cambiata;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Interface";
	v.gruppo = "Minimap";
	v.chiave = "minimappa_fps";
	v.titolo = "FPS under the minimap";
	v.cambiata = &riga_cambiata;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Interface";
	v.gruppo = "Minimap";
	v.chiave = "minimappa_ping";
	v.titolo = "Ping under the minimap";
	v.accanto = true;
	v.cambiata = &riga_cambiata;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Interface";
	v.gruppo = "Minimap";
	v.chiave = "minimappa_ora";
	v.titolo = "Clock under the minimap";
	v.tipo = PntVoceTipo::Scelta;
	v.scelte = { "Off", "PC time", "Server time" };
	v.cambiata = &riga_cambiata;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Interface";
	v.gruppo = "Minimap";
	v.chiave = "minimappa_font";
	v.titolo = "Info font size";
	v.tipo = PntVoceTipo::Cursore;
	v.predefinito = FONT_PREDEFINITO;
	v.minimo = 10;
	v.massimo = 20;
	v.passo = 1;
	v.unita = " px";
	v.cambiata = &riga_cambiata;
	pnt_voce(v);

	scala_cambiata(pnt_impostazione("minimappa_pct"));
}
