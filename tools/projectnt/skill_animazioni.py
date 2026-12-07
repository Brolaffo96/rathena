r"""Project NT: elenco delle skill dei giocatori per la scheda Effects di Project NT Settings (Skill animations).

Scrive tools/projectnt/dll/skill_elenco.inc: una riga { id, "NOME_AEGIS", "nome nel gioco", "altro nome" } per ogni
skill che un giocatore puo' imparare (db/pre-re/skill_tree.yml + db/import/skill_tree.yml) e che si usa (le passive
non hanno animazioni: senza TargetType in skill_db).
- Nome nel gioco = SkillName di skillinfolist.lub del client (il primo GRF di DATA.INI che lo contiene, come fa il
  client: di solito il nostro projectnt.grf), cosi' la tendina usa gli stessi nomi della finestra delle skill
  (es. CR_PROVIDENCE = "Providence", per rAthena "Resistant Souls").
- Altro nome = Description di skill_db se e' diverso: la ricerca trova anche quello.
Senza il client si usano i nomi di rAthena (con un avviso).
L'icona la DLL la legge dal client: data\texture\<interfaccia utente>\item\<nome aegis minuscolo>.bmp.

Scrive anche tools/projectnt/dll/skill_terra.inc per la sezione "Ground skills": le skill dei giocatori che mettono
aree a terra (blocco Unit: di skill_db), con i numeri delle loro unita' (UNT_* di src/map/skill.hpp, quelli che il
client riceve in ZC_SKILL_ENTRY): { id, "AEGIS", "nome", "altro", unita', unita' alternativa }. Escluse le trappole
(IsTrap: invisibili o trasparenti darebbero un vantaggio), le unita' invisibili (Dummyskill) e le aure di gilda.

Scrive anche tools/projectnt/dll/skill_stati.inc: { EFST, id della skill } per gli stati che danno le skill dei giocatori
(campo Status: di skill_db, o DurationLookup: di status.yml; numero EFST dall'enum efst_type di src/map/status.hpp): la DLL
lo usa per le aure che il client crea dai pacchetti di stato (per es. un giocatore buffato che entra nella visuale).
E tools/projectnt/dll/unita_trappole.inc: i numeri delle unita' delle trappole (restano sempre normali).

Va rifatto quando cambiano le skill dei giocatori o i loro nomi nel client, poi si ricompila la DLL.
Uso: python tools/projectnt/skill_animazioni.py [cartella del client]   (predefinita C:\ProjectNT\Client2022)
"""
import configparser
import re
import sys
from pathlib import Path

RADICE = Path(__file__).resolve().parents[2]
USCITA = Path(__file__).resolve().parent / "dll" / "skill_elenco.inc"
USCITA_TERRA = Path(__file__).resolve().parent / "dll" / "skill_terra.inc"
USCITA_STATI = Path(__file__).resolve().parent / "dll" / "skill_stati.inc"
USCITA_TRAPPOLE = Path(__file__).resolve().parent / "dll" / "unita_trappole.inc"
SKILLINFO = r"data\luafiles514\lua files\skillinfoz\skillinfolist.lub"


def nomi_client(client):
    """NOME_AEGIS -> SkillName dal client (vuoto se non si trova)"""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from bgm_mappe import leggi_grf
    ini = configparser.ConfigParser()
    ini.read(client / "DATA.INI")
    if "Data" not in ini:
        return {}
    for k in sorted(ini["Data"], key=int):
        dati = leggi_grf(client / ini["Data"][k], SKILLINFO)
        if dati is not None:
            print(f"nomi delle skill da {ini['Data'][k]}")
            testo = dati.decode("latin-1")
            return dict(re.findall(r'\[SKID\.(\w+)\]\s*=\s*\{\s*"\w+",\s*SkillName\s*=\s*"([^"]*)"', testo))
    return {}


def blocchi_skill(testo):
    """id -> dizionario dei campi semplici (Name, Description, TargetType) di skill_db.yml"""
    out = {}
    for b in re.split(r"\n  - Id: ", "\n" + testo)[1:]:
        m = re.match(r"(\d+)", b)
        if not m:
            continue
        campi = {"Id": int(m.group(1))}
        for k in ("Name", "Description", "TargetType", "Status"):
            c = re.search(r"^    " + k + r": (.+)$", b, re.M)
            if c:
                campi[k] = c.group(1).strip().strip('"')
        u = re.search(r"^    Unit:\n((?:      .*\n?)+)", b, re.M)
        if u:
            for k in ("Id", "AlternateId"):
                c = re.search(r"^      " + k + r": (\w+)", u.group(1), re.M)
                if c:
                    campi["Unit" + k] = c.group(1)
        campi["IsTrap"] = re.search(r"^      IsTrap: true", b, re.M) is not None
        out[campi["Id"]] = campi
    return out


def unita_numeri():
    """UNT_NOME -> numero, dall'enum e_skill_unit_id di src/map/skill.hpp"""
    testo = (RADICE / "src/map/skill.hpp").read_text(encoding="utf-8")
    blocco = testo[testo.index("enum e_skill_unit_id :"):]
    blocco = blocco[blocco.index("{") + 1:blocco.index("};")]
    out, v = {}, -1
    for riga in blocco.splitlines():
        m = re.match(r"\s*(UNT_\w+)\s*(?:=\s*(\w+))?\s*,", riga)
        if m:
            v = int(m.group(2), 0) if m.group(2) else v + 1
            out[m.group(1)] = v
    return out


def efst_numeri():
    """EFST_NOME -> numero, dall'enum efst_type di src/map/status.hpp"""
    testo = (RADICE / "src/map/status.hpp").read_text(encoding="utf-8")
    blocco = testo[testo.index("enum efst_type"):]
    blocco = blocco[blocco.index("{") + 1:blocco.index("};")]
    out, v = {}, -1
    for riga in blocco.splitlines():
        m = re.match(r"\s*(EFST_\w+)\s*(?:=\s*(-?\w+))?\s*,", riga)
        if m:
            v = int(m.group(2), 0) if m.group(2) else v + 1
            out[m.group(1)] = v
    return out


def stati_db():
    """nome dello stato -> {Icon, DurationLookup} da db/pre-re/status.yml + db/import/status.yml"""
    out = {}
    for f in ("db/pre-re/status.yml", "db/import/status.yml"):
        p = RADICE / f
        if not p.exists():
            continue
        for b in re.split(r"\n  - Status: ", "\n" + p.read_text(encoding="utf-8"))[1:]:
            campi = out.setdefault(b.split("\n", 1)[0].strip(), {})
            for k in ("Icon", "DurationLookup"):
                c = re.search(r"^    " + k + r": (\w+)", b, re.M)
                if c:
                    campi[k] = c.group(1)
    return out


def pulito(t):
    return t.replace("\\", "").replace('"', "'")


def main():
    client = Path(sys.argv[1] if len(sys.argv) > 1 else r"C:\ProjectNT\Client2022")
    gioco = nomi_client(client)
    if not gioco:
        print(f"ATTENZIONE: skillinfolist.lub non trovato in {client}: uso i nomi di rAthena")
    skill = {}
    for f in ("db/pre-re/skill_db.yml", "db/import/skill_db.yml"):
        p = RADICE / f
        if p.exists():
            for i, c in blocchi_skill(p.read_text(encoding="utf-8")).items():
                skill.setdefault(i, {}).update(c)
    nomi_albero = set()
    for f in ("db/pre-re/skill_tree.yml", "db/import/skill_tree.yml"):
        p = RADICE / f
        if p.exists():
            nomi_albero |= set(re.findall(r"- Name: (\w+)", p.read_text(encoding="utf-8")))
    righe, senza, terra, elenco, trappole = [], [], [], [], set()
    numeri = unita_numeri()
    for i in sorted(skill):
        c = skill[i]
        if c.get("Name") not in nomi_albero or "TargetType" not in c:
            continue
        server = pulito(c.get("Description", c["Name"]))
        if gioco and c["Name"] not in gioco:
            senza.append(c["Name"])
        nome = pulito(gioco.get(c["Name"], server))
        altro = server if server != nome else ""
        elenco.append(i)
        righe.append(f'\t{{ {i}, "{c["Name"]}", "{nome}", "{altro}" }},')
        uid = c.get("UnitId")
        if uid and c["IsTrap"]:
            for u in (uid, c.get("UnitAlternateId")):
                if u and numeri.get("UNT_" + u.upper()) is not None:
                    trappole.add(numeri["UNT_" + u.upper()])
        if uid and not c["IsTrap"] and uid.upper() != "DUMMYSKILL" and not c["Name"].startswith("GD_"):
            u1 = numeri.get("UNT_" + uid.upper())
            u2 = numeri.get("UNT_" + c["UnitAlternateId"].upper(), 0) if "UnitAlternateId" in c else 0
            if u1 is None:
                print("unita' sconosciuta:", c["Name"], uid)
            else:
                terra.append(f'\t{{ {i}, "{c["Name"]}", "{nome}", "{altro}", {u1}, {u2} }},')
    USCITA.write_text("// Generato da tools/projectnt/skill_animazioni.py: non modificare a mano.\n"
                      + "\n".join(righe) + "\n", encoding="utf-8", newline="\n")
    print(f"{len(righe)} skill in {USCITA}")
    USCITA_TERRA.write_text("// Generato da tools/projectnt/skill_animazioni.py: non modificare a mano.\n"
                            + "\n".join(terra) + "\n", encoding="utf-8", newline="\n")
    print(f"{len(terra)} skill a terra in {USCITA_TERRA}")
    # Stati -> skill (aure create dai pacchetti di stato): prima il campo Status: della skill, poi DurationLookup:
    efst, stati = efst_numeri(), stati_db()
    usate = {skill[i]["Name"]: (i, skill[i].get("Status")) for i in elenco}
    per_efst = {}
    for i, st in usate.values():
        icona = stati.get(st, {}).get("Icon") if st else None
        if icona and efst.get(icona, -1) >= 0:
            per_efst.setdefault(efst[icona], i)
    for campi in stati.values():
        sk, icona = usate.get(campi.get("DurationLookup", "")), campi.get("Icon")
        if sk and icona and efst.get(icona, -1) >= 0:
            per_efst.setdefault(efst[icona], sk[0])
    USCITA_STATI.write_text("// Generato da tools/projectnt/skill_animazioni.py: non modificare a mano. { EFST, skill }\n"
                            + "\n".join(f"\t{{ {e}, {i} }}," for e, i in sorted(per_efst.items())) + "\n",
                            encoding="utf-8", newline="\n")
    print(f"{len(per_efst)} stati in {USCITA_STATI}")
    USCITA_TRAPPOLE.write_text("// Generato da tools/projectnt/skill_animazioni.py: non modificare a mano. Unita' delle "
                               "trappole (UNT_*): restano sempre normali.\n"
                               + "\n".join(f"\t{u}," for u in sorted(trappole)) + "\n", encoding="utf-8", newline="\n")
    print(f"{len(trappole)} unita' trappola in {USCITA_TRAPPOLE}")
    if senza:
        print("Non nel client (nome di rAthena):", ", ".join(senza))


if __name__ == "__main__":
    main()
