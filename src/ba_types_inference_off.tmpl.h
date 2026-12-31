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
// A division by zero stands for an unknown word in a formula. Keep the
// operands until calls and binders have supplied their context. A cast
// to a type that may not hold the number gives a condition on the atom.
// A term quantifier needs its body at every value of the variable.
// A condition that reads the variable leaves it under `all`.
// The result of an exact operation in a function has its computed
// width. A call checks its arguments at the parameter widths.

#include <algorithm>
#include <bit>
#include <bitset>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "global_limits.h"
#include "natural_bits.h"
#include "overflow_mode.h"
#include "print_syntax.h"

namespace idni::tau_lang {

// The word that @p word extends to a type at least as wide, or nullptr. One is 0 exactly
// where the other is.
template <NodeType node>
tref extended_word(tref word) {
	using tau = tree<node>;
	const auto& t = tau::get(word);
	return t.child_is(tau::bf_cast) && t[0].value.ext
		&& pack_modular_width<node>(t.get_ba_type())
			>= pack_modular_width<node>(t[0][0].get_ba_type())
		? t[0].first() : nullptr;
}

// A literal, a widening extension or a union with a set bit can
// discharge the zero case before the question is known.
template <NodeType node>
bool nonzero_word(tref word) {
	using tau = tree<node>;
	const auto& t = tau::get(word);
	if (t.equals_1()) return true;
	if (t.child_is(tau::ba_constant) && t[0].get_ba_constant_id())
		return !node::ba::is_syntactic_zero(t[0].get_ba_constant());
	if (tref inner = extended_word<node>(word)) return nonzero_word<node>(inner);
	return t.child_is(tau::bf_or) && (nonzero_word<node>(t[0].first())
		|| nonzero_word<node>(t[0].second()));
}

// Whether the word @p word is written as 0.
template <NodeType node>
bool zero_word(tref word) {
	using tau = tree<node>;
	const auto& t = tau::get(word);
	return t.equals_0() || (t.child_is(tau::ba_constant) && t[0].get_ba_constant_id()
		&& node::ba::is_syntactic_zero(t[0].get_ba_constant()));
}

// The mark on an operand of a division whose divisor can be 0. Only a typed operation
// carries it. A saved formula keeps its meaning even after the overflow setting changes.
template <NodeType node>
bool division_operand(tref x) {
	const auto& t = tree<node>::get(x);
	return t.is(tree<node>::bf_parenthesis) && t.value.ext;
}

// The operand @p x of a division as it was marked, before a sign was taken off, or nullptr.
// A division within it has marks of its own.
template <NodeType node>
tref marked_operand(tref x) {
	using tau = tree<node>;
	const tref mark = tau::get(x).find_top_until(division_operand<node>,
		is<node>({ tau::bf_div, tau::bf_mod }));
	return mark ? tau::get(mark).first() : nullptr;
}

// Whether the operation @p op is a division whose divisor can be 0.
template <NodeType node>
bool is_open_division(tref op) {
	using tau = tree<node>;
	const auto& t = tau::get(op);
	return (t.is(tau::bf_div) || t.is(tau::bf_mod))
		&& marked_operand<node>(t.first()) && marked_operand<node>(t.second());
}

// The term @p b without the mark it has itself.
template <NodeType node>
tref without_mark(tref b) {
	using tau = tree<node>;
	const auto& t = tau::get(b);
	return t.is(tau::bf) && t.has_child() && division_operand<node>(t.first())
		? t[0].first() : b;
}

// Whether a divisor in @p fm can be 0. What stands in a constant of type tau is the
// constant's own (has_division_in_constant).
template <NodeType node>
bool has_division(tref fm) {
	return fm && cached_find_top<node>(fm, [](tref x) {
		return division_operand<node>(x); });
}

template <NodeType node>
bool has_division_in_constant(tref fm) {
	if constexpr (!pack_has_tau_ba_v<node>) return false;
	else return fm && cached_find_top<node>(fm, [](tref x) {
		const auto& t = tree<node>::get(x);
		if (!t.is(tree<node>::ba_constant) || !t.get_ba_constant_id()
			|| !is_spec_type<node>(t.get_ba_type())) return false;
		return std::visit([](const auto& v) {
			if constexpr (is_tau_ba_v<std::decay_t<decltype(v)>>) {
				auto divides = [](const auto& f) {
					return f && (has_division<node>(f->get())
						|| has_division_in_constant<node>(f->get())); };
				if (v.term) return divides(v.term);
				if (divides(v.nso_rr.main)) return true;
				for (const auto& rule : v.nso_rr.rec_relations)
					if (divides(rule.second)) return true;
			}
			return false;
		}, t.get_ba_constant());
	});
}

// Whether the scope @p w holds the quotient @p b no more once its divisor is 0, as
// `y = 0 ? z = 0 : z = x / y` does. The scope is read where @p inside enters. Every number
// for the quotient then gives the same truth.
template <NodeType node>
bool covers_division(tref w, tref b, const auto& inside) {
	using tau = tree<node>;
	const std::string quotient = "@quotient", divisor = "@divisor";
	tref d = marked_operand<node>(tau::get(b)[0].second());
	if (nonzero_word<node>(d)) return true;
	while (tref inner = extended_word<node>(d)) d = inner;
	const tref q = tau::build_bf_variable(quotient, tau::get(b)[0].get_ba_type()),
		e = tau::build_bf_variable(divisor, tau::get(d).get_ba_type());
	auto named = [&](tref n) {
		return tau::subtree_equals(n, b) ? q : tau::subtree_equals(n, d) ? e : n; };
	// A comparison folds with 0 only as the engines read it: `q < 0` is false of a word
	// and not of a signed number.
	auto lowered = pack_lower_readings<node>(
		pre_order<node>(w).apply_unique_until_change(named, inside));
	if (!lowered.has_value()) return false;
	auto is_named = [](tref n, const std::string& name) {
		return is_child<node>(n, tau::variable)
			&& get_var_name<node>(tau::get(n).first()) == name; };
	const use_hooks_guard<node> folds(true);
	auto zero = [&](tref n) {
		return is_named(n, divisor) ? tau::_0(tau::get(n).get_ba_type()) : n; };
	return !tau::get(pre_order<node>(lowered.value()).apply_unique_until_change(zero))
		.find_top([&](tref n) { return is_named(n, quotient); });
}

// @p fm with the marks off each division whose case of a divisor 0 the text covers. What is
// covered is an operation like any other to all that reads the formula. A scope is the whole
// text, the body of a quantifier or an operand of an operator over time.
template <NodeType node>
tref without_covered_divisions(tref fm) {
	using tau = tree<node>;
	if (!has_division<node>(fm)) return fm;
	const use_hooks_guard<node> hooks_off(false);
	auto covered = [](tref b) {
		auto own = [](tref n) {
			return !is<node>(n, { tau::bf_div, tau::bf_mod }); };
		auto bare = [](tref n) { return without_mark<node>(n); };
		const auto& op = tau::get(b)[0];
		trefs ch = op.get_children();
		for (tref& x : ch) x = pre_order<node>(x).apply_unique_until_change(bare, own);
		return tau::get(tau::get(b).value, trefs{ tau::get(op.value, ch) });
	};
	auto in_scope = [&covered](tref w) {
		trefs open;
		auto collect = [&open](tref n) {
			const auto& t = tau::get(n);
			if (t.is(tau::bf) && t.has_child() && is_open_division<node>(t.first()))
				open.push_back(n);
			return true;
		};
		post_order<node>(w).search_unique(collect);
		// a division before those in its operands, which stand in it as they are
		for (tref b : open | std::views::reverse) {
			// the same words stand below no binder of one of them, and a stream
			// has another value at another step
			const trefs own = tau::get(b).get_free_vars();
			const bool moves = reads_stream_at_relative_time<node>(
				marked_operand<node>(tau::get(b)[0].second()));
			auto inside = [&](tref n) {
				return !(moves && is_temporal_quantifier<node>(n))
					&& !(is_logical_or_functional_quant<node>(n)
						&& subtree_vec_contains<node>(own, tau::get(n).first()));
			};
			if (!covers_division<node>(w, b, inside)) continue;
			auto close = [&](tref n) {
				return tau::subtree_equals(n, b) ? covered(b) : n; };
			w = pre_order<node>(w).apply_unique_until_change(close, inside);
		}
		return w;
	};
	auto below = [&in_scope](tref n) {
		const auto& t = tau::get(n);
		if (!is_logical_or_functional_quant<node>(n)
			&& !is_temporal_quantifier<node>(n)) return n;
		trefs ch = t.get_children();
		for (tref& c : ch) if (is<node>(c, { tau::wff, tau::bf })) c = in_scope(c);
		return tau::get(t.value, ch);
	};
	fm = post_order<node>(fm).apply_unique(below);
	subtree_map<node, tref> whole;
	for (tref w : tau::get(fm).select_top(is<node>({ tau::wff, tau::bf })))
		whole.emplace(w, in_scope(w));
	return rewriter::replace<node>(fm, whole);
}

// What a formula says for every quotient by 0, and for some. The free ones let equal
// divisions differ, and are nullptr where no two can be equal.
struct division_bounds {
	tref low, high;
	std::string why;
	tref free_low = nullptr, free_high = nullptr;
};

template <NodeType node>
result<division_bounds> division_readings(tref fm, tref written = nullptr);

template <NodeType node>
result<bool> decide_divisions(tref fm, auto&& ask, tref written = nullptr) {
	result<bool> r;
	TAU_TRY(auto p, division_readings<node>(fm, written));
	// What holds for all numbers holds for those that are equal for equal divisions, and
	// what fails for each choice fails for them. Few answers hang on this equality, and it
	// takes a tie for each pair of divisions: `x / (x / (x / ...))` is asked without them
	// first. When a program is asked for, it must be one for the formula as written, so
	// these readings are not tried then.
	if (p.free_low && !ltlsynt_outputs_asked()) {
		const inner_question_scope quiet;
		auto low = ask(p.free_low);
		if (low.has_value() && low.value()) return low;
		auto high = ask(p.free_high);
		if (high.has_value() && !high.value()) return high;
	}
	auto low = ask(p.low);
	if (p.low == p.high || !low.has_value() || low.value()) return low;
	auto high = ask(p.high);
	if (!high.has_value() || !high.value()) return high;
	return r.with_error(code::type_error, p.why);
}

// The formula @p fm of a value of type tau, with every division closed. The value is one set
// of programs wherever it stands, and no text around it can cover a divisor 0 in it. So
// what is not the same for every quotient is refused where the value is decided.
template <NodeType node>
result<tref> settled_divisions(tref fm);

/// The type that the call @p call gave a definition whose text leaves it open: its parameter
/// at @p place, counted from 1, or at the place 0 a function's result.
/// Without a call it is the type that one rule of the definition
/// gives the others. @ref text says where the definition stands: 0 for the session,
/// else the number of a text around the one with the call (definitions::text_scope).
struct type_from_call {
	rr_sig definition;
	size_t place = 0, type = 0;
	htref call;
	size_t text = 0;

	bool belongs_to(const rr_sig& head, std::optional<size_t> within) const {
		return definition == head && text == within.value_or(0);
	}
};

/// One region of a question. Either mode can need several rounds
/// when the width of a name first becomes known in a later atom.
template <NodeType node>
struct term_typing_state {
	bool wrapping = false;
	/// A shift count can supply an unsigned type, and an operand the
	/// reading of a name beside it, only after the own constraints of the
	/// value and of the name have settled. Propagate that type before
	/// applying the ordinary defaults or reporting a missing type. An open
	/// parameter takes the type that its function has in common before that,
	/// as the rest can follow from it, or at last (waits_for_result).
	enum phase { first, retry, common, counts, rest, finish } round = first;
	/// What to try if the unfinished terms learn nothing more this round:
	/// the first phase that one of them asks for.
	std::optional<phase> pending;
	void ask(phase p) { if (!pending || p < *pending) pending = p; }
	/// The last phase that the region goes through. The parts of a text first tell each
	/// other all that is known without a guess.
	phase last = finish;
	/// The parameter types of the definitions known so far.
	definition_parameter_types params;
	/// The heads of the definitions in the text that is typed.
	std::set<rr_sig> heads;
	/// Direct functions whose result is computed independently of their
	/// parameters. This is a property of the definition, even in a round
	/// in which its result type is still unknown.
	std::set<rr_sig> computed;
	/// The computed definitions that can be read before their callers: all but those of
	/// a cycle and what calls it.
	std::set<rr_sig> ready;
	static bool separate_result(size_t result, const std::vector<size_t>& parameters) {
		return complete_type<node>(result) && std::ranges::any_of(parameters,
			[result](size_t p) { return p && p != result; });
	}
	void mark_results(const trefs& relations, const std::map<rr_sig, size_t>& functions,
		const std::vector<arithmetic_modes>& modes = {});
	std::vector<size_t> reading_order(const trefs& parts) const;
	/// All definitions a call can reach, by where they keep their types.
	/// A local rule has no enclosing text. Text 0 is the session. Every one of
	/// the heads stands here, without a text unless an enclosing one has it too;
	/// only set_heads changes the heads.
	std::map<rr_sig, std::optional<size_t>> owners;
	std::vector<type_from_call> from_calls;
	/// What the calls of this round say of the places that a computed function leaves
	/// open, also calls in a term that waits for a type itself (types_from_calls).
	std::vector<type_from_call> said;

	void set_heads(std::set<rr_sig> here) {
		if (heads == here) return;
		for (const auto& sig : heads)
			if (!owners.at(sig)) owners.erase(sig);
		heads = std::move(here);
		for (const auto& sig : heads) owners.try_emplace(sig);
	}

	bool is_given(const type_from_call& t) const {
		const auto it = owners.find(t.definition);
		return it != owners.end() && it->second == t.text;
	}

	std::vector<type_from_call>& calls(std::optional<size_t> within) {
		return within ? definitions<node>::instance().types_taken : from_calls;
	}

	/// Conditions waiting for the formula of an atom or a predicate
	/// call, keyed by its source occurrence without the sibling link.
	std::map<tref, trefs> guards;
	/// The operators of this round that have the default type, each with its
	/// term as written: a refusal of that type names the missing one.
	subtree_map<node, tref> by_default;
	/// The names of this round that a definition can still give a type, as they stand
	/// in or beside a call of a function whose type there is open.
	std::vector<typename type_scoped_resolver<node>::element> beside_calls;
	/// Pairs of names. The type of a function or a stream can follow from that of the
	/// second one. Or it is handed the second one, for an open parameter or by an equation:
	/// a result without a type, a stream, or a parameter of the function around the call.
	/// A round reads what the one before it noted, a part of a text also the last walk.
	using name_pairs = std::set<std::pair<size_t, size_t>>;
	struct open_types {
		name_pairs follows, handed;
		void add(open_types t) { follows.merge(t.follows), handed.merge(t.handed); }
	} before, now;
	static std::set<size_t> reached(const name_pairs& pairs, size_t from);
	bool waits_for_result(size_t f) const;
	/// During prelearn, the variables a typer has given a new type
	/// are appended to learned_keys, to type the atoms using them again.
	bool log_learned = false;
	trefs learned_keys;
};

// A cast or bare alias alone needs typing, but can stand beside a capture.
template <NodeType node>
bool needs_term_position(const tree<node>& t, bool beside_capture = false) {
	using tau = tree<node>;
	return t.is(tau::bf_float_op) || t.is(tau::bf_ref)
		|| arithmetic_of<tau>(t.get_type()) != arithmetic_op::c_none
		|| (!beside_capture && (t.is(tau::bf_cast)
			|| (t.is(tau::rec_relation) && unwrap_to_ref<node>(t.second()))));
}

template <NodeType node>
bool needs_term_types(tref n, bool beside_capture = false) {
	return tree<node>::get(n).find_top([beside_capture](tref x) {
		return needs_term_position<node>(tree<node>::get(x), beside_capture);
	}) != nullptr;
}

/// Only a named type can supply a width. Check the name on the tree
/// already looked up for its parameters.
template <NodeType node>
tref width_type_tree(size_t type) {
	if (!type) return nullptr;
	auto t = ba_types<node>::type_tree(type);
	if (!t.has_value() || !t.value() || is_untyped<node>(t.value())) return nullptr;
	return t.value();
}

template <NodeType node>
std::optional<size_t> off_width(size_t type) {
	if (tref t = width_type_tree<node>(type)) return pack_type_width<node>(type, t);
	return std::nullopt;
}

/// True when the type @p type is written with a parameter its family
/// cannot have (`bv[65536]`, `bv[0]`): not a bare family, an error.
template <NodeType node>
bool off_bad_width(size_t type) {
	using tau = tree<node>;
	tref t = width_type_tree<node>(type);
	return t && tau::get(t).find_top(is<node, tau::subtype>)
		&& !pack_type_width<node>(type, t) && pack_type_family_incomplete<node>(type, t);
}

/// True when the type @p type is of a family with arithmetic (bv).
template <NodeType node>
bool off_arith_type(size_t type) {
	return type && !is_untyped<node>(type) && pack_type_has_arith_ops<node>(type);
}

/// Under `overflow off`, mark rebuilt arithmetic and its implicit casts
/// so the printer preserves the width at which it was computed. An
/// unmarked quotient, remainder or signed operation that can overflow
/// may come from a wrapping definition. Its meaning can change at zero
/// or out of range. The engine cannot tell which occurrences it rebuilt,
/// so leave that kind alone when the question brings one unmarked.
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
	bool quotients = false, leaving = false;
	tau::get(fm).find_top([&](tref x) {
		const auto& t = tau::get(x);
		if (t.value.ext || !is_op(t)) return false;
		quotients = quotients || is_quotient(t);
		leaving = leaving || may_leave_type(t);
		return quotients && leaving;
	});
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

/// Arithmetic whose result depends on the overflow mode. Min and max
/// always return an operand.
inline bool can_wrap(arithmetic_op op) {
	return op != arithmetic_op::c_none && op != arithmetic_op::c_max;
}

// A caller may precede the function, or pass its result on through
// several aliases. Propagate the width rule back to those callers before
// opening any binders. Never propagate a guessed width.
template <NodeType node>
void term_typing_state<node>::mark_results(const trefs& relations,
	const std::map<rr_sig, size_t>& functions, const std::vector<arithmetic_modes>& modes)
{
	using tau = tree<node>;
	auto distinct = [&](const rr_sig& sig) {
		const auto it = params.find(sig);
		return !sig.offset_arity && it != params.end()
			&& separate_result(declared_function_type(functions, sig), it->second);
	};
	std::map<rr_sig, std::vector<rr_sig>> callers;
	std::vector<rr_sig> todo, written;
	for (size_t i = 0; i < relations.size(); ++i) {
		const tref relation = relations[i];
		const auto& t = tau::get(relation);
		if (!t.is(tau::rec_relation)) continue;
		const bool wrap = modes.empty() ? wrapping : !modes[i].overflow_off;
		const auto sig = get_rr_sig<node>(t.first());
		// In a split specification an alias can still be waiting for
		// the declaration that determines whether it is a function.
		if (sig.offset_arity || (!is_functional_relation<node>(relation, functions)
			&& !unwrap_to_ref<node>(t.second()))) continue;
		written.push_back(sig);
		if (computed.contains(sig) || (t[0].is(tau::bf) && distinct(sig))
			|| t[1].find_top([&](tref x) {
				const auto& op = tau::get(x);
				// A written cast already carries its target, even before
				// inference. Min and max also compute a result width,
				// although neither can overflow.
				if (op.is(tau::bf_cast)) return !wrap;
				if (op.get_ba_type() ? !op.value.ext : wrap) return false;
				return arithmetic_of<tau>(op.get_type()) != arithmetic_op::c_none;
			})) todo.push_back(sig);
		for (tref stream : t[1].select_top(is_io_var<node>))
			now.follows.emplace(sig.name, get_var_name_sid<node>(stream));
		for (const auto& called : calls_in<node>(t.second())) {
			now.follows.emplace(sig.name, called.name);
			if (computed.contains(called) || distinct(called)) todo.push_back(sig);
			if (!called.offset_arity) callers[called].push_back(sig);
		}
	}
	const auto around = std::exchange(computed, {});
	ready.clear();
	std::map<rr_sig, size_t> waiting;
	while (!todo.empty()) {
		poll_limits();
		const auto sig = todo.back();
		todo.pop_back();
		if (!computed.insert(sig).second) continue;
		if (auto it = callers.find(sig); it != callers.end())
			for (const auto& caller : it->second) {
				++waiting[caller];
				todo.push_back(caller);
			}
	}
	// On the same edges, release each caller when all the functions
	// computing its operands are ready.
	for (const auto& sig : written)
		if (computed.contains(sig) && !waiting.contains(sig)) todo.push_back(sig);
	for (size_t i = 0; i < todo.size(); ++i) {
		poll_limits();
		const auto sig = todo[i];
		if (!ready.insert(sig).second) continue;
		if (auto it = callers.find(sig); it != callers.end())
			for (const auto& caller : it->second)
				if (!--waiting.at(caller)) todo.push_back(caller);
	}
	// A part of a text also knows the computed functions of the other parts.
	computed.insert(around.begin(), around.end());
}

// The names to which @p pairs lead from @p from, with itself.
template <NodeType node>
std::set<size_t> term_typing_state<node>::reached(const name_pairs& pairs, size_t from) {
	std::set<size_t> seen;
	std::vector<size_t> todo{ from };
	while (!todo.empty()) {
		const size_t name = todo.back();
		todo.pop_back();
		if (!seen.insert(name).second) continue;
		for (auto it = pairs.lower_bound({ name, 0 });
			it != pairs.end() && it->first == name; ++it) todo.push_back(it->second);
	}
	return seen;
}

// Whether an open parameter of the function @p f waits for a result that a call hands it:
// one without a type yet that does not follow from the type of the parameter itself.
template <NodeType node>
bool term_typing_state<node>::waits_for_result(size_t f) const {
	return std::ranges::any_of(reached(before.handed, f), [&](size_t result) {
		return !reached(before.follows, result).contains(f); });
}

// The words in the text of the value @p quotation that are no numbers.
template <NodeType node>
std::set<std::string> quoted_words(tref quotation) {
	namespace names = declared_names_detail;
	std::set<std::string> found;
	const std::string& text = tree<node>::get(quotation).first_tree().get_string();
	for (size_t at = 0; at < text.size(); ) {
		if (!names::in_word(text[at])) { ++at; continue; }
		const bool number = names::digit(text[at]) || (at && text[at - 1] == '#');
		const auto word = names::word(text, at);
		if (!number) found.emplace(word);
	}
	return found;
}

// Whether one of the parts @p parts can learn from a later one: it calls what that one
// defines, or leaves the type open of a stream that stands there, too. An equality can
// type it there without an annotation.
template <NodeType node>
bool looks_ahead(const trefs& parts) {
	using tau = tree<node>;
	auto stream = [](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::variable) && t.child_is(tau::io_var);
	};
	std::set<std::string> later;
	auto known_later = [&](tref x) {
		if (tau::get(x).is(tau::ref))
			return later.contains(dict(get_rr_sig<node>(x).name));
		if (stream(x)) return later.contains(get_var_name<node>(x))
			&& !complete_type<node>(get_effective_ba_type<node>(x));
		return std::ranges::any_of(quoted_words<node>(x),
			[&later](const std::string& word) { return later.contains(word); });
	};
	for (tref part : parts | std::views::reverse) {
		poll_limits();
		const auto& t = tau::get(part);
		const bool rule = t.is(tau::rec_relation);
		const trefs names = (rule ? t[1] : t).select_all([&stream](tref n) {
			return tau::get(n).is(tau::ref) || stream(n)
				|| is_unread_tau_constant<node>(n); });
		if (std::ranges::any_of(names, known_later)) return true;
		if (rule) later.insert(dict(get_rr_sig<node>(t.first()).name));
		else if (t.is(tau::input_def) || t.is(tau::output_def))
			later.insert(t.first_tree().get_string());
		for (tref x : names) if (stream(x)) later.insert(get_var_name<node>(x));
	}
	return false;
}

// Text order, but a ready function that stands behind a caller is read before it. A
// quotation can call one too, and shows that in its text alone. Only the visits move:
// every part keeps its place in the returned tree.
template <NodeType node>
std::vector<size_t> term_typing_state<node>::reading_order(const trefs& parts) const {
	using tau = tree<node>;
	namespace names = declared_names_detail;
	std::map<rr_sig, std::vector<size_t>> of;
	for (size_t i = 0; i < parts.size(); ++i)
		if (const auto& t = tau::get(parts[i]); t.is(tau::rec_relation))
			if (const auto sig = get_rr_sig<node>(t.first()); ready.contains(sig))
				of[sig].push_back(i);
	auto called_by = [&](size_t i) {
		std::set<size_t> called;
		const auto& t = tau::get(parts[i]);
		if (of.empty() || !t.is(tau::rec_relation)) return called;
		for (tref x : t[1].select_all([](tref n) {
			return tau::get(n).is(tau::ref) || is_unread_tau_constant<node>(n); }))
			if (tau::get(x).is(tau::ref)) {
				if (auto it = of.find(get_rr_sig<node>(x)); it != of.end())
					called.insert(it->second.begin(), it->second.end());
			} else {
				const auto in_text = quoted_words<node>(x);
				for (const auto& [sig, places] : of)
					if (in_text.contains(dict(sig.name)))
						called.insert(places.begin(), places.end());
			}
		return called;
	};
	std::vector<size_t> order;
	enum { unseen, entered, placed };
	std::vector<int> state(parts.size(), unseen);
	for (size_t i = 0; i < parts.size(); ++i)
		for (std::vector<size_t> path{ i }; !path.empty(); ) {
			poll_limits();
			const size_t at = path.back();
			if (state[at] == unseen) {
				state[at] = entered;
				const auto called = called_by(at);
				for (size_t k : called | std::views::reverse)
					if (state[k] == unseen) path.push_back(k);
				continue;
			}
			if (state[at] == entered) order.push_back(at);
			state[at] = placed;
			path.pop_back();
		}
	return order;
}

/// Whether the operator, cast or constant @p x is printed as the width rule of
/// `overflow off` reads it: the extensions that the rule puts in, written out,
/// would widen the result again on every read. Signed lowering marks operators
/// under `overflow on` too, over operands of their own type, and those need no
/// width.
template <NodeType node>
bool is_width_rule_mark(tref x) {
	using tau = tree<node>;
	const auto& n = tau::get(x);
	if (n.value.ext == 0) return false;
	if (arith_overflow_off || n.is(tau::bf_cast) || !n.has_child()) return true;
	for (tref c : n.children())
		if (tau::get(c).get_ba_type() != n.get_ba_type()) return true;
	return false;
}

/// Writes into @p modes those that an operator of @p t was typed in, where they are not
/// the ones in force: under `overflow off` that of an operator that can wrap (min and max
/// cannot), under `overflow on` that of one with the width rule, as it is printed, and
/// the rounding of a floating-point operation. The text of @p t does not say them.
template <NodeType node>
void note_modes(tref t, arithmetic_modes& modes) {
	using tau = tree<node>;
	if (!t) return;
	if (!arith_overflow_off && tau::get(pack_raise_readings<node>(t)).find_top(
		is_width_rule_mark<node>)) modes.overflow_off = true;
	tau::get(t).find_top([&](tref x) {
		const auto& xt = tau::get(x);
		if (xt.is(tau::bf_float_op)) {
			const auto c = float_core::call::unpack(xt.value.data);
			if (float_core::rounds(c.op) && c.mode != rounding_mode)
				modes.rounding = c.mode;
		} else if (arith_overflow_off && xt.get_ba_type() != 0
			&& xt.value.ext == 0)
		{
			if (can_wrap(arithmetic_of<tau>(xt.get_type())))
				modes.overflow_off = false;
		}
		return false;
	});
}

/// The type name of @p type without its leading ':'.
template <NodeType node>
std::string off_type_name(size_t type) {
	return type_without_colon(ba_types<node>::name_or_invalid(type));
}

/// The printed form of @p t for a message, without untyped markers.
template <NodeType node>
std::string off_str(tref t) {
	std::string s = type_error_text<node>(t);
	constexpr std::string_view u = ":untyped";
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
	const std::map<rr_sig, size_t>& fsyms;
	term_typing_state<node>& st;
	const bool wrapping = st.wrapping;
	bool function_body = false;
	size_t function = 0; ///< The name of the function with this body.
	/// A speculative read of a summand leaves the resolver untouched.
	bool read_only = false;

	term_typer(type_scoped_resolver<node>& r,
		const std::map<rr_sig, size_t>& f,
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
		/// Nothing gives it a type, so it takes the default one.
		bool by_default = false;
		/// A cast without a width follows the width of its operand.
		bool bare_cast = false;
		/// The written number behind a minus, as 5 in `-5`: the minus gives the
		/// sign, so the number is one without. int[8] holds -100 as the opposite of
		/// a bv[7], and as that of no int[7]. A number typed as `{100}:int` has a sign
		/// of its own.
		bool behind_minus = false;
		/// The operands that compute this segment. A right shift shares
		/// its operand's segment, so it adds no link.
		std::vector<size_t> inputs;

		// Keep the first position that needs a width for the diagnostic.
		void need_width(tref where = nullptr) {
			nonzero_leaf = true;
			if (!culprit) culprit = where;
		}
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
		size_t r, a, b;
		int item;
	};
	std::vector<con> cons;
	/// Adds the constraint @p c, and marks the segment it computes. An opposite
	/// has a value on type tau, too, which has no width (default_opposites).
	void add_con(const con& c) {
		cons.push_back(c);
		if (!itm(c.item).opposite())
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
		/// The type that holds each number the term can be, or 0 for the
		/// zero of any type. Work holds the operands even then (hold_numbers).
		size_t held = 0, work = 0;
		/// A call has its arguments in ch and a separate fallback.
		int fallback = -1;
		rr_sig sig{};
		/// Keep each binder's variables for rebuilding it after solving.
		std::vector<trefs> binders;
		/// A zero with operands is built at their type, then fitted to its place.
		size_t emitted_type() const { return held ? held : work; }
		/// A right shift shares the word's type, but once every bit of an
		/// unsigned word is out it contributes no bits to the arithmetic
		/// around it.
		size_t operand_width(size_t width, bool sign) const {
			return kind == i_arith && nt == tau::bf_shr && !sign && amount >= width
				? 0 : width;
		}
		bool divides() const {
			return kind == i_arith && (nt == tau::bf_div || nt == tau::bf_mod);
		}
		/// -a (sign_operation): 0 - a, and on type tau the complement.
		bool opposite() const {
			return nt == tau::bf_sub && tau::get(inner).value.data;
		}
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
	/// A term on its own has no formula to bind an unknown in.
	bool standalone = false;
	/// A cast whose type may not hold the number was met.
	bool partial_cast = false;
	/// The type given to a segment nothing types and no arithmetic
	/// touches, in the last round with defaults on; 0 for none.
	size_t default_type = 0;
	/// default_type is the written type of a parameter.
	bool default_of_parameter = false;
	/// An opposite took the default type, which no operand had before.
	bool opposite_by_default = false;
	/// The arguments of the calls to functions that no text in reach defines, each with
	/// its call.
	std::vector<std::pair<size_t, size_t>> apart;
	static bool reads_signed(size_t t) { return has_signed_reading<node>(t); }

	/// The type @p t without its colon, for a message.
	static std::string named(size_t t) { return off_type_name<node>(t); }

	std::optional<std::variant<width_error, inference_error, parse_error>> err;
	void fail(const std::string& m) { if (!err) err = width_error{m}; }

	/// The last operand to refine the type of the segment supplies it.
	void set_type(size_t s, size_t t, tref what) {
		if (!t || is_untyped<node>(t)) return;
		auto& group = segs[find(s)];
		const size_t before = group.type;
		if (!before) group.type = t;
		else if (auto e = unify_operand<node>(group.type, t, what)) {
			// Two operands can meet through a cast. Two annotations
			// of the same name must agree at the binding.
			if (group.source && is_typeable<node>(group.source)) {
				e->other = canonize<node>(group.source);
				if (e->other && tau::get(e->other).is(tau::variable)
					&& tau::subtree_equals(e->other, canonize<node>(what)))
					e->other = nullptr;
			}
			if (!err) err = std::move(*e);
			return;
		}
		if (before != group.type) group.source = what;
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

	/// The natural number written at this position, nullopt for no constant.
	std::optional<big_int> literal(tref bfn) {
		const auto& b = tau::get(bfn);
		if (!b.is(tau::bf) || b.children_size() != 1) return std::nullopt;
		const auto& l = b.first_tree();
		if (l.is(tau::bf_f)) return big_int();
		if (l.is(tau::bf_t)) {
			auto w = off_width<node>(get_effective_ba_type<node>(l.get()));
			if (!w) return std::nullopt;
			return big_int::pow(2, *w) - 1;
		}
		if (!l.is(tau::ba_constant)) return std::nullopt;
		if (l.data() == 0) {
			if (tref src = tt(l.get()) | tau::source | tt::ref; src)
				return natural_bits::numeral(tau::get(src).get_string());
			if (l.has_child())
				return natural_bits::numeral(l.first_tree().get_string());
			return std::nullopt;
		}
		std::stringstream ss;
		ss << l.get_ba_constant();
		return natural_bits::numeral(ss.view());
	}

	/// A written shift amount with a type must be a value of that type,
	/// and of an algebra with arithmetic.
	bool amount_well_typed(tref bfn) {
		const auto& l = tau::get(bfn).first_tree();
		size_t own = get_effective_ba_type<node>(l.get());
		if (!own || is_untyped<node>(own)) return true;
		if (bad_annotation(own, l.get())) return false;
		if (!width_allowed(own, l.get())) return false;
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

	// The children already read are in it.ch, in source order.
	struct read_frame {
		item it;
		// A cast and an exact shift have only one term to read.
		size_t a = npos, b = npos;
		const std::vector<size_t>* ps = nullptr;
		bool apart_args = false, in_fallback = false;
	};
	/// The terms of the current read whose operands are being read,
	/// innermost last.
	std::vector<read_frame> frames;
	/// What read_one returns for a term whose operands are still to read.
	static constexpr int pending = -2;

	int push_frame(read_frame f) {
		frames.push_back(std::move(f));
		return pending;
	}

	/// Reads the term @p bfn (a `bf` node) into items, in segment @p s.
	/// A term is read with a stack of its own, not the call stack: a term
	/// is as deep as the input writes it (a sum of 2000 operands, left
	/// nested, is 2000 levels deep). Each item is added after the items of
	/// its operands, which are read left to right.
	int read(tref bfn, size_t s) {
		int r = read_one(bfn, s);
		while (!frames.empty() && !err) {
			auto& f = frames.back();
			if (r != pending) {
				if (f.in_fallback) f.it.fallback = r;
				else f.it.ch.push_back(r);
			}
			auto nx = read_next(f);
			if (err) break;
			if (nx) r = read_one(nx->first, nx->second);
			else {
				r = read_finish(f);
				frames.pop_back();
			}
		}
		if (err) {
			frames.clear();
			bound_segs.clear();
		}
		return err ? -1 : r;
	}

	/// The operand of @p f to read next and its segment; nullopt when every
	/// operand is read (or on an error, with err set).
	std::optional<std::pair<tref, size_t>> read_next(read_frame& f) {
		const auto& in = tau::get(f.it.inner);
		const size_t s = f.it.seg;
		const size_t i = f.it.ch.size();
		switch (f.it.kind) {
		case i_bool:
			if (i < in.children_size()) return std::pair{ in.child(i), s };
			break;
		case i_quant:
			if (!i) return std::pair{ in.child(in.children_size() - 1), s };
			break;
		case i_cast: case i_arith:
			if (!i) return std::pair{ in.first(), f.a };
			// Exact shifts read the written count in read_finish.
			if (i == 1 && f.b != npos)
				return std::pair{ in.second(), f.b };
			break;
		case i_call: {
			if (f.in_fallback) break;
			tref ref = in.first();
			if (tref args = tt(ref) | tau::ref_args | tt::ref;
				args && i < tau::get(args).children_size())
			{
				tref a = tau::get(args).child(i);
				const auto& at = tau::get(a);
				if (!at.is(tau::ref_arg) || at.children_size() != 1) {
					fail("unexpected argument " + off_str<node>(a));
					return std::nullopt;
				}
				const bool computed = st.computed.contains(f.it.sig);
				if (!f.ps && !computed) {
					// The callee and mode decide whether guess_apart applies.
					if (!i) f.apart_args = !wrapping && !has_ba_type<node>(ref)
						&& !second_order::is_application<node>(ref)
						&& !second_order::is_operator_call<node>(ref);
					if (!f.apart_args) return std::pair{ at.first(), s };
					apart.emplace_back(new_seg(), s);
					return std::pair{ at.first(), apart.back().first };
				}
				// A parameter can supply a literal even at a fixed point.
				// A free name there takes only the type of the call.
				const size_t param = f.ps && i < f.ps->size() ? (*f.ps)[i] : 0;
				// A head as written can name a parameter without naming
				// the result. For a Boolean function they still share a
				// type. Only a width rule or a known signature separates them.
				const size_t result = segs[find(s)].type;
				const bool known = complete_type<node>(result);
				const bool own = computed
					|| (known && param && param != result && !f.it.sig.offset_arity
						&& st.params.contains(f.it.sig));
				if (!own && !known && parameter_types_argument<node>(param, a))
					set_type(s, param, a);
				if (own || (!wrapping && resolved(s))) {
					// Keep the parameter position for a width diagnostic.
					const size_t as = new_seg();
					param_of[as] = { f.it.sig, a };
					set_type(as, own ? param : segs[find(s)].type, a);
					if (computed && !param) {
						open_places.push_back({ f.it.sig, i + 1, as, ref });
						open_places.push_back({ f.it.sig, 0, s, ref });
					}
					return std::pair{ at.first(), as };
				}
				return std::pair{ at.first(), s };
			}
			tref fb = tt(ref) | tau::fp_fallback | tt::first | tt::ref;
			if (!fb) return std::nullopt;
			// A term read apart from its family keeps the fallback
			// until calculate_fixed_point knows the rule it belongs to.
			if (f.ps && tau::get(fb).is(tau::wff))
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
		default: break;
		}
		return std::nullopt;
	}

	bool read_amount(item& it, tref count) {
		const auto k = literal(count);
		if (!k) {
			fail("`" + off_str<node>(it.bf) + "` shifts by `"
				+ off_str<node>(count) + "`: under overflow off "
				"only a constant amount is supported for now. Write "
				"the amount as one number, as in `x << {2}`");
			return false;
		}
		if (!amount_well_typed(count)) return false;
		const auto m = moved_amounts.find(*k);
		it.amount = it.nt == tau::bf_shl && m != moved_amounts.end()
			? m->second : natural_bits::saturated(*k);
		return true;
	}

	/// All operands have been read. Record the item and its constraint.
	int read_finish(read_frame& f) {
		item& it = f.it;
		const size_t s = it.seg, nt = it.nt;
		const auto& in = tau::get(it.inner);
		switch (it.kind) {
		case i_arith: {
			const bool shift = separate_operand<tau>(nt, 1);
			if (shift && !wrapping && !read_amount(it, in.second())) return -1;
			// Consecutive right shifts act on the same word. Check each
			// count as written, then ask how many bits survive them all.
			if (!wrapping && nt == tau::bf_shr) {
				auto& word = itm(it.ch.front());
				if (word.kind == i_arith && word.nt == nt) {
					word.amount = off_detail::sat_add(word.amount, it.amount);
					word.bf = it.bf;
					word.inner = it.inner;
					return it.ch.front();
				}
			}
			const int self = add_item(std::move(it));
			if (!wrapping) add_con({ arithmetic_of<tau>(nt), s, f.a,
				shift ? f.a : f.b, self });
			else if (shift) shifts.push_back(self);
			if (!wrapping && itm(self).opposite()) {
				const item& operand = itm(itm(self).ch[1]);
				auto& number = segs[find(f.b)];
				number.behind_minus = operand.kind == i_const
					&& !reads_signed(number.type)
					&& literal(operand.bf).has_value();
			}
			return self;
		}
		case i_cast: {
			const size_t ct = in.get_ba_type();
			if (bad_annotation(ct, it.bf)) return -1;
			set_type(s, ct, it.bf);
			if (ct && !type_needs_param<node>(ct)) segs[find(s)].need_width();
			else segs[find(s)].bare_cast = true;
			const int i = add_item(std::move(it));
			// Exact casts keep the width of a known source. In wrapping
			// mode the rest of the expression can still supply a width.
			if (!wrapping && resolved(f.a)) cast_step(i);
			else casts.push_back(i);
			return i;
		}
		case i_call: {
			if (it.fallback >= 0) {
				const auto& fb = itm(it.fallback);
				const size_t rt = segs[find(s)].type, ft = segs[find(fb.seg)].type;
				merge(s, fb.seg, fb.bf);
				if (err && !wrapping)
					err = width_error{ "the fallback `" + off_str<node>(fb.bf)
						+ "` has type " + off_type_name<node>(ft)
						+ ", but the function has type " + off_type_name<node>(rt) };
			}
			break;
		}
		case i_quant: bound_segs.pop_back(); break;
		default: break;
		}
		return add_item(std::move(it));
	}

	// Each free name carries its binding into the term once. Below an
	// already typed operator it need not have the type of the result.
	size_t free_segment(tref k, tref where, size_t s = npos) {
		auto [it, added] = var_seg.try_emplace(k, s);
		if (!added) return it->second;
		if (s == npos) it->second = new_seg();
		else segs[find(s)].name = true;
		var_keys.emplace_back(k, it->second);
		set_type(it->second, resolver.type_id_of(k), where);
		return it->second;
	}

	/// The types of the variables below the operator @p typed, which is not read
	/// again: the rest of the term, and the other atoms, read them as well
	/// (write_back). A name that a term quantifier below it binds is left out.
	void know_variables_of(tref typed) {
		const auto& t = tau::get(typed);
		subtree_set<node> bound;
		for (tref q : t.select_all(is_functional_quantifier<node>))
			bound.insert(canonize<node>(tau::get(q).first()));
		for (tref v : t.select_top(is<node, tau::variable>)) {
			const size_t own = get_effective_ba_type<node>(v);
			const tref k = canonize<node>(v);
			if (!own || is_untyped<node>(own) || bound.contains(k)) continue;
			size_t s = bound_seg(k);
			if (s == npos) s = free_segment(k, v);
			segs[find(s)].need_width();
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
		// an operator typed by an earlier inference keeps its type: it
		// was typed by the rule of the mode it was written in
		const auto op = term_operator_nt<node>(nt);
		if (op != term_operation::none
			&& in.get_ba_type() && !type_needs_param<node>(in.get_ba_type()))
		{
			it.kind = i_typed;
			set_type(s, in.get_ba_type(), bfn);
			segs[find(s)].need_width();
			know_variables_of(inner);
			if (err) return -1;
			return add_item(std::move(it));
		}
		if (op == term_operation::boolean || op == term_operation::numeric) {
			it.kind = i_bool;
			// A complement of zero still needs its width.
			if (nt == tau::bf_neg || op == term_operation::numeric)
				segs[find(s)].need_width(bfn);
			return push_frame({ std::move(it) });
		}
		if (op == term_operation::arithmetic) {
			it.kind = i_arith;
			const bool shift = separate_operand<tau>(nt, 1);
			if (wrapping) return push_frame({ std::move(it), s, shift ? new_seg() : s });
			if (shift) return push_frame({ std::move(it), nt == tau::bf_shl ? new_seg() : s });
			return push_frame({ std::move(it), new_seg(), new_seg() });
		}
		if (op == term_operation::quantifier) {
			it.kind = i_quant;
			subtree_map<node, size_t> bound_map;
			const size_t n_ch = in.children_size();
			for (size_t i = 0; i + 1 < n_ch; ++i) {
				it.binders.push_back(binder_variables<node>(in.child(i)));
				for (tref v : it.binders.back()) {
					// a term quantifier ranges over the type of its body
					tref k = canonize<node>(v);
					size_t own = get_effective_ba_type<node>(v);
					if (bad_annotation(own, v)) return -1;
					bound_map[k] = s;
					set_type(s, own, v);
				}
			}
			// popped when the body is read (read_finish)
			bound_segs.push_back(std::move(bound_map));
			return push_frame({ std::move(it) });
		}
		switch (nt) {
		case tau::variable: {
			it.kind = i_var;
			tref k = canonize<node>(inner);
			size_t own = get_effective_ba_type<node>(inner);
			if (bad_annotation(own, inner)) return -1;
			// A missing width leaves the family in force. The segment
			// unifies it with the other readings of the variable.
			segs[find(s)].need_width(inner);
			// a variable bound by a term quantifier of this term is its
			// own variable: it shares no group with a free one of the
			// same name, and the scopes of the walk do not know it
			if (size_t bs = bound_seg(k); bs != npos) {
				merge(bs, s, inner);
				if (own) set_type(s, own, inner);
				return add_item(std::move(it));
			}
			const size_t first = free_segment(k, k, s);
			// A conversion checks its source annotation before it
			// meets the variable's other occurrences.
			if (first != s) {
				if (segs[find(s)].cast_source) {
					set_type(s, own, k);
					merge(s, first, k);
					return add_item(std::move(it));
				}
				merge(first, s, inner);
			}
			if (own) set_type(s, own, segs[find(s)].cast_source ? k : inner);
			return add_item(std::move(it));
		}
		case tau::ba_constant: case tau::bf_t: case tau::bf_f: {
			it.kind = nt == tau::ba_constant ? i_const : nt == tau::bf_t ? i_top : i_bottom;
			const size_t own = get_effective_ba_type<node>(inner);
			if (bad_annotation(own, inner)) return -1;
			const bool fixed = own && !type_needs_param<node>(own);
			// A literal must fit even if a width-zero term disappears.
			if (it.kind == i_const && fixed && !in.data()) {
				auto value = read_constant_as<node>(inner, own);
				if (take_error(err, value)) return -1;
				it.inner = std::get<tref>(value);
			}
			set_type(s, own, inner);
			if (fixed || it.kind != i_bottom)
				segs[find(s)].need_width(fixed ? nullptr : inner);
			return add_item(std::move(it));
		}
		case tau::bf_cast: {
			it.kind = i_cast;
			const size_t source = new_seg();
			segs[source].cast_source = true;
			return push_frame({ std::move(it), source });
		}
		case tau::bf_ref: {
			it.kind = i_call;
			tref ref = in.first();
			it.sig = get_rr_sig<node>(ref);
			set_type(s, called_function_type<node>(fsyms, st.heads, it.sig),
				bfn);
			// A written result type must agree with the declaration
			// even when the call is itself the source of a conversion.
			const size_t own = get_effective_ba_type<node>(ref);
			if (bad_annotation(own, ref)) return -1;
			set_type(s, own, ref);
			set_type(s, in.get_ba_type(), bfn);
			auto& group = segs[find(s)];
			group.need_width(group.type ? nullptr : bfn);
			const auto* ps = find_definition_parameters(st.params, it.sig);
			// the arguments, then the fallback (read_next)
			return push_frame({ .it = std::move(it), .ps = ps });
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
	struct param_req { rr_sig sig; tref arg; };
	std::map<size_t, param_req> param_of;

	/// A place that a computed function leaves open, a parameter counted from 1 or at 0
	/// the result, and its segment in the call @ref ref.
	struct open_place { rr_sig sig; size_t place, seg; tref ref; };
	std::vector<open_place> open_places;

	/// Keeps the types of the open places for the definition.
	void say_types() {
		if (read_only || waits()) return;
		for (const auto& [sig, place, seg, ref] : open_places)
			if (const size_t type = segs[find(seg)].type; complete_type<node>(type))
				st.said.push_back({ sig, place, type, tau::geth(ref), 0 });
	}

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
		const auto& group = segs[find(s)];
		return group.zero || (group.type && !type_needs_param<node>(group.type));
	}

	std::optional<size_t> width(size_t s) {
		const auto& group = segs[find(s)];
		if (group.type && !type_needs_param<node>(group.type))
			return off_width<node>(group.type);
		if (group.zero) return 0;
		return std::nullopt;
	}

	// Check a computed width before narrowing it to a type parameter.
	// An existing width (including a shift count's) has its own wording.
	bool width_allowed(size_t type, tref where, std::optional<size_t> needed = {}) {
		auto w = needed ? needed : off_width<node>(type);
		if (!w || (!needed && !off_arith_type<node>(type))) return true;
		const size_t cap = pack_type_max_width<node>(type);
		if (*w <= cap) return true;
		fail("`" + off_str<node>(where) + (needed ? "` needs width " : "` has width ")
			+ std::to_string(*w) + ", over the widest bitvector type (width "
			+ std::to_string(cap) + ")");
		return false;
	}

	/// The segment of the top of the scope: an atom's sides.
	size_t top_seg = 0;
	size_t top_type() { return segs[find(top_seg)].type; }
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
				if (sides.size() == 2 && !comparison_sign().empty())
					msg += comparison_casts(type(0), type(1));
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

	/// The sign between the two sides of the atom, with its spaces, empty for a
	/// test as flt(x, y).
	std::string_view comparison_sign() const {
		return print_syntax::of(tau::get(atom).get_type()).sign;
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
			return at(0, left, to).append(comparison_sign())
				+ at(1, right, to);
		};
		std::string msg = ".\n  Write `" + compare(low)
			+ "` to compare modulo 2^" + std::to_string(std::min(lw, rw));
		if (wide) msg += ", or `" + compare(*wide) + "` to compare exactly";
		return msg;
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
		// Beyond the sum of the known widths and increments, two
		// more candidates distinguish a unique width from a whole
		// range. Count each use of an operand: x*x = (x*y)*y
		// with y:bv[8] needs both eights.
		size_t bound = 2;
		auto count_width = [&](size_t x) {
			if (auto w = width(x)) bound = off_detail::sat_add(bound, *w);
		};
		for (size_t h = 0; h < segs.size(); ++h)
			if (find(h) == h) count_width(h);
		for (const auto& c : cons) {
			// A right shift can start contributing bits just above its
			// count, provided a word that wide exists.
			const size_t amount = itm(c.item).amount;
			if (c.k == c_shl || (c.k == c_shr && !resolved(c.a)
				&& amount < pack_type_max_width<node>(fam)))
				bound = off_detail::sat_add(bound, amount);
			// At most a carry, a sign bit and a promotion per operation.
			bound = off_detail::sat_add(bound, 3);
			if (c.k == c_shr) continue;
			count_width(c.a);
			// a shift has one operand, written twice
			if (c.k != c_shl) count_width(c.b);
		}
		const size_t cap = std::min(high, bound);
		std::optional<size_t> found;
		const auto saved_up = up;
		const auto saved_segs = segs;
		for (size_t w = low; w <= cap; ++w) {
			poll_limits();
			auto t = pack_type_with_width<node>(fam,
				static_cast<unsigned short>(w));
			if (!t) break;
			segs[g].type = *t;
			propagate();
			bool ok = !err;
			if (ok) for (size_t h = 0; h < segs.size(); ++h)
				if (find(h) == h && !resolved(h)) { ok = false; break; }
			up = saved_up, segs = saved_segs, err.reset();
			if (!ok) continue;
			if (found) return;
			found = *t;
		}
		if (!found) return;
		segs[g].type = *found;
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
			const auto& term = itm(c.item);
			const auto& left = itm(term.ch.front());
			const auto& right = itm(term.ch.back());
			auto result = [&](size_t x, size_t y) {
				return exact_width(c.k, { left.operand_width(x, sa), sa },
					{ right.operand_width(y, sb), sb }, term.amount).result.width;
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
		if (auto n = literal(k.bf); n && !own) {
			it.literal_count = true;
			it.amount = natural_bits::saturated(*n);
			it.amount = std::min(it.amount,
				off_width<node>(t).value_or(it.amount));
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
		if (!width_allowed(like, itm(c.item).bf, w)) return false;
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
			segs[x].type = segs[x].behind_minus ? without_sign(family) : family;
			guessed |= segs[x].name && (guess
				|| (x != find(to) && reads_signed(family)));
		}
		return !leaves.empty();
	}

	/// The family of the numbers without a sign in the algebra of @p family. A type
	/// whose arithmetic keeps it has one reading.
	size_t without_sign(size_t family) {
		if (!reads_signed(family) || pack_keeps_type<node>(family)) return family;
		const auto t = pack_type_of_reading<node>(family, false, 1);
		return t ? family_of(*t) : family;
	}

	bool incompatible(const con& c, size_t expected, size_t found,
			const std::string& hint = {}) {
		fail("Incompatible type information in " + off_str<node>(itm(c.item).bf)
			+ ", expected " + ba_types<node>::name_or_invalid(expected)
			+ ", found " + ba_types<node>::name_or_invalid(found) + hint);
		return false;
	}

	/// A number that has no type yet, neither written nor from its position.
	bool bare_number(int i) {
		const auto& it = itm(i);
		return (it.kind == i_const || it.kind == i_top) && !resolved(it.seg)
			&& !has_ba_type<node>(it.inner);
	}

	/// The family, then the widths, of this operation. Information flows
	/// back to the operands only where the result determines it.
	bool step(const con& c) {
		const size_t r = find(c.r), a = find(c.a), b = find(c.b);
		if (itm(c.item).opposite())
			for (size_t x : { r, a, b })
				if (is_tau_type<node>(segs[x].type)) return one_type_step(c);
		const auto& args = itm(c.item).ch;
		bool changed = false;
		// In a function a bare number in min or max has the type of the result.
		// Where nothing gives one, see guess_numbers.
		if (function_body && c.k == c_max && complete_type<node>(segs[r].type))
			for (int i : args) if (bare_number(i)) {
				set_type(itm(i).seg, segs[r].type, itm(i).inner);
				if (err) return false;
				changed = true;
			}
		size_t like = 0;
		for (size_t x : { r, a, b }) {
			const size_t t = segs[x].type;
			if (!t) continue;
			if (!off_arith_type<node>(t)) {
				const std::string type = ba_types<node>::name_or_invalid(t);
				const std::string term = off_str<node>(itm(c.item).bf);
				fail(opposite_by_default
					? default_type_message<node>(term, type)
					: no_arithmetic_message<node>(type)
						+ " (value=" + term + ")");
				return false;
			}
			if (!like) like = t;
			else if (pack_owner_index<node>(t) != pack_owner_index<node>(like))
				return incompatible(c, like, t);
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
		// What the result says of an open operand (README, Signed results):
		// an unsigned one has unsigned operands, and a signed sum, product,
		// quotient or remainder a signed one, which beside an unsigned one
		// is the open one. A difference is signed whatever they are, and says
		// only of the number in `-5` what it is.
		// Otherwise it reads like the operand beside it: known where the
		// two have one reading, a guess elsewhere.
		const size_t t = segs[r].type;
		const bool one_reading = c.k == c_shl || c.k == c_max;
		auto unsigned_beside = [&](size_t x) {
			return c.k != c_sub && segs[x].type && !reads_signed(segs[x].type);
		};
		const bool of_result = one_reading || !reads_signed(t);
		if (of_result || unsigned_beside(b)) changed |= give_family(t, a);
		if (of_result || unsigned_beside(a) || segs[b].behind_minus)
			changed |= give_family(t, b);
		changed |= give_family(segs[a].type, b, false, !one_reading);
		changed |= give_family(segs[b].type, a, false, !one_reading);
		const bool sa = reads_signed(segs[a].type);
		const bool sb = reads_signed(segs[b].type);
		auto wa = width(a), wb = width(b);
		if (wa) *wa = itm(args.front()).operand_width(*wa, sa);
		if (wb) *wb = itm(args.back()).operand_width(*wb, sb);
		// an operand of width 0 is the number 0, of either reading
		const bool za = wa && *wa == 0, zb = wb && *wb == 0;
		if (c.k == c_max && segs[a].type && segs[b].type && sa != sb
			&& !za && !zb)
		{
			const auto& term = tau::get(itm(c.item).inner);
			const size_t x = segs[a].type, y = segs[b].type;
			if (!term.value.data)
				return incompatible(c, x, y, mixed_readings_hint<node>(x, y));
			fail("abs is the magnitude of a signed value, and `"
				+ off_str<node>(term.first()) + "` is unsigned");
			return false;
		}
		if (wa && wb) {
			const auto plan = exact_width(c.k, { *wa, sa }, { *wb, sb },
				itm(c.item).amount);
			changed |= set_result(r, plan.result.is_signed,
				plan.result.width, like, c);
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
			else if (t != full) return incompatible(c, full, t);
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
	bool width_zero(size_t s) {
		const auto& g = segs[find(s)];
		return g.zero && (!g.type || type_needs_param<node>(g.type));
	}
	bool zero_of(int i) { return width_zero(itm(i).seg); }

	/// The type of the numbers of both types.
	static size_t common_type(size_t a, size_t b) {
		return !a ? b : !b ? a : comparison_type<node>(a, b).value_or(a);
	}

	/// Gives each term the type that holds its numbers, operands first.
	/// A known zero needs no bits. At a divisor 0 even a quotient of a
	/// bare 0 can be any number of the divisor's type.
	void hold_numbers() {
		for (item& it : items) {
			poll_limits();
			it.held = width_zero(it.seg) ? 0 : segs[find(it.seg)].type;
			if (wrapping) continue;
			if (it.kind == i_arith) hold_result(it);
			else if (it.kind == i_bool) {
				// A complement is taken in the bits of its place.
				if (it.nt == tau::bf_or || it.nt == tau::bf_and || it.nt == tau::bf_xor)
					for (int c : it.ch) it.held = common_type(it.held, itm(c).held);
			} else if (!it.held && !it.ch.empty())
				it.held = bare_cast_type(tau::get(it.inner).get_ba_type(),
					itm(it.ch[0]).held);
			if (err) return;
			// A zero made from other zeros still has their operands. Keep
			// a type to build it at, without adding bits to its parent.
			if (!it.emitted_type()) for (int c : it.ch)
				if (itm(c).work) { it.work = itm(c).work; break; }
		}
	}
	void hold_result(item& it) {
		const size_t a = itm(it.ch.front()).held, b = itm(it.ch.back()).held;
		const size_t like = a ? a : b;
		if (!like && !it.held && it.divides()) {
			// Even a word shifted to zero can give a division by zero its type.
			for (int c : { it.ch.back(), it.ch.front() })
				if (!zero_of(c)) { it.held = type_of(c); return; }
			fail("the width of `" + off_str<node>(it.bf)
				+ "` is not determined: write the type of its divisor (overflow off)");
		}
		if (!like || pack_keeps_type<node>(like)) return;
		auto word = [](size_t t) {
			return word_type{ off_width<node>(t).value_or(0), reads_signed(t) }; };
		const auto plan = exact_width(arithmetic_of<tau>(it.nt), word(a), word(b), it.amount);
		if (!width_allowed(like, it.bf, plan.work)) return;
		size_t bits = it.operand_width(plan.result.width, plan.result.is_signed);
		if (bits != plan.result.width) {
			it.held = 0;
			it.work = a;
			return;
		}
		if (it.nt == tau::bf_shr && plan.result.is_signed && bits)
			it.amount = std::min(it.amount, bits - 1);
		if (!bits && !it.held && it.divides()) {
			// The working width belongs to the result only when the divisor
			// can vanish. A known zero needs no bits in the enclosing operation.
			if (b) {
				const int i = it.ch.back();
				const tref d = build(i);
				if (!d) return;
				// Use the word once. Its conditions belong where the
				// operand is used, inside any enclosing quantifier.
				itm(i).bf = d;
				itm(i).kind = i_typed;
				if (!guards_out.empty())
					operand_guards.emplace(i, std::exchange(guards_out, {}));
				if (nonzero_word<node>(d)) {
					it.work = b;
					return;
				}
			}
			bits = plan.work;
		}
		if (bits) it.held = pack_type_of_reading<node>(like, plan.result.is_signed,
			static_cast<unsigned short>(bits)).value_or(it.held);
		// A quotient or remainder can need more bits to hold an operand than to return
		// its result.
		if (plan.work > off_width<node>(it.held).value_or(0))
			it.work = pack_type_with_width<node>(it.held,
				static_cast<unsigned short>(plan.work)).value_or(0);
	}

	static tref wrap(tref inner, size_t t) {
		return tau::get_typed(tau::bf, inner, t);
	}
	static tref zero_at(size_t t) {
		return wrap(tau::get(node::ba_typed(tau::bf_f, t)), t);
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
	/// The term of the operator @p it over the operands @p ch at the type @p t.
	tref retyped_term(const item& it, const trefs& ch, size_t t) {
		const tref op = retyped(it.inner, ch, t);
		if (segs[find(it.seg)].by_default)
			st.by_default.insert_or_assign(op, it.bf);
		return wrap(op, t);
	}
	/// A cast the width rule inserts (marked exact).
	static tref cast_to(tref bfn, size_t t) {
		return wrap(exact(tau::bf_cast, { bfn }, t), t);
	}
	/// The cast @p inner the user wrote (not marked exact), of @p bfn.
	static tref written_cast(tref inner, tref bfn, size_t t) {
		return wrap(retyped(inner, { bfn }, t), t);
	}

	/// Cast conditions, and nonzero divisors of standalone terms.
	trefs guards_out;
	/// Conditions of operands built early by hold_result, by occurrence.
	std::map<int, trefs> operand_guards;

	struct emit_frame {
		int i;
		std::optional<size_t> want; // fit the result to this type
		size_t count, next = 0;
		std::optional<size_t> operands{}; // absent for operands at their own type
		size_t guards_before = 0;
		trefs got{};
	};

	// Descend in source order using the item's own operand list. Every
	// parent stops at the first failed operand, even in a deeply nested sum.
	tref build(int i, std::optional<size_t> want = {}) {
		std::vector<emit_frame> stack;
		auto open = [&](int index) -> std::optional<tref> {
			const auto& it = itm(index);
			if (want && !it.emitted_type()) return zero_at(*want);
			poll_limits();
			if (err) return nullptr;
			emit_frame f{ index, want, it.ch.size() };
			if (auto leaf = build_plan(f)) return leaf;
			stack.push_back(std::move(f));
			return std::nullopt;
		};
		auto result = open(i);
		for (;;) {
			if (result) {
				tref e = *result;
				if (e && want && tau::get(e).get_ba_type() != *want) e = cast_to(e, *want);
				if (!e) return nullptr;
				if (stack.empty()) return e;
				stack.back().got.push_back(e);
			}
			auto& f = stack.back();
			const auto& it = itm(f.i);
			if (f.next < f.count) {
				const int c = it.ch[f.next++];
				// Earlier arguments have priority in the diagnostic.
				if (it.kind == i_call && zero_of(c)) {
					fail("the width of the argument `"
						+ off_str<node>(itm(c).bf) + "` of `"
						+ off_str<node>(it.bf) + "` is not determined: write "
						"its type");
					return nullptr;
				}
				want = f.operands;
				// An argument has the type of its parameter.
				if (it.kind == i_call && itm(c).held != type_of(c)) want = type_of(c);
				result = open(c);
			} else if (it.fallback >= 0 && f.next == f.count) {
				++f.next;
				want = type_of(f.i);
				result = open(it.fallback);
			} else {
				want = f.want;
				result = build_close(f);
				stack.pop_back();
			}
		}
	}

	// A finished leaf (nullptr on failure), or an open frame for its children.
	std::optional<tref> build_plan(emit_frame& f) {
		auto& it = itm(f.i);
		const size_t t = it.emitted_type();
		switch (it.kind) {
		case i_typed:
			if (auto g = operand_guards.extract(f.i); !g.empty()) {
				if (guards_out.empty()) guards_out.swap(g.mapped());
				else guards_out.insert(guards_out.end(), g.mapped().begin(), g.mapped().end());
			}
			return it.bf;
		case i_var: return wrap(update_tref<node>(it.inner, t), t);
		case i_const: {
			auto value = read_constant_as<node>(it.inner, t);
			// A number behind a minus that does not fit its type without sign
			// (bv[7] for int[8]) is read again at the signed type one bit wider,
			// so that a refusal of `-128` names int[8], not 128 outside bv[7]
			if (const auto w = off_width<node>(t); w && segs[find(it.seg)].behind_minus
				&& std::holds_alternative<parse_error>(value))
					if (const auto own = pack_type_of_reading<node>(t, true,
						static_cast<unsigned short>(*w + 1)))
							value = read_constant_as<node>(it.inner, *own);
			if (take_error(err, value)) return nullptr;
			return wrap(std::get<tref>(value), t);
		}
		case i_top: case i_bottom:
			return wrap(tau::get(it.inner).get_ba_type() == t ? it.inner
				: tau::get(node::ba_typed(it.kind == i_top ? tau::bf_t : tau::bf_f, t)), t);
		case i_bool: f.operands = t; break;
		case i_arith: return plan_arith(f, t);
		case i_cast:
			if (!itm(it.ch[0]).emitted_type()) f.operands = t;
			break;
		case i_call: break;
		case i_quant: {
			const auto& in = tau::get(it.inner);
			for (size_t c = 0; c < it.binders.size(); ++c) {
				subtree_map<node, tref> vs;
				for (tref v : it.binders[c])
					vs.emplace(v, update_tref<node>(v, t));
				f.got.push_back(vs.empty() ? in.child(c)
					: rewriter::replace<node>(in.child(c), vs));
			}
			f.guards_before = guards_out.size();
			f.operands = t;
			break;
		}
		}
		return std::nullopt;
	}

	/// The quantifier @p it, of type @p t, has a value where its body has
	/// one at every value of its variables: it is the join or the meet of
	/// all of them. So each condition of the body, those of guards_out from
	/// @p first on, is asked for all values of the variables it reads, and
	/// leaves the quantifier without them.
	void close_guards(const item& it, size_t t, size_t first) {
		for (size_t i = first; i < guards_out.size(); ++i)
			for (tref v : it.binders | std::views::join | std::views::reverse)
				guards_out[i] = condition_under_binder<node>(update_tref<node>(v, t), guards_out[i]);
	}

	/// The item of @p f with all operands built.
	tref build_close(emit_frame& f) {
		item& it = itm(f.i);
		const size_t t = it.emitted_type();
		switch (it.kind) {
		case i_bool: return retyped_term(it, f.got, t);
		case i_quant: {
			close_guards(it, t, f.guards_before);
			return wrap(tau::get_typed(static_cast<typename node::type>(
				it.nt), f.got, t), t);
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
		case i_arith: return close_arith(f, t);
		case i_call: return close_call(f, t);
		default: break;
		}
		return nullptr;
	}

	/// Build operands at the working type chosen during inference.
	std::optional<tref> plan_arith(emit_frame& f, size_t t) {
		item& it = itm(f.i);
		if (wrapping) {
			if (it.nt == tau::bf_div) {
				auto q = quotient_as_constant<node>(it.inner, t);
				if (auto bad = std::get_if<parse_error>(&q)) {
					err = *bad;
					return nullptr;
				}
				if (tref c = std::get<tref>(q)) return wrap(c, t);
			}
			if (it.literal_count) f.count = 1;
			return std::nullopt;
		}
		f.operands = it.work ? it.work : t;
		return std::nullopt;
	}

	tref close_arith(emit_frame& f, size_t t) {
		const auto& it = itm(f.i);
		if (it.opposite() && is_tau_type<node>(t))
			return wrap(tau::get_typed(tau::bf_neg, f.got[1], t), t);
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
			return retyped_term(it, f.got, t);
		}
		const bool shift = separate_operand<tau>(it.nt, 1);
		if (pack_keeps_type<node>(t)) {
			// The lowering reports a shift of such a type.
			if (shift) f.got.push_back(tau::get(it.inner).second());
			return wrap(retyped(it.inner, f.got, t), t);
		}
		const size_t mt = f.operands.value_or(0);
		// Inference runs with hooks off. Keep the operands of a known
		// zero until the comparison has accounted for their names and
		// missing steps. The ordinary meet hook then folds it to zero.
		if (!it.held && it.work)
			return tau::build_bf_and(f.got[0], shift ? zero_at(mt) : f.got[1]);
		if (shift) {
			tref k = amount_at(it.amount, mt);
			if (!k) return nullptr;
			f.got.push_back(k);
		}
		if (it.divides() && !nonzero_word<node>(f.got[1])) {
			if (standalone) guards_out.push_back(tau::build_bf_neq(f.got[1], zero_at(mt)));
			// A call can supply a literal zero. Keep both operands
			// through constant folding and the conversion to magnitudes
			// of a signed division. The question removes the parentheses.
			else for (tref& x : f.got) x = wrap(exact(tau::bf_parenthesis, { x }, mt), mt);
		}
		tref op = wrap(exact(it.nt, f.got, mt), mt);
		return mt == t ? op : cast_to(op, t);
	}

	/// The written amount @p k of a shift as a constant of type @p t.
	tref amount_at(size_t k, size_t t) {
		if (k == 0) return zero_at(t);
		// The count is unsigned even when stored at a signed working type.
		const size_t bits = static_cast<size_t>(std::bit_width(k));
		const auto text = reads_signed(t) && bits == off_width<node>(t)
			? "#b" + std::bitset<64>(k).to_string().substr(64 - bits)
			: std::to_string(k);
		auto parsed = constant_read_with_hooks<node>(dict(text), t);
		if (!parsed.has_value() || !parsed.value()) {
			note_pending_failure(std::move(parsed));
			fail("the shift amount " + std::to_string(k)
				+ " does not fit " + off_type_name<node>(t));
			return nullptr;
		}
		return wrap(parsed.value(), t);
	}

	tref close_call(emit_frame& f, size_t t) {
		const auto& it = itm(f.i);
		const auto& r = tau::get(tau::get(it.inner).first());
		trefs ch;
		for (tref c : r.children()) {
			const auto& ct = tau::get(c);
			if (ct.is(tau::ref_args)) {
				trefs args = ct.get_children();
				for (size_t k = 0; k < args.size(); ++k)
					args[k] = build_ref_arg<node>(args[k], f.got[k]);
				ch.push_back(tau::get(tau::ref_args, args));
			} else if (ct.is(tau::fp_fallback) && it.fallback >= 0)
				ch.push_back(tau::get(tau::fp_fallback, f.got[it.ch.size()]));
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

	/// The numbers of the function wait for the type of a parameter, its own or that of one
	/// from which its type can follow, and a call may still give the result.
	bool parameters_wait = false, open_result = false;
	/// A bare number waits for a type that a name or a call may still get.
	bool numbers_wait = false;

	/// Where nothing gives min or max a type in a function, a bare number in it takes
	/// that of the operand beside it, and the widest of these where several operations
	/// give one result, as in `min(x, {3}) & max(y, {9})`. What can still get a type
	/// from elsewhere comes first: the result, a name or a call at it or below it.
	/// True when a number has a type now.
	bool guess_numbers() {
		numbers_wait = false;
		if (wrapping || !function_body) return false;
		// By result: the last constraint that computes it, and those with a number.
		struct computation { size_t last = 0; std::vector<size_t> numbers; };
		std::map<size_t, computation> open;
		bool any = false;
		for (size_t i = 0; i < cons.size(); ++i) {
			const auto& c = cons[i];
			if (resolved(c.r)) continue;
			auto& here = open[find(c.r)];
			here.last = i;
			const auto& args = itm(c.item).ch;
			if (c.k == c_max && (bare_number(args.front()) || bare_number(args.back())))
				here.numbers.push_back(i), any = true;
		}
		if (!any) return false;
		std::vector<char> later(segs.size());
		for (size_t s = 0; s < segs.size(); ++s) later[s] = segs[s].name;
		for (const auto& it : items)
			if (it.kind == i_call || it.kind == i_cast) later[find(it.seg)] = true;
		for (const auto& place : open_places) later[find(place.seg)] = true;
		if (open_result) later[find(top_seg)] = true;
		// The operands of a constraint stand before it, so one pass is enough.
		bool given = false;
		for (size_t i = 0; i < cons.size() && !err; ++i) {
			poll_limits();
			const auto& c = cons[i];
			if (given) step(c);
			if (err || resolved(c.r)) continue;
			const size_t r = find(c.r);
			for (size_t x : { c.a, c.b })
				if (!resolved(x) && later[find(x)]) later[r] = true;
			const auto& here = open.at(r);
			if (here.last != i || here.numbers.empty()) continue;
			if (later[r] && (parameters_wait || st.round < st.counts)) {
				numbers_wait = numbers_wait || !parameters_wait;
				continue;
			}
			size_t type = 0;
			for (size_t k : here.numbers) for (int o : itm(cons[k].item).ch)
				if (complete_type<node>(type_of(o))) type = common_type(type, type_of(o));
			if (!type) continue;
			for (size_t k : here.numbers) for (int o : itm(cons[k].item).ch)
				if (bare_number(o)) set_type(itm(o).seg, type, itm(o).inner);
			for (size_t k : here.numbers) if (!err) step(cons[k]);
			given = true;
		}
		return given;
	}

	void solve_with_numbers() {
		do solve();
		while (!err && !waits() && guess_numbers());
	}

	/// Without a definition a call gives its type to its arguments and
	/// they to the call (types_from_calls). A sum gives the call
	/// none: the parameter can be wider.
	void guess_apart() {
		auto take = [&](size_t to, size_t from) {
			const size_t type = segs[find(from)].type;
			auto& group = segs[find(to)];
			if (group.type || !type || !resolved(from)) return;
			group.type = type;
			guessed = true;
		};
		for (const auto& [argument, call] : apart | std::views::reverse)
			if (!produced(argument)) take(call, argument);
		for (const auto& [argument, call] : apart) take(argument, call);
	}

	/// The opposite of a term that nothing gives a type takes the default one, as
	/// the term alone would: type tau has it, though no other arithmetic. Without
	/// defaults it stays open. Beside a type it needs a width, as arithmetic does.
	bool default_opposites() {
		bool given = false;
		for (const con& c : cons) if (itm(c.item).opposite()) {
			const size_t groups[] = { find(c.r), find(c.a), find(c.b) };
			const bool typed = std::ranges::any_of(groups,
				[&](size_t s) { return segs[s].type != 0; });
			for (size_t s : groups) {
				if (typed) segs[s].arithmetic = true;
				else segs[s].zero = false;
			}
			if (!typed && default_type)
				segs[groups[0]].type = default_type, given = true;
		}
		return given;
	}

	// All links and names are known before the first operand is rebuilt.
	bool finish_types() {
		solve_with_numbers();
		if (!err && !apart.empty()) {
			guess_apart();
			if (guessed) solve_with_numbers();
		}
		if (!err && default_opposites()) {
			opposite_by_default = !default_of_parameter;
			solve();
		}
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
			if (!group.type && !group.zero && !required && default_type) {
				group.type = default_type;
				group.by_default = !default_of_parameter;
			}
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
		if (!err) say_types();
		if (err || !complete || waits()) return false;
		hold_numbers();
		if (!err && !wrapping) check_arith_types();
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
		tref e = itm(top).held == result ? build(top) : build(top, result);
		if (!e || err) return { bfn, false };
		return { e, true };
	}

	/// A result of width 0 is the zero of the integer type receiving it.
	/// On its own, represent it by one bit of its family.
	size_t top_zero_type(size_t context = 0) {
		size_t fam = top_type();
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
		if (wrapping || !err) return first;
		auto moved = shift_digits(a);
		if (moved.empty()) return first;
		term_typer again(resolver, fsyms, st, read_only);
		again.default_type = default_type;
		again.moved_amounts = std::move(moved);
		auto second = again.type_atom_once(a);
		if (again.err || !second.second) return first;
		err.reset();
		guards_out = std::move(again.guards_out);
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
		size_t t = 0;
		for (int i : sides) t = common_type(t, itm(i).held);
		if (!t) t = top_zero_type();
		trefs ch;
		for (int s : sides) {
			tref e = build(s, t);
			if (!e) return { a, false };
			ch.push_back(e);
		}
		return { tau::get(tau::get(a).value, ch), true };
	}

	static std::string sym_name(const rr_sig& sig) {
		return std::string(dict(sig.name));
	}

	/// Every arithmetic operator is of a family with arithmetic, and no
	/// width of the term is over the widest type, whether written or
	/// computed.
	void check_arith_types() {
		for (size_t g = 0; g < segs.size(); ++g) {
			if (find(g) != g || !segs[g].type) continue;
			tref where = segs[g].culprit ? segs[g].culprit : (top_bf ? top_bf : atom);
			if (!width_allowed(segs[g].type, where)) return;
		}
	}

	/// A computed call can still supply an argument or result type.
	/// The preliminary reading waits only for definitions outside this tree.
	bool waits_for_call(bool outside = false) {
		auto waiting = [&](const auto& place) {
			return (!outside || !st.heads.contains(place.sig)) && !resolved(place.seg);
		};
		return std::ranges::any_of(open_places, waiting)
			|| std::ranges::any_of(items, [&](const item& it) {
				return it.kind == i_call && st.computed.contains(it.sig) && waiting(it); });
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
		// The definition of a function can still type what stands beside its call.
		if (waits_for_call())
			for (const auto& [k, s] : var_keys) if (!resolved(s))
				st.beside_calls.push_back(resolver.scoped.insert(k));
		// What stands at one place has one type (waits_for_result).
		auto names_at = [&](size_t place, const auto& note) {
			if (!resolved(place)) for (const auto& [k, s] : var_keys) if (find(s) == find(place))
				if (const size_t name = is_io_var<node>(k)
					? get_var_name_sid<node>(k) : function) note(name);
		};
		auto hand = [&](size_t to, const rr_sig& called) {
			if (st.computed.contains(called)
				&& !complete_type<node>(declared_function_type(fsyms, called)))
					st.now.handed.emplace(to, called.name);
		};
		for (const auto& [sig, place, seg, ref] : open_places) {
			names_at(seg, [&, f = sig.name](size_t name) {
				st.now.follows.emplace(name, f), st.now.handed.emplace(f, name); });
			if (place && !resolved(seg)) for (const auto& called : calls_in<node>(
				(tt(ref) | tau::ref_args || tau::ref_arg).values()[place - 1]))
					hand(sig.name, called);
		}
		for (const auto& it : items) if (it.kind == i_call) names_at(it.seg, [&](size_t name) {
			st.now.follows.emplace(name, it.sig.name), hand(name, it.sig); });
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

	natural_bits::level_map moved_amounts;

	// Only the untyped zero has width zero. Each coefficient must type
	// independently of the widths that moving its shift will change.
	struct digit_reader {
		term_typer& typer;
		trefs factors;
		static constexpr bool source_order = true;

		bool accept(const tau& b, size_t nt) const {
			if (nt == tau::bf_add) poll_limits();
			return b.is(tau::bf) && b.children_size() == 1;
		}
		bool fixed(const tau&) const { return false; }
		bool zero(const tau& op) const {
			if (!op.is(tau::bf_f)) return false;
			const size_t t = get_effective_ba_type<node>(op.get());
			return !t || is_untyped<node>(t);
		}
		bool level(const tau& op, std::optional<big_int>& k) const {
			if (op.children_size() == 2) k = typer.literal(op.second());
			return true;
		}
		std::optional<size_t> width(tref f) {
			if (tau::get(f).find_top([](tref x) {
				const auto& t = tau::get(x);
				return t.is(tau::bf_cast) || t.is(tau::bf_ref)
					|| t.is(tau::bf_fall) || t.is(tau::bf_fex); }))
				return std::nullopt;
			term_typer alone(typer.resolver, typer.fsyms, typer.st, true);
			if (!alone.type_term(f, 0).second || alone.err || alone.operand_zero)
				return std::nullopt;
			const size_t t = alone.top_type();
			auto w = off_width<node>(t);
			if (!w || !*w || reads_signed(t) || !off_arith_type<node>(t))
				return std::nullopt;
			factors.push_back(f);
			return w;
		}
	};

	natural_bits::level_map shift_digits(tref a) {
		const auto& n = tau::get(a);
		digit_reader digits{ *this, {} };
		auto moved = natural_bits::shift_levels(n, n.children_size(), 0, digits);
		if (moved.empty()) return {};
		// Retyping replaces amounts by value, so a moved amount must
		// never occur inside a coefficient.
		for (tref f : digits.factors)
			if (tau::get(f).find_top([&](tref x) {
				const auto& op = tau::get(x);
				if (!op.is(tau::bf_shl) || op.children_size() != 2) return false;
				auto k = literal(op.second());
				return k && moved.contains(*k); }))
				return {};
		return moved;
	}
};

} // namespace idni::tau_lang
