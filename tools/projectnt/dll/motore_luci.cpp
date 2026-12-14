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
#include "ombre_modelli.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>

namespace {

const uintptr_t MODALITA = 0xe8e300;
const uint32_t GIOCO_VTABLE = 0xd3246c;
const uint32_t VISTA_VTABLE = 0xd29cd0;
const uintptr_t RENDERER = 0xee5be0;

struct Luce {
	float x, y, z, raggio;
	float r, g, b;
	float fuoco; // 0 = luce fissa; > 0 = fuoco che tremola (fase diversa per ognuno); -1 = di Gravity (RSW)
	bool notte = false; // lampione: acceso solo di notte (opzione 2 delle righe P di projectnt_luci.txt)
	bool ombra = true;  // false = luce piccola (candele): illumina sempre, senza ombra (opzione 4 delle righe P)
	int oggetto = -1;   // righe P: indice dell'oggetto dell'RSW (il modello della lampada), che non fa ombra alla luce
	uint32_t unita = 0;  // luce di un'area a terra (Fire Wall, Sanctuary...): UNT_* (luci_aree)
	float ombra_y = NAN; // luci di Gravity nelle mappe di ombre_dipinte: y da cui parte l'ombra (sopra le teste)
	float peso = 0.0f;  // quanto e' accesa nello shader: entra ed esce dalle luci mandate in LUCE_COMPARE secondi
	bool scelta = false;
	float quota = 1.0f; // lanterna di un lampione a piu' lanterne (opzione 8): la sua parte di luce e di alone (1 / quante)
};

// Luci nostre (passo C), da projectnt_luci.txt nella cartella del client (tools/projectnt/client/luci_mappe.py):
// - P: ogni modello con quel nome (lampioni, lanterne, lampadari, candele, bracieri) accende una luce nel punto della
//   sua lampada (dx, dy, dz nelle unita' del modello dal centro della base, y verso il basso), girato e scalato come il
//   modello nell'RSW; opzioni 1 tremola, 2 solo di notte (lampioni delle citta', fase 2), 4 senza ombra (candele).
//   Piu' righe P per lo stesso modello = piu' luci;
// - E: ogni effetto dell'RSW con quell'id (fiamme 47 sui bracieri e sulle torce: le luci di Gravity sono a 20-50 unita'
//   di distanza, servivano a "cuocere" la lightmap del terreno) accende una luce "altezza" sopra l'effetto;
// - L: luci messe a mano in una mappa (coordinate del mondo).
// Senza file: solo le fiamme 47, come nel passo B.
struct Sorgente {
	float altezza, r, g, b, raggio;
	bool tremola;
	bool notte = false;
};
struct PuntoModello {
	float dx, dy, dz, r, g, b, raggio;
	int opzioni; // 1 tremola, 2 solo di notte, 4 senza ombra
};
std::multimap<std::string, PuntoModello> g_punti_modello; // nome del modello in minuscolo (cp949, come nell'RSW)
std::map<int, Sorgente> g_effetti;
std::multimap<std::string, Luce> g_a_mano; // nome della mappa in minuscolo (senza .rsw)
// S: la fiamma (effetto) che sta proprio sopra quel modello ha la luce ad "altezza" (unita' del modello, per la sua
// scala y) sopra la BASE del modello (bracieri a gabbia delle fogne: la luce sopra la gabbia, non dentro). Dalla base e
// non dalla fiamma (09/12/2026): lo stesso braciere in mappe diverse ha la fiamma a quote diverse (fogne 8 dalla base,
// Clock Tower 2 con scala 0,74) e la luce finiva dentro la gabbia
struct SuModello {
	int effetto;
	float altezza;
};
std::map<std::string, SuModello> g_su_modelli; // nome del modello in minuscolo; "mappa|modello" = solo in quella mappa
// (righe "S mappa|altezza": lo stesso braciere in mappe diverse puo' volere la luce a un'altezza diversa)
std::set<std::string> g_vetri_nomi; // righe V: texture dei vetri dei lampioni (minuscolo, come le chiama il client)
std::string g_mappa_analisi; // mappa dell'RSW che analizza() sta leggendo (minuscolo, senza .rsw)
TerrenoAltezze g_terreno_analisi; // il suo terreno (GND), letto una volta in motore_luci_file
bool g_terreno_analisi_ok = false;
bool g_dipinte_analisi = false;   // ha le ombre dipinte (ombre_dipinte)

std::string minuscolo(std::string t)
{
	for (char& c : t)
		if (c >= 'A' && c <= 'Z')
			c = static_cast<char>(c - 'A' + 'a');
		else if (c == '/')
			c = '\\';
	return t;
}

void carica_tabella(const std::string& file)
{
	g_effetti[47] = { 8.0f, 1.0f, 0.55f, 0.22f, 75.0f, true };
	FILE* f = nullptr;
	if (fopen_s(&f, file.c_str(), "rb") != 0 || f == nullptr) {
		pnt_log("luci: %s non c'e': solo le fiamme degli effetti 47", file.c_str());
		return;
	}
	char riga[512];
	int m = 0, e = 0, l = 0, s_n = 0;
	while (fgets(riga, sizeof(riga), f)) {
		size_t n = strlen(riga);
		while (n > 0 && (riga[n - 1] == '\n' || riga[n - 1] == '\r'))
			riga[--n] = '\0';
		Sorgente s{};
		int tremola = 0, usati = 0;
		PuntoModello pm{};
		if (riga[0] == 'P' && sscanf_s(riga, "P %d %f %f %f %f %f %f %f %n", &pm.opzioni, &pm.dx, &pm.dy, &pm.dz, &pm.r,
				&pm.g, &pm.b, &pm.raggio, &usati) == 8 && usati > 0 && riga[usati] != '\0' && std::isfinite(pm.dx) &&
				std::isfinite(pm.dy) && std::isfinite(pm.dz) && pm.raggio > 0.0f) {
			g_punti_modello.insert({ minuscolo(riga + usati), pm });
			++m;
		} else if (riga[0] == 'E') {
			int id = 0;
			if (sscanf_s(riga, "E %d %f %f %f %f %f %d", &id, &s.altezza, &s.r, &s.g, &s.b, &s.raggio, &tremola) == 7) {
				s.tremola = tremola != 0;
				g_effetti[id] = s;
				++e;
			}
		} else if (riga[0] == 'S') {
			SuModello su{};
			char mappa[64] = "";
			if (sscanf_s(riga, "S %d %f %n", &su.effetto, &su.altezza, &usati) == 2 && usati > 0 && riga[usati] != '\0' &&
					std::isfinite(su.altezza)) {
				g_su_modelli[minuscolo(riga + usati)] = su;
				++s_n;
			} else if (sscanf_s(riga, "SM %63s %d %f %n", mappa, static_cast<unsigned>(sizeof(mappa)), &su.effetto,
					&su.altezza, &usati) == 3 && usati > 0 && riga[usati] != '\0' && std::isfinite(su.altezza)) {
				// SM mappa effetto altezza modello: come S, ma solo in quella mappa
				g_su_modelli[minuscolo(mappa) + "|" + minuscolo(riga + usati)] = su;
				++s_n;
			}
		} else if (riga[0] == 'V' && riga[1] == ' ' && riga[2] != '\0') {
			g_vetri_nomi.insert(minuscolo(riga + 2)); // texture del vetro di un lampione (vetri_superfici)
		} else if (riga[0] == 'L') {
			char mappa[64] = "";
			Luce x{};
			if (sscanf_s(riga, "L %63s %f %f %f %f %f %f %f %d", mappa, static_cast<unsigned>(sizeof(mappa)), &x.x, &x.y,
					&x.z, &x.r, &x.g, &x.b, &x.raggio, &tremola) == 9) {
				x.fuoco = tremola ? 1.0f : 0.0f;
				g_a_mano.insert({ minuscolo(mappa), x });
				++l;
			}
		}
	}
	fclose(f);
	pnt_log("luci: projectnt_luci.txt, %d punti su modelli, %d effetti, %d fiamme su modelli, %d luci a mano, %u vetri", m, e,
		s_n, l, static_cast<unsigned>(g_vetri_nomi.size()));
}

Luce da_sorgente(const Sorgente& s, float x, float y, float z, size_t indice)
{
	Luce l;
	l.x = x;
	l.y = y - s.altezza; // y negativa = verso l'alto
	l.z = z;
	l.raggio = s.raggio;
	l.r = s.r;
	l.g = s.g;
	l.b = s.b;
	l.fuoco = s.tremola ? 1.0f + static_cast<float>(indice % 17) * 0.37f : 0.0f;
	l.notte = s.notte;
	return l;
}
// luci mandate allo shader: le piu' vicine al punto guardato, entro DISTANZA_MAX (piu' lontane non si vedono)
const int LUCI_SHADER = 32;
// una luce che entra o esce dalle LUCI_SHADER (muovendo la telecamera) si accende e si spegne piano, invece di
// comparire di colpo (Simone, 09/12/2026: lampi di luce nelle fogne di Prontera)
const float LUCE_COMPARE = 0.5f;
const float DISTANZA_MAX = 450.0f;

bool g_prova = false;
std::string g_ini_diagnosi; // projectnt_diagnosi.ini (riletto ogni 2 s per sole_giro, solo prove)
int g_diario = 0;
volatile LONG g_mappa_n = 0; // cresce a ogni mappa caricata: le ombre dimenticano i modelli della mappa prima // [motore] luci_diario = 1: tipi di disegno del mondo nel log (motore_dispositivo.cpp)
int g_debug = 0; // [motore] luci_debug = 1 in projectnt_diagnosi.ini: la passata finale mostra i tipi dei pixel
CRITICAL_SECTION g_cs;
bool g_cs_pronta = false;
std::vector<Luce> g_luci;
char g_mappa[64] = "";
const char* g_vista_vista = nullptr; // CView controllato l'ultima volta (VirtualQuery solo quando cambia)
bool g_vista_ok = false;
bool g_log_pos = false;

// Luce globale della mappa (RSW: sole con longitudine e latitudine, diffusa e ambiente RGB). Gravity la usa per terreno e
// modelli, ma disegna gli sprite sempre a piena luce: nei dungeon scuri i personaggi "brillano". Fase 3d: gli sprite
// prendono la luce della mappa (ambiente + parte della diffusa), cosi' i fuochi hanno qualcosa da illuminare.
struct LuceMappa {
	bool valida = false;
	int lon = 45, lat = 45;
	float diff[3] = { 1, 1, 1 }, amb[3] = { 1, 1, 1 };
	bool chiuso = false; // dungeon o interno: niente ombre del sole (fase 4d)
	bool dipinte = false; // al chiuso ma con le ombre "del sole" come quelle dipinte da Gravity (vedi ombre_dipinte)
	bool notte = false;  // mappa che Gravity ha fatto di notte: niente sole, lampioni sempre accesi
} g_luce_mappa;

// Mappe fatte di notte da Gravity (luce dell'RSW viola o fioca, citta' piene di lanterne): col sole c'era l'ombra del
// personaggio dappertutto anche dove la scena e' notturna (Simone, 09/12/2026, Comodo). Niente sole e i lampioni
// (righe P "solo di notte") sempre accesi; la scena non si scurisce piu' di come l'ha fatta Gravity (lo fa solo la
// notte del server). Luce dell'RSW: comodo 0,60 0,20 0,30; niflheim 0,60 0,40 0,70; xmas 0,77 0,70 0,84.
// Forza delle luci delle skill (Simone, 13/12/2026: di giorno nei campi la luce di Meteor & co. "bruciava" la scena;
// attenzione ai dungeon luminosi come Rachel). Dipende da quanto e' luminosa la scena, non da liste di mappe: luce della
// mappa = luminanza di ambiente + diffusa dell'RSW (campi e citta' 1,30-1,51; ra_san 1,04, odin_tem 1,20; dungeon scuri
// 0,42-0,75, letto il 13/12/2026). Fino a SCENA_SCURA piena forza, da SCENA_CHIARA in su FORZA_GIORNO (un bagliore),
// in mezzo una via di mezzo (Rachel ~60%). La notte del server porta piano verso la piena forza (al chiuso non arriva).
const float SCENA_SCURA = 0.75f, SCENA_CHIARA = 1.30f, FORZA_GIORNO = 0.25f;
float luminanza(const float c[3])
{
	return 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
}
float forza_luci_skill(float notte)
{
	if (!g_luce_mappa.valida)
		return 1.0f;
	float scena = luminanza(g_luce_mappa.amb) + luminanza(g_luce_mappa.diff);
	float t = (scena - SCENA_SCURA) / (SCENA_CHIARA - SCENA_SCURA);
	t = (std::max)(0.0f, (std::min)(1.0f, t));
	float giorno = 1.0f + (FORZA_GIORNO - 1.0f) * t;
	if (g_luce_mappa.chiuso)
		return giorno;
	return giorno + (1.0f - giorno) * notte;
}

bool notte_di_gravity(const std::string& m)
{
	static const char* const mappe[] = { "comodo", "niflheim", "nif_fild01", "nif_fild02", "xmas" };
	for (const char* x : mappe)
		if (m == x)
			return true;
	return false;
}

// Mappe al chiuso in cui Gravity ha dipinto le ombre con la direzione del "sole" dell'RSW (Simone, 12/12/2026: con
// Painted Shadows sono piu' belli). Li' le nostre ombre del sole tornano, nella stessa direzione di quelle dipinte:
// scuriscono e basta (non aggiungono luce, quindi sotto terra non sembra giorno).
// Prima era una lista (gef_dun01, moc_pryd03); Simone, 13/12/2026: "a tutti i dungeon che le hanno". Quasi tutti le
// hanno (immagini dall'alto della lightmap di 190 dungeon): si riconoscono dal GND, dalla parte del terreno in ombra
// (TerrenoAltezze::ombra). Sotto OMBRE_DIPINTE_MIN ci sono solo muri sottili o puntini (mag_dun01 0%, pay_dun01 0,5%,
// alde_dun01 1,1%, pay_dun02 1,3%); gef_dun01 32%, pay_dun00 6,7%, moc_pryd03 100%.
const float OMBRE_DIPINTE_MIN = 0.02f;
bool al_chiuso(const std::string& m);
bool ombre_dipinte(const std::string& m, const TerrenoAltezze& t, bool letto)
{
	// mappe da tenere senza anche se le hanno (da riempire con le prove di Simone)
	static const char* const no[] = { "" };
	for (const char* x : no)
		if (*x && m == x)
			return false;
	return letto && al_chiuso(m) && t.ombra >= OMBRE_DIPINTE_MIN;
}

// Luci di Gravity (RSW) da fare bianche: l'arancione stonava con la luce verde della mappa (Simone, 12/12/2026, nave
// di Alberta). Stessa intensita', appena calda.
bool luci_bianche(const std::string& m)
{
	return m == "alb_ship";
}

// Dungeon e interni dal nome della mappa (Simone, 09/12/2026: a pay_dun00 c'era l'ombra del sole sotto terra).
// L'RSW ha una direzione della luce anche li', non serve a capirlo.
bool al_chiuso(const std::string& m)
{
	static const char* const parti[] = { "dun", "_in", "pryd", "sphinx", "anthell", "tower", "maze", "cave", "sew",
		"_cas", "church", "knight", "prison", "lab", "_tomb", "nyd_", "juperos", "thor_v", "abbey", "ein_d", "kh_",
		"lhz_d", "ra_san", "ice_d", "tha_t", "odin_tem", "mag_dun", "dic_dun", "moc_fild22",
		"airplane", "@air", "air_evt", "air_if", // cabine delle aeronavi (Simone, 10/12/2026)
		"alb_ship" }; // stiva della nave di Alberta, coi lampadari (Simone, 12/12/2026: c'era il sole)
	// elenco delle mappe al chiuso di Gravity (nel client): righe "mappa.rsw#" (Simone, 10/12/2026: que_ba col sole)
	static std::set<std::string> gravity;
	static bool letto = false;
	if (!letto) {
		letto = true;
		std::vector<uint8_t> dati;
		if (pnt_leggi_file("data\\indoorrswtable.txt", dati)) {
			std::string riga;
			dati.push_back('\n');
			for (uint8_t ch : dati) {
				if (ch != '\n') {
					riga += static_cast<char>(ch);
					continue;
				}
				riga = minuscolo(riga);
				size_t f = riga.find(".rsw");
				if (f != std::string::npos && f > 0 && riga.compare(0, 2, "//") != 0)
					gravity.insert(riga.substr(0, f));
				riga.clear();
			}
		}
		pnt_log("luci: %u mappe al chiuso nell'elenco di Gravity", static_cast<unsigned>(gravity.size()));
	}
	if (gravity.count(m))
		return true;
	if (m.rfind("in_", 0) == 0)
		return true;
	for (const char* p : parti)
		if (m.find(p) != std::string::npos)
			return true;
	return false;
}


// Notte (fase 2): il server la manda come stato EFST_SKE (pacchetti.cpp). Col motore New il pacchetto non arriva al
// client (niente velo rosa di Gravity): la notte la fa la passata delle luci, che scurisce e raffredda la scena e
// accende i lampioni. Il valore sfuma in SFUMA_MS.
bool g_notte = false;
float g_notte_val = 0.0f;
ULONGLONG g_notte_tick = 0;
const float SFUMA_MS = 3000.0f;

float notte_valore()
{
	ULONGLONG ora = GetTickCount64();
	float passo = g_notte_tick ? static_cast<float>(ora - g_notte_tick) / SFUMA_MS : 1.0f;
	g_notte_tick = ora;
	float meta = g_notte ? 1.0f : 0.0f;
	if (g_notte_val < meta)
		g_notte_val = (std::min)(meta, g_notte_val + passo);
	else
		g_notte_val = (std::max)(meta, g_notte_val - passo);
	return g_notte_val;
}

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

LuceMappa leggi_luce_mappa(const uint8_t* d, size_t n)
{
	LuceMappa x;
	RswStruttura rs;
	if (!rsw_struttura(d, n, rs))
		return x;
	size_t p = rs.luce;
	x.lon = leggi<int>(d, p);
	x.lat = leggi<int>(d, p + 4);
	bool ok = true;
	for (int i = 0; i < 3; ++i) {
		x.diff[i] = leggi<float>(d, p + 8 + i * 4);
		x.amb[i] = leggi<float>(d, p + 20 + i * 4);
		ok = ok && std::isfinite(x.diff[i]) && std::isfinite(x.amb[i]) && x.diff[i] >= 0 && x.amb[i] >= 0 &&
			x.diff[i] <= 2 && x.amb[i] <= 2;
	}
	x.valida = ok;
	return x;
}

// Punto della lampada di un modello nel mondo, rispetto alla posizione del modello nell'RSW. Come il client (e BrowEdit,
// roBrowser): nel sistema dell'RSW (y verso il basso) il modello si scala, poi si gira attorno a y, poi a x, poi a z,
// con gli angoli in gradi dell'RSW e le rotazioni destrorse standard. Lo zero del modello e' il centro della base (centro
// del riquadro in x e z, punto piu' basso), lo stesso dei punti di luci_mappe.py.
void punto_del_modello(const PuntoModello& pm, const float rot[3], const float sc[3], float out[3])
{
	const float g = 3.14159265f / 180.0f;
	float x = pm.dx * sc[0], y = pm.dy * sc[1], z = pm.dz * sc[2];
	float c = std::cos(rot[1] * g), s = std::sin(rot[1] * g); // y
	float x2 = x * c + z * s, z2 = -x * s + z * c;
	x = x2; z = z2;
	c = std::cos(rot[0] * g); s = std::sin(rot[0] * g);       // x
	float y2 = y * c - z * s;
	z2 = y * s + z * c;
	y = y2; z = z2;
	c = std::cos(rot[2] * g); s = std::sin(rot[2] * g);       // z
	x2 = x * c - y * s;
	y2 = x * s + y * c;
	out[0] = x2;
	out[1] = y2;
	out[2] = z;
}

bool analizza(const uint8_t* d, size_t n, std::vector<Luce>& luci, int& oggetti)
{
	RswStruttura rs;
	if (!rsw_struttura(d, n, rs)) {
		if (n >= 6 && memcmp(d, "GRSW", 4) == 0)
			pnt_log("luci: RSW versione %d.%d non ancora gestita", d[4], d[5]);
		return false;
	}
	size_t p = rs.oggetti;
	const size_t e = rs.extra_modello;
	struct Base { float x, z; int effetto; float altezza; }; // altezza: y della luce nel mondo (in giu')
	struct Fiamma { size_t indice; int effetto; float y; };
	std::vector<Base> basi;
	std::vector<Fiamma> fiamme;
	int quanti = leggi<int>(d, p);
	p += 4;
	if (quanti < 0 || quanti > 200000)
		return false;
	for (int i = 0; i < quanti; ++i) {
		if (p + 4 > n)
			return false;
		int tipo = leggi<int>(d, p);
		p += 4;
		size_t dim = tipo == 1 ? 248 + e : tipo == 2 ? 108 : tipo == 3 ? rs.suono : tipo == 4 ? 116 : 0;
		if (dim == 0 || p + dim > n)
			return false;
		if (tipo == 1 && (!g_punti_modello.empty() || !g_su_modelli.empty())) {
			char nome[81];
			memcpy(nome, d + p + 52 + e, 80);
			nome[80] = '\0';
			std::string chiave = minuscolo(nome);
			auto su = g_su_modelli.find(g_mappa_analisi + "|" + chiave);
			if (su == g_su_modelli.end())
				su = g_su_modelli.find(chiave);
			if (su != g_su_modelli.end()) {
				float x = leggi<float>(d, p + 212 + e), y = leggi<float>(d, p + 216 + e), z = leggi<float>(d, p + 220 + e);
				float sy = std::fabs(leggi<float>(d, p + 240 + e)); // scala y del modello
				if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::isfinite(sy))
					basi.push_back({ x, z, su->second.effetto, y - su->second.altezza * sy }); // y in giu'

			}
			auto da = g_punti_modello.equal_range(chiave);
			if (da.first != da.second) {
				float pos[3], rot[3], sc[3];
				bool ok = true;
				for (int k = 0; k < 3; ++k) {
					pos[k] = leggi<float>(d, p + 212 + e + 4 * k);
					rot[k] = leggi<float>(d, p + 224 + e + 4 * k);
					sc[k] = leggi<float>(d, p + 236 + e + 4 * k);
					ok = ok && std::isfinite(pos[k]) && std::isfinite(rot[k]) && std::isfinite(sc[k]);
				}
				// opzione 8 (luci_mappe.py, lampioni divisi in lanterne): tutto il lampione fa la luce di prima, ogni
				// lanterna la sua parte (Simone, 13/12/2026: con tre luci piene il lampione della fontana era troppo luminoso)
				int lanterne = 0;
				for (auto it = da.first; it != da.second; ++it)
					lanterne += (it->second.opzioni & 8) ? 1 : 0;
				for (auto it = da.first; ok && it != da.second; ++it) {
					float w[3];
					punto_del_modello(it->second, rot, sc, w);
					const PuntoModello& pm = it->second;
					Luce l;
					l.x = pos[0] + w[0];
					l.y = pos[1] + w[1];
					l.z = pos[2] + w[2];
					l.raggio = pm.raggio;
					l.r = pm.r;
					l.g = pm.g;
					l.b = pm.b;
					l.fuoco = (pm.opzioni & 1) ? 1.0f + static_cast<float>(luci.size() % 17) * 0.37f : 0.0f;
					l.notte = (pm.opzioni & 2) != 0;
					l.ombra = (pm.opzioni & 4) == 0;
					l.oggetto = i;
					if ((pm.opzioni & 8) && lanterne > 1)
						l.quota = 1.0f / static_cast<float>(lanterne);
					if (std::isfinite(l.x) && std::isfinite(l.y) && std::isfinite(l.z))
						luci.push_back(l);
				}
			}
		} else if (tipo == 2) {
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
			l.fuoco = -1.0f; // di Gravity: gia' nella lightmap del terreno
			if (ok && luci_bianche(g_mappa_analisi)) {
				float media = (l.r + l.g + l.b) / 3.0f;
				l.r = media * 1.05f;
				l.g = media;
				l.b = media * 0.92f;
			}
			if (ok)
				luci.push_back(l);
		} else if (tipo == 4) {
			int id = leggi<int>(d, p + 92);
			auto it = g_effetti.find(id);
			if (it != g_effetti.end()) {
				float x = leggi<float>(d, p + 80), y = leggi<float>(d, p + 84), z = leggi<float>(d, p + 88);
				if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z)) {
					fiamme.push_back({ luci.size(), id, y });
					luci.push_back(da_sorgente(it->second, x, y, z, luci.size()));
				}
			}
		}
		p += dim;
		++oggetti;
	}
	// fiamme sopra i modelli della riga S (nell'RSW modelli ed effetti possono venire in qualunque ordine: alla fine).
	// "Sopra" = stessa x e z entro un'unita' (nelle fogne di Prontera coincidono esatte, a Comodo la fiamma della
	// torcia e' a mezza unita' dal centro del treppiede)
	int spostate = 0;
	for (const Fiamma& f : fiamme)
		for (const Base& b : basi)
			if (b.effetto == f.effetto && std::fabs(luci[f.indice].x - b.x) <= 1.0f && std::fabs(luci[f.indice].z - b.z) <= 1.0f) {
				luci[f.indice].y = b.altezza;
				++spostate;
				break;
			}
	// fiamme appoggiate un po' sotto il pavimento (que_ba: 87 su 110): la loro luce finiva sotto il terreno, che la
	// copriva tutta (Simone, 10/12/2026). Si rimette alla sua altezza sopra il terreno; quelle molto piu' sotto stanno
	// dentro un muro o sotto un altro piano e restano dove sono
	const TerrenoAltezze& t = g_terreno_analisi;
	bool dipinte = g_dipinte_analisi;
	if ((!fiamme.empty() || dipinte) && g_terreno_analisi_ok) {
		// luci di Gravity nelle mappe di ombre_dipinte: spesso stanno a 10 unita' dal pavimento, sotto le ginocchia. Come
		// luce va bene (la pozza dipinta e' quella), ma l'ombra di un personaggio da li' e' lunghissima e, camminando,
		// cresceva e calava di continuo (Simone, 12/12/2026, piramide). L'ombra parte almeno OMBRA_GRAVITA_ALTA sopra il
		// terreno sotto la luce: ombre corte e ferme, nella direzione giusta
		const float OMBRA_GRAVITA_ALTA = 70.0f; // 90: ombre minuscole (Simone, 12/12/2026)
		for (Luce& l : luci) {
			if (!dipinte || l.fuoco >= 0.0f)
				continue;
			int i = static_cast<int>(std::floor(l.x / t.zoom + t.w * 0.5f)), j = static_cast<int>(std::floor(l.z / t.zoom + t.h * 0.5f));
			if (i < 0 || j < 0 || i >= t.w || j >= t.h)
				continue;
			float suolo = t.alto[static_cast<size_t>(j) * t.w + i];
			if (std::isfinite(suolo) && l.y > suolo - OMBRA_GRAVITA_ALTA)
				l.ombra_y = suolo - OMBRA_GRAVITA_ALTA;
		}
		int alzate = 0;
		for (const Fiamma& f : fiamme) {
			Luce& l = luci[f.indice];
			int i = static_cast<int>(std::floor(l.x / t.zoom + t.w * 0.5f)), j = static_cast<int>(std::floor(l.z / t.zoom + t.h * 0.5f));
			if (i < 0 || j < 0 || i >= t.w || j >= t.h)
				continue;
			float suolo = t.alto[static_cast<size_t>(j) * t.w + i];
			if (std::isfinite(suolo) && l.y > suolo && l.y - suolo <= 12.0f) { // y in giu'
				auto s = g_effetti.find(f.effetto);
				l.y = suolo - (s != g_effetti.end() ? s->second.altezza : 8.0f);
				++alzate;
			}
		}
		if (alzate)
			pnt_log("luci: %d fiamme rialzate sopra il terreno", alzate);
	}
	if (spostate)
		pnt_log("luci: %d fiamme con la luce all'altezza del loro modello (righe S)", spostate);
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

LuceMappa leggi_luce_mappa_sicuro(const uint8_t* d, size_t n)
{
	__try {
		return leggi_luce_mappa(d, n);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return LuceMappa();
	}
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

void motore_luci_avvio(bool prova, const std::string& cartella)
{
	g_prova = prova;
	carica_tabella(cartella + "projectnt_luci.txt");
	g_debug = GetPrivateProfileIntA("motore", "luci_debug", 0, (cartella + "projectnt_diagnosi.ini").c_str());
	g_diario = GetPrivateProfileIntA("motore", "luci_diario", 0, (cartella + "projectnt_diagnosi.ini").c_str());
	g_ini_diagnosi = cartella + "projectnt_diagnosi.ini";
	// scheda Graphics (13/12/2026, riordino di Simone): tutte le voci valgono solo col motore New (il titoletto del
	// gruppo lo dice, con il Classic sono spente); Shadows e Glow dipendono da Map lights
	auto voce = [](const char* gruppo, const char* chiave, const char* titolo, const char* aiuto) {
		PntVoce v;
		v.scheda = "Graphics";
		v.gruppo = gruppo;
		v.chiave = chiave;
		v.titolo = titolo;
		v.aiuto = aiuto;
		v.motore = PntMotore::Nuovo;
		v.genitore = "luci_mappa"; // con Map lights spenta sono spente, ma non rientrate
		v.rientrata = false;
		v.tipo = PntVoceTipo::Cursore;
		v.minimo = 0;
		v.massimo = 100;
		v.passo = 10;
		v.unita = "%";
		return v;
	};
	PntVoce v = voce("Lights", "luci_mappa", "Map lights",
		"Torches, braziers and lamps light up characters, monsters and buildings near them.");
	v.tipo = PntVoceTipo::Spunta;
	v.genitore = nullptr;
	v.minimo = 0;
	v.massimo = 1;
	v.passo = 1;
	v.unita = nullptr;
	v.predefinito = 1;
	pnt_voce(v);
	v = voce("Lights", "luci_forza", "Light strength",
		"How much torches, braziers and lamps light up what is near them.");
	v.minimo = 20;
	v.massimo = 400; // 09/12/2026: con la luce senza tetto si puo' andare oltre il doppio
	v.predefinito = 200; // Simone, 09/12/2026 (fogne di Prontera: 100 / 200 / 300, scelto 200)
	pnt_voce(v);
	v = voce("Lights", "luci_colore", "Light color",
		"Low: light brightens what it touches. High: it also paints it with the color of the flame.");
	v.predefinito = 30;
	pnt_voce(v);
	v = voce("Lights", "luci_sprite", "Characters in map light",
		"Characters and monsters take the light of the map: darker in dark dungeons, lit by the fires near them.");
	v.predefinito = 100;
	pnt_voce(v);
	v = voce("Lights", "luci_terreno", "Light on the ground",
		"The ground already has the map's light painted on it: a little more is enough.");
	v.predefinito = 30;
	pnt_voce(v);
	v = voce("Shadows", "luci_ombre", "Sun shadows", "Buildings and trees cast real shadows, from where the sun of the map is.");
	v.predefinito = 96; // Simone, 09/12/2026: 80, poi il 20% piu' scure (anche di giorno fuori dai dungeon)
	pnt_voce(v);
	v = voce("Shadows", "luci_ombre_fuochi", "Fire shadows",
		"Braziers, torches and street lamps cast shadows of buildings and objects around them.");
	v.predefinito = 100; // fase 4d, 09/12/2026
	pnt_voce(v);
	// lightmap del terreno di Gravity (/lightmap acceso): ombre e luce colorata "dipinte" sul terreno
	v = voce("Shadows", "luci_lm_ombre", "Painted shadows",
		"How dark the shadows painted on the ground by the map are (the sun shadows replace them).");
	v.predefinito = 0; // Simone, 09/12/2026: con le ombre del sole le ombre dipinte si sommano e scuriscono troppo
	pnt_voce(v);
	// 11/12/2026: cosa cambia lo dice QUALITA in motore_dispositivo.cpp; High = tutto come prima
	v = voce("Shadows", "luci_qualita", "Shadow quality",
		"Lower it if your PC is slow: simpler shadow edges, and fewer fires cast the shadows of characters.");
	v.tipo = PntVoceTipo::Scelta;
	v.scelte = { "Low", "Medium", "High" };
	v.unita = nullptr;
	v.massimo = 2;
	v.passo = 1;
	v.predefinito = 2;
	pnt_voce(v);
	v = voce("Glow", "luci_lampioni", "Street lamp glow", "At night the glass of street lamps lights up, with a soft halo around it.");
	v.predefinito = 100; // 13/12/2026
	pnt_voce(v);
	v = voce("Glow", "luci_aloni", "Fire halo", "The big yellow halo the map paints on the ground around braziers and torches.");
	v.predefinito = 30;
	pnt_voce(v);
	v = voce("Glow", "luci_lm_luce", "Painted glow", "The colored circles painted on the ground around the map's lights.");
	v.predefinito = 0; // Simone, 09/12/2026: i cerchi colorati non piacciono in nessun dungeon
	pnt_voce(v);
	// nebbia delle mappe di Gravity (fogparametertable): vale anche con Map lights spenta (12/12/2026)
	v = voce("Fog", "luci_nebbia", "Fog", "How thick the fog of the maps that have it is (fields, dungeons). 0: no fog.");
	v.genitore = nullptr;
	v.predefinito = 100;
	pnt_voce(v);
	if (!g_cs_pronta) {
		InitializeCriticalSection(&g_cs);
		g_cs_pronta = true;
	}
	if (prova)
		pnt_log("luci: prova A accesa (griglia del mondo e cerchi sulle luci dell'RSW)");
}

int motore_luci_mappa()
{
	return g_mappa_n;
}

int motore_nebbia()
{
	int x = pnt_impostazione("luci_nebbia");
	return x < 0 ? 0 : (x > 100 ? 100 : x);
}

int motore_alone_fuochi()
{
	int x = pnt_impostazione("luci_aloni");
	return x < 0 ? 0 : (x > 100 ? 100 : x);
}

int motore_luci_diario_livello()
{
	return g_diario;
}

bool motore_luci_diario()
{
	return g_diario != 0;
}

bool motore_luci_debug()
{
	return g_debug != 0;
}

bool motore_luci_attive()
{
	return g_prova || pnt_impostazione("luci_mappa") != 0;
}

bool motore_luci_servono()
{
	return motore_luci_attive() || g_notte || g_notte_val > 0.0f;
}

bool motore_notte(bool notte)
{
	static int volte = 0;
	if (volte < 20) {
		++volte;
		pnt_log("luci: il server manda %s", notte ? "la notte" : "il giorno");
	}
	g_notte = notte;
	return motore_d3d11_acceso();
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
	const char* breve = strrchr(nome, '\\');
	breve = breve ? breve + 1 : nome;
	std::string chiave = minuscolo(std::string(breve, strlen(breve) - 4));
	g_mappa_analisi = chiave;
	g_terreno_analisi_ok = terreno_altezze_da_rsw(static_cast<const uint8_t*>(dati), n, g_terreno_analisi);
	g_dipinte_analisi = ombre_dipinte(chiave, g_terreno_analisi, g_terreno_analisi_ok);
	pnt_log("luci: %s, terreno in ombra nella lightmap %.1f%%%s", chiave.c_str(), g_terreno_analisi.ombra * 100.0f,
		g_dipinte_analisi ? ": ombre dipinte (torna il sole)" : "");
	bool ok = analizza_sicuro(static_cast<const uint8_t*>(dati), n, luci, oggetti);
	auto mano = g_a_mano.equal_range(chiave);
	for (auto it = mano.first; it != mano.second; ++it) {
		Luce x = it->second;
		if (x.fuoco > 0)
			x.fuoco = 1.0f + static_cast<float>(luci.size() % 17) * 0.37f;
		luci.push_back(x);
	}
	LuceMappa lm = leggi_luce_mappa_sicuro(static_cast<const uint8_t*>(dati), n);
	lm.chiuso = al_chiuso(chiave);
	lm.dipinte = g_dipinte_analisi;
	lm.notte = notte_di_gravity(chiave);
	// al chiuso i lampioni sono sempre accesi: la notte li' non arriva (ra_san05, Simone, 10/12/2026). Juperos e' una
	// citta' in rovina: lampioni spenti
	if (lm.chiuso && chiave.find("jupe") == std::string::npos)
		for (Luce& l : luci)
			l.notte = false;
	EnterCriticalSection(&g_cs);
	g_luce_mappa = lm;
	g_luci.swap(luci);
	strncpy_s(g_mappa, breve, _TRUNCATE);
	++g_mappa_n;
	int mappa_n = g_mappa_n;
	LeaveCriticalSection(&g_cs);
	motore::motore_ombre_rsw(dati, n, mappa_n); // fase 4c: modelli della mappa per le ombre del sole
	g_log_pos = true;
	if (ok) {
		pnt_log("luci: %s, %d oggetti, %u luci (fuochi compresi); sole %d/%d, diffusa %.2f %.2f %.2f, ambiente %.2f %.2f %.2f",
			breve, oggetti, static_cast<unsigned>(g_luci.size()), lm.lon, lm.lat, lm.diff[0], lm.diff[1], lm.diff[2],
			lm.amb[0], lm.amb[1], lm.amb[2]);
		for (size_t i = 0; i < g_luci.size() && i < 3; ++i)
			pnt_log("luci:   (%.1f, %.1f, %.1f) raggio %.0f colore %.2f %.2f %.2f", g_luci[i].x, g_luci[i].y, g_luci[i].z,
				g_luci[i].raggio, g_luci[i].r, g_luci[i].g, g_luci[i].b);
	} else
		pnt_log("luci: %s non letto", breve);
}

namespace motore {
bool g_luci_senza_ombra[MAX_LUCI] = {};
bool g_ombre_gravita = false;
float g_luci_ombra_y[MAX_LUCI] = {};
int g_luci_oggetto[MAX_LUCI] = {};
bool g_luci_area[MAX_LUCI] = {};
bool g_luci_mobile[MAX_LUCI] = {};

// --- Vetri dei lampioni (13/12/2026) --------------------------------------------------------------------------------
// Il disegno deve sapere quale texture e' il vetro di un lampione (motore_shader.hlsl, vetro_acceso): il palo e la
// traversa di Prontera sono chiari quanto il vetro e stanno a pochi passi, la sola distanza non basta. Gestore delle
// texture del client (0xee5d28, vedi celle.cpp): std::map nome -> CTexture (GetTexture 0x4eb3e0: testa in [gestore],
// nodo [+0] sinistra, [+4] padre, [+8] destra, [+0xd] foglia finta, [+0x14] CTexture). CTexture (ctor 0x4cdaa0):
// [+0xc] la superficie DirectDraw (quella che arriva a SetTexture), [+0x20] il nome (char[], come in data\texture\).
// Ogni secondo si guarda l'albero: le texture si caricano quando servono.
std::set<const void*> g_vetri_sup;
struct TextureClient { char nome[96]; const void* sup; };
// tutte le texture caricate (nome e superficie), sotto __try: l'albero puo' cambiare mentre lo si legge
int raccogli_texture_seh(TextureClient* out, int max)
{
	int n = 0;
	__try {
		uintptr_t testa = *reinterpret_cast<const uintptr_t*>(0xee5d28);
		if (testa < 0x10000)
			return 0;
		// visita senza pila: dal piu' piccolo, poi il successivo (destra -> tutto a sinistra, se no su finche' si
		// arriva da sinistra)
		auto foglia = [](uintptr_t x) { return *reinterpret_cast<const uint8_t*>(x + 0xd) != 0; };
		uintptr_t x = *reinterpret_cast<const uintptr_t*>(testa); // [testa + 0] = il piu' piccolo
		for (int passi = 0; passi < 200000 && n < max && x >= 0x10000 && x != testa && !foglia(x); ++passi) {
			uintptr_t tex = *reinterpret_cast<const uintptr_t*>(x + 0x14);
			if (tex >= 0x10000) {
				const char* nome = reinterpret_cast<const char*>(tex + 0x20);
				size_t l = strnlen(nome, sizeof(out[n].nome) - 1);
				memcpy(out[n].nome, nome, l);
				out[n].nome[l] = '\0';
				out[n].sup = *reinterpret_cast<const void* const*>(tex + 0xc);
				++n;
			}
			uintptr_t d = *reinterpret_cast<const uintptr_t*>(x + 8);
			if (!foglia(d)) {
				x = d;
				for (int i = 0; i < 64; ++i) {
					uintptr_t sx = *reinterpret_cast<const uintptr_t*>(x);
					if (foglia(sx)) break;
					x = sx;
				}
			} else {
				uintptr_t p = *reinterpret_cast<const uintptr_t*>(x + 4);
				for (int i = 0; i < 64 && !foglia(p) && x == *reinterpret_cast<const uintptr_t*>(p + 8); ++i) {
					x = p;
					p = *reinterpret_cast<const uintptr_t*>(x + 4);
				}
				x = p;
			}
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
	return n;
}
unsigned texture_client_quante_seh()
{
	__try {
		return *reinterpret_cast<const unsigned*>(0xee5d28 + 4);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}
void aggiorna_vetri()
{
	static DWORD ultimo = 0;
	if (g_vetri_nomi.empty() || GetTickCount() - ultimo < 1000)
		return;
	ultimo = GetTickCount();
	// solo quando il client ha caricato o tolto texture ([gestore + 4] = quante), o ogni 10 s: l'albero ha migliaia di voci
	static unsigned quante_prima = ~0u;
	static DWORD giro = 0;
	unsigned quante = texture_client_quante_seh();
	if (quante == quante_prima && GetTickCount() - giro < 10000)
		return;
	quante_prima = quante;
	giro = GetTickCount();
	static std::vector<TextureClient> tutte(20000);
	int n = raccogli_texture_seh(tutte.data(), static_cast<int>(tutte.size()));
	std::set<const void*> nuove;
	const std::string dt = "data\\texture\\";
	for (int i = 0; i < n; ++i) {
		std::string k = minuscolo(tutte[i].nome);
		if (k.compare(0, dt.size(), dt) == 0)
			k.erase(0, dt.size());
		if (tutte[i].sup != nullptr && g_vetri_nomi.count(k))
			nuove.insert(tutte[i].sup);
	}
	if (nuove != g_vetri_sup) {
		g_vetri_sup.swap(nuove);
		pnt_log("luci: %u texture di vetri dei lampioni caricate (su %d texture del client)",
			static_cast<unsigned>(g_vetri_sup.size()), n);
	}
}
bool motore_vetro(const void* superficie)
{
	return superficie != nullptr && g_vetri_sup.count(superficie) != 0;
}

// Una volta per fotogramma (Dispositivo::BeginScene): telecamera e luci vicine per lo shader. false = niente mondo
// Ombre del sole (fase 4): proiezione ortografica dal sole, centrata sul punto guardato dalla telecamera, larga
// quanto il terreno visibile (2 * meta'). La direzione viene da longitudine e latitudine dell'RSW (lat = angolo dalla
// verticale, come roBrowser); [motore] sole_giro (0-7, solo prove) la gira di 90 gradi alla volta e la specchia.
const int OMBRE_LATO = 2048; // texel della mappa delle ombre (motore_dispositivo.cpp)
void sole_mondo(Mondo& m, const char* vista, float notte)
{
	memset(m.sole, 0, sizeof(m.sole));
	float forza = pnt_impostazione("luci_ombre") / 100.0f * (1.0f - notte);
	if (forza <= 0.0f || !g_luce_mappa.valida || (g_luce_mappa.chiuso && !g_luce_mappa.dipinte) ||
		g_luce_mappa.notte)
		return;
	static DWORD letto = 0;
	static int giro = 0;
	if (GetTickCount() - letto > 2000 && !g_ini_diagnosi.empty()) {
		letto = GetTickCount();
		giro = GetPrivateProfileIntA("motore", "sole_giro", 0, g_ini_diagnosi.c_str()) & 7;
	}
	const float PI = 3.14159265f;
	// + 180 gradi: verificato da Simone a Prontera il 09/12/2026 (ombre come quelle dipinte da Gravity)
	float lon = g_luce_mappa.lon * PI / 180.0f + PI + (giro & 3) * PI * 0.5f;
	float lat = g_luce_mappa.lat * PI / 180.0f;
	if (lat < 0.05f) lat = 0.05f;
	if (lat > 1.4f) lat = 1.4f; // sole troppo basso: ombre infinite
	float L[3] = { cosf(lon) * sinf(lat), -cosf(lat), sinf(lon) * sinf(lat) };
	if (giro & 4) L[0] = -L[0];
	// forza: dove la mappa ha poca luce diretta (diffusa) rispetto all'ambiente le ombre sono piu' leggere
	float diff = (g_luce_mappa.diff[0] + g_luce_mappa.diff[1] + g_luce_mappa.diff[2]) / 3.0f;
	float amb = (g_luce_mappa.amb[0] + g_luce_mappa.amb[1] + g_luce_mappa.amb[2]) / 3.0f;
	if (diff + amb <= 0.01f)
		return;
	forza *= diff / (diff + amb);
	// telecamera e punto guardato
	const float* g = reinterpret_cast<const float*>(vista + 0x20);
	float cam[3];
	for (int k = 0; k < 3; ++k)
		cam[k] = -(m.trasl[0] * m.inv[0][k] + m.trasl[1] * m.inv[1][k] + m.trasl[2] * m.inv[2][k]);
	float dist = sqrtf((cam[0] - g[0]) * (cam[0] - g[0]) + (cam[1] - g[1]) * (cam[1] - g[1]) + (cam[2] - g[2]) * (cam[2] - g[2]));
	// meta' larghezza: il punto del terreno (piano del punto guardato) piu' lontano fra gli angoli dello schermo
	float meta = 0.0f;
	for (int a = 0; a < 4; ++a) {
		float sx = (a & 1) ? 1.0f : -1.0f, sy = (a & 2) ? 1.0f : -1.0f;
		float c[3] = { sx * m.proiez[2] / m.proiez[0], sy * m.proiez[3] / m.proiez[1], 1.0f };
		float A[3];
		for (int k = 0; k < 3; ++k)
			A[k] = c[0] * m.inv[0][k] + c[1] * m.inv[1][k] + c[2] * m.inv[2][k];
		float t = A[1] != 0.0f ? (g[1] - cam[1]) / A[1] : -1.0f;
		float d;
		if (t <= 0.0f || t > dist * 4.0f)
			d = dist * 3.0f;
		else {
			float px = cam[0] + A[0] * t - g[0], pz = cam[2] + A[2] * t - g[2];
			d = sqrtf(px * px + pz * pz);
		}
		meta = (std::max)(meta, d);
	}
	meta = ceilf((meta + 40.0f) / 32.0f) * 32.0f; // a gradini: con la telecamera che gira la mappa non trema
	// assi: U orizzontale perpendicolare al sole, V = L x U
	float U[3] = { -L[2], 0.0f, L[0] };
	float lu = sqrtf(U[0] * U[0] + U[2] * U[2]);
	if (lu < 1e-4f) { U[0] = 1; U[2] = 0; lu = 1; }
	U[0] /= lu; U[2] /= lu;
	float V[3] = { L[1] * U[2] - L[2] * U[1], L[2] * U[0] - L[0] * U[2], L[0] * U[1] - L[1] * U[0] };
	float texel = 2.0f * meta / OMBRE_LATO;
	// centro agganciato ai texel: muovendosi le ombre non tremolano
	float cu = floorf((g[0] * U[0] + g[1] * U[1] + g[2] * U[2]) / texel) * texel;
	float cv = floorf((g[0] * V[0] + g[1] * V[1] + g[2] * V[2]) / texel) * texel;
	float cl = g[0] * L[0] + g[1] * L[1] + g[2] * L[2];
	const float PROF = 2000.0f; // +-2000 unita' lungo il sole
	for (int k = 0; k < 3; ++k) {
		m.sole[0][k] = U[k] / (2.0f * meta);
		m.sole[1][k] = -V[k] / (2.0f * meta);
		m.sole[2][k] = -L[k] / (2.0f * PROF);
		m.sole[4][k] = L[k];
	}
	m.sole[0][3] = 0.5f - cu / (2.0f * meta);
	m.sole[1][3] = 0.5f + cv / (2.0f * meta);
	m.sole[2][3] = 0.5f + cl / (2.0f * PROF);
	m.sole[3][0] = forza;
	m.sole[4][3] = pnt_impostazione("luci_qualita") <= 0 ? 1.0f : 0.0f; // Low: bordi netti (un campione)
	m.sole[3][1] = texel * 1.5f; // spostamento lungo la normale contro l'"acne" delle ombre
	m.sole[3][2] = 1.0f / OMBRE_LATO;
	m.sole[3][3] = 0.0f; // la mette a 1 il motore quando ha disegnato la mappa
}

// Luci delle aree a terra (12/12/2026, fase 6): Fire Wall, Fire Pillar, Volcano, Sanctuary, Magnus Exorcismus, Warp
// Portal... Le aree sono CSkill nella lista del CWorld (+0x20), con la posizione a +0x10 come gli attori e l'id a +0x3f8;
// il tipo (UNT_*) lo dice il pacchetto 0x9ca (effetti_opacita.cpp). Celle vicine dello stesso tipo (una Sanctuary sono
// 25 celle) fanno una luce sola, al centro, piu' larga. Luci piccole: illuminano sempre e fanno solo l'ombra di
// personaggi e mostri. Entrano ed escono piano come le altre (peso); sparite, si tolgono quando il peso e' a 0.
const uint32_t SPIRITO = 0x10000; // tipi delle luci degli spiriti (non UNT_*)
struct TipoArea { uint32_t tipo; float r, g, b, raggio, alto; bool tremola; };
const TipoArea TIPI_AREA[] = {
	{ 0x7e, 0.60f, 0.40f, 0.50f, 30, 10, false },  // Safety Wall
	{ 0x85, 0.35f, 0.42f, 0.40f, 40, 10, false },  // Pneuma (tenue)
	{ 0x7f, 1.00f, 0.50f, 0.20f, 55, 15, true },   // Fire Wall
	{ 0x81, 0.40f, 0.60f, 1.00f, 45, 10, false },  // Warp Portal
	{ 0x83, 0.75f, 0.69f, 0.49f, 60, 15, false },  // Sanctuary (Simone, 12/12/2026: un po' meno forte)
	{ 0x84, 0.85f, 0.88f, 1.00f, 65, 10, false },  // Magnus Exorcismus
	{ 0x88, 1.00f, 0.45f, 0.15f, 45, 10, true },   // Fire Pillar (esploso)
	{ 0x9a, 1.00f, 0.35f, 0.10f, 70, 10, true },   // Volcano
	{ 0x9b, 0.25f, 0.45f, 1.00f, 60, 10, false },  // Deluge
	{ 0x9c, 0.26f, 0.64f, 0.30f, 60, 10, false },  // Violent Gale (Simone, 12/12/2026: un po' meno forte)
	{ 0xb1, 1.00f, 0.50f, 0.20f, 45, 15, true },   // Demonstration
	{ 0xb3, 0.75f, 0.69f, 0.49f, 70, 15, false },  // Gospel (Simone, 12/12/2026: un po' meno forte)
	{ 0xb4, 1.00f, 0.95f, 0.80f, 60, 15, false },  // Basilica
	// niente Gravitation Field (0xb8): e' gravita', non luce (Simone, 12/12/2026)
	// effetti delle skill (luci_effetto): PNT_LUCE_SKILL | id della skill. Tolte (Simone, 12/12/2026): Storm Gust,
	// Ice Wall, Heaven's Drive, Cold Bolt, Magnum Break, Fire Ball (animazione troppo breve); il ghiaccio
	// del Ninja (Hyousyouraku) per coerenza
	{ PNT_LUCE_SKILL | 19, 1.00f, 0.50f, 0.20f, 45, 20, true },   // Fire Bolt
	{ PNT_LUCE_SKILL | 20, 0.75f, 0.75f, 1.00f, 45, 25, false },  // Lightning Bolt
	{ PNT_LUCE_SKILL | 21, 0.48f, 0.48f, 0.65f, 70, 20, false },  // Thunderstorm (Simone: meno forte)
	{ PNT_LUCE_SKILL | 81, 1.00f, 0.50f, 0.20f, 60, 10, true },   // Sightrasher
	{ PNT_LUCE_SKILL | 83, 0.70f, 0.32f, 0.10f, 85, 20, true },   // Meteor Storm (Simone: meno forte)
	{ PNT_LUCE_SKILL | 84, 0.65f, 0.70f, 1.00f, 50, 20, false },  // Jupitel Thunder
	{ PNT_LUCE_SKILL | 85, 0.49f, 0.46f, 0.70f, 90, 25, false },  // Lord of Vermilion (Simone: meno forte)
	{ PNT_LUCE_SKILL | 156, 1.00f, 0.95f, 0.80f, 45, 20, false }, // Holy Light
	{ PNT_LUCE_SKILL | 254, 0.50f, 0.43f, 0.30f, 65, 15, false }, // Grand Cross (Simone: meno forte, due volte)
	{ PNT_LUCE_SKILL | 536, 1.00f, 0.50f, 0.20f, 65, 15, true },  // Exploding Dragon (Ninja, NJ_BAKUENRYU)
	{ PNT_LUCE_SKILL | 541, 0.75f, 0.75f, 1.00f, 65, 20, false }, // Lightning Jolt (Ninja, NJ_RAIGEKISAI)
	// spiriti che girano intorno al personaggio (SPIRITO | effetto del client): la luce sta sullo spirito
	{ SPIRITO | 22, 1.00f, 0.55f, 0.20f, 50, 0, false }, // Sight (fissa: niente tremolio sulla luce che gira)
	{ SPIRITO | 33, 0.55f, 0.70f, 1.00f, 45, 0, false }, // Ruwach
};
const TipoArea* tipo_area(uint32_t t)
{
	for (const TipoArea& a : TIPI_AREA)
		if (a.tipo == t)
			return &a;
	return nullptr;
}

struct CellaArea { uint32_t tipo; float x, y, z; };
// Spiriti visti (pnt_spirito, dal disegno del client): uno per personaggio e tipo. I pezzi di un fotogramma si
// sommano (sx, sy, sz, n) e luci_aree ne fa la media; la luce va verso quel punto in SPIRITO_SEGUE s (quando il
// client passa all'animazione nuova lo spirito cambia posto: la luce scivola invece di saltare). Resta
// SPIRITO_VIVO ms dopo l'ultimo pezzo visto, poi si spegne.
struct SpiritoVisto {
	uint32_t tipo; const void* attore;
	float x, y, z;       // dove sta lo spirito (seguito piano)
	float px, pz;        // piedi del personaggio
	float cx, cz;        // centro del giro rispetto ai piedi (media lenta: il giro non e' centrato sui piedi)
	double sx, sy, sz; int n; // pezzi di questo fotogramma
	bool pronto; ULONGLONG visto, mosso;
};
std::vector<SpiritoVisto> g_spiriti_visti;
const ULONGLONG SPIRITO_VIVO = 300;
const float SPIRITO_SEGUE = 0.06f;
// la luce sta SPIRITO_DENTRO unita' (1 cella = 5) piu' vicina al centro del giro dello spirito (Simone, 12/12/2026:
// sullo spirito esatto non era bella). Il centro e' la media della posizione dello spirito rispetto ai piedi negli
// ultimi ~SPIRITO_CENTRO s: Sight e Ruwach girano ~10 unita' davanti al personaggio, e tirando la luce verso i piedi
// si fermava per un attimo a ogni giro, dove lo spirito passa vicino ai piedi (prova di Simone, 12/12/2026)
const float SPIRITO_DENTRO = 5.0f;
const float SPIRITO_CENTRO = 1.0f;
// Effetti delle skill con luce visti (luci_effetto, dal disegno del client): restano EFFETTO_VIVO ms dopo l'ultimo
// disegno. In luci_aree quelli della stessa skill vicini (EFFETTO_INSIEME) fanno una luce sola (10 Fire Bolt sullo
// stesso mostro, le meteore di Meteor Storm vicine): niente lampeggi fra un effetto e l'altro.
struct EffettoLuce { uint32_t tipo; const void* eff; float x, y, z; ULONGLONG visto; };
std::vector<EffettoLuce> g_effetti_luce;
const ULONGLONG EFFETTO_VIVO = 250;
const float EFFETTO_INSIEME = 40.0f;

// celle delle aree luminose nel mondo (sotto __try: la lista puo' cambiare mentre la si legge)
int leggi_aree_seh(const char* gioco, CellaArea* out, int max)
{
	int n = 0;
	__try {
		uintptr_t mondo = *reinterpret_cast<const uintptr_t*>(gioco + 0xcc);
		if (mondo < 0x10000 || *reinterpret_cast<const uint32_t*>(mondo) != 0xd29a04) // CWorld
			return 0;
		uintptr_t testa = *reinterpret_cast<const uintptr_t*>(mondo + 0x20);
		if (testa < 0x10000)
			return 0;
		uintptr_t nodo = *reinterpret_cast<const uintptr_t*>(testa);
		for (int i = 0; i < 2000 && nodo != testa && nodo >= 0x10000 && n < max; ++i) {
			uintptr_t a = *reinterpret_cast<const uintptr_t*>(nodo + 8);
			nodo = *reinterpret_cast<const uintptr_t*>(nodo);
			if (a < 0x10000)
				continue;
			if (*reinterpret_cast<const uint32_t*>(a) != 0xd3df50) // CSkill
				continue;
			uint32_t t = pnt_unita_tipo(*reinterpret_cast<const uint32_t*>(a + 0x3f8));
			if (!tipo_area(t))
				continue;
			const float* f = reinterpret_cast<const float*>(a + 0x10);
			if (!(std::isfinite(f[0]) && std::isfinite(f[1]) && std::isfinite(f[2])) || std::fabs(f[0]) > 1e5f || std::fabs(f[2]) > 1e5f)
				continue;
			out[n++] = { t, f[0], f[1], f[2] };
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
	return n;
}

// da chiamare dentro g_cs, prima di scegliere le luci vicine
void luci_aree(const char* gioco)
{
	static CellaArea celle[600];
	int n = leggi_aree_seh(gioco, celle, 600);
	// gruppi: celle dello stesso tipo a meno di 35 unita' (3 celle) da una cella del gruppo
	struct Gruppo { uint32_t tipo; float sx, sy, sz; int quante; float x0, x1, z0, z1; };
	static std::vector<Gruppo> gruppi;
	gruppi.clear();
	static std::vector<int> di;
	di.assign(n, -1);
	for (int i = 0; i < n; ++i) {
		if (di[i] >= 0)
			continue;
		di[i] = static_cast<int>(gruppi.size());
		gruppi.push_back({ celle[i].tipo, 0, 0, 0, 0, 1e9f, -1e9f, 1e9f, -1e9f });
		// riempimento: le celle vicine a una cella del gruppo entrano nel gruppo
		static std::vector<int> coda;
		coda.assign(1, i);
		const int gi = di[i];
		for (size_t k = 0; k < coda.size(); ++k) {
			const CellaArea& c = celle[coda[k]];
			for (int h = 0; h < n; ++h)
				if (di[h] < 0 && celle[h].tipo == c.tipo && std::fabs(celle[h].x - c.x) < 35.0f &&
					std::fabs(celle[h].z - c.z) < 35.0f) {
					di[h] = gi;
					coda.push_back(h);
				}
		}
	}
	// gli spiriti: un gruppo ciascuno, alla loro altezza
	{
		ULONGLONG ora = GetTickCount64();
		g_spiriti_visti.erase(std::remove_if(g_spiriti_visti.begin(), g_spiriti_visti.end(),
			[ora](const SpiritoVisto& s) { return ora - s.visto > SPIRITO_VIVO; }), g_spiriti_visti.end());
		for (SpiritoVisto& s : g_spiriti_visti) {
			if (s.n > 0) {
				float tx = static_cast<float>(s.sx / s.n), ty = static_cast<float>(s.sy / s.n),
				      tz = static_cast<float>(s.sz / s.n);
				float k = s.pronto ? 1.0f - std::exp(-static_cast<float>(ora - s.mosso) / 1000.0f / SPIRITO_SEGUE) : 1.0f;
				s.x += (tx - s.x) * k;
				s.y += (ty - s.y) * k;
				s.z += (tz - s.z) * k;
				float kc = s.pronto ? 1.0f - std::exp(-static_cast<float>(ora - s.mosso) / 1000.0f / SPIRITO_CENTRO) : 0.0f;
				s.cx += (tx - s.px - s.cx) * kc;
				s.cz += (tz - s.pz - s.cz) * kc;
				s.pronto = true;
				s.sx = s.sy = s.sz = 0;
				s.n = 0;
			}
			s.mosso = ora;
		}
	}
	for (int i = 0; i < n; ++i) {
		Gruppo& g = gruppi[di[i]];
		g.sx += celle[i].x; g.sy += celle[i].y; g.sz += celle[i].z; ++g.quante;
		g.x0 = (std::min)(g.x0, celle[i].x); g.x1 = (std::max)(g.x1, celle[i].x);
		g.z0 = (std::min)(g.z0, celle[i].z); g.z1 = (std::max)(g.z1, celle[i].z);
	}
	{
		ULONGLONG ora = GetTickCount64();
		g_effetti_luce.erase(std::remove_if(g_effetti_luce.begin(), g_effetti_luce.end(),
			[ora](const EffettoLuce& e) { return ora - e.visto > EFFETTO_VIVO; }), g_effetti_luce.end());
		size_t primo = gruppi.size();
		for (const EffettoLuce& e : g_effetti_luce) {
			Gruppo* g = nullptr;
			for (size_t k = primo; k < gruppi.size() && !g; ++k)
				if (gruppi[k].tipo == e.tipo && std::fabs(gruppi[k].sx / gruppi[k].quante - e.x) < EFFETTO_INSIEME &&
				    std::fabs(gruppi[k].sz / gruppi[k].quante - e.z) < EFFETTO_INSIEME)
					g = &gruppi[k];
			if (!g) {
				gruppi.push_back({ e.tipo, 0, 0, 0, 0, e.x, e.x, e.z, e.z });
				g = &gruppi.back();
			}
			g->sx += e.x; g->sy += e.y; g->sz += e.z; ++g->quante;
			g->x0 = (std::min)(g->x0, e.x); g->x1 = (std::max)(g->x1, e.x);
			g->z0 = (std::min)(g->z0, e.z); g->z1 = (std::max)(g->z1, e.z);
		}
	}
	for (const SpiritoVisto& s : g_spiriti_visti)
		if (s.pronto) {
			float ox = s.px + s.cx, oz = s.pz + s.cz; // centro del giro
			float dx = s.x - ox, dz = s.z - oz, d = std::sqrt(dx * dx + dz * dz);
			float k = d > SPIRITO_DENTRO ? (d - SPIRITO_DENTRO) / d : 0.0f;
			float x = ox + dx * k, z = oz + dz * k;
			gruppi.push_back({ s.tipo, x, s.y, z, 1, x, x, z, z });
		}
	// ogni gruppo prende la luce dello stesso tipo piu' vicina dell'ultimo fotogramma (cosi' il peso continua)
	for (Luce& l : g_luci)
		if (l.unita)
			l.scelta = false; // qui: "ancora in vita"
	for (const Gruppo& g : gruppi) {
		const TipoArea* t = tipo_area(g.tipo);
		float x = g.sx / g.quante, y = g.sy / g.quante, z = g.sz / g.quante;
		float largo = 0.5f * (std::max)(g.x1 - g.x0, g.z1 - g.z0);
		Luce* vecchia = nullptr;
		float meglio = 40.0f * 40.0f;
		for (Luce& l : g_luci)
			if (l.unita == g.tipo && !l.scelta) {
				float d = (l.x - x) * (l.x - x) + (l.z - z) * (l.z - z);
				if (d < meglio) { meglio = d; vecchia = &l; }
			}
		if (!vecchia) {
			Luce l;
			l.unita = g.tipo;
			l.fuoco = t->tremola ? 1.0f + static_cast<float>(g_luci.size() % 17) * 0.37f : 0.0f;
			l.ombra = false;
			l.peso = 0.0f;
			g_luci.push_back(l);
			vecchia = &g_luci.back();
		}
		vecchia->x = x;
		vecchia->y = y - t->alto; // y in giu'
		vecchia->z = z;
		vecchia->raggio = t->raggio + largo;
		vecchia->r = t->r; vecchia->g = t->g; vecchia->b = t->b;
		vecchia->scelta = true;
	}
	// sparite: si spengono piano (unita = UNT | 0x80000000) e si tolgono a peso 0
	for (Luce& l : g_luci)
		if (l.unita && !l.scelta)
			l.unita |= 0x80000000u;
	g_luci.erase(std::remove_if(g_luci.begin(), g_luci.end(),
		[](const Luce& l) { return (l.unita & 0x80000000u) && l.peso <= 0.0f; }), g_luci.end());
	static int log_volte = 0;
	if (n && log_volte < 5) {
		++log_volte;
		pnt_log("luci: aree a terra luminose: %d celle, %u gruppi (prima: tipo %02X a %.1f %.1f %.1f)", n,
			static_cast<unsigned>(gruppi.size()), celle[0].tipo, celle[0].x, celle[0].y, celle[0].z);
	}
}

// pnt_luce_effetto (motore_dispositivo.cpp): un effetto di una skill con luce disegnato in questo fotogramma
void luci_effetto(uint16_t skill, const void* eff, const float* pos)
{
	if (!g_cs_pronta || !std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2]) ||
	    std::fabs(pos[0]) > 1e5f || std::fabs(pos[2]) > 1e5f)
		return;
	uint32_t tipo = PNT_LUCE_SKILL | skill;
	EnterCriticalSection(&g_cs);
	EffettoLuce* e = nullptr;
	for (EffettoLuce& v : g_effetti_luce)
		if (v.eff == eff) {
			e = &v;
			break;
		}
	if (!e && g_effetti_luce.size() < 200) {
		g_effetti_luce.push_back({});
		e = &g_effetti_luce.back();
	}
	if (e)
		*e = { tipo, eff, pos[0], pos[1], pos[2], GetTickCount64() };
	LeaveCriticalSection(&g_cs);
}

// pnt_spirito (motore_dispositivo.cpp): un pezzo dello spirito di quel personaggio, sommato a quelli del fotogramma
void luci_spirito(int effetto, const void* attore, const float* piedi, const float* w)
{
	if (!g_cs_pronta)
		return;
	uint32_t tipo = SPIRITO | static_cast<uint32_t>(effetto);
	EnterCriticalSection(&g_cs);
	SpiritoVisto* s = nullptr;
	for (SpiritoVisto& v : g_spiriti_visti)
		if (v.tipo == tipo && v.attore == attore) {
			s = &v;
			break;
		}
	if (!s && g_spiriti_visti.size() < 64) {
		g_spiriti_visti.push_back({});
		s = &g_spiriti_visti.back();
		s->tipo = tipo;
		s->attore = attore;
		s->mosso = GetTickCount64();
	}
	if (s) {
		s->sx += w[0];
		s->sy += w[1];
		s->sz += w[2];
		++s->n;
		s->px = piedi[0];
		s->pz = piedi[2];

		s->visto = GetTickCount64();
	}
	LeaveCriticalSection(&g_cs);
}

bool luci_mondo(Mondo& m)
{
	memset(&m, 0, sizeof(m));
	float notte = notte_valore();
	if (!motore_luci_servono() || *reinterpret_cast<int*>(MODALITA + 0x58) != 1)
		return false;
	bool accese = motore_luci_attive(); // spente: solo la notte, senza luci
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
	if (accese)
		luci_aree(gioco);
	static std::vector<std::pair<float, const Luce*>> vicine;
	vicine.clear();
	const float limite = g_prova ? 1e30f : (DISTANZA_MAX + 100.0f) * (DISTANZA_MAX + 100.0f);
	for (const Luce& l : g_luci) {
		if (!accese || (l.notte && notte <= 0.0f && !g_luce_mappa.notte) || (l.unita & 0x80000000u)) // area sparita: si spegne
			continue;
		float d2 = (l.x - gx) * (l.x - gx) + (l.z - gz) * (l.z - gz);
		if (d2 < limite)
			vicine.push_back({ d2, &l });
	}
	size_t n = (std::min)(vicine.size(), static_cast<size_t>(g_prova ? MAX_LUCI : LUCI_SHADER));
	std::partial_sort(vicine.begin(), vicine.begin() + n, vicine.end(),
		[](const auto& a, const auto& b) { return a.first < b.first; });
	// pesi: le scelte salgono verso 1, le altre scendono verso 0; appena caricata la mappa le scelte sono gia' accese
	{
		static ULONGLONG prima = 0;
		static LONG mappa_vista = -1;
		ULONGLONG adesso = GetTickCount64();
		float dt = prima ? (std::min)(0.1f, (adesso - prima) / 1000.0f) : 0.0f;
		prima = adesso;
		bool nuova = mappa_vista != g_mappa_n;
		mappa_vista = g_mappa_n;
		for (Luce& l : g_luci)
			l.scelta = false;
		for (size_t i = 0; i < n; ++i)
			const_cast<Luce*>(vicine[i].second)->scelta = true;
		for (Luce& l : g_luci) {
			if (l.scelta)
				l.peso = nuova ? 1.0f : (std::min)(1.0f, l.peso + dt / LUCE_COMPARE);
			else
				l.peso = (std::max)(0.0f, l.peso - dt / LUCE_COMPARE);
		}
		// dopo le scelte (in ordine di distanza) quelle che si stanno spegnendo, finche' c'e' posto
		size_t tot = n;
		for (size_t i = n; i < vicine.size() && tot < MAX_LUCI; ++i)
			if (vicine[i].second->peso > 0.0f)
				std::swap(vicine[tot++], vicine[i]);
		for (const Luce& l : g_luci) // anche quelle uscite dal limite di distanza o spente
			if (!l.scelta && l.peso > 0.0f && tot < MAX_LUCI) {
				bool gia = false;
				for (size_t i = n; i < tot && !gia; ++i)
					gia = vicine[i].second == &l;
				if (!gia) {
					if (tot < vicine.size()) vicine[tot] = { 0.0f, &l }; else vicine.push_back({ 0.0f, &l });
					++tot;
				}
			}
		n = tot;
	}
	float forza_skill = forza_luci_skill(notte);
	int vetri = 0;
	for (size_t i = 0; i < n; ++i) {
		const Luce& l = *vicine[i].second;
		g_luci_senza_ombra[i] = !l.ombra || l.fuoco < 0.0f; // di Gravity: come le luci piccole (solo con g_ombre_gravita)
		g_luci_oggetto[i] = l.oggetto;
		// spiriti ed effetti delle skill si muovono o durano poco: illuminano senza ombra, senza togliere posti alle altre luci
		bool mobile = (l.unita & SPIRITO) != 0 || (l.unita & PNT_LUCE_SKILL) != 0;
		g_luci_area[i] = l.unita != 0 && !mobile;
		g_luci_mobile[i] = mobile;
		g_luci_ombra_y[i] = l.ombra_y;
		m.luci_pos[i][0] = l.x;
		m.luci_pos[i][1] = l.y;
		m.luci_pos[i][2] = l.z;
		m.luci_pos[i][3] = l.raggio;
		// i lampioni si accendono e si spengono con la notte (sempre accesi nelle mappe notturne di Gravity)
		float k = (l.notte && !g_luce_mappa.notte ? notte : 1.0f) * l.peso;
		if (l.unita != 0) // skill (aree, effetti, spiriti): piu' tenui dove la scena e' gia' luminosa
			k *= forza_skill;
		m.luci_col[i][0] = l.r * k * l.quota;
		m.luci_col[i][1] = l.g * k * l.quota;
		m.luci_col[i][2] = l.b * k * l.quota;
		m.luci_col[i][3] = l.fuoco;
		// lampioni accesi (Simone, 13/12/2026: "accendiamo veramente i lampioni"): il vetro e l'alone li fa la passata
		// finale (motore_shader.hlsl, vetro_acceso / alone_lampade). Le luci sono gia' in ordine di distanza: i piu' vicini
		if (l.notte && k > 0.01f && vetri < MAX_VETRI) {
			float mx = (std::max)(l.r, (std::max)(l.g, l.b));
			float s = mx > 1e-3f ? 1.0f / mx : 1.0f;
			m.vetri[vetri][0] = l.x;
			m.vetri[vetri][1] = l.y;
			m.vetri[vetri][2] = l.z;
			m.vetri[vetri][3] = k;
			m.vetri_col[vetri][0] = l.r * s;
			m.vetri_col[vetri][1] = l.g * s;
			m.vetri_col[vetri][2] = l.b * s;
			m.vetri_col[vetri][3] = l.quota; // parte dell'alone (il vetro resta pieno)
			++vetri;
		}
	}
	aggiorna_vetri();
	m.info2[0] = pnt_impostazione("luci_lampioni") > 0 ? vetri : 0;
	m.info2[1] = pnt_impostazione("luci_lampioni"); // forza in %
	m.info[0] = g_prova ? 1 : 2; // 1 = prova A (griglia), 2 = luci vere (passata finale, motore_dispositivo.cpp)
	m.info[1] = static_cast<int>(n);
	// mappe di ombre_dipinte (Simone, 12/12/2026, piramide): le luci invisibili di Gravity colorano personaggi e mostri,
	// quindi fanno anche la loro ombra (come le luci piccole: solo personaggi e mostri, i modelli li ha dipinti Gravity)
	g_ombre_gravita = g_luce_mappa.dipinte;
	m.info[2] = g_debug;
	m.regola[0] = pnt_impostazione("luci_forza") / 100.0f;
	m.regola[1] = pnt_impostazione("luci_terreno") / 100.0f;
	m.regola[2] = static_cast<float>(GetTickCount64() % 100000) / 1000.0f; // secondi, per il tremolio dei fuochi
	m.regola[3] = notte;
	m.regola2[0] = pnt_impostazione("luci_colore") / 100.0f;
	// col motore nuovo la lightmap di Gravity la gestiamo noi (voci Painted shadows / Painted glow): resta sempre accesa
	// e il comando /lightmap non la cambia (Simone, 09/12/2026). [0xe96790] = interruttore di /lightmap (letto e salvato
	// dal client con la chiave "/lightmap", 0xab8880; letto dal disegno del terreno in 0x657b4d e altri).
	{
		volatile int* lm = reinterpret_cast<volatile int*>(0xe96790);
		if (*lm == 0) {
			*lm = 1;
			static DWORD ultimo = 0;
			if (GetTickCount() - ultimo > 3000) {
				ultimo = GetTickCount();
				pnt_avviso("Lightmap: set it in Settings > Graphics (new graphics engine)", 4000);
			}
		}
	}
	m.regola2[1] = pnt_impostazione("luci_lm_ombre") / 100.0f;
	m.regola2[2] = pnt_impostazione("luci_lm_luce") / 100.0f;
	// sprite: ambiente + 60% della diffusa (una figura ritta prende il sole di sbieco), al massimo 1; colore a meta'
	// strada fra grigio e quello della mappa. Peso dalla voce "Characters in map light".
	{
		float peso = pnt_impostazione("luci_sprite") / 100.0f;
		float v[3], lum = 0;
		for (int i = 0; i < 3; ++i) {
			v[i] = g_luce_mappa.valida ? (std::min)(1.0f, g_luce_mappa.amb[i] + g_luce_mappa.diff[i] * 0.6f) : 1.0f;
			lum += v[i] / 3.0f;
		}
		for (int i = 0; i < 3; ++i)
			m.ambiente[i] = 1.0f + ((lum + v[i]) * 0.5f - 1.0f) * peso;
		m.ambiente[3] = peso;
	}
	LeaveCriticalSection(&g_cs);
	sole_mondo(m, vista, notte);
	if (g_log_pos) { // una volta per mappa: per confrontare le coordinate del personaggio con quelle delle luci
		g_log_pos = false;
		pnt_log("luci: telecamera guarda (%.1f, %.1f, %.1f), %u luci mandate allo shader", gx, guardato[1], gz,
			static_cast<unsigned>(n));
	}
	return true;
}

} // namespace motore

// effetti_opacita.cpp: la skill ha una luce sui suoi effetti (TIPI_AREA)
bool pnt_skill_luce(uint16_t skill)
{
	return skill != 0 && motore::tipo_area(PNT_LUCE_SKILL | skill) != nullptr;
}
