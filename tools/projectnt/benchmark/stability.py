"""Analisi di stabilita della memoria e delle risorse di un benchmark.

Tutte le misure in ticks QPC (QueryPerformanceCounter); ``frequency`` e'
il numero di tick QPC al secondo (NON la frequenza di campionamento).
I messaggi di errore sono in italiano.
"""

_METRIC_NAMES = ("private_bytes", "working_set_bytes", "handles", "threads")
_BASELINE_SECONDS = 7.0
_SETTLED_SECONDS = 9.0
_GAP_SECONDS = 1.5
_MIN_CYCLE_SECONDS = 16.0


def _require(condition, message):
    if not condition:
        raise ValueError(message)


def _validate_int(value, message):
    _require(
        isinstance(value, int) and not isinstance(value, bool),
        f"{message}: valore atteso intero, ricevuto {type(value).__name__}",
    )
    _require(value >= 0, f"{message}: valore atteso non negativo, ricevuto {value}")


def _validate_samples(samples):
    _require(isinstance(samples, list), "samples: atteso una lista")
    _require(len(samples) > 0, "samples: la lista non puo' essere vuota")
    for i, row in enumerate(samples):
        _require(isinstance(row, (list, tuple)),
                 f"samples[{i}]: atteso una lista di 5 elementi")
        _require(len(row) == 5,
                 f"samples[{i}]: attesi 5 elementi, ricevuti {len(row)}")
        for j, value in enumerate(row):
            _validate_int(value, f"samples[{i}][{j}]")
    for j in range(1, len(samples)):
        _require(samples[j][0] > samples[j - 1][0],
                 "samples: qpc strettamente crescente "
                 f"(samples[{j-1}][0]={samples[j-1][0]} >= "
                 f"samples[{j}][0]={samples[j][0]})")


def _validate_cycles(cycles, frequency):
    _require(isinstance(cycles, list), "cycles: atteso una lista")
    _require(len(cycles) == 8,
             f"cycles: atteso esattamente 8 cicli, ricevuti {len(cycles)}")
    min_ticks = int(_MIN_CYCLE_SECONDS * frequency)
    for i, cycle in enumerate(cycles):
        _require(isinstance(cycle, (list, tuple)) and len(cycle) == 2,
                 f"cycles[{i}]: atteso una coppia [start, end]")
        start, end = cycle[0], cycle[1]
        _validate_int(start, f"cycles[{i}][0] (start)")
        _validate_int(end, f"cycles[{i}][1] (end)")
        _require(end > start,
                 f"cycles[{i}]: end ({end}) deve essere maggiore di "
                 f"start ({start})")
        _require(end - start >= min_ticks,
                 f"cycles[{i}]: durata {end - start} tick inferiore al "
                 f"minimo {_MIN_CYCLE_SECONDS}s ({min_ticks} tick)")
        if i > 0:
            _require(start >= cycles[i - 1][1],
                     f"cycles[{i}]: cicli ordinati e non sovrapposti "
                     f"(start {start} < end precedente "
                     f"{cycles[i-1][1]})")


def _average(samples_window):
    if not samples_window:
        return None
    return {
        name: sum(row[idx] for row in samples_window) / len(samples_window)
        for idx, name in enumerate(_METRIC_NAMES, start=1)
    }


def _peaks(samples_window):
    return {
        name: max(row[idx] for row in samples_window)
        for idx, name in enumerate(_METRIC_NAMES, start=1)
    }


def _slice_window(samples, start_tick, end_tick):
    return [row for row in samples if start_tick <= row[0] < end_tick]


def _deltas(settled, baseline):
    return {name: settled[name] - baseline[name] for name in _METRIC_NAMES}


def _find_gaps(samples, frequency):
    gap_ticks = _GAP_SECONDS * frequency
    gaps = []
    for prev, nxt in zip(samples, samples[1:]):
        diff = nxt[0] - prev[0]
        if diff > gap_ticks:
            gaps.append({
                "start_tick": prev[0],
                "end_tick": nxt[0],
                "seconds": diff / frequency,
            })
    return gaps


def summarize(samples, cycles, frequency):
    """Riassume stabilita' e picchi di memoria da campioni QPC.

    samples: lista di [qpc, private_bytes, working_set_bytes, handles,
    threads], interi non negativi, qpc strettamente crescente in tick
    assoluti (nessuna interpolazione tra campioni mancanti).
    cycles: 8 coppie [start, end] in tick, ordinate e non sovrapposte,
    ognuna con durata >= 16s.
    frequency: tick QPC al secondo (positivo intero).
    """
    _require(isinstance(frequency, int) and not isinstance(frequency, bool),
             f"frequency: atteso un intero, ricevuto "
             f"{type(frequency).__name__}")
    _require(frequency > 0,
             f"frequency: atteso un intero positivo, ricevuto {frequency}")

    _validate_samples(samples)
    _validate_cycles(cycles, frequency)

    baseline_ticks = int(_BASELINE_SECONDS * frequency)
    settled_ticks = int(_SETTLED_SECONDS * frequency)

    first_start = cycles[0][0]
    baseline_window = _slice_window(samples, first_start, first_start + baseline_ticks)
    _require(baseline_window,
             "baseline: nessun campione nei primi "
             f"{_BASELINE_SECONDS}s del primo ciclo")
    baseline = _average(baseline_window)

    cycle_results = []
    for start, end in cycles:
        window = _slice_window(samples, start, end)
        _require(window,
                 f"cycles [{start}, {end}): nessun campione presente nel "
                 "ciclo")
        settled_window = _slice_window(
            samples, end - settled_ticks, end)
        _require(settled_window,
                 "settled: nessun campione negli ultimi "
                 f"{_SETTLED_SECONDS}s del ciclo [{start}, {end})")
        settled = _average(settled_window)
        cycle_results.append({
            "start_tick": start,
            "end_tick": end,
            "duration_seconds": (end - start) / frequency,
            "peaks": _peaks(window),
            "settled": settled,
            "delta": _deltas(settled, baseline),
        })

    return {
        "baseline": baseline,
        "cycles": cycle_results,
        "gaps": _find_gaps(samples, frequency),
        "duration_seconds": sum(c[1] - c[0] for c in cycles) / frequency,
        "sample_count": len(samples),
        "final_delta": cycle_results[-1]["delta"],
    }
