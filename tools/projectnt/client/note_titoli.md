# Titoli nel client 2022-04-06: appunti di reverse engineering (01/12/2026)

## Come arriva il titolo
- Il server (rAthena) manda `title_id` nel pacchetto del nome (ZC_ACK_REQNAMEALL2, 0x0A30) e alla scelta del titolo
  (ZC_ACK_CHANGE_TITLE, 0x0A2F). Il titolo si sceglie nella scheda "Title" della finestra dell'equipaggiamento.
- Il testo viene da Lua: `GetTitleString(id)` (stringa a 0xd3dcc0, chiamata in 0x87eff0) che legge `title_tbl` in
  `data\luafiles514\lua files\datainfo\titletable.lub`. Gli id ufficiali vanno da 1000 in su.
- La lista degli achievement della finestra e' `SystemEN/achievements.lub` (`achievement_tbl`: title, content
  summary/details, resource = obiettivi, reward = { item, title, buff }, score, group, major/minor).

## Dove si disegna
- 0x535ad0: compone il nome sopra i personaggi (anche i mostri: icone montype_boss/mvp). Le righe sono un
  vettore di std::string in `[ebp-0x350]`; 0x507790 = push_back che SPOSTA la stringa (la svuota).
- Struttura del nome in `edi` (std::string MSVC da 0x18 byte: testo/puntatore +0, lunghezza +0x10, capacita' +0x14):
  +0x04 nome, +0x1c, +0x34, +0x4c (party, gilda, posizione), **+0x64 titolo** (riempito in 0x7f6900 e simili
  da 0x76eb10 = dati del nome per AID).
- Originale: se il titolo non e' vuoto, `"[%s] %s"` (0xd184b8, a 0x535f52) -> "[Titolo] Nome" sulla stessa riga.
- `patch_titolo.py`: nello spazio 0x535f2f-0x535f96 copia il titolo in una stringa temporanea (`[ebp-0x334]`,
  assign 0x478110, distruttore 0x4771c0) e la aggiunge come riga a se', prima del nome.

## Showname type 1 e type 2
- Il byte `[0x12269e4]` sceglie il modo: 0 = type 2 (`/showname`, dettagliato: nome (party), gilda [posizione],
  font piccolo, righe allineate a sinistra), 1 = type 1 (predefinito: riga facoltativa [edi+0x7c], titolo della
  gilda, nome; centrate, font normale). Il ramo del type 1 parte a 0x535be6 ed esce senza usare il titolo:
  `patch_titolo.py` lo aggancia li' (codice in .xdiff +0x500) e aggiunge il titolo come prima riga.
- 0x535ad0 e' il metodo 6 di due tabelle virtuali (0xd16f60, 0xd32460). 0x536900 (simile) non lo usa nessuno.

## Righe centrate
- Classi della finestra del nome: `UINameBalloonText` (vtable 0xd16f60) e `UIVerticalNameBalloonText` (0xd32460);
  metodo 6 = 0x535ad0 (righe), metodo 17 = disegno (0x52db80 / 0x52ebf0), metodo 51 = riga singola (0x536730).
- 0x52db80 disegnava tutte le righe dallo stesso bordo (x = ebx, dopo l'eventuale emblema) e centrava solo la
  finestra. `patch_titolo.py` aggancia `mov ecx,edi; push ebx; call 0xa96890` (0x52dd8f) e calcola
  x = ebx + ([edi+0x14] larghezza finestra - ebx - larghezza testo) / 2, con 0xa92350 = larghezza del testo
  (testo, lunghezza, 0, altezza font [0xec0264], tipo font [0x12269e5], 0). Codice in .xdiff +0x580.

## Per gli stili (progetto con la DLL)
- Font, colore e decorazioni per titolo: servira' agganciare il disegno delle righe del nome (dopo 0x535ad0), non
  solo il loro testo. Da studiare insieme ai settings.
