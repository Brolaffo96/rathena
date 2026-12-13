// Project NT: pulsante "Project NT Settings" nel menu di ESC (Game Options), sotto Game Settings (Simone, 13/12/2026).
//
// Il menu di ESC e' UIEscOptionWnd (vtable 0xd230b4, id della finestra 0x9b; appunti in
// tools/projectnt/client/note_dll.md, "Menu di ESC"). I suoi pulsanti sono UIBitmapButton con il testo dentro
// l'immagine: il nostro usa esc_pnt a/b/c.bmp (tools/projectnt/client/pulsante_esc.py -> projectnt.grf).
// 1. Creazione (vtable + 0x38 = 0x5c3060, thiscall(x, y)): dopo l'originale, nel modo 0 (menu completo, 5 pulsanti a
//    y = [+0xb4] + 5 + i * 23) si crea un pulsante come fa il client (new 0x120, costruttore 0x521490, le tre immagini
//    con 0x535480, dimensione dell'immagine con 0xa8d8c0, id in [+0x2c], figlio della finestra con 0xa8d1e0), lo si
//    mette al posto del terzo e si spostano in giu' gli ultimi tre; la finestra si allunga di una riga.
// 2. Clic (vtable + 0x88 = 0x5d5ff0, SendMsg(chi, msg, val1, ...)): msg 6 = clic su un pulsante, val1 = id. Con il
//    nostro id si chiude il menu (DeleteWindow 0x9b) e si apre Project NT Settings; il resto va all'originale.

#include "projectnt.hpp"

namespace {

const uintptr_t CREA = 0x5c3060;
const uint8_t CREA_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };       // push ebp; mov ebp,esp; push -1
const uintptr_t SEND_MSG = 0x5d5ff0;
const uint8_t SEND_MSG_BYTE[] = { 0x55, 0x8b, 0xec, 0x56, 0x57 };   // push ebp; mov ebp,esp; push esi; push edi
const uint32_t VTABLE_ESC = 0xd230b4;
const uintptr_t NUOVO = 0xb461be;            // operator new (cdecl)
const uintptr_t PULSANTE_COSTRUTTORE = 0x521490;
const uintptr_t PULSANTE_IMMAGINE = 0x535480; // thiscall(percorso, stato 0/1/2, 0)
const uintptr_t RIDIMENSIONA = 0xa8d8c0;      // thiscall(larghezza, altezza)
const uintptr_t AGGIUNGI_FIGLIO = 0xa8d1e0;   // thiscall(figlio)
const uintptr_t GESTORE = 0xee87c8;
const uintptr_t DELETE_WINDOW = 0x62b6c0;
const int ID_ESC = 0x9b;
const int ID_NOSTRO = 0x5054;                 // "PT": fuori dagli id del client (0xb1-0x1c2)
const int RIGA = 0x17;                        // distanza fra i pulsanti
const int MSG_CLIC = 6;
// "유저인터페이스\" in cp949, come la stringa del client a 0xd15c20
const char* const IMMAGINI[3] = {
	"\xc0\xaf\xc0\xfa\xc0\xce\xc5\xcd\xc6\xe4\xc0\xcc\xbd\xba\\esc_pnta.bmp",
	"\xc0\xaf\xc0\xfa\xc0\xce\xc5\xcd\xc6\xe4\xc0\xcc\xbd\xba\\esc_pntb.bmp",
	"\xc0\xaf\xc0\xfa\xc0\xce\xc5\xcd\xc6\xe4\xc0\xcc\xbd\xba\\esc_pntc.bmp",
};

using tCrea = void(__thiscall*)(void* finestra, int x, int y);
using tSendMsg = int(__thiscall*)(void* finestra, void* chi, int msg, int v1, int v2, int v3, int v4);
using tNuovo = void*(__cdecl*)(size_t);
using tCostruttore = void*(__thiscall*)(void* p);
using tImmagine = void(__thiscall*)(void* p, const char* percorso, int stato, int zero);
using tDueInt = void(__thiscall*)(void* p, int a, int b);
using tFiglio = void(__thiscall*)(void* finestra, void* figlio);
using tWindowId = int(__thiscall*)(void* gestore, int id);

tCrea g_crea = nullptr;
tSendMsg g_send_msg = nullptr;

template <typename T>
T& campo(void* p, int offset)
{
	return *reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(p) + offset);
}

// metodi virtuali: vtable + 4 = Resize(larghezza, altezza), + 0x10 = Move(x, y)
void chiama(void* oggetto, int posto, int a, int b)
{
	auto f = reinterpret_cast<tDueInt>(campo<uintptr_t*>(oggetto, 0)[posto / 4]);
	f(oggetto, a, b);
}

void aggiungi_pulsante(void* finestra)
{
	if (campo<uint32_t>(finestra, 0) != VTABLE_ESC || campo<int>(finestra, 0xb0) != 0)
		return; // non il menu di ESC, o un menu ridotto (1-2 pulsanti)
	void* p = reinterpret_cast<tNuovo>(NUOVO)(0x120);
	if (p == nullptr)
		return;
	reinterpret_cast<tCostruttore>(PULSANTE_COSTRUTTORE)(p);
	for (int s = 0; s < 3; ++s)
		reinterpret_cast<tImmagine>(PULSANTE_IMMAGINE)(p, IMMAGINI[s], s, 0);
	reinterpret_cast<tDueInt>(RIDIMENSIONA)(p, campo<int>(p, 0xb4), campo<int>(p, 0xb8));
	campo<int>(p, 0x2c) = ID_NOSTRO;
	reinterpret_cast<tFiglio>(AGGIUNGI_FIGLIO)(finestra, p);
	int base = campo<int>(finestra, 0xb4) + 5;
	// pulsanti [+0x94 ..]: Character Select, Game Settings, BM/Shortcut Settings, Exit to Windows, Return to game
	chiama(p, 0x10, 0x1d, base + 2 * RIGA);
	for (int i = 2; i < 5; ++i)
		if (void* b = campo<void*>(finestra, 0x94 + 4 * i))
			chiama(b, 0x10, 0x1d, base + (i + 1) * RIGA);
	chiama(finestra, 4, campo<int>(finestra, 0x14), campo<int>(finestra, 0x18) + RIGA);
}

void __fastcall mio_crea(void* finestra, void* /*edx*/, int x, int y)
{
	g_crea(finestra, x, y);
	__try {
		aggiungi_pulsante(finestra);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		pnt_log("menu_esc: errore nel creare il pulsante");
	}
}

int __fastcall mio_send_msg(void* finestra, void* /*edx*/, void* chi, int msg, int v1, int v2, int v3, int v4)
{
	if (msg == MSG_CLIC && v1 == ID_NOSTRO && campo<uint32_t>(finestra, 0) == VTABLE_ESC) {
		reinterpret_cast<tWindowId>(DELETE_WINDOW)(reinterpret_cast<void*>(GESTORE), ID_ESC);
		impostazioni_apri(nullptr);
		return 0;
	}
	return g_send_msg(finestra, chi, msg, v1, v2, v3, v4);
}

} // namespace

void menu_esc_avvio()
{
	g_crea = reinterpret_cast<tCrea>(pnt_aggancia(CREA, CREA_BYTE, sizeof(CREA_BYTE), reinterpret_cast<void*>(&mio_crea),
	                                              "menu_esc (creazione)"));
	if (g_crea == nullptr)
		return;
	g_send_msg = reinterpret_cast<tSendMsg>(pnt_aggancia(SEND_MSG, SEND_MSG_BYTE, sizeof(SEND_MSG_BYTE),
	                                                     reinterpret_cast<void*>(&mio_send_msg), "menu_esc (clic)"));
}
