// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "api.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "api"

namespace idni::tau_lang {

// Helper functions
// ------------------------------------------------------------

// Lifts a tref->tref map (e.g. a solver solution) into owning htref
// handles, so the result survives a tree sweep. The map orders the handles
// by their trees, as subtree_map does, so the order is the same in every run.
template <NodeType node>
subtree_htref_map<node, htref> geth(const subtree_map<node, tref>& m) {
	subtree_htref_map<node, htref> hm;
	for (auto [k, v] : m)
		hm.emplace_hint(hm.end(), tree<node>::geth(k), tree<node>::geth(v));
	return hm;
}

// Lifts a value of a tref overload into what its htref overload gives: a
// tree into a handle, a solution into handles, any other value unchanged.
template <NodeType node, typename T>
auto lift_htref_value(const T& v) {
	if constexpr (std::is_same_v<T, tref>) return tree<node>::geth(v);
	else if constexpr (std::is_same_v<T, subtree_map<node, tref>>)
		return geth<node>(v);
	else return v;
}

// The body of an htref overload: @p f, the tref overload, on the trees
// @p handles hold, its value lifted into handles; a null handle is an
// invalid_argument error.
template <NodeType node, typename F, typename... H>
auto lift_htref(F&& f, const H&... handles) {
	using value_t = typename std::invoke_result_t<F,
		std::conditional_t<true, tref, H>...>::value_type;
	using lifted_t = decltype(lift_htref_value<node>(
		std::declval<value_t>()));
	return with_budget<node>([&]() -> result<lifted_t> {
		if ((!handles || ...)) {
			result<lifted_t> r;
			return r.with_assert_check_error(code::invalid_argument,
				messages::invalid_arguments);
		}
		return f(handles->get()...).transform([](const value_t& v) {
			return lift_htref_value<node>(v);
		});
	});
}

// Parsing has no handles to unwrap. The same lift owns the budget and
// turns the parse result into a live handle.
#define TAU_HANDLE_PARSER(kind) \
	template <NodeType node> \
	result<htref> api<node>::geth_##kind(const std::string& input, bool simplified) { \
		return lift_htref<node>([&] { return get_##kind(input, simplified); }); \
	}

TAU_HANDLE_PARSER(term)
TAU_HANDLE_PARSER(formula)
TAU_HANDLE_PARSER(function_def)
TAU_HANDLE_PARSER(predicate_def)
TAU_HANDLE_PARSER(definition)
TAU_HANDLE_PARSER(spec_or_term)
TAU_HANDLE_PARSER(formula_or_term)
#undef TAU_HANDLE_PARSER

template <NodeType node>
result<htref> api<node>::geth_stream_def(const std::string& input) {
	return lift_htref<node>([&] { return get_stream_def(input); });
}

template <NodeType node>
result<htref> api<node>::geth_spec(const std::string& src) {
	return lift_htref<node>([&] { return get_spec(src); });
}

// Querying
// ------------------------------------------------------------

template <NodeType node>
bool api<node>::contains(htref expr, typename node::type nt) {
	return expr && contains(expr->get(), nt);
}

template <NodeType node>
bool api<node>::is_term(htref term) {
	return term && is_term(term->get());
}

template <NodeType node>
bool api<node>::is_formula(htref fm) {
	return fm && is_formula(fm->get());
}

// Using definitions
// ------------------------------------------------------------

template <NodeType node>
result<htref> api<node>::apply_def(htref def, htref expression) {
	return with_budget<node>([&] {
		return apply_defs(std::set<htref>{ def }, expression);
	});
}

template <NodeType node>
result<htref> api<node>::apply_defs(const std::set<htref>& defs, htref expression) {
	return lift_htref<node>([&](tref expr) {
		// Null definitions are skipped, as in the tree overload.
		subtree_set<node> tdefs;
		for (htref def : defs) if (def) tdefs.insert(def->get());
		return apply_defs(tdefs, expr);
	}, expression);
}

template <NodeType node>
result<htref> api<node>::apply_all_defs(htref expr) {
	return lift_htref<node>([](tref expr) {
		return apply_all_defs(expr); }, expr);
}


// Printing
// ------------------------------------------------------------

template <NodeType node>
std::ostream& api<node>::print(std::ostream& os, htref expression) {
	if (!expression) return os;
	return print(os, expression->get());
}

template <NodeType node>
std::string api<node>::to_str(htref expression) {
	if (!expression) return {};
	return to_str(expression->get());
}


// Substitution
// ------------------------------------------------------------

template <NodeType node>
result<htref> api<node>::substitute(htref expr, htref that, htref with) {
	return lift_htref<node>([](tref expr, tref that, tref with) {
		return substitute(expr, that, with); }, expr, that, with);
}

template <NodeType node>
result<htref> api<node>::substitute(htref expr, std::map<htref, htref> that_with) {
	return lift_htref<node>([&](tref input) -> result<tref> {
		std::map<tref, tref> unwrapped;
		for (auto [that, with] : that_with) {
			if (!that || !with) {
				result<tref> r;
				return r.with_assert_check_error(code::invalid_argument,
					messages::invalid_arguments);
			}
			unwrapped.emplace(that->get(), with->get());
		}
		return substitute(input, std::move(unwrapped));
	}, expr);
}

// The unary transformations are defined alongside their string overloads.
template <NodeType node>
result<htref> api<node>::onf(htref expr, htref var) {
	return lift_htref<node>([](tref e, tref v) { return onf(e, v); }, expr, var);
}

#define TAU_HANDLE_VERDICT(name) \
	template <NodeType node> \
	result<bool> api<node>::name(htref fm) { \
		return lift_htref<node>([](tref t) { return name(t); }, fm); \
	}

TAU_HANDLE_VERDICT(realizable)
TAU_HANDLE_VERDICT(unrealizable)
TAU_HANDLE_VERDICT(sat)
TAU_HANDLE_VERDICT(unsat)
TAU_HANDLE_VERDICT(valid)
TAU_HANDLE_VERDICT(valid_spec)
#undef TAU_HANDLE_VERDICT

// Solving
// ------------------------------------------------------------

template <NodeType node>
result<subtree_htref_map<node, htref>> api<node>::solve(htref fm,
	solver_mode mode)
{
	return lift_htref<node>([mode](tref t) { return solve(t, mode); }, fm);
}

template <NodeType node>
result<subtree_htref_map<node, htref>> api<node>::lgrs(htref equation) {
	return lift_htref<node>([](tref equation) {
		return lgrs(equation); }, equation);
}

template <NodeType node>
result<htref> api<node>::simplify(htref expr, bool use_defaults) {
	return lift_htref<node>([use_defaults](tref expr) {
		return simplify(expr, use_defaults); }, expr);
}

} // namespace idni::tau_lang
