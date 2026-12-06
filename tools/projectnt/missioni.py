"""Project NT: generatore delle missioni giornaliere e settimanali (Missions Board, Prontera 146,171).

Uso, dalla cartella principale del repository:
    python tools/projectnt/missioni.py
Scrive:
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
    """{id: campi} da db/pre-re/mob_db.yml con le modifiche di db/import/mob_db.yml (letti come testo)."""
    mob = {}
    for f in ("db/pre-re/mob_db.yml", "db/import/mob_db.yml"):
        testo = (RADICE / f).read_text(encoding="utf-8")
        for blocco in re.split(r"\n  - Id: ", testo)[1:]:
            righe = blocco.split("\n")
            try:
                mid = int(righe[0].strip())
            except ValueError:
                continue
            campi = mob.setdefault(mid, {})
            sezione = None
            for r in righe[1:]:
                if r.startswith("    ") and not r.startswith("     "):
                    k, _, v = r.strip().partition(":")
                    sezione = k
                    campi[k] = v.strip()
                elif sezione == "Modes" and r.startswith("      "):
                    campi.setdefault("_modes", set()).add(r.strip().split(":")[0])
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
    for mid in usati:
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
        if c.get("Ai", "01") in AI_AGGRESSIVE or "Aggressive" in c.get("_modes", ()):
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


def missioni(mob, spawn):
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
        nd = arrotonda5(BASE_GIORNALIERA * k, MIN_GIORNALIERA)
        nw = arrotonda5(BASE_SETTIMANALE * k, MIN_SETTIMANALE)
        out.append({"id": mid, "nome": c.get("Name", str(mid)), "aegis": c.get("AegisName", ""), "mappa": mappa,
                    "spawn": n_spawn,
                    "lv_mob": int(c.get("Level", 1)), "le": le[mid], "pericolo": pericolo[mappa], "liv": liv,
                    "fascia": f, "nd": nd, "nw": nw, "be": int(c.get("BaseExp", 0)), "je": int(c.get("JobExp", 0))})
    out.sort(key=lambda x: (x["fascia"], x["liv"], x["nome"]))
    for g, m in enumerate(out):
        m["g"] = g   # posizione: id della quest = QUEST_GIORNALIERA / QUEST_SETTIMANALE + g
    return out


def ricompensa(m, settimanale):
    n = m["nw"] if settimanale else m["nd"]
    item, q = POZIONI[m["fascia"]]
    return {"n": n, "base": round(m["be"] * n * EXP_MOLT), "job": round(m["je"] * n * EXP_MOLT),
            "zeny": n * m["liv"] * ZENY_PER_UCCISIONE, "item": item,
            "q": q * (MOLT_SETTIMANALE_OGGETTI if settimanale else 1)}


# ------------------------------------------------------------------------------------------------- NPC
def npc(lista, nomi_item):
    mappa, x, y, d = NPC_POS
    dati = []
    for f in range(1, len(FASCE) + 1):
        ms = [m for m in lista if m["fascia"] == f]
        dati.append(f"\t// Fascia {f}: livello {FASCE[f - 1][0]}-{FASCE[f - 1][1]} ({len(ms)} missioni possibili)")
        for campo, valori in (("mob", [m["id"] for m in ms]), ("g", [m["g"] for m in ms]),
                              ("lv", [m["liv"] for m in ms]),
                              ("nd", [m["nd"] for m in ms]), ("nw", [m["nw"] for m in ms]),
                              ("be", [m["be"] for m in ms]), ("je", [m["je"] for m in ms])):
            dati.append(f"\tsetarray .f{f}_{campo}, {', '.join(map(str, valori))};")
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
//=   conta le uccisioni e il client mostra l'avanzamento. Id: giornaliera @@QD@@ + n, settimanale @@QW@@ + n
//=   (n = posizione nell'elenco di tutte le missioni), prova @@QP@@.
//= - Le missioni possibili per fascia di livello sono negli array .f<fascia>_* (mostro, livello, uccisioni, n).
//= - Ogni giorno (mezzanotte) l'NPC sceglie @@ND@@ giornaliere per fascia, ogni lunedi' @@NW@@ settimanali:
//=   variabili globali $PNT_MB_D<fascia>[] e $PNT_MB_W<fascia>[] (indici negli array), uguali per tutti.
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
	.@i = getd("$PNT_MB_" + (.@t == 0 ? "D" : "W") + .@f + "[" + .@p + "]");
	@mb_qid = (.@t == 0 ? @@QD@@ : @@QW@@) + getd(".f" + .@f + "_g[" + .@i + "]");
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
	return getd("PNT_MB_" + (getarg(0) == 0 ? "D" : "W") + "_ST[" + getarg(1) + "]");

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
	if ($PNT_MB_DKEY != .@g) {
		$PNT_MB_DKEY = .@g;
		for (.@f = 1; .@f <= @@NFASCE@@; .@f++)
			callsub S_Scegli, "$PNT_MB_D" + .@f, .@f, @@ND@@;
	}
	if ($PNT_MB_WKEY != .@w) {
		$PNT_MB_WKEY = .@w;
		for (.@f = 1; .@f <= @@NFASCE@@; .@f++)
			callsub S_Scegli, "$PNT_MB_W" + .@f, .@f, @@NW@@;
	}
	return;

// getarg: nome dell'array globale, fascia, quante: indici diversi a caso
S_Scegli:
	.@nome$ = getarg(0);
	.@tot = getarraysize(getd(".f" + getarg(1) + "_mob"));
	setd .@nome$ + "[0]", 0;
	deletearray getd(.@nome$);
	for (.@i = 0; .@i < getarg(2) && .@i < .@tot; .@i++) {
		do {
			.@r = rand(.@tot);
			.@doppio = 0;
			for (.@j = 0; .@j < .@i; .@j++)
				if (getd(.@nome$ + "[" + .@j + "]") == .@r)
					.@doppio = 1;
		} while (.@doppio);
		setd .@nome$ + "[" + .@i + "]", .@r;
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
	callsub S_Globali;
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
    for m in lista:
        voce(QUEST_GIORNALIERA + m["g"], f"[Daily] Hunt {m['nome']}", m["aegis"], m["nd"])
        voce(QUEST_SETTIMANALE + m["g"], f"[Weekly] Hunt {m['nome']}", m["aegis"], m["nw"])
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
    for m in lista:
        dove = f"You can find them in {m['mappa']}."
        voce(QUEST_GIORNALIERA + m["g"], f"[Daily] Hunt {m['nome']}",
             f"Defeat {m['nd']} {m['nome']}. {dove} Collect the reward at the Missions Board in Prontera before "
             f"midnight.")
        voce(QUEST_SETTIMANALE + m["g"], f"[Weekly] Hunt {m['nome']}",
             f"Defeat {m['nw']} {m['nome']}. {dove} Collect the reward at the Missions Board in Prontera before "
             f"Monday.")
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
                     f"<td>{d['n']} / {d['base']:,} / {d['job']:,} / {d['zeny']:,}</td>"
                     f"<td>{w['n']} / {w['base']:,} / {w['job']:,} / {w['zeny']:,}</td></tr>".replace(",", "."))
        h.append("</table>")
    h.append("</body></html>")
    return "\n".join(h)


def nomi_oggetti():
    testo = (RADICE / "db/pre-re/item_db_usable.yml").read_text(encoding="utf-8")
    return {int(i): n for i, n in re.findall(r"\n  - Id: (\d+)\n    AegisName: \S+\n    Name: (.+)", testo)}


def main():
    mob = leggi_mob_db()
    spawn = leggi_spawn()
    lista = missioni(mob, spawn)
    if lista and QUEST_SETTIMANALE + max(m["g"] for m in lista) > QUEST_ULTIMA:
        raise SystemExit(f"troppe missioni: gli id superano {QUEST_ULTIMA} (vedi src/custom/projectnt_annunci.hpp)")
    nomi = nomi_oggetti()
    OUT_NPC.write_text(npc(lista, nomi), encoding="utf-8", newline="\r\n")
    OUT_QUEST.write_text(quest_db(lista, mob), encoding="utf-8")
    aggiungi_import_quest()
    OUT_DOC.parent.mkdir(parents=True, exist_ok=True)
    OUT_DOC.write_text(documento(lista, nomi), encoding="utf-8")
    print(f"scritto {OUT_NPC.relative_to(RADICE)} e {OUT_DOC.relative_to(RADICE)}: {len(lista)} missioni possibili")
    for f, (a, b) in enumerate(FASCE, 1):
        ms = [m for m in lista if m["fascia"] == f]
        print(f"  fascia {f} ({a}-{b}): {len(ms)}  es. " + ", ".join(f"{m['nome']}({m['liv']},{m['nd']})" for m in ms[:6]))


if __name__ == "__main__":
    main()
