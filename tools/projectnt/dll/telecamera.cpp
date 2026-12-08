// Project NT: prova della telecamera del client (studio del motore Direct3D 11, 08/12/2026).
//
// Il client manda a DirectX 7 tutto gia' proiettato sullo schermo (vertici XYZRHW, vedi diagnosi_d3d.cpp): per le
// luci e le ombre del motore nuovo serve sapere dove sono le cose nel mondo, cioe' la telecamera del client.
// Questo modulo la legge e lo dimostra: proietta dei punti del mondo con la stessa formula del client e ci disegna
// sopra un segno. Se il segno resta fermo sul suo punto mentre si gira, si zooma o si cammina, la telecamera e' giusta.
//
// Solo prova, solo dove la si accende: projectnt_diagnosi.ini accanto all'eseguibile con
//     [diagnosi]
//     telecamera = 1
// Nel gioco: Ctrl+Shift+T mette un segno (numerato, al massimo 9) dove sta il proprio personaggio; Ctrl+Shift+Y li
// toglie. Un cerchio verde segue il personaggio (calcolato da noi) e un quadratino giallo sta dove lo mette il
// client ([pg + 0xac], [pg + 0xb0]): devono coincidere. La differenza va anche in projectnt_dll.log.
//
// Indirizzi (eseguibile 2022-04-06, trovati l'08/12/2026, appunti in tools/projectnt/client/note_dll.md):
// - 0xe8e300 gestore delle modalita' ([+0x58] == 1: [+4] e' CGameMode, vtable 0xd3246c)
// - [CGameMode + 0xd0] CView (vtable 0xd29cd0), [CGameMode + 0xcc] CWorld, [CWorld + 0x2c] il proprio personaggio,
//   posizione nel mondo in [pg + 0x10], [+0x14], [+0x18] (float; la y e' l'altezza, negativa verso l'alto)
// - CView: +0x20 punto guardato, +0x2c latitudine, +0x30 longitudine, +0x34 distanza, +0x80 occhio, +0x8c "su",
//   +0x98 matrice di vista 4x3 (mondo -> telecamera, fatta da 0x4de560 in 0x667c40), +0xc8 la sua inversa
// - [0xee5be0] renderer: +0 hpc, +4 vpc (float), +0x1c xoffset, +0x20 yoffset (int)
// - proiezione del client (0x4eb970): c = p * M (righe di 3 float, traslazione nella quarta),
//   oow = 1 / c.z, x = c.x * oow * hpc + xoffset, y = c.y * oow * vpc + yoffset
#include "projectnt.hpp"

#include <cstdio>

namespace {

const uintptr_t MODALITA = 0xe8e300;
const uint32_t GIOCO_VTABLE = 0xd3246c;
const uint32_t VISTA_VTABLE = 0xd29cd0;
const uintptr_t RENDERER = 0xee5be0;

bool g_acceso = false;

struct V3 { float x, y, z; };
V3 g_segni[9];
int g_n_segni = 0;
bool g_t_prima = false, g_y_prima = false;
DWORD g_ultimo_log = 0;
int g_log_fatti = 0;

bool leggibile(const void* p, size_t n)
{
	if (p == nullptr)
		return false;
	MEMORY_BASIC_INFORMATION m;
	if (VirtualQuery(p, &m, sizeof(m)) == 0 || m.State != MEM_COMMIT)
		return false;
	if (m.Protect & (PAGE_NOACCESS | PAGE_GUARD))
		return false;
	auto fine = reinterpret_cast<uintptr_t>(m.BaseAddress) + m.RegionSize;
	return reinterpret_cast<uintptr_t>(p) + n <= fine;
}

struct Telecamera {
	const float* m;  // 12 float
	float hpc, vpc;
	int xoff, yoff;
};

// false se il punto e' dietro la telecamera
bool proietta(const Telecamera& t, const V3& p, float& x, float& y)
{
	const float* m = t.m;
	float cz = p.x * m[2] + p.y * m[5] + p.z * m[8] + m[11];
	if (cz <= 0.01f)
		return false;
	float oow = 1.0f / cz;
	float cx = p.x * m[0] + p.y * m[3] + p.z * m[6] + m[9];
	float cy = p.x * m[1] + p.y * m[4] + p.z * m[7] + m[10];
	x = cx * oow * t.hpc + static_cast<float>(t.xoff);
	y = cy * oow * t.vpc + static_cast<float>(t.yoff);
	return true;
}

bool tasti(int lettera)
{
	return (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_SHIFT) & 0x8000) &&
		(GetAsyncKeyState(lettera) & 0x8000);
}

void segno(HDC dc, int x, int y, int r, COLORREF colore, const char* testo)
{
	HPEN penna = CreatePen(PS_SOLID, 3, colore);
	HGDIOBJ prima = SelectObject(dc, penna);
	HGDIOBJ pennello = SelectObject(dc, GetStockObject(NULL_BRUSH));
	Ellipse(dc, x - r, y - r, x + r, y + r);
	MoveToEx(dc, x - r - 6, y, nullptr); LineTo(dc, x + r + 6, y);
	MoveToEx(dc, x, y - r - 6, nullptr); LineTo(dc, x, y + r + 6);
	SelectObject(dc, pennello);
	SelectObject(dc, prima);
	DeleteObject(penna);
	if (testo != nullptr) {
		SetBkMode(dc, TRANSPARENT);
		SetTextColor(dc, RGB(0, 0, 0));
		TextOutA(dc, x + r + 5, y - r - 15, testo, static_cast<int>(strlen(testo)));
		SetTextColor(dc, colore);
		TextOutA(dc, x + r + 4, y - r - 16, testo, static_cast<int>(strlen(testo)));
	}
}

void disegna(HDC dc)
{
	if (*reinterpret_cast<int*>(MODALITA + 0x58) != 1)
		return;
	auto gioco = *reinterpret_cast<char**>(MODALITA + 4);
	if (!leggibile(gioco, 0xd4) || *reinterpret_cast<uint32_t*>(gioco) != GIOCO_VTABLE)
		return;
	auto vista = *reinterpret_cast<char**>(gioco + 0xd0);
	if (!leggibile(vista, 0xf8) || *reinterpret_cast<uint32_t*>(vista) != VISTA_VTABLE)
		return;
	auto renderer = *reinterpret_cast<char**>(RENDERER);
	if (!leggibile(renderer, 0x24))
		return;
	Telecamera t;
	t.m = reinterpret_cast<const float*>(vista + 0x98);
	t.hpc = *reinterpret_cast<float*>(renderer + 0);
	t.vpc = *reinterpret_cast<float*>(renderer + 4);
	t.xoff = *reinterpret_cast<int*>(renderer + 0x1c);
	t.yoff = *reinterpret_cast<int*>(renderer + 0x20);

	auto mondo = *reinterpret_cast<char**>(gioco + 0xcc);
	char* pg = leggibile(mondo, 0x30) ? *reinterpret_cast<char**>(mondo + 0x2c) : nullptr;
	if (!leggibile(pg, 0xb4))
		pg = nullptr;
	V3 pos = {};
	if (pg != nullptr)
		pos = *reinterpret_cast<V3*>(pg + 0x10);

	bool t_ora = tasti('T'), y_ora = tasti('Y');
	if (t_ora && !g_t_prima && pg != nullptr) {
		g_segni[g_n_segni % 9] = pos;
		++g_n_segni;
		pnt_log("telecamera: segno %d a (%.1f, %.1f, %.1f)", (g_n_segni - 1) % 9 + 1, pos.x, pos.y, pos.z);
	}
	if (y_ora && !g_y_prima)
		g_n_segni = 0;
	g_t_prima = t_ora;
	g_y_prima = y_ora;

	char testo[8];
	int quanti = g_n_segni < 9 ? g_n_segni : 9;
	for (int i = 0; i < quanti; ++i) {
		float x, y;
		if (!proietta(t, g_segni[i], x, y))
			continue;
		sprintf_s(testo, "%d", i + 1);
		segno(dc, static_cast<int>(x), static_cast<int>(y), 14, RGB(255, 60, 200), testo);
	}

	if (pg != nullptr) {
		float x, y;
		if (proietta(t, pos, x, y)) {
			segno(dc, static_cast<int>(x), static_cast<int>(y), 8, RGB(60, 255, 90), nullptr);
			// dove lo mette il client (piedi)
			float cx = *reinterpret_cast<float*>(pg + 0xac), cy = *reinterpret_cast<float*>(pg + 0xb0);
			HBRUSH giallo = CreateSolidBrush(RGB(255, 230, 0));
			RECT r = { static_cast<int>(cx) - 3, static_cast<int>(cy) - 3, static_cast<int>(cx) + 4, static_cast<int>(cy) + 4 };
			FillRect(dc, &r, giallo);
			DeleteObject(giallo);
			DWORD ora = GetTickCount();
			if ((ora - g_ultimo_log >= 2000 && g_log_fatti < 30) || (t_ora && !g_t_prima)) {
				g_ultimo_log = ora;
				++g_log_fatti;
				pnt_log("telecamera: pg (%.1f, %.1f, %.1f) -> nostro (%.1f, %.1f), client (%.1f, %.1f), differenza (%.1f, %.1f); "
					"lat %.1f long %.1f dist %.1f hpc %.1f vpc %.1f off %d,%d", pos.x, pos.y, pos.z, x, y, cx, cy, x - cx,
					y - cy, *reinterpret_cast<float*>(vista + 0x2c), *reinterpret_cast<float*>(vista + 0x30),
					*reinterpret_cast<float*>(vista + 0x34), t.hpc, t.vpc, t.xoff, t.yoff);
			}
		}
	}
}

} // namespace

// dllmain.cpp (disegna_sopra), con il DC della superficie del fotogramma finito
void telecamera_disegna(HDC dc)
{
	if (!g_acceso)
		return;
	pnt_strato_area(0, 0, 100000, 100000); // solo prova: tutto lo schermo (motore_strato.cpp)
	__try {
		disegna(dc);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		static int errori = 0;
		if (errori++ < 5)
			pnt_log("telecamera: errore (codice %08lX)", GetExceptionCode());
	}
}

void telecamera_avvio()
{
	char ini[MAX_PATH];
	DWORD n = GetModuleFileNameA(nullptr, ini, MAX_PATH);
	while (n > 0 && ini[n - 1] != '\\' && ini[n - 1] != '/')
		--n;
	ini[n] = '\0';
	strcat_s(ini, "projectnt_diagnosi.ini"); // file solo locale: il patcher non lo distribuisce
	g_acceso = GetPrivateProfileIntA("diagnosi", "telecamera", 0, ini) != 0;
	if (g_acceso)
		pnt_log("telecamera: prova accesa (Ctrl+Shift+T segno, Ctrl+Shift+Y via i segni)");
}
