// Project NT: estensione del client (projectnt.dll): avvio, log, aggancio delle funzioni e disegno sopra il gioco.
//
// Come arriva nel gioco: la patch WARP CustomDLL aggiunge projectnt.dll alla tabella degli import dell'eseguibile
// (tools/projectnt/client/crea_eseguibile.py --dll), cosi' Windows la carica da solo prima che il gioco parta.
// Niente programmi esterni che la "iniettano" (come faceva SimpleROHook): meno problemi con gli antivirus.
//
// Moduli (un file per funzione nuova, elenco in projectnt.hpp):
// - schede_skill.cpp: la finestra delle skill rifa' le schede quando cambia la classe.
// - caccia.cpp: l'avanzamento delle quest di caccia segue il personaggio (a ogni fotogramma).
// - pacchetti.cpp: pacchetti fra il server e la DLL (stretta di mano, @pntping).
// - celle.cpp: celle verdi/rosse sul terreno mentre si sceglie dove mettere il negozio.
//
// Cosa fa questo file:
// - scrive projectnt_dll.log accanto all'eseguibile (cosa e' riuscito e cosa no);
// - intercetta DirectDrawCreateEx (il client 2022 disegna con DirectDraw 7, tradotto da dgVoodoo in DX11/12);
// - quando il client crea la superficie principale (lo schermo), si aggancia a Flip e Blt, cioe' al momento in cui
//   ogni fotogramma finito va sullo schermo, e ci scrive sopra una riga "Project NT DLL - xx FPS".
// Se la riga compare e gli FPS cambiano, sappiamo disegnare sopra il gioco a ogni fotogramma: e' la base per il
// pannello delle impostazioni, il font della chat, le celle del mercato, ecc.
//
// Compilazione: Visual Studio 2022, projectnt_dll.vcxproj, Release / Win32 (il client e' a 32 bit).
#include "projectnt.hpp"

#include <ddraw.h>
#include <psapi.h>

#include <share.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace {
const char* VERSIONE = "0.6";
FILE* g_log = nullptr;

// Avviso sullo schermo (pnt_avviso): testo e fino a quando resta (GetTickCount)
char g_avviso[256] = {};
DWORD g_avviso_fine = 0;
}

const char* pnt_versione()
{
	return VERSIONE;
}

void pnt_avviso(const char* testo, int ms)
{
	strncpy_s(g_avviso, testo, _TRUNCATE);
	g_avviso_fine = GetTickCount() + static_cast<DWORD>(ms);
}

void pnt_log(const char* fmt, ...)
{
	if (g_log == nullptr)
		return;
	SYSTEMTIME t;
	GetLocalTime(&t);
	fprintf(g_log, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
	va_list ap;
	va_start(ap, fmt);
	vfprintf(g_log, fmt, ap);
	va_end(ap);
	fputc('\n', g_log);
	fflush(g_log);
}

void* pnt_aggancia(uintptr_t indirizzo, const uint8_t* attesi, size_t n, void* nuova, const char* nome)
{
	auto codice = reinterpret_cast<uint8_t*>(indirizzo);
	if (n < 5 || memcmp(codice, attesi, n) != 0) {
		pnt_log("%s: byte inattesi a 0x%08X, modulo spento (eseguibile diverso?)", nome, static_cast<unsigned>(indirizzo));
		return nullptr;
	}
	// "trampolino": i byte originali e poi un salto al resto della funzione
	auto tramp = static_cast<uint8_t*>(VirtualAlloc(nullptr, n + 5, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	if (tramp == nullptr)
		return nullptr;
	memcpy(tramp, codice, n);
	tramp[n] = 0xE9;
	*reinterpret_cast<int32_t*>(tramp + n + 1) = static_cast<int32_t>(indirizzo + n - reinterpret_cast<uintptr_t>(tramp + n + 5));

	DWORD vecchia;
	if (!VirtualProtect(codice, n, PAGE_EXECUTE_READWRITE, &vecchia)) {
		VirtualFree(tramp, 0, MEM_RELEASE);
		return nullptr;
	}
	codice[0] = 0xE9;
	*reinterpret_cast<int32_t*>(codice + 1) = static_cast<int32_t>(reinterpret_cast<uintptr_t>(nuova) - (indirizzo + 5));
	for (size_t i = 5; i < n; ++i)
		codice[i] = 0x90;
	VirtualProtect(codice, n, vecchia, &vecchia);
	FlushInstructionCache(GetCurrentProcess(), codice, n);
	pnt_log("%s: agganciata (0x%08X)", nome, static_cast<unsigned>(indirizzo));
	return tramp;
}

// Chiusura del gioco (09/12/2026): con Alt+F4 il gioco si chiudeva con un errore dentro NvMemMapStorage.dll (driver
// NVIDIA), mentre Windows scaricava le DLL dopo exit(); poi anche dentro nvwgf2um.dll (driver), mentre exit() chiamava
// i distruttori del client. Il client ha gia' salvato tutto prima di exit(): all'inizio di exit() (atexit registrato
// dopo l'avvio del client, al primo fotogramma, quindi il primo a partire) si chiude il processo subito.
bool g_chiuso = false;
void __cdecl chiusura_veloce()
{
	if (g_chiuso)
		return;
	g_chiuso = true;
	motore_d3d11_fine();
	pnt_log("Chiusura");
	if (g_log != nullptr)
		fclose(g_log);
	g_log = nullptr;
	TerminateProcess(GetCurrentProcess(), 0);
}

namespace {

HFONT g_font = nullptr;

void apri_log()
{
	char percorso[MAX_PATH];
	DWORD n = GetModuleFileNameA(nullptr, percorso, MAX_PATH);
	while (n > 0 && percorso[n - 1] != '\\' && percorso[n - 1] != '/')
		--n;
	percorso[n] = '\0';
	strcat_s(percorso, "projectnt_dll.log");
	g_log = _fsopen(percorso, "w", _SH_DENYWR); // leggibile anche a gioco aperto
}

// Sostituisce la voce idx della tabella dei metodi (vtable) di un oggetto COM. Restituisce la funzione di prima.
// La tabella e' condivisa da tutti gli oggetti della stessa classe: chi la usa controlla "this".
void* aggancia_vtable(void* oggetto, int idx, void* nuova)
{
	void** vt = *reinterpret_cast<void***>(oggetto);
	if (vt[idx] == nuova)
		return nullptr; // gia' agganciata
	DWORD vecchia_protezione;
	if (!VirtualProtect(&vt[idx], sizeof(void*), PAGE_EXECUTE_READWRITE, &vecchia_protezione))
		return nullptr;
	void* prima = vt[idx];
	vt[idx] = nuova;
	VirtualProtect(&vt[idx], sizeof(void*), vecchia_protezione, &vecchia_protezione);
	return prima;
}

// --- Disegno sopra il gioco ---------------------------------------------------------------------------------------

IDirectDrawSurface7* g_schermo = nullptr; // superficie principale
bool g_intero_classico = false;
LARGE_INTEGER g_freq = {}, g_inizio_conteggio = {};
int g_fotogrammi = 0, g_fps = 0;
bool g_primo_disegno = true;

void disegna_sopra(IDirectDrawSurface7* superficie)
{
	if (superficie == nullptr)
		return;

	// FPS: fotogrammi contati in ogni secondo
	LARGE_INTEGER ora;
	QueryPerformanceCounter(&ora);
	++g_fotogrammi;
	if (ora.QuadPart - g_inizio_conteggio.QuadPart >= g_freq.QuadPart) {
		g_fps = g_fotogrammi;
		g_fotogrammi = 0;
		g_inizio_conteggio = ora;
	}

	DDSURFACEDESC2 desc = {};
	desc.dwSize = sizeof(desc);
	int larghezza = 800, altezza = 600;
	if (SUCCEEDED(superficie->GetSurfaceDesc(&desc))) {
		if (g_intero_classico && (desc.dwFlags & DDSD_WIDTH) && (desc.dwFlags & DDSD_HEIGHT))
			motore_classico_fotogramma(desc.dwWidth, desc.dwHeight);
		if (desc.dwFlags & DDSD_WIDTH)
			larghezza = static_cast<int>(desc.dwWidth);
		if (desc.dwFlags & DDSD_HEIGHT)
			altezza = static_cast<int>(desc.dwHeight);
	}

	// motore Direct3D 11: strato a parte (motore_strato.cpp), senza rileggere il fotogramma dalla GPU
	HDC dc = motore_strato_inizio(larghezza, altezza);
	bool strato = dc != nullptr;
	HRESULT hr = strato ? DD_OK : superficie->GetDC(&dc);
	if (FAILED(hr)) {
		if (g_primo_disegno)
			pnt_log("GetDC sulla superficie non riuscito (0x%08lX): niente scritta", hr);
		g_primo_disegno = false;
		return;
	}
	if (g_primo_disegno) {
		pnt_log("Primo disegno sopra il gioco riuscito (larghezza %d)", larghezza);
		g_primo_disegno = false;
	}

	char testo[96];
	sprintf_s(testo, "Project NT DLL %s - %d FPS", VERSIONE, g_fps);
	HGDIOBJ font_prima = SelectObject(dc, g_font);
	SetBkMode(dc, TRANSPARENT);
	SIZE dim;
	GetTextExtentPoint32A(dc, testo, static_cast<int>(strlen(testo)), &dim);
	int x = (larghezza - dim.cx) / 2, y = 4;
	if (pnt_impostazione("riga_dll") != 0) { // Project NT Settings > Interface
		pnt_strato_area(x - 2, y - 2, x + dim.cx + 3, y + dim.cy + 3); // prima di disegnare (motore_strato.cpp)
		SetTextColor(dc, RGB(0, 0, 0));
		TextOutA(dc, x + 1, y + 1, testo, static_cast<int>(strlen(testo)));
		SetTextColor(dc, RGB(255, 210, 60));
		TextOutA(dc, x, y, testo, static_cast<int>(strlen(testo)));
	} else
		dim.cy = -4; // l'avviso va in cima
	if (g_avviso[0] != '\0' && static_cast<int>(g_avviso_fine - GetTickCount()) > 0) {
		int n = static_cast<int>(strlen(g_avviso));
		GetTextExtentPoint32A(dc, g_avviso, n, &dim);
		x = (larghezza - dim.cx) / 2;
		y += dim.cy + 4;
		pnt_strato_area(x - 2, y - 2, x + dim.cx + 3, y + dim.cy + 3);
		SetTextColor(dc, RGB(0, 0, 0));
		TextOutA(dc, x + 1, y + 1, g_avviso, n);
		SetTextColor(dc, RGB(120, 230, 255));
		TextOutA(dc, x, y, g_avviso, n);
	}
	minimappa_disegna(dc, larghezza, g_fps); // minimappa.cpp: FPS / ping / ora sotto la minimappa
	icone_buff_disegna(dc, larghezza, altezza); // icone_buff.cpp: icone dei buff (scheda Buffs)
	schede_inventario_disegna(dc); // schede_inventario.cpp: nome della scheda dell'inventario sotto il mouse
	junk_fotogramma(); // junk.cpp: Junk nella vendita agli NPC quando se ne apre una
	SelectObject(dc, font_prima);
	telecamera_disegna(dc); // telecamera.cpp: prova della telecamera (solo con projectnt_diagnosi.ini)
	interfaccia_disegna(dc, larghezza, altezza); // finestre nostre (catalogo, conferma)
	if (strato)
		motore_strato_fine();
	else
		superficie->ReleaseDC(dc);
}

// Lavori da fare a ogni fotogramma (moduli). Il fotogramma appena disegnato sta per andare sullo schermo: quello
// che si cambia qui si vede dal fotogramma dopo.
// Memoria del processo (09/12/2026): il gioco e' a 32 bit; il driver NVIDIA (NvMemMapStorage.dll, cache degli shader)
// mappa file da 512 MB e si chiudeva con 0xc0000005 se non trovava un blocco libero abbastanza grande. Ogni 60 s nel log:
// memoria usata dal processo, libera e il blocco libero piu' grande.
} // namespace

void memoria_nel_log()
{
	SYSTEM_INFO si;
	GetSystemInfo(&si);
	uintptr_t p = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
	uintptr_t fine = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
	unsigned long long libera = 0, usata = 0, blocco = 0;
	MEMORY_BASIC_INFORMATION mbi;
	while (p < fine && VirtualQuery(reinterpret_cast<void*>(p), &mbi, sizeof(mbi)) == sizeof(mbi)) {
		if (mbi.State == MEM_FREE) {
			libera += mbi.RegionSize;
			if (mbi.RegionSize > blocco) blocco = mbi.RegionSize;
		} else
			usata += mbi.RegionSize;
		p = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
	}
	// oggetti GDI e USER del processo: Windows ne permette al massimo 10.000 per tipo (14/12/2026)
	PROCESS_MEMORY_COUNTERS_EX pmc = {};
	pmc.cb = sizeof(pmc);
	K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc));
	pnt_log("memoria: spazio %llu MB, usata %llu MB (privata %llu MB), libera %llu MB, blocco libero piu' grande %llu MB; "
		"GDI %lu, USER %lu",
		(static_cast<unsigned long long>(fine) + 1) >> 20, usata >> 20,
		static_cast<unsigned long long>(pmc.PrivateUsage) >> 20, libera >> 20, blocco >> 20,
		GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS), GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS));
	if (motore_d3d11_acceso())
		motore_memoria_nel_log();
}

namespace {

void diario_memoria()
{
	static DWORD ultimo = 0;
	DWORD ora = GetTickCount();
	if (ultimo != 0 && ora - ultimo < 60000)
		return;
	ultimo = ora;
	memoria_nel_log();
}

void ogni_fotogramma()
{
	diario_memoria();
	static bool registrata = false;
	if (!registrata) {
		registrata = true;
		crash_avvio();
		using atexit_t = int(__cdecl*)(void(__cdecl*)());
		HMODULE u = GetModuleHandleA("ucrtbase.dll");
		auto f = u ? reinterpret_cast<atexit_t>(GetProcAddress(u, "_crt_atexit")) : nullptr;
		if (f == nullptr || f(&chiusura_veloce) != 0)
			pnt_log("chiusura veloce non registrata");
	}
	caccia_ogni_fotogramma();
}

// IDirectDrawSurface7: Blt = metodo 5, Flip = metodo 11
using tBlt = HRESULT(STDMETHODCALLTYPE*)(IDirectDrawSurface7*, LPRECT, IDirectDrawSurface7*, LPRECT, DWORD, LPDDBLTFX);
using tFlip = HRESULT(STDMETHODCALLTYPE*)(IDirectDrawSurface7*, IDirectDrawSurface7*, DWORD);
tBlt g_blt = nullptr;
tFlip g_flip = nullptr;
bool g_visto_blt = false, g_visto_flip = false;

// In finestra il client copia il fotogramma finito sullo schermo con Blt: si scrive sul fotogramma prima della copia.
HRESULT STDMETHODCALLTYPE mio_blt(IDirectDrawSurface7* self, LPRECT dest, IDirectDrawSurface7* src, LPRECT rsrc, DWORD flags, LPDDBLTFX fx)
{
	if (self == g_schermo && src != nullptr) {
		if (!g_visto_blt) {
			pnt_log("Il client presenta i fotogrammi con Blt");
			g_visto_blt = true;
		}
		ogni_fotogramma();
		disegna_sopra(src);
	}
	return g_blt(self, dest, src, rsrc, flags, fx);
}

// A schermo intero li scambia con Flip: si scrive sul retro (back buffer) prima dello scambio.
HRESULT STDMETHODCALLTYPE mio_flip(IDirectDrawSurface7* self, IDirectDrawSurface7* target, DWORD flags)
{
	if (self == g_schermo) {
		ogni_fotogramma();
		if (!g_visto_flip) {
			pnt_log("Il client presenta i fotogrammi con Flip");
			g_visto_flip = true;
		}
		IDirectDrawSurface7* retro = target;
		DDSCAPS2 caps = {};
		caps.dwCaps = DDSCAPS_BACKBUFFER;
		if (retro == nullptr && SUCCEEDED(self->GetAttachedSurface(&caps, &retro))) {
			disegna_sopra(retro);
			retro->Release();
		} else if (retro != nullptr) {
			disegna_sopra(retro);
		}
	}
	return g_flip(self, target, flags);
}

// IDirectDraw7: CreateSurface = metodo 6
using tCreateSurface = HRESULT(STDMETHODCALLTYPE*)(IDirectDraw7*, LPDDSURFACEDESC2, IDirectDrawSurface7**, IUnknown*);
tCreateSurface g_create_surface = nullptr;

HRESULT STDMETHODCALLTYPE mio_create_surface(IDirectDraw7* self, LPDDSURFACEDESC2 desc, IDirectDrawSurface7** out, IUnknown* esterno)
{
	HRESULT hr = g_create_surface(self, desc, out, esterno);
	if (SUCCEEDED(hr) && desc != nullptr && out != nullptr && *out != nullptr && (desc->dwFlags & DDSD_CAPS) &&
	    (desc->ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE)) {
		g_schermo = *out;
		g_intero_classico = !motore_d3d11_acceso() && (desc->dwFlags & DDSD_BACKBUFFERCOUNT) && desc->dwBackBufferCount;
		pnt_log("Superficie principale creata (back buffer: %lu)",
		           (desc->dwFlags & DDSD_BACKBUFFERCOUNT) ? desc->dwBackBufferCount : 0);
		// una volta sola: se il client ricrea lo schermo, un secondo aggancio sopra quello di un altro modulo
		// (inventario_dd.cpp) farebbe chiamare i due all'infinito
		if (g_blt == nullptr)
		if (void* p = aggancia_vtable(g_schermo, 5, reinterpret_cast<void*>(&mio_blt)))
			g_blt = reinterpret_cast<tBlt>(p);
		if (g_flip == nullptr)
		if (void* p = aggancia_vtable(g_schermo, 11, reinterpret_cast<void*>(&mio_flip)))
			g_flip = reinterpret_cast<tFlip>(p);
		pnt_log("Blt %s, Flip %s", g_blt ? "agganciato" : "NON agganciato", g_flip ? "agganciato" : "NON agganciato");
	}
	return hr;
}

// --- DirectDrawCreateEx (import dell'eseguibile da DDRAW.dll) ------------------------------------------------------

using tDirectDrawCreateEx = HRESULT(WINAPI*)(GUID*, LPVOID*, REFIID, IUnknown*);
tDirectDrawCreateEx g_dd_create_ex = nullptr;

HRESULT WINAPI mio_dd_create_ex(GUID* guid, LPVOID* dd, REFIID iid, IUnknown* esterno)
{
	// motore nuovo (motore_superfici.cpp): oggetti nostri in Direct3D 11 al posto di quelli di DirectDraw; se non parte,
	// DirectDraw come prima
	HRESULT hr = E_FAIL;
	if (motore_d3d11_acceso())
		hr = motore_d3d11_crea(dd);
	if (FAILED(hr))
		hr = g_dd_create_ex(guid, dd, iid, esterno);
	pnt_log("DirectDrawCreateEx chiamata: 0x%08lX%s", hr, motore_d3d11_acceso() ? " (motore Direct3D 11)" : "");
	if (SUCCEEDED(hr) && dd != nullptr && *dd != nullptr) {
		// una volta sola: il client crea DirectDraw piu' volte all'avvio (vedi sopra, Blt e Flip)
		if (g_create_surface == nullptr)
		if (void* p = aggancia_vtable(*dd, 6, reinterpret_cast<void*>(&mio_create_surface)))
			g_create_surface = reinterpret_cast<tCreateSurface>(p);
		pnt_log("CreateSurface %s", g_create_surface ? "agganciato" : "NON agganciato");
		diagnosi_d3d_directdraw(*dd); // diagnosi_d3d.cpp: solo con projectnt_diagnosi.ini [diagnosi] d3d = 1
		inventario_dd_directdraw(*dd); // inventario_dd.cpp: solo con [diagnosi] inventario = 1
	}
	return hr;
}

// Cambia la voce di un import nella tabella degli import (IAT) dell'eseguibile.
bool aggancia_import(const char* dll, const char* funzione, void* nuova, void** prima)
{
	auto base = reinterpret_cast<BYTE*>(GetModuleHandleA(nullptr));
	auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
	auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
	auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if (dir.VirtualAddress == 0)
		return false;
	for (auto imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); imp->Name != 0; ++imp) {
		if (_stricmp(reinterpret_cast<char*>(base + imp->Name), dll) != 0 || imp->OriginalFirstThunk == 0)
			continue;
		auto nomi = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->OriginalFirstThunk);
		auto indirizzi = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
		for (; nomi->u1.AddressOfData != 0; ++nomi, ++indirizzi) {
			if (IMAGE_SNAP_BY_ORDINAL(nomi->u1.Ordinal))
				continue;
			auto nome = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + nomi->u1.AddressOfData);
			if (strcmp(reinterpret_cast<char*>(nome->Name), funzione) != 0)
				continue;
			DWORD vecchia;
			if (!VirtualProtect(&indirizzi->u1.Function, sizeof(void*), PAGE_READWRITE, &vecchia))
				return false;
			*prima = reinterpret_cast<void*>(indirizzi->u1.Function);
			indirizzi->u1.Function = reinterpret_cast<ULONG_PTR>(nuova);
			VirtualProtect(&indirizzi->u1.Function, sizeof(void*), vecchia, &vecchia);
			return true;
		}
	}
	return false;
}

} // namespace

bool pnt_aggancia_iat(void* vera, void* nuova, void** prima)
{
	if (vera == nullptr)
		return false;
	auto base = reinterpret_cast<BYTE*>(GetModuleHandleA(nullptr));
	auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
	auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
	auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if (dir.VirtualAddress == 0)
		return false;
	bool trovata = false;
	for (auto imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); imp->Name != 0; ++imp) {
		for (auto v = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk); v->u1.Function != 0; ++v) {
			if (reinterpret_cast<void*>(v->u1.Function) != vera)
				continue;
			DWORD vecchia;
			if (!VirtualProtect(&v->u1.Function, sizeof(void*), PAGE_READWRITE, &vecchia))
				continue;
			*prima = vera;
			v->u1.Function = reinterpret_cast<ULONG_PTR>(nuova);
			VirtualProtect(&v->u1.Function, sizeof(void*), vecchia, &vecchia);
			trovata = true;
		}
	}
	return trovata;
}

void dll_disegno_avvio()
{
	QueryPerformanceFrequency(&g_freq);
	QueryPerformanceCounter(&g_inizio_conteggio);
	g_font = CreateFontA(-15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_DEFAULT_PRECIS,
	                     CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, "Tahoma");
	bool ok = aggancia_import("DDRAW.dll", "DirectDrawCreateEx", reinterpret_cast<void*>(&mio_dd_create_ex),
	                          reinterpret_cast<void**>(&g_dd_create_ex));
	pnt_log("DirectDrawCreateEx %s", ok ? "agganciata" : "NON trovata negli import");
}

void voci_annunci_avvio(); // voci_annunci.cpp: scheda Announcements di Project NT Settings

// Funzione esportata: serve solo perche' la patch WARP CustomDLL vuole almeno una funzione da importare.
extern "C" int __stdcall PNT_Versione()
{
	return 1;
}

void voci_gameplay_avvio(); // voci_gameplay.cpp: scheda Gameplay delle impostazioni (le usa il server)
void voci_giocatori_avvio(); // voci_giocatori.cpp
void voci_loot_avvio(); // voci_loot.cpp: scheda Loot (le usa il server)
void voci_social_avvio(); // voci_social.cpp: scheda Ignore list (le usa il server)
void voci_meteo_avvio(); // voci_meteo.cpp: Display > Weather & music (le usa il server)
void canzoni_avvio(); // voci_meteo.cpp: musica delle canzoni di Bard e Dancer (dopo oggetti_avvio)
void voci_mostri_avvio(); // voci_mostri.cpp: scheda Monsters (nomi delle skill dei mostri)
void voci_pet_avvio(); // voci_pet.cpp: scheda Monsters (pet e dimensioni di pet e mostri)
void voci_beam_avvio(); // voci_beam.cpp: scheda Beams (beam dei drop, li decide il server)
void voci_buff_avvio(); // voci_buff.cpp: scheda Effects (animazioni delle skill, notte; le usa il server)
void numeri_danno_avvio(); // numeri_danno.cpp: Skill Effects > Damage numbers
void bersaglio_avvio(); // bersaglio.cpp: scheda Targeting (area di clic, Ctrl per attaccare)
void voci_interfaccia_avvio(); // voci_interfaccia.cpp: Interface > cursore, zoom, insegne
void minimappa_avvio(); // minimappa.cpp: Interface > Minimap
void barre_mvp_avvio(); // barre_mvp.cpp: Interface > HP bars
void schede_inventario_avvio(); // schede_inventario.cpp: Interface > Inventory tab icons
void junk_avvio(); // junk.cpp: Interface > Inventory, scheda Junk e vendita agli NPC
void sovrapposizioni_avvio(); // sovrapposizioni.cpp: scheda Overlays (AoE cells, Square, Circle)
void quicken_avvio(); // quicken.cpp: Overlays > Disable Quicken yellow
void icone_buff_avvio(); // icone_buff.cpp: scheda Buffs (icone dei buff)
void lanci_avvio(); // lanci.cpp: scheda Casts (area dei lanci a terra)

BOOL APIENTRY DllMain(HMODULE modulo, DWORD motivo, LPVOID)
{
	if (motivo == DLL_PROCESS_ATTACH) {
		DisableThreadLibraryCalls(modulo);
		apri_log();
		pnt_log("projectnt.dll %s caricata", VERSIONE);
		impostazioni_avvio(); // per prima: le voci di base (gli altri moduli possono aggiungere le loro)
		voci_annunci_avvio();
		voci_gameplay_avvio();
		voci_giocatori_avvio(); // scheda Players (voci_giocatori.cpp)
		voci_loot_avvio(); // scheda Loot (voci_loot.cpp)
		voci_social_avvio(); // scheda Ignore list (voci_social.cpp)
		voci_meteo_avvio(); // Display > Weather & music (voci_meteo.cpp)
		voci_mostri_avvio(); // scheda Monsters (voci_mostri.cpp)
		voci_pet_avvio(); // scheda Monsters: Pets e Monster size (voci_pet.cpp)
		voci_beam_avvio(); // scheda Beams (voci_beam.cpp)
		voci_buff_avvio(); // scheda Effects (voci_buff.cpp)
		numeri_danno_avvio(); // Skill Effects > Damage numbers (numeri_danno.cpp)
		bersaglio_avvio(); // scheda Targeting (bersaglio.cpp)
		voci_interfaccia_avvio(); // Interface: cursore, zoom, insegne (voci_interfaccia.cpp)
		minimappa_avvio(); // Interface > Minimap: misura, FPS / ping / ora (minimappa.cpp)
		barre_mvp_avvio(); // Interface > HP bars: barre grandi degli MVP (barre_mvp.cpp)
		schede_inventario_avvio(); // Interface > Inventory: icone sulle schede (schede_inventario.cpp)
		junk_avvio(); // Interface > Inventory: scheda Junk e Junk nella vendita agli NPC (junk.cpp)
		sovrapposizioni_avvio(); // scheda Overlays: AoE cells, Square, Circle (sovrapposizioni.cpp)
		quicken_avvio(); // Overlays > Disable Quicken yellow (quicken.cpp)
		icone_buff_avvio(); // scheda Buffs: icone dei buff con tempo e cornici (icone_buff.cpp)
		lanci_avvio(); // scheda Casts: area dei lanci a terra (lanci.cpp)
		telecamera_avvio(); // telecamera.cpp: prova della telecamera (solo diagnosi locale)
		diagnosi_d3d_avvio(); // diagnosi_d3d.cpp: prima del disegno (aggancia DirectDraw7 quando nasce)
		inventario_dd_avvio(); // inventario_dd.cpp: tutti i metodi di DirectDraw usati (solo diagnosi locale)
		motore_d3d11_avvio(); // motore_superfici.cpp: motore Direct3D 11 (Interface > Graphics engine)
		dll_disegno_avvio();
		schede_skill_avvio();
		menu_esc_avvio();
		pacchetti_avvio();
		celle_avvio();
		oggetti_avvio();
		canzoni_avvio(); // dopo oggetti_avvio: aggancia CFile::Open (voci_meteo.cpp)
		chat_avvio(); // finestra della chat (chat.cpp)
		chi_vende_avvio(); // pulsanti Who sells / Who buys sotto la finestra delle informazioni di un oggetto
		conferma_avvio();
		ridisegno_avvio();
		profilo_avvio();
	} else if (motivo == DLL_PROCESS_DETACH && !g_chiuso) {
		motore_d3d11_fine(); // motore_superfici.cpp: l'avvio col motore nuovo e' andato bene
		pnt_log("Chiusura");
		if (g_log != nullptr)
			fclose(g_log);
	}
	return TRUE;
}
