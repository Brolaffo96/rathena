"""Project NT: dati dei fogli Google "Skill", "Carte" e "Mappe" (Originale / Attuale / Proposta).

Uso, dalla cartella principale del repository:
    python tools/projectnt/documenti/fogli_drive.py CARTELLA_DI_USCITA
Scrive in CARTELLA_DI_USCITA un file JSON per foglio: {scheda: [[riga], ...]} con le colonne
    Nome | Voce | Originale | Attuale | Proposta | Accettata | Note
Le colonne Proposta, Accettata e Note restano vuote: le riempie il gruppo sul foglio.

Fonti:
- skill: albero delle skill e database Pre-Renewal (db/pre-re), il nostro import (db/import/skill_db.yml),
  descrizioni inglesi della traduzione (skilldescript.lub), modifiche dal documento skill.html;
- carte: descrizioni della traduzione (originale) e tools/projectnt/carte_descrizioni.py (attuale),
  carte evolved e frammenti dai loro generatori;
- mappe: spawn dei dungeon Pre-Renewal (originale) e i nostri file in npc/custom/projectnt/mobs (attuale),
  piu' le mappe hardcore.
"""
import html
import json
import re
import sys
from pathlib import Path

RADICE = Path(__file__).resolve().parents[3]
TRAD = Path("C:/ProjectNT/Traduzione2022")
UGUALE = "uguale"  # non "= ...": Sheets lo leggerebbe come formula
sys.path.insert(0, str(RADICE / "tools/projectnt"))


# ---------------------------------------------------------------- YAML minimo (i file di rAthena sono regolari)
def yaml_semplice(testo):
    righe = [r for r in testo.replace("\r\n", "\n").split("\n") if r.strip() and not r.lstrip().startswith("#")]
    pos = 0

    def valore(v):
        v = v.strip()
        if v.startswith('"') and v.endswith('"'):
            return v[1:-1]
        return v

    def blocco(rientro):
        nonlocal pos
        if pos >= len(righe):
            return None
        primo = righe[pos]
        if primo[rientro:].startswith("- "):
            lista = []
            while pos < len(righe) and len(righe[pos]) - len(righe[pos].lstrip()) == rientro and righe[pos].lstrip().startswith("- "):
                riga = righe[pos]
                interno = riga[:rientro] + "  " + riga[rientro + 2:]
                righe[pos] = interno
                if ":" in interno.strip() and not interno.strip().endswith(":") or interno.strip().endswith(":"):
                    lista.append(blocco(rientro + 2))
                else:
                    lista.append(valore(interno))
                    pos += 1
            return lista
        d = {}
        while pos < len(righe):
            riga = righe[pos]
            r = len(riga) - len(riga.lstrip())
            if r < rientro or riga.lstrip().startswith("- ") and r == rientro:
                break
            if r > rientro:
                pos += 1
                continue
            k, _, v = riga.strip().partition(":")
            pos += 1
            if v.strip():
                d[k] = valore(v)
            else:
                if pos < len(righe):
                    rr = len(righe[pos]) - len(righe[pos].lstrip())
                    d[k] = blocco(rr) if rr > rientro or (rr == rientro and righe[pos].lstrip().startswith("- ")) else None
        return d
    return blocco(0)


def unisci(base, nuovo):
    """Come l'import di rAthena: i blocchi (Requires...) si uniscono, le voci presenti sostituiscono."""
    for k, v in nuovo.items():
        if isinstance(v, dict) and isinstance(base.get(k), dict):
            base[k] = dict(base[k])
            unisci(base[k], v)
        else:
            base[k] = v


def per_livello(v, chiave_valore, livelli):
    """Valore di rAthena (numero o lista [{Level, X}]) -> lista per livello."""
    if v is None:
        return None
    if isinstance(v, list):
        m = {}
        for e in v:
            if isinstance(e, dict) and "Level" in e:
                m[int(e["Level"])] = e.get(chiave_valore)
        out, ultimo = [], None
        for l in range(1, livelli + 1):
            ultimo = m.get(l, ultimo)
            out.append(ultimo)
        return out
    return [v] * livelli


def compatta(lista, unita=""):
    if lista is None:
        return ""
    lista = ["0" if x in (None, "") else str(x) for x in lista]
    if all(x == "0" for x in lista):
        return ""
    if len(set(lista)) == 1:
        return lista[0] + unita + (" (tutti i livelli)" if len(lista) > 1 else "")
    return " / ".join(lista) + (" " + unita.strip() if unita else "")


def secondi(lista):
    if lista is None:
        return None
    out = []
    for x in lista:
        try:
            ms = int(float(x))
        except (TypeError, ValueError):
            out.append(x)
            continue
        out.append(("%g" % (ms / 1000)).replace(".", ","))
    return out


def pulisci(t):
    return re.sub(r"\^[0-9A-Fa-f]{6}", "", t).replace("\\\"", "\"").strip()


# ---------------------------------------------------------------- SKILL
SCHEDE_SKILL = [
    ("Novice", ["Novice"]), ("Swordman", ["Swordman"]), ("Mage", ["Mage"]), ("Archer", ["Archer"]),
    ("Acolyte", ["Acolyte"]), ("Merchant", ["Merchant"]), ("Thief", ["Thief"]),
    ("Knight", ["Knight"]), ("Crusader", ["Crusader"]), ("Wizard", ["Wizard"]), ("Sage", ["Sage"]),
    ("Hunter", ["Hunter"]), ("Bard", ["Bard"]), ("Dancer", ["Dancer"]), ("Priest", ["Priest"]),
    ("Monk", ["Monk"]), ("Blacksmith", ["Blacksmith"]), ("Alchemist", ["Alchemist"]),
    ("Assassin", ["Assassin"]), ("Rogue", ["Rogue"]),
    ("Lord Knight", ["Lord_Knight"]), ("Paladin", ["Paladin"]), ("High Wizard", ["High_Wizard"]),
    ("Professor", ["Professor"]), ("Sniper", ["Sniper"]), ("Clown", ["Clown"]), ("Gypsy", ["Gypsy"]),
    ("High Priest", ["High_Priest"]), ("Champion", ["Champion"]), ("Whitesmith", ["Whitesmith"]),
    ("Creator", ["Creator"]), ("Assassin Cross", ["Assassin_Cross"]), ("Stalker", ["Stalker"]),
    ("Super Novice", ["Supernovice"]), ("Gunslinger", ["Gunslinger"]), ("Ninja", ["Ninja"]),
]


def descrizioni_skill():
    t = (TRAD / "data/luafiles514/lua files/skillinfoz/skilldescript.lub").read_bytes().decode("cp949", "replace")
    out = {}
    for m in re.finditer(r"\[SKID\.(\w+)\] = \{(.*?)\n\t\}", t, re.S):
        out[m.group(1)] = [pulisci(x) for x in re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(2))]
    return out


def modifiche_skill(nomi):
    """Testo delle modifiche dal documento skill.html: nome inglese -> testo."""
    t = (RADICE / "tools/projectnt/documenti/skill.html").read_text(encoding="utf-8")
    out = {}
    for riga in re.findall(r"<tr>(.*?)</tr>", t, re.S):
        celle = [html.unescape(re.sub(r"<[^>]+>", " ", c)).split() for c in re.findall(r"<td[^>]*>(.*?)</td>", riga, re.S)]
        celle = [" ".join(c) for c in celle]
        if len(celle) >= 2:
            nome, testo = celle[-2], celle[-1]
            for n in re.split(r"\s*[/,]\s*", nome):
                if n.lower() in nomi:
                    out.setdefault(nomi[n.lower()], []).append(testo)
    return out


def dati_skill():
    albero = yaml_semplice((RADICE / "db/pre-re/skill_tree.yml").read_text(encoding="utf-8"))["Body"]
    per_job = {j["Job"]: [s["Name"] for s in (j.get("Tree") or [])] for j in albero}
    db = {s["Name"]: s for s in yaml_semplice((RADICE / "db/pre-re/skill_db.yml").read_text(encoding="utf-8"))["Body"]}
    per_id = {s["Id"]: n for n, s in db.items()}
    imp = yaml_semplice((RADICE / "db/import/skill_db.yml").read_text(encoding="utf-8")).get("Body") or []
    attuale = {n: dict(s) for n, s in db.items()}
    for s in imp:
        n = per_id.get(s["Id"])
        if n:
            unisci(attuale[n], {k: v for k, v in s.items() if k != "Id"})
    desc = descrizioni_skill()
    nomi = {}  # nome inglese -> skill, solo per le skill delle classi (MS_BASH dei mercenari e' anche "Bash")
    giocabili = {n for _, jobs in SCHEDE_SKILL for j in jobs for n in per_job.get(j, [])}
    for n, righe in desc.items():
        if righe and n in giocabili:
            nomi.setdefault(righe[0].lower(), n)
    mod = modifiche_skill(nomi)
    visti, schede = set(), {}
    for scheda, jobs in SCHEDE_SKILL:
        righe = []
        for job in jobs:
            for n in per_job.get(job, []):
                if n in visti or n not in db:
                    continue
                visti.add(n)
                righe += righe_skill(n, db[n], attuale[n], desc.get(n, []), mod.get(n))
        if righe:
            schede[scheda] = righe
    return schede


def righe_skill(n, o, a, d, mod):
    nome = (d[0] if d else o.get("Description", n)) + f" ({n})"
    liv = int(o.get("MaxLevel", 1))
    voci = []
    # descrizione ed effetto per livello dal client
    descr = " ".join(x for x in d[1:] if not x.startswith("[Lv") and not x.startswith("Max Level") and x
                     and not x.lower().startswith("comments")).replace("Description: ", "")
    descr = re.split(r"\s+Comments?:", descr)[0]
    descr = re.split(r"(?<=[.!])\s", descr)[0][:220]  # prima frase
    effetti = "\n".join(re.sub(r"^\[Lv (\d+)\]:\s*", r"Lv \1: ", x) for x in d if x.startswith("[Lv"))
    voci.append(("Descrizione", descr, descr))
    voci.append(("Effetto per livello", effetti or "-", effetti or "-"))
    if mod:
        voci[-1] = ("Effetto per livello", effetti or "-", "MODIFICATA: " + " ".join(mod))
    def req(s, k):
        r = s.get("Requires") or {}
        return r.get(k) if isinstance(r, dict) else None
    for etichetta, f, unita, chiave in [
            ("Costo SP", lambda s: req(s, "SpCost"), " SP", "Amount"),
            ("Tempo di lancio (s)", lambda s: s.get("CastTime"), "", "Time"),
            ("Ritardo dopo il lancio (s)", lambda s: s.get("AfterCastActDelay"), "", "Time"),
            ("Ricarica (s)", lambda s: s.get("Cooldown"), "", "Time"),
            ("Durata (s)", lambda s: s.get("Duration1"), "", "Time"),
            ("Portata (celle)", lambda s: s.get("Range"), "", "Size"),
            ("Colpi", lambda s: s.get("HitCount"), "", "Count")]:
        vo, va = per_livello(f(o), chiave, liv), per_livello(f(a), chiave, liv)
        if "(s)" in etichetta:
            vo, va = secondi(vo), secondi(va)
        if etichetta.startswith("Portata"):  # -1 = corpo a corpo
            vo = ["mischia" if str(x) in ("-1",) else x for x in vo] if vo else vo
            va = ["mischia" if str(x) in ("-1",) else x for x in va] if va else va
        so, sa = compatta(vo, unita if unita else ""), compatta(va, unita if unita else "")
        if so or sa:
            voci.append((etichetta, so or "0", sa or "0"))
    out = []
    for k, (voce, orig, att) in enumerate(voci):
        out.append([nome if k == 0 else "", voce, orig, UGUALE if att == orig else att, "", False, ""])
    return out


# ---------------------------------------------------------------- CARTE
POSIZIONI = [("Arma", "Right_Hand"), ("Armatura", "Armor"), ("Scudo", "Left_Hand"), ("Mantello", "Garment"),
             ("Calzature", "Shoes"), ("Accessorio", "Both_Accessory"), ("Copricapo", "Head_Top|Head_Mid|Head_Low")]


def dati_carte():
    import carte_descrizioni
    import carte_evolved
    import frammenti_carte
    trad = (TRAD / "SystemEN/LuaFiles514/itemInfo.lua").read_bytes().decode("cp949", "replace")

    def descr_client(i):
        m = re.search(r"(?ms)^\t\[%d\] = \{\r?\n.*?identifiedDisplayName = \"([^\"]*)\".*?identifiedDescriptionName = \{\r?\n(.*?)^\t\t\}" % i, trad)
        if not m:
            return None, ""
        eff = []
        for r in re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(2)):
            if r.startswith("Class:") or r.startswith("Compound on:") or r.startswith("Weight:"):
                break
            if r.startswith("^FFFFFF_"):
                eff.append("—")
                continue
            eff.append(pulisci(r))
        return m.group(1), "\n".join(eff).strip("—\n")
    testo = (RADICE / "db/pre-re/item_db_etc.yml").read_text(encoding="utf-8")
    carte = []
    for b in re.split(r"\n(?=  - Id: )", testo):
        m = re.match(r"  - Id: (\d+)\n    AegisName: (\S+)\n    Name: (.+)\n    Type: Card\n", b)
        if m:
            loc = re.findall(r"\n      (\w+): true", b.split("Locations:")[1]) if "Locations:" in b else []
            carte.append((int(m.group(1)), m.group(3).strip(), loc))
    schede = {nome: [] for nome, _ in POSIZIONI}
    for cid, nome_db, loc in carte:
        nome, orig = descr_client(cid)
        if not nome:
            continue
        scheda = next((s for s, l in POSIZIONI if any(x in l.split("|") for x in loc)), None)
        if not scheda:
            continue
        if cid in carte_descrizioni.DESCR:
            att = "\n".join(pulisci(x) for x in carte_descrizioni.DESCR[cid])
        else:
            att = UGUALE
        schede[scheda].append([nome, "Effetto", orig or "-", att, "", False, ""])
    # evolved
    ev = []
    for c in carte_evolved.carte_originali():
        ric = f"{c['copie']} x {c['nome']}, {c['zeny']:,} zeny".replace(",", ".")
        for mid, q, rf in c["materiali"]:
            ric += f", {q} x " + (f"+{rf} " if rf else "") + f"oggetto {mid}"
        ev.append([c["evo_nome"], "Effetto", "(nuova)", "\n".join(c["descr"]), "", False, ""])
        ev.append(["", "Ricetta (Card Researcher)", "(nuova)", ric, "", False, ""])  # nome solo sulla prima riga
    schede["Evolved"] = ev
    fr = frammenti_carte.lista()
    schede["Frammenti"] = [
        ["Regole dei frammenti", "Probabilita' di drop", "(nuovo)", f"{frammenti_carte.DROP_RATE / 100:g}% alla morte del mostro", "", False, ""],
        ["Regole dei frammenti", "Fusione (Card Researcher)", "(nuovo)", f"{frammenti_carte.FUSIONE[0]} frammenti + {frammenti_carte.FUSIONE[1]:,} zeny".replace(",", "."), "", False, ""],
        ["Regole dei frammenti", "Scambio", "(nuovo)", "Si possono scambiare e vendere", "", False, ""],
    ] + [[c["fr_nome"], "Cade da (ID mostri)", "(nuovo)", ", ".join(map(str, c["mob"])), "", False, ""] for c in fr]
    return schede


# ---------------------------------------------------------------- MAPPE
def spawn(testo):
    out = []
    for r in testo.splitlines():
        c = r.split("\t")
        if len(c) == 4 and c[1] in ("monster", "boss_monster") and not r.startswith("//"):
            pos = c[0].split(",")
            d = c[3].split(",")
            zona = "tutta la mappa" if len(pos) < 5 or pos[3:5] in (["0", "0"],) or pos[1:3] == ["0", "0"] else f"zona {pos[1]},{pos[2]} ({pos[3]}x{pos[4]})"
            resp = int(d[2]) if len(d) > 2 and d[2].strip().lstrip("-").isdigit() else 0
            out.append((pos[0], c[2].strip(), d[0], zona, int(d[1]), resp, c[1] == "boss_monster"))
    return out


def fmt_spawn(q, resp, mvp):
    t = f"{q}"
    if resp:
        minuti = resp / 60000
        t += f" (respawn {minuti:g} min)" if minuti >= 1 else f" (respawn {resp / 1000:g} s)"
    return t + (" MVP" if mvp else "")


def dati_mappe():
    schede = {}
    cart = RADICE / "npc/pre-re/mobs/dungeons"
    nostri = RADICE / "npc/custom/projectnt/mobs"
    for f in sorted(cart.glob("*.txt")):
        orig = spawn(f.read_text(encoding="utf-8", errors="replace"))
        mio = nostri / f.name
        att = spawn(mio.read_text(encoding="utf-8", errors="replace")) if mio.exists() else orig
        righe = []
        chiavi = []
        for s in orig + att:
            k = (s[0], s[1], s[3])
            if k not in chiavi:
                chiavi.append(k)
        for k in chiavi:
            o = [s for s in orig if (s[0], s[1], s[3]) == k]
            a = [s for s in att if (s[0], s[1], s[3]) == k]
            so = " + ".join(fmt_spawn(s[4], s[5], s[6]) for s in o) or "(nessuno)"
            sa = " + ".join(fmt_spawn(s[4], s[5], s[6]) for s in a) or "(tolto)"
            prima = not righe or not any(x[0] == k[0] for x in righe) and righe[-1][0] != k[0]
            righe.append([k[0] if prima else "", f"{k[1]} ({(o or a)[0][2]}), {k[2]}", so, UGUALE if sa == so else sa, "", False, ""])
        if righe:
            schede[f.stem] = righe
    hc = (RADICE / "npc/custom/projectnt/mappe_hardcore.txt").read_text(encoding="utf-8")
    # Originale: lo spawn della mappa normale da cui e' copiata la riga (stesso ordine, mappe_hardcore.py)
    import mappe_hardcore
    _, testo_normale = mappe_hardcore.leggi(mappe_hardcore.SPAWN)
    normali = [s for s in spawn(testo_normale) if s[0] in mappe_hardcore.MAPPE]
    righe, ultima = [], None
    for k, s in enumerate(spawn(hc)):  # nome della mappa solo sulla prima riga, come nelle altre schede
        n = normali[k] if k < len(normali) and mappe_hardcore.hc(normali[k][0]) == s[0] and normali[k][2] == s[2] else None
        orig = f"mappa normale: {fmt_spawn(n[4], n[5], n[6])}" if n else "(nuova)"
        righe.append([s[0] if s[0] != ultima else "", f"{s[1]} ({s[2]}), {s[3]}", orig, fmt_spawn(s[4], s[5], s[6]), "", False, ""])
        ultima = s[0]
    schede["hardcore"] = righe
    return schede


FOGLI = {
    "skill": ("Project NT - Skill", "Skill", "Voce",
              "Ogni scheda e' una classe. Ogni skill e' un blocco di righe: una riga per voce "
              "(descrizione, effetto per livello, SP, tempi, portata).",
              "Originale: la skill del Pre-Renewal ufficiale (descrizioni inglesi del client, valori del database)."),
    "carte": ("Project NT - Carte", "Carta", "Voce",
              "Ogni scheda e' un tipo di carta (dove si monta). Le schede Evolved e Frammenti hanno i nostri oggetti nuovi.",
              "Originale: l'effetto della carta nel Pre-Renewal ufficiale (descrizione inglese del client)."),
    "mappe": ("Project NT - Mappe", "Mappa", "Mostro e zona",
              "Ogni scheda e' un dungeon (il nome del file di spawn). Una riga per gruppo di mostri: quantita' e "
              "tempo di respawn. La scheda hardcore ha le copie hardcore delle mappe.",
              "Originale: gli spawn del Pre-Renewal ufficiale."),
}


def scrivi_xlsx(chiave, schede, percorso):
    from openpyxl import Workbook
    from openpyxl.formatting.rule import FormulaRule
    from openpyxl.styles import Alignment, Border, Font, PatternFill, Side
    titolo, col_a, col_b, come, orig = FOGLI[chiave]
    blu, bianco = PatternFill("solid", fgColor="1F3864"), Font(name="Arial", bold=True, color="FFFFFF")
    verde_chiaro = PatternFill("solid", fgColor="E2F0D9")
    testo, grassetto = Font(name="Arial", size=10), Font(name="Arial", size=10, bold=True)
    alto = Alignment(wrap_text=True, vertical="top")
    bordo = Border(top=Side(style="medium", color="1F3864"))
    wb = Workbook()
    ws = wb.active
    ws.title = "Leggimi"
    istr = [
        (titolo, Font(name="Arial", size=16, bold=True)),
        ("Aggiornato al 28/11/2026. Si rifa' con tools/projectnt/documenti/fogli_drive.py (repository del server).", testo),
        ("", testo),
        ("Come si legge", grassetto),
        (come, testo),
        (orig, testo),
        ("Attuale: com'e' oggi sul nostro server. \"uguale\" vuol dire che non e' cambiata. Le righe gialle sono quelle cambiate.", testo),
        ("", testo),
        ("Come proporre una modifica", grassetto),
        ("1. Scrivi il nuovo valore nella colonna Proposta (verde), sulla riga giusta. Puoi anche aggiungere righe sotto un blocco.", testo),
        ("2. In Note scrivi chi propone e perche'.", testo),
        ("3. Quando il gruppo e' d'accordo, spunta la casella Accettata: la riga diventa verde.", testo),
        ("4. Claude implementa le righe accettate sul server, aggiorna la colonna Attuale e svuota Proposta e Accettata.", testo),
        ("", testo),
        ("Colori", grassetto),
        ("Giallo: Attuale diversa da Originale (modificata da noi).", testo),
        ("Verde: proposta accettata, da implementare.", testo),
        ("Colonne verdi chiare: Proposta e Note, quelle da compilare.", testo),
    ]
    for i, (t, f) in enumerate(istr, 1):
        c = ws.cell(row=i, column=1, value=t)
        c.font, c.alignment = f, Alignment(wrap_text=True, vertical="top")
    ws.column_dimensions["A"].width = 120
    ws.sheet_view.showGridLines = False
    intest = [col_a, col_b, "Originale", "Attuale", "Proposta", "Accettata", "Note (chi propone, perche')"]
    larghezze = {"A": 30, "B": 24, "C": 60, "D": 60, "E": 45, "F": 11, "G": 35}
    for nome, righe in schede.items():
        s = wb.create_sheet(nome[:31])
        s.append(intest)
        for c in s[1]:
            c.fill, c.font, c.alignment = blu, bianco, Alignment(vertical="center", wrap_text=True)
        for r in righe:
            s.append(list(r[:4]) + ["", None, ""])
        n = len(righe) + 1
        for row in s.iter_rows(min_row=2, max_row=n, max_col=7):
            primo = bool(row[0].value)
            for c in row:
                c.font, c.alignment = testo, alto
                if primo:
                    c.border = bordo
            row[0].font = grassetto
            row[4].fill = row[6].fill = verde_chiaro
        for k, w in larghezze.items():
            s.column_dimensions[k].width = w
        s.freeze_panes = "C2"
        s.auto_filter.ref = f"A1:G{n}"
        giallo = PatternFill("solid", fgColor="FFF2CC", bgColor="FFF2CC")
        verde = PatternFill("solid", fgColor="C6EFCE", bgColor="C6EFCE")
        s.conditional_formatting.add(f"A2:G{n + 500}", FormulaRule(formula=["$F2=TRUE"], fill=verde))
        s.conditional_formatting.add(f"B2:D{n + 500}", FormulaRule(formula=['AND($D2<>"",$D2<>"uguale")'], fill=giallo))
    wb.save(percorso)


def main():
    uscita = Path(sys.argv[1])
    uscita.mkdir(parents=True, exist_ok=True)
    for nome, f in [("skill", dati_skill), ("carte", dati_carte), ("mappe", dati_mappe)]:
        d = f()
        d = {k: [r[:4] for r in v] for k, v in d.items()}  # solo Nome, Voce, Originale, Attuale
        (uscita / f"{nome}.json").write_text(json.dumps(d, ensure_ascii=False), encoding="utf-8")
        scrivi_xlsx(nome, d, uscita / f"{nome}.xlsx")
        print(nome, {k: len(v) for k, v in d.items()}, len(json.dumps(d, ensure_ascii=False)) // 1024, "KB")


if __name__ == "__main__":
    main()
