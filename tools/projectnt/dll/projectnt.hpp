// Project NT: estensione del client (projectnt.dll), cose comuni a tutti i moduli.
//
// Ogni funzione nuova sta in un file suo (un "modulo") con una funzione di avvio chiamata da dllmain.cpp.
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

// Scrive una riga in projectnt_dll.log (accanto all'eseguibile), con l'ora.
void pnt_log(const char* fmt, ...);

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
void schede_skill_avvio();     // schede_skill.cpp: schede della finestra delle skill al cambio di classe
void pacchetti_avvio();        // pacchetti.cpp: pacchetti fra il server e la DLL
void celle_avvio();            // celle.cpp: celle verdi/rosse del mercato sul terreno
void conferma_avvio();         // conferma.cpp: conferma d'acquisto nei negozi (al posto di quella di Gravity)
void oggetti_avvio();          // oggetti.cpp: nomi e icone degli oggetti dal client

// Dal server (pacchetti.cpp -> celle.cpp)
void celle_ricevute(const char* dati, int n);
void celle_via();

// Chiamate a ogni fotogramma (dal thread del gioco, prima che il fotogramma vada sullo schermo)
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

// --- Finestre nostre (interfaccia.cpp): disegno GDI scalato, mouse e tastiera dalla finestra del gioco ---
void interfaccia_disegna(HDC dc, int larghezza, int altezza); // a ogni fotogramma (dllmain.cpp)
float pnt_scala();
int pnt_s(float v);                       // misura scalata
HFONT pnt_font(int px, bool grassetto);   // Tahoma, px a scala 1
void pnt_riempi(HDC dc, const RECT& r, COLORREF c);
void pnt_bordo(HDC dc, const RECT& r, COLORREF c);
void pnt_tondo(HDC dc, const RECT& r, COLORREF pieno, COLORREF bordo, int raggio);
void pnt_scrivi(HDC dc, const RECT& r, const char* testo, COLORREF c, HFONT f, UINT formato);
void pnt_linea(HDC dc, int x0, int y0, int x1, int y1, COLORREF c, int spessore);
int pnt_larghezza_testo(HDC dc, const char* testo, HFONT f);
void pnt_disegna_icona(HDC dc, int x, int y, int lato, const PntIcona* icona);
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
uint32_t catalogo_prezzo_abituale(uint32_t nameid, int refine); // mediana delle vendite (senza carte), 0 se non la conosce
// chiede al server la mediana delle vendite di questi oggetti (id, raffinamento): per l'avviso della conferma d'acquisto
void catalogo_chiedi_abituali(const std::vector<std::pair<uint32_t, uint8_t>>& oggetti);

// --- Conferma d'acquisto (conferma.cpp) ---
void conferma_visto(const char* buf, int n);       // ogni pacchetto del server che il gioco riceve
bool conferma_intercetta(const char* buf, int len); // ogni pacchetto che il gioco manda: true = fermato
bool conferma_aperta();
void conferma_chiudi();  // annulla la conferma (connessione persa, ritorno al login)
bool catalogo_aperto();
void catalogo_chiudi();  // chiude il catalogo (connessione persa, ritorno al login)
void conferma_disegna(HDC dc);
void conferma_mouse(UINT msg, int x, int y, WPARAM wp);
bool conferma_tasto(UINT msg, WPARAM wp, LPARAM lp);

// --- Tema delle finestre nostre (tema.cpp): colori per ruolo da projectnt.ini [tema], pezzi delle finestre ---
enum class PntColore { Sfondo, Pannello, Titolo, RigaAlt, Sopra, Bordo, Testo, Debole, Accento, Verde, Arancio, Rosso, Campo,
                       TestoAcceso, Ombra, Quanti };
enum class PntStato { Normale, Sopra, Acceso, AccesoSopra, Spento };
COLORREF tema_colore(PntColore c);
void tema_finestra(HDC dc, const RECT& f);
void tema_ombra(HDC dc, const RECT& f);
void tema_barra_titolo(HDC dc, const RECT& r, const char* titolo, const PntIcona* icona = nullptr); // icona a sinistra
void tema_pulsante_titolo(HDC dc, const RECT& r, const char* simbolo, bool sopra, bool chiudi);
void tema_bottone(HDC dc, const RECT& r, const char* testo, PntStato stato, bool grassetto);
void tema_campo(HDC dc, const RECT& r, bool fuoco);
void tema_cursore_testo(HDC dc, int x, const RECT& campo);
void tema_tendina(HDC dc, const RECT& r);
void tema_intestazione(HDC dc, const RECT& r);
void tema_riga(HDC dc, const RECT& r, int indice, bool sopra);
void tema_bollino(HDC dc, const RECT& r, const char* testo, PntColore colore);
int tema_larghezza_bollino(HDC dc, const char* testo);
void tema_separatore(HDC dc, int x0, int x1, int y);
void tema_angolo(HDC dc, const RECT& f);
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
