# Project NT: come contribuire

Questo file è per chi entra nel gruppo per sviluppare. Leggilo tutto prima di cominciare.
Se lavori con un assistente AI (ChatGPT, Claude, ecc.), **incollagli questo file all'inizio di ogni lavoro**.

## Il progetto in breve

- Server privato di Ragnarok Online basato su **rAthena** (questo repository è un fork di rathena/rathena).
- Modalità **Pre-Renewal** (`#define PRERE` in `src/custom/defines_pre.hpp`), client 2022-04-06 (`PACKETVER 20220406`).
- Stile: base Pre-Renewal, con alcune cose del Renewal portate e ribilanciate. Livelli massimi: base 99, job 70.
- Si sviluppa su **Windows**: Visual Studio 2022, `rAthena.sln`, configurazione **Release / x64**; database MariaDB.
- Il repository è **pubblico**: tutto quello che metti su Git lo può leggere chiunque.

## Regole che non si discutono

1. **Mai password su Git**: né nei file, né nei messaggi di commit, né nelle pull request.
   `conf/import/` è escluso da Git apposta (contiene le credenziali del database).
2. **Mai file del client di Gravity su Git**: GRF, sprite, mappe, texture, suoni, eseguibili del gioco.
   Gli script che lavorano sul client li leggono dalla cartella del client sul tuo PC.
3. **Mai backup del database su Git.**
4. **Non si lavora mai su `master`.** Ogni lavoro ha il suo branch e arriva su `master` solo con una pull request
   approvata.
5. **Prima di cominciare un lavoro, chiedi.** Così due persone non fanno la stessa cosa e sai se è già stato deciso
   qualcosa.

## Dove vanno le modifiche

Si cambiano le cartelle di import e custom, **mai i file originali di rAthena** (così gli aggiornamenti di rAthena
restano facili).

| Cosa | Dove |
| --- | --- |
| Regole e rate | `conf/import/battle_conf.txt` (non è su Git: scrivi nella pull request cosa va aggiunto) |
| Oggetti e carte | `db/import/item_db.yml` |
| Mostri | `db/import/mob_db.yml` |
| Skill | `db/import/skill_db.yml` |
| Achievement | `db/import/achievement_db.yml` (i nostri id partono da 800001) |
| NPC, quest, spawn | `npc/custom/projectnt/` + una riga in `npc/scripts_custom.conf` |
| C++ del server | `src/custom/` (file `projectnt_*.hpp` / `.cpp`) |
| DLL del client (C++) | `tools/projectnt/dll/` |
| Strumenti (Python) | `tools/projectnt/` |

**C++ del server:** modifiche piccole e isolate. Il codice nuovo va nei file `src/custom/projectnt_*`. Nei file originali
(`battle.cpp`, `skill.cpp`, `party.cpp`, ...) solo poche righe che chiamano il nostro codice, ognuna con un commento
`// Project NT: ...` che spiega perché. Le meccaniche del Renewal esistono già nel codice nei blocchi
`#ifdef RENEWAL`: si parte da lì, non da zero.

**Attenzione con gli assistenti AI:** spesso conoscono una versione vecchia di rAthena e propongono file che non
esistono più (`item_db.txt`, `mob_db.txt`, `skill_db.txt`) o funzioni cambiate. Il riferimento è **sempre il codice
di questo repository**: prima di scrivere, cerca come è fatta oggi la cosa simile più vicina e copiane lo stile.

## Come si lavora con Git (GitHub Desktop)

1. **Aggiorna `master`**: Current branch `master` > **Fetch origin** > **Pull origin**.
2. **Crea il branch**: Current branch > **New branch**, partendo da `master`. Nome corto e chiaro, in minuscolo con i
   trattini: `generatore-missioni`, `party-stesso-account`.
3. **Lavora e fai commit spesso**, ogni volta che un pezzo funziona. Messaggio **in italiano**, che dice cosa cambia
   e perché, per esempio: `Missioni: id delle quest stabili quando si rigenera`.
4. **Push**: la prima volta **Publish branch**, poi **Push origin**.
5. **Tieniti aggiornato**: se `master` è andato avanti, **Branch > Update from master**.
6. **Pull request**: quando hai finito, **Branch > Create Pull Request** verso `master`.

Per gli assistenti, ogni operazione di scrittura (inclusi stage, commit, integrazioni, push e pull request)
richiede l'autorizzazione per il lavoro in corso. Rispetta i limiti indicati anche durante la revisione.

### Cosa scrivere nella pull request

- **Cosa fa** la modifica, in parole semplici.
- **Quali file** hai cambiato e perché.
- **Come provarla**: comandi `@` da usare in gioco, cosa si deve vedere, eventuali righe da aggiungere in
  `conf/import/`.
- **Cosa hai provato tu** e cosa no.

Pull request **piccole**: un lavoro per volta. Una pull request piccola si rivede in fretta; una enorme resta ferma.

### La revisione

La pull request viene letta tutta. Se c'è da correggere, ricevi commenti: correggi **sullo stesso branch** e fai push
(la pull request si aggiorna da sola). Quando va bene, viene provata in locale e poi unita su `master`.

## Provare le modifiche

- **YAML e script NPC**: basta un comando in gioco, senza riavviare il server: `@reloaditemdb`, `@reloadmobdb`,
  `@reloadskilldb`, `@reloadscript`, `@reloadbattleconf`. Controlla la console del map-server: gli errori si vedono lì.
- **C++ del server**: ricompila (Release / x64) e riavvia il server.
- **DLL del client**: compila `tools/projectnt/dll/projectnt_dll.vcxproj` (Release / Win32) e prova `projectnt.dll`
  con il client locale. Vedi [gli appunti sulla DLL](tools/projectnt/client/note_dll.md).
- **Strumenti Python**: si provano da soli; se generano file, confronta prima e dopo.
- Il gioco si prova sempre **in locale** prima della pull request.

## Checklist prima della pull request

- [ ] Nessuna password, nessun file di Gravity, nessun backup.
- [ ] Solo file che servono a questo lavoro (niente file di prova, `__pycache__`, file del tuo PC).
- [ ] Nessuna modifica ai file originali di rAthena, salvo le poche righe commentate `// Project NT`.
- [ ] Compila senza errori (se hai toccato il C++) e la console del map-server non dà errori nuovi.
- [ ] Provato in gioco, con i passi scritti nella pull request.
- [ ] Messaggi di commit in italiano e chiari.

## Testo da incollare all'assistente AI

> Sto sviluppando per Project NT, un server privato di Ragnarok Online basato su rAthena (fork aggiornato,
> modalità Pre-Renewal, client 2022-04-06), su Windows con Visual Studio 2022. Segui la sezione
> "Dove vanno le modifiche" di CONTRIBUIRE.md. Nei file originali di rAthena solo poche righe commentate.
> Il database degli oggetti, dei mostri e delle skill è in YAML, non nei vecchi `.txt`.
> Cerca nel repository l'esempio più vicino. Chiedimelo solo se il codice non è disponibile.
> Spiegami i passaggi in modo semplice e dimmi sempre quali file cambiano.
> Il lavoro di oggi è: ...
