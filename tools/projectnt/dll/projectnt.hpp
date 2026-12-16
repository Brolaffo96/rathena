// Project NT: estensione del client (projectnt.dll), cose comuni a tutti i moduli.
//
// Ogni funzione nuova sta in un file suo (un "modulo"). Di norma l'avvio parte da dllmain.cpp.
// Il cursore si avvia sul thread della finestra appena interfaccia.cpp ne aggancia la procedura.
// Gli indirizzi sono quelli dell'eseguibile 2022-04-06_Ragexe_1648707856 (lo stesso per tutti i giocatori):
// prima di cambiare il codice del client si controllano sempre i byte attesi, cosi' con un eseguibile diverso
// il modulo si spegne (e lo scrive nel log) invece di far chiudere il gioco.
#pragma once

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Un solo intervallo di memoria leggibile del client, senza accedere alle pagine di guardia.
bool pnt_leggibile(const void* p, size_t n);

// Scrive una riga in projectnt_dll.log (accanto all'eseguibile), con l'ora.
void pnt_log(const char* fmt, ...);
// crash.cpp: crash scritti nel log (registratore installato al primo fotogramma); dllmain.cpp: memoria nel log
void crash_avvio();
void memoria_nel_log();
void motore_memoria_nel_log(); // motore_superfici.cpp: superfici e texture del motore New

// Aggancia la funzione del client all'indirizzo dato: i primi n byte (almeno 5, istruzioni intere) devono essere
// uguali ad "attesi". Al loro posto mette un salto a "nuova". Restituisce la funzione originale da chiamare
// (i byte copiati + un salto al resto), oppure nullptr se i byte non corrispondono.
void* pnt_aggancia(uintptr_t indirizzo, const uint8_t* attesi, size_t n, void* nuova, const char* nome);
// Cambia nella IAT dell'eseguibile ogni voce che punta a "vera" (serve per gli import per numero, come ws2_32).
bool pnt_aggancia_iat(void* vera, void* nuova, void** prima);
// pacchetti.cpp: true una volta sola dopo che la connessione col server e' caduta (recv di ws2_32)
bool pnt_connessione_persa();

// Versione della DLL (es. "0.4"), mandata anche al server
const char* pnt_versione();

// Scrive un avviso sullo schermo, sotto la riga della DLL, per ms millisecondi.
void pnt_avviso(const char* testo, int ms);

// Manda al server un pacchetto nostro (0x0CFF) del tipo dato. Solo dal thread del gioco. Vedi pacchetti.cpp.
bool pnt_manda(uint16_t tipo, const void* dati, size_t n);

// Manda al server un pacchetto del client gia' pronto (id compreso), senza passare dalla conferma d'acquisto.
bool pnt_manda_grezzo(const char* dati, int len);

// Moduli
void dll_disegno_avvio();      // dllmain.cpp: scritta con gli FPS sopra ogni fotogramma
void telecamera_avvio();       // telecamera.cpp: prova della telecamera del client (solo diagnosi locale)
void telecamera_disegna(HDC dc); // telecamera.cpp: segni sopra il fotogramma finito
void diagnosi_d3d_avvio();     // diagnosi_d3d.cpp: resoconto del disegno Direct3D 7 (solo diagnosi locale)
void diagnosi_d3d_directdraw(void* dd); // diagnosi_d3d.cpp: chiamata quando il client crea DirectDraw7
void inventario_dd_avvio();     // inventario_dd.cpp: inventario dei metodi DirectDraw/Direct3D 7 (solo diagnosi locale)
void inventario_dd_directdraw(void* dd); // inventario_dd.cpp: chiamata quando il client crea DirectDraw7
bool motore_d3d11_acceso();    // motore_superfici.cpp: motore Direct3D 11 acceso (Interface > Graphics engine)
HRESULT motore_d3d11_crea(void** dd); // motore_superfici.cpp: DirectDraw nostro in Direct3D 11
void motore_d3d11_avvio();
void motore_d3d11_fotogramma(); // presenta_su: un fotogramma mostrato
void motore_d3d11_fine();       // uscita normale dal gioco
void motore_d3d11_in_gioco();   // pacchetti.cpp: il personaggio e' entrato in una mappa
void motore_messaggio(HWND w, UINT msg, WPARAM wp); // interfaccia.cpp: messaggi della finestra (schermo intero)
void motore_classico_fotogramma(DWORD larghezza, DWORD altezza); // all'avvio e dopo Alt+Tab, prima del GetDC
bool motore_luci_attive_file();
// motore_luci.cpp: notte mandata dal server (EFST_SKE, pacchetti.cpp). true = la fa il motore New: il pacchetto
// non va al client (niente velo di Gravity)
bool motore_notte(bool notte);
void motore_luci_file(const char* nome, const void* dati, size_t n); // voci_meteo.cpp: file aperto dal client (RSW)
// motore_strato.cpp: col motore Direct3D 11 le cose nostre si disegnano in uno strato a parte; chi ci disegna dice
// dove (altrimenti quella parte non si vede). Senza motore non fa niente.
// versione: != 0 se chi disegna sa quando il contenuto cambia (finestre nostre): il fotogramma dopo puo' chiedere
// pnt_strato_tieni con lo stesso rettangolo e versione invece di ridisegnare. Va chiamata PRIMA di disegnare.
void pnt_strato_area(int sinistra, int sopra, int destra, int sotto, unsigned long long versione = 0);
struct PntModificaStrato {
	unsigned long long precedente;
	RECT area;
};
// -1 = da ridisegnare tutta (poi pnt_strato_area); altrimenti lo strato ha gia' quel disegno e restituisce quanti
// pezzi (in *sporchi) vanno ridisegnati perche' coperti da altro il fotogramma prima (es. il cursore)
// Se cambia una sola finestra del gruppo, conserva la versione precedente fuori da 'modifica'.
int pnt_strato_tieni(int sinistra, int sopra, int destra, int sotto, unsigned long long versione, const RECT** sporchi,
                     const PntModificaStrato* modifica = nullptr);
HDC motore_strato_inizio(int larghezza, int altezza);
void motore_strato_fine();
void menu_esc_avvio();         // menu_esc.cpp: pulsante "Project NT Settings" nel menu di ESC
void schede_skill_avvio();     // schede_skill.cpp: schede della finestra delle skill al cambio di classe
void pacchetti_avvio();        // pacchetti.cpp: pacchetti fra il server e la DLL
void celle_avvio();            // celle.cpp: celle verdi/rosse del mercato sul terreno
void conferma_avvio();         // conferma.cpp: conferma d'acquisto nei negozi (al posto di quella di Gravity)
void oggetti_avvio();          // oggetti.cpp: nomi e icone degli oggetti dal client
bool pnt_skin_client(std::string& nome); // nome vuoto per la skin di base, false se non disponibile
void impostazioni_avvio();     // impostazioni.cpp: finestra Project NT Settings e voci di base

// Dal server (pacchetti.cpp -> celle.cpp)
void celle_ricevute(const char* dati, int n);
// celle.cpp: piastrella sulla cella (x, y) del terreno, colore ARGB; vale solo dentro sovrapposizioni_disegna
void celle_disegna_cella(int x, int y, uint32_t colore);
void celle_mappa_cambiata(); // pacchetti.cpp: cambio di mappa (le texture della mappa vecchia sono liberate)
// sovrapposizioni.cpp (scheda Overlays): disegno sul terreno (da celle.cpp) e aree a terra dai pacchetti
void sovrapposizioni_disegna(uintptr_t mondo, uintptr_t terreno);
void sovrapposizioni_pacchetto(const char* buf, int n);
// lanci.cpp (scheda Casts): area dei lanci a terra dal server (ZC_LANCIO 43 / ZC_LANCIO_VIA 44), disegnata da celle.cpp
void lanci_disegna();
void lanci_pacchetto(uint16_t tipo, const char* dati, int n);
void lanci_mappa_cambiata();
void celle_via();

// Chiamate a ogni fotogramma (dal thread del gioco, prima che il fotogramma vada sullo schermo)
// ombre_attori.cpp: di quale attore e' ogni pezzo di sprite (Render degli attori + AddRP)
void ombre_attori_classi(const uintptr_t* attori, int n);
void ombre_attori_add_rp(void* rp);
uintptr_t ombre_attore_di(float x, float y, bool* noto);
void ombre_attori_svuota();
// tipi delle luci delle skill (motore_luci.cpp, TIPI_AREA): PNT_LUCE_SKILL | id della skill
const uint32_t PNT_LUCE_SKILL = 0x20000;
// motore_luci.cpp: la skill ha una luce sui suoi effetti (tabella TIPI_AREA, PNT_LUCE_SKILL | id)
bool pnt_skill_luce(uint16_t skill);
// effetti_opacita.cpp -> motore: un effetto della skill con luce disegnato in questo fotogramma, a pos (mondo)
void pnt_luce_effetto(uint16_t skill, const void* effetto, const float* pos);
const uintptr_t PNT_PEZZO_EFFETTO = 1; // ombre_attore_di: il pezzo e' di un effetto (luce propria)
int ombre_effetto_entra();
void ombre_effetto_esce(int prima);
void caccia_ogni_fotogramma(); // caccia.cpp: avanzamento delle quest di caccia sopra il personaggio

// --- Oggetti del client (oggetti.cpp) ---
struct PntOggetto {
	uint32_t id = 0;
	std::string nome, risorsa; // nome identificato (inglese) e nome della risorsa (icona)
	int slot = 0;
};
struct PntIcona {
	int w = 0, h = 0;
	std::vector<uint32_t> pixel; // BGRA premoltiplicati, righe dall'alto
};
bool oggetti_pronti();                       // la tabella del client e' stata letta (prova a leggerla)
const PntOggetto* oggetto(uint32_t id);
std::vector<const PntOggetto*> oggetti_cerca(const char* testo, size_t massimo); // per nome (parziale) o id
const PntIcona* oggetto_icona(uint32_t id);  // nullptr se non c'e'
// Pezzo dell'interfaccia di Gravity: data/texture/(interfaccia utente)/basic_interface/<nome>.bmp (nullptr se non c'e')
const PntIcona* pnt_pezzo_ui(const char* nome); // "^nome": nella cartella dell'interfaccia, non in basic_interface
bool pnt_bmp_locale(const std::string& percorso, PntIcona& icona);
void pnt_libera_bitmap(const PntIcona* icona);
bool pnt_leggi_file(const char* nome, std::vector<uint8_t>& dati); // file dei GRF o di data (come il gioco)

// Primo slot speciale come in itemdb_isspecial: 254 creato, 255 forgiato, 256 uovo di pet.
inline constexpr bool pnt_dati_creazione(uint32_t prima_carta)
{
	return prima_carta == 254 || prima_carta == 255 || prima_carta == 256;
}

// cursore.cpp: puntatore nativo e disegno di riserva sulle finestre della DLL
void cursore_avvio(HWND finestra);
bool cursore_messaggio(HWND finestra, UINT msg, WPARAM wp, LPARAM lp);
bool cursore_fine_fotogramma(); // true se Windows sta gia' mostrando il cursore
enum class PntCursore { Gioco, Freccia, Mano };
PntCursore cursore_finestre();
void cursore_clic();
void cursore_disegna(HDC dc, int x, int y, PntCursore forma);

void profilo_avvio(); // profilo.cpp: misura delle finestre di Gravity (projectnt_diagnosi.ini [diagnosi] profilo = 1)
using pnt_conta_invalidate_t = void (*)(void* finestra, uintptr_t chi);
void pnt_conta_invalidate(pnt_conta_invalidate_t f); // ridisegno.cpp: avvisa (profilo) a ogni Invalidate lasciato passare
void pnt_tempi_interfaccia(double freq, double secondi); // interfaccia.cpp: tempi delle finestre nostre nel log del profilo
void pnt_profilo_nostre(bool dentro); // profilo.cpp: campioni durante il ridisegno delle finestre nostre
void ridisegno_avvio(); // ridisegno.cpp: equipaggiamento e skill tree non ridisegnati a vuoto a ogni fotogramma
int pnt_k(); // scala intera dei pezzi di Gravity (1 fino a ~1,5, poi 2, ...): pixel interi = bordi nitidi
// Riquadro di Gravity in nove pezzi (es. "sysbox_comparison": _lu _mu _ru _lm _bg _rm _ld _md _rd)
bool tema_riquadro(HDC dc, const RECT& r, const char* base);
// Slot dell'inventario (ombra azzurrina, itemwin_mid) con l'icona sopra; lato = 32 * pnt_k()
void tema_slot(HDC dc, int x, int y, const PntIcona* icona);
void tema_con_skin(HDC dc, void (*disegna)(HDC));
void tema_barra_azioni(HDC dc, const RECT& r);
void tema_suggerimento(HDC dc, int x, int y, const char* testo); // riquadretto vicino al mouse
void tema_suggerimento_oggetto(HDC dc, const RECT& finestra, int x, int y, const std::string& testo);
constexpr uint32_t PNT_SFONDO_SUGGERIMENTO_OGGETTO = 0x80000000u; // nero al 50%
const PntIcona* pnt_suggerimento_nativo(const std::string& testo);
int pnt_mouse_x(); // interfaccia.cpp: mouse nella finestra del gioco
int pnt_mouse_y();
int pnt_gravity_escludi(HDC dc, const RECT& area); // ritaglia via le finestre di Gravity sopra l'area; quante sono
uintptr_t pnt_gravity_sotto(int x, int y); // finestra di Gravity in cima nel punto (0: nessuna o una nostra sopra)
void tema_tratteggio(HDC dc, int x0, int x1, int y); // linea tratteggiata (come le righe della posta)

// --- Finestre nostre (interfaccia.cpp): disegno GDI scalato, mouse e tastiera dalla finestra del gioco ---
bool interfaccia_input_attivo();
void interfaccia_disegna(HDC dc, int larghezza, int altezza); // a ogni fotogramma (dllmain.cpp)
float pnt_scala();
void pnt_disegna_in_scala(HDC dc, float scala, void (*disegna)(HDC));
inline int pnt_s(float v, float scala) {
	return static_cast<int>(v * scala + (v >= 0 ? 0.5f : -0.5f));
}
int pnt_s(float v);                       // misura scalata
HFONT pnt_font(int px, bool grassetto);   // Tahoma, px a scala 1
HFONT pnt_font_pixel(int px, bool grassetto); // dimensioni fisse del client
void pnt_riempi(HDC dc, const RECT& r, COLORREF c);
void pnt_bordo(HDC dc, const RECT& r, COLORREF c);
void pnt_tondo(HDC dc, const RECT& r, COLORREF pieno, COLORREF bordo, int raggio);
void pnt_scrivi(HDC dc, const RECT& r, const char* testo, COLORREF c, HFONT f, UINT formato);
void pnt_linea(HDC dc, int x0, int y0, int x1, int y1, COLORREF c, int spessore);
int pnt_larghezza_testo(HDC dc, const char* testo, HFONT f);
void pnt_disegna_icona(HDC dc, int x, int y, int lato, const PntIcona* icona);
// Disegna un pezzo (o la sua parte sx, sy, sw, sh) stirato nel rettangolo x, y, w, h (trasparenza compresa)
// Ritaglio anche per i pezzi fusi a mano (pnt_disegna_pezzo non passa dal GDI e ignora IntersectClipRect):
// pnt_ritaglio(&r) prima di disegnare una zona che scorre, pnt_ritaglio(nullptr) dopo.
void pnt_ritaglio(const RECT* r);
void pnt_disegna_pezzo(HDC dc, int x, int y, int w, int h, const PntIcona* t, int sx = 0, int sy = 0, int sw = -1, int sh = -1);
bool pnt_dentro(const RECT& r, int x, int y);
void pnt_numero(char* out, size_t n, int64_t v); // 1234567 -> "1,234,567"
int pnt_schermo_larghezza();
int pnt_schermo_altezza();

// --- Catalogo del mercato (catalogo.cpp) ---
void catalogo_pacchetto(uint16_t tipo, const char* dati, int n);
void catalogo_disegna(HDC dc);
bool catalogo_sopra(int x, int y);
bool catalogo_mouse(UINT msg, int x, int y, WPARAM wp); // true = preso (non va al gioco)
void catalogo_clic_fuori(UINT msg);
bool catalogo_tasto(UINT msg, WPARAM wp, LPARAM lp);

// info_oggetto.cpp: finestra delle informazioni di Gravity (con il confronto con l'equipaggiamento indossato) per un
// oggetto qualsiasi, messa accanto al rettangolo `evita` (il catalogo). false se il gioco ha dato un errore.
bool pnt_info_oggetto(uint32_t nameid, uint8_t tipo, uint32_t posizione, uint8_t refine, const uint32_t carte[4], const RECT& evita);
// Pulsanti Who sells / Who buys: catalogo aperto sulla scheda (0 Buy, 1 Sell to stores) con l'oggetto cercato
void catalogo_apri_oggetto(int scheda, uint32_t id, int raff = -1); // raff >= 0: filtro Refine su quel valore (Buy)
// --- Riga "Market: Who sells | Who buys" nella descrizione degli oggetti (chi_vende.cpp) ---
void chi_vende_avvio();

// --- Finestra della chat: impostazioni gruppo K (chat.cpp) ---
void chat_avvio();
bool chat_mouse(UINT msg, int x, int y); // bordo destro della chat trascinabile (interfaccia.cpp; true = preso)
struct PntSfondoChat {
	RECT area; // coordinate dello schermo
	uint32_t argb;
};
bool chat_sfondi(uintptr_t finestra, std::vector<PntSfondoChat>& sfondi);
uint32_t catalogo_prezzo_abituale(uint32_t nameid, int refine); // mediana delle vendite (senza carte), 0 se non la conosce
// chiede al server la mediana delle vendite di questi oggetti (id, raffinamento): per l'avviso della conferma d'acquisto
void catalogo_chiedi_abituali(const std::vector<std::pair<uint32_t, uint8_t>>& oggetti);

// --- Conferma d'acquisto (conferma.cpp) ---
void conferma_visto(const char* buf, int n);       // ogni pacchetto del server che il gioco riceve
void opacita_pacchetto(const char* buf, int n);    // effetti_opacita.cpp: pacchetti delle skill (opacita' delle animazioni)
void opacita_avvio();                              // effetti_opacita.cpp: ganci del disegno degli effetti
// effetti_opacita.cpp -> motore: un pezzo dello spirito (Sight 22, Ruwach 33) di quel personaggio disegnato a x, y
// sullo schermo con quell'rhw; piedi = posizione del personaggio nel mondo (CGameActor + 0x10)
bool pnt_schermo_mondo(float x, float y, float rhw, float* w); // motore: punto dello schermo (con rhw) nel mondo
bool pnt_luci_accese(); // motore New acceso e voce Display > Map lights accesa
void pnt_spirito(int effetto, const void* attore, const float* piedi, float x, float y, float rhw);
uint32_t pnt_unita_tipo(uint32_t uid);           // effetti_opacita.cpp: UNT_* dell'area a terra (0 = non vista)
int pnt_skill_di_unita(int unita);                 // voci_buff.cpp: skill di un'area a terra (UNT_*), 0 se non e' in elenco
bool conferma_intercetta(const char* buf, int len); // ogni pacchetto che il gioco manda: true = fermato
bool conferma_aperta();
void conferma_fee(const char* d, int n); // ZC_CAT_FEE: costo a distanza del negozio che si sta aprendo
void conferma_chiudi();  // annulla la conferma (connessione persa, ritorno al login)
bool catalogo_aperto();
bool catalogo_rect(RECT& r);   // finestra del catalogo (false se chiuso)
bool catalogo_trascinato();    // si sta trascinando (semitrasparente come le finestre di Gravity)
bool conferma_rect(RECT& r);   // riquadro della conferma (dall'ultimo disegno)
bool conferma_trascinata();
void pnt_ridisegna(void (*disegna)(HDC) = nullptr);          // qualcosa e' cambiato: le nostre finestre si ridisegnano (interfaccia.cpp)
void catalogo_chiudi();  // chiude il catalogo (connessione persa, ritorno al login)
void conferma_disegna(HDC dc);
void conferma_mouse(UINT msg, int x, int y, WPARAM wp);
bool conferma_tasto(UINT msg, WPARAM wp, LPARAM lp);

// --- Tema delle finestre nostre (tema.cpp): colori per ruolo da projectnt.ini [tema], pezzi delle finestre ---
enum class PntColore { Sfondo, Pannello, Titolo, RigaAlt, Sopra, Bordo, Testo, Debole, Accento, Verde, Arancio, Rosso, Campo,
                       TestoAcceso, Ombra, FiltroBordo, FiltroFondo, Garantito, TitoloFornace, OmbraEtichetta,
                       TestoChiaro, NomeFornace, RefineSpento, Refine, Aiuto, AiutoRiga, Avviso, EsitoSpento, Quanti };
enum class PntStato { Normale, Sopra, Acceso, AccesoSopra, Spento };
COLORREF tema_colore(PntColore c);
void tema_finestra(HDC dc, const RECT& f);
void tema_testo_formattato(HDC dc, const RECT& r, const char* testo, PntColore colore, HFONT font, UINT formato);
void tema_testo(HDC dc, const RECT& r, const char* testo, PntColore colore, int px, bool grassetto, UINT allinea);
void tema_icona(HDC dc, const RECT& r, const PntIcona* icona);
void tema_ombra_oggetto(HDC dc, const RECT& r);
void tema_moneta(HDC dc, const RECT& r);
// Coordinate logiche della finestra o del pannello, scalate come le aree cliccabili.
using PntRiquadro = RECT (*)(int x, int y, int w, int h);
void tema_nome_inventario(HDC dc, const RECT& area, const std::string& nome, COLORREF fondo, int px);
void tema_quantita_icona(HDC dc, const RECT& icona, const std::string& quantita);
void tema_imbuto(HDC dc, PntRiquadro box, int y);
RECT tema_controllo_fornace(HDC dc, PntRiquadro pannello, int x, int centro_y, int larghezza, int altezza, int frame);
void tema_titolo_controllo_fornace(HDC dc, RECT r, const char* titolo);
void tema_riga_aiuto_fornace(HDC dc, const RECT& linea, const RECT& sfondo, const char* livelli, const char* tasso, bool incluso);
void tema_aiuto_fornace(HDC dc, const RECT& r);
RECT tema_spunta_fornace(HDC dc, RECT label, bool selezionata);
bool tema_riposo_fornace(HDC dc, PntRiquadro pannello, int frame, PntStato stato);
void tema_targhetta_fornace(HDC dc, const RECT& r, bool nome);
void tema_pulsante_fornace(HDC dc, const RECT& r, PntStato stato);
void tema_avviso_fornace(HDC dc, const RECT& r);
void tema_ripeti_fornace(HDC dc, const RECT& r, bool attivo);
void tema_ritorno_fornace(HDC dc, const RECT& r, const char* etichetta, bool successo, PntStato stato);
void tema_colpo_fornace(HDC dc, PntRiquadro pannello, int frame);
void tema_esito_fornace(HDC dc, PntRiquadro pannello, int indice, bool successo, bool mostra_costo);
void tema_ombra(HDC dc, const RECT& f);
void tema_barra_titolo(HDC dc, const RECT& r, const char* titolo, const PntIcona* icona = nullptr); // icona a sinistra
void tema_pulsante_titolo(HDC dc, const RECT& r, const char* simbolo, bool sopra, bool chiudi);
constexpr int PNT_ALTEZZA_TITOLO = 17;
struct PntTitolo { RECT barra, riduci, chiudi; };
PntTitolo tema_titolo_classico(HDC dc, const RECT& finestra, const char* titolo, int mx, int my, bool ridotta);
void tema_bottone(HDC dc, const RECT& r, const char* testo, PntStato stato, bool grassetto, bool ombra = false);
void tema_campo(HDC dc, const RECT& r, bool fuoco);
void tema_cursore_testo(HDC dc, int x, const RECT& campo);
void tema_tendina(HDC dc, const RECT& r);
void tema_intestazione(HDC dc, const RECT& r);
void tema_riga(HDC dc, const RECT& r, int indice, bool sopra);
void tema_scorrimento(HDC dc, const RECT& barra, const RECT& cursore);
enum class PntSchedaEquip { Arma, Armatura, Scudo };
void tema_scheda_equip(HDC dc, const RECT& r, PntSchedaEquip tipo, bool attiva, uint32_t id, const char* sigla, bool disponibile);
void tema_bollino(HDC dc, const RECT& r, const char* testo, PntColore colore);
int tema_larghezza_bollino(HDC dc, const char* testo);
void tema_separatore(HDC dc, int x0, int x1, int y);
void tema_angolo(HDC dc, const RECT& f);
void tema_freccia_orizzontale(HDC dc, const RECT& r, bool destra, bool attiva);
void tema_spunta(HDC dc, const RECT& r, const char* testo, bool acceso, bool sopra); // casella da spuntare
void tema_chip(HDC dc, const RECT& r, const char* testo, bool acceso, bool sopra, bool attivo = true); // filtro a pillola
int tema_larghezza_chip(HDC dc, const char* testo);
void tema_scheda(HDC dc, const RECT& r, const char* testo, bool acceso, bool sopra, bool attivo = true); // scheda (Buy, Offers...)
int tema_larghezza_scheda(HDC dc, const char* testo);
void tema_etichetta(HDC dc, const RECT& r, const char* testo); // titoletto di un gruppo di filtri
void tema_campo_spento(HDC dc, const RECT& r); // campo di testo che ora non si usa
COLORREF tema_spento();                        // testo delle cose spente
void tema_casella(HDC dc, const RECT& r, const char* titolo, const char* valore, PntColore colore); // numero in evidenza
// Grafico (Price history): fondo, righe guida, barre, linea con punti
void tema_grafico_fondo(HDC dc, const RECT& r);
void tema_grafico_guida(HDC dc, int x0, int x1, int y);
void tema_grafico_barra(HDC dc, const RECT& r, bool sopra);
void tema_grafico_linea(HDC dc, int x0, int y0, int x1, int y1);
void tema_grafico_punto(HDC dc, int x, int y, bool sopra);
void tema_stella(HDC dc, const RECT& r, bool piena, bool sopra); // stellina dei preferiti (piena = e' un preferito)
// Project NT Settings
void tema_sezione(HDC dc, const RECT& r, const char* testo);                                       // DISPLAY, LOOT, ...
void tema_scheda_laterale(HDC dc, const RECT& r, const char* testo, bool scelta, bool sopra);      // colonna delle schede
void tema_slitta(HDC dc, const RECT& r, float frazione, bool sopra, bool attivo);                  // cursore a slitta
void tema_quadratino(HDC dc, const RECT& r, COLORREF colore, bool scelto, bool sopra);             // colore da scegliere

// --- Impostazioni (impostazioni.cpp): finestra "Project NT Settings" e registro delle voci ---
// Ogni modulo registra le sue voci nella sua funzione di avvio con pnt_voce(), e legge il valore con
// pnt_impostazione() / pnt_lista() quando gli serve (veloce: si puo' chiamare a ogni fotogramma). La finestra le mostra
// da sola, divise per scheda e gruppo, nell'ordine in cui sono registrate. Vedi tools/projectnt/client/note_dll.md.
// - PC: projectnt_impostazioni.ini (accanto all'eseguibile, mai distribuito dal patcher), sezione [impostazioni].
// - Personaggio: stesso file, sezione [personaggio_<char_id>] ("this character, this PC").
// - Account: sul server (variabile #PNTI_<chiave>, liste in pnt_impostazioni_liste; src/custom/projectnt_impostazioni.hpp),
//   anche per le cose che il server deve sapere. Arrivano dopo l'ingresso in gioco: prima vale il predefinito.
enum class PntVoceTipo {
	Spunta,   // casella: 0 / 1
	Scelta,   // pillole (o "< valore >" se non ci stanno): valore = indice in `scelte`
	Numero,   // - valore +   (minimo, massimo, passo, unita)
	Cursore,  // cursore a slitta (minimo, massimo, passo, unita)
	Colore,   // quadratini dei colori: valore = 0xRRGGBB
	Pulsante, // chiama `cambiata` al clic (testo del pulsante in scelte[0])
	Lista,    // elenco con Add / x / Clear all (massimo = elementi al massimo): pnt_lista()
	Pezzo,    // disegnato dal modulo sotto il titolo (pezzo_disegna), es. la ricerca dei mostri della scheda Loot; non si salva
};
enum class PntSalva { PC, Account, Personaggio };
enum class PntLista { Testo, Oggetti }; // Oggetti: id degli oggetti (si scrive l'id o il nome), mostrati con icona e nome
// Motore grafico per cui una voce vale (Graphics > Graphics engine): con l'altro motore la voce e' spenta, in grigio
enum class PntMotore { Tutti, Nuovo, Classico };
struct PntVoce {
	const char* chiave = nullptr;  // [a-z0-9_], al massimo 24 caratteri, unica
	const char* scheda = nullptr;  // "Interface", "Chat", ... (SCHEDE in impostazioni.cpp: ordine e sezione)
	const char* gruppo = nullptr;  // titoletto dentro la scheda (nullptr = nessuno)
	const char* titolo = nullptr;  // in inglese
	const char* aiuto = nullptr;   // una riga sotto il titolo, in inglese (nullptr = niente)
	PntVoceTipo tipo = PntVoceTipo::Spunta;
	PntSalva dove = PntSalva::PC;
	int predefinito = 0;
	int minimo = 0, massimo = 1, passo = 1; // Numero e Cursore; Lista: massimo = elementi
	const char* unita = nullptr;            // Numero e Cursore: testo dopo il valore ("px", "%", ...)
	const char* zero = nullptr;             // Numero e Cursore: testo al posto del valore 0 (es. "Off")
	std::string (*testo)(int valore) = nullptr; // Numero e Cursore: testo del valore scritto dal modulo (al posto di unita)
	int decimali = 0;                       // Numero e Cursore: valore mostrato diviso per 10^decimali (zeri finali tolti)
	std::vector<int> tacche;                // Cursore: si ferma solo su questi valori (crescenti), a distanze uguali
	std::vector<std::string> scelte;        // Scelta: valore = indice; Pulsante: scelte[0] = testo del pulsante
	const char* genitore = nullptr;         // chiave della voce sopra: questa e' rientrata e attiva solo se quella e' != 0
	bool rientrata = true;                  // false: dipende dal genitore ma sta a sinistra, in grassetto (Graphics)
	bool accanto = false;                   // Spunta senza aiuto: nella seconda colonna della riga della Spunta prima
	PntLista lista = PntLista::Testo;       // Lista: cosa contiene
	PntMotore motore = PntMotore::Tutti;    // solo con il motore New o Classic (il titoletto del gruppo lo dice)
	const char* (*avviso)() = nullptr;      // riga in rosso sotto la voce (nullptr = niente), es. "riavvia il gioco"
	void (*cambiata)(int valore) = nullptr; // dopo ogni cambio (anche ai valori dal server); Pulsante: clic; Lista: elementi
	// Pezzo: disegna da y fra x0 e x1 e restituisce il fondo (aree cliccabili con pnt_pezzo_area); clic su un'area
	// (true = i tasti vanno al pezzo finche' non si clicca altrove); tasti; ogni fotogramma a finestra aperta.
	int (*pezzo_disegna)(HDC dc, int x0, int x1, int y, bool fuoco) = nullptr;
	bool (*pezzo_clic)(int valore) = nullptr;
	bool (*pezzo_tasto)(UINT msg, WPARAM wp) = nullptr; // false = lascia i tasti (es. Esc a campo vuoto)
	void (*pezzo_fotogramma)() = nullptr;
	// Pezzo con i tasti: disegnato per ultimo, sopra a tutto e fuori dalla pagina che scorre (tendine che non devono
	// allungare la pagina). pagina = zona visibile delle voci, finestra = tutta la finestra.
	void (*pezzo_sopra)(HDC dc, const RECT& pagina, const RECT& finestra) = nullptr;
};
void pnt_voce(const PntVoce& v);
int pnt_impostazione(const char* chiave);         // valore attuale (0 se la chiave non esiste)
const std::vector<std::string>& pnt_lista(const char* chiave); // elementi di una Lista (vuota se non esiste)
void pnt_imposta(const char* chiave, int valore); // cambia e salva (come un clic nella finestra)
bool pnt_lista_cambia(const char* chiave, int azione, const std::string& valore); // 1 aggiungi, 2 togli (come nella finestra)
void pnt_pezzo_area(const RECT& r, int valore); // solo dentro pezzo_disegna: zona cliccabile -> pezzo_clic(valore)
bool pnt_pezzo_sopra(int valore);               // il mouse e' sopra quella zona (al disegno prima)
void pnt_campo_testo(HDC dc, const RECT& r, const std::string& testo, const char* vuoto, bool fuoco, bool attivo);
bool pnt_impostazioni_server();                 // il server conosce le impostazioni (protocollo >= 5)
float pnt_scala_scelta(); // Interface > Window size: 0 = automatica (interfaccia.cpp usa projectnt.ini o l'altezza dello schermo)
void impostazioni_benvenuto(uint16_t protocollo, uint32_t char_id); // pacchetti.cpp: il server ha risposto a CIAO
// numeri_danno.cpp (Skill Effects > Damage numbers): chiamate da CGameActor::SendMsg agganciato in effetti_opacita.cpp
bool numeri_danno_entra(void* attore, uint32_t msg, uint32_t alto, uint32_t dati, uint32_t* prima);
void numeri_danno_esci(uint32_t prima);
void numeri_danno_miei(const char* dati, int n); // pacchetti.cpp: ZC_MIEI
// cursore.cpp, Interface > Mouse cursor (voci_interfaccia.cpp): scala in %, colore RRGGBB (< 0 = colori del gioco)
void cursore_imposta(int scala_pct, int colore);
void impostazioni_pacchetto(uint16_t tipo, const char* dati, int n);
void loot_mostri_pacchetto(uint16_t tipo, const char* dati, int n); // loot_mostri.cpp: ZC_LOOT_MOSTRI / ZC_LOOT_DROP
bool impostazioni_tasto_apri(UINT msg, WPARAM wp, LPARAM lp); // tasto per aprire/chiudere la finestra (true = preso)
void impostazioni_apri(const char* scheda); // apre la finestra (scheda = nullptr: l'ultima vista); menu_esc.cpp
void impostazioni_ogni_fotogramma();
bool impostazioni_aperta();
bool impostazioni_rect(RECT& r);
bool impostazioni_trascinata();
bool impostazioni_cursore(); // si trascina un cursore (Window size, Drop chance...): la finestra resta opaca
void impostazioni_disegna(HDC dc);
bool impostazioni_sopra(int x, int y);
bool impostazioni_mouse(UINT msg, int x, int y, WPARAM wp);
void impostazioni_clic_fuori(UINT msg);
bool impostazioni_tasto(UINT msg, WPARAM wp, LPARAM lp);
void impostazioni_chiudi();

// raffina.cpp: finestra aperta dall'NPC Auto Refiner
void raffina_benvenuto(uint16_t protocollo, uint32_t char_id, bool classico = false);
void raffina_pacchetto(uint16_t tipo, const char* dati, int n);
bool raffina_aperta();
void raffina_proteggi_rilascio(int x, int y);
bool raffina_rilascio_pendente();
void raffina_azzera_rilascio();
bool pnt_annulla_scarto(POINT& rilascio);
bool raffina_rilascio_nativo(void* gioco);
void raffina_rilascia(int x, int y, uint16_t indice);
bool raffina_animazione(DWORD ora);
bool raffina_rect(RECT& r);
bool raffina_trascinata();
bool raffina_scorrimento();
void raffina_disegna(HDC dc);
bool raffina_sopra(int x, int y);
bool raffina_mano(int x, int y);
bool raffina_mouse(UINT msg, int x, int y, WPARAM wp);
void raffina_clic_fuori(UINT msg);
bool raffina_tasto(UINT msg, WPARAM wp, LPARAM lp);
void raffina_chiudi();
// minimappa.cpp (Interface > Minimap): misura, FPS / ping / ora sotto la minimappa
void minimappa_benvenuto(uint16_t protocollo);          // pacchetti.cpp: ZC_BENVENUTO
void minimappa_latenza(const char* dati, int n);         // pacchetti.cpp: ZC_LATENZA
void minimappa_disegna(HDC dc, int larghezza, int fps); // dllmain.cpp: a ogni fotogramma, font gia' scelto
void icone_buff_disegna(HDC dc, int larghezza, int altezza); // icone_buff.cpp (scheda Buffs): icone degli stati
bool icone_buff_mouse(UINT msg, int x, int y, WPARAM wp); // interfaccia.cpp: barre dei buff trascinabili (true = preso)
void schede_inventario_disegna(HDC dc); // dllmain.cpp: suggerimento sulle schede dell'inventario
void junk_fotogramma(); // dllmain.cpp: a ogni fotogramma (junk.cpp)
// barre_mvp.cpp (Interface > HP bars): barre HP grandi sotto gli MVP
void barre_mvp_pacchetto(const char* buf, int n); // pacchetti.cpp: ogni pacchetto del server (guarda 0x09FD-0x09FF)
void barre_mvp_cambio_mappa();

// caricamenti.cpp (solo diagnosi, [diagnosi] caricamenti = 1): tempi di CFile::Open per fotogramma
double caricamenti_inizio();
void caricamenti_fine(double inizio, const char* nome);
void caricamenti_fotogramma();
