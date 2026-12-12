"""Project NT: generatore delle missioni giornaliere e settimanali (Missions Board, Prontera 146,171).

Uso, dalla cartella principale del repository:
    python tools/projectnt/missioni.py --confronta    # anteprima, senza scrivere
    python tools/projectnt/missioni.py
Scrive:
    tools/projectnt/missioni_id.json           id permanenti per mostro (d = giornaliera, w = settimanale)
    npc/custom/projectnt/missioni.txt           l'NPC con l'elenco delle missioni possibili (poi @reloadscript)
    db/import/quest_db_missioni.yml             una quest vera per missione (poi @reloadquestdb)
e per il client (lo fa crea_patch_client.py con voci_client()): titolo e descrizione delle quest in
SystemEN/OngoingQuests.lub.
    tools/projectnt/documenti/missioni.html     il documento per il gruppo (Drive: "Project NT - Daily e Weekly Quest")

Come funziona (i numeri sono qui sotto, in PARAMETRI, e si cambiano solo qui):
1. Per ogni mostro normale che compare sulle mappe (non MVP, non boss, non piante) si calcola un **livello
   effettivo**: il suo livello corretto per quanto e' piu' resistente o forte della media dei mostri del suo livello
   (HP, ATK, DEF, MDEF), se e' aggressivo e se attacca da lontano.
2. Per ogni mappa si calcola il **pericolo**: il livello effettivo che supera l'80% dei mostri della mappa (contati
   per numero di spawn). Un mostro facile in una mappa pericolosa sale di livello: livello della missione =
   max(livello effettivo, pericolo della mappa - 8).
3. Ogni mostro va nella mappa dove ce ne sono di piu' (almeno 5): la missione e' "uccidi N <mostro>" e consiglia
   quella mappa. Le uccisioni contano ovunque.
4. Le missioni si dividono in fasce di livello del giocatore. Ogni giorno a mezzanotte l'NPC sceglie a caso 3
   giornaliere per fascia (mostri diversi), ogni lunedi' 2 settimanali: sono le stesse per tutti.
5. Quantita' e ricompense dipendono dal mostro: meno uccisioni per i mostri con tanti HP, EXP calcolata dall'EXP
   dei mostri da uccidere.
"""
import argparse
import json
import math
import re
from pathlib import Path

RADICE = Path(__file__).resolve().parents[2]
OUT_NPC = RADICE / "npc/custom/projectnt/missioni.txt"
OUT_DOC = RADICE / "tools/projectnt/documenti/missioni.html"
OUT_QUEST = RADICE / "db/import/quest_db_missioni.yml"
QUEST_PROVA, QUEST_GIORNALIERA, QUEST_SETTIMANALE = 95000, 95001, 96001   # id liberi in rAthena e nel client
# Il server riconosce le quest delle missioni da questi id (95000-96999, MISSIONI_DA / MISSIONI_A in
# src/custom/projectnt_annunci.hpp): chi le nasconde (Project NT Settings > Announcements, #PNTI_ann_missioni) le
# riceve inattive, fuori dalla lista sullo schermo. Se cambi gli id, cambiali anche li'.
QUEST_ULTIMA = 96999

# ------------------------------------------------------------------------------------------------- PARAMETRI
NPC_POS = ("prontera", 146, 171, 4)
FASCE = [(1, 19), (20, 39), (40, 59), (60, 79), (80, 99)]      # livello base del giocatore
GIORNALIERE_PER_FASCIA = 3
SETTIMANALI_PER_FASCIA = 2
BASE_GIORNALIERA = 40          # uccisioni di un mostro "medio" per la fascia
BASE_SETTIMANALE = 200
MIN_GIORNALIERA, MIN_SETTIMANALE = 5, 25
MOLT_HP = (0.3, 1.5)           # limiti del correttivo per gli HP (mostri molto resistenti: fino a 0,3 x la base)
EXP_MOLT = 1.5                 # EXP della ricompensa = EXP dei mostri da uccidere x 1,5
ZENY_PER_UCCISIONE = 15        # zeny = uccisioni x livello della missione x 15
POZIONI = {1: (501, 20), 2: (502, 20), 3: (503, 20), 4: (504, 20), 5: (504, 40)}  # oggetto e quantita' per fascia
MOLT_SETTIMANALE_OGGETTI = 5
PERICOLO_PERCENTILE = 0.8
PERICOLO_MARGINE = 8
MIN_SPAWN = 5
AI_AGGRESSIVE = {"04", "05", "09", "13", "19", "20", "21", "26", "27"}
AI_PIANTE = {"06", "10"}
# Missione di prova chiesta da Simone (01/12/2026): 1 Poring, per tutti, una volta al giorno
PROVA = {"mob": 1002, "n": 1, "base": 500, "job": 500, "zeny": 10000, "item": (501, 100)}


# ------------------------------------------------------------------------------------------------- LETTURA
def leggi_mob_db():
    """{id: campi} del database Pre-Renewal, con gli import applicati come sul server."""
    mob = {}

    def valore(riga):
        # I file usano campi semplici. Togli il commento dopo il valore, se non è tra virgolette.
        riga = riga.strip()
        citato = re.match(r"""^('(?:[^']|'')*'|"(?:[^"\\]|\\.)*")""", riga)
        if citato:
            return citato[1][1:-1]
        return re.split(r"[ \t]+#", riga, maxsplit=1)[0]

    def percorsi_import(footer, percorso):
        # Accettiamo le liste a blocchi del progetto. Saltare anche solo una voce
        # senza avvisare puo' riportare centinaia di missioni ai valori pre-ribilanciamento.
        errore = f"{percorso}: formato di Footer/Imports non supportato, usare una lista con '- Path: ...'"
        righe = [r.rstrip() for r in footer.splitlines() if r.strip() and not r.lstrip().startswith("#")]
        if not righe:
            return
        rientro = len(righe[0]) - len(righe[0].lstrip())
        in_imports = False
        voci = []
        for riga in righe:
            r = riga.lstrip()
            # I trattini possono essere allineati a Imports. Una chiave allo
            # stesso livello, invece, appartiene a Footer e non all'ultima voce.
            if len(riga) - len(r) == rientro and not r.startswith("-"):
                chiave = re.fullmatch(r"(\w+)\s*:\s*(.*)", r)
                if not chiave:
                    raise ValueError(errore)
                in_imports = chiave[1] == "Imports"
                if in_imports and chiave[2] and not chiave[2].startswith("#"):
                    raise ValueError(errore)
                continue
            if not in_imports:
                continue
            if r.startswith("- ") or r == "-":
                voci.append({})
                r = r[1:].strip()
                if not r:
                    continue
            campo = re.fullmatch(r"(Path|Mode|Generator):\s*(.+)", r)
            if not voci or not campo or campo[1] in voci[-1]:
                raise ValueError(errore)
            voci[-1][campo[1]] = valore(campo[2])
        for voce in voci:
            if not voce.get("Path"):
                raise ValueError(errore)
            if voce.get("Mode", "Prerenewal") == "Prerenewal" and "Generator" not in voce:
                yield voce["Path"]

    def carica(percorso, catena=()):
        file = (RADICE / percorso).resolve()
        if file in catena:
            raise ValueError(f"Import circolare nel database dei mostri: {file}")
        testo = file.read_text(encoding="utf-8-sig")
        sezioni = re.split(r"""(?m)^['"]?([A-Za-z]+)['"]?[ \t]*:[ \t]*""", testo)
        sezioni = dict(zip(sezioni[1::2], sezioni[2::2]))
        for blocco in re.split(r"(?m)^  - Id:[ \t]*", sezioni.get("Body", ""))[1:]:
            righe = blocco.split("\n")
            mid = int(valore(righe[0]))
            campi = mob.setdefault(mid, {})
            sezione = None
            modi = {}
            for r in righe[1:]:
                campo = re.match(r"^    (\w+):[ \t]*(.*)$", r)
                if campo:
                    sezione, v = campo.groups()
                    campi[sezione] = valore(v)
                    if sezione == "Ai":
                        campi.pop("_modes", None)
                elif sezione == "Modes":
                    modo = re.match(r"^      (\w+):[ \t]*(.*)$", r)
                    if modo:
                        nome, attivo = modo.groups()
                        # Un false esplicito disattiva anche un flag previsto dall'Ai.
                        modi[nome] = valore(attivo).lower() == "true"
            # Come in mob.cpp, una nuova Ai azzera i modi ereditati. Quelli dello stesso
            # blocco si applicano dopo, anche quando Modes precede Ai nel file.
            if modi:
                campi.setdefault("_modes", {}).update(modi)

        # YamlDatabase applica prima Body, poi carica ogni import fino in fondo prima del successivo.
        # I percorsi sono relativi alla radice del server e gli import Generator sono esclusi in gioco.
        for destinazione in percorsi_import(sezioni.get("Footer", ""), percorso):
            carica(destinazione, (*catena, file))

    carica("db/mob_db.yml")
    return mob


def file_spawn():
    """File degli spawn caricati dal server: quelli di scripts_monsters.conf, con i nostri dungeon al loro posto."""
    lista = re.findall(r"(?m)^npc: (\S+)", (RADICE / "npc/pre-re/scripts_monsters.conf").read_text(encoding="utf-8"))
    sost = {}
    conf = (RADICE / "npc/custom/projectnt/dungeon_rework.conf").read_text(encoding="utf-8").splitlines()
    for a, b in zip(conf, conf[1:]):
        if a.startswith("delnpc: ") and b.startswith("npc: "):
            sost[a[8:].strip()] = b[5:].strip()
    return [sost.get(f, f) for f in lista if "/fields/" in f or "/dungeons/" in f or f in sost]


def leggi_spawn():
    """[(mappa, id mostro, numero)] dei mostri normali (non boss_monster)."""
    out = []
    for f in file_spawn():
        for r in (RADICE / f).read_text(encoding="utf-8", errors="replace").splitlines():
            m = re.match(r"^(\w+),\d+,\d+(?:,\d+,\d+)?\tmonster\t[^\t]*\t(\d+),(\d+)", r)
            if m and not m.group(1).endswith("_hc"):
                out.append((m.group(1), int(m.group(2)), int(m.group(3))))
    return out


# ------------------------------------------------------------------------------------------------- CALCOLO
def regressione(punti):
    """y = a + b*x ai minimi quadrati."""
    n = len(punti)
    mx = sum(x for x, _ in punti) / n
    my = sum(y for _, y in punti) / n
    b = sum((x - mx) * (y - my) for x, y in punti) / sum((x - mx) ** 2 for x, _ in punti)
    return my - b * mx, b


def mostri_normali(mob, spawn):
    usati = {m for _, m, _ in spawn}
    out = {}
    for mid in sorted(usati):
        c = mob.get(mid)
        if not c or "MvpDrops" in c or c.get("Class", "Normal") != "Normal" or c.get("Ai", "06") in AI_PIANTE:
            continue
        if int(c.get("Hp", 1)) <= 1 or int(c.get("BaseExp", 0)) <= 0:
            continue
        out[mid] = c
    return out


def livello_effettivo(normali):
    lv = lambda c: int(c.get("Level", 1))
    a_hp, b_hp = regressione([(lv(c), math.log(int(c["Hp"]))) for c in normali.values()])
    atk = lambda c: max(1, (int(c.get("Attack", 1)) + int(c.get("Attack2", c.get("Attack", 1)))) / 2)
    a_at, b_at = regressione([(lv(c), math.log(atk(c))) for c in normali.values()])
    hp_rif = lambda L: math.exp(a_hp + b_hp * L)
    le = {}
    for mid, c in normali.items():
        L = lv(c)
        v = L
        v += 6 * math.log2(int(c["Hp"]) / hp_rif(L))
        v += 4 * math.log2(atk(c) / math.exp(a_at + b_at * L))
        v += int(c.get("Defense", 0)) / 5 + int(c.get("MagicDefense", 0)) / 8
        if c.get("_modes", {}).get("Aggressive", c.get("Ai") in AI_AGGRESSIVE):
            v += 4
        if int(c.get("AttackRange", 1)) >= 4:
            v += 2
        le[mid] = max(1, round(v))
    return le, hp_rif


def pericolo_mappe(spawn, le):
    per_mappa = {}
    for mappa, mid, n in spawn:
        if mid in le:
            per_mappa.setdefault(mappa, []).extend([le[mid]] * n)
    out = {}
    for mappa, valori in per_mappa.items():
        valori.sort()
        out[mappa] = valori[min(len(valori) - 1, int(len(valori) * PERICOLO_PERCENTILE))]
    return out


def fascia_di(livello):
    for i, (a, b) in enumerate(FASCE, 1):
        if livello <= b:
            return i
    return len(FASCE)


def arrotonda5(x, minimo):
    return max(minimo, int(round(x / 5.0)) * 5)


# ------------------------------------------------------------------------------------------------- ID STABILI
REGISTRO = Path(__file__).with_name("missioni_id.json")
PRIMO_ID_QUEST = {"d": QUEST_GIORNALIERA, "w": QUEST_SETTIMANALE}
ULTIMO_ID_QUEST = {"d": QUEST_SETTIMANALE - 2, "w": QUEST_ULTIMA}  # 96000 resta libero


def id_per_aegis(mob):
    return {c["AegisName"]: mid for mid, c in mob.items() if "AegisName" in c}


def bersagli_quest():
    """Legge le associazioni pubblicate senza dedurle dalla posizione nel file."""
    bersagli = {}
    testo = OUT_QUEST.read_text(encoding="utf-8")
    for blocco in testo.split("\n  - Id: ")[1:]:
        qid = int(blocco.splitlines()[0])
        if qid == QUEST_PROVA:
            continue
        bersaglio = re.search(r"(?m)^      - Mob: (\S+)", blocco)
        conteggio = re.search(r"(?m)^        Count: (\d+)[ \t]*$", blocco)
        if not bersaglio or not conteggio or qid in bersagli:
            raise ValueError(f"Quest senza mostro, senza conteggio o duplicata: {qid}")
        bersagli[qid] = (bersaglio[1], int(conteggio[1]))
    return bersagli


def leggi_registro(mob):
    """Gli id spariti restano riservati: una quest puo' essere ancora nel registro di un giocatore."""
    if REGISTRO.exists():
        dati = json.loads(REGISTRO.read_text(encoding="utf-8"))
        registro = {int(mid): coppia for mid, coppia in dati.items()}
    else:
        # Solo la vecchia bacheca, con gli indici globali in tutte le fasce, precede il registro.
        testo = OUT_NPC.read_text(encoding="utf-8") if OUT_NPC.is_file() else ""
        indici = re.findall(r"(?m)^\s*setarray \.f(\d+)_g,", testo)
        # Ogni fascia deve comparire una volta sola. L'NPC la cerca per nome.
        attesi = {str(f) for f in range(1, len(FASCE) + 1)}
        if (not OUT_QUEST.is_file() or len(indici) != len(attesi) or set(indici) != attesi
                or re.search(r"setarray \.f\d+_[dw],", testo)):
            raise ValueError("Ripristinare missioni_id.json da Git: le quest ritirate mancano nel database")
        id_mostri = id_per_aegis(mob)
        registro = {}
        for qid, (aegis, _) in bersagli_quest().items():
            if aegis not in id_mostri:
                raise ValueError(f"Mostro sconosciuto nella quest {qid}")
            mid = id_mostri[aegis]
            tipo = "d" if qid < QUEST_SETTIMANALE else "w"
            coppia = registro.setdefault(mid, {})
            if tipo in coppia:
                raise ValueError(f"Missione duplicata: {mid} ({tipo})")
            coppia[tipo] = qid

    if not registro:
        raise ValueError("Registro vuoto: verificare la copia originale delle quest")
    errori = []
    proprietari = {}
    for mid, coppia in registro.items():
        if not isinstance(coppia, dict):
            errori.append(f"Coppia di quest non valida per {mid}")
            registro[mid] = {}
            continue
        if set(coppia) != set(PRIMO_ID_QUEST):
            errori.append(f"Attese una quest giornaliera e una settimanale per {mid}")
        for tipo, qid in coppia.items():
            if (tipo not in PRIMO_ID_QUEST or type(qid) is not int
                    or not PRIMO_ID_QUEST[tipo] <= qid <= ULTIMO_ID_QUEST[tipo]):
                errori.append(f"Id quest non valido: {qid} (mostro {mid}, {tipo})")
            elif qid in proprietari:
                errori.append(f"Id quest duplicato: {qid} (mostri {proprietari[qid]} e {mid})")
            else:
                proprietari[qid] = mid
    # Prima di assegnare nuovi id controlla anche le missioni che stanno per sparire.
    # Il confronto delle sole missioni comuni non rileverebbe il riuso di un id perso in un merge.
    if OUT_NPC.exists():
        for (mid, tipo), dati in stato_npc(OUT_NPC.read_text(encoding="utf-8")).items():
            qid = dati["id_quest"]
            nuovo = registro.get(mid, {}).get(tipo, "mancante")
            if nuovo != qid:
                errori.append(f"Mostro {mid} ({tipo}): {qid} -> {nuovo}")
    elif OUT_QUEST.exists():
        # Senza NPC resta il bersaglio pubblicato: due mostri potrebbero essersi scambiati gli id.
        for qid, (aegis, _) in bersagli_quest().items():
            mid = proprietari.get(qid)
            if mob.get(mid, {}).get("AegisName") != aegis:
                errori.append(f"Quest {qid} di {aegis}: nel registro {mid if mid is not None else 'mancante'}")
    if errori:
        raise ValueError(f"Ripristinare il registro ({len(errori)} anomalie):\n  " + "\n  ".join(errori))
    return registro


def assegna_id(lista, registro):
    # L'ordine di assegnazione dei nuovi id non dipende dal livello o dal nome.
    usati = {qid for coppia in registro.values() for qid in coppia.values()}
    for m in sorted(lista, key=lambda m: m["id"]):
        mid = m["id"]
        if mid not in registro:
            coppia = {}
            for tipo, primo in PRIMO_ID_QUEST.items():
                libero = next((q for q in range(primo, ULTIMO_ID_QUEST[tipo] + 1) if q not in usati), None)
                if libero is None:
                    raise ValueError(f"Id esauriti per le missioni {tipo}: non riutilizzare quelli ritirati")
                coppia[tipo] = libero
                usati.add(libero)
            registro[mid] = coppia
        m["id_giornaliera"] = registro[mid]["d"]
        m["id_settimanale"] = registro[mid]["w"]


def missioni(mob, spawn, registro=None):
    normali = mostri_normali(mob, spawn)
    le, hp_rif = livello_effettivo(normali)
    pericolo = pericolo_mappe(spawn, le)
    conta = {}
    for mappa, mid, n in spawn:
        if mid in normali:
            conta[(mid, mappa)] = conta.get((mid, mappa), 0) + n
    out = []
    for mid, c in normali.items():
        mappe = [(n, -pericolo[m], m) for (i, m), n in conta.items() if i == mid and n >= MIN_SPAWN]
        if not mappe:
            continue
        n_spawn, _, mappa = max(mappe)
        liv = max(le[mid], pericolo[mappa] - PERICOLO_MARGINE)
        f = fascia_di(liv)
        a, b = FASCE[f - 1]
        k = min(MOLT_HP[1], max(MOLT_HP[0], hp_rif((a + b) / 2) / int(c["Hp"])))
        out.append({"id": mid, "nome": c.get("Name", str(mid)), "aegis": c.get("AegisName", ""), "mappa": mappa,
                    "spawn": n_spawn,
                    "lv_mob": int(c.get("Level", 1)), "le": le[mid], "pericolo": pericolo[mappa], "liv": liv,
                    "fascia": f, "exp_base": int(c.get("BaseExp", 0)), "exp_job": int(c.get("JobExp", 0)),
                    "uccisioni_giornaliere": arrotonda5(BASE_GIORNALIERA * k, MIN_GIORNALIERA),
                    "uccisioni_settimanali": arrotonda5(BASE_SETTIMANALE * k, MIN_SETTIMANALE)})
    out.sort(key=lambda x: (x["fascia"], x["liv"], x["nome"], x["id"]))
    assegna_id(out, registro if registro is not None else leggi_registro(mob))
    return out


def ricompensa(m, settimanale, *, percentuale_exp=int(EXP_MOLT * 100), zeny_per_uccisione=ZENY_PER_UCCISIONE,
                pozioni=POZIONI, moltiplicatore_settimanale=MOLT_SETTIMANALE_OGGETTI):
    n = m["uccisioni_settimanali"] if settimanale else m["uccisioni_giornaliere"]
    oggetto, quantita = pozioni[m["fascia"]]
    # Come nell'NPC, la divisione intera tronca la frazione di EXP.
    return {"uccisioni": n, "base": m["exp_base"] * n * percentuale_exp // 100,
            "job": m["exp_job"] * n * percentuale_exp // 100,
            "zeny": n * m["liv"] * zeny_per_uccisione, "oggetto": oggetto,
            "quantita": quantita * (moltiplicatore_settimanale if settimanale else 1)}


# ------------------------------------------------------------------------------------------------- NPC
# Campi numerici scritti e letti negli array .f<fascia>_* della bacheca.
CAMPI_NPC = {
    "mob": "id",
    "d": "id_giornaliera",
    "w": "id_settimanale",
    "lv": "liv",
    "nd": "uccisioni_giornaliere",
    "nw": "uccisioni_settimanali",
    "be": "exp_base",
    "je": "exp_job",
}


def npc(lista, nomi_item):
    mappa, x, y, d = NPC_POS
    dati = []
    for f in range(1, len(FASCE) + 1):
        ms = [m for m in lista if m["fascia"] == f]
        if len(ms) < max(GIORNALIERE_PER_FASCIA, SETTIMANALI_PER_FASCIA):
            raise ValueError(f"Missioni insufficienti per la fascia {f}")
        dati.append(f"\t// Fascia {f}: livello {FASCE[f - 1][0]}-{FASCE[f - 1][1]} ({len(ms)} missioni possibili)")
        for campo, chiave in CAMPI_NPC.items():
            valori = ", ".join(str(m[chiave]) for m in ms)
            dati.append(f"\tsetarray .f{f}_{campo}, {valori};")
        dati.append(f"\tsetarray .f{f}_map$, {', '.join(chr(34) + m['mappa'] + chr(34) for m in ms)};")
    pozioni = ", ".join(f"{POZIONI[f][0]}, {POZIONI[f][1]}" for f in range(1, len(FASCE) + 1))
    testo = NPC_MODELLO
    for k, v in {"@@MAPPA@@": mappa, "@@X@@": x, "@@Y@@": y, "@@DIR@@": d, "@@DATI@@": "\n".join(dati),
                 "@@FASCE_MIN@@": ", ".join(str(a) for a, _ in FASCE),
                 "@@FASCE_MAX@@": ", ".join(str(b) for _, b in FASCE), "@@NFASCE@@": len(FASCE),
                 "@@ND@@": GIORNALIERE_PER_FASCIA, "@@NW@@": SETTIMANALI_PER_FASCIA, "@@POZIONI@@": pozioni,
                 "@@EXPM@@": int(EXP_MOLT * 100), "@@ZENY@@": ZENY_PER_UCCISIONE,
                 "@@WMOLT@@": MOLT_SETTIMANALE_OGGETTI, "@@P_MOB@@": PROVA["mob"], "@@P_N@@": PROVA["n"],
                 "@@P_BASE@@": PROVA["base"], "@@P_JOB@@": PROVA["job"], "@@P_ZENY@@": PROVA["zeny"],
                 "@@P_ITEM@@": PROVA["item"][0], "@@P_Q@@": PROVA["item"][1], "@@QP@@": QUEST_PROVA,
                 "@@QD@@": QUEST_GIORNALIERA, "@@QW@@": QUEST_SETTIMANALE}.items():
        testo = testo.replace(k, str(v))
    return testo


NPC_MODELLO = r"""//===== Project NT ===========================================
//= Missions Board: missioni giornaliere e settimanali generate (tools/projectnt/missioni.py: non modificare a mano,
//= cambia il generatore e rilancialo, poi @reloadquestdb e @reloadscript).
//= - Ogni missione e' una quest vera (db/import/quest_db_missioni.yml): compare nel registro delle quest, il server
//=   conta le uccisioni e il client mostra l'avanzamento. La quest di prova ha id @@QP@@.
//= - tools/projectnt/missioni_id.json conserva gli id delle quest per mostro anche se cambia la fascia.
//= - Negli array .f<fascia>_* gli id sono in _d e _w, le uccisioni richieste in _nd e _nw (giorno e settimana).
//= - Ogni giorno (mezzanotte) l'NPC sceglie @@ND@@ giornaliere per fascia, ogni lunedi' @@NW@@ settimanali:
//=   variabili globali $PNT_MB_D<fascia>[] e $PNT_MB_W<fascia>[] (id delle quest), uguali per tutti.
//= - Variabili del personaggio: PNT_MB_DKEY / PNT_MB_WKEY (giorno e settimana delle missioni prese),
//=   PNT_MB_D_ST[] / PNT_MB_W_ST[] (0 = libera, 1 = in corso, 2 = ritirata), PNT_MB_D_Q[] / PNT_MB_W_Q[] (quest prese),
//=   PNT_MB_D_F / PNT_MB_W_F (fascia del giorno/settimana), PNT_MB_T_ST (prova). Al cambio di giorno o settimana le
//=   quest vecchie si tolgono dal registro (anche al login).
//= - Chi le nasconde (Project NT Settings > Announcements, #PNTI_ann_missioni) le riceve inattive, fuori dalla lista
//=   sullo schermo: il server riconosce le missioni dagli id 95000-96999 (src/custom/projectnt_annunci.hpp).
//============================================================
@@MAPPA@@,@@X@@,@@Y@@,@@DIR@@	script	Missions Board	2_BULLETIN_BOARD,{
	callsub S_Aggiorna;
	.@f = callsub(S_Fascia);
	mes "[Missions Board]";
	mes "Missions for level ^0000FF" + .fmin[.@f - 1] + "-" + .fmax[.@f - 1] + "^000000.";
	mes "Daily missions change at midnight, weekly missions on Monday.";
	next;
	while (1) {
		.@menu$ = "";
		for (.@i = 0; .@i < @@ND@@; .@i++)
			.@menu$ += "[Daily] " + callsub(S_Riga, 0, .@i) + ":";
		for (.@i = 0; .@i < @@NW@@; .@i++)
			.@menu$ += "[Weekly] " + callsub(S_Riga, 1, .@i) + ":";
		.@menu$ += (.prova ? "[Test] " + callsub(S_Riga, 2, 0) : "") + ":Leave";
		.@s = select(.@menu$) - 1;
		if (.@s >= @@ND@@ + @@NW@@ + 1)
			close;
		if (.@s < @@ND@@)
			callsub S_Missione, 0, .@s;
		else if (.@s < @@ND@@ + @@NW@@)
			callsub S_Missione, 1, .@s - @@ND@@;
		else
			callsub S_Missione, 2, 0;
	}

// getarg(0): 0 giornaliera, 1 settimanale, 2 prova; getarg(1): posto
S_Missione:
	.@t = getarg(0);
	.@p = getarg(1);
	callsub S_Leggi, .@t, .@p;
	.@st = callsub(S_Stato, .@t, .@p);
	clear;
	mes "[Missions Board]";
	mes "Hunt ^0000FF" + @mb_n + " x " + getmonsterinfo(@mb_mob, MOB_NAME) + "^000000";
	if (@mb_map$ != "")
		mes "Where: ^777777" + @mb_map$ + "^000000 (they count anywhere)";
	mes "Level: " + @mb_lv;
	mes "Reward: " + F_InsertComma(@mb_base) + " base EXP, " + F_InsertComma(@mb_job) + " job EXP, " + F_InsertComma(@mb_zeny) + " zeny, " + @mb_q + " x " + getitemname(@mb_item) + ".";
	if (.@st == 0) {
		if (select("Accept:Back") == 2)
			return;
		if (checkquest(@mb_qid) >= 0)
			erasequest @mb_qid;
		setquest @mb_qid;
		callsub S_Imposta, .@t, .@p, 1;
		mes "Mission accepted: you can follow it in your quest list (Alt+U). Good hunting!";
		next;
		return;
	}
	if (.@st == 2) {
		mes "^00AA00Completed.^000000";
		next;
		return;
	}
	if (checkquest(@mb_qid, HUNTING) != 2) {
		mes "Still in progress: check your quest list (Alt+U).";
		next;
		return;
	}
	if (select("Collect the reward:Back") == 2)
		return;
	if (checkweight(@mb_item, @mb_q) == 0) {
		mes "You are carrying too much: make some room and come back.";
		next;
		return;
	}
	completequest @mb_qid;
	callsub S_Imposta, .@t, .@p, 2;
	getexp @mb_base, @mb_job;
	Zeny += @mb_zeny;
	getitem @mb_item, @mb_q;
	mes "Well done! Here is your reward.";
	next;
	return;

// Legge la missione nelle variabili temporanee del giocatore: @mb_qid, @mb_mob, @mb_n, @mb_lv, @mb_map$,
// @mb_base, @mb_job, @mb_zeny, @mb_item, @mb_q
S_Leggi:
	.@t = getarg(0);
	.@p = getarg(1);
	if (.@t == 2) {
		@mb_qid = @@QP@@; @mb_mob = @@P_MOB@@; @mb_n = @@P_N@@; @mb_lv = 1; @mb_map$ = "";
		@mb_base = @@P_BASE@@; @mb_job = @@P_JOB@@; @mb_zeny = @@P_ZENY@@; @mb_item = @@P_ITEM@@; @mb_q = @@P_Q@@;
		return;
	}
	.@f = (.@t == 0) ? PNT_MB_D_F : PNT_MB_W_F;
	if (.@f < 1)
		.@f = callsub(S_Fascia);
	@mb_qid = getd("$PNT_MB_" + (.@t == 0 ? "D" : "W") + .@f + "[" + .@p + "]");
	// La fascia del sorteggio resta fissa; i dati vanno letti nella fascia attuale del mostro.
	.@f = .fascia[@mb_qid];
	.@i = inarray(getd(".f" + .@f + (.@t == 0 ? "_d" : "_w")), @mb_qid);
	@mb_mob = getd(".f" + .@f + "_mob[" + .@i + "]");
	@mb_n = getd(".f" + .@f + "_" + (.@t == 0 ? "nd" : "nw") + "[" + .@i + "]");
	@mb_lv = getd(".f" + .@f + "_lv[" + .@i + "]");
	@mb_map$ = getd(".f" + .@f + "_map$[" + .@i + "]");
	@mb_base = getd(".f" + .@f + "_be[" + .@i + "]") * @mb_n * @@EXPM@@ / 100;
	@mb_job = getd(".f" + .@f + "_je[" + .@i + "]") * @mb_n * @@EXPM@@ / 100;
	@mb_zeny = @mb_n * @mb_lv * @@ZENY@@;
	@mb_item = .pozioni[(.@f - 1) * 2];
	@mb_q = .pozioni[(.@f - 1) * 2 + 1] * (.@t == 1 ? @@WMOLT@@ : 1);
	return;

// Testo di una riga del menu
S_Riga:
	callsub S_Leggi, getarg(0), getarg(1);
	.@st = callsub(S_Stato, getarg(0), getarg(1));
	.@r$ = @mb_n + " x " + getmonsterinfo(@mb_mob, MOB_NAME);
	if (.@st == 2)
		return .@r$ + " ^00AA00(done)^000000";
	if (.@st == 1)
		return .@r$ + (checkquest(@mb_qid, HUNTING) == 2 ? " ^FF8800(reward!)^000000" : " (in progress)");
	return .@r$;

S_Stato:
	if (getarg(0) == 2) return PNT_MB_T_ST;
	.@pref$ = "PNT_MB_" + (getarg(0) == 0 ? "D" : "W");
	.@posto$ = "[" + getarg(1) + "]";
	.@st = getd(.@pref$ + "_ST" + .@posto$);
	// Una sostituzione non eredita i progressi della vecchia quest ne' permette due premi.
	if (.@st == 1 && getd(.@pref$ + "_Q" + .@posto$) != @mb_qid)
		return 0;
	return .@st;

// getarg: tipo, posto, stato (la quest e' @mb_qid)
S_Imposta:
	if (getarg(0) == 2) {
		PNT_MB_T_ST = getarg(2);
		return;
	}
	setd "PNT_MB_" + (getarg(0) == 0 ? "D" : "W") + "_ST[" + getarg(1) + "]", getarg(2);
	setd "PNT_MB_" + (getarg(0) == 0 ? "D" : "W") + "_Q[" + getarg(1) + "]", @mb_qid;
	return;

// Fascia del giocatore secondo il livello base
S_Fascia:
	for (.@f = 1; .@f < @@NFASCE@@; .@f++)
		if (BaseLevel <= .fmax[.@f - 1])
			return .@f;
	return @@NFASCE@@;

// Nuovo giorno o nuova settimana: le quest vecchie escono dal registro e le missioni ripartono
S_Aggiorna:
	callsub S_Globali;
	if (PNT_MB_DKEY != $PNT_MB_DKEY) {
		for (.@p = 0; .@p < getarraysize(PNT_MB_D_Q); .@p++)
			if (PNT_MB_D_Q[.@p] && checkquest(PNT_MB_D_Q[.@p]) >= 0)
				erasequest PNT_MB_D_Q[.@p];
		if (checkquest(@@QP@@) >= 0)
			erasequest @@QP@@;
		PNT_MB_DKEY = $PNT_MB_DKEY;
		PNT_MB_D_F = callsub(S_Fascia);
		deletearray PNT_MB_D_ST;
		deletearray PNT_MB_D_Q;
		PNT_MB_T_ST = 0;
	}
	if (PNT_MB_WKEY != $PNT_MB_WKEY) {
		for (.@p = 0; .@p < getarraysize(PNT_MB_W_Q); .@p++)
			if (PNT_MB_W_Q[.@p] && checkquest(PNT_MB_W_Q[.@p]) >= 0)
				erasequest PNT_MB_W_Q[.@p];
		PNT_MB_WKEY = $PNT_MB_WKEY;
		PNT_MB_W_F = callsub(S_Fascia);
		deletearray PNT_MB_W_ST;
		deletearray PNT_MB_W_Q;
	}
	return;

// Sceglie le missioni del giorno e della settimana, se sono cambiati
S_Globali:
	.@g = gettime(DT_YYYYMMDD);
	// settimana: numero dei lunedi' dal 05/01/1970 (giorni dall'1/1/1970 + 3, diviso 7), ora del server
	.@w = (gettimetick(2) + .fuso) / 86400;
	.@w = (.@w + 3) / 7;
	// Al caricamento ripariamo anche il periodo corrente. Al cambio di periodo si riparte da zero.
	.@init = getarg(0, 0);
	if (.@init || $PNT_MB_DKEY != .@g) {
		for (.@f = 1; .@f <= @@NFASCE@@; .@f++)
			callsub S_Scegli, "$PNT_MB_D" + .@f, .@f, @@ND@@, "d", $PNT_MB_DKEY == .@g;
		$PNT_MB_DKEY = .@g;
	}
	if (.@init || $PNT_MB_WKEY != .@w) {
		for (.@f = 1; .@f <= @@NFASCE@@; .@f++)
			callsub S_Scegli, "$PNT_MB_W" + .@f, .@f, @@NW@@, "w", $PNT_MB_WKEY == .@w;
		$PNT_MB_WKEY = .@w;
	}
	return;

// Conserva prima tutti i posti validi, anche se il mostro ha cambiato fascia.
// Solo dopo riempi i buchi: un nuovo sorteggio non deve sottrarre la quest al posto successivo.
S_Scegli:
	.@nome$ = getarg(0);
	.@f = getarg(1);
	.@n = getarg(2);
	.@tipo$ = getarg(3);
	.@elenco$ = ".f" + .@f + "_" + .@tipo$;
	.@tot = getarraysize(getd(.@elenco$));
	.@base = (.@tipo$ == "d" ? @@QD@@ : @@QW@@);
	if (getarg(4)) {
		for (.@i = 0; .@i < .@n; .@i++) {
			.@q = getd(.@nome$ + "[" + .@i + "]");
			// Prima versione: indici locali (anche zero) nella lista pubblicata prima del registro.
			if (!$PNT_MB_ID && .@q >= 0 && .@q < .vecchia[.@f] - .vecchia[.@f - 1])
				.@q += .@base + .vecchia[.@f - 1];
			if (.@q >= .@base && .@q < .@base + 999 && .fascia[.@q] && !.@usata[.@q]) {
				.@scelta[.@i] = .@q;
				.@usata[.@q] = 1;
			}
		}
	}
	for (.@i = 0; .@i < .@n; .@i++) {
		if (!.@scelta[.@i]) {
			do {
				.@q = getd(.@elenco$ + "[" + rand(.@tot) + "]");
			} while (.@usata[.@q]);
			.@scelta[.@i] = .@q;
			.@usata[.@q] = 1;
		}
		setd .@nome$ + "[" + .@i + "]", .@scelta[.@i];
	}
	return;

OnClock0000:
	callsub S_Globali;
	end;

// Al login le quest dei giorni passati escono dal registro
OnPCLoginEvent:
	callsub S_Aggiorna;
	end;

OnInit:
	.prova = 1;        // missione di prova (1 Poring): 0 per toglierla
	.fuso = 3600;      // secondi da aggiungere all'ora UTC per la settimana (Italia: 3600)
	setarray .fmin, @@FASCE_MIN@@;
	setarray .fmax, @@FASCE_MAX@@;
	setarray .pozioni, @@POZIONI@@;
@@DATI@@
	// Inizi delle fasce originali e fine della lista (commit 18996e011): non ricalcolarli.
	setarray .vecchia, 0, 34, 86, 162, 277, 368;
	for (.@f = 1; .@f <= @@NFASCE@@; .@f++) {
		.@pref$ = ".f" + .@f;
		.@tot = getarraysize(getd(.@pref$ + "_mob"));
		for (.@i = 0; .@i < .@tot; .@i++) {
			.fascia[getd(.@pref$ + "_d[" + .@i + "]")] = .@f;
			.fascia[getd(.@pref$ + "_w[" + .@i + "]")] = .@f;
		}
	}
	callsub S_Globali, 1;
	$PNT_MB_ID = 1;
	end;
}
"""


# ------------------------------------------------------------------------------------------------- QUEST
def quest_db(lista, mob):
    righe = ["# Generato da tools/projectnt/missioni.py: non modificarlo a mano.",
             "# Missioni della Missions Board: una quest per missione giornaliera, settimanale e di prova.",
             "Header:", "  Type: QUEST_DB", "  Version: 3", "", "Body:"]

    def voce(qid, titolo, aegis, n):
        righe.extend([f"  - Id: {qid}", f"    Title: \"{titolo}\"", "    Targets:", f"      - Mob: {aegis}",
                      f"        Count: {n}"])

    voce(QUEST_PROVA, "[Test] Hunt a Poring", mob[PROVA["mob"]]["AegisName"], PROVA["n"])
    # L'ordine del database resta stabile anche quando cambia la fascia.
    for m in sorted(lista, key=lambda m: m["id_giornaliera"]):
        voce(m["id_giornaliera"], f"[Daily] Hunt {m['nome']}", m["aegis"], m["uccisioni_giornaliere"])
        voce(m["id_settimanale"], f"[Weekly] Hunt {m['nome']}", m["aegis"], m["uccisioni_settimanali"])
    return "\n".join(righe) + "\n"


def voci_client(lista=None, mob=None):
    """Voci di QuestInfoList (SystemEN/OngoingQuests.lub) per le quest delle missioni, come testo Lua."""
    if lista is None:
        mob = leggi_mob_db()
        lista = missioni(mob, leggi_spawn())
    out = []

    def voce(qid, titolo, testo):
        out.append(f"\t[{qid}] = {{\n\t\tTitle = \"{titolo}\",\n\t\tDescription = {{\n\t\t\t\"{testo}\"\n"
                   f"\t\t}},\n\t\tSummary = \"Missions Board\"\n\t}},")

    voce(QUEST_PROVA, "[Test] Hunt a Poring", "Defeat a Poring, then collect the reward at the Missions Board in "
                                              "Prontera.")
    for m in sorted(lista, key=lambda m: m["id_giornaliera"]):
        dove = f"You can find them in {m['mappa']}."
        voce(m["id_giornaliera"], f"[Daily] Hunt {m['nome']}",
             f"Defeat {m['uccisioni_giornaliere']} {m['nome']}. {dove} "
             "Collect the reward at the Missions Board in Prontera before midnight.")
        voce(m["id_settimanale"], f"[Weekly] Hunt {m['nome']}",
             f"Defeat {m['uccisioni_settimanali']} {m['nome']}. {dove} "
             "Collect the reward at the Missions Board in Prontera before Monday.")
    return "\n".join(out) + "\n"


def aggiungi_import_quest():
    """db/import/quest_db.yml deve importare quest_db_missioni.yml."""
    f = RADICE / "db/import/quest_db.yml"
    t = f.read_text(encoding="utf-8")
    riga = "  - Path: db/import/quest_db_missioni.yml"
    if riga in t:
        return
    if "\nFooter:" not in t:
        t = t.rstrip("\n") + "\n\nFooter:\n  Imports:\n"
    t = t.rstrip("\n") + "\n  # Project NT: missioni della Missions Board (tools/projectnt/missioni.py)\n" + riga + "\n"
    f.write_text(t, encoding="utf-8")


# ------------------------------------------------------------------------------------------------- DOCUMENTO
def documento(lista, nomi_item):
    h = ["<html><head><meta charset='utf-8'></head><body>",
         "<h1>Project NT - Daily e Weekly Quest</h1>",
         "<p>Documento generato da <code>tools/projectnt/missioni.py</code>. Qui si discutono ricompense e "
         "bilanciamento: commentate e proponete numeri, poi Claude cambia il generatore.</p>",
         "<h2>Come funziona</h2><ul>",
         "<li><b>NPC:</b> Missions Board a Prontera 146,171. Mostra le missioni della fascia di livello del giocatore.</li>",
         f"<li><b>Ogni giorno a mezzanotte</b> l'NPC sceglie a caso {GIORNALIERE_PER_FASCIA} missioni giornaliere per "
         f"fascia; <b>ogni lunedi'</b> {SETTIMANALI_PER_FASCIA} settimanali. Sono le stesse per tutti i giocatori.</li>",
         "<li>Missione = uccidere N mostri di un tipo. Le uccisioni contano su qualsiasi mappa; la missione consiglia "
         "la mappa dove quel mostro e' piu' numeroso.</li>",
         "<li>Le missioni non finite spariscono al cambio di giorno/settimana. La ricompensa si ritira all'NPC.</li>",
         "<li>Ogni missione e' una <b>quest vera</b>: compare nel registro delle quest (Alt+U) con il conto delle "
         "uccisioni, e il client mostra l'avanzamento a ogni mostro ucciso.</li>",
         "<li>Per ora un giocatore vede solo la sua fascia (da decidere se puo' prendere quelle piu' basse).</li>",
         "<li><b>Missione di prova</b> (per tutti, una al giorno): uccidi 1 Poring; 500 base EXP, 500 job EXP, "
         "10.000 zeny, 100 Red Potion.</li></ul>",
         "<h2>Difficolta' di un mostro: il livello effettivo</h2>",
         "<p>Si parte dal livello del mostro e si corregge rispetto alla media dei mostri dello stesso livello "
         "(calcolata sui dati del server):</p><ul>",
         "<li><b>HP:</b> +6 per ogni raddoppio rispetto alla media (-6 se ne ha la meta').</li>",
         "<li><b>ATK:</b> +4 per ogni raddoppio rispetto alla media.</li>",
         "<li><b>DEF e MDEF:</b> +1 ogni 5 punti di DEF, +1 ogni 8 di MDEF.</li>",
         "<li><b>Aggressivo:</b> +4. <b>Attacca da lontano</b> (portata 4 o piu'): +2.</li></ul>",
         "<h2>Difficolta' di una mappa: il pericolo</h2>",
         f"<p>Il livello effettivo che supera l'{int(PERICOLO_PERCENTILE * 100)}% dei mostri della mappa (contati per "
         f"numero). Un mostro facile in una mappa pericolosa sale: livello della missione = max(livello effettivo, "
         f"pericolo - {PERICOLO_MARGINE}).</p>",
         "<h2>Quantita' e ricompense (proposta)</h2><ul>",
         f"<li><b>Uccisioni:</b> giornaliera {BASE_GIORNALIERA}, settimanale {BASE_SETTIMANALE} per un mostro con HP "
         f"nella media della fascia; meno per i mostri con piu' HP (fino a x{MOLT_HP[0]}), di piu' per quelli con meno "
         f"(fino a x{MOLT_HP[1]}); arrotondate a 5.</li>",
         f"<li><b>EXP:</b> l'EXP dei mostri da uccidere x {EXP_MOLT} (base e job).</li>",
         f"<li><b>Zeny:</b> uccisioni x livello della missione x {ZENY_PER_UCCISIONE}.</li>",
         "<li><b>Oggetti:</b> pozioni per fascia (" + ", ".join(
             f"fascia {f}: {q} {nomi_item.get(i, i)}" for f, (i, q) in POZIONI.items())
         + f"); x{MOLT_SETTIMANALE_OGGETTI} nelle settimanali.</li>",
         "<li><b>Da decidere:</b> monete delle missioni da spendere in un negozio, bonus per chi le fa tutte, "
         "quante missioni si possono prendere, se valgono le uccisioni del party.</li></ul>",
         "<h2>Fasce</h2><ul>"]
    for i, (a, b) in enumerate(FASCE, 1):
        h.append(f"<li>Fascia {i}: livello {a}-{b} ({sum(1 for m in lista if m['fascia'] == i)} missioni possibili)</li>")
    h.append("</ul>")
    for f in range(1, len(FASCE) + 1):
        a, b = FASCE[f - 1]
        h.append(f"<h2>Missioni possibili: fascia {f} (livello {a}-{b})</h2>")
        h.append("<table border='1' cellpadding='3'><tr><th>Mostro</th><th>Liv. mostro</th><th>Liv. effettivo</th>"
                 "<th>Mappa (pericolo)</th><th>Liv. missione</th><th>Giornaliera: uccisioni / EXP base / EXP job / "
                 "zeny</th><th>Settimanale: uccisioni / EXP base / EXP job / zeny</th></tr>")
        for m in (x for x in lista if x["fascia"] == f):
            d, w = ricompensa(m, False), ricompensa(m, True)
            h.append(f"<tr><td>{m['nome']}</td><td>{m['lv_mob']}</td><td>{m['le']}</td>"
                     f"<td>{m['mappa']} ({m['pericolo']})</td><td>{m['liv']}</td>"
                     f"<td>{d['uccisioni']} / {d['base']:,} / {d['job']:,} / {d['zeny']:,}</td>"
                     f"<td>{w['uccisioni']} / {w['base']:,} / {w['job']:,} / {w['zeny']:,}</td></tr>".replace(",", "."))
        h.append("</table>")
    h.append("</body></html>")
    return "\n".join(h)


def nomi_oggetti():
    testo = (RADICE / "db/pre-re/item_db_usable.yml").read_text(encoding="utf-8")
    return {int(i): n for i, n in re.findall(r"\n  - Id: (\d+)\n    AegisName: \S+\n    Name: (.+)", testo)}


def stato_npc(testo):
    """Legge la bacheca con i suoi parametri, anche nel formato precedente al registro."""
    dati = dict(re.findall(r"setarray \.(\w+\$?), ([^;]+);", testo))
    coppie = list(map(int, dati["pozioni"].split(", ")))
    pozioni = dict(enumerate(zip(coppie[::2], coppie[1::2]), 1))
    exp = int(re.search(r"@mb_n \* (\d+) / 100;", testo)[1])
    zeny = int(re.search(r"@mb_lv \* (\d+);", testo)[1])
    molt = int(re.search(r"@mb_q = .*?== 1 \? (\d+) :", testo)[1])
    stato = {}
    for f in range(1, len(FASCE) + 1):
        prefisso = f"f{f}_"
        valori = {k[len(prefisso):]: v.split(", ") for k, v in dati.items() if k.startswith(prefisso)}
        for i in range(len(valori["mob"])):
            m = {chiave: int(valori[campo][i]) for campo, chiave in CAMPI_NPC.items() if campo in valori}
            m["fascia"] = f
            for tipo, primo in PRIMO_ID_QUEST.items():
                # Solo le vecchie bacheche ricavavano l'id dalla posizione globale del mostro.
                qid = primo + int(valori["g"][i]) if "g" in valori else m[CAMPI_NPC[tipo]]
                premio = ricompensa(m, tipo == "w", percentuale_exp=exp, zeny_per_uccisione=zeny,
                                    pozioni=pozioni, moltiplicatore_settimanale=molt)
                stato[m["id"], tipo] = {
                    "id_quest": qid, "fascia": f, "mappa": valori["map$"][i].strip('"'),
                    "uccisioni": premio["uccisioni"],
                    "ricompense": (premio["base"], premio["job"], premio["zeny"],
                                   premio["oggetto"], premio["quantita"]),
                }
    return stato


def confronta(testo, mob, registro):
    con_npc = OUT_NPC.exists()
    if con_npc:
        prima = stato_npc(OUT_NPC.read_text(encoding="utf-8"))
    else:
        # Il registro comprende anche gli id ritirati. Solo le quest presenti nello YAML
        # erano pubblicate, e il loro bersaglio e' gia' stato verificato da leggi_registro.
        bersagli = bersagli_quest()
        prima = {(mid, tipo): {"id_quest": qid, "uccisioni": bersagli[qid][1]}
                 for mid, coppia in registro.items() for tipo, qid in coppia.items() if qid in bersagli}
    dopo = stato_npc(testo)
    comuni = sorted(prima.keys() & dopo.keys())

    def nome(k):
        mid, tipo = k
        descrizione = f"{mob.get(mid, {}).get('Name', mid)} ({mid}, {tipo})"
        return descrizione if con_npc else f"Quest {registro[mid][tipo]} - {descrizione}"

    print("Confronto con la bacheca pubblicata (d = giornaliera, w = settimanale):")
    for voce, chiavi in (("Aggiunte", dopo.keys() - prima.keys()), ("Rimosse", prima.keys() - dopo.keys())):
        esempi = ", ".join(map(nome, sorted(chiavi)[:3]))
        print(f"{voce}: {len(chiavi)} {esempi}".rstrip())
    blocca_scrittura = False
    for campo, titolo in (("fascia", "Fascia"), ("mappa", "Mappa"), ("uccisioni", "Uccisioni"),
                          ("ricompense", "Ricompense"), ("id_quest", "Id quest")):
        if not con_npc and campo not in ("id_quest", "uccisioni"):
            print(f"{titolo}: confronto non disponibile (NPC mancante)")
            continue
        cambi = [k for k in comuni if prima[k][campo] != dopo[k][campo]]
        print(f"{titolo}: {len(cambi)}")
        if campo == "id_quest":
            blocca_scrittura = bool(cambi)
        else:
            cambi = cambi[:3]
        for k in cambi:
            print(f"  {nome(k)}: {prima[k][campo]} -> {dopo[k][campo]}")
    # Se qualcuno ha modificato solo lo YAML, il confronto fra i due NPC non basta.
    if con_npc and OUT_QUEST.exists():
        bersagli = bersagli_quest()
        id_mostri = id_per_aegis(mob)
        for (mid, tipo), dati in sorted(prima.items()):
            qid = dati["id_quest"]
            n = dati["uccisioni"]
            aegis, conteggio = bersagli.pop(qid, (None, None))
            # Se il mostro stesso e' stato rimosso, il vecchio nome non compare piu' nel mob_db.
            if aegis and aegis not in id_mostri:
                if mid in mob:
                    print(f"Quest {qid}: mostro sconosciuto {aegis} (NPC {mid})")
                    blocca_scrittura = True
                continue
            if id_mostri.get(aegis) != mid:
                print(f"Quest {qid}: bersaglio diverso fra NPC e database ({mid}, {tipo})")
                blocca_scrittura = True
            elif conteggio != n:
                print(f"Quest {qid}: uccisioni diverse (database {conteggio}, NPC {n})")
        # Le quest rimaste non hanno una voce nella bacheca pubblicata: riscrivere lo YAML le cancellerebbe.
        for qid, (aegis, _) in sorted(bersagli.items()):
            print(f"Quest {qid}: presente solo nel database ({aegis})")
            blocca_scrittura = True
    return blocca_scrittura


def main():
    parser = argparse.ArgumentParser(description="Genera le missioni della Missions Board")
    parser.add_argument("--confronta", action="store_true", help="mostra le differenze senza scrivere i file")
    opzioni = parser.parse_args()
    try:
        mob = leggi_mob_db()
        registro = leggi_registro(mob)
    except ValueError as errore:
        raise SystemExit(str(errore)) from None
    lista = missioni(mob, leggi_spawn(), registro)
    nomi = nomi_oggetti()
    testo = npc(lista, nomi)
    if not OUT_NPC.exists() and not OUT_QUEST.exists():
        print(f"Confronto non disponibile: mancano {OUT_NPC.name} e {OUT_QUEST.name}")
    elif confronta(testo, mob, registro):
        raise SystemExit("Controllare gli id e i bersagli delle quest prima di rigenerare")
    if opzioni.confronta:
        return

    # Salva prima la prenotazione degli id: anche dopo un'interruzione non cambiano proprietario.
    temporaneo = REGISTRO.with_suffix(".json.tmp")
    righe = [f'  "{mid}": {json.dumps(registro[mid], sort_keys=True)}' for mid in sorted(registro)]
    temporaneo.write_text("{\n" + ",\n".join(righe) + "\n}\n", encoding="utf-8", newline="\n")
    temporaneo.replace(REGISTRO)
    OUT_NPC.write_text(testo, encoding="utf-8", newline="\r\n")
    OUT_QUEST.write_text(quest_db(lista, mob), encoding="utf-8", newline="\n")
    aggiungi_import_quest()
    OUT_DOC.parent.mkdir(parents=True, exist_ok=True)
    OUT_DOC.write_text(documento(lista, nomi), encoding="utf-8", newline="\r\n")
    print(f"scritto {OUT_NPC.relative_to(RADICE)} e {OUT_DOC.relative_to(RADICE)}: {len(lista)} missioni possibili")
    for f, (a, b) in enumerate(FASCE, 1):
        ms = [m for m in lista if m["fascia"] == f]
        esempi = ", ".join(f"{m['nome']}({m['liv']},{m['uccisioni_giornaliere']})" for m in ms[:6])
        print(f"  fascia {f} ({a}-{b}): {len(ms)}  es. {esempi}")


if __name__ == "__main__":
    main()
