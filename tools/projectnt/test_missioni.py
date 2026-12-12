"""Prove dei due comandi su una copia isolata dei dati di Project NT."""
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest


RADICE = Path(__file__).resolve().parents[2]
SCRIPT = "tools/projectnt/missioni.py"
REGISTRO = "tools/projectnt/missioni_id.json"
QUEST = "db/import/quest_db_missioni.yml"
USCITE = (REGISTRO, QUEST, "db/import/quest_db.yml", "npc/custom/projectnt/missioni.txt",
          "tools/projectnt/documenti/missioni.html")


class Missioni(unittest.TestCase):
    def setUp(self):
        cartella = tempfile.TemporaryDirectory()
        self.addCleanup(cartella.cleanup)
        self.base = Path(cartella.name)
        for modello in (*USCITE, SCRIPT, "db/mob_db.yml", "db/pre-re/mob_db.yml", "db/import/mob_db*.yml",
                        "db/pre-re/item_db_usable.yml", "npc/pre-re/scripts_monsters.conf",
                        "npc/custom/projectnt/dungeon_rework.conf", "npc/pre-re/mobs/*/*.txt",
                        "npc/custom/projectnt/mobs/*.txt"):
            for file in RADICE.glob(modello):
                copia = self.base / file.relative_to(RADICE)
                copia.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(file, copia)

    def esegui(self, *opzioni):
        return subprocess.run([sys.executable, "-B", SCRIPT, *opzioni], cwd=self.base,
                              capture_output=True, text=True)

    def uscite(self):
        return {f: (self.base / f).read_bytes() for f in USCITE if (self.base / f).exists()}

    def livello_zombie(self):
        pagina = (self.base / "tools/projectnt/documenti/missioni.html").read_text(encoding="utf-8")
        return int(re.search(r"<td>Zombie</td><td>\d+</td><td>(\d+)</td>", pagina)[1])

    def test_disattiva_aggressivita(self):
        prima = self.livello_zombie()
        file = self.base / "db/import/mob_db_bilanciamento.yml"
        testo = file.read_text(encoding="utf-8")
        file.write_text(testo.replace("  - Id: 1015\n", "  - Id: 1015\n    Modes:\n      Aggressive: false\n"),
                        encoding="utf-8")
        risultato = self.esegui()
        self.assertEqual(risultato.returncode, 0, risultato.stderr)
        # Zombie eredita Ai 04: disattivare Aggressive toglie i quattro livelli di bonus.
        self.assertEqual(self.livello_zombie(), prima - 4)

    def test_ai_sostituisce_modi_precedenti(self):
        prima = self.livello_zombie()
        for percorso, campi in (("db/pre-re/mob_db.yml", "    Modes:\n      Aggressive: true\n"),
                                ("db/import/mob_db_bilanciamento.yml", "    Ai: 01\n")):
            file = self.base / percorso
            testo = file.read_text(encoding="utf-8")
            file.write_text(testo.replace("  - Id: 1015\n", "  - Id: 1015\n" + campi), encoding="utf-8")
        risultato = self.esegui()
        self.assertEqual(risultato.returncode, 0, risultato.stderr)
        self.assertEqual(self.livello_zombie(), prima - 4)

    def test_registro_incompleto(self):
        # Un conflitto risolto male ha perso la coppia di Zombie proprio quando cambia lo spawn.
        registro = self.base / REGISTRO
        dati = json.loads(registro.read_text(encoding="utf-8"))
        del dati["1015"]
        registro.write_text(json.dumps(dati), encoding="utf-8")
        with (self.base / "db/pre-re/mob_db.yml").open("a", encoding="utf-8") as f:
            f.write("\n  - Id: 30000\n    AegisName: NUOVO\n    Name: Nuovo\n    Level: 15\n"
                    "    Ai: 20\n    Hp: 534\n    BaseExp: 50\n")
        for file in self.base.glob("npc/**/*.txt"):
            testo = file.read_bytes()
            if b"\t1015," in testo:
                file.write_bytes(testo.replace(b"\t1015,", b"\t30000,"))
        prima = self.uscite()
        risultato = self.esegui()
        self.assertNotEqual(risultato.returncode, 0, risultato.stdout)
        self.assertIn("1015", risultato.stderr)
        self.assertTrue(prima == self.uscite(), "File modificati dopo il rifiuto")

    def test_confronta_uccisioni(self):
        file = self.base / QUEST
        testo = file.read_text(encoding="utf-8")
        inizio, resto = testo.split("  - Id: 95001\n")
        valore = resto.split("Count: ", 1)[1].splitlines()[0]
        file.write_text(inizio + "  - Id: 95001\n" + resto.replace("Count: " + valore, "Count: 999", 1),
                        encoding="utf-8")
        prima = self.uscite()
        risultato = self.esegui("--confronta")
        self.assertIn(f"Quest 95001: uccisioni diverse (database 999, NPC {valore})", risultato.stdout)
        self.assertEqual(prima, self.uscite())

    def test_confronta_mostro_sconosciuto(self):
        file = self.base / QUEST
        testo = file.read_text(encoding="utf-8")
        inizio, resto = testo.split("  - Id: 95001\n")
        nome = resto.split("Mob: ", 1)[1].splitlines()[0]
        file.write_text(inizio + "  - Id: 95001\n" + resto.replace("Mob: " + nome, "Mob: INESISTENTE", 1),
                        encoding="utf-8")
        prima = self.uscite()
        risultato = self.esegui("--confronta")
        self.assertNotEqual(risultato.returncode, 0, risultato.stdout)
        self.assertIn("Quest 95001: mostro sconosciuto INESISTENTE", risultato.stdout)
        self.assertEqual(prima, self.uscite())

    def test_quest_solo_nel_database(self):
        with (self.base / QUEST).open("a", encoding="utf-8") as file:
            file.write('  - Id: 95997\n    Title: "Hunt Poring"\n    Targets:\n'
                       '      - Mob: PORING\n        Count: 20\n')
        prima = self.uscite()
        risultato = self.esegui()
        self.assertIn("Quest 95997: presente solo nel database (PORING)", risultato.stdout)
        self.assertNotEqual(risultato.returncode, 0)
        self.assertEqual(prima, self.uscite())

    def test_registro_incompleto_senza_npc(self):
        (self.base / "npc/custom/projectnt/missioni.txt").unlink()
        registro = self.base / REGISTRO
        dati = json.loads(registro.read_text(encoding="utf-8"))
        del dati["1015"]
        registro.write_text(json.dumps(dati), encoding="utf-8")
        risultato = self.esegui("--confronta")
        self.assertNotEqual(risultato.returncode, 0, risultato.stdout)
        self.assertIn("95032", risultato.stderr)

    def test_id_scambiati_senza_npc(self):
        (self.base / "npc/custom/projectnt/missioni.txt").unlink()
        registro = self.base / REGISTRO
        dati = json.loads(registro.read_text(encoding="utf-8"))
        dati["1015"], dati["1095"] = dati["1095"], dati["1015"]
        registro.write_text(json.dumps(dati), encoding="utf-8")
        prima = self.uscite()
        risultato = self.esegui()
        self.assertNotEqual(risultato.returncode, 0, risultato.stdout)
        self.assertIn("95028", risultato.stderr)
        self.assertEqual(prima, self.uscite())

    def test_confronta_tutti_gli_id_scambiati(self):
        registro = self.base / REGISTRO
        dati = json.loads(registro.read_text(encoding="utf-8"))
        dati["1015"], dati["1095"] = dati["1095"], dati["1015"]
        registro.write_text(json.dumps(dati), encoding="utf-8")
        prima = self.uscite()
        risultato = self.esegui("--confronta")
        self.assertNotEqual(risultato.returncode, 0)
        for cambio in ("95032 -> 95028", "96032 -> 96028", "95028 -> 95032", "96028 -> 96032"):
            self.assertIn(cambio, risultato.stderr)
        self.assertNotIn("Traceback", risultato.stderr)
        self.assertEqual(prima, self.uscite())

    def test_errori_diversi_nello_stesso_registro(self):
        registro = self.base / REGISTRO
        dati = json.loads(registro.read_text(encoding="utf-8"))
        del dati["1015"]["w"]
        dati["1015"]["d"] = 95028  # gia' usato da Andre
        dati["1095"]["w"] = 97000
        registro.write_text(json.dumps(dati), encoding="utf-8")
        prima = self.uscite()
        risultato = self.esegui()
        self.assertNotEqual(risultato.returncode, 0)
        for cambio in ("96032 -> mancante", "95032 -> 95028", "96028 -> 97000"):
            self.assertIn(cambio, risultato.stderr)
        self.assertEqual(prima, self.uscite())


if __name__ == "__main__":
    unittest.main()
