// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__PREPARED_STEP_H__
#define __IDNI__TAU__PREPARED_STEP_H__

#include "api.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace idni::tau_lang {

/**
 * @brief One independent first step, evaluated many times with fresh words.
 *
 * Prepare once per rule and set of semantic options. The snapshot owns no
 * interpreter or tree references. It neither advances time nor performs I/O.
 * An empty optional at either stage means to use the ordinary interpreter.
 */
class prepared_step {
public:
	using values = std::map<std::string, uint64_t>;

	/// Use a fresh interpreter. Preserve diagnostics from the input query.
	template <NodeType node>
	static result<std::optional<prepared_step>> make(interpreter<node>& i);

	/// Supply exactly the prompted names, each in its unsigned range.
	/// Return outputs only when the formula forces all of them.
	std::optional<values> evaluate(const values& inputs) const;

private:
	prepared_step() = default;
	enum class op { literal, eq, neq, lt, nlt, both, either };
	struct instruction {
		op kind;
		size_t left = 0, right = 0;
		uint64_t literal = 0;
	};
	struct input { std::string name; size_t width; };
	std::vector<input> reads;
	std::vector<instruction> program;
	std::map<std::string, size_t> roots;

	// A term denotes the singleton it would assign to the part's output.
	// A guard denotes the universe or the empty set. Unknown carries no
	// information, even when two unknowns meet.
	enum class set_kind { one, all, none, unknown };
	struct slot {
		set_kind kind;
		uint64_t value = 0;
		bool operator==(const slot&) const = default;
	};
	static slot combine(bool both, slot a, slot b) {
		const slot absorb{both ? set_kind::none : set_kind::all};
		const slot unit{both ? set_kind::all : set_kind::none};
		if (a == absorb || b == absorb) return absorb;
		if (a == unit) return b;
		if (b == unit || a == b) return a;
		return {set_kind::unknown};
	}

	template <NodeType node>
	bool compile(const interpreter<node>& i, const std::vector<stream_at>& needed);
	template <NodeType node>
	bool add_part(tref root, subtree_map<node, size_t>& index,
		subtree_set<node>& unseen);
};

inline std::optional<prepared_step::values> prepared_step::evaluate(
	const values& inputs) const
{
	if (roots.empty() || inputs.size() != reads.size()) return {};
	std::vector<slot> slots;
	slots.reserve(reads.size() + program.size());
	for (const auto& [name, width] : reads) {
		auto it = inputs.find(name);
		if (it == inputs.end()
			|| static_cast<size_t>(std::bit_width(it->second)) > width) return {};
		slots.push_back({set_kind::one, it->second});
	}
	for (const auto& ins : program) {
		if (ins.kind == op::literal) {
			slots.push_back({set_kind::one, ins.literal});
			continue;
		}
		const slot a = slots[ins.left], b = slots[ins.right];
		if (ins.kind == op::both || ins.kind == op::either) {
			slots.push_back(combine(ins.kind == op::both, a, b));
			continue;
		}
		// Comparisons consume two terms of the same modular type.
		const bool eq = ins.kind == op::eq || ins.kind == op::neq;
		const bool neg = ins.kind == op::neq || ins.kind == op::nlt;
		const bool test = eq ? a.value == b.value : a.value < b.value;
		slots.push_back({test != neg ? set_kind::all : set_kind::none});
	}
	values outputs;
	for (const auto& [name, root] : roots) {
		if (slots[root].kind != set_kind::one) return {};
		outputs.emplace(name, slots[root].value);
	}
	return outputs;
}

template <NodeType node>
result<std::optional<prepared_step>> prepared_step::make(interpreter<node>& i) {
	return with_budget<node>([&] {
		result<std::optional<prepared_step>> r;
		if (api<node>::released(i) || i.time_point || i.spec_revision()
			|| i.lookback || !i.memory.empty() || !i.fixed_inputs_.empty()
			|| !i.input_stream_sources.empty() || !i.output_stream_sources.empty()
			|| !i.ctx.input_remaps.empty() || !i.ctx.output_remaps.empty()
			|| i.ctx.console_input_factory || !output_prefer_param.empty()
			|| !dynamic_cast<solve_step_provider<node>*>(i.provider_.get()))
			return r.with_value(std::nullopt);
		TAU_TRY(auto needed, api<node>::get_inputs_for_step(i));
		prepared_step plan;
		if (!i.final_system || i.formula_time_point || i.outputs.empty()
			|| i.outputs.size() != i.step_spec.size()
			|| needed.size() != i.inputs.size() || !plan.compile(i, needed))
			return r.with_value(std::nullopt);
		return r.with_value(std::move(plan));
	});
}

template <NodeType node>
bool prepared_step::compile(const interpreter<node>& i,
	const std::vector<stream_at>& needed)
{
	using tau = tree<node>;
	auto width_of = [&](tref v) {
		// The context can retain tuple declarations from other rules.
		// Only a member of a tuple in this step needs grouped I/O.
		if (find_adt_stream_for_member(i.ctx, v)) return size_t{0};
		return pack_modular_width<node>(i.ctx.type_of(v));
	};
	constexpr size_t bits = std::numeric_limits<uint64_t>::digits;
	subtree_map<node, size_t> index;
	for (const auto& [v, _] : i.inputs) {
		const auto& name = get_var_name<node>(v);
		const size_t width = width_of(v);
		if (!width || width > bits || name == "this"
			|| std::ranges::find(needed, stream_at{name, 0}) == needed.end())
			return false;
		index.emplace(tau::build_in_var_at_t(get_var_name_node<node>(v),
			i.ctx.type_of(v)), reads.size());
		reads.push_back({name, width});
	}
	subtree_set<node> unseen;
	for (const auto& [v, _] : i.outputs) {
		const size_t width = width_of(v);
		if (!width || width > bits || get_var_name<node>(v) == "u"
			|| interpreter<node>::is_excluded_output(v))
			return false;
		unseen.emplace(tau::build_out_var_at_t(get_var_name_node<node>(v),
			i.ctx.type_of(v)));
	}

	for (const auto& part : i.step_spec) {
		if (part.size() != 1 || !add_part<node>(part.front(), index, unseen))
			return false;
	}
	return unseen.empty();
}

template <NodeType node>
bool prepared_step::add_part(tref root, subtree_map<node, size_t>& index,
	subtree_set<node>& unseen)
{
	using tau = tree<node>;
	// Share inputs, constants and guards across parts. A term can only
	// be a declared current input or an unsigned modular literal.
	auto load = [&](tref term) {
		if (index.contains(term)) return true;
		auto word = pack_modular_value<node>(tau::get(term).get_ba_type(), term);
		if (!word) return false;
		index.emplace(term, reads.size() + program.size());
		program.push_back({op::literal, 0, 0, *word});
		return true;
	};
	auto descend = [](tref n) { return !tau::get(n).is(tau::bf); };
	tref out = nullptr;
	auto emit = [&](tref n) {
		const auto& f = tau::get(n);
		if (!f.is(tau::wff)) return true;
		const auto& pred = f[0];
		op kind;
		switch (pred.get_type()) {
			case tau::wff_and: kind = op::both; break;
			case tau::wff_or:  kind = op::either; break;
			case tau::bf_eq:   kind = op::eq; break;
			case tau::bf_neq:  kind = op::neq; break;
			case tau::bf_lt:   kind = op::lt; break;
			case tau::bf_nlt:  kind = op::nlt; break;
			default: return false;
		}
		tref a = pred.first(), b = pred.second();
		if (kind == op::both || kind == op::either) {
			if (!index.contains(a) || !index.contains(b)) return false;
		} else {
			if (!pred[0].is(tau::bf) || !pred[1].is(tau::bf)
				|| pred[0].get_ba_type() != pred[1].get_ba_type()) return false;
			if (pred[1].is_output_variable()) std::swap(a, b);
			if (!load(b)) return false;
			// One distinct output per part, even on a cache hit.
			if (tau::get(a).is_output_variable()) {
				if (kind != op::eq || !unseen.contains(a)
					|| (out && !tau::subtree_equals(out, a))) return false;
				out = a;
				index.emplace(n, index.at(b));
				return true;
			}
			if (!load(a)) return false;
		}
		if (index.emplace(n, reads.size() + program.size()).second)
			program.push_back({kind, index.at(a), index.at(b)});
		return true;
	};
	bool ok = true;
	auto visit = [&](tref n) { ok = emit(n); return ok; };
	post_order<node>(root).search_unique(visit, descend);
	if (!ok || !out || !index.contains(root)) return false;
	unseen.erase(out);
	return roots.emplace(get_var_name<node>(out), index.at(root)).second;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PREPARED_STEP_H__
