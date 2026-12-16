// Project NT: finestra "Project NT Settings" e registro delle voci.
// Fase 1 (06/12/2026): finestra, schede, voci Spunta/Scelta/Numero/Pulsante, salvataggio sul PC e sull'account.
// Fase 1b (06/12/2026): sezioni della colonna delle schede, ricerca, cursori a slitta, colori, sotto-voci, due caselle
// per riga, liste (Add / x / Clear all), voci del personaggio. Piano delle opzioni: tools/projectnt/client/impostazioni_piano.md.
//
// - Ogni modulo registra le sue voci con pnt_voce() (projectnt.hpp) e le legge con pnt_impostazione() / pnt_lista().
//   La finestra non sa nulla delle singole voci: per aggiungere un'opzione basta un modulo nuovo con le sue voci.
// - PC: projectnt_impostazioni.ini accanto all'eseguibile, [impostazioni] (solo i valori diversi dal predefinito;
//   liste con gli elementi separati da |). NON projectnt.ini: lo distribuisce il patcher. Personaggio: stesso file,
//   [personaggio_<char_id>] (il char_id arriva con BENVENUTO, protocollo 5).
// - Account: sul server (src/custom/projectnt_impostazioni.hpp). Voci: variabili #PNTI_<chiave> (differenza dal
//   predefinito), CZ_IMP_CHIEDI -> ZC_IMP_VALORI, CZ_IMP_SALVA. Liste: tabella pnt_impostazioni_liste,
//   CZ_IMP_LISTA_CHIEDI -> ZC_IMP_LISTA, CZ_IMP_LISTA_CAMBIA (il server rimanda sempre la lista intera). Dopo
//   BENVENUTO si chiede ogni 2 s quello che manca; finche' non arriva la voce e' spenta.
// - Si apre con @settings [scheda] (ZC_IMP_APRI) o con il tasto della scheda General (Alt+N predefinito).
// - Scheda "Test" con una voce per tipo: solo con [impostazioni] prova = 1 in projectnt_impostazioni.ini.
// - Disegno solo con tema.cpp (la grafica definitiva delle finestre nostre si fa alla fine).
#include "projectnt.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

const uint16_t CZ_IMP_CHIEDI = 11, CZ_IMP_SALVA = 12, CZ_IMP_LISTA_CHIEDI = 13, CZ_IMP_LISTA_CAMBIA = 14; // = projectnt_dll.hpp
const uint16_t ZC_IMP_VALORI = 16, ZC_IMP_APRI = 17, ZC_IMP_LISTA = 18;
const int CHIAVE_MAX = 24;
const int VALORE_MAX = 32;
const int VOCI_PER_RICHIESTA = 60;

// Schede: ordine e sezione della colonna di sinistra. Una scheda che non e' qui va in fondo, nella sezione "Other".
struct Scheda {
	const char* nome;
	const char* sezione;
};
const Scheda SCHEDE[] = {
	// riordinate il 13/12/2026 (Simone): sezioni per argomento, non per dove si salva (lo dice il titoletto del gruppo)
	{ "Gameplay", "Game" }, { "Auto Loot", "Game" }, { "Drop Beams", "Game" }, { "Market", "Game" },
	{ "Graphics", "Graphics" }, { "Skill Effects", "Graphics" }, { "World", "Graphics" }, { "Players", "Graphics" },
	{ "Monsters & Pets", "Graphics" }, { "Overlays", "Graphics" }, { "Graymap", "Graphics" },
	{ "Chat", "Social" }, { "Announcements", "Social" }, { "Ignore List", "Social" }, { "Arena", "Social" },
	{ "Sound", "System" }, { "Interface", "System" }, { "Menu buttons", "System" }, { "Window style", "System" },
	{ "Buffs", "System" }, { "Buff lists", "System" }, { "Targeting", "System" }, { "Casts", "System" },
	{ "Homunculus", "System" },
	{ "Test", "Developer" },
};

// Colori da scegliere (quadratini), come RRGGBB
const int PALETTE[] = { 0xB4F03C, 0xFF00FF, 0xFF0000, 0xFF8000, 0xFFFF00, 0x00E000, 0x00E0E0,
                        0x0090FF, 0x2040FF, 0x8000FF, 0xFF80C0, 0xFFFFFF, 0x000000 };
const int N_PALETTE = static_cast<int>(sizeof(PALETTE) / sizeof(PALETTE[0]));

struct Voce {
	PntVoce d;
	int valore = 0;
	std::vector<std::string> lista;
	std::vector<std::string> in_arrivo; // Lista dell'account: parti di ZC_IMP_LISTA
	bool caricata = false;              // Lista dell'account arrivata
	int livello = 0;                    // sotto-voce di quante voci
	int scorri = 0;                     // Lista: prima riga visibile
	std::string testo;                  // Lista: campo per aggiungere
	bool svuota_conferma = false;       // Lista: "Clear all" cliccato una volta
};
std::vector<Voce> g_voci;
std::unordered_map<std::string, size_t> g_indice;
const std::vector<std::string> LISTA_VUOTA;
std::string g_ini; // percorso di projectnt_impostazioni.ini
bool g_prova = false; // scheda Test

// Server
bool g_server = false;       // il server conosce le impostazioni (protocollo >= 4)
bool g_server_liste = false; // ... e le liste (protocollo >= 5)
bool g_ricevute = false;     // i valori delle voci dell'account sono arrivati
DWORD g_ultima_richiesta = 0;
int g_richieste = 0;
uint32_t g_char = 0;         // personaggio in gioco (0 = non si sa ancora)

// Finestra
bool g_aperta = false, g_fuoco = false;
float g_x = -1, g_y = -1, g_w = 820, g_h = 600; // senza scala
bool g_posizionata = false; // g_x, g_y validi (altrimenti al centro)
const float W_MIN = 640, H_MIN = 460;
std::string g_scheda;
float g_scorri = 0, g_scorri_max = 0;       // lista delle voci (senza scala)
float g_scorri_sx = 0, g_scorri_sx_max = 0; // colonna delle schede
bool g_trascina = false, g_ridimensiona = false;
int g_presa_x = 0, g_presa_y = 0;
float g_presa_fx = 0, g_presa_fy = 0, g_presa_w = 0, g_presa_h = 0;
int g_hover_x = -10000, g_hover_y = -10000;
int g_slitta = -1;     // voce del cursore che si sta trascinando
// Cursore Window size: la grandezza cambia mentre si trascina, e la finestra si sposta in modo che l'inizio del binario
// resti fermo sullo schermo e il pallino sotto il mouse (anc_x, anc_y = inizio del binario sullo schermo; anc_ox,
// anc_oy, anc_w = sua distanza dall'angolo della finestra e lunghezza, senza scala)
bool g_slitta_scala = false;
float g_anc_x = 0, g_anc_y = 0, g_anc_ox = 0, g_anc_oy = 0, g_anc_w = 1;
float g_scala_prima = 0; // scala dell'ultimo disegno (se cambia, l'angolo in alto a sinistra resta fermo)
RECT g_slitta_r = {};  // il suo binario
bool g_reset_conferma = false;
std::string g_stato;
DWORD g_stato_fine = 0;
bool g_stato_errore = false;
bool g_tasto_preso = false;
const int CAMPO_NESSUNO = -1, CAMPO_CERCA = -2; // oppure l'indice della Lista
int g_campo = CAMPO_NESSUNO;
std::string g_cerca;
// Tendina dei suggerimenti sotto il campo di una lista di oggetti (come i suggerimenti del catalogo)
int g_sugg_voce = -1;          // lista il cui campo e' attivo e visibile in questo disegno
RECT g_sugg_campo = {};        // il suo campo
std::vector<uint32_t> g_sugg;  // oggetti mostrati (dall'ultimo disegno)
int g_sugg_scelta = -1;        // riga scelta con le frecce
int g_pezzo = -1;              // voce Pezzo che si sta disegnando (per pnt_pezzo_area)
RECT g_pagina = {};            // zona visibile delle voci (per pezzo_sopra)

enum Zona { Z_NIENTE, Z_FINESTRA, Z_TITOLO, Z_CHIUDI, Z_ANGOLO, Z_SCHEDA, Z_COLONNA, Z_CERCA, Z_CERCA_VIA, Z_SPUNTA, Z_SCELTA,
            Z_MENO, Z_PIU, Z_VALORE, Z_PULSANTE, Z_SLITTA, Z_COLORE, Z_BOX, Z_TOGLI, Z_CAMPO, Z_AGGIUNGI, Z_SVUOTA, Z_RESET, Z_LISTA, Z_SUGG, Z_PEZZO };
struct Area {
	Zona z;
	int voce;
	int valore;
	RECT r;
};
std::vector<Area> g_aree, g_aree_prima;
const RECT* g_clip = nullptr;
std::vector<std::string> g_schede_viste;

// --- Utili ---------------------------------------------------------------------------------------------------------

const std::string& percorso_ini()
{
	if (g_ini.empty()) {
		char p[MAX_PATH];
		DWORD n = GetModuleFileNameA(nullptr, p, MAX_PATH);
		while (n > 0 && p[n - 1] != '\\' && p[n - 1] != '/')
			--n;
		p[n] = '\0';
		g_ini = std::string(p) + "projectnt_impostazioni.ini";
	}
	return g_ini;
}

std::string minuscolo(std::string t)
{
	for (char& c : t)
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
	return t;
}

bool contiene(const char* testo, const std::string& cercato_minuscolo)
{
	return testo != nullptr && minuscolo(testo).find(cercato_minuscolo) != std::string::npos;
}

void stato(const std::string& testo, bool errore = false)
{
	g_stato = testo;
	g_stato_errore = errore;
	g_stato_fine = GetTickCount() + 3500;
	pnt_ridisegna();
}

int limita(const Voce& v, int x)
{
	switch (v.d.tipo) {
		case PntVoceTipo::Spunta: return x != 0 ? 1 : 0;
		case PntVoceTipo::Scelta: return std::min(std::max(x, 0), std::max(0, static_cast<int>(v.d.scelte.size()) - 1));
		case PntVoceTipo::Numero:
		case PntVoceTipo::Cursore: return std::min(std::max(x, v.d.minimo), v.d.massimo);
		case PntVoceTipo::Colore: return x & 0xFFFFFF;
		default: return x;
	}
}

bool e_lista(const Voce& v)
{
	return v.d.tipo == PntVoceTipo::Lista;
}

// I valori di questa voce ci sono? (quelle dell'account e del personaggio arrivano dopo l'ingresso in gioco)
bool caricata(const Voce& v)
{
	switch (v.d.dove) {
		case PntSalva::PC: return true;
		case PntSalva::Personaggio: return g_char != 0;
		default: return e_lista(v) ? v.caricata : g_ricevute;
	}
}

const Voce* genitore(const Voce& v)
{
	if (v.d.genitore == nullptr)
		return nullptr;
	auto it = g_indice.find(v.d.genitore);
	return it == g_indice.end() ? nullptr : &g_voci[it->second];
}

// Si puo' cambiare? (caricata, e tutte le voci sopra accese)
// Vale col motore grafico in uso? (la scelta di Graphics engine vale al riavvio: conta quello acceso ora)
bool motore_giusto(const Voce& v)
{
	if (v.d.motore == PntMotore::Nuovo)
		return motore_d3d11_acceso();
	if (v.d.motore == PntMotore::Classico)
		return !motore_d3d11_acceso();
	return true;
}

bool attiva(const Voce& v)
{
	if (!caricata(v) || !motore_giusto(v))
		return false;
	for (const Voce* g = genitore(v); g != nullptr; g = genitore(*g))
		if (g->valore == 0 || !caricata(*g))
			return false;
	return true;
}

// --- Salvataggio ---------------------------------------------------------------------------------------------------

std::string sezione_ini(const Voce& v)
{
	if (v.d.dove == PntSalva::Personaggio)
		return "personaggio_" + std::to_string(g_char);
	return "impostazioni";
}

void salva_locale(const Voce& v)
{
	std::string sez = sezione_ini(v);
	if (e_lista(v)) {
		std::string t;
		for (const std::string& e : v.lista)
			t += (t.empty() ? "" : "|") + e;
		WritePrivateProfileStringA(sez.c_str(), v.d.chiave, t.empty() ? nullptr : t.c_str(), percorso_ini().c_str());
	} else if (v.valore == v.d.predefinito) {
		WritePrivateProfileStringA(sez.c_str(), v.d.chiave, nullptr, percorso_ini().c_str()); // toglie la riga
	} else {
		char t[16];
		sprintf_s(t, "%d", v.valore);
		WritePrivateProfileStringA(sez.c_str(), v.d.chiave, t, percorso_ini().c_str());
	}
}

// Legge dal file (PC o personaggio); true se e' cambiato qualcosa
bool carica_locale(Voce& v)
{
	std::string sez = sezione_ini(v);
	if (e_lista(v)) {
		std::vector<char> buf(8192, 0);
		GetPrivateProfileStringA(sez.c_str(), v.d.chiave, "", buf.data(), static_cast<DWORD>(buf.size()), percorso_ini().c_str());
		std::vector<std::string> l;
		std::string t = buf.data();
		size_t a = 0;
		while (a < t.size()) {
			size_t b = t.find('|', a);
			if (b == std::string::npos)
				b = t.size();
			if (b > a && static_cast<int>(l.size()) < v.d.massimo)
				l.push_back(t.substr(a, std::min<size_t>(b - a, VALORE_MAX)));
			a = b + 1;
		}
		bool cambiata = l != v.lista;
		v.lista = std::move(l);
		return cambiata;
	}
	if (v.d.tipo == PntVoceTipo::Pulsante)
		return false;
	int x = limita(v, static_cast<int>(GetPrivateProfileIntA(sez.c_str(), v.d.chiave, v.d.predefinito, percorso_ini().c_str())));
	bool cambiata = x != v.valore;
	v.valore = x;
	return cambiata;
}

void avvisa(const Voce& v)
{
	if (v.d.cambiata != nullptr && v.d.tipo != PntVoceTipo::Pulsante)
		v.d.cambiata(e_lista(v) ? static_cast<int>(v.lista.size()) : v.valore);
}

void salva_finestra()
{
	char t[64];
	sprintf_s(t, "%d,%d,%d,%d", static_cast<int>(g_x), static_cast<int>(g_y), static_cast<int>(g_w), static_cast<int>(g_h));
	WritePrivateProfileStringA("finestra", "posizione", t, percorso_ini().c_str());
	WritePrivateProfileStringA("finestra", "scheda", g_scheda.c_str(), percorso_ini().c_str());
}

void leggi_finestra()
{
	char t[64] = {};
	GetPrivateProfileStringA("finestra", "posizione", "", t, sizeof(t), percorso_ini().c_str());
	int x, y, w, h;
	if (sscanf_s(t, "%d,%d,%d,%d", &x, &y, &w, &h) == 4 && w >= W_MIN && h >= H_MIN && w <= 4000 && h <= 3000) {
		g_x = static_cast<float>(x);
		g_y = static_cast<float>(y);
		g_posizionata = true;
		g_w = static_cast<float>(w);
		g_h = static_cast<float>(h);
	}
	char s[64] = {};
	GetPrivateProfileStringA("finestra", "scheda", "", s, sizeof(s), percorso_ini().c_str());
	g_scheda = s;
}

// Cambia il valore solo qui (anteprima mentre si trascina un cursore)
void imposta_locale(size_t i, int x)
{
	Voce& v = g_voci[i];
	x = limita(v, x);
	if (x == v.valore)
		return;
	v.valore = x;
	avvisa(v);
	pnt_ridisegna();
}

// Salva il valore attuale dove deve stare
void salva(size_t i)
{
	Voce& v = g_voci[i];
	if (v.d.dove == PntSalva::Account) {
		char dati[CHIAVE_MAX + 4] = {};
		memcpy(dati, v.d.chiave, strlen(v.d.chiave));
		int32_t d = v.valore - v.d.predefinito;
		memcpy(dati + CHIAVE_MAX, &d, 4);
		if (pnt_manda(CZ_IMP_SALVA, dati, sizeof(dati)))
			stato("Saved on your account.");
		else
			stato("Not connected to the server: not saved.", true);
	} else {
		salva_locale(v);
		stato(v.d.dove == PntSalva::Personaggio ? "Saved for this character on this PC." : "Saved on this PC.");
	}
}

void cambia(size_t i, int x)
{
	Voce& v = g_voci[i];
	if (!caricata(v)) {
		stato("These settings are not loaded yet.", true);
		return;
	}
	x = limita(v, x);
	if (x == v.valore)
		return;
	imposta_locale(i, x);
	salva(i);
}

// --- Liste ---------------------------------------------------------------------------------------------------------

void manda_lista(uint8_t azione, const Voce& v, const std::string& valore)
{
	char dati[1 + CHIAVE_MAX + VALORE_MAX] = {};
	dati[0] = static_cast<char>(azione);
	memcpy(dati + 1, v.d.chiave, strlen(v.d.chiave));
	memcpy(dati + 1 + CHIAVE_MAX, valore.c_str(), std::min<size_t>(valore.size(), VALORE_MAX));
	if (!pnt_manda(CZ_IMP_LISTA_CAMBIA, dati, sizeof(dati)))
		stato("Not connected to the server: not saved.", true);
}

void lista_cambiata(Voce& v, uint8_t azione, const std::string& valore)
{
	if (v.d.dove == PntSalva::Account)
		manda_lista(azione, v, valore); // il server rimanda la lista: quella vince
	else
		salva_locale(v);
	avvisa(v);
	pnt_ridisegna();
}

// Testo scritto -> elemento da salvare (per gli oggetti: l'id). "" = non valido (e il motivo nello stato)
std::string elemento(const Voce& v, std::string t)
{
	while (!t.empty() && t.back() == ' ')
		t.pop_back();
	while (!t.empty() && t.front() == ' ')
		t.erase(t.begin());
	if (t.empty())
		return "";
	if (t.find('|') != std::string::npos) {
		stato("The | character is not allowed.", true);
		return "";
	}
	if (v.d.lista == PntLista::Testo)
		return t.substr(0, VALORE_MAX);
	bool cifre = std::all_of(t.begin(), t.end(), [](char c) { return c >= '0' && c <= '9'; });
	if (cifre) {
		uint32_t id = static_cast<uint32_t>(strtoul(t.c_str(), nullptr, 10));
		if (id == 0 || (oggetti_pronti() && oggetto(id) == nullptr)) {
			stato("There is no item with ID " + t + ".", true);
			return "";
		}
		return std::to_string(id);
	}
	if (!oggetti_pronti()) {
		stato("Item names are not loaded yet: type the item ID.", true);
		return "";
	}
	std::vector<const PntOggetto*> r = oggetti_cerca(t.c_str(), 200);
	std::string m = minuscolo(t);
	for (const PntOggetto* o : r)
		if (minuscolo(o->nome) == m)
			return std::to_string(o->id);
	if (r.size() == 1)
		return std::to_string(r[0]->id);
	stato(r.empty() ? "No item called \"" + t + "\"." : std::to_string(r.size()) + " items match \"" + t + "\": type the ID.", true);
	return "";
}

void aggiungi_lista(size_t i)
{
	Voce& v = g_voci[i];
	if (!attiva(v))
		return;
	std::string e = elemento(v, v.testo);
	if (e.empty())
		return;
	if (std::find(v.lista.begin(), v.lista.end(), e) != v.lista.end()) {
		stato("Already in the list.", true);
		return;
	}
	if (static_cast<int>(v.lista.size()) >= v.d.massimo) {
		stato("The list is full (" + std::to_string(v.d.massimo) + ").", true);
		return;
	}
	v.lista.push_back(e);
	v.testo.clear();
	v.scorri = std::max(0, static_cast<int>(v.lista.size()) - 6);
	lista_cambiata(v, 1, e);
	if (v.d.dove != PntSalva::Account)
		stato("Added.");
}

void togli_lista(size_t i, int k)
{
	Voce& v = g_voci[i];
	if (!attiva(v) || k < 0 || k >= static_cast<int>(v.lista.size()))
		return;
	std::string e = v.lista[k];
	v.lista.erase(v.lista.begin() + k);
	lista_cambiata(v, 2, e);
}

void svuota_lista(size_t i)
{
	Voce& v = g_voci[i];
	if (!attiva(v) || v.lista.empty())
		return;
	v.lista.clear();
	v.scorri = 0;
	lista_cambiata(v, 3, "");
}

// --- Server --------------------------------------------------------------------------------------------------------

void chiedi(uint16_t tipo, const std::vector<const Voce*>& voci)
{
	for (size_t i = 0; i < voci.size(); i += VOCI_PER_RICHIESTA) {
		size_t n = std::min<size_t>(VOCI_PER_RICHIESTA, voci.size() - i);
		std::vector<char> dati(1 + n * CHIAVE_MAX, 0);
		dati[0] = static_cast<char>(n);
		for (size_t k = 0; k < n; ++k) // chiavi gia' controllate da pnt_voce: al massimo CHIAVE_MAX caratteri
			memcpy(&dati[1 + k * CHIAVE_MAX], voci[i + k]->d.chiave, strlen(voci[i + k]->d.chiave));
		pnt_manda(tipo, dati.data(), dati.size());
	}
}

// --- Finestra: misure e aree ---------------------------------------------------------------------------------------

float S()
{
	return pnt_scala();
}

RECT finestra()
{
	float s = S();
	if (g_scala_prima > 0 && s != g_scala_prima && g_posizionata && !g_slitta_scala) { // stessa posizione sullo schermo
		g_x = g_x * g_scala_prima / s;
		g_y = g_y * g_scala_prima / s;
	}
	g_scala_prima = s;
	int w = static_cast<int>(g_w * s), h = static_cast<int>(g_h * s);
	int sw = pnt_schermo_larghezza(), sh = pnt_schermo_altezza();
	if (!g_posizionata) { // al centro la prima volta (prima: g_x < 0, ma trascinando oltre il bordo sinistro o fuori
		g_posizionata = true; // dal gioco le coordinate diventavano negative e la finestra tornava al centro)
		g_x = std::max(0.0f, (sw - w) / 2.0f / s);
		g_y = std::max(0.0f, (sh - h) / 2.0f / s);
	}
	int x = static_cast<int>(g_x * s), y = static_cast<int>(g_y * s);
	if (sw > 0 && sh > 0) { // sempre almeno un pezzo dentro lo schermo (e la posizione ricordata e' quella vera)
		x = std::min(std::max(x, -w + pnt_s(120)), sw - pnt_s(120));
		y = std::min(std::max(y, 0), sh - pnt_s(30));
		g_x = x / s;
		g_y = y / s;
	}
	return { x, y, x + w, y + h };
}

void aggiungi(Zona z, const RECT& r, int voce = -1, int valore = 0)
{
	RECT t = r;
	if (g_clip != nullptr && !IntersectRect(&t, &r, g_clip))
		return;
	g_aree.push_back({ z, voce, valore, t });
}

const Area* area_in(int x, int y)
{
	for (auto i = g_aree.rbegin(); i != g_aree.rend(); ++i)
		if (pnt_dentro(i->r, x, y))
			return &*i;
	return nullptr;
}

bool sopra(Zona z, int voce = -1, int valore = 0)
{
	for (auto i = g_aree_prima.rbegin(); i != g_aree_prima.rend(); ++i)
		if (pnt_dentro(i->r, g_hover_x, g_hover_y))
			return i->z == z && i->voce == voce && i->valore == valore;
	return false;
}

bool scheda_visibile(const char* nome)
{
	if (nome[0] == '\0')
		return false; // voce nascosta (es. la lista della tabella di Effects, disegnata da voci_buff.cpp)
	return g_prova || strcmp(nome, "Test") != 0;
}

const char* sezione_di(const std::string& scheda)
{
	for (const Scheda& s : SCHEDE)
		if (scheda == s.nome)
			return s.sezione;
	return "Other";
}

// Schede con almeno una voce, nell'ordine di SCHEDE (le altre in fondo)
std::vector<std::string> schede()
{
	std::vector<std::string> out;
	for (const Scheda& s : SCHEDE)
		for (const Voce& v : g_voci)
			if (strcmp(v.d.scheda, s.nome) == 0 && scheda_visibile(s.nome)) {
				out.push_back(s.nome);
				break;
			}
	for (const Voce& v : g_voci)
		if (std::find(out.begin(), out.end(), v.d.scheda) == out.end() && scheda_visibile(v.d.scheda))
			out.push_back(v.d.scheda);
	return out;
}

bool corrisponde(const Voce& v, const std::string& c)
{
	return contiene(v.d.titolo, c) || contiene(v.d.aiuto, c) || contiene(v.d.gruppo, c) || contiene(v.d.scheda, c);
}

std::string testo_valore(const Voce& v)
{
	if (v.d.tipo == PntVoceTipo::Scelta)
		return v.valore >= 0 && v.valore < static_cast<int>(v.d.scelte.size()) ? v.d.scelte[v.valore] : "?";
	if (v.valore == 0 && v.d.zero != nullptr)
		return v.d.zero;
	if (v.d.testo != nullptr)
		return v.d.testo(v.valore);
	std::string t = std::to_string(v.valore);
	if (v.d.decimali > 0) { // es. 1 con 2 decimali = "0.01", 150 = "1.5"
		int div = 1;
		for (int k = 0; k < v.d.decimali; ++k)
			div *= 10;
		char b[32];
		snprintf(b, sizeof(b), "%.*f", v.d.decimali, static_cast<double>(v.valore) / div);
		t = b;
		while (t.back() == '0')
			t.pop_back();
		if (t.back() == '.')
			t.pop_back();
	}
	if (v.d.unita != nullptr)
		t += v.d.unita;
	return t;
}

COLORREF colorref(int rgb)
{
	return RGB((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff);
}

// Dove e' salvata una voce, per il titoletto del gruppo o il bollino
const char* dove_testo(const Voce& v)
{
	if (v.d.dove == PntSalva::Account && strncmp(v.d.chiave, "pg_", 3) == 0) // sul server, ma del personaggio
		return caricata(v) ? "this character" : g_server ? "this character (loading...)" : "this character (not connected)";
	if (v.d.dove == PntSalva::Account)
		return caricata(v) ? "your account" : g_server ? "your account (loading...)" : "your account (not connected)";
	if (v.d.dove == PntSalva::Personaggio)
		return caricata(v) ? "this character, this PC" : "this character (enter the game)";
	return nullptr;
}

// --- Finestra: disegno ---------------------------------------------------------------------------------------------

void disegna_campo_testo(HDC dc, const RECT& r, const std::string& testo, const char* vuoto, bool fuoco, bool attivo)
{
	if (attivo)
		tema_campo(dc, r, fuoco);
	else
		tema_campo_spento(dc, r);
	RECT t = { r.left + pnt_s(8), r.top, r.right - pnt_s(6), r.bottom };
	HFONT f = pnt_font(13, false);
	if (testo.empty() && !fuoco)
		pnt_scrivi(dc, t, vuoto, tema_spento(), f, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
	else
		pnt_scrivi(dc, t, testo.c_str(), tema_colore(PntColore::Testo), f, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
	if (fuoco && (GetTickCount() / 500) % 2 == 0)
		tema_cursore_testo(dc, std::min<int>(t.right, t.left + pnt_larghezza_testo(dc, testo.c_str(), f) + 1), r);
}

// Larghezza delle pillole di una Scelta su una riga sola
int larghezza_scelte(HDC dc, const Voce& v)
{
	int tot = 0;
	for (const std::string& s : v.d.scelte)
		tot += tema_larghezza_chip(dc, s.c_str()) + pnt_s(4);
	return tot;
}

// Una Scelta va sotto il titolo? Sempre (Simone, 06/12/2026: piu' pulito, come i blocchi con tante pillole); prima solo
// se le pillole non stavano nella riga del titolo.
bool scelta_sotto(HDC, const Voce& v, const RECT&)
{
	return v.d.tipo == PntVoceTipo::Scelta;
}

// Riga di aiuto sotto una voce: va a capo fra le parole invece di finire con "..." (Simone, 06/12/2026: testi tagliati
// con la finestra stretta). r: left, top, right (bottom non conta). Restituisce il fondo. Disegna solo le righe
// fra vis_alto e vis_basso, ma conta sempre l'altezza.
int scrivi_aiuto(HDC dc, const RECT& r, const char* testo, int vis_alto, int vis_basso, PntColore colore = PntColore::Debole)
{
	HFONT f = pnt_font(12, false);
	int alt = pnt_s(16), w = r.right - r.left, y = r.top;
	std::string riga, parola;
	auto chiudi_riga = [&](bool ultima) {
		RECT rr = { r.left, y, r.right, y + pnt_s(18) };
		if (rr.bottom > vis_alto && rr.top < vis_basso)
			pnt_scrivi(dc, rr, riga.c_str(), tema_colore(colore), f, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
		y += ultima ? pnt_s(18) : alt;
		riga.clear();
	};
	const char* p = testo;
	while (*p != '\0') {
		const char* q = p;
		while (*q != '\0' && *q != ' ')
			++q;
		parola.assign(p, static_cast<size_t>(q - p));
		std::string prova = riga.empty() ? parola : riga + " " + parola;
		if (!riga.empty() && pnt_larghezza_testo(dc, prova.c_str(), f) > w)
			chiudi_riga(false);
		riga = riga.empty() ? parola : riga + " " + parola;
		p = *q == ' ' ? q + 1 : q;
	}
	chiudi_riga(true);
	return y;
}

// Pillole di una Scelta sotto il titolo, da x0 a x1, andando a capo come servono (come dei radio button).
// Restituisce il fondo.
int disegna_scelte_sotto(HDC dc, size_t i, int x0, int x1, int y)
{
	Voce& v = g_voci[i];
	bool att = attiva(v);
	int vi = static_cast<int>(i);
	int hb = pnt_s(26), gap = pnt_s(4);
	int x = x0;
	for (size_t k = 0; k < v.d.scelte.size(); ++k) {
		int w = tema_larghezza_chip(dc, v.d.scelte[k].c_str());
		if (x > x0 && x + w > x1) { // a capo
			x = x0;
			y += hb + gap;
		}
		RECT c = { x, y, x + w, y + hb };
		int ki = static_cast<int>(k);
		tema_chip(dc, c, v.d.scelte[k].c_str(), v.valore == ki, att && sopra(Z_SCELTA, vi, ki), att);
		if (att)
			aggiungi(Z_SCELTA, c, vi, ki);
		x = c.right + gap;
	}
	return y + hb;
}

// Comando a destra di una voce, nel rettangolo r (riga del titolo); restituisce il bordo sinistro usato
int disegna_comando(HDC dc, size_t i, const RECT& r)
{
	Voce& v = g_voci[i];
	bool att = attiva(v);
	int vi = static_cast<int>(i);
	int hb = pnt_s(26);
	int cy = (r.top + r.bottom) / 2;
	switch (v.d.tipo) {
		case PntVoceTipo::Spunta:
		case PntVoceTipo::Pezzo:
		case PntVoceTipo::Lista: return r.right;
		case PntVoceTipo::Scelta: {
			int tot = larghezza_scelte(dc, v);
			if (scelta_sotto(dc, v, r)) // pillole sotto il titolo (disegna_scelte_sotto)
				return r.right;
			{
				int x = r.right - tot + pnt_s(4);
				for (size_t k = 0; k < v.d.scelte.size(); ++k) {
					int w = tema_larghezza_chip(dc, v.d.scelte[k].c_str());
					RECT c = { x, cy - hb / 2, x + w, cy + hb / 2 };
					int ki = static_cast<int>(k);
					tema_chip(dc, c, v.d.scelte[k].c_str(), v.valore == ki, att && sopra(Z_SCELTA, vi, ki), att);
					if (att)
						aggiungi(Z_SCELTA, c, vi, ki);
					x = c.right + pnt_s(4);
				}
				return r.right - tot;
			}
		}
		case PntVoceTipo::Numero: {
			int lb = pnt_s(28), lv = pnt_s(120);
			RECT piu = { r.right - lb, cy - hb / 2, r.right, cy + hb / 2 };
			RECT val = { piu.left - pnt_s(4) - lv, piu.top, piu.left - pnt_s(4), piu.bottom };
			RECT meno = { val.left - pnt_s(4) - lb, piu.top, val.left - pnt_s(4), piu.bottom };
			bool scelta = v.d.tipo == PntVoceTipo::Scelta;
			bool primo = scelta ? v.valore <= 0 : v.valore <= v.d.minimo;
			bool ultimo = scelta ? v.valore >= static_cast<int>(v.d.scelte.size()) - 1 : v.valore >= v.d.massimo;
			tema_bottone(dc, meno, scelta ? "<" : "-", !att || primo ? PntStato::Spento : sopra(Z_MENO, vi) ? PntStato::Sopra : PntStato::Normale, true);
			tema_campo(dc, val, false);
			pnt_scrivi(dc, val, testo_valore(v).c_str(), att ? tema_colore(PntColore::Testo) : tema_spento(), pnt_font(13, true),
			           DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
			tema_bottone(dc, piu, scelta ? ">" : "+", !att || ultimo ? PntStato::Spento : sopra(Z_PIU, vi) ? PntStato::Sopra : PntStato::Normale, true);
			if (att) {
				if (!primo)
					aggiungi(Z_MENO, meno, vi);
				if (!ultimo)
					aggiungi(Z_PIU, piu, vi);
			}
			return meno.left;
		}
		case PntVoceTipo::Cursore: {
			// colonna del valore larga almeno quanto il testo (es. "15 (15 x 15 cells)" della scheda Overlays)
			int lv = std::max<int>(pnt_s(70), pnt_larghezza_testo(dc, testo_valore(v).c_str(), pnt_font(13, false)) + pnt_s(6));
			int lt = std::min<int>(pnt_s(300), (r.right - r.left) * 45 / 100);
			RECT val = { r.right - lv, r.top, r.right, r.bottom };
			RECT bin = { val.left - pnt_s(14) - lt, cy - pnt_s(10), val.left - pnt_s(14), cy + pnt_s(10) };
			float fr = v.d.massimo > v.d.minimo ? static_cast<float>(v.valore - v.d.minimo) / (v.d.massimo - v.d.minimo) : 0.0f;
			if (v.d.tacche.size() > 1) // tacche: la piu' alta non sopra il valore
				fr = static_cast<float>(std::upper_bound(v.d.tacche.begin() + 1, v.d.tacche.end(), v.valore) - v.d.tacche.begin() - 1) / (v.d.tacche.size() - 1);
			tema_slitta(dc, bin, fr, att && (sopra(Z_SLITTA, vi) || g_slitta == vi), att);
			pnt_scrivi(dc, val, testo_valore(v).c_str(), att ? tema_colore(PntColore::Testo) : tema_spento(), pnt_font(13, false),
			           DT_LEFT | DT_VCENTER | DT_SINGLELINE);
			if (att) {
				RECT presa = { bin.left - pnt_s(8), bin.top, bin.right + pnt_s(8), bin.bottom };
				aggiungi(Z_SLITTA, presa, vi);
			}
			return bin.left - pnt_s(8);
		}
		case PntVoceTipo::Colore: {
			int l = pnt_s(18), gap = pnt_s(4);
			// prima il predefinito (se non e' nella tavolozza), poi il valore attuale se e' un altro colore fuori tavolozza
			// (es. scritto a mano nell'ini), poi la tavolozza. k = -1 predefinito, -2 valore attuale.
			auto fuori = [](int c) { return std::find(PALETTE, PALETTE + N_PALETTE, c) == PALETTE + N_PALETTE; };
			std::vector<int> ks;
			if (fuori(v.d.predefinito))
				ks.push_back(-1);
			if (fuori(v.valore) && v.valore != v.d.predefinito)
				ks.push_back(-2);
			for (int k = 0; k < N_PALETTE; ++k)
				ks.push_back(k);
			int n = static_cast<int>(ks.size());
			int x = r.right - n * (l + gap) + gap;
			int sinistra = x;
			for (int k : ks) {
				int c = k == -1 ? v.d.predefinito : k == -2 ? v.valore : PALETTE[k];
				RECT q = { x, cy - l / 2, x + l, cy - l / 2 + l };
				tema_quadratino(dc, q, att ? colorref(c) : RGB(200, 200, 200), c == v.valore, att && sopra(Z_COLORE, vi, k));
				if (att)
					aggiungi(Z_COLORE, q, vi, k);
				x = q.right + gap;
			}
			return sinistra;
		}
		case PntVoceTipo::Pulsante: {
			const char* t = v.d.scelte.empty() ? "Open" : v.d.scelte[0].c_str();
			int w = std::max(pnt_s(90), pnt_larghezza_testo(dc, t, pnt_font(13, true)) + pnt_s(24));
			RECT b = { r.right - w, cy - hb / 2, r.right, cy + hb / 2 };
			tema_bottone(dc, b, t, !att ? PntStato::Spento : sopra(Z_PULSANTE, vi) ? PntStato::Sopra : PntStato::Normale, true);
			if (att)
				aggiungi(Z_PULSANTE, b, vi);
			return b.left;
		}
	}
	return r.right;
}

const int RIGHE_BOX = 6;

// Lista: riquadro con gli elementi, campo + Add + Clear all. Restituisce il fondo.
int disegna_lista(HDC dc, size_t i, int x0, int x1, int y)
{
	Voce& v = g_voci[i];
	bool att = attiva(v);
	int vi = static_cast<int>(i);
	int hr = pnt_s(24);
	RECT box = { x0, y, x1, y + RIGHE_BOX * hr + pnt_s(6) };
	tema_grafico_fondo(dc, box);
	aggiungi(Z_BOX, box, vi);
	int n = static_cast<int>(v.lista.size());
	v.scorri = std::min(std::max(0, v.scorri), std::max(0, n - RIGHE_BOX));
	for (int k = v.scorri; k < n && k < v.scorri + RIGHE_BOX; ++k) {
		RECT rr = { box.left + 1, box.top + pnt_s(3) + (k - v.scorri) * hr, box.right - 1, box.top + pnt_s(3) + (k - v.scorri + 1) * hr };
		tema_riga(dc, rr, k, false);
		int x = rr.left + pnt_s(8);
		std::string nome = v.lista[k], id;
		if (v.d.lista == PntLista::Oggetti) {
			uint32_t oid = static_cast<uint32_t>(strtoul(v.lista[k].c_str(), nullptr, 10));
			if (const PntIcona* ic = oggetto_icona(oid))
				pnt_disegna_icona(dc, x, rr.top + (hr - pnt_s(20)) / 2, pnt_s(20), ic);
			x += pnt_s(26);
			const PntOggetto* o = oggetto(oid);
			nome = o != nullptr ? o->nome : "Item " + v.lista[k];
			id = v.lista[k];
		}
		RECT lx = { rr.right - pnt_s(26), rr.top, rr.right - pnt_s(4), rr.bottom };
		RECT ti = { rr.right - pnt_s(110), rr.top, lx.left - pnt_s(6), rr.bottom };
		RECT tn = { x, rr.top, id.empty() ? lx.left - pnt_s(6) : ti.left - pnt_s(6), rr.bottom };
		pnt_scrivi(dc, tn, nome.c_str(), tema_colore(PntColore::Testo), pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		if (!id.empty())
			pnt_scrivi(dc, ti, id.c_str(), tema_colore(PntColore::Debole), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
		if (att) {
			pnt_scrivi(dc, lx, "x", tema_colore(PntColore::Rosso), pnt_font(sopra(Z_TOGLI, vi, k) ? 15 : 13, true), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
			aggiungi(Z_TOGLI, lx, vi, k);
		}
	}
	if (n == 0) {
		RECT t = { box.left + pnt_s(10), box.top, box.right - pnt_s(10), box.top + hr + pnt_s(6) };
		pnt_scrivi(dc, t, caricata(v) ? "Empty." : "Not loaded yet.", tema_spento(), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
	}
	if (n > RIGHE_BOX) { // barretta di scorrimento del riquadro
		RECT bar = { box.right - pnt_s(4), box.top + 2, box.right - 1, box.bottom - 2 };
		int h = bar.bottom - bar.top, hc = std::max(pnt_s(16), h * RIGHE_BOX / n);
		int yc = bar.top + (h - hc) * v.scorri / std::max(1, n - RIGHE_BOX);
		RECT c = { bar.left, yc, bar.right, yc + hc };
		pnt_riempi(dc, c, tema_colore(PntColore::Bordo));
	}
	// campo, Add, Clear all
	int yb = box.bottom + pnt_s(6);
	RECT campo = { x0, yb, x0 + std::min(pnt_s(240), (x1 - x0) / 2), yb + pnt_s(28) };
	const char* vuoto = v.d.lista == PntLista::Oggetti ? "Item ID or name" : "Type here";
	disegna_campo_testo(dc, campo, v.testo, vuoto, g_campo == vi, att);
	if (att)
		aggiungi(Z_CAMPO, campo, vi);
	RECT vis;
	if (att && g_campo == vi && v.d.lista == PntLista::Oggetti && (g_clip == nullptr || IntersectRect(&vis, &campo, g_clip))) {
		g_sugg_voce = vi;
		g_sugg_campo = campo;
	}
	RECT add = { campo.right + pnt_s(6), yb, campo.right + pnt_s(6) + pnt_s(70), campo.bottom };
	tema_bottone(dc, add, "Add", !att ? PntStato::Spento : sopra(Z_AGGIUNGI, vi) ? PntStato::Sopra : PntStato::Normale, false);
	if (att)
		aggiungi(Z_AGGIUNGI, add, vi);
	const char* ts = v.svuota_conferma ? "Sure? Clear" : "Clear all";
	RECT sv = { add.right + pnt_s(6), yb, add.right + pnt_s(6) + pnt_larghezza_testo(dc, ts, pnt_font(13, true)) + pnt_s(24), campo.bottom };
	tema_bottone(dc, sv, ts, !att || n == 0 ? PntStato::Spento : sopra(Z_SVUOTA, vi) ? PntStato::Sopra : PntStato::Normale, v.svuota_conferma);
	if (att && n > 0)
		aggiungi(Z_SVUOTA, sv, vi);
	return campo.bottom;
}

// Tendina sotto il campo attivo di una lista di oggetti: icona, nome e id di quello che si sta scrivendo (fino a 8).
// Disegnata per ultima, sopra a tutto; le sue aree sono le ultime, quindi prendono il clic.
void disegna_suggerimenti(HDC dc, const RECT& f)
{
	g_sugg.clear();
	if (g_sugg_voce < 0 || g_campo != g_sugg_voce || !oggetti_pronti())
		return;
	const Voce& v = g_voci[g_sugg_voce];
	for (const PntOggetto* o : oggetti_cerca(v.testo.c_str(), 8))
		g_sugg.push_back(o->id);
	if (g_sugg.empty()) {
		g_sugg_scelta = -1;
		return;
	}
	if (g_sugg_scelta >= static_cast<int>(g_sugg.size()))
		g_sugg_scelta = static_cast<int>(g_sugg.size()) - 1;
	int hr = pnt_s(26), n = static_cast<int>(g_sugg.size());
	int w = std::max<int>(g_sugg_campo.right - g_sugg_campo.left, pnt_s(340));
	RECT t = { g_sugg_campo.left, g_sugg_campo.bottom + pnt_s(2), g_sugg_campo.left + w, g_sugg_campo.bottom + pnt_s(2) + n * hr + pnt_s(4) };
	if (t.bottom > f.bottom - pnt_s(4)) // non ci sta sotto: sopra il campo
		OffsetRect(&t, 0, g_sugg_campo.top - pnt_s(2) - t.bottom);
	tema_tendina(dc, t);
	aggiungi(Z_BOX, t, -1);
	for (int k = 0; k < n; ++k) {
		RECT rr = { t.left + 1, t.top + pnt_s(2) + k * hr, t.right - 1, t.top + pnt_s(2) + (k + 1) * hr };
		tema_riga(dc, rr, k, k == g_sugg_scelta || sopra(Z_SUGG, g_sugg_voce, k));
		int x = rr.left + pnt_s(6);
		if (const PntIcona* ic = oggetto_icona(g_sugg[k]))
			pnt_disegna_icona(dc, x, rr.top + (hr - pnt_s(20)) / 2, pnt_s(20), ic);
		x += pnt_s(26);
		const PntOggetto* o = oggetto(g_sugg[k]);
		std::string id = std::to_string(g_sugg[k]);
		bool gia = std::find(v.lista.begin(), v.lista.end(), id) != v.lista.end();
		RECT ti = { rr.right - pnt_s(90), rr.top, rr.right - pnt_s(6), rr.bottom };
		RECT tn = { x, rr.top, ti.left - pnt_s(6), rr.bottom };
		pnt_scrivi(dc, tn, o != nullptr ? o->nome.c_str() : id.c_str(), gia ? tema_spento() : tema_colore(PntColore::Testo), pnt_font(13, false),
		           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		pnt_scrivi(dc, ti, gia ? "added" : id.c_str(), tema_colore(PntColore::Debole), pnt_font(12, false), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
		aggiungi(Z_SUGG, rr, g_sugg_voce, k);
	}
}

void disegna(HDC dc)
{
	g_aree_prima.swap(g_aree);
	g_aree.clear();
	g_sugg_voce = -1;
	RECT f = finestra();
	tema_finestra(dc, f);
	aggiungi(Z_FINESTRA, f);
	RECT tt = { f.left, f.top, f.right, f.top + pnt_s(30) };
	tema_barra_titolo(dc, tt, "Project NT Settings");
	aggiungi(Z_TITOLO, tt);
	int lb = pnt_s(26);
	RECT chiudi = { tt.right - pnt_s(4) - lb, tt.top + pnt_s(2), tt.right - pnt_s(4), tt.bottom - pnt_s(2) };
	tema_pulsante_titolo(dc, chiudi, "x", sopra(Z_CHIUDI), true);
	aggiungi(Z_CHIUDI, chiudi);

	int pad = pnt_s(12);
	RECT piede = { f.left + pad, f.bottom - pnt_s(44), f.right - pad, f.bottom - pnt_s(10) };
	tema_separatore(dc, f.left + 1, f.right - 1, piede.top - pnt_s(6));
	g_schede_viste = schede();
	if (g_schede_viste.empty())
		return;
	if (std::find(g_schede_viste.begin(), g_schede_viste.end(), g_scheda) == g_schede_viste.end())
		g_scheda = g_schede_viste.front();
	std::string cercato = minuscolo(g_cerca);
	bool ricerca = !cercato.empty();

	// --- Colonna di sinistra: ricerca, sezioni e schede (scorre con la rotella) ---
	int lc = pnt_s(180);
	RECT col = { f.left + pad, tt.bottom + pnt_s(10), f.left + pad + lc, piede.top - pnt_s(12) };
	RECT cerca = { col.left, col.top, col.right, col.top + pnt_s(28) };
	disegna_campo_testo(dc, cerca, g_cerca, "Search settings", g_campo == CAMPO_CERCA, true);
	aggiungi(Z_CERCA, cerca);
	if (!g_cerca.empty()) {
		RECT via = { cerca.right - pnt_s(24), cerca.top, cerca.right - pnt_s(4), cerca.bottom };
		pnt_scrivi(dc, via, "x", sopra(Z_CERCA_VIA) ? tema_colore(PntColore::Rosso) : tema_colore(PntColore::Debole), pnt_font(13, true),
		           DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		aggiungi(Z_CERCA_VIA, via);
	}
	RECT schede_r = { col.left, cerca.bottom + pnt_s(6), col.right, col.bottom };
	aggiungi(Z_COLONNA, schede_r);
	{
		int salvato = SaveDC(dc);
		IntersectClipRect(dc, schede_r.left, schede_r.top, schede_r.right, schede_r.bottom);
		g_clip = &schede_r;
		pnt_ritaglio(&schede_r);
		int y0 = schede_r.top - pnt_s(g_scorri_sx), y = y0;
		const char* sez = nullptr;
		for (size_t k = 0; k < g_schede_viste.size(); ++k) {
			const char* s = sezione_di(g_schede_viste[k]);
			if (sez == nullptr || strcmp(s, sez) != 0) {
				std::string su = s;
				for (char& c : su)
					c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
				int sopra_sez = sez == nullptr ? 0 : pnt_s(6);
				RECT rs = { schede_r.left + pnt_s(4), y + sopra_sez, schede_r.right, y + sopra_sez + pnt_s(20) };
				tema_sezione(dc, rs, su.c_str());
				y = rs.bottom + pnt_s(2);
				sez = s;
			}
			RECT b = { schede_r.left, y, schede_r.right - pnt_s(6), y + pnt_s(25) };
			int ki = static_cast<int>(k);
			tema_scheda_laterale(dc, b, g_schede_viste[k].c_str(), !ricerca && g_schede_viste[k] == g_scheda, sopra(Z_SCHEDA, ki));
			aggiungi(Z_SCHEDA, b, ki);
			y = b.bottom + pnt_s(1);
		}
		RestoreDC(dc, salvato);
		g_clip = nullptr;
		pnt_ritaglio(nullptr);
		float alto = (y - y0) / S(), visto = (schede_r.bottom - schede_r.top) / S();
		g_scorri_sx_max = std::max(0.0f, alto - visto + 4);
		g_scorri_sx = std::min(std::max(g_scorri_sx, 0.0f), g_scorri_sx_max);
	}
	int xs = col.right + pad;
	RECT sep = { xs, tt.bottom + pnt_s(8), xs + 1, piede.top - pnt_s(12) };
	pnt_riempi(dc, sep, tema_colore(PntColore::Bordo));

	// --- Voci della scheda (o risultati della ricerca), scorrono con la rotella ---
	RECT lista = { xs + pad, tt.bottom + pnt_s(8), f.right - pad - pnt_s(10), piede.top - pnt_s(12) };
	g_pagina = lista;
	aggiungi(Z_LISTA, lista);
	int salvato = SaveDC(dc);
	IntersectClipRect(dc, lista.left, lista.top, lista.right, lista.bottom);
	g_clip = &lista;
	pnt_ritaglio(&lista);
	int y0 = lista.top + pnt_s(4) - pnt_s(g_scorri);
	int y = y0;
	std::string intest = ricerca ? "Results for \"" + g_cerca + "\"" : g_scheda;
	RECT ri = { lista.left, y, lista.right, y + pnt_s(26) };
	pnt_scrivi(dc, ri, intest.c_str(), tema_colore(PntColore::Testo), pnt_font(16, true), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
	y = ri.bottom + pnt_s(4);
	auto nel_gruppo = [&](const Voce& w) {
		return ricerca ? std::string(w.d.scheda) + (w.d.gruppo ? std::string(" > ") + w.d.gruppo : "") : std::string(w.d.gruppo ? w.d.gruppo : "");
	};
	auto mostrata = [&](const Voce& w) { return ricerca ? scheda_visibile(w.d.scheda) && corrisponde(w, cercato) : g_scheda == w.d.scheda; };
	std::string gruppo_prima = "\x01";
	RECT riga_spunta = {}; // ultima Spunta senza aiuto: la prossima "accanto" va nella sua seconda colonna
	bool puo_affiancare = false;
	int trovate = 0;
	for (size_t i = 0; i < g_voci.size(); ++i) {
		Voce& v = g_voci[i];
		if (!mostrata(v))
			continue;
		++trovate;
		std::string gruppo = nel_gruppo(v); // nella ricerca "Scheda > gruppo"
		if (gruppo != gruppo_prima) {
			puo_affiancare = false;
			if (!gruppo.empty()) {
				y += pnt_s(gruppo_prima == "\x01" ? 2.0f : 10.0f);
				RECT g = { lista.left, y, lista.right, y + pnt_s(20) };
				tema_etichetta(dc, g, gruppo.c_str());
				// a destra: dove si salvano le voci di questo gruppo (se non sul PC)
				// e per quale motore grafico (arancio se ora c'e' l'altro)
				const char* dove = nullptr;
				bool dove_ok = true;
				PntMotore motore = PntMotore::Tutti;
				bool motore_ok = true;
				for (size_t j = i; j < g_voci.size(); ++j) {
					const Voce& w = g_voci[j];
					if (!mostrata(w) || nel_gruppo(w) != gruppo)
						continue;
					if (const char* t = dove_testo(w)) {
						dove = t;
						dove_ok = dove_ok && caricata(w);
					}
					if (w.d.motore != PntMotore::Tutti) {
						motore = w.d.motore;
						motore_ok = motore_ok && motore_giusto(w);
					}
				}
				std::string t;
				if (motore != PntMotore::Tutti)
					t = motore == PntMotore::Nuovo ? (motore_ok ? "New engine only" : "New engine only (now: Classic)")
					                              : (motore_ok ? "Classic engine only" : "Classic engine only (now: New)");
				if (dove != nullptr)
					t += (t.empty() ? "" : "  \xB7  ") + std::string("saved on ") + dove;
				if (!t.empty())
					pnt_scrivi(dc, g, t.c_str(), dove_ok && motore_ok ? tema_colore(PntColore::Debole) : tema_colore(PntColore::Arancio),
					           pnt_font(12, motore != PntMotore::Tutti), DT_RIGHT | DT_BOTTOM | DT_SINGLELINE | DT_END_ELLIPSIS);
				y = g.bottom + pnt_s(2);
				tema_separatore(dc, lista.left, lista.right, y);
				y += pnt_s(6);
			}
			gruppo_prima = gruppo;
		}
		bool att = attiva(v);
		int vi = static_cast<int>(i);
		int rientro = pnt_s(22) * v.livello;
		bool accanto = v.d.accanto && v.d.tipo == PntVoceTipo::Spunta && v.d.aiuto == nullptr && puo_affiancare;
		RECT rt = { lista.left + pnt_s(4) + rientro, y, lista.right - pnt_s(4), y + pnt_s(28) };
		if (accanto) {
			rt = riga_spunta;
			rt.left = (lista.left + lista.right) / 2 + rientro;
		}
		bool visibile = rt.bottom > lista.top && rt.top < lista.bottom;
		int fondo = rt.bottom;
		HFONT ft = pnt_font(13, v.livello == 0);
		int wt = pnt_larghezza_testo(dc, v.d.titolo, ft);
		RECT tit = rt;
		if (v.d.tipo == PntVoceTipo::Spunta) {
			RECT zona = { rt.left, rt.top, std::min<LONG>(rt.right, rt.left + pnt_s(24) + wt + pnt_s(4)), rt.bottom };
			if (visibile) {
				tema_spunta(dc, zona, "", v.valore != 0, att && sopra(Z_SPUNTA, vi));
				if (att)
					aggiungi(Z_SPUNTA, zona, vi);
			}
			tit.left += pnt_s(24);
		}
		if (visibile) {
			int sx = disegna_comando(dc, i, rt);
			RECT tt2 = { tit.left, tit.top, std::min<LONG>(sx - pnt_s(8), tit.left + wt + pnt_s(2)), tit.bottom };
			pnt_scrivi(dc, tt2, v.d.titolo, att ? tema_colore(PntColore::Testo) : tema_spento(), ft, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
			if (v.d.tipo == PntVoceTipo::Lista) { // contatore n / massimo a destra del titolo
				std::string c = std::to_string(v.lista.size()) + " / " + std::to_string(v.d.massimo);
				pnt_scrivi(dc, rt, c.c_str(), tema_colore(PntColore::Debole), pnt_font(12, false), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
			}
			if (gruppo.empty() && dove_testo(v) != nullptr) { // senza gruppo: bollino
				const char* b = v.d.dove == PntSalva::Account && strncmp(v.d.chiave, "pg_", 3) != 0 ? "Account" : "Character";
				int wb = tema_larghezza_bollino(dc, b);
				int xb = tt2.right + pnt_s(8);
				RECT rb = { xb, (rt.top + rt.bottom) / 2 - pnt_s(9), xb + wb, (rt.top + rt.bottom) / 2 + pnt_s(9) };
				tema_bollino(dc, rb, b, caricata(v) ? PntColore::Accento : PntColore::Arancio);
			}
		}
		bool sotto = scelta_sotto(dc, v, rt);
		if (v.d.tipo == PntVoceTipo::Lista)
			fondo = disegna_lista(dc, i, rt.left, lista.right - pnt_s(4), rt.bottom + pnt_s(2));
		else if (v.d.tipo == PntVoceTipo::Pezzo && v.d.pezzo_disegna != nullptr) {
			g_pezzo = static_cast<int>(i);
			fondo = v.d.pezzo_disegna(dc, rt.left, lista.right - pnt_s(4), rt.bottom + pnt_s(2), g_campo == g_pezzo);
			g_pezzo = -1;
		}
		else if (sotto)
			fondo = disegna_scelte_sotto(dc, i, tit.left, lista.right - pnt_s(4), rt.bottom);
		if (v.d.aiuto != nullptr) {
			RECT ra = { tit.left, fondo - pnt_s(3), lista.right - pnt_s(4), fondo - pnt_s(3) + pnt_s(18) };
			if (v.d.tipo == PntVoceTipo::Lista || v.d.tipo == PntVoceTipo::Pezzo || sotto)
				ra = { rt.left, fondo + pnt_s(4), lista.right - pnt_s(4), fondo + pnt_s(4) + pnt_s(18) };
			fondo = scrivi_aiuto(dc, ra, v.d.aiuto, lista.top, lista.bottom);
		}
		if (const char* rosso = v.d.avviso ? v.d.avviso() : nullptr) {
			RECT ra = { tit.left, fondo, lista.right - pnt_s(4), fondo + pnt_s(18) };
			fondo = scrivi_aiuto(dc, ra, rosso, lista.top, lista.bottom, PntColore::Rosso);
		}
		if (!accanto) {
			y = fondo + pnt_s(4);
			riga_spunta = rt;
			puo_affiancare = v.d.tipo == PntVoceTipo::Spunta && v.d.aiuto == nullptr && !v.d.accanto;
		} else {
			puo_affiancare = false;
		}
	}
	if (ricerca && trovate == 0) {
		RECT t = { lista.left, y, lista.right, y + pnt_s(24) };
		pnt_scrivi(dc, t, "No settings match.", tema_spento(), pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
		y = t.bottom;
	}
	RestoreDC(dc, salvato);
	g_clip = nullptr;
	pnt_ritaglio(nullptr);
	float alto = (y - y0) / S(), visto = (lista.bottom - lista.top) / S();
	g_scorri_max = std::max(0.0f, alto - visto + 8);
	g_scorri = std::min(std::max(g_scorri, 0.0f), g_scorri_max);
	if (g_scorri_max > 0) {
		RECT bar = { lista.right + pnt_s(3), lista.top, lista.right + pnt_s(7), lista.bottom };
		pnt_riempi(dc, bar, tema_colore(PntColore::Pannello));
		int h = lista.bottom - lista.top;
		int hc = std::max(pnt_s(30), static_cast<int>(h * visto / (alto + 8)));
		int yc = lista.top + static_cast<int>((h - hc) * (g_scorri / g_scorri_max));
		RECT c = { bar.left, yc, bar.right, yc + hc };
		pnt_riempi(dc, c, tema_colore(PntColore::Bordo));
	}

	// --- Piede: reset della scheda, stato, tasto ---
	{
		const char* t = g_reset_conferma ? "Sure? Reset" : "Reset this tab";
		int w = pnt_larghezza_testo(dc, t, pnt_font(13, true)) + pnt_s(28);
		RECT b = { piede.left, piede.top, piede.left + w, piede.bottom };
		tema_bottone(dc, b, t, ricerca ? PntStato::Spento : sopra(Z_RESET) ? PntStato::Sopra : PntStato::Normale, g_reset_conferma);
		if (!ricerca)
			aggiungi(Z_RESET, b);
		RECT st = { b.right + pnt_s(12), piede.top, piede.right, piede.bottom };
		if (!g_stato.empty() && static_cast<int>(g_stato_fine - GetTickCount()) > 0) {
			pnt_scrivi(dc, st, g_stato.c_str(), g_stato_errore ? tema_colore(PntColore::Arancio) : tema_colore(PntColore::Verde), pnt_font(13, false),
			           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		} else {
			int tasto = pnt_impostazione("tasto_impostazioni");
			const char* aiuto = tasto == 0 ? "Alt+N or @settings opens this window" : tasto == 1 ? "Ctrl+Alt+N or @settings opens this window"
			                                                                       : "@settings opens this window";
			pnt_scrivi(dc, st, aiuto, tema_colore(PntColore::Debole), pnt_font(12, false), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
		}
	}
	tema_angolo(dc, f);
	RECT ang = { f.right - pnt_s(18), f.bottom - pnt_s(18), f.right, f.bottom };
	aggiungi(Z_ANGOLO, ang);
	disegna_suggerimenti(dc, f);
	if (g_campo >= 0 && g_voci[g_campo].d.tipo == PntVoceTipo::Pezzo && g_voci[g_campo].d.pezzo_sopra != nullptr) {
		g_pezzo = g_campo; // le sue aree sono le ultime: prendono il clic
		g_voci[g_campo].d.pezzo_sopra(dc, g_pagina, f);
		g_pezzo = -1;
	}
}

// --- Finestra: azioni ----------------------------------------------------------------------------------------------

void apri(const char* scheda)
{
	if (!g_aperta)
		leggi_finestra();
	g_aperta = true;
	g_fuoco = true;
	g_reset_conferma = false;
	// @settings <scheda>: senza spazi, maiuscole e simboli, anche solo l'inizio ("@settings skill" = Skill Effects)
	if (scheda != nullptr && scheda[0] != '\0') {
		auto lettere = [](const char* t) {
			std::string o;
			for (; *t; ++t)
				if (isalnum(static_cast<unsigned char>(*t)))
					o += static_cast<char>(tolower(static_cast<unsigned char>(*t)));
			return o;
		};
		std::string cerca = lettere(scheda);
		std::string trovata;
		for (const std::string& s : schede()) {
			std::string n = lettere(s.c_str());
			if (n == cerca) {
				trovata = s;
				break;
			}
			if (trovata.empty() && !cerca.empty() && n.compare(0, cerca.size(), cerca) == 0)
				trovata = s;
		}
		if (!trovata.empty()) {
			g_scheda = trovata;
			g_scorri = 0;
			g_cerca.clear();
		}
	}
	pnt_ridisegna();
}

void chiudi()
{
	if (!g_aperta)
		return;
	if (g_slitta >= 0)
		salva(static_cast<size_t>(g_slitta));
	g_slitta = -1;
	g_aperta = g_fuoco = g_trascina = g_ridimensiona = false;
	g_campo = CAMPO_NESSUNO;
	salva_finestra();
	pnt_ridisegna();
}

void valore_slitta(int x)
{
	Voce& v = g_voci[g_slitta];
	if (g_slitta_scala) {
		// si sceglie il valore il cui pallino, alla sua scala, cade piu' vicino al mouse
		int passo = std::max(1, v.d.passo), migliore = v.valore;
		float dist = 1e9f;
		for (int val = v.d.minimo; val <= v.d.massimo; val += passo) {
			float s = val / 100.0f;
			float fr = static_cast<float>(val - v.d.minimo) / std::max(1, v.d.massimo - v.d.minimo);
			float d = std::fabs(g_anc_x + fr * g_anc_w * s - x);
			if (d < dist) {
				dist = d;
				migliore = val;
			}
		}
		imposta_locale(static_cast<size_t>(g_slitta), migliore);
		float s = migliore / 100.0f;
		g_x = (g_anc_x - g_anc_ox * s) / s;
		g_y = (g_anc_y - g_anc_oy * s) / s;
		return;
	}
	int w = std::max<int>(1, g_slitta_r.right - g_slitta_r.left - pnt_s(16));
	float fr = std::min(1.0f, std::max(0.0f, static_cast<float>(x - g_slitta_r.left - pnt_s(8)) / w));
	int passo = std::max(1, v.d.passo);
	int val = v.d.minimo + static_cast<int>((fr * (v.d.massimo - v.d.minimo)) / passo + 0.5f) * passo;
	if (v.d.tacche.size() > 1)
		val = v.d.tacche[static_cast<size_t>(fr * (v.d.tacche.size() - 1) + 0.5f)];
	imposta_locale(static_cast<size_t>(g_slitta), val);
}

void clic(const Area* a, int x)
{
	if (a->z != Z_RESET)
		g_reset_conferma = false;
	for (size_t i = 0; i < g_voci.size(); ++i)
		if (!(a->z == Z_SVUOTA && a->voce == static_cast<int>(i)))
			g_voci[i].svuota_conferma = false;
	if (a->z != Z_CERCA && a->z != Z_CAMPO && a->z != Z_AGGIUNGI && a->z != Z_SUGG && a->z != Z_PEZZO)
		g_campo = CAMPO_NESSUNO;
	if (a->z != Z_SUGG)
		g_sugg_scelta = -1;
	switch (a->z) {
		case Z_CHIUDI: chiudi(); break;
		case Z_CERCA: g_campo = CAMPO_CERCA; break;
		case Z_CERCA_VIA:
			g_cerca.clear();
			g_scorri = 0;
			break;
		case Z_SCHEDA:
			if (a->voce >= 0 && a->voce < static_cast<int>(g_schede_viste.size())) {
				if (g_scheda != g_schede_viste[a->voce] || !g_cerca.empty())
					g_scorri = 0;
				g_scheda = g_schede_viste[a->voce];
				g_cerca.clear();
			}
			break;
		case Z_SPUNTA: cambia(a->voce, g_voci[a->voce].valore != 0 ? 0 : 1); break;
		case Z_SCELTA: cambia(a->voce, a->valore); break;
		case Z_MENO: cambia(a->voce, g_voci[a->voce].valore - (g_voci[a->voce].d.tipo == PntVoceTipo::Numero ? g_voci[a->voce].d.passo : 1)); break;
		case Z_PIU: cambia(a->voce, g_voci[a->voce].valore + (g_voci[a->voce].d.tipo == PntVoceTipo::Numero ? g_voci[a->voce].d.passo : 1)); break;
		case Z_SLITTA:
			g_slitta = a->voce;
			g_slitta_r = a->r;
			g_slitta_scala = strcmp(g_voci[a->voce].d.chiave, "scala_pct") == 0 && pnt_impostazione("scala_mia") != 0;
			if (g_slitta_scala) {
				RECT f = finestra();
				float s = S();
				g_anc_x = static_cast<float>(a->r.left + pnt_s(8));
				g_anc_y = static_cast<float>((a->r.top + a->r.bottom) / 2);
				g_anc_ox = (g_anc_x - f.left) / s;
				g_anc_oy = (g_anc_y - f.top) / s;
				g_anc_w = std::max(1.0f, (a->r.right - a->r.left - pnt_s(16)) / s);
			}
			valore_slitta(x);
			break;
		case Z_COLORE:
			cambia(a->voce, a->valore == -1 ? g_voci[a->voce].d.predefinito : a->valore == -2 ? g_voci[a->voce].valore : PALETTE[a->valore]);
			break;
		case Z_PULSANTE:
			if (g_voci[a->voce].d.cambiata != nullptr)
				g_voci[a->voce].d.cambiata(g_voci[a->voce].valore);
			break;
		case Z_CAMPO: g_campo = a->voce; break;
		case Z_PEZZO: {
			const PntVoce& d = g_voci[a->voce].d;
			bool fuoco = d.pezzo_clic != nullptr && d.pezzo_clic(a->valore);
			g_campo = fuoco ? a->voce : (g_campo == a->voce ? CAMPO_NESSUNO : g_campo);
			break;
		}
		case Z_SUGG: // suggerimento cliccato: si aggiunge quell'oggetto
			if (a->voce >= 0 && a->valore >= 0 && a->valore < static_cast<int>(g_sugg.size())) {
				g_voci[a->voce].testo = std::to_string(g_sugg[a->valore]);
				aggiungi_lista(a->voce);
				g_campo = a->voce;
				g_sugg_scelta = -1;
			}
			break;
		case Z_AGGIUNGI:
			aggiungi_lista(a->voce);
			g_campo = a->voce;
			break;
		case Z_TOGLI: togli_lista(a->voce, a->valore); break;
		case Z_SVUOTA:
			if (!g_voci[a->voce].svuota_conferma)
				g_voci[a->voce].svuota_conferma = true;
			else {
				g_voci[a->voce].svuota_conferma = false;
				svuota_lista(a->voce);
			}
			break;
		case Z_RESET:
			if (!g_reset_conferma) {
				g_reset_conferma = true;
				break;
			}
			g_reset_conferma = false;
			for (size_t i = 0; i < g_voci.size(); ++i) // le liste no: si svuotano con Clear all
				if (g_scheda == g_voci[i].d.scheda && g_voci[i].d.tipo != PntVoceTipo::Pulsante && !e_lista(g_voci[i]) && caricata(g_voci[i]))
					cambia(i, g_voci[i].d.predefinito);
			stato("Tab reset to the default values.");
			break;
		default: break;
	}
	pnt_ridisegna();
}

// --- Voci di base --------------------------------------------------------------------------------------------------

void voci_di_base()
{
	PntVoce v;
	v.chiave = "tasto_impostazioni";
	v.scheda = "Interface";
	v.gruppo = "Settings window";
	v.titolo = "Open the settings with";
	v.aiuto = "Keyboard shortcut for this window. @settings always works.";
	v.tipo = PntVoceTipo::Scelta;
	v.scelte = { "Alt+N", "Ctrl+Alt+N", "Only @settings" };
	pnt_voce(v);

	v = PntVoce();
	v.chiave = "scala_mia";
	v.scheda = "Interface";
	v.gruppo = "Project NT windows";
	v.titolo = "Choose the window size myself";
	v.aiuto = "Market catalog, purchase confirmation and this window. Off: the size follows the screen height.";
	pnt_voce(v);

	v = PntVoce();
	v.chiave = "scala_pct";
	v.scheda = "Interface";
	v.gruppo = "Project NT windows";
	v.titolo = "Window size";
	v.tipo = PntVoceTipo::Cursore;
	v.genitore = "scala_mia";
	v.predefinito = 100;
	v.minimo = 75;
	v.massimo = 200;
	v.passo = 5;
	v.unita = "%";
	pnt_voce(v);

	v = PntVoce();
	v.chiave = "riga_dll";
	v.scheda = "Interface";
	v.gruppo = "Project NT windows";
	v.titolo = "Show the Project NT line at the top of the screen";
	v.aiuto = "Version of the client extension and frames per second (FPS).";
	v.predefinito = 1;
	pnt_voce(v);

	v = PntVoce();
	v.chiave = "avvisi_mail";
	v.scheda = "Market";
	v.gruppo = "Favorites";
	v.titolo = "Price alert mails";
	v.aiuto = "A mail when someone sells one of your favorites at your alert price or less.";
	v.tipo = PntVoceTipo::Scelta;
	v.dove = PntSalva::Account;
	v.scelte = { "On", "Off" };
	pnt_voce(v);

	// celle.cpp: colori delle celle mentre si sceglie dove aprire il negozio
	v = PntVoce();
	v.chiave = "celle_verde";
	v.scheda = "Market";
	v.gruppo = "Choosing where to open your shop";
	v.titolo = "Free cells";
	v.tipo = PntVoceTipo::Colore;
	v.predefinito = 0x40FF60;
	pnt_voce(v);

	v.chiave = "celle_rossa";
	v.titolo = "Cells you can't use";
	v.predefinito = 0xFF4040;
	pnt_voce(v);

	if (!g_prova)
		return;
	// Scheda Test: una voce per tipo (projectnt_impostazioni.ini, [impostazioni] prova = 1)
	v = PntVoce();
	v.scheda = "Test";
	v.gruppo = "Checkboxes";
	v.chiave = "prova_padre";
	v.titolo = "Parent checkbox";
	v.aiuto = "The two below are off while this one is off.";
	pnt_voce(v);
	v.aiuto = nullptr;
	v.genitore = "prova_padre";
	v.chiave = "prova_figlio_a";
	v.titolo = "Child A";
	pnt_voce(v);
	v.chiave = "prova_figlio_b";
	v.titolo = "Child B (next to A)";
	v.accanto = true;
	pnt_voce(v);
	v = PntVoce();
	v.scheda = "Test";
	v.gruppo = "Other controls";
	v.chiave = "prova_cursore";
	v.titolo = "Slider";
	v.tipo = PntVoceTipo::Cursore;
	v.massimo = 100;
	v.passo = 5;
	v.predefinito = 50;
	v.unita = "%";
	pnt_voce(v);
	v.chiave = "prova_numero";
	v.titolo = "Number";
	v.tipo = PntVoceTipo::Numero;
	v.unita = " px";
	pnt_voce(v);
	v = PntVoce();
	v.scheda = "Test";
	v.gruppo = "Other controls";
	v.chiave = "prova_colore";
	v.titolo = "Colour";
	v.tipo = PntVoceTipo::Colore;
	v.predefinito = 0xFF8000;
	pnt_voce(v);
	v = PntVoce();
	v.scheda = "Test";
	v.gruppo = "Saved for this character";
	v.dove = PntSalva::Personaggio;
	v.chiave = "prova_pg";
	v.titolo = "Character checkbox";
	pnt_voce(v);
	v.chiave = "prova_pg_lista";
	v.titolo = "Names";
	v.tipo = PntVoceTipo::Lista;
	v.massimo = 10;
	v.aiuto = "Any text, max 10.";
	pnt_voce(v);
	v = PntVoce();
	v.scheda = "Test";
	v.gruppo = "Saved on the account";
	v.dove = PntSalva::Account;
	v.chiave = "prova_acc";
	v.titolo = "Account checkbox";
	pnt_voce(v);
	v.chiave = "prova_acc_oggetti";
	v.titolo = "Items";
	v.tipo = PntVoceTipo::Lista;
	v.lista = PntLista::Oggetti;
	v.massimo = 40;
	v.aiuto = "Type an item ID or its exact name, max 40.";
	pnt_voce(v);
}

} // namespace

// --- Registro ------------------------------------------------------------------------------------------------------

void pnt_voce(const PntVoce& d)
{
	if (d.chiave == nullptr || d.scheda == nullptr || d.titolo == nullptr || strlen(d.chiave) > CHIAVE_MAX) {
		pnt_log("impostazioni: voce non valida (%s)", d.chiave ? d.chiave : "senza chiave");
		return;
	}
	for (const char* c = d.chiave; *c; ++c)
		if (!((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '_')) {
			pnt_log("impostazioni: chiave '%s' non valida (solo a-z, 0-9, _)", d.chiave);
			return;
		}
	if (g_indice.count(d.chiave) != 0) {
		pnt_log("impostazioni: chiave '%s' registrata due volte", d.chiave);
		return;
	}
	Voce v;
	v.d = d;
	if (e_lista(v) && v.d.massimo <= 1)
		v.d.massimo = 50;
	v.valore = limita(v, d.predefinito);
	// rientrata sotto il genitore, se non e' scritto il contrario (Graphics: tutte le voci dipendono da Map lights ma
	// stanno a sinistra, in grassetto; Simone, 13/12/2026)
	if (const Voce* g = genitore(v))
		v.livello = d.rientrata ? g->livello + 1 : g->livello;
	bool cambiata = false;
	if (d.dove == PntSalva::PC || (d.dove == PntSalva::Personaggio && g_char != 0))
		cambiata = carica_locale(v);
	g_indice[d.chiave] = g_voci.size();
	g_voci.push_back(v);
	if (cambiata)
		avvisa(g_voci.back());
	if (d.dove == PntSalva::Account && g_server)
		g_richieste = 0; // voce nuova dopo l'ingresso: si richiede (vedi impostazioni_ogni_fotogramma)
}

int pnt_impostazione(const char* chiave)
{
	auto it = g_indice.find(chiave);
	return it == g_indice.end() ? 0 : g_voci[it->second].valore;
}

const std::vector<std::string>& pnt_lista(const char* chiave)
{
	auto it = g_indice.find(chiave);
	return it == g_indice.end() ? LISTA_VUOTA : g_voci[it->second].lista;
}

void pnt_imposta(const char* chiave, int valore)
{
	auto it = g_indice.find(chiave);
	if (it != g_indice.end())
		cambia(it->second, valore);
}

bool pnt_lista_cambia(const char* chiave, int azione, const std::string& valore)
{
	auto it = g_indice.find(chiave);
	if (it == g_indice.end() || !e_lista(g_voci[it->second]) || !attiva(g_voci[it->second]))
		return false;
	Voce& v = g_voci[it->second];
	auto e = std::find(v.lista.begin(), v.lista.end(), valore);
	if (azione == 1) {
		if (e != v.lista.end())
			return true;
		if (static_cast<int>(v.lista.size()) >= v.d.massimo) {
			stato(std::string(v.d.titolo) + ": the list is full (" + std::to_string(v.d.massimo) + ").", true);
			return false;
		}
		v.lista.push_back(valore);
		v.scorri = std::max(0, static_cast<int>(v.lista.size()) - RIGHE_BOX);
		lista_cambiata(v, 1, valore);
	} else if (azione == 2) {
		if (e == v.lista.end())
			return true;
		v.lista.erase(e);
		lista_cambiata(v, 2, valore);
	} else
		return false;
	pnt_ridisegna();
	return true;
}

void pnt_pezzo_area(const RECT& r, int valore)
{
	if (g_pezzo >= 0)
		aggiungi(Z_PEZZO, r, g_pezzo, valore);
}

bool pnt_pezzo_sopra(int valore)
{
	return g_pezzo >= 0 && sopra(Z_PEZZO, g_pezzo, valore);
}

void pnt_campo_testo(HDC dc, const RECT& r, const std::string& testo, const char* vuoto, bool fuoco, bool attivo)
{
	disegna_campo_testo(dc, r, testo, vuoto, fuoco, attivo);
}

bool pnt_impostazioni_server()
{
	return g_server_liste;
}

float pnt_scala_scelta()
{
	if (pnt_impostazione("scala_mia") == 0)
		return 0.0f;
	return pnt_impostazione("scala_pct") / 100.0f;
}

void impostazioni_avvio()
{
	g_prova = GetPrivateProfileIntA("impostazioni", "prova", 0, percorso_ini().c_str()) != 0;
	voci_di_base();
	pnt_log("impostazioni: %u voci, file %s%s", static_cast<unsigned>(g_voci.size()), percorso_ini().c_str(), g_prova ? " (scheda Test)" : "");
}

// --- Server --------------------------------------------------------------------------------------------------------

void impostazioni_benvenuto(uint16_t protocollo, uint32_t char_id)
{
	g_server = protocollo >= 4;
	g_server_liste = protocollo >= 5;
	g_ricevute = false;
	for (Voce& v : g_voci)
		v.caricata = false;
	g_richieste = 0;
	g_ultima_richiesta = 0;
	if (!g_server)
		pnt_log("impostazioni: server vecchio (protocollo %u), niente voci dell'account", protocollo);
	if (char_id != 0 && char_id != g_char) { // personaggio nuovo: le sue voci dal file
		g_char = char_id;
		for (Voce& v : g_voci)
			if (v.d.dove == PntSalva::Personaggio) {
				v.valore = limita(v, v.d.predefinito);
				v.lista.clear();
				carica_locale(v);
				avvisa(v);
			}
		pnt_log("impostazioni: personaggio %u", char_id);
	}
	pnt_ridisegna();
}

void impostazioni_ogni_fotogramma()
{
	if (g_aperta)
		for (const Voce& v : g_voci)
			if (v.d.tipo == PntVoceTipo::Pezzo && v.d.pezzo_fotogramma != nullptr)
				v.d.pezzo_fotogramma();
	if (!g_server || g_richieste >= 60) // due minuti senza risposta: si smette (si riprova al prossimo ingresso)
		return;
	std::vector<const Voce*> valori, liste;
	for (const Voce& v : g_voci)
		if (v.d.dove == PntSalva::Account) {
			if (!e_lista(v) && !g_ricevute)
				valori.push_back(&v);
			else if (e_lista(v) && !v.caricata && g_server_liste)
				liste.push_back(&v);
		}
	if (valori.empty() && liste.empty())
		return;
	DWORD ora = GetTickCount();
	if (g_ultima_richiesta != 0 && ora - g_ultima_richiesta < 2000)
		return;
	g_ultima_richiesta = ora == 0 ? 1 : ora;
	++g_richieste;
	if (!valori.empty())
		chiedi(CZ_IMP_CHIEDI, valori);
	if (!liste.empty())
		chiedi(CZ_IMP_LISTA_CHIEDI, liste);
}

void impostazioni_pacchetto(uint16_t tipo, const char* d, int n)
{
	if (tipo == ZC_IMP_APRI) {
		char scheda[64] = {};
		memcpy(scheda, d, std::min(n, 63));
		apri(scheda);
		return;
	}
	if (tipo == ZC_IMP_LISTA) {
		if (n < CHIAVE_MAX + 3)
			return;
		char chiave[CHIAVE_MAX + 1] = {};
		memcpy(chiave, d, CHIAVE_MAX);
		int parte = static_cast<unsigned char>(d[CHIAVE_MAX]), ultima = d[CHIAVE_MAX + 1], k = static_cast<unsigned char>(d[CHIAVE_MAX + 2]);
		if (n < CHIAVE_MAX + 3 + k * VALORE_MAX)
			return;
		auto it = g_indice.find(chiave);
		if (it == g_indice.end() || !e_lista(g_voci[it->second]) || g_voci[it->second].d.dove != PntSalva::Account)
			return;
		Voce& v = g_voci[it->second];
		if (parte == 0)
			v.in_arrivo.clear();
		for (int i = 0; i < k; ++i) {
			char e[VALORE_MAX + 1] = {};
			memcpy(e, d + CHIAVE_MAX + 3 + i * VALORE_MAX, VALORE_MAX);
			if (e[0] != '\0')
				v.in_arrivo.emplace_back(e);
		}
		if (ultima) {
			bool cambiata = v.in_arrivo != v.lista;
			v.lista.swap(v.in_arrivo);
			v.in_arrivo.clear();
			v.caricata = true;
			if (cambiata)
				avvisa(v);
			pnt_ridisegna();
		}
		return;
	}
	if (tipo != ZC_IMP_VALORI || n < 1)
		return;
	int k = static_cast<unsigned char>(d[0]);
	if (n < 1 + k * (CHIAVE_MAX + 4))
		return;
	for (int i = 0; i < k; ++i) {
		char chiave[CHIAVE_MAX + 1] = {};
		memcpy(chiave, d + 1 + i * (CHIAVE_MAX + 4), CHIAVE_MAX);
		int32_t diff;
		memcpy(&diff, d + 1 + i * (CHIAVE_MAX + 4) + CHIAVE_MAX, 4);
		auto it = g_indice.find(chiave);
		if (it == g_indice.end())
			continue;
		Voce& v = g_voci[it->second];
		if (v.d.dove != PntSalva::Account || e_lista(v))
			continue;
		int nuovo = limita(v, v.d.predefinito + diff);
		if (nuovo != v.valore) {
			v.valore = nuovo;
			avvisa(v);
		}
	}
	if (!g_ricevute)
		pnt_log("impostazioni: arrivate %d voci dell'account", k);
	g_ricevute = true;
	pnt_ridisegna();
}

// --- Finestra (interfaccia.cpp) ------------------------------------------------------------------------------------

void impostazioni_apri(const char* scheda)
{
	apri(scheda);
}

bool impostazioni_tasto_apri(UINT msg, WPARAM wp, LPARAM lp)
{
	if (msg == WM_SYSCHAR || msg == WM_SYSKEYUP) {
		bool preso = g_tasto_preso && (wp == 'n' || wp == 'N' || wp == 14);
		if (msg == WM_SYSKEYUP && wp == 'N')
			g_tasto_preso = false;
		return preso && msg == WM_SYSCHAR;
	}
	if (wp != 'N' || (lp & (1 << 30)) != 0) // solo la prima pressione, non la ripetizione
		return false;
	bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0, ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0,
	     shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
	int tasto = pnt_impostazione("tasto_impostazioni");
	bool ok = (tasto == 0 && alt && !ctrl && !shift) || (tasto == 1 && alt && ctrl && !shift);
	if (!ok)
		return false;
	g_tasto_preso = true;
	if (g_aperta)
		chiudi();
	else
		apri(nullptr);
	return true;
}

bool impostazioni_aperta()
{
	return g_aperta;
}

bool impostazioni_rect(RECT& r)
{
	if (!g_aperta)
		return false;
	r = finestra();
	return true;
}

bool impostazioni_cursore()
{
	return g_aperta && g_slitta >= 0 && !g_trascina && !g_ridimensiona;
}

bool impostazioni_trascinata()
{
	return g_aperta && (g_trascina || g_ridimensiona || g_slitta >= 0);
}

void impostazioni_disegna(HDC dc)
{
	if (g_aperta)
		disegna(dc);
}

bool impostazioni_sopra(int x, int y)
{
	if (!g_aperta)
		return false;
	if (g_trascina || g_ridimensiona || g_slitta >= 0)
		return true;
	return area_in(x, y) != nullptr;
}

bool impostazioni_mouse(UINT msg, int x, int y, WPARAM wp)
{
	if (!g_aperta)
		return false;
	if (msg == WM_MOUSEMOVE) {
		g_hover_x = x;
		g_hover_y = y;
		float s = S();
		if (g_trascina) {
			g_x = g_presa_fx + (x - g_presa_x) / s;
			g_y = g_presa_fy + (y - g_presa_y) / s;
		} else if (g_ridimensiona) {
			g_w = std::max(W_MIN, g_presa_w + (x - g_presa_x) / s);
			g_h = std::max(H_MIN, g_presa_h + (y - g_presa_y) / s);
		} else if (g_slitta >= 0 && x > -10000) {
			valore_slitta(x);
		}
		return false;
	}
	if (msg == WM_LBUTTONUP && g_slitta >= 0) { // fine del trascinamento del cursore: ora si salva
		size_t i = static_cast<size_t>(g_slitta);
		g_slitta = -1;
		if (g_slitta_scala) {
			g_slitta_scala = false;
			g_scala_prima = static_cast<float>(g_voci[i].valore) / 100.0f; // la posizione e' gia' giusta per questa scala
			salva_finestra();
		}
		salva(i);
		return true;
	}
	if (msg == WM_LBUTTONUP && (g_trascina || g_ridimensiona)) {
		g_trascina = g_ridimensiona = false;
		salva_finestra();
		return true;
	}
	const Area* a = area_in(x, y);
	if (a == nullptr)
		return false;
	if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
		g_fuoco = true;
		if (a->z == Z_TITOLO) {
			g_trascina = true;
			g_campo = CAMPO_NESSUNO;
		} else if (a->z == Z_ANGOLO) {
			g_ridimensiona = true;
		} else {
			clic(a, x);
		}
		g_presa_x = x;
		g_presa_y = y;
		g_presa_fx = g_x;
		g_presa_fy = g_y;
		g_presa_w = g_w;
		g_presa_h = g_h;
	} else if (msg == WM_MOUSEWHEEL) {
		short giri = static_cast<short>(HIWORD(wp));
		int su = giri > 0 ? 1 : -1;
		// la rotella non cambia mai i valori (si cambierebbero per sbaglio scorrendo la pagina); un riquadro di una lista
		// la prende solo se ha ancora righe da scorrere in quella direzione, altrimenti scorre la pagina
		Voce* box = (a->z == Z_BOX || a->z == Z_TOGLI) && a->voce >= 0 ? &g_voci[a->voce] : nullptr;
		int box_max = box != nullptr ? std::max(0, static_cast<int>(box->lista.size()) - RIGHE_BOX) : 0;
		if (box != nullptr && ((su > 0 && box->scorri > 0) || (su < 0 && box->scorri < box_max))) {
			box->scorri -= su;
		} else if (a->z == Z_SCHEDA || a->z == Z_COLONNA) {
			g_scorri_sx = std::min(std::max(g_scorri_sx - su * 50.0f, 0.0f), g_scorri_sx_max);
		} else {
			g_scorri = std::min(std::max(g_scorri - giri / 120.0f * 60.0f, 0.0f), g_scorri_max);
		}
		pnt_ridisegna();
	}
	return true; // sopra la finestra: niente al gioco
}

void impostazioni_clic_fuori(UINT msg)
{
	if (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN) {
		if (g_campo != CAMPO_NESSUNO || g_reset_conferma)
			pnt_ridisegna(impostazioni_disegna);
		g_fuoco = false;
		g_reset_conferma = false;
		g_campo = CAMPO_NESSUNO;
	}
}

bool impostazioni_tasto(UINT msg, WPARAM wp, LPARAM)
{
	if (!g_aperta || !g_fuoco)
		return false;
	if (g_campo == CAMPO_NESSUNO) {
		if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {
			chiudi();
			return true;
		}
		return false; // gli altri tasti vanno al gioco
	}
	if (g_campo >= 0 && g_voci[g_campo].d.tipo == PntVoceTipo::Pezzo) { // i tasti al pezzo
		if (g_voci[g_campo].d.pezzo_tasto == nullptr || !g_voci[g_campo].d.pezzo_tasto(msg, wp))
			g_campo = CAMPO_NESSUNO;
		pnt_ridisegna();
		return true;
	}
	// Si scrive in un campo: la ricerca o il campo di una lista
	std::string& t = g_campo == CAMPO_CERCA ? g_cerca : g_voci[g_campo].testo;
	size_t massimo = g_campo == CAMPO_CERCA ? 40 : VALORE_MAX;
	if (msg == WM_KEYDOWN) {
		if (wp == VK_BACK && !t.empty()) {
			t.pop_back();
			g_sugg_scelta = -1;
			if (g_campo == CAMPO_CERCA)
				g_scorri = 0;
		} else if ((wp == VK_DOWN || wp == VK_UP) && g_campo >= 0 && g_campo == g_sugg_voce && !g_sugg.empty()) {
			int n = static_cast<int>(g_sugg.size());
			g_sugg_scelta = wp == VK_DOWN ? std::min(g_sugg_scelta + 1, n - 1) : std::max(g_sugg_scelta - 1, -1);
		} else if (wp == VK_RETURN && g_campo >= 0) {
			if (g_campo == g_sugg_voce && g_sugg_scelta >= 0 && g_sugg_scelta < static_cast<int>(g_sugg.size()))
				t = std::to_string(g_sugg[g_sugg_scelta]); // la riga scelta con le frecce
			g_sugg_scelta = -1;
			aggiungi_lista(static_cast<size_t>(g_campo));
		} else if (wp == VK_ESCAPE) {
			if (!t.empty())
				t.clear();
			else
				g_campo = CAMPO_NESSUNO;
		}
	} else if (msg == WM_CHAR && wp >= 32 && wp < 256 && wp != '|' && t.size() < massimo) {
		t += static_cast<char>(wp);
		g_sugg_scelta = -1;
		if (g_campo == CAMPO_CERCA)
			g_scorri = 0;
	}
	pnt_ridisegna();
	return true; // mentre si scrive nessun tasto va al gioco
}

void impostazioni_chiudi()
{
	chiudi();
}
