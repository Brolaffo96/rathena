// Project NT: scheda Junk dell'inventario e Junk messo da solo nella vendita agli NPC (Interface > Inventory, gruppo N
// di tools/projectnt/client/impostazioni_piano.md; punto 23 di "Progetti futuri"). Chiesto da Simone il 15/12/2026
// guardando MyRO: gli oggetti segnati come junk stanno in una quinta scheda dell'inventario e, quando si apre la vendita
// di un NPC, finiscono da soli nella lista da vendere (si conferma sempre con Sell).
//
// - Lista: voce Lista "junk" dell'account (id degli oggetti, sul server in pnt_impostazioni_liste come le altre liste
//   delle impostazioni; si vede e si toglie anche da Project NT Settings). Si segna un oggetto trascinandolo sulla
//   scheda Junk, si toglie trascinandolo su un'altra scheda. Come in MyRO un oggetto raffinato, con carte o con opzioni
//   non puo' essere junk (e se un id e' nella lista, i pezzi raffinati/con carte di quell'id restano dove sono), e un
//   preferito che diventa junk esce dai preferiti (CZ 0x0907).
// - Scheda: dopo UIItemWnd::OnCreate (vtable 0xd266c8 + 0x38) si aggiunge "Junk" con AddTab (0x5691d0, la funzione
//   che OnCreate chiama per Use/Eqp/Etc/Fav). La scheda scelta si salva in [[UIItemWnd + 0xd0] + 0x14] e il client la
//   accetta al caricamento solo fino a 3 (0x623618 cmp [ecx + 0x14], 3): diventa 4.
// - Oggetti mostrati: la lista std::list<ITEM_INFO> in [UIItemWnd + 0xc8] (nodo: +0 next, +4 prev, +8 ITEM_INFO di 0xe8
//   byte, 0xf0 in tutto) la riempiono vari pezzi di UIItemWnd::SendMsg secondo la scheda [UIItemWnd + 0xec]; tutti finiscono
//   chiamando 0x6162e0 (barra di scorrimento). Li' (agganciata) la DLL toglie gli oggetti junk, o sulla scheda Junk mette
//   solo quelli (dall'inventario della sessione, [0x1133c50 + 0x16b0]). Per togliere/aggiungere usa le funzioni della
//   lista del client: erase(first, last) 0x5ad690 e push_back 0x5ad8c0.
// - Rilascio di un oggetto sulle schede: UIItemWnd vtable + 0x24 (0x600ae0); trascinamento di tipo 1 (inventario),
//   [drag + 4] indice, [drag + 0x84] finestra di arrivo, scheda nel punto con 0x550830 (thiscall (x, y)).
// - Vendita: la lista dei vendibili e' [sessione + 0x16b8] (ITEM_INFO completi, +0x04 indice, +0x10 quantita'), quella
//   da vendere [sessione + 0x16d0]. Il client sposta un oggetto (UIItemSellWnd::SendMsg 0x26) con 0x84eb60(&oggetto)
//   (in vendita) e 0x8512d0(&oggetto) (tolto dai vendibili), poi SendMsg 0x17 alle due finestre (UIItemShopWnd in
//   [UIWindowMgr + 0x234], UIItemSellWnd in [UIWindowMgr + 0x240]). La DLL fa lo stesso a ogni oggetto junk quando la
//   finestra della vendita compare (junk_fotogramma, a ogni fotogramma da dllmain.cpp).
#include "projectnt.hpp"

#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>

namespace {

const uintptr_t GESTORE = 0xee87c8; // UIWindowMgr
const uint32_t GESTORE_VTABLE = 0xd27a48;
const uintptr_t CAMPO_INVENTARIO = 0x1bc, CAMPO_NEGOZIO = 0x234, CAMPO_VENDITA = 0x240;
const uint32_t VTABLE_INVENTARIO = 0xd266c8; // UIItemWnd
const uint32_t VTABLE_SCHEDE = 0xd1b278;     // UITabControl
const uint32_t VTABLE_NEGOZIO = 0xd25f20;    // UIItemShopWnd
const uint32_t VTABLE_VENDITA = 0xd2616c;    // UIItemSellWnd
const uintptr_t SESSIONE = 0x1133c50;
const uintptr_t INVENTARIO = 0x16b0, VENDIBILI = 0x16b8;

const int CREA_IDX = 0x38 / 4, RILASCIO_IDX = 0x24 / 4;
const uintptr_t CREA = 0x606870, RILASCIO = 0x600ae0;
const uintptr_t AGGIUNGI_SCHEDA = 0x5691d0; // UITabControl::AddTab(const char*), thiscall, ret 4
const uintptr_t SCHEDA_NEL_PUNTO = 0x550830; // UITabControl, thiscall (x, y) -> indice, ret 8
const uintptr_t LISTA_CANCELLA = 0x5ad690;  // std::list<ITEM_INFO>::erase(&ret, first, last), thiscall, ret 0xc
const uintptr_t LISTA_AGGIUNGI = 0x5ad8c0;  // std::list<ITEM_INFO>::push_back(const ITEM_INFO*), thiscall, ret 4
const uintptr_t COPIA = 0x570e50;           // ITEM_INFO(const ITEM_INFO&), thiscall, ret 4
const uintptr_t STRINGA_DISTRUTTORE = 0x4771c0;
const uintptr_t METTI_IN_VENDITA = 0x84eb60;   // CSession, thiscall (ITEM_INFO*), ret 4
const uintptr_t TOGLI_DAI_VENDIBILI = 0x8512d0; // CSession, thiscall (ITEM_INFO*), ret 4
const uintptr_t AVVISA = 0x642fb0;          // UIWindowMgr, thiscall (1, testo, colore, 0, 0): riga in chat
const uintptr_t TRASCINA_SPENTO = 0xee8a30; // != 0: il client passa i rilasci alla funzione di base
const uintptr_t MODALITA = 0xe8e300;        // CModeMgr: 0x6617e0 (thiscall) -> modalita' di gioco
const uintptr_t MODALITA_GIOCO = 0x6617e0;
const int FINE_TRASCINAMENTO = 0x12;        // SendMsg (vtable + 0x18) della modalita': l'oggetto lascia il cursore
const uintptr_t SCROLL = 0x6162e0;
const uint8_t SCROLL_BYTE[] = { 0x56, 0x8B, 0xF1, 0x83, 0xBE, 0xA0, 0x00, 0x00, 0x00, 0x00 };
const uintptr_t VALIDA_SCHEDA = 0x623618; // cmp dword ptr [ecx + 0x14], 3
const uint8_t VALIDA_BYTE[] = { 0x83, 0x79, 0x14, 0x03 };

const int SCHEDA_JUNK = 4;
const int LISTA_MAX = 200; // come LISTA_MAX di src/custom/projectnt_impostazioni.hpp
const char* const CHIAVE = "junk";
const int COLORE_AVVISO = 0x64ffff;

using tCrea = void(__thiscall*)(void* f, int w, int h);
using tRilascio = void(__thiscall*)(void* f, int x, int y, int* drag);
using tScroll = void(__thiscall*)(void* f);
using tSendMsg = int(__thiscall*)(void* f, int a, int msg, int v1, int v2, int v3, int v4);

tCrea g_crea = nullptr;
tRilascio g_rilascio = nullptr;
tScroll g_scroll = nullptr;
bool g_scheda_ok = false;      // la quinta scheda si puo' scegliere (validazione cambiata)
std::unordered_set<uint32_t> g_ids;
size_t g_ids_versione = static_cast<size_t>(-1);
uintptr_t g_vendita_fatta = 0; // finestra della vendita gia' riempita

template <typename T>
T in(uintptr_t a)
{
	T v;
	memcpy(&v, reinterpret_cast<const void*>(a), sizeof(T));
	return v;
}

uint32_t vt(uintptr_t p)
{
	return p != 0 ? in<uint32_t>(p) : 0;
}

// Id dall'ITEM_INFO: std::string di MSVC a +0x2c (testo inline se la capacita' [+0x40] < 16), lunghezza [+0x3c]
uint32_t leggi_id(uintptr_t info)
{
	uintptr_t s = info + 0x2c;
	size_t n = in<size_t>(s + 0x10), cap = in<size_t>(s + 0x14);
	if (n == 0 || n > 10 || cap < n)
		return 0;
	const char* t = cap >= 16 ? in<const char*>(s) : reinterpret_cast<const char*>(s);
	uint32_t id = 0;
	for (size_t i = 0; i < n; ++i) {
		if (t[i] < '0' || t[i] > '9')
			return 0;
		id = id * 10 + static_cast<uint32_t>(t[i] - '0');
	}
	return id;
}

const std::unordered_set<uint32_t>& ids()
{
	const std::vector<std::string>& l = pnt_lista(CHIAVE);
	// la lista cambia solo da pnt_lista_cambia / dal server: basta rifare l'insieme quando cambia la dimensione o
	// quando `cambiata` lo azzera
	if (g_ids_versione != l.size()) {
		g_ids.clear();
		for (const std::string& s : l)
			g_ids.insert(static_cast<uint32_t>(strtoul(s.c_str(), nullptr, 10)));
		g_ids_versione = l.size();
	}
	return g_ids;
}

// Pezzo "speciale": raffinato, con carte (o il nome di chi l'ha forgiato, negli stessi campi) o con opzioni
bool speciale(uintptr_t it)
{
	if (in<int>(it + 0x60) != 0 || in<int>(it + 0x8c) != 0)
		return true;
	for (int i = 0; i < 4; ++i)
		if (in<uint32_t>(it + 0x1c + 4 * i) != 0)
			return true;
	return false;
}

bool e_junk(uintptr_t it)
{
	const auto& s = ids();
	if (s.empty() || in<uint8_t>(it + 0x74) != 0 || speciale(it))
		return false;
	return s.count(leggi_id(it)) != 0;
}

uintptr_t inventario()
{
	if (vt(GESTORE) != GESTORE_VTABLE)
		return 0;
	uintptr_t inv = in<uintptr_t>(GESTORE + CAMPO_INVENTARIO);
	return vt(inv) == VTABLE_INVENTARIO ? inv : 0;
}

// Oggetto dell'inventario della sessione con quell'indice (ITEM_INFO dentro il nodo, 0 se non c'e')
uintptr_t oggetto(int indice)
{
	uintptr_t testa = in<uintptr_t>(SESSIONE + INVENTARIO);
	if (testa == 0)
		return 0;
	int k = 0;
	for (uintptr_t n = in<uintptr_t>(testa); n != testa && n != 0 && k < 10000; n = in<uintptr_t>(n), ++k)
		if (in<int>(n + 8 + 4) == indice)
			return n + 8;
	return 0;
}

void manda_msg(uintptr_t f, int msg)
{
	void** v = *reinterpret_cast<void***>(f);
	reinterpret_cast<tSendMsg>(v[0x88 / 4])(reinterpret_cast<void*>(f), 0, msg, 0, 0, 0, 0);
}

void avvisa(const char* testo)
{
	using tAvvisa = int(__thiscall*)(void* g, int msg, const char* testo, int colore, int a, int b);
	reinterpret_cast<tAvvisa>(AVVISA)(reinterpret_cast<void*>(GESTORE), 1, testo, COLORE_AVVISO, 0, 0);
}

// L'inventario rifa' la lista degli oggetti (come dopo un cambio di scheda)
void rifai_inventario()
{
	uintptr_t inv = inventario();
	if (inv != 0)
		manda_msg(inv, 0x17);
}

// --- Lista degli oggetti mostrati ---------------------------------------------------------------------------------

void cancella(uintptr_t lista, uintptr_t primo, uintptr_t ultimo)
{
	using tCancella = void*(__thiscall*)(void* l, uintptr_t* ret, uintptr_t primo, uintptr_t ultimo);
	uintptr_t ret = 0;
	reinterpret_cast<tCancella>(LISTA_CANCELLA)(reinterpret_cast<void*>(lista), &ret, primo, ultimo);
}

void filtra(uintptr_t inv)
{
	uintptr_t lista = inv + 0xc8, testa = in<uintptr_t>(lista);
	if (testa == 0)
		return;
	if (in<int>(inv + 0xec) == SCHEDA_JUNK) {
		if (in<uintptr_t>(testa) != testa)
			cancella(lista, in<uintptr_t>(testa), testa);
		if (ids().empty())
			return;
		uintptr_t t = in<uintptr_t>(SESSIONE + INVENTARIO);
		if (t == 0)
			return;
		using tAggiungi = void(__thiscall*)(void* l, uintptr_t info);
		int k = 0;
		for (uintptr_t n = in<uintptr_t>(t); n != t && n != 0 && k < 10000; n = in<uintptr_t>(n), ++k)
			if (in<int>(n + 8 + 4) > 0 && e_junk(n + 8)) // come i riempimenti del client: indice > 0
				reinterpret_cast<tAggiungi>(LISTA_AGGIUNGI)(reinterpret_cast<void*>(lista), n + 8);
		return;
	}
	if (ids().empty())
		return;
	int k = 0;
	for (uintptr_t n = in<uintptr_t>(testa); n != testa && n != 0 && k < 10000; ++k) {
		uintptr_t dopo = in<uintptr_t>(n);
		if (e_junk(n + 8))
			cancella(lista, n, dopo);
		n = dopo;
	}
}

void filtra_sicuro(uintptr_t inv)
{
	__try {
		filtra(inv);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

void __fastcall mio_scroll(void* f, void*)
{
	uintptr_t p = reinterpret_cast<uintptr_t>(f);
	bool e_inventario = false;
	__try {
		e_inventario = vt(p) == VTABLE_INVENTARIO;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
	if (e_inventario && g_scheda_ok)
		filtra_sicuro(p);
	g_scroll(f);
}

// --- Quinta scheda ------------------------------------------------------------------------------------------------

void aggiungi_scheda(uintptr_t inv)
{
	uintptr_t schede = in<uintptr_t>(inv + 0xf8);
	if (vt(schede) != VTABLE_SCHEDE)
		return;
	int n = static_cast<int>((in<uintptr_t>(schede + 0xb8) - in<uintptr_t>(schede + 0xb4)) / 0x18);
	if (n != 4)
		return;
	int scelta = in<int>(schede + 0x7c); // AddTab torna alla prima scheda
	using tAggiungi = void(__thiscall*)(void* s, const char* testo);
	reinterpret_cast<tAggiungi>(AGGIUNGI_SCHEDA)(reinterpret_cast<void*>(schede), "Junk");
	*reinterpret_cast<int*>(schede + 0x7c) = scelta;
	void** v = *reinterpret_cast<void***>(schede);
	reinterpret_cast<void(__thiscall*)(void*)>(v[0x8c / 4])(reinterpret_cast<void*>(schede)); // come OnCreate
}

void aggiungi_scheda_sicuro(uintptr_t inv)
{
	__try {
		aggiungi_scheda(inv);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

void __fastcall mio_crea(void* f, void*, int w, int h)
{
	g_crea(f, w, h);
	if (g_scheda_ok)
		aggiungi_scheda_sicuro(reinterpret_cast<uintptr_t>(f));
}

// --- Trascinare sulle schede --------------------------------------------------------------------------------------

void segna(uintptr_t it)
{
	uint32_t id = leggi_id(it);
	if (id == 0)
		return;
	if (speciale(it)) {
		avvisa("[Junk] Refined, carded or enchanted items can't be junk.");
		return;
	}
	const std::vector<std::string>& l = pnt_lista(CHIAVE);
	std::string s = std::to_string(id);
	bool c_e = false;
	for (const std::string& e : l)
		c_e = c_e || e == s;
	if (!c_e && static_cast<int>(l.size()) >= LISTA_MAX) {
		avvisa("[Junk] The junk list is full.");
		return;
	}
	if (in<uint8_t>(it + 0x74) != 0) { // un preferito esce dai preferiti (stesso pacchetto della scheda Fav)
		char p[5] = { 0x07, 0x09, 0, 0, 0 };
		uint16_t indice = static_cast<uint16_t>(in<int>(it + 4));
		memcpy(p + 2, &indice, 2);
		pnt_manda_grezzo(p, 5);
	}
	if (!c_e && !pnt_lista_cambia(CHIAVE, 1, s))
		return;
	g_ids_versione = static_cast<size_t>(-1);
	rifai_inventario();
}

void togli(uint32_t id)
{
	if (pnt_lista_cambia(CHIAVE, 2, std::to_string(id))) {
		g_ids_versione = static_cast<size_t>(-1);
		rifai_inventario();
	}
}

void fine_trascinamento()
{
	void* m = reinterpret_cast<void*(__thiscall*)(void*)>(MODALITA_GIOCO)(reinterpret_cast<void*>(MODALITA));
	if (m == nullptr)
		return;
	void** v = *reinterpret_cast<void***>(m);
	using tMsg = int(__thiscall*)(void* m, int msg, int a, int b, int c, int d);
	reinterpret_cast<tMsg>(v[0x18 / 4])(m, FINE_TRASCINAMENTO, 0, 0, 0, 0);
}

// true = rilascio gestito qui (sulla scheda Junk); false = lo fa il client
bool rilascio(uintptr_t inv, int x, int y, const int* drag)
{
	if (in<int>(TRASCINA_SPENTO) != 0 || drag == nullptr || drag[0] != 1)
		return false;
	uintptr_t schede = in<uintptr_t>(inv + 0xf8);
	if (vt(schede) != VTABLE_SCHEDE || in<uintptr_t>(reinterpret_cast<uintptr_t>(drag) + 0x84) != schede)
		return false;
	using tNelPunto = int(__thiscall*)(void* s, int x, int y);
	int scheda = reinterpret_cast<tNelPunto>(SCHEDA_NEL_PUNTO)(reinterpret_cast<void*>(schede), x, y);
	uintptr_t it = oggetto(static_cast<int>(in<uint16_t>(reinterpret_cast<uintptr_t>(drag) + 4)));
	if (scheda == SCHEDA_JUNK) {
		if (it != 0)
			segna(it);
		fine_trascinamento(); // come la fine di 0x600ae0 (0x600c2a)
		return true;
	}
	if (it != 0 && e_junk(it))
		togli(leggi_id(it)); // poi il client fa il suo (sulla scheda Fav diventa un preferito)
	return false;
}

bool rilascio_sicuro(uintptr_t inv, int x, int y, const int* drag)
{
	__try {
		return rilascio(inv, x, y, drag);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

void __fastcall mio_rilascio(void* f, void*, int x, int y, int* drag)
{
	if (g_scheda_ok && rilascio_sicuro(reinterpret_cast<uintptr_t>(f), x, y, drag))
		return;
	g_rilascio(f, x, y, drag);
}

// --- Vendita agli NPC ---------------------------------------------------------------------------------------------

int riempi_vendita()
{
	uintptr_t testa = in<uintptr_t>(SESSIONE + VENDIBILI);
	if (testa == 0 || in<uintptr_t>(testa) == testa)
		return -1; // lista dei vendibili non ancora arrivata (o vuota): si riprova al prossimo fotogramma
	int messi = 0, k = 0;
	alignas(16) unsigned char copia[0x100];
	using tCopia = void(__thiscall*)(void* d, uintptr_t s);
	using tSessione = void(__thiscall*)(void* s, void* info);
	using tDistruggi = void(__thiscall*)(void* s);
	for (uintptr_t n = in<uintptr_t>(testa); n != testa && n != 0 && k < 10000; ++k) {
		uintptr_t dopo = in<uintptr_t>(n); // TOGLI_DAI_VENDIBILI puo' cancellare questo nodo
		uintptr_t it = oggetto(in<int>(n + 8 + 4));
		if (it != 0 && in<int>(n + 8 + 0x10) > 0 && e_junk(it)) {
			memset(copia, 0, sizeof(copia));
			reinterpret_cast<tCopia>(COPIA)(copia, n + 8); // quantita' = tutta quella vendibile
			reinterpret_cast<tSessione>(METTI_IN_VENDITA)(reinterpret_cast<void*>(SESSIONE), copia);
			reinterpret_cast<tSessione>(TOGLI_DAI_VENDIBILI)(reinterpret_cast<void*>(SESSIONE), copia);
			reinterpret_cast<tDistruggi>(STRINGA_DISTRUTTORE)(copia + 0x44);
			reinterpret_cast<tDistruggi>(STRINGA_DISTRUTTORE)(copia + 0x2c);
			++messi;
		}
		n = dopo;
	}
	return messi;
}

void vendita()
{
	if (vt(GESTORE) != GESTORE_VTABLE)
		return;
	uintptr_t f = in<uintptr_t>(GESTORE + CAMPO_VENDITA);
	if (f == 0 || vt(f) != VTABLE_VENDITA || in<int>(f + 0x28) == 0) {
		g_vendita_fatta = 0;
		return;
	}
	if (f == g_vendita_fatta)
		return;
	if (pnt_impostazione("junk_vendita") == 0 || ids().empty()) {
		g_vendita_fatta = f;
		return;
	}
	int messi = riempi_vendita();
	if (messi < 0)
		return;
	g_vendita_fatta = f;
	if (messi == 0)
		return;
	uintptr_t negozio = in<uintptr_t>(GESTORE + CAMPO_NEGOZIO);
	if (vt(negozio) == VTABLE_NEGOZIO)
		manda_msg(negozio, 0x17);
	manda_msg(f, 0x17);
	char riga[96];
	_snprintf_s(riga, sizeof(riga), _TRUNCATE, "[Junk] %d item%s put in the sell list.", messi, messi == 1 ? "" : "s");
	avvisa(riga);
}

// --- Avvio --------------------------------------------------------------------------------------------------------

bool cambia_vtable(uintptr_t vtable, int idx, uintptr_t atteso, void* nuova, void** vecchia)
{
	void** v = reinterpret_cast<void**>(vtable);
	if (reinterpret_cast<uintptr_t>(v[idx]) != atteso)
		return false;
	DWORD p;
	if (!VirtualProtect(&v[idx], sizeof(void*), PAGE_READWRITE, &p))
		return false;
	*vecchia = v[idx];
	v[idx] = nuova;
	VirtualProtect(&v[idx], sizeof(void*), p, &p);
	return true;
}

bool aggancia()
{
	if (memcmp(reinterpret_cast<const void*>(VALIDA_SCHEDA), VALIDA_BYTE, sizeof(VALIDA_BYTE)) != 0)
		return false;
	g_scroll = reinterpret_cast<tScroll>(pnt_aggancia(SCROLL, SCROLL_BYTE, sizeof(SCROLL_BYTE),
	                                                  reinterpret_cast<void*>(&mio_scroll), "junk (lista dell'inventario)"));
	if (g_scroll == nullptr)
		return false;
	void* vecchia = nullptr;
	if (!cambia_vtable(VTABLE_INVENTARIO, CREA_IDX, CREA, reinterpret_cast<void*>(&mio_crea), &vecchia))
		return false;
	g_crea = reinterpret_cast<tCrea>(vecchia);
	if (!cambia_vtable(VTABLE_INVENTARIO, RILASCIO_IDX, RILASCIO, reinterpret_cast<void*>(&mio_rilascio), &vecchia))
		return false;
	g_rilascio = reinterpret_cast<tRilascio>(vecchia);
	// la scheda salvata puo' essere la quinta (indice 4)
	uint8_t* p = reinterpret_cast<uint8_t*>(VALIDA_SCHEDA + 3);
	DWORD v;
	if (!VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &v))
		return false;
	*p = SCHEDA_JUNK;
	VirtualProtect(p, 1, v, &v);
	FlushInstructionCache(GetCurrentProcess(), p, 1);
	return true;
}

bool aggancia_sicuro()
{
	__try {
		return aggancia();
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

void lista_cambiata(int)
{
	g_ids_versione = static_cast<size_t>(-1);
	__try {
		rifai_inventario();
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

} // namespace

void junk_fotogramma()
{
	if (!g_scheda_ok)
		return;
	__try {
		vendita();
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

void junk_avvio()
{
	// tutti i pezzi insieme: senza uno di loro la scheda non deve comparire
	g_scheda_ok = aggancia_sicuro() && g_crea != nullptr && g_rilascio != nullptr;
	pnt_log("junk (scheda Junk dell'inventario e vendita agli NPC): %s", g_scheda_ok ? "agganciato" : "codice inatteso, spento");

	PntVoce v;
	v.scheda = "Interface";
	v.gruppo = "Inventory";
	v.chiave = "junk_vendita";
	v.titolo = "Put junk in the NPC sell list";
	v.aiuto = "Drag items onto the Junk tab of the inventory to mark them.";
	v.dove = PntSalva::Account;
	v.predefinito = 1;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Interface";
	v.gruppo = "Inventory";
	v.chiave = CHIAVE;
	v.titolo = "Junk items";
	v.aiuto = "Refined, carded or enchanted copies are never junk.";
	v.tipo = PntVoceTipo::Lista;
	v.lista = PntLista::Oggetti;
	v.dove = PntSalva::Account;
	v.massimo = LISTA_MAX;
	v.cambiata = &lista_cambiata;
	pnt_voce(v);
}
