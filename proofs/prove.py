"""Machine-checked proofs (z3, bit-vector theory) of the bit tricks in hyperjson.hpp.

    python3 -I proofs/prove.py          needs the z3 Python bindings

Each claim is an equivalence over ALL 64-bit inputs: the C++ expression, transcribed into
z3, equals a plain sequential specification. z3 proves it by showing that a counterexample
cannot exist (unsat). The transcriptions follow the C++ operator for operator; a reviewer
checks them against the header, which is short.
"""
import sys
import time
from z3 import (BitVec, BitVecVal, Extract, Concat, If, Solver, unsat, ULT, UGE, UGT, ULE,
                LShR, And, Or, Not, Implies, BitVecSort, set_param)

M = (1 << 64) - 1
EVEN = BitVecVal(0x5555555555555555, 64)
ODD = BitVecVal(0xAAAAAAAAAAAAAAAA, 64)


def bit(x, i):
    return Extract(i, i, x)  # 1-bit vector


def prove(name, claim_negation_solver_fn):
    t0 = time.time()
    s = Solver()
    claim_negation_solver_fn(s)
    r = s.check()
    dt = time.time() - t0
    if r == unsat:
        print(f"  PROVED   {name}  ({dt:.1f}s)")
        return True
    print(f"  FAILED   {name}: {r}")
    if r != unsat:
        print("   counterexample:", s.model() if r.r == 1 else "unknown")
    return False


ok = True

# --- 1. prefix_xor: x ^= x<<1; x ^= x<<2; ... x ^= x<<32 gives bit i = x[0] ^ ... ^ x[i]
def p1(s):
    x = BitVec('x', 64)
    y = x
    for sh in (1, 2, 4, 8, 16, 32):
        y = y ^ (y << sh)
    spec_bits = []
    acc = bit(x, 0)
    spec_bits.append(acc)
    for i in range(1, 64):
        acc = acc ^ bit(x, i)
        spec_bits.append(acc)
    spec = Concat(*reversed(spec_bits))
    s.add(y != spec)

ok &= prove("prefix_xor: the six shift-xor steps compute the inclusive prefix XOR of a 64-bit word", p1)


# --- 2. compute_escaped_mask_branchless: escaped characters and the carry to the next block
def p2(s):
    bs = BitVec('bs', 64)
    prev = BitVec('prev', 64)
    s.add(Or(prev == 0, prev == 1))
    bs_valid = bs & ~prev
    starts = bs_valid & ~(bs_valid << 1)
    even_starts = starts & EVEN
    odd_starts = starts & ODD
    even_end = bs_valid + even_starts
    odd_end = bs_valid + odd_starts
    escaped = prev | ((bs_valid ^ even_end) & ODD) | ((bs_valid ^ odd_end) & EVEN)
    carry_out = If(ULT(odd_end, bs_valid), BitVecVal(1, 64), BitVecVal(0, 64))
    # specification: a character is escaped iff the one before it is a backslash that is not escaped itself
    e = [bit(prev, 0)]
    for i in range(1, 64):
        e.append(bit(bs, i - 1) & ~e[i - 1])
    spec_escaped = Concat(*reversed(e))
    spec_carry = Concat(BitVecVal(0, 63), bit(bs, 63) & ~e[63])
    s.add(Or(escaped != spec_escaped, carry_out != spec_carry))

ok &= prove("escaped mask: the carry trick equals the sequential rule 'escaped = after an unescaped backslash', "
            "including the carry into the next block", p2)


# --- 3. Stage 1 of a block: the bit-parallel structural / closing-quote masks vs a sequential automaton
def p3(s):
    op, ws, q, bs = (BitVec(n, 64) for n in ('op', 'ws', 'q', 'bs'))
    prev_escaped = BitVec('prev_escaped', 64)
    prev_in_string = BitVec('prev_in_string', 64)   # 0 or all ones (the broadcast of the last block's state)
    prev_non_scalar = BitVec('prev_non_scalar', 64)
    s.add(Or(prev_escaped == 0, prev_escaped == 1), Or(prev_in_string == 0, prev_in_string == M), Or(prev_non_scalar == 0, prev_non_scalar == 1))
    # ---- the C++ (Stage1::block, slow path)
    bs_valid = bs & ~prev_escaped
    starts = bs_valid & ~(bs_valid << 1)
    es, os_ = starts & EVEN, starts & ODD
    ee, oe = bs_valid + es, bs_valid + os_
    escaped = prev_escaped | ((bs_valid ^ ee) & ODD) | ((bs_valid ^ oe) & EVEN)
    qq = q & ~escaped
    pre = qq
    for sh in (1, 2, 4, 8, 16, 32):
        pre = pre ^ (pre << sh)
    sm = pre ^ prev_in_string
    str_all = sm | qq
    non_scalar = ws | op | str_all
    follows = (non_scalar << 1) | prev_non_scalar
    structural = (op & ~str_all) | (qq & sm) | (~non_scalar & follows)
    closeq = qq & ~sm
    # ---- the sequential specification, one byte at a time
    esc = bit(prev_escaped, 0)
    in_str = bit(prev_in_string, 0)
    pns = bit(prev_non_scalar, 0)
    one = BitVecVal(1, 1)
    spec_struct, spec_close = [], []
    for i in range(64):
        if i > 0:
            esc = bit(bs, i - 1) & ~esc            # this byte is escaped iff the previous one was an unescaped backslash
        quote = bit(q, i) & ~esc                    # an unescaped quote toggles the string state
        in_str = in_str ^ quote
        opening = quote & in_str
        closing = quote & ~in_str
        inside_or_quote = in_str | quote            # string content and both quotes
        opi, wsi = bit(op, i), bit(ws, i)
        non_scalar_i = wsi | opi | inside_or_quote
        scalar_start = ~non_scalar_i & pns
        spec_struct.append((opi & ~inside_or_quote) | opening | scalar_start)
        spec_close.append(closing)
        pns = non_scalar_i
    spec_structural = Concat(*reversed(spec_struct))
    spec_closeq = Concat(*reversed(spec_close))
    # carried state into the next block
    next_in_string = LShR(sm, 63)            # C++: arithmetic shift broadcast; compare the bit only
    s.add(Or(structural != spec_structural, closeq != spec_closeq,
             Extract(0, 0, next_in_string) != in_str, Extract(0, 0, LShR(non_scalar, 63)) != pns))

ok &= prove("stage 1: structural and closing-quote masks of a 64-byte block equal the sequential automaton "
            "(string state, escapes, scalar starts), and the state handed to the next block is right", p3)


# --- 4. leading_digits: counts the digits at the front of 8 bytes
def clz_like_ctz(x):
    # count of trailing zero bits of x (x != 0), as a nested If
    r = BitVecVal(63, 64)
    for i in range(62, -1, -1):
        r = If(Extract(i, i, x) == 1, BitVecVal(i, 64), r)
    r = If(Extract(63, 63, x) == 1, BitVecVal(63, 64), r) if False else r
    return r


def p4(s):
    c = BitVec('c', 64)
    nondigit = ((c + BitVecVal(0x4646464646464646, 64)) | (c - BitVecVal(0x3030303030303030, 64))) & BitVecVal(0x8080808080808080, 64)
    # ctz(nondigit) >> 3, or 8 when nondigit == 0
    ctz = BitVecVal(64, 64)
    for i in range(63, -1, -1):
        ctz = If(Extract(i, i, nondigit) == 1, BitVecVal(i, 64), ctz)
    n = If(nondigit == 0, BitVecVal(8, 64), LShR(ctz, 3))
    # specification: the number of leading '0'..'9' bytes (byte 0 is the least significant)
    spec = BitVecVal(0, 64)
    all_digits = BitVecVal(1, 1)
    count = BitVecVal(0, 64)
    run = BitVecVal(1, 1)
    for i in range(8):
        b = Extract(8 * i + 7, 8 * i, c)
        is_digit = And(UGE(b, 0x30), ULE(b, 0x39))
        run = If(And(run == 1, is_digit), BitVecVal(1, 1), BitVecVal(0, 1))
        count = count + If(run == 1, BitVecVal(1, 64), BitVecVal(0, 64))
    s.add(n != count)

ok &= prove("leading_digits: counts exactly the digit bytes before the first non-digit, for any 8 bytes "
            "(borrows between bytes cannot change the first non-digit's position)", p4)


# --- 5. digit_count(v): the number of decimal digits, via clz and a multiply
def p5(s):
    v0 = BitVec('v', 64)
    v = v0 | 1                                      # the C++ sets the low bit first
    x = v
    clz = BitVecVal(64, 64)
    for i in range(0, 64):
        clz = If(Extract(i, i, x) == 1, BitVecVal(63 - i, 64), clz)
    bits = BitVecVal(64, 64) - clz                # 1..64
    n = LShR(bits * BitVecVal(1233, 64), 12)
    pow10 = [10 ** k for k in range(20)]
    # POW10_TABLE[n] indexed by n in 0..19 (n <= 19 always holds: bits <= 64 -> n <= 19)
    tbl = BitVecVal(pow10[19], 64)
    for k in range(18, -1, -1):
        tbl = If(n == k, BitVecVal(pow10[k], 64), tbl)
    n = If(ULT(v, tbl), n - 1, n)
    got = n + 1
    # specification: 1 + number of powers of ten <= v (for v >= 1; v = 0 has one digit)
    spec = BitVecVal(1, 64)
    for k in range(1, 20):
        spec = spec + If(UGE(v0, BitVecVal(10 ** k, 64)), BitVecVal(1, 64), BitVecVal(0, 64))
    s.add(got != spec)

ok &= prove("digit_count: (bits*1233)>>12, then one comparison, is the exact decimal length of every uint64", p5)


# --- 6. write: the multiply-shift divisions used by the integer printer
def p6(s):
    v = BitVec('v', 32)
    vv = Concat(BitVecVal(0, 32), v)
    # v/10000 for v < 10^8 : (v * 109951163) >> 40
    c1 = Implies(ULT(v, 100000000), Extract(31, 0, LShR(vv * BitVecVal(109951163, 64), 40)) == (v / BitVecVal(10000, 32)))
    # v/10000 for v < 10^6 : (v * 429497) >> 32
    c2 = Implies(ULT(v, 1000000), Extract(31, 0, LShR(vv * BitVecVal(429497, 64), 32)) == (v / BitVecVal(10000, 32)))
    # v/100 for v < 10^4 : (v * 5243) >> 19  (32-bit arithmetic)
    c3 = Implies(ULT(v, 10000), LShR(v * BitVecVal(5243, 32), 19) == (v / BitVecVal(100, 32)))
    s.add(Not(And(c1, c2, c3)))

ok &= prove("itoa: the three multiply-shift reciprocals divide exactly (v/10^4 below 10^8 and 10^6, v/100 below 10^4)", p6)

print("\nALL PROOFS PASSED" if ok else "\nSOME PROOFS FAILED")
sys.exit(0 if ok else 1)
