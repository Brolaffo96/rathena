// Project NT: finestra del catalogo del mercato (al posto della ricerca universale di Gravity).
//
// Lato server: src/custom/projectnt_mercato.cpp (catalogo_dll), pacchetti in src/custom/projectnt_dll.hpp.
// - Si apre dal server (@market, NPC Market Catalog): ZC_CAT_APRI.
// - Mentre si scrive: suggerimenti con icona presi dalla tabella degli oggetti del client (oggetti.cpp), con il numero
//   di negozi chiesto al server (CZ_CAT_CONTA -> ZC_CAT_CONTE).
// - Ricerca: CZ_CAT_CERCA con gli id; il server risponde con le pagine (ZC_CAT_RISULTATI, 10 righe, ordine casuale).
// - "Open shop": CZ_CAT_NEGOZIO, il server apre la finestra del Vending a distanza; il catalogo si riduce a una barra
//   (si riapre cliccandola). Dal catalogo non si compra mai direttamente; la conferma e' in conferma.cpp.
// Decisioni di Simone (04/12/2026): viste Simple (predefinita) e Advanced, ordine sempre casuale, mai il prezzo piu'
// basso. Dal 05/12/2026 nei risultati nessun prezzo di riferimento (niente prezzo abituale, % e "Good price"): chi
// vede la mediana sa che meta' delle offerte costa meno e continua a sfogliare invece di comprare.
// Fase 2 (05/12/2026): filtri nella vista Advanced (tipo, tipo d'arma, classe, raffinamento, carte, prezzo)
// mandati in coda a CZ_CAT_CERCA; Price history di un oggetto (clic su una riga o sulla scheda): CZ_CAT_STORIA ->
// ZC_CAT_STORIA, con prezzo abituale, pezzi in vendita e venduti, grafico del prezzo medio (linea) e dei venduti (barre).
// Disposizione come la seconda bozza approvata da Simone: schede Buy / Sell to stores / Price history / My shops in
// alto, ricerca con gli zeny, filtri in una colonna a sinistra (solo Advanced); righe su due linee (oggetto, carte,
// quantita' / negozio, citta', ore rimaste) con il prezzo.
// Price history (scheda a parte, 05/12/2026): si cerca un oggetto, se e' un equipaggiamento raffinabile si sceglie il
// raffinamento (+0..+10) dalla tendina; le vendite con carte non contano (il server le conta a parte), solo i giorni
// fino a ieri (mai le vendite di oggi), niente prezzo delle offerte di adesso.
// Parte B (05/12/2026): preferiti (stellina accanto a Search = lista; stelline sui suggerimenti, sulle offerte e nella
// Price history; max 20 per account, nel database del server: CZ/ZC_CAT_PREFERITI) e scheda My shops (i negozi
// dell'account con oggetti, tempo rimasto, Edit e Close: CZ/ZC_CAT_MIEI).
#include "projectnt.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_set>
#include <unordered_map>
#include <vector>

namespace {

// Tipi dei pacchetti (uguali in projectnt_dll.hpp)
const uint16_t CZ_CAT_CERCA = 3, CZ_CAT_PAGINA = 4, CZ_CAT_NEGOZIO = 5, CZ_CAT_CONTA = 6, CZ_CAT_STORIA = 7,
               CZ_CAT_ABITUALI = 8, CZ_CAT_PREFERITI = 9, CZ_CAT_MIEI = 10, CZ_CAT_APRI = 15, CZ_CAT_COMPRABILI = 16;
const uint16_t ZC_CAT_APRI = 5, ZC_CAT_RISULTATI = 6, ZC_CAT_CONTE = 7, ZC_CAT_AVVISO = 8, ZC_CAT_STORIA = 9, ZC_CAT_ZENY = 10,
               ZC_CAT_COMPRABILI = 11, ZC_CAT_ABITUALI = 12, ZC_CAT_PREFERITI = 13, ZC_CAT_MIEI = 14;

// Tipi dei filtri (bit, uguali al server: F_ARMA, ...)
struct Tipo {
	const char* nome;
	uint8_t bit;
};
const Tipo TIPI[] = { { "All", 0 }, { "Weapon", 1 }, { "Armor", 2 }, { "Costume", 4 }, { "Card", 8 }, { "Usable", 16 },
                      { "Ammo", 32 }, { "Misc", 64 } };
const int N_TIPI = static_cast<int>(sizeof(TIPI) / sizeof(TIPI[0]));
// Sell to stores: un buying store compra solo oggetti impilabili (flag BuyingStore), niente equipaggiamenti
const int TIPI_VENDITA[] = { 0, 4, 5, 6, 7 }; // All, Card, Usable, Ammo, Misc
// Campi di testo: 0 ricerca, 1 prezzo minimo, 2 prezzo massimo, 3 carta, 4 raffinamento minimo, 5 raffinamento massimo
const int N_CAMPI = 6;
const int ORDINE_CAMPI[N_CAMPI] = { 0, 4, 5, 3, 1, 2 }; // Tab: nell'ordine in cui si vedono
// Tipi d'arma (bit = 1 << weapon_type del server; 0 = tutte)
struct Arma {
	const char* nome;
	uint32_t bit;
};
const Arma ARMI[] = { { "All", 0 }, { "Dagger", 1u << 1 }, { "Sword", (1u << 2) | (1u << 3) }, { "Spear", (1u << 4) | (1u << 5) },
                      { "Axe", (1u << 6) | (1u << 7) }, { "Mace", (1u << 8) | (1u << 9) }, { "Staff", (1u << 10) | (1u << 23) },
                      { "Bow", 1u << 11 }, { "Knuckle", 1u << 12 }, { "Instrument", 1u << 13 }, { "Whip", 1u << 14 },
                      { "Book", 1u << 15 }, { "Katar", 1u << 16 }, { "Gun", 0x1fu << 17 }, { "Huuma", 1u << 22 } };
const int N_ARMI = static_cast<int>(sizeof(ARMI) / sizeof(ARMI[0]));
const char* const MODI_CARTE[] = { "Any", "With cards", "No cards" };
const uint32_t ICONA_TITOLO = 7444; // Treasure Box (scelta di Simone il 05/12/2026): icona accanto a "Market Catalog" (predefinita)

// Icona del titolo: [catalogo] icona = <id oggetto> in projectnt.ini (riletta ogni 2 secondi, per provarne altre)
uint32_t icona_titolo()
{
	static uint32_t id = ICONA_TITOLO;
	static DWORD letta = 0;
	if (letta != 0 && GetTickCount() - letta < 2000)
		return id;
	letta = GetTickCount();
	char percorso[MAX_PATH];
	DWORD n = GetModuleFileNameA(nullptr, percorso, MAX_PATH);
	while (n > 0 && percorso[n - 1] != '\\' && percorso[n - 1] != '/')
		--n;
	percorso[n] = '\0';
	strcat_s(percorso, "projectnt.ini");
	UINT v = GetPrivateProfileIntA("catalogo", "icona", ICONA_TITOLO, percorso);
	id = v > 0 ? v : ICONA_TITOLO;
	return id;
}
const DWORD ATTESA_MAX = 6000; // ms: se la risposta non arriva si smette di aspettare

#pragma pack(push, 1)
struct Riga {
	uint32_t npc_id, store_id, nameid;
	uint16_t amount;
	uint32_t price;
	uint8_t refine, grade;
	uint32_t card[4];
	uint32_t abituale;
	uint16_t negozi;
	char mappa[16];
	int16_t x, y;
	uint16_t minuti;
	char titolo[35];
	uint8_t tipo;        // tipo dell'oggetto per il client (finestra delle informazioni, tasto destro)
	uint32_t posizione;  // posizione dell'equipaggiamento (confronto con quello indossato)
	char nome[24];
	uint32_t fee;        // costo a distanza da dove si trova il giocatore (0 sulla stessa mappa)
	uint8_t qui;         // 1 = negozio sulla mappa del giocatore (si compra di persona, nell'inventario)
	uint8_t riserva[3];
};
#pragma pack(pop)
static_assert(sizeof(Riga) == 136, "riga del catalogo: 136 byte come nel server");

// Colori: dal tema (tema.cpp, [tema] in projectnt.ini)
#define C_TESTO tema_colore(PntColore::Testo)
#define C_DEBOLE tema_colore(PntColore::Debole)
#define C_ACCENTO tema_colore(PntColore::Accento)
#define C_VERDE tema_colore(PntColore::Verde)
#define C_ARANCIO tema_colore(PntColore::Arancio)
#define C_ROSSO tema_colore(PntColore::Rosso)

enum Zona {
	Z_NIENTE, Z_TITOLO, Z_CHIUDI, Z_RIDUCI, Z_FILTRI_APRI, Z_BUY, Z_SELL, Z_CAMPO, Z_CERCA,
	Z_SUGG, Z_APRI, Z_RIGA, Z_PREC, Z_SUCC, Z_ANGOLO, Z_BARRA, Z_FINESTRA,
	Z_TIPO, Z_FILTRO, Z_CLASSE, Z_PULISCI, // filtri (Z_FILTRO: indice = campo 1..5)
	Z_STORIA, Z_INDIETRO, Z_GIORNI, Z_GIORNO,                        // schede Price history / Offers (Z_INDIETRO)
	Z_ARMA, Z_MODO_CARTE,
	Z_LISTA, Z_LPREC, Z_LSUCC, Z_RAFF_APRI, Z_RAFF,                  // Price history: oggetti trovati, tendina del refine
	Z_PREF, Z_STELLA_SUGG, Z_STELLA_RIGA, Z_STELLA_STORIA,            // preferiti: pulsante accanto a Search, stelline
	Z_PREF_OFFERTE, Z_PREF_STORIA, Z_PREF_TOGLI, Z_PPREC, Z_PSUCC,    // lista dei preferiti
	Z_AVVISO, Z_AVVISO_CAMPO, Z_AVVISO_OK, Z_AVVISO_TOGLI,           // avviso di prezzo di un preferito
	Z_MIEI, Z_MIEI_MODIFICA, Z_MIEI_CHIUDI, Z_MPREC, Z_MSUCC,         // scheda My shops
	Z_MIEI_OGGETTO, Z_MIEI_RIGA,                                      // slot di un oggetto (suggerimento), riga della lista
	Z_DOVE                                                            // filtro Where: Anywhere / On this map
};
struct Area {
	Zona z;
	int indice;
	RECT r;
};

struct Conta {
	uint16_t negozi = 0;
	uint32_t pezzi = 0;
	DWORD quando = 0;
};

// Stato
bool g_aperto = false, g_ridotto = false;
// Vista Simple tolta il 05/12/2026 (Simone: "non serve"): il catalogo e' sempre nella vista Advanced.
const bool g_avanzata = true;
bool g_filtri_chiusi = false; // colonna dei filtri chiusa con il pulsante sulla linea di separazione
int g_scheda = 0; // 0 Buy, 1 Sell to stores
float g_x = -1, g_y = -1, g_w = 960, g_h = 680; // posizione e misure (senza scala)
bool g_posizionata = false; // g_x, g_y validi (altrimenti al centro)
float g_scala_prima = 0;     // scala dell'ultimo disegno (se cambia, l'angolo in alto a sinistra resta fermo)
float g_h_filtri = 0; // altezza minima perche' la colonna dei filtri ci stia (senza scala), 0 = nessuna
std::string g_testo;
size_t g_cursore = 0;
bool g_fuoco = false;
int g_campo = 0;                       // campo con il fuoco (vedi N_CAMPI)
std::string g_filtro[N_CAMPI];         // testo dei campi dei filtri (indice 0 non usato: e' g_testo)
size_t g_filtro_cur[N_CAMPI] = {};
uint8_t g_tipi = 0;                    // 0 = tutti
bool g_classe = false;                 // Usable by: "My job"
uint32_t g_armi = 0;                   // tipi d'arma (solo con Weapon scelto)
int g_modo_carte = 0;                  // 0 Any, 1 With cards, 2 Free slots
int64_t g_zeny = -1;                   // zeny del personaggio (ZC_CAT_ZENY), -1 = non ancora arrivati
bool g_in_citta = true;                // il personaggio e' in una citta' (ZC_CAT_ZENY): fuori, niente vendite a buying store lontani
bool g_qui = false;                    // Where: "On this map" (solo i negozi della mappa dove si e')
bool g_ha_cercato = false;
bool g_filtri_cambiati = false;        // i filtri valgono alla prossima ricerca (niente ricerche automatiche)
DWORD g_attesa_da = 0;
std::string g_filtri_usati;            // filtri dell'ultima ricerca (descrizione), "" = nessuno

// Price history
struct Storia {
	uint32_t nameid = 0;
	int giorni = 7;
	uint32_t abituale = 0, in_vendita = 0, venduti = 0, medio = 0;
	uint16_t negozi = 0, vendite = 0;
	int raff = 255;          // raffinamento della storia, 255 = oggetto non raffinabile
	uint32_t con_carte = 0;  // pezzi venduti con carte (non contati)
	std::vector<std::pair<uint32_t, uint32_t>> per_giorno; // (prezzo medio, pezzi), dal piu' vecchio a oggi
	time_t ricevuta = 0;
};
bool g_storia_aperta = false, g_storia_pronta = false; // g_storia_aperta = scheda Price history
int g_storia_raff = 255;                    // raffinamento chiesto (255 = quello predefinito del server)
bool g_raff_tendina = false;                // tendina del refine aperta
RECT g_raff_rect = {};                      // pulsante della tendina (per disegnarla sopra a tutto)
std::vector<const PntOggetto*> g_storia_lista; // oggetti trovati nella scheda Price history
std::string g_storia_testo;                 // testo cercato per quella lista
int g_storia_lista_pag = 0;
uint32_t g_storia_id = 0;
int g_storia_giorni = 7;
Storia g_storia;
std::vector<const PntOggetto*> g_sugg;
int g_sugg_sel = -1;
bool g_sugg_aperti = false;
std::string g_sugg_testo;       // testo per cui sono calcolati
bool g_sugg_vecchi = false;     // da ricalcolare (lista dei vendibili arrivata) senza aprire la tendina
DWORD g_ultima_battuta = 0;
std::unordered_map<uint64_t, Conta> g_conte; // (scheda << 32) | id
std::unordered_set<uint32_t> g_comprabili; // oggetti che un buying store puo' comprare (ZC_CAT_COMPRABILI)
bool g_comprabili_pronti = false;
std::vector<uint32_t> g_cercato;  // id dell'ultima ricerca
uint32_t g_scelto_id = 0;         // oggetto scelto dai suggerimenti (o da una riga): finche' il campo ha il suo nome
std::string g_scelto_testo;       // si cerca proprio quello, non tutti gli oggetti con lo stesso nome (Knife [3] / [4])
std::string g_cercato_nome;       // nome mostrato (oggetto unico) o testo cercato
std::vector<Riga> g_righe;
int g_pagina = 0, g_pagine = 0, g_totale = 0, g_scheda_risultati = 0;
bool g_attesa = false;
// Ricerca da rifare (cambio scheda, riapertura): il server accetta una ricerca al secondo (DLL_PAUSA), quindi si
// manda appena possibile; intanto si vedono i risultati di prima della scheda, ma "Open" aspetta quelli nuovi
// (il server ricorda solo l'ultima ricerca: aprire un negozio di un'altra ricerca non funzionerebbe).
DWORD g_ultimo_invio = 0;      // ultima ricerca mandata
DWORD g_cerca_dopo = 0;        // != 0: ricerca da mandare da questo momento
bool g_risultati_vecchi = false; // risultati mostrati non ancora rifatti sul server
const DWORD PAUSA_RICERCHE = 1100; // ms, un po' piu' di DLL_PAUSA del server (1000)
std::string g_stato;
COLORREF g_stato_colore = 0; // impostato da stato()
DWORD g_stato_fine = 0;
std::unordered_map<uint64_t, uint32_t> g_abituali; // (nameid << 8 | raffinamento) -> mediana delle vendite, per la conferma
// Le mediane contano le vendite fino a ieri: cambiano solo a mezzanotte del server. Si chiedono una volta al giorno per
// oggetto (anche 0 = nessuna vendita resta in memoria); a mezzanotte (ora unix mandata dal server) si svuota tutto.
time_t g_abituali_scadenza = 0;

uint64_t chiave_abituale(uint32_t nameid, int raff)
{
	return (static_cast<uint64_t>(nameid) << 8) | static_cast<uint8_t>(raff >= 0 && raff <= 20 ? raff : 0);
}

// Preferiti (ZC_CAT_PREFERITI): raff 255 = oggetto non raffinabile
struct Preferito {
	uint32_t nameid = 0;
	uint8_t raff = 255;
	uint32_t mediana = 0, venduti = 0, in_vendita = 0; // vendite: 7 giorni fino a ieri, senza carte
	uint16_t negozi = 0;
	uint32_t soglia = 0; // avviso di prezzo: mail quando e' in vendita a questo prezzo o meno (0 = nessuno)
};
const size_t PREFERITI_MAX = 20;
const int AVVISI_MAX = 5; // avvisi di prezzo per account (uguale al server)
std::vector<Preferito> g_preferiti;
bool g_preferiti_pronti = false;
bool g_pref_aperti = false; // vista con la lista dei preferiti (pulsante con la stella accanto a Search)
int g_pref_pag = 0;
int g_avviso_k = -1;        // preferito di cui si sta scrivendo l'avviso di prezzo (-1 = nessuno)
std::string g_avviso_testo; // cifre scritte

// My shops (ZC_CAT_MIEI)
struct OggettoMio {
	uint32_t nameid;
	uint8_t refine;
	bool carte;
	uint16_t quanti;
	uint32_t prezzo;
};
struct NegozioMio {
	uint32_t id = 0;
	bool acquisto = false, mio = false, qui = false; // qui = sei sulla mappa del negozio (Edit solo li')
	uint8_t stato = 0; // 0 aperto, 1 in modifica, 2 in chiusura
	uint32_t secondi = 0, budget = 0;
	DWORD ricevuto = 0;
	std::string mappa, nome, titolo;
	int16_t x = 0, y = 0;
	std::vector<OggettoMio> oggetti;
};
std::vector<NegozioMio> g_miei, g_miei_arrivo;
bool g_miei_pronti = false, g_miei_aperti = false;
DWORD g_miei_chiesti = 0, g_miei_rifai = 0;
uint32_t g_miei_conferma = 0; // negozio di cui si e' cliccato Close una volta (il secondo clic lo chiude)
// Preferito con avviso di prezzo di cui si e' cliccata la stella una volta: il secondo clic lo toglie (con l'avviso).
// (nameid << 8) | raff, 0 = nessuno. Chiesto da Simone il 05/12/2026.
uint64_t g_pref_conferma = 0;
int g_miei_pag = 0;
uint32_t g_miei_scelto = 0; // negozio scelto nella lista di My shops (id)

std::vector<Area> g_aree;
std::vector<Area> g_aree_prima; // del fotogramma prima: per l'evidenziazione sotto il mouse (si decide prima di disegnare)
int g_hover_x = -1, g_hover_y = -1;
bool g_trascina = false, g_ridimensiona = false;
int g_presa_x = 0, g_presa_y = 0;
float g_presa_w = 0, g_presa_h = 0, g_presa_fx = 0, g_presa_fy = 0;

float S()
{
	return pnt_scala();
}

RECT finestra()
{
	float s = S();
	if (g_scala_prima > 0 && s != g_scala_prima && g_posizionata) { // stessa posizione sullo schermo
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
	RECT r = { x, y, x + w, y + (g_ridotto ? pnt_s(30) : h) };
	return r;
}

void aggiungi(Zona z, const RECT& r, int indice = 0)
{
	g_aree.push_back({ z, indice, r });
}

const Area* area_in(int x, int y)
{
	for (auto i = g_aree.rbegin(); i != g_aree.rend(); ++i) // l'ultima disegnata e' sopra
		if (pnt_dentro(i->r, x, y))
			return &*i;
	return nullptr;
}

bool sopra(Zona z, int indice = 0)
{
	for (auto i = g_aree_prima.rbegin(); i != g_aree_prima.rend(); ++i)
		if (pnt_dentro(i->r, g_hover_x, g_hover_y))
			return i->z == z && i->indice == indice;
	return false;
}

void stato(const std::string& testo, COLORREF colore, int ms = 6000)
{
	g_stato = testo;
	g_stato_colore = colore;
	g_stato_fine = ms > 0 ? GetTickCount() + ms : 0;
}

// Le offerte (Buy / Sell to stores) si vedono quando non c'e' un'altra vista sopra
bool vista_offerte()
{
	return !g_storia_aperta && !g_pref_aperti && !g_miei_aperti;
}
void apri_vista(int v); // 1 preferiti, 2 My shops, 0 nessuna (sotto, con i preferiti)

std::string zeny(int64_t v)
{
	char b[40];
	pnt_numero(b, sizeof(b), v);
	return std::string(b) + " z";
}

std::string nome_oggetto(uint32_t id)
{
	const PntOggetto* o = oggetto(id);
	if (o == nullptr)
		return "Item " + std::to_string(id);
	return o->nome;
}

// Nome con gli slot: "Knife [3]" (nel campo di ricerca, per distinguere gli oggetti con lo stesso nome)
std::string nome_con_slot(uint32_t id)
{
	const PntOggetto* o = oggetto(id);
	if (o == nullptr)
		return "Item " + std::to_string(id);
	return o->slot > 0 ? o->nome + " [" + std::to_string(o->slot) + "]" : o->nome;
}

// Sell to stores: solo gli oggetti che un buying store puo' comprare (se la lista del server e' arrivata)
bool vendibile(uint32_t id)
{
	return !g_comprabili_pronti || g_comprabili.count(id) != 0;
}

std::vector<const PntOggetto*> solo_vendibili(const std::vector<const PntOggetto*>& v, size_t massimo)
{
	std::vector<const PntOggetto*> out;
	for (auto* o : v)
		if (vendibile(o->id) && out.size() < massimo)
			out.push_back(o);
	return out;
}

std::vector<const PntOggetto*> cerca_nome_sub(const std::string& testo, size_t massimo);

// Oggetti con quel nome; "Knife [3]" = solo quelli con 3 slot. Nella scheda Sell to stores solo quelli vendibili.
std::vector<const PntOggetto*> cerca_nome(const std::string& testo, size_t massimo)
{
	if (g_scheda == 1 && !g_storia_aperta)
		return solo_vendibili(cerca_nome_sub(testo, 3000), massimo);
	return cerca_nome_sub(testo, massimo);
}

std::vector<const PntOggetto*> cerca_nome_sub(const std::string& testo, size_t massimo)
{
	std::string t = testo;
	int slot = -1;
	size_t a = t.rfind('[');
	if (a != std::string::npos && t.size() > a + 2 && t.back() == ']') {
		std::string n = t.substr(a + 1, t.size() - a - 2);
		if (n.find_first_not_of("0123456789") == std::string::npos) {
			slot = atoi(n.c_str());
			t.erase(a);
			while (!t.empty() && t.back() == ' ')
				t.pop_back();
		}
	}
	if (slot < 0 || t.empty())
		return oggetti_cerca(testo.c_str(), massimo);
	std::vector<const PntOggetto*> con_slot, esatti;
	for (auto* o : oggetti_cerca(t.c_str(), 3000)) {
		if (o->slot != slot)
			continue;
		if (_stricmp(o->nome.c_str(), t.c_str()) == 0)
			esatti.push_back(o);
		if (con_slot.size() < massimo)
			con_slot.push_back(o);
	}
	return esatti.empty() ? con_slot : esatti;
}

// Nome con raffinamento e slot: "+7 Blade [4]"
std::string nome_riga(const Riga& r)
{
	std::string n;
	if (r.refine > 0)
		n = "+" + std::to_string(r.refine) + " ";
	n += nome_oggetto(r.nameid);
	const PntOggetto* o = oggetto(r.nameid);
	if (o != nullptr && o->slot > 0)
		n += " [" + std::to_string(o->slot) + "]";
	return n;
}

std::string carte_riga(const Riga& r)
{
	// card[0] speciale: 255 forgiato, 254 creato, 256 uovo di pet
	if (r.card[0] == 255 || r.card[0] == 254 || r.card[0] == 256)
		return {};
	std::string c;
	for (uint32_t id : r.card) {
		if (id == 0)
			continue;
		if (!c.empty())
			c += ", ";
		c += nome_oggetto(id);
	}
	return c;
}

std::string citta(const char* mappa)
{
	std::string m(mappa, strnlen(mappa, 16));
	if (!m.empty())
		m[0] = static_cast<char>(toupper(static_cast<unsigned char>(m[0])));
	return m;
}

std::string tempo(uint16_t minuti)
{
	if (minuti >= 60)
		return std::to_string(minuti / 60) + "h";
	return std::to_string(minuti) + "m";
}

// --- Richieste al server -------------------------------------------------------------------------------------------

uint32_t armi_effettive()
{
	return (g_tipi & 1) ? g_armi : 0; // i tipi d'arma valgono solo con Weapon scelto
}

bool filtri_attivi()
{
	if (g_tipi != 0 || g_classe || armi_effettive() != 0 || g_modo_carte != 0 || g_qui)
		return true;
	for (int k = 1; k < N_CAMPI; ++k)
		if (!g_filtro[k].empty() && (k != 3 || g_modo_carte == 1)) // il nome della carta vale solo con "With cards"
			return true;
	return false;
}

int raff_campo(int k)
{
	return g_filtro[k].empty() ? -1 : std::min(10, atoi(g_filtro[k].c_str()));
}

void filtri_cambiati()
{
	g_filtri_cambiati = true;
}

std::string numero_testo(const std::string& cifre)
{
	char b[40];
	pnt_numero(b, sizeof(b), static_cast<int64_t>(strtoull(cifre.c_str(), nullptr, 10)));
	return b;
}

// Descrizione dei filtri attivi, per la riga delle informazioni
std::string descrivi_filtri()
{
	std::string d;
	auto metti = [&](const std::string& t) { d += (d.empty() ? "" : ", ") + t; };
	if (g_tipi != 0) {
		std::string t;
		for (int k = 1; k < N_TIPI; ++k)
			if (g_tipi & TIPI[k].bit)
				t += (t.empty() ? "" : "/") + std::string(TIPI[k].nome);
		metti(t);
	}
	if (armi_effettive() != 0) {
		std::string t;
		for (int k = 1; k < N_ARMI; ++k)
			if (g_armi & ARMI[k].bit)
				t += (t.empty() ? "" : "/") + std::string(ARMI[k].nome);
		metti(t);
	}
	int r0 = raff_campo(4), r1 = raff_campo(5);
	if (r0 >= 0 || r1 >= 0)
		metti("+" + std::to_string(std::max(r0, 0)) + " to +" + std::to_string(r1 >= 0 ? r1 : 10));
	if (!g_filtro[1].empty() || !g_filtro[2].empty())
		metti((g_filtro[1].empty() ? "0" : numero_testo(g_filtro[1])) + " - " + (g_filtro[2].empty() ? "any" : numero_testo(g_filtro[2])) + " z");
	if (!g_filtro[3].empty() && g_modo_carte == 1 && g_scheda == 0)
		metti("card \"" + g_filtro[3] + "\"");
	if (g_modo_carte != 0 && g_scheda == 0)
		metti(g_modo_carte == 1 ? "with cards" : "no cards");
	if (g_classe)
		metti("my job only");
	if (g_qui)
		metti("on this map");
	return d;
}

uint32_t prezzo_campo(int k)
{
	unsigned long long v = g_filtro[k].empty() ? 0 : strtoull(g_filtro[k].c_str(), nullptr, 10);
	return static_cast<uint32_t>(std::min<unsigned long long>(v, 4000000000ULL));
}

// Carte che corrispondono al campo "Card" (nomi del client che finiscono con "Card"), al massimo 50.
std::vector<uint32_t> carte_campo()
{
	std::vector<uint32_t> c;
	if (g_filtro[3].empty())
		return c;
	if (g_filtro[3].find_first_not_of("0123456789") == std::string::npos) { // id della carta (deciso il 05/12/2026)
		uint32_t id = static_cast<uint32_t>(strtoul(g_filtro[3].c_str(), nullptr, 10));
		if (oggetto(id) != nullptr)
			c.push_back(id);
		return c;
	}
	for (auto* o : oggetti_cerca(g_filtro[3].c_str(), 3000)) {
		const std::string& n = o->nome;
		if (n.size() >= 4 && _stricmp(n.c_str() + n.size() - 4, "Card") == 0)
			c.push_back(o->id);
		if (c.size() >= 50)
			break;
	}
	return c;
}

// Ricerca: id degli oggetti e, nella vista Advanced, i filtri in coda (formato in projectnt_mercato.cpp, s_filtri_dll).
void manda_cerca(const std::vector<uint32_t>& ids)
{
	std::vector<uint8_t> d(2 + 4 * std::min<size_t>(ids.size(), 200));
	d[0] = static_cast<uint8_t>(g_scheda);
	d[1] = static_cast<uint8_t>(std::min<size_t>(ids.size(), 200));
	for (size_t k = 0; k < d[1]; ++k)
		memcpy(&d[2 + 4 * k], &ids[k], 4);
	if (g_attesa && GetTickCount() - g_attesa_da < ATTESA_MAX)
		return; // c'e' gia' una ricerca in corso
	if (g_avanzata && filtri_attivi()) {
		uint32_t pmin = prezzo_campo(1), pmax = prezzo_campo(2);
		if (pmax > 0 && pmin > pmax) {
			stato("The minimum price is higher than the maximum.", C_ARANCIO);
			return;
		}
		int rmin = std::max(0, raff_campo(4)), rmax = raff_campo(5);
		if (rmax >= 0 && rmin > rmax) {
			stato("The minimum refine is higher than the maximum.", C_ARANCIO);
			return;
		}
		std::vector<uint32_t> carte;
		bool per_nome = g_scheda == 0 && g_modo_carte == 1; // nome della carta: solo con "With cards" (e Buy)
		if (per_nome)
			carte = carte_campo();
		if (per_nome && !g_filtro[3].empty() && carte.empty()) {
			stato(oggetti_pronti() ? "No card is called \"" + g_filtro[3] + "\" (or has that ID)." : "The item list is not ready yet: try again in a moment.", C_ARANCIO);
			return;
		}
		size_t k = d.size();
		d.resize(k + 13 + 4 * carte.size());
		d[k] = g_tipi;
		d[k + 1] = static_cast<uint8_t>(rmin);
		d[k + 2] = static_cast<uint8_t>(rmax >= 0 ? rmax : 255); // 255 = nessun limite
		memcpy(&d[k + 3], &pmin, 4);
		memcpy(&d[k + 7], &pmax, 4);
		d[k + 11] = g_classe ? 1 : 0;
		d[k + 12] = static_cast<uint8_t>(carte.size());
		for (size_t c = 0; c < carte.size(); ++c)
			memcpy(&d[k + 13 + 4 * c], &carte[c], 4);
		// Parte 2: <tipi d'arma>.L <modo carte>.B <mappa>.16B
		k = d.size();
		d.resize(k + 21);
		uint32_t armi = armi_effettive();
		memcpy(&d[k], &armi, 4);
		d[k + 4] = static_cast<uint8_t>(g_scheda == 0 ? g_modo_carte : 0);
		// mappa: vuota (il filtro Where per citta' e' stato tolto il 05/12/2026; il server lo sa ancora fare)
		// Parte 3 (06/12/2026): <solo questa mappa>.B, "On this map"
		d.push_back(g_qui ? 1 : 0);
		pnt_log("catalogo: ricerca di %u oggetti con i filtri %s", static_cast<unsigned>(ids.size()), descrivi_filtri().c_str());
	} else if (ids.empty()) {
		stato(g_avanzata ? "Write the name of an item or choose a filter." : "Write the name of an item.", C_ARANCIO);
		return;
	}
	g_ha_cercato = true;
	if (g_ultimo_invio != 0 && GetTickCount() - g_ultimo_invio < PAUSA_RICERCHE && ids.data() == g_cercato.data()) {
		// troppo vicina all'ultima: il server la rifiuterebbe ("too fast"), si manda appena possibile
		g_cerca_dopo = g_ultimo_invio + PAUSA_RICERCHE;
		stato("Searching...", C_DEBOLE, 0);
		return;
	}
	if (pnt_manda(CZ_CAT_CERCA, d.data(), d.size())) {
		g_ultimo_invio = GetTickCount();
		g_cerca_dopo = 0;
		g_attesa = true;
		g_attesa_da = GetTickCount();
		g_filtri_cambiati = false;
		g_filtri_usati = g_avanzata && filtri_attivi() ? descrivi_filtri() : "";
		stato("Searching...", C_DEBOLE, 0);
	} else {
		stato("Not connected to the server.", C_ROSSO);
	}
}

void storia_apri(uint32_t id, int raff = 255);

// Tutti i filtri come all'apertura (Clear filters)
void pulisci_filtri()
{
	g_tipi = 0;
	g_classe = false;
	g_armi = 0;
	g_modo_carte = 0;
	g_qui = false;
	for (int k = 1; k < N_CAMPI; ++k) {
		g_filtro[k].clear();
		g_filtro_cur[k] = 0;
	}
}

// scelto = l'oggetto e' stato scelto adesso dai suggerimenti (clic o Invio): i filtri tornano vuoti, cosi' non
// capita di non trovare niente per colpa di filtri rimasti da prima (deciso da Simone il 05/12/2026).
void cerca_id(uint32_t id, bool scelto = false)
{
	if (scelto && g_avanzata && filtri_attivi()) {
		pulisci_filtri();
		stato("Filters cleared for the new item.", C_DEBOLE, 3000);
	}
	if (g_pref_aperti || g_miei_aperti)
		apri_vista(0);
	g_scelto_id = id;
	g_scelto_testo = nome_con_slot(id);
	if (g_storia_aperta) { // Price history: subito la storia dell'oggetto scelto
		g_testo = g_scelto_testo;
		g_cursore = g_testo.size();
		g_sugg_testo = g_testo;
		g_sugg_aperti = false;
		storia_apri(id);
		return;
	}
	g_cercato = { id };
	g_cercato_nome = g_scelto_testo;
	g_testo = g_cercato_nome;
	g_cursore = g_testo.size();
	g_sugg_testo = g_testo; // i suggerimenti restano chiusi finche' non si riscrive
	g_sugg_aperti = false;
	manda_cerca(g_cercato);
}

void cerca_testo()
{
	if (g_pref_aperti || g_miei_aperti) // dalla lista dei preferiti o da My shops si cerca nelle offerte
		apri_vista(0);
	if (g_campo == 0 && g_sugg_aperti && g_sugg_sel >= 0 && g_sugg_sel < static_cast<int>(g_sugg.size())) {
		cerca_id(g_sugg[g_sugg_sel]->id, true);
		return;
	}
	g_sugg_aperti = false;
	if (g_scelto_id != 0 && g_testo == g_scelto_testo) { // stesso oggetto di prima (es. filtri cambiati): proprio quello
		cerca_id(g_scelto_id);
		return;
	}
	if (g_storia_aperta) { // Price history: la lista degli oggetti con quel nome (uno solo: subito la sua storia)
		if (g_testo.find_first_not_of(' ') == std::string::npos) {
			stato("Write the name of an item.", C_ARANCIO);
			return;
		}
		auto trovati = cerca_nome(g_testo, 200);
		if (trovati.empty()) {
			stato(oggetti_pronti() ? "No item is called \"" + g_testo + "\"." : "The item list is not ready yet: try again in a moment.", C_ARANCIO);
			return;
		}
		g_storia_lista = trovati;
		g_storia_testo = g_testo;
		g_storia_lista_pag = 0;
		g_raff_tendina = false;
		if (trovati.size() == 1)
			storia_apri(trovati[0]->id);
		else
			g_storia_id = 0;
		return;
	}
	if (g_testo.find_first_not_of(' ') == std::string::npos) { // senza nome: solo i filtri (vista Advanced)
		g_cercato.clear();
		g_cercato_nome = "the filters";
		manda_cerca(g_cercato);
		return;
	}
	auto trovati = cerca_nome(g_testo, 200);
	g_sugg_aperti = false;
	if (trovati.empty()) {
		if (!oggetti_pronti())
			stato("The item list is not ready yet: try again in a moment.", C_ARANCIO);
		else
			stato("No item is called \"" + g_testo + "\".", C_ARANCIO);
		return;
	}
	g_cercato.clear();
	for (auto* o : trovati)
		g_cercato.push_back(o->id);
	g_cercato_nome = trovati.size() == 1 ? nome_con_slot(trovati[0]->id) : "\"" + g_testo + "\"";
	manda_cerca(g_cercato);
}

void storia_chiedi()
{
	uint8_t d[6];
	memcpy(d, &g_storia_id, 4);
	d[4] = static_cast<uint8_t>(g_storia_giorni);
	d[5] = static_cast<uint8_t>(g_storia_raff);
	g_storia_pronta = g_storia.nameid == g_storia_id && g_storia.giorni == g_storia_giorni &&
	                  (g_storia_raff == 255 || g_storia.raff == 255 || g_storia.raff == g_storia_raff) && time(nullptr) - g_storia.ricevuta < 30;
	if (!g_storia_pronta && !pnt_manda(CZ_CAT_STORIA, d, sizeof(d)))
		stato("Not connected to the server.", C_ROSSO);
}

// Scheda Price history di un oggetto; raff 255 = quello predefinito (+0 per gli equipaggiamenti raffinabili)
void storia_apri(uint32_t id, int raff)
{
	g_storia_aperta = true;
	g_storia_id = id;
	g_storia_raff = raff >= 0 && raff <= 10 ? raff : 255;
	g_raff_tendina = false;
	g_sugg_aperti = false;
	storia_chiedi();
}

void chiedi_conte()
{
	std::vector<uint8_t> d(2);
	d[0] = static_cast<uint8_t>(g_scheda);
	DWORD ora = GetTickCount();
	for (auto* o : g_sugg) {
		auto c = g_conte.find((static_cast<uint64_t>(g_scheda) << 32) | o->id);
		if (c != g_conte.end() && ora - c->second.quando < 30000)
			continue;
		size_t k = d.size();
		d.resize(k + 4);
		memcpy(&d[k], &o->id, 4);
		d[1]++;
	}
	if (d[1] > 0)
		pnt_manda(CZ_CAT_CONTA, d.data(), d.size());
}

void aggiorna_suggerimenti()
{
	bool solo_lista = g_testo == g_sugg_testo;
	if (solo_lista && !g_sugg_vecchi)
		return;
	g_sugg_vecchi = false;
	g_sugg_testo = g_testo;
	g_sugg = g_scheda == 1 && !g_storia_aperta ? solo_vendibili(oggetti_cerca(g_testo.c_str(), 3000), 8)
	                                            : oggetti_cerca(g_testo.c_str(), 8);
	g_sugg_sel = -1;
	// tendina aperta solo se si e' scritto qualcosa: all'apertura del catalogo (06/12/2026, Simone) la lista dei
	// vendibili arriva dal server e i suggerimenti si rifanno, ma la tendina resta com'era (chiusa)
	g_sugg_aperti = solo_lista ? g_sugg_aperti && !g_sugg.empty() : !g_sugg.empty() && g_fuoco;
	chiedi_conte();
}

// --- Preferiti e My shops ------------------------------------------------------------------------------------------

// Un oggetto e' un preferito? raff 255 = non si sa / non raffinabile (vale come +0 per i raffinabili)
const Preferito* trova_preferito(uint32_t id, int raff)
{
	int r = raff >= 0 && raff <= 10 ? raff : 0;
	for (auto& p : g_preferiti)
		if (p.nameid == id && (p.raff == 255 || p.raff == r))
			return &p;
	return nullptr;
}

void cambia_preferito(uint32_t id, int raff)
{
	const Preferito* p = trova_preferito(id, raff);
	if (p != nullptr && p->soglia > 0) {
		uint64_t chiave = (static_cast<uint64_t>(p->nameid) << 8) | p->raff;
		if (g_pref_conferma != chiave) {
			g_pref_conferma = chiave; // primo clic: si chiede conferma, l'avviso andrebbe perso
			stato("This favorite has a price alert (" + zeny(p->soglia) + std::string(g_pref_aperti ? "): click \"Sure? Remove\" to remove both." : "): click the star again to remove both."), C_ARANCIO);
			return;
		}
	}
	g_pref_conferma = 0;
	if (p == nullptr && g_preferiti.size() >= PREFERITI_MAX) {
		stato("You can have up to 20 favorites: remove one first.", C_ARANCIO);
		return;
	}
	uint8_t d[6];
	d[0] = p != nullptr ? 2 : 1;
	memcpy(d + 1, &id, 4);
	d[5] = p != nullptr ? p->raff : static_cast<uint8_t>(raff >= 0 && raff <= 10 ? raff : 0);
	if (!pnt_manda(CZ_CAT_PREFERITI, d, sizeof(d))) {
		stato("Not connected to the server.", C_ROSSO);
		return;
	}
	if (p != nullptr) { // subito, senza aspettare la risposta (la lista vera arriva dopo)
		g_preferiti.erase(g_preferiti.begin() + (p - g_preferiti.data()));
		stato(nome_oggetto(id) + " removed from your favorites.", C_DEBOLE, 3000);
	} else {
		Preferito n;
		n.nameid = id;
		n.raff = d[5];
		g_preferiti.push_back(n);
		stato(nome_oggetto(id) + " added to your favorites (star next to Search).", C_VERDE, 4000);
	}
}

// Salva l'avviso di prezzo del preferito che si sta modificando (campo vuoto o 0 = toglie l'avviso)
void manda_avviso(int k, uint64_t v);

void salva_avviso()
{
	if (g_avviso_k < 0 || g_avviso_k >= static_cast<int>(g_preferiti.size())) {
		g_avviso_k = -1;
		return;
	}
	manda_avviso(g_avviso_k, g_avviso_testo.empty() ? 0 : _strtoui64(g_avviso_testo.c_str(), nullptr, 10));
}

// Manda l'avviso di prezzo del preferito k (0 = toglie l'avviso)
void manda_avviso(int k, uint64_t v)
{
	if (k < 0 || k >= static_cast<int>(g_preferiti.size()))
		return;
	Preferito& p = g_preferiti[k];
	uint32_t soglia = static_cast<uint32_t>(std::min<uint64_t>(v, 1000000000));
	uint8_t d[10];
	d[0] = 3;
	memcpy(d + 1, &p.nameid, 4);
	d[5] = p.raff;
	memcpy(d + 6, &soglia, 4);
	g_avviso_k = -1;
	if (!pnt_manda(CZ_CAT_PREFERITI, d, sizeof(d))) {
		stato("Not connected to the server.", C_ROSSO);
		return;
	}
	p.soglia = soglia;
	if (soglia > 0)
		stato("Alert saved: you get a mail when someone sells it for " + zeny(soglia) + " or less.", C_VERDE, 6000);
	else
		stato("Alert removed.", C_DEBOLE, 3000);
}

void chiedi_preferiti()
{
	uint8_t d = 0;
	pnt_manda(CZ_CAT_PREFERITI, &d, 1);
}

void chiedi_miei()
{
	uint8_t d = 0;
	g_miei_chiesti = GetTickCount();
	g_miei_rifai = 0;
	pnt_manda(CZ_CAT_MIEI, &d, 1);
}

void azione_mio(uint8_t azione, uint32_t id)
{
	uint8_t d[5];
	d[0] = azione;
	memcpy(d + 1, &id, 4);
	if (!pnt_manda(CZ_CAT_MIEI, d, sizeof(d))) {
		stato("Not connected to the server.", C_ROSSO);
		return;
	}
	g_miei_rifai = GetTickCount() + 1200; // la lista si richiede quando il server ha finito
}

// Apre una vista sopra le offerte: 1 preferiti, 2 My shops (0 = nessuna)
void apri_vista(int v)
{
	g_pref_aperti = v == 1;
	g_miei_aperti = v == 2;
	g_avviso_k = -1;
	g_miei_conferma = 0;
	g_sugg_aperti = false;
	g_raff_tendina = false;
	if (v != 0)
		g_storia_aperta = false;
	if (v == 1)
		chiedi_preferiti();
	else if (v == 2)
		chiedi_miei();
}

std::string nome_raff(uint32_t id, int raff)
{
	return (raff >= 1 && raff <= 20 ? "+" + std::to_string(raff) + " " : std::string()) + nome_con_slot(id);
}

// --- Disegno -------------------------------------------------------------------------------------------------------

// Messaggio di stato (stato()) ancora da mostrare? Nelle viste Price history, preferiti e My shops non c'e' la riga
// apposta (lasciava uno spazio vuoto, tolto il 05/12/2026): il messaggio prende il posto della riga del titolo.
bool stato_attivo()
{
	return !g_stato.empty() && (g_stato_fine == 0 || static_cast<int>(g_stato_fine - GetTickCount()) > 0);
}

bool scrivi_stato(HDC dc, const RECT& r, UINT allinea = DT_LEFT | DT_VCENTER)
{
	if (!stato_attivo())
		return false;
	pnt_scrivi(dc, r, g_stato.c_str(), g_stato_colore, pnt_font(14, false), allinea | DT_END_ELLIPSIS | DT_SINGLELINE);
	return true;
}

// Stellina cliccabile (preferito si' / no)
void stella(HDC dc, const RECT& r, bool piena, Zona z, int indice)
{
	tema_stella(dc, r, piena, sopra(z, indice));
	aggiungi(z, r, indice);
}

void bottone(HDC dc, const RECT& r, const char* testo, bool acceso, bool hover, Zona z, int indice = 0, bool attivo = true)
{
	PntStato st = !attivo ? PntStato::Spento : acceso ? (hover ? PntStato::AccesoSopra : PntStato::Acceso) : hover ? PntStato::Sopra : PntStato::Normale;
	tema_bottone(dc, r, testo, st, false);
	if (attivo)
		aggiungi(z, r, indice);
}

// Campo di testo k (0 ricerca, 1-5 filtri); attivo = false: grigio, non si clicca
void disegna_testo(HDC dc, const RECT& r, int k, const char* vuoto, int px, bool attivo = true)
{
	if (!attivo) {
		tema_campo_spento(dc, r);
		RECT t = { r.left + pnt_s(8), r.top, r.right - pnt_s(8), r.bottom };
		pnt_scrivi(dc, t, vuoto, tema_spento(), pnt_font(px, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS | DT_SINGLELINE);
		if (g_campo == k)
			g_campo = 0;
		return;
	}
	bool fuoco = g_fuoco && g_campo == k;
	const std::string& testo = k == 0 ? g_testo : g_filtro[k];
	size_t cursore = k == 0 ? g_cursore : g_filtro_cur[k];
	tema_campo(dc, r, fuoco);
	RECT t = { r.left + pnt_s(8), r.top, r.right - pnt_s(8), r.bottom };
	HFONT f = pnt_font(px, false);
	if (testo.empty() && !fuoco)
		pnt_scrivi(dc, t, vuoto, C_DEBOLE, f, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
	else
		pnt_scrivi(dc, t, testo.c_str(), C_TESTO, f, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
	if (fuoco && (GetTickCount() / 500) % 2 == 0) {
		std::string prima = testo.substr(0, cursore);
		int cx = t.left + pnt_larghezza_testo(dc, prima.c_str(), f);
		tema_cursore_testo(dc, cx, r);
	}
	if (k == 0)
		aggiungi(Z_CAMPO, r);
	else
		aggiungi(Z_FILTRO, r, k);
}

void disegna_campo(HDC dc, const RECT& r)
{
	const char* vuoto = g_storia_aperta ? "Search an item to see its price history..."
	                  : g_avanzata ? "Search an item by name or ID (or leave empty and use the filters)..." : "Search an item by name or ID...";
	disegna_testo(dc, r, 0, vuoto, 15);
}

// Pillole di un filtro, una dopo l'altra, a capo quando non ci stanno. Restituisce il fondo.
struct Chip {
	const char* testo;
	bool acceso;
	Zona z;
	int indice;
};

int fila_chip(HDC dc, int x0, int x1, int y, const std::vector<Chip>& c, bool attivo = true)
{
	int h = pnt_s(25), gap = pnt_s(4), x = x0;
	for (const Chip& k : c) {
		int w = std::min(tema_larghezza_chip(dc, k.testo), x1 - x0);
		if (x + w > x1 && x > x0) {
			x = x0;
			y += h + gap;
		}
		RECT r = { x, y, x + w, y + h };
		tema_chip(dc, r, k.testo, attivo && k.acceso, attivo && sopra(k.z, k.indice), attivo);
		if (attivo)
			aggiungi(k.z, r, k.indice);
		x += w + gap;
	}
	return y + h;
}

// Due campi "min - max" che riempiono la colonna. Restituisce il fondo.
int coppia_campi(HDC dc, int x0, int x1, int y, int k_min, int k_max, const char* vuoto_min, const char* vuoto_max)
{
	int h = pnt_s(28), trattino = pnt_s(14);
	int w = (x1 - x0 - trattino) / 2;
	RECT a = { x0, y, x0 + w, y + h };
	disegna_testo(dc, a, k_min, vuoto_min, 14);
	RECT t = { a.right, y, a.right + trattino, y + h };
	pnt_scrivi(dc, t, "-", C_DEBOLE, pnt_font(13, false), DT_CENTER | DT_VCENTER);
	RECT b = { t.right, y, x1, y + h };
	disegna_testo(dc, b, k_max, vuoto_max, 14);
	return y + h;
}

// Colonna dei filtri (vista Advanced), come nella seconda bozza. Restituisce il fondo del contenuto.
int disegna_filtri(HDC dc, int x0, int x1, int y)
{
	auto titolo = [&](const char* t) {
		RECT r = { x0, y, x1, y + pnt_s(22) };
		tema_etichetta(dc, r, t);
		y = r.bottom + pnt_s(4);
	};
	auto spazio = [&]() { y += pnt_s(10); };

	titolo("Type");
	std::vector<Chip> c;
	auto chip_tipo = [&](int k) { c.push_back({ TIPI[k].nome, TIPI[k].bit == 0 ? g_tipi == 0 : (g_tipi & TIPI[k].bit) != 0, Z_TIPO, k }); };
	if (g_scheda == 1) {
		// Sell to stores: i buying store comprano solo oggetti impilabili, senza carte ne' raffinamento: solo tipo e prezzo
		for (int k : TIPI_VENDITA)
			chip_tipo(k);
		y = fila_chip(dc, x0, x1, y, c);
		spazio();
		titolo("Where");
		y = fila_chip(dc, x0, x1, y, { { "Anywhere", !g_qui, Z_DOVE, 0 }, { "On this map", g_qui, Z_DOVE, 1 } });
		spazio();
		titolo("Pays");
		y = coppia_campi(dc, x0, x1, y, 1, 2, "min", "max");
		spazio();
		y += pnt_s(4);
		RECT pulisci = { x0, y, x1, y + pnt_s(30) };
		bottone(dc, pulisci, "Clear filters", false, sopra(Z_PULISCI), Z_PULISCI, 0, filtri_attivi());
		return pulisci.bottom;
	}
	for (int k = 0; k < N_TIPI; ++k)
		chip_tipo(k);
	y = fila_chip(dc, x0, x1, y, c);
	spazio();

	// Tipo d'arma: sempre visibile, si usa solo con Weapon scelto (deciso da Simone il 05/12/2026)
	titolo("Weapon type");
	c.clear();
	for (int k = 0; k < N_ARMI; ++k)
		c.push_back({ ARMI[k].nome, ARMI[k].bit == 0 ? g_armi == 0 : (g_armi & ARMI[k].bit) != 0, Z_ARMA, k });
	y = fila_chip(dc, x0, x1, y, c, (g_tipi & 1) != 0);
	spazio();

	titolo("Usable by");
	y = fila_chip(dc, x0, x1, y, { { "Any", !g_classe, Z_CLASSE, 0 }, { "My job", g_classe, Z_CLASSE, 1 } });
	spazio();

	titolo("Refine");
	y = coppia_campi(dc, x0, x1, y, 4, 5, "+0", "+10");
	spazio();

	bool compra = g_scheda == 0; // i buying store comprano oggetti senza carte
	titolo(compra ? "Cards" : "Cards (only Buy)");
	c.clear();
	for (int k = 0; k < 3; ++k)
		c.push_back({ MODI_CARTE[k], g_modo_carte == k, Z_MODO_CARTE, k });
	y = fila_chip(dc, x0, x1, y, c, compra);
	y += pnt_s(6);
	if (compra) { // nome della carta: solo con "With cards"
		RECT carta = { x0, y, x1, y + pnt_s(28) };
		disegna_testo(dc, carta, 3, "Card name or ID (in the slots)", 14, g_modo_carte == 1);
		y = carta.bottom;
	}
	spazio();

	titolo(compra ? "Price" : "Pays");
	y = coppia_campi(dc, x0, x1, y, 1, 2, "min", "max");
	spazio();

	// Where (06/12/2026, Simone): solo i negozi della mappa dove si e' (si compra di persona, senza fee)
	titolo("Where");
	y = fila_chip(dc, x0, x1, y, { { "Anywhere", !g_qui, Z_DOVE, 0 }, { "On this map", g_qui, Z_DOVE, 1 } });
	spazio();

	y += pnt_s(4);

	RECT pulisci = { x0, y, x1, y + pnt_s(30) };
	bottone(dc, pulisci, "Clear filters", false, sopra(Z_PULISCI), Z_PULISCI, 0, filtri_attivi());
	return pulisci.bottom;
}

void disegna_suggerimenti(HDC dc, const RECT& campo)
{
	if (!g_sugg_aperti || g_sugg.empty() || !g_fuoco || g_campo != 0)
		return;
	int h = pnt_s(34);
	RECT box = { campo.left, campo.bottom + pnt_s(2), campo.right, campo.bottom + pnt_s(2) + h * static_cast<int>(g_sugg.size()) };
	tema_tendina(dc, box);
	aggiungi(Z_FINESTRA, box);
	for (size_t k = 0; k < g_sugg.size(); ++k) {
		const PntOggetto* o = g_sugg[k];
		RECT r = { box.left + 1, box.top + h * static_cast<int>(k), box.right - 1, box.top + h * static_cast<int>(k + 1) };
		bool sel = static_cast<int>(k) == g_sugg_sel || sopra(Z_SUGG, static_cast<int>(k));
		if (sel)
			tema_riga(dc, r, 0, true);
		pnt_disegna_icona(dc, r.left + pnt_s(6), r.top + (h - pnt_s(24)) / 2, pnt_s(24), oggetto_icona(o->id));
		int ds = pnt_s(32); // stellina a destra
		RECT t = { r.left + pnt_s(38), r.top, r.right - pnt_s(170) - ds, r.bottom };
		std::string nome = o->nome + (o->slot > 0 ? " [" + std::to_string(o->slot) + "]" : "");
		pnt_scrivi(dc, t, nome.c_str(), C_TESTO, pnt_font(15, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
		RECT idr = { r.right - pnt_s(240) - ds, r.top, r.right - pnt_s(170) - ds, r.bottom };
		pnt_scrivi(dc, idr, ("#" + std::to_string(o->id)).c_str(), C_DEBOLE, pnt_font(13, false), DT_RIGHT | DT_VCENTER);
		RECT c = { r.right - pnt_s(165) - ds, r.top, r.right - pnt_s(10) - ds, r.bottom };
		auto cc = g_conte.find((static_cast<uint64_t>(g_scheda) << 32) | o->id);
		if (cc == g_conte.end())
			pnt_scrivi(dc, c, "...", C_DEBOLE, pnt_font(13, false), DT_RIGHT | DT_VCENTER);
		else if (cc->second.negozi == 0)
			pnt_scrivi(dc, c, g_scheda == 0 ? "not on sale" : "nobody buys", C_DEBOLE, pnt_font(13, false), DT_RIGHT | DT_VCENTER);
		else {
			std::string s = std::to_string(cc->second.negozi) + (cc->second.negozi == 1 ? " shop" : " shops");
			pnt_scrivi(dc, c, s.c_str(), C_VERDE, pnt_font(13, true), DT_RIGHT | DT_VCENTER);
		}
		aggiungi(Z_SUGG, r, static_cast<int>(k));
		int ls = pnt_s(20);
		RECT st = { r.right - pnt_s(6) - ls, r.top + (h - ls) / 2, r.right - pnt_s(6), r.top + (h - ls) / 2 + ls };
		stella(dc, st, trova_preferito(o->id, 0) != nullptr, Z_STELLA_SUGG, static_cast<int>(k));
	}
}

// Pezzi di testo uno dopo l'altro con colori diversi; l'ultimo che non ci sta finisce con "..."
struct Pezzo {
	std::string testo;
	COLORREF colore;
};

void scrivi_pezzi(HDC dc, const RECT& r, const std::vector<Pezzo>& pezzi, HFONT f, UINT verticale)
{
	int x = r.left;
	for (const Pezzo& p : pezzi) {
		if (p.testo.empty())
			continue;
		if (x >= r.right - pnt_s(10))
			break;
		RECT t = { x, r.top, r.right, r.bottom };
		pnt_scrivi(dc, t, p.testo.c_str(), p.colore, f, DT_LEFT | verticale | DT_END_ELLIPSIS | DT_SINGLELINE);
		x += pnt_larghezza_testo(dc, p.testo.c_str(), f);
	}
}

// Offerte: righe su due linee (seconda bozza). Simple: oggetto / citta', prezzo, Open shop.
// Advanced: oggetto, carte, quantita' / negozio, proprietario, citta' (x, y), ore rimaste; prezzo.
void disegna_risultati(HDC dc, const RECT& area)
{
	if (g_righe.empty()) {
		const char* t = g_attesa ? "Searching..." : !g_ha_cercato ? (g_avanzata ? "Write the name of an item (or choose the filters) and press Enter."
		                                                                         : "Write the name of an item and press Enter.")
		                                                          : "No offers found.";
		pnt_scrivi(dc, area, t, C_DEBOLE, pnt_font(16, false), DT_CENTER | DT_VCENTER);
		return;
	}
	const char* apri = g_avanzata ? "Open" : g_scheda_risultati == 0 ? "Open shop" : "Open store";
	int w_bottone = pnt_s(g_avanzata ? 64.0f : 96.0f), w_prezzo = pnt_s(g_avanzata ? 140.0f : 210.0f), w_icona = pnt_s(36);
	int alto = (area.bottom - area.top) / 10;
	for (size_t i = 0; i < g_righe.size() && i < 10; ++i) {
		const Riga& rg = g_righe[i];
		RECT r = { area.left, area.top + alto * static_cast<int>(i), area.right, area.top + alto * static_cast<int>(i + 1) };
		tema_riga(dc, r, static_cast<int>(i), sopra(Z_RIGA, static_cast<int>(i)) || sopra(Z_APRI, static_cast<int>(i))); // clic: Price history
		aggiungi(Z_RIGA, r, static_cast<int>(i));
		tema_separatore(dc, r.left, r.right, r.bottom - 1);
		int lato = std::min(pnt_s(32), alto - pnt_s(6));
		pnt_disegna_icona(dc, r.left + pnt_s(4), r.top + (alto - lato) / 2, lato, oggetto_icona(rg.nameid));

		RECT b = { r.right - pnt_s(6) - w_bottone, r.top + (alto - pnt_s(26)) / 2, r.right - pnt_s(6), r.top + (alto - pnt_s(26)) / 2 + pnt_s(26) };
		int ls = pnt_s(20); // stellina dei preferiti, fra il prezzo e Open
		RECT st = { b.left - pnt_s(8) - ls, r.top + (alto - ls) / 2, b.left - pnt_s(8), r.top + (alto - ls) / 2 + ls };
		stella(dc, st, trova_preferito(rg.nameid, rg.tipo == 4 || rg.tipo == 5 ? rg.refine : 255) != nullptr, Z_STELLA_RIGA, static_cast<int>(i));
		RECT cp = { st.left - pnt_s(10) - w_prezzo, r.top, st.left - pnt_s(10), r.bottom };
		RECT cn = { r.left + w_icona + pnt_s(4), r.top, cp.left - pnt_s(10), r.bottom };
		RECT sopra_r = cn, sotto_r = cn;
		sopra_r.bottom = r.top + alto / 2 + pnt_s(1);
		sotto_r.top = r.top + alto / 2 + pnt_s(2);

		std::string nome = nome_riga(rg);
		std::string prezzo = zeny(rg.price);
		std::string dove = citta(rg.mappa);
		if (!g_avanzata) {
			std::vector<Pezzo> riga1 = { { nome, C_TESTO } };
			if (rg.amount > 1)
				riga1.push_back({ "  x" + std::to_string(rg.amount), C_DEBOLE });
			scrivi_pezzi(dc, sopra_r, riga1, pnt_font(15, false), DT_BOTTOM);
			pnt_scrivi(dc, sotto_r, dove.c_str(), C_DEBOLE, pnt_font(13, false), DT_LEFT | DT_TOP | DT_END_ELLIPSIS);
			pnt_scrivi(dc, cp, prezzo.c_str(), C_TESTO, pnt_font(15, true), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
		} else {
			std::string carte = carte_riga(rg);
			std::vector<Pezzo> riga1 = { { nome, C_TESTO } };
			if (!carte.empty())
				riga1.push_back({ "  \xB7  " + carte, C_ACCENTO });
			riga1.push_back({ "  \xB7  x" + std::to_string(rg.amount), C_DEBOLE });
			scrivi_pezzi(dc, sopra_r, riga1, pnt_font(15, false), DT_BOTTOM);
			std::string titolo(rg.titolo, strnlen(rg.titolo, 40)), padrone(rg.nome, strnlen(rg.nome, 24));
			std::vector<Pezzo> riga2 = {
				{ titolo + (padrone.empty() ? "" : " (" + padrone + ")"), C_DEBOLE },
				{ "  \xB7  " + dove + " " + std::to_string(rg.x) + ", " + std::to_string(rg.y), C_DEBOLE },
				{ "  \xB7  " + tempo(rg.minuti) + " left", rg.minuti < 60 ? C_ARANCIO : C_DEBOLE } };
			scrivi_pezzi(dc, sotto_r, riga2, pnt_font(13, false), DT_TOP);
			// prezzo sopra, sotto il costo a distanza (gli oggetti arrivano per mail) o "On this map" (di persona, gratis)
			RECT cp1 = cp, cp2 = cp;
			cp1.bottom = sopra_r.bottom;
			cp2.top = sotto_r.top;
			pnt_scrivi(dc, cp1, prezzo.c_str(), C_TESTO, pnt_font(15, true), DT_RIGHT | DT_BOTTOM | DT_SINGLELINE);
			// Sell to stores fuori citta' (06/12/2026, Simone): ai buying store di altre mappe si vende solo da una citta'
			bool lontano_vietato = g_scheda_risultati == 1 && !g_in_citta && !rg.qui;
			std::string fee = rg.qui ? std::string("On this map") : lontano_vietato ? std::string("Only from a town") : "Fee " + zeny(rg.fee);
			pnt_scrivi(dc, cp2, fee.c_str(), rg.qui ? C_VERDE : lontano_vietato ? C_ARANCIO : C_ACCENTO, pnt_font(13, false),
			           DT_RIGHT | DT_TOP | DT_SINGLELINE);
		}
		bool apribile = !(g_scheda_risultati == 1 && !g_in_citta && !rg.qui);
		bottone(dc, b, apri, false, apribile && sopra(Z_APRI, static_cast<int>(i)), Z_APRI, static_cast<int>(i), apribile);
	}
}

// --- Price history ---------------------------------------------------------------------------------------------

std::string numero(int64_t v)
{
	char b[40];
	pnt_numero(b, sizeof(b), v);
	return b;
}

// Data del giorno k del grafico (0 = il piu' vecchio, l'ultimo = ieri)
std::string data_giorno(int k, int giorni)
{
	if (k == giorni - 1)
		return "Yesterday"; // l'ultimo giorno e' ieri: le vendite di oggi non si mostrano
	time_t t = time(nullptr) - static_cast<time_t>(giorni - k) * 86400;
	tm l = {};
	localtime_s(&l, &t);
	char b[16];
	strftime(b, sizeof(b), "%d/%m", &l);
	return b;
}

// Numeri corti per gli assi: 950, 1.5k, 25k, 1.2M
std::string corto(double v)
{
	char b[24];
	if (v >= 1000000)
		sprintf_s(b, "%.3gM", v / 1000000.0);
	else if (v >= 1000)
		sprintf_s(b, "%.3gk", v / 1000.0);
	else
		sprintf_s(b, "%.0f", v);
	return b;
}

// Passo "tondo" delle righe guida (1, 2, 2.5, 5 x 10^n) perche' 4 passi arrivino almeno a massimo
double passo_tondo(double massimo, bool interi)
{
	double grezzo = std::max(massimo / 4.0, interi ? 1.0 : 1.0);
	double mag = pow(10.0, floor(log10(grezzo)));
	for (double m : { 1.0, 2.0, 2.5, 5.0, 10.0 }) {
		double p = m * mag;
		if (interi && p != floor(p))
			continue;
		if (p >= grezzo)
			return p;
	}
	return 10.0 * mag;
}

void disegna_storia(HDC dc, const RECT& a)
{
	// Testata: oggetto, raffinamento (tendina), 7 / 30 giorni
	int h = pnt_s(40);
	int lato = pnt_s(32);
	pnt_disegna_icona(dc, a.left, a.top + (h - lato) / 2, lato, oggetto_icona(g_storia_id));
	int wg = tema_larghezza_chip(dc, "30 days"), hg = pnt_s(26);
	RECT g30 = { a.right - wg, a.top + (h - hg) / 2, a.right, a.top + (h - hg) / 2 + hg };
	RECT g7 = { g30.left - pnt_s(4) - wg, g30.top, g30.left - pnt_s(4), g30.bottom };
	tema_chip(dc, g7, "7 days", g_storia_giorni == 7, sopra(Z_GIORNI, 7));
	aggiungi(Z_GIORNI, g7, 7);
	tema_chip(dc, g30, "30 days", g_storia_giorni == 30, sopra(Z_GIORNI, 30));
	aggiungi(Z_GIORNI, g30, 30);
	int destra_nome = g7.left - pnt_s(12);
	// Equipaggiamento raffinabile (lo dice il server): tendina +0..+10
	bool raffinabile = g_storia_pronta ? g_storia.raff != 255 : (g_storia_raff != 255);
	g_raff_rect = {};
	if (raffinabile) {
		int r = g_storia_raff >= 0 && g_storia_raff <= 10 ? g_storia_raff : 0;
		std::string t = "Refine +" + std::to_string(r) + "     ";
		int w = pnt_larghezza_testo(dc, t.c_str(), pnt_font(14, true)) + pnt_s(26);
		g_raff_rect = { destra_nome - w, g7.top, destra_nome, g7.bottom };
		bottone(dc, g_raff_rect, t.c_str(), g_raff_tendina, sopra(Z_RAFF_APRI), Z_RAFF_APRI);
		{ // freccia della tendina
			int cx = g_raff_rect.right - pnt_s(16), cy = (g_raff_rect.top + g_raff_rect.bottom) / 2, l = pnt_s(4);
			POINT p[3] = { { cx - l, cy - l / 2 }, { cx + l, cy - l / 2 }, { cx, cy + l / 2 + 1 } };
			HBRUSH b = CreateSolidBrush(C_TESTO);
			HPEN pn = CreatePen(PS_SOLID, 1, C_TESTO);
			HGDIOBJ vb = SelectObject(dc, b), vp = SelectObject(dc, pn);
			Polygon(dc, p, 3);
			SelectObject(dc, vb);
			SelectObject(dc, vp);
			DeleteObject(b);
			DeleteObject(pn);
		}
		destra_nome = g_raff_rect.left - pnt_s(12);
	}
	int ls = pnt_s(22);
	RECT st_r = { a.left + lato + pnt_s(8), a.top + (h - ls) / 2, a.left + lato + pnt_s(8) + ls, a.top + (h - ls) / 2 + ls };
	stella(dc, st_r, trova_preferito(g_storia_id, raffinabile ? (g_storia_raff == 255 ? 0 : g_storia_raff) : 255) != nullptr, Z_STELLA_STORIA, 0);
	RECT nome = { st_r.right + pnt_s(8), a.top, destra_nome, a.top + h / 2 + pnt_s(2) };
	std::string nome_t = nome_oggetto(g_storia_id);
	if (raffinabile)
		nome_t = "+" + std::to_string(g_storia_raff >= 0 && g_storia_raff <= 10 ? g_storia_raff : 0) + " " + nome_t;
	pnt_scrivi(dc, nome, nome_t.c_str(), C_TESTO, pnt_font(16, true), DT_LEFT | DT_BOTTOM | DT_END_ELLIPSIS | DT_SINGLELINE);
	RECT sotto = { nome.left, a.top + h / 2 + pnt_s(2), nome.right, a.top + h };
	std::string periodo_t = std::string(raffinabile ? "This refine only, " : "") + "items with cards not counted  \xB7  last " +
	                        std::to_string(g_storia_giorni) + " days, until yesterday";
	if (!scrivi_stato(dc, sotto, DT_LEFT | DT_TOP))
		pnt_scrivi(dc, sotto, periodo_t.c_str(), C_DEBOLE, pnt_font(13, false), DT_LEFT | DT_TOP | DT_END_ELLIPSIS | DT_SINGLELINE);

	int y = a.top + h + pnt_s(10);
	if (!g_storia_pronta) {
		RECT r = { a.left, y, a.right, a.bottom };
		pnt_scrivi(dc, r, "Loading...", C_DEBOLE, pnt_font(15, false), DT_CENTER | DT_VCENTER);
		return;
	}
	const Storia& st = g_storia;
	int giorni = static_cast<int>(st.per_giorno.size());

	// Caselle con i numeri (mai il prezzo piu' basso: regola di Simone)
	int hc = pnt_s(54), gap = pnt_s(10);
	int wc = (a.right - a.left - 2 * gap) / 3;
	std::string periodo = std::to_string(st.giorni) + " days";
	std::string titoli[3] = { "On sale now", "Sold in the last " + periodo, "Average selling price" };
	std::string valori[3] = {
		st.in_vendita > 0 ? numero(st.in_vendita) + " in " + std::to_string(st.negozi) + (st.negozi == 1 ? " shop" : " shops") : "Nobody sells it",
		st.venduti > 0 ? numero(st.venduti) + (st.venduti == 1 ? " piece" : " pieces") : "Nothing",
		st.medio > 0 ? zeny(st.medio) : "-"
	};
	PntColore colori[3] = { PntColore::Testo, PntColore::Accento, PntColore::Verde };
	for (int k = 0; k < 3; ++k) {
		RECT c = { a.left + k * (wc + gap), y, a.left + k * (wc + gap) + wc, y + hc };
		tema_casella(dc, c, titoli[k].c_str(), valori[k].c_str(), colori[k]);
	}
	y += hc + gap;

	// Grafico: linea del prezzo medio del giorno (asse a sinistra) e barre dei pezzi venduti (asse a destra)
	RECT cornice = { a.left, y, a.right, a.bottom - pnt_s(28) };
	if (cornice.bottom - cornice.top < pnt_s(80) || giorni == 0)
		return;
	tema_grafico_fondo(dc, cornice);
	RECT g = { cornice.left + pnt_s(62), cornice.top + pnt_s(14), cornice.right - pnt_s(46), cornice.bottom - pnt_s(24) };
	double max_prezzo = 0, max_pezzi = 0;
	for (auto& [p, q] : st.per_giorno) {
		max_prezzo = std::max(max_prezzo, static_cast<double>(p));
		max_pezzi = std::max(max_pezzi, static_cast<double>(q));
	}
	double passo_p = passo_tondo(max_prezzo > 0 ? max_prezzo : 1000, false), passo_q = passo_tondo(max_pezzi > 0 ? max_pezzi : 4, true);
	double cima_p = passo_p * 4, cima_q = passo_q * 4;
	int alto = g.bottom - g.top;
	HFONT fa = pnt_font(11, false);
	for (int i = 0; i <= 4; ++i) {
		int yy = g.bottom - alto * i / 4;
		tema_grafico_guida(dc, g.left, g.right, yy);
		RECT sx = { cornice.left + pnt_s(4), yy - pnt_s(8), g.left - pnt_s(6), yy + pnt_s(8) };
		pnt_scrivi(dc, sx, corto(passo_p * i).c_str(), C_VERDE, fa, DT_RIGHT | DT_VCENTER);
		RECT dx = { g.right + pnt_s(6), yy - pnt_s(8), cornice.right - pnt_s(4), yy + pnt_s(8) };
		pnt_scrivi(dc, dx, corto(passo_q * i).c_str(), C_ACCENTO, fa, DT_LEFT | DT_VCENTER);
	}
	double slot = static_cast<double>(g.right - g.left) / giorni;
	int giorno_sopra = -1;
	for (int k = 0; k < giorni; ++k)
		if (sopra(Z_GIORNO, k))
			giorno_sopra = k;
	std::vector<POINT> punti;
	std::vector<int> punti_giorno;
	for (int k = 0; k < giorni; ++k) {
		int x0 = g.left + static_cast<int>(slot * k), x1 = g.left + static_cast<int>(slot * (k + 1));
		int cx = (x0 + x1) / 2;
		RECT col = { x0, g.top, x1, g.bottom };
		aggiungi(Z_GIORNO, col, k);
		uint32_t p = st.per_giorno[k].first, q = st.per_giorno[k].second;
		if (q > 0) {
			int bw = std::max(2, static_cast<int>(slot * 0.55));
			int bh = static_cast<int>(alto * (q / cima_q));
			RECT b = { cx - bw / 2, g.bottom - std::max(1, bh), cx - bw / 2 + bw, g.bottom };
			tema_grafico_barra(dc, b, k == giorno_sopra);
		}
		if (p > 0) {
			punti.push_back({ cx, g.bottom - static_cast<int>(alto * (p / cima_p)) });
			punti_giorno.push_back(k);
		}
		if (giorni <= 7 || k % 5 == (giorni - 1) % 5) {
			RECT et = { cx - pnt_s(30), g.bottom + pnt_s(3), cx + pnt_s(30), cornice.bottom - pnt_s(2) };
			pnt_scrivi(dc, et, data_giorno(k, giorni).c_str(), k == giorno_sopra ? C_TESTO : C_DEBOLE, fa, DT_CENTER | DT_VCENTER);
		}
	}
	for (size_t i = 1; i < punti.size(); ++i)
		tema_grafico_linea(dc, punti[i - 1].x, punti[i - 1].y, punti[i].x, punti[i].y);
	for (size_t i = 0; i < punti.size(); ++i)
		tema_grafico_punto(dc, punti[i].x, punti[i].y, punti_giorno[i] == giorno_sopra);
	if (st.venduti == 0)
		pnt_scrivi(dc, g, ("No sales in the last " + periodo + ".").c_str(), C_DEBOLE, pnt_font(14, false), DT_CENTER | DT_VCENTER);

	// Sotto: il giorno sotto il mouse, altrimenti la legenda
	RECT riga = { a.left, cornice.bottom + pnt_s(4), a.right, a.bottom };
	std::string t;
	COLORREF c = C_DEBOLE;
	if (giorno_sopra >= 0) {
		auto [p, q] = st.per_giorno[giorno_sopra];
		t = data_giorno(giorno_sopra, giorni) + ":  ";
		t += q > 0 ? numero(q) + (q == 1 ? " piece sold, " : " pieces sold, ") + "average price " + zeny(p) : "nothing sold";
		c = C_TESTO;
	} else {
		t = "Line: average price of the pieces sold each day.   Bars: pieces sold each day.";
		if (st.con_carte > 0)
			t += "   (" + numero(st.con_carte) + (st.con_carte == 1 ? " piece" : " pieces") + " sold with cards: not counted)";
	}
	pnt_scrivi(dc, riga, t.c_str(), c, pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
}

// Scheda Price history: senza oggetto la lista di quelli trovati, con l'oggetto la sua storia.
void disegna_scheda_storia(HDC dc, const RECT& a)
{
	if (g_storia_id != 0) {
		disegna_storia(dc, a); // alla lista si torna con Esc (il pulsante "< All results" e' stato tolto il 05/12/2026)
		return;
	}
	if (g_storia_lista.empty()) {
		if (!scrivi_stato(dc, a, DT_CENTER | DT_VCENTER))
			pnt_scrivi(dc, a, "Search an item to see its usual price and its sales.", C_DEBOLE, pnt_font(16, false), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		return;
	}
	const int PER_PAGINA = 10;
	int n = static_cast<int>(g_storia_lista.size());
	int pagine = (n + PER_PAGINA - 1) / PER_PAGINA;
	g_storia_lista_pag = std::min(std::max(g_storia_lista_pag, 0), pagine - 1);
	RECT titolo = { a.left, a.top, a.right, a.top + pnt_s(26) };
	std::string tt = std::to_string(n) + (n == 1 ? " item" : " items") + " called \"" + g_storia_testo + "\": choose one";
	if (!scrivi_stato(dc, titolo))
		pnt_scrivi(dc, titolo, tt.c_str(), C_DEBOLE, pnt_font(14, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS | DT_SINGLELINE);
	int piede = pnt_s(36);
	int alto = std::min(pnt_s(44), static_cast<int>(a.bottom - piede - titolo.bottom) / PER_PAGINA);
	for (int i = 0; i < PER_PAGINA; ++i) {
		int k = g_storia_lista_pag * PER_PAGINA + i;
		if (k >= n)
			break;
		const PntOggetto* o = g_storia_lista[k];
		RECT r = { a.left, titolo.bottom + alto * i, a.right, titolo.bottom + alto * (i + 1) };
		tema_riga(dc, r, i, sopra(Z_LISTA, k));
		aggiungi(Z_LISTA, r, k);
		tema_separatore(dc, r.left, r.right, r.bottom - 1);
		int lato = std::min(pnt_s(30), alto - pnt_s(6));
		pnt_disegna_icona(dc, r.left + pnt_s(4), r.top + (alto - lato) / 2, lato, oggetto_icona(o->id));
		RECT tn = { r.left + pnt_s(44), r.top, r.right - pnt_s(90), r.bottom };
		std::string nome = o->nome + (o->slot > 0 ? " [" + std::to_string(o->slot) + "]" : "");
		pnt_scrivi(dc, tn, nome.c_str(), C_TESTO, pnt_font(16, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS | DT_SINGLELINE);
		RECT ti = { r.right - pnt_s(86), r.top, r.right - pnt_s(8), r.bottom };
		pnt_scrivi(dc, ti, ("#" + std::to_string(o->id)).c_str(), C_DEBOLE, pnt_font(13, false), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
	}
	if (pagine > 1) {
		RECT pg = { a.left, a.bottom - piede + pnt_s(4), a.right - pnt_s(14), a.bottom - pnt_s(2) };
		RECT succ = { pg.right - pnt_s(34), pg.top, pg.right, pg.bottom };
		RECT np = { succ.left - pnt_s(120), pg.top, succ.left, pg.bottom };
		RECT prec = { np.left - pnt_s(34), pg.top, np.left, pg.bottom };
		bottone(dc, prec, "<", false, sopra(Z_LPREC), Z_LPREC, 0, g_storia_lista_pag > 0);
		bottone(dc, succ, ">", false, sopra(Z_LSUCC), Z_LSUCC, 0, g_storia_lista_pag + 1 < pagine);
		std::string t = "Page " + std::to_string(g_storia_lista_pag + 1) + " / " + std::to_string(pagine);
		pnt_scrivi(dc, np, t.c_str(), C_TESTO, pnt_font(14, false), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	}
}

// Lista dei preferiti: vendite passate (mai i prezzi delle offerte), pezzi in vendita, Offers / History / stellina
void disegna_preferiti(HDC dc, const RECT& a)
{
	RECT titolo = { a.left, a.top, a.right, a.top + pnt_s(26) };
	int attivi = 0;
	for (auto& q : g_preferiti)
		attivi += q.soglia > 0 ? 1 : 0;
	std::string tt = "Favorites (" + std::to_string(g_preferiti.size()) + " / " + std::to_string(PREFERITI_MAX) + ")  \xB7  Price alerts (" +
	                 std::to_string(attivi) + " / " + std::to_string(AVVISI_MAX) + ")  \xB7  Sales of the last 7 days until yesterday, items with cards not counted";
	if (!scrivi_stato(dc, titolo))
		pnt_scrivi(dc, titolo, tt.c_str(), C_DEBOLE, pnt_font(14, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS | DT_SINGLELINE);
	RECT corpo = { a.left, titolo.bottom + pnt_s(4), a.right, a.bottom };
	if (!g_preferiti_pronti) {
		pnt_scrivi(dc, corpo, "Loading...", C_DEBOLE, pnt_font(15, false), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		return;
	}
	if (g_preferiti.empty()) {
		pnt_scrivi(dc, corpo, "No favorites yet: click the star of an item (suggestions, offers, price history).", C_DEBOLE,
		           pnt_font(15, false), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		return;
	}
	const int PER_PAGINA = 10;
	int n = static_cast<int>(g_preferiti.size());
	int pagine = (n + PER_PAGINA - 1) / PER_PAGINA;
	g_pref_pag = std::min(std::max(g_pref_pag, 0), pagine - 1);
	int piede = pagine > 1 ? pnt_s(36) : 0;
	int alto = std::min(pnt_s(48), static_cast<int>(corpo.bottom - piede - corpo.top) / PER_PAGINA);
	for (int i = 0; i < PER_PAGINA; ++i) {
		int k = g_pref_pag * PER_PAGINA + i;
		if (k >= n)
			break;
		const Preferito& p = g_preferiti[k];
		RECT r = { corpo.left, corpo.top + alto * i, corpo.right, corpo.top + alto * (i + 1) };
		tema_riga(dc, r, i, false);
		tema_separatore(dc, r.left, r.right, r.bottom - 1);
		int lato = std::min(pnt_s(32), alto - pnt_s(6));
		pnt_disegna_icona(dc, r.left + pnt_s(4), r.top + (alto - lato) / 2, lato, oggetto_icona(p.nameid));
		int ls = pnt_s(20), hb = pnt_s(26);
		RECT st = { r.right - pnt_s(8) - ls, r.top + (alto - ls) / 2, r.right - pnt_s(8), r.top + (alto - ls) / 2 + ls };
		RECT bs = { st.left - pnt_s(10) - pnt_s(76), r.top + (alto - hb) / 2, st.left - pnt_s(10), r.top + (alto - hb) / 2 + hb };
		if (g_pref_conferma != 0 && g_pref_conferma == ((static_cast<uint64_t>(p.nameid) << 8) | p.raff)) {
			// secondo clic per togliere un preferito con l'avviso: al posto di History e della stella
			RECT bc = { bs.left, bs.top, st.right, bs.bottom };
			bottone(dc, bc, "Sure? Remove", true, sopra(Z_PREF_TOGLI, k), Z_PREF_TOGLI, k);
		} else {
			stella(dc, st, true, Z_PREF_TOGLI, k);
			bottone(dc, bs, "History", false, sopra(Z_PREF_STORIA, k), Z_PREF_STORIA, k);
		}
		RECT bo = { bs.left - pnt_s(6) - pnt_s(76), bs.top, bs.left - pnt_s(6), bs.bottom };
		bottone(dc, bo, "Offers", false, sopra(Z_PREF_OFFERTE, k), Z_PREF_OFFERTE, k);
		// Avviso di prezzo: pulsante, o campo con le cifre mentre lo si scrive (Invio salva, Esc annulla)
		RECT ba = { bo.left - pnt_s(10) - pnt_s(150), bo.top, bo.left - pnt_s(10), bo.bottom };
		if (g_avviso_k == k) {
			RECT ok = { ba.right - pnt_s(40), ba.top, ba.right, ba.bottom };
			RECT campo = { ba.left, ba.top, ok.left - pnt_s(4), ba.bottom };
			tema_campo(dc, campo, true);
			RECT t = { campo.left + pnt_s(6), campo.top, campo.right - pnt_s(6), campo.bottom };
			std::string cifre = g_avviso_testo.empty() ? "" : numero(_strtoui64(g_avviso_testo.c_str(), nullptr, 10));
			HFONT f = pnt_font(14, false);
			if (cifre.empty())
				pnt_scrivi(dc, t, "max price", C_DEBOLE, f, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
			else
				pnt_scrivi(dc, t, cifre.c_str(), C_TESTO, f, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
			if ((GetTickCount() / 500) % 2 == 0)
				tema_cursore_testo(dc, t.left + pnt_larghezza_testo(dc, cifre.c_str(), f), campo);
			aggiungi(Z_AVVISO_CAMPO, campo, k);
			bottone(dc, ok, "OK", true, sopra(Z_AVVISO_OK, k), Z_AVVISO_OK, k);
		} else if (p.soglia > 0) {
			// avviso attivo: il pulsante lo cambia, la x accanto lo toglie (chiesto da Simone il 05/12/2026)
			RECT bx = { ba.right - pnt_s(30), ba.top, ba.right, ba.bottom };
			RECT bv = { ba.left, ba.top, bx.left - pnt_s(4), ba.bottom };
			bottone(dc, bv, ("Alert: " + zeny(p.soglia)).c_str(), true, sopra(Z_AVVISO, k), Z_AVVISO, k);
			bottone(dc, bx, "x", false, sopra(Z_AVVISO_TOGLI, k), Z_AVVISO_TOGLI, k);
		} else {
			bottone(dc, ba, "Set price alert", false, sopra(Z_AVVISO, k), Z_AVVISO, k);
		}
		RECT cn = { r.left + pnt_s(44), r.top, ba.left - pnt_s(10), r.bottom };
		RECT su = cn, giu = cn;
		su.bottom = r.top + alto / 2 + pnt_s(1);
		giu.top = r.top + alto / 2 + pnt_s(2);
		pnt_scrivi(dc, su, nome_raff(p.nameid, p.raff == 255 ? 0 : p.raff).c_str(), C_TESTO, pnt_font(15, false),
		           DT_LEFT | DT_BOTTOM | DT_END_ELLIPSIS | DT_SINGLELINE);
		std::vector<Pezzo> info;
		if (p.venduti > 0)
			info.push_back({ "Average selling price " + zeny(p.mediana), C_VERDE });
		else
			info.push_back({ "No sales", C_DEBOLE });
		info.push_back({ "  \xB7  sold " + numero(p.venduti), C_DEBOLE });
		if (p.in_vendita > 0)
			info.push_back({ "  \xB7  on sale: " + numero(p.in_vendita) + " in " + std::to_string(p.negozi) + (p.negozi == 1 ? " shop" : " shops"), C_DEBOLE });
		else
			info.push_back({ "  \xB7  nobody sells it now", C_DEBOLE });
		scrivi_pezzi(dc, giu, info, pnt_font(13, false), DT_TOP);
	}
	if (pagine > 1) {
		RECT pg = { corpo.left, corpo.bottom - piede + pnt_s(4), corpo.right - pnt_s(14), corpo.bottom - pnt_s(2) };
		RECT succ = { pg.right - pnt_s(34), pg.top, pg.right, pg.bottom };
		RECT np = { succ.left - pnt_s(120), pg.top, succ.left, pg.bottom };
		RECT prec = { np.left - pnt_s(34), pg.top, np.left, pg.bottom };
		bottone(dc, prec, "<", false, sopra(Z_PPREC), Z_PPREC, 0, g_pref_pag > 0);
		bottone(dc, succ, ">", false, sopra(Z_PSUCC), Z_PSUCC, 0, g_pref_pag + 1 < pagine);
		std::string t = "Page " + std::to_string(g_pref_pag + 1) + " / " + std::to_string(pagine);
		pnt_scrivi(dc, np, t.c_str(), C_TESTO, pnt_font(14, false), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	}
}

// Scheda My shops: i negozi dell'account, due per pagina, con gli oggetti
void disegna_miei(HDC dc, const RECT& a)
{
	// Prototipo A2 (scelto da Simone il 05/12/2026): a sinistra la lista dei negozi come la posta (RODEX), con la
	// banda del titolo di Gravity, lo slot del primo oggetto e la riga scelta azzurra con la striscia del tipo; a
	// destra il negozio scelto con gli slot dell'inventario (12 per la vendita, 5 per l'acquisto, 6 per riga).
	if (!g_miei_pronti) {
		pnt_scrivi(dc, a, "Loading...", C_DEBOLE, pnt_font(15, false), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		return;
	}
	if (g_miei.empty()) {
		RECT r = a;
		if (!scrivi_stato(dc, r, DT_CENTER | DT_VCENTER))
			pnt_scrivi(dc, r, "You have no shops open. Open one with Vending or Open Buying Store.", C_DEBOLE, pnt_font(15, false),
			           DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		return;
	}
	int n = static_cast<int>(g_miei.size());
	int scelto = 0;
	for (int i = 0; i < n; ++i)
		if (g_miei[i].id == g_miei_scelto)
			scelto = i;
	g_miei_scelto = g_miei[scelto].id;
	DWORD ora = GetTickCount();
	auto secondi_rimasti = [&](const NegozioMio& m) {
		uint32_t passati = (ora - m.ricevuto) / 1000;
		return m.secondi > passati ? m.secondi - passati : 0u;
	};
	auto ore = [&](const NegozioMio& m) {
		return tempo(static_cast<uint16_t>(std::min<uint32_t>(secondi_rimasti(m) / 60, 65535))) + " left";
	};
	const int MAX_VENDITA = 12, MAX_ACQUISTO = 5, COLONNE = 6;

	// --- Lista a sinistra ---
	RECT lista = { a.left, a.top, a.left + pnt_s(270), a.bottom };
	pnt_riempi(dc, lista, tema_colore(PntColore::Sfondo));
	pnt_bordo(dc, lista, tema_colore(PntColore::Bordo));
	RECT banda = { lista.left, lista.top, lista.right, lista.top + pnt_s(24) };
	// Negozi aperti / massimo per account: oggi 1 vendita + 1 acquisto. Col premium (#PNT_NEGOZI) il massimo andra'
	// chiesto al server insieme alla lista (da fare piu' avanti, deciso da Simone il 05/12/2026).
	const int NEGOZI_MAX = 2;
	std::string tl = "Your shops (" + std::to_string(n) + " / " + std::to_string(std::max(n, NEGOZI_MAX)) + ")";
	tema_barra_titolo(dc, banda, tl.c_str());
	int alto = pnt_s(62);
	int piede_lista = pnt_s(34);
	int posti = std::max(1, static_cast<int>(lista.bottom - banda.bottom - piede_lista) / alto);
	int pagine = (n + posti - 1) / posti;
	if (pagine <= 1)
		posti = std::max(posti, static_cast<int>(lista.bottom - banda.bottom) / alto);
	pagine = (n + posti - 1) / posti;
	g_miei_pag = std::min(std::max(g_miei_pag, 0), pagine - 1);
	int k = pnt_k(), slot = 32 * k;
	for (int i = 0; i < posti; ++i) {
		int kk = g_miei_pag * posti + i;
		if (kk >= n)
			break;
		const NegozioMio& m = g_miei[kk];
		RECT r = { lista.left + 1, banda.bottom + i * alto, lista.right - 1, banda.bottom + (i + 1) * alto };
		if (kk == scelto) {
			pnt_riempi(dc, r, tema_colore(PntColore::Sopra));
			RECT striscia = { r.left, r.top, r.left + pnt_s(4), r.bottom };
			pnt_riempi(dc, striscia, m.acquisto ? C_ARANCIO : C_VERDE);
		} else if (sopra(Z_MIEI_RIGA, kk)) {
			pnt_riempi(dc, r, tema_colore(PntColore::RigaAlt));
		}
		aggiungi(Z_MIEI_RIGA, r, kk);
		tema_slot(dc, r.left + pnt_s(10), r.top + (alto - slot) / 2, m.oggetti.empty() ? nullptr : oggetto_icona(m.oggetti[0].nameid));
		int tx = r.left + pnt_s(10) + slot + pnt_s(8);
		int lh = pnt_s(17);
		RECT t1 = { tx, r.top + pnt_s(4), r.right - pnt_s(6), r.top + pnt_s(4) + lh + pnt_s(2) };
		std::vector<Pezzo> riga1 = { { m.acquisto ? "Buying  " : "Selling  ", m.acquisto ? C_ARANCIO : C_VERDE }, { m.titolo, C_TESTO } };
		scrivi_pezzi(dc, t1, riga1, pnt_font(14, true), DT_VCENTER);
		RECT t2 = { tx, t1.bottom, r.right - pnt_s(6), t1.bottom + lh };
		std::string s2 = m.nome + "  \xB7  " + citta(m.mappa.c_str()) + " " + std::to_string(m.x) + ", " + std::to_string(m.y);
		pnt_scrivi(dc, t2, s2.c_str(), C_DEBOLE, pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS | DT_SINGLELINE);
		RECT t3 = { tx, t2.bottom, r.right - pnt_s(6), t2.bottom + lh };
		std::string s3 = ore(m) + "  \xB7  " + std::to_string(m.oggetti.size()) + " / " + std::to_string(m.acquisto ? MAX_ACQUISTO : MAX_VENDITA) + " items";
		if (m.stato == 1)
			s3 += "  \xB7  editing";
		else if (m.stato == 2)
			s3 += "  \xB7  closing";
		pnt_scrivi(dc, t3, s3.c_str(), secondi_rimasti(m) < 3600 || m.stato != 0 ? C_ARANCIO : C_DEBOLE, pnt_font(12, false),
		           DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS | DT_SINGLELINE);
		tema_tratteggio(dc, r.left + pnt_s(6), r.right - pnt_s(6), r.bottom - 1);
	}
	if (pagine > 1) {
		RECT pg = { lista.left + pnt_s(8), lista.bottom - piede_lista + pnt_s(4), lista.right - pnt_s(8), lista.bottom - pnt_s(4) };
		RECT prec = { pg.left, pg.top, pg.left + pnt_s(34), pg.bottom };
		RECT succ = { pg.right - pnt_s(34), pg.top, pg.right, pg.bottom };
		bottone(dc, prec, "<", false, sopra(Z_MPREC), Z_MPREC, 0, g_miei_pag > 0);
		bottone(dc, succ, ">", false, sopra(Z_MSUCC), Z_MSUCC, 0, g_miei_pag + 1 < pagine);
		RECT np = { prec.right, pg.top, succ.left, pg.bottom };
		std::string t = std::to_string(g_miei_pag + 1) + " / " + std::to_string(pagine);
		pnt_scrivi(dc, np, t.c_str(), C_TESTO, pnt_font(13, false), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	}

	// --- Negozio scelto a destra ---
	const NegozioMio& m = g_miei[scelto];
	RECT d = { lista.right + pnt_s(14), a.top, a.right, a.bottom };
	RECT t1 = { d.left, d.top + pnt_s(2), d.right, d.top + pnt_s(26) };
	std::vector<Pezzo> riga1 = { { m.acquisto ? "Buying  " : "Selling  ", m.acquisto ? C_ARANCIO : C_VERDE }, { m.titolo, C_TESTO } };
	scrivi_pezzi(dc, t1, riga1, pnt_font(17, true), DT_VCENTER);
	RECT t2 = { d.left, t1.bottom, d.right, t1.bottom + pnt_s(20) };
	int maxi = m.acquisto ? MAX_ACQUISTO : MAX_VENDITA;
	std::vector<Pezzo> riga2 = { { m.nome, C_DEBOLE },
		{ "  \xB7  " + citta(m.mappa.c_str()) + " " + std::to_string(m.x) + ", " + std::to_string(m.y), C_DEBOLE },
		{ "  \xB7  " + ore(m), secondi_rimasti(m) < 3600 ? C_ARANCIO : C_DEBOLE },
		{ "  \xB7  " + std::to_string(m.oggetti.size()) + " / " + std::to_string(maxi) + " items", C_DEBOLE } };
	if (m.stato == 1)
		riga2.push_back({ "  \xB7  being edited (the items are back in your cart)", C_ARANCIO });
	else if (m.stato == 2)
		riga2.push_back({ "  \xB7  closing...", C_ROSSO });
	scrivi_pezzi(dc, t2, riga2, pnt_font(13, false), DT_VCENTER);
	int ys = t2.bottom + pnt_s(8);
	tema_tratteggio(dc, d.left, d.right, ys);
	// Slot, 6 per riga
	int righe = (maxi + COLONNE - 1) / COLONNE;
	int wcella = (d.right - d.left) / COLONNE;
	int alto_riga = slot + pnt_s(44);
	int y0 = ys + pnt_s(12);
	std::string suggerimento;
	int quanti = static_cast<int>(m.oggetti.size());
	int64_t totale = 0;
	for (int j = 0; j < righe * COLONNE && j < maxi; ++j) {
		int cx = d.left + (j % COLONNE) * wcella, cy = y0 + (j / COLONNE) * alto_riga;
		int sx = cx + (wcella - slot) / 2;
		const OggettoMio* o = j < quanti ? &m.oggetti[j] : nullptr;
		tema_slot(dc, sx, cy, o != nullptr ? oggetto_icona(o->nameid) : nullptr);
		if (o == nullptr)
			continue;
		totale += static_cast<int64_t>(o->prezzo) * o->quanti;
		bool finito = o->quanti == 0;
		RECT rs = { sx, cy, sx + slot, cy + slot };
		aggiungi(Z_MIEI_OGGETTO, rs, scelto * 16 + j);
		// quantita' in basso a destra dello slot, come nell'inventario
		RECT rq = { sx, cy, sx + slot + pnt_s(4), cy + slot + pnt_s(2) };
		std::string q = finito ? (m.acquisto ? "done" : "sold") : std::to_string(o->quanti);
		pnt_scrivi(dc, rq, q.c_str(), finito ? C_ARANCIO : C_TESTO, pnt_font(11, true), DT_RIGHT | DT_BOTTOM | DT_SINGLELINE);
		RECT rn = { cx + pnt_s(2), cy + slot + pnt_s(2), cx + wcella - pnt_s(2), cy + slot + pnt_s(20) };
		std::string nome = nome_raff(o->nameid, o->refine);
		pnt_scrivi(dc, rn, nome.c_str(), finito ? C_DEBOLE : C_TESTO, pnt_font(12, false), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		RECT rp = { cx, rn.bottom, cx + wcella, rn.bottom + pnt_s(18) };
		std::string prezzo = zeny(o->prezzo) + (m.acquisto ? " each" : "");
		pnt_scrivi(dc, rp, prezzo.c_str(), finito ? C_DEBOLE : C_TESTO, pnt_font(12, !finito), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		if (sopra(Z_MIEI_OGGETTO, scelto * 16 + j)) {
			// quello che non c'e' gia' sotto lo slot: quanto rende (o costa) tutto il blocco (Simone, 05/12/2026)
			int64_t blocco = static_cast<int64_t>(o->prezzo) * o->quanti;
			if (finito)
				suggerimento = m.acquisto ? "Done: you bought all you wanted" : "Sold out";
			else if (m.acquisto)
				suggerimento = "Buying all " + std::to_string(o->quanti) + " costs " + zeny(blocco);
			else
				suggerimento = "Selling all " + std::to_string(o->quanti) + " earns you " + zeny(blocco);
			if (o->carte)
				suggerimento += "  \xB7  with cards";
		}
	}
	// Riga del totale sotto gli slot
	int yt = y0 + righe * alto_riga + pnt_s(2);
	tema_tratteggio(dc, d.left, d.right, yt);
	RECT rt = { d.left, yt + pnt_s(4), d.right, yt + pnt_s(26) };
	if (m.acquisto) {
		std::vector<Pezzo> pt = { { "Zeny left in the shop:  ", C_DEBOLE }, { zeny(m.budget), C_TESTO },
			{ "  \xB7  to buy everything: " + zeny(totale), C_DEBOLE } };
		scrivi_pezzi(dc, rt, pt, pnt_font(13, false), DT_VCENTER);
	} else {
		std::vector<Pezzo> pt = { { "If everything sells:  ", C_DEBOLE }, { zeny(totale), C_VERDE } };
		scrivi_pezzi(dc, rt, pt, pnt_font(13, false), DT_VCENTER);
	}
	// Piede: fondo chiaro, messaggi e pulsanti Edit (solo vendita, solo il personaggio del negozio) e Close (due clic)
	int hp = pnt_s(40);
	RECT piede = { d.left - pnt_s(14), d.bottom - hp, a.right, a.bottom };
	pnt_riempi(dc, piede, tema_colore(PntColore::Pannello));
	RECT linea = { piede.left, piede.top, piede.right, piede.top + 1 };
	pnt_riempi(dc, linea, tema_colore(PntColore::Bordo));
	int hb = pnt_s(28);
	RECT bc = { piede.right - pnt_s(8) - pnt_s(100), piede.top + (hp - hb) / 2, piede.right - pnt_s(8), piede.top + (hp - hb) / 2 + hb };
	bool conferma = g_miei_conferma == m.id;
	bottone(dc, bc, conferma ? "Sure? Close" : "Close", conferma, sopra(Z_MIEI_CHIUDI, scelto), Z_MIEI_CHIUDI, scelto, m.stato != 2);
	RECT be = { bc.left - pnt_s(8) - pnt_s(100), bc.top, bc.left - pnt_s(8), bc.bottom };
	if (!m.acquisto)
		bottone(dc, be, "Edit", false, sopra(Z_MIEI_MODIFICA, scelto), Z_MIEI_MODIFICA, scelto, m.mio && m.qui && m.stato != 2);
	RECT msg = { d.left, piede.top, (m.acquisto ? bc.left : be.left) - pnt_s(10), piede.bottom };
	// Perche' Edit e' spento: accanto al pulsante, arancio come un avviso (Simone, 05/12/2026)
	std::string perche;
	if (!m.acquisto && !m.mio)
		perche = "Log in with " + m.nome + " to edit";
	else if (!m.acquisto && !m.qui)
		perche = "Go to " + citta(m.mappa.c_str()) + " to edit";
	if (!perche.empty() && m.stato == 0) {
		HFONT fa = pnt_font(13, true);
		int wa = pnt_larghezza_testo(dc, perche.c_str(), fa);
		RECT ra = { std::max<LONG>(msg.left, msg.right - wa), msg.top, msg.right, msg.bottom };
		pnt_scrivi(dc, ra, perche.c_str(), C_ARANCIO, fa, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		msg.right = ra.left - pnt_s(12);
	}
	if (!scrivi_stato(dc, msg))
		pnt_scrivi(dc, msg, "Mouse over an item: total of the stack", C_DEBOLE, pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
	if (!suggerimento.empty())
		tema_suggerimento(dc, g_hover_x + pnt_s(14), g_hover_y + pnt_s(20), suggerimento.c_str());
}

// Tendina del refine (+0..+10), sopra a tutto
void disegna_tendina_raff(HDC dc)
{
	if (!g_raff_tendina || !g_storia_aperta || g_raff_rect.right <= g_raff_rect.left)
		return;
	int h = pnt_s(26);
	RECT box = { g_raff_rect.left, g_raff_rect.bottom + pnt_s(2), g_raff_rect.right, g_raff_rect.bottom + pnt_s(2) + h * 11 };
	tema_tendina(dc, box);
	aggiungi(Z_FINESTRA, box);
	for (int k = 0; k <= 10; ++k) {
		RECT r = { box.left + 1, box.top + h * k, box.right - 1, box.top + h * (k + 1) };
		if (k == g_storia_raff || sopra(Z_RAFF, k))
			tema_riga(dc, r, 0, true);
		std::string t = "+" + std::to_string(k);
		pnt_scrivi(dc, r, t.c_str(), C_TESTO, pnt_font(14, k == g_storia_raff), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		aggiungi(Z_RAFF, r, k);
	}
}

void disegna_finestra(HDC dc)
{
	g_aree_prima.swap(g_aree);
	g_aree.clear();
	RECT f = finestra();
	int pad = pnt_s(12);
	// Barra del titolo
	RECT tt = { f.left, f.top, f.right, f.top + pnt_s(30) };
	if (!g_ridotto) {
		tema_finestra(dc, f);
		aggiungi(Z_FINESTRA, f);
	}
	std::string titolo = "Market Catalog";
	if (g_ridotto)
		titolo += "   (+ to open again)";
	tema_barra_titolo(dc, tt, titolo.c_str(), oggetto_icona(icona_titolo()));
	aggiungi(g_ridotto ? Z_BARRA : Z_TITOLO, tt);
	int lb = pnt_s(26);
	RECT chiudi = { tt.right - pnt_s(4) - lb, tt.top + pnt_s(2), tt.right - pnt_s(4), tt.bottom - pnt_s(2) };
	tema_pulsante_titolo(dc, chiudi, "x", sopra(Z_CHIUDI), true);
	aggiungi(Z_CHIUDI, chiudi);
	RECT riduci = { chiudi.left - lb, chiudi.top, chiudi.left, chiudi.bottom };
	tema_pulsante_titolo(dc, riduci, g_ridotto ? "+" : "_", sopra(Z_RIDUCI), false);
	aggiungi(Z_RIDUCI, riduci);
	if (g_ridotto)
		return;

	// Barra 1: schede Buy / Sell to stores / Price history / My shops
	int y = tt.bottom + pnt_s(8), hb = pnt_s(28);
	int x = f.left + pad;
	struct { const char* t; Zona z; bool acceso; bool attivo; } schede[] = {
		{ "Buy", Z_BUY, vista_offerte() && g_scheda == 0, true }, { "Sell to stores", Z_SELL, vista_offerte() && g_scheda == 1, true },
		{ "Price history", Z_STORIA, g_storia_aperta, true }, { "My shops", Z_MIEI, g_miei_aperti, true } };
	for (auto& sc : schede) {
		RECT r = { x, y, x + tema_larghezza_scheda(dc, sc.t), y + hb };
		tema_scheda(dc, r, sc.t, sc.acceso, sc.attivo && sopra(sc.z), sc.attivo);
		if (sc.attivo)
			aggiungi(sc.z, r);
		x = r.right + pnt_s(4);
	}
	y += hb + pnt_s(8);
	tema_separatore(dc, f.left + 1, f.right - 1, y);

	// Barra 2: ricerca, Search, zeny
	y += pnt_s(8);
	std::string soldi = g_zeny >= 0 ? zeny(g_zeny) : "";
	int wz = soldi.empty() ? 0 : pnt_larghezza_testo(dc, soldi.c_str(), pnt_font(13, true)) + pnt_s(16);
	RECT tz = { f.right - pad - wz, y, f.right - pad, y + pnt_s(34) };
	RECT cerca = { tz.left - pnt_s(8) - pnt_s(100), y, tz.left - pnt_s(8), y + pnt_s(34) };
	RECT pref = { cerca.left - pnt_s(8) - pnt_s(40), y, cerca.left - pnt_s(8), y + pnt_s(34) }; // lista dei preferiti
	RECT campo = { f.left + pad, y, pref.left - pnt_s(8), y + pnt_s(34) };
	disegna_campo(dc, campo);
	bottone(dc, pref, "", g_pref_aperti, sopra(Z_PREF), Z_PREF);
	{
		int ls = pnt_s(20);
		RECT s = { (pref.left + pref.right - ls) / 2, (pref.top + pref.bottom - ls) / 2, (pref.left + pref.right + ls) / 2, (pref.top + pref.bottom + ls) / 2 };
		tema_stella(dc, s, !g_preferiti.empty(), sopra(Z_PREF));
	}
	bottone(dc, cerca, "Search", true, sopra(Z_CERCA), Z_CERCA);
	if (!soldi.empty())
		pnt_scrivi(dc, tz, soldi.c_str(), C_TESTO, pnt_font(13, true), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
	y = campo.bottom + pnt_s(8);
	tema_separatore(dc, f.left + 1, f.right - 1, y);

	// Corpo: colonna dei filtri (Advanced, offerte) e a destra il contenuto
	int corpo = y + 1;
	RECT destra = { f.left + pad, corpo + pnt_s(6), f.right - pad, f.bottom - pnt_s(6) };
	// g_h_filtri resta quello di Buy anche nelle altre schede: stessa altezza minima per tutte (Simone, 05/12/2026)
	if (vista_offerte() && g_filtri_chiusi) {
		// Filtri chiusi: resta solo la linea con il pulsante per riaprirli (i filtri scelti valgono lo stesso)
		RECT sep = { f.left + pad + pnt_s(11), corpo, f.left + pad + pnt_s(12), f.bottom - 1 };
		pnt_riempi(dc, sep, tema_colore(PntColore::Bordo));
		int cy = (corpo + f.bottom) / 2;
		RECT b = { sep.left - pnt_s(10), cy - pnt_s(28), sep.left + pnt_s(11), cy + pnt_s(28) };
		bottone(dc, b, ">", filtri_attivi(), sopra(Z_FILTRI_APRI), Z_FILTRI_APRI);
		destra.left = b.right + pnt_s(10);
	} else if (vista_offerte()) {
		int wf = pnt_s(230);
		int fondo = disegna_filtri(dc, f.left + pad, f.left + pad + wf, corpo + pnt_s(4));
		RECT sep = { f.left + pad + wf + pnt_s(11), corpo, f.left + pad + wf + pnt_s(12), f.bottom - 1 };
		pnt_riempi(dc, sep, tema_colore(PntColore::Bordo));
		// pulsante a meta' della linea: chiude la colonna dei filtri (chiesto da Simone il 05/12/2026)
		int cy = (corpo + f.bottom) / 2;
		RECT b = { sep.left - pnt_s(10), cy - pnt_s(28), sep.left + pnt_s(11), cy + pnt_s(28) };
		bottone(dc, b, "<", false, sopra(Z_FILTRI_APRI), Z_FILTRI_APRI);
		destra.left = sep.right + pnt_s(12);
		// Altezza minima: la colonna dei filtri sta sempre dentro (anche ridimensionando), mai oltre lo schermo
		float minimo = (fondo + pnt_s(14) - f.top) / S();
		float massimo = pnt_schermo_altezza() > 0 ? (pnt_schermo_altezza() - pnt_s(10)) / S() : 2000.0f;
		g_h_filtri = std::min(minimo, massimo);
		if (g_h < g_h_filtri)
			g_h = g_h_filtri;
	}

	// Riga informazioni / stato
	RECT info = { destra.left, destra.top, destra.right, destra.top + pnt_s(24) };
	if (!vista_offerte()) {
		// Price history, preferiti, My shops: niente riga di stato (il messaggio va nella riga del titolo della vista)
		info.bottom = destra.top - pnt_s(2);
	} else if (stato_attivo()) {
		pnt_scrivi(dc, info, g_stato.c_str(), g_stato_colore, pnt_font(14, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
	} else if (vista_offerte() && g_avanzata && g_filtri_cambiati && !g_attesa) {
		pnt_scrivi(dc, info, "Filters changed: press Search (or Enter) to apply them.", C_ACCENTO, pnt_font(14, true),
		           DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
	} else if (vista_offerte() && g_ha_cercato && !g_attesa) {
		std::string t;
		t = "Results for " + g_cercato_nome;
		if (!g_filtri_usati.empty())
			t += "  \xB7  filters: " + g_filtri_usati;
		pnt_scrivi(dc, info, t.c_str(), C_DEBOLE, pnt_font(14, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
	}

	if (g_pref_aperti) {
		RECT st = { destra.left, info.bottom + pnt_s(6), destra.right, destra.bottom - pnt_s(6) };
		disegna_preferiti(dc, st);
	} else if (g_miei_aperti) {
		RECT st = { destra.left, info.bottom + pnt_s(6), destra.right, destra.bottom - pnt_s(6) };
		disegna_miei(dc, st);
	} else if (g_storia_aperta) {
		RECT st = { destra.left, info.bottom + pnt_s(6), destra.right, destra.bottom - pnt_s(6) };
		disegna_scheda_storia(dc, st);
	} else {
		// Offerte
		int piede = pnt_s(36);
		RECT ris = { destra.left, info.bottom + pnt_s(4), destra.right, destra.bottom - piede };
		disegna_risultati(dc, ris);

		// Piede: quante offerte a sinistra, pagine a destra
		RECT pg = { destra.left, destra.bottom - piede + pnt_s(4), destra.right - pnt_s(14), destra.bottom - pnt_s(2) };
		RECT succ = { pg.right - pnt_s(34), pg.top, pg.right, pg.bottom };
		RECT np = { succ.left - pnt_s(120), pg.top, succ.left, pg.bottom };
		RECT prec = { np.left - pnt_s(34), pg.top, np.left, pg.bottom };
		bottone(dc, prec, "<", false, sopra(Z_PREC), Z_PREC, 0, g_pagina > 0);
		bottone(dc, succ, ">", false, sopra(Z_SUCC), Z_SUCC, 0, g_pagina + 1 < g_pagine);
		std::string pagine = g_pagine > 0 ? "Page " + std::to_string(g_pagina + 1) + " / " + std::to_string(g_pagine) : "";
		pnt_scrivi(dc, np, pagine.c_str(), C_TESTO, pnt_font(14, false), DT_CENTER | DT_VCENTER);
		if (g_ha_cercato && !g_attesa && g_totale > 0) {
			RECT sx = { pg.left, pg.top, prec.left - pnt_s(10), pg.bottom };
			std::string t = std::to_string(g_totale) + (g_totale == 1 ? " offer" : " offers") + ", nearest first (fee)  \xB7  right-click: item details";
			pnt_scrivi(dc, sx, t.c_str(), C_DEBOLE, pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
		}
	}

	// Angolo per ridimensionare
	RECT angolo = { f.right - pnt_s(16), f.bottom - pnt_s(16), f.right, f.bottom };
	tema_angolo(dc, f);
	aggiungi(Z_ANGOLO, angolo);

	// Tendina e suggerimenti sopra a tutto
	disegna_tendina_raff(dc);
	disegna_suggerimenti(dc, campo);
}

// --- Azioni --------------------------------------------------------------------------------------------------------

// Buy e Sell to stores tengono ciascuna la sua ricerca e i suoi filtri (deciso da Simone il 05/12/2026): tornando su
// una scheda si rifa' la sua ultima ricerca (i risultati di prima possono essere vecchi, e il server tiene solo
// l'ultima ricerca per le pagine).
struct StatoScheda {
	std::string testo;
	std::vector<uint32_t> cercato;
	std::string cercato_nome;
	uint32_t scelto_id = 0;
	std::string scelto_testo;
	bool ha_cercato = false;
	uint8_t tipi = 0;
	bool classe = false;
	uint32_t armi = 0;
	int modo_carte = 0;
	bool qui = false;
	std::string filtro[N_CAMPI];
	std::vector<Riga> righe; // ultimi risultati della scheda (si mostrano subito tornandoci)
	int pagina = 0, pagine = 0, totale = 0;
};
StatoScheda g_schede[2];

// Ricerca della scheda di adesso, appena il server la accetta (vedi g_cerca_dopo)
void rifai_ricerca()
{
	if (!g_ha_cercato)
		return;
	g_risultati_vecchi = !g_righe.empty();
	DWORD ora = GetTickCount();
	if (!g_attesa && (g_ultimo_invio == 0 || ora - g_ultimo_invio >= PAUSA_RICERCHE))
		manda_cerca(g_cercato);
	else
		g_cerca_dopo = (g_ultimo_invio != 0 ? g_ultimo_invio : ora) + PAUSA_RICERCHE;
}

// rifai = false: la ricerca la fa gia' il server (@market con un testo)
void cambia_scheda(int s, bool rifai = true)
{
	if (g_scheda == s)
		return;
	StatoScheda& v = g_schede[g_scheda == 1 ? 1 : 0];
	v.testo = g_testo;
	v.cercato = g_cercato;
	v.cercato_nome = g_cercato_nome;
	v.scelto_id = g_scelto_id;
	v.scelto_testo = g_scelto_testo;
	v.ha_cercato = g_ha_cercato;
	v.tipi = g_tipi;
	v.classe = g_classe;
	v.armi = g_armi;
	v.modo_carte = g_modo_carte;
	v.qui = g_qui;
	for (int k = 0; k < N_CAMPI; ++k)
		v.filtro[k] = g_filtro[k];
	if (g_scheda_risultati == g_scheda) { // i risultati sono di questa scheda (non di una ricerca ancora in viaggio)
		v.righe = g_righe;
		v.pagina = g_pagina;
		v.pagine = g_pagine;
		v.totale = g_totale;
	}

	g_scheda = s;
	const StatoScheda& n = g_schede[s == 1 ? 1 : 0];
	g_testo = n.testo;
	g_cursore = g_testo.size();
	g_cercato = n.cercato;
	g_cercato_nome = n.cercato_nome;
	g_scelto_id = n.scelto_id;
	g_scelto_testo = n.scelto_testo;
	g_ha_cercato = n.ha_cercato;
	g_tipi = n.tipi;
	g_classe = n.classe;
	g_armi = n.armi;
	g_modo_carte = n.modo_carte;
	g_qui = n.qui;
	for (int k = 0; k < N_CAMPI; ++k) {
		g_filtro[k] = n.filtro[k];
		g_filtro_cur[k] = g_filtro[k].size();
	}
	g_campo = 0;
	g_filtri_cambiati = false;
	g_filtri_usati.clear();
	// risultati di prima della scheda, subito; poi la stessa ricerca rifatta sul server
	g_righe = n.righe;
	g_pagina = n.pagina;
	g_pagine = n.pagine;
	g_totale = n.totale;
	g_scheda_risultati = s;
	g_attesa = false; // una ricerca dell'altra scheda ancora in viaggio non conta piu'
	g_cerca_dopo = 0;
	g_risultati_vecchi = false;
	g_sugg_testo = g_testo; // niente suggerimenti finche' non si scrive
	g_sugg_aperti = false;
	g_stato.clear();
	if (rifai)
		rifai_ricerca();
}

// Pulsanti Who sells / Who buys della finestra delle informazioni di un oggetto (chi_vende.cpp, 06/12/2026): il catalogo
// aperto sulla scheda s (0 Buy, 1 Sell to stores) con quell'oggetto cercato, come se fosse stato scelto dai suggerimenti.
int g_apri_scheda = -1;     // richiesta in attesa di ZC_CAT_APRI (catalogo chiuso)
uint32_t g_apri_id = 0;
int g_apri_raff = -1;
DWORD g_apri_quando = 0;
DWORD g_comprabili_chiesti = 0;

// raff >= 0 (Who sells su un equipaggiamento): filtro Refine da raff a raff, cosi' si trova proprio quel +N (Simone,
// 06/12/2026). Gli altri filtri si azzerano sempre, come scegliendo un oggetto dai suggerimenti.
void vai_oggetto(int s, uint32_t id, int raff)
{
	g_ridotto = false;
	g_storia_aperta = false;
	cambia_scheda(s == 1 ? 1 : 0, false);
	g_campo = 0;
	g_fuoco = true;
	pulisci_filtri();
	if (raff >= 0 && s != 1) {
		g_filtro[4] = g_filtro[5] = std::to_string(raff);
		g_filtro_cur[4] = g_filtro_cur[5] = g_filtro[4].size();
	}
	cerca_id(id, false);
	pnt_ridisegna();
}

void apri_negozio(int i)
{
	if (i < 0 || i >= static_cast<int>(g_righe.size()))
		return;
	if (g_risultati_vecchi || g_cerca_dopo != 0 || g_attesa) {
		stato("Updating the results: click again in a moment.", C_DEBOLE, 2000);
		return;
	}
	const Riga& r = g_righe[i];
	uint32_t d[3] = { r.npc_id, r.store_id, r.nameid };
	if (pnt_manda(CZ_CAT_NEGOZIO, d, sizeof(d))) {
		g_ridotto = true; // la finestra del negozio deve vedersi
		g_fuoco = false;
		g_sugg_aperti = false;
	}
}

void pagina(int p)
{
	if (p < 0 || p >= g_pagine || g_attesa)
		return;
	uint16_t v = static_cast<uint16_t>(p);
	if (pnt_manda(CZ_CAT_PAGINA, &v, sizeof(v))) {
		g_attesa = true;
		g_attesa_da = GetTickCount();
	}
}

void chiudi()
{
	g_aperto = false;
	g_fuoco = false;
	g_sugg_aperti = false;
	g_trascina = g_ridimensiona = false;
}

void clic(const Area* a)
{
	if (a == nullptr)
		return;
	if (a->z != Z_CAMPO && a->z != Z_SUGG && a->z != Z_CERCA)
		g_sugg_aperti = false;
	if (a->z != Z_RAFF_APRI && a->z != Z_RAFF)
		g_raff_tendina = false;
	if (a->z != Z_MIEI_CHIUDI)
		g_miei_conferma = 0; // "Sure? Close" vale solo per il clic subito dopo
	if (a->z != Z_PREF_TOGLI && a->z != Z_STELLA_SUGG && a->z != Z_STELLA_RIGA && a->z != Z_STELLA_STORIA)
		g_pref_conferma = 0; // anche "Sure? Remove" del preferito
	if (a->z != Z_AVVISO_CAMPO && a->z != Z_AVVISO_OK && a->z != Z_AVVISO)
		g_avviso_k = -1; // un clic altrove annulla l'avviso che si stava scrivendo
	switch (a->z) {
		case Z_CHIUDI: chiudi(); break;
		case Z_RIDUCI:
			g_ridotto = !g_ridotto;
			break;
		case Z_FILTRI_APRI:
			g_filtri_chiusi = !g_filtri_chiusi;
			if (g_filtri_chiusi)
				g_campo = 0; // i campi dei filtri non si vedono: la tastiera torna alla ricerca
			break;
		case Z_BUY: g_storia_aperta = false; apri_vista(0); cambia_scheda(0); break;
		case Z_SELL: g_storia_aperta = false; apri_vista(0); cambia_scheda(1); break;
		case Z_PREF: apri_vista(g_pref_aperti ? 0 : 1); break;
		case Z_MIEI: apri_vista(2); break;
		case Z_STELLA_SUGG:
			if (a->indice >= 0 && a->indice < static_cast<int>(g_sugg.size()))
				cambia_preferito(g_sugg[a->indice]->id, 0);
			g_sugg_aperti = true; // la tendina resta aperta: si possono segnare piu' oggetti
			break;
		case Z_STELLA_RIGA:
			if (a->indice >= 0 && a->indice < static_cast<int>(g_righe.size())) {
				const Riga& r = g_righe[a->indice];
				cambia_preferito(r.nameid, r.tipo == 4 || r.tipo == 5 ? r.refine : 255);
			}
			break;
		case Z_STELLA_STORIA:
			cambia_preferito(g_storia_id, g_storia_raff);
			break;
		case Z_PREF_TOGLI:
			if (a->indice >= 0 && a->indice < static_cast<int>(g_preferiti.size()))
				cambia_preferito(g_preferiti[a->indice].nameid, g_preferiti[a->indice].raff);
			break;
		case Z_PREF_OFFERTE:
			if (a->indice >= 0 && a->indice < static_cast<int>(g_preferiti.size())) {
				Preferito p = g_preferiti[a->indice];
				apri_vista(0);
				cambia_scheda(0, false); // la ricerca e' quella del preferito, qui sotto
				pulisci_filtri(); // filtri puliti; per un equipaggiamento raffinabile solo quel raffinamento
				if (p.raff != 255) {
					g_filtro[4] = g_filtro[5] = std::to_string(p.raff);
					g_filtro_cur[4] = g_filtro_cur[5] = g_filtro[4].size();
				}
				cerca_id(p.nameid);
			}
			break;
		case Z_PREF_STORIA:
			if (a->indice >= 0 && a->indice < static_cast<int>(g_preferiti.size())) {
				Preferito p = g_preferiti[a->indice];
				apri_vista(0);
				g_storia_lista.clear();
				g_testo = nome_con_slot(p.nameid);
				g_cursore = g_testo.size();
				g_sugg_testo = g_testo;
				storia_apri(p.nameid, p.raff);
			}
			break;
		case Z_AVVISO_TOGLI:
			manda_avviso(a->indice, 0);
			break;
		case Z_AVVISO:
			if (a->indice >= 0 && a->indice < static_cast<int>(g_preferiti.size())) {
				int attivi = 0;
				for (auto& q : g_preferiti)
					attivi += q.soglia > 0 ? 1 : 0;
				if (g_preferiti[a->indice].soglia == 0 && attivi >= AVVISI_MAX) {
					stato("You can have up to " + std::to_string(AVVISI_MAX) + " price alerts: remove one first (x).", C_ARANCIO);
					break;
				}
				g_avviso_k = a->indice;
				uint32_t s = g_preferiti[a->indice].soglia;
				g_avviso_testo = s > 0 ? std::to_string(s) : "";
				stato("Write the max price: you get a mail when someone sells it for that or less. Enter saves, Esc cancels.", C_ACCENTO, 15000);
			}
			break;
		case Z_AVVISO_CAMPO: break;
		case Z_AVVISO_OK: salva_avviso(); break;
		case Z_PPREC: g_pref_pag--; break;
		case Z_PSUCC: g_pref_pag++; break;
		case Z_MIEI_RIGA:
			if (a->indice >= 0 && a->indice < static_cast<int>(g_miei.size()))
				g_miei_scelto = g_miei[a->indice].id;
			break;
		case Z_MPREC: g_miei_pag--; break;
		case Z_MSUCC: g_miei_pag++; break;
		case Z_MIEI_MODIFICA:
			if (a->indice >= 0 && a->indice < static_cast<int>(g_miei.size())) {
				azione_mio(2, g_miei[a->indice].id);
				g_ridotto = true; // si apre la finestra del Vending: deve vedersi
				g_fuoco = false;
			}
			break;
		case Z_MIEI_CHIUDI:
			if (a->indice >= 0 && a->indice < static_cast<int>(g_miei.size())) {
				uint32_t id = g_miei[a->indice].id;
				if (g_miei_conferma != id) {
					g_miei_conferma = id; // primo clic: "Sure? Close"
				} else {
					g_miei_conferma = 0;
					azione_mio(1, id);
				}
			}
			break;
		case Z_LISTA:
			if (a->indice >= 0 && a->indice < static_cast<int>(g_storia_lista.size()))
				storia_apri(g_storia_lista[a->indice]->id);
			break;
		case Z_LPREC: g_storia_lista_pag--; break;
		case Z_LSUCC: g_storia_lista_pag++; break;
		case Z_RAFF_APRI: g_raff_tendina = !g_raff_tendina; break;
		case Z_RAFF:
			g_raff_tendina = false;
			if (a->indice >= 0 && a->indice <= 10 && a->indice != g_storia_raff) {
				g_storia_raff = a->indice;
				storia_chiedi();
			}
			break;
		case Z_TIPO:
			if (a->indice >= 0 && a->indice < N_TIPI)
				g_tipi = TIPI[a->indice].bit == 0 ? 0 : static_cast<uint8_t>(g_tipi ^ TIPI[a->indice].bit);
			filtri_cambiati();
			break;
		case Z_CLASSE: g_classe = a->indice == 1; filtri_cambiati(); break;
		case Z_DOVE: g_qui = a->indice == 1; filtri_cambiati(); break;
		case Z_ARMA:
			if (a->indice >= 0 && a->indice < N_ARMI)
				g_armi = ARMI[a->indice].bit == 0 ? 0 : (g_armi ^ ARMI[a->indice].bit);
			filtri_cambiati();
			break;
		case Z_MODO_CARTE:
			g_modo_carte = std::min(std::max(a->indice, 0), 2);
			filtri_cambiati();
			break;
		case Z_PULISCI:
			pulisci_filtri();
			filtri_cambiati();
			break;
		case Z_FILTRO:
			if (a->indice > 0 && a->indice < N_CAMPI) {
				g_fuoco = true;
				g_campo = a->indice;
				g_filtro_cur[g_campo] = g_filtro[g_campo].size();
				g_sugg_aperti = false;
			}
			break;
		case Z_STORIA: // scheda Price history (in alto)
			apri_vista(0);
			g_storia_aperta = true;
			if (g_storia_id != 0)
				storia_chiedi();
			break;
		case Z_RIGA:
			if (a->indice >= 0 && a->indice < static_cast<int>(g_righe.size()))
			{
				g_storia_lista.clear(); // dalla riga: niente lista di risultati da cui tornare
				// raffinamento solo per armi e armature (tipo 4/5 del client): per le altre niente tendina del refine
				const Riga& r = g_righe[a->indice];
				storia_apri(r.nameid, r.tipo == 4 || r.tipo == 5 ? r.refine : 255);
			}
			break;
		case Z_INDIETRO: g_storia_id = 0; g_raff_tendina = false; break; // Price history: di nuovo la lista
		case Z_GIORNI:
			g_storia_giorni = a->indice == 30 ? 30 : 7;
			storia_chiedi();
			break;
		case Z_CAMPO: {
			g_fuoco = true;
			g_campo = 0;
			// cursore dove si e' cliccato (circa)
			g_cursore = g_testo.size();
			g_sugg_aperti = !g_sugg.empty();
			break;
		}
		case Z_CERCA: cerca_testo(); break;
		case Z_SUGG:
			if (a->indice >= 0 && a->indice < static_cast<int>(g_sugg.size()))
				cerca_id(g_sugg[a->indice]->id, true);
			break;
		case Z_APRI: apri_negozio(a->indice); break;
		case Z_PREC: pagina(g_pagina - 1); break;
		case Z_SUCC: pagina(g_pagina + 1); break;
		default: break;
	}
	// Un clic dentro la finestra (filtri, schede, righe...) lascia la tastiera al catalogo, sul campo di prima:
	// cosi' Invio cerca invece di aprire la chat del gioco. Si perde solo cliccando fuori.
	if (g_aperto && !g_ridotto)
		g_fuoco = true;
}

} // namespace

// --- Interfaccia per gli altri moduli ------------------------------------------------------------------------------

void catalogo_pacchetto(uint16_t tipo, const char* d, int n)
{
	switch (tipo) {
		case ZC_CAT_APRI: {
			g_aperto = true;
			g_ridotto = false;
			std::string t = n > 1 ? std::string(d + 1, strnlen(d + 1, n - 1)) : std::string();
			// Con un testo il server cerca subito nella sua scheda; senza, si resta sulla scheda lasciata (06/12/2026,
			// Simone: prima si tornava su Buy con i risultati di Sell to stores) e la sua ricerca si rifa' (il server
			// la dimentica alla chiusura e al cambio di mappa).
			if (!t.empty() && n >= 1)
				cambia_scheda(d[0] == 1 ? 1 : 0, false);
			g_campo = 0;
			g_storia_aperta = false;
			g_pref_aperti = g_miei_aperti = false;
			if (!t.empty()) { // il server cerca subito: qui solo il testo e gli id (per cambiare scheda)
				g_ha_cercato = true;
				g_testo = t;
				g_cercato.clear();
				for (auto* o : cerca_nome(t, 200))
					g_cercato.push_back(o->id);
				g_cercato_nome = "\"" + t + "\"";
				g_attesa = true;
				g_attesa_da = GetTickCount();
			}
			g_cursore = g_testo.size();
			g_fuoco = true;
			g_sugg_testo = g_testo; // niente suggerimenti finche' non si scrive
			g_sugg_aperti = false;
			oggetti_pronti();
			bool oggetto = t.empty() && g_apri_scheda >= 0 && g_apri_id != 0 && GetTickCount() - g_apri_quando < 10000;
			if (t.empty()) {
				g_attesa = false;
				g_cerca_dopo = 0;
				if (oggetto)
					vai_oggetto(g_apri_scheda, g_apri_id, g_apri_raff); // Who sells / Who buys: niente ricerca di prima
				else
					rifai_ricerca();
			}
			g_apri_scheda = -1;
			g_apri_id = 0;
			pnt_log("catalogo: aperto dal server");
			break;
		}
		case ZC_CAT_RISULTATI: {
			if (n < 8)
				return;
			if ((d[0] == 1 ? 1 : 0) != g_scheda)
				break; // risposta a una ricerca dell'altra scheda, arrivata dopo il cambio
			g_attesa = false;
			g_risultati_vecchi = false;
			g_scheda_risultati = d[0] == 1 ? 1 : 0;
			uint16_t p, pp, tot;
			memcpy(&p, d + 1, 2);
			memcpy(&pp, d + 3, 2);
			memcpy(&tot, d + 5, 2);
			uint8_t quante = static_cast<uint8_t>(d[7]);
			if (n < 8 + quante * static_cast<int>(sizeof(Riga)))
				return;
			g_pagina = p;
			g_pagine = pp;
			g_totale = tot;
			g_righe.resize(quante);
			if (quante > 0)
				memcpy(g_righe.data(), d + 8, quante * sizeof(Riga));
			for (auto& r : g_righe)
				if (g_scheda_risultati == 0 && r.abituale > 0)
					g_abituali[chiave_abituale(r.nameid, r.refine)] = r.abituale;
			if (g_stato == "Searching...")
				g_stato.clear();
			break;
		}
		case ZC_CAT_CONTE: {
			if (n < 2)
				return;
			uint8_t scheda = static_cast<uint8_t>(d[0]), quante = static_cast<uint8_t>(d[1]);
			if (n < 2 + 10 * quante)
				return;
			DWORD ora = GetTickCount();
			for (int k = 0; k < quante; ++k) {
				uint32_t id, pezzi;
				uint16_t negozi;
				memcpy(&id, d + 2 + 10 * k, 4);
				memcpy(&negozi, d + 6 + 10 * k, 2);
				memcpy(&pezzi, d + 8 + 10 * k, 4);
				Conta& c = g_conte[(static_cast<uint64_t>(scheda) << 32) | id];
				c.negozi = negozi;
				c.pezzi = pezzi;
				c.quando = ora;
			}
			break;
		}
		case ZC_CAT_AVVISO: {
			std::string t(d, strnlen(d, n));
			g_attesa = false;
			stato(t, C_ARANCIO);
			break;
		}
		case ZC_CAT_PREFERITI: { // <n>.B (<nameid>.L <raff>.B <mediana>.L <venduti>.L <in vendita>.L <negozi>.W) * n
			if (n < 1)
				break;
			g_preferiti.clear();
			for (int k = 0; k < static_cast<uint8_t>(d[0]) && 1 + 23 * (k + 1) <= n; ++k) {
				const char* p = d + 1 + 23 * k;
				Preferito f;
				memcpy(&f.nameid, p, 4);
				f.raff = static_cast<uint8_t>(p[4]);
				memcpy(&f.mediana, p + 5, 4);
				memcpy(&f.venduti, p + 9, 4);
				memcpy(&f.in_vendita, p + 13, 4);
				memcpy(&f.negozi, p + 17, 2);
				memcpy(&f.soglia, p + 19, 4);
				g_preferiti.push_back(f);
			}
			g_preferiti_pronti = true;
			break;
		}
		case ZC_CAT_MIEI: { // <indice>.B <totale>.B <negozio>: vedi miei_dll in projectnt_mercato.cpp
			if (n < 2)
				break;
			uint8_t indice = static_cast<uint8_t>(d[0]), totale = static_cast<uint8_t>(d[1]);
			if (totale == 0) {
				g_miei.clear();
				g_miei_pronti = true;
				break;
			}
			if (indice == 0)
				g_miei_arrivo.clear();
			if (n < 102)
				break;
			NegozioMio m;
			memcpy(&m.id, d + 2, 4);
			m.acquisto = d[6] != 0;
			m.stato = static_cast<uint8_t>(d[7]);
			memcpy(&m.secondi, d + 8, 4);
			memcpy(&m.budget, d + 12, 4);
			m.mappa.assign(d + 16, strnlen(d + 16, 16));
			memcpy(&m.x, d + 32, 2);
			memcpy(&m.y, d + 34, 2);
			m.nome.assign(d + 36, strnlen(d + 36, 24));
			m.titolo.assign(d + 60, strnlen(d + 60, 40));
			m.mio = (d[100] & 1) != 0;
			m.qui = (d[100] & 2) != 0;
			m.ricevuto = GetTickCount();
			int righe = static_cast<uint8_t>(d[101]);
			for (int k = 0; k < righe && 102 + 12 * (k + 1) <= n; ++k) {
				const char* p = d + 102 + 12 * k;
				OggettoMio o;
				memcpy(&o.nameid, p, 4);
				o.refine = static_cast<uint8_t>(p[4]);
				o.carte = p[5] != 0;
				memcpy(&o.quanti, p + 6, 2);
				memcpy(&o.prezzo, p + 8, 4);
				m.oggetti.push_back(o);
			}
			g_miei_arrivo.push_back(m);
			if (indice + 1 >= totale) {
				g_miei.swap(g_miei_arrivo);
				g_miei_arrivo.clear();
				g_miei_pronti = true;
			}
			break;
		}
		case ZC_CAT_ABITUALI: { // <mezzanotte>.L <n>.B (<nameid>.L <raffinamento>.B <mediana>.L) * n: per la conferma
			if (n < 5)
				break;
			uint32_t fine;
			memcpy(&fine, d, 4);
			g_abituali_scadenza = static_cast<time_t>(fine);
			for (int k = 0; k < d[4] && 5 + 9 * (k + 1) <= n; ++k) {
				uint32_t id, med;
				memcpy(&id, d + 5 + 9 * k, 4);
				memcpy(&med, d + 10 + 9 * k, 4);
				g_abituali[chiave_abituale(id, d[9 + 9 * k])] = med; // anche 0: "nessuna vendita", non si richiede
			}
			break;
		}
		case ZC_CAT_COMPRABILI: { // <parte>.B <ultima>.B <n>.W <nameid>.L * n
			if (n < 4)
				break;
			if (d[0] == 0) {
				g_comprabili.clear();
				g_comprabili_pronti = false;
			}
			uint16_t q;
			memcpy(&q, d + 2, 2);
			for (int k = 0; k < q && 4 + 4 * (k + 1) <= n; ++k) {
				uint32_t id;
				memcpy(&id, d + 4 + 4 * k, 4);
				g_comprabili.insert(id);
			}
			if (d[1] != 0) {
				g_comprabili_pronti = true;
				g_sugg_vecchi = true; // suggerimenti da rifare con la lista (senza aprire la tendina)
				pnt_log("catalogo: %u oggetti vendibili ai buying store", static_cast<unsigned>(g_comprabili.size()));
			}
			break;
		}
		case ZC_CAT_ZENY: {
			if (n < 4)
				return;
			int32_t z;
			memcpy(&z, d, 4);
			g_zeny = z;
			g_in_citta = n < 5 || d[4] != 0; // server vecchio senza il byte: come prima (decide il server)
			break;
		}
		case ZC_CAT_STORIA: { // vedi storia_dll in projectnt_mercato.cpp
			if (n < 31)
				return;
			Storia st;
			memcpy(&st.nameid, d, 4);
			st.giorni = static_cast<uint8_t>(d[4]);
			memcpy(&st.abituale, d + 5, 4);
			memcpy(&st.negozi, d + 9, 2);
			memcpy(&st.in_vendita, d + 11, 4);
			memcpy(&st.venduti, d + 15, 4);
			memcpy(&st.vendite, d + 19, 2);
			memcpy(&st.medio, d + 21, 4);
			st.raff = static_cast<uint8_t>(d[25]);
			memcpy(&st.con_carte, d + 26, 4);
			int quanti = static_cast<uint8_t>(d[30]);
			if (n < 31 + 8 * quanti)
				return;
			for (int k = 0; k < quanti; ++k) {
				uint32_t p, q;
				memcpy(&p, d + 31 + 8 * k, 4);
				memcpy(&q, d + 35 + 8 * k, 4);
				st.per_giorno.push_back({ p, q });
			}
			st.ricevuta = time(nullptr);
			g_storia = st;
			if (st.medio > 0)
				g_abituali[chiave_abituale(st.nameid, st.raff == 255 ? 0 : st.raff)] = st.medio;
			// st.raff 255 = oggetto non raffinabile (carta, pozione...): vale qualunque raffinamento chiesto
			g_storia_pronta = g_storia_aperta && st.nameid == g_storia_id && st.giorni == g_storia_giorni &&
			                  (g_storia_raff == 255 || st.raff == 255 || st.raff == g_storia_raff);
			if (g_storia_pronta)
				g_storia_raff = st.raff; // il server dice quale raffinamento (+0 se non chiesto, 255 se non raffinabile)
			break;
		}
	}
}

bool catalogo_sopra(int x, int y)
{
	if (!g_aperto)
		return false;
	if (g_trascina || g_ridimensiona)
		return true;
	return area_in(x, y) != nullptr;
}

bool catalogo_aperto()
{
	return g_aperto;
}

bool catalogo_rect(RECT& r)
{
	if (!g_aperto)
		return false;
	r = finestra();
	return true;
}

bool catalogo_trascinato()
{
	return g_aperto && g_trascina;
}

void catalogo_chiudi()
{
	if (g_aperto)
		chiudi();
}

void catalogo_disegna(HDC dc)
{
	if (!g_aperto)
		return;
	if (g_fuoco && g_campo == 0 && GetTickCount() - g_ultima_battuta > 250)
		aggiorna_suggerimenti();
	if (g_miei_aperti) { // My shops: dopo Close/Edit, e ogni 30 secondi (tempo rimasto, oggetti venduti)
		DWORD ora = GetTickCount();
		if ((g_miei_rifai != 0 && static_cast<int>(ora - g_miei_rifai) >= 0) || ora - g_miei_chiesti > 30000)
			chiedi_miei();
	}
	if (g_cerca_dopo != 0 && !g_attesa && static_cast<int>(GetTickCount() - g_cerca_dopo) >= 0) {
		g_cerca_dopo = 0; // una volta sola, anche se manda_cerca si ferma (filtri sbagliati...)
		manda_cerca(g_cercato);
	} // ricerca rimandata (cambio scheda o riapertura troppo vicini all'ultima)
	if (g_attesa && GetTickCount() - g_attesa_da > ATTESA_MAX) { // risposta persa: si puo' cercare di nuovo
		g_attesa = false;
		stato("No answer from the server: press Search again.", C_ARANCIO);
	}
	disegna_finestra(dc);
}

bool catalogo_mouse(UINT msg, int x, int y, WPARAM wp)
{
	if (!g_aperto)
		return false;
	if (msg == WM_MOUSEMOVE) {
		g_hover_x = x;
		g_hover_y = y;
		float s = S();
		if (g_trascina) {
			g_x = g_presa_fx + (x - g_presa_x) / s;
			g_y = g_presa_fy + (y - g_presa_y) / s;
		} else if (g_ridimensiona) {
			g_w = std::max(g_filtri_chiusi ? 700.0f : 900.0f, g_presa_w + (x - g_presa_x) / s);
			g_h = std::max(std::max(g_filtri_chiusi ? 540.0f : 600.0f, g_h_filtri), g_presa_h + (y - g_presa_y) / s);
		}
		return false;
	}
	if (msg == WM_LBUTTONUP && (g_trascina || g_ridimensiona)) {
		g_trascina = g_ridimensiona = false;
		return true;
	}
	const Area* a = area_in(x, y);
	if (a == nullptr)
		return false;
	if (msg == WM_RBUTTONDOWN && (a->z == Z_RIGA || a->z == Z_APRI) && a->indice >= 0 && a->indice < static_cast<int>(g_righe.size())) {
		// Tasto destro su un'offerta: la finestra delle informazioni di Gravity (info_oggetto.cpp), accanto al catalogo
		const Riga& r = g_righe[a->indice];
		uint32_t carte[4];
		memcpy(carte, r.card, sizeof(carte));
		if (!pnt_info_oggetto(r.nameid, r.tipo, r.posizione, r.refine, carte, finestra()))
			stato("Can't show the details of this item now.", C_ARANCIO);
	} else if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
		if (a->z == Z_TITOLO || a->z == Z_BARRA) {
			g_trascina = true;
		} else if (a->z == Z_ANGOLO) {
			g_ridimensiona = true;
		} else {
			clic(a);
		}
		g_presa_x = x;
		g_presa_y = y;
		g_presa_fx = g_x;
		g_presa_fy = g_y;
		g_presa_w = g_w;
		g_presa_h = g_h;
		if (g_aperto && !g_ridotto)
			g_fuoco = true; // vedi la fine di clic()
	} else if (msg == WM_MOUSEWHEEL && !g_ridotto) {
		short giri = static_cast<short>(HIWORD(wp));
		if (g_storia_aperta) {
			// niente pagine mentre si guarda lo storico
		} else if (g_sugg_aperti && !g_sugg.empty() && g_campo == 0) {
			int n = static_cast<int>(g_sugg.size());
			g_sugg_sel = std::min(n - 1, std::max(0, g_sugg_sel + (giri < 0 ? 1 : -1)));
		} else {
			pagina(g_pagina + (giri < 0 ? 1 : -1));
		}
	}
	return true; // sopra la finestra: niente al gioco
}

void catalogo_clic_fuori(UINT msg)
{
	if (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN) {
		g_fuoco = false;
		g_sugg_aperti = false;
	}
}

bool catalogo_tasto(UINT msg, WPARAM wp, LPARAM)
{
	if (!g_aperto || g_ridotto || !g_fuoco)
		return false;
	if (msg == WM_KEYUP)
		return true;
	if (g_avviso_k >= 0) { // si scrive l'avviso di prezzo di un preferito: solo cifre
		if (msg == WM_KEYDOWN) {
			if (wp == VK_RETURN)
				salva_avviso();
			else if (wp == VK_ESCAPE) {
				g_avviso_k = -1;
				g_stato.clear();
			} else if (wp == VK_BACK && !g_avviso_testo.empty())
				g_avviso_testo.pop_back();
		} else if (msg == WM_CHAR && wp >= '0' && wp <= '9' && g_avviso_testo.size() < 10) {
			if (!(g_avviso_testo.empty() && wp == '0'))
				g_avviso_testo += static_cast<char>(wp);
		}
		return true;
	}
	// Il campo con il fuoco: la ricerca o uno dei filtri
	std::string& testo = g_campo == 0 ? g_testo : g_filtro[g_campo];
	size_t& cur = g_campo == 0 ? g_cursore : g_filtro_cur[g_campo];
	cur = std::min(cur, testo.size());
	if (msg == WM_KEYDOWN) {
		bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
		switch (wp) {
			case VK_RETURN: cerca_testo(); break;
			case VK_ESCAPE:
				if (g_sugg_aperti)
					g_sugg_aperti = false;
				else if (g_miei_conferma != 0)
					g_miei_conferma = 0;
				else if (g_pref_conferma != 0)
					g_pref_conferma = 0;
				else if (g_pref_aperti)
					apri_vista(0);
				else if (g_raff_tendina)
					g_raff_tendina = false;
				else if (g_storia_aperta && g_storia_id != 0 && g_storia_lista.size() > 1)
					g_storia_id = 0;
				else
					chiudi();
				break;
			case VK_BACK:
				if (ctrl) {
					testo.erase(0, cur);
					cur = 0;
				} else if (cur > 0) {
					testo.erase(cur - 1, 1);
					--cur;
				}
				g_ultima_battuta = GetTickCount();
				if (g_campo > 0)
					filtri_cambiati();
				break;
			case VK_DELETE:
				if (cur < testo.size())
					testo.erase(cur, 1);
				g_ultima_battuta = GetTickCount();
				if (g_campo > 0)
					filtri_cambiati();
				break;
			case VK_LEFT: if (cur > 0) --cur; break;
			case VK_RIGHT: if (cur < testo.size()) ++cur; break;
			case VK_HOME: cur = 0; break;
			case VK_END: cur = testo.size(); break;
			case VK_DOWN:
				if (g_campo == 0 && !g_sugg.empty()) {
					g_sugg_aperti = true;
					g_sugg_sel = std::min(static_cast<int>(g_sugg.size()) - 1, g_sugg_sel + 1);
				}
				break;
			case VK_UP:
				if (g_campo == 0 && g_sugg_aperti && g_sugg_sel >= 0)
					--g_sugg_sel;
				break;
			case VK_TAB:
				if (!g_filtri_chiusi) { // Tab passa al campo dopo (ricerca, refine, prezzo, carta)
					int pos = 0;
					for (int k = 0; k < N_CAMPI; ++k)
						if (ORDINE_CAMPI[k] == g_campo)
							pos = k;
					g_campo = ORDINE_CAMPI[(pos + 1) % N_CAMPI];
					g_sugg_aperti = false;
					if (g_campo > 0)
						g_filtro_cur[g_campo] = g_filtro[g_campo].size();
				}
				break;
			default: break;
		}
		return true;
	}
	if (msg == WM_CHAR) {
		char c = static_cast<char>(wp);
		bool cifre = g_campo == 1 || g_campo == 2 || g_campo == 4 || g_campo == 5; // prezzo e refine: solo numeri
		size_t massimo = g_campo == 0 ? 60 : g_campo >= 4 ? 2 : cifre ? 10 : 40;
		bool ok = wp >= 32 && wp < 127 && (!cifre || (c >= '0' && c <= '9'));
		if (ok && g_campo >= 4) { // refine: 0..10
			std::string prova = testo;
			prova.insert(std::min(cur, prova.size()), 1, c);
			ok = atoi(prova.c_str()) <= 10;
		}
		if (ok && testo.size() < massimo) {
			testo.insert(cur, 1, c);
			++cur;
			g_ultima_battuta = GetTickCount();
			if (g_campo == 0)
				g_sugg_aperti = true;
			else
				filtri_cambiati();
		}
		return true;
	}
	return true; // IME e il resto: niente al gioco mentre si scrive qui
}

void catalogo_chiedi_abituali(const std::vector<std::pair<uint32_t, uint8_t>>& oggetti)
{
	// <n>.B (<nameid>.L <raffinamento>.B) * n, al massimo 100; solo quelli che non si conoscono ancora oggi
	if (g_abituali_scadenza == 0 || time(nullptr) >= g_abituali_scadenza) {
		g_abituali.clear(); // giorno nuovo (o prima risposta non ancora arrivata): si richiede tutto
		g_abituali_scadenza = 0;
	}
	std::vector<uint8_t> d(1);
	for (auto& o : oggetti) {
		if (d[0] >= 100)
			break;
		if (g_abituali_scadenza != 0 && g_abituali.count(chiave_abituale(o.first, o.second)) != 0)
			continue; // gia' saputo oggi
		size_t k = d.size();
		d.resize(k + 5);
		memcpy(&d[k], &o.first, 4);
		d[k + 4] = o.second;
		d[0]++;
	}
	if (d[0] > 0)
		pnt_manda(CZ_CAT_ABITUALI, d.data(), d.size());
}

uint32_t catalogo_prezzo_abituale(uint32_t nameid, int refine)
{
	auto a = g_abituali.find(chiave_abituale(nameid, refine));
	return a != g_abituali.end() ? a->second : 0;
}

// Pulsanti Who sells / Who buys (chi_vende.cpp)
void catalogo_apri_oggetto(int scheda, uint32_t id, int raff)
{
	if (id == 0)
		return;
	if (g_aperto) {
		vai_oggetto(scheda, id, raff);
		return;
	}
	// il catalogo lo apre il server (stessi controlli di @market: niente mentre si vende, si commercia...)
	uint8_t d[5];
	d[0] = static_cast<uint8_t>(scheda == 1 ? 1 : 0);
	memcpy(d + 1, &id, 4);
	if (pnt_manda(CZ_CAT_APRI, d, sizeof(d))) {
		g_apri_scheda = d[0];
		g_apri_id = id;
		g_apri_raff = raff;
		g_apri_quando = GetTickCount();
	}
}

int catalogo_comprabile(uint32_t id)
{
	if (!g_comprabili_pronti) {
		DWORD ora = GetTickCount();
		if (g_comprabili_chiesti == 0 || ora - g_comprabili_chiesti > 15000) { // la lista arriva a pezzi: una richiesta ogni 15 s
			g_comprabili_chiesti = ora == 0 ? 1 : ora;
			pnt_manda(CZ_CAT_COMPRABILI, nullptr, 0);
		}
		return -1;
	}
	return g_comprabili.count(id) != 0 ? 1 : 0;
}
