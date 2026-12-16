// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <unordered_set>

#include "boolean_algebras/sbf/sbf_ba.h"
#include "boolean_algebras/sbf/parser/sbf_parser.generated.h"
#include "tau_diagnostics.h"
#include "boolean_algebras/ba_literal_parse.h"
#include "reset_hooks.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "sbf_ba"

namespace idni::tau_lang {

using namespace idni;

/** @internal @copydoc sbf_var_cache @endinternal */
inline std::map<int_t, sbf_ba>& sbf_var_cache() {
	static std::map<int_t, sbf_ba> cache;
	static const bool registered = (on_reset([] { cache.clear(); }), true);
	(void)registered;
	return cache;
}

// Returns the BDD of the sbf expression whose wrapper node is t (its only child
// is the operator or leaf); an error for an unrecognized binary operator.
// Caches each variable in sbf_var_cache. A source of many terms nests as deep
// as it is long, so the walk keeps its own stack of operators and its own
// stack of values instead of recursing, and visits the operands left to right.
inline result<sbf_ba> sbf_eval_node(const sbf_parser::tree::traverser& t) {
	using tt = sbf_parser::tree::traverser;
	using type = sbf_parser::nonterminal;
	using nt_t = std::decay_t<decltype(tt{} | tt::nonterminal)>;

	result<sbf_ba> r;
	// An operator waiting for its operands: o holds them, next is the one
	// to visit now, and count how many it has.
	struct frame {
		nt_t nt;
		std::vector<tt> o;
		size_t next, count;
	};
	std::vector<frame> ops;
	std::vector<sbf_ba> vals;
	// Evaluates a leaf onto vals, or pushes the operator it is
	auto enter = [&](const tt& w) {
		auto n  = w | tt::only_child;
		auto nt = n | tt::nonterminal;
		switch (nt) {
		case type::zero: vals.push_back(sbf_zero()); break;
		case type::one:  vals.push_back(sbf_one()); break;
		case type::negation:
			ops.push_back({ nt, { n | tt::only_child }, 0, 1 });
			break;
		case type::variable: {
			// The var_dict id is the variable's place in the BDD
			// order, so a name the process met earlier comes first.
			auto var_name = n | tt::terminals;
			auto v = var_dict(var_name);
			auto& cache = sbf_var_cache();
			// use cached var if exists
			if (auto cn = cache.find(v); cn != cache.end()) {
				vals.push_back(cn->second);
				break;
			}
			// otherwise create a new var and cache it, unless a
			// full bdd node table made it F
			auto h = bdd_handle<Bool>::get(bdd<Bool>::bit(v));
			if (bdd_node_table_exhausted) vals.push_back(h);
			else vals.push_back(cache.emplace(v, h).first->second);
			break;
		}
		default:
			ops.push_back({ nt, (n | tt::children)(), 0, 2 });
		}
	};
	enter(t);
	while (!ops.empty()) {
		if (ops.back().next < ops.back().count) {
			// copied out: entering the operand grows ops
			const tt operand = ops.back().o[ops.back().next++];
			enter(operand);
			continue;
		}
		const auto nt = ops.back().nt;
		ops.pop_back();
		if (nt == type::negation) {
			vals.back() = ~vals.back();
			continue;
		}
		const sbf_ba right = std::move(vals.back());
		vals.pop_back();
		const sbf_ba l = std::move(vals.back());
		vals.pop_back();
		switch (nt) {
		case type::disjunction:
			vals.push_back(l | right);
			break;
		case type::exclusive_disjunction:
			vals.push_back(l ^ right);
			break;
		case type::conjunction:
		case type::conjunction_nosep:
			vals.push_back(l & right);
			break;
		default:
			return r.with_error(code::internal_error,
				"[sbf] unrecognized binary nonterminal",
				{{label::value,
					sbf_parser::instance().name(nt)}});
		}
	}
	return r.with_value(std::move(vals.back()));
}

/** @internal @copydoc sbf_parse_cache @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::map<std::pair<std::string, bool>, std::variant<BAs...>>& sbf_parse_cache() {
	using node_t = node<BAs...>;
	static std::map<std::pair<std::string, bool>, std::variant<BAs...>> cache;
	static const bool registered = [] {
		on_reset([] { cache.clear(); });
		std::unique_lock lock(bintree<node_t>::mutex());
		// Runs with the tree's mutex held: the handles it drops do not
		// reach the tree.
		bintree<node_t>::gc_callbacks.push_back(
			[](const std::unordered_set<tref>&) { cache.clear(); });
		return true;
	}();
	(void)registered;
	return cache;
}

/** @internal @copydoc parse_sbf @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
result<typename node<BAs...>::constant_with_type> parse_sbf(
	const std::string& src)
{
	// The engine must be seeded before its first use; this is idempotent.
	bdd_init<Bool>();
	auto& cache = sbf_parse_cache<BAs...>();

	result<typename node<BAs...>::constant_with_type> r;

	// A source reads differently in charvar and var mode.
	auto key = std::make_pair(src, sbf_charvar);
	if (auto cn = cache.find(key); cn != cache.end())
		return r.with_value(typename node<BAs...>::constant_with_type{
			cn->second, sbf_type<node<BAs...>>() });
	TAU_TRY(auto v, parse_with<sbf_parser>(src, sbf_parser::sbf, "sbf",
		[](const sbf_parser::tree::traverser& t) {
			return sbf_eval_node(t);
		}));
	// a constant built on a full bdd node table is not the source's value
	if (bdd_node_table_exhausted)
		return r.with_value(typed_pack_constant<sbf_ba, BAs...>(v));
	return r.with_value(typename node<BAs...>::constant_with_type{
		cache.emplace(std::move(key), std::variant<BAs...>{ v }).first->second,
		sbf_type<node<BAs...>>() });
}

} // namespace idni::tau_lang
