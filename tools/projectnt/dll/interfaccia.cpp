// Project NT: finestre nostre sopra il gioco (catalogo del mercato, conferma d'acquisto).
//
// - Disegno: GDI sul fotogramma finito (dllmain.cpp, disegna_sopra), poi il cursore del gioco ridisegnato sopra le
//   nostre finestre (cursore.cpp: quello vero e' nel fotogramma, sotto di loro).
// - Mouse e tastiera: il client 2022 li legge dai messaggi di Windows (CMouse, 0x907a40: WM_LBUTTONDOWN ecc.).
//   Si sostituisce la procedura della finestra del gioco (HWND in 0x113b810): i clic e la rotella sopra le nostre
//   finestre e i tasti quando il campo di ricerca e' attivo non arrivano al gioco. WM_MOUSEMOVE passa sempre
//   (il gioco deve sapere dov'e' il mouse).
// - Strati (05/12/2026, prima si disegnava tutto sulla superficie del gioco a ogni fotogramma: FPS molto piu' bassi
//   con il catalogo aperto): catalogo e conferma si disegnano in una bitmap in memoria solo quando cambia qualcosa
//   (mouse o tasti sopra di loro, pacchetti, ogni 250 ms per i tempi), e a ogni fotogramma si copia l'immagine pronta
//   con un solo AlphaBlend. Sfondo magenta = trasparente.
// - Trascinando una finestra l'opacita' scende a 170 e risale come per le finestre di Gravity (UIWindow, vtable +0x94:
//   [+0x38] obiettivo, [+0x40] attuale, 1 punto ogni 16 ms; 0x50f4a9: 0xaa quando si trascina).
// - Ordine con le finestre di Gravity: la lista del gestore (0xee87c8 + 0x174, std::list: nodo +0 dopo, +8 finestra)
//   si disegna in ordine (l'ultima sopra); finestra: [+0x1c] x, [+0x20] y, [+0x14] larghezza, [+0x18] altezza,
//   [+0x28] visibile. Il catalogo sta sopra finche' non si clicca (o si apre) una finestra di Gravity: da quel momento
//   quella e' sopra (si toglie il suo rettangolo dal catalogo e i clic li' vanno al gioco); un clic sul catalogo lo
//   rimette sopra a tutte. La conferma e' modale: sempre sopra.
// - Piu' finestre nostre (06/12/2026, con Project NT Settings): ognuna sta in NOSTRE (sotto) con il suo strato; fra
//   loro l'ultima cliccata o aperta sta sopra (g_ordine). Una finestra nuova si aggiunge con una riga in NOSTRE.
// - Scala: dall'altezza dello schermo (1600 = 1.0: a 1440p fa 0,9, scelta da Simone il 05/12/2026; minimo 0,75), oppure [interfaccia] scala in projectnt.ini.
#include "projectnt.hpp"

#include <cstdio>
#include <algorithm>
#include <array>
#include <cstring>
#include <emmintrin.h>
#include <intrin.h>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#pragma comment(lib, "msimg32.lib")

// Controlla tutto l'intervallo senza toccare pagine di guardia. Resta il __try
// del chiamante se il client rilascia l'oggetto subito dopo il controllo.
bool pnt_leggibile(const void* p, size_t n)
{
	MEMORY_BASIC_INFORMATION m;
	if (!p || VirtualQuery(p, &m, sizeof(m)) != sizeof(m) || m.State != MEM_COMMIT ||
	    (m.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
		return false;
	constexpr DWORD lettura = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
	                          PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
	const size_t offset = reinterpret_cast<uintptr_t>(p) - reinterpret_cast<uintptr_t>(m.BaseAddress);
	return (m.Protect & lettura) && offset < m.RegionSize && n <= m.RegionSize - offset;
}

namespace {

const uintptr_t HWND_GIOCO = 0x113b810;

HWND g_hwnd = nullptr;
WNDPROC g_proc_gioco = nullptr;
int g_larghezza = 0, g_altezza = 0; // fotogramma
int g_mx = -1, g_my = -1;           // mouse in coordinate del fotogramma
float g_scala = 1.0f;
float g_scala_ini = 0.0f; // 0 = automatica
DWORD g_ini_letto = 0;

// --- Strati ---
struct Strato {
	HDC dc = nullptr;
	HBITMAP bmp = nullptr;
	HGDIOBJ vecchio = nullptr;
	uint32_t* bit = nullptr;
	int w = 0, h = 0;
	RECT area = {};
	bool pieno = false;
	int alfa = 255;
	int alfa_obiettivo = 255;
	DWORD alfa_tick = 0;
	std::vector<RECT> opachi; // area disegnata divisa in rettangoli tutti opachi (copia con BitBlt, senza AlphaBlend)
	unsigned long long versione = 0; // cambia a ogni rendi (motore Direct3D 11: finestre ferme, motore_strato.cpp)
};
Strato g_strato_conf;
unsigned long long g_versioni = 0;
bool g_ritaglio_on = false; // pnt_ritaglio
RECT g_ritaglio = {};
Strato* g_strato_in_disegno = nullptr; // strato che rendi() sta disegnando (pnt_disegna_pezzo ci scrive direttamente)
bool g_font_netto = false;
bool g_sporco = true;
DWORD g_ultimo_disegno = 0;
bool g_conf_prima = false;
const DWORD RIDISEGNO_MS = 250;
const DWORD MOUSE_MS = 50; // ridisegni dovuti solo al movimento del mouse: al massimo 20 al secondo
bool g_mouse_sporco = false;
const uint32_t CHIAVE = 0x00ff00ff; // magenta: trasparente

// --- Finestre di Gravity ---
struct FinG {
	uintptr_t p;
	RECT r;
};
const uintptr_t GESTORE_FINESTRE = 0xee87c8;
const int MAX_FIN = 256;
FinG g_fin[MAX_FIN];
int g_nfin = 0;
std::unordered_set<uintptr_t> g_sopra, g_visibili_prima; // finestre di Gravity sopra il catalogo
bool g_nostre_prima = false;
DWORD g_input_gioco = 0; // ultimo clic o tasto andato al gioco: le finestre che si aprono subito dopo vanno sopra

std::unordered_map<int, HFONT> g_font;
std::unordered_map<const PntIcona*, HBITMAP> g_bitmap_icone;
HDC g_dc_icone = nullptr;

void leggi_ini()
{
	DWORD ora = GetTickCount();
	if (g_ini_letto != 0 && ora - g_ini_letto < 2000)
		return;
	g_ini_letto = ora;
	char percorso[MAX_PATH];
	DWORD n = GetModuleFileNameA(nullptr, percorso, MAX_PATH);
	while (n > 0 && percorso[n - 1] != '\\' && percorso[n - 1] != '/')
		--n;
	percorso[n] = '\0';
	strcat_s(percorso, "projectnt.ini");
	char v[32] = {};
	GetPrivateProfileStringA("interfaccia", "scala", "auto", v, sizeof(v), percorso);
	float s = static_cast<float>(atof(v));
	g_scala_ini = (s >= 0.5f && s <= 4.0f) ? s : 0.0f;
}

void aggiorna_scala()
{
	leggi_ini();
	float s = pnt_scala_scelta(); // Project NT Settings > Interface (0 = Auto: projectnt.ini o l'altezza dello schermo)
	if (s <= 0.0f)
		s = g_scala_ini;
	if (s <= 0.0f) {
		s = g_altezza > 0 ? g_altezza / 1600.0f : 1.0f;
		if (s < 0.75f)
			s = 0.75f;
		if (s > 2.5f)
			s = 2.5f;
	}
	if (s != g_scala) {
		g_scala = s;
		for (auto& [k, f] : g_font)
			DeleteObject(f);
		g_font.clear();
	}
}

void mouse_da_lparam(LPARAM lp)
{
	int x = static_cast<short>(LOWORD(lp)), y = static_cast<short>(HIWORD(lp));
	RECT r;
	if (GetClientRect(g_hwnd, &r) && r.right > 0 && r.bottom > 0 && g_larghezza > 0 && g_altezza > 0) {
		x = x * g_larghezza / r.right;
		y = y * g_altezza / r.bottom;
	}
	g_mx = x;
	g_my = y;
}

bool prepara(Strato& s, int w, int h)
{
	if (s.dc != nullptr && s.w == w && s.h == h)
		return true;
	if (s.dc != nullptr) {
		SelectObject(s.dc, s.vecchio);
		DeleteObject(s.bmp);
		DeleteDC(s.dc);
		s = Strato();
	}
	if (w <= 0 || h <= 0)
		return false;
	BITMAPINFO bi = {};
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = -h;
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	void* bit = nullptr;
	s.bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bit, nullptr, 0);
	if (s.bmp == nullptr || bit == nullptr)
		return false;
	s.dc = CreateCompatibleDC(nullptr);
	s.vecchio = SelectObject(s.dc, s.bmp);
	s.bit = static_cast<uint32_t*>(bit);
	s.w = w;
	s.h = h;
	return true;
}

using tDisegno = void (*)(HDC);

// --- Finestre nostre non modali (la conferma d'acquisto, modale, sta a parte) ---
struct Nostra {
	const char* nome;
	bool (*aperta)();
	bool (*rect)(RECT&);
	bool (*trascinata)();
	tDisegno disegna;
	bool (*sopra)(int, int);
	bool (*mouse)(UINT, int, int, WPARAM);
	void (*clic_fuori)(UINT);
	bool (*tasto)(UINT, WPARAM, LPARAM);
	void (*chiudi)();
	bool (*mano)(int, int) = nullptr;
	Strato strato;
	bool prima = false; // aperta al fotogramma prima
	bool mouse_sporco = false;
	bool ridisegna = false;
};
Nostra NOSTRE[] = {
	{ "catalogo", catalogo_aperto, catalogo_rect, catalogo_trascinato, catalogo_disegna, catalogo_sopra, catalogo_mouse,
	  catalogo_clic_fuori, catalogo_tasto, catalogo_chiudi },
	{ "impostazioni", impostazioni_aperta, impostazioni_rect, impostazioni_trascinata, impostazioni_disegna, impostazioni_sopra,
	  impostazioni_mouse, impostazioni_clic_fuori, impostazioni_tasto, impostazioni_chiudi },
	{ "raffina", raffina_aperta, raffina_rect, raffina_trascinata, raffina_disegna, raffina_sopra,
	  raffina_mouse, raffina_clic_fuori, raffina_tasto, raffina_chiudi, raffina_mano },
};
const int N_NOSTRE = static_cast<int>(sizeof(NOSTRE) / sizeof(NOSTRE[0]));
int g_ordine[N_NOSTRE]; // indici in NOSTRE dal basso verso l'alto (l'ultima e' sopra)
bool g_ordine_pronto = false;

void prepara_ordine()
{
	if (g_ordine_pronto)
		return;
	for (int i = 0; i < N_NOSTRE; ++i)
		g_ordine[i] = i;
	g_ordine_pronto = true;
}

// porta la finestra i sopra alle altre nostre
void porta_su(int i)
{
	prepara_ordine();
	int k = 0;
	while (k < N_NOSTRE && g_ordine[k] != i)
		++k;
	for (; k + 1 < N_NOSTRE; ++k)
		g_ordine[k] = g_ordine[k + 1];
	g_ordine[N_NOSTRE - 1] = i;
}

bool qualcuna_aperta()
{
	for (Nostra& n : NOSTRE)
		if (n.aperta())
			return true;
	return false;
}

bool qualcuna_trascinata()
{
	for (Nostra& n : NOSTRE)
		if (n.aperta() && n.trascinata())
			return true;
	return false;
}

// Rettangoli dei pixel opachi dello strato (righe con gli stessi tratti si uniscono). Servono a copiarlo sullo schermo
// con BitBlt (solo scrittura) al posto di AlphaBlend, che deve anche leggere lo schermo: misura del 05/12/2026,
// 0,9 ms per fotogramma con il catalogo aperto (~550.000 pixel). Troppi rettangoli = si torna ad AlphaBlend.
constexpr size_t OPACHI_MAX = 300;

void calcola_opachi(Strato& s)
{
	s.opachi.clear();
	const RECT& b = s.area;
	std::vector<std::pair<LONG, LONG>> prima, riga_tratti;
	std::vector<size_t> aperti; // indici in s.opachi dei rettangoli della riga prima (stesso ordine di `prima`)
	const __m128i zero = _mm_setzero_si128();
	for (LONG y = b.top; y < b.bottom; ++y) {
		const uint32_t* riga = s.bit + static_cast<size_t>(y) * s.w;
		riga_tratti.clear();
		LONG inizio = -1;
		LONG x = b.left;
		while (x < b.right) {
			if (x + 4 <= b.right) {
				int m = _mm_movemask_ps(_mm_castsi128_ps(_mm_cmpeq_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(riga + x)), zero)));
				if ((m == 0 && inizio >= 0) || (m == 0xf && inizio < 0)) {
					x += 4;
					continue;
				}
			}
			bool opaco = riga[x] != 0;
			if (opaco && inizio < 0)
				inizio = x;
			else if (!opaco && inizio >= 0) {
				riga_tratti.emplace_back(inizio, x);
				inizio = -1;
			}
			++x;
		}
		if (inizio >= 0)
			riga_tratti.emplace_back(inizio, b.right);
		if (riga_tratti == prima && !aperti.empty()) {
			for (size_t i : aperti)
				s.opachi[i].bottom = y + 1;
		} else {
			aperti.clear();
			for (const auto& t : riga_tratti) {
				aperti.push_back(s.opachi.size());
				s.opachi.push_back({ t.first, y, t.second, y + 1 });
			}
			prima = riga_tratti;
			if (s.opachi.size() > OPACHI_MAX) {
				s.opachi.clear();
				return;
			}
		}
	}
}

bool disegna_protetto(tDisegno f, HDC dc)
{
	__try {
		f(dc);
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		static int errori = 0;
		if (errori++ < 5)
			pnt_log("interfaccia: errore nel disegno (0x%08lX)", GetExceptionCode());
		return false;
	}
}

// Disegna in memoria: area riempita di magenta, disegno, poi magenta -> trasparente, il resto -> opaco
void rendi(Strato& s, RECT a, tDisegno f)
{
	s.pieno = false;
	if (!prepara(s, g_larghezza, g_altezza))
		return;
	a.left = std::max<LONG>(a.left, 0);
	a.top = std::max<LONG>(a.top, 0);
	a.right = std::min<LONG>(a.right, s.w);
	a.bottom = std::min<LONG>(a.bottom, s.h);
	s.area = a;
	s.versione = ++g_versioni;
	if (a.right <= a.left || a.bottom <= a.top)
		return;
	GdiFlush();
	for (LONG y = a.top; y < a.bottom; ++y)
		std::fill_n(s.bit + static_cast<size_t>(y) * s.w + a.left, a.right - a.left, CHIAVE);
	g_strato_in_disegno = &s;
	HRGN clip = CreateRectRgn(a.left, a.top, a.right, a.bottom);
	SelectClipRgn(s.dc, clip);
	DeleteObject(clip);
	g_font_netto = f == raffina_disegna;
	bool ok = disegna_protetto(f, s.dc);
	g_font_netto = false;
	g_strato_in_disegno = nullptr;
	g_ritaglio_on = false;
	SelectClipRgn(s.dc, nullptr);
	GdiFlush();
	if (!ok)
		return;
	// si copiera' sullo schermo solo il rettangolo dei pixel disegnati (non tutto il margine per le tendine)
	// 4 pixel per volta (SSE2): chiave -> 0 (trasparente), il resto opaco
	RECT b = { a.right, a.bottom, a.left, a.top };
	const __m128i rgb = _mm_set1_epi32(0x00ffffff), chiave = _mm_set1_epi32(static_cast<int>(CHIAVE)),
	              opaco = _mm_set1_epi32(static_cast<int>(0xff000000u));
	for (LONG y = a.top; y < a.bottom; ++y) {
		uint32_t* riga = s.bit + static_cast<size_t>(y) * s.w;
		LONG primo = -1, ultimo = -1;
		LONG x = a.left;
		for (; x + 4 <= a.right; x += 4) {
			__m128i v = _mm_and_si128(_mm_loadu_si128(reinterpret_cast<const __m128i*>(riga + x)), rgb);
			__m128i uguale = _mm_cmpeq_epi32(v, chiave);
			_mm_storeu_si128(reinterpret_cast<__m128i*>(riga + x), _mm_andnot_si128(uguale, _mm_or_si128(v, opaco)));
			int m = _mm_movemask_ps(_mm_castsi128_ps(uguale)) ^ 0xf; // pixel disegnati
			if (m != 0) {
				unsigned long i;
				_BitScanForward(&i, static_cast<unsigned long>(m));
				if (primo < 0)
					primo = x + static_cast<LONG>(i);
				_BitScanReverse(&i, static_cast<unsigned long>(m));
				ultimo = x + static_cast<LONG>(i);
			}
		}
		for (; x < a.right; ++x) {
			uint32_t p = riga[x] & 0x00ffffff;
			if (p == CHIAVE)
				riga[x] = 0;
			else {
				riga[x] = p | 0xff000000u;
				if (primo < 0)
					primo = x;
				ultimo = x;
			}
		}
		if (primo >= 0) {
			b.left = std::min<LONG>(b.left, primo);
			b.right = std::max<LONG>(b.right, ultimo + 1);
			b.top = std::min<LONG>(b.top, y);
			b.bottom = y + 1;
		}
	}
	if (b.right <= b.left || b.bottom <= b.top)
		return;
	s.area = b;
	s.pieno = true;
	calcola_opachi(s);
}

// Opacita' come le finestre di Gravity: 170 trascinando, 255 altrimenti. Stesso conto di 0xa8fb90 (vtable +0x94):
// a ogni fotogramma l'opacita' si sposta di (ms da quando e' cambiato l'obiettivo) / 16, quindi accelera e arriva
// in ~0,2 s (prima: 1 punto ogni 16 ms = 1,4 s, piu' lento di Gravity).
void aggiorna_alfa(Strato& s, bool trascinato)
{
	int obiettivo = trascinato ? 0xaa : 0xff;
	DWORD ora = GetTickCount();
	if (obiettivo != s.alfa_obiettivo) {
		s.alfa_obiettivo = obiettivo;
		s.alfa_tick = 0;
	}
	if (s.alfa == obiettivo) {
		s.alfa_tick = 0;
		return;
	}
	if (s.alfa_tick == 0)
		s.alfa_tick = ora == 0 ? 1 : ora;
	int passo = static_cast<int>((ora - s.alfa_tick) >> 4);
	s.alfa = s.alfa < obiettivo ? std::min(obiettivo, s.alfa + passo) : std::max(obiettivo, s.alfa - passo);
}

// --- Finestra di Gravity semitrasparente sopra il catalogo (06/12/2026, segnalato da Simone) ---
// Le finestre di Gravity sono gia' nel fotogramma, sotto le nostre: prima il loro rettangolo si toglieva dal catalogo, e
// trascinandone una sopra il catalogo (opacita' 170) attraverso si vedeva la mappa, come se il catalogo fosse
// trasparente. Ora li' si disegna il catalogo e sopra si rimescola l'immagine della finestra di Gravity con la sua
// opacita', come fa Gravity fra due finestre sue. L'immagine si legge dalla sua superficie ([finestra + 0x24]: vtable
// +8 = GetDC(HDC*), +0xc = ReleaseDC(HDC), come 0x4d70e0 / 0x4d7470); il magenta e' trasparente.
// Le finestre composte ([+0x78] == 1, disegnate da [+0xc]) restano tolte dal catalogo come prima.
using tSupGetDC = bool(__thiscall*)(void*, HDC*);
using tSupReleaseDC = void(__thiscall*)(void*, HDC);

struct DibTemp {
	HDC dc = nullptr;
	HBITMAP bmp = nullptr;
	uint32_t* bit = nullptr;
	int w = 0, h = 0;
};
DibTemp g_tmp_fin;

bool prepara_tmp(int w, int h)
{
	if (g_tmp_fin.dc != nullptr && g_tmp_fin.w >= w && g_tmp_fin.h >= h)
		return true;
	if (g_tmp_fin.dc != nullptr) {
		DeleteDC(g_tmp_fin.dc);
		DeleteObject(g_tmp_fin.bmp);
		g_tmp_fin = DibTemp();
	}
	BITMAPINFO bi = {};
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = -h;
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	void* bit = nullptr;
	g_tmp_fin.bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bit, nullptr, 0);
	if (g_tmp_fin.bmp == nullptr || bit == nullptr)
		return false;
	g_tmp_fin.dc = CreateCompatibleDC(nullptr);
	SelectObject(g_tmp_fin.dc, g_tmp_fin.bmp);
	g_tmp_fin.bit = static_cast<uint32_t*>(bit);
	g_tmp_fin.w = w;
	g_tmp_fin.h = h;
	return true;
}

// Opacita' della superficie di Gravity, oppure -1 se non la possiamo leggere.
int alfa_finestra(uintptr_t f)
{
	if (!pnt_leggibile(reinterpret_cast<const void*>(f), 0x79))
		return -1;
	__try {
		int a = *reinterpret_cast<int*>(f + 0x40);
		if (a <= 0 || a > 255 || *reinterpret_cast<uint8_t*>(f + 0x78) == 1 || *reinterpret_cast<uintptr_t*>(f + 0x24) < 0x10000)
			return -1;
		return a;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return -1;
	}
}

// Copia l'immagine della finestra (dal punto (ox, oy) della sua superficie, w x h) in g_tmp_fin
bool leggi_superficie(uintptr_t f, int ox, int oy, int w, int h)
{
	__try {
		if (!pnt_leggibile(reinterpret_cast<const void*>(f), 0x28))
			return false;
		void* sup = *reinterpret_cast<void**>(f + 0x24);
		if (!pnt_leggibile(sup, sizeof(void*)))
			return false;
		void** vt = *reinterpret_cast<void***>(sup);
		if (!pnt_leggibile(vt, 4 * sizeof(void*)))
			return false;
		HDC dc = nullptr;
		if (!reinterpret_cast<tSupGetDC>(vt[2])(sup, &dc) || dc == nullptr)
			return false;
		BOOL ok = BitBlt(g_tmp_fin.dc, 0, 0, w, h, dc, ox, oy, SRCCOPY);
		reinterpret_cast<tSupReleaseDC>(vt[3])(sup, dc);
		GdiFlush();
		return ok != FALSE;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		static int errori = 0;
		if (errori++ < 3)
			pnt_log("interfaccia: superficie della finestra di Gravity non leggibile (0x%08lX)", GetExceptionCode());
		return false;
	}
}

template<size_t N>
bool firma_balloon(uintptr_t indirizzo, const char (&firma)[N])
{
	const void* p = reinterpret_cast<const void*>(indirizzo);
	return pnt_leggibile(p, N - 1) && !memcmp(p, firma, N - 1);
}

// UITransBalloonText del client 2022-04-06. Usiamo il layout e il disegno
// dell'inventario su una superficie privata, senza occupare il tooltip globale.
bool disegna_balloon(const char* testo, int& w, int& h)
{
	using Metodo = void(__thiscall*)(void*);
	using Inizializza = void(__thiscall*)(void*, int, int);
	using Testo = void(__thiscall*)(void*, const char*, int);
	using Distruggi = void*(__thiscall*)(void*, unsigned);
	alignas(16) uint8_t finestra[0xcc] = {};
	__try {
		const auto vt = reinterpret_cast<const uintptr_t*>(0xd16f6c);
		const auto* gestore = reinterpret_cast<const uintptr_t*>(GESTORE_FINESTRE);
		if (!pnt_leggibile(gestore, sizeof(*gestore)) || *gestore != 0xd27a48 || !pnt_leggibile(vt, 0x48) ||
		    vt[0] != 0x5255c0 || vt[1] != 0x5333a0 || vt[0x44 / 4] != 0x52e9f0 ||
		    !firma_balloon(vt[0], "\x55\x8b\xec\x6a\xff\x68\x6c\x95\xbb\x00") ||
		    !firma_balloon(vt[1], "\x55\x8b\xec\x56\xff\x75\x0c\x8b\xf1\xff\x75\x08") ||
		    !firma_balloon(vt[0x44 / 4], "\x55\x8b\xec\x83\xec\x10\x56\x8b\xf1\x8b\x86\x84\x00\x00\x00") ||
		    !firma_balloon(0xa8d8c0, "\x55\x8b\xec\x53\x8b\xd9\x56\x57\x8b\x4b\x24") ||
		    !firma_balloon(0x522b40, "\x55\x8b\xec\x6a\xff\x68\x66\x7f\xbb\x00") ||
		    !firma_balloon(0x5376d0, "\x55\x8b\xec\x83\xec\x08\x53\x8b\xd9"))
			return false;
		reinterpret_cast<Metodo>(0x522b40)(finestra);
		__try {
			// Come nell'inventario, serve gia' una superficie per misurare il testo.
			reinterpret_cast<Inizializza>(0xa8d8c0)(finestra, 8, 8);
			if (!*reinterpret_cast<uintptr_t*>(finestra + 0x24))
				return false;
			// Il layout ridimensiona la superficie e spezza il testo a 35 caratteri.
			reinterpret_cast<Testo>(0x5376d0)(finestra, testo, 35);
			w = *reinterpret_cast<int*>(finestra + 0x14);
			h = *reinterpret_cast<int*>(finestra + 0x18);
			if (w <= 0 || w > 1024 || h <= 0 || h > 512 ||
			    !*reinterpret_cast<uintptr_t*>(finestra + 0x24) || !prepara_tmp(w, h))
				return false;
			reinterpret_cast<Metodo>(vt[0x44 / 4])(finestra);
			return leggi_superficie(reinterpret_cast<uintptr_t>(finestra), 0, 0, w, h);
		} __finally {
			reinterpret_cast<Distruggi>(vt[0])(finestra, 0);
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		pnt_log("raffina: tooltip nativo non disponibile (0x%08lX)", GetExceptionCode());
		return false;
	}
}

struct Salvato {
	RECT r;
	std::vector<uint32_t> pixel;
};

uint32_t mescola_pixel(uint32_t d, uint32_t g, uint32_t a)
{
	uint32_t inv = 255 - a;
	uint32_t rb = ((g & 0x00ff00ff) * a + (d & 0x00ff00ff) * inv + 0x00800080);
	uint32_t v = ((g >> 8) & 0xff) * a + ((d >> 8) & 0xff) * inv + 0x80;
	// Divisione per 255 con arrotondamento, senza scurire il bianco.
	rb = ((rb + ((rb >> 8) & 0x00ff00ff)) >> 8) & 0x00ff00ff;
	return 0xff000000u | rb | ((v + (v >> 8)) & 0xff00);
}

// Rimescola la finestra di Gravity sopra i pixel opachi dello strato (salva quelli originali in `salvati`)
bool mescola_finestra(Strato& s, const FinG& fin, int a, std::vector<Salvato>& salvati)
{
	// Anche a opacita' 255 la chat ha lo sfondo traslucido. Per le altre finestre
	// opache basta lasciare visibile il rettangolo gia' disegnato da Gravity.
	std::vector<PntSfondoChat> sfondi;
	if (!chat_sfondi(fin.p, sfondi) && a == 255)
		return false;
	RECT i;
	if (!IntersectRect(&i, &fin.r, &s.area))
		return true;
	int w = i.right - i.left, h = i.bottom - i.top;
	if (!prepara_tmp(w, h) || !leggi_superficie(fin.p, i.left - fin.r.left, i.top - fin.r.top, w, h))
		return false;
	Salvato sv;
	sv.r = i;
	sv.pixel.resize(static_cast<size_t>(w) * h);
	for (int y = 0; y < h; ++y) {
		uint32_t* dst = s.bit + static_cast<size_t>(i.top + y) * s.w + i.left;
		memcpy(&sv.pixel[static_cast<size_t>(y) * w], dst, static_cast<size_t>(w) * 4);
	}
	for (const auto& sf : sfondi) {
		RECT r;
		if (!IntersectRect(&r, &sf.area, &i))
			continue;
		for (int y = r.top; y < r.bottom; ++y) {
			uint32_t* dst = s.bit + static_cast<size_t>(y) * s.w;
			for (int x = r.left; x < r.right; ++x)
				if (dst[x])
					dst[x] = mescola_pixel(dst[x], sf.argb, sf.argb >> 24);
		}
	}
	for (int y = 0; y < h; ++y) {
		uint32_t* dst = s.bit + static_cast<size_t>(i.top + y) * s.w + i.left;
		const uint32_t* src = g_tmp_fin.bit + static_cast<size_t>(y) * g_tmp_fin.w;
		for (int x = 0; x < w; ++x) {
			uint32_t d = dst[x];
			if (d == 0)
				continue; // li' il catalogo non c'e': nel fotogramma la finestra c'e' gia'
			uint32_t g = src[x];
			uint32_t r = (g >> 16) & 0xff, gg = (g >> 8) & 0xff, b = g & 0xff;
			if (r >= 0xf0 && gg <= 0x10 && b >= 0xf0)
				continue; // magenta: trasparente
			dst[x] = a == 255 ? (0xff000000u | g) : mescola_pixel(d, g, a);
		}
	}
	salvati.push_back(std::move(sv));
	return true;
}

void copia(HDC dc, Strato& s, bool con_coperture)
{
	const RECT& a = s.area;
	int salvato = SaveDC(dc);
	std::vector<Salvato> salvati;
	if (con_coperture)
		for (int i = 0; i < g_nfin; ++i) {
			if (!g_sopra.count(g_fin[i].p))
				continue;
			RECT x;
			if (!IntersectRect(&x, &g_fin[i].r, &a))
				continue;
			int fa = alfa_finestra(g_fin[i].p);
			if (fa > 0 && mescola_finestra(s, g_fin[i], fa, salvati))
				continue;
			ExcludeClipRect(dc, g_fin[i].r.left, g_fin[i].r.top, g_fin[i].r.right, g_fin[i].r.bottom);
		}
	if (s.alfa >= 255 && !s.opachi.empty()) {
		for (const RECT& r : s.opachi)
			BitBlt(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, s.dc, r.left, r.top, SRCCOPY);
	} else {
		BLENDFUNCTION bf = { AC_SRC_OVER, 0, static_cast<BYTE>(s.alfa), AC_SRC_ALPHA };
		AlphaBlend(dc, a.left, a.top, a.right - a.left, a.bottom - a.top, s.dc, a.left, a.top, a.right - a.left, a.bottom - a.top, bf);
	}
	RestoreDC(dc, salvato);
	// pixel originali dello strato (al prossimo fotogramma la finestra di Gravity puo' essere altrove)
	if (!salvati.empty())
		GdiFlush();
	for (auto it = salvati.rbegin(); it != salvati.rend(); ++it) {
		int w = it->r.right - it->r.left;
		for (LONG y = it->r.top; y < it->r.bottom; ++y)
			memcpy(s.bit + static_cast<size_t>(y) * s.w + it->r.left, &it->pixel[static_cast<size_t>(y - it->r.top) * w], static_cast<size_t>(w) * 4);
	}
}

// Con una finestra di Gravity sopra si ridisegna sempre: la sua immagine puo' cambiare senza che lo sappiamo.
unsigned long long versione_strato(const Strato& s)
{
	if (&s != &g_strato_conf)
		for (int i = 0; i < g_nfin; ++i) {
			RECT x;
			if (g_sopra.count(g_fin[i].p) && IntersectRect(&x, &g_fin[i].r, &s.area))
				return 0;
		}
	return (s.versione << 8) | static_cast<unsigned>(s.alfa & 0xff);
}

void copia_gruppo(HDC dc, Strato* const* strati, int n, const RECT& a, unsigned long long versione,
                  const PntModificaStrato* modifica = nullptr)
{
	const RECT* sporchi = nullptr;
	int n_sporchi = pnt_strato_tieni(a.left, a.top, a.right, a.bottom, versione, &sporchi, modifica);
	if (n_sporchi == 0)
		return;
	int salvato = 0;
	if (n_sporchi < 0)
		pnt_strato_area(a.left, a.top, a.right, a.bottom, versione);
	else {
		// Ripristina sotto il vecchio cursore tutti gli strati, nello stesso ordine del disegno completo.
		salvato = SaveDC(dc);
		HRGN rgn = CreateRectRgnIndirect(&sporchi[0]);
		for (int i = 1; i < n_sporchi; ++i) {
			HRGN altro = CreateRectRgnIndirect(&sporchi[i]);
			CombineRgn(rgn, rgn, altro, RGN_OR);
			DeleteObject(altro);
		}
		SelectClipRgn(dc, rgn);
		DeleteObject(rgn);
	}
	for (int i = 0; i < n; ++i)
		copia(dc, *strati[i], strati[i] != &g_strato_conf);
	if (salvato)
		RestoreDC(dc, salvato);
}

void copia_finestre(HDC dc)
{
	Strato* strati[N_NOSTRE + 1];
	int n = 0;
	for (int k = 0; k < N_NOSTRE; ++k) {
		Strato& s = NOSTRE[g_ordine[k]].strato;
		if (s.pieno)
			strati[n++] = &s;
	}
	if (g_strato_conf.pieno)
		strati[n++] = &g_strato_conf;

	// motore_strato.cpp puo' conservare solo rettangoli disgiunti. Quando le finestre si sovrappongono
	// conserva l'immagine composta: contano anche l'ordine dal basso verso l'alto e l'opacita' di ciascuna.
	std::array<unsigned long long, N_NOSTRE + 1> versioni = {};
	RECT unione = {};
	bool sovrapposte = false, riusabili = true;
	for (int i = 0; i < n; ++i) {
		versioni[i] = versione_strato(*strati[i]);
		if (!versioni[i])
			riusabili = false;
		UnionRect(&unione, &unione, &strati[i]->area);
		for (int j = 0; j < i; ++j) {
			RECT x;
			if (IntersectRect(&x, &strati[i]->area, &strati[j]->area))
				sovrapposte = true;
		}
	}
	if (sovrapposte && riusabili) {
		static decltype(versioni) precedenti = {};
		static RECT aree[N_NOSTRE + 1] = {};
		static unsigned long long gruppo = 0;
		PntModificaStrato modifica = { gruppo, {} };
		int cambiati = 0;
		if (versioni != precedenti) {
			// L'animazione della fornace non deve rimandare alla GPU tutto il catalogo.
			// Includi anche la vecchia area (movimento o scomparsa di un suggerimento).
			for (int i = 0; i <= N_NOSTRE; ++i) {
				if (versioni[i] == precedenti[i])
					continue;
				++cambiati;
				const RECT nuova = i < n ? strati[i]->area : RECT{};
				UnionRect(&modifica.area, &aree[i], &nuova);
				aree[i] = nuova;
			}
			precedenti = versioni;
			gruppo = ++g_versioni << 8;
		}
		copia_gruppo(dc, strati, n, unione, gruppo, cambiati == 1 ? &modifica : nullptr);
	} else {
		for (int i = 0; i < n; ++i)
			copia_gruppo(dc, &strati[i], 1, strati[i]->area, versioni[i]);
	}
}

// Nomi, fumetti e barre sopra personaggi e mostri sono finestre di Gravity anche loro (RTTI): non stanno mai sopra le
// nostre. Prima un nome comparso entro un secondo da un clic sul gioco finiva sopra le impostazioni (Simone, 08/12/2026)
bool sopra_al_mondo(uintptr_t f)
{
	switch (*reinterpret_cast<uint32_t*>(f)) {
		case 0xd16dd8: // UIBalloonText
		case 0xd16e9c: // UINameBalloonText
		case 0xd16f6c: // UITransBalloonText
		case 0xd19704: // UIColorTransBalloonText
		case 0xd3239c: // UIVerticalNameBalloonText
		case 0xd2239c: // UICharInfoBalloonText
		case 0xd17030: // UIAchBalloonText
		case 0xd19330: // UIGage
		case 0xd19640: // UIMonsterGage
		case 0xd194b8: // UIPcGage
		case 0xd1957c: // UIPlayerGage
		case 0xd193f4: // UIRechargeGage
		case 0xd6aa98: // UICustomGageBar
		// missioni sotto la minimappa (Show Quest): si accendono passandoci sopra col mouse e bucavano le nostre
		// finestre (Simone, 10/12/2026)
		case 0xd6f2ac: // UIQuestDisplay
		case 0xd277fc: // UINotifyQuestWnd
			return true;
	}
	return false;
}

// Finestre di Gravity visibili, nell'ordine in cui si disegnano (l'ultima e' sopra)
int leggi_finestre(FinG* out, int massimo, int sw, int sh)
{
	int n = 0;
	__try {
		uintptr_t testa = *reinterpret_cast<uintptr_t*>(GESTORE_FINESTRE + 0x174);
		if (testa < 0x10000)
			return 0;
		uintptr_t nodo = *reinterpret_cast<uintptr_t*>(testa);
		for (int k = 0; nodo != testa && nodo >= 0x10000 && k < 1000 && n < massimo; ++k) {
			uintptr_t f = *reinterpret_cast<uintptr_t*>(nodo + 8);
			if (f >= 0x10000 && *reinterpret_cast<int*>(f + 0x28) != 0 && !sopra_al_mondo(f)) {
				int x = *reinterpret_cast<int*>(f + 0x1c), y = *reinterpret_cast<int*>(f + 0x20);
				int w = *reinterpret_cast<int*>(f + 0x14), h = *reinterpret_cast<int*>(f + 0x18);
				// niente finestre vuote o grandi come lo schermo (contenitori)
				if (w > 0 && h > 0 && w < 10000 && h < 10000 && !(w >= sw * 9 / 10 && h >= sh * 9 / 10)) {
					out[n].p = f;
					out[n].r = { x, y, x + w, y + h };
					++n;
				}
			}
			nodo = *reinterpret_cast<uintptr_t*>(nodo);
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return n;
	}
	return n;
}

void aggiorna_ordine()
{
	g_nfin = leggi_finestre(g_fin, MAX_FIN, g_larghezza, g_altezza);
	bool nostre = qualcuna_aperta();
	std::unordered_set<uintptr_t> vis;
	for (int i = 0; i < g_nfin; ++i)
		vis.insert(g_fin[i].p);
	if (nostre && !g_nostre_prima)
		g_sopra.clear(); // il catalogo si apre sopra a tutte
	else if (nostre) {
		bool input_recente = GetTickCount() - g_input_gioco < 1000;
		for (int i = 0; i < g_nfin; ++i) {
			const auto& f = g_fin[i];
			if (g_visibili_prima.count(f.p))
				continue;
			// Anche senza un clic recente (Alt o apertura dal server), una nuova finestra
			// sovrapposta a Raffina deve ricevere il mouse ed Esc. leggi_finestre esclude nomi e barre.
			RECT r, intersezione;
			bool copre_raffina = raffina_rect(r) && IntersectRect(&intersezione, &r, &f.r);
			if (copre_raffina)
				raffina_clic_fuori(WM_KILLFOCUS);
			if ((input_recente || copre_raffina) && g_sopra.insert(f.p).second)
				g_sporco = true;
		}
	}
	for (auto it = g_sopra.begin(); it != g_sopra.end();)
		it = vis.count(*it) ? std::next(it) : g_sopra.erase(it);
	g_visibili_prima = std::move(vis);
	g_nostre_prima = nostre;
}

// Il punto e' coperto da una finestra di Gravity che sta sopra il catalogo?
bool coperto(int x, int y)
{
	for (int i = 0; i < g_nfin; ++i)
		if (g_sopra.count(g_fin[i].p) && pnt_dentro(g_fin[i].r, x, y))
			return true;
	return false;
}

// Clic fuori dal catalogo (o su un suo pezzo coperto): la finestra di Gravity piu' in alto sotto il mouse va sopra
void clic_su_gravity(int x, int y)
{
	for (int i = g_nfin - 1; i >= 0; --i)
		if (pnt_dentro(g_fin[i].r, x, y)) {
			if (g_sopra.insert(g_fin[i].p).second)
				g_sporco = true;
			return;
		}
}

bool dentro_strati(int x, int y)
{
	for (Nostra& n : NOSTRE)
		if (n.strato.pieno && pnt_dentro(n.strato.area, x, y))
			return true;
	return g_strato_conf.pieno && pnt_dentro(g_strato_conf.area, x, y);
}

// Finestra nostra che riceve il mouse: quella che si sta trascinando, se no la piu' in alto sotto il mouse (se non e'
// coperta da una finestra di Gravity che sta sopra). -1 = nessuna.
int bersaglio(int x, int y)
{
	prepara_ordine();
	for (int i = 0; i < N_NOSTRE; ++i)
		if (NOSTRE[i].aperta() && NOSTRE[i].trascinata())
			return i;
	if (coperto(x, y))
		return -1;
	for (int k = N_NOSTRE - 1; k >= 0; --k) {
		Nostra& n = NOSTRE[g_ordine[k]];
		if (n.aperta() && n.sopra(x, y))
			return g_ordine[k];
	}
	return -1;
}

bool e_mouse(UINT msg)
{
	switch (msg) {
		case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
		case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
		case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK:
		case WM_MOUSEWHEEL:
			return true;
	}
	return false;
}

bool e_tasto(UINT msg)
{
	switch (msg) {
		case WM_KEYDOWN: case WM_KEYUP: case WM_CHAR:
		case WM_IME_CHAR: case WM_IME_COMPOSITION: case WM_IME_STARTCOMPOSITION: case WM_IME_ENDCOMPOSITION:
			return true;
	}
	return false;
}

// Conserva il destinatario effettivo: l'ordine puo' cambiare a mouse fermo.
int g_destinatario = -1;

void aggiorna_hover(int b, WPARAM wp)
{
	for (int i = 0; i < N_NOSTRE; ++i) {
		Nostra& n = NOSTRE[i];
		if (i != b && i != g_destinatario)
			continue;
		if (n.aperta()) {
			n.mouse_sporco = true;
			if (b != g_destinatario)
				n.ridisegna = true;
			n.mouse(WM_MOUSEMOVE, i == b ? g_mx : -10000, i == b ? g_my : -10000, wp);
		}
	}
	g_destinatario = b;
}

bool gestisci_dentro(UINT msg, WPARAM wp, LPARAM lp)
{
	bool aperte = qualcuna_aperta() || conferma_aperta();
	if (msg == WM_MOUSEMOVE) {
		bool prima = dentro_strati(g_mx, g_my);
		mouse_da_lparam(lp);
		// muovendo il mouse sopra le nostre finestre (evidenziati, tooltip) si ridisegna al massimo ogni
		// MOUSE_MS: ogni ridisegno del catalogo costa ~10 ms e a ogni fotogramma dimezzava gli FPS (05/12/2026)
		if (aperte && (prima || dentro_strati(g_mx, g_my) || qualcuna_trascinata() || conferma_trascinata()))
			g_mouse_sporco = true;
		conferma_mouse(msg, g_mx, g_my, wp);
		icone_buff_mouse(msg, g_mx, g_my, wp); // barre dei buff (icone_buff.cpp)
		chat_mouse(msg, g_mx, g_my); // si trascina il bordo destro della chat (chat.cpp); il movimento passa sempre
		// il mouse c'e' solo per la finestra che lo riceve: sotto un'altra finestra (nostra o di Gravity) niente evidenziati
		aggiorna_hover(conferma_aperta() ? -1 : bersaglio(g_mx, g_my), wp);
		return false; // passa sempre
	}
	if (e_mouse(msg)) {
		if (msg != WM_MOUSEWHEEL)
			mouse_da_lparam(lp);
		if (conferma_aperta()) {
			g_sporco = true;
			conferma_mouse(msg, g_mx, g_my, wp);
			return true; // finestra modale: niente al gioco
		}
		if ((msg == WM_LBUTTONUP || (msg == WM_LBUTTONDOWN && bersaglio(g_mx, g_my) < 0)) && chat_mouse(msg, g_mx, g_my))
			return true; // bordo destro della chat (chat.cpp)
		if ((msg == WM_LBUTTONUP || bersaglio(g_mx, g_my) < 0) && icone_buff_mouse(msg, g_mx, g_my, wp))
			return true; // barre dei buff che si spostano (icone_buff.cpp)
		bool giu = msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_LBUTTONDBLCLK || msg == WM_RBUTTONDBLCLK;
		int b = bersaglio(g_mx, g_my);
		if (b >= 0) {
			NOSTRE[b].ridisegna = true;
			if ((msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) && NOSTRE[b].mano && NOSTRE[b].mano(g_mx, g_my))
				cursore_clic();
			if (giu) {
				g_sopra.clear(); // clic su una finestra nostra: torna sopra a tutte, e sopra alle altre nostre
				porta_su(b);
				for (int i = 0; i < N_NOSTRE; ++i)
					if (i != b && NOSTRE[i].aperta())
						NOSTRE[i].clic_fuori(msg);
			}
			if (NOSTRE[b].mouse(msg, g_mx, g_my, wp))
				return true;
		}
		if (giu && qualcuna_aperta())
			clic_su_gravity(g_mx, g_my);
		if (giu)
			g_input_gioco = GetTickCount();
		for (Nostra& n : NOSTRE)
			if (n.aperta())
				n.clic_fuori(msg);
		return false;
	}
	// Tasto per aprire Project NT Settings (con Alt arriva come WM_SYSKEYDOWN), non con la conferma aperta
	if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN || msg == WM_SYSCHAR || msg == WM_SYSKEYUP) && !conferma_aperta() &&
	    impostazioni_tasto_apri(msg, wp, lp)) {
		g_sporco = true;
		return true;
	}
	if (e_tasto(msg)) {
		if (aperte)
			g_sporco = true;
		if (conferma_tasto(msg, wp, lp)) // aperta: prende tutti i tasti
			return true;
		prepara_ordine();
		for (int k = N_NOSTRE - 1; k >= 0; --k) // dalla piu' in alto: la prima che ha il fuoco prende il tasto
			if (NOSTRE[g_ordine[k]].aperta() && NOSTRE[g_ordine[k]].tasto(msg, wp, lp))
				return true;
		if (msg == WM_KEYDOWN)
			g_input_gioco = GetTickCount();
		return false;
	}
	return false;
}

// Rilascio dei tasti del mouse (Simone, 08/12/2026: personaggio e interfaccia bloccati, si esce solo con Alt+F4):
// se la pressione e' andata al gioco (per esempio sul bordo della chat, su una maniglia o trascinando un oggetto di
// Gravity), anche il rilascio deve arrivargli, anche sopra una finestra nostra. Altrimenti il client resta "con il tasto
// giu'" e manda tutti i clic successivi a quello che stava trascinando.
bool g_sinistro_al_gioco = false;
bool g_destro_al_gioco = false;

// La quantita' puo' essere confermata dopo il rilascio, anche con il mouse altrove.
// Un nuovo clic nell'inventario invece inizia un'operazione distinta.
bool clic_inventario(int x, int y)
{
	// Dopo la chiusura dell'ultima finestra nostra g_fin non si aggiorna piu'.
	const auto* slot = reinterpret_cast<const uintptr_t*>(GESTORE_FINESTRE + 0x1bc);
	if (!pnt_leggibile(slot, sizeof(*slot)))
		return false;
	__try {
		const uintptr_t inventario = *slot;
		return inventario && pnt_gravity_sotto(x, y) == inventario;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

bool gestisci(UINT msg, WPARAM wp, LPARAM lp)
{
	bool preso = gestisci_dentro(msg, wp, lp);
	switch (msg) {
		case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
			g_sinistro_al_gioco = !preso;
			if (raffina_rilascio_pendente() && !preso && clic_inventario(g_mx, g_my))
				raffina_azzera_rilascio();
			break;
		case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK:
			g_destro_al_gioco = !preso;
			break;
		case WM_LBUTTONUP:
			if (g_sinistro_al_gioco) {
				if (preso && raffina_aperta() && !conferma_aperta()) {
					const int i = bersaglio(g_mx, g_my);
					if (i >= 0 && NOSTRE[i].aperta == raffina_aperta) {
						raffina_proteggi_rilascio(g_mx, g_my);
					}
				}
				preso = false;
			}
			g_sinistro_al_gioco = false;
			break;
		case WM_RBUTTONUP:
			if (g_destro_al_gioco)
				preso = false;
			g_destro_al_gioco = false;
			break;
	}
	return preso;
}

LRESULT CALLBACK mia_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
	if (cursore_messaggio(hwnd, msg, wp, lp))
		return TRUE;
	bool preso = false;
	motore_messaggio(hwnd, msg, wp); // Alt+Tab a schermo intero
	__try {
		preso = gestisci(msg, wp, lp);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		preso = false;
	}
	if (preso)
		return 0;
	return CallWindowProcA(g_proc_gioco, hwnd, msg, wp, lp);
}

void aggancia_finestra()
{
	if (g_proc_gioco != nullptr)
		return;
	HWND h = *reinterpret_cast<HWND*>(HWND_GIOCO);
	if (h == nullptr || !IsWindow(h))
		return;
	DWORD pid = 0;
	GetWindowThreadProcessId(h, &pid);
	if (pid != GetCurrentProcessId())
		return;
	g_hwnd = h;
	g_proc_gioco = reinterpret_cast<WNDPROC>(SetWindowLongPtrA(h, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&mia_proc)));
	if (g_proc_gioco) {
		// All'avvio WM_ACTIVATEAPP puo' essere gia' passato. In Classic controlla il modo
		// al prossimo fotogramma come al rientro da Alt+Tab, dopo il rilascio del DC.
		if (!motore_d3d11_acceso() && GetForegroundWindow() == h)
			motore_messaggio(h, WM_ACTIVATEAPP, TRUE);
		cursore_avvio(h);
	}
	pnt_log("interfaccia: finestra del gioco agganciata (%s)", g_proc_gioco ? "ok" : "NON riuscito");
}

} // namespace

// --- Strumenti di disegno ------------------------------------------------------------------------------------------

// Limita la scala di una finestra fissa allo spazio sullo schermo, anche con scala manuale.
void pnt_disegna_in_scala(HDC dc, float scala, void (*disegna)(HDC))
{
	float prima = g_scala;
	__try {
		g_scala = scala;
		disegna(dc);
	} __finally {
		g_scala = prima;
	}
}

const PntIcona* pnt_suggerimento_nativo(const std::string& testo)
{
	static std::string precedente;
	static PntIcona immagine;
	if (testo == precedente)
		return immagine.w ? &immagine : nullptr;
	precedente = testo;
	int w, h;
	if (!disegna_balloon(testo.c_str(), w, h)) {
		immagine.w = 0;
		return nullptr;
	}
	immagine.w = w;
	immagine.h = h;
	if (immagine.pixel.empty())
		pnt_log("raffina: tooltip nativo attivo (%d x %d)", w, h);
	immagine.pixel.resize(size_t(w) * h);
	// Il gioco applica lo sfondo solo durante la composizione.
	const uint32_t fondo = g_tmp_fin.bit[0] & 0xffffff;
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			const auto rgb = g_tmp_fin.bit[y * g_tmp_fin.w + x] & 0xffffff;
			immagine.pixel[y * w + x] = rgb == fondo ? PNT_SFONDO_SUGGERIMENTO_OGGETTO : 0xff000000u | rgb;
		}
	}
	return &immagine;
}

float pnt_scala()
{
	return g_scala;
}

int pnt_s(float v)
{
	return pnt_s(v, g_scala);
}

HFONT pnt_font(int px, bool grassetto)
{
	return pnt_font_pixel(pnt_s(static_cast<float>(px)), grassetto);
}

HFONT pnt_font_pixel(int h, bool grassetto)
{
	// A parità di altezza e peso, solo il fabbro usa i caratteri a bordi netti.
	const int chiave = 4 * h + 2 * grassetto + g_font_netto;
	auto f = g_font.find(chiave);
	if (f != g_font.end())
		return f->second;
	HFONT nuovo = CreateFontA(-h, 0, 0, 0, grassetto ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_DEFAULT_PRECIS,
	                          CLIP_DEFAULT_PRECIS, g_font_netto ? NONANTIALIASED_QUALITY : CLEARTYPE_QUALITY, DEFAULT_PITCH, "Tahoma");
	g_font[chiave] = nuovo;
	return nuovo;
}

void pnt_riempi(HDC dc, const RECT& r, COLORREF c)
{
	SetDCBrushColor(dc, c);
	FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void pnt_bordo(HDC dc, const RECT& r, COLORREF c)
{
	SetDCBrushColor(dc, c);
	FrameRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void pnt_tondo(HDC dc, const RECT& r, COLORREF pieno, COLORREF bordo, int raggio)
{
	HGDIOBJ p = SelectObject(dc, GetStockObject(DC_PEN));
	HGDIOBJ b = SelectObject(dc, GetStockObject(DC_BRUSH));
	SetDCPenColor(dc, bordo);
	SetDCBrushColor(dc, pieno);
	RoundRect(dc, r.left, r.top, r.right, r.bottom, raggio, raggio);
	SelectObject(dc, p);
	SelectObject(dc, b);
}

void pnt_linea(HDC dc, int x0, int y0, int x1, int y1, COLORREF c, int spessore)
{
	HPEN penna = CreatePen(PS_SOLID, spessore < 1 ? 1 : spessore, c);
	HGDIOBJ p = SelectObject(dc, penna);
	MoveToEx(dc, x0, y0, nullptr);
	LineTo(dc, x1, y1);
	SelectObject(dc, p);
	DeleteObject(penna);
}

// Misure dei testi ricordate (05/12/2026): su questo client GetTextExtentPoint32 costa decine di microsecondi (vedi
// ridisegno.cpp) e DrawText la chiama per ogni scritta. I font sono solo quelli di pnt_font (mai cancellati): la
// chiave e' l'handle del font + il testo. Il dc deve avere gia' il font selezionato.
std::unordered_map<std::string, SIZE> g_misure_testi;
std::string g_chiave_testo;

SIZE misura(HDC dc, HFONT f, const char* testo, int n)
{
	g_chiave_testo.assign(reinterpret_cast<const char*>(&f), sizeof(f));
	g_chiave_testo.append(testo, static_cast<size_t>(n));
	auto it = g_misure_testi.find(g_chiave_testo);
	if (it != g_misure_testi.end())
		return it->second;
	SIZE dim = {};
	GetTextExtentPoint32A(dc, testo, n, &dim);
	if (g_misure_testi.size() > 20000)
		g_misure_testi.clear();
	g_misure_testi.emplace(g_chiave_testo, dim);
	return dim;
}

// Come DrawText su una riga (DT_LEFT/CENTER/RIGHT, DT_TOP/VCENTER/BOTTOM, DT_END_ELLIPSIS, ritaglio nel riquadro),
// ma con le misure ricordate e un solo ExtTextOut.
void pnt_scrivi(HDC dc, const RECT& r, const char* testo, COLORREF c, HFONT f, UINT formato)
{
	if (testo == nullptr)
		return;
	int n = static_cast<int>(strlen(testo));
	if (n == 0)
		return;
	HGDIOBJ prima = SelectObject(dc, f);
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, c);
	// Solo i messaggi su piu' righe richiedono DrawText. DT_VCENTER da solo
	// funziona su una riga, quindi centriamo il blocco dopo averlo misurato.
	if (formato & DT_WORDBREAK) {
		RECT area = r;
		const UINT stile = (formato & ~DT_VCENTER) | DT_NOPREFIX;
		if (formato & DT_VCENTER) {
			RECT misura_testo = r;
			const int altezza = DrawTextA(dc, testo, n, &misura_testo, stile | DT_CALCRECT);
			area.top += std::max(0L, (r.bottom - r.top - altezza) / 2);
		}
		DrawTextA(dc, testo, n, &area, stile);
		SelectObject(dc, prima);
		return;
	}
	SIZE dim = misura(dc, f, testo, n);
	int w = r.right - r.left;
	std::string corto;
	const char* scritta = testo;
	int lun = n;
	if ((formato & DT_END_ELLIPSIS) && dim.cx > w) {
		// il prefisso piu' lungo che con "..." ci sta (come DrawText)
		int lo = 0, hi = n;
		while (lo < hi) {
			int m = (lo + hi + 1) / 2;
			corto.assign(testo, static_cast<size_t>(m));
			corto += "...";
			if (misura(dc, f, corto.c_str(), static_cast<int>(corto.size())).cx <= w)
				lo = m;
			else
				hi = m - 1;
		}
		corto.assign(testo, static_cast<size_t>(lo));
		corto += "...";
		scritta = corto.c_str();
		lun = static_cast<int>(corto.size());
		dim = misura(dc, f, scritta, lun);
	}
	int x = r.left, y = r.top;
	if (formato & DT_CENTER)
		x = r.left + (w - dim.cx) / 2;
	else if (formato & DT_RIGHT)
		x = r.right - dim.cx;
	if (formato & DT_VCENTER)
		y = r.top + (r.bottom - r.top - dim.cy) / 2;
	else if (formato & DT_BOTTOM)
		y = r.bottom - dim.cy;
	ExtTextOutA(dc, x, y, ETO_CLIPPED, &r, scritta, static_cast<UINT>(lun), nullptr);
	SelectObject(dc, prima);
}

int pnt_larghezza_testo(HDC dc, const char* testo, HFONT f)
{
	HGDIOBJ prima = SelectObject(dc, f);
	SIZE dim = misura(dc, f, testo, static_cast<int>(strlen(testo)));
	SelectObject(dc, prima);
	return dim.cx;
}

void pnt_disegna_icona(HDC dc, int x, int y, int lato, const PntIcona* icona)
{
	if (icona == nullptr || icona->w <= 0) { // icona che non c'e' nemmeno nei GRF: riquadro vuoto
		int m = lato / 5;
		RECT r = { x + m, y + m, x + lato - m, y + lato - m };
		pnt_tondo(dc, r, RGB(236, 240, 246), RGB(196, 204, 220), pnt_s(6));
		return;
	}
	int w = icona->w * lato / 24, h = icona->h * lato / 24; // le icone sono 24x24: si scalano come il resto
	pnt_disegna_pezzo(dc, x + (lato - w) / 2, y + (lato - h) / 2, w, h, icona);
}

void pnt_ritaglio(const RECT* r)
{
	g_ritaglio_on = r != nullptr;
	if (r != nullptr)
		g_ritaglio = *r;
}

void pnt_libera_bitmap(const PntIcona* icona)
{
	auto i = g_bitmap_icone.find(icona);
	if (i != g_bitmap_icone.end()) {
		DeleteObject(i->second);
		g_bitmap_icone.erase(i);
	}
}

void pnt_disegna_pezzo(HDC dc, int x, int y, int w, int h, const PntIcona* icona, int sx, int sy, int sw, int sh)
{
	if (icona == nullptr || icona->w <= 0 || w <= 0 || h <= 0)
		return;
	if (sw < 0)
		sw = icona->w - sx;
	if (sh < 0)
		sh = icona->h - sy;
	if (sw <= 0 || sh <= 0)
		return;
	// Dentro un nostro strato (memoria nostra, 32 bit): si fonde a mano, senza passare dal GDI di Windows. Ogni
	// AlphaBlend e' una chiamata al kernel: centinaia per ogni ridisegno del catalogo (05/12/2026). Stesso risultato:
	// AlphaBlend con AC_SRC_ALPHA e pixel premoltiplicati, ingrandimento al pixel piu' vicino.
	if (Strato* st = g_strato_in_disegno; st != nullptr && dc == st->dc && sx >= 0 && sy >= 0 && sx + sw <= icona->w &&
	                                      sy + sh <= icona->h) {
		GdiFlush(); // il GDI potrebbe avere ancora disegni in coda sullo strato
		const RECT& c = st->area;
		int x0 = std::max<int>(x, c.left), x1 = std::min<int>(x + w, c.right);
		int y0 = std::max<int>(y, c.top), y1 = std::min<int>(y + h, c.bottom);
		if (g_ritaglio_on) {
			x0 = std::max<int>(x0, g_ritaglio.left);
			x1 = std::min<int>(x1, g_ritaglio.right);
			y0 = std::max<int>(y0, g_ritaglio.top);
			y1 = std::min<int>(y1, g_ritaglio.bottom);
		}
		for (int yy = y0; yy < y1; ++yy) {
			const uint32_t* src = icona->pixel.data() + static_cast<size_t>(sy + (yy - y) * sh / h) * icona->w + sx;
			uint32_t* dst = st->bit + static_cast<size_t>(yy) * st->w;
			for (int xx = x0; xx < x1; ++xx) {
				uint32_t p = src[(xx - x) * sw / w];
				uint32_t a = p >> 24;
				if (a == 0)
					continue;
				if (a == 255) {
					dst[xx] = p;
					continue;
				}
				uint32_t d = dst[xx], inv = 255 - a;
				uint32_t rb = (((d & 0x00ff00ff) * inv + 0x00800080) >> 8) & 0x00ff00ff;
				uint32_t ag = ((((d >> 8) & 0x00ff00ff) * inv + 0x00800080) >> 8) & 0x00ff00ff;
				dst[xx] = p + (rb | (ag << 8));
			}
		}
		return;
	}
	auto b = g_bitmap_icone.find(icona);
	HBITMAP bmp;
	if (b == g_bitmap_icone.end()) {
		BITMAPINFO bi = {};
		bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
		bi.bmiHeader.biWidth = icona->w;
		bi.bmiHeader.biHeight = -icona->h;
		bi.bmiHeader.biPlanes = 1;
		bi.bmiHeader.biBitCount = 32;
		bi.bmiHeader.biCompression = BI_RGB;
		void* bit = nullptr;
		bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bit, nullptr, 0);
		if (bmp != nullptr && bit != nullptr)
			memcpy(bit, icona->pixel.data(), icona->pixel.size() * 4);
		g_bitmap_icone[icona] = bmp;
	} else {
		bmp = b->second;
	}
	if (bmp == nullptr)
		return;
	if (g_dc_icone == nullptr)
		g_dc_icone = CreateCompatibleDC(nullptr);
	HGDIOBJ prima = SelectObject(g_dc_icone, bmp);
	BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
	AlphaBlend(dc, x, y, w, h, g_dc_icone, sx, sy, sw, sh, bf);
	SelectObject(g_dc_icone, prima);
}

bool pnt_dentro(const RECT& r, int x, int y)
{
	return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

void pnt_numero(char* out, size_t n, int64_t v)
{
	char tmp[32];
	sprintf_s(tmp, "%lld", static_cast<long long>(v < 0 ? -v : v));
	size_t l = strlen(tmp), k = 0;
	if (v < 0 && k + 1 < n)
		out[k++] = '-';
	for (size_t i = 0; i < l && k + 1 < n; ++i) {
		if (i > 0 && (l - i) % 3 == 0 && k + 1 < n)
			out[k++] = ',';
		out[k++] = tmp[i];
	}
	out[k] = '\0';
}

int pnt_schermo_larghezza()
{
	return g_larghezza;
}

int pnt_schermo_altezza()
{
	return g_altezza;
}

int pnt_mouse_x()
{
	return g_mx;
}

int pnt_mouse_y()
{
	return g_my;
}

// Finestra di Gravity che sta in cima nel punto (0 se nessuna o se c'e' sopra una finestra nostra). La lista del
// gestore va dalla piu' in basso alla piu' in alto (come in clic_su_gravity).
uintptr_t pnt_gravity_sotto(int x, int y)
{
	if (bersaglio(x, y) >= 0)
		return 0;
	static FinG fin[MAX_FIN];
	int n = leggi_finestre(fin, MAX_FIN, g_larghezza, g_altezza);
	for (int i = n - 1; i >= 0; --i)
		if (pnt_dentro(fin[i].r, x, y))
			return fin[i].p;
	return 0;
}

// Toglie dal dc le finestre di Gravity visibili che toccano l'area (icone_buff.cpp: le icone stanno sotto a tutte, come
// quelle del client). Restituisce quante sono. Nomi e fumetti non contano (sopra_al_mondo).
int pnt_gravity_escludi(HDC dc, const RECT& area)
{
	static FinG fin[MAX_FIN];
	int n = leggi_finestre(fin, MAX_FIN, g_larghezza, g_altezza), quante = 0;
	for (int i = 0; i < n; ++i) {
		RECT x;
		if (!IntersectRect(&x, &fin[i].r, &area))
			continue;
		ExcludeClipRect(dc, x.left, x.top, x.right, x.bottom);
		++quante;
	}
	return quante;
}

// --- Ogni fotogramma -----------------------------------------------------------------------------------------------

// Tempi delle finestre nostre per profilo.cpp: ridisegni (rendi) e copie sullo schermo (AlphaBlend)
LONGLONG g_t_rendi = 0, g_t_copia = 0;
unsigned g_n_rendi = 0, g_n_copia = 0;
LONGLONG g_pixel_copia = 0;

LONGLONG orologio()
{
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return t.QuadPart;
}

PntCursore cursore_finestre()
{
	if (conferma_aperta())
		return PntCursore::Freccia;
	int i = qualcuna_aperta() ? bersaglio(g_mx, g_my) : -1;
	if (i < 0)
		return PntCursore::Gioco;
	auto mano = NOSTRE[i].mano;
	return mano && mano(g_mx, g_my) ? PntCursore::Mano : PntCursore::Freccia;
}

bool interfaccia_input_attivo()
{
	return g_proc_gioco && IsWindow(g_hwnd);
}

void interfaccia_disegna(HDC dc, int larghezza, int altezza)
{
	g_larghezza = larghezza;
	g_altezza = altezza;
	aggancia_finestra();
	bool cursore_nativo = cursore_fine_fotogramma();
	aggiorna_scala();
	// Connessione caduta o fuori dalla partita (login, scelta del personaggio): le nostre finestre si chiudono
	// (prima il catalogo restava aperto sopra il login e la conferma bloccava il clic su "disconnected").
	static bool in_gioco_prima = false;
	bool in_gioco = *reinterpret_cast<int*>(0xe8e300 + 0x58) == 1; // gestore delle modalita': 1 = in gioco
	bool persa = pnt_connessione_persa();
	if (persa || (in_gioco_prima && !in_gioco)) {
		if (qualcuna_aperta() || conferma_aperta())
			pnt_log("interfaccia: %s, chiudo le finestre nostre", persa ? "connessione persa" : "uscita dalla partita");
		for (Nostra& n : NOSTRE)
			n.chiudi();
		conferma_chiudi();
	}
	in_gioco_prima = in_gioco;
	if (!in_gioco || persa)
		raffina_azzera_rilascio();
	impostazioni_ogni_fotogramma();

	bool cat = qualcuna_aperta(), conf = conferma_aperta();
	if (cat || conf || g_nostre_prima)
		aggiorna_ordine();
	if (!cat && !conf) {
		g_destinatario = -1;
		for (Nostra& n : NOSTRE) {
			n.strato.pieno = false;
			n.prima = false;
		}
		g_strato_conf.pieno = false;
		g_conf_prima = false;
		return;
	}
	DWORD ora = GetTickCount();
	static DWORD ultimo_mouse = 0;
	const bool muove = g_mouse_sporco && (ora - ultimo_mouse >= MOUSE_MS || qualcuna_trascinata() || conferma_trascinata());
	if (conf != g_conf_prima || ora - g_ultimo_disegno >= RIDISEGNO_MS)
		g_sporco = true;
	for (int i = 0; i < N_NOSTRE; ++i) {
		Nostra& n = NOSTRE[i];
		bool a = n.aperta();
		if (a != n.prima || (a && (n.strato.w != g_larghezza || n.strato.h != g_altezza)))
			g_sporco = true;
		if (a && !n.prima) { // appena aperta: sopra a tutte
			porta_su(i);
			g_sopra.clear();
		}
	}
	const int destinatario = conf ? -1 : bersaglio(g_mx, g_my);
	const bool cambio = destinatario != g_destinatario;
	if (cambio)
		aggiorna_hover(destinatario, 0);
	const bool mouse = muove || cambio;
	const bool animazione = raffina_animazione(ora);
	bool richiesto = false;
	for (const Nostra& n : NOSTRE)
		richiesto |= n.ridisegna;
	if (g_sporco || mouse || richiesto || animazione) {
		const bool completo = g_sporco || (conf && (mouse || richiesto));
		LONGLONG t0 = orologio();
		++g_n_rendi;
		pnt_profilo_nostre(true);
		struct Fine {
			LONGLONG t0;
			~Fine()
			{
				g_t_rendi += orologio() - t0;
				pnt_profilo_nostre(false);
			}
		} fine{ t0 };
		g_sporco = false;
		if (mouse || completo) {
			ultimo_mouse = ora;
			g_mouse_sporco = false;
		}
		if (completo)
			g_ultimo_disegno = ora;
		RECT a;
		int m = pnt_s(320); // margine per suggerimenti e tendine che escono dalla finestra
		for (Nostra& n : NOSTRE) {
			const bool aggiorna = completo || n.ridisegna || (mouse && n.mouse_sporco);
			if (!aggiorna && !(animazione && n.aperta == raffina_aperta))
				continue;
			n.ridisegna = n.mouse_sporco = false;
			if (n.aperta() && n.rect(a)) {
				const int margine = aggiorna ? m : 0;
				RECT e = { a.left - margine, a.top - margine, a.right + margine, a.bottom + margine };
				// Durante l'animazione conserva anche i suggerimenti fuori dalla finestra.
				if (!aggiorna && n.strato.pieno)
					UnionRect(&e, &e, &n.strato.area);
				rendi(n.strato, e, n.disegna);
			} else
				n.strato.pieno = false;
		}
		if (conf && completo) {
			// la prima volta il riquadro non si conosce ancora: tutto lo schermo
			RECT e = { 0, 0, g_larghezza, g_altezza };
			if (g_conf_prima && conferma_rect(a))
				e = { a.left - m, a.top - m, a.right + m, a.bottom + m };
			rendi(g_strato_conf, e, [](HDC d) { conferma_disegna(d); });
			if (!g_conf_prima)
				g_sporco = true; // si rifa' subito con il riquadro giusto
		} else if (!conf)
			g_strato_conf.pieno = false;
	}
	for (Nostra& n : NOSTRE) {
		n.prima = n.aperta();
		// semitrasparente solo se la finestra si sposta: non mentre si trascina un cursore delle impostazioni
		aggiorna_alfa(n.strato, n.prima && n.trascinata() &&
		              !(n.trascinata == impostazioni_trascinata && impostazioni_cursore()) &&
		              !(n.aperta == raffina_aperta && raffina_scorrimento()));
	}
	g_conf_prima = conf;
	aggiorna_alfa(g_strato_conf, conferma_trascinata());
	LONGLONG t1 = orologio();
	prepara_ordine();
	copia_finestre(dc);
	g_t_copia += orologio() - t1;
	++g_n_copia;
	for (const Nostra& n : NOSTRE)
		if (n.strato.pieno)
			g_pixel_copia += static_cast<LONGLONG>(n.strato.area.right - n.strato.area.left) * (n.strato.area.bottom - n.strato.area.top);
	if (g_strato_conf.pieno)
		g_pixel_copia += static_cast<LONGLONG>(g_strato_conf.area.right - g_strato_conf.area.left) * (g_strato_conf.area.bottom - g_strato_conf.area.top);
	// Solo il cursore disegnato dal gioco resta sotto le nostre finestre.
	if (!cursore_nativo && g_mx >= 0 && g_my >= 0) {
		auto forma = cursore_finestre();
		if (forma != PntCursore::Gioco)
			cursore_disegna(dc, g_mx, g_my, forma);
	}
}

void pnt_ridisegna(tDisegno disegna)
{
	if (!disegna)
		g_sporco = true;
	else
		for (Nostra& n : NOSTRE)
			if (n.disegna == disegna)
				n.ridisegna = true;
}

void pnt_tempi_interfaccia(double freq, double secondi)
{
	if (g_n_rendi + g_n_copia == 0)
		return;
	pnt_log("profilo:   nostre finestre: %.1f ridisegni/s da %.2f ms, copia sullo schermo %.2f ms per fotogramma (%.0f pixel)",
	        g_n_rendi / secondi, g_n_rendi ? g_t_rendi * 1000.0 / freq / g_n_rendi : 0.0,
	        g_n_copia ? g_t_copia * 1000.0 / freq / g_n_copia : 0.0, g_n_copia ? static_cast<double>(g_pixel_copia) / g_n_copia : 0.0);
	g_t_rendi = g_t_copia = g_pixel_copia = 0;
	g_n_rendi = g_n_copia = 0;
}
