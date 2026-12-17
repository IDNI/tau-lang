// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__PROGRAM_SET_TMPL_H__
#define __IDNI__TAU__PROGRAM_SET_TMPL_H__

#include "program_set.h"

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
// applied (nso_rr_apply), or the set expression of a set of programs that
// has one, or an error when the relations cannot be applied.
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
			if (v.term && v.term->get() && v.is_program_set())
				main = v.term->get();
			else if (!v.nso_rr.rec_relations.empty())
				applied = nso_rr_apply<node>(v.nso_rr);
			else main = v.nso_rr.main ? v.nso_rr.main->get() : nullptr;
		}
	}, c);
	if (!is_spec) return r.with_error(code::invalid_argument,
		"a program-set literal is a constant of type tau");
	if (applied) { TAU_TRY(main, std::move(*applied)); }
	if (!main) return r.with_value(tree<node>::_T());
	return r.with_value(main);
}

// Whether the tau constant @p c is a formula that read, as typed, at a
// relative step other than t (tau_ba::written_relative).
template <NodeType node>
bool written_relative_constant(const typename node::constant& c) {
	bool written = false;
	std::visit([&](const auto& v) {
		using T = std::decay_t<decltype(v)>;
		if constexpr (holds_spec<T>)
			written = v.written_relative && !v.is_program_set();
	}, c);
	return written;
}

// Whether the connectives of @p term join a constant of the type of the
// sets of programs and one of type tau: a term built by hand, which type
// inference never saw.
template <NodeType node>
bool joins_a_set_and_a_formula(tref term) {
	using tau = tree<node>;
	bool set = false, formula = false;
	std::vector<tref> todo{ term };
	while (!todo.empty() && !(set && formula)) {
		const auto& t = tau::get(todo.back());
		todo.pop_back();
		if (t.is_ba_constant()) {
			if (is_program_set_type<node>(t.get_ba_type())) set = true;
			else if (is_tau_type<node>(t.get_ba_type())) formula = true;
			continue;
		}
		if (t.is(tau::bf) || t.is(tau::bf_and) || t.is(tau::bf_or)
			|| t.is(tau::bf_neg) || t.is(tau::bf_xor))
			for (tref c : t.children()) todo.push_back(c);
	}
	return set && formula;
}

} // namespace program_set_detail

/** @internal @copydoc program_set_as_specification @endinternal */
template <NodeType node>
result<void> program_set_as_specification([[maybe_unused]] tref term) {
	result<void> r;
	if constexpr (!program_set_is_a_specification) {
		using tau = tree<node>;
		using tt = typename tau::traverser;
		if (term && tau::get(term).is(tau::spec))
			term = tt(term) | tau::main | tau::bf | tt::ref;
		if (term && tau::get(term).is(tau::bf)
			&& is_program_set_type<node>(tau::get(term).get_ba_type()))
			return r.with_error(code::unsupported_operation,
				std::string(messages::program_set_is_no_specification),
				{{label::value, truncate_for_message(
					tau::get(term).to_str())}});
	}
	return r;
}

namespace program_set_detail {

// program_set_of_term below the root, whose check that no set and formula
// are joined covers every subterm.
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
	return r.with_error(code::invalid_argument,
		"a program-set expression is a Boolean combination of tau "
		"constants",
		{{label::value, truncate_for_message(t.to_str())}});
}

} // namespace program_set_detail

/** @internal @copydoc program_set_of_term @endinternal */
template <NodeType node>
result<program_set_expr<node>> program_set_of_term(tref term) {
	using tau = tree<node>;
	result<program_set_expr<node>> r;
	if (term && program_set_detail::joins_a_set_and_a_formula<node>(term))
		return r.with_error(code::type_error, std::string(
			messages::formula_and_program_set_do_not_combine),
			{{label::value, truncate_for_message(
				tau::get(term).to_str())}});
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

namespace program_set_detail {

// Whether the literals prepared now are the formula of a constant of type
// tau under its zero test, which reads a stream at a fixed step before step
// 0 as a value of the past the system chooses (README "Pointwise revision
// details"). The condition of such a constant on its uninterpreted
// constants (tau_zero_condition) decides it as the literal of a set of
// programs; that literal keeps the reading of the zero test, and is not
// refused as one that a program plays from step 0 (prepare_literal).
// tau_zero_condition sets it for the element it decides: false for a set
// of programs, which keeps that refusal.
inline thread_local bool zero_test_literal = false;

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
	TAU_TRY(spec, apply_defs_to_spec<node>(spec));
	if (tref ref = tau::get(spec).find_top(is<node, tau::ref>))
		return r.with_error(code::not_found, "unresolved function or "
			"predicate symbol: no definition applies to it",
			{{label::value, truncate_for_message(TAU_TO_STR(ref))}});
	return r.with_value(spec);
}

// The literal @p spec prepared as a specification is for a decision, or
// the error of a refused one.
template <NodeType node>
result<tref> prepare_literal(tref spec) {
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
	// quotation, is a closed value: the literal compares a stream with it
	// as a specification does, and the decision of the compiled
	// specification reads it as there. Its own streams are its own, and
	// no walk below looks inside a constant.
	if (has_program_set_stream<node>(spec))
		return refuse("a hidden stream of a program-set expression");
	// A program of the set plays the literal from step 0, so the literal
	// is anchored there, as a specification is, and a read at a fixed step
	// before step 0 is refused as there (stream_before_start_message): no
	// program plays that step. The emptiness of a set is no zero test of a
	// constant of type tau, whose past the system chooses: such a test
	// keeps its reading (zero_test_literal).
	for (tref v : tau::get(spec).select_top(is_child<node, tau::io_var>))
		if (!zero_test_literal && is_io_initial<node>(v)
			&& get_io_time_point<node>(v) < 0)
			return r.with_error(code::unsupported_operation, "a "
				"program-set literal is a specification its programs "
				"play from step 0: the stream position "
				+ tau::get(v).to_str() + " is before step 0, which no "
				"run plays", {{label::value, truncate_for_message(
					tau::get(spec).to_str())}});
	tref prepared = unnest_nested_always<node>(spec);
	// A conjunct with no future operator is its `always`, written out so
	// that the literal keeps that reading beside the clauses of a
	// complement or a union, and under the negation of the input-free
	// combination, where `!ψ` would be the invariant `always !ψ` and not
	// `sometimes !ψ`.
	prepared = always_of_bare_conjuncts<node>(prepared);
	TAU_TRY(prepared, shift_forward_references<node>(prepared));
	return r.with_value(prepared);
}

// The formula the term @p term of type tau stands for
// (formula_of_tau_term), below the root.
template <NodeType node>
result<tref> formula_of_term(tref term) {
	using tau = tree<node>;
	result<tref> r;
	auto refuse = [&](tref at) {
		return r.with_error(code::invalid_argument, "a term of type tau "
			"given as a specification is a Boolean combination of tau "
			"constants", {{label::value, truncate_for_message(
				tau::get(at).to_str())}});
	};
	if (!term) return r.with_error(code::invalid_argument,
		messages::invalid_arguments);
	const auto& t = tau::get(term);
	if (!t.is(tau::bf) || !t.has_child()) return refuse(term);
	const auto& c = t[0];
	if (c.is(tau::bf_t)) return r.with_value(tau::_T());
	if (c.is(tau::bf_f)) return r.with_value(tau::_F());
	if (c.is_ba_constant()) {
		if (!is_tau_type<node>(c.get_ba_type())) return refuse(term);
		TAU_TRY(tref spec, spec_of_constant<node>(c.get_ba_constant()));
		TAU_TRY(spec, expand_literal<node>(spec));
		return r.with_value(spec);
	}
	// An operand as the operators of :tau read it: a conjunct with no
	// future operator is its `always`, so that its negation is
	// `sometimes !ψ` and not the invariant `always !ψ`.
	auto operand = [&](size_t i) -> result<tref> {
		result<tref> o;
		auto f = o.merge_take(formula_of_term<node>(c.child(i)));
		if (!f) return o;
		return o.with_value(always_of_bare_conjuncts<node>(*f));
	};
	tref (*build)(tref, tref) = nullptr;
	if (c.is(tau::bf_neg)) {
		TAU_TRY(tref a, operand(0));
		return r.with_value(to_nnf<node>(tau::build_wff_neg(a)));
	}
	if (c.is(tau::bf_and)) build = [](tref a, tref b) {
		return tau::build_wff_and(a, b); };
	else if (c.is(tau::bf_or)) build = [](tref a, tref b) {
		return tau::build_wff_or(a, b); };
	else if (c.is(tau::bf_xor)) build = [](tref a, tref b) {
		return tau::build_wff_xor(a, b); };
	else return refuse(term);
	TAU_TRY(tref acc, operand(0));
	for (size_t i = 1; i < c.children_size(); ++i) {
		TAU_TRY(tref next, operand(i));
		acc = build(acc, next);
	}
	return r.with_value(acc);
}

// The input streams of @p fm, name and type id, appended to @p inputs in
// the order they are first met.
template <NodeType node>
void collect_inputs(tref fm,
	std::vector<std::pair<std::string, size_t>>& inputs)
{
	using tau = tree<node>;
	for (tref v : tau::get(fm).select_all(is_child<node, tau::io_var>)) {
		tref iov = tau::trim(v);
		if (io_var_direction<node>(iov) != 1) continue;
		std::string name = get_var_name<node>(iov);
		if (std::ranges::none_of(inputs, [&](const auto& p) {
			return p.first == name; }))
			inputs.emplace_back(name, tau::get(v).get_ba_type());
	}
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

// Whether the body @p body of an `always` can be read at the previous steps
// (delay_part): a time translation moves every operator in a body alike,
// where a path quantifier or a semantic negation is read on the paths of
// its own step, so a body with one is left as written.
template <NodeType node>
bool is_delayable_temporal_body(tref body) {
	using tau = tree<node>;
	return !tau::get(body).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::wff_A) || t.is(tau::wff_E)
			|| t.is(tau::wff_semantic_neg); });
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
		if (b && is_delayable_temporal_body<node>(b)) {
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
	// every always part of the compiled specification starts there.
	int_t start = 0;
	size_t next = 0;

	std::string fresh() { return "w_ps" + std::to_string(next++); }

	// The positive literal @p spec, its always part started at `start`.
	tref positive(tref spec) {
		return delay_always_part<node>(spec,
			start - always_part_lookback<node>(spec));
	}

	// The plain Boolean combination of the literals: the input-free case.
	tref plain(const expr& e) {
		switch (e.op) {
		case kind::literal: return positive(e.spec);
		case kind::complement:
			return tau::build_wff_neg(e.args[0].spec);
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
		out.negatives.push_back(std::move(neg));
		return tau::build_wff_imply(tau::build_wff_always(follow),
			tau::build_wff_neg(spec));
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
			return { positive(e.spec), tau::build_wff_neg(e.spec) };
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

// @p e with every literal prepared, or the error of a refused one.
// A literal met again is prepared once: its preparation depends on the
// literal alone, and a symmetric difference may hold the same one at many
// places.
template <NodeType node>
result<program_set_expr<node>> prepare_literals(const program_set_expr<node>& e)
{
	std::map<tref, tref> prepared;
	return map_literals<node>(e, [&](tref spec) -> result<tref> {
		result<tref> r;
		if (auto it = prepared.find(spec); it != prepared.end())
			return r.with_value(it->second);
		r = prepare_literal<node>(spec);
		if (r.has_value()) prepared.emplace(spec, r.value());
		return r;
	});
}

// The error of a complemented literal @p spec holding a CTL* operator.
template <NodeType node>
result<void> refuse_ctl_star_complement(tref spec) {
	using tau = tree<node>;
	result<void> r;
	return r.with_error(code::unsupported_operation,
		"a complemented program-set literal is a plain specification; "
		"this one holds a CTL* operator (A, E or -)",
		{{label::value, truncate_for_message(tau::get(spec).to_str())}});
}

// A complemented literal holding a CTL* operator is refused: a tree
// property has no per-path negation, so the guard construction does not
// apply. A positive one is conjoined like any clause.
template <NodeType node>
result<void> refuse_complemented_ctl_star(const program_set_expr<node>& e) {
	using expr = program_set_expr<node>;
	result<void> r;
	if (e.op == expr::kind::complement
		&& e.args.front().op == expr::kind::literal
		&& has_ctl_star_operators<node>(e.args.front().spec))
		return refuse_ctl_star_complement<node>(e.args.front().spec);
	for (const auto& a : e.args)
		TAU_TRY_VOID(refuse_complemented_ctl_star<node>(a));
	return r;
}

// Appends to @p inputs the input streams the literals of @p e read, each
// once, in the order they are first met.
template <NodeType node>
void collect_literal_inputs(const program_set_expr<node>& e,
	std::vector<std::pair<std::string, size_t>>& inputs)
{
	if (e.op == program_set_expr<node>::kind::literal)
		collect_inputs<node>(e.spec, inputs);
	for (const auto& a : e.args) collect_literal_inputs<node>(a, inputs);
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

/** @internal @copydoc formula_of_tau_term @endinternal */
template <NodeType node>
result<tref> formula_of_tau_term(tref term) {
	using tau = tree<node>;
	result<tref> r;
	if (!term || !tau::get(term).is(tau::bf)
		|| !is_tau_type<node>(tau::get(term).get_ba_type()))
		return r.with_value(term);
	if (program_set_detail::joins_a_set_and_a_formula<node>(term))
		return r.with_error(code::type_error, std::string(
			messages::formula_and_program_set_do_not_combine),
			{{label::value, truncate_for_message(
				tau::get(term).to_str())}});
	TAU_TRY(tref f, program_set_detail::formula_of_term<node>(term));
	// A decision or a run of the term is anchored at step 0, as the
	// formula written in its place is, which is refused when it reads a
	// stream at a fixed step before step 0 (stream_before_start_message):
	// no run plays that step. The zero test of a constant reads the same
	// step floating, as a value of the past the system chooses
	// (inputs_before_start_as_outputs), and a decision of the term would
	// take that reading for its own, over infinite and finite traces and
	// with A, E or `-` alike. The reads of a constant compared inside the
	// formula are its own and keep that reading: select_top does not look
	// inside a constant.
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v) && get_io_time_point<node>(v) < 0)
			return r.with_error(code::unsupported_operation, "a "
				"constant of type tau whose formula reads a stream at a "
				"fixed step before step 0 is not decided or run as a "
				"specification, which starts at step 0: the stream "
				"position " + tau::get(v).to_str() + " is before step "
				"0, which no run plays", {{label::value,
					truncate_for_message(tau::get(term).to_str())}});
	LOG_DEBUG << "Term of type tau read as its formula: " << LOG_FM(f);
	// Over infinite traces every statement of a specification a decision
	// or a run takes starts at step 0 (start_at_step_zero). A constant of
	// type tau keeps its formula as it was read, with its reads ahead
	// already moved back, and not as it was typed: the start at step 0
	// cannot tell a read back it holds from a read ahead moved back, and
	// the older start, each clause at its deepest lookback, can give a
	// verdict the start at step 0 does not. A term is refused when one of
	// its constants read ahead or back as typed (tau_ba::written_relative:
	// the read that kept the start of a read ahead moved back may fold
	// away, `o2[t-1] = o2[t-1]` is T) or its formula still reads so, unless
	// that formula holds A, E or `-` and keeps the older start, as a
	// formula written in its place does. Its definitions are applied
	// already.
	const auto& ft = tau::get(f);
	auto typed_relative = [](tref x) {
		const auto& t = tau::get(x);
		return t.is_ba_constant() && t.get_ba_constant_id()
			&& is_tau_type<node>(t.get_ba_type())
			&& program_set_detail::written_relative_constant<node>(
				t.get_ba_constant());
	};
	if (ltl_finite_routing() || ft.find_top([](tref x) {
			const auto& t = tau::get(x);
			return t.is(tau::wff_A) || t.is(tau::wff_E)
				|| t.is(tau::wff_semantic_neg); }))
		return r.with_value(f);
	if (tau::get(term).find_top(typed_relative)
		|| ft.find_top([](tref x) {
			const auto& t = tau::get(x);
			return t.is(tau::shift) || t.is(tau::fwd_shift); }))
		return r.with_error(code::unsupported_operation, "a constant of "
			"type tau whose formula reads ahead or back is not decided "
			"or run as a specification over infinite traces, where every "
			"statement starts at step 0: the constant keeps its formula "
			"with its reads ahead moved back, not as it was typed; write "
			"the formula itself", {{label::value, truncate_for_message(
				tau::get(term).to_str())}});
	return r.with_value(f);
}

/** @internal @copydoc compile_program_set @endinternal */
template <NodeType node>
result<program_set_compiled<node>> compile_program_set(
	const program_set_expr<node>& e)
{
	result<program_set_compiled<node>> r;
	TAU_TRY(auto prepared, program_set_detail::prepare_literals<node>(e));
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
	program_set_detail::collect_literal_inputs<node>(prepared, out.inputs);
	out.parameters = program_set_parameters<node>(prepared);
	if (program_set_detail::has_symmetric_difference<node>(prepared)) {
		// compiled over the literals' memberships: the expression is not
		// put in the normal form, which copies the operands of `^`
		std::vector<program_set_detail::literal_use<node>> uses;
		program_set_detail::collect_literal_uses<node>(prepared, true,
			false, uses);
		int_t start = 0;
		for (const auto& u : uses) {
			if (u.neg && has_ctl_star_operators<node>(u.spec))
				TAU_TRY_VOID(program_set_detail::
					refuse_ctl_star_complement<node>(u.spec));
			if (u.pos) start = std::max(start,
				program_set_detail::always_part_lookback<node>(u.spec));
		}
		program_set_detail::compiler<node> c{ out, start };
		if (out.inputs.empty()) {
			out.input_free = true;
			out.formula = c.plain_pair(prepared).pos;
		} else out.formula = c.emit_memberships(prepared, uses);
		LOG_DEBUG << "Program-set expression compiled: "
			<< LOG_FM(out.formula);
		return r.with_value(std::move(out));
	}
	const auto nnf = nnf_program_set<node>(prepared);
	TAU_TRY_VOID(program_set_detail::refuse_complemented_ctl_star<node>(nnf));
	program_set_detail::compiler<node> c{ out,
		program_set_detail::positive_literals_start<node>(nnf) };
	if (out.inputs.empty()) {
		out.input_free = true;
		out.formula = c.plain(nnf);
	} else out.formula = c.emit(nnf);
	LOG_DEBUG << "Program-set expression compiled: " << LOG_FM(out.formula);
	return r.with_value(std::move(out));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PROGRAM_SET_TMPL_H__
