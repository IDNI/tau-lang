// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_BA_SOLVER_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_BA_SOLVER_TMPL_H__

#include "boolean_algebras/bv/bv_ba.h" // Only for IDE resolution, not really needed.
#include "boolean_algebras/bv/parser/bitvector_parser.generated.h"
#include "floating_point/float_calls.h"
#include "boolean_algebras/bv/float/float_terms.h"
#include "scoped_value.h"

#include <algorithm>
#include <array>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <unordered_set>
#include <variant>
#ifdef TAU_HAS_BOUNDED_CALL
#include <sys/mman.h>
#endif

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "bv_ba_solver"

namespace idni::tau_lang {

using namespace cvc5;
using namespace idni;

// These read and write cvc5_terms or word_terms alike.
namespace bv_zero_extension_detail {

// A term and the width of the narrower value it is the zero-extension of.
template <typename Terms>
struct narrowed { typename Terms::term term; size_t width; };

// The binary digits of a constant, @p digits, without leading zeros (empty
// for 0), so what is left is the number of bits the value needs.
inline std::string significant_bits(const std::string& digits) {
	const size_t first = digits.find('1');
	return first == std::string::npos ? std::string() : digits.substr(first);
}

// The constant with the significant digits @p sig at width @p width (which
// they must fit).
template <typename Terms>
typename Terms::term constant_of_width(Terms& to, const std::string& sig,
	size_t width)
{
	return to.value(width, std::string(width - sig.size(), '0') + sig);
}

// The term of width w whose zero-extension to the width of @p t is @p t,
// built from the operators that commute with a zero-extension: ^, & and |
// (the zero high bits of every operand give a zero high bit), a logical
// right shift by a constant (it moves only zeros into the high bits), the
// zero-extension itself and a constant that fits w bits. The complement is
// not one of them (it sets the high bits), nor are the shift left, the sum
// and the product (they carry into the high bits). @p hint is the width the
// caller already knows (0 if none), which is what a constant is read at; a
// term of another width than the hint does not narrow. @p budget bounds the
// nodes looked at, so a large term only costs this bounded walk.
template <typename Terms>
std::optional<narrowed<Terms>> narrow_zero_extension(Terms& to,
	const typename Terms::term& t, size_t hint, size_t& budget)
{
	using part = narrowed<Terms>;
	if (budget == 0) return std::nullopt;
	--budget;
	const Kind kind = to.kind(t);
	switch (kind) {
	case Kind::BITVECTOR_ZERO_EXTEND: {
		const auto inner = to.operand(t, 0);
		const size_t width = to.width(inner);
		if (hint != 0 && hint != width) return std::nullopt;
		return part{ inner, width };
	}
	case Kind::CONST_BITVECTOR: {
		if (hint == 0) return std::nullopt;
		const std::string sig = significant_bits(to.digits(t));
		if (sig.size() > hint) return std::nullopt;
		return part{ constant_of_width(to, sig, hint), hint };
	}
	case Kind::BITVECTOR_XOR: case Kind::BITVECTOR_AND:
	case Kind::BITVECTOR_OR: {
		std::vector<std::optional<part>> parts;
		size_t width = hint;
		for (size_t i = 0; i < to.count(t); ++i) {
			parts.push_back(narrow_zero_extension(to, to.operand(t, i), hint,
				budget));
			if (width == 0 && parts.back()) width = parts.back()->width;
		}
		if (width == 0) return std::nullopt;
		// a constant operand waits for the width of its siblings
		std::vector<typename Terms::term> operands;
		for (size_t i = 0; i < parts.size(); ++i) {
			if (!parts[i]) parts[i] = narrow_zero_extension(to,
				to.operand(t, i), width, budget);
			if (!parts[i] || parts[i]->width != width)
				return std::nullopt;
			operands.push_back(parts[i]->term);
		}
		return part{ to.make(kind, operands), width };
	}
	case Kind::BITVECTOR_LSHR: {
		const auto by = to.operand(t, 1);
		if (to.kind(by) != Kind::CONST_BITVECTOR) return std::nullopt;
		auto value = narrow_zero_extension(to, to.operand(t, 0), hint, budget);
		if (!value) return std::nullopt;
		const size_t width = value->width;
		// An amount of width bits or more leaves 0 at either width. One
		// that does not fit width bits is therefore taken as width itself
		// (which fits, as width < 2^width).
		const std::string sig = significant_bits(to.digits(by));
		const auto amount = sig.size() > width
			? to.number(width, static_cast<uint64_t>(width))
			: constant_of_width(to, sig, width);
		return part{ to.make(kind, { value->term, amount }), width };
	}
	default: return std::nullopt;
	}
}

// The two sides of an equation, narrowed to the one width they are both the
// zero-extension from, or nullopt when they are not (or already that
// width). Zero-extension is injective, so the sides are equal exactly when
// the narrowed sides are, and the comparison is decided at the narrow
// width: the cost of a quantified question grows steeply with the width.
template <typename Terms>
std::optional<std::pair<typename Terms::term, typename Terms::term>>
	narrow_equation_sides(Terms& to, const typename Terms::term& lhs,
		const typename Terms::term& rhs)
{
	const size_t full = to.width(lhs);
	if (!full || !to.width(rhs)) return std::nullopt;
	size_t budget = 64;
	auto a = narrow_zero_extension(to, lhs, 0, budget);
	auto b = narrow_zero_extension(to, rhs, 0, budget);
	// a side that is only a constant takes the width of the other
	if (a && !b) b = narrow_zero_extension(to, rhs, a->width, budget);
	else if (!a && b) a = narrow_zero_extension(to, lhs, b->width, budget);
	if (!a || !b || a->width != b->width || a->width >= full)
		return std::nullopt;
	return std::pair{ a->term, b->term };
}

} // namespace bv_zero_extension_detail

namespace bv_eval_detail {

// Zero-extend or truncate to the low bits. The cast hook also uses this
// after resolving signed extensions and floating-point conversions.
template <typename Terms = cvc5_terms>
typename Terms::term resize_word(const typename Terms::term& value, size_t src,
	size_t target, Terms& to = Terms::current())
{
	if (target > src) return to.extend(value, target - src);
	if (target < src) return to.extract(value, target - 1, 0);
	return value;
}

// The one table of the operators, for cvc5 and for the bits. The reading also
// identifies a binary node by it on descent. Preserve the written comparison and
// its negation, since cvc5 sees the term as built.
struct operation {
	enum action { leaf, wrap, binder, call, logical_not, complement, cast,
		binary, minimum, maximum, equation, negated } how;
	Kind kind = Kind::NULL_TERM;
};

inline operation operation_of(size_t nt) {
	using tau = tau_parser;
	using enum operation::action;
	switch (nt) {
	case tau::wff_always: case tau::wff_sometimes:
	case tau::wff: case tau::bf: case tau::bf_parenthesis:
	case tau::ctnvar: return { wrap };
	case tau::wff_all: case tau::bf_fall: return { binder, Kind::FORALL };
	case tau::wff_ex: case tau::bf_fex: return { binder, Kind::EXISTS };
	case tau::bf_float_op: return { call };
	case tau::wff_neg: return { logical_not, Kind::NOT };
	case tau::bf_neg: return { complement, Kind::BITVECTOR_NOT };
	case tau::bf_cast: return { cast };
	case tau::wff_and: return { binary, Kind::AND };
	case tau::wff_or: return { binary, Kind::OR };
	case tau::bf_eq: return { equation, Kind::EQUAL };
	case tau::bf_neq: return { equation, Kind::DISTINCT };
	// the four orders are unsigned
	case tau::bf_lteq: return { binary, Kind::BITVECTOR_ULE };
	case tau::bf_nlteq: return { negated, Kind::BITVECTOR_ULE };
	case tau::bf_gt: return { binary, Kind::BITVECTOR_UGT };
	case tau::bf_ngt: return { negated, Kind::BITVECTOR_UGT };
	case tau::bf_gteq: return { binary, Kind::BITVECTOR_UGE };
	case tau::bf_ngteq: return { negated, Kind::BITVECTOR_UGE };
	case tau::bf_lt: return { binary, Kind::BITVECTOR_ULT };
	case tau::bf_nlt: return { negated, Kind::BITVECTOR_ULT };
	case tau::bf_add: return { binary, Kind::BITVECTOR_ADD };
	case tau::bf_sub: return { binary, Kind::BITVECTOR_SUB };
	case tau::bf_mul: return { binary, Kind::BITVECTOR_MULT };
	// unsigned, with x / 0 all ones and x % 0 the value x
	case tau::bf_div: return { binary, Kind::BITVECTOR_UDIV };
	case tau::bf_mod: return { binary, Kind::BITVECTOR_UREM };
	case tau::bf_and: return { binary, Kind::BITVECTOR_AND };
	case tau::bf_nand: return { binary, Kind::BITVECTOR_NAND };
	case tau::bf_or: return { binary, Kind::BITVECTOR_OR };
	case tau::bf_nor: return { binary, Kind::BITVECTOR_NOR };
	case tau::bf_xor: return { binary, Kind::BITVECTOR_XOR };
	case tau::bf_xnor: return { binary, Kind::BITVECTOR_XNOR };
	case tau::bf_shl: return { binary, Kind::BITVECTOR_SHL };
	case tau::bf_shr: return { binary, Kind::BITVECTOR_LSHR };
	// SMT-LIB has neither: a choice by the order
	case tau::bf_min: return { minimum, Kind::BITVECTOR_ULE };
	case tau::bf_max: return { maximum, Kind::BITVECTOR_ULE };
	default: return { leaf };
	}
}

// Another algebra declines. A bad type id or width also leaves its report
// for the next boundary.
template <NodeType node>
std::optional<size_t> width_or_decline(tref n, bool require_subtype = false) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	auto type = tau::get(n).get_ba_type_tree();
	if (!type.has_value())
		return note_pending_failure(std::move(type)), std::nullopt;
	if (require_subtype && !(tt(type.value()) | tau::type | tau::subtype))
		return std::nullopt;
	if (!is_bv_type_family<node>(type.value())) return std::nullopt;
	auto width = get_bv_size<node>(type.value());
	if (!width.has_value())
		return note_pending_failure(std::move(width)), std::nullopt;
	return width.value();
}

template <NodeType node, typename Terms>
std::optional<typename Terms::term> eval_leaf(Terms& to, tref n,
	const subtree_map<node, typename Terms::term>& vars,
	subtree_map<node, typename Terms::term>& free_vars)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	const auto& t = tau::get(n);
	switch (t.value.nt) {
	case tau::wff_t: return to.truth(true);
	case tau::wff_f: return to.truth(false);
	case tau::variable: {
		if (auto it = vars.find(n); it != vars.end()) return it->second;
		if (auto it = free_vars.find(n); it != free_vars.end()) return it->second;
		const auto width = width_or_decline<node>(n);
		if (!width) return std::nullopt;
		auto x = to.open(Kind::CONSTANT, *width,
			[n] { return (tt(n) | tt::Tree).to_str(); });
		free_vars.emplace(n, x);
		return x;
	}
	case tau::ba_constant: {
		// An untyped constant can pass the solver gate.
		auto c = tt(n) | tt::ba_constant;
		const auto* v = std::get_if<bv>(&c);
		if (!v) return std::nullopt;
		// cvc5 takes a term that is not reduced to its value too.
		if constexpr (std::is_same_v<typename Terms::term, bv>) return *v;
		else return to.value(v->isBitVectorValue() ? *v : normalize_bv(*v));
	}
	case tau::bf_t: case tau::bf_f: {
		// Substitution can leave another algebra's top or bottom.
		if (!is_bv_type_family<node>(t.get_ba_type())) return std::nullopt;
		const auto width = width_or_decline<node>(n, true);
		if (!width) return std::nullopt;
		return to.value(*width,
			std::string(*width, t.is(tau::bf_t) ? '1' : '0'));
	}
	default: return std::nullopt;
	}
}

template <NodeType node, typename Terms>
std::optional<typename Terms::term> combine(Terms& to, operation op, tref n,
	std::span<std::optional<typename Terms::term>> args,
	result<typename Terms::term>& r)
{
	using term = typename Terms::term;
	if (args.empty() || !args.front()) return std::nullopt;
	const term& a = *args.front();
	switch (op.how) {
	case operation::wrap: return std::move(args.front());
	case operation::logical_not: case operation::complement:
		return to.make(op.kind, { a });
	case operation::cast: {
		const auto target = width_or_decline<node>(n);
		if (!target) return std::nullopt;
		return resize_word(a, to.width(a), *target, to);
	}
	case operation::call: {
		const auto c = float_core::call::unpack(tree<node>::get(n).value.data);
		if (!c.is_typed()) return std::nullopt;
		std::vector<term> x;
		for (const auto& v : args) {
			if (!v) return std::nullopt;
			x.push_back(*v);
		}
		return float_core::evaluate<float_core::term_words<Terms>>(c, x);
	}
	default: break;
	}
	if (op.kind == Kind::NULL_TERM || args.size() < 2 || !args[1])
		return std::nullopt;
	const term& b = *args[1];
	// No operator takes two widths. One atom can only have one operand type.
	if (const size_t w = to.width(a), v = to.width(b); w && v && w != v) {
		r.error(code::internal_error, "bv_eval_node: an operation "
			"over bitvectors of different widths");
		return std::nullopt;
	}
	if (op.how == operation::equation)
		if (auto pair = bv_zero_extension_detail::narrow_equation_sides(to, a, b))
			return to.make(op.kind, { pair->first, pair->second });
	const term made = to.make(op.kind, { a, b });
	switch (op.how) {
	case operation::negated: return to.make(Kind::NOT, { made });
	case operation::minimum: return to.make(Kind::ITE, { made, a, b });
	case operation::maximum: return to.make(Kind::ITE, { made, b, a });
	default: return made;
	}
}

template <typename Terms>
typename Terms::term bind_word(Terms& to, Kind quantifier,
	const typename Terms::term& var, const typename Terms::term& body)
{
	const auto list = to.make(Kind::VARIABLE_LIST, { var });
	return to.make(quantifier, { list, body });
}

// The join (EXISTS) or the meet (FORALL) of `body` over every value of `var`,
// one quantifier per bit: the union over i of ite(Q var (body & 2^i != 0),
// 2^i, 0). Each condition reads one bit of `body`, so the BDD decision
// (cvc5_bitblast_sat) quantifies that bit's circuit alone, and cvc5 sees each
// bit as a quantified formula of its own. Each bit builds a constant of the
// body's width, so a very wide body costs time and memory quadratic in its
// width: the limits of the command are checked at every bit.
template <typename Terms>
typename Terms::term over_all_values(Terms& to, Kind quantifier,
	const typename Terms::term& var, const typename Terms::term& body)
{
	const size_t w = to.width(body);
	const auto zero = to.number(w, 0);
	std::optional<typename Terms::term> all;
	for (size_t i = 0; i < w; ++i) {
		check_limits();
		const auto bit = to.power(w, i);
		const auto masked = to.make(Kind::BITVECTOR_AND, { body, bit });
		const auto set = to.make(Kind::DISTINCT, { masked, zero });
		const auto held = bind_word(to, quantifier, var, set);
		const auto part = to.make(Kind::ITE, { held, bit, zero });
		all = all ? to.make(Kind::BITVECTOR_OR, { *all, part }) : part;
	}
	return *all;
}

// The iterative visit keeps deep formulas off the worker's call stack.
// Each finished child leaves one value, including a decline. A binder
// opens a new memo context, since it can shadow a variable in a shared term.
template <NodeType node, typename Terms>
result<typename Terms::term> read_formula(tref root,
	subtree_map<node, typename Terms::term>& vars,
	subtree_map<node, typename Terms::term>& free_vars)
{
	using tau = tree<node>;
	using term = typename Terms::term;
	Terms& to = Terms::current();
	result<term> r;
	if (!root) return r;

	struct binding {
		tref var;
		term x;
		std::optional<term> outer;
		size_t context;
	};
	std::vector<binding> binders;
	subtree_unordered_map<node, std::unordered_map<size_t, term>> memo;
	size_t contexts = 0, ctx = 0;
	std::vector<std::optional<term>> vals;
	vals.reserve(64);
	auto finish = [&](tref n, std::optional<term> v) {
		if (v) memo[n].try_emplace(ctx, *v);
		vals.push_back(std::move(v));
	};
	auto down = [&](tref n) {
		if (auto m = memo.find(n); m != memo.end())
			if (auto it = m->second.find(ctx); it != m->second.end()) {
				vals.push_back(it->second);
				return false;
			}
		const auto& t = tau::get(n);
		const auto op = operation_of(t.value.nt);
		if (op.how == operation::leaf) {
			finish(n, eval_leaf<node>(to, n, vars, free_vars));
			return false;
		}
		if (op.how != operation::binder) return true;
		tref v = t.first();
		if (!is<node>(v, tau::variable)) return true;
		// Without this binding the body would see a free variable.
		const auto width = width_or_decline<node>(v);
		if (!width) {
			vals.push_back(std::nullopt);
			return false;
		}
		term x = to.open(Kind::VARIABLE, *width,
			[v] { return tau::get(v).to_str(); });
		auto prev = vars.find(v);
		binders.push_back({ v, x, prev != vars.end()
			? std::optional<term>(prev->second) : std::nullopt, ctx });
		vars[v] = x;
		ctx = ++contexts;
		return true;
	};
	auto close = [&](tref n, Kind quantifier, const std::optional<term>& body)
		-> std::optional<term>
	{
		const bool functional = is_functional_quantifier<node>(n);
		// A substitution may have left no variable to bind. A join or
		// meet then has no domain, a logical quantifier just its body.
		if (binders.empty() || binders.back().var != tau::get(n).first())
			return functional ? std::nullopt : body;
		auto b = std::move(binders.back());
		binders.pop_back();
		ctx = b.context;
		if (b.outer) vars[b.var] = *b.outer;
		else vars.erase(b.var);
		if (!body) return std::nullopt;
		if (!functional) return bind_word(to, quantifier, b.x, *body);
		if (!to.width(*body)) return std::nullopt;
		return over_all_values(to, quantifier, b.x, *body);
	};
	auto up = [&](tref n) {
		const auto& t = tau::get(n);
		const auto op = operation_of(t.value.nt);
		const size_t count = t.children_size();
		DBG(assert(vals.size() >= count);)
		const auto args = std::span(vals).last(count);
		auto v = op.how == operation::binder ? close(n, op.kind, args.back())
			: combine<node>(to, op, n, args, r);
		vals.resize(vals.size() - count);
		finish(n, std::move(v));
	};
	pre_order<node>(root).visit(down, idni::all, up);
	DBG(assert(vals.size() == 1);)
	if (r.has_error() || vals.empty() || !vals.front()) return r;
	return r.with_value(*vals.front());
}

} // namespace bv_eval_detail

/** @internal @copydoc bv_eval_node @endinternal */
template <NodeType node>
result<bv> bv_eval_node(tref form, subtree_map<node, bv>& vars,
	subtree_map<node, bv>& free_vars)
{
	return bv_eval_detail::read_formula<node, cvc5_terms>(form, vars, free_vars);
}

/** @internal @copydoc bv_read_words @endinternal */
template <NodeType node>
result<word_term> bv_read_words(tref form, word_terms& words,
	subtree_map<node, word_term>& free_vars)
{
	const scoped_value<word_terms*> here(word_terms::written, &words);
	subtree_map<node, word_term> vars;
	return bv_eval_detail::read_formula<node, word_terms>(form, vars, free_vars);
}

/** @internal @copydoc is_bv_solvable_formula(tref,bv_unsolvable_reason&) @endinternal */
template <NodeType node>
bool is_bv_solvable_formula(tref form, bv_unsolvable_reason& reason) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	using enum bv_unsolvable_reason;
	reason = ok;
	if (tau::get(form).find_top(is_temporal_quantifier<node>)) return false;

	bool has_bv = false;
	auto check = [&](tref n) {
		const auto& t = tau::get(n);
		// A reference can have perfectly good bv arguments and still
		// have no translation until it is expanded.
		if (t.is(tau::ref)) {
			reason = has_unresolved_ref;
			return false;
		}
		const size_t type = t.get_ba_type();
		const bool word = is_bv_type_family<node>(type);
		has_bv |= word;
		// Substitution may leave a constant from another algebra.
		if (!word && (t.is(tau::variable) || (type && t.is(tau::ba_constant)))) {
			reason = non_bv_variable;
			return false;
		}
		if (t.is(tau::variable)) {
			auto typed = t.get_ba_type_tree();
			if (!typed.has_value() || !(tt(typed.value()) | tau::type | tau::subtype)) {
				reason = missing_bitwidth;
				return false;
			}
		}
		return true;
	};
	// Like eval_leaf, stop at the variable. The untyped t of i[t-3]
	// is bookkeeping. Rejecting it loses the solver shortcut for streams.
	auto enter = [](tref, tref parent = nullptr) {
		return !parent || !is<node>(parent, tau::variable);
	};
	pre_order<node>(form).search_unique(check, enter, identity);
	if (reason == ok && !has_bv) reason = no_bv_content;
	return reason == ok;
}

/** @internal @copydoc is_bv_solvable_formula(tref) @endinternal */
template <NodeType node>
bool is_bv_solvable_formula(tref form) {
	bv_unsolvable_reason reason;
	return is_bv_solvable_formula<node>(form, reason);
}

// Defined with the bitvector width rules, included after the solver.
template <NodeType node> bool bv_power_of_two(const tree<node>& t);

/** @internal @copydoc has_blasting_residue @endinternal */
template <NodeType node>
bool has_blasting_residue(tref form) {
	using tau = tree<node>;

	// The pipeline may have trimmed the mask's bf wrapper.
	auto is_one_hot_mask = [](tref operand) {
		if (operand && tau::get(operand).is(tau::bf)) operand = tau::trim(operand);
		return operand && bv_power_of_two<node>(tau::get(operand));
	};
	auto masking_conjunction = [&is_one_hot_mask](tref n) {
		if (!tau::get(n).is(tau::bf_and)) return false;
		return is_one_hot_mask(tau::get(n).first())
			|| is_one_hot_mask(tau::get(n).second());
	};
	return tau::get(form).find_top(masking_conjunction) != nullptr;
}

// cvc5's innermost-only instantiation stalls on nested opposite binders,
// but independent branches need no change of strategy. A join or meet
// tests each bit in an ITE condition, so it occurs in both polarities.
template <NodeType node>
bool has_alternating_quantifiers(tref form) {
	using tau = tree<node>;
	const auto qs = tau::get(form).select_all(is_logical_or_functional_quant<node>);
	if (qs.size() < 2) return false;
	const auto first = tau::get(qs.front()).value.nt;
	if (is_quantifier<node>(qs.front()) && std::ranges::all_of(qs,
		[first](tref q) { return is<node>(q, first); })) return false;

	for (tref q : qs) {
		const auto& t = tau::get(q);
		if (is_functional_quantifier<node>(q)) {
			if (t[1].find_top(is_logical_or_functional_quant<node>)) return true;
		} else {
			const auto other = t.is(tau::wff_all) ? tau::wff_ex : tau::wff_all;
			if (t.find_top([other](tref n) { return is<node>(n, other); })
				|| t[1].find_top(is_functional_quantifier<node>)) return true;
		}
	}
	return false;
}

/// The error that answers a command whose bitvector question passed the
/// time limit the user set (`bv_solve_timeout`): it names that limit.
inline std::string bv_solve_timeout_message() {
	return "bitvector time limit reached (bv-solve-timeout, "
		+ std::to_string(bv_solve_timeout) + " s)";
}

/// When a question asked now runs out: at the earlier of the deadline a scope
/// shares (capped by its budget of one question) and `bv_solve_timeout` from
/// now; never when no deadline is shared and that budget is 0 or beyond the
/// clock's range. @p own, when given, is set to whether `bv_solve_timeout`
/// gives that time, alone or tied.
inline std::chrono::steady_clock::time_point bv_question_deadline(
	bool* own = nullptr)
{
	using clock = std::chrono::steady_clock;
	// seconds of an unsigned count: std::chrono::seconds would wrap a value
	// of the option above INT64_MAX to a negative budget
	const std::chrono::duration<size_t> budget(bv_solve_timeout);
	// Read before the shared bound, so that equal budgets count as the own.
	const auto mine = bv_solve_timeout
		? deadline_after(clock::now(), budget) : clock::time_point::max();
	const auto at = shared_deadline()
		? std::min(budget_deadline(budget), mine) : mine;
	if (own) *own = at == mine;
	return at;
}

/// A command can shorten a question or a turn, even an unbounded one.
inline std::chrono::steady_clock::time_point bv_check_deadline(
	std::chrono::steady_clock::time_point deadline)
{
	return std::min(deadline, limits_deadline().value_or(deadline));
}

inline bv_sat_status bv_time_up(bool& ran_out, bool own_bound,
	diag::report&& detail = {})
{
	// A command limit must escape even a probe that handles its own timeout.
	check_limits();
	ran_out = true;
	note_time_budget_exhausted(bv_solve_timeout_message(), std::move(detail),
		own_bound);
	return bv_sat_status::unknown;
}

/// The verdict of the check @p r.
inline bv_sat_status bv_status_of(const cvc5::Result& r) {
	return r.isSat() ? bv_sat_status::sat
		: r.isUnknown() ? bv_sat_status::unknown : bv_sat_status::unsat;
}

/**
 * @brief Read the child's verdict. Only expiry counts as a timeout.
 * Preserve the child's error in @p failure. Do not retry in the parent.
 */
inline bv_sat_status bv_bounded_verdict(bounded_outcome out, bool& ran_out,
	diag::report& failure, bool own_bound = false)
{
	if (out.status == bounded_outcome::done
		&& out.value <= (uint8_t)bv_sat_status::unknown)
			return (bv_sat_status)out.value;
	if (out.status != bounded_outcome::timed_out) {
		failure.append(std::move(out.rep));
		if (out.status == bounded_outcome::done)
			failure.error(code::internal_error, "the bounded child "
				"gave no verdict of a bitvector question",
				{{ label::value, std::to_string(out.value) }});
		else failure.error(code::internal_error, "the process deciding "
			"a bitvector question ended without an answer");
		return bv_sat_status::unknown;
	}
	// the child's error travels with the note to the boundary of the unit
	// of work, which turns the missing answer into an error
	return bv_time_up(ran_out, own_bound, std::move(out.rep));
}

/// How long a check works in the process before a command that has a clock, a
/// memory limit or can be cancelled asks it in a child (bv_slice_first).
inline constexpr std::chrono::milliseconds bv_cancel_slice{ 100 };

/// Whether a check can be stopped by more than its time: by the token of the
/// command or by its memory limit, neither of which cvc5 looks at.
inline bool bv_check_is_watched() {
	return limits_cancellable() || limits_memory() != 0;
}

/// The fixed part of the tolerance between the two clocks of a bounded check.
inline constexpr std::chrono::milliseconds bv_clock_tolerance_floor{ 10 };
/// The tolerance grows by the turn of the check divided by this.
inline constexpr int bv_clock_tolerance_divisor = 1000;

/// How far the two clocks of a bounded check with a turn of @p turn may
/// disagree on its elapsed time.
inline std::chrono::nanoseconds bv_clock_tolerance(std::chrono::nanoseconds turn) {
	return bv_clock_tolerance_floor + turn / bv_clock_tolerance_divisor;
}

/**
 * @brief Whether a check with a turn of @p turn that took @p steady by the
 * steady clock and @p system by the system clock was cut off.
 *
 * cvc5 cuts a search only once the system clock passed its limit, which is
 * set above @p turn; an answer both clocks place within @p turn, and on
 * which they agree, came from a search that was not cut.
 * @return `true` when either time reached @p turn, or the two differ by more
 * than `bv_clock_tolerance(turn)`.
 */
inline bool bv_check_cut_off(std::chrono::nanoseconds steady,
	std::chrono::nanoseconds system, std::chrono::nanoseconds turn)
{
	const auto gap = steady > system ? steady - system : system - steady;
	return steady >= turn || system >= turn
		|| gap > bv_clock_tolerance(turn);
}

/// What the result @p r of @p solver's checkSat says. A search that its allowance
/// (`rlimit`) cut short can report a plain `sat` of a question that has no model:
/// unknown. One that ended before is the search without an allowance. Nested
/// elimination can lose a part of its search while units are left, and then either
/// answer can be wrong: with an allowance it says nothing.
inline bv_sat_status bv_verdict_of(const cvc5::Solver& solver, const cvc5::Result& r) {
	const auto v = bv_status_of(r);
	const auto units = std::stoull(solver.getOption("rlimit"));
	if (!units) return v;
	if (solver.getOption("cegqi-nested-qe") == "true") return bv_sat_status::unknown;
	return v == bv_sat_status::sat && static_cast<uint64_t>(solver.getStatistics()
			.get("resource::resourceUnitsUsed").getInt()) >= units
		? bv_sat_status::unknown : v;
}

/// The verdict of @p solver's single checkSat in a turn of @p turn; nullopt when it
/// was cut off, also where cvc5 says something: a search it stops in the middle can
/// end in a plain `sat` of a question that has no model. So the check runs under a
/// `tlimit-per` of the turn plus twice `bv_clock_tolerance`, and is judged by
/// `bv_check_cut_off`. This guards the result, but cannot interrupt a
/// long preprocessing step during which cvc5 does not consult its clock.
inline std::optional<bv_sat_status> bv_check_sat_within(cvc5::Solver& solver,
	std::chrono::milliseconds turn)
{
	using namespace std::chrono;
	check_limits();
	if (turn <= milliseconds::zero()) return std::nullopt;
	const auto limit = ceil<milliseconds>(turn + 2 * bv_clock_tolerance(turn));
	solver.setOption("tlimit-per", std::to_string(limit.count()));
	const auto steady_start = steady_clock::now();
	const auto system_start = system_clock::now();
	const auto r = solver.checkSat();
	const auto system_end = system_clock::now();
	const auto steady_end = steady_clock::now();
	check_limits();
	if (bv_check_cut_off(steady_end - steady_start, system_end - system_start,
			turn)
		|| (r.isUnknown() && r.getUnknownExplanation()
			== cvc5::UnknownExplanation::TIMEOUT)) return std::nullopt;
	return bv_verdict_of(solver, r);
}

// A user's clock must run even during cvc5 preprocessing. Internal
// turns alone do not justify forking every small check.
inline bool bv_timed_child(std::chrono::steady_clock::time_point deadline) {
	return bounded_calls_available() && (limits_deadline()
		|| (bv_solve_timeout && deadline != std::chrono::steady_clock::time_point::max()));
}

template <typename Terms>
bool bv_quick_circuit(const Terms& terms, std::vector<typename Terms::term> todo,
	bool both_signs);

/// Whether the check of @p solver first gets a slice in the process: one decided at
/// once pays no child, which costs more than most small checks. cvc5 looks at no
/// clock while it writes a circuit, so under a user's clock only a small one does.
inline bool bv_slice_first(const cvc5::Solver& solver,
	std::chrono::steady_clock::time_point deadline)
{
	return bv_check_deadline(deadline) - std::chrono::steady_clock::now()
			> bv_cancel_slice
		&& (!bv_timed_child(deadline)
			|| bv_quick_circuit(cvc5_terms::current(),
				solver.getAssertions(), false));
}

// run_bounded enforces the command deadline in the parent, including
// while cvc5 is preprocessing. Only the possibly earlier question or
// turn deadline has to be passed to it.
inline bv_sat_status bv_child_check(
	const std::function<bv_sat_status()>& work,
	std::chrono::steady_clock::time_point deadline, bool& ran_out, bool own_bound,
	diag::report& failure = pending_report())
{
	using namespace std::chrono;
	check_limits();
	const auto now = steady_clock::now();
	if (deadline <= now) return bv_time_up(ran_out, own_bound);
	const auto left = deadline == steady_clock::time_point::max()
		? no_bound_ms : static_cast<uint64_t>(ceil<milliseconds>(deadline - now).count());
	auto out = run_bounded([&] { return static_cast<uint8_t>(work()); }, left);
	check_limits();
	if (out.status == bounded_outcome::done && steady_clock::now() >= deadline)
		out.status = bounded_outcome::timed_out;
	// A handled timeout names the user's option. Keep the child's
	// kill diagnostic out of the report of the enclosing command.
	if (out.status == bounded_outcome::timed_out && bv_timed_child(deadline))
		out.rep = diag::report{};
	return bv_bounded_verdict(std::move(out), ran_out, failure, own_bound);
}

/**
 * @brief The verdict of @p solver's single checkSat, cut off at @p deadline.
 *
 * A check with a deadline in the process uses `bv_check_sat_within`. One cut off gives
 * unknown, sets @p ran_out and notes the budget for the boundary of the unit of
 * work (`note_time_budget_exhausted`).
 * @param solver Solver holding the asserted question.
 * @param deadline When the check is cut off; `time_point::max()` leaves it
 * unbounded. The deadline of a limit of the command (global_limits.h)
 * bounds it too, since cvc5 stops at no limit of tau's: a check cut off
 * past it ends the command with that limit (check_limits), as the bits do.
 * @param ran_out Out: set to `true` when the budget ran out; never cleared.
 * @param own_bound Whether `bv_solve_timeout` gives @p deadline; the note of
 * a cut-off says so.
 * @param again Makes a new solver for a verdict check. With fork a check under
 * a limit or a token goes to a child, after a slice here where bv_slice_first
 * says so. A caller needing the solver itself for a model leaves @p again empty.
 * @param failure The error of a child that could not give an answer.
 * @return The verdict; unknown when cvc5 gave up or the budget ran out.
 */
inline bv_sat_status bv_check_sat(cvc5::Solver& solver,
	std::chrono::steady_clock::time_point deadline, bool& ran_out,
	bool own_bound = false,
	const std::function<std::unique_ptr<cvc5_solver>()>& again = {},
	diag::report& failure = pending_report())
{
	using namespace std::chrono;
	const auto at = bv_check_deadline(deadline);
	const bool slice = again && bv_slice_first(solver, deadline);
	if (again && (bv_timed_child(deadline) || (slice
		&& bounded_calls_available() && bv_check_is_watched())))
	{
		if (slice) {
			if (auto v = bv_check_sat_within(solver, bv_cancel_slice))
				return *v;
			check_limits();
			LOG_DEBUG << "Bitvector check not decided in its first slice: "
				"asked in a child process";
		}
		return bv_child_check([&] {
			const auto fresh = slice ? again() : nullptr;
			cvc5::Solver& asked = fresh ? *fresh : solver;
			return bv_verdict_of(asked, asked.checkSat()); },
			deadline, ran_out, own_bound, failure);
	}
	if (at == steady_clock::time_point::max()) {
		check_limits();
		const auto result = solver.checkSat();
		check_limits();
		return bv_verdict_of(solver, result);
	}
	// Rounding down the last fraction of a command millisecond would
	// report a bit-vector timeout before the command clock expired.
	const auto left = at - steady_clock::now();
	const auto turn = at < deadline ? ceil<milliseconds>(left)
		: duration_cast<milliseconds>(left);
	if (auto v = bv_check_sat_within(solver, turn)) return *v;
	LOG_DEBUG << "Bitvector check cut off at its turn: unknown";
	return bv_time_up(ran_out, own_bound);
}

/**
 * @brief bv_check_sat for a check whose model is read from the solver after it.
 *
 * A command that can be cancelled or has a memory limit (bv_check_is_watched)
 * asks it in slices of doubling length and looks at its token and its memory
 * between two of them: a cancellation waits at most as long as the check has
 * taken so far, and the slices cut off take together no longer than the last.
 * The search does not depend on the slice, so the model is the one of an
 * uncut check.
 * @param first The solver of the first slice.
 * @param restart Gives the solver of the next slice; the one before is gone
 * then, and its term manager may be too.
 */
template<typename Restart>
inline bv_sat_status bv_model_slices(cvc5::Solver& first, Restart restart,
	std::chrono::steady_clock::time_point deadline, bool& ran_out, bool own_bound)
{
	using namespace std::chrono;
	auto* solver = &first;
	if (bv_check_is_watched()) {
		const auto at = bv_check_deadline(deadline);
		// the last slice is the check with its deadline, below
		for (milliseconds slice = bv_cancel_slice;
			at - steady_clock::now() > slice; slice *= 2)
		{
			if (auto v = bv_check_sat_within(*solver, slice)) return *v;
			check_limits();
			solver = &restart();
		}
	}
	return bv_check_sat(*solver, deadline, ran_out, own_bound);
}

/**
 * @brief The widest product of two values a table of @p nodes can hold, by
 * the measured size of its BDD: about 85 thousand nodes at 10 bits and
 * seven times more every two bits, in the quarter of the table a product
 * gets (cvc5_bitblast_sat). A wider one would fill the table on a product
 * that cannot fit, so the attempt declines it at once instead.
 * @param nodes The node budget of the table.
 * @return At least cvc5_bitblast_product_width.
 */
inline size_t bv_product_width_within(size_t nodes) {
	size_t width = cvc5_bitblast_product_width;
	for (size_t size = 85000; size / 3 * 8 <= nodes / 4; size = size / 3 * 8)
		++width;
	return width;
}

inline constexpr size_t bv_max_table_nodes =
	std::min<size_t>(data_bdd::max_ids - 1, SIZE_MAX / 8);

/// Retry a table that ran out of room. Its size determines which products
/// fit. A smaller last table could hand a model to a different solver, so
/// only the node setting and the representation bound the doubling. The
/// BDD checks the command limits and the original question deadline.
inline std::optional<bool> bv_decide_on_growing_bits(const word_terms& words,
	word_term question, size_t max_width,
	std::chrono::steady_clock::time_point deadline, bool& late,
	bit_model* model = nullptr, bool after_cvc5 = false)
{
	late = false;
	size_t nodes = std::max(bv_bitblast_max_nodes, size_t{ 1 });
	const size_t cap = after_cvc5 ? bv_max_table_nodes
		: std::min(bv_bitblast_retry_max_nodes, bv_max_table_nodes);
	if (!after_cvc5 && nodes > cap) {
		LOG_DEBUG << "No room for the bits past a table of " << cap
			<< " nodes";
		return std::nullopt;
	}
	for (;;) {
		// Past half the cap, one more attempt with the wider products it holds.
		nodes = nodes > cap / 2 ? cap : 2 * nodes;
		const size_t product = after_cvc5 && nodes == cap
			? SIZE_MAX : bv_product_width_within(nodes);
		bool outgrown = false;
		auto v = cvc5_bitblast_sat(words, question, max_width, nodes, deadline,
			&late, product, &outgrown, model);
		if (v) {
			LOG_DEBUG << (after_cvc5 ? "cvc5 left it unknown, decided"
				: "Decided") << " on the bits (BDD, " << nodes
				<< " nodes): " << (*v ? "sat" : "unsat");
			return v;
		}
		if (late || !outgrown) return std::nullopt;
		if (nodes >= cap) {
			LOG_DEBUG << "The bits outgrew a table of " << nodes << " nodes";
			return std::nullopt;
		}
	}
}

// Under quantifier alternation or a functional quantifier cvc5's
// instantiation does not finish past a few bits on what the bits
// declined for want of room (`all x ex y (y * y = x * x)` at 16
// bits, a fex of a product of two values): the bits try again on
// larger tables first. A refusal or a full last table leaves the
// question to cvc5. A timeout ends the question.
// Only up to bv_bitblast_max_width, also with a fex or fall: the
// bits of wider values that outgrew the first table hardly fit in
// any.
inline std::optional<bool> bv_try_bits(const word_terms& words,
	word_term question, size_t width, size_t nodes,
	std::chrono::steady_clock::time_point deadline, bool& late, bool retry,
	bit_model* model = nullptr)
{
	bool outgrown = false;
	auto v = cvc5_bitblast_sat(words, question, width, nodes, deadline, &late,
		cvc5_bitblast_product_width, &outgrown, model);
	if (v || late || !outgrown || !retry) return v;
	return bv_decide_on_growing_bits(words, question, bv_bitblast_max_width,
		deadline, late, model);
}

// cvc5's incomplete instantiation can leave a question unknown with
// time to spare. The last table admits every product width, including
// two 32-bit factors. Only the user's limits and the id space bound it.
inline std::optional<bool> bv_decide_what_cvc5_left(const word_terms& words,
	word_term question, std::chrono::steady_clock::time_point deadline,
	bool& late)
{
	return bv_decide_on_growing_bits(words, question, SIZE_MAX, deadline, late,
		nullptr, true);
}

// On the second attempt at a product, let cvc5 try values named by
// other quantifiers of the same sort. Each binder here names one variable.
inline cvc5::Term bv_share_named_values(const cvc5::Term& question) {
	using cvc5::Kind;
	using cvc5::Term;
	std::unordered_map<Term, Term> done;
	std::unordered_map<cvc5::Sort, Term> pools;
	std::vector<Term> todo{ question };
	while (!todo.empty()) {
		poll_limits();
		const Term t = todo.back();
		std::vector<Term> parts;
		const size_t open = todo.size();
		// a list of variables and the terms of an atom stay as they are
		for (size_t i = 0; i < t.getNumChildren(); ++i)
			if (!t[i].getSort().isBoolean()) parts.push_back(t[i]);
			else if (auto it = done.find(t[i]); it != done.end())
				parts.push_back(it->second);
			else todo.push_back(t[i]);
		if (todo.size() > open) continue;
		todo.pop_back();
		const Kind k = t.getKind();
		if (k == Kind::FORALL || k == Kind::EXISTS) {
			const Term x = t[0][0];
			auto& pool = pools[x.getSort()];
			if (pool.isNull()) pool = cvc5_term_manager.mkConst(
				cvc5_term_manager.mkSetSort(x.getSort()), "values");
			parts.push_back(cvc5_term_manager.mkTerm(
				Kind::INST_PATTERN_LIST, {
				cvc5_term_manager.mkTerm(Kind::INST_POOL, { pool }),
				cvc5_term_manager.mkTerm(Kind::SKOLEM_ADD_TO_POOL,
					{ x, pool }) }));
		}
		done.emplace(t, parts.empty() ? t
			: cvc5_term_manager.mkTerm(t.getOp(), parts));
	}
	return done.at(question);
}

// An answer that comes within its allowance counts, in either polarity of a
// closed question (bv_verdict_of). The caller supplies the same user deadline
// for every attempt. A null result of ask means that deadline or a failure
// stopped the entire question.
// If the turns alone ran out, return no verdict and leave the unrestricted
// decision available.
inline std::optional<bv_sat_status> bv_check_sat_or_negation(
	const cvc5::Term& question, bool alternating, const auto& ask,
	bool quick = false, bool both_signs = true)
{
	using enum bv_sat_status;
	const size_t units = quick ? bv_quick_units : bv_question_units;
	auto own = ask(question, alternating, units);
	if (!own || *own != unknown) return own.value_or(unknown);
	if (!both_signs) return std::nullopt;
	if (!quick) {
		auto hinted = ask(bv_share_named_values(question), alternating, units);
		if (!hinted || *hinted != unknown) return hinted.value_or(unknown);
	}
	// A negation can introduce an alternation that the original gate
	// did not count.
	auto other = ask(make_term_not(question), true,
		quick ? bv_quick_units : bv_negation_units);
	if (!other) return unknown;
	if (*other == unknown) return std::nullopt;
	return *other == unsat ? sat : unsat;
}

// Count the circuit after translation, where the operations of a float are
// visible too. A closed quantified question can build it in both polarities.
template <typename Terms>
bool bv_quick_circuit(const Terms& terms, std::vector<typename Terms::term> todo,
	bool both_signs)
{
	size_t left = both_signs ? bv_quick_gates / 2 : bv_quick_gates;
	std::unordered_set<typename Terms::term> seen;
	while (!todo.empty()) {
		poll_limits();
		const auto t = todo.back();
		todo.pop_back();
		const size_t count = terms.count(t);
		if (!count || !seen.insert(t).second) continue;
		const auto k = terms.kind(t);
		if (const size_t width = terms.width(t)) {
			if (width > left) return false;
			const size_t gates = k == Kind::BITVECTOR_MULT
				|| k == Kind::BITVECTOR_UDIV || k == Kind::BITVECTOR_UREM
				? width * width : width;
			if (gates > left) return false;
			left -= gates;
		}
		for (size_t i = cvc5_first_input(k); i < count; ++i)
			todo.push_back(terms.operand(t, i));
	}
	return true;
}

// A formula without binders is its own matrix. A positive existential
// can become a free constant. A closed universal
// holds exactly when its negated matrix is unsatisfiable, so invert the
// verdict too. With a free y this would require every y to work, where
// satisfiability asks only for some y. Keep the binders in that case.
template <NodeType node>
tref bv_decision_matrix(tref form, bool& invert) {
	using tau = tree<node>;
	const bool ex = tau::get(form).find_top(is<node, tau::wff_ex>) != nullptr;
	const bool all = tau::get(form).find_top(is<node, tau::wff_all>) != nullptr;
	if (!ex && !all) return form;
	if (all && (ex || !get_free_vars<node>(form).empty())) return nullptr;

	const auto kind = all ? tau::wff_all : tau::wff_ex;
	// The nodes with a binder in them. Only these are walked in every place
	// they stand in, and the second place of one ends the walk.
	subtree_set<node> binding;
	auto find = [&](tref x) {
		const tau& t = tau::get(x);
		bool binds = t.is(kind);
		for (tref c : t.children()) binds = binds || binding.contains(c);
		if (binds) binding.insert(x);
		return true;
	};
	post_order<node>(form).search_unique(find);
	subtree_map<node, int> bound;
	std::vector<std::pair<tref, bool>> stack{{form, false}};
	while (!stack.empty()) {
		poll_limits();
		auto [n, negated] = stack.back();
		stack.pop_back();
		if (!n) continue;
		const tau& t = tau::get(n);
		if (t.is(tau::wff_neg)) negated = true;
		if (t.is(kind) && (negated || !is<node>(t.first(), tau::variable)
			|| ++bound[t.first()] > 1)) return nullptr;
		for (tref c : t.children())
			if (binding.contains(c)) stack.emplace_back(c, negated);
	}
	// Pulling ex x across A needs x absent from FV(A). With distinct
	// binders every outside occurrence is free in the whole formula.
	if (ex)
		for (tref v : get_free_vars<node>(form))
			if (bound.contains(v)) return nullptr;

	auto drop = [kind](tref n) -> tref {
		const tau& t = tau::get(n);
		return t.is(tau::wff) && t.child_is(kind) ? t[0].second() : n;
	};
	for (;;) { // binders nest; peel until none is left
		tref next = pre_order<node>(form).apply_unique(drop, while_is_formula<node>);
		if (next == form) break;
		form = next;
	}
	invert = all;
	return all ? tau::build_wff_neg(form) : form;
}

// A handled timeout can be followed by a cache clear or a tree collection
// in the same command. Keep the question alive until its command ends.
struct spent_bv_questions {
	struct attempt { htref question; size_t seconds; };
	std::map<std::pair<tref, closed_decision>, attempt> attempts;
};

/** @internal @copydoc bv_formula_sat_status @endinternal */
template <NodeType node>
result<std::optional<bv_sat_status>> bv_formula_sat_status(tref form,
	closed_decision decision)
{
	// A cached verdict or a small circuit may reach no polling loop.
	check_limits();
	using tau = tree<node>;
	using res = result<std::optional<bv_sat_status>>;
	res rep;
	LOG_TRACE << "bv_formula_sat_status/form: " << LOG_FM(form);
	const bool linear = decision == closed_decision::linear;
	LOG_TRACE << "bv_formula_sat_status/linear: " << LOG_VAL(linear);
	const bool quick = decision == closed_decision::quick;
	bool ran_out = false;

	// Once a budget ran out the unit of work has no answer to give,
	// even if a later question happens to be in the cache.
	if (!time_budget_exhausted().empty())
		return res{}.with_value(bv_sat_status::unknown);

	const tref key = tau::trim_right_sibling(form);
#ifdef TAU_CACHE
	// One row for a question, with the answer of each decision in it, a
	// translation decline included. The width and the mode of arithmetic stand
	// on the nodes. Changing cvc5 options clears the table via
	// semantic_options_fingerprint.
	using answers = std::array<std::optional<std::optional<bv_sat_status>>, 3>;
	using cache_t = std::unordered_map<tref, answers>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	if (auto it = cache.find(key); it != end(cache))
		if (const auto& known = it->second[static_cast<size_t>(decision)])
			return res{}.with_value(*known);
#endif
	bool own_bound = false, invert = false, qf = false;
	const auto deadline = bv_question_deadline(&own_bound);
	auto& spent = limits().spent_bv;
	if (spent && bv_solve_timeout) {
		const auto it = spent->attempts.find({ key, decision });
		if (it != spent->attempts.end() && bv_solve_timeout <= it->second.seconds)
			return res{}.with_value(bv_time_up(ran_out, own_bound));
	}
	auto memo = [&](std::optional<bv_sat_status> r) {
		check_limits();
		// A sweep's shorter turn says nothing about a full attempt.
		if (ran_out && own_bound && bv_solve_timeout && limits().depth) {
			if (!spent) spent = std::make_shared<spent_bv_questions>();
			spent->attempts[{ key, decision }] = { tau::geth(key), bv_solve_timeout };
		}
#ifdef TAU_CACHE
		if (ran_out) return res{}.with_value(r);
		// An answer goes to another decision only where that one would give it
		// too: else what it says would hang on the questions before it. All read
		// the formula alike. A matrix is one way for plain and linear, and plain
		// goes on until it has a verdict. Quick and linear can leave one open.
		auto gives = [&](closed_decision other) {
			if (other == decision || !r) return true;
			if (other == closed_decision::quick
				|| (quick && *r == bv_sat_status::unknown)) return false;
			return qf || (quick && other == closed_decision::plain);
		};
		answers& row = cache[key];
		for (auto d : { closed_decision::plain, closed_decision::linear,
			closed_decision::quick })
				if (gives(d)) row[static_cast<size_t>(d)].emplace(r);
#endif
		return res{}.with_value(r);
	};
	// A functional quantifier binds in both polarities. Otherwise an
	// eligible matrix lets cvc5 bitblast eagerly in QF_BV.
	const bool functional =
		tau::get(form).find_top(is_functional_quantifier<node>) != nullptr;
	const tref matrix = bv_quantifier_free_decision && !functional
		? bv_decision_matrix<node>(form, invert) : nullptr;
	qf = matrix != nullptr;
	if (qf) {
		form = matrix;
		LOG_DEBUG << "Binders dropped, deciding the quantifier-free matrix"
			<< (invert ? " (universal: negated, verdict inverted)" : "")
			<< ": " << LOG_FM(form);
	}
	// Try a bounded cvc5 query before allocating larger bit tables.
	if (!qf && !functional && decision == closed_decision::plain) {
		auto probe = bv_formula_sat_status<node>(form, closed_decision::quick);
		if (probe.has_error()) return probe;
		const auto early = std::move(probe).value_or(std::nullopt);
		if (!time_budget_exhausted().empty())
			return res{}.with_value(bv_sat_status::unknown);
		if (early && *early != bv_sat_status::unknown) return memo(early);
	}
	// On interleaved all/ex past bv[8] cvc5 stalls without outer
	// instantiation. Independent branches need no strategy change.
	const bool alternating = !qf && has_alternating_quantifiers<node>(form);
	// Decision-only preprocessing is safe here since no model is read.
	const cvc5_option_set set = linear ? cvc5_option_set::nested_qe
		: cvc5_options;

	word_terms words;
	subtree_map<node, word_term> free_words;
	word_term on_bits{};
	auto unread = [&] {
		if (rep.has_error()) return std::move(rep);
		LOG_DEBUG << "Failed to translate the formula to cvc5: " << LOG_FM(form);
		return memo(std::nullopt);
	};
	// With quantifiers the linear decision asks cvc5 alone.
	if (qf || !linear) {
		const auto read = rep.merge_take(
			bv_read_words<node>(form, words, free_words));
		if (!read) return unread();
		on_bits = *read;
	}
	const bool both_signs = !qf && !linear && free_words.empty();
	const bool small = !quick
		|| bv_quick_circuit(words, { on_bits }, both_signs);
	if (!small && !both_signs) return memo(bv_sat_status::unknown);
	if (!qf) LOG_DEBUG << "Formula to decide"
		<< (alternating ? " (alternating quantifiers)" : "")
		<< ": " << LOG_FM(form);
	auto verdict = [invert](bool sat) {
		return sat != invert ? bv_sat_status::sat : bv_sat_status::unsat;
	};
	// The linear caller already swept the bits. A matrix gets a small
	// table so a wide one reaches cvc5 cheaply. A functional quantifier
	// gets one try at any width, one circuit per bit. cvc5 times out
	// proving that no input sets a bit of (fex x (x + x:bv[17])) = 131070.
	// The bits and cvc5 spend the same deadline.
	const size_t bits_width = bv_bitblast_max_width && functional
		? SIZE_MAX : bv_bitblast_max_width;
	size_t bits_nodes = bv_bitblast_max_nodes;
	if (qf) bits_nodes = bv_bitblast_qf_max_nodes;
	else if (linear) bits_nodes = 0;
	else if (quick) bits_nodes = std::min(bits_nodes, bv_bitblast_qf_max_nodes);
	auto bits = [&](size_t width, size_t nodes, bool retry) -> std::optional<bv_sat_status> {
		if (!nodes) return std::nullopt;
		bool late = false;
		const auto v = bv_try_bits(words, on_bits, width, nodes, deadline, late,
			retry);
		if (late) return bv_time_up(ran_out, own_bound);
		if (!v) return std::nullopt;
		LOG_DEBUG << (qf ? "Quantifier-free matrix decided" : "Decided")
			<< " on the bits (BDD): " << (*v ? "sat" : "unsat");
		return verdict(*v);
	};
	const bool retry = !quick && (alternating || functional);
	// What is not small stays on the bits.
	bv question;
	if (small) {
		if (auto v = bits(bits_width, bits_nodes, retry)) return memo(v);
		subtree_map<node, bv> vars, free_vars;
		auto term = rep.merge_take(bv_eval_node<node>(form, vars, free_vars));
		if (!term) return unread();
		question = std::move(*term);
	}
	// Use a fresh nonincremental solver for each query.
	auto ask = [&](const cvc5::Term& term, bool gate, size_t units)
		-> std::optional<bv_sat_status>
	{
		auto holding = [&] {
			check_limits();
			auto s = std::make_unique<cvc5_solver>();
			if (qf) config_cvc5_solver_quantifier_free(*s);
			else config_cvc5_solver(*s, true, gate, set);
			if (units) s->setOption("rlimit", std::to_string(units));
			s->assertFormula(term);
			return s;
		};
		const auto v = bv_check_sat(*holding(), deadline, ran_out, own_bound,
			std::cref(holding), rep.report());
		if (ran_out || rep.has_error()) return std::nullopt;
		return v;
	};
	if (qf) ++bv_quantifier_free_decisions;
	else if (small && set != cvc5_option_set::nested_qe && (quick || both_signs)) {
		const auto v = bv_check_sat_or_negation(question, alternating,
			ask, quick, both_signs);
		if (rep.has_error()) return rep;
		if (v) return memo(v);
	}
	if (quick && !qf) {
		// A closed question too large for cvc5 setup can still fit
		// a bounded table. Skip a table already tried at this size.
		const size_t nodes = std::min(bv_quick_nodes, bv_bitblast_max_nodes);
		if (!ran_out && both_signs && (!small || bits_nodes < nodes)) {
			const size_t width = std::min(bits_width, cvc5_bitblast_product_width);
			if (auto v = bits(width, nodes, false)) return memo(v);
		}
		return memo(bv_sat_status::unknown);
	}
	const auto result = ask(question, alternating, quick ? bv_quick_units : 0)
		.value_or(bv_sat_status::unknown);
	if (rep.has_error()) return rep;
	LOG_DEBUG << "Verdict of cvc5" << (qf ? " on the quantifier-free matrix" : "")
		<< ": " << (result == bv_sat_status::sat ? "sat"
			: result == bv_sat_status::unsat ? "unsat" : "unknown");
	if (result != bv_sat_status::unknown)
		return memo(verdict(result == bv_sat_status::sat));
	// A matrix uses its own solver. The linear caller runs its own sweep.
	if (!qf && !ran_out && !linear) {
		bool late = false;
		if (auto v = bv_decide_what_cvc5_left(words, on_bits, deadline, late))
			return memo(verdict(*v));
		if (late) return memo(bv_time_up(ran_out, own_bound));
	}
	return memo(result);
}

// Copy children before their parent, from left to right. Source IDs
// identify sharing, including distinct constants with the same name,
// and never order the new terms.
inline std::unordered_map<uint64_t, cvc5::Term> cvc5_copy_bv_terms(
	const cvc5::Term& root, cvc5::TermManager& tm)
{
	using namespace cvc5;
	std::unordered_map<uint64_t, Term> copy;
	std::vector<Term> children;
	auto build = [&](const Term& x) -> Term {
		const Kind k = x.getKind();
		if (k == Kind::CONST_BOOLEAN) return tm.mkBoolean(x.getBooleanValue());
		if (k == Kind::CONST_BITVECTOR)
			return tm.mkBitVector(x.getSort().getBitVectorSize(),
				x.getBitVectorValue(2), 2);
		if (k == Kind::CONSTANT || k == Kind::VARIABLE) {
			const Sort s = x.getSort();
			const Sort sort = s.isBoolean() ? tm.getBooleanSort()
				: tm.mkBitVectorSort(s.getBitVectorSize());
			const auto name = x.hasSymbol() ? std::optional(x.getSymbol()) : std::nullopt;
			return k == Kind::CONSTANT ? tm.mkConst(sort, name) : tm.mkVar(sort, name);
		}
		children.clear();
		for (size_t i = 0; i < x.getNumChildren(); ++i)
			children.push_back(copy.at(x[i].getId()));
		if (!x.hasOp() || !x.getOp().isIndexed()) return tm.mkTerm(k, children);
		// Tau's extracts and extensions have unsigned 32-bit indices.
		Op op = x.getOp();
		std::vector<uint32_t> indices;
		for (size_t i = 0; i < op.getNumIndices(); ++i)
			indices.push_back(op[i].getUInt32Value());
		return tm.mkTerm(tm.mkOp(k, indices), children);
	};
	cvc5_post_order(cvc5_terms::current(), root,
		[&](const Term& t) { return copy.contains(t.getId()); },
		[&](const Term& t) {
			copy.emplace(t.getId(), build(t));
			return true;
		});
	return copy;
}

// Only values in the persistent manager may enter a Tau tree. A missing
// free constant has no bearing on the formula and takes zero.
template <NodeType node, typename Terms, typename Read>
inline subtree_map<node, bv> bv_read_model(const Terms& terms,
	const subtree_map<node, typename Terms::term>& free_vars, Read read)
{
	subtree_map<node, bv> model;
	for (const auto& [var, x] : free_vars) {
		poll_limits();
		const auto width = static_cast<uint32_t>(terms.width(x));
		const auto& bits = read(x, width);
		model.emplace(var, bits.empty()
			? cvc5_term_manager.mkBitVector(width, uint64_t{ 0 })
			: cvc5_term_manager.mkBitVector(width, bits, 2));
	}
	check_limits();
	return model;
}

/// Whether the next bit of @p var, below the bits @p above, is 1 in the greatest
/// value (@p maximum) or the least one. The top bit of an int[n] or a float[e,p]
/// is its sign, clear in the greatest value; of two negative floats the one of the
/// greater bits is the lesser.
template <NodeType node>
bool bv_extreme_bit(tref var, bool maximum, const std::string& above) {
	const size_t type = tree<node>::get(var).get_ba_type();
	const bool is_float = is_float_type_family<node>(type);
	return maximum != (above.empty()
		? is_float || is_int_type_family<node>(type)
		: is_float && above.front() == '1');
}

/// The free variables as an extreme settles them: those of @p order first and as
/// listed, then the others as they stand in @p free_vars.
template <NodeType node, typename Term>
trefs bv_extreme_order(const subtree_map<node, Term>& free_vars, const trefs& order) {
	subtree_map<node, size_t> priority;
	for (size_t i = 0; i < order.size(); ++i)
		priority.try_emplace(untype<node>(order[i]), i);
	auto rank = [&](tref var) {
		const auto it = priority.find(untype<node>(var));
		return it == priority.end() ? order.size() : it->second;
	};
	trefs vars;
	for (const auto& [var, _] : free_vars) vars.push_back(var);
	std::ranges::stable_sort(vars, {}, rank);
	return vars;
}

// Try the bits first under alternation, just as for decisions. Even
// on two bits cvc5 can spend minutes choosing o[0] so every i[1] has
// an answer in the first step of
// always ([t > 0] -> (i[t]:bv[2] * (o[t-1]:bv[2] | o[t]:bv[2]))
//                  < ((o[t-1]:bv[2] & i[t]:bv[2]) ^ {3}:bv[2])).
// An extreme is the same whoever finds it, so the bits also try it without
// alternation, in a small table of @p nodes: one walk for each bit reads it. nullopt
// is a decline, or a timeout, which ends the question.
template <NodeType node>
std::optional<bool> bv_model_on_bits(const word_terms& words, word_term question,
	const subtree_map<node, word_term>& free_vars, std::optional<bool> maximum,
	const trefs& order, size_t nodes, bool retry,
	std::chrono::steady_clock::time_point deadline, bool& late,
	std::optional<subtree_map<node, bv>>& model)
{
	bit_model found;
	const trefs vars = maximum ? bv_extreme_order<node>(free_vars, order) : trefs{};
	for (tref var : vars) found.order.push_back(free_vars.at(var));
	if (maximum) found.wanted = [&](size_t i, const std::string& above) {
		return bv_extreme_bit<node>(vars[i], *maximum, above); };
	const auto v = bv_try_bits(words, question, bv_bitblast_max_width, nodes,
		deadline, late, retry, &found);
	if (!v) return std::nullopt;
	if (!*v) {
		LOG_DEBUG << "Bitvector system is unsat on the bits: no model";
		return false;
	}
	model = bv_read_model<node>(words, free_vars,
		[&](word_term x, uint32_t) { return found.values[x]; });
	LOG_DEBUG << "Model found on the bits (BDD)";
	return true;
}

#ifdef TAU_HAS_BOUNDED_CALL
// The parent reads only after the child's verdict byte arrives. The
// child's cvc5 terms cannot cross the fork, but their widths are known
// before the check, so the values fit in one shared buffer.
struct bv_child_values {
	char* bits = nullptr;
	size_t size = 0;
	~bv_child_values() { if (bits) ::munmap(bits, size); }
	bv_child_values() = default;
	bv_child_values(const bv_child_values&) = delete;
	bv_child_values& operator=(const bv_child_values&) = delete;

	std::optional<bv_sat_status> check(cvc5::Solver& solver, const std::vector<bv>& vars,
		std::chrono::steady_clock::time_point deadline, bool& ran_out, bool own_bound,
		diag::report& failure = pending_report())
	{
		for (const auto& x : vars) if (!x.isNull()) {
			poll_limits();
			const auto width = x.getSort().getBitVectorSize();
			if (width > SIZE_MAX - size) return std::nullopt;
			size += width;
		}
		if (size) {
			if (limits_memory()) require_memory(size);
			void* p = ::mmap(nullptr, size, PROT_READ | PROT_WRITE,
				MAP_SHARED | MAP_ANONYMOUS, -1, 0);
			if (p == MAP_FAILED) return std::nullopt;
			bits = static_cast<char*>(p);
		}
		return bv_child_check([&] {
			const auto verdict = bv_status_of(solver.checkSat());
			if (verdict == bv_sat_status::sat) {
				char* dst = bits;
				for (const auto& x : vars) if (!x.isNull()) {
					const auto value = solver.getValue(x).getBitVectorValue(2);
					dst = std::copy(value.begin(), value.end(), dst);
				}
			}
			return verdict;
		}, deadline, ran_out, own_bound, failure);
	}
};
#endif

// checkSat cannot safely be replayed on a shared or reset solver. Copying the
// question and all solver slices spend the budget up to @p deadline, which is
// bv_solve_timeout's where @p own_bound says so.
template <NodeType node>
std::optional<subtree_map<node, bv>> bv_model(const bv& expr,
	const subtree_map<node, bv>& free_vars, bool alternating,
	std::chrono::steady_clock::time_point deadline, bool own_bound,
	bv_sat_status& status, [[maybe_unused]] diag::report& failure)
{
	check_limits();
	bool ran_out = false;
	if (deadline != std::chrono::steady_clock::time_point::max()
		&& std::chrono::steady_clock::now() >= deadline) {
		status = bv_time_up(ran_out, own_bound);
		return std::nullopt;
	}
	// A fresh Solver alone still sees term IDs assigned by earlier
	// questions and cache hits. They can break ties between witnesses.
	// Even a discarded slice must leave no IDs in the next search.
	struct search {
		std::optional<cvc5::TermManager> tm;
		cvc5_solver solver;
		std::vector<bv> vars;
		// Closed questions have no witness to choose or copy.
		explicit search(bool closed)
			: solver(closed ? cvc5_term_manager : tm.emplace()) {}
	};
	std::optional<search> held;
	auto start = [&]() -> cvc5::Solver& {
		check_limits();
		auto& s = held.emplace(free_vars.empty());
		config_cvc5_solver(s.solver, false, alternating);
		if (!s.tm) {
			s.solver.assertFormula(expr);
			return s.solver;
		}
		const auto copy = cvc5_copy_bv_terms(expr, *s.tm);
		s.solver.assertFormula(copy.at(expr.getId()));
		s.vars.reserve(free_vars.size());
		for (const auto& [_, x] : free_vars) {
			auto it = copy.find(x.getId());
			// A free variable absent from the circuit may take zero.
			s.vars.push_back(it == copy.end() ? bv{} : it->second);
		}
		return s.solver;
	};
	auto* solver = &start();
	std::optional<bv_sat_status> verdict;
	const char* values = nullptr;
#ifdef TAU_HAS_BOUNDED_CALL
	bv_child_values shared;
	if (bv_timed_child(deadline)) {
		if (bv_slice_first(*solver, deadline)) {
			verdict = bv_check_sat_within(*solver, bv_cancel_slice);
			if (!verdict) solver = &start();
		}
		if (!verdict) {
			verdict = shared.check(*solver, held->vars, deadline, ran_out,
				own_bound, failure);
			if (verdict) values = shared.bits;
		}
	}
#endif
	status = verdict ? *verdict
		: bv_model_slices(*solver, start, deadline, ran_out, own_bound);
	if (status == bv_sat_status::sat) {
		size_t i = 0;
		return bv_read_model<node>(cvc5_terms::current(), free_vars,
			[&](const bv&, uint32_t width) {
			const bv& local = held->vars[i++];
			if (local.isNull()) return std::string{};
			if (!values) return held->solver.getValue(local).getBitVectorValue(2);
			const char* field = values;
			values += width;
			return std::string(field, width);
		});
	}
	if (status == bv_sat_status::unknown)
		LOG_DEBUG << "Bitvector system undecided by cvc5 (unknown): no model";
	else LOG_DEBUG << "Bitvector system is unsat: no model";
	return std::nullopt;
}

/**
 * @internal
 * @brief Moves @p model to the extreme of @p expr, bit by bit from the top.
 *
 * Without a quantifier (@p quantified) one solver takes the bits as assumptions and
 * keeps what it learned from one to the next. It has no fork and no slice, so
 * under a limit, a clock or a token of the user each bit is asked by bv_model, and
 * so is what the session leaves unknown.
 * @return `false` when a step stays undecided.
 * @endinternal
 */
template <NodeType node>
bool bv_tighten_model(bv expr,
	const subtree_map<node, bv>& free_vars, bool alternating, bool quantified,
	bool maximum, subtree_map<node, bv>& model, const trefs& order,
	diag::report& failure)
{
	bool in_session = !quantified;
	std::optional<cvc5_solver> session;
	auto model_with = [&](const bv& pin, bv_sat_status& status)
		-> std::optional<subtree_map<node, bv>>
	{
		bool own_bound = false;
		const auto deadline = bv_question_deadline(&own_bound);
		if (in_session && !bv_check_is_watched() && bv_check_deadline(deadline)
			== std::chrono::steady_clock::time_point::max())
		{
			check_limits();
			if (!session) {
				config_cvc5_solver_quantifier_free(session.emplace(), true);
				session->assertFormula(expr);
			}
			status = bv_status_of(session->checkSatAssuming(pin));
			check_limits();
			if (status == bv_sat_status::unsat) return std::nullopt;
			if (status == bv_sat_status::sat)
				return bv_read_model<node>(cvc5_terms::current(), free_vars,
					[&](const bv& x, uint32_t) {
						return cvc5_terms::digits(session->getValue(x)); });
			LOG_DEBUG << "The session left a bit of the extreme unknown: "
				"asked on its own";
		}
		in_session = false;
		session.reset();
		return bv_model<node>(make_term_and(expr, pin), free_vars, alternating,
			deadline, own_bound, status, failure);
	};
	for (tref var : bv_extreme_order<node>(free_vars, order)) {
		const bv x = free_vars.at(var);
		std::string above;
		for (size_t i = cvc5_terms::width(x); i-- > 0; ) {
			const bool wanted = bv_extreme_bit<node>(var, maximum, above);
			auto pin = [&](bool value) {
				return make_term_equal(make_bitvector_extract(x, i, i),
					make_bitvector_value(1, value));
			};
			bool is = cvc5_terms::digits(model.at(var))[above.size()] == '1';
			if (is != wanted) {
				auto status = bv_sat_status::unknown;
				auto better = model_with(pin(wanted), status);
				if (better) model = std::move(*better), is = wanted;
				else if (status != bv_sat_status::unsat) return false;
			}
			const bv found = pin(is);
			if (session) session->assertFormula(found);
			expr = make_term_and(expr, found);
			above += is ? '1' : '0';
		}
	}
	return true;
}

/**
 * @internal
 * @brief A model of @p form, tightened to an extreme when @p maximum is set:
 * the greatest for `true`, the least for `false`.
 *
 * The free variables are read as one number from the top bit down, those of
 * @p order first and as listed, and each bit takes the wanted value when a model
 * keeps it. For one variable that is the numeric extreme, for several the
 * lexicographic one. A step that stays undecided is an error: the model found is
 * then not known to be extreme.
 * @endinternal
 */
template <NodeType node>
result<std::optional<solution<node>>> solve_bv_model(const tref form,
	std::optional<bool> maximum, const trefs& order = {})
{
	check_limits();
	using tau = tree<node>;
	using res = result<std::optional<solution<node>>>;
	res r;
	LOG_TRACE << "solve_bv/form: " << LOG_FM(form);

	// Once a budget ran out, the unit of work asking has no answer to give.
	if (!time_budget_exhausted().empty()) {
		LOG_DEBUG << "Time budget already spent: no model is searched";
		return r.with_value(std::nullopt);
	}

	// nullopt is the answer that the formula has no model, and a caller
	// takes it as such (solve_paths drops the path, and with every path
	// dropped answers no solution). A formula the translator does not read
	// says nothing about its models: an error.
	auto unread = [&] {
		if (r.has_error()) return std::move(r);
		LOG_DEBUG << "Failed to translate the formula to cvc5: " << LOG_FM(form);
		return res(r.with_error(code::unsupported_operation,
			"the bitvector solver cannot read this formula, so it "
			"cannot tell whether it has a solution",
			{{label::value, truncate_for_message(TAU_TO_STR(form))}}));
	};
	const bool alternating = has_alternating_quantifiers<node>(form);
	const bool quantified = alternating || tau::get(form).find_top(
		is_logical_or_functional_quant<node>) != nullptr;
	size_t bits_nodes = bv_bitblast_max_nodes;
	if (!alternating) bits_nodes = maximum
		? std::min(bits_nodes, bv_bitblast_qf_max_nodes) : 0;
	std::optional<subtree_map<node, bv>> model;
	// The bits and cvc5 spend one question budget. A fallback must not start
	// a fresh clock.
	bool own_bound = false;
	const auto deadline = bv_question_deadline(&own_bound);
	if (bits_nodes) {
		word_terms words;
		subtree_map<node, word_term> free_words;
		const auto question = r.merge_take(
			bv_read_words<node>(form, words, free_words));
		if (!question) return unread();
		bool late = false;
		const auto sat = bv_model_on_bits<node>(words, *question, free_words,
			maximum, order, bits_nodes, alternating, deadline, late, model);
		check_limits();
		if (late) {
			LOG_DEBUG << "Time budget spent while solving on the bits: "
				"no model";
			bv_time_up(late, own_bound);
		}
		if (late || (sat && !*sat)) return r.with_value(std::nullopt);
	}
	if (!model) {
		subtree_map<node, bv> vars, free_vars;
		const auto expr = r.merge_take(bv_eval_node<node>(form, vars, free_vars));
		if (!expr) return unread();
		LOG_DEBUG << "Formula to solve, translated to cvc5: " << *expr;

		auto status = bv_sat_status::unknown;
		model = bv_model<node>(*expr, free_vars, alternating, deadline,
			own_bound, status, r.report());
		if (!model) {
			if (r.has_error()) return r;
			// unsat is no model. A question stopped by a time limit has
			// recorded that limit, which the unit of work answers with; any
			// other undecided question would be read as no model: an error.
			if (status == bv_sat_status::unsat
				|| !time_budget_exhausted().empty())
				return r.with_value(std::nullopt);
			return r.with_error(code::solver_error,
				"cvc5 did not decide this bitvector formula, so it is not "
				"known whether it has a solution",
				{{label::value, truncate_for_message(TAU_TO_STR(form))}});
		}
		if (maximum) {
			const bool tightened = bv_tighten_model<node>(*expr,
				free_vars, alternating, quantified, *maximum, *model,
				order, r.report());
			if (r.has_error()) return r;
			// As for the model above: a step stopped by a time limit has
			// recorded that limit, which the unit of work answers with, and
			// is no undecided search.
			if (!tightened && !time_budget_exhausted().empty())
				return r.with_value(std::nullopt);
			if (!tightened)
				return r.with_error(code::solver_error, messages::bv_extreme_undecided);
		}
	}
	solution<node> s;
	for (const auto& [tau_var, cte] : *model)
		s.emplace(tau::get(tau::bf, tau_var),
			tau::get(tau::bf, tau::get_ba_constant(cte,
				get_ba_type_tree<node>(bv_type_id_like<node>(
					tau::get(tau_var).get_ba_type(),
					cte.getSort().getBitVectorSize())))));
	LOG_DEBUG << "Bitvector system is sat, with the model: " << LOG_VAL(s);
	LOG_TRACE << "solve_bv/s: " << LOG_VAL(s);
	return r.with_value(std::move(s));
}

/** @internal @copydoc solve_bv(tref) @endinternal */
template <NodeType node>
result<std::optional<solution<node>>> solve_bv(const tref form) {
	return solve_bv_model<node>(form, std::nullopt);
}

/** @internal @copydoc solve_bv(const trefs&) @endinternal */
template<NodeType node>
result<std::optional<solution<node>>> solve_bv(const trefs& lits) {
	using tau = tree<node>;

	return solve_bv<node>(tau::build_wff_and(lits));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_BA_SOLVER_TMPL_H__
