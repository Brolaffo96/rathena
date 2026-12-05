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
