// Project NT: celle verdi e rosse intorno al giocatore mentre sceglie dove mettere il negozio (mercato).
//
// Il server (src/custom/projectnt_mercato.cpp, mostra_celle) manda ZC_CELLE: un quadrato di celle intorno al
// giocatore con lo stato di ognuna (verde = il negozio si puo' aprire li', rosso = no). La DLL le disegna sul
// terreno con la funzione che il client usa per le celle a terra (quella del cursore delle skill), ma con una
// texture nostra: data\texture\projectnt\cella.tga (piastrella piena con bordo, tools/projectnt/client/texture_celle.py).
// La cella sotto il mouse ha un colore piu' acceso. Ad ogni passo il server rimanda le celle; quando il negozio e'
// piazzato (o la scelta finisce) manda ZC_CELLE_VIA. Se cambia la mappa (terreno diverso) le celle spariscono.
//
// Colori e texture stanno in projectnt.ini (accanto all'eseguibile, sezione [celle]): la DLL lo crea se manca e lo
// rilegge da sola quando cambia, cosi' si provano i colori a gioco aperto. Colori ARGB esadecimali: i primi due
// caratteri sono la trasparenza (00 invisibile, FF pieno), poi rosso, verde, blu.
//
// Indirizzi (eseguibile 2022-04-06, trovati il 04/12/2026, appunti in tools/projectnt/client/note_dll.md):
// - 0x667ec0  CView metodo 3 (vtable 0xd29cd0): prepara il disegno del mondo; matrice della vista in [vista + 0x98],
//             mondo in [vista + 0x1b0] (CWorld, vtable 0xd29a04), terreno in [mondo + 0x28] (C3dGround15, 0xd2997c)
// - 0x6572c0  C3dGround15: disegna una texture sulla cella (matrice, x, y, colore ARGB, texture, uv[8]), thiscall,
//             ret 0x18; il metodo 14 (0x657270) la chiama con grid.tga e le uv 0xe8d9b4
// - 0xee5d28  gestore delle texture: 0x4eb3e0 GetTexture(nome, 0, 0), thiscall, ret 0xc (nome da data\texture\)
// - 0x76f730  CGameMode: cella sotto il mouse (int* x, int* y), thiscall, ret 8 (come il cursore delle skill a terra)
#include "projectnt.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

const uintptr_t VISTA_DISEGNA = 0x667ec0;
const uint8_t VISTA_DISEGNA_BYTE[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x20 }; // push ebp; mov ebp,esp; sub esp,0x20
const uint32_t VISTA_VTABLE = 0xd29cd0;
const uint32_t MONDO_VTABLE = 0xd29a04;
const uint32_t TERRENO_VTABLE = 0xd2997c;
const uintptr_t CELLA_TEXTURE = 0x6572c0;
const uint8_t CELLA_TEXTURE_BYTE[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x38 };
const uintptr_t UV = 0xe8d9b4;
const uintptr_t TEXTURE_MGR = 0xee5d28;
const uintptr_t GET_TEXTURE = 0x4eb3e0;
const uintptr_t MODALITA = 0xe8e300;
const uint32_t GIOCO_VTABLE = 0xd3246c;
const uintptr_t CELLA_MOUSE = 0x76f730;

using tDisegna = void(__thiscall*)(void* vista);
using tCellaTex = void(__thiscall*)(void* terreno, void* matrice, int x, int y, uint32_t colore, void* tex, const float* uv);
using tCellaGrid = void(__thiscall*)(void* terreno, void* matrice, int x, int y, uint32_t colore);
using tGetTexture = void*(__thiscall*)(void* mgr, const char* nome, int, int);
using tCellaMouse = void(__thiscall*)(void* gioco, int* x, int* y);
tDisegna g_disegna = nullptr;
bool g_tex_ok = false; // la funzione con la texture e' quella attesa

// Impostazioni (projectnt.ini, [celle])
struct impostazioni {
	uint32_t verde = 0xA040FF60, rosso = 0x40FF4040;
	uint32_t verde_mouse = 0xFF70FF90, rosso_mouse = 0xB0FF5050;
	uint32_t scelta = 0xE0FFD040, scelta_mouse = 0xFFFFE878; // cella scelta col primo clic (06/12/2026)
	char texture[128] = "projectnt\\cella.tga";
} g_imp;
char g_ini[MAX_PATH] = {};
FILETIME g_ini_data = {};
DWORD g_ini_controllo = 0;
void* g_tex = nullptr;
bool g_tex_cercata = false;

// Celle ricevute dal server
const int LATO_MAX = 29;
int g_x = 0, g_y = 0, g_lato = 0;
uint8_t g_stati[LATO_MAX * LATO_MAX] = {};
uintptr_t g_terreno = 0; // terreno su cui valgono (0 = ancora da vedere)
int g_errori = 0;

template <typename T>
T leggi(uintptr_t base, int offset)
{
	return *reinterpret_cast<T*>(base + offset);
}

bool leggibile(uintptr_t p)
{
	if (p < 0x10000)
		return false;
	MEMORY_BASIC_INFORMATION mbi;
	if (VirtualQuery(reinterpret_cast<void*>(p), &mbi, sizeof(mbi)) == 0 || mbi.State != MEM_COMMIT)
		return false;
	return (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) == 0;
}

// --- projectnt.ini -------------------------------------------------------------------------------------------------

uint32_t leggi_colore(const char* chiave, uint32_t predefinito)
{
	char s[32];
	char def[16];
	sprintf_s(def, "%08X", predefinito);
	GetPrivateProfileStringA("celle", chiave, def, s, sizeof(s), g_ini);
	char* fine = nullptr;
	unsigned long v = strtoul(s, &fine, 16);
	return (fine != s) ? static_cast<uint32_t>(v) : predefinito;
}

void scrivi_ini_predefinito()
{
	FILE* f = nullptr;
	if (fopen_s(&f, g_ini, "w") != 0 || f == nullptr)
		return;
	fprintf(f,
	        "; Project NT: impostazioni dell'estensione del client (projectnt.dll).\n"
	        "; La DLL rilegge questo file da sola quando lo salvi, anche a gioco aperto.\n"
	        "\n"
	        "[celle]\n"
	        "; Celle del mercato (dove aprire il negozio). Colori ARGB esadecimali: AARRGGBB\n"
	        "; AA = trasparenza (00 invisibile ... FF pieno), poi rosso, verde, blu.\n"
	        "verde=%08X\n"
	        "rosso=%08X\n"
	        "; cella sotto il mouse\n"
	        "verde_mouse=%08X\n"
	        "rosso_mouse=%08X\n"
	        "; cella scelta col primo clic (il secondo clic sulla stessa apre il negozio)\n"
	        "scelta=%08X\n"
	        "scelta_mouse=%08X\n"
	        "; texture (da data\\texture\\); grid.tga = quella del cursore delle skill di Gravity\n"
	        "texture=%s\n",
	        g_imp.verde, g_imp.rosso, g_imp.verde_mouse, g_imp.rosso_mouse, g_imp.scelta, g_imp.scelta_mouse, g_imp.texture);
	fclose(f);
}

void leggi_ini()
{
	impostazioni p;
	g_imp.verde = leggi_colore("verde", p.verde);
	g_imp.rosso = leggi_colore("rosso", p.rosso);
	g_imp.verde_mouse = leggi_colore("verde_mouse", p.verde_mouse);
	g_imp.rosso_mouse = leggi_colore("rosso_mouse", p.rosso_mouse);
	g_imp.scelta = leggi_colore("scelta", p.scelta);
	g_imp.scelta_mouse = leggi_colore("scelta_mouse", p.scelta_mouse);
	char tex[128];
	GetPrivateProfileStringA("celle", "texture", p.texture, tex, sizeof(tex), g_ini);
	if (strcmp(tex, g_imp.texture) != 0) {
		strcpy_s(g_imp.texture, tex);
		g_tex_cercata = false; // texture nuova: si ricarica
	}
	pnt_log("celle: impostazioni lette (verde %08X, rosso %08X, mouse %08X/%08X, texture %s)", g_imp.verde, g_imp.rosso,
	        g_imp.verde_mouse, g_imp.rosso_mouse, g_imp.texture);
}

// Una volta al secondo: se projectnt.ini e' cambiato lo si rilegge.
void controlla_ini()
{
	DWORD ora = GetTickCount();
	if (ora - g_ini_controllo < 1000)
		return;
	g_ini_controllo = ora;
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (!GetFileAttributesExA(g_ini, GetFileExInfoStandard, &a))
		return;
	if (CompareFileTime(&a.ftLastWriteTime, &g_ini_data) != 0) {
		g_ini_data = a.ftLastWriteTime;
		leggi_ini();
	}
}

// --- Disegno -------------------------------------------------------------------------------------------------------

void* texture()
{
	if (!g_tex_cercata) {
		g_tex_cercata = true;
		g_tex = reinterpret_cast<tGetTexture>(GET_TEXTURE)(reinterpret_cast<void*>(TEXTURE_MGR), g_imp.texture, 0, 0);
		pnt_log("celle: texture %s %s", g_imp.texture, g_tex ? "caricata" : "NON trovata (si usa grid.tga)");
	}
	return g_tex;
}

// Cella sotto il mouse (false se il gioco non e' pronto o il mouse non e' sul terreno)
bool cella_mouse(int& x, int& y)
{
	if (leggi<int>(MODALITA, 0x58) != 1)
		return false;
	auto gioco = leggi<uintptr_t>(MODALITA, 4);
	if (!leggibile(gioco) || leggi<uint32_t>(gioco, 0) != GIOCO_VTABLE)
		return false;
	x = y = -1;
	reinterpret_cast<tCellaMouse>(CELLA_MOUSE)(reinterpret_cast<void*>(gioco), &x, &y);
	return x >= 0 && y >= 0;
}

// Disegno di una piastrella da fuori (celle_disegna_cella): valido solo durante disegna_celle
struct Pennello {
	uintptr_t terreno = 0;
	void* matrice = nullptr;
	void* tex = nullptr;
} g_pennello;

void piastrella(int x, int y, uint32_t colore)
{
	if (g_pennello.terreno == 0 || (colore >> 24) == 0 || x < 0 || y < 0)
		return;
	auto t = reinterpret_cast<void*>(g_pennello.terreno);
	if (g_pennello.tex != nullptr)
		reinterpret_cast<tCellaTex>(CELLA_TEXTURE)(t, g_pennello.matrice, x, y, colore, g_pennello.tex,
		                                          reinterpret_cast<const float*>(UV));
	else
		reinterpret_cast<tCellaGrid>(leggi<uintptr_t>(leggi<uintptr_t>(g_pennello.terreno, 0), 0x38))(t, g_pennello.matrice, x, y, colore);
}

void disegna_celle(uintptr_t vista)
{
	controlla_ini();
	if (leggi<uint32_t>(vista, 0) != VISTA_VTABLE)
		return;
	auto mondo = leggi<uintptr_t>(vista, 0x1b0);
	if (!leggibile(mondo) || leggi<uint32_t>(mondo, 0) != MONDO_VTABLE)
		return;
	auto terreno = leggi<uintptr_t>(mondo, 0x28);
	if (!leggibile(terreno) || leggi<uint32_t>(terreno, 0) != TERRENO_VTABLE)
		return;
	// Mappa nuova (terreno diverso): il client ha liberato le texture della mappa vecchia, la nostra va richiesta di
	// nuovo (prima si teneva il puntatore vecchio: crash in SetTexture dopo un teletrasporto, 15/12/2026)
	static uintptr_t terreno_texture = 0;
	if (terreno != terreno_texture) {
		terreno_texture = terreno;
		g_tex_cercata = false;
		g_tex = nullptr;
	}
	// scheda Overlays (sovrapposizioni.cpp): sotto le celle del mercato
	g_pennello.terreno = terreno;
	g_pennello.matrice = reinterpret_cast<void*>(vista + 0x98);
	g_pennello.tex = g_tex_ok ? texture() : nullptr;
	sovrapposizioni_disegna(mondo, terreno);
	lanci_disegna(); // scheda Casts: area dei lanci a terra (lanci.cpp)
	g_pennello.terreno = 0;
	if (g_lato == 0)
		return;
	if (g_terreno == 0) {
		g_terreno = terreno;
	} else if (g_terreno != terreno) {
		g_lato = 0; // mappa cambiata
		pnt_log("celle: mappa cambiata, celle tolte");
		return;
	}
	int mx = -1, my = -1;
	cella_mouse(mx, my);

	void* tex = g_tex_ok ? texture() : nullptr;
	auto con_texture = reinterpret_cast<tCellaTex>(CELLA_TEXTURE);
	auto con_grid = reinterpret_cast<tCellaGrid>(leggi<uintptr_t>(leggi<uintptr_t>(terreno, 0), 0x38));
	void* matrice = reinterpret_cast<void*>(vista + 0x98);
	const float* uv = reinterpret_cast<const float*>(UV);
	// Colori scelti nella finestra Project NT Settings (scheda Market): solo il colore, la trasparenza resta
	// quella di projectnt.ini [celle]; la cella sotto il mouse e' piu' chiara e piena
	auto chiaro = [](uint32_t rgb) {
		uint32_t r = (rgb >> 16) & 0xff, g = (rgb >> 8) & 0xff, b = rgb & 0xff;
		return ((r + (255 - r) / 3) << 16) | ((g + (255 - g) / 3) << 8) | (b + (255 - b) / 3);
	};
	uint32_t verde = g_imp.verde, verde_mouse = g_imp.verde_mouse, rosso = g_imp.rosso, rosso_mouse = g_imp.rosso_mouse;
	uint32_t cv = static_cast<uint32_t>(pnt_impostazione("celle_verde")) & 0xFFFFFF;
	uint32_t cr = static_cast<uint32_t>(pnt_impostazione("celle_rossa")) & 0xFFFFFF;
	if (cv != 0x40FF60) {
		verde = (g_imp.verde & 0xFF000000) | cv;
		verde_mouse = (g_imp.verde_mouse & 0xFF000000) | chiaro(cv);
	}
	if (cr != 0xFF4040) {
		rosso = (g_imp.rosso & 0xFF000000) | cr;
		rosso_mouse = (g_imp.rosso_mouse & 0xFF000000) | chiaro(cr);
	}
	for (int r = 0; r < g_lato; ++r)
		for (int c = 0; c < g_lato; ++c) {
			uint8_t s = g_stati[r * g_lato + c];
			if (s != 1 && s != 2 && s != 3)
				continue;
			int x = g_x + c, y = g_y + r;
			bool mouse = (x == mx && y == my);
			uint32_t colore = s == 1 ? (mouse ? verde_mouse : verde)
			                : s == 3 ? (mouse ? g_imp.scelta_mouse : g_imp.scelta) : (mouse ? rosso_mouse : rosso);
			if ((colore >> 24) == 0)
				continue; // invisibile: non si disegna
			if (tex != nullptr)
				con_texture(reinterpret_cast<void*>(terreno), matrice, x, y, colore, tex, uv);
			else
				con_grid(reinterpret_cast<void*>(terreno), matrice, x, y, colore);
		}
}

void __fastcall mio_disegna(void* vista, void* /*edx*/)
{
	g_disegna(vista);
	__try {
		disegna_celle(reinterpret_cast<uintptr_t>(vista));
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		if (++g_errori <= 5)
			pnt_log("celle: errore nel disegno (0x%08lX), fotogramma saltato", GetExceptionCode());
	}
}

} // namespace

void celle_mappa_cambiata()
{
	g_tex_cercata = false;
	g_tex = nullptr;
}

void celle_disegna_cella(int x, int y, uint32_t colore)
{
	piastrella(x, y, colore);
}

void celle_ricevute(const char* dati, int n)
{
	if (n < 5)
		return;
	int16_t x, y;
	memcpy(&x, dati, 2);
	memcpy(&y, dati + 2, 2);
	int lato = static_cast<uint8_t>(dati[4]);
	if (lato == 0 || lato > LATO_MAX || n < 5 + lato * lato)
		return;
	memcpy(g_stati, dati + 5, static_cast<size_t>(lato) * lato);
	g_x = x;
	g_y = y;
	if (g_lato == 0)
		g_terreno = 0;
	g_lato = lato;
}

void celle_via()
{
	g_lato = 0;
}

void celle_avvio()
{
	// projectnt.ini accanto all'eseguibile
	DWORD n = GetModuleFileNameA(nullptr, g_ini, MAX_PATH);
	while (n > 0 && g_ini[n - 1] != '\\' && g_ini[n - 1] != '/')
		--n;
	g_ini[n] = '\0';
	strcat_s(g_ini, "projectnt.ini");
	if (GetFileAttributesA(g_ini) == INVALID_FILE_ATTRIBUTES)
		scrivi_ini_predefinito();

	g_tex_ok = memcmp(reinterpret_cast<void*>(CELLA_TEXTURE), CELLA_TEXTURE_BYTE, sizeof(CELLA_TEXTURE_BYTE)) == 0;
	if (!g_tex_ok)
		pnt_log("celle: funzione della texture inattesa, si usa grid.tga");
	g_disegna = reinterpret_cast<tDisegna>(pnt_aggancia(VISTA_DISEGNA, VISTA_DISEGNA_BYTE, sizeof(VISTA_DISEGNA_BYTE),
	                                                    reinterpret_cast<void*>(&mio_disegna), "celle (CView)"));
}
