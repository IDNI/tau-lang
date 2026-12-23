// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// boolean_expr.h - An equal Boolean expression that holds fewer atoms

#ifndef __IDNI__TAU__BACKENDS__BDDS__BOOLEAN_EXPR_H__
#define __IDNI__TAU__BACKENDS__BDDS__BOOLEAN_EXPR_H__

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "backends/bdds/data_bdd.h"

namespace idni::tau_lang {

// A Boolean expression over atoms named by their number.
struct boolean_expr {
	enum class kind : uint8_t { zero, one, atom, negation, conjunction,
		disjunction };
	kind op = kind::zero;
	uint32_t atom = 0;              // the number of a kind::atom
	std::vector<boolean_expr> args; // the operands: one or two

	static boolean_expr constant(bool one) {
		return { one ? kind::one : kind::zero, 0, {} };
	}
	static boolean_expr literal(uint32_t atom, bool positive) {
		boolean_expr a{ kind::atom, atom, {} };
		return positive ? a : complement(std::move(a));
	}
	static boolean_expr complement(boolean_expr a) {
		return { kind::negation, 0, { std::move(a) } };
	}
	static boolean_expr meet(boolean_expr a, boolean_expr b) {
		return { kind::conjunction, 0, { std::move(a), std::move(b) } };
	}
	static boolean_expr join(boolean_expr a, boolean_expr b) {
		return { kind::disjunction, 0, { std::move(a), std::move(b) } };
	}
	// How many times an atom is written in it.
	size_t occurrences() const {
		if (op == kind::atom) return 1;
		size_t n = 0;
		for (const auto& a : args) n += a.occurrences();
		return n;
	}
};

// Finds, for an expression that writes some atom more than once, one that is
// equal by the laws of Boolean algebras and writes fewer. The caller builds
// the function of its expression in `bdd`, atom i as variable i, and asks
// shorter(). Equal as functions of the atoms means equal in every Boolean
// algebra, whatever the atoms stand for: nothing about them is decided.
//
// The answer depends on the function and on the numbers of the atoms only.
struct boolean_shortener {
	using id = data_bdd::id;
	// an atom and its polarity
	using literal = std::pair<uint32_t, bool>;
	using cube = std::vector<literal>;

	// The most clauses a cover may have. The bounds here cost no answer:
	// an expression past them is only not shortened.
	static constexpr size_t max_clauses = 4096;

	// A function with many atoms fills it, and is left as it is.
	data_bdd bdd{ size_t{1} << 16 };

	// An expression equal to @p f that writes fewer than @p occurrences
	// atoms, or nullopt when none was found.
	std::optional<boolean_expr> shorter(id f, size_t occurrences) {
		if (bdd.full || !occurrences) return std::nullopt;
		if (f == data_bdd::F || f == data_bdd::T)
			return boolean_expr::constant(f == data_bdd::T);
		std::optional<boolean_expr> best;
		size_t fewest = occurrences;
		for (bool negated : { false, true }) {
			const id g = negated ? bdd.neg(f) : f;
			// a cover of more clauses than atoms are written now
			// is no shorter once factored but in rare cases; a
			// function of very many clauses is left as it is
			clauses_left = std::min(occurrences, max_clauses);
			auto c = cover_between(g, g);
			if (bdd.full || !clauses_left) continue;
			boolean_expr e = factored(std::move(c.cubes));
			if (negated) e = boolean_expr::complement(std::move(e));
			if (const size_t n = e.occurrences(); n < fewest)
				fewest = n, best = std::move(e);
		}
		return best;
	}

private:
	struct cover {
		std::vector<cube> cubes;
		id f; // their disjunction
	};
	size_t clauses_left = 0;

	// An irredundant cover between @p lower and @p upper (Minato and
	// Morreale): no literal and no clause of it can be left out. Its
	// result has no meaning once `clauses_left` is 0 or the table full.
	cover cover_between(id lower, id upper) {
		if (lower == data_bdd::F) return { {}, data_bdd::F };
		if (!clauses_left || bdd.full) return { {}, data_bdd::F };
		if (upper == data_bdd::T) {
			--clauses_left;
			return { { cube{} }, data_bdd::T };
		}
		const auto l = bdd.nodes[lower], u = bdd.nodes[upper];
		const uint32_t v = std::min(l.var, u.var);
		const id l0 = l.var == v ? l.lo : lower,
			l1 = l.var == v ? l.hi : lower,
			u0 = u.var == v ? u.lo : upper,
			u1 = u.var == v ? u.hi : upper;
		cover zero = cover_between(bdd.conj(l0, bdd.neg(u1)), u0);
		cover one = cover_between(bdd.conj(l1, bdd.neg(u0)), u1);
		cover both = cover_between(
			bdd.disj(bdd.conj(l0, bdd.neg(zero.f)),
				bdd.conj(l1, bdd.neg(one.f))),
			bdd.conj(u0, u1));
		cover r;
		r.f = bdd.disj(bdd.ite(bdd.var(v), one.f, zero.f), both.f);
		auto add = [&r](std::vector<cube>& cubes, const literal* x) {
			for (auto& c : cubes) {
				if (x) c.insert(c.begin(), *x);
				r.cubes.push_back(std::move(c));
			}
		};
		const literal positive{ v, true }, negative{ v, false };
		add(one.cubes, &positive);
		add(zero.cubes, &negative);
		add(both.cubes, nullptr);
		return r;
	}

	// The disjunction of @p cubes with the literal most of them share
	// written once: `a & b | a & c` is `a & (b | c)`.
	static boolean_expr factored(std::vector<cube> cubes) {
		if (cubes.empty()) return boolean_expr::constant(false);
		std::vector<std::pair<literal, size_t>> counts;
		for (const auto& c : cubes) {
			if (c.empty()) return boolean_expr::constant(true);
			for (const auto& x : c) {
				auto it = std::ranges::find(counts, x,
					[](const auto& p) { return p.first; });
				if (it == counts.end()) counts.emplace_back(x, 1);
				else ++it->second;
			}
		}
		// the first of the most shared ones, in the order met
		const auto shared = *std::ranges::max_element(counts, {},
			[](const auto& p) { return p.second; });
		if (shared.second == 1 || cubes.size() == 1) {
			std::optional<boolean_expr> sum;
			for (const auto& c : cubes) {
				std::optional<boolean_expr> product;
				for (const auto& [atom, positive] : c) {
					auto x = boolean_expr::literal(atom, positive);
					product = product ? boolean_expr::meet(
						std::move(*product), std::move(x))
						: std::move(x);
				}
				sum = sum ? boolean_expr::join(std::move(*sum),
					std::move(*product)) : std::move(*product);
			}
			return std::move(*sum);
		}
		std::vector<cube> with, without;
		for (auto& c : cubes) {
			auto it = std::ranges::find(c, shared.first);
			if (it == c.end()) without.push_back(std::move(c));
			else {
				c.erase(it);
				with.push_back(std::move(c));
			}
		}
		boolean_expr e = boolean_expr::meet(boolean_expr::literal(
			shared.first.first, shared.first.second),
			factored(std::move(with)));
		if (without.empty()) return e;
		return boolean_expr::join(std::move(e),
			factored(std::move(without)));
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BACKENDS__BDDS__BOOLEAN_EXPR_H__
