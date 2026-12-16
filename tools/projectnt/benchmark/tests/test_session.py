from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from benchmark import workspace
from benchmark.protocol import digest, save
from benchmark.session import Journal, capture, transitions, session_id
from benchmark.cli import auxiliary
from benchmark.preflight import engine

GUARD = dict(foreground=True, human_input=False)
SCENE = dict(scene_hash="a"*64, idle_pixels=0, **GUARD)


class JournalTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.path = Path(temp.name) / "journal.json"
        self.session = dict(scene_hash=SCENE["scene_hash"], pid=1)
        self.j = self.open()
        self.j.resume(1, "DXGI", **SCENE)
        self.j.step(2, "typing", code="G", clear=True, resources=True, empty=True, **GUARD)
        self.j.step(3, "typed", **GUARD)

    def open(self):
        return Journal(self.path, "GQ", self.session, 1000)

    def test_restart_does_not_replay(self):
        self.j.step(4, "sending", verified=True, **GUARD)
        j = self.open()
        j.resume(8, "GDI", **SCENE)
        for phase in ("cleared", "typing", "sending"):
            with self.assertRaises(ValueError):
                j.step(9, phase, empty=True, code="G", verified=True, **GUARD)
        with self.assertRaises(ValueError):
            j.step(10, "submitted", enter=5, **GUARD)
        j.step(11, "submitted", enter=5, receipt=True, **GUARD)
        with self.assertRaises(ValueError):
            j.step(12, "confirmed", pixels=30, **GUARD)
        j.step(1000, "confirmed", pixels=1200, **GUARD)
        self.assertEqual(len(self.open().state["done"]), 1)
        with self.assertRaises(ValueError):
            j.step(2000, "typing", code="Q", clear=True, resources=True, empty=True, **GUARD)
        j.step(11000, "typing", code="Q", clear=True, resources=True, empty=True, **GUARD)

    def test_session_binding_and_clear(self):
        with self.assertRaises(ValueError):
            Journal(self.path, "GQ", dict(self.session, pid=2), 1000)
        self.j.step(4, "cleared", empty=True, **GUARD)
        self.assertIsNone(self.open().state["pending"])

    def test_input_during_capture(self):
        controls = iter([GUARD, dict(GUARD, human_input=True)])
        with self.assertRaises(ValueError):
            capture(self.j, iter(range(5, 20)).__next__, lambda: 1, self.fail, bool, controls.__next__)
        self.assertTrue(self.open().state["paused"])

    def test_fallback_requires_resume(self):
        def timeout():
            raise TimeoutError
        frame = capture(self.j, iter(range(5, 20)).__next__, timeout, lambda: 1, bool, lambda: GUARD)
        self.assertEqual(frame, 1)
        with self.assertRaises(ValueError):
            self.j.step(21, "sending", verified=True, **GUARD)
        self.j.resume(22, "GDI", **SCENE)
        self.assertEqual(len(self.open().state["segments"]), 2)
        with self.assertRaises(ValueError):
            capture(self.j, iter(range(23, 40)).__next__, timeout, lambda: 0, bool, lambda: GUARD)

    def test_map_visits(self):
        rows = []
        for i, kind in enumerate(["expired"]*4 + ["G", "Q"]*2):
            t = 1 + i*60
            away = t + dict(expired=36, G=12, Q=26)[kind]
            rows.append(dict(start=t, end=t+60, G=t+8, Q=t+24, departure=kind,
                             geffen=away, prontera=away+3, G_pixels=1100, Q_pixels=1200,
                             return_pixels=10))
        self.assertEqual(len(transitions(rows, 1)), 8)
        meta = dict(
            self.session, dll="f"*64, mode="stability", frequency=1, start=1)
        done = []
        for r in rows:
            for code in ("GWPQ" if r["departure"] == "G" else "GQWP"):
                visible = r[dict(W="geffen", P="prontera").get(code, code)]
                done.append(dict(code=code, enter=visible-1, visible=visible, phase="submitted",
                                 pixels=r.get(code+"_pixels")))
        journal = dict(session=session_id(meta), frequency=1, paused=False, pending=None, tick=481,
                       plan="".join(a["code"] for a in done), done=done, pauses=[],
                       segments=[dict(start=1, backend="DXGI")])
        root = self.path.parent
        save(self.path, journal)
        save(root / "cycles.json", rows)
        save(root / "samples.json", [[t, 10, 10, 10, 10] for t in range(1, 481) if t != 100])
        self.assertEqual(auxiliary(root, meta)["gaps"][0]["seconds"], 2)
        save(self.path, dict(journal, pending=done[-1]))
        with self.assertRaises(ValueError):
            auxiliary(root, meta)
        rows[-1]["departure"] = "expired"
        with self.assertRaises(ValueError):
            transitions(rows, 1)


class CopyTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        base = Path(temp.name).resolve()
        self.original = base / "original"
        self.original.mkdir()
        self.archive = self.original / "map.grf"
        self.archive.write_bytes(b"abc")
        self.exe = self.original / "ProjectNT.exe"
        self.exe.write_bytes(b"dummy")
        self.dll = base / "candidate.dll"
        self.dll.write_bytes(b"test")
        self.root = base / "copy"
        self.args = (self.dll, digest(self.dll), digest(self.exe), "a"*40, "acceptance", True)
        self.seal = workspace.prepare(self.original, self.root, *self.args)["seal"]

    def test_dry_run_and_active_client(self):
        self.assertEqual(workspace.verify(self.root, self.seal)["duplicate_bytes"], 3)
        with patch.object(workspace, "inactive", side_effect=ValueError), self.assertRaises(ValueError):
            workspace.verify(self.root, self.seal, True)
        self.assertTrue((self.root / "client/map.grf").exists())
        self.assertEqual(self.archive.read_bytes(), b"abc")

    def test_identity(self):
        with self.assertRaises(ValueError):
            workspace.prepare(self.original, self.original / "child", *self.args)
        with self.assertRaises(ValueError):
            workspace.verify(self.root, "bad")
        (self.root / "manifest.json").write_text("{}")
        with self.assertRaises(ValueError):
            workspace.verify(self.root, self.seal)

    def test_engine(self):
        ini = self.root / "projectnt_diagnosi.ini"
        ini.write_text("[motore]\nd3d11=1\nvsync=0\n")
        engine(self.root)
        ini.write_text("[motore]\nd3d11=1\nvsync=1\n")
        with self.assertRaises(ValueError):
            engine(self.root)

    def test_changed_archive(self):
        (self.root / "client/map.grf").write_bytes(b"changed")
        self.assertEqual(workspace.verify(self.root, self.seal)["duplicate_bytes"], 0)
        self.archive.write_bytes(b"changed")
        with self.assertRaises(ValueError):
            workspace.verify(self.root, self.seal)
