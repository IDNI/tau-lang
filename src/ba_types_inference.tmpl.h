// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BA_TYPES_INFERENCE_TMPL_H__
#define __IDNI__TAU__BA_TYPES_INFERENCE_TMPL_H__

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <utility>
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
template <NodeType node> tref fuse_constants(tref fm);
template <NodeType node> bool reads_ltl_guard_stream(tref n);
template <NodeType node> bool is_semantic_operator(tref n);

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

// True for the node kinds that can carry a BA type and take part in
// inference: variables, BA constants, bf_t/bf_f and references.
template<NodeType node>
bool is_typeable(tref t) {
	using tau = tree<node>;

	return is<node, tau::variable>(t)
		|| is<node, tau::ba_constant>(t)
		|| is<node, tau::bf_t>(t)
		|| is<node, tau::bf_f>(t)
		|| is<node, tau::ref>(t);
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

// Logs, at debug level, that @p var received the default type inside the
// environment @p env; @p bv selects the "Default bv width" wording. The
// type name is omitted for io variables and ba_constants.
template <NodeType node>
void default_typing_message(tref var, tref env, const bool bv = false) {
	using tau = tree<node>;

	const size_t type = tau::get(var).get_ba_type();
	if (bv) LOG_DEBUG << "Default bv width given to " << LOG_FM(var)
		<< ": " << LOG_BA_TYPE(type) << ", in " << LOG_FM(env);
	else LOG_DEBUG << "Default type given to " << LOG_FM(var)
		<< ": " << LOG_BA_TYPE(type) << ", in " << LOG_FM(env);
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

// Only variables bind in a definition head or a quantifier.
template <NodeType node>
std::variant<typeables_type_id_map<node>, inference_error> get_typeable_type_ids_by_type(
		tref binder) {
	using tau = tree<node>;
	return collect_typeables<node>(tau::get(binder).select_all_until(
		is<node, tau::variable>, is<node, tau::offset>));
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
	pre_order<node>(n).visit(visit);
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

// Returns the type to assign to @p n: if @p n is already typed, the
// unification of its effective type with the scope's entry (nullopt on
// conflict); otherwise the scope's entry itself, or the default type
// when that entry is still untyped and defaults are enabled.
// Precondition: @p types contains @p canonized.
template<NodeType node>
result<size_t> get_inferred_type(tref n,	tref canonized,
		const subtree_map<node, size_t>& types,
		const type_inference_options& options) {
	const size_t known = types.at(canonized);
	if (has_ba_type<node>(n))
		return unify<node>(get_effective_ba_type<node>(n), known);
	return result<size_t>{}.with_value(options.use_defaults && known == untyped_type_id<node>()
		? options.default_type.value_or(default_type_id<node>()) : known);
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
// the final type (get_inferred_type), which is the untyped id when the
// entry is still untyped and defaults are off. parse_error for an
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
	if (!types.contains(canonized)) return std::optional<size_t>{};
	if (has_ba_type<node>(n)) {
		size_t own_type = get_effective_ba_type<node>(n);
		if (!pack_owns_ba_type<node>(own_type))
			return parse_error{ .element = canonized,
				.type_id = own_type, .unknown_type = true };
	}
	auto type = get_inferred_type<node>(n, canonized, types, options);
	if (!type.has_value())
		return inference_error{n, types.at(canonized),
			tau::get(n).get_ba_type(), std::move(type).report()};
	if (auto assigned = resolver.assign(canonized, type.value());
			std::holds_alternative<inference_error>(assigned))
		return std::get<inference_error>(assigned);
	return std::optional<size_t>{type.value()};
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
	std::string name = ba_types<node>::name_or_invalid(type);
	if (name.starts_with(':')) name.erase(0, 1);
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
// is the modes, as the first parts of a specification say them.
inline std::string settings_in_force() {
	return std::string(pretty_printer_charvar ? "c" : "w")
		+ "overflow " + (arith_overflow_off ? "off" : "on")
		+ ". rounding " + rounding_mode_name(rounding_mode) + ". ";
}

template <NodeType node>
text_to_read unread_constant_text(tref c) {
	using tau = tree<node>;
	const auto& t = tau::get(c);
	const std::string text = t.first_tree().get_string();
	const std::string now = settings_in_force();
	const std::string written = t.children_size() > 1 && t[1].is(tau::source)
		? t[1].get_string() : now;
	const std::string modes = written.substr(1);
	return { modes == now.substr(1) ? text : modes + text, written[0] == 'c' };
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
bool shown_as_its_text(tref c) {
	if (!ltl_finite_reading()) return false;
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
tref without_texts_of_constants(tref fm) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (tref c : tau::get(fm).select_all(is<node, tau::ba_constant>))
		if (const auto& t = tau::get(c); t.data() != 0 && t.has_child()
			&& is_tau_type<node>(t.get_ba_type())
			&& !shown_as_its_text<node>(c))
				values.emplace(c, tau::get(t.value));
	if (values.empty()) return fm;
	use_hooks_guard<node> hooks_off(false);
	return rewriter::replace<node>(fm, values);
}

// The constant @p c as one of the type @p type: its text parsed as one while
// nothing has read it (data() == 0); a parse_error when it is none.
template <NodeType node>
std::variant<tref, parse_error> read_constant_as(tref c, size_t type) {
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
		// Guard a finite comparison before it can fold, but keep the
		// quotation's source beside the guarded pool value for printing.
		if (is_tau_type<node>(type) && shown_as_its_text<node>(parsed.value()))
			return tree<node>::get(tree<node>::get(parsed.value()).value,
				t.first());
		return parsed.value();
	}
	if (t.get_ba_type() == type && !t.has_child())
		return tree<node>::trim_right_sibling(c);
	return update_tref<node>(c, type);
}

// Retypes a ba_constant from the scope snapshot (resolve_scope_type,
// whose errors it returns) and, if the constant is still unevaluated
// (data() == 0), parses its source text under the inferred type: a
// parse_error when it does not parse. @p n comes back unchanged, never
// nullptr, when the snapshot has no entry for it or the entry is still
// untyped: the caller stores the returned tref verbatim, and a null child
// in the rebuilt tree is dereferenced by any later traversal.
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
	auto read = read_constant_as<node>(n, type.value());
	auto typed = std::get_if<tref>(&read);
	if (!typed) return std::get<parse_error>(std::move(read));
	using tau = tree<node>;
	return options.as_typed && tau::get(n).data() == 0
			&& is_tau_type<node>(type.value())
		? tau::get(tau::get(*typed).value, tau::get(tau::source,
			unread_constant_text<node>(n).text)) : *typed;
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

// Rewraps a rec_relation classified as functional: retypes its
// constants, bf_t/bf_f and variables via update(), strips head/body
// annotations and any parser-given wff_ref wrapper (see below), wraps
// ref-shaped sides in the relation's typed bf > bf_ref, records the
// head signature with that type in @p function_symbols, and rebuilds
// the rec_relation. Returns a parse_error when the body turns out to be a
// formula (a wff cannot define a function). A relation whose type is
// still untyped is wrapped untyped and its signature is not recorded. The type is
// resolved through any alias first, and a typed relation records its callee.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_functional_rr(
		type_scoped_resolver<node>& resolver, tref n, auto& function_symbols,
		const type_inference_options& options) {
	using tau = tree<node>;

	// First we update the ba_constant, the variables, bf_t/bf_f and the
	// calls in the rr and close the body scope
	auto updated = update<node>(resolver, n, { tau::ba_constant, tau::bf_t, tau::bf_f, tau::variable, tau::ref }, options);
	if (!std::holds_alternative<tref>(updated)) return updated;
	// A later round can change both the kind and the type of a call.
	// Take off its old wrappers before giving it the inferred ones.
	auto bare = [](tref side) {
		side = untype<node>(side);
		if (tref ref = unwrap_to_ref<node>(side)) return ref;
		return side;
	};
	const auto& rel = tau::get(std::get<tref>(updated));
	tref head = bare(rel.first()), body = bare(rel.second());
	// If the body is a formula and not a term, reject with a proper error:
	// a null tref returned here used to flow into the caller's transformed
	// map unchecked and crash the parent rebuild (update_default) on a null
	// child. The head's type is what classified this relation as functional,
	// so say exactly that.
	if (tau::get(body).is(tau::wff))
		return parse_error{ .element = body, .type_id = 0,
			.message = "a formula cannot define a function: the head of `"
				+ truncate_for_message(TAU_TO_STR(head)) + "` carries a "
				"type, so its body must be a term; remove the head type "
				"to define a predicate" };
	size_t type = find_ba_type<node>(std::get<tref>(updated));
	// The type written at a call without arguments, `b():sbf := c()`, is on
	// no node of the relation yet: it stands in the annotation of the head,
	// or in that of the body.
	if (is_untyped<node>(type))
		for (size_t i : { size_t{ 0 }, size_t{ 1 } })
			if (tref r = unwrap_to_ref<node>(rel.child(i)); r)
				if (const size_t written = get_effective_ba_type<node>(r);
					written && !is_untyped<node>(written)
					&& !type_needs_param<node>(written))
				{
					type = written;
					break;
				}
	const auto sig = get_rr_sig<node>(head);
	if (is_untyped<node>(type)) type = declared_function_type(function_symbols, sig);
	else function_symbols.insert_or_assign(sig, type);
	auto wrap = [type](tref side) {
		return is<node, tau::ref>(side) ? tau::get_typed(tau::bf,
			tau::get_typed(tau::bf_ref, side, type), type) : side;
	};
	return tau::get(tau::rec_relation, { wrap(head), wrap(body) });
}

// Rewraps a rec_relation classified as a predicate: retypes its
// variables via update(), then wraps ref-shaped head and body in an
// untyped wff > wff_ref and rebuilds the rec_relation.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_predicate_rr(
		type_scoped_resolver<node>& resolver, tref n, const type_inference_options& options) {
	using tau = tree<node>;

	// First we update the variables in the rr head and body and close
	// the rr scope
	auto updated = update<node>(resolver, n, { tau::variable }, options);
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

template <NodeType node>
const std::vector<size_t>* find_definition_parameters(
	const definition_parameter_types& known, tref ref)
{
	auto it = find_called(known, get_rr_sig<node>(ref));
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
	return type && !is_untyped<node>(type) && !is_tau_type<node>(type)
		&& !type_needs_param<node>(type) && is_untyped_constant_argument<node>(arg);
}

// Generic bottom-up rebuild step: replaces each child of @p n with its
// recorded replacement from @p changes, records the rebuilt node under
// @p n when anything changed, and returns @p n's current replacement
// (or @p n itself).
template<NodeType node>
tref update_default(tref n, subtree_map<node, tref>& changes) {
	using tau = tree<node>;

	trefs ch;
	for (tref c : tau::get(n).children()) {
		if (auto it = changes.find(c); it != changes.end()) {
			DBG(assert(it->second != nullptr);)
			ch.push_back(it->second);
		}
		else ch.push_back(c);
	}

	if (auto rebuilt = tau::get(tau::get(n).value, ch); rebuilt != n)
		return changes.insert_or_assign(n, rebuilt).first->second;
	auto it = changes.find(n);
	return it == changes.end() ? n : it->second;
};

// The retyping pass infer_ba_types runs when a scope's type information
// is complete (from on_leave, just before the scope closes). Post-order
// walk of @p r that rewrites the tree bottom up against a snapshot of
// resolver.current_types() taken once at entry:
// - leaves whose node kind is listed in @p types_to_update (variable,
//   ba_constant, bf_t/bf_f) are retyped from the snapshot, and every
//   assignment is echoed back into @p resolver so the still-open scopes
//   stay in sync with the rewritten tree;
// - bf operators always absorb their children's replacements and, when
//   selected (their own kind, or tau::typeable_symbol as a wildcard, is
//   listed), take the common type of their operands once ready. The
//   arithmetic operators keep the working type term_typer gave them;
// - bf_ref wrappers check the arguments and fallback against the result;
// - every other node just absorbs child replacements (update_default);
//   kinds without a case of their own are ignored even if listed.
// Leaves already typed by a previous infer_ba_types run are skipped.
// A quantifier or definition in @p r that binds a name of the snapshot is walked
// on its own, with a snapshot without that name: its occurrences of the
// name belong to its own scope, which retyped them when it closed or left
// them for the defaults. Walked with the rest, they would take the
// snapshot's type, as leaves or, the subtree being shared, through the
// replacement of an outer occurrence. The quantifier over the name of an
// operator's value has no scope of its own and is walked with the rest.
// A separate type_environment stack tracks the nearest enclosing atomic
// formula / rec_relation / ref only to keep the "default typing" log
// message small. Returns the rewritten root (or @p r unchanged), or the
// first inference_error / parse_error met.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update(
		type_scoped_resolver<node>& resolver, tref r,
		const std::set<size_t>& to_be_updated,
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

	// The snapshot without the names @p q binds, when it binds one.
	auto without_bound_names = [&](tref q)
		-> std::optional<subtree_map<node, size_t>>
	{
		const auto& t = tau::get(q);
		if (q == r || types.empty()) return std::nullopt;
		const bool definition = t.is(tau::rec_relation);
		if (!definition && !t.is(tau::wff_all) && !t.is(tau::wff_ex))
			return std::nullopt;
		// the name of an operator's value lives in the scope around its
		// quantifier (see on_enter): nothing else types it
		if (!definition && second_order::names_value<node>(t.first()))
			return std::nullopt;
		// Match the variables that opened the scope, even when the
		// head or the binder has yet to receive its default type.
		std::optional<subtree_map<node, size_t>> inner;
		for (tref v : t[0].select_all_until(is<node, tau::variable>,
				is<node, tau::offset>)) {
			tref key = canonize<node>(v);
			if (!types.contains(key)) continue;
			if (!inner) inner = types;
			inner->erase(key);
		}
		return inner;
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
	auto open = [](tref x) {
		const size_t type = tau::get(x).get_ba_type();
		return !type || is_untyped<node>(type) || type_needs_param<node>(type);
	};

	// Conversions are explicit in a typed tree. A substitution can break the
	// agreement of operands even below a typed operator or call. The type
	// @p operands share, with the @p type of their value where it is known,
	// or 0 while one of them is open.
	auto common_type = [&](const auto& operands, size_t type) -> size_t {
		tref source = nullptr;
		for (tref c : operands) {
			if (open(c)) return 0;
			const auto& child = tau::get(c);
			if (child.is(tau::bf_cast) && open(child.first())) return 0;
			const size_t own = child.get_ba_type();
			if (!type) { type = own; source = c; }
			else if (own != type && take_error(error,
					unify_operand<node>(type, own, c, source))) return 0;
		}
		return type;
	};

	auto f = [&](tref n) -> bool {
		if (context(n)) type_environment.pop_back();
		if (error) return false;
		const size_t nt = tau::get(n).get_type();
		switch (nt) {
			case tau::variable: case tau::ba_constant:
			case tau::bf_t: case tau::bf_f: {
				if (!to_be_updated.contains(nt) || is_processed<node>(n)) break;
				// Only a written constant has text to read in its type.
				record(n, nt == tau::ba_constant
					? update_ba_constant<node>(resolver, n, types, options)
					: update_tref<node>(resolver, n, types, options), true);
				break;
			}
			case tau::bf_ref: {
				auto nn = update_default<node>(n, changes);
				if (!to_be_updated.contains(nt)
					&& !to_be_updated.contains(tau::ref)) break;
				// Only immediate operands count. Below a cast or an
				// arithmetic operator the working type may differ.
				using tt = tau::traverser;
				tref ref = tau::get(nn).first();
				size_t type = tau::get(nn).get_ba_type();
				if (!type) type = get_effective_ba_type<node>(ref);
				if (!type)
					if (auto it = types.find(canonize<node>(ref)); it != types.end())
						type = it->second;
				trefs operands = (tt(ref) | tau::ref_args
					|| tau::ref_arg || tau::bf).values();
				if (tref fallback = tt(ref) | tau::fp_fallback
					| tau::bf | tt::ref; fallback)
						operands.push_back(fallback);
				type = common_type(operands, type);
				if (!type || (type == tau::get(nn).get_ba_type()
					&& !has_ba_type<node>(ref))) break;
				if (auto updated = tau::get_typed(tau::bf_ref,
						untype<node>(ref), type); updated != n)
					changes.insert_or_assign(n, updated);
				break;
			}
			default: {
				auto nn = update_default<node>(n, changes);
				const auto kind = term_operator_nt<node>(nt);
				if (nt != tau::bf && kind == term_operation::none
					&& !inference_atom<node>(nt)) break;
				if (!to_be_updated.contains(tau::typeable_symbol)
					&& !to_be_updated.contains(nt)) break;
				const auto& op = tau::get(nn);
				// A lowered float operation carries the type of its bits.
				if (nt == tau::bf_float_op
					&& float_core::call::unpack(op.value.data).is_typed()) break;

				// Only term_typer knows the working width of arithmetic.
				// An operator waiting for a later atom or a capture stays
				// open even if its children have since acquired types.
				const bool arith = kind == term_operation::arithmetic;
				if (arith && !op.get_ba_type()) {
					if (options.use_defaults && arith_overflow_off)
						error = inference_error{n, untyped_type_id<node>(),
							untyped_type_id<node>()};
					break;
				}
				// A functional quantifier returns the join or meet of its
				// body. Its binder alone says nothing about the body.
				const size_t type = kind == term_operation::quantifier
					? common_type(trefs{ op.child(op.children_size() - 1) }, 0)
					: common_type(op.children(), arith ? op.get_ba_type() : 0);
				if (!type) break;
				if ((arith || kind == term_operation::numeric)
					&& !pack_type_has_arith_ops<node>(type)) {
					if (options.use_defaults)
						error = inference_error{n, untyped_type_id<node>(), type};
					break;
				}
				if (op.get_ba_type() != type) {
					auto ch = op.get_children();
					changes.insert_or_assign(n, tau::get_raw(op.value.ba_retype(type),
						ch.data(), ch.size()));
				}
				break;
			}
		}

		return !error;
	};

	auto enter = [&](tref n) {
		if (error) return false;
		if (auto inner = without_bound_names(n)) {
			record(n, update<node>(resolver, n, to_be_updated, *inner, options), false);
			return false;
		}
		if (context(n)) type_environment.push_back(n);
		return true;
	};
	post_order<node>(r).search(f, enter);
	if (error) return std::move(*error);
	auto root = changes.find(r);
	return root == changes.end() ? r : root->second;
}

// update() against the snapshot of @p resolver's current scope.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update(
		type_scoped_resolver<node>& resolver, tref r,
		std::initializer_list<size_t> types_to_update,
		const type_inference_options& options) {
	return update<node>(resolver, r,
		std::set<size_t>(types_to_update.begin(), types_to_update.end()),
		resolver.current_types(), options);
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
	std::string s = tree<node>::get(type).to_str();
	if (s.starts_with(":")) s.erase(0, 1);
	return s == family + "[" + std::to_string(n) + "]" ? s : std::string();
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
		if (diagnostics) diagnostics->append(nm.report());
		else LOG_ERROR << nm.report();
		return "INVALID";
	};
	auto element_of = [](tref element) {
		const std::string part = second_order::operator_part<node>(element);
		return part.empty() ? type_error_text<node>(element) : part;
	};
	// The annotation of @p element names the type @p type_name, which is none.
	auto unknown_type_message = [](const std::string& element,
		std::string type_name)
	{
		if (type_name.starts_with(":")) type_name.erase(0, 1);
		// `progs` named the braces around a term of type tau, which are
		// no longer part of the language: say what to write instead
		const std::string removed_hint = type_name == "progs"
			? ". " + std::string(tau_term_in_braces_hint) : std::string();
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
		if (typed_text_now) if (const std::string note
			= quantifier_colon_note(scan_live_text(std::string(
				typed_text_now->text)).text, typed_text_now->text.size(),
				[&type_name](std::string_view n) {
					return n != type_name; }); !note.empty())
						return none + "; " + note;
		// an unknown name is most often a type of the user's own that
		// is declared after its use, or in the same command
		return none
			+ ", and no type declaration names it: declare it "
			"first, in a command of its own (type " + type_name
			+ " = ...)" + removed_hint;
	};
	auto emit = [&](code c, const std::string& msg) {
		if (diagnostics) diagnostics->error(c, msg);
		else LOG_ERROR << msg << "\n";
	};

	if (auto we = std::get_if<width_error>(&error)) {
		emit(code::type_error, we->message);
	} else if (auto parsed = std::get_if<parse_error>(&error)) {
		const auto& parse_err = *parsed;
		if (!parse_err.message.empty()) return emit(code::type_error, parse_err.message);
		// The element is still untyped here, which its printed suffix says
		// and the written type does not.
		std::string element = TAU_TO_STR(parse_err.element);
		if (const std::string_view sfx = ":untyped"; element.size() > sfx.size()
			&& element.ends_with(sfx))
			element.resize(element.size() - sfx.size());
		auto nm = ba_types<node>::name(parse_err.type_id);
		if (!nm.has_value() && diagnostics) diagnostics->append(nm.report());
		std::string type_name = nm.has_value() ? nm.value() : std::string();
		if (!type_name.empty() && type_name.front() == ':')
			type_name.erase(0, 1);
		// what a constant of the type is, and, where digits met the type of
		// specifications, which no digits are a constant of, how a type is
		// written
		std::string form;
		if (!parse_err.unknown_type && !type_name.empty())
			if (auto tree = ba_types<node>::type_tree(parse_err.type_id);
				tree.has_value())
		{
			form = pack_constant_form<node>(tree.value());
			if (!form.empty()) form = ", which is " + form;
			if (is_tau_type<node>(parse_err.type_id)
				&& element.find_first_not_of("{} 0123456789")
					== std::string::npos)
			{
				// `{ 300 }`: the digits alone
				std::string digits;
				for (char c : element) if (std::isdigit(
					static_cast<unsigned char>(c))) digits += c;
				form += "; a constant of another type is written with "
					"its type, as in " + element + ":"
					+ bv_type_for(digits);
			}
		}
		const std::string msg = parse_err.unknown_type
			? unknown_type_message(element, type_name)
			: type_name.empty()
			? "Unable to parse " + element + ": its type is not one of "
				+ std::string(node::ba::types_joined())
			: "Unable to parse " + element + " as a constant of type "
				+ type_name + form;
		// A semantic operator as the operand of a formula operator in a
		// constant, as in `{ a && -(b) }`: the grammar takes `-`, `&&&`
		// and `|||` only at the top of a specification or of a constant's
		// body, never below another operator, and the parser gives up at
		// it.
		// Scanned by hand: a regex would recurse once per blank.
		// (said once, at the tau constant: a set around it fails with it)
		const auto holds_nested_semantic = [](const std::string& e) {
			if (e.find("&&&") != std::string::npos
				|| e.find("|||") != std::string::npos) return true;
			auto blank = [](char c) {
				return std::isspace(static_cast<unsigned char>(c)); };
			for (size_t i = e.find('-'); i != std::string::npos;
				i = e.find('-', i + 1))
			{
				size_t a = i;
				while (a > 0 && blank(e[a - 1])) --a;
				if (a < 2) continue;
				const std::string before = e.substr(a - 2, 2);
				if (before != "&&" && before != "||" && before != "^^"
					&& before != "->" && before != "<-") continue;
				size_t z = i + 1;
				while (z < e.size() && blank(e[z])) ++z;
				if (z < e.size() && !std::isdigit(
					static_cast<unsigned char>(e[z]))) return true;
			}
			return false;
		};
		const bool nested_semantic = type_name == "tau"
			&& holds_nested_semantic(element);
		if (diagnostics) {
			diagnostics->error(code::parse_error, msg);
			if (parse_err.detail) diagnostics->append(*parse_err.detail);
			if (nested_semantic) diagnostics->error(code::parse_error,
				"the semantic operators -, &&& and ||| are allowed only "
				"at the top level of a specification or of a constant's "
				"body, not under another operator");
		} else {
			LOG_ERROR << msg << "\n";
			if (parse_err.detail && parse_err.detail->has_error())
				LOG_ERROR << *parse_err.detail;
		}
	} else if (auto scope = std::get_if<scope_error>(&error)) {
		emit(code::type_error, "Improper closed scope in " + element_of(scope->element) + ".");
	} else if (std::holds_alternative<incomplete_type_error>(error)) {
		auto incomplete_err = std::get<incomplete_type_error>(error);
		// a parameter the family does not take reads as none: say which
		auto type_tree = ba_types<node>::type_tree(incomplete_err.type_id);
		if (!type_tree.has_value() && diagnostics)
			diagnostics->append(type_tree.report());
		const bool has_param = type_tree.has_value() && type_tree.value()
			&& tau::get(type_tree.value()).find_top(is<node, tau::subtype>);
		const std::string family = type_name_of(incomplete_err.type_id);
		const std::string sized = sized_type_name<node>(
			family.substr(family.starts_with(":")) + "8");
		emit(code::type_error, "Incomplete type " + family
			+ " in " + element_of(incomplete_err.element)
			+ (has_param ? ". The parameter is not one the type takes."
				: ". The type needs a parameter"
					+ (sized.empty() ? "." : ", as in " + sized + ".")));
	} else {
		DBG(assert(std::holds_alternative<inference_error>(error));)
		auto inference_err = std::get<inference_error>(error);
		// Time belongs to an offset or a constraint. Even two occurrences
		// of nat cannot unify as values of a Boolean algebra.
		if (inference_err.expected == nat_type_id<node>()
			|| inference_err.found == nat_type_id<node>())
			return emit(code::type_error, time_as_argument);
		const std::string expected = type_name_of(inference_err.expected);
		const std::string found = type_name_of(inference_err.found);
		// a name that is no type agrees with nothing: that is the error,
		// and not the type it met
		auto unknown = [](size_t type) {
			return type && !is_untyped<node>(type)
				&& !pack_owns_ba_type<node>(type); };
		if (unknown(inference_err.found)) return emit(code::type_error,
			unknown_type_message(element_of(inference_err.element), found));
		if (inference_err.other && unknown(inference_err.expected))
			return emit(code::type_error, unknown_type_message(
				element_of(inference_err.other), expected));
		// An operator's domain or range names the position of the
		// offending term. An ordinary source is another term.
		const std::string part = inference_err.other
			? second_order::operator_part<node>(inference_err.other) : "";
		const std::string source = inference_err.other && part.empty()
			? " (" + element_of(inference_err.other) + " has "
				+ expected + ")"
			: std::string();
		emit(code::type_error, "Incompatible type information in "
			+ element_of(inference_err.element)
			+ (part.empty() ? "" : " as " + part)
			+ ", expected " + expected + ", found " + found + source
			// without another element one name has two types, and no cast
			// helps
			+ (inference_err.other ? mixed_readings_hint<node>(
				inference_err.expected, inference_err.found)
				: std::string()));
		if (diagnostics) diagnostics->append(std::move(inference_err.detail));
		else if (inference_err.detail.has_error())
			LOG_ERROR << inference_err.detail;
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
	while (!todo.empty()) {
		poll_limits();
		tref x = todo.back();
		todo.pop_back();
		const auto& t = tau::get(x);
		if (t.is(tau::offset)) continue;
		// Exact min and max compute a width from their operands. Only
		// the result shares the type of the function.
		if (arith_overflow_off && (t.is(tau::bf_min) || t.is(tau::bf_max)))
			continue;
		if (is_typeable<node>(x) || t.is(tau::bf_cast)) found.push_back(x);
		for (size_t i = t.children_size(); i > 0; --i)
			if (!separate_operand<tau>(t.get_type(), i - 1))
				todo.push_back(t.child(i - 1));
	}
	return collect_typeables<node>(found);
}

// A function has one type across its cases, arguments and result. The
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
	// We gather all the data about the body typeables. A cast is one of them
	// by the type it gives; what it stands over is typed on its own, as in
	// every other scope.
	auto rec_type_ids = get_scope_typeables<node>(n);
	if (auto e = std::get_if<inference_error>(&rec_type_ids)) return *e;
	auto& rec_type_ids_map = std::get<typeables_type_id_map<node>>(rec_type_ids);
	// We create a new scope with all the inferable typeables
	// taking into account that they should have the same type.
	if (auto opened = open_same_type<node>(resolver, rec_type_ids_map,
			std::get<size_t>(unified)); std::holds_alternative<inference_error>(opened))
		return std::get<inference_error>(opened);
	// We merge all the header and the body typeables together.
	auto merged_type = merge<node>(resolver, rec_type_ids_map);
	if (auto e = std::get_if<inference_error>(&merged_type)) return *e;
	return constrain_signatures(resolver, available_function_symbols, heads,
		rec_type_ids_map[tau::ref]);
}

// The message for arithmetic over the type named @p type, which has none.
template <NodeType node>
std::string no_arithmetic_message(const std::string& type) {
	return "The type " + type + " has no arithmetic operations"
		+ number_type_note(node::ba::type_names());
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
		bool zero_divisor, bool partial_cast) {
	using tau = tree<node>;
	bool zero = zero_divisor, open = false;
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
	const bool cast = partial_cast && !zero_divisor;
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
		trefs guards;
		std::vector<size_t> starts;
		auto down = [&](tref x) {
			const auto& a = tau::get(x);
			if (is_partial_cast<node>(x)) {
				tref g = pack_cast_guard<node>(a.first(), a.get_ba_type());
				if (g) guards.push_back(g);
				else missing = true;
			}
			if (is_functional_quantifier<node>(x)) starts.push_back(guards.size());
			return true;
		};
		auto up = [&](tref x) {
			if (!is_functional_quantifier<node>(x)) return;
			const auto& q = tau::get(x);
			for (size_t j = q.children_size() - 1; j > 0; --j)
				for (tref v : q[j - 1].select_all_until(
						is<node, tau::variable>, is<node, tau::offset>))
					for (size_t i = starts.back(); i < guards.size(); ++i)
						guards[i] = condition_under_binder<node>(v, guards[i]);
			starts.pop_back();
		};
		auto visit = [](tref) { return true; };
		pre_order<node>(n).visit(down, visit, up);
		return guards;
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
		if (auto e = standalone_term_error<node>(fm, guards, false, true))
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
			if (ty && (is_untyped<node>(ty) || type_needs_param<node>(ty)))
				ty = 0;
			ps.push_back(ty);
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
template <NodeType node> struct definitions;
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
		return (t.is(tau::variable) && t.child_is(tau::uconst_name))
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
	if (weak) {
		if (e.type != type) uc.stale = true;
		return true;
	}
	if (e.weak) {
		if (e.type != type) uc.stale = true;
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
	auto name = [](size_t t) {
		auto nm = ba_types<node>::name(t);
		return nm.has_value() ? nm.value() : std::string("INVALID");
	};
	const std::string msg = "The constant " + TAU_TO_STR(key)
		+ " has one type at this depth. It is "
		+ name(e.type) + " in "
		+ truncate_for_message(TAU_TO_STR(e.where->get()))
		+ " and " + name(type) + " in "
		+ truncate_for_message(TAU_TO_STR(where));
	if (options.diagnostics)
		options.diagnostics->error(code::type_error, msg);
	else LOG_ERROR << msg << "\n";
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
call_definitions<node> rules_called_around(const uconst_types<node>& uc, tref n) {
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
	return called_definitions<node>(n, earlier);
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

template <NodeType node>
bool is_unread_tau_constant(tref x);

// @p n, typed in the settings in force, with these beside the text of each constant
// that is still to be read (unread_constant_text).
template <NodeType node>
tref with_settings_of_constants(tref n) {
	using tau = tree<node>;
	subtree_map<node, tref> kept;
	for (tref c : tau::get(n).select_all(is_unread_tau_constant<node>))
		if (const auto& t = tau::get(c); t.children_size() == 1)
			kept.emplace(c, tau::get(t.value, trefs{ t.first(),
				tau::get(tau::source, settings_in_force()) }));
	if (kept.empty()) return n;
	use_hooks_guard<node> hooks_off(false);
	return rewriter::replace<node>(n, kept);
}

// A definition has one type for each of its parameters, a function one for all of them
// and its result. What its own text leaves open it takes from its calls in @p typed, and
// one that stands outside the text from those before. Returns whether one took a type, in
// @p functions or @p parameters. Two calls that give it two types are an error that
// names both. A type that one rule of a recurrence gives stands before every call, and is
// that of the other rules, too.
template <NodeType node>
result<bool> types_from_calls(tref typed, std::map<rr_sig, size_t>& functions,
	std::map<rr_sig, std::vector<size_t>>& parameters, term_typing_state<node>& st)
{
	using tau = tree<node>;
	result<bool> r;
	// each with whether its text stands here and leaves a type open
	std::map<rr_sig, bool> heads;
	for (const auto& [head, text] : st.given) heads[head] = st.open.contains(head);
	for (const auto& head : st.heads) heads[head] = st.open.contains(head);
	if (heads.empty()) return r.with_value(false);
	auto known = [](size_t type) {
		return type && !is_untyped<node>(type) && !type_needs_param<node>(type); };
	auto own = [&](const rr_sig& head, size_t place) -> size_t& {
		if (!place) return functions[head];
		auto& types = parameters[head];
		if (types.size() < place) types.resize(place);
		return types[place - 1];
	};
	bool more = false;
	auto take = [&](const type_from_call& t) {
		size_t& type = own(t.definition, t.place);
		if (!known(type)) type = t.type, more = true;
	};
	for (const auto& t : definitions<node>::instance().types_taken)
		if (st.is_given(t)) take(t);
	auto give = [&](const rr_sig& head, size_t place, size_t type, tref call) {
		if (!known(type) || r.has_error()) return;
		const auto given = st.given.find(head);
		const bool inside = given == st.given.end();
		const size_t text = inside ? 0 : given->second;
		auto& taken = inside ? st.from_calls
			: definitions<node>::instance().types_taken;
		auto it = std::ranges::find_if(taken, [&](const type_from_call& t) {
			return t.definition == head && t.place == place && t.text == text; });
		if (it == taken.end()) {
			// A rule that leaves the type open has the one that another rule gives.
			const size_t written = own(head, place);
			if (!heads[head] || (!place && known(written))) return;
			if (known(written)) type = written, call = nullptr;
			taken.push_back({ head, place, type, call ? tau::geth(call) : nullptr,
				text });
			take(taken.back());
			more = true;
			return;
		}
		// a call at another type than the written one: validate_rr_types_in
		if (it->type == type || !it->call) return;
		const std::string name = dict(head.name);
		const bool earlier = !inside && !text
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
	for (tref x : tau::get(typed).select_all(is<node>({ tau::bf_ref, tau::wff_ref }))) {
		const tref call = tau::get(x).first();
		if (second_order::is_application<node>(call)) continue;
		const auto called = find_called(heads, get_rr_sig<node>(call));
		if (called == heads.end()) continue;
		const auto& head = called->first;
		if (tau::get(x).is(tau::bf_ref)) {
			give(head, 0, tau::get(x).get_ba_type(), call);
			continue;
		}
		const auto types = off_head_params<node>(call);
		for (size_t i = 0; i < types.size(); ++i) give(head, i + 1, types[i], call);
	}
	if (r.has_error()) return r;
	return r.with_value(more);
}

// A later atom can type a name and a later definition can type a call.
// Keep both kinds of information between rounds, before using defaults.
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types_region(tref n,
	const subtree_map<node, size_t>& global,
	std::map<rr_sig, size_t>& symbols,
	std::map<rr_sig, std::vector<size_t>>& params,
	const std::map<rr_sig, size_t>& given,
	const type_inference_options& options)
{
	using tau = tree<node>;
	term_typing_state<node> st;
	st.wrapping = !arith_overflow_off;
	st.params = std::move(params);
	st.given = given;
	auto o = options;
	o.term_state = &st;
	// Only streams and firm constants cross a scope reset.
	auto run = [&](tref tree_to_type) {
		type_scoped_resolver<node> resolver;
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
	if (options.open) st.open = *options.open;
	else if (n) st.open = open_definitions<node>(n);
	// types_from_calls, or nothing when two calls disagree
	auto called = [&](tref typed, auto& functions, auto& parameters)
		-> std::optional<bool>
	{
		auto more = types_from_calls<node>(typed, functions, parameters, st);
		if (more.has_value()) return more.value();
		if (options.diagnostics) options.diagnostics->append(std::move(more).report());
		else LOG_ERROR << std::move(more).report();
		return std::nullopt;
	};
	// A function can wait for the type of one that stands behind it.
	auto open_function = [&](const rr_sig& head) {
		const auto it = symbols.find(head);
		return it != symbols.end() && (!it->second || is_untyped<node>(it->second));
	};
	tref cur = n;
	// Rounds without term defaults while they make progress: each one types
	// the terms whose widths, and the definitions whose calls, the previous
	// ones determined. A round that makes progress types at least one more
	// atom, term or definition, so there are at most as many as the tree has
	// of them (and a fixed count would refuse a long enough chain that has a
	// solution).
	const bool rounds = !st.wrapping || !st.open.empty() || (n && (needs_term_types<node>(n)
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
		const auto taken = called(cur, symbols, st.params);
		if (!taken) return failed;
		if (!st.pending && !*taken
			&& !(progress && std::ranges::any_of(st.heads, open_function))) break;
		if (!progress && !*taken) st.round = *st.pending;
		else if (st.round == st.first) st.round = st.retry;
		if (st.round == st.finish) break;
		if (!round) max_rounds += tau::get(n).select_all([](tref x) {
			poll_limits();
			const auto& xt = tau::get(x);
			return xt.is(tau::bf) || is_atomic_fm<node>(x)
				|| xt.is(tau::ref_arg)
				|| xt.is(tau::rec_relation); }).size();
	}
	st.round = st.finish;
	// What the texts and the calls give. The last round gives the default type to the rest.
	std::map<rr_sig, size_t> functions;
	std::map<rr_sig, std::vector<size_t>> parameters;
	std::pair<tref, subtree_map<node, size_t>> r{ cur, {} };
	while (!options.learning) {
		functions = symbols, parameters = st.params;
		st.guards.clear();
		r = run(cur);
		if (!r.first) return r;
		// a call in a constant that only this round has read
		const auto taken = called(cur, functions, parameters);
		if (!taken) return failed;
		if (!*taken) break;
		symbols = functions, st.params = parameters;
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
	if (r.first && !options.learning && !called(r.first, functions, parameters))
		return failed;
	params = std::move(st.params);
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
			if (type == 0 || is_untyped<node>(type)
				|| type_needs_param<node>(type)) continue;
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
	if (options.diagnostics)
		options.diagnostics->append(std::move(lowered).report());
	else LOG_ERROR << std::move(lowered).report();
	return { nullptr, {} };
}

// One pass of infer_ba_types, with the constant types known so far.
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types_pass(tref n,
 		const subtree_map<node, size_t>* global_scope,
		const std::vector<htref>* definition_heads,
		const type_inference_options& options) {
	using tau = tree<node>;

	check_limits();
	// The mode is the caller's again on return: a directive in @p n holds
	// for the rest of @p n only (a REPL session runs its directive
	// commands itself).
	overflow_mode_scope keep_mode(arith_overflow_off);
	rounding_mode_scope keep_rounding(rounding_mode);

	// In order to infer types of function symbols depending on predefined
	// definitions, we keep a map of those present symbol definitions
	// The map sends <symbol_name, offset_arity, argument_arity> to a type
	std::map<rr_sig, size_t> available_function_symbols;
	// and the types of their parameters
	std::map<rr_sig, std::vector<size_t>> params;
	// Those that stand outside the text keep the type a call gives them.
	std::map<rr_sig, size_t> given;
	// Only a tree with a call or a definition needs them, and the map
	// costs the size of the registry.
	if (n && tau::get(n).find_top(is<node, tau::ref>)) {
		// A replacement can get its type solely from its body.
		// Other heads of the same signature still constrain it.
		nearer_heads<node> own;
		// A line that is read holds definitions of its own only. A
		// specification can be joined with those of the session.
		const bool joined = tau::get(n).is(tau::spec);
		auto called = [&](const rr_sig& sig) {
			return options.called && options.called->contains(sig); };
		for (tref rel : tau::get(n).select_all(is<node, tau::rec_relation>)) {
			own.add(tau::get(rel).first());
			const auto sig = get_rr_sig<node>(tau::get(rel).first());
			if (called(sig)) given[sig] = options.called->at(sig);
			else if (!options.called && joined
				&& definitions<node>::instance().is_stated(rel)) given[sig] = 0;
		}
		if (definition_heads) for (htref func_def : *definition_heads) {
			const size_t type_id = tau::get(func_def).get_ba_type();
			if (!unwrap_to_ref<node>(func_def->get())) continue;
			auto sig = get_rr_sig<node>(func_def->get());
			if (own.replaces(func_def->get())) continue;
			given.emplace(sig, called(sig) ? options.called->at(sig) : 0);
			merge_definition_parameters(params, sig,
				off_head_params<node>(func_def->get()));
			// Exclude definitions that are not functions
			if (type_id == 0) continue;
			available_function_symbols.insert_or_assign(sig, type_id);
		}
	}
	subtree_map<node, size_t> global;
	if (!n || !off_has_directive_parts<node>(n))
		return infer_ba_types_region<node>(n, global_scope ? *global_scope : global,
			available_function_symbols, params, given, options);
	if (global_scope) global = *global_scope;

	// A directive among the commands of a line or the parts of a
	// specification: each command or part is typed in the mode in force
	// where it stands, the definitions and stream types of the earlier
	// ones known to the later ones.
	auto failed = std::pair<tref, subtree_map<node, size_t>>{ nullptr, {} };
	auto part = [&](tref c, const type_inference_options& how) -> tref {
		auto r = infer_ba_types_region<node>(c, global,
			available_function_symbols, params, given, how);
		// the operators that read the rounding mode, in the mode in force
		// for this part
		type_inference_options here = how;
		here.in_parts = true;
		if (!how.learning) r = lower_inferred<node>(std::move(r), here);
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
		const overflow_mode_scope overflow_before(arith_overflow_off);
		const rounding_mode_scope rounding_before(rounding_mode);
		auto spec_part = [&](tref d) -> tref {
			if (tau::get(d).is(tau::rounding_directive))
				rounding_mode = rounding_directive_mode<node>(d);
			else if (tau::get(d).is(tau::overflow_directive))
				arith_overflow_off = off_directive_is_off<node>(d);
			else return part(d, how);
			return d;
		};
		trefs out;
		for (tref c : t.children()) {
			if (tau::get(c).is(tau::definitions)) {
				trefs ds;
				for (tref d : tau::get(c).children()) {
					tref typed = spec_part(d);
					if (!typed) return nullptr;
					ds.push_back(typed);
				}
				out.push_back(tau::get(tau::get(c).value, ds));
				continue;
			}
			tref typed = spec_part(c);
			if (!typed) return nullptr;
			out.push_back(typed);
		}
		return tau::get(t.value, out);
	};
	const auto open = options.open ? *options.open : open_definitions<node>(n);
	auto how = options;
	std::optional<typename definitions<node>::text_scope> text;
	// The definitions of a text have one type in all its parts, and so have its streams.
	// So the parts are first asked for these types, without the default ones, until they
	// give no more.
	if (!open.empty()) {
		rewriter::rules own;
		for (tref d : t.select_all(is<node, tau::rec_relation>))
			own.emplace_back(tau::geth(tau::get(d).first()),
				tau::geth(tau::get(d).second()));
		text.emplace(own);
		for (const auto& head : open)
			given.emplace(head, definitions<node>::instance().texts.size());
		how.open = &open;
		how.learning = true;
		for (bool more = true; more;) {
			const auto before = std::tuple(available_function_symbols, params, global);
			if (!walk(how)) return failed;
			more = before != std::tie(available_function_symbols, params, global);
		}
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
	return found || tau::get(c).find_top([](tref x) {
			const auto& t = tau::get(x);
			if (!t.is_ba_constant() || t.data() || !t.has_child()
				|| !t.first_tree().is_string()) return false;
			const size_t type = get_effective_ba_type<node>(x);
			return !type || is_untyped<node>(type) || is_tau_type<node>(type);
		});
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
		const tref def = tau::get(typed).find_top(is<node, tau::def_rr_cmd>);
		if (!def) return true;
		if (definition_heads != &heads) {
			if (definition_heads) for (const auto& h : *definition_heads) put(h);
			definition_heads = &heads;
		}
		const auto& rr = tau::get(def).first_tree();
		put(tau::geth(rr.first()));
		uc.line_rules.emplace_back(tau::geth(rr.first()), tau::geth(rr.second()));
		return true;
	};
	if (!type_commands<node>(n, modes, out, [] { return true; }, type_one))
		return { nullptr, {} };
	return { tau::get(tau::get(n).value, out), std::move(scope) };
}

// Whether @p x is a constant of type tau, or of no type yet, still to be
// read from its source.
template <NodeType node>
bool is_unread_tau_constant(tref x) {
	using tau = tree<node>;
	const auto& t = tau::get(x);
	if (!t.is(tau::ba_constant) || t.data() != 0 || !t.has_child()
		|| !t.first_tree().is(tau::source)) return false;
	const size_t ty = get_effective_ba_type<node>(x);
	return !ty || is_untyped<node>(ty) || is_tau_type<node>(ty);
}

// Whether @p n holds a constant of type tau, or of no type yet, still to be
// read from its source.
template <NodeType node>
bool holds_unread_tau_constant(tref n) {
	return n && tree<node>::get(n).find_top(is_unread_tau_constant<node>);
}

// The bodies @p texts, of constants of type tau, and those of the
// constants of type tau in @p n, in the definitions @p in_values that only
// constants call, and in them, at any depth, each parsed as a
// specification of its own and not typed. A constant of no type yet counts
// when its body names a stream, calls a definition or holds a constant, at any depth,
// other than a number in a body that names no uninterpreted constant. A definition a body
// gives is its own: one whose name @p n, another body or the session
// (@p definition_heads) defines too is renamed apart, in the bodies inside this one as
// well, and prints with its written name. A body that does not
// parse is left out: its reading says why.
template <NodeType node>
std::vector<std::pair<tref, size_t>> tau_constant_bodies(tref n,
	std::vector<std::string> texts,
	const std::vector<htref>* definition_heads, tref in_values = nullptr)
{
	using tau = tree<node>;
	// A text at its depth, and the number of the nearest body around it that states
	// definitions, counted from 1: 0 where none does.
	struct source { text_to_read text; size_t depth, around;
		auto operator<=>(const source&) const = default; };
	std::vector<source> sources;
	for (auto& text : texts) sources.push_back(
		{ { std::move(text), pretty_printer_charvar }, 1, 0 });
	// whether a source is of type tau, or else of no type yet
	std::vector<bool> tau_typed(sources.size(), true);
	auto collect = [&](tref t, size_t depth, size_t around) {
		for (tref c : tau::get(t).select_all(is_unread_tau_constant<node>))
		{
			sources.push_back({ unread_constant_text<node>(c), depth, around });
			const size_t ty = get_effective_ba_type<node>(c);
			tau_typed.push_back(ty && is_tau_type<node>(ty));
		}
	};
	auto defined = [](tref t) {
		std::set<size_t> names;
		for (tref rr : tau::get(t).select_all(is<node, tau::rec_relation>))
			if (tref h = unwrap_to_ref<node>(tau::get(rr).first()); h)
				names.insert(tau::get(h)[0].get_string_id());
		return names;
	};
	std::set<size_t> elsewhere;
	if (n) elsewhere = defined(n);
	if (definition_heads) for (const htref& h : *definition_heads)
		if (tref r = unwrap_to_ref<node>(h->get()); r)
			elsewhere.insert(tau::get(r)[0].get_string_id());
	// of each body, the names it defines and source::around
	std::vector<std::pair<std::set<size_t>, size_t>> own;
	// (a body that names a stream, calls a definition, which can name one, or
	// holds a constant of type tau or of no type yet, at any depth: the body of
	// `{ -(always o2[t] = 1) }`
	// holds the constant of its leaf, which is collected and kept or left
	// out in its turn. A number without braces does not count: `{3/4}` is a
	// value of qlt and no division of the command. Beside an uninterpreted
	// constant it does: `{ <:c>:bv[8] = 5 }` gives a stream compared with
	// <:c> its type. `{ a(b|c) }` is a product of sbf where nothing defines a)
	auto counts = [&](tref t, bool names_constant) {
		auto stated = [&](size_t sid) {
			return elsewhere.contains(sid) || std::ranges::any_of(own,
				[sid](const auto& o) { return o.first.contains(sid); }); };
		return tau::get(t).find_top([&](tref x) {
			return stream_occurrence<node>(x) || (tau::get(x).is(tau::ref)
					&& stated(tau::get(x)[0].get_string_id()))
				|| (is_unread_tau_constant<node>(x) && (names_constant
					|| !is_plain_number(tau::get(x).first_tree().get_string())));
		});
	};
	if (n) collect(n, 1, 0);
	if (in_values) collect(in_values, 2, 0);
	use_hooks_guard<node> hooks_off(false);
	const scoped_value top_level{ semantic_operators_allowed, true };
	tau_constant_body_scope constant_body;
	std::vector<std::pair<tref, size_t>> bodies;
	std::set<source> seen;
	// (a bound, against a body that names itself through its leaves)
	for (size_t i = 0; i < sources.size() && bodies.size() < 4096; ++i) {
		if (seen.contains(sources[i])) continue;
		const auto [text, depth, around] = sources[i];
		const charvar_scope<node> names(text.charvar);
		// (a stream declared with a record type is flattened as the
		// reading of the constant flattens it, each member of its type)
		typename tau::get_options opts{ .parse = { .start = tau::spec },
			.infer_ba_types = false, .reget_with_hooks = false,
			.context = definitions<node>::instance().get_io_context() };
		auto parsed = tau::get(text.text, opts);
		tref body = parsed.has_value() ? parsed.value() : nullptr;
		if (!body) {
			// The multiline grammar also takes arithmetic directives.
			opts.parse.start = tau::spec_multiline;
			auto parts = tau::get(text.text, opts);
			if (!parts.has_value() || !parts.value()) continue;
			body = parts.value();
		}
		const bool names_constant = tau::get(body).find_top(is_uconst<node>) != nullptr;
		if (!tau_typed[i] && !counts(body, names_constant)) continue;
		seen.insert(sources[i]);
		own.emplace_back(defined(body), around);
		collect(body, depth + 1, own.back().first.empty() ? around : own.size());
		// Bodies without constant symbols can share the outer resolver.
		bodies.emplace_back(body, names_constant ? depth : 0);
	}
	// The names each body defines, @p n defines and the session defines:
	// the definitions of a body are its own, each renamed apart when
	// another body, @p n or the session defines its name too, by where
	// it is written, not by what it is (two bodies that write the same
	// definition each type their own, a leaf that repeats the
	// definitions of its specification too). A call means the nearest
	// definition, so a body takes the names of those around it that it does
	// not define itself. The new names print as
	// written in what the typing says (tau_body_definition_names).
	std::map<size_t, size_t> bodies_defining;
	for (const auto& [names, _] : own)
		for (size_t sid : names) ++bodies_defining[sid];
	std::vector<std::map<size_t, tref>> renames(bodies.size() + 1);
	for (size_t k = 0; k < bodies.size(); ++k) {
		auto& apart = renames[k + 1] = renames[own[k].second];
		for (size_t sid : own[k].first)
			if (bodies_defining[sid] > 1 || elsewhere.contains(sid)) {
				const std::string written(dict(sid));
				const std::string name = written + "#"
					+ std::to_string(k + 1);
				tau_body_definition_names.insert_or_assign(name,
					written);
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
// @p by_text gets the names of the streams with such a type. Gives the scope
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
	if (n) {
		trefs texts{ n };
		for (const auto& [body, _] : bodies) texts.push_back(body);
		if (options.in_values) texts.push_back(options.in_values);
		trefs around;
		for (const auto& [head, body] : rules_called_around<node>(
			uconst_types<node>::instance(), tau::get(tau::cli, texts)))
				around.push_back(tau::get(tau::rec_relation, head, body));
		if (!around.empty()) ask(tau::get(tau::definitions, around));
	}
	// All of them are one text in parts: a definition has one type in it, which its own
	// text or a call in any part gives.
	auto& defs = definitions<node>::instance();
	std::optional<typename definitions<node>::text_scope> one_text;
	std::map<rr_sig, size_t> called;
	std::set<rr_sig> open;
	if (regions.size() > 1) {
		const bool joined = n && tau::get(n).is(tau::spec) && !options.called;
		if (options.called) called = *options.called;
		rewriter::rules stated;
		for (size_t i = 0; i < regions.size(); ++i) {
			const tref part = regions[i].first;
			open.merge(open_definitions<node>(part));
			for (tref d : tau::get(part).select_all(is<node, tau::rec_relation>)) {
				const auto& rr = tau::get(d);
				if (i < of_text) stated.emplace_back(
					tau::geth(rr.first()), tau::geth(rr.second()));
				called.emplace(get_rr_sig<node>(rr.first()), i >= of_text
					|| (joined && defs.is_stated(d)) ? 0 : defs.texts.size() + 1);
			}
		}
		one_text.emplace(stated);
		options.called = &called;
		options.open = &open;
	}
	// the type the typed tree gives each stream, 0 for none
	auto types_of = [&](tref typed) {
		std::map<std::string, size_t> m;
		for (tref v : tau::get(typed).select_all(stream_occurrence<node>)) {
			size_t ty = tau::get(v).get_ba_type();
			if (!ty || is_untyped<node>(ty) || type_needs_param<node>(ty))
				ty = 0;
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
					if (old && !is_untyped<node>(old)
						&& !type_needs_param<node>(old)) continue;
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
		const tref text = infer(declared, quiet);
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
// types.
template <NodeType node>
result<tau_stream_typing> typing_on_its_own(const std::string& src) {
	using tau = tree<node>;
	const tau_constant_traces_scope traces;
	result<tau_stream_typing> r;
	auto& defs = definitions<node>::instance();
	const auto bodies = tau_constant_bodies<node>(nullptr, { src },
		defs.get_definition_heads());
	report rep;
	std::set<std::string> by_text;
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
	if (!bodies.empty()) for (tref v : tau::get(bodies.front().first).select_all(
			stream_occurrence<node>))
		if (const auto& name = get_var_name<node>(v); by_text.contains(name))
			typing.annotated.insert(name);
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
				if (outside.contains(d)) heads.push_back(tau::geth(tau::get(d).first()));
				(outside.contains(d) ? in_values : kept).push_back(d);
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
				all = typed_kept;
				for (tref d : written)
					if (outside.contains(d)) all.push_back(d);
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
		return tau::get(x).is(tau::variable)
			&& tau::get(x).child_is(tau::uconst_name)
			&& has_ba_type<node>(x); }))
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
	subtree_map<node, size_t> command_scope;
	const subtree_map<node, size_t>* scope = global_scope;
	if (outermost && !tau_stream_typing_in_force
		&& holds_unread_tau_constant<node>(n))
	{
		streams.emplace();
		streams->keep_value_syntax = options.keep_value_syntax;
		const auto bodies = tau_constant_bodies<node>(n, {},
			definition_heads, options.in_values);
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
		if (r.first) r.first = second_order::as_applications<node>(r.first);
		if (r.first && options.as_typed && *options.as_typed)
			*options.as_typed = second_order::as_applications<node>(
				*options.as_typed);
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
				const std::string msg = "typing changed the number of definitions";
				if (options.diagnostics) options.diagnostics->error(code::internal_error, msg);
				else LOG_ERROR << msg << "\n";
				return { nullptr, {} };
			}
			trefs ordered(typed.size());
			for (size_t i = 0; i < typed.size(); ++i) ordered[priority[i]] = typed[i];
			d = tau::get(tau::definitions, ordered);
		}
		r.first = tau::get(tau::get(r.first).value, parts);
	}
	r = lower_inferred<node>(std::move(r), options);
	// Only the tree as typed keeps the texts of the constants. A line of several commands
	// is put together first, but for the sides of -, &&& and |||, which are read here.
	if (r.first && options.as_typed && (!options.in_parts
		|| tau::get(r.first).find_top(is_semantic_operator<node>)))
			r.first = without_texts_of_constants<node>(r.first);
	return with_program_sets<node>(std::move(r), options);
}

// fall and fex bind a variable inside a term. Type inference opens a scope
// for the variable of all and ex only, and identifies every other variable
// by its name, so the variable of a fall or fex was typed together with a
// free variable of the same name, or with a variable another quantifier
// binds: `x:bv[1] = 0 && (fex x:sbf x) != 0` was a type error, and in
// `(fex x:bv[1] 0) = 0 && x != 0 && x != 1` the free x became a bv[1]
// (sat gave F, right T). The functions below give such a variable a name
// that nothing else in the formula uses for the time of the inference, and
// give the typed result the written names back.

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
	if (tau::get(n).is(tau::offset)) return;
	if (is_logical_or_functional_quant<node>(n)) {
		tref key = binder_key<node>(tau::get(n).first());
		if (key) ++binders[key];
		bound.push_back(key);
		for (tref c : tau::get(n).get_children())
			count_binder_names<node>(c, bound, binders, free_names);
		bound.pop_back();
		return;
	}
	if (tau::get(n).is(tau::variable)) {
		if (tref key = binder_key<node>(n); key
			&& std::find(bound.begin(), bound.end(), key) == bound.end())
			free_names.insert(key);
		return;
	}
	for (tref c : tau::get(n).get_children())
		count_binder_names<node>(c, bound, binders, free_names);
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
			for (size_t k = 1; ; ++k)
				if (name = base + std::to_string(k); !used.contains(name))
					break;
			used.insert(name);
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
	using tt = tau::traverser;
	using scope_error = typename type_scoped_resolver<node>::scope_error;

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

	// A reference the grammar put under a `bf_ref` sits in a term position,
	// so its definition is a function definition -- whatever that
	// definition's own head and body look like in isolation. Recording
	// those signatures before the traversal starts means the classification
	// does not depend on whether the definition or its first use is seen
	// first. The type is left untyped: this only settles predicate versus
	// function, the type comes from the definition itself.
	bool bare_ones = false, has_functions = false, has_operators = false;
	bool has_positions = false, has_captures = false;
	auto term_use = [&](tref x) {
		const auto& t = tau::get(x);
		has_positions = has_positions || needs_term_position<node>(t);
		has_captures |= t.is(tau::capture);
		// A written annotation is a child, an inherited type is on the node.
		if (t.is(tau::bf_t) && !t.get_ba_type() && !t.has_child()) bare_ones = true;
		if (t.is(tau::ref) || t.is(tau::application)) {
			has_functions = has_functions || second_order::is_application<node>(x);
			has_operators = has_operators || second_order::is_operator_call<node>(x);
		}
		return t.is(tau::bf_ref);
	};
	for (tref bf_ref : tau::get(n).select_all(term_use))
		if (tref ref = unwrap_to_ref<node>(bf_ref); ref)
			available_function_symbols.try_emplace(
				get_rr_sig<node>(ref),
				untyped_type_id<node>());
	// A bare call as the body of a definition has the same kind as
	// its head. Either end of a chain of aliases can settle the kind.
	std::set<rr_sig> heads;
	const auto rels = tau::get(n).select_all(is<node, tau::rec_relation>);
	{
		std::map<rr_sig, std::vector<rr_sig>> links;
		for (tref rel : rels) {
			const auto& t = tau::get(rel);
			tref head = unwrap_to_ref<node>(t.first());
			if (!head) continue;
			const auto h = get_rr_sig<node>(head);
			heads.insert(h);
			if (is_functional_relation<node>(rel, available_function_symbols)) {
				auto& type = available_function_symbols[h];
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
			if (available_function_symbols.contains(s)) todo.push_back(s);
		while (!todo.empty()) {
			poll_limits();
			auto it = links.find(todo.back());
			todo.pop_back();
			if (it == links.end()) continue;
			for (const auto& s : it->second)
				if (available_function_symbols.try_emplace(s,
					untyped_type_id<node>()).second) todo.push_back(s);
		}
	}

	// infer_ba_types_region owns the state for all rounds of this walk.
	DBG(assert(options.term_state);)
	auto& state = *static_cast<term_typing_state<node>*>(options.term_state);
	state.heads = std::move(heads);
	if (state.round != state.finish) options.use_defaults = false;
	auto* off = state.wrapping ? nullptr : &state;
	// A declaration is a position. The very same reference can be a
	// call in the body, or in a later statement.
	tref declaring = nullptr;
	auto remember_parameters = [&](tref rel) {
		if (tref h = unwrap_to_ref<node>(tau::get(rel).first()))
			merge_definition_parameters(state.params, get_rr_sig<node>(h),
				off_head_params<node>(h));
	};
	// Include heads written later in a specification.
	if (!off) for (tref rel : rels)
		if (!is_functional_relation<node>(rel, available_function_symbols))
			remember_parameters(rel);
	// Identical subtrees can have different types under different binders.
	// Each map receives only the direct children's replacements. The first
	// receives the root, including a root typed entirely on entry.
	std::vector<subtree_map<node, tref>> child_maps(1);
	std::optional<std::variant<inference_error, parse_error,
		incomplete_type_error, scope_error, width_error>> error = std::nullopt;
	// The arguments of applications of functions: unlike those of a call they
	// have the type of the term around them and are typed with it.
	std::unordered_set<tref> application_args;
	auto operand_scope = [&](tref x, size_t nt) {
		return nt == tau::ref_arg ? !application_args.contains(x)
			: inference_atom<node>(nt);
	};
	// The collection above can rule out a subtree search for every atom.
	auto needs_positions = [&](tref x) {
		return has_positions && needs_term_types<node>(x);
	};
	auto captures_term = [&](tref x) {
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
	};

	// The first untyped arithmetic operator (`+ - * / % << >>`, min and
	// max excluded) under @p t, or nullptr: a function definition typed for
	// the first time under `overflow off` may hold none.
	auto untyped_arith_of = [](tref t) {
		return tau::get(t).find_top([](tref x) {
			const auto& xt = tau::get(x);
			const auto op = arithmetic_of<tau>(xt.get_type());
			return !xt.get_ba_type() && op != arithmetic_op::c_none
				&& op != arithmetic_op::c_max;
		});
	};
	auto make_typer = [&] {
		term_typer<node> ty(resolver, available_function_symbols, state);
		if (options.use_defaults)
			ty.default_type = options.default_type.value_or(
				default_type_id<node>());
		return ty;
	};
	// What to do with a term the width rule could not type yet.
	auto unresolved = [&](term_typer<node>& ty, tref where) {
		if (state.round != state.finish) {
			if (state.round < state.counts && (ty.guessed || !ty.shifts.empty()))
				state.pending = state.counts;
			else if (!state.pending) state.pending = state.finish;
			return;
		}
		if (ty.wrapping) {
			const size_t type = ty.segs[ty.find(ty.top_seg)].type;
			if (type_needs_param<node>(type))
				error = incomplete_type_error{where, type};
			else if (options.use_defaults || ty.missing_width) {
				tref x = ty.culprit_or(where);
				size_t expected = ty.casts.empty() ? untyped_type_id<node>()
					: ty.type_of(ty.casts.front());
				error = inference_error{x, expected, untyped_type_id<node>()};
			}
			return;
		}
		if (options.use_defaults || ty.missing_width)
			error = width_error{ ty.undetermined(where) };
	};
	// Only a comparison or a predicate call can pass conditions up to
	// a formula. Use the source occurrence, since typed trees can coincide.
	auto solve = [&](term_typer<node>& ty, tref where, size_t required,
			tref args = nullptr, bool infer = true) -> tref {
		const auto& t = tau::get(where);
		const bool atom = inference_atom<node>(t.get_type());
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
				ty.zero_divisor, ty.partial_cast));
		return typed;
	};
	// Rebuild the list in order. Identical arguments share a tree, but
	// their types and replacements belong to their parameter positions.
	auto type_arguments = [&](tref args, const std::vector<size_t>* params) {
		trefs ch = tau::get(args).get_children();
		for (size_t i = 0; i < ch.size(); ++i) {
			const auto& arg = tau::get(ch[i]);
			if (!arg.is(tau::ref_arg) || arg.children_size() != 1) continue;
			// A parameter alone supplies context for a literal. A variable
			// can still get its type from its binder or the formula.
			const size_t expected = params && i < params->size() ? (*params)[i] : 0;
			const bool infer = off
				? !arg[0].find_top(is<node, tau::variable>)
				: parameter_types_argument<node>(expected, ch[i]);
			// In a specification read without defaults a declared tau
			// parameter still needs a tau argument for rule matching.
			// Give just this term its default in the last round, after
			// its variables have had a chance to get their own types.
			const bool declared_tau = !options.use_defaults && expected
				&& state.round == state.finish && tau::get(n).is(tau::spec)
				&& expected == tau_type_id<node>();
			if (!infer && !declared_tau && arg[0].child_is(tau::variable)
				&& !has_ba_type<node>(arg[0].first())
				&& !resolver.type_id_of(canonize<node>(arg[0].first())))
					continue;
			auto ty = make_typer();
			if (declared_tau) ty.default_type = expected;
			if (tref value = solve(ty, ch[i], expected, args, infer))
				ch[i] = build_ref_arg<node>(ch[i], value);
			if (error) return;
		}
		child_maps.back().insert_or_assign(args, tau::get(tau::ref_args, ch));
	};
	// A single type needs only the resolver. Its names remain linked
	// across atoms, and its local constants are read when the scope closes.
	// Calls and width constraints need positions as well, so solve them
	// here and skip their children. A pattern can contain a capture in
	// place of a term and binds only the names around it.
	auto type_unit = [&](tref x, tref relation = nullptr) {
		const auto& t = tau::get(x);
		const bool call = t.is(tau::ref);
		const bool positions = !call && !t.is(tau::ref_arg) && needs_positions(x);
		if (call || (positions && !captures_term(x))) {
			auto ty = make_typer();
			size_t required = 0;
			if (relation) {
				// A body made of literals also has the type of the head.
				tref head = unwrap_to_ref<node>(tau::get(relation).first());
				DBG(assert(head);)
				if (head) required = resolver.type_id_of(canonize<node>(head));
				ty.function_body = true;
			}
			if (tref typed = solve(ty, x, required); typed && typed != x)
				child_maps.back().insert_or_assign(x, typed);
			return true;
		}
		if (positions && off && needs_term_types<node>(x, true))
			error = width_error{ "under overflow off a capture cannot be a term "
				"of an atom that does arithmetic: `" + off_str<node>(x) + "`. "
				"Name the value instead, or use `overflow on` for this "
				"definition" };
		auto typeables = get_scope_typeables<node>(x);
		if (take_error(error, typeables)) return false;
		auto& map = std::get<typeables_type_id_map<node>>(typeables);
		open<node>(resolver, {map[tau::ref], map[tau::ba_constant],
			map[tau::bf_t], map[tau::bf_f], map[tau::bf_cast]});
		if (take_error(error, insert<node>(resolver, {map[tau::variable]}))) return false;
		if (take_error(error, constrain_signatures(resolver,
				available_function_symbols, state.heads, map[tau::ref]))) return false;
		auto merged = merge<node>(resolver, map);
		if (take_error(error, merged)) return false;
		const size_t type = std::get<size_t>(merged);
		if (!t.is(tau::bf) && state.round == state.finish && type_needs_param<node>(type))
			error = incomplete_type_error{x, type};
		return false;
	};
	// A source child can carry a sibling link. Take its conditions
	// once, before the same subtree occurs under another binder.
	auto take_guards = [&](tref child) -> trefs {
		if (!off || off->guards.empty()) return {};
		auto entry = off->guards.extract(tau::trim_right_sibling(child));
		return entry ? std::move(entry.mapped()) : trefs{};
	};
	// Conditions accompany their term up to the first formula.
	auto off_place_guards = [&](tref n) {
		if (!off || error || off->guards.empty()) return;
		trefs gs;
		for (tref c : tau::get(n).children()) {
			auto held = take_guards(c);
			gs.insert(gs.end(), held.begin(), held.end());
		}
		if (gs.empty()) return;
		auto& transformed = child_maps.back();
		auto found = transformed.find(n);
		tref cur = found == transformed.end() ? n : found->second;
		if (tau::get(cur).is(tau::wff)) {
			tref w = cur;
			for (tref g : gs) w = tau::build_wff_and(w, g);
			transformed.insert_or_assign(n, w);
		} else {
			auto& v = off->guards[tau::trim_right_sibling(n)];
			v.insert(v.end(), gs.begin(), gs.end());
		}
	};

	auto on_enter = [&](tref n, tref parent) {
		poll_limits();
		DBG(assert(n != nullptr);)
		if (error) return false;
		// The sibling link distinguishes the head even in f(x) := f(x).
		if (parent && tau::get(parent).is(tau::rec_relation))
			declaring = n == tau::get(parent).first()
				? unwrap_to_ref<node>(n) : nullptr;
		bool skip = false;
		const auto& t = tau::get(n);
		const size_t nt = t.get_type();
		switch (nt) {
			case tau::input_def: case tau::output_def: {
				auto var = canonize<node>(tau::get(tau::variable,
					tau::get(tau::io_var, t.first())));
				for (tref c : t.children()) if (tau::get(c).is(tau::typed)) {
					// Keep the stream sibling out of the type registry.
					auto type = get_ba_type_id<node>(tau::trim_right_sibling(c));
					if (type_needs_param<node>(type))
						error = incomplete_type_error{n, type};
					else take_error(error, resolver.assign(var, type));
					break;
				}
				skip = true;
				break;
			}
			case tau::rec_relation: {
				auto header_type = has_ba_type<node>(t.first())
					? get_effective_ba_type<node>(t.first())
					: get_effective_ba_type<node>(t.second());
				auto arguments = get_typeable_type_ids_by_type<node>(t.first());
				if (take_error(error, arguments)) break;
				const auto& arguments_map = std::get<typeables_type_id_map<node>>(arguments);
				// Under `overflow off` a function is a Boolean function: one
				// type for its result and its parameters, as under
				// `overflow on`, and it cannot do arithmetic (a present
				// limitation): its definition typed for the first time may
				// hold no `+ - * / % << >>`.
				if (is_functional_relation<node>(n, available_function_symbols)) {
					if (off) if (tref a = untyped_arith_of(n)) {
						error = width_error{ "under overflow off a function "
							"cannot do arithmetic (a present limitation): `"
							+ off_str<node>(a) + "` in the definition of `"
							+ off_str<node>(t[0].get()) + "`. Write a "
							"predicate, or the expression in place" };
						break;
					}
					LOG_DEBUG << "Function definition, its head, arguments "
						"and body share one scope: " << LOG_FM(t[0].get());
					take_error(error, open_function_scope<node>(resolver, n,
						arguments_map, header_type, available_function_symbols,
						state.heads));
					break;
				}
				// Otherwise, we have a predicate relation. We create a new scope
				// with all the variables in the header. Under `overflow off` a
				// head pattern may not divide: a pattern has no formula a
				// condition `d != 0` could go in.
				if (off) if (tref d = t[0].find_top([](tref x) {
						const auto& xt = tau::get(x);
						return xt.get_ba_type() == 0
							&& (xt.is(tau::bf_div) || xt.is(tau::bf_mod)); }); d)
				{
					error = width_error{ "under overflow off a definition head "
						"may not divide: `" + off_str<node>(d) + "` in `"
						+ off_str<node>(t[0].get()) + "`. A pattern has no "
						"formula to say that the divisor is not 0" };
					break;
				}
				open<node>(resolver, arguments_map);
				// with what its calls give it (types_from_calls)
				if (tref head = unwrap_to_ref<node>(t.first())) {
					const auto sig = get_rr_sig<node>(head);
					const auto args =
						(tt(head) | tau::ref_args || tau::ref_arg).values();
					const bool given = state.given.contains(sig);
					for (const auto& taken : given
						? definitions<node>::instance().types_taken : state.from_calls)
					{
						if (taken.definition != sig || !taken.place
							|| (given && !state.is_given(taken))) continue;
						const auto& a = tau::get(args[taken.place - 1]);
						if (a.has_child() && a[0].child_is(tau::variable))
							take_error(error, resolver.assign(
								canonize<node>(a[0].first()), taken.type));
					}
				}
				LOG_DEBUG << "Predicate definition, scope opened for its "
					"head variables: " << LOG_FM(t[0].get());
				break;
			}
			case tau::wff_all: case tau::wff_ex: {
				auto vars = get_typeable_type_ids_by_type<node>(t.first());
				if (take_error(error, vars)) break;
				const auto& quantified_vars_map = std::get<typeables_type_id_map<node>>(vars);
				// the name of an operator's value has the type of the
				// operator's range, which the formula around may tell:
				// it lives in the scope around, and no other quantifier
				// binds its name (value_names_apart)
				if (second_order::names_value<node>(t.child(0))) {
					take_error(error, insert<node>(resolver,
						quantified_vars_map));
					break;
				}
				open<node>(resolver, quantified_vars_map);
				LOG_DEBUG << "Quantifier scope opened for: "
					<< LOG_FM(t.child(0));
				break;
			}
			case tau::bf: {
				if (!is_top_level_bf<node>(parent) || application_args.contains(parent))
					{ skip = true; break; }
				tref relation = parent && tau::get(parent).is(tau::rec_relation)
					? parent : nullptr;
				// open_function_scope already took the head's constraints.
				if (relation && declaring) { skip = true; break; }
				skip = type_unit(n, relation);
				break;
			}
			case tau::ref: {
				if (has_functions && second_order::is_application<node>(n)) {
					if (tref args = tt(n) | tau::ref_args | tt::ref; args)
						for (tref a : tau::get(args).children())
							application_args.insert(a);
					break;
				}
				if (parent && is_functional_relation<node>(parent,
						available_function_symbols)) {
					if (n != declaring && !captures_term(n))
						type_unit(n, parent);
					skip = true;
					break;
				}
				if (n == declaring || !parent || !(is_cli_cmd<node>(parent)
					|| is<node, tau::wff_ref>(parent))) break;
				if (is_functional_ref<node>(n, available_function_symbols,
					[&state](const rr_sig& sig) {
						return state.heads.contains(sig)
							|| state.params.contains(sig); }))
				{
					type_unit(n);
					skip = true;
				}
				break;
			}
			case tau::ref_args:
				if (parent && tau::get(parent).is(tau::ref)
					&& parent != declaring
					&& !second_order::is_application<node>(parent)
					&& !captures_term(n))
				{
					auto params = find_definition_parameters<node>(state.params, parent);
					if (!off && !params && !needs_positions(n)) break;
					type_arguments(n, params);
					skip = true;
				}
				break;
			default:
				if (operand_scope(n, nt)) skip = type_unit(n);
				break;
		}
		if (error) {
			if (auto e = std::get_if<inference_error>(&*error))
				explain_point_conflict<node>(*e, n);
			report(error.value());
		}

		// Skipped nodes get no leave callback and need no child map.
		if (error || skip) return false;
		child_maps.emplace_back();
		return true;
	};

	auto leave_node = [&](tref n, tref parent) {
		if (error) return;
		auto& transformed = child_maps.back();
		auto take_update = [&](const std::variant<tref, inference_error, parse_error>& u) {
			if (take_error(error, u)) return false;
			if (tref typed = std::get<tref>(u); typed != n)
				transformed.insert_or_assign(n, typed);
			return true;
		};
		const auto& t = tau::get(n);
		const size_t nt = t.get_type();
		const tref new_n = update_default<node>(n, transformed);
		switch (nt) {
			case tau::rec_relation: {
				// a predicate body that is a bare call is no formula yet:
				// the conditions of the divisions in its arguments wait for
				// the formula update_predicate_rr wraps it in
				auto body_guards = take_guards(t.child(1));
				const bool functional = is_functional_relation<node>(
					new_n, available_function_symbols);
				auto updated = functional
					? update_functional_rr<node>(resolver, new_n, available_function_symbols, options)
					: update_predicate_rr<node>(resolver, new_n, options);
				if (take_error(error, updated)) break;
				tref u = std::get<tref>(updated);
				if (!u) {
					error = parse_error{ .element = n, .type_id = 0,
						.message = "the definition could not be typed" };
					break;
				}
				remember_parameters(u);
				if (!body_guards.empty() && tau::get(u)[1].is(tau::wff)) {
					tref b = tau::get(u).second();
					for (tref g : body_guards) b = tau::build_wff_and(b, g);
					u = tau::get(tau::rec_relation, { tau::get(u).first(), b });
				}
				if (u != new_n) transformed.insert_or_assign(n, u);
				LOG_DEBUG << "Definition typed: " << LOG_FM(u);
				if (resolver.close()) error = scope_error{n};
				break;
			}
			case tau::wff_all: case tau::wff_ex: {
				if (second_order::names_value<node>(tau::get(new_n).first())) break;
				// Resolve a conditional type before the ordinary default.
				if (!resolver.defaults.empty())
					for (tref v : resolver.scoped.innermost_members()) {
						auto root = resolver.scoped.root(resolver.insert(v));
						auto d = resolver.defaults.find(root);
						if (d == resolver.defaults.end() || resolver.type_id_of(v)) continue;
						auto a = resolver.assign(v, d->second);
						if (take_error(error, a)) break;
					}
				if (error) break;
				// In the last round a closed binder must carry its type
				// into calls before their definitions are specialized.
				// Earlier rounds leave it open in the tree.
				const bool settle = !options.use_defaults && state.round == state.finish;
				auto update_scope = [&] {
					return take_update(update<node>(resolver, new_n,
						{ tau::variable }, options));
				};
				if (!settle && !update_scope()) break;
				// A function has no default algebra: which functions there
				// are, and so the answer, depends on it.
				trefs open;
				if (has_functions) for (tref f : second_order::free_functions<node>(
						tau::get(new_n).child(1)))
					if (resolver.type_id_of(canonize<node>(f))
						== untyped_type_id<node>()) open.push_back(f);
				if (has_operators) for (tref h : second_order::free_operators<
						node>(tau::get(new_n).child(1)))
					if (resolver.type_id_of(canonize<node>(h))
						== untyped_type_id<node>()) open.push_back(h);
				auto unknown = [new_n](tref f) { return parse_error{
					.element = f, .type_id = 0,
					.message = second_order::is_operator_variable<node>(f)
						? second_order::unknown_operator_algebra<node>(f)
						: second_order::unknown_algebra<node>(f, new_n) }; };
				// In exact mode both algebras must be on the binder,
				// even if the body also determines them.
				const tref binder = t.first();
				const tref v = canonize<node>(binder);
				if ((off && has_operators && second_order::is_operator_variable<node>(v)
						&& !has_ba_type<node>(binder))
					|| std::ranges::any_of(open, [v](tref f) {
						return tau::subtree_equals(canonize<node>(f), v); }))
				{
					error = unknown(v);
					break;
				}
				// Nothing outside its scope can type a bound variable, so
				// one still untyped when the scope closes gets the pack's
				// default type even with defaults off, and so does every free
				// variable unified with it: a later different type is a mismatch.
				if (!options.use_defaults) {
					auto bound = get_typeable_type_ids_by_type<node>(tau::get(new_n).first());
					if (take_error(error, bound)) break;
					for (const auto& [_, vars] : std::get<typeables_type_id_map<node>>(bound))
						for (const auto& [key, type] : vars)
							if (!error && resolver.type_id_of(key) == untyped_type_id<node>())
								take_error(error, resolver.assign(key, default_type_id<node>()));
					// nor does a function get the default of an element
					for (tref f : open)
						if (!error.has_value() && resolver.type_id_of(
							canonize<node>(f)) != untyped_type_id<node>())
								error = unknown(f);
					if (error.has_value()) break;
				}
				if (settle && !update_scope()) break;
				if (resolver.close()) error = scope_error{n};
				break;
			}
			case tau::ref: {
				// A predicate call binds no names. Its arguments and
				// fallback get their variables from the enclosing scope
				// when it closes. Wrap a bare formula just once.
				if (n != declaring && parent && (is_cli_cmd<node>(parent)
					|| is<node, tau::fp_fallback>(parent))) {
					transformed.insert_or_assign(n, tau::get(tau::wff,
						tau::get(tau::wff_ref, new_n)));
					break;
				}
				if (n != declaring && parent && is<node, tau::wff_ref>(parent)) break;
				take_update(update<node>(resolver, new_n, { tau::variable },
					options));
				break;
			}
			default: {
				const bool term = nt == tau::bf;
				if (!term && !operand_scope(n, nt)) break;
				// A standalone term needs all its names now. An atom's
				// variables wait for their enclosing scopes to close.
				if (take_update(update<node>(resolver, new_n,
						{ term ? tau::variable : tau::ref, tau::ba_constant,
							tau::bf_t, tau::bf_f },
						term ? resolver.all_types() : resolver.current_types(),
						options)) && resolver.close()) error = scope_error{n};
				break;
			}
		}

		// The root closes the outermost scope, whatever node it is: the
		// variables of that scope get their types here. A definition that is
		// the root is one part of a specification: a later part may type a
		// stream it leaves open, which gets no default type here.
		if (!parent && !error) {
			auto outermost = options;
			outermost.use_defaults = options.use_defaults
				&& nt != tau::rec_relation;
			auto it = transformed.find(n);
			take_update(update<node>(resolver,
				it == transformed.end() ? n : it->second,
				{ tau::variable }, outermost));
		}

		off_place_guards(n);
		if (error) report(error.value());
	};

	auto on_leave = [&](tref n, tref parent) {
		leave_node(n, parent);
		const auto& changes = child_maps.back();
		if (auto it = changes.find(n); it != changes.end())
			child_maps[child_maps.size() - 2].insert_or_assign(n, it->second);
		child_maps.pop_back();
	};

	// Under `overflow off` a round types an atom only with the variable
	// types known when the walk reaches it, and a type learned from a later
	// atom reaches an earlier one only in the next round. A chain of atoms
	// each needing the width of the next (`a = b + 0 && b = c + 0 && ...`,
	// the known one last) then takes one round per atom, each a walk of
	// the whole tree. So, before the walk of a later round, the atoms of the
	// outermost scope are typed to a fixed point on their own: an atom is
	// typed again only when a variable it uses has just got a type, which
	// is what the next rounds would have done one atom at a time. Only the
	// resolver is changed (as the walk does by typing the same atoms, and
	// the variables are annotated from it when the walk ends): the result
	// of a typer is dropped, an error is left to the walk, which reports it
	// (with variable types known sooner, an ill-typed line may report the
	// error of an earlier atom than without the pass).
	auto off_prelearn = [&]() {
		// the atoms the walk types where the global scope is open, in the
		// order of the walk: not those under a binder, a definition, a call
		// or a stream definition, which open scopes of their own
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
		std::vector<char> queued(atoms.size(), 1), done(atoms.size(), 0);
		// A variable gets a type a few times at most (untyped, a family, a
		// width), so the queue is short; the cap only guards that.
		const size_t cap = 8 * atoms.size() + 64;
		off->log_learned = true;
		off->learned_keys.clear();
		for (size_t h = 0; h < queue.size(); ++h) {
			poll_limits();
			const size_t i = queue[h];
			queued[i] = 0;
			auto ty = make_typer();
			auto typed = ty.type_atom(atoms[i]);
			if (!ty.err && typed.second) done[i] = 1;
			for (tref k : off->learned_keys)
				if (auto it = users.find(k); it != users.end())
					for (size_t j : it->second)
						if (j != i && !done[j] && !queued[j]
							&& queue.size() < cap)
						{
							queued[j] = 1;
							queue.push_back(j);
						}
			off->learned_keys.clear();
		}
		off->log_learned = false;
		(void) take_pending_report();
		note_pending_report(std::move(noted));
	};
	if (has_positions && off && off->round == off->retry && !error) off_prelearn();

	pre_order<node>(n).visit(on_enter, idni::all, on_leave);
	if (error) return { nullptr, {} };
	DBG(assert(child_maps.size() == 1);)
	const auto& roots = child_maps.front();
	const auto replacement = roots.find(n);
	tref new_n = replacement == roots.end() ? n : replacement->second;

	LOG_DEBUG << "Scopes typed, retyping the operators and references of: "
		<< LOG_VAL(new_n);

	if (!new_n) return { nullptr, {} };
	auto refuse = [&](const std::string& msg, tref element = nullptr)
			-> std::pair<tref, subtree_map<node, size_t>> {
		if (auto* d = options.diagnostics) {
			if (element) d->error(code::type_error, msg,
				{{label::value, truncate_for_message(TAU_TO_STR(element))}});
			else d->error(code::type_error, msg);
		} else if (element) LOG_ERROR << msg << ", in " << tau::get(element) << ".\n";
		else LOG_ERROR << msg << "\n";
		return { nullptr, {} };
	};
	// Scopes have settled the leaves. Check the operators and calls even
	// below an already typed parent, whose arguments may have been replaced.
	auto updated = update<node>(resolver, new_n, { tau::typeable_symbol, tau::bf_ref }, options);
	if (auto e = std::get_if<inference_error>(&updated); e && is_untyped<node>(e->expected)) {
		tref element = restored(e->element);
		if (off && is_untyped<node>(e->found))
			return refuse("the width of `" + off_str<node>(element)
				+ "` is not determined: write the types of its operands (overflow off)");
		auto name = ba_types<node>::name(e->found);
		if (!name.has_value() && options.diagnostics)
			options.diagnostics->append(name.report());
		return refuse(no_arithmetic_message<node>(
			name.has_value() ? name.value() : "INVALID"), element);
	}
	if (take_error(error, updated)) {
		report(error.value());
		return { nullptr, {} };
	}
	new_n = restored(std::get<tref>(updated));

	// Check point types before hooks can simplify a Boolean operation away.
	if (auto bad = point_type_misuse<node>(new_n)) {
		const size_t type = find_ba_type<node>(bad->first);
		auto name = ba_types<node>::name(type);
		return refuse(point_type_misuse_message(name.has_value() ? name.value() : "INVALID",
			bad->second, pack_type_is_equality_only<node>(type)), bad->first);
	}
	if (tref bad = tau::get(new_n).find_top(top_needs_literal<node>))
		return refuse(pack_bare_one_refusal<node>(tau::get(bad).get_ba_type()));
	if (options.diagnostics && bare_ones) for (const auto& note : bare_one_notes<node>(new_n))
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
