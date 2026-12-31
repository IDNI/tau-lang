// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BA_TYPES_INFERENCE_TMPL_H__
#define __IDNI__TAU__BA_TYPES_INFERENCE_TMPL_H__

#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <utility>
#include <unordered_set>
#include <variant>
#include <vector>
#include <ranges>
#include <cctype>
#include <limits.h>

#include "global_limits.h"
#include "scoped_value.h"
#include "tau_tree.h"
#include "union_find.h"
#include "ba_types.h"
#include "boolean_algebras/ba_pack_traits.h"
#include "type_scoped_resolver.h"
#include "ltl_aba_limits.h"
#include "parse_error_hint.h" // time_as_argument
#include "second_order/so_link_operators.h"
#include "natural_bits.h"
#include "arithmetic_width.h"
#include <set>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "inference"

namespace idni::tau_lang {

// The normal-form and tree extractor headers follow this one.
template <NodeType node> struct definitions;
template <NodeType node> tref fuse_constants(tref fm);
template <NodeType node> bool reads_ltl_guard_stream(tref n);
template <NodeType node> bool is_semantic_operator(tref n);
template <NodeType node, bool any_string = false> bool is_unread_tau_constant(tref x);

// A ba_constant whose source text could not be parsed under the type id
// that inference assigned to it, or an element annotated with a type the
// pack does not own.
struct parse_error {
	/// The ba_constant, or the annotated element.
	tref element;
	/// The type it failed to parse under, or the annotated type.
	size_t type_id;
	/// What the BA parser reported, when it reported anything.
	std::shared_ptr<report> detail = nullptr;
	/// The annotation names a type the pack does not own: nothing was
	/// parsed.
	bool unknown_type = false;
	/// A refusal with a message of its own: nothing was parsed, and the
	/// message replaces the one of an unparsable constant.
	std::string message{};
};

// Whether @p s is a number as it is written without braces: 5, 255, 0.5.
inline bool is_plain_number(std::string_view s) {
	const size_t dot = s.find('.');
	auto digits = [](std::string_view d) {
		return !d.empty() && std::ranges::all_of(d, [](char c) {
			return c >= '0' && c <= '9'; }); };
	return dot == s.npos ? digits(s)
		: digits(s.substr(0, dot)) && digits(s.substr(dot + 1));
}

// The parse report of a failed get_ba_constant_from_source, kept for the
// parse_error it turns into.
inline std::shared_ptr<report> parse_detail(result<tref>&& parsed) {
	return std::make_shared<report>(std::move(parsed).report());
}

// A type that names a parameterized family but never acquires the
// parameter: neither its own annotation, nor a cast's operand, supplies one.
struct incomplete_type_error {
	/// The node carrying the type.
	tref element;
	/// The parameterless family type.
	size_t type_id;
};

// A type error of the width rule of `overflow off`
// (ba_types_inference_off.tmpl.h), with its own message.
struct width_error {
	std::string message;
};

// Node kind -> (canonized node -> type id); see get_typeable_type_ids_by_type.
template<NodeType node>
using typeables_type_id_map = std::map<size_t, subtree_map<node, size_t>>;

// These leaves take a type from a scope. A reference also constrains
// the scope, but its wrapper gets its type from the call.
template <NodeType node>
constexpr bool typeable_leaf(size_t nt) {
	using tau = tree<node>;
	return nt == tau::variable || nt == tau::ba_constant
		|| nt == tau::bf_t || nt == tau::bf_f;
}

template <NodeType node>
bool is_typeable(tref t) {
	const auto nt = tree<node>::get(t).get_type();
	return nt == tree<node>::ref || typeable_leaf<node>(nt);
}

// `true` when @p type_id is not a complete type of its family: a
// parameterized family with no parameter of its own (the pack supplies no
// default for it any more), or a parameter on a family that takes none.
template <NodeType node>
bool type_needs_param(size_t type_id) {
	using tau = tree<node>;
	// Type ids are stable. Check the family once, even when a name
	// occurs in many scopes and is visited in several typing rounds.
	enum : unsigned char { unknown, complete, incomplete };
	static std::vector<unsigned char> known;
	if (type_id < known.size() && known[type_id] != unknown)
		return known[type_id] == incomplete;
	auto type_tree = ba_types<node>::type_tree(type_id);
	// an invalid id needs nothing; its report waits for the next boundary
	if (!type_tree.has_value())
		return note_pending_failure(std::move(type_tree)), false;
	bool needs = pack_type_family_incomplete<node>(type_id, type_tree.value());
	// `sbf[8]`: the owner reads no parameter where the tree has one
	if (!needs && type_tree.value()
		&& tau::get(type_tree.value()).find_top(is<node, tau::subtype>)) {
		auto family = pack_type_family_param<node>(type_tree.value());
		needs = family && !family->second.has_value();
	}
	if (type_id >= known.size()) known.resize(type_id + 1, unknown);
	known[type_id] = needs ? incomplete : complete;
	return needs;
}

// A family alone can constrain a term, but cannot settle a call or stream.
template <NodeType node>
bool complete_type(size_t type) {
	return type && !is_untyped<node>(type) && !type_needs_param<node>(type);
}

template <NodeType node>
void default_typing_message(tref var, tref env, const bool bv = false) {
	const size_t type = tree<node>::get(var).get_ba_type();
	LOG_DEBUG << (bv ? "Default bv width given to " : "Default type given to ")
		<< LOG_FM(var) << ": " << LOG_BA_TYPE(type)
		<< ", in " << LOG_FM(env);
}

// canonize is the type-inference KEY builder -- it untypes,
// unwraps a `bf` wrapper, and rewrites any io_var to
// variable(io_var(var_name)) DROPPING the offset/shift. That last part is
// load-bearing: it is what makes typed history entries of one stream match
// across time points, so scope maps stay per-stream, not per-instant.
template<NodeType node>
tref canonize(tref t) {
	using tau = tree<node>;
	using tt = tau::traverser;

	// A bf_cast is keyed as itself: its target type IS its identity (two
	// casts of one operand to different widths are different members of a
	// scope), and stripping it would also make a conflict report print the
	// cast as "(bv[0]) x" instead of what the user wrote.
	if (tau::get(t).is(tau::bf_cast)) return t;
	tref new_t = untype<node>(t);
	if (tau::get(new_t).is(tau::bf)) new_t = tau::trim(new_t);
	if (auto var_name = tt(new_t) | tau::io_var | tau::var_name | tt::ref; var_name)
		new_t = tau::get(tau::variable, tau::get(tau::io_var, { var_name }));
	return new_t;
}

// is_uconst recognizes the name itself. The variable around it bears the type.
template <NodeType node>
bool uconst_variable(const tree<node>& t) {
	return t.is(tree<node>::variable) && t.child_is(tree<node>::uconst_name);
}

// A variable can carry the reading of a bare cast between rounds.
template<NodeType node>
bool is_processed(tref n) {
	const auto& t = tree<node>::get(n);
	return t.get_ba_type() && (!t.is(tree<node>::variable)
		|| !type_needs_param<node>(t.get_ba_type()));
}

// Look through the wrappers of a head or call, including a formula
// reclassified as a term. A type beside the value is an annotation.
// A unary operation such as ! is part of the value and stays.
template <NodeType node>
tref definition_head_ref(tref n) {
	using tau = tree<node>;
	while (n) {
		const auto& t = tau::get(n);
		if (!(t.is(tau::bf) || t.is(tau::bf_ref)
			|| t.is(tau::wff) || t.is(tau::wff_ref))) break;
		if (t.children_size() == 1) { n = t.first(); continue; }
		tref value = nullptr;
		for (tref c : t.children()) {
			if (tau::get(c).is(tau::typed)) continue;
			if (value) return n;
			value = c;
		}
		if (!value) break;
		n = value;
	}
	return n;
}

// A reference under those wrappers, or nullptr for any other expression.
template <NodeType node>
tref unwrap_to_ref(tref n) {
	n = definition_head_ref<node>(n);
	return n && tree<node>::get(n).is(tree<node>::ref) ? n : nullptr;
}

// Whether node type @p nt is an order comparison of terms.
template <NodeType node>
constexpr bool is_order_comparison_nt(size_t nt) {
	using tau = tree<node>;
	return nt == tau::bf_lt || nt == tau::bf_nlt || nt == tau::bf_lteq
		|| nt == tau::bf_nlteq || nt == tau::bf_gt || nt == tau::bf_ngt
		|| nt == tau::bf_gteq || nt == tau::bf_ngteq
		|| nt == tau::bf_interval;
}

// These are the inner comparison nodes, including intervals and float
// tests. is_atomic_fm instead recognizes a formula wrapper.
template <NodeType node>
constexpr bool inference_atom(size_t nt) {
	using tau = tree<node>;
	return nt == tau::bf_eq || nt == tau::bf_neq || nt == tau::bf_float_test
		|| is_order_comparison_nt<node>(nt);
}

// A numeric operation without a width rule shares its operands' type
// like a Boolean operation, but still requires an algebra with arithmetic.
enum class term_operation { none, boolean, numeric, arithmetic, quantifier };

template <NodeType node>
constexpr term_operation term_operator_nt(size_t nt) {
	using tau = tree<node>;
	if (arithmetic_of<tau>(nt) != arithmetic_op::c_none)
		return term_operation::arithmetic;
	if (nt == tau::bf_and || nt == tau::bf_or || nt == tau::bf_xor
		|| nt == tau::bf_neg) return term_operation::boolean;
	if (nt == tau::bf_nand || nt == tau::bf_nor || nt == tau::bf_xnor
		|| nt == tau::bf_float_op) return term_operation::numeric;
	if (nt == tau::bf_fall || nt == tau::bf_fex) return term_operation::quantifier;
	return term_operation::none;
}

// A parent that types its own operands opens no separate scope for them.
template<NodeType node>
bool is_top_level_bf(tref parent) {
	if (!parent) return true;
	const auto nt = tree<node>::get(parent).get_type();
	return term_operator_nt<node>(nt) == term_operation::none && !inference_atom<node>(nt);
}

// Keep the first incompatible operand and the position that supplied
// its expected type. A repeated annotation of one name has no other source.
template <NodeType node>
std::optional<inference_error> unify_operand(size_t& type, size_t own,
		tref where, tref source = nullptr) {
	auto u = unify<node>(type, own);
	if (!u.has_value())
		return inference_error{where, type, own, std::move(u).report(), source};
	type = u.value();
	return std::nullopt;
}

// A repeated name in a scope must have compatible annotations.
template <NodeType node>
std::variant<typeables_type_id_map<node>, inference_error> collect_typeables(
		const trefs& typeables) {
	using tau = tree<node>;
	typeables_type_id_map<node> by_kind;
	for (tref x : typeables) {
		const size_t own = get_effective_ba_type<node>(x);
		auto& group = by_kind[tau::get(x).get_type()];
		auto [it, added] = group.try_emplace(canonize<node>(x), own);
		if (added) continue;
		if (auto e = unify_operand<node>(it->second, own, x)) return *e;
	}
	return by_kind;
}

// An index in an offset is outside the binder's algebra.
template <NodeType node>
trefs binder_variables(tref binder) {
	using tau = tree<node>;
	return tau::get(binder).select_all_until(
		is<node, tau::variable>, is<node, tau::offset>);
}

template <NodeType node>
std::variant<typeables_type_id_map<node>, inference_error>
get_typeable_type_ids_by_type(tref binder) {
	return collect_typeables<node>(binder_variables<node>(binder));
}

// Only a bare alias can inherit its kind from term uses of its head.
// A genuine formula body stays a predicate even if a call uses it as a term.
template<NodeType node>
bool is_functional_relation(tref n, const auto& function_symbols) {
	const auto& t = tree<node>::get(n);
	if (!t.is(tree<node>::rec_relation)) return false;
	if (!is_untyped_tref<node>(t.first()) || t[0].is_term()
		|| !is_untyped_tref<node>(t.second()) || t[1].is_term()) return true;
	if (!unwrap_to_ref<node>(t.second())) return false;
	tref head = unwrap_to_ref<node>(t.first());
	return head && function_symbols.contains(get_rr_sig<node>(head));
}

// Only an exact declaration supplies the type of a function call.
inline size_t declared_function_type(
	const std::map<rr_sig, size_t>& symbols,
	const rr_sig& sig) {
	auto it = symbols.find(sig);
	return it == symbols.end() ? 0 : it->second;
}

// The type that the definitions give a call of @p sig, 0 for none. The fixed point of
// an indexed family has the type written at its call. Without an argument there is no
// name whose type would be open, and it has the type of the family, unless one of the
// @p heads of the text is a definition of its own for it.
template <NodeType node>
size_t called_function_type(const std::map<rr_sig, size_t>& symbols,
	const std::set<rr_sig>& heads, const rr_sig& sig)
{
	if (sig.offset_arity || sig.arg_arity || heads.contains(sig))
		return declared_function_type(symbols, sig);
	auto it = find_called(symbols, sig, [](const size_t& type) {
		return type != 0 && !is_untyped<node>(type); });
	return it == symbols.end() ? 0 : it->second;
}

// Whether the call @p n is one of a function. A signature recorded without a
// type still identifies a function. An indexed family gives its kind to a call
// without an index only where no definition is @p stated for the call's own
// signature, whose kind the call has.
template<NodeType node>
bool is_functional_ref(tref n, const auto& function_symbols, const auto& stated) {
	using tau = tree<node>;
	using tt = tau::traverser;
	const rr_sig sig = get_rr_sig<node>(n);
	if (!is_untyped_tref<node>(n) || function_symbols.contains(sig)
		|| (!stated(sig) && find_called(function_symbols, sig)
			!= function_symbols.end())) return true;
	if (!has_fallback<node>(n)) return false;
	tref fallback = tt(n) | tau::fp_fallback | tt::first | tt::ref;
	return tau::get(n).is_term() || !is_untyped_tref<node>(fallback)
		|| tau::get(fallback).is_term();
}

// What a term or a comparison of a point type may not hold.
enum class point_misuse {
	end,       // a bare 0 or 1
	operation, // a Boolean operator (&, |, ', ^, fex, fall)
	order      // an order comparison of points that have no order
};

// The first part of @p n that a point type, one that is no Boolean algebra
// (qlt, str), does not have, and what is wrong with it; nullopt when there is
// none. A bare 0 or 1 that the type reads as one of its points
// (pack_bare_end_point) is replaced in @p n by that point instead.
template<NodeType node>
std::optional<std::pair<tref, point_misuse>> point_type_misuse(tref& n) {
	using tau = tree<node>;
	std::optional<std::pair<tref, point_misuse>> bad;
	subtree_map<node, tref> points;
	auto visit = [&](tref x) {
		if (bad) return false;
		const auto& t = tau::get(x);
		const bool end = t.is(tau::bf_t) || t.is(tau::bf_f);
		// a Boolean-function quantifier is a join (fex) or a meet (fall)
		const bool fq = t.is(tau::bf_fex) || t.is(tau::bf_fall);
		if (is_order_comparison_nt<node>(t.value.nt)) {
			if (!pack_type_is_equality_only<node>(find_ba_type<node>(x)))
				return true;
			bad = std::pair{ x, point_misuse::order };
			return false;
		}
		if (!end && !is_boolean_operation<node>(x)) return true;
		const size_t type = fq ? find_ba_type<node>(x) : t.get_ba_type();
		if (!type || !pack_type_is_non_aba_omcat<node>(type)) return true;
		if (end) {
			if (tref p = pack_bare_end_point<node>(type,
				t.is(tau::bf_t)))
			{
				points.emplace(x, p);
				return true;
			}
		}
		bad = std::pair{ x, end ? point_misuse::end
			: point_misuse::operation };
		return false;
	};
	pre_order<node>(n).visit_unique(visit);
	if (!bad && !points.empty()) n = rewriter::replace<node>(n, points);
	return bad;
}

// Defined with the other operations on widths below.
template <NodeType node> std::optional<size_t> off_width(size_t type);
template <NodeType node> std::string off_type_name(size_t type);

// The integer type that holds every value on either side, if one exists.
// A bv beside an int needs one more bit. Clamping that width to the
// largest int would change the numbers the proposed cast compares.
template <NodeType node>
std::optional<size_t> comparison_type(size_t a, size_t b) {
	const auto wa = off_width<node>(a), wb = off_width<node>(b);
	if (!wa || !wb || pack_keeps_type<node>(a) || pack_keeps_type<node>(b))
		return std::nullopt;
	const bool ua = pack_ends_order<node>(a), ub = pack_ends_order<node>(b);
	if (ua == ub) {
		if (*wa == *wb) return std::nullopt;
		const size_t wide = *wa > *wb ? a : b;
		const auto widened = pack_type_with_width<node>(wide == a ? b : a,
			static_cast<unsigned short>(std::max(*wa, *wb)));
		if (widened != wide) return std::nullopt;
		return wide;
	}
	const size_t width = std::max(*wa + ua, *wb + ub);
	if (width > pack_type_max_width<node>(a)) return std::nullopt;
	return pack_type_of_reading<node>(a, true, static_cast<unsigned short>(width));
}

// What to write where two types of numbers of one algebra meet.
template <NodeType node>
std::string mixed_readings_hint(size_t a, size_t b) {
	const auto algebra = pack_owner_index<node>(a);
	if (!algebra || algebra != pack_owner_index<node>(b)) return {};
	const auto both = comparison_type<node>(a, b);
	if (!both) return {};
	const std::string name = off_type_name<node>(*both);
	if (pack_ends_order<node>(a) == pack_ends_order<node>(b))
		return ". Two widths meet through a cast: `(" + name
			+ ")` before the narrower value keeps its number";
	return ". A signed and an unsigned value meet through a cast: `(" + name
		+ ")` on both keeps the numbers";
}

template <NodeType node>
bool top_needs_literal(tref x) {
	const auto& t = tree<node>::get(x);
	return t.is(tree<node>::bf_t) && t.get_ba_type()
		&& !pack_bare_one_refusal<node>(t.get_ba_type()).empty();
}

// The bare `1`s of a tree typed before, at a type that refuses a bare `1`
// (all ones of int[n]), as the constants they stand for: every `1` of such a
// type that the inference of @p n then leaves is one the text writes.
template <NodeType node>
tref typed_tops_as_constants(tref n) {
	using tau = tree<node>;
	if (!n || !tau::get(n).find_top(top_needs_literal<node>)) return n;
	subtree_map<node, tref> changes;
	use_hooks_guard<node> hooks_off(false);
	for (tref x : tau::get(n).select_all(top_needs_literal<node>)) {
		const size_t type = tau::get(x).get_ba_type();
		auto text = node::ba::one(get_ba_type_tree<node>(type));
		if (!text.has_value()) continue;
		auto c = tau::get_ba_constant_from_source(dict(text.value()), type);
		if (c.has_value() && c.value()) changes.emplace(x, c.value());
	}
	return changes.empty() ? n : rewriter::replace<node>(n, changes);
}

// The warnings for the bare `1`s of the typed tree @p n that stand where a
// number is meant at a type whose top is not the number one
// (pack_bare_one_note), one for each type: beside an operator, in an order, in
// a call, and in an equation with a term that is no Boolean combination. In
// `x | y = 1` and `x' = 1` it is the top of the algebra.
template <NodeType node>
std::vector<std::string> bare_one_notes(tref n) {
	using tau = tree<node>;
	auto boolean = [](tref x) {
		const auto& t = tau::get(x);
		if (!t.is(tau::bf) || !t.has_child()) return false;
		const auto nt = t.first_tree().get_type();
		const auto op = term_operator_nt<node>(nt);
		return nt == tau::bf_t || nt == tau::bf_f || op == term_operation::boolean
			|| (op == term_operation::numeric && nt != tau::bf_float_op);
	};
	std::vector<std::string> notes;
	auto f = [&](tref x) {
		const auto& t = tau::get(x);
		// `1'` is 0, however it is meant
		if (t.is(tau::bf_neg)) return true;
		for (tref c : t.children()) {
			const auto& operand = tau::get(c);
			if (!operand.is(tau::bf) || !operand.child_is(tau::bf_t)) continue;
			if ((t.is(tau::bf_eq) || t.is(tau::bf_neq)) && t.children_size() == 2
				&& boolean(c == t.first() ? t.second() : t.first())) continue;
			std::string note = pack_bare_one_note<node>(operand.get_ba_type());
			if (!note.empty() && std::ranges::find(notes, note)
				== notes.end()) notes.push_back(std::move(note));
		}
		return true;
	};
	pre_order<node>(n).search_unique(f);
	return notes;
}

// @p n with each constant that its type reads as a constant symbol, not a
// value (pack_constant_symbol: a qlt named point `{c}`), replaced by the
// uninterpreted constant it is (`<:c>` of its type): one constant per name,
// however it is written, whose value belongs to the model.
template<NodeType node>
tref constants_as_symbols(tref n) {
	using tau = tree<node>;
	subtree_map<node, tref> symbols;
	for (tref c : tau::get(n).select_all(is<node, tau::ba_constant>)) {
		const size_t type = tau::get(c).get_ba_type();
		if (!type) continue;
		if (auto name = pack_constant_symbol<node>(type, c))
			symbols.emplace(c, tau::get(
				tau::build_bf_uconst("", *name, type)).first());
	}
	if (symbols.empty()) return n;
	return rewriter::replace<node>(n, symbols);
}

// The refusal of point_type_misuse in the point type named @p type_name,
// whose values have no order when @p equality_only.
inline std::string point_type_misuse_message(const std::string& type_name,
	point_misuse what, bool equality_only)
{
	if (what == point_misuse::end)
		return "A bare 0 or 1 is not a value of the type " + type_name + ".";
	if (what == point_misuse::order)
		return "The values of the type " + type_name + " have no order: "
			"compare them with = and != only.";
	return "The type " + type_name + " is not a Boolean algebra: its "
		"values are points, and &, |, ', ^, fex and fall do not "
		"apply to them. Compare points with " + (equality_only
			? "= and !=." : "=, !=, <, <=, > and >=.");
}

// A conflict can stop a comparison before point_type_misuse sees it.
// Only a Boolean operation at the comparison itself requires this type
// to be an algebra. A cast or a nested argument has its own context.
template <NodeType node>
void explain_point_conflict(inference_error& e, tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!t.is(tau::bf_eq) && !t.is(tau::bf_neq)
		&& !is_order_comparison_nt<node>(t.get_type())) return;
	for (tref side : t.children()) {
		const auto& b = tau::get(side);
		if (!b.is(tau::bf) || !b.has_child()
			|| !is_boolean_operation<node>(b.first())) continue;
		for (size_t type : { e.expected, e.found }) {
			if (!type || !pack_type_is_non_aba_omcat<node>(type)) continue;
			e.detail.error(code::type_error, point_type_misuse_message(
				ba_types<node>::name_or_invalid(type), point_misuse::operation,
				pack_type_is_equality_only<node>(type)),
				{{label::value, truncate_for_message(TAU_TO_STR(side))}});
			break;
		}
		return;
	}
}

// Moves the error @p v holds, if it holds one, into @p error and returns
// true. The value alternative of a variant is its first.
template <typename error_t, typename value_t, typename... errors_t>
bool take_error(std::optional<error_t>& error,
		const std::variant<value_t, errors_t...>& v) {
	if (v.index() == 0) return false;
	std::visit([&error]<typename alt_t>(const alt_t& alt) {
		if constexpr (!std::is_same_v<alt_t, value_t>) error = alt;
	}, v);
	return true;
}

// Moves @p e, if set, into @p error and returns true.
template <typename error_t, typename e_t>
bool take_error(std::optional<error_t>& error, const std::optional<e_t>& e) {
	if (!e) return false;
	error = e.value();
	return true;
}

// Rebuilds @p n retyped to @p type, dropping any `typed` annotation
// children.
template<NodeType node>
tref update_tref(tref n, size_t type) {
	using tau = tree<node>;

	auto t = tau::get(n);
	auto retyped_val = t.value.ba_retype(type);
	trefs ch;
	for (auto c : t.get_children())
		if (!tau::get(c).is(tau::typed)) ch.push_back(c);
	return ch.empty()
		? tau::get(retyped_val)
		: tau::get(retyped_val, ch);
}

// Resolves the type the scope snapshot @p types gives @p n and records it
// in @p resolver: nullopt when @p types has no entry for @p n; otherwise
// the final type, which is the untyped id when the entry is still
// untyped and defaults are off. parse_error for an
// annotation naming a type the configured pack does not own (an untyped
// @p n is not checked); inference_error when the node's own type, or the
// resolver's, conflicts with the inferred one.
template<NodeType node>
std::variant<std::optional<size_t>, inference_error, parse_error>
resolve_scope_type(type_scoped_resolver<node>& resolver, tref n,
		const subtree_map<node, size_t>& types,
		const type_inference_options& options) {
	using tau = tree<node>;

	tref canonized = canonize<node>(n);
	const auto it = types.find(canonized);
	if (it == types.end()) return std::optional<size_t>{};
	// If @p n is already typed, unify its effective type with the scope's
	// entry. Otherwise take the entry itself, or the default type when
	// that entry is still untyped and defaults are enabled.
	size_t type = it->second;
	if (has_ba_type<node>(n)) {
		const size_t own_type = get_effective_ba_type<node>(n);
		if (!pack_owns_ba_type<node>(own_type))
			return parse_error{ .element = canonized,
				.type_id = own_type, .unknown_type = true };
		auto unified = unify<node>(own_type, type);
		if (!unified.has_value())
			return inference_error{n, type, tau::get(n).get_ba_type(),
				std::move(unified).report()};
		type = unified.value();
	} else if (options.use_defaults && type == untyped_type_id<node>())
		type = options.default_type.value_or(default_type_id<node>());
	auto assigned = resolver.assign(canonized, type);
	if (auto e = std::get_if<inference_error>(&assigned)) return std::move(*e);
	return std::optional<size_t>{type};
}

// Retypes @p n from the scope snapshot @p types (resolve_scope_type,
// whose errors it returns); @p n untouched when the snapshot has no entry
// for it.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_tref(
		type_scoped_resolver<node>& resolver, tref n,
		const subtree_map<node, size_t>& types,
		const type_inference_options& options) {
	auto resolved = resolve_scope_type<node>(resolver, n, types, options);
	if (auto e = std::get_if<inference_error>(&resolved)) return *e;
	if (auto e = std::get_if<parse_error>(&resolved)) return *e;
	auto type = std::get<std::optional<size_t>>(resolved);
	// Keep a written family on a variable until a round supplies its
	// parameter. Dropping it now hides the unfinished type in a refusal.
	if (type && *type && type_needs_param<node>(*type)
		&& is<node, tree<node>::variable>(n)
		&& get_effective_ba_type<node>(n) == *type) return n;
	return type ? update_tref<node>(n, type.value()) : n;
}

// What is said of the text @p text of a constant that the type @p type does not
// read when it is a number and the type, tau or sbf, has none but 0 and 1; empty
// for any other.
template<NodeType node>
std::string number_of_no_number_type(const std::string& text, size_t type) {
	if (!is_plain_number(text)) return {};
	const std::string name = off_type_name<node>(type);
	if (name == "sbf") return "The number " + text + " is no constant of type "
		"sbf, whose only numbers are 0 and 1";
	if (name == "tau" && typed_text_now) {
		// `t > 3` for `[t > 3]`: t is a variable of the default type then
		const std::string live = scan_live_text(
			std::string(typed_text_now->text)).text;
		if (longest_regex_run(live) <= hint_regex_max_run)
			if (const std::string step = step_without_brackets(live);
				step.ends_with(" " + text + "]"))
					return "The step t is compared in square brackets, as in `"
						+ step + "`";
	}
	if (name == "tau") return "The number " + text + " is no constant of type "
		"tau, the type of a term for which none is written: write one, as in "
		+ text + ":" + (text.find('.') == text.npos
			? bv_type_for(text) : std::string("f32"));
	return {};
}

template <NodeType node>
void read_names_as(bool charvar) {
	// The general grammar and its guards are configured: parse_tau_text
	// turns them off for a text that cannot need them (parser/tau.tgf)
	tau_guards::configure({ charvar ? "charvar" : "var",
		"has_call", "has_index", "nosep", "loosedot", "general" });
	pack_set_charvar<node>(charvar);
	pretty_printer_charvar = charvar;
}

// The settings in force: the first letter says how names are read, and the rest
// is the modes and declarations as the first parts of a specification.
template <NodeType node>
std::string settings_in_force(const std::string& text) {
	return std::string(pretty_printer_charvar ? "c" : "w")
		+ "overflow " + (arith_overflow_off ? "off" : "on")
		+ ". rounding " + rounding_mode_name(rounding_mode) + ". "
		+ value_declarations<node>(text);
}

template <NodeType node>
text_to_read unread_constant_text(tref c) {
	using tau = tree<node>;
	const auto& t = tau::get(c);
	const std::string& text = t.first_tree().get_string();
	if (t.children_size() < 2 || !t[1].is(tau::source))
		return { text, pretty_printer_charvar };
	const auto& written = t[1].get_string();
	const auto now = settings_in_force<node>(text);
	const auto settings = written.substr(1);
	return { settings == now.substr(1) ? text : settings + text, written[0] == 'c' };
}

template <NodeType node>
static result<tref> constant_read_with_hooks(size_t source, size_t type) {
	use_hooks_guard<node> hooks_on(true);
	// The constant pool interns a value together with its type.
	auto r = tree<node>::get_ba_constant_from_source(source, type);
	// Inference names the whole numeral and its range. A syntax position
	// inside that numeral is no position in the command. Keep it in the
	// report, as distinct from the reasons a well-formed number fails.
	if (r.has_error() && pack_modular_width<node>(type))
		for (const auto& n : r.report().nodes())
			if (n.tag == code::parse_error
				&& r.report().str(n.key).starts_with("Syntax Error:"))
				n.printed = true;
	DBG(assert(!r.has_value() || !r.value()
		|| tree<node>::get(r.value()).get_ba_type() == type);)
	return r;
}

// Keep the pooled value alive while reading its specification. Other
// algebras have no specification, so a query returns false or nullptr.
template<class R = void, NodeType node>
R with_spec(const tree<node>& t, auto f) {
	return std::visit([&]<class BA>(const BA& v) -> R {
		if constexpr (is_tau_ba_v<BA>) return f(v);
		else return R();
	}, *t.get_ba_constant_shared());
}

// Whether the constant @p c of type tau, read over finite traces, compares reads of steps
// that a trace may not have: it is shown as its text.
template <NodeType node>
bool shown_as_its_text(tref c, bool finite = ltl_finite_reading()) {
	if (!finite) return false;
	return with_spec<bool>(tree<node>::get(c), [](const auto& v) {
		const auto& spec = v.nso_rr;
		if (spec.main && reads_ltl_guard_stream<node>(spec.main->get())) return true;
		for (const auto& rel : spec.rec_relations)
			if (reads_ltl_guard_stream<node>(rel.second->get())) return true;
		return false;
	});
}

// @p fm, typed to be read again (type_inference_options::as_typed), without the text
// beside the value of each constant of type tau, but where the text is shown.
template <NodeType node>
tref without_texts_of_constants(tref fm, bool finite = ltl_finite_reading()) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (tref c : tau::get(fm).select_all(is<node, tau::ba_constant>))
		if (const auto& t = tau::get(c); t.data() != 0 && t.has_child()
			&& is_tau_type<node>(t.get_ba_type())
			&& !shown_as_its_text<node>(c, finite))
				values.emplace(c, tau::get(t.value));
	if (values.empty()) return fm;
	use_hooks_guard<node> hooks_off(false);
	return rewriter::replace<node>(fm, values);
}

// The constant @p c as one of the type @p type: its text parsed as one while
// nothing has read it (data() == 0); a parse_error when it is none.
template <NodeType node>
std::variant<tref, parse_error> read_constant_as(tref c, size_t type, bool keep_text = false) {
	const auto& t = tree<node>::get(c);
	if (t.data() == 0) {
		const auto written = unread_constant_text<node>(c);
		const charvar_scope<node> names(written.charvar);
		auto parsed = constant_read_with_hooks<node>(is_tau_type<node>(type)
			? dict(written.text)
			: t.first_tree().get_string_id(), type);
		if (!parsed.has_value() || !parsed.value())
			return parse_error{ canonize<node>(c), type,
				parse_detail(std::move(parsed)), false,
				number_of_no_number_type<node>(t.first_tree().get_string(), type) };
		// A constant that is read again later, before it can fold, needs its
		// source beside the value. A guarded finite comparison keeps the
		// original quotation for printing.
		using tau = tree<node>;
		if (is_tau_type<node>(type)) {
			// A guarded quotation is printed from its source, so it
			// must take the names it needs into the next session.
			if (shown_as_its_text<node>(parsed.value()))
				return tau::get(tau::get(parsed.value()).value, tau::get(tau::source,
					value_declarations<node>(written.text) + written.text));
			if (keep_text) return tau::get(tau::get(parsed.value()).value,
				tau::get(tau::source, written.text));
		}
		return parsed.value();
	}
	if (t.get_ba_type() == type && !t.has_child())
		return tree<node>::trim_right_sibling(c);
	return update_tref<node>(c, type);
}

// An unread constant waits for a type and comes back as it is, never as
// nullptr: the caller puts the result into the tree. Only the tree kept for
// another reading needs its source beside the value.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_ba_constant(
		type_scoped_resolver<node>& resolver, tref n,
		const subtree_map<node, size_t>& types,
		const type_inference_options& options) {
	auto resolved = resolve_scope_type<node>(resolver, n, types, options);
	if (auto e = std::get_if<inference_error>(&resolved)) return *e;
	if (auto e = std::get_if<parse_error>(&resolved)) return *e;
	auto type = std::get<std::optional<size_t>>(resolved);
	if (!type || type.value() == untyped_type_id<node>()) return n;
	auto read = read_constant_as<node>(n, *type, options.as_typed != nullptr);
	if (auto e = std::get_if<parse_error>(&read)) return std::move(*e);
	return std::get<tref>(read);
}

// The quotient @p n of two numbers, `1/2`, at a type whose values are the points
// of an order and that has no arithmetic (qlt): one constant of that type, the
// one of the text `{1/2}`. Read the original operands. Return nullptr for
// any other term, a division like every other.
template<NodeType node>
std::variant<tref, parse_error> quotient_as_constant(tref n, size_t type)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!t.is(tau::bf_div) || t.children_size() != 2) return tref{ nullptr };
	if (!type || is_untyped<node>(type)
		|| !pack_type_is_non_aba_omcat<node>(type)
		|| pack_type_has_arith_ops<node>(type)) return tref{ nullptr };
	auto number = [](tref operand) -> std::string {
		const auto& b = tau::get(operand);
		if (!b.is(tau::bf) || b.children_size() != 1) return {};
		const auto& c = b.first_tree();
		if (c.is(tau::bf_t)) return "1";
		if (c.is(tau::bf_f)) return "0";
		if (!c.is(tau::ba_constant) || c.data() != 0 || !c.has_child()
			|| !c.first_tree().is(tau::source)) return {};
		const std::string s = c.first_tree().get_string();
		return is_plain_number(s) ? s : std::string();
	};
	const std::string a = number(t.first()), b = number(t.second());
	if (a.empty() || b.empty()) return tref{ nullptr };
	const std::string text = a + "/" + b;
	auto parsed = constant_read_with_hooks<node>(dict(text), type);
	if (!parsed.has_value() || parsed.value() == nullptr)
		return parse_error{ tau::get(tau::ba_constant,
			tau::get(tau::source, text)), type,
			parse_detail(std::move(parsed)) };
	return parsed.value();
}

// True iff the scope snapshot knows @p n but its entry is still the
// untyped id -- i.e. the node is about to be typed by default.
template<NodeType node>
bool using_default_type(tref n, const subtree_map<node, size_t>& types) {
	auto it = types.find(canonize<node>(n));
	return it != types.end() && it->second == untyped_type_id<node>();
}

// The three spellings of a constant settle together. A call takes
// its type on the bf_ref wrapper even when its arguments settled earlier.
struct scope_updates {
	bool variables = false, constants = false, calls = false, operators = false;
};

template <NodeType node> struct term_typing_state;

// The type of a function is the type of the term it returns. A search
// through the head first would find a parameter before the result.
// Aliases can change kind between rounds, so rebuild both wrappers.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_functional_rr(
		type_scoped_resolver<node>& resolver, tref n, auto& function_symbols,
		const type_inference_options& options) {
	using tau = tree<node>;

	auto updated = update<node>(resolver, n,
		{ .variables = true, .constants = true, .calls = true }, options);
	if (!std::holds_alternative<tref>(updated)) return updated;
	auto bare = [](tref side) {
		side = untype<node>(side);
		if (tref ref = unwrap_to_ref<node>(side)) return ref;
		return side;
	};
	const auto& rel = tau::get(std::get<tref>(updated));
	tref head = bare(rel.first()), body = bare(rel.second());
	// The type of the head made this relation a function, so say exactly that.
	if (tau::get(body).is(tau::wff))
		return parse_error{ .element = body, .type_id = 0,
			.message = "a formula cannot define a function: the head of `"
				+ truncate_for_message(TAU_TO_STR(head)) + "` carries a "
				"type, so its body must be a term; remove the head type "
				"to define a predicate" };
	const auto sig = get_rr_sig<node>(head);
	size_t type = rel[1].get_ba_type();
	if (!type) {
		const auto& state = *static_cast<const term_typing_state<node>*>(options.term_state);
		// A pending width belongs to the result position alone. Only
		// a shared type can be read from a parameter or a subterm.
		type = state.computed.contains(sig) ? get_effective_ba_type<node>(rel.first())
			: find_ba_type<node>(std::get<tref>(updated));
	}
	// The type written at a call without arguments, `b():sbf := c()`, is on
	// no node of the relation yet: it stands in the annotation of the head,
	// or in that of the body.
	if (is_untyped<node>(type))
		for (size_t i : { size_t{ 0 }, size_t{ 1 } })
			if (tref r = unwrap_to_ref<node>(rel.child(i)); r)
				if (const size_t written = get_effective_ba_type<node>(r);
					complete_type<node>(written))
				{
					type = written;
					break;
				}
	if (is_untyped<node>(type)) type = declared_function_type(function_symbols, sig);
	else function_symbols.insert_or_assign(sig, type);
	auto wrap = [type](tref side) {
		return is<node, tau::ref>(side) ? tau::get_typed(tau::bf,
			tau::get_typed(tau::bf_ref, side, type), type) : side;
	};
	return tau::get(tau::rec_relation, { wrap(head), wrap(body) });
}

// A predicate binds its parameters independently. Only a bare call
// needs a formula wrapper.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_predicate_rr(
		type_scoped_resolver<node>& resolver, tref n, const type_inference_options& options) {
	using tau = tree<node>;
	auto updated = update<node>(resolver, n, { .variables = true }, options);
	if (!std::holds_alternative<tref>(updated)) return updated;
	auto wrap = [](tref side) {
		return is<node, tau::ref>(side)
			? tau::get(tau::wff, tau::get(tau::wff_ref, side)) : side;
	};
	const auto& rel = tau::get(std::get<tref>(updated));
	return tau::get(tau::rec_relation, { wrap(rel.first()), wrap(rel.second()) });
}

// The parameter types of definitions by signature, one per position, 0
// where a position has none (off_head_params reads them from a head).
using definition_parameter_types =
	std::map<rr_sig, std::vector<size_t>>;

// Records in @p known the parameter types @p types of the definition with
// signature @p sig. A position @p types gives a type replaces the one
// recorded; a position it leaves at 0 keeps it: a head as written may
// type fewer parameters than the same head after inference, or than
// another case of its family.
inline void merge_definition_parameters(definition_parameter_types& known,
	const rr_sig& sig, std::vector<size_t> types)
{
	auto& prior = known[sig];
	if (prior.size() != types.size()) prior = std::move(types);
	else for (size_t i = 0; i < types.size(); ++i)
		if (types[i]) prior[i] = types[i];
}

inline const std::vector<size_t>* find_definition_parameters(
	const definition_parameter_types& known, const rr_sig& sig)
{
	auto it = find_called(known, sig);
	return it == known.end() ? nullptr : &it->second;
}

// Whether the argument @p arg of a call is made of constants whose text no type
// has read, and of calls on such: `{2}`, `{2} + {1}` or `f(1)`. It holds no
// variable or cast, and nothing in it has a type.
template <NodeType node>
bool is_untyped_constant_argument(tref arg) {
	using tau = tree<node>;
	const auto& a = tau::get(arg);
	bool holds_one = a.children_size() == 1 && a[0].is(tau::bf)
		&& a[0].children_size() == 1
		&& (a[0][0].is(tau::bf_t) || a[0][0].is(tau::bf_f));
	const tref other = tau::get(arg).find_top([&](tref x) {
		const auto& t = tau::get(x);
		if (t.is(tau::variable) || t.is(tau::capture)
			|| t.is(tau::bf_cast) || t.is(tau::application)) return true;
		const bool constant = t.is(tau::ba_constant);
		const bool call = t.is(tau::bf_ref) || t.is(tau::ref);
		if (!constant && !call && !t.is(tau::bf_t) && !t.is(tau::bf_f))
			return false;
		if (constant || call) holds_one = true;
		const size_t own = get_effective_ba_type<node>(x);
		return (constant && t.data() != 0) || (own && !is_untyped<node>(own));
	});
	return !other && holds_one;
}

// Only a complete parameter type other than the default tau can
// supply the missing type of a constant argument.
template <NodeType node>
bool parameter_types_argument(size_t type, tref arg) {
	return complete_type<node>(type) && !is_tau_type<node>(type)
		&& is_untyped_constant_argument<node>(arg);
}

// Only direct children contribute to a rebuild. A scope walk passes
// the result straight to its parent, a retyping pass keeps it by node.
template<NodeType node>
tref rebuild_children(tref n, const subtree_map<node, tref>& changes) {
	using tau = tree<node>;
	trefs ch;
	for (tref c : tau::get(n).children()) {
		auto it = changes.find(c);
		ch.push_back(it == changes.end() ? c : it->second);
		DBG(assert(ch.back() != nullptr);)
	}
	return tau::get(tau::get(n).value, ch);
}

template<NodeType node>
tref update_default(tref n, subtree_map<node, tref>& changes) {
	if (auto rebuilt = rebuild_children<node>(n, changes); rebuilt != n)
		return changes.insert_or_assign(n, rebuilt).first->second;
	auto it = changes.find(n);
	return it == changes.end() ? n : it->second;
}

// On closing a scope, retype its selected leaves from one snapshot and
// report each assignment to the resolver. A nested binder hiding a name
// also needs its own replacements: identical subtrees can have different
// bindings, and a shared one would take those of the outer scope. Once
// the leaves settle, the same walk checks operators and calls, including
// ones whose operands changed under substitution.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update(
		type_scoped_resolver<node>& resolver, tref r, scope_updates what,
		const subtree_map<node, size_t>& types,
		const type_inference_options& options) {
	using tau = tree<node>;

	subtree_map<node, tref> changes;

	using replacement = std::variant<tref, inference_error, parse_error>;
	std::optional<replacement> error;
	const bool log_defaults = options.use_defaults && logging::level() <= boost::log::trivial::debug;
	trefs type_environment;
	if (log_defaults) type_environment.push_back(r);
	auto context = [&](tref n) {
		return log_defaults && (is_atomic_fm<node>(n)
			|| tau::get(n).is(tau::rec_relation) || tau::get(n).is(tau::ref));
	};

	auto record = [&](tref n, replacement updated, bool leaf) {
		if (auto u = std::get_if<tref>(&updated)) {
			if (*u != n) changes.insert_or_assign(n, *u);
			if (leaf && log_defaults && using_default_type<node>(n, types))
				default_typing_message<node>(*u, type_environment.back());
		} else error = std::move(updated);
	};

	// Only a closed term may give its type to its parent. The next
	// term_typer skips an operator that already has a type, so a literal
	// below a cast or inside a call must have been read by then.
	// The first @p places operands are arguments of a function whose
	// parameters have types of their own.
	auto common_type = [&](const auto& operands, size_t type,
			const std::vector<size_t>* params = nullptr,
			size_t places = 0) -> size_t {
		tref source = nullptr;
		size_t i = 0;
		for (tref c : operands) {
			const auto& child = tau::get(c);
			const size_t own = child.get_ba_type();
			if (!complete_type<node>(own) || (child.is(tau::bf_cast)
				&& !complete_type<node>(child.first_tree().get_ba_type()))) return 0;
			// A resolved parameter supplies its own type. Check it again
			// after substitution, apart from the result and fallback.
			size_t want = params && i < params->size() ? (*params)[i] : 0;
			// An argument gives an open parameter its type. The result can
			// have another one.
			if (i++ < places && !want) continue;
			if (type && want && want != type) {
				if (take_error(error, unify_operand<node>(want, own, c))) return 0;
			} else if (!type) { type = own; source = c; }
			else if (own != type && take_error(error,
					unify_operand<node>(type, own, c, source))) return 0;
		}
		return type;
	};

	auto leave = [&](tref n) -> bool {
		if (context(n)) type_environment.pop_back();
		if (error) return false;
		const size_t nt = tau::get(n).get_type();
		if (typeable_leaf<node>(nt)) {
			const bool selected = nt == tau::variable ? what.variables : what.constants;
			if (selected && !is_processed<node>(n))
				record(n, nt == tau::ba_constant
					? update_ba_constant<node>(resolver, n, types, options)
					: update_tref<node>(resolver, n, types, options), true);
			return !error;
		}

		const tref rebuilt = update_default<node>(n, changes);
		if (nt == tau::bf_ref) {
			if (!what.calls) return true;
			using tt = tau::traverser;
			const auto& op = tau::get(rebuilt);
			// Only immediate operands count. Below a cast or an arithmetic
			// operator the working type may differ.
			tref ref = op.first();
			size_t type = op.get_ba_type();
			if (!type) type = get_effective_ba_type<node>(ref);
			if (!type)
				if (auto it = types.find(canonize<node>(ref)); it != types.end())
					type = it->second;
			trefs operands = (tt(ref) | tau::ref_args || tau::ref_arg || tau::bf).values();
			const std::vector<size_t>* expected = nullptr;
			size_t places = 0;
			if (options.term_state && !operands.empty()) {
				const auto& state = *static_cast<const term_typing_state<node>*>(
					options.term_state);
				const auto sig = get_rr_sig<node>(ref);
				if (state.computed.contains(sig)) {
					// Leave the call open for the round that solves the body.
					if (!type) return true;
					places = operands.size();
				}
				if (auto p = state.params.find(sig); p != state.params.end())
					expected = &p->second;
			}
			if (tref fb = tt(ref) | tau::fp_fallback | tau::bf | tt::ref)
				operands.push_back(fb);
			type = common_type(operands, type, expected, places);
			if (type && (type != op.get_ba_type() || has_ba_type<node>(ref)))
				if (auto u = tau::get_typed(tau::bf_ref, untype<node>(ref), type); u != n)
					changes.insert_or_assign(n, u);
			return !error;
		}
		if (!what.operators) return true;
		const auto kind = term_operator_nt<node>(nt);
		if (nt != tau::bf && kind == term_operation::none && !inference_atom<node>(nt))
			return true;
		const auto& op = tau::get(rebuilt);
		// A lowered float operation carries the type of its bits.
		if (nt == tau::bf_float_op && float_core::call::unpack(op.value.data).is_typed())
			return true;

		// Only term_typer knows the working width of arithmetic. An operator
		// that waits for a later atom or a capture stays open, even if its
		// children have a type by now.
		const bool arith = kind == term_operation::arithmetic;
		if (arith && !op.get_ba_type()) {
			if (options.use_defaults && arith_overflow_off)
				error = inference_error{n, untyped_type_id<node>(), untyped_type_id<node>()};
			return !error;
		}
		// A join or meet takes the type of its body.
		const size_t type = kind == term_operation::quantifier
			? common_type(std::array{ op.child(op.children_size() - 1) }, 0)
			: common_type(op.children(), arith ? op.get_ba_type() : 0);
		if (!type) return !error;
		if ((arith || kind == term_operation::numeric) && !pack_type_has_arith_ops<node>(type)) {
			error = inference_error{n, untyped_type_id<node>(), type};
			return false;
		}
		if (op.get_ba_type() != type) {
			auto ch = op.get_children();
			changes.insert_or_assign(n, tau::get_raw(op.value.ba_retype(type),
				ch.data(), ch.size()));
		}
		return true;
	};

	// A binder hides outer names. When a predicate has kept its binder
	// scopes, read their classes again with all the equations of the body.
	auto update_binder = [&](tref q) {
		if (q == r || (types.empty() && resolver.binder_scopes.empty())) return false;
		const auto& t = tau::get(q);
		// An operator's value lives in the surrounding scope (open_binder).
		if (!t.is(tau::rec_relation) && (!is_quantifier<node>(q)
			|| second_order::names_value<node>(t.first()))) return false;
		auto& scopes = resolver.scoped.scopes;
		std::optional<subtree_map<node, size_t>> inner;
		auto pending = resolver.binder_scopes.find(scopes.back());
		if (pending != resolver.binder_scopes.end())
			if (auto it = pending->second.find(tau::trim_right_sibling(q));
				it != pending->second.end()) {
				scopes.push_back(it->second);
				inner = types;
			}
		const bool resumed = inner.has_value();
		for (tref v : binder_variables<node>(t.first())) {
			tref key = canonize<node>(v);
			if (resumed) inner->insert_or_assign(key, resolver.type_id_of(key));
			else if (types.contains(key)) {
				if (!inner) inner = types;
				inner->erase(key);
			}
		}
		if (!inner) return false;
		record(q, update<node>(resolver, q, what, *inner, options), false);
		if (resumed) scopes.pop_back();
		return true;
	};
	auto enter = [&](tref n) {
		if (error || update_binder(n)) return false;
		if (context(n)) type_environment.push_back(n);
		return true;
	};
	// A part reads the same types at each place it has in this scope. Only the message
	// about a default names the place.
	if (log_defaults) post_order<node>(r).search(leave, enter);
	else post_order<node>(r).search_unique(leave, enter);
	if (error) return std::move(*error);
	auto root = changes.find(r);
	return root == changes.end() ? r : root->second;
}

// update() against the snapshot of @p resolver's current scope.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update(
		type_scoped_resolver<node>& resolver, tref r, scope_updates what,
		const type_inference_options& options) {
	return update<node>(resolver, r, what, resolver.current_types(), options);
}

// A declaration, its aliases and patterns with captures share a scope.
// A type on any of their signatures constrains the whole class.
template <NodeType node>
std::optional<inference_error> constrain_signatures(
		type_scoped_resolver<node>& resolver, const auto& symbols,
		const std::set<rr_sig>& heads, const subtree_map<node, size_t>& refs) {
	for (const auto& [ref, _] : refs) {
		const size_t required = called_function_type<node>(symbols, heads,
			get_rr_sig<node>(ref));
		if (!required || is_untyped<node>(required)) continue;
		auto a = resolver.assign(ref, required);
		// The declaration sets the requirement even when the caller's
		// scope already has a type.
		if (auto e = std::get_if<inference_error>(&a))
			return inference_error{ref, required, e->expected, std::move(e->detail)};
	}
	return std::nullopt;
}

inline std::string type_without_colon(std::string name) {
	if (name.starts_with(':')) name.erase(0, 1);
	return name;
}

// The type `F[n]` of the pack that @p name, F with the digits n right behind
// it, was probably meant for (`bv8`), or "".
template <NodeType node>
std::string sized_type_name(const std::string& name) {
	const size_t d = name.find_last_not_of("0123456789") + 1;
	if (d == 0 || d == name.size() || name.size() - d > 5) return {};
	const unsigned long n = std::stoul(name.substr(d));
	if (n == 0 || n > 65535) return {};
	const std::string family = name.substr(0, d);
	const tref type = pack_type_tree<node>(family,
		static_cast<unsigned short>(n));
	if (!type) return {};
	const std::string s = type_without_colon(tree<node>::get(type).to_str());
	return s == family + "[" + std::to_string(n) + "]" ? s : std::string();
}

inline void emit_inference_error(report* to, const std::string& msg, code c = code::type_error) {
	if (to) to->error(c, msg);
	else LOG_ERROR << msg << "\n";
}

inline void emit_inference_report(report* to, auto&& detail) {
	if (to) to->append(std::forward<decltype(detail)>(detail));
	else LOG_ERROR << detail;
}

// An unknown annotation can surface while reading a constant or while
// unifying either operand of a comparison.
template <NodeType node>
std::string unknown_type_message(const std::string& element, const std::string& name) {
	const std::string type_name = type_without_colon(name);
	const std::string none = element + ": the type " + type_name
		+ " is not one of " + std::string(node::ba::types_joined());
	// `bv8` for `bv[8]`, and `all x: x = 0`, whose `:` is no type
	if (const std::string meant = sized_type_name<node>(type_name);
		!meant.empty()) return none + "; did you mean " + meant + "?";
	// a word of another language is no slip of the pen
	if (const std::string note = foreign_type_note(type_name);
		!note.empty()) return none + note;
	if (const std::string near_by = near_type(type_name,
		node::ba::type_names()); !near_by.empty())
			return none + "; did you mean " + near_by + "?";
	if (typed_text_now) {
		const auto live = scan_live_text(typed_text_now->text);
		const auto note = quantifier_colon_note(live.text, typed_text_now->text.size(),
			[&type_name](std::string_view n) { return n != type_name; });
		if (!note.empty()) return none + "; " + note;
	}
	// `progs` named the braces around a term of type tau, which are
	// no longer part of the language: say what to write instead
	const std::string removed_hint = type_name == "progs"
		? ". " + std::string(tau_term_in_braces_hint) : std::string();
	// an unknown name is most often a type of the user's own that
	// is declared after its use, or in the same command
	return none
		+ ", and no type declaration names it: declare it "
		"first, in a command of its own (type " + type_name
		+ " = ...)" + removed_hint;
}

// Keep the algebra's own reason between the failed reading and any
// advice about the syntax of the enclosing constant.
template <NodeType node>
void emit_inference_error(report* diagnostics, const parse_error& parse_err) {
	if (!parse_err.message.empty())
		return emit_inference_error(diagnostics, parse_err.message);
	// The element is still untyped here, which its printed suffix says
	// and the written type does not.
	std::string element = TAU_TO_STR(parse_err.element);
	if (const std::string_view sfx = ":untyped"; element.size() > sfx.size()
		&& element.ends_with(sfx))
		element.resize(element.size() - sfx.size());
	auto nm = ba_types<node>::name(parse_err.type_id);
	if (!nm.has_value() && diagnostics) diagnostics->append(nm.report());
	const std::string type_name = type_without_colon(std::move(nm).value_or(""));
	std::string msg;
	if (parse_err.unknown_type) msg = unknown_type_message<node>(element, type_name);
	else if (type_name.empty()) msg = "Unable to parse " + element
		+ ": its type is not one of " + std::string(node::ba::types_joined());
	else {
		msg = "Unable to parse " + element + " as a constant of type " + type_name;
		// what a constant of the type is, and, where digits met the type of
		// specifications, which no digits are a constant of, how a type is
		// written
		auto tree = ba_types<node>::type_tree(parse_err.type_id);
		if (tree.has_value()) {
			const auto form = pack_constant_form<node>(tree.value());
			if (!form.empty()) msg += ", which is " + form;
			if (is_tau_type<node>(parse_err.type_id)
				&& element.find_first_not_of("{} 0123456789")
					== std::string::npos)
			{
				// `{ 300 }`: the digits alone
				std::string digits;
				for (char c : element) if (parse_hint_detail::digit(c)) digits += c;
				msg += "; a constant of another type is written with "
					"its type, as in " + element + ":"
					+ bv_type_for(digits);
			}
		}
	}
	emit_inference_error(diagnostics, msg, code::parse_error);
	if (parse_err.detail && (diagnostics || parse_err.detail->has_error()))
		emit_inference_report(diagnostics, *parse_err.detail);
	if (!diagnostics || type_name != "tau") return;

	// A semantic operator as the operand of a formula operator in a
	// constant, as in `{ a && -(b) }`: the grammar takes `-`, `&&&`
	// and `|||` only at the top of a specification or of a constant's
	// body, never below another operator, and the parser gives up at
	// it.
	// Scanned by hand: a regex would recurse once per blank.
	// (said once, at the tau constant: a set around it fails with it)
	const auto holds_nested_semantic = [](std::string_view e) {
		using namespace parse_hint_detail;
		if (e.contains("&&&") || e.contains("|||")) return true;
		for (size_t i = e.find('-'); i != e.npos; i = e.find('-', i + 1)) {
			if (!connective(tail(trimmed_to(e, i), 2))) continue;
			const size_t z = skip_space(e, i + 1);
			if (z < e.size() && !std::isdigit(static_cast<unsigned char>(e[z])))
				return true;
		}
		return false;
	};
	if (holds_nested_semantic(element)) diagnostics->error(code::parse_error,
		"the semantic operators -, &&& and ||| are allowed only "
		"at the top level of a specification or of a constant's "
		"body, not under another operator");
}

// Reports @p error into @p diagnostics when given, at ERROR level otherwise:
// parse_error as an unparsable constant (or an annotation naming a type the
// pack does not own), with the BA parser's own report; scope_error as an
// improperly closed scope, incomplete_type_error as a family with no
// parameter, inference_error as an expected/found mismatch that also names
// the element that gave the expected type, when one did.
template <NodeType node>
void inference_error_message(
		const std::variant<inference_error, parse_error, incomplete_type_error,
		typename type_scoped_resolver<node>::scope_error, width_error>& error,
		report* diagnostics = nullptr) {
	using tau = tree<node>;
	using scope_error = typename type_scoped_resolver<node>::scope_error;

	// The name of a type id, or INVALID with the report of name() kept.
	auto type_name_of = [&](size_t type_id) -> std::string {
		auto nm = ba_types<node>::name(type_id);
		if (nm.has_value()) return nm.value();
		emit_inference_report(diagnostics, nm.report());
		return "INVALID";
	};
	auto element_of = [](tref element) {
		const std::string part = second_order::operator_part<node>(element);
		return part.empty() ? type_error_text<node>(element) : part;
	};

	if (auto we = std::get_if<width_error>(&error)) {
		emit_inference_error(diagnostics, we->message);
	} else if (auto parsed = std::get_if<parse_error>(&error)) {
		emit_inference_error<node>(diagnostics, *parsed);
	} else if (auto scope = std::get_if<scope_error>(&error)) {
		emit_inference_error(diagnostics,
			"Improper closed scope in " + element_of(scope->element) + ".");
	} else if (auto incomplete = std::get_if<incomplete_type_error>(&error)) {
		// a parameter the family does not take reads as none: say which
		auto type_tree = ba_types<node>::type_tree(incomplete->type_id);
		if (!type_tree.has_value() && diagnostics)
			diagnostics->append(type_tree.report());
		const bool has_param = type_tree.has_value() && type_tree.value()
			&& tau::get(type_tree.value()).find_top(is<node, tau::subtype>);
		const std::string family = type_name_of(incomplete->type_id);
		const std::string sized = sized_type_name<node>(type_without_colon(family) + "8");
		emit_inference_error(diagnostics, "Incomplete type " + family
			+ " in " + element_of(incomplete->element)
			+ (has_param ? ". The parameter is not one the type takes."
				: ". The type needs a parameter"
					+ (sized.empty() ? "." : ", as in " + sized + ".")));
	} else {
		DBG(assert(std::holds_alternative<inference_error>(error));)
		const auto& inference_err = std::get<inference_error>(error);
		// Time belongs to an offset or a constraint. Even two occurrences
		// of nat cannot unify as values of a Boolean algebra.
		if (inference_err.expected == nat_type_id<node>()
			|| inference_err.found == nat_type_id<node>())
			return emit_inference_error(diagnostics, time_as_argument);
		const std::string expected = type_name_of(inference_err.expected);
		const std::string found = type_name_of(inference_err.found);
		// a name that is no type agrees with nothing: that is the error,
		// and not the type it met
		auto unknown = [](size_t type) {
			return type && !is_untyped<node>(type)
				&& !pack_owns_ba_type<node>(type); };
		if (unknown(inference_err.found)) return emit_inference_error(diagnostics,
			unknown_type_message<node>(element_of(inference_err.element), found));
		if (inference_err.other && unknown(inference_err.expected))
			return emit_inference_error(diagnostics, unknown_type_message<node>(
				element_of(inference_err.other), expected));
		// An operator's domain or range names the position of the
		// offending term. An ordinary source is another term.
		const std::string part = inference_err.other
			? second_order::operator_part<node>(inference_err.other) : "";
		const std::string source = inference_err.other && part.empty()
			? " (" + type_error_text<node>(inference_err.other) + " has "
				+ expected + ")"
			: std::string();
		emit_inference_error(diagnostics, "Incompatible type information in "
			+ element_of(inference_err.element)
			+ (part.empty() ? "" : " as " + part)
			+ ", expected " + expected + ", found " + found + source
			// without another element one name has two types, and no cast
			// helps
			+ (inference_err.other ? mixed_readings_hint<node>(
				inference_err.expected, inference_err.found)
				: inference_err.element && is_io_var<node>(inference_err.element)
					? ". write " + get_var_name<node>(inference_err.element)
						+ "[t]" + expected + " at every read, or use another stream name"
					: std::string()));
		if (diagnostics || inference_err.detail.has_error())
			emit_inference_report(diagnostics, report(inference_err.detail));
	}
}

// In the wrapping mode these are the boundaries of a type. The scope
// of a function likewise contains its shift values and cast results.
template <class Tau>
constexpr bool separate_operand(size_t nt, size_t i) {
	return nt == Tau::bf_cast || (i == 1 && (nt == Tau::bf_shl || nt == Tau::bf_shr));
}

template <NodeType node>
std::variant<typeables_type_id_map<node>, inference_error> get_scope_typeables(tref n) {
	using tau = tree<node>;
	trefs todo{n}, found;
	subtree_unordered_set<node> met;
	while (!todo.empty()) {
		poll_limits();
		tref x = todo.back();
		todo.pop_back();
		const auto& t = tau::get(x);
		if (t.is(tau::offset) || !met.insert(x).second) continue;
		// In an indexed definition only the result of an exact
		// minimum or maximum shares the type of the family.
		if (arith_overflow_off && arithmetic_of<tau>(t.get_type()) == arithmetic_op::c_max)
			continue;
		if (is_typeable<node>(x) || t.is(tau::bf_cast)) found.push_back(x);
		for (size_t i = t.children_size(); i > 0; --i)
			if (!separate_operand<tau>(t.get_type(), i - 1))
				todo.push_back(t.child(i - 1));
	}
	return collect_typeables<node>(found);
}

// A Boolean function has one type across its cases, arguments and result. The
// caller has excluded the exact head being replaced from the known
// definitions. Every other head of the same signature still constrains it.
template <NodeType node>
std::optional<inference_error> open_function_scope(
		type_scoped_resolver<node>& resolver, tref n,
		const typeables_type_id_map<node>& arguments_map, size_t header_type,
		std::map<rr_sig, size_t>& available_function_symbols,
		const std::set<rr_sig>& heads) {
	using tau = tree<node>;

	auto unified = unify<node>(arguments_map, header_type);
	if (auto e = std::get_if<inference_error>(&unified)) return *e;
	// The cast result belongs to this scope. Its operand has its own.
	auto scope = get_scope_typeables<node>(n);
	if (auto e = std::get_if<inference_error>(&scope)) return *e;
	auto& names = std::get<typeables_type_id_map<node>>(scope);
	auto opened = open_same_type<node>(resolver, names, std::get<size_t>(unified));
	if (auto e = std::get_if<inference_error>(&opened)) return *e;
	auto merged = merge<node>(resolver, names);
	if (auto e = std::get_if<inference_error>(&merged)) return *e;
	return constrain_signatures(resolver, available_function_symbols, heads, names[tau::ref]);
}

// The message for arithmetic over the type named @p type, which has none.
template <NodeType node>
std::string no_arithmetic_message(const std::string& type) {
	return "The type " + type + " has no arithmetic operations"
		+ number_type_note(node::ba::type_names());
}

// The same where nothing gives @p term a type and @p type is the default one.
template <NodeType node>
std::string default_type_message(const std::string& term,
		const std::string& type) {
	return "No type found for " + term + ", so it takes the default type. "
		+ no_arithmetic_message<node>(type);
}

// The numeric readings of int and float, including a family without a width.
template <NodeType node>
bool has_signed_reading(size_t type) {
	return type && !is_untyped<node>(type) && !pack_ends_order<node>(type);
}

// Why @p amount, a count of a shift that is negative or signed, is refused.
template <NodeType node>
std::string signed_amount_message(tref amount) {
	const auto& a = tree<node>::get(amount);
	const bool number = a.has_child() && (a[0].is(tree<node>::ba_constant)
		|| a[0].is(tree<node>::bf_t) || a[0].is(tree<node>::bf_f));
	return "a shift count is a written number or an unsigned value, and `"
		+ truncate_for_message(TAU_TO_STR(amount)) + "` is neither: "
		+ (number ? "write the number without a type, as in `x >> {2}`"
			: "cast it, as in `x >> (bv[n]) k`");
}

} // namespace idni::tau_lang

#include "ba_types_inference_off.tmpl.h"

namespace idni::tau_lang {

// A raw parse can request rewriting without inference. An unfinished
// operation can still get a numeric order, so the Boolean order law must
// wait. In wrapping mode the atom itself has the common type of its
// scope, even when a capture keeps an operand open.
template <NodeType node>
tref pending_order(tref op) {
	using tau = tree<node>;
	const auto& t = tau::get(op);
	for (tref side : t.children()) {
		if (tau::get(side).get_ba_type() || !needs_term_types<node>(side)) continue;
		if (arith_overflow_off || t.get_ba_type()) return op;
		use_hooks_guard<node> hooks_off(false);
		auto scope = get_scope_typeables<node>(op);
		if (auto types = std::get_if<typeables_type_id_map<node>>(&scope)) {
			auto common = unify<node>(*types, untyped_type_id<node>());
			if (auto type = std::get_if<size_t>(&common);
				type && *type && !type_needs_param<node>(*type))
					return t.replace_value(t.value.ba_retype(*type));
		}
		return op;
	}
	return nullptr;
}

// A term on its own has no enclosing formula. Every condition must
// reduce to true before the value can be stored or folded.
template <NodeType node>
std::optional<width_error> standalone_term_error(tref n, const trefs& guards,
		bool cast) {
	using tau = tree<node>;
	bool zero = false, open = false;
	for (tref g : guards) {
		if (tau::get(g).find_top([](tref x) {
			const auto& xt = tau::get(x);
			return xt.is(tau::variable) || xt.is(tau::bf_ref)
				|| xt.is(tau::capture); }))
		{
			open = true;
			continue;
		}
		if (zero) continue;
		// Lower signed orders and floating tests before folding.
		use_hooks_guard<node> hooks_on(true);
		const auto low = pack_lower_readings<node>(g);
		const auto& v = tau::get(tau::reget(fuse_constants<node>(
			tau::reget(low.has_value() ? low.value() : g))));
		if (v.equals_F()) zero = true;
		else if (!v.equals_T()) open = true;
	}
	if (zero) return width_error{ "`"
		+ off_str<node>(n) + (cast ? "` casts a number to a type "
		"that does not hold it" : "` divides by 0")
		+ ", so it has no value (overflow off)" };
	if (open)
		return width_error{ "`"
		+ off_str<node>(n) + (cast ? "` casts a number to a type "
		"that may not hold it" : "` divides by a term that can be 0")
		+ ", where it has no value; a term on its own cannot say so "
		"(overflow off). Write it inside a formula" };
	return std::nullopt;
}

// A join or meet needs every operand. Close its conditions over the
// variables it binds, from the inside out.
template <NodeType node>
trefs term_domains(tref n, auto condition) {
	using tau = tree<node>;
	trefs guards;
	std::vector<size_t> starts;
	auto down = [&](tref x) {
		if (tref g = condition(x)) guards.push_back(g);
		if (is_functional_quantifier<node>(x)) starts.push_back(guards.size());
		return true;
	};
	auto up = [&](tref x) {
		if (!is_functional_quantifier<node>(x)) return;
		const auto& q = tau::get(x);
		for (size_t j = q.children_size() - 1; j > 0; --j)
			for (tref v : binder_variables<node>(q.child(j - 1)))
				for (size_t i = starts.back(); i < guards.size(); ++i)
					guards[i] = condition_under_binder<node>(v, guards[i]);
		starts.pop_back();
	};
	auto visit = [](tref) { return true; };
	pre_order<node>(n).visit(down, visit, up);
	return guards;
}

// A call has supplied the operands of the casts in its body. Place
// their conditions before a predicate can move or discard its arguments.
template <NodeType node>
result<tref> guard_partial_casts(tref fm) {
	using tau = tree<node>;
	using tt = tau::traverser;
	result<tref> r;
	use_hooks_guard<node> hooks_off(false);
	// A command can parse a bare call as a formula. Once the call
	// yields a term, that wrapper supplies no atom for its condition.
	if (tau::get(fm).is(tau::wff))
		if (tref term = tt(fm) | tau::wff_ref | tau::bf | tt::ref)
			fm = term;
	auto release = [](tref x) {
		const auto& t = tau::get(x);
		return is_partial_cast<node>(x)
			? t.replace_value(t.value.replace_data(cast_written)) : x;
	};
	bool missing = false;
	auto conditions = [&](tref n) {
		return term_domains<node>(n, [&](tref x) -> tref {
			if (!is_partial_cast<node>(x)) return nullptr;
			const auto& a = tau::get(x);
			tref g = pack_cast_guard<node>(a.first(), a.get_ba_type());
			if (!g) missing = true;
			return g;
		});
	};
	auto guard = [&](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !(is_atomic_fm<node>(n)
			|| t.child_is(tau::bf_interval) || t.child_is(tau::bf_float_test)
			|| t.child_is(tau::wff_ref)) || !t.find_top(is_partial_cast<node>))
			return n;
		for (tref g : conditions(n))
			n = tau::build_wff_and(n, condition_of_comparison<node>(g));
		return post_order<node>(n).apply_unique(release);
	};
	if (tau::get(fm).is(tau::bf)) {
		trefs guards = conditions(fm);
		for (tref& g : guards) g = post_order<node>(g).apply_unique(release);
		if (auto e = standalone_term_error<node>(fm, guards, true))
			return r.with_error(code::type_error, e->message);
		fm = post_order<node>(fm).apply_unique(release);
	} else fm = post_order<node>(fm).apply_unique(guard);
	if (missing) return r.with_error(code::type_error,
		"cannot determine the domain of a cast in a function");
	return r.with_value(fm);
}

// The worker opens scopes for binders, declarations and simple Boolean
// terms. type_unit reads an operation, including all its function calls,
// before rewriting. type_arguments reads a predicate's arguments one by one.
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types(tref n,
	std::map<rr_sig, size_t>& available_function_symbols,
	type_scoped_resolver<node>& resolver,
	const type_inference_options& user_options);

// The parameter types of the definition head, or the argument types of the call,
// @p head: of each argument variable, or of each argument term; 0 where none is known.
template <NodeType node>
std::vector<size_t> off_head_params(tref head) {
	using tau = tree<node>;
	using tt = tau::traverser;
	std::vector<size_t> ps;
	tref r = unwrap_to_ref<node>(head);
	if (!r) return ps;
	if (tref args = tt(r) | tau::ref_args | tt::ref; args)
		for (tref a : tau::get(args).children()) {
			const auto& at = tau::get(a);
			size_t ty = 0;
			if (at.children_size() == 1) {
				const auto& b = at.first_tree();
				ty = b.children_size() == 1
					? get_effective_ba_type<node>(b.first()) : 0;
				if (!ty) ty = b.get_ba_type();
			}
			ps.push_back(complete_type<node>(ty) ? ty : 0);
		}
	return ps;
}

// The rounding mode the directive `rounding ...` under @p n names.
template <NodeType node>
float_core::rounding rounding_directive_mode(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	auto says = [&](size_t nt) {
		return t.find_top([nt](tref x) {
			return tau::get(x).value.nt == nt; }) != nullptr; };
	return says(tau::rounding_away) ? float_core::rounding::away
		: says(tau::rounding_up) ? float_core::rounding::up
		: says(tau::rounding_down) ? float_core::rounding::down
		: says(tau::rounding_zero) ? float_core::rounding::zero
		: float_core::rounding::even;
}

// Whether @p n is a REPL line or a specification with an `overflow on|off`
// or a `rounding` directive among its commands or parts.
template <NodeType node>
bool off_has_directive_parts(tref n) {
	using tau = tree<node>;
	using tt = tau::traverser;
	const auto& t = tau::get(n);
	// A reset splits only when a mode needs restoring.
	if (t.is(tau::cli)) {
		auto splits = [](tref x) {
			const auto& c = tau::get(x);
			return c.is(tau::rounding_directive) || c.is(tau::overflow_off)
				|| (arith_overflow_off && c.is(tau::overflow_directive))
				|| (c.is(tau::reset_cmd) && (arith_overflow_off
					|| rounding_mode != float_core::rounding::even));
		};
		for (tref c : t.children()) if (tau::get(c).find_top(splits)) return true;
		return false;
	}
	tref parts = t.is(tau::spec) ? tt(n) | tau::definitions | tt::ref
		: t.is(tau::spec_multiline) ? n : nullptr;
	if (parts) for (tref d : tau::get(parts).children())
		if (tau::get(d).is(tau::rounding_directive)
			|| (tau::get(d).is(tau::overflow_directive)
				&& (arith_overflow_off
					|| tau::get(d).find_top(is<node, tau::overflow_off>))))
			return true;
	return false;
}

// Whether the directive under @p n says `overflow off`.
template <NodeType node>
bool off_directive_is_off(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top(is<node, tau::overflow_off>) != nullptr;
}

// Flush pending commands in their original mode. A rounding directive
// always splits. A reset belongs to the following run, and an ineffective
// overflow directive (including one refused by widening) stays in its run.
template <NodeType node>
bool type_commands(tref n, bool modes, trefs& out, const auto& flush,
		const auto& command) {
	using tau = tree<node>;
	for (tref c : tau::get(n).children()) {
		const auto& t = tau::get(c);
		if (modes && t.find_top(is<node, tau::rounding_directive>)) {
			if (!flush()) return false;
			rounding_mode = rounding_directive_mode<node>(c);
			out.push_back(c);
			continue;
		}
		if (modes && t.find_top(is<node, tau::overflow_directive>)) {
			const bool off = off_directive_is_off<node>(c)
				&& (!pack_widening_active<node>() || arith_overflow_off);
			if (off != arith_overflow_off) {
				if (!flush()) return false;
				arith_overflow_off = off;
				out.push_back(c);
				continue;
			}
		} else if (modes && t.find_top(is<node, tau::reset_cmd>)
			&& (arith_overflow_off != !overflow_on_by_default
				|| rounding_mode != float_core::rounding::even)) {
			if (!flush()) return false;
			arith_overflow_off = !overflow_on_by_default;
			rounding_mode = float_core::rounding::even;
		}
		if (!command(c)) return false;
	}
	return flush();
}

// All the literals at one depth share a signature, including literals in
// different values. Inference re-enters for a body (parse_tau) and can
// revisit the same body in a later pass. Use the nesting of bodies, not
// the number of active inference calls, to select its signature.
template <NodeType node>
struct uconst_types {
	struct entry {
		htref key;      ///< The canonized constant, kept alive.
		size_t type = 0;
		/// The default type an untyped use took where no type was
		/// known: a type found elsewhere replaces it.
		bool weak = false;
		htref where;    ///< The formula the type comes from.
	};
	using signature = subtree_map<node, entry>;
	std::vector<signature> levels;
	signature& at(size_t depth) {
		if (levels.size() <= depth) levels.resize(depth + 1);
		return levels[depth];
	}
	size_t depth = 0;     ///< Nesting of the running inferences.
	bool changed = false; ///< A firm type was found or refined in this pass.
	bool stale = false;   ///< A use took a type that a firm type replaces.
	/// How many types the definitions of the session had taken when the
	/// outermost inference began (definitions::types_taken).
	size_t types_before = 0;
	/// Earlier commands on the line and definitions enclosing a value,
	/// in order from the farthest scope to the nearest.
	std::vector<std::pair<htref, htref>> line_rules;
	struct rule_scope {
		uconst_types& uc;
		size_t saved = uc.line_rules.size();
		~rule_scope() { uc.line_rules.resize(saved); }
	};
	static uconst_types& instance() {
		thread_local uconst_types t;
		return t;
	}
};

// The stored definitions of a session (definitions.h, which includes this
// file first).
template <NodeType node> struct definition_places;
template <NodeType node> struct nearer_heads;
template <NodeType node> tref untyped_definition_head(tref head);

// A head gets its priority at its first declaration and its body at
// its last. Only a specification split by directives needs both orders.
template <NodeType node>
tref effective_definitions(tref n, std::vector<size_t>& priority) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	subtree_map<node, tref> changed;
	for (tref ds : tau::get(n).select_all(is<node, tau::definitions>)) {
		const auto& block = tau::get(ds);
		if (block.children_size() < 2) continue;
		definition_places<node> places;
		const trefs written = block.get_children();
		std::vector<size_t> last, at;
		for (size_t i = 0; i < written.size(); ++i) {
			poll_limits();
			const auto& d = tau::get(written[i]);
			if (d.is(tau::rec_relation)) {
				const auto p = places.put(untyped_definition_head<node>(d.first()));
				for (size_t out : p.out) last[at[out]] = written.size();
				places.take_out(at, p);
				if (p.at < at.size()) {
					last[at[p.at]] = i;
					continue;
				}
				at.push_back(last.size());
			}
			last.push_back(i);
		}
		std::erase(last, written.size());
		if (last.size() == written.size()) continue;
		trefs kept;
		if (tau::get(n).is(tau::spec)
			&& tau::subtree_equals(ds, tt(n) | tau::definitions | tt::ref)
			&& off_has_directive_parts<node>(n)) {
			// Type each surviving body where it was written. The typed
			// parts can then return to their positions in the block.
			for (size_t i = 0; i < last.size(); ++i) priority.push_back(i);
			std::ranges::sort(priority, {}, [&](size_t i) { return last[i]; });
			for (size_t i : priority) kept.push_back(written[last[i]]);
		} else for (size_t i : last) kept.push_back(written[i]);
		changed.emplace(ds, tau::get(tau::definitions, kept));
	}
	return changed.empty() ? n : rewriter::replace<node>(n, changed);
}

// Include values already read (a history entry or a stored rule).
// An algebra term holds literals at the same depth as the term's other
// operands. Only entering a literal's specification adds a depth.
template <NodeType node>
void for_each_uconst(tref root, const auto& f, size_t depth = 0) {
	using tau = tree<node>;
	if (!root) return;
	for (tref n : tau::get(root).select_all([](tref n) {
		const auto& t = tau::get(n);
		return uconst_variable<node>(t)
			|| (t.is_ba_constant() && t.data() != 0
				&& is_spec_type<node>(t.get_ba_type()));
	})) {
		const auto& t = tau::get(n);
		if (t.is(tau::variable)) { f(n, depth); continue; }
		with_spec(t, [&](const auto& v) {
			if (v.term) return for_each_uconst<node>(v.term->get(), f, depth);
			if (v.nso_rr.main) for_each_uconst<node>(v.nso_rr.main->get(), f, depth + 1);
			for (const auto& rel : v.nso_rr.rec_relations)
				for_each_uconst<node>(rel.second->get(), f, depth + 1);
		});
	}
}

// Notes in @p uc that the constant @p key has the type @p type in @p where,
// part of the inference of @p n. Firm types unify: an incomplete type takes
// the parameter of a complete one. Two firm types that do not unify are the
// type error of a conflict inside one formula, followed by where the two
// types come from; false then. A weak type never conflicts: when it differs
// from a firm one, the outermost inference runs again with the firm type.
template <NodeType node>
bool note_uconst_type(uconst_types<node>& uc, size_t depth, tref key, size_t type,
	bool weak, tref where, tref n, const type_inference_options& options)
{
	using tau = tree<node>;
	auto& types = uc.at(depth);
	auto it = types.find(key);
	if (it == types.end()) {
		types.emplace(key, typename uconst_types<node>::entry{
			tau::geth(key), type, weak, tau::geth(where) });
		if (!weak) uc.changed = true;
		return true;
	}
	auto& e = it->second;
	if (weak || e.weak) {
		if (e.type != type) uc.stale = true;
		if (weak) return true;
		e = { tau::geth(key), type, false, tau::geth(where) };
		uc.changed = true;
		return true;
	}
	if (auto u = unify<node>(e.type, type); u.has_value()) {
		if (u.value() != e.type)
			e.type = u.value(), uc.changed = true, uc.stale = true;
		return true;
	}
	inference_error_message<node>(inference_error{ key, e.type, type },
		options.diagnostics);
	// a conflict inside one formula is told by the error above
	if (e.where->get() == n || e.where->get() == where) return false;
	auto name = [](size_t t) { return ba_types<node>::name(t).value_or("INVALID"); };
	emit_inference_error(options.diagnostics, "The constant " + TAU_TO_STR(key)
		+ " has one type at this depth. It is "
		+ name(e.type) + " in "
		+ truncate_for_message(TAU_TO_STR(e.where->get()))
		+ " and " + name(type) + " in "
		+ truncate_for_message(TAU_TO_STR(where)));
	return false;
}

// Notes in @p uc the types of the constants in @p typed, the tree the
// inference of @p n built (or @p n itself), where @p annotated holds the
// constants @p n gives a type to: an occurrence with the default type that
// no annotation gave is weak. In a stored rule only the type remains,
// and the head names the source of that type. False on a conflict.
template <NodeType node>
bool record_uconst_types(uconst_types<node>& uc, tref n, tref typed,
	const type_inference_options& options,
	const subtree_map<node, size_t>* annotated, tref head = nullptr)
{
	const size_t default_type = options.default_type.value_or(
		default_type_id<node>());
	bool ok = true;
	for_each_uconst<node>(typed, [&](tref occ, size_t nesting) {
		if (!ok) return;
		const size_t type = get_effective_ba_type<node>(occ);
		if (type == 0 || is_untyped<node>(type)) return;
		tref key = canonize<node>(occ);
		const bool weak = type == default_type
			&& (nesting || (!head && (!annotated || !annotated->contains(key))));
		ok = note_uconst_type<node>(uc, tau_constant_body_depth + nesting,
			key, type, weak, head ? head : typed, n, options);
	});
	return ok;
}

// Whether the command @p c may hold an uninterpreted constant.
template <NodeType node>
bool uconst_command(tref c);

// Whether the text of the definition @p d leaves a type open: of a parameter, or of a
// function without one.
template <NodeType node>
bool leaves_type_open(tref d) {
	using tau = tree<node>;
	const auto& t = tau::get(d);
	if (!t.is(tau::rec_relation)) return false;
	const auto types = off_head_params<node>(t.first());
	return types.empty() ? is_untyped_tref<node>(t.first()) && !t[1].is(tau::wff)
		: std::ranges::contains(types, size_t{ 0 });
}

// A definition entered on its own, or read again from its saved text.
// The rules of a specification are typed together with its question.
template <NodeType node>
tref definition_for_storage(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.is(tau::rec_relation)) return n;
	if (!t.is(tau::cli) && !t.is(tau::cli_command) && !t.is(tau::def_rr_cmd))
		return nullptr;
	if (tref cmd = t.find_top(is<node, tau::def_rr_cmd>))
		return tau::get(cmd).first();
	return nullptr;
}

// A written result can already have a type while an operand below it
// still needs the call. A predicate can likewise be waiting for a stream.
template <NodeType node>
bool body_needs_types(tref d) {
	using tau = tree<node>;
	return tau::get(d)[1].find_top([](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::bf) && !complete_type<node>(t.get_ba_type());
	}) != nullptr;
}

// The definitions in @p n that leave a type open.
template <NodeType node>
std::set<rr_sig> open_definitions(tref n) {
	std::set<rr_sig> open;
	for (tref d : tree<node>::get(n).select_all(leaves_type_open<node>))
		open.insert(get_rr_sig<node>(tree<node>::get(d).first()));
	return open;
}

// The definitions of the specification @p n that are no part of the
// program of its main formula and wait for a type from a call in a value, or
// hold an uninterpreted constant: a definition the main formula
// calls, directly or through other definitions, is a part of it. A call
// inside a value takes its definition at that depth, and gives it there the
// types that its text, or that of one it calls, leaves open. The REPL
// assembles each command with the stored definitions that it
// may call (repl_evaluator::add_session_defs), and a constant of a
// definition `p(x)` that a call `p()` does not reach has a type of its own
// (seed_uconst_types_from_definitions). None when @p n is no specification
// with definitions and a main formula, or not all of its calls are seen
// (a history reference may insert further calls at this depth).
template <NodeType node>
std::set<tref> definitions_outside_program(tref n) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	if (!n || !tau::get(n).is(tau::spec)) return {};
	tref main = tt(n) | tau::main | tt::ref;
	tref defs = tt(n) | tau::definitions | tt::ref;
	if (!main || !defs) return {};
	trefs rels;
	call_definitions<node> parts;
	for (tref d : tau::get(defs).children())
		if (tau::get(d).is(tau::rec_relation)) {
			rels.push_back(d);
			parts.emplace_back(tau::get(d).first(), tau::get(d).second());
		}
	bool all = true;
	auto calls_of = [&all](tref t) {
		// Unread braces contain calls at a different depth.
		if (tau::get(t).find_top(is<node, tau::history>)) all = false;
		return calls_in<node>(t);
	};
	for (size_t i : definitions_reached<node>(calls_of(main), parts, calls_of))
		rels[i] = nullptr;
	if (!all) return {};
	const bool values = tau::get(n).find_top(is<node, tau::ba_constant>);
	auto waits = [&](tref d) {
		return std::ranges::any_of(
			definitions_reached<node>(calls_of(d), parts, calls_of),
			[&](size_t i) { return rels[i] && leaves_type_open<node>(rels[i]); }); };
	std::set<tref> outside;
	for (tref d : rels)
		if (d && (uconst_command<node>(d) || (values && waits(d)))) outside.insert(d);
	return outside;
}

// The rules that @p n calls and does not state. Among earlier commands on the
// line and in the session, a nearer rule hides only the heads it replaces.
template <NodeType node>
call_definitions<node> rules_called_around(const uconst_types<node>& uc, tref n,
	subtree_set<node>* session = nullptr) {
	using tau = tree<node>;
	const auto& defs = definitions<node>::instance();
	if (defs.size() == 0 && uc.line_rules.empty()) return {};
	nearer_heads<node> here;
	for (tref rr : tau::get(n).select_all(is<node, tau::rec_relation>))
		here.add(tau::get(rr).first());
	call_definitions<node> earlier;
	for (const auto& [head, body] : uc.line_rules | std::views::reverse) {
		if (!here.replaces(head->get())) earlier.emplace_back(head->get(), body->get());
		here.add(head->get());
	}
	std::ranges::reverse(earlier);
	for (size_t i = 0; i < defs.size(); ++i) {
		const auto [head, body] = defs[i];
		if (!here.replaces(head->get())) earlier.emplace_back(head->get(), body->get());
	}
	auto called = called_definitions<node>(n, earlier);
	// Only the reached heads need their modes. The heads of the line
	// are already in here and retain the mode of their own text.
	if (const auto* stored = session_arithmetic<node>; session && stored && !stored->empty())
		for (const auto& [head, _] : called)
			if (stored->contains(head) && !here.replaces(head)) session->insert(head);
	return called;
}

// A constant gets its type from the rules a command calls. Its own rules
// are typed with it.
template <NodeType node>
bool seed_uconst_types_from_definitions(uconst_types<node>& uc, tref n,
	const type_inference_options& options)
{
	for (const auto& [head, body] : rules_called_around<node>(uc, n))
		if (!record_uconst_types<node>(uc, n, body, options, nullptr, head))
			return false;
	return true;
}

// Select the variable wrapper once per stream occurrence, excluding the
// io_var child which is_io_var also recognizes.
template <NodeType node>
bool stream_occurrence(tref x) {
	const auto& t = tree<node>::get(x);
	return t.is(tree<node>::variable) && t.child_is(tree<node>::io_var);
}

// An unread source may be a specification until its type says otherwise.
// The scan for constant names also counts other string leaves.
template <NodeType node, bool any_string>
bool is_unread_tau_constant(tref x) {
	using tau = tree<node>;
	const auto& t = tau::get(x);
	if (!t.is_ba_constant() || t.data() || !t.has_child()) return false;
	const auto& source = t.first_tree();
	if (!(any_string ? source.is_string() : source.is(tau::source))) return false;
	const size_t type = get_effective_ba_type<node>(x);
	return !type || is_untyped<node>(type) || is_tau_type<node>(type);
}

// @p n, typed in the settings in force, with these beside the text of each constant
// that is still to be read (unread_constant_text).
template <NodeType node>
tref with_settings_of_constants(tref n) {
	using tau = tree<node>;
	subtree_map<node, tref> kept;
	for (tref c : tau::get(n).select_all(is_unread_tau_constant<node>))
		if (const auto& t = tau::get(c); t.children_size() == 1)
			kept.emplace(c, tau::get(t.value, trefs{ t.first(),
				tau::get(tau::source, settings_in_force<node>(t.first_tree().get_string())) }));
	if (kept.empty()) return n;
	use_hooks_guard<node> hooks_off(false);
	return rewriter::replace<node>(n, kept);
}

// One type per predicate parameter, one for the result of a function, and one per
// parameter where the result has a width of its own (term_typing_state::said). Only
// definitions can take a type from a call: one of this text from its calls
// here, one that stands outside from those before. Two calls that give it two
// types are an error that names both. True when one took a type, nothing after
// an error.
// A function without a definition has one type as well: where a call of it leaves
// the type open the others give it, in `g(x:sbf) = 0 && g(0) = 0` the type sbf. Calls
// at two types keep them, as a definition of each can still be given.
template <NodeType node>
std::optional<bool> types_from_calls(tref typed, std::map<rr_sig, size_t>& functions,
	definition_parameter_types& parameters, term_typing_state<node>& st,
	const type_inference_options& options)
{
	using tau = tree<node>;
	auto own = [&](const rr_sig& head, size_t place) -> size_t& {
		if (!place) return functions[head];
		auto& types = parameters[head];
		if (types.size() < place) types.resize(place);
		return types[place - 1];
	};
	bool more = false;
	for (const auto& t : definitions<node>::instance().types_taken) {
		if (!st.is_given(t)) continue;
		auto& type = own(t.definition, t.place);
		if (!complete_type<node>(type)) type = t.type, more = true;
	}
	result<bool> r;
	auto give = [&](const auto& binding, size_t place, size_t type, tref call) {
		if (!complete_type<node>(type) || r.has_error()) return;
		const auto& [head, within] = binding;
		auto& taken = st.calls(within);
		auto it = std::ranges::find_if(taken, [&](const type_from_call& t) {
			return t.belongs_to(head, within) && t.place == place; });
		if (it == taken.end()) {
			auto& written = own(head, place);
			if (!options.open->contains(head)) return;
			// A written parameter also binds the other rules of a
			// recurrence. Keep a computed signature in full: the body
			// can have derived the result from a parameter (or conversely)
			// before we reach its call.
			if (complete_type<node>(written)) {
				if (!place && !st.computed.contains(head)) return;
				call = nullptr;
			} else written = type;
			taken.push_back({ head, place, written, call ? tau::geth(call) : nullptr,
				within.value_or(0) });
			more = true;
			return;
		}
		// a call at another type than the written one: validate_rr_types_in
		if (it->type == type || !it->call) return;
		const std::string name = dict(head.name);
		const bool earlier = within && !*within
			&& static_cast<size_t>(it - taken.begin())
				< uconst_types<node>::instance().types_before;
		r.error(code::type_error, std::string("a definition has one type: the ")
			+ (earlier ? "earlier " : "") + "call "
			+ truncate_for_message(TAU_TO_STR(it->call->get())) + " gives "
			+ name + " the type " + off_type_name<node>(it->type)
			+ ", and the call " + truncate_for_message(TAU_TO_STR(call))
			+ " the type " + off_type_name<node>(type) + (earlier
				? "; " + name + " takes another type once it is written anew" : ""));
	};
	for (const auto& t : std::exchange(st.said, {}))
		if (const auto called = find_called(st.owners, t.definition);
			called != st.owners.end())
				give(*called, t.place, t.type, t.call->get());
	std::map<rr_sig, std::set<size_t>> undefined;
	for (tref x : tau::get(typed).select_all(is<node>({ tau::bf_ref, tau::wff_ref }))) {
		const tref call = tau::get(x).first();
		if (second_order::is_application<node>(call)) continue;
		const rr_sig sig = get_rr_sig<node>(call);
		const auto called = find_called(st.owners, sig);
		if (called == st.owners.end()) {
			// the walk names each call that stands in a term, without a type
			const auto known = functions.find(sig);
			if (tau::get(x).is(tau::bf_ref) && (known == functions.end()
				|| !complete_type<node>(known->second))
				&& !second_order::is_operator_call<node>(call))
					undefined[sig].insert(tau::get(x).get_ba_type());
			continue;
		}
		if (tau::get(x).is(tau::bf_ref))
			give(*called, 0, tau::get(x).get_ba_type(), call);
		// An operator already typed by an earlier reading does not
		// pass through say_types again. Its calls still give their
		// argument types, just as a predicate call does.
		if (tau::get(x).is(tau::wff_ref) || st.computed.contains(sig)) {
			const auto types = off_head_params<node>(call);
			for (size_t i = 0; i < types.size(); ++i) give(*called, i + 1, types[i], call);
		}
	}
	if (!more) for (auto& [sig, types] : undefined) {
		const bool open = std::erase_if(types, [](size_t type) {
			return !type || is_untyped<node>(type); });
		if (!open || types.size() != 1) continue;
		const size_t type = *types.begin();
		if (!complete_type<node>(type)) continue;
		functions[sig] = type;
		st.from_calls.push_back({ sig, 0, type, nullptr, 0 });
		more = true;
	}
	if (!r.has_error()) return more;
	emit_inference_report(options.diagnostics, std::move(r).report());
	return std::nullopt;
}

// A later atom can type a name and a later definition can type a call.
// Keep both kinds of information between rounds, before using defaults.
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types_region(tref n,
	const subtree_map<node, size_t>& global,
	std::map<rr_sig, size_t>& symbols,
	definition_parameter_types& params,
	const std::map<rr_sig, size_t>& given,
	const type_inference_options& options)
{
	using tau = tree<node>;
	term_typing_state<node> st;
	st.wrapping = !arith_overflow_off;
	st.params = std::move(params);
	// What a part of a text has from the whole of it.
	auto* whole = static_cast<term_typing_state<node>*>(options.term_state);
	if (whole) st.computed = whole->computed, st.last = whole->last;
	for (const auto& [sig, text] : given)
		st.owners.emplace_hint(st.owners.end(), sig, text);
	auto o = options;
	o.term_state = &st;
	std::set<rr_sig> local;
	if (!o.open) {
		if (n) local = open_definitions<node>(n);
		o.open = &local;
	}
	// Only streams and firm constants cross a scope reset.
	auto run = [&](tref tree_to_type) {
		type_scoped_resolver<node> resolver;
		st.beside_calls.clear();
		st.by_default.clear();
		st.before = std::exchange(st.now, {});
		if (whole) st.before.add(whole->before);
		for (const auto& [var, type] : global)
			if (is_io_var<node>(var)) resolver.assign(canonize<node>(var), type);
		const auto& levels = uconst_types<node>::instance().levels;
		const auto* typing = tau_stream_typing_in_force;
		const size_t level = tau_constant_body_depth
			+ (typing && typing->typing ? typing->body_depth : 0);
		if (level < levels.size())
			for (const auto& [key, e] : levels[level])
				if (!e.weak && !type_needs_param<node>(e.type))
					resolver.assign(key, e.type);
		return infer_ba_types<node>(tree_to_type, symbols, resolver, o);
	};
	const std::pair<tref, subtree_map<node, size_t>> failed{ nullptr, {} };
	// A function can wait for the type of one that stands behind it.
	auto open_function = [&](const rr_sig& head) {
		const auto it = symbols.find(head);
		return it != symbols.end() && (!it->second || is_untyped<node>(it->second));
	};
	std::vector<rr_sig> stated;
	if (n) for (tref rel : tau::get(n).select_all(is<node, tau::rec_relation>))
		if (tref head = unwrap_to_ref<node>(tau::get(rel).first()))
			stated.push_back(get_rr_sig<node>(head));
	// The other calls of a function without a definition can give one its type.
	auto calls_undefined = [&](tref x) {
		const auto& t = tau::get(x);
		if (!t.is(tau::bf_ref) || second_order::is_application<node>(t.first()))
			return false;
		const rr_sig sig = get_rr_sig<node>(t.first());
		return find_called(st.owners, sig) == st.owners.end()
			&& !defines_call(stated, sig);
	};
	tref cur = n;
	// Rounds without term defaults while they make progress: each one types
	// the terms whose widths, and the definitions whose calls, the previous
	// ones determined. A round that makes progress types at least one more
	// atom, term or definition, so there are at most as many as the tree has
	// of them (and a fixed count would refuse a long enough chain that has a
	// solution). After each one the phases start anew, so that the next guess
	// waits for all that follows from the last: before a round with progress
	// three can pass without.
	const bool rounds = options.learning || !st.wrapping || !o.open->empty()
		|| (n && (needs_term_types<node>(n)
		|| tau::get(n).find_top(calls_undefined)
		|| std::ranges::any_of(definitions<node>::instance().types_taken,
			[&st](const type_from_call& t) { return st.is_given(t); })));
	size_t max_rounds = rounds ? 2 : 0;
	for (size_t round = 0; round < max_rounds; ++round) {
		poll_limits();
		st.pending.reset();
		st.guards.clear();
		auto r = run(cur);
		if (!r.first) return r;
		const bool progress = r.first != cur;
		cur = r.first;
		const auto taken = types_from_calls<node>(cur, symbols, st.params, st, o);
		if (!taken) return failed;
		if (!st.pending && !*taken
			&& !(progress && std::ranges::any_of(st.heads, open_function))) break;
		st.round = progress || *taken ? st.retry : *st.pending;
		if (st.round > st.last) {
			whole->ask(st.round);
			break;
		}
		if (st.round == st.finish) break;
		if (!round) max_rounds += 4 * tau::get(n).select_all([](tref x) {
			poll_limits();
			const auto& xt = tau::get(x);
			return xt.is(tau::bf) || is_atomic_fm<node>(x)
				|| xt.is(tau::ref_arg)
				|| xt.is(tau::rec_relation); }).size();
	}
	st.round = st.finish;
	// What the texts and the calls give. The last round gives the default type to the rest.
	std::map<rr_sig, size_t> functions;
	definition_parameter_types parameters;
	std::pair<tref, subtree_map<node, size_t>> r{ cur, {} };
	while (!options.learning) {
		functions = symbols, parameters = st.params;
		st.guards.clear();
		r = run(cur);
		if (!r.first) return r;
		// a call in a constant that only this round has read
		const auto taken = types_from_calls<node>(cur, functions, parameters, st, o);
		if (!taken) return failed;
		if (!*taken) break;
		symbols = std::move(functions);
		st.params = std::move(parameters);
	}
	// A later definition can settle an earlier alias in the final round.
	auto untyped_head = [&](tref rel) {
		const auto& t = tau::get(rel);
		if (!t.is(tau::rec_relation)) return false;
		const auto& h = t.first_tree();
		if (!h.is(tau::ref) && !(h.is(tau::bf) && h.child_is(tau::bf_ref)
			&& is_untyped<node>(h.get_ba_type()))) return false;
		auto it = symbols.find(get_rr_sig<node>(t.first()));
		return it != symbols.end() && !is_untyped<node>(it->second);
	};
	if (!options.learning && st.wrapping && tau::get(r.first).find_top(untyped_head))
		r = run(r.first);
	// A definition keeps the default type, too.
	if (r.first && !options.learning
		&& !types_from_calls<node>(r.first, functions, parameters, st, o))
		return failed;
	params = std::move(st.params);
	if (whole) whole->now.add(std::move(st.now));
	// A function without a definition can have another type in the next part.
	for (const auto& t : st.from_calls)
		if (find_called(st.owners, t.definition) == st.owners.end())
			symbols.erase(t.definition);
	// This round does not enter an operator that an earlier one typed
	// (i_typed), so its types leave out a stream that stands below such
	// operators only. The run reads the types of its streams from here. A
	// stream that a quantifier binds is a variable of its own and types no
	// stream of the run.
	if (r.first) {
		subtree_set<node> bound;
		for (tref q : tau::get(r.first).select_all(
			is_logical_or_functional_quant<node>))
				if (tref v = tau::get(q).first(); is_io_var<node>(v))
					bound.insert(canonize<node>(v));
		for (tref v : tau::get(r.first).select_all(stream_occurrence<node>)) {
			const size_t type = get_effective_ba_type<node>(v);
			if (!complete_type<node>(type)) continue;
			tref stream = canonize<node>(v);
			if (bound.contains(stream)) continue;
			auto [it, added] = r.second.emplace(stream, type);
			if (!added && (it->second == 0
				|| is_untyped<node>(it->second))) it->second = type;
		}
		r.first = with_settings_of_constants<node>(r.first);
	}
	return r;
}

// The typed tree @p r that the inference gave of @p n, with the operators whose
// meaning depends on how a type reads its bits written over the types the engines
// read. The typing runs with the hooks off, which build them so. A tree
// lowered already is left as it is. Over finite traces a comparison is
// constrained first (comparisons_over_finite), here or, with
// type_inference_options::comparisons_wait, by the caller. Over infinite ones
// the caller decides the starred reads and starts the formula at step 0 first
// (shift_forward_references).
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> lower_inferred(
		std::pair<tref, subtree_map<node, size_t>> r,
		const type_inference_options& options) {
	if (!r.first) return r;
	r.first = second_order::without_typing<node>(r.first);
	// Even the lowering that leaves comparisons alone consumes the
	// distinction between conversion and reinterpretation. The check
	// for a covered division also lowers the surrounding comparison.
	if (tref d = options.use_defaults ? nullptr : definition_for_storage<node>(r.first);
		d && body_needs_types<node>(d)) {
		if (options.as_typed) *options.as_typed = r.first;
		return r;
	}
	r.first = without_covered_divisions<node>(r.first);
	const bool finite = ltl_finite_routing() && !reads_as_written;
	const bool wait = finite || options.in_parts
		|| (options.comparisons_wait && !reads_as_written
			&& (tree<node>::get(r.first).find_top(
				is<node, tree<node>::weak_mark>)
				|| one_comparison_in_parts_reads_back<node>(r.first)));
	auto lowered = pack_lower_readings<node>(r.first, !wait);
	if (options.as_typed && lowered.has_value()) {
		*options.as_typed = lowered.value();
		if (!wait) if (auto typed = pack_lower_readings<node>(r.first, false);
			typed.has_value()) *options.as_typed = typed.value();
	}
	if (finite && !options.in_parts && !options.comparisons_wait
		&& lowered.has_value())
	{
		trace_guards<node> guards;
		guards.lowered_only = true;
		lowered = comparisons_over_finite<node>(lowered.value(), guards);
	}
	if (lowered.has_value()) return r.first = wait ? lowered.value()
		: conditions_unmarked<node>(lowered.value()), r;
	emit_inference_report(options.diagnostics, std::move(lowered).report());
	return { nullptr, {} };
}

// Where a joined text supplies the heads, use them even if a different
// case of the same recurrence supplied the type. A command without a
// list of imports recognizes a session rule by its text as before.
template <NodeType node>
bool session_rule(tref rel, const type_inference_options& options, bool joined) {
	const auto& defs = definitions<node>::instance();
	if (!options.called) return joined && defs.is_stated(rel);
	const tref head = tree<node>::get(rel).first();
	if (defs.sources && &defs.sources->owners == options.called)
		return defs.sources->session.contains(head);
	const auto i = options.called->find(get_rr_sig<node>(head));
	return i != options.called->end() && !i->second;
}

// One pass of infer_ba_types, with the constant types known so far.
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types_pass(tref n,
		const subtree_map<node, size_t>* global_scope,
		const std::vector<htref>* definition_heads,
		const type_inference_options& user_options) {
	using tau = tree<node>;

	check_limits();
	// The mode is the caller's again on return: a directive in @p n holds
	// for the rest of @p n only (a REPL session runs its directive
	// commands itself).
	overflow_mode_scope keep_mode(arith_overflow_off);
	rounding_mode_scope keep_rounding(rounding_mode);

	// Earlier heads supply parameter types and, for functions, a result.
	std::map<rr_sig, size_t> functions, given;
	// While reading a value, a head from the enclosing text can still
	// be the one as written. Its result may already be known here.
	static thread_local const std::map<rr_sig, size_t>* enclosing = nullptr;
	definition_parameter_types params;
	auto options = user_options;
	term_typing_state<node> plan;
	std::set<rr_sig> open;
	const auto* stored = session_arithmetic<node>;
	// Only the session's own heads keep a setting here. A nearer
	// definition has the settings at its place in the text.
	const bool joined = n && !options.called && tau::get(n).is(tau::spec);
	subtree_set<node> session;
	auto modes_of = [&](tref rel) {
		const tref head = tau::get(rel).first();
		if (session.contains(head)) return stored->at(head);
		return arithmetic_modes{};
	};
	bool separate_modes = false;
	// Only a tree with a call or a definition needs them, and the map
	// costs the size of the registry.
	const bool references = n && tau::get(n).find_top(is<node, tau::ref>);
	if (references) {
		options.declaration = !options.use_defaults && definition_for_storage<node>(n);
		// A replacement can get its type solely from its body.
		// Other heads of the same signature still constrain it.
		nearer_heads<node> own;
		auto origin = [&](const rr_sig& sig) -> std::optional<size_t> {
			if (options.called)
				if (auto it = options.called->find(sig); it != options.called->end())
					return it->second;
			return std::nullopt;
		};
		const auto rules = tau::get(n).select_all(is<node, tau::rec_relation>);
		for (tref rel : rules) {
			const tref head = tau::get(rel).first();
			own.add(head);
			const auto sig = get_rr_sig<node>(head);
			if (auto text = origin(sig)) given[sig] = *text;
			else if (joined && definitions<node>::instance().is_stated(rel)) given[sig] = 0;
			if (stored && stored->contains(head) && session_rule<node>(rel, options, joined))
				session.insert(head);
			if (modes_of(rel) != arithmetic_modes{}) separate_modes = true;
		}
		// Resolve pending applications after identifying the rules as
		// written. Each specification in a stream-typing region has
		// its own reached definitions.
		if (!rules.empty() && !options.declaration) {
			use_hooks_guard<node> hooks_off(false);
			subtree_map<node, tref> changes;
			for (tref spec : tau::get(n).select_top(is<node, tau::spec>)) {
				second_order::detail::constant_operator_pass<node> p;
				const tref typed = p.type_rule_calls(spec);
				if (p.error) {
					emit_inference_error(options.diagnostics, *p.error);
					return { nullptr, {} };
				}
				if (spec == n) n = typed;
				else if (typed != spec) changes.emplace(spec, typed);
			}
			if (!changes.empty()) n = rewriter::replace<node>(n, changes);
		}
		if (definition_heads) for (const auto& h : *definition_heads) {
			const tref head = h->get();
			if (!unwrap_to_ref<node>(head) || own.replaces(head)) continue;
			const auto sig = get_rr_sig<node>(head);
			given.emplace(sig, origin(sig).value_or(0));
			merge_definition_parameters(params, sig, off_head_params<node>(head));
			size_t type = get_effective_ba_type<node>(head);
			if (!type && enclosing && tau_constant_body_depth)
				type = declared_function_type(*enclosing, sig);
			if (type) functions[sig] = type;
		}
		// Before a call is joined with its definition, the argument and
		// result positions must already agree with the body's width rule.
		// Look through earlier callers, also those around a value.
		const auto& uc = uconst_types<node>::instance();
		trefs earlier;
		std::vector<arithmetic_modes> settings;
		if (definition_heads && ((stored && !stored->empty()) || !uc.line_rules.empty())) {
			use_hooks_guard<node> hooks_off(false);
			for (const auto& [head, body] : rules_called_around<node>(uc, n, &session)) {
				if (!given.contains(get_rr_sig<node>(head))) continue;
				const tref d = tau::get(tau::rec_relation, head, body);
				if (!leaves_type_open<node>(d) && has_ba_type<node>(head)) continue;
				earlier.push_back(d);
				settings.push_back(modes_of(d));
			}
		}
		if (!earlier.empty()) {
			plan.params = params;
			plan.mark_results(earlier, functions, settings);
			// A bare call or alias already has a function for its
			// callee even while no width is known for the result.
			for (const auto& sig : plan.computed)
				functions.try_emplace(sig, untyped_type_id<node>());
			options.term_state = &plan;
			if (!options.declaration && !plan.computed.empty()) {
				open = options.open ? *options.open : open_definitions<node>(n);
				open.insert(plan.computed.begin(), plan.computed.end());
				options.open = &open;
			}
		}
	}
	// A value can consist solely of another value. Keep the same
	// definitions visible across such a level.
	const scoped_value visible{ enclosing,
		references || !tau_constant_body_depth ? &functions : enclosing };
	subtree_map<node, size_t> global;
	if (!n || (!separate_modes && !off_has_directive_parts<node>(n)))
		return infer_ba_types_region<node>(n, global_scope ? *global_scope : global,
			functions, params, given, options);
	if (global_scope) global = *global_scope;

	// A directive among the commands of a line or the parts of a
	// specification: each command or part is typed in the mode in force
	// where it stands, the definitions and stream types of the earlier
	// ones known to the later ones.
	auto failed = std::pair<tref, subtree_map<node, size_t>>{ nullptr, {} };
	auto part = [&](tref c, const type_inference_options& how) -> tref {
		auto here = how;
		here.term_state = &plan;
		auto r = infer_ba_types_region<node>(c, global,
			functions, params, given, here);
		// Lower each rounding operation in the mode of its part.
		if (!how.learning) {
			here.in_parts = true;
			r = lower_inferred<node>(std::move(r), here);
		}
		if (!r.first) return nullptr;
		for (auto& [k, v] : r.second) global.insert_or_assign(k, v);
		return r.first;
	};
	const auto& t = tau::get(n);
	if (t.is(tau::cli)) {
		trefs out, run;
		auto flush = [&]() {
			if (run.empty()) return true;
			tref typed = part(tau::get(t.value, run), options);
			run.clear();
			if (!typed) return false;
			for (tref c : tau::get(typed).children()) out.push_back(c);
			return true;
		};
		if (!type_commands<node>(n, true, out, flush,
				[&](tref c) { run.push_back(c); return true; })) return failed;
		return { tau::get(t.value, out), std::move(global) };
	}
	// A parsed multiline body has its parts in order. In an assembled
	// specification the definitions are grouped ahead of the main.
	auto walk = [&](const type_inference_options& how) -> tref {
		plan.before = std::exchange(plan.now, {});
		const overflow_mode_scope overflow_before(arith_overflow_off);
		const rounding_mode_scope rounding_before(rounding_mode);
		auto parts = [&](const tau& block) -> tref {
			trefs out = block.get_children();
			// A directive belongs to the source position. Keep the final
			// settings for the main formula after the definitions.
			std::vector<arithmetic_modes> settings;
			for (tref d : out) {
				if (tau::get(d).is(tau::rounding_directive))
					rounding_mode = rounding_directive_mode<node>(d);
				else if (tau::get(d).is(tau::overflow_directive))
					arith_overflow_off = off_directive_is_off<node>(d);
				// A stored definition is one part in its original modes.
				// It changes neither the next definition nor the main formula.
				settings.push_back(tau::get(d).is(tau::rec_relation)
					? modes_of(d) : arithmetic_modes{});
			}
			plan.params = params;
			plan.mark_results(out, functions, settings);
			for (size_t i : plan.reading_order(out)) {
				const auto& d = tau::get(out[i]);
				if (d.is(tau::rounding_directive) || d.is(tau::overflow_directive)) continue;
				const overflow_mode_scope overflow(settings[i].overflow_off);
				const rounding_mode_scope rounding(settings[i].rounding);
				out[i] = part(out[i], how);
				if (!out[i]) return nullptr;
			}
			return tau::get(block.value, out);
		};
		if (t.is(tau::spec_multiline)) return parts(t);
		trefs out;
		for (tref c : t.children()) {
			const auto& block = tau::get(c);
			tref typed = block.is(tau::definitions) ? parts(block) : part(c, how);
			if (!typed) return nullptr;
			out.push_back(typed);
		}
		return tau::get(t.value, out);
	};
	auto how = options;
	std::set<rr_sig> local;
	if (!how.open) {
		local = open_definitions<node>(n);
		how.open = &local;
	}
	std::optional<typename definitions<node>::text_scope> text;
	if (!how.open->empty()) {
		text.emplace();
		for (tref d : t.select_all(is<node, tau::rec_relation>))
			text->add(get_rr_sig<node>(tau::get(d).first()));
		for (const auto& head : *how.open) given.emplace(head, text->depth());
	}
	trefs written;
	for (tref c : t.children()) {
		const auto& block = tau::get(c);
		if (!block.is(tau::definitions)) written.push_back(c);
		else for (tref d : block.children()) written.push_back(d);
	}
	// Calls, definitions and streams can carry types in either direction
	// across a directive. Settle them before a part applies defaults.
	if (!how.open->empty() || looks_ahead<node>(written)) {
		how.learning = true;
		plan.last = plan.retry;
		for (bool more = true; more;) {
			const auto before = std::tuple(functions, params, global);
			plan.pending.reset();
			if (!walk(how)) return failed;
			more = before != std::tie(functions, params, global);
			// Only a walk without news allows the next guess, in all the parts, and
			// what it brings goes round before another one.
			if (more) plan.last = plan.retry;
			else if (plan.pending && *plan.pending != plan.finish) {
				plan.last = *plan.pending;
				more = true;
			}
		}
		plan.last = plan.finish;
		how.learning = false;
	}
	const tref typed = walk(how);
	return typed ? std::pair{ typed, std::move(global) } : failed;
}

// Whether the command @p c may hold an uninterpreted constant: one written
// in it, a tau constant of it not read yet (its source may spell one in any
// form the grammar takes, `<:c>`, `<foo:c>` or `< :c>`). What a call in it
// calls is not looked at here.
template <NodeType node>
bool uconst_command(tref c) {
	using tau = tree<node>;
	bool found = false;
	for_each_uconst<node>(c, [&](tref, size_t) { found = true; });
	return found || tau::get(c).find_top(is_unread_tau_constant<node, true>);
}

// Types the commands of the input line @p n one after the other, each by an
// outermost inference of its own. Each name has one type per depth in
// the command, and the streams of a command and of its constants of type tau
// have one typing (command_stream_types). Each command sees the stream
// types, the definitions and the `overflow` mode the commands before it
// leave, as infer_ba_types_pass carries them between the runs of a line;
// the session records them once the whole line is typed (the caller).
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types_by_command(tref n,
		const subtree_map<node, size_t>* global_scope,
		const std::vector<htref>* definition_heads,
		const type_inference_options& options) {
	using tau = tree<node>;
	auto& uc = uconst_types<node>::instance();
	typename uconst_types<node>::rule_scope guard{ uc };
	overflow_mode_scope keep_mode(arith_overflow_off);
	rounding_mode_scope keep_rounding(rounding_mode);
	const bool modes = off_has_directive_parts<node>(n);
	subtree_map<node, size_t> scope;
	if (global_scope) scope = *global_scope;
	// Until a command declares a rule, read the caller's table directly.
	std::vector<htref> heads;
	definition_places<node> places;
	auto put = [&](const htref& h) {
		const auto p = places.put(untyped_definition_head<node>(h->get()));
		places.put_at(heads, p, h);
	};
	type_inference_options command = options;
	command.in_parts = true;
	trefs out;
	auto type_one = [&](tref c) {
		// a line of this one command, as infer_ba_types_pass types a run
		auto [line, types] = infer_ba_types<node>(
			tau::get(tau::get(n).value, trefs{ c }), &scope, definition_heads,
			command);
		if (!line) return false;
		const tref typed = tau::get(line).first();
		out.push_back(typed);
		for (auto& [k, v] : types) scope.insert_or_assign(k, v);
		// A rule inside a specification belongs to that command alone.
		const tref def = definition_for_storage<node>(typed);
		if (!def) return true;
		if (definition_heads != &heads) {
			if (definition_heads) for (const auto& h : *definition_heads) put(h);
			definition_heads = &heads;
		}
		const auto& rr = tau::get(def);
		put(tau::geth(rr.first()));
		uc.line_rules.emplace_back(tau::geth(rr.first()), tau::geth(rr.second()));
		return true;
	};
	if (!type_commands<node>(n, modes, out, [] { return true; }, type_one))
		return { nullptr, {} };
	return { tau::get(tau::get(n).value, out), std::move(scope) };
}

// Whether @p n holds a constant of type tau, or of no type yet, still to be
// read from its source.
template <NodeType node>
bool holds_unread_tau_constant(tref n) {
	return n && tree<node>::get(n).find_top(is_unread_tau_constant<node>);
}

// The last declaration wins in the first one's slot. Keeping one per
// name also keeps the registry from warning again on each later part.
template <NodeType node>
static size_t declare_spec_type(htrefs& types, tref td) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	const size_t name = tt(td) | tau::new_type_name | tt::data;
	for (size_t i = 0; i < types.size(); ++i)
		if ((tt(types[i]->get()) | tau::new_type_name | tt::data) == name) {
			types[i] = tau::geth(td);
			return i;
		}
	types.push_back(tau::geth(td));
	return types.size() - 1;
}

// A declaration disappears in ADT flattening. Keep it for the texts
// inside this one. An empty result means they can borrow the outer list.
template <NodeType node>
static htrefs types_for_values(tref written, const htrefs* inherited) {
	using tau = tree<node>;
	htrefs types;
	if (written) for (tref td : tau::get(written).select_all(is<node, tau::type_def>)) {
		if (types.empty() && inherited) types = *inherited;
		declare_spec_type<node>(types, td);
	}
	return types;
}

// Read nested specifications without typing them, starting with a
// command or with the text of one value read on its own. Each body has
// its own definitions, but shares streams with the command. A failed
// parse waits for the actual reading, which can report the right type.
template <NodeType node>
std::vector<std::pair<tref, size_t>> tau_constant_bodies(tref n,
	const std::string* value,
	const std::vector<htref>* definition_heads, tref in_values = nullptr,
	std::map<size_t, second_order::detail::constant_operator_pass<node>>* gather = nullptr)
{
	using tau = tree<node>;
	// A text at its depth, and the number of the nearest body around it that states
	// definitions, counted from 1: 0 where none does.
	struct source { text_to_read text; size_t depth, around;
		auto operator<=>(const source&) const = default; };
	// An untyped occurrence may be skipped. Only accepted bodies count
	// as seen, whether or not a later occurrence spells the type.
	std::vector<std::pair<source, bool>> sources;
	if (value) sources.emplace_back(
		source{ { *value, pretty_printer_charvar }, 1, 0 }, true);
	auto collect = [&](tref t, size_t depth, size_t around) {
		for (tref c : tau::get(t).select_all(is_unread_tau_constant<node>)) {
			auto written = unread_constant_text<node>(c);
			const size_t ty = get_effective_ba_type<node>(c);
			sources.emplace_back(source{ std::move(written), depth, around },
				ty && is_tau_type<node>(ty));
		}
	};
	auto defined = [](tref t) {
		std::set<size_t> names;
		for (tref rr : tau::get(t).select_all(is<node, tau::rec_relation>))
			if (tref h = unwrap_to_ref<node>(tau::get(rr).first()); h)
				names.insert(tau::get(h)[0].get_string_id());
		return names;
	};
	// One count per defining body. The command and session together
	// count as one outside definition for the purpose of renaming.
	std::map<size_t, size_t> definitions_of;
	if (n) for (size_t sid : defined(n)) definitions_of[sid] = 1;
	if (definition_heads) for (const htref& h : *definition_heads)
		if (tref r = unwrap_to_ref<node>(h->get()))
			definitions_of[tau::get(r)[0].get_string_id()] = 1;

	// Without a declaration a(b|c) can be a product of sbf. A number
	// alone need not be a specification either ({3/4} can be qlt),
	// but beside <:c> it may settle a stream compared with <:c>.
	auto counts = [&](tref t, bool names_constant) {
		return tau::get(t).find_top([&](tref x) {
			return stream_occurrence<node>(x) || (tau::get(x).is(tau::ref)
					&& definitions_of.contains(tau::get(x)[0].get_string_id()))
				|| (is_unread_tau_constant<node>(x) && (names_constant
					|| !is_plain_number(tau::get(x).first_tree().get_string())));
		});
	};
	if (n) collect(n, 1, 0);
	if (in_values) collect(in_values, 2, 0);
	use_hooks_guard<node> hooks_off(false);
	const scoped_value top_level{ semantic_operators_allowed, true };
	const size_t outside = tau_constant_body_depth;
	std::vector<std::pair<tref, size_t>> bodies;
	struct body_scope {
		std::set<size_t> names;
		size_t parent;
		std::map<size_t, tref> renames{};
		size_t types_at = 0;
		htrefs types{};
		decltype(tau_dynamic_context::values) type_names{};
	};
	std::vector<body_scope> scopes(1); // zero is outside all bodies
	std::set<source> seen;
	// A body may name itself through its leaves. The text of a constant is
	// shorter than the text around it, so the list comes to an end.
	for (size_t i = 0; i < sources.size(); ++i) {
		// Take the text out of the list: collect() below can grow it.
		auto [input, typed] = std::move(sources[i]);
		if (seen.contains(input)) continue;
		const auto& [text, depth, around] = input;
		const charvar_scope<node> names(text.charvar);
		const scoped_value at_depth(tau_constant_body_depth, outside + depth);
		tref written = nullptr;
		// (a stream declared with a record type is flattened as the
		// reading of the constant flattens it, each member of its type)
		const size_t at = scopes[around].types_at;
		tau_dynamic_context dynamic;
		if (at) dynamic.values = scopes[at].type_names;
		else if (value_type_names) dynamic.values = value_type_names->values;
		typename tau::get_options opts{ .parse = { .start = tau::spec, .dynamic_ctx = &dynamic },
			.infer_ba_types = false, .reget_with_hooks = false,
			.definition_heads = definition_heads,
			.context = definitions<node>::instance().get_io_context(),
			.session_type_defs = at ? &scopes[at].types : value_type_defs<node>,
			.as_written = &written };
		tref body = tau::get(text.text, opts).value_or(nullptr);
		if (!body) {
			// The multiline grammar also takes arithmetic directives.
			opts.parse.start = tau::spec_multiline;
			body = tau::get(text.text, opts).value_or(nullptr);
		}
		// An application can need the declaration of a later sibling even
		// to link as a call with several arguments. Read its original tree
		// in the scope of its enclosing definitions, outermost first.
		if (gather && written) {
			auto& pass = (*gather)[outside + depth];
			pass.defs = {};
			for (const auto& [head, rhs] : uconst_types<node>::instance().line_rules)
				pass.defs.local.push_back(tau::get(tau::rec_relation, head->get(), rhs->get()));
			if (n) {
				if (tref spec = tau::get(n).find_top(is<node, tau::spec>))
					pass.defs.read(spec);
			}
			trefs parents;
			for (size_t k = around; k; k = scopes[k].parent)
				parents.push_back(bodies[k - 1].first);
			for (tref parent : parents | std::views::reverse) pass.defs.read(parent);
			pass.defs.read(written);
			const tref main = tau::get(written).find_top(is<node, tau::main>);
			pass.read_kinds(main ? main : written, false, true);
			if (!body) collect(written, depth + 1, around);
		}
		if (!body) continue;
		const bool names_constant = tau::get(body).find_top(is_uconst<node>) != nullptr;
		if (!typed && !counts(body, names_constant)) continue;
		auto types = types_for_values<node>(written, opts.session_type_defs);
		scopes.push_back({ defined(body), around });
		scopes.back().types_at = at;
		if (!types.empty()) {
			scopes.back().types_at = scopes.size() - 1;
			scopes.back().types = std::move(types);
			scopes.back().type_names = std::move(dynamic.values);
		}
		for (size_t sid : scopes.back().names) ++definitions_of[sid];
		// Bodies without constant symbols can share the outer resolver.
		bodies.emplace_back(body, names_constant ? depth : 0);
		const bool inherits = scopes.back().names.empty() && scopes.back().types.empty();
		collect(body, depth + 1, inherits ? around : bodies.size());
		seen.insert(std::move(input));
	}
	// Inherit the nearest surrounding definition unless this body
	// states its own. Only names with a collision need a private spelling: two
	// bodies that write the same definition each type their own. It is printed
	// as it was written (tau_body_definition_names).
	for (size_t k = 0; k < bodies.size(); ++k) {
		auto& scope = scopes[k + 1];
		auto& apart = scope.renames;
		apart = scopes[scope.parent].renames;
		for (size_t sid : scope.names) if (definitions_of.at(sid) > 1) {
			const std::string written(dict(sid));
			const std::string name = written + "#" + std::to_string(k + 1);
			tau_body_definition_names.insert_or_assign(name, written);
			apart.insert_or_assign(sid, build_sym<node>(name));
		}
		if (apart.empty()) continue;
		subtree_map<node, tref> renamed;
		for (tref s : tau::get(bodies[k].first).select_all(is<node, tau::sym>))
			if (auto it = apart.find(tau::get(s).get_string_id());
				it != apart.end()) renamed.emplace(s, it->second);
		bodies[k].first = rewriter::replace<node>(bodies[k].first, renamed);
	}
	return bodies;
}

// The typing of the streams of a command that holds a constant of type tau
// (tau_stream_typing), before any of its constants is read: the formula
// @p n of the command (none for a constant read on its own) and the bodies
// @p bodies of its constants, at any depth (tau_constant_bodies), typed
// together, the streams of one name being one stream, in @p base, the
// session as the commands before this one left it. A type the session
// gives a stream binds, as in any command: the text types only the streams
// the session leaves untyped, and a stream nothing types has the default
// type, tau. The definitions of all these texts, and those that only the
// constants call (type_inference_options::in_values), type streams too: by
// what they are written with, and by the types that calls in any of the texts
// give them. Two types for a stream, from the text or from the session and
// the text, are the type error, reported in @p options. A value read on
// its own (a stream value, a constant of an API call) keeps the types its
// text gives, the declared streams of the session but those binding, for the
// run's own check of the value to report a type other than the run's:
// @p by_text gets the names of the streams with such a type. It comes with the
// streams that the run checks: where the text gives a declared one of them
// another type, the text is typed without their declarations. Gives the scope
// to type the command in, @p base with the types found, and every type by
// name; nullopt on an error.
template <NodeType node>
std::optional<std::pair<subtree_map<node, size_t>, std::map<std::string,
	size_t>>> command_stream_types(tref n,
		const std::vector<std::pair<tref, size_t>>& bodies,
		const subtree_map<node, size_t>* base,
		const std::vector<htref>* definition_heads,
		type_inference_options options,
		std::set<std::string>* by_text = nullptr)
{
	using tau = tree<node>;
	// Use a separate resolver for each signature. As with arithmetic
	// directives, only stream types pass from one region to the next.
	std::vector<std::pair<tref, size_t>> regions;
	std::vector<trefs> parts(1);
	if (n) parts.front().push_back(n);
	for (auto [body, depth] : bodies) {
		if (off_has_directive_parts<node>(body))
			regions.emplace_back(body, depth);
		else {
			if (parts.size() <= depth) parts.resize(depth + 1);
			parts[depth].push_back(body);
		}
	}
	// no constant of type tau is read meanwhile: its body takes part
	tau_stream_typing typing;
	typing.typing = true;
	tau_stream_typing_scope in_force(&typing);
	for (size_t d = 0; d < parts.size(); ++d)
		if (!parts[d].empty())
			regions.emplace_back(tau::get(tau::cli, parts[d]), d);
	const size_t typed_here = regions.size();
	// Asked for what it says, and typed where it is called.
	auto ask = [&regions](tref given) { regions.emplace_back(tau::get(tau::spec,
		given, tau::get(tau::main, tau::_T())), 1); };
	if (options.in_values) ask(options.in_values);
	// So are the definitions of the session. A line is read, its constants with it,
	// before it is joined with those that it calls.
	const size_t of_text = regions.size();
	std::map<rr_sig, size_t> called;
	typename definitions<node>::rule_sources sources{ called, {} };
	if (n) {
		trefs texts{ n };
		for (const auto& [body, _] : bodies) texts.push_back(body);
		if (options.in_values) texts.push_back(options.in_values);
		trefs around;
		for (const auto& [head, body] : rules_called_around<node>(
			uconst_types<node>::instance(), tau::get(tau::cli, texts), &sources.session))
				around.push_back(tau::get(tau::rec_relation, head, body));
		if (!around.empty()) ask(tau::get(tau::definitions, around));
	}
	// All of them are one text in parts: a definition has one type in it, which its own
	// text or a call in any part gives.
	auto& defs = definitions<node>::instance();
	std::optional<typename definitions<node>::text_scope> one_text;
	const auto* stored = session_arithmetic<node>;
	std::set<rr_sig> open;
	if (regions.size() > 1) {
		const bool joined = n && tau::get(n).is(tau::spec) && !options.called;
		if (options.called) called = *options.called;
		one_text.emplace();
		for (size_t i = 0; i < regions.size(); ++i) {
			const auto& part = tau::get(regions[i].first);
			for (tref d : part.select_all(is<node, tau::rec_relation>)) {
				const tref head = tau::get(d).first();
				const auto sig = get_rr_sig<node>(head);
				if (leaves_type_open<node>(d)) open.insert(sig);
				if (i < of_text) one_text->add(sig);
				if (i < of_text && stored && stored->contains(head)
					&& session_rule<node>(d, options, joined))
					sources.session.insert(head);
				called.emplace(sig, i >= of_text || (joined && defs.is_stated(d))
					? 0 : one_text->depth());
			}
		}
		options.called = &called;
		options.open = &open;
	}
	const scoped_value origins{ defs.sources, options.called == &called
		? &sources : defs.sources };
	// the type the typed tree gives each stream, 0 for none
	auto types_of = [&](tref typed) {
		std::map<std::string, size_t> m;
		for (tref v : tau::get(typed).select_all(stream_occurrence<node>)) {
			size_t ty = tau::get(v).get_ba_type();
			if (!complete_type<node>(ty)) ty = 0;
			auto [it, fresh] = m.emplace(get_var_name<node>(v), ty);
			if (!fresh && !it->second) it->second = ty;
		}
		return m;
	};
	// A directive changes how a body types arithmetic, but a type found
	// there binds everywhere. Pass the firm types of streams and definitions
	// between regions as long as one of them gets one, before applying any defaults.
	auto infer = [&](const subtree_map<node, size_t>& initial,
		type_inference_options local) -> tref {
		local.as_typed = nullptr; // only the command gives its typed tree back
		if (regions.size() == 1) {
			typing.body_depth = regions.front().second;
			return infer_ba_types_pass<node>(regions.front().first, &initial,
				definition_heads, local).first;
		}
		auto known = initial;
		// Local function signatures are shared with calls under braces,
		// just as stream types are. The names of private heads have
		// already been made distinct by tau_constant_bodies.
		std::vector<htref> heads;
		if (definition_heads) heads = *definition_heads;
		bool more;
		do {
			const size_t calls = defs.types_taken.size();
			more = false;
			for (auto [part, depth] : regions) {
				typing.body_depth = depth;
				report scratch;
				auto quiet = local;
				quiet.diagnostics = &scratch;
				quiet.use_defaults = false;
				// What is refused gives no type: below, the refusal
				// names both of the calls that disagree.
				const size_t before = defs.types_taken.size();
				auto typed = infer_ba_types_pass<node>(part, &known,
					&heads, quiet);
				if (!typed.first) { defs.keep_types(before); continue; }
				for (tref rr : tau::get(typed.first).select_all(is<node, tau::rec_relation>)) {
					const tref head = tau::get(rr).first();
					if (std::ranges::any_of(heads, [&](const htref& h) {
						return tau::subtree_equals(h->get(), head); })) continue;
					heads.push_back(tau::geth(head));
					more = true;
				}
				for (const auto& [name, ty] : types_of(typed.first)) if (ty) {
					const tref v = build_canonized_io_var<node>(name);
					auto& old = known[v];
					if (complete_type<node>(old)) continue;
					old = ty;
					more = true;
				}
			}
			more |= defs.types_taken.size() != calls;
		} while (more);
		trefs all;
		for (size_t i = 0; i < typed_here; ++i) {
			const auto [part, depth] = regions[i];
			typing.body_depth = depth;
			auto typed = infer_ba_types_pass<node>(part, &known,
				&heads, local);
			if (!typed.first) return nullptr;
			all.push_back(typed.first);
		}
		return tau::get(tau::cli, all);
	};
	subtree_map<node, size_t> scope;
	if (base) scope = *base;
	std::map<std::string, size_t> types;
	// a command: typed once, in the session
	bool again = true;
	if (by_text) {
		// what the text gives: typed without the session's types but
		// those of its declared streams; a failure here leaves the
		// session's types as they are, for the typing below to report
		subtree_map<node, size_t> declared;
		const auto& names
			= definitions<node>::instance().get_io_context()->declared;
		for (const auto& [k, ty] : scope)
			if (is_io_var<node>(k)
				&& names.contains(get_var_name<node>(k)))
					declared.emplace(k, ty);
		report scratch;
		type_inference_options quiet = options;
		quiet.use_defaults = false;
		quiet.diagnostics = &scratch;
		const auto checked = std::exchange(*by_text, {});
		tref text = infer(declared, quiet);
		if (!text && !checked.empty()) {
			std::erase_if(declared, [&](const auto& kv) {
				return checked.contains(get_var_name<node>(kv.first)); });
			text = infer(declared, quiet);
		}
		again = !text;
		if (text) types = types_of(text);
		// Prefer a firm textual type. Only an open name also present in
		// the session needs another pass with the session's types.
		std::erase_if(scope, [&](const auto& kv) {
			if (!is_io_var<node>(kv.first)) return false;
			auto it = types.find(get_var_name<node>(kv.first));
			if (it == types.end()) return false;
			if (it->second) return true;
			again = true;
			return false;
		});
		for (const auto& [name, ty] : types) if (ty) {
			scope.emplace(build_canonized_io_var<node>(name), ty);
			by_text->insert(name);
		}
	}
	if (again) {
		tref typed = infer(scope, options);
		if (!typed) return std::nullopt;
		types = types_of(typed);
	}
	// (a stream nothing types is left to the command's own defaults, which
	// are the same)
	const size_t by_default = options.default_type.value_or(default_type_id<node>());
	for (auto& [name, ty] : types) {
		if (ty) scope.insert_or_assign(build_canonized_io_var<node>(name),
			ty);
		else ty = by_default;
	}
	return std::make_pair(std::move(scope), std::move(types));
}

// The typing of a constant of type tau that is read on its own, a stream value or a
// constant of an API call with the source @p src: by its text first and then by the
// session (command_stream_types), for the run to check it against its own
// types. The run checks the streams that an @p input names.
template <NodeType node>
result<tau_stream_typing> typing_on_its_own(const std::string& src, bool input = false) {
	using tau = tree<node>;
	const tau_constant_traces_scope traces;
	result<tau_stream_typing> r;
	auto& defs = definitions<node>::instance();
	const auto bodies = tau_constant_bodies<node>(nullptr, &src,
		defs.get_definition_heads());
	report rep;
	std::set<std::string> named, by_text;
	if (!bodies.empty()) for (tref v : tau::get(bodies.front().first).select_all(
			stream_occurrence<node>)) named.insert(get_var_name<node>(v));
	if (input) by_text = named;
	auto typed = command_stream_types<node>(nullptr, bodies,
		defs.get_global_scope(), defs.get_definition_heads(),
		{ .diagnostics = &rep }, &by_text);
	if (!typed) {
		r.append(std::move(rep));
		if (!r.has_error()) r.error(code::type_error, "the streams of "
			"the constant do not type: " + truncate_for_message(src));
		return r;
	}
	tau_stream_typing typing;
	typing.on_its_own = true;
	typing.types = std::move(typed->second);
	for (const auto& name : named)
		if (by_text.contains(name)) typing.annotated.insert(name);
	return r.with_value(std::move(typing));
}

// infer_ba_types, before the operators that read a sign are lowered.
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types_unlowered(tref n,
		const subtree_map<node, size_t>* global_scope,
		const std::vector<htref>* definition_heads,
		const type_inference_options& options) {
	using tau = tree<node>;
	auto& uc = uconst_types<node>::instance();
	// An input line of more than one command is typed command by command,
	// each against the session as the commands before it leave it,
	// whatever they hold: how a line is split does not change a typing.
	if (uc.depth == 0 && n && tau::get(n).is(tau::cli)
		&& tau::get(n).children_size() > 1)
			return infer_ba_types_by_command<node>(n, global_scope,
				definition_heads, options);
	// A rule used solely in a value is joined at its call depth. Keep
	// the head in scope for the joint stream typing. This applies also
	// to a specification in a command and to a block inside a block.
	const tref spec = !n ? nullptr : tau::get(n).is(tau::spec) ? n
		: tau::get(n).is(tau::cli) && tau::get(n).find_top(is<node, tau::rec_relation>)
			? tau::get(n).find_top(is<node, tau::spec>) : nullptr;
	typename uconst_types<node>::rule_scope local{ uc };
	if (spec && tau::get(spec).child_is(tau::definitions)) {
		using tt = typename tau::traverser;
		const tref defs = tt(spec) | tau::definitions | tt::ref;
		const auto outside = definitions_outside_program<node>(spec);
		// During the reading of a value, a call sees local rules before
		// stored ones. The recursive inference below keeps the other
		// rules in its own scope.
		if (holds_unread_tau_constant<node>(spec))
			for (tref d : tau::get(defs).children()) {
				const auto& rr = tau::get(d);
				if (rr.is(tau::rec_relation) && (outside.empty() || outside.contains(d)))
					uc.line_rules.emplace_back(tau::geth(rr.first()), tau::geth(rr.second()));
			}
		if (!outside.empty()) {
			const trefs written = tau::get(defs).get_children();
			std::vector<htref> heads;
			if (definition_heads) heads = *definition_heads;
			trefs kept, in_values;
			for (tref d : written) {
				if (!outside.contains(d)) { kept.push_back(d); continue; }
				heads.push_back(tau::geth(tau::get(d).first()));
				in_values.push_back(d);
			}
			auto how = options;
			how.in_values = tau::get(tau::definitions, in_values);
			trefs ch;
			for (tref c : tau::get(spec).get_children())
				if (c != defs) ch.push_back(c);
				else if (!kept.empty())
					ch.push_back(tau::get(tau::definitions, kept));
			auto put = [](tref root, tref from, tref to) {
				if (root == from) return to;
				subtree_map<node, tref> change;
				change.emplace(from, to);
				return rewriter::replace<node>(root, change);
			};
			const tref reduced = tau::get(tau::get(spec).value, ch);
			auto typed = infer_ba_types<node>(put(n, spec, reduced),
				global_scope, &heads, how);
			if (!typed.first) return typed;
			const tref inner = spec == n ? typed.first
				: tau::get(typed.first).find_top(is<node, tau::spec>);
			if (!inner) return typed;
			const tref tdefs = tt(inner) | tau::definitions | tt::ref;
			trefs typed_kept;
			if (tdefs) typed_kept = tau::get(tdefs).get_children();
			trefs all;
			if (typed_kept.size() == kept.size()) {
				size_t k = 0;
				for (tref d : written)
					all.push_back(outside.contains(d) ? d : typed_kept[k++]);
			} else {
				all = std::move(typed_kept);
				all.insert(all.end(), in_values.begin(), in_values.end());
			}
			trefs out;
			for (tref c : tau::get(inner).get_children())
				if (c != tdefs) out.push_back(c);
			out.insert(out.begin(), tau::get(tau::definitions, all));
			typed.first = put(typed.first, inner, tau::get(tau::get(inner).value, out));
			return typed;
		}
	}
	typename definitions<node>::types_scope given;
	// The record of the constant types lives as long as the outermost
	// inference, also when a limit unwinds it.
	struct depth_guard {
		uconst_types<node>& uc;
		~depth_guard() {
			if (--uc.depth) return;
			uc.levels.clear(), uc.changed = uc.stale = false;
		}
	} guard{ uc };
	const bool outermost = ++uc.depth == 1;
	if (outermost) uc.types_before = given.before;
	if (!n) return infer_ba_types_pass<node>(n, global_scope,
		definition_heads, options);
	const std::pair<tref, subtree_map<node, size_t>> failed{ nullptr, {} };

	// The constants @p n gives a type to.
	subtree_map<node, size_t> annotated;
	for (tref c : tau::get(n).select_all([](tref x) {
		return uconst_variable<node>(tau::get(x)) && has_ba_type<node>(x); }))
		annotated.insert_or_assign(canonize<node>(c),
			get_effective_ba_type<node>(c));

	if (tau::get(n).find_top(is<node, tau::ref>)
		&& !seed_uconst_types_from_definitions<node>(uc, n, options))
			return failed;

	// The streams of a formula that holds a constant of type tau are typed
	// once with the bodies of its constants, before any of them is read
	// (command_stream_types): the formula is typed in the scope that gives,
	// and its constants are read with those types (tau_stream_typing), and
	// record nothing in the session themselves: the command records its
	// types once its line is typed. So also when no body is typed (no
	// constant names a stream): no constant of a command is read on its
	// own. Not again for a formula read while such a typing is in force, a
	// body.
	std::optional<tau_stream_typing> streams;
	std::optional<tau_stream_typing_scope> streams_in_force;
	using pass = second_order::detail::constant_operator_pass<node>;
	typename pass::signatures signatures;
	std::optional<scoped_value<const typename pass::signatures*>> command;
	subtree_map<node, size_t> command_scope;
	const subtree_map<node, size_t>* scope = global_scope;
	if (outermost && !tau_stream_typing_in_force
		&& holds_unread_tau_constant<node>(n))
	{
		streams.emplace();
		streams->keep_value_syntax = options.keep_value_syntax;
		std::map<size_t, pass> gathered;
		auto bodies = tau_constant_bodies<node>(n, nullptr,
			definition_heads, options.in_values, &gathered);
		for (const auto& [depth, p] : gathered) {
			if (p.error) {
				emit_inference_error(options.diagnostics, *p.error);
				return failed;
			}
			for (const auto& [name, type] : p.functions)
				signatures[depth].emplace(name, tau::geth(type));
			for (const auto& [name, k] : p.constants)
				signatures[depth].emplace(name, tau::geth(k.type));
		}
		if (!signatures.empty()) {
			command.emplace(pass::command, &signatures);
			bodies = tau_constant_bodies<node>(n, nullptr, definition_heads, options.in_values);
		}
		if (!bodies.empty()) {
			auto typed = command_stream_types<node>(n, bodies,
				global_scope, definition_heads, options);
			if (!typed) return failed;
			command_scope = std::move(typed->first);
			scope = &command_scope;
			streams->types = std::move(typed->second);
		}
		streams_in_force.emplace(&*streams);
	}

	// A pass that found or refined a firm type that some use did not have
	// runs again, with the firm types, which reads the tau constants of @p n
	// again. Each such pass makes a constant firm or completes its type,
	// and a firm type is never dropped: the passes end.
	for (;;) {
		if (outermost) uc.changed = uc.stale = false;
		if (!record_uconst_types<node>(uc, n, n, options, &annotated))
			return failed;
		auto result = infer_ba_types_pass<node>(n, scope,
			definition_heads, options);
		if (!result.first) return result;
		if (!record_uconst_types<node>(uc, n, result.first, options,
				&annotated))
			return failed;
		if (!outermost || !uc.stale || !uc.changed) {
			given.kept = true;
			return result;
		}
		definitions<node>::instance().keep_types(given.before);
		LOG_DEBUG << "Typing again with the constant types found: "
			<< LOG_FM(n);
		for (auto& level : uc.levels)
			std::erase_if(level, [](const auto& kv) { return kv.second.weak; });
		// (the constants are read again, with the firm types, also those
		// of a constant read on its own)
		if (tau_stream_typing_in_force)
			tau_stream_typing_in_force->read.clear();
	}
}

/// @p typed with each side of -, &&& and ||| as the constant of type tau of the
/// programs that realize it (tau_tree_from_parser.tmpl.h).
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> with_program_sets(
	std::pair<tref, subtree_map<node, size_t>> typed,
	const type_inference_options& options);

/** @internal @copydoc infer_ba_types @endinternal */
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types(tref n,
		const subtree_map<node, size_t>* global_scope,
		const std::vector<htref>* definition_heads,
		const type_inference_options& options) {
	// the application of a function is typed as a call is
	if (second_order::has_application<node>(n)) {
		auto r = infer_ba_types<node>(second_order::as_calls<node>(n),
			global_scope, definition_heads, options);
		if (!r.first) return r;
		r.first = second_order::as_applications<node>(r.first);
		for (tref* kept : { options.as_typed, options.unlowered })
			if (kept && *kept) *kept = second_order::as_applications<node>(*kept);
		return r;
	}
	using tau = tree<node>;
	std::vector<size_t> priority;
	if (n && tau::get(n).find_top(is<node, tau::definitions>)) {
		use_hooks_guard<node> hooks_off(false);
		n = effective_definitions<node>(n, priority);
	}
	auto r = infer_ba_types_unlowered<node>(n, global_scope,
		definition_heads, options);
	if (r.first && !priority.empty()) {
		use_hooks_guard<node> hooks_off(false);
		trefs parts = tau::get(r.first).get_children();
		for (tref& d : parts) if (tau::get(d).is(tau::definitions)) {
			const trefs typed = tau::get(d).get_children();
			DBG(assert(typed.size() == priority.size());)
			if (typed.size() != priority.size()) {
				emit_inference_error(options.diagnostics,
					"typing changed the number of definitions", code::internal_error);
				return { nullptr, {} };
			}
			trefs ordered(typed.size());
			for (size_t i = 0; i < typed.size(); ++i) ordered[priority[i]] = typed[i];
			d = tau::get(tau::definitions, ordered);
		}
		r.first = tau::get(tau::get(r.first).value, parts);
	}
	if (r.first && options.unlowered && !options.in_parts) *options.unlowered = r.first;
	r = lower_inferred<node>(std::move(r), options);
	// Only the tree as typed keeps the texts of the constants. A line of several commands
	// is put together first, but for the sides of -, &&& and |||, which are read here.
	if (r.first && options.as_typed && (!options.in_parts
		|| tau::get(r.first).find_top(is_semantic_operator<node>)))
			r.first = without_texts_of_constants<node>(r.first);
	return with_program_sets<node>(std::move(r), options);
}

// Only logical quantifiers open resolver scopes. A fall or fex that
// shares a name with another binding or a free variable needs a private
// name until inference returns the typed tree or reports a conflict, as in
// `x:bv[1] = 0 && (fex x:sbf x) != 0`.

// The string id of the name at the head of @p var: its own name, with or
// without a member path, or the name of its stream; 0 for a constant or
// anything else.
template <NodeType node>
size_t head_name_sid(tref var) {
	using tau = tree<node>;
	if (!var || !tau::get(var).is(tau::variable)) return 0;
	tref head = tau::get(var).first();
	if (head && tau::get(head).is(tau::io_var)) head = tau::get(head).first();
	return head && tau::get(head).is(tau::var_name)
		? tau::get(head).get_string_id() : 0;
}

// What inference identifies @p var by (its canonized form: the name, the
// member path, the stream without its offset), or nullptr when @p var
// cannot be bound (a constant).
template <NodeType node>
tref binder_key(tref var) {
	return head_name_sid<node>(var) ? canonize<node>(var) : nullptr;
}

// Counts by inference key the binders (all, ex, fall, fex) in @p n, and
// collects the keys of the variables that occur free in it; @p bound holds
// the keys bound around @p n. The index variable of a stream offset
// (`o[t]`) is not a term.
template <NodeType node>
void count_binder_names(tref n, std::vector<tref>& bound,
	std::map<tref, size_t>& binders, std::set<tref>& free_names)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.is(tau::offset)) return;
	if (t.is(tau::variable)) {
		if (tref key = binder_key<node>(n); key && !std::ranges::contains(bound, key))
			free_names.insert(key);
		return;
	}
	tref key = is_logical_or_functional_quant<node>(n) ? binder_key<node>(t.first()) : nullptr;
	if (key) {
		++binders[key];
		bound.push_back(key);
	}
	for (tref c : t.children()) count_binder_names<node>(c, bound, binders, free_names);
	if (key) bound.pop_back();
}

// @p var with the name at its head replaced by the name of string id
// @p sid; a member path and a stream offset are kept.
template <NodeType node>
tref head_name_replaced(tref var, size_t sid) {
	using tau = tree<node>;
	const auto& t = tau::get(var);
	trefs kids = t.get_children();
	if (tau::get(kids[0]).is(tau::io_var)) {
		const auto& io = tau::get(kids[0]);
		trefs io_kids = io.get_children();
		io_kids[0] = tau::build_var_name(sid);
		kids[0] = tau::get(io.value, io_kids);
	} else kids[0] = tau::build_var_name(sid);
	return tau::get(t.value, kids);
}

// @p n with the variable of every fall and fex whose key is in @p clash
// renamed, in the binder and where the binder binds it, to the written name
// followed by the first number that gives a name not in @p used; only the
// name at the head changes. @p env maps a key to the names its enclosing
// binders give it (0: kept); @p written maps each new name to the written
// one.
template <NodeType node>
tref functional_binders_renamed(tref n, const std::set<tref>& clash,
	std::map<tref, std::vector<size_t>>& env,
	std::set<std::string>& used, std::map<size_t, size_t>& written)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.is(tau::offset)) return n;
	if (t.is(tau::variable)) {
		tref key = binder_key<node>(n);
		if (!key) return n;
		auto it = env.find(key);
		if (it == env.end() || it->second.empty() || !it->second.back())
			return n;
		return head_name_replaced<node>(n, it->second.back());
	}
	tref bound = is_logical_or_functional_quant<node>(n)
		? binder_key<node>(t.first()) : nullptr;
	if (bound) {
		size_t fresh = 0;
		if (is_functional_quantifier<node>(n) && clash.contains(bound)) {
			const size_t sid = head_name_sid<node>(t.first());
			const std::string base = dict(sid);
			std::string name;
			size_t k = 1;
			do name = base + std::to_string(k++); while (!used.insert(name).second);
			fresh = dict(name);
			written.emplace(fresh, sid);
		}
		env[bound].push_back(fresh);
	}
	trefs kids = t.get_children();
	bool changed = false;
	for (tref& c : kids)
		if (tref r = functional_binders_renamed<node>(c, clash, env, used,
				written); r != c)
			c = r, changed = true;
	if (bound) env[bound].pop_back();
	return changed ? tau::get(t.value, kids) : n;
}

// @p n with the variable of each fall and fex renamed apart, as
// functional_binders_renamed does, when another binder binds the same
// variable too or it also occurs free; @p written receives the new names.
template <NodeType node>
tref functional_binders_apart(tref n, std::map<size_t, size_t>& written) {
	using tau = tree<node>;
	if (!n || !tau::get(n).find_top(is_functional_quantifier<node>))
		return n;
	std::vector<tref> bound;
	std::map<tref, size_t> binders;
	std::set<tref> free_names;
	count_binder_names<node>(n, bound, binders, free_names);
	std::set<tref> clash;
	for (const auto& [key, k] : binders)
		if (k > 1 || free_names.contains(key)) clash.insert(key);
	if (clash.empty()) return n;
	std::set<std::string> used;
	for (tref v : tau::get(n).select_all(is<node, tau::var_name>))
		used.insert(tau::get(v).get_string());
	std::map<tref, std::vector<size_t>> env;
	return functional_binders_renamed<node>(n, clash, env, used, written);
}

// @p n with the names functional_binders_apart gave (the keys of
// @p written) replaced by the written ones; types, annotations, member
// paths and offsets are kept.
template <NodeType node>
tref written_names_restored(tref n, const std::map<size_t, size_t>& written) {
	using tau = tree<node>;
	if (!n || written.empty()) return n;
	subtree_map<node, tref> back;
	for (tref v : tau::get(n).select_all(is<node, tau::var_name>))
		if (auto it = written.find(tau::get(v).get_string_id());
				it != written.end())
			back.emplace(v, tau::build_var_name(it->second));
	return back.empty() ? n : rewriter::replace<node>(n, back);
}

// One round. The resolver owns lexical bindings. A term with calls,
// casts or arithmetic has positions with constraints of their own.
template <NodeType node>
struct inference_walk {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	using scope_error = typename type_scoped_resolver<node>::scope_error;

	type_scoped_resolver<node>& resolver;
	std::map<rr_sig, size_t>& functions;
	term_typing_state<node>& state;
	const type_inference_options& options;
	std::optional<std::variant<inference_error, parse_error,
		incomplete_type_error, scope_error, width_error>> error{};

	bool bare_ones = false, has_functions = false, has_operators = false;
	bool has_positions = false, has_captures = false, spec = false;
	bool has_references = false;
	// A declaration is a position: the same reference can be a call in the
	// body or in a later statement.
	tref declaring = nullptr;
	// Application arguments have the type of the surrounding term.
	std::unordered_set<tref> application_args{};
	// A class can reach a parameter through an enclosing binder whose
	// last equation comes after the inner scope has closed.
	bool open_parameters = false;
	std::optional<typename type_scoped_resolver<node>::scope> parameter_scope{};
	std::vector<typename type_scoped_resolver<node>::element> waiting_global{};

	void remember_parameters(tref rel) {
		if (tref h = unwrap_to_ref<node>(tau::get(rel).first()))
			merge_definition_parameters(state.params, get_rr_sig<node>(h),
				off_head_params<node>(h));
	}

	// A term use determines the kind of an alias chain in either
	// direction. Only a declaration or a typed call supplies a type. It is
	// recorded before the walk, so the kind of a name does not depend on
	// whether its definition or its first use comes first.
	void inspect(tref n) {
		spec = tau::get(n).is(tau::spec);
		auto term_use = [&](tref x) {
			const auto& t = tau::get(x);
			has_positions = has_positions || needs_term_position<node>(t);
			has_captures |= t.is(tau::capture);
			if (t.is(tau::bf_t) && !t.get_ba_type() && !t.has_child()) bare_ones = true;
			if (t.is(tau::ref) || t.is(tau::application)) {
				has_references = true;
				has_functions = has_functions || second_order::is_application<node>(x);
				has_operators = has_operators || second_order::is_operator_call<node>(x);
			}
			return t.is(tau::bf_ref);
		};
		for (tref use : tau::get(n).select_all(term_use))
			if (tref ref = unwrap_to_ref<node>(use)) {
				const auto sig = get_rr_sig<node>(ref);
				// A unary constant in a rule read for storage can
				// still be a map between algebras. Keep its argument
				// independent until the caller supplies the declaration.
				if (options.declaration && sig.arg_arity == 2
					&& second_order::is_adjacent_call(dict(sig.name)))
					state.computed.insert(sig);
				// A deferred map between algebras carries its own
				// declaration in h(argument, 0:domain, 0:range).
				if (sig.arg_arity == 3 && second_order::is_constant_operator<node>(ref)) {
					auto types = off_head_params<node>(ref);
					types[0] = types[1];
					functions[sig] = types[2];
					merge_definition_parameters(state.params, sig, std::move(types));
				} else functions.try_emplace(sig, untyped_type_id<node>());
			}

		const auto rels = tau::get(n).select_all(is<node, tau::rec_relation>);
		std::set<rr_sig> heads;
		std::map<rr_sig, std::vector<rr_sig>> links;
		for (tref rel : rels) {
			const auto& t = tau::get(rel);
			tref head = unwrap_to_ref<node>(t.first());
			if (!head) continue;
			const auto h = get_rr_sig<node>(head);
			heads.insert(h);
			if (is_functional_relation<node>(rel, functions)) {
				auto& type = functions[h];
				if (!type) type = get_effective_ba_type<node>(t.first());
			}
			if (tref body = unwrap_to_ref<node>(t[1].get())) {
				const auto b = get_rr_sig<node>(body);
				links[h].push_back(b);
				links[b].push_back(h);
			}
		}
		// An unindexed use in a term also identifies the indexed
		// family as functions, unless it has a definition of its own.
		for (const auto& h : heads) {
			const rr_sig call{ h.name, 0, h.arg_arity };
			if (!heads.contains(call)) links[call].push_back(h);
		}
		std::vector<rr_sig> todo;
		for (const auto& [s, _] : links)
			if (functions.contains(s)) todo.push_back(s);
		while (!todo.empty()) {
			poll_limits();
			auto it = links.find(todo.back());
			todo.pop_back();
			if (it == links.end()) continue;
			for (const auto& s : it->second)
				if (functions.try_emplace(s,
					untyped_type_id<node>()).second) todo.push_back(s);
		}
		state.set_heads(std::move(heads));
		// Record positions once the aliases too have their kind. A
		// later function can take a type different from its result.
		for (tref rel : rels) {
			if (!is_functional_relation<node>(rel, functions)) {
				if (state.wrapping) remember_parameters(rel);
				continue;
			}
			const auto sig = get_rr_sig<node>(tau::get(rel).first());
			if (!sig.offset_arity && (!state.wrapping || declared_function_type(functions, sig)))
				remember_parameters(rel);
		}
		state.mark_results(rels, functions);
	}

	bool operand_scope(tref x, size_t nt) const {
		return nt == tau::ref_arg ? !application_args.contains(x) : inference_atom<node>(nt);
	}

	bool needs_positions(tref x) const {
		return has_positions && needs_term_types<node>(x);
	}

	bool captures_term(tref x) const {
		if (!has_captures) return false;
		trefs todo{x};
		while (!todo.empty()) {
			poll_limits();
			const auto& t = tau::get(todo.back());
			todo.pop_back();
			// In i1[$k] the capture is an index.
			if (t.is(tau::offset) || t.is(tau::offsets)) continue;
			if (t.is(tau::capture)) return true;
			for (tref c : t.children()) todo.push_back(c);
		}
		return false;
	}

	term_typer<node> make_typer() {
		term_typer<node> ty(resolver, functions, state);
		if (options.use_defaults)
			ty.default_type = options.default_type.value_or(default_type_id<node>());
		return ty;
	}

	// A call can type a parameter, and its enclosing formula can type a
	// stream. A quantifier inside the body supplies neither of these.
	bool input_of_definition(tref key) {
		const auto scope = resolver.scope_of(key);
		return scope == parameter_scope.value_or(resolver.scoped.scopes.back())
			|| (parameter_scope && scope == resolver.scoped.global && is_io_var<node>(key));
	}

	// Unresolved terms wait until no later atom can settle them.
	void unresolved(term_typer<node>& ty, tref where) {
		if (state.round != state.finish) {
			state.ask(state.round < state.counts
				&& (ty.guessed || ty.numbers_wait || !ty.shifts.empty())
				? state.counts : state.finish);
			return;
		}
		// A missing width in a closed body is already an error.
		if (parameter_scope && std::ranges::any_of(ty.var_keys,
			[&](const auto& v) { return !ty.resolved(v.second)
				&& input_of_definition(v.first); })) return;
		// The first reading of a command has just the session heads.
		// A call can still get its width from the body when they are joined.
		if (!options.use_defaults && ty.waits_for_call(true)) return;
		const bool required = options.use_defaults || ty.missing_width;
		if (!state.wrapping) {
			if (required) error = width_error{ty.undetermined(where)};
		} else if (const size_t type = ty.top_type(); type_needs_param<node>(type))
			error = incomplete_type_error{where, type};
		else if (required) error = inference_error{ty.culprit_or(where),
			ty.casts.empty() ? untyped_type_id<node>() : ty.type_of(ty.casts.front()),
			untyped_type_id<node>()};
	}

	// Only a comparison or a predicate call can pass conditions up to
	// a formula. Use the source occurrence, since typed trees can coincide.
	tref solve(term_typer<node>& ty, tref where, size_t required,
			tref args = nullptr, bool infer = true) {
		const auto& t = tau::get(where);
		const bool atom = inference_atom<node>(t.get_type());
		ty.standalone = !atom && !args && !ty.function_body;
		auto [typed, ok] = atom ? ty.type_atom(where)
			: ty.type_term(args ? t.first() : where, required, infer);
		if (ty.err) {
			std::visit([&](const auto& e) { error = e; }, *ty.err);
			return nullptr;
		}
		if (!ok) { unresolved(ty, where); return nullptr; }
		// A function's casts stay in its body until the call.
		if (!args && (ty.wrapping || ty.function_body)) return typed;
		if (tref guards_for = atom ? where : args) {
			if (ty.guards_out.empty()) return typed;
			auto& gs = state.guards[tau::trim_right_sibling(guards_for)];
			for (tref g : ty.guards_out)
				gs.push_back(condition_of_comparison<node>(g));
		} else
			take_error(error, standalone_term_error<node>(where, ty.guards_out,
				ty.partial_cast));
		return typed;
	}

	// Rebuild the list in order. Identical arguments share a tree, but
	// their types and replacements belong to their parameter positions.
	tref type_arguments(tref args, const std::vector<size_t>* params) {
		trefs ch = tau::get(args).get_children();
		for (size_t i = 0; i < ch.size(); ++i) {
			const auto& arg = tau::get(ch[i]);
			if (!arg.is(tau::ref_arg) || arg.children_size() != 1) continue;
			// A parameter alone supplies context for a literal. A variable
			// can still get its type from its binder or the formula.
			const size_t expected = params && i < params->size() ? (*params)[i] : 0;
			const bool infer = !state.wrapping
				? !arg[0].find_top(is<node, tau::variable>)
				: parameter_types_argument<node>(expected, ch[i]);
			// In a specification read without defaults a declared tau
			// parameter still needs a tau argument for rule matching.
			// Give just this term its default in the last round, after
			// its variables have had a chance to get their own types.
			const bool declared_tau = !options.use_defaults && expected
				&& state.round == state.finish && spec
				&& expected == tau_type_id<node>();
			if (!infer && !declared_tau && arg[0].child_is(tau::variable)
				&& !has_ba_type<node>(arg[0].first())
				&& !resolver.type_id_of(canonize<node>(arg[0].first())))
					continue;
			auto ty = make_typer();
			if (declared_tau) {
				ty.default_type = expected;
				ty.default_of_parameter = true;
			}
			if (tref value = solve(ty, ch[i], expected, args, infer))
				ch[i] = build_ref_arg<node>(ch[i], value);
			if (error) return args;
		}
		return tau::get(tau::ref_args, ch);
	}

	// What the calls gave the definition with the head @p head.
	auto taken_by(tref head) {
		const auto sig = get_rr_sig<node>(head);
		const auto it = state.owners.find(sig);
		const auto within = it == state.owners.end() ? std::nullopt : it->second;
		return state.calls(within) | std::views::filter(
			[sig, within](const type_from_call& t) { return t.belongs_to(sig, within); });
	}

	// Passes to @p give each parameter of the head @p head that a call gave a type.
	void types_of_calls(tref head, const auto& give) {
		const auto args = (tt(head) | tau::ref_args || tau::ref_arg).values();
		for (const auto& taken : taken_by(head)) {
			if (!taken.place) continue;
			const auto& a = tau::get(args[taken.place - 1]);
			if (a.has_child() && a[0].child_is(tau::variable))
				give(canonize<node>(a[0].first()), taken.type);
		}
	}

	// Gives a parameter that neither the text nor a call types the one type of the
	// function: that of the other parameters or, when none has one, that of the result.
	// This stands at the end of the definition, so a function that calls it reads its
	// own names with that type before it takes one itself.
	void take_one_type(tref head) {
		trefs open;
		size_t type = untyped_type_id<node>();
		for (tref v : binder_variables<node>(head)) {
			const tref name = canonize<node>(v);
			const size_t own = resolver.type_id_of(name);
			if (own == untyped_type_id<node>()) { open.push_back(name); continue; }
			auto both = unify<node>(type, own);
			if (!both.has_value()) return;
			type = both.value();
		}
		if (open.empty()) return;
		const auto due = state.waits_for_result(get_rr_sig<node>(head).name)
			? state.rest : state.common;
		if (state.round < due) return state.ask(due);
		// What a later guess gives goes round before a parameter takes it.
		if (state.round == state.counts) return;
		if (is_untyped<node>(type))
			type = declared_function_type(functions, get_rr_sig<node>(head));
		if (!type || is_untyped<node>(type)) return;
		for (tref name : open)
			if (take_error(error, resolver.assign(name, type))) return;
	}

	// A result on entry replaces the subtree. Otherwise a single
	// common type suffices and the walk closes its scope on the way out.
	// Calls and width constraints need positions as well and are solved here.
	// A pattern can contain a capture in place of a term and binds only the
	// names around it.
	tref type_unit(tref x, tref relation = nullptr) {
		const auto& t = tau::get(x);
		const bool call = t.is(tau::ref);
		const bool positions = !call && !t.is(tau::ref_arg) && needs_positions(x);
		if (call || (positions && !captures_term(x))) {
			auto ty = make_typer();
			size_t required = 0;
			tref head = nullptr;
			bool apart = false;
			if (relation) {
				// A body made of literals also has the type of the head.
				head = unwrap_to_ref<node>(tau::get(relation).first());
				DBG(assert(head);)
				if (head) required = resolver.type_id_of(canonize<node>(head));
				ty.function_body = true;
				if (head) ty.function = get_rr_sig<node>(head).name;
				// Do not solve a written result for an input that a use
				// may still type. The same wait applies to a bare number
				// that would give the result a width (guess_numbers).
				const bool waiting = head && !state.wrapping
					&& (options.declaration || state.round != state.finish)
					&& state.computed.contains(get_rr_sig<node>(head))
					&& std::ranges::any_of(tau::get(ty.as_term(x)).get_free_vars(), [&](tref v) {
						const tref key = canonize<node>(v);
						return input_of_definition(key)
							&& !complete_type<node>(resolver.type_id_of(key)); });
				apart = waiting
					&& complete_type<node>(required) && !std::ranges::any_of(taken_by(head),
						[](const type_from_call& t) { return !t.place && t.call; });
				if (apart) required = 0;
				ty.parameters_wait = apart || (options.declaration && waiting)
					|| (state.round != state.finish
					&& !state.before.handed.empty() && std::ranges::any_of(
						state.reached(state.before.follows, ty.function),
						[&](size_t f) { return state.waits_for_result(f); }));
				ty.open_result = head && !required
					&& options.open->contains(get_rr_sig<node>(head));
			}
			tref typed = solve(ty, x, required);
			if (apart) {
				// A result already fixed by the body still checks the head.
				if (!error && !ty.waits() && complete_type<node>(ty.top_type()))
					take_error(error, resolver.assign(canonize<node>(head), ty.top_type()));
				return x;
			}
			if (typed || error) return typed ? typed : x;
			// The result can be known before the parameters, as over a cast.
			const size_t result = ty.waits() ? 0 : ty.top_type();
			if (relation && complete_type<node>(result))
				if (const auto sig = get_rr_sig<node>(tau::get(relation).first());
					state.computed.contains(sig))
						functions.insert_or_assign(sig, result);
			return x;
		}
		if (positions && !state.wrapping && needs_term_types<node>(x, true))
			error = width_error{ "under overflow off a capture cannot be a term "
				"of an atom that does arithmetic: `" + off_str<node>(x) + "`. "
				"Name the value instead, or use `overflow on` for this "
				"definition" };
		auto typeables = get_scope_typeables<node>(x);
		if (take_error(error, typeables)) return nullptr;
		auto& map = std::get<typeables_type_id_map<node>>(typeables);
		// Only the variables retain the bindings of the enclosing scope.
		auto variables = map.extract(tau::variable);
		open<node>(resolver, map);
		if (variables) {
			for (const auto& [v, type] : variables.mapped())
				if (take_error(error, resolver.assign(v, type))) return nullptr;
			map.insert(std::move(variables));
		}
		if (take_error(error, constrain_signatures(resolver,
				functions, state.heads, map[tau::ref]))) return nullptr;
		auto merged = merge<node>(resolver, map);
		if (take_error(error, merged)) return nullptr;
		const size_t type = std::get<size_t>(merged);
		if (!t.is(tau::bf) && state.round == state.finish && type_needs_param<node>(type))
			error = incomplete_type_error{x, type};
		return nullptr;
	}

	// A pattern has no formula for a divisor condition. Keep the same
	// restriction on division in functions and on arithmetic in indexed
	// families, whose result must keep its type from round to round.
	bool exact_definition(tref n, bool function) {
		const auto& t = tau::get(n);
		const bool indexed = function && get_rr_sig<node>(t.first()).offset_arity;
		const auto& part = function ? t : t[0];
		const tref bad = part.find_top([indexed](tref x) {
			const auto& op = tau::get(x);
			if (op.get_ba_type()) return false;
			if (!indexed) return op.is(tau::bf_div) || op.is(tau::bf_mod);
			return can_wrap(arithmetic_of<tau>(op.get_type()));
		});
		if (!bad) return true;
		if (function) error = width_error{ std::string("under overflow off a function ")
			+ (indexed ? "cannot do arithmetic in a recurrence: `"
				: "cannot divide or take a remainder: `")
			+ off_str<node>(bad) + "` in the definition of `"
			+ off_str<node>(t[0].get()) + "`. Write a "
			"predicate, or the expression in place" };
		else error = width_error{ "under overflow off a definition head "
			"may not divide: `" + off_str<node>(bad) + "` in `"
			+ off_str<node>(t[0].get()) + "`. A pattern has no "
			"formula to say that the divisor is not 0" };
		return false;
	}

	void open_binder(tref n) {
		const auto& t = tau::get(n);
		const bool definition = t.is(tau::rec_relation);
		const tref binder = t.first();
		const size_t type = definition ? get_effective_ba_type<node>(
			has_ba_type<node>(binder) ? binder : t.second()) : 0;
		auto vars = get_typeable_type_ids_by_type<node>(binder);
		if (take_error(error, vars)) return;
		auto& names = std::get<typeables_type_id_map<node>>(vars);
		if (!definition) {
			// The range of an operator can come from the surrounding formula.
			if (second_order::names_value<node>(binder))
				take_error(error, insert<node>(resolver, names));
			else {
				open<node>(resolver, names);
				LOG_DEBUG << "Quantifier scope opened for: " << LOG_FM(binder);
			}
			return;
		}
		const bool function = is_functional_relation<node>(n, functions);
		if (!state.wrapping && !exact_definition(n, function)) return;
		if (function) {
			const auto sig = get_rr_sig<node>(binder);
			// A term with a width rule is solved by type_unit, as in a
			// comparison. Only the result is constrained by a head type.
			// A stored definition keeps its signature in either mode.
			if (state.computed.contains(sig)) {
				// What the head and the body write holds first, then what the
				// calls give (and then take_one_type).
				auto& params = names[tau::variable];
				auto open_yet = [&params] {
					return std::ranges::any_of(params, [](const auto& p) { return !p.second; });
				};
				auto take = [&params](tref name, size_t own) {
					auto it = params.find(name);
					if (it != params.end() && !it->second) it->second = own;
				};
				if (open_yet()) {
					const trefs body_names = t[1].get_free_vars();
					for (tref v : body_names)
						if (const size_t own = get_effective_ba_type<node>(v);
							complete_type<node>(own)) take(canonize<node>(v), own);
				}
				if (open_yet()) types_of_calls(unwrap_to_ref<node>(binder), take);
				const tref head = canonize<node>(unwrap_to_ref<node>(binder));
				names[tau::ref].emplace(head, type);
				open<node>(resolver, names);
				take_error(error, constrain_signatures(resolver, functions,
					state.heads, names[tau::ref]));
				return;
			}
			take_error(error, open_function_scope<node>(resolver, n, names,
				type, functions, state.heads));
			return;
		}
		open<node>(resolver, names);
		if (tref head = unwrap_to_ref<node>(binder)) {
			const auto sig = get_rr_sig<node>(head);
			open_parameters = !options.use_defaults && !names.empty()
				&& options.open->contains(sig);
			types_of_calls(head, [&](tref name, size_t own) {
				take_error(error, resolver.assign(name, own)); });
		}
		LOG_DEBUG << "Predicate definition, scope opened for its "
			"head variables: " << LOG_FM(t[0].get());
	}

	tref enter(tref n, tref parent) {
		// The sibling link distinguishes the head even in f(x) := f(x).
		const bool relation = parent && tau::get(parent).is(tau::rec_relation);
		if (relation) declaring = n == tau::get(parent).first()
			? unwrap_to_ref<node>(n) : nullptr;
		const auto& t = tau::get(n);
		const size_t nt = t.get_type();
		switch (nt) {
		case tau::input_def: case tau::output_def: {
			auto var = canonize<node>(tau::get(tau::variable,
				tau::get(tau::io_var, t.first())));
			for (tref c : t.children()) if (tau::get(c).is(tau::typed)) {
				// Keep the stream sibling out of the type registry.
				auto type = get_ba_type_id<node>(tau::trim_right_sibling(c));
				if (type_needs_param<node>(type)) error = incomplete_type_error{n, type};
				else take_error(error, resolver.assign(var, type));
				break;
			}
			return n;
		}
		case tau::rec_relation: case tau::wff_all: case tau::wff_ex:
			open_binder(n);
			if (options.declaration && nt == tau::rec_relation)
				parameter_scope = resolver.scoped.scopes.back();
			return nullptr;
		case tau::bf:
			if (!is_top_level_bf<node>(parent) || application_args.contains(parent)
				|| (relation && declaring)) return n;
			return type_unit(n, relation ? parent : nullptr);
		case tau::ref:
			if (has_functions && second_order::is_application<node>(n)) {
				if (tref args = tt(n) | tau::ref_args | tt::ref)
					for (tref a : tau::get(args).children()) application_args.insert(a);
				return nullptr;
			}
			if (relation && is_functional_relation<node>(parent, functions))
				return n == declaring || captures_term(n) ? n : type_unit(n, parent);
			if (n != declaring && parent && (is_cli_cmd<node>(parent)
					|| is<node, tau::wff_ref>(parent))
				&& is_functional_ref<node>(n, functions, [this](const rr_sig& sig) {
					return state.heads.contains(sig) || state.params.contains(sig); }))
				return type_unit(n);
			return nullptr;
		case tau::ref_args: {
			if (!parent || !tau::get(parent).is(tau::ref) || parent == declaring
				|| second_order::is_application<node>(parent) || captures_term(n)) return nullptr;
			auto params = find_definition_parameters(state.params, get_rr_sig<node>(parent));
			if (state.wrapping && !params && !needs_positions(n)) return nullptr;
			return type_arguments(n, params);
		}
		default: return operand_scope(n, nt) ? type_unit(n) : nullptr;
		}
	}

	// Consume conditions by source occurrence before an identical
	// subtree can appear under a different binder.
	trefs take_guards(tref child) {
		if (state.wrapping || state.guards.empty()) return {};
		auto entry = state.guards.extract(tau::trim_right_sibling(child));
		return entry ? std::move(entry.mapped()) : trefs{};
	}

	static tref guarded(tref formula, const trefs& guards) {
		for (tref g : guards) formula = tau::build_wff_and(formula, g);
		return formula;
	}

	// Conditions accompany their term up to the first formula.
	tref place_guards(tref n, tref cur) {
		if (state.wrapping || state.guards.empty()) return cur;
		trefs gs;
		for (tref c : tau::get(n).children()) {
			auto held = take_guards(c);
			gs.insert(gs.end(), held.begin(), held.end());
		}
		if (gs.empty()) return cur;
		if (tau::get(cur).is(tau::wff)) return guarded(cur, gs);
		auto& pending = state.guards[tau::trim_right_sibling(n)];
		pending.insert(pending.end(), gs.begin(), gs.end());
		return cur;
	}

	tref finish_definition(tref n, tref cur) {
		// A class reaching a parameter can still take its type from a call.
		// The root can be global even then (a stream or a term binder).
		if (!waiting_global.empty()) {
			subtree_set<node> shared;
			for (tref key : resolver.scoped.innermost_members()) {
				auto root = resolver.scoped.root(resolver.insert(key));
				if (root.first == resolver.scoped.global) shared.insert(root.second);
			}
			for (const auto& bound : waiting_global) {
				const auto root = resolver.scoped.root(bound);
				auto& type = resolver.type_ids.at(root);
				if (type || shared.contains(root.second)) continue;
				auto d = resolver.defaults.find(root);
				type = d == resolver.defaults.end() ? default_type_id<node>()
					: d->second;
			}
			waiting_global.clear();
		}
		// A bare predicate body becomes a formula only in update_predicate_rr.
		auto guards = take_guards(tau::get(n).second());
		const bool function = is_functional_relation<node>(cur, functions);
		if (tref head = unwrap_to_ref<node>(tau::get(cur).first());
			!options.declaration && function && head
			&& state.computed.contains(get_rr_sig<node>(head)))
		{
			take_one_type(head);
			if (error) return cur;
		}
		auto updated = function
			? update_functional_rr<node>(resolver, cur, functions, options)
			: update_predicate_rr<node>(resolver, cur, options);
		resolver.binder_scopes.clear();
		parameter_scope.reset();
		open_parameters = false;
		if (take_error(error, updated)) return cur;
		tref u = std::get<tref>(updated);
		if (!u) {
			error = parse_error{ .element = n, .type_id = 0,
				.message = "the definition could not be typed" };
			return cur;
		}
		remember_parameters(u);
		const auto& t = tau::get(u);
		if (!guards.empty() && t[1].is(tau::wff))
			u = tau::get(tau::rec_relation, { t.first(), guarded(t.second(), guards) });
		LOG_DEBUG << "Definition typed: " << LOG_FM(u);
		return u;
	}

	void retype(tref n, tref& cur,
			const std::variant<tref, inference_error, parse_error>& result) {
		if (!take_error(error, result) && std::get<tref>(result) != n)
			cur = std::get<tref>(result);
	}

	void finish_quantifier(tref n, tref& cur) {
		const auto& scopes = resolver.scoped.scopes;
		// A merge keeps the outermost scope as root. While a parameter is open
		// such a class may yet meet it, and a call gives it the type.
		auto reaches_out = [&](const auto& root) {
			return open_parameters && root.first != scopes.back(); };
		// Conditional types precede the ordinary default.
		if (!resolver.defaults.empty())
			for (tref v : resolver.scoped.innermost_members()) {
				auto root = resolver.scoped.root(resolver.insert(v));
				auto d = resolver.defaults.find(root);
				if (d != resolver.defaults.end() && !reaches_out(root)
					&& !resolver.type_id_of(v)
					&& take_error(error, resolver.assign(v, d->second))) return;
			}
		// Write the default on bound occurrences only in the last round.
		const bool settle = !options.use_defaults && state.round == state.finish;
		const tref scope = cur;
		auto variables = [&] {
			retype(n, cur, update<node>(resolver, cur, { .variables = true }, options));
		};
		// Keep the path to a waiting binder intact until the definition
		// updates its variables.
		bool wait = open_parameters && resolver.binder_scopes.contains(scopes.back());
		if (!settle && !wait) variables();
		if (error) return;

		// The algebra of a function determines which functions there are.
		// It cannot come from an element's default.
		trefs open;
		auto collect = [&](const trefs& names) {
			for (tref f : names)
				if (resolver.type_id_of(canonize<node>(f)) == untyped_type_id<node>())
					open.push_back(f);
		};
		if (has_functions) collect(second_order::free_functions<node>(tau::get(scope).second()));
		if (has_operators) collect(second_order::free_operators<node>(tau::get(scope).second()));
		auto unknown = [&](tref f) { return parse_error{
			.element = f, .type_id = 0,
			.message = second_order::is_operator_variable<node>(f)
				? second_order::unknown_operator_algebra<node>(f)
				: second_order::unknown_algebra<node>(f, scope) }; };
		// Under overflow off both algebras of an operator must be on the binder,
		// even if the body determines them too.
		const tref binder = tau::get(n).first();
		const tref v = canonize<node>(binder);
		if ((!state.wrapping && has_operators && second_order::is_operator_variable<node>(v)
				&& !has_ba_type<node>(binder))
			|| std::ranges::any_of(open, [v](tref f) {
				return tau::subtree_equals(canonize<node>(f), v); }))
		{
			error = unknown(v);
			return;
		}
		if (options.use_defaults) return;
		auto beside_call = [&](const auto& root) {
			return std::ranges::any_of(state.beside_calls, [&](const auto& name) {
				return resolver.scoped.root(name) == root; });
		};
		// Without an open parameter a closed binder fixes the type of a
		// free variable it equals (README, Type inference).
		for (tref key : resolver.scoped.innermost_members()) {
			if (resolver.type_id_of(key) != untyped_type_id<node>()) continue;
			const auto root = resolver.scoped.root(resolver.insert(key));
			if (reaches_out(root)) {
				if (root.first == resolver.scoped.global) waiting_global.push_back(root);
				wait = true;
				continue;
			}
			// A later definition can still type a class of this scope alone,
			// and what a waiting binder holds is written in every round.
			// The definition of a function can type what stands in its call.
			if (!settle && (open_parameters || beside_call(root))) continue;
			if (take_error(error, resolver.assign(key, default_type_id<node>()))) return;
		}
		for (tref f : open)
			if (resolver.type_id_of(canonize<node>(f)) != untyped_type_id<node>()) {
				error = unknown(f);
				return;
			}
		if (wait)
			resolver.binder_scopes[scopes[scopes.size() - 2]].emplace(
				tau::trim_right_sibling(cur), scopes.back());
		else if (settle) variables();
	}

	tref leave(tref n, tref parent, tref cur) {
		const size_t nt = tau::get(n).get_type();
		bool close = false;
		switch (nt) {
		case tau::rec_relation:
			cur = finish_definition(n, cur);
			close = true;
			break;
		case tau::wff_all: case tau::wff_ex:
			if (second_order::names_value<node>(tau::get(cur).first())) break;
			finish_quantifier(n, cur);
			close = true;
			break;
		case tau::ref:
			// A bare predicate needs one formula wrapper. Its variables
			// and those of its fallback belong to the enclosing scope.
			if (n != declaring && parent) {
				if (is_cli_cmd<node>(parent) || is<node, tau::fp_fallback>(parent)) {
					cur = tau::get(tau::wff, tau::get(tau::wff_ref, cur));
					break;
				}
				if (is<node, tau::wff_ref>(parent)) break;
			}
			retype(n, cur, update<node>(resolver, cur, { .variables = true }, options));
			break;
		default: {
			const bool term = nt == tau::bf;
			if (!term && !operand_scope(n, nt)) break;
			// Only a standalone term needs all its variables now.
			retype(n, cur, update<node>(resolver, cur,
				{ .variables = term, .constants = true, .calls = !term },
				term ? resolver.all_types() : resolver.current_types(), options));
			close = true;
			break;
		}
		}
		if (close && !error && resolver.close()) error = scope_error{n};
		if (!parent && !error) {
			// A definition on its own can leave a stream for a later part.
			auto outermost = options;
			if (nt == tau::rec_relation) outermost.use_defaults = false;
			retype(n, cur, update<node>(resolver, cur, { .variables = true }, outermost));
		}
		return error ? cur : place_guards(n, cur);
	}

	// Under overflow off a round types an atom only with the types known when
	// the walk reaches it. With the known width last in a chain a=b+0,
	// b=c+0, ..., that takes one round per atom, each a walk of the whole
	// tree. So retry only the atoms that learned a type. The ordinary walk
	// still builds the tree and reports errors in source order; an ill-typed
	// line may report an earlier atom than without this pass.
	void prelearn(tref n) {
		// Only atoms of the outermost scope can teach one another here.
		trefs atoms;
		trefs todo{ n };
		while (!todo.empty()) {
			poll_limits();
			tref x = todo.back();
			todo.pop_back();
			const auto& xt = tau::get(x);
			switch (xt.get_type()) {
			case tau::wff_all: case tau::wff_ex: case tau::rec_relation:
			case tau::ref: case tau::bf: case tau::ref_arg:
			case tau::input_def: case tau::output_def:
				continue;
			default: break;
			}
			if (inference_atom<node>(xt.get_type())) {
				if (needs_positions(x) && !captures_term(x))
					atoms.push_back(x);
				continue;
			}
			const size_t start = todo.size();
			for (tref c : xt.children()) todo.push_back(c);
			std::reverse(todo.begin() + static_cast<std::ptrdiff_t>(start), todo.end());
		}
		if (atoms.size() < 2) return;
		// the atoms using each variable
		subtree_map<node, std::vector<size_t>> users;
		for (size_t i = 0; i < atoms.size(); ++i)
			for (tref v : tau::get(atoms[i]).select_all(
					is<node, tau::variable>))
			{
				auto& us = users[canonize<node>(v)];
				if (us.empty() || us.back() != i) us.push_back(i);
			}
		// What the typers note as failed attempts is the walk's to note.
		auto noted = take_pending_report();
		std::vector<size_t> queue(atoms.size());
		for (size_t i = 0; i < queue.size(); ++i) queue[i] = i;
		enum status : char { waiting, queued, done };
		std::vector<status> work(atoms.size(), queued);
		// A name normally gains at most a family and a width.
		const size_t cap = 8 * atoms.size() + 64;
		state.log_learned = true;
		state.learned_keys.clear();
		for (size_t h = 0; h < queue.size(); ++h) {
			poll_limits();
			const size_t i = queue[h];
			auto ty = make_typer();
			auto typed = ty.type_atom(atoms[i]);
			work[i] = !ty.err && typed.second ? done : waiting;
			for (tref k : state.learned_keys)
				if (auto it = users.find(k); it != users.end())
					for (size_t j : it->second) {
						if (j == i || work[j] != waiting || queue.size() >= cap) continue;
						work[j] = queued;
						queue.push_back(j);
					}
			state.learned_keys.clear();
		}
		state.log_learned = false;
		(void) take_pending_report();
		note_pending_report(std::move(noted));
	}

	// What the type of a formula hangs on besides its text, where no name is
	// called and no condition is carried up: the innermost scope and what
	// the resolver has learned.
	struct surroundings {
		size_t scope, change, defaults;
		bool operator==(const surroundings&) const = default;
	};
	surroundings here() const {
		return { resolver.scoped.scopes.back(), resolver.scoped.last_change(),
			resolver.defaults.size() };
	}

	tref run(tref n, const auto& report_error) {
		inspect(n);
		if (has_positions && !state.wrapping && state.round == state.retry) prelearn(n);

		// A formula whose visit taught nothing is typed alike when it is met
		// again in the same surroundings (null: it stays as it is). Without
		// this a formula with shared parts is walked by every path.
		const bool once = state.wrapping && !has_references;
		struct typed_formula { surroundings at; tref typed; };
		subtree_unordered_map<node, typed_formula> settled;
		std::vector<surroundings> entered;
		// Equal subtrees can have different bindings. Pass only a child's
		// result to its parent, never the child's own replacements.
		std::vector<subtree_map<node, tref>> child_maps(1);
		auto on_enter = [&](tref x, tref parent) {
			poll_limits();
			DBG(assert(x != nullptr);)
			if (error) return false;
			const bool formula = once && tau::get(x).is(tau::wff);
			if (formula) {
				entered.push_back(here());
				if (auto it = settled.find(x); it != settled.end()
					&& it->second.at == entered.back())
				{
					if (it->second.typed)
						child_maps.back().insert_or_assign(x, it->second.typed);
					entered.pop_back();
					return false;
				}
			}
			const tref typed = enter(x, parent);
			if (error) {
				if (auto e = std::get_if<inference_error>(&*error))
					explain_point_conflict<node>(*e, x);
				report_error(*error);
				return false;
			}
			if (typed) {
				if (typed != x || tau::get(x).is(tau::ref_args))
					child_maps.back().insert_or_assign(x, typed);
				return false;
			}
			child_maps.emplace_back();
			return true;
		};
		auto on_leave = [&](tref x, tref parent) {
			if (!error) {
				const tref rebuilt = rebuild_children<node>(x, child_maps.back());
				tref typed = leave(x, parent, rebuilt);
				const bool changed = typed != x || rebuilt != x;
				if (error) report_error(*error);
				else if (changed)
					child_maps[child_maps.size() - 2].insert_or_assign(x, typed);
				if (!error && once && tau::get(x).is(tau::wff)) {
					if (entered.back() == here()) settled.insert_or_assign(x,
						typed_formula{ entered.back(), changed ? typed : nullptr });
					entered.pop_back();
				}
			}
			child_maps.pop_back();
		};
		auto enter_block = [&](tref x, tref parent) {
			if (!on_enter(x, parent)) return false;
			const auto& block = tau::get(x);
			if (state.ready.empty() || !(block.is(tau::definitions)
				|| block.is(tau::spec_multiline))) return true;
			const trefs parts = block.get_children();
			const auto order = state.reading_order(parts);
			if (std::ranges::is_sorted(order)) return true;
			// Keep the parent's replacement map and the original sibling
			// links. Only the order in which the scopes open changes.
			auto down = [&](tref c, tref p) { return on_enter(c, p ? p : x); };
			auto up = [&](tref c, tref p) { on_leave(c, p ? p : x); };
			for (size_t i : order) {
				pre_order<node>(parts[i]).visit(down, idni::all, up);
				if (error) break;
			}
			on_leave(x, parent);
			return false;
		};
		pre_order<node>(n).visit(enter_block, idni::all, on_leave);
		if (error) return nullptr;
		DBG(assert(child_maps.size() == 1);)
		const auto& roots = child_maps.front();
		const auto replacement = roots.find(n);
		return replacement == roots.end() ? n : replacement->second;
	}
};

// Worker of infer_ba_types over a caller-owned @p resolver, so the resolver
// state can be inspected after the inference. @p available_function_symbols
// maps <symbol id, offset arity, argument arity> to the type of a known
// function definition and is extended with the definitions found in @p n.
// Returns the same pair as the public overload.
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types(tref n,
	std::map<rr_sig, size_t>& available_function_symbols,
	type_scoped_resolver<node>& resolver,
	const type_inference_options& user_options)
{
	using tau = tree<node>;

	LOG_TRACE << "infer_ba_types/n: " << LOG_FM(n);
	LOG_DEBUG << "Inferring the BA types of: " << LOG_FM(n);

	// off for the call, and restored however it ends: an error, or a limit
	// of the command thrown through it
	use_hooks_guard<node> hooks_off(false);

	type_inference_options options = user_options;

	// The variable of a fall or fex whose name clashes is typed under a
	// name of its own; the result and the messages carry the written names.
	std::map<size_t, size_t> written;
	n = second_order::value_names_apart<node>(n);
	n = functional_binders_apart<node>(n, written);
	n = typed_tops_as_constants<node>(n);
	auto restored = [&written](tref r) {
		return written_names_restored<node>(r, written);
	};
	// Reports the inference error @p e with the written names.
	auto report = [&](auto e) {
		// a width error of `overflow off` names no element
		std::visit([&](auto& x) {
			if constexpr (requires { x.element; })
				x.element = restored(x.element);
			if constexpr (requires { x.other; })
				x.other = restored(x.other);
		}, e);
		inference_error_message<node>(e, options.diagnostics);
	};

	DBG(assert(options.term_state);)
	auto& state = *static_cast<term_typing_state<node>*>(options.term_state);
	if (state.round != state.finish) options.use_defaults = false;
	inference_walk<node> walk{resolver, available_function_symbols, state, options};
	tref new_n = walk.run(n, report);
	if (walk.error) return { nullptr, {} };
	// Streams that equal each other have one type.
	std::map<typename type_scoped_resolver<node>::element, size_t> classes;
	for (tref k : resolver.scoped.innermost_members()) if (is_io_var<node>(k)) {
		const size_t name = get_var_name_sid<node>(k), other = classes.try_emplace(
			resolver.scoped.root(resolver.insert(k)), name).first->second;
		state.now.follows.emplace(name, other), state.now.follows.emplace(other, name);
	}

	LOG_DEBUG << "Scopes typed, retyping the operators and references of: "
		<< LOG_VAL(new_n);

	if (!new_n) return { nullptr, {} };
	auto refuse = [&](const std::string& msg, tref element = nullptr)
			-> std::pair<tref, subtree_map<node, size_t>> {
		if (!element) emit_inference_error(options.diagnostics, msg);
		else if (options.diagnostics) options.diagnostics->error(code::type_error, msg,
			{{label::value, truncate_for_message(TAU_TO_STR(element))}});
		else LOG_ERROR << msg << ", in " << tau::get(element) << ".\n";
		return { nullptr, {} };
	};
	// Scopes have settled the leaves. Check the operators and calls even
	// below an already typed parent, whose arguments may have been replaced.
	auto updated = update<node>(resolver, new_n, { .calls = true, .operators = true }, options);
	if (auto e = std::get_if<inference_error>(&updated); e && is_untyped<node>(e->expected)) {
		tref element = restored(e->element);
		if (!state.wrapping && is_untyped<node>(e->found))
			return refuse("the width of `" + off_str<node>(element)
				+ "` is not determined: write the types of its operands (overflow off)");
		auto name = ba_types<node>::name(e->found);
		if (!name.has_value() && options.diagnostics)
			options.diagnostics->append(name.report());
		const std::string type = std::move(name).value_or("INVALID");
		if (const auto it = state.by_default.find(e->element);
			it != state.by_default.end())
			return refuse(default_type_message<node>(
				off_str<node>(restored(it->second)), type));
		return refuse(no_arithmetic_message<node>(type), element);
	}
	if (take_error(walk.error, updated)) {
		report(walk.error.value());
		return { nullptr, {} };
	}
	new_n = restored(std::get<tref>(updated));

	// Check point types before hooks can simplify a Boolean operation away.
	if (auto bad = point_type_misuse<node>(new_n)) {
		const size_t type = find_ba_type<node>(bad->first);
		return refuse(point_type_misuse_message(ba_types<node>::name(type).value_or("INVALID"),
			bad->second, pack_type_is_equality_only<node>(type)), bad->first);
	}
	if (tref bad = tau::get(new_n).find_top(top_needs_literal<node>))
		return refuse(pack_bare_one_refusal<node>(tau::get(bad).get_ba_type()));
	if (options.diagnostics && walk.bare_ones) for (const auto& note : bare_one_notes<node>(new_n))
		if (std::ranges::none_of(options.diagnostics->nodes(),
			[&](const auto& said) {
				return options.diagnostics->str(said.key) == note; }))
					options.diagnostics->warning(note);
	new_n = constants_as_symbols<node>(new_n);

	auto n_global_scope = resolver.current_types();
	// the renamed variables are bound: none belongs to the global scope
	std::erase_if(n_global_scope, [&written](const auto& entry) {
		return written.contains(head_name_sid<node>(entry.first));
	});

	LOG_DEBUG << "BA types inferred: " << LOG_VAL(new_n);
	LOG_TRACE << "infer_ba_types/new_n: " << LOG_VAL(new_n);

	return std::pair<tref, subtree_map<node, size_t>>{ new_n, std::move(n_global_scope) };
}


} // namespace idni::tau_lang

#endif // __IDNI__TAU__BA_TYPES_INFERENCE_TMPL_H__
