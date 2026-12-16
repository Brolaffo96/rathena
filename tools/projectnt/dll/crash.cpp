// Project NT - crash scritti nel log (14/12/2026)
//
// La finestra d'errore di Gravity non basta: puo' uscire senza testo, "Copy" risponde "Can't find DbgHelp.DLL" e il suo
// buffer di 8 KB trabocca con rapporti lunghi (gioerror.txt di un amico: 21 crash di cui 20 causati dal rapporto stesso).
// Qui, al primo fotogramma, si mette un filtro delle eccezioni non gestite davanti a quello di Gravity: scrive in
// projectnt_dll.log tipo di errore, indirizzo (modulo + scarto), registri, thread, memoria e gli indirizzi di codice
// trovati sulla pila, poi passa la mano al filtro di Gravity come prima.

#include "projectnt.hpp"

#include <windows.h>

#include <cstdio>

namespace {

LPTOP_LEVEL_EXCEPTION_FILTER g_prima = nullptr;
volatile LONG g_dentro = 0;
DWORD g_thread_principale = 0;

bool leggibile(const void* p, size_t n)
{
	MEMORY_BASIC_INFORMATION mbi;
	if (VirtualQuery(p, &mbi, sizeof(mbi)) != sizeof(mbi) || mbi.State != MEM_COMMIT)
		return false;
	if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))
		return false;
	auto fine = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
	return reinterpret_cast<uintptr_t>(p) + n <= fine;
}

bool e_codice(uintptr_t a)
{
	MEMORY_BASIC_INFORMATION mbi;
	if (VirtualQuery(reinterpret_cast<void*>(a), &mbi, sizeof(mbi)) != sizeof(mbi) || mbi.State != MEM_COMMIT)
		return false;
	return (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}

// "ProjectNT.exe+0x12345" (o "?" fuori dai moduli)
void dove(uintptr_t a, char* out, size_t n)
{
	HMODULE m = nullptr;
	if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                       reinterpret_cast<LPCSTR>(a), &m) && m != nullptr) {
		char p[MAX_PATH];
		DWORD k = GetModuleFileNameA(m, p, MAX_PATH);
		const char* b = p;
		for (DWORD i = 0; i < k; ++i)
			if (p[i] == '\\' || p[i] == '/')
				b = p + i + 1;
		_snprintf_s(out, n, _TRUNCATE, "%s+0x%X", b, static_cast<unsigned>(a - reinterpret_cast<uintptr_t>(m)));
	} else {
		_snprintf_s(out, n, _TRUNCATE, "?");
	}
}

void scrivi(EXCEPTION_POINTERS* ep)
{
	const EXCEPTION_RECORD* er = ep->ExceptionRecord;
	const CONTEXT* c = ep->ContextRecord;
	auto ind = reinterpret_cast<uintptr_t>(er->ExceptionAddress);
	char m[MAX_PATH + 32];
	dove(ind, m, sizeof(m));
	DWORD tid = GetCurrentThreadId();
	pnt_log("CRASH: eccezione 0x%08lX a 0x%08X (%s), thread %lu%s", er->ExceptionCode, static_cast<unsigned>(ind), m, tid,
		tid == g_thread_principale ? " (principale)" : " (non principale)");
	if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2)
		pnt_log("CRASH: %s all'indirizzo 0x%08X",
			er->ExceptionInformation[0] == 0 ? "lettura" : er->ExceptionInformation[0] == 1 ? "scrittura" : "esecuzione",
			static_cast<unsigned>(er->ExceptionInformation[1]));
	pnt_log("CRASH: eax %08lX ebx %08lX ecx %08lX edx %08lX esi %08lX edi %08lX ebp %08lX esp %08lX", c->Eax, c->Ebx, c->Ecx,
		c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
	memoria_nel_log();
	// pila: i valori che puntano a codice (indirizzi di ritorno veri e qualche falso positivo, come nel rapporto di Gravity)
	auto sp = reinterpret_cast<const uintptr_t*>(c->Esp);
	int trovati = 0;
	for (int i = 0; i < 2048 && trovati < 48; ++i) {
		if (!leggibile(sp + i, sizeof(uintptr_t)))
			break;
		uintptr_t v = sp[i];
		if (v < 0x10000 || !e_codice(v))
			continue;
		dove(v, m, sizeof(m));
		pnt_log("CRASH:   pila +0x%03X: 0x%08X %s", static_cast<unsigned>(i * 4), static_cast<unsigned>(v), m);
		++trovati;
	}
	pnt_log("CRASH: fine del rapporto");
}

LONG WINAPI filtro(EXCEPTION_POINTERS* ep)
{
	if (InterlockedExchange(&g_dentro, 1) == 0) {
		__try {
			scrivi(ep);
		} __except (EXCEPTION_EXECUTE_HANDLER) {
		}
	}
	return g_prima != nullptr ? g_prima(ep) : EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

// Chiamata al primo fotogramma, dal thread principale: il client ha gia' messo il suo filtro, il nostro va davanti
void crash_avvio()
{
	g_thread_principale = GetCurrentThreadId();
	g_prima = SetUnhandledExceptionFilter(&filtro);
	pnt_log("crash: registratore installato (filtro di prima %p)", reinterpret_cast<void*>(g_prima));
}
