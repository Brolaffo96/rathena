// Project NT: diagnosi del disegno Direct3D 7 del client (studio del motore nuovo in Direct3D 11, 08/12/2026).
//
// Solo diagnosi, solo sul PC di chi la accende: projectnt_diagnosi.ini accanto all'eseguibile (file solo locale, il
// patcher non lo distribuisce) con
//     [diagnosi]
//     d3d = 1
// Senza quella riga il modulo non aggancia niente.
//
// Cosa fa: segue la strada DirectDraw7 -> QueryInterface(IDirect3D7) -> CreateDevice e aggancia i metodi del
// dispositivo (IDirect3DDevice7) che il client usa per disegnare. Non cambia nulla: conta e scrive.
// - projectnt_d3d.log: ogni 10 secondi un riassunto (scene, chiamate di disegno per tipo di primitiva e formato dei
//   vertici, texture diverse, stati cambiati, trasformazioni, luci, Clear).
// - Ctrl+Shift+D nel gioco: la scena successiva viene scritta chiamata per chiamata in
//   projectnt_d3d_scena_N.log (stati, texture con la sua grandezza, primo vertice di ogni disegno).
// Serve a capire quanto lavoro e' tradurre il client in Direct3D 11 e come riconoscere terreno, modelli, sprite e
// finestre (per mettere luci e ombre solo dove servono).
#include "projectnt.hpp"

#include <ddraw.h>
#include <d3d.h>

#include <share.h>

#include <cstdarg>
#include <cstdio>
#include <map>
#include <utility>

namespace {

// IID_IDirect3D7 (d3d.h la dichiara soltanto: la definizione sta in dxguid.lib, qui basta il valore)
const GUID IID_D3D7 = { 0xf5049e77, 0x4861, 0x11d2, { 0xa4, 0x07, 0x00, 0xa0, 0xc9, 0x06, 0x29, 0xa8 } };
const GUID IID_TNL = { 0xf5049e78, 0x4861, 0x11d2, { 0xa4, 0x07, 0x00, 0xa0, 0xc9, 0x06, 0x29, 0xa8 } };
const GUID IID_HAL = { 0x84e63de0, 0x46aa, 0x11cf, { 0x81, 0x6f, 0x00, 0x00, 0xc0, 0x20, 0x15, 0x6e } };
const GUID IID_RGB = { 0xa4665c60, 0x2673, 0x11cf, { 0xa3, 0x1a, 0x00, 0xaa, 0x00, 0xb9, 0x33, 0x56 } };

bool g_acceso = false;
FILE* g_log = nullptr;
char g_cartella[MAX_PATH] = {};

void* sostituisci(void* oggetto, int idx, void* nuova)
{
	void** vt = *reinterpret_cast<void***>(oggetto);
	if (vt[idx] == nuova)
		return nullptr;
	DWORD vecchia;
	if (!VirtualProtect(&vt[idx], sizeof(void*), PAGE_EXECUTE_READWRITE, &vecchia))
		return nullptr;
	void* prima = vt[idx];
	vt[idx] = nuova;
	VirtualProtect(&vt[idx], sizeof(void*), vecchia, &vecchia);
	return prima;
}

void scrivi(const char* fmt, ...)
{
	if (g_log == nullptr)
		return;
	SYSTEMTIME t;
	GetLocalTime(&t);
	fprintf(g_log, "[%02d:%02d:%02d] ", t.wHour, t.wMinute, t.wSecond);
	va_list ap;
	va_start(ap, fmt);
	vfprintf(g_log, fmt, ap);
	va_end(ap);
	fputc('\n', g_log);
	fflush(g_log);
}

// --- Formato dei vertici ------------------------------------------------------------------------------------------

std::string fvf_testo(DWORD fvf)
{
	std::string s;
	switch (fvf & D3DFVF_POSITION_MASK) {
	case D3DFVF_XYZ: s = "XYZ"; break;
	case D3DFVF_XYZRHW: s = "XYZRHW(2D)"; break;
	default: { char b[16]; sprintf_s(b, "POS%lX", fvf & D3DFVF_POSITION_MASK); s = b; }
	}
	if (fvf & D3DFVF_NORMAL) s += "+NORMAL";
	if (fvf & D3DFVF_DIFFUSE) s += "+DIFFUSE";
	if (fvf & D3DFVF_SPECULAR) s += "+SPECULAR";
	int tex = (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
	if (tex > 0) { char b[16]; sprintf_s(b, "+TEX%d", tex); s += b; }
	return s;
}

const char* primitiva_testo(D3DPRIMITIVETYPE p)
{
	switch (p) {
	case D3DPT_POINTLIST: return "punti";
	case D3DPT_LINELIST: return "linee";
	case D3DPT_LINESTRIP: return "linea";
	case D3DPT_TRIANGLELIST: return "triangoli";
	case D3DPT_TRIANGLESTRIP: return "strip";
	case D3DPT_TRIANGLEFAN: return "fan";
	default: return "?";
	}
}

// --- Statistiche (ogni 10 secondi) --------------------------------------------------------------------------------

struct ChiaveDisegno {
	int metodo; // 0 DrawPrimitive, 1 Indexed, 2 Strided, 3 IndexedStrided, 4 VB, 5 IndexedVB
	int primitiva;
	DWORD fvf;
	bool operator<(const ChiaveDisegno& o) const
	{
		if (metodo != o.metodo) return metodo < o.metodo;
		if (primitiva != o.primitiva) return primitiva < o.primitiva;
		return fvf < o.fvf;
	}
};
struct ContoDisegno { unsigned chiamate = 0; unsigned long long vertici = 0; };

const char* METODI[] = { "DrawPrimitive", "DrawIndexedPrimitive", "DrawPrimitiveStrided", "DrawIndexedPrimitiveStrided",
	"DrawPrimitiveVB", "DrawIndexedPrimitiveVB" };

std::map<ChiaveDisegno, ContoDisegno> g_disegni;
std::map<int, unsigned> g_stati;        // SetRenderState per stato
std::map<int, unsigned> g_stati_tex;    // SetTextureStageState per stato (fase 0..7 * 100 + stato)
std::map<int, unsigned> g_trasformate;  // SetTransform per tipo
std::map<void*, int> g_texture_viste;   // texture usate nel periodo
unsigned g_scene = 0, g_set_texture = 0, g_clear = 0, g_luci = 0, g_luci_accese = 0, g_materiali = 0;
unsigned g_viewport = 0, g_render_target = 0, g_vb_creati = 0;
DWORD g_periodo_inizio = 0;
int g_rapporti = 0;
const int RAPPORTI_MAX = 60; // 10 minuti

void scrivi_rapporto()
{
	DWORD ora = GetTickCount();
	double sec = (ora - g_periodo_inizio) / 1000.0;
	if (sec <= 0)
		return;
	scrivi("===== Riassunto di %.1f s: %u scene (%.1f al secondo) =====", sec, g_scene, g_scene / sec);
	unsigned totale = 0;
	for (auto& d : g_disegni)
		totale += d.second.chiamate;
	scrivi("Chiamate di disegno: %u (%.0f per scena)", totale, g_scene ? double(totale) / g_scene : 0.0);
	for (auto& d : g_disegni)
		scrivi("  %-28s %-9s %-34s chiamate %7u (%.1f/scena) vertici %9llu", METODI[d.first.metodo],
			primitiva_testo(static_cast<D3DPRIMITIVETYPE>(d.first.primitiva)), fvf_testo(d.first.fvf).c_str(),
			d.second.chiamate, g_scene ? double(d.second.chiamate) / g_scene : 0.0, d.second.vertici);
	scrivi("SetTexture %u, texture diverse %u, Clear %u, SetViewport %u, SetRenderTarget %u", g_set_texture,
		static_cast<unsigned>(g_texture_viste.size()), g_clear, g_viewport, g_render_target);
	scrivi("SetLight %u, LightEnable %u, SetMaterial %u, vertex buffer creati %u", g_luci, g_luci_accese, g_materiali,
		g_vb_creati);
	std::string s;
	for (auto& t : g_trasformate) { char b[48]; sprintf_s(b, " tipo%d=%u", t.first, t.second); s += b; }
	scrivi("SetTransform:%s", s.empty() ? " nessuna" : s.c_str());
	s.clear();
	for (auto& t : g_stati) { char b[48]; sprintf_s(b, " %d=%u", t.first, t.second); s += b; }
	scrivi("SetRenderState (stato=volte):%s", s.c_str());
	s.clear();
	for (auto& t : g_stati_tex) { char b[48]; sprintf_s(b, " f%d.%d=%u", t.first / 100, t.first % 100, t.second); s += b; }
	scrivi("SetTextureStageState (fase.stato=volte):%s", s.c_str());

	g_disegni.clear(); g_stati.clear(); g_stati_tex.clear(); g_trasformate.clear(); g_texture_viste.clear();
	g_scene = g_set_texture = g_clear = g_luci = g_luci_accese = g_materiali = g_viewport = g_render_target = 0;
	g_vb_creati = 0;
	g_periodo_inizio = ora;
	++g_rapporti;
}

// --- Scena scritta chiamata per chiamata (Ctrl+Shift+D) ------------------------------------------------------------

FILE* g_scena = nullptr;  // aperto mentre si scrive una scena
bool g_scena_chiesta = false, g_tasti_prima = false;
int g_scene_scritte = 0;
unsigned g_righe_scena = 0;
const unsigned RIGHE_SCENA_MAX = 20000;

// stato corrente (per scriverlo accanto a ogni disegno)
DWORD g_stato[256] = {};
void* g_texture[8] = {};
std::map<void*, std::pair<DWORD, DWORD>> g_misure_texture;

void riga(const char* fmt, ...)
{
	if (g_scena == nullptr || g_righe_scena >= RIGHE_SCENA_MAX)
		return;
	++g_righe_scena;
	va_list ap;
	va_start(ap, fmt);
	vfprintf(g_scena, fmt, ap);
	va_end(ap);
	fputc('\n', g_scena);
}

std::pair<DWORD, DWORD> misura_texture(void* t)
{
	if (t == nullptr)
		return { 0, 0 };
	auto it = g_misure_texture.find(t);
	if (it != g_misure_texture.end())
		return it->second;
	DDSURFACEDESC2 d = {};
	d.dwSize = sizeof(d);
	std::pair<DWORD, DWORD> m = { 0, 0 };
	if (SUCCEEDED(static_cast<IDirectDrawSurface7*>(t)->GetSurfaceDesc(&d)))
		m = { d.dwWidth, d.dwHeight };
	g_misure_texture[t] = m;
	return m;
}

void riga_disegno(int metodo, D3DPRIMITIVETYPE p, DWORD fvf, DWORD vertici, const void* v)
{
	if (g_scena == nullptr)
		return;
	auto m = misura_texture(g_texture[0]);
	char primo[96] = "";
	if (v != nullptr) {
		const float* f = static_cast<const float*>(v);
		if ((fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW)
			sprintf_s(primo, " v0=(%.1f, %.1f, %.3f, rhw %.3f)", f[0], f[1], f[2], f[3]);
		else
			sprintf_s(primo, " v0=(%.1f, %.1f, %.1f)", f[0], f[1], f[2]);
	}
	riga("%-27s %-9s %-30s n=%-5lu tex=%p %lux%lu z=%lu zw=%lu blend=%lu(%lu,%lu) test=%lu(%lu) luce=%lu cull=%lu nebbia=%lu%s",
		METODI[metodo], primitiva_testo(p), fvf_testo(fvf).c_str(), vertici, g_texture[0], m.first, m.second,
		g_stato[D3DRENDERSTATE_ZENABLE], g_stato[D3DRENDERSTATE_ZWRITEENABLE], g_stato[D3DRENDERSTATE_ALPHABLENDENABLE],
		g_stato[D3DRENDERSTATE_SRCBLEND], g_stato[D3DRENDERSTATE_DESTBLEND], g_stato[D3DRENDERSTATE_ALPHATESTENABLE],
		g_stato[D3DRENDERSTATE_ALPHAREF], g_stato[D3DRENDERSTATE_LIGHTING], g_stato[D3DRENDERSTATE_CULLMODE],
		g_stato[D3DRENDERSTATE_FOGENABLE], primo);
}

void conta_disegno(int metodo, D3DPRIMITIVETYPE p, DWORD fvf, DWORD vertici)
{
	ContoDisegno& c = g_disegni[{ metodo, static_cast<int>(p), fvf }];
	++c.chiamate;
	c.vertici += vertici;
}

// --- Metodi agganciati del dispositivo ------------------------------------------------------------------------------

using Dev = IDirect3DDevice7;
#define ORIG(nome, firma) using t_##nome = HRESULT(STDMETHODCALLTYPE*) firma; t_##nome o_##nome = nullptr;

ORIG(BeginScene, (Dev*))
ORIG(EndScene, (Dev*))
ORIG(Clear, (Dev*, DWORD, LPD3DRECT, DWORD, D3DCOLOR, D3DVALUE, DWORD))
ORIG(SetTransform, (Dev*, D3DTRANSFORMSTATETYPE, LPD3DMATRIX))
ORIG(SetViewport, (Dev*, LPD3DVIEWPORT7))
ORIG(SetMaterial, (Dev*, LPD3DMATERIAL7))
ORIG(SetLight, (Dev*, DWORD, LPD3DLIGHT7))
ORIG(LightEnable, (Dev*, DWORD, BOOL))
ORIG(SetRenderState, (Dev*, D3DRENDERSTATETYPE, DWORD))
ORIG(SetRenderTarget, (Dev*, LPDIRECTDRAWSURFACE7, DWORD))
ORIG(DrawPrimitive, (Dev*, D3DPRIMITIVETYPE, DWORD, LPVOID, DWORD, DWORD))
ORIG(DrawIndexedPrimitive, (Dev*, D3DPRIMITIVETYPE, DWORD, LPVOID, DWORD, LPWORD, DWORD, DWORD))
ORIG(DrawPrimitiveStrided, (Dev*, D3DPRIMITIVETYPE, DWORD, LPD3DDRAWPRIMITIVESTRIDEDDATA, DWORD, DWORD))
ORIG(DrawIndexedPrimitiveStrided, (Dev*, D3DPRIMITIVETYPE, DWORD, LPD3DDRAWPRIMITIVESTRIDEDDATA, DWORD, LPWORD, DWORD, DWORD))
ORIG(DrawPrimitiveVB, (Dev*, D3DPRIMITIVETYPE, LPDIRECT3DVERTEXBUFFER7, DWORD, DWORD, DWORD))
ORIG(DrawIndexedPrimitiveVB, (Dev*, D3DPRIMITIVETYPE, LPDIRECT3DVERTEXBUFFER7, DWORD, DWORD, LPWORD, DWORD, DWORD))
ORIG(SetTexture, (Dev*, DWORD, LPDIRECTDRAWSURFACE7))
ORIG(SetTextureStageState, (Dev*, DWORD, D3DTEXTURESTAGESTATETYPE, DWORD))

void chiudi_scena()
{
	if (g_scena != nullptr) {
		if (g_righe_scena >= RIGHE_SCENA_MAX)
			fprintf(g_scena, "... (fermato a %u righe)\n", RIGHE_SCENA_MAX);
		fclose(g_scena);
		g_scena = nullptr;
		scrivi("Scena %d scritta (%u righe)", g_scene_scritte, g_righe_scena);
	}
}

HRESULT STDMETHODCALLTYPE mio_BeginScene(Dev* d)
{
	// una scena scritta va da un BeginScene al successivo (comprende quello che il client fa fra le scene)
	chiudi_scena();
	bool tasti = (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_SHIFT) & 0x8000) &&
		(GetAsyncKeyState('D') & 0x8000);
	if (tasti && !g_tasti_prima)
		g_scena_chiesta = true;
	g_tasti_prima = tasti;
	if (g_scena_chiesta) {
		g_scena_chiesta = false;
		char nome[MAX_PATH];
		sprintf_s(nome, "%sprojectnt_d3d_scena_%d.log", g_cartella, ++g_scene_scritte);
		g_scena = _fsopen(nome, "w", _SH_DENYWR);
		g_righe_scena = 0;
		riga("Scena %d: stato all'inizio (stati che il client aveva gia' impostato)", g_scene_scritte);
	}
	++g_scene;
	riga("BeginScene");
	if (GetTickCount() - g_periodo_inizio >= 10000 && g_rapporti < RAPPORTI_MAX)
		scrivi_rapporto();
	return o_BeginScene(d);
}

HRESULT STDMETHODCALLTYPE mio_EndScene(Dev* d)
{
	riga("EndScene");
	return o_EndScene(d);
}

HRESULT STDMETHODCALLTYPE mio_Clear(Dev* d, DWORD n, LPD3DRECT r, DWORD flag, D3DCOLOR colore, D3DVALUE z, DWORD stencil)
{
	++g_clear;
	riga("Clear n=%lu flag=%lX colore=%08lX z=%.2f", n, flag, colore, z);
	return o_Clear(d, n, r, flag, colore, z, stencil);
}

HRESULT STDMETHODCALLTYPE mio_SetTransform(Dev* d, D3DTRANSFORMSTATETYPE t, LPD3DMATRIX m)
{
	++g_trasformate[static_cast<int>(t)];
	if (m != nullptr)
		riga("SetTransform tipo=%d [%.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f]",
			static_cast<int>(t), m->_11, m->_12, m->_13, m->_14, m->_21, m->_22, m->_23, m->_24, m->_31, m->_32, m->_33,
			m->_34, m->_41, m->_42, m->_43, m->_44);
	return o_SetTransform(d, t, m);
}

HRESULT STDMETHODCALLTYPE mio_SetViewport(Dev* d, LPD3DVIEWPORT7 v)
{
	++g_viewport;
	if (v != nullptr)
		riga("SetViewport %lu,%lu %lux%lu z %.2f-%.2f", v->dwX, v->dwY, v->dwWidth, v->dwHeight, v->dvMinZ, v->dvMaxZ);
	return o_SetViewport(d, v);
}

HRESULT STDMETHODCALLTYPE mio_SetMaterial(Dev* d, LPD3DMATERIAL7 m)
{
	++g_materiali;
	riga("SetMaterial");
	return o_SetMaterial(d, m);
}

HRESULT STDMETHODCALLTYPE mio_SetLight(Dev* d, DWORD i, LPD3DLIGHT7 l)
{
	++g_luci;
	if (l != nullptr)
		riga("SetLight %lu tipo=%d diffusa=(%.2f %.2f %.2f) pos=(%.1f %.1f %.1f) dir=(%.2f %.2f %.2f) portata=%.1f", i,
			static_cast<int>(l->dltType), l->dcvDiffuse.r, l->dcvDiffuse.g, l->dcvDiffuse.b, l->dvPosition.x,
			l->dvPosition.y, l->dvPosition.z, l->dvDirection.x, l->dvDirection.y, l->dvDirection.z, l->dvRange);
	return o_SetLight(d, i, l);
}

HRESULT STDMETHODCALLTYPE mio_LightEnable(Dev* d, DWORD i, BOOL acceso)
{
	++g_luci_accese;
	riga("LightEnable %lu %d", i, acceso);
	return o_LightEnable(d, i, acceso);
}

HRESULT STDMETHODCALLTYPE mio_SetRenderState(Dev* d, D3DRENDERSTATETYPE s, DWORD v)
{
	++g_stati[static_cast<int>(s)];
	if (static_cast<unsigned>(s) < 256) {
		if (g_scena != nullptr && g_stato[s] != v)
			riga("SetRenderState %d = %lu (era %lu)", static_cast<int>(s), v, g_stato[s]);
		g_stato[s] = v;
	}
	return o_SetRenderState(d, s, v);
}

HRESULT STDMETHODCALLTYPE mio_SetRenderTarget(Dev* d, LPDIRECTDRAWSURFACE7 s, DWORD f)
{
	++g_render_target;
	riga("SetRenderTarget %p", s);
	return o_SetRenderTarget(d, s, f);
}

HRESULT STDMETHODCALLTYPE mio_DrawPrimitive(Dev* d, D3DPRIMITIVETYPE p, DWORD fvf, LPVOID v, DWORD n, DWORD f)
{
	conta_disegno(0, p, fvf, n);
	riga_disegno(0, p, fvf, n, v);
	return o_DrawPrimitive(d, p, fvf, v, n, f);
}

HRESULT STDMETHODCALLTYPE mio_DrawIndexedPrimitive(Dev* d, D3DPRIMITIVETYPE p, DWORD fvf, LPVOID v, DWORD n, LPWORD i,
	DWORD ni, DWORD f)
{
	conta_disegno(1, p, fvf, ni);
	riga_disegno(1, p, fvf, ni, v);
	return o_DrawIndexedPrimitive(d, p, fvf, v, n, i, ni, f);
}

HRESULT STDMETHODCALLTYPE mio_DrawPrimitiveStrided(Dev* d, D3DPRIMITIVETYPE p, DWORD fvf,
	LPD3DDRAWPRIMITIVESTRIDEDDATA s, DWORD n, DWORD f)
{
	conta_disegno(2, p, fvf, n);
	riga_disegno(2, p, fvf, n, nullptr);
	return o_DrawPrimitiveStrided(d, p, fvf, s, n, f);
}

HRESULT STDMETHODCALLTYPE mio_DrawIndexedPrimitiveStrided(Dev* d, D3DPRIMITIVETYPE p, DWORD fvf,
	LPD3DDRAWPRIMITIVESTRIDEDDATA s, DWORD n, LPWORD i, DWORD ni, DWORD f)
{
	conta_disegno(3, p, fvf, ni);
	riga_disegno(3, p, fvf, ni, nullptr);
	return o_DrawIndexedPrimitiveStrided(d, p, fvf, s, n, i, ni, f);
}

HRESULT STDMETHODCALLTYPE mio_DrawPrimitiveVB(Dev* d, D3DPRIMITIVETYPE p, LPDIRECT3DVERTEXBUFFER7 vb, DWORD da, DWORD n,
	DWORD f)
{
	DWORD fvf = 0;
	D3DVERTEXBUFFERDESC desc = {};
	desc.dwSize = sizeof(desc);
	if (vb != nullptr && SUCCEEDED(vb->GetVertexBufferDesc(&desc)))
		fvf = desc.dwFVF;
	conta_disegno(4, p, fvf, n);
	riga_disegno(4, p, fvf, n, nullptr);
	return o_DrawPrimitiveVB(d, p, vb, da, n, f);
}

HRESULT STDMETHODCALLTYPE mio_DrawIndexedPrimitiveVB(Dev* d, D3DPRIMITIVETYPE p, LPDIRECT3DVERTEXBUFFER7 vb, DWORD da,
	DWORD n, LPWORD i, DWORD ni, DWORD f)
{
	DWORD fvf = 0;
	D3DVERTEXBUFFERDESC desc = {};
	desc.dwSize = sizeof(desc);
	if (vb != nullptr && SUCCEEDED(vb->GetVertexBufferDesc(&desc)))
		fvf = desc.dwFVF;
	conta_disegno(5, p, fvf, ni);
	riga_disegno(5, p, fvf, ni, nullptr);
	return o_DrawIndexedPrimitiveVB(d, p, vb, da, n, i, ni, f);
}

HRESULT STDMETHODCALLTYPE mio_SetTexture(Dev* d, DWORD fase, LPDIRECTDRAWSURFACE7 t)
{
	++g_set_texture;
	if (t != nullptr)
		g_texture_viste[t] = 1;
	if (fase < 8) {
		if (g_scena != nullptr && g_texture[fase] != t && fase > 0)
			riga("SetTexture fase %lu = %p", fase, t);
		g_texture[fase] = t;
	}
	return o_SetTexture(d, fase, t);
}

HRESULT STDMETHODCALLTYPE mio_SetTextureStageState(Dev* d, DWORD fase, D3DTEXTURESTAGESTATETYPE s, DWORD v)
{
	++g_stati_tex[static_cast<int>(fase) * 100 + static_cast<int>(s)];
	riga("SetTextureStageState fase %lu stato %d = %lu", fase, static_cast<int>(s), v);
	return o_SetTextureStageState(d, fase, s, v);
}

#define AGGANCIA(idx, nome) \
	if (void* p = sostituisci(dev, idx, reinterpret_cast<void*>(&mio_##nome))) o_##nome = reinterpret_cast<t_##nome>(p);

void aggancia_dispositivo(Dev* dev)
{
	AGGANCIA(5, BeginScene)
	AGGANCIA(6, EndScene)
	AGGANCIA(8, SetRenderTarget)
	AGGANCIA(10, Clear)
	AGGANCIA(11, SetTransform)
	AGGANCIA(13, SetViewport)
	AGGANCIA(16, SetMaterial)
	AGGANCIA(18, SetLight)
	AGGANCIA(20, SetRenderState)
	AGGANCIA(25, DrawPrimitive)
	AGGANCIA(26, DrawIndexedPrimitive)
	AGGANCIA(29, DrawPrimitiveStrided)
	AGGANCIA(30, DrawIndexedPrimitiveStrided)
	AGGANCIA(31, DrawPrimitiveVB)
	AGGANCIA(32, DrawIndexedPrimitiveVB)
	AGGANCIA(35, SetTexture)
	AGGANCIA(37, SetTextureStageState)
	AGGANCIA(44, LightEnable)
	scrivi("Dispositivo %p agganciato (BeginScene %s, DrawPrimitive %s)", dev, o_BeginScene ? "si'" : "no",
		o_DrawPrimitive ? "si'" : "no");
}

// --- IDirect3D7 ------------------------------------------------------------------------------------------------------

using tCreateDevice = HRESULT(STDMETHODCALLTYPE*)(IDirect3D7*, REFCLSID, LPDIRECTDRAWSURFACE7, LPDIRECT3DDEVICE7*);
tCreateDevice o_CreateDevice = nullptr;
using tCreateVB = HRESULT(STDMETHODCALLTYPE*)(IDirect3D7*, LPD3DVERTEXBUFFERDESC, LPDIRECT3DVERTEXBUFFER7*, DWORD);
tCreateVB o_CreateVB = nullptr;

const char* nome_dispositivo(REFCLSID c)
{
	if (c == IID_TNL) return "TnL HAL (trasformazioni sulla scheda video)";
	if (c == IID_HAL) return "HAL";
	if (c == IID_RGB) return "RGB (software)";
	return "altro";
}

HRESULT STDMETHODCALLTYPE mio_CreateDevice(IDirect3D7* d3d, REFCLSID c, LPDIRECTDRAWSURFACE7 s, LPDIRECT3DDEVICE7* dev)
{
	HRESULT hr = o_CreateDevice(d3d, c, s, dev);
	auto m = misura_texture(s);
	scrivi("CreateDevice %s sulla superficie %lux%lu: 0x%08lX", nome_dispositivo(c), m.first, m.second, hr);
	if (SUCCEEDED(hr) && dev != nullptr && *dev != nullptr)
		aggancia_dispositivo(*dev);
	return hr;
}

HRESULT STDMETHODCALLTYPE mio_CreateVB(IDirect3D7* d3d, LPD3DVERTEXBUFFERDESC desc, LPDIRECT3DVERTEXBUFFER7* vb, DWORD f)
{
	++g_vb_creati;
	if (desc != nullptr)
		scrivi("CreateVertexBuffer %lu vertici %s", desc->dwNumVertices, fvf_testo(desc->dwFVF).c_str());
	return o_CreateVB(d3d, desc, vb, f);
}

// --- IDirectDraw7::QueryInterface -----------------------------------------------------------------------------------

using tQI = HRESULT(STDMETHODCALLTYPE*)(IUnknown*, REFIID, void**);
tQI o_dd_qi = nullptr;

HRESULT STDMETHODCALLTYPE mio_dd_qi(IUnknown* dd, REFIID iid, void** out)
{
	HRESULT hr = o_dd_qi(dd, iid, out);
	if (iid == IID_D3D7 && SUCCEEDED(hr) && out != nullptr && *out != nullptr) {
		if (void* p = sostituisci(*out, 4, reinterpret_cast<void*>(&mio_CreateDevice)))
			o_CreateDevice = reinterpret_cast<tCreateDevice>(p);
		if (void* p = sostituisci(*out, 5, reinterpret_cast<void*>(&mio_CreateVB)))
			o_CreateVB = reinterpret_cast<tCreateVB>(p);
		scrivi("IDirect3D7 ottenuto, CreateDevice %s", o_CreateDevice ? "agganciato" : "NON agganciato");
	}
	return hr;
}

} // namespace

// dllmain.cpp, appena il client ha creato DirectDraw7
void diagnosi_d3d_directdraw(void* dd)
{
	if (!g_acceso || dd == nullptr)
		return;
	if (void* p = sostituisci(dd, 0, reinterpret_cast<void*>(&mio_dd_qi)))
		o_dd_qi = reinterpret_cast<tQI>(p);
	scrivi("DirectDraw7 %p: QueryInterface %s", dd, o_dd_qi ? "agganciata" : "NON agganciata");
}

void diagnosi_d3d_avvio()
{
	DWORD n = GetModuleFileNameA(nullptr, g_cartella, MAX_PATH);
	while (n > 0 && g_cartella[n - 1] != '\\' && g_cartella[n - 1] != '/')
		--n;
	g_cartella[n] = '\0';
	char ini[MAX_PATH];
	sprintf_s(ini, "%sprojectnt_diagnosi.ini", g_cartella); // file solo locale: il patcher non lo distribuisce
	if (GetPrivateProfileIntA("diagnosi", "d3d", 0, ini) == 0)
		return;
	char nome[MAX_PATH];
	sprintf_s(nome, "%sprojectnt_d3d.log", g_cartella);
	g_log = _fsopen(nome, "w", _SH_DENYWR);
	g_acceso = true;
	g_periodo_inizio = GetTickCount();
	scrivi("Diagnosi Direct3D accesa (Ctrl+Shift+D nel gioco = scrivi la scena successiva)");
	pnt_log("diagnosi_d3d: accesa, resoconto in projectnt_d3d.log");
}
