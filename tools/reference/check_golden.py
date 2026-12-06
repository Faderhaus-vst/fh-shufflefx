#!/usr/bin/env python3
"""Checks every committed golden file against the independent reference implementation.

Run by ctest as 'reference-cross-check' whenever a Python 3 interpreter is available, and standalone as:

    python3 tools/reference/check_golden.py tests/golden
"""

import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import shufflefx_reference as ref


def fail(problems, message):
    problems.append(message)


def check_hashes(path: Path, problems):
    data = json.loads(path.read_text())
    bounds = [int(b, 16) for b in data["prngBoundedBounds"]]

    for case in data["hashCases"]:
        seed = int(case["seed"], 16)
        module_id = case["moduleId"]
        purpose = int(case["purpose"], 16)
        where = f"{path.name} seed={case['seed']} id={module_id!r} purpose={case['purpose']}"

        for key, got in (("splitmix64OfSeed", ref.splitmix64(seed)),
                         ("fnv1a64OfModuleId", ref.fnv1a64(module_id)),
                         ("splitmix64OfPurpose", ref.splitmix64(purpose))):
            if got != int(case[key], 16):
                fail(problems, f"{where}: {key} reference={got:016X} file={case[key]}")

        sub = ref.sub_seed(seed, module_id, purpose)
        if sub != int(case["subSeed"], 16):
            fail(problems, f"{where}: subSeed reference={sub:016X} file={case['subSeed']}")

        rng = ref.Pcg32(sub)
        for i, expected in enumerate(case["prng"]):
            got = rng.next_uint32()
            if got != int(expected, 16):
                fail(problems, f"{where}: prng[{i}] reference={got:08X} file={expected}")

        for bound, expected in zip(bounds, case["prngBounded"]):
            got = ref.Pcg32(sub).next_below(bound)
            if got != expected:
                fail(problems, f"{where}: nextBelow({bound}) reference={got} file={expected}")

    for entry in data["seedStrings"]:
        value = int(entry["value"], 16)
        where = f"{path.name} seed value {entry['value']}"

        if ref.seed_to_string(value) != entry["text"]:
            fail(problems, f"{where}: text reference={ref.seed_to_string(value)} file={entry['text']}")
        if ref.mode_of(value) != entry["mode"]:
            fail(problems, f"{where}: mode reference={ref.mode_of(value)} file={entry['mode']}")
        if ref.checksum_of(value) != entry["checksum"]:
            fail(problems, f"{where}: checksum reference={ref.checksum_of(value)} file={entry['checksum']}")
        if ref.parse_seed(entry["text"]) != (value, ref.CURRENT_GENERATOR_VERSION):
            fail(problems, f"{where}: does not parse back")

    return len(data["hashCases"]) + len(data["seedStrings"])


def check_distributions(path: Path, problems):
    data = json.loads(path.read_text())
    checked = 0

    for case in data["drawCases"]:
        rng = ref.Pcg32(int(case["seed"], 16))
        shape = ref.SHAPE_BY_NAME[case["shape"]]
        steps = case["steps"]
        got = [ref.draw_index(rng, steps, shape) for _ in case["draws"]]

        if got != case["draws"]:
            fail(problems, f"{path.name} draw {case['shape']}/{steps}: reference={got[:8]} file={case['draws'][:8]}")
        checked += 1

    for case in data["histogramCases"]:
        rng = ref.Pcg32(int(case["seed"], 16))
        shape = ref.SHAPE_BY_NAME[case["shape"]]
        steps = case["steps"]
        counts = [0] * steps
        for _ in range(case["draws"]):
            counts[ref.draw_index(rng, steps, shape)] += 1

        if counts != case["counts"]:
            fail(problems, f"{path.name} histogram {case['shape']}/{steps}: reference={counts} file={case['counts']}")
        checked += 1

    for case in data["weightedCases"]:
        rng = ref.Pcg32(int(case["seed"], 16))
        weights = case["weights"]
        got = [ref.weighted_choice(rng, weights) for _ in case["choices"]]

        if got != case["choices"]:
            fail(problems, f"{path.name} weightedChoice {weights}: reference={got[:8]} file={case['choices'][:8]}")

        rng = ref.Pcg32(int(case["seed"], 16))
        order = ref.weighted_order(rng, weights)
        if order != case["order"]:
            fail(problems, f"{path.name} weightedOrder {weights}: reference={order} file={case['order']}")
        checked += 1

    return checked


def check_recipes(path: Path, problems):
    import generator_reference as gen

    data = json.loads(path.read_text())

    # The version lives in shufflefx_reference, not in the generator mirror. Guarding this with a
    # hasattr() on the wrong module meant the check could never fire - exactly when a stale golden file
    # would have needed catching (D-74).
    if data["generatorVersion"] != ref.CURRENT_GENERATOR_VERSION:
        fail(problems, f"{path.name}: generator version {data['generatorVersion']} is not this build's "
                       f"({ref.CURRENT_GENERATOR_VERSION})")

    for expected in data["recipes"]:
        seed = int(expected["seed"], 16)
        where = f"{path.name} {expected['text']}"
        actual = gen.generate(seed)

        if ref.seed_to_string(seed) != expected["text"]:
            fail(problems, f"{where}: text reference={ref.seed_to_string(seed)}")
        for key in ("swing", "budgetUsed"):
            if actual[key] != expected[key]:
                fail(problems, f"{where}: {key} reference={actual[key]} file={expected[key]}")
        if ref.mode_of(seed) != expected["mode"]:
            fail(problems, f"{where}: mode reference={ref.mode_of(seed)} file={expected['mode']}")

        flags = [int(actual["distPreFilter"]), int(actual["delayPreReverb"]),
                 int(actual["contrastSkipped"]), int(actual["delayMixExtended"])]
        if flags != expected["flags"]:
            fail(problems, f"{where}: flags reference={flags} file={expected['flags']}")

        if actual["slots"] != expected["slots"]:
            fail(problems, f"{where}: slots reference={actual['slots']} file={expected['slots']}")

        order = [gen.MODULES[m] for m in actual["order"]]
        if order != expected["order"]:
            fail(problems, f"{where}: order reference={order} file={expected['order']}")

        params = {gen.MODULES[k]: v for k, v in actual["modules"].items() if v}
        if params != expected["params"]:
            for name in sorted(set(params) | set(expected["params"])):
                if params.get(name) != expected["params"].get(name):
                    fail(problems, f"{where}: {name} reference={params.get(name)} file={expected['params'].get(name)}")

    return len(data["recipes"])


def main() -> int:
    golden_dir = Path(sys.argv[1] if len(sys.argv) > 1 else "tests/golden")

    if not golden_dir.is_dir():
        print(f"golden directory not found: {golden_dir}", file=sys.stderr)
        return 2

    checkers = {"hashes_v1.json": check_hashes,
                "distributions_v1.json": check_distributions,
                "recipes_v1.json": check_recipes}

    problems: list = []
    checked = 0
    seen = 0

    for name, checker in checkers.items():
        path = golden_dir / name
        if not path.is_file():
            print(f"missing golden file: {path}", file=sys.stderr)
            return 2
        checked += checker(path, problems)
        seen += 1

    if problems:
        print(f"reference cross-check FAILED: {len(problems)} mismatch(es)", file=sys.stderr)
        for p in problems[:20]:
            print("  " + p, file=sys.stderr)
        if len(problems) > 20:
            print(f"  ... and {len(problems) - 20} more", file=sys.stderr)
        return 1

    print(f"reference cross-check OK: {seen} golden file(s), {checked} cases")
    return 0


if __name__ == "__main__":
    sys.exit(main())
