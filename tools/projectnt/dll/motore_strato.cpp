// Project NT: motore Direct3D 11, strato delle cose nostre (scritta in alto, finestre nostre, cursore sopra di loro).
//
// Prima (e con DirectDraw) disegna_sopra (dllmain.cpp) scriveva con GDI direttamente sul fotogramma del gioco: col
// motore nuovo questo vuol dire rileggere dalla GPU tutta l'immagine (2560x1415 = 14 MB) e rimandarla a ogni
// fotogramma. Ora, col motore acceso, si disegna in uno strato a parte (una DIB grande come il fotogramma):
// - all'inizio di ogni fotogramma si puliscono solo i rettangoli usati la volta prima;
// - chi disegna dice dove (pnt_strato_area): scritta, finestre (interfaccia.cpp, copia), cursore;
// - alla fine si sistema l'alfa (GDI scrive l'alfa a 0: un pixel cambiato con alfa 0 diventa opaco; AlphaBlend sopra
//   lo sfondo trasparente da' gia' pixel premoltiplicati giusti) e si mandano alla GPU solo quei rettangoli;
// - Present (motore_superfici.cpp) fonde lo strato sopra il fotogramma, nella catena di presentazione: il
//   bersaglio del client resta com'e'.
// Sfondo dello strato: CHIAVE con alfa 0 (non nero: le ombre nere delle scritte devono restare visibili).
// Per tornare al modo vecchio (GetDC sul fotogramma): [motore] strato = 0 in projectnt_diagnosi.ini.
#include "motore_d3d11.hpp"

#include <cstring>

namespace motore {

void disegna_strato(ID3D11RenderTargetView* rtv, UINT w, UINT h, ID3D11ShaderResourceView* srv, const RECT& forbice);

namespace {

const uint32_t CHIAVE = 0x00010203;

struct Strato {
	HDC dc = nullptr;
	HBITMAP bmp = nullptr;
	HGDIOBJ vecchio = nullptr;
	uint32_t* bit = nullptr;
	int w = 0, h = 0;
	std::vector<RECT> ora, prima;
	ID3D11Texture2D* tex = nullptr;
	ID3D11ShaderResourceView* srv = nullptr;
	bool tex_nuova = false;
	bool in_corso = false;
	bool contenuto = false;
	RECT unione = {};
};
Strato s;
bool g_acceso = true; // [motore] strato

void riempi(const RECT& r)
{
	for (LONG y = r.top; y < r.bottom; ++y) {
		uint32_t* p = s.bit + static_cast<size_t>(y) * s.w + r.left;
		for (LONG x = r.left; x < r.right; ++x)
			*p++ = CHIAVE;
	}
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
	for (const RECT& r : s.ora) // quello disegnato la volta prima
		motore::riempi(r);
	s.prima.swap(s.ora);
	s.ora.clear();
	s.in_corso = true;
	return s.dc;
}

void pnt_strato_area(int sinistra, int sopra, int destra, int sotto)
{
	if (!s.in_corso)
		return;
	RECT r = { sinistra, sopra, destra, sotto };
	if (motore::taglia(r))
		s.ora.push_back(r);
}

void motore_strato_fine()
{
	if (!s.in_corso)
		return;
	s.in_corso = false;
	GdiFlush();
	// alfa: GDI (scritte, BitBlt) lascia l'alfa a 0 -> opaco; lo sfondo (CHIAVE, alfa 0) resta trasparente
	for (const RECT& r : s.ora) {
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
			return;
		}
	} else {
		for (const std::vector<RECT>* lista : { &s.prima, &s.ora })
			for (const RECT& r : *lista) {
				D3D11_BOX box = { static_cast<UINT>(r.left), static_cast<UINT>(r.top), 0, static_cast<UINT>(r.right),
					static_cast<UINT>(r.bottom), 1 };
				motore::g.ctx->UpdateSubresource(s.tex, 0, &box, s.bit + static_cast<size_t>(r.top) * s.w + r.left,
					static_cast<UINT>(s.w) * 4, 0);
			}
	}
	s.contenuto = !s.ora.empty();
	if (s.contenuto) {
		s.unione = s.ora[0];
		for (const RECT& r : s.ora)
			UnionRect(&s.unione, &s.unione, &r);
	}
}

void motore_strato_avvio(bool acceso)
{
	motore::g_acceso = acceso;
}
