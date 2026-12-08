// Project NT: inventario di DirectDraw 7 / Direct3D 7 (motore nuovo in Direct3D 11, primo passo, 08/12/2026).
//
// Il traduttore Direct3D 11 sostituira' gli oggetti DirectDraw del client con oggetti nostri: prima serve sapere
// QUALI metodi il client chiama davvero e come (tipi di superfici, formati dei pixel, Lock, GetDC, Blt, color key,
// stati). Questo modulo aggancia TUTTI i metodi di IDirectDraw7, IDirectDrawSurface7, IDirect3D7, IDirect3DDevice7,
// IDirectDrawClipper e IDirectDrawPalette (un contatore per metodo) e per i metodi importanti scrive anche i dettagli.
// Non cambia nulla del disegno.
//
// Solo dove la si accende: projectnt_diagnosi.ini accanto all'eseguibile (solo locale, il patcher non lo distribuisce)
//     [diagnosi]
//     inventario = 1
// Risultato: projectnt_inventario.log, riscritto da capo ogni 15 secondi con i conti dall'avvio (si puo' chiudere il
// gioco quando si vuole).
#include "projectnt.hpp"

#include <ddraw.h>
#include <d3d.h>

#include <share.h>

#include <cstdarg>
#include <cstdio>
#include <map>
#include <string>

namespace {

const GUID IID_D3D7 = { 0xf5049e77, 0x4861, 0x11d2, { 0xa4, 0x07, 0x00, 0xa0, 0xc9, 0x06, 0x29, 0xa8 } };
const GUID IID_TNL = { 0xf5049e78, 0x4861, 0x11d2, { 0xa4, 0x07, 0x00, 0xa0, 0xc9, 0x06, 0x29, 0xa8 } };
const GUID IID_HAL = { 0x84e63de0, 0x46aa, 0x11cf, { 0x81, 0x6f, 0x00, 0x00, 0xc0, 0x20, 0x15, 0x6e } };
const GUID IID_RGB = { 0xa4665c60, 0x2673, 0x11cf, { 0xa3, 0x1a, 0x00, 0xaa, 0x00, 0xb9, 0x33, 0x56 } };

enum Interfaccia { I_DD, I_SUP, I_D3D, I_DEV, I_CLIP, I_PAL, I_N };
const char* NOMI_INTERFACCE[I_N] = { "IDirectDraw7", "IDirectDrawSurface7", "IDirect3D7", "IDirect3DDevice7",
	"IDirectDrawClipper", "IDirectDrawPalette" };

const char* M_DD[] = { "QueryInterface", "AddRef", "Release", "Compact", "CreateClipper", "CreatePalette",
	"CreateSurface", "DuplicateSurface", "EnumDisplayModes", "EnumSurfaces", "FlipToGDISurface", "GetCaps",
	"GetDisplayMode", "GetFourCCCodes", "GetGDISurface", "GetMonitorFrequency", "GetScanLine", "GetVerticalBlankStatus",
	"Initialize", "RestoreDisplayMode", "SetCooperativeLevel", "SetDisplayMode", "WaitForVerticalBlank",
	"GetAvailableVidMem", "GetSurfaceFromDC", "RestoreAllSurfaces", "TestCooperativeLevel", "GetDeviceIdentifier",
	"StartModeTest", "EvaluateMode" };
const char* M_SUP[] = { "QueryInterface", "AddRef", "Release", "AddAttachedSurface", "AddOverlayDirtyRect", "Blt",
	"BltBatch", "BltFast", "DeleteAttachedSurface", "EnumAttachedSurfaces", "EnumOverlayZOrders", "Flip",
	"GetAttachedSurface", "GetBltStatus", "GetCaps", "GetClipper", "GetColorKey", "GetDC", "GetFlipStatus",
	"GetOverlayPosition", "GetPalette", "GetPixelFormat", "GetSurfaceDesc", "Initialize", "IsLost", "Lock", "ReleaseDC",
	"Restore", "SetClipper", "SetColorKey", "SetOverlayPosition", "SetPalette", "Unlock", "UpdateOverlay",
	"UpdateOverlayDisplay", "UpdateOverlayZOrder", "GetDDInterface", "PageLock", "PageUnlock", "SetSurfaceDesc",
	"SetPrivateData", "GetPrivateData", "FreePrivateData", "GetUniquenessValue", "ChangeUniquenessValue", "SetPriority",
	"GetPriority", "SetLOD", "GetLOD" };
const char* M_D3D[] = { "QueryInterface", "AddRef", "Release", "EnumDevices", "CreateDevice", "CreateVertexBuffer",
	"EnumZBufferFormats", "EvictManagedTextures" };
const char* M_DEV[] = { "QueryInterface", "AddRef", "Release", "GetCaps", "EnumTextureFormats", "BeginScene",
	"EndScene", "GetDirect3D", "SetRenderTarget", "GetRenderTarget", "Clear", "SetTransform", "GetTransform",
	"SetViewport", "MultiplyTransform", "GetViewport", "SetMaterial", "GetMaterial", "SetLight", "GetLight",
	"SetRenderState", "GetRenderState", "BeginStateBlock", "EndStateBlock", "PreLoad", "DrawPrimitive",
	"DrawIndexedPrimitive", "SetClipStatus", "GetClipStatus", "DrawPrimitiveStrided", "DrawIndexedPrimitiveStrided",
	"DrawPrimitiveVB", "DrawIndexedPrimitiveVB", "ComputeSphereVisibility", "GetTexture", "SetTexture",
	"GetTextureStageState", "SetTextureStageState", "ValidateDevice", "ApplyStateBlock", "CaptureStateBlock",
	"DeleteStateBlock", "CreateStateBlock", "Load", "LightEnable", "GetLightEnable", "SetClipPlane", "GetClipPlane",
	"GetInfo" };
const char* M_CLIP[] = { "QueryInterface", "AddRef", "Release", "GetClipList", "GetHWnd", "Initialize",
	"IsClipListChanged", "SetClipList", "SetHWnd" };
const char* M_PAL[] = { "QueryInterface", "AddRef", "Release", "GetCaps", "GetEntries", "Initialize", "SetEntries" };

const char* const* NOMI_METODI[I_N] = { M_DD, M_SUP, M_D3D, M_DEV, M_CLIP, M_PAL };
const int N_METODI[I_N] = { 30, 49, 8, 49, 9, 7 };

bool g_acceso = false;
char g_file[MAX_PATH] = {};
DWORD g_avvio = 0, g_ultimo_rapporto = 0;

// un contatore per metodo; i "pezzetti" di codice generati fanno inc [contatore] e poi saltano all'originale
volatile LONG g_conti[I_N][64] = {};
void* g_speciali[I_N][64] = {}; // metodi con dettagli: funzione nostra al posto del pezzetto

struct Tabella {
	Interfaccia tipo;
	void* orig[64];
};
std::map<void**, Tabella*> g_tabelle; // vtable -> originali (una vtable puo' essere di piu' oggetti)

std::map<std::string, unsigned> g_eventi;
CRITICAL_SECTION g_cs; // il client potrebbe usare DirectDraw da piu' thread (lo scopriamo proprio qui)
DWORD g_thread = 0;    // thread che ha creato DirectDraw

struct Blocco {
	Blocco() { EnterCriticalSection(&g_cs); }
	~Blocco() { LeaveCriticalSection(&g_cs); }
};

void evento(const char* fmt, ...)
{
	char b[512];
	int n = 0;
	if (g_thread != 0 && GetCurrentThreadId() != g_thread)
		n = sprintf_s(b, "(ALTRO THREAD) ");
	va_list ap;
	va_start(ap, fmt);
	vsprintf_s(b + n, sizeof(b) - n, fmt, ap);
	va_end(ap);
	Blocco blocco;
	++g_eventi[b];
}

void scrivi_rapporto()
{
	Blocco blocco;
	FILE* f = _fsopen(g_file, "w", _SH_DENYWR);
	if (f == nullptr)
		return;
	fprintf(f, "Inventario DirectDraw 7 / Direct3D 7 dopo %.0f secondi\n", (GetTickCount() - g_avvio) / 1000.0);
	fprintf(f, "Tabelle dei metodi (vtable) agganciate: %u\n\n", static_cast<unsigned>(g_tabelle.size()));
	for (int i = 0; i < I_N; ++i) {
		fprintf(f, "== %s: metodi usati ==\n", NOMI_INTERFACCE[i]);
		std::string mai;
		for (int m = 0; m < N_METODI[i]; ++m) {
			if (g_conti[i][m] > 0)
				fprintf(f, "  %-30s %10ld\n", NOMI_METODI[i][m], g_conti[i][m]);
			else
				mai += std::string(" ") + NOMI_METODI[i][m];
		}
		fprintf(f, "  mai usati:%s\n\n", mai.c_str());
	}
	fprintf(f, "== Dettagli (evento: volte) ==\n");
	for (auto& e : g_eventi)
		fprintf(f, "  %s: %u\n", e.first.c_str(), e.second);
	fclose(f);
}

void forse_rapporto()
{
	DWORD ora = GetTickCount();
	if (ora - g_ultimo_rapporto >= 15000) {
		g_ultimo_rapporto = ora;
		scrivi_rapporto();
	}
}

Tabella* aggancia(void* oggetto, Interfaccia tipo)
{
	if (oggetto == nullptr)
		return nullptr;
	Blocco blocco;
	void** vt = *reinterpret_cast<void***>(oggetto);
	auto it = g_tabelle.find(vt);
	if (it != g_tabelle.end())
		return it->second;
	auto t = new Tabella{ tipo, {} };
	g_tabelle[vt] = t;
	int n = N_METODI[tipo];
	auto codice = static_cast<unsigned char*>(VirtualAlloc(nullptr, n * 12, MEM_COMMIT | MEM_RESERVE,
		PAGE_EXECUTE_READWRITE));
	DWORD vecchia;
	if (codice == nullptr || !VirtualProtect(vt, n * sizeof(void*), PAGE_EXECUTE_READWRITE, &vecchia)) {
		pnt_log("inventario: %s, vtable %p non modificabile", NOMI_INTERFACCE[tipo], vt);
		return t;
	}
	for (int i = 0; i < n; ++i) {
		t->orig[i] = vt[i];
		if (g_speciali[tipo][i] != nullptr) {
			vt[i] = g_speciali[tipo][i];
			continue;
		}
		unsigned char* c = codice + i * 12;
		c[0] = 0xFF; c[1] = 0x05; // inc dword ptr [contatore]
		*reinterpret_cast<DWORD*>(c + 2) = reinterpret_cast<DWORD>(&g_conti[tipo][i]);
		c[6] = 0xFF; c[7] = 0x25; // jmp dword ptr [originale]
		*reinterpret_cast<DWORD*>(c + 8) = reinterpret_cast<DWORD>(&t->orig[i]);
		vt[i] = c;
	}
	VirtualProtect(vt, n * sizeof(void*), vecchia, &vecchia);
	FlushInstructionCache(GetCurrentProcess(), codice, n * 12);
	pnt_log("inventario: %s, vtable %p agganciata", NOMI_INTERFACCE[tipo], vt);
	evento("vtable di %s", NOMI_INTERFACCE[tipo]);
	return t;
}

template <typename F>
F originale(void* oggetto, int idx)
{
	void** vt = *reinterpret_cast<void***>(oggetto);
	Blocco blocco;
	auto it = g_tabelle.find(vt);
	return reinterpret_cast<F>(it != g_tabelle.end() ? it->second->orig[idx] : vt[idx]);
}

std::string guid_testo(REFIID g)
{
	char b[64];
	sprintf_s(b, "%08lX-%04X-%04X-%02X%02X", g.Data1, g.Data2, g.Data3, g.Data4[0], g.Data4[1]);
	return b;
}

// --- Descrizione delle superfici ------------------------------------------------------------------------------------

std::string formato(const DDPIXELFORMAT& p)
{
	char b[96];
	if (p.dwFlags & DDPF_ZBUFFER) {
		sprintf_s(b, "z%lu", p.dwZBufferBitDepth);
		return b;
	}
	if (p.dwFlags & DDPF_FOURCC) {
		sprintf_s(b, "fourcc %.4s", reinterpret_cast<const char*>(&p.dwFourCC));
		return b;
	}
	if (!(p.dwFlags & DDPF_RGB)) {
		sprintf_s(b, "flag %lX", p.dwFlags);
		return b;
	}
	DWORD a = (p.dwFlags & DDPF_ALPHAPIXELS) ? p.dwRGBAlphaBitMask : 0;
	const char* nome = nullptr;
	if (p.dwRGBBitCount == 16) {
		if (p.dwRBitMask == 0xF800 && p.dwGBitMask == 0x07E0) nome = "R5G6B5";
		else if (p.dwRBitMask == 0x7C00 && a == 0x8000) nome = "A1R5G5B5";
		else if (p.dwRBitMask == 0x7C00) nome = "X1R5G5B5";
		else if (p.dwRBitMask == 0x0F00 && a == 0xF000) nome = "A4R4G4B4";
	} else if (p.dwRGBBitCount == 32 && p.dwRBitMask == 0xFF0000) {
		nome = a == 0xFF000000 ? "A8R8G8B8" : "X8R8G8B8";
	} else if (p.dwRGBBitCount == 24) {
		nome = "R8G8B8";
	}
	if (nome != nullptr)
		return nome;
	sprintf_s(b, "%lubit R%lX G%lX B%lX A%lX", p.dwRGBBitCount, p.dwRBitMask, p.dwGBitMask, p.dwBBitMask, a);
	return b;
}

std::string descrivi(const DDSURFACEDESC2& d, bool misura)
{
	std::string s;
	DWORD c = d.ddsCaps.dwCaps;
	if (c & DDSCAPS_PRIMARYSURFACE) s += "primaria";
	else if (c & DDSCAPS_BACKBUFFER) s += "retro";
	else if (c & DDSCAPS_ZBUFFER) s += "zbuffer";
	else if (c & DDSCAPS_TEXTURE) s += "texture";
	else if (c & DDSCAPS_OFFSCREENPLAIN) s += "fuori-schermo";
	else s += "altra";
	if (c & DDSCAPS_3DDEVICE) s += "+3D";
	if (c & DDSCAPS_FLIP) s += "+flip";
	if (c & DDSCAPS_COMPLEX) s += "+complessa";
	if (c & DDSCAPS_SYSTEMMEMORY) s += "+sys";
	if (c & DDSCAPS_VIDEOMEMORY) s += "+vid";
	if (d.ddsCaps.dwCaps2 & DDSCAPS2_TEXTUREMANAGE) s += "+gestita";
	if (d.ddsCaps.dwCaps2 & DDSCAPS2_D3DTEXTUREMANAGE) s += "+gestitaD3D";
	if (c & DDSCAPS_MIPMAP) s += "+mipmap";
	if (d.dwFlags & DDSD_PIXELFORMAT) s += " " + formato(d.ddpfPixelFormat);
	if (d.dwFlags & DDSD_CKSRCBLT) s += " +ck";
	if (misura && (d.dwFlags & DDSD_WIDTH)) {
		char b[32];
		sprintf_s(b, " %lux%lu", d.dwWidth, d.dwHeight);
		s += b;
	}
	return s;
}

std::map<void*, std::string> g_tipi; // superficie -> descrizione (rifatta quando nasce)

std::string aggiorna_tipo(void* sup)
{
	DDSURFACEDESC2 d = {};
	d.dwSize = sizeof(d);
	using tGSD = HRESULT(STDMETHODCALLTYPE*)(void*, LPDDSURFACEDESC2);
	std::string k = "?";
	if (SUCCEEDED(originale<tGSD>(sup, 22)(sup, &d))) {
		bool tex = (d.ddsCaps.dwCaps & DDSCAPS_TEXTURE) != 0;
		k = descrivi(d, !tex);
	}
	Blocco blocco;
	g_tipi[sup] = k;
	return k;
}

const std::string& tipo_di(void* sup)
{
	static const std::string niente = "-";
	if (sup == nullptr)
		return niente;
	{
		Blocco blocco;
		auto it = g_tipi.find(sup);
		if (it != g_tipi.end())
			return it->second; // gli elementi di una std::map non si spostano: il riferimento resta valido
	}
	aggiorna_tipo(sup);
	Blocco blocco;
	return g_tipi[sup];
}

void nuova_superficie(void* sup, const char* da)
{
	aggancia(sup, I_SUP);
	std::string k = aggiorna_tipo(sup);
	evento("%s -> %s", da, k.c_str());
	DDSURFACEDESC2 d = {};
	d.dwSize = sizeof(d);
	using tGSD = HRESULT(STDMETHODCALLTYPE*)(void*, LPDDSURFACEDESC2);
	if (SUCCEEDED(originale<tGSD>(sup, 22)(sup, &d)) && (d.ddsCaps.dwCaps & DDSCAPS_TEXTURE))
		evento("misura delle texture %lux%lu", d.dwWidth, d.dwHeight);
}

// --- IDirectDraw7 ---------------------------------------------------------------------------------------------------

HRESULT STDMETHODCALLTYPE dd_qi(void* dd, REFIID iid, void** out);

HRESULT STDMETHODCALLTYPE dd_CreateClipper(void* dd, DWORD f, LPDIRECTDRAWCLIPPER* out, IUnknown* u)
{
	InterlockedIncrement(&g_conti[I_DD][4]);
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, LPDIRECTDRAWCLIPPER*, IUnknown*);
	HRESULT hr = originale<F>(dd, 4)(dd, f, out, u);
	if (SUCCEEDED(hr) && out != nullptr)
		aggancia(*out, I_CLIP);
	return hr;
}

HRESULT STDMETHODCALLTYPE dd_CreatePalette(void* dd, DWORD f, LPPALETTEENTRY e, LPDIRECTDRAWPALETTE* out, IUnknown* u)
{
	InterlockedIncrement(&g_conti[I_DD][5]);
	evento("CreatePalette flag %lX", f);
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, LPPALETTEENTRY, LPDIRECTDRAWPALETTE*, IUnknown*);
	HRESULT hr = originale<F>(dd, 5)(dd, f, e, out, u);
	if (SUCCEEDED(hr) && out != nullptr)
		aggancia(*out, I_PAL);
	return hr;
}

HRESULT STDMETHODCALLTYPE dd_CreateSurface(void* dd, LPDDSURFACEDESC2 d, LPDIRECTDRAWSURFACE7* out, IUnknown* u)
{
	InterlockedIncrement(&g_conti[I_DD][6]);
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, LPDDSURFACEDESC2, LPDIRECTDRAWSURFACE7*, IUnknown*);
	HRESULT hr = originale<F>(dd, 6)(dd, d, out, u);
	if (d != nullptr) {
		std::string chiesta = descrivi(*d, (d->ddsCaps.dwCaps & DDSCAPS_TEXTURE) == 0);
		evento("CreateSurface chiesta: %s flag %lX%s", chiesta.c_str(), d->dwFlags,
			(d->dwFlags & DDSD_BACKBUFFERCOUNT) ? " (con retro)" : "");
	}
	if (SUCCEEDED(hr) && out != nullptr && *out != nullptr)
		nuova_superficie(*out, "CreateSurface");
	else
		evento("CreateSurface fallita 0x%08lX", hr);
	forse_rapporto();
	return hr;
}

HRESULT STDMETHODCALLTYPE dd_SetCooperativeLevel(void* dd, HWND w, DWORD f)
{
	InterlockedIncrement(&g_conti[I_DD][20]);
	evento("SetCooperativeLevel flag %lX%s", f, (f & DDSCL_FULLSCREEN) ? " (schermo intero)" : " (finestra)");
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, HWND, DWORD);
	return originale<F>(dd, 20)(dd, w, f);
}

HRESULT STDMETHODCALLTYPE dd_SetDisplayMode(void* dd, DWORD w, DWORD h, DWORD bpp, DWORD hz, DWORD f)
{
	InterlockedIncrement(&g_conti[I_DD][21]);
	evento("SetDisplayMode %lux%lu %lu bit %lu Hz", w, h, bpp, hz);
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, DWORD, DWORD, DWORD, DWORD);
	return originale<F>(dd, 21)(dd, w, h, bpp, hz, f);
}

// --- IDirect3D7 / IDirect3DDevice7 ----------------------------------------------------------------------------------

HRESULT STDMETHODCALLTYPE d3d_CreateDevice(void* d3d, REFCLSID c, LPDIRECTDRAWSURFACE7 s, LPDIRECT3DDEVICE7* out)
{
	InterlockedIncrement(&g_conti[I_D3D][4]);
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, REFCLSID, LPDIRECTDRAWSURFACE7, LPDIRECT3DDEVICE7*);
	HRESULT hr = originale<F>(d3d, 4)(d3d, c, s, out);
	const char* nome = c == IID_TNL ? "TnL HAL" : c == IID_HAL ? "HAL" : c == IID_RGB ? "RGB" : "altro";
	evento("CreateDevice %s su %s: 0x%08lX", nome, tipo_di(s).c_str(), hr);
	if (SUCCEEDED(hr) && out != nullptr)
		aggancia(*out, I_DEV);
	return hr;
}

HRESULT STDMETHODCALLTYPE d3d_EnumZBufferFormats(void* d3d, REFCLSID c, LPD3DENUMPIXELFORMATSCALLBACK cb, LPVOID ctx)
{
	InterlockedIncrement(&g_conti[I_D3D][6]);
	evento("EnumZBufferFormats");
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, REFCLSID, LPD3DENUMPIXELFORMATSCALLBACK, LPVOID);
	return originale<F>(d3d, 6)(d3d, c, cb, ctx);
}

HRESULT STDMETHODCALLTYPE dev_SetRenderTarget(void* dev, LPDIRECTDRAWSURFACE7 s, DWORD f)
{
	InterlockedIncrement(&g_conti[I_DEV][8]);
	evento("SetRenderTarget %s", tipo_di(s).c_str());
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, LPDIRECTDRAWSURFACE7, DWORD);
	return originale<F>(dev, 8)(dev, s, f);
}

HRESULT STDMETHODCALLTYPE dev_Clear(void* dev, DWORD n, LPD3DRECT r, DWORD f, D3DCOLOR col, D3DVALUE z, DWORD st)
{
	InterlockedIncrement(&g_conti[I_DEV][10]);
	evento("Clear flag %lX rettangoli %lu", f, n);
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, LPD3DRECT, DWORD, D3DCOLOR, D3DVALUE, DWORD);
	return originale<F>(dev, 10)(dev, n, r, f, col, z, st);
}

HRESULT STDMETHODCALLTYPE dev_SetRenderState(void* dev, D3DRENDERSTATETYPE s, DWORD v)
{
	InterlockedIncrement(&g_conti[I_DEV][20]);
	// i valori di colore (nebbia, ambiente) variano molto: basta sapere che ci sono
	if (s == D3DRENDERSTATE_FOGCOLOR || s == D3DRENDERSTATE_AMBIENT || s == D3DRENDERSTATE_FOGSTART ||
		s == D3DRENDERSTATE_FOGEND || s == D3DRENDERSTATE_TEXTUREFACTOR)
		evento("SetRenderState %d = (valori vari)", static_cast<int>(s));
	else
		evento("SetRenderState %d = %lu", static_cast<int>(s), v);
	forse_rapporto();
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, D3DRENDERSTATETYPE, DWORD);
	return originale<F>(dev, 20)(dev, s, v);
}

HRESULT STDMETHODCALLTYPE dev_SetTexture(void* dev, DWORD fase, LPDIRECTDRAWSURFACE7 t)
{
	InterlockedIncrement(&g_conti[I_DEV][35]);
	evento("SetTexture fase %lu: %s", fase, tipo_di(t).c_str());
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, LPDIRECTDRAWSURFACE7);
	return originale<F>(dev, 35)(dev, fase, t);
}

HRESULT STDMETHODCALLTYPE dev_SetTextureStageState(void* dev, DWORD fase, D3DTEXTURESTAGESTATETYPE s, DWORD v)
{
	InterlockedIncrement(&g_conti[I_DEV][37]);
	evento("SetTextureStageState fase %lu stato %d = %lu", fase, static_cast<int>(s), v);
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, D3DTEXTURESTAGESTATETYPE, DWORD);
	return originale<F>(dev, 37)(dev, fase, s, v);
}

HRESULT STDMETHODCALLTYPE dev_DrawPrimitive(void* dev, D3DPRIMITIVETYPE p, DWORD fvf, LPVOID v, DWORD n, DWORD f)
{
	InterlockedIncrement(&g_conti[I_DEV][25]);
	evento("DrawPrimitive tipo %d formato %lX flag %lX", static_cast<int>(p), fvf, f);
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, D3DPRIMITIVETYPE, DWORD, LPVOID, DWORD, DWORD);
	return originale<F>(dev, 25)(dev, p, fvf, v, n, f);
}

HRESULT STDMETHODCALLTYPE dev_EnumTextureFormats(void* dev, LPD3DENUMPIXELFORMATSCALLBACK cb, LPVOID ctx)
{
	InterlockedIncrement(&g_conti[I_DEV][4]);
	evento("EnumTextureFormats");
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, LPD3DENUMPIXELFORMATSCALLBACK, LPVOID);
	return originale<F>(dev, 4)(dev, cb, ctx);
}

// --- IDirectDrawSurface7 --------------------------------------------------------------------------------------------

HRESULT STDMETHODCALLTYPE sup_qi(void* s, REFIID iid, void** out)
{
	InterlockedIncrement(&g_conti[I_SUP][0]);
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, REFIID, void**);
	HRESULT hr = originale<F>(s, 0)(s, iid, out);
	evento("Superficie QueryInterface %s (%s): 0x%08lX", guid_testo(iid).c_str(), tipo_di(s).c_str(), hr);
	return hr;
}

HRESULT STDMETHODCALLTYPE sup_AddAttachedSurface(void* s, LPDIRECTDRAWSURFACE7 a)
{
	InterlockedIncrement(&g_conti[I_SUP][3]);
	evento("AddAttachedSurface %s <- %s", tipo_di(s).c_str(), tipo_di(a).c_str());
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, LPDIRECTDRAWSURFACE7);
	return originale<F>(s, 3)(s, a);
}

std::string rett(LPRECT r)
{
	if (r == nullptr)
		return "tutta";
	char b[48];
	sprintf_s(b, "%ldx%ld", r->right - r->left, r->bottom - r->top);
	return b;
}

HRESULT STDMETHODCALLTYPE sup_Blt(void* s, LPRECT rd, LPDIRECTDRAWSURFACE7 src, LPRECT rs, DWORD f, LPDDBLTFX fx)
{
	InterlockedIncrement(&g_conti[I_SUP][5]);
	bool scala = false;
	if (rd != nullptr && rs != nullptr)
		scala = (rd->right - rd->left) != (rs->right - rs->left) || (rd->bottom - rd->top) != (rs->bottom - rs->top);
	if (f & DDBLT_COLORFILL)
		evento("Blt riempi %s (%s) flag %lX", tipo_di(s).c_str(), rett(rd).c_str(), f);
	else
		evento("Blt %s <- %s flag %lX%s%s", tipo_di(s).c_str(), tipo_di(src).c_str(), f, scala ? " ingrandita" : "",
			(rd == nullptr && rs == nullptr) ? " (tutta)" : "");
	forse_rapporto();
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, LPRECT, LPDIRECTDRAWSURFACE7, LPRECT, DWORD, LPDDBLTFX);
	return originale<F>(s, 5)(s, rd, src, rs, f, fx);
}

HRESULT STDMETHODCALLTYPE sup_BltFast(void* s, DWORD x, DWORD y, LPDIRECTDRAWSURFACE7 src, LPRECT rs, DWORD f)
{
	InterlockedIncrement(&g_conti[I_SUP][7]);
	evento("BltFast %s <- %s flag %lX", tipo_di(s).c_str(), tipo_di(src).c_str(), f);
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, DWORD, LPDIRECTDRAWSURFACE7, LPRECT, DWORD);
	return originale<F>(s, 7)(s, x, y, src, rs, f);
}

HRESULT STDMETHODCALLTYPE sup_Flip(void* s, LPDIRECTDRAWSURFACE7 t, DWORD f)
{
	InterlockedIncrement(&g_conti[I_SUP][11]);
	evento("Flip %s flag %lX", tipo_di(s).c_str(), f);
	forse_rapporto();
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, LPDIRECTDRAWSURFACE7, DWORD);
	return originale<F>(s, 11)(s, t, f);
}

HRESULT STDMETHODCALLTYPE sup_GetAttachedSurface(void* s, LPDDSCAPS2 caps, LPDIRECTDRAWSURFACE7* out)
{
	InterlockedIncrement(&g_conti[I_SUP][12]);
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, LPDDSCAPS2, LPDIRECTDRAWSURFACE7*);
	HRESULT hr = originale<F>(s, 12)(s, caps, out);
	if (SUCCEEDED(hr) && out != nullptr && *out != nullptr) {
		std::string da = "GetAttachedSurface da " + tipo_di(s);
		nuova_superficie(*out, da.c_str());
	}
	return hr;
}

HRESULT STDMETHODCALLTYPE sup_GetDC(void* s, HDC* dc)
{
	InterlockedIncrement(&g_conti[I_SUP][17]);
	evento("GetDC %s", tipo_di(s).c_str());
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, HDC*);
	return originale<F>(s, 17)(s, dc);
}

HRESULT STDMETHODCALLTYPE sup_Lock(void* s, LPRECT r, LPDDSURFACEDESC2 d, DWORD f, HANDLE h)
{
	InterlockedIncrement(&g_conti[I_SUP][25]);
	evento("Lock %s flag %lX%s", tipo_di(s).c_str(), f, r != nullptr ? " (rettangolo)" : "");
	forse_rapporto();
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, LPRECT, LPDDSURFACEDESC2, DWORD, HANDLE);
	return originale<F>(s, 25)(s, r, d, f, h);
}

HRESULT STDMETHODCALLTYPE sup_SetColorKey(void* s, DWORD f, LPDDCOLORKEY ck)
{
	InterlockedIncrement(&g_conti[I_SUP][29]);
	evento("SetColorKey %s flag %lX colore %lX-%lX", tipo_di(s).c_str(), f, ck ? ck->dwColorSpaceLowValue : 0,
		ck ? ck->dwColorSpaceHighValue : 0);
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, LPDDCOLORKEY);
	return originale<F>(s, 29)(s, f, ck);
}

HRESULT STDMETHODCALLTYPE sup_SetClipper(void* s, LPDIRECTDRAWCLIPPER c)
{
	InterlockedIncrement(&g_conti[I_SUP][28]);
	evento("SetClipper su %s", tipo_di(s).c_str());
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, LPDIRECTDRAWCLIPPER);
	return originale<F>(s, 28)(s, c);
}

HRESULT STDMETHODCALLTYPE sup_SetPalette(void* s, LPDIRECTDRAWPALETTE p)
{
	InterlockedIncrement(&g_conti[I_SUP][31]);
	evento("SetPalette su %s", tipo_di(s).c_str());
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, LPDIRECTDRAWPALETTE);
	return originale<F>(s, 31)(s, p);
}

HRESULT STDMETHODCALLTYPE sup_Restore(void* s)
{
	InterlockedIncrement(&g_conti[I_SUP][27]);
	evento("Restore %s", tipo_di(s).c_str());
	using F = HRESULT(STDMETHODCALLTYPE*)(void*);
	return originale<F>(s, 27)(s);
}

HRESULT STDMETHODCALLTYPE dd_qi(void* dd, REFIID iid, void** out)
{
	InterlockedIncrement(&g_conti[I_DD][0]);
	using F = HRESULT(STDMETHODCALLTYPE*)(void*, REFIID, void**);
	HRESULT hr = originale<F>(dd, 0)(dd, iid, out);
	evento("DirectDraw QueryInterface %s: 0x%08lX", guid_testo(iid).c_str(), hr);
	if (SUCCEEDED(hr) && out != nullptr && *out != nullptr && iid == IID_D3D7)
		aggancia(*out, I_D3D);
	return hr;
}

void prepara_speciali()
{
	auto& dd = g_speciali[I_DD];
	dd[0] = reinterpret_cast<void*>(&dd_qi);
	dd[4] = reinterpret_cast<void*>(&dd_CreateClipper);
	dd[5] = reinterpret_cast<void*>(&dd_CreatePalette);
	dd[6] = reinterpret_cast<void*>(&dd_CreateSurface);
	dd[20] = reinterpret_cast<void*>(&dd_SetCooperativeLevel);
	dd[21] = reinterpret_cast<void*>(&dd_SetDisplayMode);
	auto& d3d = g_speciali[I_D3D];
	d3d[4] = reinterpret_cast<void*>(&d3d_CreateDevice);
	d3d[6] = reinterpret_cast<void*>(&d3d_EnumZBufferFormats);
	auto& dev = g_speciali[I_DEV];
	dev[4] = reinterpret_cast<void*>(&dev_EnumTextureFormats);
	dev[8] = reinterpret_cast<void*>(&dev_SetRenderTarget);
	dev[10] = reinterpret_cast<void*>(&dev_Clear);
	dev[20] = reinterpret_cast<void*>(&dev_SetRenderState);
	dev[25] = reinterpret_cast<void*>(&dev_DrawPrimitive);
	dev[35] = reinterpret_cast<void*>(&dev_SetTexture);
	dev[37] = reinterpret_cast<void*>(&dev_SetTextureStageState);
	auto& sup = g_speciali[I_SUP];
	sup[0] = reinterpret_cast<void*>(&sup_qi);
	sup[3] = reinterpret_cast<void*>(&sup_AddAttachedSurface);
	sup[5] = reinterpret_cast<void*>(&sup_Blt);
	sup[7] = reinterpret_cast<void*>(&sup_BltFast);
	sup[11] = reinterpret_cast<void*>(&sup_Flip);
	sup[12] = reinterpret_cast<void*>(&sup_GetAttachedSurface);
	sup[17] = reinterpret_cast<void*>(&sup_GetDC);
	sup[25] = reinterpret_cast<void*>(&sup_Lock);
	sup[27] = reinterpret_cast<void*>(&sup_Restore);
	sup[28] = reinterpret_cast<void*>(&sup_SetClipper);
	sup[29] = reinterpret_cast<void*>(&sup_SetColorKey);
	sup[31] = reinterpret_cast<void*>(&sup_SetPalette);
}

} // namespace

// dllmain.cpp, appena il client ha creato DirectDraw7
void inventario_dd_directdraw(void* dd)
{
	if (!g_acceso || dd == nullptr)
		return;
	g_thread = GetCurrentThreadId();
	aggancia(dd, I_DD);
	scrivi_rapporto();
}

void inventario_dd_avvio()
{
	char cartella[MAX_PATH];
	DWORD n = GetModuleFileNameA(nullptr, cartella, MAX_PATH);
	while (n > 0 && cartella[n - 1] != '\\' && cartella[n - 1] != '/')
		--n;
	cartella[n] = '\0';
	char ini[MAX_PATH];
	sprintf_s(ini, "%sprojectnt_diagnosi.ini", cartella); // file solo locale: il patcher non lo distribuisce
	if (GetPrivateProfileIntA("diagnosi", "inventario", 0, ini) == 0)
		return;
	sprintf_s(g_file, "%sprojectnt_inventario.log", cartella);
	InitializeCriticalSection(&g_cs);
	prepara_speciali();
	g_acceso = true;
	g_avvio = g_ultimo_rapporto = GetTickCount();
	pnt_log("inventario: acceso, resoconto in projectnt_inventario.log");
}
