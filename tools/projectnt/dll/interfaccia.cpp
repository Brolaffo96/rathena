// Project NT: finestre nostre sopra il gioco (catalogo del mercato, conferma d'acquisto).
//
// - Disegno: GDI sul fotogramma finito (dllmain.cpp, disegna_sopra), poi il cursore a freccia sopra le nostre
//   finestre (il cursore del gioco e' nel fotogramma, sotto di loro).
// - Mouse e tastiera: il client 2022 li legge dai messaggi di Windows (CMouse, 0x907a40: WM_LBUTTONDOWN ecc.).
//   Si sostituisce la procedura della finestra del gioco (HWND in 0x113b810): i clic e la rotella sopra le nostre
//   finestre e i tasti quando il campo di ricerca e' attivo non arrivano al gioco. WM_MOUSEMOVE passa sempre
//   (il gioco deve sapere dov'e' il mouse).
// - Scala: dall'altezza dello schermo (1080 = 1.0), oppure [interfaccia] scala in projectnt.ini.
#include "projectnt.hpp"

#include <cstdio>
#include <cstring>
#include <unordered_map>

#pragma comment(lib, "msimg32.lib")

namespace {

const uintptr_t HWND_GIOCO = 0x113b810;

HWND g_hwnd = nullptr;
WNDPROC g_proc_gioco = nullptr;
int g_larghezza = 0, g_altezza = 0; // fotogramma
int g_mx = -1, g_my = -1;           // mouse in coordinate del fotogramma
float g_scala = 1.0f;
float g_scala_ini = 0.0f; // 0 = automatica
DWORD g_ini_letto = 0;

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
	float s = g_scala_ini;
	if (s <= 0.0f) {
		s = g_altezza > 0 ? g_altezza / 1080.0f : 1.0f;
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

bool gestisci(UINT msg, WPARAM wp, LPARAM lp)
{
	if (msg == WM_MOUSEMOVE) {
		mouse_da_lparam(lp);
		conferma_mouse(msg, g_mx, g_my, wp);
		catalogo_mouse(msg, g_mx, g_my, wp);
		return false; // passa sempre
	}
	if (e_mouse(msg)) {
		if (msg != WM_MOUSEWHEEL)
			mouse_da_lparam(lp);
		if (conferma_aperta()) {
			conferma_mouse(msg, g_mx, g_my, wp);
			return true; // finestra modale: niente al gioco
		}
		if (catalogo_mouse(msg, g_mx, g_my, wp))
			return true;
		catalogo_clic_fuori(msg);
		return false;
	}
	if (e_tasto(msg)) {
		if (conferma_tasto(msg, wp, lp)) // aperta: prende tutti i tasti
			return true;
		return catalogo_tasto(msg, wp, lp);
	}
	return false;
}

LRESULT CALLBACK mia_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
	bool preso = false;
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
	pnt_log("interfaccia: finestra del gioco agganciata (%s)", g_proc_gioco ? "ok" : "NON riuscito");
}

} // namespace

// --- Strumenti di disegno ------------------------------------------------------------------------------------------

float pnt_scala()
{
	return g_scala;
}

int pnt_s(float v)
{
	return static_cast<int>(v * g_scala + (v >= 0 ? 0.5f : -0.5f));
}

HFONT pnt_font(int px, bool grassetto)
{
	int h = pnt_s(static_cast<float>(px));
	int chiave = h * 2 + (grassetto ? 1 : 0);
	auto f = g_font.find(chiave);
	if (f != g_font.end())
		return f->second;
	HFONT nuovo = CreateFontA(-h, 0, 0, 0, grassetto ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_DEFAULT_PRECIS,
	                          CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, "Tahoma");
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

void pnt_scrivi(HDC dc, const RECT& r, const char* testo, COLORREF c, HFONT f, UINT formato)
{
	HGDIOBJ prima = SelectObject(dc, f);
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, c);
	RECT q = r;
	DrawTextA(dc, testo, -1, &q, formato | DT_SINGLELINE | DT_NOPREFIX);
	SelectObject(dc, prima);
}

int pnt_larghezza_testo(HDC dc, const char* testo, HFONT f)
{
	HGDIOBJ prima = SelectObject(dc, f);
	SIZE dim = {};
	GetTextExtentPoint32A(dc, testo, static_cast<int>(strlen(testo)), &dim);
	SelectObject(dc, prima);
	return dim.cx;
}

void pnt_disegna_icona(HDC dc, int x, int y, int lato, const PntIcona* icona)
{
	if (icona == nullptr || icona->w <= 0) { // icona che non c'e' nemmeno nei GRF: riquadro vuoto
		int m = lato / 5;
		RECT r = { x + m, y + m, x + lato - m, y + lato - m };
		pnt_tondo(dc, r, RGB(40, 46, 62), RGB(80, 90, 118), pnt_s(6));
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
	int w = icona->w * lato / 24, h = icona->h * lato / 24; // le icone sono 24x24: si scalano come il resto
	AlphaBlend(dc, x + (lato - w) / 2, y + (lato - h) / 2, w, h, g_dc_icone, 0, 0, icona->w, icona->h, bf);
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

// --- Ogni fotogramma -----------------------------------------------------------------------------------------------

void interfaccia_disegna(HDC dc, int larghezza, int altezza)
{
	g_larghezza = larghezza;
	g_altezza = altezza;
	aggancia_finestra();
	aggiorna_scala();
	// Connessione caduta o fuori dalla partita (login, scelta del personaggio): le nostre finestre si chiudono
	// (prima il catalogo restava aperto sopra il login e la conferma bloccava il clic su "disconnected").
	static bool in_gioco_prima = false;
	bool in_gioco = *reinterpret_cast<int*>(0xe8e300 + 0x58) == 1; // gestore delle modalita': 1 = in gioco
	bool persa = pnt_connessione_persa();
	if (persa || (in_gioco_prima && !in_gioco)) {
		if (catalogo_aperto() || conferma_aperta())
			pnt_log("interfaccia: %s, chiudo catalogo e conferma", persa ? "connessione persa" : "uscita dalla partita");
		catalogo_chiudi();
		conferma_chiudi();
	}
	in_gioco_prima = in_gioco;
	bool sopra = false;
	__try {
		catalogo_disegna(dc);
		conferma_disegna(dc);
		sopra = conferma_aperta() || catalogo_sopra(g_mx, g_my);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		static int errori = 0;
		if (errori++ < 5)
			pnt_log("interfaccia: errore nel disegno (0x%08lX)", GetExceptionCode());
	}
	// Il cursore del gioco e' sotto le nostre finestre: sopra di loro si disegna la freccia di Windows.
	if (sopra && g_mx >= 0 && g_my >= 0) {
		int lato = pnt_s(32.0f);
		DrawIconEx(dc, g_mx, g_my, LoadCursor(nullptr, IDC_ARROW), lato, lato, 0, nullptr, DI_NORMAL);
	}
}
