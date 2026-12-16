// Project NT: motore Direct3D 11, strato delle cose nostre (scritta in alto, finestre nostre, cursore sopra di loro).
//
// Prima (e con DirectDraw) disegna_sopra (dllmain.cpp) scriveva con GDI direttamente sul fotogramma del gioco: col
// motore nuovo questo vuol dire rileggere dalla GPU tutta l'immagine (2560x1415 = 14 MB) e rimandarla a ogni
// fotogramma. Ora, col motore acceso, si disegna in uno strato a parte (una DIB grande come il fotogramma):
// - chi disegna dice dove, prima di disegnare (pnt_strato_area): scritta, finestre (interfaccia.cpp, copia), cursore;
// - alla fine si sistema l'alfa (GDI scrive l'alfa a 0: un pixel cambiato con alfa 0 diventa opaco; AlphaBlend sopra
//   lo sfondo trasparente da' gia' pixel premoltiplicati giusti) e si mandano alla GPU solo i rettangoli cambiati;
// - Present (motore_superfici.cpp) fonde lo strato sopra il fotogramma, nella catena di presentazione: il
//   bersaglio del client resta com'e'.
// Sfondo dello strato: CHIAVE con alfa 0 (non nero: le ombre nere delle scritte devono restare visibili).
// Per tornare al modo vecchio (GetDC sul fotogramma): [motore] strato = 0 in projectnt_diagnosi.ini.
//
// Finestre ferme (08/12/2026, prova del motore su un altro PC: con settings o market aperti da 165 a 120 FPS):
// prima a ogni fotogramma si puliva, ricopiava, sistemava e rimandava alla GPU tutta la finestra anche se non era
// cambiata. Ora un rettangolo disegnato con una versione (!= 0) resta nello strato al fotogramma dopo ("candidato");
// se chi disegna chiede pnt_strato_tieni con lo stesso rettangolo e la stessa versione, non si fa niente, salvo i
// pezzi coperti il fotogramma prima da altro (il cursore sopra la finestra), che si puliscono e si ridisegnano.
// Un candidato non chiesto, o toccato da un disegno nuovo prima di essere chiesto, si pulisce.
#include "motore_d3d11.hpp"

#include <cstring>

namespace motore {

void disegna_strato(ID3D11RenderTargetView* rtv, UINT w, UINT h, ID3D11ShaderResourceView* srv, const RECT& forbice);

namespace {

const uint32_t CHIAVE = 0x00010203;

struct Area {
	RECT r;
	unsigned long long versione;
};

struct Candidato {
	RECT r;
	unsigned long long versione;
	bool tenuto = false; // chiesto con pnt_strato_tieni: resta
	bool pulito = false; // gia' tolto dallo strato
	std::vector<RECT> sporchi; // pezzi coperti da altro il fotogramma prima (gia' puliti)
};

struct Strato {
	HDC dc = nullptr;
	HBITMAP bmp = nullptr;
	HGDIOBJ vecchio = nullptr;
	uint32_t* bit = nullptr;
	int w = 0, h = 0;
	std::vector<Area> ora;       // visibile in questo fotogramma (anche le parti tenute)
	std::vector<Candidato> cand; // disegnato il fotogramma prima con una versione
	std::vector<RECT> disegnati; // disegnati adesso: alfa da sistemare e da mandare alla GPU
	std::vector<RECT> puliti;    // tornati trasparenti: da mandare alla GPU
	ID3D11Texture2D* tex = nullptr;
	ID3D11ShaderResourceView* srv = nullptr;
	bool in_corso = false;
	bool contenuto = false;
	RECT unione = {};
};
Strato s;
bool g_acceso = true; // [motore] strato
bool g_tieni = true;  // [motore] tieni = 0: finestre ridisegnate a ogni fotogramma come prima (solo per confronti)
bool g_misura = false; // [motore] strato_log = 1: ogni 10 s nel log quanto lavoro fa lo strato
struct Misura {
	DWORD inizio = 0;
	unsigned fotogrammi = 0, tenute = 0;
	unsigned long long pixel = 0; // mandati alla GPU
	LARGE_INTEGER t0 = {};
	LONGLONG tempo = 0; // inizio -> fine dello strato (disegno compreso)
} g_m;

void riempi(const RECT& r)
{
	for (LONG y = r.top; y < r.bottom; ++y) {
		uint32_t* p = s.bit + static_cast<size_t>(y) * s.w + r.left;
		for (LONG x = r.left; x < r.right; ++x)
			*p++ = CHIAVE;
	}
}

void pulisci(const RECT& r)
{
	riempi(r);
	s.puliti.push_back(r);
}

bool taglia(RECT& r)
{
	r.left = r.left < 0 ? 0 : r.left;
	r.top = r.top < 0 ? 0 : r.top;
	r.right = r.right > s.w ? s.w : r.right;
	r.bottom = r.bottom > s.h ? s.h : r.bottom;
	return r.right > r.left && r.bottom > r.top;
}

void libera()
{
	if (s.dc) {
		SelectObject(s.dc, s.vecchio);
		DeleteDC(s.dc);
	}
	if (s.bmp) DeleteObject(s.bmp);
	if (s.srv) s.srv->Release();
	if (s.tex) s.tex->Release();
	s = Strato();
}

bool crea(int w, int h)
{
	libera();
	BITMAPINFO bi = {};
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = -h;
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	void* bit = nullptr;
	s.bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bit, nullptr, 0);
	if (s.bmp == nullptr)
		return false;
	s.dc = CreateCompatibleDC(nullptr);
	s.vecchio = SelectObject(s.dc, s.bmp);
	s.bit = static_cast<uint32_t*>(bit);
	s.w = w;
	s.h = h;
	RECT tutto = { 0, 0, w, h };
	riempi(tutto);
	pnt_log("motore: strato delle finestre nostre %dx%d", w, h);
	return true;
}

// Un disegno nuovo sta per toccare r: i candidati non ancora chiesti che lo incrociano si puliscono prima
void libera_sotto(const RECT& r)
{
	RECT x;
	for (Candidato& c : s.cand)
		if (!c.tenuto && !c.pulito && IntersectRect(&x, &c.r, &r)) {
			pulisci(c.r);
			c.pulito = true;
		}
}

} // namespace

// motore_superfici.cpp, presenta_su: fonde lo strato sopra il fotogramma appena copiato nella catena
void strato_componi(ID3D11Texture2D* retro, UINT w, UINT h)
{
	if (!s.contenuto || s.srv == nullptr || static_cast<UINT>(s.w) != w || static_cast<UINT>(s.h) != h)
		return;
	ID3D11RenderTargetView* rtv = nullptr;
	if (FAILED(g.dev->CreateRenderTargetView(retro, nullptr, &rtv)))
		return;
	disegna_strato(rtv, w, h, s.srv, s.unione);
	rtv->Release();
}

} // namespace motore

using motore::s;

HDC motore_strato_inizio(int w, int h)
{
	if (!motore_d3d11_acceso() || !motore::g_acceso || motore::g.dev == nullptr || w <= 0 || h <= 0)
		return nullptr;
	if (s.w != w || s.h != h || s.bmp == nullptr) {
		if (!motore::crea(w, h)) {
			motore::g_acceso = false;
			pnt_log("motore: strato non creato, torno a GetDC sul fotogramma");
			return nullptr;
		}
	}
	std::vector<motore::Area> prima;
	prima.swap(s.ora);
	s.cand.clear();
	s.disegnati.clear();
	s.puliti.clear();
	// candidati: rettangoli con versione che non si incrociano con altri rettangoli con versione
	RECT x;
	for (size_t i = 0; i < prima.size(); ++i) {
		if (prima[i].versione == 0)
			continue;
		bool solo = true;
		for (size_t j = 0; j < prima.size() && solo; ++j)
			if (j != i && prima[j].versione != 0 && IntersectRect(&x, &prima[i].r, &prima[j].r))
				solo = false;
		if (solo) {
			motore::Candidato c;
			c.r = prima[i].r;
			c.versione = prima[i].versione;
			s.cand.push_back(c);
		}
	}
	// tutto il resto si pulisce subito; dove copre un candidato, quel pezzo del candidato va ridisegnato
	for (const motore::Area& a : prima) {
		bool candidato = false;
		for (const motore::Candidato& c : s.cand)
			if (EqualRect(&c.r, &a.r) && c.versione == a.versione)
				candidato = true;
		if (candidato)
			continue;
		motore::pulisci(a.r);
		for (motore::Candidato& c : s.cand)
			if (IntersectRect(&x, &c.r, &a.r))
				c.sporchi.push_back(x);
	}
	s.in_corso = true;
	if (motore::g_misura)
		QueryPerformanceCounter(&motore::g_m.t0);
	return s.dc;
}

void pnt_strato_area(int sinistra, int sopra, int destra, int sotto, unsigned long long versione)
{
	if (!s.in_corso)
		return;
	RECT r = { sinistra, sopra, destra, sotto };
	if (!motore::taglia(r))
		return;
	motore::libera_sotto(r);
	s.ora.push_back({ r, versione });
	s.disegnati.push_back(r);
}

int pnt_strato_tieni(int sinistra, int sopra, int destra, int sotto, unsigned long long versione, const RECT** sporchi,
                     const PntModificaStrato* modifica)
{
	if (!s.in_corso || versione == 0 || !motore::g_tieni)
		return -1;
	RECT r = { sinistra, sopra, destra, sotto };
	if (!motore::taglia(r))
		return -1;
	for (motore::Candidato& c : s.cand) {
		if (c.tenuto || c.pulito || !EqualRect(&c.r, &r))
			continue;
		if (c.versione != versione) {
			if (!modifica || c.versione != modifica->precedente)
				continue;
			RECT x;
			if (IntersectRect(&x, &r, &modifica->area)) {
				// Riparti dal trasparente anche se la finestra si sposta o cambia alfa.
				motore::riempi(x);
				c.sporchi.push_back(x);
			}
		}
		c.tenuto = true;
		++motore::g_m.tenute;
		s.ora.push_back({ r, versione });
		for (const RECT& p : c.sporchi)
			s.disegnati.push_back(p);
		if (sporchi)
			*sporchi = c.sporchi.empty() ? nullptr : c.sporchi.data();
		return static_cast<int>(c.sporchi.size());
	}
	return -1;
}

void motore_strato_fine()
{
	if (!s.in_corso)
		return;
	s.in_corso = false;
	for (motore::Candidato& c : s.cand) // non chiesti: la finestra e' chiusa, cambiata o spostata
		if (!c.tenuto && !c.pulito) {
			motore::pulisci(c.r);
			c.pulito = true;
		}
	GdiFlush();
	// alfa: GDI (scritte, BitBlt) lascia l'alfa a 0 -> opaco; lo sfondo (CHIAVE, alfa 0) resta trasparente
	for (const RECT& r : s.disegnati) {
		for (LONG y = r.top; y < r.bottom; ++y) {
			uint32_t* p = s.bit + static_cast<size_t>(y) * s.w + r.left;
			for (LONG x = r.left; x < r.right; ++x, ++p) {
				uint32_t v = *p;
				if ((v >> 24) == 0 && v != motore::CHIAVE)
					*p = v | 0xFF000000u;
			}
		}
	}
	motore::BloccoGpu b;
	if (s.tex == nullptr) {
		D3D11_TEXTURE2D_DESC d = {};
		d.Width = s.w;
		d.Height = s.h;
		d.MipLevels = 1;
		d.ArraySize = 1;
		d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		d.SampleDesc.Count = 1;
		d.Usage = D3D11_USAGE_DEFAULT;
		d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		D3D11_SUBRESOURCE_DATA dati = { s.bit, static_cast<UINT>(s.w) * 4, 0 };
		if (FAILED(motore::g.dev->CreateTexture2D(&d, &dati, &s.tex)) ||
			FAILED(motore::g.dev->CreateShaderResourceView(s.tex, nullptr, &s.srv))) {
			motore::log_una_volta("strato", "texture dello strato non creata");
			s.contenuto = false;
			s.ora.clear(); // il fotogramma dopo niente da tenere
			return;
		}
	} else {
		for (const std::vector<RECT>* lista : { &s.puliti, &s.disegnati })
			for (const RECT& r : *lista) {
				D3D11_BOX box = { static_cast<UINT>(r.left), static_cast<UINT>(r.top), 0, static_cast<UINT>(r.right),
					static_cast<UINT>(r.bottom), 1 };
				motore::g.ctx->UpdateSubresource(s.tex, 0, &box, s.bit + static_cast<size_t>(r.top) * s.w + r.left,
					static_cast<UINT>(s.w) * 4, 0);
			}
	}
	if (motore::g_misura) {
		motore::Misura& m = motore::g_m;
		for (const std::vector<RECT>* lista : { &s.puliti, &s.disegnati })
			for (const RECT& r : *lista)
				m.pixel += static_cast<unsigned long long>(r.right - r.left) * (r.bottom - r.top);
		LARGE_INTEGER t1, f;
		QueryPerformanceCounter(&t1);
		QueryPerformanceFrequency(&f);
		m.tempo += t1.QuadPart - m.t0.QuadPart;
		++m.fotogrammi;
		DWORD ora = GetTickCount();
		if (m.inizio == 0)
			m.inizio = ora;
		else if (ora - m.inizio >= 10000) {
			pnt_log("strato: %u fotogrammi in %.1f s (%.0f FPS), finestre tenute %u, pixel mandati %llu per fotogramma, "
				"strato %.2f ms per fotogramma (tieni %d)", m.fotogrammi, (ora - m.inizio) / 1000.0,
				m.fotogrammi * 1000.0 / (ora - m.inizio), m.tenute, m.pixel / m.fotogrammi,
				m.tempo * 1000.0 / f.QuadPart / m.fotogrammi, motore::g_tieni ? 1 : 0);
			m = motore::Misura();
			m.inizio = ora;
		}
	}
	s.contenuto = !s.ora.empty();
	if (s.contenuto) {
		s.unione = s.ora[0].r;
		for (const motore::Area& a : s.ora)
			UnionRect(&s.unione, &s.unione, &a.r);
	}
}

void motore_strato_avvio(bool acceso, bool tieni, bool misura)
{
	motore::g_acceso = acceso;
	motore::g_tieni = tieni;
	motore::g_misura = misura;
}
