// Project NT: ricerca dei mostri nella scheda Loot di Project NT Settings (gruppo E2).
//
// Si scrive il nome (o l'id) di un mostro, si sceglie dalla tendina e sotto compare la sua scheda: livello, HP, razza,
// elemento, taglia, mappa e tutti i drop con la probabilita' vera (rate del server, come @mobinfo). Accanto a ogni
// oggetto: cosa gli succede adesso con le regole del giocatore, e i pulsanti Loot (lista Always loot) e Ignore (Never
// loot). Le due liste si escludono: Loot toglie l'oggetto da Never loot e viceversa; un secondo clic lo toglie.
//
// Leggero (richiesta di Simone): niente lavoro a ogni fotogramma se non un confronto di tempi a finestra aperta. La
// ricerca parte 300 ms dopo l'ultimo tasto (almeno 2 lettere, o un id), il server risponde con al massimo 8 mostri;
// i drop si chiedono una volta quando si sceglie il mostro. Server: src/custom/projectnt_loot_mostri.hpp.
// E' una voce di tipo Pezzo (disegnata qui, vedi impostazioni.cpp).
#include "projectnt.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

const uint16_t CZ_LOOT_CERCA = 30, CZ_LOOT_MOSTRO = 31; // = projectnt_dll.hpp
const uint16_t ZC_LOOT_MOSTRI = 30, ZC_LOOT_DROP = 31;
const DWORD ATTESA_MS = 300;
const char* SEMPRE = "pg_loot_sempre";
const char* MAI = "pg_loot_mai";
const char* TIPI[] = { "pg_loot_cura", "pg_loot_usabili", "pg_loot_etc", "pg_loot_armature", "pg_loot_armi", "pg_loot_carte", "pg_loot_munizioni" };
const char* RAZZE[] = { "Formless", "Undead", "Brute", "Plant", "Insect", "Fish", "Demon", "Demi-Human", "Angel", "Dragon", "Human", "Doram" };
const char* ELEMENTI[] = { "Neutral", "Water", "Earth", "Fire", "Wind", "Poison", "Holy", "Shadow", "Ghost", "Undead" };
const char* TAGLIE[] = { "Small", "Medium", "Large" };

// Valori delle zone cliccabili (pnt_pezzo_area)
const int A_CAMPO = 1, A_CHIUDI = 2, A_TENDINA = 3, A_TROVATO = 100, A_LOOT = 1000; // A_LOOT + 2*i = Loot, +1 = Ignore

struct Trovato {
	uint32_t id = 0;
	int lv = 0;
	std::string nome, mappa;
};
struct Drop {
	uint32_t id = 0;
	int prob = 0, per_loot = 0; // centesimi di %
	int cat = 255;
	bool mvp = false;
};
struct Mostro {
	bool c = false;
	uint32_t id = 0;
	int lv = 0, razza = 0, ele = 0, elv = 0, taglia = 0, boss = 0;
	uint32_t hp = 0;
	std::string nome, mappa, sprite;
	std::vector<Drop> drop;
	const PntIcona* img = nullptr; // primo fotogramma dello sprite (nullptr = niente)
};

std::string g_testo, g_cercato;
DWORD g_ultimo_tasto = 0;
bool g_da_cercare = false;
bool g_mostra_lista = false;
bool g_attesa_risposta = false;
std::vector<Trovato> g_trovati;
int g_scelta = -1;
Mostro g_m;
RECT g_campo_r = {}; // campo di ricerca all'ultimo disegno (la tendina gli sta sotto)
bool g_attesa_drop = false;

// --- Immagine del mostro: primo fotogramma dello sprite (di solito fermo, girato verso di noi) ---------------------
// Si legge e si decodifica UNA volta quando si sceglie il mostro (file .spr dai GRF, come il gioco), poi resta in
// memoria: disegnarla costa come un'icona. Formato SPR: "SP", versione, immagini a tavolozza (RLE degli zeri dalla 2.1)
// e immagini RGBA; tavolozza di 256 colori negli ultimi 1024 byte; il colore 0 e' trasparente.
const char CARTELLA_SPRITE[] = "data\\sprite\\\xb8\xf3\xbd\xba\xc5\xcd\\"; // data, sprite, "mostri" in coreano (come CARTELLA_ICONE)

uint16_t u16(const uint8_t* p)
{
	return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

bool decodifica_spr(const std::vector<uint8_t>& f, PntIcona& out)
{
	size_t n = f.size();
	const uint8_t* d = f.data();
	if (n < 8 || d[0] != 'S' || d[1] != 'P')
		return false;
	int ver = (d[3] << 8) | d[2];
	int npal = u16(d + 4), nrgba = 0;
	size_t pos = 6;
	if (ver >= 0x200) {
		nrgba = u16(d + 6);
		pos = 8;
	}
	if (npal > 0) {
		if (ver < 0x101 || n < pos + 4 + 1024)
			return false;
		const uint8_t* pal = d + n - 1024;
		int w = u16(d + pos), h = u16(d + pos + 2);
		pos += 4;
		if (w <= 0 || h <= 0 || w > 1024 || h > 1024)
			return false;
		std::vector<uint8_t> idx(static_cast<size_t>(w) * h, 0);
		if (ver >= 0x201) {
			if (pos + 2 > n)
				return false;
			size_t len = u16(d + pos), fine = pos + 2 + len, k = 0;
			pos += 2;
			if (fine > n - 1024)
				return false;
			while (pos < fine && k < idx.size()) {
				uint8_t b = d[pos++];
				if (b == 0) {
					size_t c = pos < fine ? d[pos++] : 1;
					k += c == 0 ? 1 : c; // zeri (gia' a 0)
				} else
					idx[k++] = b;
			}
		} else {
			if (pos + idx.size() > n - 1024)
				return false;
			memcpy(idx.data(), d + pos, idx.size());
		}
		out.w = w;
		out.h = h;
		out.pixel.resize(idx.size());
		for (size_t i = 0; i < idx.size(); ++i) {
			const uint8_t* c = pal + idx[i] * 4;
			out.pixel[i] = idx[i] == 0 ? 0u : 0xFF000000u | (c[0] << 16) | (c[1] << 8) | c[2];
		}
		return true;
	}
	if (nrgba > 0 && pos + 4 <= n) { // solo immagini RGBA (ABGR, righe dal basso)
		int w = u16(d + pos), h = u16(d + pos + 2);
		pos += 4;
		if (w <= 0 || h <= 0 || w > 1024 || h > 1024 || pos + static_cast<size_t>(w) * h * 4 > n)
			return false;
		out.w = w;
		out.h = h;
		out.pixel.resize(static_cast<size_t>(w) * h);
		for (int y = 0; y < h; ++y)
			for (int x = 0; x < w; ++x) {
				const uint8_t* p = d + pos + (static_cast<size_t>(h - 1 - y) * w + x) * 4;
				uint32_t a = p[0], b = p[1] * a / 255, g = p[2] * a / 255, r = p[3] * a / 255;
				out.pixel[static_cast<size_t>(y) * w + x] = (a << 24) | (r << 16) | (g << 8) | b;
			}
		return true;
	}
	return false;
}

const PntIcona* immagine(const std::string& sprite)
{
	static std::unordered_map<std::string, PntIcona> cache;
	if (sprite.empty())
		return nullptr;
	auto it = cache.find(sprite);
	if (it != cache.end())
		return it->second.w > 0 ? &it->second : nullptr;
	if (cache.size() >= 64) // poche decine di mostri guardati: si ricomincia
		cache.clear();
	PntIcona img;
	std::vector<uint8_t> f;
	if (!pnt_leggi_file((std::string(CARTELLA_SPRITE) + sprite + ".spr").c_str(), f) || !decodifica_spr(f, img)) {
		pnt_log("loot_mostri: sprite %s non letto", sprite.c_str());
		img = PntIcona();
	}
	auto& posto = cache[sprite];
	posto = std::move(img);
	return posto.w > 0 ? &posto : nullptr;
}

std::string testo_pulito()
{
	std::string t = g_testo;
	while (!t.empty() && t.back() == ' ')
		t.pop_back();
	return t;
}

bool e_numero(const std::string& t)
{
	return !t.empty() && std::all_of(t.begin(), t.end(), [](char c) { return c >= '0' && c <= '9'; });
}

void testo_cambiato()
{
	g_ultimo_tasto = GetTickCount();
	g_da_cercare = true;
	g_mostra_lista = true;
	g_scelta = -1;
}

void scegli(size_t k)
{
	if (k >= g_trovati.size())
		return;
	uint32_t id = g_trovati[k].id;
	g_testo = g_trovati[k].nome;
	g_cercato = testo_pulito();
	g_da_cercare = false;
	g_mostra_lista = false;
	g_scelta = -1;
	if (pnt_manda(CZ_LOOT_MOSTRO, &id, 4)) {
		g_attesa_drop = true;
		g_m = Mostro();
		g_m.c = true;
		g_m.id = id;
		g_m.nome = g_trovati[k].nome;
	}
}

bool in_lista(const char* chiave, const std::string& id)
{
	const std::vector<std::string>& l = pnt_lista(chiave);
	return std::find(l.begin(), l.end(), id) != l.end();
}

// Loot (sempre = true) o Ignore: le due liste si escludono; se c'e' gia', si toglie
void scambia(uint32_t oggetto_id, bool sempre)
{
	std::string id = std::to_string(oggetto_id);
	const char* questa = sempre ? SEMPRE : MAI;
	const char* altra = sempre ? MAI : SEMPRE;
	if (in_lista(questa, id)) {
		pnt_lista_cambia(questa, 2, id);
		return;
	}
	if (in_lista(altra, id))
		pnt_lista_cambia(altra, 2, id);
	pnt_lista_cambia(questa, 1, id);
}

std::string percento(int centesimi)
{
	char b[32];
	snprintf(b, sizeof(b), "%.2f", centesimi / 100.0);
	std::string t = b;
	while (t.back() == '0')
		t.pop_back();
	if (t.back() == '.')
		t.pop_back();
	return t + "%";
}

// Cosa succede adesso a questo drop con le regole del giocatore (stesso ordine del server)
const char* destino(const Drop& d, PntColore& colore)
{
	std::string id = std::to_string(d.id);
	if (in_lista(MAI, id)) {
		colore = PntColore::Rosso;
		return "Ground (never loot)";
	}
	colore = PntColore::Verde;
	if (in_lista(SEMPRE, id))
		return "Looted (always loot)";
	if (d.cat >= 0 && d.cat < 7 && pnt_impostazione(TIPI[d.cat]) != 0)
		return "Looted (type)";
	if (pnt_impostazione("pg_loot") != 0 && d.per_loot <= pnt_impostazione("pg_loot_soglia"))
		return "Looted (drop chance)";
	colore = PntColore::Debole;
	return "Ground";
}

int disegna(HDC dc, int x0, int x1, int y, bool fuoco)
{
	if (!pnt_impostazioni_server()) {
		RECT t = { x0, y, x1, y + pnt_s(24) };
		pnt_scrivi(dc, t, "Enter the game to search monsters.", tema_colore(PntColore::Debole), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
		return t.bottom;
	}
	RECT campo = { x0, y, x0 + std::min(pnt_s(300), (x1 - x0) / 2), y + pnt_s(28) };
	pnt_campo_testo(dc, campo, g_testo, "Monster name or ID", fuoco, true);
	pnt_pezzo_area(campo, A_CAMPO);
	g_campo_r = campo;
	int fondo = campo.bottom;

	if (!g_m.c)
		return fondo;

	// Scheda del mostro
	int lato = g_m.img != nullptr ? pnt_s(96) : 0; // riquadro dell'immagine a sinistra
	RECT testa = { x0, fondo + pnt_s(8), x1, fondo + pnt_s(8) + std::max(pnt_s(48), lato + pnt_s(8)) };
	pnt_riempi(dc, testa, tema_colore(PntColore::Pannello));
	pnt_bordo(dc, testa, tema_colore(PntColore::Bordo));
	RECT chiudi = { testa.right - pnt_s(28), testa.top + pnt_s(4), testa.right - pnt_s(6), testa.top + pnt_s(26) };
	pnt_scrivi(dc, chiudi, "x", tema_colore(PntColore::Rosso), pnt_font(pnt_pezzo_sopra(A_CHIUDI) ? 15 : 13, true), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	pnt_pezzo_area(chiudi, A_CHIUDI);
	if (g_m.img != nullptr) {
		const PntIcona* im = g_m.img;
		float f = std::min(std::min(static_cast<float>(lato) / im->w, static_cast<float>(lato) / im->h), 2.0f * pnt_scala());
		int w = std::max(1, static_cast<int>(im->w * f)), h = std::max(1, static_cast<int>(im->h * f));
		int ix = testa.left + pnt_s(4), iy = testa.top + pnt_s(4);
		pnt_disegna_pezzo(dc, ix + (lato - w) / 2, iy + (lato - h) / 2, w, h, im);
	}
	int tx = testa.left + pnt_s(10) + (lato > 0 ? lato + pnt_s(4) : 0);
	int ty = (testa.top + testa.bottom) / 2 - pnt_s(22);
	if (lato == 0)
		ty = testa.top + pnt_s(4);
	RECT r1 = { tx, ty, chiudi.left - pnt_s(6), ty + pnt_s(20) };
	std::string titolo = g_m.nome + (g_m.lv > 0 ? "   Lv " + std::to_string(g_m.lv) : "");
	pnt_scrivi(dc, r1, titolo.c_str(), tema_colore(PntColore::Testo), pnt_font(14, true), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
	RECT r2 = { r1.left, r1.bottom, testa.right - pnt_s(10), r1.bottom + pnt_s(20) };
	if (g_attesa_drop) {
		pnt_scrivi(dc, r2, "Loading...", tema_colore(PntColore::Debole), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
		return testa.bottom;
	}
	char hp[32];
	pnt_numero(hp, sizeof(hp), g_m.hp);
	std::string info = std::string("HP ") + hp;
	if (g_m.razza >= 0 && g_m.razza < 12)
		info += std::string("  \xB7  ") + RAZZE[g_m.razza];
	if (g_m.ele >= 0 && g_m.ele < 10)
		info += std::string("  \xB7  ") + ELEMENTI[g_m.ele] + " " + std::to_string(g_m.elv);
	if (g_m.taglia >= 0 && g_m.taglia < 3)
		info += std::string("  \xB7  ") + TAGLIE[g_m.taglia];
	if (g_m.boss == 2)
		info += "  \xB7  MVP";
	else if (g_m.boss == 1)
		info += "  \xB7  Boss";
	info += std::string("  \xB7  ") + (g_m.mappa.empty() ? "summoned by other monsters" : g_m.mappa);
	pnt_scrivi(dc, r2, info.c_str(), tema_colore(PntColore::Debole), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
	fondo = testa.bottom;

	if (g_m.drop.empty()) {
		RECT r = { x0 + pnt_s(10), fondo, x1, fondo + pnt_s(26) };
		pnt_scrivi(dc, r, "This monster has no drops.", tema_spento(), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
		return r.bottom;
	}
	int hr = pnt_s(28);
	int wb = pnt_s(64);
	for (size_t i = 0; i < g_m.drop.size(); ++i) {
		const Drop& d = g_m.drop[i];
		RECT rr = { x0, fondo + static_cast<int>(i) * hr, x1, fondo + static_cast<int>(i + 1) * hr };
		tema_riga(dc, rr, static_cast<int>(i), false);
		int x = rr.left + pnt_s(8);
		if (const PntIcona* ic = oggetto_icona(d.id))
			pnt_disegna_icona(dc, x, rr.top + (hr - pnt_s(22)) / 2, pnt_s(22), ic);
		x += pnt_s(30);
		RECT ign = { rr.right - pnt_s(6) - wb, rr.top + pnt_s(3), rr.right - pnt_s(6), rr.bottom - pnt_s(3) };
		RECT lot = { ign.left - pnt_s(6) - wb, ign.top, ign.left - pnt_s(6), ign.bottom };
		RECT dest = { lot.left - pnt_s(150), rr.top, lot.left - pnt_s(10), rr.bottom };
		RECT prob = { dest.left - pnt_s(70), rr.top, dest.left - pnt_s(8), rr.bottom };
		RECT nome = { x, rr.top, prob.left - pnt_s(8), rr.bottom };
		const PntOggetto* o = oggetto(d.id);
		std::string n = o != nullptr ? o->nome : "Item " + std::to_string(d.id);
		pnt_scrivi(dc, nome, n.c_str(), tema_colore(PntColore::Testo), pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		pnt_scrivi(dc, prob, percento(d.prob).c_str(), tema_colore(PntColore::Testo), pnt_font(13, true), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
		if (d.mvp) {
			RECT m = { dest.left, rr.top, ign.right, rr.bottom };
			pnt_scrivi(dc, m, "MVP reward (always in your inventory)", tema_colore(PntColore::Accento), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
			continue;
		}
		PntColore c;
		const char* cosa = destino(d, c);
		pnt_scrivi(dc, dest, cosa, tema_colore(c), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		std::string id = std::to_string(d.id);
		bool sempre = in_lista(SEMPRE, id), mai = in_lista(MAI, id);
		int vl = A_LOOT + 2 * static_cast<int>(i), vi = vl + 1;
		tema_bottone(dc, lot, "Loot", sempre ? (pnt_pezzo_sopra(vl) ? PntStato::AccesoSopra : PntStato::Acceso) : pnt_pezzo_sopra(vl) ? PntStato::Sopra : PntStato::Normale, sempre);
		tema_bottone(dc, ign, "Ignore", mai ? (pnt_pezzo_sopra(vi) ? PntStato::AccesoSopra : PntStato::Acceso) : pnt_pezzo_sopra(vi) ? PntStato::Sopra : PntStato::Normale, mai);
		pnt_pezzo_area(lot, vl);
		pnt_pezzo_area(ign, vi);
	}
	return fondo + static_cast<int>(g_m.drop.size()) * hr;
}

// Tendina dei mostri trovati: sopra a tutto (pezzo_sopra), cosi' non allunga la pagina. Sotto il campo, o sopra se in
// fondo alla finestra non ci sta. Solo se il campo si vede nella pagina.
void sopra(HDC dc, const RECT& pagina, const RECT& finestra)
{
	RECT vis;
	if (!pnt_impostazioni_server() || !IntersectRect(&vis, &g_campo_r, &pagina))
		return;
	std::string t = testo_pulito();
	if (!g_mostra_lista || t.empty())
		return;
	int hr = pnt_s(26);
	int w = std::max<int>(g_campo_r.right - g_campo_r.left, pnt_s(460));
	int righe = static_cast<int>(g_trovati.size());
	bool nessuno = righe == 0 && !g_da_cercare && !g_attesa_risposta && t == g_cercato && (t.size() >= 2 || e_numero(t));
	if (righe == 0 && !nessuno)
		return;
	RECT box = { g_campo_r.left, g_campo_r.bottom + pnt_s(2), g_campo_r.left + w, g_campo_r.bottom + pnt_s(2) + std::max(righe, 1) * hr + pnt_s(4) };
	if (box.bottom > finestra.bottom - pnt_s(4))
		OffsetRect(&box, 0, g_campo_r.top - pnt_s(2) - box.bottom);
	tema_tendina(dc, box);
	pnt_pezzo_area(box, A_TENDINA);
	if (nessuno) {
		RECT r = { box.left + pnt_s(8), box.top + pnt_s(2), box.right - pnt_s(8), box.top + pnt_s(2) + hr };
		pnt_scrivi(dc, r, "No monster found (only monsters that spawn on a map).", tema_spento(), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
		return;
	}
	for (size_t k = 0; k < g_trovati.size(); ++k) {
		const Trovato& m = g_trovati[k];
		RECT rr = { box.left + 1, box.top + pnt_s(2) + static_cast<int>(k) * hr, box.right - 1, box.top + pnt_s(2) + static_cast<int>(k + 1) * hr };
		int val = A_TROVATO + static_cast<int>(k);
		tema_riga(dc, rr, static_cast<int>(k), static_cast<int>(k) == g_scelta || pnt_pezzo_sopra(val));
		RECT rm = { rr.right - pnt_s(150), rr.top, rr.right - pnt_s(8), rr.bottom };
		RECT rl = { rm.left - pnt_s(56), rr.top, rm.left - pnt_s(6), rr.bottom };
		RECT rn = { rr.left + pnt_s(8), rr.top, rl.left - pnt_s(6), rr.bottom };
		pnt_scrivi(dc, rn, m.nome.c_str(), tema_colore(PntColore::Testo), pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		std::string lv = "Lv " + std::to_string(m.lv);
		pnt_scrivi(dc, rl, lv.c_str(), tema_colore(PntColore::Debole), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
		pnt_scrivi(dc, rm, m.mappa.empty() ? "summoned" : m.mappa.c_str(), tema_colore(PntColore::Debole), pnt_font(12, false),
		           DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		pnt_pezzo_area(rr, val);
	}
}

bool clic(int valore)
{
	if (valore == A_CAMPO) {
		g_mostra_lista = true;
		return true;
	}
	if (valore == A_TENDINA)
		return true; // bordo della tendina: si resta nel campo
	if (valore == A_CHIUDI) {
		g_m = Mostro();
		g_attesa_drop = false;
		return false;
	}
	if (valore >= A_TROVATO && valore < A_TROVATO + 50) {
		scegli(static_cast<size_t>(valore - A_TROVATO));
		return false;
	}
	if (valore >= A_LOOT) {
		size_t i = static_cast<size_t>((valore - A_LOOT) / 2);
		if (i < g_m.drop.size() && !g_m.drop[i].mvp)
			scambia(g_m.drop[i].id, (valore - A_LOOT) % 2 == 0);
		return false;
	}
	return false;
}

bool tasto(UINT msg, WPARAM wp)
{
	if (msg == WM_KEYDOWN) {
		if (wp == VK_BACK && !g_testo.empty()) {
			g_testo.pop_back();
			testo_cambiato();
		} else if (wp == VK_DOWN && !g_trovati.empty()) {
			g_mostra_lista = true;
			g_scelta = std::min(g_scelta + 1, static_cast<int>(g_trovati.size()) - 1);
		} else if (wp == VK_UP && !g_trovati.empty()) {
			g_scelta = std::max(g_scelta - 1, -1);
		} else if (wp == VK_RETURN) {
			if (!g_trovati.empty() && !g_da_cercare)
				scegli(g_scelta >= 0 ? static_cast<size_t>(g_scelta) : 0);
		} else if (wp == VK_ESCAPE) {
			if (g_testo.empty())
				return false; // lascia il campo
			g_testo.clear();
			g_trovati.clear();
			g_cercato.clear();
			g_da_cercare = false;
			g_scelta = -1;
		}
	} else if (msg == WM_CHAR && wp >= 32 && wp < 127 && g_testo.size() < 23) {
		g_testo += static_cast<char>(wp);
		testo_cambiato();
	}
	return true;
}

void fotogramma()
{
	if (!g_da_cercare || GetTickCount() - g_ultimo_tasto < ATTESA_MS)
		return;
	g_da_cercare = false;
	std::string t = testo_pulito();
	if (t == g_cercato && !g_attesa_risposta)
		return;
	if (t.size() < 2 && !e_numero(t)) {
		g_trovati.clear();
		g_cercato = t;
		pnt_ridisegna();
		return;
	}
	char dati[24] = {};
	memcpy(dati, t.c_str(), std::min<size_t>(t.size(), 23));
	if (pnt_manda(CZ_LOOT_CERCA, dati, sizeof(dati))) {
		g_cercato = t;
		g_attesa_risposta = true;
	}
}

std::string leggi_testo(const char* d, size_t n)
{
	return std::string(d, strnlen(d, n));
}

} // namespace

void loot_mostri_pacchetto(uint16_t tipo, const char* d, int n)
{
	if (tipo == ZC_LOOT_MOSTRI) {
		g_attesa_risposta = false;
		if (n < 1)
			return;
		int k = static_cast<unsigned char>(d[0]);
		if (n < 1 + k * 46)
			return;
		g_trovati.clear();
		for (int i = 0; i < k; ++i) {
			const char* p = d + 1 + i * 46;
			Trovato t;
			memcpy(&t.id, p, 4);
			uint16_t lv;
			memcpy(&lv, p + 4, 2);
			t.lv = lv;
			t.nome = leggi_testo(p + 6, 24);
			t.mappa = leggi_testo(p + 30, 16);
			g_trovati.push_back(t);
		}
		g_scelta = -1;
	} else if (tipo == ZC_LOOT_DROP) {
		if (n < 56)
			return;
		Mostro m;
		m.c = true;
		uint16_t lv;
		memcpy(&m.id, d, 4);
		memcpy(&lv, d + 4, 2);
		memcpy(&m.hp, d + 6, 4);
		m.lv = lv;
		m.razza = static_cast<unsigned char>(d[10]);
		m.ele = static_cast<unsigned char>(d[11]);
		m.elv = static_cast<unsigned char>(d[12]);
		m.taglia = static_cast<unsigned char>(d[13]);
		m.boss = static_cast<unsigned char>(d[14]);
		m.nome = leggi_testo(d + 15, 24);
		m.mappa = leggi_testo(d + 39, 16);
		int k = static_cast<unsigned char>(d[55]);
		if (n < 56 + k * 10)
			return;
		for (int i = 0; i < k; ++i) {
			const char* p = d + 56 + i * 10;
			Drop x;
			uint16_t a, b;
			memcpy(&x.id, p, 4);
			memcpy(&a, p + 4, 2);
			memcpy(&b, p + 6, 2);
			x.prob = a;
			x.per_loot = b;
			x.cat = static_cast<unsigned char>(p[8]);
			x.mvp = p[9] != 0;
			m.drop.push_back(x);
		}
		if (n >= 56 + k * 10 + 24) {
			m.sprite = leggi_testo(d + 56 + k * 10, 24);
			m.img = immagine(m.sprite);
		}
		if (g_m.c && g_m.id != m.id)
			return; // risposta per un mostro gia' cambiato
		g_m = m;
		g_attesa_drop = false;
	}
	pnt_ridisegna();
}

void voci_loot_mostri_avvio()
{
	PntVoce v;
	v.scheda = "Auto Loot";
	v.gruppo = "Monster drops";
	v.chiave = "loot_mostri";
	v.titolo = "Find a monster";
	v.aiuto = "See what it drops and choose Loot or Ignore for each item (this character).";
	v.tipo = PntVoceTipo::Pezzo;
	v.dove = PntSalva::PC; // non salva niente
	v.pezzo_disegna = disegna;
	v.pezzo_clic = clic;
	v.pezzo_tasto = tasto;
	v.pezzo_fotogramma = fotogramma;
	v.pezzo_sopra = sopra;
	pnt_voce(v);
}
