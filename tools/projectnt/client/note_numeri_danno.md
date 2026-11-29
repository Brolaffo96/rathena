# Numeri di danno nel client 2022 (2022-04-06_Ragexe): appunti di reverse engineering

Obiettivo (Simone, 29/11/2026): con la Evolved Sidewinder, quando un doppio colpo e' critico il server manda
`DMG_MULTI_HIT_CRITICAL` (tipo 13). Il client disegna i due colpi con lo stile del critico (stella rossa), ma il
**totale** che sale sopra il mostro resta con le cifre gialle del combo. Vogliamo il totale con lo stile del critico.

Prova fatta: con `DMG_CRITICAL` il client mostra un solo numero da critico, senza animazione del doppio colpo.
Prima di questa prova il manichino non aveva `DamageMotion`: senza, il client non mostra lo stile del critico
(rathena/rathena#6639). Ora lo ha (`tools/projectnt/campo_addestramento.py`).

Indirizzi nell'eseguibile **originale** (`C:/ProjectNT/Client2022/2022-04-06_Ragexe_1648707856.exe`, image base 0x400000).
Gli strumenti usati: Python con `pefile` e `capstone` (script di lavoro nello scratchpad, non nel repository).

| Cosa | Indirizzo | Note |
| --- | --- | --- |
| Grafica dei numeri | stringhe `이팩트\숫자.spr` 0xd32584, `.act` 0xd32574 | un solo file per tutti gli stili; lo stile e' l'azione dell'.act |
| `CNumEffect` | vtable 0xd35ba4, costruttore 0x829040 | creato solo in 0x7763b0 (numeri fino a 9999, una cifra per oggetto) |
| `CMsgEffect` | vtable 0xd3e1b8, costruttore 0x89aa00 | effetti di testo e numeri |
| `CMsgEffect::SendMsg` | 0x8a1110 | msg 0x16 = inizializza: `[ebp+0x14]` -> +0x184 (valore), `[ebp+0x1c]` -> +0x1a8 (tipo). Per i tipi 0x0D-0x16 (tabella 0x8a1894/0x8a18a4) carica `숫자` e mette l'azione in +0x3c (0..11) |
| Smistatore dei messaggi dell'attore | 0x751c70 | grande switch; i numeri di danno passano da 0x751fdc -> `call 0x767010` |
| Creatore dei numeri di danno | 0x767010 | parametri: (?, valore, ?, **tipo**). Se tipo == 0x16 cancella i numeri 0x16 gia' presenti sull'attore: e' il **totale del combo** |
| Creatore di numeri con tipo | 0x7752b0 | usato per messaggi di stato (tipi 2, 3, 6-10, 0x0D, 0x35, 0x45) |

| Messaggio "numero di danno" all'attore | msg **0x58** (caso 0x751f38 dello smistatore, tabelle 0x75bdec/0x75bc98) | parametri: valore, colore ARGB, tipo |
| Gestore del danno ricevuto | msg 0x1A, 0x27, 0x5D, 0x5E, 0x6F, 0x81, 0x84, 0x94 -> 0x752f91 | decide tipi e colori dei numeri (0x7536f6-0x753915) |
| Colpo critico | msg **0x94** (ramo 0x7537d8) | manda 0x5C (stella), poi 0x58 tipo 0x10 giallo, poi il totale |
| Stella rossa del critico | msg **0x5C** -> 0x7752b0 con tipo **0x0C** | effetto separato, nel punto del mostro |
| Totale del combo | 0x58 con tipo **0x16** (0x753911) | colore in `[ebp-0x100]`; nel ramo critico e' la costante **0xFFFFFF00** (giallo) a 0x753841 |
| Tipi di numero | 0x0E normale (bianco, rosso se colpito tu), 0x10 numero del critico, 0x15 colpi del combo, 0x16 totale | 0x0E/0x10/0x15/0x16 usano lo stesso codice di disegno (0x8a140e); 0x16 cambia solo la posizione |

Opzioni discusse con Simone (29/11/2026):
- A) totale rosso per i doppi critici: cambiare la costante a 0x753841 (solo ramo critico). Pochi byte.
- B) stella dietro il totale: serve codice nuovo nell'eseguibile (stella che segue il totale). Lungo e incerto.

Prossimi passi:
1. Trovare dove il client, ricevendo ZC_NOTIFY_ACT con tipo 13, manda all'attore il messaggio del totale (tipo
   0x16) e quello dei singoli colpi critici (con la stella).
2. Capire come nasce la stella rossa del critico: un'azione diversa di `숫자.act` o un effetto separato.
3. Patch: per il tipo 13 creare il totale con lo stile del critico (o aggiungere la stella dietro al totale).
   Va applicata in `crea_eseguibile.py` dopo WARP, come la correzione del font, cercando i byte e non gli indirizzi.

## Patch fatta (29/11/2026): opzione B, `patch_doppio_critico.py`

Applicata da `crea_eseguibile.py` dopo WARP (cerca i byte, si puo' rilanciare).
1. Il colore del totale nel ramo del critico passa da 0xFFFFFF00 a 0xFFFFFF01 (a 0x753841): a vista uguale, ma fa da segnale.
2. A 0x7671c2 (dentro 0x767010, prima del ciclo delle cifre) c'e' un salto al codice nuovo, nello spazio libero
   in fondo a `.text`. La VirtualSize di `.text` e' allargata per coprirlo. Se il tipo e' 0x16 e il colore e' 0xFFFFFF01, il codice:
   - crea la stella come il messaggio 0x5C: `0x7752b0(0x0C, attore+0x10, 0, 1)`, poi `0x761be0` (lista attore+0x3b4)
     e SendMsg 0x32;
   - le da' i valori del totale: tipo 0x16 in +0x1a8, posizione dell'attore con y-27 (+0x14 e +0x190),
     tempo in +0x8c, scala 0,5 in +0x50.
   La stella si muove come le cifre e viene tolta con il totale.
Firma nel codice nuovo: `PNTCRIT1`.
