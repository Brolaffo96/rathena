# Project NT Settings: piano delle opzioni

Scritto il 06/12/2026 dagli screenshot del pannello di MyRO mandati da Simone: prendiamo le funzioni, non l'aspetto.
La base (finestra, registro delle voci, salvataggio) e' in `tools/projectnt/dll/impostazioni.cpp`, vedi `note_dll.md`.

## Server o DLL?

Molte opzioni "di aspetto" si possono fare **sul server**: e' lui che decide cosa mandare a ogni giocatore (costumi
degli altri, pet, cavalcature, meteo, animazioni dei buff, nomi delle skill dei mostri). Fatte cosi':
- niente reverse engineering dell'eseguibile, niente rischio con l'anti-cheat del client;
- si provano con i comandi GM come il resto del server.

La DLL serve solo per cio' che il server non vede: chat, numeri di danno, cursore, minimappa, finestre di Gravity,
area di clic, icone dei buff, indicatore dei lanci, scala dell'interfaccia.

Difficolta': S = piccola, M = media, L = grande (settimane di ricerca nell'eseguibile).

## Fase 1b: completare la base (prima del lavoro in parallelo)

Tutte le opzioni sotto hanno bisogno di questi pezzi. Se li scrivesse ogni sessione per conto suo, le sessioni
toccherebbero gli stessi file. Si fanno una volta sola, qui:

- Sezioni nella colonna delle schede (Display, Loot, Social, Character, This PC) e campo di ricerca fra le voci.
- Comandi nuovi:
  - cursore a slitta per i numeri;
  - quadratini dei colori;
  - sotto-voci rientrate, spente se la voce sopra e' spenta (es. Hide all costumes > Wings, Auras...);
  - piu' caselle sulla stessa riga.
- Liste con icona, nome, id e "x", campo + Add, Clear all, contatore "n / max". Servono per la lista nera del loot,
  i beam, la lista degli ignorati e le liste dei buff. Sul server: tabella `pnt_impostazioni_liste`
  (account, lista, valore).
- Terzo posto dove salvare, **per personaggio** ("this character, this PC"): nella sezione del personaggio dentro
  `projectnt_impostazioni.ini`.
- Le voci dell'account che servono al server arrivano al server subito (gia' fatto: `#PNTI_*`). Per le voci "solo
  sul server" il server deve rimandare l'aspetto ai giocatori vicini quando cambiano.

## Gruppi di lavoro

Ogni gruppo = un modulo `.cpp` della DLL (solo le sue voci) e/o un file in `src/custom/`, un branch, una sessione.

| # | Gruppo | Voci (dagli screenshot) | Dove | Lavoro |
|---|--------|-------------------------|------|--------|
| A | Annunci | Nascondere: drop rari, raffinamenti, eventi, battleground, conti delle missioni giornaliere/settimanali; spegnere gli achievement | Server + script | S |
| B | Gameplay | Mostrare EXP, zeny guadagnati/spesi, "skill not ready", furto di vita; protezione KS (off/io/party/gilda); escludermi dal bottino del party; blocco EXP (per personaggio) | Server | S-M; fatto il 06/12/2026 (`voci_gameplay.cpp`, `src/custom/projectnt_gameplay.hpp`, note_dll.md), provato da Simone |
| C | Giocatori | Nascondere i costumi degli altri (tutti / ali / grandi / aure / armi / scudi), tranne il party; sprite veri della classe (niente skin 3a/4a, `PNT_LOOK`); nascondere le cavalcature; nascondere i colori dei nomi | Server (pacchetti di aspetto per chi guarda) | M |
| D | Mostri e pet | Pet: tutti / solo miei / nessuno, nascondere le frasi dei pet; dimensione dei pet e degli MVP (normale, schiavi piccoli, MVP grandi) | Server (anche le dimensioni: effetto mandato a chi guarda) | M; fatto il 07/12/2026 (`voci_pet.cpp`, `src/custom/projectnt_pet.hpp`, note_dll.md), provato da Simone |
| E | Area loot | Raccogliendo un oggetto si prendono anche quelli intorno; lista nera (max 40) | Server | M |
| F | Beam dei drop | Per tipo (costumi, armature, armi, monete evento, drop con probabilita' all'uccisione); lista mia con colore (max 100) | Server (effetto del drop scelto per ogni giocatore) | M; fatto il 07/12/2026 (`voci_beam.cpp`, `src/custom/projectnt_beam.hpp`, note_dll.md), provato da Simone |
| G | Lista degli ignorati | Per account, max 50: non sussurrano e la loro chat sparisce | Server | S-M |
| H | Meteo e musica | Meteo: mappa / spento / neve / sakura / foglie / nebbia / nuvole / fuochi; ignorare la musica di NPC ed eventi; muto per le canzoni di Bard e Dancer. Jukebox futuro: canzone di una mappa sbloccata da un achievement (N mostri uccisi), scelta fra le sbloccate, anche per mappa | Server | S |
| I | Animazioni delle skill | Tabella di skill dei giocatori (ricerca con icona) con l'opacita': 0% = nascosta; su di me / sugli altri; giorno/notte | Server (0% e notte) + DLL (opacita' fra 10 e 90%, `effetti_opacita.cpp`) | M; fatto il 07/12/2026 (`voci_buff.cpp`, `src/custom/projectnt_buff.hpp`, note_dll.md); opacita' parziale (DLL) provata da Simone il 07/12/2026: tutte le skill dei due menu, niente finestra di tempo; regole generali per tutti i modi di disegno (CEffect, figli, Pneuma) e lista di prova `test_opacita.md`; sezione Ground skills (aree a terra, 10-100%, senza trappole) |
| J | Nomi delle skill dei mostri | Tutti / boss e MVP / solo MVP / nessuno; homunculus | Server (scritta sopra la testa) | S |
| K | Chat | Larghezza (anche dal bordo destro), altezza massima (15-50 righe), font (10-20, a capo per parole), righe di storico, messaggi da 90 caratteri, battle mode (/bm + Invio bloccato, spade sopra la chat); "nascondere la chat" tolto (basta F10) | DLL | L; fatto l'08/12/2026 (`chat.cpp`, note_dll.md), provato da Simone |
| L | Numeri di danno | Tutti / non quelli degli altri / nessuno | DLL | M; fatto il 14/12/2026 (`numeri_danno.cpp`, ZC_MIEI dal server, note_dll.md), provato da Simone |
| M | Bersaglio | Area di clic su mostri/NPC, oggetti a terra, trappole; attaccare solo con Ctrl | DLL | M-L; fatto il 14/12/2026 (`bersaglio.cpp`, scheda Targeting, note_dll.md), provato da Simone |
| N | Interfaccia | Scala minimappa, FPS/ping/ora sulla minimappa, font delle info, cursore (dimensione e colore), barre HP grandi degli MVP, rotella invertita, icone delle schede dell'inventario, colori elemento sulle carte, nascondere le insegne | DLL (insegne: server) | L (voce per voce); primo giro fatto il 15/12/2026 (cursore, rotella invertita, insegne nascoste: `voci_interfaccia.cpp`, `src/custom/projectnt_insegne.hpp`, note_dll.md), provato da Simone; secondo giro il 15/12/2026 (misura della minimappa, FPS/ping/ora sotto la minimappa, barre HP grandi degli MVP: `minimappa.cpp`, `barre_mvp.cpp`), provato da Simone; terzo giro il 15/12/2026 (font delle info, icone delle schede dell'inventario, scheda Junk con vendita automatica agli NPC: `schede_inventario.cpp`, `junk.cpp`), provato da Simone; colori elemento sulle carte: no (Simone) |
| O | Sovrapposizioni | Celle delle AoE, /square e /circle con colori, niente giallo di Quicken, combo accese sulla barra | DLL | L; fatto il 15/12/2026 (AoE cells, Square, Circle con colore e opacita', per personaggio: `sovrapposizioni.cpp`; Disable Quicken yellow: `quicken.cpp`; note_dll.md), provato da Simone; combo accese sulla barra: no (Simone); comandi /aoe /square /circle: non fatti |
| P | Lanci | Indicatore del lancio (stile, colori, opacita') per mostri / mie / altri giocatori | DLL + server | L; fatto il 15/12/2026 (area delle skill a terra durante il lancio, scheda Casts: `lanci.cpp`, `src/custom/projectnt_lanci.hpp`; note_dll.md), provato da Simone |
| Q | Buff | Icone avanzate (tempo, ordine, cornici colorate, conto alla rovescia), finestra dei buff osservati, liste osserva/nascondi | DLL | L; primo giro fatto il 16/12/2026 (icone, barre spostabili, opacita', buff nascosti: `icone_buff.cpp`, `voci_icone_buff.cpp`; note_dll.md), provato da Simone; manca la finestra dei buff osservati |
| R | Homunculus | IA avanzata (modalita', soglie HP/SP, fuga, distanze, giro a vuoto, skill, mostri) | DLL scrive la configurazione + IA in Lua | M |
| S | Pulsanti del menu | Colonne, margine, ordine trascinabile, quali mostrare | DLL | L |
| T | Stile delle finestre | Colori delle finestre di Gravity (preset, RGB, opacita', testo) | DLL | L |
| U | Graymap | Mappe grigie con colori personalizzati | DLL + GRF opzionale | L |
| V | Arena | Riquadri delle squadre | DLL, dopo l'arena ranked | L |
| W | Scala dell'interfaccia | UI scale | DLL | L, per ultima e da sola |
| X | Raccolta | Nascondere i giacimenti (mining) e i punti di pesca; finche' sono nascosti non si raccoglie | Server | S, quando ci saranno i sistemi |
| Y | Risoluzione nel gioco | Nelle impostazioni di Gravity (Alt+O, Advanced Settings) MyRO elenca le risoluzioni giuste dello schermo, con "Direct3D HAL" come dispositivo grafico; noi usiamo OpenSetup | DLL / eseguibile | M-L, da studiare |

Non ci servono: chat vocale, il D3D9 di MyRO.

**Miniere, pesca e raccolta servono** (Simone, 06/12/2026): li faremo anche noi, per dare tante ricette nuove a chi
cucina, ai Blacksmith e (raccolta) agli Alchemist. Sono un progetto a parte; nel pannello resta solo il gruppo X.

**Obiettivo di prestazioni:** MyRO gira a ~160 FPS pur con tutte queste funzioni (motore D3D9 loro). Noi stiamo sui
~55 FPS. Ogni modulo nuovo va misurato (profilo.cpp) e non deve togliere FPS. Piu' avanti va capito dove si
ferma il nostro client (limite dei fotogrammi, dgVoodoo, DX7).

## Ordine proposto

1. Fase 1b (base completa), qui.
2. Primo giro in parallelo, solo server e a basso rischio: **A** (annunci), **B** (gameplay), **C** (giocatori).
3. Secondo giro: **E** (area loot), **G** (ignorati), **H** (meteo), **J** (nomi delle skill dei mostri).
4. Poi D, F, I, e le voci della DLL una alla volta: K (chat) per prima, poi L e M.
5. Le grandi della DLL (N-V) quando le altre sono provate; **W** per ultima.
