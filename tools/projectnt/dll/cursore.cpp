// Project NT: il gioco sceglie l'azione e il fotogramma, Windows sposta il cursore fra due fotogrammi del gioco.
// Se il cursore nativo non e' disponibile, resta il disegno del gioco. Sopra le finestre della DLL si ridisegna
// la freccia normale (azione 0), come sopra le finestre di Gravity, anche se sotto c'e' un mostro o un NPC.
// In cursors.act l'offset di ogni strato e' il centro dell'immagine rispetto alla punta del mouse.
#include "projectnt.hpp"

#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace {

constexpr int lato_massimo = 128;

struct Strato {
	int x, y, spr, tipo; // tipo 0 = immagine a palette, 1 = RGBA
	bool specchio;
	uint8_t alfa;
	float scala_x, scala_y;
};
struct Fotogramma {
	std::vector<Strato> strati;
	HCURSOR nativo = nullptr;
	ULONGLONG riprova_dopo = 0;
};
using Azione = std::vector<Fotogramma>;

bool g_provato = false, g_pronto = false;
std::vector<Azione> g_azioni;
std::vector<PntIcona> g_pal, g_rgba;      // immagini dello SPR (premoltiplicate)
// Una stessa immagine puo' cambiare dimensione durante l'animazione.
struct Variante {
	int tipo, spr;
	uint8_t alfa;
	bool specchio;
	int larghezza, altezza;

	bool operator<(const Variante& altra) const
	{
		return std::tie(tipo, spr, alfa, specchio, larghezza, altezza) <
		       std::tie(altra.tipo, altra.spr, altra.alfa, altra.specchio, altra.larghezza, altra.altezza);
	}
};
std::map<Variante, PntIcona> g_varianti;

template <typename T>
bool leggi(const std::vector<uint8_t>& d, size_t& o, T& v)
{
	if (o + sizeof(T) > d.size())
		return false;
	memcpy(&v, d.data() + o, sizeof(T));
	o += sizeof(T);
	return true;
}

bool leggi_spr(const std::vector<uint8_t>& d)
{
	if (d.size() < 8 || d[0] != 'S' || d[1] != 'P')
		return false;
	size_t o = 2;
	uint16_t ver = 0, npal = 0, nrgba = 0;
	leggi(d, o, ver);
	leggi(d, o, npal);
	if (ver >= 0x200)
		leggi(d, o, nrgba);
	if (d.size() < 1024)
		return false;
	const uint8_t* tavolozza = d.data() + d.size() - 1024; // 256 x RGBA (l'indice 0 e' trasparente)
	for (int i = 0; i < npal; ++i) {
		uint16_t w = 0, h = 0;
		if (!leggi(d, o, w) || !leggi(d, o, h))
			return false;
		std::vector<uint8_t> indici;
		indici.reserve(static_cast<size_t>(w) * h);
		if (ver >= 0x201) { // RLE: 0 seguito dal numero di zeri
			uint16_t n = 0;
			if (!leggi(d, o, n) || o + n > d.size())
				return false;
			for (size_t k = 0; k < n && indici.size() < static_cast<size_t>(w) * h; ++k) {
				uint8_t b = d[o + k];
				if (b == 0 && k + 1 < n) {
					uint8_t c = d[o + ++k];
					indici.insert(indici.end(), c == 0 ? 1 : c, 0);
				} else
					indici.push_back(b);
			}
			o += n;
		} else {
			if (o + static_cast<size_t>(w) * h > d.size())
				return false;
			indici.assign(d.begin() + o, d.begin() + o + static_cast<size_t>(w) * h);
			o += static_cast<size_t>(w) * h;
		}
		indici.resize(static_cast<size_t>(w) * h, 0);
		PntIcona ic;
		ic.w = w;
		ic.h = h;
		ic.pixel.resize(indici.size());
		for (size_t k = 0; k < indici.size(); ++k) {
			uint8_t idx = indici[k];
			if (idx == 0) {
				ic.pixel[k] = 0;
				continue;
			}
			const uint8_t* c = tavolozza + idx * 4;
			ic.pixel[k] = 0xff000000u | (c[0] << 16) | (c[1] << 8) | c[2];
		}
		g_pal.push_back(std::move(ic));
	}
	for (int i = 0; i < nrgba; ++i) { // ABGR, righe dal basso
		int16_t w = 0, h = 0;
		if (!leggi(d, o, w) || !leggi(d, o, h) || w <= 0 || h <= 0 || o + static_cast<size_t>(w) * h * 4 > d.size())
			return false;
		PntIcona ic;
		ic.w = w;
		ic.h = h;
		ic.pixel.resize(static_cast<size_t>(w) * h);
		for (int y = 0; y < h; ++y)
			for (int x = 0; x < w; ++x) {
				const uint8_t* p = d.data() + o + (static_cast<size_t>(h - 1 - y) * w + x) * 4;
				uint32_t a = p[0], b = p[1], g = p[2], r = p[3];
				ic.pixel[static_cast<size_t>(y) * w + x] = (a << 24) | ((r * a / 255) << 16) | ((g * a / 255) << 8) | (b * a / 255);
			}
		o += static_cast<size_t>(w) * h * 4;
		g_rgba.push_back(std::move(ic));
	}
	return true;
}

bool leggi_act(const std::vector<uint8_t>& d)
{
	if (d.size() < 16 || d[0] != 'A' || d[1] != 'C')
		return false;
	size_t o = 2;
	uint16_t ver = 0, nazioni = 0;
	leggi(d, o, ver);
	leggi(d, o, nazioni);
	o = 16;
	for (int a = 0; a < nazioni; ++a) {
		uint32_t nfot = 0;
		if (!leggi(d, o, nfot) || nfot > 1000)
			return false;
		Azione az;
		for (uint32_t f = 0; f < nfot; ++f) {
			o += 32; // riquadri (non usati)
			uint32_t nstrati = 0;
			if (!leggi(d, o, nstrati) || nstrati > 1000)
				return false;
			Fotogramma fot;
			for (uint32_t l = 0; l < nstrati; ++l) {
				int32_t x = 0, y = 0, spr = 0, specchio = 0, rot = 0, tipo = 0;
				uint32_t colore = 0xffffffff;
				float scala_x = 1.0f, scala_y = 1.0f;
				if (!leggi(d, o, x) || !leggi(d, o, y) || !leggi(d, o, spr) || !leggi(d, o, specchio))
					return false;
				if (ver >= 0x200) {
					if (!leggi(d, o, colore) || !leggi(d, o, scala_x))
						return false;
					scala_y = scala_x; // fino ad ACT 2.3 la scala e' unica
					if (ver >= 0x204 && !leggi(d, o, scala_y))
						return false;
					if (!leggi(d, o, rot) || !leggi(d, o, tipo))
						return false;
					if (ver >= 0x205)
						o += 8; // larghezza, altezza
				}
				fot.strati.push_back({ x, y, spr, tipo, specchio != 0, static_cast<uint8_t>(colore >> 24), scala_x, scala_y });
			}
			if (ver >= 0x200)
				o += 4; // evento
			if (ver >= 0x203) {
				uint32_t nattacchi = 0;
				if (!leggi(d, o, nattacchi) || nattacchi > 100)
					return false;
				o += nattacchi * 16;
			}
			az.push_back(std::move(fot));
		}
		g_azioni.push_back(std::move(az));
	}
	return !g_azioni.empty();
}

void carica()
{
	g_provato = true;
	std::vector<uint8_t> act, spr;
	if (!pnt_leggi_file("data\\sprite\\cursors.act", act) || !pnt_leggi_file("data\\sprite\\cursors.spr", spr)) {
		pnt_log("cursore: cursors.act/.spr non letti, resta il disegno del gioco");
		return;
	}
	g_pronto = leggi_spr(spr) && leggi_act(act);
	pnt_log("cursore: %s (%u azioni, %u immagini)", g_pronto ? "sprite del gioco pronto" : "file non validi",
	        static_cast<unsigned>(g_azioni.size()), static_cast<unsigned>(g_pal.size() + g_rgba.size()));
}

// Campiona al centro del pixel, senza sfumare i bordi degli sprite.
int pixel_sorgente(int pos, int originale, int destinazione)
{
	return (2 * pos + 1) * originale / (2 * destinazione);
}

// Immagine di uno strato, con scala, specchio e trasparenza (in cache)
const PntIcona* immagine(const Strato& s)
{
	const std::vector<PntIcona>& v = s.tipo == 1 ? g_rgba : g_pal;
	if (s.spr < 0 || s.spr >= static_cast<int>(v.size()))
		return nullptr;
	const PntIcona& o = v[s.spr];
	float larghezza = o.w * s.scala_x, altezza = o.h * s.scala_y;
	if (!(larghezza > 0 && larghezza <= lato_massimo && altezza > 0 && altezza <= lato_massimo))
		return nullptr;
	int w = std::max(1, static_cast<int>(larghezza + 0.5f));
	int h = std::max(1, static_cast<int>(altezza + 0.5f));
	Variante chiave{ s.tipo, s.spr, s.alfa, s.specchio, w, h };
	auto it = g_varianti.find(chiave);
	if (it != g_varianti.end())
		return &it->second;
	PntIcona n;
	n.w = w;
	n.h = h;
	n.pixel.resize(static_cast<size_t>(w) * h);
	for (int y = 0; y < h; ++y) {
		int sy = pixel_sorgente(y, o.h, h);
		for (int x = 0; x < w; ++x) {
			int sx = pixel_sorgente(x, o.w, w);
			uint32_t p = o.pixel[static_cast<size_t>(sy) * o.w + (s.specchio ? o.w - 1 - sx : sx)];
			if (s.alfa != 255) {
				uint32_t a = (p >> 24) * s.alfa / 255, r = ((p >> 16) & 0xff) * s.alfa / 255,
				         g = ((p >> 8) & 0xff) * s.alfa / 255, b = (p & 0xff) * s.alfa / 255;
				p = (a << 24) | (r << 16) | (g << 8) | b;
			}
			n.pixel[static_cast<size_t>(y) * w + x] = p;
		}
	}
	return &g_varianti.emplace(chiave, std::move(n)).first->second;
}

struct Pezzo {
	const PntIcona* immagine;
	int x, y;
};

// L'origine dello strato e' la stessa per Windows e per il disegno sopra le finestre della DLL.
bool prepara_pezzo(const Strato& s, Pezzo& pezzo)
{
	const PntIcona* ic = immagine(s);
	if (!ic || s.x < -lato_massimo || s.x > lato_massimo || s.y < -lato_massimo || s.y > lato_massimo)
		return false;
	pezzo = { ic, s.x - ic->w / 2, s.y - ic->h / 2 };
	return true;
}

Fotogramma* scegli_fotogramma(int azione, int indice, bool freccia)
{
	if (!g_provato)
		carica();
	if (!g_pronto)
		return nullptr;
	if (freccia) {
		// Come in 0x660d90 per l'azione 0: un fotogramma ogni 4 x 24 ms.
		if (g_azioni[0].empty())
			return nullptr;
		azione = 0;
		indice = static_cast<int>((GetTickCount() / 96) % g_azioni[0].size());
	}
	if (azione < 0 || azione >= static_cast<int>(g_azioni.size()) ||
	    indice < 0 || indice >= static_cast<int>(g_azioni[azione].size()))
		return nullptr;
	return &g_azioni[azione][indice];
}

bool disegna_sprite(HDC dc, int x, int y)
{
	const Fotogramma* fot = scegli_fotogramma(0, 0, true);
	if (!fot)
		return false;
	bool qualcosa = false;
	for (const Strato& s : fot->strati) {
		Pezzo pezzo;
		if (s.spr < 0 || !s.alfa || !prepara_pezzo(s, pezzo))
			continue;
		const PntIcona* ic = pezzo.immagine;
		pnt_disegna_pezzo(dc, x + pezzo.x, y + pezzo.y, ic->w, ic->h, ic);
		qualcosa = true;
	}
	return qualcosa;
}

} // namespace

void cursore_disegna(HDC dc, int x, int y)
{
	int m = pnt_s(96.0f); // lo sprite del cursore (anche animato) sta qui dentro
	pnt_strato_area(x - m, y - m, x + 2 * m, y + 2 * m); // motore Direct3D 11 (motore_strato.cpp)
	bool ok = false;
	__try {
		ok = disegna_sprite(dc, x, y);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		ok = false;
	}
	if (!ok) {
		int lato = pnt_s(32.0f);
		DrawIconEx(dc, x, y, LoadCursor(nullptr, IDC_ARROW), lato, lato, 0, nullptr, DI_NORMAL);
	}
}

namespace {

HWND g_finestra = nullptr;
HCURSOR g_cursore = nullptr, g_precedente = nullptr;
int g_richieste_visibilita = 0;
bool g_nativo_usato = false;
size_t g_nativi = 0;

// Colori premoltiplicati, compreso il canale alfa.
uint32_t sovrapponi(uint32_t sopra, uint32_t sotto)
{
	uint32_t residuo = 255 - (sopra >> 24);
	uint32_t risultato = 0;
	for (int k = 0; k < 32; k += 8) {
		uint32_t fondo = ((sotto >> k) & 255) * residuo;
		risultato |= (((sopra >> k) & 255) + (fondo + 127) / 255) << k;
	}
	return risultato;
}

HCURSOR crea_cursore(const Fotogramma& fot)
{
	// Includi sempre la punta (0, 0) nel riquadro, anche quando lo sprite e' tutto da una parte.
	std::vector<Pezzo> pezzi;
	pezzi.reserve(fot.strati.size());
	int sinistra = 0, alto = 0, destra = 1, basso = 1;
	for (const Strato& s : fot.strati) {
		if (s.spr < 0 || !s.alfa)
			continue;
		Pezzo pezzo;
		if (!prepara_pezzo(s, pezzo))
			return nullptr;
		pezzi.push_back(pezzo);
		sinistra = std::min(sinistra, pezzo.x);
		alto = std::min(alto, pezzo.y);
		destra = std::max(destra, pezzo.x + pezzo.immagine->w);
		basso = std::max(basso, pezzo.y + pezzo.immagine->h);
	}
	int ingombro = std::max(destra - sinistra, basso - alto);
	if (pezzi.empty() || ingombro > lato_massimo)
		return nullptr;
	int lato = 32;
	while (lato < ingombro)
		lato *= 2;

	BITMAPINFO info = {};
	auto& intestazione = info.bmiHeader;
	intestazione.biSize = sizeof(intestazione);
	intestazione.biWidth = lato;
	intestazione.biHeight = -lato; // prima riga in alto
	intestazione.biPlanes = 1;
	intestazione.biBitCount = 32;
	intestazione.biCompression = BI_RGB;
	void* dati = nullptr;
	HBITMAP colore = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &dati, nullptr, 0);
	if (!colore)
		return nullptr;
	auto pixel = static_cast<uint32_t*>(dati);
	std::fill_n(pixel, lato * lato, 0);
	for (const Pezzo& pezzo : pezzi) {
		const PntIcona* ic = pezzo.immagine;
		int x = pezzo.x - sinistra, y = pezzo.y - alto;
		for (int j = 0; j < ic->h; ++j)
			for (int i = 0; i < ic->w; ++i) {
				uint32_t& destinazione = pixel[(y + j) * lato + x + i];
				destinazione = sovrapponi(ic->pixel[j * ic->w + i], destinazione);
			}
	}

	bool visibile = false;
	uint8_t maschera[lato_massimo * lato_massimo / 8] = {};
	for (int i = 0; i < lato * lato; ++i) {
		if (pixel[i] >> 24)
			visibile = true;
		else
			maschera[i / 8] |= 128 >> (i % 8);
	}
	HCURSOR cursore = nullptr;
	if (visibile) {
		HBITMAP mono = CreateBitmap(lato, lato, 1, 1, maschera);
		if (mono) {
			ICONINFO icona = { FALSE, static_cast<DWORD>(-sinistra), static_cast<DWORD>(-alto), mono, colore };
			cursore = CreateIconIndirect(&icona);
			DeleteObject(mono);
		}
	}
	DeleteObject(colore);
	return cursore;
}

HCURSOR cursore_nativo(Fotogramma& fot)
{
	if (fot.nativo)
		return fot.nativo;
	if (g_nativi >= 512 || GetTickCount64() < fot.riprova_dopo)
		return nullptr;
	fot.nativo = crea_cursore(fot);
	if (fot.nativo) {
		++g_nativi;
	} else {
		// Un errore temporaneo di Windows non deve disattivare il fotogramma per tutta la sessione.
		fot.riprova_dopo = GetTickCount64() + 1000;
	}
	return fot.nativo;
}

void rilascia_cursore()
{
	if (g_cursore && GetCursor() == g_cursore)
		SetCursor(g_precedente);
	g_cursore = nullptr;
	while (g_richieste_visibilita > 0) {
		ShowCursor(FALSE);
		--g_richieste_visibilita;
	}
}

bool mostra_cursore(int azione, int indice)
{
	if (!g_finestra || GetForegroundWindow() != g_finestra)
		return false;
	POINT punto;
	RECT area;
	if (!GetCursorPos(&punto) || WindowFromPoint(punto) != g_finestra ||
	    !ScreenToClient(g_finestra, &punto) || !GetClientRect(g_finestra, &area) || !PtInRect(&area, punto))
		return false;
	Fotogramma* fot = scegli_fotogramma(azione, indice, cursore_sopra_finestre());
	HCURSOR cursore = fot ? cursore_nativo(*fot) : nullptr;
	if (!cursore)
		return false;
	if (!g_cursore)
		g_precedente = GetCursor();
	g_cursore = cursore;
	if (GetCursor() != g_cursore)
		SetCursor(g_cursore);

	CURSORINFO info = { sizeof(info) };
	if (!GetCursorInfo(&info))
		return false;
	if (!info.flags && !g_richieste_visibilita) {
		// ShowCursor modifica un contatore del thread. Annulla solo le nostre chiamate al rilascio.
		do {
			++g_richieste_visibilita;
		} while (ShowCursor(TRUE) < 0 && g_richieste_visibilita < 8);
		info.cbSize = sizeof(info);
		if (!GetCursorInfo(&info))
			return false;
	}
	if (!(info.flags & CURSOR_SHOWING) || info.hCursor != g_cursore)
		return false;
	static bool segnalato = false;
	if (!segnalato) {
		segnalato = true;
		pnt_log("cursore: nativo visibile, chiamate a ShowCursor %d", g_richieste_visibilita);
	}
	g_nativo_usato = true;
	return true;
}

using Disegna = void (__thiscall*)(void*, int, int, void*, void*, int, int, float, float, unsigned, int);

void __fastcall disegna_gioco(void* modo, void*, int x, int y, void* spr, void* act, int azione, int indice,
                              float scala, float angolo, unsigned colore, int opzioni)
{
	bool ok = false;
	__try {
		ok = mostra_cursore(azione, indice);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		ok = false;
	}
	if (ok)
		return;
	rilascia_cursore();
	reinterpret_cast<Disegna>(0x660f60)(modo, x, y, spr, act, azione, indice, scala, angolo, colore, opzioni);
}

} // namespace

void cursore_avvio(HWND finestra)
{
	if (GetWindowThreadProcessId(finestra, nullptr) != GetCurrentThreadId()) {
		pnt_log("cursore: thread diverso da quello della finestra, resta il disegno del gioco");
		return;
	}
	// Solo la chiamata che disegna il cursore, dopo la scelta del fotogramma da parte del gioco.
	auto chiamata = reinterpret_cast<unsigned char*>(0x660f1b);
	const unsigned char attesi[] = { 0xe8, 0x40, 0, 0, 0, 0x5f, 0x5e, 0x5b };
	if (memcmp(chiamata, attesi, sizeof(attesi)) != 0) {
		pnt_log("cursore: byte inattesi a 0x00660F1B, resta il disegno del gioco (eseguibile diverso?)");
		return;
	}
	DWORD vecchia;
	if (!VirtualProtect(chiamata, 5, PAGE_EXECUTE_READWRITE, &vecchia)) {
		pnt_log("cursore: VirtualProtect non riuscita (errore %lu), resta il disegno del gioco", GetLastError());
		return;
	}
	g_finestra = finestra;
	auto distanza = reinterpret_cast<uintptr_t>(&disegna_gioco) - reinterpret_cast<uintptr_t>(chiamata + 5);
	memcpy(chiamata + 1, &distanza, 4);
	if (!VirtualProtect(chiamata, 5, vecchia, &vecchia))
		pnt_log("cursore: ripristino della protezione non riuscito (errore %lu)", GetLastError());
	if (!FlushInstructionCache(GetCurrentProcess(), chiamata, 5))
		pnt_log("cursore: FlushInstructionCache non riuscita (errore %lu)", GetLastError());
	pnt_log("cursore: aggancio nativo installato");
}

bool cursore_messaggio(HWND finestra, UINT msg, WPARAM wp, LPARAM lp)
{
	if (finestra != g_finestra)
		return false;
	if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT && g_cursore && GetForegroundWindow() == finestra) {
		SetCursor(g_cursore);
		return true;
	}
	if (msg == WM_KILLFOCUS || msg == WM_DESTROY || (msg == WM_ACTIVATEAPP && !wp) ||
	    (msg == WM_SETCURSOR && LOWORD(lp) != HTCLIENT))
		rilascia_cursore();
	if (msg == WM_DESTROY) {
		for (Azione& azione : g_azioni)
			for (Fotogramma& fot : azione) {
				if (fot.nativo)
					DestroyCursor(fot.nativo);
				fot.nativo = nullptr;
				fot.riprova_dopo = 0;
			}
		g_nativi = 0;
		g_finestra = nullptr;
	}
	return false;
}

bool cursore_fine_fotogramma()
{
	if (!g_nativo_usato)
		rilascia_cursore();
	g_nativo_usato = false;
	return g_cursore != nullptr;
}
