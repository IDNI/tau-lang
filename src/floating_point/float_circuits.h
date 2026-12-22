// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file float_circuits.h
 * @brief The words of float_core.h as bits of a BDD table.
 *
 * An operation of the core over these words gives each bit of the result as a
 * Boolean function of the bits of the operands, so a set of values given by
 * its BDD is carried through a floating-point operation exactly.
 */

#ifndef __IDNI__TAU__FLOATING_POINT__FLOAT_CIRCUITS_H__
#define __IDNI__TAU__FLOATING_POINT__FLOAT_CIRCUITS_H__

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "backends/bdds/data_bdd.h"
#include "floating_point/float_calls.h"

namespace idni::tau_lang::float_core {

/// BDDs as the words of float_core.h: vectors of nodes, the lowest bit first.
struct circuit_words {
	using num = std::size_t;
	using bit = data_bdd::id;
	using word = bit_circuits::bits;

	/// The table the operations build in while this object lives, and the most
	/// nodes it may hold: past them every further result is meaningless, and
	/// gave_up() holds.
	struct scope {
		scope(data_bdd& bdd, num cap) : outer(now), table(bdd), most(cap) {
			now = this; }
		~scope() { now = outer; }
		scope(const scope&) = delete;
		scope& operator=(const scope&) = delete;

		bool gave_up() {
			return stopped = stopped || table.full || table.size() > most; }
	private:
		friend struct circuit_words;
		scope* outer;
		data_bdd& table;
		num most;
		bool stopped = false;
	};

	static num width(const word& a) { return a.size(); }
	static word number(num n, std::uint64_t k) {
		word r(n, data_bdd::F);
		for (num i = 0; i < n && i < 64; ++i)
			if (k >> i & 1) r[i] = data_bdd::T;
		return r;
	}
	static word power(num n, num i) {
		word r(n, data_bdd::F);
		if (i < n) r[i] = data_bdd::T;
		return r;
	}

	static word add(const word& a, const word& b) {
		return now->gave_up() ? a : bit_circuits::add(bdd(), a, b); }
	static word sub(const word& a, const word& b) {
		return now->gave_up() ? a : bit_circuits::sub(bdd(), a, b); }
	static word mul(const word& a, const word& b) {
		word r = a;
		if (!now->gave_up() && !bit_circuits::mul(bdd(), a, b, now->most, r))
			now->stopped = true;
		return r;
	}
	static word udiv(const word& a, const word& b) {
		return divided(a, b, true); }
	static word urem(const word& a, const word& b) {
		return divided(a, b, false); }

	static word band(const word& a, const word& b) {
		return each(a, b, [](bit x, bit y) { return bdd().conj(x, y); }); }
	static word bor(const word& a, const word& b) {
		return each(a, b, [](bit x, bit y) { return bdd().disj(x, y); }); }
	static word bxor(const word& a, const word& b) {
		return each(a, b, [](bit x, bit y) { return bdd().exor(x, y); }); }
	static word bnot(const word& a) {
		word r(a.size());
		for (num i = 0; i < a.size(); ++i) r[i] = bdd().neg(a[i]);
		return r;
	}
	static word shl(const word& a, const word& k) {
		return now->gave_up() ? a : bit_circuits::shifted(bdd(), a, k, true); }
	static word lshr(const word& a, const word& k) {
		return now->gave_up() ? a : bit_circuits::shifted(bdd(), a, k, false);
	}

	static bit ult(const word& a, const word& b) {
		return bit_circuits::less(bdd(), a, b); }
	static bit ule(const word& a, const word& b) {
		return bdd().neg(bit_circuits::less(bdd(), b, a)); }
	static bit eq(const word& a, const word& b) {
		return bit_circuits::same(bdd(), a, b); }

	static word extract(const word& a, num hi, num lo) {
		return word(at(a, lo), at(a, hi + 1)); }
	static word concat(const word& high, const word& low) {
		word r = low;
		r.insert(r.end(), high.begin(), high.end());
		return r;
	}
	static word zext(const word& a, num n) {
		word r = a;
		r.resize(n, data_bdd::F);
		return r;
	}

	static bit both(bit x, bit y) { return bdd().conj(x, y); }
	static bit either(bit x, bit y) { return bdd().disj(x, y); }
	static bit differ(bit x, bit y) { return bdd().exor(x, y); }
	static bit no(bit x) { return bdd().neg(x); }
	static bit truth(bool b) { return b ? data_bdd::T : data_bdd::F; }
	/// @p a where @p c holds, else @p b: two words or two bits.
	static word pick(bit c, const word& a, const word& b) {
		return now->gave_up() ? a : bit_circuits::select(bdd(), c, a, b); }
	static bit pick(bit c, bit a, bit b) { return bdd().ite(c, a, b); }

private:
	static inline thread_local scope* now = nullptr;

	static data_bdd& bdd() { return now->table; }
	static word::const_iterator at(const word& a, num i) {
		return a.begin() + static_cast<std::ptrdiff_t>(i); }
	template <typename F>
	static word each(const word& a, const word& b, F f) {
		word r(a.size());
		for (num i = 0; i < a.size(); ++i) r[i] = f(a[i], b[i]);
		return r;
	}
	static word divided(const word& a, const word& b, bool quotient) {
		word q = a, r = a;
		if (!now->gave_up() && !bit_circuits::divide(bdd(), a, b, now->most,
			q, r)) now->stopped = true;
		return quotient ? q : r;
	}
};

/**
 * @brief The bits of the value of the typed call @p c, a term and no test, of
 * operands whose bits are @p x, built in @p bdd.
 * @return nullopt when the table holds more than @p cap nodes on the way, or
 * is full: a sum or a product of two variables may take a number of nodes
 * exponential in the precision.
 */
inline std::optional<bit_circuits::bits> circuit(data_bdd& bdd, const call& c,
	const std::vector<bit_circuits::bits>& x, std::size_t cap)
{
	circuit_words::scope s(bdd, cap);
	auto r = evaluate<circuit_words>(c, x);
	if (s.gave_up()) return std::nullopt;
	return r;
}

} // namespace idni::tau_lang::float_core

#endif // __IDNI__TAU__FLOATING_POINT__FLOAT_CIRCUITS_H__
