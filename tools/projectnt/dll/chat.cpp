// Project NT: finestra della chat, scheda "Chat" di Project NT Settings (gruppo K, tools/projectnt/client/impostazioni_piano.md).
//
// Voci (08/12/2026, ordine scelto da Simone: prima altezza e larghezza, poi font e scala, poi nascondere e storico):
// 1) Chat width (chat_larghezza): la chat di Gravity e' sempre larga 600 px.
// 2) Maximum chat height (chat_righe_max): F10 e il bordino arrivano al massimo a 15 righe; qui si alza il tetto.
//
// Come funziona la chat del client 2022 (UINewChatWnd, vtable 0xd22cd0; trovato con un tracciatore l'08/12/2026):
// - 0x5ddb60 UINewChatWnd::SetLines(n), thiscall, ret 4: n righe (0-15, in [+0x30]); altezza = [+0x104] + 14 * (n + 3)
//   + [+0xfc], Resize (vtable + 4) con larghezza = [+0x14], poi le righe (UIChatHisBox, [+0xd4]..[+0xd8]) larghe
//   [+0x14] - 8 e i pulsanti in basso. La chiamano F10 (0x5d9308), il bordino (0x5d929c, tetto 15 in 0x5d927b) e
//   la creazione della finestra.
// - I due pulsanti a destra in basso hanno la x scritta nel codice: 0x24a e 0x23c (602-14 e 588-14 su 600), in
//   0x5c67cc/0x5c67d6 (creazione), 0x5d40d9/0x5d40f6, 0x5ddd30/37 e 0x5dde3e/45 (SetLines): li riscriviamo.
// - Disegno (vtable + 0x44 = 0x5ce6a0): bordi e righe gia' con [+0x14]; la barra in basso "dialog_bg.bmp" e' un'immagine
//   larga quanto la finestra di Gravity: se la chat e' piu' larga la ridisegniamo anche a destra.
#include "projectnt.hpp"

#include <algorithm>
#include <cctype>
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

const uint32_t CHAT_VTABLE = 0xd22cd0;
const uintptr_t SET_LINES = 0x5ddb60;
const uint8_t SET_LINES_BYTE[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x28 }; // push ebp; mov ebp,esp; sub esp,0x28
const int DISEGNA_IDX = 0x44 / 4;
const uintptr_t DISEGNA = 0x5ce6a0;

const int LARGHEZZA_GRAVITY = 600;
const int RIGHE_GRAVITY = 15;

// Costanti nel codice del client: indirizzo del numero (4 byte), valore originale
struct costante {
	uintptr_t dove;
	int32_t originale;
};
const costante TETTO_RIGHE[] = { { 0x5ddb9f, 15 }, { 0x5d927c, 15 } }; // mov eax, 15 / mov ecx, 15
const uintptr_t TETTO_RIGHE_CMP = 0x5ddba6;                            // cmp [ebp+8], 15 (un byte)
const costante PULSANTI_X[] = {
	{ 0x5c67cf, 0x24a }, { 0x5c67d9, 0x23c }, { 0x5d40da, 0x24a }, { 0x5d40f7, 0x23c },
	{ 0x5ddd33, 0x24a }, { 0x5ddd3a, 0x23c }, { 0x5dde41, 0x24a }, { 0x5dde48, 0x23c },
};

// Barra in basso (come il disegno di Gravity a 0x5ce7c8): solo se [0xee87e8] (modo chat acceso)
const char* const BARRA = "\xC0\xAF\xC0\xFA\xC0\xCE\xC5\xCD\xC6\xE4\xC0\xCC\xBD\xBA\\basic_interface\\dialog_bg.bmp";
const uintptr_t MODO_CHAT = 0xee87e8;
const uintptr_t NOME_RISORSA = 0x477720;   // cdecl (const char*) -> nome per il gestore
const uintptr_t GESTORE_RISORSE = 0x5032b0; // cdecl () -> gestore
const uintptr_t BITMAP = 0x500d00;          // thiscall (gestore, nome) -> bitmap: +0x114 larghezza, +0x118 altezza

const uintptr_t GESTORE_FINESTRE = 0xee87c8; // UIWindowMgr
const uintptr_t GESTORE_CHAT = 0x62f140;     // thiscall (gestore) -> finestra (SetLines esce subito se e' la chat)

using tGestoreChat = void*(__thiscall*)(void* gestore);
using tSetLines = void(__thiscall*)(void* chat, int righe);
using tDisegna = void(__thiscall*)(void* chat);
using tNomeRisorsa = void*(__cdecl*)(const char*);
using tGestore = void*(__cdecl*)();
using tBitmap = void*(__thiscall*)(void* gestore, void* nome);

tSetLines g_set_lines = nullptr;
tDisegna g_disegna = nullptr;
void* g_chat = nullptr;     // l'ultima chat vista (si controlla la vtable prima di usarla)
int g_x_applicata = 0;      // spostamento dei pulsanti gia' scritto nel codice
bool g_costanti_ok = false; // le costanti del codice sono quelle attese

bool scrivi(uintptr_t dove, const void* dati, size_t n)
{
	DWORD vecchia;
	if (!VirtualProtect(reinterpret_cast<void*>(dove), n, PAGE_EXECUTE_READWRITE, &vecchia))
		return false;
	memcpy(reinterpret_cast<void*>(dove), dati, n);
	VirtualProtect(reinterpret_cast<void*>(dove), n, vecchia, &vecchia);
	FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(dove), n);
	return true;
}

const int LARGHEZZA_MIN = 400, LARGHEZZA_MAX = 1400; // = la voce Chat width
int g_trascina_w = 0; // larghezza mentre si trascina il bordo destro (0 = non si trascina)

int larghezza()
{
	if (g_trascina_w > 0)
		return g_trascina_w;
	int w = pnt_impostazione("chat_larghezza");
	return w >= 300 && w <= 2000 ? w : LARGHEZZA_GRAVITY;
}

int righe_max()
{
	int n = pnt_impostazione("chat_righe_max");
	return n >= RIGHE_GRAVITY && n <= 100 ? n : RIGHE_GRAVITY;
}

// Scrive nel codice il tetto delle righe e la x dei pulsanti di destra per la larghezza attuale
void applica_costanti()
{
	if (!g_costanti_ok)
		return;
	int32_t tetto = righe_max();
	for (const auto& c : TETTO_RIGHE)
		scrivi(c.dove, &tetto, 4);
	uint8_t b = static_cast<uint8_t>(tetto);
	scrivi(TETTO_RIGHE_CMP, &b, 1);
	int d = larghezza() - LARGHEZZA_GRAVITY;
	if (d != g_x_applicata) {
		for (const auto& c : PULSANTI_X) {
			int32_t x = c.originale + d;
			scrivi(c.dove, &x, 4);
		}
		g_x_applicata = d;
	}
}

bool e_chat(void* f)
{
	__try {
		return f != nullptr && *reinterpret_cast<uint32_t*>(f) == CHAT_VTABLE;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

// Campo dove si scrive ([chat + 0x9c], creato a 0x5c6553: 460 x 16 in x 110): Gravity non lo ridimensiona mai.
const int CAMPO = 0x9c;
const int CAMPO_GRAVITY = 460;
const int CARATTERI_GRAVITY = 70;
const uintptr_t RESIZE_BASE = 0xa8d8c0; // UIWindow::Resize di base, thiscall (larghezza, altezza), ret 8 (come 0x5c6566)
using tResizeBase = void(__thiscall*)(void* finestra, int w, int h);

void allarga_campo(void* chat)
{
	__try {
		char* campo = reinterpret_cast<char**>(chat)[CAMPO / 4];
		if (campo == nullptr)
			return;
		int w = CAMPO_GRAVITY + reinterpret_cast<int*>(chat)[0x14 / 4] - LARGHEZZA_GRAVITY;
		int* dim = reinterpret_cast<int*>(campo + 0x14);
		if (w > 40 && dim[0] != w)
			reinterpret_cast<tResizeBase>(RESIZE_BASE)(campo, w, dim[1]);
		// caratteri al massimo nel campo ([campo + 0x88], 70 in Gravity, 0x5c659a): +20 (Simone, 08/12/2026)
		int* massimo = reinterpret_cast<int*>(campo + 0x88);
		if (*massimo == CARATTERI_GRAVITY)
			*massimo = CARATTERI_GRAVITY + 20;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

void sistema_maniglie(void* chat);
void rispezza(void* chat);
void disegna_icona(void* chat);
extern bool g_battaglia;
void chiudi_riga();
extern bool g_cursore_in_sospeso;
using tSendMsg = int(__thiscall*)(void* f, void* da, int msg, int v1, int v2, int v3, int v4);
extern tSendMsg g_chat_sendmsg;

void __fastcall mio_set_lines(void* chat, void*, int righe)
{
	if (e_chat(chat)) {
		g_chat = chat;
		applica_costanti();
		if (g_battaglia) // battle mode: /bm acceso anche dopo un cambio di mappa o un login
			*reinterpret_cast<uint8_t*>(0xee87ea) = 1;
		// SetLines rifa' la finestra con questa larghezza; non fa nulla (e allora non si tocca) se il gestore delle
		// finestre ha la chat in [0x62f140] (come fa lei all'inizio)
		if (reinterpret_cast<tGestoreChat>(GESTORE_CHAT)(reinterpret_cast<void*>(GESTORE_FINESTRE)) != chat)
		{
			reinterpret_cast<int*>(chat)[0x14 / 4] = larghezza();
			// x dell'icona del lucchetto (le altre icone in alto stanno alla sua sinistra): Gravity la calcola una volta
			// sola alla creazione (0x5c5cb7: larghezza - 20)
			reinterpret_cast<int*>(chat)[0xe8 / 4] = larghezza() - 20;
		}
	}
	g_set_lines(chat, righe);
	if (e_chat(chat)) {
		allarga_campo(chat);
		// mentre si trascina il bordo destro no: rimettere tutti i messaggi a ogni passo faceva calare gli FPS
		// (Simone, 08/12/2026); si rifa' quando si lascia il mouse
		if (g_trascina_w == 0 && !g_cursore_in_sospeso) {
			__try {
				rispezza(chat);
			} __except (EXCEPTION_EXECUTE_HANDLER) {
			}
		}
		if (g_chat_sendmsg != nullptr)
			sistema_maniglie(chat);
	}
}

// Barra in basso della larghezza della chat: dialog_bg.bmp (600 x 24) ha a sinistra l'angolo e le maniglie (x 1-2 e
// 95-106), poi il campo dove si scrive, poi un tratto liscio e l'angolo arrotondato. Si allunga (o accorcia) il campo
// alla colonna BARRA_COLONNA, come il campo vero ([chat + 0x9c], allarga_campo). Si disegna sopra quella di Gravity con la Blit della superficie della
// finestra ([finestra + 0x24], vtable + 0x10: x, y, larghezza, altezza, pixel a 32 bit, 0), come fa 0xa8dc00.
const int BARRA_COLONNA = 300; // colonna del centro da ripetere
std::vector<uint32_t> g_barra;
int g_barra_w = 0;
const void* g_barra_da = nullptr;

using tBlit = void(__thiscall*)(void* superficie, int x, int y, int w, int h, const uint32_t* pixel, int);

void __fastcall mio_disegna(void* chat, void*)
{
	g_disegna(chat);
	__try {
		disegna_icona(chat);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
	int w = reinterpret_cast<int*>(chat)[0x14 / 4];
	if (w == LARGHEZZA_GRAVITY || *reinterpret_cast<uint8_t*>(MODO_CHAT) == 0)
		return;
	__try {
		void* nome = reinterpret_cast<tNomeRisorsa>(NOME_RISORSA)(BARRA);
		void* gestore = reinterpret_cast<tGestore>(GESTORE_RISORSE)();
		char* bmp = static_cast<char*>(reinterpret_cast<tBitmap>(BITMAP)(gestore, nome));
		void* superficie = reinterpret_cast<void**>(chat)[0x24 / 4];
		if (bmp == nullptr || superficie == nullptr)
			return;
		int bw = *reinterpret_cast<int*>(bmp + 0x114), bh = *reinterpret_cast<int*>(bmp + 0x118);
		const uint32_t* px = *reinterpret_cast<const uint32_t* const*>(bmp + 0x11c);
		if (px == nullptr || bw <= BARRA_COLONNA || bh <= 0 || bh > 64 || w < 100)
			return;
		if (g_barra_w != w || g_barra_da != px) {
			g_barra.assign(static_cast<size_t>(w) * bh, 0);
			// colonna di partenza di ogni x: fino a BARRA_COLONNA uguale, poi la colonna ripetuta (chat piu' larga) o
			// saltata (piu' stretta), poi il resto spostato di d: cosi' il campo si allunga e la fine resta com'e'
			int d = w - bw;
			for (int y = 0; y < bh; ++y) {
				const uint32_t* da = px + static_cast<size_t>(y) * bw;
				uint32_t* a = g_barra.data() + static_cast<size_t>(y) * w;
				for (int x = 0; x < w; ++x) {
					int sx = x < BARRA_COLONNA ? x : (x < BARRA_COLONNA + d ? BARRA_COLONNA : x - d);
					a[x] = da[(std::max)(0, (std::min)(bw - 1, sx))];
				}
			}
			g_barra_w = w;
			g_barra_da = px;
		}
		int h = reinterpret_cast<int*>(chat)[0x18 / 4];
		uint8_t* chiave = reinterpret_cast<uint8_t*>(static_cast<char*>(superficie) + 0x28);
		uint8_t prima = *chiave;
		*chiave = *reinterpret_cast<int*>(bmp + 0x110) != 0;
		void** vt = *reinterpret_cast<void***>(superficie);
		reinterpret_cast<tBlit>(vt[0x10 / 4])(superficie, 0, h - bh, w, bh, g_barra.data(), 0);
		*chiave = prima;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

// I messaggi arrivano in chat spezzati ogni 94 caratteri (0x5d8161: push 0x5e; call 0xa84aa0, cdecl (testo, righe,
// caratteri)), poi le righe piu' larghe della chat vanno a capo per pixel (0x546070). 94 caratteri stanno in 600 px:
// con la chat piu' larga si spezzano piu' lunghi (piu' stretta: ci pensa l'a capo per pixel).
const uintptr_t SPEZZA_CHIAMATA = 0x5d816b;
const uintptr_t SPEZZA = 0xa84aa0;
const int SPEZZA_CARATTERI = 0x5e;
const int SPEZZA_MAX = 512;
using tSpezza = void(__cdecl*)(const char* testo, void* righe, int caratteri);

void __cdecl mio_spezza(const char* testo, void* righe, int caratteri)
{
	// Con l'a capo per pixel che segue larghezza e font della DLL il taglio ogni 94 caratteri non serve piu': spezzava i
	// messaggi lunghi (nome + 90 caratteri) in due pezzi, il secondo su una riga sua anche se c'era posto (Simone,
	// 08/12/2026). Si taglia solo oltre SPEZZA_MAX (un messaggio della chat e' al massimo ~255 caratteri)
	if (caratteri == SPEZZA_CARATTERI)
		caratteri = SPEZZA_MAX;
	reinterpret_cast<tSpezza>(SPEZZA)(testo, righe, caratteri);
}

bool aggancia_spezza()
{
	const uint8_t* c = reinterpret_cast<const uint8_t*>(SPEZZA_CHIAMATA);
	if (c[0] != 0xE8 || SPEZZA_CHIAMATA + 5 + *reinterpret_cast<const int32_t*>(c + 1) != SPEZZA || c[-2] != 0x51)
		return false;
	uint8_t nuova[5] = { 0xE8 };
	int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&mio_spezza) - (SPEZZA_CHIAMATA + 5));
	memcpy(nuova + 1, &rel, 4);
	return scrivi(SPEZZA_CHIAMATA, nuova, 5);
}

// --- A capo che segue la larghezza ---
// Ogni riquadro dei messaggi (UIChatHisBox, uno per scheda: [chat + 0xd4]..[+0xd8]) tiene le righe gia' spezzate: il
// client le spezza una volta sola, all'arrivo (0x546070, AddWrapped: a capo per pixel con la larghezza del riquadro, poi
// AddItem 0x546440 = vtable + 0xd0 per ogni riga), e le rispezza solo quando ricrea i riquadri (cambio di scheda).
// La DLL ricorda per ogni riquadro i pezzi come sono arrivati (testo, colore, terzo valore = nome, C string) e quando la
// larghezza cambia svuota il riquadro (vtable + 0xd4, ClearAll 0x54a360) e li rimette con AddWrapped.
struct Pezzo {
	std::string testo;
	int colore;
	std::string nome;
	bool con_nome;
};
struct Memoria {
	std::deque<Pezzo> pezzi;
	int larghezza = 0; // larghezza del riquadro quando sono stati spezzati
	int font = 0;      // e dimensione del font
};
std::unordered_map<void*, Memoria> g_memoria;
const uintptr_t AGGIUNGI_A_CAPO = 0x546070; // thiscall (testo, colore, nome), ret 0xc
const uintptr_t AGGIUNGI_RIGA = 0x546440;   // thiscall (testo, colore, nome), ret 0xc (vtable + 0xd0)
const uint8_t AGGIUNGI_BYTE[] = { 0x55, 0x8B, 0xEC, 0x6A, 0xFF }; // push ebp; mov ebp,esp; push -1 (tutte e due)
const int SVUOTA_IDX = 0xd4 / 4;
const uint32_t RIQUADRO_VTABLE = 0xd1a8a4;
using tAggiungi = void(__thiscall*)(void* box, const char* testo, int colore, const char* nome);
tAggiungi g_aggiungi_a_capo = nullptr;
tAggiungi g_aggiungi_riga = nullptr;
int g_dentro = 0;        // dentro AddWrapped: le righe che aggiunge non si ricordano
const int FONT_GRAVITY = 12; // dimensione del font della chat di Gravity
int font_chat();
int storico_chat();
bool riquadro_chat(void* box);
extern int g_font_chat;
bool g_rifacendo = false; // la DLL sta rimettendo i pezzi

size_t righe_riquadro(void* box)
{
	const char* const* v = reinterpret_cast<const char* const*>(static_cast<char*>(box) + 0x88);
	return static_cast<size_t>(v[1] - v[0]) / 0x18;
}

void ricorda(void* box, const char* testo, int colore, const char* nome)
{
	if (g_rifacendo || testo == nullptr)
		return;
	Memoria& m = g_memoria[box];
	if (righe_riquadro(box) == 0) // riquadro nuovo o svuotato dal client (anche uno nuovo allo stesso indirizzo)
		m.pezzi.clear();
	m.larghezza = reinterpret_cast<int*>(box)[0x14 / 4];
	m.font = riquadro_chat(box) ? font_chat() : FONT_GRAVITY; // spezzati con il font 12: da rifare
	m.pezzi.push_back({ testo, colore, nome != nullptr ? nome : "", nome != nullptr });
	size_t massimo = static_cast<size_t>((std::max)(storico_chat() * 2, reinterpret_cast<int*>(box)[0xec / 4]));
	while (m.pezzi.size() > massimo)
		m.pezzi.pop_front();
}

// A capo per parole. L'a capo del client (0xa93c00) e' per lettere: in Gravity le parole le teneva insieme il taglio
// ogni 94 caratteri a spazi (0xa84aa0), tolto dalla DLL (mio_spezza). La DLL spezza il messaggio agli spazi con la misura
// del client (0xa92350 con il font della chat) e passa ogni riga ad AddWrapped, che spezza per lettere solo una parola
// piu' lunga della riga. I colori "^RRGGBB" non si misurano e l'ultimo passa alla riga dopo.
using tMisura2 = int(__thiscall*)(void* f, const char* testo, int n, int a, int dimensione, int b, int c);

bool e_colore(const std::string& t, size_t i)
{
	if (i + 7 > t.size() || t[i] != '^')
		return false;
	for (size_t k = 1; k <= 6; ++k)
		if (!isxdigit(static_cast<unsigned char>(t[i + k])))
			return false;
	return true;
}

// Link degli oggetti (rAthena, ItemDatabase::create_item_link): "<ITEML>" + 5 cifre base62 (posizioni) + 1 (equip si'/no)
// + id in base62 + "%" raffinamento (2 cifre) + "&" aspetto + "'" grade + ")" carte ... + "</ITEML>". Il client li mostra
// come "<Nome>" (finestrelle figlie del riquadro, 0x552ab0): per andare a capo giusto si misura quel testo, non il codice
// (Simone, 08/12/2026: con il codice le righe uscivano troppo lunghe e il client le spezzava a meta' parola).
int base62(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'z') return c - 'a' + 10;
	if (c >= 'A' && c <= 'Z') return c - 'A' + 36;
	return -1;
}

std::string link_visibile(const std::string& codice)
{
	uint32_t id = 0;
	size_t i = 6; // 5 cifre delle posizioni + 1 equip
	for (; i < codice.size() && base62(codice[i]) >= 0; ++i)
		id = id * 62 + static_cast<uint32_t>(base62(codice[i]));
	int raff = 0;
	if (i < codice.size() && codice[i] == '%')
		for (size_t k = i + 1; k < codice.size() && k <= i + 2 && base62(codice[k]) >= 0; ++k)
			raff = raff * 62 + base62(codice[k]);
	std::string nome = "Unknown Item";
	int slot = 0;
	const PntOggetto* o = oggetti_pronti() ? oggetto(id) : nullptr;
	if (o != nullptr) {
		nome = o->nome;
		slot = o->slot;
	}
	std::string s = "<";
	if (raff > 0)
		s += "+" + std::to_string(raff) + " ";
	s += nome;
	if (slot > 0)
		s += " [" + std::to_string(slot) + "]";
	return s + ">";
}

std::string senza_link(const std::string& t)
{
	static const std::string APRI = "<ITEML>", CHIUDI = "</ITEML>";
	if (t.find(APRI) == std::string::npos)
		return t;
	std::string r;
	size_t i = 0;
	for (;;) {
		size_t a = t.find(APRI, i);
		size_t b = a == std::string::npos ? a : t.find(CHIUDI, a + APRI.size());
		if (b == std::string::npos) {
			r += t.substr(i);
			return r;
		}
		r += t.substr(i, a - i);
		r += link_visibile(t.substr(a + APRI.size(), b - a - APRI.size()));
		i = b + CHIUDI.size();
	}
}

int misura_riga(void* box, const std::string& riga)
{
	std::string t = senza_link(riga);
	std::string pulito;
	pulito.reserve(t.size());
	for (size_t i = 0; i < t.size();) {
		if (e_colore(t, i)) {
			i += 7;
			continue;
		}
		pulito += t[i++];
	}
	if (pulito.empty())
		return 0;
	return reinterpret_cast<tMisura2>(0xa92350)(box, pulito.c_str(), static_cast<int>(pulito.size()), 0, font_chat(), 0, 0);
}

std::string ultimo_colore(const std::string& t)
{
	std::string c;
	for (size_t i = 0; i < t.size(); ++i)
		if (e_colore(t, i))
			c = t.substr(i, 7);
	return c;
}

std::vector<std::string> spezza_parole(void* box, const std::string& testo, int w)
{
	std::vector<std::string> righe;
	std::string resto = testo;
	std::string colore;
	for (int giri = 0; !resto.empty() && giri < 100; ++giri) {
		std::string riga;
		if (misura_riga(box, resto) <= w) {
			riga = resto;
			resto.clear();
		} else {
			// lo spazio piu' a destra prima del quale la riga ci sta
			size_t taglio = std::string::npos;
			for (size_t i = resto.find(' ', 1); i != std::string::npos; i = resto.find(' ', i + 1)) {
				if (misura_riga(box, resto.substr(0, i)) > w)
					break;
				taglio = i;
			}
			if (taglio == std::string::npos) {
				// una parola sola piu' lunga della riga: va tutta ad AddWrapped, che la spezza per lettere
				size_t sp = resto.find(' ', 1);
				riga = resto.substr(0, sp);
				resto = sp == std::string::npos ? std::string() : resto.substr(sp + 1);
			} else {
				riga = resto.substr(0, taglio);
				resto = resto.substr(taglio + 1);
			}
		}
		std::string c = ultimo_colore(riga);
		righe.push_back(colore + riga);
		if (!c.empty())
			colore = c;
	}
	return righe;
}

void spezza_in(void* box, const char* testo, int w, std::vector<std::string>* out)
{
	*out = spezza_parole(box, testo != nullptr ? testo : "", w);
}

bool spezza_sicuro(void* box, const char* testo, int w, std::vector<std::string>* out)
{
	__try {
		spezza_in(box, testo, w, out);
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

void a_capo_parole(void* box, const char* testo, int colore, const char* nome)
{
	int w = reinterpret_cast<int*>(box)[0x14 / 4];
	if (reinterpret_cast<int*>(box)[0xac / 4] != 0) // come AddWrapped (0x5460b7)
		w -= 16;
	w -= 2; // margine: AddWrapped somma le lettere una per una e potrebbe trovare qualche pixel in piu'
	std::vector<std::string> righe;
	if (!spezza_sicuro(box, testo, w, &righe))
		righe.clear();
	if (righe.size() <= 1) {
		g_aggiungi_a_capo(box, testo, colore, nome);
		return;
	}
	for (const std::string& r : righe)
		g_aggiungi_a_capo(box, r.c_str(), colore, nome);
}

void __fastcall mio_aggiungi_a_capo(void* box, void*, const char* testo, int colore, const char* nome)
{
	__try {
		ricorda(box, testo, colore, nome);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
	bool chat = false;
	__try {
		chat = riquadro_chat(box);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
	++g_dentro;
	if (chat) { // a capo per parole, misurato con il font della chat
		++g_font_chat;
		a_capo_parole(box, testo, colore, nome);
		--g_font_chat;
	} else {
		g_aggiungi_a_capo(box, testo, colore, nome);
	}
	--g_dentro;
}

// Righe di storico: ogni riquadro ne tiene [riquadro + 0xec] (240, scritto dal costruttore a 0x53dab4); AddItem toglie
// la piu' vecchia quando sono gia' tante (0x5464e2, 0x54d1a0). La DLL scrive il numero scelto prima di ogni riga.
const int STORICO_GRAVITY = 240;
int storico_chat()
{
	int n = pnt_impostazione("chat_storico");
	return n < 50 || n > 2000 ? STORICO_GRAVITY / 2 : n;
}

// Quando un riquadro e' pieno il client toglie META' delle righe (0x54d1a0, 0x54cfd0, 0x54ce80: righe / 2): con 100
// righe se ne vedevano ~50 (Simone, 08/12/2026). Il limite del riquadro e' allora il doppio di quello scelto: restano
// sempre almeno le righe scelte (fra N e 2N).
void __fastcall mio_aggiungi_riga(void* box, void*, const char* testo, int colore, const char* nome)
{
	__try {
		if (riquadro_chat(box))
			reinterpret_cast<int*>(box)[0xec / 4] = storico_chat() * 2;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
	if (g_dentro == 0) {
		// Riga aggiunta direttamente (senza AddWrapped): chi la manda ha misurato con il font 12 di Gravity. Con un
		// font della chat diverso si passa per AddWrapped, che la rimisura con il font giusto e la manda a capo
		// (e la ricorda lui)
		bool a_capo = false;
		__try {
			a_capo = font_chat() != FONT_GRAVITY && g_aggiungi_a_capo != nullptr && riquadro_chat(box);
		} __except (EXCEPTION_EXECUTE_HANDLER) {
		}
		if (a_capo) {
			mio_aggiungi_a_capo(box, nullptr, testo, colore, nome);
			return;
		}
		__try {
			if (*reinterpret_cast<uint32_t*>(box) == RIQUADRO_VTABLE)
				ricorda(box, testo, colore, nome);
		} __except (EXCEPTION_EXECUTE_HANDLER) {
		}
	}
	g_aggiungi_riga(box, testo, colore, nome);
}

// I link degli oggetti sono finestrelle figlie del riquadro (tipo [+0x2c] = 0x1ae, riga in [+0x114], x in [+0x110]),
// in una lista [riquadro + 0xd8] (nodi: [+0] successivo, [+8]..[+0xc] vettore dei figli). ClearAll (0x54a360) svuota le
// righe ma non questi: rifacendo la chat restavano i link vecchi sulle righe nuove. ClearAll finisce con 0x54d1a0, che
// toglie (0xa94520) i link con la riga negativa: si mettono a -1 prima di svuotare.
const int TIPO_LINK = 0x1ae;
const int TIPO_LINK_OGGETTO = 0x1c8; // link <ITEML> (0x552110), lista [riquadro + 0xd0]: ClearAll (0x54cbc0) li toglie da solo

void togli_link(void* box)
{
	char* b = static_cast<char*>(box);
	char* testa = *reinterpret_cast<char**>(b + 0xd8);
	if (testa == nullptr)
		return;
	int giri = 0;
	for (char* n = *reinterpret_cast<char**>(testa); n != nullptr && n != testa && giri < 10000; n = *reinterpret_cast<char**>(n), ++giri) {
		void** inizio = *reinterpret_cast<void***>(n + 8);
		void** fine = *reinterpret_cast<void***>(n + 0xc);
		for (void** f = inizio; f != nullptr && f < fine; ++f) {
			char* figlio = static_cast<char*>(*f);
			if (figlio != nullptr && *reinterpret_cast<int*>(figlio + 0x2c) == TIPO_LINK)
				*reinterpret_cast<int*>(figlio + 0x114) = -1;
		}
	}
}

void togli_link_sicuro(void* box)
{
	__try {
		togli_link(box);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		pnt_log("chat: errore togliendo i link vecchi");
	}
}

void rimetti_pezzi(void* box, const Memoria& m)
{
	togli_link_sicuro(box);
	void** vt = *reinterpret_cast<void***>(box);
	reinterpret_cast<void(__thiscall*)(void*)>(vt[SVUOTA_IDX])(box);
	for (const Pezzo& p : m.pezzi)
		mio_aggiungi_a_capo(box, nullptr, p.testo.c_str(), p.colore, p.con_nome ? p.nome.c_str() : nullptr);
}

void rimetti(void* box, const Memoria& m)
{
	__try {
		rimetti_pezzi(box, m);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		pnt_log("chat: errore rimettendo i messaggi");
	}
}

// Dopo un cambio di larghezza: i riquadri della chat spezzati con un'altra larghezza si rifanno
void rispezza(void* chat)
{
	if (g_aggiungi_a_capo == nullptr || g_aggiungi_riga == nullptr)
		return;
	char* c = static_cast<char*>(chat);
	void** inizio = *reinterpret_cast<void***>(c + 0xd4);
	void** fine = *reinterpret_cast<void***>(c + 0xd8);
	for (void** b = inizio; b != nullptr && b < fine; ++b) {
		void* box = *b;
		if (box == nullptr || *reinterpret_cast<uint32_t*>(box) != RIQUADRO_VTABLE)
			continue;
		auto it = g_memoria.find(box);
		int w = reinterpret_cast<int*>(box)[0x14 / 4];
		if (it == g_memoria.end() || it->second.pezzi.empty() ||
			(it->second.larghezza == w && it->second.font == font_chat()))
			continue;
		if (righe_riquadro(box) == 0) {
			g_memoria.erase(it);
			continue;
		}
		Memoria copia = it->second;
		g_rifacendo = true;
		rimetti(box, copia);
		g_rifacendo = false;
		it->second.larghezza = w;
		it->second.font = font_chat();
	}
}

void aggancia_righe()
{
	g_aggiungi_a_capo = reinterpret_cast<tAggiungi>(pnt_aggancia(AGGIUNGI_A_CAPO, AGGIUNGI_BYTE, sizeof(AGGIUNGI_BYTE),
		reinterpret_cast<void*>(&mio_aggiungi_a_capo), "chat (a capo dei messaggi)"));
	g_aggiungi_riga = reinterpret_cast<tAggiungi>(pnt_aggancia(AGGIUNGI_RIGA, AGGIUNGI_BYTE, sizeof(AGGIUNGI_BYTE),
		reinterpret_cast<void*>(&mio_aggiungi_riga), "chat (righe dei messaggi)"));
}

// Una voce e' cambiata: si rifa' la chat con le sue righe di adesso (al massimo il tetto nuovo). Mentre si trascina il
// cursore Chat width delle impostazioni i messaggi non si rimettono (FPS): si rifa' tutto quando si lascia il mouse.
bool g_cursore_in_sospeso = false;
bool g_forza = false;

void rifai(int)
{
	if (g_set_lines == nullptr)
		return;
	// quando si lascia il mouse (chat_mouse) il cursore delle impostazioni risulta ancora preso: la finestra delle
	// impostazioni riceve il rilascio dopo la chat. Allora si rifa' comunque (g_forza)
	g_cursore_in_sospeso = !g_forza && impostazioni_cursore();
	applica_costanti();
	if (!e_chat(g_chat))
		return;
	int righe = reinterpret_cast<int*>(g_chat)[0x30 / 4];
	if (righe > righe_max())
		righe = righe_max();
	__try {
		mio_set_lines(g_chat, nullptr, righe);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

bool controlla_costanti()
{
	for (const auto& c : TETTO_RIGHE)
		if (*reinterpret_cast<int32_t*>(c.dove) != c.originale)
			return false;
	if (*reinterpret_cast<uint8_t*>(TETTO_RIGHE_CMP) != RIGHE_GRAVITY)
		return false;
	for (const auto& c : PULSANTI_X)
		if (*reinterpret_cast<int32_t*>(c.dove) != c.originale)
			return false;
	return true;
}

void aggancia_disegno()
{
	void** vt = reinterpret_cast<void**>(CHAT_VTABLE);
	if (reinterpret_cast<uintptr_t>(vt[DISEGNA_IDX]) != DISEGNA) {
		pnt_log("chat: disegno della chat inatteso, barra in basso non allungata");
		return;
	}
	DWORD vecchia;
	if (!VirtualProtect(&vt[DISEGNA_IDX], sizeof(void*), PAGE_READWRITE, &vecchia))
		return;
	g_disegna = reinterpret_cast<tDisegna>(vt[DISEGNA_IDX]);
	vt[DISEGNA_IDX] = reinterpret_cast<void*>(&mio_disegna);
	VirtualProtect(&vt[DISEGNA_IDX], sizeof(void*), vecchia, &vecchia);
}

// Bordo destro trascinabile (Simone, 08/12/2026). Il client ha gia' le "maniglie" per ridimensionare (vtable 0xd17bd4,
// costruttore 0x522510, 0xb0 byte; direzione in [+0x9c] con 0x5391f0: 1 = bordo destro, 2 = bordo in alto, quello della
// chat): mettono il cursore giusto e, trascinate, mandano al padre SendMsg(maniglia, 0xe, direzione, larghezza nuova,
// altezza nuova, 0). Si aggiunge alla chat una maniglia destra e si prende il suo messaggio (vtable + 0x88 della chat).
// Anche il bordino in alto (direzione 2) e' largo come la chat di Gravity (w - 26, creato a 0x5c6d1a): si allunga.
const uint32_t MANIGLIA_VTABLE = 0xd17bd4;
const int MANIGLIA_BYTE = 0xb0;
const uintptr_t NUOVO = 0xb461be;            // operator new (cdecl)
const uintptr_t MANIGLIA_CREA = 0x522510;    // costruttore, thiscall
const uintptr_t MANIGLIA_DIREZIONE = 0x5391f0; // thiscall (direzione), ret 4
const uintptr_t MANIGLIA_COLORI = 0x535660;  // thiscall (colore, colore), ret 8 (0x5c6d4c: magenta = trasparente)
const uintptr_t AGGIUNGI_FIGLIO = 0xa8d1e0;  // UIWindow::AddChild, thiscall (figlio), ret 4
const int MSG_RIDIMENSIONA = 0xe;
const int DIR_DESTRA = 1, DIR_ALTO = 2;
const int SENDMSG_IDX = 0x88 / 4;
const uintptr_t CHAT_SENDMSG = 0x5d7390;

using tNuovo = void*(__cdecl*)(size_t);
using tThis = void*(__thiscall*)(void*);
using tThisInt = void(__thiscall*)(void*, int);
using tThisInt2 = void(__thiscall*)(void*, int, int);
tSendMsg g_chat_sendmsg = nullptr;
void* g_maniglia = nullptr;    // maniglia destra
void* g_maniglia_di = nullptr; // la chat a cui e' attaccata

// Le maniglie della chat (figli con vtable 0xd17bd4): si sistemano la nostra (destra) e il bordino in alto
void sistema_maniglie(void* chat)
{
	__try {
		char* c = static_cast<char*>(chat);
		int w = reinterpret_cast<int*>(c)[0x14 / 4], h = reinterpret_cast<int*>(c)[0x18 / 4];
		int alto = reinterpret_cast<int*>(c)[0xfc / 4], basso = reinterpret_cast<int*>(c)[0x104 / 4];
		if (g_maniglia_di != chat) {
			void* m = reinterpret_cast<tNuovo>(NUOVO)(MANIGLIA_BYTE);
			if (m == nullptr)
				return;
			m = reinterpret_cast<tThis>(MANIGLIA_CREA)(m);
			reinterpret_cast<tThisInt>(MANIGLIA_DIREZIONE)(m, DIR_DESTRA);
			reinterpret_cast<tResizeBase>(RESIZE_BASE)(m, 6, 20);
			reinterpret_cast<tThisInt2>(MANIGLIA_COLORI)(m, static_cast<int>(0xffff00ff), static_cast<int>(0xffff00ff));
			reinterpret_cast<tThisInt>(AGGIUNGI_FIGLIO)(chat, reinterpret_cast<int>(m));
			g_maniglia = m;
			g_maniglia_di = chat;
			pnt_log("chat: maniglia destra aggiunta");
		}
		// la nostra: lungo il bordo destro, fra le schede in alto e la barra in basso
		int mh = (std::max)(6, h - alto - basso);
		reinterpret_cast<tResizeBase>(RESIZE_BASE)(g_maniglia, 6, mh);
		void** vt = *reinterpret_cast<void***>(g_maniglia);
		reinterpret_cast<tThisInt2>(vt[0x10 / 4])(g_maniglia, w - 6, alto);
		// il bordino in alto di Gravity
		char* testa = *reinterpret_cast<char**>(c + 0x50);
		char* nodo = *reinterpret_cast<char**>(testa);
		for (int i = 0; i < 80 && nodo != testa; ++i, nodo = *reinterpret_cast<char**>(nodo)) {
			int* f = *reinterpret_cast<int**>(nodo + 8);
			if (f != nullptr && static_cast<uint32_t>(f[0]) == MANIGLIA_VTABLE && f[0x9c / 4] == DIR_ALTO && f[5] != w - 26)
				reinterpret_cast<tResizeBase>(RESIZE_BASE)(f, w - 26, f[6]);
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

int __fastcall mio_chat_sendmsg(void* chat, void*, void* da, int msg, int v1, int v2, int v3, int v4)
{
	if (msg == MSG_RIDIMENSIONA && da != nullptr && da == g_maniglia && v1 == DIR_DESTRA) {
		int w = (std::max)(LARGHEZZA_MIN, (std::min)(LARGHEZZA_MAX, v2 & ~1));
		if (w != larghezza()) {
			g_trascina_w = w; // si salva quando si lascia il mouse (chat_mouse)
			__try {
				mio_set_lines(chat, nullptr, reinterpret_cast<int*>(chat)[0x30 / 4]);
			} __except (EXCEPTION_EXECUTE_HANDLER) {
			}
		}
		return 0;
	}
	return g_chat_sendmsg(chat, da, msg, v1, v2, v3, v4);
}

void aggancia_sendmsg()
{
	void** vt = reinterpret_cast<void**>(CHAT_VTABLE);
	if (reinterpret_cast<uintptr_t>(vt[SENDMSG_IDX]) != CHAT_SENDMSG) {
		pnt_log("chat: SendMsg della chat inattesa, niente bordo destro");
		return;
	}
	DWORD vecchia;
	if (!VirtualProtect(&vt[SENDMSG_IDX], sizeof(void*), PAGE_READWRITE, &vecchia))
		return;
	g_chat_sendmsg = reinterpret_cast<tSendMsg>(vt[SENDMSG_IDX]);
	vt[SENDMSG_IDX] = reinterpret_cast<void*>(&mio_chat_sendmsg);
	VirtualProtect(&vt[SENDMSG_IDX], sizeof(void*), vecchia, &vecchia);
}


// --- Dimensione del font della chat (Simone, 08/12/2026) ---
// Tutto il testo del client sceglie il font con 0x4d9a70 (thiscall (font, dimensione, ?, ?), ret 0x10; la chat usa
// dimensione 12): il riquadro dei messaggi la passa a 0xa95920 quando disegna (0x557ec0, vtable + 0x44), l'a capo per
// pixel (0xa93c00, dentro 0x546070) e la misura della chat prima di AddItem (0x5d8274, 0xa92350) la scrivono fissa.
// Mentre lavora uno di questi tre per la chat g_font_chat > 0 e la DLL cambia 12 con la dimensione scelta. L'altezza
// delle righe del riquadro e' [riquadro + 0xb8] (14 in Gravity, 0x53dabe): diventa dimensione + 2.
const int RIGA_GRAVITY = 14;
const uintptr_t FONT_SCEGLI = 0x4d9a70;
const uint8_t FONT_SCEGLI_BYTE[] = { 0x55, 0x8B, 0xEC, 0x8B, 0x55, 0x08 }; // push ebp; mov ebp,esp; mov edx,[ebp+8]
const uintptr_t MISURA_CHIAMATA = 0x5d8274; // call 0xa92350 (ecx = chat): larghezza del messaggio prima di AddItem
const uintptr_t MISURA = 0xa92350;          // thiscall (testo, n, ?, dimensione, ?, ?), ret 0x18
const uintptr_t RIQUADRO_DISEGNA = 0x557ec0;
const int RIQUADRO_DISEGNA_IDX = 0x44 / 4;
using tFontScegli = void(__thiscall*)(void* font, int quale, int dimensione, int a, int b);
using tMisura = int(__thiscall*)(void* f, const char* testo, int n, int a, int dimensione, int b, int c);
tFontScegli g_font_scegli = nullptr;
tDisegna g_riquadro_disegna = nullptr;
int g_font_chat = 0;

int font_chat()
{
	int f = pnt_impostazione("chat_font");
	return f < 8 || f > 30 ? FONT_GRAVITY : f;
}

int riga_chat()
{
	return RIGA_GRAVITY + font_chat() - FONT_GRAVITY;
}

// Il riquadro e' uno di quelli della chat (le schede)?
bool riquadro_chat(void* box)
{
	if (box == nullptr || !e_chat(g_chat))
		return false;
	char* c = static_cast<char*>(g_chat);
	void** inizio = *reinterpret_cast<void***>(c + 0xd4);
	void** fine = *reinterpret_cast<void***>(c + 0xd8);
	for (void** b = inizio; b != nullptr && b < fine; ++b)
		if (*b == box)
			return true;
	// riquadro appena ricreato dal client (cambio di scheda), non ancora nella lista: ha gia' la chat come padre
	// ([+0x10], scritto da AddChild 0xa8d1e0)
	return *reinterpret_cast<uint32_t*>(box) == RIQUADRO_VTABLE && reinterpret_cast<void**>(box)[0x10 / 4] == g_chat;
}

void __fastcall mio_font_scegli(void* font, void*, int quale, int dimensione, int a, int b)
{
	if (g_font_chat > 0 && dimensione == FONT_GRAVITY)
		dimensione = font_chat();
	g_font_scegli(font, quale, dimensione, a, b);
}

int __fastcall mia_misura(void* f, void*, const char* testo, int n, int a, int dimensione, int b, int c)
{
	++g_font_chat;
	int w = reinterpret_cast<tMisura>(MISURA)(f, testo, n, a, dimensione, b, c);
	--g_font_chat;
	return w;
}

// I link degli oggetti: la x la calcola il client una volta sola, quando arriva il messaggio (0x552ab0: misura del testo
// prima del link a 12, meno [riquadro + 0x9c], in [link + 0x110]), e a ogni disegno 0x54f330 li rimette li'. Cambiando
// font o larghezza (anche mentre si trascina, quando i messaggi non sono ancora rifatti) restavano fuori posto e della
// grandezza vecchia (Simone, 08/12/2026). Dopo ogni disegno del riquadro la DLL li rimette sul testo disegnato davvero:
// cerca il testo del link ([link + 0x7c]) nella sua riga, misura quello che c'e' prima con il font della chat e, se la
// grandezza e' cambiata, rifa' il testo del link (SetText 0x54c6a0) e la sua larghezza (0x564120, come alla creazione).
using tTestoLink = void(__thiscall*)(void* f, const char* testo, int colore, int a, int dimensione, int b, int c);
extern tTestoLink g_testo_link;
const uintptr_t LINK_LARGHEZZA = 0x564120; // thiscall (larghezza, altezza), ret 8
const int LINK_MAX = 256;
const int PREFISSO_MAX = 1024;

// std::string di MSVC: testo dentro fino a 15 caratteri, poi puntatore; lunghezza in +0x10, capacita' in +0x14
const char* testo_std(const char* s, size_t* n)
{
	*n = *reinterpret_cast<const size_t*>(s + 0x10);
	return *reinterpret_cast<const size_t*>(s + 0x14) >= 0x10 ? *reinterpret_cast<const char* const*>(s) : s;
}

int misura_chat(void* box, const char* t)
{
	return reinterpret_cast<tMisura>(MISURA)(box, t, 0, 0, FONT_GRAVITY, 0, 0);
}

struct LinkRiga { char* f; int riga; int x; int campo_x; };

// Due tipi di link nel riquadro: i vecchi (0x552ab0, tipo 0x1ae, lista [riquadro + 0xd8], x/riga in +0x110/+0x114,
// messi a posto da 0x54f330) e quelli degli oggetti con le informazioni (<ITEML>, 0x552110, tipo 0x1c8, lista
// [riquadro + 0xd0], x/riga in +0x1e0/+0x1e4, messi a posto da 0x54ee30: @mi, drop rari, link dei giocatori). Tutti e
// due hanno il testo in +0x7c e la dimensione in +0xc8 (stessa SetText 0x54c6a0).
struct TipoLink { int lista; int tipo; int x; int riga; };
const TipoLink TIPI_LINK[] = { { 0xd8, 0x1ae, 0x110, 0x114 }, { 0xd0, 0, 0x1e0, 0x1e4 } };

void riallinea_link(void* box)
{
	char* b = static_cast<char*>(box);
	// testo allineato a destra (0x557f70: altra lingua): li lascia come li mette il client
	if (*reinterpret_cast<int*>(0x1226950) == 0x13 && *reinterpret_cast<uint8_t*>(0xee8830) != 0)
		return;
	int alta = *reinterpret_cast<int*>(b + 0xb8);
	if (alta <= 0)
		return;
	char* righe = *reinterpret_cast<char**>(b + 0x88);
	char* righe_fine = *reinterpret_cast<char**>(b + 0x8c);
	if (righe == nullptr || righe_fine <= righe)
		return;
	int n = static_cast<int>((righe_fine - righe) / 0x18);
	int prima = *reinterpret_cast<int*>(b + 0x98);
	int ultima = *reinterpret_cast<int*>(b + 0x18) / alta - *reinterpret_cast<int*>(b + 0xa8) + prima;
	if (ultima > n)
		ultima = n;
	int font = font_chat();
	int scosta = *reinterpret_cast<int*>(b + 0x9c);

	// link delle righe visibili (gli altri 0x54f330 / 0x54ee30 li hanno gia' messi fuori vista)
	LinkRiga lista[LINK_MAX];
	int k = 0;
	for (const TipoLink& t : TIPI_LINK) {
		char* testa = *reinterpret_cast<char**>(b + t.lista);
		if (testa == nullptr)
			continue;
		int giri = 0;
		for (char* nodo = *reinterpret_cast<char**>(testa); nodo != nullptr && nodo != testa && giri < 10000 && k < LINK_MAX;
			nodo = *reinterpret_cast<char**>(nodo), ++giri) {
			void** inizio = *reinterpret_cast<void***>(nodo + 8);
			void** fine = *reinterpret_cast<void***>(nodo + 0xc);
			for (void** f = inizio; f != nullptr && f < fine && k < LINK_MAX; ++f) {
				char* figlio = static_cast<char*>(*f);
				if (figlio == nullptr || (t.tipo != 0 && *reinterpret_cast<int*>(figlio + 0x2c) != t.tipo))
					continue;
				int riga = *reinterpret_cast<int*>(figlio + t.riga);
				if (riga < prima || riga >= ultima)
					continue;
				lista[k++] = { figlio, riga, *reinterpret_cast<int*>(figlio + t.x), t.x };
			}
		}
	}
	// in ordine di riga e di x: due link uguali sulla stessa riga prendono il primo e il secondo posto
	for (int i = 1; i < k; ++i)
		for (int j = i; j > 0 && (lista[j].riga < lista[j - 1].riga ||
			(lista[j].riga == lista[j - 1].riga && lista[j].x < lista[j - 1].x)); --j) {
			LinkRiga t = lista[j]; lista[j] = lista[j - 1]; lista[j - 1] = t;
		}

	int riga_ora = -1;
	size_t cursore = 0;
	static char prefisso[PREFISSO_MAX];
	static char testo[PREFISSO_MAX];
	for (int i = 0; i < k; ++i) {
		char* f = lista[i].f;
		if (lista[i].riga != riga_ora) {
			riga_ora = lista[i].riga;
			cursore = 0;
		}
		size_t nl = 0, nt = 0;
		const char* linea = testo_std(righe + riga_ora * 0x18, &nl);
		const char* lt = testo_std(f + 0x7c, &nt);
		if (nt == 0 || nt >= PREFISSO_MAX)
			continue;
		size_t pos = static_cast<size_t>(-1);
		for (size_t p = cursore; p + nt <= nl; ++p)
			if (memcmp(linea + p, lt, nt) == 0) {
				pos = p;
				break;
			}
		if (pos == static_cast<size_t>(-1) || pos >= PREFISSO_MAX)
			continue; // non trovato: resta dove l'ha messo il client
		cursore = pos + nt;
		memcpy(prefisso, linea, pos);
		prefisso[pos] = 0;
		int x = misura_chat(box, prefisso) - scosta;

		if (*reinterpret_cast<int*>(f + 0xc8) != font && g_testo_link != nullptr) {
			memcpy(testo, lt, nt);
			testo[nt] = 0;
			// SetText scrive lo stesso colore nei tre campi: si tengono quelli di adesso (es. mouse sopra)
			int c1 = *reinterpret_cast<int*>(f + 0xb4), c2 = *reinterpret_cast<int*>(f + 0xb8), c3 = *reinterpret_cast<int*>(f + 0xbc);
			g_testo_link(f, testo, c3, *reinterpret_cast<int*>(f + 0xcc), font,
				*reinterpret_cast<uint8_t*>(f + 0xc4), *reinterpret_cast<uint8_t*>(f + 0xc5));
			*reinterpret_cast<int*>(f + 0xb4) = c1;
			*reinterpret_cast<int*>(f + 0xb8) = c2;
			*reinterpret_cast<int*>(f + 0xbc) = c3;
			reinterpret_cast<void(__thiscall*)(void*, int, int)>(LINK_LARGHEZZA)(f, misura_chat(box, testo) + 1,
				*reinterpret_cast<int*>(f + 0x18));
		}
		*reinterpret_cast<int*>(f + lista[i].campo_x) = x;
		void** vt = *reinterpret_cast<void***>(f);
		reinterpret_cast<void(__thiscall*)(void*, int, int)>(vt[0x10 / 4])(f, x + 1, (riga_ora - prima) * alta + 2);
	}
}

void riallinea_link_sicuro(void* box)
{
	__try {
		riallinea_link(box);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		static int errori = 0;
		if (errori++ < 5)
			pnt_log("chat link: errore rimettendo i link (codice %08X)", GetExceptionCode());
	}
}

void disegna_riquadro(void* box, tDisegna originale)
{
	bool chat = false;
	__try {
		if (riquadro_chat(box)) {
			chat = true;
			reinterpret_cast<int*>(box)[0xb8 / 4] = riga_chat();
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
	if (chat)
		++g_font_chat;
	originale(box);
	if (chat)
		riallinea_link_sicuro(box); // con g_font_chat > 0: misure con il font della chat
	if (chat)
		--g_font_chat;
}

void __fastcall mio_riquadro_disegna(void* box, void*)
{
	disegna_riquadro(box, g_riquadro_disegna);
}

// Il riquadro ha un secondo disegno (vtable + 0x120, 0x557c70: sfondo col colore di [+0x120..+0x128]), che il client usa
// in certi momenti (visto mentre si trascina il cursore del font): scrive anche lui il testo a 12 e rimette i link al loro
// posto (0x54f330). Senza aggancio, trascinando il cursore del font il testo tornava a 12 e i link restavano visibili
// (Simone, 08/12/2026).
const uintptr_t RIQUADRO_DISEGNA2 = 0x557c70;
const int RIQUADRO_DISEGNA2_IDX = 0x120 / 4;
tDisegna g_riquadro_disegna2 = nullptr;

void __fastcall mio_riquadro_disegna2(void* box, void*)
{
	disegna_riquadro(box, g_riquadro_disegna2);
}

// Testo dei link degli oggetti: la finestrella del link (0x552ab0) prende testo, colore e dimensione con SetText 0x54c6a0
// (thiscall (testo, colore, ?, dimensione, ?, ?), ret 0x18; dimensione in [+0xc8], altezza = dimensione + 2) e poi si
// disegna da sola con quella dimensione, fuori dal disegno del riquadro: restava a 12 sopra il testo piu' grande.
// Quando nasce dentro la chat (g_font_chat > 0) prende la dimensione della chat.
const uintptr_t TESTO_LINK = 0x54c6a0;
const uint8_t TESTO_LINK_BYTE[] = { 0x55, 0x8B, 0xEC, 0x6A, 0xFF }; // push ebp; mov ebp,esp; push -1
tTestoLink g_testo_link = nullptr;

// Un link gia' nella chat (ripreso piu' tardi, es. colore al passaggio del mouse): tipo 0x1ae e padre un riquadro della chat
bool link_della_chat(void* f)
{
	__try {
		char* p = static_cast<char*>(f);
		int tipo = *reinterpret_cast<int*>(p + 0x2c);
		return (tipo == TIPO_LINK || tipo == TIPO_LINK_OGGETTO) && riquadro_chat(*reinterpret_cast<void**>(p + 0x10));
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

void __fastcall mio_testo_link(void* f, void*, const char* testo, int colore, int a, int dimensione, int b, int c)
{
	if (dimensione == FONT_GRAVITY && (g_font_chat > 0 || link_della_chat(f)))
		dimensione = font_chat();
	g_testo_link(f, testo, colore, a, dimensione, b, c);
}

void aggancia_font()
{
	// misura prima di AddItem
	const uint8_t* c = reinterpret_cast<const uint8_t*>(MISURA_CHIAMATA);
	if (c[0] != 0xE8 || MISURA_CHIAMATA + 5 + *reinterpret_cast<const int32_t*>(c + 1) != MISURA) {
		pnt_log("chat: misura dei messaggi inattesa, font della chat non cambiato");
		return;
	}
	// disegno dei riquadri (vtable condivisa: si guarda che il riquadro sia della chat)
	void** vt = reinterpret_cast<void**>(RIQUADRO_VTABLE);
	if (reinterpret_cast<uintptr_t>(vt[RIQUADRO_DISEGNA_IDX]) != RIQUADRO_DISEGNA) {
		pnt_log("chat: disegno dei messaggi inatteso, font della chat non cambiato");
		return;
	}
	g_font_scegli = reinterpret_cast<tFontScegli>(pnt_aggancia(FONT_SCEGLI, FONT_SCEGLI_BYTE, sizeof(FONT_SCEGLI_BYTE),
		reinterpret_cast<void*>(&mio_font_scegli), "chat (scelta del font)"));
	if (g_font_scegli == nullptr)
		return;
	g_testo_link = reinterpret_cast<tTestoLink>(pnt_aggancia(TESTO_LINK, TESTO_LINK_BYTE, sizeof(TESTO_LINK_BYTE),
		reinterpret_cast<void*>(&mio_testo_link), "chat (font dei link)"));
	uint8_t nuova[5] = { 0xE8 };
	int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&mia_misura) - (MISURA_CHIAMATA + 5));
	memcpy(nuova + 1, &rel, 4);
	scrivi(MISURA_CHIAMATA, nuova, 5);
	DWORD vecchia;
	if (!VirtualProtect(&vt[RIQUADRO_DISEGNA_IDX], sizeof(void*), PAGE_READWRITE, &vecchia))
		return;
	g_riquadro_disegna = reinterpret_cast<tDisegna>(vt[RIQUADRO_DISEGNA_IDX]);
	vt[RIQUADRO_DISEGNA_IDX] = reinterpret_cast<void*>(&mio_riquadro_disegna);
	VirtualProtect(&vt[RIQUADRO_DISEGNA_IDX], sizeof(void*), vecchia, &vecchia);
	if (reinterpret_cast<uintptr_t>(vt[RIQUADRO_DISEGNA2_IDX]) == RIQUADRO_DISEGNA2 &&
		VirtualProtect(&vt[RIQUADRO_DISEGNA2_IDX], sizeof(void*), PAGE_READWRITE, &vecchia)) {
		g_riquadro_disegna2 = reinterpret_cast<tDisegna>(vt[RIQUADRO_DISEGNA2_IDX]);
		vt[RIQUADRO_DISEGNA2_IDX] = reinterpret_cast<void*>(&mio_riquadro_disegna2);
		VirtualProtect(&vt[RIQUADRO_DISEGNA2_IDX], sizeof(void*), vecchia, &vecchia);
	} else {
		pnt_log("chat: secondo disegno dei messaggi inatteso");
	}
}

// --- Battle mode (Simone, 08/12/2026) ---
// Gravity ha gia' /bm (0x77f13c): il flag [0xee87ea] fa andare lettere e tasti alle scorciatoie quando la riga della chat
// e' chiusa (la "linea grigia"), e Invio con la riga vuota la chiude. La nostra battle mode accende /bm e in piu' non
// lascia aprire la riga: Invio apre la riga con 0x5b8fd0 (thiscall chat, chiamata da 0x511ef0, 0x63f00b, 0x77f189), che
// con la battle mode accesa e la riga chiusa non fa nulla. Si accende dalle impostazioni o con un pulsantino (niente
// tasto: tolto da Simone l'08/12/2026) a sinistra delle icone in alto della chat (clic: vtable + 0x58, OnLBtnDown
// (x, y) relativi alla finestra, come il lucchetto di 0x5d1b50).
const uintptr_t BM_FLAG = 0xee87ea;              // /bm di Gravity
const uintptr_t APRI_RIGA = 0x5b8fd0;            // Invio: apre (o chiude, con /bm e la riga vuota) la riga della chat
const uint8_t APRI_RIGA_BYTE[] = { 0x55, 0x8B, 0xEC, 0x51, 0x80, 0x3D, 0xE8, 0x87, 0xEE, 0x00, 0x00 };
const uintptr_t RIGA_POSIZIONA = 0x5d4050;       // thiscall (chat): rifa' la chat con la riga aperta o chiusa
const uintptr_t FUOCO = 0x643b10;                // thiscall (gestore, finestra): fuoco della tastiera (0 = nessuna)
const uintptr_t AVVISA = 0x642fb0;               // thiscall (gestore, messaggio, a, b, c, d), ret 0x14
const int CLIC_IDX = 0x58 / 4;
const uintptr_t CLIC = 0x5d1b50;
const int ICONA = 11;
const int ICONA_Y = 3; // il lucchetto e' a y 4 (0x5ce894), le icone sono alte 9-10
using tChat = void(__thiscall*)(void* chat);
using tFuoco = void(__thiscall*)(void* gestore, void* finestra);
using tAvvisa = int(__thiscall*)(void* gestore, int messaggio, int a, int b, int c, int d);
using tClic = void(__thiscall*)(void* chat, int x, int y);
tChat g_apri_riga = nullptr;
tClic g_clic = nullptr;
bool g_battaglia = false;
uint8_t g_bm_prima = 1; // /bm di Gravity prima della battle mode (acceso se la battle mode era gia' accesa al login)
int g_icona_x = -1; // x dell'icona nella chat (relativa), -1 = non disegnata

bool riga_aperta()
{
	return *reinterpret_cast<uint8_t*>(MODO_CHAT) != 0;
}

void scrivi_in_chat(const char* testo)
{
	reinterpret_cast<tAvvisa>(AVVISA)(reinterpret_cast<void*>(GESTORE_FINESTRE), 1, reinterpret_cast<int>(testo),
		0x64ffff, 0, 0);
}

void chiudi_riga()
{
	if (!e_chat(g_chat) || !riga_aperta())
		return;
	*reinterpret_cast<uint8_t*>(MODO_CHAT) = 0; // come 0x5b9004
	reinterpret_cast<tChat>(RIGA_POSIZIONA)(g_chat);
	reinterpret_cast<tFuoco>(FUOCO)(reinterpret_cast<void*>(GESTORE_FINESTRE), nullptr);
}

void messaggio_battaglia(bool on)
{
	std::string m = on ? std::string("Battle mode ON: Enter does not open the chat, keys use your shortcuts.")
	                   : std::string("Battle mode OFF: press Enter to chat.");
	scrivi_in_chat(m.c_str());
}

// Accende o spegne (messaggio = scritto in chat)
void battaglia_applica(bool on, bool messaggio)
{
	bool cambia = on != g_battaglia;
	g_battaglia = on;
	__try {
		if (on) {
			if (cambia)
				g_bm_prima = *reinterpret_cast<uint8_t*>(BM_FLAG);
			*reinterpret_cast<uint8_t*>(BM_FLAG) = 1;
			chiudi_riga();
		} else if (cambia) {
			// /bm torna com'era prima della battle mode: spento, la riga della chat non si chiude piu' con Invio
			// (Simone, 08/12/2026, che aveva /bm acceso). La riga resta chiusa: si apre con Invio (Simone, 08/12/2026)
			*reinterpret_cast<uint8_t*>(BM_FLAG) = g_bm_prima;
		}
		if (cambia) {
			reinterpret_cast<tAvvisa>(AVVISA)(reinterpret_cast<void*>(GESTORE_FINESTRE), 3, 0, 0, 0, 0); // come /bm
			if (messaggio)
				messaggio_battaglia(on);
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

void battaglia_cambiata(int v)
{
	battaglia_applica(v != 0, true);
}

void __fastcall mio_apri_riga(void* chat, void*)
{
	if (g_battaglia && !riga_aperta())
		return; // battle mode: Invio non apre la chat
	g_apri_riga(chat);
}

// Icona 11 x 11 come le altre in alto: quadratino con il bordo bianco, dentro due spade incrociate scure su arancio
// (accesa) o grigio (spenta)
const char* const ICONA_DISEGNO[ICONA] = {
	".WWWWWWWWW.",
	"WFFFFFFFFFW",
	"WFSFFFFFSFW",
	"WFFSFFFSFFW",
	"WFFFSFSFFFW",
	"WFFFFSFFFFW",
	"WFFFSFSFFFW",
	"WFSSFFFSSFW",
	"WFFSFFFSFFW",
	"WFFFFFFFFFW",
	".WWWWWWWWW.",
};

// x della prima icona in alto della chat (la piu' a sinistra fra i figli nella striscia in alto). Le coordinate dei
// figli ([+0x1c], [+0x20]) sono gia' relative alla chat: X rosa 724, poi 735, 751, 761 con la chat larga 794 e il
// lucchetto (disegnato, non figlio) a 774 (log del 08/12/2026)
int icone_inizio(void* chat)
{
	char* c = static_cast<char*>(chat);
	int w = *reinterpret_cast<int*>(c + 0x14);
	int minimo = *reinterpret_cast<int*>(c + 0xe8); // lucchetto
	uintptr_t testa = *reinterpret_cast<uintptr_t*>(c + 0x50);
	if (testa < 0x10000)
		return minimo;
	uintptr_t nodo = *reinterpret_cast<uintptr_t*>(testa);
	for (int k = 0; nodo != testa && nodo >= 0x10000 && k < 200; ++k) {
		uintptr_t f = *reinterpret_cast<uintptr_t*>(nodo + 8);
		if (f >= 0x10000 && *reinterpret_cast<int*>(f + 0x28) != 0) {
			int x = *reinterpret_cast<int*>(f + 0x1c), y = *reinterpret_cast<int*>(f + 0x20);
			int fw = *reinterpret_cast<int*>(f + 0x14), fh = *reinterpret_cast<int*>(f + 0x18);
			if (y >= 0 && y < 14 && fh <= 16 && fw <= 20 && x > w / 2 && x < minimo)
				minimo = x;
		}
		nodo = *reinterpret_cast<uintptr_t*>(nodo);
	}
	return minimo;
}

void disegna_icona(void* chat)
{
	void* superficie = reinterpret_cast<void**>(chat)[0x24 / 4];
	if (superficie == nullptr)
		return;
	// La X rosa e' l'indicatore di /bm di Gravity: la chat la disegna solo con /bm acceso (0x5ce808), a sinistra del cerchio
	// blu ([chat + 0x10c], primo figlio) e ne scrive la x in [chat + 0xec] (0x5ce853). Le spade stanno a sinistra della X
	// se c'e', altrimenti del cerchio, sempre a 2 px come le icone di Gravity (Simone, 08/12/2026)
	int sinistra = icone_inizio(chat);
	if (*reinterpret_cast<uint8_t*>(BM_FLAG) != 0) {
		int xx = reinterpret_cast<int*>(chat)[0xec / 4];
		if (xx > 0 && xx < sinistra)
			sinistra = xx;
	}
	int x = sinistra - ICONA - 2;
	if (x < 0)
		return;
	static uint32_t px[ICONA * ICONA];
	uint32_t fondo = g_battaglia ? 0xFFFF8C1A : 0xFF9A9A9A;
	uint32_t spade = g_battaglia ? 0xFF4A1A00 : 0xFF303030;
	for (int y = 0; y < ICONA; ++y)
		for (int k = 0; k < ICONA; ++k) {
			char c = ICONA_DISEGNO[y][k];
			px[y * ICONA + k] = c == 'W' ? 0xFFFFFFFF : c == 'F' ? fondo : c == 'S' ? spade : 0xFFFF00FF;
		}
	// [superficie + 0x28] = magenta trasparente per la Blit; si rimette com'era: e' anche lo stato della superficie
	// (lasciato a 1 la chat diventava tutta magenta, Simone 08/12/2026)
	uint8_t* chiave = reinterpret_cast<uint8_t*>(static_cast<char*>(superficie) + 0x28);
	uint8_t prima = *chiave;
	*chiave = 1;
	void** vt = *reinterpret_cast<void***>(superficie);
	reinterpret_cast<tBlit>(vt[0x10 / 4])(superficie, x, ICONA_Y, ICONA, ICONA, px, 0);
	*chiave = prima;
	g_icona_x = x;
}

void __fastcall mio_clic(void* chat, void*, int x, int y)
{
	if (g_icona_x >= 0 && y >= 0 && y < 16 && x >= g_icona_x - 1 && x < g_icona_x + ICONA + 1) {
		pnt_imposta("chat_battaglia", g_battaglia ? 0 : 1); // salva e applica (battaglia_cambiata)
		return;
	}
	g_clic(chat, x, y);
}

void aggancia_battaglia()
{
	g_apri_riga = reinterpret_cast<tChat>(pnt_aggancia(APRI_RIGA, APRI_RIGA_BYTE, sizeof(APRI_RIGA_BYTE),
		reinterpret_cast<void*>(&mio_apri_riga), "chat (Invio apre la riga)"));
	void** vt = reinterpret_cast<void**>(CHAT_VTABLE);
	if (reinterpret_cast<uintptr_t>(vt[CLIC_IDX]) != CLIC) {
		pnt_log("chat: clic della chat inatteso, niente pulsantino della battle mode");
		return;
	}
	DWORD vecchia;
	if (!VirtualProtect(&vt[CLIC_IDX], sizeof(void*), PAGE_READWRITE, &vecchia))
		return;
	g_clic = reinterpret_cast<tClic>(vt[CLIC_IDX]);
	vt[CLIC_IDX] = reinterpret_cast<void*>(&mio_clic);
	VirtualProtect(&vt[CLIC_IDX], sizeof(void*), vecchia, &vecchia);
}

} // namespace

// La superficie della chat contiene solo testo, bordi e pulsanti. Il gestore disegna prima
// gli sfondi separatamente (UINewChatWnd, vtable +0xa0). Riproduciamo i suoi rettangoli
// quando c'e' una finestra nostra sotto, anche dopo uno spostamento o un cambio di scala.
bool chat_sfondi(uintptr_t f, std::vector<PntSfondoChat>& sfondi)
{
	if (!pnt_leggibile(reinterpret_cast<const void*>(f), 0x11c) || !e_chat(reinterpret_cast<void*>(f)))
		return false;
	__try {
		const auto* tabella = reinterpret_cast<const uint8_t* const*>(CHAT_VTABLE);
		if (!pnt_leggibile(tabella, 0xa4))
			return false;
		const auto* disegna = tabella[0xa0 / 4];
		const uint8_t inizio[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08, 0x56, 0x8d, 0x45, 0xfc };
		const uint8_t storico[] = { 0xff, 0xb6, 0xb8, 0, 0, 0, 0x8b, 0x86, 0xb0, 0, 0, 0, 0x48, 0x50 };
		if (!pnt_leggibile(disegna, 0xce + sizeof(storico)) || memcmp(disegna, inizio, sizeof(inizio)) != 0 ||
			memcmp(disegna + 0xce, storico, sizeof(storico)) != 0)
			return false;
		const int* c = reinterpret_cast<const int*>(f);
		if (!c[0x30 / 4]) // chat ridotta alla riga di scrittura
			return true;
		const int x = c[0x1c / 4], y = c[0x20 / 4], passo = c[0x100 / 4], alto = c[0xfc / 4];
		const auto* schede = *reinterpret_cast<const uintptr_t* const*>(f + 0x118);
		int w = c[0x14 / 4], h = c[0x18 / 4];
		if (passo <= 0 || passo > w || alto <= 0 || alto > h || !pnt_leggibile(schede, 0xbc))
			return false;
		const uintptr_t primo = schede[0xb4 / 4];
		const uintptr_t fine = schede[0xb8 / 4];
		// Una voce per scheda (24 byte). Bastano quelle visibili nella finestra.
		if (fine < primo || (fine - primo) % 24 != 0)
			return false;
		const int n = std::min<int>((fine - primo) / 24, (w + passo - 1) / passo);
		sfondi.reserve(n + 1);
		for (int i = 0; i < n; ++i) {
			bool attiva = i == c[0xf4 / 4];
			int sx = x + 4 + i * passo;
			sfondi.push_back({ { sx, y + (attiva ? 1 : 2), sx + passo - 1, y + alto + 1 },
				attiva ? 0x66000000u : 0x99000000u });
		}
		int sx = c[0xa4 / 4], su = c[0xa8 / 4];
		sfondi.push_back({ { sx + 1, su + 1, sx + c[0xac / 4] - 1, su + c[0xb0 / 4] },
			static_cast<uint32_t>(c[0xb8 / 4]) });
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		sfondi.clear();
		return false;
	}
}

bool chat_mouse(UINT msg, int, int)
{
	if (msg == WM_LBUTTONUP && g_cursore_in_sospeso) { // cursore delle impostazioni lasciato
		g_cursore_in_sospeso = false;
		g_forza = true;
		rifai(0);
		g_forza = false;
	} else if (msg == WM_LBUTTONUP && g_trascina_w > 0) { // bordo destro lasciato
		int w = g_trascina_w;
		g_trascina_w = 0;
		pnt_imposta("chat_larghezza", w); // salva
		rifai(0);                         // e rimette i messaggi a capo con la larghezza nuova
	}
	return false;
}

void chat_avvio()
{
	PntVoce v;
	v.scheda = "Chat";
	v.gruppo = "Chat window";
	v.chiave = "chat_larghezza";
	v.titolo = "Chat width";
	v.aiuto = "Width of the chat window (the game's own is 600 px).";
	v.tipo = PntVoceTipo::Cursore;
	v.predefinito = LARGHEZZA_GRAVITY;
	v.minimo = LARGHEZZA_MIN;
	v.massimo = LARGHEZZA_MAX;
	v.passo = 20;
	v.unita = " px";
	v.cambiata = &rifai;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Chat";
	v.gruppo = "Chat window";
	v.chiave = "chat_righe_max";
	v.titolo = "Maximum chat height";
	v.aiuto = "How many lines F10 and dragging the border can reach (the game stops at 15).";
	v.tipo = PntVoceTipo::Cursore;
	v.predefinito = RIGHE_GRAVITY;
	v.minimo = RIGHE_GRAVITY;
	v.massimo = 50;
	v.passo = 1;
	v.unita = " lines";
	v.cambiata = &rifai;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Chat";
	v.gruppo = "Chat text";
	v.chiave = "chat_font";
	v.titolo = "Chat font size";
	v.aiuto = "Size of the chat messages (the game's own is 12). Bigger text means fewer lines in the same window.";
	v.tipo = PntVoceTipo::Cursore;
	v.predefinito = FONT_GRAVITY;
	v.minimo = 10;
	v.massimo = 20;
	v.passo = 1;
	v.cambiata = &rifai;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Chat";
	v.gruppo = "Chat text";
	v.chiave = "chat_storico";
	v.titolo = "Chat history";
	v.aiuto = "Each chat tab always keeps at least this many lines (the game keeps 120 to 240).";
	v.tipo = PntVoceTipo::Cursore;
	v.predefinito = STORICO_GRAVITY / 2;
	v.minimo = 100;
	v.massimo = 1000;
	v.passo = 20;
	v.unita = " lines";
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Chat";
	v.gruppo = "Battle mode";
	v.chiave = "chat_battaglia";
	v.titolo = "Battle mode";
	v.aiuto = "Enter does not open the chat: letters and keys use your shortcuts. You can also click the swords above the chat.";
	v.tipo = PntVoceTipo::Spunta;
	v.cambiata = &battaglia_cambiata;
	pnt_voce(v);

	g_costanti_ok = controlla_costanti();
	if (!g_costanti_ok) {
		pnt_log("chat: costanti della chat inattese, larghezza e altezza non cambiate");
		return;
	}
	g_set_lines = reinterpret_cast<tSetLines>(pnt_aggancia(SET_LINES, SET_LINES_BYTE, sizeof(SET_LINES_BYTE),
		reinterpret_cast<void*>(&mio_set_lines), "chat (UINewChatWnd::SetLines)"));
	if (g_set_lines == nullptr)
		return;
	aggancia_disegno();
	aggancia_sendmsg();
	aggancia_righe();
	aggancia_font();
	aggancia_battaglia();
	g_battaglia = pnt_impostazione("chat_battaglia") != 0;
	if (!aggancia_spezza())
		pnt_log("chat: a capo dei messaggi inatteso, messaggi spezzati come in Gravity");
	applica_costanti();
	pnt_log("chat: larghezza %d, al massimo %d righe, font %d", larghezza(), righe_max(), font_chat());
}
