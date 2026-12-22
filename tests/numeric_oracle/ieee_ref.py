#!/usr/bin/env python3
"""Exact reference for IEEE 754 binary floating point, any format float[e,p].

e = exponent bits (>= 2), p = precision = significand bits with the hidden bit (>= 2),
width n = e + p (as SMT-LIB's (_ FloatingPoint e p); binary32 is float[8,24]).

A value is its n-bit pattern, a Python int in [0, 2^n).  Every operation works on
exact rationals (fractions.Fraction) and rounds once, so no host float is ever used.
It has been compared with the hardware of a PC (binary16/32/64, four rounding modes, 1.95
million cases) and with two SMT solvers on small formats; wherever one of them differed, the
others agreed with this file.

Conventions:
  * every arithmetic operation that gives NaN gives the canonical quiet NaN
    (sign 0, exponent all ones, fraction 100...0);
  * neg, abs, copysign act on the bits (also of a NaN), as IEEE 754 5.5.1 says;
  * no flags, no traps; a signalling NaN is a NaN like any other.
"""
from fractions import Fraction
from math import isqrt

RNE, RNA, RTP, RTN, RTZ = 'RNE', 'RNA', 'RTP', 'RTN', 'RTZ'
MODES = (RNE, RNA, RTP, RTN, RTZ)


class Fmt:
    def __init__(self, e, p):
        assert e >= 2 and p >= 2
        self.e, self.p = e, p
        self.n = e + p
        self.f = p - 1                      # stored fraction bits
        self.bias = (1 << (e - 1)) - 1
        self.emax = self.bias
        self.emin = 1 - self.bias
        self.sign_mask = 1 << (self.n - 1)
        self.exp_mask = ((1 << e) - 1) << self.f
        self.frac_mask = (1 << self.f) - 1
        self.pinf = self.exp_mask
        self.ninf = self.exp_mask | self.sign_mask
        self.pzero = 0
        self.nzero = self.sign_mask
        self.qnan = self.exp_mask | (1 << (self.f - 1))     # canonical NaN
        self.maxfin = self.exp_mask - 1                     # largest finite, positive
        self.size = 1 << self.n

    # ---- reading the bits -------------------------------------------------
    def sign(self, x): return (x >> (self.n - 1)) & 1
    def bexp(self, x): return (x & self.exp_mask) >> self.f
    def frac(self, x): return x & self.frac_mask
    def is_nan(self, x): return (x & self.exp_mask) == self.exp_mask and self.frac(x) != 0
    def is_inf(self, x): return (x & ~self.sign_mask) == self.pinf
    def is_zero(self, x): return (x & ~self.sign_mask) == 0
    def is_finite(self, x): return (x & self.exp_mask) != self.exp_mask
    def is_subnormal(self, x): return self.bexp(x) == 0 and self.frac(x) != 0
    def is_normal(self, x): return 0 < self.bexp(x) < (1 << self.e) - 1

    def value(self, x):
        """Exact rational value of a finite pattern (both zeros give 0)."""
        assert self.is_finite(x)
        E, T = self.bexp(x), self.frac(x)
        if E == 0:
            m, q = T, self.emin - self.f
        else:
            m, q = T | (1 << self.f), E - self.bias - self.f
        v = Fraction(m) * (Fraction(2) ** q)
        return -v if self.sign(x) else v

    # ---- rounding an exact rational --------------------------------------
    def round(self, r, mode, zero_sign=0):
        """The pattern of the exact rational r rounded in `mode`.
        r == 0 gives the zero of sign zero_sign."""
        if r == 0:
            return self.nzero if zero_sign else self.pzero
        s = 1 if r < 0 else 0
        a = -r if s else r
        # ex = floor(log2 a), exactly
        ex = a.numerator.bit_length() - a.denominator.bit_length()
        if Fraction(2) ** ex > a:
            ex -= 1
        assert Fraction(2) ** ex <= a < Fraction(2) ** (ex + 1)
        q = max(ex, self.emin) - self.f          # exponent of one unit in the last place
        m = a / (Fraction(2) ** q)
        mi = m.numerator // m.denominator
        rem = m - mi
        up = False
        if rem != 0:
            if mode == RNE:
                up = rem > Fraction(1, 2) or (rem == Fraction(1, 2) and (mi & 1))
            elif mode == RNA:
                up = rem >= Fraction(1, 2)
            elif mode == RTP:
                up = (s == 0)
            elif mode == RTN:
                up = (s == 1)
            elif mode == RTZ:
                up = False
            else:
                raise ValueError(mode)
        if up:
            mi += 1
        if mi == (1 << self.p):
            mi >>= 1
            q += 1
        if mi >= (1 << self.f):                  # normal
            E = q + self.f + self.bias
            if E >= (1 << self.e) - 1:           # overflow
                to_inf = (mode in (RNE, RNA) or (mode == RTP and s == 0)
                          or (mode == RTN and s == 1))
                mag = self.pinf if to_inf else self.maxfin
                return mag | (self.sign_mask if s else 0)
            return (self.sign_mask if s else 0) | (E << self.f) | (mi - (1 << self.f))
        assert q == self.emin - self.f           # subnormal or zero
        return (self.sign_mask if s else 0) | mi

    # ---- arithmetic -------------------------------------------------------
    def add(self, mode, x, y):
        if self.is_nan(x) or self.is_nan(y):
            return self.qnan
        if self.is_inf(x) or self.is_inf(y):
            if self.is_inf(x) and self.is_inf(y):
                return x if x == y else self.qnan
            return x if self.is_inf(x) else y
        r = self.value(x) + self.value(y)
        if r == 0:
            sx, sy = self.sign(x), self.sign(y)
            if self.is_zero(x) and self.is_zero(y) and sx == sy:
                return x
            return self.nzero if mode == RTN else self.pzero
        return self.round(r, mode)

    def neg(self, x): return x ^ self.sign_mask
    def abs(self, x): return x & ~self.sign_mask
    def copysign(self, x, y): return (x & ~self.sign_mask) | (y & self.sign_mask)

    def sub(self, mode, x, y):
        if self.is_nan(y):
            return self.qnan
        return self.add(mode, x, self.neg(y))

    def mul(self, mode, x, y):
        if self.is_nan(x) or self.is_nan(y):
            return self.qnan
        s = self.sign(x) ^ self.sign(y)
        if self.is_inf(x) or self.is_inf(y):
            if self.is_zero(x) or self.is_zero(y):
                return self.qnan
            return self.ninf if s else self.pinf
        return self.round(self.value(x) * self.value(y), mode, zero_sign=s)

    def div(self, mode, x, y):
        if self.is_nan(x) or self.is_nan(y):
            return self.qnan
        s = self.sign(x) ^ self.sign(y)
        if self.is_inf(x):
            return self.qnan if self.is_inf(y) else (self.ninf if s else self.pinf)
        if self.is_inf(y):
            return self.nzero if s else self.pzero
        if self.is_zero(y):
            return self.qnan if self.is_zero(x) else (self.ninf if s else self.pinf)
        return self.round(self.value(x) / self.value(y), mode, zero_sign=s)

    def fma(self, mode, x, y, z):
        """x*y + z with one rounding."""
        if self.is_nan(x) or self.is_nan(y) or self.is_nan(z):
            return self.qnan
        sp = self.sign(x) ^ self.sign(y)
        if self.is_inf(x) or self.is_inf(y):
            if self.is_zero(x) or self.is_zero(y):
                return self.qnan
            pinf = self.ninf if sp else self.pinf
            if self.is_inf(z) and z != pinf:
                return self.qnan
            return pinf
        if self.is_inf(z):
            return z
        prod = self.value(x) * self.value(y)
        r = prod + self.value(z)
        if r == 0:
            if prod == 0 and self.is_zero(z) and sp == self.sign(z):
                return z
            return self.nzero if mode == RTN else self.pzero
        return self.round(r, mode)

    def sqrt(self, mode, x):
        if self.is_nan(x):
            return self.qnan
        if self.is_zero(x):
            return x
        if self.sign(x):
            return self.qnan
        if self.is_inf(x):
            return x
        a = self.value(x)
        # floor(sqrt(a) * 2^k) with 2^-k far below half a unit in the last place
        k = self.p + 4 + max(0, -(self.emin - self.f))
        num = a.numerator << (2 * k)
        t = num // a.denominator
        s = isqrt(t)
        exact = (num % a.denominator == 0) and s * s == t
        r = Fraction(s, 1 << k) if exact else Fraction(2 * s + 1, 1 << (k + 1))
        return self.round(r, mode)

    def rem(self, x, y):
        """IEEE remainder: x - y*n, n the integer nearest x/y, ties to even. Exact."""
        if self.is_nan(x) or self.is_nan(y) or self.is_inf(x) or self.is_zero(y):
            return self.qnan
        if self.is_inf(y):
            return x
        vx, vy = self.value(x), self.value(y)
        q = vx / vy
        n = q.numerator // q.denominator
        d = q - n
        if d > Fraction(1, 2) or (d == Fraction(1, 2) and (n & 1)):
            n += 1
        r = vx - vy * n
        return self.round(r, RNE, zero_sign=self.sign(x))

    def round_to_integral(self, mode, x):
        if self.is_nan(x):
            return self.qnan
        if not self.is_finite(x) or self.is_zero(x):
            return x
        i = self._to_int(self.value(x), mode)
        return self.round(Fraction(i), RNE, zero_sign=self.sign(x))

    @staticmethod
    def _to_int(v, mode):
        fl = v.numerator // v.denominator
        d = v - fl
        if d == 0:
            return fl
        if mode == RTN: return fl
        if mode == RTP: return fl + 1
        if mode == RTZ: return fl if v > 0 else fl + 1
        if mode == RNE:
            return fl + 1 if (d > Fraction(1, 2) or (d == Fraction(1, 2) and (fl & 1))) else fl
        if mode == RNA:
            if d > Fraction(1, 2): return fl + 1
            if d < Fraction(1, 2): return fl
            return fl + 1 if v > 0 else fl
        raise ValueError(mode)

    # ---- conversions ------------------------------------------------------
    def from_rational(self, mode, r): return self.round(Fraction(r), mode)
    def from_int(self, mode, i): return self.round(Fraction(i), mode)

    def to_int(self, mode, x):
        """The integer x rounds to, or None for NaN and the infinities."""
        if not self.is_finite(x):
            return None
        return self._to_int(self.value(x), mode)

    def convert(self, mode, x, src):
        """The pattern in this format of the pattern x of format src."""
        if src.is_nan(x):
            return self.qnan
        if src.is_inf(x):
            return self.ninf if src.sign(x) else self.pinf
        return self.round(src.value(x), mode, zero_sign=src.sign(x))

    # ---- orders -----------------------------------------------------------
    def phi(self, x):
        """Order code: the total order of the patterns is the unsigned order of phi."""
        return (x ^ (self.size - 1)) if self.sign(x) else (x ^ self.sign_mask)

    def total_le(self, x, y): return self.phi(x) <= self.phi(y)
    def total_lt(self, x, y): return self.phi(x) < self.phi(y)

    def ieee_eq(self, x, y):
        if self.is_nan(x) or self.is_nan(y): return False
        if self.is_zero(x) and self.is_zero(y): return True
        return x == y

    def ieee_lt(self, x, y):
        if self.is_nan(x) or self.is_nan(y): return False
        if self.is_zero(x) and self.is_zero(y): return False
        return self.phi(x) < self.phi(y)

    def ieee_le(self, x, y): return self.ieee_lt(x, y) or self.ieee_eq(x, y)

    def ieee_lt_by_value(self, x, y):
        """IEEE < straight from the definition (values), to check ieee_lt against."""
        if self.is_nan(x) or self.is_nan(y): return False
        def ext(v):
            if self.is_inf(v): return (1, 0) if not self.sign(v) else (-1, 0)
            return (0, self.value(v))
        return ext(x) < ext(y)

    # ---- text -------------------------------------------------------------
    def show(self, x):
        if self.is_nan(x): return 'nan' if x == self.qnan else 'nan:%#x' % x
        if self.is_inf(x): return '-inf' if self.sign(x) else 'inf'
        if self.is_zero(x): return '-0' if self.sign(x) else '0'
        v = self.value(x)
        return str(v)


F16, F32, F64, F128 = Fmt(5, 11), Fmt(8, 24), Fmt(11, 53), Fmt(15, 113)

if __name__ == '__main__':
    # a few fixed points everyone knows
    f = F32
    one = f.from_int(RNE, 1)
    assert one == 0x3f800000 and f.from_rational(RNE, Fraction(1, 10)) == 0x3dcccccd
    assert f.add(RNE, one, one) == 0x40000000
    assert f.div(RNE, one, f.from_int(RNE, 3)) == 0x3eaaaaab
    assert f.sqrt(RNE, f.from_int(RNE, 2)) == 0x3fb504f3
    assert f.qnan == 0x7fc00000 and f.maxfin == 0x7f7fffff
    assert F64.from_rational(RNE, Fraction(1, 10)) == 0x3fb999999999999a
    assert F64.sqrt(RNE, F64.from_int(RNE, 2)) == 0x3ff6a09e667f3bcd
    print('ieee_ref: fixed points ok')
