// Project NT: FPS con l'equipaggiamento (Ctrl+Q) e lo skill tree aperti (05/12/2026, chiesto da Simone).
//
// Misura (profilo.cpp, 05/12/2026): con l'equipaggiamento aperto il gioco passava da 60 a 28 fotogrammi al secondo,
// con lo skill tree a ~40. Il motivo: il gestore delle finestre (UIWindowMgr), a ogni fotogramma, chiama Invalidate
// (0xa934b0) su alcune finestre anche se non e' cambiato niente (codice 0x63ff4a-0x63ffcb), e Invalidate le fa
// ridisegnare da capo (OnDraw). L'OnDraw di UIEquipWnd costa ~17 ms, quello di UINewSkillListWnd ~6 ms: a ogni
// fotogramma.
//
// Correzione: Invalidate agganciata. Se la chiamata viene da quel giro automatico (indirizzo di ritorno 0x63ff6e =
// equipaggiamento, 0x63ffbf = skill tree) e la finestra e' stata ridisegnata da meno di `ridisegno_ms` millisecondi
// (projectnt.ini [interfaccia], predefinito 100; 0 = come Gravity), la richiesta si salta. Le altre richieste
// (oggetto indossato, mouse, schede...) passano subito come prima: si ritarda solo l'aggiornamento "a vuoto".
//
// Seconda misura (patch 0061): dentro l'OnDraw quasi tutto il tempo e' GetTextExtentPoint32W (larghezza di una
// scritta): equipaggiamento 538 chiamate per disegno, 19,6 ms su 24,6 (36 microsecondi l'una); skill tree 269, 3 ms
// su 5. Le scritte sono sempre le stesse: qui la misura si ricorda (font + spaziatura + testo -> larghezza), al posto
// della funzione nella tabella delle importazioni del client (0xcdb09c). Il font si riconosce dal suo LOGFONT (non
// dall'handle, che Windows riusa dopo DeleteObject), cosi' la memoria non sbaglia mai font.
#include "projectnt.hpp"

#include <intrin.h>
#include <map>
#include <string>
#include <unordered_map>

namespace {

constexpr uintptr_t INVALIDATE = 0xa934b0;
const uint8_t INVALIDATE_BYTE[] = { 0xc7, 0x41, 0x58, 0x01, 0x00, 0x00, 0x00 };
constexpr uintptr_t DA_GIRO_EQUIP = 0x63ff6e; // ritorno dopo Invalidate di [gestore + 0x1c8] (UIEquipWnd)
constexpr uintptr_t DA_GIRO_SKILL = 0x63ffbf; // ritorno dopo Invalidate di [gestore + 0x2ac] (UINewSkillListWnd)
constexpr int OFFSET_DA_RIDISEGNARE = 0x58;

using tInvalidate = void(__fastcall*)(void*, void*);
tInvalidate g_invalidate = nullptr;
DWORD g_intervallo = 100;
std::map<void*, DWORD> g_ultimo; // finestra -> ultimo Invalidate lasciato passare dal giro automatico
pnt_conta_invalidate_t g_conta = nullptr;

void __fastcall mio_invalidate(void* finestra, void* edx)
{
	uintptr_t chi = reinterpret_cast<uintptr_t>(_ReturnAddress());
	if (g_intervallo > 0 && (chi == DA_GIRO_EQUIP || chi == DA_GIRO_SKILL)) {
		DWORD ora = GetTickCount();
		auto it = g_ultimo.find(finestra);
		if (it != g_ultimo.end() && ora - it->second < g_intervallo)
			return; // ridisegnata da poco: si salta
		g_ultimo[finestra] = ora;
	}
	if (g_conta != nullptr)
		g_conta(finestra, chi);
	g_invalidate(finestra, edx);
}

// --- Misure dei testi ricordate
constexpr uintptr_t SLOT_GET_TEXT_EXTENT = 0xcdb09c; // GDI32!GetTextExtentPoint32W nella tabella delle importazioni
constexpr size_t MISURE_MAX = 50000;
using tExtent = BOOL(WINAPI*)(HDC, LPCWSTR, int, LPSIZE);
tExtent g_extent = nullptr;
std::unordered_map<std::wstring, SIZE> g_misure;
std::wstring g_chiave;

BOOL WINAPI mio_extent(HDC dc, LPCWSTR testo, int n, LPSIZE dim)
{
	LOGFONTW lf;
	HGDIOBJ font = GetCurrentObject(dc, OBJ_FONT);
	if (testo == nullptr || dim == nullptr || n < 0 || n > 4096 || font == nullptr || GetObjectW(font, sizeof(lf), &lf) != sizeof(lf))
		return g_extent(dc, testo, n, dim);
	int extra = GetTextCharacterExtra(dc);
	constexpr size_t LF = sizeof(LOGFONTW) / sizeof(wchar_t);
	g_chiave.assign(reinterpret_cast<const wchar_t*>(&lf), LF);
	g_chiave.append(reinterpret_cast<const wchar_t*>(&extra), sizeof(extra) / sizeof(wchar_t));
	g_chiave.append(testo, static_cast<size_t>(n));
	auto it = g_misure.find(g_chiave);
	if (it != g_misure.end()) {
		*dim = it->second;
		return TRUE;
	}
	BOOL ok = g_extent(dc, testo, n, dim);
	if (ok) {
		if (g_misure.size() >= MISURE_MAX)
			g_misure.clear();
		g_misure.emplace(g_chiave, *dim);
	}
	return ok;
}

void aggancia_misure()
{
	auto p = reinterpret_cast<void**>(SLOT_GET_TEXT_EXTENT);
	DWORD vecchia;
	if (!VirtualProtect(p, 4, PAGE_READWRITE, &vecchia)) {
		pnt_log("ridisegno: tabella delle importazioni non scrivibile, misure dei testi non ricordate");
		return;
	}
	g_extent = reinterpret_cast<tExtent>(*p);
	*p = reinterpret_cast<void*>(&mio_extent);
	VirtualProtect(p, 4, vecchia, &vecchia);
	pnt_log("ridisegno: misure dei testi (GetTextExtentPoint32W) ricordate");
}

} // namespace

void pnt_conta_invalidate(pnt_conta_invalidate_t f)
{
	g_conta = f;
}

void ridisegno_avvio()
{
	char percorso[MAX_PATH];
	DWORD n = GetModuleFileNameA(nullptr, percorso, MAX_PATH);
	while (n > 0 && percorso[n - 1] != '\\' && percorso[n - 1] != '/')
		--n;
	lstrcpyA(percorso + n, "projectnt.ini");
	g_intervallo = GetPrivateProfileIntA("interfaccia", "ridisegno_ms", 100, percorso);
	g_invalidate = reinterpret_cast<tInvalidate>(pnt_aggancia(INVALIDATE, INVALIDATE_BYTE, sizeof(INVALIDATE_BYTE),
	                                                         reinterpret_cast<void*>(&mio_invalidate), "ridisegno (Invalidate)"));
	if (GetPrivateProfileIntA("interfaccia", "misure_testi", 1, percorso) != 0)
		aggancia_misure();
	pnt_log("ridisegno: equipaggiamento e skill tree ridisegnati a vuoto al massimo ogni %u ms", static_cast<unsigned>(g_intervallo));
}
