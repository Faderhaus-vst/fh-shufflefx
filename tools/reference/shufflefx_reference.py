"""Independent reference implementation of the ShuffleFX seed engine.

This is deliberately a *second* implementation, written from the specification rather than translated from
the C++ line by line. Its job is to disagree: if the two implementations ever produce different values for
the same input, that is a finding, and it surfaces before the large golden file is frozen rather than after
(docs/DECISIONS.md D-09, D-32).

It grows alongside the generator. Keep it free of numpy and of anything that would make it a port of the
C++ instead of a check on it.
"""

MASK64 = (1 << 64) - 1
MASK32 = 0xFFFFFFFF


# ---------------------------------------------------------------------------------------------------------
# Hashing (src/core/Hash.h)
# ---------------------------------------------------------------------------------------------------------

def splitmix64(x: int) -> int:
    """Mixing finalizer applied to x + gamma. The gamma matters: without it splitmix64(0) would be 0."""
    z = (x + 0x9E3779B97F4A7C15) & MASK64
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK64
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK64
    return z ^ (z >> 31)


def fnv1a64(text: str) -> int:
    """FNV-1a over the UTF-8 bytes of text, read unsigned."""
    h = 0xCBF29CE484222325
    for b in text.encode("utf-8"):
        h = ((h ^ b) * 0x100000001B3) & MASK64
    return h


def sub_seed(seed: int, module_id: str, purpose: int) -> int:
    """Per-module, per-decision sub-seed.

    The three inputs are folded in one after another. XOR-ing them, as the original DESIGN 4.2 formula did,
    is commutative and made sub_seed(a, id, b) equal sub_seed(b, id, a) (D-32).
    """
    h = splitmix64(seed)
    h = splitmix64(h ^ fnv1a64(module_id))
    h = splitmix64(h ^ purpose)
    return h


# ---------------------------------------------------------------------------------------------------------
# PRNG (src/core/Prng.h)
# ---------------------------------------------------------------------------------------------------------

class Pcg32:
    """PCG32, XSH-RR variant."""

    DEFAULT_STREAM = 0xDA3E39CB94B95BDB

    def __init__(self, seed: int, stream: int = DEFAULT_STREAM):
        self.increment = ((stream << 1) | 1) & MASK64
        self.state = 0
        self._step()
        self.state = (self.state + seed) & MASK64
        self._step()

    def _step(self) -> None:
        self.state = (self.state * 0x5851F42D4C957F2D + self.increment) & MASK64

    def next_uint32(self) -> int:
        previous = self.state
        self._step()
        xorshifted = (((previous >> 18) ^ previous) >> 27) & MASK32
        rot = (previous >> 59) & MASK32
        return ((xorshifted >> rot) | (xorshifted << ((32 - rot) & 31))) & MASK32

    def next_below(self, bound: int) -> int:
        """Unbiased value in [0, bound). Lemire's method with a 2^32 mod bound rejection threshold."""
        if bound == 0:
            return 0
        product = self.next_uint32() * bound
        low = product & MASK32
        if low < bound:
            threshold = (0x100000000 - bound) % bound
            while low < threshold:
                product = self.next_uint32() * bound
                low = product & MASK32
        return product >> 32

    def next_in_range(self, minimum: int, maximum: int) -> int:
        if maximum <= minimum:
            return minimum
        return minimum + self.next_below(maximum - minimum + 1)


# ---------------------------------------------------------------------------------------------------------
# Distributions (src/core/Distributions.h) - implements the D-34 recommendation
# ---------------------------------------------------------------------------------------------------------

UNIFORM, CENTRED, LOW_BIASED, HIGH_BIASED = 0, 1, 2, 3

SHAPE_NAMES = {UNIFORM: "uniform", CENTRED: "centred",
               LOW_BIASED: "lowBiased", HIGH_BIASED: "highBiased"}
SHAPE_BY_NAME = {v: k for k, v in SHAPE_NAMES.items()}


def draw_index(rng: Pcg32, steps: int, shape: int) -> int:
    """Quantised draw in [0, steps).

    The shape applies to the index. Whether the index later maps to a value linearly or logarithmically is
    a property of the mapping, not of the distribution, so 'log, Beta' is CENTRED over a log-mapped range.
    """
    if steps <= 1:
        return 0
    if shape == UNIFORM:
        return rng.next_below(steps)
    a = rng.next_below(steps)
    b = rng.next_below(steps)
    if shape == CENTRED:
        return (a + b) // 2      # half-step downward bias, immaterial at 8-12 bit resolution
    if shape == LOW_BIASED:
        return min(a, b)
    if shape == HIGH_BIASED:
        return max(a, b)
    raise ValueError(f"unknown shape {shape}")


def weighted_choice(rng: Pcg32, weights) -> int:
    """Index chosen in proportion to weights. Entries with weight 0 are never chosen."""
    total = sum(weights)
    if total == 0:
        return 0
    pick = rng.next_below(total)
    for i, w in enumerate(weights):
        if pick < w:
            return i
        pick -= w
    return len(weights) - 1


def weighted_order(rng: Pcg32, weights):
    """A full ordering of the indices, drawn by repeated weighted choice without replacement.

    Zero-weight entries are excluded entirely rather than appended, so a module a mode never uses cannot be
    reached even when everything else has been drawn.
    """
    remaining = list(weights)
    order = []
    while any(w > 0 for w in remaining):
        i = weighted_choice(rng, remaining)
        order.append(i)
        remaining[i] = 0
    return order


def draw_bool(rng: Pcg32, percent: int) -> bool:
    """True in `percent` out of 100 draws."""
    return rng.next_below(100) < percent


# ---------------------------------------------------------------------------------------------------------
# Seed strings (src/core/Seed.cpp)
# ---------------------------------------------------------------------------------------------------------

ALPHABET = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"
PAYLOAD_LENGTH = 7
CHECKSUM_BITS = 3
CURRENT_GENERATOR_VERSION = 10

MODE_NAMES = ["Subtle", "Rhythmic", "Dirty", "Chaos"]


def checksum_of(value: int) -> int:
    return splitmix64(value) & 0x7


def mode_of(value: int) -> int:
    return value >> 30


def with_mode(value: int, mode: int) -> int:
    return (value & 0x3FFFFFFF) | (mode << 30)


def seed_to_string(value: int, generator_version: int = CURRENT_GENERATOR_VERSION) -> str:
    bits = (value << CHECKSUM_BITS) | checksum_of(value)
    body = "".join(ALPHABET[(bits >> (5 * (PAYLOAD_LENGTH - 1 - i))) & 0x1F] for i in range(PAYLOAD_LENGTH))
    return f"V{generator_version}-{body[:4]}-{body[4:]}"


def _decode_character(c: str):
    if c.isdigit():
        return int(c)
    c = c.upper()
    if c == "O":
        return 0
    if c in ("I", "L"):
        return 1
    return ALPHABET.index(c) if c in ALPHABET[10:] else None


def parse_seed(text: str):
    """Returns (value, generator_version) or a reason string."""
    cleaned = "".join(ch for ch in text.strip().upper() if ch not in "- \t")
    if not cleaned:
        return "empty"

    generator_version = CURRENT_GENERATOR_VERSION

    # The body is always the last 7 characters; anything in front is the version prefix. Scanning forward
    # for digits instead would swallow a body that starts with digits (D-33).
    if len(cleaned) > PAYLOAD_LENGTH:
        prefix = cleaned[:-PAYLOAD_LENGTH]
        digits = prefix[1:]
        if not prefix.startswith("V") or not (digits == "" or digits.isdigit()):
            return "badLength"
        if digits == "":
            return "badVersion"
        generator_version = int(digits)
        if not 1 <= generator_version <= CURRENT_GENERATOR_VERSION:
            return "badVersion"
        cleaned = cleaned[-PAYLOAD_LENGTH:]
    elif len(cleaned) < PAYLOAD_LENGTH:
        return "badLength"

    bits = 0
    for ch in cleaned:
        digit = _decode_character(ch)
        if digit is None:
            return "badCharacter"
        bits = (bits << 5) | digit

    value = bits >> CHECKSUM_BITS
    if (bits & 0x7) != checksum_of(value):
        return "badChecksum"

    return value, generator_version
