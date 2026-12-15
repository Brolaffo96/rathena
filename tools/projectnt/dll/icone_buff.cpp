// Project NT: scheda Buffs di Project NT Settings, primo giro del gruppo Q (tools/projectnt/client/impostazioni_piano.md,
// 15/12/2026): icone dei buff nostre al posto di quelle di Gravity, con il tempo, le cornici colorate, l'ordine, la
// misura e la lista di quelle da nascondere (la ricerca e' in voci_icone_buff.cpp).
//
// Come fa il client:
// - elenco degli stati attivi: vettore [0xeebfbc, 0xeebfc0), 20 byte l'uno: +0 numero dello stato (EFST), +4 istante in
//   cui scade (orologio di [0xcdb6b4], millisecondi; 0 o 999999 = senza scadenza, come in 0x7892f0);
// - le icone le crea un effetto attaccato al personaggio: 0x707760 (thiscall sull'effetto), chiamata di continuo; se
//   [effetto + 0x174] != 0 toglie le icone vecchie e le rifa' dall'elenco, per 5 priorita' (0x87c350: nome
//   dell'immagine di uno stato a quella priorita', da StateIconImgInfo e, se manca, da un elenco nel codice);
//   in tabella 0x113925c lo stato di ogni posto (100 interi, -1 = vuoto);
// - il riquadro con la descrizione: 0x795650(mouse x, y), thiscall su CGameMode: dal mouse calcola il posto nella griglia
//   e legge la tabella; il fumetto e' [CGameMode + 0x5ec].
// Cosa facciamo con "Advanced buff icons" acceso:
// - durante 0x707760 l'elenco sembra vuoto: il client toglie le sue icone e non ne crea;
// - le icone le disegniamo noi (dllmain.cpp -> icone_buff_disegna) sopra il fotogramma, ritagliate sotto le finestre di
//   Gravity (pnt_gravity_escludi), in un'immagine rifatta solo quando cambia qualcosa (di solito una volta al secondo);
// - per la descrizione la tabella prende il nostro ordine e al client si da' il punto della griglia originale che
//   corrisponde all'icona sotto il mouse; poi il fumetto si sposta accanto alla nostra icona.
// Barra unica o buff e debuff separati, in verticale o in orizzontale, spostabili col mouse (16/12/2026): vedi "Barre".
// Finche' non si sposta, la barra parte dove la mette il client: l'altezza la sposta minimappa.cpp (minimappa piu' grande, riga degli FPS) e
// qui si rilegge dalle sue istruzioni.
// Tipi (buff, debuff, interruttore) e nomi: buff_elenco.inc, da tools/projectnt/buff_elenco.py.
#include "icone_buff.hpp"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

namespace {

const uintptr_t CREA_ICONE = 0x707760;
const uint8_t CREA_ICONE_BYTE[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x28 }; // push ebp; mov ebp,esp; sub esp,0x28
const uintptr_t DESCRIZIONE = 0x795650;
const uint8_t DESCRIZIONE_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68, 0x4c, 0xd2, 0xbe, 0x00 };
const uintptr_t NOME_IMMAGINE = 0x87c350; // thiscall su 0x1133c50 (stato, priorita'): nome del file o nullptr
const uint8_t NOME_IMMAGINE_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68, 0xa8, 0x05, 0xc0, 0x00 };
const uintptr_t SESSIONE = 0x1133c50;
const uintptr_t STATI_INIZIO = 0xeebfbc, STATI_FINE = 0xeebfc0;
const int STATO_BYTE = 0x14;
const uintptr_t TABELLA = 0x113925c; // int[100]
const int POSTI = 100;
const uintptr_t OROLOGIO = 0xcdb6b4;   // puntatore a timeGetTime (import del client)
const uintptr_t REPLAY = 0x1119d38;    // != 0: si guarda un replay, il tempo e' un altro
const uintptr_t SCHERMO = 0xee5be0;    // [+0x24] larghezza, [+0x28] altezza
const uintptr_t CIMA_ICONE = 0x795732; // cmp ecx, 0xa8: cima della griglia (la cambia minimappa.cpp)
const uintptr_t CIMA_RIGHE = 0x7956c8; // sub ecx, 0xa9: altezza per contare le righe
const int FUMETTO = 0x5ec;             // [CGameMode + 0x5ec]
const uint32_t SENZA_FINE = 999999;
const int ICONA = 32, SPAZIO_Y = 3, SPAZIO_X = 13, DESTRA = 16; // griglia del client (passo 35 in giu', 45 a sinistra)
const int PRIORITA = 5, PRIORITA_DEBUFF = 1; // StateIconImgInfo: 0 oro, 1 rosso (debuff), 2 blu, 3 verde, 4 bianco
const DWORD EFFETTO_FERMO = 250; // ms senza 0x707760: schermata di caricamento, niente icone

using tCrea = void(__thiscall*)(void* effetto);
using tDescrizione = void(__thiscall*)(void* modo, int x, int y);
using tNome = const char*(__thiscall*)(void* sessione, int efst, int priorita);
using tOrologio = DWORD(WINAPI*)();
using tMove = void(__thiscall*)(void* finestra, int x, int y);
tCrea g_crea = nullptr;
tDescrizione g_descrizione = nullptr;
bool g_ok = false;
int g_errori = 0;

template <typename T>
T in(uintptr_t a)
{
	T v;
	memcpy(&v, reinterpret_cast<const void*>(a), sizeof(T));
	return v;
}

bool acceso()
{
	return g_ok && pnt_impostazione("icone_buff") != 0;
}

// --- Immagini --------------------------------------------------------------------------------------------------------

struct Immagine {
	int priorita = -1; // -1: lo stato non ha icona
	PntIcona icona;
};
std::unordered_map<int, Immagine> g_immagini;

// TGA senza compressione, 24 o 32 bit: cosi' sono tutte le icone degli stati (controllate il 15/12/2026)
bool decodifica_tga(const std::vector<uint8_t>& d, PntIcona& out)
{
	if (d.size() < 18 || d[2] != 2)
		return false;
	int w = d[12] | d[13] << 8, h = d[14] | d[15] << 8, b = d[16] / 8;
	size_t inizio = 18u + d[0];
	if (w <= 0 || h <= 0 || w > 256 || h > 256 || (b != 3 && b != 4) || d.size() < inizio + static_cast<size_t>(w) * h * b)
		return false;
	bool dall_alto = (d[17] & 0x20) != 0;
	out.w = w;
	out.h = h;
	out.pixel.assign(static_cast<size_t>(w) * h, 0);
	for (int y = 0; y < h; ++y) {
		const uint8_t* p = d.data() + inizio + static_cast<size_t>(dall_alto ? y : h - 1 - y) * w * b;
		for (int x = 0; x < w; ++x, p += b) {
			uint32_t a = b == 4 ? p[3] : 255;
			if (p[2] >= 0xf0 && p[1] <= 0x10 && p[0] >= 0xf0)
				a = 0; // magenta: trasparente
			auto k = [a](uint32_t c) { return (c * a + 127) / 255; }; // premoltiplicati
			out.pixel[static_cast<size_t>(y) * w + x] = a << 24 | k(p[2]) << 16 | k(p[1]) << 8 | k(p[0]);
		}
	}
	return true;
}

// Nome dell'immagine dal client (chiama uno script Lua del client: si chiede una volta sola per stato)
int chiedi_nome(int efst, char* nome, size_t n)
{
	__try {
		for (int p = 0; p < PRIORITA; ++p) {
			const char* s = reinterpret_cast<tNome>(NOME_IMMAGINE)(reinterpret_cast<void*>(SESSIONE), efst, p);
			if (s != nullptr && s[0] != '\0') {
				strncpy_s(nome, n, s, _TRUNCATE);
				return p;
			}
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		if (++g_errori <= 5)
			pnt_log("icone_buff: errore chiedendo l'immagine dello stato %d (0x%08lX)", efst, GetExceptionCode());
	}
	return -1;
}

const Immagine& immagine(int efst)
{
	auto it = g_immagini.find(efst);
	if (it != g_immagini.end())
		return it->second;
	Immagine im;
	char nome[128] = "";
	if (g_ok)
		im.priorita = chiedi_nome(efst, nome, sizeof(nome));
	if (im.priorita >= 0) {
		std::vector<uint8_t> dati;
		if (!pnt_leggi_file((std::string("data\\texture\\") + nome).c_str(), dati) || !decodifica_tga(dati, im.icona)) {
			pnt_log("icone_buff: immagine %s dello stato %d non letta", nome, efst);
			im.icona = PntIcona();
		}
	}
	Immagine& posto = g_immagini[efst];
	posto = std::move(im);
	return posto;
}

// --- Elenco ----------------------------------------------------------------------------------------------------------

struct Attivo {
	int efst = 0;     // come lo scrive il client nella tabella (42 -> 12)
	int vero = 0;     // quello dell'elenco (immagine, nome)
	int priorita = 0;
	int tipo = 0;     // 0 buff, 1 debuff, 2 senza scadenza o interruttore
	int secondi = -1; // -1 = senza scadenza
};

struct Grezzo {
	int efst;
	uint32_t fine;
};

// Copia l'elenco del client e l'ora; -1 se non si puo' leggere
int leggi_stati(Grezzo* out, int massimo, uint32_t* ora)
{
	__try {
		uintptr_t a = in<uintptr_t>(STATI_INIZIO), b = in<uintptr_t>(STATI_FINE);
		if (in<int>(REPLAY) != 0 || b < a || b - a > 1000u * STATO_BYTE)
			return -1;
		int n = 0;
		for (; a != b && n < massimo; a += STATO_BYTE)
			out[n++] = { in<int>(a), in<uint32_t>(a + 4) };
		*ora = reinterpret_cast<tOrologio>(in<uintptr_t>(OROLOGIO))();
		return n;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return -1;
	}
}

std::vector<Attivo> g_attivi; // quelli disegnati, nell'ordine dei posti

void aggiorna_attivi()
{
	static Grezzo g[256];
	uint32_t ora = 0;
	int n = leggi_stati(g, 256, &ora);
	g_attivi.clear();
	for (int i = 0; i < n && static_cast<int>(g_attivi.size()) < POSTI - 1; ++i) {
		const Immagine& im = immagine(g[i].efst);
		if (im.priorita < 0 || im.icona.w <= 0 || buff_nascosto(g[i].efst))
			continue;
		Attivo a;
		a.vero = g[i].efst;
		a.efst = g[i].efst == 42 ? 12 : g[i].efst;
		if (std::any_of(g_attivi.begin(), g_attivi.end(), [&](const Attivo& x) { return x.efst == a.efst; }))
			continue;
		a.priorita = im.priorita;
		if (g[i].fine != 0 && g[i].fine != SENZA_FINE) {
			int ms = static_cast<int>(g[i].fine - ora);
			a.secondi = ms > 0 ? (ms + 999) / 1000 : 0;
		}
		const BuffInfo* b = buff_info(g[i].efst);
		if (b != nullptr ? b->tipo == 1 : im.priorita == PRIORITA_DEBUFF)
			a.tipo = 1;
		else if (a.secondi < 0 || (b != nullptr && b->tipo >= 2))
			a.tipo = 2;
		g_attivi.push_back(a);
	}
	auto tempo = [](const Attivo& a) { return a.secondi < 0 ? INT_MAX : a.secondi; };
	switch (pnt_impostazione("icone_ordine")) {
		case 1: // prima chi sta per scadere (a pari secondi resta l'ordine di arrivo: niente scambi ogni momento)
			std::stable_sort(g_attivi.begin(), g_attivi.end(), [&](const Attivo& a, const Attivo& b) { return tempo(a) < tempo(b); });
			break;
		case 2: // buff, debuff, senza scadenza
			std::stable_sort(g_attivi.begin(), g_attivi.end(), [](const Attivo& a, const Attivo& b) {
				return a.tipo != b.tipo ? a.tipo < b.tipo : a.priorita < b.priorita;
			});
			break;
		default: // come il client: per priorita', poi in ordine di arrivo
			std::stable_sort(g_attivi.begin(), g_attivi.end(), [](const Attivo& a, const Attivo& b) { return a.priorita < b.priorita; });
	}
}

// --- Barre -----------------------------------------------------------------------------------------------------------
//
// Una barra sola, oppure due (Separate debuffs): buff e stati senza scadenza nella prima, debuff nella seconda. Ogni
// barra e' un riquadro attaccato a un angolo dello schermo: si salva la distanza dal bordo piu' vicino (icone_*_x/y), cosi'
// il posto resta giusto cambiando risoluzione, e le icone partono da quell'angolo (la prima non si muove mai).
// Valore salvato: 0 = posto di partenza (sotto la minimappa); 1 + d = d pixel da sinistra/sopra; LATO_OPPOSTO + d = da
// destra/sotto.
// Si spostano con il mouse solo con "Move the bars" acceso: da spente i clic sulle icone vanno al gioco come sempre.

const int LATO_OPPOSTO = 100000;
const int SPAZIO_RIGHE = 5;   // fra una riga e l'altra di una barra orizzontale
const int POSTI_VUOTI = 4;    // spostando: misura minima del riquadro, per vederlo anche senza icone
const int TARGA = 16;         // altezza del nome della barra mentre si sposta

struct Tela {
	HDC dc = nullptr;
	HBITMAP bmp = nullptr;
	HGDIOBJ prima = nullptr;
	uint32_t* bit = nullptr;
	int w = 0, h = 0;
};

struct Barra {
	const char* nome;
	const char* chiave_x;
	const char* chiave_y;
	const char* chiave_verso;
	const char* chiave_opacita;
	std::vector<int> icone; // indici in g_attivi
	bool usata = false;
	bool orizzontale = false;
	bool da_destra = true, da_sotto = false; // angolo da cui partono le icone
	int lato = ICONA, per_linea = 1;
	RECT box = {};   // icone
	RECT targa = {}; // nome (solo spostando)
	Tela tela;
	std::vector<int> firma; // cosa c'e' nella tela
	unsigned long long versione = 0;
};
Barra g_barre[2] = {
	{ "Buffs", "icone_buff_x", "icone_buff_y", "icone_verso", "icone_opacita" },
	{ "Debuffs", "icone_debuff_x", "icone_debuff_y", "icone_verso_debuff", "icone_opacita_debuff" },
};
int g_presa = -1;                  // barra che si sta trascinando
int g_presa_dx = 0, g_presa_dy = 0; // mouse rispetto al riquadro
int g_larghezza = 0, g_altezza = 0;

bool separate()
{
	return pnt_impostazione("icone_separa") != 0;
}

bool si_sposta()
{
	return acceso() && pnt_impostazione("icone_sposta") != 0;
}

int passo_lungo(const Barra& b)
{
	return b.lato + SPAZIO_Y * b.lato / ICONA;
}

int passo_largo(const Barra& b)
{
	return b.lato + (b.orizzontale ? SPAZIO_RIGHE : SPAZIO_X);
}

// Rettangolo dell'icona numero k della barra
RECT posto(const Barra& b, int k)
{
	int lungo = (k % b.per_linea) * passo_lungo(b), largo = (k / b.per_linea) * passo_largo(b);
	int dx = b.orizzontale ? lungo : largo, dy = b.orizzontale ? largo : lungo;
	int x = b.da_destra ? b.box.right - b.lato - dx : b.box.left + dx;
	int y = b.da_sotto ? b.box.bottom - b.lato - dy : b.box.top + dy;
	return { x, y, x + b.lato, y + b.lato };
}

void metti_box(Barra& b, int x, int y, int w, int h)
{
	x = std::max(0, std::min(x, g_larghezza - w)); // sempre tutta dentro lo schermo
	y = std::max(0, std::min(y, g_altezza - h));
	b.box = { x, y, x + w, y + h };
}

// Riquadro della barra dalle impostazioni; part_x / part_y = posto di partenza (da destra, da sopra)
void disponi(Barra& b, int part_x, int part_y)
{
	bool presa = g_presa == static_cast<int>(&b - g_barre);
	b.lato = ICONA * pnt_impostazione("icone_misura") / 100;
	b.orizzontale = pnt_impostazione(b.chiave_verso) == 1;
	int x = pnt_impostazione(b.chiave_x), y = pnt_impostazione(b.chiave_y);
	int dx = part_x, dy = part_y;
	if (!presa) { // mentre si trascina restano l'angolo e la lunghezza di prima, se no le icone saltano sotto il mouse
		b.da_destra = x == 0 || x >= LATO_OPPOSTO;
		b.da_sotto = y >= LATO_OPPOSTO;
		if (x != 0)
			dx = b.da_destra ? x - LATO_OPPOSTO : x - 1;
		if (y != 0)
			dy = b.da_sotto ? y - LATO_OPPOSTO : y - 1;
		// la linea arriva fino al bordo opposto, poi va a capo (in basso 50 pixel liberi, come il client)
		int spazio = b.orizzontale ? g_larghezza - dx - DESTRA : g_altezza - dy - (b.da_sotto ? DESTRA : 50);
		b.per_linea = std::max(1, (spazio + passo_lungo(b) - b.lato) / passo_lungo(b));
	}
	int n = static_cast<int>(b.icone.size());
	if (si_sposta())
		n = std::max(n, POSTI_VUOTI);
	n = std::max(n, 1);
	int lungo = (std::min(n, b.per_linea) - 1) * passo_lungo(b) + b.lato;
	int largo = ((n - 1) / b.per_linea) * passo_largo(b) + b.lato;
	int w = b.orizzontale ? lungo : largo, h = b.orizzontale ? largo : lungo;
	if (presa)
		metti_box(b, pnt_mouse_x() - g_presa_dx, pnt_mouse_y() - g_presa_dy, w, h);
	else
		metti_box(b, b.da_destra ? g_larghezza - dx - w : dx, b.da_sotto ? g_altezza - dy - h : dy, w, h);
	// nome sopra il riquadro, o sotto se non c'e' posto
	int tw = std::max(w, 56), tx = std::max(0, std::min<int>((b.box.left + b.box.right - tw) / 2, g_larghezza - tw));
	int ty = b.box.top >= TARGA ? b.box.top - TARGA : b.box.bottom;
	b.targa = { tx, ty, tx + tw, ty + TARGA };
}

void dividi_e_disponi()
{
	bool due = separate();
	for (Barra& b : g_barre)
		b.icone.clear();
	for (size_t i = 0; i < g_attivi.size(); ++i)
		g_barre[due && g_attivi[i].tipo == 1 ? 1 : 0].icone.push_back(static_cast<int>(i));
	Barra& buff = g_barre[0];
	Barra& debuff = g_barre[1];
	buff.usata = true;
	debuff.usata = due;
	int cima = in<int>(CIMA_ICONE) - 1;
	disponi(buff, DESTRA, cima);
	if (!due)
		return;
	// posto di partenza dei debuff: accanto ai buff (sotto, se sono in orizzontale) finche' anche quelli sono al loro
	bool accanto = pnt_impostazione(buff.chiave_x) == 0 && pnt_impostazione(buff.chiave_y) == 0;
	if (!accanto)
		disponi(debuff, DESTRA, cima);
	else if (buff.orizzontale)
		disponi(debuff, DESTRA, cima + (buff.box.bottom - buff.box.top) + SPAZIO_X + (si_sposta() ? TARGA : 0));
	else
		disponi(debuff, DESTRA + (buff.box.right - buff.box.left) + SPAZIO_X + (si_sposta() ? 56 - ICONA : 0), cima);
}

// Salva il posto del riquadro. L'angolo cambia solo quando il riquadro sta tutto nell'altra meta' dello schermo
void salva_posto(Barra& b)
{
	if (b.box.left >= g_larghezza / 2)
		b.da_destra = true;
	else if (b.box.right <= g_larghezza / 2)
		b.da_destra = false;
	if (b.box.top >= g_altezza / 2)
		b.da_sotto = true;
	else if (b.box.bottom <= g_altezza / 2)
		b.da_sotto = false;
	pnt_imposta(b.chiave_x, b.da_destra ? LATO_OPPOSTO + g_larghezza - b.box.right : 1 + b.box.left);
	pnt_imposta(b.chiave_y, b.da_sotto ? LATO_OPPOSTO + g_altezza - b.box.bottom : 1 + b.box.top);
}

void lascia_barra()
{
	if (g_presa < 0)
		return;
	g_presa = -1;
	for (Barra& b : g_barre) // anche l'altra: da ora nessuna dipende piu' dal posto dell'altra
		if (b.usata)
			salva_posto(b);
}

// --- Disegno ---------------------------------------------------------------------------------------------------------

unsigned long long g_versioni = 0; // versione dell'ultima tela rifatta (una sola numerazione per le due barre)
DWORD g_effetto_tick = 0; // ultima volta che il client ha aggiornato le icone (circa 62 al secondo, non a ogni fotogramma)
RECT g_fumetto = {};      // descrizione aperta (vuoto = nessuna): le icone non la coprono

bool prepara_tela(Barra& b, int w, int h)
{
	Tela& t = b.tela;
	if (t.bit != nullptr && t.w >= w && t.h >= h)
		return true;
	BITMAPINFO bi = {};
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = -h;
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	void* bit = nullptr;
	HBITMAP bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bit, nullptr, 0);
	if (bmp == nullptr || bit == nullptr)
		return false;
	if (t.dc != nullptr) {
		SelectObject(t.dc, t.prima);
		DeleteObject(t.bmp);
	} else
		t.dc = CreateCompatibleDC(nullptr);
	t.prima = SelectObject(t.dc, bmp);
	t.bmp = bmp;
	t.bit = static_cast<uint32_t*>(bit);
	t.w = w;
	t.h = h;
	b.firma.clear(); // tela nuova: tutto da rifare
	return true;
}

// Icona nella tela: media pesata dei 4 pixel vicini, cosi' anche al 125% resta pulita (al 100% e' identica)
void metti_icona(Tela& tela, const PntIcona& t, int x0, int y0, int lato)
{
	for (int y = 0; y < lato; ++y) {
		int fy = std::max(0, ((2 * y + 1) * t.h * 128) / lato - 128);
		int ya = fy >> 8, yb = std::min(ya + 1, t.h - 1), py = fy & 255;
		uint32_t* dst = tela.bit + static_cast<size_t>(y0 + y) * tela.w + x0;
		for (int x = 0; x < lato; ++x) {
			int fx = std::max(0, ((2 * x + 1) * t.w * 128) / lato - 128);
			int xa = fx >> 8, xb = std::min(xa + 1, t.w - 1), px = fx & 255;
			const uint32_t p[4] = { t.pixel[ya * t.w + xa], t.pixel[ya * t.w + xb], t.pixel[yb * t.w + xa], t.pixel[yb * t.w + xb] };
			uint32_t out = 0;
			for (int s = 0; s < 32; s += 8) {
				uint32_t su = ((p[0] >> s) & 255) * (256 - px) + ((p[1] >> s) & 255) * px;
				uint32_t giu = ((p[2] >> s) & 255) * (256 - px) + ((p[3] >> s) & 255) * px;
				out |= ((su * (256 - py) + giu * py + 32768) >> 16) << s;
			}
			dst[x] = out;
		}
	}
}

void testo_tempo(int s, char* out, size_t n)
{
	if (s >= 3600)
		sprintf_s(out, n, "%dh", s / 3600);
	else if (s >= 60)
		sprintf_s(out, n, "%dm", s / 60);
	else
		sprintf_s(out, n, "%d", s);
}

HFONT font_tempo(int lato)
{
	static std::unordered_map<int, HFONT> fonts; // uno per misura delle icone
	int px = std::max(11, lato * 13 / 32);
	HFONT& f = fonts[px];
	if (f == nullptr)
		f = CreateFontA(-px, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
		                ANTIALIASED_QUALITY, DEFAULT_PITCH, "Tahoma");
	return f;
}

// Scritta con il contorno nero. Il GDI mette l'alfa a 0 nei pixel che tocca: `componi` li riconosce cosi' e li fa tornare
// opachi (il contorno e' RGB(1, 1, 1) e non 0, se no sembrerebbe trasparente).
void scrivi_contorno(HDC dc, const RECT& r, const char* t, COLORREF c, HFONT font, UINT formato)
{
	for (int d = 0; d < 9; ++d) {
		if (d == 4)
			continue;
		RECT o = r;
		OffsetRect(&o, d % 3 - 1, d / 3 - 1);
		pnt_scrivi(dc, o, t, RGB(1, 1, 1), font, formato);
	}
	pnt_scrivi(dc, r, t, c, font, formato);
}

// Bordo del rettangolo r (coordinate della tela)
void cornice(Tela& t, const RECT& r, int spessore, uint32_t c)
{
	for (int y = r.top; y < r.bottom; ++y)
		for (int x = r.left; x < r.right; ++x)
			if (x < r.left + spessore || y < r.top + spessore || x >= r.right - spessore || y >= r.bottom - spessore)
				t.bit[static_cast<size_t>(y) * t.w + x] = c;
}

// Rifa' la tela: icone, cornici e tempi. `area` = dove va sullo schermo
void componi(Barra& b, const RECT& area, bool sposta)
{
	Tela& t = b.tela;
	int w = area.right - area.left, h = area.bottom - area.top;
	GdiFlush();
	for (int y = 0; y < h; ++y)
		memset(t.bit + static_cast<size_t>(y) * t.w, 0, static_cast<size_t>(w) * 4);
	if (sposta) { // riquadro da trascinare: fondo scuro trasparente e bordo
		RECT q = b.box;
		OffsetRect(&q, -area.left, -area.top);
		for (int y = q.top; y < q.bottom; ++y)
			for (int x = q.left; x < q.right; ++x)
				t.bit[static_cast<size_t>(y) * t.w + x] = 0x80000000u;
		InflateRect(&q, 1, 1);
		cornice(t, q, 1, 0xffffffffu);
	}
	bool cornici = pnt_impostazione("icone_cornici") != 0;
	const char* const colori[] = { "icone_col_buff", "icone_col_debuff", "icone_col_fisso" };
	for (size_t k = 0; k < b.icone.size(); ++k) {
		const Attivo& a = g_attivi[b.icone[k]];
		RECT r = posto(b, static_cast<int>(k));
		OffsetRect(&r, -area.left, -area.top);
		metti_icona(t, immagine(a.vero).icona, r.left, r.top, b.lato);
		if (cornici)
			cornice(t, r, std::max(2, b.lato / 16), 0xff000000u | static_cast<uint32_t>(pnt_impostazione(colori[a.tipo])));
	}
	if (pnt_impostazione("icone_tempo") != 0) {
		int rosso = pnt_impostazione("icone_rosso");
		for (size_t k = 0; k < b.icone.size(); ++k) {
			const Attivo& a = g_attivi[b.icone[k]];
			if (a.secondi < 0)
				continue;
			RECT r = posto(b, static_cast<int>(k));
			OffsetRect(&r, -area.left, -area.top);
			char testo[16];
			testo_tempo(a.secondi, testo, sizeof(testo));
			scrivi_contorno(t.dc, r, testo, a.secondi <= rosso ? RGB(255, 70, 60) : RGB(255, 255, 255), font_tempo(b.lato),
			                DT_CENTER | DT_BOTTOM | DT_SINGLELINE);
		}
	}
	if (sposta) {
		RECT r = b.targa;
		OffsetRect(&r, -area.left, -area.top);
		scrivi_contorno(t.dc, r, b.nome, RGB(255, 255, 255), font_tempo(ICONA), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	}
	GdiFlush();
	for (int y = 0; y < h; ++y) {
		uint32_t* p = t.bit + static_cast<size_t>(y) * t.w;
		for (int x = 0; x < w; ++x)
			if (p[x] != 0 && (p[x] >> 24) == 0)
				p[x] |= 0xff000000u;
	}
}

void disegna_barra(HDC dc, Barra& b)
{
	bool sposta = si_sposta();
	if (!b.usata || (b.icone.empty() && !sposta))
		return;
	RECT area = b.box;
	if (sposta)
		UnionRect(&area, &area, &b.targa);
	InflateRect(&area, 1, 1); // contorno delle scritte e del riquadro
	// Al bordo dello schermo la tela esce di un pixel: si taglia solo quando si copia
	RECT schermo = { 0, 0, g_larghezza, g_altezza }, vista;
	if (!IntersectRect(&vista, &area, &schermo) || !prepara_tela(b, area.right - area.left, area.bottom - area.top))
		return;

	int rosso = pnt_impostazione("icone_rosso"), opacita = pnt_impostazione(b.chiave_opacita);
	bool tempo = pnt_impostazione("icone_tempo") != 0;
	// tutto relativo all'area: trascinando la barra non si rifa' la tela
	std::vector<int> firma = { static_cast<int>(area.right - area.left), static_cast<int>(area.bottom - area.top),
	                           static_cast<int>(b.box.left - area.left), static_cast<int>(b.box.top - area.top),
	                           static_cast<int>(b.targa.left - area.left), b.lato, b.per_linea, opacita,
	                           (sposta ? 1 : 0) | (tempo ? 2 : 0) | (b.orizzontale ? 4 : 0) | (b.da_destra ? 8 : 0) | (b.da_sotto ? 16 : 0),
	                           pnt_impostazione("icone_cornici"), pnt_impostazione("icone_col_buff"),
	                           pnt_impostazione("icone_col_debuff"), pnt_impostazione("icone_col_fisso") };
	for (int i : b.icone) {
		// quello che si vede del tempo: ore, minuti o secondi, e se e' rosso
		const Attivo& a = g_attivi[i];
		int s = a.secondi;
		firma.push_back(a.vero);
		firma.push_back(a.tipo);
		firma.push_back(!tempo || s < 0 ? -1 : s >= 3600 ? 200000 + s / 3600 : s >= 60 ? 100000 + s / 60 : s);
		firma.push_back(tempo && s >= 0 && s <= rosso ? 1 : 0);
	}
	if (firma != b.firma) {
		componi(b, area, sposta);
		b.firma = std::move(firma);
		b.versione = ++g_versioni;
	}

	// Motore New: lo strato tiene le icone finche' non cambiano (motore_strato.cpp); con una finestra di Gravity sopra si
	// ridisegnano sempre, perche' il ritaglio cambia quando la finestra si muove.
	int salvato = SaveDC(dc);
	bool coperte = pnt_gravity_escludi(dc, vista) > 0;
	RECT x;
	if (IntersectRect(&x, &g_fumetto, &vista)) {
		ExcludeClipRect(dc, x.left, x.top, x.right, x.bottom);
		coperte = true;
	}
	unsigned long long versione = coperte ? 0 : b.versione;
	const RECT* sporchi = nullptr;
	int n = versione != 0 ? pnt_strato_tieni(vista.left, vista.top, vista.right, vista.bottom, versione, &sporchi) : -1;
	if (n < 0)
		pnt_strato_area(vista.left, vista.top, vista.right, vista.bottom, versione);
	BLENDFUNCTION bf = { AC_SRC_OVER, 0, static_cast<BYTE>(opacita * 255 / 100), AC_SRC_ALPHA };
	for (int k = 0; k < (n < 0 ? 1 : n); ++k) {
		RECT i;
		if (IntersectRect(&i, n < 0 ? &vista : &sporchi[k], &vista))
			AlphaBlend(dc, i.left, i.top, i.right - i.left, i.bottom - i.top, b.tela.dc, i.left - area.left, i.top - area.top,
			           i.right - i.left, i.bottom - i.top, bf);
	}
	RestoreDC(dc, salvato);
}

void disegna(HDC dc, int larghezza, int altezza)
{
	g_larghezza = larghezza;
	g_altezza = altezza;
	if (g_presa >= 0 && (!si_sposta() || !g_barre[g_presa].usata))
		g_presa = -1; // opzione spenta mentre si trascinava
	aggiorna_attivi();
	dividi_e_disponi();
	for (Barra& b : g_barre)
		disegna_barra(dc, b);
}

void disegna_protetto(HDC dc, int larghezza, int altezza)
{
	__try {
		disegna(dc, larghezza, altezza);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		if (++g_errori <= 5)
			pnt_log("icone_buff: errore nel disegno (0x%08lX), fotogramma saltato", GetExceptionCode());
	}
}

// --- Agganci ---------------------------------------------------------------------------------------------------------

int g_modo = -1; // 1 nostre, 0 di Gravity, com'era l'ultima volta

void __fastcall mia_crea(void* effetto, void* /*edx*/)
{
	int nostre = acceso() ? 1 : 0;
	if (nostre != g_modo) { // voce cambiata (o prima volta): il client toglie le icone che ci sono e le rifa'
		g_modo = nostre;
		*reinterpret_cast<int*>(reinterpret_cast<uintptr_t>(effetto) + 0x174) = 1;
	}
	if (!nostre) {
		g_crea(effetto);
		return;
	}
	g_effetto_tick = GetTickCount();
	uintptr_t* fine = reinterpret_cast<uintptr_t*>(STATI_FINE);
	uintptr_t vera = *fine;
	*fine = in<uintptr_t>(STATI_INIZIO); // elenco vuoto solo mentre il client rifa' le icone
	__try {
		g_crea(effetto);
	} __finally {
		*fine = vera;
	}
}

// Icona (indice in g_attivi) sotto il mouse, -1 = nessuna; `r` = il suo rettangolo, `barra` = la sua barra
int icona_sotto(int x, int y, RECT* r, const Barra** barra)
{
	if (g_attivi.empty() || g_presa >= 0)
		return -1;
	for (const Barra& b : g_barre)
		for (size_t k = 0; k < b.icone.size(); ++k) {
			*r = posto(b, static_cast<int>(k));
			if (!pnt_dentro(*r, x, y))
				continue;
			*barra = &b;
			return pnt_gravity_sotto(x, y) == 0 && cursore_finestre() == PntCursore::Gioco ? b.icone[k] : -1;
		}
	return -1;
}

void __fastcall mia_descrizione(void* modo, void* /*edx*/, int x, int y)
{
	SetRectEmpty(&g_fumetto);
	if (!acceso()) {
		g_descrizione(modo, x, y);
		return;
	}
	RECT r = {};
	const Barra* barra = nullptr;
	int i = icona_sotto(x, y, &r, &barra);
	uintptr_t schermo = in<uintptr_t>(SCHERMO);
	if (i < 0 || schermo == 0) {
		g_descrizione(modo, -1, -1); // fuori dalla griglia: il client nasconde il fumetto
		return;
	}
	int* tabella = reinterpret_cast<int*>(TABELLA);
	for (int k = 0; k < POSTI; ++k)
		tabella[k] = k < static_cast<int>(g_attivi.size()) ? g_attivi[k].efst : -1;
	// centro del posto i nella griglia del client
	int larghezza = in<int>(schermo + 0x24), altezza = in<int>(schermo + 0x28);
	int righe = std::max(1, (altezza - in<int>(CIMA_RIGHE)) / 35);
	g_descrizione(modo, larghezza - 0x12 - (i / righe) * 45 - 15, in<int>(CIMA_ICONE) + (i % righe) * 35 + 15);
	uintptr_t f = in<uintptr_t>(reinterpret_cast<uintptr_t>(modo) + FUMETTO);
	if (f == 0 || in<int>(f + 0x28) == 0)
		return;
	// accanto all'icona senza coprire la barra: di lato se e' verticale, sotto (o sopra) se e' orizzontale
	int w = in<int>(f + 0x14), h = in<int>(f + 0x18), fx, fy;
	if (barra->orizzontale) {
		fx = r.left;
		fy = barra->box.bottom + 2 + h <= altezza ? barra->box.bottom + 2 : barra->box.top - 2 - h;
	} else {
		fx = r.left - w - 2 >= 0 ? r.left - w - 2 : r.right + 2;
		fy = r.top + 3;
	}
	fx = std::max(0, std::min(fx, larghezza - w));
	fy = std::max(0, std::min(fy, altezza - h));
	if (in<int>(f + 0x1c) != fx || in<int>(f + 0x20) != fy)
		reinterpret_cast<tMove>((*reinterpret_cast<uintptr_t**>(f))[0x10 / 4])(reinterpret_cast<void*>(f), fx, fy);
	g_fumetto = { fx, fy, fx + w, fy + h };
}

} // namespace

const PntIcona* buff_icona(int efst)
{
	const PntIcona& i = immagine(efst).icona;
	return i.w > 0 ? &i : nullptr;
}

// dllmain.cpp: a ogni fotogramma, prima delle finestre nostre (che restano sopra)
void icone_buff_disegna(HDC dc, int larghezza, int altezza)
{
	bool fermo = g_effetto_tick == 0 || GetTickCount() - g_effetto_tick > EFFETTO_FERMO;
	if (!acceso() || in<int>(0xe8e300 + 0x58) != 1 || fermo) {
		g_attivi.clear(); // fuori dal gioco o schermata di caricamento
		g_presa = -1;
		for (Barra& b : g_barre) {
			b.icone.clear();
			b.usata = false;
		}
		return;
	}
	disegna_protetto(dc, larghezza, altezza);
}

// interfaccia.cpp: mouse sul mondo (non su una finestra nostra). true = preso, non va al gioco
bool icone_buff_mouse(UINT msg, int x, int y, WPARAM wp)
{
	if (msg == WM_MOUSEMOVE) {
		if (g_presa >= 0 && (wp & MK_LBUTTON) == 0)
			lascia_barra(); // rilasciato fuori dalla finestra del gioco
		return false;
	}
	if (msg == WM_LBUTTONUP) {
		if (g_presa < 0)
			return false;
		lascia_barra();
		return true;
	}
	if ((msg != WM_LBUTTONDOWN && msg != WM_LBUTTONDBLCLK) || !si_sposta() || pnt_gravity_sotto(x, y) != 0)
		return false;
	for (int i = 1; i >= 0; --i) { // la seconda e' disegnata sopra
		const Barra& b = g_barre[i];
		if (!b.usata || (!pnt_dentro(b.box, x, y) && !pnt_dentro(b.targa, x, y)))
			continue;
		g_presa = i;
		g_presa_dx = x - b.box.left;
		g_presa_dy = y - b.box.top;
		return true;
	}
	return false;
}

void icone_buff_posto_iniziale()
{
	g_presa = -1;
	for (const Barra& b : g_barre) {
		pnt_imposta(b.chiave_x, 0);
		pnt_imposta(b.chiave_y, 0);
	}
}

void icone_buff_avvio()
{
	// Tutto o niente: con un solo aggancio le descrizioni non andrebbero d'accordo con le icone
	if (memcmp(reinterpret_cast<void*>(NOME_IMMAGINE), NOME_IMMAGINE_BYTE, sizeof(NOME_IMMAGINE_BYTE)) == 0 &&
	    memcmp(reinterpret_cast<void*>(CREA_ICONE), CREA_ICONE_BYTE, sizeof(CREA_ICONE_BYTE)) == 0 &&
	    memcmp(reinterpret_cast<void*>(DESCRIZIONE), DESCRIZIONE_BYTE, sizeof(DESCRIZIONE_BYTE)) == 0) {
		g_crea = reinterpret_cast<tCrea>(pnt_aggancia(CREA_ICONE, CREA_ICONE_BYTE, sizeof(CREA_ICONE_BYTE),
		                                              reinterpret_cast<void*>(&mia_crea), "icone_buff (icone degli stati)"));
		g_descrizione = reinterpret_cast<tDescrizione>(pnt_aggancia(DESCRIZIONE, DESCRIZIONE_BYTE, sizeof(DESCRIZIONE_BYTE),
		                                                            reinterpret_cast<void*>(&mia_descrizione), "icone_buff (descrizione)"));
		g_ok = g_crea != nullptr && g_descrizione != nullptr;
	} else
		pnt_log("icone_buff: byte inattesi, modulo spento (eseguibile diverso?)");
	voci_icone_buff_avvio();
}
