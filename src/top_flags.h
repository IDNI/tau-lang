// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#pragma once

#include "api.h"

#include <algorithm>
#include <map>
#include <set>
#include <string_view>
#include <vector>

namespace idni::tau_lang {

/// An author must specify what *all* readers of these outputs observe.
enum class flag_observation { raw, equal_to_top };

namespace top_flags_detail {

template <NodeType node>
struct drivers {
	using tau = tree<node>;
	using names = std::set<std::string>;
	std::map<std::string, names> needs;

	static bool sbf(size_t type) {
		return pack_owner_apply<node>(type, []<typename BA>()
			-> std::optional<bool> {
				if constexpr (ba_has_descriptor_v<node, BA>)
					return std::string_view(
						ba_descriptor<BA, node>::type_name) == "sbf";
				return false;
			}).value_or(false);
	}

	// Match the entire clock expression, including its index variable.
	static bool current(tref term, bool input) {
		const auto& x = tau::get(term);
		if (!x.is(tau::bf) || !(input ? x.is_input_variable()
			: x.is_output_variable())) return false;
		const auto name = get_var_name<node>(tau::trim(term));
		if (name.empty() || is_reserved_stream_name(name)
			|| name == "this" || name == "u")
			return false;
		const auto& io = x[0][0];
		return io.children_size() == 2 && io[0].is(tau::var_name)
			&& io[1].is(tau::offset) && io[1].children_size() == 1
			&& io[1][0].is(tau::variable) && io[1][0].children_size() == 1
			&& io[1][0][0].is(tau::var_name)
			&& io[1][0][0].get_string() == "t";
	}

	static tref flag(tref f) {
		const auto& x = tau::get(f);
		if (!x.is(tau::wff) || !x.child_is(tau::bf_eq)) return nullptr;
		tref out = x[0].first();
		if (!current(out, false) || !sbf(tau::get(out).get_ba_type()))
			return nullptr;
		const auto& rhs = x[0][1];
		return rhs.is(tau::bf) && rhs.child_is(tau::bf_t)
			&& rhs.get_ba_type() == tau::get(out).get_ba_type() ? out : nullptr;
	}

	static bool predicate(tref f, names& uses) {
		trefs pending{f};
		subtree_set<node> seen;
		while (!pending.empty()) {
			tref part = pending.back();
			pending.pop_back();
			if (!seen.insert(part).second) continue;
			if (tref out = flag(part)) {
				uses.insert(get_var_name<node>(tau::trim(out)));
				continue;
			}
			const auto& t = tau::get(part);
			if (!t.is(tau::bf) && !t.is(tau::wff)) return false;
			const auto& op = t[0];
			if (t.is(tau::bf)) {
				auto type = t.get_ba_type();
				if (!sbf(type) && !pack_modular_width<node>(type)) return false;
				if (current(part, true) || op.is(tau::bf_t)
					|| op.is(tau::bf_f) || op.is_ba_constant()) continue;
			}
			switch (op.get_type()) {
			case tau::wff_t: case tau::wff_f: continue;
			case tau::wff_and: case tau::wff_or: case tau::wff_neg:
			case tau::wff_imply: case tau::wff_equiv:
			case tau::bf_eq: case tau::bf_neq: case tau::bf_lt:
			case tau::bf_lteq: case tau::bf_gt: case tau::bf_gteq:
			case tau::bf_add: case tau::bf_sub: case tau::bf_mul:
				break;
			default: return false;
			}
			for (size_t i = 0; i < op.children_size(); ++i)
				pending.push_back(op.child(i));
		}
		return true;
	}

	bool closed() const {
		names done;
		while (done.size() < needs.size()) {
			const auto before = done.size();
			for (const auto& [name, deps] : needs)
				if (std::ranges::includes(done, deps)) done.insert(name);
			if (done.size() == before) return false;
		}
		return !done.empty();
	}

	htref make(tref f) {
		std::vector<std::pair<tref, bool>> todo{{f, false}};
		tref all = nullptr;
		while (!todo.empty()) {
			const auto [part, always] = todo.back();
			const auto& x = tau::get(part);
			todo.pop_back();
			if (!x.is(tau::wff)) return {};
			const auto& op = x[0];
			if (op.is(tau::wff_and)) {
				for (size_t i = op.children_size(); i; --i)
					todo.emplace_back(op.child(i - 1), always);
				continue;
			}
			if (!always && op.is(tau::wff_always)) {
				todo.emplace_back(op.first(), true);
				continue;
			}
			if (!always || !op.is(tau::wff_equiv)) return {};
			tref out = flag(op.first()), pred = op.second();
			if (!out) return {};
			auto [pos, fresh] = needs.try_emplace(get_var_name<node>(tau::trim(out)));
			if (!fresh || !predicate(pred, pos->second)) return {};
			tref arms = tau::build_wff_and(
				tau::build_wff_imply(pred, op.first()),
				tau::build_wff_imply(tau::build_wff_neg(pred),
					tau::build_bf_eq_0(out)));
			all = all ? tau::build_wff_and(all, arms) : arms;
		}
		if (!closed()) return {};
		return tau::geth(tau::build_wff_always(all));
	}
};

} // namespace top_flags_detail

/// Author a new formula from a typed specification with current-step flags.
/// A null handle declines the rewrite. Preserve the original for raw observers,
/// unsupported syntax and any disagreement in the ordered input requests.
template <NodeType node>
result<htref> author_top_flags(tref spec, flag_observation observation) {
	return with_budget<node>([&] {
		result<htref> r;
		if (!spec || observation != flag_observation::equal_to_top
			|| !tree<node>::get(spec).is(tree<node>::spec))
			return r.with_value(htref{});
		// Resolve declared directions without lowering equivalences or
		// simplifying away an unsupported read. Do not unfold recurrences.
		use_hooks_guard<node> as_written(false);
		TAU_TRY(auto parsed, get_nso_rr<node>(spec));
		if (!parsed.main || !parsed.rec_relations.empty())
			return r.with_value(htref{});
		return r.with_value(top_flags_detail::drivers<node>{}.make(
			parsed.main->get()));
	});
}

/// Check before reading a single input. The source and the authored formula
/// can give different orders even when their request sets are equal.
template <NodeType node>
result<bool> matching_flag_inputs(interpreter<node>& source,
	interpreter<node>& authored)
{
	result<bool> r;
	TAU_TRY(auto left, api<node>::get_inputs_for_step(source));
	TAU_TRY(auto right, api<node>::get_inputs_for_step(authored));
	return r.with_value(left == right);
}

} // namespace idni::tau_lang
