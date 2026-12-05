// Project NT: tema delle finestre nostre (catalogo, conferma, e quelle che verranno).
//
// Le finestre non scelgono colori e forme da sole: chiamano le funzioni tema_* (pannello, barra del titolo,
// pulsanti, campi, righe, ...). Cosi' la grafica definitiva si fa alla fine cambiando solo questo file.
// Decisione di Simone (05/12/2026): stile "Ragnarok", simile alle finestre di Gravity, e i colori dovranno seguire
// la personalizzazione dell'interfaccia (come le finestre originali). Per questo i colori sono "ruoli" (PntColore)
// letti da projectnt.ini, sezione [tema] (RRGGBB, riletti a gioco aperto):
//   tinta = colore base delle cornici: se c'e', titolo, bordi, accento e selezione si calcolano da lei
//   sfondo, pannello, titolo, riga_alt, sopra, bordo, testo, debole, accento, verde, arancio, rosso, campo = un ruolo
// Piu' avanti la tinta la dara' il pannello delle impostazioni (o il colore scelto per le finestre di Gravity).
#include "projectnt.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

const char* NOMI[] = { "sfondo", "pannello", "titolo", "riga_alt", "sopra", "bordo", "testo", "debole", "accento",
                       "verde", "arancio", "rosso", "campo", "testo_acceso", "ombra" };
const int N_COLORI = static_cast<int>(sizeof(NOMI) / sizeof(NOMI[0]));
static_assert(N_COLORI == static_cast<int>(PntColore::Quanti), "un nome per ogni colore");

// Colori predefiniti (quelli provati con il catalogo, 04/12/2026)
const COLORREF PREDEFINITI[] = {
	RGB(28, 32, 44),    // sfondo
	RGB(36, 41, 56),    // pannello
	RGB(44, 51, 72),    // titolo
	RGB(40, 46, 64),    // riga_alt (una riga si' e una no: ben visibile, deciso il 05/12/2026)
	RGB(48, 57, 82),    // sopra
	RGB(70, 80, 108),   // bordo
	RGB(232, 235, 242), // testo
	RGB(150, 160, 180), // debole
	RGB(79, 163, 255),  // accento
	RGB(76, 195, 138),  // verde
	RGB(255, 184, 77),  // arancio
	RGB(255, 107, 107), // rosso
	RGB(20, 23, 32),    // campo
	RGB(255, 255, 255), // testo_acceso (sui pulsanti accesi)
	RGB(8, 9, 14),      // ombra
};

COLORREF g_colori[N_COLORI];
bool g_pronti = false;
DWORD g_letto = 0;
FILETIME g_data_ini = {};

COLORREF mescola(COLORREF a, COLORREF b, int per_cento_b)
{
	auto m = [&](int x, int y) { return (x * (100 - per_cento_b) + y * per_cento_b) / 100; };
	return RGB(m(GetRValue(a), GetRValue(b)), m(GetGValue(a), GetGValue(b)), m(GetBValue(a), GetBValue(b)));
}

bool leggi_colore(const char* percorso, const char* chiave, COLORREF& out)
{
	char v[16] = {};
	GetPrivateProfileStringA("tema", chiave, "", v, sizeof(v), percorso);
	if (strlen(v) != 6)
		return false;
	char* fine = nullptr;
	unsigned long x = strtoul(v, &fine, 16);
	if (fine == nullptr || *fine != '\0')
		return false;
	out = RGB((x >> 16) & 0xff, (x >> 8) & 0xff, x & 0xff);
	return true;
}

void carica()
{
	DWORD ora = GetTickCount();
	if (g_pronti && ora - g_letto < 1000)
		return;
	g_letto = ora;
	char percorso[MAX_PATH];
	DWORD n = GetModuleFileNameA(nullptr, percorso, MAX_PATH);
	while (n > 0 && percorso[n - 1] != '\\' && percorso[n - 1] != '/')
		--n;
	percorso[n] = '\0';
	strcat_s(percorso, "projectnt.ini");
	WIN32_FILE_ATTRIBUTE_DATA att = {};
	bool c_e = GetFileAttributesExA(percorso, GetFileExInfoStandard, &att) != 0;
	if (g_pronti && c_e && CompareFileTime(&att.ftLastWriteTime, &g_data_ini) == 0)
		return;
	g_data_ini = att.ftLastWriteTime;
	memcpy(g_colori, PREDEFINITI, sizeof(g_colori));
	g_pronti = true;
	if (!c_e)
		return;
	COLORREF tinta;
	if (leggi_colore(percorso, "tinta", tinta)) {
		// Cornici dalla tinta, come il colore delle finestre di Gravity: il resto resta leggibile.
		COLORREF fondo = g_colori[static_cast<int>(PntColore::Sfondo)];
		g_colori[static_cast<int>(PntColore::Titolo)] = mescola(fondo, tinta, 35);
		g_colori[static_cast<int>(PntColore::Bordo)] = mescola(fondo, tinta, 55);
		g_colori[static_cast<int>(PntColore::Sopra)] = mescola(fondo, tinta, 25);
		g_colori[static_cast<int>(PntColore::Accento)] = tinta;
	}
	for (int k = 0; k < N_COLORI; ++k)
		leggi_colore(percorso, NOMI[k], g_colori[k]);
}

} // namespace

COLORREF tema_colore(PntColore c)
{
	carica();
	int k = static_cast<int>(c);
	return (k >= 0 && k < N_COLORI) ? g_colori[k] : RGB(255, 0, 255);
}

// --- Pezzi delle finestre ------------------------------------------------------------------------------------------

void tema_finestra(HDC dc, const RECT& f)
{
	pnt_riempi(dc, f, tema_colore(PntColore::Sfondo));
	pnt_bordo(dc, f, tema_colore(PntColore::Bordo));
}

void tema_ombra(HDC dc, const RECT& f)
{
	RECT o = { f.left + pnt_s(4), f.top + pnt_s(4), f.right + pnt_s(4), f.bottom + pnt_s(4) };
	pnt_riempi(dc, o, tema_colore(PntColore::Ombra));
}

void tema_barra_titolo(HDC dc, const RECT& r, const char* titolo, const PntIcona* icona)
{
	pnt_riempi(dc, r, tema_colore(PntColore::Titolo));
	pnt_bordo(dc, r, tema_colore(PntColore::Bordo));
	RECT t = { r.left + pnt_s(12), r.top, r.right, r.bottom };
	if (icona != nullptr) {
		int lato = r.bottom - r.top - pnt_s(4);
		pnt_disegna_icona(dc, r.left + pnt_s(6), r.top + pnt_s(2), lato, icona);
		t.left = r.left + pnt_s(10) + lato;
	}
	pnt_scrivi(dc, t, titolo, tema_colore(PntColore::Testo), pnt_font(14, true), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
}

void tema_pulsante_titolo(HDC dc, const RECT& r, const char* simbolo, bool sopra, bool chiudi)
{
	COLORREF c = !sopra ? tema_colore(PntColore::Testo) : chiudi ? tema_colore(PntColore::Rosso) : tema_colore(PntColore::Accento);
	pnt_scrivi(dc, r, simbolo, c, pnt_font(16, true), DT_CENTER | DT_VCENTER);
}

void tema_bottone(HDC dc, const RECT& r, const char* testo, PntStato stato, bool grassetto)
{
	COLORREF pieno, bordo, scritta;
	switch (stato) {
		case PntStato::Acceso:
			pieno = tema_colore(PntColore::Accento);
			bordo = pieno;
			scritta = tema_colore(PntColore::TestoAcceso);
			grassetto = true;
			break;
		case PntStato::AccesoSopra:
			pieno = mescola(tema_colore(PntColore::Accento), RGB(255, 255, 255), 20);
			bordo = tema_colore(PntColore::Accento);
			scritta = tema_colore(PntColore::TestoAcceso);
			grassetto = true;
			break;
		case PntStato::Sopra:
			pieno = tema_colore(PntColore::Sopra);
			bordo = tema_colore(PntColore::Bordo);
			scritta = tema_colore(PntColore::Testo);
			break;
		case PntStato::Spento:
			pieno = tema_colore(PntColore::Pannello);
			bordo = tema_colore(PntColore::Bordo);
			scritta = tema_colore(PntColore::Debole);
			break;
		default:
			pieno = tema_colore(PntColore::Titolo);
			bordo = tema_colore(PntColore::Bordo);
			scritta = tema_colore(PntColore::Testo);
			break;
	}
	pnt_tondo(dc, r, pieno, bordo, pnt_s(8));
	pnt_scrivi(dc, r, testo, scritta, pnt_font(13, grassetto), DT_CENTER | DT_VCENTER);
}

void tema_campo(HDC dc, const RECT& r, bool fuoco)
{
	pnt_tondo(dc, r, tema_colore(PntColore::Campo), fuoco ? tema_colore(PntColore::Accento) : tema_colore(PntColore::Bordo), pnt_s(8));
}

void tema_cursore_testo(HDC dc, int x, const RECT& campo)
{
	RECT c = { x, campo.top + pnt_s(7), x + (pnt_s(1.5f) > 1 ? pnt_s(1.5f) : 1), campo.bottom - pnt_s(7) };
	pnt_riempi(dc, c, tema_colore(PntColore::Testo));
}

void tema_tendina(HDC dc, const RECT& r)
{
	pnt_riempi(dc, r, tema_colore(PntColore::Pannello));
	pnt_bordo(dc, r, tema_colore(PntColore::Accento));
}

void tema_intestazione(HDC dc, const RECT& r)
{
	pnt_riempi(dc, r, tema_colore(PntColore::Titolo));
}

void tema_riga(HDC dc, const RECT& r, int indice, bool sopra)
{
	if (sopra)
		pnt_riempi(dc, r, tema_colore(PntColore::Sopra));
	else if (indice % 2 == 1)
		pnt_riempi(dc, r, tema_colore(PntColore::RigaAlt));
}

void tema_bollino(HDC dc, const RECT& r, const char* testo, PntColore colore)
{
	COLORREF c = tema_colore(colore);
	pnt_tondo(dc, r, mescola(tema_colore(PntColore::Sfondo), c, 25), c, pnt_s(20));
	pnt_scrivi(dc, r, testo, c, pnt_font(11, true), DT_CENTER | DT_VCENTER);
}

int tema_larghezza_bollino(HDC dc, const char* testo)
{
	return pnt_larghezza_testo(dc, testo, pnt_font(11, true)) + pnt_s(12);
}

void tema_separatore(HDC dc, int x0, int x1, int y)
{
	RECT l = { x0, y, x1, y + 1 };
	pnt_riempi(dc, l, tema_colore(PntColore::Bordo));
}

void tema_angolo(HDC dc, const RECT& f)
{
	for (int k = 1; k <= 3; ++k) {
		RECT l = { f.right - pnt_s(4.0f * k) - 2, f.bottom - pnt_s(4), f.right - pnt_s(4.0f * k), f.bottom - 2 };
		pnt_riempi(dc, l, tema_colore(PntColore::Debole));
	}
}

void tema_spunta(HDC dc, const RECT& r, const char* testo, bool acceso, bool sopra)
{
	int lato = pnt_s(16);
	RECT q = { r.left, r.top + (r.bottom - r.top - lato) / 2, r.left + lato, r.top + (r.bottom - r.top - lato) / 2 + lato };
	COLORREF bordo = sopra || acceso ? tema_colore(PntColore::Accento) : tema_colore(PntColore::Bordo);
	pnt_tondo(dc, q, acceso ? tema_colore(PntColore::Accento) : tema_colore(PntColore::Campo), bordo, pnt_s(4));
	if (acceso) {
		COLORREF c = tema_colore(PntColore::TestoAcceso);
		int sp = pnt_s(2);
		pnt_linea(dc, q.left + lato * 22 / 100, q.top + lato / 2, q.left + lato * 42 / 100, q.top + lato * 72 / 100, c, sp);
		pnt_linea(dc, q.left + lato * 42 / 100, q.top + lato * 72 / 100, q.left + lato * 78 / 100, q.top + lato * 28 / 100, c, sp);
	}
	RECT t = { q.right + pnt_s(6), r.top, r.right, r.bottom };
	pnt_scrivi(dc, t, testo, sopra ? tema_colore(PntColore::Testo) : tema_colore(PntColore::Debole), pnt_font(13, false),
	           DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
}

void tema_casella(HDC dc, const RECT& r, const char* titolo, const char* valore, PntColore colore)
{
	pnt_tondo(dc, r, tema_colore(PntColore::Pannello), tema_colore(PntColore::Bordo), pnt_s(8));
	int h = r.bottom - r.top;
	RECT a = { r.left + pnt_s(10), r.top + pnt_s(4), r.right - pnt_s(10), r.top + h * 45 / 100 };
	RECT b = { r.left + pnt_s(10), r.top + h * 40 / 100, r.right - pnt_s(10), r.bottom - pnt_s(4) };
	pnt_scrivi(dc, a, titolo, tema_colore(PntColore::Debole), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
	pnt_scrivi(dc, b, valore, tema_colore(colore), pnt_font(17, true), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
}

void tema_grafico_fondo(HDC dc, const RECT& r)
{
	pnt_riempi(dc, r, tema_colore(PntColore::Campo));
	pnt_bordo(dc, r, tema_colore(PntColore::Bordo));
}

void tema_grafico_guida(HDC dc, int x0, int x1, int y)
{
	RECT l = { x0, y, x1, y + 1 };
	pnt_riempi(dc, l, mescola(tema_colore(PntColore::Campo), tema_colore(PntColore::Bordo), 60));
}

// Barre dei pezzi venduti: accento attenuato (la linea del prezzo resta in primo piano)
void tema_grafico_barra(HDC dc, const RECT& r, bool sopra)
{
	COLORREF c = mescola(tema_colore(PntColore::Campo), tema_colore(PntColore::Accento), sopra ? 75 : 45);
	pnt_riempi(dc, r, c);
}

// Linea del prezzo medio
void tema_grafico_linea(HDC dc, int x0, int y0, int x1, int y1)
{
	pnt_linea(dc, x0, y0, x1, y1, tema_colore(PntColore::Verde), pnt_s(2));
}

void tema_grafico_punto(HDC dc, int x, int y, bool sopra)
{
	int r = pnt_s(sopra ? 5.0f : 3.5f);
	RECT q = { x - r, y - r, x + r + 1, y + r + 1 };
	pnt_tondo(dc, q, sopra ? tema_colore(PntColore::Testo) : tema_colore(PntColore::Verde), tema_colore(PntColore::Verde), r * 2);
}

// Stellina dei preferiti (catalogo): piena e arancio se l'oggetto e' un preferito, altrimenti solo il contorno
void tema_stella(HDC dc, const RECT& r, bool piena, bool sopra)
{
	int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2 + 1;
	double R = std::min(r.right - r.left, r.bottom - r.top) / 2.0 - 1, rr = R * 0.45;
	POINT p[10];
	for (int k = 0; k < 10; ++k) {
		double a = -3.14159265358979 / 2 + k * 3.14159265358979 / 5, l = k % 2 == 0 ? R : rr;
		p[k] = { cx + static_cast<LONG>(lround(l * cos(a))), cy + static_cast<LONG>(lround(l * sin(a))) };
	}
	COLORREF bordo = piena ? tema_colore(PntColore::Arancio) : sopra ? tema_colore(PntColore::Testo) : tema_colore(PntColore::Debole);
	if (piena && sopra)
		bordo = mescola(bordo, RGB(255, 255, 255), 30);
	HPEN pn = CreatePen(PS_SOLID, std::max(1, pnt_s(1.5f)), bordo);
	HBRUSH b = piena ? CreateSolidBrush(bordo) : static_cast<HBRUSH>(GetStockObject(NULL_BRUSH));
	HGDIOBJ vp = SelectObject(dc, pn), vb = SelectObject(dc, b);
	Polygon(dc, p, 10);
	SelectObject(dc, vp);
	SelectObject(dc, vb);
	DeleteObject(pn);
	if (piena)
		DeleteObject(b);
}

// --- Filtri a pillola, schede, etichette (catalogo, seconda bozza approvata da Simone) -----------------------------

void tema_chip(HDC dc, const RECT& r, const char* testo, bool acceso, bool sopra, bool attivo)
{
	COLORREF pieno, scritta;
	if (!attivo) {
		pieno = tema_colore(PntColore::Pannello);
		scritta = mescola(tema_colore(PntColore::Debole), tema_colore(PntColore::Pannello), 50);
	} else if (acceso) {
		pieno = sopra ? mescola(tema_colore(PntColore::Accento), RGB(255, 255, 255), 20) : tema_colore(PntColore::Accento);
		scritta = tema_colore(PntColore::TestoAcceso);
	} else {
		pieno = sopra ? tema_colore(PntColore::Sopra) : tema_colore(PntColore::Titolo);
		scritta = sopra ? tema_colore(PntColore::Testo) : tema_colore(PntColore::Debole);
	}
	pnt_tondo(dc, r, pieno, pieno, pnt_s(6));
	pnt_scrivi(dc, r, testo, scritta, pnt_font(13, acceso), DT_CENTER | DT_VCENTER);
}

int tema_larghezza_chip(HDC dc, const char* testo)
{
	return pnt_larghezza_testo(dc, testo, pnt_font(13, true)) + pnt_s(16);
}

void tema_scheda(HDC dc, const RECT& r, const char* testo, bool acceso, bool sopra, bool attivo)
{
	COLORREF scritta = !attivo ? mescola(tema_colore(PntColore::Debole), tema_colore(PntColore::Sfondo), 50)
	                 : acceso ? tema_colore(PntColore::Accento) : sopra ? tema_colore(PntColore::Testo) : tema_colore(PntColore::Debole);
	if (acceso)
		pnt_tondo(dc, r, mescola(tema_colore(PntColore::Sfondo), tema_colore(PntColore::Accento), 22), tema_colore(PntColore::Accento), pnt_s(6));
	else if (sopra && attivo)
		pnt_tondo(dc, r, tema_colore(PntColore::Sopra), tema_colore(PntColore::Sopra), pnt_s(6));
	pnt_scrivi(dc, r, testo, scritta, pnt_font(14, acceso), DT_CENTER | DT_VCENTER);
}

int tema_larghezza_scheda(HDC dc, const char* testo)
{
	return pnt_larghezza_testo(dc, testo, pnt_font(14, true)) + pnt_s(24);
}

void tema_etichetta(HDC dc, const RECT& r, const char* testo)
{
	pnt_scrivi(dc, r, testo, tema_colore(PntColore::Debole), pnt_font(13, true), DT_LEFT | DT_BOTTOM | DT_END_ELLIPSIS);
}

void tema_campo_spento(HDC dc, const RECT& r)
{
	pnt_tondo(dc, r, tema_colore(PntColore::Pannello), tema_colore(PntColore::Bordo), pnt_s(8));
}

COLORREF tema_spento()
{
	return mescola(tema_colore(PntColore::Debole), tema_colore(PntColore::Pannello), 50);
}
