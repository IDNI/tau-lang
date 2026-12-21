// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
#ifndef IDNI_TAU_FUNCTIONAL_BV_H
#define IDNI_TAU_FUNCTIONAL_BV_H

#include "tau_pack.h"
#include "api.h"
#include "tau_spec.h"

#ifdef TAU_PACK_HAS_BA_BV
#include "functional_bv_program.h"
#if __has_include("overflow_mode.h")
#include "overflow_mode.h"
#endif
#include <unordered_map>
namespace idni::tau_lang::functional_bv_detail {

// A prepared row uses arithmetic modulo 2^width. The session may
// instead request widened terms or explicit, non-wrapping arithmetic.
inline bool fixed_width() {
#if __has_include("overflow_mode.h")
	if (arith_overflow_off) return false;
#endif
	return !bv_widening;
}

template <NodeType N>
struct provider final : step_provider<N> {
	using T = tree<N>;
	using tt = typename T::traverser;
	program plan;
	struct binding { std::string name; index id; };
	std::vector<binding> inputs, outputs;
	size_t type = 0;
	std::uint32_t width = 0;

	// Tau may stop after a single output if simplification drops the last
	// input. Show that each requested stream can affect an output by finding
	// two rows differing in just that stream. Failure to find a pair declines
	// compilation. The probes do not establish the arithmetic identities.
	bool observes_inputs() const {
		if (inputs.empty() || inputs.size() > 16) return false;
		size_t work = 1u << 20;
		defined needed;
		for (size_t i = 0; i < inputs.size(); ++i) needed.set(i);
		auto compute = [&](const std::vector<word>& in, std::vector<word>& out) {
			if (work < plan.nodes.size()) return false;
			work -= plan.nodes.size();
			program::frame row(plan);
			for (size_t j = 0; j < inputs.size(); ++j) row.values[inputs[j].id] = in[j];
			if (!row.run()) return false;
			for (auto& o : outputs) out.push_back(row.values[o.id]);
			return true;
		};
		std::vector<word> probes{1, 0, plan.mask, word(2) & plan.mask, plan.mask >> (width / 2)};
		// A second, independent perturbation can expose a dependency
		// behind a guard comparing two otherwise equal streams.
		for (size_t m = 0; m <= inputs.size(); ++m)
		for (const word& fill : probes) {
			for (size_t k = 0; k <= inputs.size(); ++k) {
				std::vector<word> args(inputs.size(), fill);
				if (k) args[k-1] = fill == 0 ? 1 : 0;
				if (m) args[m-1] = plan.mask;
				std::vector<word> first;
				if (!compute(args, first)) return false;
				for (size_t j = 0; j < inputs.size(); ++j) {
					if (!needed[j]) continue;
					word saved = args[j];
					for (const word& x : probes) {
						if (x == saved) continue;
						args[j] = x;
						std::vector<word> second;
						if (!compute(args, second)) return false;
						if (first != second) {
							needed.reset(j);
							break;
						}
					}
					args[j] = saved;
				}
				if (needed.none()) return true;
			}
		}
		return false;
	}

	bool revisable() const override { return false; }
	std::optional<trefs> read_set(const trefs& vars) const override { return vars; }

	static bool number(tref ref, std::uint32_t bits, word& x) {
		const auto& n = T::get(ref);
		if (n.is(T::bf) && n.children_size() == 1) ref = n.first();
		const auto& leaf = T::get(ref);
		if (leaf.is(T::bf_f)) { x = 0; return true; }
		if (leaf.is(T::bf_t)) { x = (word(1) << bits)-1; return true; }
		if (!leaf.is(T::ba_constant)) return false;
		auto c = tt(ref) | tt::ba_constant;
		const auto* b = std::get_if<bv>(&c);
		return b && b->isBitVectorValue() && b->getSort().getBitVectorSize() == bits
			&& x.set_str(b->getBitVectorValue(10), 10) == 0;
	}

	result<std::optional<solution<N>>> produce(const trefs&, const assignment<N>& memory,
		int_t time, int_t) override
	{
		result<std::optional<solution<N>>> r;
		if (!fixed_width()) return r.with_error(code::invalid_state,
			"the prepared calculation requires fixed width arithmetic");
		program::frame row(plan);
		for (const auto& [name, id] : inputs) {
			auto it = memory.find(build_in_var_at_n<N>(name, time, type));
			if (it == memory.end() || !it->second || T::get(it->second).get_ba_type() != type
				|| !number(it->second, width, row.values[id]))
				return r.with_error(code::invalid_argument, "expected a current bitvector input");
		}
		if (!row.run()) return r.with_error(code::internal_error,
			"the computed outputs did not satisfy the step relation");
		solution<N> values;
		for (const auto& [name, id] : outputs) {
			auto v = cvc5_term_manager.mkBitVector(width, row.values[id].get_str(), 10);
			values.emplace(build_out_var_at_n<N>(name, time, type),
				T::get(T::bf, T::get_ba_constant(v, bv_type<N>(width))));
		}
		return r.with_value(std::optional<solution<N>>(std::move(values)));
	}
};

template <NodeType N>
struct reader {
	using T = tree<N>;
	provider<N>& dst;
	const io_context<N>& ctx;
	std::unordered_map<tref,index> ids;
	std::map<std::string,index> streams;
	defined outputs;

	index add(expr e) {
		auto& nodes = dst.plan.nodes;
		if (nodes.size() >= node_limit) return 0;
		nodes.push_back(std::move(e));
		return static_cast<index>(nodes.size()-1);
	}
	index variable(tref ref) {
		const auto& t = T::get(ref);
		if (!t.child_is(T::io_var) || t.children_size() != 1) return 0;
		const auto& v = t[0];
		if (v.children_size() != 2 || !v[0].is(T::var_name)
			|| !v[1].is(T::offset) || v[1].children_size() != 1
			|| !v[1][0].is(T::variable) || !v[1][0].child_is(T::var_name)
			|| get_var_name<N>(v[1][0].get()) != "t") return 0;
		const auto name = get_var_name<N>(ref);
		if (name.empty() || is_reserved_stream_name(name)) return 0;
		// An explicitly typed CLI term is bound to its declared stream
		// before direction tags are filled. Verify the binding below.
		const bool input = v.data() == 1 || (v.data() == 0 && name.front() == 'i');
		if ((!input && v.data() != 2 && v.data() != 0) || name.front() != (input ? 'i' : 'o')
			|| ctx.type_of(ref) != dst.type) return 0;
		auto key = canonize<N>(ref);
		if (!key || !(input ? ctx.inputs : ctx.outputs).contains(key)) return 0;
		if (auto it = streams.find(name); it != streams.end()) return it->second;
		if (streams.size() == stream_limit) return 0;
		index slot = static_cast<index>(streams.size());
		expr e{input ? op::input : op::output, slot};
		if (!input) { outputs.set(slot); e.reads.set(slot); }
		index id = add(std::move(e));
		streams.emplace(name, id);
		(input ? dst.inputs : dst.outputs).push_back({name, id});
		return id;
	}
	static op operation(size_t tag) {
		switch (tag) {
			case T::bf_add: return op::add;
			case T::bf_sub: return op::sub;
			case T::bf_mul: return op::mul;
			case T::bf_div: return op::div;
			case T::bf_min: return op::min;
			case T::bf_eq: return op::eq;
			case T::bf_neq: return op::ne;
			case T::bf_lt: return op::lt;
			case T::bf_lteq: return op::le;
			case T::bf_gt: return op::gt;
			case T::bf_gteq: return op::ge;
			case T::wff_neg: return op::neg;
			case T::wff_and: return op::both;
			case T::wff_or: return op::either;
			case T::wff_imply: return op::imply;
			default: return op::invalid;
		}
	}
	index parse(tref ref, unsigned depth) {
		if (!ref || depth > depth_limit) return 0;
		const auto& t = T::get(ref);
		if (t.is(T::bf) || t.is(T::wff)) {
			if (t.children_size() != 1 || (t.is(T::bf) && t.get_ba_type() != dst.type)) return 0;
			return parse(t.first(), depth+1);
		}
		if (auto it = ids.find(ref); it != ids.end()) return it->second;
		if (t.get_ba_type() && t.get_ba_type() != dst.type) return 0;
		index id = 0;
		if (t.is(T::variable)) id = variable(ref);
		else if (t.is(T::ba_constant) || t.is(T::bf_t) || t.is(T::bf_f)) {
			expr e{op::literal};
			if (t.get_ba_type() != dst.type || !dst.number(ref, dst.width, e.value)) return 0;
			id = add(std::move(e));
		} else {
			auto kind = operation(static_cast<size_t>(t.get_type()));
			bool unary = kind == op::neg;
			if (kind == op::invalid || t.children_size() != (unary ? 1u : 2u)) return 0;
			index a = parse(t.first(), depth+1);
			if (!a) return 0;
			index b = unary ? 0 : parse(t[1].get(), depth+1);
			if (!unary && !b) return 0;
			const auto& nodes = dst.plan.nodes;
			if ((nodes[a].kind >= op::eq) != (kind >= op::neg)
				|| (!unary && (nodes[b].kind >= op::eq) != (kind >= op::neg))) return 0;
			id = add({kind, a, b, nodes[a].reads | nodes[b].reads});
		}
		if (id) ids.emplace(ref, id);
		return id;
	}
	// A conjunction can be distributed under always by the Tau front end.
	index clauses(tref main, unsigned depth) {
		if (!main || depth > depth_limit || !remaining) return 0;
		--remaining;
		const auto& t = T::get(main);
		if (!t.is(T::wff) || t.children_size() != 1) return 0;
		if (t.child_is(T::wff_always) && t[0].children_size() == 1)
			return parse(t[0].first(), depth+1);
		if (t.child_is(T::wff_and) && t[0].children_size() == 2) {
			auto a = clauses(t[0].first(), depth+1);
			auto b = clauses(t[0][1].get(), depth+1);
			if (!a || !b) return 0;
			return add({op::both, a, b, dst.plan.nodes[a].reads | dst.plan.nodes[b].reads});
		}
		return parse(main, depth);
	}
	size_t remaining = node_limit;
	bool compile(tref main) {
		dst.plan.mask = (word(1) << dst.width)-1;
		dst.plan.root = clauses(main, 0);
		if (!dst.plan.root || dst.inputs.size() != ctx.inputs.size()
			|| dst.outputs.size() != ctx.outputs.size()) return false;
		defined seen;
		return compiler{dst.plan}.walk(dst.plan.root, seen, {}) && seen == outputs && dst.observes_inputs();
	}
};

// Inspect the typed formula without changing the session. A declined plan
// leaves the ordinary interpreter in charge of the whole run.
template <NodeType N>
std::shared_ptr<step_provider<N>> prepare(tref main) {
	if (!main || !fixed_width()) return {};
	auto& ctx = *definitions<N>::instance().get_io_context();
	if (ctx.inputs.empty() || ctx.outputs.empty() || !ctx.adt_streams.empty()
		|| !ctx.input_remaps.empty() || !ctx.output_remaps.empty()
		|| ctx.inputs.size()+ctx.outputs.size() > stream_limit) return {};
	auto type = ctx.type_of(ctx.inputs.begin()->first->get());
	if (!type || !is_bv_type_family<N>(type)) return {};
	auto bits = get_bv_width<N>(type);
	if (!bits.has_value() || !bits.value() || bits.value() > 256) return {};
	auto strategy = std::make_shared<provider<N>>();
	strategy->width = static_cast<std::uint32_t>(bits.value());
	strategy->type = type;
	reader<N> build{*strategy, ctx, {}, {}, {}};
	if (!build.compile(main)) return {};
	return strategy;
}

// Keep the diagnostics of the source formula even when no solver is built.
template <NodeType N>
result<interpreter<N>> make_run(tref main, std::shared_ptr<step_provider<N>> plan) {
	auto& ctx = *definitions<N>::instance().get_io_context();
	auto run = interpreter<N>::make_table_interpreter(ctx, std::move(plan), 0);
	if constexpr (requires { warn_implicit_always<N>(main, run); })
		warn_implicit_always<N>(main, run);
	return run;
}

} // namespace idni::tau_lang::functional_bv_detail
#endif
#endif
