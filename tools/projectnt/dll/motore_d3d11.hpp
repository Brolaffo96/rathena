// Project NT: motore nuovo in Direct3D 11 (traduttore di DirectDraw 7 / Direct3D 7, 08/12/2026).
//
// Il client 2022 disegna con DirectDraw 7 e Direct3D 7 (oggi tradotti in DX11 da dgVoodoo). Il traduttore nostro
// prende il posto di dgVoodoo: quando il client chiama DirectDrawCreateEx gli diamo oggetti nostri (questi) che
// fanno le stesse cose con Direct3D 11. Primo obiettivo: lo stesso identico disegno di oggi. Poi, sopra, luci e ombre.
//
// Fa solo quello che il client usa davvero (inventario dell'08/12/2026 in tools/projectnt/client/note_dll.md):
// finestra (mai schermo intero), bersaglio 3D fuori schermo + z-buffer, presentazione con Blt sulla primaria,
// texture in memoria riempite con Lock (anche da un altro thread), DrawPrimitive con vertici gia' proiettati.
//
// Solo dove lo si accende: projectnt_diagnosi.ini accanto all'eseguibile (solo locale, mai nel patcher) con
//     [motore]
//     d3d11 = 1
//     vsync = 1      (0 = niente attesa del monitor)
// Se Direct3D 11 non parte, il client usa DirectDraw come prima (dgVoodoo).
#pragma once

#include "projectnt.hpp"

#include <ddraw.h>
#include <d3d.h>
#include <d3d11_1.h>

#include <string>
#include <vector>

namespace motore {

// --- GPU (un solo dispositivo Direct3D 11 per tutto il gioco) --------------------------------------------------------

struct Gpu {
	ID3D11Device* dev = nullptr;
	ID3D11DeviceContext* ctx = nullptr;
	ID3D11DeviceContext1* ctx1 = nullptr; // ClearView (Windows 8 e dopo); puo' mancare
	IDXGISwapChain* swap = nullptr;
	HWND finestra = nullptr;
	UINT sw = 0, sh = 0;
	int vsync = 1;
	unsigned generazione = 0; // cresce quando qualcuno fuori dal dispositivo cambia il contesto (strato): il
	                          // dispositivo allora dimentica gli stati che credeva impostati
	CRITICAL_SECTION cs; // il contesto di Direct3D 11 non si usa da due thread insieme
};
extern Gpu g;

struct BloccoGpu {
	BloccoGpu() { EnterCriticalSection(&g.cs); }
	~BloccoGpu() { LeaveCriticalSection(&g.cs); }
};

bool gpu_avvia(); // crea il dispositivo (una volta); false se Direct3D 11 non c'e'
bool risorse_avvia(); // motore_dispositivo.cpp: shader e buffer (chiamata da gpu_avvia)
void log_una_volta(const char* chiave, const char* fmt, ...);
std::string guid_testo(REFIID i);

// metodo che il client non usava nell'inventario: lo si scrive nel log una volta, cosi' si sa cosa manca
#define NON_FATTO(nome, ritorno) 	do { log_una_volta(nome, "%s non fatto (il client l'ha chiamato)", nome); return ritorno; } while (0)

// --- Formati dei pixel ------------------------------------------------------------------------------------------------

enum Formato { F_NESSUNO, F_X8R8G8B8, F_A8R8G8B8, F_R5G6B5, F_X1R5G5B5, F_A1R5G5B5, F_A4R4G4B4, F_Z16, F_Z24, F_Z32 };

Formato formato_da(const DDPIXELFORMAT& p);
void pixel_format(Formato f, DDPIXELFORMAT& p);
int byte_per_pixel(Formato f);
bool e_z(Formato f);
uint32_t in_bgra(Formato f, uint32_t v);  // pixel del client -> BGRA a 32 bit (come D3DCOLOR)
uint32_t da_bgra(Formato f, uint32_t c);  // BGRA a 32 bit -> pixel del client

// --- Oggetti DirectDraw ----------------------------------------------------------------------------------------------

#define PNT_IUNKNOWN \
	STDMETHOD(QueryInterface)(REFIID riid, LPVOID* out) override; \
	STDMETHOD_(ULONG, AddRef)() override; \
	STDMETHOD_(ULONG, Release)() override;

class Clipper : public IDirectDrawClipper {
public:
	PNT_IUNKNOWN
	STDMETHOD(GetClipList)(LPRECT, LPRGNDATA, LPDWORD) override;
	STDMETHOD(GetHWnd)(HWND*) override;
	STDMETHOD(Initialize)(LPDIRECTDRAW, DWORD) override;
	STDMETHOD(IsClipListChanged)(BOOL*) override;
	STDMETHOD(SetClipList)(LPRGNDATA, DWORD) override;
	STDMETHOD(SetHWnd)(DWORD, HWND) override;

	volatile LONG rif = 1;
	HWND finestra = nullptr;
};

enum Genere {
	G_PRIMARIA,  // lo schermo: non ha pixel nostri, un Blt su di lei = presentazione
	G_BERSAGLIO, // dove disegna la GPU (bersaglio 3D, anche texture usate come bersaglio): pixel sulla GPU
	G_ZBUFFER,   // z-buffer: solo sulla GPU
	G_TEXTURE,   // texture: pixel nella memoria (il client li scrive con Lock), copiati sulla GPU quando servono
	G_SISTEMA,   // superficie fuori schermo in memoria (copie dello schermo): solo memoria
};

class Superficie : public IDirectDrawSurface7 {
public:
	Superficie(Genere genere, Formato formato, DWORD larghezza, DWORD altezza, DWORD caps, DWORD caps2);
	~Superficie();

	PNT_IUNKNOWN
	STDMETHOD(AddAttachedSurface)(LPDIRECTDRAWSURFACE7) override;
	STDMETHOD(AddOverlayDirtyRect)(LPRECT) override;
	STDMETHOD(Blt)(LPRECT, LPDIRECTDRAWSURFACE7, LPRECT, DWORD, LPDDBLTFX) override;
	STDMETHOD(BltBatch)(LPDDBLTBATCH, DWORD, DWORD) override;
	STDMETHOD(BltFast)(DWORD, DWORD, LPDIRECTDRAWSURFACE7, LPRECT, DWORD) override;
	STDMETHOD(DeleteAttachedSurface)(DWORD, LPDIRECTDRAWSURFACE7) override;
	STDMETHOD(EnumAttachedSurfaces)(LPVOID, LPDDENUMSURFACESCALLBACK7) override;
	STDMETHOD(EnumOverlayZOrders)(DWORD, LPVOID, LPDDENUMSURFACESCALLBACK7) override;
	STDMETHOD(Flip)(LPDIRECTDRAWSURFACE7, DWORD) override;
	STDMETHOD(GetAttachedSurface)(LPDDSCAPS2, LPDIRECTDRAWSURFACE7*) override;
	STDMETHOD(GetBltStatus)(DWORD) override;
	STDMETHOD(GetCaps)(LPDDSCAPS2) override;
	STDMETHOD(GetClipper)(LPDIRECTDRAWCLIPPER*) override;
	STDMETHOD(GetColorKey)(DWORD, LPDDCOLORKEY) override;
	STDMETHOD(GetDC)(HDC*) override;
	STDMETHOD(GetFlipStatus)(DWORD) override;
	STDMETHOD(GetOverlayPosition)(LPLONG, LPLONG) override;
	STDMETHOD(GetPalette)(LPDIRECTDRAWPALETTE*) override;
	STDMETHOD(GetPixelFormat)(LPDDPIXELFORMAT) override;
	STDMETHOD(GetSurfaceDesc)(LPDDSURFACEDESC2) override;
	STDMETHOD(Initialize)(LPDIRECTDRAW, LPDDSURFACEDESC2) override;
	STDMETHOD(IsLost)() override;
	STDMETHOD(Lock)(LPRECT, LPDDSURFACEDESC2, DWORD, HANDLE) override;
	STDMETHOD(ReleaseDC)(HDC) override;
	STDMETHOD(Restore)() override;
	STDMETHOD(SetClipper)(LPDIRECTDRAWCLIPPER) override;
	STDMETHOD(SetColorKey)(DWORD, LPDDCOLORKEY) override;
	STDMETHOD(SetOverlayPosition)(LONG, LONG) override;
	STDMETHOD(SetPalette)(LPDIRECTDRAWPALETTE) override;
	STDMETHOD(Unlock)(LPRECT) override;
	STDMETHOD(UpdateOverlay)(LPRECT, LPDIRECTDRAWSURFACE7, LPRECT, DWORD, LPDDOVERLAYFX) override;
	STDMETHOD(UpdateOverlayDisplay)(DWORD) override;
	STDMETHOD(UpdateOverlayZOrder)(DWORD, LPDIRECTDRAWSURFACE7) override;
	STDMETHOD(GetDDInterface)(LPVOID*) override;
	STDMETHOD(PageLock)(DWORD) override;
	STDMETHOD(PageUnlock)(DWORD) override;
	STDMETHOD(SetSurfaceDesc)(LPDDSURFACEDESC2, DWORD) override;
	STDMETHOD(SetPrivateData)(REFGUID, LPVOID, DWORD, DWORD) override;
	STDMETHOD(GetPrivateData)(REFGUID, LPVOID, LPDWORD) override;
	STDMETHOD(FreePrivateData)(REFGUID) override;
	STDMETHOD(GetUniquenessValue)(LPDWORD) override;
	STDMETHOD(ChangeUniquenessValue)() override;
	STDMETHOD(SetPriority)(DWORD) override;
	STDMETHOD(GetPriority)(LPDWORD) override;
	STDMETHOD(SetLOD)(DWORD) override;
	STDMETHOD(GetLOD)(LPDWORD) override;

	// --- nostro ---
	volatile LONG rif = 1;
	Genere genere;
	Formato formato;
	DWORD larghezza, altezza, caps, caps2;
	int bpp;      // byte per pixel
	LONG passo;   // byte per riga della memoria
	bool memoria_vera; // i pixel veri stanno in memoria (G_TEXTURE, G_SISTEMA); per gli altri la memoria e' una copia

	// memoria: un vettore; diventa una DIB di Windows solo al primo GetDC (assicura_dib)
	uint8_t* pixel = nullptr;
	std::vector<uint8_t> pixel_vettore;
	HBITMAP dib = nullptr;
	HDC dc = nullptr;
	HGDIOBJ dc_prima = nullptr;

	bool ha_sporco = false; // parte della memoria da mandare alla GPU
	RECT sporco = {};
	bool gpu_nuova = false; // la GPU ha cambiato i pixel dopo l'ultima lettura: Lock e GetDC li rileggono
	ID3D11Texture2D* tex = nullptr;
	ID3D11Texture2D* lettura = nullptr; // copia in memoria per rileggere la GPU (staging)
	ID3D11ShaderResourceView* srv = nullptr;
	ID3D11RenderTargetView* rtv = nullptr;
	ID3D11DepthStencilView* dsv = nullptr;

	Superficie* z = nullptr; // z-buffer attaccato
	Superficie* retro = nullptr; // primaria a schermo intero: back buffer (Flip lo presenta)
	Clipper* clipper = nullptr;
	DDCOLORKEY ck = {};
	bool ha_ck = false;
	DWORD unicita = 1;
	CRITICAL_SECTION cs;     // memoria (il client riempie le texture anche dal thread che carica)
	RECT lock_rett = {};
	bool lock_scrittura = false;

	bool assicura_memoria();
	bool assicura_dib();
	bool usa_gpu();     // crea la texture Direct3D 11 e manda le parti sporche (con BloccoGpu)
	void leggi_gpu();   // GPU -> memoria (con BloccoGpu)
	void segna_sporco(const RECT& r);
	void descrivi(DDSURFACEDESC2& d);
	RECT tutta() const { RECT r = { 0, 0, static_cast<LONG>(larghezza), static_cast<LONG>(altezza) }; return r; }
	HRESULT riempi(const RECT& r, DWORD colore);
	HRESULT copia_da(Superficie* src, RECT rs, RECT rd, const DDCOLORKEY* chiave);
};

class Direct3D;

class DirectDraw : public IDirectDraw7 {
public:
	PNT_IUNKNOWN
	STDMETHOD(Compact)() override;
	STDMETHOD(CreateClipper)(DWORD, LPDIRECTDRAWCLIPPER*, IUnknown*) override;
	STDMETHOD(CreatePalette)(DWORD, LPPALETTEENTRY, LPDIRECTDRAWPALETTE*, IUnknown*) override;
	STDMETHOD(CreateSurface)(LPDDSURFACEDESC2, LPDIRECTDRAWSURFACE7*, IUnknown*) override;
	STDMETHOD(DuplicateSurface)(LPDIRECTDRAWSURFACE7, LPDIRECTDRAWSURFACE7*) override;
	STDMETHOD(EnumDisplayModes)(DWORD, LPDDSURFACEDESC2, LPVOID, LPDDENUMMODESCALLBACK2) override;
	STDMETHOD(EnumSurfaces)(DWORD, LPDDSURFACEDESC2, LPVOID, LPDDENUMSURFACESCALLBACK7) override;
	STDMETHOD(FlipToGDISurface)() override;
	STDMETHOD(GetCaps)(LPDDCAPS, LPDDCAPS) override;
	STDMETHOD(GetDisplayMode)(LPDDSURFACEDESC2) override;
	STDMETHOD(GetFourCCCodes)(LPDWORD, LPDWORD) override;
	STDMETHOD(GetGDISurface)(LPDIRECTDRAWSURFACE7*) override;
	STDMETHOD(GetMonitorFrequency)(LPDWORD) override;
	STDMETHOD(GetScanLine)(LPDWORD) override;
	STDMETHOD(GetVerticalBlankStatus)(LPBOOL) override;
	STDMETHOD(Initialize)(GUID*) override;
	STDMETHOD(RestoreDisplayMode)() override;
	STDMETHOD(SetCooperativeLevel)(HWND, DWORD) override;
	STDMETHOD(SetDisplayMode)(DWORD, DWORD, DWORD, DWORD, DWORD) override;
	STDMETHOD(WaitForVerticalBlank)(DWORD, HANDLE) override;
	STDMETHOD(GetAvailableVidMem)(LPDDSCAPS2, LPDWORD, LPDWORD) override;
	STDMETHOD(GetSurfaceFromDC)(HDC, LPDIRECTDRAWSURFACE7*) override;
	STDMETHOD(RestoreAllSurfaces)() override;
	STDMETHOD(TestCooperativeLevel)() override;
	STDMETHOD(GetDeviceIdentifier)(LPDDDEVICEIDENTIFIER2, DWORD) override;
	STDMETHOD(StartModeTest)(LPSIZE, DWORD, DWORD) override;
	STDMETHOD(EvaluateMode)(DWORD, DWORD*) override;

	volatile LONG rif = 1;
	HWND finestra = nullptr;
	Direct3D* d3d = nullptr;
};

void presenta_su(Superficie* src, HWND finestra);
void strato_componi(ID3D11Texture2D* retro, UINT larghezza, UINT altezza); // motore_strato.cpp
Direct3D* crea_direct3d(DirectDraw* dd);  // motore_dispositivo.cpp

// motore_luci.cpp: dati del mondo per lo shader, una volta per fotogramma (cbuffer Mondo, register b1, in
// motore_shader.hlsl: stesso ordine e stesse misure)
const int MAX_LUCI = 64;
const int MAX_VETRI = 16;
struct Mondo {
	float inv[3][4];   // inversa della parte 3x3 della vista (righe)
	float trasl[4];    // traslazione della vista
	float proiez[4];   // hpc, vpc, xoffset, yoffset
	int info[4];       // [0] 0 spente, 1 prova A, 2 luci vere; [1] quante luci; [2] debug; [3] 1 = passata prima
	                   // dell'interfaccia (la notte scurisce anche i pixel senza tipo, es. il cielo)
	float regola[4];   // forza, forza sul terreno, tempo in secondi, notte (0 giorno - 1 notte, sfuma)
	float regola2[4];  // [0] quanto colore resta alla luce (0 = bianca, 1 = colore pieno); lightmap del terreno di
	                   // Gravity: [1] peso delle ombre, [2] peso della luce colorata
	float ambiente[4]; // luce della mappa sugli sprite (rgb, 1 = come Gravity), [3] peso della voce
	float sole[5][4];  // ombre del sole (fase 4): righe 0-2 dal mondo alla mappa delle ombre (u, v, profondita');
	                   // [3] forza, spostamento lungo la normale, texel, 1 = mappa pronta in questo fotogramma;
	                   // [4] direzione verso il sole
	float luci_pos[MAX_LUCI][4]; // x, y, z, raggio
	float luci_col[MAX_LUCI][4]; // r, g, b, fuoco (> 0 = tremola, fase; 0 = fissa; < 0 = di Gravity, non sul terreno)
	// lampioni accesi di notte (13/12/2026): punto della lampada (x, y, z) e quanto e' accesa (0-1), i piu' vicini;
	// nella passata finale il vetro chiaro intorno si accende e si disegna l'alone. info2[0] = quanti
	float vetri[MAX_VETRI][4];
	float vetri_col[MAX_VETRI][4]; // colore della lampada (rgb), [3] libero
	int info2[4];
};
bool luci_mondo(Mondo& m);
bool motore_vetro(const void* superficie); // la texture e' il vetro di un lampione (motore_luci.cpp)
// per ogni luce di Mondo (stesso ordine): true = luce piccola senza ombra (candele, riga P con l'opzione 4), illumina
// sempre come quelle di Gravity; la scrive luci_mondo, la legge ombre_punti (motore_dispositivo.cpp)
extern bool g_luci_senza_ombra[MAX_LUCI];
extern float g_luci_ombra_y[MAX_LUCI]; // y da cui parte l'ombra della luce (NAN = dalla luce)
extern bool g_ombre_gravita; // mappe di ombre_dipinte: anche le luci di Gravity fanno l'ombra di personaggi e mostri
// per ogni luce di Mondo: oggetto dell'RSW della sua lampada (righe P), -1 = nessuno. Nell'ombra di quella luce la
// lampada non c'e': la luce sta dentro la lampada (vetro, telaio, palo), che altrimenti farebbe ombre enormi a raggiera
extern int g_luci_oggetto[MAX_LUCI];
// per ogni luce di Mondo: true = luce di un'area a terra (Fire Wall, Sanctuary...): prende un posto delle ombre prima
// dei fuochi (al massimo AREE_POSTI), cosi' personaggi e mostri nell'area fanno sempre l'ombra (motore_luci.cpp)
extern bool g_luci_area[MAX_LUCI];
// per ogni luce di Mondo: true = si muove a ogni fotogramma (spiriti di Sight e Ruwach): illumina, senza ombra
extern bool g_luci_mobile[MAX_LUCI];
void luci_effetto(uint16_t skill, const void* effetto, const float* pos); // motore_luci.cpp: effetto di una skill con luce
void luci_spirito(int effetto, const void* attore, const float* piedi, const float* w); // motore_luci.cpp: un pezzo di uno spirito visto
bool luci_passata(Superficie* src, ID3D11Texture2D* retro); // motore_dispositivo.cpp: passata finale delle luci
void misura_presenta(); // motore_dispositivo.cpp: misura dei tempi (luci_diario = 5), subito prima di Present
void misura_punto(int k); // 0 = inizio di presenta_su, 1 = dopo Present
void luci_prima_2d(Superficie* s, const RECT& r);  // pezzo 2D in arrivo: prima la passata delle luci (fase 2)
void luci_segna_2d(Superficie* s, const RECT& r, int origine);            // pixel scritti senza Direct3D: niente luce

// i GUID (ddraw.h e d3d.h li dichiarano soltanto: la definizione sta in dxguid.lib)
extern const GUID IID_DD7, IID_DD1, IID_SUP7, IID_D3D7, IID_DEV7, IID_TNL, IID_HAL, IID_RGB, IID_UNK;

} // namespace motore

// dllmain.cpp
HDC motore_strato_inizio(int larghezza, int altezza); // motore_strato.cpp: nullptr = motore spento, si usa GetDC
void motore_strato_fine();
void motore_strato_avvio(bool acceso, bool tieni, bool misura);
void motore_luci_avvio(bool prova, const std::string& cartella);
bool motore_luci_debug(); // [motore] luci_debug in projectnt_diagnosi.ini: vista dei tipi e diario // motore_luci.cpp
bool motore_luci_attive();
int motore_luci_mappa(); // numero della mappa caricata (cambia a ogni cambio di mappa)
int motore_alone_fuochi(); // voce Fire halo, 0-100
int motore_nebbia();       // voce Fog, 0-100 (nebbia delle mappe di Gravity)
int motore_luci_diario_livello(); // 2 = disegni stesi sul terreno (aloni, ombre a disco)
bool motore_luci_diario(); // [motore] luci_diario = 1: tipi di disegno del mondo nel log (fase 3a)
bool motore_luci_servono(); // luci accese o notte in corso: serve la passata (motore_luci.cpp)
bool motore_d3d11_acceso();
HRESULT motore_d3d11_crea(void** dd);
void motore_d3d11_avvio();
void motore_d3d11_fotogramma(); // presenta_su: un fotogramma mostrato
void motore_d3d11_fine();       // uscita normale dal gioco
void motore_d3d11_in_gioco();   // pacchetti.cpp: il personaggio e' entrato in una mappa

namespace motore {
// motore_dispositivo.cpp: modelli della mappa per le ombre (fase 4c), all'apertura dell'RSW
void motore_ombre_rsw(const void* dati, size_t n, int mappa);
}
