"""Prove della CLI con tracce sintetiche nel formato PresentMon 1.10."""
import csv
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

CLI = [sys.executable, "-B", Path(__file__).with_name("benchmark.py")]


class BenchmarkTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.marks = [(10000 + i * 15000) * 10000 for i in range(12)]
        self.meta = self.fixture()
        self.trace("idle", 8, 4000, 4)

    def fixture(self, **overrides):
        """Metadati standard del report, con override via keyword."""
        frequency = 10_000_000
        delay_ms = [4738, 20]
        commands = [mark - round(delay_ms[i % 2] * frequency / 1000)
                    for i, mark in enumerate(self.marks)]
        meta = dict(hz=120, frequency=frequency, source="synthetic", timing="calibrated",
                    recording=False, reference_fps=250,
                    cpu="AuthenticAMD Family 25 Model 78", gpu="synthetic GPU",
                    exe="A" * 64, dll="b" * 64, resolution="1920x1080", scale=1.25, pid=1,
                    commands=commands, delay_ms=delay_ms)
        meta.update(overrides)
        return meta

    def trace(self, name, start, end, step, interval=0, chain="0x1", gap=False):
        with (self.root / (name + ".csv")).open("w", newline="") as f:
            w = csv.writer(f)
            w.writerow("ProcessID SwapChainAddress QPCTime msBetweenPresents SyncInterval AllowsTearing PresentMode PresentFlags".split())
            for t in range(start, end, step):
                qpc = t * 10000
                if any(mark - 150000 < qpc < mark for mark in self.marks):
                    continue
                if gap and 11000 <= t < 12000:
                    continue
                w.writerow([1, chain, qpc, 15 if qpc in self.marks else step,
                            interval, 0, "Flip", 0])

    def fields(self, *, start=5000, end=179000, **options):
        self.trace("fields", start, end, 5, **options)

    def report(self):
        (self.root / "run.json").write_text(json.dumps(dict(self.meta, marks=self.marks)))
        return subprocess.run([*CLI, "report", self.root], capture_output=True, text=True)

    def assertRejected(self, message):
        result = self.report()
        self.assertEqual(result.returncode, 2)
        self.assertIn(message, result.stderr)
        self.assertFalse((self.root / "casts.csv").exists())
        self.assertFalse((self.root / "summary.json").exists())

    def test_capped_even_with_vsync_off(self):
        self.trace("idle", 8, 4000, 8)
        self.assertRejected("limite")

    def test_recording_true_rejected_even_uncapped(self):
        self.meta["recording"] = True
        self.fields()
        self.assertRejected("recording")

    def test_sync_interval(self):
        self.trace("idle", 8, 4000, 4, interval=1)
        self.assertRejected("SyncInterval")

    def test_alternating_fields_from_appearance(self):
        self.fields()
        result = self.report()
        self.assertEqual(result.returncode, 0, result.stderr)
        with (self.root / "casts.csv").open() as f:
            rows = list(csv.DictReader(f))
        self.assertEqual([r["spell"] for r in rows], ["Gravitation", "Quagmire"] * 6)
        for row, mark in zip(rows, self.marks):
            self.assertEqual(int(row["qpc"]), mark)
            self.assertEqual(float(row["peak_ms"]), 15)
            self.assertEqual(float(row["fps"]), 200)
            self.assertEqual(float(row["p99_ms"]), 5)
        summary = json.loads((self.root / "summary.json").read_text())
        for key in ("cpu", "gpu", "exe", "dll", "resolution", "scale", "pid"):
            self.assertEqual(summary[key], self.meta[key])
        self.assertEqual(summary["idle_fps"], 250)
        self.assertIs(summary["recording"], False)
        self.assertEqual(summary["reference_fps"], 250)
        self.assertEqual(summary["Quagmire"]["fps"], 200)

    def test_idle_check_before_casts(self):
        result = subprocess.run([*CLI, "check", self.root, "--hz", "120", "--frequency",
                                 "10000000", "--reference-fps", "300"], capture_output=True, text=True)
        self.assertEqual(result.returncode, 2)
        self.assertIn("reference_fps", result.stderr)

    def test_idle_differs_from_reference(self):
        self.fields()
        # Riposo 250 FPS contro riferimento 300: scarto oltre il 5%.
        self.meta["reference_fps"] = 300
        self.assertRejected("reference_fps")

    def test_calibration_requires_source(self):
        self.fields()
        self.meta["source"] = " "
        self.assertRejected("source")

    def test_missing_timing(self):
        self.fields()
        del self.meta["timing"]
        self.assertRejected("timing")

    def test_duplicate_marker(self):
        self.fields()
        self.marks[1] = self.marks[0]
        self.assertRejected("sei coppie")

    def test_changed_chain(self):
        self.fields(chain="0x2")
        self.assertRejected("Presentazione")

    def test_idle_overlaps_fields(self):
        # Ultimo campione del riposo (5996 ms) a o dopo l'inizio dei campi (5000 ms).
        self.trace("idle", 8, 6000, 4)
        self.fields()
        self.assertRejected("riposo")

    def test_lost_samples(self):
        self.fields(gap=True)
        self.assertRejected("incompleta")

    def test_missing_provenance_fields(self):
        self.fields()
        for key in ("cpu", "gpu", "exe", "dll", "resolution", "scale", "pid"):
            meta = self.fixture()
            del meta[key]
            self.meta = meta
            self.assertRejected(key)

    def test_blank_hardware(self):
        self.fields()
        for key, bad in (("cpu", "   "), ("gpu", "")):
            self.meta = self.fixture(**{key: bad})
            self.assertRejected(key)

    def test_malformed_sha256(self):
        self.fields()
        for key in ("exe", "dll"):
            for bad in ("deadbeef", "g" * 64, "a" * 63):
                self.meta = self.fixture(**{key: bad})
                self.assertRejected(key)

    def test_invalid_resolution(self):
        self.fields()
        for bad in ("1920x0", "0x1080", "1920", "abcxdef", None):
            self.meta = self.fixture(resolution=bad)
            self.assertRejected("resolution")

    def test_invalid_scale(self):
        self.fields()
        for bad in (0, -1.5, float("nan"), float("inf"), None):
            self.meta = self.fixture(scale=bad)
            self.assertRejected("scale")

    def test_invalid_pid(self):
        self.fields()
        for bad in (0, -1, "x", 1.5):
            self.meta = self.fixture(pid=bad)
            self.assertRejected("pid")

    def test_truncated_final_window(self):
        self.fields(end=122000)
        self.assertRejected("incompleta")

    def test_calibrated_commands_must_match_marks(self):
        self.fields()
        # Comandi sbagliati: i marcatori grezzi invece dei comandi derivati.
        self.meta["commands"] = list(self.marks)
        self.assertRejected("calibrazione")

    def test_command_before_trace(self):
        self.fields(start=9000)
        self.assertRejected("fuori traccia")

    def test_command_during_previous_field(self):
        self.fields()
        self.meta["delay_ms"][1] = 7000
        self.meta["commands"][1::2] = [mark - 70_000_000 for mark in self.marks[1::2]]
        self.assertRejected("precedente")

    def test_manual_timing_omits_peak(self):
        # La finestra attiva è completa anche senza i primi 50 ms di preroll.
        self.fields(start=9980)
        self.meta.update(timing="manual", commands=None, delay_ms=None)
        result = self.report()
        self.assertEqual(result.returncode, 0, result.stderr)
        with (self.root / "casts.csv").open() as f:
            rows = list(csv.DictReader(f))
        self.assertTrue(all(row["peak_ms"] == "" for row in rows))
        summary = json.loads((self.root / "summary.json").read_text())
        self.assertEqual(summary["timing"], "manual")
        self.assertNotIn("peak_ms", summary["Quagmire"])

    def test_manual_before_trace(self):
        self.fields(start=10250)
        self.meta.update(timing="manual", commands=None, delay_ms=None)
        self.assertRejected("fuori traccia")

    def test_overlapping_calibrated_fields(self):
        self.marks = [(10000 + i * 6000) * 10000 for i in range(12)]
        self.meta = self.fixture(delay_ms=[20, 20], commands=[m - 200000 for m in self.marks])
        self.fields()
        self.assertRejected("sei coppie")


if __name__ == "__main__":
    unittest.main()
