r"""Project NT: elenco delle skill dei giocatori per la scheda Effects di Project NT Settings (Skill animations).

Scrive tools/projectnt/dll/skill_elenco.inc: una riga { id, "NOME_AEGIS", "Nome inglese" } per ogni skill che un
giocatore puo' imparare (db/pre-re/skill_tree.yml + db/import/skill_tree.yml) e che si usa (le passive non hanno
animazioni: senza TargetType in skill_db). Nome inglese = Description di skill_db (import compreso).
L'icona la DLL la legge dal client: data\texture\<interfaccia utente>\item\<nome aegis minuscolo>.bmp.

Va rifatto quando cambiano le skill dei giocatori, poi si ricompila la DLL.
Uso: python tools/projectnt/skill_animazioni.py
"""
import re
from pathlib import Path

RADICE = Path(__file__).resolve().parents[2]
USCITA = Path(__file__).resolve().parent / "dll" / "skill_elenco.inc"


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


def main():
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
    righe = []
    for i in sorted(skill):
        c = skill[i]
        if c.get("Name") not in nomi_albero or "TargetType" not in c:
            continue
        nome = c.get("Description", c["Name"]).replace("\\", "").replace('"', "'")
        righe.append(f'\t{{ {i}, "{c["Name"]}", "{nome}" }},')
    USCITA.write_text("// Generato da tools/projectnt/skill_animazioni.py: non modificare a mano.\n"
                      + "\n".join(righe) + "\n", encoding="utf-8", newline="\n")
    print(f"{len(righe)} skill in {USCITA}")


if __name__ == "__main__":
    main()
