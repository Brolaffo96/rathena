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
//
// Stile Ragnarok (05/12/2026, bozza approvata da Simone): barra del titolo, pulsanti, campi, schede, caselle e
// pulsanti della barra del titolo sono i pezzi veri di Gravity (data\texture\<interfaccia utente, in coreano>\basic_interface, letti
// dai GRF con pnt_pezzo_ui), disegnati in tre parti (bordi in proporzione all'altezza, centro stirato). Il resto
// (fondo, righe, grafico, stella) usa colori chiari come le finestre del gioco. Se un pezzo manca si torna al disegno
// semplice con i colori.
#include "projectnt.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <unordered_map>

namespace {

const char* NOMI[] = { "sfondo", "pannello", "titolo", "riga_alt", "sopra", "bordo", "testo", "debole", "accento",
                       "verde", "arancio", "rosso", "campo", "testo_acceso", "ombra",
                       "filtro_bordo", "filtro_fondo", "garantito", "separatore", "titolo_fornace", "ombra_etichetta",
                       "testo_chiaro", "nome_fornace", "refine_spento", "refine", "aiuto", "aiuto_riga", "avviso", "esito_spento" };
const int N_COLORI = static_cast<int>(sizeof(NOMI) / sizeof(NOMI[0]));
static_assert(N_COLORI == static_cast<int>(PntColore::Quanti), "un nome per ogni colore");

// Colori predefiniti: chiari, come le finestre di Gravity (stile Ragnarok, 05/12/2026)
const COLORREF PREDEFINITI[] = {
	RGB(255, 255, 255), // sfondo
	RGB(246, 248, 252), // pannello
	RGB(228, 234, 246), // titolo (intestazioni delle liste)
	RGB(241, 245, 252), // riga_alt (una riga si' e una no: ben visibile, deciso il 05/12/2026)
	RGB(214, 226, 248), // sopra
	RGB(176, 186, 206), // bordo
	RGB(0, 0, 0),       // testo
	RGB(112, 116, 128), // debole
	RGB(40, 92, 190),   // accento
	RGB(22, 128, 52),   // verde
	RGB(204, 106, 0),   // arancio
	RGB(196, 36, 36),   // rosso
	RGB(255, 255, 255), // campo
	RGB(0, 0, 0),       // testo_acceso (sui pulsanti accesi: i pezzi di Gravity sono chiari)
	RGB(150, 158, 176), // ombra
	RGB(69, 105, 185), // FiltroBordo
	RGB(175, 196, 240), // FiltroFondo
	RGB(41, 99, 222), // Garantito
	RGB(198, 198, 198), // Separatore
	RGB(24, 41, 66), // TitoloFornace
	RGB(27, 42, 80), // OmbraEtichetta
	RGB(255, 255, 255), // TestoChiaro
	RGB(16, 33, 66), // NomeFornace
	RGB(74, 99, 148), // RefineSpento
	RGB(16, 24, 57), // Refine
	RGB(255, 255, 238), // Aiuto
	RGB(221, 233, 255), // AiutoRiga
	RGB(24, 41, 198), // Avviso
	RGB(42, 56, 87), // EsitoSpento
};
static_assert(sizeof(PREDEFINITI) / sizeof(PREDEFINITI[0]) == N_COLORI);

COLORREF g_colori[N_COLORI];
bool g_personale[N_COLORI];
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
	std::fill_n(g_personale, N_COLORI, false);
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
		for (auto c : { PntColore::Titolo, PntColore::Bordo, PntColore::Sopra, PntColore::Accento })
			g_personale[static_cast<int>(c)] = true;
	}
	for (int k = 0; k < N_COLORI; ++k)
		if (leggi_colore(percorso, NOMI[k], g_colori[k]))
			g_personale[k] = true;
}

// Solo durante il disegno delle finestre che seguono la skin. Mai eseguire il Lua del client.
bool g_usa_skin = false;
std::string g_cartella_skin;
std::unordered_map<std::string, PntIcona> g_pezzi_skin;

const PntIcona* pezzo_skin(const char* nome)
{
	if (g_cartella_skin.empty())
		return nullptr;
	auto [i, nuovo] = g_pezzi_skin.try_emplace(nome);
	if (nuovo)
		pnt_bmp_locale(g_cartella_skin + (nome[0] == '^' ? std::string(nome + 1) : std::string("basic_interface\\") + nome) + ".bmp", i->second);
	return i->second.w ? &i->second : nullptr;
}

const PntIcona* pezzo(const char* nome)
{
	if (g_usa_skin) {
		if (const auto* t = pezzo_skin(nome))
			return t;
	}
	return pnt_pezzo_ui(nome);
}

std::string cartella_client()
{
	char exe[MAX_PATH];
	DWORD n = GetModuleFileNameA(nullptr, exe, MAX_PATH);
	if (!n || n >= MAX_PATH)
		return {};
	std::string base(exe, n);
	return base.substr(0, base.find_last_of("\\/") + 1);
}

const std::string& skin_salvata(const std::string& base)
{
	static DWORD ultimo = 0;
	static FILETIME data = {};
	static std::string salvata;
	DWORD ora = GetTickCount();
	if (ultimo && ora - ultimo < 1000)
		return salvata;
	ultimo = ora;
	std::string opzioni = base + "savedata\\OptionInfo.lua";
	WIN32_FILE_ATTRIBUTE_DATA info = {};
	bool esiste = GetFileAttributesExA(opzioni.c_str(), GetFileExInfoStandard, &info) != 0;
	if (CompareFileTime(&info.ftLastWriteTime, &data) == 0)
		return salvata;
	std::string scelta;
	if (esiste && !info.nFileSizeHigh && info.nFileSizeLow <= 256 * 1024) {
		std::ifstream file(opzioni);
		if (!file)
			return salvata; // il client lo sta salvando, riprova al prossimo controllo
		std::string riga;
		while (std::getline(file, riga)) {
			char nome[MAX_PATH] = {};
			char fine = 0;
			if (sscanf_s(riga.c_str(), " OptionInfoList [ \"SkinName\" ] = \"%259[^\"]%c",
			             nome, static_cast<unsigned>(sizeof(nome)), &fine, 1u) != 2 || fine != '"')
				continue;
			scelta = nome;
			break;
		}
	}
	data = info.ftLastWriteTime;
	salvata = scelta;
	return salvata;
}

void aggiorna_skin()
{
	static const std::string base = cartella_client();
	static std::string attiva;
	if (base.empty())
		return;
	std::string nome;
	if (!pnt_skin_client(nome))
		nome = skin_salvata(base);
	if (!nome.empty() && (nome.find_first_of("\\/:*?\"<>|") != std::string::npos || nome.back() == '.' || nome.back() == ' '))
		nome.clear();
	if (nome == attiva)
		return;
	attiva = nome;
	for (const auto& p : g_pezzi_skin)
		pnt_libera_bitmap(&p.second);
	g_pezzi_skin.clear();
	g_cartella_skin = nome.empty() ? std::string() : base + "skin\\" + nome + "\\";
}

// Riprende la tinta della barra per intestazioni e selezione. [tema] ha sempre la precedenza.
COLORREF colore_skin(PntColore c, COLORREF normale)
{
	if (c != PntColore::Titolo && c != PntColore::Sopra && c != PntColore::Bordo && c != PntColore::RigaAlt)
		return normale;
	const auto* t = pezzo_skin("titlebar_mid");
	if (!t)
		return normale;
	uint32_t p = t->pixel[(t->h / 2) * t->w + t->w / 2];
	if (!(p >> 24))
		return normale;
	int peso = c == PntColore::Bordo ? 85 : c == PntColore::Sopra ? 55 : c == PntColore::Titolo ? 36 : 12;
	return mescola(g_colori[static_cast<int>(PntColore::Sfondo)], RGB(p >> 16, p >> 8, p), peso);
}

// Tre pezzi di Gravity in orizzontale (sinistra, centro, destra): bordi larghi in proporzione all'altezza del
// rettangolo, centro stirato. false se un pezzo non c'e' (si disegna allora con i colori).
// Un pezzo alto quanto si vuole senza sfocare: le righe in alto e in basso (un terzo ciascuna) a scala intera,
// solo quelle in mezzo stirate. (05/12/2026: stirare tutto il pezzo di 1,8 volte faceva i bordi "sfocati".)
void pezzo_alto(HDC dc, int x, int y, int w, int h, const PntIcona* t, int k)
{
	int ts = t->h / 3, bs = t->h / 3, ms = t->h - ts - bs;
	int th = ts * k, bh = bs * k;
	if (ms <= 0 || h < th + bh + 1) {
		pnt_disegna_pezzo(dc, x, y, w, h, t);
		return;
	}
	pnt_disegna_pezzo(dc, x, y, w, th, t, 0, 0, t->w, ts);
	pnt_disegna_pezzo(dc, x, y + th, w, h - th - bh, t, 0, ts, t->w, ms);
	pnt_disegna_pezzo(dc, x, y + h - bh, w, bh, t, 0, t->h - bs, t->w, bs);
}

// Tre pezzi di Gravity in orizzontale (sinistra, centro, destra): bordi a scala intera (pnt_k), centro stirato.
// false se un pezzo non c'e' (si disegna allora con i colori).
bool tre_pezzi(HDC dc, const RECT& r, const char* sx, const char* mx, const char* dx, bool ripeti = false, int k = pnt_k())
{
	const PntIcona* a = pezzo(sx);
	const PntIcona* m = pezzo(mx);
	const PntIcona* b = pezzo(dx);
	if (a == nullptr || m == nullptr || b == nullptr)
		return false;
	int w = r.right - r.left, h = r.bottom - r.top;
	if (w <= 0 || h <= 0)
		return true;
	int wa = std::min(a->w * k, w / 2);
	int wb = std::min(b->w * k, w - wa);
	pezzo_alto(dc, r.left, r.top, wa, h, a, k);
	pezzo_alto(dc, r.right - wb, r.top, wb, h, b, k);
	// Nelle skin il centro delle barre puo' avere un tratteggio. Ripetilo a scala intera.
	int centro = w - wa - wb;
	if (centro > 0) {
		int passo = centro;
		if (ripeti && g_usa_skin && m->w > 1)
			passo = m->w * k;
		for (int x = 0; x < centro; x += passo)
			pezzo_alto(dc, r.left + wa + x, r.top, std::min(passo, centro - x), h, m, k);
	}
	return true;
}

// Pulsante di Gravity (btn_out / btn_over / btn_press / btn_disable) per lo stato
bool pulsante_gravity(HDC dc, const RECT& r, PntStato stato)
{
	const char* n = stato == PntStato::Spento ? "disable" : stato == PntStato::Acceso ? "press" : (stato == PntStato::Sopra || stato == PntStato::AccesoSopra) ? "over" : "out";
	char sx[32], mx[32], dx[32];
	sprintf_s(sx, "btn_%s_left", n);
	sprintf_s(mx, "btn_%s_mid", n);
	sprintf_s(dx, "btn_%s_right", n);
	return tre_pezzi(dc, r, sx, mx, dx);
}

} // namespace

void tema_con_skin(HDC dc, void (*disegna)(HDC))
{
	aggiorna_skin();
	bool prima = g_usa_skin;
	__try {
		g_usa_skin = true;
		disegna(dc);
	} __finally {
		g_usa_skin = prima;
	}
}

COLORREF tema_colore(PntColore c)
{
	carica();
	int k = static_cast<int>(c);
	if (k < 0 || k >= N_COLORI)
		return RGB(255, 0, 255);
	return g_usa_skin && !g_personale[k] ? colore_skin(c, g_colori[k]) : g_colori[k];
}

// --- Pezzi delle finestre ------------------------------------------------------------------------------------------

void tema_testo_formattato(HDC dc, const RECT& r, const char* testo, PntColore colore, HFONT font, UINT formato)
{
	pnt_scrivi(dc, r, testo, tema_colore(colore), font, formato);
}

void tema_testo(HDC dc, const RECT& r, const char* testo, PntColore colore, int px, bool grassetto, UINT allinea)
{
	tema_testo_formattato(dc, r, testo, colore, pnt_font(px, grassetto),
	                      allinea | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

void tema_icona(HDC dc, const RECT& r, const PntIcona* icona)
{
	if (icona)
		pnt_disegna_icona(dc, r.left, r.top, r.right - r.left, icona);
	else
		tema_campo_spento(dc, r);
}

void tema_finestra(HDC dc, const RECT& f)
{
	pnt_riempi(dc, f, tema_colore(PntColore::Sfondo));
	pnt_bordo(dc, f, tema_colore(PntColore::Bordo));
}

void tema_ombra(HDC dc, const RECT& f)
{
	// ombra leggera di un pixel scalato (le finestre di Gravity non ne hanno: serve solo a staccare la conferma)
	RECT o = { f.left + pnt_s(2), f.bottom, f.right + pnt_s(2), f.bottom + pnt_s(2) };
	pnt_riempi(dc, o, tema_colore(PntColore::Ombra));
	RECT d = { f.right, f.top + pnt_s(2), f.right + pnt_s(2), f.bottom + pnt_s(2) };
	pnt_riempi(dc, d, tema_colore(PntColore::Ombra));
}

static void sfondo_titolo(HDC dc, const RECT& r, int k)
{
	if (!tre_pezzi(dc, r, "titlebar_left", "titlebar_mid", "titlebar_right", true, k)) {
		pnt_riempi(dc, r, tema_colore(PntColore::Titolo));
		pnt_bordo(dc, r, tema_colore(PntColore::Bordo));
	}
}

// Come Inventory: carattere fisso a 12 px e ombra spostata di un pixel.
// Nelle barre piu' alte si centra la stessa fascia di 17 px.
static void scrivi_titolo(HDC dc, RECT r, const char* titolo)
{
	HFONT font = pnt_font_pixel(12, false);
	r.top += (r.bottom - r.top - PNT_ALTEZZA_TITOLO) / 2 + 3;
	RECT ombra = { r.left + 1, r.top + 1, r.right + 1, r.bottom };
	pnt_scrivi(dc, ombra, titolo, tema_colore(PntColore::Sfondo), font, DT_LEFT | DT_END_ELLIPSIS);
	pnt_scrivi(dc, r, titolo, tema_colore(PntColore::Testo), font, DT_LEFT | DT_END_ELLIPSIS);
}

void tema_barra_titolo(HDC dc, const RECT& r, const char* titolo, const PntIcona* icona)
{
	sfondo_titolo(dc, r, pnt_k());
	RECT t = { r.left + pnt_s(12), r.top, r.right, r.bottom };
	if (icona != nullptr) {
		int lato = r.bottom - r.top - pnt_s(4);
		pnt_disegna_icona(dc, r.left + pnt_s(6), r.top + pnt_s(2), lato, icona);
		t.left = r.left + pnt_s(10) + lato;
	}
	scrivi_titolo(dc, t, titolo);
}

void tema_pulsante_titolo(HDC dc, const RECT& r, const char* simbolo, bool sopra, bool chiudi)
{
	// pulsanti tondi di Gravity: x = chiudi, - = riduci (anche per "+", la finestra ridotta)
	const PntIcona* t = pezzo(chiudi ? (sopra ? "sys_close_on" : "sys_close_off") : (sopra ? "sys_mini_on" : "sys_mini_off"));
	if (t != nullptr) {
		// lato a scala intera (11, 22, 33 pixel...): nitido
		int k = std::max<int>(1, std::min<int>(r.right - r.left, r.bottom - r.top) * 85 / 100 / t->w);
		int lato = std::min<int>(t->w * k, std::min(r.right - r.left, r.bottom - r.top));
		pnt_disegna_pezzo(dc, (r.left + r.right - lato) / 2, (r.top + r.bottom - lato) / 2, lato, lato, t);
		return;
	}
	COLORREF c = !sopra ? tema_colore(PntColore::Testo) : chiudi ? tema_colore(PntColore::Rosso) : tema_colore(PntColore::Accento);
	HFONT font = r.bottom - r.top <= 11 ? pnt_font_pixel(11, true) : pnt_font(16, true);
	pnt_scrivi(dc, r, simbolo, c, font, DT_CENTER | DT_VCENTER);
}

// Misure in pixel del client, indipendenti dalla scala del contenuto di Project NT.
// Le stesse aree servono per disegnare i pulsanti e per ricevere i clic.
PntTitolo tema_titolo_classico(HDC dc, const RECT& f, const char* titolo, int mx, int my, bool ridotta)
{
	PntTitolo t = {
		{ f.left, f.top, f.right, f.top + PNT_ALTEZZA_TITOLO },
		{ f.right - 28, f.top + 3, f.right - 17, f.top + 14 },
		{ f.right - 14, f.top + 3, f.right - 3, f.top + 14 }
	};
	sfondo_titolo(dc, t.barra, 1);
	if (const auto* base = pezzo("sys_base_off"))
		pnt_disegna_pezzo(dc, f.left + 3, f.top + 3, 11, 11, base);
	else
		pnt_tondo(dc, { f.left + 4, f.top + 4, f.left + 13, f.top + 13 }, tema_colore(PntColore::Titolo), tema_colore(PntColore::Accento), 9);
	scrivi_titolo(dc, { f.left + 18, f.top, t.riduci.left - 3, t.barra.bottom }, titolo);
	tema_pulsante_titolo(dc, t.riduci, ridotta ? "+" : "-", pnt_dentro(t.riduci, mx, my), false);
	tema_pulsante_titolo(dc, t.chiudi, "x", pnt_dentro(t.chiudi, mx, my), true);
	return t;
}

void tema_barra_azioni(HDC dc, const RECT& r)
{
	if (tre_pezzi(dc, r, "btnbar_left2", "btnbar_mid2", "btnbar_right2", true))
		return;
	if (!tre_pezzi(dc, r, "btnbar_left3", "btnbar_mid3", "btnbar_right3", true))
		tema_separatore(dc, r.left, r.right, r.top);
}

void tema_bottone(HDC dc, const RECT& r, const char* testo, PntStato stato, bool grassetto, bool ombra)
{
	auto etichetta = [&](RECT area, COLORREF colore, bool forte, COLORREF fondo, UINT formato) {
		const auto font = pnt_font(13, forte);
		if (ombra && stato != PntStato::Spento) {
			RECT sotto = area;
			OffsetRect(&sotto, 1, 1);
			pnt_scrivi(dc, sotto, testo, mescola(fondo, colore, 14), font, formato);
		}
		pnt_scrivi(dc, area, testo, colore, font, formato);
	};
	if (pulsante_gravity(dc, r, stato)) {
		COLORREF c = stato == PntStato::Spento ? tema_colore(PntColore::Debole) : tema_colore(PntColore::Testo);
		bool g = grassetto || stato == PntStato::Acceso || stato == PntStato::AccesoSopra;
		RECT t = r;
		t.bottom -= std::max<LONG>(1, (r.bottom - r.top) / 20); // i pezzi hanno l'ombra in basso: testo un filo piu' su
		etichetta(t, c, g, tema_colore(PntColore::Pannello), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		return;
	}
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
	etichetta(r, scritta, grassetto, pieno, DT_CENTER | DT_VCENTER);
}

void tema_campo(HDC dc, const RECT& r, bool fuoco)
{
	if (tre_pezzi(dc, r, "txtbox_l", "txtbox_m", "txtbox_r")) {
		if (fuoco) { // il campo dove si scrive: contorno dell'accento
			RECT b = { r.left + 1, r.top + 1, r.right - 1, r.bottom - 1 };
			pnt_bordo(dc, b, tema_colore(PntColore::Accento));
		}
		return;
	}
	pnt_tondo(dc, r, tema_colore(PntColore::Campo), fuoco ? tema_colore(PntColore::Accento) : tema_colore(PntColore::Bordo), pnt_s(8));
}

void tema_cursore_testo(HDC dc, int x, const RECT& campo)
{
	RECT c = { x, campo.top + pnt_s(7), x + (pnt_s(1.5f) > 1 ? pnt_s(1.5f) : 1), campo.bottom - pnt_s(7) };
	pnt_riempi(dc, c, tema_colore(PntColore::Testo));
}

void tema_tendina(HDC dc, const RECT& r)
{
	pnt_riempi(dc, r, tema_colore(PntColore::Sfondo));
	pnt_bordo(dc, r, tema_colore(PntColore::Bordo));
}

void tema_intestazione(HDC dc, const RECT& r)
{
	pnt_riempi(dc, r, tema_colore(PntColore::Titolo));
}

static unsigned luminanza(uint32_t p)
{
	return (77 * GetBValue(p) + 150 * GetGValue(p) + 29 * GetRValue(p)) >> 8;
}

static void scheda_equip(HDC dc, const RECT& r, PntSchedaEquip tipo, bool attiva, uint32_t id, const char* sigla)
{
	if (tipo == PntSchedaEquip::Scudo) {
		const char* grafica = attiva ? "\xB9\xE6\xBE\xEE\xB1\xB8-1" : "\xB9\xE6\xBE\xEE\xB1\xB8-2";
		if (const auto* scheda = pezzo(grafica)) {
			pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, scheda);
			return;
		}
	}
	// Nomi CP949 di basic_interface: spada e corazza, a colori (-1) o grigie (-2).
	const char* nome = tipo == PntSchedaEquip::Arma || id ? (attiva ? "\xB9\xAB\xB1\xE2-1" : "\xB9\xAB\xB1\xE2-2")
	                        : (attiva ? "\xC0\xC7\xBB\xF3-1" : "\xC0\xC7\xBB\xF3-2");
	const auto* t = pezzo(nome);
	const auto* icona = id ? oggetto_icona(id) : nullptr;
	if (!t || (id && (!icona || t->w < 5))) {
		tema_bottone(dc, r, sigla, attiva ? PntStato::Acceso : PntStato::Normale, true);
		return;
	}
	const int w = r.right - r.left, h = r.bottom - r.top;
	if (!id) {
		pnt_disegna_pezzo(dc, r.left, r.top, w, h, t);
		return;
	}
	// Riusa la cornice della spada, estendendo una colonna libera dietro all'icona.
	const int bordo = std::max(1, w * 2 / 23);
	pnt_disegna_pezzo(dc, r.left, r.top, bordo, h, t, 0, 0, 2, t->h);
	pnt_disegna_pezzo(dc, r.left + bordo, r.top, w - 2 * bordo, h, t, 2, 0, 1, t->h);
	pnt_disegna_pezzo(dc, r.right - bordo, r.top, bordo, h, t, t->w - 2, 0, 2, t->h);
	// Centra i pixel visibili, senza ridurre anche i margini trasparenti dell'inventario.
	struct Filtro {
		PntIcona grigia;
		int x, y, w, h;
	};
	static std::unordered_map<uint32_t, Filtro> filtri;
	auto& f = filtri[id];
	if (!f.grigia.w) {
		f.grigia = *icona;
		f.x = icona->w;
		f.y = icona->h;
		int dx = 0, fondo = 0;
		for (int y = 0; y < icona->h; ++y) {
			for (int x = 0; x < icona->w; ++x) {
				auto& p = f.grigia.pixel[y * icona->w + x];
				if (!(p >> 24))
					continue;
				f.x = std::min(f.x, x);
				f.y = std::min(f.y, y);
				dx = std::max(dx, x + 1);
				fondo = std::max(fondo, y + 1);
				const auto grigio = luminanza(p);
				p = (p & 0xff000000) | grigio * 0x010101;
			}
		}
		f.w = dx - f.x;
		f.h = fondo - f.y;
	}
	if (f.w <= 0 || f.h <= 0)
		return;
	const int lato = std::max({ 19, f.w, f.h });
	const int iw = MulDiv(f.w, w - 2 * bordo, lato);
	const int ih = MulDiv(f.h, h - 2 * bordo, lato);
	pnt_disegna_pezzo(dc, r.left + (w - iw) / 2, r.top + (h - ih) / 2, iw, ih,
	                  attiva ? icona : &f.grigia, f.x, f.y, f.w, f.h);
}

void tema_scheda_equip(HDC dc, const RECT& r, PntSchedaEquip tipo, bool attiva, uint32_t id, const char* sigla, bool disponibile)
{
	scheda_equip(dc, r, tipo, attiva, id, sigla);
	if (!disponibile) {
		// Il grigio indica un filtro non selezionato. Attenua solo le categorie vuote.
		static const PntIcona velo = { 1, 1, { 0x99999999u } };
		pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, &velo);
	}
}

void tema_ombra_oggetto(HDC dc, const RECT& r)
{
	// itemwin_mid ha il fondo bianco. Qui l'ombra deve lasciare visibile il colore della riga.
	static const PntIcona ombra = [] {
		PntIcona t{ 28, 14, {} };
		for (int y = -13; y <= 13; y += 2) {
			for (int x = -27; x <= 27; x += 2) {
				const int a = std::clamp((784 - x * x - 4 * y * y) / 9, 0, 72);
				t.pixel.push_back((uint32_t(a) << 24) | ((a / 3) << 16) | ((a / 2) << 8) | (a * 3 / 4));
			}
		}
		return t;
	}();
	pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, &ombra);
}

void tema_moneta(HDC dc, const RECT& r)
{
	const auto* base = pnt_pezzo_ui("^refining_renewal\\bt_refining_normal");
	if (!base || base->w != 96 || base->h != 48) {
		tema_testo(dc, r, "Z", PntColore::Arancio, 12, true, DT_CENTER);
		return;
	}
	static PntIcona originale, moneta;
	if (originale.pixel != base->pixel) {
		pnt_libera_bitmap(&moneta);
		originale = *base;
		moneta = {16, 14, {}};
		// Isola la moneta dorata dallo sfondo blu del pulsante.
		for (int y = 26; y < 26 + moneta.h; ++y) {
			for (int x = 7; x < 7 + moneta.w; ++x) {
				const auto pixel = base->pixel[y * base->w + x];
				moneta.pixel.push_back(((pixel >> 16) & 255) > (pixel & 255) ? pixel : 0);
			}
		}
	}
	pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, &moneta);
}

static const PntIcona* esagono_materiale()
{
	static PntIcona slot;
	if (!slot.pixel.empty())
		return &slot;
	const auto* base = pnt_pezzo_ui("^refining_renewal\\bg_refiningA_ready_02");
	if (!base || base->w != 262 || base->h != 301)
		return nullptr;

	// Ritaglia la cornice vuota (40 x 46) senza lo sfondo del fotogramma.
	// L'ombra nera sfuma negli 8 pixel esterni, sopra la fiamma animata.
	slot.w = 56;
	slot.h = 62;
	slot.pixel.reserve(slot.w * slot.h);
	for (int y = -8; y < 54; ++y) {
		for (int x = -8; x < 48; ++x) {
			// Distanza firmata dal lato piu' vicino (diagonali a 30 gradi).
			const float dx = std::abs(x - 19.5f);
			const float dy = std::abs(y - 22.5f);
			const float distanza = std::max(dx - 20.f, (dx + 1.73205f * dy - 40.f) * .5f);
			if (distanza <= -1.f) {
				slot.pixel.push_back(base->pixel[(122 + y) * base->w + 72 + x]);
			} else {
				// Il contorno del fotogramma incorpora lo sfondo. Ricostruisci
				// la copertura del tratto blu scuro sopra l'ombra, in BGRA premoltiplicato.
				const float bordo = std::clamp(.5f - distanza, 0.f, 1.f);
				const float ombra = std::clamp(8.f - distanza, 0.f, 8.f);
				const auto alfa = uint32_t(255 * bordo + ombra * ombra * (1 - bordo) + .5f);
				slot.pixel.push_back((alfa << 24) | (uint32_t(52 * bordo) << 16) |
				                     (uint32_t(56 * bordo) << 8) | uint32_t(81 * bordo));
			}
		}
	}
	return &slot;
}

void tema_targhetta_fornace(HDC dc, const RECT& r, bool nome)
{
	// Targhette sfumate per la quantita' e il nome sui bordi scuri della fornace.
	auto crea_targhetta = [](int opacita) {
		PntIcona t{ 246, 1, {} };
		for (int i = 0; i < t.w; ++i)
			t.pixel.push_back(0x01010101u * std::min({ opacita, i * 4, (t.w - 1 - i) * 4 }));
		return t;
	};
	static const PntIcona targhetta = crea_targhetta(200);
	static const PntIcona targhetta_nome = crea_targhetta(235);
	pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, nome ? &targhetta_nome : &targhetta);
}

void tema_nome_inventario(HDC dc, const RECT& area, const std::string& nome, COLORREF fondo, int px)
{
	// Nero con opacita' 24/255 sul fondo della riga, anche durante la selezione.
	const COLORREF tinta = RGB(GetRValue(fondo) * 231 / 255, GetGValue(fondo) * 231 / 255, GetBValue(fondo) * 231 / 255);
	// Come nel deposito, ombra di un pixel in basso a destra.
	RECT ombra = area;
	OffsetRect(&ombra, 1, 1);
	pnt_scrivi(dc, ombra, nome.c_str(), tinta, pnt_font(px, false),
	           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
	tema_testo(dc, area, nome.c_str(), PntColore::Testo, px, false, DT_LEFT);
}

void tema_quantita_icona(HDC dc, const RECT& icona, const std::string& quantita)
{
	const RECT numero = { icona.left - pnt_s(4), icona.top + pnt_s(15),
	                      icona.left + pnt_s(20), icona.top + pnt_s(28) };
	const auto font = pnt_font(11, false);
	constexpr UINT stile = DT_RIGHT | DT_VCENTER | DT_SINGLELINE;
	for (POINT spostamento : { POINT{-1, 0}, POINT{1, 0}, POINT{0, -1}, POINT{0, 1} }) {
		RECT bordo = numero;
		OffsetRect(&bordo, spostamento.x, spostamento.y);
		pnt_scrivi(dc, bordo, quantita.c_str(), tema_colore(PntColore::TestoChiaro), font, stile);
	}
	pnt_scrivi(dc, numero, quantita.c_str(), tema_colore(PntColore::Testo), font, stile);
}

void tema_imbuto(HDC dc, PntRiquadro box, int y)
{
	// Etichetta senza cornice: solo le sei schede sono cliccabili.
	// Stessa tavolozza dell'icona di avviso della fornace.
	const COLORREF bordo = tema_colore(PntColore::FiltroBordo);
	const COLORREF fondo = tema_colore(PntColore::FiltroFondo);
	pnt_riempi(dc, box(7, y, 13, 1), bordo);
	pnt_riempi(dc, box(6, y + 1, 15, 2), bordo);
	pnt_riempi(dc, box(7, y + 1, 13, 2), fondo);
	for (int i = 1; i <= 5; ++i) {
		pnt_riempi(dc, box(6 + i, y + 2 + i, 15 - 2 * i, 1), bordo);
		pnt_riempi(dc, box(7 + i, y + 2 + i, 13 - 2 * i, 1), fondo);
	}
	pnt_riempi(dc, box(11, y + 8, 5, 4), bordo);
	pnt_riempi(dc, box(12, y + 8, 3, 3), fondo);
	pnt_riempi(dc, box(11, y + 12, 3, 1), bordo);
}

RECT tema_controllo_fornace(HDC dc, PntRiquadro pannello, int x, int centro_y, int larghezza, int altezza, int frame)
{
	const int y = centro_y - altezza / 2;
	const RECT area = pannello(x, y, larghezza, altezza);
	// Riusa la cornice della percentuale, mantenendo angoli e bordi a misura originale.
	const auto* base = frame >= 0 ? pnt_pezzo_ui("^refining_renewal\\bg_refining_wait_00") : nullptr;
	if (base) {
		// Il bordo sopra la percentuale oscilla di un pixel nei quattro fotogrammi di riposo.
		constexpr int spostamento[] = { 0, 1, 0, -1 };
		const int scarto = spostamento[frame];
		// Specchia le quattro righe della sfumatura sotto i comandi laterali.
		for (int i = 0; i < 4; ++i) {
			const int margine = i < 2 ? 3 : 1;
			const int ombra = larghezza - 1 - 2 * margine;
			const int riga = y + altezza + 3 - i;
			const RECT r = pannello(x + scarto + margine, riga, ombra, 1);
			pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, base,
			                  95, 4 + i, ombra, 1);
		}
		// I quattro punti restano negli angoli fissi da 10 x 9 pixel.
		constexpr int sx[] = { 60, 70, 192, 202 }, sy[] = { 8, 17, 22, 31 };
		const int dx[] = { 0, 10, larghezza - 10, larghezza };
		const int dy[] = { y, y + 9, y + altezza - 9, y + altezza };
		for (int j = 0; j < 3; ++j) {
			for (int i = 0; i < 3; ++i) {
				const RECT r = pannello(x + dx[i], dy[j], dx[i+1] - dx[i], dy[j+1] - dy[j]);
				pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, base,
				                  sx[i], sy[j], sx[i+1] - sx[i], sy[j+1] - sy[j]);
			}
		}
	} else {
		tema_intestazione(dc, area);
	}
	return area;
}

void tema_titolo_controllo_fornace(HDC dc, RECT r, const char* titolo)
{
	const auto font = pnt_font(11, true);
	constexpr UINT stile = DT_SINGLELINE | DT_CENTER | DT_VCENTER;
	OffsetRect(&r, 0, 1);
	pnt_scrivi(dc, r, titolo, tema_colore(PntColore::OmbraEtichetta), font, stile);
	OffsetRect(&r, 0, -1);
	pnt_scrivi(dc, r, titolo, tema_colore(PntColore::TestoChiaro), font, stile);
}

void tema_riga_aiuto_fornace(HDC dc, const RECT& linea, const RECT& sfondo, const char* livelli, const char* tasso, bool incluso)
{
	if (incluso)
		pnt_riempi(dc, sfondo, tema_colore(PntColore::AiutoRiga));
	tema_testo(dc, linea, livelli, PntColore::Testo, 13, incluso, DT_LEFT);
	tema_testo(dc, linea, tasso, PntColore::Testo, 13, incluso, DT_RIGHT);
}

void tema_aiuto_fornace(HDC dc, const RECT& r)
{
	tema_ombra(dc, r);
	pnt_riempi(dc, r, tema_colore(PntColore::Aiuto));
	pnt_bordo(dc, r, tema_colore(PntColore::Bordo));
}

RECT tema_spunta_fornace(HDC dc, RECT label, bool selezionata)
{
	if (const auto* icona = pnt_pezzo_ui(selezionata ? "^tipbox\\checkbox_check" : "^tipbox\\checkbox")) {
		const int lato = pnt_s(10);
		pnt_disegna_pezzo(dc, label.left, (label.top + label.bottom - lato) / 2, lato, lato, icona);
		label.left += lato + pnt_s(3);
	} else {
		tema_spunta(dc, label, "", selezionata, false);
		label.left += std::max(pnt_s(16), 14 * pnt_k()) + pnt_s(2);
	}
	return label;
}

static bool pezzo_fornace(HDC dc, const char* nome, const RECT& r)
{
	const auto* bmp = pnt_pezzo_ui(nome);
	if (!bmp)
		return false;
	pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, bmp);
	return true;
}

static const char* file_pulsante_fornace(PntStato stato)
{
	if (stato == PntStato::Spento)
		return "^refining_renewal\\bt_refining_disable";
	if (stato == PntStato::Acceso)
		return "^refining_renewal\\bt_refining_press";
	return "^refining_renewal\\bt_refining_normal";
}

bool tema_riposo_fornace(HDC dc, PntRiquadro pannello, int frame, PntStato stato)
{
	static const char* const fotogrammi[] = {
		"^refining_renewal\\bg_refining_wait_00", "^refining_renewal\\bg_refining_wait_01",
		"^refining_renewal\\bg_refining_wait_02", "^refining_renewal\\bg_refining_wait_03"
	};
	const auto* base = pnt_pezzo_ui(fotogrammi[0]);
	const auto* selezione = esagono_materiale();
	// Se manca un pezzo essenziale si usa il pannello semplice per intero.
	if (!base || base->w != 262 || base->h != 301 || !selezione || !pnt_pezzo_ui(file_pulsante_fornace(stato)))
		return false;
	const auto* fuoco = pnt_pezzo_ui(fotogrammi[frame]);
	if (!fuoco || fuoco->w != base->w || fuoco->h != base->h)
		fuoco = base;
	const RECT fondo = pannello(0, 0, 262, 301);
	pnt_disegna_pezzo(dc, fondo.left, fondo.top, fondo.right - fondo.left, fondo.bottom - fondo.top, fuoco);
	// Il contorno visibile misura 40 x 46, esclusi i margini trasparenti.
	const RECT r = pannello(103, 31, selezione->w, selezione->h);
	pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, selezione);
	return true;
}

void tema_pulsante_fornace(HDC dc, const RECT& r, PntStato stato)
{
	pezzo_fornace(dc, file_pulsante_fornace(stato), r);
}

void tema_avviso_fornace(HDC dc, const RECT& r)
{
	if (!pezzo_fornace(dc, "^refining_renewal\\ico_notice", r))
		tema_testo(dc, r, "!", PntColore::Accento, 12, true, DT_CENTER);
}

void tema_ripeti_fornace(HDC dc, const RECT& r, bool attivo)
{
	const char* sprite = attivo ? "^refining_renewal\\bt_refining_again_success_normal"
	                            : "^refining_renewal\\bt_refining_again_success_disable";
	if (pezzo_fornace(dc, sprite, r))
		return;
	// Mantieni leggibile il costo in bianco anche senza la grafica originale.
	const RECT pulsante = { r.left, r.top, r.right, r.bottom - pnt_s(15) };
	const RECT prezzo = { r.left, pulsante.bottom, r.right, r.bottom };
	tema_bottone(dc, pulsante, "", attivo ? PntStato::Normale : PntStato::Spento, false);
	pnt_riempi(dc, prezzo, tema_colore(PntColore::Refine));
}

void tema_ritorno_fornace(HDC dc, const RECT& r, const char* etichetta, bool successo, PntStato stato)
{
	const bool attivo = stato == PntStato::Normale;
	char file[96];
	std::snprintf(file, sizeof(file), "^refining_renewal\\bt_refining_return_%s_%s",
	              successo ? "success" : "fail", stato == PntStato::Acceso ? "press" : "normal");
	if (pezzo_fornace(dc, file, r)) {
		const COLORREF colore = tema_colore(attivo ? PntColore::Testo : PntColore::EsitoSpento);
		pnt_scrivi(dc, r, etichetta, colore, pnt_font(13, true), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	} else
		tema_bottone(dc, r, etichetta, attivo ? PntStato::Normale : PntStato::Spento, false);
}

namespace {

int bordo_esagono(int y)
{
	return (std::max({0, 11 - y, y - 34}) * 19 + 5) / 11;
}

// L'esagono arancione e' incorporato nella serie B.
// Il secondo colpo contiene lo stesso minerale blu senza il materiale opzionale.
void copri_esagono(HDC dc, PntRiquadro pannello, int frame)
{
	const auto* base = pnt_pezzo_ui("^refining_renewal\\bg_refining_process_10");
	if (!base || base->w != 262 || base->h != 301)
		return;
	if (frame < 3) {
		// Sposta solo il minerale sulla fiamma a riposo.
		static PntIcona minerale;
		if (minerale.pixel.empty()) {
			minerale.w = 40;
			minerale.h = 46;
			minerale.pixel.resize(40 * 46);
			for (int y = 0; y < 46; ++y) {
				const int bordo = bordo_esagono(y);
				for (int x = bordo; x < 40 - bordo; ++x)
					minerale.pixel[y * 40 + x] = base->pixel[(142 + y) * 262 + 111 + x];
			}
		}
		const RECT r = pannello(72 + frame * 10, 122 + frame * 10, 40, 46);
		pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, &minerale);
		return;
	}

	// Nel lampo iniziale sfuma il bordo della fiamma prima che scenda il martello.
	if (frame < 5) {
		static PntIcona lampo;
		if (lampo.pixel.empty()) {
			lampo.w = 76;
			lampo.h = 83;
			lampo.pixel.resize(76 * 83);
			for (int y = 0; y < lampo.h; ++y) {
				for (int x = 0; x < lampo.w; ++x) {
					const int dx = x - 38, dy = y - 37;
					const int a = std::clamp((38 * 38 - dx * dx - dy * dy) / 3, 0, 255);
					const auto c = base->pixel[std::max(109, 88 + y) * 262 + 93 + x];
					lampo.pixel[y * 76 + x] = a == 255 ? c : (uint32_t(a) << 24) |
					    (((c & 0xff00ff) * a >> 8) & 0xff00ff) | (((c & 0xff00) * a >> 8) & 0xff00);
				}
			}
		}
		const RECT r = pannello(93, 88, 76, 83);
		pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, &lampo);
		return;
	}
	const RECT r = pannello(103, 99, 56, 72);
	pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, base, 103, 99, 56, 72);
}

// Riusa l'impatto sul minerale blu, con il martello che arriva da destra.
// Specchia solo la testa e il manico, lasciando fermi il minerale e la fornace.
bool primo_impatto(HDC dc, PntRiquadro pannello, int fase)
{
	static PntIcona impatti[2];
	auto& bmp = impatti[fase];
	if (bmp.pixel.empty()) {
		const auto* base = pnt_pezzo_ui(fase == 0 ? "^refining_renewal\\bg_refining_process_11"
		                                         : "^refining_renewal\\bg_refining_process_12");
		const auto* sfondo = pnt_pezzo_ui("^refining_renewal\\bg_refiningB_process_05");
		if (!base || base->w != 262 || base->h != 301 || !sfondo || sfondo->w != 262 || sfondo->h != 301)
			return false;
		bmp = *base;
		// Ripristina la parete sinistra e segui l'inclinazione del manico sul lato destro.
		for (int y = 74; y < 164; ++y) {
			const int riga = y * bmp.w;
			const int bordo = y < 97 ? 115 : y < 126 ? 112 : 104;
			for (int x = bordo; x < bmp.w - bordo; ++x)
				bmp.pixel[riga + x] = base->pixel[riga + bmp.w - 1 - x];
			for (int x = 30; x < bordo; ++x) {
				const int centro = fase == 0 ? 119 : 119 + (x - 35) / 12;
				if (std::abs(y - centro) > 12)
					continue;
				bmp.pixel[riga + x] = x < 82 ? sfondo->pixel[riga + x] : base->pixel[riga + bmp.w - 1 - x];
				bmp.pixel[riga + bmp.w - 1 - x] = base->pixel[riga + x];
			}
		}
	}
	const RECT r = pannello(0, 0, bmp.w, bmp.h);
	pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, &bmp);
	return true;
}

} // namespace

void tema_colpo_fornace(HDC dc, PntRiquadro pannello, int frame)
{
	char file[96];
	// Dal secondo colpo i fotogrammi sono comuni.
	if (frame < 3)
		std::snprintf(file, sizeof(file), "^refining_renewal\\bg_refining_wait_%02d", frame);
	else
		std::snprintf(file, sizeof(file), "^refining_renewal\\bg_refining%s_process_%02d",
		              frame < 9 ? "B" : "", frame);
	const bool impatto = frame == 7 || frame == 8;
	const bool disegnato = impatto ? primo_impatto(dc, pannello, frame - 7)
	                              : pezzo_fornace(dc, file, pannello(0, 0, 262, 301));
	if (!disegnato)
		pezzo_fornace(dc, "^refining_renewal\\bg_refining_wait_00", pannello(0, 0, 262, 301));
	else if (frame < 7)
		copri_esagono(dc, pannello, frame);
}

void tema_esito_fornace(HDC dc, PntRiquadro pannello, int indice, bool successo, bool mostra_costo)
{
	char file[96];
	std::snprintf(file, sizeof(file), "^refining_renewal\\bg_refining_%s_%02d", successo ? "success" : "fail", indice);
	if (!pezzo_fornace(dc, file, pannello(0, 0, 262, 301)))
		pezzo_fornace(dc, "^refining_renewal\\bg_refining_wait_00", pannello(0, 0, 262, 301));
	else if (const auto* sfondo = pnt_pezzo_ui(file); !mostra_costo && sfondo && sfondo->w == 262 && sfondo->h == 301) {
		// Copri l'incavo del costo sotto il pulsante destro con il fondo specchiato di Back.
		static std::unordered_map<const PntIcona*, PntIcona> fasce;
		auto& fascia = fasce[sfondo];
		if (!fascia.w) {
			fascia = { 131, 13, std::vector<uint32_t>(131 * 13) };
			for (int y = 0; y < fascia.h; ++y) {
				const auto* riga = sfondo->pixel.data() + (288 + y) * sfondo->w;
				std::reverse_copy(riga, riga + fascia.w, fascia.pixel.data() + y * fascia.w);
			}
		}
		const RECT r = pannello(131, 288, fascia.w, fascia.h);
		pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, &fascia);
	}
}

void tema_scorrimento(HDC dc, const RECT& barra, const RECT& cursore)
{
	const int w = barra.right - barra.left;
	const int bordo = w * 4 / 13;
	auto parte = [&](const char* nome, int y, int fine, bool fondo = false) {
		if (const auto* t = pezzo(nome))
			pnt_disegna_pezzo(dc, barra.left, y, w, fine - y, t);
		else
			pnt_riempi(dc, { barra.left, y, barra.right, fine }, tema_colore(fondo ? PntColore::Pannello : PntColore::Bordo));
	};
	parte("^scroll0up", barra.top, barra.top + w);
	parte("^scroll0mid", barra.top + w, barra.bottom - w, true);
	parte("^scroll0down", barra.bottom - w, barra.bottom);
	parte("^scroll0bar_up", cursore.top, cursore.top + bordo);
	parte("^scroll0bar_mid", cursore.top + bordo, cursore.bottom - bordo);
	parte("^scroll0bar_down", cursore.bottom - bordo, cursore.bottom);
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

void tema_separatore(HDC dc, int x0, int x1, int y, PntColore colore)
{
	RECT l = { x0, y, x1, y + 1 };
	pnt_riempi(dc, l, tema_colore(colore));
}

void tema_angolo(HDC dc, const RECT& f)
{
	// angolo a righe dell'inventario (interfaccia\btn_resize.bmp, 13x13)
	if (const PntIcona* t = pnt_pezzo_ui("^btn_resize")) {
		int lato = t->w * pnt_k();
		pnt_disegna_pezzo(dc, f.right - lato - 1, f.bottom - lato - 1, lato, lato, t);
		return;
	}
	for (int k = 1; k <= 3; ++k) {
		RECT l = { f.right - pnt_s(4.0f * k) - 2, f.bottom - pnt_s(4), f.right - pnt_s(4.0f * k), f.bottom - 2 };
		pnt_riempi(dc, l, tema_colore(PntColore::Debole));
	}
}

void tema_freccia_orizzontale(HDC dc, const RECT& r, bool destra, bool attiva)
{
	const auto* icona = pnt_pezzo_ui(destra ? "^scroll1right" : "^scroll1left");
	if (!icona)
		icona = pnt_pezzo_ui(destra ? "^select_character\\chr_arrow_r_out" : "^select_character\\chr_arrow_l_out");
	if (icona && !attiva) {
		static PntIcona originali[2], grigie[2];
		auto& originale = originali[destra];
		auto& grigia = grigie[destra];
		if (originale.w != icona->w || originale.h != icona->h || originale.pixel != icona->pixel) {
			pnt_libera_bitmap(&grigia);
			originale = grigia = *icona;
			for (auto& p : grigia.pixel) {
				const unsigned tono = luminanza(p);
				p = (p & 0xff000000u) | (tono * 0x010101u);
			}
		}
		icona = &grigia;
	}
	const int w = pnt_s(icona ? icona->w : 11.f);
	const int h = pnt_s(icona ? icona->h : 11.f);
	const int x = (r.left + r.right - w) / 2, y = (r.top + r.bottom - h) / 2 + 1;
	if (icona) {
		pnt_disegna_pezzo(dc, x, y, w, h, icona);
		return;
	}
	const auto colore = tema_colore(attiva ? PntColore::Accento : PntColore::Debole);
	for (int i = 0; i < 5; ++i) {
		const int colonna = destra ? 7 - i : 3 + i;
		pnt_riempi(dc, { x + pnt_s(float(colonna)), y + pnt_s(float(5 - i)),
		                 x + pnt_s(float(colonna + 1)), y + pnt_s(float(6 + i)) }, colore);
	}
}

void tema_spunta(HDC dc, const RECT& r, const char* testo, bool acceso, bool sopra)
{
	int lato = pnt_s(16);
	if (pnt_pezzo_ui("rodexsystem\\renewal\\checkbox_off") != nullptr)
		lato = 14 * pnt_k(); // la casella di Gravity e' 14x14: a scala intera
	RECT q = { r.left, r.top + (r.bottom - r.top - lato) / 2, r.left + lato, r.top + (r.bottom - r.top - lato) / 2 + lato };
	const PntIcona* casella = pnt_pezzo_ui(acceso ? "rodexsystem\\renewal\\checkbox_on" : "rodexsystem\\renewal\\checkbox_off");
	if (casella != nullptr) {
		pnt_disegna_pezzo(dc, q.left, q.top, lato, lato, casella);
		RECT tx = { q.right + pnt_s(6), r.top, r.right, r.bottom };
		pnt_scrivi(dc, tx, testo, sopra || acceso ? tema_colore(PntColore::Testo) : tema_colore(PntColore::Debole), pnt_font(13, false),
		           DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
		return;
	}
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
	PntStato st = !attivo ? PntStato::Spento : acceso ? PntStato::Acceso : sopra ? PntStato::Sopra : PntStato::Normale;
	if (pulsante_gravity(dc, r, st)) {
		COLORREF c = !attivo ? tema_spento() : tema_colore(PntColore::Testo);
		RECT t = r;
		t.bottom -= std::max<LONG>(1, (r.bottom - r.top) / 20);
		pnt_scrivi(dc, t, testo, c, pnt_font(13, acceso), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		return;
	}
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
	// schede di Gravity: tab_a = scelta (azzurra), tab = le altre
	if (acceso ? tre_pezzi(dc, r, "tab_a_l", "tab_a_m", "tab_a_r") : tre_pezzi(dc, r, "tab_l", "tab_m", "tab_r")) {
		COLORREF c = !attivo ? tema_spento() : (acceso || sopra) ? tema_colore(PntColore::Testo) : tema_colore(PntColore::Debole);
		pnt_scrivi(dc, r, testo, c, pnt_font(14, acceso), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		return;
	}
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
	pnt_riempi(dc, r, mescola(tema_colore(PntColore::Pannello), tema_colore(PntColore::Bordo), 25));
	pnt_bordo(dc, r, tema_colore(PntColore::Bordo));
}

COLORREF tema_spento()
{
	return mescola(tema_colore(PntColore::Debole), tema_colore(PntColore::Pannello), 35);
}

// --- Pezzi nuovi (My shops, 05/12/2026) ------------------------------------------------------------------------------

int pnt_k()
{
	return std::max(1, static_cast<int>(lround(pnt_scala())));
}

bool tema_riquadro(HDC dc, const RECT& r, const char* base)
{
	const char* parti[9] = { "_lu", "_mu", "_ru", "_lm", "_bg", "_rm", "_ld", "_md", "_rd" };
	const PntIcona* t[9];
	for (int i = 0; i < 9; ++i) {
		std::string n = std::string(base) + parti[i];
		t[i] = pnt_pezzo_ui(n.c_str());
		if (t[i] == nullptr) {
			pnt_riempi(dc, r, tema_colore(PntColore::Pannello));
			pnt_bordo(dc, r, tema_colore(PntColore::Bordo));
			return false;
		}
	}
	int k = pnt_k();
	int wl = t[0]->w * k, wr = t[2]->w * k, ht = t[0]->h * k, hb = t[6]->h * k;
	int x0 = r.left, x1 = r.left + wl, x2 = r.right - wr, x3 = r.right;
	int y0 = r.top, y1 = r.top + ht, y2 = r.bottom - hb, y3 = r.bottom;
	if (x2 < x1 || y2 < y1) {
		pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, t[4]);
		return true;
	}
	int xs[4] = { x0, x1, x2, x3 }, ys[4] = { y0, y1, y2, y3 };
	for (int j = 0; j < 3; ++j)
		for (int i = 0; i < 3; ++i)
			pnt_disegna_pezzo(dc, xs[i], ys[j], xs[i + 1] - xs[i], ys[j + 1] - ys[j], t[j * 3 + i]);
	return true;
}

void tema_slot(HDC dc, int x, int y, const PntIcona* icona)
{
	int k = pnt_k(), lato = 32 * k;
	if (const PntIcona* ombra = pnt_pezzo_ui("itemwin_mid"))
		pnt_disegna_pezzo(dc, x, y, lato, lato, ombra);
	if (icona != nullptr) // icona 24x24 al centro, a scala intera come nell'inventario
		pnt_disegna_icona(dc, x + 4 * k, y + 4 * k, 24 * k, icona);
}

void tema_suggerimento(HDC dc, int x, int y, const char* testo)
{
	HFONT f = pnt_font(13, false);
	const int w = pnt_larghezza_testo(dc, testo, f) + pnt_s(14);
	const int h = pnt_s(24);
	int sw = pnt_schermo_larghezza();
	if (sw > 0 && x + w > sw)
		x = sw - w;
	RECT r = { x, y, x + w, y + h };
	pnt_riempi(dc, r, RGB(255, 255, 238));
	pnt_bordo(dc, r, tema_colore(PntColore::Bordo));
	pnt_scrivi(dc, r, testo, tema_colore(PntColore::Testo), f, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void tema_suggerimento_oggetto(HDC dc, const RECT& finestra, int x, int y, const std::string& testo)
{
	if (const auto* nativo = pnt_suggerimento_nativo(testo)) {
		if (nativo->w <= finestra.right - finestra.left && nativo->h <= finestra.bottom - finestra.top) {
			x = std::clamp<int>(x, finestra.left, finestra.right - nativo->w);
			y = std::clamp<int>(y - nativo->h, finestra.top, finestra.bottom - nativo->h);
			pnt_disegna_pezzo(dc, x, y, nativo->w, nativo->h, nativo);
			return;
		}
	}
	const auto font = pnt_font(12, false);
	const int margine = pnt_s(4);
	const int limite = std::min<int>(pnt_s(170), finestra.right - finestra.left - 2 * margine);
	if (limite <= 0)
		return;

	std::string prima = testo, seconda;
	int larghezza = pnt_larghezza_testo(dc, testo.c_str(), font);
	if (larghezza > limite) {
		for (auto i = testo.rfind(' '); i != std::string::npos && i > 0; i = testo.rfind(' ', i - 1)) {
			prima = testo.substr(0, i);
			const int misura = pnt_larghezza_testo(dc, prima.c_str(), font);
			if (misura <= limite) {
				seconda = testo.substr(i + 1);
				larghezza = std::max(misura, pnt_larghezza_testo(dc, seconda.c_str(), font));
				break;
			}
		}
		if (seconda.empty())
			prima = testo;
	}

	const int riga = pnt_s(14);
	const int w = std::min(larghezza, limite) + 2 * margine;
	const int h = riga * (seconda.empty() ? 1 : 2) + 2 * margine;
	if (h > finestra.bottom - finestra.top)
		return;
	x = std::clamp<int>(x, finestra.left, finestra.right - w);
	y = std::clamp<int>(y - h, finestra.top, finestra.bottom - h);
	static const PntIcona fondo = { 1, 1, { PNT_SFONDO_SUGGERIMENTO_OGGETTO } };
	pnt_disegna_pezzo(dc, x, y, w, h, &fondo);

	auto scrivi = [&](const std::string& s, int alto) {
		const RECT r = { x + margine, alto, x + w - margine, alto + riga };
		const RECT ombra = { r.left + 1, r.top + 1, r.right + 1, r.bottom + 1 };
		constexpr UINT stile = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
		pnt_scrivi(dc, ombra, s.c_str(), RGB(0, 0, 0), font, stile);
		pnt_scrivi(dc, r, s.c_str(), RGB(255, 255, 255), font, stile);
	};
	scrivi(prima, y + margine);
	if (!seconda.empty())
		scrivi(seconda, y + margine + riga);
}

void tema_tratteggio(HDC dc, int x0, int x1, int y)
{
	int passo = std::max(2, pnt_k() * 2);
	for (int x = x0; x < x1; x += passo * 2) {
		RECT r = { x, y, std::min(x + passo, x1), y + pnt_k() };
		pnt_riempi(dc, r, tema_colore(PntColore::Bordo));
	}
}

// --- Project NT Settings (impostazioni.cpp, fase 1b, 06/12/2026) ----------------------------------------------------

// Titoletto di una sezione nella colonna delle schede (DISPLAY, LOOT, ...)
void tema_sezione(HDC dc, const RECT& r, const char* testo)
{
	pnt_scrivi(dc, r, testo, tema_colore(PntColore::Debole), pnt_font(12, true), DT_LEFT | DT_BOTTOM | DT_SINGLELINE | DT_END_ELLIPSIS);
}

// Scheda nella colonna di sinistra: la scelta ha lo sfondo e una barretta dell'accento
void tema_scheda_laterale(HDC dc, const RECT& r, const char* testo, bool scelta, bool sopra)
{
	if (scelta || sopra)
		pnt_riempi(dc, r, tema_colore(PntColore::Sopra));
	if (scelta) {
		RECT b = { r.left, r.top, r.left + std::max(2, pnt_s(3)), r.bottom };
		pnt_riempi(dc, b, tema_colore(PntColore::Accento));
	}
	RECT t = { r.left + pnt_s(12), r.top, r.right - pnt_s(4), r.bottom };
	pnt_scrivi(dc, t, testo, tema_colore(PntColore::Testo), pnt_font(13, scelta), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

// Cursore a slitta: binario r, frazione 0..1 del valore
void tema_slitta(HDC dc, const RECT& r, float frazione, bool sopra, bool attivo)
{
	frazione = std::min(1.0f, std::max(0.0f, frazione));
	int cy = (r.top + r.bottom) / 2, h = std::max(2, pnt_s(4));
	RECT bin = { r.left, cy - h / 2, r.right, cy - h / 2 + h };
	pnt_riempi(dc, bin, tema_colore(PntColore::Bordo));
	int x = r.left + static_cast<int>((r.right - r.left) * frazione);
	RECT pieno = { r.left, bin.top, x, bin.bottom };
	if (attivo)
		pnt_riempi(dc, pieno, tema_colore(PntColore::Accento));
	int lk = pnt_s(7), hk = pnt_s(9);
	RECT k = { x - lk, cy - hk, x + lk, cy + hk };
	COLORREF c = !attivo ? tema_colore(PntColore::Debole) : sopra ? mescola(tema_colore(PntColore::Accento), RGB(255, 255, 255), 30)
	                                                              : tema_colore(PntColore::Accento);
	pnt_tondo(dc, k, c, tema_colore(PntColore::Bordo), pnt_s(4));
}

// Quadratino di un colore scelto dal giocatore (il colore e' un dato, non del tema): bordo spesso se e' quello scelto
void tema_quadratino(HDC dc, const RECT& r, COLORREF colore, bool scelto, bool sopra)
{
	if (colore == RGB(255, 0, 255))
		colore = RGB(254, 0, 254); // il magenta puro negli strati e' la chiave della trasparenza (interfaccia.cpp)
	pnt_riempi(dc, r, colore);
	pnt_bordo(dc, r, sopra || scelto ? tema_colore(PntColore::Testo) : tema_colore(PntColore::Bordo));
	if (scelto) {
		RECT d = { r.left + 1, r.top + 1, r.right - 1, r.bottom - 1 };
		pnt_bordo(dc, d, tema_colore(PntColore::Testo));
		RECT e = { r.left + 2, r.top + 2, r.right - 2, r.bottom - 2 };
		pnt_bordo(dc, e, tema_colore(PntColore::Sfondo));
	}
}

