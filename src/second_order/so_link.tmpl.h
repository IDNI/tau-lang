// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_link.tmpl.h
 * @brief Template implementations for so_link.h.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_LINK_TMPL_H__
#define __IDNI__TAU__SECOND_ORDER__SO_LINK_TMPL_H__
#include "so_link.h"

#include <algorithm>
#include <deque>
#include <unordered_map>
#include <functional>
#include <limits>
#include <set>
#include <utility>

#include "so_link_terms.h"
#include "so_coefficients.h"

namespace idni::tau_lang {
// A head or a call by its name and its indexes (tau_tree_extractors.tmpl.h).
struct indexed_sig;
template <NodeType node> indexed_sig get_indexed_sig(tref ref);
template <NodeType node, typename Case, typename Types> struct definition_table;
template <NodeType node, bool is_wff> struct path_sweep_level;
} // namespace idni::tau_lang

namespace idni::tau_lang::second_order {

// Defined with the other operator names in so_link_operators.h.
extern const char* const apply_step;

template <NodeType node>
bool is_application(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::application) || (t.is(tau::ref) && t.has_child()
		&& t[0].is(tau::sym) && is_application_name(t[0].get_string()));
}

namespace detail {

template <NodeType node>
struct function_syntax {
	using tau = tree<node>;
	/// The name of a plain variable, or "" for a stream or a constant.
	static std::string name_of(tref v) {
		const auto& t = tau::get(v);
		return t.is(tau::variable) && t.child_is(tau::var_name)
			? t[0].get_string() : std::string();
	}
	// A function constant keeps its angle brackets when the constant
	// pass gives it a lexical name for the function linker.
	static bool constant_name(std::string_view name) {
		return name.starts_with('<') && name.ends_with('>');
	}
	/// A typed stream carries its own variable beside the reference.
	static bool stream_call(const tau& t) {
		return t.children_size() > 1 && t[1].child_is(tau::io_var);
	}
	/// Only a term call without indices or fallback can apply a lexical name.
	static const std::string* local_call(tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf_ref) || !t.has_child() || stream_call(t)
			|| !plain_call_args<node>(t.first())) return nullptr;
		return &t[0][0].get_string();
	}
	static std::string used_name(tref n) {
		if (const auto* f = local_call(n)) return *f;
		return name_of(n);
	}
	// Repeated variables constrain a head's applicability, never the
	// signature of a call. Ordinary calls need no parameter scan.
	using signature = decltype(get_indexed_sig<node>(nullptr));
	static signature call_signature(tref ref) {
		const auto sig = get_rr_sig<node>(ref);
		if (!sig.offset_arity) return { sig, {}, false };
		auto call = get_indexed_sig<node>(ref);
		call.any_arguments = false;
		return call;
	}
	/// The written `type` node, or the algebra already inferred for
	/// the value when the caller supplies one.
	static tref annotation(tref v, size_t inferred = 0) {
		for (tref c : tau::get(v).children())
			if (tau::get(c).is(tau::typed) && tau::get(c).has_child())
				return tau::get(c).first();
		if (inferred && !is_untyped<node>(inferred))
			return tau::get(get_ba_type_tree<node>(inferred)).first();
		return nullptr;
	}
	static std::string text(tref n) { return truncate_for_message(TAU_TO_STR(n)); }
	/// An omitted arity can be inferred. A written zero is a different case.
	static auto type_parts(tref type) {
		std::optional<size_t> n;
		tref inner = nullptr;
		for (tref c : tau::get(type).children()) {
			const auto& t = tau::get(c);
			if (t.is(tau::subtype) && t.has_child()) n = t[0].get_num();
			else if (t.is(tau::type)) inner = c;
		}
		return std::pair{ n, inner };
	}
	static bool has_parameter(tref type) {
		return type_parts(type).first.has_value();
	}
	static bool is_function_type(tref type) {
		const std::string& s = tau::get(type).get_string();
		return s == "bf" || (s == "sbf" && has_parameter(type));
	}
	/// A type as it is written, `hemi<bv[2],sbf>`.
	static std::string type_text(tref type) {
		std::string s = tau::get(type).get_string(), in;
		if (s == "bf") return TAU_TO_STR(type);
		for (tref c : tau::get(type).children()) {
			const auto& t = tau::get(c);
			if (t.is(tau::subtype) && t.has_child())
				s += "[" + std::to_string(t[0].get_num()) + "]";
			else if (t.is(tau::type)) in += (in.empty() ? "" : ",") + type_text(c);
		}
		return in.empty() ? s : s + "<" + in + ">";
	}
	/// The id of the type @p type, as it is written.
	static size_t type_id(tref type) {
		return get_ba_type_id<node>(tau::get(tau::typed, type));
	}
	static bool boolean_base(size_t type) {
		return pack_type_is_atomless<node>(type) || pack_type_is_finite<node>(type);
	}
	// A scalar supplies the same value at every corner. Keep its arguments
	// for type inference and for the reads of the atom, including a missing
	// step or a division without a value.
	static tref element_at(tref value, std::span<const tref> args) {
		const size_t id = tau::get(value).get_ba_type();
		tref zero = id ? tau::_0(id) : operator_term<node>::bit(false);
		for (tref arg : args)
			value = tau::build_bf_or(value, tau::build_bf_and(arg, zero));
		return value;
	}
	// A total surjection onto the two coefficients of sbf[n].
	// Restricting the raw row by a conjunct would restrict inputs.
	static tref bit_row(tref row, size_t type = 0) {
		tref one = type ? tau::_1(type) : operator_term<node>::bit(true);
		tref call = tau::build_ref(apply_step, { one, one, row });
		return type ? tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref, call, type), type)
			: tau::get(tau::bf, tau::get(tau::bf_ref, call));
	}
	static std::string no_function_over(size_t type) {
		return "solve, ex and all over functions need a Boolean algebra: "
			+ ba_types<node>::name_or_invalid(type) + " is none";
	}
};

// On each Boolean coordinate, switching x and x' just swaps the two
// values of f. A symmetric operation therefore reads the same pair at
// 0 and 1. Several positions can switch together only on the SAME bit.
template <NodeType node>
tref complementary_arguments(tref n, bool keep_bound = false) {
	using tau = tree<node>;
	using level = path_sweep_level<node, false>;
	const auto& t = tau::get(n);
	if (!t.is(tau::bf) || !t.has_child()) return n;
	const auto& op = t[0];
	if (!(op.is(tau::bf_xor) || op.is(tau::bf_or) || op.is(tau::bf_and))
		|| op.children_size() != 2) return n;
	tref a = term_application<node>(op.first()), b = term_application<node>(op.second());
	if (!a || !b || !applied_variable<node>(a)) return n;
	const auto& kind = tau::get(a)[0].get_string();
	if ((kind != apply_bf && kind != apply_sbf && kind != apply_letters)
		|| tau::get(b)[0].get_string() != kind) return n;
	const size_t type = t.get_ba_type();
	if (!type || type == untyped_type_id<node>() || !function_syntax<node>::boolean_base(type))
		return n;
	auto l = call_arguments<node>(a), r = call_arguments<node>(b);
	if (l.size() != r.size() || !tau::subtree_equals(l[0], r[0])) return n;
	tref bit = nullptr;
	for (size_t i = 1; i < l.size(); ++i) {
		if (tau::subtree_equals(l[i], r[i])) continue;
		const auto u = level::canon(l[i]), v = level::canon(r[i]);
		if (u.flipped == v.flipped || !tau::subtree_equals(u.key, v.key)
			|| (bit && !tau::subtree_equals(bit, u.key))) return n;
		// Do not erase a read, a partial operation or a definition call.
		if (!bit && tau::get(u.key).find_top([keep_bound](tref x) {
			const auto& arg = tau::get(x);
			if (!arg.is(tau::bf)) return false;
			const auto& c = arg[0];
			if (c.is(tau::variable)) return !c.child_is(tau::var_name)
				|| (keep_bound && is_bound_var_name(c[0].get_string()));
			return !(c.is(tau::bf_t) || c.is(tau::bf_f) || c.is_ba_constant()
				|| (level::is_connective(c) && !level::is_binder(c)));
		})) return n;
		bit = u.key;
		l[i] = u.flipped ? tau::_1(type) : tau::_0(type);
		r[i] = v.flipped ? tau::_1(type) : tau::_0(type);
	}
	if (!bit) return n;
	return tau::get(t.value, tau::get(op.value, build_application<node>(kind, l, type),
		build_application<node>(kind, r, type)));
}

/// @p n with the applications in it as nodes of type @p to.
template <NodeType node>
tref applications_as(tref n, size_t to) {
	using tau = tree<node>;
	// A term normalized on its own need not reach formula elimination.
	// In a rule an actual argument can still be a missing read, and a
	// formula can still need the original translates for even_sums.
	const bool standalone = n && to == tau::application && tau::get(n).is(tau::bf);
	auto turn = [&](tref x) -> tref {
		const auto& t = tau::get(x);
		if (standalone && t.is(tau::bf)) return complementary_arguments<node>(x);
		if (t.is(to) || !is_application<node>(x)) return x;
		const trefs ch = t.get_children();
		return tau::get_raw(node(to, t.value.data, t.value.term,
			t.value.ba_type, t.value.ext), ch.data(), ch.size());
	};
	return post_order<node>(n).apply_unique(turn);
}

// ltl_aba_normalization.tmpl.h, before keep_quantified_values can
// introduce neighbouring reads and the delay moves them together.
template <NodeType node>
tref separate_table_rows(tref n);

} // namespace detail

template <NodeType node>
tref as_calls(tref n) {
	return detail::applications_as<node>(n, tree<node>::ref);
}

template <NodeType node>
tref as_applications(tref n) {
	const tref linked = constant_functions_as_elements<node>(
		detail::applications_as<node>(n, tree<node>::application));
	return detail::separate_table_rows<node>(functions_over_time_as_elements<node>(linked));
}

template <NodeType node>
tref constant_functions_as_elements(tref n) {
	using tau = tree<node>;
	if (!has_application<node>(n) || !tau::get(n).find_top(is_uconst<node>)) return n;
	return detail::rewrite_applications<node>(n, [](tref y, tref a) {
		tref f = applied_variable<node>(a);
		if (!f || !tau::get(f).child_is(tau::uconst_name)) return y;
		const auto& kind = tau::get(a)[0].get_string();
		if (kind != apply_bf && kind != apply_sbf) return y;
		const size_t type = tau::get(f).get_ba_type();
		if (!type || type == untyped_type_id<node>()
			|| !detail::function_syntax<node>::boolean_base(type)) return y;
		const trefs args = call_arguments<node>(a);
		return detail::table_at<node>(std::span(args).subspan(1), [&](const auto& bits) {
			// A corner is identified by the symbol and the argument bits,
			// never by the order of the calls or the time of a read.
			std::string name = tau::get(f)[0].get_string() + "(" + kind;
			for (bool bit : bits) name += bit ? '1' : '0';
			tref row = tau::get_typed(tau::bf, tau::build_variable(
				tau::get(tau::uconst_name, name + ")"), type), type);
			return kind == apply_bf ? row : detail::function_syntax<node>::bit_row(row, type);
		});
	});
}

template <NodeType node>
tref functions_over_time_as_elements(tref n) {
	if (!has_application<node>(n) || !tree<node>::get(n).find_top(
		is_temporal_quantifier<node>)) return n;
	size_t names = detail::last_name<node>(n);
	return detail::expand_functions<node>(n, names, true);
}

template <NodeType node>
trefs call_arguments(tref n) {
	using tau = tree<node>;
	trefs out;
	for (tref c : tau::get(n).children())
		if (tau::get(c).is(tau::ref_args))
			for (tref a : tau::get(c).children())
				out.push_back(tau::get(a).first());
	return out;
}

template <NodeType node>
tref plain_call_args(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!t.is(tau::ref) || !t.child_is(tau::sym)) return nullptr;
	tref args = nullptr;
	for (tref c : t.children()) {
		const auto& part = tau::get(c);
		if (part.is(tau::offsets) || part.is(tau::fp_fallback)) return nullptr;
		if (part.is(tau::ref_args)) args = c;
	}
	return args;
}

template <NodeType node>
const std::string* function_call_name(tref n) {
	using tau = tree<node>;
	const tref args = plain_call_args<node>(n);
	if (!args || !tau::get(args).has_child()) return nullptr;
	const auto& name = tau::get(n)[0].get_string();
	return name.starts_with('@') ? nullptr : &name;
}

template <NodeType node>
tref applied_variable(tref n) {
	using tau = tree<node>;
	const auto& call = tau::get(n);
	if (!call.child_is(tau::sym) || call[0].get_string() == apply_value)
		return nullptr;
	for (tref c : call.children()) {
		const auto& args = tau::get(c);
		if (!args.is(tau::ref_args) || !args.has_child()) continue;
		const auto& f = args[0][0];
		return f.is(tau::bf) && f.child_is(tau::variable) ? f.first() : nullptr;
	}
	return nullptr;
}

template <NodeType node>
bool has_application(tref n) {
	return n && tree<node>::get(n).find_top(
		is<node, tree<node>::application>) != nullptr;
}

namespace detail {

/// The first application whose variable satisfies @p matches.
template <NodeType node, typename Matches>
tref find_application(tref n, Matches matches) {
	return tree<node>::get(n).find_top([&](tref x) {
		if (!is_application<node>(x)) return false;
		tref f = applied_variable<node>(x);
		return f && matches(f);
	});
}

/// The first argument of an application is the function itself.
template <NodeType node>
size_t application_arity(tref a) { return tree<node>::get(a)[1].children_size() - 1; }

/// The variable that is the argument @p a of a call, a `ref_arg`, or nullptr.
template <NodeType node>
tref argument_variable(tref a) {
	using tau = tree<node>;
	const auto& t = tau::get(a);
	return t.child_is(tau::bf) && t[0].child_is(tau::variable)
		? t[0].first() : nullptr;
}

/// How a function is used: the name of its applications and their arity.
struct function_use { std::string apply; size_t arity = 0; };

/// The first use of the function @p v in @p n, which can be the quantifier that
/// binds it, outside the scope of any other with its name. Before inference only
/// the binder has its annotation, so the names are compared.
template <NodeType node>
std::optional<function_use> use_by_name(tref n, tref v) {
	using tau = tree<node>;
	auto is_v = [v](tref f) {
		return f && tau::get(f).has_child() && tau::get(v).has_child()
			&& tau::subtree_equals(tau::get(f).first(), tau::get(v).first()); };
	tref use = tau::get(n).find_top_until([&](tref x) {
		return is_application<node>(x) ? is_v(applied_variable<node>(x))
			: is_given_function<node>(x)
				&& is_v(argument_variable<node>(x)); }, [&](tref x) {
		return x != n && is_logical_or_functional_quant<node>(x)
			&& is_v(tau::get(x).first()); });
	if (!use) return {};
	const auto& t = tau::get(use);
	if (!t.is(tau::ref_arg)) return function_use{ t[0].get_string(),
		application_arity<node>(use) };
	return function_use{ t.value.data & 1 ? apply_sbf : apply_bf,
		static_cast<size_t>(t.value.data / 2) };
}

} // namespace detail

template <NodeType node>
tref application_of(tref n, tref v) {
	return detail::find_application<node>(n,
		[v](tref f) { return tree<node>::subtree_equals(f, v); });
}

template <NodeType node>
bool is_given_function(tref n) {
	using tau = tree<node>;
	return tau::get(n).is(tau::ref_arg) && tau::get(n).value.data;
}

template <NodeType node>
tref given_function(tref n, tref v) {
	using tau = tree<node>;
	return tau::get(n).find_top([v](tref x) {
		if (!is_given_function<node>(x)) return false;
		tref f = v ? detail::argument_variable<node>(x) : nullptr;
		return !v || (f && tau::subtree_equals(f, v)); });
}

template <NodeType node>
bool is_function_in(tref n, tref v) {
	return application_of<node>(n, v) || given_function<node>(n, v);
}

template <NodeType node>
std::string function_type(tref v, tref body) {
	using tau = tree<node>;
	const auto use = detail::use_by_name<node>(body, v);
	if (!use || use->apply == apply_letters) return use ? "sbf" : "";
	if (use->apply == apply_sbf) return "sbf[" + std::to_string(use->arity) + "]";
	std::string base;
	for (tref c : tau::get(v).children())
		if (tau::get(c).is(tau::typed)) base = TAU_TO_STR(c);
	const size_t type = tau::get(v).get_ba_type();
	if (base.empty() && type && type != untyped_type_id<node>())
		if (tref t = ba_types<node>::type_tree_or_null(type))
			base = TAU_TO_STR(t);
	while (!base.empty() && (base[0] == ':' || base[0] == ' ')) base.erase(0, 1);
	return "bf" + (base.empty() ? "" : "<" + base + ">") + function_arity(use->arity);
}

namespace detail {

/// The names applied outside a binder, one for each call.
template <NodeType node, typename Call, typename Binder>
trefs free_heads(tref n, Call call, Binder binder) {
	using tau = tree<node>;
	const auto name = function_syntax<node>::name_of;
	trefs out;
	std::vector<std::string> bound;
	std::function<void(tref)> read = [&](tref x) {
		const auto& t = tau::get(x);
		if (call(x)) if (tref f = applied_variable<node>(x)) {
			const auto key = name(f);
			if (!key.empty() && std::ranges::find(bound, key) == bound.end())
				out.push_back(f);
		}
		const bool binds = binder(x);
		if (binds) bound.push_back(name(t.first()));
		for (tref c : t.children()) read(c);
		if (binds) bound.pop_back();
	};
	read(n);
	return out;
}

} // namespace detail

template <NodeType node>
trefs free_functions(tref n) {
	return detail::free_heads<node>(n, is_application<node>,
		is_logical_or_functional_quant<node>);
}

template <NodeType node>
std::string unknown_algebra(tref v, tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(v);
	const std::string f = t.has_child() && t[0].is(tau::var_name)
		? t[0].get_string() : t.to_str();
	const auto use = n ? detail::use_by_name<node>(n, v) : std::nullopt;
	const size_t k = use ? use->arity : 1;
	// the type after the call can be written for any number of arguments, and
	// where no quantifier binds f
	std::string xs = "x1";
	for (size_t i = 2; i <= k && k <= 3; ++i) xs += ", x" + std::to_string(i);
	if (k > 3) xs += ", .., x" + std::to_string(k);
	return "the algebra of the function " + f + " is not known: write it after "
		"an application, as in " + f + "(" + xs + "):sbf, or where ex or all "
		"binds " + f + ", as in ex " + f + ":bf<sbf>" + function_arity(k);
}

template <NodeType node>
tref build_application(const std::string& name, const trefs& args, size_t type) {
	using tau = tree<node>;
	return tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref,
		tau::get(tau::application, tau::build_sym(name),
			tau::build_ref_args(args)), type), type);
}

template <NodeType node>
tref plain_products(tref n) {
	using tau = tree<node>;
	auto plain = [](tref x) -> tref {
		const auto& t = tau::get(x);
		return t.is(tau::bf_and) && t.value.data
			? tau::get_raw(t.value.replace_data(0), t.get_children().data(),
				t.children_size())
			: x;
	};
	return post_order<node>(n).apply_unique(plain);
}

template <NodeType node>
std::string no_boolean_algebra(tref n) {
	using tau = tree<node>;
	std::string wrong;
	tau::get(n).find_top([&wrong](tref x) {
		if (!is_application<node>(x)) return false;
		const trefs args = call_arguments<node>(x);
		if (args.empty()) return false;
		const size_t type = tau::get(args[0]).get_ba_type();
		if (type == untyped_type_id<node>()
			|| detail::function_syntax<node>::boolean_base(type)) return false;
		wrong = detail::function_syntax<node>::no_function_over(type);
		return true;
	});
	return wrong;
}

template <NodeType node>
std::string function_error(tref n) {
	using tau = tree<node>;
	if (tref call = detail::find_application<node>(n, [](tref f) {
		return tau::get(f).get_ba_type() == untyped_type_id<node>(); }))
			return unknown_algebra<node>(applied_variable<node>(call), n);
	return no_boolean_algebra<node>(n);
}

namespace detail {

/// Preserve the original node when all its children stay. While linking,
/// construction hooks must leave the spelling of the text alone.
template <NodeType node, bool Raw = true, typename Fn>
tref map_children(tref n, Fn&& fn, bool keep_first = false) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	trefs ch;
	bool same = true;
	for (tref c : t.children()) {
		ch.push_back(keep_first && ch.empty() ? c : fn(c));
		same = same && ch.back() == c;
	}
	if (same) return n;
	if constexpr (Raw) return tau::get_raw(t.value, ch.data(), ch.size());
	else return tau::get(t.value, ch);
}

/// @p n, before its functions are linked, with the name @p now in place of
/// @p old, of a variable or of what is applied, where it is not bound again.
template <NodeType node>
tref with_name(tref n, const std::string& old, const std::string& now) {
	using tau = tree<node>;
	using syntax = function_syntax<node>;
	const auto& t = tau::get(n);
	if (!t.has_child()) return n;
	if (t.is(tau::variable)) {
		if (syntax::name_of(n) != old) return n;
		trefs ch = t.get_children();
		ch.front() = tau::build_var_name(now);
		return tau::get_raw(t.value, ch.data(), ch.size());
	}
	if (is_logical_or_functional_quant<node>(n) && syntax::name_of(t.first()) == old)
		return n;
	auto rename = [&](tref c) { return with_name<node>(c, old, now); };
	if (const auto* f = syntax::local_call(n); f && *f == old)
		return map_children<node>(n, [&](tref c) {
			if (c != t.first()) return rename(c);
			return map_children<node>(c, [&](tref part) {
				return tau::get(part).is(tau::sym) ? tau::build_sym(now) : rename(part);
			});
		});
	return map_children<node>(n, rename);
}

template <NodeType node>
struct linker : function_syntax<node> {
	using function_syntax<node>::name_of;
	using function_syntax<node>::annotation;
	using function_syntax<node>::text;
	using function_syntax<node>::type_text;
	using function_syntax<node>::is_function_type;
	using function_syntax<node>::has_parameter;
	using tau = tree<node>;
	using dims_t = std::vector<size_t>; // bf<bf<B>[m->1]>[k->1]: k, m; 0 unknown

	/// What a name stands for in the scope being read.
	struct entry {
		std::string name;
		std::string apply{};   // the reserved name of its applications
		bool letters = false;  // an sbf, applied by its letters x1, x2, ...
		bool bits = false;     // coefficients 0 and 1: sbf[n], bf<sbf[n]>[k->1]
		bool open = false;     // a function whose dims nothing has said yet
		dims_t dims{};         // empty for an element
		size_t binder = 0;     // the binder's number (term_binders for fex, fall)
		bool element = false;  // known to be an element
		tref type = nullptr;   // the type written where it is bound
		tref base = nullptr;   // of a function: its algebra, when written
		bool free = false;
		bool constant = false;
		tref typed = nullptr;  // its type on each application, when it is known
		tref bound = nullptr;  // of a function of fex or fall: what binds it

		// An application alone says nothing about the coefficients.
		bool needs_kind(bool restricted) const {
			return !type && !element && (dims.empty() || (restricted && !bits));
		}
	};
	// A resolved call keeps its entry while an argument opens a nested scope.
	std::deque<entry> scope;
	// Evidence survives a reading, keyed by binder, never by spelling.
	// An application says how many arguments, but nothing about coefficients.
	struct inferred {
		dims_t dims;
		tref base = nullptr;
		bool bits = false;
	};
	std::map<size_t, inferred> found;
	bool changed = false;
	std::optional<std::string> error;
	size_t binders = 0, tuples = 0;
	// The scope of a fex or fall is opened more than once in a reading. It has
	// one number, above those of the quantifiers, wherever the same term stands
	// under the same binder.
	std::map<std::pair<size_t, tref>, size_t> term_binders;

	/// A free name used as a function.
	struct asked_name {
		std::string name;
		size_t binder = 0;   // counts down, apart from those of the quantifiers
		tref type = nullptr; // the type written on a use of it
	};
	// One list for each expression in the text. What an atom says of a
	// name is known in the next reading only, so they are kept (link_functions)
	std::vector<std::vector<asked_name>> asked_names;
	size_t arguments = 0, next_asked = std::numeric_limits<size_t>::max();
	std::vector<asked_name>* asks = nullptr;
	tref option = nullptr;                   // the type that its option names
	/// What a definition takes in one place.
	struct parameter {
		size_t kind = 0;     // of a function (function_kind), 0 of an element
		tref base = nullptr; // the algebra of a function or the type of an
		                     // element, when the head says it
		bool said() const { return kind || base; }
	};
	/// One case of a definition, and what it takes in each place.
	struct definition_case {
		decltype(get_indexed_sig<node>(nullptr)) sig;
		tref head;
		std::vector<parameter> takes;
		size_t statement = 0; // one-based in the current specification
	};
	struct parameter_types {
		std::vector<parameter> all;
		trefs by, base_by;
		std::optional<std::string> why;
	};
	/// The definitions here, as a call finds them (find_called, cases_taken).
	using table = definition_table<node, definition_case, parameter_types>;
	using definition_family = typename table::family;
	table defined;
	/// A function whose number of arguments only the body of the definition says.
	static constexpr size_t some_function = 1;
	bool defined_name(const std::string& name) const {
		const size_t id = dict(name);
		auto it = defined.families.lower_bound({ id, 0, 0 });
		return it != defined.families.end() && it->first.name == id;
	}

	void fail(const std::string& what) { if (!error) error = what; }

	const entry* lookup(const std::string& name) const {
		for (auto it = scope.rbegin(); it != scope.rend(); ++it)
			if (it->name == name) return &*it;
		return nullptr;
	}
	static tref rebuilt(tref n, const trefs& ch) {
		const auto& t = tau::get(n);
		if (std::ranges::equal(t.get_children(), ch)) return n;
		return tau::get_raw(t.value, ch.data(), ch.size());
	}

	// --- types --------------------------------------------------------------------

	/// `bf...` or `sbf[n]` read into dims and base, nullptr when none is
	/// written; @p bits: with coefficients 0 and 1.
	void read_bf(tref type, dims_t& dims, tref& base, bool& bits) {
		auto [n, inner] = this->type_parts(type);
		if (n == 0) fail("the type " + type_text(type) + " is a function "
			"of no arguments: write the type of the element");
		dims.push_back(n.value_or(0));
		if (tau::get(type).get_string() == "sbf") {
			bits = true;
			base = tau::get(node(tau::type, dict("sbf")));
		}
		else if (inner && is_function_type(inner))
			read_bf(inner, dims, base, bits);
		else base = inner;
	}

	void infer(size_t binder, const dims_t& d, tref base = nullptr, bool bits = false) {
		auto& f = found[binder];
		if (!d.empty() && f.dims.empty()) { f.dims = d; changed = true; }
		if (base && !f.base) { f.base = base; changed = true; }
		if (bits && !f.bits) { f.bits = true; changed = true; }
	}
	/// Not when both are written and differ.
	static bool same_base(tref a, tref b) {
		return !a || !b || type_text(a) == type_text(b); }

	/// The type @p type is written on a use of @p e: an error when it is not
	/// the one that e is bound with. It can say what the binder leaves out.
	void check_use(const entry& e, tref type) {
		bool same = false;
		if (is_function_type(type)) {
			dims_t d;
			tref base = nullptr;
			bool bits = false;
			read_bf(type, d, base, bits);
			if (((!bits && e.open) || e.needs_kind(bits))
				&& std::ranges::find(d, size_t(0)) == d.end())
			{
				infer(e.binder, d, base, bits);
				return;
			}
			// a number left out is the one of the binder
			same = !e.letters && d.size() == e.dims.size()
				&& bits == e.bits && same_base(base, e.base);
			for (size_t i = 0; same && i < d.size(); ++i)
				same = !d[i] || d[i] == e.dims[i];
			if (same && !e.base && base) infer(e.binder, {}, base);
		} else same = e.dims.empty() || (e.letters
			&& tau::get(type).get_string() == "sbf");
		if (!same && e.free) fail(e.name + " is written with the type "
			+ type_text(type) + ", but " + (e.type ? "also with the type "
				+ type_text(e.type) : "is a function of type "
				+ shape(e.dims)));
		else if (!same) fail(e.name + " is bound " + (e.type ? "with the type "
				+ type_text(e.type) : !e.dims.empty() ? "as a function of type "
				+ shape(e.dims) : "without a type")
			+ ", but is written with the type " + type_text(type)
			+ (e.type ? "" : ": write it where it is bound"));
	}

	/// Is the type sbf of an element, which is applied by its letters, written
	/// on the variable @p v?
	static bool is_sbf(tref v) {
		const tref type = annotation(v);
		return type && tau::get(type).get_string() == "sbf"
			&& !has_parameter(type);
	}
	/// A parenthesized sbf name touching its argument is parsed as an
	/// adjacent product. An explicit & never has this mark.
	static tref applied_element(const tau& c) {
		if (!c.is(tau::bf_and) || !(c.value.data & adjacent_product)
			|| !c[0].child_is(tau::variable)) return nullptr;
		const tref v = c[0].first();
		return is_sbf(v) ? v : nullptr;
	}
	/// The variable with its type in the typed call @p c, a:sbf(s, t), or nullptr.
	static tref typed_name(const tau& c) {
		return c.is(tau::bf_ref) && c.children_size() > 1
			&& c[1].is(tau::variable) ? c.second() : nullptr;
	}
	/// What every stream of type sbf is where it is applied. It has no name,
	/// and each use of it counts its own arguments.
	static const entry& applied_stream() {
		static const entry e{ .name = "", .apply = apply_letters,
			.letters = true, .dims = { 1 } };
		return e;
	}

	// Decoding a function type once also keeps its entry alive while
	// read_call descends into arguments of other types.
	std::map<tref, entry> table_types;
	const entry* stream_table(tref v, bool applied = false) {
		const auto& t = tau::get(v);
		tref type = t.is(tau::typed) ? t.first()
			: t.child_is(tau::io_var) ? annotation(v) : nullptr;
		if (!type) return nullptr;
		const bool table = is_function_type(type);
		if (!table && !applied) return nullptr;
		auto [it, fresh] = table_types.try_emplace(type);
		entry& e = it->second;
		if (!fresh) return e.base ? &e : nullptr;
		e.type = type;
		if (table) read_bf(type, e.dims, e.base, e.bits);
		else e.element = true, e.base = type;
		if (!e.base || std::ranges::contains(e.dims, size_t(0))) {
			fail("write the algebra and arity of each stream table, "
				"as in o1[t]:bf<sbf>[1->1](x)");
			e.base = nullptr;
			return nullptr;
		}
		const auto& algebra = tau::get(e.base).get_string();
		e.typed = tau::get(tau::typed, e.base);
		const size_t id = get_ba_type_id<node>(e.typed);
		if (algebra == "int" || algebra == "float"
			|| !this->boolean_base(id)) {
			if (table) fail("a stream table needs a Boolean algebra, as in bf<sbf>[1->1]");
			e.base = nullptr;
			return nullptr;
		}
		return &e;
	}
	static std::string stream_row(const std::vector<bool>& bits) {
		std::string name = "b";
		for (bool bit : bits) name += bit ? '1' : '0';
		return name;
	}
	// A declared wire still lists every row in point order.
	static std::string stream_row(const point& p) { return stream_row(p.bits); }
	tref stream_at(tref v, const entry& e, const trefs& z) {
		const auto& io = tau::get(v)[0];
		trefs parts = io.get_children();
		tref value = detail::table_at<node>(z, [&](const auto& bits) {
			poll_limits();
			parts[0] = tau::build_var_name(io[0].get_string() + "." + stream_row(bits));
			tref row = tau::get(tau::bf, tau::get(tau::variable,
				tau::get(io.value, parts), e.typed));
			if (e.bits) row = this->bit_row(row);
			return at(row, {}, {});
		}, stream_choice);
		// The fixed address bits give factors of one. Keep each such
		// factor until inference has checked its written type.
		for (tref x : z) {
			if (tau::get(x).equals_0()) x = tau::get(tau::bf, tau::get(tau::bf_neg, x));
			else if (!tau::get(x).equals_1()) continue;
			value = operator_term<node>::op(tau::bf_and, x, value);
		}
		return value;
	}

	/// How many arguments `name(...)` is called with where @p name is not
	/// bound again. Each use can project a different number of letters
	/// of the same element. at_letters fills the omitted positions.
	void calls(tref n, const std::string& name, std::optional<size_t>& k,
		bool projections = false)
	{
		trefs todo{ n };
		while (!todo.empty()) {
			tref x = todo.back();
			todo.pop_back();
			const auto& t = tau::get(x);
			if (is_logical_or_functional_quant<node>(x)
				&& name_of(t.first()) == name) continue;
			const tref element = applied_element(t);
			const auto* f = this->local_call(x);
			if (element ? name_of(element) == name : f && *f == name) {
				const size_t a = element ? 1 : get_rr_sig<node>(t.first()).arg_arity;
				if (k && *k != a && (!projections || !a || !*k))
					fail(name + " is applied to "
					+ std::to_string(*k) + " and to " + std::to_string(a)
					+ " arguments");
				k = std::max(k.value_or(0), a);
			}
			for (tref c : t.children()) todo.push_back(c);
		}
	}

	/// Reads the variable @p v, bound over @p body, as a function when it is
	/// one, and returns it with the type of its base algebra.
	tref enter(tref v, tref body, entry& e) {
		tref type = annotation(v);
		e.type = type;
		// An application can only mean letter substitution where the
		// binder already says it binds an element, even without a type.
		const bool sbf = type ? tau::get(type).get_string() == "sbf"
			&& !has_parameter(type) : e.element;
		if (!sbf && (e.element || (type && !is_function_type(type)))) {
			e.element = true;
			return v;
		}
		std::optional<size_t> k;
		calls(body, e.name, k, sbf);
		auto& dims = e.dims;
		tref base = nullptr;
		auto known = found.find(e.binder);
		if (type && is_function_type(type)) read_bf(type, dims, base, e.bits);
		else if (sbf && !k) { e.element = true; return v; }
		else if (sbf) {
			dims = { *k };
			e.letters = true;
		}
		else if (known != found.end() && !known->second.dims.empty())
			dims = known->second.dims;
		else if (k) dims = { *k };
		else return v;
		if (dims[0] == 0 && k) dims[0] = *k;
		if (known != found.end()) {
			const inferred& f = known->second;
			if (!base) base = f.base;
			if (!type) e.bits = f.bits;
			if (f.dims.size() == dims.size())
				for (size_t i = 0; i < dims.size(); ++i)
					if (!dims[i]) dims[i] = f.dims[i];
		}
		if (std::ranges::find(dims, size_t(0)) != dims.end()) {
			e.open = true; // an atom can still say it: see variable_at
			fail(k && *k == 0 ? e.name + "() has no arguments: write the element "
				+ e.name
				: "the number of arguments of " + e.name + " is not known: write "
				+ (dims.size() > 1 ? "it for each level, as in bf<bf<sbf>[1->1]>[1->1]"
					: "it, as in " + e.name + ":bf[2->1]"));
			dims.assign(dims.size(), 1);
		}
		if (k && *k != dims[0]) fail(e.name + " takes " + std::to_string(dims[0])
			+ " argument(s), but is applied to " + std::to_string(*k));
		e.apply = e.letters ? apply_letters : e.bits ? apply_sbf : apply_bf;
		// the variable keeps the type of its base algebra
		if (e.letters) base = tau::get(node(tau::type, dict("sbf")));
		e.base = base;
		trefs ch{ tau::get(v).first() };
		if (base) ch.push_back(tau::get(tau::typed, base));
		if (e.letters && !type) e.typed = ch.back();
		return tau::get_raw(tau::get(v).value, ch.data(), ch.size());
	}

	// --- terms ---------------------------------------------------------------------

	static size_t points(const dims_t& d) {
		size_t n = 0;
		for (size_t k : d) n += k;
		return n;
	}
	static std::string shape(const dims_t& d) {
		std::string s;
		for (auto i = d.rbegin(); i != d.rend(); ++i)
			s = (s.empty() ? "bf" : "bf<" + s + ">") + function_arity(*i);
		return s;
	}
	/// Does the name with the entry @p e take arguments? This one place answers it
	/// for a(0), a:sbf(0), (a:sbf)(0) and a:sbf(0,1), and gives the error where it
	/// takes none. @p typed is the name
	/// with the type written where it is applied, or nullptr.
	bool takes_arguments(const entry* e, tref typed) {
		if (typed) {
			tref type = annotation(typed);
			if (!is_function_type(type) && !is_sbf(typed)
				&& (e || !defined_name(name_of(typed))))
				fail(text(typed) + " is an element, applied to arguments");
			else if (!e) fail(no_function(typed));
			else if (!e->name.empty()) check_use(*e, type);
		}
		if (!e || e->open) return false;
		if (e->dims.empty())
			fail(e->name + " is an element here" + (e->type ? " of type "
				+ type_text(e->type) : "") + ", but it is applied to arguments: a "
				"function " + (e->free ? "has" : "is bound by ex or all, with")
				+ " a type as in " + e->name + ":bf<sbf>[1->1]");
		return !e->dims.empty();
	}
	/// A bf_ref is a value of an operator (including composition), a
	/// function application or an ordinary call. A bound element shadows
	/// even a definition with the same name.
	struct call_info {
		const entry* fn = nullptr;
		std::optional<operator_term<node>> op{};
		dims_t dims{};
	};
	// A tuple asks for each child's shape both to recognize composition
	// and to choose its points. Read it once, also when writing the value.
	std::unordered_map<tref, call_info> resolved;
	const call_info& read_call(const tau& c) {
		if (auto it = resolved.find(c.get()); it != resolved.end()) return it->second;
		call_info call = resolve_call(c);
		if (call.op) call.dims = call.op->type(*this);
		else if (call.fn && !call.fn->dims.empty())
			call.dims.assign(call.fn->dims.begin() + 1, call.fn->dims.end());
		return resolved.emplace(c.get(), std::move(call)).first->second;
	}
	call_info resolve_call(const tau& c) {
		if (auto f = operator_term<node>::read(c.get())) return { nullptr, std::move(f) };
		const tref written = plain_call_args<node>(c.first());
		if (!written) return {};
		const tref typed = typed_name(c);
		const bool stream = typed && this->stream_call(c);
		const entry* e = stream ? (is_sbf(typed) ? &applied_stream() : stream_table(typed, true))
			: lookup(c[0][0].get_string());
		if (e && e->element && e->type && e->dims.empty() && tau::get(written).has_child()
			&& this->boolean_base(this->type_id(e->type))) {
			if (typed) check_use(*e, annotation(typed));
			return { e };
		}
		if (!takes_arguments(e, typed)) return {};
		if (stream || e->dims.size() != 1) return { e };
		trefs args = call_arguments<node>(c.first());
		const size_t k = args.size();
		if (k != e->dims[0] || std::ranges::none_of(args, [this](tref a) {
			return !type_of(a).empty(); })) return { e };
		args.insert(args.begin(), function_term(*e, c.get_ba_type()));
		return { nullptr, operator_term<node>{ .kind = term_tuple, .k = k,
			.args = std::move(args) } };
	}

	/// The function type the term t has where a function stands in it outside
	/// all arguments; empty for a term over elements.
	dims_t type_of(tref t) {
		const auto& b = tau::get(t);
		if (!b.is(tau::bf) || !b.has_child()) return {};
		const auto& c = b[0];
		if (c.is(tau::variable)) {
			if (const entry* table = stream_table(c.get())) return table->dims;
			const entry* e = lookup(name_of(c.get()));
			return e && !e->letters && !e->open ? e->dims : dims_t{};
		}
		if (c.is(tau::bf_ref)) return read_call(c).dims;
		if (c.is(tau::bf_and) && c.value.data) {
			const dims_t s = type_of(c.second()), f = applied_term(c, s);
			return f.empty() ? s : dims_t(f.begin() + 1, f.end());
		}
		return in_term(c, [&] { return common_type(t, c); });
	}
	/// The common function type of the operands of a term or comparison.
	dims_t common_type(tref t, const tau& c) {
		dims_t out;
		for (tref x : c.children()) {
			dims_t d = type_of(x);
			if (d.empty()) continue;
			if (!out.empty() && out != d) fail("functions of different types, "
				+ shape(out) + " and " + shape(d) + ", in " + text(t));
			out = std::move(d);
		}
		return out;
	}
	/// Opens the scope of a `fall x` or `fex x`, whose x is an element unless
	/// it is bound with a type of functions.
	auto in_term(const tau& c, const auto& read) {
		if (!is_functional_quantifier<node>(c.get())) return read();
		const tref type = annotation(c.first());
		const size_t around = scope.empty() ? 0 : scope.back().binder,
			next = std::numeric_limits<size_t>::max() / 2 + term_binders.size();
		entry e{ .name = name_of(c.first()),
			.binder = term_binders.try_emplace({ around, c.get() }, next)
				.first->second,
			.element = !type || !is_function_type(type) };
		if (!e.name.empty())
			if (tref v = enter(c.first(), c.second(), e);
				!e.element && !e.letters) e.bound = v;
		return in_scope(std::move(e), read);
	}
	auto in_scope(entry e, const auto& read) {
		auto outer = std::exchange(resolved, {});
		scope.push_back(std::move(e));
		auto out = read();
		scope.pop_back();
		resolved = std::move(outer);
		return out;
	}

	/// The type of the first factor of the product @p c where that is a function
	/// and the second, in a parenthesis right after it, its argument: (f)(0),
	/// (f | g)(0), f(0)(0). Empty for any other term.
	dims_t applied_term(const tau& c, const dims_t& second) {
		const dims_t f = type_of(c.first());
		// Only adjacency to an element can supply a missing arity. Two
		// functions of the same type still form a product.
		if (f.empty() && second.empty() && (c.value.data & adjacent_product)
			&& c[0].child_is(tau::variable))
			if (const entry* e = lookup(name_of(c[0].first()));
				e && e->open && e->dims.size() == 1) infer(e->binder, { 1 });
		return f == second ? dims_t{} : f;
	}
	dims_t applied_term(const tau& c) {
		return c.is(tau::bf_and) && c.value.data
			? applied_term(c, type_of(c.second())) : dims_t{};
	}
	/// @p typed is the type written after the call, or nullptr.
	static tref apply(const std::string& name, const trefs& args,
		tref typed = nullptr)
	{
		trefs ch{ tau::build_sym(name), tau::build_ref_args(args) };
		if (typed) ch.push_back(typed);
		return tau::get(tau::bf, tau::get(tau::bf_ref,
			tau::get(tau::application, ch)));
	}
	/// The function @p e as the first argument of its applications.
	static tref function_term(const entry& e, size_t result = 0) {
		trefs ch{ e.constant ? tau::get(tau::uconst_name,
			e.name.substr(1, e.name.size() - 2)) : tau::build_var_name(e.name) };
		if (e.typed) ch.push_back(e.typed);
		// A call in a stored formula can already have an algebra. Its
		// enclosing operation keeps its type when solve links the call.
		else if (result)
			if (tref base = ba_types<node>::type_tree_or_null(result))
				ch.push_back(base);
		return tau::get(tau::bf, tau::get(tau::variable, ch));
	}

	/// A missing argument of an element stands for its own letter.
	static tref at_letters(const entry& e, trefs args, tref typed = nullptr) {
		while (args.size() <= e.dims.front())
			args.push_back(tau::get(tau::bf, tau::get(tau::ba_constant,
				tau::get(tau::source, "x" + std::to_string(args.size())),
				tau::get(tau::typed, tau::get(node(tau::type, dict("sbf")))))));
		return apply(e.apply, args, typed);
	}

	/// The term t at the point @p z, for a term of function type @p d; both
	/// are empty for a term over elements.
	tref at(tref t, const dims_t& d, const trefs& z) {
		const auto& b = tau::get(t);
		if (!b.is(tau::bf) || !b.has_child()) return rec(t);
		const auto& c = b[0];
		if (c.is(tau::variable)) return variable_at(t, c.get(), d, z);
		if (c.is(tau::capture) && !d.empty()) {
			fail(text(t) + " is an element, compared with a function of type "
				+ shape(d));
			return t;
		}
		// Keep the arguments until resolve_values, even for 0 and 1
		// and for the constant a definition will give.
		auto constant = [&](tref value, const char* kind) {
			if (d.empty()) return value;
			trefs args{ value };
			args.insert(args.end(), z.begin(), z.end());
			return apply(kind, args);
		};
		if (c.is(tau::ba_constant)) return constant(t, apply_bf);
		if (c.is(tau::bf_f) || c.is(tau::bf_t)) return constant(t, apply_value);
		if (c.is(tau::bf_ref)) {
			const auto& [e, op, is] = read_call(c);
			if (op) {
				if (is != d) {
					fail(is.empty() ? "an element stands where a function of "
							"type " + shape(d) + " does"
						: "the value of an operator is a function of type "
							+ shape(is) + ", not " + (d.empty() ? "an element"
								: "one of type " + shape(d)));
					return t;
				}
				return op->at(*this, z);
			}
			if (!e) return constant(rebuilt(t, { rec(c.get()) }), apply_value);
			const entry& f = *e;
			const dims_t& inner = is;
			if (inner != d) {
				fail(d.empty()
					? f.name + "(...) is a function of type " + shape(inner)
						+ ", not an element, in " + text(t)
					: text(t) + " is " + (inner.empty() ? "an element"
						: "of type " + shape(inner)) + ", compared with a "
						"function of type " + shape(d));
				return t;
			}
			const trefs given = call_arguments<node>(c.first());
			trefs args{ f.name.empty() ? tau::get(tau::bf, typed_name(c))
				: function_term(f, c.get_ba_type()) };
			for (tref a : given) {
				check_argument(f, a);
				const dims_t got = type_of(a);
				if (!got.empty() && got != inner) {
					fail("the argument " + text(a) + " is a function of type "
						+ shape(got) + ", not "
						+ (inner.empty() ? "an element" : shape(inner))
						+ ", in " + text(t));
					return t;
				}
				args.push_back(at(a, inner, z));
			}
			args.insert(args.end(), z.begin(), z.end());
			tref typed = nullptr;
			for (tref x : tau::get(c.first()).children())
				if (tau::get(x).is(tau::typed)) typed = x;
			if (f.dims.empty()) {
				if (typed && !same_base(tau::get(typed).first(), f.type))
					fail(text(t) + " does not match the element type " + type_text(f.type));
				if (tref v = typed_name(c)) args[0] = tau::get(tau::bf, v);
				return this->element_at(args[0], std::span(args).subspan(1));
			}
			if (f.name.empty() && !f.letters) {
				if (given.size() != f.dims.front() || (typed
					&& !same_base(tau::get(typed).first(), f.base))) {
					fail(text(t) + " does not match the stream type " + type_text(f.type));
					return t;
				}
				args.erase(args.begin());
				return stream_at(typed_name(c), f, args);
			}
			return f.letters ? at_letters(f, std::move(args), typed)
				: apply(f.apply, args, typed);
		}
		// a product written like an application of its first factor
		if (c.is(tau::bf_and) && c.value.data) {
			if (tref v = applied_element(c))
				return !tau::get(v).child_is(tau::var_name)
					|| takes_arguments(lookup(name_of(v)), v)
						? applied_at(t, { 1 }, d, z) : t;
			const dims_t f = applied_term(c);
			if (const entry* e = sbf_in<sbf_kind::letters>(c.first())) {
				fail(e->name + " is an element that is also applied, so a "
					"parenthesis after it can hold its argument or a factor: "
					"write " + e->name + ":sbf(0) to apply it, and & for a product");
				return t;
			}
			if (!f.empty() && !(c.value.data & adjacent_product)) {
				fail("a function is applied without a space before the "
					"parenthesis, as in f(0): with the space it is a product, "
					"which is written with & here");
				return t;
			}
			if (!f.empty()) return applied_at(t, f, d, z);
		}
		if (tref apart = binder_apart(t, z); apart != t) return at(apart, d, z);
		tref value = in_term(c, [&] {
			return map_children<node>(c.get(), [&](tref x) {
				if (tau::get(x).is(tau::bf)) return at(x, d, z);
				return is_functional_quantifier<node>(c.get())
					&& scope.back().bound ? scope.back().bound : x; });
		});
		return rebuilt(t, { value });
	}
	/// The term @p t, a `fall x u` or `fex x u` whose variable has a name that one
	/// of the arguments @p z uses, with another name for it; any other term as it
	/// is. The arguments go into u, and theirs is another x: in (fex x f)(x) the
	/// second one is not bound.
	tref binder_apart(tref t, const trefs& z) {
		const auto& c = tau::get(t)[0];
		if (z.empty() || !is_functional_quantifier<node>(c.get())) return t;
		const std::string x = name_of(c.first());
		auto uses = [](tref n, const std::string& name) {
			return tau::get(n).find_top([&](tref v) {
				return function_syntax<node>::used_name(v) == name; }) != nullptr; };
		auto in_arguments = [&](const std::string& name) {
			return std::ranges::any_of(z, [&](tref a) {
				return uses(a, name); }); };
		if (x.empty() || !in_arguments(x)) return t;
		std::string now;
		do now = x + "@" + std::to_string(++tuples);
		while (in_arguments(now) || uses(t, now));
		return rebuilt(t, { rebuilt(c.get(), {
			with_name<node>(c.first(), x, now),
			with_name<node>(c.second(), x, now) }) });
	}
	/// Outside arguments, look for an sbf applied elsewhere (letters), or
	/// a function over sbf[n] after @p used levels of application (bits).
	enum class sbf_kind { letters, bits };
	template <sbf_kind What>
	const entry* sbf_in(tref t, size_t used = 0) {
		const auto& b = tau::get(t);
		if (!b.is(tau::bf) || !b.has_child()) return nullptr;
		const auto& c = b[0];
		const bool call = c.is(tau::bf_ref);
		if (call || c.is(tau::variable)) {
			if (call && What == sbf_kind::letters) return nullptr;
			const entry* e = call ? read_call(c).fn : lookup(name_of(c.get()));
			if constexpr (What == sbf_kind::letters) return e && e->letters ? e : nullptr;
			return e && e->bits && e->dims.size() > used + (call ? 2 : 1) ? e : nullptr;
		}
		if constexpr (What == sbf_kind::bits) {
			if (!applied_term(c).empty()) return sbf_in<What>(c.first(), used + 1);
		} else if (applied_element(c)) return nullptr; // a call too
		// Read calls below a term binder in its own scope. Only an
		// enclosing entry may be returned out of that scope.
		return in_term(c, [&]() -> const entry* {
			for (tref x : c.children())
				if (const entry* e = sbf_in<What>(x, used);
					e && (!is_functional_quantifier<node>(c.get()) || e != &scope.back()))
						return e;
			return nullptr;
		});
	}
	/// The arguments of a function over sbf[n] are elements of it, which are
	/// functions with the values 0 and 1 at the arguments 0 and 1.
	void check_argument(const entry& f, tref a) {
		if (!f.bits || f.dims.size() < 2 || in_bits(a, f.dims.back())) return;
		fail("the argument " + text(a) + " of " + f.name + " is not known to be "
			"of type sbf[" + std::to_string(f.dims.back()) + "], the algebra of "
			+ f.name);
	}
	/// Is the term @p t built from elements of sbf[n] only?
	bool in_bits(tref t, size_t n) {
		const auto& b = tau::get(t);
		if (!b.is(tau::bf) || !b.has_child()) return true;
		const auto& c = b[0];
		if (c.is(tau::variable)) {
			if (const entry* table = stream_table(c.get())) return table->bits;
			const entry* e = lookup(name_of(c.get()));
			return e && e->bits;
		}
		if (c.is(tau::bf_ref)) {
			const auto& call = read_call(c);
			return call.op ? call.op->in_bits(*this) : call.fn && call.fn->bits;
		}
		if (c.is(tau::ba_constant)) {
			// the letters of the constant are x1 .. xn
			return c.child_is(tau::source) && scan_letters(c[0].get_string(),
				[n](size_t x) { return x && x <= n; });
		}
		return in_term(c, [&] {
			for (tref x : c.children()) if (!in_bits(x, n)) return false;
			return true;
		});
	}
	/// The product @p t, whose first factor is a function of type @p f, as the
	/// application that it is: the function at the second factor and at z.
	tref applied_at(tref t, const dims_t& f, const dims_t& d, const trefs& z) {
		const auto& c = tau::get(t)[0];
		const size_t complements = c.value.data / outer_complement;
		tref a = c.second();
		for (size_t i = 0; i < complements; ++i) a = tau::get(a)[0].first();
		const dims_t inner(f.begin() + 1, f.end()), got = type_of(a);
		if (f[0] != 1) fail(text(c.first()) + " takes " + std::to_string(f[0])
			+ " arguments, but is applied to 1");
		else if (inner != d) fail(text(t) + (inner.empty() ? " is an element"
			: " is a function of type " + shape(inner)) + ", not "
			+ (d.empty() ? "an element" : "a function of type " + shape(d)));
		else if (!got.empty() && got != inner) fail("the argument in " + text(t)
			+ " is a function of type " + shape(got) + ", not "
			+ (inner.empty() ? "an element" : shape(inner)));
		else {
			// as in f(a): (f)(a) asks no less of a
			if (const entry* e = sbf_in<sbf_kind::bits>(c.first()))
				check_argument(entry(*e), a);
			trefs args{ at(a, inner, z) };
			args.insert(args.end(), z.begin(), z.end());
			tref value;
			if (tref v = applied_element(c)) {
				const entry* e = lookup(name_of(v));
				value = e && e->letters
					? at_letters(*e, { function_term(*e), args.front() })
					: apply(apply_letters, { c.first(), args.front() });
			} else value = at(c.first(), f, args);
			for (size_t i = 0; i < complements; ++i)
				value = tau::get(tau::bf, tau::get(tau::bf_neg, value));
			return value;
		}
		return t;
	}
	tref variable_at(tref t, tref v, const dims_t& d, const trefs& z) {
		if (const entry* f = stream_table(v)) {
			if (f->dims == d && points(d) == z.size()) return stream_at(v, *f, z);
			fail(text(v) + " is a function. Apply it to its arguments "
				"or compare it with a function of type " + type_text(f->type));
			return t;
		}
		const std::string name = name_of(v);
		const entry* e = name.empty() ? nullptr : lookup(name);
		if (tref type = annotation(v); e && type) check_use(*e, type);
		else if (type && is_function_type(type)) {
			fail(no_function(v));
			return t;
		}
		if (e && e->letters && d.empty())
			return at_letters(*e, { function_term(*e) });
		if (e && e->open) { // without a call; enter has the error
			if (!d.empty()) infer(e->binder, d);
			return t;
		}
		if (e && !e->dims.empty() && !e->letters) {
			if (e->dims != d) {
				fail(d.empty() ? "the function " + name + " stands where an "
						"element does. A function is applied, as in " + name
						+ "(0), compared with a function, or given to a "
						"definition that takes one"
					: name + " is of type " + shape(e->dims) + ", not " + shape(d));
				return t;
			}
			trefs args{ function_term(*e) };
			args.insert(args.end(), z.begin(), z.end());
			return apply(e->apply, args);
		}
		if (d.empty()) return t;
		// compared with a function: a name without a type is one as well
		if (name.empty() || annotation(v) || (e && (e->element || e->letters))) {
			fail(text(v) + " is an element, " + (z.empty() ? "given where a "
				"definition takes" : "compared with") + " a function of type "
				+ shape(d));
			return t;
		}
		if (e) infer(e->binder, d);
		else if (defined_name(name)) fail(has_definition(name));
		else if (asks) infer(ask(name, nullptr).binder, d);
		return t;
	}

	// --- definitions --------------------------------------------------------------

	static size_t kind_of(const entry& e) {
		return function_kind(points(e.dims), e.bits); }
	static std::string parameter_type(const parameter& p) {
		const size_t k = p.kind / 2;
		return p.kind & 1 ? "sbf[" + std::to_string(k) + "]" : "bf"
			+ (p.base ? "<" + type_text(p.base) + ">" : "") + function_arity(k);
	}
	static std::string kind_text(const parameter& p) {
		return !p.kind ? "an element" + (p.base ? " of type " + type_text(p.base) : "")
			: p.kind == some_function ? "a function"
			: "a function of type " + parameter_type(p);
	}
	/// What one case adds to the types of its definition. The arity and
	/// the algebra can come from different heads.
	static void together(parameter_types& types, const definition_case& c) {
		auto& [all, by, base_by, why] = types;
		all.resize(c.takes.size());
		by.resize(all.size());
		base_by.resize(all.size());
		for (size_t i = 0; i < all.size(); ++i) {
			parameter& a = all[i];
			const parameter& b = c.takes[i];
			if (!b.said()) continue;
			const bool different_kind = a.said() && a.kind != b.kind && (!a.kind || !b.kind
				|| (a.kind != some_function && b.kind != some_function));
			if (different_kind || (a.kind && !same_base(a.base, b.base))) {
				if (!why) why = "a definition has one type, but argument "
					+ std::to_string(i + 1) + " is " + kind_text(a) + " in "
					+ text(different_kind ? by[i] : base_by[i]) + " and " + kind_text(b)
					+ " in " + text(c.head);
				continue;
			}
			if (!a.said() || a.kind == some_function) {
				a.kind = b.kind;
				by[i] = c.head;
			}
			if (!a.base && b.base) {
				a.base = b.base;
				base_by[i] = c.head;
			}
		}
	}
	/// Each new case contributes once. A replacement invalidates the
	/// summary, which is needed next when the family grows or is used.
	void check_agrees(definition_family& family, bool block = false) {
		// Check the first head of a block against those beside it, in the
		// same order whether or not a command has asked for this family.
		if (block) {
			family.types = {};
			for (size_t i = family.cases.size(); i-- > 0; )
				together(family.types, family.cases[i]);
			family.checked = family.cases.size();
		} else while (family.checked < family.cases.size())
			together(family.types, family.cases[family.checked++]);
		if (family.types.why) fail(*family.types.why);
	}
	/// The definition of the head @p head, linked or as written, and whether no case had
	/// its indexes before. No definition for a head without a name.
	std::pair<definition_family*, bool> define(tref head, size_t statement = 0) {
		tref ref = tau::get(head).find_top(is<node, tau::ref>);
		if (!ref || !tau::get(ref).child_is(tau::sym)) return { nullptr, false };
		auto [family, fresh] = defined.put({ get_indexed_sig<node>(ref), ref,
			parameters_of(ref), statement });
		return { &family, fresh };
	}
	std::vector<parameter> parameters_of(tref ref) {
		std::vector<parameter> takes;
		for (tref p : tau::get(ref).children()) if (tau::get(p).is(tau::ref_args))
			for (tref a : tau::get(p).children()) takes.push_back(taken_by(a));
		return takes;
	}
	/// What the cases of @p family say together of its places, nothing where they disagree.
	static std::vector<parameter> said_by(const definition_family& family) {
		parameter_types types;
		for (const definition_case& c : family.cases) together(types, c);
		return types.why ? std::vector<parameter>{} : std::move(types.all);
	}
	/// Only the cases that can take this call tell it what to pass.
	std::optional<std::vector<parameter>> taken(tref ref) {
		auto call = get_indexed_sig<node>(ref);
		const auto found = find_called(defined.families, call.sig);
		if (found == defined.families.end()) return std::nullopt;
		call.sig = found->first;
		auto& family = defined.families.at(call.sig);
		check_agrees(family);
		if (call.takes_all_indexes()) return family.types.all;
		const auto& cases = family.cases;
		parameter_types takes;
		for (size_t i : cases_taken(cases, call, &definition_case::sig, &family.index))
			together(takes, cases[i]);
		if (takes.all.empty()) return std::nullopt;
		return std::move(takes.all);
	}
	/// The parameter @p a of a head, linked or as it is written.
	parameter taken_by(tref a) {
		tref v = argument_variable<node>(a), base = nullptr;
		tref type = v ? annotation(v) : nullptr;
		// a typed head has the algebra in its node only
		if (const size_t id = v ? tau::get(v).get_ba_type() : 0;
			!type && id && id != untyped_type_id<node>())
				if (tref t = ba_types<node>::type_tree_or_null(id))
					type = tau::get(t).first();
		if (const size_t kind = tau::get(a).value.data) return { kind, type };
		if (!type || !is_function_type(type)) return { 0, type };
		dims_t dims;
		bool bits = false;
		read_bf(type, dims, base, bits);
		return { std::ranges::contains(dims, size_t(0)) ? some_function
			: function_kind(points(dims), bits), base };
	}
	/// The head @p n of a definition with the body @p body, whose parameters come
	/// into scope. One with a type of functions is a function, any other an element,
	/// but for one without a type where @p given, what the cases of the definition
	/// say, has a function in this @p place.
	tref parameters(tref n, tref& body, const std::vector<parameter>& given,
		size_t& place, auto& bound)
	{
		const auto& t = tau::get(n);
		if (t.is(tau::type)) return rec(n); // of the value, which is an element
		parameter other;
		if (t.is(tau::ref_arg) && place < given.size()) other = given[place++];
		tref v = t.is(tau::ref_arg) ? argument_variable<node>(n) : nullptr;
		entry e{ .name = v ? name_of(v) : "" };
		if (e.name.empty()) return t.has_child() ? map_children<node>(n,
			[&](tref c) { return parameters(c, body, given, place, bound); }) : n;
		// A call alone on the right of := has no term wrapper yet.
		const auto* called = function_call_name<node>(body);
		if (called && *called == e.name)
			body = tau::get(tau::bf, tau::get(tau::bf_ref, body));
		tref type = annotation(v);
		e.binder = ++binders;
		e.element = type ? !is_function_type(type) : !other.kind;
		const bool counted = other.kind > some_function;
		if (!type && other.kind) infer(e.binder,
			counted ? dims_t{ other.kind / 2 } : dims_t{}, other.base,
			counted && (other.kind & 1));
		v = enter(v, body, e);
		// neither another case nor this body says how many arguments it takes
		if (!e.element && e.dims.empty()) e.open = true, e.dims = { 1 };
		bound.push_back(e);
		return e.element ? n : tau::get(t.value.replace_data(
			e.open ? some_function : kind_of(e)), tau::get(tau::bf, v));
	}
	/// Place the whole block before binding any parameter. Prepare the surviving
	/// heads together so a body can call a later one, even one whose arity is
	/// given only by an application in its body.
	tref link_definitions(tref n) {
		const trefs written = tau::get(n).get_children();
		struct rule {
			tref head = nullptr, body = nullptr;
			std::vector<entry> bound;
		};
		std::vector<rule> rules(written.size());
		for (size_t i = 0; i < written.size(); ++i) {
			const auto& d = tau::get(written[i]);
			if (d.is(tau::rec_relation)) define(d.first(), i + 1);
		}
		for (const auto& [sig, index] : defined.order) {
			if (index) continue;
			auto& family = defined.families.at(sig);
			if (std::ranges::none_of(family.cases, [](const definition_case& c) {
				return c.statement != 0; })) continue;
			// A case can leave out that it takes a function where another one says so.
			// It is linked after the others, whose bodies can say the number of arguments.
			for (const bool rest : { false, true }) {
				const auto given = said_by(family);
				auto leaves_out = [&given](const definition_case& c) {
					for (size_t j = 0; j < given.size(); ++j)
						if (given[j].kind && !c.takes[j].said()) return true;
					return false;
				};
				for (auto& c : family.cases) if (c.statement && (rest || !leaves_out(c))) {
					const size_t i = std::exchange(c.statement, 0) - 1;
					const auto& d = tau::get(written[i]);
					auto& r = rules[i];
					r.body = d.second();
					size_t place = 0;
					r.head = parameters(d.first(), r.body, given, place, r.bound);
					c.takes = parameters_of(tau::get(r.head)
						.find_top(is<node, tau::ref>));
				}
			}
			check_agrees(family, true);
		}
		trefs linked = written;
		for (size_t i = 0; i < written.size(); ++i) {
			if (!tau::get(written[i]).is(tau::rec_relation)) {
				linked[i] = rec(written[i]);
				continue;
			}
			// Inference discards superseded statements in their original
			// places, preserving the order of directives and rule priority.
			auto& r = rules[i];
			if (!r.head) continue;
			// A shared body can apply another definition's parameter of the same name.
			resolved.clear();
			const size_t outside = scope.size();
			scope.insert(scope.end(), r.bound.begin(), r.bound.end());
			linked[i] = rebuilt(written[i], { r.head, rec(r.body) });
			resolved.clear();
			scope.resize(outside);
		}
		return rebuilt(n, linked);
	}
	/// The call @p n of a definition.
	tref call(tref n) {
		const auto& t = tau::get(n);
		const std::string name = t[0].get_string();
		return map_children<node>(n, [&](tref c) {
			const auto& args = tau::get(c);
			if (!args.is(tau::ref_args)) return rec(c);
			// a bound function hides a definition with its name
			const entry* e = lookup(name);
			const auto takes = e && e->open && plain_call_args<node>(n)
				? std::nullopt : taken(n);
			size_t i = 0;
			return map_children<node>(c, [&](tref a) {
				return argument(a, name, takes
					? std::optional((*takes)[i++]) : std::nullopt);
			});
		});
	}
	/// The argument @p a of a call of @p called, which @p takes one there when it
	/// is known.
	tref argument(tref a, const std::string& called, std::optional<parameter> takes) {
		const auto& t = tau::get(a);
		if (t.value.data) return a; // linked before
		tref v = argument_variable<node>(a);
		const std::string name = v ? name_of(v) : "";
		const entry* e = name.empty() ? nullptr : lookup(name);
		// The head constrains all uses of an unannotated binder, including
		// applications already seen. A written bf still requires unrestricted
		// coefficients. Kind 1 alone means that even the arity is open.
		if (takes && takes->kind > some_function && e && e->needs_kind(takes->kind & 1))
			infer(e->binder, { takes->kind / 2 }, takes->base, takes->kind & 1);
		if (e && !e->dims.empty() && !e->letters && !e->open) {
			if (tref type = annotation(v)) check_use(*e, type);
			const parameter given{ kind_of(*e), e->base };
			if (takes && !takes->kind) fail("the function " + name + " stands "
				"where an element does: " + called + " takes a function where "
				"its head writes the type, as in " + called + "(" + name
				+ ":" + parameter_type(given) + ") := ...");
			else if (takes && ((takes->kind != given.kind
					&& takes->kind != some_function)
				|| !same_base(takes->base, given.base)))
					fail(name + " is " + kind_text(given) + ", but " + called
						+ " takes " + kind_text(*takes) + " there");
			else if (takes && takes->base && !e->base) infer(e->binder, {}, takes->base);
			return tau::get(t.value.replace_data(given.kind), function_term(*e));
		}
		if (!takes || !takes->kind) return rec(a);
		if (name.empty()) fail(called + " takes " + kind_text(*takes) + " there, "
			"which is given by its name: write ex h (h = " + text(t.first())
			+ " && " + called + "(h)), with the type of h");
		else if (takes->kind == some_function) fail(called + " takes " + kind_text(*takes)
			+ " there: write the type of " + name + " where it is bound");
		// without a type the name is a function of this kind
		else variable_at(t.first(), v, { takes->kind / 2 }, {});
		return a;
	}

	// --- formulas ---------------------------------------------------------------------

	tref atom(tref w, tref a) {
		const auto& t = tau::get(a);
		const dims_t d = common_type(w, t);
		trefs z, zv;
		for (size_t i = 0, k = points(d); i < k; ++i) {
			tref v = tau::get(tau::variable, tau::build_var_name(
				"z@" + std::to_string(++tuples)));
			zv.push_back(v);
			z.push_back(tau::get(tau::bf, v));
		}
		trefs ch;
		for (tref x : t.children()) ch.push_back(at(x, d, z));
		if (d.empty()) return rebuilt(w, { rebuilt(a, ch) });
		// A comparison holds at every argument, its negation at one.
		const bool negated = t.is(tau::bf_neq) || t.is(tau::bf_nlteq)
			|| t.is(tau::bf_ngteq) || t.is(tau::bf_nlt) || t.is(tau::bf_ngt);
		tref r = tau::get(tau::wff, tau::get(node(t.get_type()), ch));
		for (size_t i = zv.size(); i-- > 0; )
			r = tau::get(tau::wff, tau::get(
				negated ? tau::wff_ex : tau::wff_all, zv[i], r));
		return r;
	}
	tref rec(tref n) {
		const auto& t = tau::get(n);
		// a call alone, as the body of a definition can be, has no wff around it
		const bool calls_one = t.is(tau::ref) && t.child_is(tau::sym)
			&& !t[0].get_string().starts_with('@');
		if (!asks && (t.is(tau::wff) || t.is(tau::bf) || calls_one))
			return expression(n, false);
		if (t.is(tau::bf)) return at(n, {}, {});
		if (t.is(tau::wff) && t.has_child()
			&& (is_atomic_fm<node>(n) || t[0].is(tau::bf_interval)))
			return atom(n, t.first());
		if (is_quantifier<node>(n)) {
			entry e;
			e.name = name_of(t.first());
			e.binder = ++binders;
			tref v = e.name.empty() ? t.first() : enter(t.first(), t.second(), e);
			return in_scope(std::move(e), [&] {
				tref body = rec(t.second());
				// An unused function leaves no application for type inference.
				if (const entry& f = scope.back(); !f.dims.empty()
					&& !use_by_name<node>(body, v))
				{
					if (!f.base) fail(unknown_algebra<node>(v, body));
					else if (const size_t id = this->type_id(f.base);
						pack_type_is_non_aba_omcat<node>(id))
							fail(this->no_function_over(id));
				}
				return rebuilt(n, { v, body });
			});
		}
		auto child = [this](tref c) { return rec(c); };
		if (calls_one) return call(n);
		if (t.is(tau::application)) {
			// A stored application is linked already. Its arguments may
			// still hold calls that solve reads as functions.
			return map_children<node>(n, [&](tref c) {
				return tau::get(c).is(tau::ref_args)
					? map_children<node>(c, child, true) : c; });
		}
		if (t.is(tau::cli)) {
			// A command knows the definitions that stand before it.
			return map_children<node>(n, [&](tref c) {
				tref r = rec(c);
				if (tau::get(c).find_top(is<node, tau::reset_cmd>))
					defined = {};
				return r;
			});
		}
		if (t.is(tau::spec) && t.child_is(tau::definitions)) {
			auto outside = defined;
			tref r = map_children<node>(n, [&](tref c) {
				return tau::get(c).is(tau::definitions) ? link_definitions(c) : rec(c); });
			defined = std::move(outside);
			return r;
		}
		if (t.is(tau::rec_relation)) {
			// A shared body can apply another definition's parameter of the same name.
			resolved.clear();
			const size_t outside = scope.size();
			tref body = t.second();
			const auto [family, fresh] = define(t.first());
			size_t place = 0;
			tref head = parameters(t.first(), body, family ? said_by(*family)
				: std::vector<parameter>{}, place, scope);
			define(head); // the body can call it
			// In the REPL a recurrence can be rewritten one case at a time.
			if (fresh) check_agrees(*family);
			tref r = rebuilt(n, { head, rec(body) });
			resolved.clear();
			scope.resize(outside);
			return r;
		}
		if (t.is(tau::solve_cmd)) {
			tref options = t.find_top(is<node, tau::solve_options>);
			option = options ? tau::get(options).find_top(is<node, tau::type>)
				: nullptr;
			tref r = map_children<node>(n, [&](tref c) {
				return tau::get(c).is(tau::wff) ? expression(c, true) : rec(c); });
			option = nullptr;
			return r;
		}
		// Declarations contain no terms. A function member is linked
		// at the use where tuple expansion supplies its typed name.
		if (t.is(tau::type_def) || t.is(tau::input_def) || t.is(tau::output_def)) return n;
		if (t.is(tau::type) && is_function_type(n)) fail("the type "
			+ type_text(n) + " is for the functions of ex and all, free functions, "
			"parameters and typed stream reads. For a definition add the function "
			"arguments as parameters and return an element");
		return t.has_child() ? map_children<node>(n, child) : n;
	}

	/// Why @p v, written with a type that takes arguments, is no function here.
	static std::string no_function(tref v) {
		const std::string name = name_of(v);
		return !name.empty() ? has_definition(name)
			: text(v) + " has a type of functions, " + type_text(annotation(v))
				+ ", which can annotate a function, a constant, a stream or a parameter of a definition";
	}
	static std::string has_definition(const std::string& name) {
		return name + " has a definition, so it is called, as in " + name
			+ "(0). Give the free function another name";
	}
	/// The free function @p name of the expression. @p type is a type
	/// written on a use of it, or nullptr. The first one counts, and the others
	/// are compared with it (check_use).
	asked_name& ask(const std::string& name, tref type) {
		for (asked_name& a : *asks) if (a.name == name) {
			if (!a.type) a.type = type;
			return a;
		}
		asks->push_back({ name, next_asked--, type });
		return asks->back();
	}
	/// Asks for the names that @p n applies, or writes with a type of functions,
	/// and that no quantifier of n binds.
	void ask_free(tref n, bool solve) {
		std::vector<std::string> bound;
		// the first type on a free variable: `f:sbf = a && f(0) = 1` applies
		// the element f
		std::map<std::string, tref> written;
		std::set<std::string> called;
		std::function<void(tref)> read = [&](tref x) {
			const auto& t = tau::get(x);
			auto is_free = [&](const std::string& name) {
				return !name.empty() && !lookup(name) && !defined_name(name)
					&& std::ranges::find(bound, name) == bound.end(); };
			if (is_logical_or_functional_quant<node>(x)) {
				bound.push_back(name_of(t.first()));
				read(t.second());
				bound.pop_back();
				return;
			}
			if (t.is(tau::variable)) {
				const tref type = annotation(x);
				if (!type) return;
				if (const std::string name = name_of(x); is_free(name)) {
					written.try_emplace(name, type);
					if (is_function_type(type)) ask(name, type);
				}
				return;
			}
			// A call alone may still get a definition. Only solve needs
			// its value now. An annotation or comparison settles the name
			// throughout the expression, including in plain calls.
			if (t.is(tau::bf_ref)) {
				const tref v = typed_name(t);
				if (auto name = function_call_name<node>(t.first());
					name && (!v || !name_of(v).empty()) && is_free(*name)) {
					if (solve) ask(*name, nullptr);
					else called.insert(*name);
				}
			} else if (tref v = applied_element(t)) {
				if (auto name = name_of(v); is_free(name)) ask(name, annotation(v));
			}
			// A history entry can provide the type for another use.
			if (!solve && t.is(tau::application))
				if (tref v = applied_variable<node>(x))
					if (auto name = name_of(v); is_free(name)) ask(name, nullptr);
			for (tref c : t.children()) read(c);
		};
		read(n);
		for (const auto& [name, type] : written)
			if (called.contains(name) && !is_function_type(type)
				&& this->boolean_base(this->type_id(type))) ask(name, type);
		if (solve) for (asked_name& a : *asks) if (!a.type)
			if (auto it = written.find(a.name); it != written.end())
				a.type = it->second;
	}
	/// The free function @p a in the scope of @p n.
	entry asked_entry(const asked_name& a, tref n) {
		entry e;
		e.name = a.name;
		e.binder = a.binder;
		e.free = true;
		// n can apply it already, when this call comes from a definition
		if (tref before = find_application<node>(n,
			[&a](tref f) { return name_of(f) == a.name; })) {
			e.apply = tau::get(before)[0].get_string();
			if (e.apply.starts_with(asked_prefix))
				e.apply.erase(0, std::string(asked_prefix).size());
			e.letters = e.apply == apply_letters;
			e.bits = e.apply == apply_sbf;
			std::optional<size_t> k = application_arity<node>(before);
			calls(n, a.name, k, e.letters);
			e.dims = { *k };
			const size_t type = tau::get(applied_variable<node>(before))
				.get_ba_type();
			if (type && type != untyped_type_id<node>())
				e.typed = ba_types<node>::type_tree_or_null(type);
			return e;
		}
		trefs ch{ tau::build_var_name(a.name) };
		if (a.type) ch.push_back(tau::get(tau::typed, a.type));
		tref v = enter(tau::get(tau::variable, ch), n, e);
		for (tref c : tau::get(v).children())
			if (tau::get(c).is(tau::typed)) e.typed = c;
		// `solve --sbf (f(0) = 1)`: the option types what the text leaves open
		if (!e.dims.empty() && !e.typed && option) e.typed = tau::get(tau::typed, option);
		return e;
	}
	/// Only solve needs a mark for a function that simplification may drop.
	tref expression(tref n, bool solve) {
		const bool first = asked_names.size() == arguments;
		if (first) asked_names.emplace_back();
		asks = &asked_names[arguments++];
		if (first) ask_free(n, solve);
		resolved.clear();
		const size_t outside = scope.size();
		for (const asked_name& a : *asks) {
			auto& e = scope.emplace_back(asked_entry(a, n));
			// solve keeps the free function for open_functions. No
			// lexical variable can have the spelling of a constant.
			e.constant = !solve && this->constant_name(a.name);
		}
		const size_t inside = scope.size();
		tref out = rec(n);
		if (solve) for (size_t i = outside; i < inside; ++i) {
			const entry& e = scope[i];
			if (e.dims.empty() || e.open) continue; // there is an error
			trefs args(points(e.dims) + 1,
				tau::get(tau::bf, tau::get(tau::bf_f)));
			args[0] = function_term(e);
			out = tau::get(tau::wff, tau::get(tau::wff_and, out,
				tau::get(tau::wff, tau::get(tau::bf_eq,
					apply(asked_prefix + e.apply, args),
					tau::get(tau::bf, tau::get(tau::bf_f))))));
		}
		scope.resize(outside);
		resolved.clear();
		asks = nullptr;
		return out;
	}

	/// Does @p n use a function at all? Cheap, for the formulas that do not.
	/// A call can be one of a function below a quantifier and in solve.
	static bool concerns(tref n, bool asked) {
		bool call = false, place = asked;
		return tau::get(n).find_top([&](tref x) {
			const auto& t = tau::get(x);
			if (t.is(tau::type)) {
				if (t.get_string() == "bf") return true;
				if (t.get_string() == "sbf") {
					if (has_parameter(x)) return true;
					place = true;
				}
			}
			if (applied_element(t) || typed_name(t)
				|| operator_term<node>::read(x)) return true;
			if (t.is(tau::rec_relation)) {
				if (function_call_name<node>(t.second())) return true;
				place = true;
			} else if (t.is(tau::bf_ref)) call = true;
			else if (is_logical_or_functional_quant<node>(x) || t.is(tau::application)
				|| t.is(tau::solve_cmd)) place = true;
			return call && place;
		}) != nullptr;
	}
};

} // namespace detail

template <NodeType node>
result<tref> link_functions(tref n, bool asked,
	const std::vector<htref>* heads)
{
	using tau = tree<node>;
	using linker = detail::linker<node>;
	result<tref> r;
	// a name without a type can be one that a definition takes as a function
	auto takes_function = [](const htref& h) {
		return given_function<node>(h->get()) != nullptr; };
	if (!n || !(linker::concerns(n, asked) || (heads
		&& std::ranges::any_of(*heads, takes_function)))) return r.with_value(n);
	asked = asked && tau::get(n).is(tau::wff);
	linker l;
	if (heads) {
		// These heads already stand beside each other. A reader can supply
		// local ones first, so their order here is no declaration order.
		trefs plain;
		for (const htref& h : *heads)
			if (tau::get(h).find_top(is<node, tau::offsets>)) l.define(h->get());
			else plain.push_back(h->get());
		for (tref h : plain) l.define(h);
	}
	const auto defined = std::move(l.defined);
	tref out = n;
	// a name without a type can turn out to be a function by an atom, which
	// then says the same of another name: read again until nothing is new
	do {
		l.changed = false;
		l.error.reset();
		l.resolved.clear();
		l.table_types.clear();
		l.scope.clear();
		l.binders = l.tuples = l.arguments = 0;
		l.defined = defined;
		out = asked ? l.expression(n, true) : l.rec(n);
	} while (l.changed);
	if (l.error) {
		r.error(code::type_error, *l.error);
		return r;
	}
	return r.with_value(out);
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_LINK_TMPL_H__
