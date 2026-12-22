// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file float_words.h
 * @brief The words of float_core.h as numbers: the operations on constants.
 *
 * A word is a natural number below 2^n, any n, in 32-bit limbs. No floating
 * point of the machine is used, so a value is the same on every one. Speed is
 * not the aim: a product is schoolbook, a quotient is found bit by bit.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__FLOAT__FLOAT_WORDS_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__FLOAT__FLOAT_WORDS_H__

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace idni::tau_lang::float_core {

/// Numbers as the words of float_core.h.
struct numbers {
	using num = std::size_t;
	using bit = bool;

	/// The number whose binary digits are the @p n bits of limb.
	struct word {
		num n = 0;
		std::vector<std::uint32_t> limb; ///< least significant first

		explicit word(num bits = 0) : n(bits), limb((bits + 31) / 32, 0) {}
		bool operator==(const word&) const = default;
		bool get(num i) const { return (limb[i / 32] >> (i % 32)) & 1; }
		void set(num i) { limb[i / 32] |= std::uint32_t{ 1 } << (i % 32); }
		/// Clears the bits at n and past it.
		word& cut() {
			if (n % 32) limb.back() &= (std::uint32_t{ 1 } << (n % 32)) - 1;
			return *this;
		}
	};

	/// The word of the binary digits @p digits, the most significant first.
	static word of_digits(std::string_view digits) {
		word r(digits.size());
		for (num i = 0; i < r.n; ++i)
			if (digits[r.n - 1 - i] == '1') r.set(i);
		return r;
	}
	/// The binary digits of @p a, the most significant first.
	static std::string digits(const word& a) {
		std::string s(a.n, '0');
		for (num i = 0; i < a.n; ++i) if (a.get(i)) s[a.n - 1 - i] = '1';
		return s;
	}

	static num width(const word& a) { return a.n; }
	static word number(num n, std::uint64_t k) {
		word r(n);
		if (r.limb.size() > 0) r.limb[0] = static_cast<std::uint32_t>(k);
		if (r.limb.size() > 1) r.limb[1]
			= static_cast<std::uint32_t>(k >> 32);
		return n ? r.cut() : r;
	}
	static word power(num n, num i) {
		word r(n);
		if (i < n) r.set(i);
		return r;
	}

	static word add(const word& a, const word& b) {
		assert(a.n == b.n);
		word r(a.n);
		std::uint64_t c = 0;
		for (num i = 0; i < r.limb.size(); ++i) {
			c += std::uint64_t{ a.limb[i] } + b.limb[i];
			r.limb[i] = static_cast<std::uint32_t>(c), c >>= 32;
		}
		return r.cut();
	}
	static word sub(const word& a, const word& b) {
		assert(a.n == b.n);
		word r(a.n);
		std::uint64_t borrow = 0;
		for (num i = 0; i < r.limb.size(); ++i) {
			const std::uint64_t d = std::uint64_t{ a.limb[i] }
				- b.limb[i] - borrow;
			r.limb[i] = static_cast<std::uint32_t>(d);
			borrow = (d >> 32) & 1;
		}
		return r.cut();
	}
	static word mul(const word& a, const word& b) {
		assert(a.n == b.n);
		word r(a.n);
		const num m = r.limb.size();
		for (num i = 0; i < m; ++i) {
			std::uint64_t c = 0;
			for (num j = 0; i + j < m; ++j) {
				c += std::uint64_t{ a.limb[i] } * b.limb[j]
					+ r.limb[i + j];
				r.limb[i + j] = static_cast<std::uint32_t>(c), c >>= 32;
			}
		}
		return r.cut();
	}
	static word udiv(const word& a, const word& b) { return divide(a, b).q; }
	static word urem(const word& a, const word& b) { return divide(a, b).r; }

	static word band(word a, const word& b) {
		for (num i = 0; i < a.limb.size(); ++i) a.limb[i] &= b.limb[i];
		return a;
	}
	static word bor(word a, const word& b) {
		for (num i = 0; i < a.limb.size(); ++i) a.limb[i] |= b.limb[i];
		return a;
	}
	static word bxor(word a, const word& b) {
		for (num i = 0; i < a.limb.size(); ++i) a.limb[i] ^= b.limb[i];
		return a;
	}
	static word bnot(word a) {
		for (auto& l : a.limb) l = ~l;
		return a.n ? a.cut() : a;
	}
	static word shl(const word& a, const word& k) {
		word r(a.n);
		const num by = amount(k, a.n);
		for (num i = by; i < a.n; ++i) if (a.get(i - by)) r.set(i);
		return r;
	}
	static word lshr(const word& a, const word& k) {
		word r(a.n);
		const num by = amount(k, a.n);
		for (num i = by; i < a.n; ++i) if (a.get(i)) r.set(i - by);
		return r;
	}

	static bit ult(const word& a, const word& b) {
		assert(a.n == b.n);
		for (num i = a.limb.size(); i-- > 0; )
			if (a.limb[i] != b.limb[i]) return a.limb[i] < b.limb[i];
		return false;
	}
	static bit ule(const word& a, const word& b) { return !ult(b, a); }
	static bit eq(const word& a, const word& b) {
		assert(a.n == b.n);
		return a == b;
	}

	static word extract(const word& a, num hi, num lo) {
		assert(lo <= hi && hi < a.n);
		word r(hi - lo + 1);
		for (num i = 0; i < r.n; ++i) if (a.get(lo + i)) r.set(i);
		return r;
	}
	static word concat(const word& high, const word& low) {
		word r(high.n + low.n);
		for (num i = 0; i < low.n; ++i) if (low.get(i)) r.set(i);
		for (num i = 0; i < high.n; ++i) if (high.get(i)) r.set(low.n + i);
		return r;
	}
	static word zext(const word& a, num n) {
		assert(n >= a.n);
		word r(n);
		std::copy(a.limb.begin(), a.limb.end(), r.limb.begin());
		return r;
	}

	static bit both(bit x, bit y) { return x && y; }
	static bit either(bit x, bit y) { return x || y; }
	static bit differ(bit x, bit y) { return x != y; }
	static bit no(bit x) { return !x; }
	static bit truth(bool b) { return b; }
	static word pick(bit c, const word& a, const word& b) {
		assert(a.n == b.n);
		return c ? a : b;
	}
	static bit pick(bit c, bit a, bit b) { return c ? a : b; }

private:
	/// The value of @p k, or @p n when it is that or more.
	static num amount(const word& k, num n) {
		num v = 0;
		for (num i = k.n; i-- > 0; ) {
			v = 2 * v + (k.get(i) ? 1 : 0);
			if (v >= n) return n;
		}
		return v;
	}
	struct division { word q, r; };
	static division divide(const word& a, const word& b) {
		assert(a.n == b.n);
		// one bit more, for the remainder before it is reduced
		const word d = zext(b, a.n + 1);
		division v{ word(a.n), word(a.n + 1) };
		for (num i = a.n; i-- > 0; ) {
			std::uint32_t in = a.get(i) ? 1 : 0;
			for (auto& l : v.r.limb) {
				const std::uint32_t out = l >> 31;
				l = (l << 1) | in, in = out;
			}
			v.r.cut();
			if (!ult(v.r, d)) v.r = sub(v.r, d), v.q.set(i);
		}
		v.r = extract(v.r, a.n - 1, 0);
		return v;
	}
};

} // namespace idni::tau_lang::float_core

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__FLOAT__FLOAT_WORDS_H__
