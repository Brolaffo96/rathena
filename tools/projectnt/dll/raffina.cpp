// Project NT: Refine. L'NPC apre la lista. Solo il server decide costi, percentuali ed esito.
#include "projectnt.hpp"
#include "../../../src/custom/projectnt_raffina_pacchetti.hpp"

#include <algorithm>
#include <cstring>
#include <numeric>

namespace {
namespace rete = projectnt::raffina::rete;
using C = PntColore;
using std::string;
using std::to_string;
constexpr int W = 548, H = 436, RIGHE = 6, DETTAGLI = 5;
constexpr int Y_CORPO = 30; // origine del contenuto nelle coordinate del disegno

enum Azione { Titolo, Riduci, Chiudi, Riga, Pagina, Livello, Copie, Dettaglio, Raffina, Indietro, AccettaCarte, Conferma, Ritorno, PaginaEsito };
constexpr int RIGHE_ESITO = 10;
struct Area {
	RECT r;
	Azione azione;
	int valore;
};

struct Finestra {
	std::vector<rete::Voce> righe;
	std::vector<int> ordine; // posizione a video -> indice originale del server
	rete::Richiesta scelta = {};
	rete::Riepilogo conto = {};
	rete::Richiesta scelta_conto = {};
	DWORD inizio_attesa = 0;
	rete::Esito risultato = {};
	std::vector<int> livelli; // indici dei soli tentativi a rischio
	int pagina_esito = 0;
	bool ritorno = false;
	std::vector<rete::Voce> aggiornate;
	std::vector<Area> aree;
	bool clic_sospesi = false;
	int x = -1, y = -1, dx = 0, dy = 0, mx = -1, my = -1;
	int pagina = 0, dettaglio = 0;
	unsigned fotogramma_fornace = 0;
	bool aperta = false, trascina = false, fuoco = true, conferma = false;
	bool con_carte = false, carte_accettate = false;
	bool attesa = false, aggiorna = false, inviata = false;
	bool ridotta = false;
	string esito;
} g;

uint32_t ultimo_oggetto = 0;

void ordina_inventario()
{
	g.ordine.resize(g.righe.size());
	std::iota(g.ordine.begin(), g.ordine.end(), 0);
	std::stable_sort(g.ordine.begin(), g.ordine.end(), [](int i, int j) {
		const auto& a = g.righe[i];
		const auto& b = g.righe[j];
		bool prima = a.id == ultimo_oggetto;
		if (prima != (b.id == ultimo_oggetto))
			return prima;
		return a.livello > b.livello;
	});
}

float scala()
{
	return std::min({ pnt_scala(), pnt_schermo_larghezza() / float(W + 8),
	                  (pnt_schermo_altezza() - PNT_ALTEZZA_TITOLO) / float(H - Y_CORPO + 8) });
}

RECT box(int x, int y, int w, int h)
{
	int cima = g.y + PNT_ALTEZZA_TITOLO;
	return { g.x + pnt_s(float(x)), cima + pnt_s(float(y - Y_CORPO)),
	         g.x + pnt_s(float(x + w)), cima + pnt_s(float(y + h - Y_CORPO)) };
}

void testo(HDC dc, RECT r, const string& s, C c = C::Testo, int px = 14, bool forte = false, UINT allinea = DT_LEFT)
{
	tema_testo(dc, r, s.c_str(), c, px, forte, allinea);
}

string nome(uint32_t id)
{
	const PntOggetto* o = oggetto(id);
	if (!o)
		return "#" + to_string(id);
	return o->slot > 0 ? o->nome + " [" + to_string(o->slot) + "]" : o->nome;
}

string etichetta(const rete::Voce& v)
{
	return "+" + to_string(v.livello) + " " + nome(v.id);
}

bool carte_inserite(const rete::Voce& v)
{
	// Come nel catalogo, il primo campo distingue i dati di creazione dalle carte inserite.
	if (v.carte[0] == 254 || v.carte[0] == 255 || v.carte[0] == 256)
		return false;
	for (auto id : v.carte)
		if (id)
			return true;
	return false;
}

bool include_carte()
{
	const auto& scelta = g.righe[g.scelta.riga];
	if (!g.scelta.tutte)
		return carte_inserite(scelta);
	// Anche una riga diversa da quella selezionata puo' contenere carte.
	return std::any_of(g.righe.begin(), g.righe.end(), [&](const rete::Voce& v) {
		return v.id == scelta.id && v.livello == scelta.livello && v.massimo >= g.scelta.livello && carte_inserite(v);
	});
}

string note(const rete::Voce& v)
{
	string s;
	if (carte_inserite(v)) {
		for (auto it = std::begin(v.carte); it != std::end(v.carte); ++it) {
			if (!*it || std::find(std::begin(v.carte), it, *it) != it)
				continue;
			if (!s.empty())
				s += ", ";
			s += "x" + to_string(std::count(it, std::end(v.carte), *it)) + " " + nome(*it);
		}
	} else if (v.speciale)
		s = "Special item";
	return s;
}

bool preventivo_pronto()
{
	return !g.attesa && g.esito.empty() && g.conto.codice != 0;
}

bool conferma_pronta()
{
	return g.conferma && !g.inviata && preventivo_pronto() && (!g.con_carte || g.carte_accettate);
}

// Una sola richiesta in volo. Se il giocatore cambia scelta, scarta la risposta e chiedi l'ultima.
void chiedi()
{
	g.conferma = false;
	if (g.attesa) {
		g.aggiorna = true;
		return;
	}
	if (!g.aggiorna)
		g.inizio_attesa = GetTickCount();
	g.aggiorna = false;
	g.attesa = pnt_manda(rete::CZ_SCELTA, &g.scelta, sizeof(g.scelta));
	if (!g.attesa)
		g.esito = "Connection lost. Talk to the refiner again.";
}

void seleziona(int indice, int livello)
{
	const auto& v = g.righe[indice];
	auto& q = g.scelta;
	q.riga = static_cast<uint16_t>(indice);
	q.livello = static_cast<uint8_t>(std::clamp(livello, v.livello + 1, int(v.massimo)));
	chiedi();
}

void lista(const char* dati, int n, bool ritorno)
{
	if (ritorno && !g.ritorno)
		return;
	if (ritorno && n == sizeof(uint32_t)) {
		uint32_t id;
		memcpy(&id, dati, n);
		if (id == g.risultato.ritorno) {
			g.risultato = {};
			g.ritorno = false;
			g.esito = "Refine session expired. Talk to the refiner again.";
		}
		return;
	}
	constexpr int base = offsetof(rete::Lista, voci);
	if (n < base || n > sizeof(rete::Lista) || (n - base) % sizeof(rete::Voce))
		return;
	rete::Lista l = {};
	memcpy(&l, dati, n);
	int quanti = (n - base) / sizeof(rete::Voce);
	if (!l.sessione || l.inizio + quanti > l.totale || (!quanti && l.totale))
		return;
	for (int i = 0; i < quanti; ++i) {
		const auto& v = l.voci[i];
		if (!v.id || !v.numero || v.massimo <= v.livello || v.massimo > rete::LIVELLI)
			return;
	}
	if (ritorno) {
		if (l.sessione != g.risultato.ritorno || l.inizio != g.aggiornate.size())
			return;
		// Conserva l'esito a schermo fino all'ultimo blocco della nuova lista.
		g.aggiornate.insert(g.aggiornate.end(), l.voci, l.voci + quanti);
		if (g.aggiornate.size() != l.totale)
			return;
		Finestra nuova;
		nuova.x = g.x;
		nuova.y = g.y;
		nuova.ridotta = g.ridotta;
		nuova.scelta.sessione = l.sessione;
		nuova.righe = std::move(g.aggiornate);
		g = std::move(nuova);
	} else {
		if (!l.inizio) {
			g = {};
			g.scelta.sessione = l.sessione;
		}
		if (g.aperta || g.scelta.sessione != l.sessione || l.inizio != g.righe.size())
			return;
		g.righe.insert(g.righe.end(), l.voci, l.voci + quanti);
	}
	if (g.righe.size() == l.totale) {
		ordina_inventario();
		g.aperta = true;
		if (l.totale)
			seleziona(g.ordine.front(), 0);
		else
			g.esito = "No eligible equipment. Unequip the item first.";
	}
}

bool sopra(RECT r)
{
	return pnt_dentro(r, g.mx, g.my);
}

void tasto(HDC dc, RECT r, const string& s, Azione a, int valore = 0, bool attivo = true)
{
	auto stato = !attivo ? PntStato::Spento : sopra(r) ? PntStato::Sopra : PntStato::Normale;
	tema_bottone(dc, r, s.c_str(), stato, a == Raffina || a == Conferma);
	if (attivo)
		g.aree.push_back({ r, a, valore });
}

void scelta(HDC dc, RECT r, const string& s, Azione a, int valore, bool scelto, bool valido)
{
	bool attivo = valido && !g.conferma;
	tema_radio(dc, r, s.c_str(), scelto, attivo && sopra(r), valido);
	if (attivo)
		g.aree.push_back({ r, a, valore });
}

void contatore(HDC dc, RECT r, const string& s, int px, Azione a, int valore, bool meno, bool piu)
{
	testo(dc, r, s, C::Testo, px, true, DT_CENTER);
	// Come nelle abilita': circa 10 pixel tra il testo e il bordo visibile della freccia.
	const int centro = (r.left + r.right) / 2;
	const int distanza = pnt_larghezza_testo(dc, s.c_str(), pnt_font(px, true)) / 2 + pnt_s(15);
	for (int verso : { -1, 1 }) {
		const bool attiva = verso < 0 ? meno : piu;
		const int x = centro + verso * distanza;
		tema_freccia(dc, { x - pnt_s(6), r.top, x + pnt_s(6), r.bottom }, verso > 0, attiva);
		if (attiva) {
			// Area di clic stabile quando cambia il numero di cifre.
			RECT area = r;
			if (verso < 0)
				area.right = centro - pnt_s(18);
			else
				area.left = centro + pnt_s(18);
			g.aree.push_back({ area, a, valore + verso });
		}
	}
}

void pagine(HDC dc, int x, int y, int pagina, int pagine, Azione a)
{
	if (pagine < 2)
		return;
	const string numero = to_string(pagina + 1) + " / " + to_string(pagine);
	if (a == Pagina) {
		contatore(dc, box(x, y, 130, 24), numero, 13, a, pagina, pagina > 0, pagina + 1 < pagine);
		return;
	}
	tasto(dc, box(x, y, 30, 24), "<", a, pagina - 1, pagina > 0);
	testo(dc, box(x + 30, y, 70, 24), numero, C::Debole, 13, true, DT_CENTER);
	tasto(dc, box(x + 100, y, 30, 24), ">", a, pagina + 1, pagina + 1 < pagine);
}

// Il pannello originale occupa i primi 262 pixel sotto la barra del titolo.
void inventario(HDC dc)
{
	tema_intestazione(dc, box(263, 30, 284, 25));
	testo(dc, box(272, 30, 136, 25), "Inventory", C::Testo, 13, true);
	pagine(dc, 417, 30, g.pagina, (static_cast<int>(g.righe.size()) + RIGHE - 1) / RIGHE, Pagina);
	for (int j = 0; j < RIGHE; ++j) {
		int posizione = g.pagina * RIGHE + j;
		if (posizione >= static_cast<int>(g.ordine.size()))
			break;
		int i = g.ordine[posizione];
		const auto& v = g.righe[i];
		int y = 55 + 37 * j;
		RECT r = box(263, y, 284, 37);
		bool selezionato = i == g.scelta.riga;
		tema_riga(dc, r, j, selezionato || (sopra(r) && !g.conferma));
		tema_icona(dc, box(269, y + 6, 24, 24), oggetto_icona(v.id));
		string info = note(v);
		int h = info.empty() ? 37 : 21;
		testo(dc, box(299, y, 201, h), etichetta(v), selezionato ? C::Accento : C::Testo, 13, selezionato);
		testo(dc, box(299, y + 19, 242, 17), info, C::Arancio, 12);
		testo(dc, box(500, y, 40, h), "x" + to_string(v.numero), C::Debole, 13, false, DT_RIGHT);
		if (!g.conferma)
			g.aree.push_back({ r, Riga, i });
	}
}

string percorso_livelli(const rete::Gruppo& a)
{
	return to_string(a.numero) + (a.numero == 1 ? " item   +" : " items   +") + to_string(a.da) + "  to +" + to_string(g.scelta_conto.livello);
}

C colore_probabilita(const rete::Gruppo& a)
{
	return std::strcmp(a.probabilita, "100%") == 0 ? C::Verde : C::Rosso;
}

void controlli(HDC dc)
{
	const auto& q = g.scelta;
	const auto& v = g.righe[q.riga];
	const bool conteggio = g.conto.sessione && g.scelta_conto.riga == q.riga;
	const string tutte = conteggio ? "All copies (" + to_string(g.conto.compatibili) + ")" : "All copies (...)";
	tema_intestazione(dc, box(263, 277, 284, 26));
	testo(dc, box(272, 277, 74, 26), "Target", C::Testo, 13, true);
	contatore(dc, box(348, 277, 114, 26), "+" + to_string(q.livello), 15, Livello, 0,
	          !g.conferma && q.livello > v.livello + 1, !g.conferma && q.livello < v.massimo);
	testo(dc, box(462, 277, 78, 26), "Max +" + to_string(v.massimo), C::Debole, 13, false, DT_RIGHT);
	scelta(dc, box(272, 303, 92, 28), "Single", Copie, 0, !q.tutte, true);
	scelta(dc, box(370, 303, 170, 28), tutte, Copie, 1, q.tutte, conteggio && g.conto.compatibili > 0);
}

RECT pannello(int x, int y, int w, int h)
{
	return box(1 + x, Y_CORPO + y, w, h);
}

bool fornace(HDC dc, bool manca_materiale)
{
	const auto& p = g.conto;
	if (p.gruppi != 1 || p.materiali != 1 || g.scelta_conto.riga >= g.righe.size())
		return false;

	// Solo il fuoco a riposo, al ritmo del ridisegno periodico gia' previsto dall'interfaccia.
	static const char* const fotogrammi[] = {
		"^refining_renewal\\bg_refining_wait_00", "^refining_renewal\\bg_refining_wait_01",
		"^refining_renewal\\bg_refining_wait_02", "^refining_renewal\\bg_refining_wait_03"
	};
	const auto* base = pnt_pezzo_ui(fotogrammi[0]);
	const auto* fascia = pnt_pezzo_ui("^refining_renewal\\bg_refiningB_ready_01");
	const auto* selezione = pnt_pezzo_ui("^refining_renewal\\slot_select_blue0");
	const RECT pulsante = pannello(83, 246, 96, 48);
	const bool attivo = !g.conferma && !g.inviata && preventivo_pronto();
	const bool spento = g.conferma || g.inviata || (!attivo && !(g.attesa && p.codice));
	const auto* bottone = pnt_pezzo_ui(spento ? "^refining_renewal\\bt_refining_disable" :
	                                  attivo && sopra(pulsante) ? "^refining_renewal\\bt_refining_press" :
	                                  "^refining_renewal\\bt_refining_normal");
	if (!base || !fascia || !selezione || !bottone || base->w != 262 || base->h != 301 || fascia->w != 262 || fascia->h != 301)
		return false;
	if (!g.inviata)
		g.fotogramma_fornace = (GetTickCount() / 250) % 4;
	const auto* fuoco = pnt_pezzo_ui(fotogrammi[g.fotogramma_fornace]);
	if (!fuoco || fuoco->w != base->w || fuoco->h != base->h)
		fuoco = base;
	// Coordinate native del pannello 262 x 301. La fascia resta ferma sopra il fuoco.
	auto pezzo = [&](const PntIcona* immagine, int x, int y, int w, int h, int sx = 0, int sy = 0) {
		RECT r = pannello(x, y, w, h);
		pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, immagine, sx, sy, w, h);
	};
	pezzo(fuoco, 0, 109, 262, 192, 0, 109);
	pezzo(fascia, 0, 0, 262, 109);
	pezzo(fascia, 110, 109, 42, 17, 110, 109);
	pezzo(selezione, 10, 39, 46, 53);
	const auto& a = p.da[0];
	const auto& m = p.costo[0];
	RECT titolo = pannello(63, 10, 136, 21);
	const int label = pnt_larghezza_testo(dc, "Success ", pnt_font(13, true));
	const int valore = pnt_larghezza_testo(dc, a.probabilita, pnt_font(13, true));
	if (label + valore <= titolo.right - titolo.left) {
		titolo.left += (titolo.right - titolo.left - label - valore) / 2;
		testo(dc, titolo, "Success", C::Testo, 13, true);
		titolo.left += label;
		titolo.right = titolo.left + valore;
	}
	testo(dc, titolo, a.probabilita, colore_probabilita(a), 13, true, DT_CENTER);
	const C colore = manca_materiale ? C::Rosso : C::Testo;
	tema_icona(dc, pannello(21, 54, 24, 24), oggetto_icona(m.id));
	testo(dc, pannello(7, 91, 52, 16), to_string(m.numero), colore, 13, false, DT_CENTER);
	const auto* slot = pnt_pezzo_ui("^refining_renewal\\bg_refiningB_ready_02");
	if (slot && slot->w == 262 && slot->h == 301) {
		pezzo(slot, 71, 122, 42, 46, 71, 122);
		tema_icona(dc, pannello(80, 133, 24, 24), oggetto_icona(m.id));
	}
	const auto id = g.righe[g.scelta_conto.riga].id;
	tema_icona(dc, pannello(119, 195, 24, 24), oggetto_icona(id));
	// Targhetta sfumata, per leggere il nome anche sui bordi scuri dell'incudine.
	static const PntIcona targhetta = [] {
		PntIcona t{ 246, 1, {} };
		for (int i = 0; i < t.w; ++i)
			t.pixel.push_back(0x01010101u * std::min({ 200, i * 4, (t.w - 1 - i) * 4 }));
		return t;
	}();
	const RECT t = pannello(8, 230, 246, 13);
	pnt_disegna_pezzo(dc, t.left, t.top, t.right - t.left, t.bottom - t.top, &targhetta);
	testo(dc, pannello(8, 228, 246, 17), nome(id), C::Testo, 13, true, DT_CENTER);

	pezzo(bottone, 83, 246, 96, 48);
	testo(dc, pannello(86, 252, 90, 18), "Refine +" + to_string(g.scelta_conto.livello), C::Testo, 13, true, DT_CENTER);
	const string costo = to_string(p.zeny);
	const RECT prezzo = pannello(107, 271, 64, 16);
	const int px = pnt_larghezza_testo(dc, costo.c_str(), pnt_font(13, true)) > prezzo.right - prezzo.left ? 11 : 13;
	pnt_scrivi(dc, prezzo, costo.c_str(), RGB(255, 255, 255), pnt_font(px, true), DT_VCENTER | DT_SINGLELINE | DT_RIGHT);
	if (attivo)
		g.aree.push_back({ pulsante, Raffina });

	return true;
}

// Anche senza le bitmap del client, o con un preventivo misto, ogni costo resta consultabile.
void tabella_costi(HDC dc, bool manca_materiale)
{
	const auto& p = g.conto;
	tema_intestazione(dc, pannello(0, 0, 262, 25));
	testo(dc, pannello(8, 0, 244, 25), etichetta(g.righe[g.scelta.riga]), C::Testo, 13, true);
	const int n = p.gruppi + p.materiali;
	for (int j = 0; j < DETTAGLI; ++j) {
		int i = g.dettaglio * DETTAGLI + j;
		if (i >= n)
			break;
		int y = 28 + j * 37;
		tema_riga(dc, pannello(0, y, 262, 37), j, false);
		if (i < p.gruppi) {
			const auto& a = p.da[i];
			testo(dc, pannello(7, y, 160, 37), percorso_livelli(a), C::Testo, 13);
			testo(dc, pannello(167, y, 88, 37), a.probabilita, colore_probabilita(a), 13, true, DT_RIGHT);
		} else {
			const auto& m = p.costo[i - p.gruppi];
			tema_icona(dc, pannello(6, y + 6, 24, 24), oggetto_icona(m.id));
			const C c = manca_materiale && p.materiali == 1 ? C::Rosso : C::Testo;
			testo(dc, pannello(36, y, 151, 37), nome(m.id), c, 13);
			testo(dc, pannello(188, y, 67, 37), "x" + to_string(m.numero), c, 13, true, DT_RIGHT);
		}
	}
	pagine(dc, 66, 245, g.dettaglio, (n + DETTAGLI - 1) / DETTAGLI, Dettaglio);
	testo(dc, pannello(6, 242, 250, 22), "Cost: " + to_string(p.zeny) + " Zeny", C::Testo, 13, true, DT_CENTER);
	if (!g.conferma)
		tasto(dc, pannello(66, 268, 130, 24), "Refine +" + to_string(g.scelta.livello), Raffina, 0, preventivo_pronto());
}

void dettagli(HDC dc)
{
	const auto& p = g.conto;
	if (g.attesa && !p.sessione) {
		testo(dc, pannello(0, 125, 262, 45), "Checking inventory...", C::Debole, 13, false, DT_CENTER);
		return;
	}
	const bool aggiorna = g.attesa && (g.scelta_conto.riga != g.scelta.riga || GetTickCount() - g.inizio_attesa >= 150);
	const bool manca_materiale = !aggiorna && std::strcmp(p.errore, "Not enough materials.") == 0;
	const bool grafica = fornace(dc, manca_materiale);
	if (!grafica)
		tabella_costi(dc, manca_materiale);

	const RECT linea = box(1, 331, W - 2, 1);
	tema_separatore(dc, linea.left, linea.right, linea.top);
	if (grafica) {
		const auto& m = p.costo[0];
		testo(dc, box(9, 334, 174, 22), percorso_livelli(p.da[0]), C::Testo, 13, true);
		testo(dc, box(184, 334, 184, 22), "Max. " + to_string(m.numero) + " " + nome(m.id),
		      manca_materiale ? C::Rosso : C::Testo, 13, true, DT_CENTER);
		testo(dc, box(369, 334, 170, 22), "Cost: " + to_string(p.zeny) + " Zeny", C::Testo, 13, true, DT_RIGHT);
	} else
		testo(dc, box(9, 334, 528, 22), to_string(p.totale) + " items   /   Target +" + to_string(g.scelta.livello), C::Testo, 13, true);
	const bool sicuro = p.gruppi == 1 && colore_probabilita(p.da[0]) == C::Verde;
	if (aggiorna)
		testo(dc, box(9, 356, 530, 21), "Updating quote...", C::Debole, 13);
	else if (*p.errore)
		testo(dc, box(9, 356, 530, 21), p.errore, C::Rosso, 14, true);
	else if (sicuro)
		testo(dc, box(9, 356, 530, 21), "Guaranteed success. No items will break.", C::Verde, 13);
	else
		testo(dc, box(9, 356, 530, 21), "At risk: " + to_string(p.totale) + ". Failure destroys the item and its cards.", C::Rosso, 13, true);
	testo(dc, box(9, 377, 530, 21), "You keep unused ore. The full Zeny fee applies.", C::Testo, 13);
	if (g.conferma && !g.inviata && g.con_carte) {
		RECT r = box(8, 404, 266, 27);
		tema_spunta(dc, r, "", g.carte_accettate, sopra(r));
		testo(dc, box(29, 404, 241, 27), "I agree to refine carded items.", sopra(r) ? C::Accento : C::Testo, 13, true);
		g.aree.push_back({ r, AccettaCarte });
	} else if (p.speciali)
		testo(dc, box(9, 404, 264, 27), "Special items: " + to_string(p.speciali), C::Arancio, 13);
}

int righe_esito()
{
	return std::max<int>(static_cast<int>(g.livelli.size()), g.conto.materiali);
}

void tabella_esito(HDC dc, bool storia)
{
	const int x = storia ? 1 : 275, w = 272;
	int n = storia ? static_cast<int>(g.livelli.size()) : g.conto.materiali;
	int inizio = n > RIGHE_ESITO ? g.pagina_esito * RIGHE_ESITO : 0;
	int righe = std::min(RIGHE_ESITO, n - inizio);
	int h = std::min(36, 240 / std::max(1, righe));
	tema_intestazione(dc, box(x, 108, w, 24));
	testo(dc, box(x + 8, 108, w - 16, 24), storia ? "Refinement history" : "Materials", C::Testo, 13, true);
	if (!n) {
		testo(dc, box(x + 8, 137, w - 16, 28), storia ? "All upgrades were guaranteed." : "No materials required.", C::Debole, 13);
		return;
	}
	const int primo = storia ? 92 : 148;
	const int numero = (w - primo - 16) / 2;
	testo(dc, box(x + 8, 132, primo, 25), storia ? "Attempted" : "Material", C::Debole, 13);
	testo(dc, box(x + 8 + primo, 132, numero, 25), storia ? "Reached" : "Used", C::Debole, 13, false, DT_RIGHT);
	testo(dc, box(x + 8 + primo + numero, 132, numero, 25), storia ? "Destroyed" : "Kept", C::Debole, 13, false, DT_RIGHT);
	for (int j = 0; j < righe; ++j) {
		int i = inizio + j, y = 157 + j * h;
		tema_riga(dc, box(x, y, w, h), j, false);
		uint32_t a, b;
		if (storia) {
			int k = g.livelli[i];
			testo(dc, box(x + 8, y, primo, h), "+" + to_string(k + 1), C::Testo, 13, true);
			a = g.risultato.raggiunte[k];
			b = g.risultato.rotte[k];
		} else {
			const auto& m = g.conto.costo[i];
			tema_icona(dc, box(x + 7, y + (h - 24) / 2, 24, 24), oggetto_icona(m.id));
			testo(dc, box(x + 35, y, primo - 29, h), nome(m.id), C::Testo, 13);
			a = g.risultato.usati[i];
			b = m.numero - a;
		}
		testo(dc, box(x + 8 + primo, y, numero, h), to_string(a), storia ? C::Verde : C::Testo, 13, true, DT_RIGHT);
		testo(dc, box(x + 8 + primo + numero, y, numero, h), to_string(b), storia ? C::Rosso : C::Verde, 13, true, DT_RIGHT);
	}
}

void risultati(HDC dc)
{
	auto id = g.righe[g.scelta.riga].id;
	string obiettivo = "+" + to_string(g.scelta.livello);
	tema_icona(dc, box(8, 37, 24, 24), oggetto_icona(id));
	testo(dc, box(40, 30, 394, 38), nome(id), C::Testo, 14, true);
	testo(dc, box(434, 30, 105, 38), "Target " + obiettivo, C::Testo, 13, true, DT_RIGHT);
	testo(dc, box(9, 68, 140, 32), "Total " + to_string(g.conto.totale), C::Testo, 13, true);
	testo(dc, box(150, 68, 224, 32), "Succeeded at " + obiettivo + "   " + to_string(g.risultato.riuscite), C::Verde, 13, true, DT_CENTER);
	testo(dc, box(375, 68, 164, 32), "Destroyed   " + to_string(g.conto.totale - g.risultato.riuscite), C::Rosso, 13, true, DT_RIGHT);
	tabella_esito(dc, true);
	tabella_esito(dc, false);
	if (g.conto.materiali > 1) {
		uint64_t usati = 0, rimasti = 0;
		for (int i = 0; i < g.conto.materiali; ++i) {
			usati += g.risultato.usati[i];
			rimasti += g.conto.costo[i].numero - g.risultato.usati[i];
		}
		testo(dc, box(354, 108, 185, 24), to_string(usati) + " used    " + to_string(rimasti) + " kept", C::Testo, 13, false, DT_RIGHT);
	}
	pagine(dc, 197, 406, g.pagina_esito, (righe_esito() + RIGHE_ESITO - 1) / RIGHE_ESITO, PaginaEsito);
	if (g.risultato.ritorno)
		tasto(dc, box(354, 406, 94, 24), g.ritorno ? "Loading..." : "Back", Ritorno, 0, !g.ritorno);
	testo(dc, box(9, 406, 183, 24), to_string(g.conto.zeny) + " Zeny paid", C::Testo, 13);
	tasto(dc, box(454, 406, 86, 24), "Close", Chiudi);
}

void disegna(HDC dc)
{
	g.aree.clear();
	g.clic_sospesi = false;
	RECT f;
	if (!raffina_rect(f))
		return;
	tema_finestra(dc, f);
	auto t = tema_titolo_classico(dc, f, "Refine", g.mx, g.my, g.ridotta);
	g.aree.push_back({ t.chiudi, Chiudi });
	g.aree.push_back({ t.riduci, Riduci });
	g.aree.push_back({ t.barra, Titolo });
	if (g.ridotta)
		return;
	tema_barra_azioni(dc, box(0, 400, W, H - 400));
	if (g.risultato.sessione) {
		risultati(dc);
		return;
	}

	if (!g.esito.empty()) {
		const auto& s = g.esito;
		size_t a = s.find('\n');
		if (!g.righe.empty())
			testo(dc, box(10, 115, 528, 40), nome(g.righe[g.scelta.riga].id), C::Accento, 20, true, DT_CENTER);
		tema_campo(dc, box(8, 165, 532, 145), false);
		testo(dc, box(13, a == string::npos ? 215 : 190, 522, 44), s.substr(0, a), C::Testo, 18, true, DT_CENTER);
		if (a != string::npos)
			testo(dc, box(13, 240, 522, 44), s.substr(a + 1), C::Testo, 18, true, DT_CENTER);
		tasto(dc, box(454, 406, 86, 24), "Close", Chiudi);
		return;
	}

	inventario(dc);
	controlli(dc);
	dettagli(dc);
	if (g.inviata) {
		tasto(dc, box(275, 406, 172, 24), "Refining...", Conferma, 0, false);
		tasto(dc, box(454, 406, 86, 24), "Close", Chiudi);
	} else if (g.conferma) {
		// Posizione distinta dal pulsante sulla fornace, anche con un doppio clic.
		string conferma = "Confirm +" + to_string(g.scelta.livello) + " (x" + to_string(g.conto.totale) + ")";
		tasto(dc, box(275, 406, 172, 24), conferma, Conferma, 0, conferma_pronta());
		tasto(dc, box(454, 406, 86, 24), "Back", Indietro);
	} else
		tasto(dc, box(454, 406, 86, 24), "Cancel", Chiudi);
}

void annulla()
{
	if (g.risultato.ritorno)
		pnt_manda(rete::CZ_ANNULLA, &g.risultato.ritorno, sizeof(g.risultato.ritorno));
	else if (!g.inviata)
		pnt_manda(rete::CZ_ANNULLA, &g.scelta.sessione, sizeof(g.scelta.sessione));
	raffina_chiudi();
}

// Il primo controllo ha la precedenza sulla barra del titolo, sia per la mano sia per il clic.
const Area* controllo(int x, int y)
{
	for (const auto& a : g.aree)
		if (pnt_dentro(a.r, x, y))
			return &a;
	return nullptr;
}

void aggiorna_controlli()
{
	// Fino al prossimo disegno le aree visibili servono al cursore, ma non accettano altri clic.
	g.clic_sospesi = true;
	pnt_ridisegna();
}

void clic(Area a, int x, int y)
{
	auto& q = g.scelta;
	switch (a.azione) {
		case Titolo:
			g.trascina = true;
			g.dx = x - g.x;
			g.dy = y - g.y;
			return;
		case Riduci: g.ridotta = !g.ridotta; break;
		case Chiudi: annulla(); return;
		case Pagina: g.pagina = a.valore; break;
		case Dettaglio: g.dettaglio = a.valore; break;
		case Ritorno:
			if (g.ritorno || !g.risultato.ritorno)
				return;
			g.ritorno = pnt_manda(rete::CZ_RITORNO, &g.risultato.ritorno, sizeof(g.risultato.ritorno));
			if (!g.ritorno) {
				g.risultato = {};
				g.esito = "Connection lost. Talk to the refiner again.";
			}
			break;
		case PaginaEsito: g.pagina_esito = a.valore; break;
		case Riga:
			q.tutte = 0;
			seleziona(a.valore, g.righe[a.valore].livello + 1);
			break;
		case Livello: seleziona(q.riga, q.livello + a.valore); break;
		case Copie:
			if (q.tutte == a.valore)
				return;
			q.tutte = static_cast<uint8_t>(a.valore);
			chiedi();
			break;
		case Raffina:
			if (!preventivo_pronto())
				return;
			g.con_carte = include_carte();
			g.carte_accettate = false;
			g.conferma = true;
			break;
		case Indietro: g.conferma = false; break;
		case AccettaCarte:
			g.carte_accettate = !g.carte_accettate;
			break;
		case Conferma: {
			if (!conferma_pronta())
				return;
			rete::Conferma c{ q.sessione, g.conto.codice };
			g.inviata = true;
			if (!pnt_manda(rete::CZ_CONFERMA, &c, sizeof(c)))
				g.esito = "Unable to send confirmation. Check your inventory.";
			break;
		}
	}
	aggiorna_controlli();
}
} // namespace

void raffina_benvenuto(uint32_t char_id)
{
	static uint32_t personaggio = 0;
	if (!char_id || personaggio != char_id)
		ultimo_oggetto = 0;
	personaggio = char_id;
}

void raffina_pacchetto(uint16_t tipo, const char* dati, int n)
{
	if (tipo == rete::ZC_LISTA || tipo == rete::ZC_RITORNO) {
		lista(dati, n, tipo == rete::ZC_RITORNO);
	} else if (tipo == rete::ZC_PREVENTIVO && g.attesa && n == sizeof(rete::Riepilogo)) {
		rete::Riepilogo p;
		memcpy(&p, dati, n);
		if (p.sessione != g.scelta.sessione || p.gruppi > rete::LIVELLI || p.materiali > rete::LIVELLI)
			return;
		p.errore[sizeof(p.errore) - 1] = 0;
		for (auto& a : p.da)
			a.probabilita[sizeof(a.probabilita) - 1] = 0;
		g.attesa = false;
		if (g.aggiorna)
			chiedi();
		else {
			g.conto = p;
			g.scelta_conto = g.scelta;
			g.dettaglio = 0;
		}
	} else if (tipo == rete::ZC_ESITO && g.inviata && g.esito.empty() &&
	           (n == sizeof(rete::Esito) || n == offsetof(rete::Esito, ritorno) || n == offsetof(rete::Esito, riuscite))) {
		rete::Esito e = {};
		memcpy(&e, dati, n);
		if (e.sessione != g.scelta.sessione)
			return;
		e.testo[sizeof(e.testo) - 1] = 0;
		g.esito = e.testo;
		// Con un server precedente o in caso di errore resta il riepilogo testuale.
		int totale = e.riuscite;
		for (int k = 0; k < g.scelta.livello; ++k)
			totale += e.rotte[k];
		bool valido = totale && totale == g.conto.totale;
		for (int i = 0; i < g.conto.materiali; ++i)
			valido &= e.usati[i] <= g.conto.costo[i].numero;
		if (valido) {
			ultimo_oggetto = g.righe[g.scelta.riga].id;
			g.risultato = e;
			for (int k = 0; k < g.scelta.livello; ++k)
				if (e.rotte[k] || e.raggiunte[k])
					g.livelli.push_back(k);
		}
	}
	pnt_ridisegna();
}

bool raffina_aperta() { return g.aperta; }
bool raffina_trascinata() { return g.trascina; }

bool raffina_rect(RECT& r)
{
	if (!g.aperta || scala() <= 0)
		return false;
	int w = int(W * scala() + .5f);
	int h = PNT_ALTEZZA_TITOLO + (g.ridotta ? 0 : int((H - Y_CORPO) * scala() + .5f));
	int dx = pnt_schermo_larghezza() - w, dy = pnt_schermo_altezza() - h;
	if (g.x == -1 && g.y == -1 && !g.trascina) {
		g.x = dx / 2;
		g.y = dy / 2;
	}
	g.x = std::clamp(g.x, 0, dx);
	g.y = std::clamp(g.y, 0, dy);
	r = { g.x, g.y, g.x + w, g.y + h };
	return true;
}

void raffina_disegna(HDC dc)
{
	__try {
		if (g.aperta)
			pnt_disegna_in_scala(dc, scala(), [](HDC d) { tema_con_skin(d, disegna); });
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		raffina_chiudi();
	}
}

bool raffina_sopra(int x, int y)
{
	RECT r;
	return g.trascina || (raffina_rect(r) && pnt_dentro(r, x, y));
}

bool raffina_mano(int x, int y)
{
	const Area* a = g.aperta && !g.trascina ? controllo(x, y) : nullptr;
	return a && a->azione != Titolo;
}

bool raffina_mouse(UINT msg, int x, int y, WPARAM wp)
{
	if (!g.aperta)
		return false;
	if (msg == WM_MOUSEMOVE) {
		g.mx = x;
		g.my = y;
		if (g.trascina) {
			g.x = x - g.dx;
			g.y = y - g.dy;
		}
		return false;
	}
	if (msg == WM_LBUTTONUP)
		g.trascina = false;
	if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
		g.fuoco = true;
		const Area* a = g.clic_sospesi ? nullptr : controllo(x, y);
		if (a && (msg == WM_LBUTTONDOWN || a->azione == Livello)) {
			clic(*a, x, y);
			return true;
		}
	}
	if (msg == WM_MOUSEWHEEL && !g.ridotta && g.risultato.sessione && righe_esito() > RIGHE_ESITO) {
		int delta = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1;
		g.pagina_esito = std::clamp(g.pagina_esito + delta, 0, (righe_esito() - 1) / RIGHE_ESITO);
		aggiorna_controlli();
	} else if (msg == WM_MOUSEWHEEL && !g.ridotta && !g.inviata && g.esito.empty()) {
		int delta = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1;
		if (x >= g.x + 263 * scala() && !g.conferma)
			g.pagina = std::clamp(g.pagina + delta, 0, (int(g.righe.size()) - 1) / RIGHE);
		else
			g.dettaglio = std::clamp(g.dettaglio + delta, 0, (g.conto.gruppi + g.conto.materiali - 1) / DETTAGLI);
		aggiorna_controlli();
	}
	return true;
}

void raffina_clic_fuori(UINT) { g.fuoco = false; }

bool raffina_tasto(UINT msg, WPARAM wp, LPARAM)
{
	if (!g.aperta || !g.fuoco || msg != WM_KEYDOWN || wp != VK_ESCAPE)
		return false;
	if (g.conferma && !g.inviata)
		clic({ {}, Indietro }, 0, 0);
	else
		annulla();
	return true;
}

void raffina_chiudi()
{
	g = {};
	pnt_ridisegna();
}
