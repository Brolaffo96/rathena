// Project NT: finestra del catalogo del mercato (al posto della ricerca universale di Gravity).
//
// Lato server: src/custom/projectnt_mercato.cpp (catalogo_dll), pacchetti in src/custom/projectnt_dll.hpp.
// - Si apre dal server (@market, NPC Market Catalog): ZC_CAT_APRI.
// - Mentre si scrive: suggerimenti con icona presi dalla tabella degli oggetti del client (oggetti.cpp), con il numero
//   di negozi chiesto al server (CZ_CAT_CONTA -> ZC_CAT_CONTE).
// - Ricerca: CZ_CAT_CERCA con gli id; il server risponde con le pagine (ZC_CAT_RISULTATI, 10 righe, ordine casuale).
// - "Open shop": CZ_CAT_NEGOZIO, il server apre la finestra del Vending a distanza; il catalogo si riduce a una barra
//   (si riapre cliccandola). Dal catalogo non si compra mai direttamente; la conferma e' in conferma.cpp.
// Decisioni di Simone (04/12/2026): viste Simple (predefinita) e Advanced, ordine sempre casuale, mai il prezzo piu'
// basso (solo il prezzo abituale = mediana e la % rispetto a quello), bollino "Good price".
#include "projectnt.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

// Tipi dei pacchetti (uguali in projectnt_dll.hpp)
const uint16_t CZ_CAT_CERCA = 3, CZ_CAT_PAGINA = 4, CZ_CAT_NEGOZIO = 5, CZ_CAT_CONTA = 6;
const uint16_t ZC_CAT_APRI = 5, ZC_CAT_RISULTATI = 6, ZC_CAT_CONTE = 7, ZC_CAT_AVVISO = 8;

#pragma pack(push, 1)
struct Riga {
	uint32_t npc_id, store_id, nameid;
	uint16_t amount;
	uint32_t price;
	uint8_t refine, grade;
	uint32_t card[4];
	uint32_t abituale;
	uint16_t negozi;
	char mappa[16];
	int16_t x, y;
	uint16_t minuti;
	char titolo[40];
	char nome[24];
};
#pragma pack(pop)
static_assert(sizeof(Riga) == 128, "riga del catalogo: 128 byte come nel server");

// Colori
const COLORREF C_SFONDO = RGB(28, 32, 44), C_PANNELLO = RGB(36, 41, 56), C_TITOLO = RGB(44, 51, 72);
const COLORREF C_RIGA_ALT = RGB(32, 37, 51), C_SOPRA = RGB(48, 57, 82), C_BORDO = RGB(70, 80, 108);
const COLORREF C_TESTO = RGB(232, 235, 242), C_DEBOLE = RGB(150, 160, 180), C_ACCENTO = RGB(79, 163, 255);
const COLORREF C_VERDE = RGB(76, 195, 138), C_ARANCIO = RGB(255, 184, 77), C_ROSSO = RGB(255, 107, 107);
const COLORREF C_CAMPO = RGB(20, 23, 32);

enum Zona {
	Z_NIENTE, Z_TITOLO, Z_CHIUDI, Z_RIDUCI, Z_SIMPLE, Z_ADVANCED, Z_BUY, Z_SELL, Z_CAMPO, Z_CERCA,
	Z_SUGG, Z_APRI, Z_RIGA, Z_PREC, Z_SUCC, Z_ANGOLO, Z_BARRA, Z_FINESTRA
};
struct Area {
	Zona z;
	int indice;
	RECT r;
};

struct Conta {
	uint16_t negozi = 0;
	uint32_t pezzi = 0;
	DWORD quando = 0;
};

// Stato
bool g_aperto = false, g_ridotto = false, g_avanzata = false;
int g_scheda = 0; // 0 Buy, 1 Sell to stores
float g_x = -1, g_y = -1, g_w = 900, g_h = 560; // posizione e misure (senza scala)
std::string g_testo;
size_t g_cursore = 0;
bool g_fuoco = false;
std::vector<const PntOggetto*> g_sugg;
int g_sugg_sel = -1;
bool g_sugg_aperti = false;
std::string g_sugg_testo;       // testo per cui sono calcolati
DWORD g_ultima_battuta = 0;
std::unordered_map<uint64_t, Conta> g_conte; // (scheda << 32) | id
std::vector<uint32_t> g_cercato;  // id dell'ultima ricerca
std::string g_cercato_nome;       // nome mostrato (oggetto unico) o testo cercato
std::vector<Riga> g_righe;
int g_pagina = 0, g_pagine = 0, g_totale = 0, g_scheda_risultati = 0;
bool g_attesa = false;
std::string g_stato;
COLORREF g_stato_colore = C_DEBOLE;
DWORD g_stato_fine = 0;
std::unordered_map<uint32_t, uint32_t> g_abituali; // nameid -> prezzo abituale (vendita), per la conferma

std::vector<Area> g_aree;
std::vector<Area> g_aree_prima; // del fotogramma prima: per l'evidenziazione sotto il mouse (si decide prima di disegnare)
int g_hover_x = -1, g_hover_y = -1;
bool g_trascina = false, g_ridimensiona = false;
int g_presa_x = 0, g_presa_y = 0;
float g_presa_w = 0, g_presa_h = 0, g_presa_fx = 0, g_presa_fy = 0;

float S()
{
	return pnt_scala();
}

RECT finestra()
{
	float s = S();
	int w = static_cast<int>(g_w * s), h = static_cast<int>(g_h * s);
	int sw = pnt_schermo_larghezza(), sh = pnt_schermo_altezza();
	if (g_x < 0 || g_y < 0) { // al centro la prima volta
		g_x = std::max(0.0f, (sw - w) / 2.0f / s);
		g_y = std::max(0.0f, (sh - h) / 2.0f / s);
	}
	int x = static_cast<int>(g_x * s), y = static_cast<int>(g_y * s);
	if (sw > 0 && sh > 0) { // sempre almeno un pezzo dentro lo schermo
		x = std::min(std::max(x, -w + pnt_s(120)), sw - pnt_s(120));
		y = std::min(std::max(y, 0), sh - pnt_s(30));
	}
	RECT r = { x, y, x + w, y + (g_ridotto ? pnt_s(30) : h) };
	return r;
}

void aggiungi(Zona z, const RECT& r, int indice = 0)
{
	g_aree.push_back({ z, indice, r });
}

const Area* area_in(int x, int y)
{
	for (auto i = g_aree.rbegin(); i != g_aree.rend(); ++i) // l'ultima disegnata e' sopra
		if (pnt_dentro(i->r, x, y))
			return &*i;
	return nullptr;
}

bool sopra(Zona z, int indice = 0)
{
	for (auto i = g_aree_prima.rbegin(); i != g_aree_prima.rend(); ++i)
		if (pnt_dentro(i->r, g_hover_x, g_hover_y))
			return i->z == z && i->indice == indice;
	return false;
}

void stato(const std::string& testo, COLORREF colore, int ms = 6000)
{
	g_stato = testo;
	g_stato_colore = colore;
	g_stato_fine = ms > 0 ? GetTickCount() + ms : 0;
}

std::string zeny(int64_t v)
{
	char b[40];
	pnt_numero(b, sizeof(b), v);
	return std::string(b) + " z";
}

std::string nome_oggetto(uint32_t id)
{
	const PntOggetto* o = oggetto(id);
	if (o == nullptr)
		return "Item " + std::to_string(id);
	return o->nome;
}

// Nome con raffinamento e slot: "+7 Blade [4]"
std::string nome_riga(const Riga& r)
{
	std::string n;
	if (r.refine > 0)
		n = "+" + std::to_string(r.refine) + " ";
	n += nome_oggetto(r.nameid);
	const PntOggetto* o = oggetto(r.nameid);
	if (o != nullptr && o->slot > 0)
		n += " [" + std::to_string(o->slot) + "]";
	return n;
}

std::string carte_riga(const Riga& r)
{
	// card[0] speciale: 255 forgiato, 254 creato, 256 uovo di pet
	if (r.card[0] == 255 || r.card[0] == 254 || r.card[0] == 256)
		return {};
	std::string c;
	for (uint32_t id : r.card) {
		if (id == 0)
			continue;
		if (!c.empty())
			c += ", ";
		c += nome_oggetto(id);
	}
	return c;
}

std::string citta(const char* mappa)
{
	std::string m(mappa, strnlen(mappa, 16));
	if (!m.empty())
		m[0] = static_cast<char>(toupper(static_cast<unsigned char>(m[0])));
	return m;
}

std::string tempo(uint16_t minuti)
{
	if (minuti >= 60)
		return std::to_string(minuti / 60) + "h";
	return std::to_string(minuti) + "m";
}

// Prezzo buono: almeno il 10% sotto il prezzo abituale (sopra, per chi compra al buying store), con 2+ negozi.
bool buon_prezzo(const Riga& r, int scheda)
{
	if (r.abituale == 0 || r.negozi < 2)
		return false;
	if (scheda == 0)
		return static_cast<uint64_t>(r.price) * 100 <= static_cast<uint64_t>(r.abituale) * 90;
	return static_cast<uint64_t>(r.price) * 100 >= static_cast<uint64_t>(r.abituale) * 110;
}

// --- Richieste al server -------------------------------------------------------------------------------------------

void manda_cerca(const std::vector<uint32_t>& ids)
{
	std::vector<uint8_t> d(2 + 4 * std::min<size_t>(ids.size(), 200));
	d[0] = static_cast<uint8_t>(g_scheda);
	d[1] = static_cast<uint8_t>(std::min<size_t>(ids.size(), 200));
	for (size_t k = 0; k < d[1]; ++k)
		memcpy(&d[2 + 4 * k], &ids[k], 4);
	if (pnt_manda(CZ_CAT_CERCA, d.data(), d.size())) {
		g_attesa = true;
		stato("Searching...", C_DEBOLE, 0);
	} else {
		stato("Not connected to the server.", C_ROSSO);
	}
}

void cerca_id(uint32_t id)
{
	g_cercato = { id };
	g_cercato_nome = nome_oggetto(id);
	g_testo = g_cercato_nome;
	g_cursore = g_testo.size();
	g_sugg_testo = g_testo; // i suggerimenti restano chiusi finche' non si riscrive
	g_sugg_aperti = false;
	manda_cerca(g_cercato);
}

void cerca_testo()
{
	if (g_sugg_aperti && g_sugg_sel >= 0 && g_sugg_sel < static_cast<int>(g_sugg.size())) {
		cerca_id(g_sugg[g_sugg_sel]->id);
		return;
	}
	auto trovati = oggetti_cerca(g_testo.c_str(), 200);
	g_sugg_aperti = false;
	if (trovati.empty()) {
		if (!oggetti_pronti())
			stato("The item list is not ready yet: try again in a moment.", C_ARANCIO);
		else
			stato("No item is called \"" + g_testo + "\".", C_ARANCIO);
		return;
	}
	g_cercato.clear();
	for (auto* o : trovati)
		g_cercato.push_back(o->id);
	g_cercato_nome = trovati.size() == 1 ? trovati[0]->nome : "\"" + g_testo + "\"";
	manda_cerca(g_cercato);
}

void chiedi_conte()
{
	std::vector<uint8_t> d(2);
	d[0] = static_cast<uint8_t>(g_scheda);
	DWORD ora = GetTickCount();
	for (auto* o : g_sugg) {
		auto c = g_conte.find((static_cast<uint64_t>(g_scheda) << 32) | o->id);
		if (c != g_conte.end() && ora - c->second.quando < 30000)
			continue;
		size_t k = d.size();
		d.resize(k + 4);
		memcpy(&d[k], &o->id, 4);
		d[1]++;
	}
	if (d[1] > 0)
		pnt_manda(CZ_CAT_CONTA, d.data(), d.size());
}

void aggiorna_suggerimenti()
{
	if (g_testo == g_sugg_testo)
		return;
	g_sugg_testo = g_testo;
	g_sugg = oggetti_cerca(g_testo.c_str(), 8);
	g_sugg_sel = -1;
	g_sugg_aperti = !g_sugg.empty() && g_fuoco;
	chiedi_conte();
}

// --- Disegno -------------------------------------------------------------------------------------------------------

void bottone(HDC dc, const RECT& r, const char* testo, bool acceso, bool hover, Zona z, int indice = 0, bool attivo = true)
{
	COLORREF pieno = !attivo ? C_PANNELLO : acceso ? C_ACCENTO : hover ? C_SOPRA : C_TITOLO;
	pnt_tondo(dc, r, pieno, acceso ? C_ACCENTO : C_BORDO, pnt_s(8));
	pnt_scrivi(dc, r, testo, !attivo ? C_DEBOLE : acceso ? RGB(255, 255, 255) : C_TESTO, pnt_font(13, acceso), DT_CENTER | DT_VCENTER);
	if (attivo)
		aggiungi(z, r, indice);
}

void disegna_campo(HDC dc, const RECT& r)
{
	pnt_tondo(dc, r, C_CAMPO, g_fuoco ? C_ACCENTO : C_BORDO, pnt_s(8));
	RECT t = { r.left + pnt_s(10), r.top, r.right - pnt_s(10), r.bottom };
	HFONT f = pnt_font(14, false);
	if (g_testo.empty() && !g_fuoco)
		pnt_scrivi(dc, t, "Search an item by name or ID...", C_DEBOLE, f, DT_LEFT | DT_VCENTER);
	else
		pnt_scrivi(dc, t, g_testo.c_str(), C_TESTO, f, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
	if (g_fuoco && (GetTickCount() / 500) % 2 == 0) {
		std::string prima = g_testo.substr(0, g_cursore);
		int cx = t.left + pnt_larghezza_testo(dc, prima.c_str(), f);
		RECT c = { cx, r.top + pnt_s(7), cx + std::max(1, pnt_s(1.5f)), r.bottom - pnt_s(7) };
		pnt_riempi(dc, c, C_TESTO);
	}
	aggiungi(Z_CAMPO, r);
}

void disegna_suggerimenti(HDC dc, const RECT& campo)
{
	if (!g_sugg_aperti || g_sugg.empty() || !g_fuoco)
		return;
	int h = pnt_s(34);
	RECT box = { campo.left, campo.bottom + pnt_s(2), campo.right, campo.bottom + pnt_s(2) + h * static_cast<int>(g_sugg.size()) };
	pnt_riempi(dc, box, C_PANNELLO);
	pnt_bordo(dc, box, C_ACCENTO);
	aggiungi(Z_FINESTRA, box);
	for (size_t k = 0; k < g_sugg.size(); ++k) {
		const PntOggetto* o = g_sugg[k];
		RECT r = { box.left + 1, box.top + h * static_cast<int>(k), box.right - 1, box.top + h * static_cast<int>(k + 1) };
		bool sel = static_cast<int>(k) == g_sugg_sel || sopra(Z_SUGG, static_cast<int>(k));
		if (sel)
			pnt_riempi(dc, r, C_SOPRA);
		pnt_disegna_icona(dc, r.left + pnt_s(6), r.top + (h - pnt_s(24)) / 2, pnt_s(24), oggetto_icona(o->id));
		RECT t = { r.left + pnt_s(38), r.top, r.right - pnt_s(170), r.bottom };
		std::string nome = o->nome + (o->slot > 0 ? " [" + std::to_string(o->slot) + "]" : "");
		pnt_scrivi(dc, t, nome.c_str(), C_TESTO, pnt_font(14, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
		RECT idr = { r.right - pnt_s(240), r.top, r.right - pnt_s(170), r.bottom };
		pnt_scrivi(dc, idr, ("#" + std::to_string(o->id)).c_str(), C_DEBOLE, pnt_font(12, false), DT_RIGHT | DT_VCENTER);
		RECT c = { r.right - pnt_s(165), r.top, r.right - pnt_s(10), r.bottom };
		auto cc = g_conte.find((static_cast<uint64_t>(g_scheda) << 32) | o->id);
		if (cc == g_conte.end())
			pnt_scrivi(dc, c, "...", C_DEBOLE, pnt_font(12, false), DT_RIGHT | DT_VCENTER);
		else if (cc->second.negozi == 0)
			pnt_scrivi(dc, c, g_scheda == 0 ? "not on sale" : "nobody buys", C_DEBOLE, pnt_font(12, false), DT_RIGHT | DT_VCENTER);
		else {
			std::string s = std::to_string(cc->second.negozi) + (cc->second.negozi == 1 ? " shop" : " shops");
			pnt_scrivi(dc, c, s.c_str(), C_VERDE, pnt_font(12, true), DT_RIGHT | DT_VCENTER);
		}
		aggiungi(Z_SUGG, r, static_cast<int>(k));
	}
}

struct Colonna {
	const char* titolo;
	float larghezza; // 0 = prende lo spazio rimasto
	UINT allinea;
};

void disegna_risultati(HDC dc, const RECT& area)
{
	// Colonne
	std::vector<Colonna> col;
	const char* apri = g_scheda_risultati == 0 ? "Open shop" : "Open store";
	if (!g_avanzata)
		col = { { "", 34, DT_LEFT }, { "Item", 0, DT_LEFT }, { "Shop", 160, DT_LEFT }, { "Where", 160, DT_LEFT },
		        { g_scheda_risultati == 0 ? "Price" : "Pays", 160, DT_RIGHT }, { "", 104, DT_CENTER } };
	else
		col = { { "", 34, DT_LEFT }, { "Item", 0, DT_LEFT }, { "Qty", 50, DT_RIGHT }, { g_scheda_risultati == 0 ? "Price" : "Pays", 120, DT_RIGHT },
		        { "vs usual", 70, DT_RIGHT }, { "Shop", 140, DT_LEFT }, { "Where", 140, DT_LEFT }, { "Left", 46, DT_RIGHT }, { "", 64, DT_CENTER } };
	int fisso = 0;
	for (auto& c : col)
		fisso += pnt_s(c.larghezza) + pnt_s(8);
	int flessibile = std::max(pnt_s(60), static_cast<int>(area.right - area.left) - fisso); // mai oltre il bordo
	std::vector<int> x0(col.size()), x1(col.size());
	int x = area.left;
	for (size_t k = 0; k < col.size(); ++k) {
		int w = col[k].larghezza > 0 ? pnt_s(col[k].larghezza) : flessibile;
		x0[k] = x;
		x1[k] = x + w;
		x += w + pnt_s(8);
	}
	int testa = pnt_s(24);
	RECT th = { area.left, area.top, area.right, area.top + testa };
	pnt_riempi(dc, th, C_TITOLO);
	for (size_t k = 0; k < col.size(); ++k) {
		RECT r = { x0[k], th.top, x1[k], th.bottom };
		pnt_scrivi(dc, r, col[k].titolo, C_DEBOLE, pnt_font(12, true), col[k].allinea | DT_VCENTER);
	}
	int alto = (area.bottom - th.bottom) / 10;
	if (g_righe.empty()) {
		RECT r = { area.left, th.bottom, area.right, area.bottom };
		const char* t = g_attesa ? "Searching..." : g_cercato.empty() ? "Write the name of an item and press Enter." : "No offers found.";
		pnt_scrivi(dc, r, t, C_DEBOLE, pnt_font(15, false), DT_CENTER | DT_VCENTER);
		return;
	}
	for (size_t i = 0; i < g_righe.size() && i < 10; ++i) {
		const Riga& rg = g_righe[i];
		RECT r = { area.left, th.bottom + alto * static_cast<int>(i), area.right, th.bottom + alto * static_cast<int>(i + 1) };
		if (sopra(Z_RIGA, static_cast<int>(i)) || sopra(Z_APRI, static_cast<int>(i)))
			pnt_riempi(dc, r, C_SOPRA);
		else if (i % 2 == 1)
			pnt_riempi(dc, r, C_RIGA_ALT);
		aggiungi(Z_RIGA, r, static_cast<int>(i));
		auto cella = [&](size_t k) { RECT c = { x0[k], r.top, x1[k], r.bottom }; return c; };
		int lato = std::min(pnt_s(24), alto - pnt_s(4));
		RECT ci = cella(0);
		pnt_disegna_icona(dc, ci.left + pnt_s(4), r.top + (alto - lato) / 2, lato, oggetto_icona(rg.nameid));
		std::string nome = nome_riga(rg);
		std::string carte = carte_riga(rg);
		RECT cn = cella(1);
		if (g_avanzata && !carte.empty()) {
			RECT a = cn, b = cn;
			a.bottom = r.top + alto / 2 + pnt_s(2);
			b.top = r.top + alto / 2;
			pnt_scrivi(dc, a, nome.c_str(), C_TESTO, pnt_font(14, false), DT_LEFT | DT_BOTTOM | DT_END_ELLIPSIS);
			pnt_scrivi(dc, b, carte.c_str(), C_ACCENTO, pnt_font(12, false), DT_LEFT | DT_TOP | DT_END_ELLIPSIS);
		} else {
			if (!g_avanzata && rg.amount > 1)
				nome += "  x" + std::to_string(rg.amount);
			pnt_scrivi(dc, cn, nome.c_str(), C_TESTO, pnt_font(14, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
		}
		std::string prezzo = zeny(rg.price);
		std::string dove = citta(rg.mappa) + " (" + std::to_string(rg.x) + ", " + std::to_string(rg.y) + ")";
		if (!g_avanzata) {
			pnt_scrivi(dc, cella(2), std::string(rg.titolo, strnlen(rg.titolo, 40)).c_str(), C_TESTO, pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
			pnt_scrivi(dc, cella(3), dove.c_str(), C_TESTO, pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
			RECT cp = cella(4);
			HFONT fp = pnt_font(14, true);
			pnt_scrivi(dc, cp, prezzo.c_str(), C_TESTO, fp, DT_RIGHT | DT_VCENTER);
			if (buon_prezzo(rg, g_scheda_risultati)) {
				int wp = pnt_larghezza_testo(dc, prezzo.c_str(), fp);
				HFONT fb = pnt_font(11, true);
				int wb = pnt_larghezza_testo(dc, "Good price", fb) + pnt_s(12);
				RECT b = { cp.right - wp - pnt_s(8) - wb, r.top + alto / 2 - pnt_s(10), cp.right - wp - pnt_s(8), r.top + alto / 2 + pnt_s(10) };
				pnt_tondo(dc, b, RGB(30, 70, 52), C_VERDE, pnt_s(20));
				pnt_scrivi(dc, b, "Good price", C_VERDE, fb, DT_CENTER | DT_VCENTER);
			}
		} else {
			pnt_scrivi(dc, cella(2), std::to_string(rg.amount).c_str(), C_TESTO, pnt_font(14, false), DT_RIGHT | DT_VCENTER);
			pnt_scrivi(dc, cella(3), prezzo.c_str(), buon_prezzo(rg, g_scheda_risultati) ? C_VERDE : C_TESTO, pnt_font(14, true), DT_RIGHT | DT_VCENTER);
			if (rg.abituale > 0) {
				double d = (static_cast<double>(rg.price) - rg.abituale) * 100.0 / rg.abituale;
				int p = static_cast<int>(d + (d >= 0 ? 0.5 : -0.5));
				char t[16];
				if (p == 0)
					strcpy_s(t, "=");
				else
					sprintf_s(t, "%+d%%", p);
				bool bene = g_scheda_risultati == 0 ? p < 0 : p > 0;
				COLORREF c = p == 0 ? C_DEBOLE : bene ? C_VERDE : (p > 30 || p < -30) ? C_ROSSO : C_ARANCIO;
				pnt_scrivi(dc, cella(4), t, c, pnt_font(13, true), DT_RIGHT | DT_VCENTER);
			}
			RECT cs = cella(5), a = cs, b = cs;
			a.bottom = r.top + alto / 2 + pnt_s(2);
			b.top = r.top + alto / 2;
			pnt_scrivi(dc, a, std::string(rg.titolo, strnlen(rg.titolo, 40)).c_str(), C_TESTO, pnt_font(13, false), DT_LEFT | DT_BOTTOM | DT_END_ELLIPSIS);
			pnt_scrivi(dc, b, std::string(rg.nome, strnlen(rg.nome, 24)).c_str(), C_DEBOLE, pnt_font(12, false), DT_LEFT | DT_TOP | DT_END_ELLIPSIS);
			pnt_scrivi(dc, cella(6), dove.c_str(), C_TESTO, pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
			pnt_scrivi(dc, cella(7), tempo(rg.minuti).c_str(), rg.minuti < 60 ? C_ARANCIO : C_DEBOLE, pnt_font(13, false), DT_RIGHT | DT_VCENTER);
		}
		RECT cb = cella(col.size() - 1);
		RECT b = { cb.left, r.top + (alto - pnt_s(26)) / 2, cb.right, r.top + (alto - pnt_s(26)) / 2 + pnt_s(26) };
		bottone(dc, b, g_avanzata ? "Open" : apri, false, sopra(Z_APRI, static_cast<int>(i)), Z_APRI, static_cast<int>(i));
	}
}

void disegna_finestra(HDC dc)
{
	g_aree_prima.swap(g_aree);
	g_aree.clear();
	RECT f = finestra();
	int pad = pnt_s(12);
	// Barra del titolo
	RECT tt = { f.left, f.top, f.right, f.top + pnt_s(30) };
	if (!g_ridotto) {
		pnt_riempi(dc, f, C_SFONDO);
		pnt_bordo(dc, f, C_BORDO);
		aggiungi(Z_FINESTRA, f);
	}
	pnt_riempi(dc, tt, C_TITOLO);
	pnt_bordo(dc, tt, C_BORDO);
	aggiungi(g_ridotto ? Z_BARRA : Z_TITOLO, tt);
	RECT tit = { tt.left + pad, tt.top, tt.right, tt.bottom };
	std::string titolo = "Market Catalog";
	if (g_ridotto)
		titolo += "   (+ to open again)";
	pnt_scrivi(dc, tit, titolo.c_str(), C_TESTO, pnt_font(14, true), DT_LEFT | DT_VCENTER);
	int lb = pnt_s(26);
	RECT chiudi = { tt.right - pnt_s(4) - lb, tt.top + pnt_s(2), tt.right - pnt_s(4), tt.bottom - pnt_s(2) };
	pnt_scrivi(dc, chiudi, "x", sopra(Z_CHIUDI) ? C_ROSSO : C_TESTO, pnt_font(16, true), DT_CENTER | DT_VCENTER);
	aggiungi(Z_CHIUDI, chiudi);
	RECT riduci = { chiudi.left - lb, chiudi.top, chiudi.left, chiudi.bottom };
	pnt_scrivi(dc, riduci, g_ridotto ? "+" : "_", sopra(Z_RIDUCI) ? C_ACCENTO : C_TESTO, pnt_font(16, true), DT_CENTER | DT_VCENTER);
	aggiungi(Z_RIDUCI, riduci);
	if (g_ridotto)
		return;
	// Simple / Advanced
	int wv = pnt_s(84);
	RECT adv = { riduci.left - pnt_s(10) - wv, tt.top + pnt_s(4), riduci.left - pnt_s(10), tt.bottom - pnt_s(4) };
	RECT sim = { adv.left - wv - pnt_s(4), adv.top, adv.left - pnt_s(4), adv.bottom };
	bottone(dc, sim, "Simple", !g_avanzata, sopra(Z_SIMPLE), Z_SIMPLE);
	bottone(dc, adv, "Advanced", g_avanzata, sopra(Z_ADVANCED), Z_ADVANCED);

	// Schede
	int y = tt.bottom + pnt_s(10);
	RECT buy = { f.left + pad, y, f.left + pad + pnt_s(110), y + pnt_s(30) };
	RECT sell = { buy.right + pnt_s(6), y, buy.right + pnt_s(6) + pnt_s(140), y + pnt_s(30) };
	bottone(dc, buy, "Buy", g_scheda == 0, sopra(Z_BUY), Z_BUY);
	bottone(dc, sell, "Sell to stores", g_scheda == 1, sopra(Z_SELL), Z_SELL);
	RECT nota = { sell.right + pnt_s(12), y, f.right - pad, y + pnt_s(30) };
	pnt_scrivi(dc, nota, g_scheda == 0 ? "Find shops that sell an item" : "Find buying stores that want an item", C_DEBOLE,
	           pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

	// Ricerca
	y = buy.bottom + pnt_s(10);
	RECT campo = { f.left + pad, y, f.right - pad - pnt_s(110), y + pnt_s(36) };
	RECT cerca = { campo.right + pnt_s(8), y, f.right - pad, y + pnt_s(36) };
	disegna_campo(dc, campo);
	bottone(dc, cerca, "Search", true, sopra(Z_CERCA), Z_CERCA);

	// Riga informazioni / stato
	y = campo.bottom + pnt_s(8);
	RECT info = { f.left + pad, y, f.right - pad, y + pnt_s(24) };
	bool stato_attivo = !g_stato.empty() && (g_stato_fine == 0 || static_cast<int>(g_stato_fine - GetTickCount()) > 0);
	if (stato_attivo) {
		pnt_scrivi(dc, info, g_stato.c_str(), g_stato_colore, pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
	} else if (!g_cercato.empty() && !g_attesa) {
		std::string t;
		if (g_cercato.size() == 1 && !g_righe.empty() && g_righe[0].abituale > 0)
			t = g_cercato_nome + ":  usual price " + zeny(g_righe[0].abituale) + "  -  " + std::to_string(g_righe[0].negozi) +
			    (g_righe[0].negozi == 1 ? (g_scheda_risultati == 0 ? " shop selling" : " store buying") : (g_scheda_risultati == 0 ? " shops selling" : " stores buying"));
		else
			t = "Results for " + g_cercato_nome;
		t += "  -  " + std::to_string(g_totale) + (g_totale == 1 ? " offer" : " offers") + ", random order";
		pnt_scrivi(dc, info, t.c_str(), C_DEBOLE, pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
	}

	// Risultati
	int piede = pnt_s(40);
	RECT ris = { f.left + pad, info.bottom + pnt_s(6), f.right - pad, f.bottom - piede };
	disegna_risultati(dc, ris);

	// Pagine
	RECT pg = { f.left + pad, f.bottom - piede + pnt_s(6), f.right - pad, f.bottom - pnt_s(8) };
	RECT prec = { pg.left, pg.top, pg.left + pnt_s(36), pg.bottom };
	RECT succ = { prec.right + pnt_s(130), pg.top, prec.right + pnt_s(166), pg.bottom };
	bottone(dc, prec, "<", false, sopra(Z_PREC), Z_PREC, 0, g_pagina > 0);
	bottone(dc, succ, ">", false, sopra(Z_SUCC), Z_SUCC, 0, g_pagina + 1 < g_pagine);
	RECT np = { prec.right, pg.top, succ.left, pg.bottom };
	std::string pagine = g_pagine > 0 ? "Page " + std::to_string(g_pagina + 1) + " / " + std::to_string(g_pagine) : "";
	pnt_scrivi(dc, np, pagine.c_str(), C_TESTO, pnt_font(13, false), DT_CENTER | DT_VCENTER);
	RECT dx = { succ.right + pnt_s(12), pg.top, pg.right - pnt_s(20), pg.bottom };
	pnt_scrivi(dc, dx, "Opening a shop does not buy anything: you choose and confirm in the shop window.", C_DEBOLE,
	           pnt_font(12, false), DT_RIGHT | DT_VCENTER | DT_END_ELLIPSIS);
	// Angolo per ridimensionare
	RECT angolo = { f.right - pnt_s(16), f.bottom - pnt_s(16), f.right, f.bottom };
	for (int k = 1; k <= 3; ++k) {
		RECT l = { f.right - pnt_s(4.0f * k) - 2, f.bottom - pnt_s(4), f.right - pnt_s(4.0f * k), f.bottom - 2 };
		pnt_riempi(dc, l, C_DEBOLE);
	}
	aggiungi(Z_ANGOLO, angolo);

	// Suggerimenti sopra a tutto
	disegna_suggerimenti(dc, campo);
}

// --- Azioni --------------------------------------------------------------------------------------------------------

void cambia_scheda(int s)
{
	if (g_scheda == s)
		return;
	g_scheda = s;
	g_righe.clear();
	g_pagina = g_pagine = g_totale = 0;
	g_sugg_testo.clear(); // conteggi per l'altra scheda
	if (!g_cercato.empty())
		manda_cerca(g_cercato);
	else
		aggiorna_suggerimenti();
}

void apri_negozio(int i)
{
	if (i < 0 || i >= static_cast<int>(g_righe.size()))
		return;
	const Riga& r = g_righe[i];
	uint32_t d[3] = { r.npc_id, r.store_id, r.nameid };
	if (pnt_manda(CZ_CAT_NEGOZIO, d, sizeof(d))) {
		g_ridotto = true; // la finestra del negozio deve vedersi
		g_fuoco = false;
		g_sugg_aperti = false;
	}
}

void pagina(int p)
{
	if (p < 0 || p >= g_pagine || g_attesa)
		return;
	uint16_t v = static_cast<uint16_t>(p);
	if (pnt_manda(CZ_CAT_PAGINA, &v, sizeof(v)))
		g_attesa = true;
}

void chiudi()
{
	g_aperto = false;
	g_fuoco = false;
	g_sugg_aperti = false;
	g_trascina = g_ridimensiona = false;
}

void clic(const Area* a)
{
	if (a == nullptr)
		return;
	if (a->z != Z_CAMPO && a->z != Z_SUGG && a->z != Z_CERCA)
		g_sugg_aperti = false;
	switch (a->z) {
		case Z_CHIUDI: chiudi(); break;
		case Z_RIDUCI:
			g_ridotto = !g_ridotto;
			break;
		case Z_SIMPLE: g_avanzata = false; break;
		case Z_ADVANCED: g_avanzata = true; break;
		case Z_BUY: cambia_scheda(0); break;
		case Z_SELL: cambia_scheda(1); break;
		case Z_CAMPO: {
			g_fuoco = true;
			// cursore dove si e' cliccato (circa)
			g_cursore = g_testo.size();
			g_sugg_aperti = !g_sugg.empty();
			break;
		}
		case Z_CERCA: cerca_testo(); break;
		case Z_SUGG:
			if (a->indice >= 0 && a->indice < static_cast<int>(g_sugg.size()))
				cerca_id(g_sugg[a->indice]->id);
			break;
		case Z_APRI: apri_negozio(a->indice); break;
		case Z_PREC: pagina(g_pagina - 1); break;
		case Z_SUCC: pagina(g_pagina + 1); break;
		default: break;
	}
	if (a->z != Z_CAMPO && a->z != Z_SUGG)
		g_fuoco = a->z == Z_CERCA ? g_fuoco : false;
}

} // namespace

// --- Interfaccia per gli altri moduli ------------------------------------------------------------------------------

void catalogo_pacchetto(uint16_t tipo, const char* d, int n)
{
	switch (tipo) {
		case ZC_CAT_APRI: {
			g_aperto = true;
			g_ridotto = false;
			if (n >= 1)
				g_scheda = d[0] == 1 ? 1 : 0;
			std::string t = n > 1 ? std::string(d + 1, strnlen(d + 1, n - 1)) : std::string();
			if (!t.empty()) { // il server cerca subito: qui solo il testo e gli id (per cambiare scheda)
				g_testo = t;
				g_cercato.clear();
				for (auto* o : oggetti_cerca(t.c_str(), 200))
					g_cercato.push_back(o->id);
				g_cercato_nome = "\"" + t + "\"";
				g_attesa = true;
			}
			g_cursore = g_testo.size();
			g_fuoco = true;
			g_sugg_testo = g_testo; // niente suggerimenti finche' non si scrive
			g_sugg_aperti = false;
			oggetti_pronti();
			pnt_log("catalogo: aperto dal server");
			break;
		}
		case ZC_CAT_RISULTATI: {
			if (n < 8)
				return;
			g_attesa = false;
			g_scheda_risultati = d[0] == 1 ? 1 : 0;
			uint16_t p, pp, tot;
			memcpy(&p, d + 1, 2);
			memcpy(&pp, d + 3, 2);
			memcpy(&tot, d + 5, 2);
			uint8_t quante = static_cast<uint8_t>(d[7]);
			if (n < 8 + quante * static_cast<int>(sizeof(Riga)))
				return;
			g_pagina = p;
			g_pagine = pp;
			g_totale = tot;
			g_righe.resize(quante);
			if (quante > 0)
				memcpy(g_righe.data(), d + 8, quante * sizeof(Riga));
			for (auto& r : g_righe)
				if (g_scheda_risultati == 0 && r.abituale > 0)
					g_abituali[r.nameid] = r.abituale;
			if (g_stato == "Searching...")
				g_stato.clear();
			break;
		}
		case ZC_CAT_CONTE: {
			if (n < 2)
				return;
			uint8_t scheda = static_cast<uint8_t>(d[0]), quante = static_cast<uint8_t>(d[1]);
			if (n < 2 + 10 * quante)
				return;
			DWORD ora = GetTickCount();
			for (int k = 0; k < quante; ++k) {
				uint32_t id, pezzi;
				uint16_t negozi;
				memcpy(&id, d + 2 + 10 * k, 4);
				memcpy(&negozi, d + 6 + 10 * k, 2);
				memcpy(&pezzi, d + 8 + 10 * k, 4);
				Conta& c = g_conte[(static_cast<uint64_t>(scheda) << 32) | id];
				c.negozi = negozi;
				c.pezzi = pezzi;
				c.quando = ora;
			}
			break;
		}
		case ZC_CAT_AVVISO: {
			std::string t(d, strnlen(d, n));
			g_attesa = false;
			stato(t, C_ARANCIO);
			break;
		}
	}
}

bool catalogo_sopra(int x, int y)
{
	if (!g_aperto)
		return false;
	if (g_trascina || g_ridimensiona)
		return true;
	return area_in(x, y) != nullptr;
}

void catalogo_disegna(HDC dc)
{
	if (!g_aperto)
		return;
	if (g_fuoco && GetTickCount() - g_ultima_battuta > 250)
		aggiorna_suggerimenti();
	disegna_finestra(dc);
}

bool catalogo_mouse(UINT msg, int x, int y, WPARAM wp)
{
	if (!g_aperto)
		return false;
	if (msg == WM_MOUSEMOVE) {
		g_hover_x = x;
		g_hover_y = y;
		float s = S();
		if (g_trascina) {
			g_x = g_presa_fx + (x - g_presa_x) / s;
			g_y = g_presa_fy + (y - g_presa_y) / s;
		} else if (g_ridimensiona) {
			g_w = std::max(860.0f, g_presa_w + (x - g_presa_x) / s);
			g_h = std::max(470.0f, g_presa_h + (y - g_presa_y) / s);
		}
		return false;
	}
	if (msg == WM_LBUTTONUP && (g_trascina || g_ridimensiona)) {
		g_trascina = g_ridimensiona = false;
		return true;
	}
	const Area* a = area_in(x, y);
	if (a == nullptr)
		return false;
	if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
		if (a->z == Z_TITOLO || a->z == Z_BARRA) {
			g_trascina = true;
		} else if (a->z == Z_ANGOLO) {
			g_ridimensiona = true;
		} else {
			clic(a);
		}
		g_presa_x = x;
		g_presa_y = y;
		g_presa_fx = g_x;
		g_presa_fy = g_y;
		g_presa_w = g_w;
		g_presa_h = g_h;
		if (a->z != Z_CAMPO && a->z != Z_SUGG && a->z != Z_CERCA && a->z != Z_TITOLO && a->z != Z_BARRA)
			g_fuoco = false;
	} else if (msg == WM_MOUSEWHEEL && !g_ridotto) {
		short giri = static_cast<short>(HIWORD(wp));
		if (g_sugg_aperti && !g_sugg.empty()) {
			int n = static_cast<int>(g_sugg.size());
			g_sugg_sel = std::min(n - 1, std::max(0, g_sugg_sel + (giri < 0 ? 1 : -1)));
		} else {
			pagina(g_pagina + (giri < 0 ? 1 : -1));
		}
	}
	return true; // sopra la finestra: niente al gioco
}

void catalogo_clic_fuori(UINT msg)
{
	if (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN) {
		g_fuoco = false;
		g_sugg_aperti = false;
	}
}

bool catalogo_tasto(UINT msg, WPARAM wp, LPARAM)
{
	if (!g_aperto || g_ridotto || !g_fuoco)
		return false;
	if (msg == WM_KEYUP)
		return true;
	if (msg == WM_KEYDOWN) {
		bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
		switch (wp) {
			case VK_RETURN: cerca_testo(); break;
			case VK_ESCAPE:
				if (g_sugg_aperti)
					g_sugg_aperti = false;
				else
					chiudi();
				break;
			case VK_BACK:
				if (ctrl) {
					g_testo.erase(0, g_cursore);
					g_cursore = 0;
				} else if (g_cursore > 0) {
					g_testo.erase(g_cursore - 1, 1);
					--g_cursore;
				}
				g_ultima_battuta = GetTickCount();
				break;
			case VK_DELETE:
				if (g_cursore < g_testo.size())
					g_testo.erase(g_cursore, 1);
				g_ultima_battuta = GetTickCount();
				break;
			case VK_LEFT: if (g_cursore > 0) --g_cursore; break;
			case VK_RIGHT: if (g_cursore < g_testo.size()) ++g_cursore; break;
			case VK_HOME: g_cursore = 0; break;
			case VK_END: g_cursore = g_testo.size(); break;
			case VK_DOWN:
				if (!g_sugg.empty()) {
					g_sugg_aperti = true;
					g_sugg_sel = std::min(static_cast<int>(g_sugg.size()) - 1, g_sugg_sel + 1);
				}
				break;
			case VK_UP:
				if (g_sugg_aperti && g_sugg_sel >= 0)
					--g_sugg_sel;
				break;
			case VK_TAB: g_avanzata = !g_avanzata; break;
			default: break;
		}
		return true;
	}
	if (msg == WM_CHAR) {
		char c = static_cast<char>(wp);
		if (wp >= 32 && wp < 127 && g_testo.size() < 60) {
			g_testo.insert(g_cursore, 1, c);
			++g_cursore;
			g_ultima_battuta = GetTickCount();
			g_sugg_aperti = true;
		}
		return true;
	}
	return true; // IME e il resto: niente al gioco mentre si scrive qui
}

uint32_t catalogo_prezzo_abituale(uint32_t nameid)
{
	auto a = g_abituali.find(nameid);
	return a != g_abituali.end() ? a->second : 0;
}
