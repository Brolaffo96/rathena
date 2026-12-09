// Project NT: misura di quanto costano le finestre di Gravity (05/12/2026, per gli FPS bassi con l'equipaggiamento
// Ctrl+Q e lo skill tree espanso). Solo diagnosi: si accende con projectnt_diagnosi.ini [diagnosi] profilo = 1 (file solo locale) e scrive ogni
// 3 secondi in projectnt_dll.log.
//
// Come disegna il client (vedi note_dll.md, "Finestre di Gravity"):
// - 0x641660 (UIWindowMgr, a ogni fotogramma) scorre le finestre e per ognuna chiama vtable+0x98 = 0xa8d990;
// - 0xa8d990: se [finestra + 0x58] == 1 ("da ridisegnare") chiama OnDraw (vtable+0x44) e azzera il flag;
// - Invalidate (vtable+0x8c = 0xa934b0) mette [+0x58] = 1 (e lo passa al genitore se e' "composto", [+0x78] == 1).
// Si misura: tempo di 0x641660 per fotogramma, chiamate e tempo di OnDraw per classe, chi chiama Invalidate (contate
// da ridisegno.cpp, che aggancia Invalidate: solo quelle lasciate passare).
#include "projectnt.hpp"

#include <algorithm>
#include <intrin.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#include <map>
#include <string>
#include <vector>

namespace {

constexpr uintptr_t DISEGNA_FINESTRE = 0x641660;
const uint8_t DISEGNA_FINESTRE_BYTE[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x24 };
constexpr uintptr_t CHIAMA_ONDRAW = 0xa8d9c0; // mov eax,[edi]; call [eax+0x44]; mov dword [edi+0x58],0
const uint8_t CHIAMA_ONDRAW_BYTE[] = { 0x8b, 0x07, 0xff, 0x50, 0x44, 0xc7, 0x47, 0x58, 0x00, 0x00, 0x00, 0x00 };

using tDisegna = void(__fastcall*)(void*, void*);
tDisegna g_disegna = nullptr;

struct Conto {
	unsigned n = 0;
	LONGLONG tempo = 0;
};
std::map<uintptr_t, Conto> g_ondraw;                                   // vtable -> OnDraw
std::map<std::pair<uintptr_t, uintptr_t>, unsigned> g_inval;           // (vtable, chi chiama) -> volte
LONGLONG g_finestre = 0, g_freq = 1;
unsigned g_fotogrammi = 0;
DWORD g_inizio = 0;

bool leggi_nome(uintptr_t vt, char* b)
{
	__try {
		uintptr_t col = *reinterpret_cast<uintptr_t*>(vt - 4);
		uintptr_t td = *reinterpret_cast<uintptr_t*>(col + 12);
		const char* n = reinterpret_cast<const char*>(td + 8);
		int i = 0;
		for (; i < 63 && n[i]; ++i)
			b[i] = n[i];
		b[i] = 0;
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

constexpr uintptr_t CAMPIONE_NOSTRE = 1; // g_campiona durante il ridisegno delle finestre nostre
constexpr uintptr_t CAMPIONE_TUTTO = 2;  // profilo = 2 (09/12/2026): campioni su tutto il fotogramma, per gli FPS
bool g_tutto = false;

std::string nome_classe(uintptr_t vt)
{
	if (vt == CAMPIONE_NOSTRE)
		return "finestre nostre (catalogo/conferma)";
	if (vt == CAMPIONE_TUTTO)
		return "tutto il resto del fotogramma";
	char b[64];
	if (!leggi_nome(vt, b))
		wsprintfA(b, "%08X", static_cast<unsigned>(vt));
	std::string s = b;
	if (s.rfind(".?AV", 0) == 0)
		s = s.substr(4);
	if (s.size() > 2 && s.compare(s.size() - 2, 2, "@@") == 0)
		s.resize(s.size() - 2);
	return s;
}

// --- Campionatore (05/12/2026): mentre si disegna UIEquipWnd o UINewSkillListWnd, un thread ferma il gioco ogni
// ~1 ms e annota dove si trova: il modulo dell'istruzione (exe, gdi32, ddraw...) e gli indirizzi di ritorno
// dell'eseguibile sullo stack (= le funzioni del client in corso). Cosi' si vede quale parte dell'OnDraw costa.
// Mentre il gioco e' fermo non si alloca niente (potrebbe tenere il lock dello heap): si copia in array fissi.
constexpr uintptr_t VT_EQUIP = 0xd1d640, VT_SKILL = 0xd7a268;
volatile uintptr_t g_campiona = 0;
bool g_acceso = false; // vtable della finestra che si sta disegnando (0 = niente)
HANDLE g_principale = nullptr;
uintptr_t g_testo_da = 0, g_testo_a = 0; // .text dell'eseguibile
uintptr_t g_dll_base = 0, g_dll_da = 0, g_dll_a = 0; // .text della DLL (per i campioni dentro le nostre finestre)
CRITICAL_SECTION g_cs;
std::map<uintptr_t, unsigned> g_camp_tot;                         // vtable -> campioni
std::map<std::pair<uintptr_t, uintptr_t>, unsigned> g_camp_mod;   // (vtable, modulo) -> campioni
std::map<std::pair<uintptr_t, uintptr_t>, unsigned> g_camp_rit;   // (vtable, ritorno nell'exe) -> campioni (inclusivo)
std::map<std::pair<uintptr_t, uintptr_t>, unsigned> g_camp_ip;    // (vtable, istruzione nell'exe) -> campioni (esclusivo)

bool leggi_byte(uintptr_t a, uint8_t* b, size_t n)
{
	__try {
		memcpy(b, reinterpret_cast<const void*>(a), n);
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

bool e_ritorno(uintptr_t a)
{
	bool exe = a >= g_testo_da + 8 && a < g_testo_a, dll = a >= g_dll_da + 8 && a < g_dll_a;
	if (!exe && !dll)
		return false;
	uint8_t b[8];
	if (!leggi_byte(a - 7, b, 7))
		return false;
	// b[6] = a-1, b[5] = a-2 ... b[0] = a-7
	if (b[2] == 0xE8)
		return true; // call rel32
	if (b[1] == 0xFF && (b[2] == 0x15 || (b[2] & 0xF8) == 0x90))
		return true; // call [mem] / call [reg+disp32]
	if (b[4] == 0xFF && (b[5] & 0xF8) == 0x50)
		return true; // call [reg+disp8]
	if (b[5] == 0xFF && (b[6] & 0xF8) == 0xD0)
		return true; // call reg
	return false;
}

size_t copia_stack(uintptr_t esp, uint32_t* buf, size_t max)
{
	__try {
		memcpy(buf, reinterpret_cast<const void*>(esp), max * 4);
		return max;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}

DWORD WINAPI campionatore(void*)
{
	timeBeginPeriod(1);
	static uint32_t pila[4096];
	for (;;) {
		Sleep(1);
		uintptr_t vt = g_campiona;
		if (vt == 0 && g_tutto)
			vt = CAMPIONE_TUTTO;
		if (vt == 0 || g_principale == nullptr)
			continue;
		if (SuspendThread(g_principale) == static_cast<DWORD>(-1))
			continue;
		CONTEXT c = {};
		c.ContextFlags = CONTEXT_CONTROL;
		bool ok = GetThreadContext(g_principale, &c) != 0 && (g_campiona == vt || (vt == CAMPIONE_TUTTO && g_campiona == 0));
		size_t n = ok ? copia_stack(c.Esp, pila, 4096) : 0;
		ResumeThread(g_principale);
		if (!ok || n == 0)
			continue;
		uintptr_t rit[32];
		size_t nr = 0;
		for (size_t i = 0; i < n && nr < 32; ++i)
			if (e_ritorno(pila[i])) {
				bool gia = false;
				for (size_t k = 0; k < nr; ++k)
					gia |= rit[k] == pila[i];
				if (!gia)
					rit[nr++] = pila[i];
			}
		HMODULE mod = nullptr;
		GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		                   reinterpret_cast<LPCSTR>(static_cast<uintptr_t>(c.Eip)), &mod);
		EnterCriticalSection(&g_cs);
		++g_camp_tot[vt];
		++g_camp_mod[{ vt, reinterpret_cast<uintptr_t>(mod) }];
		if ((c.Eip >= g_testo_da && c.Eip < g_testo_a) || (c.Eip >= g_dll_da && c.Eip < g_dll_a))
			++g_camp_ip[{ vt, c.Eip & ~0xFu }];
		for (size_t k = 0; k < nr; ++k)
			++g_camp_rit[{ vt, rit[k] }];
		LeaveCriticalSection(&g_cs);
	}
}

// --- Funzioni GDI chiamate dal client (dalla sua tabella delle importazioni) mentre si disegnano quelle finestre:
// quante volte e quanto tempo (solo sul thread del gioco, solo con g_campiona acceso).
struct GdiConto {
	const char* nome;
	unsigned n = 0;
	LONGLONG tempo = 0;
};
GdiConto g_gdi[32];
unsigned g_gdi_ondraw = 0; // OnDraw misurati (per le medie)

template <int I, typename R, typename... A>
struct Gdi {
	static inline R(WINAPI* vera)(A...) = nullptr;
	static R WINAPI finta(A... a)
	{
		if (g_campiona == 0)
			return vera(a...);
		LARGE_INTEGER t0, t1;
		QueryPerformanceCounter(&t0);
		R r = vera(a...);
		QueryPerformanceCounter(&t1);
		++g_gdi[I].n;
		g_gdi[I].tempo += t1.QuadPart - t0.QuadPart;
		return r;
	}
	static void aggancia(uintptr_t slot, const char* nome)
	{
		g_gdi[I].nome = nome;
		auto p = reinterpret_cast<void**>(slot);
		DWORD vecchia;
		if (!VirtualProtect(p, 4, PAGE_READWRITE, &vecchia))
			return;
		vera = reinterpret_cast<R(WINAPI*)(A...)>(*p);
		*p = reinterpret_cast<void*>(&finta);
		VirtualProtect(p, 4, vecchia, &vecchia);
	}
};

void aggancia_gdi()
{
	// TextOutW (0xcdb098) NO: il client la controlla (0x909530: GetProcAddress(gdi32, "TextOutW") confrontato con la
	// tabella delle importazioni) e, se e' deviata, ogni tanto mostra "hazardous program" (messaggio 800) e si chiude.
	Gdi<1, BOOL, HDC, int, int, LPCSTR, int>::aggancia(0xcdb080, "TextOutA");
	Gdi<2, BOOL, HDC, LPCWSTR, int, LPSIZE>::aggancia(0xcdb09c, "GetTextExtentPoint32W");
	Gdi<3, BOOL, HDC, UINT, UINT, LPABC>::aggancia(0xcdb0c4, "GetCharABCWidthsW");
	Gdi<4, HGDIOBJ, HDC, HGDIOBJ>::aggancia(0xcdb0b0, "SelectObject");
	Gdi<5, COLORREF, HDC, COLORREF>::aggancia(0xcdb07c, "SetTextColor");
	Gdi<6, COLORREF, HDC, COLORREF>::aggancia(0xcdb084, "SetBkColor");
	Gdi<7, int, HDC, int>::aggancia(0xcdb094, "SetBkMode");
	Gdi<8, HFONT, int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, LPCSTR>::aggancia(0xcdb0bc, "CreateFontA");
	Gdi<9, HFONT, const LOGFONTA*>::aggancia(0xcdb0b8, "CreateFontIndirectA");
	Gdi<10, BOOL, HGDIOBJ>::aggancia(0xcdb0ac, "DeleteObject");
	Gdi<11, HDC, HDC>::aggancia(0xcdb0a4, "CreateCompatibleDC");
	Gdi<12, BOOL, HDC>::aggancia(0xcdb0a8, "DeleteDC");
	Gdi<13, HBITMAP, HDC, const BITMAPINFO*, UINT, void**, HANDLE, DWORD>::aggancia(0xcdb0b4, "CreateDIBSection");
	Gdi<14, HGDIOBJ, HDC, UINT>::aggancia(0xcdb0d0, "GetCurrentObject");
	Gdi<15, BOOL, HDC, HRGN, HBRUSH>::aggancia(0xcdb0a0, "FillRgn");
	Gdi<16, HBRUSH, COLORREF>::aggancia(0xcdb0cc, "CreateSolidBrush");
	Gdi<17, HGDIOBJ, int>::aggancia(0xcdb08c, "GetStockObject");
	Gdi<18, HRGN, const POINT*, int, int>::aggancia(0xcdb0c8, "CreatePolygonRgn");
	Gdi<19, HDC, HWND>::aggancia(0xcdb644, "USER32 GetDC");
}

void scrivi_gdi()
{
	if (g_gdi_ondraw == 0)
		return;
	for (GdiConto& g : g_gdi) {
		if (g.nome != nullptr && g.n > 0)
			pnt_log("profilo:     GDI %-24s %7.1f volte e %6.2f ms per OnDraw", g.nome, g.n / static_cast<double>(g_gdi_ondraw),
			        g.tempo * 1000.0 / g_freq / g_gdi_ondraw);
		g.n = 0;
		g.tempo = 0;
	}
	g_gdi_ondraw = 0;
}

void scrivi_campioni()
{
	pnt_log("profilo: GDI durante OnDraw di equipaggiamento/skill tree (%u OnDraw):", g_gdi_ondraw);
	scrivi_gdi();
	EnterCriticalSection(&g_cs);
	for (auto& [vt, tot] : g_camp_tot) {
		pnt_log("profilo: campioni %s: %u", nome_classe(vt).c_str(), tot);
		for (auto& [k, n] : g_camp_mod) {
			if (k.first != vt)
				continue;
			char nome[MAX_PATH] = "?";
			if (k.second != 0) {
				GetModuleFileNameA(reinterpret_cast<HMODULE>(k.second), nome, MAX_PATH);
			}
			const char* corto = strrchr(nome, '\\');
			pnt_log("profilo:     modulo %-28s %5.1f%%", corto ? corto + 1 : nome, n * 100.0 / tot);
		}
		std::vector<std::pair<unsigned, uintptr_t>> v;
		for (auto& [k, n] : g_camp_rit)
			if (k.first == vt)
				v.push_back({ n, k.second });
		std::sort(v.rbegin(), v.rend());
		for (size_t i = 0; i < v.size() && i < (vt == CAMPIONE_TUTTO ? 60u : 30u); ++i)
			if (v[i].second >= g_dll_da && v[i].second < g_dll_a)
				pnt_log("profilo:     dentro la chiamata che torna a dll+0x%05X %5.1f%%", static_cast<unsigned>(v[i].second - g_dll_base), v[i].first * 100.0 / tot);
			else
				pnt_log("profilo:     dentro la chiamata che torna a 0x%08X %5.1f%%", static_cast<unsigned>(v[i].second), v[i].first * 100.0 / tot);
		v.clear();
		for (auto& [k, n] : g_camp_ip)
			if (k.first == vt)
				v.push_back({ n, k.second });
		std::sort(v.rbegin(), v.rend());
		for (size_t i = 0; i < v.size() && i < (vt == CAMPIONE_TUTTO ? 30u : 10u); ++i)
			if (v[i].second >= g_dll_da && v[i].second < g_dll_a)
				pnt_log("profilo:     istruzioni a dll+0x%05X %5.1f%%", static_cast<unsigned>(v[i].second - g_dll_base), v[i].first * 100.0 / tot);
			else
				pnt_log("profilo:     istruzioni a 0x%08X %5.1f%%", static_cast<unsigned>(v[i].second), v[i].first * 100.0 / tot);
	}
	g_camp_tot.clear();
	g_camp_mod.clear();
	g_camp_rit.clear();
	g_camp_ip.clear();
	LeaveCriticalSection(&g_cs);
}

LONGLONG adesso()
{
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return t.QuadPart;
}

void scrivi()
{
	DWORD ms = GetTickCount() - g_inizio;
	if (ms == 0 || g_fotogrammi == 0)
		return;
	double sec = ms / 1000.0;
	pnt_log("profilo: %.1f fotogrammi/s, finestre di Gravity %.2f ms per fotogramma", g_fotogrammi / sec,
	        g_finestre * 1000.0 / g_freq / g_fotogrammi);
	std::vector<std::pair<LONGLONG, uintptr_t>> v;
	for (auto& [vt, c] : g_ondraw)
		v.push_back({ c.tempo, vt });
	std::sort(v.rbegin(), v.rend());
	for (size_t i = 0; i < v.size() && i < 8; ++i) {
		const Conto& c = g_ondraw[v[i].second];
		pnt_log("profilo:   OnDraw %-28s %6.1f/s  %6.2f ms ciascuno", nome_classe(v[i].second).c_str(), c.n / sec,
		        c.tempo * 1000.0 / g_freq / (c.n ? c.n : 1));
	}
	std::vector<std::pair<unsigned, std::pair<uintptr_t, uintptr_t>>> w;
	for (auto& [k, n] : g_inval)
		w.push_back({ n, k });
	std::sort(w.rbegin(), w.rend());
	for (size_t i = 0; i < w.size() && i < 10; ++i)
		pnt_log("profilo:   Invalidate %-24s da 0x%08X %6.1f/s", nome_classe(w[i].second.first).c_str(),
		        static_cast<unsigned>(w[i].second.second), w[i].first / sec);
	pnt_tempi_interfaccia(static_cast<double>(g_freq), sec);
	scrivi_campioni();
	g_ondraw.clear();
	g_inval.clear();
	g_finestre = 0;
	g_fotogrammi = 0;
	g_inizio = GetTickCount();
}

void __fastcall mio_disegna(void* gestore, void* edx)
{
	if (g_principale == nullptr)
		DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_principale,
		                THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, 0);
	LONGLONG t0 = adesso();
	g_disegna(gestore, edx);
	g_finestre += adesso() - t0;
	++g_fotogrammi;
	if (GetTickCount() - g_inizio >= 3000)
		scrivi();
}

// chiamata da ridisegno.cpp (che aggancia Invalidate) per le richieste lasciate passare
void conta_invalidate(void* finestra, uintptr_t chi)
{
	++g_inval[{ *reinterpret_cast<uintptr_t*>(finestra), chi }];
}

extern "C" void __cdecl misura_ondraw(void* finestra)
{
	uintptr_t vt = *reinterpret_cast<uintptr_t*>(finestra);
	auto f = reinterpret_cast<tDisegna>(*reinterpret_cast<uintptr_t*>(vt + 0x44));
	LONGLONG t0 = adesso();
	bool campiona = vt == VT_EQUIP || vt == VT_SKILL;
	if (campiona)
		g_campiona = vt;
	f(finestra, nullptr);
	if (campiona) {
		g_campiona = 0;
		++g_gdi_ondraw;
	}
	Conto& c = g_ondraw[vt];
	++c.n;
	c.tempo += adesso() - t0;
}

// al posto dei 12 byte di 0xa8d9c0: "call stub" + nop. edi = la finestra.
__declspec(naked) void stub_ondraw()
{
	__asm {
		push edi
		call misura_ondraw
		add esp, 4
		mov dword ptr [edi + 0x58], 0
		ret
	}
}

} // namespace

// interfaccia.cpp: campioni anche durante il ridisegno delle finestre nostre (dentro = true all'inizio, false alla fine)
void pnt_profilo_nostre(bool dentro)
{
	if (g_acceso)
		g_campiona = dentro ? CAMPIONE_NOSTRE : 0;
}

void profilo_avvio()
{
	char percorso[MAX_PATH];
	DWORD n = GetModuleFileNameA(nullptr, percorso, MAX_PATH);
	while (n > 0 && percorso[n - 1] != '\\' && percorso[n - 1] != '/')
		--n;
	lstrcpyA(percorso + n, "projectnt_diagnosi.ini"); // file solo locale: il patcher non lo distribuisce
	int modo = GetPrivateProfileIntA("diagnosi", "profilo", 0, percorso);
	if (modo == 0)
		return;
	g_tutto = modo == 2;
	LARGE_INTEGER f;
	QueryPerformanceFrequency(&f);
	g_freq = f.QuadPart;
	g_inizio = GetTickCount();
	InitializeCriticalSection(&g_cs);
	{
		auto base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
		auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
		auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
		auto sez = IMAGE_FIRST_SECTION(nt);
		g_testo_da = base + sez->VirtualAddress; // la prima sezione e' .text
		g_testo_a = g_testo_da + sez->Misc.VirtualSize;
		HMODULE dll = nullptr;
		GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		                   reinterpret_cast<LPCSTR>(&profilo_avvio), &dll);
		if (dll != nullptr) {
			g_dll_base = reinterpret_cast<uintptr_t>(dll);
			auto ntd = reinterpret_cast<IMAGE_NT_HEADERS*>(g_dll_base + reinterpret_cast<IMAGE_DOS_HEADER*>(dll)->e_lfanew);
			auto sd = IMAGE_FIRST_SECTION(ntd);
			g_dll_da = g_dll_base + sd->VirtualAddress;
			g_dll_a = g_dll_da + sd->Misc.VirtualSize;
		}
		g_acceso = true;
	}
	aggancia_gdi();
	if (HANDLE t = CreateThread(nullptr, 0, campionatore, nullptr, 0, nullptr))
		CloseHandle(t);
	auto codice = reinterpret_cast<uint8_t*>(CHIAMA_ONDRAW);
	if (memcmp(codice, CHIAMA_ONDRAW_BYTE, sizeof(CHIAMA_ONDRAW_BYTE)) != 0) {
		pnt_log("profilo: byte inattesi a 0x%08X, spento", static_cast<unsigned>(CHIAMA_ONDRAW));
		return;
	}
	g_disegna = reinterpret_cast<tDisegna>(pnt_aggancia(DISEGNA_FINESTRE, DISEGNA_FINESTRE_BYTE, sizeof(DISEGNA_FINESTRE_BYTE),
	                                                   reinterpret_cast<void*>(&mio_disegna), "profilo (disegno finestre)"));
	pnt_conta_invalidate(&conta_invalidate);
	DWORD vecchia;
	VirtualProtect(codice, sizeof(CHIAMA_ONDRAW_BYTE), PAGE_EXECUTE_READWRITE, &vecchia);
	codice[0] = 0xE8;
	*reinterpret_cast<int32_t*>(codice + 1) = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&stub_ondraw) - (CHIAMA_ONDRAW + 5));
	for (size_t i = 5; i < sizeof(CHIAMA_ONDRAW_BYTE); ++i)
		codice[i] = 0x90;
	VirtualProtect(codice, sizeof(CHIAMA_ONDRAW_BYTE), vecchia, &vecchia);
	FlushInstructionCache(GetCurrentProcess(), codice, sizeof(CHIAMA_ONDRAW_BYTE));
	pnt_log("profilo: acceso (scrive ogni 3 secondi)");
}
