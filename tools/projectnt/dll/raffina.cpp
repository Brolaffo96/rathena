// Project NT: Refine. L'NPC apre la lista. Solo il server decide costi, percentuali ed esito.
#include "projectnt.hpp"
#include "../../../src/custom/projectnt_raffina_pacchetti.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <unordered_map>

namespace {
namespace rete = projectnt::raffina::rete;
using C = PntColore;
using std::string;
using std::to_string;
constexpr int PASSO_FILTRO = 27, X_FORNACE = 7 * PASSO_FILTRO;
constexpr int W = X_FORNACE + 262 + 1, RIGHE = 8, DETTAGLI = 5;
constexpr int Y_CORPO = 5;
constexpr int Y_LISTA = Y_CORPO + 25; // intestazione solo sopra la lista
constexpr int Y_AZIONI = Y_CORPO + 301;
constexpr int H = Y_AZIONI + 29;
constexpr int Y_PULSANTI = Y_AZIONI + 3;
constexpr int Y_STORICO = Y_LISTA + 96;
constexpr int Y_STATO = Y_AZIONI - 30;

enum Azione { Titolo, Riduci, Chiudi, Riga, Categoria, Scorri, Cursore, Livello, Copie, Dettaglio, Raffina, Indietro, AccettaCarte, Conferma, Ritorno, PaginaEsito };
constexpr int RIGHE_ESITO = 6;
constexpr int INIZIO_ESITO = 14;
constexpr DWORD PASSO_MS = 100, DURATA_COLPO = INIZIO_ESITO * PASSO_MS;
struct Area {
	RECT r;
	Azione azione;
	int valore;
};

struct Finestra {
	POINT rilascio = {-1, -1};
	std::vector<rete::Voce> righe;
	std::vector<std::pair<uint16_t, uint16_t>> copie; // posizione e riga delle copie raggruppate
	std::vector<int> ordine; // posizione a video -> indice originale del server
	rete::Richiesta scelta = {};
	rete::Riepilogo conto = {};
	std::unordered_map<uint32_t, uint32_t> minerali; // per oggetto, solo per la finestra corrente
	std::unordered_map<uint32_t, uint32_t> scorte_minerali; // ultima quantita' per materiale
	bool scorte = false;
	rete::Richiesta scelta_conto = {};
	DWORD inizio_attesa = 0;
	rete::Esito risultato = {};
	bool mostra_zeny = false;
	std::vector<int> livelli; // indici dei soli tentativi a rischio
	int pagina_esito = 0;
	bool ritorno = false;
	bool anteprima = false;
	bool aggiorna_ritorno = false;
	rete::Richiesta prossima = {};
	rete::Riepilogo preventivo_prossimo = {};
	std::vector<rete::Voce> aggiornate;
	std::vector<Area> aree;
	bool clic_sospesi = false;
	int x = -1, y = -1, dx = 0, dy = 0, mx = -1, my = -1;
	rete::Categoria categoria = rete::Sconosciuta;
	bool disponibili[rete::Categorie] = {};
	int prima = 0, dettaglio = 0;
	int corsa = 0, presa = 0;
	bool scorre = false;
	DWORD inizio_colpo = 0, inizio_esito = 0;
	int fotogramma = -1;
	int fotogramma_riposo = -1;
	bool aperta = false, trascina = false, fuoco = true, conferma = false;
	bool conferma_prossima = false;
	bool con_carte = false, carte_accettate = false, protocollo_consenso = false;
	bool attesa = false, aggiorna = false, inviata = false;
	bool ridotta = false;
	string esito;
} g;

uint32_t ultimo_oggetto = 0;

rete::Categoria categoria_filtro(const rete::Voce& v)
{
	return v.categoria == rete::Armatura && v.parte >= rete::Testa && v.parte < rete::Categorie
		? static_cast<rete::Categoria>(v.parte) : v.categoria;
}

void ordina_inventario(rete::Categoria categoria = rete::Sconosciuta)
{
	g.ordine.clear();
	std::fill_n(g.disponibili, rete::Categorie, false);
	g.prima = 0;
	g.categoria = categoria;
	for (int i = 0; i < static_cast<int>(g.righe.size()); ++i) {
		const auto& v = g.righe[i];
		const auto tipo = categoria_filtro(v);
		if (tipo < rete::Categorie)
			g.disponibili[tipo] = true;
		if (categoria == rete::Sconosciuta || tipo == categoria)
			g.ordine.push_back(i);
	}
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

string nome(uint32_t id, const string& suffisso = {})
{
	const PntOggetto* o = oggetto(id);
	if (!o)
		return "#" + to_string(id) + suffisso;
	return o->nome + suffisso + (o->slot > 0 ? " [" + to_string(o->slot) + "]" : "");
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

struct NomeCarta {
	string testo;
	bool dopo = false;
};

// Il client elenca tutti i nomi nella prima tabella e solo gli ID dei suffissi nella seconda.
std::unordered_map<uint32_t, NomeCarta> nomi_carte()
{
	std::unordered_map<uint32_t, NomeCarta> nomi;
	for (bool dopo : {false, true}) {
		std::vector<uint8_t> dati;
		if (!pnt_leggi_file(dopo ? "data\\cardpostfixnametable.txt" : "data\\cardprefixnametable.txt", dati))
			continue;
		std::istringstream file(string(dati.begin(), dati.end()));
		string riga;
		while (std::getline(file, riga)) {
			uint32_t id;
			char separatore;
			std::istringstream campi(riga);
			if (!(campi >> id >> separatore) || separatore != '#')
				continue;
			if (dopo)
				nomi[id].dopo = true;
			else
				std::getline(campi, nomi[id].testo, '#');
		}
	}
	return nomi;
}

string nome_equipaggiamento(const rete::Voce& v, bool fornace)
{
	if (!carte_inserite(v))
		return nome(v.id) + (!fornace && v.speciale ? " (Special item)" : "");
	static const auto nomi = nomi_carte();
	static const char* const multipli[] = {"", "Double ", "Triple ", "Quadruple "};
	string prima, dopo;
	for (auto it = std::begin(v.carte); it != std::end(v.carte); ++it) {
		if (!*it || std::find(std::begin(v.carte), it, *it) != it)
			continue;
		const auto carta = nomi.find(*it);
		const auto numero = std::count(it, std::end(v.carte), *it);
		const string quantita = multipli[numero - 1];
		if (carta == nomi.end() || carta->second.testo.empty())
			dopo += " (" + quantita + nome(*it) + ")";
		else if (carta->second.dopo)
			dopo += " " + quantita + carta->second.testo;
		else
			prima += quantita + carta->second.testo + " ";
	}
	if (fornace) {
		if (const auto* base = oggetto(v.id))
			return prima + base->nome + dopo;
	}
	return prima + nome(v.id, dopo);
}

// Preferisci le parole intere. Se una parola non entra, spezzala sul confine
// di un carattere del client, senza lasciare il livello da solo sulla prima riga.
size_t seconda_riga(HDC dc, const string& nome, HFONT font, int spazio)
{
	int n = 0;
	SIZE dim = {};
	auto prima = SelectObject(dc, font);
	GetTextExtentExPointA(dc, nome.c_str(), static_cast<int>(nome.size()), spazio, &n, nullptr, &dim);
	SelectObject(dc, prima);
	if (n <= 0 || n >= static_cast<int>(nome.size()))
		return string::npos;
	auto i = nome.rfind(' ', n);
	if (i != string::npos && nome[i + 1] == '[')
		i = i ? nome.rfind(' ', i - 1) : string::npos;
	if (i != string::npos && i > 0 && pnt_larghezza_testo(dc, nome.c_str() + i + 1, font) <= spazio)
		return i;
	const char* inizio = nome.c_str();
	return CharPrevA(inizio, inizio + n + 1) - inizio;
}

void nome_riga(HDC dc, RECT r, const string& s, COLORREF fondo)
{
	// Nero con opacita' 24/255 sul fondo della riga, anche durante la selezione.
	const COLORREF tinta = RGB(GetRValue(fondo) * 231 / 255, GetGValue(fondo) * 231 / 255, GetBValue(fondo) * 231 / 255);
	auto scrivi = [dc, tinta](const RECT& area, const string& nome, int px) {
		// Come nel deposito, ombra di un pixel in basso a destra.
		RECT ombra = area;
		OffsetRect(&ombra, 1, 1);
		pnt_scrivi(dc, ombra, nome.c_str(), tinta, pnt_font(px, false),
		           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		testo(dc, area, nome, C::Testo, px);
	};
	const int spazio = r.right - r.left;
	for (int px = 12; px >= 11; --px) {
		const auto font = pnt_font(px, false);
		if (pnt_larghezza_testo(dc, s.c_str(), font) <= spazio) {
			scrivi(r, s, px);
			return;
		}
		const auto i = seconda_riga(dc, s, font, spazio);
		if (i == string::npos)
			continue;
		const string resto = s.substr(i + (s[i] == ' '));
		if (px > 11 && pnt_larghezza_testo(dc, resto.c_str(), font) > spazio)
			continue;
		RECT alto = r;
		alto.bottom = r.top = (r.top + r.bottom) / 2;
		scrivi(alto, s.substr(0, i), px);
		scrivi(r, resto, px);
		return;
	}
	scrivi(r, s, 11);
}

bool livello_aumentato()
{
	return g.scelta.riga < g.righe.size() && g.scelta.livello > g.righe[g.scelta.riga].livello;
}

bool preventivo_pronto()
{
	return livello_aumentato() && !g.attesa && g.esito.empty() && g.conto.codice != 0;
}

bool conferma_pronta()
{
	if (g.con_carte && !g.carte_accettate)
		return false;
	if (g.conferma_prossima)
		return g.anteprima && g.preventivo_prossimo.codice != 0;
	return g.conferma && !g.inviata && preventivo_pronto();
}

bool invia_scelta(const rete::Richiesta& q)
{
	return pnt_manda(rete::CZ_SCELTA, &q, q.posizione ? sizeof(q) : offsetof(rete::Richiesta, posizione));
}

// Una sola richiesta in volo. Se il giocatore cambia scelta, scarta la risposta e chiedi l'ultima.
void chiedi()
{
	g.conferma = false;
	auto richiesta = g.scelta;
	if (!livello_aumentato()) {
		// Nessun tentativo: azzera il preventivo e scarta eventuali risposte in volo.
		g.aggiorna = g.attesa;
		const auto precedente = g.conto;
		g.scelta_conto = g.scelta;
		g.conto = {};
		g.conto.livello_equip = precedente.livello_equip;
		std::copy_n(precedente.tassi, rete::LIVELLI, g.conto.tassi);
		g.conto.sessione = g.scelta.sessione;
		const auto& voce = g.righe[g.scelta.riga];
		for (const auto& v : g.righe)
			if (v.id == voce.id && v.livello == voce.livello)
				g.conto.compatibili += v.numero;
		g.conto.totale = g.scelta.tutte ? g.conto.compatibili : 1;
		// Tornando al livello attuale, recupera il minerale se ancora ignoto.
		// Non conservare il codice di conferma o i costi di questa anteprima.
		if (g.minerali.count(voce.id))
			return;
		++richiesta.livello;
		richiesta.tutte = 0;
	}
	if (g.attesa) {
		g.aggiorna = true;
		return;
	}
	if (!g.aggiorna)
		g.inizio_attesa = GetTickCount();
	g.aggiorna = false;
	g.attesa = invia_scelta(richiesta);
	if (!g.attesa)
		g.esito = "Connection lost. Talk to the refiner again.";
}

void seleziona(int indice, int livello = -1)
{
	const auto& v = g.righe[indice];
	auto& q = g.scelta;
	if (q.riga != indice) {
		q.tutte = 0;
		q.posizione = 0;
	}
	q.riga = static_cast<uint16_t>(indice);
	if (g.scelta_conto.riga != q.riga)
		g.conto = {};
	if (livello < 0)
		livello = v.livello + 1;
	q.livello = static_cast<uint8_t>(std::clamp(livello, int(v.livello), int(v.massimo)));
	chiedi();
}

// Il server conserva la posizione dell'oggetto riuscito, anche quando viene
// raggruppato con altre copie. Non scegliere mai un'altra copia per nome.
void prepara_prossima()
{
	if (!g.anteprima || g.prossima.sessione)
		return;
	const auto& prima = g.righe[g.scelta.riga];
	const auto posizione = g.scelta.posizione ? g.scelta.posizione : prima.posizione;
	if (!posizione)
		return;
	for (size_t i = 0; i < g.aggiornate.size(); ++i) {
		const auto& v = g.aggiornate[i];
		if (v.id != prima.id || v.livello != g.scelta.livello || memcmp(v.carte, prima.carte, sizeof(v.carte)))
			continue;
		const bool copia = v.posizione != posizione;
		if (copia && std::none_of(g.copie.begin(), g.copie.end(), [&](const auto& c) {
			return c.first == posizione && c.second == i;
		}))
			continue;
		auto& q = g.prossima;
		q.sessione = g.risultato.ritorno;
		q.riga = static_cast<uint16_t>(i);
		q.livello = v.livello + 1;
		q.posizione = copia ? posizione : 0;
		g.ritorno = invia_scelta(q);
		return;
	}
}

void apri_ritorno(bool continua)
{
	Finestra nuova;
	nuova.x = g.x;
	nuova.y = g.y;
	nuova.ridotta = g.ridotta;
	nuova.aperta = true;
	nuova.scelta.sessione = g.risultato.ritorno;
	nuova.righe = std::move(g.aggiornate);
	nuova.copie = std::move(g.copie);
	if (continua) {
		nuova.scelta = nuova.scelta_conto = g.prossima;
		nuova.conto = g.preventivo_prossimo;
		nuova.scorte = g.scorte;
		nuova.protocollo_consenso = g.protocollo_consenso;
	}
	g = std::move(nuova);
	ordina_inventario();
	if (continua) {
		const auto pos = std::find(g.ordine.begin(), g.ordine.end(), g.scelta.riga);
		g.prima = std::min(int(pos - g.ordine.begin()), std::max(0, int(g.ordine.size()) - RIGHE));
	} else if (!g.ordine.empty())
		seleziona(g.ordine.front());
}

void lista(const char* dati, int n, bool ritorno)
{
	if (ritorno && !g.ritorno)
		return;
	if (ritorno && n == sizeof(uint32_t)) {
		uint32_t id;
		memcpy(&id, dati, n);
		if (id == g.risultato.ritorno && g.anteprima) {
			// La richiesta automatica non deve far scomparire l'esito.
			g.anteprima = g.ritorno = false;
			g.risultato.ritorno = 0;
		} else if (id == g.risultato.ritorno)
			raffina_chiudi();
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
		g.copie.clear();
		g.ritorno = false;
		if (g.anteprima)
			prepara_prossima();
		else
			apri_ritorno(false);
		return;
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
			seleziona(g.ordine.front());
	}
}

bool sopra(RECT r)
{
	return pnt_dentro(r, g.mx, g.my);
}

void tasto(HDC dc, RECT r, const string& s, Azione a, int valore = 0, bool attivo = true)
{
	auto stato = !attivo ? PntStato::Spento : a != Raffina && sopra(r) ? PntStato::Sopra : PntStato::Normale;
	tema_bottone(dc, r, s.c_str(), stato, a == Raffina || a == Conferma, true);
	if (attivo)
		g.aree.push_back({ r, a, valore });
}

RECT pulsante_piede(int indice)
{
	return box(W - 60 * (indice + 1), Y_PULSANTI + 2, 56, 20);
}

void pulsante_annulla(HDC dc)
{
	tasto(dc, pulsante_piede(0), "Cancel", Chiudi);
}

void pagine(HDC dc, int x, int y, int pagina, int pagine, Azione a)
{
	if (pagine < 2)
		return;
	const string numero = to_string(pagina + 1) + " / " + to_string(pagine);
	tasto(dc, box(x, y, 30, 24), "<", a, pagina - 1, pagina > 0);
	testo(dc, box(x + 30, y, 70, 24), numero, C::Debole, 13, true, DT_CENTER);
	tasto(dc, box(x + 100, y, 30, 24), ">", a, pagina + 1, pagina + 1 < pagine);
}

int limite_inventario()
{
	return std::max(0, static_cast<int>(g.ordine.size()) - RIGHE);
}

void barra_inventario(HDC dc, int altezza)
{
	const RECT barra = box(X_FORNACE - 14, Y_LISTA, 13, altezza);
	const int lato = barra.right - barra.left;
	const int alto = barra.bottom - barra.top - 2 * lato;
	const int h = std::max(lato, alto * RIGHE / static_cast<int>(g.ordine.size()));
	const int limite = limite_inventario();
	const int corsa = alto - h;
	const int y = barra.top + lato + MulDiv(g.prima, corsa, limite);
	const RECT cursore = { barra.left, y, barra.right, y + h };
	tema_scorrimento(dc, barra, cursore);
	auto zona = [&](int inizio, int fine, int passo) {
		if (fine > inizio)
			g.aree.push_back({ { barra.left, inizio, barra.right, fine }, Scorri, passo });
	};
	zona(barra.top, barra.top + lato, -1);
	zona(barra.bottom - lato, barra.bottom, 1);
	zona(barra.top + lato, y, -RIGHE);
	zona(y + h, barra.bottom - lato, RIGHE);
	g.aree.push_back({ cursore, Cursore, corsa });
}

void scheda(HDC dc, rete::Categoria tipo, int x, uint32_t id, const char* sigla)
{
	const bool attiva = g.categoria == tipo;
	const bool disponibile = g.disponibili[tipo] && !g.conferma && !g.inviata;
	RECT r = box(x, Y_CORPO + 1, 23, 23);
	const char* grafica = tipo == rete::Scudo
		? (attiva ? "\xB9\xE6\xBE\xEE\xB1\xB8-1" : "\xB9\xE6\xBE\xEE\xB1\xB8-2")
		: nullptr;
	tema_scheda_equip(dc, r, tipo == rete::Arma, attiva, id, sigla, grafica);
	if (!g.disponibili[tipo]) {
		// Il grigio indica un filtro non selezionato. Attenua solo le categorie vuote.
		static const PntIcona velo = { 1, 1, { 0x99999999u } };
		pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, &velo);
	}
	if (disponibile)
		g.aree.push_back({ r, Categoria, tipo });
}

void icona_inventario(HDC dc, int x, int y, uint32_t id)
{
	const auto* icona = oggetto_icona(id);
	if (!icona)
		return;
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
	RECT r = box(x - 2, y + 9, 28, 14);
	pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, &ombra);
	tema_icona(dc, box(x, y, 24, 24), icona);
}

void imbuto(HDC dc)
{
	// Etichetta senza cornice: solo le sei schede sono cliccabili.
	// Stessa tavolozza dell'icona di avviso della fornace.
	const COLORREF bordo = tema_colore(C::FiltroBordo);
	const COLORREF fondo = tema_colore(C::FiltroFondo);
	const int y = Y_CORPO + 6;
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

void quantita_icona(HDC dc, const RECT& icona, const string& quantita)
{
	const RECT numero = { icona.left - pnt_s(4), icona.top + pnt_s(15),
	                      icona.left + pnt_s(20), icona.top + pnt_s(28) };
	const auto font = pnt_font(11, false);
	constexpr UINT stile = DT_RIGHT | DT_VCENTER | DT_SINGLELINE;
	for (POINT spostamento : { POINT{-1, 0}, POINT{1, 0}, POINT{0, -1}, POINT{0, 1} }) {
		RECT bordo = numero;
		OffsetRect(&bordo, spostamento.x, spostamento.y);
		pnt_scrivi(dc, bordo, quantita.c_str(), tema_colore(C::TestoChiaro), font, stile);
	}
	pnt_scrivi(dc, numero, quantita.c_str(), tema_colore(C::Testo), font, stile);
}

void inventario(HDC dc, int fondo)
{
	tema_intestazione(dc, box(1, Y_CORPO, X_FORNACE - 1, 25));
	imbuto(dc);
	scheda(dc, rete::Arma,     1 * PASSO_FILTRO, 0,    "W");
	scheda(dc, rete::Armatura, 2 * PASSO_FILTRO, 0,    "A");
	scheda(dc, rete::Testa,    3 * PASSO_FILTRO, 2228, "H");
	scheda(dc, rete::Mantello, 4 * PASSO_FILTRO, 2503, "G");
	scheda(dc, rete::Scudo,    5 * PASSO_FILTRO, 2101, "Sh");
	scheda(dc, rete::Scarpe,   6 * PASSO_FILTRO, 2403, "S");
	if (g.righe.empty()) {
		const int centro = (Y_LISTA + fondo) / 2;
		testo(dc, box(4, centro - 20, X_FORNACE - 8, 20), "No eligible equipment.", C::Testo, 12, true, DT_CENTER);
		testo(dc, box(4, centro, X_FORNACE - 8, 20), "Unequip the item first.", C::Debole, 12, false, DT_CENTER);
		return;
	}
	const int dx = limite_inventario() ? 14 : 0;
	constexpr int x_icona = 8, x_nome = x_icona + 29;
	string suggerimento;
	POINT ancora = {};
	for (int j = 0; j < RIGHE; ++j) {
		int posizione = g.prima + j;
		if (posizione >= static_cast<int>(g.ordine.size()))
			break;
		int i = g.ordine[posizione];
		const auto& v = g.righe[i];
		const int cima = Y_LISTA + (fondo - Y_LISTA) * j / RIGHE;
		const int altezza = Y_LISTA + (fondo - Y_LISTA) * (j + 1) / RIGHE - cima;
		const int y = cima + (altezza - 30) / 2;
		RECT r = box(1, cima, X_FORNACE - 1 - dx, altezza);
		const bool selezionata = i == g.scelta.riga;
		if (selezionata)
			tema_riga(dc, r, 0, true);
		icona_inventario(dc, x_icona, y + 2, v.id);
		const string quantita = to_string(v.numero);
		quantita_icona(dc, box(x_icona, y + 2, 24, 24), quantita);
		const string label = "+" + to_string(v.livello) + " " + nome_equipaggiamento(v, false);
		nome_riga(dc, box(x_nome, y, X_FORNACE - dx - x_nome - 2, 30), label,
		          tema_colore(selezionata ? C::Sopra : C::Sfondo));
		if (!g.conferma && !g.inviata) {
			g.aree.push_back({ r, Riga, i });
			if (!g.trascina && !g.scorre && sopra(r)) {
				ancora = { r.left + pnt_s(x_icona - 4), r.top };
				suggerimento = label + ": " + quantita + " ea.";
			}
		}
	}
	if (dx)
		barra_inventario(dc, fondo - Y_LISTA);
	if (!suggerimento.empty())
		tema_suggerimento_oggetto(dc, box(1, Y_CORPO, W - 2, fondo - Y_CORPO), ancora.x, ancora.y, suggerimento);
}

string percorso_livelli(const rete::Gruppo& a)
{
	return to_string(a.numero) + (a.numero == 1 ? " item   +" : " items   +") + to_string(a.da) + "  to +" + to_string(g.scelta_conto.livello);
}

bool tutti_garantiti(const rete::Riepilogo& p)
{
	return p.gruppi && p.garantito;
}

void probabilita(HDC dc, RECT r, const rete::Gruppo& a, UINT allinea, int px = 13)
{
	const COLORREF colore = tutti_garantiti(g.conto) ? tema_colore(C::Garantito) : tema_colore(C::Rosso);
	pnt_scrivi(dc, r, a.probabilita, colore, pnt_font(px, true), DT_VCENTER | DT_SINGLELINE | allinea);
}

void consenso_carte(HDC dc)
{
	const RECT r = box(6, Y_PULSANTI, W - 162, 24);
	tema_spunta(dc, r, "", g.carte_accettate, false);
	testo(dc, box(25, Y_PULSANTI, W - 181, 24), "I accept item and card loss on failure.", C::Testo, 12, true);
	g.aree.push_back({ r, AccettaCarte });
}

void pulsanti_conferma(HDC dc)
{
	// Posizione distinta dal pulsante sulla fornace, anche con un doppio clic.
	tasto(dc, pulsante_piede(1), "Confirm", Conferma, 0, conferma_pronta());
	tasto(dc, pulsante_piede(0), "Back", Indietro);
}

void controlli(HDC dc, bool stato)
{
	inventario(dc, stato ? Y_STATO : Y_AZIONI);
	if (stato) {
		RECT divisore = box(1, Y_STATO, X_FORNACE - 1, 1);
		divisore.bottom = divisore.top + 1;
		pnt_riempi(dc, divisore, tema_colore(C::Separatore));
	}
}

RECT pannello(int x, int y, int w, int h)
{
	return box(X_FORNACE + x, Y_CORPO + y, w, h);
}

int riposo(DWORD ora)
{
	return static_cast<int>((ora / PASSO_MS) % 4);
}

void percentuale_fornace(HDC dc, const rete::Gruppo& a)
{
	RECT titolo = pannello(63, 11, 136, 21);
	const int label = pnt_larghezza_testo(dc, "Success ", pnt_font(12, true));
	const int valore = pnt_larghezza_testo(dc, a.probabilita, pnt_font(12, true));
	if (label + valore <= titolo.right - titolo.left) {
		titolo.left += (titolo.right - titolo.left - label - valore) / 2;
		pnt_scrivi(dc, titolo, "Success", tema_colore(C::TitoloFornace), pnt_font(12, true), DT_SINGLELINE | DT_VCENTER);
		titolo.left += label;
		titolo.right = titolo.left + valore;
	}
	probabilita(dc, titolo, a, DT_CENTER, 12);
}

RECT cornice_controllo(HDC dc, int x, int centro_y, int larghezza, int altezza, bool grafica)
{
	const int y = centro_y - altezza / 2;
	const RECT area = pannello(x, y, larghezza, altezza);
	// Riusa la cornice della percentuale, mantenendo angoli e bordi a misura originale.
	const auto* base = grafica ? pnt_pezzo_ui("^refining_renewal\\bg_refining_wait_00") : nullptr;
	if (base) {
		// Il bordo sopra la percentuale oscilla di un pixel nei quattro fotogrammi di riposo.
		constexpr int spostamento[] = { 0, 1, 0, -1 };
		const int scarto = spostamento[g.fotogramma_riposo];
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

void titolo_controllo(HDC dc, RECT area, const char* titolo, const string& aiuto)
{
	RECT r = area;
	r.bottom = area.top;
	r.top -= pnt_s(21);
	area.top = r.top;
	if (!g.trascina && !g.scorre && sopra(area)) {
		// Sostituisci il titolo senza coprire il nome dell'oggetto.
		tema_suggerimento_oggetto(dc, pannello(0, 245, 262, 56), area.left, r.bottom, aiuto);
		return;
	}
	const auto font = pnt_font(11, true);
	constexpr UINT stile = DT_SINGLELINE | DT_CENTER | DT_VCENTER;
	OffsetRect(&r, 0, 1);
	pnt_scrivi(dc, r, titolo, tema_colore(C::OmbraEtichetta), font, stile);
	OffsetRect(&r, 0, -1);
	pnt_scrivi(dc, r, titolo, tema_colore(C::TestoChiaro), font, stile);
}

RECT controlli_livello(HDC dc, bool grafica)
{
	// Due cornici simmetriche, allineate al bordo inferiore del pulsante Refine.
	constexpr int x = 7, y = 280, larghezza = 68, altezza = 23;
	const auto& q = g.scelta;
	const RECT livello = cornice_controllo(dc, x, y, larghezza, altezza, grafica);
	if (grafica)
		titolo_controllo(dc, livello, "Target level", "Set the target refine level.");
	const bool rischio = g.scelta_conto.riga == q.riga && g.scelta_conto.livello == q.livello &&
	                     g.conto.gruppi && !tutti_garantiti(g.conto);
	const COLORREF colore = !livello_aumentato() ? tema_colore(C::NomeFornace) :
	                        rischio ? tema_colore(C::Rosso) : tema_colore(C::Garantito);
	const string numero = g.righe.empty() ? "--" : "+" + to_string(q.livello);
	pnt_scrivi(dc, livello, numero.c_str(), colore, pnt_font(12, true), DT_SINGLELINE | DT_CENTER | DT_VCENTER);
	for (int verso : { -1, 1 }) {
		const bool destra = verso > 0;
		const bool attiva = q.riga < g.righe.size() && !g.conferma && !g.inviata &&
		                    (destra ? q.livello < g.righe[q.riga].massimo : livello_aumentato());
		const RECT area = pannello(destra ? x + larghezza - 24 : x, y - 12, 24, 24);
		tema_freccia_orizzontale(dc, area, destra, attiva);
		if (attiva)
			g.aree.push_back({ area, Livello, verso });
	}
	return cornice_controllo(dc, 262 - x - larghezza, y, larghezza, altezza, grafica);
}

void disegna_moneta(HDC dc, RECT r)
{
	const auto* base = pnt_pezzo_ui("^refining_renewal\\bt_refining_normal");
	if (!base || base->w != 96 || base->h != 48)
		return;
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

int bordo_esagono(int y)
{
	return (std::max({0, 11 - y, y - 34}) * 19 + 5) / 11;
}

const PntIcona* esagono_materiale()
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

void oggetto_fornace(HDC dc, uint32_t id, int numero)
{
	const RECT icona = pannello(119, 195, 24, 24);
	tema_icona(dc, icona, oggetto_icona(id));
	if (numero > 0)
		quantita_icona(dc, icona, to_string(numero));
}

string etichetta_raffina()
{
	return g.conto.totale > 1 ? "Refine " + to_string(g.conto.totale) + " ea." : "Refine";
}

void scritta_raffina(HDC dc, bool spento)
{
	const RECT azione = pannello(86, 254, 90, 18);
	const string etichetta_azione = etichetta_raffina();
	int carattere = 12;
	while (carattere > 10 && pnt_larghezza_testo(dc, etichetta_azione.c_str(), pnt_font(carattere, true)) > azione.right - azione.left)
		--carattere;
	const auto font = pnt_font(carattere, true);
	const COLORREF colore = spento ? tema_colore(C::RefineSpento) : tema_colore(C::Refine);
	constexpr UINT stile = DT_SINGLELINE | DT_VCENTER;
	if (spento || g.conto.totale <= 1) {
		pnt_scrivi(dc, azione, etichetta_azione.c_str(), colore, font, stile | DT_CENTER);
		return;
	}
	RECT testo = azione;
	testo.left += (azione.right - azione.left - pnt_larghezza_testo(dc, etichetta_azione.c_str(), font)) / 2;
	pnt_scrivi(dc, testo, "Refine", colore, font, stile);
	testo.left += pnt_larghezza_testo(dc, "Refine ", font);
	const string numero = to_string(g.conto.totale);
	pnt_scrivi(dc, testo, numero.c_str(), tema_colore(C::Rosso), font, stile);
	testo.left += pnt_larghezza_testo(dc, numero.c_str(), font);
	pnt_scrivi(dc, testo, " ea.", colore, font, stile);
}

void etichetta_fornace(HDC dc, RECT titolo, const string& nome, C colore, int px, const PntIcona* sfondo)
{
	const int spazio = titolo.right - titolo.left;
	HFONT font = nullptr;
	int larghezza = 0;
	// Misura una sola volta per carattere, conservando il grassetto se possibile.
	for (auto f : { pnt_font(px, true), pnt_font(11, true), pnt_font(11, false), pnt_font(10, false) }) {
		font = f;
		larghezza = pnt_larghezza_testo(dc, nome.c_str(), font);
		if (larghezza <= spazio)
			break;
	}
	const auto taglio = larghezza > spazio ? seconda_riga(dc, nome, font, spazio) : string::npos;
	if (taglio != string::npos)
		titolo.top = titolo.bottom - pnt_s(24);
	if (sfondo) {
		RECT fascia = pannello(8, 226, 246, 16);
		if (taglio != string::npos)
			fascia = titolo;
		const int ampiezza = std::clamp<int>(larghezza + pnt_s(30), pnt_s(150), fascia.right - fascia.left);
		pnt_disegna_pezzo(dc, (fascia.left + fascia.right - ampiezza) / 2, fascia.top, ampiezza, fascia.bottom - fascia.top, sfondo);
	}
	const auto scrivi = [&](RECT r, const string& testo) {
		pnt_scrivi(dc, r, testo.c_str(), tema_colore(colore), font, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_END_ELLIPSIS);
	};
	if (taglio == string::npos)
		scrivi(titolo, nome);
	else {
		RECT sopra = titolo;
		sopra.bottom = titolo.top = (titolo.top + titolo.bottom) / 2;
		scrivi(sopra, nome.substr(0, taglio));
		scrivi(titolo, nome.substr(taglio + (nome[taglio] == ' ')));
	}
}

void nome_fornace(HDC dc, const PntIcona* sfondo)
{
	if (g.righe.empty())
		return;
	const auto& voce = g.righe[g.scelta.riga];
	const string oggetto = "+" + to_string(voce.livello) + " " + nome_equipaggiamento(voce, true);
	const RECT titolo = sfondo ? pannello(8, 228, 246, 17) : pannello(24, 0, 214, 25);
	etichetta_fornace(dc, titolo, oggetto, C::NomeFornace, 12, sfondo);
}

bool fornace(HDC dc, bool manca_materiale)
{
	const auto& p = g.conto;
	const bool riposo_senza_costi = !p.gruppi && !p.materiali;
	if ((!riposo_senza_costi && (p.gruppi != 1 || p.materiali != 1)) ||
	    (!g.righe.empty() && g.scelta_conto.riga >= g.righe.size()))
		return false;

	static const char* const fotogrammi[] = {
		"^refining_renewal\\bg_refining_wait_00", "^refining_renewal\\bg_refining_wait_01",
		"^refining_renewal\\bg_refining_wait_02", "^refining_renewal\\bg_refining_wait_03"
	};
	const auto* base = pnt_pezzo_ui(fotogrammi[0]);
	const auto* selezione = esagono_materiale();
	const RECT pulsante = pannello(83, 245, 96, 48);
	const bool attivo = !g.conferma && !g.inviata && preventivo_pronto();
	const bool spento = g.inviata || (!g.conferma && !attivo && !(g.attesa && p.codice));
	const auto* bottone = pnt_pezzo_ui(spento ? "^refining_renewal\\bt_refining_disable" :
	                                  g.conferma ? "^refining_renewal\\bt_refining_press" :
	                                  "^refining_renewal\\bt_refining_normal");
	if (!base || !selezione || !bottone || base->w != 262 || base->h != 301)
		return false;
	g.fotogramma_riposo = riposo(GetTickCount());
	const auto* fuoco = pnt_pezzo_ui(fotogrammi[g.fotogramma_riposo]);
	if (!fuoco || fuoco->w != base->w || fuoco->h != base->h)
		fuoco = base;
	// Lo sfondo a riposo non contiene gli slot per i materiali alternativi.
	auto pezzo = [&](const PntIcona* immagine, int x, int y, int w, int h) {
		RECT r = pannello(x, y, w, h);
		pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, immagine);
	};
	pezzo(fuoco, 0, 0, 262, 301);
	// Il contorno visibile misura 40 x 46, esclusi i margini trasparenti.
	const RECT materiale = pannello(110, 38, 42, 49);
	pezzo(selezione, 103, 31, selezione->w, selezione->h);
	const auto& m = p.costo[0];
	const auto id = g.righe.empty() ? 0 : g.righe[g.scelta.riga].id;
	const auto anteprima = g.minerali.find(id);
	const auto minerale = riposo_senza_costi && anteprima != g.minerali.end() ? anteprima->second : m.id;
	if (riposo_senza_costi)
		pnt_scrivi(dc, pannello(63, 11, 136, 21), "Success --%", tema_colore(C::TitoloFornace), pnt_font(12, true), DT_SINGLELINE | DT_CENTER | DT_VCENTER);
	else
		percentuale_fornace(dc, p.da[0]);
	if (minerale)
		tema_icona(dc, pannello(119, 51, 24, 24), oggetto_icona(minerale));
	if (id)
		oggetto_fornace(dc, id, p.totale);
	// Targhette sfumate per la quantita' e il nome sui bordi scuri della fornace.
	auto crea_targhetta = [](int opacita) {
		PntIcona t{ 246, 1, {} };
		for (int i = 0; i < t.w; ++i)
			t.pixel.push_back(0x01010101u * std::min({ opacita, i * 4, (t.w - 1 - i) * 4 }));
		return t;
	};
	static const PntIcona targhetta = crea_targhetta(200);
	static const PntIcona targhetta_nome = crea_targhetta(235);
	const bool mostra_scorta = g.scorte && !riposo_senza_costi;
	const string scorta = mostra_scorta ? to_string(p.disponibili[0]) : "";
	string richiesti;
	if (riposo_senza_costi) {
		const auto scorta_ore = g.scorte_minerali.find(minerale);
		richiesti = scorta_ore != g.scorte_minerali.end() ? to_string(scorta_ore->second) : "--";
	} else
		richiesti = (mostra_scorta ? "/" : "x") + to_string(m.numero);
	pezzo(&targhetta, 66, 86, 130, 15);
	RECT quantita = pannello(66, 85, 130, 17);
	int px_ore = 12;
	const string conteggio = scorta + richiesti;
	while (px_ore > 10 && pnt_larghezza_testo(dc, conteggio.c_str(), pnt_font(px_ore, false)) > quantita.right - quantita.left)
		--px_ore;
	const int larghezza = pnt_larghezza_testo(dc, scorta.c_str(), pnt_font(px_ore, false));
	const int totale = larghezza + pnt_larghezza_testo(dc, richiesti.c_str(), pnt_font(px_ore, false));
	quantita.left += (quantita.right - quantita.left - totale) / 2;
	if (mostra_scorta) {
		testo(dc, quantita, scorta, p.disponibili[0] < m.numero ? C::Rosso : C::Testo, px_ore);
		quantita.left += larghezza;
	}
	testo(dc, quantita, richiesti, !g.scorte && manca_materiale ? C::Rosso : C::Testo, px_ore);
	nome_fornace(dc, &targhetta_nome);

	pnt_disegna_pezzo(dc, pulsante.left, pulsante.top, pulsante.right - pulsante.left, pulsante.bottom - pulsante.top, bottone);
	scritta_raffina(dc, spento);
	const string costo = !id || (riposo_senza_costi && (*p.errore || g.attesa)) ? "--" : to_string(p.zeny);
	const RECT prezzo = pannello(107, 272, 59, 16);
	const int px = pnt_larghezza_testo(dc, costo.c_str(), pnt_font(13, true)) > prezzo.right - prezzo.left ? 11 : 13;
	pnt_scrivi(dc, prezzo, costo.c_str(), tema_colore(C::TestoChiaro), pnt_font(px, true), DT_VCENTER | DT_SINGLELINE | DT_RIGHT);
	if (attivo)
		g.aree.push_back({ pulsante, Raffina });

	if (minerale && !g.trascina && !g.scorre && sopra(materiale))
		tema_suggerimento_oggetto(dc, pannello(0, 0, 262, 301), materiale.left, materiale.top, nome(minerale));

	return true;
}

// Anche senza le bitmap del client, o con un preventivo misto, ogni costo resta consultabile.
void tabella_costi(HDC dc, bool manca_materiale)
{
	const auto& p = g.conto;
	tema_intestazione(dc, pannello(0, 0, 262, 25));
	nome_fornace(dc, nullptr);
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
			probabilita(dc, pannello(167, y, 88, 37), a, DT_RIGHT);
		} else {
			const auto& m = p.costo[i - p.gruppi];
			tema_icona(dc, pannello(6, y + 6, 24, 24), oggetto_icona(m.id));
			const C c = manca_materiale && p.materiali == 1 ? C::Rosso : C::Testo;
			testo(dc, pannello(36, y, 151, 37), nome(m.id), c, 13);
			testo(dc, pannello(188, y, 67, 37), "x" + to_string(m.numero), c, 13, true, DT_RIGHT);
		}
	}
	pagine(dc, X_FORNACE + 65, Y_CORPO + 215, g.dettaglio, (n + DETTAGLI - 1) / DETTAGLI, Dettaglio);
	testo(dc, pannello(6, 242, 176, 22), "Cost: " + to_string(p.zeny) + " Zeny", C::Testo, 13, true, DT_CENTER);
	if (!g.conferma) {
		const RECT pulsante = pannello(78, 268, 104, 24);
		tasto(dc, pulsante, etichetta_raffina(), Raffina, 0, preventivo_pronto());
	}
}

bool grafica_fornace(HDC dc, const char* nome, RECT r)
{
	const auto* bmp = pnt_pezzo_ui(nome);
	if (!bmp)
		return false;
	pnt_disegna_pezzo(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, bmp);
	return true;
}

void aiuto_tassi(HDC dc, bool aggiorna)
{
	const auto& p = g.conto;
	if (!p.livello_equip || g.scelta.riga >= g.righe.size())
		return;
	const RECT pulsante = pannello(220, 12, 18, 18);
	const bool mostra = !g.trascina && !g.scorre && sopra(pulsante);
	tema_bottone(dc, pulsante, "", mostra ? PntStato::Sopra : PntStato::Normale, false);
	pnt_scrivi(dc, pulsante, "?", tema_colore(C::TitoloFornace), pnt_font(12, true), DT_SINGLELINE | DT_CENTER | DT_VCENTER);
	if (!mostra)
		return;

	const auto& v = g.righe[g.scelta.riga];
	const bool totale = !aggiorna && p.gruppi == 1 && g.scelta_conto.livello == g.scelta.livello;
	const int righe = v.massimo > 10 ? (v.massimo + 1) / 2 : v.massimo;
	const int w = v.massimo > 10 ? 246 : 188;
	const int x = 250 - w, y = 34, passo = 14, fondo = y + 23 + righe * passo;
	const RECT r = pannello(x, y, w, fondo - y + (totale ? 26 : 6));
	tema_ombra(dc, r);
	pnt_riempi(dc, r, tema_colore(C::Aiuto));
	pnt_bordo(dc, r, tema_colore(C::Bordo));
	const string tipo = v.categoria == rete::Arma ? "Weapon Lv. " + to_string(p.livello_equip) : "Armor";
	testo(dc, pannello(x + 8, y + 3, w - 16, 17), tipo, C::Testo, 13, true);
	testo(dc, pannello(x + 8, y + 3, w - 16, 17), "Per step", C::Testo, 13, true, DT_RIGHT);
	auto intervallo = [](int da, int a) { return "+" + to_string(da) + " to +" + to_string(a); };
	for (int i = 0; i < v.massimo; ++i) {
		const int sx = x + 8 + (i / righe) * 120;
		const int sy = y + 23 + (i % righe) * passo;
		const int larghezza = v.massimo > 10 ? 110 : w - 16;
		const bool incluso = i >= v.livello && i < g.scelta.livello;
		if (incluso)
			pnt_riempi(dc, pannello(sx - 4, sy, larghezza + 8, passo), tema_colore(C::AiutoRiga));
		const RECT linea = pannello(sx, sy, larghezza, passo);
		char tasso[16] = "--";
		if (p.tassi[i] <= 10000)
			std::snprintf(tasso, sizeof(tasso), "%.4g%%", p.tassi[i] / 100.0);
		testo(dc, linea, intervallo(i, i + 1), C::Testo, 13, incluso);
		testo(dc, linea, tasso, C::Testo, 13, incluso, DT_RIGHT);
	}
	if (totale) {
		const RECT linea = pannello(x + 8, fondo + 6, w - 16, 16);
		tema_separatore(dc, linea.left, linea.right, pannello(x, fondo + 3, w, 1).top);
		testo(dc, linea, "Total " + intervallo(v.livello, g.scelta.livello), C::Testo, 13, true);
		testo(dc, linea, p.da[0].probabilita, C::Arancio, 13, true, DT_RIGHT);
	}
}

void dettagli(HDC dc, bool aggiorna, bool manca_materiale)
{
	const auto& p = g.conto;
	const bool grafica = fornace(dc, manca_materiale);
	if (!grafica)
		tabella_costi(dc, manca_materiale);
	const RECT tutte = controlli_livello(dc, grafica);

	// Il server conta le copie compatibili anche nel preventivo singolo.
	const bool stessa_riga = p.sessione && g.scelta_conto.riga == g.scelta.riga;
	const bool attiva = stessa_riga && p.compatibili > 1 && !g.conferma && !g.inviata;
	const string quantita = stessa_riga && p.compatibili ? "All (" + to_string(p.compatibili) + ")" : "All";
	if (grafica)
		titolo_controllo(dc, tutte, "Quantity", !stessa_riga || !p.compatibili || g.righe.empty() ? "Refine all matching items." :
			p.compatibili == 1 ? "Only one matching item." :
			"Refine all " + to_string(p.compatibili) + " matching items.");
	RECT label = tutte;
	OffsetRect(&label, 0, 1);
	int px = 12;
	while (px > 9 && pnt_larghezza_testo(dc, quantita.c_str(), pnt_font(px, true)) > tutte.right - tutte.left - pnt_s(23))
		--px;
	label.left = (tutte.left + tutte.right - pnt_s(13) - pnt_larghezza_testo(dc, quantita.c_str(), pnt_font(px, true))) / 2;
	if (const auto* icona = pnt_pezzo_ui(g.scelta.tutte ? "^tipbox\\checkbox_check" : "^tipbox\\checkbox")) {
		const int lato = pnt_s(10);
		pnt_disegna_pezzo(dc, label.left, (label.top + label.bottom - lato) / 2, lato, lato, icona);
		label.left += lato + pnt_s(3);
	} else {
		tema_spunta(dc, label, "", g.scelta.tutte, false);
		label.left += std::max(pnt_s(16), 14 * pnt_k()) + pnt_s(2);
	}
	const C colore = attiva || g.scelta.tutte ? C::Testo : C::Debole;
	testo(dc, label, quantita, colore, px, g.scelta.tutte);
	if (attiva)
		g.aree.push_back({ tutte, Copie });

	const RECT stato = box(5, Y_STATO + 2, X_FORNACE - 10, 27);
	const bool rischio = p.gruppi && !tutti_garantiti(p);
	if (aggiorna)
		testo(dc, stato, "Updating quote...", C::Debole, 13, false, DT_CENTER);
	else if (*p.errore && !manca_materiale && p.gruppi)
		pnt_scrivi(dc, stato, p.errore, tema_colore(C::Rosso), pnt_font(13, true), DT_CENTER | DT_VCENTER | DT_WORDBREAK);
	if (g.conferma && !g.inviata && g.con_carte) {
		consenso_carte(dc);
	} else if (rischio) {
		grafica_fornace(dc, "^refining_renewal\\ico_notice", box(6, Y_AZIONI + 8, 14, 13));
		const char* avviso = "Equipment and slotted cards will disappear when refine fails.";
		const RECT r = box(24, Y_PULSANTI, W - (g.conferma ? 178 : 122), 24);
		int px = 12;
		while (px > 9 && pnt_larghezza_testo(dc, avviso, pnt_font(px, false)) > r.right - r.left)
			--px;
		pnt_scrivi(dc, r, avviso, tema_colore(C::Avviso), pnt_font(px, false), DT_SINGLELINE | DT_VCENTER);
	} else if (!aggiorna && !p.gruppi && *p.errore && !manca_materiale) {
		testo(dc, box(10, Y_PULSANTI, W - 110, 24), p.errore, C::Rosso, 12);
	} else if (!*p.errore || manca_materiale) {
		testo(dc, box(10, Y_PULSANTI, W - 168, 24), "You keep unused ore and Zeny.", C::Testo, 13);
	}
	if (grafica && stessa_riga)
		aiuto_tassi(dc, aggiorna);
}

// Un colpo per l'intero lotto. Se il server tarda, resta sull'ultimo fotogramma
// del colpo. Solo una risposta valida puo' scegliere la sequenza finale.
int fotogramma(DWORD ora)
{
	if (!g.inviata || (!g.risultato.sessione && !g.esito.empty()))
		return -1;
	const DWORD trascorso = ora - g.inizio_colpo;
	if (trascorso < DURATA_COLPO)
		return static_cast<int>(trascorso / PASSO_MS);
	if (!g.risultato.sessione)
		return INIZIO_ESITO - 1;
	const DWORD passo = (ora - g.inizio_esito) / PASSO_MS;
	// Mostra la scritta una volta sola, poi ripeti la fiamma (11-14) o il fumo (17-18).
	const bool successo = g.risultato.riuscite != 0;
	const bool misto = successo && g.risultato.riuscite < g.conto.totale;
	const DWORD inizio = successo ? 11 : 17;
	// I lotti misti partono dopo la scritta SUCCESS, dal fotogramma 9.
	const DWORD indice = passo + (misto ? 9 : 0);
	const DWORD frame = indice < inizio ? indice : inizio + (indice - inizio) % (successo ? 4 : 2);
	return INIZIO_ESITO + static_cast<int>(frame);
}

// L'esagono arancione e' incorporato nella serie B.
// Il secondo colpo contiene lo stesso minerale blu senza il materiale opzionale.
void copri_esagono(HDC dc, int frame)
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
bool primo_impatto(HDC dc, int fase)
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

void colpo(HDC dc)
{
	char file[96];
	// Dal secondo colpo i fotogrammi sono comuni.
	if (g.fotogramma < 3)
		std::snprintf(file, sizeof(file), "^refining_renewal\\bg_refining_wait_%02d", g.fotogramma);
	else
		std::snprintf(file, sizeof(file), "^refining_renewal\\bg_refining%s_process_%02d",
		              g.fotogramma < 9 ? "B" : "", g.fotogramma);
	const bool impatto = g.fotogramma == 7 || g.fotogramma == 8;
	const bool disegnato = impatto ? primo_impatto(dc, g.fotogramma - 7)
	                              : grafica_fornace(dc, file, pannello(0, 0, 262, 301));
	if (!disegnato)
		grafica_fornace(dc, "^refining_renewal\\bg_refining_wait_00", pannello(0, 0, 262, 301));
	else if (g.fotogramma < 7)
		copri_esagono(dc, g.fotogramma);
	if (g.fotogramma < 4 && g.conto.gruppi == 1)
		percentuale_fornace(dc, g.conto.da[0]);
	oggetto_fornace(dc, g.righe[g.scelta.riga].id, g.conto.totale);
	grafica_fornace(dc, "^refining_renewal\\bt_refining_disable", pannello(83, 245, 96, 48));
	scritta_raffina(dc, true);
}

void azione_esito(HDC dc, bool indietro, bool successo)
{
	const auto& p = g.preventivo_prossimo;
	if (!indietro && g.anteprima && p.gruppi == 1) {
		const RECT area = pannello(140, 250, 101, 50);
		const bool attivo = p.codice != 0;
		grafica_fornace(dc, attivo ? "^refining_renewal\\bt_refining_again_success_normal" :
		                            "^refining_renewal\\bt_refining_again_success_disable", area);
		const auto colore = attivo ? C::Testo : C::Debole;
		testo(dc, pannello(142, 256, 97, 16), "Refine", colore, 13, true, DT_CENTER);
		testo(dc, pannello(142, 271, 97, 13), string("Rate : ") + p.da[0].probabilita, colore, 11, false, DT_CENTER);
		pnt_scrivi(dc, pannello(144, 285, 93, 14), to_string(p.zeny).c_str(), tema_colore(C::TestoChiaro),
		           pnt_font(12, true), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		if (attivo && !g.conferma_prossima)
			g.aree.push_back({ area, Raffina });
		return;
	}
	const RECT r = pannello(indietro ? 18 : 140, 250, 101, 38);
	const bool attivo = indietro ? (g.risultato.ritorno && !g.ritorno) : successo;
	const char* etichetta = indietro ? (g.ritorno ? "Loading..." : "Back") : (successo ? "Close" : "Refine");
	const Azione azione = indietro ? (g.conferma_prossima ? Indietro : Ritorno) : Chiudi;
	char file[96];
	std::snprintf(file, sizeof(file), "^refining_renewal\\bt_refining_return_%s_%s",
	              successo ? "success" : "fail", indietro && g.ritorno ? "press" : "normal");
	if (grafica_fornace(dc, file, r)) {
		const COLORREF colore = attivo ? tema_colore(C::Testo) : tema_colore(C::EsitoSpento);
		pnt_scrivi(dc, r, etichetta, colore, pnt_font(13, true), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	} else
		tema_bottone(dc, r, etichetta, attivo ? PntStato::Normale : PntStato::Spento, false);
	if (attivo)
		g.aree.push_back({ r, azione });
}

void esito_fornace(HDC dc)
{
	const int riuscite = g.risultato.riuscite;
	const bool misto = riuscite && riuscite < g.conto.totale;
	const int indice = g.fotogramma - INIZIO_ESITO;
	char file[96];
	std::snprintf(file, sizeof(file), "^refining_renewal\\bg_refining_%s_%02d", riuscite ? "success" : "fail", indice);
	if (!grafica_fornace(dc, file, pannello(0, 0, 262, 301)))
		grafica_fornace(dc, "^refining_renewal\\bg_refining_wait_00", pannello(0, 0, 262, 301));
	else if (const auto* sfondo = pnt_pezzo_ui(file); !g.preventivo_prossimo.gruppi && sfondo && sfondo->w == 262 && sfondo->h == 301) {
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
	const string livello = "+" + to_string(g.scelta.livello);
	testo(dc, pannello(62, 9, 138, 21), misto ? "Mixed results" : riuscite ? "Upgrade success!" : "Upgrade failed!",
	      C::Testo, 13, true, DT_CENTER);
	string descrizione = g.conto.totale == 1 ? "The item has been destroyed." : "All items have been destroyed.";
	auto voce = g.righe[g.scelta.riga];
	oggetto_fornace(dc, voce.id, riuscite ? riuscite : g.conto.totale);
	if (riuscite) {
		// Le vecchie risposte aggregate non identificano le copie riuscite.
		if (g.risultato.carte_uniformi)
			memcpy(voce.carte, g.risultato.carte, sizeof(voce.carte));
		const bool uniforme = g.conto.totale == 1 || g.risultato.carte_uniformi;
		descrizione = livello + " " + (uniforme ? nome_equipaggiamento(voce, true) : nome(voce.id));
	}
	etichetta_fornace(dc, pannello(6, 229, 250, 18), descrizione, C::Testo, 13, nullptr);
	azione_esito(dc, true, riuscite != 0);
	azione_esito(dc, false, riuscite != 0);
}

void risultati(HDC dc)
{
	esito_fornace(dc);
	const auto& p = g.conto;
	const auto& e = g.risultato;
	tema_barra_azioni(dc, box(0, Y_AZIONI, W, H - Y_AZIONI), true);
	if (!e.riuscite)
		pulsante_annulla(dc);
	tema_intestazione(dc, box(1, Y_CORPO, X_FORNACE - 1, 25));
	const auto& prossimo = g.preventivo_prossimo;
	const bool ripeti = g.anteprima && prossimo.gruppi == 1 && prossimo.materiali == 1;
	if (ripeti && (g.conferma_prossima || p.materiali <= 1)) {
		const auto& ore = prossimo.costo[0];
		const string costo = "Next +" + to_string(g.prossima.livello) + ": " + to_string(ore.numero) + " x " + nome(ore.id);
		testo(dc, box(5, Y_STORICO - 18, 179, 18), costo, C::Testo, 12, true);
	}
	if (g.conferma_prossima) {
		testo(dc, box(5, Y_CORPO, 179, 25), "Refine +" + to_string(g.scelta.livello) + " to +" +
		      to_string(g.prossima.livello), C::Testo, 13, true);
		testo(dc, box(5, Y_LISTA + 3, 179, 18), string("Success ") + prossimo.da[0].probabilita, C::Testo, 12);
		testo(dc, box(5, Y_LISTA + 21, 179, 18), "Cost: " + to_string(prossimo.zeny) + " Zeny", C::Testo, 12);
		testo(dc, box(5, Y_LISTA + 41, 179, 17), "Failure destroys the item", C::Rosso, 12, true);
		testo(dc, box(5, Y_LISTA + 58, 179, 17), "and all slotted cards.", C::Rosso, 12, true);
		if (g.con_carte)
			consenso_carte(dc);
		else
			testo(dc, box(6, Y_PULSANTI, W - 162, 24), "Confirm the next refinement?", C::Testo, 12);
		pulsanti_conferma(dc);
	} else {
		const auto& voce = g.righe[g.scelta.riga];
		testo(dc, box(5, Y_CORPO, 61, 25), "Total " + to_string(p.totale), C::Testo, 12, true);
		testo(dc, box(65, Y_CORPO, 119, 25), "Refine +" + to_string(voce.livello) + " to +" + to_string(g.scelta.livello), C::Testo, 13, true, DT_RIGHT);
		testo(dc, box(6, Y_PULSANTI, 38, 24), "Total:", C::Testo, 12, true);
		testo(dc, box(46, Y_PULSANTI, 96, 24), "Succeeded " + to_string(e.riuscite), C::Verde, 12);
		testo(dc, box(142, Y_PULSANTI, 96, 24), "Destroyed " + to_string(p.totale - e.riuscite), C::Rosso, 12);
		const int y_materiale = Y_LISTA + 4;
		if (g.dettaglio < p.materiali) {
			const int i = g.dettaglio;
			const auto& m = p.costo[i];
			tema_icona(dc, box(6, y_materiale + 3, 24, 24), oggetto_icona(m.id));
			testo(dc, box(35, y_materiale, 149, 15), nome(m.id), C::Testo, 13);
			testo(dc, box(35, y_materiale + 15, 149, 15), to_string(e.usati[i]) + " used   " + to_string(m.numero - e.usati[i]) + " kept",
			      C::Testo, 12);
		} else
			testo(dc, box(5, y_materiale, 179, 24), "No materials required.", C::Debole, 13);
		pagine(dc, 29, y_materiale + 30, g.dettaglio, p.materiali, Dettaglio);
		if (g.mostra_zeny) {
			const int y = y_materiale + (p.materiali > 1 ? 57 : 39);
			disegna_moneta(dc, box(10, y, 16, 14));
			testo(dc, box(35, y, 35, 15), "Zeny", C::Testo, 13);
			char importo[40];
			pnt_numero(importo, sizeof(importo), e.zeny_spesi);
			const string spesi = string(importo) + " spent";
			pnt_numero(importo, sizeof(importo), p.zeny - e.zeny_spesi);
			const string tenuti = string(importo) + " kept";
			const string totale = spesi + "   " + tenuti;
			const RECT r = box(35, y + 15, 149, 15);
			if (pnt_larghezza_testo(dc, totale.c_str(), pnt_font(12, false)) <= r.right - r.left) {
				testo(dc, r, totale, C::Testo, 12);
			} else {
				const RECT prima = box(65, y, 119, 15);
				const int font = pnt_larghezza_testo(dc, spesi.c_str(), pnt_font(12, false)) <= prima.right - prima.left ? 12 : 11;
				testo(dc, prima, spesi, C::Testo, font, false, DT_RIGHT);
				testo(dc, r, tenuti, C::Testo, font, false, DT_RIGHT);
			}
		}
	}

	constexpr int intestazione = Y_STORICO + 26;
	constexpr int inizio = intestazione + 26;
	constexpr int altezza = (Y_AZIONI - inizio) / RIGHE_ESITO;
	const int n = static_cast<int>(g.livelli.size());
	tema_intestazione(dc, box(1, Y_STORICO, X_FORNACE - 1, 26));
	testo(dc, box(9, Y_STORICO, 138, 26), "Refinement history", C::Testo, 13, true);
	pagine(dc, 222, Y_PULSANTI, g.pagina_esito, (n + RIGHE_ESITO - 1) / RIGHE_ESITO, PaginaEsito);
	if (!n) {
		testo(dc, box(5, intestazione + 3, 179, 26), "All upgrades were successful.", C::Verde, 13);
		return;
	}
	testo(dc, box(5, intestazione, 64, 22), "Attempted", C::Debole, 13);
	testo(dc, box(69, intestazione, 52, 22), "Success", C::Debole, 13, false, DT_RIGHT);
	testo(dc, box(121, intestazione, 63, 22), "Destroyed", C::Debole, 12, false, DT_RIGHT);
	for (int j = 0; j < RIGHE_ESITO; ++j) {
		const int i = g.pagina_esito * RIGHE_ESITO + j;
		if (i >= n)
			break;
		const int k = g.livelli[i], y = inizio + j * altezza;
		tema_riga(dc, box(1, y, X_FORNACE - 1, altezza), j, false);
		testo(dc, box(5, y, 64, altezza), "+" + to_string(k + 1), C::Testo, 13, true);
		testo(dc, box(69, y, 52, altezza), to_string(e.raggiunte[k]), C::Verde, 13, true, DT_RIGHT);
		testo(dc, box(121, y, 63, altezza), to_string(e.rotte[k]), C::Rosso, 13, true, DT_RIGHT);
	}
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
	g.fotogramma_riposo = -1;
	g.fotogramma = fotogramma(GetTickCount());
	if (g.fotogramma >= 0) {
		if (g.fotogramma >= INIZIO_ESITO) {
			risultati(dc);
			return;
		}
		colpo(dc);
		controlli(dc, g.con_carte);
		tema_barra_azioni(dc, box(0, Y_AZIONI, W, H - Y_AZIONI), true);
		return;
	}

	tema_barra_azioni(dc, box(0, Y_AZIONI, W, H - Y_AZIONI), true);
	if (!g.esito.empty() && !g.righe.empty()) {
		const auto& s = g.esito;
		size_t a = s.find('\n');
		testo(dc, box(10, 115, W - 20, 40), nome(g.righe[g.scelta.riga].id), C::Accento, 20, true, DT_CENTER);
		tema_campo(dc, box(8, 153, W - 16, 145), false);
		testo(dc, box(13, a == string::npos ? 203 : 178, W - 26, 44), s.substr(0, a), C::Testo, 18, true, DT_CENTER);
		if (a != string::npos)
			testo(dc, box(13, 228, W - 26, 44), s.substr(a + 1), C::Testo, 18, true, DT_CENTER);
		tasto(dc, pulsante_piede(0), "Close", Chiudi);
		return;
	}

	const bool aggiorna = g.attesa && livello_aumentato() && GetTickCount() - g.inizio_attesa >= 150;
	const bool manca_materiale = !aggiorna && g.conto.manca_materiale;
	dettagli(dc, aggiorna, manca_materiale);
	controlli(dc, aggiorna || (g.conto.gruppi && *g.conto.errore && !manca_materiale));
	if (g.righe.empty())
		tasto(dc, pulsante_piede(0), "Close", Chiudi);
	else if (g.conferma)
		pulsanti_conferma(dc);
	else
		pulsante_annulla(dc);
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
	pnt_ridisegna(raffina_disegna);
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
		case Categoria: {
			ordina_inventario(g.categoria == a.valore ? rete::Sconosciuta : static_cast<rete::Categoria>(a.valore));
			const auto pos = std::find(g.ordine.begin(), g.ordine.end(), q.riga);
			if (pos != g.ordine.end()) {
				g.prima = std::min(static_cast<int>(pos - g.ordine.begin()), limite_inventario());
			} else {
				seleziona(g.ordine.front());
			}
			break;
		}
		case Scorri:
			g.prima = std::clamp(g.prima + a.valore, 0, limite_inventario());
			break;
		case Cursore:
			g.scorre = true;
			g.corsa = a.valore;
			g.presa = y - MulDiv(g.prima, g.corsa, limite_inventario());
			return;
		case Dettaglio: g.dettaglio = a.valore; break;
		case Ritorno:
			if (g.ritorno || !g.risultato.ritorno)
				return;
			if (g.anteprima && !g.aggiorna_ritorno) {
				apri_ritorno(false);
				break;
			}
			g.anteprima = false;
			g.aggiornate.clear();
			g.ritorno = pnt_manda(rete::CZ_RITORNO, &g.risultato.ritorno, sizeof(g.risultato.ritorno));
			if (!g.ritorno) {
				g.risultato = {};
				g.esito = "Connection lost. Talk to the refiner again.";
			}
			break;
		case PaginaEsito: g.pagina_esito = a.valore; break;
		case Riga:
			seleziona(a.valore);
			break;
		case Livello: seleziona(q.riga, q.livello + a.valore); break;
		case Copie:
			q.tutte = !q.tutte;
			chiedi();
			break;
		case Indietro:
			g.conferma_prossima = false;
			g.conferma = false;
			g.carte_accettate = false;
			break;
		case AccettaCarte:
			g.carte_accettate = !g.carte_accettate;
			break;
		case Raffina:
			if (g.anteprima && g.preventivo_prossimo.codice) {
				// Conserva l'esito finche' il giocatore non conferma il prossimo tentativo.
				if (!tutti_garantiti(g.preventivo_prossimo)) {
					g.conferma_prossima = true;
					g.con_carte = g.preventivo_prossimo.con_carte;
					g.carte_accettate = false;
					break;
				}
				apri_ritorno(true);
			}
			if (g.inviata || !preventivo_pronto())
				return;
			g.conferma = true;
			g.carte_accettate = false;
			g.con_carte = false;
			if (!tutti_garantiti(g.conto)) {
				g.con_carte = g.conto.con_carte;
				break;
			}
			[[fallthrough]];
		case Conferma: {
			if (!conferma_pronta())
				return;
			const bool consenso = g.carte_accettate;
			if (g.conferma_prossima) {
				apri_ritorno(true);
				g.conferma = true;
			}
			rete::Conferma c{ q.sessione, g.conto.codice, static_cast<uint8_t>(consenso) };
			g.inizio_colpo = GetTickCount();
			g.inviata = true;
			if (!pnt_manda(rete::CZ_CONFERMA, &c, g.protocollo_consenso ? sizeof(c) : offsetof(rete::Conferma, consenso_carte)))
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
	} else if (tipo == rete::ZC_COPIE && g.aperta) {
		rete::Posizioni p = {};
		const int base = offsetof(rete::Posizioni, copie);
		if (n <= base || n > sizeof(p) || (n - base) % sizeof(p.copie[0]))
			return;
		memcpy(&p, dati, n);
		const bool prossima = g.anteprima && p.sessione == g.risultato.ritorno;
		if (!prossima && p.sessione != g.scelta.sessione)
			return;
		const auto& righe = prossima ? g.aggiornate : g.righe;
		const int numero = (n - base) / sizeof(p.copie[0]);
		for (int i = 0; i < numero; ++i)
			if (p.copie[i].riga < righe.size() && p.copie[i].posizione)
				g.copie.emplace_back(p.copie[i].posizione, p.copie[i].riga);
		if (prossima)
			prepara_prossima();
	} else if (tipo == rete::ZC_PREVENTIVO && (g.attesa || (g.anteprima && g.ritorno)) &&
	           (n == sizeof(rete::Riepilogo) || n == offsetof(rete::Riepilogo, garantito) ||
	            n == offsetof(rete::Riepilogo, livello_equip) ||
	            n == offsetof(rete::Riepilogo, disponibili))) {
		rete::Riepilogo p = {};
		memcpy(&p, dati, n);
		const auto& richiesta = g.anteprima ? g.prossima : g.scelta;
		if (!richiesta.sessione || p.sessione != richiesta.sessione || p.gruppi > rete::LIVELLI || p.materiali > rete::LIVELLI)
			return;
		p.errore[sizeof(p.errore) - 1] = 0;
		for (auto& a : p.da)
			a.probabilita[sizeof(a.probabilita) - 1] = 0;
		const bool scorte = n >= offsetof(rete::Riepilogo, livello_equip);
		g.protocollo_consenso = n == sizeof(p);
		if (!g.protocollo_consenso) {
			// Prima della v13 il server non distingue carte e altre copie speciali.
			// Senza tassi numerici chiedi sempre conferma.
			p.con_carte = p.speciali != 0;
			p.garantito = n == offsetof(rete::Riepilogo, garantito) && p.gruppi == 1 &&
			              p.da[0].da < richiesta.livello && richiesta.livello <= rete::LIVELLI &&
			              std::all_of(p.tassi + p.da[0].da, p.tassi + richiesta.livello, [](uint16_t t) { return t == 10000; });
			for (int i = 0; scorte && i < p.materiali; ++i)
				p.manca_materiale |= p.disponibili[i] < p.costo[i].numero;
			p.scaduto = !std::strcmp(p.errore, rete::SCADUTO);
		}
		if (g.anteprima) {
			g.ritorno = false;
			if (p.gruppi == 1 && p.totale == 1 && p.da[0].da == g.scelta.livello && p.materiali == 1) {
				g.preventivo_prossimo = p;
				g.scorte = scorte;
			}
			pnt_ridisegna(raffina_disegna);
			return;
		}
		g.attesa = false;
		if (!g.aggiorna && g.scelta.riga < g.righe.size() && p.materiali == 1) {
			g.minerali[g.righe[g.scelta.riga].id] = p.costo[0].id;
			if (scorte)
				g.scorte_minerali[p.costo[0].id] = p.disponibili[0];
		}
		if (!g.aggiorna && !livello_aumentato()) {
			pnt_ridisegna(raffina_disegna);
			return;
		}
		// Il preventivo rifiutato non consuma la sessione. Conserva la selezione
		// e richiedi un nuovo preventivo solo al prossimo aumento del livello.
		if (!g.aggiorna && p.scaduto) {
			seleziona(g.scelta.riga, 0);
			pnt_ridisegna(raffina_disegna);
			return;
		}
		if (!g.aggiorna && g.scelta.tutte && p.compatibili == 1) {
			g.scelta.tutte = 0;
			g.aggiorna = true;
		}
		if (g.aggiorna)
			chiedi();
		else {
			g.conto = p;
			g.scorte = scorte;
			g.scelta_conto = g.scelta;
			g.dettaglio = 0;
		}
	} else if (tipo == rete::ZC_ESITO && g.inviata && g.esito.empty() &&
	           rete::dimensione_esito_valida(n)) {
		rete::Esito e = {};
		memcpy(&e, dati, n);
		if (e.sessione != g.scelta.sessione)
			return;
		e.testo[sizeof(e.testo) - 1] = 0;
		// La conferma e' monouso: non ripeterla ne' mostrare un esito vuoto.
		if (!std::strcmp(e.testo, rete::SCADUTO)) {
			raffina_chiudi();
			return;
		}
		g.esito = e.testo;
		// Con un server precedente o in caso di errore resta il riepilogo testuale.
		int totale = e.riuscite;
		for (int k = 0; k < g.scelta.livello; ++k)
			totale += e.rotte[k];
		bool valido = totale && totale == g.conto.totale;
		for (int i = 0; i < g.conto.materiali; ++i)
			valido &= e.usati[i] <= g.conto.costo[i].numero;
		if (valido) {
			const DWORD ora = GetTickCount();
			g.inizio_esito = ora - g.inizio_colpo < DURATA_COLPO ? g.inizio_colpo + DURATA_COLPO : ora;
			g.dettaglio = 0;
			ultimo_oggetto = g.righe[g.scelta.riga].id;
			g.risultato = e;
			g.aggiorna_ritorno = n >= rete::dimensione_esito(rete::VERSIONE_CARTE);
			if (e.ritorno && e.riuscite == 1 && totale == 1 && g.scelta.livello < g.righe[g.scelta.riga].massimo)
				g.anteprima = g.ritorno = pnt_manda(rete::CZ_RITORNO, &e.ritorno, sizeof(e.ritorno));
			g.mostra_zeny = n >= rete::dimensione_esito(rete::VERSIONE_ZENY) && e.zeny_spesi <= g.conto.zeny;
			for (int k = 0; k < g.scelta.livello; ++k)
				if (e.rotte[k] || e.raggiunte[k])
					g.livelli.push_back(k);
		}
	}
	pnt_ridisegna(raffina_disegna);
}

// Il dialogo di quantita' puo' sopravvivere alla finestra. Proteggere ancora
// lo scarto, ma conservare le coordinate solo nella finestra originale.
static bool scarto_pendente = false;

void raffina_proteggi_rilascio(int x, int y)
{
	g.rilascio = {x, y};
	scarto_pendente = true;
}

bool raffina_rilascio_pendente() { return scarto_pendente; }

void raffina_azzera_rilascio()
{
	scarto_pendente = false;
}

bool pnt_annulla_scarto(POINT& rilascio)
{
	rilascio = g.rilascio;
	const bool annulla = scarto_pendente;
	scarto_pendente = false;
	return annulla;
}

void raffina_rilascia(int x, int y, uint16_t indice)
{
	// Fuori dal disegno la scala globale puo' essere diversa da quella della fornace.
	RECT r;
	if (x < 0 || y < 0 || !g.aperta || g.ridotta || g.inviata || g.conferma || !g.esito.empty() || indice < 2 || !raffina_rect(r))
		return;
	r.left += int(X_FORNACE * scala() + .5f);
	r.top += PNT_ALTEZZA_TITOLO;
	r.bottom = r.top + int(301 * scala() + .5f);
	if (!pnt_dentro(r, x, y))
		return;
	// CZ_ITEM_THROW2 parte da 2, mentre la lista del raffinatore parte da 1.
	const uint16_t posizione = indice - 1;
	auto voce = std::find_if(g.righe.begin(), g.righe.end(), [&](const rete::Voce& v) {
		return v.posizione == posizione;
	});
	int riga = static_cast<int>(voce - g.righe.begin());
	if (voce == g.righe.end()) {
		auto copia = std::find_if(g.copie.begin(), g.copie.end(), [&](const auto& c) { return c.first == posizione; });
		if (copia == g.copie.end())
			return;
		riga = copia->second;
	}
	// Un rilascio sulla fornace cambia filtro solo se quello attivo nasconde la riga.
	const auto categoria = categoria_filtro(g.righe[riga]);
	if (g.categoria != rete::Sconosciuta && g.categoria != categoria)
		ordina_inventario(categoria);
	const auto pos = std::find(g.ordine.begin(), g.ordine.end(), riga);
	g.prima = std::clamp(g.prima, std::max(0, int(pos - g.ordine.begin()) - RIGHE + 1),
	                     int(pos - g.ordine.begin()));
	g.scelta.tutte = 0;
	g.scelta.posizione = 0;
	g.scelta.riga = static_cast<uint16_t>(riga);
	if (voce == g.righe.end())
		g.scelta.posizione = posizione;
	seleziona(riga);
	aggiorna_controlli();
}

bool raffina_animazione(DWORD ora)
{
	if (!g.aperta || g.ridotta)
		return false;
	if (g.inviata)
		return g.fotogramma != fotogramma(ora);
	return g.fotogramma_riposo >= 0 && g.fotogramma_riposo != riposo(ora);
}

bool raffina_aperta() { return g.aperta; }
bool raffina_trascinata() { return g.trascina || g.scorre; }
bool raffina_scorrimento() { return g.scorre; }

bool raffina_rect(RECT& r)
{
	if (!g.aperta || scala() <= 0)
		return false;
	int w = int(W * scala() + .5f);
	int h = PNT_ALTEZZA_TITOLO + (g.ridotta ? 0 : int((H - Y_CORPO) * scala() + .5f));
	int dx = pnt_schermo_larghezza() - w;
	int dy = std::max(0, pnt_schermo_altezza() - h);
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
	return raffina_trascinata() || (raffina_rect(r) && pnt_dentro(r, x, y));
}

bool raffina_mano(int x, int y)
{
	const Area* a = g.aperta && !g.trascina ? controllo(x, y) : nullptr;
	return g.scorre || (a && a->azione != Titolo && a->azione != Riga);
}

bool raffina_mouse(UINT msg, int x, int y, WPARAM wp)
{
	if (!g.aperta)
		return false;
	if (msg == WM_MOUSEMOVE) {
		g.mx = x;
		g.my = y;
		if (g.scorre) {
			const int riga = MulDiv(std::clamp(y - g.presa, 0, g.corsa), limite_inventario(), g.corsa);
			if (g.prima != riga) {
				g.prima = riga;
				aggiorna_controlli();
			}
		} else if (g.trascina) {
			g.x = x - g.dx;
			g.y = y - g.dy;
		}
		return false;
	}
	if (msg == WM_LBUTTONUP)
		g.trascina = g.scorre = false;
	if (msg == WM_RBUTTONDOWN && !g.clic_sospesi && !g.trascina && !g.scorre) {
		const Area* a = controllo(x, y);
		RECT finestra;
		if (a && a->azione == Riga && a->valore >= 0 && a->valore < static_cast<int>(g.righe.size()) &&
		    raffina_rect(finestra)) {
			const auto& voce = g.righe[a->valore];
			constexpr uint8_t tipo_armatura = 4, tipo_arma = 5; // Tipi ITEM_INFO del client.
			const uint8_t tipo = voce.categoria == rete::Arma ? tipo_arma : tipo_armatura;
			// La lista contiene la categoria, ma non la maschera esatta degli slot.
			pnt_info_oggetto(voce.id, tipo, 0, voce.livello, voce.carte, finestra);
		}
	}
	if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
		g.fuoco = true;
		const Area* a = g.clic_sospesi ? nullptr : controllo(x, y);
		if (a && (msg == WM_LBUTTONDOWN || a->azione == Livello || a->azione == Scorri)) {
			clic(*a, x, y);
			return true;
		}
	}
	if (msg == WM_MOUSEWHEEL && !g.ridotta && g.risultato.sessione && g.fotogramma >= INIZIO_ESITO) {
		int delta = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1;
		if (x >= g.x + int(X_FORNACE * scala() + .5f) || y >= g.y + PNT_ALTEZZA_TITOLO + (Y_AZIONI - Y_CORPO) * scala())
			return true;
		if (y < g.y + PNT_ALTEZZA_TITOLO + (Y_STORICO - Y_CORPO) * scala())
			g.dettaglio = std::clamp(g.dettaglio + delta, 0, std::max(0, g.conto.materiali - 1));
		else
			g.pagina_esito = std::clamp(g.pagina_esito + delta, 0, (int(g.livelli.size()) - 1) / RIGHE_ESITO);
		aggiorna_controlli();
	} else if (msg == WM_MOUSEWHEEL && !g.ridotta && !g.inviata && g.esito.empty()) {
		int delta = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1;
		if (x < g.x + int(X_FORNACE * scala() + .5f) && !g.conferma)
			g.prima = std::clamp(g.prima + delta, 0, limite_inventario());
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
	if (g.conferma_prossima || (g.conferma && !g.inviata))
		clic({ {}, Indietro }, 0, 0);
	else
		annulla();
	return true;
}

void raffina_chiudi()
{
	g = {};
	pnt_ridisegna(raffina_disegna);
}
