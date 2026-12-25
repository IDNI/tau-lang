// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// normal_forms_helpers.tmpl.h - Basic NF utilities: comparison-atom
// normalization, NNF, BA-constant normalization, ONF.

#ifndef __IDNI__TAU__NORMAL_FORMS_HELPERS_TMPL_H__
#define __IDNI__TAU__NORMAL_FORMS_HELPERS_TMPL_H__

#include "overflow_mode.h"

namespace idni::tau_lang {

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "normal_forms"

// Rewrite every `!(a = b)` in @p fm to `a != b`.
template <NodeType node>
tref not_equal_to_unequal(tref fm) {
	using tau = tree<node>;
	LOG_TRACE << "not_equal_to_unequal/fm: " << LOG_FM(fm);
	auto not_eq_to_neq = [](tref n) {
		//!($X = 0) ::= $X != 0
		const auto& t = tau::get(n);
		if (t.is(tau::wff_neg))
			if (const auto& e = t[0][0]; e.is(tau::bf_eq))
				return tau::trim(
					tau::build_bf_neq(
						e.first(), e.second()));
		return n;
	};
	tref result = pre_order<node>(fm)
				.apply_unique(not_eq_to_neq, visit_wff<node>);
	LOG_TRACE << "not_equal_to_unequal/result: " << LOG_FM(result);
	return result;
}

// The order literal over @p atom, negated when @p negated, as `<` under at
// most one `!` by the laws of a total order (`a <= b` is `!(b < a)`);
// nullptr when @p atom is a `<` already.
template <NodeType node>
tref strict_order_literal(tref atom, bool negated) {
	using tau = tree<node>;
	const tau& c = tau::get(atom)[0];
	const tref l = c.first(), r = c.second();
	auto literal = [negated](tref a, tref b, bool flip) {
		const tref lt = tau::build_bf_lt(a, b);
		return negated != flip ? tau::build_wff_neg(lt) : lt;
	};
	switch (c.value.nt) {
	case tau::bf_lteq:  return literal(r, l, true);
	case tau::bf_nlt:   return literal(l, r, true);
	case tau::bf_nlteq: return literal(r, l, false);
	case tau::bf_gt:    return literal(r, l, false);
	case tau::bf_gteq:  return literal(l, r, true);
	case tau::bf_ngt:   return literal(r, l, true);
	case tau::bf_ngteq: return literal(l, r, false);
	default: return nullptr;
	}
}

// Rewrite every comparison atom of @p fm into `=`, `<` and `<=` atoms and
// negations: `!=` becomes `!(=)`; where the order on the operands is total,
// `!<=`, `!<`, `>=`, `>`, `!>=`, `!>` become a (negated) `<` with the
// operands swapped as needed; otherwise only swaps and explicit negations
// apply. Cached per formula under TAU_CACHE.
//
// It looks redundant with the construction-time hooks (hooks.tmpl.h) and
// with bv predicate blasting and cvc5, but downstream matchers
// (eliminate_block_over_clause, trivial_skolem_ex, the is_atomic filters of
// Boole decomposition) assume only bf_eq/bf_lt/bf_lteq atoms reach them,
// and the generic quantifier-elimination/NNF machinery (anti_prenex*,
// onf_wff, to_nnf) produces the other shapes internally. Do not remove or
// narrow it without rewriting those consumers.
//
// `rewrite_neq` (default true) rewrites `!=` into a negated equality.
// `strict_order_literals` (default false) reads a comparison with its `!` as
// one literal and, where the order is total, spells it `<` under at most one
// `!` (`strict_order_literal`), `<=` included.
template<NodeType node, bool rewrite_neq, bool strict_order_literals>
tref normalize_atomic_formula_operators(tref fm) {
	using tau = tree<node>;
#ifdef TAU_CACHE
	// One cache per instantiation: the two flag values give different trees.
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache = tau::template create_cache<cache_t>();
	// Unlike ex_subs_based_elimination's cache (ex_subs_based_elimination.tmpl.h),
	// this stores the value untrimmed: apply_unique preserves the input
	// root's right sibling in its result. That is deliberate parity with
	// the core traversal slot memo (the parser's tree.h), which already stores
	// sibling-carrying rebuilt nodes under sibling-insensitive keys; every
	// consumer here compares content, not siblings, so an untrimmed value
	// is safe. (Same note applies to to_nnf's cache below.)
	if (auto it = cache.find(fm); it != cache.end()) return it->second;
#endif // TAU_CACHE
	LOG_TRACE << "normalize_atomic_formula_operators/fm: " << LOG_FM(fm);
	auto normalize_operators = [](tref n) {
		if (!tau::get(n).is(tau::wff)) return n;
		const tau& c = tau::get(n)[0];
		// Where the order is not total on the operands, `>=` is not the
		// negation of `<`: only swaps and explicit negations apply.
		const auto nt = c.value.nt;
		if ((nt == tau::bf_nlteq || nt == tau::bf_nlt
			|| nt == tau::bf_gteq || nt == tau::bf_gt
			|| nt == tau::bf_ngteq || nt == tau::bf_ngt)
			&& !order_is_total<node>(c.first(), c.second()))
			switch (c.value.nt) {
			case tau::bf_nlteq: return tau::build_wff_neg(
				tau::build_bf_lteq(c.first(), c.second()));
			case tau::bf_nlt: return tau::build_wff_neg(
				tau::build_bf_lt(c.first(), c.second()));
			case tau::bf_gteq:
				return tau::build_bf_lteq(c.second(), c.first());
			case tau::bf_gt:
				return tau::build_bf_lt(c.second(), c.first());
			case tau::bf_ngteq: return tau::build_wff_neg(
				tau::build_bf_lteq(c.second(), c.first()));
			case tau::bf_ngt: return tau::build_wff_neg(
				tau::build_bf_lt(c.second(), c.first()));
			default: return n;
			}
		switch (c.value.nt) {
			case tau::bf_neq:
				if constexpr (!rewrite_neq) return n;
				return tau::build_wff_neg(
					tau::build_bf_eq(c.first(), c.second()));
			case tau::bf_nlteq: case tau::bf_nlt:
			case tau::bf_gteq:  case tau::bf_gt:
			case tau::bf_ngteq: case tau::bf_ngt:
				return strict_order_literal<node>(n, false);
			default: return n;
		}
	};
	tref result;
	if constexpr (strict_order_literals) {
		// A comparison atom or a `!` over one, rewritten whole.
		auto rewrite_literal = [&normalize_operators](tref n) {
			const tau& t = tau::get(n);
			if (!t.is(tau::wff)) return n;
			const bool negated = t.child_is(tau::wff_neg);
			const tref atom = negated ? t[0].first() : n;
			if (!is_atomic_fm<node>(atom)) return n;
			const tau& c = tau::get(atom)[0];
			tref r = atom;
			// `!=` is formula-level negation, sound in every type; off a
			// total order only swaps and explicit negations are.
			if (c.is(tau::bf_eq) || c.is(tau::bf_neq)
				|| !order_is_total<node>(c.first(), c.second()))
					r = normalize_operators(atom);
			else if (const tref s =
				strict_order_literal<node>(atom, negated))
					return s;
			if (r == atom) return n;
			return negated ? tau::build_wff_neg(r) : r;
		};
		// A rewritten literal is final: the walk does not enter it.
		result = pre_order<node>(fm)
			.apply_unique_until_change(rewrite_literal, visit_wff<node>);
	} else result = pre_order<node>(fm)
			.apply_unique(normalize_operators, visit_wff<node>);
	LOG_TRACE << "normalize_atomic_formula_operators/result: " << LOG_FM(result);
#ifdef TAU_CACHE
	return cache.emplace(fm, result).first->second;
#else
	return result;
#endif // TAU_CACHE
}

// The value an equation `v = c` or `v' = c` (either side) pins the variable v
// to, when v's type has a modular width (pack_modular_width) and c is a
// constant of that type; nullopt for any other equation.
template <NodeType node>
std::optional<std::pair<tref, uint64_t>> modular_variable_pin(
	tref l, tref r)
{
	using tau = tree<node>;
	auto pin = [](tref s, tref k)
		-> std::optional<std::pair<tref, uint64_t>>
	{
		const auto& ks = tau::get(k);
		if (!ks.is(tau::bf) || !ks.has_child()) return std::nullopt;
		const auto& kc = ks[0];
		if (!kc.is_ba_constant() && !kc.is(tau::bf_t)
			&& !kc.is(tau::bf_f)) return std::nullopt;
		bool negated = false;
		if (tau::get(s).child_is(tau::bf_neg)) {
			s = tau::get(s)[0].first();
			negated = true;
		}
		if (!is_child<node, tau::variable>(s)) return std::nullopt;
		const size_t tid = tau::get(s).get_ba_type();
		const size_t n = pack_modular_width<node>(tid);
		if (n == 0 || n >= 64) return std::nullopt;
		if (kc.is_ba_constant() && kc.get_ba_type() != tid)
			return std::nullopt;
		auto bits = pack_modular_bits<node>(tid, k);
		if (!bits) return std::nullopt;
		uint64_t v;
		bits_to_words(*bits, { &v, 1 });
		const uint64_t mask = (uint64_t{1} << n) - 1;
		return std::make_pair(s, (negated ? ~v : v) & mask);
	};
	if (auto p = pin(l, r)) return p;
	return pin(r, l);
}

/**
 * @brief Folds a disjunction that pins a variable of a modular type to every
 * value of the type to T, and dually a conjunction excluding every value to F.
 * A disjunction of `v != c1` and `v != c2` with distinct values folds to T, and
 * a conjunction of `v = c1` and `v = c2` to F.
 *
 * The values are read through the modular-bits capability, so a type whose
 * owner does not declare it is left untouched.
 */
template <NodeType node>
result<tref> fold_modular_value_cover(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	struct group { tref var; size_t width; std::set<uint64_t> values; };
	bool changed = false;
	auto f = [&changed](tref n, tref parent) -> tref {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) return n;
		const size_t op = t[0].value.nt;
		if (op != tau::wff_or && op != tau::wff_and) return n;
		// only the root of a chain of the same connective is examined
		if (parent && is<node>(parent, op)) return n;
		trefs operands, stack{ n };
		while (!stack.empty()) {
			tref x = stack.back();
			stack.pop_back();
			if (tau::get(x).child_is(op)) {
				stack.push_back(tau::get(x)[0].second());
				stack.push_back(tau::get(x)[0].first());
			} else operands.push_back(x);
		}
		std::vector<group> eqs, neqs;
		auto add = [](std::vector<group>& gs, tref v, uint64_t c) {
			for (auto& g : gs)
				if (tau::get(g.var) == tau::get(v)) {
					g.values.insert(c);
					return;
				}
			gs.push_back({ v, pack_modular_width<node>(
				tau::get(v).get_ba_type()), { c } });
		};
		for (tref x : operands) {
			const auto& xt = tau::get(x);
			bool neq = false;
			const tau* eq = nullptr;
			if (xt.child_is(tau::bf_eq)) eq = &xt[0];
			else if (xt.child_is(tau::bf_neq)) eq = &xt[0], neq = true;
			else if (xt.child_is(tau::wff_neg)
				&& xt[0][0].child_is(tau::bf_eq))
				eq = &xt[0][0][0], neq = true;
			if (!eq) continue;
			auto p = modular_variable_pin<node>(eq->first(),
				eq->second());
			if (p) add(neq ? neqs : eqs, p->first, p->second);
		}
		// A disjunction folds when its equations cover the type or two of
		// its exclusions differ; a conjunction, dually.
		const auto& covering = op == tau::wff_or ? eqs : neqs;
		const auto& clashing = op == tau::wff_or ? neqs : eqs;
		bool folds = false;
		for (const auto& g : covering)
			if (g.values.size() == (uint64_t{1} << g.width))
				folds = true;
		for (const auto& g : clashing)
			if (g.values.size() > 1) folds = true;
		if (!folds) return n;
		changed = true;
		return op == tau::wff_or ? tau::_T() : tau::_F();
	};
	auto up = [](tref n, tref) { return n; };
	tref result = pre_order<node>(fm).apply(f, visit_wff<node>, up);
	if (!changed) return r.with_value(fm);
	return syntactic_formula_simplification<node>(result);
}

// Rewrite every `>`, `>=`, `!>`, `!>=` atom of @p fm to `<`, `<=`, `!<`,
// `!<=` with the operands swapped.
template<NodeType node>
tref gt_gteq_to_lt_lteq(tref fm) {
	using tau = tree<node>;
	LOG_TRACE << "gt_gteq_to_lt_lteq/fm: " << LOG_FM(fm);
	auto normalize_operators = [](tref n) {
		if (!tau::get(n).is(tau::wff)) return n;
		const tau& c = tau::get(n)[0];
		switch (c.value.nt) {
			case tau::bf_gteq:
				return tau::build_bf_lteq(c.second(), c.first());
			case tau::bf_gt:
				return tau::build_bf_lt(c.second(), c.first());
			case tau::bf_ngteq:
				return tau::build_bf_nlteq(c.second(), c.first());
			case tau::bf_ngt:
				return tau::build_bf_nlt(c.second(), c.first());
			default: return n;
		}
	};
	tref result = pre_order<node>(fm)
				.apply_unique(normalize_operators, visit_wff<node>);
	LOG_TRACE << "gt_gteq_to_lt_lteq/result: " << LOG_FM(result);
	return result;
}







/** @internal @copydoc to_nnf @endinternal */
template <NodeType node>
tref to_nnf(tref fm) {
#ifdef TAU_CACHE
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	// Untrimmed value cache; see normalize_atomic_formula_operators above
	// for why (sibling-hygiene parity with the core traversal memo).
	if (auto it = cache.find(fm); it != cache.end()) return it->second;
#endif // TAU_CACHE
	LOG_TRACE << "to_nnf/fm: " << LOG_FM(fm);
	auto result = push_negation_in<node>(fm);
	LOG_TRACE << "to_nnf/result: " << LOG_FM(result);
#ifdef TAU_CACHE
	return cache.emplace(fm, result).first->second;
#else
	return result;
#endif // TAU_CACHE
}

// An equation `(a xor b) = 0` back to `a = b` (and `!= 0` to `a != b`);
// any other @p eq unchanged.
template<NodeType node>
tref denorm_equation(tref eq) {
	using tau = tree<node>;
	tau e = tau::get(eq);
	if (e.child_is(tau::bf_eq) && e[0][1].equals_0()) {
		const tau& ce = e[0][0];
		if (ce.child_is(tau::bf_xor))
			return tau::build_bf_eq(ce[0].first(), ce[0].second());
	} else if (e.child_is(tau::bf_neq) && e[0][1].equals_0()) {
		const tau& ce = e[0][0];
		if (ce.child_is(tau::bf_xor))
			return tau::build_bf_neq(ce[0].first(), ce[0].second());
	}
	return eq;
}

// -----------------------------------------------------------------------------

// The type of the BA constant the `bf` @p n is, 0 for any other term and for a
// point of an order that is no Boolean algebra (qlt): its complement, meet or
// join is a set, no value.
template <NodeType node>
size_t boolean_constant_type(tref n) {
	using tau = tree<node>;
	const tau& t = tau::get(n);
	if (!t.child_is(tau::ba_constant)) return 0;
	const size_t type = t[0].get_ba_type();
	return pack_type_is_non_aba_omcat<node>(type) ? 0 : type;
}

// The constant `a op b`, @p op one of bf_and, bf_or and bf_xor.
template <NodeType node>
typename node::constant combine_constants(typename node::type op,
	const typename node::constant& a, const typename node::constant& b)
{
	using tau = tree<node>;
	if (op == tau::bf_and) return a & b;
	if (op == tau::bf_or) return a | b;
	return a ^ b;
}

// `{c}'` as the algebra's own complement of c; any other node @p n unchanged,
// and so is a complement whose width a widening pass has still to give
// (`pack_widening_holds_folds`).
template <NodeType node>
tref complement_of_constant(tref n) {
	using tau = tree<node>;
	const tau& t = tau::get(n);
	if (!t.is(tau::bf) || !t.child_is(tau::bf_neg)) return n;
	// The constant's type: a complement built with the hooks off has none.
	const size_t type = boolean_constant_type<node>(t[0].first());
	if (type == 0 || pack_widening_holds_folds<node>(type)) return n;
	return build_bf_ba_constant<node>(
		~*t[0][0][0].get_ba_constant_shared(), type);
}

// The term @p fm with every complement pushed inward and into the BA
// constants, `{c}'` becoming the algebra's own complement of c.
template <NodeType node>
tref push_negation_into_constants(tref fm) {
	LOG_TRACE << "push_negation_into_constants/fm: " << LOG_FM(fm);
	auto push_negation = [](tref n) {
		const tref c = complement_of_constant<node>(n);
		return c != n ? c : push_negation_one_in<node, false>(n);
	};
	tref res = pre_order<node>(fm).apply_unique(push_negation);
	LOG_TRACE << "push_negation_into_constants/result: " << LOG_FM(res);
	return res;
}

// The formula or term @p fm with each term's complements pushed in and the BA
// constants of one type in each `&`, `|`, `^` chain merged by that operator
// (the points of a type that is no Boolean algebra keep the chain); nothing is
// normalized or decided.
template <NodeType node>
tref fuse_constants(tref fm) {
	using tau = tree<node>;
	using constant = typename node::constant;
	LOG_TRACE << "fuse_constants/fm: " << LOG_FM(fm);
	// The constants of one type in one chain, merged left to right; a
	// constant is not assignable, so the merge is re-emplaced.
	struct group {
		size_t type;
		std::optional<constant> value;
		size_t count;
		bool merged;
		bool emitted;
	};
	auto fuse = [](tref n, tref parent) -> tref {
		const tau& t = tau::get(n);
		if (!t.is(tau::bf) || !t.has_child()) return n;
		const typename node::type op = t[0].get_type();
		if (op != tau::bf_and && op != tau::bf_or && op != tau::bf_xor)
			return n;
		// Only at its top, so each chain is collected once.
		if (parent != nullptr && tau::get(parent).is(op)) return n;
		const trefs members = get_leaves<node>(n, op);
		std::vector<group> groups;
		for (tref m : members) {
			const size_t type = boolean_constant_type<node>(m);
			if (type == 0) continue;
			const constant c = tau::get(m)[0].get_ba_constant();
			auto it = std::ranges::find(groups, type, &group::type);
			if (it == groups.end())
				groups.push_back({ type, c, 1, false, false });
			else {
				it->value.emplace(
					combine_constants<node>(op, *it->value, c));
				++it->count;
			}
		}
		bool any = false;
		for (group& g : groups) any |= g.merged = g.count > 1;
		if (!any) return n;
		tref chain = nullptr;
		for (tref m : members) {
			tref x = m;
			if (auto it = std::ranges::find(groups,
				boolean_constant_type<node>(m), &group::type);
				it != groups.end() && it->merged)
			{
				if (it->emitted) continue;
				it->emitted = true;
				x = tau::build_bf_ba_constant(*it->value, it->type);
			}
			chain = chain ? build_bf_binary<node>(op, chain, x) : x;
		}
		return chain;
	};
	auto fuse_term = [&fuse](tref n) -> tref {
		if (!tau::get(n).is(tau::bf)) return n;
		return pre_order<node>(push_negation_into_constants<node>(n))
			.apply_unique(identity, all, fuse);
	};
	// Stops at the root of each term, so fuse_term sees every term whole.
	auto outside_terms = [](tref, tref parent) {
		return parent == nullptr || !tau::get(parent).is_term();
	};
	tref res = pre_order<node>(fm).apply_unique(fuse_term, outside_terms);
	LOG_TRACE << "fuse_constants/result: " << LOG_FM(res);
	return res;
}

// The formula or term @p fm with each Boolean operator over BA constants alone
// computed by their algebra: `{c}'` and `{c} & {d}`, `{c} | {d}`, `{c} ^ {d}` of
// one type, innermost first. Everything else stays as written: unlike
// fuse_constants, no complement moves and no chain is reordered.
template <NodeType node>
tref fold_constants(tref fm) {
	using tau = tree<node>;
	LOG_TRACE << "fold_constants/fm: " << LOG_FM(fm);
	auto fold = [](tref n) -> tref {
		if (tref c = complement_of_constant<node>(n); c != n) return c;
		const tau& t = tau::get(n);
		if (!t.is(tau::bf) || !t.has_child()) return n;
		const tau& o = t[0];
		const typename node::type op = o.get_type();
		if ((op != tau::bf_and && op != tau::bf_or && op != tau::bf_xor)
			|| o.children_size() != 2) return n;
		const size_t type = boolean_constant_type<node>(o.first());
		if (type == 0
			|| type != boolean_constant_type<node>(o.second())) return n;
		return tau::build_bf_ba_constant(combine_constants<node>(op,
			o[0][0].get_ba_constant(), o[1][0].get_ba_constant()), type);
	};
	tref res = pre_order<node>(fm).apply_unique(identity, all, fold);
	LOG_TRACE << "fold_constants/result: " << LOG_FM(res);
	return res;
}

// Normalize every BA constant of the term @p fm (a `bf`, DBG-asserted): fuse
// its constants (fuse_constants), then pass each constant through its algebra's
// normalize. The width of @p fm is @p settled when no widening pass can change
// it any more: each complement is then taken at the width of its type. Returns
// the term, or the error of a failed normalize.
template <NodeType node>
result<tref> normalize_ba(tref fm, bool settled = true) {
	using tau = tree<node>;
	LOG_TRACE << "normalize_ba/fm: " << LOG_FM(fm);
	DBG(assert(tau::get(fm).is(tau::bf));)
	result<tref> r;
	// pre_order::apply_unique_if has no report channel, so the lambda keeps a
	// tref and hands a failed normalization's report to the ambient result.
	auto norm_ba = [&](tref n) {
		const tau& t = tau::get(n);
		// Check if node is a constant
		if (!t.is(tau::ba_constant)) return n;
		// Node has a Boolean algebra element
		auto c = t.get_ba_constant_shared();
		auto nc = node::ba::normalize(*c);
		if (!nc.has_value()) {
			r.merge(std::move(nc));
			return n;
		}
		if (*c == nc.value()) return n;
		return tau::get_ba_constant(nc.value(), t.get_ba_type());
	};
	if (settled) {
		const settled_widths_scope widths;
		fm = fuse_constants<node>(fm);
	} else fm = fuse_constants<node>(fm);
	// A result that carries a failed normalize must not be memoized: the
	// lambda returned the constant unnormalized, and caching it would record
	// that as the node's answer. The predicate refuses every node once the
	// ambient result holds the failure.
	auto cache_ok = [&](tref, tref) { return !r.has_error(); };
	tref res = pre_order<node>(fm)
			.template apply_unique_if<normalize_ba_m>(norm_ba, cache_ok);
	if (r.has_error()) return r;
	LOG_TRACE << "normalize_ba/res: " << LOG_FM(res);
	return r.with_value(res);
}

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "normal_forms"

// The variable and body of the innermost quantifier (ex, all, sometimes,
// always) of @p n; an empty traverser and @p n itself when there is none.
template <NodeType node>
std::pair<typename tree<node>::traverser, tref> get_inner_quantified_wff(tref n) {
	using tau = tree<node>;
	using tt = tau::traverser;
	// TODO (LOW) extract to a utils file
	auto quantified = [](const auto& n) -> bool {
		auto const& t = tau::get(n);
		return t.is(tau::wff_ex)
			|| t.is(tau::wff_all)
			|| t.is(tau::wff_sometimes)
			|| t.is(tau::wff_always);
	};
	if (auto quantifier = tau::get(n).find_bottom(quantified); quantifier) {
		return { tt(quantifier) | tau::variable,
			 tt(quantifier) | tau::wff | tt::ref };
	}
	return { tt{}, n };
}

/** @internal @copydoc onf_wff::onf_wff @endinternal */
template <NodeType node>
onf_wff<node>::onf_wff(tref _var) {
	using tau = tree<node>;
	const auto& t = tau::get(_var);
	if (!t.is(tau::bf)) var = tau::get(tau::bf, _var);
	else var = _var;
}

/** @internal @copydoc onf_wff::operator()(tref) const @endinternal */
template <NodeType node>
result<tref> onf_wff<node>::operator()(tref n) const {
	using tau = tree<node>;
	result<tref> r;
	auto [ _ , nn] = get_inner_quantified_wff<node>(n);
	// We assume that the formula is in DNF. In particular nn is in DNF
	// For each disjunct calculate the onf
	subtree_map<node, tref> changes;
	bool no_disjunction = true;
	for (tref disjunct_ref : tau::get(nn).select_all(is<node, tau::wff_or>))
	{
		no_disjunction = false;
		const auto& disjunct = tau::get(disjunct_ref);
		DBG(assert(disjunct.children_size() == 2);)
		if (!disjunct[0][0].is(tau::wff_or)) {
			TAU_TRY(tref sub, onf_subformula(disjunct[0].first()));
			changes[disjunct[0].first()] = sub;
		}
		if (!disjunct[1][0].is(tau::wff_or)) {
			TAU_TRY(tref sub, onf_subformula(disjunct[1].first()));
			changes[disjunct[1].first()] = sub;
		}
	}
	if (no_disjunction) {
		TAU_TRY(tref sub, onf_subformula(nn));
		changes[nn] = sub;
	}
	// nn is the innermost quantifier's body; rewriting must happen inside
	// the original formula or every binder above nn is silently dropped
	return r.with_value(rewriter::replace<node>(n, changes));
}

/**
 * @internal
 * @copydoc onf_wff::onf_subformula
 *
 * Every `bf_eq` and every `bf_neq` mentioning `var` is rewritten, while
 * those not mentioning it are left unchanged; `norm_trimmed_equation` first
 * puts each (in)equality into `g = 0` / `g != 0` form, and both interval
 * bounds are canonically reduced after substituting for `var`.
 * @endinternal
 */
template <NodeType node>
result<tref> onf_wff<node>::onf_subformula(tref n) const {
	using tau = tree<node>;
	result<tref> r;
	auto invalid = [](tref n) {
		if (tau::get(n).is_term() && is_non_boolean_term<node>(n))
			return true;
		else return false;
	};
	if (tau::get(n).find_top(invalid)) return r.with_value(n);
	auto has_var = [&](const auto& el) {
		return tau::get(el) == tau::get(var);
	};
	// The bounds are inclusions of the Boolean algebra, `a & b' = 0`. They
	// are built in that form and not as `a <= b`: a type with an order of
	// its own (bv: unsigned numbers) reads `<=` as that order, under which
	// `f[var:=0] <= var` is another statement. Where `<=` is inclusion its
	// hook writes this same equation.
	auto included = [](tref a, tref b) {
		return tau::build_bf_eq_0(
			tau::build_bf_and(a, tau::build_bf_neg(b)));
	};
	auto not_included = [](tref a, tref b) {
		return tau::build_bf_neq_0(
			tau::build_bf_and(a, tau::build_bf_neg(b)));
	};
	const auto& t = tau::get(n);
	subtree_map<node, tref> changes;
	// Search both operands (not just the LHS) for the target variable, so
	// "y = x" (variable on the RHS) is transformed the same way as "x = y".
	// Points of a dense order (qlt) are no Boolean algebra: `x = k` is the
	// interval `k <= x <= k` and `x != k` is `x < k || k < x`, with no xor
	// against 0.
	const bool points = pack_type_is_non_aba_omcat<node>(
		find_ba_type<node>(var));
	auto var_last = [&](tref a, tref b) {
		return tau::get(a).find_top(has_var) && !tau::get(b).find_top(has_var)
			? std::pair{ b, a } : std::pair{ a, b };
	};
	if (points) {
		for (tref eq : t.select_all(is<node, tau::bf_eq>)) {
			poll_limits();
			if (!tau::get(eq).find_top(has_var)) continue;
			auto [k, x] = var_last(tau::get(eq).first(),
				tau::get(eq).second());
			changes[eq] = tau::trim(tau::build_bf_interval(k, x, k));
		}
		for (tref neq_ref : t.select_all(is<node, tau::bf_neq>)) {
			if (!tau::get(neq_ref).find_top(has_var)) continue;
			auto [k, x] = var_last(tau::get(neq_ref).first(),
				tau::get(neq_ref).second());
			changes[neq_ref] = tau::trim(tau::build_wff_or(
				tau::build_bf_lt(x, k), tau::build_bf_lt(k, x)));
		}
		return r.with_value(rewriter::replace<node>(n, changes));
	}
	for (tref eq : t.select_all(is<node, tau::bf_eq>)) {
		poll_limits();
		if (!tau::get(eq).find_top(has_var)) continue;
		// Key the replacement by the ORIGINAL (pre-normalization) equation
		// node, since that is the node that actually occurs as a subtree of
		// `n`. Keying by the re-normalized node instead is a no-op unless
		// the equation already happened to be in `f = 0` form, since
		// `rewriter::replace` only rewrites subtrees it finds inside `n`.
		tref norm_eq = norm_trimmed_equation<node>(eq);
		const auto& eq_v = tau::get(norm_eq);
		DBG(assert(eq_v[1][0].is(tau::bf_f));)
		TAU_TRY(tref f_0, bf_reduce_canonical<node>()(
			rewriter::replace<node>(eq_v.first(), var,
				tau::_0(find_ba_type<node>(var)))));
		TAU_TRY(tref f_1, bf_reduce_canonical<node>()(
			rewriter::replace<node>(tau::build_bf_neg(eq_v.first()),
				var, tau::_1(find_ba_type<node>(var)))));

		changes[eq] = tau::trim(tau::build_wff_and(
			included(f_0, var), included(var, f_1)));
		LOG_DEBUG << "Equation over " << LOG_FM(var)
			<< " rewritten to its order normal form: "
			<< LOG_FM(changes.at(eq));
	}
	for (tref neq_ref : t.select_all(is<node, tau::bf_neq>)) {
		// Likewise, key by the original (un-normalized) disequality node.
		tref norm_neq = norm_trimmed_equation<node>(neq_ref);
		const auto& neq = tau::get(norm_neq);
		DBG(assert(neq[1][0].is(tau::bf_f));)
		if (!neq[0].find_top(has_var)) continue;
		TAU_TRY(tref f_0, bf_reduce_canonical<node>()(
			rewriter::replace<node>(neq.first(), var,
				tau::_0(find_ba_type<node>(var)))));
		TAU_TRY(tref f_1, bf_reduce_canonical<node>()(
			rewriter::replace<node>(tau::build_bf_neg(neq.first()),
				var, tau::_1(find_ba_type<node>(var)))));
		changes[neq_ref] = tau::trim(tau::build_wff_or(
			not_included(f_0, var), not_included(var, f_1)));
		LOG_DEBUG << "Disequation over " << LOG_FM(var)
			<< " rewritten to its order normal form: "
			<< LOG_FM(changes.at(neq_ref));
	}
	return r.with_value(rewriter::replace<node>(n, changes));
}

/** @internal @copydoc onf @endinternal */
template <NodeType node>
result<tref> onf(tref n, tref var) {
	result<tref> r;
	LOG_TRACE << "onf/n: " << LOG_FM(n);
	LOG_TRACE << "onf/var: " << LOG_FM(var);
	// FIXME take into account quantifiers
	TAU_TRY(auto dnf_n, (to_dnf<node, true>(n)));
	LOG_DEBUG << "Order normal form, formula in DNF: " << LOG_FM(dnf_n);
	TAU_TRY(tref onf_n, onf_wff<node>(var)(dnf_n));
	LOG_DEBUG << "Order normal form, each (dis)equation over "
		<< LOG_FM(var) << " bounded: " << LOG_FM(onf_n);
	TAU_TRY(auto dnf_onf, (to_dnf<node, true>(onf_n)));
	LOG_TRACE << "onf/dnf_onf: " << LOG_FM(dnf_onf);
	return r.with_value(dnf_onf);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__NORMAL_FORMS_HELPERS_TMPL_H__
