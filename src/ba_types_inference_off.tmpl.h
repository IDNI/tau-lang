// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Typing under `overflow off` (overflow_mode.h), part of infer_ba_types.
//
// Under `overflow on` an atom is one type scope: every member of it gets one
// type. Under `overflow off` that is wrong for arithmetic: `x:bv[8] + y:bv[8]
// = z` makes z nine bits wide while x and y stay eight. So, under `overflow
// off`, infer_ba_types types an atom (and a top level term, a predicate
// argument, a cast operand) that holds arithmetic or a call through
// off_typer below instead of its single scope:
//
// - the term is cut into SEGMENTS: positions that must have one type. The
//   sides of a comparison, the operands of a Boolean operator and the
//   operator itself are one segment; each operand of `+`, `*`, `<<`, min,
//   max, the divisor of `/`, the dividend of `%`, the amount of `>>`, the
//   argument of a call starts a segment of its own;
// - a segment's type is the unification of what its members say: annotated
//   leaves, typed constants, casts, the result type of a called function,
//   the type the resolver (the inference's scopes) already knows for a
//   variable, the parameter type for a call argument;
// - the arithmetic operators link the segments by WIDTH CONSTRAINTS: W(a+b)
//   = max(W(a), W(b)) + 1 (no bit added by an operand of width 0, the
//   literal `0`), W(a*b) = W(a) + W(b), W(a << k) = W(a) + k, min/max the
//   wider operand, `/` and `>>` the width of the left operand, `%` the
//   width of the divisor (operator_width, for every term alike). They are
//   solved by propagation to a fixed point, with the resolver's knowledge
//   of the variables;
// - a term that holds a signed type (int[n]) or a difference, whose value can
//   be negative, is SIGNED: its constraints compute the reading beside the
//   width. A difference is signed, W(a-b) = max(W(a), W(b)) + 1; an unsigned
//   operand beside a signed one counts as a signed one a bit wider, and the
//   result is signed; the signed `a / b` takes W(a) + 1, for the least number
//   divided by -1. The order operators min and max, like the comparisons,
//   take operands of one reading. A floating-point type is kept by its
//   arithmetic: the operands and the result have that type, or the term is
//   refused, before any width is computed;
// - a segment of nothing but untyped `0` has width 0: it is the zero of
//   whatever it meets;
// - when every segment is typed, the term is rebuilt at those types and
//   every operator is computed at a width that cannot wrap: its operands
//   are zero-extended by casts, and a result narrower than that width (of
//   `/`, `%`, `>>`) is cut back by a cast that loses nothing. The variables
//   learned here are assigned in the resolver, so the other atoms see them;
// - when a segment stays untyped the term is left as it is (nothing of it
//   is typed at a guessed width) and counted as pending. infer_ba_types
//   types the tree again while that makes progress, and on its last round a
//   term still pending is a type error. Nothing else types an arithmetic
//   operator under `overflow off`: the generic retyping of operators skips
//   them, and an arithmetic operator still untyped is an error.
//
// Division and remainder: under `overflow off` `a / b` and `a % b` have no
// value when b is 0, so the atom holding them is false and its negation
// true. The atom gets the conjunct `b != 0` for each divisor it holds,
// placed by the enclosing formula node; a cast to a type that may not hold the
// number gives its condition the same way. A term quantifier has a value where
// its body has one at every value of the variable, so a condition that reads
// the variable leaves it under `all`. A function cannot do arithmetic
// under `overflow off` (a present limitation, 2 December): it is a
// Boolean function of one type, typed as under `overflow on`; a predicate is
// a formula, typed as any other.

#include <algorithm>
#include <charconv>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "global_limits.h"
#include "natural_bits.h"
#include "overflow_mode.h"

namespace idni::tau_lang {

/// The signature of a definition: <symbol, offset arity, argument arity>.
using off_signature = std::tuple<size_t, int_t, int_t>;

/// The state of the `overflow off` typing of one part of a tree, shared by
/// the rounds infer_ba_types makes over it.
template <NodeType node>
struct overflow_off_state {
	/// This round is the last: a term still pending is an error.
	bool final_round = false;
	/// Terms left untyped in this round.
	size_t pending = 0;
	/// The first width error; the round stops on it.
	std::optional<std::string> error;
	/// The parameter types of the definitions known so far.
	std::map<off_signature, std::vector<size_t>> params;
	/// The conjuncts `d != 0` waiting for the formula node of the atom or
	/// predicate call they belong to, by that node's rebuilt tref.
	std::map<tref, trefs> guards;
	/// How many times a typer has given a variable a new type in the
	/// resolver: a cast operand typed again with no new type since it
	/// failed fails again.
	size_t learned = 0;
	/// Whether the walk is preceded by off_prelearn (infer_ba_types): set
	/// from the second round on, when the first one left terms pending.
	bool prelearn = false;
	/// While off_prelearn runs: the variables a typer has given a new type
	/// are appended to learned_keys, to type the atoms using them again.
	bool log_learned = false;
	trefs learned_keys;
};

namespace off_detail {

/// The arithmetic operators, whose widths the rule decides.
inline bool is_arith_nt(size_t nt, size_t add, size_t sub, size_t mul,
	size_t div, size_t mod, size_t shl, size_t shr, size_t min, size_t max)
{
	return nt == add || nt == sub || nt == mul || nt == div || nt == mod
		|| nt == shl || nt == shr || nt == min || nt == max;
}

/// The value of a written natural number: decimal, `#x...` or `#b...`;
/// nullopt for anything else or a value past size_t.
/// The value of a written natural number: decimal, `#x...`/`0x...` or
/// `#b...`/`0b...`, in either case; nullopt for anything else; a value past size_t reads
/// as the largest size_t (an amount past any width).
inline std::optional<size_t> numeral(const std::string& s) {
	std::string_view v = s;
	while (!v.empty() && v.front() == ' ') v.remove_prefix(1);
	while (!v.empty() && v.back() == ' ') v.remove_suffix(1);
	int base = 10;
	if (v.size() > 2 && (v[0] == '#' || v[0] == '0')) {
		const char p = static_cast<char>(v[1] | 0x20); // either case
		if (p == 'x') base = 16, v.remove_prefix(2);
		else if (p == 'b') base = 2, v.remove_prefix(2);
	}
	if (v.empty()) return std::nullopt;
	size_t k = 0;
	auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), k, base);
	if (p != v.data() + v.size()) return std::nullopt;
	if (ec == std::errc::result_out_of_range)
		return std::numeric_limits<size_t>::max();
	if (ec != std::errc{}) return std::nullopt;
	return k;
}

inline size_t sat_add(size_t a, size_t b) {
	return a > std::numeric_limits<size_t>::max() - b
		? std::numeric_limits<size_t>::max() : a + b;
}

} // namespace off_detail

/// True when @p n holds, outside offsets, a node a rewrite rule matches on
/// (a capture): such trees are rules, typed under `overflow on`. A capture
/// in a stream offset (`i1[$k]`, in an indexed definition) is an index,
/// not a term, and does not count.
template <NodeType node>
bool off_has_capture(tref n) {
	using tau = tree<node>;
	std::vector<tref> todo{ n };
	while (!todo.empty()) {
		poll_limits();
		const auto& t = tau::get(todo.back());
		todo.pop_back();
		if (t.is(tau::offset) || t.is(tau::offsets)) continue;
		if (t.is(tau::capture)) return true;
		for (tref c : t.children()) todo.push_back(c);
	}
	return false;
}

/// True when @p n holds an arithmetic operator or a call with arguments in
/// term position: the terms a capture beside them makes refused.
template <NodeType node>
bool off_has_arith_or_call(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top([](tref x) {
		const auto& t = tau::get(x);
		const size_t nt = t.get_type();
		return off_detail::is_arith_nt(nt, tau::bf_add, tau::bf_sub,
				tau::bf_mul, tau::bf_div, tau::bf_mod, tau::bf_shl,
				tau::bf_shr, tau::bf_min, tau::bf_max)
			|| t.is(tau::bf_float_op) || t.is(tau::bf_ref);
	}) != nullptr;
}

/// True when @p n holds an arithmetic operator, a call with arguments in
/// term position or a cast: the atoms `overflow off` types by its own
/// rule. A cast has a width of its own (`(bv) x:bv[1]` is 1 bit wide,
/// `(bv[n]) a` n bits wide), which unifying it with the rest of its atom
/// would lose: `(bv) x:bv[1] = {1}:bv[2]` is a comparison of widths 1
/// and 2.
template <NodeType node>
bool off_needs_typing(tref n) {
	using tau = tree<node>;
	return off_has_arith_or_call<node>(n)
		|| tau::get(n).find_top(is<node, tau::bf_cast>) != nullptr;
}

/// The width of the type @p type: nullopt when it names no width (no
/// parameterized family, or its bare family).
template <NodeType node>
std::optional<size_t> off_width(size_t type) {
	if (!type || is_untyped<node>(type)) return std::nullopt;
	auto tt = ba_types<node>::type_tree(type);
	if (!tt.has_value() || !tt.value()) return std::nullopt;
	auto w = pack_type_width<node>(type, tt.value());
	if (!w) return std::nullopt;
	return static_cast<size_t>(*w);
}

/// True when the type @p type is written with a parameter its family
/// cannot have (`bv[65536]`, `bv[0]`): not a bare family, an error.
template <NodeType node>
bool off_bad_width(size_t type) {
	using tau = tree<node>;
	if (!type || is_untyped<node>(type)) return false;
	auto tt = ba_types<node>::type_tree(type);
	if (!tt.has_value() || !tt.value()) return false;
	if (!tau::get(tt.value()).find_top([](tref x) {
		return tau::get(x).is(tau::subtype); })) return false;
	return !pack_type_width<node>(type, tt.value()).has_value()
		&& pack_type_family_incomplete<node>(type, tt.value());
}

/// True when @p t holds a typed arithmetic operator whose value depends on
/// the mode (`+ - * / % << >>`) and that is not marked exact: arithmetic
/// typed under `overflow on`, which can wrap. min and max cannot: they mean
/// the same in both modes.
template <NodeType node>
bool off_has_modular_arith(tref t) {
	using tau = tree<node>;
	return tau::get(t).find_top([](tref x) {
		const auto& xt = tau::get(x);
		return xt.get_ba_type() != 0 && xt.value.ext == 0
			&& off_detail::is_arith_nt(xt.get_type(), tau::bf_add,
				tau::bf_sub, tau::bf_mul, tau::bf_div, tau::bf_mod,
				tau::bf_shl, tau::bf_shr, tau::bf_add, tau::bf_add);
	}) != nullptr;
}

/// True when the type @p type is of a family with arithmetic (bv).
template <NodeType node>
bool off_arith_type(size_t type) {
	return type && !is_untyped<node>(type) && pack_type_has_arith_ops<node>(type);
}

/**
 * @brief @p answer, what an elimination or normalization gave about @p fm,
 * with its arithmetic marked exact under `overflow off`, but for operators
 * that @p fm has from a definition made under `overflow on` and that mean
 * something else here; @p answer itself under `overflow on`.
 *
 * The engines build their arithmetic anew (`x + y = z` as `z = y + x`, a
 * written shift as a product), and write some where the question held none
 * (`ex x:bv[4] (a < x && x < b)` as `a + 1 < b` beside `a < b`), without the
 * marks of the width rule: left so,
 * the answer prints as arithmetic of `overflow on`, which `overflow off`
 * reads as another formula or refuses, and cannot be used there. An operator
 * of the answer computes at the width of its type, which is what the mark
 * says of it. Marked, it prints so that `overflow off` reads it back at that
 * value (under a cast to its width where its operands give another, see the
 * printer), and the answer is used as its tree. A cast that widens an operand
 * of an operator, and one of a quotient, remainder or right shift, is marked
 * too: the rule builds both again, so the text leaves them out where it can.
 *
 * How an operator was typed belongs to it, not to the answer: a definition
 * made under `overflow on` brings its own, which have no mark, beside those of
 * the question and those that an engine writes. The mark is right for an
 * unsigned sum, product or shift of either mode, as each computes at the width
 * of its type. It is wrong for a quotient or a remainder, which has a value
 * for the divisor 0 under `overflow on` alone, and for a signed operator
 * whose result may leave its type, since the cast that would say so has no
 * value there under `overflow off`. No engine says whether such an operator
 * is new. So where @p fm holds one without a mark, those of its kind keep what
 * they have, and the answer is refused as any entry of the other mode is
 * (off_has_modular_arith).
 *
 * Under `overflow on` the answer stays as it is: the bits of a signed value
 * are read through a few exact nodes in both modes (lower_bv_readings), which
 * say nothing of the arithmetic around them, and `overflow on` reads each cast
 * as it is written.
 */
template <NodeType node>
tref off_marked_as(tref fm, tref answer) {
	using tau = tree<node>;
	if (!arith_overflow_off || !fm || !answer) return answer;
	auto is_op = [](const tau& t) {
		return off_detail::is_arith_nt(t.get_type(), tau::bf_add,
			tau::bf_sub, tau::bf_mul, tau::bf_div, tau::bf_mod,
			tau::bf_shl, tau::bf_shr, tau::bf_min, tau::bf_max)
			&& off_arith_type<node>(t.get_ba_type());
	};
	auto is_quotient = [](const tau& t) {
		return t.is(tau::bf_div) || t.is(tau::bf_mod); };
	auto may_leave_type = [](const tau& t) {
		return (t.is(tau::bf_add) || t.is(tau::bf_sub)
				|| t.is(tau::bf_mul) || t.is(tau::bf_shl))
			&& has_signed_reading<node>(t.get_ba_type());
	};
	// whether the question holds such an operator without a mark
	auto brings = [&](auto&& kind) {
		return tau::get(fm).find_top([&](tref x) {
			const auto& t = tau::get(x);
			return !t.value.ext && is_op(t) && kind(t); }) != nullptr;
	};
	const bool quotients = brings(is_quotient);
	const bool leaving = brings(may_leave_type);
	// whether the operator @p t of the answer is computed as marked
	auto marks = [&](const tau& t) {
		return t.value.ext || !((quotients && is_quotient(t))
			|| (leaving && may_leave_type(t)));
	};
	auto built = [](node v, const trefs& ch, bool mark) {
		return tau::get_raw(mark ? node(v.nt, v.data, v.term, v.ba_type, 1)
			: v, ch.data(), ch.size());
	};
	// the width of the term @p b (a bf), 0 when it is no arithmetic term
	auto width = [](tref b) -> size_t {
		const size_t type = find_ba_type<node>(b);
		return off_arith_type<node>(type)
			? off_width<node>(type).value_or(0) : 0;
	};
	// the term under the cast that the term @p b is, nullptr for no cast
	// between arithmetic types
	auto under_cast = [&width](tref b) -> tref {
		const auto& t = tau::get(b);
		if (!t.is(tau::bf) || !t.child_is(tau::bf_cast)
			|| !t[0].has_child()) return nullptr;
		const tref o = t[0].first();
		return width(b) && width(o) ? o : nullptr;
	};
	auto mark_cast = [&built](tref b) {
		const auto& t = tau::get(b);
		return built(t.value, { built(t[0].value, t[0].get_children(),
			true) }, false);
	};
	subtree_map<node, tref> changes;
	auto f = [&](tref x) {
		const auto& t = tau::get(x);
		const bool op = is_op(t) && marks(t);
		trefs ch;
		bool changed = op && !t.value.ext;
		for (tref c : t.children()) {
			auto it = changes.find(c);
			tref n = it == changes.end() ? c : it->second;
			if (op) if (const tref o = under_cast(n);
				o && width(o) <= width(n)) n = mark_cast(n);
			changed = changed || n != c;
			ch.push_back(n);
		}
		tref n = changed ? built(t.value, ch, op) : x;
		if (const tref o = under_cast(n)) {
			const auto& cut = tau::get(o);
			if ((cut.child_is(tau::bf_div) || cut.child_is(tau::bf_mod)
				|| cut.child_is(tau::bf_shr)) && cut[0].value.ext)
					n = mark_cast(n), changed = true;
		}
		if (changed) changes.insert_or_assign(x, n);
		return true;
	};
	post_order<node>(answer).search(f);
	auto it = changes.find(answer);
	return it == changes.end() ? answer : it->second;
}

/// True when the history entry @p t is used as its tree in a formula, in
/// both modes: it holds a node marked exact (an operator or cast typed
/// under `overflow off`), also inside its tau constants, which its printed
/// text cannot carry. Any other entry is printed and read again, as devel
/// reads it. A property of the tree alone: it does not depend on which
/// command, line or session stored it.
template <NodeType node>
bool off_history_exact(tref t) {
	using tau = tree<node>;
	return tau::get(t).find_top([](tref x) {
		const auto& xt = tau::get(x);
		if (xt.value.ext != 0) return true;
		// an operation that holds the rounding mode it was written under,
		// which the text of the entry does not say
		if (xt.is(tau::bf_float_op)) return true;
		// a tau constant: the trees of its own specification, its main
		// formula and its definitions
		if (!xt.is(tau::ba_constant) || xt.get_ba_constant_id() == 0
			|| !is_spec_type<node>(xt.get_ba_type())) return false;
		bool found = false;
		std::visit([&](const auto& v) {
			using BA = std::decay_t<decltype(v)>;
			if constexpr (is_tau_ba_v<BA>) {
				if (v.nso_rr.main)
					found = off_history_exact<node>(v.nso_rr.main->get());
				for (const auto& rule : v.nso_rr.rec_relations)
					found = found
						|| (rule.first && off_history_exact<node>(
							rule.first->get()))
						|| (rule.second && off_history_exact<node>(
							rule.second->get()));
			}
		}, xt.get_ba_constant());
		return found;
	}) != nullptr;
}

/// The type name of @p type without its leading ':'.
template <NodeType node>
std::string off_type_name(size_t type) {
	std::string s = ba_types<node>::name_or_invalid(type);
	if (!s.empty() && s.front() == ':') s.erase(0, 1);
	return s;
}

/// The printed form of @p t for a message, without untyped markers.
template <NodeType node>
std::string off_str(tref t) {
	std::string s = truncate_for_message(TAU_TO_STR(t));
	for (const std::string& u : { std::string(":untyped") })
		for (size_t p; (p = s.find(u)) != std::string::npos; )
			s.erase(p, u.size());
	// no text can write the name of an operator's value
	const std::string name = second_order::value_prefix;
	for (size_t p; (p = s.find(name)) != std::string::npos; ) {
		const size_t end = s.find_first_not_of("0123456789", p + name.size());
		s.replace(p, end == std::string::npos ? end : end - p,
			"the value of an operator");
	}
	return s;
}

/**
 * @brief The `overflow off` typing of one term or atom (see the head of
 * this file).
 */
template <NodeType node>
struct off_typer {
	using tau = tree<node>;
	using tt = typename tau::traverser;

	type_scoped_resolver<node>& resolver;
	const std::map<off_signature, size_t>& fsyms;
	overflow_off_state<node>& st;
	/// A cast operand: its variables take their types from their own
	/// annotations and the open scopes, and nothing is assigned back.
	bool read_only = false;

	off_typer(type_scoped_resolver<node>& r,
		const std::map<off_signature, size_t>& f,
		overflow_off_state<node>& s, bool ro = false)
		: resolver(r), fsyms(f), st(s), read_only(ro) {}

	// ---- segments ---------------------------------------------------

	struct seg_t {
		/// 0 (nothing known), a family (`bv`), or a full type.
		size_t type = 0;
		/// Width 0: the zero of whatever it meets.
		bool zero = false;
		/// A leaf of it is not the untyped literal `0`.
		bool nonzero_leaf = false;
		/// A member whose type is not known yet, for the message.
		tref culprit = nullptr;
		/// Casts to a bare family (`(bv) a`) whose operand is not typed
		/// yet: such a cast is as wide as its operand, which may be of
		/// width 0, so the segment is neither known to be the zero nor
		/// known not to be.
		size_t deferred = 0;
		/// Some constraint (other than c_same_family) computes this
		/// segment (kept on the root; merge joins the bits). Read by
		/// produced() in O(1) instead of a scan of every constraint.
		bool produced = false;
	};
	std::vector<size_t> up;
	std::vector<seg_t> segs;

	size_t new_seg() {
		up.push_back(up.size());
		segs.push_back({});
		return up.size() - 1;
	}
	size_t find(size_t s) {
		while (up[s] != s) s = up[s] = up[up[s]];
		return s;
	}

	enum ck { c_add, c_mul, c_max, c_shl, c_same_family,
		// of a signed term only
		c_sub, c_div, c_mod };
	struct con { ck k; size_t r, a, b; size_t amount; int item; };
	/// The width of the operator of @p c over operands of the widths @p a
	/// and @p b, which it computes signed when @p sgn: the width rule of
	/// both kinds of term, so that an operator is as wide inside a
	/// difference as it is alone. Width 0 is that of the literal 0. A
	/// difference, which is of a signed term only, has its own (signed_step).
	static size_t operator_width(const con& c, size_t a, size_t b, bool sgn) {
		switch (c.k) {
		// the literal 0 adds no carry
		case c_add: return std::max(a, b) + (a > 0 && b > 0 ? 1 : 0);
		case c_mul: return off_detail::sat_add(a, b);
		case c_max: return std::max(a, b);
		case c_shl: return off_detail::sat_add(a, c.amount);
		// the least number divided by -1 takes one bit more
		case c_div: return a > 0 ? a + (sgn ? 1 : 0) : 0;
		case c_mod: return b;
		case c_same_family: case c_sub: break;
		}
		return 0;
	}
	std::vector<con> cons;
	/// Adds the constraint @p c, and marks the segment it computes.
	void add_con(const con& c) {
		cons.push_back(c);
		if (c.k != c_same_family) segs[find(c.r)].produced = true;
	}

	/// The segment of each variable met, by its key (canonize).
	subtree_map<node, size_t> var_seg;
	/// The variables met, for writing their types back.
	std::vector<std::pair<tref, size_t>> var_keys;

	// ---- items: one per term position --------------------------------

	enum ik { i_var, i_const, i_top, i_bottom, i_typed, i_bool, i_arith,
		i_cast, i_call, i_quant, i_amount };
	struct item {
		ik kind = i_typed;
		tref bf = nullptr;    // the `bf` node of the position
		tref inner = nullptr; // its single child
		size_t nt = 0;        // the kind of the inner node
		size_t seg = 0;
		std::vector<int> ch;  // the items of the operands
		size_t amount = 0;    // a literal shift amount
		/// i_cast: the typed operand, its type and the cast's type.
		tref operand = nullptr;
		size_t operand_type = 0, cast_type = 0;
		/// i_cast: the conditions under which that operand has a value.
		trefs operand_guards;
		/// i_call: the ref, the arguments' items and the fallback item.
		std::vector<int> args;
		int fallback = -1;
		off_signature sig{};
		bool sig_known = false;
		/// i_quant: the bound variables (bf-less variable nodes).
		trefs bound;
		/// the divisor of / and % (an index in ch), else -1
		int divisor = -1;
		/// i_cast: the binders around the cast and their groups.
		std::vector<subtree_set<node>> bstack;
		subtree_map<node, size_t> bsegs;
		/// i_cast, deferred: what its operand's typer knew when it
		/// failed (the count of learned types, the binders' types).
		size_t learned_at = 0;
		subtree_map<node, size_t> bound_types_at;
	};
	std::vector<item> items;
	/// The variables bound by the term quantifiers we are under.
	std::vector<subtree_set<node>> bound_stack;
	/// Their groups, innermost last. A cast operand (a typer of its own)
	/// knows the names only: it gives each a group of its own.
	std::vector<subtree_map<node, size_t>> bound_segs;
	subtree_map<node, size_t> outer_bound;
	/// The types of those, as the typer of the enclosing term knows them.
	subtree_map<node, size_t> outer_bound_types;
	static constexpr size_t npos = std::numeric_limits<size_t>::max();

	/// The group of @p k when a term quantifier around binds it, else npos.
	size_t bound_seg(tref k) {
		for (auto it = bound_segs.rbegin(); it != bound_segs.rend(); ++it)
			if (auto f = it->find(k); f != it->end()) return f->second;
		for (const auto& bs : bound_stack)
			if (bs.contains(k)) {
				if (auto f = outer_bound.find(k); f != outer_bound.end())
					return f->second;
				size_t s = new_seg();
				outer_bound.emplace(k, s);
				if (auto t = outer_bound_types.find(k);
					t != outer_bound_types.end())
					set_type(s, t->second, k);
				return s;
			}
		return npos;
	}
	/// The term type_term types.
	tref top_bf = nullptr;
	/// A divisor that is the constant 0 was met.
	bool zero_divisor = false;
	/// A cast whose type may not hold the number was met.
	bool partial_cast = false;
	/// The type given to a segment nothing types and no arithmetic
	/// touches, in the last round with defaults on; 0 for none.
	size_t default_type = 0;
	/// The term is signed: a signed type or a difference is in it.
	bool signed_term = false;

	/// Whether the values of the type @p t (a full type or a family) are
	/// read as signed numbers.
	static bool reads_signed(size_t t) {
		return has_signed_reading<node>(t);
	}

	/// Whether the term or atom @p a holds a signed type, by an annotation,
	/// a cast, a function's result or what the resolver knows of a variable,
	/// or a difference.
	bool holds_signed(tref a) {
		return tau::get(a).find_top([this](tref x) {
			const auto& t = tau::get(x);
			if (t.is(tau::bf_sub)) return true;
			if (reads_signed(get_effective_ba_type<node>(x))) return true;
			if (t.is(tau::variable) && t.has_child()) {
				const size_t known = resolver.type_id_of(key_of(x));
				if (reads_signed(known)) return true;
				if (auto b = outer_bound_types.find(key_of(x));
					b != outer_bound_types.end())
						return reads_signed(b->second);
			}
			if (t.is(tau::bf_ref)) {
				auto f = fsyms.find(get_function_signature<node>(t.first()));
				return f != fsyms.end() && reads_signed(f->second);
			}
			return false;
		}) != nullptr;
	}

	/// The type @p t without its colon, for a message.
	static std::string named(size_t t) { return off_type_name<node>(t); }

	std::optional<std::string> err;
	void fail(const std::string& m) { if (!err) err = m; }

	/// Unifies the segment @p s with the type @p t; a conflict is an
	/// error, worded by @p what.
	void set_type(size_t s, size_t t, tref what) {
		if (!t || is_untyped<node>(t)) return;
		s = find(s);
		size_t cur = segs[s].type;
		if (!cur) { segs[s].type = t; return; }
		auto u = unify<node>(cur, t);
		if (!u.has_value()) {
			note_pending_failure(std::move(u));
			fail("Incompatible type information in " + off_str<node>(what)
				+ ", expected " + ba_types<node>::name_or_invalid(cur)
				+ ", found " + ba_types<node>::name_or_invalid(t));
			return;
		}
		segs[s].type = u.value();
	}

	void merge(size_t a, size_t b, tref what) {
		a = find(a), b = find(b);
		if (a == b) return;
		up[b] = a;
		segs[a].zero = segs[a].zero && segs[b].zero;
		segs[a].nonzero_leaf = segs[a].nonzero_leaf || segs[b].nonzero_leaf;
		segs[a].deferred += segs[b].deferred;
		segs[a].produced = segs[a].produced || segs[b].produced;
		if (!segs[a].culprit) segs[a].culprit = segs[b].culprit;
		set_type(a, segs[b].type, what);
	}

	// ---- reading the term ------------------------------------------

	/// The canonical key of the variable node @p v.
	static tref key_of(tref v) { return canonize<node>(v); }

	/// The literal amount of a shift: an untyped or typed number, or 0.
	std::optional<size_t> literal_amount(tref bfn) {
		const auto& b = tau::get(bfn);
		if (!b.is(tau::bf) || b.children_size() != 1) return std::nullopt;
		const auto& l = b.first_tree();
		if (l.is(tau::bf_f)) return 0;
		if (l.is(tau::bf_t)) {
			// a typed 1 is all ones of its width
			auto w = off_width<node>(get_effective_ba_type<node>(l.get()));
			if (!w) return std::nullopt;
			// past the host word: larger than any width, saturated
			if (*w >= static_cast<size_t>(std::numeric_limits<size_t>::digits))
				return std::numeric_limits<size_t>::max();
			return (size_t{ 1 } << *w) - 1;
		}
		if (!l.is(tau::ba_constant)) return std::nullopt;
		if (l.data() == 0) {
			if (tref src = tt(l.get()) | tau::source | tt::ref; src)
				return off_detail::numeral(tau::get(src).get_string());
			if (l.children_size() > 0)
				return off_detail::numeral(
					l.first_tree().get_string());
			return std::nullopt;
		}
		std::stringstream ss;
		ss << l.get_ba_constant();
		return off_detail::numeral(ss.str());
	}

	/// The value of the literal amount of a shift, as literal_amount
	/// reads it, of any size.
	std::optional<natural_bits::natural> literal_level(tref bfn) {
		const auto& b = tau::get(bfn);
		if (!b.is(tau::bf) || b.children_size() != 1) return std::nullopt;
		const auto& l = b.first_tree();
		if (l.is(tau::bf_f)) return natural_bits::natural{};
		if (l.is(tau::bf_t)) {
			auto w = off_width<node>(get_effective_ba_type<node>(l.get()));
			if (!w) return std::nullopt;
			return natural_bits::all_ones(*w);
		}
		if (!l.is(tau::ba_constant)) return std::nullopt;
		if (l.data() == 0) {
			if (tref src = tt(l.get()) | tau::source | tt::ref; src)
				return natural_bits::of_numeral(tau::get(src).get_string());
			if (l.children_size() > 0)
				return natural_bits::of_numeral(
					l.first_tree().get_string());
			return std::nullopt;
		}
		std::stringstream ss;
		ss << l.get_ba_constant();
		return natural_bits::of_numeral(ss.str());
	}

	/// A written shift amount with a type must be a value of that type,
	/// and of an algebra with arithmetic.
	bool amount_well_typed(tref bfn) {
		const auto& l = tau::get(bfn).first_tree();
		size_t own = get_effective_ba_type<node>(l.get());
		if (!own || is_untyped<node>(own)) return true;
		if (bad_width(own, l.get())) return false;
		// the written width of the amount is a width of the term too
		if (auto w = off_width<node>(own); w && off_arith_type<node>(own)
			&& *w > pack_type_max_width<node>(own))
		{
			fail("`" + off_str<node>(l.get()) + "` has width "
				+ std::to_string(*w) + ", over the widest bitvector type (width "
				+ std::to_string(pack_type_max_width<node>(own)) + ")");
			return false;
		}
		if (reads_signed(own)) {
			fail(signed_amount_message<node>(bfn));
			return false;
		}
		if (!off_arith_type<node>(own)) {
			fail("Incompatible type information in " + off_str<node>(l.get())
				+ ": a shift amount is a bitvector, found "
				+ ba_types<node>::name_or_invalid(own));
			return false;
		}
		if (type_needs_param<node>(own) || !l.is(tau::ba_constant)
			|| l.data() != 0) return true;
		auto saved_hooks = tau::use_hooks;
		tau::use_hooks = true;
		auto parsed = tau::get_ba_constant_from_source(
			l.first_tree().get_string_id(), own);
		tau::use_hooks = saved_hooks;
		if (parsed.has_value() && parsed.value()) return true;
		note_pending_failure(std::move(parsed));
		fail("Unable to parse " + off_str<node>(l.get())
			+ " as a constant of type " + off_type_name<node>(own));
		return false;
	}

	/// Whether the constant @p c is a written nonzero number.
	bool nonzero_constant(tref bfn) {
		const auto& b = tau::get(bfn);
		if (!b.is(tau::bf) || b.children_size() != 1) return false;
		const auto& l = b.first_tree();
		if (!l.is(tau::ba_constant)) return false;
		auto v = literal_amount(bfn);
		return v && *v != 0;
	}

	/// Whether the term @p bfn is a written 0, or a written cast of a
	/// constant whose value at the cast's width is 0 (`(bv[3]) 0:bv[2]`,
	/// `(bv[2]) {4}:bv[3]`).
	bool zero_constant(tref bfn) {
		const auto& b = tau::get(bfn);
		if (!b.is(tau::bf) || b.children_size() != 1) return false;
		const auto& l = b.first_tree();
		if (l.is(tau::bf_f)) return true;
		if (l.is(tau::bf_cast) && l.children_size() == 1) {
			tref operand = l.first();
			if (zero_constant(operand)) return true;
			const auto& o = tau::get(operand);
			if (!o.is(tau::bf) || o.children_size() != 1
				|| !(o.first_tree().is(tau::ba_constant)
					|| o.first_tree().is(tau::bf_t))) return false;
			auto v = literal_amount(operand);
			auto w = off_width<node>(l.get_ba_type());
			if (!v || !w || *v == std::numeric_limits<size_t>::max())
				return false;
			if (*w >= static_cast<size_t>(
					std::numeric_limits<size_t>::digits))
				return *v == 0;
			return (*v & ((size_t{ 1 } << *w) - 1)) == 0;
		}
		if (!l.is(tau::ba_constant)) return false;
		auto v = literal_amount(bfn);
		return v && *v == 0;
	}

	item& itm(int i) { return items[static_cast<size_t>(i)]; }

	/// An annotation with a width its type cannot have is an error.
	bool bad_width(size_t t, tref where) {
		if (!off_bad_width<node>(t)) return false;
		fail("`" + off_str<node>(where) + "` is written with the type "
			+ ba_types<node>::name_or_invalid(t) + ", whose width is not "
			"a width the type can have");
		return true;
	}

	int add_item(item it) {
		poll_limits();
		items.push_back(std::move(it));
		return (int)items.size() - 1;
	}

	/// A term whose operands are being read: its item, the segments of
	/// its operands and how many of them are read.
	struct read_frame {
		item it;
		size_t a = 0, b = 0;
		size_t next = 0;
		/// a call: the parameter types, its arguments read, and whether
		/// the operand being read is its fallback
		const std::vector<size_t>* ps = nullptr;
		size_t nargs = 0;
		bool in_fallback = false;
		bool fallback_done = false;
	};
	/// The terms of the current read whose operands are being read,
	/// innermost last.
	std::vector<read_frame> frames;
	/// What read_one returns for a term whose operands are still to read.
	static constexpr int pending = -2;

	int push_frame(item it, size_t a = 0, size_t b = 0,
		const std::vector<size_t>* ps = nullptr)
	{
		read_frame f;
		f.it = std::move(it), f.a = a, f.b = b, f.ps = ps;
		frames.push_back(std::move(f));
		return pending;
	}

	/// Reads the term @p bfn (a `bf` node) into items, in segment @p s.
	/// A term is read with a stack of its own, not the call stack: a term
	/// is as deep as the input writes it (a sum of 2000 operands, left
	/// nested, is 2000 levels deep). Each item is added after the items of
	/// its operands, which are read left to right.
	int read(tref bfn, size_t s) {
		frames.clear();
		// on an error the binders of the quantifiers being read are
		// popped, as when their bodies are read
		const size_t stack_depth = bound_stack.size();
		const size_t segs_depth = bound_segs.size();
		auto abort = [&] {
			frames.clear();
			while (bound_stack.size() > stack_depth)
				bound_stack.pop_back();
			while (bound_segs.size() > segs_depth) bound_segs.pop_back();
			return -1;
		};
		int r = read_one(bfn, s);
		while (!frames.empty()) {
			if (err) return abort();
			if (r != pending) read_took(frames.back(), r);
			auto nx = read_next(frames.back());
			if (err) return abort();
			if (nx) { r = read_one(nx->first, nx->second); continue; }
			read_frame done = std::move(frames.back());
			frames.pop_back();
			r = read_finish(done);
		}
		return err ? -1 : r;
	}

	/// The operand of @p f to read next and its segment; nullopt when every
	/// operand is read (or on an error, with err set).
	std::optional<std::pair<tref, size_t>> read_next(read_frame& f) {
		const auto& in = tau::get(f.it.inner);
		const size_t s = f.it.seg;
		switch (f.it.nt) {
		case tau::bf_and: case tau::bf_or: case tau::bf_xor:
		case tau::bf_nand: case tau::bf_nor: case tau::bf_xnor:
		case tau::bf_neg: case tau::bf_float_op:
			if (f.next < in.children_size())
				return std::pair{ in.child(f.next++), s };
			return std::nullopt;
		case tau::bf_add: case tau::bf_mul: case tau::bf_min:
		case tau::bf_max: case tau::bf_sub:
			if (f.next == 0) return ++f.next, std::pair{ in.child(0), f.a };
			if (f.next == 1) return ++f.next, std::pair{ in.child(1), f.b };
			return std::nullopt;
		case tau::bf_div: case tau::bf_mod: {
			// `/` has the width of the dividend, `%` of the divisor
			const bool div = f.it.nt == tau::bf_div;
			if (signed_term) { // each operand has a type of its own
				if (f.next == 0)
					return ++f.next, std::pair{ in.child(0), f.a };
				if (f.next == 1)
					return ++f.next, std::pair{ in.child(1), f.b };
				return std::nullopt;
			}
			if (f.next == 0)
				return ++f.next, std::pair{ in.child(0), div ? s : f.a };
			if (f.next == 1)
				return ++f.next, std::pair{ in.child(1), div ? f.a : s };
			return std::nullopt;
		}
		case tau::bf_shr: case tau::bf_shl:
			if (f.next == 0) return ++f.next, std::pair{ in.child(0), f.a };
			return std::nullopt;
		case tau::bf_ref: {
			tref ref = in.first();
			if (tref args = tt(ref) | tau::ref_args | tt::ref;
				args && f.nargs < tau::get(args).children_size())
			{
				const size_t i = f.nargs++;
				tref a = tau::get(args).child(i);
				const auto& at = tau::get(a);
				if (!at.is(tau::ref_arg) || at.children_size() != 1) {
					fail("unexpected argument "
						+ off_str<node>(a) + " under overflow off");
					return std::nullopt;
				}
				// a function and its arguments have the type of its value.
				// The reserved calls of an operator pair its argument with
				// its domain and its value with its range, and in the
				// definition of a term both with its blocks: of one type
				// each, which an argument without a type takes
				if (second_order::is_application<node>(ref)
					|| second_order::is_operator_call<node>(ref))
					return std::pair{ at.first(), s };
				size_t as = new_seg();
				if (f.ps && i < f.ps->size() && (*f.ps)[i]
					&& !is_untyped<node>((*f.ps)[i]))
				{
					param_of[as] = { (*f.ps)[i], f.it.sig, i, a };
					set_type(as, (*f.ps)[i], a);
				}
				return std::pair{ at.first(), as };
			}
			if (f.fallback_done) return std::nullopt;
			f.fallback_done = true;
			if (tref fb = tt(ref) | tau::fp_fallback | tt::first | tt::ref;
				fb && tau::get(fb).is(tau::bf))
			{
				if (tau::get(fb).find_top([](tref x) {
					return tau::get(x).is(tau::bf_div)
						|| tau::get(x).is(tau::bf_mod); }))
				{
					fail("a fallback that divides is not supported "
						"under overflow off yet: "
						+ off_str<node>(fb));
					return std::nullopt;
				}
				f.in_fallback = true;
				return std::pair{ fb, s };
			}
			return std::nullopt;
		}
		case tau::bf_fall: case tau::bf_fex:
			if (f.next == 0)
				return ++f.next, std::pair{
					in.child(in.children_size() - 1), s };
			return std::nullopt;
		}
		return std::nullopt;
	}

	/// The operand of @p f just read is the item @p r.
	void read_took(read_frame& f, int r) {
		if (f.it.nt == tau::bf_ref) {
			if (f.in_fallback) f.it.fallback = r;
			else f.it.args.push_back(r);
		} else f.it.ch.push_back(r);
	}

	/// Adds the item of @p f, whose operands are read, with its width
	/// constraint.
	int read_finish(read_frame& f) {
		item& it = f.it;
		const size_t s = it.seg, nt = it.nt;
		const auto& in = tau::get(it.inner);
		switch (nt) {
		case tau::bf_add: case tau::bf_mul: case tau::bf_min:
		case tau::bf_max: case tau::bf_sub: {
			int self = add_item(std::move(it));
			add_con({ nt == tau::bf_add ? c_add : nt == tau::bf_sub ? c_sub
				: nt == tau::bf_mul ? c_mul : c_max,
				s, f.a, f.b, 0, self });
			return self;
		}
		case tau::bf_div: case tau::bf_mod: {
			it.divisor = 1;
			int self = add_item(std::move(it));
			if (signed_term) add_con({ nt == tau::bf_div ? c_div : c_mod,
				s, f.a, f.b, 0, self });
			else add_con({ c_same_family, s, f.a, f.a, 0, self });
			return self;
		}
		case tau::bf_shr: case tau::bf_shl: {
			const size_t a = f.a;
			tref bfn = it.bf;
			auto k = literal_amount(in.child(1));
			if (k && !amount_well_typed(in.child(1))) return -1;
			if (!k) {
				fail("`" + off_str<node>(bfn) + "` shifts by `"
					+ off_str<node>(in.child(1)) + "`: under overflow off "
					"only a constant amount is supported for now. Write "
					"the amount as one number, as in `x << {2}`");
				return -1;
			}
			item am;
			am.kind = i_amount, am.bf = in.child(1);
			am.inner = tau::get(in.child(1)).first();
			am.nt = tau::get(in.child(1)).first_tree().get_type();
			// a shift at the top of a sum of the atom typed again by the
			// digit argument (shift_digits) moves by its new amount
			if (nt == tau::bf_shl && !moved_amounts.empty())
				if (auto level = literal_level(in.child(1)); level)
					if (auto m = moved_amounts.find(*level);
						m != moved_amounts.end())
						k = m->second;
			am.seg = a, am.amount = *k;
			it.ch.push_back(add_item(std::move(am)));
			it.amount = *k;
			int self = add_item(std::move(it));
			// `<<` widens by the amount, `>>` keeps the operand's width;
			// both need a family with arithmetic
			if (nt == tau::bf_shl)
				add_con({ c_shl, s, a, a, *k, self });
			else add_con({ c_same_family, s, s, s, 0, self });
			return self;
		}
		case tau::bf_fall: case tau::bf_fex:
			bound_segs.pop_back();
			bound_stack.pop_back();
			return add_item(std::move(it));
		default:
			return add_item(std::move(it));
		}
	}

	/// The types of the variables below the operator @p typed, which is not read
	/// again: the rest of the term, and the other atoms, read them as well
	/// (write_back). A name that a term quantifier below it binds is left out.
	void know_variables_of(tref typed) {
		const auto& t = tau::get(typed);
		subtree_set<node> bound;
		for (tref q : t.select_all(is<node>({ tau::bf_fall, tau::bf_fex })))
			bound.insert(key_of(tau::get(q).first()));
		for (tref v : t.select_top(is<node, tau::variable>)) {
			const size_t own = get_effective_ba_type<node>(v);
			const tref k = key_of(v);
			if (!own || is_untyped<node>(own) || bound.contains(k)) continue;
			size_t s = bound_seg(k);
			if (s == npos) {
				auto [it, added] = var_seg.try_emplace(k, 0);
				if (added) {
					var_keys.emplace_back(k, it->second = new_seg());
					set_type(it->second, resolver.type_id_of(k), v);
				}
				s = it->second;
			}
			segs[find(s)].nonzero_leaf = true;
			set_type(s, own, v);
		}
	}

	/// Reads the term @p bfn alone: its item, or pending when it has
	/// operands to read (a frame of read), or -1 on an error.
	int read_one(tref bfn, size_t s) {
		poll_limits();
		if (err) return -1;
		const auto& b = tau::get(bfn);
		if (!b.is(tau::bf) || b.children_size() != 1) {
			fail("unexpected term " + off_str<node>(bfn)
				+ " under overflow off");
			return -1;
		}
		tref inner = b.first();
		const auto& in = tau::get(inner);
		const size_t nt = in.get_type();
		item it;
		it.bf = bfn, it.inner = inner, it.nt = nt, it.seg = s;
		auto is_arith = off_detail::is_arith_nt(nt, tau::bf_add,
			tau::bf_sub, tau::bf_mul, tau::bf_div, tau::bf_mod,
			tau::bf_shl, tau::bf_shr, tau::bf_min, tau::bf_max);
		// an operator typed by an earlier inference keeps its type: it
		// was typed by the rule of the mode it was written in
		if ((is_arith || nt == tau::bf_and || nt == tau::bf_or
			|| nt == tau::bf_xor || nt == tau::bf_neg
			|| nt == tau::bf_nand || nt == tau::bf_nor
			|| nt == tau::bf_xnor || nt == tau::bf_fall
			|| nt == tau::bf_float_op || nt == tau::bf_fex) && in.get_ba_type() != 0)
		{
			it.kind = i_typed;
			set_type(s, in.get_ba_type(), bfn);
			segs[find(s)].nonzero_leaf = true;
			know_variables_of(inner);
			if (err) return -1;
			return add_item(std::move(it));
		}
		switch (nt) {
		case tau::variable: {
			it.kind = i_var;
			tref k = key_of(inner);
			size_t own = get_effective_ba_type<node>(inner);
			if (bad_width(own, inner)) return -1;
			// A missing width leaves the family in force. The segment
			// unifies it with the other readings of the variable.
			segs[find(s)].nonzero_leaf = true;
			if (!segs[find(s)].culprit) segs[find(s)].culprit = inner;
			// a variable bound by a term quantifier of this term is its
			// own variable: it shares no group with a free one of the
			// same name, and the scopes of the walk do not know it
			if (size_t bs = bound_seg(k); bs != npos) {
				merge(bs, s, inner);
				if (own) set_type(s, own, inner);
				return add_item(std::move(it));
			}
			if (auto f = var_seg.find(k); f != var_seg.end())
				merge(f->second, s, inner);
			else {
				var_seg.emplace(k, s);
				var_keys.emplace_back(k, s);
				size_t known = resolver.type_id_of(k);
				if (known && !is_untyped<node>(known))
					set_type(s, known, inner);
			}
			if (own) set_type(s, own, inner);
			return add_item(std::move(it));
		}
		case tau::ba_constant: {
			it.kind = i_const;
			size_t own = get_effective_ba_type<node>(inner);
			if (bad_width(own, inner)) return -1;
			// a written constant is a value of its written type, whatever
			// its position does with it (a width-0 position builds no
			// constant, so this is checked here)
			if (own && !type_needs_param<node>(own) && in.data() == 0) {
				auto saved_hooks = tau::use_hooks;
				tau::use_hooks = true;
				auto parsed = tau::get_ba_constant_from_source(
					in.first_tree().get_string_id(), own);
				tau::use_hooks = saved_hooks;
				if (!parsed.has_value() || !parsed.value()) {
					note_pending_failure(std::move(parsed));
					fail("Unable to parse " + off_str<node>(inner)
						+ " as a constant of type " + off_type_name<node>(own));
					return -1;
				}
			}
			segs[find(s)].nonzero_leaf = true;
			set_type(s, own, inner);
			if ((!own || type_needs_param<node>(own))
				&& !segs[find(s)].culprit) segs[find(s)].culprit = inner;
			return add_item(std::move(it));
		}
		case tau::bf_t: case tau::bf_f: {
			it.kind = nt == tau::bf_t ? i_top : i_bottom;
			size_t own = get_effective_ba_type<node>(inner);
			if (bad_width(own, inner)) return -1;
			set_type(s, own, inner);
			if (own && !type_needs_param<node>(own)) {
				segs[find(s)].nonzero_leaf = true;
			} else if (nt == tau::bf_t) {
				segs[find(s)].nonzero_leaf = true;
				if (!segs[find(s)].culprit) segs[find(s)].culprit = inner;
			}
			return add_item(std::move(it));
		}
		case tau::bf_and: case tau::bf_or: case tau::bf_xor:
		case tau::bf_nand: case tau::bf_nor: case tau::bf_xnor:
		case tau::bf_neg: case tau::bf_float_op: {
			// (an operation on floating-point values is typed as a Boolean
			// one: its operands and its result have one type)
			it.kind = i_bool;
			// a complement is all ones: its value depends on its width,
			// so it is not the zero of width 0
			if (nt == tau::bf_nand || nt == tau::bf_nor
				|| nt == tau::bf_xnor || nt == tau::bf_neg
				|| nt == tau::bf_float_op)
			{
				segs[find(s)].nonzero_leaf = true;
				if (!segs[find(s)].culprit) segs[find(s)].culprit = bfn;
			}
			return push_frame(std::move(it));
		}
		case tau::bf_add: case tau::bf_mul: case tau::bf_min:
		case tau::bf_max: case tau::bf_sub: {
			it.kind = i_arith;
			size_t a = new_seg(), bb = new_seg();
			return push_frame(std::move(it), a, bb);
		}
		case tau::bf_div: case tau::bf_mod: {
			it.kind = i_arith;
			// the segment of the operand that is not the result's; in a
			// signed term neither is
			size_t other = new_seg();
			if (signed_term) {
				size_t second = new_seg();
				return push_frame(std::move(it), other, second);
			}
			return push_frame(std::move(it), other);
		}
		case tau::bf_shr: case tau::bf_shl: {
			// decided 2 December: a shift only by a constant for now
			it.kind = i_arith;
			size_t a = nt == tau::bf_shl ? new_seg() : s;
			return push_frame(std::move(it), a);
		}
		case tau::bf_cast: {
			it.kind = i_cast;
			size_t ct = in.get_ba_type();
			if (bad_width(ct, bfn)) return -1;
			tref operand = in.first();
			// the binders around the cast, as they are here: a retry
			// after the binder has closed must not read the free variable
			it.bstack = bound_stack;
			it.bsegs = bound_snapshot();
			off_typer sub(resolver, fsyms, st);
			setup_cast_typer(sub, it);
			// the operand is a term of the cast's family: a family with
			// arithmetic is what makes an operand of nothing but `0` the
			// zero of width 0 (`(bv[8]) 0` is 8 bits wide). The cast's
			// width is not the operand's: `(bv[16]) x:bv[8]`.
			auto [typed, ok] = sub.type_term(operand,
				sub.operand_family(operand, ct));
			if (sub.err) { fail(*sub.err); return -1; }
			const bool bare = !ct || type_needs_param<node>(ct);
			if (!ok) {
				// the operand's width is not known yet: when the cast
				// names its width, the operand is typed again once the
				// rest of the term has typed its variables
				it.operand = nullptr;
				it.cast_type = ct;
				// a cast of a written width is that wide, never the
				// zero; a bare one is as wide as its operand
				if (bare) ++segs[find(s)].deferred;
				else segs[find(s)].nonzero_leaf = true;
				if (!segs[find(s)].culprit)
					segs[find(s)].culprit = sub.culprit_or(operand);
				if (!bare) set_type(s, ct, bfn);
				int self = add_item(std::move(it));
				deferred_casts.push_back(self);
				itm(self).learned_at = st.learned;
				itm(self).bound_types_at = sub.outer_bound_types;
				return self;
			}
			take_bound_types(sub, it);
			if (err) return -1;
			it.operand_guards = std::move(sub.guards_out);
			// a constant 0 divisor inside the cast makes the term
			// valueless, cast or not
			if (sub.zero_divisor) zero_divisor = true;
			if (sub.partial_cast) partial_cast = true;
			size_t ot = tau::get(typed).get_ba_type();
			it.operand = typed, it.operand_type = ot;
			// `(bv) a` of an `a` of width 0 (`(bv) 0`) is of width 0
			// too: the zero of whatever it meets, as `a` is
			if (bare && sub.operand_zero) {
				it.cast_type = ct;
				it.operand_type = 0;
				if (ct) set_type(s, ct, bfn);
				return add_item(std::move(it));
			}
			// a bare family cast takes the width of its operand
			if (bare) ct = bare_cast_type(ct, ot);
			if (ct && ot && !sub.operand_zero) {
				// bv[n] and int[n] are types of one algebra
				const auto cf = pack_owner_index<node>(ct);
				if (!cf || cf != pack_owner_index<node>(ot)) {
					fail("Incompatible type information in "
						+ off_str<node>(operand) + ", expected "
						+ ba_types<node>::name_or_invalid(ct)
						+ ", found "
						+ ba_types<node>::name_or_invalid(ot));
					return -1;
				}
			}
			it.cast_type = ct;
			it.operand_type = sub.operand_zero ? 0 : ot;
			set_type(s, ct, bfn);
			segs[find(s)].nonzero_leaf = true;
			return add_item(std::move(it));
		}
		case tau::bf_ref: {
			it.kind = i_call;
			tref ref = in.first();
			const auto& r = tau::get(ref);
			it.sig = get_function_signature<node>(ref);
			segs[find(s)].nonzero_leaf = true;
			// an offset-free call of an indexed function recurrence is
			// the call of its fixed point (is_functional_ref)
			off_signature lookup = it.sig;
			auto typed_sym = [&](const off_signature& sg) {
				auto f = fsyms.find(sg);
				return f != fsyms.end() && f->second
					&& !is_untyped<node>(f->second);
			};
			if (std::get<1>(lookup) == 0 && !typed_sym(lookup))
				for (const auto& [fs, fty] : fsyms)
					if (std::get<0>(fs) == std::get<0>(lookup)
						&& std::get<2>(fs) == std::get<2>(lookup)
						&& std::get<1>(fs) > 0 && fty
						&& !is_untyped<node>(fty))
					{
						lookup = fs;
						break;
					}
			if (auto f = fsyms.find(lookup); f != fsyms.end()
				&& f->second && !is_untyped<node>(f->second))
			{
				it.sig_known = true;
				set_type(s, f->second, bfn);
			} else if (size_t own = in.get_ba_type(); own
				&& !is_untyped<node>(own))
				set_type(s, own, bfn);
			else if (!segs[find(s)].culprit) segs[find(s)].culprit = bfn;
			const std::vector<size_t>* ps = nullptr;
			if (auto p = st.params.find(lookup); p != st.params.end())
				ps = &p->second;
			(void)r;
			// the arguments, then the fallback (read_next)
			return push_frame(std::move(it), 0, 0, ps);
		}
		case tau::bf_fall: case tau::bf_fex: {
			it.kind = i_quant;
			subtree_set<node> bound;
			subtree_map<node, size_t> bound_map;
			const size_t n_ch = in.children_size();
			for (size_t i = 0; i + 1 < n_ch; ++i)
				for (tref v : tau::get(in.child(i)).select_all_until(
						is<node, tau::variable>, is<node, tau::offset>))
				{
					it.bound.push_back(v);
					bound.insert(key_of(v));
					// a term quantifier ranges over the type of its body
					tref k = key_of(v);
					size_t own = get_effective_ba_type<node>(v);
					if (bad_width(own, v)) return -1;
					bound_map[k] = s;
					set_type(s, own, v);
				}
			// popped when the body is read (read_finish)
			bound_stack.push_back(std::move(bound));
			bound_segs.push_back(std::move(bound_map));
			return push_frame(std::move(it));
		}
		default:
			fail("`" + off_str<node>(bfn) + "` is not supported under "
				"overflow off");
			return -1;
		}
	}

	/// The type of a cast to the bare family @p ct of an operand of type
	/// @p ot: as wide as the operand, whose bits it keeps.
	size_t bare_cast_type(size_t ct, size_t ot) {
		if (!ct || !ot) return ot;
		if (const auto w = off_width<node>(ot); w
			&& pack_owner_index<node>(ct) == pack_owner_index<node>(ot))
				return pack_type_with_width<node>(ct,
					static_cast<unsigned short>(*w)).value_or(ct);
		auto u = unify<node>(ct, ot);
		if (u.has_value()) return u.value();
		note_pending_failure(std::move(u));
		return ct;
	}

	/// A call argument's segment and the parameter it must match.
	struct param_req { size_t type; off_signature sig; size_t index; tref arg; };
	std::map<size_t, param_req> param_of;

	bool pending_cast = false;
	/// Casts whose operand could not be typed when it was read.
	std::vector<int> deferred_casts;

	/// The groups of the variables the term quantifiers around bind, by
	/// key, innermost binding winning.
	subtree_map<node, size_t> bound_snapshot() {
		subtree_map<node, size_t> m;
		// the binders outside this typer (it types a cast operand), met
		// here already, then its own
		for (const auto& [k, g] : outer_bound) m.insert_or_assign(k, g);
		for (const auto& level : bound_segs)
			for (const auto& [k, g] : level) m.insert_or_assign(k, g);
		return m;
	}

	/// A typer for the operand of the cast item @p it: the binders around
	/// the cast where it stands, each with the type its group has now.
	void setup_cast_typer(off_typer& sub, const item& it) {
		sub.bound_stack = it.bstack;
		// a cast inside a cast operand: the types this typer was given
		// for the binders outside it pass on, through every level
		for (const auto& [k, t] : outer_bound_types)
			sub.outer_bound_types.insert_or_assign(k, t);
		// a binder nearer the cast hides an outer one of the same name,
		// typed or not
		for (const auto& [k, g] : it.bsegs)
			if (size_t t = segs[find(g)].type; t
				&& !type_needs_param<node>(t))
				sub.outer_bound_types.insert_or_assign(k, t);
			else sub.outer_bound_types.erase(k);
	}

	/// The types the typer @p sub of the operand of the cast item @p it
	/// gave the binders around the cast reach their groups here: a variable
	/// has one type in and out of a cast, and a term binder without a type
	/// ranges over the type of its body, so
	/// `fex x ((bv[8]) (x & {1}:bv[4]))` is a type error, as with
	/// `fex x:bv[4]`.
	void take_bound_types(off_typer& sub, const item& it) {
		for (const auto& [k, g] : sub.outer_bound) {
			auto f = it.bsegs.find(k);
			if (f == it.bsegs.end()) continue;
			const auto& sg = sub.segs[sub.find(g)];
			if (!sg.type || sg.zero || type_needs_param<node>(sg.type))
				continue;
			set_type(f->second, sg.type, k);
		}
	}

	/// Types again the operands of the deferred casts, now that the
	/// variables of the term are known to the resolver. An operand whose
	/// typer would know nothing new (no type learned in the resolver, the
	/// same types of the binders around it) fails as it did, and is not
	/// typed again: k nested casts around a variable typed later would
	/// else be typed 2^k times, each level retrying the level within.
	void retype_deferred_casts() {
		for (int i : deferred_casts) {
			poll_limits();
			if (err) return;
			item& it = itm(i);
			tref operand = tau::get(it.inner).first();
			off_typer sub(resolver, fsyms, st);
			setup_cast_typer(sub, it);
			if (st.learned == it.learned_at
				&& sub.outer_bound_types == it.bound_types_at)
			{
				pending_cast = true;
				continue;
			}
			size_t ct = it.cast_type;
			auto [typed, ok] = sub.type_term(operand,
				sub.operand_family(operand, ct));
			if (sub.err) { fail(*sub.err); return; }
			if (!ok) { pending_cast = true; continue; }
			take_bound_types(sub, it);
			if (err) return;
			it.operand_guards = std::move(sub.guards_out);
			// a constant 0 divisor inside the cast makes the term
			// valueless, cast or not
			if (sub.zero_divisor) zero_divisor = true;
			if (sub.partial_cast) partial_cast = true;
			size_t ot = tau::get(typed).get_ba_type();
			if (!ct || type_needs_param<node>(ct)) {
				// the bare cast is no longer open: of width 0 with its
				// operand (`(bv) (0 / y)`), else as wide as it
				--segs[find(it.seg)].deferred;
				if (sub.operand_zero) {
					if (ct) set_type(it.seg, ct, it.bf);
				} else {
					segs[find(it.seg)].nonzero_leaf = true;
					ct = bare_cast_type(ct, ot);
					set_type(it.seg, ct, it.bf);
				}
			}
			it.operand = typed;
			it.cast_type = ct;
			it.operand_type = sub.operand_zero ? 0 : ot;
		}
		deferred_casts.clear();
	}

	tref culprit_or(tref fallback) {
		for (size_t s = 0; s < segs.size(); ++s)
			if (find(s) == s && !resolved(s) && segs[s].culprit)
				return segs[s].culprit;
		return fallback;
	}

	// ---- solving ----------------------------------------------------

	bool resolved(size_t s) {
		s = find(s);
		if (segs[s].zero) return true;
		size_t t = segs[s].type;
		if (!t) return false;
		if (type_needs_param<node>(t)) return false;
		return true;
	}

	/// The width of a resolved segment: 0 for zero, nullopt when its type
	/// has no width.
	std::optional<size_t> width(size_t s) {
		s = find(s);
		if (segs[s].type && !type_needs_param<node>(segs[s].type))
			return off_width<node>(segs[s].type);
		if (segs[s].zero) return 0;
		return std::nullopt;
	}

	/// Whether a type of the family of @p like has the width @p w, which the
	/// term @p where needs; else that is the error of @p where. Asked before
	/// a width becomes the narrower number a type is named by.
	bool width_exists(size_t like, size_t w, tref where) {
		const size_t cap = pack_type_max_width<node>(like);
		if (w <= cap) return true;
		fail("`" + off_str<node>(where) + "` needs width "
			+ std::to_string(w) + ", over the widest bitvector type (width "
			+ std::to_string(cap) + ")");
		return false;
	}

	/// Sets segment @p s to width @p w of the family @p fam; a conflict
	/// with a width it already has is the error of @p c.
	bool set_width(size_t s, size_t w, size_t fam, const con& c) {
		s = find(s);
		// Backward inference can require a zero-width operand even
		// though a variable in that segment needs at least one bit.
		if (w == 0 && segs[s].nonzero_leaf && s != find(c.r)
			&& (!segs[s].type || type_needs_param<node>(segs[s].type))) {
			const auto& term = itm(c.item);
			const auto& operand = itm(term.ch[s == find(c.a) ? 0 : 1]);
			fail("no positive width fits `" + off_str<node>(operand.bf)
				+ "` in `" + off_str<node>(term.bf)
				+ "`. The operation requires width 0");
			return false;
		}
		if (w == 0) {
			// the zero fits any width
			if (!segs[s].type || type_needs_param<node>(segs[s].type)) {
				if (!segs[s].nonzero_leaf && !segs[s].zero
					&& !segs[s].deferred)
					return segs[s].zero = true, true;
			}
			return false;
		}
		if (!width_exists(fam, w, itm(c.item).bf)) return false;
		auto t = pack_type_with_width<node>(fam,
			static_cast<unsigned short>(w));
		if (!t) return false;
		if (auto cw = width(s); cw && segs[s].type) {
			if (*cw == w) return false;
			width_conflict(s, w, *cw, c);
			return false;
		}
		set_type(s, *t, itm(c.item).bf);
		return true;
	}

	/// The segment of the top of the scope: an atom's sides.
	size_t top_seg = 0;
	/// The atom being typed, for the message of a width conflict.
	tref atom = nullptr;

	/// The term computing the segment @p s of the constraint @p c has the
	/// type @p computed, and the segment the type @p have, one of them
	/// signed: said with the casts that make the sides agree.
	void type_conflict(size_t s, size_t computed, size_t have, const con& c) {
		tref term = itm(c.item).bf;
		const std::string t = off_str<node>(term);
		const auto wc = off_width<node>(computed), wh = off_width<node>(have);
		if (!atom || tau::get(atom).children_size() != 2 || !wc || !wh
			|| find(s) != find(top_seg)
			|| (tau::get(atom).child(0) != term
				&& tau::get(atom).child(1) != term))
		{
			fail("`" + t + "` has type " + named(computed)
				+ ", but its position needs type " + named(have)
				+ ": a type changes only at a cast you write");
			return;
		}
		const bool left = tau::get(atom).child(0) == term;
		const size_t lt = left ? computed : have;
		const size_t rt = left ? have : computed;
		const std::string l = off_str<node>(tau::get(atom).child(0));
		const std::string r = off_str<node>(tau::get(atom).child(1));
		const std::string op = atom_op_str();
		// the signed type that holds the numbers of both sides, and the
		// narrower of the two types
		auto as_signed = [&](size_t ty) {
			return *off_width<node>(ty) + (reads_signed(ty) ? 0 : 1); };
		const auto both = pack_type_of_reading<node>(computed, true,
			static_cast<unsigned short>(std::min<size_t>(0xffff,
				std::max(as_signed(lt), as_signed(rt)))));
		const size_t low = *off_width<node>(lt) <= *off_width<node>(rt)
			? lt : rt;
		auto at = [&](const std::string& x, size_t ty, size_t to) {
			return ty == to ? x : "(" + named(to) + ") (" + x + ")"; };
		std::string msg = "the sides of `" + off_str<node>(atom)
			+ "` have types " + named(lt) + " and " + named(rt) + ".\n  Write `"
			+ at(l, lt, low) + " " + op + " " + at(r, rt, low)
			+ "` to compare modulo 2^" + std::to_string(*off_width<node>(low));
		if (both) msg += ", or `" + at(l, lt, *both) + " " + op + " "
			+ at(r, rt, *both) + "` to compare exactly";
		fail(msg + ".");
	}

	void width_conflict(size_t s, size_t computed, size_t have, const con& c) {
		const std::string t = off_str<node>(itm(c.item).bf);
		bool at_side = false;
		if (atom) for (tref side : tau::get(atom).children())
			if (side == itm(c.item).bf) at_side = true;
		if (atom && at_side && find(s) == find(top_seg)) {
			// order the widths as the sides are written
			std::vector<std::string> ws;
			for (tref side : tau::get(atom).children()) {
				bool is_this = side == itm(c.item).bf;
				ws.push_back(std::to_string(is_this ? computed : have));
			}
			std::string list;
			for (size_t i = 0; i < ws.size(); ++i)
				list += (i == 0 ? "" : i + 1 == ws.size() ? " and " : ", ")
					+ ws[i];
			std::string msg = "the sides of `" + off_str<node>(atom)
				+ "` have widths " + list + ".";
			if (tau::get(atom).children_size() == 2) {
				const std::string l = off_str<node>(
					tau::get(atom).child(0));
				const std::string r = off_str<node>(
					tau::get(atom).child(1));
				const std::string op = atom_op_str();
				const bool left = tau::get(atom).child(0)
					== itm(c.item).bf;
				const size_t lw = left ? computed : have;
				const size_t rw = left ? have : computed;
				const size_t lo = std::min(lw, rw), hi = std::max(lw, rw);
				// the family of the sides, `bv` or `int`
				std::string family = named(family_of(segs[find(s)].type));
				if (family.empty()) family = "bv";
				auto narrow = [&](const std::string& x, size_t w) {
					return "(" + family + "[" + std::to_string(lo) + "]) ("
						+ x + ")" + (w == lo ? "" : "");
				};
				// a cast binds tighter than any operator: a side that
				// is not a single operand is widened in parentheses,
				// or only its first operand would be
				auto wide = [&](const std::string& x, tref side) {
					const auto& sb = tau::get(side);
					const bool single = sb.is(tau::bf)
						&& sb.children_size() == 1
						&& (sb.first_tree().is(tau::variable)
							|| sb.first_tree().is(tau::ba_constant)
							|| sb.first_tree().is(tau::bf_t)
							|| sb.first_tree().is(tau::bf_f)
							|| sb.first_tree().is(tau::bf_ref)
							|| sb.first_tree().is(tau::bf_cast));
					return "(" + family + "[" + std::to_string(hi) + "]) "
						+ (single ? x : "(" + x + ")");
				};
				const std::string mod = lw > rw
					? narrow(l, lw) + " " + op + " " + r
					: l + " " + op + " " + narrow(r, rw);
				const std::string exact = lw > rw
					? l + " " + op + " " + wide(r, tau::get(atom).child(1))
					: wide(l, tau::get(atom).child(0)) + " " + op + " " + r;
				msg += "\n  Write `" + mod + "` to compare modulo 2^"
					+ std::to_string(lo) + ", or `" + exact
					+ "` to compare exactly.";
			}
			fail(msg);
			return;
		}
		for (auto& [ps, req] : param_of)
			if (find(ps) == find(s)) {
				fail("the argument `" + off_str<node>(
					tau::get(req.arg).first()) + "` has width "
					+ std::to_string(computed) + ", but the parameter of "
					+ sym_name(req.sig) + " has width "
					+ std::to_string(have) + ": cast the argument");
				return;
			}
		fail("`" + t + "` has width " + std::to_string(computed)
			+ ", but its position needs width " + std::to_string(have)
			+ ": a width changes only at a cast you write");
	}

	std::string atom_op_str() {
		switch (tau::get(atom).get_type()) {
		case tau::bf_eq: return "=";
		case tau::bf_neq: return "!=";
		case tau::bf_lt: return "<";
		case tau::bf_nlt: return "!<";
		case tau::bf_lteq: return "<=";
		case tau::bf_nlteq: return "!<=";
		case tau::bf_gt: return ">";
		case tau::bf_ngt: return "!>";
		case tau::bf_gteq: return ">=";
		case tau::bf_ngteq: return "!>=";
		default: return "?";
		}
	}

	/// Propagates the constraints to a fixed point; then, while several
	/// free groups are left without a width, takes the widths that the
	/// bounds of width_bounds leave one value (`x * y = {1}:bv[2]`: W(x) =
	/// W(y) = 1); when one free group is left, searches its width
	/// (`(x*x)*x = {27}:bv[6]`: 3 W(x) = 6). Several allowed widths, or
	/// none, stay undetermined: an error later.
	void solve() {
		propagate();
		if (err || searching) return;
		// the bounds of every root's width, narrowed across the rounds
		std::vector<size_t> lo, hi;
		for (;;) {
			std::vector<size_t> free;
			for (size_t g = 0; g < segs.size(); ++g)
				if (find(g) == g && !resolved(g) && segs[g].type
					&& off_arith_type<node>(segs[g].type)
					&& segs[g].nonzero_leaf && !produced(g))
					free.push_back(g);
			if (free.size() == 1) return solve_one(free[0]);
			// each round resolves a free group, or ends the loop
			if (free.empty() || !force_widths(free, lo, hi)) return;
		}
	}

	/// The search for the width of @p g, the one free group left.
	void solve_one(const size_t g) {
		const size_t fam = segs[g].type;
		// Every width a constraint computes from W(g) is a piecewise
		// linear function of W(g) with integer slopes, whose constant
		// parts and break points are sums of the term's own constants:
		// the widths already known, the shift amounts and one bit per
		// `+`, a known width counted at each operand it is (the two
		// operands `y:bv[8]` of `x*x = (x*y:bv[8])*y:bv[8]` are one
		// group, but 2 W(x) = W(x) + 16 adds 8 twice: a bound that
		// counts the group once misses W(x) = 16). Past their sum B two
		// sides that differ are distinct linear functions, which do not
		// meet again, and two sides that agree there agree at every
		// larger width too. So every solution
		// is at most B, or else B + 1 and B + 2 are both solutions: the
		// search up to B + 2 (and the cap) finds whether exactly one
		// width fits, with no cutoff that could miss a second one.
		size_t bound = 2;
		for (size_t h = 0; h < segs.size(); ++h)
			if (find(h) == h && resolved(h))
				if (auto wh = width(h); wh)
					bound = off_detail::sat_add(bound, *wh);
		// each use of a known group as an operand adds its width again
		auto operand = [&](size_t x) {
			if (resolved(x))
				if (auto wx = width(x); wx)
					bound = off_detail::sat_add(bound, *wx);
		};
		for (const auto& c : cons) {
			if (c.k == c_shl) bound = off_detail::sat_add(bound, c.amount);
			if (c.k == c_add) bound = off_detail::sat_add(bound, 1);
			// the bits a signed operator adds, for the result and for an
			// unsigned operand
			if (signed_term) bound = off_detail::sat_add(bound, 3);
			if (c.k == c_same_family) continue;
			operand(c.a);
			// a shift has one operand, written twice
			if (c.b != c.a) operand(c.b);
		}
		const size_t cap = std::min<size_t>(
			pack_type_max_width<node>(fam), bound);
		std::optional<size_t> found;
		size_t count = 0;
		const auto saved_up = up;
		const auto saved_segs = segs;
		searching = true;
		for (size_t w = 1; w <= cap && count < 2; ++w) {
			poll_limits();
			auto t = pack_type_with_width<node>(fam,
				static_cast<unsigned short>(w));
			if (!t) break;
			segs[g].type = *t;
			propagate();
			bool ok = !err;
			if (ok) for (size_t h = 0; h < segs.size(); ++h)
				if (find(h) == h && !resolved(h)) { ok = false; break; }
			if (ok) { found = w; ++count; }
			up = saved_up, segs = saved_segs, err.reset();
		}
		searching = false;
		if (count != 1) return;
		segs[g].type = *pack_type_with_width<node>(fam,
			static_cast<unsigned short>(*found));
		propagate();
	}
	bool searching = false;

	/// The widths each segment can still have, as bounds [lo, hi] by
	/// root: a known width is its own bounds, a segment the width rule
	/// has not typed lies between 0 (1 with a leaf that is not the literal
	/// 0) and the cap of its family, and every constraint narrows the
	/// bounds of its result and its operands to a fixed point. Each rule
	/// below keeps every width that the constraint allows with the other
	/// two in their bounds (each width is monotone in its operands), so no
	/// solution is lost. False when some bounds are empty: no solution.
	///
	/// Empty @p lo starts the bounds; else they are the bounds of an
	/// earlier call, which every solution still meets, narrowed by the
	/// widths learned since. A constraint is looked at again only when a
	/// bound of one of its members moved, and each move narrows bounds that
	/// lie within [0, cap]: the work is linear in the number of segments
	/// times the cap times the constraints a segment is in, never a search.
	bool width_bounds(std::vector<size_t>& lo, std::vector<size_t>& hi) {
		const size_t n = segs.size();
		const bool start = lo.empty();
		if (start) lo.assign(n, 0), hi.assign(n, 0);
		for (size_t g = 0; g < n; ++g) {
			if (find(g) != g) continue;
			// a type without a width takes part in no constraint
			if (resolved(g)) {
				const size_t w = width(g).value_or(0);
				if (!start && (w < lo[g] || w > hi[g])) return false;
				lo[g] = hi[g] = w;
				continue;
			}
			if (!start) continue;
			// an open segment the search cannot type: no solution
			const size_t t = segs[g].type;
			if (!t || !off_arith_type<node>(t)) return false;
			lo[g] = segs[g].nonzero_leaf ? 1 : 0;
			hi[g] = pack_type_max_width<node>(t);
		}
		// the constraints each root is a member of, and the work list
		std::vector<std::vector<size_t>> of(n);
		std::vector<size_t> work;
		std::vector<char> queued(cons.size(), 0);
		for (size_t i = 0; i < cons.size(); ++i) {
			if (cons[i].k == c_same_family) continue;
			for (size_t x : { find(cons[i].r), find(cons[i].a), find(cons[i].b) })
				if (of[x].empty() || of[x].back() != i) of[x].push_back(i);
			work.push_back(i), queued[i] = 1;
		}
		std::reverse(work.begin(), work.end());
		auto moved = [&](size_t x) {
			for (size_t i : of[x])
				if (!queued[i]) work.push_back(i), queued[i] = 1;
		};
		auto lower = [&](size_t x, size_t v) {
			if (v > lo[x]) lo[x] = v, moved(x);
		};
		auto upper = [&](size_t x, size_t v) {
			if (v < hi[x]) hi[x] = v, moved(x);
		};
		// r - d, or 0 below 0
		auto minus = [](size_t r, size_t d) { return r > d ? r - d : 0; };
		while (!work.empty()) {
			const size_t i = work.back();
			work.pop_back(), queued[i] = 0;
			const auto& c = cons[i];
			const size_t r = find(c.r), a = find(c.a), b = find(c.b);
			lower(r, operator_width(c, lo[a], lo[b], false));
			upper(r, operator_width(c, hi[a], hi[b], false));
			switch (c.k) {
			case c_add:
				for (auto [x, y] : { std::pair{ a, b }, std::pair{ b, a } }) {
					// x is at most W(r), one less beside a y > 0
					upper(x, lo[y] > 0 ? minus(hi[r], 1) : hi[r]);
					// with y too narrow for W(r), x makes it
					if (hi[y] + 1 < lo[r]) lower(x, minus(lo[r], 1));
				}
				break;
			case c_mul:
				lower(a, minus(lo[r], hi[b]));
				upper(a, minus(hi[r], lo[b]));
				lower(b, minus(lo[r], hi[a]));
				upper(b, minus(hi[r], lo[a]));
				break;
			case c_max:
				upper(a, hi[r]), upper(b, hi[r]);
				if (hi[b] < lo[r]) lower(a, lo[r]);
				if (hi[a] < lo[r]) lower(b, lo[r]);
				break;
			case c_shl:
				lower(a, minus(lo[r], c.amount));
				upper(a, minus(hi[r], c.amount));
				break;
			case c_same_family: case c_sub: case c_div: case c_mod: break;
			}
			for (size_t x : { r, a, b }) if (lo[x] > hi[x]) return false;
		}
		return true;
	}

	/// Several free groups: takes the width of every group of @p free
	/// whose bounds (width_bounds, narrowed across the calls through @p lo
	/// and @p hi) leave it one width, which every solution gives it, and
	/// propagates. True when some group took a width. False when none is
	/// left one width, or when the bounds or the propagation find that no
	/// widths fit; the segments are then as they were, and the term stays
	/// undetermined. No width is ever tried: the cost is that of the bounds
	/// and of one propagation, whatever the cap.
	bool force_widths(const std::vector<size_t>& free,
		std::vector<size_t>& lo, std::vector<size_t>& hi)
	{
		// the bounds are those of unsigned operators
		if (signed_term || !width_bounds(lo, hi)) return false;
		const auto saved_up = up;
		const auto saved_segs = segs;
		bool forced = false;
		for (size_t g : free) {
			g = find(g);
			if (resolved(g) || lo[g] != hi[g]) continue;
			auto t = pack_type_with_width<node>(segs[g].type,
				static_cast<unsigned short>(lo[g]));
			if (!t) { forced = false; break; }
			segs[g].type = *t, forced = true;
		}
		if (forced) propagate();
		if (forced && !err) return true;
		up = saved_up, segs = saved_segs, err.reset();
		return false;
	}

	/// Propagates the constraints to a fixed point.
	void propagate() {
		bool changed = true;
		size_t rounds = 0;
		while (changed && !err && rounds++ < 4 * (cons.size() + 2)) {
			changed = false;
			for (const auto& c : cons) {
				poll_limits();
				if (err) return;
				if (signed_term) {
					changed |= signed_step(c);
					continue;
				}
				size_t r = find(c.r), a = find(c.a), b = find(c.b);
				// one family with arithmetic for all three: every typed
				// one is checked, not only the first (`x:sbf * {2}:bv[2]`
				// has an operand of another family)
				size_t fam = 0;
				for (size_t x : { r, a, b }) {
					const size_t xt = segs[x].type;
					if (!xt) continue;
					if (!off_arith_type<node>(xt)) {
						fail(no_arithmetic_message<node>(
							ba_types<node>::name_or_invalid(xt)) + " (value="
							+ off_str<node>(itm(c.item).bf) + ")");
						return;
					}
					if (!fam) fam = xt;
					else if (family_of(xt) != family_of(fam)) {
						fail("Incompatible type information in "
							+ off_str<node>(itm(c.item).bf) + ", expected "
							+ ba_types<node>::name_or_invalid(fam)
							+ ", found "
							+ ba_types<node>::name_or_invalid(xt));
						return;
					}
				}
				if (!fam) continue;
				// the family reaches the operands without a type
				for (size_t x : { r, a, b }) {
					if (!segs[x].type) {
						size_t bare = family_of(fam);
						if (bare) segs[x].type = bare, changed = true;
					}
				}
				if (c.k == c_same_family) continue;
				auto wa = width(a), wb = width(b), wr = width(r);
				if (wa && wb) {
					changed |= set_width(r,
						operator_width(c, *wa, *wb, false), fam, c);
					continue;
				}
				// backward, only into an operand that is not just the
				// literal 0, whose width is 0 whatever the result's
				if (!wr || *wr == 0) continue;
				if (c.k == c_mul) {
					if (a == b) {
						// x * x: both operands one width, 2 W = W(r)
						if (*wr % 2 == 0 && not_zero_only(a))
							changed |= set_width(a, *wr / 2, fam, c);
					}
					else if (wa && *wa <= *wr && not_zero_only(b))
						changed |= set_width(b, *wr - *wa, fam, c);
					else if (wb && *wb <= *wr && not_zero_only(a))
						changed |= set_width(a, *wr - *wb, fam, c);
				} else if (c.k == c_shl && *wr >= c.amount
					&& not_zero_only(a))
						changed |= set_width(a, *wr - c.amount, fam, c);
			}
			if (!changed && !err) {
				// a segment of nothing but untyped zeros is width 0,
				// once its family is known to have arithmetic
				for (size_t s = 0; s < segs.size(); ++s) {
					if (find(s) != s || resolved(s)) continue;
					if (segs[s].nonzero_leaf || segs[s].deferred) continue;
					if (!segs[s].type || !off_arith_type<node>(segs[s].type))
						continue;
					if (produced(s)) continue;
					segs[s].zero = true, changed = true;
				}
			}
		}
	}

	/// Gives the result segment @p s of the constraint @p c the type of
	/// width @p w and the reading @p sgn, of the algebra of @p like. A
	/// segment of another type is the error of @p c. True when @p s learned
	/// something.
	bool set_result(size_t s, bool sgn, size_t w, size_t like, const con& c) {
		s = find(s);
		if (w == 0) return set_width(s, 0, like, c);
		if (!width_exists(like, w, itm(c.item).bf)) return false;
		const auto t = pack_type_of_reading<node>(like, sgn,
			static_cast<unsigned short>(w));
		if (!t) return false;
		const size_t have = segs[s].type;
		if (have == *t) return false;
		if (!have || (type_needs_param<node>(have)
			&& reads_signed(have) == sgn))
				return segs[s].type = *t, segs[s].zero = false, true;
		if (reads_signed(have) == sgn)
			width_conflict(s, w, off_width<node>(have).value_or(0), c);
		else type_conflict(s, *t, have, c);
		return false;
	}

	/// One step of propagate for the constraint @p c of a signed term:
	/// the readings and the widths of its segments, forward from the
	/// operands to the result, and back where all have one reading. True
	/// when a segment learned something.
	bool signed_step(const con& c) {
		const size_t r = find(c.r), a = find(c.a), b = find(c.b);
		size_t like = 0;
		for (size_t x : { r, a, b }) {
			const size_t t = segs[x].type;
			if (!t) continue;
			if (!off_arith_type<node>(t)) {
				fail(no_arithmetic_message<node>(
					ba_types<node>::name_or_invalid(t)) + " (value="
					+ off_str<node>(itm(c.item).bf) + ")");
				return false;
			}
			if (!like) like = t;
			else if (pack_owner_index<node>(t)
				!= pack_owner_index<node>(like)) {
				fail("Incompatible type information in "
					+ off_str<node>(itm(c.item).bf) + ", expected "
					+ ba_types<node>::name_or_invalid(like) + ", found "
					+ ba_types<node>::name_or_invalid(t));
				return false;
			}
		}
		if (!like) return false;
		// The family is settled before any width: where one of the three
		// has a type whose arithmetic keeps it, all have that type, and a
		// value of another type among them is an error, whichever of them
		// is typed first. The bits of a floating-point value are never the
		// operand of a sum of integers.
		for (size_t x : { r, a, b })
			if (const size_t t = segs[x].type; t && pack_keeps_type<node>(t))
				return one_type_step(c);
		bool changed = false;
		// An operand of no known family takes that of the other operand; two
		// such operands that of an unsigned result. A signed result says
		// nothing of them: the sum of an unsigned and a signed value, and
		// the difference of two unsigned ones, are signed.
		// One that an operator computes takes its type from it, and the
		// family goes to the operands below: `x:bv[3] - neg(y)` has an
		// int there whatever x is.
		auto push = [&](size_t from, size_t to) {
			if (segs[to].type || !segs[from].type) return;
			const size_t fam = family_of(segs[from].type);
			if (!fam) return;
			std::vector<size_t> todo{ to }, seen;
			while (!todo.empty()) {
				const size_t x = find(todo.back());
				todo.pop_back();
				if (segs[x].type || std::ranges::contains(seen, x)) continue;
				seen.push_back(x);
				bool computed = false;
				for (const auto& below : cons)
					if (find(below.r) == x && below.k != c_same_family)
						computed = true, todo.push_back(below.a),
							todo.push_back(below.b);
				if (!computed) segs[x].type = fam, changed = true;
			}
		};
		push(a, b), push(b, a);
		if (c.k == c_same_family || c.k == c_shl || c.k == c_max
			|| (segs[r].type && !reads_signed(segs[r].type)))
				push(r, a), push(r, b);
		if (c.k == c_same_family) return changed;
		const auto wa = width(a), wb = width(b), wr = width(r);
		const bool sa = reads_signed(segs[a].type);
		const bool sb = reads_signed(segs[b].type);
		const auto& term = tau::get(itm(c.item).inner);
		// an operand of width 0 is the number 0, of either reading
		const bool za = wa && *wa == 0, zb = wb && *wb == 0;
		if (c.k == c_max && segs[a].type && segs[b].type && sa != sb
			&& !za && !zb)
		{
			fail(term.value.data ? "abs is the magnitude of a signed value, "
					"and `" + off_str<node>(term.first()) + "` is unsigned"
				: "Incompatible type information in "
					+ off_str<node>(itm(c.item).bf) + ", expected "
					+ ba_types<node>::name_or_invalid(segs[a].type)
					+ ", found "
					+ ba_types<node>::name_or_invalid(segs[b].type)
					+ mixed_readings_hint<node>(segs[a].type,
						segs[b].type));
			return false;
		}
		if (wa && wb) {
			// the reading of the operator, and the widths of its operands
			// in it
			const bool sgn = c.k == c_sub ? true
				: (sa && !za) || (sb && !zb) || (za && zb && (sa || sb));
			const size_t ea = *wa + (sgn && !sa && !za && c.k != c_sub
				? 1 : 0);
			const size_t eb = *wb + (sgn && !sb && !zb && c.k != c_sub
				? 1 : 0);
			size_t w = operator_width(c, ea, eb, sgn);
			if (c.k == c_sub) {
				// the difference of two unsigned values and that of two
				// signed ones take one bit more; of one of each, the
				// unsigned one counts one bit wider first
				const bool mixed = sa != sb && !za && !zb;
				const size_t da = *wa + (mixed && !sa ? 1 : 0);
				const size_t db = *wb + (mixed && !sb ? 1 : 0);
				w = za && zb ? 0 : zb && sa ? da
					: off_detail::sat_add(std::max(da, db), 1);
			}
			return set_result(r, sgn, w, like, c) || changed;
		}
		// back from the result, where one reading is known for all
		if (!wr || *wr == 0 || !segs[a].type || !segs[b].type
			|| sa != sb || reads_signed(segs[r].type) != sa) return changed;
		const size_t bit = sa ? 1 : 0; // of a signed quotient
		switch (c.k) {
		case c_mul:
			if (a == b && !wa) {
				if (*wr % 2 == 0 && not_zero_only(a))
					changed |= set_width(a, *wr / 2, like_of(a), c);
			} else if (wa && *wa <= *wr && not_zero_only(b))
				changed |= set_width(b, *wr - *wa, like_of(b), c);
			else if (wb && *wb <= *wr && not_zero_only(a))
				changed |= set_width(a, *wr - *wb, like_of(a), c);
			break;
		case c_shl:
			if (*wr >= c.amount && not_zero_only(a))
				changed |= set_width(a, *wr - c.amount, like_of(a), c);
			break;
		case c_div:
			if (!wa && *wr > bit && not_zero_only(a))
				changed |= set_width(a, *wr - bit, like_of(a), c);
			break;
		case c_mod:
			if (!wb && not_zero_only(b))
				changed |= set_width(b, *wr, like_of(b), c);
			break;
		default: break;
		}
		return changed;
	}
	/// One step of propagate for a constraint over a type whose arithmetic
	/// keeps it (pack_keeps_type): the operands and the result have one type.
	bool one_type_step(const con& c) {
		const size_t s[3] = { find(c.r), find(c.a), find(c.b) };
		size_t full = 0;
		for (size_t x : s)
			if (const size_t t = segs[x].type; !full && t
				&& !type_needs_param<node>(t) && pack_keeps_type<node>(t))
					full = t;
		for (size_t x : s) {
			const size_t t = segs[x].type;
			if (!t || type_needs_param<node>(t)) continue;
			if (!full) full = t;
			else if (t != full) {
				fail("Incompatible type information in "
					+ off_str<node>(itm(c.item).bf) + ", expected "
					+ ba_types<node>::name_or_invalid(full) + ", found "
					+ ba_types<node>::name_or_invalid(t));
				return false;
			}
		}
		if (!full) return false;
		bool changed = false;
		for (size_t x : s) if (segs[x].type != full) {
			set_type(x, full, itm(c.item).bf);
			if (err) return false;
			segs[x].zero = false, changed = true;
		}
		return changed;
	}
	/// The type of segment @p s, whose family its widths are of.
	size_t like_of(size_t s) { return segs[find(s)].type; }

	/// Whether segment @p s is more than the literal 0: it has another
	/// leaf, or an operator computes it. Backward inference gives a width
	/// only to such a segment.
	bool not_zero_only(size_t s) {
		return segs[find(s)].nonzero_leaf || segs[find(s)].deferred
			|| produced(s);
	}

	/// Whether segment @p s is the result of a constraint (its width then
	/// comes from that constraint, not from being all zeros).
	bool produced(size_t s) { return segs[find(s)].produced; }

	/// The bare family of the type @p t, or @p t when it has none.
	static size_t family_of(size_t t) {
		auto tree_of = ba_types<node>::type_tree(t);
		if (!tree_of.has_value() || !tree_of.value()) return t;
		tref ty = tt(tree_of.value()) | tau::type | tt::ref;
		if (!ty) return t;
		tref bare = tau::get(tau::typed, tau::get(tau::get(ty).value));
		return ba_types<node>::id(bare);
	}

	// ---- building the typed term -------------------------------------

	size_t type_of(int i) { return segs[find(itm(i).seg)].type; }
	bool zero_of(int i) {
		size_t s = find(itm(i).seg);
		return segs[s].zero
			&& (!segs[s].type || type_needs_param<node>(segs[s].type));
	}

	static tref wrap(tref inner, size_t t) {
		return tau::get_typed(tau::bf, inner, t);
	}
	/// The node @p nt of type @p t marked exact (its `ext` bit): built by
	/// the width rule under `overflow off`. The mark is part of the node,
	/// so an exact tree never shares a node with a modular one, and the
	/// legacy widening pass and the history leave it as it is.
	static tref exact(size_t nt, const trefs& ch, size_t t) {
		const node v = node::ba_typed(static_cast<typename node::type>(nt), t);
		return tau::get(node(v.nt, v.data, v.term, v.ba_type, 1), ch);
	}
	/// The operator node @p inner over the operands @p ch at the type @p t,
	/// with its data.
	static tref retyped(tref inner, const trefs& ch, size_t t) {
		const node& v = tau::get(inner).value;
		return tau::get(node(v.nt, v.data, 1, t, 0), ch);
	}
	/// A cast the width rule inserts (marked exact).
	static tref cast_to(tref bfn, size_t t) {
		return wrap(exact(tau::bf_cast, { bfn }, t), t);
	}
	/// The cast @p inner the user wrote (not marked exact), of @p bfn.
	static tref written_cast(tref inner, tref bfn, size_t t) {
		return wrap(retyped(inner, { bfn }, t), t);
	}

	/// Item @p i at the type @p t: zero-extended by a cast, or the zero of
	/// @p t for a term of width 0.
	tref fit(int i, size_t t) { return build(i, true, t); }

	/// The divisors met, at their working type, for the guards.
	trefs guards_out;

	/// Item @p i built at the type of its segment.
	tref emit(int i) { return build(i, false, 0); }

	/// An operand of an item being built: its item and whether it is
	/// fitted to the type @p t (else built at its own).
	struct emit_req {
		int idx;
		bool fit;
		size_t t;
	};
	/// An item whose operands are being built: the operands still to build
	/// (in order), those built, and what the item needs of them to finish.
	struct emit_frame {
		int i = -1;
		/// the item is fitted to `want`, as fit does, once built
		bool fit = false;
		size_t want = 0;
		std::vector<emit_req> reqs;
		size_t next = 0;
		trefs got;
		/// a quantifier: how many conditions stood before its body
		size_t guards_before = 0;
		/// an operand that fails fails the item at once (else the other
		/// operands are built as well, and the item checks them)
		bool stop = false;
		/// the working type of a division, remainder or right shift (0: a
		/// right shift whose amount shifts every bit out)
		size_t mt = 0;
		/// a quantifier: its binders, already rebuilt
		trefs pre;
		/// a call: the first argument of width 0, the number of arguments
		/// built, and whether the fallback is built after them
		int zero_arg = -1;
		size_t nargs = 0;
		bool has_fb = false;
	};

	/// @p e, the item built at its own type, cut to the type @p t.
	tref fit_result(tref e, size_t t) {
		if (!e) return nullptr;
		if (tau::get(e).get_ba_type() == t) return e;
		return cast_to(e, t);
	}

	/// Builds the item @p root (fitted to @p want when @p as_fit). A term
	/// is built with a stack of its own, not the call stack, as it is read:
	/// a term is as deep as the input writes it, and under the width rule
	/// each level of a sum is a cast away from the next. The operands are
	/// built in the order, with the effects, of a recursive walk.
	tref build(int root, bool as_fit, size_t want) {
		std::vector<emit_frame> st;
		tref r = nullptr;
		bool have = build_open(st, root, as_fit, want, r);
		while (!st.empty()) {
			emit_frame& f = st.back();
			bool failed = false;
			if (have) {
				f.got.push_back(r);
				have = false;
				failed = !r && f.stop;
			}
			if (!failed && f.next < f.reqs.size()) {
				// a copy: opening an operand may grow the stack
				const emit_req q = f.reqs[f.next++];
				have = build_open(st, q.idx, q.fit, q.t, r);
				continue;
			}
			tref e = failed ? nullptr : build_close(f);
			const bool was_fit = f.fit;
			const size_t w = f.want;
			st.pop_back();
			r = was_fit ? fit_result(e, w) : e;
			have = true;
		}
		return r;
	}

	/// Starts the item @p i: true with its result in @p r when it needs
	/// no operand built, else false with its frame pushed on @p st.
	bool build_open(std::vector<emit_frame>& st, int i, bool as_fit,
		size_t want, tref& r)
	{
		if (as_fit && zero_of(i)) {
			zero_guards(i);
			r = wrap(tau::get(node::ba_typed(tau::bf_f, want)), want);
			return true;
		}
		poll_limits();
		if (err) return r = nullptr, true;
		emit_frame f;
		f.i = i, f.fit = as_fit, f.want = want;
		tref e = nullptr;
		if (build_plan(f, e)) {
			r = as_fit ? fit_result(e, want) : e;
			return true;
		}
		st.push_back(std::move(f));
		return false;
	}

	/// The operands of the item of @p f to build. True when the item is
	/// built without any, as @p e.
	bool build_plan(emit_frame& f, tref& e) {
		item& it = itm(f.i);
		const size_t t = type_of(f.i);
		switch (it.kind) {
		case i_typed: e = it.bf; return true;
		case i_var: {
			tref v = update_tref<node>(it.inner, t);
			e = wrap(v, t);
			return true;
		}
		case i_const: {
			if (tau::get(it.inner).get_ba_type() != 0
				&& tau::get(it.inner).data() != 0)
			{
				e = wrap(it.inner, tau::get(it.inner).get_ba_type());
				return true;
			}
			tref c = it.inner;
			if (tau::get(c).data() == 0) {
				auto saved_hooks = tau::use_hooks;
				tau::use_hooks = true;
				auto parsed = tau::get_ba_constant_from_source(
					tau::get(c).first_tree().get_string_id(), t);
				tau::use_hooks = saved_hooks;
				if (!parsed.has_value() || parsed.value() == nullptr) {
					note_pending_failure(std::move(parsed));
					fail("Unable to parse " + off_str<node>(it.inner)
						+ " as a constant of type " + off_type_name<node>(t));
					return e = nullptr, true;
				}
				c = parsed.value();
			}
			e = wrap(update_tref<node>(c, t), t);
			return true;
		}
		case i_top: case i_bottom: {
			if (size_t own = tau::get(it.inner).get_ba_type(); own == t)
				e = wrap(it.inner, t);
			else e = wrap(tau::get(node::ba_typed(
				it.kind == i_top ? tau::bf_t : tau::bf_f, t)), t);
			return true;
		}
		case i_bool:
			f.stop = true;
			for (int c : it.ch) f.reqs.push_back({ c, true, t });
			return false;
		case i_amount: return e = nullptr, true; // built by its shift
		case i_arith: return plan_arith(f, e);
		case i_cast: {
			tref op = it.operand;
			if (!it.operand_type)
				op = wrap(tau::get(node::ba_typed(tau::bf_f, t)), t);
			take_operand_guards(it);
			// a written cast can have no value for some operands; one in a
			// tree typed before keeps the bits
			if (tau::get(it.inner).value.data == cast_written)
				if (tref has_value = pack_cast_guard<node>(op, t); has_value)
					partial_cast = true, guards_out.push_back(has_value);
			e = written_cast(it.inner, op, t);
			return true;
		}
		case i_call: return plan_call(f);
		case i_quant: {
			const auto& in = tau::get(it.inner);
			for (size_t c = 0; c + 1 < in.children_size(); ++c) {
				subtree_map<node, tref> vs;
				for (tref v : tau::get(in.child(c)).select_all_until(
						is<node, tau::variable>, is<node, tau::offset>))
					vs.emplace(v, update_tref<node>(v, t));
				f.pre.push_back(vs.empty() ? in.child(c)
					: rewriter::replace<node>(in.child(c), vs));
			}
			f.stop = true;
			f.guards_before = guards_out.size();
			f.reqs.push_back({ it.ch[0], true, t });
			return false;
		}
		}
		return e = nullptr, true;
	}

	/// The conditions of the operand of the cast @p it join those of the
	/// term, where the cast stands.
	void take_operand_guards(const item& it) {
		guards_out.insert(guards_out.end(), it.operand_guards.begin(),
			it.operand_guards.end());
	}

	/// The quantifier @p it, of type @p t, has a value where its body has
	/// one at every value of its variables: it is the join or the meet of
	/// all of them. So each condition of the body, those of guards_out from
	/// @p first on, is asked for all values of the variables it reads, and
	/// leaves the quantifier without them.
	void close_guards(const item& it, size_t t, size_t first) {
		for (size_t i = first; i < guards_out.size(); ++i)
			for (auto v = it.bound.rbegin(); v != it.bound.rend(); ++v) {
				tref x = update_tref<node>(*v, t);
				if (std::ranges::any_of(get_free_vars<node>(guards_out[i]),
					[&](tref y) { return tau::subtree_equals(y, x); }))
						guards_out[i] = tau::build_wff_all(x,
							guards_out[i], false);
			}
	}

	/// The item of @p f built from its operands, all built (or, when it
	/// does not stop at a failed one, null).
	tref build_close(emit_frame& f) {
		item& it = itm(f.i);
		const size_t t = type_of(f.i);
		switch (it.kind) {
		case i_bool:
			return wrap(retyped(it.inner, f.got, t), t);
		case i_quant: {
			close_guards(it, t, f.guards_before);
			trefs ch = f.pre;
			ch.push_back(f.got[0]);
			return wrap(tau::get_typed(static_cast<typename node::type>(
				it.nt), ch, t), t);
		}
		case i_arith: return close_arith(f);
		case i_call: return close_call(f);
		default: break;
		}
		return nullptr;
	}

	/// An arithmetic operator at a width it cannot wrap at: the operands
	/// to build, at the type the operator works at.
	bool plan_arith(emit_frame& f, tref& e) {
		item& it = itm(f.i);
		const size_t t = type_of(f.i);
		if (pack_keeps_type<node>(t)) {
			// the amount of a shift is no operand of it
			for (int c : it.ch) if (itm(c).kind != i_amount)
				f.reqs.push_back({ c, true, t });
			return false;
		}
		// the width of an operand in this operator: an unsigned one counts
		// one bit more in a signed one
		const bool sgn = reads_signed(t);
		auto w_of = [&](int c) -> size_t {
			if (zero_of(c)) return 0;
			return width(itm(c).seg).value_or(0)
				+ (sgn && !reads_signed(type_of(c)) ? 1 : 0);
		};
		const size_t rw = width(it.seg).value_or(0);
		auto at = [&](size_t w) {
			return *pack_type_with_width<node>(t,
				static_cast<unsigned short>(w));
		};
		switch (it.nt) {
		case tau::bf_add: case tau::bf_mul: case tau::bf_min:
		case tau::bf_max: case tau::bf_sub:
			f.reqs.push_back({ it.ch[0], true, t });
			f.reqs.push_back({ it.ch[1], true, t });
			return false;
		case tau::bf_shl:
			f.stop = true;
			f.reqs.push_back({ it.ch[0], true, t });
			return false;
		case tau::bf_shr: {
			f.stop = true;
			// a signed value shifts its top bit in, so past its width less
			// one the amount makes no difference
			if (sgn && rw) {
				it.amount = std::min(it.amount, rw - 1);
				f.mt = t;
				f.reqs.push_back({ it.ch[0], true, t });
				return false;
			}
			// an amount at least the width shifts every bit out: the zero
			// of the operand's width (the operand is still built, for the
			// conditions of the divisions in it)
			if (it.amount >= rw) {
				if (!zero_of(it.ch[0]))
					f.reqs.push_back({ it.ch[0], false, 0 });
				return false;
			}
			// at a width that holds the amount, cut back to the
			// operand's width, which loses nothing
			size_t m = std::max(rw, size_t{ 1 });
			size_t bits = 0;
			for (size_t v = it.amount; v; v >>= 1) ++bits;
			m = std::max(m, bits);
			f.mt = at(m);
			f.reqs.push_back({ it.ch[0], true, f.mt });
			return false;
		}
		case tau::bf_div: case tau::bf_mod: {
			// computed at the wider operand, then cut back to the
			// result's width, which loses nothing: a quotient is at most
			// the dividend, a remainder below the divisor, a right shift
			// at most its operand
			const size_t m = std::max({ w_of(it.ch[0]), w_of(it.ch[1]),
				rw, size_t{ 1 } });
			if (!width_exists(t, m, it.bf)) return e = nullptr, true;
			f.mt = at(m);
			f.reqs.push_back({ it.ch[0], true, f.mt });
			f.reqs.push_back({ it.ch[1], true, f.mt });
			return false;
		}
		}
		return e = nullptr, true;
	}

	/// An arithmetic operator built from its operands (see plan_arith).
	tref close_arith(emit_frame& f) {
		item& it = itm(f.i);
		const size_t t = type_of(f.i);
		const auto ty = static_cast<typename node::type>(it.nt);
		if (pack_keeps_type<node>(t)) {
			trefs ch = f.got;
			for (tref a : ch) if (!a) return nullptr;
			// (the lowering refuses a shift of such a type)
			if (it.nt == tau::bf_shl || it.nt == tau::bf_shr)
				ch.push_back(tau::get(it.inner).second());
			return wrap(retyped(it.inner, ch, t), t);
		}
		switch (it.nt) {
		case tau::bf_add: case tau::bf_mul: case tau::bf_min:
		case tau::bf_max: case tau::bf_sub: {
			tref a = f.got[0], b = f.got[1];
			if (!a || !b) return nullptr;
			return wrap(exact(ty, { a, b }, t), t);
		}
		case tau::bf_shl: {
			tref k = amount_at(it.amount, t);
			if (!k) return nullptr;
			return wrap(exact(ty, { f.got[0], k }, t), t);
		}
		case tau::bf_shr: {
			if (!f.mt) {
				if (zero_of(it.ch[0])) zero_guards(it.ch[0]);
				return wrap(tau::get(node::ba_typed(tau::bf_f, t)), t);
			}
			tref k = amount_at(it.amount, f.mt);
			if (!k) return nullptr;
			tref op = wrap(exact(ty, { f.got[0], k }, f.mt), f.mt);
			return f.mt == t ? op : cast_to(op, t);
		}
		case tau::bf_div: case tau::bf_mod: {
			tref a = f.got[0], b = f.got[1];
			if (!a || !b) return nullptr;
			if (it.divisor >= 0) add_guard(it.ch[static_cast<size_t>(it.divisor)], b, f.mt);
			tref op = wrap(exact(ty, { a, b }, f.mt), f.mt);
			return f.mt == t ? op : cast_to(op, t);
		}
		}
		return nullptr;
	}

	/// A term of width 0 is built as the zero, but a division in it still
	/// has no value when its divisor is 0.
	void zero_guards(int i) {
		if (i < 0) return;
		const item& it = itm(i);
		const size_t first = guards_out.size();
		take_operand_guards(it);
		if (it.kind == i_arith && it.divisor >= 0) {
			int d = it.ch[static_cast<size_t>(it.divisor)];
			if (zero_of(d) || zero_constant(itm(d).bf)) {
				zero_divisor = true;
				guards_out.push_back(tau::_F());
			} else if (!nonzero_constant(itm(d).bf)) {
				size_t dt = type_of(d);
				if (tref b = emit(d); b) guards_out.push_back(
					tau::get(tau::wff, tau::get(tau::bf_neq, b, wrap(
						tau::get(node::ba_typed(tau::bf_f, dt)), dt))));
			}
		}
		// a divisor built above has the conditions of its own divisions
		// already: it is not visited again
		const int built = it.kind == i_arith && it.divisor >= 0
			&& !zero_of(it.ch[static_cast<size_t>(it.divisor)])
			? it.ch[static_cast<size_t>(it.divisor)] : -1;
		for (int c : it.ch) if (c >= 0 && c != built
			&& itm(c).kind != i_amount) zero_guards(c);
		for (int a : it.args) zero_guards(a);
		if (it.kind == i_quant) close_guards(it, type_of(i), first);
	}

	/// The divisor @p b (item @p d, built at @p mt) must not be 0.
	void add_guard(int d, tref b, size_t mt) {
		if (!zero_of(d) && nonzero_constant(itm(d).bf)) return;
		if (zero_of(d) || zero_constant(itm(d).bf)) zero_divisor = true;
		guards_out.push_back(tau::get(tau::wff, tau::get(tau::bf_neq, b,
			wrap(tau::get(node::ba_typed(tau::bf_f, mt)), mt))));
	}

	/// The written amount @p k of a shift as a constant of type @p t.
	tref amount_at(size_t k, size_t t) {
		if (k == 0) return wrap(tau::get(node::ba_typed(tau::bf_f, t)), t);
		auto saved_hooks = tau::use_hooks;
		tau::use_hooks = true;
		auto parsed = tau::get_ba_constant_from_source(
			dict(std::to_string(k)), t);
		tau::use_hooks = saved_hooks;
		if (!parsed.has_value() || !parsed.value()) {
			note_pending_failure(std::move(parsed));
			fail("the shift amount " + std::to_string(k)
				+ " does not fit " + off_type_name<node>(t));
			return nullptr;
		}
		return wrap(update_tref<node>(parsed.value(), t), t);
	}

	/// A call: its arguments at their parameters' types (under `overflow
	/// off` a function has one type: its result's), its type the
	/// function's. The operands to build are its arguments, then its
	/// fallback.
	bool plan_call(emit_frame& f) {
		const item& it = itm(f.i);
		f.stop = true;
		for (int a : it.args) {
			// an argument of width 0 is an error, once those before it
			// are built
			if (zero_of(a)) {
				f.zero_arg = a;
				return false;
			}
			f.reqs.push_back({ a, false, 0 });
		}
		f.nargs = f.reqs.size();
		if (it.fallback < 0) return false;
		for (tref c : tau::get(tau::get(it.inner).first()).children())
			if (tau::get(c).is(tau::fp_fallback)) f.has_fb = true;
		if (f.has_fb)
			f.reqs.push_back({ it.fallback, true, type_of(f.i) });
		return false;
	}

	/// A call built from its arguments and fallback (see plan_call).
	tref close_call(emit_frame& f) {
		item& it = itm(f.i);
		const size_t t = type_of(f.i);
		if (f.zero_arg >= 0) {
			fail("the width of the argument `"
				+ off_str<node>(itm(f.zero_arg).bf) + "` of `"
				+ off_str<node>(it.bf) + "` is not determined: write "
				"its type");
			return nullptr;
		}
		tref bfref = it.inner;
		tref ref = tau::get(bfref).first();
		const auto& r = tau::get(ref);
		trefs args_built;
		for (size_t k = 0; k < f.nargs; ++k)
			args_built.push_back(tau::get_typed(tau::ref_arg, f.got[k],
				type_of(it.args[k])));
		trefs ch;
		for (tref c : r.children()) {
			const auto& ct = tau::get(c);
			if (ct.is(tau::ref_args))
				ch.push_back(tau::get(tau::ref_args, args_built));
			else if (ct.is(tau::fp_fallback) && f.has_fb)
				ch.push_back(tau::get(tau::fp_fallback, f.got[f.nargs]));
			else ch.push_back(c);
		}
		tref new_ref = untype<node>(tau::get(r.value, ch));
		return wrap(tau::get_typed(tau::bf_ref, new_ref, t), t);
	}

	// ---- entry points ------------------------------------------------

	/// Whether the last type_term saw a top of width 0.
	bool operand_zero = false;

	/// The family the operand @p bfn of a cast to @p ct is typed in: the
	/// cast's, 0 for none. A cast can go from one reading of the bits to
	/// the other, so where a signed type is met only an operand of written
	/// `0`s, which has no type of its own, takes the cast's.
	size_t operand_family(tref bfn, size_t ct) {
		if (!ct) return 0;
		const size_t fam = family_of(ct);
		auto has_type = [](tref x) {
			const auto& t = tau::get(x);
			return t.is(tau::variable) || t.is(tau::ba_constant)
				|| t.is(tau::bf_t) || t.is(tau::bf_ref)
				|| t.is(tau::bf_cast)
				|| (t.is(tau::bf_f) && get_effective_ba_type<node>(x));
		};
		if ((reads_signed(ct) || holds_signed(bfn))
			&& tau::get(bfn).find_top(has_type)) return 0;
		return fam;
	}

	/// Types the term @p bfn, whose type must be @p required when given.
	/// Returns the typed term and true, or the term as it is and false
	/// when a width is still unknown (err set on an error).
	std::pair<tref, bool> type_term(tref bfn, size_t required) {
		top_bf = bfn;
		signed_term = reads_signed(required) || holds_signed(bfn);
		top_seg = new_seg();
		if (required) set_type(top_seg, required, bfn);
		int top = read(bfn, top_seg);
		if (err || top < 0) return { bfn, false };
		solve();
		if (err) return { bfn, false };
		check_params();
		if (err) return { bfn, false };
		write_back();
		if (err) return { bfn, false };
		if (!deferred_casts.empty()) {
			retype_deferred_casts();
			if (err) return { bfn, false };
			solve();
			if (err) return { bfn, false };
			write_back();
			if (err) return { bfn, false };
		}
		apply_defaults();
		for (size_t s = 0; s < segs.size(); ++s)
			if (!resolved(s)) return { bfn, false };
		if (pending_cast) return { bfn, false };
		check_arith_types();
		if (err) return { bfn, false };
		write_back();
		operand_zero = zero_of(top);
		if (operand_zero) zero_guards(top);
		tref e = operand_zero
			? wrap(tau::get(node::ba_typed(tau::bf_f, top_zero_type())),
				top_zero_type())
			: emit(top);
		if (!e || err) return { bfn, false };
		return { e, true };
	}

	/// The type a term of width 0 at the top is built at: one bit of its
	/// family.
	size_t top_zero_type() {
		size_t fam = segs[find(top_seg)].type;
		if (!fam) for (auto& s : segs) if (s.type) { fam = s.type; break; }
		if (!fam) return 0;
		return pack_type_with_width<node>(fam, 1).value_or(fam);
	}

	/// Types the atom @p a (a comparison or an interval). Returns the
	/// typed atom and true, or the atom as it is and false.
	///
	/// An atom refused (an exact shift by a written amount needs a width
	/// past every type, as `x:bv[2] << {99999999999999999999999} = 0`
	/// does) is typed once more with the amounts of the shifts at the top
	/// of its sums moved down, when shift_digits finds that this keeps
	/// what the atom says and how it types. Its answer is taken only when
	/// that typing succeeds; else the first error stands.
	std::pair<tref, bool> type_atom(tref a) {
		const auto bound_stack0 = bound_stack;
		const auto outer_bound_types0 = outer_bound_types;
		auto first = type_atom_once(a);
		if (!err || !moved_amounts.empty()) return first;
		auto moved = shift_digits(a);
		if (moved.empty()) return first;
		off_typer again(resolver, fsyms, st, read_only);
		again.default_type = default_type;
		again.bound_stack = bound_stack0;
		again.outer_bound_types = outer_bound_types0;
		again.moved_amounts = std::move(moved);
		auto second = again.type_atom(a);
		if (again.err || !second.second) return first;
		err.reset();
		guards_out = std::move(again.guards_out);
		zero_divisor = again.zero_divisor;
		partial_cast = again.partial_cast;
		return second;
	}

	/// type_atom, with the shift amounts as moved_amounts moves them.
	std::pair<tref, bool> type_atom_once(tref a) {
		atom = a;
		signed_term = holds_signed(a);
		top_seg = new_seg();
		std::vector<int> sides;
		for (tref side : tau::get(a).children()) {
			int s = read(side, top_seg);
			if (err) return { a, false };
			sides.push_back(s);
		}
		solve();
		if (err) return { a, false };
		check_params();
		if (err) return { a, false };
		write_back();
		if (err) return { a, false };
		if (!deferred_casts.empty()) {
			retype_deferred_casts();
			if (err) return { a, false };
			solve();
			if (err) return { a, false };
			write_back();
			if (err) return { a, false };
		}
		apply_defaults();
		for (size_t s = 0; s < segs.size(); ++s)
			if (!resolved(s)) return { a, false };
		if (pending_cast) return { a, false };
		check_arith_types();
		if (err) return { a, false };
		write_back();
		size_t t = segs[find(top_seg)].type;
		const bool zero = segs[find(top_seg)].zero
			&& (!t || type_needs_param<node>(t));
		if (zero) t = top_zero_type();
		trefs ch;
		for (int s : sides) {
			// a side of width 0 is built as the zero, but its divisions
			// keep their conditions
			if (zero) zero_guards(s);
			tref e = zero
				? wrap(tau::get(node::ba_typed(tau::bf_f, t)), t)
				: fit(s, t);
			if (!e) return { a, false };
			ch.push_back(e);
		}
		return { tau::get(tau::get(a).value, ch), true };
	}

	/// With defaults on: a segment nothing types and no arithmetic touches
	/// gets the default type, as under `overflow on`.
	void apply_defaults() {
		if (!default_type) return;
		// the roots some constraint touches, marked in one pass (a scan of
		// the constraints for every segment cost segments x constraints)
		std::vector<char> arith(segs.size(), 0);
		for (const auto& c : cons) {
			poll_limits();
			for (size_t x : { c.r, c.a, c.b }) arith[find(x)] = 1;
		}
		for (size_t s = 0; s < segs.size(); ++s) {
			if (find(s) != s || segs[s].type || segs[s].zero) continue;
			if (!arith[s]) segs[s].type = default_type;
		}
	}

	/// The arguments match their parameters' types: a wider (or other)
	/// argument is an error, not a silent cast.
	void check_params() {
		for (auto& [s, req] : param_of) {
			if (err) return;
			size_t st_ = find(s);
			if (segs[st_].zero) continue;
			size_t at = segs[st_].type;
			if (!at) { set_type(st_, req.type, req.arg); continue; }
			auto u = unify<node>(at, req.type);
			if (u.has_value()) { segs[st_].type = u.value(); continue; }
			note_pending_failure(std::move(u));
			auto aw = off_width<node>(at), pw = off_width<node>(req.type);
			if (aw && pw)
				fail("the argument `" + off_str<node>(
					tau::get(req.arg).first()) + "` has width "
					+ std::to_string(*aw) + ", but the parameter of "
					+ sym_name(req.sig) + " has width "
					+ std::to_string(*pw) + ": cast the argument");
			else fail("Incompatible type information in "
				+ off_str<node>(req.arg) + ", expected "
				+ ba_types<node>::name_or_invalid(req.type) + ", found "
				+ ba_types<node>::name_or_invalid(at));
		}
		// the parameters may have typed what the solving left open
		if (!err) solve();
	}

	static std::string sym_name(const off_signature& sig) {
		return std::string(dict(std::get<0>(sig)));
	}

	/// Every arithmetic operator is of a family with arithmetic, and no
	/// width of the term is over the widest type, whether written or
	/// computed.
	void check_arith_types() {
		for (size_t g = 0; g < segs.size(); ++g) {
			if (find(g) != g || !segs[g].type) continue;
			auto w = off_width<node>(segs[g].type);
			if (!w || !off_arith_type<node>(segs[g].type)) continue;
			const size_t cap = pack_type_max_width<node>(segs[g].type);
			if (*w <= cap) continue;
			tref where = segs[g].culprit ? segs[g].culprit
				: (top_bf ? top_bf : atom);
			fail("`" + off_str<node>(where) + "` has width "
				+ std::to_string(*w) + ", over the widest bitvector type (width "
				+ std::to_string(cap) + ")");
			return;
		}
		for (const auto& c : cons) {
			size_t t = segs[find(c.r)].type;
			if (!t || segs[find(c.r)].zero) continue;
			if (!off_arith_type<node>(t)) {
				fail(no_arithmetic_message<node>(
					ba_types<node>::name_or_invalid(t)) + " (value="
					+ off_str<node>(itm(c.item).bf) + ")");
				return;
			}
		}
	}

	/// Whether a segment still untyped takes part in arithmetic (or a cast
	/// operand is untyped): no default can type it.
	bool arith_unresolved() {
		if (pending_cast) return true;
		for (const auto& c : cons)
			for (size_t x : { c.r, c.a, c.b })
				if (!resolved(x)) return true;
		return false;
	}

	/// The variables' types, for the other atoms of the scope.
	void write_back() {
		if (read_only) return;
		for (auto& [k, s] : var_keys) {
			size_t t = segs[find(s)].type;
			if (!t || segs[find(s)].zero || type_needs_param<node>(t))
				continue;
			const size_t before = resolver.type_id_of(k);
			auto a = resolver.assign(k, t);
			if (auto nt = std::get_if<size_t>(&a); nt && *nt != before) {
				++st.learned;
				if (st.log_learned) st.learned_keys.push_back(k);
			}
			if (auto e = std::get_if<inference_error>(&a)) {
				fail("Incompatible type information in "
					+ off_str<node>(e->element) + ", expected "
					+ ba_types<node>::name_or_invalid(e->expected)
					+ ", found " + ba_types<node>::name_or_invalid(e->found));
				return;
			}
		}
	}

	/// The member of the operand of a cast still deferred that nothing
	/// types, found by typing that operand once more; @p where if none.
	/// Only on the way to the error: the typing may assign in the resolver.
	tref deferred_operand_culprit(tref where) {
		for (size_t i = 0; i < items.size(); ++i) {
			const item& it = items[i];
			if (it.kind != i_cast || it.operand) continue;
			tref operand = tau::get(it.inner).first();
			off_typer sub(resolver, fsyms, st);
			setup_cast_typer(sub, it);
			// a term of the cast's family, which makes an operand of
			// nothing but `0` the zero: such an operand types, and the
			// term itself is named, as before
			auto [typed, ok] = sub.type_term(operand,
				sub.operand_family(operand, it.cast_type));
			(void)typed;
			if (!ok && !sub.err) return sub.undetermined_member(operand);
		}
		return where;
	}

	/// The member of the term typed last that nothing types: the culprit
	/// of an open segment, else of an operand of a deferred cast.
	tref undetermined_member(tref where) {
		tref c = culprit_or(where);
		if (c == where && pending_cast) c = deferred_operand_culprit(where);
		return c;
	}

	/// The message for a term whose width is still unknown.
	std::string undetermined(tref where) {
		tref c = undetermined_member(where);
		if (c && tau::get(c).is(tau::ba_constant))
			return "the width of `" + off_str<node>(c) + "` is not "
				"determined: write its type, as in `"
				+ off_str<node>(c) + ":bv[8]`, or use it where a width "
				"is known (overflow off)";
		return "the width of `" + off_str<node>(c) + "` in `"
			+ off_str<node>(where) + "` is not determined: write its "
			"type (overflow off)";
	}

	// ---- shifts by huge written amounts: the digit argument ---------

	/// For an atom typed again by type_atom: the amount each shift at the
	/// top of a sum moves by instead of its written one, by the written
	/// one. Empty in a first typing.
	std::map<natural_bits::natural, size_t, natural_bits::order>
		moved_amounts;

	/// Whether @p t is the untyped literal `0`: the value 0, of width 0,
	/// which adds no bit to a sum.
	static bool untyped_zero(tref t) {
		const auto& b = tau::get(t);
		if (!b.is(tau::bf) || b.children_size() != 1) return false;
		const auto& l = b.first_tree();
		if (!l.is(tau::bf_f)) return false;
		const size_t ty = get_effective_ba_type<node>(l.get());
		return !ty || is_untyped<node>(ty);
	}

	/**
	 * @brief The amounts the shifts by written amounts at the top of the
	 * sums of the atom @p a can move by instead, with the truth of the
	 * atom and its typing kept; empty when none moves or the atom has
	 * another shape.
	 *
	 * Each side is read as a sum of summands, through `+` and
	 * parentheses; an untyped `0` is no summand. A summand `u << k` with
	 * a written amount `k` is at level `k`, and so is a product, through
	 * `*` and parentheses, of such a shift and other factors; its
	 * coefficient is `u` times the other factors. Any other summand is at
	 * level 0. Each factor of a coefficient and each summand at level 0
	 * must hold no cast, call or term quantifier and type on its own,
	 * from its annotations and the types known already, at a width of at
	 * least 1 bit; a coefficient is as wide as its factors together. The
	 * widest coefficient or summand at level 0 is `w` bits wide, and `n`
	 * is the most summands a side has.
	 *
	 * The values. Under `overflow off` every value is the exact number,
	 * so a side is `sum_i C_i 2^(k_i)` over its levels, with every `C_i`,
	 * the summands of one level, below `2^(w + n)`. Let `G = w + n + 2`.
	 * Levels closer than `G` form a cluster, which ends below a gap of `G`
	 * or more: all the levels below a cluster sum to less than the power
	 * of 2 of its lowest level, so every side is a number in a mixed radix
	 * whose digits are its clusters, and comparing two sides, by `=`,
	 * `!=`, an order or an interval, compares their digits from the top.
	 * Moving every gap of `G` or more down to `G` keeps each digit and
	 * that order: the atom says the same (natural_bits::moved_levels).
	 *
	 * The typing. A side whose highest level is in a lower cluster than
	 * that of another side is narrower than it, before the move and after
	 * (at most `w + n - 1` bits over its highest level, against at least 1
	 * bit over the lowest level of the higher cluster): a width conflict
	 * either way. Sides whose highest levels share the top cluster are all
	 * wider by the move of that cluster than they are after it, as at
	 * every `+` the operand holding a summand of the top cluster is the
	 * wider one, a product is as wide as its factors together, and an
	 * operand of width 0 stays so: their widths agree after the move
	 * exactly when they agree before it. Everything else keeps its width.
	 * So the atom types after the move exactly when it types before it,
	 * given the room, and its variables take the same types.
	 *
	 * The levels are compared as the numbers they are, past size_t too
	 * (natural_bits). A shift by a moved amount inside a coefficient or a
	 * summand at level 0 would move with it (amounts are moved by their
	 * value): no amount moves then.
	 */
	std::map<natural_bits::natural, size_t, natural_bits::order>
		shift_digits(tref a)
	{
		using natural = natural_bits::natural;
		const std::map<natural, size_t, natural_bits::order> none;
		if (signed_term) return none; // the argument is for unsigned sums
		struct summand {
			std::vector<tref> factors; // of the coefficient, or the summand
			natural level;             // k, or 0
			bool shifted;              // whether at the level of a shift
		};
		std::vector<summand> summands;
		size_t most_on_a_side = 1;
		for (tref side : tau::get(a).children()) {
			size_t count = 0;
			std::vector<tref> todo{ side };
			while (!todo.empty()) {
				poll_limits();
				tref t = todo.back();
				todo.pop_back();
				const auto& b = tau::get(t);
				if (!b.is(tau::bf) || b.children_size() != 1) return none;
				const auto& op = b.first_tree();
				if (op.is(tau::bf_add) || op.is(tau::bf_parenthesis)) {
					for (size_t i = op.children_size(); i-- > 0; )
						todo.push_back(op.child(i));
					continue;
				}
				if (untyped_zero(t)) continue;
				++count;
				// the factors of the summand, and those that are shifts by
				// a written amount
				std::vector<tref> factors, shifts, fs{ t };
				while (!fs.empty()) {
					tref f = fs.back();
					fs.pop_back();
					const auto& fb = tau::get(f);
					if (!fb.is(tau::bf) || fb.children_size() != 1)
						return none;
					const auto& fo = fb.first_tree();
					if (fo.is(tau::bf_mul) || fo.is(tau::bf_parenthesis)) {
						for (size_t i = fo.children_size(); i-- > 0; )
							fs.push_back(fo.child(i));
						continue;
					}
					if (fo.is(tau::bf_shl) && fo.children_size() == 2
						&& literal_level(fo.child(1)))
						shifts.push_back(f);
					else factors.push_back(f);
				}
				if (shifts.size() == 1) {
					const auto& sh = tau::get(shifts[0]).first_tree();
					factors.push_back(sh.child(0));
					summands.push_back({ std::move(factors),
						*literal_level(sh.child(1)), true });
					continue;
				}
				summands.push_back({ { t }, natural{}, false });
			}
			most_on_a_side = std::max(most_on_a_side, count);
		}
		// every factor of a coefficient and every summand at level 0 is a
		// number of a width of its own
		size_t widest = 0;
		std::set<natural, natural_bits::order> levels;
		for (const auto& s : summands) {
			size_t width = 0;
			for (tref f : s.factors) {
				if (tau::get(f).find_top([](tref x) {
					const auto& xt = tau::get(x);
					return xt.is(tau::bf_cast) || xt.is(tau::bf_ref)
						|| xt.is(tau::bf_fall) || xt.is(tau::bf_fex); }))
					return none;
				off_typer alone(resolver, fsyms, st, true);
				auto [typed, ok] = alone.type_term(f, 0);
				(void)typed;
				if (!ok || alone.err || alone.operand_zero) return none;
				const size_t t = alone.segs[alone.find(alone.top_seg)].type;
				auto w = off_width<node>(t);
				if (!w || *w == 0 || !off_arith_type<node>(t)) return none;
				width = off_detail::sat_add(width, *w);
			}
			widest = std::max(widest, width);
			if (s.shifted) levels.insert(s.level);
		}
		const size_t gap_kept = off_detail::sat_add(
			off_detail::sat_add(widest, most_on_a_side), 2);
		auto moved = natural_bits::moved_levels(levels, gap_kept);
		if (moved.empty()) return none;
		for (const auto& s : summands)
			for (tref f : s.factors)
				if (tau::get(f).find_top([&](tref x) {
					const auto& xt = tau::get(x);
					if (!xt.is(tau::bf_shl) || xt.children_size() != 2)
						return false;
					auto k = literal_level(xt.child(1));
					return k && moved.contains(*k); }))
					return none;
		return moved;
	}
};

// Helper used by off_typer::solve: a segment that is only made of zeros.
// (declared out of line to keep the struct readable)

} // namespace idni::tau_lang
