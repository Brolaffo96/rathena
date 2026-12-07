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

Va rifatto quando cambiano le skill dei giocatori o i loro nomi nel client, poi si ricompila la DLL.
Uso: python tools/projectnt/skill_animazioni.py [cartella del client]   (predefinita C:\ProjectNT\Client2022)
"""
import configparser
import re
import sys
from pathlib import Path

RADICE = Path(__file__).resolve().parents[2]
USCITA = Path(__file__).resolve().parent / "dll" / "skill_elenco.inc"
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
        for k in ("Name", "Description", "TargetType"):
            c = re.search(r"^    " + k + r": (.+)$", b, re.M)
            if c:
                campi[k] = c.group(1).strip().strip('"')
        out[campi["Id"]] = campi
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
    righe, senza = [], []
    for i in sorted(skill):
        c = skill[i]
        if c.get("Name") not in nomi_albero or "TargetType" not in c:
            continue
        server = pulito(c.get("Description", c["Name"]))
        if gioco and c["Name"] not in gioco:
            senza.append(c["Name"])
        nome = pulito(gioco.get(c["Name"], server))
        altro = server if server != nome else ""
        righe.append(f'\t{{ {i}, "{c["Name"]}", "{nome}", "{altro}" }},')
    USCITA.write_text("// Generato da tools/projectnt/skill_animazioni.py: non modificare a mano.\n"
                      + "\n".join(righe) + "\n", encoding="utf-8", newline="\n")
    print(f"{len(righe)} skill in {USCITA}")
    if senza:
        print("Non nel client (nome di rAthena):", ", ".join(senza))


if __name__ == "__main__":
    main()
