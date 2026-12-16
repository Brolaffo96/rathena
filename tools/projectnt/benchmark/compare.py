"""Solo ritagli RGB24 nativi dell'area del campo, senza interfaccia."""
from statistics import mean
from .protocol import require, ticks

WIDTH, HEIGHT = 435, 337
SIZE = WIDTH * HEIGHT * 3


def pixels(frame, idle):
    require(len(frame) == len(idle) == SIZE, "Ritaglio inatteso")
    result = dict(rgb=0, left=0, right=0, edge=0)
    counts = [0, 0, 0]
    for i in range(0, SIZE, 3):
        if frame[i:i+3] == idle[i:i+3]:
            continue
        y, x = divmod(i // 3, WIDTH)
        if (119 <= y < 221 and 177 <= x < 259) or (y < 55 and 185 <= x < 350):
            continue
        diff = [abs(frame[j] - idle[j]) for j in range(i, i+3)]
        peak, total = max(diff), sum(diff)
        result["rgb"] += total
        result["left" if x < 217 else "right"] += total
        if y in (0, HEIGHT-1) or x in (0, WIDTH-1):
            result["edge"] += peak
        for j, threshold in enumerate((7, 14, 28)):
            counts[j] += peak > threshold
    result.update(zip(("7", "14", "28"), counts))
    return result


def curve(samples, frequency):
    ticks(frequency, *(t for t, _ in samples))
    require(len(samples) > 2 and samples[0][1]["14"] <= 300, "Fondo assente")
    require(all(0 < b[0] - a[0] <= .1 * frequency for a, b in zip(samples, samples[1:])),
            "Campioni mancanti")
    active = [t for t, row in samples if row["14"] >= 1000]
    require(active and active[-1] - active[0] >= 3.5 * frequency, "Campo assente o corto")
    onset = active[0]
    tail = samples[-1][0] - .5 * frequency
    require(tail > active[-1], "Coda incompleta")
    residue = max(row["14"] for t, row in samples if t >= tail)
    windows = []
    for index in range((active[-1] - onset) * 2 // frequency):
        rows = [row for t, row in samples if (t - onset) * 2 // frequency == index]
        windows.append({key: mean(row[key] for row in rows) for key in rows[0]})
    integral = sum(row["rgb"] * (next_t - t) / frequency
                   for (t, row), (next_t, _) in zip(samples, samples[1:]) if onset <= t <= active[-1])
    return dict(onset=onset, seconds=(active[-1] - onset) / frequency, windows=windows,
                integrated_rgb=integral, residue=residue, clear=residue <= 300)


def compare(a, b):
    def change(x, y):
        return 100 * (y / x - 1) if x else None
    windows = [{k: change(x[k], y[k]) for k in x} for x, y in zip(a["windows"], b["windows"])]
    return dict(windows_pct=windows, seconds_delta=b["seconds"] - a["seconds"],
                rgb_pct=change(a["integrated_rgb"], b["integrated_rgb"]),
                loss_windows=[i for i, row in enumerate(windows) if (row["14"] or 0) <= -25],
                unmatched_windows=abs(len(a["windows"]) - len(b["windows"])),
                residue=[a["residue"], b["residue"]], clear=a["clear"] and b["clear"])


def differences(a, b):
    return {k: [a.get(k), b.get(k)] for k in sorted(a.keys() | b.keys()) if a.get(k) != b.get(k)}
