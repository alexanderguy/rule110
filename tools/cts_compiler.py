#!/usr/bin/env python3
"""
CTS-to-Rule 110 compiler.

Faithful translation of Matthew Cook's CTToR110 Mathematica code
("A Concrete View of Rule 110 Computation", 2009).

Takes cyclic tag system rules (each rule length must be a multiple of 6)
and an initial data word, produces a Rule 110 initial condition.
"""

import sys


# ---------------------------------------------------------------------------
# Background ether (14-cell repeating pattern)
# ---------------------------------------------------------------------------

def _int_to_bits(val):
    """Convert a positive integer to its binary digits (MSB first)."""
    if val == 0:
        return [0]
    bits = []
    while val > 0:
        bits.append(val & 1)
        val >>= 1
    bits.reverse()
    return bits


def _int_to_bits_padded(val, length):
    """IntegerDigits[val, 2, length] -- binary with exactly `length` digits."""
    bits = []
    for _ in range(length):
        bits.append(val & 1)
        val >>= 1
    bits.reverse()
    return bits


BGI = _int_to_bits(9976)  # [1,0,0,1,1,0,1,1,1,1,1,0,0,0]
assert len(BGI) == 14


def bg(start, n):
    """bg[s_, n_] -- n ether bits starting at 1-indexed position `start`."""
    return [BGI[(start - 1 + i) % 14] for i in range(n)]


# ---------------------------------------------------------------------------
# Data blocks for encoding init bits
# ---------------------------------------------------------------------------

_n0 = 246005560154658471735510051750569922628065067661
_n1 = 1043746165489466852897089830441756550889834709645

INIT0 = _int_to_bits(216 * (_n0 + 432 * 10**49))
INIT1 = _int_to_bits(216 * (_n1 + 432 * 10**49))


# ---------------------------------------------------------------------------
# Rule 110 evolution of a snapshot
# ---------------------------------------------------------------------------

def ev(snap):
    """
    ev[s[d[x_, y_], pl_, pr_, b_]] -- evolve one Rule 110 step.

    snap = (x, y, pl, pr, bits)
    Returns a new snapshot tuple.
    """
    x, y, pl, pr, b = snap

    # Build extended cell array: bg[pl-2, 2] ++ b ++ bg[pr, 2]
    left_bg = bg(pl - 2, 2)
    right_bg = bg(pr, 2)
    extended = left_bg + b + right_bg

    # ListConvolve[{1, 2, 4}, extended] gives 4*c[i] + 2*c[i+1] + 1*c[i+2]
    # then Sign[BitAnd[2^result, 110]]
    n = len(extended)
    r = []
    for i in range(n - 2):
        idx = 4 * extended[i] + 2 * extended[i + 1] + extended[i + 2]
        r.append((110 >> idx) & 1)

    lr = len(r)

    # pl1: first position where r differs from bg[pl+3, lr]
    bg_left = bg(pl + 3, lr)
    pl1 = None
    for i in range(lr):
        if r[i] != bg_left[i]:
            pl1 = i + 1  # 1-indexed
            break
    if pl1 is None:
        pl1 = lr  # default from: {} -> {{Length[r]}}

    # pr1: last position where r differs from bg[pr+5-lr, lr]
    bg_right = bg(pr + 5 - lr, lr)
    pr1_found = None
    for i in range(lr - 1, -1, -1):
        if r[i] != bg_right[i]:
            pr1_found = i + 1  # 1-indexed
            break
    if pr1_found is None:
        pr1_found = 1  # default from: {} -> {{1}}

    pr1 = max(pl1, pr1_found)

    new_bits = r[pl1 - 1: pr1]  # Take[r, {pl1, pr1}] (1-indexed inclusive)
    new_x = x + pl1 - 2
    new_y = y + 1
    new_pl = pl1 + (pl + 2) % 14
    new_pr = 1 + (pr + 4) % 14 + pr1 - lr

    return (new_x, new_y, new_pl, new_pr, new_bits)


# ---------------------------------------------------------------------------
# struct -- build a glider's spacetime pattern over `period` full periods
# ---------------------------------------------------------------------------

def struct(params, period=1):
    """
    struct[{x_, y_, pl_, pr_, b_, bl_}, p_] -- build glider spacetime.

    Returns list of snapshots (one per timestep), covering `period` full
    periods of the glider (the final repeat snapshot is dropped).
    """
    x_val, y_val, pl, pr, b_val, bl = params
    bits = _int_to_bits_padded(b_val, bl)
    gr = (x_val, y_val, pl, pr, bits)

    result = [gr]
    # Mathematica's NestWhile tests the initial value first, which matches
    # Rest[gr] === Rest[gr] (always true), so p2 is decremented once at start.
    # Net effect: we need p2 = period (not period + 1).
    p2 = period

    while True:
        cur = ev(result[-1])
        result.append(cur)

        if cur[2:] == gr[2:]:
            p2 -= 1
        if p2 <= 0:
            break

    return result[:-1]  # Drop[-1]


# ---------------------------------------------------------------------------
# Structure definitions: s[1]..s[5]
# ---------------------------------------------------------------------------

S = {
    1: struct([3, 0, 1, 10, 4, 8], 2),
    2: struct([3, 0, 1, 1, 619, 15], 2),
    3: struct([3, 0, 1, 10, 4956, 18], 2),
    4: struct([0, 0, 9, 10, 4, 8]),
    5: struct([5, 0, 9, 14, 1, 1]),
}


# ---------------------------------------------------------------------------
# Component configurations: c[1]..c[5]
# ---------------------------------------------------------------------------

C = {}
C[1] = [22, 11, 3, 39, 3, 1, 63, 12, 2, 48, 5, 4, 29, 26, 4, 43, 26, 4,
        23, 3, 4, 47, 4, 4]
C[2] = [22, 11, 3, 39, 3, 1, 87, 6, 2, 32, 2, 4, 13, 23, 4, 27, 16, 4]
C[3] = [17, 22, 4, 23, 24, 4, 31, 29, 4, 17, 22, 4, 39, 27, 4, 47, 4, 4]
C[4] = [17, 22, 4, 47, 18, 4, 15, 19, 4, 17, 22, 4, 39, 27, 4, 47, 4, 4]
C[5] = [41, 16, 4, 47, 18, 4, 15, 19, 4, 17, 22, 4, 39, 27, 4, 47, 4, 4]


# ---------------------------------------------------------------------------
# sadd -- concatenate a structure block onto the running bit pattern
# ---------------------------------------------------------------------------

def sadd(state, block_spec):
    """
    sadd[{d[x_, y_], b_}, {d[dx_, dy_], st_}]

    state = ((x, y), bits_list)
    block_spec = ((dx, dy), struct_snapshots)

    Returns ((new_x, new_y), extended_bits_list).
    """
    (cx, cy), b = state
    (dx, dy), st = block_spec

    x1 = dx - cx
    y1 = dy - cy

    while y1 > 0:
        if len(st) > 30:
            x1 += 8
            y1 -= 30
        else:
            x1 -= 2
            y1 -= 3

    # Find matching snapshot with y == -y1
    target_y = -y1
    matched = False
    for snap in st:
        sx, sy, spl, spr, sb = snap
        if sy == target_y:
            x2 = sx + len(sb)
            y2 = -y1
            pad = bg(spl - x1 - sx, x1 + sx)
            b2 = pad + sb
            matched = True
            break

    if not matched:
        raise RuntimeError(f"sadd: no snapshot with y={target_y} in struct")

    return ((x2, y2), b + b2)


# ---------------------------------------------------------------------------
# CTToR110 -- the main compiler
# ---------------------------------------------------------------------------

def cts_to_r110(rules, init):
    """
    CTToR110[rules_, init_]

    rules: list of lists of 0/1; each rule's length must be a multiple of 6
           (empty list [] is allowed).
    init:  list of 0/1 (initial data word).

    Returns (b1, b2, b3) -- three bit arrays forming the initial condition.
    """
    # Validate
    for rule in rules:
        if len(rule) % 6 != 0 and len(rule) != 0:
            raise ValueError(f"Rule length {len(rule)} is not a multiple of 6")

    # --- Step 1: Build g1 ---
    # For each rule, produce nested block specs.
    # Empty rule -> {{{2}}}
    # Non-empty rule -> {{{1, 3, 5-first_bit}}, Table[{4, 5-bit}, ...]}
    # Then flatten one level and replace each integer a with
    #   partition(c[a], 3) mapped to (d[t1, t2], s[t3]).

    raw_blocks = []
    for rule in rules:
        if len(rule) == 0:
            raw_blocks.append([[2]])
        else:
            first_group = [1, 3, 5 - rule[0]]
            rest_groups = [[4, 5 - rule[n]] for n in range(1, len(rule))]
            raw_blocks.append([first_group] + rest_groups)

    # Flatten one level: raw_blocks is list of lists of lists -> list of lists
    flat_ints = []
    for block in raw_blocks:
        for group in block:
            flat_ints.append(group)

    # Replace each integer a with partition(c[a], 3) -> (d[t1,t2], s[t3])
    # Then each group of integers becomes a list of (d, s) pairs.
    # The result g1 is a flat list of (d[dx, dy], s[idx]) pairs.
    g1 = []
    for group in flat_ints:
        for a in group:
            triples = C[a]
            # Partition into triples
            for i in range(0, len(triples), 3):
                t1, t2, t3 = triples[i], triples[i + 1], triples[i + 2]
                g1.append(((t1, t2), S[t3]))

    # --- Step 2: MapThread optimization ---
    # MapThread[If[#1 === #2 === {d[22,11], s3}, {d[20,8], s3}, #1] &,
    #           {g1, RotateRight[g1, 6]}]
    # RotateRight[g1, 6] means element i of rotated = g1[(i-6) % len].
    # Both #1 and #2 must be {d[22,11], s3} for the replacement to apply.
    # MapThread produces a new list (no in-place mutation).

    s3_val = S[3]
    g1_old = list(g1)
    n_g1 = len(g1_old)
    g1 = []
    for i in range(n_g1):
        elem = g1_old[i]
        rotated_elem = g1_old[(i - 6) % n_g1]
        if (elem[0] == (22, 11) and elem[1] is s3_val and
                rotated_elem[0] == (22, 11) and rotated_elem[1] is s3_val):
            g1.append(((20, 8), s3_val))
        else:
            g1.append(elem)

    g1_orig = list(g1)

    # --- Step 3: Repeat g1 until sum of all dy values is divisible by 30 ---
    # nr starts at 0; each iteration increments nr then appends another copy.
    # After the loop, g2 has (nr + 1) copies of g1.
    nr = 0
    g2 = list(g1_orig)
    while sum(pair[0][1] for pair in g2) % 30 != 0:
        nr += 1
        g2 = g2 + list(g1_orig)

    # --- Step 4: Extract y1 ---
    # y1 = g2[[1, 1, 2]] - 11  (first element's d's second component minus 11)
    y1 = g2[0][0][1] - 11
    if y1 < 0:
        y1 += 30

    # --- Step 5: Extract x1 from last element of g2 ---
    # Cases[Last[g2][[2]], s[d[x_, y1], _, _, a_] :> (x1 = x + Length[a])]
    # Last[g2][[2]] is the struct (list of snapshots) from the last element.
    # We search for a snapshot whose y == y1, and set x1 = snap.x + len(snap.bits).
    last_struct = g2[-1][1]
    x1 = None
    for snap in last_struct:
        sx, sy, spl, spr, sb = snap
        if sy == y1:
            x1 = sx + len(sb)
            break
    if x1 is None:
        raise RuntimeError(f"No snapshot with y={y1} in last struct of g2")

    # --- Step 6: Fold sadd over g2, starting from {d[x1, y1], {}} ---
    g3_state = ((x1, y1), [])
    for block in g2:
        g3_state = sadd(g3_state, block)

    # g3 = {d[x2, y2], accumulated_bits}
    g3_pos, g3_bits = g3_state

    # --- Step 7: Compute sp (spacing) ---
    # sp = Ceiling[5 * Length[g3[[2]]] / (28 * nr)] + 2
    if nr == 0:
        raise RuntimeError("nr is 0; cannot compute spacing")
    sp = -(-( 5 * len(g3_bits) ) // (28 * nr)) + 2

    # --- Step 8: Build b1 (left region -- ossifiers) ---
    # Fold[sadd, {d[17, 1], {}},
    #   Flatten[Table[{{d[sp*28+6, 1], s[5]}, {d[398, 1], s[5]},
    #     {d[342, 1], s[5]}, {d[370, 1], s[5]}}, {3}], 1]][[2]]
    # Then append bg[4, 11].

    ossifier_blocks = []
    for _ in range(3):
        ossifier_blocks.append(((sp * 28 + 6, 1), S[5]))
        ossifier_blocks.append(((398, 1), S[5]))
        ossifier_blocks.append(((342, 1), S[5]))
        ossifier_blocks.append(((370, 1), S[5]))

    b1_state = ((17, 1), [])
    for block in ossifier_blocks:
        b1_state = sadd(b1_state, block)

    b1 = b1_state[1] + bg(4, 11)

    # --- Step 9: Build b2 (center -- data word + padding) ---
    # Flatten[Join[
    #   Table[bgi, {sp*2 + 1 + 24*Length[init]}],
    #   init /. {0 -> init0, 1 -> init1},
    #   bg[1, 9],
    #   bg[6, 60 - g2[[1,1,1]] + g3[[1,1]] + If[g2[[1,1,2]] < g3[[1,2]], 8, 0]]
    # ]]

    b2 = []
    # Table[bgi, {sp*2 + 1 + 24*len(init)}] -- repeat BGI that many times
    num_bgi = sp * 2 + 1 + 24 * len(init)
    for _ in range(num_bgi):
        b2.extend(BGI)

    # init data blocks
    for bit in init:
        if bit == 0:
            b2.extend(INIT0)
        else:
            b2.extend(INIT1)

    # bg[1, 9]
    b2.extend(bg(1, 9))

    # bg[6, count] where count = 60 - g2[0][0][0] + g3_pos[0] + (8 if g2[0][0][1] < g3_pos[1] else 0)
    g2_first_dx = g2[0][0][0]
    g2_first_dy = g2[0][0][1]
    g3_x = g3_pos[0]
    g3_y = g3_pos[1]
    bg_count = 60 - g2_first_dx + g3_x + (8 if g2_first_dy < g3_y else 0)
    b2.extend(bg(6, bg_count))

    # --- Step 10: b3 is the accumulated production bits ---
    b3 = g3_bits

    return (b1, b2, b3)


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main():
    rules = [[1, 1, 1, 1, 1, 1], []]
    init = [1]

    b1, b2, b3 = cts_to_r110(rules, init)

    print(f"b1 size: {len(b1)}", file=sys.stderr)
    print(f"b2 size: {len(b2)}", file=sys.stderr)
    print(f"b3 size: {len(b3)}", file=sys.stderr)

    full_ic = b1 + b2 + b3
    print(",".join(str(x) for x in full_ic))


if __name__ == "__main__":
    main()
