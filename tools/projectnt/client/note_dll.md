# Appunti per l'estensione del client (projectnt.dll)

Eseguibile `2022-04-06_Ragexe_1648707856`. Indirizzi in memoria (base 0x400000), trovati il 04/12/2026.

## Come si trovano le classi: RTTI

L'eseguibile ha ancora i nomi delle classi (RTTI di Visual C++), per esempio `.?AVUISkillListWnd@@`.
Dal nome si arriva alla vtable: stringa - 8 = TypeDescriptor; il "CompleteObjectLocator" lo punta a +12;
la vtable e' subito dopo il puntatore al CompleteObjectLocator.

| Classe | vtable | Note |
| --- | --- | --- |
| CGameMode | 0xd3246c | SendMsg = metodo 6 (0x789f10), switch sui messaggi con tabella a 0x794b2c |
| UIWindowMgr | 0xd27a48 | oggetto globale a 0xee87c8 |
| UISkillListWnd | 0xd25e5c | finestra vecchia delle skill (costruttore 0x5fd790), non usata |
| UINewSkillListWnd | 0xd7a268 | finestra delle skill vera (id 0x25) |

## Finestre (UIWindowMgr a 0xee87c8)

- `0x6349a0` MakeWindow(id), thiscall, ret 4: crea la finestra (o mostra quella che c'e'). Switch: id -> byte a
  0x63cc00 -> tabella 0x63c860.
- `0x62b6c0` DeleteWindow(id), thiscall, ret 4: distrugge la finestra. Switch: id -> byte a 0x62daac ->
  tabella 0x62d7cc. (Gia' usata dal mercato per chiudere le finestre 0xae/0xaf.)
- **Finestra delle skill del client 2022 (Alt+S): UINewSkillListWnd** (vtable 0xd7a268, costruttore 0xafae30,
  0x294 byte), id 0x25, puntatore in [gestore + 0x2ac]. DeleteWindow(0x25) chiude anche la 0x2e.
- Finestre vecchie delle skill (UISkillListWnd, non usate): id 0x72 (puntatore in [gestore + 0x388]) e id 0x7e ([+ 0x390], insieme a [+ 0x8d4] = 1).
- `UIWindow::SetShow` (vtable + 0x34, 0x5116b0) scrive solo [finestra + 0x28] (visibile).

## Sessione (CSession a 0x1133c50)

- `0x899b50` SetJob(classe), thiscall, ret 4. Classe in [sessione + 0x15cc]. Chiama 0x869980 ("e' una quarta
  classe?") per la classe vecchia e la nuova: solo se cambia manda il messaggio 0x144 a CGameMode
  (interfaccia delle quarte classi, non le schede delle skill).
- `0x8539e0` GetJob.

## Gioco e personaggio

- `0xe8e300` gestore delle modalita' (CModeMgr): se [+0x58] == 1, [+4] e' la modalita' di gioco (CGameMode).
- CGameMode: [+0xcc] mondo (CWorld), [+0x2b8] finestrella dell'avanzamento delle quest di caccia (creata da
  0x795fc0), [+0x2bc] interfaccia delle quarte classi.
- CWorld: [+0x2c] il proprio personaggio (CPlayer).
- Personaggi (CRenderObject/CGameActor): [+0xac] x sullo schermo, [+0xb0] y dei piedi, [+0x5c] scala (float),
  [+0x40c] barra HP (UIPlayerGage, messa a (x - 30, y + pixel(12) * scala) da 0x82a832).
- `0x5ac530` pixel(n) = n * altezza dello schermo / 480, cdecl. `[0xee5be0]` schermo: [+0x24] larghezza, [+0x28] altezza.
- Finestre (UIWindow): [+0x14] larghezza, [+0x18] altezza, [+0x28] visibile; vtable + 0x10 = Move(x, y).

## Rete (CRagConnection)

- `0x90bac0` CRagConnection::instanceR(), cdecl: la connessione.
- `0x90b560` RecvPacket(char* buf, int* len) -> bool, thiscall, ret 8: prende un pacchetto intero dalla coda. La
  lunghezza viene dalla tabella 0xed9c40 (std::map id -> lunghezza, cercata con 0x483460): un id che non c'e' viene
  letto come pacchetto a lunghezza variabile (lunghezza nei byte 2-3).
- `0x90b6c0` SendPacket(int len, char* buf) -> bool, thiscall, ret 8: cambia l'id nel buffer (offuscamento), quindi
  si passa una copia. `0x90b0e0` GetPacketSize(id). `0x90b650` svuota la coda di ricezione.
- `0x7a0570` CGameMode::PollNetworkStatus: ciclo di RecvPacket nel buffer globale 0x1121a10 (0x10000 byte), poi switch
  su id - 0x73 (fino a 0xbb3, tabella 0x7aab40); un id fuori dallo switch va a 0x7aab1f = svuota la coda (si perdono i
  pacchetti dopo). Per questo i nostri pacchetti si tolgono dentro RecvPacket.
- Il client conosce id fino a 0x0cf0; rAthena accetta fino a 0x0cff (MAX_PACKET_DB). Nostri: 0x0CFE server -> DLL,
  0x0CFF DLL -> server.

## Disegno del mondo e celle a terra

- CView (vtable 0xd29cd0), metodo 3 `0x667ec0` (thiscall, ret): prepara il disegno del mondo. Matrice della vista in
  [vista + 0x98] (3x4 float), mondo in [vista + 0x1b0], terreno in [mondo + 0x28] (C3dGround15, vtable 0xd2997c).
- C3dGround15 metodo 14 (vtable + 0x38, `0x657270`): (matrice, x, y, colore ARGB) disegna grid.tga sulla cella, seguendo
  l'altezza; chiama `0x6572c0` (matrice, x, y, colore, texture, uv[8]) thiscall, ret 0x18, uv a 0xe8d9b4.
- Gestore delle texture 0xee5d28: `0x4eb3e0` GetTexture(nome da data\texture\, 0, 0), thiscall, ret 0xc.
- `0x76f730` CGameMode: cella sotto il mouse (int* x, int* y), thiscall, ret 8. Il cursore delle skill a terra
  (0x77a380) usa queste funzioni con i colori 0x66ff0000 / 0x660000ff; [CGameMode + 0xd0] = CView.

## Oggetti, file e finestre (catalogo del mercato, 05/12/2026)

- Tabella degli oggetti: `[0x1118abc]` = gestore (lo usa la funzione Lua AddItem 0x66a9d0); a +8 una std::map<int, voce>
  (MSVC: testa, quanti; nodo +0 sx, +4 padre, +8 dx, +0xd nil, +0x10 id, +0x14 voce). Voce: +0x04 nome non identificato,
  +0x1c risorsa non identificata, +0x40 nome identificato, +0x58 risorsa identificata, +0x7c slot.
- File dai GRF: CFile 0x4f8880 costruttore, 0x4f9010 Open(nome, 0, aggiungi_data, 0) (con 1 mette "data\" davanti),
  0x4f88f0 distruttore; [+8] dati, [+0x10] lunghezza. Icone: `data\texture\유저인터페이스\item\<risorsa>.bmp`.
- CBitmapRes: vtable 0xd67828 (+0x114/+0x118 misure, +0x11c pixel).
- Mouse: messaggi di Windows (CMouse, gestore a 0x907a40), niente DirectInput; HWND del gioco in 0x113b810.
- Vending: lista ZC 0x0b3d (12 + 64 byte per oggetto), acquisto CZ 0x0801. Conferma di Gravity:
  UIMerchantItemPurchaseMSGWnd (id 0xe6, vtable 0xd2647c), il suo OK (0x61c37b) fa CGameMode->SendMsg(0x53, [+0xac],
  [+0xb0]); la crea UIMerchantItemPurchaseWnd::SendMsg a 0x61ca23 (MakeWindow 0xe6): li' la DLL mette la SendMsg diretta.

## Finestra delle informazioni di un oggetto (tasto destro, 05/12/2026)

- `ITEM_INFO` (circa 0xe8 byte): costruttore `0x92c970` (thiscall), `0x9305f0` SetItemId(id) (thiscall, ret 4, scrive
  l'id come testo in +0x2c). Campi (da 0x7e0970, lista del negozio 0x0800): +0x00 tipo, +0x04 indice, +0x08 posizione
  dell'equipaggiamento, +0x0c 0 o 0x8000, +0x10 quantita', +0x14/+0x18 prezzo, +0x1c carte (4 x 4), +0x2c e +0x44
  std::string (distruttore `0x4771c0`), +0x5c identificato, +0x5d rotto, +0x60 raffinamento, +0x70 aspetto,
  +0x8c numero di opzioni, +0x90 opzioni (5 x 5 byte).
- Finestra 0x0c = UIItemCollectionWnd (vtable 0xd1dde8, costruttore 0x571e10, in [UIWindowMgr + 0x1fc]);
  0xea = UIItemCollection_ComparisonWnd (vtable 0xd1df70). Si riempiono con SendMsg(0, 0x18, &info, 1, 0, 0)
  (vtable + 0x88), che copia l'oggetto.
- Confronto (0x534973): se [0xee89c4] != 0 e byte [0x113947e] != 0, CSession `0x852150`(&info) (thiscall, ret 4) da'
  l'oggetto indossato nella posizione [+0x08], poi MakeWindow(0xea); senza oggetto DeleteWindow(0xea).
- Modulo `info_oggetto.cpp` (`pnt_info_oggetto`), usato dal catalogo: la riga del server porta `tipo` (come itemtype()
  di clif.cpp) e `posizione` (pc_equippoint_sub); il titolo del negozio nella riga e' sceso a 35 caratteri.
- SendMsg della finestra 0x0c = `0x59e740` (vtable 0xd1dde8 + 0x88, ma chiamata anche direttamente da 0x59c852,
  0x59c8fe, 0x59fffe: si aggancia la funzione, byte `55 8B EC 6A FF`). Con msg 0x18, val1 = &ITEM_INFO: l'id e' la
  std::string a +0x2c (testo inline se capacita' [+0x40] < 16, se no puntatore; lunghezza [+0x3c]).
- Modulo `chi_vende.cpp` (06/12/2026, patch 0083-0086): riga "Market: Sellers | Buyers" sotto "Item ID". E' testo
  vero della descrizione (`PNT_Market(ItemID)` messa da `crea_patch_client.py` in `SystemEN/LuaFiles514/itemInfo_f.lua`)
  con due link `<URL>Sellers<INFO>http://p.nt/s<id></INFO></URL>` (Buyers: `.../b<id>`, solo per gli id della tabella
  `PNT_Comprabili` = flag BuyingStore dell'item_db). Al clic su un <URL> il client chiama **ShellExecuteA** (IAT): la
  DLL ferma gli indirizzi `http://p.nt/` e chiama `catalogo_apri_oggetto(scheda, id, raff)`; il raffinamento viene
  dall'aggancio di 0x59e740 (ITEM_INFO +0x08 posizione, +0x60 raffinamento). Catalogo aperto = cambia scheda e cerca;
  chiuso = CZ_CAT_APRI 15 `<scheda>.B <nameid>.L`, il server apre come @market e la DLL fa la ricerca all'arrivo di
  ZC_CAT_APRI.
  Cose provate che NON vanno: disegnare i pulsanti/la riga con una finestra nostra sopra quella di Gravity (ridimensionando
  arrivava in ritardo o finiva sopra le scritte, e serviva leggere i pixel per trovare il posto); riga di 30 caratteri
  ("Market: Who sells  |  Who buys"): il client manda a capo le descrizioni dopo ~26 caratteri visibili e con un link
  spezzato ripete l'ultima parola sotto; spazio 0xA0 dentro i link: il client lo legge come primo byte di un carattere
  coreano. La lunghezza degli indirizzi nascosti non conta per l'a capo.

## Moduli della DLL

- `schede_skill.cpp`: aggancia SetJob; se la classe cambia, DeleteWindow + MakeWindow della finestra delle skill.
- `caccia.cpp`: a ogni fotogramma (dal Blt agganciato) Move della finestrella sopra la testa del personaggio.
- `pacchetti.cpp`: aggancia RecvPacket (toglie i 0x0CFE), manda i 0x0CFF; CIAO all'arrivo di ZC_ACCEPT_ENTER (0x02EB).
  Lato server `src/custom/projectnt_dll.hpp` (sd->pnt_dll, @pntping).
- `celle.cpp`: aggancia CView metodo 3 e disegna le celle del mercato (ZC_CELLE) con `cella.tga`; colori in `projectnt.ini`.
- `oggetti.cpp`: nomi e icone degli oggetti dal client. `interfaccia.cpp`: disegno delle finestre nostre, mouse e tastiera.
- `catalogo.cpp`: finestra del catalogo del mercato (pacchetti ZC/CZ_CAT_*, lato server `catalogo_dll`).
  Fase 2 (05/12/2026): filtri della vista Advanced (in coda a CZ_CAT_CERCA: `<tipi>.B <raff min>.B <raff max>.B
  <prezzo min>.L <prezzo max>.L <classe>.B <n>.B <carta>.L*n` + parte 2 `<tipi d'arma>.L <modo carte>.B <mappa>.16B`;
  tipi a bit come `F_ARMA`... nel server, tipi d'arma 1 << weapon_type, raff max 255 e prezzo max 0 = nessun limite)
  e Price history (CZ_CAT_STORIA `<nameid>.L <giorni>.B` -> ZC_CAT_STORIA, formato in `storia_dll`). ZC_CAT_ZENY 10
  `<zeny>.L` all'apertura e a ogni pagina. Campi di testo: `g_campo` (0 ricerca, 1-2 prezzo, 3 carta, 4-5 refine),
  Tab passa al campo dopo nella vista Advanced. Un clic dentro la finestra lascia la tastiera al catalogo (Invio cerca).
  Disposizione della seconda bozza: colonna dei filtri a sinistra (pillole `tema_chip`; la finestra non scende mai
  sotto l'altezza della colonna, `g_h_filtri`, ne' oltre lo schermo), righe su due linee senza intestazione.
  Price history e' una scheda in alto (`g_storia_aperta`): ricerca di oggetti (lista `g_storia_lista`), tendina del
  refine +0..+10 (CZ_CAT_STORIA `<nameid>.L <giorni>.B <raff>.B`, 255 = predefinito); ZC_CAT_STORIA ha in piu'
  `<raff>.B` (255 = non raffinabile) e `<pezzi venduti con carte>.L` dopo il medio, poi `<n>.B` a +30.
  Modo carte: 0 Any, 1 With cards (solo allora vale il nome della carta), 2 No cards. Icona del titolo: oggetto 670.
  Nessun prezzo di riferimento delle offerte (Simone, 05/12/2026): `abituale` delle righe e' la mediana delle vendite
  (7 giorni fino a ieri, stesso raffinamento, 0 con carte) e serve solo all'avviso +300% di `conferma.cpp`
  (`catalogo_prezzo_abituale(nameid, refine)`); `abituale` di ZC_CAT_STORIA vale sempre 0; il grafico finisce ieri.
- `conferma.cpp`: conferma d'acquisto nei negozi (ferma 0x0801 in SendPacket, sostituisce la finestrella di Gravity).
  All'arrivo della lista 0x0b3d chiede al server le mediane degli oggetti (CZ_CAT_ABITUALI 8 -> ZC_CAT_ABITUALI 12),
  cosi' l'avviso vale anche senza aver cercato l'oggetto nel catalogo. Una volta al giorno per oggetto: la
  risposta porta la prossima mezzanotte del server e la DLL svuota le mediane solo allora. Si trascina dalla barra del titolo.
- `tema.cpp`: colori (ruoli, `[tema]` di projectnt.ini) e pezzi delle finestre nostre; le finestre non disegnano da sole.

## Catalogo, parte B (05/12/2026)

- Preferiti: CZ_CAT_PREFERITI 9 (`<azione>.B [<nameid>.L <raff>.B]`, 0 lista, 1 aggiungi, 2 togli) -> ZC_CAT_PREFERITI 13
  (`<n>.B (<nameid>.L <raff>.B <mediana>.L <venduti>.L <in vendita>.L <negozi>.W) * n`). Il server la manda anche
  all'apertura del catalogo (per le stelline). Raff 255 = non raffinabile; la DLL tratta 255 come +0 quando cerca.
- My shops: CZ_CAT_MIEI 10 (`<azione>.B [<id>.L]`, 0 lista, 1 chiudi, 2 modifica) -> ZC_CAT_MIEI 14, un negozio per
  pacchetto (`<indice>.B <totale>.B ...`, vedi `miei_dll` in projectnt_mercato.cpp). Dopo Close/Edit la DLL richiede
  la lista dopo 1,2 s, e ogni 30 s mentre la scheda e' aperta.
- Stellina: `tema_stella` in tema.cpp (poligono a 10 punte, arancio se piena).
- Avvisi di prezzo (fase 3): CZ_CAT_PREFERITI azione 3 `<nameid>.L <raff>.B <soglia>.L`; ZC_CAT_PREFERITI ha 23 byte per
  preferito (soglia in fondo). Nella lista: pulsante "Set price alert" / "Alert: X z", campo con sole cifre
  (Invio salva, Esc annulla, vuoto = toglie); con l'avviso attivo una x accanto lo toglie. Massimo 5 avvisi
  per account (AVVISI_MAX, uguale nel server).
- Togliere un preferito cancella la riga e quindi anche l'avviso: se il preferito ha un avviso, il primo clic sulla
  stella chiede conferma (`g_pref_conferma`; nella lista "Sure? Remove" al posto di History e stella), il secondo lo toglie.

## Connessione persa (05/12/2026)

- Dopo un crash del server il catalogo restava aperto sopra il login (e la conferma, modale, bloccava i clic).
- `pacchetti.cpp` aggancia `recv` di ws2_32: l'eseguibile la importa per numero (16), quindi `pnt_aggancia_iat`
  (dllmain.cpp) cerca nella IAT la voce che vale `GetProcAddress(ws2_32, "recv")`. recv = 0 o errore 10052/53/54/58/60
  -> `pnt_connessione_persa()`.
- `interfaccia_disegna`: se la connessione e' persa o il gestore delle modalita' (0xe8e300 + 0x58) passa da 1
  (in gioco) ad altro, `catalogo_chiudi()` e `conferma_chiudi()`.

## Stile Ragnarok delle finestre nostre (05/12/2026)

- `pnt_pezzo_ui(nome)` (oggetti.cpp) legge `data	exture\<interfaccia utente>asic_interface\<nome>.bmp` con CFile
  (stessa cartella delle icone, senza `item\`), magenta trasparente, in memoria per nome.
- `pnt_disegna_pezzo` (interfaccia.cpp): AlphaBlend di un pezzo stirato nel rettangolo.
- `tema.cpp`: `tre_pezzi` (bordi in proporzione all'altezza, centro stirato). Pezzi usati: `titlebar_left/mid/right`,
  `sys_close_off/on`, `sys_mini_off/on`, `btn_out/over/press/disable_left/mid/right`, `txtbox_l/m/r`, `tab_l/m/r`,
  `tab_a_l/m/r` (scheda scelta), `rodexsystem
enewal\checkbox_on/off`. Senza un pezzo si torna al disegno coi colori.
- Colori predefiniti chiari (fondo bianco, testo nero); `[tema]` di projectnt.ini vale ancora per le parti disegnate da noi.
- Bordi nitidi (05/12/2026): i pezzi si disegnano a scala intera `pnt_k()` (= scala arrotondata, minimo 1);
  bordi a sinistra/destra larghi `w * k`, in verticale un terzo in alto e uno in basso a `k`, solo il centro stirato
  (`pezzo_alto`). Stirare tutto di 1,8 volte faceva i bordi sfocati.
- `pnt_pezzo_ui("^nome")` = cartella dell'interfaccia (es. `^btn_resize`, l'angolo a righe dell'inventario).
- My shops (prototipo A2, scelto da Simone il 05/12/2026): a sinistra la lista dei negozi come la posta (banda
  `titlebar` in testa, slot del primo oggetto, riga scelta azzurra con la striscia del tipo, `tema_tratteggio` fra le
  righe, pagine se non entrano); a destra il negozio scelto (`g_miei_scelto`): slot `itemwin_mid` (`tema_slot`) 6 per
  riga, 12 in vendita e 5 in acquisto, nome e prezzo sotto, totale, piede chiaro con Edit/Close e i messaggi.
- Cambio di mappa (05/12/2026): `mio_recv` chiude catalogo e conferma quando arriva ZC_NPCACK_MAPMOVE 0x0091 o
  ZC_NPCACK_SERVERMOVE 0x0092 / 0x0AC7 (restavano sopra la schermata di caricamento).
- ZC_CAT_MIEI byte 100: bit 0 = personaggio del negozio, bit 1 = sulla mappa del negozio. Edit solo con tutti e due
  (anche il server rifiuta la modifica da un'altra mappa). Suggerimento degli slot: totale del blocco (prezzo x quantita').

## Avviso accanto a Edit (patch 0053)

In My shops, se Edit e' spento, accanto al pulsante (a sinistra, arancio grassetto) c'e' il perche':
"Log in with <personaggio> to edit" o "Go to <citta'> to edit".

## Mercato a distanza (patch 0054, 05/12/2026)

- Protocollo 3: le righe del catalogo (ZC_CAT_RISULTATI) sono di 136 byte, con `fee` (costo a distanza da dove
  si trova il giocatore) e `qui` (negozio sulla stessa mappa). La riga mostra "Fee N z" oppure "On this map".
  Una DLL vecchia (protocollo 2) riceve il catalogo di Gravity.
- ZC_CAT_FEE 15, prima di ogni lista di negozio: `<npc_id>.L <costo>.L <a distanza>.B <n>.B` e n tratti da 39 byte
  `<da>.16B <a>.16B <costo>.L <mappe>.W <tipo>.B` (0 a piedi, 1 Kafra, 2 NPC/nave, 3 nessun percorso).
  `conferma.cpp` lo somma al totale: righe Items / Remote fee (?) / Total, avviso "items will arrive by mail"; sopra il
  "?" un tooltip con i tratti ("Prontera > Morocc (Kafra) 1,200 z", "Morocc > Anthell02 (5 maps) 1,000 z").
- Server: `src/custom/projectnt_viaggi.hpp` (Dijkstra sui warp caricati + `db/import/projectnt_viaggi.txt` da
  `tools/projectnt/viaggi_mercato.py`).

## Tassa nella finestra del Vending (client)

La finestra del Vending scrive "Total amount" togliendo una tassa calcolata dal client: funzione 0x4769e0
(prezzo a 64 bit -> percentuale): `prezzo >= 10.000.001 ? 5 : 0` (regola kRO). Il server non la applica (il mercato
usa `projectnt_mercato_tassa`). Per far vedere la nostra tassa basta una patch di 6 byte all'inizio della funzione:
`mov eax, N; ret` (B8 N 00 00 00 C3) per una tassa fissa del N% (solo percentuali intere), oppure `xor eax, eax; ret`
(31 C0 C3) per nessuna tassa. Da fare quando si decide la tassa (05/12/2026: per ora 0).

## Cursore del gioco sopra le nostre finestre (patch 0055)

0x660d90 = metodo del modo di gioco (ecx = [0xe8e304]) che disegna il cursore con data\sprite\cursors.act/.spr:
azione in [modo + 0x50], fotogramma gia' animato in [modo + 0x54] (calcolato con timeGetTime - [modo + 0x24]),
posizione del mouse in [0xe9ab7c]/[0xe9ab80] (+ [modo + 0x30]/[+0x34]), disegno con 0x660f60. Il cursore e' nel
fotogramma, sotto le finestre della DLL: `cursore.cpp` legge gli stessi file e ridisegna gli strati di quel
fotogramma sopra le nostre finestre (offset dello strato = centro dell'immagine rispetto alla punta).
Patch 0056: come sopra le finestre di Gravity, sempre l'azione 0 (freccia normale), un fotogramma ogni 4 x 24 ms
(stesso conto di 0x660d90 per l'azione 0), anche se sotto c'e' un mostro o un NPC. Se i file non
si leggono torna la freccia di Windows (riga "cursore:" in projectnt_dll.log).
Catalogo: la fee ("Fee N z" / "On this map") ora sta sotto il prezzo, non piu' in fondo alla seconda riga.

## Cursore nativo di Windows e latenza

Il gioco sceglie ancora azione e fotogramma. Sul thread della finestra, dopo l'aggancio della procedura in
`interfaccia.cpp`, `cursore_avvio` verifica i byte della chiamata a 0x660f60 in 0x660f1b. Se la verifica fallisce,
il gioco continua a disegnare il cursore. Altrimenti Windows sposta il puntatore anche tra due fotogrammi del gioco.

`cursore.cpp` compone gli strati dello SPR con scala, specchio e alfa dell'ACT. Calcola il riquadro dopo la scala,
includendo la punta. Conserva al massimo 512 cursori, uno per fotogramma dell'animazione. Se la creazione fallisce,
usa il disegno originale e riprova quel fotogramma dopo un secondo. Sopra le finestre della DLL entrambi i percorsi
usano la stessa freccia animata della patch 0056. Alla perdita del fuoco ripristina il cursore precedente e annulla
le proprie chiamate a `ShowCursor`. Alla chiusura della finestra libera i cursori creati.

Con il ridimensionamento gestito da **Sistema** nelle proprieta' di compatibilita' di Windows, la DLL
misura quanti pixel fisici occupano 96 pixel della finestra con `LogicalToPhysicalPointForPerMonitorDPI`.
Applica il rapporto al cursore gia' composto, compresi il punto di clic e l'eventuale oggetto trascinato.
Se la scala cambia, ricrea i cursori di Windows al primo uso di ogni fotogramma. Il controllo avviene
ogni 250 ms mentre il puntatore e' sul gioco.

### Trascinamento degli oggetti

Prima la freccia si muoveva con Windows e l'icona dell'oggetto aspettava il fotogramma del gioco.
Per tenerle insieme, la DLL controlla sia la chiamata che disegna l'oggetto (0x779a27) sia quella
successiva che sceglie il cursore (0x779a55). Legge lo sprite scelto dal client una volta per trascinamento
e lo compone sotto il puntatore nello stesso cursore di Windows. Il punto di clic rimane quello della freccia.
Per gli oggetti a uno strato applica la scala dell'ACT una volta per trascinamento. Per esempio, la Cotton Shirt
usa una scala doppia. Anche a scala normale il gioco campiona lo sprite fra il primo e l'ultimo pixel.
Per mantenere la trasparenza dei bordi, la DLL riproduce il filtro bilineare della texture A1R5G5B5 e applica
l'alfa del gioco (250 su 255) solo all'oggetto, prima di comporlo con la freccia.
Al rilascio libera i cursori combinati. Gli sprite ruotati o a più strati restano al gioco.
Se Windows non mostra il cursore combinato, il gioco disegna prima l'oggetto e poi il puntatore.

### Classic a schermo intero con risoluzione diversa dal desktop

Per i client esistenti, chiudi il gioco e in `dgVoodoo.conf`, sezione `[General]`, imposta
`ScalingMode = unspecified`. Per i nuovi client lo fa `configura_dgvoodoo.py`. Lascia `Resolution = unforced`.
Con `stretched_ar` dgVoodoo ingrandiva il fotogramma lasciando il puntatore di Windows nelle coordinate del
desktop. Al primo avvio si vedevano anche due cursori. Con `unspecified` la scala dipende dalla scheda video
o dal monitor. Scegli una risoluzione supportata dallo schermo.

All'avvio e al rientro da Alt+Tab Classic puo' mantenere la risoluzione del desktop. Il primo messaggio
`WM_ACTIVATEAPP` puo' arrivare prima che la DLL agganci la finestra. Per questo, se il gioco e' gia' in
primo piano, la DLL controlla la risoluzione anche al fotogramma successivo all'aggancio. Se la superficie
ha un back buffer, la finestra copre il monitor principale e le dimensioni non coincidono, imposta
temporaneamente la risoluzione del gioco. Quando si passa a un'altra applicazione o si esce dal gioco
torna alla risoluzione di Windows.

### Prova locale con `projectnt.dll` (Release / Win32)

- In finestra, con il ridimensionamento DPI gestito da Sistema, confronta il 100% e il 200% di Windows.
  Al 200% la freccia e l'oggetto trascinato devono raddoppiare insieme all'interfaccia e la punta deve
  restare sul punto di clic. Verifica anche il passaggio fra due monitor con scale diverse, se disponibili.
- Con Classic, desktop a 1920x1080 e gioco a 1760x990 a schermo intero, avvia il client da zero. Controlla
  che si veda una sola freccia, che OK si illumini sotto la punta e che si raggiunga l'angolo in basso a destra.
  Ripeti dopo due passaggi ad altre applicazioni con Alt+Tab. Verifica che il desktop torni a 1920x1080
  ogni volta che lasci il gioco. Ripeti a 1024x768 (4:3) con due avvii da zero, poi in finestra e a risoluzione nativa.
- Passa dal terreno a un NPC e poi all'inventario. Verifica che il fumetto cambi dimensione senza spostare la punta.
- Trascina Cyfar nell'inventario e inverti direzione più volte. L'icona deve seguire la punta senza scia
  e sparire al rilascio. Ripeti con una Cotton Shirt sia dalla scheda Equip dell'inventario sia dalla finestra
  dell'equipaggiamento. Su uno sfondo chiaro verifica che i bordi di entrambi gli oggetti siano sfumati
  e la freccia resti nitida. Controlla la dimensione della maglia e riprova dopo Alt+Tab. Al primo trascinamento riuscito
  cerca nel log 'cursore: oggetto e puntatore visibili nello stesso cursore nativo'.
- Apri il catalogo e una conferma. Verifica che appaia una sola freccia, anche sopra un NPC.
- Passa alla barra del titolo e a un'altra finestra con Alt+Tab, poi torna in gioco. Il puntatore deve restare visibile.
- In `projectnt_dll.log` cerca `cursore: aggancio nativo installato` e, dopo il primo uso, `cursore: nativo visibile`.
  In caso di errore il log riporta l'operazione fallita e il codice restituito.

**Limite di un fotogramma in coda: tolto (13/12/2026).** Il branch metteva `SetMaximumFrameLatency(1)` nel motore
Direct3D 11. Prova di Simone a pay_dun00 (monitor a 165 Hz): senza limite 165 FPS, con il limite 90-135 instabili,
perche' il processore aspetta la scheda video a ogni fotogramma. Resta la coda di Windows (3, scritta nel log come
`motore: maximum frame latency = 3`): il mouse resta pronto lo stesso, perche' il cursore nativo lo muove Windows.

## Finestre di Gravity: trasparenza, ordine, FPS (patch 0057)

UIWindow (vtable 0xd71958): +0x14 larghezza, +0x18 altezza, +0x1c x, +0x20 y, +0x24 superficie, +0x28 visibile.
Move = vtable+0x10 (0xa935c0). Trasparenza: metodo vtable+0x94 (0xa8fb90), [+0x38] alfa voluto, [+0x40] alfa di
adesso, [+0x3c] tick: un passo ogni 16 ms verso quello voluto. Trascinando il gioco mette 0xAA (0x50f4a9), al rilascio 0xFF.
UIWindowMgr = 0xee87c8: il disegno (0x641660) scorre la std::list in [mgr+0x174] (nodo: +0 next, +8 finestra);
l'ultima disegnata e' quella sopra. Cliccare una finestra la porta in fondo alla lista.

`interfaccia.cpp` ora:
- disegna catalogo e conferma in due bitmap in memoria (Strato) e le rifa' solo se serve (mouse/tasti sopra di
  loro, pacchetti del catalogo, apertura/chiusura, ogni 250 ms per i tempi); a ogni fotogramma solo AlphaBlend.
  Prima si ridisegnava tutto il catalogo (GDI, icone, testi) a ogni fotogramma: era questo a far calare gli FPS;
- trascinando: alfa 170 (0xAA), stesso passo di Gravity (1 ogni 16 ms);
- ordine: le finestre di Gravity aperte dal giocatore (entro 1 s da un clic/tasto dato al gioco) o cliccate stanno
  sopra le nostre (`g_sopra`): i loro rettangoli si tolgono dal disegno (ExcludeClipRect) e i clic li' vanno al gioco.
  Un clic sul catalogo lo riporta sopra (svuota `g_sopra`). Si ignorano le finestre vuote o grandi quanto lo schermo.

## FPS con equipaggiamento e skill tree (patch 0058-0059)

Ridisegno: in 0xa8d990 (vtable+0x98) se [finestra + 0x58] == 1 si chiama OnDraw (vtable+0x44) e si azzera il flag;
Invalidate (vtable+0x8c, 0xa934b0) lo mette a 1 (e lo passa al genitore [+0x10] se [genitore + 0x78] == 1).
Misura con `profilo.cpp` (acceso da `projectnt_diagnosi.ini` [diagnosi] profilo = 1, file solo locale): senza
finestre ~58 FPS e <1 ms di finestre; con l'equipaggiamento 28 FPS, OnDraw di UIEquipWnd 17 ms a ogni fotogramma;
con lo skill tree ~40 FPS, OnDraw di UINewSkillListWnd 6 ms a ogni fotogramma.
Causa: il giro del gestore (0x63ff4a-0x63ffcb) chiama Invalidate a ogni fotogramma su [gestore + 0x398], 0x1c8
(UIEquipWnd), 0x1cc, 0x3c0, 0x39c, 0x2ac (UINewSkillListWnd, se [0x1133ce4] == 0), 0x36e0; anche UIShortCutWnd e
UIQuikSlotWnd da 0x63dc5c (economiche). `ridisegno.cpp` aggancia Invalidate e salta le chiamate che tornano a
0x63ff6e (equip) e 0x63ffbf (skill) se la finestra e' passata da meno di `[interfaccia] ridisegno_ms` (100; 0 = come
Gravity). Le altre richieste passano subito.
Patch 0060-0062: campionatore in `profilo.cpp` (thread che ferma il gioco ogni ~1 ms durante l'OnDraw) e tempi delle
funzioni GDI della tabella delle importazioni (slot 0xcdb07c-0xcdb0d0). I testi delle finestre passano da 0xa975e0
-> 0x4d70e0 (GetDC della superficie, GetCurrentObject, SetBkMode) -> 0x4d9cb0 -> 0x4da040 (SelectObject +
GetTextExtentPoint32W [+ GetCharABCWidthsW]) / 0x4da1a0 (SelectObject + TextOutW) -> 0x4d7470 (ReleaseDC).
Per un OnDraw di UIEquipWnd: 538 GetTextExtentPoint32W = 19,6 ms su 24,6 (36 us l'una), 364 TextOutW 1,9 ms,
1623 SelectObject 1,3 ms. UINewSkillListWnd: 269 GetTextExtentPoint32W = 3 ms su 5,2.
`ridisegno.cpp` ricorda le misure (slot 0xcdb09c): chiave LOGFONTW + GetTextCharacterExtra + testo, al massimo
50000 voci; `[interfaccia] misure_testi = 0` la spegne.
Risultato (provato da Simone, 05/12/2026): OnDraw di UIEquipWnd 3,8 ms (GetTextExtentPoint32W 0,57 ms), skill tree
2,3 ms; con l'equipaggiamento aperto ~55 FPS (prima 28), come senza finestre.

## Controlli anti-trucchi del client: cosa NON deviare (05/12/2026)

- **TextOutW**: 0x909530 (e 0x9094af, 0x9094ff) fa GetProcAddress(gdi32, "TextOutW") e lo confronta con la tabella
  delle importazioni (0xcdb098). Se e' deviata (o c'e' un debugger) a caso (rand) mostra il messaggio 800
  "At least one hazardous program has been detected..." (o 0x359), segna [[0x113bf78] + 0xd] = 1, chiude la
  connessione (0x90b000) e il gioco (0x661ae0). Successo con la misura della patch 0061-0063 (deviava TextOutW):
  tolta nella 0064. Le altre funzioni GDI non sono controllate (GetTextExtentPoint32W deviata da ridisegno.cpp va bene).
- Altri confronti con la tabella (controlli dello speedhack, 0xb6c27f-0xb6c35b): WSASend, send,
  QueryPerformanceCounter, GetTickCount: non deviarle. `recv` (pacchetti.cpp) non e' controllata.

## FPS delle finestre nostre (patch 0063-0064)
Catalogo: un ridisegno ~9,7 ms; muovendo il mouse si ridisegnava a ogni fotogramma (36 FPS). Ora: misure dei testi
ricordate e ExtTextOut al posto di DrawText (`pnt_scrivi`), copia sullo schermo solo del rettangolo disegnato
(da ~550.000 a meno pixel), ridisegni dovuti al solo mouse al massimo ogni 50 ms (`MOUSE_MS`).
Patch 0064 (provata): mouse sopra il catalogo 45 FPS (prima 36), niente piu' "hazardous program". Campioni del
ridisegno del catalogo (~10 ms): ~68% chiamate GDI (win32u: AlphaBlend dei pezzi e delle icone, testi, riempimenti),
~30% i due giri sui pixel di `rendi`. Il campionatore ora conta anche la DLL ("dll+0xOFFSET"): la mappa delle
funzioni e' `bin/Release/projectnt.map` (GenerateMapFile), da tenere insieme alla DLL della prova.
Patch 0065: `pnt_disegna_pezzo` dentro uno strato fonde a mano nella memoria dello strato (niente AlphaBlend del GDI),
giri sui pixel con SSE2 (4 pixel per volta).
Risultato 0065 (provata da Simone, 05/12/2026): ridisegno del catalogo da ~10 a ~4,3 ms, mouse sopra il catalogo
~50 FPS (senza finestre ~53-55), conferma 1,6 ms. Resta la copia sullo schermo, 0,9 ms per fotogramma: il
rettangolo disegnato resta di ~550.000 pixel (qualcosa riempie anche il margine: da guardare se serve). Misura spenta.

## Trasparenza, copia e catalogo (patch 0066, 06/12/2026, da provare)
- Opacita' delle finestre di Gravity (0xa8fb90, vtable +0x94): non 1 punto ogni 16 ms, ma a ogni fotogramma
  `alfa += (timeGetTime - [+0x3c]) >> 4`, con [+0x3c] = momento in cui e' cambiato l'obiettivo: accelera e va da 255
  a 170 in ~0,2 s. `aggiorna_alfa` (interfaccia.cpp) ora fa lo stesso conto (prima 1,4 s: piu' lento di Gravity).
- Finestra di Gravity trascinata sopra il catalogo: prima il suo rettangolo si toglieva dal catalogo e, a opacita'
  170, attraverso si vedeva la mappa. Ora, se la finestra sta sopra (`g_sopra`) e ha [+0x40] < 255, si legge la sua
  immagine dalla superficie [+0x24] (vtable +8 = GetDC(HDC*) -> bool, +0xc = ReleaseDC(HDC); stessi metodi di
  0x4d70e0 / 0x4d7470, usati dai testi delle finestre) e si mescola a quell'opacita' sopra i pixel del catalogo
  (magenta = trasparente). Finestre composte ([+0x78] == 1, disegnate da [+0xc] in 0x6417b0): tolte come prima.
  Il disegno di una finestra nel giro del gestore: 0x6417e5 ([+0x24]->vtable+0x2c(x, y, w, h, alfa << 24 | 0xffffff)).
- Copia sullo schermo: lo strato si divide in rettangoli tutti opachi (`calcola_opachi`, righe con gli stessi
  tratti unite, al massimo 300) e si copia con BitBlt (solo scrittura) al posto di AlphaBlend (che legge anche lo
  schermo); AlphaBlend resta solo mentre si trascina (opacita' 170). Da misurare con il profilo.
- Catalogo: la tendina dei suggerimenti non si apre piu' all'apertura (la lista dei vendibili ZC_CAT_COMPRABILI
  rifaceva i suggerimenti e apriva la tendina: ora `g_sugg_vecchi`); informazioni dell'oggetto (tasto destro) a
  sinistra del catalogo; filtro Where (Anywhere / On this map) in Buy e Sell to stores (parte 3 di CZ_CAT_CERCA);
  ZC_CAT_ZENY ha un byte in piu' (in citta'): fuori citta', in Sell to stores, "Open" e' spento sui buying store di
  altre mappe e al posto della fee c'e' "Only from a town". Risultati: prima la fee piu' bassa, casuale a parita'.
- Schede Buy / Sell to stores (06/12/2026, segnalato da Simone): il server riapre il catalogo sempre su Buy
  (ZC_CAT_APRI con scheda 0) e la DLL cambiava solo `g_scheda`, senza scambiare lo stato delle schede: Buy mostrava
  i risultati di Sell e il cambio scheda dopo salvava lo stato sbagliato. Ora senza testo si resta sulla scheda
  lasciata e la sua ricerca si rifa' (il server la dimentica: searchstore_close all'apertura). Ogni scheda ricorda i
  suoi risultati (si vedono subito tornandoci); la ricerca rifatta parte appena il server la accetta (DLL_PAUSA = 1 s:
  prima "You are searching too fast" e risultati persi), con `g_cerca_dopo`; finche' non arriva, "Open" aspetta
  (il server conosce solo l'ultima ricerca). Risposte di ricerche dell'altra scheda arrivate dopo il cambio: ignorate.
- Scelta della cella del negozio con due clic (06/12/2026, Simone): il primo clic su una cella verde ci fa camminare
  e la segna come scelta (stato 3 di ZC_CELLE = giallo, `[celle] scelta` / `scelta_mouse` in projectnt.ini), il
  secondo clic sulla stessa cella apre il negozio; prima il negozio si apriva al primo clic e non si poteva camminare
  sulle celle verdi. Spiegazione in chat e sopra la testa (clif_disp_overhead_ a SELF) all'inizio e dopo il primo clic.
  Distanza fra negozi dei giocatori: `projectnt_mercato_distanza_negozi: 1` (una cella libera intorno); dagli NPC veri
  resta `min_npc_vendchat_distance: 3` (`vicino_sub` in projectnt_mercato.cpp riconosce i cloni).

## Project NT Settings (fase 1, 06/12/2026, patch 0069)

- `impostazioni.cpp`: finestra "Project NT Settings" (schede a sinistra, voci a destra, Reset this tab con due clic,
  angolo per ridimensionare, Esc chiude) e **registro delle voci**. Si apre con `@settings [scheda]` (ZC_IMP_APRI) o con
  il tasto della scheda General (Alt+N predefinito, Ctrl+Alt+N, solo @settings). Alt+N arriva come WM_SYSKEYDOWN:
  interfaccia.cpp lo passa a `impostazioni_tasto_apri` prima dei tasti delle finestre (e prende il suo WM_SYSCHAR).
- **Come si aggiunge un'opzione** (fase 2, anche in sessioni parallele): un modulo nuovo `.cpp` con la sua funzione di
  avvio (in dllmain.cpp, dopo `impostazioni_avvio`) che chiama `pnt_voce()` per ogni voce: chiave unica [a-z0-9_]
  (max 24), scheda (ordine in `SCHEDE`), gruppo, titolo e aiuto in inglese, tipo (Spunta, Scelta, Numero, Pulsante),
  PC o Account, predefinito, callback `cambiata`. Il modulo legge il valore con `pnt_impostazione("chiave")` (veloce,
  anche a ogni fotogramma). La finestra non va toccata.
- Voci del PC: `projectnt_impostazioni.ini` nel client, `[impostazioni]` (solo i valori diversi dal predefinito) e
  `[finestra]` (posizione, misure, ultima scheda). **Non** projectnt.ini: lo distribuisce il patcher.
- Voci dell'account: variabili `#PNTI_<chiave>` dell'account (acc_reg_num), si salva la **differenza dal
  predefinito** (0 = predefinito, la variabile non c'e'). Server: `src/custom/projectnt_impostazioni.hpp`
  (`leggi(sd, chiave, predefinito)` online, `leggi_account(account_id, ...)` anche offline dal database). Pacchetti
  (protocollo 4): CZ_IMP_CHIEDI 11 (`<n>.B <chiave>.24B * n`, a blocchi di 60) -> ZC_IMP_VALORI 16 (`<n>.B (<chiave>.24B
  <differenza>.L) * n`, solo con `sd->vars_ok`: la DLL richiede ogni 2 s, al massimo 60 volte, dopo BENVENUTO);
  CZ_IMP_SALVA 12 (`<chiave>.24B <differenza>.L`). Finche' non arrivano le voci dell'account sono spente
  ("Account: loading...").
- Voci di base: General > tasto; Interface > Window size (Auto o 75-200%: `pnt_scala_scelta()`, vince su
  `[interfaccia] scala`), riga in alto con versione e FPS; Market > Price alert mails (account: `avvisi_prezzo` nel
  server non manda la mail se e' Off).
- interfaccia.cpp: le finestre nostre non modali stanno in `NOSTRE` (una riga per finestra: aperta, rect, trascinata,
  disegna, sopra, mouse, clic_fuori, tasto, chiudi), ognuna col suo strato; `g_ordine` = ordine fra loro (l'ultima
  cliccata o aperta sopra); `bersaglio()` sceglie quella che riceve il mouse. La conferma resta a parte (modale).

## Project NT Settings, fase 1b (06/12/2026): la base per tutte le opzioni

- Colonna di sinistra: campo "Search settings" (cerca in titolo, aiuto, gruppo e scheda; risultati raggruppati
  "Scheda > gruppo"), poi le schede divise in sezioni (`SCHEDE` in impostazioni.cpp: Project NT, Display, Loot, Social,
  Character, This PC, Developer; una scheda che non c'e' va in "Other"). La colonna scorre con la rotella.
- Tipi di voce (`PntVoceTipo`): Spunta, Scelta (pillole, o `< valore >` se non ci stanno), Numero (- valore +, rotella
  sul valore), **Cursore** (slitta: anteprima mentre si trascina, si salva quando si lascia il mouse), **Colore** (13
  quadratini `PALETTE`, valore RRGGBB; un colore fuori tavolozza appare come primo quadratino), Pulsante, **Lista**.
- `genitore = "chiave"`: sotto-voce rientrata, spenta se una voce sopra e' a 0. `accanto = true`: una Spunta senza aiuto
  va nella seconda colonna della Spunta prima (es. Wings | Auras).
- Liste (`PntLista::Testo` o `Oggetti`, `massimo` = elementi): riquadro di 6 righe (icona, nome, id, x rossa), campo +
  Add (Invio), Clear all con due clic, contatore n / max. Oggetti: si scrive l'id o il nome (esatto o unico,
  `oggetti_cerca`), si salva l'id. Il modulo legge con `pnt_lista("chiave")`. Reset this tab non tocca le liste.
- Dove si salva (`PntSalva`): PC (`[impostazioni]`), **Personaggio** (`[personaggio_<char_id>]` nello stesso ini, il
  char_id arriva con BENVENUTO dal protocollo 5) o Account. Titoletto del gruppo: "saved on your account" /
  "this character, this PC" (arancio finche' non e' caricato).
- Liste dell'account (protocollo 5): tabella `pnt_impostazioni_liste` (`sql-files/projectnt_impostazioni.sql`, come
  root), in memoria per account. CZ_IMP_LISTA_CHIEDI 13 (`<n>.B <chiave>.24B*n`) -> ZC_IMP_LISTA 18 (`<chiave>.24B
  <parte>.B <ultima>.B <n>.B <valore>.32B*n`, 50 per parte); CZ_IMP_LISTA_CAMBIA 14 (`<azione>.B` 1 aggiungi, 2 togli,
  3 svuota, `<chiave>.24B <valore>.32B`): il server rimanda sempre la lista intera, che vince su quella della DLL.
  Server: `lista(account_id, chiave)`, `in_lista(...)`; `al_cambio("chiave", f)` chiama f dopo ogni cambio di quella
  voce o lista (per rimandare subito l'aspetto ai vicini, ecc.).
- Voci di base nuove: Interface > "Choose the window size myself" (`scala_mia`) con la sotto-voce Window size
  (`scala_pct`, cursore 75-200%; la vecchia `scala` dell'ini non si usa piu'); Market > colori delle celle del negozio
  (`celle_verde`, `celle_rossa`: celle.cpp cambia solo il colore, la trasparenza resta quella di projectnt.ini).
- Scheda Test (una voce per tipo, anche Personaggio e Account con lista di oggetti): solo con `[impostazioni] prova = 1`
  in `projectnt_impostazioni.ini`.
- Tastiera: con un campo attivo (ricerca o lista) tutti i tasti vanno al campo; Esc svuota, poi toglie il fuoco; senza
  campo Esc chiude la finestra.

## Opzioni A: annunci (06/12/2026, branch `claude/opzioni-annunci-241535`)

- `voci_annunci.cpp` (avvio in dllmain.cpp dopo `impostazioni_avvio`): scheda Announcements, tutte voci dell'account,
  predefinito 0 = visibile. Hide these announcements: Rare drops (`ann_drop`), Refines (`ann_raffina`), Events
  (`ann_eventi`), Battlegrounds (`ann_bg`); Missions (`ann_missioni`); Achievements (`ann_achievement`).
- Il lavoro lo fa il server: `src/custom/projectnt_annunci.hpp`. Chi manda un annuncio apre una `Categoria` (RAII);
  `clif_send` (ALL_CLIENT, ALL_SAMEMAP, SELF) e `clif_send_sub` (AREA) chiedono `salta(sd)` e lo saltano per chi l'ha
  nascosto. Agganci: drop rari in mob.cpp/pc.cpp (rare_drop_announce) e `clif_broadcast_obtain_special_item`;
  raffinamenti in `clif_broadcast_refine_result`; announce/mapannounce/areaannounce degli script secondo il file
  dell'NPC (`categoria_npc`: npc/battleground/ = Battlegrounds, npc/events/, npc/custom/events/,
  npc/custom/projectnt/eventi/ = Events; un evento nuovo va in una di quelle cartelle o si aggiunge alla tabella).
  Chi e' dentro un battleground (`bg_id`) vede sempre gli annunci battleground.
- Missioni (quest 95000-96999 di `missioni.py`): con la voce accesa le missioni nascono inattive (quest_add) e quelle
  gia' prese cambiano stato al cambio della voce (`al_cambio`) e al login (`quest_pc_login`): il client mostra sullo schermo solo le quest attive,
  il server conta anche le inattive. (Prima prova: non mandare il conto a ogni uccisione fermava anche Alt+U.)
- Achievement: con la voce accesa, l'achievement completato si manda con la lista intera (ZC_ALL_ACH_LIST) invece
  di ZC_ACH_UPDATE, cosi' la finestra si aggiorna senza la finestrella dell'achievement completato.
- Limite: `intif_broadcast` manda l'annuncio agli altri map-server senza categoria (ne abbiamo uno solo).

## Project NT Settings, gruppo B: scheda Gameplay (06/12/2026, provata da Simone)

- DLL: `voci_gameplay.cpp` registra solo le voci (`voci_gameplay_avvio()` in dllmain.cpp dopo `impostazioni_avvio`);
  le usa il server, `src/custom/projectnt_gameplay.hpp`.
- Account: Chat messages > `mostra_exp`, `mostra_zeny`, `mostra_ritardo` ("skill not ready"), `mostra_drain` (furto
  di HP/SP come cura); Monsters > `ks` (Off / Only me / My party / My guild); Party > `fuori_bottino`.
  I primi tre e `ks` accendono i flag che rAthena ha gia' (`sd->state.showexp`, `showzeny`, `showdelay`, `noks`, gli
  stessi di @showexp, @showzeny, @noks): `projectnt::gameplay::applica` in `pc_reg_received` e con `al_cambio`. La
  configurazione del server resta il minimo (se `disp_experience` e' on, la voce spenta non lo nasconde).
  **KS:** la protezione di rAthena lavora solo con `ksprotection` > 0 (ms; 0 in conf/battle/monster.conf):
  `ksprotection: 5000` in `conf/import/battle_conf.txt`. Non vale su MVP, schiavi, PvP, GvG e mappe `allowks`.
  `mostra_drain`: in `battle_drain` (battle.cpp), `status_heal` con flag 3 come `show_hp_sp_drain`.
  `fuori_bottino`: in `party_share_loot` (party.cpp) il membro non e' fra i candidati (casuale e a turno); se nessuno
  puo' prenderlo, l'oggetto resta a chi l'ha raccolto.
- **Voci del personaggio sul server** (aggiunta alla base, `projectnt_impostazioni.hpp`): una chiave che comincia con
  `pg_` e' una voce Account per la DLL (stessi pacchetti CZ_IMP_CHIEDI/SALVA), ma il server la salva nella variabile
  del personaggio `PNTI_<chiave>` (senza #) con `impostazioni::salva` (in projectnt_dll.hpp al posto di
  `pc_setaccountreg`). La DLL richiede le voci dell'account a ogni BENVENUTO, quindi anche al cambio di personaggio.
  Limite: il titoletto del gruppo dice "saved on your account" (lo scrive impostazioni.cpp): il gruppo si chiama
  "Experience (this character only)". `leggi_account` non le legge (offline).
- Personaggio: `pg_blocco_exp` (Off / Base EXP / Job EXP / Both): in `pc_gainexp`, prima di tutto, toglie l'EXP che
  viene da un mostro (`src->type == BL_MOB`, anche quella divisa nel party); quest, script e comandi la danno sempre.
  Promemoria in chat al massimo ogni 10 minuti per personaggio.

## Project NT Settings, scheda Players (gruppo C, 06/12/2026, provata da Simone)

- Tutto sul server: `src/custom/projectnt_giocatori.hpp`. La DLL ha solo le voci (`voci_giocatori.cpp`, avviata in
  dllmain.cpp dopo `impostazioni_avvio`), tutte sull'account; chiavi e predefiniti uguali a `VOCI` del server.
- Voci: Hide other players' costumes (`gioc_costumi`) con sotto-voci Upper / Middle / Lower headgears (`gioc_alto`,
  `gioc_medio`, `gioc_basso`, tutte 1), Wings and capes (`gioc_ali`, 1), Auras and effects (`gioc_aure`, 1), Weapons
  (`gioc_armi`), Shields (`gioc_scudi`), Show them on my party members (`gioc_party`, 1); poi Show the real class
  sprites (`gioc_classe`), Hide other players' mounts (`gioc_cavalcature`), Hide special name fonts (`gioc_nomi`).
- Come: il server costruisce i pacchetti dell'aspetto una volta e li copia a ogni vicino (`clif_send_sub`) o a uno
  (`clif_send` SELF). `projectnt::giocatori::filtra(chi_guarda, copia, len)` e' chiamata sulla copia prima di
  WFIFOSET (2 righe in clif.cpp, "Project NT: opzioni Players"): per i tipi idle/spawn/walking, 0x01d7 (sprite),
  0x0229 (opzioni), 0x0a3b (effetti dei copricapi), stati EFST_ALL_RIDING (0x0983/0x0196/0x0984), 0x02ef (font) ricalcola
  i campi dall'equipaggiamento del giocatore guardato (come `pc_set_costume_view` saltando i costumi da nascondere);
  `false` = quel pacchetto non va a chi guarda. Tutti gli altri pacchetti escono al primo `switch`.
- Opzioni di chi guarda in memoria per account (`memoria()`), azzerate da `al_cambio` a ogni cambio; poi
  `clif_clearunit_single` + `clif_getareachar_unit` per ogni giocatore intorno (si rivedono subito).
- Classificazione (Simone, 06/12/2026): copricapi per posto (Costume_Head_Top/Mid/Low); un costume su piu' posti sparisce
  se almeno uno dei suoi posti e' spuntato. Ali = posto Costume_Garment; aure = "Aura" nel nome Aegis + tutti gli hat effect (0x0a3b). Il Pre-Renewal ha
  solo 6 costumi: la classificazione servira' quando metteremo i nostri.
- Classe vera: LOOK_BASE con `MARCA_ASPETTO` (o che `e_aspetto`) -> `classe_vera_vista`, val2 = 0; il drago verde
  aggiunto da `opzione_vista` si toglie. Cavalcature: via OPTION_RIDING/DRAGON/WUGRIDER, classe a piedi (anche
  RK2/RG2/DK2/IG2), niente EFST_ALL_RIDING.
- Non toccati: i cloni del mercato (sono NPC), il proprio personaggio, i travestiti (@disguise). Cambi di party: il
  party conta di nuovo quando il giocatore riappare (non si rimanda subito).

## Project NT Settings, scheda Loot (gruppo E, 06/12/2026)

- Prende il posto dello stato di @autoloot / @alootid / @autoloottype di rAthena (che si perdeva a ogni uscita): tutto
  salvato **per personaggio** sul server, vale anche senza la DLL (comandi). Server: `src/custom/projectnt_loot.hpp`;
  DLL: `voci_loot.cpp` (solo le voci, avviata in dllmain.cpp dopo `impostazioni_avvio`). Chiavi tutte `pg_`.
- Voci: Auto loot (`pg_loot`) con la sotto-voce Drop chance up to (`pg_loot_soglia`, centesimi di % come @autoloot:
  1 = 0.01%, 10000 = 100%, predefinito 100%); Always loot these types (`pg_loot_cura`, `_usabili`, `_etc`, `_armature`,
  `_armi`, `_carte`, `_munizioni`; Usable comprende anche delayconsume e cash, Etc le uova dei pet, Armor l'armatura dei
  pet e le shadow); liste di oggetti Always loot (`pg_loot_sempre`, max 50) e Never loot (`pg_loot_mai`, max 40).
- Regole in `mob_item_drop` (mob.cpp, una riga al posto di `drop_rate <= sd->state.autoloot || pc_isautolooting`):
  1. Never loot -> a terra; 2. Always loot; 3. tipo spuntato; 4. Auto loot acceso e probabilita' <= soglia.
  L'interruttore Auto loot vale solo per la soglia: tipi e Always loot funzionano anche da spento (come in rAthena).
  Non cambiano: troppo peso = a terra, divisione del party (anche `fuori_bottino`), idle_no_autoloot, homunculus.
  `sd->state.autoloot` / `autoloottype` seguono le voci (login in `pc_reg_received` e `al_cambio`) solo per lo script
  `has_autoloot`; lo script `autoloot()` non cambia piu' niente (nessun nostro NPC lo usa).
- Comandi (ACMD_DEF2 in atcommand.cpp -> `pnt_autoloot`, `pnt_alootid`, `pnt_autoloottype` in src/custom/atcommand.inc):
  cambiano le voci e rimandano alla DLL i valori (ZC_IMP_VALORI) o la lista (ZC_IMP_LISTA), cosi' la finestra aperta si
  aggiorna. `@autoloot` senza niente accende/spegne, `on`/`off`, un numero = soglia in % (0 = spento). `@alootid` senza
  il limite di 10. `@autoloottype` solo i 7 tipi della scheda (petegg/petarmor non piu' a parte). Gruppo 0 in
  `conf/import/groups.yml`: autoloot, alootid, autoloottype (tutti i giocatori).
- **Liste del personaggio** (aggiunta alla base, `projectnt_impostazioni.hpp`): come per le voci, una lista con la chiave
  `pg_` e' del personaggio. Stessa tabella `pnt_impostazioni_liste`: nella colonna `account_id` va il **char_id**
  (`proprietario(sd, chiave)`, usata dai pacchetti CZ_IMP_LISTA_CHIEDI/CAMBIA in projectnt_dll.hpp). Non si scontrano
  con le liste dell'account, che non hanno mai la chiave `pg_`. Limite: cancellando un personaggio le sue righe restano.
- impostazioni.cpp (piccole aggiunte alla base): `PntVoce::tacche` (il Cursore si ferma solo su quei valori, a distanze
  uguali: per la soglia 0.01, 0.02, ... 50, 75, 100%) e `PntVoce::decimali` (valore mostrato diviso 10^decimali);
  titoletto e bollino di una voce Account con chiave `pg_` dicono "this character" / "Character".
- Correzioni alla base (chieste da Simone dopo la prova): trascinando un cursore (Drop chance, Window size) la finestra
  non diventa piu' semitrasparente (`impostazioni_cursore()`, usata da `aggiorna_alfa` in interfaccia.cpp: trasparente
  solo se si sposta la finestra). Campo delle liste di oggetti con la **tendina dei suggerimenti** (`disegna_suggerimenti`,
  fino a 8: icona, nome, id; "added" se c'e' gia'): clic = aggiunge; frecce su/giu' + Invio = aggiunge la riga scelta.

## Scheda Loot, ricerca dei mostri (gruppo E2, 06/12/2026)

- Scheda Loot, gruppo "Monster drops" (fra i tipi e Always loot: `voci_loot_mostri_avvio` chiamata da voci_loot.cpp): si scrive il nome o l'id di un mostro, tendina con al massimo 8
  mostri (nome, livello, mappa dove spawna di piu' o "summoned"), poi la scheda: livello, HP, razza, elemento, taglia,
  MVP/Boss, mappa e i drop con icona, probabilita' vera (rate del server, come @mobinfo), cosa succede adesso con le
  regole del personaggio (Ground / Looted (always loot | type | drop chance) / Ground (never loot)) e i pulsanti
  **Loot** (Always loot) e **Ignore** (Never loot): si escludono, un secondo clic toglie. Premi MVP senza pulsanti.
  **Immagine del mostro** (statica): primo fotogramma del suo `.spr` (`data\sprite\<mostri>\<sprite>.spr`, letto dai
  GRF con `pnt_leggi_file`), decodificato una volta alla scelta e tenuto in memoria (max 64): costa come un'icona.
  Il server manda il nome dello sprite in coda a ZC_LOOT_DROP (`<sprite>.24B`: quello del View se e' un altro mostro,
  vuoto se ha l'aspetto di un personaggio). Animazione idle (file .act): non fatta.
- **Leggero:** nessun lavoro periodico. La DLL chiede 300 ms dopo l'ultimo tasto (almeno 2 lettere o un id); i drop una
  volta alla scelta. Il server accetta una domanda ogni 100 ms per personaggio e tipo; l'elenco dei mostri cercabili
  si rifa' al massimo una volta al minuto.
- Mostri cercabili: quelli con uno spawn (`mob_has_spawn`) piu' quelli che evocano (NPC_SUMMONSLAVE / SUMMONMONSTER).
  Fuori quest, eventi e prove senza spawn. Stesso nome e stessi drop = uno solo; drop diversi = tutti, con la mappa.
- Server: `src/custom/projectnt_loot_mostri.hpp` (non dipende da projectnt_dll.hpp, che lo include e manda la risposta).
  Pacchetti CZ_LOOT_CERCA 30 (`<testo>.24B`) -> ZC_LOOT_MOSTRI 30 (`<n>.B (<mob_id>.L <lv>.W <nome>.24B <mappa>.16B)*n`);
  CZ_LOOT_MOSTRO 31 (`<mob_id>.L`) -> ZC_LOOT_DROP 31 (vedi il commento dell'header). Numeri 30+ per non scontrarsi con
  le altre opzioni. `loot_mostri::categoria` e' l'unica tabella tipo di rAthena -> casella della scheda.
- DLL: `loot_mostri.cpp`. Base: nuovo tipo di voce **Pezzo** (`pezzo_disegna`, `pezzo_clic`, `pezzo_tasto`,
  `pezzo_fotogramma`, `pezzo_sopra` = disegnato per ultimo sopra a tutto, per le tendine che non devono allungare la
  pagina; `pnt_pezzo_area`, `pnt_pezzo_sopra`, `pnt_campo_testo`) per le voci disegnate dal modulo dentro la
  scheda; `pnt_lista_cambia(chiave, 1|2, valore)` per cambiare una lista da un modulo.

## Project NT Settings, gruppo G: scheda Ignore list (sezione Social, 06/12/2026)

- Tutto sul server: `src/custom/projectnt_social.hpp`. La DLL ha solo le voci (`voci_social.cpp`, avviata in dllmain.cpp
  dopo `impostazioni_avvio`), tutte sull'account; chiavi uguali a quelle del server.
- Voci: Character names (`ign_lista`, Lista di testo, max 50 nomi esatti: maiuscole e minuscole contano), Also hide
  their party and guild chat (`ign_party_gilda`), Block their requests (`ign_richieste`), Ignore all their characters
  (`ign_tutti`).
- Sussurri: in `clif_parse_WisMessage` dopo il controllo di `sd->ignore`, risposta ACKWHISPER_IGNORED (la frase
  ufficiale "non vuole ricevere i tuoi messaggi"); anche in `intif_parse_WisMessage` (altri map-server). Nome offline o
  sconosciuto: come prima. **GM:** come rAthena, un GM di livello di gruppo piu' alto passa SOLO per i sussurri; chat,
  party, gilda e richieste sono nascosti anche ai GM.
- Chat: `clif_parse_GlobalMessage` / `PartyMessage` / `GuildMessage` aprono un `Parla` (chi parla e tipo, RAII);
  `clif_send` chiede `salta(destinatario)` in `clif_send_sub` (AREA), CHAT (chat room), PARTY e GUILD. La chat del
  battleground non e' toccata. Chi parla vede sempre il proprio messaggio.
- Richieste (con `ign_richieste`): `trade_traderequest` (TRADE_ACK_CANCEL), `party_invite` (PARTY_REPLY_REJECTED),
  `guild_invite` (inviteack 1), `clif_parse_FriendsListAdd` (reqack 1): chi chiede vede il rifiuto normale, dopo tutti
  i controlli di rAthena.
- `ign_tutti`: gli account dei nomi in lista si leggono da `char` (confronto esatto in C++, MySQL ignora le maiuscole),
  in memoria per 5 minuti e rifatti a ogni cambio della lista o della voce (`al_cambio`). Mai nomi o numeri al giocatore.
  I propri personaggi non si ignorano mai.
- `/ex nome` e `/in nome` (CZ_SETTING_WHISPER_PC, lo stesso pacchetto del menu col tasto destro su un personaggio)
  aggiungono e tolgono il nome da `ign_lista` (`ex_nome`), rispondono al client con ZC_SETTING_WHISPER_PC (lista piena
  = 2) e rimandano la lista alla DLL. Nel menu "Block Chat (Toggle)" / "Unblock Chat (Toggle)" diventano "Ignore" /
  "Stop ignoring" (`CORREZIONI` in genera_traduzione.py, msgstringtable.txt, arriva con traduzione.grf).
  /exall e /inall (CZ_SETTING_WHISPER_STATE): spenti, solo un messaggio che porta a @settings. `sd->ignore` resta vuoto.
- Limiti: la tabella `pnt_impostazioni_liste` ha una chiave unica senza maiuscole, quindi "Bob" e "bob" non stanno
  insieme nella lista. Il massimo di 50 lo fa la DLL; il server considera solo i primi 50.

## Project NT Settings, Display > Weather & music (gruppo H, 06/12/2026, branch `claude/opzioni-meteo-70bd08`)

- DLL: `voci_meteo.cpp` (avvio `voci_meteo_avvio()` in dllmain.cpp dopo `impostazioni_avvio`; `canzoni_avvio()` dopo
  `oggetti_avvio`). Scheda **Display** (riga `{ "Display", "Display" }` in `SCHEDE`, prima di Players), gruppo
  "Weather & music", tutte voci dell'account. Server: `src/custom/projectnt_meteo.hpp`.
- **Weather** (`meteo`): Map weather / Off / Snow / Sakura / Leaves / Fog / Clouds (Fireworks tolto da Simone; il 7
  salvato vale come Map weather). In `clif_weather_check` (clif.cpp) decide `projectnt::meteo::meteo_mio`: il meteo e'
  un effetto ZC_NOTIFY_EFFECT2 sul proprio personaggio, mandato solo a lui. Si cambia **senza ricaricare la mappa**:
  ZC_REMOVE_EFFECT (0x0b0d, `clif_specialeffect_remove`) toglie gli effetti del meteo, poi si manda il nuovo.
  Prima prova con `clif_refresh` (come @refresh): il personaggio perdeva l'aspetto dello Stylist (colore rosa).
  Comandi @snow, @sakura, @clouds, @clouds2, @fog, @fireworks, @leaves, @clearweather tolti (atcommand.cpp, Simone):
  il meteo delle mappe lo danno solo i mapflag.
- **Ignore music from NPCs and events** (`musica_npc`): `playBGM` / `playBGMall` (script.cpp) passano da
  `projectnt::meteo::bgm_script`, che non manda la musica a chi ha la voce accesa. Se la si accende mentre suona una
  musica di uno script, il server rimanda la musica della mappa (ricaricare la mappa NON bastava: il client tiene la
  musica dell'NPC). Il server non sa la musica delle mappe: `tools/projectnt/bgm_mappe.py` legge
  `data\mp3nametable.txt` dal primo GRF di DATA.INI e scrive `db/import/projectnt_bgm.txt` (`mappa<TAB>musica`,
  solo locale; da rifare quando cambiano le mappe, poi riavviare il map-server).
- **Mute Bard and Dancer songs** (`muta_canzoni`): la musica (fino a 20 s) la suona il client quando riceve "skill
  usata" della canzone. La toglie la DLL a ogni riproduzione: CFile::Open (0x4f9010, la stessa di oggetti.cpp) tiene
  l'impronta (primi 128 byte) dei file delle canzoni quando il client li legge (una volta sola: poi il suono resta in
  memoria, CWaveRes vtable 0xd67f4c, Load 0xa08f60); `AIL_set_sample_file` / `AIL_set_3D_sample_file` di mss32.dll
  (agganciate nella tabella delle importazioni) con la voce accesa danno a Miles un WAV muto al posto della canzone.
  L'animazione resta e la voce si spegne quando si vuole. Prove scartate: Open che risponde "non trovato" (il client
  mostra "Wave :: Cannot find File"); azzerare i campioni dopo Open (muta fino alla chiusura del gioco). I file usati
  dal client 2022 sono in `wav\effect\` con il nome coreano della skill (EUC-KR, es. 흥얼거림 = Humming, 당신을 위한
  서비스 = Service for You): lista `CANZONI`.
  Il diario `projectnt_dll.log` scrive i primi 400 .wav diversi aperti ("suoni: ..."): serve per trovare i nomi.
  Whistle e Ugly Dance: nomi non trovati nei GRF (da cercare con il diario se si sentono ancora).
- Base (impostazioni.cpp): una Scelta con troppe pillole per la riga del titolo le mette **sotto il titolo, su piu'
  righe** (come radio button) invece di `< valore >`. pacchetti.cpp: al cambio di mappa si chiude anche Project NT
  Settings (restava sopra la schermata di caricamento).

### Jukebox (futuro, piano di Simone, non fatto)

- Uccidere N mostri di una mappa sblocca un achievement; l'achievement sblocca la canzone di quella mappa, che poi si
  puo' ascoltare ovunque.
- Un jukebox fa scegliere fra le canzoni sbloccate, magari ricordando quale canzone si vuole su ogni mappa.
- Come si incastra: la canzone di una mappa = `projectnt::meteo::musica_mappa(mappa)` (stessa tabella). Le canzoni
  sbloccate: una lista dell'account (`pnt_impostazioni_liste`, es. chiave `jukebox_sbloccate`), la scelta per mappa
  un'altra lista (`mappa=canzone`). Il jukebox manda la musica con `clif_playBGM` diretto (NON `bgm_script`), quindi
  "Ignore music from NPCs and events" non lo blocca; al caricamento della mappa (dove c'e'
  `projectnt::meteo::mappa_caricata`) si manda la canzone scelta per quella mappa. Ordine: scelta del jukebox >
  musica degli script (se non ignorata) > musica della mappa.

## Project NT Settings, scheda Monsters (gruppo J, 06/12/2026, provata da Simone)

- Voci nella DLL: `voci_mostri.cpp` (`voci_mostri_avvio()` in dllmain.cpp dopo `impostazioni_avvio`), scheda Monsters
  (sezione Display), tutte sull'account.
- **Show monster skill names** (`skill_mostri`, Scelta: All monsters / MVPs and mini bosses (1, predefinito) / MVPs
  only / None). Tutto sul server: `src/custom/projectnt_mostri.hpp`. `unit_skilluse_id2` / `unit_skilluse_pos2`
  (unit.cpp) chiamano `projectnt::mostri::annuncia` subito dopo `clif_skillcasting`: inizio del lancio per le skill con
  tempo di lancio, uso per le istantanee. Il nome (Description di skill_db, inglese) + "!" va in giallo con ZC_NPC_CHAT
  0x02C1 a ogni giocatore nell'area che lo vuole (`map_foreachinallarea` + `clif_send` SELF). Pacchetto normale: va
  bene anche senza DLL (predefinito acceso). Il client lo scrive sopra la testa e anche nella chat. Mini boss =
  `BOSSTYPE_MINIBOSS` (classe Boss senza MD_MVP).
- Skill mai annunciate: `SKILL_NASCOSTE` in cima a projectnt_mostri.hpp (faccine, NPC_TALK, movimenti, cambio
  bersaglio, evocazioni, trasformazioni, AL_TELEPORT). Un nome che non esiste in skill_db da' un warning all'avvio.
- **Hide homunculus skill names** (`homun_nascondi`, Spunta, solo DLL). Il client scrive da solo "Nome skill !!" sopra
  chi usa una skill: i pacchetti delle skill mandano a CGameMode::SendMsg (0x789f10, vtable 0xd3246c + 0x18,
  thiscall, ret 0x14) il messaggio 0x56 (skill, attore, livello, 0), due volte per uso (livello 0 e vero). Il caso
  (0x78a203) salta la scritta per alcune skill (0x28, 0x29, 0x33, 0x87, ...); per i mostri ([attore + 0xa0]) solo se il
  mostro lo chiede. La DLL sostituisce la voce della vtable: se l'attore e' un homunculus (6001-6016, 6048-6052) passa
  la skill 0x28 al posto della vera, il client fa il resto senza scritta. Classe: `0x74aea0` (thiscall);
  [attore + 0x2c4] (vtable + 0x34) vale 0 nel gioco, non usarlo. Testo " !!" a 0xd029a0, nome skill 0xa11480.
- Finestra (impostazioni.cpp): una Scelta le cui pillole non stanno a destra del titolo (60% della riga) ora le
  mette in fila sotto la voce (a capo se serve) invece di `< valore >` (richiesta di Simone).
- Niente mercenari in Project NT: nessuna voce per loro.

## Project NT Settings, scheda Monsters: Pets e Monster size (gruppo D, 07/12/2026, provata da Simone)

- Voci nella DLL: `voci_pet.cpp` (`voci_pet_avvio()` in dllmain.cpp dopo `voci_mostri_avvio`), stessa scheda Monsters
  (gruppi "Pets" e "Monster size"), tutte sull'account. Tutto il lavoro lo fa il server: `src/custom/projectnt_pet.hpp`.
- **Show pets** (`pet_vista`: All / Only mine / None), **Hide pet talk and emotions** (`pet_frasi`), **Pet size**
  (`pet_dim`: Normal / Small / Big), **Monster size** (`mostri_dim`: Normal / Small slaves / Big MVPs / Both).
- Come C (`projectnt_giocatori.hpp`): `projectnt::pet::filtra` lavora sulla copia del pacchetto di chi guarda in
  `clif_send_sub` e `clif_send` SELF (clif.cpp, righe "Project NT: Monsters & pets", subito dopo il filtro di C).
  Pet nascosto: si scartano idle/spawn/walking (il client non lo crea), ZC_EMOTION 0x00C0, ZC_PET_ACT 0x01AA (frasi e
  faccine dei pet), ZC_CHANGESTATE_PET 0x01A4, ZC_STOPMOVE 0x0088, ZC_NOTIFY_EFFECT2/3 0x01F3/0x0284 con il suo id. Del
  proprio pet nascosto ("None") arrivano lo stesso i 0x01A4 di init, intimita' e fame (finestra del pet).
- **Dimensione per un solo giocatore: si puo'.** Il client non ha un campo della dimensione: piccolo e grande sono gli
  effetti EF_BABYBODY2 / EF_GIANTBODY2 (ZC_NOTIFY_EFFECT2 0x01F3, gli stessi di @size e dei mostri `special_state.size`),
  che rAthena manda dopo ogni comparsa o passo. `filtra` segna l'effetto quando passa idle/spawn/walking di un pet, di
  uno schiavo (master_id = un mostro) o di un MVP, e `projectnt::pet::dopo` (dopo il WFIFOSET) lo manda solo a chi
  guarda. Un mostro gia' piccolo o grande sul server resta com'e'. Per tornare normale il client deve dimenticare
  l'unita': al cambio di una voce `cambiata` fa `clif_clearunit_single` + `clif_getareachar_unit` su pet o mostri vicini.

## Project NT Settings, scheda Beams (gruppo F, 07/12/2026, branch `claude/opzioni-beam-9fbfc5`, provata da Simone)

- Tutto il lavoro sul server: `src/custom/projectnt_beam.hpp`. DLL: `voci_beam.cpp` (`voci_beam_avvio()` in dllmain.cpp
  dopo `impostazioni_avvio`), scheda Beams (sezione Loot, gia' in `SCHEDE`), voci dell'account; chiavi e predefiniti
  uguali nei due file. Vale anche per chi non ha la DLL (con i predefiniti).
- Il beam esiste solo nel pacchetto della caduta 0x0ADD (`<mostra>.B <colore>.W`, colore = effetto - 1), che rAthena
  manda per i drop dei mostri (non per i drop dei giocatori ne' per quello che un mostro aveva raccolto). Un oggetto
  che entra nella vista dopo arriva con 0x009D, senza beam (come in rAthena). Colori del client 2022 (`COLORI`):
  0 Off, 1 Blue, 2 Yellow, 3 Purple, 4 Green, 5 Red (bianco e arancio non esistono piu').
- Per chi guarda: `clif_dropflooritem` apre `beam::Invio` (RAII) intorno a `clif_send` AREA; `clif_send_sub` chiama
  `beam::filtra(chi_guarda, copia, len)` dopo `giocatori::filtra` e cambia `showdropeffect`/`dropeffectmode` della copia.
  La probabilita' del drop: campo `pnt_rate` in `s_item_drop` (mob.hpp), scritto in `mob_item_drop` (probabilita' vera,
  dopo rate e Angry, centesimi di %) e passato con `beam::Drop` (RAII) intorno a `map_addflooritem` in
  `mob_process_drop_list`. `caduti()`: id dell'oggetto a terra -> nameid, probabilita', beam possibile (ripulita
  quando supera 4096 righe).
- Voci: Show drop beams (`beam_on`, 1; spento = nessun beam, nemmeno quelli dell'item_db); Beams by type, Scelte di
  colore: Rare drops (`beam_rari`, Off) con Drop chance up to (`beam_rari_soglia`, 10 = 0.10% come
  `rare_drop_announce`, cursore 0.01-5%), Event coins (`beam_monete`, Yellow), Costumes (`beam_costumi`, Off), Cards
  (`beam_carte`, Red), Weapons (`beam_armi`, Purple), Armor (`beam_armature`, Purple). I predefiniti rifanno
  `tools/projectnt/beam_drop.py` (db/import/item_db_beam.yml resta, ma per questi tipi non cambia piu' niente).
  Monete degli eventi: `monete_evento()` in projectnt_beam.hpp, vuota (non ne abbiamo ancora).
- Ordine: beam_on, lista personale, Rare drops, monete, costumi (Armor con un posto Costume_*), carte, armi, armature,
  poi l'effetto dell'item_db (frammenti gialli, effetti del client).
- **My items** (voce Pezzo `beam_mia`, riordinata dopo la prima prova di Simone): campo con la tendina dei
  suggerimenti (`oggetti_cerca`, Invio o clic) + Add e il contatore a destra; riga "New items get:" col colore dei
  nuovi (cambia solo da li', non dai colori della tabella); tabella con intestazione Item | ID | Beam colour e colonne fisse: icona, nome, id, "Off" +
  5 quadratini + nome del colore scelto (nel suo colore), x; Clear all sotto la tabella (due clic). Off = quell'oggetto non ha mai il beam. Salvata nella tabella `pnt_impostazioni_liste`, chiave
  `beam_lista`, valori `<id>:<colore>`. Pacchetti nostri (una Lista normale non ha un colore per elemento):
  CZ_BEAM 40 (`<azione>.B <nameid>.L <colore>.B`: 0 lista, 1 metti o ricolora (stessa riga, UPDATE), 2 togli,
  3 svuota) -> ZC_BEAM 40 (`<n>.B (<nameid>.L <colore>.B) * n`, sempre la lista intera, vince su quella della DLL).
  La DLL la richiede (ogni 2 s, a finestra aperta) finche' non arriva; a ogni BENVENUTO si richiede (`beam_benvenuto`).
- Dopo un cambio (voce con `al_cambio`, o la lista) il server rimanda a quel giocatore gli oggetti a terra intorno
  caduti da un mostro, in due tempi: 20 ms dopo il primo cambio 0x00A1 (`togli_timer`), 150 ms dopo 0x0ADD solo
  a lui (`rimanda_timer`; `solo_per()` fa saltare gli altri in `filtra`) per quelli ancora a terra e vicini. Rifanno
  l'animazione della caduta. **Prima prova (07/12/2026):** con 0x00A1 e 0x0ADD subito uno dopo l'altro il client
  lasciava a terra il beam vecchio (e uno in piu' a ogni cambio): probabilmente cancella l'oggetto dopo e il beam del
  nuovo prende il suo posto. Con 1 s e 250 ms funziona (provato da Simone); accorciato a 150 ms perche' sembrava un despawn.
- **Oggetti mangiati dai mostri** (Poring...): rAthena li rifa' cadere senza beam (`canShowEffect` falso). Simone li
  vuole col beam: `beam::Drop(rate, raccolto)` in `mob_process_drop_list` li segna, `filtra` applica lista personale e
  tipi (non Rare drops: la probabilita' non si sa) o l'effetto dell'item_db. Anche il rimando li comprende.

## Project NT Settings, scheda Effects (gruppo I, 07/12/2026, branch `claude/opzioni-buff-ada02d`)

Prima versione (caselle per una ventina di buff) provata da Simone: funzionava. Rifatta lo stesso giorno col
prototipo A scelto da Simone: ricerca fra tutte le skill dei giocatori e tabella con l'opacita'.

- Voci nella DLL: `voci_buff.cpp` (`voci_buff_avvio()` in dllmain.cpp dopo `voci_mostri_avvio`), scheda Effects
  (sezione Display), tutte sull'account. Il lavoro vero lo fa il server: `src/custom/projectnt_buff.hpp` (filtro
  nella copia di chi guarda, come la scheda Players: due righe in clif.cpp dopo `projectnt::giocatori::filtra`, in
  `clif_send_sub` e in `clif_send` SELF).
- **Skill animations**: "On my character" (`anim_su_me`, 1: skill che lancio io o che arrivano su di me) e "On others"
  (`anim_su_altri`, 1: tutte le altre, anche dei mostri). Sotto, Pezzo "Find a skill": campo (nome, nome aegis o id),
  tendina con icona, nome e id (max 8; prima i nomi che cominciano col testo), un clic aggiunge la skill a 0%. Tabella
  in ordine di nome: icona, nome, id, slider dell'opacita' (0-100 a passi di 10; 0 = "Hidden" in rosso), x; Clear all
  e "n / 100". La tabella e' la lista dell'account `anim_skill` con elementi `<id>:<opacita'>`; cambiare l'opacita' =
  togli + aggiungi (al rilascio dello slider, una volta). La lista e' una voce Lista **nascosta**: scheda "" (unica
  riga cambiata in impostazioni.cpp: `scheda_visibile("")` = false), disegnata dal Pezzo.
- Slider dentro un Pezzo: 11 zone cliccabili affiancate (una per passo). Mentre si trascina `pezzo_fotogramma`
  ridisegna a ogni fotogramma e controlla il rilascio con `GetAsyncKeyState(VK_LBUTTON)` (una chiamata, non un
  aggancio); il passo sotto il mouse lo sceglie `disegna()`, perche' **`pnt_pezzo_sopra` risponde solo durante il
  disegno del Pezzo** (prima versione: chiamata in fotogramma, sempre false, lo slider si poteva solo cliccare).
  Durante il trascinamento le zone dello slider coprono tutta la finestra (il mouse puo' uscire dalla riga).
- Skill cercabili: `tools/projectnt/dll/skill_elenco.inc`, generato da `tools/projectnt/skill_animazioni.py`
  (skill_tree pre-re + import, senza le passive = senza TargetType): 383 skill. Nome = SkillName di skillinfolist.lub
  del client (primo GRF di DATA.INI che lo contiene, il nostro projectnt.grf), cioe' quello della finestra delle skill:
  169 su 383 erano diversi da rAthena (es. CR_PROVIDENCE "Providence" e non "Resistant Souls"). Il nome di rAthena
  resta come sinonimo per la ricerca. BA_FROSTJOKER non c'e' nel client: nome di rAthena. Da
  rifare quando cambiano le skill dei giocatori. Icone: `data\texture\<interfaccia utente>\item\<aegis minuscolo>.bmp`
  (verificato nei GRF: 461 su 466 skill dell'albero; mancano BA_FROSTJOKER e gli spiriti SL_DEATHKNIGHT,
  SL_COLLECTOR, SL_NINJA, SL_GUNNER), lette con `pnt_pezzo_ui("^item\<aegis>")` la prima volta, poi in memoria.
- Server, skill a 0%: ZC_USE_SKILL (buff, cure) e ZC_NOTIFY_GROUNDSKILL (effetto a terra) non si mandano;
  ZC_NOTIFY_SKILL / ZC_NOTIFY_SKILL_POSITION (danni, es. Asura Strike) si mandano con la skill MC_IDENTIFY (40) al
  posto di quella vera: niente animazione ne' scritta "Nome !!" sopra la testa (la 0x28 e' fra quelle senza scritta,
  vedi gruppo J), restano il colpo e i numeri. Restano il cerchio del lancio e le unita' a terra (Storm Gust,
  trappole: servono per giocare). Fra 10% e 90% il server manda tutto: la trasparenza la fa la DLL (sotto).
- Costo: per ogni pacchetto un confronto del tipo; opzioni in memoria per account (lista letta dal database una
  volta), ricalcolate a ogni cambio. Nella DLL la ricerca e' locale e il lavoro a ogni fotogramma c'e' solo mentre si
  trascina uno slider.
- **Day and night** > "Hide the night" (`notte_spenta`, 0). Verificato: questo rAthena non ha `night_darkness_level`
  (era di eAthena); la notte e' lo stato EFST_SKE mandato al giocatore (`pc_daynight_timer_sub` in pc.cpp, LoadEndAck
  in clif.cpp) e il client lo disegna come schermo scuro. Basta il server: con la voce accesa EFST_SKE non arriva
  (SC_SKE della skill SL_SKE non ha icona). A notte in corso il cambio vale subito. Provato da Simone (`@night`).
  Da noi la notte automatica e' spenta (`night_duration: 0`). Un buio regolabile servirebbe la DLL: non fatto.

### Opacita' parziale delle skill (DLL, `effetti_opacita.cpp`, 07/12/2026) - sperimentale, da provare

Indirizzi dell'eseguibile 2022-04-06 (trovati con capstone, RTTI per le vtable):
- `0x7a0570` PollNetworkStatus: pacchetto nel buffer globale `0x1121a10`, switch `id-0x73` sulla tabella `0x7aab40`.
  Handler: 0x9cb -> `0x8068e0(SKID, level, src, target, result)` (thiscall CGameMode), 0x1de -> `0x801150(pkt)`,
  0x115 -> `0x7a5fe2`, 0x117 -> `0x7a5c13`. `[0x113520c]` = il mio AID.
- `0x65c580` CWorld::GetActor(gid) (thiscall, ecx = `[gamemode+0xcc]`): lista a `+0x10`, **GID dell'attore a `+0x110`**.
  `[world+0x2c]` = il mio personaggio.
- `0x74bf80` CGameActor::LaunchEffect(id, 4 dword) thiscall, ret 0x14, ecx = attore, restituisce il CRagEffect
  (`new 0x11ca0` + ctor `0x6d7b70`; id 0x345 = CRollingCutterRagEffect). 704 chiamate.
- CRagEffect vtable `0xd2a7f8`: [0] `0x6d8090` distruttore (flag, ret 4), [3] `0x703120` Render (ret 4: solo gli
  strati .str, ognuno con `0x7031c0` -> AddRP). Lista dei pezzi a `+0x1a4`.
- CEffectPrim vtable `0xd2a590`: [3] `0x6addc0` Render (ret 4, tipo a `+0x1d0`, 0xad casi). Creato da
  `0x6ea870` (CRagEffect::LaunchEffectPrim); `0x68e350` mette **il CRagEffect padre a `+0x140`**. Disegna i
  triangoli con `0x4e6440` (AddRP di una faccia) -> `0x4e60c0`.
- `0x4e60c0` CRenderer::AddRP(rp, flag) thiscall ret 8: mette in coda il puntatore (non copia): rp+0 vertici (0x20
  byte: xyz, oow, **colore a +0x10**, specular a +0x14, uv), rp+4 quanti, rp+8 texture, rp+0x18 / +0x1c blend
  origine / destinazione (D3DBLEND). 54 chiamate: tutto quello che si disegna in 3D passa di qui.
- `0x4e81c0` CRenderer::DrawScene (thiscall, bool): `0x4e9b80` disegna le code, `0x4e7600` le svuota.
- Effetti "speciali" (classi CEffect, vtable `0xd4ea34`: CHealEffect, CStormGustEffect, CEZ2STREffect... ~100 classi)
  sono un altro sistema: **non coperti**.

Come funziona: i pacchetti delle skill (0x9cb, 0x1de, 0x115, 0x117; 0x7fb/0xb1a = inizio del lancio, sempre 100)
finiscono in un anello di 64 eventi {src, bersaglio, ora, opacita'} (opacita' della tabella, 100 se la skill non
c'e'). LaunchEffect: se l'attore (GID) e' src o bersaglio dell'evento piu' recente negli ultimi 2,5 s, il nuovo
CRagEffect prende quell'opacita' (mappa effetto -> opacita', tolto dal distruttore). "My character" / "Others" li
decide l'attore dell'effetto (io o un altro), non chi lancia: prima versione col criterio del server (chi lancia o
riceve) e Simone vedeva Blessing / Angelus lanciati da lui trasparenti anche sugli altri. I due Render mettono
l'opacita' del loro effetto in un globale; AddRP, se < 100, scala il colore dei vertici e salva i valori originali:
RGB se l'origine e' ONE, alfa se non e' ONE + ONE (prima versione: con ONE solo l'RGB, ma con ONE + INVSRCALPHA il
fondo restava coperto e il pezzo diventava **nero**: campana di Angelus, Providence). Ogni coppia di blend vista negli
effetti marcati va una volta nel log ("opacita': blend o/d"); dopo DrawScene si
rimettono (cosi' gli effetti che non ricalcolano i colori non sbiadiscono a ogni fotogramma). Costo: un confronto per
AddRP fuori dagli effetti marcati; una ricerca nella mappa per Render solo se la mappa non e' vuota.
Limiti noti: un altro effetto dello stesso personaggio entro 2,5 s (senza un'altra skill in mezzo) prende la stessa
opacita'; gli effetti speciali (CEffect) e le unita' a terra restano interi. Agganci in `opacita_avvio()` (chiamata
da `voci_buff_avvio`), il pacchetto arriva da `pacchetti.cpp` (una riga dopo `conferma_visto`). Se un aggancio non
trova i byte attesi la funzione si spegne (log: "opacita' delle skill: ...").

### Blend reale delle code di CRenderer (07/12/2026, dopo la prova di Simone)

Il blend NON e' sempre quello dei campi rp+0x18/+0x1c: AddRP mette il gruppo in una coda secondo i flag (secondo
argomento) e `0x4e9b80` disegna ogni coda con il suo blend. Log della prova: campi "2/1" nella campana di Angelus e
valori senza senso (-1/0, float) in Pneuma = gruppi di code a blend fisso.
- Flag: senza 1 -> code opache (+0xac se 0x800, +0xb8 se 0x1000, +0xf4 se 0x20, se no +0xa0). Con 1|4: +0x184 se 8,
  +0x1b4 se 0x200, se no +0x160. Con 1|2 senza 4: +0x118 se 0x100, +0x130 se 0x200, se no +0x124. Con 1 senza 2/4:
  0x10 -> +0x19c, 0x100 -> +0xc4, 0x200 -> +0x190 (con 8) / +0xdc, 0x20 -> +0x100, byte rp+0x14 == 1 -> +0x10c / +0xd0.
- Blend in DrawScene: +0x184 e +0x160 = **del gruppo** (rp+0x18/+0x1c); +0x118 e +0x124 = ONE/ONE; +0x190, +0xc4 =
  SRCALPHA/INVSRCALPHA; +0xb8 = ONE/SRCALPHA; le prime (+0x13c, +0x16c) senza alpha blend.
- Le .str (`0x7031c0`) passano flag 5 (coda +0x160) con il blend dello strato; la campana di Angelus e' ONE/ZERO
  (opaca con alpha test): per lei si cambia il blend in SRCALPHA/INVSRCALPHA (rimesso dopo DrawScene) e si scala
  l'alfa. Regole in `scala()` di effetti_opacita.cpp; nel log "opacita': flag ... blend ... -> ..." una riga per caso.

### Ground skills (aree a terra, 07/12/2026) - sperimentale

Sezione a parte nella scheda Effects (scelta di Simone): "Placed by me" (`terra_mie`, 1) / "Placed by others"
(`terra_altri`, 1), ricerca fra le 46 skill a terra dei giocatori (`skill_terra.inc`, stesso script: blocco `Unit:` di
skill_db, numero UNT_* da src/map/skill.hpp; **escluse le trappole** `IsTrap`, le unita' Dummyskill e le aure di
gilda), lista dell'account `anim_terra` (max 50), slider **da 10%** (un'area a terra non si nasconde mai: serve per
giocare). Solo DLL. `voci_buff.cpp` ora ha una struttura `Tabella` usata da tutte e due le sezioni (le funzioni dei
Pezzi sono template per tabella).
- Client: ZC_SKILL_ENTRY5 0x9ca (`len.W id.L creatore.L x.W y.W unita'.L range.B visible.B lv.B`) -> handler
  `0x7d3590`: `CWorld 0x65c6a0(id)` (lista a +0x20, id a +0x3f8) o `new 0x420` + ctor `0x89ab80` = **CSkill** (vtable
  `0xd3df50`, creatore a +0x3f0, id a +0x3f8); poi SendMsg 0x2d che fa partire l'effetto con LaunchEffect(ecx = CSkill).
- DLL: 0x9ca -> mappa id -> {creatore, skill} (`pnt_skill_di_unita`), 0x120 (ZC_SKILL_DISAPPEAR) la toglie, cambio di
  mappa la svuota. In LaunchEffect, se ecx ha la vtable di CSkill: opacita' della lista `anim_terra` (min 10) secondo
  chi l'ha creata.
- `/mineffect` (effetti .str ridotti, file "...mineffect...") passa dallo stesso disegno: funziona anche li'.
  `/effect` spento non crea gli effetti: niente da fare. Nessuna interferenza.
- (Prima versione: non coprivano gli effetti "speciali" CEffect, es. CStormGustEffect; vedi sotto.)

### Regole generali per tutte le skill (07/12/2026, dopo la 2a prova: Pneuma, Storm Gust, LoV, Meteor)

Le skill del client si disegnano in 4 modi; ora la DLL li copre tutti (`effetti_opacita.cpp`):
1. **CRagEffect** da LaunchEffect (buff, aure, colpi): gia' coperto (Render 0x703120 / Prim Render 0x6addc0).
2. **Figli** creati mentre un effetto si aggiorna o si disegna (es. le meteore, i colpi di LoV): agganciati anche
   CRagEffect::OnProcess 0x6f85c0 e CSkill::Render 0x8a0490; durante questi `Dentro` mette `g_contesto` = opacita'
   dell'effetto padre e `marca()` la eredita per quelli nuovi.
3. **CEffect** "speciali" (CStormGustEffect & co.): `CEffectMgr::Create` 0x96aca0 (ecx = [0x115c6c0], 9 arg, ret 0x24;
   arg1 = GID del proprietario, 0 se figlio di un altro effetto -> contesto). Le 111 vtable CEffect si trovano in .rdata
   con [0]=0x941a60 e [2]=0x9926c0; la DLL ne cambia gli slot 3 e 4 (disegno/aggiornamento, `ret` senza argomenti) e 24
   (distruttore, `ret 4`), con l'originale in `g_cefx[vtable]`. Log: "opacita': N classi CEffect agganciate".
4. **CSkill** che si disegna da sola: Pneuma (unita' 0x85) non e' nello switch di CSkill::OnProcess 0x89d980, quindi
   non passa da LaunchEffect: per questo serve CSkill::Render (ret 4).
- Unita' Dummyskill (Storm Gust, LoV, Meteor...) non sono in `anim_terra`: valgono gli eventi del loro creatore
  (`op_per(0, creatore)`), cioe' la tabella Skill animations.
- "Mio" (`e_mio`): su un giocatore (GID < 100000000) conta dove sta l'effetto (su di me = mio); su mostri/NPC/terra
  conta chi l'ha lanciato (io = mio). I testi di "On my character"/"On others" lo dicono.
- Le trappole (IsTrap) non cambiano mai: `op_unita` da' 255 per le unita' fuori elenco.
- Lista di prova completa per tipo (A su di se', B su un altro, C attacco, D a terra senza area, E area a terra):
  `tools/projectnt/client/test_opacita.md` (383 skill, generata dagli .inc).
- **3a prova (07/12/2026): A, B, C ok; D (Storm Gust...) e Pneuma no.** Cause trovate nell'eseguibile:
  - Pneuma: nel SendMsg 0x2d di CSkill (0x8a18f0, switch per unita' 0x8a36b0/0x8a35e4) l'unita' 0x85 fa
    `CEffectMgr::Create(GID = [CSkill+0x110] = id dell'unita', tipo 0x8d)`: il "GID" e' l'unita', non un personaggio.
    Ora `op_gid()`: se il GID e' un'unita' vista in 0x9ca vale la regola delle aree (o del creatore).
  - D: il gestore di ZC_NOTIFY_GROUNDSKILL 0x117 (0x7ffb80, thiscall(pacchetto), ret 4; tabella dei gestori
    0x7aab40 di 0x7a0570, indice = id - 0x73) crea l'animazione grande senza padrone (Create con GID 0 o per
    posizione, 0x761af0 / 0xa13d80). Ora agganciato: mentre lavora g_contesto = opacita' della skill (SKID a +2,
    chi la lancia a +4). Lo stesso per 0x9ca (0x7d3590) con la regola dell'unita'.
  - CRagEffect si crea solo da LaunchEffect (il costruttore 0x6d7b70 lo chiama solo 0x512be0 <- 0x74bf80).
- **4a prova: tutto ok tranne Pneuma.** Pneuma (unita' 0x85) fa `CEffectMgr::Create(tipo 0x8d)`; la fabbrica
  (mappa tipo -> creatore, registrata in 0x96dXXX con 0x97f970; 0x8d -> creatore 0x9612c0 -> 0x995180) crea un
  **CEZ2STREffect** (vtable 0xd4ec6c), che ha [0] = 0x9a87d0 invece di 0x941a60: non era fra le 111 classi. Ora le
  vtable si riconoscono con [2] = 0x9926c0 e [0] = 0x941a60 o 0x9a87d0 (112 classi; metodi 3/4 `ret`, 24 `ret 4`).

### Controllo di tutte le skill (07/12/2026, dopo che Pneuma funziona)

Come il client crea e disegna gli effetti delle skill, e cosa fa la DLL per ognuno (`effetti_opacita.cpp`):
- **CRagEffect** nasce solo da LaunchEffect (costruttore 0x6d7b70 <- 0x512be0 <- 0x74bf80): marcato dal personaggio.
- **CEffect** (112 classi) nasce solo dalla fabbrica di CEffectMgr::Create (mappa tipo -> creatore); i pochi creati
  direttamente sono figli tenuti e disegnati dal padre (CGlassWall -> CEZ2STREffect a +0xd4; CCylinderEffect dal suo
  metodo 3). Regola: un oggetto senza opacita' sua disegnato dentro un altro segue quello di fuori (`eredita()`), e
  i figli creati mentre il padre nasce (metodo 1, dentro Create) prendono la sua (`Contesto` in `mio_crea`).
- **Effetti senza padrone** (Create con GID 0: 105 punti nell'eseguibile), raggruppati per funzione:
  - gestore 0x117 (10) e le "skill effect" per skill a 0xa1xxxx (vtable 0xd68xxx-0xd6axxx, chiamate da 0xa13d80
    nel gestore 0x117): contesto del pacchetto;
  - gestore 0x1de 0x801150 (2) e 0x9cb 0x8068e0 (15): ora agganciati, contesto della skill (chi la lancia, su chi);
  - CGameActor::SendMsg 0x751c70 e le funzioni che chiama (0x765b90: 20, 0x767340/0x884650: 4, 0x88aba0: 1):
    contesto = skill recenti del personaggio;
  - CSkill SendMsg 0x8a18f0 / OnProcess 0x89d980 (vtable 0xd3df50, metodi 2 e 1): contesto dell'area;
  - CDummyEffectLauncher (vtable 0xd32490; creato da 0x779bc0 nel gestore 0x117 e in 0x765b90, che gli manda
    subito il messaggio 0xe; poi lancia effetti dal suo SendMsg 0x8a0a70): prende il contesto quando nasce
    (`g_lanciatori`), lo rimette ogni volta che lavora, esce dalla tabella col distruttore (metodo 0, ret 4);
  - non toccati: 0x7eb5f0 (cerchio del lancio, 0x7fb/0xb1a: resta normale apposta), 0x7ff460 (0x1f3, effetti
    speciali del server, non skill), CMsgEffect, UIRenderTargetWnd, CRollingCutterRagEffect (3a classe), 0x5096e0,
    0x65d6b0.
- **Aure dagli stati** (pacchetti 0x983 / 0x43f / 0x196): provato e poi tolto per scelta di Simone: un'aura gia'
  attiva resta sempre intera, perche' dice che buff ha addosso un personaggio. Conta solo il momento del lancio.
- **Ice Wall**: CGlassWall si fa un figlio CEZ2STREffect (il cristallo centrale) col costruttore 0x995180 (thiscall,
  ret), non da Create: agganciato, il figlio nato cosi' prende g_contesto (il padre al lavoro).
- **Trappole**: `unita_trappole.inc` (12 unita' IsTrap): sempre normali, anche quando la regola del creatore le
  avrebbe prese dalla tabella Skill animations.
- **Informazioni di gioco** (sempre intere): CWarningPlaneEffect, CCellRangeEffect, CSquareRangeEffect,
  CItemDropEffect, CRandomOptEffect, aure di livello 99/150. I numeri dei danni (CNumEffect) e le scritte
  (CMsgEffect) non sono CEffect: non vengono mai toccati.

### Niente finestra di tempo (07/12/2026, scelta di Simone)
- Bug confermato: con la finestra di 2,5 s una pozione bevuta subito dopo Increase AGI (al 10%) usciva al 10%.
  Ora una skill vale **solo mentre il client lavora il suo pacchetto**: `g_pacchetto` (l'ultimo, scritto da
  opacita_pacchetto prima del gestore) e `g_nel_pacchetto` (vero dentro i gestori agganciati 0x117, 0x115 = 0x803570,
  0x1de, 0x9cb). Gli effetti che il lavoro si porta dietro restano coperti senza tempo: aree a terra (unita'),
  lanciatori (opacita' presa alla nascita), figli (g_contesto), unita' invisibili (`g_terra_di`: l'ultima skill a
  terra 0x117 di chi le crea).
- Ice Wall: i cristalli che spariscono subito sono l'animazione del lancio (0x117), che segue Skill animations. Se la
  skill non e' li' ma e' in Ground skills, ora il lancio segue Ground skills (`op_lancio`).
- Da provare: colpi che il client fa partire in ritardo (fuori dal gestore), per es. le hit di Storm Gust o di
  Jupitel Thunder: se restano piene, servira' seguire la coda dei messaggi dei personaggi.

## Project NT Settings, scheda Chat (gruppo K, 08/12/2026, provata da Simone)

Tutto in `tools/projectnt/dll/chat.cpp`, voci della scheda Chat salvate per PC. Finestra UINewChatWnd (vtable
0xd22cd0): `[+0x14]/[+0x18]` larghezza/altezza, `[+0x1c]/[+0x20]` x/y, `[+0x24]` superficie, `[+0x30]` righe,
`[+0x50]` lista dei figli (coordinate dei figli gia' relative alla chat), `[+0x9c]` campo dove si scrive (vtable
0xd169e0, `[+0x88]` caratteri al massimo, 70 in Gravity), `[+0xa0]` campo del nome del sussurro, `[+0xd4]..[+0xd8]`
riquadri dei messaggi (UIChatHisBox, vtable 0xd1a8a4, uno per scheda), `[+0xe8]` x del lucchetto (larghezza - 20,
calcolata solo alla creazione a 0x5c5cb7), `[+0xec]` x della X di /bm, `[+0xfc]/[+0x104]` altezze sopra/sotto.

- **Larghezza** (`chat_larghezza`, 400-1400): aggancio di SetLines 0x5ddb60 (thiscall (righe), ret 4: altezza =
  `[+0x104]` + 16 * (righe + 3) + `[+0xfc]`, poi Resize vtable +4 e pulsanti a destra a x fisse: immediati 0x24a/0x23c
  a 0x5c67cf, 0x5c67d9, 0x5d40da, 0x5d40f7, 0x5ddd33, 0x5ddd3a, 0x5dde41, 0x5dde48, riscritti dalla DLL). Prima
  dell'originale si scrivono `[+0x14]` e `[+0xe8]` (non se il gestore delle finestre ha la chat, 0x62f140). Campo
  dove si scrive allargato (460 + (W - 600)) e 90 caratteri invece di 70. Barra in basso: `dialog_bg.bmp` (600 x 24)
  ridisegnata allungando la colonna 300 (dentro il campo), Blit della superficie (vtable +0x10).
  **`[superficie + 0x28]` (magenta trasparente) va rimesso com'era dopo la Blit**: lasciato a 1 la chat e' tutta
  magenta.
- **Bordo destro**: maniglia del client (vtable 0xd17bd4, new 0xb0 -> 0x522510, direzione 1 con 0x5391f0, colori
  0x535660, AddChild 0xa8d1e0); trascinandola manda alla chat SendMsg (vtable +0x88) (maniglia, 0xe, direzione, w, h).
  Anche la maniglia in alto (direzione 2) va allungata a w - 26. Le coordinate del mouse della DLL (`g_mx`) non sono
  quelle dell'interfaccia del client: per i bordi si usano le maniglie del client.
- **Altezza massima** (`chat_righe_max`, 15-50): tetto a 15 in SetLines (0x5ddb9f, byte 0x5ddba6) e nel
  trascinamento (0x5d927c).
- **A capo**: i messaggi arrivano spezzati ogni 94 caratteri **agli spazi** (0xa84aa0 a 0x5d816b, cdecl (testo,
  righe, 0x5e)), poi il riquadro li manda a capo **per lettere** (AddWrapped 0x546070 -> 0xa93c00 con la larghezza
  `[+0x14]` - 16, poi AddItem 0x546440 = vtable +0xd0); il client rispezza solo ricreando i riquadri (cambio di
  scheda). La DLL: niente taglio a 94 (512), a capo per parole suo (`spezza_parole`, misura 0xa92350 con il font
  della chat, colori `^RRGGBB` portati alla riga dopo) e ogni riga ad AddWrapped; memoria dei pezzi per riquadro
  (`g_memoria`) e, a larghezza o font cambiati, ClearAll (vtable +0xd4) e di nuovo tutto **dal nostro a capo**.
  Rifatto solo quando si lascia il mouse (bordo o cursore delle impostazioni): a ogni passo calavano gli FPS.
  I riquadri appena ricreati non sono ancora nella lista `[+0xd4]`: si riconoscono dal padre (`[+0x10]` = chat).
- **Font** (`chat_font`, 10-20): tutto il testo sceglie il font con 0x4d9a70 (thiscall (quale, dimensione, ?, ?),
  ret 0x10; la chat usa 12); la DLL lo cambia solo mentre il riquadro disegna (vtable +0x44, 0x557ec0), manda a capo
  o la chat misura (chiamata 0xa92350 a 0x5d8274). Altezza delle righe `[riquadro + 0xb8]` = dimensione + 2.
- **Link degli oggetti** (patch 0106-0114, provato da Simone l'08/12/2026): finestrelle figlie del riquadro, di due tipi.
  Vecchi: 0x552ab0, vtable 0xd1c00c, tipo `[+0x2c]` = 0x1ae, x `[+0x110]`, riga `[+0x114]`, lista `[riquadro + 0xd8]`,
  spostati a ogni disegno da 0x54f330. Con le informazioni dell'oggetto (`<ITEML>`: @mi, drop rari, link dei giocatori):
  0x552110, vtable 0xd1ba94, tipo 0x1c8, x `[+0x1e0]`, riga `[+0x1e4]`, lista `[riquadro + 0xd0]`, spostati da 0x54ee30.
  Liste: nodo `[+0]` successivo, `[+8]..[+0xc]` vettore dei link. Tutti e due: testo `[+0x7c]` (std::string), dimensione
  `[+0xc8]`, SetText 0x54c6a0 (thiscall (testo, colore, ?, dimensione, ?, ?), ret 0x18), larghezza 0x564120 (w, h).
  La x il client la calcola **una volta sola** alla creazione (misura del testo prima del link a 12, meno
  `[riquadro + 0x9c]`): cambiando font o larghezza restavano fuori posto. Dopo ogni disegno del riquadro (tutti e due:
  vtable +0x44 = 0x557ec0 e +0x120 = 0x557c70, il secondo usato mentre si trascina il cursore del font) la DLL
  (`riallinea_link`) cerca il testo del link nella sua riga, misura il prefisso con il font della chat, rifa' testo e
  larghezza se la dimensione e' diversa e fa Move (vtable +0x10) a (x + 1, (riga - prima) * altezza + 2).
  ClearAll toglie da solo i link 0x1c8 (0x54cbc0); i 0x1ae no: prima di rifare la chat la DLL mette la riga a -1 e
  0x54d1a0 li cancella. L'a capo per parole misura "<Nome>" al posto del codice del link (base62, come rAthena).
  Tentativi scartati: nasconderli (Move a -100) mentre si trascina (0107-0109): il secondo disegno li rimetteva.
- **Storico** (`chat_storico`, almeno 100-1000 righe): `[riquadro + 0xec]` (240, costruttore 0x53dab4), scritto
  prima di ogni AddItem. Il client, pieno, toglie **meta'** delle righe (0x54d1a0, 0x54cfd0, 0x54ce80): il limite
  scritto e' il doppio, cosi' restano sempre almeno quelle scelte.
- **Battle mode** (`chat_battaglia`): Gravity ha /bm (0x77f13c, flag `[0xee87ea]`): con la riga chiusa
  (`[0xee87e8]` = 0, la "linea grigia") lettere e tasti vanno alle scorciatoie, Invio con la riga vuota la chiude.
  La X rosa sopra la chat e' il suo indicatore (disegnata solo con /bm, x in `[chat + 0xec]`). La nostra battle mode
  accende /bm, chiude la riga (0 in `[0xee87e8]`, 0x5d4050, fuoco a nessuno con 0x643b10) e aggancia 0x5b8fd0 (Invio
  apre la riga): con la battle mode non la apre. Spenta: /bm torna com'era, la riga resta chiusa. Spade 11 x 11 a
  sinistra della X (o del cerchio blu, primo figlio, se /bm e' spento), clic in OnLBtnDown (vtable +0x58, 0x5d1b50,
  coordinate relative alla chat). Avvisi in chat con 0x642fb0 (gestore, 1, testo, 0x64ffff, 0, 0). Niente tasto
  (tolto da Simone). Al cambio di mappa SetLines rimette /bm se la battle mode e' accesa.
- **Mouse e finestre nostre** (interfaccia.cpp): se la pressione di un tasto del mouse e' andata al gioco, anche il
  rilascio gli arriva (prima, rilasciato sopra una finestra nostra, il client restava "a tasto giu'": tutto bloccato).
  Nomi, fumetti e barre HP (UI*BalloonText, UI*Gage: `sopra_al_mondo`) non vanno mai sopra le nostre finestre.
- Lettere accentate: il client converte con la codifica coreana (949), "e'" diventa "?" gia' nel campo: da fare a
  parte.

## Motore nuovo in Direct3D 11: studio di fattibilita' (branch `motore-d3d11`, 08/12/2026)

Solo nel client di sviluppo `C:\ProjectNT\Client2022_Dev` (mai in quello stabile ne' nelle patch). Moduli accesi da
`projectnt_diagnosi.ini` ([diagnosi] `d3d = 1`, `telecamera = 1`).

**Come disegna il client** (`diagnosi_d3d.cpp`, 6 scene registrate da Simone a Prontera e in un dungeon):
- Solo `IDirect3DDevice7::DrawPrimitive`, sempre vertici `XYZRHW + DIFFUSE + SPECULAR + TEX1/TEX2` (gia' proiettati
  dal client sulla CPU). Niente SetTransform, luci DirectX, materiali, vertex buffer, DrawIndexed. Dispositivo HAL.
- 250-550 disegni per scena, ~57 scene al secondo; ~15 render state usati (7 ZENABLE, 14 ZWRITE, 15 ALPHATEST,
  19/20 SRC/DESTBLEND, 22 CULL, 24 ALPHAREF, 27 ALPHABLEND, 28 FOG, 41 COLORKEY, 139 AMBIENT) e poche combinazioni
  delle texture stage (fase 1 = lightmap del terreno).
- Ordine fisso di una scena, riconoscibile dalla "firma": modelli RSM (triangoli, TEX1, opachi, alpha test 207) ->
  terreno GND (strip TEX2: texture + lightmap in fase 1) -> sprite e ombre (strip, blend 5/6, z acceso) -> effetti
  (blend additivo 9/2, z senza scrittura) -> interfaccia (z spento, texture 512x512 ecc.).

**Telecamera** (`telecamera.cpp`, provata da Simone: i segni restano fermi sul loro punto girando, zoomando e
camminando):
- `[0xe8e300 + 4]` CGameMode (se `[+0x58]` == 1) -> `[+0xd0]` CView (vtable 0xd29cd0, creato in 0x777fdd),
  `[+0xcc]` CWorld -> `[+0x2c]` il proprio personaggio, posizione nel mondo in `[pg + 0x10/0x14/0x18]`.
- CView: +0x20 punto guardato, +0x2c latitudine, +0x30 longitudine, +0x34 distanza (+0x38.. i valori di
  destinazione), +0x80 occhio, +0x8c "su", +0x98 matrice di vista 4x3 (0x4de560, LookAt), +0xc8 inversa (0x4ddd20).
  Calcolata in 0x667c40 (vtable +0x10), 0x6679c0 avvicina i valori attuali a quelli di destinazione.
- Renderer `[0xee5be0]`: +0 hpc, +4 vpc (float), +0x1c xoffset, +0x20 yoffset (int). Proiezione 0x4eb970:
  c = p * M (righe da 3 float, traslazione nella quarta), oow = 1 / c.z, x = c.x * oow * hpc + xoffset,
  y = c.y * oow * vpc + yoffset. A 2560x1415: hpc 5374, vpc 5370, offset 1280,707.
- `[pg + 0xac/0xb0]` (usati da caccia.cpp) qui valevano 0: non servono, la proiezione nostra basta.

**Inventario di DirectDraw** (`inventario_dd.cpp`, `[diagnosi] inventario = 1`, 75 s di gioco di Simone, 08/12/2026):
tutto quello che il traduttore deve saper fare. Un solo tipo di oggetto per interfaccia (una vtable ciascuna).
- Finestra, mai schermo intero: `SetCooperativeLevel` 0xC08 (NORMAL | MULTITHREADED | FPUSETUP), niente
  SetDisplayMode. Superfici: primaria 2560x1440 con clipper (SetHWnd), bersaglio 3D fuori schermo 2560x1415
  X8R8G8B8 con z-buffer z16 attaccato (AddAttachedSurface). Presentazione: `Blt` primaria <- bersaglio, DDBLT_WAIT,
  una volta per fotogramma. `WaitForVerticalBlank` una volta per fotogramma (limite degli FPS?).
- Texture: tutte "gestite" in memoria di sistema, A1R5G5B5 (quasi tutte), A4R4G4B4 (lightmap del terreno),
  A8R8G8B8; misure anche non potenze di 2 (220x238, 997x626). Riempite con `Lock` (DDLOCK_WAIT, spesso con
  rettangolo) / `Unlock`: ~400 al secondo (l'interfaccia di Gravity si disegna nella memoria e si copia nelle
  texture). **Le texture si creano e si riempiono anche da un altro thread** (caricamento): il resto e' tutto sul
  thread principale. `SetColorKey` mai chiamato; `Blt` colorfill per svuotare texture (raro).
- Disegno a texture (raro, 13 volte): texture A8R8G8B8 3D come SetRenderTarget, poi `Blt` in una texture di sistema.
  Copie del bersaglio in superfici di sistema 4 volte (una con +ck, 2560x1416).
- Dispositivo: HAL. Solo `DrawPrimitive` (triangoli e strip), formati 0x1C4 (XYZRHW, DIFFUSE, SPECULAR, TEX1) e
  0x2C4 (TEX2). Mai trasformazioni, materiali, vertex buffer, state block, indici. `GetRenderState` si' (16.000).
  Clear (z, z+colore), SetViewport una volta, EvictManagedTextures.
- Stati: ZENABLE, ZWRITE, ZFUNC 4 (LESSEQUAL), ALPHATEST con ALPHAFUNC 7 (GREATEREQUAL) e ALPHAREF 1/207/240,
  ALPHABLEND, SRCBLEND 2/5, DESTBLEND 2/6/7, CULL 1/2, FOG sempre 0, COLORKEYENABLE (senza color key: niente),
  AMBIENT (inutile senza luci: vertici gia' illuminati).
- Fasi delle texture: fase 0 MODULATE di texture e colore (colore e alfa), indirizzi WRAP o CLAMP, filtro LINEAR,
  mip NONE o LINEAR. Fase 1 spenta, oppure (terreno) **MODULATEALPHA_ADDCOLOR** con la lightmap A4R4G4B4:
  colore = lightmap.rgb + lightmap.a * colore della fase 0 (alfa = ombra, rgb = luce colorata).
- I GetDC e Lock sul bersaglio (uno per fotogramma) sono nostri (`disegna_sopra` in dllmain.cpp), non del client:
  col traduttore la scritta va disegnata in un altro modo (una lettura del bersaglio a ogni fotogramma e' lenta).
- Lezione: il client crea DirectDraw 4 volte all'avvio. Gli agganci a una vtable vanno messi una volta sola
  (dllmain.cpp: CreateSurface, Blt, Flip), altrimenti due moduli agganciati allo stesso metodo si chiamano
  all'infinito (crash all'avvio).

**Traduttore Direct3D 11, scheletro** (`motore_d3d11.hpp`, `motore_superfici.cpp`, `motore_dispositivo.cpp`,
08/12/2026, provato da Simone nel client di sviluppo: tutto uguale a prima, ~20 FPS in piu'):
- Interruttore `[motore] d3d11 = 1` (e `vsync`) in `projectnt_diagnosi.ini`; `mio_dd_create_ex` (dllmain.cpp) da'
  al client un `motore::DirectDraw` nostro; se Direct3D 11 non parte, DirectDraw di prima.
- Shader (08/12/2026): sorgente in `motore_shader.hlsl`, compilati prima da `crea_shader.py` (fxc del Windows SDK,
  /O3, vs_4_0/ps_4_0) in `motore_shader.inc` (array di byte dentro la DLL). Prima li compilava il gioco con
  d3dcompiler_47/46/43.dll, che su alcuni Windows manca (motore rimasto Classic). Visual Studio rilancia lo script
  quando l'.hlsl cambia (CustomBuild nel vcxproj); il .inc va su Git insieme all'.hlsl.
- Superfici: primaria (un Blt su di lei = Present della catena DXGI flip), bersaglio 3D e texture-bersaglio sulla
  GPU (BGRA8), z-buffer (D16/D24S8), texture e superfici di sistema in memoria (32 bit in una DIB, 16 bit in un
  vettore) mandate alla GPU solo nelle parti cambiate (convertite a BGRA con tabelle da 65536). Lock e Unlock
  tengono la sezione critica della superficie: il thread che carica non si scontra con il disegno.
- Disegno: uno shader dei vertici per XYZRHW (+0.5 pixel, w = 1/rhw), uno shader dei pixel che interpreta COLOROP
  / ALPHAOP / argomenti delle fasi 0 e 1 da un buffer di costanti, alpha test, specular, nebbia dei vertici; blend,
  z, cull e campionatori ricordati per combinazione. Bersaglio X8: si scrive solo RGB e l'alfa resta 1.
- Strato veloce (`motore_strato.cpp`, 08/12/2026, da provare): prima `disegna_sopra` usava GetDC sul bersaglio a ogni
  fotogramma (rilettura dalla GPU + rinvio di 14 MB). Ora col motore acceso scritta, finestre nostre e cursore si
  disegnano in una DIB a parte (sfondo CHIAVE 0x00010203 con alfa 0); chi disegna chiama `pnt_strato_area` (scritta in
  dllmain, `copia` in interfaccia.cpp, `cursore_disegna`, telecamera = tutto lo schermo). A fine fotogramma: alfa
  sistemata solo nei rettangoli usati (GDI scrive alfa 0 -> opaco), UpdateSubresource solo di quelli (piu' quelli
  della volta prima, per cancellarli); in `presenta_su`, dopo CopyResource, `strato_componi` lo fonde nella catena
  (ONE / INVSRCALPHA, triangolo a tutto schermo, forbice sull'unione). `g.generazione` fa dimenticare al dispositivo
  gli stati ricordati. Senza motore non cambia niente; `[motore] strato = 0` torna al GetDC sul fotogramma.
  Finestre ferme (08/12/2026, dopo la prova di un amico: settings/market aperti 165 -> 120 FPS, da provare):
  `pnt_strato_area` ha una versione (finestre nostre: `Strato::versione` di interfaccia.cpp, nuova a ogni `rendi`, piu'
  l'opacita'; 0 = cambia sempre: scritta, cursore). Un rettangolo con versione che non incrocia altri rettangoli con
  versione resta nello strato (candidato); `pnt_strato_tieni` con stesso rettangolo e versione = niente da fare, salvo
  i pezzi coperti il fotogramma prima da altro (cursore), ridisegnati con una regione di clip. Candidati non chiesti o
  toccati prima da un disegno nuovo si puliscono. Regola: `pnt_strato_area` si chiama PRIMA di disegnare. Con una
  finestra di Gravity sopra la nostra si ridisegna sempre. Il ridisegno ogni 250 ms di interfaccia.cpp cambia la
  versione: la finestra si rimanda 4 volte al secondo invece che a ogni fotogramma.
- Scelta del motore (08/12/2026, da provare): voce Interface > Graphics engine (Classic / New, per PC, predefinito
  New, vale al prossimo avvio; `motore_d3d11_avvio` in motore_superfici.cpp). Protezioni: `[motore] avvio = 1`
  in projectnt_impostazioni.ini scritto prima di partire e tolto dopo 600 fotogrammi dall'ingresso in una mappa (ZC_ACCEPT_ENTER) o all'uscita normale: se c'e'
  ancora all'avvio dopo, la volta prima il gioco si e' chiuso o bloccato -> Classic da solo + avviso sullo schermo;
  dopo un cambio la voce dice in rosso di riavviare (campo `avviso` di PntVoce);
  scheda video persa (DXGI_ERROR_DEVICE_REMOVED/RESET in Present) -> messaggio e chiusura del gioco.
  `[motore] d3d11 = 0 / 1` in projectnt_diagnosi.ini (solo locale) vince sulla voce, per le prove.
- Schermo intero (08/12/2026, provato da Simone a 2560x1440 e 1920x1440): prima -> Classic. Ora `SetCooperativeLevel`
  con DDSCL_FULLSCREEN = finestra senza bordi (WS_POPUP) grande come il monitor principale; `SetDisplayMode` diverso
  dalla risoluzione di Windows -> ChangeDisplaySettingsEx(CDS_FULLSCREEN), tolto con Alt+Tab (WM_ACTIVATEAPP da
  `mia_proc` di interfaccia.cpp -> `motore_messaggio`, finestra a icona), rimesso al ritorno, tolto all'uscita.
  Il client chiede la primaria con 1 back buffer: `CreateSurface` crea `retro` (bersaglio 3D), `GetAttachedSurface`
  (BACKBUFFER) lo restituisce, `Flip` lo presenta; il client 2022 poi presenta comunque con Blt.
- I metodi mai usati scrivono "motore: X non fatto" nel log la prima volta (nella prima prova: nessuno).
- **Da studiare per gli FPS (scoperta del 08/12/2026, lavoro sulle luci):** a ogni fotogramma in gioco il fotogramma
  intero (2560x1415, ~14 MB) torna dalla memoria alla GPU: `Superficie::usa_gpu` manda il rettangolo `sporco`, che e'
  sempre tutto lo schermo (diario "luci: pezzo 2D origine 1 (0,0)-(2560,1415)", poche decine di disegni dopo
  l'inizio del fotogramma). Vuol dire che il client scrive nella memoria del fotogramma (Lock o GetDC, quasi certamente
  le scritte con GDI) e quindi prima la GPU lo rilegge (`leggi_gpu`) e poi lo rimanda: due copie intere a fotogramma.
  Da capire chi lo fa (Lock/GetDC sul bersaglio, con chi chiama) e mandare solo i pezzi cambiati, o disegnare quelle
  scritte in un altro modo: potrebbe essere una buona parte della distanza da MyRO (~160 FPS).

## Raffinazione automatica (protocollo 16)

Con `feature.refineui` attivo i sette fabbri di `npc/merchants/refine.txt` usano lo stesso comando `refineui()`.
Con server e DLL dal protocollo 16 si apre il Multi Refiner, legato al fabbro con cui hai parlato.
Se la DLL manca, e' precedente alla v16 o non si riesce a inviare la lista, si apre la finestra classica.
Solo dalla v16 in poi il server invia `ZC_LISTA_CLASSICO` (55) quando `feature.refineui` e'
attivo: il corpo e' identico a `ZC_LISTA` e la lista viene rinnovata a ogni apertura della finestra.
Con la funzione disattivata il server invia la normale `ZC_LISTA`. `ZC_BENVENUTO` resta invariato.
Il pulsante **Classic** nella schermata di scelta chiude la sessione Multi senza spese e apre la finestra
originale. Questa applica le regole di `refine.yml` per i minerali speciali (Enriched in pre-renewal,
HD dove abilitati), compresi i costi, le probabilita' e gli effetti di un fallimento.

L'unico **Auto Refiner** dedicato si trova a `izlude,134,92`. Apre il Multi Refiner con una DLL dal
protocollo 7 e usa i menu del dialogo senza DLL o con la DLL originale (protocollo 6).
Con i relativi permessi, `@refineui2` apre il Multi Refiner senza NPC dalla v7 e `@refineui` apre la finestra classica.
Per aggiornare l'aiuto su un server esistente, copia solo la voce `refineui2` da `conf/import-tmpl/atcommands.yml`
nel `Body` di `conf/import/atcommands.yml`, conservando le personalizzazioni locali.

Per comparire nella lista, l'oggetto deve essere identificato, integro e ancora raffinabile.
Toglilo sia dall'equipaggiamento sia da Equipment Switch. Gli oggetti a noleggio sono esclusi.
Auto Refiner usa soltanto i costi **Normal** di `refine_db` per il server pre-renewal.
**All copies** seleziona le copie idonee con lo stesso ID, lo stesso livello di partenza e le stesse
carte negli stessi slot. Le altre caratteristiche speciali non escludono una copia.
La lista distingue preferiti, oggetti vincolati, opzioni e grado con i bit di Voce::speciale.
Le DLL precedenti leggono ancora zero o un valore diverso da zero. Se il nome completo e le
etichette coincidono, la riga e il suggerimento indicano anche la posizione della prima copia
nel gruppo. Questo vale anche con i server precedenti che indicano solo gli oggetti speciali.
Il preventivo richiede il materiale per tutto il percorso e la tariffa completa in Zeny.
Alla conferma il server estrae un solo numero per copia e lo confronta con le probabilita' cumulative.
La prima soglia non superata determina il tentativo fallito. Si consumano materiali e Zeny
solo fino a quel tentativo incluso. Il resto rimane in inventario.
Non vengono mai assegnati livelli intermedi.

Il risultato mostra i totali dell'ultima operazione. **Refinement history** indica, per ciascun livello
tentato a rischio, quante copie lo hanno raggiunto e quante si sono rotte nel tentativo. Una copia
puo' riuscire a un livello e rompersi al successivo. I passaggi al 100% non compaiono nello storico,
ma restano selezionabili come obiettivi e richiedono materiali e Zeny. Con le tabelle pre-renewal
lo storico parte da +5 per le armature e da +8, +7, +6 e +5 per le armi di livello 1, 2, 3 e 4.
Il riepilogo sopra lo storico indica materiali e Zeny usati e conservati.
**Back** ricarica l'inventario dal fabbro. Dopo un successo singolo, se la copia e' ancora idonea,
**Refine** permette di proseguire di un livello. Il costo del tentativo successivo e' distinto da quello precedente.
La finestra e il dialogo NPC chiedono conferma solo per i tentativi a rischio.
Nel dialogo senza DLL, **Single** e **All** elencano le carte in ordine di slot, comprese le ripetizioni.

**Aspetto della finestra**. Refine usa lo stesso sistema di finestre di Project NT Settings e del catalogo.
Si trascina dalla barra del titolo. Il pulsante di riduzione conserva la scelta.
Al ridisegno `tema_con_skin` legge la selezione attiva del client. Solo se il codice del client non
viene riconosciuto o la lettura fallisce usa `SkinName` in `savedata/OptionInfo.lua`.
Il cambio di skin libera i pezzi della precedente. Con Basic Skin si usano direttamente i GRF.
`tema_titolo_classico` usa la barra da 17 px e pulsanti da 11 px. Solo per Refine il titolo e'
Tahoma normale da 12 px con ombra a un pixel (come Inventory), con `NONANTIALIASED_QUALITY`
anche con ClearType attivo. Le altre finestre usano ClearType di default anche nel titolo.
La scala di Project NT regola il contenuto sotto la barra.
I bordi divisi in tre parti usano la scala intera. Le icone dei filtri e le frecce seguono
invece le dimensioni del controllo anche a scala frazionaria, per restare dentro l'area cliccabile.
Se manca la grafica della moneta o dell'avviso, la finestra mostra una Z o un punto esclamativo.
Sui pulsanti attivi compare la mano, ferma fino al clic. Sulle righe, sul punto interrogativo
e sui controlli disattivati resta la freccia.
Il tema cerca in `skin/<nome>/basic_interface/` i BMP titlebar, sys_base, sys_close, sys_mini, txtbox, btn
e btnbar (prima la variante 2, poi la 3). Per ogni pezzo mancante o illeggibile prova i GRF e poi il disegno di riserva.
Per la lista del fabbro `tema_ombra_oggetto` genera un'ombra trasparente. Gli slot che usano `itemwin_mid`
leggono invece il BMP direttamente dai GRF.
I colori espliciti in `[tema]` di `projectnt.ini` hanno precedenza sulle tinte ricavate dalla barra del titolo.
Per provare il cambio passa da default a scribbling kid nel gioco e verifica anche la riduzione e il ripristino.
Per ricaricare BMP modificati nella stessa cartella, passa a un'altra skin e torna alla prima con Refine aperta.

I formati sono in `src/custom/projectnt_raffina_pacchetti.hpp`. Sul canale 0x0CFE i tipi 50, 51 e 52 portano
rispettivamente la lista (blocchi da 32 righe), il preventivo e il risultato. Su 0x0CFF gli stessi numeri inviano
la scelta, la conferma e l'annullamento. Il client mostra i dati del server e prende nomi e icone da `oggetti.cpp`.
Dal protocollo 8 un risultato completato include l'id della nuova sessione. **Back** invia questo id
col tipo 53. Il server ricontrolla la distanza e risponde col tipo 53 usando i blocchi della lista
oppure il solo id se la sessione e' scaduta. La conferma precedente non si puo' riutilizzare.
Dal protocollo 10 il server invia dopo la lista il tipo 54 (`ZC_COPIE`) se ci sono copie raggruppate.
Abbina la posizione in inventario di ogni copia aggiuntiva alla riga della prima.
Dopo un successo singolo la finestra richiede subito la lista per il prossimo tentativo.
Se in quello slot c'e' un'altra copia, il server la esclude da questa prima anteprima automatica
anche se nome, carte e livello coincidono. La copia torna visibile al successivo aggiornamento.
Con un server precedente al protocollo 14, **Back** riusa questa anteprima. Dal 14 richiede
una lista aggiornata e annulla il preventivo dell'anteprima.
All'avvio `voci_mostri.cpp` verifica i byte dei casi 0x11 e 0x12 di `CGameMode::SendMsg`
e le istruzioni che accedono a +0x300 (tipo) e +0x304 (indice di inventario).
Se i byte non corrispondono, si disattiva solo il rilascio nativo sulla fornace.
Il controllo di `CZ_ITEM_THROW2` in `pacchetti.cpp` continua a impedire lo scarto a terra.
Se manca anche solo la protezione sullo scarto, la DLL annuncia il protocollo 6 al map-server.
Auto Refiner allora usa il dialogo NPC e `@refineui2` resta disattivato. Le altre finestre restano disponibili.
Dal protocollo 14 ogni rilascio sulla fornace aggiorna la lista prima di cercare la posizione trascinata.
La posizione puo' contenere un altro oggetto, anche con filtri attivi o in attesa del primo preventivo.
Se BENVENUTO indica una versione precedente, la DLL usa la lista corrente e invita a riaprire la finestra
se la posizione manca. La scelta precedente resta valida solo se il server la riconosce ancora.
Ogni nuova scelta invalida il codice precedente. Il server ricalcola il preventivo alla conferma e respinge
cambi di copie, costi o probabilita'. La sessione richiede la vicinanza al fabbro e non ha un limite di tempo.
Il teletrasporto invalida il preventivo solo quando il personaggio si sposta.
La DLL rifiuta i preventivi che segnalano carte diverse nello stesso lotto (campo disponibile
dal protocollo 15). Con un server precedente alla v15 la DLL rifiuta i preventivi di gruppo con
carte perche' non puo' verificarne l'uniformita'. Aggiornare il map-server per garantire la selezione
corretta con ogni versione della DLL.
Dal protocollo 16 il pulsante **Classic** invia `CZ_CLASSICO = 54` con l'id della sessione corrente (`<sessione>.L`).
L'esito indica la scadenza con un campo dedicato. Solo per i server precedenti si legge il testo.
Aggiornare anche lo script NPC insieme al map-server: il numero di copie e' positivo
e pnt_raffina_rischio controlla separatamente la necessita' di conferma.
Dal protocollo 14 il risultato riporta le carte delle copie riuscite se sono tutte uguali.
Con carte diverse o un vecchio server, per i lotti si mostra il nome base.
Dal protocollo 13 il preventivo specifica garanzia, presenza di carte, materiali insufficienti e sessione scaduta.
La conferma comprende il consenso per le carte, obbligatorio per le copie con carte a rischio.
Con la v12 la DLL verifica i tassi dei singoli passaggi. Con le v7-11 considera garantita
solo la percentuale esatta `100%` in un unico gruppo con livello iniziale coerente.
Le DLL v7-12 non trasmettono il consenso per le carte. Il server chiede di aggiornare la DLL
prima di rischiare un oggetto con carte, anche se fa parte di un lotto. Restano disponibili
i tentativi garantiti e quelli su oggetti senza carte.

### Prova in locale

Dalla radice, esegui `node --test tools/projectnt/test_raffina.mjs` per il dialogo NPC.
Per verificare consumi, carte e compatibilita' dei risultati senza avviare il gioco,
usa un prompt MSVC x86 con le asserzioni attive e avvia il test dopo la compilazione.

```bat
cl /EHsc /std:c++17 tools/projectnt/test_esito.cpp tools/projectnt/dll/raffina.cpp user32.lib gdi32.lib
test_esito.exe
```

1. Con un personaggio di prova usa `@warp prt_in 61 56`. Prepara dieci Knife [3] (1201) a +0, tre a +4,
   una a +10 e una indossata. Porta Phracon (1010) e Zeny. Verifica che ci siano solo due righe, x10 e x3.
2. Scegli +7 su una copia +0. Con la tabella pre-renewal attuale servono 7 Phracon e 350 Zeny.
   Premi **Refine**. Il +7 garantito parte senza conferma, anche nel dialogo NPC.
3. Premi **Back** nei risultati. Scegli il Knife +7 e porta l'obiettivo a +9: **All** deve risultare
   disabilitato. Verifica che compaia una sola copia, con 2 Phracon e 100 Zeny. Seleziona poi la riga +4,
   porta di nuovo l'obiettivo a +9 e attiva **All**: compaiono solo le tre copie +4,
   con 15 Phracon e 750 Zeny.
   Senza materiali o Zeny sufficienti non deve partire alcun tiro.
4. Conferma con materiali sufficienti. La somma di successi e distruzioni deve essere 3. I successi sono a +9.
   Le nove copie +0, quella +7, quella +10 e quella indossata restano intatte.
   Ripeti la prova con il dialogo NPC e verifica anche il fabbro classico.
5. Prova un'armatura da +0 a +7 con 7 Elunium e 14.000 Zeny. La probabilita' cumulativa e' del 9,6%.
   Se si rompe tentando +5, verifica insieme la distruzione a +5 e i 2 Elunium conservati.
   Verifica 10.000 Zeny spesi e 4.000 conservati. Premi **Back** e verifica che l'armatura non compaia piu'.
6. Apri la finestra con due copie identiche senza carte. Disequipaggia una terza copia con carte ma con lo stesso
   ID e livello di raffinazione: **All** non deve includerla. Apri poi **All** su due copie identiche con carte
   e un obiettivo a rischio: la conferma richiede comunque il consenso per il rischio.
   Se cambi le copie dopo il preventivo, il server deve rifiutare senza consumare nulla.
7. Dopo un successo singolo con carte scegli **Refine** verso un livello a rischio. Verifica il nuovo
   obiettivo, la percentuale, i costi, l'avviso e il consenso. **Back** ripristina il risultato precedente.
8. Rilascia una pila sulla finestra del Multi Refiner, chiudi il fabbro prima di confermare la quantita'
   e verifica che nulla cada a terra. Apri di nuovo l'inventario e controlla che un nuovo trascinamento
   di un oggetto dall'inventario funzioni normalmente.

## Menu di ESC (UIEscOptionWnd), ricerca del 13/12/2026 (per il pulsante "Project NT Settings")

- vtable 0xd230b4. Metodo vtable + 0x38 = 0x5c3060 (thiscall, ret 8): crea e dispone i pulsanti. 7 pulsanti
  UIBitmapButton (0x120 byte, costruttore 0x521490, new 0xb461be) in [finestra + 0x94 .. + 0xac]; immagini
  `유저인터페이스\<nome>a.bmp / b.bmp / c.bmp` (normale, sopra, premuto: il testo e' dentro l'immagine) con i nomi
  della tabella 0xd24530: esc_01, esc_001, esc_08, esc_09, esc_02, esc_05, esc_10; id (in [pulsante + 0x2c]) 0x16b,
  0x1c2, 0x16a, 0xf3, 0xb1, 0x159, 0x16c. Aggiunti alla finestra con 0xa8d1e0(finestra, pulsante); Move = vtable + 0x10.
- [finestra + 0xb0] = modo: 0 -> i primi 5 pulsanti, x 0x1d, y = [+0xb4] + 5 + i * 23, altezza [+0xb4] + 0x7a
  (Resize = vtable + 4 (larghezza [+0x14], altezza)); 1 e 2 = finestre con 1-2 pulsanti (esc_10, esc_05).
- **Fatto (13/12/2026, provato da Simone):** `tools/projectnt/dll/menu_esc.cpp`. Dopo 0x5c3060, nel modo 0, un
  UIBitmapButton nostro (id 0x5054) al terzo posto, gli ultimi tre giu' di una riga, finestra +23. Immagini percorso
  relativo `유저인터페이스\esc_pnt{a,b,c}.bmp` (stato 0/1/2 di 0x535480), fatte da `tools/projectnt/client/pulsante_esc.py`
  da esc_001 (Game Settings) di traduzione.grf e messe in `C:\ProjectNT\risorse` -> projectnt.grf. Clic: SendMsg
  0x5d5ff0 (thiscall, 6 argomenti: chi, msg, val1...; msg 6 = clic, val1 = id): DeleteWindow(0x9b) e
  `impostazioni_apri(nullptr)`. Game Settings = id 0x1c2 -> finestra 0x131.

## Project NT Settings, numeri di danno e bersaglio (gruppi L e M, 14/12/2026, provati da Simone)

**L, Skill Effects > Damage numbers** (`numeri_danno.cpp`): All / Mine only / None.
- Il colpo arriva al personaggio colpito come CGameActor::SendMsg (0x751c70, agganciato in `effetti_opacita.cpp`,
  `mio_msg_attore`) con messaggio 0x1A, 0x27, 0x5D, 0x5E, 0x6F, 0x81, 0x84, 0x94 (attacchi, caso 0x752f91) o
  **0x60 / 0x61 (skill**, caso 0x752f56: sceglie il colore e continua nello stesso codice; trovati col log di Simone).
  Dati del colpo nel 4o argomento: [+0x10] = GID di chi colpisce.
- Mentre lo elabora, l'attore manda a se stesso 0x58 (numero), 0x5C (stella del critico), 0x59 e 0x5F (Miss): per
  nascondere si saltano quei messaggi finche' dura il colpo. Animazione, barra HP e il resto restano. Le cure (0x58
  tipo 0x72, da altri punti: 0x7f03b5, 0xa1f39e) restano sempre.
- Mine only: colpi fatti o ricevuti da me, dal mio homunculus o dal mio mercenario. I loro id li manda il server
  (ZC_MIEI 41, `manda_miei` in `src/custom/projectnt_dll.hpp`, chiamata da `clif_pnt_miei` quando entrano o escono da
  una mappa: `map_addblock`, `unit_remove_map_`). Le evocazioni dell'Alchemist non contano ancora come "mie".

**M, Targeting** (`bersaglio.cpp`): area di clic di mostri piccoli, oggetti a terra e trappole (Normal / Large /
Larger / Largest = misura minima del riquadro x 1, 1,5, 2, 3), Items before monsters, Attack only with Ctrl.
- Ogni cosa cliccabile registra un riquadro con 0x666250 nel gestore 0xe8e5a0 (formato e misure minime nel commento in
  cima al file); vince il riquadro con lo z piu' alto (0x666360). Gli oggetti a terra prima dei mostri = z alzato.
- Clic e cursore: 0x779f90; senza Ctrl il clic su un mostro diventa un clic sul terreno, tranne mentre si sceglie il
  bersaglio di una skill ([CGameMode + 0x400] != 0).

## Project NT Settings, scheda Interface: primo giro del gruppo N (15/12/2026, provato da Simone)

`voci_interfaccia.cpp` (voci) + `cursore.cpp` + `src/custom/projectnt_insegne.hpp` (server).
- **Mouse cursor:** dimensione 100-250% e colore. `cursore_imposta(scala, colore)` cambia `g_scala` (immagine e
  posizione degli strati di cursors.act) e `g_tinta` (ricolora per luminosita': lum = (r*77 + g*150 + b*29) >> 8,
  colore * lum / 255), poi butta le varianti e i cursori di Windows gia' fatti (lato massimo 256).
- **Camera > Invert the mouse wheel zoom:** la rotella del fotogramma sta in [0xe9ab94] (CMouse 0xe9ab78 + 0x1c).
  Lo zoom di CGameMode e' a 0x781bb7 (`cmp [0xe9ab94],0` = `83 3d 94 ab e9 00 00`, poi `jle` 7e 0a a 0x781bbe):
  la voce cambia solo quel byte (7e <-> 7f). Le finestre (0x63fcdf, 0x63feb2), Shift + rotella (0x7819ad) e
  0x77ad01 leggono lo stesso valore e non cambiano. Si controllano i byte prima di scrivere.
- **Shops > Hide shop signs** (account, server): `projectnt::insegne::filtra` toglie ZC_STORE_ENTRY e
  ZC_BUYING_STORE_ENTRY (in `clif_send_sub` e nel caso SELF), tranne le insegne proprie e dei propri cloni del
  mercato (`mercato::proprietario`). Al cambio della voce le insegne intorno si tolgono / rimandano subito
  (`mercato::insegna_per` per i cloni).

**Annuncio dei +10 (15/12/2026):** rAthena annuncia solo dalla Refine UI. `src/custom/projectnt_raffina.hpp`
(`annuncia_riuscito`) lo fa anche da `successrefitem` (NPC), da Weapon Refine e da Multi Refiner; i livelli annunciati sono quelli con
`BroadcastSuccess` in `db/import/refine.yml` (ora +10 per armature e armi 1-4; il refine.yml pre-re non ne ha).

## Project NT Settings, scheda Interface: secondo giro del gruppo N (15/12/2026, provato da Simone)

`minimappa.cpp` e `barre_mvp.cpp` (DLL), CZ/ZC_LATENZA in `src/custom/projectnt_dll.hpp` (protocollo 6).
- **Minimappa:** non e' una finestra. La disegna CGameMode::DrawMiniMap (0x76d120, chiamata da 0x7797aa se
  [0xee8970] != 0, cioe' minimappa accesa con Ctrl + Tab): quadrato di 128 pixel a 16 dal bordo destro e da quello in
  alto (centro = larghezza - 0x90 + 64), texture con 0x6613a0, zoom in [0xee8814]. I segnalini (freccia, party,
  gilda, boss, warp, quest) li mette 0x76e220 con gli stessi numeri (doppi 64 / 16 / 144 in 0xd33260/58/68, float 128
  in 0xd298fc, quest'ultimo usato anche altrove). Sopra c'e' UIMinimapZoomWnd (vtable 0xd275b0, id 0xE,
  [UIWindowMgr + 0x1a8]): finestra trasparente (riempita di 0xff00ff) con le coordinate (OnDraw 0x5927e0, testo a
  (19, 128)) e i 5 pulsanti in basso (OnCreate 0x587ee0, y = 128); creata da MakeWindow (0x637944) con
  Resize(128, 140) e Move(larghezza - 145, 17). Niente clic sulla mappa (OnLBtnDown vuoto).
  **Minimap size** cambia tutti quei numeri (elenco in minimappa.cpp) e ricrea la finestrella (DeleteWindow +
  MakeWindow 0xE). Anche il pulsante del Cash Shop (UInCash_CallWnd, [UIWindowMgr + 0x230], 43x43 a larghezza -
  0xbb, y 16) e quello sotto ([UIWindowMgr + 0x424], y 71) seguono la misura (Move a larghezza - (59 + lato)), e la
  colonna delle icone dei buff (effetto 164, 0x707760: y = 0x96 + riga * 35; clic e descrizione in 0x795650) scende di
  lato - 128, piu' 16 se e' accesa la riga FPS/ping/ora. Le icone gia' a schermo si spostano al prossimo cambio di
  buff o di mappa (da rifare col gruppo Q dei buff). UIRoMapWnd (0x5cefb0) e' la mappa del mondo, UIMiniMapWnd (0xa76890) la mappa grande 512x512.
- **FPS / ping / ora** sotto la finestrella delle coordinate (in alto a destra se la minimappa e' spenta). Ping:
  CZ_LATENZA <tick> ogni 2 s, il server risponde subito ZC_LATENZA <tick> <secondi dalla mezzanotte del server>.
  Ora del PC o del server (quella delle missioni giornaliere).
- **Barre HP grandi degli MVP:** chi e' MVP lo dice gia' il server (isBoss = 2 in 0x09FF +0x51, 0x09FE +0x50,
  0x09FD +0x57; letti cosi' anche dal client in 0x7f2930, 0x7f1a50, 0x7f0be0): la DLL tiene gli id dei mostri,
  l'AID a +5 (= [attore + 0x110]); il GID a +9 e' il char_id, 0 per i mostri (prima prova fallita per questo). Barra =
  UIMonsterGage (vtable 0xd19640) in [attore + 0x304], creata da 0x75b9e7 a 60x5; 0x74ddf0 (thiscall sull'attore,
  agganciata) la mostra e la centra a ogni fotogramma con la sua larghezza: basta Resize (0xa8d8c0) prima.

## Project NT Settings, scheda Interface: terzo giro del gruppo N (15/12/2026, provato da Simone)

`minimappa.cpp` (Info font size), `schede_inventario.cpp` (icone delle schede), `junk.cpp` (scheda Junk). I colori
dell'elemento sulle carte Simone ha deciso di non farli.
- **Info font size:** font Tahoma grassetto 10-20 px per la riga FPS/ping/ora (altezza della riga = font + 1).
- **Schede dell'inventario:** UIItemWnd ([UIWindowMgr + 0x1bc], vtable 0xd266c8) ha in [+0xf8] un UITabControl
  (vtable 0xd1b278, OnDraw 0x55d1f0) con Use/Eqp/Etc/Fav (msgstringtable 0x5b9, 0x802, 0x5bf, 0x803), aggiunte da
  OnCreate (0x606870) con AddTab 0x5691d0 (thiscall (testo): testo, colore -1, altezza; rimette la scheda scelta [+0x7c]
  a 0). Per ogni scheda 0x54ef20: sfondo con 0x560870 (colore [+0xc0][i] se non e' -1, se no [+0x90] accesa / [+0x94]
  spente; Fav ha 0xffdece) e testo verticale con 0xa95b30 (chiamata a 0x54f0be). **I colori sono COLORREF
  (0x00BBGGRR)**: per fondere un'icona (pixel 0xAARRGGBB) rosso e blu vanno scambiati (0xffdece e' l'azzurrino di
  Fav; letto senza scambio faceva un riquadro giallo). Altezze in [+0xcc] (int), schede = std::string fra [+0xb4] e
  [+0xb8]; la scheda i parte da y = somma di (altezza - 1). Le 8 immagini tab_item_0N.bmp sono del magazzino (UITab),
  non dell'inventario. Con la voce accesa il testo si salta e si copiano icone (Red Potion, Sword, Jellopy) e due
  disegnate da codice (stella gialla per Fav, cestino per Junk); suggerimento col nome della scheda sotto il mouse se
  l'inventario e' in cima in quel punto (`pnt_gravity_sotto` in interfaccia.cpp).
- **Scheda Junk** (`junk.cpp`, lista "junk" dell'account in pnt_impostazioni_liste, voce "Put junk in the NPC sell
  list"): AddTab("Junk") dopo OnCreate; la scheda salvata in [[UIItemWnd + 0xd0] + 0x14] era accettata solo fino a 3
  (0x623618 `cmp [ecx+0x14], 3`): ora 4. Oggetti mostrati = std::list<ITEM_INFO> in [UIItemWnd + 0xc8] (nodo +0 next,
  +4 prev, +8 ITEM_INFO, 0xf0 byte), riempita dai pezzi di UIItemWnd::SendMsg (0x61b290, msg 0x17 = rifai) secondo la
  scheda [UIItemWnd + 0xec]: tutti finiscono con 0x6162e0 (barra di scorrimento, agganciata: li' si tolgono i junk o,
  sulla scheda 4, si mettono solo quelli). Lista del client: erase(&ret, first, last) 0x5ad690, push_back 0x5ad8c0.
  Inventario della sessione: [0x1133c50 + 0x16b0] (+0x16b4 quanti). ITEM_INFO: +0x04 indice, +0x10 quantita', +0x1c
  carte, +0x2c id (testo), +0x60 raffinamento, +0x74 preferito, +0x8c opzioni. Rilascio sulle schede: UIItemWnd
  vtable + 0x24 (0x600ae0): trascinamento tipo 1, [drag + 4] indice, [drag + 0x84] finestra d'arrivo, scheda con
  0x550830 (x, y), preferito con CZ 0x0907 (indice.W, si'/no.B); alla fine il client chiude il trascinamento con
  SendMsg 0x12 della modalita' (0x6617e0 su 0xe8e300, vtable + 0x18): senza, l'oggetto restava sul cursore.
  Vendita agli NPC: UIItemShopWnd ([UIWindowMgr + 0x234], vtable 0xd25f20) = vendibili [sessione + 0x16b8],
  UIItemSellWnd ([UIWindowMgr + 0x240], vtable 0xd2616c) = da vendere [sessione + 0x16d0]; il client sposta un oggetto
  (SendMsg 0x26 della vendita) con 0x84eb60(&oggetto) e 0x8512d0(&oggetto), poi SendMsg 0x17 alle due finestre.
  La DLL lo fa per ogni junk quando la finestra della vendita compare. Avvisi in chat con 0x642fb0.
  Da vedere: le munizioni indossate (non ho trovato il campo "indossato" dell'ITEM_INFO).

## Crash con centinaia di mostri (14/12/2026)

- Prova di Simone a prt_in con centinaia di mostri e Meteor Storm: crash per memoria finita (0xE06D7363, bad_alloc)
  **sia col motore New sia col Classic**; col Classic anche gli oggetti GDI arrivano a 10.000 (limite di Windows:
  finestrelle di Gravity per ogni mostro colpito). Negli ultimi secondi la memoria privata salta di ~1,5 GB con il
  gioco sotto 1 FPS: il client non riesce a leggere i pacchetti (il server intanto scrive "WFIFOSET ... exceeded").
  Campionamento (`profilo = 2`): 77% nel client (ricerche lineari nella lista degli attori, 0x65C590, 0x65E630), 16%
  in ntdll (allocazioni), 1,8% la DLL. Il driver per le texture prende 0-3 MB. Non e' un problema del motore nostro;
  in gioco normale non capita (`atcommand_spawn_quantity_limit: 100`).
- `crash.cpp`: filtro delle eccezioni (prima di quello di Gravity) che scrive nel log righe "CRASH:" con codice,
  modulo+offset, registri, memoria e la pila. Il gestore di Gravity (0x519b69) copia la relazione in un buffer di
  8 KB a 0xee6150: con una relazione lunga sfora sul puntatore della callback e su UIWindowMgr, e da li' nascono
  crash a catena (gioerror.txt con 20 relazioni: solo la prima e' vera).
- Riga "memoria" ogni 60 s: anche memoria privata, oggetti GDI/USER e, col motore New, superfici e texture.
- Motore New: le superfici a 32 bit non hanno piu' un DIB ciascuna (un oggetto GDI per texture); il DIB si crea solo
  in GetDC (`assicura_dib` in `motore_superfici.cpp`).

## Project NT Settings, scheda Overlays: gruppo O (15/12/2026, provato da Simone)

- `sovrapposizioni.cpp`. Voci per personaggio (Simone): Ground skills > AoE cells + Color + Opacity (45%); Ranges
  around you > Square (lato 3-31 dispari, testo "15 (15 x 15 cells)") e Circle (raggio 1-15, "4 (radius 4 cells)"),
  ognuno con Color e Opacity (75%). Disegno con le piastrelle del mercato: `celle.cpp` chiama
  `sovrapposizioni_disegna(mondo, terreno)` dentro il disegno del mondo (CView 0x667ec0) e offre
  `celle_disegna_cella(x, y, argb)` (0x6572c0 con la texture `projectnt\cella.tga`).
- Cella del personaggio: piedi [attore + 0x10] x, [+ 0x18] z; terreno C3dGround15 [+8] larghezza e [+0xc] altezza in
  quadrati del GND, [+0x10] lato (10). cella = floor(pos / (lato / 2)) + (larghezza / 2) * 2 (contrario di 0x656630,
  angoli di una cella; provato da Simone: centrato).
- Celle AoE dal server: ZC_SKILL_ENTRY5 0x09ca (unita' +4, x +12, y +14, tipo +16, raggio +20, visibile +21), via con
  0x0120 e al cambio di mappa. Saltati Warp Portal (0x80, 0x81) e unita' finte (0x7e). Le unita' con raggio si
  sovrappongono (Lord of Vermilion): le celle si raccolgono, si ordinano e si disegnano una volta sola (prima il centro
  diventava piu' scuro).
- **Crash corretto (anche per il mercato):** la texture delle piastrelle (GetTexture 0x4eb3e0) si teneva per sempre;
  al cambio di mappa / relog il client la libera e SetTexture del motore leggeva memoria liberata (crash a
  renderer.cpp 833, lettura a 0x3). Ora si richiede quando cambia il terreno e a ogni 0x0091/0x0092/0x0ac7
  (`celle_mappa_cambiata`).
- `impostazioni.cpp`: PntVoce.zero (testo al posto di 0, "Off"), PntVoce.testo (testo del valore scritto dal modulo);
  la colonna del valore dei cursori e' larga quanto il testo.
- `quicken.cpp`, Overlays > Characters > Disable Quicken yellow (PC). Il giallo e' l'effetto 0x82 (Spear Quicken
  0xfa) nello spazio 0xa6 dell'attore. Gestore degli EFST (switch a 0x755320): EFST 2 e 161 -> 0x755339, EFST 68 ->
  0x7553db; `je 0x75bc13` a 0x755385 e 0x755426 (0f 84) diventa jmp + nop. Personaggi che entrano in vista con opt3
  OPT3_QUICKEN: `test bl, 1; je` a 0x7e9366 -> jmp corto a 0x7e9369. Byte controllati prima, riscritti a ogni cambio.
- Kaspersky (15/12/2026) ha bloccato una DLL di prova come VHO:Backdoor.Win32.Farfli.gen: falso positivo
  (avp.com SCAN pulito). Vedi "Progetti futuri" punto 25 (firma digitale).
- Giallo di Quicken al relog (corretto il 15/12/2026, provato da Simone): entrando in gioco il client rilegge gli stati
  gia' attivi in un terzo punto (switch a 0x83c961, tabella 0x83f918): EFST 2 -> 0x83c98f, 161 -> 0x83c9ee, 68 ->
  0x83cae4. L'inizio di ogni caso diventa `jmp 0x83f8f0` (dove il client va se l'effetto non si crea).

## Project NT Settings, scheda Casts: gruppo P (15/12/2026, provato da Simone)

- Area delle skill a terra mentre vengono lanciate, che si riempie fino alla fine del lancio. Server:
  `src/custom/projectnt_lanci.hpp`, chiamato da `unit.cpp` (`inizio` in unit_skilluse_pos2 dopo clif_skillcasting,
  `annulla` in unit_skillcastcancel). Solo le skill a terra con un tempo di lancio; niente skill su un bersaglio.
- Celle: layout delle unita' a quel livello e in quella direzione (`skill_get_unit_layout`, non dichiarata in skill.hpp)
  allargato di Unit Range, piu' il quadrato di Splash; al massimo 15 celle dal centro.
- Pacchetti, solo a chi ha la DLL: ZC_LANCIO 43 `<chi>.L <tipo>.B <skill>.W <x>.W <y>.W <durata ms>.L <n>.W
  (<dx>.B <dy>.B)*n` (tipo 0 mostro, 1 io, 2 un altro) e ZC_LANCIO_VIA 44 `<chi>.L` (lancio interrotto).
- DLL: `lanci.cpp`, disegno da `celle.cpp` con le piastrelle del mercato; si svuota al cambio di mappa. Voci per
  personaggio: Style (Off / Classic / Grow from centre / Clock), Monsters, My skills, Other players, Monster color,
  Player color, Opacity, Flash when it hits, Line at the fill front.

## Project NT Settings, scheda Buffs: gruppo Q, primo giro (16/12/2026, provato da Simone)

- Icone degli stati nostre: `icone_buff.cpp` (disegno, barre, agganci) e `voci_icone_buff.cpp` (voci, ricerca di Hidden
  buffs). Solo DLL, tutto per personaggio. In testa a `icone_buff.cpp` c'e' come fa il client.
- Stati attivi: vettore [0xeebfbc, 0xeebfc0), 0x14 byte: +0 EFST, +4 scadenza (timeGetTime; 0 o 999999 = nessuna).
- 0x707760 (effetto delle icone) agganciata: con le nostre accese vede l'elenco vuoto; [effetto + 0x174] = 1 le rifa'.
  0x87c350(efst, priorita' 0-4) da' il nome dell'immagine (TGA 32x32 in data\texture\effect).
- 0x795650 (descrizione sotto il mouse) agganciata: si scrive il nostro ordine in 0x113925c, si passa il punto della
  griglia originale e si sposta il fumetto [CGameMode + 0x5ec] accanto alla nostra icona.
- Barre: una, o due con Separate debuffs; verticali o orizzontali, opacita' e posto di ognuna. Posto salvato come distanza
  dal bordo piu' vicino (`icone_*_x/y`: 0 = sotto la minimappa, 1 + d da sinistra/sopra, 100000 + d da destra/sotto).
  Si trascinano solo con "Move the bars" acceso (`icone_buff_mouse`, chiamata da interfaccia.cpp).
- `pnt_gravity_escludi` (interfaccia.cpp): ritaglia via le finestre di Gravity, cosi' le icone restano sotto.
- Tipi e nomi dei buff: `tools/projectnt/buff_elenco.py` -> `buff_elenco.inc`; da rifare quando cambiano gli stati
  (status.yml) o la traduzione.
- Manca il secondo giro: finestra dei buff osservati (icone grandi, grigie o lampeggianti se il buff manca o sta per finire).
