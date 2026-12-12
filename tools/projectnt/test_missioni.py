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
NPC = "npc/custom/projectnt/missioni.txt"
USCITE = (REGISTRO, QUEST, "db/import/quest_db.yml", NPC, "tools/projectnt/documenti/missioni.html")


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

    def leggi_registro(self):
        return json.loads((self.base / REGISTRO).read_text(encoding="utf-8"))

    def salva_registro(self, dati):
        (self.base / REGISTRO).write_text(json.dumps(dati), encoding="utf-8")

    def scambia_quest_zombie_e_andre(self):
        dati = self.leggi_registro()
        dati["1015"], dati["1095"] = dati["1095"], dati["1015"]
        self.salva_registro(dati)

    def cambia_campo_quest(self, id_quest, campo, valore):
        file = self.base / QUEST
        testo = file.read_text(encoding="utf-8")
        intestazione = f"  - Id: {id_quest}\n"
        inizio, resto = testo.split(intestazione)
        blocco, separatore, seguito = resto.partition("  - Id: ")
        precedente = blocco.split(f"{campo}: ", 1)[1].splitlines()[0]
        blocco = blocco.replace(f"{campo}: {precedente}", f"{campo}: {valore}", 1)
        file.write_text(inizio + intestazione + blocco + separatore + seguito, encoding="utf-8")
        return precedente

    def aggiungi_campi_zombie(self, percorso, campi):
        file = self.base / percorso
        testo = file.read_text(encoding="utf-8")
        intestazione = "  - Id: 1015\n"
        self.assertIn(intestazione, testo)
        file.write_text(testo.replace(intestazione, intestazione + campi, 1), encoding="utf-8")

    def livello_zombie(self):
        pagina = (self.base / "tools/projectnt/documenti/missioni.html").read_text(encoding="utf-8")
        return int(re.search(r"<td>Zombie</td><td>\d+</td><td>(\d+)</td>", pagina)[1])

    def cambia_footer_mostri(self, footer):
        file = self.base / "db/import/mob_db.yml"
        inizio, _ = file.read_text(encoding="utf-8").split("\nFooter:")
        file.write_text(inizio + "\n" + footer, encoding="utf-8")

    def test_confronta_import_con_rientro_diverso(self):
        self.cambia_footer_mostri(
            "Footer:\n"
            "    Imports:\n"
            "        - Path: db/import/mob_db_dummy.yml\n"
            "        - Path: 'db/import/mob_db_bilanciamento.yml'  # dopo il manichino\n")
        prima = self.uscite()
        risultato = self.esegui("--confronta")
        self.assertEqual(risultato.returncode, 0, risultato.stderr)
        for voce in ("Fascia", "Uccisioni", "Ricompense"):
            self.assertIn(f"{voce}: 0", risultato.stdout.splitlines())
        self.assertEqual(prima, self.uscite())

    def test_solo_i_campi_della_voce_filtrano_un_import(self):
        # Confrontiamo due generazioni: Git puo' cambiare i fine riga al checkout.
        risultato = self.esegui()
        self.assertEqual(risultato.returncode, 0, risultato.stderr)
        riferimento = self.uscite()
        # Mode e Generator allo stesso livello di Imports non devono escludere il bilanciamento.
        for prima, dopo in (("", "  Mode: Renewal\n"), ("  Mode: Renewal\n", "  Generator: true\n")):
            with self.subTest(prima=prima, dopo=dopo):
                self.cambia_footer_mostri(
                    "Footer:\n" + prima +
                    "  Imports:\n"
                    "  - Path: db/re/mob_db.yml\n"
                    "    Mode: Renewal\n"
                    "  - Path: db/import/solo_generatore.yml\n"
                    "    Generator: true\n"
                    "  - Path: db/import/mob_db_dummy.yml\n"
                    "    Mode: Prerenewal\n"
                    "  - Path: db/import/mob_db_bilanciamento.yml\n" + dopo)
                risultato = self.esegui()
                self.assertEqual(risultato.returncode, 0, risultato.stderr)
                self.assertTrue(riferimento == self.uscite(), risultato.stdout)

    def test_import_non_supportato_blocca_la_scrittura(self):
        elenco = "[{Path: db/import/mob_db_dummy.yml}, {Path: db/import/mob_db_bilanciamento.yml}]"
        for footer in (f"Footer:\n  Imports: {elenco}\n",
                       f"Footer: {{Imports: {elenco}}}\n",
                       "Footer:\n  Imports:\n  - Path: db/import/mob_db_dummy.yml\n"
                       "  - {Path: db/import/mob_db_bilanciamento.yml}\n"):
            with self.subTest(footer=footer):
                self.cambia_footer_mostri(footer)
                prima = self.uscite()
                risultato = self.esegui()
                self.assertNotEqual(risultato.returncode, 0)
                self.assertIn("db/import/mob_db.yml", risultato.stderr)
                self.assertIn("Imports", risultato.stderr)
                self.assertNotIn("Traceback", risultato.stderr)
                self.assertEqual(prima, self.uscite())

    def test_disattiva_aggressivita(self):
        prima = self.livello_zombie()
        self.aggiungi_campi_zombie("db/import/mob_db_bilanciamento.yml", "    Modes:\n      Aggressive: false\n")
        risultato = self.esegui()
        self.assertEqual(risultato.returncode, 0, risultato.stderr)
        # Zombie eredita Ai 04: disattivare Aggressive toglie i quattro livelli di bonus.
        self.assertEqual(self.livello_zombie(), prima - 4)

    def test_ai_sostituisce_modi_precedenti(self):
        prima = self.livello_zombie()
        self.aggiungi_campi_zombie("db/pre-re/mob_db.yml", "    Modes:\n      Aggressive: true\n")
        self.aggiungi_campi_zombie("db/import/mob_db_bilanciamento.yml", "    Ai: 01\n")
        risultato = self.esegui()
        self.assertEqual(risultato.returncode, 0, risultato.stderr)
        self.assertEqual(self.livello_zombie(), prima - 4)

    def test_registro_incompleto(self):
        # Un conflitto risolto male ha perso la coppia di Zombie proprio quando cambia lo spawn.
        dati = self.leggi_registro()
        del dati["1015"]
        self.salva_registro(dati)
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

    def test_migrazione_con_fasce_dichiarate_in_ordine_inverso(self):
        # La prima migrazione precede i ritiri. La bacheca odierna ha perso gli id ritirati.
        mostri = [(1107, "DESERT_WOLF_B"), (1105, "DENIRO"), (1415, "BABY_LEOPARD"),
                  (1213, "HIGH_ORC"), (1416, "WICKED_NYMPH")]
        npc = ("setarray .pozioni, 501, 20, 502, 20, 503, 20, 504, 20, 504, 40;\n"
               "@mb_base = 20 * @mb_n * 150 / 100;\n@mb_zeny = @mb_n * @mb_lv * 15;\n"
               "@mb_q = 20 * (.@t == 1 ? 5 : 1);\n")
        quest = "Body:\n"
        attesi = {}
        for indice in reversed(range(len(mostri))):
            mid, nome = mostri[indice]
            # Un solo indice globale identificava entrambe le quest della vecchia bacheca.
            campi = {"mob": mid, "g": indice, "lv": 1, "nd": 60, "nw": 300,
                     "be": 20, "je": 16, "map$": '"moc_fild01"'}
            for campo, valore in campi.items():
                npc += f"setarray .f{indice + 1}_{campo}, {valore};\n"
            attesi[str(mid)] = {"d": 95001 + indice, "w": 96001 + indice}
            for tipo, qid in attesi[str(mid)].items():
                quest += (f"  - Id: {qid}\n    Targets:\n      - Mob: {nome}\n"
                          f"        Count: {campi['n' + tipo]}\n")
        (self.base / NPC).write_text(npc, encoding="utf-8")
        (self.base / QUEST).write_text(quest, encoding="utf-8")
        (self.base / REGISTRO).unlink()

        risultato = self.esegui()
        self.assertEqual(risultato.returncode, 0, risultato.stderr)
        registro = self.leggi_registro()
        self.assertEqual({mid: registro[mid] for mid in attesi}, attesi)

    def test_senza_registro_e_npc_non_si_perdono_gli_id_ritirati(self):
        self.aggiungi_campi_zombie("db/import/mob_db_bilanciamento.yml", "    Class: Boss\n")
        risultato = self.esegui()
        self.assertEqual(risultato.returncode, 0, risultato.stderr)
        self.assertNotIn("  - Id: 95032\n", (self.base / QUEST).read_text(encoding="utf-8"))
        self.assertEqual(self.leggi_registro()["1015"], {"d": 95032, "w": 96032})

        # Il solo database delle quest attive non conserva la coppia di Zombie.
        (self.base / REGISTRO).unlink()
        (self.base / NPC).unlink()
        prima = self.uscite()
        risultato = self.esegui()
        self.assertNotEqual(risultato.returncode, 0, risultato.stdout)
        self.assertIn("missioni_id.json", risultato.stderr)
        self.assertEqual(prima, self.uscite())

    def test_confronta_uccisioni(self):
        valore = self.cambia_campo_quest(95001, "Count", 999)
        prima = self.uscite()
        risultato = self.esegui("--confronta")
        self.assertIn(f"Quest 95001: uccisioni diverse (database 999, NPC {valore})", risultato.stdout)
        self.assertEqual(prima, self.uscite())

    def test_confronta_senza_npc_usa_le_quest_pubblicate(self):
        (self.base / NPC).unlink()
        valore = self.cambia_campo_quest(95001, "Count", 999)
        prima = self.uscite()
        risultato = self.esegui("--confronta")
        self.assertEqual(risultato.returncode, 0, risultato.stderr)
        for voce in ("Aggiunte: 0", "Rimosse: 0", "Id quest: 0", "Uccisioni: 1"):
            self.assertIn(voce, risultato.stdout.splitlines())
        self.assertRegex(risultato.stdout, rf"Quest 95001[^\n]*: 999 -> {valore}\b")
        for voce in ("Fascia", "Mappa", "Ricompense"):
            self.assertIn(f"{voce}: confronto non disponibile", risultato.stdout)
        self.assertEqual(prima, self.uscite())

    def test_confronta_con_il_solo_registro_non_dichiara_nuove_le_missioni(self):
        (self.base / NPC).unlink()
        (self.base / QUEST).unlink()
        prima = self.uscite()
        risultato = self.esegui("--confronta")
        self.assertEqual(risultato.returncode, 0, risultato.stderr)
        self.assertNotIn("missioni nuove", risultato.stdout)
        self.assertIn("Confronto non disponibile", risultato.stdout)
        self.assertEqual(prima, self.uscite())

    def test_confronta_ricompense_settimanali_pubblicate(self):
        # La vecchia bacheca dava piu' pozioni solo nelle settimanali.
        file = self.base / NPC
        testo = file.read_text(encoding="utf-8")
        testo, modifiche = re.subn(r"(\.@t == 1 \? )(\d+)( : 1\))",
                                   lambda m: m[1] + str(int(m[2]) + 1) + m[3], testo)
        self.assertEqual(modifiche, 1)
        file.write_text(testo, encoding="utf-8")
        settimanali = (self.base / QUEST).read_text(encoding="utf-8").count('Title: "[Weekly]')
        self.assertGreater(settimanali, 0)
        prima = self.uscite()
        risultato = self.esegui("--confronta")
        self.assertEqual(risultato.returncode, 0, risultato.stderr)
        self.assertIn(f"Ricompense: {settimanali}", risultato.stdout.splitlines())
        self.assertIn("Uccisioni: 0", risultato.stdout.splitlines())
        self.assertEqual(prima, self.uscite())

    def test_confronta_mostro_sconosciuto(self):
        self.cambia_campo_quest(95001, "Mob", "INESISTENTE")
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
        (self.base / NPC).unlink()
        dati = self.leggi_registro()
        del dati["1015"]
        self.salva_registro(dati)
        risultato = self.esegui("--confronta")
        self.assertNotEqual(risultato.returncode, 0, risultato.stdout)
        self.assertIn("95032", risultato.stderr)

    def test_id_scambiati_senza_npc(self):
        (self.base / NPC).unlink()
        self.scambia_quest_zombie_e_andre()
        prima = self.uscite()
        risultato = self.esegui()
        self.assertNotEqual(risultato.returncode, 0, risultato.stdout)
        self.assertIn("95028", risultato.stderr)
        self.assertEqual(prima, self.uscite())

    def test_confronta_tutti_gli_id_scambiati(self):
        self.scambia_quest_zombie_e_andre()
        prima = self.uscite()
        risultato = self.esegui("--confronta")
        self.assertNotEqual(risultato.returncode, 0)
        for cambio in ("95032 -> 95028", "96032 -> 96028", "95028 -> 95032", "96028 -> 96032"):
            self.assertIn(cambio, risultato.stderr)
        self.assertNotIn("Traceback", risultato.stderr)
        self.assertEqual(prima, self.uscite())

    def test_errori_diversi_nello_stesso_registro(self):
        dati = self.leggi_registro()
        del dati["1015"]["w"]
        dati["1015"]["d"] = 95028  # gia' usato da Andre
        dati["1095"]["w"] = 97000
        self.salva_registro(dati)
        prima = self.uscite()
        risultato = self.esegui()
        self.assertNotEqual(risultato.returncode, 0)
        for cambio in ("96032 -> mancante", "95032 -> 95028", "96028 -> 97000"):
            self.assertIn(cambio, risultato.stderr)
        self.assertEqual(prima, self.uscite())


if __name__ == "__main__":
    unittest.main()
