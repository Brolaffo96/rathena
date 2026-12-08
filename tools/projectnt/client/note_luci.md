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

## 4. Piano proposto (a passi, ognuno provato da Simone, sempre dietro l'interruttore Classic/New)

**A. Prova di verifica (piccola).** `[motore] luci_prova = 1` in projectnt_diagnosi.ini: lo shader colora il mondo con
una griglia a ogni cella (5 unita') ricavata dalla posizione ricostruita e disegna un cerchio colorato dove l'RSW
mette ogni luce. Se la griglia resta incollata al terreno girando/zoomando e i cerchi cadono su torce e bracieri
(pay_dun00, gef_dun01), formula e coordinate sono giuste. Serve sapere la mappa: si aggancia l'apertura
`data\<mappa>.rsw` (CFile::Open, gia' agganciato da canzoni.cpp) e si legge l'RSW con CFile come le icone.

**B. Luci puntiformi.** Per ogni fotogramma le luci piu' vicine al punto guardato (al massimo 32, scelte sulla CPU)
nel buffer di costanti; nello shader dei pixel `colore += texture * somma(colore_luce * attenuazione(distanza/raggio))`
su **modelli e sprite** (sul terreno sono gia' nella lightmap: al massimo un poco, da provare). Interfaccia ed effetti
mai. Voce in Project NT Settings (Display): Map lights Off / On + intensita'. Misura degli FPS (obiettivo: nessun
calo visibile; ispirarsi a MyRO).

**C. Lampioni e torce delle citta'.** Tabella modello -> luce (lampioni di Prontera, Glast Heim, bracieri...) e
luci a mano, in un file nostro letto dalla DLL (distribuito col patcher). Luce che tremola per fuochi e torce.

**D. Dopo:** notte (ambiente piu' scuro quando le luci contano), ombre dinamiche, RSW piu' nuovi.

Rischi: l'rhw potrebbe non essere `1/c.z` per tutto (si vede subito nella prova A); il client potrebbe disegnare
qualche modello con coordinate gia' "spostate" (es. ombre); costo per pixel su PC deboli (si misura, voce spegnibile).
