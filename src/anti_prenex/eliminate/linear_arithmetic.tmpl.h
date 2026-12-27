// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file linear_arithmetic.tmpl.h
 * @brief Template implementations for linear_arithmetic.h. Included by
 * linear_arithmetic.h, which says what each operator means; the comments
 * here say how it is built.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__LINEAR_ARITHMETIC_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__LINEAR_ARITHMETIC_TMPL_H__
#include "linear_arithmetic.h"

#include <algorithm>
#include <utility>

namespace idni::tau_lang::anti_prenexing {

template <typename B>
linear_arithmetic<B>::linear_arithmetic(B zero, B one)
	: zero(std::move(zero)), one(std::move(one)) {}

// --- folding bit operations -----------------------------------------------------

template <typename B>
bool linear_arithmetic<B>::bit(const bits& c, size_t i) {
	return i < c.size() && c[i];
}

template <typename B>
bool linear_arithmetic<B>::is_constant(const B& b) {
	return b == true || b == false;
}

template <typename B>
B linear_arithmetic<B>::conj(const B& a, const B& b) const {
	if (a == false || b == false) return zero;
	if (a == true) return b;
	if (b == true) return a;
	return a & b;
}

template <typename B>
B linear_arithmetic<B>::disj(const B& a, const B& b) const {
	if (a == true || b == true) return one;
	if (a == false) return b;
	if (b == false) return a;
	return a | b;
}

template <typename B>
B linear_arithmetic<B>::sum(const B& a, const B& b) const {
	if (a == false) return b;
	if (b == false) return a;
	if (a == true) return neg(b);
	if (b == true) return neg(a);
	return a ^ b;
}

template <typename B>
B linear_arithmetic<B>::neg(const B& a) const {
	if (a == true) return zero;
	if (a == false) return one;
	return ~a;
}

template <typename B>
B linear_arithmetic<B>::maj(const B& a, const B& b, const B& c,
	const B& a_sum_b) const
{
	if (c == false) return conj(a, b);
	if (c == true) return disj(a, b);
	if (a == false) return conj(b, c);
	if (a == true) return disj(b, c);
	if (b == false) return conj(a, c);
	if (b == true) return disj(a, c);
	return disj(conj(a, b), conj(c, a_sum_b));
}

// `¬s` is built only where no constant decides the borrow without it.
template <typename B>
B linear_arithmetic<B>::borrow(const B& s, const B& t, const B& b) const {
	if (s == true) return conj(t, b);
	if (s == false) return disj(t, b);
	if (b == false) return t == false ? zero : conj(neg(s), t);
	if (b == true) return t == true ? one : disj(neg(s), t);
	if (t == false) return conj(neg(s), b);
	if (t == true) return disj(neg(s), b);
	// `¬s ⊕ t = ¬(s ⊕ t)`.
	return disj(conj(neg(s), t), conj(b, neg(sum(s, t))));
}

template <typename B>
B linear_arithmetic<B>::mux(const B& c, const B& a, const B& b) const {
	if (c == true) return a;
	if (c == false) return b;
	if (a == false) return conj(neg(c), b);
	if (a == true) return disj(c, b);
	if (b == false) return conj(c, a);
	if (b == true) return disj(neg(c), a);
	return sum(b, conj(c, sum(a, b)));
}

// --- constants ------------------------------------------------------------------

template <typename B>
auto linear_arithmetic<B>::constant(const bits& c) const -> word {
	word w;
	w.reserve(c.size());
	for (bool b : c) w.push_back(b ? one : zero);
	return w;
}

template <typename B>
auto linear_arithmetic<B>::constant_of(const word& x) -> std::optional<bits> {
	bits c;
	c.reserve(x.size());
	for (const B& b : x) {
		if (!is_constant(b)) return std::nullopt;
		c.push_back(b == true);
	}
	return c;
}

template <typename B>
size_t linear_arithmetic<B>::count(const bits& k, size_t n) {
	// `v < n` before each step, so `2v + 1` cannot overflow.
	size_t v = 0;
	for (size_t i = k.size(); i-- > 0;)
		if ((v = 2 * v + k[i]) >= n) return n;
	return v;
}

// --- sums, differences, comparisons ---------------------------------------------

template <typename B>
auto linear_arithmetic<B>::add(const word& s, const word& t) const -> word {
	DBG(assert(s.size() == t.size());)
	const size_t n = s.size();
	word r;
	r.reserve(n);
	B c = zero;
	for (size_t i = 0; i < n; ++i) {
		const B x = sum(s[i], t[i]);
		r.push_back(sum(x, c));
		// The top bit's carry is dropped: arithmetic is mod 2^n.
		if (i + 1 < n) c = maj(s[i], t[i], c, x);
	}
	return r;
}

template <typename B>
auto linear_arithmetic<B>::borrows(const word& s, const word& t,
	size_t count) const -> word
{
	DBG(assert(s.size() == t.size() && count <= s.size() + 1);)
	word b;
	b.reserve(count);
	b.push_back(zero);
	for (size_t i = 0; i + 1 < count; ++i)
		b.push_back(borrow(s[i], t[i], b[i]));
	return b;
}

template <typename B>
auto linear_arithmetic<B>::difference(const word& s, const word& t,
	const word& b) const -> word
{
	DBG(assert(s.size() == t.size() && b.size() >= s.size());)
	word r;
	r.reserve(s.size());
	for (size_t i = 0; i < s.size(); ++i)
		r.push_back(sum(sum(s[i], t[i]), b[i]));
	return r;
}

template <typename B>
std::optional<bool> linear_arithmetic<B>::decided_less(const word& s,
	const word& t)
{
	DBG(assert(s.size() == t.size());)
	for (size_t i = s.size(); i-- > 0;) {
		if (!is_constant(s[i]) || !is_constant(t[i]))
			return std::nullopt;
		if ((s[i] == true) != (t[i] == true)) return t[i] == true;
	}
	return false;
}

// Bit n−1 is the bottom of the sweep's order, so each step puts bit k's few
// nodes above the accumulators; a chain from bit 0 up would rebuild every
// node above bit k at each step.
template <typename B>
B linear_arithmetic<B>::less(const word& s, const word& t) const {
	DBG(assert(s.size() == t.size());)
	// Past bit k: `lt` is `s < t` on bits n−1 … k, `eq` is `s = t` there.
	B lt = zero, eq = one;
	for (size_t k = s.size(); k-- > 0 && !(eq == false);) {
		lt = disj(lt, conj(eq, conj(neg(s[k]), t[k])));
		if (k > 0) eq = conj(eq, neg(sum(s[k], t[k])));
	}
	return lt;
}

template <typename B>
auto linear_arithmetic<B>::select(const B& c, const word& s,
	const word& t) const -> word
{
	DBG(assert(s.size() == t.size());)
	if (c == true) return s;
	if (c == false) return t;
	word r;
	r.reserve(s.size());
	for (size_t i = 0; i < s.size(); ++i) r.push_back(mux(c, s[i], t[i]));
	return r;
}

// --- shifts, products, quotients, casts -----------------------------------------

template <typename B>
auto linear_arithmetic<B>::shift_left(const word& t, size_t k) const -> word {
	word r(t.size(), zero);
	for (size_t i = k; i < t.size(); ++i) r[i] = t[i - k];
	return r;
}

template <typename B>
auto linear_arithmetic<B>::shift_right(const word& t, size_t k) const -> word
{
	word r(t.size(), zero);
	for (size_t i = 0; k < t.size() && i < t.size() - k; ++i)
		r[i] = t[i + k];
	return r;
}

template <typename B>
auto linear_arithmetic<B>::multiply(const word& t, const bits& c) const
	-> word
{
	const size_t n = t.size();
	// The digits of `c` mod `2^n` in non-adjacent form, as `(position,
	// negative)`: at most `⌈(n+1)/2⌉` adders, `x·15 = (x≪4) ⊟ x`.
	std::vector<std::pair<size_t, bool>> digits;
	bool carry = false;
	for (size_t i = 0; i < n; ++i) {
		const unsigned x = unsigned(bit(c, i)) + unsigned(carry);
		if (x != 1) {
			carry = x == 2;
			continue;
		}
		// `2^(n−1) ≡ −2^(n−1)`, so the top digit is taken positive.
		const bool negative = i + 1 < n && bit(c, i + 1);
		digits.emplace_back(i, negative);
		carry = negative;
	}
	// A positive digit seeds the sum as a shift, which costs no operation.
	const auto seed = std::ranges::find(digits, false,
		&std::pair<size_t, bool>::second);
	word r = seed == digits.end() ? word(n, zero)
		: shift_left(t, seed->first);
	for (auto it = digits.begin(); it != digits.end(); ++it) {
		if (it == seed) continue;
		const word x = shift_left(t, it->first);
		r = it->second ? difference(r, x, borrows(r, x, n)) : add(r, x);
	}
	return r;
}

// Restoring long division from the top bit down: a partial remainder
// `(t ≫ j) mod c` is read from bit 0 up by `c` states, which bounds every
// intermediate BDD; `(t ⊟ r)·c⁻¹ mod 2^n` would multiply by a dense constant.
template <typename B>
auto linear_arithmetic<B>::divide(const word& t, const bits& c) const
	-> division
{
	DBG(assert(std::ranges::find(c, true) != c.end());)
	const size_t n = t.size();
	// `c = 2^a·d` with `d` odd: `⌊t / c⌋ = ⌊(t ≫ a) / d⌋`, and the low `a`
	// bits of `t` pass to the remainder.
	size_t a = 0;
	while (!bit(c, a)) ++a;
	division r{ word(n, zero), word(n, zero) };
	if (a >= n) {
		r.remainder = t;
		return r;
	}
	for (size_t i = 0; i < a; ++i) r.remainder[i] = t[i];
	const word u = shift_right(t, a);
	bits d(c.begin() + static_cast<std::ptrdiff_t>(a), c.end());
	while (!d.back()) d.pop_back();
	const size_t w = d.size();
	if (w == 1) {
		r.quotient = u;
		return r;
	}
	// The partial remainder `R < d` takes `w` bits, `2R + u_j` one more.
	d.push_back(false);
	const word D = constant(d);
	word R(w, zero);
	for (size_t j = n - a; j-- > 0;) {
		word R1;
		R1.reserve(w + 1);
		R1.push_back(u[j]);
		R1.insert(R1.end(), R.begin(), R.end());
		const std::optional<bool> below = decided_less(R1, D);
		if (below == true) {
			R1.pop_back();
			R = std::move(R1);
			continue;
		}
		// One chain gives both `R1 ⊟ d` and, as its last borrow,
		// `R1 < d`; a decided `R1 ≥ d` needs the difference's alone.
		const bool at_least = below.has_value();
		const word b = borrows(R1, D, at_least ? w : w + 2);
		const B ge = at_least ? one : neg(b[w + 1]);
		r.quotient[j] = ge;
		// `ge ? R1 ⊟ d : R1`, as `R1_i ⊕ ge·(d_i ⊕ b_i)`.
		for (size_t i = 0; i < w; ++i)
			R[i] = sum(R1[i], conj(ge, d[i] ? neg(b[i]) : b[i]));
	}
	for (size_t i = 0; i < w && a + i < n; ++i) r.remainder[a + i] = R[i];
	return r;
}

template <typename B>
auto linear_arithmetic<B>::cast(const word& t, size_t n) const -> word {
	word r(n, zero);
	std::copy_n(t.begin(), std::min(n, t.size()), r.begin());
	return r;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__LINEAR_ARITHMETIC_TMPL_H__
