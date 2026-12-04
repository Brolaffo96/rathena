// Project NT: l'avanzamento delle quest di caccia ("Poring [ 3 / 10 ]") segue il personaggio (richiesta del 01/12/2026).
//
// Il client mostra quelle righe in una finestrella (0x795fc0) messa una volta sola in un punto fisso dello schermo
// (tools/projectnt/client/patch_caccia.py la alza un po'). Con lo zoom o con la telecamera la testa del personaggio
// si sposta e la finestrella resta li'.
// Qui, a ogni fotogramma (dal disegno in dllmain.cpp), se la finestrella e' visibile la si rimette centrata sopra
// la testa del proprio personaggio, come il client fa con la barra HP sotto i piedi.
//
// Indirizzi (eseguibile 2022-04-06, trovati il 04/12/2026, appunti in tools/projectnt/client/note_dll.md):
// - 0xe8e300  gestore delle modalita': se [+0x58] == 1 la modalita' attuale [+4] e' il gioco (CGameMode, vtable 0xd3246c)
// - [gioco + 0x2b8] finestrella dell'avanzamento; [gioco + 0xcc] mondo; [mondo + 0x2c] il proprio personaggio
// - personaggio: [+0xac] x sullo schermo, [+0xb0] y dei piedi, [+0x5c] scala (zoom), float
// - finestre: [+0x14] larghezza, [+0x18] altezza, [+0x28] visibile, metodo 4 (vtable + 0x10) = Move(x, y)
// - 0x5ac530  pixel(n) = n * altezza dello schermo / 480 (cdecl): il client misura tutto su uno schermo alto 480
#include "projectnt.hpp"

namespace {

const uintptr_t MODALITA = 0xe8e300;
const uint32_t GIOCO_VTABLE = 0xd3246c;
const uintptr_t PIXEL = 0x5ac530;

// Quanto sopra i piedi sta il fondo della finestrella, in "pixel su 480" prima dello zoom.
// Da regolare guardando il gioco (la barra HP sta 12 sotto i piedi).
const int SOPRA_I_PIEDI = 95;

using tPixel = int(__cdecl*)(int);
using tMove = void(__thiscall*)(void* finestra, int x, int y);

template <typename T>
T leggi(uintptr_t base, int offset)
{
	return *reinterpret_cast<T*>(base + offset);
}

bool g_primo = true;
int g_errori = 0;
uint32_t g_vtable_vista = 0;

// Classi attese (vtable): prima di usare un puntatore si controlla che sia davvero quell'oggetto. Al login, per
// esempio, [gioco + 0x2b8] contiene ancora un valore a caso (crash del 04/12/2026).
const uint32_t FINESTRELLA_VTABLE = 0xd16f6c;   // UITransBalloonText
const uint32_t MONDO_VTABLE = 0xd29a04;         // CWorld
const uint32_t PG_VTABLE = 0xd3655c;            // CPlayer

// La memoria all'indirizzo p si puo' leggere? Si chiede a Windows solo quando il puntatore cambia (al login il
// posto della finestrella contiene un valore a caso che non e' nemmeno un indirizzo valido: crash del 04/12/2026).
struct controllo {
	uintptr_t p = 0;
	bool ok = false;
};

bool leggibile(controllo& c, uintptr_t p)
{
	if (p == c.p)
		return c.ok;
	c.p = p;
	c.ok = false;
	if (p < 0x10000)
		return false;
	MEMORY_BASIC_INFORMATION mbi;
	if (VirtualQuery(reinterpret_cast<void*>(p), &mbi, sizeof(mbi)) == 0 || mbi.State != MEM_COMMIT)
		return false;
	const DWORD leggibili = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
	                        PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
	c.ok = (mbi.Protect & leggibili) != 0 && (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) == 0;
	return c.ok;
}

controllo g_c_gioco, g_c_finestra, g_c_mondo, g_c_pg;

bool della_classe(controllo& c, uintptr_t p, uint32_t vtable)
{
	return leggibile(c, p) && leggi<uint32_t>(p, 0) == vtable;
}

void sposta()
{
	if (leggi<int>(MODALITA, 0x58) != 1)
		return;
	auto gioco = leggi<uintptr_t>(MODALITA, 4);
	if (!della_classe(g_c_gioco, gioco, GIOCO_VTABLE))
		return;
	auto finestra = leggi<uintptr_t>(gioco, 0x2b8);
	if (!della_classe(g_c_finestra, finestra, FINESTRELLA_VTABLE) || leggi<int>(finestra, 0x28) == 0)
		return;
	auto mondo = leggi<uintptr_t>(gioco, 0xcc);
	if (!della_classe(g_c_mondo, mondo, MONDO_VTABLE))
		return;
	auto pg = leggi<uintptr_t>(mondo, 0x2c);
	if (!leggibile(g_c_pg, pg))
		return;
	if (leggi<uint32_t>(pg, 0) != PG_VTABLE) {
		if (g_vtable_vista != leggi<uint32_t>(pg, 0)) {
			g_vtable_vista = leggi<uint32_t>(pg, 0);
			pnt_log("caccia: il personaggio ha una classe inattesa (vtable 0x%08X)", g_vtable_vista);
		}
		return;
	}

	int sx = leggi<int>(pg, 0xac);
	int sy = leggi<int>(pg, 0xb0);
	float scala = leggi<float>(pg, 0x5c);
	int larghezza = leggi<int>(finestra, 0x14);
	int altezza = leggi<int>(finestra, 0x18);
	int sopra = static_cast<int>(reinterpret_cast<tPixel>(PIXEL)(SOPRA_I_PIEDI) * scala);

	int x = sx - larghezza / 2;
	int y = sy - sopra - altezza;
	if (g_primo) {
		pnt_log("caccia: personaggio a %d,%d, scala %.3f, finestrella %dx%d -> %d,%d", sx, sy, scala, larghezza, altezza, x, y);
		g_primo = false;
	}
	auto vt = leggi<uintptr_t>(finestra, 0);
	reinterpret_cast<tMove>(leggi<uintptr_t>(vt, 0x10))(reinterpret_cast<void*>(finestra), x, y);
}

} // namespace

void caccia_ogni_fotogramma()
{
	// Se nonostante i controlli un dato e' sbagliato si salta il fotogramma invece di far chiudere il gioco.
	// Un oggetto puo' essere distrutto proprio mentre lo si legge: si dimenticano i controlli fatti.
	__try {
		sposta();
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		if (++g_errori <= 5)
			pnt_log("caccia: errore nel leggere i dati del client (0x%08lX), fotogramma saltato", GetExceptionCode());
		g_c_gioco = g_c_finestra = g_c_mondo = g_c_pg = controllo();
	}
}
