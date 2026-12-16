// Project NT: il gioco sceglie l'azione e il fotogramma, Windows sposta il cursore fra due fotogrammi del gioco.
// Se il cursore nativo non e' disponibile, resta il disegno del gioco. Sopra le finestre della DLL si ridisegna
// la freccia (azione 0) o la mano sui controlli attivi (azione 2), anche se sotto c'e' un mostro o un NPC.
// In cursors.act l'offset di ogni strato e' il centro dell'immagine rispetto alla punta del mouse.
// Interface > Mouse cursor (voci_interfaccia.cpp, 14/12/2026): dimensione (scala degli strati e delle loro distanze dalla
// punta) e colore (ogni pixel diventa il colore scelto con la sua luminosita': il bordo scuro resta scuro). Valgono per
// il cursore nativo e per quello disegnato sopra le finestre della DLL; se il cursore nativo non e' disponibile il gioco
// disegna il suo, normale. L'oggetto trascinato sotto la freccia non cambia.
#include "projectnt.hpp"

#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace {

constexpr int lato_massimo = 256;

struct Strato {
	int x, y, spr, tipo; // tipo 0 = immagine a palette, 1 = RGBA
	bool specchio;
	uint8_t alfa;
	float scala_x, scala_y;
};
struct Nativo {
	HCURSOR nativo = nullptr;
	ULONGLONG riprova_dopo = 0;
};
struct Fotogramma {
	std::vector<Strato> strati;
	Nativo cursore;
};
using Azione = std::vector<Fotogramma>;

bool g_provato = false, g_pronto = false;
std::vector<Azione> g_azioni;
std::vector<PntIcona> g_pal, g_rgba;      // immagini dello SPR (premoltiplicate)
float g_scala = 1.0f;                      // Interface > Cursor size
uint32_t g_tinta = 0;                      // Interface > Cursor color: 0 = colori del gioco, altrimenti 0x01RRGGBB
// Una stessa immagine puo' cambiare dimensione durante l'animazione.
struct Variante {
	int tipo, spr;
	uint8_t alfa;
	bool specchio;
	int larghezza, altezza;
	uint32_t tinta;

	bool operator<(const Variante& altra) const
	{
		return std::tie(tipo, spr, alfa, specchio, larghezza, altezza, tinta) <
		       std::tie(altra.tipo, altra.spr, altra.alfa, altra.specchio, altra.larghezza, altra.altezza, altra.tinta);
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

bool leggi_spr(const std::vector<uint8_t>& d, std::vector<PntIcona>& pal, std::vector<PntIcona>& rgba, bool oggetto)
{
	if (d.size() < 8 || d[0] != 'S' || d[1] != 'P')
		return false;
	size_t o = 2;
	uint16_t ver = 0, npal = 0, nrgba = 0;
	leggi(d, o, ver);
	leggi(d, o, npal);
	if (ver >= 0x200)
		leggi(d, o, nrgba);
	if (d.size() < 1024 || (oggetto && (npal != 1 || nrgba != 0)))
		return false;
	const uint8_t* tavolozza = d.data() + d.size() - 1024; // 256 x RGBA (l'indice 0 e' trasparente)
	for (int i = 0; i < npal; ++i) {
		uint16_t w = 0, h = 0;
		if (!leggi(d, o, w) || !leggi(d, o, h) ||
		    (oggetto && (!w || !h || w > lato_massimo || h > lato_massimo)))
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
		if (oggetto && (o > d.size() - 1024 || indici.size() != static_cast<size_t>(w) * h ||
		                std::none_of(indici.begin(), indici.end(), [](uint8_t i) { return i != 0; })))
			return false;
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
		pal.push_back(std::move(ic));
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
		rgba.push_back(std::move(ic));
	}
	return true;
}

bool leggi_act(const std::vector<uint8_t>& d, std::vector<Azione>& azioni, bool oggetto)
{
	if (d.size() < 16 || d[0] != 'A' || d[1] != 'C')
		return false;
	size_t o = 2;
	uint16_t ver = 0, nazioni = 0;
	leggi(d, o, ver);
	leggi(d, o, nazioni);
	if (oggetto && nazioni != 1)
		return false;
	o = 16;
	for (int a = 0; a < nazioni; ++a) {
		uint32_t nfot = 0;
		if (!leggi(d, o, nfot) || nfot > 1000 || (oggetto && nfot != 1))
			return false;
		Azione az;
		for (uint32_t f = 0; f < nfot; ++f) {
			o += 32; // riquadri (non usati)
			uint32_t nstrati = 0;
			if (!leggi(d, o, nstrati) || nstrati > 1000 || (oggetto && nstrati != 1))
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
				if (oggetto && (spr != 0 || tipo || rot || specchio || colore != 0xffffffff ||
				                !(scala_x > 0 && scala_y > 0) || x < -lato_massimo || x > lato_massimo ||
				                y < -lato_massimo || y > lato_massimo))
					return false;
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
		azioni.push_back(std::move(az));
	}
	return !azioni.empty() && o <= d.size();
}

void carica()
{
	g_provato = true;
	std::vector<uint8_t> act, spr;
	if (!pnt_leggi_file("data\\sprite\\cursors.act", act) || !pnt_leggi_file("data\\sprite\\cursors.spr", spr)) {
		pnt_log("cursore: cursors.act/.spr non letti, resta il disegno del gioco");
		return;
	}
	g_pronto = leggi_spr(spr, g_pal, g_rgba, false) && leggi_act(act, g_azioni, false);
	pnt_log("cursore: %s (%u azioni, %u immagini)", g_pronto ? "sprite del gioco pronto" : "file non validi",
	        static_cast<unsigned>(g_azioni.size()), static_cast<unsigned>(g_pal.size() + g_rgba.size()));
}

// Campiona al centro del pixel, senza sfumare i bordi degli sprite.
int pixel_sorgente(int pos, int originale, int destinazione)
{
	return (2 * pos + 1) * originale / (2 * destinazione);
}

PntIcona trasforma_strato(const PntIcona& o, const Strato& s, int w, int h)
{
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
			if (g_tinta != 0 && (p >> 24) != 0) {
				// colore scelto x luminosita' del pixel (premoltiplicato: ogni canale resta <= alfa)
				uint32_t lum = (((p >> 16) & 0xff) * 77 + ((p >> 8) & 0xff) * 150 + (p & 0xff) * 29) >> 8;
				uint32_t r = ((g_tinta >> 16) & 0xff) * lum / 255, g = ((g_tinta >> 8) & 0xff) * lum / 255,
				         b = (g_tinta & 0xff) * lum / 255;
				p = (p & 0xff000000u) | (r << 16) | (g << 8) | b;
			}
			n.pixel[static_cast<size_t>(y) * w + x] = p;
		}
	}
	return n;
}

// Immagine di uno strato, con scala, specchio e trasparenza (in cache)
const PntIcona* immagine(const Strato& s)
{
	const std::vector<PntIcona>& v = s.tipo == 1 ? g_rgba : g_pal;
	if (s.spr < 0 || s.spr >= static_cast<int>(v.size()))
		return nullptr;
	const PntIcona& o = v[s.spr];
	float larghezza = o.w * s.scala_x * g_scala, altezza = o.h * s.scala_y * g_scala;
	if (!(larghezza > 0 && larghezza <= lato_massimo && altezza > 0 && altezza <= lato_massimo))
		return nullptr;
	int w = std::max(1, static_cast<int>(larghezza + 0.5f));
	int h = std::max(1, static_cast<int>(altezza + 0.5f));
	Variante chiave{ s.tipo, s.spr, s.alfa, s.specchio, w, h, g_tinta };
	auto it = g_varianti.find(chiave);
	if (it != g_varianti.end())
		return &it->second;
	return &g_varianti.emplace(chiave, trasforma_strato(o, s, w, h)).first->second;
}

struct Pezzo {
	const PntIcona* immagine;
	int x, y;
};

// L'origine dello strato e' la stessa per Windows e per il disegno sopra le finestre della DLL.
bool prepara_pezzo(const Strato& s, Pezzo& pezzo)
{
	const PntIcona* ic = immagine(s);
	int x = static_cast<int>(s.x * g_scala), y = static_cast<int>(s.y * g_scala); // distanza dalla punta, scalata
	if (!ic || x < -lato_massimo || x > lato_massimo || y < -lato_massimo || y > lato_massimo)
		return false;
	pezzo = { ic, x - ic->w / 2, y - ic->h / 2 };
	return true;
}

ULONGLONG inizio_clic = 0;

Fotogramma* scegli_fotogramma(int azione, int indice, PntCursore forma)
{
	if (!g_provato)
		carica();
	if (!g_pronto)
		return nullptr;
	if (forma != PntCursore::Gioco) {
		// La mano riproduce un solo ciclo al clic e resta ferma durante il passaggio.
		azione = forma == PntCursore::Mano ? 2 : 0;
		if (azione >= static_cast<int>(g_azioni.size()) || g_azioni[azione].empty())
			return nullptr;
		const auto n = g_azioni[azione].size();
		if (forma == PntCursore::Mano) {
			// cursors.act, azione 2: riposo seguito da due fotogrammi da 100 ms.
			const auto passo = 1 + (GetTickCount64() - inizio_clic) / 100;
			indice = inizio_clic && passo < n ? static_cast<int>(passo) : 0;
		} else
			indice = static_cast<int>((GetTickCount() / 96) % n);
	}
	if (azione < 0 || azione >= static_cast<int>(g_azioni.size()) ||
	    indice < 0 || indice >= static_cast<int>(g_azioni[azione].size()))
		return nullptr;
	return &g_azioni[azione][indice];
}

bool disegna_sprite(HDC dc, int x, int y, PntCursore forma)
{
	const Fotogramma* fot = scegli_fotogramma(0, 0, forma);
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

void cursore_clic()
{
	inizio_clic = GetTickCount64();
}

void cursore_disegna(HDC dc, int x, int y, PntCursore forma)
{
	int m = pnt_s(96.0f * g_scala); // lo sprite del cursore (anche animato) sta qui dentro
	pnt_strato_area(x - m, y - m, x + 2 * m, y + 2 * m); // motore Direct3D 11 (motore_strato.cpp)
	bool ok = false;
	__try {
		ok = disegna_sprite(dc, x, y, forma);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		ok = false;
	}
	if (!ok) {
		int lato = pnt_s(32.0f);
		bool mano = forma == PntCursore::Mano;
		DrawIconEx(dc, x - (mano ? lato / 3 : 0), y, LoadCursor(nullptr, mano ? IDC_HAND : IDC_ARROW), lato, lato, 0, nullptr, DI_NORMAL);
	}
}

namespace {

HWND g_finestra = nullptr;
HCURSOR g_cursore = nullptr, g_precedente = nullptr;
int g_richieste_visibilita = 0;
bool g_nativo_usato = false;
size_t g_nativi = 0;
int g_dpi = USER_DEFAULT_SCREEN_DPI;
ULONGLONG g_prossima_misura = 0;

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

HCURSOR crea_cursore(const Fotogramma& fot, const Pezzo* oggetto)
{
	// Includi sempre la punta (0, 0) nel riquadro, anche quando lo sprite e' tutto da una parte.
	std::vector<Pezzo> pezzi;
	pezzi.reserve(fot.strati.size() + 1);
	if (oggetto)
		pezzi.push_back(*oggetto); // sotto la freccia, come nel gioco
	int sinistra = 0, alto = 0, destra = 1, basso = 1;
	for (const Strato& s : fot.strati) {
		if (s.spr < 0 || !s.alfa)
			continue;
		Pezzo pezzo;
		if (!prepara_pezzo(s, pezzo))
			return nullptr;
		pezzi.push_back(pezzo);
	}
	if (pezzi.size() == (oggetto ? 1u : 0u))
		return nullptr;
	for (const Pezzo& pezzo : pezzi) {
		sinistra = std::min(sinistra, pezzo.x);
		alto = std::min(alto, pezzo.y);
		destra = std::max(destra, pezzo.x + pezzo.immagine->w);
		basso = std::max(basso, pezzo.y + pezzo.immagine->h);
	}
	const int ingombro = std::max(destra - sinistra, basso - alto);
	if (ingombro > lato_massimo)
		return nullptr;
	// Componi in pixel del gioco. Un lato multiplo di 32 mantiene esatte anche le scale 125% e 150%.
	int base = 32;
	while (base < ingombro)
		base *= 2;
	std::vector<uint32_t> immagine(base * base);
	for (const Pezzo& pezzo : pezzi) {
		const PntIcona* ic = pezzo.immagine;
		int x = pezzo.x - sinistra, y = pezzo.y - alto;
		for (int j = 0; j < ic->h; ++j)
			for (int i = 0; i < ic->w; ++i) {
				uint32_t& destinazione = immagine[(y + j) * base + x + i];
				destinazione = sovrapponi(ic->pixel[j * ic->w + i], destinazione);
			}
	}
	auto fisico = [](int pixel) { return MulDiv(pixel, g_dpi, USER_DEFAULT_SCREEN_DPI); };
	const int dimensione = fisico(base);
	// CreateBitmap richiede righe della maschera allineate a 16 bit.
	const int lato = std::max(32, (dimensione + 15) & ~15);
	std::vector<uint8_t> maschera(lato * lato / 8, 0xff);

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
	bool visibile = false;
	for (int y = 0; y < dimensione; ++y) {
		int sy = pixel_sorgente(y, base, dimensione);
		for (int x = 0; x < dimensione; ++x) {
			int i = y * lato + x;
			pixel[i] = immagine[sy * base + pixel_sorgente(x, base, dimensione)];
			if (pixel[i] >> 24) {
				visibile = true;
				maschera[i / 8] &= static_cast<uint8_t>(~(128 >> (i % 8)));
			}
		}
	}
	HCURSOR cursore = nullptr;
	if (visibile) {
		HBITMAP mono = CreateBitmap(lato, lato, 1, 1, maschera.data());
		if (mono) {
			ICONINFO icona = { FALSE, static_cast<DWORD>(fisico(-sinistra)), static_cast<DWORD>(fisico(-alto)), mono, colore };
			cursore = CreateIconIndirect(&icona);
			DeleteObject(mono);
		}
	}
	DeleteObject(colore);
	return cursore;
}

// Il gioco chiama 0x779a27 per lo sprite trascinato e subito dopo 0x660f1b per la freccia.
// Conserva gli argomenti solo fino alla scelta del fotogramma della freccia nello stesso giro.
struct DisegnoOggetto {
	void* modo;
	int x, y;
	void* spr;
	void* act;
};
DisegnoOggetto g_in_attesa = {};
bool g_disegno_oggetto = false;
std::string g_nome;
PntIcona g_icona;
Pezzo g_pezzo = {};
std::map<const Fotogramma*, Nativo> g_combinati;

HCURSOR cursore_nativo(Fotogramma& fot, bool trascina)
{
	Nativo& voce = trascina ? g_combinati[&fot] : fot.cursore;
	if (voce.nativo)
		return voce.nativo;
	if (g_nativi >= 512 || GetTickCount64() < voce.riprova_dopo)
		return nullptr;
	voce.nativo = crea_cursore(fot, trascina ? &g_pezzo : nullptr);
	if (voce.nativo) {
		++g_nativi;
	} else {
		// Un errore temporaneo di Windows non deve disattivare il fotogramma per tutta la sessione.
		voce.riprova_dopo = GetTickCount64() + 1000;
	}
	return voce.nativo;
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

void libera_combinati()
{
	for (const auto& voce : g_combinati) {
		HCURSOR h = voce.second.nativo;
		if (!h)
			continue;
		if (g_cursore == h)
			rilascia_cursore();
		DestroyCursor(h);
		--g_nativi;
	}
	g_combinati.clear();
}

void libera_oggetto()
{
	libera_combinati();
	g_nome.clear();
	g_icona = {};
	g_pezzo = {};
}

void libera_fotogrammi()
{
	for (Azione& azione : g_azioni)
		for (Fotogramma& fot : azione) {
			if (fot.cursore.nativo) {
				DestroyCursor(fot.cursore.nativo);
				--g_nativi;
			}
			fot.cursore = {};
		}
}

// Con compatibilita' "Sistema" il gioco vede 96 DPI anche quando Windows ingrandisce la finestra.
// Misura quanto occupano sullo schermo 96 pixel del client, senza cambiare la modalita' DPI del gioco.
void aggiorna_scala()
{
	ULONGLONG ora = GetTickCount64();
	if (ora < g_prossima_misura)
		return;
	g_prossima_misura = ora + 250;
	static auto converti = reinterpret_cast<decltype(&LogicalToPhysicalPointForPerMonitorDPI)>(
	    GetProcAddress(GetModuleHandleA("user32.dll"), "LogicalToPhysicalPointForPerMonitorDPI"));
	POINT inizio = {};
	if (!converti || !ClientToScreen(g_finestra, &inizio))
		return;
	POINT fine = { inizio.x + USER_DEFAULT_SCREEN_DPI, inizio.y };
	if (!converti(g_finestra, &inizio) || !converti(g_finestra, &fine))
		return;
	int dpi = fine.x - inizio.x;
	if (dpi == g_dpi || dpi <= 0 || dpi > 5 * USER_DEFAULT_SCREEN_DPI)
		return;
	rilascia_cursore();
	libera_combinati(); // conserva lo sprite dell'eventuale oggetto in mano
	libera_fotogrammi();
	g_dpi = dpi;
	pnt_log("cursore: scala di Windows %d DPI", dpi);
}

// Il client (0x660f60) scala la distanza tra primo e ultimo pixel anche a scala unitaria.
int lato_oggetto(int pixel, float scala)
{
	float lato = (pixel - 1) * scala;
	if (!(lato > 0 && lato <= lato_massimo))
		return 0;
	return std::max(1, static_cast<int>(lato + 0.5f));
}

constexpr unsigned colore_oggetto = 0xfaffffff;

// Come nel gioco: texture A1R5G5B5, filtro bilineare e alfa del disegno.
// I colori dello SPR a palette sono opachi o zero. Premoltiplica solo dopo il filtro per Windows.
PntIcona filtra_oggetto(const PntIcona& src, int w, int h)
{
	PntIcona icona;
	icona.w = w;
	icona.h = h;
	icona.pixel.resize(static_cast<size_t>(w) * h);
	for (int y = 0; y < h; ++y) {
		float v = std::max(0.f, (y + 0.5f) * src.h / h - 0.5f);
		int y0 = static_cast<int>(v), y1 = std::min(y0 + 1, src.h - 1);
		v -= y0;
		for (int x = 0; x < w; ++x) {
			float u = std::max(0.f, (x + 0.5f) * src.w / w - 0.5f);
			int x0 = static_cast<int>(u), x1 = std::min(x0 + 1, src.w - 1);
			u -= x0;
			auto canale = [&](int bit) {
				auto leggi = [&](int i, int j) {
					uint32_t p = src.pixel[j * src.w + i];
					if (bit == 24)
						return static_cast<float>(p >> 24);
					uint32_t c = (p >> (bit + 3)) & 31;
					return static_cast<float>((c << 3) | (c >> 2));
				};
				float sopra = leggi(x0, y0) * (1 - u) + leggi(x1, y0) * u;
				float sotto = leggi(x0, y1) * (1 - u) + leggi(x1, y1) * u;
				return sopra * (1 - v) + sotto * v;
			};
			float alfa = canale(24) * (colore_oggetto >> 24) / 255.f;
			uint32_t p = static_cast<uint32_t>(alfa + 0.5f) << 24;
			for (int bit = 0; bit < 24; bit += 8)
				p |= static_cast<uint32_t>(canale(bit) * alfa / 255.f + 0.5f) << bit;
			icona.pixel[y * w + x] = p;
		}
	}
	return icona;
}

bool prepara_oggetto(const void* modo)
{
	// CGameMode + 0x324: nome dello sprite scelto dal gioco, stringa MSVC a 32 bit.
	const auto* p = static_cast<const uint8_t*>(modo);
	if (!p || *reinterpret_cast<const uint32_t*>(p) != 0xd3246c)
		return false;
	const char cartella[] = "\xbe\xc6\xc0\xcc\xc5\xdb\\"; // oggetti, in coreano
	uint32_t n = *reinterpret_cast<const uint32_t*>(p + 0x334);
	uint32_t cap = *reinterpret_cast<const uint32_t*>(p + 0x338);
	if (n < sizeof(cartella) || n > 200 || cap < n)
		return false;
	const char* nome = cap < 16 ? reinterpret_cast<const char*>(p + 0x324) :
	                             *reinterpret_cast<const char* const*>(p + 0x324);
	if (!nome || memcmp(nome, cartella, sizeof(cartella) - 1) || memchr(nome, 0, n))
		return false;
	if (g_nome.size() == n && !memcmp(nome, g_nome.data(), n))
		return g_pezzo.immagine != nullptr;

	libera_oggetto();
	g_nome.assign(nome, n);
	if (g_nome.find_first_of("\\/:", sizeof(cartella) - 1) != std::string::npos)
		return false;
	// Solo sprite statici a uno strato. Per gli altri resta il disegno originale.
	std::string base = "data\\sprite\\" + g_nome;
	std::vector<uint8_t> spr, act;
	std::vector<PntIcona> pal, rgba;
	std::vector<Azione> azioni;
	if (!pnt_leggi_file((base + ".act").c_str(), act) || !leggi_act(act, azioni, true) ||
	    !pnt_leggi_file((base + ".spr").c_str(), spr) || !leggi_spr(spr, pal, rgba, true))
		return false;
	const Strato& s = azioni[0][0].strati[0];
	const int w = lato_oggetto(pal[0].w, s.scala_x);
	const int h = lato_oggetto(pal[0].h, s.scala_y);
	if (!w || !h)
		return false;
	// Gli oggetti usano tutti l'indice 0 del proprio SPR: non condividere la cache della freccia.
	g_icona = filtra_oggetto(pal[0], w, h);
	g_pezzo = { &g_icona, s.x - g_icona.w / 2, s.y - g_icona.h / 2 };
	return true;
}

bool mostra_cursore(int azione, int indice, bool trascina)
{
	if (!g_finestra || GetForegroundWindow() != g_finestra)
		return false;
	POINT punto;
	RECT area;
	if (!GetCursorPos(&punto) || WindowFromPoint(punto) != g_finestra ||
	    !ScreenToClient(g_finestra, &punto) || !GetClientRect(g_finestra, &area) || !PtInRect(&area, punto))
		return false;
	aggiorna_scala();
	auto forma = cursore_finestre();
	if (trascina && forma == PntCursore::Mano)
		forma = PntCursore::Freccia;
	Fotogramma* fot = scegli_fotogramma(azione, indice, forma);
	HCURSOR cursore = fot ? cursore_nativo(*fot, trascina) : nullptr;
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
	static bool oggetto_segnalato = false;
	if (trascina && !oggetto_segnalato) {
		oggetto_segnalato = true;
		pnt_log("cursore: oggetto e puntatore visibili nello stesso cursore nativo");
	}
	g_nativo_usato = true;
	return true;
}

using Disegna = void (__thiscall*)(void*, int, int, void*, void*, int, int, float, float, unsigned, int);

void __fastcall disegna_oggetto(void* modo, void*, int x, int y, void* spr, void* act, int azione, int indice,
                                float scala, float angolo, unsigned colore, int opzioni)
{
	__try {
		g_disegno_oggetto = true;
		if (spr && act && !azione && !indice && scala == 1 && angolo == 0 && colore == colore_oggetto &&
		    opzioni == 0x201 && prepara_oggetto(modo)) {
			g_in_attesa = { modo, x, y, spr, act };
			return;
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		// Nome non leggibile: il client disegna lo sprite normalmente.
	}
	reinterpret_cast<Disegna>(0x660f60)(modo, x, y, spr, act, azione, indice, scala, angolo, colore, opzioni);
}

void __fastcall disegna_gioco(void* modo, void*, int x, int y, void* spr, void* act, int azione, int indice,
                              float scala, float angolo, unsigned colore, int opzioni)
{
	DisegnoOggetto ogg = g_in_attesa;
	g_in_attesa = {};
	bool trascina = ogg.modo && ogg.modo == modo;
	bool ok = false;
	__try {
		ok = mostra_cursore(azione, indice, trascina);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		ok = false;
	}
	if (ok)
		return;
	rilascia_cursore();
	if (trascina)
		reinterpret_cast<Disegna>(0x660f60)(modo, ogg.x, ogg.y, ogg.spr, ogg.act, 0, 0, 1, 0, colore_oggetto, 0x201);
	reinterpret_cast<Disegna>(0x660f60)(modo, x, y, spr, act, azione, indice, scala, angolo, colore, opzioni);
}

bool aggancia(unsigned char* chiamata, decltype(&disegna_gioco) funzione)
{
	DWORD vecchia;
	if (!VirtualProtect(chiamata, 5, PAGE_EXECUTE_READWRITE, &vecchia)) {
		pnt_log("cursore: VirtualProtect non riuscita (errore %lu), resta il disegno del gioco", GetLastError());
		return false;
	}
	auto distanza = reinterpret_cast<uintptr_t>(funzione) - reinterpret_cast<uintptr_t>(chiamata + 5);
	memcpy(chiamata + 1, &distanza, 4);
	if (!VirtualProtect(chiamata, 5, vecchia, &vecchia))
		pnt_log("cursore: ripristino della protezione non riuscito (errore %lu)", GetLastError());
	if (!FlushInstructionCache(GetCurrentProcess(), chiamata, 5))
		pnt_log("cursore: FlushInstructionCache non riuscita (errore %lu)", GetLastError());
	return true;
}

} // namespace

void cursore_avvio(HWND finestra)
{
	if (GetWindowThreadProcessId(finestra, nullptr) != GetCurrentThreadId()) {
		pnt_log("cursore: thread diverso da quello della finestra, resta il disegno del gioco");
		return;
	}
	auto chiamata = reinterpret_cast<unsigned char*>(0x660f1b);
	const unsigned char attesi[] = { 0xe8, 0x40, 0, 0, 0, 0x5f, 0x5e, 0x5b };
	if (memcmp(chiamata, attesi, sizeof(attesi)) != 0) {
		pnt_log("cursore: byte inattesi a 0x00660F1B, resta il disegno del gioco (eseguibile diverso?)");
		return;
	}
	if (!aggancia(chiamata, disegna_gioco))
		return;
	g_finestra = finestra;
	auto oggetto = reinterpret_cast<unsigned char*>(0x779a27);
	const unsigned char attesi_oggetto[] = { 0xe8, 0x34, 0x75, 0xee, 0xff, 0xc6, 0x45, 0xfc, 0x04 };
	// Verifica anche la chiamata successiva a 0x660d90 prima di rinviare il disegno dell'oggetto.
	const unsigned char poi_cursore[] = { 0x8b, 0xcb, 0xe8, 0x36, 0x73, 0xee, 0xff };
	if (memcmp(oggetto, attesi_oggetto, sizeof(attesi_oggetto)) ||
	    memcmp(oggetto + (0x779a53 - 0x779a27), poi_cursore, sizeof(poi_cursore)) ||
	    !aggancia(oggetto, disegna_oggetto))
		pnt_log("cursore: aggancio a 0x00779A27 non disponibile, il gioco disegna gli oggetti trascinati");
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
		g_in_attesa = {};
		libera_fotogrammi();
		libera_oggetto();
		g_prossima_misura = 0;
		g_dpi = USER_DEFAULT_SCREEN_DPI;
		g_finestra = nullptr;
	}
	return false;
}

bool cursore_fine_fotogramma()
{
	if (!g_disegno_oggetto && !g_nome.empty())
		libera_oggetto();
	g_disegno_oggetto = false;
	if (!g_nativo_usato)
		rilascia_cursore();
	g_in_attesa = {};
	g_nativo_usato = false;
	return g_cursore != nullptr;
}

// voci_interfaccia.cpp: Interface > Mouse cursor. scala_pct 100 = come il gioco; colore < 0 = colori del gioco.
// I cursori di Windows e le immagini gia' pronte si rifanno con i valori nuovi.
void cursore_imposta(int scala_pct, int colore)
{
	float scala = std::min(std::max(scala_pct, 50), 300) / 100.0f;
	uint32_t tinta = colore < 0 ? 0 : (0x01000000u | (static_cast<uint32_t>(colore) & 0xFFFFFF));
	if (scala == g_scala && tinta == g_tinta)
		return;
	g_scala = scala;
	g_tinta = tinta;
	g_varianti.clear();
	HCURSOR in_uso = g_cursore;
	rilascia_cursore();
	for (Azione& azione : g_azioni)
		for (Fotogramma& fot : azione) {
			if (fot.cursore.nativo && fot.cursore.nativo != in_uso)
				DestroyCursor(fot.cursore.nativo);
			fot.cursore = Nativo();
		}
	for (auto& c : g_combinati)
		if (c.second.nativo && c.second.nativo != in_uso)
			DestroyCursor(c.second.nativo);
	g_combinati.clear();
	if (in_uso)
		DestroyCursor(in_uso);
	g_nativi = 0;
}
