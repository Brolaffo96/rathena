// Project NT: icone sulle schede dell'inventario (Interface > Inventory tab icons, gruppo N di
// tools/projectnt/client/impostazioni_piano.md).
//
// L'inventario (UIItemWnd, [UIWindowMgr + 0x1bc]) ha in [+ 0xf8] un UITabControl (vtable 0xd1b278), creato da
// UIItemWnd::OnCreate (0x606870, vtable + 0x38) con 0x54c4c0 (tipo [+ 0x80] = 0: schede una sotto l'altra) e 4 schede
// con il testo di msgstringtable (0x5b9, 0x802, 0x5bf, 0x803: Use, Eqp, Etc, Fav). Non sono immagini: OnDraw
// (0x55d1f0, vtable + 0x44) per ogni scheda i chiama 0x54ef20, che riempie lo sfondo (0x560870: colore [+ 0xc0][i]
// se non e' -1, se no [+ 0x90] per la scheda accesa [+ 0x7c] e [+ 0x94] per le altre) e scrive il testo in verticale
// con 0xa95b30 (chiamata a 0x54f0be). La scheda i comincia a y = somma di (altezza - 1) delle precedenti, le altezze
// sono in [+ 0xcc] (int), larga [+ 0x14]; le schede sono le std::string (0x18 byte) fra [+ 0xb4] e [+ 0xb8].
// (Le 8 schede Item / Cash / Armor ... con le immagini tab_item_0N.bmp sono quelle del magazzino, un UITab.)
//
// Con la voce accesa, solo per le schede dell'inventario: la chiamata del testo viene saltata e sopra ogni scheda si
// copia nella superficie della finestra (come chat.cpp) l'icona di un oggetto, ridotta e fusa con il colore della
// scheda: colorata sulla scheda accesa, un po' grigia e trasparente sulle altre (come MyRO). Con il mouse sopra una
// scheda (e l'inventario in cima in quel punto) c'e' il suo nome in un suggerimento (schede_inventario_disegna, a ogni
// fotogramma da dllmain.cpp, con tema_suggerimento come i suggerimenti del catalogo).
#include "projectnt.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

const uintptr_t GESTORE = 0xee87c8; // UIWindowMgr
const uint32_t GESTORE_VTABLE = 0xd27a48;
const uintptr_t CAMPO_INVENTARIO = 0x1bc;
const uint32_t VTABLE_INVENTARIO = 0xd266c8; // UIItemWnd
const uintptr_t CAMPO_SCHEDE = 0xf8;
const uintptr_t VTABLE_SCHEDE = 0xd1b278;    // UITabControl
const int DISEGNA_IDX = 0x44 / 4;
const uintptr_t DISEGNA = 0x55d1f0;
const uintptr_t CHIAMATA_TESTO = 0x54f0be;   // call 0xa95b30 (testo della scheda)
const uintptr_t TESTO = 0xa95b30;

// Icona di ogni scheda (id dell'oggetto, o STELLA / CESTINO disegnati qui) e nome nel suggerimento: Use, Eqp, Etc,
// Fav e Junk (la quinta, aggiunta da junk.cpp). Fra le icone degli oggetti non c'e' una stella gialla pulita (Star
// Crumb e' un mucchietto, Star Shape Decoration e' blu con un bordino chiaro): Simone, 15/12/2026, la vuole gialla e
// senza bordo, quindi si disegna (stella()); lo stesso per il cestino della scheda Junk (cestino()).
const uint32_t STELLA = 0, CESTINO = 1;
const uint32_t ICONE[] = { 501, 1101, 909, STELLA, CESTINO }; // Red Potion, Sword, Jellopy, stella, cestino
const char* const NOMI[] = { "Usable items", "Equipment", "Etc. items", "Favorites", "Junk (sold to NPCs)" };
const int LATO_MAX = 16;
const float GRIGIO = 0.35f;  // quanto si ingrigiscono le icone delle schede spente
const float OPACITA = 0.8f;  // e quanto restano visibili

using tDisegna = void(__thiscall*)(void* finestra);
using tTesto = int(__thiscall*)(void* finestra, int x, int y, const char* testo, int a, int b, int c, int d);
using tBlit = void(__thiscall*)(void* superficie, int x, int y, int w, int h, const uint32_t* pixel, int);

tDisegna g_disegna = nullptr;
bool g_testo_ok = false;
void* g_corrente = nullptr; // le schede dell'inventario mentre si disegnano con le icone

template <typename T>
T in(uintptr_t indirizzo)
{
	T v;
	memcpy(&v, reinterpret_cast<const void*>(indirizzo), sizeof(T));
	return v;
}

uintptr_t schede_inventario()
{
	if (in<uint32_t>(GESTORE) != GESTORE_VTABLE)
		return 0;
	uintptr_t inv = in<uintptr_t>(GESTORE + CAMPO_INVENTARIO);
	if (inv == 0 || in<uint32_t>(inv) != VTABLE_INVENTARIO)
		return 0;
	uintptr_t schede = in<uintptr_t>(inv + CAMPO_SCHEDE);
	if (schede == 0 || in<uintptr_t>(schede) != VTABLE_SCHEDE)
		return 0;
	return schede;
}

// Icona ritagliata (solo la parte non trasparente) e ridotta a lato x lato con la media dei pixel coperti
// (pixel BGRA premoltiplicati, quindi la media e' giusta anche sui bordi).
bool riduci(const PntIcona& ic, int lato, std::vector<uint32_t>& out, int& ow, int& oh)
{
	int x0 = ic.w, y0 = ic.h, x1 = -1, y1 = -1;
	for (int y = 0; y < ic.h; ++y)
		for (int x = 0; x < ic.w; ++x)
			if ((ic.pixel[static_cast<size_t>(y) * ic.w + x] >> 24) != 0) {
				x0 = (std::min)(x0, x);
				y0 = (std::min)(y0, y);
				x1 = (std::max)(x1, x);
				y1 = (std::max)(y1, y);
			}
	if (x1 < 0)
		return false;
	int sw = x1 - x0 + 1, sh = y1 - y0 + 1;
	float s = static_cast<float>(lato) / static_cast<float>((std::max)(sw, sh));
	if (s > 1.0f)
		s = 1.0f;
	ow = (std::max)(1, static_cast<int>(sw * s + 0.5f));
	oh = (std::max)(1, static_cast<int>(sh * s + 0.5f));
	out.assign(static_cast<size_t>(ow) * oh, 0);
	float fx = static_cast<float>(sw) / ow, fy = static_cast<float>(sh) / oh;
	for (int y = 0; y < oh; ++y)
		for (int x = 0; x < ow; ++x) {
			float ax = x * fx, bx = ax + fx, ay = y * fy, by = ay + fy;
			float somma[4] = { 0, 0, 0, 0 }, area = 0;
			for (int sy = static_cast<int>(ay); sy < by && sy < sh; ++sy) {
				float py = (std::min)(by, sy + 1.0f) - (std::max)(ay, static_cast<float>(sy));
				for (int sx = static_cast<int>(ax); sx < bx && sx < sw; ++sx) {
					float p = py * ((std::min)(bx, sx + 1.0f) - (std::max)(ax, static_cast<float>(sx)));
					uint32_t c = ic.pixel[static_cast<size_t>(y0 + sy) * ic.w + x0 + sx];
					for (int k = 0; k < 4; ++k)
						somma[k] += p * ((c >> (8 * k)) & 0xff);
					area += p;
				}
			}
			uint32_t c = 0;
			for (int k = 0; k < 4; ++k)
				c |= static_cast<uint32_t>((std::min)(255.0f, somma[k] / area + 0.5f)) << (8 * k);
			out[static_cast<size_t>(y) * ow + x] = c;
		}
	return true;
}

// Stella a 5 punte gialla con il contorno dorato, lato x lato, pixel BGRA premoltiplicati: 4x4 campioni per pixel
// (bordi smussati), contorno = stella intera, riempimento = stella ristretta di ~1 pixel, giallo piu' chiaro in alto.
bool dentro_stella(float px, float py, const float* vx, const float* vy)
{
	bool d = false;
	for (int i = 0, j = 9; i < 10; j = i++)
		if ((vy[i] > py) != (vy[j] > py) && px < (vx[j] - vx[i]) * (py - vy[i]) / (vy[j] - vy[i]) + vx[i])
			d = !d;
	return d;
}

void stella(int lato, std::vector<uint32_t>& out, int& ow, int& oh)
{
	const float PI = 3.14159265f, INTERNO = 0.45f, BORDO = 1.1f;
	float r = (lato - 0.2f) / 1.902f; // larghezza della stella = 2 r sin 72
	float cx = lato / 2.0f, cy = (lato - 1.809f * r) / 2.0f + r; // altezza = r (1 + cos 36)
	float ex[10], ey[10], ix[10], iy[10];
	float ri = r - BORDO * 1.6f;
	for (int k = 0; k < 10; ++k) {
		float a = -PI / 2 + k * PI / 5, raggio = (k % 2 == 0) ? 1.0f : INTERNO;
		ex[k] = cx + r * raggio * cosf(a);
		ey[k] = cy + r * raggio * sinf(a);
		ix[k] = cx + ri * raggio * cosf(a);
		iy[k] = cy + ri * raggio * sinf(a);
	}
	ow = oh = lato;
	out.assign(static_cast<size_t>(lato) * lato, 0);
	for (int y = 0; y < lato; ++y)
		for (int x = 0; x < lato; ++x) {
			int fuori = 0, pieno = 0;
			for (int sy = 0; sy < 4; ++sy)
				for (int sx = 0; sx < 4; ++sx) {
					float px = x + (sx + 0.5f) / 4, py = y + (sy + 0.5f) / 4;
					if (dentro_stella(px, py, ex, ey)) {
						++fuori;
						if (dentro_stella(px, py, ix, iy))
							++pieno;
					}
				}
			if (fuori == 0)
				continue;
			float t = static_cast<float>(y) / (std::max)(1, lato - 1);
			// riempimento: da (255, 236, 110) in alto a (250, 185, 20) in basso; contorno (170, 105, 0)
			float riemp[3] = { 110 + (20 - 110) * t, 236 + (185 - 236) * t, 255 + (250 - 255) * t }; // B, G, R
			const float cont[3] = { 0, 105, 170 };
			float a = fuori / 16.0f, f = pieno / static_cast<float>(fuori);
			uint32_t c = static_cast<uint32_t>(a * 255 + 0.5f) << 24;
			for (int k = 0; k < 3; ++k)
				c |= static_cast<uint32_t>((riemp[k] * f + cont[k] * (1 - f)) * a + 0.5f) << (8 * k);
			out[static_cast<size_t>(y) * lato + x] = c;
		}
}

// Cestino grigio (scheda Junk), lato x lato come la stella: coperchio con la maniglia e corpo che si stringe in basso
// con due righe scure; contorno = forma intera, riempimento = forma ristretta di ~1 pixel.
int parte_cestino(float x, float y, float l, float bordo)
{
	// coperchio: rettangolo da 0,10 a 0,90 della larghezza, alto 0,14; maniglia sopra al centro
	float cx = l / 2;
	float cy0 = l * 0.12f, cy1 = l * 0.26f;
	if (y >= cy0 + bordo && y < cy1 - bordo && x >= l * 0.08f + bordo && x < l * 0.92f - bordo)
		return 2;
	if (y >= cy0 && y < cy1 && x >= l * 0.08f && x < l * 0.92f)
		return 1;
	if (y >= l * 0.02f && y < cy0 && fabsf(x - cx) < l * 0.16f)
		return (y >= l * 0.02f + bordo && fabsf(x - cx) < l * 0.16f - bordo) ? 2 : 1;
	// corpo: da y = 0,30 a 0,98, largo 0,74 in alto e 0,56 in basso
	float by0 = l * 0.30f, by1 = l * 0.98f;
	if (y < by0 || y >= by1)
		return 0;
	float t = (y - by0) / (by1 - by0);
	float mezzo = l * (0.37f - 0.09f * t);
	float d = fabsf(x - cx);
	if (d >= mezzo)
		return 0;
	if (d >= mezzo - bordo || y >= by1 - bordo)
		return 1;
	// righe verticali scure a 1/3 e 2/3 della larghezza del corpo
	float rel = d / mezzo;
	if (fabsf(rel - 0.40f) < 0.11f && y > by0 + bordo * 1.5f && y < by1 - bordo * 1.5f)
		return 3;
	return 2;
}

void cestino(int lato, std::vector<uint32_t>& out, int& ow, int& oh)
{
	const float BORDO = 1.1f;
	ow = oh = lato;
	out.assign(static_cast<size_t>(lato) * lato, 0);
	const float bordo[3] = { 80, 74, 70 };     // B, G, R
	const float righe[3] = { 120, 112, 106 };
	for (int y = 0; y < lato; ++y)
		for (int x = 0; x < lato; ++x) {
			float somma[3] = { 0, 0, 0 };
			int dentro = 0;
			float t = static_cast<float>(y) / (std::max)(1, lato - 1);
			float pieno[3] = { 215 - 50 * t, 210 - 50 * t, 205 - 50 * t }; // grigio chiaro in alto, piu' scuro in basso
			for (int sy = 0; sy < 4; ++sy)
				for (int sx = 0; sx < 4; ++sx) {
					int p = parte_cestino(x + (sx + 0.5f) / 4, y + (sy + 0.5f) / 4, static_cast<float>(lato), BORDO);
					if (p == 0)
						continue;
					++dentro;
					const float* c = p == 1 ? bordo : p == 3 ? righe : pieno;
					for (int k = 0; k < 3; ++k)
						somma[k] += c[k];
				}
			if (dentro == 0)
				continue;
			float a = dentro / 16.0f;
			uint32_t c = static_cast<uint32_t>(a * 255 + 0.5f) << 24;
			for (int k = 0; k < 3; ++k)
				c |= static_cast<uint32_t>(somma[k] / 16.0f + 0.5f) << (8 * k); // gia' premoltiplicato
			out[static_cast<size_t>(y) * lato + x] = c;
		}
}

// Icona (premoltiplicata) sopra il colore della scheda; spenta = piu' grigia e piu' trasparente.
void fondi(std::vector<uint32_t>& px, uint32_t sfondo, bool accesa)
{
	float sf[3] = { static_cast<float>(sfondo & 0xff), static_cast<float>((sfondo >> 8) & 0xff),
	                static_cast<float>((sfondo >> 16) & 0xff) };
	for (uint32_t& c : px) {
		float a = ((c >> 24) & 0xff) / 255.0f;
		float v[3] = { static_cast<float>(c & 0xff), static_cast<float>((c >> 8) & 0xff),
		               static_cast<float>((c >> 16) & 0xff) };
		if (!accesa) {
			float g = 0.114f * v[0] + 0.587f * v[1] + 0.299f * v[2];
			for (float& k : v)
				k = (k + (g - k) * GRIGIO) * OPACITA;
			a *= OPACITA;
		}
		uint32_t r = 0xff000000;
		for (int k = 0; k < 3; ++k)
			r |= static_cast<uint32_t>((std::min)(255.0f, v[k] + sf[k] * (1.0f - a) + 0.5f)) << (8 * k);
		c = r;
	}
}

void disegna_icone(uintptr_t schede)
{
	void* superficie = in<void*>(schede + 0x24);
	if (superficie == nullptr || !oggetti_pronti())
		return;
	uintptr_t inizio = in<uintptr_t>(schede + 0xb4), fine = in<uintptr_t>(schede + 0xb8);
	int n = static_cast<int>((fine - inizio) / 0x18);
	uintptr_t altezze = in<uintptr_t>(schede + 0xcc);
	uintptr_t colori = in<uintptr_t>(schede + 0xc0);
	int larghezza = in<int>(schede + 0x14);
	int accesa = in<int>(schede + 0x7c);
	if (altezze == 0 || n <= 0 || larghezza <= 4)
		return;
	n = (std::min)(n, static_cast<int>(sizeof(ICONE) / sizeof(ICONE[0])));
	uint8_t* chiave = static_cast<uint8_t*>(superficie) + 0x28;
	uint8_t prima = *chiave;
	*chiave = 0;
	void** vt = *reinterpret_cast<void***>(superficie);
	int y = 0;
	std::vector<uint32_t> px;
	for (int i = 0; i < n; ++i) {
		int h = in<int>(altezze + 4 * i);
		bool disegnata = ICONE[i] == STELLA || ICONE[i] == CESTINO;
		const PntIcona* ic = disegnata ? nullptr : oggetto_icona(ICONE[i]);
		int lato = (std::min)({ LATO_MAX, larghezza - 4, h - 6 });
		int w = 0, hh = 0;
		bool pronta = false;
		if (lato > 4) {
			if (ICONE[i] == STELLA) {
				stella(lato, px, w, hh);
				pronta = true;
			} else if (ICONE[i] == CESTINO) {
				cestino(lato, px, w, hh);
				pronta = true;
			} else
				pronta = ic != nullptr && riduci(*ic, lato, px, w, hh);
		}
		if (pronta) {
			bool si = i == accesa;
			// colore della scheda come lo sceglie 0x560870: il suo ([+ 0xc0][i], Fav = 0xffdece) se non e' -1, se no
			// quello della scheda accesa / spenta. E' un COLORREF (0x00BBGGRR): rosso e blu si scambiano per i pixel
			// dell'icona (0xAARRGGBB). Letto senza scambio, l'azzurro di Fav diventava un riquadro giallo dietro la
			// stella (Simone, 15/12/2026).
			uint32_t colore = colori != 0 ? in<uint32_t>(colori + 4 * i) : 0xffffffff;
			if (colore == 0xffffffff)
				colore = in<uint32_t>(schede + (si ? 0x90 : 0x94));
			uint32_t sfondo = ((colore & 0xff) << 16) | (colore & 0xff00) | ((colore >> 16) & 0xff);
			fondi(px, sfondo, si);
			int x = (larghezza - w) / 2 + (si ? 0 : 1); // le schede spente sono rientrate di un pixel
			reinterpret_cast<tBlit>(vt[0x10 / 4])(superficie, x, y + (h - hh) / 2, w, hh, px.data(), 0);
		}
		y += h - 1;
	}
	*chiave = prima;
}

int __fastcall mio_testo(void* finestra, void*, int x, int y, const char* testo, int a, int b, int c, int d)
{
	if (finestra != nullptr && finestra == g_corrente)
		return 0;
	return reinterpret_cast<tTesto>(TESTO)(finestra, x, y, testo, a, b, c, d);
}

uintptr_t scegli(void* finestra)
{
	__try {
		if (!g_testo_ok || pnt_impostazione("schede_icone") == 0)
			return 0;
		uintptr_t s = schede_inventario();
		return s == reinterpret_cast<uintptr_t>(finestra) ? s : 0;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}

void __fastcall mio_disegna(void* finestra, void*)
{
	uintptr_t s = scegli(finestra);
	g_corrente = s != 0 ? finestra : nullptr;
	g_disegna(finestra);
	g_corrente = nullptr;
	if (s == 0)
		return;
	__try {
		disegna_icone(s);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

bool aggancia()
{
	void** vt = reinterpret_cast<void**>(VTABLE_SCHEDE);
	if (reinterpret_cast<uintptr_t>(vt[DISEGNA_IDX]) != DISEGNA)
		return false;
	// call rel32 al testo della scheda
	uint8_t* p = reinterpret_cast<uint8_t*>(CHIAMATA_TESTO);
	if (p[0] != 0xE8 || CHIAMATA_TESTO + 5 + in<int32_t>(CHIAMATA_TESTO + 1) != TESTO)
		return false;
	DWORD vecchia;
	if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &vecchia))
		return false;
	int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&mio_testo) - (CHIAMATA_TESTO + 5));
	memcpy(p + 1, &rel, 4);
	VirtualProtect(p, 5, vecchia, &vecchia);
	FlushInstructionCache(GetCurrentProcess(), p, 5);
	g_testo_ok = true;
	if (!VirtualProtect(&vt[DISEGNA_IDX], sizeof(void*), PAGE_READWRITE, &vecchia))
		return false;
	g_disegna = reinterpret_cast<tDisegna>(vt[DISEGNA_IDX]);
	vt[DISEGNA_IDX] = reinterpret_cast<void*>(&mio_disegna);
	VirtualProtect(&vt[DISEGNA_IDX], sizeof(void*), vecchia, &vecchia);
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

// Le schede dell'inventario si ridisegnano subito ([finestra + 0x58] = 1, note_dll.md).
void cambiata(int)
{
	__try {
		uintptr_t s = schede_inventario();
		if (s != 0)
			*reinterpret_cast<int*>(s + 0x58) = 1;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

// Scheda sotto il mouse (-1 se nessuna): il mouse e' dentro le schede e l'inventario e' la finestra in cima li'.
int scheda_sotto(int mx, int my)
{
	uintptr_t s = schede_inventario();
	if (s == 0 || in<int>(s + 0x28) == 0)
		return -1;
	uintptr_t inv = in<uintptr_t>(GESTORE + CAMPO_INVENTARIO);
	if (in<int>(inv + 0x28) == 0)
		return -1;
	int x = in<int>(s + 0x1c), y = in<int>(s + 0x20), w = in<int>(s + 0x14);
	// posizione dello schermo; se non cade dentro l'inventario e' ancora quella relativa data da OnCreate (3, 18)
	int ix = in<int>(inv + 0x1c), iy = in<int>(inv + 0x20);
	if (x < ix || x >= ix + in<int>(inv + 0x14) || y < iy || y >= iy + in<int>(inv + 0x18)) {
		x += ix;
		y += iy;
	}
	if (mx < x || mx >= x + w || my < y)
		return -1;
	uintptr_t inizio = in<uintptr_t>(s + 0xb4), fine = in<uintptr_t>(s + 0xb8);
	uintptr_t altezze = in<uintptr_t>(s + 0xcc);
	int n = (std::min)(static_cast<int>((fine - inizio) / 0x18), static_cast<int>(sizeof(NOMI) / sizeof(NOMI[0])));
	if (altezze == 0)
		return -1;
	int trovata = -1;
	for (int i = 0, ty = y; i < n; ++i) {
		int h = in<int>(altezze + 4 * i);
		if (my >= ty && my < ty + h) {
			trovata = i;
			break;
		}
		ty += h - 1;
	}
	if (trovata < 0 || pnt_gravity_sotto(mx, my) != inv)
		return -1;
	return trovata;
}

int scheda_sotto_sicura(int mx, int my)
{
	__try {
		return scheda_sotto(mx, my);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return -1;
	}
}

} // namespace

void schede_inventario_disegna(HDC dc)
{
	if (!g_testo_ok || g_disegna == nullptr || pnt_impostazione("schede_icone") == 0)
		return;
	int mx = pnt_mouse_x(), my = pnt_mouse_y();
	int i = scheda_sotto_sicura(mx, my);
	if (i < 0)
		return;
	// stessa misura di tema_suggerimento, per dire allo strato del motore dove si disegna
	int x = mx + pnt_s(14), y = my + pnt_s(20);
	int w = pnt_larghezza_testo(dc, NOMI[i], pnt_font(13, false)) + pnt_s(14), h = pnt_s(24);
	int sw = pnt_schermo_larghezza();
	if (sw > 0 && x + w > sw)
		x = sw - w;
	pnt_strato_area(x - 1, y - 1, x + w + 1, y + h + 1);
	tema_suggerimento(dc, mx + pnt_s(14), my + pnt_s(20), NOMI[i]);
}

void schede_inventario_avvio()
{
	bool ok = aggancia_sicuro();
	pnt_log("schede_inventario (icone sulle schede dell'inventario): %s", ok ? "agganciate" : "codice inatteso, spente");

	PntVoce v;
	v.scheda = "Interface";
	v.gruppo = "Inventory";
	v.chiave = "schede_icone";
	v.titolo = "Inventory tab icons";
	v.cambiata = &cambiata;
	pnt_voce(v);
}
