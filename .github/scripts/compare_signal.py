#!/usr/bin/env python3
"""Check that the signal in a mixed timeframe file equals a signal-only file.

Usage: compare_signal.py SIGNAL_ONLY MIXED

Both files must come from the same configuration and random seed, with the
signal as the first source. MIXED has additional (background) sources.

With independent random streams per source, the signal must then be the same
in both files, timeframe by timeframe: the same events at the same times.

- *.hepmc3.tree.root: every particle of the signal-only timeframe (PDG code,
  status, momentum, production vertex position and time) must also be in the
  mixed timeframe.
- *.edm4hep.root: every branch of the signal-only timeframe must equal the
  start of the same branch in the mixed timeframe.

All comparisons are exact. Exits with 1 on any difference.
"""

import sys
from collections import Counter

# Counts all events of all sources, so it differs by construction
EDM4HEP_SKIP = ("SubEventHeaders.eventNumber",)


def hepmc3_frames(filename):
    from pyHepMC3 import HepMC3 as hm
    from pyHepMC3.rootIO import HepMC3 as hmr

    reader = hmr.ReaderRootTree(filename)
    frames = []
    while True:
        event = hm.GenEvent()
        if not reader.read_event(event) or reader.failed():
            break
        particles = Counter()
        for p in event.particles():
            m = p.momentum()
            v = p.production_vertex()
            x = v.position() if v else None
            particles[
                (p.pid(), p.status(), m.px(), m.py(), m.pz(), m.e())
                + ((x.x(), x.y(), x.z(), x.t()) if x else (None,) * 4)
            ] += 1
        frames.append(particles)
    reader.close()
    return frames


def compare_hepmc3(signal_file, mixed_file):
    signal = hepmc3_frames(signal_file)
    mixed = hepmc3_frames(mixed_file)
    n_frames = min(len(signal), len(mixed))
    failures = 0
    has_background = False
    for i in range(n_frames):
        missing = signal[i] - mixed[i]
        n_signal = sum(signal[i].values())
        n_mixed = sum(mixed[i].values())
        has_background |= n_mixed > n_signal
        if missing:
            failures += 1
            print(
                f"timeframe {i}: {sum(missing.values())} of {n_signal} signal "
                "particles are not in the mixed timeframe"
            )
    return len(signal), len(mixed), failures, has_background


def compare_edm4hep(signal_file, mixed_file):
    import awkward as ak
    import uproot

    signal = uproot.open(signal_file)["events"]
    mixed = uproot.open(mixed_file)["events"]
    n_frames = min(signal.num_entries, mixed.num_entries)
    failed_frames = set()
    has_background = False
    leaves = [
        name
        for name, branch in signal.items(recursive=True)
        if len(branch.branches) == 0
    ]
    for name in leaves:
        if name.endswith(EDM4HEP_SKIP):
            continue
        if name not in mixed:
            print(f"{name}: not in the mixed file")
            failed_frames.update(range(n_frames))
            continue
        a = signal[name].array(entry_stop=n_frames)
        b = mixed[name].array(entry_stop=n_frames)
        if a.ndim < 2:
            a, b = a[:, None], b[:, None]
        n_signal = ak.num(a, axis=1)
        has_background |= bool(ak.any(ak.num(b, axis=1) > n_signal))
        # Start of the mixed branch, as long as the signal-only branch
        b = b[ak.local_index(b, axis=1) < n_signal]
        bad = [
            i
            for i in range(n_frames)
            if ak.to_list(a[i]) != ak.to_list(b[i])
            and not same_with_nan(ak.to_list(a[i]), ak.to_list(b[i]))
        ]
        if bad:
            failed_frames.update(bad)
            print(f"{name}: differs in timeframes {bad}")
    return signal.num_entries, mixed.num_entries, len(failed_frames), has_background


def same_with_nan(a, b):
    """Equality in which NaN equals NaN."""
    if isinstance(a, list) and isinstance(b, list):
        return len(a) == len(b) and all(same_with_nan(x, y) for x, y in zip(a, b))
    return a == b or (a != a and b != b)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    signal_file, mixed_file = sys.argv[1:]
    if signal_file.endswith(".hepmc3.tree.root"):
        result = compare_hepmc3(signal_file, mixed_file)
    else:
        result = compare_edm4hep(signal_file, mixed_file)
    n_signal, n_mixed, failures, has_background = result
    n_frames = min(n_signal, n_mixed)

    print(
        f"{n_frames - failures} of {n_frames} timeframes have identical signal "
        f"({n_signal} signal-only, {n_mixed} mixed timeframes)"
    )
    ok = failures == 0
    if n_frames == 0:
        print("ERROR: no timeframes to compare")
        ok = False
    if n_signal != n_mixed:
        print("ERROR: the files have different numbers of timeframes")
        ok = False
    if not has_background:
        print("ERROR: the mixed file has nothing beyond the signal")
        ok = False
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
