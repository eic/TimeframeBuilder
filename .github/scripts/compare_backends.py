#!/usr/bin/env python3
"""Check that merged EDM4hep files from different backends are the same.

Usage: compare_backends.py [--frame] REFERENCE OTHER [OTHER ...]

All files must come from the same configuration, input and random seed. Every
branch of the "events" tree of REFERENCE must be in each OTHER file with exactly
the same content (NaN equals NaN).

With --frame, OTHER was written from podio frames instead of directly as a ROOT
TTree. Two differences are then expected:
- A frame has one value per parameter name, where REFERENCE has an entry for
  every merged event. The last one must have been kept.
- _SubEventHeader_weights is not a podio branch name, and is not compared.

Exits with 1 on any difference, or if REFERENCE has no hits to compare.
"""

import sys

import awkward as ak
import uproot

FRAME_SKIP = ("_SubEventHeader_weights",)
PARAMETER_TYPES = ("Int", "Float", "Double", "String")


def leaves(tree):
    return {
        name.split("/")[-1]: branch
        for name, branch in tree.items(recursive=True)
        if len(branch.branches) == 0
    }


def parameters(tree, kind):
    """Parameters of each timeframe, with the last value of repeated names"""
    keys = tree[f"GP{kind}Keys"].array().to_list()
    values = tree[f"GP{kind}Values"].array().to_list()
    return [dict(zip(k, v)) for k, v in zip(keys, values)]


def compare(reference, other, frame):
    """Names of what differs between two trees"""
    if reference.num_entries != other.num_entries:
        return [f"{reference.num_entries} and {other.num_entries} timeframes"]
    differences = []
    other_leaves = leaves(other)
    for name, branch in leaves(reference).items():
        if frame and (name in FRAME_SKIP or name.startswith("GP")):
            continue
        if name not in other_leaves:
            differences.append(f"{name}: missing")
        elif not ak.array_equal(
            branch.array(), other_leaves[name].array(), equal_nan=True
        ):
            differences.append(f"{name}: differs")
    if frame:
        for kind in PARAMETER_TYPES:
            if parameters(reference, kind) != parameters(other, kind):
                differences.append(f"{kind} parameters: differ")
    return differences


def main():
    args = sys.argv[1:]
    frame = "--frame" in args
    files = [arg for arg in args if arg != "--frame"]
    if len(files) < 2:
        sys.exit(__doc__)

    reference = uproot.open(files[0])["events"]
    reference_leaves = leaves(reference)
    ok = True
    # Without hits, this check could not notice that a backend loses them
    for kind, leaf in (("tracker", ".eDep"), ("calorimeter", ".contributions_end")):
        n_hits = sum(
            int(ak.count(branch.array(), axis=None))
            for name, branch in reference_leaves.items()
            if name.endswith(leaf)
        )
        print(f"{files[0]}: {n_hits} {kind} hits")
        if n_hits == 0:
            print(f"ERROR: no {kind} hits to compare")
            ok = False

    for file in files[1:]:
        differences = compare(reference, uproot.open(file)["events"], frame)
        print(
            f"{file}: {len(differences)} differences in {len(reference_leaves)} "
            f"branches, {reference.num_entries} timeframes"
        )
        for difference in differences:
            print(f"  {difference}")
        ok = ok and not differences
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
