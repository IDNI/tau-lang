// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_BA_SOLVER_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_BA_SOLVER_TMPL_H__

#include "boolean_algebras/bv/bv_ba.h" // Only for IDE resolution, not really needed.
#include "boolean_algebras/bv/parser/bitvector_parser.generated.h"
#include "backends/cvc5/cvc5_term_text.h"
#include "floating_point/float_calls.h"
#include "boolean_algebras/bv/float/float_terms.h"
#include "bounded_child.h"

#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <memory>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "bv_ba_solver"

namespace idni::tau_lang {

using namespace cvc5;
using namespace idni;

namespace bv_zero_extension_detail {

// A term and the width of the narrower value it is the zero-extension of.
struct narrowed { Term term; size_t width; };

// The binary digits of the bitvector constant @p t without leading zeros
// (empty for 0), so what is left is the number of bits the value needs.
inline std::string significant_bits(const Term& t) {
	const std::string digits = t.getBitVectorValue(2);
	const size_t first = digits.find('1');
	return first == std::string::npos ? std::string() : digits.substr(first);
}

// The constant with the significant digits @p sig at width @p width (which
// they must fit).
inline Term constant_of_width(const std::string& sig, size_t width) {
	return make_bitvector_value(width,
		std::string(width - sig.size(), '0') + sig, 2);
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
inline std::optional<narrowed> narrow_zero_extension(const Term& t,
	size_t hint, size_t& budget)
{
	if (budget == 0) return std::nullopt;
	--budget;
	switch (t.getKind()) {
	case Kind::BITVECTOR_ZERO_EXTEND: {
		const Term inner = t[0];
		const size_t width = inner.getSort().getBitVectorSize();
		if (hint != 0 && hint != width) return std::nullopt;
		return narrowed{ inner, width };
	}
	case Kind::CONST_BITVECTOR: {
		if (hint == 0) return std::nullopt;
		const std::string sig = significant_bits(t);
		if (sig.size() > hint) return std::nullopt;
		return narrowed{ constant_of_width(sig, hint), hint };
	}
	case Kind::BITVECTOR_XOR: case Kind::BITVECTOR_AND:
	case Kind::BITVECTOR_OR: {
		std::vector<std::optional<narrowed>> parts;
		size_t width = hint;
		for (size_t i = 0; i < t.getNumChildren(); ++i) {
			parts.push_back(narrow_zero_extension(t[i], hint, budget));
			if (width == 0 && parts.back()) width = parts.back()->width;
		}
		if (width == 0) return std::nullopt;
		// a constant operand waits for the width of its siblings
		std::vector<Term> operands;
		for (size_t i = 0; i < parts.size(); ++i) {
			if (!parts[i])
				parts[i] = narrow_zero_extension(t[i], width, budget);
			if (!parts[i] || parts[i]->width != width)
				return std::nullopt;
			operands.push_back(parts[i]->term);
		}
		return narrowed{ cvc5_term_manager.mkTerm(t.getKind(), operands),
			width };
	}
	case Kind::BITVECTOR_LSHR: {
		if (t[1].getKind() != Kind::CONST_BITVECTOR) return std::nullopt;
		auto value = narrow_zero_extension(t[0], hint, budget);
		if (!value) return std::nullopt;
		const size_t width = value->width;
		// An amount of width bits or more leaves 0 at either width. One
		// that does not fit width bits is therefore taken as width itself
		// (which fits, as width < 2^width).
		const std::string sig = significant_bits(t[1]);
		const Term amount = sig.size() > width
			? make_bitvector_value(width, static_cast<uint64_t>(width))
			: constant_of_width(sig, width);
		return narrowed{ make_bitvector_shr(value->term, amount), width };
	}
	default: return std::nullopt;
	}
}

// The two sides of an equation, narrowed to the one width they are both the
// zero-extension from, or nullopt when they are not (or already that
// width). Zero-extension is injective, so the sides are equal exactly when
// the narrowed sides are, and the comparison is decided at the narrow
// width: the cost of a quantified question grows steeply with the width.
inline std::optional<std::pair<Term, Term>> narrow_equation_sides(
	const Term& lhs, const Term& rhs)
{
	if (!lhs.getSort().isBitVector() || !rhs.getSort().isBitVector())
		return std::nullopt;
	const size_t full = lhs.getSort().getBitVectorSize();
	size_t budget = 64;
	auto a = narrow_zero_extension(lhs, 0, budget);
	auto b = narrow_zero_extension(rhs, 0, budget);
	// a side that is only a constant takes the width of the other
	if (a && !b) b = narrow_zero_extension(rhs, a->width, budget);
	else if (!a && b) a = narrow_zero_extension(lhs, b->width, budget);
	if (!a || !b || a->width != b->width || a->width >= full)
		return std::nullopt;
	return std::pair<Term, Term>{ a->term, b->term };
}

} // namespace bv_zero_extension_detail

// Forward declaration: the 3-arg convenience overload below calls this
// (textually later in the file) with an explicit template argument, which
// needs the memo-taking overload already declared for ordinary unqualified
// lookup to find it.
template <NodeType node>
result<bv> bv_eval_node(const typename tree<node>::traverser& form, subtree_map<node, bv>& vars,
			       subtree_map<node, bv>& free_vars, bv_eval_memo<node>& memo,
			       size_t& ctx_counter, size_t ctx);

// Entry overload: translate with a fresh memo and no binder active.
template <NodeType node>
result<bv> bv_eval_node(const typename tree<node>::traverser& form, subtree_map<node, bv>& vars,
			       subtree_map<node, bv>& free_vars) {
	// Fresh memo per top-level call: shared across the whole recursion but
	// must not survive past it (see the memo-taking overload below). ctx 0
	// is the "no binder active" context.
	bv_eval_memo<node> memo;
	size_t ctx_counter = 0;
	return bv_eval_node<node>(form, vars, free_vars, memo, ctx_counter, 0);
}

// Memoised worker. Caches tref -> cvc5::Term, keyed by (tref, ctx).
//
// A subtree's translation isn't context-free: `variable` resolves through
// `vars`, mutated (save/restore) by the binders (wff_all, wff_ex, bf_fall,
// bf_fex), which can shadow the same tref -- so a plain per-tref cache would
// replay a translation under the wrong binding.
//
// `ctx` identifies the enclosing binder instance instead (0 at top level,
// else a fresh ctx_counter value per binder entry). Each binder that binds
// is entered at most once per call (one that declines binds nothing, and a
// new entry gets a new context), so every subtree reached while
// that instance is live sees the same `vars` -- memoizing per (tref, ctx)
// is sound even under shadowing.
template <NodeType node>
result<bv> bv_eval_node(const typename tree<node>::traverser& form, subtree_map<node, bv>& vars,
			       subtree_map<node, bv>& free_vars, bv_eval_memo<node>& memo,
			       size_t& ctx_counter, size_t ctx) {
	using tau = tree<node>;
	using tt = typename tree<node>::traverser;

	// Carries only a genuine internal failure (see the default branches of
	// combine1 and combine2 below); an ordinary untranslatable-node decline
	// stays a value-less, error-less result.
	result<bv> r;

	// Walked with the library's pre_order visit, which is iterative: a
	// formula nests as deep as it likes, and a worker thread gets 512 KiB
	// on Darwin against 8 MiB on glibc, so recursing here is a crash.
	// `down` opens a node, `up` folds it once all its children are done.
	// There is no fold traversal in the tree API, so the children's
	// values are carried on an explicit value stack.

	// How a node consumes its children. Anything with no case below is a
	// leaf and evaluates to nullopt.
	enum kind { leaf, wrap, unary, binary, binder, call };
	auto kind_of = [](size_t nt) {
		switch (nt) {
		// wrappers: the value is the value of the single child.
		// bf_parenthesis is transparent too -- "(" bf ")" carries no
		// semantics of its own (needed_width/widen_term already treat it
		// as a pass-through, bv_widening.h), and bv_widening's own
		// `(x*y)'` shape, forced by the grammar around a complement/cast
		// operand, carries one.
		case tau::wff_always: case tau::wff_sometimes:
		case tau::wff: case tau::bf: case tau::bf_parenthesis:
		case tau::ctnvar:
			return wrap;
		// a functional quantifier binds its variable as these do; up
		// makes its join or meet over the values of the variable
		case tau::wff_all: case tau::wff_ex:
		case tau::bf_fall: case tau::bf_fex:	return binder;
		case tau::wff_neg: case tau::bf_neg: case tau::bf_cast:
			return unary;
		case tau::wff_and: case tau::wff_or:
		case tau::bf_eq: case tau::bf_neq:
		case tau::bf_lteq: case tau::bf_nlteq:
		case tau::bf_gt: case tau::bf_ngt:
		case tau::bf_gteq: case tau::bf_ngteq:
		case tau::bf_lt: case tau::bf_nlt:
		case tau::bf_add: case tau::bf_sub: case tau::bf_mul:
		case tau::bf_div: case tau::bf_mod:
		case tau::bf_and: case tau::bf_nand:
		case tau::bf_or: case tau::bf_nor:
		case tau::bf_xor: case tau::bf_xnor:
		case tau::bf_shl: case tau::bf_shr:
		case tau::bf_min: case tau::bf_max:	return binary;
		// a floating-point operation, of one to three operands
		case tau::bf_float_op:			return call;
		default:				return leaf;
		}
	};

	// The width of a type tree. Another algebra's type declines; so does a
	// bitvector type whose width is missing or out of range, and the
	// report of that width waits for the next boundary.
	auto width_or_decline = [](tref type_tree) -> std::optional<size_t> {
		if (!is_bv_type_family<node>(type_tree)) return std::nullopt;
		auto width = get_bv_size<node>(type_tree);
		if (!width.has_value())
			return note_pending_failure(std::move(width)), std::nullopt;
		return width.value();
	};

	auto eval_leaf = [&](tref n, size_t nt) -> std::optional<bv> {
		switch (nt) {
		case tau::wff_t: return make_bitvector_true();
		case tau::wff_f: return make_bitvector_false();
		case tau::variable: {
			if (auto it = vars.find(n); it != vars.end())
				return it->second;
			if (auto it = free_vars.find(n); it != free_vars.end())
				return it->second;
			auto vn = (tt(n) | tt::Tree).to_str();
			// a new constant of the right type, remembered as free. The
			// translation declines a node whose type it cannot read; the
			// report of an invalid id waits for the next boundary.
			auto type_tree = tau::get(n).get_ba_type_tree();
			if (!type_tree.has_value())
				return note_pending_failure(std::move(type_tree)), std::nullopt;
			auto bv_size = width_or_decline(type_tree.value());
			if (!bv_size) return std::nullopt;
			// no builder wrapper for mkConst yet, unlike mkVar
			auto x = cvc5_term_manager.mkConst(
				cvc5_term_manager.mkBitVectorSort(static_cast<uint32_t>(bv_size.value())),
				vn.c_str());
			free_vars.emplace(n, x);
			return std::optional<bv>(x);
		}
		case tau::ba_constant: {
			// is_bv_solvable_formula only inspects variable nodes, so a
			// formula whose variables are all bitvectors but which also
			// contains a non-bv (e.g. sbf or tau) constant passes that gate;
			// std::get would then throw std::bad_variant_access in release
			// (the DBG-only assert doesn't guard it there). Fail gracefully
			// instead, same as any other untranslatable node.
			auto cte = tt(n) | tt::ba_constant;
			if (!std::holds_alternative<bv>(cte)) return std::nullopt;
			return std::get<bv>(cte);
		}
		case tau::bf_t: {
			// Same rationale as the ba_constant case above: a non-bv
			// (e.g. sbf or tau) T/F node can reach here once every
			// variable has been substituted away, since
			// is_bv_solvable_formula only inspects variable nodes.
			// get_bv_size requires an explicit bitwidth; fail
			// gracefully instead of asserting/crashing.
			if (!is_bv_type_family<node>(tau::get(n).get_ba_type()))
				return std::nullopt;
			auto type_tree = tau::get(n).get_ba_type_tree();
			if (!type_tree.has_value())
				return note_pending_failure(std::move(type_tree)), std::nullopt;
			if (!(tt(type_tree.value()) | tau::type | tau::subtype))
				return std::nullopt;
			auto bv_size = width_or_decline(type_tree.value());
			if (!bv_size) return std::nullopt;
			return make_bitvector_top_elem(bv_size.value());
		}
		case tau::bf_f: {
			if (!is_bv_type_family<node>(tau::get(n).get_ba_type()))
				return std::nullopt;
			auto type_tree = tau::get(n).get_ba_type_tree();
			if (!type_tree.has_value())
				return note_pending_failure(std::move(type_tree)), std::nullopt;
			if (!(tt(type_tree.value()) | tau::type | tau::subtype))
				return std::nullopt;
			auto bv_size = width_or_decline(type_tree.value());
			if (!bv_size) return std::nullopt;
			return make_bitvector_bottom_elem(bv_size.value());
		}
		default: return std::nullopt;
		}
	};

	auto combine1 = [&](tref n, size_t nt, const std::optional<bv>& o)
		-> std::optional<bv>
	{
		if (!o) return std::nullopt;
		const bv& l = o.value();
		switch (nt) {
		case tau::wff_neg: return make_term_not(l);
		case tau::bf_neg: return make_bitvector_not(l);
		case tau::bf_cast: {
			auto type_tree = tau::get(n).get_ba_type_tree();
			if (!type_tree.has_value())
				return note_pending_failure(std::move(type_tree)), std::nullopt;
			auto target_size_r = width_or_decline(type_tree.value());
			if (!target_size_r) return std::nullopt;
			size_t target_size = target_size_r.value();
			size_t src_size = l.getSort().getBitVectorSize();
			if (target_size > src_size)
				return make_bitvector_zero_extend(
					l, target_size - src_size);
			if (target_size < src_size)
				return make_bitvector_extract(
					l, target_size - 1, 0);
			return o;
		}
		default:
			// kind_of said unary but no case here: the two tables have
			// drifted. A real report now tells this apart from an
			// ordinary decline where DBG's assert compiles out.
			DBG(assert(false);)
			r.error(code::internal_error,
				"bv_eval_node: combine1 has no case for a kind_of(unary) node");
			return std::nullopt;
		}
	};

	auto combine2 = [&](size_t nt, const std::optional<bv>& a,
		const std::optional<bv>& b) -> std::optional<bv>
	{
		if (!a || !b) return std::nullopt;
		// cvc5 throws on an operation over bitvectors of two widths, and
		// the terms of one atom are of one type, so such a tree is an
		// internal error, reported here
		if (a->getSort().isBitVector() && b->getSort().isBitVector()
			&& a->getSort().getBitVectorSize()
				!= b->getSort().getBitVectorSize())
		{
			r.error(code::internal_error, "bv_eval_node: an operation "
				"over bitvectors of different widths");
			return std::nullopt;
		}
		const bv& lhs = a.value();
		const bv& rhs = b.value();
		switch (nt) {
		case tau::wff_and: return make_term_and(lhs, rhs);
		case tau::wff_or: return make_term_or(lhs, rhs);
		case tau::bf_eq: case tau::bf_neq: {
			// Sides that are zero-extensions of one narrower width are
			// compared at that width: the answer is the same, and cvc5 and
			// the bits work at the narrow width.
			const auto narrow = bv_zero_extension_detail
				::narrow_equation_sides(lhs, rhs);
			const bv& l = narrow ? narrow->first : lhs;
			const bv& rr = narrow ? narrow->second : rhs;
			return nt == tau::bf_eq ? make_term_equal(l, rr)
				: make_term_distinct(l, rr);
		}
		case tau::bf_lteq: return make_term_less_equal(lhs, rhs);
		case tau::bf_nlteq: return make_term_not(make_term_less_equal(lhs, rhs));
		case tau::bf_gt: return make_term_greater(lhs, rhs);
		case tau::bf_ngt: return make_term_not(make_term_greater(lhs, rhs));
		case tau::bf_gteq: return make_term_greater_equal(lhs, rhs);
		case tau::bf_ngteq: return make_term_not(make_term_greater_equal(lhs, rhs));
		case tau::bf_lt: return make_term_less(lhs, rhs);
		case tau::bf_nlt: return make_term_not(make_term_less(lhs, rhs));
		case tau::bf_add: return make_bitvector_add(lhs, rhs);
		case tau::bf_sub: return make_bitvector_sub(lhs, rhs);
		case tau::bf_mul: return make_bitvector_mul(lhs, rhs);
		case tau::bf_div: return make_bitvector_div(lhs, rhs);
		case tau::bf_mod: return make_bitvector_mod(lhs, rhs);
		case tau::bf_and: return make_bitvector_and(lhs, rhs);
		case tau::bf_nand: return make_bitvector_nand(lhs, rhs);
		case tau::bf_or: return make_bitvector_or(lhs, rhs);
		case tau::bf_nor: return make_bitvector_nor(lhs, rhs);
		case tau::bf_xor: return make_bitvector_xor(lhs, rhs);
		case tau::bf_xnor: return make_bitvector_xnor(lhs, rhs);
		case tau::bf_shl: return make_bitvector_shl(lhs, rhs);
		case tau::bf_shr: return make_bitvector_shr(lhs, rhs);
		case tau::bf_min: return make_bitvector_min(lhs, rhs);
		case tau::bf_max: return make_bitvector_max(lhs, rhs);
		default:
			// kind_of said binary but no case here: the two tables have
			// drifted, reported as in combine1
			DBG(assert(false);)
			r.error(code::internal_error,
				"bv_eval_node: combine2 has no case for a kind_of(binary) node");
			return std::nullopt;
		}
	};

	// The circuit of the floating-point call @p n over its operands from
	// @p base on: a bitvector term like any other (floating_point/float_core.h).
	auto combine_call = [](tref n, const std::optional<bv>* base, size_t len)
		-> std::optional<bv>
	{
		const auto c = float_core::call::unpack(tau::get(n).value.data);
		std::vector<bv> x;
		for (size_t i = 0; i < len; ++i) {
			if (!base[i]) return std::nullopt;
			x.push_back(*base[i]);
		}
		// one not typed is no call an engine is given
		if (!c.is_typed() || x.empty()) return std::nullopt;
		return float_core::evaluate<float_core::solver_terms>(c, x);
	};

	// One entry per binder currently open, innermost last.
	struct binding {
		tref var;
		bv x;
		std::optional<bv> outer;	// shadowed binding, restored on up
	};

	std::vector<std::optional<bv>> vals;	// one value per finished node
	std::vector<size_t> ctxs{ ctx };	// innermost binder context
	std::vector<binding> binders;
	vals.reserve(64);

	auto memoise = [&](tref n, size_t c, const std::optional<bv>& v) {
		// looked up fresh rather than held across the children:
		// evaluating them inserts into memo and can rehash it
		if (v) memo[n].try_emplace(c, v.value());
	};

	auto down = [&](tref n) {
		if (auto mit = memo.find(n); mit != memo.end())
			if (auto it = mit->second.find(ctxs.back());
				it != mit->second.end())
			{
				vals.push_back(it->second);
				return false;	// already known, and no up
			}
		const size_t nt = tau::get(n).value.nt;
		if (kind_of(nt) != binder) {
			if (kind_of(nt) != leaf) return true;
			auto v = eval_leaf(n, nt);
			memoise(n, ctxs.back(), v);
			vals.push_back(std::move(v));
			return false;
		}
		tref v = tau::get(n).first();
		// a bound "variable" that is not one (variable capture in
		// substitution) binds nothing; the body is taken as it is,
		// and a functional quantifier declines (see up)
		if (!is<node>(v, tau::variable)) return true;
		// a binder whose width cannot be read declines the whole
		// translation, unvisited: without the binder its variable would be
		// free. The report of an invalid id waits for the next boundary.
		auto type_tree = tau::get(v).get_ba_type_tree();
		std::optional<size_t> bv_size;
		if (!type_tree.has_value())
			note_pending_failure(std::move(type_tree));
		else bv_size = width_or_decline(type_tree.value());
		if (!bv_size) {
			vals.push_back(std::nullopt);
			return false;	// no value, and no up
		}
		bv x = make_bitvector_var(
			cvc5_term_manager.mkBitVectorSort(static_cast<uint32_t>(bv_size.value())),
			tau::get(v).to_str());
		// vars is shared, so an outer binding of the same tref (nested
		// quantifiers sharing a variable tref through caching) is saved
		// and restored rather than erased, which would drop it for the
		// caller
		auto prev = vars.find(v);
		binders.push_back({ v, x, prev != vars.end()
			? std::optional<bv>(prev->second) : std::nullopt });
		vars[v] = x;
		// a fresh, never-reused context: this binder is entered at most
		// once, so every shared subtree under it sees this same vars
		ctxs.push_back(++ctx_counter);
		return true;
	};

	auto up = [&](tref n) {
		const size_t nt = tau::get(n).value.nt;
		const kind k = kind_of(nt);
		// every visited child left exactly one value behind
		const size_t cs = tau::get(n).children_size();
		DBG(assert(vals.size() >= cs);)
		const size_t base = vals.size() - cs;
		std::optional<bv> res;
		switch (k) {
		case wrap: res = std::move(vals[base]); break;
		case unary: res = combine1(n, nt, vals[base]); break;
		case binary: res = combine2(nt, vals[base], vals[base + 1]);
			break;
		case call: res = combine_call(n, vals.data() + base, cs); break;
		case binder: {
			// the body is the second child; the first is the bound
			// variable, which resolves through vars to its own term
			const std::optional<bv>& body = vals[base + cs - 1];
			const bool functional = nt == tau::bf_fex
				|| nt == tau::bf_fall;
			if (binders.empty() || binders.back().var
				!= tau::get(n).first())
			{
				// bound nothing (see down), so no quantifier; a
				// functional quantifier has no value without the
				// values of its variable, so it declines
				if (!functional) res = body;
				break;
			}
			const binding b = binders.back();
			binders.pop_back();
			ctxs.pop_back();
			if (b.outer) vars[b.var] = b.outer.value();
			else vars.erase(b.var);
			if (!body) break;
			// fex is the join and fall the meet of the body over
			// every value of the variable, bit by bit
			if (functional) {
				if (body.value().getSort().isBitVector())
					res = nt == tau::bf_fex
						? make_bitvector_join_over(b.x, body.value())
						: make_bitvector_meet_over(b.x, body.value());
				break;
			}
			res = nt == tau::wff_all
				? make_term_forall({ b.x }, body.value())
				: make_term_exists({ b.x }, body.value());
			break;
		}
		default: break;	// leaf: down returned false, no up
		}
		vals.resize(base);
		memoise(n, ctxs.back(), res);
		vals.push_back(std::move(res));
	};

	tref root = form | tt::ref;
	if (!root) return r; // value-less, error-less: an ordinary decline
	auto all = [](tref) { return true; };
	pre_order<node>(root).visit(down, all, up);
	DBG(assert(vals.size() == 1);)
	// a combine table drifted from kind_of, or combine2 met two widths
	if (r.has_error()) return r;
	if (vals.empty() || !vals.front()) return r; // ordinary decline
	return r.with_value(vals.front().value());
}

// Tree-reference overload: wraps @p form in a traverser.
template<NodeType node>
result<bv> bv_eval_node(tref form, subtree_map<node, bv>& vars,
	subtree_map<node, bv>& free_vars) {
	using tau = tree<node>;
	using tt = tau::traverser;
	auto t = tt(form);
	return bv_eval_node(t, vars, free_vars);
}


/**
 * @brief Checks that the formula can be decided by the bitvector solver:
 * every variable must have an explicitly sized bitvector type, at least one
 * bv-typed variable or ba_constant must actually be present, and the formula
 * must contain no node kind `bv_eval_node` cannot translate. Mixed-type
 * formulas (e.g. with sbf or tau variables) cannot be translated to cvc5,
 * and a formula with no bv content at all (e.g. an already-resolved
 * T/F literal) is not this solver's to claim.
 *
 * Also rejects formulas carrying a non-bv-typed ba_constant (e.g. a `qlt`
 * constant like `{1/3}:qlt`): such a constant can appear in an otherwise
 * bv-only clause once its variable has already been substituted by a
 * concrete value (e.g. during interpretation), so checking only `variable`
 * nodes is not enough to catch the mixed-type case.
 *
 * A `variable` node is treated as an opaque leaf: its children are not
 * descended into. An io_var (`o1[t]`, `i1[t-3]`) is itself a `variable`
 * node whose children carry the time offset/shift bookkeeping, including
 * an inner, untyped `variable` node for the bare time symbol `t` -- that
 * bookkeeping is not a data variable and bv_eval_node never looks past the
 * outer variable's own type when translating it, so inspecting it here
 * would reject bv-only formulas over their own opaque type mismatch.
 *
 * @tparam node Node type
 * @param form The formula to check
 * @param reason Out: why the formula was rejected (`ok` if it was not).
 * @return true if the formula is within the translator's reach: all
 * variables/constants are (explicitly sized) bitvectors and at least one
 * bv-typed variable/constant was seen
 */
template <NodeType node>
bool is_bv_solvable_formula(tref form, bv_unsolvable_reason& reason) {
	using tau = tree<node>;
	using tt = tau::traverser;

	reason = bv_unsolvable_reason::ok;
	// Temporal operators have no cvc5 encoding; bail out before translating.
	// Left as `ok` (not one of the specific rejections above): unlike a
	// foreign-typed variable/constant, a temporal wrapper is not something
	// blasting needs to give up on -- blasting rewrites the atomic bv
	// predicates it finds regardless of what logical/temporal operators
	// wrap them, so routing based on this reason should still allow it.
	if (tau::get(form).find_top(is_temporal_quantifier<node>))
		return false;

	bool solvable = true;
	// A formula with no bv content at all satisfied every rejection below
	// vacuously and was declared solvable, so a plain constant such as `1`
	// was handed to cvc5, which cannot translate it -- printing
	// "Failed to translate the formula to cvc5: 1" before the (correct)
	// result, and making a working normalization look like it had failed.
	// Reported on issue 28's corrected script, `g[0](y) := 0.
	// g[n](y) := g[n-1](y)'. n g[5](1)`.
	bool has_bv = false;
	auto check = [&](tref n) {
		// Reject references. Checking variables alone was not enough: a
		// wff_ref's arguments are perfectly good bv-typed variables, so the
		// whole formula was declared solvable, and `bv_eval_node` then hit the
		// reference, returned nullopt and logged "Failed to translate the
		// formula to cvc5" -- once per resolve pass plus the final gate, four
		// times for a single normalize_non_temp -- each time after a
		// cvc5::Solver had been constructed and the tree walked. `ref` covers
		// both wff_ref and bf_ref: they are named alternatives of the same
		// `ref` nonterminal.
		//
		// Only `ref`, deliberately. It is tempting to reject every node kind
		// bv_eval_node's switch lacks a case for -- io_var and capture in
		// particular -- but the grammar makes that wrong: `variable =>
		// (uconst | io_var | var_name) [typed]`, so an io_var is always
		// *inside* a variable node and `case tau::variable` translates it by
		// name, which is exactly how every bv io_var formula gets solved. The
		// same holds for a capture used as an io_var offset. Rejecting them
		// costs both correctness and time: measured on
		// test_integration-satisfiability3, whose six cases are all bv[16]
		// over io_vars, adding io_var to this list turned 1.4s and all-pass
		// into a >1500s timeout with a wrong answer, because every scope then
		// missed the solver shortcut and went to blasting instead.
		if (is<node>(n, tau::ref)) {
			reason = bv_unsolvable_reason::has_unresolved_ref;
			return solvable = false;
		}
		if (is_bv_type_family<node>(tau::get(n).get_ba_type()))
			has_bv = true;
		if (is<node>(n, tau::variable)) {
			size_t t = tau::get(n).get_ba_type();
			if (!is_bv_type_family<node>(t)) {
				reason = bv_unsolvable_reason::non_bv_variable;
				return solvable = false;
			}
			// the solver requires an explicit bitwidth. A
			// get_ba_type_tree failure (out-of-range ba_type id) means
			// no usable width either, same as an absent subtype.
			auto type_tree = tau::get(n).get_ba_type_tree();
			if (!type_tree.has_value()
				|| !(tt(type_tree.value()) | tau::type | tau::subtype)) {
				reason = bv_unsolvable_reason::missing_bitwidth;
				return solvable = false;
			}
		} else if (is<node>(n, tau::ba_constant)) {
			// A non-bv-typed constant (e.g. a qlt constant like
			// `{1/3}:qlt`) can appear in an otherwise bv-only clause once
			// its variable has already been substituted by a concrete
			// value (e.g. during interpretation); checking only
			// `variable` nodes above is not enough to catch this
			// mixed-type case. Reused non_bv_variable: like a
			// foreign-typed variable, blasting has no arithmetic to
			// rewrite here either.
			size_t t = tau::get(n).get_ba_type();
			if (t != 0 && !is_bv_type_family<node>(t)) {
				reason = bv_unsolvable_reason::non_bv_variable;
				return solvable = false;
			}
		}
		return solvable;
	};
	// Do not descend into a variable node's own children: its offset/shift
	// bookkeeping (e.g. the untyped `t` inside an io_var) is not data.
	auto skip_variable_children = [](tref, tref parent = nullptr) {
		return !(parent && is<node>(parent, tau::variable));
	};
	auto up = [](tref) {};
	pre_order<node>(form).search_unique(check, skip_variable_children, up);
	if (solvable && !has_bv) reason = bv_unsolvable_reason::no_bv_content;
	return solvable && has_bv;
}

/** @internal @copydoc is_bv_solvable_formula(tref) @endinternal */
template <NodeType node>
bool is_bv_solvable_formula(tref form) {
	bv_unsolvable_reason reason;
	return is_bv_solvable_formula<node>(form, reason);
}

/** @internal @copydoc has_blasting_residue @endinternal */
template <NodeType node>
bool has_blasting_residue(tref form) {
	using tau = tree<node>;

	// `bit_mask_cte` wraps the mask constant in a bf node, but the pipeline
	// trims such wrappers, so accept the constant at either depth.
	auto is_one_hot_mask = [](tref operand) -> bool {
		if (!operand) return false;
		tref c = tau::get(operand).is(tau::bf)
			? tau::trim(operand) : operand;
		if (!c || !tau::get(c).is_ba_constant()) return false;
		const auto& cte = tau::get(c).get_ba_constant();
		if (!std::holds_alternative<bv>(cte)) return false;
		const bv& term = std::get<bv>(cte);
		if (!term.isBitVectorValue()) return false;
		const std::string bits = term.getBitVectorValue();
		return std::ranges::count(bits, '1') == 1;
	};
	auto masking_conjunction = [&is_one_hot_mask](tref n) {
		if (!tau::get(n).is(tau::bf_and)) return false;
		return is_one_hot_mask(tau::get(n).first())
			|| is_one_hot_mask(tau::get(n).second());
	};
	return tau::get(form).find_top(masking_conjunction) != nullptr;
}

/**
 * @brief Does @p form contain a quantifier of one kind nested inside one of the
 * other kind?
 *
 * cvc5's default counterexample-guided instantiation only instantiates the
 * innermost quantified subformula, which collapses on interleaved `all`/`ex`
 * over bitvectors; `bv_formula_sat_status` turns that default off when this
 * predicate holds. A formula whose quantifiers all point the same way, or whose
 * two kinds sit in unrelated branches, does not need it.
 *
 * A functional quantifier (`fex`, `fall`) counts as both kinds: bv_eval_node
 * decides each bit of it by a quantifier in the condition of a selection,
 * which holds in both polarities, so it alternates with every quantifier
 * around it and inside it.
 * @tparam node Tree node type.
 * @param form Formula to inspect.
 * @return `true` if some `wff_all` has a `wff_ex` below it, or vice versa,
 * or a functional quantifier has a quantifier of any kind above or below it.
 */
template <NodeType node>
bool has_alternating_quantifiers(tref form) {
	using tau = tree<node>;
	for (tref q : tau::get(form).select_all(is<node, tau::wff_all>))
		if (tau::get(q).find_top(is<node, tau::wff_ex>)) return true;
	for (tref q : tau::get(form).select_all(is<node, tau::wff_ex>))
		if (tau::get(q).find_top(is<node, tau::wff_all>)) return true;
	auto any_quantifier = [](tref n) {
		return is_quantifier<node>(n) || is_functional_quantifier<node>(n);
	};
	// the body of a quantifier is its second child, the first its variable
	for (tref q : tau::get(form).select_all(is_functional_quantifier<node>))
		if (tau::get(tau::get(q).second()).find_top(any_quantifier))
			return true;
	for (tref q : tau::get(form).select_all(is_quantifier<node>))
		if (tau::get(tau::get(q).second()).find_top(
			is_functional_quantifier<node>)) return true;
	return false;
}

/**
 * @brief Whether cvc5 may not return on @p t: it holds a product, quotient
 * or remainder of two values neither of which is a constant.
 *
 * The bounded child route took only such a question: bit-blasting the
 * product of two open 48-bit values is factoring. cvc5 decides linear
 * arithmetic, under quantifiers by its invertibility conditions, in finite
 * (if not always short) time. A check now runs in the process under cvc5's
 * own time limit (bv_check_sat), whatever the question.
 * @param t Translated cvc5 term of the question.
 * @return `true` iff @p t is nonlinear.
 */
inline bool bv_needs_bound(const cvc5::Term& t) {
	std::unordered_set<uint64_t> seen;
	std::vector<cvc5::Term> stack{ t };
	while (!stack.empty()) {
		cvc5::Term x = stack.back(); stack.pop_back();
		if (!seen.insert(x.getId()).second) continue;
		const auto k = x.getKind();
		if (k == cvc5::Kind::BITVECTOR_MULT
			|| k == cvc5::Kind::BITVECTOR_UDIV
			|| k == cvc5::Kind::BITVECTOR_UREM)
		{
			size_t open = 0;
			for (size_t i = 0; i < x.getNumChildren(); ++i)
				if (!x[i].isBitVectorValue()) ++open;
			if (open > 1) return true;
		}
		// a quantifier in the condition of a selection, which is how
		// fex and fall translate (one per bit), is not linear arithmetic
		// under quantifiers: nothing bounds cvc5's instantiation on it,
		// so such a question is bounded as a quantified nonlinear one
		if (k == cvc5::Kind::ITE) {
			const auto c = x[0].getKind();
			if (c == cvc5::Kind::FORALL || c == cvc5::Kind::EXISTS)
				return true;
		}
		for (size_t i = 0; i < x.getNumChildren(); ++i)
			stack.push_back(x[i]);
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

/**
 * @brief The request of a bounded child that decides @p question as a solver
 * set up by `config_cvc5_solver(solver, true, alternating, set)` does, or by
 * `config_cvc5_solver_quantifier_free` when @p quantifier_free: the line
 * `<set> <alternating> <quantifier_free>`, then the text of @p question.
 * @param question The asserted cvc5 term.
 * @param alternating Whether the quantification of @p question alternates.
 * @param quantifier_free Whether the solver is set up quantifier-free.
 * @param set The option set of that solver.
 * @return The request, or nullopt when @p question has no text.
 */
inline std::optional<std::string> bv_check_sat_request(
	const cvc5::Term& question, bool alternating, bool quantifier_free,
	cvc5_option_set set = cvc5_options)
{
	auto text = cvc5_term_to_text(question);
	if (!text) return std::nullopt;
	return std::to_string(static_cast<int>(set))
		+ (alternating ? " 1" : " 0")
		+ (quantifier_free ? " 1\n" : " 0\n") + *text;
}

/**
 * @brief The job of a bounded child: decides the question of a
 * bv_check_sat_request.
 * @param request The request.
 * @return The verdict as a `bv_sat_status` byte, or nullopt when @p request
 * is not a valid request.
 */
inline std::optional<uint8_t> bv_check_sat_child(const std::string& request) {
	std::istringstream in(request);
	int options = -1, alternating = -1, quantifier_free = -1;
	if (!(in >> options >> alternating >> quantifier_free) || options < 0
		|| options > static_cast<int>(cvc5_option_set::nested_qe)
		|| (alternating != 0 && alternating != 1)
		|| (quantifier_free != 0 && quantifier_free != 1))
		return std::nullopt;
	auto question = cvc5_term_from_text(std::string(
		std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()));
	if (!question) return std::nullopt;
	cvc5_solver solver;
	if (quantifier_free) config_cvc5_solver_quantifier_free(solver);
	else config_cvc5_solver(solver, true, alternating == 1,
		static_cast<cvc5_option_set>(options));
	solver.assertFormula(*question);
	auto r = solver.checkSat();
	return static_cast<uint8_t>(r.isSat() ? bv_sat_status::sat
		: r.isUnknown() ? bv_sat_status::unknown : bv_sat_status::unsat);
}

inline const bool bv_check_sat_child_registered =
	(register_bounded_child("bv-check-sat", &bv_check_sat_child), true);

/// Whether a limit bounds the command (global_limits.h) and a child can
/// run. A check in the process ends by the command's deadline too
/// (bv_check_sat).
inline bool bv_limited_by_command() {
	return limits_bound()
		&& (bounded_calls_available() || bounded_children_available());
}

/**
 * @brief The verdict of a bitvector question from @p out, what the bounded
 * child asking it gave (run_bounded, run_bounded_child).
 *
 * A child killed at its bound passed the time the user gave the question
 * (`bv_solve_timeout`, or the deadline a scope shares): that is unknown,
 * sets @p ran_out and notes the budget, with the child's error, for the
 * boundary of the unit of work (`note_time_budget_exhausted`), which turns
 * the missing answer into the error that names the limit.
 * A child that could not be started or ended without a valid answer (a
 * pipe or fork that failed, a cvc5 exception, a signal, a byte that is no
 * verdict) met no limit of the user's: noting it as a budget made the
 * command answer a time limit nobody set, and the self-check take it for
 * one. It is no verdict either, and the question is not asked again in the
 * process: it is only reached under a limit of the command (a user time
 * limit, a memory limit or bv-solve-timeout), which cvc5 in the process
 * would not honour, and a crash of cvc5 would end the whole process.
 * @p failure gets an `internal_error` carrying the child's error, no
 * budget is noted and the verdict is unknown.
 * @param out The outcome of the child.
 * @param ran_out Out: set to `true` when the budget ran out; never cleared.
 * @param failure Out: gets the `internal_error` of a child that gave no
 * verdict, with the child's error.
 * @return The verdict; unknown when cvc5 gave up, the budget ran out or the
 * child gave no verdict.
 */
inline bv_sat_status bv_bounded_verdict(bounded_outcome out, bool& ran_out,
	diag::report& failure)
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
	ran_out = true;
	// the child's error travels with the note to the boundary of the unit
	// of work, which turns the missing answer into an error
	note_time_budget_exhausted(bv_solve_timeout_message(),
		std::move(out.rep));
	return bv_sat_status::unknown;
}

/// How long a check works in the process before a command that can be
/// cancelled, or has a memory limit, asks it in a child (bv_check_sat).
inline constexpr std::chrono::milliseconds bv_cancel_slice{ 100 };

/// Whether a check can be stopped by more than its time: by the token of the
/// command or by its memory limit, neither of which cvc5 looks at.
inline bool bv_check_is_watched() {
	return limits_cancellable() || limits_memory() != 0;
}

/// The verdict of the check @p r.
inline bv_sat_status bv_status_of(const cvc5::Result& r) {
	return r.isSat() ? bv_sat_status::sat
		: r.isUnknown() ? bv_sat_status::unknown : bv_sat_status::unsat;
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

/// The verdict of @p solver's single checkSat in a turn of @p turn; nullopt when it
/// was cut off, also where cvc5 says something: a search it stops in the middle can
/// end in a plain `sat` of a question that has no model. So the check runs under a
/// `tlimit-per` of the turn plus twice `bv_clock_tolerance`, and is judged by
/// `bv_check_cut_off`. Every check of cvc5 with a bound is made here.
inline std::optional<bv_sat_status> bv_check_sat_within(cvc5::Solver& solver,
	std::chrono::milliseconds turn)
{
	using namespace std::chrono;
	if (turn <= milliseconds::zero()) return std::nullopt;
	const auto limit = ceil<milliseconds>(turn + 2 * bv_clock_tolerance(turn));
	solver.setOption("tlimit-per", std::to_string(limit.count()));
	const auto steady_start = steady_clock::now();
	const auto system_start = system_clock::now();
	const auto r = solver.checkSat();
	const auto system_end = system_clock::now();
	const auto steady_end = steady_clock::now();
	if (bv_check_cut_off(steady_end - steady_start, system_end - system_start,
			turn)
		|| (r.isUnknown() && r.getUnknownExplanation()
			== cvc5::UnknownExplanation::TIMEOUT)) return std::nullopt;
	return bv_status_of(r);
}

/**
 * @brief The verdict of @p solver's single checkSat, cut off at @p deadline.
 *
 * A check with a deadline is made by `bv_check_sat_within`. One cut off gives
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
 * @param again Makes a new solver that holds the same question. cvc5 has no
 * interrupt, so in a command that can be cancelled or has a memory limit
 * (bv_check_is_watched) a check that is not decided within `bv_cancel_slice`
 * is asked again in a child process, which the cancellation or the limit
 * kills (run_bounded). Without it, or without child processes, the check ends
 * as in any other command, and the cancellation is seen then.
 * @return The verdict; unknown when cvc5 gave up or the budget ran out.
 */
inline bv_sat_status bv_check_sat(cvc5::Solver& solver,
	std::chrono::steady_clock::time_point deadline, bool& ran_out,
	bool own_bound = false,
	const std::function<std::unique_ptr<cvc5_solver>()>& again = {})
{
	auto verdict = bv_status_of;
	using namespace std::chrono;
	const auto command = limits_deadline();
	const auto at = command ? std::min(deadline, *command) : deadline;
	if (again && bv_check_is_watched() && bounded_calls_available()
		&& at - steady_clock::now() > bv_cancel_slice)
	{
		// one the solver decides at once pays no child
		if (auto v = bv_check_sat_within(solver, bv_cancel_slice))
			return *v;
		check_limits();
		LOG_DEBUG << "Bitvector check not decided in its first slice: "
			"asked in a child process";
		const auto left = deadline == steady_clock::time_point::max()
			? no_bound_ms : static_cast<uint64_t>(std::max<int64_t>(1,
				ceil<milliseconds>(deadline - steady_clock::now())
					.count()));
		auto out = run_bounded([&]() -> uint8_t {
			return static_cast<uint8_t>(
				verdict(again()->checkSat()));
		}, left);
		if (out.status != bounded_outcome::failed) {
			diag::report failure;
			return bv_bounded_verdict(std::move(out), ran_out,
				failure);
		}
		// no child could be made: asked here, as without a token
		auto fresh = again();
		return bv_check_sat(*fresh, deadline, ran_out, own_bound);
	}
	if (at == steady_clock::time_point::max())
		return verdict(solver.checkSat());
	if (auto v = bv_check_sat_within(solver, duration_cast<milliseconds>(
		at - steady_clock::now()))) return *v;
	// past the deadline of the command, its limit ends it
	check_limits();
	LOG_DEBUG << "Bitvector check cut off at its turn: unknown";
	ran_out = true;
	note_time_budget_exhausted(bv_solve_timeout_message(), {}, own_bound);
	return bv_sat_status::unknown;
}

/**
 * @brief bv_check_sat for a check whose model is read from @p solver after it,
 * which a child process could not give back.
 *
 * A command that can be cancelled or has a memory limit (bv_check_is_watched)
 * asks it in slices of doubling length, each on a new solver @p again makes,
 * and looks at its token and its memory between two of them: a cancellation waits at most as long as the check has
 * taken so far, and the slices cut off take together no longer than the last.
 * The search does not depend on the slice, so the model is the one of an
 * uncut check.
 * @param solver The solver that holds the question; the one that decided it
 * on return.
 */
inline bv_sat_status bv_check_sat_in_slices(
	std::unique_ptr<cvc5_solver>& solver,
	const std::function<std::unique_ptr<cvc5_solver>()>& again,
	std::chrono::steady_clock::time_point deadline, bool& ran_out,
	bool own_bound)
{
	using namespace std::chrono;
	if (bv_check_is_watched()) {
		const auto command = limits_deadline();
		const auto at = command ? std::min(deadline, *command) : deadline;
		// the last slice is the check with its deadline, below
		for (milliseconds slice = bv_cancel_slice;
			at - steady_clock::now() > slice; slice *= 2)
		{
			if (auto v = bv_check_sat_within(*solver, slice)) return *v;
			check_limits();
			solver = again();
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

/**
 * @brief Bytes a node of cvc5_bitblast_sat's table costs at most once its
 * tables settle: the node, its slots of the unique table and its four memo
 * entries with their slots (data_bdd). Growing and collecting copy these
 * for a moment, at most twice over. Measured, a table of 2^20 nodes adds
 * about a hundred megabytes.
 */
inline constexpr size_t bv_bitblast_bytes_per_node = 256;

/**
 * @brief The largest table bv_decide_on_growing_bits may take now: under a
 * memory limit of the command (global_limits.h), the nodes whose bytes
 * (bv_bitblast_bytes_per_node) are at most half of what the command may
 * still add, so that the table stops on its own size before the limit, its
 * copies included; never more than `bv_bitblast_retry_max_nodes`, with a
 * memory limit or without one. Never more than cvc5_bitblast_sat can count
 * four times over.
 * @return The nodes; 0 when no memory is left.
 */
inline size_t bv_growing_bits_cap() {
	const size_t most = std::min<size_t>(data_bdd::max_ids - 1,
		SIZE_MAX / 8);
	if (!limits_memory())
		return std::min(bv_bitblast_retry_max_nodes, most);
	// a memory limit only lowers the cap: a large one must not let the
	// retry build more than it does without a limit
	const uint64_t share = limits_memory_left() / 2
		/ bv_bitblast_bytes_per_node;
	return (size_t)std::min<uint64_t>(share,
		std::min(bv_bitblast_retry_max_nodes, most));
}

/**
 * @brief The verdict of @p question on its bits, on tables that double from
 * twice `bv_bitblast_max_nodes` and with products as wide as each table can
 * hold (bv_product_width_within), for a question the first attempt on the
 * bits declined for want of room.
 *
 * The BDD of the bits decides a question exactly under any quantifier
 * alternation (cvc5_bitblast_sat); only its size bounds it. The retry keeps
 * within a budget of its own, so that it never takes from the question an
 * answer cvc5 would give within the limits of the command: its tables grow
 * at most to bv_growing_bits_cap, read again before each, and it stops at
 * half the time the question and the command have left. One
 * that outgrows that budget leaves the question to cvc5, as without the
 * retry. All the tables before the last cost as much as the last one at
 * most, and a product too wide for a table is declined before any of its
 * work.
 * @param question A translated, Boolean cvc5 term.
 * @param max_width Widest bit-vector sort taken.
 * @param deadline When the question's own time is up.
 * @param late Out: set to `true` exactly when the bits stopped at
 * @p deadline.
 * @return The verdict; nullopt when it stopped at @p deadline, when the
 * largest table of its budget could not hold the bits, when it spent its
 * share of the command's time, or when the bits decline the question for
 * another reason than room.
 */
inline std::optional<bool> bv_decide_on_growing_bits(
	const cvc5::Term& question, size_t max_width,
	std::chrono::steady_clock::time_point deadline, bool& late,
	std::unordered_map<cvc5::Term, std::string>* model = nullptr)
{
	using clock = std::chrono::steady_clock;
	late = false;
	if (!bv_bitblast_retry_max_nodes) return std::nullopt;
	// half the time the question and the command have left, the rest
	// for cvc5
	clock::time_point stop = deadline;
	if (deadline != clock::time_point::max()) {
		const auto now = clock::now();
		if (deadline <= now) { late = true; return std::nullopt; }
		stop = now + (deadline - now) / 2;
	}
	if (const auto command = limits_deadline()) {
		const auto now = clock::now();
		if (*command <= now) return std::nullopt;
		stop = std::min(stop, now + (*command - now) / 2);
	}
	const size_t first = std::max(bv_bitblast_max_nodes, size_t{ 1 });
	size_t cap = bv_growing_bits_cap();
	if (cap < first) {
		LOG_DEBUG << "No room for the bits past a table of " << cap
			<< " nodes";
		return std::nullopt;
	}
	// past half the cap, one more attempt, with the wider products it holds
	size_t nodes = first > cap / 2 ? cap : 2 * first;
	for (;;) {
		bool outgrown = false;
		auto verdict = cvc5_bitblast_sat(question, max_width, nodes,
			stop, &late, bv_product_width_within(nodes), &outgrown,
			model);
		if (verdict) {
			LOG_DEBUG << "Decided on the bits (BDD, " << nodes
				<< " nodes): " << (*verdict ? "sat" : "unsat");
			return verdict;
		}
		// only the question's own deadline answers unknown: the share
		// of the command's time leaves the question to cvc5
		if (late) {
			late = clock::now() >= deadline;
			return std::nullopt;
		}
		if (!outgrown) return std::nullopt;
		// what the command may still add bounds the next table too
		cap = std::min(cap, bv_growing_bits_cap());
		if (nodes >= cap) {
			LOG_DEBUG << "The bits outgrew a table of " << nodes
				<< " nodes";
			return std::nullopt;
		}
		nodes = nodes > cap / 2 ? cap : 2 * nodes;
	}
}

/**
 * @brief The verdict of @p question on its bits, for a question cvc5 left
 * unknown with no budget spent.
 *
 * A bitvector question has an answer, and its bits give it
 * (cvc5_bitblast_sat); cvc5's quantifier instantiation is incomplete, and
 * its unknown says nothing about the question. This is the last procedure
 * the question gets, so no budget of tau's own ends it: the bits take it at
 * any width, on tables that double from twice `bv_bitblast_max_nodes` up to
 * as many nodes as a table can name, and only the limits the user set stop
 * them. A limit of the command reached while they work (the BDD checks
 * them as it grows) ends the command with that limit, as everywhere else
 * (global_limits.h); the question's own time (`bv-solve-timeout`) passing
 * sets @p late. A product too wide for a table (bv_product_width_within)
 * is declined at once there, and the largest table takes a product of any
 * width, so a product of two 32-bit values runs until it is decided or a
 * limit stops it, never ending undecided on a bound of its own.
 * @param question A translated, Boolean cvc5 term.
 * @param deadline When the question's own time is up.
 * @param late Out: set when the bits stopped at @p deadline.
 * @return The verdict; nullopt when the bits stopped at @p deadline, when
 * they decline the question for another reason than room (an operator
 * without a circuit), or when even a table of data_bdd::max_ids nodes
 * could not hold them.
 */
inline std::optional<bool> bv_decide_what_cvc5_left(
	const cvc5::Term& question,
	std::chrono::steady_clock::time_point deadline, bool& late)
{
	const size_t most = std::min<size_t>(data_bdd::max_ids - 1,
		SIZE_MAX / 8);
	const size_t first = std::max(bv_bitblast_max_nodes, size_t{ 1 });
	size_t nodes = first > most / 2 ? most : 2 * first;
	late = false;
	for (;;) {
		bool outgrown = false;
		// the largest table declines no product before trying it
		const size_t product_width = nodes >= most
			? std::numeric_limits<size_t>::max()
			: bv_product_width_within(nodes);
		const auto v = cvc5_bitblast_sat(question,
			std::numeric_limits<size_t>::max(), nodes, deadline, &late,
			product_width, &outgrown);
		if (v) {
			LOG_DEBUG << "cvc5 left it unknown, decided on the bits "
				"(BDD, " << nodes << " nodes): "
				<< (*v ? "sat" : "unsat");
			return v;
		}
		if (late || !outgrown) return std::nullopt;
		if (nodes >= most) {
			LOG_DEBUG << "The bits outgrew a table of " << nodes
				<< " nodes";
			return std::nullopt;
		}
		nodes = nodes > most / 2 ? most : 2 * nodes;
	}
}

/// The longest turn cvc5 gets on a closed question as it stands, before it gets
/// one on the negation (bv_check_sat_or_negation).
inline constexpr std::chrono::seconds bv_question_turn{ 1 };
/// The longest turn cvc5 gets on that negation.
inline constexpr std::chrono::seconds bv_negation_turn{ 10 };
/// Under a deadline neither turn is longer than the time left divided by this.
inline constexpr int bv_turn_share = 4;

/**
 * @brief The verdict of the closed, quantified @p question by a turn of cvc5
 * on it and, when that turn is cut off, one on its negation.
 *
 * cvc5 shows a quantified formula unsatisfiable by finitely many instances. To
 * show one satisfiable it has to know that no instance is left to try, and its
 * search may never end there. A closed formula is true or false, so it or its
 * negation is unsatisfiable: `ex x all y ...` that cvc5 does not decide in
 * minutes it may decide in milliseconds as `all x ex y ...`.
 * @param question A translated, Boolean cvc5 term without a free constant.
 * @param alternating Whether its quantifiers alternate (the alternation gate
 * of `config_cvc5_solver`). The negation is asked behind the gate in any case:
 * under a negation `ex` is `all`, which `has_alternating_quantifiers` does not
 * count.
 * @param holding Makes a new solver that holds the given term, behind the gate
 * or not.
 * @param deadline When the question's own time is up; a limit of the command
 * bounds both turns too (bv_check_sat).
 * @return What cvc5 says of @p question in its own turn, its unknown included;
 * else the verdict that follows from the negation; nullopt when neither turn
 * gave one, and the question is then still to be asked without a turn. No
 * budget is noted: a turn is no limit of the user's.
 */
inline std::optional<bv_sat_status> bv_check_sat_or_negation(
	const cvc5::Term& question, bool alternating,
	const std::function<std::unique_ptr<cvc5_solver>(const cvc5::Term&,
		bool)>& holding,
	std::chrono::steady_clock::time_point deadline)
{
	using clock = std::chrono::steady_clock;
	// nullopt when the turn was cut off
	auto turn = [&](const cvc5::Term& asked, bool gate,
		clock::duration longest) -> std::optional<bv_sat_status>
	{
		const auto command = limits_deadline();
		const auto end = command ? std::min(deadline, *command) : deadline;
		const auto now = clock::now();
		if (end != clock::time_point::max())
			longest = std::min(longest, (end - now) / bv_turn_share);
		time_budget_handled scope;
		bool cut = false;
		const auto status = bv_check_sat(*holding(asked, gate),
			now + longest, cut, false,
			[&] { return holding(asked, gate); });
		// the report of a child killed at the end of its turn
		(void) take_time_budget_report();
		return cut ? std::nullopt : std::optional(status);
	};
	if (const auto own = turn(question, alternating, bv_question_turn))
		return own;
	const auto other = turn(make_term_not(question), true, bv_negation_turn);
	if (!other || *other == bv_sat_status::unknown) return std::nullopt;
	const bool holds = *other == bv_sat_status::unsat;
	LOG_DEBUG << "Verdict of cvc5 on the negation of the question: "
		<< (holds ? "unsat" : "sat");
	return holds ? bv_sat_status::sat : bv_sat_status::unsat;
}

/** @internal @copydoc bv_formula_sat_status @endinternal */
template <NodeType node>
result<std::optional<bv_sat_status>> bv_formula_sat_status(tref form,
	closed_decision decision)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	using res = result<std::optional<bv_sat_status>>;
	res rep;
	LOG_TRACE << "bv_formula_sat_status/form: " << LOG_FM(form);
	const bool linear = decision == closed_decision::linear;
	LOG_TRACE << "bv_formula_sat_status/linear: " << LOG_VAL(linear);
	const bool quick = decision == closed_decision::quick;
	auto bounded = [&](cvc5::Solver& s) {
		if (quick) s.setOption("rlimit", std::to_string(bv_quick_units)); };

#ifdef TAU_CACHE
	// One cvc5::Solver construction plus one checkSat per call, and the callers
	// ask repeatedly: resolve_quantifiers is a whole-tree pre_order run more
	// than once on one formula, and its open-scope branch asks twice per
	// scope. The answer depends only on `form` and the
	// decision: the one global config_cvc5_solver reads, `cvc5_options`, is
	// mixed into `semantic_options_fingerprint`, whose change clears this
	// cache, the linear decision's set is fixed, and the alternation test is
	// a function of the formula -- so the formula is a complete key within
	// the memo of its decision.
	// nullopt is cached too: a formula the translator rejects gets rejected the
	// same way every time, and re-deriving that costs a full tree walk.
	// An unknown left by a spent time budget is not: it is an answer of that
	// budget, not of the formula, and a later ask under a fresh budget must
	// decide again. While the budget stays spent, the check below answers
	// without the cache.
	using cache_t = std::unordered_map<tref, std::optional<bv_sat_status>>;
	static cache_t& plain_cache = tree<node>::template create_cache<cache_t>();
	static cache_t& linear_cache = tree<node>::template create_cache<cache_t>();
	static cache_t& quick_cache = tree<node>::template create_cache<cache_t>();
	cache_t& cache = linear ? linear_cache : quick ? quick_cache : plain_cache;
	tref key = tau::trim_right_sibling(form);
	if (auto it = cache.find(key); it != end(cache)) return res{}.with_value(it->second);
	bool ran_out = false;
	auto memo = [&cache, &key, &ran_out](std::optional<bv_sat_status> r) {
		if (!ran_out) cache.emplace(key, r);
		return res{}.with_value(r);
	};
#else
	bool ran_out = false;
	auto memo = [](std::optional<bv_sat_status> r) {
		return res{}.with_value(r);
	};
#endif // TAU_CACHE
	// Once a budget ran out, the unit of work asking has no answer to
	// give, and nothing it asks later can change that.
	if (!time_budget_exhausted().empty()) {
		ran_out = true;
		return memo(bv_sat_status::unknown);
	}

	bool own_bound = false;
	const auto deadline = bv_question_deadline(&own_bound);
	subtree_map<node, bv> vars, free_vars;
	// Quantifier-free decision (bv_quantifier_free_decision). A closed
	// formula whose binders are all existential, all in positive polarity and
	// each variable bound once, is satisfiable exactly when its matrix is, so
	// the binders are dropped and the variables become free constants; one
	// whose binders are all universal is satisfiable exactly when the negated
	// matrix is unsatisfiable, so it is negated as well and the verdict
	// inverted. Either way the matrix is decided on its bits first, as the
	// quantified path decides a narrow formula below, and cvc5 then sees a
	// QF_BV problem and bitblasts it eagerly, instead of running its
	// quantifier instantiation on a formula that has no alternation to
	// instantiate. Anything else -- both kinds, a binder under a negation,
	// a variable bound twice -- takes the path below unchanged. Both
	// decisions take it, and its checks end by the question's deadline.
	if (bv_quantifier_free_decision) {
		const bool has_ex = tau::get(form).find_top(is<node, tau::wff_ex>) != nullptr;
		const bool has_all = tau::get(form).find_top(is<node, tau::wff_all>) != nullptr;
		if (has_ex != has_all) {
			const auto kind = has_ex ? tau::wff_ex : tau::wff_all;
			// The universal identity sat(all x phi) == !sat(!phi) holds
			// only for a closed formula: with a free y, sat(all x phi(x, y))
			// asks for some y that works for every x, whereas !sat(!phi)
			// asks that phi hold for every x and every y. Every caller
			// closes the formula before asking, but the pass must not
			// depend on that, so a universal with a free variable takes
			// the quantified path. For existentials, a free variable
			// may stay free only if no dropped binder uses it.
			bool eligible = has_ex || get_free_vars<node>(form).empty();
			// a functional quantifier is a binder of both kinds (see
			// has_alternating_quantifiers): it takes the quantified path
			if (tau::get(form).find_top(is_functional_quantifier<node>))
				eligible = false;
			subtree_map<node, int> bound;
			std::vector<std::pair<tref, bool>> stack{{form, false}};
			while (!stack.empty() && eligible) {
				poll_limits();
				auto [n, under_neg] = stack.back(); stack.pop_back();
				if (!n) continue;
				const tau& t = tau::get(n);
				if (t.is(tau::wff_neg)) under_neg = true;
				if (t.is(kind)) {
					if (under_neg || !is<node>(t.first(), tau::variable)
						|| ++bound[t.first()] > 1) eligible = false;
				}
				for (tref c : t.children()) stack.push_back({c, under_neg});
			}
			// Pulling ex x across A needs x absent from FV(A).
			// With distinct binders, every outside occurrence is
			// free in the whole formula. Keep the scopes if any such
			// occurrence would share the witness in the matrix.
			if (eligible && has_ex)
				for (tref v : get_free_vars<node>(form))
					if (bound.contains(v)) {
						eligible = false;
						break;
					}
			if (eligible) {
				auto drop_binder = [kind](tref n) -> tref {
					const tau& t = tau::get(n);
					if (t.is(tau::wff) && t.child_is(kind)) return t[0].second();
					return n;
				};
				tref matrix = form;
				for (;;) { // binders nest; peel until none is left
					tref next = pre_order<node>(matrix).apply_unique(drop_binder, while_is_formula<node>);
					if (next == matrix) break;
					matrix = next;
				}
				const bool invert = !has_ex;
				if (invert) matrix = tau::build_wff_neg(matrix);
				LOG_DEBUG << "Binders dropped, deciding the quantifier-free matrix"
					<< (invert ? " (universal: negated, verdict inverted)" : "")
					<< ": " << LOG_FM(matrix);
				auto qf_expr = rep.merge_take(bv_eval_node<node>(tt(matrix), vars, free_vars));
				if (rep.has_error()) return rep;
				// declined as on the quantified path below: the caller
				// decides the formula another way
				if (!qf_expr.has_value()) {
					LOG_DEBUG << "Failed to translate the formula to cvc5: " << LOG_FM(matrix);
					return memo(std::nullopt);
				}
				// The bits first, as below, within the budget of a
				// matrix: a narrow one is decided there in a fraction of
				// the construction of a solver, which the many small
				// questions of a normalization would pay each time; a
				// wide one goes to the solver before its bits cost more
				// than the solver does.
				if (bv_bitblast_qf_max_nodes) {
					bool late = false;
					if (auto v = cvc5_bitblast_sat(qf_expr.value(),
						bv_bitblast_max_width, bv_bitblast_qf_max_nodes,
						deadline, &late))
					{
						LOG_DEBUG << "Quantifier-free matrix decided on the "
							"bits (BDD): " << (*v ? "sat" : "unsat");
						return memo(*v != invert ? bv_sat_status::sat
							: bv_sat_status::unsat);
					}
					if (late) {
						LOG_DEBUG << "Time budget spent while deciding the "
							"matrix on the bits: unknown";
						ran_out = true;
						note_time_budget_exhausted(bv_solve_timeout_message(),
							{}, own_bound);
						return memo(bv_sat_status::unknown);
					}
				}
				auto holding = [&] {
					auto s = std::make_unique<cvc5_solver>();
					config_cvc5_solver_quantifier_free(*s);
					bounded(*s);
					s->assertFormula(qf_expr.value());
					return s;
				};
				++bv_quantifier_free_decisions;
				auto qf_result = bv_check_sat(*holding(), deadline, ran_out,
					own_bound, holding);
				LOG_DEBUG << "Verdict of cvc5 on the quantifier-free matrix: "
					<< (qf_result == bv_sat_status::sat ? "sat"
						: qf_result == bv_sat_status::unsat ? "unsat"
						: "unknown");
				if (qf_result == bv_sat_status::sat) return memo(invert ? bv_sat_status::unsat : bv_sat_status::sat);
				if (qf_result == bv_sat_status::unknown) {
					return memo(bv_sat_status::unknown);
				}
				return memo(invert ? bv_sat_status::sat : bv_sat_status::unsat);
			}
		}
	}
	// Whether each step of twelve numbers in a chain can be answered takes cvc5 10 ms
	// and the tables of the bits five seconds and half a gigabyte. So a little work
	// of cvc5's comes before those tables.
	if (decision == closed_decision::plain
		&& !tau::get(form).find_top(is_functional_quantifier<node>))
	{
		const auto early = bv_formula_sat_status<node>(form,
			closed_decision::quick).value_or(std::nullopt);
		if (early && *early != bv_sat_status::unknown) return memo(early);
	}
	// A fresh solver per query is deliberate, do NOT share one like
	// normalize_bv's: cvc5 forbids a second checkSat without
	// incremental mode ("cannot make multiple queries unless incremental
	// solving is enabled" -- resetAssertions does not lift this), and
	// long-lived incremental solvers measured strictly slower and several
	// times larger on bv[64] stress. The engine construction cost per
	// query is the price of the non-incremental option set, which is the
	// larger win.
	cvc5_solver solver;
	// Interleaved all/ex over bitvectors needs cvc5 to instantiate outer
	// quantifiers too, not just the innermost one; without that it does not
	// finish at all past bv[8]. Applied before the logic is fixed, since
	// cvc5 resolves its quantifier-module defaults at that point.
	// See config_cvc5_solver for the measurements.
	// Genuine alternation, not merely "both kinds occur somewhere": a
	// quantifier of one kind must sit *below* one of the other kind.
	// Non-alternating shapes such as `(ex x P(x)) && (all y Q(y))` would
	// pay the strategy change's cost (see config_cvc5_solver) for no benefit.
	const bool alternating = has_alternating_quantifiers<node>(form);
	// decision_only: this function only ever reads the checkSat verdict,
	// never a model, so satisfiability-preserving preprocessing is admissible
	// here (see cvc5_option_set::decision_no_models).
	const cvc5_option_set set = linear ? cvc5_option_set::nested_qe
		: cvc5_options;
	config_cvc5_solver(solver, true, alternating, set);

	auto expr = rep.merge_take(bv_eval_node<node>(tt(form), vars, free_vars));
	if (rep.has_error()) return rep;
	if (!expr.has_value()) {
		LOG_DEBUG << "Failed to translate the formula to cvc5: " << LOG_FM(form);
		return memo(std::nullopt);
	}
	LOG_DEBUG << "Formula translated to cvc5"
		<< (alternating ? " (alternating quantifiers)" : "")
		<< ": " << expr.value();
	// Exact on the bits of narrow values, where cvc5's quantifier
	// instantiation can run for minutes; what the BDD cannot hold goes on
	// to cvc5.
	// The bits and cvc5 share the question's time budget: one they
	// cannot decide within it is unknown. The caller of the linear decision
	// swept the bits already.
	// A fex or fall is one quantifier per bit of its body. cvc5 cannot show
	// that no value of the variable sets a bit (or, for fall, that every
	// value does): `(fex x (x + x:bv[17])) = 131070` passes its time budget.
	// On the bits each is one quantification of a circuit, so a question
	// that holds one is tried there at any width; the node budget and the
	// time budget still bound it.
	const bool functional =
		tau::get(form).find_top(is_functional_quantifier<node>) != nullptr;
	const size_t bits_width = bv_bitblast_max_width && functional
		? std::numeric_limits<size_t>::max() : bv_bitblast_max_width;
	const size_t bits_nodes = quick
		? std::min(bv_bitblast_max_nodes, bv_bitblast_qf_max_nodes)
		: bv_bitblast_max_nodes;
	if (!linear && bits_nodes) {
		bool late = false, outgrown = false;
		auto v = cvc5_bitblast_sat(expr.value(), bits_width,
			bits_nodes, deadline, &late,
			cvc5_bitblast_product_width, &outgrown);
		// Under quantifier alternation or a functional quantifier cvc5's
		// instantiation does not finish past a few bits on what the bits
		// declined for want of room (`all x ex y (y * y = x * x)` at 16
		// bits, a fex of a product of two values): the bits try again on
		// larger tables first, within a budget of their own under the
		// limits of the command (bv_decide_on_growing_bits). They decide
		// exactly, so the verdict is the question's; past the budget the
		// question goes to cvc5 as before.
		// Only up to bv_bitblast_max_width, also with a fex or fall: the
		// bits of wider values that outgrew the first table hardly fit in
		// any.
		if (!v && !late && outgrown && !quick && (alternating || functional))
			v = bv_decide_on_growing_bits(expr.value(),
				bv_bitblast_max_width, deadline, late);
		if (v) {
			LOG_DEBUG << "Decided on the bits (BDD): "
				<< (*v ? "sat" : "unsat");
			return memo(*v ? bv_sat_status::sat
				: bv_sat_status::unsat);
		}
		if (late) {
			LOG_DEBUG << "Time budget spent while deciding on the bits: unknown";
			ran_out = true;
			note_time_budget_exhausted(bv_solve_timeout_message(), {},
				own_bound);
			return memo(bv_sat_status::unknown);
		}
	}
	auto holding = [&](const cvc5::Term& question, bool gate) {
		auto s = std::make_unique<cvc5_solver>();
		config_cvc5_solver(*s, true, gate, set);
		bounded(*s);
		s->assertFormula(question);
		return s;
	};
	// A bounded search over quantifiers may end in a plain `sat` of a formula
	// that has no model (config_cvc5_solver), so only a refutation counts, of
	// the formula or of its negation.
	if (quick) {
		for (const bool negated : { false, true }) {
			if (negated && !free_vars.empty()) break;
			auto asked = [&] { return holding(negated
				? expr.value().notTerm() : expr.value(), alternating); };
			if (bv_check_sat(*asked(), deadline, ran_out, own_bound, asked)
				== bv_sat_status::unsat) return memo(negated
					? bv_sat_status::sat : bv_sat_status::unsat);
			if (ran_out) break;
		}
		return memo(bv_sat_status::unknown);
	}
	// The caller of the linear decision takes turns of its own.
	std::optional<bv_sat_status> in_turns;
	if (!linear && free_vars.empty())
		in_turns = bv_check_sat_or_negation(expr.value(), alternating,
			holding, deadline);
	if (!in_turns) solver.assertFormula(expr.value());
	const bv_sat_status result = in_turns ? *in_turns
		: bv_check_sat(solver, deadline, ran_out, own_bound,
			[&] { return holding(expr.value(), alternating); });
	LOG_DEBUG << "Verdict of cvc5: "
		<< (result == bv_sat_status::sat ? "sat"
			: result == bv_sat_status::unsat ? "unsat" : "unknown");
	// cvc5's own unknown, with no budget spent, is no answer of the
	// question: its bits decide it, at any width and on tables bounded only
	// by the limits the user set, which end the command when reached. Only
	// the question's own time passing there is a budget spent, as above.
	// The caller of the linear decision takes its turns with its own sweep
	// of the bits.
	if (result == bv_sat_status::unknown && !ran_out && !linear) {
		bool late = false;
		if (auto v = bv_decide_what_cvc5_left(expr.value(), deadline, late))
			return memo(*v ? bv_sat_status::sat : bv_sat_status::unsat);
		if (late) {
			ran_out = true;
			note_time_budget_exhausted(bv_solve_timeout_message(), {},
				own_bound);
		}
	}
	return memo(result);
}

/**
 * @brief The free constants of @p t, each once, in the order a depth-first
 * walk from the left first meets them.
 *
 * The walk reads only the structure of @p t, which cvc5_term_to_text keeps,
 * so a position here names the same constant in a process that built @p t
 * again from its text: that is how a bounded child tells which value is
 * whose (bv_model_child).
 * @param t The term.
 * @return The constants.
 */
inline std::vector<cvc5::Term> bv_free_constants(const cvc5::Term& t) {
	std::unordered_set<uint64_t> seen;
	std::vector<cvc5::Term> found, stack{ t };
	while (!stack.empty()) {
		cvc5::Term x = stack.back(); stack.pop_back();
		if (!seen.insert(x.getId()).second) continue;
		if (x.getKind() == cvc5::Kind::CONSTANT) found.push_back(x);
		for (size_t i = x.getNumChildren(); i-- > 0;)
			stack.push_back(x[i]);
	}
	return found;
}

/**
 * @brief Solves @p question on a fresh solver set up for models and, when
 * it is sat, writes the value of each of @p vars to the file at @p path, in
 * binary, one per line.
 *
 * The work of a bounded child that looks for a model: the answer of a child
 * is one byte, so the model crosses to the parent in the file.
 * @param question The cvc5 term.
 * @param alternating Whether the quantification alternates (the
 * alternation gate of `config_cvc5_solver`).
 * @param vars The terms whose values are written.
 * @param path The UTF-8 path of the file the parent made for the values.
 * @return The verdict as a `bv_sat_status` byte; nullopt when the values
 * could not be written.
 */
inline std::optional<uint8_t> bv_model_to_file(const cvc5::Term& question,
	bool alternating, const std::vector<cvc5::Term>& vars,
	const std::string& path)
{
	cvc5_solver solver;
	config_cvc5_solver(solver, false, alternating);
	solver.assertFormula(question);
	auto r = solver.checkSat();
	if (!r.isSat()) return static_cast<uint8_t>(r.isUnknown()
		? bv_sat_status::unknown : bv_sat_status::unsat);
	std::string text;
	for (const auto& v : vars)
		text += solver.getValue(v).getBitVectorValue(2) + '\n';
	if (!fs::write(fs::to_path(path), text).has_value())
		return std::nullopt;
	return static_cast<uint8_t>(bv_sat_status::sat);
}

/**
 * @brief The request of a bounded child that solves @p question for the
 * values of its free constants (bv_free_constants), as bv_model_to_file
 * does.
 * @param question The cvc5 term.
 * @param alternating As for bv_model_to_file.
 * @param path The file the child writes the values to.
 * @return The request, or nullopt when @p question has no text.
 */
inline std::optional<std::string> bv_model_request(const cvc5::Term& question,
	bool alternating, const std::string& path)
{
	auto text = cvc5_term_to_text(question);
	if (!text) return std::nullopt;
	// the length goes first, so the path may hold any byte
	return std::to_string(static_cast<int>(cvc5_options))
		+ (alternating ? " 1 " : " 0 ") + std::to_string(path.size())
		+ '\n' + path + '\n' + *text;
}

/**
 * @brief The job of a bounded child: solves the question of a
 * bv_model_request for its model.
 * @param request The request.
 * @return As bv_model_to_file, or nullopt when @p request is not a valid
 * request.
 */
inline std::optional<uint8_t> bv_model_child(const std::string& request) {
	std::istringstream in(request);
	int options = -1, alternating = -1;
	size_t length = 0;
	if (!(in >> options >> alternating >> length) || options < 0
		|| options > static_cast<int>(cvc5_option_set::combined_best)
		|| (alternating != 0 && alternating != 1)
		|| length == 0 || length > request.size())
		return std::nullopt;
	in.get();
	std::string path(length, '\0');
	if (!in.read(path.data(), static_cast<std::streamsize>(length)))
		return std::nullopt;
	auto question = cvc5_term_from_text(std::string(
		std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()));
	if (!question) return std::nullopt;
	cvc5_options = static_cast<cvc5_option_set>(options);
	return bv_model_to_file(*question, alternating == 1,
		bv_free_constants(*question), path);
}

inline const bool bv_model_child_registered =
	(register_bounded_child("bv-model", &bv_model_child), true);

/**
 * @internal
 * @brief The model of @p expr, one value per entry of @p free_vars.
 *
 * Every question gets a fresh solver: checkSat() is not safe to replay on a
 * shared or reset solver instance.
 * @param expr The translated formula.
 * @param free_vars The tau variables and their cvc5 terms.
 * @param alternating Whether @p expr has alternating quantifiers.
 * @param status Set to the verdict.
 * @return The model when sat, nullopt for unsat and unknown.
 * @endinternal
 */
/**
 * @internal
 * @brief A model of @p expr found on the bits (BDD), for a question with
 * alternating quantifiers, or nullopt when the bits decline it.
 *
 * cvc5's quantifier instantiation can run for minutes on such a question
 * even over two bits: the first step of `always ([t > 0] -> (i[t]:bv[2] *
 * (o[t-1]:bv[2] | o[t]:bv[2])) < ((o[t-1]:bv[2] & i[t]:bv[2]) ^ {3}:bv[2]))`
 * asks for an o[0] from which every i[1] has an answer, and passed the
 * default bound of 60 s, where the bits decide it at once.
 * bv_formula_sat_status already decides such questions on the bits first;
 * a model is found the same way.
 *
 * Correctness: the bits decide a formula exactly whenever they answer
 * (cvc5_bitblast_sat), and on sat they give the values of its free
 * constants read off one path of its BDD to the true leaf, which satisfy
 * it with its bound variables quantified as written (the proof is at
 * cvc5_bitblast_sat). A variable of @p free_vars the translated formula
 * does not hold has no bearing on it and takes 0, as in the bounded child
 * of bv_model. Domain: what the bits take (widths up to
 * bv_bitblast_max_width, the node budget and the growing tables of
 * bv_decide_on_growing_bits, the product width, the question's deadline).
 * Fallback: a decline leaves the question to cvc5 (bv_model) unchanged.
 * @param status Set to sat or unsat when the bits decide.
 * @param late Set when the bits stopped at the question's deadline: as in
 * bv_formula_sat_status the question is then unknown, and not asked again.
 * @return The model, or nullopt with @p status unsat when the formula is
 * unsat, or nullopt with @p status unchanged when the bits decline.
 * @endinternal
 */
template <NodeType node>
std::optional<subtree_map<node, bv>> bv_model_on_bits(const bv& expr,
	const subtree_map<node, bv>& free_vars, bv_sat_status& status,
	bool& late)
{
	late = false;
	if (!bv_bitblast_max_nodes) return std::nullopt;
	std::unordered_map<cvc5::Term, std::string> bits;
	bool outgrown = false;
	const auto deadline = bv_question_deadline();
	auto v = cvc5_bitblast_sat(expr, bv_bitblast_max_width,
		bv_bitblast_max_nodes, deadline, &late,
		cvc5_bitblast_product_width, &outgrown, &bits);
	if (!v && !late && outgrown)
		v = bv_decide_on_growing_bits(expr, bv_bitblast_max_width,
			deadline, late, &bits);
	if (!v) return std::nullopt;
	if (!*v) {
		status = bv_sat_status::unsat;
		LOG_DEBUG << "Bitvector system is unsat on the bits: no model";
		return std::nullopt;
	}
	auto& tm = cvc5_term_manager;
	subtree_map<node, bv> model;
	for (const auto& [tau_var, bv_var] : free_vars) {
		const uint32_t width = bv_var.getSort().getBitVectorSize();
		auto it = bits.find(bv_var);
		model.emplace(tau_var, it == bits.end()
			? tm.mkBitVector(width, uint64_t{ 0 })
			: tm.mkBitVector(width, it->second, 2));
	}
	status = bv_sat_status::sat;
	LOG_DEBUG << "Model found on the bits (BDD)";
	return model;
}

template <NodeType node>
std::optional<subtree_map<node, bv>> bv_model(const bv& expr,
	const subtree_map<node, bv>& free_vars, bool alternating,
	bv_sat_status& status)
{
	// Under alternation cvc5's instantiation can run past any bound on a
	// question the bits decide at once (bv_model_on_bits): the bits first.
	if (alternating) {
		bv_sat_status on_bits = bv_sat_status::unknown;
		bool late = false;
		auto m = bv_model_on_bits<node>(expr, free_vars, on_bits, late);
		if (m || on_bits == bv_sat_status::unsat) {
			status = on_bits;
			return m;
		}
		if (late) {
			status = bv_sat_status::unknown;
			LOG_DEBUG << "Time budget spent while solving on the bits: "
				"no model";
			bool own_bound = false;
			bv_question_deadline(&own_bound);
			note_time_budget_exhausted(bv_solve_timeout_message(), {},
				own_bound);
			return std::nullopt;
		}
	}
	auto holding_question = [&] {
		auto s = std::make_unique<cvc5_solver>();
		config_cvc5_solver(*s, false, alternating);
		s->assertFormula(expr);
		return s;
	};
	auto held = holding_question();
	bool ran_out = false, own_bound = false;
	const auto deadline = bv_question_deadline(&own_bound);
	status = bv_check_sat_in_slices(held, holding_question, deadline, ran_out,
		own_bound);
	cvc5_solver& solver = *held;
	if (status == bv_sat_status::sat) {
		subtree_map<node, bv> model;
		for (const auto& [tau_var, bv_var] : free_vars)
			model.emplace(tau_var, solver.getValue(bv_var));
		return model;
	}
	if (status == bv_sat_status::unknown)
		LOG_DEBUG << "Bitvector system undecided by cvc5 (unknown): no model";
	else LOG_DEBUG << "Bitvector system is unsat: no model";
	return std::nullopt;
}

/**
 * @internal
 * @brief Moves @p model to the extreme of @p expr, bit by bit from the top.
 * @return `false` when a step stays undecided.
 * @endinternal
 */
template <NodeType node>
bool bv_tighten_model_in_order(bv expr,
	const subtree_map<node, bv>& free_vars, bool alternating, bool maximum,
	subtree_map<node, bv>& model, const trefs& order)
{
	auto& tm = cvc5_term_manager;
	auto bit_of = [](const bv& value, uint32_t i) {
		const std::string bits = value.getBitVectorValue(2);
		return i < bits.size() && bits[bits.size() - 1 - i] == '1';
	};
	auto tighten_variable = [&](tref var, const bv& bv_var) {
		const uint32_t n = bv_var.getSort().getBitVectorSize();
		const size_t type = tree<node>::get(var).get_ba_type();
		const bool is_float = is_float_type_family<node>(type);
		const bool is_signed = is_float || is_int_type_family<node>(type);
		// the sign bit of a float[e,p] once it is found: of two negative
		// values the one of the greater bits is the lesser
		bool negative = false;
		for (uint32_t i = n; i-- > 0;) {
			if (is_float && i + 2 == n)
				negative = bit_of(model.find(var)->second, n - 1);
			// the top bit of an int[n] or a float[e,p] is its sign: the
			// greatest value has it clear
			const bool wanted_bit = maximum
				!= ((is_signed && i + 1 == n) || negative);
			bv bit = tm.mkTerm(tm.mkOp(cvc5::Kind::BITVECTOR_EXTRACT,
				{ i, i }), { bv_var });
			auto pinned = [&](bool value) {
				return tm.mkTerm(cvc5::Kind::AND, { expr,
					tm.mkTerm(cvc5::Kind::EQUAL,
						{ bit, tm.mkBitVector(1, value ? 1 : 0) }) });
			};
			bv wanted = pinned(wanted_bit);
			if (bit_of(model.find(var)->second, i) == wanted_bit) {
				expr = wanted;
				continue;
			}
			bv_sat_status status = bv_sat_status::unknown;
			auto better = bv_model<node>(wanted, free_vars, alternating,
				status);
			if (better) {
				model = std::move(*better);
				expr = wanted;
			} else if (status == bv_sat_status::unsat)
				expr = pinned(!wanted_bit);
			else return false;
		}
		return true;
	};
	if (order.empty()) {
		for (const auto& [var, term] : free_vars)
			if (!tighten_variable(var, term)) return false;
		return true;
	}
	subtree_map<node, size_t> priority;
	for (size_t i = 0; i < order.size(); ++i)
		priority.try_emplace(untype<node>(order[i]), i);
	using ranked_variable = std::pair<size_t,
		typename subtree_map<node, bv>::const_iterator>;
	std::vector<ranked_variable> vars;
	vars.reserve(free_vars.size());
	for (auto it = free_vars.begin(); it != free_vars.end(); ++it) {
		auto rank = priority.find(untype<node>(it->first));
		vars.emplace_back(rank == priority.end() ? order.size() : rank->second,
			it);
	}
	// Unlisted variables keep their relative order in free_vars.
	std::ranges::stable_sort(vars, {}, &ranked_variable::first);
	for (const auto& [_, it] : vars)
		if (!tighten_variable(it->first, it->second)) return false;
	return true;
}

template <NodeType node>
bool bv_tighten_model(bv expr, const subtree_map<node, bv>& free_vars,
	bool alternating, bool maximum, subtree_map<node, bv>& model)
{
	return bv_tighten_model_in_order<node>(std::move(expr), free_vars,
		alternating, maximum, model, {});
}

/**
 * @internal
 * @brief A model of @p form, tightened to an extreme when @p maximum is set.
 * @endinternal
 */
template <NodeType node>
result<std::optional<solution<node>>> solve_bv_model(const tref form,
	std::optional<bool> maximum, const trefs& order = {})
{
	using tau = tree<node>;
	using tt = tau::traverser;
	using res = result<std::optional<solution<node>>>;
	res r;
	LOG_TRACE << "solve_bv/form: " << LOG_FM(form);

	// Once a budget ran out, the unit of work asking has no answer to give.
	if (!time_budget_exhausted().empty()) {
		LOG_DEBUG << "Time budget already spent: no model is searched";
		return r.with_value(std::nullopt);
	}

	subtree_map<node, bv> vars, free_vars;
	const bool alternating = has_alternating_quantifiers<node>(form);

	auto expr = r.merge_take(bv_eval_node<node>(tt(form), vars, free_vars));
	if (r.has_error()) return r;
	// nullopt is the answer that the formula has no model, and a caller
	// takes it as such (solve_paths drops the path, and with every path
	// dropped answers no solution). A formula the translator does not read
	// says nothing about its models: an error.
	if (!expr.has_value()) {
		LOG_DEBUG << "Failed to translate the formula to cvc5: " << LOG_FM(form);
		return r.with_error(code::unsupported_operation,
			"the bitvector solver cannot read this formula, so it "
			"cannot tell whether it has a solution",
			{{label::value, truncate_for_message(TAU_TO_STR(form))}});
	}
	LOG_DEBUG << "Formula to solve, translated to cvc5: " << expr.value();

	bv_sat_status status = bv_sat_status::unknown;
	auto model = bv_model<node>(expr.value(), free_vars, alternating, status);
	if (!model) {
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
		const bool tightened = order.empty()
			? bv_tighten_model<node>(expr.value(), free_vars,
				alternating, *maximum, *model)
			: bv_tighten_model_in_order<node>(expr.value(), free_vars,
				alternating, *maximum, *model, order);
		// As for the model above: a step stopped by a time limit has
		// recorded that limit, which the unit of work answers with, and
		// is no undecided search.
		if (!tightened && !time_budget_exhausted().empty())
			return r.with_value(std::nullopt);
		if (!tightened)
			return r.with_error(code::solver_error, messages::bv_extreme_undecided);
	}
	solution<node> s;
	for (const auto& [tau_var, cte] : *model)
		s.emplace(tau::get(tau::bf, tau_var),
			tau::get(tau::bf, tau::get_ba_constant(cte,
				get_ba_type_tree<node>(bv_type_id_like<node>(
					tau::get(tau_var).get_ba_type(),
					cte.getSort().getBitVectorSize())))));
	LOG_DEBUG << "Bitvector system is sat, model read from cvc5: " << LOG_VAL(s);
	LOG_TRACE << "solve_bv/s: " << LOG_VAL(s);
	return r.with_value(std::move(s));
}

/** @internal @copydoc solve_bv(tref) @endinternal */
template <NodeType node>
result<std::optional<solution<node>>> solve_bv(const tref form) {
	return solve_bv_model<node>(form, std::nullopt);
}

/** @internal @copydoc solve_bv_extreme @endinternal */
template <NodeType node>
result<std::optional<solution<node>>> solve_bv_extreme(const tref form,
	bool maximum)
{
	return solve_bv_model<node>(form, maximum);
}

/** @internal @copydoc solve_bv(const trefs&) @endinternal */
template<NodeType node>
result<std::optional<solution<node>>> solve_bv(const trefs& lits) {
	using tau = tree<node>;

	return solve_bv<node>(tau::build_wff_and(lits));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_BA_SOLVER_TMPL_H__
