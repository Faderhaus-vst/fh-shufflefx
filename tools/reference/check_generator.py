#!/usr/bin/env python3
"""Compares the C++ generator against the independent Python reference, recipe for recipe.

Usage:  python3 tools/reference/check_generator.py <path-to-ShuffleFX_tools> [count]
"""

import json
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import generator_reference as gen

MODULES = gen.MODULES


def main() -> int:
    if len(sys.argv) < 2:
        print("usage: check_generator.py <ShuffleFX_tools> [count]", file=sys.stderr)
        return 2

    tool = sys.argv[1]
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 2000

    result = subprocess.run([tool, "json", str(count)], capture_output=True, text=True)

    if result.returncode != 0:
        print(result.stderr, file=sys.stderr)
        return 2

    body = result.stdout[result.stdout.index("["):]
    recipes = json.loads(body)

    problems = []

    for actual in recipes:
        seed = actual["seed"]
        expected = gen.generate(seed)

        def note(what, got, want):
            problems.append(f"seed {seed:08X} ({MODULES and ''}) {what}: reference={want} c++={got}")

        for key in ("swing", "slotCount", "budgetUsed",
                    "distPreFilter", "delayPreReverb", "contrastSkipped", "delayMixExtended"):
            if actual[key] != expected[key]:
                note(key, actual[key], expected[key])

        if actual["slots"] != expected["slots"]:
            note("slots", actual["slots"], expected["slots"])

        expected_order = [MODULES[m] for m in expected["order"]]
        actual_order = [MODULES[m] for m in actual["order"]]
        if actual_order != expected_order:
            note("order", actual_order, expected_order)

        expected_modules = {MODULES[k]: v for k, v in expected["modules"].items()}
        if set(actual["modules"]) != set(expected_modules):
            note("active modules", sorted(actual["modules"]), sorted(expected_modules))
        else:
            for name, values in actual["modules"].items():
                if values != expected_modules[name]:
                    note(f"{name} params", values, expected_modules[name])

    if problems:
        print(f"generator cross-check FAILED: {len(problems)} mismatch(es) over {len(recipes)} recipes",
              file=sys.stderr)
        for p in problems[:15]:
            print("  " + p, file=sys.stderr)
        if len(problems) > 15:
            print(f"  ... and {len(problems) - 15} more", file=sys.stderr)
        return 1

    print(f"generator cross-check OK: {len(recipes)} recipes identical in both implementations")
    return 0


if __name__ == "__main__":
    sys.exit(main())
