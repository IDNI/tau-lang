// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_TREE_QUERIES_TMPL_H__
#define __IDNI__TAU__TAU_TREE_QUERIES_TMPL_H__

#include "tau_tree.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "queries"

namespace idni::tau_lang {

/** @internal @copydoc is(tref, size_t) @endinternal */
template <NodeType node>
bool is(tref n, size_t nt) {
	return tree<node>::get(n).is(nt);
}

/** @internal @copydoc is(tref) @endinternal */
template <NodeType node, typename node::type nt>
bool is(tref n) { return is<node>(n, nt); }

/** @internal @copydoc is(size_t) @endinternal */
template <NodeType node>
inline std::function<bool(tref)> is(size_t nt) {
	return [nt](tref n) { return is<node>(n, nt); };
}

/** @internal @copydoc is(tref, std::initializer_list<size_t>) @endinternal */
template <NodeType node>
bool is(tref n, std::initializer_list<size_t> nts) {
	for (auto nt : nts) {
		if (tree<node>::get(n).is(nt)) return true;
	}
	return false;
}

/** @internal @copydoc is(std::initializer_list<size_t>) @endinternal */
// The list is copied into a vector: an initializer_list only views a temporary array that dies at the end of
// the full expression, so a stored predicate would read freed memory.
template <NodeType node>
inline std::function<bool(tref)> is(std::initializer_list<size_t> nts) {
	return [nts = std::vector<size_t>(nts)](tref n) {
		for (auto nt : nts) if (tree<node>::get(n).is(nt)) return true;
		return false;
	};
}

/** @internal @copydoc is_child(tref, size_t) @endinternal */
template <NodeType node>
bool is_child(tref n, size_t nt) {
	return tree<node>::get(n).child_is(nt);
}

/** @internal @copydoc is_child(tref) @endinternal */
template <NodeType node, size_t nt>
bool is_child(tref n) { return is_child<node>(n, nt); }

/** @internal @copydoc is_child(size_t) @endinternal */
template <NodeType node>
inline std::function<bool(tref)> is_child(size_t nt) {
	return [nt](tref n) { return is_child<node>(n, nt); };
}

/** @internal @copydoc is_child_quantifier @endinternal */
template <NodeType node>
bool is_child_quantifier(tref n) {
	return tree<node>::get(n).child_is(node::type::wff_all)
		|| tree<node>::get(n).child_is(node::type::wff_ex);
}

/** @internal @copydoc is_spine @endinternal */
template <NodeType node>
bool is_spine(tref n, tref parent) {
	if (!parent) return false;
	const auto& p = tree<node>::get(parent);
	if (p.is(node::type::wff_and)) return is_child<node>(n, node::type::wff_and);
	if (p.is(node::type::wff_or)) return is_child<node>(n, node::type::wff_or);
	return false;
}

// The parser writes `once p` as `T S p` and `historically p` as `!(T S !p)`.
constexpr bool is_past_op(size_t nt) {
	using tau = tau_parser;
	DBG(assert(nt != tau::wff_once && nt != tau::wff_historically);)
	return nt == tau::wff_since || nt == tau::wff_trigger;
}

constexpr bool is_binary_future_op(size_t nt) {
	using tau = tau_parser;
	return nt == tau::wff_until || nt == tau::wff_release
		|| nt == tau::wff_weak_until;
}

constexpr bool is_future_op(size_t nt) {
	return nt == tau_parser::wff_always || nt == tau_parser::wff_sometimes
		|| is_binary_future_op(nt);
}

constexpr bool is_temporal_op(size_t nt) {
	return is_future_op(nt) || is_past_op(nt);
}

constexpr bool is_binary_temporal_op(size_t nt) {
	return is_binary_future_op(nt) || is_past_op(nt);
}

/** @internal @copydoc is_temporal_quantifier @endinternal */
template <NodeType node>
bool is_temporal_quantifier(tref n) {
	return is_temporal_op(tree<node>::get(n).value.nt);
}

/** @internal @copydoc is_future_temporal_quantifier @endinternal */
template <NodeType node>
bool is_future_temporal_quantifier(tref n) {
	return is_future_op(tree<node>::get(n).value.nt);
}

/** @internal @copydoc is_child_temporal_quantifier @endinternal */
template <NodeType node>
bool is_child_temporal_quantifier(tref n) {
	const auto& t = tree<node>::get(n);
	return t.has_child() && is_temporal_op(t[0].value.nt);
}

template <NodeType node>
bool is_child_past_quantifier(tref n) {
	const auto& t = tree<node>::get(n);
	return t.has_child() && is_past_op(t[0].value.nt);
}

template <NodeType node>
bool has_temporal(tref n) {
	return tree<node>::get(n).find_top(is_temporal_quantifier<node>) != nullptr;
}

template <NodeType node>
bool has_future_op(tref n) {
	return tree<node>::get(n).find_top(is_future_temporal_quantifier<node>) != nullptr;
}

template <NodeType node>
bool has_past_op(tref n) {
	return tree<node>::get(n).find_top([](tref x) {
		return is_past_op(tree<node>::get(x).value.nt);
	}) != nullptr;
}

template <NodeType node>
bool holds_past_operator(tref fm) {
	return tree<node>::get(fm).find_top(is_child_past_quantifier<node>) != nullptr;
}

template <NodeType node>
bool has_binary_temporal(tref n) {
	return tree<node>::get(n).find_top([](tref x) {
		return is_binary_temporal_op(tree<node>::get(x).value.nt);
	}) != nullptr;
}

// The operator under a formula, through parentheses.
template <NodeType node>
tref op_of(tref w) {
	using tau = tree<node>;
	while (w && tau::get(w).is(tau::wff) && tau::get(w).has_child()) {
		const auto& o = tau::get(w)[0];
		if (!o.is(tau::wff_parenthesis)) return o.get();
		w = o.first();
	}
	return nullptr;
}

/** @internal @copydoc is_uconst @endinternal */
template <NodeType node>
bool is_uconst(tref n) {
	return tree<node>::get(n).is(node::type::uconst_name);
}

/** @internal @copydoc is_io_var @endinternal */
template <NodeType node>
bool is_io_var(tref n) {
	return tree<node>::get(n).is(node::type::io_var)
		|| (tree<node>::get(n).is(node::type::variable)
			&& tree<node>::get(n).child_is(node::type::io_var));
}

/** @internal @copydoc is_input_var @endinternal */
template <NodeType node>
bool is_input_var(tref n) {
	return tree<node>::get(n).is_input_variable();
}

/** @internal @copydoc is_output_var @endinternal */
template <NodeType node>
bool is_output_var(tref n) {
	return tree<node>::get(n).is_output_variable();
}

/** @internal @copydoc io_var_direction @endinternal */
// 0 (not io_var/unresolved), 1 (input) or 2 (output): the tag if resolved,
// else the name: a leading `i` or the name `this` is an input, a leading
// `o` or the name `u` an output.
template <NodeType node>
size_t io_var_direction(tref n) {
	const auto& t = tree<node>::get(n);
	if (!t.is(node::type::io_var)) return 0;
	// data() is a 64-bit payload; the direction tag is a size_t.
	size_t dir = static_cast<size_t>(t.data());
	if (dir == 1 || dir == 2) return dir;
	const std::string& nm = get_var_name<node>(n);
	if (nm.empty()) return 0;
	if (nm[0] == 'i' || nm == "this") return 1;
	if (nm[0] == 'o' || nm == "u")    return 2;
	return 0;
}

/** @internal @copydoc is_var_or_capture(tref) @endinternal */
template <NodeType node>
bool is_var_or_capture(tref n) {
	return tree<node>::get(n).is(node::type::variable)
		|| tree<node>::get(n).is(node::type::capture);
}

/** @internal @copydoc is_var_or_capture() @endinternal */
template <NodeType node>
inline std::function<bool(tref)> is_var_or_capture() {
	return [](tref n) { return is_var_or_capture<node>(n); };
}

/** @internal @copydoc is_quantifier @endinternal */
template <NodeType node>
bool is_quantifier(tref n) {
	return tree<node>::get(n).is(node::type::wff_all)
		|| tree<node>::get(n).is(node::type::wff_ex);
}

/** @internal @copydoc is_functional_quantifier @endinternal */
template<NodeType node>
bool is_functional_quantifier(tref n) {
	using tau = tree<node>;
	return tau::get(n).is(tau::bf_fall) || tau::get(n).is(tau::bf_fex);
}

/** @internal @copydoc is_logical_or_functional_quant @endinternal */
template <NodeType node>
bool is_logical_or_functional_quant(tref n) {
	return is_quantifier<node>(n) || is_functional_quantifier<node>(n);
}

/** @internal @copydoc contains(tref, tref) @endinternal */
template <NodeType node>
bool contains(tref fm, tref sub_fm) {
#ifdef TAU_CACHE
	using tau = tree<node>;
	using cache_t = std::unordered_map<std::pair<tref, tref>, bool>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	if (auto it = cache.find(std::make_pair(tau::trim_right_sibling(fm),
		tau::trim_right_sibling(sub_fm))); it != cache.end())
		return it->second;
#endif // TAU_CACHE
	bool is_contained = false;
	// A search builds no node, so it polls the limits of the command
	// itself: it may walk a formula of millions of nodes.
	auto has_sub_fm = [&sub_fm, &is_contained](tref n) {
		poll_limits();
		if (tree<node>::subtree_equals(n, sub_fm))
			return is_contained = true, false;
		return true;
	};
	pre_order<node>(fm).search_unique(has_sub_fm);
#ifdef TAU_CACHE
	return cache.emplace(std::make_pair(tau::trim_right_sibling(fm),
		tau::trim_right_sibling(sub_fm)), is_contained).first->second;
#endif // TAU_CACHE
	return is_contained;
}

/** @internal @copydoc reads_stream_at_relative_time @endinternal */
template <NodeType node>
bool reads_stream_at_relative_time(tref term) {
	using tau = tree<node>;
	return tau::get(term).find_top([](tref n) {
		const tau& t = tau::get(n);
		if (!t.is(tau::io_var)) return false;
		// The children of an io variable are its name and its offset.
		// One built without an offset has no second child, which
		// is_io_initial would read: it names no step, so it counts as
		// a read at a relative time.
		const tref offset = t.child(1);
		return !offset || !tau::get(offset).has_child()
			|| !tau::get(offset)[0].is_integer();
	}) != nullptr;
}

/** @internal @copydoc depends_on_step @endinternal */
template <NodeType node>
bool depends_on_step(tref term) {
	using tau = tree<node>;
	// A reference whose definition is known is expanded before the passes that
	// ask, so one that is still here has none yet. The application of a function
	// stands for nothing but its arguments.
	return reads_stream_at_relative_time<node>(term)
		|| tau::get(term).find_top([](tref n) {
			const tau& t = tau::get(n);
			return t.is(tau::wff_ref) || (t.is(tau::bf_ref)
				&& !t.child_is(tau::application));
		}) != nullptr;
}

/** @internal @copydoc may_read_other_steps @endinternal */
template <NodeType node>
bool may_read_other_steps(tref n) {
	return is_temporal_quantifier<node>(n)
		|| tree<node>::get(n).is(tree<node>::wff_ref);
}

/** @internal @copydoc moves_witness_out_of_context @endinternal */
template <NodeType node>
bool moves_witness_out_of_context(tref var, tref term, tref scope) {
	using tau = tree<node>;
	if (!depends_on_step<node>(term)) return false;
	// Only the outermost such operators of the scope are searched for var:
	// when it is not under one, it is under none nested in that one. So
	// each node of the scope is visited once, however deep they nest. A
	// function call is no such place: a function body is a term, read at the
	// step of the call.
	std::unordered_set<tref> seen;
	trefs todo{ scope };
	while (!todo.empty()) {
		const tref n = todo.back();
		todo.pop_back();
		if (!seen.insert(n).second) continue;
		if (may_read_other_steps<node>(n)) {
			if (contains<node>(n, var)) return true;
			continue;
		}
		for (tref c : tau::get(n).children()) todo.push_back(c);
	}
	return false;
}

/** @internal @copydoc is_point_term @endinternal */
template <NodeType node>
bool is_point_term(size_t ba_type, tref term) {
	using tau = tree<node>;
	const auto& t = tau::get(term);
	if (t.child_is(tau::variable)) return true;
	// the typed 0 and 1 of a point type are its rationals 0 and 1
	if ((t.child_is(tau::bf_t) || t.child_is(tau::bf_f))
		&& pack_type_is_non_aba_omcat<node>(ba_type)) return true;
	if (!t.has_child() || !t[0].is_ba_constant()) return false;
	// a constant of an algebra that says which of its constants are
	// values (qlt: one exact rational or one named point) is a point
	// exactly when it is one, not when its order compares it equal to
	// itself (an inexact singleton did)
	return std::visit([&](const auto& x) {
		if constexpr (requires { tau_constant_is_value(x); })
			return tau_constant_is_value(x);
		else return pack_dense_order_compare<node>(ba_type, term, term)
			== 0;
	}, *t[0].get_ba_constant_shared());
}

/** @internal @copydoc order_is_total @endinternal */
template <NodeType node>
bool order_is_total(tref a, tref b) {
	using tau = tree<node>;
	const size_t ta = tau::get(a).get_ba_type();
	const size_t type = ta ? ta : tau::get(b).get_ba_type();
	return pack_order_is_total<node>(type, a, b);
}

/** @internal @copydoc equality_points @endinternal */
template <NodeType node>
trefs equality_points(size_t ba_type, const trefs& fms) {
	using tau = tree<node>;
	trefs points{ pack_fresh_point<node>(ba_type, {}) };
	points.push_back(pack_fresh_point<node>(ba_type, points));
	for (tref fm : fms)
		for (tref c : tau::get(fm).select_all(is<node, tau::ba_constant>)) {
			if (tau::get(c).get_ba_type() != ba_type) continue;
			tref p = tau::get(tau::bf, c);
			if (std::ranges::none_of(points, [&](tref q) {
				return tau::subtree_equals(p, q); }))
					points.push_back(p);
		}
	points.push_back(pack_fresh_point<node>(ba_type, points));
	return points;
}

/** @internal @copydoc is_atomic_fm @endinternal */
// True if n is a wff whose child is a comparison (=, !=, <, <=, >, >= or a
// negated order). bf_interval and wff_ref are deliberately excluded as they
// are not treated as atomic predicates for normalization purposes.
template <NodeType node>
bool is_atomic_fm(tref n) {
	using tau = tree<node>;
	const auto& fm = tau::get(n);
	if (!fm.is(tau::wff)) return false;
	const tau& child = fm[0];
	return child.is(tau::bf_eq)
	       || child.is(tau::bf_neq)
	       || child.is(tau::bf_lteq)
	       || child.is(tau::bf_nlteq)
	       || child.is(tau::bf_gt)
	       || child.is(tau::bf_ngt)
	       || child.is(tau::bf_gteq)
	       || child.is(tau::bf_ngteq)
	       || child.is(tau::bf_lt)
	       || child.is(tau::bf_nlt);
}

// The connectives of formulas. What each of them means is said here and nowhere
// else: a reader of formulas in an algebra of its own (a diagram, three truth
// values, the steps where a formula can be true) brings the negation, conjunction
// and disjunction of that algebra (connective_value), and one that only walks a
// formula asks how a connective depends on an operand (operand_way).

// Whether @p nt is a connective: `!`, `&&`, `||`, `->`, `<-`, `<->`, `^^`, `? :`.
constexpr bool is_connective(size_t nt) {
	using tau = tau_parser;
	return nt == tau::wff_neg || nt == tau::wff_and || nt == tau::wff_or
		|| nt == tau::wff_imply || nt == tau::wff_rimply
		|| nt == tau::wff_equiv || nt == tau::wff_xor
		|| nt == tau::wff_conditional;
}

// 1 where the connective @p nt grows with its operand @p i, -1 where it falls
// with it, 0 where it may do both. 1 for every node that is no connective.
constexpr int operand_way(size_t nt, size_t i) {
	using tau = tau_parser;
	switch (nt) {
	case tau::wff_neg: return -1;
	case tau::wff_imply: return i == 0 ? -1 : 1;
	case tau::wff_rimply: return i == 1 ? -1 : 1;
	case tau::wff_conditional: return i == 0 ? 0 : 1;
	case tau::wff_equiv: case tau::wff_xor: return 0;
	default: return 1;
	}
}

// A temporal operand either holds throughout a stretch or ends it at one
// step. G only keeps going, F only asks for an end.
constexpr bool keeps_going(size_t nt, size_t i) {
	using tau = tau_parser;
	return i == 0 ? nt == tau::wff_always || nt == tau::wff_until
		|| nt == tau::wff_weak_until || nt == tau::wff_since
		: nt == tau::wff_release || nt == tau::wff_trigger;
}

// The value of the connective @p nt in the algebra @p a, with of(i) the value of
// its operand i, asked for once each and in order. `a <- b` is `b -> a`, as the
// hooks build it. An algebra may have an `iff` and an `ite` of its own.
template <typename A, typename F>
auto connective_value(size_t nt, A&& a, F&& of) {
	using tau = tau_parser;
	const auto x = of(0);
	if (nt == tau::wff_neg) return a.neg(x);
	const auto y = of(1);
	if (nt == tau::wff_and) return a.conj(x, y);
	if (nt == tau::wff_or) return a.disj(x, y);
	if (nt == tau::wff_imply) return a.disj(a.neg(x), y);
	if (nt == tau::wff_rimply) return a.disj(a.neg(y), x);
	if (nt == tau::wff_conditional) {
		const auto z = of(2);
		if constexpr (requires { a.ite(x, y, z); }) return a.ite(x, y, z);
		else return a.disj(a.conj(x, y), a.conj(a.neg(x), z));
	}
	const bool same = nt == tau::wff_equiv;
	if constexpr (requires { a.iff(x, y); })
		return same ? a.iff(x, y) : a.neg(a.iff(x, y));
	else {
		const auto not_x = a.neg(x), not_y = a.neg(y);
		return a.disj(a.conj(x, same ? y : not_y),
			a.conj(not_x, same ? not_y : y));
	}
}

// Formulas themselves, with T and F folded under a negation.
template <NodeType node>
struct formula_algebra {
	using tau = tree<node>;
	static tref neg(tref a) {
		const auto& t = tau::get(a);
		return t.equals_T() ? tau::_F() : t.equals_F() ? tau::_T()
			: tau::build_wff_neg(a);
	}
	static tref conj(tref a, tref b) { return tau::build_wff_and(a, b); }
	static tref disj(tref a, tref b) { return tau::build_wff_or(a, b); }
};

/** @internal @copydoc is_cli_cmd @endinternal */
template <NodeType node>
bool is_cli_cmd(tref n) {
	using tau = tree<node>;

	return is<node>(n, {
		tau::quit_cmd,
		tau::version_cmd,
		tau::clear_cmd,
		tau::help_cmd,
		tau::sat_cmd,
		tau::unsat_cmd,
		tau::solve_cmd,
		tau::run_cmd,
		tau::normalize_cmd,
		tau::subst_cmd,
		tau::inst_cmd,
		tau::dnf_cmd,
		tau::cnf_cmd,
		tau::pnf_cmd,
		tau::nnf_cmd,
		tau::mnf_cmd,
		tau::onf_cmd,
		tau::qelim_cmd,
		tau::subformulas_cmd,
		tau::select_cmd,
		tau::get_cmd,
		tau::set_cmd,
		tau::enable_cmd,
		tau::disable_cmd,
		tau::toggle_cmd,
		tau::def_list_cmd,
		tau::def_print_cmd,
		tau::def_rr_cmd,
		tau::def_input_cmd,
		tau::def_output_cmd,
		tau::history_print_cmd,
		tau::history_list_cmd,
		tau::history_store_cmd
	});
}


/// Number of nodes in the subtree rooted at fm (right siblings of fm
/// itself excluded), counted by full pre-order visit; memoized per
/// subtree under TAU_CACHE.
template <NodeType node>
int_t node_count (tref fm) {
#ifdef TAU_CACHE
	using tau = tree<node>;
	using cache_t = std::unordered_map<tref, int_t>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	if (auto it = cache.find(tau::trim_right_sibling(fm)); it != cache.end())
		return it->second;
#endif // TAU_CACHE
	int_t c = 0;
	auto count = [&c](tref) {
		return ++c, true;
	};
	pre_order<node>(fm).visit(count);
#ifdef TAU_CACHE
	return cache.emplace(tau::trim_right_sibling(fm), c).first->second;
#endif // TAU_CACHE
	return c;
}


/// Traversal continuation predicate: descend into a node unless it is a term,
/// so a rewrite visits the formula structure but not inside its atoms.
template <NodeType node>
auto visit_wff = [](tref n) {
	return !tree<node>::get(n).is_term();
};

/** @internal @copydoc is_non_boolean_term @endinternal */
// Arithmetic, shifts, nand/nor/xnor, min/max and width casts are
// non-Boolean. A width cast (`(bv[N]) x`) counts too: its operand and result
// live in different algebras, so Boole-decomposing across it produces a
// mixed-width term no back-end can read.
template <NodeType node>
bool is_non_boolean_term(tref n) {
	using tau = tree<node>;
	const tau& t = tau::get(n);
	if (t.is(tau::bf_add) || t.is(tau::bf_sub) || t.is(tau::bf_mul)
		|| t.is(tau::bf_div) || t.is(tau::bf_mod) || t.is(tau::bf_shr)
			|| t.is(tau::bf_shl) || t.is(tau::bf_nand)
			|| t.is(tau::bf_nor) || t.is(tau::bf_xnor)
			|| t.is(tau::bf_min) || t.is(tau::bf_max)
			|| t.is(tau::bf_cast) || t.is(tau::bf_float_op))
		return true;
	return false;
}

/** @internal @copydoc has_fallback @endinternal */
template <NodeType node>
bool has_fallback (tref n) {
	using tau = tree<node>;
	using tt = tau::traverser;

	auto f = tt(n) | tau::fp_fallback | tt::first | tt::ref;
	return f != nullptr && !tau::get(f).is(tau::first_sym) && !tau::get(f).is(tau::last_sym);
}

/** @internal @copydoc is_equational_assignment @endinternal */
template<NodeType node>
bool is_equational_assignment(tref eq) {
	using tau = tree<node>;
	if (!tau::get(eq).child_is(tau::bf_eq)) return false;
	const tau& t = tau::get(eq)[0];
	if (t[0].child_is(tau::variable)) return true;
	if (t[1].child_is(tau::variable)) return true;
	return false;
}

/** @internal @copydoc is_boolean_operation @endinternal */
template <NodeType node>
bool is_boolean_operation(tref op) {
	using tau = tree<node>;

	const tau& t = tau::get(op);
	if (t.is(tau::bf_and) || t.is(tau::bf_or)
		|| t.is(tau::bf_xor) || t.is(tau::bf_neg)
		|| t.is(tau::bf_fex) || t.is(tau::bf_fall)) return true;
	return false;
}

/** @internal @copydoc is_formula @endinternal */
// An alias of while_is_formula, named for use as a predicate.
template <NodeType node>
inline bool is_formula(tref n) {
	return while_is_formula<node>(n);
}

/** @internal @copydoc while_is_formula @endinternal */
// Visiting continuation predicate (for use with `visit`, `find`,...): true
// for every node that is not a term.
template <NodeType node>
bool while_is_formula(tref n) {
	using tau = tree<node>;

	return !tau::get(n).is_term();
}

/** @internal @copydoc while_is_boolean_operation @endinternal */
template <NodeType node>
bool while_is_boolean_operation(tref n) {
	using tau = tree<node>;

	const tau& t = tau::get(n);
	if (t.is(tau::bf) || t.is(tau::bf_and) || t.is(tau::bf_or)
		|| t.is(tau::bf_xor) || t.is(tau::bf_neg)
		|| t.is(tau::bf_fex) || t.is(tau::bf_fall)) return true;
	return false;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_TREE_QUERIES_TMPL_H__
