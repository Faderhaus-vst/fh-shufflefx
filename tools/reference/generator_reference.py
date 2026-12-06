"""Independent reference implementation of the RecipeGenerator.

Written from DESIGN.md and the decision log rather than translated from the C++, so that a mistake in one
implementation does not silently appear in the other. Extends shufflefx_reference.py, which covers the
hashing, the PRNG, the distributions and the seed codec.
"""

from shufflefx_reference import (Pcg32, sub_seed, draw_index, weighted_choice, weighted_order, draw_bool,
                                 mode_of, UNIFORM, CENTRED, LOW_BIASED, HIGH_BIASED)

RANGED_STEPS = 1024
GLOBAL_ID = "global"

# --- purposes ---------------------------------------------------------------------------------------------
P_SWING, P_TARGET, P_ORDER = 0x0001, 0x0002, 0x0003
P_DIST_PRE_FILTER, P_DELAY_PRE_REVERB = 0x0004, 0x0005
P_SELECTION, P_SLOT_COUNT, P_SLOT_BASE = 0x0006, 0x0010, 0x0020
P_PARAM_BASE, P_SWEEP_ZERO, P_RATE_RELATION = 0x0100, 0x0200, 0x0300
P_RATE_DEVIATION = 0x0310   # once per recipe, not per module (D-127)

# --- modules ----------------------------------------------------------------------------------------------
MODULES = ["time", "gate", "filter", "character", "distortion",
           "noise", "space", "modulation", "delay", "reverb", "pitch", "glue"]
(TIME, GATE, FILTER, CHARACTER, DISTORTION, NOISE, SPACE, MODULATION, DELAY, REVERB,
 PITCH, GLUE) = range(12)
NUM_EFFECT = 11

CLASSES = ["zeit", "dynamik", "ton", "dreck", "dreck", "textur", "bewegung", "bewegung", "raum", "raum",
           "hoehe", "none"]
COSTS = [30, 25, 20, 20, 30, 20, 15, 20, 20, 25, 30, 0]

MODE_LIMITS = [(3, 65), (4, 100), (4, 100), (5, 150)]
SECOND_SLOT_CHANCE = [0, 25, 25, 40]
TARGET_WEIGHTS = [[15, 45, 40], [25, 45, 30], [25, 45, 30], [30, 40, 30]]
TARGET_FIRST = [1, 2, 2, 3]

# The last column is Pitch (D-121), and it is provisional - these are the numbers the listening test judges.
MODULE_WEIGHTS = [
    [4, 8, 30, 10, 0, 6, 26, 14, 18, 26, 6],    # Subtle
    [30, 30, 18, 8, 6, 6, 10, 8, 18, 10, 8],    # Rhythmic
    [12, 12, 15, 30, 30, 12, 8, 10, 12, 8, 12], # Dirty
    [20] * 11,                                  # Chaos
]

SEMITONE_WEIGHTS = [8, 3, 8, 5, 5, 3, 3, 30, 3, 3, 5, 5, 8, 3, 8]

# --- shared option lists ----------------------------------------------------------------------------------
RATE_WEIGHTS = [30, 30, 12, 12, 5, 5, 3, 3]
RATE_PERIOD48 = [12, 6, 24, 3, 18, 9, 8, 4]
GATE_SHAPE_W = [30, 8, 18, 6, 4, 14, 14, 6]
FILTER_SHAPE_W = [12, 18, 4, 26, 14, 2, 4, 20]
SPACE_SHAPE_W = [4, 4, 6, 30, 4, 4, 20, 28]
EVEN = [50, 50]
SPACE_RATE_W = [30, 30, 12, 0, 0, 0, 0, 0]      # F-7: panning gains nothing from fast rates
SEVEN_EVEN = [1] * 7                            # D-54: integer bit depth and decimation

# A parameter is either ("choice", weights) or ("ranged", shape).
# The seven shapers of version 5 (D-127). Five entries appended to each of the seven tables, always in
# the same order: Shape, Rate, Depth, Phase, Curve.
MODULE_SHAPE_W = [10, 8, 14, 26, 3, 9, 12, 18]
SHAPER_BLOCK = [("choice", MODULE_SHAPE_W), ("choice", RATE_WEIGHTS), ("ranged", CENTRED),
                ("choice", [60, 15, 15, 10]), ("ranged", CENTRED)]

PARAMS = {
    GATE: [("choice", GATE_SHAPE_W), ("choice", RATE_WEIGHTS), ("ranged", CENTRED),
           ("choice", [60, 15, 15, 10]), ("ranged", CENTRED), ("ranged", HIGH_BIASED),
           ("ranged", CENTRED), ("ranged", CENTRED), ("choice", EVEN)],
    FILTER: [("choice", [45, 35, 20]), ("ranged", CENTRED), ("ranged", LOW_BIASED), ("ranged", CENTRED),
             ("choice", FILTER_SHAPE_W), ("choice", RATE_WEIGHTS), ("ranged", CENTRED),
             ("ranged", CENTRED), ("choice", EVEN), ("ranged", CENTRED)],
    CHARACTER: [("choice", [45, 30, 15, 10])] + [("ranged", CENTRED)] * 4 + SHAPER_BLOCK,
    DISTORTION: [("choice", [25, 25, 20, 20, 10]), ("ranged", CENTRED), ("choice", SEVEN_EVEN),
                 ("choice", SEVEN_EVEN), ("ranged", UNIFORM), ("ranged", CENTRED),
                 ("choice", EVEN), ("ranged", CENTRED)] + SHAPER_BLOCK,
    NOISE: [("choice", [35, 25, 15, 15, 10])] + [("ranged", CENTRED)] * 4 + SHAPER_BLOCK,
    SPACE: [("choice", SPACE_SHAPE_W), ("choice", SPACE_RATE_W), ("ranged", CENTRED), ("ranged", CENTRED),
            ("ranged", UNIFORM), ("ranged", CENTRED), ("ranged", CENTRED), ("ranged", CENTRED),
            ("choice", EVEN)],
    MODULATION: [("choice", [50, 30, 20]), ("choice", EVEN), ("choice", [34, 33, 33])]
                + [("ranged", CENTRED)] * 5
                + [("choice", EVEN), ("choice", [40, 35, 25])] + SHAPER_BLOCK,
    DELAY: [("choice", [30, 25, 20, 10, 10, 5]), ("ranged", CENTRED), ("ranged", CENTRED),
            ("ranged", CENTRED), ("choice", EVEN), ("ranged", CENTRED)] + SHAPER_BLOCK,
    REVERB: [("choice", [40, 35, 25])] + [("ranged", CENTRED)] * 5 + SHAPER_BLOCK,
    PITCH: [("choice", SEMITONE_WEIGHTS), ("ranged", CENTRED), ("ranged", CENTRED)] + SHAPER_BLOCK,
    TIME: [], GLUE: [],
}

# Shape, Rate and Phase are choices and have no range; Depth and Curve do (D-127).
def shaper_ranges(lo, hi):
    return [None, None, (lo, hi, 0), None, (0.60, 1.80, 0)]

RANGES = {  # (minimum, maximum, logarithmic)
    GATE: [None, None, (0.35, 0.85, 0), None, (0.05, 0.40, 0), (0.60, 1.00, 0),
           (0.60, 1.80, 0), (0.25, 0.60, 0), None],
    FILTER: [None, (800.0, 8000.0, 1), (0.70, 2.50, 0), (0.00, 0.40, 0), None, None,
             (0.60, 1.80, 0), (0.25, 0.60, 0), None, (0.35, 1.00, 1)],
    CHARACTER: [None, (1.0, 8.0, 0), (-3.0, 3.0, 0), (0.00, 0.40, 0), (0.30, 0.70, 0)] + shaper_ranges(0.20, 0.50),
    DISTORTION: [None, (4.0, 18.0, 0), None, None, (40.0, 400.0, 1),
                 (-6.0, 3.0, 0), None, (0.20, 0.55, 0)] + shaper_ranges(0.15, 0.35),
    NOISE: [None, (-40.0, -24.0, 0), (0.50, 1.00, 0), (-6.0, 6.0, 0), (0.20, 3.00, 1)] + shaper_ranges(0.20, 0.50),
    SPACE: [None, None, (1.00, 1.40, 0), (0.10, 0.45, 0), (0.00, 1.00, 0), (0.40, 1.00, 0),
            (0.60, 1.80, 0), (0.25, 0.60, 0), None],
    MODULATION: [None, None, None, (0.10, 2.00, 1), (0.15, 0.50, 0), (0.00, 0.30, 0),
                 (0.00, 1.00, 0), (0.25, 0.55, 0), None, None] + shaper_ranges(0.15, 0.40),
    DELAY: [None, (0.15, 0.50, 0), (80.0, 300.0, 1), (3000.0, 9000.0, 1), None, (0.12, 0.35, 0)] + shaper_ranges(0.15, 0.40),
    REVERB: [None, (0.30, 0.80, 0), (0.60, 1.80, 0), (0.30, 0.70, 0), (0.0, 40.0, 0), (0.08, 0.30, 0)] + shaper_ranges(0.15, 0.40),
    PITCH: [None, (-25.0, 25.0, 0), (0.20, 0.60, 0)] + shaper_ranges(0.15, 0.40),
}

FILTER_BLEND_INDEX = 9

MIX_INDEX = {GATE: 5, CHARACTER: 4, DISTORTION: 7, SPACE: 5, MODULATION: 7, DELAY: 5, REVERB: 5,
             PITCH: 2}
# Pitch has no characteristic index: its interval is a choice around the middle, and scaling it towards
# zero makes the module *stronger*. Only its mix is scalable; the interval is its contrast floor (D-121).
CHAR_INDEX = {GATE: 2, FILTER: 3, CHARACTER: 1, DISTORTION: 1, NOISE: 1, SPACE: 3,
              MODULATION: 4, DELAY: 1, REVERB: 2}
# Gate, Filter and Space keep their own; the seven of version 5 keep theirs in the appended block, whose
# first entry sits where the module's own parameters end (D-127).
SHAPER_BASE = {CHARACTER: 5, DISTORTION: 8, NOISE: 5, MODULATION: 10, DELAY: 6, REVERB: 6, PITCH: 3}
RATE_INDEX = {GATE: 1, FILTER: 5, SPACE: 1}
RATE_INDEX.update({m: base + 1 for m, base in SHAPER_BASE.items()})

# --- time slots -------------------------------------------------------------------------------------------
TIME_MODE_WEIGHTS = [32, 22, 18, 12, 10, 6]
REPEAT, STUTTER, REVERSE, HALFSPEED, TAPESTOP, SCRATCH = range(6)
TIME_POSITIONS = [3.0, 3.5, 3.75, 4.0, 4.5, 4.75]
TIME_POSITION_WEIGHTS = [10, 16, 14, 20, 22, 18]
EVERY_WEIGHTS = [40, 40, 20]
LENGTHS = {REPEAT: [3, 6, 12], STUTTER: [3, 6, 12], REVERSE: [12, 24],
           HALFSPEED: [12, 24], TAPESTOP: [12, 24, 48], SCRATCH: [3, 6]}
LOOPING = (REPEAT, STUTTER, SCRATCH)


def rng_for(seed, module_id, purpose):
    # The mode bits are stripped here, and that is D-119: every configuration draw goes through this
    # function, so the modes become variants of one roll rather than independent ones. The runtime hash is
    # not affected and still takes the whole value.
    return Pcg32(sub_seed(seed & 0x3FFFFFFF, module_id, purpose))


def normalised(recipe, module, index):
    return recipe["modules"][module][index] / (RANGED_STEPS - 1)


def param_range(recipe, module, index):
    if module == NOISE and index == 1:
        # Vinyl and static bursts are point events and carry further, so they stop 8 dB lower (F-5).
        return (-40.0, -32.0 if recipe["modules"][NOISE][0] in (0, 3) else -24.0, 0)
    if module == FILTER and index == 1:
        return [(800.0, 8000.0, 1), (60.0, 600.0, 1), (300.0, 3000.0, 1)][recipe["modules"][FILTER][0]]
    if module == REVERB and index == 2:
        return [(0.6, 1.8, 0), (1.0, 3.0, 0), (1.8, 5.0, 0)][recipe["modules"][REVERB][0]]
    if module == REVERB and index == 4:
        return (0.0, 60.0 if recipe["modules"][REVERB][0] == 2 else 40.0, 0)
    if module == DELAY and index == 5 and recipe["delayMixExtended"]:
        return (0.12, 0.45, 0)
    return RANGES[module][index]


def param_value(recipe, module, index):
    lo, hi, is_log = param_range(recipe, module, index)
    t = recipe["modules"][module][index] / (RANGED_STEPS - 1)
    if is_log:
        import math
        return math.exp(math.log(lo) + t * (math.log(hi) - math.log(lo)))
    return lo + t * (hi - lo)


def time_cost(recipe):
    if recipe["slotCount"] == 0:
        return 0
    worst = max(45 if s[0] in (TAPESTOP, SCRATCH) else 30 for s in recipe["slots"][:recipe["slotCount"]])
    return worst + (15 if recipe["slotCount"] > 1 else 0)


def intensity_of(recipe, module):
    import math
    if module not in recipe["modules"]:
        return 1.0
    if module == TIME:
        longest = 0.0
        for s in recipe["slots"][:recipe["slotCount"]]:
            count = len(LENGTHS[s[0]])
            longest = max(longest, s[2] / (count - 1) if count > 1 else 0.0)
        return 0.5 + 0.5 * longest
    if module == GLUE:
        return 1.0
    if module == PITCH:
        # The interval is an option index around the middle, so the generic reading would call the widest
        # downward shift the gentlest setting there is (D-121).
        interval = abs(recipe["modules"][PITCH][0] - 7) / 7.0
        return 0.5 * interval + 0.5 * normalised(recipe, PITCH, 2)
    char = normalised(recipe, module, CHAR_INDEX[module])
    if module == FILTER:
        cutoff = max(param_value(recipe, FILTER, 1), 1.0)
        kind = recipe["modules"][FILTER][0]
        if kind == 0:
            reach = math.log2(20000.0 / cutoff) / 10.0
        elif kind == 1:
            reach = math.log2(cutoff / 20.0) / 10.0
        else:
            # A band-pass cuts deep wherever it sits; its reach comes from the blend, not the cutoff (D-73).
            reach = 0.6 * param_value(recipe, FILTER, FILTER_BLEND_INDEX)
        reach = min(max(reach, 0.0), 1.0)
        return 0.5 * reach + 0.25 * normalised(recipe, FILTER, 2) + 0.25 * char
    if module == NOISE:
        return char
    if module == DISTORTION and recipe["modules"][DISTORTION][0] == 3:
        # Bitcrush destroys through bit depth and decimation; drive barely matters (D-53).
        bits = recipe["modules"][DISTORTION][2]      # 0 = 6 bit, 6 = 12 bit
        rate = recipe["modules"][DISTORTION][3]      # 0 = factor 2, 6 = factor 8
        destruction = 0.5 * (1.0 - bits / 6.0) + 0.5 * (rate / 6.0)
        return 0.5 * destruction + 0.25 * normalised(recipe, DISTORTION, 7) + 0.25 * char

    mix = MIX_INDEX.get(module)
    return char if mix is None else 0.5 * (normalised(recipe, module, mix) + char)


def contrast_floor(recipe, module):
    if module == TIME:
        return 0.5
    if module == GLUE:
        return 1.0
    if module == FILTER:
        zeroed = dict(recipe)
        zeroed["modules"] = dict(recipe["modules"])
        params = list(recipe["modules"][FILTER])
        params[2] = params[3] = 0
        zeroed["modules"][FILTER] = params
        return intensity_of(zeroed, FILTER)
    if module == PITCH:
        # Only the mix is scalable; the interval is a choice and stays.
        zeroed = dict(recipe)
        zeroed["modules"] = dict(recipe["modules"])
        params = list(recipe["modules"][PITCH])
        params[2] = 0
        zeroed["modules"][PITCH] = params
        return intensity_of(zeroed, PITCH)
    if module == DISTORTION and recipe["modules"][DISTORTION][0] == 3:
        # Bits and decimation are discrete choices the contrast rule cannot scale.
        zeroed = dict(recipe)
        zeroed["modules"] = dict(recipe["modules"])
        params = list(recipe["modules"][DISTORTION])
        params[1] = params[7] = 0
        zeroed["modules"][DISTORTION] = params
        return intensity_of(zeroed, DISTORTION)
    return 0.0


def scale_index(index, factor):
    # C++ uses std::lround: halfway cases go away from zero.
    import math
    v = index * factor
    return int(math.floor(v + 0.5)) if v >= 0 else -int(math.floor(-v + 0.5))


def offset_index(index, steps):
    return min(max(index + steps, 0), RANGED_STEPS - 1)


def nearest_allowed_rate(rate, allowed):
    if allowed[rate] > 0:
        return rate
    best, best_distance = rate, 1 << 30
    for i in range(8):
        if allowed[i] == 0:
            continue
        distance = abs(RATE_PERIOD48[i] - RATE_PERIOD48[rate])
        if distance < best_distance:
            best, best_distance = i, distance
    return best


def related_rate(rate, numerator, denominator):
    def family(r):
        return 1 if r in (4, 5) else (2 if r in (6, 7) else 0)
    target = RATE_PERIOD48[rate] * numerator // denominator
    for i in range(8):
        if family(i) == family(rate) and RATE_PERIOD48[i] == target:
            return i
    return rate


def generate(seed):
    mode = mode_of(seed)
    max_modules, budget = MODE_LIMITS[mode]
    recipe = {"seed": seed, "swing": 0, "slotCount": 0, "slots": [], "budgetUsed": 0,
              "modules": {}, "order": [], "distPreFilter": False, "delayPreReverb": False,
              "contrastSkipped": False, "delayMixExtended": False}

    # 1. swing
    rng = rng_for(seed, GLOBAL_ID, P_SWING)
    recipe["swing"] = 0 if draw_bool(rng, 40) else draw_index(rng, RANGED_STEPS, LOW_BIASED)

    # 2. time slots, before selection so the cost is known
    mode_weights = list(TIME_MODE_WEIGHTS)
    if mode == 0:
        mode_weights[TAPESTOP] = mode_weights[SCRATCH] = 0

    slots = [None, None]

    def draw_mode_and_position(index, position_weights):
        if sum(position_weights) == 0:
            return None
        base = P_SLOT_BASE + index * 16
        m = weighted_choice(rng_for(seed, "time", base + 0), mode_weights)
        p = weighted_choice(rng_for(seed, "time", base + 1), position_weights)
        return [m, p, 0, 0, 0, 0]

    slots[0] = draw_mode_and_position(0, TIME_POSITION_WEIGHTS)
    slot_count = 1
    chance = SECOND_SLOT_CHANCE[mode]

    if chance > 0 and draw_bool(rng_for(seed, "time", P_SLOT_COUNT), chance):
        remaining = [w if i > slots[0][1] else 0 for i, w in enumerate(TIME_POSITION_WEIGHTS)]
        second = draw_mode_and_position(1, remaining)
        if second is not None:
            slots[1] = second
            slot_count = 2

    for i in range(slot_count):
        base = P_SLOT_BASE + i * 16
        slot = slots[i]
        start = TIME_POSITIONS[slot[1]]
        end = TIME_POSITIONS[slots[i + 1][1]] if i + 1 < slot_count else 5.0
        available = round((end - start) * 12.0)

        lengths = LENGTHS[slot[0]]
        must_fit = slot[0] in LOOPING
        weights = [1 if (not must_fit or L <= available) else 0 for L in lengths]
        slot[2] = 0 if sum(weights) == 0 else weighted_choice(rng_for(seed, "time", base + 2), weights)
        slot[3] = weighted_choice(rng_for(seed, "time", base + 3), EVERY_WEIGHTS)
        slot[4] = draw_index(rng_for(seed, "time", base + 4), RANGED_STEPS, CENTRED)
        slot[5] = draw_index(rng_for(seed, "time", base + 5), RANGED_STEPS, CENTRED)

    recipe["slots"] = [s for s in slots[:slot_count]]
    recipe["slotCount"] = slot_count

    # 3. target count, then selection
    rng = rng_for(seed, GLOBAL_ID, P_TARGET)
    target = min(TARGET_FIRST[mode] + weighted_choice(rng, TARGET_WEIGHTS[mode]), max_modules)

    order = weighted_order(rng_for(seed, GLOBAL_ID, P_SELECTION), MODULE_WEIGHTS[mode])

    taken_classes, active, remaining = set(), 0, budget
    for index in order:
        if active >= target:
            break
        cls = CLASSES[index]
        if cls != "raum" and cls in taken_classes:
            continue
        cost = time_cost(recipe) if index == TIME else COSTS[index]
        if cost > remaining:
            continue
        recipe["modules"][index] = [0] * len(PARAMS[index])
        if cls != "raum":
            taken_classes.add(cls)
        active += 1
        remaining -= cost
        recipe["budgetUsed"] += cost

    recipe["modules"][GLUE] = []
    if TIME not in recipe["modules"]:
        recipe["slotCount"] = 0
        recipe["slots"] = []

    # 4. parameters
    slow_only = TIME in recipe["modules"] and any(s[0] in (TAPESTOP, SCRATCH)
                                                  for s in recipe["slots"][:recipe["slotCount"]])
    slow_rate_weights = [0 if RATE_PERIOD48[i] < RATE_PERIOD48[1] else RATE_WEIGHTS[i] for i in range(8)]

    for index in sorted(recipe["modules"]):
        specs = PARAMS[index]
        values = []
        for p, (kind, arg) in enumerate(specs):
            rng = rng_for(seed, MODULES[index], P_PARAM_BASE + p)
            if kind == "choice":
                weights = arg
                if slow_only and RATE_INDEX.get(index) == p:
                    # Intersect, never replace: the module's own restriction still applies.
                    weights = [w if slow_rate_weights[i] > 0 else 0 for i, w in enumerate(arg)]
                values.append(weighted_choice(rng, weights))
            else:
                values.append(draw_index(rng, RANGED_STEPS, arg))
        recipe["modules"][index] = values

    if FILTER in recipe["modules"] and draw_bool(rng_for(seed, "filter", P_SWEEP_ZERO), 35):
        recipe["modules"][FILTER][3] = 0

    # 5. rate relatedness
    if mode != 3:
        # Every module with a shaper takes part, in module-table order, and the filter's "only while it
        # sweeps" exception is gone with it (D-127). At most two rates per recipe: the base and one
        # deviation drawn once for the whole recipe.
        shaper_order = (GATE, FILTER, CHARACTER, DISTORTION, NOISE, SPACE, MODULATION,
                        DELAY, REVERB, PITCH)
        first_rate = None
        deviation = None
        for m in shaper_order:
            if m not in recipe["modules"]:
                continue
            idx = RATE_INDEX.get(m)
            if idx is None:
                continue
            if first_rate is None:
                first_rate = recipe["modules"][m][idx]
                pick = rng_for(seed, GLOBAL_ID, P_RATE_DEVIATION)
                deviation = (related_rate(first_rate, 1, 2) if draw_bool(pick, 50)
                             else related_rate(first_rate, 2, 1))
                continue
            roll = rng_for(seed, MODULES[m], P_RATE_RELATION).next_below(100)
            recipe["modules"][m][idx] = first_rate if roll < 70 else deviation
        if SPACE in recipe["modules"]:
            idx = RATE_INDEX[SPACE]
            recipe["modules"][SPACE][idx] = nearest_allowed_rate(recipe["modules"][SPACE][idx], SPACE_RATE_W)
        if slow_only:
            for m in shaper_order:
                if m in recipe["modules"] and RATE_INDEX.get(m) is not None:
                    idx = RATE_INDEX[m]
                    if RATE_PERIOD48[recipe["modules"][m][idx]] < RATE_PERIOD48[1]:
                        recipe["modules"][m][idx] = 1

    # 6. couplings from 7.4
    def scale_param(module, index, factor):
        if module in recipe["modules"] and index is not None:
            recipe["modules"][module][index] = scale_index(recipe["modules"][module][index], factor)

    if TIME in recipe["modules"] and GATE in recipe["modules"]:
        scale_param(GATE, 2, 0.6)
    if DELAY in recipe["modules"] and REVERB in recipe["modules"] \
            and normalised(recipe, DELAY, 1) > (0.35 - 0.15) / (0.50 - 0.15):
        scale_param(REVERB, 5, 0.7)
    if GATE in recipe["modules"] and DELAY in recipe["modules"] \
            and recipe["modules"][GATE][0] == 0 \
            and normalised(recipe, GATE, 2) > (0.60 - 0.35) / (0.85 - 0.35):
        recipe["delayMixExtended"] = True
    if NOISE in recipe["modules"] and REVERB in recipe["modules"]:
        recipe["modules"][NOISE][1] = offset_index(recipe["modules"][NOISE][1], -((RANGED_STEPS - 1) * 4 // 16))
    if DISTORTION in recipe["modules"] and GATE in recipe["modules"]:
        scale_param(DISTORTION, 7, 0.75)
    if DELAY in recipe["modules"] and REVERB in recipe["modules"]:
        total = param_value(recipe, DELAY, 5) + param_value(recipe, REVERB, 5)
        if total > 0.45:
            scale_param(DELAY, 5, 0.45 / total)
            scale_param(REVERB, 5, 0.45 / total)

    # 7. chain order
    active_list = [m for m in range(NUM_EFFECT) if m in recipe["modules"]]
    rng = rng_for(seed, GLOBAL_ID, P_ORDER)
    for i in range(len(active_list) - 1, 0, -1):
        j = rng.next_below(i + 1)
        active_list[i], active_list[j] = active_list[j], active_list[i]

    def order_before(first, second):
        if first in active_list and second in active_list:
            a, b = active_list.index(first), active_list.index(second)
            if a > b:
                active_list[a], active_list[b] = active_list[b], active_list[a]

    recipe["distPreFilter"] = draw_bool(rng_for(seed, GLOBAL_ID, P_DIST_PRE_FILTER), 50)
    recipe["delayPreReverb"] = draw_bool(rng_for(seed, GLOBAL_ID, P_DELAY_PRE_REVERB), 60)

    constraints = []
    if mode != 3:
        constraints += [(TIME, DELAY), (TIME, REVERB)]
        # Adding noise then distorting it makes it louder and harsher than its level suggests (F-6).
        constraints += [(DISTORTION, NOISE), (CHARACTER, NOISE)]
    constraints.append((DISTORTION, FILTER) if recipe["distPreFilter"] else (FILTER, DISTORTION))
    # Pitch before Distortion always - shifting distorted material sounds worse than the other way round.
    # "After the filter" only when the filter comes first, or the graph closes into a cycle (D-121).
    constraints.append((PITCH, DISTORTION))
    if not recipe["distPreFilter"]:
        constraints.append((FILTER, PITCH))
    constraints.append((DELAY, REVERB) if recipe["delayPreReverb"] else (REVERB, DELAY))

    # Applying the rules once each let a later swap undo an earlier one, so iterate to a fixed point.
    for _ in range(11 * 11):
        changed = False
        for first, second in constraints:
            before = active_list.index(second) if second in active_list else None
            order_before(first, second)
            after = active_list.index(second) if second in active_list else None
            if before != after:
                changed = True
        if not changed:
            break

    recipe["order"] = active_list + [GLUE]

    # 8. perceptual damping
    for first, second in ((DELAY, MODULATION), (SPACE, MODULATION), (NOISE, DISTORTION)):
        if first not in recipe["modules"] or second not in recipe["modules"]:
            continue
        later = first if recipe["order"].index(first) > recipe["order"].index(second) else second
        if later == NOISE:
            recipe["modules"][NOISE][1] = offset_index(recipe["modules"][NOISE][1],
                                                       -((RANGED_STEPS - 1) * 3 // 16))
        else:
            mix = MIX_INDEX.get(later)
            if mix is not None:
                recipe["modules"][later][mix] = scale_index(recipe["modules"][later][mix], 0.7)

    # 9. contrast rule, last
    non_glue = [m for m in range(NUM_EFFECT) if m in recipe["modules"]]
    if len(non_glue) < 2:
        recipe["contrastSkipped"] = True
    elif not any(intensity_of(recipe, m) < 0.40 for m in non_glue):
        quietest, lowest = -1, 2.0
        for m in non_glue:
            if contrast_floor(recipe, m) > 0.35:
                continue
            value = intensity_of(recipe, m)
            if value < lowest:
                lowest, quietest = value, m
        floor = 1.0 if quietest < 0 else contrast_floor(recipe, quietest)
        if quietest < 0 or lowest <= floor:
            recipe["contrastSkipped"] = True
        else:
            factor = (0.35 - floor) / (lowest - floor)
            char = CHAR_INDEX.get(quietest)
            if char is not None:
                recipe["modules"][quietest][char] = scale_index(recipe["modules"][quietest][char], factor)
            if quietest == FILTER:
                recipe["modules"][FILTER][2] = scale_index(recipe["modules"][FILTER][2], factor)
            elif quietest != NOISE:
                mix = MIX_INDEX.get(quietest)
                if mix is not None:
                    recipe["modules"][quietest][mix] = scale_index(recipe["modules"][quietest][mix], factor)

    return recipe
