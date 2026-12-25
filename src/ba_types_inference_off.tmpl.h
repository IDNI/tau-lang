// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Term typing, part of infer_ba_types. A segment is a set of positions
// that have one type. A comparison and Boolean operations join positions.
// A cast separates its operand from its result. A shift count is a number
// in its own right. A variable joins its uses within its lexical scope.
//
// Wrapping arithmetic joins the operands and the result. Exact arithmetic
// links separate segments by the operation's width rule (arithmetic_width.h).
// A written zero with no type can then contribute zero bits. We read a whole
// atom or standalone term, propagate its constraints, and only then emit the
// operators with their conversions. The resolver carries what we learned
// about names to other atoms. Unsolved terms can wait for another round.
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
#include <type_traits>
#include <vector>

#include "global_limits.h"
#include "natural_bits.h"
#include "overflow_mode.h"

namespace idni::tau_lang {

/// The signature of a definition: <symbol, offset arity, argument arity>.
using off_signature = std::tuple<size_t, int_t, int_t>;

/// One region of a question. Either mode can need several rounds
/// when the width of a name first becomes known in a later atom.
template <NodeType node>
struct term_typing_state {
	bool wrapping = false;
	/// A shift count can supply an unsigned type, and an operand the
	/// reading of a name beside it, only after the own constraints of the
	/// value and of the name have settled. Propagate that type before
	/// applying the ordinary defaults or reporting a missing type.
	enum phase { first, retry, counts, finish } round = first;
	/// What to try if the unfinished terms learn nothing more this round.
	std::optional<phase> pending;
	/// The parameter types of the definitions known so far.
	std::map<off_signature, std::vector<size_t>> params;
	/// The conjuncts `d != 0` waiting for the formula node of the atom or
	/// predicate call they belong to, by that node's rebuilt tref.
	std::map<tref, trefs> guards;
	/// While off_prelearn runs: the variables a typer has given a new type
	/// are appended to learned_keys, to type the atoms using them again.
	bool log_learned = false;
	trefs learned_keys;
};

namespace off_detail {

/// The value of a written natural number: decimal, `#x...`/`0x...` or
/// `#b...`/`0b...`, in either case; nullopt for anything else; a value past size_t reads
/// as the largest size_t (an amount past any width).
inline std::optional<size_t> numeral(const std::string& s) {
	const auto [v, base] = natural_bits::numeral_digits(s);
	if (v.empty()) return std::nullopt;
	size_t k = 0;
	auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), k, base);
	if (p != v.data() + v.size()) return std::nullopt;
	if (ec == std::errc::result_out_of_range)
		return std::numeric_limits<size_t>::max();
	if (ec != std::errc{}) return std::nullopt;
	return k;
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
		return arithmetic_of<tau>(nt) != arithmetic_op::c_none
			|| t.is(tau::bf_float_op) || t.is(tau::bf_ref);
	}) != nullptr;
}

// A bare call that defines an alias can still turn out to be a term.
template <NodeType node>
bool needs_term_types(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top([](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::bf_cast) || t.is(tau::bf_float_op)
			|| arithmetic_of<tau>(t.get_type()) != arithmetic_op::c_none
			|| t.is(tau::bf_ref)
			|| (t.is(tau::rec_relation) && unwrap_to_ref<node>(t.second()));
	}) != nullptr;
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
		const auto op = arithmetic_of<tau>(xt.get_type());
		return xt.get_ba_type() != 0 && xt.value.ext == 0
			&& op != arithmetic_op::c_none && op != arithmetic_op::c_max;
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
		return arithmetic_of<tau>(t.get_type()) != arithmetic_op::c_none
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

template <NodeType node>
struct term_typer {
	using tau = tree<node>;
	using tt = typename tau::traverser;

	type_scoped_resolver<node>& resolver;
	const std::map<off_signature, size_t>& fsyms;
	term_typing_state<node>& st;
	const bool wrapping = st.wrapping;
	bool function_body = false;
	/// A speculative read of a summand leaves the resolver untouched.
	bool read_only = false;

	term_typer(type_scoped_resolver<node>& r,
		const std::map<off_signature, size_t>& f,
		term_typing_state<node>& s, bool ro = false)
		: resolver(r), fsyms(f), st(s), read_only(ro) {}

	// ---- segments ---------------------------------------------------

	struct seg_t {
		/// 0 (nothing known), a family (`bv`), or a full type.
		size_t type = 0;
		/// The position that supplied the type, for a conflict.
		tref source = nullptr;
		/// Width 0: the zero of whatever it meets.
		bool zero = false;
		/// A leaf of it is not the untyped literal `0`.
		bool nonzero_leaf = false;
		/// A leaf of it is a name, which another comparison can type.
		bool name = false;
		/// A member whose type is not known yet, for the message.
		tref culprit = nullptr;
		/// Neither a cast source nor an exact operand or result can
		/// take the default type.
		bool cast_source = false;
		bool arithmetic = false;
		/// A cast without a width follows the width of its operand.
		bool bare_cast = false;
		/// The operands that compute this segment. A right shift shares
		/// its operand's segment, so it adds no link.
		std::vector<size_t> inputs;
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

	using enum arithmetic_op;
	struct con {
		arithmetic_op k;
		size_t r, a, b, amount;
		int item;
	};
	std::vector<con> cons;
	/// Adds the constraint @p c, and marks the segment it computes.
	void add_con(const con& c) {
		cons.push_back(c);
		for (size_t s : { c.r, c.a, c.b }) segs[find(s)].arithmetic = true;
		if (c.k == c_shr) return;
		auto& inputs = segs[find(c.r)].inputs;
		inputs.push_back(c.a);
		if (c.a != c.b) inputs.push_back(c.b);
	}

	/// The segment of each variable met, by its key (canonize).
	subtree_map<node, size_t> var_seg;
	/// The variables met, for writing their types back.
	std::vector<std::pair<tref, size_t>> var_keys;

	// ---- items: one per term position --------------------------------

	enum ik { i_var, i_const, i_top, i_bottom, i_typed, i_bool, i_arith,
		i_cast, i_call, i_quant };
	struct item {
		ik kind = i_typed;
		tref bf = nullptr;    // the `bf` node of the position
		tref inner = nullptr; // its single child
		size_t nt = 0;        // the kind of the inner node
		size_t seg = 0;
		std::vector<int> ch;  // the items of the operands
		size_t amount = 0;    // a literal shift amount
		bool literal_count = false;
		size_t work = 0;      // the type at which to divide
		/// i_call: the ref, the arguments' items and the fallback item.
		std::vector<int> args;
		int fallback = -1;
		off_signature sig{};
		/// i_quant: the bound variables (bf-less variable nodes).
		trefs bound;
		/// the divisor of / and % (an index in ch), else -1
		int divisor = -1;
	};
	std::vector<item> items;
	/// A cast relates two segments. Names on either side still refer to
	/// the same lexical bindings, including under a term quantifier.
	std::vector<int> casts, shifts;
	std::vector<subtree_map<node, size_t>> bound_segs;
	static constexpr size_t npos = std::numeric_limits<size_t>::max();

	/// The group of @p k when a term quantifier around binds it, else npos.
	size_t bound_seg(tref k) {
		for (auto it = bound_segs.rbegin(); it != bound_segs.rend(); ++it)
			if (auto f = it->find(k); f != it->end()) return f->second;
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
	static bool reads_signed(size_t t) { return has_signed_reading<node>(t); }

	/// The type @p t without its colon, for a message.
	static std::string named(size_t t) { return off_type_name<node>(t); }

	std::optional<std::variant<width_error, inference_error, parse_error>> err;
	void fail(const std::string& m) { if (!err) err = width_error{m}; }

	/// Unifies the segment @p s with the type @p t; a conflict is an
	/// error, worded by @p what.
	void set_type(size_t s, size_t t, tref what) {
		if (!t || is_untyped<node>(t)) return;
		auto& group = segs[find(s)];
		if (group.type) {
			auto u = unify<node>(group.type, t);
			if (!u.has_value()) {
				// Two operands can meet through a cast. Two annotations
				// of the same name must agree at the binding.
				tref other = group.source && is_typeable<node>(group.source)
					? canonize<node>(group.source) : nullptr;
				if (other && tau::get(other).is(tau::variable)
					&& tau::subtree_equals(other, canonize<node>(what)))
					other = nullptr;
				if (!err) err = inference_error{what, group.type, t,
					std::move(u).report(), other};
				return;
			}
			t = u.value();
		}
		if (group.type != t) group.source = what;
		group.type = t;
	}

	void merge(size_t a, size_t b, tref what) {
		a = find(a), b = find(b);
		if (a == b) return;
		up[b] = a;
		segs[a].zero = segs[a].zero && segs[b].zero;
		segs[a].nonzero_leaf = segs[a].nonzero_leaf || segs[b].nonzero_leaf;
		segs[a].name |= segs[b].name;
		segs[a].cast_source |= segs[b].cast_source;
		segs[a].arithmetic |= segs[b].arithmetic;
		segs[a].bare_cast |= segs[b].bare_cast;
		auto& inputs = segs[a].inputs;
		const auto& other = segs[b].inputs;
		inputs.insert(inputs.end(), other.begin(), other.end());
		if (!segs[a].culprit) segs[a].culprit = segs[b].culprit;
		// The occurrence joining the segments is where their types
		// must agree. Keep the earlier source when inheriting a type.
		set_type(a, segs[b].type, !segs[a].type && segs[b].source
			? segs[b].source : what);
	}

	// ---- reading the term ------------------------------------------

	/// The canonical key of the variable node @p v.
	static tref key_of(tref v) { return canonize<node>(v); }

	/// Read the literal at this position. Widths and divisors need only a
	/// machine word, while comparing shift levels needs every digit.
	template<class N>
	std::optional<N> literal(tref bfn, std::optional<N> (*number)(const std::string&)) {
		const auto& b = tau::get(bfn);
		if (!b.is(tau::bf) || b.children_size() != 1) return std::nullopt;
		const auto& l = b.first_tree();
		if (l.is(tau::bf_f)) return N{};
		if (l.is(tau::bf_t)) {
			// a typed 1 is all ones of its width
			auto w = off_width<node>(get_effective_ba_type<node>(l.get()));
			if (!w) return std::nullopt;
			if constexpr (std::is_same_v<N, size_t>)
				return *w >= std::numeric_limits<size_t>::digits
					? std::numeric_limits<size_t>::max() : (size_t{1} << *w) - 1;
			else return natural_bits::all_ones(*w);
		}
		if (!l.is(tau::ba_constant)) return std::nullopt;
		if (l.data() == 0) {
			if (tref src = tt(l.get()) | tau::source | tt::ref; src)
				return number(tau::get(src).get_string());
			if (l.has_child()) return number(l.first_tree().get_string());
			return std::nullopt;
		}
		std::stringstream ss;
		ss << l.get_ba_constant();
		return number(ss.str());
	}

	std::optional<size_t> literal_amount(tref bfn) {
		return literal(bfn, off_detail::numeral);
	}

	/// The natural number written as the count, of any size.
	std::optional<natural_bits::natural> literal_level(tref bfn) {
		return literal(bfn, natural_bits::of_numeral);
	}

	/// A written shift amount with a type must be a value of that type,
	/// and of an algebra with arithmetic.
	bool amount_well_typed(tref bfn) {
		const auto& l = tau::get(bfn).first_tree();
		size_t own = get_effective_ba_type<node>(l.get());
		if (!own || is_untyped<node>(own)) return true;
		if (bad_annotation(own, l.get())) return false;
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
		auto parsed = constant_read_with_hooks<node>(
			l.first_tree().get_string_id(), own);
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

	/// Check an annotation before emitting a typed leaf drops its spelling.
	/// A type id names the same family and parameters in every segment.
	bool bad_annotation(size_t t, tref where) {
		if (!t) return false;
		enum status : unsigned char { unseen, valid, unknown, bad_width };
		static std::vector<status> known;
		if (t >= known.size()) known.resize(t + 1, unseen);
		if (known[t] == unseen)
			known[t] = !pack_owns_ba_type<node>(t) ? unknown
				: off_bad_width<node>(t) ? bad_width : valid;
		if (known[t] == valid) return false;
		if (known[t] == unknown) {
			if (!err) err = parse_error{ .element = canonize<node>(where),
				.type_id = t, .unknown_type = true };
			return true;
		}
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
		const size_t segs_depth = bound_segs.size();
		auto abort = [&] {
			frames.clear();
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
		case tau::bf_div: case tau::bf_mod:
			if (f.next == 0) return ++f.next, std::pair{ in.child(0), f.a };
			if (f.next == 1) return ++f.next, std::pair{ in.child(1), f.b };
			return std::nullopt;
		case tau::bf_cast: case tau::bf_shr: case tau::bf_shl:
			if (f.next == 0) return ++f.next, std::pair{ in.child(0), f.a };
			if (f.next == 1 && wrapping && !in.is(tau::bf_cast))
				return ++f.next, std::pair{ in.child(1), f.b };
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
					fail("unexpected argument " + off_str<node>(a));
					return std::nullopt;
				}
				// A parameter can supply a literal even at a fixed point.
				// A free name there takes only the type of the call.
				if (!segs[find(s)].type && f.ps && i < f.ps->size()
					&& types_its_argument<node>((*f.ps)[i])
					&& is_untyped_constant_argument<node>(a))
					set_type(s, (*f.ps)[i], a);
				if (!wrapping && !f.ps && !has_ba_type<node>(ref)
					&& !second_order::is_application<node>(ref)
					&& !second_order::is_operator_call<node>(ref))
					return std::pair{ at.first(), new_seg() };
				if (!wrapping && f.ps && resolved(s)) {
					// Keep the parameter position for a width diagnostic.
					const size_t as = new_seg();
					param_of[as] = { f.it.sig, a };
					set_type(as, segs[find(s)].type, a);
					return std::pair{ at.first(), as };
				}
				return std::pair{ at.first(), s };
			}
			if (f.fallback_done) return std::nullopt;
			f.fallback_done = true;
			tref fb = tt(ref) | tau::fp_fallback | tt::first | tt::ref;
			if (!fb) return std::nullopt;
			if (tau::get(fb).is(tau::wff))
				fail("the fallback of the fixed point call does not have "
					"the type of the call: `" + off_str<node>(fb) + "` is a formula");
			if (tau::get(fb).is(tau::bf) || tau::get(fb).is(tau::ref)) {
				if (!wrapping && tau::get(fb).find_top([](tref x) {
					return tau::get(x).is(tau::bf_div)
						|| tau::get(x).is(tau::bf_mod); }))
				{
					fail("a fallback that divides is not supported "
						"under overflow off yet: "
						+ off_str<node>(fb));
					return std::nullopt;
				}
				f.in_fallback = true;
				return std::pair{ as_term(fb), new_seg() };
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
		case tau::bf_max: case tau::bf_sub:
		case tau::bf_div: case tau::bf_mod: {
			if (wrapping) return add_item(std::move(it));
			if (nt == tau::bf_div || nt == tau::bf_mod) it.divisor = 1;
			int self = add_item(std::move(it));
			add_con({ arithmetic_of<tau>(nt), s, f.a, f.b, 0, self });
			return self;
		}
		case tau::bf_shr: case tau::bf_shl: {
			if (wrapping) {
				const int self = add_item(std::move(it));
				shifts.push_back(self);
				return self;
			}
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
			// a shift at the top of a sum of the atom typed again by the
			// digit argument (shift_digits) moves by its new amount
			if (nt == tau::bf_shl && !moved_amounts.empty())
				if (auto level = literal_level(in.child(1)); level)
					if (auto m = moved_amounts.find(*level);
						m != moved_amounts.end())
						k = m->second;
			it.amount = *k;
			int self = add_item(std::move(it));
			add_con({ arithmetic_of<tau>(nt), s, a, a, *k, self });
			return self;
		}
		case tau::bf_cast: {
			const size_t ct = in.get_ba_type();
			if (bad_annotation(ct, it.bf)) return -1;
			set_type(s, ct, it.bf);
			if (ct && !type_needs_param<node>(ct))
				segs[find(s)].nonzero_leaf = true;
			else segs[find(s)].bare_cast = true;
			const int i = add_item(std::move(it));
			// Exact casts keep the width of a known source. In wrapping
			// mode the rest of the expression can still supply a width.
			if (!wrapping && resolved(f.a)) cast_step(i);
			else casts.push_back(i);
			return i;
		}
		case tau::bf_ref: {
			if (it.fallback >= 0) {
				const auto& fb = itm(it.fallback);
				const size_t rt = segs[find(s)].type, ft = segs[find(fb.seg)].type;
				merge(s, fb.seg, fb.bf);
				if (err && !wrapping)
					err = width_error{ "the fallback `" + off_str<node>(fb.bf)
						+ "` has type " + off_type_name<node>(ft)
						+ ", but the function has type " + off_type_name<node>(rt) };
			}
			return add_item(std::move(it));
		}
		case tau::bf_fall: case tau::bf_fex:
			bound_segs.pop_back();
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
			fail("unexpected term " + off_str<node>(bfn));
			return -1;
		}
		tref inner = b.first();
		const auto& in = tau::get(inner);
		const size_t nt = in.get_type();
		item it;
		it.bf = bfn, it.inner = inner, it.nt = nt, it.seg = s;
		auto is_arith = arithmetic_of<tau>(nt) != c_none;
		// an operator typed by an earlier inference keeps its type: it
		// was typed by the rule of the mode it was written in
		if ((is_arith || nt == tau::bf_and || nt == tau::bf_or
			|| nt == tau::bf_xor || nt == tau::bf_neg
			|| nt == tau::bf_nand || nt == tau::bf_nor
			|| nt == tau::bf_xnor || nt == tau::bf_fall
			|| nt == tau::bf_float_op || nt == tau::bf_fex)
			&& in.get_ba_type() && !type_needs_param<node>(in.get_ba_type()))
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
			if (bad_annotation(own, inner)) return -1;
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
			if (auto f = var_seg.find(k); f != var_seg.end()) {
				if (segs[find(s)].cast_source) {
					set_type(s, own, k);
					merge(s, f->second, k);
					return add_item(std::move(it));
				}
				merge(f->second, s, inner);
			} else {
				var_seg.emplace(k, s);
				var_keys.emplace_back(k, s);
				segs[find(s)].name = true;
				size_t known = resolver.type_id_of(k);
				if (known && !is_untyped<node>(known))
					set_type(s, known, k);
			}
			if (own) set_type(s, own, segs[find(s)].cast_source ? k : inner);
			return add_item(std::move(it));
		}
		case tau::ba_constant: {
			it.kind = i_const;
			size_t own = get_effective_ba_type<node>(inner);
			if (bad_annotation(own, inner)) return -1;
			// A zero-width expression can vanish during emission. A
			// written literal must still fit its own type.
			if (own && !type_needs_param<node>(own) && !in.data()) {
				auto value = read_constant_as<node>(inner, own);
				if (auto bad = std::get_if<parse_error>(&value)) {
					err = *bad;
					return -1;
				}
				it.inner = std::get<tref>(value);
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
			if (bad_annotation(own, inner)) return -1;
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
		case tau::bf_max: case tau::bf_sub:
		case tau::bf_div: case tau::bf_mod:
		case tau::bf_shr: case tau::bf_shl: {
			it.kind = i_arith;
			if (wrapping)
				return push_frame(std::move(it), s,
					separate_operand<tau>(nt, 1) ? new_seg() : s);
			if (nt == tau::bf_shr || nt == tau::bf_shl)
				return push_frame(std::move(it), nt == tau::bf_shl ? new_seg() : s);
			const size_t a = new_seg(), b = new_seg();
			return push_frame(std::move(it), a, b);
		}
		case tau::bf_cast: {
			it.kind = i_cast;
			const size_t source = new_seg();
			segs[source].cast_source = true;
			return push_frame(std::move(it), source);
		}
		case tau::bf_ref: {
			it.kind = i_call;
			tref ref = in.first();
			it.sig = get_function_signature<node>(ref);
			segs[find(s)].nonzero_leaf = true;
			set_type(s, declared_function_type(fsyms, it.sig), bfn);
			// A written result type must agree with the declaration
			// even when the call is itself the source of a conversion.
			const size_t own = get_effective_ba_type<node>(ref);
			if (bad_annotation(own, ref)) return -1;
			set_type(s, own, ref);
			set_type(s, in.get_ba_type(), bfn);
			if (!segs[find(s)].type && !segs[find(s)].culprit)
				segs[find(s)].culprit = bfn;
			auto p = find_called(st.params, it.sig);
			const auto* ps = p == st.params.end() ? nullptr : &p->second;
			// the arguments, then the fallback (read_next)
			return push_frame(std::move(it), 0, 0, ps);
		}
		case tau::bf_fall: case tau::bf_fex: {
			it.kind = i_quant;
			subtree_map<node, size_t> bound_map;
			const size_t n_ch = in.children_size();
			for (size_t i = 0; i + 1 < n_ch; ++i)
				for (tref v : tau::get(in.child(i)).select_all_until(
						is<node, tau::variable>, is<node, tau::offset>))
				{
					it.bound.push_back(v);
					// a term quantifier ranges over the type of its body
					tref k = key_of(v);
					size_t own = get_effective_ba_type<node>(v);
					if (bad_annotation(own, v)) return -1;
					bound_map[k] = s;
					set_type(s, own, v);
				}
			// popped when the body is read (read_finish)
			bound_segs.push_back(std::move(bound_map));
			return push_frame(std::move(it));
		}
		default:
			fail("`" + off_str<node>(bfn) + "` is not supported under "
				"this arithmetic mode");
			return -1;
		}
	}

	/// The type of a cast to the bare family @p ct of an operand of type
	/// @p ot: as wide as the operand, whose bits it keeps.
	size_t bare_cast_type(size_t ct, size_t ot) {
		if (!ct || !ot) return ot;
		if (const auto w = off_width<node>(ot))
			return pack_type_with_width<node>(ct,
				static_cast<unsigned short>(*w)).value_or(ct);
		auto u = unify<node>(ct, ot);
		if (u.has_value()) return u.value();
		note_pending_failure(std::move(u));
		return ct;
	}

	/// A call argument's segment and the parameter it must match.
	struct param_req { off_signature sig; tref arg; };
	std::map<size_t, param_req> param_of;

	/// The target participates in the enclosing expression. Only a cast
	/// written without a width can take its width from the source.
	bool cast_step(int i) {
		const auto& it = itm(i);
		const size_t src = find(itm(it.ch[0]).seg), dst = find(it.seg);
		const size_t ct = tau::get(it.inner).get_ba_type();
		const auto& a = segs[src];
		const auto& b = segs[dst];
		const size_t target = b.type;
		if (wrapping && resolved(dst) && !resolved(src)
			&& !produced(src) && (!a.nonzero_leaf || a.type))
		{
			set_type(src, target, itm(it.ch[0]).bf);
			return resolved(src);
		}
		if (!wrapping && !a.type && target && !a.nonzero_leaf)
			return give_family(target, src, true);
		if (!resolved(src)) return false;
		if (target && a.type && !a.zero && pack_owner_index<node>(a.type)
			!= pack_owner_index<node>(target)) {
			if (wrapping && !top_bf && !resolved(dst)) return false;
			if (!err) err = inference_error{itm(it.ch[0]).bf,
				family_of(target), a.type};
			return false;
		}
		if (ct && !type_needs_param<node>(ct)) return false;
		// bits takes its width from the value. frombits needs an
		// actual floating-point format, which a bit count cannot give.
		if (tau::get(it.inner).value.data == cast_bits
			&& !pack_ends_order<node>(ct)) return false;
		if (wrapping && top_bf != it.bf && resolved(dst)
			&& tau::get(it.inner).value.data != cast_bits) return false;
		if (a.zero) {
			if (resolved(dst) || b.nonzero_leaf) return false;
			segs[dst].zero = true;
			return true;
		}
		set_type(dst, bare_cast_type(ct, a.type), it.bf);
		return target != b.type;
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

	/// The segment of the top of the scope: an atom's sides.
	size_t top_seg = 0;
	/// The atom being typed, for the message of a width conflict.
	tref atom = nullptr;

	/// The computed result disagrees with its position. Give widths when
	/// only the width differs, and types when the readings differ too.
	void result_conflict(size_t s, size_t computed, size_t have, tref term) {
		DBG(assert(s == find(s) && have == segs[s].type);)
		const bool mixed = reads_signed(computed) != reads_signed(have);
		auto bits = [](size_t t) { return off_width<node>(t).value_or(0); };
		auto describe = [&](size_t t) {
			return mixed ? named(t) : std::to_string(bits(t));
		};
		const std::string what = mixed ? "type" : "width";
		if (atom && s == find(top_seg)) {
			const auto sides = tau::get(atom).get_children();
			if (std::ranges::find(sides, term) != sides.end()
				&& bits(computed) && bits(have) && (!mixed || sides.size() == 2))
			{
				auto type = [&](size_t i) { return sides[i] == term ? computed : have; };
				std::string msg = "the sides of `" + off_str<node>(atom)
					+ "` have " + what + "s " + describe(type(0));
				for (size_t i = 1; i < sides.size(); ++i)
					msg += (i + 1 == sides.size() ? " and " : ", ") + describe(type(i));
				if (sides.size() == 2) msg += comparison_casts(type(0), type(1));
				fail(msg + ".");
				return;
			}
		}
		if (!mixed) for (const auto& [ps, req] : param_of)
			if (find(ps) == s) {
				fail("the argument `" + off_str<node>(
					tau::get(req.arg).first()) + "` has width "
					+ describe(computed) + ", but the parameter of "
					+ sym_name(req.sig) + " has width "
					+ describe(have) + ": cast the argument");
				return;
			}
		fail("`" + off_str<node>(term) + "` has " + what + " " + describe(computed)
			+ ", but its position needs " + what + " " + describe(have)
			+ ": a " + what + " changes only at a cast you write");
	}

	/// Compare modulo the narrower width, or at a type holding both numbers.
	std::string comparison_casts(size_t left, size_t right) {
		const size_t lw = *off_width<node>(left), rw = *off_width<node>(right);
		const size_t low = lw <= rw ? left : right;
		const bool mixed = reads_signed(left) != reads_signed(right);
		const auto wide = comparison_type<node>(left, right);
		auto at = [&](size_t i, size_t type, size_t to) {
			const auto& side = tau::get(atom)[i];
			const std::string text = off_str<node>(side.get());
			if (type == to) return text;
			// A cast binds tighter than an operator. Parenthesize the
			// whole expression, even when only its first operand is typed.
			const bool single = side.is(tau::bf) && side.children_size() == 1
				&& (is_typeable<node>(side.first()) || side.child_is(tau::bf_ref)
					|| side.child_is(tau::bf_cast));
			return "(" + named(to) + ") "
				+ (single && !mixed && to != low ? text : "(" + text + ")");
		};
		auto compare = [&](size_t to) {
			return at(0, left, to) + " " + atom_op_str() + " " + at(1, right, to);
		};
		std::string msg = ".\n  Write `" + compare(low)
			+ "` to compare modulo 2^" + std::to_string(std::min(lw, rw));
		if (wide) msg += ", or `" + compare(*wide) + "` to compare exactly";
		return msg;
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

	/// Settle the readings and the known widths first. Narrow the rest
	/// together, committing only widths with one possible value. A single
	/// remaining variable can occur on both sides of the comparison.
	void solve() {
		propagate();
		if (err || wrapping) return;
		std::vector<size_t> free;
		for (size_t g = 0; g < segs.size(); ++g)
			if (find(g) == g && segs[g].nonzero_leaf && !produced(g)
				&& !resolved(g) && off_arith_type<node>(segs[g].type))
				free.push_back(g);
		if (free.empty()) return;
		std::vector<size_t> lo(segs.size()), hi(segs.size());
		if (!width_bounds(lo, hi, free.size() == 1)) return;
		std::optional<size_t> last;
		bool several = false;
		for (size_t g : free) {
			if (lo[g] == hi[g]) {
				auto t = pack_type_with_width<node>(segs[g].type,
					static_cast<unsigned short>(lo[g]));
				if (t) segs[g].type = *t;
			} else {
				if (last) several = true;
				last = g;
			}
		}
		propagate();
		if (!err && last && !several)
			solve_one(*last, lo[*last], hi[*last]);
	}

	/// The search for the width of @p g, the one free group left.
	void solve_one(size_t g, size_t low, size_t high) {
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
			if (c.k == c_shl)
				bound = off_detail::sat_add(bound, c.amount);
			// At most a carry, a sign bit and a promotion per operation.
			bound = off_detail::sat_add(bound, 3);
			if (c.k == c_shr) continue;
			operand(c.a);
			// a shift has one operand, written twice
			if (c.k != c_shl) operand(c.b);
		}
		const size_t cap = std::min(high, bound);
		std::optional<size_t> found;
		size_t count = 0;
		const auto saved_up = up;
		const auto saved_segs = segs;
		for (size_t w = low; w <= cap && count < 2; ++w) {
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
		if (count != 1) return;
		segs[g].type = *pack_type_with_width<node>(fam,
			static_cast<unsigned short>(*found));
		propagate();
	}

	/// The same width rule is used in both directions. At the endpoints
	/// of the operand ranges it bounds the result. With a result range,
	/// find the first and last operand widths that can still fit.
	bool width_bounds(std::vector<size_t>& lo, std::vector<size_t>& hi,
			bool one_free) {
		const size_t n = segs.size();
		for (size_t g = 0; g < n; ++g) {
			if (find(g) != g) continue;
			if (auto w = width(g)) lo[g] = hi[g] = *w;
			else if (off_arith_type<node>(segs[g].type)) {
				lo[g] = segs[g].nonzero_leaf ? 1 : 0;
				hi[g] = pack_type_max_width<node>(segs[g].type);
			}
		}
		// the constraints each root is a member of, and the work list
		std::vector<std::vector<size_t>> of(n);
		std::vector<size_t> work;
		std::vector<char> queued(cons.size(), 0);
		for (size_t i = 0; i < cons.size(); ++i) {
			const auto& c = cons[i];
			const size_t t = segs[find(c.r)].type;
			if (c.k == c_shr || !t || pack_keeps_type<node>(t)
				|| !segs[find(c.a)].type || !segs[find(c.b)].type)
				continue;
			for (size_t x : { find(c.r), find(c.a), find(c.b) })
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
		while (!work.empty()) {
			poll_limits();
			const size_t i = work.back();
			work.pop_back();
			queued[i] = 0;
			const auto& c = cons[i];
			const size_t r = find(c.r), a = find(c.a), b = find(c.b);
			const bool sa = reads_signed(segs[a].type);
			const bool sb = reads_signed(segs[b].type);
			auto result = [&](size_t x, size_t y) {
				return exact_width(c.k, { x, sa }, { y, sb }, c.amount).result.width;
			};
			const size_t least = result(lo[a], lo[b]);
			lower(r, least);
			if (least) upper(r, result(hi[a], hi[b]));
			// Bound each operand position separately while the result
			// is a range. A fixed result or a single unknown lets us
			// check repeated occurrences together.
			const bool together = one_free || lo[r] == hi[r];
			for (int i = 0; i < 2; ++i) {
				if (i && a == b && together) break;
				const size_t x = i ? b : a;
				if (lo[x] == hi[x]) continue;
				auto at = [&](size_t w, const std::vector<size_t>& rest) {
					if (together && a == b) return result(w, w);
					return i ? result(rest[a], w) : result(w, rest[b]);
				};
				auto widths = std::views::iota(size_t{ 0 }, hi[x] + 1);
				auto end = std::ranges::partition_point(widths, [&](size_t w) {
					return at(w, lo) <= hi[r];
				});
				if (end == widths.begin()) return false;
				const size_t max = end[-1];
				if (max == 0 && segs[x].nonzero_leaf && !resolved(x)) {
					const auto& term = itm(c.item);
					const auto& operand = itm(term.ch[x == a ? 0 : 1]);
					fail("no positive width fits `" + off_str<node>(operand.bf)
						+ "` in `" + off_str<node>(term.bf)
						+ "`. The operation requires width 0");
					return false;
				}
				upper(x, max);
				if (lo[x] > hi[x]) return false;
				if (least && lo[r]) {
					auto first = std::ranges::partition_point(widths, [&](size_t w) {
						return at(w, hi) < lo[r];
					});
					if (first == widths.end()) return false;
					lower(x, *first);
				}
			}
			for (size_t x : { r, a, b }) if (lo[x] > hi[x]) return false;
		}
		return true;
	}

	// An unsigned shift uses a count of its type. A signed shift takes
	// a natural numeral or a separately typed unsigned value. Look at the
	// count before inserting any conversion that could hide its reading.
	bool shift_step(int i) {
		auto& it = itm(i);
		const auto& k = itm(it.ch[1]);
		const size_t t = type_of(i), own = type_of(it.ch[1]);
		if (reads_signed(own) && !it.literal_count) {
			fail(signed_amount_message<node>(k.bf));
			return false;
		}
		if (!t && st.round < st.counts) return false;
		if (!reads_signed(t)) {
			if (find(it.seg) == find(k.seg)) return false;
			merge(it.seg, k.seg, k.inner);
			return true;
		}
		if (!resolved(it.seg)) return false;
		if (resolved(k.seg)) {
			if (pack_owner_index<node>(t) != pack_owner_index<node>(own))
				set_type(k.seg, t, k.inner);
			return false;
		}
		// A bare top is an algebra element. Use the algebra's
		// explanation of how to write the number one.
		if (k.kind == i_top && !own) {
			auto why = pack_bare_one_refusal<node>(t);
			if (!why.empty()) { fail(why); return false; }
		}
		if (auto n = literal_amount(k.bf); n && !own) {
			it.literal_count = true;
			it.amount = std::min(*n, off_width<node>(t).value_or(*n));
			set_type(k.seg, t, k.inner);
			return true;
		}
		// A later comparison can still type the count itself.
		if (st.round == st.finish) fail(signed_amount_message<node>(k.bf));
		return false;
	}

	void propagate() {
		bool changed = true;
		while (changed && !err) {
			changed = false;
			poll_limits();
			for (int i : casts) {
				poll_limits();
				changed |= cast_step(i);
			}
			for (int i : shifts) changed |= shift_step(i);
			if (wrapping) continue;
			for (const auto& c : cons) {
				poll_limits();
				if (err) return;
				changed |= step(c);
			}
			if (!changed && !err) {
				// a segment of nothing but untyped zeros is width 0,
				// once its family is known to have arithmetic
				for (size_t s = 0; s < segs.size(); ++s) {
					if (find(s) != s || resolved(s)) continue;
					if (segs[s].nonzero_leaf) continue;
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
		if (w == 0) {
			if (!segs[s].type) segs[s].type = family_of(like);
			if (resolved(s) || segs[s].nonzero_leaf)
				return false;
			segs[s].zero = true;
			return true;
		}
		if (!width_exists(like, w, itm(c.item).bf)) return false;
		const auto t = pack_type_of_reading<node>(like, sgn,
			static_cast<unsigned short>(w));
		if (!t) return false;
		const size_t have = segs[s].type;
		if (have == *t) return false;
		if (!have || (type_needs_param<node>(have)
			&& reads_signed(have) == sgn))
				return segs[s].type = *t, segs[s].zero = false, true;
		result_conflict(s, *t, have, itm(c.item).bf);
		return false;
	}

	/// Pass a family to untyped leaves. Intermediate results take
	/// their reading from the operator that produces them.
	/// A cast may supply a family only to a source made entirely of
	/// untyped zeros. In (f16) (0 / x), x gives the zero its family.
	/// A name below another operator can be the unsigned operand of a
	/// signed result, so its reading is a guess then too.
	bool give_family(size_t like, size_t to, bool zeros_only = false,
			bool guess = false) {
		if (!like || segs[to].type) return false;
		const size_t family = family_of(like);
		if (!family) return false;
		std::vector<size_t> todo{to}, leaves;
		std::set<size_t> seen;
		while (!todo.empty()) {
			poll_limits();
			const size_t x = find(todo.back());
			todo.pop_back();
			const auto& group = segs[x];
			if (zeros_only && (group.type || group.nonzero_leaf)) return false;
			if (group.type) continue;
			if (!produced(x)) leaves.push_back(x);
			else if (seen.insert(x).second)
				todo.insert(todo.end(), group.inputs.begin(), group.inputs.end());
		}
		for (size_t x : leaves) {
			segs[x].type = family;
			guessed |= segs[x].name && (guess
				|| (x != find(to) && reads_signed(family)));
		}
		return !leaves.empty();
	}

	/// The family, then the widths, of this operation. Information flows
	/// back to the operands only where the result determines it.
	bool step(const con& c) {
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
		if (c.k == c_shr) return false;
		// In a function the declared result also types a bare operand.
		// A cast or an operator supplies its own width.
		if (function_body && resolved(r))
			for (size_t x : { a, b })
				if (!segs[x].type && !produced(x))
					set_type(x, segs[r].type, itm(c.item).bf);
		// What the result says of an open operand (README, Signed results):
		// an unsigned one has unsigned operands, and a signed sum, product,
		// quotient or remainder a signed one, which beside an unsigned one
		// is the open one. A difference is signed whatever they are.
		// Otherwise it reads like the operand beside it: known where the
		// two have one reading, a guess elsewhere.
		const size_t t = segs[r].type;
		const bool one_reading = c.k == c_shl || c.k == c_max;
		auto unsigned_beside = [&](size_t x) {
			return c.k != c_sub && segs[x].type && !reads_signed(segs[x].type);
		};
		const bool of_result = one_reading || !reads_signed(t);
		bool changed = false;
		if (of_result || unsigned_beside(b)) changed |= give_family(t, a);
		if (of_result || unsigned_beside(a)) changed |= give_family(t, b);
		changed |= give_family(segs[a].type, b, false, !one_reading);
		changed |= give_family(segs[b].type, a, false, !one_reading);
		const auto wa = width(a), wb = width(b);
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
			const auto plan = exact_width(c.k, { *wa, sa }, { *wb, sb },
				c.amount);
			changed |= set_result(r, plan.result.is_signed,
				plan.result.width, like, c);
			// A quotient or remainder can need more bits to hold an
			// operand than to return its result.
			auto& it = itm(c.item);
			it.work = 0;
			if (!err && plan.work > width(r).value_or(0) && !segs[r].zero) {
				if (!width_exists(like, plan.work, it.bf)) return false;
				it.work = pack_type_with_width<node>(segs[r].type,
					static_cast<unsigned short>(plan.work)).value_or(0);
			}
			return changed;
		}
		if (!segs[r].type && sa == sb && c.k != c_sub
			&& segs[a].type && segs[b].type) {
			segs[r].type = family_of(segs[a].type);
			changed = true;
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

	/// Whether segment @p s is the result of a constraint (its width then
	/// comes from that constraint, not from being all zeros).
	bool produced(size_t s) {
		const auto& group = segs[find(s)];
		return group.bare_cast || !group.inputs.empty();
	}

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
			auto value = read_constant_as<node>(it.inner, t);
			if (auto bad = std::get_if<parse_error>(&value)) err = *bad;
			else e = wrap(std::get<tref>(value), t);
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
		case i_arith: return plan_arith(f, e);
		case i_cast: {
			const int c = it.ch[0];
			f.stop = true;
			f.reqs.push_back({ c, zero_of(c), t });
			return false;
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

	/// The quantifier @p it, of type @p t, has a value where its body has
	/// one at every value of its variables: it is the join or the meet of
	/// all of them. So each condition of the body, those of guards_out from
	/// @p first on, is asked for all values of the variables it reads, and
	/// leaves the quantifier without them.
	void close_guards(const item& it, size_t t, size_t first) {
		for (size_t i = first; i < guards_out.size(); ++i)
			for (auto v = it.bound.rbegin(); v != it.bound.rend(); ++v)
				guards_out[i] = condition_under_binder<node>(
					update_tref<node>(*v, t), guards_out[i]);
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
		case i_cast: {
			tref op = f.got[0];
			if (!wrapping && tau::get(it.inner).value.data == cast_written)
				if (tref guard = pack_cast_guard<node>(op, t); guard) {
					if (function_body)
						return wrap(tau::get(node(tau::bf_cast,
							cast_partial, 1, t), op), t);
					partial_cast = true;
					guards_out.push_back(guard);
				}
			return written_cast(it.inner, op, t);
		}
		case i_arith: return close_arith(f);
		case i_call: return close_call(f);
		default: break;
		}
		return nullptr;
	}

	/// Build operands at the working type chosen during inference.
	bool plan_arith(emit_frame& f, tref& e) {
		item& it = itm(f.i);
		const size_t t = type_of(f.i);
		if (wrapping) {
			if (it.nt == tau::bf_div) {
				auto q = quotient_as_constant<node>(it.inner, t);
				if (auto bad = std::get_if<parse_error>(&q)) {
					err = *bad;
					return true;
				}
				if (tref c = std::get<tref>(q)) {
					e = wrap(c, t);
					return true;
				}
			}
			f.stop = true;
			f.reqs.push_back({ it.ch[0], false, 0 });
			if (!it.literal_count) f.reqs.push_back({ it.ch[1], false, 0 });
			return false;
		}
		f.mt = it.work ? it.work : t;
		f.stop = true;
		if (it.nt == tau::bf_shr && !pack_keeps_type<node>(t)) {
			const size_t w = width(it.seg).value_or(0);
			if (reads_signed(t) && w) it.amount = std::min(it.amount, w - 1);
			else if (it.amount >= w) {
				// All bits shift out. Keep the operand's conditions.
				f.mt = 0;
				if (!zero_of(it.ch[0]))
					f.reqs.push_back({ it.ch[0], false, 0 });
				return false;
			}
		}
		for (int child : it.ch) f.reqs.push_back({ child, true, f.mt });
		return false;
	}

	tref close_arith(emit_frame& f) {
		const auto& it = itm(f.i);
		const size_t t = type_of(f.i);
		if (wrapping) {
			if (it.literal_count) {
				tref k = amount_at(it.amount, t);
				if (!k) return nullptr;
				f.got.push_back(k);
			} else if (size_t own = type_of(it.ch[1]); own != t) {
				// Discarding high count bits can turn a large shift into
				// a small one. Saturate before converting to the value type.
				tref k = f.got[1];
				const size_t w = pack_modular_width<node>(t);
				if (pack_modular_width<node>(own) > w) {
					tref limit = amount_at(w, own);
					if (!limit) return nullptr;
					k = wrap(tau::get_typed(tau::bf_min, { k, limit }, own), own);
				}
				f.got[1] = wrap(tau::get_typed(tau::bf_cast, k, t), t);
			}
			return wrap(retyped(it.inner, f.got, t), t);
		}
		const bool shift = it.nt == tau::bf_shl || it.nt == tau::bf_shr;
		if (pack_keeps_type<node>(t)) {
			// The lowering reports a shift of such a type.
			if (shift) f.got.push_back(tau::get(it.inner).second());
			return wrap(retyped(it.inner, f.got, t), t);
		}
		if (!f.mt) {
			if (zero_of(it.ch[0])) zero_guards(it.ch[0]);
			return wrap(tau::get(node::ba_typed(tau::bf_f, t)), t);
		}
		if (shift) {
			tref k = amount_at(it.amount, f.mt);
			if (!k) return nullptr;
			f.got.push_back(k);
		}
		if (it.divisor >= 0) add_guard(it.ch[1], f.got[1], f.mt);
		tref op = wrap(exact(it.nt, f.got, f.mt), f.mt);
		return f.mt == t ? op : cast_to(op, t);
	}

	/// A term of width 0 is built as the zero, but a division in it still
	/// has no value when its divisor is 0.
	void zero_guards(int i) {
		if (i < 0) return;
		const item& it = itm(i);
		const size_t first = guards_out.size();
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
		for (int c : it.ch) if (c >= 0 && c != built) zero_guards(c);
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
		// The count is unsigned even when stored at a signed working type.
		const auto bits = natural_bits::of_size(k);
		const auto text = reads_signed(t) && bits.size() == off_width<node>(t)
			? "#b" + bits : std::to_string(k);
		auto parsed = constant_read_with_hooks<node>(dict(text), t);
		if (!parsed.has_value() || !parsed.value()) {
			note_pending_failure(std::move(parsed));
			fail("the shift amount " + std::to_string(k)
				+ " does not fit " + off_type_name<node>(t));
			return nullptr;
		}
		return wrap(parsed.value(), t);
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
	/// An unsolved position for which defaults cannot supply a type.
	bool missing_width = false;
	/// The reading of a name was taken from the operand beside it.
	bool guessed = false;
	/// What rests on a guess waits for the other uses of the name.
	bool waits() const { return guessed && st.round < st.counts; }

	// All links and names are known before the first operand is rebuilt.
	bool finish_types() {
		solve();
		if (err) {
			if (waits()) err.reset();
			return false;
		}
		bool complete = true;
		for (size_t s = 0; s < segs.size(); ++s) {
			poll_limits();
			if (find(s) != s) continue;
			auto& group = segs[s];
			const bool required = group.cast_source || group.arithmetic;
			if (!group.type && !group.zero && !required) group.type = default_type;
			if (resolved(s)) continue;
			missing_width |= required;
			// A conversion on its own can lack a destination format.
			// Preserve the typed source so the algebra can explain
			// which format the operation needs (e.g. frombits).
			if (wrapping && top_bf && tau::get(top_bf).child_is(tau::bf_cast)
				&& s == find(top_seg) && type_needs_param<node>(group.type))
				continue;
			complete = false;
		}
		// Even an incomplete term can settle a name used in another atom.
		write_back();
		if (err || !complete || waits()) return false;
		if (!wrapping) check_arith_types();
		return !err;
	}

	/// A command, an alias and a fallback can contain a bare reference.
	static tref as_term(tref n) {
		return tau::get(n).is(tau::ref)
			? tau::get(tau::bf, tau::get(tau::bf_ref, n)) : n;
	}

	/// Type the term in its context. When a predicate cannot supply the
	/// types inside its argument, the context still receives the result.
	/// Returns the typed term and true, or the term as it is and false
	/// when a width is still unknown (err set on an error).
	std::pair<tref, bool> type_term(tref bfn, size_t context, bool infer = true) {
		bfn = as_term(bfn);
		top_bf = bfn;
		top_seg = new_seg();
		if (infer && context) set_type(top_seg, context, bfn);
		int top = read(bfn, top_seg);
		if (err || top < 0) return { bfn, false };
		if (!finish_types()) return { bfn, false };
		operand_zero = zero_of(top);
		const size_t result = operand_zero ? top_zero_type(context) : type_of(top);
		// A predicate receives the computed width. Once the argument
		// has been emitted a width-zero value looks like a one-bit zero.
		if (!wrapping && !infer && context && !type_needs_param<node>(context)
			&& result != context && (operand_zero || (produced(find(top_seg))
				&& off_width<node>(result) && off_width<node>(context))))
		{
			fail("the argument `" + off_str<node>(bfn) + "` "
				+ (operand_zero ? "is an integer of width 0" : "has type " + named(result))
				+ ", but the parameter has type " + named(context)
				+ (off_width<node>(context) ? ": cast the argument" : ""));
			return { bfn, false };
		}
		tref e = operand_zero ? fit(top, result) : emit(top);
		if (!e || err) return { bfn, false };
		return { e, true };
	}

	/// A result of width 0 is the zero of the integer type receiving it.
	/// On its own, represent it by one bit of its family.
	size_t top_zero_type(size_t context = 0) {
		size_t fam = segs[find(top_seg)].type;
		if (!fam) for (auto& s : segs) if (s.type) { fam = s.type; break; }
		if (!fam) return 0;
		if (off_width<node>(context) && !pack_keeps_type<node>(context)
			&& pack_owner_index<node>(context) == pack_owner_index<node>(fam))
			return context;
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
		auto first = type_atom_once(a);
		if (wrapping || !err || !moved_amounts.empty()) return first;
		auto moved = shift_digits(a);
		if (moved.empty()) return first;
		term_typer again(resolver, fsyms, st, read_only);
		again.default_type = default_type;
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
		top_seg = new_seg();
		std::vector<int> sides;
		for (tref side : tau::get(a).children()) {
			int s = read(side, top_seg);
			if (err) return { a, false };
			sides.push_back(s);
		}
		if (!finish_types()) return { a, false };
		size_t t = segs[find(top_seg)].type;
		const bool zero = segs[find(top_seg)].zero
			&& (!t || type_needs_param<node>(t));
		if (zero) t = top_zero_type();
		trefs ch;
		for (int s : sides) {
			tref e = fit(s, t);
			if (!e) return { a, false };
			ch.push_back(e);
		}
		return { tau::get(tau::get(a).value, ch), true };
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
	}

	/// What the variables of the term have learned, for the other atoms of
	/// the scope: their types, and while a segment has none, that its
	/// variables have one type, so that what types one of them types all
	/// (README, Type inference). A bare cast fixes the reading even while
	/// its source has no width. An arithmetic estimate of a family does not.
	void write_back() {
		if (read_only) return;
		// A quantifier can end before the next round. What a name gets from
		// a count or from a guess stands for its whole class then.
		auto by_default = [&](tref k, size_t type) {
			resolver.defaults.try_emplace(
				resolver.scoped.root(resolver.insert(k)), type);
		};
		std::map<size_t, tref> open; // a variable of each segment without a type
		for (auto& [k, s] : var_keys) {
			const size_t g = find(s), type = segs[g].type;
			const size_t before = resolver.type_id_of(k);
			if (type && (before == type || (!segs[g].bare_cast
				&& type_needs_param<node>(type))))
				continue;
			if (waits() && type && !type_needs_param<node>(type)) {
				by_default(k, type);
				continue;
			}
			auto a = type ? resolver.assign(k, type)
				: resolver.merge(open.try_emplace(g, k).first->second, k);
			if (auto e = std::get_if<inference_error>(&a)) {
				err = std::move(*e);
				return;
			}
			if (st.log_learned && std::get<size_t>(a) != before)
				st.learned_keys.push_back(k);
		}
		for (int i : shifts) {
			const auto& shift = itm(i);
			auto v = open.find(find(shift.seg));
			if (v != open.end() && resolved(itm(shift.ch[1]).seg))
				by_default(v->second, type_of(shift.ch[1]));
		}
	}

	/// The message for a term whose width is still unknown.
	std::string undetermined(tref where) {
		tref c = culprit_or(where);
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
				std::vector<tref> factors, fs{ t };
				std::vector<std::pair<tref, natural>> levels;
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
					if (fo.is(tau::bf_shl) && fo.children_size() == 2)
						if (auto k = literal_level(fo.child(1))) {
							levels.emplace_back(fo.child(0), std::move(*k));
							continue;
						}
					factors.push_back(f);
				}
				if (levels.size() == 1) {
					factors.push_back(levels.front().first);
					summands.push_back({ std::move(factors),
						std::move(levels.front().second), true });
				} else summands.push_back({ { t }, natural{}, false });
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
				term_typer alone(resolver, fsyms, st, true);
				auto [typed, ok] = alone.type_term(f, 0);
				(void)typed;
				if (!ok || alone.err || alone.operand_zero) return none;
				const size_t t = alone.segs[alone.find(alone.top_seg)].type;
				auto w = off_width<node>(t);
				if (!w || *w == 0 || reads_signed(t)
					|| !off_arith_type<node>(t)) return none;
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

} // namespace idni::tau_lang
