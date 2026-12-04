// Project NT: estensione del client (projectnt.dll), cose comuni a tutti i moduli.
//
// Ogni funzione nuova sta in un file suo (un "modulo") con una funzione di avvio chiamata da dllmain.cpp.
// Gli indirizzi sono quelli dell'eseguibile 2022-04-06_Ragexe_1648707856 (lo stesso per tutti i giocatori):
// prima di cambiare il codice del client si controllano sempre i byte attesi, cosi' con un eseguibile diverso
// il modulo si spegne (e lo scrive nel log) invece di far chiudere il gioco.
#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstddef>
#include <cstdint>

// Scrive una riga in projectnt_dll.log (accanto all'eseguibile), con l'ora.
void pnt_log(const char* fmt, ...);

// Aggancia la funzione del client all'indirizzo dato: i primi n byte (almeno 5, istruzioni intere) devono essere
// uguali ad "attesi". Al loro posto mette un salto a "nuova". Restituisce la funzione originale da chiamare
// (i byte copiati + un salto al resto), oppure nullptr se i byte non corrispondono.
void* pnt_aggancia(uintptr_t indirizzo, const uint8_t* attesi, size_t n, void* nuova, const char* nome);

// Versione della DLL (es. "0.4"), mandata anche al server
const char* pnt_versione();

// Scrive un avviso sullo schermo, sotto la riga della DLL, per ms millisecondi.
void pnt_avviso(const char* testo, int ms);

// Manda al server un pacchetto nostro (0x0CFF) del tipo dato. Solo dal thread del gioco. Vedi pacchetti.cpp.
bool pnt_manda(uint16_t tipo, const void* dati, size_t n);

// Moduli
void dll_disegno_avvio();      // dllmain.cpp: scritta con gli FPS sopra ogni fotogramma
void schede_skill_avvio();     // schede_skill.cpp: schede della finestra delle skill al cambio di classe
void pacchetti_avvio();        // pacchetti.cpp: pacchetti fra il server e la DLL
void celle_avvio();            // celle.cpp: celle verdi/rosse del mercato sul terreno

// Dal server (pacchetti.cpp -> celle.cpp)
void celle_ricevute(const char* dati, int n);
void celle_via();

// Chiamate a ogni fotogramma (dal thread del gioco, prima che il fotogramma vada sullo schermo)
void caccia_ogni_fotogramma(); // caccia.cpp: avanzamento delle quest di caccia sopra il personaggio
