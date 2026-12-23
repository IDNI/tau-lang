// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__PROGRAM_SET_TMPL_H__
#define __IDNI__TAU__PROGRAM_SET_TMPL_H__

#include "program_set.h"
#include "backends/bdds/boolean_expr.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "program_set"

namespace idni::tau_lang {

/** @internal @copydoc program_set_expr::literal @endinternal */
template <NodeType node>
program_set_expr<node> program_set_expr<node>::literal(tref spec) {
	program_set_expr e;
	e.op = kind::literal;
	e.spec = spec;
	return e;
}

/** @internal @copydoc program_set_expr::complement @endinternal */
template <NodeType node>
program_set_expr<node> program_set_expr<node>::complement(program_set_expr e) {
	program_set_expr c;
	c.op = kind::complement;
	c.args.push_back(std::move(e));
	return c;
}

/** @internal @copydoc program_set_expr::intersection @endinternal */
template <NodeType node>
program_set_expr<node> program_set_expr<node>::intersection(
	program_set_expr a, program_set_expr b)
{
	program_set_expr c;
	c.op = kind::intersection;
	c.args.push_back(std::move(a));
	c.args.push_back(std::move(b));
	return c;
}

/** @internal @copydoc program_set_expr::set_union @endinternal */
template <NodeType node>
program_set_expr<node> program_set_expr<node>::set_union(
	program_set_expr a, program_set_expr b)
{
	program_set_expr c;
	c.op = kind::set_union;
	c.args.push_back(std::move(a));
	c.args.push_back(std::move(b));
	return c;
}

/** @internal @copydoc program_set_expr::symmetric_difference @endinternal */
template <NodeType node>
program_set_expr<node> program_set_expr<node>::symmetric_difference(
	program_set_expr a, program_set_expr b)
{
	program_set_expr c;
	c.op = kind::symmetric_difference;
	c.args.push_back(std::move(a));
	c.args.push_back(std::move(b));
	return c;
}

namespace program_set_detail {

// A BA element that stands for a specification: the tau algebra.
template <typename T>
concept holds_spec = requires(const T& c) { c.nso_rr.main; c.nso_rr.rec_relations; };

// The main formula of the tau constant @p c, its recurrence relations
// applied (nso_rr_apply), or the term of an expression (tau_ba::term), or
// an error when the relations cannot be applied.
template <NodeType node>
result<tref> spec_of_constant(const typename node::constant& c) {
	result<tref> r;
	tref main = nullptr;
	bool is_spec = false;
	std::optional<result<tref>> applied;
	std::visit([&](const auto& v) {
		using T = std::decay_t<decltype(v)>;
		if constexpr (holds_spec<T>) {
			is_spec = true;
			if (v.term && v.term->get()) main = v.term->get();
			else if (!v.nso_rr.rec_relations.empty()) {
				tau_constant_shift_scope constant_shift(true);
				applied = nso_rr_apply<node>(v.nso_rr);
			}
			else main = v.nso_rr.main ? v.nso_rr.main->get() : nullptr;
		}
	}, c);
	if (!is_spec) return r.with_error(code::invalid_argument,
		"a program-set literal is a constant of type tau");
	if (applied) { TAU_TRY(main, std::move(*applied)); }
	if (!main) return r.with_value(tree<node>::_T());
	return r.with_value(main);
}

// program_set_of_term, for a subterm.
template <NodeType node>
result<program_set_expr<node>> expr_of_term(tref term) {
	using tau = tree<node>;
	using expr = program_set_expr<node>;
	result<expr> r;
	if (!term) return r.with_error(code::invalid_argument,
		messages::invalid_arguments);
	const auto& t = tau::get(term);
	if (!t.is(tau::bf) || !t.has_child())
		return r.with_error(code::invalid_argument,
			"a program-set expression is a term of type tau",
			{{label::value, truncate_for_message(t.to_str())}});
	const auto& c = t[0];
	auto operand = [&](size_t i) { return expr_of_term<node>(c.child(i)); };
	// A connective is read over all its children, since a built tree may
	// hold more than two.
	auto fold = [&](auto combine) -> result<expr> {
		result<expr> r;
		TAU_TRY(expr acc, operand(0));
		for (size_t i = 1; i < c.children_size(); ++i) {
			TAU_TRY(expr next, operand(i));
			acc = combine(std::move(acc), std::move(next));
		}
		return r.with_value(std::move(acc));
	};
	if (c.is(tau::bf_and)) return fold(expr::intersection);
	if (c.is(tau::bf_or)) return fold(expr::set_union);
	if (c.is(tau::bf_neg)) {
		TAU_TRY(expr a, operand(0));
		return r.with_value(expr::complement(std::move(a)));
	}
	if (c.is(tau::bf_xor)) {
		// The symmetric difference is a node of its own, whose operands
		// are held once: the compiler reads it as it is (it would
		// otherwise copy each operand into both sides of
		// `(a & b') | (a' & b)`, and a chain of n terms would grow as
		// 2^n). The expression is a plain tree that builds no node of
		// the tree store, whose polls would reach the limits of the
		// command: check them here, once per level, so that a long
		// chain ends with the limit a user set. The check is not a
		// poll, since there are only a few calls.
		check_limits();
		TAU_TRY(expr a, operand(0));
		TAU_TRY(expr b, operand(1));
		return r.with_value(expr::symmetric_difference(
			std::move(a), std::move(b)));
	}
	if (c.is_ba_constant()) {
		if (!is_spec_type<node>(c.get_ba_type()))
			return r.with_error(code::invalid_argument,
				"a program-set literal is a constant of type tau",
				{{label::value, truncate_for_message(t.to_str())}});
		TAU_TRY(tref spec, spec_of_constant<node>(
			c.get_ba_constant()));
		// an expression element of the tau algebra holds its term
		if (tau::get(spec).is(tau::bf))
			return program_set_of_term<node>(spec);
		return r.with_value(expr::literal(spec));
	}
	if (c.is(tau::bf_t)) return r.with_value(expr::literal(tau::_T()));
	if (c.is(tau::bf_f)) return r.with_value(expr::literal(tau::_F()));
	const std::string e = truncate_for_message(t.to_str());
	for (const std::string& note : { term_word_note(e),
		operator_on_value_note() })
			if (!note.empty()) return r.with_error(code::invalid_argument, note);
	return r.with_error(code::invalid_argument, e + " is no tau constant: a "
		"set of programs is built of constants such as "
		"{G o1[t]:sbf = 0}:tau, and a formula compares values, as in "
		+ (e.size() <= 40 ? e : "x") + " = 0");
}

} // namespace program_set_detail

/** @internal @copydoc program_set_of_term @endinternal */
template <NodeType node>
result<program_set_expr<node>> program_set_of_term(tref term) {
	return program_set_detail::expr_of_term<node>(term);
}

/** @internal @copydoc nnf_program_set @endinternal */
template <NodeType node>
program_set_expr<node> nnf_program_set(const program_set_expr<node>& e) {
	using expr = program_set_expr<node>;
	using kind = typename expr::kind;
	std::function<expr(const expr&, bool)> push = [&](const expr& x,
		bool negate) -> expr
	{
		switch (x.op) {
		case kind::literal:
			return negate ? expr::complement(expr::literal(x.spec))
				: expr::literal(x.spec);
		case kind::complement:
			return push(x.args[0], !negate);
		case kind::intersection:
			return negate
				? expr::set_union(push(x.args[0], true),
					push(x.args[1], true))
				: expr::intersection(push(x.args[0], false),
					push(x.args[1], false));
		case kind::set_union:
			return negate
				? expr::intersection(push(x.args[0], true),
					push(x.args[1], true))
				: expr::set_union(push(x.args[0], false),
					push(x.args[1], false));
		case kind::symmetric_difference:
			// a ^ b' is (a ^ b)': one operand carries the complement
			return expr::symmetric_difference(push(x.args[0], negate),
				push(x.args[1], false));
		}
		return x;
	};
	return push(e, false);
}

/** @internal @copydoc program_set_intersections @endinternal */
template <NodeType node>
std::vector<program_set_expr<node>> program_set_intersections(
	const program_set_expr<node>& e, size_t max)
{
	using expr = program_set_expr<node>;
	using kind = typename expr::kind;
	using parts = std::optional<std::vector<expr>>;
	// The parts of the union and of the intersection of two operands
	// split already, or nullopt past @p max.
	auto join = [&](parts a, parts b) -> parts {
		if (!a || !b || a->size() + b->size() > max) return std::nullopt;
		for (auto& p : *b) a->push_back(std::move(p));
		return a;
	};
	auto meet = [&](const parts& a, const parts& b) -> parts {
		if (!a || !b || a->size() * b->size() > max) return std::nullopt;
		std::vector<expr> out;
		for (const auto& p : *a)
			for (const auto& q : *b)
				out.push_back(expr::intersection(p, q));
		return out;
	};
	// The complements stand at the literals once the expression is in
	// NNF, where De Morgan has turned the complement of a union into an
	// intersection of complements: a complement is never distributed
	// over a union here.
	std::function<parts(const expr&)> split = [&](const expr& x) -> parts {
		switch (x.op) {
		case kind::literal:
		case kind::complement:
			return std::vector<expr>{ x };
		case kind::set_union: {
			parts a = split(x.args[0]);
			if (!a) return std::nullopt;
			return join(std::move(a), split(x.args[1]));
		}
		case kind::intersection: {
			parts a = split(x.args[0]);
			if (!a) return std::nullopt;
			return meet(a, split(x.args[1]));
		}
		case kind::symmetric_difference: {
			// `a ^ b` is `(a & b') | (a' & b)`. Compiled whole, its
			// membership bits put both polarities of every literal into
			// one game, which with a union under `^` gave no verdict in
			// a minute where each part alone takes seconds: the parts are
			// decided alone, as a union's are. The operands are copied
			// into both sides, so a chain passes @p max after a few
			// levels and is compiled whole, in the time of its distinct
			// literals.
			parts a = split(x.args[0]);
			if (!a) return std::nullopt;
			parts b = split(x.args[1]);
			if (!b) return std::nullopt;
			parts na = split(nnf_program_set<node>(
				expr::complement(x.args[0])));
			if (!na) return std::nullopt;
			parts nb = split(nnf_program_set<node>(
				expr::complement(x.args[1])));
			parts left = meet(a, nb);
			if (!left) return std::nullopt;
			return join(std::move(left), meet(na, b));
		}
		}
		return std::nullopt;
	};
	if (parts p = split(nnf_program_set<node>(e))) return std::move(*p);
	return {};
}

namespace program_set_detail {

// For a decision after the whole expression has compiled. Each literal
// contributes its membership bit once per occurrence, and a complement
// toggles the result. Pairs therefore cancel, even across parentheses.
// Keep the order of first occurrence for the remaining literals.
template <NodeType node>
std::optional<program_set_expr<node>> reduce_parity(
	const program_set_expr<node>& e,
	const subtree_unordered_map<node, bool>& fixed)
{
	using expr = program_set_expr<node>;
	using kind = typename expr::kind;
	// An intersection or union preserves equality of either operand.
	// Keep a separate parity count in each: (A ^ A) & A is empty,
	// whereas (A ^ A) | A is A. Never cancel across that boundary.
	if (e.op == kind::literal) return std::nullopt;
	if (e.op == kind::intersection || e.op == kind::set_union) {
		check_limits();
		auto a = reduce_parity<node>(e.args[0], fixed);
		auto b = reduce_parity<node>(e.args[1], fixed);
		if (!a && !b) return std::nullopt;
		auto combine = e.op == kind::intersection
			? expr::intersection : expr::set_union;
		return combine(a ? std::move(*a) : expr(e.args[0]),
			b ? std::move(*b) : expr(e.args[1]));
	}
	// Never substitute in a literal factor itself. In particular the
	// complement of a single literal may supply one of the fixed bits.
	bool negate = false, cancelled = false, saw_xor = false;
	trefs order;
	subtree_unordered_map<node, bool> odd;
	std::vector<const expr*> todo{ &e };
	while (!todo.empty()) {
		poll_limits();
		const auto& x = *todo.back();
		todo.pop_back();
		switch (x.op) {
		case kind::literal: {
			if (auto known = fixed.find(x.spec); known != fixed.end()) {
				negate ^= known->second;
				cancelled = true;
				break;
			}
			auto [it, fresh] = odd.emplace(x.spec, true);
			if (fresh) order.push_back(x.spec);
			else {
				it->second = !it->second;
				cancelled = true;
			}
			break;
		}
		case kind::complement:
			negate = !negate;
			todo.push_back(&x.args[0]);
			break;
		case kind::symmetric_difference:
			saw_xor = true;
			todo.push_back(&x.args[1]);
			todo.push_back(&x.args[0]);
			break;
		default: return std::nullopt;
		}
	}
	if (!saw_xor || !cancelled) return std::nullopt;
	std::optional<expr> out;
	for (tref lit : order) if (odd.at(lit)) {
		if (!out) out = expr::literal(lit);
		else out = expr::symmetric_difference(std::move(*out),
			expr::literal(lit));
	}
	if (!out) return expr::literal(negate ? tree<node>::_T() : tree<node>::_F());
	if (negate) return expr::complement(std::move(*out));
	return out;
}

// A literal required by the outer intersection has a known membership
// bit in every surviving program. Retain each requirement and substitute
// only inside parity expressions. A union supplies no such requirements.
template <NodeType node>
std::optional<program_set_expr<node>> cancel_repeated_literals(
	const program_set_expr<node>& e)
{
	using expr = program_set_expr<node>;
	using kind = typename expr::kind;
	subtree_unordered_map<node, bool> fixed;
	std::vector<const expr*> todo{ &e };
	while (!todo.empty()) {
		poll_limits();
		const auto& x = *todo.back();
		todo.pop_back();
		if (x.op == kind::intersection) {
			todo.push_back(&x.args[0]);
			todo.push_back(&x.args[1]);
		} else if (x.op == kind::literal)
			fixed.emplace(x.spec, true);
		else if (x.op == kind::complement && x.args[0].op == kind::literal)
			fixed.emplace(x.args[0].spec, false);
	}
	return reduce_parity<node>(e, fixed);
}

// The set @p e written with fewer literals, by the laws of Boolean algebras
// alone (boolean_shortener): `a & (a & b)'` is `a & b'`. Nullopt when e
// writes each literal once, or none with fewer is found. The compilation
// adds hidden streams for every literal written, so a literal written twice
// costs a decision twice, and can also cancel.
template <NodeType node>
std::optional<program_set_expr<node>> with_fewer_literals(
	const program_set_expr<node>& e)
{
	using expr = program_set_expr<node>;
	using kind = typename expr::kind;
	boolean_shortener s;
	trefs literals;
	subtree_unordered_map<node, uint32_t> atoms;
	size_t occurrences = 0;
	auto read = [&](const auto& self, const expr& x) -> data_bdd::id {
		if (s.bdd.full) return data_bdd::F;
		switch (x.op) {
		case kind::literal: {
			if (tree<node>::get(x.spec).equals_T()) return data_bdd::T;
			if (tree<node>::get(x.spec).equals_F()) return data_bdd::F;
			++occurrences;
			auto [it, met] = atoms.emplace(x.spec,
				(uint32_t)literals.size());
			if (met) literals.push_back(x.spec);
			return s.bdd.var(it->second);
		}
		case kind::complement: return s.bdd.neg(self(self, x.args[0]));
		default: break;
		}
		const auto a = self(self, x.args[0]), b = self(self, x.args[1]);
		return x.op == kind::intersection ? s.bdd.conj(a, b)
			: x.op == kind::set_union ? s.bdd.disj(a, b)
			: s.bdd.exor(a, b);
	};
	const auto f = read(read, e);
	if (occurrences <= literals.size()) return std::nullopt;
	auto fewer = s.shorter(f, occurrences);
	if (!fewer) return std::nullopt;
	auto write = [&](const auto& self, const boolean_expr& x) -> expr {
		switch (x.op) {
		case boolean_expr::kind::zero:
			return expr::literal(tree<node>::_F());
		case boolean_expr::kind::one:
			return expr::literal(tree<node>::_T());
		case boolean_expr::kind::atom:
			return expr::literal(literals[x.atom]);
		case boolean_expr::kind::negation:
			return expr::complement(self(self, x.args[0]));
		case boolean_expr::kind::conjunction:
			return expr::intersection(self(self, x.args[0]),
				self(self, x.args[1]));
		default: return expr::set_union(self(self, x.args[0]),
				self(self, x.args[1]));
		}
	};
	return write(write, *fewer);
}

// The most complemented literals one intersection holds, with the
// complements pushed to the literals: of @p e (first) and of its
// complement (second). A symmetric difference counts as its expansion
// `(a & b') | (a' & b)`, its complement as `(a & b) | (a' & b')`. The count
// may exceed what a decision needs (an intersection that holds F counts
// too): it only sizes the fresh inputs of compile_program_set, and more of
// them change no answer, as every program may read every input.
template <NodeType node>
std::pair<size_t, size_t> complements_in_intersection(
	const program_set_expr<node>& e)
{
	using kind = typename program_set_expr<node>::kind;
	switch (e.op) {
	case kind::literal: return { 0, 1 };
	case kind::complement: {
		auto a = complements_in_intersection<node>(e.args[0]);
		return { a.second, a.first };
	}
	case kind::intersection: {
		auto a = complements_in_intersection<node>(e.args[0]);
		auto b = complements_in_intersection<node>(e.args[1]);
		return { a.first + b.first, std::max(a.second, b.second) };
	}
	case kind::set_union: {
		auto a = complements_in_intersection<node>(e.args[0]);
		auto b = complements_in_intersection<node>(e.args[1]);
		return { std::max(a.first, b.first), a.second + b.second };
	}
	case kind::symmetric_difference: {
		auto a = complements_in_intersection<node>(e.args[0]);
		auto b = complements_in_intersection<node>(e.args[1]);
		return { std::max(a.first + b.second, a.second + b.first),
			std::max(a.first + b.first, a.second + b.second) };
	}
	}
	return { 0, 0 };
}

// The distinct literals of @p e, added to @p out.
template <NodeType node>
void distinct_literals(const program_set_expr<node>& e, std::set<tref>& out) {
	if (e.op == program_set_expr<node>::kind::literal)
		out.insert(e.spec);
	else for (const auto& a : e.args) distinct_literals<node>(a, out);
}

// Whether the literals prepared now are the formula of a constant of type
// tau under its zero test, which reads a stream at a fixed step before step
// 0 as a value of the past the system chooses (README "Pointwise revision
// details"). The condition of such a constant on its uninterpreted
// constants (tau_zero_condition) decides it as the literal of a set of
// programs; that literal keeps the reading of the zero test, and is not
// refused as one that a program plays from step 0 (prepare_literal).
// Every decision of a value of type tau sets it (floating_literals_scope),
// `realizable x` as `x != 0` does.
inline thread_local bool zero_test_literal = false;

// The extent of a decision of a value of type tau, whose literals are read
// as a constant of type tau is under its zero test: a stream read at a
// fixed step before step 0 is a value of the past the system chooses once,
// not a read the compilation refuses (zero_test_literal, prepare_literal):
// values of type tau float. A specification is anchored at step 0, and
// the operands of `A ||| B` are refused such a read before they become
// constants (desugar_semantic_operators).
struct floating_literals_scope {
	bool saved;
	explicit floating_literals_scope(bool on = true) : saved(std::exchange(
		zero_test_literal, on)) {}
	~floating_literals_scope() {
		zero_test_literal = saved;
	}
	floating_literals_scope(const floating_literals_scope&) = delete;
	floating_literals_scope& operator=(
		const floating_literals_scope&) = delete;
};

// The verdicts of compiled formulas that a decision of a set of programs may
// reuse and leaves behind, for a reader of the verdict alone. The reader keeps
// them: it knows how long its questions come back.
struct set_verdict_memo {
	std::function<std::optional<bool>(tref)> find;
	std::function<void(tref, bool)> store;
};

// The memo of the decision in progress on this thread, null for one that
// remembers nothing. A decision that has more to say than its verdict, a
// strategy, a warning or a check, does not use it
// (api::program_set_realizable).
inline thread_local const set_verdict_memo* set_verdicts = nullptr;

// The extent of a decision with the memo @p memo, null for none.
struct set_verdict_memo_scope {
	const set_verdict_memo* saved;
	explicit set_verdict_memo_scope(const set_verdict_memo* memo)
		: saved(std::exchange(set_verdicts, memo)) {}
	~set_verdict_memo_scope() { set_verdicts = saved; }
	set_verdict_memo_scope(const set_verdict_memo_scope&) = delete;
	set_verdict_memo_scope& operator=(
		const set_verdict_memo_scope&) = delete;
};

// Debug counter: the parts of set expressions whose compiled formula was
// decided, not found in a memo.
inline size_t set_parts_decided = 0;

// @p fm, the compilation of an expression that a program plays from step 0,
// with each read of a stream before step 0 as a hidden uninterpreted constant
// `<:_w_ps_d_<k>_<x>>` (is_hidden_prediction_constant_name), x read k steps
// before step 0. No run plays such a step: the value is the program's, chosen
// once, before the first input, as that of a constant is, and one for all the
// literals. As it is while the literals float (zero_test_literal), unless
// @p floating_too: the decision of a compiled expression reads the fixed steps
// themselves, and an update finds there the values the run played.
template <NodeType node>
tref past_as_constants(tref fm, bool floating_too = false) {
	using tau = tree<node>;
	if (!fm || (zero_test_literal && !floating_too)) return fm;
	subtree_map<node, tref> constants;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (!is_io_initial<node>(v) || get_io_time_point<node>(v) >= 0
			|| constants.contains(v)) continue;
		// the variable of the constant takes the place of the variable of
		// the stream, inside the bf around it
		constants.emplace(v, tau::get(tau::build_bf_uconst("", "_w_ps_d_"
			+ std::to_string(-int64_t{ get_io_time_point<node>(v) })
			+ "_" + get_var_name<node>(v),
			tau::get(v).get_ba_type())).first());
	}
	return constants.empty() ? fm : rewriter::replace<node>(fm, constants);
}

// The literal @p spec with its calls of the session's definitions expanded
// (apply_defs_to_spec), or the error of a call no definition applies to.
// Its own definitions were applied when it was read (spec_of_constant).
// The compilation reads the expanded literal: the inputs a complement
// predicts, the parameters, the warm-up and the refusals below see the
// streams and constants of the definitions.
template <NodeType node>
result<tref> expand_literal(tref spec) {
	using tau = tree<node>;
	result<tref> r;
	if (!spec) return r.with_error(code::invalid_argument,
		messages::invalid_arguments);
	if (!tau::get(spec).is(tau::wff))
		return r.with_error(code::invalid_argument,
			"a program-set literal is a specification",
			{{label::value, truncate_for_message(tau::get(spec).to_str())}});
	if (!tau::get(spec).find_top(is<node, tau::ref>))
		return r.with_value(spec);
	// An indexed definition reaches its base case only when the hooks fold
	// the offset of each call (is_tau_closed).
	use_hooks_guard<node> hooks_on(true);
	// the bodies read ahead as the constant does (apply_defs_to_constant)
	tau_constant_shift_scope constant_shift(true);
	TAU_TRY(spec, apply_defs_to_spec<node>(spec));
	if (tref ref = tau::get(spec).find_top(is<node, tau::ref>))
		return r.with_error(code::not_found, "unresolved function or "
			"predicate symbol: no definition applies to it",
			{{label::value, truncate_for_message(TAU_TO_STR(ref))}});
	return applied_bodies_typed<node>(spec);
}

// The literal @p spec prepared as a specification is for a decision, or
// the error of a refused one. With @p in_run it is an operand of a run's update,
// which has no step 0 of its own: at its first steps it reads the steps the run
// played before, as an update that is one literal does, so `{A} | {A}` is the
// update `{A}`.
template <NodeType node>
result<tref> prepare_literal(tref spec, const bool in_run = false) {
	using tau = tree<node>;
	result<tref> r;
	TAU_TRY(spec, expand_literal<node>(spec));
	auto refuse = [&](std::string_view what) {
		return r.with_error(code::unsupported_operation,
			std::string("a program-set literal is a plain specification; "
				"this one holds ") + std::string(what),
			{{label::value, truncate_for_message(tau::get(spec).to_str())}});
	};
	// A constant of type tau the literal holds, a quotation inside the
	// quotation, is a value: the literal compares a stream with it as a
	// specification does, and the decision of the compiled specification
	// reads it as there. Its streams are the same streams as everywhere
	// (an update names the streams of the specification it revises); no
	// walk below looks inside a constant, which is compared as written.
	if (has_program_set_stream<node>(spec))
		return refuse("a hidden stream of a program-set expression");
	// A program of the set plays the literal from step 0, so the literal
	// is anchored there, as a specification is, and a read at a fixed step
	// before step 0 is refused as there (stream_before_start_message): no
	// program plays that step. The emptiness of a set is no zero test of a
	// constant of type tau, whose past the system chooses: such a test
	// keeps its reading (zero_test_literal).
	for (tref v : tau::get(spec).select_top(is_child<node, tau::io_var>))
		if (!zero_test_literal && !in_run && is_io_initial<node>(v)
			&& get_io_time_point<node>(v) < 0)
			return r.with_error(code::unsupported_operation, "a "
				+ std::string(messages::
					program_set_literal_before_start_refused)
				+ ": the stream position "
				+ tau::get(v).to_str() + " is before step 0, which no "
				"run plays", {{label::value, truncate_for_message(
					tau::get(spec).to_str())}});
	tref prepared = unnest_nested_always<node>(spec);
	TAU_TRY(prepared, scope_temporal_layer<node>(prepared));
	if (in_run) {
		TAU_TRY(prepared, shift_forward_references<node>(prepared));
		return r.with_value(prepared);
	}
	// A quantifier around a temporal operator has no value at one step, and
	// a literal that reads back has its first steps written out one by one.
	// The normal form is without the quantifier where the type has finitely
	// many values or the quantifier moves inward; tau_ba::is_zero reads the
	// constant alone by its normal form too.
	if (!ltl_finite_reading() && body_max_lookback<node>(prepared) > 0
		&& tau::get(prepared).find_top(is_quantifier_over_time<node>))
	{
		TAU_TRY(prepared, normalizer<node>(prepared));
	}
	// A read before step 0 is the value of the past there, one for all the
	// literals of the expression (constant_at_step_zero).
	TAU_TRY(prepared, constant_at_step_zero<node>(prepared));
	TAU_TRY(prepared, shift_forward_references<node>(prepared));
	return r.with_value(prepared);
}

// The input streams of @p fm, name and type id, appended to @p inputs in
// the order they are first met. A stream has one type in a specification:
// an input met again with another type is a type error, not a second
// stream of the same name nor the first type kept for both.
template <NodeType node>
result<void> collect_inputs(tref fm,
	std::vector<std::pair<std::string, size_t>>& inputs)
{
	using tau = tree<node>;
	result<void> r;
	for (tref v : tau::get(fm).select_all(is_child<node, tau::io_var>)) {
		tref iov = tau::trim(v);
		if (io_var_direction<node>(iov) != 1) continue;
		std::string name = get_var_name<node>(iov);
		const size_t type = tau::get(v).get_ba_type();
		auto met = std::ranges::find_if(inputs, [&](const auto& p) {
			return p.first == name; });
		if (met == inputs.end()) {
			inputs.emplace_back(name, type);
			continue;
		}
		if (!type || !met->second || type == met->second) continue;
		auto type_name = [](size_t t) {
			auto n = get_ba_type_name<node>(t);
			return n.has_value() ? n.value() : std::string("?");
		};
		return r.with_error(code::type_error, "Incompatible type "
			"information in " + name + ", expected "
			+ type_name(met->second) + ", found " + type_name(type));
	}
	return r;
}

// Whether @p n is an uninterpreted constant as a literal holds it: a `bf`
// over a variable named by a uconst_name.
template <NodeType node>
bool is_parameter_constant(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::bf) && t.child_is(tau::variable)
		&& tau::get(tau::trim(n)).child_is(tau::uconst_name);
}

// The parameters of @p fm (is_parameter_constant), appended to @p params
// in the order they are first met; one entry per name and type. The type is
// part of the constant (`<:c>:sbf` and `<:c>:bv[8]` are different variables),
// so a name met at two types is two parameters, each with its own value.
template <NodeType node>
void collect_parameters(tref fm,
	std::vector<program_set_parameter<node>>& params)
{
	using tau = tree<node>;
	for (tref c : tau::get(fm).select_all(is_parameter_constant<node>)) {
		tref var = tau::trim(c);
		std::string name = tau::get(tau::trim(var)).get_string();
		size_t type = tau::get(var).get_ba_type();
		if (std::ranges::none_of(params, [&](const auto& p) {
			return p.name == name && p.type == type; }))
			params.push_back({ name, type, c });
	}
}

// The variable of a value key: the key itself, or the variable under a
// `bf` (program_set_parameter::constant, build_bf_uconst).
template <NodeType node>
tref value_key_variable(tref key) {
	using tau = tree<node>;
	return tau::get(key).is(tau::bf) && tau::get(key).has_child()
		? tau::trim(key) : key;
}

// The top-level conjuncts of @p fm.
template <NodeType node>
void split_clauses(tref fm, trefs& out) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.child_is(tau::wff_and)) {
		for (tref c : t[0].get_children()) split_clauses<node>(c, out);
	} else out.push_back(fm);
}

// The body of @p clause when it is an `always`, a statement of the always
// part of its specification; nullptr otherwise. A parenthesis around the
// statement is read through.
template <NodeType node>
tref always_clause_body(tref clause) {
	using tau = tree<node>;
	while (tau::get(clause).child_is(tau::wff_parenthesis))
		clause = tau::get(clause)[0].first();
	const auto& t = tau::get(clause);
	return t.child_is(tau::wff_always) ? t[0].first() : nullptr;
}

// The body of @p clause when it is an `always` with no temporal operator
// inside; nullptr otherwise.
template <NodeType node>
tref always_part_body(tref clause) {
	using tau = tree<node>;
	tref body = always_clause_body<node>(clause);
	return body && !tau::get(body).find_top(is_temporal_quantifier<node>)
		? body : nullptr;
}

// Whether @p clause is an `always` (a parenthesis around it read through),
// whatever its body holds.
template <NodeType node>
bool is_always_clause(tref clause) {
	using tau = tree<node>;
	while (tau::get(clause).child_is(tau::wff_parenthesis))
		clause = tau::get(clause)[0].first();
	return tau::get(clause).child_is(tau::wff_always);
}

// The start of the always part of the prepared literal @p spec: the
// deepest lookback among its statements, which a decision merges into
// one clause. An `always` with a temporal operator in its body (`always
// sometimes o1[t-1] = 1`) is a statement of that part as well: the
// decision starts the part at the lookback of the whole clause
// (always_part_start). Counting it here keeps the start the delay
// (delay_always_part) aims at the one the decision gives the literal.
template <NodeType node>
int_t always_part_lookback(tref spec) {
	trefs clauses;
	split_clauses<node>(spec, clauses);
	int_t l = 0;
	for (tref c : clauses)
		if (tref b = always_part_body<node>(c))
			l = std::max(l, body_max_lookback<node>(b));
		else if (is_always_clause<node>(c))
			l = std::max(l, body_max_lookback<node>(c));
	return l;
}

// The prepared literal @p spec with each statement of its always part
// read at the step and at the 1..d previous ones (delay_part): the part
// then reads lookback d deeper and starts d steps later, where its copies
// reach back to the steps the written part started at. The decision
// merges the always parts of the literals into one clause with one start,
// and so written each literal keeps its own. A statement with a temporal
// operator is delayed as well: its copy at the j-th previous step is the
// statement translated j steps back in time, which asks at a step what the
// statement asked j steps earlier. Left as written it would start at the
// shared start and drop the steps before it, so that a literal with a
// deeper lookback beside it would widen the set of the literal.
template <NodeType node>
tref delay_always_part(tref spec, int_t d) {
	using tau = tree<node>;
	if (d <= 0) return spec;
	// the written literals must reach the decision procedures unfolded
	use_hooks_guard<node> hooks_off(false);
	trefs clauses;
	split_clauses<node>(spec, clauses);
	tref out = nullptr;
	for (tref c : clauses) {
		tref n = c;
		tref b = always_clause_body<node>(c);
		// a time translation moves every operator in the body alike
		// (delay_part)
		if (b) {
			tref body = b;
			// a since or a trigger keeps to the steps it read before
			const std::string tvar = relative_time_variable<node>(b);
			for (int_t j = 1; j <= d; ++j)
				body = tau::build_wff_and(body, keep_past_ranges<node>(
					delay_part<node>(b, j), j, tvar));
			n = tau::build_wff_always(body);
		}
		out = out ? tau::build_wff_and(out, n) : n;
	}
	return out;
}

// Whether @p fm holds an `always` outside every temporal operator: a
// statement a decision merges into the always part of the clause it sits
// in.
template <NodeType node>
bool has_always_outside_temporal(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (!t.is(tau::wff) || !t.has_child()) return false;
	if (t.child_is(tau::wff_always)) return true;
	if (is_child_temporal_quantifier<node>(fm)) return false;
	for (tref c : t[0].get_children())
		if (has_always_outside_temporal<node>(c)) return true;
	return false;
}

// @p fm with each `always φ` outside every temporal operator written as
// `φ W F`. A decision merges the always statements of a clause into one
// always part that starts at the deepest lookback among them, while a
// weak until is a clause of its own and starts at its own lookback: over
// finite traces that is the only way to keep a statement's start, since a
// trace may end before the start of the part, where the part asks
// nothing (README "Finite traces (LTLf)").
template <NodeType node>
tref always_as_own_clause(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (!t.is(tau::wff) || !t.has_child()) return fm;
	if (t.child_is(tau::wff_always))
		return tau::build_wff_weak_until(t[0].first(), tau::_F());
	if (is_child_temporal_quantifier<node>(fm)) return fm;
	const node op = t[0].value;
	trefs ch = t[0].get_children();
	bool changed = false;
	for (tref& c : ch) {
		tref x = always_as_own_clause<node>(c);
		if (x != c) {
			c = x;
			changed = true;
		}
	}
	if (!changed) return fm;
	return tau::get(tau::wff, tau::get(op, ch));
}

// The prepared literal @p spec in negation normal form, where a negated
// sometimes is the always statement it means, with its always part, the
// conjunction of the bodies of its top-level always statements, written
// as one weak until `(φ1 && … && φn) W F` (always_as_own_clause): the
// part keeps the start of the literal, its deepest lookback, whatever the
// starts of the statements beside it in the expression. nullptr when
// another top-level conjunct holds an always statement outside every
// temporal operator (a disjunction of always statements): the start of
// such a statement depends on the clause of the normal form it ends up
// in, which no rewrite of the literal keeps.
template <NodeType node>
tref always_part_as_own_clause(tref spec) {
	using tau = tree<node>;
	tref nnf = to_nnf<node>(spec);
	trefs clauses;
	split_clauses<node>(nnf, clauses);
	tref part = nullptr, rest = nullptr;
	for (tref c : clauses) {
		if (tref b = always_clause_body<node>(c)) {
			part = part ? tau::build_wff_and(part, b) : b;
			continue;
		}
		if (has_always_outside_temporal<node>(c)) return nullptr;
		rest = rest ? tau::build_wff_and(rest, c) : c;
	}
	if (!part) return nnf;
	tref w = tau::build_wff_weak_until(part, tau::_F());
	return rest ? tau::build_wff_and(rest, w) : w;
}

// Adds to @p out the starts of the always statements of the complement of
// the prepared literal @p spec over finite traces (compiler::complemented):
// the lookback of each of its top-level conjuncts that is no always
// statement, whose negation is one or holds one.
template <NodeType node>
void complement_always_starts(tref spec, std::set<int_t>& out) {
	trefs clauses;
	split_clauses<node>(spec, clauses);
	for (tref c : clauses)
		if (!is_always_clause<node>(c))
			out.insert(body_max_lookback<node>(c));
}

// Adds to @p out the lookback of each statement of @p fm, in negation
// normal form, that a decision puts in the always part of its clause: an
// always statement, or a conjunct without a temporal operator, outside
// every temporal operator.
template <NodeType node>
void always_part_lookbacks(tref fm, std::set<int_t>& out) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (!t.is(tau::wff) || !t.has_child()) return;
	if (!t.find_top(is_temporal_quantifier<node>)) {
		out.insert(body_max_lookback<node>(fm));
		return;
	}
	if (t.child_is(tau::wff_always)) {
		out.insert(body_max_lookback<node>(t[0].first()));
		return;
	}
	if (is_child_temporal_quantifier<node>(fm)) return;
	for (tref c : t[0].get_children())
		always_part_lookbacks<node>(c, out);
}

// Whether @p fm, in negation normal form, is a clause of its own for a
// decision, which starts at its own lookback: a sometimes, until, release
// or weak until, or a conjunction or disjunction of them.
template <NodeType node>
bool is_own_clause(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (!t.is(tau::wff) || !t.has_child()) return false;
	if (t.child_is(tau::wff_parenthesis))
		return is_own_clause<node>(t[0].first());
	if (t.child_is(tau::wff_sometimes) || t.child_is(tau::wff_until)
		|| t.child_is(tau::wff_release)
		|| t.child_is(tau::wff_weak_until)) return true;
	if (!t.child_is(tau::wff_and) && !t.child_is(tau::wff_or)) return false;
	for (tref c : t[0].get_children())
		if (!is_own_clause<node>(c)) return false;
	return true;
}

// A since or a trigger at the root of a clause that reads no earlier step is
// asked at step 0 alone. The conjunct @p c, when it is one, as a clause of its
// own that says so, `([t != 0] || c) W F`, whose start is no other statement's;
// else nullptr.
template <NodeType node>
tref past_as_own_clause(tref c) {
	using tau = tree<node>;
	while (tau::get(c).child_is(tau::wff_parenthesis))
		c = tau::get(c)[0].first();
	const auto& t = tau::get(c);
	if ((!t.child_is(tau::wff_since) && !t.child_is(tau::wff_trigger))
		|| body_max_lookback<node>(c) > 0) return nullptr;
	return tau::build_wff_weak_until(tau::build_wff_or(
		tau::build_wff_ctn_neq(tau::get(tau::ctnvar,
			relative_time_variable<node>(c)),
			tau::get_num(size_t{0})), c), tau::_F());
}

// The formula @p fm of a constant of type tau, in negation normal form,
// with the always part of each of its clauses, the always statements and
// the conjuncts without a temporal operator, written as one weak until
// `(φ1 && … && φn) W F` (always_as_own_clause): each part keeps the start
// it has in @p fm, its deepest lookback, beside the statements of another
// operand of a conjunction over finite traces. A disjunction is read by
// its operands, each a clause. A past operator at the root of one that reads
// no earlier step is one too (past_as_own_clause). nullptr when a conjunct is
// of another kind (another past operator at the root, a disjunction of always
// statements, a quantifier over one), whose start depends on the clause it
// ends up in.
template <NodeType node>
tref always_parts_as_own_clauses(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (!t.is(tau::wff) || !t.has_child()) return nullptr;
	if (t.child_is(tau::wff_parenthesis))
		return always_parts_as_own_clauses<node>(t[0].first());
	if (!t.find_top(is_temporal_quantifier<node>))
		return tau::build_wff_weak_until(fm, tau::_F());
	if (t.child_is(tau::wff_or)) {
		tref out = nullptr;
		for (tref c : t[0].get_children()) {
			if (!tau::get(c).find_top(is_temporal_quantifier<node>))
				return nullptr;
			tref x = always_parts_as_own_clauses<node>(c);
			if (!x) return nullptr;
			out = out ? tau::build_wff_or(out, x) : x;
		}
		return out;
	}
	trefs clauses;
	split_clauses<node>(fm, clauses);
	tref part = nullptr, rest = nullptr;
	bool past = false;
	for (tref c : clauses) {
		if (tref own = past_as_own_clause<node>(c)) {
			c = own;
			past = true;
		}
		tref b = always_clause_body<node>(c);
		if (!b && !tau::get(c).find_top(is_temporal_quantifier<node>))
			b = c;
		if (b) {
			part = part ? tau::build_wff_and(part, b) : b;
			continue;
		}
		if (!is_own_clause<node>(c)) return nullptr;
		rest = rest ? tau::build_wff_and(rest, c) : c;
	}
	if (!part) return past ? rest : fm;
	tref w = tau::build_wff_weak_until(part, tau::_F());
	return rest ? tau::build_wff_and(rest, w) : w;
}

// The prepared literal @p spec as a decision reads it: its temporal layer
// in disjunctive normal form with the always statements of each clause
// merged (temporal_layer_to_dnf, merge_clause_always_statements), and the
// always part of each clause written as one weak until
// (always_parts_as_own_clauses). Its negation then holds one sometimes
// statement for each part, which starts where the part did, at its deepest
// lookback, as in the decision's negation of the literal alone, which
// merges before it negates. A negation normal form alone splits the part:
// `!(G a && G b)` is `F !a || F !b`, whose `F !a` starts at the lookback of
// `a` alone, so `{o1[t] = 0 && o2[t] = o2[t-1]}' & {o1[t] = 0 && o2[t] =
// o2[t-1]}` would hold a program that outputs 1 at step 0. nullptr when the
// normal form fails or a clause holds a conjunct of another kind (a past
// operator at its root that reads an earlier step, a quantifier, a disjunct
// without a temporal operator).
template <NodeType node>
tref clauses_as_own_clauses(tref spec) {
	auto d = temporal_layer_to_dnf<node>(spec, true);
	if (!d.has_value()) return nullptr;
	return always_parts_as_own_clauses<node>(
		merge_clause_always_statements<node>(d.value()));
}

// Whether a literal of @p e reads a stream at a relative offset: only then
// can the statements of its literals start at different steps.
template <NodeType node>
bool literals_read_back(const program_set_expr<node>& e) {
	if (e.op == program_set_expr<node>::kind::literal)
		return body_max_lookback<node>(e.spec) > 0;
	return std::ranges::any_of(e.args, [](const auto& a) {
		return literals_read_back<node>(a); });
}

// A distinct literal of an expression with a symmetric difference, and the
// polarities its occurrences are read in: positive when the program has to be
// in it, complemented when it has to be outside it.
template <NodeType node>
struct literal_use {
	tref spec = nullptr;
	bool pos = false;
	bool neg = false;
};

// Whether @p e holds a symmetric difference.
template <NodeType node>
bool has_symmetric_difference(const program_set_expr<node>& e) {
	if (e.op == program_set_expr<node>::kind::symmetric_difference)
		return true;
	return std::ranges::any_of(e.args, [](const auto& a) {
		return has_symmetric_difference<node>(a); });
}

// Appends to @p uses the distinct literals of @p e in the order they are
// first met, with the polarities @p pos and @p neg of the node: a
// complement swaps them, and both operands of a symmetric difference are
// read in both, since it holds a program in one of them and outside the
// other.
template <NodeType node>
void collect_literal_uses(const program_set_expr<node>& e, bool pos, bool neg,
	std::vector<literal_use<node>>& uses)
{
	using kind = typename program_set_expr<node>::kind;
	if (!pos && !neg) return;
	switch (e.op) {
	case kind::literal: {
		auto it = std::ranges::find_if(uses, [&](const auto& u) {
			return u.spec == e.spec; });
		if (it == uses.end()) {
			uses.push_back({ e.spec });
			it = std::prev(uses.end());
		}
		it->pos = it->pos || pos;
		it->neg = it->neg || neg;
		return;
	}
	case kind::complement:
		collect_literal_uses<node>(e.args[0], neg, pos, uses);
		return;
	case kind::intersection:
	case kind::set_union:
		for (const auto& a : e.args)
			collect_literal_uses<node>(a, pos, neg, uses);
		return;
	case kind::symmetric_difference:
		for (const auto& a : e.args)
			collect_literal_uses<node>(a, true, true, uses);
		return;
	}
}

// Compiles an expression in negation normal form into one specification
// over the visible streams and the hidden ones (compile_program_set).
template <NodeType node>
struct compiler {
	using tau = tree<node>;
	using expr = program_set_expr<node>;
	using kind = typename expr::kind;

	program_set_compiled<node>& out;
	// The deepest start of an always part among the positive literals:
	// every always part of the compiled specification starts there. 0 when
	// all start at one step anyway (compile_program_set, one_start).
	int_t start = 0;
	size_t next = 0;
	// Over finite traces, when the literals read back: each literal keeps
	// its start as a clause of its own (always_part_as_own_clause), and so
	// does each always statement of a complement (complemented), where
	// the delay to `start` would leave a trace that ends before it free.
	bool own_clauses = false;
	// When the literals read back, over infinite traces as well: each
	// always statement of the negation of a complemented literal as a
	// clause of its own (complemented). The negation holds an always
	// statement for each sometimes statement of the literal, which the
	// delay of the positive literals (delay_always_part) does not reach:
	// merged into the always part of its clause, it would start at
	// `start`, not where the sometimes started, and leave the steps before
	// it free (`{sometimes o = 0}' & {sometimes o = 0}` beside a literal
	// that reads back was nonempty).
	bool own_complements = false;
	// A literal whose starts the compilation cannot keep (complemented,
	// positive under own_clauses): the compilation is refused, naming it.
	tref refused = nullptr;

	std::string fresh() { return "w_ps" + std::to_string(next++); }

	// The positive literal @p spec, its always part started at `start`.
	tref positive(tref spec) {
		if (own_clauses) {
			tref own = always_part_as_own_clause<node>(spec);
			if (!own) refused = spec;
			return own ? own : spec;
		}
		return delay_always_part<node>(spec,
			start - always_part_lookback<node>(spec));
	}

	// The negation of the literal @p spec: the input-free complement, and
	// what a complement asks on the input path its predictions name
	// (negative). With own_clauses or own_complements it is put in
	// negation normal form, where the negation of each sometimes statement
	// of the literal is an always statement, written as a clause of its
	// own: it starts where that sometimes started, as the complement of
	// the set asks, and not with the always part of the statements beside
	// it. The always part of the literal is a clause of its own first, so
	// that its negation starts where the part did: over finite traces its
	// one always part (always_part_as_own_clause), over infinite ones the
	// always part of each clause of its normal form, as the decision
	// merges them (clauses_as_own_clauses). A literal over infinite traces
	// of another form is negated as it is, which the decision reads right
	// while the negation holds no always statement outside a temporal
	// operator; one that holds one is refused.
	tref complemented(tref spec) {
		if (!own_clauses) {
			tref neg = tau::build_wff_neg(spec);
			if (!own_complements) return neg;
			if (tref own = clauses_as_own_clauses<node>(spec))
				return always_as_own_clause<node>(
					to_nnf<node>(tau::build_wff_neg(own)));
			if (has_always_outside_temporal<node>(to_nnf<node>(neg)))
				refused = spec;
			return neg;
		}
		tref own = always_part_as_own_clause<node>(spec);
		if (!own) {
			refused = spec;
			return tau::build_wff_neg(spec);
		}
		return always_as_own_clause<node>(
			to_nnf<node>(tau::build_wff_neg(own)));
	}

	// The plain Boolean combination of the literals: the input-free case.
	tref plain(const expr& e) {
		switch (e.op) {
		case kind::literal: return positive(e.spec);
		case kind::complement: return complemented(e.args[0].spec);
		case kind::intersection:
			return tau::build_wff_and(plain(e.args[0]), plain(e.args[1]));
		case kind::set_union:
			return tau::build_wff_or(plain(e.args[0]), plain(e.args[1]));
		// an expression with one is compiled by plain_pair
		case kind::symmetric_difference: return nullptr;
		}
		return nullptr;
	}

	// The clause of the complemented literal @p spec, of warm-up l: the
	// guard `always (x[t] = z[t-1] && … && x[t-l] = z[t-l-1])` starts at
	// step l with the literal and reaches back to the first input, so
	// every step from 0 on follows the prediction; a relative step is read
	// under a temporal operator only.
	tref negative(tref spec) {
		const std::string n = fresh();
		const int_t l = body_max_lookback<node>(spec);
		program_set_negative<node> neg{ spec, l, {} };
		tref follow = nullptr;
		auto conj = [](tref acc, tref x) {
			return acc ? tau::build_wff_and(acc, x) : x; };
		for (const auto& [x, type] : out.inputs) {
			const std::string z = n + "_d_" + x;
			neg.predictions.push_back(z);
			out.hidden.emplace_back(z, type);
			tref xname = tau::build_var_name(x);
			for (int_t j = 0; j <= l; ++j)
				follow = conj(follow, tau::build_bf_eq(j == 0
					? build_in_var_at_t<node>(xname, type)
					: build_in_var_at_t_minus<node>(xname, (size_t)j, type),
					build_out_var_at_t_minus<node>(z, (size_t)j + 1, type)));
		}
		neg.guard = tau::build_wff_always(follow);
		tref guard = neg.guard;
		out.negatives.push_back(std::move(neg));
		return tau::build_wff_imply(guard, complemented(spec));
	}

	// The constancy of the hidden stream @p b of type @p type: a statement
	// of the always part, so it is written back to `start` like a literal.
	tref constancy(const std::string& b, size_t type) {
		tref bname = tau::build_var_name(b);
		tref constant = tau::build_bf_eq(
			build_out_var_at_t<node>(bname, type),
			build_out_var_at_t_minus<node>(b, 1, type));
		for (int_t j = 1; j <= start; ++j)
			constant = tau::build_wff_and(constant, tau::build_bf_eq(
				build_out_var_at_t_minus<node>(b, (size_t)j, type),
				build_out_var_at_t_minus<node>(b, (size_t)j + 1, type)));
		return tau::build_wff_always(constant);
	}

	// The clauses of a union: a selector constant from before step 0
	// chooses the operand whose clauses hold. Its constancy is a statement
	// of the always part, so it is written back to `start` like a literal.
	tref set_union(const expr& e) {
		const std::string b = fresh() + "_b";
		const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
		out.selectors.push_back(b);
		out.hidden.emplace_back(b, type);
		tref b_prev = build_out_var_at_t_minus<node>(b, 1, type);
		tref fm = constancy(b, type);
		// `always (b[t-1] = 0)` is `b = 0`, b being constant, and keeps
		// the relative step under a temporal operator.
		for (size_t i = 0; i < 2; ++i) {
			tref sel = tau::build_wff_always(i == 0
				? tau::build_bf_eq_0(b_prev) : tau::build_bf_neq_0(b_prev));
			trefs clauses;
			split_clauses<node>(emit(e.args[i]), clauses);
			for (tref c : clauses)
				fm = tau::build_wff_and(fm,
					tau::build_wff_imply(sel, c));
		}
		return fm;
	}

	// The two readings of a node of the input-free case: the programs in
	// it, and the programs outside it, each built once.
	struct polar { tref pos; tref neg; };

	// The plain Boolean combination of the literals of an expression with
	// a symmetric difference. A node is read in both polarities, so that
	// the operands of `a ^ b = (a & b') | (a' & b)` are built once and
	// shared, where expanding them would copy each into both sides. The
	// readings are those of plain() on the normal form.
	polar plain_pair(const expr& e) {
		switch (e.op) {
		case kind::literal:
			return { positive(e.spec), complemented(e.spec) };
		case kind::complement: {
			polar a = plain_pair(e.args[0]);
			return { a.neg, a.pos };
		}
		case kind::intersection: {
			polar a = plain_pair(e.args[0]);
			polar b = plain_pair(e.args[1]);
			return { tau::build_wff_and(a.pos, b.pos),
				tau::build_wff_or(a.neg, b.neg) };
		}
		case kind::set_union: {
			polar a = plain_pair(e.args[0]);
			polar b = plain_pair(e.args[1]);
			return { tau::build_wff_or(a.pos, b.pos),
				tau::build_wff_and(a.neg, b.neg) };
		}
		case kind::symmetric_difference: {
			polar a = plain_pair(e.args[0]);
			polar b = plain_pair(e.args[1]);
			return { tau::build_wff_or(tau::build_wff_and(a.pos, b.neg),
					tau::build_wff_and(a.neg, b.pos)),
				tau::build_wff_or(tau::build_wff_and(a.pos, b.pos),
					tau::build_wff_and(a.neg, b.neg)) };
		}
		}
		return { nullptr, nullptr };
	}

	// The membership of the program in the expression @p e, a term over
	// the bits of its literals (@p bits: the literal, the bit read at the
	// step), that is 1 when the program is in the set and 0 otherwise.
	tref membership(const expr& e,
		const std::vector<std::pair<tref, tref>>& bits)
	{
		switch (e.op) {
		case kind::literal:
			for (const auto& [spec, bit] : bits)
				if (spec == e.spec) return bit;
			return nullptr;
		case kind::complement:
			return tau::build_bf_neg(membership(e.args[0], bits));
		case kind::intersection:
			return tau::build_bf_and(membership(e.args[0], bits),
				membership(e.args[1], bits));
		case kind::set_union:
			return tau::build_bf_or(membership(e.args[0], bits),
				membership(e.args[1], bits));
		case kind::symmetric_difference:
			return tau::build_bf_xor(membership(e.args[0], bits),
				membership(e.args[1], bits));
		}
		return nullptr;
	}

	// The clauses of an expression with a symmetric difference, over
	// inputs. Whether a program is in a literal is a property of the
	// program alone, so each distinct literal gets one hidden bit chosen
	// before step 0: when it is nonzero the clauses of the literal hold,
	// when it is zero those of its complement (one prediction set,
	// whatever the number of occurrences), each written when some
	// occurrence of that polarity needs it. The expression is then one
	// Boolean constraint over the bits, whose operands are built once.
	tref emit_memberships(const expr& e,
		const std::vector<literal_use<node>>& uses)
	{
		const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
		std::vector<std::pair<tref, tref>> bits;
		tref fm = nullptr;
		auto add = [&](tref c) {
			fm = fm ? tau::build_wff_and(fm, c) : c; };
		auto guarded = [&](tref sel, tref clauses) {
			trefs cs;
			split_clauses<node>(clauses, cs);
			for (tref c : cs) add(tau::build_wff_imply(sel, c));
		};
		for (const auto& u : uses) {
			const std::string m = fresh() + "_m";
			out.memberships.push_back(m);
			out.hidden.emplace_back(m, type);
			tref m_prev = build_out_var_at_t_minus<node>(m, 1, type);
			add(constancy(m, type));
			// a bit: the Boolean operations below read it as one
			add(tau::build_wff_always(tau::build_wff_or(
				tau::build_bf_eq_0(m_prev), tau::build_bf_eq_1(m_prev))));
			// `always (m[t-1] != 0)` is `m != 0`, m being constant, and
			// keeps the relative step under a temporal operator
			if (u.pos) guarded(tau::build_wff_always(
				tau::build_bf_neq_0(m_prev)), positive(u.spec));
			if (u.neg) guarded(tau::build_wff_always(
				tau::build_bf_eq_0(m_prev)), negative(u.spec));
			bits.emplace_back(u.spec, m_prev);
		}
		add(tau::build_wff_always(tau::build_bf_eq_1(membership(e, bits))));
		return fm;
	}

	tref emit(const expr& e) {
		switch (e.op) {
		case kind::literal: return positive(e.spec);
		case kind::complement: return negative(e.args[0].spec);
		case kind::intersection: {
			// emit numbers streams and appends to the outputs, so the
			// operands are compiled in a fixed order: the order of
			// evaluating call arguments is unspecified in C++.
			tref a = emit(e.args[0]);
			tref b = emit(e.args[1]);
			return tau::build_wff_and(a, b);
		}
		case kind::set_union: return set_union(e);
		// an expression with one is compiled by emit_memberships
		case kind::symmetric_difference: return nullptr;
		}
		return nullptr;
	}
};

// @p e with @p transform applied to every literal, or the first error.
template <NodeType node>
result<program_set_expr<node>> map_literals(const program_set_expr<node>& e,
	const std::function<result<tref>(tref)>& transform)
{
	using expr = program_set_expr<node>;
	result<expr> r;
	expr out;
	out.op = e.op;
	if (e.op == expr::kind::literal) {
		TAU_TRY(out.spec, transform(e.spec));
		return r.with_value(std::move(out));
	}
	for (const auto& a : e.args) {
		TAU_TRY(expr p, map_literals<node>(a, transform));
		out.args.push_back(std::move(p));
	}
	return r.with_value(std::move(out));
}

// Whether a clause of @p fm can lose its start to a deeper one beside it: a
// temporal statement under `||`, `<->` or another connective, whose always
// parts the normal form gives the start of their clause, or one with a past
// operator at its root, which is asked at that start. Any other statement keeps
// its own.
template <NodeType node>
static bool start_is_shared(tref fm) {
	using tau = tree<node>;
	for (tref c : get_cnf_wff_clauses<node>(fm)) {
		if (!zero_has_temporal<node>(c)) continue;
		const auto& t = tau::get(zero_op<node>(c));
		if (!t.is(tau::wff_always) && !t.is(tau::wff_sometimes)
			&& !t.is(tau::wff_until) && !t.is(tau::wff_weak_until)
			&& !t.is(tau::wff_release)) return true;
	}
	return false;
}

// The prepared expression @p e with the statements of its sets read as far back as
// the deepest lookback among its literals where a set could lose its first steps
// (start_is_shared). Each literal was started by itself, and one that does not
// look back was left as written: beside one that does, `(always p) || (always q)`
// was asked from the later start on. Beside one that looks back k steps `always p`
// is `always ([t < k] || p')`, p' read k steps later. Its first steps written out
// are k more comparisons for each of p, and with them the normal form of three such
// sets beside a lookback of 3 took half a minute. A set with a past operator at its
// root has them written out. A complement keeps the start of each statement
// (compiler::complemented).
template <NodeType node>
result<void> start_literals_together(program_set_expr<node>& e) {
	result<void> r;
	using expr = program_set_expr<node>;
	using kind = typename expr::kind;
	int_t deepest = 0;
	auto look = [&](auto& self, const expr& x) -> void {
		if (x.op == kind::literal) deepest = std::max(deepest,
			zero_lookback<node>(x.spec));
		for (const auto& a : x.args) self(self, a);
	};
	look(look, e);
	if (deepest == 0 || ltl_finite_reading()) return r;
	start_lookback_beside_scope beside(deepest);
	auto start = [&](auto& self, expr& x, bool positive) -> result<void> {
		result<void> r;
		if (x.op == kind::symmetric_difference) return r;
		if (x.op == kind::literal) {
			if (!positive || zero_lookback<node>(x.spec) >= deepest
				|| !start_is_shared<node>(x.spec)) return r;
			tref later = statements_looking_back<node>(x.spec, deepest);
			if (!later) {
				TAU_TRY(x.spec, constant_at_step_zero<node>(x.spec));
			} else {
				use_hooks_guard<node> hooks_on(true);
				x.spec = tree<node>::reget(later);
			}
			return r;
		}
		for (auto& a : x.args) {
			TAU_TRY_VOID(self(self, a,
				(x.op == kind::complement) != positive));
		}
		return r;
	};
	TAU_TRY_VOID(start(start, e, true));
	return r;
}

// @p e with every literal prepared, or the error of a refused one.
// A literal met again is prepared once: its preparation depends on the
// literal alone, and a symmetric difference may hold the same one at many
// places. With @p in_run they are the operands of a run's update
// (prepare_literal), whose statements all hold from its first step.
template <NodeType node>
result<program_set_expr<node>> prepare_literals(
	const program_set_expr<node>& e, const bool in_run = false)
{
	std::map<tref, tref> prepared;
	auto mapped = map_literals<node>(e, [&](tref spec) -> result<tref> {
		result<tref> r;
		if (auto it = prepared.find(spec); it != prepared.end())
			return r.with_value(it->second);
		r = prepare_literal<node>(spec, in_run);
		if (r.has_value()) prepared.emplace(spec, r.value());
		return r;
	});
	result<program_set_expr<node>> r;
	TAU_TRY(auto out, std::move(mapped));
	if (!in_run) { TAU_TRY_VOID(start_literals_together<node>(out)); }
	return r.with_value(std::move(out));
}

// Appends to @p inputs the input streams the literals of @p e read, each
// once, in the order they are first met.
template <NodeType node>
result<void> collect_literal_inputs(const program_set_expr<node>& e,
	std::vector<std::pair<std::string, size_t>>& inputs)
{
	result<void> r;
	if (e.op == program_set_expr<node>::kind::literal) {
		TAU_TRY_VOID(collect_inputs<node>(e.spec, inputs));
	}
	for (const auto& a : e.args) {
		TAU_TRY_VOID(collect_literal_inputs<node>(a, inputs));
	}
	return r;
}

// The deepest start of an always part among the positive literals of the
// NNF @p e.
template <NodeType node>
int_t positive_literals_start(const program_set_expr<node>& e) {
	using kind = typename program_set_expr<node>::kind;
	if (e.op == kind::literal) return always_part_lookback<node>(e.spec);
	if (e.op == kind::complement) return 0;
	int_t k = 0;
	for (const auto& a : e.args)
		k = std::max(k, positive_literals_start<node>(a));
	return k;
}

} // namespace program_set_detail

/** @internal @copydoc program_set_parameters @endinternal */
template <NodeType node>
std::vector<program_set_parameter<node>> program_set_parameters(
	const program_set_expr<node>& e)
{
	std::vector<program_set_parameter<node>> params;
	std::function<void(const program_set_expr<node>&)> walk =
		[&](const program_set_expr<node>& x)
	{
		if (x.op == program_set_expr<node>::kind::literal)
			program_set_detail::collect_parameters<node>(x.spec, params);
		for (const auto& a : x.args) walk(a);
	};
	walk(e);
	return params;
}

/** @internal @copydoc program_set_with_values @endinternal */
template <NodeType node>
program_set_expr<node> program_set_with_values(const program_set_expr<node>& e,
	const subtree_map<node, tref>& values)
{
	using tau = tree<node>;
	using expr = program_set_expr<node>;
	expr out;
	out.op = e.op;
	if (e.op == expr::kind::literal) {
		// The keys are the constants as this literal holds them, matched
		// by their variable: a key built elsewhere may differ in its `bf`.
		subtree_map<node, tref> changes;
		for (tref c : tau::get(e.spec).select_all(
			program_set_detail::is_parameter_constant<node>))
		{
			tref var = tau::trim(c);
			for (const auto& [key, value] : values)
				if (program_set_detail::value_key_variable<node>(key)
					== var) { changes[c] = value; break; }
		}
		out.spec = changes.empty() ? e.spec
			: substitute<node>(e.spec, changes);
		return out;
	}
	for (const auto& a : e.args)
		out.args.push_back(program_set_with_values<node>(a, values));
	return out;
}

/** @internal @copydoc program_set_parts @endinternal */
template <NodeType node>
result<std::vector<program_set_part>> program_set_parts(
	const program_set_expr<node>& e, size_t max)
{
	using expr = program_set_expr<node>;
	using kind = typename expr::kind;
	using tau = tree<node>;
	result<std::vector<program_set_part>> r;
	TAU_TRY(auto prepared, program_set_detail::prepare_literals<node>(e));
	std::vector<program_set_part> out;
	for (const expr& x : program_set_intersections<node>(prepared, max)) {
		program_set_part part;
		auto collect = [&](const auto& self, const expr& y) -> void {
			if (y.op == kind::intersection)
				for (const auto& a : y.args) self(self, a);
			else if (y.op == kind::complement)
				part.broken.push_back(y.args[0].spec);
			else part.realized.push_back(y.spec);
		};
		collect(collect, x);
		if (part.realized.empty()) part.realized.push_back(tau::_T());
		// one past for all the literals, chosen before the environment
		// names the complement it breaks
		for (trefs* of : { &part.realized, &part.broken })
			for (tref& f : *of)
				f = program_set_detail::past_as_constants<node>(f, true);
		out.push_back(std::move(part));
	}
	return r.with_value(std::move(out));
}

template <NodeType node>
result<program_set_compiled<node>> compile_program_set(
	const program_set_expr<node>& e)
{
	return compile_program_set<node>(e, program_set_declared_inputs<node>(
		*definitions<node>::instance().get_io_context()));
}

/** @internal @copydoc compile_program_set_to_decide @endinternal */
template <NodeType node>
result<program_set_compiled<node>> compile_program_set_to_decide(
	const program_set_expr<node>& e)
{
	return compile_program_set<node>(e,
		std::vector<std::pair<std::string, size_t>>{});
}

/** @internal @copydoc program_set_declared_inputs @endinternal */
template <NodeType node>
std::vector<std::pair<std::string, size_t>> program_set_declared_inputs(
	const io_context<node>& ctx)
{
	std::vector<std::pair<std::string, size_t>> out;
	for (const auto& [v, sid] : ctx.inputs) {
		std::string name = get_var_name<node>(v->get());
		if (!ctx.declared.contains(name)) continue;
		const size_t type = ctx.type_of(v->get());
		if (!type) continue;
		if (std::ranges::none_of(out, [&](const auto& p) {
			return p.first == name; }))
			out.emplace_back(std::move(name), type);
	}
	return out;
}

/** @internal @copydoc compile_program_set @endinternal */
template <NodeType node>
result<program_set_compiled<node>> compile_program_set(
	const program_set_expr<node>& e,
	const std::vector<std::pair<std::string, size_t>>& inputs,
	const bool one_start)
{
	result<program_set_compiled<node>> r;
	TAU_TRY(auto prepared, program_set_detail::prepare_literals<node>(e,
		one_start));
	// the selectors in the carrier the literals' types name
	trefs literal_specs;
	auto collect = [&](const auto& self, const program_set_expr<node>& x)
		-> void {
		if (x.op == program_set_expr<node>::kind::literal)
			literal_specs.push_back(x.spec);
		for (const auto& a : x.args) self(self, a);
	};
	collect(collect, prepared);
	bool_carrier_scope<node> carrier(literal_specs);
	program_set_compiled<node> out;
	TAU_TRY_VOID(program_set_detail::collect_literal_inputs<node>(
		prepared, out.inputs));
	for (const auto& x : inputs)
		if (std::ranges::none_of(out.inputs, [&](const auto& p) {
			return p.first == x.first; }))
			out.inputs.push_back(x);
	// The universe of programs is fixed: a program may read every input
	// stream, also one that no literal reads and no session declares. For k
	// complements in one intersection ceil(log2 k) fresh inputs of the
	// carrier, each taking 0 and 1, are added: without them `{o1[0] =
	// 1}:tau' & {o1[0] != 1}:tau'` would be
	// empty, yet nonempty beside a literal that reads an input (a program
	// that copies an input to o1 realizes neither literal). An answer does
	// not depend on the inputs the expression happens to name.
	// (a complement an intersection holds twice asks for one path)
	std::set<tref> literals;
	program_set_detail::distinct_literals<node>(prepared, literals);
	if (const size_t k = std::min(literals.size(), program_set_detail::
		complements_in_intersection<node>(prepared).first); k >= 2)
	{
		const size_t carrier = get_ba_type_id<node>(
			bool_carrier_type<node>());
		size_t bits = 0;
		for (size_t paths = 1; paths < k; paths <<= 1) ++bits;
		for (size_t j = 0; j < bits; ++j) {
			std::string name = "w_ps_u" + std::to_string(j);
			out.universe_inputs.push_back(name);
			// given with the inputs of a whole this is a part of
			if (std::ranges::any_of(out.inputs, [&](const auto& p) {
				return p.first == name; })) continue;
			out.inputs.emplace_back(std::move(name), carrier);
		}
	}
	out.parameters = program_set_parameters<node>(prepared);
	// Over finite traces an expression whose literals read back keeps the
	// start of each statement as a clause of its own (compiler::own_clauses),
	// with inputs or without: the delay to the deepest start would leave a
	// trace that ends before it free ({always o = 0} & {always o = 0}' &
	// {always i[t-1] = 1} was nonempty).
	auto own_clauses = [](const program_set_expr<node>& x) {
		return ltl_finite_routing()
			&& program_set_detail::literals_read_back<node>(x);
	};
	// The literal named is one whose statements stand in a disjunction of
	// always statements over finite traces, or, complemented, one with a
	// sometimes statement beside a past operator or a quantifier at the
	// root of a clause (compiler::complemented, compiler::positive).
	static constexpr std::string_view starts_refused = "a program-set "
		"literal of this form does not keep the start of each of its "
		"statements in an expression whose literals read back";
	auto refuse = [&](tref literal) {
		return r.with_error(code::unsupported_operation,
			std::string(starts_refused),
			{{label::value, truncate_for_message(
				tree<node>::get(literal).to_str())}});
	};
	if (program_set_detail::has_symmetric_difference<node>(prepared)) {
		// compiled over the literals' memberships: the expression is not
		// put in the normal form, which copies the operands of `^`
		std::vector<program_set_detail::literal_use<node>> uses;
		program_set_detail::collect_literal_uses<node>(prepared, true,
			false, uses);
		int_t start = 0;
		for (const auto& u : uses) {
			if (u.pos) start = std::max(start,
				program_set_detail::always_part_lookback<node>(u.spec));
		}
		program_set_detail::compiler<node> c{ out, start };
		c.own_complements =
			program_set_detail::literals_read_back<node>(prepared);
		c.own_clauses = own_clauses(prepared);
		// each literal keeps its start: nothing is written back to the
		// deepest one, not the constancy of a hidden bit either, which a
		// trace that ends before that start would leave free
		if (c.own_clauses || one_start) c.start = 0;
		if (out.inputs.empty()) {
			out.input_free = true;
			out.formula = c.plain_pair(prepared).pos;
		} else out.formula = c.emit_memberships(prepared, uses);
		if (c.refused) return refuse(c.refused);
		out.formula = program_set_detail::past_as_constants<node>(
			out.formula);
		LOG_DEBUG << "Program-set expression compiled: "
			<< LOG_FM(out.formula);
		return r.with_value(std::move(out));
	}
	const auto nnf = nnf_program_set<node>(prepared);
	program_set_detail::compiler<node> c{ out,
		program_set_detail::positive_literals_start<node>(nnf) };
	c.own_complements = program_set_detail::literals_read_back<node>(nnf);
	c.own_clauses = own_clauses(nnf);
	if (c.own_clauses || one_start) c.start = 0; // as above
	if (out.inputs.empty()) {
		out.input_free = true;
		out.formula = c.plain(nnf);
	} else out.formula = c.emit(nnf);
	if (c.refused) return refuse(c.refused);
	out.formula = program_set_detail::past_as_constants<node>(out.formula);
	LOG_DEBUG << "Program-set expression compiled: " << LOG_FM(out.formula);
	return r.with_value(std::move(out));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PROGRAM_SET_TMPL_H__
