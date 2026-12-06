// Project NT: riga "Market: Who sells | Who buys" in fondo alla descrizione di un oggetto (idea di un amico di Simone,
// 06/12/2026, prototipo B). Un clic apre il catalogo del mercato (catalogo.cpp) sulla scheda giusta (Buy / Sell to
// stores) con quell'oggetto gia' cercato; Who sells su un equipaggiamento imposta il filtro Refine su quel +N.
//
// La riga e' testo vero della descrizione (crea_patch_client.py la aggiunge in itemInfo_f.lua, sotto "Item ID"), con
// due link <URL>...<INFO>indirizzo</INFO></URL> come quello di Divine-Pride.net: cosi' Gravity la tratta come le altre
// righe (scorre, si adatta alla finestra). Prima era disegnata sopra la finestra dalla DLL, ma ridimensionando arrivava
// in ritardo o finiva sopra le scritte (Simone, 06/12/2026).
// Al clic su un link il client chiama ShellExecuteA con l'indirizzo: quelli che cominciano con PREFISSO li ferma la DLL.
// "Who buys" c'e' solo per gli oggetti con il flag BuyingStore (tabella PNT_Comprabili nella stessa Lua).
//
// Il raffinamento non e' nella descrizione: lo prende l'aggancio di SendMsg della finestra delle informazioni
// (0x59e740, vtable 0xd1dde8 + 0x88, chiamata anche direttamente: si aggancia la funzione). Con msg 0x18 val1 =
// &ITEM_INFO: +0x08 posizione (0 = non e' un equipaggiamento), +0x2c std::string con l'id in cifre, +0x60 raffinamento.
#include "projectnt.hpp"

#include <cstdlib>
#include <cstring>
#include <shellapi.h>

namespace {

const uintptr_t INFO_SEND_MSG = 0x59e740;
const uint8_t INFO_SEND_MSG_BYTE[] = { 0x55, 0x8B, 0xEC, 0x6A, 0xFF }; // push ebp; mov ebp, esp; push -1
const int MSG_OGGETTO = 0x18;
// uguale a crea_patch_client.py (riga Market in itemInfo_f.lua)
const char* const PREFISSO = "http://p.nt/";

using tSendMsg = int(__thiscall*)(void* finestra, int a, int msg, int val1, int val2, int val3, int val4);
tSendMsg g_send_msg = nullptr;
uint32_t g_id = 0; // ultimo oggetto mostrato nella finestra delle informazioni
int g_raff = -1;   // il suo raffinamento se e' un equipaggiamento, altrimenti -1

using tShellExecuteA = HINSTANCE(WINAPI*)(HWND, LPCSTR, LPCSTR, LPCSTR, LPCSTR, INT);
tShellExecuteA g_shell = nullptr;

// Id dall'ITEM_INFO: std::string di MSVC a +0x2c (16 byte di testo o puntatore, +0x10 lunghezza, +0x14 capacita')
uint32_t leggi_id(const unsigned char* info)
{
	const unsigned char* s = info + 0x2c;
	size_t n = *reinterpret_cast<const size_t*>(s + 0x10), cap = *reinterpret_cast<const size_t*>(s + 0x14);
	if (n == 0 || n > 10 || cap < n)
		return 0;
	const char* t = cap >= 16 ? *reinterpret_cast<const char* const*>(s) : reinterpret_cast<const char*>(s);
	uint32_t id = 0;
	for (size_t i = 0; i < n; ++i) {
		if (t[i] < '0' || t[i] > '9')
			return 0;
		id = id * 10 + static_cast<uint32_t>(t[i] - '0');
	}
	return id;
}

int __fastcall mio_send_msg(void* f, void*, int a, int msg, int v1, int v2, int v3, int v4)
{
	if (msg == MSG_OGGETTO && v1 != 0) {
		__try {
			const unsigned char* info = reinterpret_cast<const unsigned char*>(static_cast<intptr_t>(v1));
			uint32_t id = leggi_id(info);
			if (id != 0) {
				int posizione = *reinterpret_cast<const int*>(info + 0x08), raff = *reinterpret_cast<const int*>(info + 0x60);
				g_id = id;
				g_raff = posizione != 0 && raff >= 0 && raff <= 20 ? raff : -1;
			}
		} __except (EXCEPTION_EXECUTE_HANDLER) {
		}
	}
	return g_send_msg(f, a, msg, v1, v2, v3, v4);
}

HINSTANCE WINAPI mio_shell(HWND w, LPCSTR op, LPCSTR file, LPCSTR par, LPCSTR dir, INT show)
{
	size_t np = std::strlen(PREFISSO);
	if (file != nullptr && _strnicmp(file, PREFISSO, np) == 0) {
		// http://p.nt/s<id> (Who sells) oppure http://p.nt/b<id> (Who buys): indirizzi corti, perche' il client manda a
		// capo contando anche i caratteri nascosti dei link (con quelli lunghi "buys" finiva sulla riga dopo)
		const char* resto = file + np;
		int scheda = (*resto == 'b' || *resto == 'B') ? 1 : 0;
		uint32_t id = *resto != '\0' ? static_cast<uint32_t>(std::strtoul(resto + 1, nullptr, 10)) : 0;
		// Who sells su un equipaggiamento: proprio quel raffinamento (Simone, 06/12/2026)
		int raff = scheda == 0 && id == g_id ? g_raff : -1;
		pnt_log("chi_vende: %s per l'oggetto %u (raffinamento %d)", scheda == 1 ? "Buyers" : "Sellers", static_cast<unsigned>(id), raff);
		if (id != 0)
			catalogo_apri_oggetto(scheda, id, raff);
		return reinterpret_cast<HINSTANCE>(33); // > 32 = riuscito
	}
	return g_shell(w, op, file, par, dir, show);
}

} // namespace

void chi_vende_avvio()
{
	g_send_msg = reinterpret_cast<tSendMsg>(pnt_aggancia(INFO_SEND_MSG, INFO_SEND_MSG_BYTE, sizeof(INFO_SEND_MSG_BYTE),
		reinterpret_cast<void*>(&mio_send_msg), "chi_vende (SendMsg della finestra delle informazioni)"));
	HMODULE sh = LoadLibraryA("shell32.dll");
	void* vera = sh != nullptr ? reinterpret_cast<void*>(GetProcAddress(sh, "ShellExecuteA")) : nullptr;
	void* prima = nullptr;
	bool ok = vera != nullptr && pnt_aggancia_iat(vera, reinterpret_cast<void*>(&mio_shell), &prima);
	g_shell = ok && prima != nullptr ? reinterpret_cast<tShellExecuteA>(prima) : reinterpret_cast<tShellExecuteA>(vera);
	pnt_log("chi_vende: ShellExecuteA %s", ok ? "agganciata" : "NON agganciata");
}
