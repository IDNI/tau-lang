// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_BA_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_BA_TMPL_H__

#include <unordered_set>
#include <utility>
#include <vector>

#include "boolean_algebras/sbf/sbf_ba.h"
#include "boolean_algebras/sbf/parser/sbf_parser.generated.h"
#include "tau_diagnostics.h"
#include "boolean_algebras/ba_literal_parse.h"
#include "own_stack.h"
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

// Returns the BDD of the sbf expression at t; an error for an unrecognized
// nonterminal. An `sbf` node (the root, a group) stands for its only child.
// An operator node lists all the operands of its chain. Caches each variable
// in sbf_var_cache. A juxtaposition or a nesting of groups is as deep as it
// is long, so the walk keeps its own stack of operators and its own stack of
// values instead of recursing, and visits the operands left to right.
inline result<sbf_ba> sbf_eval_node(const sbf_parser::tree::traverser& t) {
	using parsed = sbf_parser::tree;
	using type = sbf_parser::nonterminal;

	result<sbf_ba> r;
	// The tree already links the operands. Keep the next link and where
	// this operator's values start, even for a long flat chain.
	struct frame { size_t nt, first; tref next; };
	std::vector<sbf_ba> vals;
	auto enter = [&](tref n, sbf_ba& value, const auto& descend) {
		while (n && parsed::get(n).is(type::sbf)) n = parsed::get(n).only_child();
		const size_t nt = n ? parsed::get(n).get_nt() : 0;
		switch (nt) {
		case type::zero: value = sbf_zero(); break;
		case type::one:  value = sbf_one(); break;
		case type::variable: {
			// The var_dict id is the variable's place in the BDD
			// order, so a name the process met earlier comes first.
			auto var_name = parsed::get(n).get_terminals();
			auto v = var_dict(var_name);
			auto& cache = sbf_var_cache();
			// use cached var if exists
			if (auto cn = cache.find(v); cn != cache.end()) {
				value = cn->second;
				break;
			}
			// otherwise create a new var and cache it, unless a
			// full bdd node table made it F
			auto h = bdd_handle<Bool>::get(bdd<Bool>::bit(v));
			if (bdd_node_table_exhausted) value = std::move(h);
			else value = cache.emplace(v, h).first->second;
			break;
		}
		case type::negation:
		case type::disjunction:
		case type::adjacent_or:
		case type::exclusive_disjunction:
		case type::adjacent_xor:
		case type::conjunction:
		case type::conjunction_nosep:
		case type::ending_conjunction:
		case type::ending_nosep: {
			const tref c = parsed::get(n).first();
			return descend(c, { nt, vals.size(),
				c ? parsed::get(c).right_sibling() : nullptr });
		}
		default:
			r.error(code::internal_error,
				"[sbf] unrecognized nonterminal",
				{{label::value, sbf_parser::instance().name(nt)}});
			break;
		}
		return true;
	};
	auto resume = [&](frame& f, sbf_ba& value, tref& next) {
		if (f.next) {
			vals.push_back(std::move(value));
			next = f.next;
			f.next = parsed::get(next).right_sibling();
			return false;
		}
		const size_t nt = f.nt;
		if (nt == type::negation) return value = ~value, true;
		// Folds from the right, as the right-nested tree of a chain did,
		// so a disjunction of fresh variables builds each BDD suffix
		// once, in variable order.
		for (size_t i = vals.size(); i-- > f.first; ) {
			if (nt == type::disjunction || nt == type::adjacent_or)
				value = vals[i] | value;
			else if (nt == type::exclusive_disjunction
					|| nt == type::adjacent_xor)
				value = vals[i] ^ value;
			else value = vals[i] & value;
		}
		vals.resize(f.first);
		return true;
	};
	auto value = fold_on_stack<frame, sbf_ba>(t ? t.value() : nullptr,
		enter, resume, [&](const sbf_ba&) { return r.has_error(); });
	if (r.has_error()) return r;
	return r.with_value(std::move(value));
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

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_BA_TMPL_H__
