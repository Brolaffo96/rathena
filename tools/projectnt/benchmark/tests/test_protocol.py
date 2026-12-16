import sys
import subprocess
import tempfile
import unittest
from pathlib import Path

BASE = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(BASE))
from benchmark import report
from benchmark.cli import comparison
from benchmark.protocol import PROFILE, VERSION, SCENE, save, load, delays


class ProtocolTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.meta = dict(SCENE, harness=VERSION, profile=PROFILE, mode="acceptance",
                         metrics="PresentMon-v1-QPC", frequency=1000, hz=120, start=1,
                         pid=42, revision="a"*40, exe="b"*64, dll="c"*64, scene_hash="d"*64,
                         cpu="test", gpu="test", release=True, recording=False, probes=False)
        self.seen = dict(self.meta, native_login=True, foreground=True, human_input=False,
                         isolated=True, useskill=True, sp=1000, gems=8, interruptions=[])
        self.calibration = []
        self.events = []
        for i, spell in enumerate(report.SPELLS):
            delay = (1000, 20)[i % 2]
            if i < 4:
                t = 1000 + i*15000
                b = t + delay
                self.calibration.append(dict(code="GQ"[i % 2], enter=t, previous=b-5,
                                             visible=b, recovered=b+11000))
            t = 81000 + i*15000
            b = t + delay
            self.events.append(dict(spell=spell, enter=t, mark=b, visible=b+4000,
                                    expired=b+10000, recovered=b+11000, active_pixels=1000,
                                    expired_pixels=300, recovered_pixels=0))
        for name, value in (("run", self.meta), ("manifest", self.meta), ("observed", self.seen),
                            ("calibration", self.calibration), ("events", self.events)):
            save(self.root / (name + ".json"), value)
        self.trace("reference", 60000)
        self.trace("idle", 67000)
        self.trace("fields", 74000, 190000)

    def trace(self, name, start, duration=6000, step=5, interval=0, skip=None):
        with (self.root / (name + ".csv")).open("w") as stream:
            stream.write("ProcessID,SwapChainAddress,QPCTime,msBetweenPresents,"
                         "SyncInterval,AllowsTearing,PresentMode,PresentFlags\n")
            for t in range(start, start+duration+1, step):
                if t != skip:
                    stream.write(f"42,A,{t},{step},{interval},0,Flip,0\n")

    def cli(self, command):
        result = subprocess.run([sys.executable, "-B", BASE / "benchmark.py", command, self.root],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        return load(self.root / "summary.json")

    def test_cli(self):
        subprocess.run([sys.executable, "-B", BASE / "benchmark.py", "preflight", self.root, "--idle"],
                       capture_output=True, check=True)
        s = self.cli("acceptance")
        self.assertEqual(s["delay_ms"], [1000, 20])
        self.assertEqual(s["Gravitation"], dict(fps=200, p99_ms=5, peak_ms=5))
        self.assertTrue(s["sustained_pass"])
        self.assertEqual(len(s["hashes"]), 8)
        self.assertEqual(len((self.root / "casts.csv").read_text().splitlines()), 13)

    def test_cold(self):
        for file in ("manifest", "run"):
            save(self.root / (file+".json"), dict(self.meta, mode="cold"))
        self.trace("cold", 10)
        save(self.root / "cold.json", dict(code="G", first=True, enter=500, previous=995,
                                          visible=1000, pixels=1000))
        with self.assertRaises(ValueError):
            from benchmark.cli import auxiliary
            auxiliary(self.root, dict(self.meta, mode="cold"))
        (self.root / "calibration.json").unlink()
        self.assertEqual(self.cli("cold")["delay_ms"], 500)

    def test_diagnostic_cannot_issue_verdict(self):
        meta = dict(self.meta, mode="diagnostic", probes=True, release=False)
        for file in ("manifest", "run"):
            save(self.root / (file+".json"), meta)
        save(self.root / "counters.json", dict(particles=468))
        summary = self.cli("diagnostic")
        self.assertNotIn("sustained_pass", summary)
        self.assertEqual(summary["counters"]["particles"], 468)

    def test_comparison_reports_drift(self):
        control = self.cli("acceptance")
        candidate = self.root / "other"
        candidate.mkdir()
        save(candidate / "summary.json", dict(control, conditions=dict(self.meta, gpu="other"),
                                               idle_fps=220))
        result = comparison(self.root, candidate)
        self.assertEqual(result["review"], ["gpu"])
        self.assertAlmostEqual(result["idle_change_pct"], 10)
        self.assertEqual(result["delta"]["Gravitation"]["fps"], 0)

    def test_metadata(self):
        for file, source, changes in (
            ("run", self.meta, dict(probes=True, recording=True, mode="diagnostic",
                                   resolution="1792x1008", hz=True, start=2000, frequency=500)),
            ("manifest", self.meta, dict(revision="e"*40, dll="0"*64)),
            ("observed", self.seen, dict(minimap=False, scene_hash="x", chat="closed", gems=7,
                                        sp=99, human_input=True, foreground=False, pid=12,
                                        interruptions=[123]))):
            path = self.root / (file+".json")
            for key, value in changes.items():
                with self.subTest(file=file, key=key), self.assertRaises(ValueError):
                    save(path, dict(source, **{key: value}))
                    report.analyze(self.root)
            save(path, source)

    def test_reject_invalid_idle(self):
        for options in (dict(step=8), dict(step=6), dict(interval=1), dict(duration=5000),
                        dict(skip=68000), dict(start=65000)):
            self.trace("idle", **dict({"start": 67000}, **options))
            with self.subTest(options=options), self.assertRaises(ValueError):
                report.analyze(self.root)

    def test_bad_events(self):
        for changes in (dict(active_pixels=999), dict(expired_pixels=301), dict(mark=123),
                        dict(visible=83000), dict(recovered=98000), dict(expired=89000),
                        dict(spell="Quagmire"), dict(recovered_pixels=-1)):
            save(self.root / "events.json", [dict(self.events[0], **changes), *self.events[1:]])
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                report.analyze(self.root)
        save(self.root / "events.json", self.events[:-1])
        with self.assertRaises(ValueError):
            report.analyze(self.root)

    def test_calibration(self):
        for changes in (dict(previous=1979), dict(enter=0), dict(recovered=3000), dict(code="Q")):
            with self.assertRaises(ValueError):
                delays([dict(self.calibration[0], **changes), *self.calibration[1:]], 1000, 1)

    def test_thresholds(self):
        g = dict(fps=98, peak_ms=6.5, p99_ms=4.2)
        q = dict(fps=100, peak_ms=6, p99_ms=4)
        for change, sustained, startup in (({}, True, True), (dict(fps=97.99), False, True),
                                           (dict(p99_ms=4.201), False, True),
                                           (dict(peak_ms=6.501), True, False)):
            scores = report.scores([dict(g, **change), q]*6)
            self.assertEqual((scores["sustained_pass"], scores["startup_pass"]), (sustained, startup))
