// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_rules.h
 * @brief The loop over the rules that take a block of quantifiers away, one for
 * functions (so_eliminate.h) and for operators (so_operators.h).
 *
 * Each of the two has a table of its rules, in the order in which they are
 * tried. A rule stands in one row of it, and the loop knows none of them.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_RULES_H__
#define __IDNI__TAU__SECOND_ORDER__SO_RULES_H__

#include "so_ops.h"

namespace idni::tau_lang::second_order {

/// `ex M ex F phi`: F is to be taken away, the elements M are carried along.
struct quantified {
	vidset F;
	fid phi;
	vidset M{};
	size_t opens = 0; ///< variables opened so far
	size_t round = 0; ///< how often the table was begun again
	bool early = false; ///< decision attempted before the full prefix plan
};

/// What follows when a rule has seen a block.
enum class after {
	next,   ///< the next rule, on what this one left
	again,  ///< the first rule: something of F may be left
	done,   ///< the end, phi is the result
	refused ///< the end, the quantifier stays
};

template <typename E>
struct rule {
	const char* name;
	after (E::*apply)(quantified&);
	bool E::options::* on = nullptr; ///< its switch
	bool (*when)(E&, const quantified&) = nullptr;
};

/// @p b without its quantifiers, by the rules of @p e, or nullopt when one refuses.
template <typename E>
std::optional<fid> by_rules(E& e, quantified b) {
	auto round = [&] {
		for (const rule<E>& r : E::rules()) {
			if ((r.on && !(e.o.*r.on)) || (r.when && !r.when(e, b))) continue;
			if (const after a = (e.*r.apply)(b); a != after::next) return a;
		}
		return after::refused;
	};
	after a = round();
	for (; a == after::again; a = round()) ++b.round;
	return a == after::done ? std::optional<fid>(b.phi) : std::nullopt;
}

/// `ex` goes over `||`, and over `&&` between members that share nothing of the block.
template <typename E>
after by_parts(E& e, quantified& b) {
	const fnode& n = e.g.f(b.phi);
	std::vector<std::vector<fid>> parts;
	if (n.k == fk::disj) for (fid c : n.ch) parts.push_back({ c });
	if (n.k == fk::conj) {
		vidset all = b.F;
		all.insert(b.M.begin(), b.M.end());
		parts = e.op.grouped(n.ch, all);
	}
	if (parts.size() < 2) return after::next;
	std::vector<fid> out;
	for (auto& p : parts) {
		const auto r = by_rules(e, { b.F, e.g.conj(std::move(p)), b.M, b.opens });
		if (!r) return after::refused;
		out.push_back(*r);
	}
	b.phi = e.g.junction(n.k, std::move(out));
	return after::done;
}

} // namespace idni::tau_lang::second_order

#endif
