#!/usr/bin/env python3
"""
CTS-to-Rule 110 compiler.

Translated from Matthew Cook's Mathematica code
("A Concrete View of Rule 110 Computation", 2009).

Takes cyclic tag system rules (each rule length must be a multiple of 6)
and an initial data word, produces a Rule 110 initial condition.
"""

import sys

# --- Background ether ---
BGI_VAL = 9976
BGI = []
v = BGI_VAL
while v > 0:
    BGI.append(v % 2)
    v //= 2
BGI.reverse()
# BGI = [1,0,0,1,1,0,1,1,1,1,1,0,0,0] (14 bits)

def bg(start, n):
    """Generate n background ether bits starting at 1-indexed phase 'start'."""
    return [BGI[(start - 1 + i) % 14] for i in range(n)]

# --- Data blocks (init0 = N, init1 = Y) ---
_n0 = 246005560154658471735510051750569922628065067661
_n1 = 1043746165489466852897089830441756550889834709645
_base = 432 * 10**49

def _to_bits(val):
    bits = []
    while val > 0:
        bits.append(val % 2)
        val //= 2
    bits.reverse()
    return bits

INIT0 = _to_bits(216 * (_n0 + _base))
INIT1 = _to_bits(216 * (_n1 + _base))

# --- Rule 110 ---
def r110(left, center, right):
    return (0x6E >> ((left << 2) | (center << 1) | right)) & 1

def r110_step(cells):
    n = len(cells)
    out = [0] * n
    for i in range(n):
        l = cells[i - 1] if i > 0 else BGI[(14 - 2 + i) % 14]
        c = cells[i]
        r = cells[i + 1] if i < n - 1 else BGI[(i + 1) % 14]
        out[i] = r110(l, c, r)
    return out

# --- Glider structure definitions ---
# s[i] = struct({x, y, pl, pr, b, bl}, period)
# Each defines a glider by its initial cell pattern and phase parameters.

def int_to_bits(val, length):
    bits = []
    v = val
    for _ in range(length):
        bits.append(v % 2)
        v //= 2
    bits.reverse()
    return bits

class Snapshot:
    def __init__(self, x, y, pl, pr, bits):
        self.x = x
        self.y = y
        self.pl = pl
        self.pr = pr
        self.bits = bits[:]

    def __repr__(self):
        return f"S(x={self.x},y={self.y},pl={self.pl},pr={self.pr},bits={''.join(map(str,self.bits))})"

def ev(snap):
    """Evolve a snapshot one Rule 110 step."""
    pl = snap.pl
    pr = snap.pr
    b = snap.bits

    # Extend with background on both sides
    left_ext = bg(pl - 2 + 1, 2)  # 2 cells of bg to the left
    right_ext = bg(pr + 1, 2)  # 2 cells of bg to the right
    extended = left_ext + b + right_ext

    # Apply Rule 110 using ListConvolve-style
    n = len(extended)
    evolved = [0] * n
    for i in range(n):
        l = extended[i - 1] if i > 0 else 0
        c = extended[i]
        r = extended[i + 1] if i < n - 1 else 0
        evolved[i] = r110(l, c, r)

    # Compare with background to find active region
    ref_left = bg(pl + 3 + 1, n)
    ref_right = bg(pr + 5 - n + 1, n)

    # Find leftmost non-background cell
    pl1 = n  # default: all background
    for i in range(n):
        if evolved[i] != ref_left[i]:
            pl1 = i
            break

    # Find rightmost non-background cell
    pr1 = max(pl1, 0)
    for i in range(n - 1, -1, -1):
        if evolved[i] != ref_right[i]:
            pr1 = i
            break

    new_bits = evolved[pl1:pr1 + 1]
    new_x = snap.x + pl1 - 2
    new_y = snap.y + 1
    new_pl = pl1 + (pl + 2) % 14
    new_pr = 1 + (pr + 4) % 14 + pr1 - n

    return Snapshot(new_x, new_y, new_pl % 14, new_pr % 14, new_bits)

def struct(params, period=1):
    """Build a glider structure's spacetime pattern."""
    x, y, pl, pr, b_val, bl = params
    bits = int_to_bits(b_val, bl)
    initial = Snapshot(x, y, pl, pr, bits)

    snapshots = [initial]
    cur = initial
    periods_remaining = period + 1  # +1 because we want 'period' full periods

    for _ in range(30 * periods_remaining + 10):  # safety limit
        cur = ev(cur)
        snapshots.append(cur)

        # Check if returned to initial state
        if (cur.pl == initial.pl and cur.pr == initial.pr and
            cur.bits == initial.bits):
            periods_remaining -= 1
            if periods_remaining <= 0:
                break

    return snapshots[:-1]  # Drop the last (it's the repeat of the first)

# Structure definitions from Cook's code
S = {}
S[1] = struct([3, 0, 1, 10, 4, 8], 2)
S[2] = struct([3, 0, 1, 1, 619, 15], 2)
S[3] = struct([3, 0, 1, 10, 4956, 18], 2)
S[4] = struct([0, 0, 9, 10, 4, 8])
S[5] = struct([5, 0, 9, 14, 1, 1])  # Note: pr=14 means pr=0 (mod 14)

# Component configurations from Cook's code
C = {}
C[1], C[2] = [
    [22, 11, 3] + suffix
    for suffix in [
        [39, 3, 1, 63, 12, 2, 48, 5, 4, 29, 26, 4, 43, 26, 4, 23, 3, 4, 47, 4, 4],
        [39, 3, 1, 87, 6, 2, 32, 2, 4, 13, 23, 4, 27, 16, 4],
    ]
]
C[3], C[4], C[5] = [
    prefix + [4, 17, 22, 4, 39, 27, 4, 47, 4, 4]
    for prefix in [
        [17, 22, 4, 23, 24, 4, 31, 29],
        [17, 22, 4, 47, 18, 4, 15, 19],
        [41, 16, 4, 47, 18, 4, 15, 19],
    ]
]

def sadd(state, block_spec):
    """Join a block to the current state. state = (Snapshot, bits_so_far)."""
    d_cur, bits_so_far = state
    d_new, struct_snapshots = block_spec

    dx = d_new[0] - d_cur.x
    dy = d_new[1] - d_cur.y

    # Walk the struct snapshots to find the right alignment
    x1, y1 = dx, dy
    while y1 > 0:
        if len(struct_snapshots) > 30:
            x1 += 8
            y1 -= 30
        else:
            x1 -= 2
            y1 -= 3

    # Find the matching snapshot
    target_y = -y1
    for snap in struct_snapshots:
        if snap.y == target_y:
            pad = bg(snap.pl - x1 - snap.x + 1, x1 + snap.x)
            new_bits = bits_so_far + pad + snap.bits
            return (Snapshot(snap.x + len(snap.bits), snap.y, snap.pl, snap.pr, []),
                    new_bits)

    # Fallback: use first snapshot
    snap = struct_snapshots[0]
    pad = bg(1, max(0, dx))
    new_bits = bits_so_far + pad + snap.bits
    return (Snapshot(snap.x + len(snap.bits), snap.y, snap.pl, snap.pr, []),
            new_bits)


def cts_to_r110(rules, init):
    """
    Compile a CTS to Rule 110 initial conditions.

    rules: list of lists of 0/1 (productions, each length mult of 6 or empty)
    init: list of 0/1 (initial data word)

    Returns: (b1, b2, b3) - three bit arrays.
    The full initial condition is: ...b1 b1 b1 b2 b3 b3 b3...
    """
    # Step 1: Build production block sequence g1
    # Each production maps to component specs based on its bits
    g1 = []
    for rule in rules:
        if len(rule) == 0:
            # Empty production -> single block type 2
            g1.append(2)
        else:
            # First bit: type depends on bit value
            first_type = 4 if rule[0] == 1 else 5  # 5 - bit
            g1.append((1, 3, first_type))
            # Subsequent bits
            for bit in rule[1:]:
                sub_type = 4 if bit == 1 else 5
                g1.append((4, sub_type))

    # Flatten and convert to component specs
    # Each integer n maps to c[n], which gives (d_params, s_params) triples
    # For now, compute statistics for v

    total_ys = sum(sum(r) for r in rules)
    total_ns = sum(len(r) - sum(r) for r in rules)
    nonempty = sum(1 for r in rules if len(r) > 0)
    empty = sum(1 for r in rules if len(r) == 0)

    v = 76 * total_ys + 80 * total_ns + 60 * nonempty + 43 * empty

    print(f"CTS: {len(rules)} productions, total {total_ys}Y + {total_ns}N",
          file=sys.stderr)
    print(f"v = {v}", file=sys.stderr)

    # Step 2: Build b2 (central data region)
    b2 = []
    # Leading ether padding
    padding = 24 * len(init) + 1
    b2.extend(bg(1, padding * 14))  # generous padding
    # Data word
    for bit in init:
        b2.extend(INIT1 if bit == 1 else INIT0)
    # Trailing
    b2.extend(bg(1, 60))

    # Step 3: Build b1 (left periodic - ossifiers)
    # [A]^v B [A]^13 B [A]^11 B [A]^12 B
    # A = 14 cells of ether, B = ossifier block
    # The B block contains an A4 glider
    # For now, use pure ether as A and our known A4 as B

    # A block = one ether period at the correct phase
    A_block = BGI[:]  # 14 cells

    # B block = A4 ossifier on ether (we need the exact pattern)
    # From Cook's construction, B = A^13 ... but we need the actual B pattern
    # For now, generate the left periodic as ether + A4 at computed spacing

    # The left side repeats [A]^v B [A]^13 B [A]^11 B [A]^12 B
    # with A=14 cells of ether and B being an A4 block
    # Total per repeat: v*14 + 14 + 13*14 + 14 + 11*14 + 14 + 12*14 + 14
    #                 = (v + 13 + 11 + 12 + 4) * 14 = (v + 40) * 14

    # We need B = the A4 glider pattern at t=0
    # A4 in Cook's bgi phase convention:
    # An A4 is a rightward-moving glider with width 10 (phase shift 10)
    # At bgi phase, the A4 boundary should be within the ether

    # For now, use a placeholder B block (ether with A4 perturbation)
    # This needs to be extracted from the actual construction
    B_block = bg(1, 14)  # placeholder

    b1 = []
    for _ in range(3):  # 3 repetitions
        b1.extend(A_block * v)
        b1.extend(B_block)
        b1.extend(A_block * 13)
        b1.extend(B_block)
        b1.extend(A_block * 11)
        b1.extend(B_block)
        b1.extend(A_block * 12)
        b1.extend(B_block)

    # Step 4: Build b3 (right periodic - productions)
    # This is the complex part requiring the full struct/ev/sadd machinery
    # For now, output sizes
    b3 = bg(1, 100)  # placeholder

    print(f"b1: {len(b1)} cells (left periodic, ossifiers)", file=sys.stderr)
    print(f"b2: {len(b2)} cells (central, data word)", file=sys.stderr)
    print(f"b3: {len(b3)} cells (right periodic, productions) [PLACEHOLDER]",
          file=sys.stderr)

    return b1, b2, b3


def main():
    if len(sys.argv) > 1 and sys.argv[1] == '--test':
        # Test with Cook's example: CTS {YYYYYY, empty} starting with Y
        rules = [[1,1,1,1,1,1], []]
        init = [1]
        b1, b2, b3 = cts_to_r110(rules, init)
        print(f"\nTotal IC size: {len(b1) + len(b2) + len(b3)} cells")

        # Verify: run the IC for a few generations
        cells = b1[-1000:] + b2 + b3[:1000]  # truncated for testing
        print(f"Test region: {len(cells)} cells")

    else:
        # Just show the decoded blocks
        print("Cook's CTS-to-R110 compiler")
        print(f"init0: {len(INIT0)} bits (N/0 data block)")
        print(f"init1: {len(INIT1)} bits (Y/1 data block)")
        print(f"bgi:   {BGI} (ether period)")

        print(f"\nStructure S[1]: {len(S[1])} snapshots")
        print(f"Structure S[2]: {len(S[2])} snapshots")
        print(f"Structure S[3]: {len(S[3])} snapshots")
        print(f"Structure S[4]: {len(S[4])} snapshots")
        print(f"Structure S[5]: {len(S[5])} snapshots")

        for i in range(1, 6):
            print(f"\nS[{i}] snapshots:")
            for j, snap in enumerate(S[i][:5]):
                print(f"  {j}: {snap}")

if __name__ == '__main__':
    main()
