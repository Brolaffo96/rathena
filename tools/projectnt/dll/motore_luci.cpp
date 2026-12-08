// Project NT: motore Direct3D 11, luci delle mappe (studio in tools/projectnt/client/note_luci.md, 08/12/2026).
//
// Passo B: luci vere (voce Display > Map lights). Lo shader aggiunge a ogni pixel del mondo la luce delle luci vicine
// (RSW: luci di Gravity + fuochi degli effetti 47), su modelli e sprite; sul terreno poco (c'e' gia' la lightmap).
//
// Prova A (solo con [motore] luci_prova = 1 in projectnt_diagnosi.ini): lo shader ricava la posizione nel mondo di ogni
// pixel del mondo (rhw dei vertici + inversa della vista del client) e ci disegna una griglia a ogni cella e un cerchio
// dove l'RSW della mappa mette ogni luce. Se la griglia resta ferma sul terreno e i cerchi cadono su torce e bracieri,
// i conti sono giusti e si puo' passare alle luci vere.
// - RSW: quando il client apre data\<mappa>.rsw (CFile::Open, agganciato in voci_meteo.cpp) si leggono le luci
//   (oggetti di tipo 2: nome, posizione, colore RGB 0-1, raggio). Solo RSW 2.1 per ora.
// - Telecamera: [CGameMode + 0xd0] CView, matrice di vista 4x3 in +0x98 (c = p * M, traslazione nella quarta riga);
//   renderer [0xee5be0]: hpc, vpc, xoffset, yoffset (stessi indirizzi di telecamera.cpp).
#include "motore_d3d11.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

const uintptr_t MODALITA = 0xe8e300;
const uint32_t GIOCO_VTABLE = 0xd3246c;
const uint32_t VISTA_VTABLE = 0xd29cd0;
const uintptr_t RENDERER = 0xee5be0;

struct Luce {
	float x, y, z, raggio;
	float r, g, b;
	float fuoco; // 0 = luce fissa; > 0 = fuoco che tremola (fase diversa per ognuno)
};

// Fuochi: gli effetti 47 dell'RSW (fiamma) stanno proprio sui bracieri e sulle torce, mentre le luci di Gravity sono a
// 20-50 unita' di distanza (servivano a "cuocere" la lightmap del terreno). Ogni fuoco diventa una luce arancione.
const int EFFETTO_FUOCO = 47;
const float FUOCO_RAGGIO = 75.0f;
const float FUOCO_ALTEZZA = 8.0f; // y negativa = verso l'alto
const float FUOCO_COLORE[3] = { 1.0f, 0.55f, 0.22f };
// luci mandate allo shader: le piu' vicine al punto guardato, entro DISTANZA_MAX (piu' lontane non si vedono)
const int LUCI_SHADER = 32;
const float DISTANZA_MAX = 450.0f;

bool g_prova = false;
CRITICAL_SECTION g_cs;
bool g_cs_pronta = false;
std::vector<Luce> g_luci;
char g_mappa[64] = "";
const char* g_vista_vista = nullptr; // CView controllato l'ultima volta (VirtualQuery solo quando cambia)
bool g_vista_ok = false;
bool g_log_pos = false;

bool leggibile(const void* p, size_t n)
{
	if (p == nullptr)
		return false;
	MEMORY_BASIC_INFORMATION m;
	if (VirtualQuery(p, &m, sizeof(m)) == 0 || m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
		return false;
	return reinterpret_cast<uintptr_t>(p) + n <= reinterpret_cast<uintptr_t>(m.BaseAddress) + m.RegionSize;
}

template <typename T> T leggi(const uint8_t* d, size_t p)
{
	T v;
	memcpy(&v, d + p, sizeof(T));
	return v;
}

bool analizza(const uint8_t* d, size_t n, std::vector<Luce>& luci, int& oggetti)
{
	if (n < 250 || memcmp(d, "GRSW", 4) != 0)
		return false;
	if (d[4] != 2 || d[5] != 1) {
		pnt_log("luci: RSW versione %d.%d non ancora gestita", d[4], d[5]);
		return false;
	}
	size_t p = 6 + 40 * 4 + 24 + 36 + 16; // nomi dei file, acqua, luce globale, terreno
	int quanti = leggi<int>(d, p);
	p += 4;
	if (quanti < 0 || quanti > 200000)
		return false;
	for (int i = 0; i < quanti; ++i) {
		if (p + 4 > n)
			return false;
		int tipo = leggi<int>(d, p);
		p += 4;
		size_t dim = tipo == 1 ? 248 : tipo == 2 ? 108 : tipo == 3 ? 192 : tipo == 4 ? 116 : 0;
		if (dim == 0 || p + dim > n)
			return false;
		if (tipo == 2) {
			Luce l;
			l.x = leggi<float>(d, p + 80);
			l.y = leggi<float>(d, p + 84);
			l.z = leggi<float>(d, p + 88);
			l.r = leggi<float>(d, p + 92);
			l.g = leggi<float>(d, p + 96);
			l.b = leggi<float>(d, p + 100);
			l.raggio = leggi<float>(d, p + 104);
			// valori rotti in pochi RSW (raggi o colori enormi): scartati
			bool ok = std::isfinite(l.x) && std::isfinite(l.y) && std::isfinite(l.z) && l.raggio > 1.0f &&
				l.raggio < 2000.0f && l.r >= 0 && l.g >= 0 && l.b >= 0 && l.r <= 4 && l.g <= 4 && l.b <= 4;
			l.fuoco = 0;
			if (ok)
				luci.push_back(l);
		} else if (tipo == 4 && leggi<int>(d, p + 92) == EFFETTO_FUOCO) {
			Luce l;
			l.x = leggi<float>(d, p + 80);
			l.y = leggi<float>(d, p + 84) - FUOCO_ALTEZZA;
			l.z = leggi<float>(d, p + 88);
			l.raggio = FUOCO_RAGGIO;
			l.r = FUOCO_COLORE[0];
			l.g = FUOCO_COLORE[1];
			l.b = FUOCO_COLORE[2];
			l.fuoco = 1.0f + static_cast<float>(luci.size() % 17) * 0.37f;
			if (std::isfinite(l.x) && std::isfinite(l.y) && std::isfinite(l.z))
				luci.push_back(l);
		}
		p += dim;
		++oggetti;
	}
	return true;
}

// Inversa di una matrice 3x3 (righe a[0..2], a[3..5], a[6..8])
bool inversa3(const float* a, float* o)
{
	float c0 = a[4] * a[8] - a[5] * a[7], c1 = a[5] * a[6] - a[3] * a[8], c2 = a[3] * a[7] - a[4] * a[6];
	float det = a[0] * c0 + a[1] * c1 + a[2] * c2;
	if (std::fabs(det) < 1e-12f)
		return false;
	float k = 1.0f / det;
	o[0] = c0 * k; o[1] = (a[2] * a[7] - a[1] * a[8]) * k; o[2] = (a[1] * a[5] - a[2] * a[4]) * k;
	o[3] = c1 * k; o[4] = (a[0] * a[8] - a[2] * a[6]) * k; o[5] = (a[2] * a[3] - a[0] * a[5]) * k;
	o[6] = c2 * k; o[7] = (a[1] * a[6] - a[0] * a[7]) * k; o[8] = (a[0] * a[4] - a[1] * a[3]) * k;
	return true;
}

bool analizza_sicuro(const uint8_t* d, size_t n, std::vector<Luce>& luci, int& oggetti)
{
	__try {
		return analizza(d, n, luci, oggetti);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

} // namespace

void motore_luci_avvio(bool prova)
{
	g_prova = prova;
	PntVoce v;
	v.scheda = "Display";
	v.gruppo = "Map lights";
	v.chiave = "luci_mappa";
	v.titolo = "Map lights";
	v.aiuto = "Torches, braziers and lamps light up characters, monsters and buildings near them. New engine only.";
	v.predefinito = 1;
	pnt_voce(v);
	v = PntVoce();
	v.scheda = "Display";
	v.gruppo = "Map lights";
	v.chiave = "luci_forza";
	v.titolo = "Light strength";
	v.tipo = PntVoceTipo::Cursore;
	v.minimo = 20;
	v.massimo = 200;
	v.passo = 10;
	v.predefinito = 100;
	v.unita = "%";
	v.genitore = "luci_mappa";
	pnt_voce(v);
	v.chiave = "luci_terreno";
	v.titolo = "Light on the ground";
	v.aiuto = "The ground already has the map's light painted on it: a little more is enough.";
	v.minimo = 0;
	v.massimo = 100;
	v.predefinito = 30;
	pnt_voce(v);
	if (!g_cs_pronta) {
		InitializeCriticalSection(&g_cs);
		g_cs_pronta = true;
	}
	if (prova)
		pnt_log("luci: prova A accesa (griglia del mondo e cerchi sulle luci dell'RSW)");
}

bool motore_luci_attive()
{
	return g_prova || pnt_impostazione("luci_mappa") != 0;
}

// gli RSW si leggono sempre (una volta per mappa, pochi microsecondi): cosi' la voce accesa vale subito
bool motore_luci_attive_file()
{
	return true;
}

// voci_meteo.cpp, CFile::Open riuscita: file del client gia' in memoria
void motore_luci_file(const char* nome, const void* dati, size_t n)
{
	if (nome == nullptr || dati == nullptr)
		return;
	size_t l = strlen(nome);
	if (l < 5 || _stricmp(nome + l - 4, ".rsw") != 0)
		return;
	std::vector<Luce> luci;
	int oggetti = 0;
	bool ok = analizza_sicuro(static_cast<const uint8_t*>(dati), n, luci, oggetti);
	const char* breve = strrchr(nome, '\\');
	breve = breve ? breve + 1 : nome;
	EnterCriticalSection(&g_cs);
	g_luci.swap(luci);
	strncpy_s(g_mappa, breve, _TRUNCATE);
	LeaveCriticalSection(&g_cs);
	g_log_pos = true;
	if (ok) {
		pnt_log("luci: %s, %d oggetti, %u luci (fuochi compresi)", breve, oggetti, static_cast<unsigned>(g_luci.size()));
		for (size_t i = 0; i < g_luci.size() && i < 3; ++i)
			pnt_log("luci:   (%.1f, %.1f, %.1f) raggio %.0f colore %.2f %.2f %.2f", g_luci[i].x, g_luci[i].y, g_luci[i].z,
				g_luci[i].raggio, g_luci[i].r, g_luci[i].g, g_luci[i].b);
	} else
		pnt_log("luci: %s non letto", breve);
}

namespace motore {

// Una volta per fotogramma (Dispositivo::BeginScene): telecamera e luci vicine per lo shader. false = niente mondo
bool luci_mondo(Mondo& m)
{
	memset(&m, 0, sizeof(m));
	if (!motore_luci_attive() || *reinterpret_cast<int*>(MODALITA + 0x58) != 1)
		return false;
	auto gioco = *reinterpret_cast<const char**>(MODALITA + 4);
	if (!leggibile(gioco, 0xd4) || *reinterpret_cast<const uint32_t*>(gioco) != GIOCO_VTABLE)
		return false;
	auto vista = *reinterpret_cast<const char* const*>(gioco + 0xd0);
	if (vista != g_vista_vista) {
		g_vista_vista = vista;
		g_vista_ok = leggibile(vista, 0xf8);
	}
	if (!g_vista_ok || *reinterpret_cast<const uint32_t*>(vista) != VISTA_VTABLE)
		return false;
	auto renderer = *reinterpret_cast<const char**>(RENDERER);
	if (!leggibile(renderer, 0x24))
		return false;
	const float* v = reinterpret_cast<const float*>(vista + 0x98);
	float inv[9];
	if (!inversa3(v, inv))
		return false;
	for (int r = 0; r < 3; ++r) {
		m.inv[r][0] = inv[r * 3 + 0];
		m.inv[r][1] = inv[r * 3 + 1];
		m.inv[r][2] = inv[r * 3 + 2];
	}
	m.trasl[0] = v[9];
	m.trasl[1] = v[10];
	m.trasl[2] = v[11];
	m.proiez[0] = *reinterpret_cast<const float*>(renderer + 0);
	m.proiez[1] = *reinterpret_cast<const float*>(renderer + 4);
	m.proiez[2] = static_cast<float>(*reinterpret_cast<const int*>(renderer + 0x1c));
	m.proiez[3] = static_cast<float>(*reinterpret_cast<const int*>(renderer + 0x20));
	if (m.proiez[0] == 0 || m.proiez[1] == 0)
		return false;
	// le luci piu' vicine al punto guardato dalla telecamera (CView + 0x20)
	const float* guardato = reinterpret_cast<const float*>(vista + 0x20);
	float gx = guardato[0], gz = guardato[2];
	EnterCriticalSection(&g_cs);
	static std::vector<std::pair<float, const Luce*>> vicine;
	vicine.clear();
	const float limite = g_prova ? 1e30f : (DISTANZA_MAX + 100.0f) * (DISTANZA_MAX + 100.0f);
	for (const Luce& l : g_luci) {
		float d2 = (l.x - gx) * (l.x - gx) + (l.z - gz) * (l.z - gz);
		if (d2 < limite)
			vicine.push_back({ d2, &l });
	}
	size_t n = (std::min)(vicine.size(), static_cast<size_t>(g_prova ? MAX_LUCI : LUCI_SHADER));
	std::partial_sort(vicine.begin(), vicine.begin() + n, vicine.end(),
		[](const auto& a, const auto& b) { return a.first < b.first; });
	for (size_t i = 0; i < n; ++i) {
		const Luce& l = *vicine[i].second;
		m.luci_pos[i][0] = l.x;
		m.luci_pos[i][1] = l.y;
		m.luci_pos[i][2] = l.z;
		m.luci_pos[i][3] = l.raggio;
		m.luci_col[i][0] = l.r;
		m.luci_col[i][1] = l.g;
		m.luci_col[i][2] = l.b;
		m.luci_col[i][3] = l.fuoco;
	}
	m.info[0] = g_prova ? 1 : 2; // 1 = prova A (griglia), 2 = luci vere
	m.info[1] = static_cast<int>(n);
	m.regola[0] = pnt_impostazione("luci_forza") / 100.0f;
	m.regola[1] = pnt_impostazione("luci_terreno") / 100.0f;
	m.regola[2] = static_cast<float>(GetTickCount64() % 100000) / 1000.0f; // secondi, per il tremolio dei fuochi
	LeaveCriticalSection(&g_cs);
	if (g_log_pos) { // una volta per mappa: per confrontare le coordinate del personaggio con quelle delle luci
		g_log_pos = false;
		pnt_log("luci: telecamera guarda (%.1f, %.1f, %.1f), %u luci mandate allo shader", gx, guardato[1], gz,
			static_cast<unsigned>(n));
	}
	return true;
}

} // namespace motore
