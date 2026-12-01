"""Crea il foglio vuoto "Project NT - Achievement e titoli" (.xlsx da caricare su Drive come Google Sheet).

Uso: python tools/projectnt/documenti/foglio_achievement.py CARTELLA
Il gruppo riempie una riga per achievement; quando una riga ha "Pronta" spuntata, Claude la porta nel server
(db/import/achievement_db.yml) e nel client (SystemEN/achievements.lub e titletable.lub).
"""
import sys
from pathlib import Path

from openpyxl import Workbook
from openpyxl.styles import Alignment, Font, PatternFill
from openpyxl.worksheet.datavalidation import DataValidation

COLONNE = ["Id", "Categoria", "Nome (inglese)", "Descrizione (inglese)", "Obiettivo", "Dettagli dell'obiettivo",
           "Ricompensa (oggetti, zeny, EXP)", "Titolo (inglese)", "Stile del titolo (per dopo)", "Punti", "Pronta",
           "Note"]
ESEMPI = [
    [800001, "Livello", "Road to the top", "Reach base level 99.", "Livello base", "99", "",
     "The Legendary", "Leggendario: arancione, bordi stellati", 50, False, "Esempio: da cambiare o cancellare"],
    [800002, "Mostri", "Poring hunter", "Defeat 1,000 Porings.", "Uccidi mostri", "Poring x 1000",
     "10 Poring Card? (da decidere)", "Poring Hunter", "Normale", 10, False, "Esempio"],
    [800003, "MVP", "First blood", "Defeat your first MVP.", "Uccidi un MVP", "Qualsiasi MVP x 1", "1 Old Card Album",
     "Hero", "Dorato", 30, False, "Esempio"],
    [800004, "Missioni", "Always on duty", "Complete 30 daily missions.", "Missioni giornaliere", "30",
     "100 Mission Coin (se le facciamo)", "Dutiful", "Normale", 20, False, "Esempio: con la Missions Board"],
]
LEGGIMI = [
    "Project NT - Achievement e titoli",
    "",
    "Un achievement e' un obiettivo (es. 'raggiungi il livello 99'): quando lo completi, la finestra degli achievement",
    "(tasto del menu) ti fa ritirare la ricompensa e, se c'e', il titolo. Il titolo si sceglie nella scheda 'Title'",
    "della finestra dell'equipaggiamento e compare sopra il nome del personaggio.",
    "",
    "Come si usa questo foglio:",
    "- Una riga per achievement, nella scheda 'Achievement'. Le righe di esempio si possono cambiare o cancellare.",
    "- Id: lasciatelo vuoto, lo mette Claude (i nostri partono da 800001).",
    "- Categoria: per raggrupparli nella finestra (Livello, Mostri, MVP, Missioni, PvP, Esplorazione, Oggetti...).",
    "- Nome, Descrizione e Titolo in inglese, come il resto del gioco.",
    "- Obiettivo: cosa bisogna fare. Si possono fare facilmente: livello base o job, uccidere N mostri di un tipo,",
    "  uccidere un MVP, avere un oggetto, spendere/guadagnare zeny, completare missioni, sposarsi, cambiare classe.",
    "  Altro (PvP, dungeon, battleground) si puo' fare quando esisteranno quei sistemi.",
    "- Ricompensa: oggetti (nome e quantita'), zeny, EXP, oppure niente (solo il titolo).",
    "- Stile del titolo: colore, font, decorazioni (es. bordi stellati per i leggendari, coppa per i campioni).",
    "  Per ora i titoli hanno tutti lo stesso aspetto: gli stili arrivano con l'estensione del client.",
    "- Punti: i punti degli achievement (servono per i 'livelli' degli achievement nella finestra).",
    "- Pronta: spuntatela quando la riga e' decisa. Claude porta nel gioco solo le righe pronte.",
    "- Note: per discutere.",
]


def main():
    uscita = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    wb = Workbook()
    ws = wb.active
    ws.title = "Leggimi"
    for i, r in enumerate(LEGGIMI, 1):
        ws.cell(i, 1, r)
    ws["A1"].font = Font(bold=True, size=14)
    ws.column_dimensions["A"].width = 120
    a = wb.create_sheet("Achievement")
    a.append(COLONNE)
    for c in a[1]:
        c.font = Font(bold=True, color="FFFFFF")
        c.fill = PatternFill("solid", fgColor="4F6D8F")
        c.alignment = Alignment(wrap_text=True, vertical="top")
    for r in ESEMPI:
        a.append(r)
    larghezze = [9, 14, 22, 34, 20, 24, 30, 20, 30, 7, 8, 30]
    for i, w in enumerate(larghezze):
        a.column_dimensions[chr(65 + i)].width = w
    a.freeze_panes = "A2"
    dv = DataValidation(type="list", formula1='"TRUE,FALSE"', allow_blank=True)
    a.add_data_validation(dv)
    dv.add("K2:K500")
    f = uscita / "Project NT - Achievement e titoli.xlsx"
    wb.save(f)
    print(f)


if __name__ == "__main__":
    main()
