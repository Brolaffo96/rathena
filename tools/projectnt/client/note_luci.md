# Luci delle mappe col motore New: studio (08/12/2026)

Obiettivo (passo 2 del motore, idea di Simone del 06/12/2026, sul modello di "Legends of Old Prontera"): accendere
lampioni, torce e bracieri delle mappe, cioe' luci che illuminano davvero personaggi, mostri e modelli vicini, solo
col motore New e con una voce per spegnerle.

## 1. Cosa disegna il client (gia' noto, note_dll.md)

- Tutto con `DrawPrimitive` e vertici **gia' proiettati** sullo schermo (XYZRHW): il client fa le trasformazioni e la
  luce sulla CPU. Lo shader non riceve posizioni nel mondo.
- Modelli RSM: colore dei vertici gia' calcolato dal client con la luce globale della mappa (direzione + diffusa +
  ambiente dell'RSW). Terreno GND: texture + **lightmap** (fase 1, A4R4G4B4: alfa = ombra, rgb = luce colorata),
  calcolata da Gravity col loro editor **usando proprio le luci dell'RSW**: sul terreno le luci ci sono gia', "cotte".
  Sprite (personaggi, mostri): colore piatto, nessuna luce del posto.
- Si riconoscono dagli stati: mondo = z acceso e rhw ~0,002-0,003; interfaccia = z spento e rhw 0,1 fisso.
  Modelli: triangoli TEX1 opachi, alpha test 207. Terreno: strip TEX2. Sprite e ombre: blend 5/6. Effetti: blend 9/2.

## 2. Ricavare la posizione nel mondo (fattibile)

Proiezione del client `0x4eb970` (disassemblata): `c = p * V` (V = matrice di vista 4x3 in `[CView + 0x98]`, righe da
3 float, traslazione nella quarta riga), `oow = 1 / c.z`, `x = c.x * oow * hpc + xoffset`,
`y = c.y * oow * vpc + yoffset` (hpc, vpc, xoffset, yoffset nel renderer `[0xee5be0]`, +0 / +4 / +0x1c / +0x20).
Se l'rhw dei vertici e' quell'`oow` (i valori registrati, 0,002-0,003 = 330-500 unita' dalla telecamera, tornano),
nello shader dei vertici si torna indietro senza aiuto del client:

    c.z = 1 / rhw;  c.x = (x - xoffset) * c.z / hpc;  c.y = (y - yoffset) * c.z / vpc
    mondo = c * V^-1        (l'inversa il client la tiene gia' in [CView + 0xc8])

Basta mandare allo shader, una volta per fotogramma, l'inversa e i 4 numeri della proiezione (telecamera.cpp li
legge gia'). Per gli sprite i 4 angoli hanno lo stesso rhw: la posizione cade su un piano davanti al personaggio,
va bene per illuminarlo. **Da verificare in gioco** (prova A sotto).

## 3. Le luci nei file delle mappe (letto con `rsw_luci.py`)

- RSW 2.1 (quasi tutte le mappe di data.grf): dopo intestazione, nomi dei file, acqua, **luce globale** (longitudine,
  latitudine, diffusa RGB, ambiente RGB, opacita' delle ombre) e terreno, gli oggetti: 1 modello, **2 luce**, 3 suono,
  4 effetto. Luce = nome (80), posizione (3 float, centro della mappa = 0, y negativa verso l'alto), **colore RGB in
  float 0-1** (mediana 0,3), **raggio** (mediana 70 unita' = 7 celle). Pochi valori rotti (raggi enormi): da scartare.
- 793 RSW letti (145 di versioni piu' nuove, da aggiungere): **530 con luci, 263 senza**. Moltissime nei dungeon e
  negli interni (schg_dun01 1138, le torri 835, arug_dun01 673, gl_church 190, pay_dun00 67, gef_dun01 84).
- **Le citta' classiche non hanno luci**: prontera, geffen, payon, morocc, alberta, aldebaran, yuno, glast_01 = 0
  (comodo 393, niflheim 103, xmas 164, einbroch 64 si'). Per i lampioni di Prontera le luci le mettiamo noi.
- I lampioni pero' sono **modelli** riconoscibili nell'RSW: prontera ha 61 `프론테라\휘장가로등.rsm` (lampione con
  stendardo), glast_01 22 `글래스트_외부등.rsm`, pay_dun00 13 bracieri `페이욘\화로.rsm` (+ 10 effetti 47 = fuoco).
  Una tabella nostra "modello -> luce (colore, raggio, altezza)" accende da sola tutti i lampioni di quel tipo in
  ogni mappa; un file nostro per le luci messe a mano dove serve.

## 4. Fatto finora (08/12/2026, branch `luci-mappe`)

- **A. Prova di verifica**: griglia del mondo e cerchi sulle luci (`[motore] luci_prova = 1` in projectnt_diagnosi.ini).
  Provata da Simone: la griglia resta ferma sul terreno girando e zoomando, i conti della posizione sono giusti.
- **B. Luci puntiformi** (commit a3d10493d): luci dell'RSW + fuochi (effetti 47) sommati nello shader su modelli e
  sprite, sul terreno solo i fuochi; voce Display > Map lights (forza, luce sul terreno). Funziona, FPS uguali.
- **C. Lampioni e torce** (prototipo): `luci_mappe.py` -> `projectnt_luci.txt` (modello -> luce, effetti, luci a
  mano), letto dalla DLL all'avvio. Risultato visto da Simone: a Prontera tutto "bruciato" (61 lampioni che sommano
  luce su un selciato gia' chiaro). Sommare luce sopra la scena gia' illuminata da Gravity non basta.

### Come disegna il mondo il client 2022 (diario del motore, 08/12/2026)

Tutti i disegni del mondo hanno lo stesso formato di vertici (0x1C4: XYZRHW, diffuse, specular, 1 texture) e l'alpha
test acceso; **niente lightmap in una seconda fase** (diversamente da quanto pensato al punto 1). Si distinguono cosi':
- **terreno**: opaco (blend spento) a strisce di triangoli (TRIANGLESTRIP), texture 256x256, scrive la z;
- **modelli**: opachi a liste di triangoli (TRIANGLELIST), texture di misure diverse, scrivono la z;
- **sprite** (personaggi, mostri, ombre a disco): trasparenza 5/6 a strisce, quasi sempre senza scrivere la z;
- **effetti**: 9/2 o 5/2 (si sommano), senza scrivere la z.

**Lightmap del terreno (diario 3a, 09/12/2026, `[motore] luci_diario = 1`, Simone con /lightmap a Prontera e pay_dun00):**
con /lightmap acceso il terreno (opaco a strisce, 256x256) ha nella **fase 1** una texture 256x256 (l'atlante della
lightmap) con COLOROP **18 = MODULATEALPHA_ADDCOLOR**, arg1 = texture: `colore = lightmap.rgb + lightmap.a * terreno`.
L'alfa sono le ombre (a Prontera le ombre degli edifici), l'rgb la luce colorata (i cerchi di pay_dun00). Con
/lightmap spento la fase 1 e' spenta (op 1). Il buio dei dungeon sta nei colori dei vertici del terreno (pay_dun00:
FF211616-FF676767; Prontera FFD2D2C8-FFFFFFFF). Il 9/2 a strisce su texture 128x128 di Prontera non e' la lightmap
(c'e' anche con /lightmap spento): probabilmente l'acqua. Il terreno arriva **un quadrato per disegno** (4 vertici,
~26.000 disegni al secondo): raggrupparli e' un guadagno di FPS sicuro (fase 5).
Con le luci accese lo shader pesa le due parti con le voci Painted shadows (100%) e Painted glow (30%).

## 5. Il risultato che vogliamo (Simone, 08/12/2026)

Come "Legends of Old Prontera" (video del diario #2, guardato fotogramma per fotogramma) o MyRO:
- **di giorno**: niente aloni dei lampioni, ma **ombre vere e nette** del sole (edifici, alberi, personaggi);
- **di notte e nei dungeon**: scena scura, le luci fanno **pozze piccole** intorno a torce, bracieri e lampioni
  (anche sul terreno), il resto resta scuro: e' il contrasto che fa l'effetto;
- ogni mappa tiene il suo umore: luce globale dell'RSW (direzione, diffusa, ambiente);
- **i lampioni delle citta' contano solo di notte** (decisione di Simone); torce e bracieri sempre;
- voce Classic / New come ora, piu' qualita' (ombre basse/medie/alte) per i PC deboli.

## 6. Tabella di marcia (ogni fase provata da Simone; se una non riesce ci si ferma li')

1. **Passata finale delle luci.** Mentre il client disegna, oltre al colore il motore scrive in una seconda
   immagine la posizione nel mondo e il tipo di ogni pixel (terreno, modello, sprite; effetti e interfaccia esclusi).
   A fine fotogramma un solo shader su tutto lo schermo applica le luci, con un limite (niente "bruciato": le luci
   vicine si mescolano invece di sommarsi all'infinito). Le luci del passo B passano li'. Prova: stesso aspetto dei
   dungeon di adesso, Prontera non piu' bruciata, FPS uguali.
2. **Giorno e notte.** La DLL sa se e' notte (stato EFST_SKE che manda il server con la notte di rAthena, gia' usato
   da "Hide the night") e se la mappa e' un dungeon/interno (luce globale scura). Lampioni accesi solo di notte (con
   un'accensione graduale); torce e bracieri sempre. La notte la fa il nostro motore (scena piu' scura e fredda) al
   posto del velo rosa del client.
   **Fatta il 09/12/2026 (provata da Simone a Prontera con @night/@day; pay_dun00 uguale a prima).** Come funziona:
   - `pacchetti.cpp`: 0x0196 / 0x043F / 0x0983 con stato EFST_SKE (160) -> `motore_notte()`; col motore New il
     pacchetto non arriva al client. Entrando in mappa la notte si azzera (il server la rimanda se c'e').
   - `motore_luci.cpp`: valore della notte che sfuma in 3 s (regola.w); righe `N` di projectnt_luci.txt = lampioni
     solo di notte (colore per il valore della notte); luci di Gravity con fuoco = -1 (non sul terreno), le nostre
     anche sul terreno; di notte la forza sul terreno sale fino al 100%. Con Map lights spenta resta la notte, senza luci.
   - `motore_dispositivo.cpp`: la passata si fa appena finisce il mondo (primo disegno con rhw fuori da 0-0,05 **e z
     spento**, dal 09/12/2026, vedi fase 5; `luci_prima_interfaccia` con una copia del fotogramma); info.w = 1: la notte scurisce
     anche i pixel senza tipo (cielo). Senza interfaccia resta alla presentazione. Con luci_debug il diario dice
     quante passate prima dell'interfaccia e quanti disegni del mondo arrivano dopo (resterebbero chiari).
   - shader: `c * (lerp(1, NOTTE, notte) + 1 - exp(-l))`, NOTTE = (0,36, 0,40, 0,62).
   Limite: cambiando motore di notte il client riceve la notte solo al prossimo cambio giorno/notte.
3. **Luce della mappa nostra.** Normali ricavate dalla posizione nel mondo (ogni triangolo di RO e' piatto: bastano
   le derivate dello shader); luce del sole dalla direzione dell'RSW. Sul terreno si separa la texture dalla lightmap
   di Gravity (sono due fasi diverse), cosi' la luce del terreno la decidiamo noi; la lightmap resta come ombra morbida
   di base (occlusione) con un peso regolabile.
   **3a-3d fatti (09/12/2026, provati da Simone):**
   - 3a: lightmap trovata (vedi "Lightmap del terreno" sopra), voci Painted shadows / Painted glow.
   - 3b: normali dalle derivate della posizione nel mondo (`ps`), girate verso la telecamera; nella seconda immagine
     y = tipo * 65536 + normale in ottaedro (8 + 8 bit). Tipi: 1 terreno, 2 modelli, 3 sprite (con la trasparenza).
     Vista `luci_debug = 4`.
   - 3c: `luci()` pesa ogni luce con la normale (AVVOLGE 0,35). Sprite come cilindri ritti: per gli sprite (4 vertici
     a strisce, `varie2.x`) il vertex shader da' 0/1 ai vertici pari/dispari, il pixel shader lo rigira con `ddx` se
     lo sprite e' specchiato (prima meta' degli sprite aveva il lato invertito), `normale_sprite` ne fa una normale.
   - 3d: luce globale dell'RSW (lon, lat, diffusa, ambiente; solo RSW 2.1) letta all'apertura della mappa; gli sprite
     prendono ambiente + 60% della diffusa (Gravity li disegna sempre a piena luce: nei dungeon "brillavano"). Voce
     Characters in map light. Lon/lat pronte per le ombre del sole (fase 4).
   - Le cime nere dei pilastri di pay_dun00 sono cosi' anche in Gravity (verificato da Simone).
   - Alone giallo-rosso dei bracieri (fatto 09/12/2026, provato da Simone): disegno di Gravity steso sul terreno,
     4 vertici, texture 64x64, diffuse FFF34D con alfa 1E-23 che tremola (diario `luci_diario = 2`, `diario_stesi`).
     Riconosciuto in DrawPrimitive (`alone_ora` -> `varie2.y`), alfa scalata dalla voce Fire halo (predefinito 30%).
4. **Ombre del sole.** **4a fatto (09/12/2026, provato da Simone: -3 FPS al 60%):** mappa delle ombre 2048x2048 (D32),
   proiezione ortografica dal sole centrata sul punto guardato, larga quanto il terreno visibile (a gradini di 32,
   centro agganciato ai texel). Direzione: verso il sole = (cos lon sin lat, -cos lat, sin lon sin lat) con lon + 180
   gradi (verificato a Prontera contro le ombre dipinte; `[motore] sole_giro` 0-7 per le prove). Forza = voce Sun
   shadows * diffusa / (diffusa + ambiente) * (1 - notte), solo sulle facce rivolte al sole; vista `luci_debug = 5`.
   I modelli (opachi, liste di triangoli) si **ricordano nel mondo** per tutta la mappa (ogni 6 fotogrammi, chiave =
   vertici a mezza unita'), perche' il client manda solo quelli inquadrati. Scorciatoia: da sostituire (4c) con i
   modelli letti dall'RSW + file .rsm all'ingresso nella mappa. 4b: ombre di personaggi e mostri.
   **4b fatto (09/12/2026, provato da Simone):** gli sprite del client 2022 sono rettangoli ritti nel mondo; ogni pezzo
   va al personaggio piu' vicino della lista del client (CWorld + 0x10, std::list: nodo [+0] successivo, [+8] attore;
   piedi in [attore + 0x10/0x14/0x18]) e diventa un cartoncino girato verso il sole e imperniato sui piedi (altezza dei
   piedi nell'immagine: dove il raggio telecamera -> piedi attraversa lo sprite), in una seconda mappa che gli sprite
   non leggono. Fumo ed effetti senza personaggio fanno ombra da dove sono. Ombre a disco di Gravity tolte (prima: una
   texture stesa a terra sotto almeno due personaggi nello stesso fotogramma; dalla fase 5 lo dice il client, vedi sotto). Camminando il piede alzato lascia un piccolo
   spazio (giusto); provato a ricavare i piedi dallo sprite per chi cammina: l'ombra "galleggiava", tolto.
   **4c fatto (09/12/2026, provato da Simone a Prontera, prt_fild08, prt_fild07):** `tools/projectnt/dll/ombre_modelli.cpp`
   legge all'apertura dell'RSW tutti i modelli (letti con CFile) e li porta nel mondo. Verificato coi triangoli del
   client (`luci_diario = 4` -> `projectnt_ombre_visti.bin`, confronto in Python): RSM 1.x come roBrowser (95,6%
   uguali, il resto insegne animate: qui la prima posa); RSM 2.2/2.3 = S(1, -1, 1) * catena (T(pos) * mat3) * v,
   senza centratura (100%). Istanza = T(pos) * Rz * Rx * Ry * S. RSW 2.2-2.6: build (1 byte, dalla 2.5 4 + 1), acqua
   nel GND dalla 2.6, un byte in piu' nei modelli dalla 2.6 build 186. Texture: solo la trasparenza (A8). Se un modello
   non si legge resta anche la raccolta di quelli inquadrati.
   **4d fatto (09/12/2026, commit 8bcca517d e 8e035956d, provato da Simone):**
   - Ombre dei fuochi (bracieri, torce, lampioni): mappe a cubo per i fuochi piu' vicini (8 posti), da modelli e
     personaggi; voce Display > Map lights > Fire shadows. Niente sole nei dungeon e negli interni (`al_chiuso`, dal
     nome della mappa: l'RSW ha una direzione del sole anche li').
   - Pezzi dei personaggi misurati sullo schermo rispetto ai piedi veri e con la grandezza vera in pixel (lo zoom non
     allunga le ombre, le ali restano attaccate alla testa).
   - **Di chi e' ogni pezzo lo dice il client** (`ombre_attori.cpp`): il Render (vtable[3]) di ogni classe di attore
     e' sostituito nella vtable (CPc/CPlayer 0x832df0, CNpc 0x82b4e0, CGameActor 0x74f920, CSkill 0x8a0490, CItem
     0x8179d0); durante il Render ogni gruppo che passa da CRenderer::AddRP (0x4e60c0) segna "primo vertice -> attore".
     Il motore riconosce il pezzo dal primo vertice (DrawScene manda gli stessi float). Prima si stimava dal
     personaggio piu' vicino e due personaggi sulla stessa cella si scambiavano le ali.
   - `ProjectNT.exe` Large Address Aware (`crea_eseguibile.py`): oltre i 2 GB il driver NVIDIA si chiudeva con
     0xc0000005 (misurati 2268 MB); diario della memoria nel log ogni 60 s. Lightmap forzata col motore nuovo.
   Prima idea: Ogni fotogramma i triangoli del mondo (gia' riportati nel mondo dallo shader) si ridisegnano
   visti dal sole in una mappa delle ombre; la passata finale scurisce i pixel in ombra. Gli sprite (personaggi,
   mostri, alberi a sprite) fanno ombra come rettangoli ritti. E' la parte piu' difficile e piu' importante per il giorno.
5. **Pozze di luce e rifiniture.** Luci sul terreno anche di notte (pozze), tabella completa di torce, candele e
   lampade dei dungeon, luci a mano dove serve, nebbia regolabile, qualita' delle ombre (voce), misura degli FPS con
   l'obiettivo di MyRO (~160 FPS).
   **Prima parte fatta (09/12/2026, commit 8d3b00c4c, provata da Simone in prt_sewb1, pay_dun00, Prontera):**
   - **Effetti con la loro luce.** Tutto quello che il client disegna dentro il Render di CRagEffect / CEffectPrim /
     CEffect / CSkill (struttura `Dentro` in `effetti_opacita.cpp`) e' segnato come effetto (`g_contesto = 2` in
     `ombre_attori.cpp`, attore `PNT_PEZZO_EFFETTO`; il piu' interno vince). Il disegno manda `varie2.z` e lo shader
     scrive tipo 0 nella seconda immagine: la passata delle luci non tocca le fiamme (prima la fiamma dei bracieri
     delle fogne usciva verdastra, presa dalla luce blu della mappa).
   - **Luce vera.** I fuochi si sommano senza tetto e solo alla fine si va piano verso il bianco:
     `x0 = saturate(c * base * amb); c = x0 + (1 - x0) * (1 - exp(-(c * l) / max(1 - x0, 1e-3)))`. Dove non arriva
     luce il pixel resta identico. Light strength predefinita 200% (scelta di Simone), massimo 400%. La voce Light
     color (colore verso il bianco) vale solo per gli sprite: terreno e modelli prendono il colore vero della fiamma.
   - **Ombre dei fuochi:** tolto il salto dei pezzi vicini al fuoco (ora fanno ombra tutto il braciere e la gabbia);
     l'origine dell'ombra e' il punto della luce.
   - **Terreno come ostacolo per le ombre dei fuochi** (`ombre_modelli.cpp`, `terreno_da_gnd`): il nome del GND sta
     nell'intestazione dell'RSW (offset 6 + (v >= 2.5 ? 5 : v >= 2.2 ? 1 : 0) + 40). GND GRGN 1.x: w, h, zoom,
     texture, lightmap, tessere (40 byte), celle da 28 byte (4 altezze, tessera sopra, davanti, destra). Mondo:
     x = gx * zoom - w * zoom / 2, z = gz * zoom - h * zoom / 2 (verificato in Python: 1295 modelli su 1304 di
     Prontera e 38 su 38 di pay_dun00 poggiano sul terreno). Pavimenti piatti uniti per riga, muri solo se hanno la
     tessera; al massimo ~190.000 vertici (moc_fild12). Gruppo a parte `solo_fuochi`: il sole lo salta (il terreno
     lo ombreggia gia' Gravity). Senza, la luce del braciere passava attraverso il pavimento fino all'acqua di sotto.
   - **Righe S di projectnt_luci.txt** (`EFFETTI_SU_MODELLI` in `luci_mappe.py`): la fiamma che sta esattamente sopra
     un modello (stessa x e z nell'RSW, entro mezza unita') ha la luce a un'altezza sua. Bracieri a gabbia delle
     fogne (`내부소품\지하등1.rsm`, alti 20, fiamma a 8 dalla base): con la luce a 8 sopra la fiamma (16) stava dentro la
     gabbia e le sbarre facevano ombre lunghissime; a 24 dalla base (scelto da Simone dopo la prova a 32). Effetti 47
     per modello: prt_sewb1/4 gabbia, pay_dun00/01 `페이욘\화로.rsm` (14), gl_cas01 `오크화로.rsm` (131),
     moc_pryd01 `피라밋횃불.rsm` (5).
   - **Ombre del sole** predefinite 96% (80% + 20%, Simone). Le ombre dei fuochi non si scuriscono in piu' (provato un
     +20% sulla luce della mappa vicino ai fuochi e una voce "Dungeon darkness": scartati da Simone).
   - **Sprite = rettangolo trasparente di 4 vertici ritto nel mondo** (`rettangolo_ritto`, stesso controllo delle
     ombre dei personaggi). L'acqua arriva una cella per disegno (4 vertici, texture 128x128, blend 5/6): contava come
     sprite e prendeva la luce "a cilindro" cella per cella, a strisce. NON con "4 angoli alla stessa profondita'":
     gli sprite del client 2022 non sono girati verso la telecamera (provato: personaggi gialli vicino al fuoco e
     bordo bianco, perche' i pixel semitrasparenti del contorno diventavano superficie). Superfici trasparenti:
     pieno con alfa >= 0,1; sprite con alfa >= 0,5.
   - **Passata partita a meta' scena** (lampi dell'acqua delle fogne; indizio di Simone: nel lampo le Flapping Angel
     Wings sparivano dall'ombra). Il diario (`luci: passata partita presto`, al massimo 30 righe) ha trovato
     l'innesco: un rettangolo del mondo schiacciato da Gravity contro il limite vicino alla telecamera (rhw 0,0999,
     z acceso, texture 256x256), preso per interfaccia (rhw fisso 0,1); acqua e ali disegnate dopo restavano fuori.
     Ora interfaccia = rhw fuori dal mondo **e** z spento.
   - **Dischetto di Gravity** riconosciuto dal personaggio che lo disegna: rettangolo steso a terra (dislivello < 1)
     disegnato dentro il Render di un attore (non effetto) = suo dischetto, non si disegna. La statistica sulla texture
     (`e_disco`) resta solo senza agganci: da sola cambiava idea ogni tanto (4 volte in pochi minuti nel log). Diario
     ogni 10 s (20 righe): migliaia di dischetti di personaggi, "altro" fino a ~40.000 al secondo vicino all'acqua.
     Col motore nuovo il dischetto non si disegna **mai**, neanche al buio (Simone: al buio e' giusto che non ci sia
     niente). Provata un'ombra di contatto morbida al suo posto (macchia grande quanto il dischetto, solo sulla luce
     della mappa, voce Contact shadow): "sembra sporcizia sotto il personaggio", tolta.
   - **Fuochi senza ombra spenti** (commit 4ce2bd17c): un fuoco nostro illumina solo con la sua ombra pronta (slot -2
     nello shader = non illumina). Prima i fuochi oltre gli 8 piu' vicini, e per qualche fotogramma ogni fuoco che
     riceveva un posto nuovo, passavano i muri. La comparsa di 0,4 s e' della luce, non dell'ombra; un posto passa a
     un altro fuoco solo quando la luce del suo e' spenta. Con piu' di 8 fuochi vicini i piu' lontani dal punto
     guardato restano spenti (se si nota: 12 posti, ~50 MB di memoria video in piu').
   - **Bracieri di Payon** (`페이욘\화로.rsm`): conca larga 5,6 col bordo a 8,7 da terra, punto della fiamma 4 SOTTO
     il terreno; la luce a 4 da terra stava sotto il bordo e i raggi d'ombra arrivavano al raggio della luce. Riga S
     38,7 (x scala 0,62 = 24 sopra la fiamma = 20 da terra, scelto da Simone). A pay_dun00 3 bracieri su 13 non hanno
     la fiamma nemmeno in Gravity.
   Ombre doppie a pay_dun00: controllate da Simone il 09/12/2026, a posto.
   - **Tabella completa delle luci (09/12/2026, provata da Simone mappa per mappa):** `luci_mappe.py` ->
     `projectnt_luci.txt` nel client (cp949). Righe:
     - `P opzioni dx dy dz r g b raggio modello`: punto di luce su un modello, in unita' del modello dal centro della
       base (centro x/z, y piu' bassa), y in giu'; la DLL applica scala, poi rotazioni Y, X, Z come BrowEdit (Juno a
       posto). Opzioni: 1 tremola, 2 solo di notte, 4 senza ombra. Piu' righe P per lo stesso modello = piu' luci.
       In `luci_mappe.py`: `TIPI` (colore, raggio, opzioni) e `MODELLI` (tipo + punti: "auto" = centro delle facce
       chiare e calde della texture, frazione dell'altezza, o (dx, altezza, dz)).
     - `E effetto altezza r g b raggio tremola`: luce degli effetti (47 fiamma, 690 torce nuove).
     - `S effetto altezza modello`: la fiamma sopra quel modello ha la luce ad "altezza" (unita' del modello, per la
       scala y) sopra la BASE del modello. Dalla base e non dalla fiamma: lo stesso braciere ha la fiamma a quote
       diverse nelle varie mappe. `SM mappa effetto altezza modello` = solo in quella mappa (vince su S).
     - `L mappa x y z r g b raggio tremola`: luci a mano. (Le vecchie righe M/N non esistono piu'.)
   - **Luci senza ombra** (opzione 4: candele, lampadine, lanterne fitte come le 200 di Comodo o le 79 di Amatsu):
     illuminano sempre, senza posto d'ombra (`g_luci_senza_ombra`). Le altre con raggio >= 4 vogliono uno degli 8
     posti e restano spente senza.
   - **La lampada non fa ombra alla sua luce:** ogni vertice delle ombre porta l'indice dell'oggetto dell'RSW
     (`OMBRE_FLOAT` = 6 float, -1 = terreno); nell'ombra di una riga P il modello stesso sparisce (vs_ombra_punto).
     Prima: "eliche" girevoli di Juno proiettate enormi, rombo scuro sotto i lampioni di Rachel, strisce dal paralume
     a Lighthalzen. I bracieri a gabbia (righe S) invece fanno ombra (scelta di Simone, fogne di Prontera).
   - **Mappe notturne di Gravity** (`notte_di_gravity`: comodo, niflheim, nif_fild01/02, xmas): niente sole, luci
     "solo di notte" sempre accese.
   - **Tetto morbido delle luci sovrapposte** (`ps_luci`, `LUCE_TETTO = 1.4`): la luce piu' forte resta intera, le
     altre si aggiungono sempre meno fino al tetto (file di lampioni di Lighthalzen e Rachel: strada bianca). Con il
     tetto su tutta la somma l'ombra della gabbia nelle fogne si schiariva (luce del fuoco vicino compressa).
   - **Ombre dei personaggi non troppo lunghe** (10/12/2026, `OMBRA_LUNGA` = 1,5): una lampada all'altezza della testa
     (bancarelle di Rachel, 13 da terra) fa un'ombra lunghissima, e alzarla la manda sopra il telo, che la copre. La
     luce resta dov'e' e si abbassa il cartoncino dell'ombra, fuoco per fuoco (`ombre_sprite_costruisci`).
   - **Altre correzioni del 10/12/2026:** `luci_mappe.py` applica la rotazione interna dei modelli (lanterne di Glast
     Heim: luce al piede); il terreno si legge anche oltre 4 MB (Lighthalzen, ein_dun01, abbey01: non fermava la luce
     dei fuochi); aeronavi al chiuso; i vasi di um_in non sono bracieri. Lampioni di Prontera lasciati a meta' palo. (Poi portati in cima, vedi sotto.)
   - **Luci piccole con l'ombra dei personaggi** (10/12/2026, opzione 4): prendono i posti lasciati liberi dai fuochi e
     disegnano solo personaggi e mostri (`PostoPunto::piccola`, `punto_forza` negativa nello shader): castello di
     Prontera, torre di Geffen. Comodo: 5-6 FPS in meno su 165 (Simone).
   - **Al chiuso** (10/12/2026): oltre alla nostra lista vale `data\indoorrswtable.txt` di Gravity (que_ba); i lampioni
     "solo di notte" al chiuso sono sempre accesi, tranne Juperos (ra_san05).
   - **Fiamme sotto il pavimento** (10/12/2026, que_ba): la luce di una fiamma fino a 12 sotto il terreno si rimette
     sopra (`terreno_altezze_da_rsw`).
   - **Strato degli effetti** (10/12/2026, prova dell'amico con AMD): magie e fiamme non vanno piu' nella scena ma in una
     terza immagine (`tex_eff`, `SV_Target2`: rgb = luce, alfa = quanto copre) che `ps_luci` mette sopra la scena gia'
     illuminata. Prima di notte diventavano macchie blu (scena sbiancata e poi scurita in blocco). Niente ombra dagli effetti.
   - **Ombra dei pezzi ruotati** (10/12/2026, antenne che dondolano): `su` dello sprite senza la parte di lato, se no
     l'ombra del pezzo usciva piu' alta e staccata dalla testa. **Lampioni di Prontera**: in cima (53,5), x1,1 (era 1,4: troppo, Simone), raggio 100.
   - **Particelle** (lato < `PARTICELLA` = 3, non di un personaggio: neve di Lutie): niente ombra e luce propria come
     gli effetti (di notte diventavano dischi blu scuri).
   - Valori scelti da Simone: lampioni elettrici di Rachel e Lighthalzen al 60% (`lampione_el_tenue`), Rachel 10 sopra
     i globi, Einbroch +5, Lutie +4, Niflheim +8, lampadari di Glast Heim x1,25 raggio 95, candele piu' forti, torce
     di Comodo a 27 dalla base, bracieri di gl_cas01 a 22, Clock Tower (SM c_tower1) 32 x 0,74, torce di c_tower4 a
     26, bracieri cinesi di lou_dun03 +22 sopra le braci. Comandi @warp per le prove: si ricavano da cella =
     pos / 5 + meta' della mappa (x e z dell'RSW, verificato sul GAT).
   - Quadrati scuri a terra a Comodo (10/12/2026): nei quadrati storti del GND la diagonale dei nostri triangoli era
     quella sbagliata (0-3 invece di 1-2, quella del client): al centro il terreno delle ombre stava ~1,2 unita' sopra
     quello disegnato. `[motore] luci_debug = 6` colora le ombre dei fuochi: rosso modelli e terreno, verde sprite,
     blu = il pixel e' uno sprite.
   - **Voce Shadow quality** (11/12/2026, provata da Simone: Low "ottimo"): High come prima; Medium = bordi netti
     (1 confronto invece di 9) nelle ombre dei fuochi e solo i 4 fuochi piu' vicini fanno l'ombra dei personaggi; Low =
     anche il sole con un campione solo e 2 fuochi. Per tutti: gli sprite si disegnano solo nelle facce del cubo che
     toccano (`facce_toccate`) e a telecamera ferma la mappa del sole degli edifici non si rifa'. Misura sul PC di
     Simone (RTX 4070 Ti, vsync, 165 FPS): ombre 0,02-0,17 ms di CPU, passata delle luci 1,2-2,4 ms di GPU.
6. **Dopo:** RSW piu' nuovi (2.2+), luci che si muovono (skill, Fire Wall), e il resto del loro elenco (movimento
   interpolato sopra i 60 Hz, sprite caricati in un thread a parte) come progetti a parte.

Rischi: il client disegna alcune cose gia' "spostate" (ombre a disco, effetti): vanno riconosciute ed escluse dalla
mappa delle ombre; costo della mappa delle ombre (si misura, voce di qualita'); ordine di disegno con trasparenze
(sprite e acqua) nella seconda immagine.

### 12/12/2026: mappe RSW 1.9, voce Fog, ombre dipinte nei dungeon (branch `nebbia-rsw19`, provato da Simone)
- RSW 1.9 (solo `moc_pryd03` e `alb_ship`): come la 2.1, ma i suoni (oggetti 3) sono 188 byte invece di 192
  (`RswStruttura::suono`). Prima le due mappe non si leggevano: niente luci del motore.
- Voce Display > Map lights > Fog (0-100%, predefinito 100): quanta nebbia di Gravity resta. Vale solo con la nebbia
  del client accesa (`/fog`), che e' spenta per molti giocatori.
- Il dischetto tornava nelle mappe senza sole e senza fuochi con l'ombra: il Render degli attori si agganciava solo
  costruendo le ombre. Ora si aggancia ogni mezzo secondo in BeginScene.
- `alb_ship` al chiuso (niente sole) e luci di Gravity bianche appena calde (`luci_bianche`): l'arancione stonava col verde.
- **Ombre dipinte** (`ombre_dipinte` in motore_luci.cpp: `gef_dun01`, `moc_pryd03`, lista di Simone): dungeon dove con
  Painted Shadows e' piu' bello. Torna il sole (solo scurisce, nella direzione con cui Gravity ha dipinto) e le luci di
  Gravity fanno l'ombra di personaggi e mostri come le luci piccole (`g_ombre_gravita`). L'ombra parte da 70 unita'
  sopra il terreno sotto la luce (`OMBRA_GRAVITA_ALTA`; le luci stanno a ~10: ombre che crescevano e calavano; 90:
  minuscole). Nello shader il "buio" di una luce di Gravity con l'ombra toglie anche il cerchio dipinto.
- Crash una volta in `nvwgf2um.dll` / `NvMemMapStorage.dll` (cache degli shader del driver NVIDIA) a gef_dun01 dopo il
  cambio degli shader; non riprodotto.

### 12/12/2026: luci delle skill a terra (branch `luci-skill`, provato da Simone con tutte le skill)
- Le aree a terra (CSkill nella lista del CWorld + 0x20, posizione a +0x10, id a +0x3f8; tipo UNT_* dal pacchetto
  0x9ca, `pnt_unita_tipo` in effetti_opacita.cpp) accendono luci piccole (`luci_aree`, tabella `TIPI_AREA` in
  motore_luci.cpp): celle vicine dello stesso tipo = una luce al centro, piu' larga. Gravitation Field non fa luce
  (Simone: e' gravita'). Sanctuary piu' tenue.
- Le luci delle aree prendono i posti delle ombre prima dei fuochi (al massimo 2, `AREE_POSTI` in ombre_punti): in
  pay_dun00 restavano senza posto o senza ombre degli sprite.
- Sprite con la luce quasi sotto i piedi (Basilica): nello shader la direzione conta sempre meno entro 25 unita'
  (prima il prete al centro restava scuro).
- Ombre con la luce bassa: provati e scartati l'ombra alzata di 70 (minuscole), un tetto all'ingrandimento (sparivano
  di colpo) e l'ombra stesa a terra (meno bella). Le vere cause del gonfiarsi:
  - l'altezza del personaggio cambiava a ogni fotogramma dell'animazione: ora e' il massimo dell'ultimo ciclo (due
    finestre di 1 s, `ALTO_FINESTRA`);
  - la scala dello zoom si prendeva dal pezzo piu' alto, e le ali animate (Flapping Angel Wings) hanno una scala
    propria nell'ACT: ora e' la mediana di tutti i pezzi di tutti i personaggi (lo zoom e' uguale per tutti);
  - con lo zoom il client allunga gli sprite solo in altezza (misurato: +24% in altezza, larghezza uguale): la scala
    vale solo per l'altezza (prima l'ombra del sole si snelliva zoomando).

### 12/12/2026: Sight e Ruwach (branch `luci-spiriti`, provato da Simone)
- Gospel e Violent Gale circa il 25% meno forti (`TIPI_AREA`).
- Lo spirito non e' un'area: e' un'animazione (CRagEffect) che il client lancia di continuo con LaunchEffect finche'
  dura lo stato. Sight = effetto 22, nuova ogni ~1,6 s, dura 270 fotogrammi (4,3 s); Ruwach = 33, ogni ~1,2 s,
  200 fotogrammi. Contatore a +0x178, durata a +0x17c. Fotogrammi 0-22 fermo, poi gira; Sight torna nello stesso
  punto ogni 72 fotogrammi, Ruwach ogni ~93,5. Il giro e' centrato ~10 unita' davanti ai piedi (raggio ~14).
- Uno spirito solo (`effetti_opacita.cpp`, `GIRI`): resta la prima animazione e prima della fine il contatore torna
  indietro di giri interi; le copie finiscono subito (OnProcess = 0) e dicono solo che lo stato c'e' ancora.
- I pezzi li disegnano i CEffectPrim figli (+0x140 = CRagEffect), non il Render del CRagEffect. Mentre ne disegnano
  uno, AddRP raccoglie i vertici: il centro, riportato nel mondo, va a `luci_spirito` (motore_luci.cpp).
- Due pezzi per spirito, stesso blend (5/6): lo spirito e, 10-20 unita' piu' in basso, la sua ombra di Gravity. Con
  il motore New e Map lights accese l'ombra non si disegna (sotto una luce non ci va un'ombra scura).
- Luce: una per personaggio e skill, una cella piu' vicina al centro del giro (media lenta della posizione dello
  spirito rispetto ai piedi: tirandola verso i piedi si fermava a ogni giro). Niente ombre dei personaggi (luce troppo
  vicina e sempre in movimento: ombre enormi che ruotano, e la mappa delle ombre da rifare a ogni fotogramma).
- Scartato: seguire tutte le animazioni (la luce saltava fra le copie e lampeggiava forte: pericoloso).

### 13/12/2026: luci delle skill che non lasciano un'area a terra (branch `luci-spiriti`, provato da Simone)

Fire Bolt, Lightning Bolt, Thunderstorm, Sightrasher, Meteor Storm, Jupitel Thunder, Lord of Vermilion, Holy Light,
Grand Cross, Exploding Dragon e Lightning Jolt del Ninja (`PNT_LUCE_SKILL | id` in `TIPI_AREA` di motore_luci.cpp;
tolte su richiesta di Simone Storm Gust, Ice Wall, Heaven's Drive, Cold Bolt, Magnum Break e Fire Ball).
- Gli effetti nati per una di queste skill prendono la sua luce (`g_luce_ctx` in effetti_opacita.cpp): gestori dei
  pacchetti 0x117/0x115/0x1de/0x9cb, CDummyEffectLauncher, OnProcess del padre (figli), aree a terra (CSkill),
  CGameActor::SendMsg del personaggio che ha usato o subito la skill da poco (Holy Light, i fulmini di Lightning Bolt
  sul mostro: ogni colpo con la luce la tiene viva per altri 1,5 s).
- La luce sta **dove l'effetto si disegna**: mentre l'oggetto si disegna (CRagEffect::Render, CEffectPrim, metodo 4
  dei CEffect/CEZ2STREffect, CSkill::Render) AddRP raccoglie i vertici del mondo con alfa >= 16 e il centro torna nel
  mondo con `pnt_schermo_mondo`. La posizione scritta negli oggetti non serve: negli STR (Meteor, LoV) +0x10 non e'
  la posizione, e il CRagEffect di Jupitel sta su chi lancia. Gli effetti vivi ma trasparenti non fanno luce
  (Grand Cross restava acceso ~10 s).
- Thunderstorm, Lightning Bolt ed Exploding Dragon creano un effetto "lanciatore" che disegna da solo dentro
  CRagEffect::Render (non coi CEffectPrim): per questo anche li' c'e' la raccolta.
- La luce di un effetto si toglie nel distruttore (~CRagEffect), altrimenti un effetto nuovo allo stesso indirizzo
  la ereditava.
- Tutti gli effetti di tipo CRagEffect nascono in LaunchEffect (0x74bf80): il costruttore 0x6d7b70 ha due chiamate,
  entrambe li' dentro.
- Niente ombre per queste luci (si muovono e durano poco: ombre che saltano e costo per fotogramma).

### 13/12/2026: velocita' delle animazioni uguale a ogni FPS (branch `luci-spiriti`, provato da Simone)

A 165 FPS Heal (e altri) duravano meno. Il client conta i tick di gioco del fotogramma (~62 al secondo: 0x90d4b0,
risultato scritto in [0x113bd44] a 0x7796c8). CRagEffect::OnProcess (0x6f85c0) fa avanzare quasi tutti i tipi di
effetto solo con almeno un tick (0x6f8625), ma i tipi che l'interruttore su [effetto + 0x168] manda a 0x6f86a6
avanzano a ogni fotogramma (+1 al contatore +0x178 a 0x6f8a79): misura del 13/12/2026, 165 passi al secondo invece
di 62. Sotto i 62 FPS invece tutti facevano un passo per fotogramma anche con due tick (piu' lenti).
`mio_process` (effetti_opacita.cpp) chiama OnProcess una volta per tick (niente se il fotogramma non ne ha, al massimo
4): stessa velocita' a ogni FPS, disegno sempre a ogni fotogramma. Gli effetti STR (CEZ2STREffect) avanzavano gia' a
tick (~62/s misurati).

### 13/12/2026: luci delle skill piu' deboli di giorno (provato da Simone)

Le luci delle skill (Fire Wall, Meteor, Sight, ...: `Luce.unita != 0`) seguono la luminosita' della scena:
luminanza(Ambient) + luminanza(Diffuse) dell'RSW (`forza_luci_skill` in motore_luci.cpp). Fino a 0,75
(`SCENA_SCURA`: pay_dun00, orcsdun, gl_sew) piena forza; da 1,30 (`SCENA_CHIARA`: campi e citta') un quarto
(`FORZA_GIORNO`); in mezzo una via di mezzo (ra_san di Rachel 1,04 = circa 60%, Odin 1,20 = circa 40%).
All'aperto la notte del server riporta la forza al 100% con la stessa sfumatura; nelle mappe chiuse la notte
non cambia nulla. Le luci della mappa (fuochi, torce, lampioni) non cambiano.

### 13/12/2026: drop, ombre dipinte automatiche, lampioni accesi (branch `motore-drop-dipinte-lampioni`, da provare)
- **Ombre dei drop.** Gli oggetti a terra (CItem, vtable 0xd34fb8, ctor 0x817650) stanno nella lista CWorld + 0x18
  (riempita in 0x7c0d4c insieme a quella di tutti gli oggetti, + 8), non in quella dei personaggi (+ 0x10). I loro
  pezzi restavano senza attore e l'ombra era il rettangolo com'e' nel mondo, spostato verso la telecamera: staccata
  dall'oggetto (screenshot di Simone, jellopy ed Empty Bottle). Ora `leggi_attori_seh` aggiunge anche i CItem: il
  Render di CItem si aggancia e ogni drop ha la sua ombra ai piedi, come un personaggio. Costo: un rettangolo per drop.
- **Ombre dipinte automatiche** (Simone: "a tutti i dungeon che le hanno"). Immagini dall'alto della parte "ombra"
  della lightmap di 190 dungeon: quasi tutti hanno le ombre di un sole con una direzione. `altezze_da_gnd` misura la
  parte del terreno in ombra (texel < 200 dei 6x6 interni delle celle in alto, `TerrenoAltezze::ombra`);
  `ombre_dipinte` = al chiuso e almeno `OMBRE_DIPINTE_MIN` (2%). Sotto: mag_dun01 0%, pay_dun01 0,5%, alde_dun01
  1,1%, pay_dun02 1,3%; gef_dun01 32%, pay_dun00 6,7%, moc_pryd03 100%. Lista `no[]` per togliere a mano una mappa.
  Il log dice per ogni mappa la percentuale e se il sole torna. Il GND ora si legge per ogni mappa (una volta).
- **Lampioni accesi di notte.** Nessun cambio di modello: `Mondo::vetri` (max 16, i piu' vicini) = punto e forza delle
  luci "solo di notte" accese. Nella passata finale `vetro_acceso`: pixel dei modelli a meno di `VETRO_RAGGIO` (9)
  dalla lampada, chiari e caldi nel colore di Gravity, non scuriti dalla notte e un po' piu' luminosi; `alone_lampade`:
  bagliore morbido sullo schermo (raggio `ALONE_RAGGIO` 14 nel mondo), nascosto se un pixel sta davanti alla lampada.
  Voce Display > Map lights > Street lamp glow (0-100%, predefinito 100).
- Prima prova di Simone (13/12/2026): dungeon con le ombre dipinte "mi piacciono tantissimo"; alone dei lampioni si'.
  Correzioni: (1) ombra dei drop minuscola: lo sprite di un oggetto ha il centro sulla cella, meta' stava sotto terra;
  per i drop l'altezza parte dal fondo dello sprite (`g_sp_basso`, `g_attori_drop`). (2) A Prontera un lato della
  lampada era piu' luminoso, anche di giorno: Gravity ombreggia i modelli col suo sole. Il vetro ora si decide nel
  disegno del modello (`vetro_acceso` in `ps`) guardando la texel della texture, non il colore ombreggiato; i pixel
  accesi hanno tipo 4 nella seconda immagine e la passata finale non li tocca.
- Seconda prova (13/12/2026): ombre dei drop belle, ma appena caduti staccate per qualche secondo; lampione di
  Prontera ancora con un lato piu' chiaro. **Vetri riconosciuti dalla texture:** il palo e la traversa di Prontera
  sono chiari quanto il vetro e a pochi passi, la sola distanza non bastava. `luci_mappe.py` scrive righe
  `V <texture>` (texture con facce luminose tutte entro `VETRO_DISTANZA` dalla lampada: Prontera d-side.bmp, poi
  st_obga.bmp, whi_garodung copy.bmp, LT_OB01.bmp). La DLL legge il gestore delle texture del client (0xee5d28,
  std::map nome -> CTexture; CTexture [+0xc] superficie, [+0x20] nome) quando cambia il numero di texture
  (`aggiorna_vetri`) e segna i disegni con quelle superfici (`varie2[3]`). Il vetro prende il colore della texture
  portato a luminosita' alta, uguale su tutti i lati. `projectnt_luci.txt` va rigenerato anche nel client stabile e
  distribuito col patcher insieme alla DLL.
- Diario dei drop: `[motore] luci_diario = 6` in projectnt_diagnosi.ini, ogni 2 s "ombre drop: ..." nel log
  (drop, pezzi di drop, pezzi senza gruppo per vtable di chi li ha disegnati).
- Terza e quarta prova (13/12/2026): il vetro non cambiava mai perche' in `ps` `o.c = c` era scritto prima di
  `vetro_acceso` (ora si riscrive `o.c.rgb`). Distanza dal punto della lampada solo in orizzontale (l'altezza del punto
  P puo' essere spostata rispetto al vetro). Soglia del vetro `smoothstep(0.45, 0.65)` sulla luminosita' del texel
  (cornici fino a ~0,45, vetro 0,7-0,9). Approvato da Simone a Prontera.
- Lampioni con piu' lanterne ("auto" con l'opzione 2): un punto per lanterna (facce luminose entro
  `LANTERNA_DISTANZA` = 6), cosi' anche le lanterne laterali hanno luce, alone e vetro (`외부소품\가로등01.rsm` della
  fontana di Prontera, 3 lanterne, vetro `pron-lamp1.bmp`; `리히타르젠\가로등05.rsm`, 2). Le altre lampade "auto"
  (lampadari, candele) restano con un punto solo: divise prendevano 10-17 luci.
- Ombre dei mostri che muoiono: il client li disegna fuori dal loro Render (pezzi con attore 0, 40-50 per qualche
  secondo dopo ogni uccisione, diario 6). Prima restavano rettangoli staccati; ora i pezzi senza attore vicini
  (entro 6) diventano un gruppo finto (puntatore < 0x10000) con i piedi al punto piu' basso, come i drop.

### 13/12/2026: movimento interpolato sopra i 60 Hz (studio, niente da cambiare)
Misurato con un diario a fotogrammi (posizione del proprio personaggio e della vista a ogni fotogramma, 165 FPS):
- il client conta tick di gioco fissi (0x90d4b0, ~62 al secondo, [0x113bd44]); nel ciclo principale (0x7796e3) per
  ogni tick chiama 0x980290, il mondo 0x65e060, 0x659130 e la vista; senza tick chiama comunque il mondo e la vista.
  I tick costano meno di 0,02 ms: non sono loro a pesare;
- il personaggio si muove a OGNI fotogramma in base al tempo (passi multipli di 1/30 di unita' = timeGetTime a 1 ms),
  la telecamera la segue a ogni fotogramma: il movimento e' gia' "interpolato", non legato ai tick come in Legends of
  Old Prontera;
- i fotogrammi partono a intervalli irregolari (3-9 ms, media 6,06), per l'attesa della presentazione (lavoro del
  client ~3 ms regolare). L'errore di posizione che ne viene e' ~0,07 unita' (mezzo pixel a 1440p): non si vede.
  Provato il ritmo con l'oggetto di attesa di DXGI (IDXGISwapChain2, 2 e 1 fotogrammi in coda): stessi intervalli
  alternati, nessuna differenza per Simone, FPS uguali. Tolto.
