import sys
import json
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from stability import summarize

FREQ = 10_000_000  # 10 MHz QPC
ORIGIN = 1_234_567_890  # origine non nulla


def make_cycles(freq=FREQ, count=8, length_s=20):
    length = length_s * freq
    start = ORIGIN
    cycles = []
    for _ in range(count):
        cycles.append([start, start + length])
        start += length
    return cycles


def make_samples(cycles, freq=FREQ, step_s=0.01, private=1000,
                 ws=2000, handles=10, threads=2, gap_after=0):
    samples = []
    qpc = cycles[0][0]
    end = cycles[-1][1]
    step = int(step_s * freq)
    while qpc < end:
        samples.append([qpc, private, ws, handles, threads])
        qpc += step
        if gap_after and len(samples) == 1:
            qpc += gap_after
    return samples


class SummarizeTests(unittest.TestCase):
    def setUp(self):
        self.cycles = make_cycles()
        self.samples = make_samples(self.cycles)

    def test_valid_baseline(self):
        result = summarize(self.samples, self.cycles, FREQ)
        self.assertEqual(result["baseline"], {
            "private_bytes": 1000,
            "working_set_bytes": 2000,
            "handles": 10,
            "threads": 2,
        })

    def test_nonzero_origin_10mhz(self):
        result = summarize(self.samples, self.cycles, FREQ)
        self.assertEqual(len(result["cycles"]), 8)
        self.assertEqual(result["cycles"][0]["duration_seconds"], 20.0)
        self.assertAlmostEqual(
            result["cycles"][0]["duration_seconds"],
            (self.cycles[0][1] - self.cycles[0][0]) / FREQ)

    def test_json_serializable(self):
        result = summarize(self.samples, self.cycles, FREQ)
        round_tripped = json.loads(json.dumps(result))
        self.assertEqual(round_tripped, result)

    def test_deltas_nonzero(self):
        cycles = make_cycles()
        samples = make_samples(cycles, private=1000)
        # alzo la memoria negli ultimi 9s dell'ultimo ciclo
        last_start, last_end = cycles[-1]
        settled_start = last_end - 9 * FREQ
        for row in samples:
            if row[0] >= settled_start:
                row[1] = 1500
                row[2] = 2500
                row[3] = 15
                row[4] = 3
        result = summarize(samples, cycles, FREQ)
        delta = result["cycles"][-1]["delta"]
        self.assertEqual(delta["private_bytes"], 500)
        self.assertEqual(delta["working_set_bytes"], 500)
        self.assertEqual(delta["handles"], 5)
        self.assertEqual(delta["threads"], 1)
        # cicli intermedi: delta zero
        self.assertEqual(result["cycles"][3]["delta"]["private_bytes"], 0)

    def test_peaks(self):
        cycles = make_cycles()
        samples = make_samples(cycles, private=1000)
        peak_qpc = cycles[2][0] + FREQ // 2
        for row in samples:
            if row[0] == peak_qpc:
                row[1] = 999_999
        result = summarize(samples, cycles, FREQ)
        self.assertEqual(result["cycles"][2]["peaks"]["private_bytes"], 999_999)

    def test_gap_detection(self):
        cycles = make_cycles()
        samples = make_samples(cycles, gap_after=2 * FREQ)
        result = summarize(samples, cycles, FREQ)
        self.assertGreater(len(result["gaps"]), 0)
        gap = result["gaps"][0]
        self.assertEqual(gap["end_tick"] - gap["start_tick"], 2 * FREQ + FREQ // 100)
        self.assertAlmostEqual(gap["seconds"], 2.01)

    def test_no_gap_when_continuous(self):
        result = summarize(self.samples, self.cycles, FREQ)
        self.assertEqual(result["gaps"], [])

    def test_gap_below_threshold_not_reported(self):
        cycles = make_cycles()
        samples = make_samples(cycles, gap_after=int(1.0 * FREQ))
        result = summarize(samples, cycles, FREQ)
        self.assertEqual(result["gaps"], [])

    def test_fractional_average(self):
        cycles = make_cycles()
        samples = make_samples(cycles)
        # memoria alternata 1000/1001 nella finestra di baseline:
        # la media vera deve essere frazionaria, non troncata
        count = 0
        for row in samples:
            if row[0] >= cycles[0][0]:
                row[1] = 1000 + (count % 2)
                count += 1
                if row[0] >= cycles[0][0] + int(7 * FREQ):
                    break
        result = summarize(samples, cycles, FREQ)
        avg = result["baseline"]["private_bytes"]
        self.assertIsInstance(avg, float)
        self.assertAlmostEqual(avg, 1000.5, places=6)

    def test_report_fields(self):
        result = summarize(self.samples, self.cycles, FREQ)
        self.assertEqual(result["duration_seconds"], 8 * 20.0)
        self.assertEqual(result["sample_count"], len(self.samples))
        self.assertEqual(result["final_delta"], result["cycles"][-1]["delta"])
        self.assertEqual(result["final_delta"]["private_bytes"], 0)

    def test_empty_baseline_window_rejected(self):
        # i campioni terminano prima dell'inizio del primo ciclo
        cycles = make_cycles()
        samples = make_samples([[cycles[0][0] - 10 * FREQ, cycles[0][0]]])
        self.assertLess(samples[-1][0], cycles[0][0])
        with self.assertRaises(ValueError):
            summarize(samples, cycles, FREQ)

    def test_empty_settled_window_rejected(self):
        # campione mancante negli ultimi 9s dell'ultimo ciclo
        cycles = make_cycles()
        samples = make_samples(cycles, step_s=1.0)
        settled_start = cycles[-1][1] - 9 * FREQ
        samples = [row for row in samples if row[0] < settled_start]
        with self.assertRaises(ValueError):
            summarize(samples, cycles, FREQ)

    def test_invalid_frequency(self):
        for bad in (0, -1, 1.5, "10000000", True):
            with self.assertRaises(ValueError):
                summarize(self.samples, self.cycles, bad)

    def test_invalid_samples_shape(self):
        bad_rows = [
            [ORIGIN, 1, 2, 3],            # meno di 5 elementi
            [ORIGIN, 1, 2, 3, 4, 5],     # piu' di 5 elementi
            [ORIGIN, -1, 2, 3, 4],       # negativo
            [ORIGIN, 1.0, 2, 3, 4],      # float
        ]
        for bad_row in bad_rows:
            with self.assertRaises(ValueError):
                summarize([bad_row], make_cycles(count=1), FREQ)

    def test_empty_samples_rejected(self):
        with self.assertRaises(ValueError):
            summarize([], self.cycles, FREQ)

    def test_non_increasing_qpc_rejected(self):
        cycles = make_cycles()
        samples = make_samples(cycles)
        samples[5][0] = samples[4][0]  # duplicato
        with self.assertRaises(ValueError):
            summarize(samples, cycles, FREQ)

    def test_invalid_cycles(self):
        bad_cycle_sets = [
            self.cycles[:7],                          # meno di 8 cicli
            self.cycles[:7] + [[ORIGIN, ORIGIN]],    # durata < 16s
            [[ORIGIN + 10 * FREQ, ORIGIN + 30 * FREQ]]
            + self.cycles[1:],                       # sovrapposti
            list(reversed(self.cycles)),            # non ordinati
        ]
        for bad in bad_cycle_sets:
            with self.assertRaises(ValueError):
                summarize(self.samples, bad, FREQ)


if __name__ == "__main__":
    unittest.main()
