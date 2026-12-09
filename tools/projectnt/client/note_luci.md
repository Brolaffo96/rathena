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
   - `motore_dispositivo.cpp`: la passata si fa appena finisce il mondo (primo disegno con rhw fuori da 0-0,05 o
     primo pezzo 2D piccolo, `luci_prima_interfaccia` con una copia del fotogramma); info.w = 1: la notte scurisce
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
   non leggono. Fumo ed effetti senza personaggio fanno ombra da dove sono. Ombre a disco di Gravity tolte (una texture
   stesa a terra sotto almeno due personaggi nello stesso fotogramma). Camminando il piede alzato lascia un piccolo
   spazio (giusto); provato a ricavare i piedi dallo sprite per chi cammina: l'ombra "galleggiava", tolto.
   **4c fatto (09/12/2026, provato da Simone a Prontera, prt_fild08, prt_fild07):** `tools/projectnt/dll/ombre_modelli.cpp`
   legge all'apertura dell'RSW tutti i modelli (letti con CFile) e li porta nel mondo. Verificato coi triangoli del
   client (`luci_diario = 4` -> `projectnt_ombre_visti.bin`, confronto in Python): RSM 1.x come roBrowser (95,6%
   uguali, il resto insegne animate: qui la prima posa); RSM 2.2/2.3 = S(1, -1, 1) * catena (T(pos) * mat3) * v,
   senza centratura (100%). Istanza = T(pos) * Rz * Rx * Ry * S. RSW 2.2-2.6: build (1 byte, dalla 2.5 4 + 1), acqua
   nel GND dalla 2.6, un byte in piu' nei modelli dalla 2.6 build 186. Texture: solo la trasparenza (A8). Se un modello
   non si legge resta anche la raccolta di quelli inquadrati.
   Prima idea: Ogni fotogramma i triangoli del mondo (gia' riportati nel mondo dallo shader) si ridisegnano
   visti dal sole in una mappa delle ombre; la passata finale scurisce i pixel in ombra. Gli sprite (personaggi,
   mostri, alberi a sprite) fanno ombra come rettangoli ritti. E' la parte piu' difficile e piu' importante per il giorno.
5. **Pozze di luce e rifiniture.** Luci sul terreno anche di notte (pozze), tabella completa di torce, candele e
   lampade dei dungeon, luci a mano dove serve, nebbia regolabile, qualita' delle ombre (voce), misura degli FPS con
   l'obiettivo di MyRO (~160 FPS).
6. **Dopo:** RSW piu' nuovi (2.2+), luci che si muovono (skill, Fire Wall), e il resto del loro elenco (movimento
   interpolato sopra i 60 Hz, sprite caricati in un thread a parte) come progetti a parte.

Rischi: il client disegna alcune cose gia' "spostate" (ombre a disco, effetti): vanno riconosciute ed escluse dalla
mappa delle ombre; costo della mappa delle ombre (si misura, voce di qualita'); ordine di disegno con trasparenze
(sprite e acqua) nella seconda immagine.
