# Gravitation Field e Quagmire a Prontera

Protocollo `prontera-2x-on-v1`, strumenti `1.0`. Usa la stessa macchina, lo stesso personaggio e la stessa scena per A (controllo) e B (candidato). Registra ogni differenza. Una sola persona coordina l'accesso su SPECTRE o MWCH. Conferma per la sessione il client, le azioni, i consumabili, gli eventuali viaggi e la pulizia consentiti. Fermati se cambia il perimetro o l'utente riprende il controllo. Solo l'utente inserisce le credenziali.

## Build

Dalla radice del repository, con Python 3.12 o successivo, Visual Studio 2022, Windows SDK e il prompt x86 Native Tools, esegui

```bat
python tools/projectnt/fingerprint.py
python tools/projectnt/dll/tests/verify.py --export .scratch/build01
```

L'impronta confronta i byte del diff dei file tracciati rispetto a HEAD. Verifica anche lo stesso commit con `git rev-parse HEAD`. Sull'altro PC passa `--expect HASH` a `fingerprint.py`. La verifica della DLL usa una cartella temporanea. Con Visual Studio 18 su SPECTRE aggiungi `--toolset v145` alla verifica.

## Prima di aprire il gioco

Usa Python 3.12+ dalla radice. Trasferisci insieme script, pacchetto e guida. Controlla la revisione sorgente, l'impronta del diff e gli SHA-256 attesi anche a destinazione. La revisione da sola non identifica le modifiche locali. Il manifest lega revisione, binari, modalità, versione dello strumento e profilo. Per ogni prova scegli una cartella privata nuova fuori da Git. Non includere in Git configurazioni locali, binari, archivi, tracce, immagini, ricevute o dati di accesso.

```powershell
$cli = 'tools/projectnt/benchmark.py'
$run = Join-Path $env:LOCALAPPDATA 'NT-run-01'
# $original, $dll, $hashDll, $hashExe e $revision provengono dalla verifica precedente.
python -B $cli prepare $run $original $dll --expected $hashDll --exe $hashExe --revision $revision --mode acceptance --release
```

Conserva il valore `seal` separatamente. Usa hash minuscoli. La copia richiede spazio per i file più 1 GiB di riserva. Non riutilizzare una copia parziale. Mantieni l'originale chiuso e invariato. Configura solo `client/projectnt_diagnosi.ini` nella copia, sezione `[motore]`, `d3d11=1`, `vsync=0`. Avvia manualmente la copia come utente normale. Verifica i controlli e completa l'accesso a dimensioni native. Solo dopo applica la scala 2×.

## Verifica della scena

In `run.json` registra i dati effettivi. Usa JSON UTF-8, tick QPC assoluti interi positivi dello stesso PC e `frequency` in tick al secondo da QueryPerformanceFrequency. In PowerShell su Windows usa `[Diagnostics.Stopwatch]::Frequency`. Non mescolare secondi, tick e tempi di codifica.

- Copia i campi di `manifest.json`. Aggiungi `start` (inizio sessione), `pid`, `cpu`, `gpu`, `frequency`, `hz` dello schermo, `probes`, `recording` e `metrics`. Per acceptance e cold servono Release, sonde e registrazione disattivate e `metrics="PresentMon-v1-QPC"`.
- Usa i campi esatti di `SCENE` in [protocol.py](../benchmark/protocol.py). Sono `resolution="896x504"`, `scale=2`, `window="1792x1008"`, `minimap=true`, `location="Prontera 151,179"`, `chat="open-empty"`, `d3d11=true` e `vsync=false`. Registra in `scene_hash` lo SHA-256 del riferimento privato verificato per posizione, orientamento, zoom e personaggio.
- In `observed.json` il coordinatore registra separatamente i campi della scena, `scene_hash pid exe dll cpu gpu frequency hz`, i booleani `native_login isolated foreground human_input useskill recording`, l'elenco `interruptions` e gli interi `sp gems`. Verifica sullo schermo coordinate, minimappa **visibile**, camera di riferimento, chat aperta e vuota, permessi e risorse. Non dedurre i valori dal profilo. Occorrono almeno 8 Blue Gemstone per acceptance o stability e 100 SP disponibili per ogni G5. Ricontrolla anche gli SP per Q2 prima di inviare.
- Esegui `python -B $cli preflight $run --live` e torna subito in gioco. Dopo 6 s Windows verifica primo piano, PID, assenza di input recente, area client fisica, frequenza QPC, INI e percorsi e hash dei binari caricati. Senza `--live` verifica solo i dati forniti. Il programma non legge chat o credenziali. Le osservazioni di scena e l'assenza di registrazione restano responsabilità dell'operatore.

## Acceptance

1. Sullo stesso PID calibra da zero GQGQ con `@useskill 484 5 self` e `@useskill 92 2 self`. Annota solo il QPC di Invio, senza registrare i tasti. Usa LastPresentTime di DXGI per l'ultimo fotogramma senza campo e il primo con il campo sul terreno. Ignora tempi nulli. In `calibration.json` salva quattro oggetti in un array con `code enter previous visible recovered`. La distanza tra le immagini deve essere al massimo 20 ms. Conferma scadenza e recupero dopo almeno 10 s dalla comparsa prima del comando successivo. Esegui `python -B $cli calibrate $run` per i due ritardi mediani in tick. Ripeti se cambiano tempi di lancio o scena.
2. Spegni la registrazione. Con PresentMon 1.10 raccogli due tracce a riposo separate di 6 s, prima `reference.csv`, poi `idle.csv`, dopo la calibrazione. Usa metriche v1 e lo stesso PID per `fields.csv`. Esempio per la prima acquisizione con $gameId già verificato, da un coordinatore che lascia il gioco in primo piano.

```powershell
& $presentmon -process_id $gameId -qpc_time -no_top -timed 6 -terminate_after_timed -terminate_on_proc_exit -output_file (Join-Path $run reference.csv)
```

Conserva `ProcessID SwapChainAddress SyncInterval PresentFlags msBetweenPresents AllowsTearing PresentMode QPCTime`. Presentazione costante, SyncInterval, flags e tearing a zero. Entrambi i valori di riposo devono superare 1,05 × Hz e il secondo deve rientrare nel ±5% del primo. Questo non esclude limiti superiori. Prima dei lanci verifica le tracce con `python -B $cli preflight $run --idle`.

3. Inizia `fields.csv` almeno 6 s prima del primo Invio. Alterna sei coppie GQ complete. Attendi la scadenza, il recupero del suolo e almeno 10 s dalla comparsa prima di inviare il comando successivo. Continua la traccia per almeno 2 s dopo l'ultima scadenza. Se perdi un lancio o il focus, conserva i dati incompleti a parte e ricomincia.
4. In `events.json` registra in ordine 12 oggetti con `spell` (Gravitation o Quagmire), `enter`, `mark` (Invio più ritardo calibrato), `visible expired recovered` e `active_pixels expired_pixels recovered_pixels`. Usa tre campioni indipendenti del terreno rispetto allo sfondo, soglia 14 come nella prova visiva. Il primo va preso dopo +3,52 s e prima di +8 s, con almeno 1000 pixel attivi. Alla scadenza (da +9 s per G e +10 s per Q) e al recupero richiedi al massimo 300 pixel. Nessuna acquisizione nella finestra misurata. Il nome della magia da solo non basta. Accettazione e creazione sono inferite, la comparsa è stimata, la presenza successiva è osservata.
5. Esegui `python -B $cli acceptance $run`. Conserva `casts.csv` e `summary.json` con hash degli ingressi. Confronta con `python -B $cli compare $runA $runB`. Esamina sempre le differenze di condizioni, presentazione e riposo prima di interpretare i delta B meno A.

Per ogni lancio usa da +0,5 a +3,5 s, estremo destro escluso. FPS = 1000 / media dei millisecondi tra presentazioni, p99 al rango arrotondato per eccesso. Confronta le mediane per magia. Obiettivo a regime raggiunto se G perde al massimo il 2% degli FPS di Q e il suo p99 supera Q di al massimo 0,2 ms. Riporta a parte il massimo tra −50 e +450 ms e la mediana delle differenze G−Q per coppia, obiettivo indicativo +0,5 ms. Controlla la sensibilità spostando la stima di ±20 ms. L'avvio resta separato dal verdetto a regime.

## Altre modalità

Prepara una nuova copia con il relativo `--mode`, poi esegui `python -B $cli NOME $run` sostituendo NOME con la modalità. Ogni rapporto usa i propri ingressi e produce `summary.json`.

- **cold**. Primo G5 su processo nuovo, prima di qualsiasi calibrazione. Fornisci `cold.csv` e `cold.json` con `first=true`, `code="G"`, `enter previous visible pixels`. Usa il primo campo osservato. Non mescolare con la serie a caldo.
- **diagnostic**. Dichiara `probes=true`, ometti `--release` per build strumentate e registra in `counters.json` una mappa di nomi con unità e misure interne non negative. Non usare per l'accettazione.
- **visual**. Solo ritagli privati RGB24 435 × 337 del terreno a risoluzione interna, senza UI. Salva lo sfondo in `idle.rgb` e i campioni in `frames/<tick>.rgb` a intervalli di massimo 100 ms, includendo fondo e almeno mezzo secondo di coda. Usa la stessa area e la stessa magia per A e B. `compare` allinea sulla prima comparsa, applica maschere a personaggio e nome, confronta pixel oltre 7/14/28, intensità integrata, lati, bordi e residui. Esamina le finestre da 0,5 s con perdita di almeno 25% alla soglia 14 e quelle senza corrispondenza. Completa anche il controllo umano.

| Fase | Gravitation A | Gravitation B | Quagmire A | Quagmire B |
|---|---|---|---|---|
| Prima comparsa | | | | |
| Metà durata | | | | |
| Ultimo fotogramma visibile | | | | |
| Suolo dopo la scomparsa | | | | |

In B Gravitation Field è volutamente meno fitto. Confronta pietra e ghiaccio anche ai bordi, trasparenza sul pavimento, estensione, tagli, durata e residui. Verifica separatamente il comportamento in gioco. Se un dettaglio è illeggibile, lascialo da verificare.

## Stabilità e ripresa

In modalità `stability` esegui otto cicli con un lancio per magia e un viaggio autorizzato a Geffen e ritorno. Quattro partenze a campi scaduti, due con G attiva e due con Q attiva. Usa `@warp geffen 119 59` e `@warp prontera 151 179`. Conferma ogni arrivo, controlla i residui al ritorno e ripristina la scena. Riserva 7 s iniziali a riposo e 9 s finali a scena stabilizzata per ciclo.

Il coordinatore locale usa [session.py](../benchmark/session.py). Lo strumento non avvia il gioco, non effettua il login e non invia tasti. Collega le osservazioni del PC e i due metodi di acquisizione al coordinatore. Esempio dal percorso `tools/projectnt` con `root` di tipo Path e dati verificati.

```python
from benchmark.session import Journal, session_id
plan = "GQWP" * 4 + "GWPQ" * 2 + "GQWP" * 2
journal = Journal(root / "journal.json", plan, session_id(meta), meta["frequency"])
journal.resume(tick, "DXGI", idle_pixels=background, scene_hash=reference,
               foreground=foreground, human_input=human_input)
```

- Ricontrolla focus, PID e input a ogni azione. Passa `foreground` e `human_input` a ogni `step(tick, fase, ...)`. Registra `typing` con `code empty` e per le magie `clear resources`, poi `typed`, `sending` con `verified` prima di Invio, `submitted` con `enter` e `confirmed` con `pixels` o `map`. Conferma al tick osservato. In caso di pausa riparti dal file dopo il controllo della scena. Prima di sending puoi usare `cleared` solo dopo aver verificato la chat vuota. Da sending in poi mai reinviare. Recupera un Invio precedente solo con ricevuta indipendente e `receipt=True`. In caso di dubbio scarta la prova.
- `capture` accetta funzioni per orologio, DXGI, GDI, validazione del ritaglio e controllo input. Verifica dimensioni, riferimento e freschezza. Dopo timeout o fotogramma errato il ripiego GDI lascia la sessione in pausa fino a nuova verifica esplicita. Non riempire i buchi.
- In `cycles.json` salva un array di otto oggetti con tick `start G Q geffen prontera end` delle conferme, `departure` (expired, G o Q), `G_pixels Q_pixels return_pixels`. In `samples.json` salva righe JSON in un unico array, ciascuna `[tick, private_bytes, working_set_bytes, handles, threads]`, almeno una al secondo. Il rapporto incrocia il giornale, conserva segmenti e pause, segnala intervalli oltre 1,5 s, picchi e differenze rispetto ai primi 7 s. Controlla crescita persistente e arresti anomali. Una prova breve non esclude perdite lente.

## Chiusura e test offline

Chiudi normalmente il client e verifica gli originali con `python -B $cli verify $run --seal $seal`. Questo mostra anche i byte duplicati. Solo se autorizzato, aggiungi `--reclaim` su Windows a client chiusi per rimuovere gli archivi GRF identici della sola copia verificata. Non trasferire ricevute, percorsi privati o immagini. Confronta gli hash degli ingressi sanitizzati e dei risultati sui due PC.

La CLI storica `check`, `capture` e `report` resta esplorativa. Usa `--help` per i parametri. Ctrl+F8 alla comparsa sul terreno fornisce solo marcatori manuali approssimativi, senza misura del picco. Non convertire una serie manuale in acceptance.

```powershell
python -B tools/projectnt/test_benchmark.py
python -B -m unittest discover -s tools/projectnt/benchmark/tests -v
```
