import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from benchmark.compare import pixels, curve, compare

WIDTH, HEIGHT = 435, 337
SIZE = WIDTH * HEIGHT * 3


def blank_frame():
    return bytearray(SIZE)


def set_pixel(frame, y, x, value):
    offset = (y * WIDTH + x) * 3
    frame[offset:offset + 3] = bytes((value, value, value))


class PixelsTests(unittest.TestCase):
    def test_unchanged_frame_is_all_zero(self):
        idle = blank_frame()
        result = pixels(bytes(idle), bytes(idle))
        self.assertEqual(result, {"rgb": 0, "left": 0, "right": 0, "edge": 0,
                                  "7": 0, "14": 0, "28": 0})

    def test_single_pixel_rgb_and_side(self):
        idle = blank_frame()
        frame = blank_frame()
        set_pixel(frame, 100, 200, 10)  # outside masked regions, x < 217
        result = pixels(bytes(frame), bytes(idle))
        self.assertEqual(result["rgb"], 30)   # sum of |diff| over R,G,B
        self.assertEqual(result["left"], 30)
        self.assertEqual(result["right"], 0)

    def test_thresholds(self):
        idle = blank_frame()
        frame = blank_frame()
        set_pixel(frame, 60, 60, 10)   # peak 10: >7 only
        set_pixel(frame, 60, 100, 20)  # peak 20: >7 and >14
        set_pixel(frame, 60, 140, 30)  # peak 30: all three (>28)
        result = pixels(bytes(frame), bytes(idle))
        self.assertEqual(result["7"], 3)
        self.assertEqual(result["14"], 2)
        self.assertEqual(result["28"], 1)

    def test_masked_field_region_ignored(self):
        idle = blank_frame()
        frame = blank_frame()
        set_pixel(frame, 150, 200, 255)  # inside field mask (119<=y<221, 177<=x<259)
        set_pixel(frame, 10, 200, 255)  # inside top mask (y<55, 185<=x<350)
        result = pixels(bytes(frame), bytes(idle))
        self.assertEqual(result["rgb"], 0)

    def test_edge_pixel(self):
        idle = blank_frame()
        frame = blank_frame()
        set_pixel(frame, 0, 60, 5)  # top row: edge counts peak
        result = pixels(bytes(frame), bytes(idle))
        self.assertEqual(result["edge"], 5)

    def test_wrong_size_raises(self):
        with self.assertRaises(ValueError):
            pixels(b"\x00" * 10, b"\x00" * SIZE)


def make_samples(step=100, active_span=4000, active_value=2000, tail_value=100):
    """Synthetic curve samples: quiet baseline, active block, decaying tail."""
    rows = []
    t = step
    # quiet background before onset
    while t <= 900:
        rows.append((t, {"rgb": 0, "14": 0}))
        t += step
    onset = 1000
    tail_start = onset + active_span + step  # one step after active block
    t = onset
    while t <= onset + active_span:
        rows.append((t, {"rgb": 500, "14": active_value}))
        t += step
    last_active = onset + active_span
    t = tail_start
    while t <= onset + active_span + 900:
        rows.append((t, {"rgb": 0, "14": tail_value}))
        t += step
    return rows, onset, last_active


class CurveTests(unittest.TestCase):
    FREQ = 1000
    STEP = 100

    def build(self, **kwargs):
        rows, onset, last_active = make_samples(step=self.STEP, **kwargs)
        return curve(rows, self.FREQ), onset, last_active, rows

    def test_basic_output(self):
        result, onset, last_active, _ = self.build()
        self.assertEqual(result["onset"], onset)
        self.assertAlmostEqual(result["seconds"], (last_active - onset) / self.FREQ)
        self.assertEqual(result["residue"], 100)
        self.assertTrue(result["clear"])

    def test_half_second_windows_aligned(self):
        result, onset, last_active, rows = self.build()
        # 4000 tick span -> 8 windows of 0.5 s (500 ticks each)
        self.assertEqual(len(result["windows"]), int((last_active - onset) * 2 // self.FREQ))
        # first window covers onset..onset+499 ticks -> 5 samples at step 100
        first_window_rows = [row for t, row in rows if onset <= t < onset + 500]
        self.assertEqual(len(first_window_rows), 5)
        self.assertEqual(result["windows"][0]["14"], 2000)
        self.assertEqual(result["windows"][0]["rgb"], 500)

    def test_window_means(self):
        rows, onset, last_active = make_samples(step=self.STEP)
        # make the first two active samples distinct
        rows[9] = (1000, {"rgb": 1000, "14": 4000})
        rows[10] = (1100, {"rgb": 0, "14": 0})
        result = curve(rows, self.FREQ)
        # window 0 = mean of 5 samples: (4000 + 0 + 2000*3) / 5
        self.assertAlmostEqual(result["windows"][0]["14"], (4000 + 0 + 2000 * 3) / 5)
        self.assertAlmostEqual(result["windows"][0]["rgb"], (1000 + 0 + 500 * 3) / 5)

    def test_missing_samples_raises(self):
        rows, _, _ = make_samples(step=self.STEP)
        del rows[5]  # creates a gap > 0.1 * frequency
        with self.assertRaises(ValueError):
            curve(rows, self.FREQ)

    def test_residue_and_clear_flag(self):
        rows, _, _ = make_samples(step=self.STEP, tail_value=500)
        result = curve(rows, self.FREQ)
        self.assertEqual(result["residue"], 500)
        self.assertFalse(result["clear"])


class CompareTests(unittest.TestCase):
    def make_curve(self, seconds=4.0, rgb=2000.0, residue=100, clear=True,
                   window_rgb=100.0, window_14=1000.0, count=8):
        return {
            "seconds": seconds,
            "integrated_rgb": rgb,
            "residue": residue,
            "clear": clear,
            "windows": [{"rgb": window_rgb, "14": window_14} for _ in range(count)],
        }

    def test_no_change(self):
        a = self.make_curve()
        b = self.make_curve()
        result = compare(a, b)
        self.assertEqual(result["seconds_delta"], 0.0)
        self.assertEqual(result["rgb_pct"], 0.0)
        self.assertEqual(result["loss_windows"], [])
        self.assertEqual(result["unmatched_windows"], 0)
        self.assertEqual(result["residue"], [100, 100])
        self.assertTrue(result["clear"])

    def test_percentage_changes(self):
        a = self.make_curve(seconds=4.0, rgb=2000.0)
        b = self.make_curve(seconds=5.0, rgb=2500.0)
        result = compare(a, b)
        self.assertAlmostEqual(result["seconds_delta"], 1.0)
        self.assertAlmostEqual(result["rgb_pct"], 25.0)

    def test_loss_windows_detected(self):
        a = self.make_curve(count=8)
        b = self.make_curve(count=8)
        b["windows"][2]["14"] = 700.0   # -30% -> lost window
        b["windows"][5]["14"] = 900.0   # -10% -> not lost
        result = compare(a, b)
        self.assertEqual(result["loss_windows"], [2])
        self.assertAlmostEqual(result["windows_pct"][2]["14"], -30.0)

    def test_unmatched_windows_and_clear(self):
        a = self.make_curve(count=8)
        b = self.make_curve(count=6, clear=False)
        result = compare(a, b)
        self.assertEqual(result["unmatched_windows"], 2)
        self.assertFalse(result["clear"])


if __name__ == "__main__":
    unittest.main()
