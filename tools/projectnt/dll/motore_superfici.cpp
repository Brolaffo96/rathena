// Project NT: motore Direct3D 11, parte DirectDraw (oggetto DirectDraw, superfici, clipper, presentazione).
// Spiegazione generale in motore_d3d11.hpp.
#include "motore_d3d11.hpp"

#include <cstdarg>
#include <cstdio>
#include <algorithm>
#include <cstring>
#include <intrin.h>
#include <set>
#include <string>

namespace motore {

Gpu g;

const GUID IID_DD7 = { 0x15e65ec0, 0x3b9c, 0x11d2, { 0xb9, 0x2f, 0x00, 0x60, 0x97, 0x97, 0xea, 0x5b } };
const GUID IID_DD1 = { 0x6C14DB80, 0xA733, 0x11CE, { 0xA5, 0x21, 0x00, 0x20, 0xAF, 0x0B, 0xE5, 0x60 } };
const GUID IID_SUP7 = { 0x06675a80, 0x3b9b, 0x11d2, { 0xb9, 0x2f, 0x00, 0x60, 0x97, 0x97, 0xea, 0x5b } };
const GUID IID_D3D7 = { 0xf5049e77, 0x4861, 0x11d2, { 0xa4, 0x07, 0x00, 0xa0, 0xc9, 0x06, 0x29, 0xa8 } };
const GUID IID_DEV7 = { 0xf5049e79, 0x4861, 0x11d2, { 0xa4, 0x07, 0x00, 0xa0, 0xc9, 0x06, 0x29, 0xa8 } };
const GUID IID_TNL = { 0xf5049e78, 0x4861, 0x11d2, { 0xa4, 0x07, 0x00, 0xa0, 0xc9, 0x06, 0x29, 0xa8 } };
const GUID IID_HAL = { 0x84e63de0, 0x46aa, 0x11cf, { 0x81, 0x6f, 0x00, 0x00, 0xc0, 0x20, 0x15, 0x6e } };
const GUID IID_RGB = { 0xa4665c60, 0x2673, 0x11cf, { 0xa3, 0x1a, 0x00, 0xaa, 0x00, 0xb9, 0x33, 0x56 } };
const GUID IID_UNK = { 0x00000000, 0x0000, 0x0000, { 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

namespace {
CRITICAL_SECTION g_cs_log;
std::set<std::string> g_detti;
}

void log_una_volta(const char* chiave, const char* fmt, ...)
{
	EnterCriticalSection(&g_cs_log);
	bool nuovo = g_detti.insert(chiave).second;
	LeaveCriticalSection(&g_cs_log);
	if (!nuovo)
		return;
	char b[512];
	va_list ap;
	va_start(ap, fmt);
	vsprintf_s(b, fmt, ap);
	va_end(ap);
	pnt_log("motore: %s", b);
}

std::string guid_testo(REFIID i)
{
	char b[64];
	sprintf_s(b, "%08lX-%04X-%04X-%02X%02X", i.Data1, i.Data2, i.Data3, i.Data4[0], i.Data4[1]);
	return b;
}

// --- Formati ---------------------------------------------------------------------------------------------------------

namespace {
uint32_t* g_tab16[4] = {}; // R5G6B5, X1R5G5B5, A1R5G5B5, A4R4G4B4 -> BGRA

inline uint32_t e5(uint32_t x) { return (x << 3) | (x >> 2); }
inline uint32_t e6(uint32_t x) { return (x << 2) | (x >> 4); }

uint32_t calcola_bgra(Formato f, uint32_t v)
{
	switch (f) {
	case F_X8R8G8B8: return v | 0xFF000000u;
	case F_A8R8G8B8: return v;
	case F_R5G6B5: return 0xFF000000u | (e5((v >> 11) & 31) << 16) | (e6((v >> 5) & 63) << 8) | e5(v & 31);
	case F_X1R5G5B5: return 0xFF000000u | (e5((v >> 10) & 31) << 16) | (e5((v >> 5) & 31) << 8) | e5(v & 31);
	case F_A1R5G5B5:
		return ((v & 0x8000) ? 0xFF000000u : 0) | (e5((v >> 10) & 31) << 16) | (e5((v >> 5) & 31) << 8) | e5(v & 31);
	case F_A4R4G4B4:
		return (((v >> 12) & 15) * 17u << 24) | (((v >> 8) & 15) * 17u << 16) | (((v >> 4) & 15) * 17u << 8) |
			((v & 15) * 17u);
	default: return v;
	}
}

int indice16(Formato f)
{
	switch (f) {
	case F_R5G6B5: return 0;
	case F_X1R5G5B5: return 1;
	case F_A1R5G5B5: return 2;
	case F_A4R4G4B4: return 3;
	default: return -1;
	}
}

void prepara_tabelle()
{
	const Formato f[4] = { F_R5G6B5, F_X1R5G5B5, F_A1R5G5B5, F_A4R4G4B4 };
	for (int i = 0; i < 4; ++i) {
		g_tab16[i] = new uint32_t[65536];
		for (uint32_t v = 0; v < 65536; ++v)
			g_tab16[i][v] = calcola_bgra(f[i], v);
	}
}
} // namespace

uint32_t in_bgra(Formato f, uint32_t v)
{
	int i = indice16(f);
	if (i >= 0 && g_tab16[i] != nullptr)
		return g_tab16[i][v & 0xFFFF];
	return calcola_bgra(f, v);
}

uint32_t da_bgra(Formato f, uint32_t c)
{
	uint32_t a = c >> 24, r = (c >> 16) & 255, gg = (c >> 8) & 255, b = c & 255;
	switch (f) {
	case F_X8R8G8B8: return c & 0xFFFFFF;
	case F_A8R8G8B8: return c;
	case F_R5G6B5: return ((r >> 3) << 11) | ((gg >> 2) << 5) | (b >> 3);
	case F_X1R5G5B5: return ((r >> 3) << 10) | ((gg >> 3) << 5) | (b >> 3);
	case F_A1R5G5B5: return (a >= 128 ? 0x8000 : 0) | ((r >> 3) << 10) | ((gg >> 3) << 5) | (b >> 3);
	case F_A4R4G4B4: return ((a >> 4) << 12) | ((r >> 4) << 8) | ((gg >> 4) << 4) | (b >> 4);
	default: return c;
	}
}

int byte_per_pixel(Formato f)
{
	switch (f) {
	case F_R5G6B5: case F_X1R5G5B5: case F_A1R5G5B5: case F_A4R4G4B4: case F_Z16: return 2;
	case F_NESSUNO: return 0;
	default: return 4;
	}
}

bool e_z(Formato f) { return f == F_Z16 || f == F_Z24 || f == F_Z32; }

Formato formato_da(const DDPIXELFORMAT& p)
{
	if (p.dwFlags & DDPF_ZBUFFER) {
		if (p.dwZBufferBitDepth == 16) return F_Z16;
		if (p.dwZBufferBitDepth == 24 || p.dwZBitMask == 0xFFFFFF) return F_Z24;
		return F_Z32;
	}
	if (!(p.dwFlags & DDPF_RGB))
		return F_NESSUNO;
	DWORD a = (p.dwFlags & DDPF_ALPHAPIXELS) ? p.dwRGBAlphaBitMask : 0;
	if (p.dwRGBBitCount == 32 && p.dwRBitMask == 0xFF0000)
		return a == 0xFF000000 ? F_A8R8G8B8 : F_X8R8G8B8;
	if (p.dwRGBBitCount == 16) {
		if (p.dwRBitMask == 0xF800) return F_R5G6B5;
		if (p.dwRBitMask == 0x7C00) return a == 0x8000 ? F_A1R5G5B5 : F_X1R5G5B5;
		if (p.dwRBitMask == 0x0F00 && a == 0xF000) return F_A4R4G4B4;
	}
	return F_NESSUNO;
}

void pixel_format(Formato f, DDPIXELFORMAT& p)
{
	memset(&p, 0, sizeof(p));
	p.dwSize = sizeof(p);
	auto rgb = [&](DWORD bit, DWORD r, DWORD gg, DWORD b, DWORD a) {
		p.dwFlags = DDPF_RGB | (a ? DDPF_ALPHAPIXELS : 0);
		p.dwRGBBitCount = bit;
		p.dwRBitMask = r;
		p.dwGBitMask = gg;
		p.dwBBitMask = b;
		p.dwRGBAlphaBitMask = a;
	};
	auto zeta = [&](DWORD bit, DWORD maschera) {
		p.dwFlags = DDPF_ZBUFFER;
		p.dwZBufferBitDepth = bit;
		p.dwZBitMask = maschera;
	};
	switch (f) {
	case F_X8R8G8B8: rgb(32, 0xFF0000, 0xFF00, 0xFF, 0); break;
	case F_A8R8G8B8: rgb(32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000); break;
	case F_R5G6B5: rgb(16, 0xF800, 0x07E0, 0x001F, 0); break;
	case F_X1R5G5B5: rgb(16, 0x7C00, 0x03E0, 0x001F, 0); break;
	case F_A1R5G5B5: rgb(16, 0x7C00, 0x03E0, 0x001F, 0x8000); break;
	case F_A4R4G4B4: rgb(16, 0x0F00, 0x00F0, 0x000F, 0xF000); break;
	case F_Z16: zeta(16, 0xFFFF); break;
	case F_Z24: zeta(24, 0xFFFFFF); break;
	case F_Z32: zeta(32, 0xFFFFFFFF); break;
	default: break;
	}
}

// --- GPU ---------------------------------------------------------------------------------------------------------------

bool gpu_avvia()
{
	static bool provato = false, riuscito = false;
	if (provato)
		return riuscito;
	provato = true;
	InitializeCriticalSection(&g.cs);
	HMODULE m = LoadLibraryA("d3d11.dll");
	auto crea = m ? reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(GetProcAddress(m, "D3D11CreateDevice")) : nullptr;
	if (crea == nullptr) {
		pnt_log("motore: d3d11.dll non trovata, resta DirectDraw");
		return false;
	}
	D3D_FEATURE_LEVEL livelli[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
		D3D_FEATURE_LEVEL_10_0 };
	D3D_FEATURE_LEVEL livello = D3D_FEATURE_LEVEL_10_0;
	HRESULT hr = crea(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, livelli, 4,
		D3D11_SDK_VERSION, &g.dev, &livello, &g.ctx);
	if (hr == E_INVALIDARG) // Windows 7 senza aggiornamenti non conosce l'11.1
		hr = crea(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, livelli + 1, 3,
			D3D11_SDK_VERSION, &g.dev, &livello, &g.ctx);
	if (FAILED(hr)) {
		pnt_log("motore: Direct3D 11 non parte (0x%08lX), resta DirectDraw", hr);
		return false;
	}
	g.ctx->QueryInterface(__uuidof(ID3D11DeviceContext1), reinterpret_cast<void**>(&g.ctx1));
	// Coda dei fotogrammi: resta quella di Windows (3). Con SetMaximumFrameLatency(1) il processore aspettava
	// la scheda video a ogni fotogramma: a pay_dun00 da 165 FPS a 90-135 instabili (prova di Simone del
	// 13/12/2026). Il ritardo del mouse lo toglie gia' il cursore nativo (cursore.cpp), mosso da Windows.
	IDXGIDevice1* dxgi = nullptr;
	HRESULT latenza = g.dev->QueryInterface(__uuidof(IDXGIDevice1), reinterpret_cast<void**>(&dxgi));
	if (FAILED(latenza)) {
		pnt_log("motore: IDXGIDevice1 non disponibile (0x%08lX)", latenza);
	} else {
		UINT fotogrammi = 0;
		if (SUCCEEDED(dxgi->GetMaximumFrameLatency(&fotogrammi)))
			pnt_log("motore: maximum frame latency = %u", fotogrammi);
	}
	// IDXGIDevice1 espone gia' GetAdapter. Chiedi la versione base solo se manca quella nuova.
	IDXGIDevice* xd = dxgi;
	if (!xd)
		g.dev->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&xd));
	IDXGIAdapter* ad = nullptr;
	DXGI_ADAPTER_DESC ades = {};
	if (xd && SUCCEEDED(xd->GetAdapter(&ad)))
		ad->GetDesc(&ades);
	if (ad) ad->Release();
	if (xd) xd->Release();
	char nome[128] = {};
	WideCharToMultiByte(CP_ACP, 0, ades.Description, -1, nome, sizeof(nome), nullptr, nullptr);
	pnt_log("motore: Direct3D 11 acceso su \"%s\" (livello %X, ClearView %s)", nome, static_cast<unsigned>(livello),
		g.ctx1 ? "si'" : "no");
	if (!risorse_avvia())
		return false;
	prepara_tabelle();
	riuscito = true;
	return true;
}

namespace {

bool crea_swap(HWND w, UINT larghezza, UINT altezza)
{
	if (g.swap != nullptr && g.finestra == w) {
		if (g.sw == larghezza && g.sh == altezza)
			return true;
		HRESULT hr = g.swap->ResizeBuffers(0, larghezza, altezza, DXGI_FORMAT_UNKNOWN, 0);
		if (SUCCEEDED(hr)) {
			g.sw = larghezza;
			g.sh = altezza;
			pnt_log("motore: presentazione ridimensionata a %ux%u", larghezza, altezza);
			return true;
		}
		pnt_log("motore: ResizeBuffers non riuscito (0x%08lX), rifaccio la catena", hr);
	}
	if (g.swap != nullptr) {
		g.swap->Release();
		g.swap = nullptr;
	}
	IDXGIDevice* xd = nullptr;
	IDXGIAdapter* ad = nullptr;
	IDXGIFactory* f = nullptr;
	if (FAILED(g.dev->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&xd))) ||
		FAILED(xd->GetAdapter(&ad)) || FAILED(ad->GetParent(__uuidof(IDXGIFactory), reinterpret_cast<void**>(&f)))) {
		if (ad) ad->Release();
		if (xd) xd->Release();
		log_una_volta("dxgi", "DXGI non trovato: niente presentazione");
		return false;
	}
	DXGI_SWAP_CHAIN_DESC d = {};
	d.BufferDesc.Width = larghezza;
	d.BufferDesc.Height = altezza;
	d.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	d.SampleDesc.Count = 1;
	d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	d.BufferCount = 2;
	d.OutputWindow = w;
	d.Windowed = TRUE;
	d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; // Windows 10 e dopo
	HRESULT hr = f->CreateSwapChain(g.dev, &d, &g.swap);
	const char* modo = "flip";
	if (FAILED(hr)) {
		d.BufferCount = 1;
		d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
		hr = f->CreateSwapChain(g.dev, &d, &g.swap);
		modo = "classica";
	}
	if (SUCCEEDED(hr))
		f->MakeWindowAssociation(w, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
	f->Release();
	ad->Release();
	xd->Release();
	if (FAILED(hr)) {
		log_una_volta("swap", "catena di presentazione non creata (0x%08lX)", hr);
		return false;
	}
	g.finestra = w;
	g.sw = larghezza;
	g.sh = altezza;
	pnt_log("motore: presentazione %s %ux%u creata", modo, larghezza, altezza);
	return true;
}

} // namespace

void presenta_su(Superficie* src, HWND w)
{
	BloccoGpu b;
	misura_punto(0);
	if (src == nullptr || !src->usa_gpu() || src->tex == nullptr || w == nullptr)
		return;
	if (!crea_swap(w, src->larghezza, src->altezza))
		return;
	ID3D11Texture2D* retro = nullptr;
	if (SUCCEEDED(g.swap->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&retro)))) {
		if (!luci_passata(src, retro)) // luci delle mappe (fase 1): disegna src illuminato in retro
			g.ctx->CopyResource(retro, src->tex);
		strato_componi(retro, src->larghezza, src->altezza); // scritta e finestre nostre (motore_strato.cpp)
		retro->Release();
	}
	misura_presenta();
	HRESULT hr = g.swap->Present(g.vsync ? 1 : 0, 0);
	misura_punto(1);
	if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
		// scheda video persa (driver riavviato, scheda tolta): il gioco non mostrerebbe piu' niente
		pnt_log("motore: scheda video persa (0x%08lX, motivo 0x%08lX): chiudo il gioco", hr, g.dev->GetDeviceRemovedReason());
		MessageBoxA(w, "The graphics card stopped responding (driver reset).\nThe game will close: please start it again.\n\n"
			"If it happens often, choose Settings > Graphics > Graphics engine > Classic.", "Project NT", MB_OK | MB_ICONWARNING);
		ExitProcess(0);
	}
	if (FAILED(hr))
		log_una_volta("present", "Present non riuscito (0x%08lX)", hr);
	else
		motore_d3d11_fotogramma();
}

// --- Clipper -----------------------------------------------------------------------------------------------------------

HRESULT Clipper::QueryInterface(REFIID, LPVOID* out)
{
	if (out) *out = nullptr;
	return E_NOINTERFACE;
}
ULONG Clipper::AddRef() { return InterlockedIncrement(&rif); }
ULONG Clipper::Release()
{
	ULONG n = InterlockedDecrement(&rif);
	if (n == 0)
		delete this;
	return n;
}
HRESULT Clipper::GetClipList(LPRECT, LPRGNDATA r, LPDWORD n)
{
	if (n == nullptr)
		return DDERR_INVALIDPARAMS;
	DWORD serve = sizeof(RGNDATAHEADER) + sizeof(RECT);
	if (r == nullptr) {
		*n = serve;
		return DD_OK;
	}
	if (*n < serve)
		return DDERR_REGIONTOOSMALL;
	RECT c = {};
	if (finestra) {
		GetClientRect(finestra, &c);
		MapWindowPoints(finestra, nullptr, reinterpret_cast<POINT*>(&c), 2);
	}
	r->rdh.dwSize = sizeof(RGNDATAHEADER);
	r->rdh.iType = RDH_RECTANGLES;
	r->rdh.nCount = 1;
	r->rdh.nRgnSize = sizeof(RECT);
	r->rdh.rcBound = c;
	memcpy(r->Buffer, &c, sizeof(RECT));
	*n = serve;
	return DD_OK;
}
HRESULT Clipper::GetHWnd(HWND* w)
{
	if (w) *w = finestra;
	return DD_OK;
}
HRESULT Clipper::Initialize(LPDIRECTDRAW, DWORD) { return DDERR_ALREADYINITIALIZED; }
HRESULT Clipper::IsClipListChanged(BOOL* b)
{
	if (b) *b = FALSE;
	return DD_OK;
}
HRESULT Clipper::SetClipList(LPRGNDATA, DWORD) { NON_FATTO("Clipper::SetClipList", DDERR_UNSUPPORTED); }
HRESULT Clipper::SetHWnd(DWORD, HWND w)
{
	finestra = w;
	return DD_OK;
}

// --- Superficie ----------------------------------------------------------------------------------------------------

// Conti per il log della memoria (14/12/2026: con centinaia di mostri e Meteor Storm il motore New arrivava a 4 GB e il
// client si chiudeva per memoria finita, il Classic restava sotto 1,6 GB): superfici vive e create, byte in memoria,
// texture e copie di lettura della GPU.
namespace {
volatile LONG g_sup_vive = 0, g_sup_create = 0, g_sup_tex = 0, g_sup_lettura = 0;
volatile LONG64 g_sup_byte = 0, g_sup_byte_tex = 0, g_sup_byte_lettura = 0;
}

void motore_memoria_nel_log_dentro()
{
	static LONG create_prima = 0;
	LONG create = g_sup_create;
	pnt_log("memoria del motore: %ld superfici vive (%ld create dalla riga prima), %lld MB in memoria, %ld texture "
		"(%lld MB), %ld copie di lettura (%lld MB)", g_sup_vive, create - create_prima,
		g_sup_byte >> 20, g_sup_tex, g_sup_byte_tex >> 20, g_sup_lettura, g_sup_byte_lettura >> 20);
	create_prima = create;
}

Superficie::Superficie(Genere genere_, Formato formato_, DWORD larghezza_, DWORD altezza_, DWORD caps_, DWORD caps2_)
	: genere(genere_), formato(formato_), larghezza(larghezza_), altezza(altezza_), caps(caps_), caps2(caps2_)
{
	bpp = byte_per_pixel(formato);
	passo = ((static_cast<LONG>(larghezza) * bpp) + 3) & ~3;
	memoria_vera = genere == G_TEXTURE || genere == G_SISTEMA;
	InitializeCriticalSection(&cs);
	InterlockedIncrement(&g_sup_vive);
	InterlockedIncrement(&g_sup_create);
}

Superficie::~Superficie()
{
	InterlockedDecrement(&g_sup_vive);
	if (pixel) InterlockedAdd64(&g_sup_byte, -static_cast<LONG64>(passo) * altezza);
	if (tex) {
		InterlockedDecrement(&g_sup_tex);
		InterlockedAdd64(&g_sup_byte_tex, -static_cast<LONG64>(larghezza) * altezza * 4);
	}
	if (lettura) {
		InterlockedDecrement(&g_sup_lettura);
		InterlockedAdd64(&g_sup_byte_lettura, -static_cast<LONG64>(larghezza) * altezza * 4);
	}
	if (srv) srv->Release();
	if (rtv) rtv->Release();
	if (dsv) dsv->Release();
	if (tex) tex->Release();
	if (lettura) lettura->Release();
	if (z) z->Release();
	if (retro) retro->Release();
	if (clipper) clipper->Release();
	if (dc) {
		SelectObject(dc, dc_prima);
		DeleteDC(dc);
	}
	if (dib) DeleteObject(dib);
	DeleteCriticalSection(&cs);
}

// Memoria delle superfici (14/12/2026): prima ogni superficie a 32 bit aveva una DIB di Windows. Con centinaia di
// mostri le texture sono migliaia e il processo arrivava al limite di 10.000 oggetti GDI: il gioco si chiudeva e la
// finestra d'errore di Gravity usciva senza testo. Ora la memoria e' un vettore; la DIB nasce solo con GetDC
// (assicura_dib), cioe' solo per le superfici su cui il client disegna con GDI.
bool Superficie::assicura_memoria()
{
	if (pixel != nullptr)
		return true;
	if (genere == G_PRIMARIA || e_z(formato) || larghezza == 0 || altezza == 0)
		return false;
	pixel_vettore.assign(static_cast<size_t>(passo) * altezza, 0);
	pixel = pixel_vettore.data();
	InterlockedAdd64(&g_sup_byte, static_cast<LONG64>(passo) * altezza);
	return true;
}

// DIB per GetDC: i pixel passano dal vettore alla DIB (stesso passo: larghezza * 4)
bool Superficie::assicura_dib()
{
	if (dib != nullptr)
		return true;
	if (bpp != 4 || !assicura_memoria())
		return false;
	BITMAPINFO bi = {};
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = static_cast<LONG>(larghezza);
	bi.bmiHeader.biHeight = -static_cast<LONG>(altezza); // dall'alto in basso, come DirectDraw
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	void* bit = nullptr;
	HBITMAP nuova = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bit, nullptr, 0);
	if (nuova == nullptr)
		return false;
	const LONG p = static_cast<LONG>(larghezza) * 4;
	for (DWORD y = 0; y < altezza; ++y)
		memcpy(static_cast<uint8_t*>(bit) + static_cast<size_t>(y) * p, pixel + static_cast<size_t>(y) * passo,
			static_cast<size_t>(p));
	dib = nuova;
	pixel = static_cast<uint8_t*>(bit);
	passo = p;
	std::vector<uint8_t>().swap(pixel_vettore);
	return true;
}

void Superficie::segna_sporco(const RECT& r)
{
	if (!ha_sporco) {
		sporco = r;
		ha_sporco = true;
	} else {
		sporco.left = (std::min)(sporco.left, r.left);
		sporco.top = (std::min)(sporco.top, r.top);
		sporco.right = (std::max)(sporco.right, r.right);
		sporco.bottom = (std::max)(sporco.bottom, r.bottom);
	}
}

bool Superficie::usa_gpu()
{
	if (genere == G_PRIMARIA)
		return false;
	if (tex == nullptr) {
		if (larghezza == 0 || altezza == 0)
			return false;
		D3D11_TEXTURE2D_DESC d = {};
		d.Width = larghezza;
		d.Height = altezza;
		d.MipLevels = 1;
		d.ArraySize = 1;
		d.SampleDesc.Count = 1;
		d.Usage = D3D11_USAGE_DEFAULT;
		if (e_z(formato)) {
			d.Format = formato == F_Z16 ? DXGI_FORMAT_D16_UNORM : DXGI_FORMAT_D24_UNORM_S8_UINT;
			d.BindFlags = D3D11_BIND_DEPTH_STENCIL;
		} else {
			d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
			d.BindFlags = D3D11_BIND_SHADER_RESOURCE | (genere == G_BERSAGLIO ? D3D11_BIND_RENDER_TARGET : 0);
		}
		HRESULT hr = g.dev->CreateTexture2D(&d, nullptr, &tex);
		if (FAILED(hr)) {
			log_una_volta("tex", "texture %lux%lu non creata (0x%08lX)", larghezza, altezza, hr);
			tex = nullptr;
			return false;
		}
		InterlockedIncrement(&g_sup_tex);
		InterlockedAdd64(&g_sup_byte_tex, static_cast<LONG64>(larghezza) * altezza * 4);
		if (e_z(formato)) {
			g.dev->CreateDepthStencilView(tex, nullptr, &dsv);
			g.ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
		} else {
			g.dev->CreateShaderResourceView(tex, nullptr, &srv);
			if (genere == G_BERSAGLIO) {
				g.dev->CreateRenderTargetView(tex, nullptr, &rtv);
				float nero[4] = { 0, 0, 0, formato == F_X8R8G8B8 ? 1.0f : 0.0f };
				g.ctx->ClearRenderTargetView(rtv, nero);
			}
			if (pixel != nullptr)
				segna_sporco(tutta()); // memoria gia' scritta prima che la GPU la conoscesse
		}
	}
	if (ha_sporco && pixel != nullptr) {
		EnterCriticalSection(&cs);
		RECT r = sporco;
		ha_sporco = false;
		r.left = (std::max)(r.left, 0L);
		r.top = (std::max)(r.top, 0L);
		r.right = (std::min)(r.right, static_cast<LONG>(larghezza));
		r.bottom = (std::min)(r.bottom, static_cast<LONG>(altezza));
		if (r.right > r.left && r.bottom > r.top) {
			luci_prima_2d(this, r); // interfaccia: il mondo e' finito, prima le luci
			D3D11_BOX box = { static_cast<UINT>(r.left), static_cast<UINT>(r.top), 0, static_cast<UINT>(r.right),
				static_cast<UINT>(r.bottom), 1 };
			if (formato == F_A8R8G8B8) {
				g.ctx->UpdateSubresource(tex, 0, &box, pixel + r.top * passo + r.left * 4, passo, 0);
			} else {
				static std::vector<uint32_t> tmp; // solo con BloccoGpu
				int w = r.right - r.left, h = r.bottom - r.top;
				tmp.resize(static_cast<size_t>(w) * h);
				for (int y = 0; y < h; ++y) {
					const uint8_t* riga = pixel + (r.top + y) * passo + r.left * bpp;
					uint32_t* dst = tmp.data() + static_cast<size_t>(y) * w;
					if (bpp == 4) {
						const uint32_t* s = reinterpret_cast<const uint32_t*>(riga);
						for (int x = 0; x < w; ++x)
							dst[x] = s[x] | 0xFF000000u; // X8R8G8B8: l'alfa vale sempre 1
					} else {
						const uint16_t* s = reinterpret_cast<const uint16_t*>(riga);
						const uint32_t* t = g_tab16[indice16(formato)];
						for (int x = 0; x < w; ++x)
							dst[x] = t[s[x]];
					}
				}
				g.ctx->UpdateSubresource(tex, 0, &box, tmp.data(), w * 4, 0);
			}
			luci_segna_2d(this, r, 1); // memoria
		}
		LeaveCriticalSection(&cs);
	}
	return true;
}

void Superficie::leggi_gpu()
{
	gpu_nuova = false;
	if (tex == nullptr || e_z(formato) || !assicura_memoria())
		return;
	usa_gpu(); // prima le parti sporche, se ce ne sono
	if (lettura == nullptr) {
		D3D11_TEXTURE2D_DESC d;
		tex->GetDesc(&d);
		d.Usage = D3D11_USAGE_STAGING;
		d.BindFlags = 0;
		d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (FAILED(g.dev->CreateTexture2D(&d, nullptr, &lettura))) {
			log_una_volta("staging", "copia per rileggere la GPU non creata");
			return;
		}
		InterlockedIncrement(&g_sup_lettura);
		InterlockedAdd64(&g_sup_byte_lettura, static_cast<LONG64>(larghezza) * altezza * 4);
	}
	g.ctx->CopyResource(lettura, tex);
	D3D11_MAPPED_SUBRESOURCE m;
	if (FAILED(g.ctx->Map(lettura, 0, D3D11_MAP_READ, 0, &m)))
		return;
	EnterCriticalSection(&cs);
	for (DWORD y = 0; y < altezza; ++y) {
		const uint32_t* s = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(m.pData) + y * m.RowPitch);
		uint8_t* riga = pixel + y * passo;
		if (bpp == 4) {
			memcpy(riga, s, larghezza * 4);
		} else {
			uint16_t* d16 = reinterpret_cast<uint16_t*>(riga);
			for (DWORD x = 0; x < larghezza; ++x)
				d16[x] = static_cast<uint16_t>(da_bgra(formato, s[x]));
		}
	}
	LeaveCriticalSection(&cs);
	g.ctx->Unmap(lettura, 0);
}

void Superficie::descrivi(DDSURFACEDESC2& d)
{
	DWORD dimensione = d.dwSize;
	DDSURFACEDESC2 x = {};
	x.dwSize = sizeof(x);
	x.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT | DDSD_PITCH;
	x.dwWidth = larghezza;
	x.dwHeight = altezza;
	x.lPitch = genere == G_PRIMARIA ? static_cast<LONG>(larghezza) * 4 : passo;
	x.ddsCaps.dwCaps = caps;
	x.ddsCaps.dwCaps2 = caps2;
	pixel_format(formato, x.ddpfPixelFormat);
	if (ha_ck) {
		x.dwFlags |= DDSD_CKSRCBLT;
		x.ddckCKSrcBlt = ck;
	}
	if (dimensione < sizeof(DWORD) || dimensione > sizeof(x))
		dimensione = sizeof(x);
	memcpy(&d, &x, dimensione);
	d.dwSize = dimensione;
}

HRESULT Superficie::QueryInterface(REFIID i, LPVOID* out)
{
	if (out == nullptr)
		return E_POINTER;
	if (i == IID_SUP7 || i == IID_UNK) {
		AddRef();
		*out = static_cast<IDirectDrawSurface7*>(this);
		return S_OK;
	}
	*out = nullptr;
	log_una_volta(("supqi" + guid_testo(i)).c_str(), "superficie: QueryInterface %s non fatto", guid_testo(i).c_str());
	return E_NOINTERFACE;
}
ULONG Superficie::AddRef() { return InterlockedIncrement(&rif); }
ULONG Superficie::Release()
{
	ULONG n = InterlockedDecrement(&rif);
	if (n == 0)
		delete this;
	return n;
}

HRESULT Superficie::AddAttachedSurface(LPDIRECTDRAWSURFACE7 a)
{
	auto s = static_cast<Superficie*>(a);
	if (s == nullptr || !e_z(s->formato))
		NON_FATTO("AddAttachedSurface (non z-buffer)", DDERR_CANNOTATTACHSURFACE);
	s->AddRef();
	if (z) z->Release();
	z = s;
	return DD_OK;
}
HRESULT Superficie::AddOverlayDirtyRect(LPRECT) { NON_FATTO("AddOverlayDirtyRect", DDERR_UNSUPPORTED); }

HRESULT Superficie::riempi(const RECT& r0, DWORD colore)
{
	RECT r;
	RECT t = tutta();
	if (!IntersectRect(&r, &r0, &t))
		return DD_OK;
	bool tutta_quanta = EqualRect(&r, &t) != 0;
	if (e_z(formato)) {
		BloccoGpu b;
		if (usa_gpu() && dsv) {
			float massimo = formato == F_Z16 ? 65535.0f : formato == F_Z24 ? 16777215.0f : 4294967295.0f;
			g.ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, static_cast<float>(colore) / massimo, 0);
		}
		return DD_OK;
	}
	if (genere == G_PRIMARIA)
		return DD_OK;
	if (genere == G_BERSAGLIO && (tutta_quanta || g.ctx1 != nullptr)) {
		BloccoGpu b;
		if (usa_gpu() && rtv) {
			uint32_t c = in_bgra(formato, colore);
			float f[4] = { ((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f, (c >> 24) / 255.0f };
			if (tutta_quanta) {
				g.ctx->ClearRenderTargetView(rtv, f);
			} else {
				D3D11_RECT dr = r;
				g.ctx1->ClearView(rtv, f, &dr, 1);
			}
			gpu_nuova = true;
		}
		return DD_OK;
	}
	if (gpu_nuova) {
		BloccoGpu b;
		leggi_gpu();
	}
	if (!assicura_memoria())
		return DDERR_OUTOFMEMORY;
	EnterCriticalSection(&cs);
	for (LONG y = r.top; y < r.bottom; ++y) {
		uint8_t* riga = pixel + y * passo + r.left * bpp;
		if (bpp == 4) {
			uint32_t* p = reinterpret_cast<uint32_t*>(riga);
			for (LONG x = r.left; x < r.right; ++x) *p++ = colore;
		} else {
			uint16_t* p = reinterpret_cast<uint16_t*>(riga);
			for (LONG x = r.left; x < r.right; ++x) *p++ = static_cast<uint16_t>(colore);
		}
	}
	segna_sporco(r);
	++unicita;
	LeaveCriticalSection(&cs);
	if (!memoria_vera) {
		BloccoGpu b;
		usa_gpu();
	}
	return DD_OK;
}

HRESULT Superficie::copia_da(Superficie* src, RECT rs, RECT rd, const DDCOLORKEY* chiave)
{
	RECT ts = src->tutta(), td = tutta();
	if (rs.left < 0 || rs.top < 0 || rs.right > ts.right || rs.bottom > ts.bottom || rs.right <= rs.left ||
		rs.bottom <= rs.top)
		IntersectRect(&rs, &rs, &ts);
	if (rd.right <= rd.left || rd.bottom <= rd.top || rs.right <= rs.left || rs.bottom <= rs.top)
		return DD_OK;
	int sw = rs.right - rs.left, sh = rs.bottom - rs.top;
	int dw = rd.right - rd.left, dh = rd.bottom - rd.top;
	// la destinazione fuori dalla superficie si taglia (senza ingrandimento basta spostare anche la sorgente)
	if (rd.left < 0 || rd.top < 0 || rd.right > td.right || rd.bottom > td.bottom) {
		if (sw != dw || sh != dh)
			NON_FATTO("Blt ingrandita fuori dalla superficie", DD_OK);
		RECT nd;
		if (!IntersectRect(&nd, &rd, &td))
			return DD_OK;
		rs.left += nd.left - rd.left;
		rs.top += nd.top - rd.top;
		rs.right -= rd.right - nd.right;
		rs.bottom -= rd.bottom - nd.bottom;
		rd = nd;
		sw = dw = rd.right - rd.left;
		sh = dh = rd.bottom - rd.top;
	}
	if (e_z(src->formato) || e_z(formato) || src->genere == G_PRIMARIA)
		NON_FATTO("Blt da/verso z-buffer o dalla primaria", DD_OK);

	// veloce: tutto sulla GPU
	if (chiave == nullptr && sw == dw && sh == dh && (src->genere == G_BERSAGLIO || src->gpu_nuova) && src->tex) {
		BloccoGpu b;
		src->usa_gpu();
		if (usa_gpu() && tex) {
			luci_prima_2d(this, rd);
			D3D11_BOX box = { static_cast<UINT>(rs.left), static_cast<UINT>(rs.top), 0, static_cast<UINT>(rs.right),
				static_cast<UINT>(rs.bottom), 1 };
			g.ctx->CopySubresourceRegion(tex, 0, rd.left, rd.top, 0, src->tex, 0, &box);
			luci_segna_2d(this, rd, 2); // copia
			gpu_nuova = true; // la memoria (se c'e') si rilegge al prossimo Lock
			return DD_OK;
		}
	}

	// lenta: pixel per pixel nella memoria (rara: copie dello schermo, colore trasparente, ingrandimenti)
	if (src->gpu_nuova || (src->genere == G_BERSAGLIO && src->pixel == nullptr)) {
		BloccoGpu b;
		src->leggi_gpu();
	}
	if (gpu_nuova) {
		BloccoGpu b;
		leggi_gpu();
	}
	if (!src->assicura_memoria() || !assicura_memoria())
		return DDERR_OUTOFMEMORY;
	if (src != this)
		EnterCriticalSection(&src->cs);
	EnterCriticalSection(&cs);
	for (int y = 0; y < dh; ++y) {
		int sy = rs.top + y * sh / dh;
		const uint8_t* srow = src->pixel + sy * src->passo;
		uint8_t* drow = pixel + (rd.top + y) * passo;
		for (int x = 0; x < dw; ++x) {
			int sx = rs.left + x * sw / dw;
			uint32_t v = src->bpp == 4 ? reinterpret_cast<const uint32_t*>(srow)[sx]
			                           : reinterpret_cast<const uint16_t*>(srow)[sx];
			if (chiave && v >= chiave->dwColorSpaceLowValue && v <= chiave->dwColorSpaceHighValue)
				continue;
			uint32_t o = src->formato == formato ? v : da_bgra(formato, in_bgra(src->formato, v));
			if (bpp == 4)
				reinterpret_cast<uint32_t*>(drow)[rd.left + x] = o;
			else
				reinterpret_cast<uint16_t*>(drow)[rd.left + x] = static_cast<uint16_t>(o);
		}
	}
	segna_sporco(rd);
	++unicita;
	LeaveCriticalSection(&cs);
	if (src != this)
		LeaveCriticalSection(&src->cs);
	if (!memoria_vera) {
		BloccoGpu b;
		usa_gpu();
	}
	return DD_OK;
}

HRESULT Superficie::Blt(LPRECT rd, LPDIRECTDRAWSURFACE7 s, LPRECT rs, DWORD f, LPDDBLTFX fx)
{
	RECT d = rd ? *rd : tutta();
	if (f & DDBLT_COLORFILL)
		return riempi(d, fx ? fx->dwFillColor : 0);
	if (f & DDBLT_DEPTHFILL)
		return riempi(d, fx ? fx->dwFillDepth : 0);
	auto src = static_cast<Superficie*>(s);
	if (src == nullptr)
		NON_FATTO("Blt senza sorgente", DDERR_INVALIDPARAMS);
	if (genere == G_PRIMARIA) {
		presenta_su(src, clipper && clipper->finestra ? clipper->finestra : g.finestra);
		return DD_OK;
	}
	if (f & (DDBLT_ROP | DDBLT_DDFX | DDBLT_ALPHADEST | DDBLT_ALPHASRC | DDBLT_KEYDEST | DDBLT_KEYDESTOVERRIDE))
		log_una_volta("bltflag", "Blt con flag non gestiti %lX", f);
	const DDCOLORKEY* chiave = nullptr;
	if ((f & DDBLT_KEYSRCOVERRIDE) && fx)
		chiave = &fx->ddckSrcColorkey;
	else if ((f & DDBLT_KEYSRC) && src->ha_ck)
		chiave = &src->ck;
	return copia_da(src, rs ? *rs : src->tutta(), d, chiave);
}

HRESULT Superficie::BltBatch(LPDDBLTBATCH, DWORD, DWORD) { NON_FATTO("BltBatch", DDERR_UNSUPPORTED); }

HRESULT Superficie::BltFast(DWORD x, DWORD y, LPDIRECTDRAWSURFACE7 s, LPRECT rs, DWORD f)
{
	auto src = static_cast<Superficie*>(s);
	if (src == nullptr)
		return DDERR_INVALIDPARAMS;
	RECT r = rs ? *rs : src->tutta();
	RECT d = { static_cast<LONG>(x), static_cast<LONG>(y), static_cast<LONG>(x) + r.right - r.left,
		static_cast<LONG>(y) + r.bottom - r.top };
	const DDCOLORKEY* chiave = ((f & DDBLTFAST_SRCCOLORKEY) && src->ha_ck) ? &src->ck : nullptr;
	return copia_da(src, r, d, chiave);
}

HRESULT Superficie::DeleteAttachedSurface(DWORD, LPDIRECTDRAWSURFACE7 a)
{
	if (a == nullptr || a == z) {
		if (z) z->Release();
		z = nullptr;
		return DD_OK;
	}
	return DDERR_SURFACENOTATTACHED;
}
HRESULT Superficie::EnumAttachedSurfaces(LPVOID ctx, LPDDENUMSURFACESCALLBACK7 cb)
{
	if (z && cb) {
		DDSURFACEDESC2 d = {};
		d.dwSize = sizeof(d);
		z->descrivi(d);
		z->AddRef();
		cb(z, &d, ctx);
	}
	return DD_OK;
}
HRESULT Superficie::EnumOverlayZOrders(DWORD, LPVOID, LPDDENUMSURFACESCALLBACK7) { NON_FATTO("EnumOverlayZOrders", DDERR_UNSUPPORTED); }
// Schermo intero: il client disegna sul back buffer e chiama Flip sulla primaria = presentarlo
HRESULT Superficie::Flip(LPDIRECTDRAWSURFACE7, DWORD)
{
	if (genere != G_PRIMARIA || retro == nullptr)
		NON_FATTO("Flip", DDERR_UNSUPPORTED);
	presenta_su(retro, clipper && clipper->finestra ? clipper->finestra : g.finestra);
	return DD_OK;
}
HRESULT Superficie::GetAttachedSurface(LPDDSCAPS2 c, LPDIRECTDRAWSURFACE7* out)
{
	if (out == nullptr)
		return DDERR_INVALIDPARAMS;
	*out = nullptr;
	if (c && (c->dwCaps & DDSCAPS_ZBUFFER) && z) {
		z->AddRef();
		*out = z;
		return DD_OK;
	}
	if (c && (c->dwCaps & (DDSCAPS_BACKBUFFER | DDSCAPS_3DDEVICE | DDSCAPS_FLIP)) && retro) {
		retro->AddRef();
		*out = retro;
		return DD_OK;
	}
	return DDERR_NOTFOUND;
}
HRESULT Superficie::GetBltStatus(DWORD) { return DD_OK; }
HRESULT Superficie::GetCaps(LPDDSCAPS2 c)
{
	if (c == nullptr)
		return DDERR_INVALIDPARAMS;
	memset(c, 0, sizeof(*c));
	c->dwCaps = caps;
	c->dwCaps2 = caps2;
	return DD_OK;
}
HRESULT Superficie::GetClipper(LPDIRECTDRAWCLIPPER* out)
{
	if (out == nullptr)
		return DDERR_INVALIDPARAMS;
	*out = clipper;
	if (clipper == nullptr)
		return DDERR_NOCLIPPERATTACHED;
	clipper->AddRef();
	return DD_OK;
}
HRESULT Superficie::GetColorKey(DWORD, LPDDCOLORKEY k)
{
	if (!ha_ck)
		return DDERR_NOCOLORKEY;
	if (k) *k = ck;
	return DD_OK;
}

HRESULT Superficie::GetDC(HDC* out)
{
	if (out == nullptr)
		return DDERR_INVALIDPARAMS;
	if (bpp != 4 || e_z(formato) || genere == G_PRIMARIA)
		NON_FATTO("GetDC su una superficie non a 32 bit", DDERR_UNSUPPORTED);
	if (gpu_nuova || (genere == G_BERSAGLIO && pixel == nullptr)) {
		BloccoGpu b;
		leggi_gpu();
	}
	EnterCriticalSection(&cs); // fino a ReleaseDC, come Lock
	if (!assicura_dib()) {
		LeaveCriticalSection(&cs);
		return DDERR_OUTOFMEMORY;
	}
	if (dc == nullptr) {
		dc = CreateCompatibleDC(nullptr);
		if (dc == nullptr) {
			LeaveCriticalSection(&cs);
			return DDERR_OUTOFMEMORY;
		}
		dc_prima = SelectObject(dc, dib);
	}
	*out = dc;
	return DD_OK;
}

HRESULT Superficie::GetFlipStatus(DWORD) { return DD_OK; }
HRESULT Superficie::GetOverlayPosition(LPLONG, LPLONG) { NON_FATTO("GetOverlayPosition", DDERR_UNSUPPORTED); }
HRESULT Superficie::GetPalette(LPDIRECTDRAWPALETTE*) { return DDERR_NOPALETTEATTACHED; }
HRESULT Superficie::GetPixelFormat(LPDDPIXELFORMAT p)
{
	if (p == nullptr)
		return DDERR_INVALIDPARAMS;
	pixel_format(formato, *p);
	return DD_OK;
}
HRESULT Superficie::GetSurfaceDesc(LPDDSURFACEDESC2 d)
{
	if (d == nullptr)
		return DDERR_INVALIDPARAMS;
	descrivi(*d);
	return DD_OK;
}
HRESULT Superficie::Initialize(LPDIRECTDRAW, LPDDSURFACEDESC2) { return DDERR_ALREADYINITIALIZED; }
HRESULT Superficie::IsLost() { return DD_OK; }

HRESULT Superficie::Lock(LPRECT r, LPDDSURFACEDESC2 d, DWORD f, HANDLE)
{
	if (d == nullptr)
		return DDERR_INVALIDPARAMS;
	if (genere == G_PRIMARIA || e_z(formato))
		NON_FATTO("Lock sulla primaria o sullo z-buffer", DDERR_UNSUPPORTED);
	// FPS (misura del 09/12/2026, profilo = 2): a ogni fotogramma il client (0x4e8326, prima della presentazione) fa
	// Lock + Unlock del back buffer [0xe8963c] solo per leggere indirizzo, passo e bit per pixel (li copia nel suo oggetto,
	// non tocca i pixel). Rileggere dalla GPU e rimandare tutta l'immagine costava ~6 ms per fotogramma (58% del tempo):
	// per quella chiamata si da' solo la descrizione, senza copie.
	bool solo_descrizione = reinterpret_cast<uintptr_t>(_ReturnAddress()) == 0x4e8329 && pixel != nullptr;
	if (solo_descrizione) {
		EnterCriticalSection(&cs);
		lock_rett = tutta();
		lock_scrittura = false;
		descrivi(*d);
		d->dwFlags |= DDSD_LPSURFACE;
		d->lpSurface = pixel;
		return DD_OK;
	}
	if (gpu_nuova || (genere == G_BERSAGLIO && pixel == nullptr)) {
		BloccoGpu b;
		leggi_gpu();
	}
	if (!assicura_memoria())
		return DDERR_OUTOFMEMORY;
	EnterCriticalSection(&cs); // fino a Unlock: il thread del disegno non manda alla GPU una texture a meta'
	RECT t = tutta();
	RECT rr = t;
	if (r != nullptr)
		IntersectRect(&rr, r, &t);
	lock_rett = rr;
	lock_scrittura = !(f & DDLOCK_READONLY);
	descrivi(*d);
	d->dwFlags |= DDSD_LPSURFACE;
	d->lpSurface = pixel + rr.top * passo + rr.left * bpp;
	return DD_OK;
}

HRESULT Superficie::ReleaseDC(HDC)
{
	GdiFlush();
	// il DC si libera a ogni ReleaseDC: un oggetto GDI in meno per ogni superficie disegnata con GDI
	if (dc != nullptr) {
		SelectObject(dc, dc_prima);
		DeleteDC(dc);
		dc = nullptr;
	}
	segna_sporco(tutta());
	++unicita;
	LeaveCriticalSection(&cs);
	if (!memoria_vera) {
		BloccoGpu b;
		usa_gpu();
	}
	return DD_OK;
}

HRESULT Superficie::Restore() { return DD_OK; }
HRESULT Superficie::SetClipper(LPDIRECTDRAWCLIPPER c)
{
	if (c) c->AddRef();
	if (clipper) clipper->Release();
	clipper = static_cast<Clipper*>(c);
	return DD_OK;
}
HRESULT Superficie::SetColorKey(DWORD f, LPDDCOLORKEY k)
{
	if (!(f & DDCKEY_SRCBLT)) {
		log_una_volta("ck", "SetColorKey con flag %lX non gestito", f);
		return DD_OK;
	}
	ha_ck = k != nullptr;
	if (k) {
		ck = *k;
		if (!(f & DDCKEY_COLORSPACE))
			ck.dwColorSpaceHighValue = ck.dwColorSpaceLowValue;
	}
	return DD_OK;
}
HRESULT Superficie::SetOverlayPosition(LONG, LONG) { NON_FATTO("SetOverlayPosition", DDERR_UNSUPPORTED); }
HRESULT Superficie::SetPalette(LPDIRECTDRAWPALETTE) { NON_FATTO("SetPalette", DDERR_UNSUPPORTED); }

HRESULT Superficie::Unlock(LPRECT)
{
	if (lock_scrittura) {
		segna_sporco(lock_rett);
		++unicita;
	}
	bool manda = lock_scrittura && !memoria_vera;
	LeaveCriticalSection(&cs);
	if (manda) {
		BloccoGpu b;
		usa_gpu();
	}
	return DD_OK;
}

HRESULT Superficie::UpdateOverlay(LPRECT, LPDIRECTDRAWSURFACE7, LPRECT, DWORD, LPDDOVERLAYFX) { NON_FATTO("UpdateOverlay", DDERR_UNSUPPORTED); }
HRESULT Superficie::UpdateOverlayDisplay(DWORD) { NON_FATTO("UpdateOverlayDisplay", DDERR_UNSUPPORTED); }
HRESULT Superficie::UpdateOverlayZOrder(DWORD, LPDIRECTDRAWSURFACE7) { NON_FATTO("UpdateOverlayZOrder", DDERR_UNSUPPORTED); }
HRESULT Superficie::GetDDInterface(LPVOID*) { NON_FATTO("GetDDInterface", DDERR_UNSUPPORTED); }
HRESULT Superficie::PageLock(DWORD) { return DD_OK; }
HRESULT Superficie::PageUnlock(DWORD) { return DD_OK; }
HRESULT Superficie::SetSurfaceDesc(LPDDSURFACEDESC2, DWORD) { NON_FATTO("SetSurfaceDesc", DDERR_UNSUPPORTED); }
HRESULT Superficie::SetPrivateData(REFGUID, LPVOID, DWORD, DWORD) { NON_FATTO("SetPrivateData", DDERR_UNSUPPORTED); }
HRESULT Superficie::GetPrivateData(REFGUID, LPVOID, LPDWORD) { return DDERR_NOTFOUND; }
HRESULT Superficie::FreePrivateData(REFGUID) { return DDERR_NOTFOUND; }
HRESULT Superficie::GetUniquenessValue(LPDWORD v)
{
	if (v) *v = unicita;
	return DD_OK;
}
HRESULT Superficie::ChangeUniquenessValue()
{
	++unicita;
	return DD_OK;
}
HRESULT Superficie::SetPriority(DWORD) { return DD_OK; }
HRESULT Superficie::GetPriority(LPDWORD p)
{
	if (p) *p = 0;
	return DD_OK;
}
HRESULT Superficie::SetLOD(DWORD) { return DD_OK; }
HRESULT Superficie::GetLOD(LPDWORD l)
{
	if (l) *l = 0;
	return DD_OK;
}

// --- DirectDraw ----------------------------------------------------------------------------------------------------

HRESULT DirectDraw::QueryInterface(REFIID i, LPVOID* out)
{
	if (out == nullptr)
		return E_POINTER;
	if (i == IID_DD7 || i == IID_DD1 || i == IID_UNK) {
		AddRef();
		*out = static_cast<IDirectDraw7*>(this);
		return S_OK;
	}
	if (i == IID_D3D7) {
		if (d3d == nullptr)
			d3d = crea_direct3d(this);
		*out = d3d;
		reinterpret_cast<IUnknown*>(d3d)->AddRef();
		return S_OK;
	}
	*out = nullptr;
	log_una_volta(("ddqi" + guid_testo(i)).c_str(), "DirectDraw: QueryInterface %s non fatto", guid_testo(i).c_str());
	return E_NOINTERFACE;
}
ULONG DirectDraw::AddRef() { return InterlockedIncrement(&rif); }
ULONG DirectDraw::Release()
{
	// l'oggetto resta (piccolo): le superfici e Direct3D non tengono il conto dei riferimenti a lui
	LONG n = InterlockedDecrement(&rif);
	return n > 0 ? static_cast<ULONG>(n) : 0;
}
HRESULT DirectDraw::Compact() { return DD_OK; }
HRESULT DirectDraw::CreateClipper(DWORD, LPDIRECTDRAWCLIPPER* out, IUnknown*)
{
	if (out == nullptr)
		return DDERR_INVALIDPARAMS;
	*out = new Clipper();
	return DD_OK;
}
HRESULT DirectDraw::CreatePalette(DWORD, LPPALETTEENTRY, LPDIRECTDRAWPALETTE*, IUnknown*) { NON_FATTO("CreatePalette", DDERR_UNSUPPORTED); }

HRESULT DirectDraw::CreateSurface(LPDDSURFACEDESC2 d, LPDIRECTDRAWSURFACE7* out, IUnknown*)
{
	if (d == nullptr || out == nullptr)
		return DDERR_INVALIDPARAMS;
	*out = nullptr;
	DWORD c = (d->dwFlags & DDSD_CAPS) ? d->ddsCaps.dwCaps : 0;
	DWORD c2 = (d->dwFlags & DDSD_CAPS) ? d->ddsCaps.dwCaps2 : 0;
	DWORD w = (d->dwFlags & DDSD_WIDTH) ? d->dwWidth : 0;
	DWORD h = (d->dwFlags & DDSD_HEIGHT) ? d->dwHeight : 0;
	Formato f = (d->dwFlags & DDSD_PIXELFORMAT) ? formato_da(d->ddpfPixelFormat) : F_X8R8G8B8;
	Genere genere;
	if (c & DDSCAPS_PRIMARYSURFACE) {
		genere = G_PRIMARIA;
		w = GetSystemMetrics(SM_CXSCREEN);
		h = GetSystemMetrics(SM_CYSCREEN);
		f = F_X8R8G8B8;
		c |= DDSCAPS_VIDEOMEMORY | DDSCAPS_LOCALVIDMEM | DDSCAPS_VISIBLE | DDSCAPS_FRONTBUFFER;
	} else if (c & DDSCAPS_ZBUFFER) {
		genere = G_ZBUFFER;
		if (!(d->dwFlags & DDSD_PIXELFORMAT)) {
			DWORD bit = (d->dwFlags & DDSD_ZBUFFERBITDEPTH) ? d->dwMipMapCount /* stesso posto di dwZBufferBitDepth */ : 16;
			f = bit == 16 ? F_Z16 : bit == 24 ? F_Z24 : F_Z32;
		}
		c |= DDSCAPS_VIDEOMEMORY | DDSCAPS_LOCALVIDMEM;
	} else if (c & DDSCAPS_3DDEVICE) {
		genere = G_BERSAGLIO;
		c |= DDSCAPS_VIDEOMEMORY | DDSCAPS_LOCALVIDMEM;
		c &= ~DDSCAPS_SYSTEMMEMORY;
	} else if (c & DDSCAPS_TEXTURE) {
		genere = G_TEXTURE;
		if (!(c & DDSCAPS_VIDEOMEMORY))
			c |= DDSCAPS_SYSTEMMEMORY;
		if ((c & DDSCAPS_MIPMAP) && (d->dwFlags & DDSD_MIPMAPCOUNT) && d->dwMipMapCount > 1)
			log_una_volta("mip", "texture con %lu mipmap: gestito solo il primo livello", d->dwMipMapCount);
	} else {
		genere = G_SISTEMA;
		if (!(c & DDSCAPS_VIDEOMEMORY))
			c |= DDSCAPS_SYSTEMMEMORY;
	}
	if (f == F_NESSUNO) {
		log_una_volta("fmt", "CreateSurface: formato dei pixel non gestito (flag %lX, %lu bit)",
			d->ddpfPixelFormat.dwFlags, d->ddpfPixelFormat.dwRGBBitCount);
		return DDERR_INVALIDPIXELFORMAT;
	}
	if (genere != G_PRIMARIA && (w == 0 || h == 0 || w > 16384 || h > 16384))
		return DDERR_INVALIDPARAMS;
	auto s = new Superficie(genere, f, w, h, c, c2);
	if (genere == G_PRIMARIA && (d->dwFlags & DDSD_BACKBUFFERCOUNT) && d->dwBackBufferCount > 0) {
		// schermo intero (catena di flip): un back buffer solo, bersaglio 3D sulla GPU; Flip lo presenta
		DWORD cr = DDSCAPS_BACKBUFFER | DDSCAPS_3DDEVICE | DDSCAPS_FLIP | DDSCAPS_COMPLEX | DDSCAPS_VIDEOMEMORY |
			DDSCAPS_LOCALVIDMEM;
		s->retro = new Superficie(G_BERSAGLIO, F_X8R8G8B8, w, h, cr, 0);
		s->caps |= DDSCAPS_FLIP | DDSCAPS_COMPLEX;
		pnt_log("motore: schermo intero, primaria con back buffer %lux%lu (chiesti %lu)", w, h, d->dwBackBufferCount);
	}
	if (d->dwFlags & DDSD_CKSRCBLT) {
		s->ha_ck = true;
		s->ck = d->ddckCKSrcBlt;
	}
	if (s->memoria_vera && !s->assicura_memoria()) {
		delete s;
		return DDERR_OUTOFMEMORY;
	}
	*out = s;
	return DD_OK;
}

HRESULT DirectDraw::DuplicateSurface(LPDIRECTDRAWSURFACE7, LPDIRECTDRAWSURFACE7*) { NON_FATTO("DuplicateSurface", DDERR_UNSUPPORTED); }

HRESULT DirectDraw::EnumDisplayModes(DWORD, LPDDSURFACEDESC2, LPVOID ctx, LPDDENUMMODESCALLBACK2 cb)
{
	if (cb == nullptr)
		return DDERR_INVALIDPARAMS;
	std::set<std::pair<DWORD, DWORD>> visti;
	DEVMODEA m = {};
	m.dmSize = sizeof(m);
	for (DWORD i = 0; EnumDisplaySettingsA(nullptr, i, &m); ++i) {
		if (m.dmBitsPerPel != 32 || !visti.insert({ m.dmPelsWidth, m.dmPelsHeight }).second)
			continue;
		for (Formato f : { F_R5G6B5, F_X8R8G8B8 }) {
			DDSURFACEDESC2 d = {};
			d.dwSize = sizeof(d);
			d.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PITCH | DDSD_PIXELFORMAT | DDSD_REFRESHRATE;
			d.dwWidth = m.dmPelsWidth;
			d.dwHeight = m.dmPelsHeight;
			d.lPitch = static_cast<LONG>(m.dmPelsWidth) * byte_per_pixel(f);
			d.dwRefreshRate = 0;
			pixel_format(f, d.ddpfPixelFormat);
			if (cb(&d, ctx) == DDENUMRET_CANCEL)
				return DD_OK;
		}
	}
	return DD_OK;
}

HRESULT DirectDraw::EnumSurfaces(DWORD, LPDDSURFACEDESC2, LPVOID, LPDDENUMSURFACESCALLBACK7) { NON_FATTO("EnumSurfaces", DDERR_UNSUPPORTED); }
HRESULT DirectDraw::FlipToGDISurface() { return DD_OK; }

HRESULT DirectDraw::GetCaps(LPDDCAPS hw, LPDDCAPS hel)
{
	DDCAPS c = {};
	c.dwSize = sizeof(c);
	c.dwCaps = DDCAPS_3D | DDCAPS_BLT | DDCAPS_BLTCOLORFILL | DDCAPS_BLTDEPTHFILL | DDCAPS_BLTSTRETCH |
		DDCAPS_COLORKEY | DDCAPS_CANBLTSYSMEM | DDCAPS_CANCLIP | DDCAPS_CANCLIPSTRETCHED;
	c.dwCaps2 = DDCAPS2_CANRENDERWINDOWED | DDCAPS2_WIDESURFACES | DDCAPS2_NOPAGELOCKREQUIRED | DDCAPS2_PRIMARYGAMMA |
		DDCAPS2_FLIPNOVSYNC;
	c.dwCKeyCaps = DDCKEYCAPS_SRCBLT;
	c.dwFXCaps = DDFXCAPS_BLTSTRETCHX | DDFXCAPS_BLTSTRETCHY | DDFXCAPS_BLTSHRINKX | DDFXCAPS_BLTSHRINKY;
	c.dwZBufferBitDepths = DDBD_16 | DDBD_24 | DDBD_32;
	c.dwVidMemTotal = 0x40000000;
	c.dwVidMemFree = 0x3F000000;
	c.ddsCaps.dwCaps = DDSCAPS_3DDEVICE | DDSCAPS_BACKBUFFER | DDSCAPS_COMPLEX | DDSCAPS_FLIP | DDSCAPS_FRONTBUFFER |
		DDSCAPS_OFFSCREENPLAIN | DDSCAPS_PRIMARYSURFACE | DDSCAPS_SYSTEMMEMORY | DDSCAPS_TEXTURE |
		DDSCAPS_VIDEOMEMORY | DDSCAPS_ZBUFFER | DDSCAPS_LOCALVIDMEM | DDSCAPS_MIPMAP;
	c.ddsOldCaps.dwCaps = c.ddsCaps.dwCaps;
	c.dwSVBCaps = c.dwCaps;
	c.dwSSBCaps = c.dwCaps;
	for (LPDDCAPS p : { hw, hel }) {
		if (p == nullptr)
			continue;
		DWORD n = p->dwSize;
		if (n < sizeof(DWORD) || n > sizeof(c))
			n = sizeof(c);
		memcpy(p, &c, n);
		p->dwSize = n;
	}
	return DD_OK;
}

HRESULT DirectDraw::GetDisplayMode(LPDDSURFACEDESC2 d)
{
	if (d == nullptr)
		return DDERR_INVALIDPARAMS;
	DWORD n = d->dwSize;
	memset(d, 0, n >= sizeof(DWORD) && n <= sizeof(*d) ? n : sizeof(*d));
	d->dwSize = n >= sizeof(DWORD) && n <= sizeof(*d) ? n : sizeof(*d);
	d->dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PITCH | DDSD_PIXELFORMAT | DDSD_REFRESHRATE;
	d->dwWidth = GetSystemMetrics(SM_CXSCREEN);
	d->dwHeight = GetSystemMetrics(SM_CYSCREEN);
	d->lPitch = static_cast<LONG>(d->dwWidth) * 4;
	DEVMODEA m = {};
	m.dmSize = sizeof(m);
	d->dwRefreshRate = EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &m) ? m.dmDisplayFrequency : 60;
	pixel_format(F_X8R8G8B8, d->ddpfPixelFormat);
	return DD_OK;
}

HRESULT DirectDraw::GetFourCCCodes(LPDWORD n, LPDWORD)
{
	if (n) *n = 0;
	return DD_OK;
}
HRESULT DirectDraw::GetGDISurface(LPDIRECTDRAWSURFACE7*) { NON_FATTO("GetGDISurface", DDERR_NOTFOUND); }
HRESULT DirectDraw::GetMonitorFrequency(LPDWORD f)
{
	if (f) *f = 60;
	return DD_OK;
}
HRESULT DirectDraw::GetScanLine(LPDWORD l)
{
	if (l) *l = 0;
	return DD_OK;
}
HRESULT DirectDraw::GetVerticalBlankStatus(LPBOOL b)
{
	if (b) *b = TRUE;
	return DD_OK;
}
HRESULT DirectDraw::Initialize(GUID*) { return DDERR_ALREADYINITIALIZED; }
// --- Schermo intero (08/12/2026) ---------------------------------------------------------------------------------
// Prima a schermo intero si tornava al motore Classic. Ora: nessuno schermo intero "esclusivo" di DirectDraw, ma
// una finestra senza bordi grande come il monitor principale (come i giochi di oggi: Alt+Tab veloce, niente
// schermo nero). Se il giocatore ha scelto una risoluzione diversa da quella di Windows, la si mette sul monitor
// (ChangeDisplaySettingsEx con CDS_FULLSCREEN: Windows la toglie da solo se il gioco si chiude) e si torna a quella
// di Windows mentre il gioco e' in secondo piano (Alt+Tab: finestra ridotta a icona), come faceva DirectDraw.
namespace {

struct SchermoIntero {
	bool acceso = false;
	HWND finestra = nullptr;
	DWORD w = 0, h = 0, freq = 0; // modo chiesto dal client (SetDisplayMode)
	bool modo_cambiato = false;   // il monitor e' su un modo diverso da quello di Windows
	bool in_primo_piano = true;
	HWND rientro_classico = nullptr;
};
SchermoIntero g_si;

void si_applica_modo()
{
	if (g_si.w == 0 || g_si.h == 0)
		return;
	DEVMODEA ora = {};
	ora.dmSize = sizeof(ora);
	if (!g_si.modo_cambiato && EnumDisplaySettingsA(nullptr, ENUM_REGISTRY_SETTINGS, &ora) && ora.dmPelsWidth == g_si.w &&
		ora.dmPelsHeight == g_si.h)
		return; // stessa risoluzione di Windows: niente cambi di modo
	DEVMODEA m = {};
	m.dmSize = sizeof(m);
	m.dmPelsWidth = g_si.w;
	m.dmPelsHeight = g_si.h;
	m.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
	if (g_si.freq >= 50) {
		m.dmDisplayFrequency = g_si.freq;
		m.dmFields |= DM_DISPLAYFREQUENCY;
	}
	LONG esito = ChangeDisplaySettingsExA(nullptr, &m, nullptr, CDS_FULLSCREEN, nullptr);
	if (esito != DISP_CHANGE_SUCCESSFUL && (m.dmFields & DM_DISPLAYFREQUENCY)) {
		m.dmFields &= ~DM_DISPLAYFREQUENCY;
		esito = ChangeDisplaySettingsExA(nullptr, &m, nullptr, CDS_FULLSCREEN, nullptr);
	}
	g_si.modo_cambiato = esito == DISP_CHANGE_SUCCESSFUL;
	pnt_log("motore: schermo intero, monitor a %lux%lu %s (%ld)", g_si.w, g_si.h,
		g_si.modo_cambiato ? "riuscito" : "NON riuscito", esito);
}

void si_ripristina_modo()
{
	if (!g_si.modo_cambiato)
		return;
	ChangeDisplaySettingsExA(nullptr, nullptr, nullptr, 0, nullptr);
	g_si.modo_cambiato = false;
	pnt_log("motore: schermo intero, monitor tornato alla risoluzione di Windows");
}

// finestra senza bordi sopra tutto il monitor principale
void si_copri()
{
	HWND f = g_si.finestra;
	if (f == nullptr || !IsWindow(f))
		return;
	MONITORINFO mi = { sizeof(mi) };
	POINT zero = { 0, 0 };
	if (!GetMonitorInfoA(MonitorFromPoint(zero, MONITOR_DEFAULTTOPRIMARY), &mi))
		return;
	const RECT& r = mi.rcMonitor;
	LONG_PTR stile = GetWindowLongPtrA(f, GWL_STYLE);
	LONG_PTR nuovo = (stile & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW)) | WS_POPUP | WS_VISIBLE;
	if (nuovo != stile)
		SetWindowLongPtrA(f, GWL_STYLE, nuovo);
	SetWindowPos(f, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}

} // namespace

HRESULT DirectDraw::RestoreDisplayMode()
{
	si_ripristina_modo();
	return DD_OK;
}
HRESULT DirectDraw::SetCooperativeLevel(HWND w, DWORD f)
{
	finestra = w;
	if (w)
		g.finestra = g.finestra ? g.finestra : w;
	if ((f & DDSCL_FULLSCREEN) && w) {
		if (!g_si.acceso)
			pnt_log("motore: schermo intero chiesto: finestra senza bordi grande come il monitor");
		g_si.acceso = true;
		g_si.finestra = w;
		si_copri();
	}
	return DD_OK;
}
HRESULT DirectDraw::SetDisplayMode(DWORD w, DWORD h, DWORD, DWORD freq, DWORD)
{
	g_si.w = w;
	g_si.h = h;
	g_si.freq = freq;
	if (g_si.acceso) {
		si_applica_modo();
		si_copri();
	}
	return DD_OK;
}

// interfaccia.cpp (procedura della finestra del gioco): Alt+Tab a schermo intero
void si_messaggio(HWND w, UINT msg, WPARAM wp)
{
	if (msg != WM_ACTIVATEAPP)
		return;
	if (!::motore_d3d11_acceso()) {
		g_si.rientro_classico = wp ? w : nullptr;
		if (!wp)
			si_ripristina_modo();
		return;
	}
	if (!g_si.acceso || w != g_si.finestra)
		return;
	bool attivo = wp != FALSE;
	if (attivo == g_si.in_primo_piano)
		return;
	g_si.in_primo_piano = attivo;
	if (attivo) {
		si_applica_modo();
		si_copri();
	} else if (g_si.modo_cambiato) { // risoluzione diversa da Windows: si torna a quella di Windows e si riduce a icona
		si_ripristina_modo();
		ShowWindow(w, SW_MINIMIZE);
	}
}
HRESULT DirectDraw::WaitForVerticalBlank(DWORD, HANDLE)
{
	// il client lo chiama a ogni fotogramma: l'attesa del monitor la fa Present (vsync in projectnt_diagnosi.ini)
	return DD_OK;
}
HRESULT DirectDraw::GetAvailableVidMem(LPDDSCAPS2, LPDWORD totale, LPDWORD libera)
{
	if (totale) *totale = 0x40000000;
	if (libera) *libera = 0x3F000000;
	return DD_OK;
}
HRESULT DirectDraw::GetSurfaceFromDC(HDC, LPDIRECTDRAWSURFACE7*) { NON_FATTO("GetSurfaceFromDC", DDERR_NOTFOUND); }
HRESULT DirectDraw::RestoreAllSurfaces() { return DD_OK; }
HRESULT DirectDraw::TestCooperativeLevel() { return DD_OK; }
HRESULT DirectDraw::GetDeviceIdentifier(LPDDDEVICEIDENTIFIER2 id, DWORD)
{
	if (id == nullptr)
		return DDERR_INVALIDPARAMS;
	memset(id, 0, sizeof(*id));
	strcpy_s(id->szDriver, "projectnt.dll");
	strcpy_s(id->szDescription, "Project NT Direct3D 11");
	return DD_OK;
}
HRESULT DirectDraw::StartModeTest(LPSIZE, DWORD, DWORD) { NON_FATTO("StartModeTest", DDERR_UNSUPPORTED); }
HRESULT DirectDraw::EvaluateMode(DWORD, DWORD*) { NON_FATTO("EvaluateMode", DDERR_UNSUPPORTED); }

} // namespace motore

void motore_memoria_nel_log() { motore::motore_memoria_nel_log_dentro(); }

// --- Interruttore (dllmain.cpp) ------------------------------------------------------------------------------------------

namespace {
bool g_motore_acceso = false;
}

bool motore_d3d11_acceso() { return g_motore_acceso; }

HRESULT motore_d3d11_crea(void** dd)
{
	if (dd == nullptr)
		return DDERR_INVALIDPARAMS;
	if (!motore::gpu_avvia()) {
		g_motore_acceso = false; // da qui in poi DirectDraw di prima
		return E_FAIL;
	}
	*dd = static_cast<IDirectDraw7*>(new motore::DirectDraw());
	return DD_OK;
}

// Scelta del motore (08/12/2026): voce Interface > Graphics engine (Classic / New, per PC, vale al prossimo avvio).
// Protezioni, perche' un giocatore con il motore nuovo che non parte non potrebbe aprire le impostazioni:
// - schermo intero: prima -> Classic; dal 08/12/2026 il motore nuovo lo fa con una finestra senza bordi (SetDisplayMode);
// - avvio non finito: prima di partire si scrive [motore] avvio = 1 in projectnt_impostazioni.ini e si toglie dopo
//   CONFERMA_FOTOGRAMMI fotogrammi mostrati dopo l'ingresso in una mappa (o all'uscita normale dal gioco: un
//   gioco chiuso dalla schermata di login non conferma ne' scarta). Prima si confermava dopo 600 fotogrammi da
//   subito: a ~100 FPS erano 6 secondi, sulla schermata di login (Simone, 08/12/2026). Se all'avvio c'e' ancora, la volta prima
//   il gioco si e' chiuso o bloccato col motore nuovo: si torna a Classic da soli e lo si dice sullo schermo;
// - Direct3D 11 che non parte (driver, Windows vecchio): DirectDraw di prima (motore_d3d11_crea);
// - scheda video persa durante il gioco (driver riavviato): messaggio e chiusura del gioco (vedi presenta_su).
// [motore] d3d11 = 0 / 1 in projectnt_diagnosi.ini (solo locale) vince su tutto, per le prove.
namespace {

const int CONFERMA_FOTOGRAMMI = 600; // ~10 secondi
std::string g_ini_pc;                // projectnt_impostazioni.ini
int g_fotogrammi = 0;
bool g_avvio_segnato = false;
bool g_in_gioco = false;
int g_scelta_avvio = -1; // valore della voce all'avvio: se cambia, la voce dice in rosso di riavviare

std::string cartella_gioco()
{
	char p[MAX_PATH];
	DWORD n = GetModuleFileNameA(nullptr, p, MAX_PATH);
	while (n > 0 && p[n - 1] != '\\' && p[n - 1] != '/')
		--n;
	p[n] = '\0';
	return p;
}

void segna_avvio(bool in_corso)
{
	WritePrivateProfileStringA("motore", "avvio", in_corso ? "1" : nullptr, g_ini_pc.c_str());
	g_avvio_segnato = in_corso;
}

void motore_cambiato(int valore)
{
	if (g_scelta_avvio >= 0 && valore != g_scelta_avvio)
		pnt_avviso("Graphics engine: restart the game to apply.", 6000);
}

const char* motore_da_riavviare()
{
	int v = pnt_impostazione("motore");
	if (g_scelta_avvio < 0 || v == g_scelta_avvio)
		return nullptr;
	return v == 0 ? "Restart the game to use the Classic engine." : "Restart the game to use the New engine.";
}

} // namespace

void motore_d3d11_avvio()
{
	InitializeCriticalSection(&motore::g_cs_log);
	std::string cartella = cartella_gioco();
	std::string diagnosi = cartella + "projectnt_diagnosi.ini"; // file solo locale: il patcher non lo distribuisce
	g_ini_pc = cartella + "projectnt_impostazioni.ini";

	PntVoce v;
	v.chiave = "motore";
	v.scheda = "Graphics";
	v.gruppo = "Graphics engine";
	v.titolo = "Graphics engine";
	v.aiuto = "New: Direct3D 11, more FPS. Classic: the old one, if the new one gives problems. Restart the game to apply.";
	v.tipo = PntVoceTipo::Scelta;
	v.scelte = { "Classic", "New" };
	v.predefinito = 1;
	v.cambiata = motore_cambiato;
	v.avviso = motore_da_riavviare;
	pnt_voce(v);

	motore::g.vsync = GetPrivateProfileIntA("motore", "vsync", 1, diagnosi.c_str());
	motore_strato_avvio(GetPrivateProfileIntA("motore", "strato", 1, diagnosi.c_str()) != 0,
		GetPrivateProfileIntA("motore", "tieni", 1, diagnosi.c_str()) != 0,
		GetPrivateProfileIntA("motore", "strato_log", 0, diagnosi.c_str()) != 0);
	motore_luci_avvio(GetPrivateProfileIntA("motore", "luci_prova", 0, diagnosi.c_str()) != 0, cartella);
	int forzato = static_cast<int>(GetPrivateProfileIntA("motore", "d3d11", -1, diagnosi.c_str()));
	if (forzato >= 0) {
		g_motore_acceso = forzato != 0;
		pnt_log("motore: %s da projectnt_diagnosi.ini (vsync %d)", g_motore_acceso ? "Direct3D 11" : "classico",
			motore::g.vsync);
	} else if (pnt_impostazione("motore") == 0) {
		g_motore_acceso = false;
		pnt_log("motore: classico (scelto nelle impostazioni)");
	} else if (GetPrivateProfileIntA("motore", "avvio", 0, g_ini_pc.c_str()) != 0) {
		g_motore_acceso = false;
		segna_avvio(false);
		pnt_imposta("motore", 0);
		pnt_log("motore: l'ultimo avvio col motore nuovo non e' finito (gioco chiuso o bloccato): torno al classico");
		pnt_avviso("The new graphics engine had a problem last time: back to Classic (Settings > Graphics).", 20000);
	} else {
		g_motore_acceso = true;
		pnt_log("motore: Direct3D 11 (vsync %d)", motore::g.vsync);
	}
	if (g_motore_acceso && forzato < 0)
		segna_avvio(true);
	g_scelta_avvio = pnt_impostazione("motore"); // dopo l'eventuale ritorno a Classic
}

void motore_d3d11_in_gioco()
{
	if (!g_in_gioco)
		g_fotogrammi = 0;
	g_in_gioco = true;
}

// presenta_su: il motore nuovo mostra fotogrammi, l'avvio e' riuscito
void motore_d3d11_fotogramma()
{
	caricamenti_fotogramma();
	if (g_avvio_segnato && g_in_gioco && ++g_fotogrammi >= CONFERMA_FOTOGRAMMI) {
		segna_avvio(false);
		pnt_log("motore: avvio confermato (%d fotogrammi)", g_fotogrammi);
	}
}

// uscita normale dal gioco (dllmain.cpp, DLL_PROCESS_DETACH)
void motore_d3d11_fine()
{
	if (g_avvio_segnato)
		segna_avvio(false);
	motore::si_ripristina_modo();
}

// interfaccia.cpp (procedura della finestra del gioco)
void motore_messaggio(HWND w, UINT msg, WPARAM wp)
{
	motore::si_messaggio(w, msg, wp);
}

// In Classic, all'avvio o dopo Alt+Tab, dgVoodoo puo' tenere la risoluzione del desktop e ingrandire
// solo l'immagine. Aspetta il primo fotogramma a schermo intero, quando ha finito il cambio.
void motore_classico_fotogramma(DWORD larghezza, DWORD altezza)
{
	auto& si = motore::g_si;
	HWND f = si.rientro_classico;
	if (!f || GetForegroundWindow() != f)
		return;
	si.rientro_classico = nullptr;
	MONITORINFO mi = { sizeof(mi) };
	RECT r;
	if (!GetMonitorInfoA(MonitorFromWindow(f, MONITOR_DEFAULTTONULL), &mi) || !(mi.dwFlags & MONITORINFOF_PRIMARY) ||
	    !GetWindowRect(f, &r) || !EqualRect(&r, &mi.rcMonitor) ||
	    (larghezza == DWORD(r.right - r.left) && altezza == DWORD(r.bottom - r.top)))
		return;
	si.w = larghezza;
	si.h = altezza;
	si.freq = 0;
	motore::si_applica_modo();
	if (si.modo_cambiato)
		SetWindowPos(f, nullptr, r.left, r.top, larghezza, altezza, SWP_NOACTIVATE | SWP_NOZORDER);
}
