// Project NT: voci della scheda "Beams" di Project NT Settings (gruppo F, tools/projectnt/client/impostazioni_piano.md).
//
// Tutto il lavoro lo fa il server (src/custom/projectnt_beam.hpp): decide il beam di ogni drop per ogni giocatore che
// guarda. Qui ci sono le voci (account; chiavi e predefiniti UGUALI a quelli del server) e la lista personale "My items"
// (max 100 oggetti, ognuno col suo colore), una voce di tipo Pezzo disegnata qui: il colore per oggetto non sta in una
// Lista normale, quindi la lista viaggia con pacchetti suoi (CZ_BEAM 40 -> ZC_BEAM 40, sempre la lista intera).
// Colori: 0 Off, 1 Blue, 2 Yellow, 3 Purple, 4 Green, 5 Red (i beam del client 2022).
#include "projectnt.hpp"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace {

const uint16_t CZ_BEAM = 40, ZC_BEAM = 40; // = projectnt_dll.hpp
const int MASSIMO = 100;                   // = beam::LISTA_MAX
const char* NOMI[] = { "Off", "Blue", "Yellow", "Purple", "Green", "Red" };
const COLORREF TINTE[] = { 0, RGB(40, 110, 255), RGB(255, 215, 0), RGB(165, 70, 235), RGB(40, 200, 70), RGB(230, 40, 40) };
const int N_COLORI = 6;

// Zone cliccabili (pnt_pezzo_area)
const int A_CAMPO = 1, A_ADD = 2, A_SVUOTA = 3, A_TENDINA = 4, A_NUOVO = 10, A_SUGG = 100, A_RIGA = 1000; // A_RIGA + 10*i + colore, +9 = togli

struct Elemento {
	uint32_t id = 0;
	int colore = 0;
};

std::vector<Elemento> g_lista;
bool g_caricata = false;
DWORD g_chiesta = 0;
std::string g_testo;
std::vector<const PntOggetto*> g_sugg;
int g_scelta = -1;
bool g_mostra_sugg = false;
int g_nuovo = 4; // colore dei nuovi oggetti (Green: i predefiniti dei tipi usano gia' viola, rosso e giallo)
bool g_svuota_conferma = false;
std::string g_avviso;
DWORD g_avviso_fino = 0;
RECT g_campo_r = {};

bool manda(uint8_t azione, uint32_t id, int colore)
{
	char d[6];
	d[0] = static_cast<char>(azione);
	memcpy(d + 1, &id, 4);
	d[5] = static_cast<char>(colore);
	return pnt_manda(CZ_BEAM, d, sizeof(d));
}

void avviso(const std::string& t)
{
	g_avviso = t;
	g_avviso_fino = GetTickCount() + 4000;
}

int indice(uint32_t id)
{
	for (size_t i = 0; i < g_lista.size(); ++i)
		if (g_lista[i].id == id)
			return static_cast<int>(i);
	return -1;
}

std::string nome(uint32_t id)
{
	const PntOggetto* o = oggetto(id);
	return o != nullptr ? o->nome : "Item " + std::to_string(id);
}

void aggiorna_sugg()
{
	std::string t = g_testo;
	while (!t.empty() && t.back() == ' ')
		t.pop_back();
	g_sugg = t.empty() ? std::vector<const PntOggetto*>() : oggetti_cerca(t.c_str(), 8);
	g_scelta = -1;
	g_mostra_sugg = true;
}

// Mette (o ricolora) un oggetto; la lista vera la rimanda il server
void metti(uint32_t id, int colore)
{
	int i = indice(id);
	if (i < 0 && static_cast<int>(g_lista.size()) >= MASSIMO) {
		avviso("Your list is full (" + std::to_string(MASSIMO) + " items).");
		return;
	}
	if (!manda(1, id, colore))
		return;
	if (i >= 0)
		g_lista[i].colore = colore;
	else
		g_lista.push_back({ id, colore });
}

void aggiungi(const PntOggetto* o)
{
	if (o == nullptr)
		return;
	if (indice(o->id) >= 0)
		avviso(o->nome + " is already on your list.");
	else
		metti(o->id, g_nuovo);
	g_testo.clear();
	g_sugg.clear();
	g_mostra_sugg = false;
}

// Invio o Add: la riga scelta della tendina, un id, un nome esatto o l'unico trovato
void aggiungi_testo()
{
	if (g_scelta >= 0 && g_scelta < static_cast<int>(g_sugg.size())) {
		aggiungi(g_sugg[g_scelta]);
		return;
	}
	std::string t = g_testo;
	while (!t.empty() && t.back() == ' ')
		t.pop_back();
	if (t.empty())
		return;
	if (std::all_of(t.begin(), t.end(), [](char c) { return c >= '0' && c <= '9'; })) {
		uint32_t id = static_cast<uint32_t>(strtoul(t.c_str(), nullptr, 10));
		if (const PntOggetto* o = oggetto(id))
			aggiungi(o);
		else
			avviso("No item with ID " + t + ".");
		return;
	}
	std::vector<const PntOggetto*> v = oggetti_cerca(t.c_str(), 50);
	for (const PntOggetto* o : v)
		if (_stricmp(o->nome.c_str(), t.c_str()) == 0) {
			aggiungi(o);
			return;
		}
	if (v.size() == 1)
		aggiungi(v[0]);
	else
		avviso(v.empty() ? "No item found." : "More than one item: pick one from the list.");
}

// Selettore del colore: pillola "Off" + i cinque quadratini, poi il nome del colore scelto (nel suo colore).
// Disegnato da `x` verso destra; restituisce il bordo destro. Larghezza fissa (larghezza_colori), cosi' le righe
// della tabella restano in colonna.
const int Q = 18, SP = 6, NOME_W = 58; // misure a scala 1

int larghezza_colori(HDC dc)
{
	return tema_larghezza_chip(dc, "Off") + pnt_s(SP) + 5 * (pnt_s(Q) + pnt_s(SP)) + pnt_s(NOME_W);
}

int disegna_colori(HDC dc, int x, int top, int h, int scelto, int base, bool attiva)
{
	int w = tema_larghezza_chip(dc, "Off");
	RECT off = { x, top + (h - pnt_s(20)) / 2, x + w, top + (h - pnt_s(20)) / 2 + pnt_s(20) };
	tema_chip(dc, off, "Off", scelto == 0, pnt_pezzo_sopra(base), attiva);
	pnt_pezzo_area(off, base);
	x = off.right + pnt_s(SP);
	int q = pnt_s(Q);
	for (int c = 1; c < N_COLORI; ++c) {
		RECT r = { x, top + (h - q) / 2, x + q, top + (h - q) / 2 + q };
		tema_quadratino(dc, r, TINTE[c], c == scelto, pnt_pezzo_sopra(base + c));
		pnt_pezzo_area(r, base + c);
		x = r.right + pnt_s(SP);
	}
	RECT n = { x + pnt_s(2), top, x + pnt_s(NOME_W), top + h };
	COLORREF cn = !attiva || scelto <= 0 || scelto >= N_COLORI ? tema_spento() : TINTE[scelto];
	pnt_scrivi(dc, n, NOMI[scelto >= 0 && scelto < N_COLORI ? scelto : 0], cn, pnt_font(12, true), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
	return n.right;
}

void scrivi(HDC dc, const RECT& r, const char* t, COLORREF c, HFONT f, UINT allinea)
{
	pnt_scrivi(dc, r, t, c, f, allinea | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

int disegna(HDC dc, int x0, int x1, int y, bool fuoco)
{
	if (!pnt_impostazioni_server()) {
		RECT t = { x0, y, x1, y + pnt_s(24) };
		scrivi(dc, t, "Enter the game to edit your list.", tema_colore(PntColore::Debole), pnt_font(12, false), DT_LEFT);
		return t.bottom;
	}
	bool attiva = pnt_impostazione("beam_on") != 0;
	HFONT f12 = pnt_font(12, false), f12b = pnt_font(12, true);
	COLORREF debole = tema_colore(PntColore::Debole);

	// 1) Aggiungere: campo + Add; a destra il contatore
	RECT campo = { x0, y, x0 + std::min(pnt_s(320), (x1 - x0) / 2), y + pnt_s(28) };
	pnt_campo_testo(dc, campo, g_testo, "Type an item ID or name", fuoco, attiva);
	pnt_pezzo_area(campo, A_CAMPO);
	g_campo_r = campo;
	RECT add = { campo.right + pnt_s(6), campo.top, campo.right + pnt_s(72), campo.bottom };
	tema_bottone(dc, add, "Add", !attiva ? PntStato::Spento : pnt_pezzo_sopra(A_ADD) ? PntStato::Sopra : PntStato::Normale, false);
	pnt_pezzo_area(add, A_ADD);
	std::string conta = std::to_string(g_lista.size()) + " / " + std::to_string(MASSIMO) + " items";
	RECT rc = { add.right + pnt_s(8), campo.top, x1, campo.bottom };
	scrivi(dc, rc, conta.c_str(), debole, f12, DT_RIGHT);

	// 2) Colore con cui entrano i nuovi oggetti
	int ly = campo.bottom + pnt_s(8), lh = pnt_s(26);
	RECT et = { x0, ly, x0 + pnt_s(130), ly + lh };
	scrivi(dc, et, "New items get:", debole, f12, DT_LEFT);
	disegna_colori(dc, et.right, ly, lh, g_nuovo, A_NUOVO, attiva);
	int fondo = ly + lh;

	if (!g_avviso.empty() && GetTickCount() < g_avviso_fino) {
		RECT r = { x0, fondo + pnt_s(2), x1, fondo + pnt_s(22) };
		scrivi(dc, r, g_avviso.c_str(), tema_colore(PntColore::Arancio), f12, DT_LEFT);
		fondo = r.bottom;
	}

	// 3) Tabella: Item | ID | Beam colour | x
	int wc = larghezza_colori(dc);
	int xx = x1 - pnt_s(30);            // colonna della x
	int xc = xx - pnt_s(12) - wc;       // colonna dei colori
	int xid = xc - pnt_s(76);           // colonna dell'id
	int xn = x0 + pnt_s(38);            // nome (dopo l'icona)
	RECT th = { x0, fondo + pnt_s(10), x1, fondo + pnt_s(10) + pnt_s(24) };
	tema_intestazione(dc, th);
	scrivi(dc, { xn, th.top, xid - pnt_s(8), th.bottom }, "Item", debole, f12b, DT_LEFT);
	scrivi(dc, { xid, th.top, xc - pnt_s(16), th.bottom }, "ID", debole, f12b, DT_RIGHT);
	scrivi(dc, { xc, th.top, xx, th.bottom }, "Beam colour", debole, f12b, DT_LEFT);
	fondo = th.bottom;

	if (!g_caricata || g_lista.empty()) {
		RECT r = { x0, fondo, x1, fondo + pnt_s(34) };
		scrivi(dc, { xn, r.top, x1, r.bottom }, !g_caricata ? "Loading..." : "No items yet. Pick \"Off\" to remove the beam of an item.",
		       !g_caricata ? debole : tema_spento(), f12, DT_LEFT);
		pnt_bordo(dc, { x0, th.top, x1, r.bottom }, tema_colore(PntColore::Bordo));
		fondo = r.bottom;
	} else {
		int hr = pnt_s(30);
		for (size_t i = 0; i < g_lista.size(); ++i) {
			const Elemento& e = g_lista[i];
			RECT rr = { x0, fondo + static_cast<int>(i) * hr, x1, fondo + static_cast<int>(i + 1) * hr };
			tema_riga(dc, rr, static_cast<int>(i), false);
			int base = A_RIGA + 10 * static_cast<int>(i);
			if (const PntIcona* ic = oggetto_icona(e.id))
				pnt_disegna_icona(dc, x0 + pnt_s(8), rr.top + (hr - pnt_s(22)) / 2, pnt_s(22), ic);
			scrivi(dc, { xn, rr.top, xid - pnt_s(8), rr.bottom }, nome(e.id).c_str(),
			       attiva ? tema_colore(PntColore::Testo) : tema_spento(), pnt_font(13, false), DT_LEFT);
			std::string id = std::to_string(e.id);
			scrivi(dc, { xid, rr.top, xc - pnt_s(16), rr.bottom }, id.c_str(), debole, f12, DT_RIGHT);
			disegna_colori(dc, xc, rr.top, hr, e.colore, base, attiva);
			RECT x = { xx, rr.top, x1 - pnt_s(4), rr.bottom };
			scrivi(dc, x, "x", tema_colore(PntColore::Rosso), pnt_font(pnt_pezzo_sopra(base + 9) ? 15 : 13, true), DT_CENTER);
			pnt_pezzo_area(x, base + 9);
		}
		fondo += static_cast<int>(g_lista.size()) * hr;
		pnt_bordo(dc, { x0, th.top, x1, fondo }, tema_colore(PntColore::Bordo));
	}

	// 4) Clear all sotto la tabella, a destra (lontano da Add: due clic)
	if (g_caricata && !g_lista.empty()) {
		RECT svuota = { x1 - pnt_s(g_svuota_conferma ? 136.0f : 96.0f), fondo + pnt_s(8), x1, fondo + pnt_s(8) + pnt_s(26) };
		tema_bottone(dc, svuota, g_svuota_conferma ? "Sure? Click again" : "Clear all",
		             pnt_pezzo_sopra(A_SVUOTA) ? PntStato::Sopra : PntStato::Normale, g_svuota_conferma);
		pnt_pezzo_area(svuota, A_SVUOTA);
		fondo = svuota.bottom;
	}
	return fondo;
}

// Tendina dei suggerimenti sotto il campo (sopra a tutto, come nella scheda Loot)
void sopra(HDC dc, const RECT& pagina, const RECT& finestra)
{
	RECT vis;
	if (!pnt_impostazioni_server() || !g_mostra_sugg || g_sugg.empty() || !IntersectRect(&vis, &g_campo_r, &pagina))
		return;
	int hr = pnt_s(26);
	int w = std::max<int>(g_campo_r.right - g_campo_r.left, pnt_s(380));
	RECT box = { g_campo_r.left, g_campo_r.bottom + pnt_s(2), g_campo_r.left + w,
	             g_campo_r.bottom + pnt_s(2) + static_cast<int>(g_sugg.size()) * hr + pnt_s(4) };
	if (box.bottom > finestra.bottom - pnt_s(4))
		OffsetRect(&box, 0, g_campo_r.top - pnt_s(2) - box.bottom);
	tema_tendina(dc, box);
	pnt_pezzo_area(box, A_TENDINA);
	for (size_t k = 0; k < g_sugg.size(); ++k) {
		const PntOggetto* o = g_sugg[k];
		RECT rr = { box.left + 1, box.top + pnt_s(2) + static_cast<int>(k) * hr, box.right - 1, box.top + pnt_s(2) + static_cast<int>(k + 1) * hr };
		int val = A_SUGG + static_cast<int>(k);
		tema_riga(dc, rr, static_cast<int>(k), static_cast<int>(k) == g_scelta || pnt_pezzo_sopra(val));
		if (const PntIcona* ic = oggetto_icona(o->id))
			pnt_disegna_icona(dc, rr.left + pnt_s(6), rr.top + (hr - pnt_s(22)) / 2, pnt_s(22), ic);
		bool gia = indice(o->id) >= 0;
		RECT ri = { rr.right - pnt_s(110), rr.top, rr.right - pnt_s(8), rr.bottom };
		std::string id = gia ? "added" : std::to_string(o->id);
		pnt_scrivi(dc, ri, id.c_str(), gia ? tema_colore(PntColore::Verde) : tema_colore(PntColore::Debole), pnt_font(12, false), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
		RECT rn = { rr.left + pnt_s(34), rr.top, ri.left - pnt_s(6), rr.bottom };
		pnt_scrivi(dc, rn, o->nome.c_str(), tema_colore(PntColore::Testo), pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		pnt_pezzo_area(rr, val);
	}
}

bool clic(int valore)
{
	if (valore != A_SVUOTA)
		g_svuota_conferma = false;
	if (pnt_impostazione("beam_on") == 0 && valore != A_TENDINA)
		return false; // beam spenti: la lista si vede ma non si cambia
	if (valore == A_CAMPO) {
		g_mostra_sugg = true;
		return true;
	}
	if (valore == A_TENDINA)
		return true;
	if (valore == A_ADD) {
		aggiungi_testo();
		return true;
	}
	if (valore == A_SVUOTA) {
		if (g_svuota_conferma) {
			if (manda(3, 0, 0))
				g_lista.clear();
			g_svuota_conferma = false;
		} else
			g_svuota_conferma = true;
		return false;
	}
	if (valore >= A_NUOVO && valore < A_NUOVO + N_COLORI) {
		g_nuovo = valore - A_NUOVO;
		return false;
	}
	if (valore >= A_SUGG && valore < A_SUGG + 8) {
		size_t k = static_cast<size_t>(valore - A_SUGG);
		if (k < g_sugg.size())
			aggiungi(g_sugg[k]);
		return true;
	}
	if (valore >= A_RIGA) {
		size_t i = static_cast<size_t>((valore - A_RIGA) / 10);
		int c = (valore - A_RIGA) % 10;
		if (i >= g_lista.size())
			return false;
		uint32_t id = g_lista[i].id;
		if (c == 9) {
			if (manda(2, id, 0))
				g_lista.erase(g_lista.begin() + i);
		} else if (c < N_COLORI) {
			metti(id, c);
			g_nuovo = c; // il prossimo oggetto prende l'ultimo colore scelto
		}
	}
	return false;
}

bool tasto(UINT msg, WPARAM wp)
{
	if (msg == WM_KEYDOWN) {
		if (wp == VK_BACK && !g_testo.empty()) {
			g_testo.pop_back();
			aggiorna_sugg();
		} else if (wp == VK_DOWN && !g_sugg.empty()) {
			g_mostra_sugg = true;
			g_scelta = std::min(g_scelta + 1, static_cast<int>(g_sugg.size()) - 1);
		} else if (wp == VK_UP && !g_sugg.empty()) {
			g_scelta = std::max(g_scelta - 1, -1);
		} else if (wp == VK_RETURN) {
			aggiungi_testo();
		} else if (wp == VK_ESCAPE) {
			if (g_testo.empty())
				return false; // lascia il campo
			g_testo.clear();
			g_sugg.clear();
			g_scelta = -1;
		}
	} else if (msg == WM_CHAR && wp >= 32 && wp < 127 && g_testo.size() < 40) {
		g_testo += static_cast<char>(wp);
		aggiorna_sugg();
	}
	return true;
}

// A finestra aperta: chiede la lista finche' non arriva (ogni 2 s)
void fotogramma()
{
	if (g_caricata || !pnt_impostazioni_server())
		return;
	DWORD ora = GetTickCount();
	if (g_chiesta != 0 && ora - g_chiesta < 2000)
		return;
	if (manda(0, 0, 0))
		g_chiesta = ora == 0 ? 1 : ora;
}

} // namespace

// pacchetti.cpp: BENVENUTO (personaggio nuovo, magari un altro account): la lista si richiede
void beam_benvenuto()
{
	g_caricata = false;
	g_chiesta = 0;
	g_lista.clear();
}

// pacchetti.cpp: ZC_BEAM <n>.B (<nameid>.L <colore>.B) * n
void beam_pacchetto(uint16_t tipo, const char* d, int n)
{
	if (tipo != ZC_BEAM || n < 1)
		return;
	int k = static_cast<unsigned char>(d[0]);
	if (n < 1 + k * 5)
		return;
	g_lista.clear();
	for (int i = 0; i < k; ++i) {
		Elemento e;
		memcpy(&e.id, d + 1 + i * 5, 4);
		e.colore = static_cast<unsigned char>(d[5 + i * 5]);
		if (e.colore >= N_COLORI)
			e.colore = 0;
		g_lista.push_back(e);
	}
	g_caricata = true;
	pnt_ridisegna();
}

void voci_beam_avvio()
{
	PntVoce v;
	v.scheda = "Beams";
	v.dove = PntSalva::Account;

	v.gruppo = "Drop beams";
	v.chiave = "beam_on";
	v.titolo = "Show drop beams";
	v.aiuto = "Columns of light on items dropped by monsters. Off = no beams at all.";
	v.predefinito = 1;
	pnt_voce(v);

	// Per tipo: una Scelta di colori ciascuno (stessi predefiniti di projectnt_beam.hpp)
	const std::vector<std::string> COLORI(NOMI, NOMI + N_COLORI);
	v = PntVoce();
	v.scheda = "Beams";
	v.dove = PntSalva::Account;
	v.gruppo = "Beams by type";
	v.genitore = "beam_on";
	v.tipo = PntVoceTipo::Scelta;
	v.scelte = COLORI;

	v.chiave = "beam_rari";
	v.titolo = "Rare drops";
	v.aiuto = "Items with a low drop chance from the monster. Wins over the types below.";
	v.predefinito = 0;
	pnt_voce(v);

	PntVoce s = v;
	s.genitore = "beam_rari";
	s.chiave = "beam_rari_soglia";
	s.titolo = "Drop chance up to";
	s.aiuto = nullptr;
	s.tipo = PntVoceTipo::Cursore;
	s.scelte.clear();
	s.minimo = 1;   // 0.01%
	s.massimo = 500; // 5%
	s.predefinito = 10; // 0.10%, come l'annuncio dei drop rari (rare_drop_announce)
	s.decimali = 2;
	s.unita = "%";
	s.tacche = { 1, 2, 3, 5, 10, 15, 20, 30, 50, 75, 100, 150, 200, 300, 500 };
	pnt_voce(s);

	const struct { const char* chiave; const char* titolo; const char* aiuto; int predefinito; } TIPI[] = {
		{ "beam_monete", "Event coins", "Coins from our events.", 2 },
		{ "beam_costumi", "Costumes", nullptr, 0 },
		{ "beam_carte", "Cards", nullptr, 5 },
		{ "beam_armi", "Weapons", nullptr, 3 },
		{ "beam_armature", "Armor", "Shields, headgears, garments, shoes and accessories too.", 3 },
	};
	for (const auto& t : TIPI) {
		v.chiave = t.chiave;
		v.titolo = t.titolo;
		v.aiuto = t.aiuto;
		v.predefinito = t.predefinito;
		pnt_voce(v);
	}

	v = PntVoce();
	v.scheda = "Beams";
	v.gruppo = "My items";
	v.chiave = "beam_mia";
	v.titolo = "My beam list";
	v.aiuto = "Your colour for each item, over every rule above (Off = never a beam). Max 100, saved on your account.";
	v.tipo = PntVoceTipo::Pezzo;
	v.dove = PntSalva::PC; // la voce non salva niente: la lista e' sul server (CZ_BEAM)
	v.genitore = "beam_on";
	v.pezzo_disegna = disegna;
	v.pezzo_clic = clic;
	v.pezzo_tasto = tasto;
	v.pezzo_fotogramma = fotogramma;
	v.pezzo_sopra = sopra;
	pnt_voce(v);
}
