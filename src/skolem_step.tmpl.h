// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// PROTOTYPE (stream N, not for a pull request): Skolem extraction for runs.
//
// With `skolem-run` on, a spec part of the final step system (the part as
// every step after the initial segment solves it) is solved for its outputs
// ONCE, as terms of the step's inputs, the earlier values it reads and the
// constants: for each path of its normal form, the outputs of step t get the
// terms of the maximal solution of the path's equations (the successive
// elimination of find_solution in maximum mode, carried out with the inputs
// left symbolic), the path applies where the eliminated equation E is 0, and
// a path with inequations has a second branch, the minimal solution, as
// solve_system tries them. A step then evaluates the conditions and terms on
// the step's values instead of normalizing and solving the step formula.
//
// Parts over one of the Boolean algebras sbf, tau and qint whose streams are
// all read relative to t are compiled: their equations by the successive
// elimination above, which is algebra-generic, and their inequations by the
// two extreme branches. The general branch of a path with inequations needs a
// splitter (tau, qint: solve_inequality_system_atomless) or minterm systems
// (sbf), which stay with the solver. bv, qlt and the other algebras are not
// compiled. A step falls back to the general solver (solve_step_provider)
// when a part is not compiled, during the warm-up, when a value the terms
// read is not in memory, when an evaluation does not reduce to a constant,
// and when a path with inequations is solvable but neither extreme solution
// satisfies them. Such a step runs exactly as without skolem-run: the probe
// of the alternatives is skipped only for a step the terms decide.

#ifndef __IDNI__TAU__SKOLEM_STEP_TMPL_H__
#define __IDNI__TAU__SKOLEM_STEP_TMPL_H__

// Included by interpreter.tmpl.h inside namespace idni::tau_lang, right
// after solve_step_provider.

template <NodeType node>
struct skolem_step_provider : solve_step_provider<node> {
	using tau = tree<node>;
	using base = solve_step_provider<node>;

	// One way to solve a path: the outputs of `vars` (relative, bf-wrapped)
	// get `terms`, where `cond` is 0 and every inequation of `neqs` is not
	// 0 once the terms are put in.
	struct branch {
		std::vector<htref> vars, terms, neqs;
		// per output, null or a term that is 0 exactly where no atom of the
		// path depends on the output: there today's solver no longer sees
		// it and the step gives it 0 (zero default), so the terms do too
		std::vector<htref> frees;
		htref cond;            // null: no condition
		bool fallback_if_solvable = false; // last branch of a path with
		                                   // inequations: solve generally
	};
	struct compiled {
		bool eligible = false;
		std::string why;
		std::vector<branch> branches;
		// the relative variables the terms read (bf-wrapped)
		std::vector<htref> params;
	};

	enum class outcome { solved, none, fallback };

	// spec part tree -> its compiled form; the htref keys keep them alive
	subtree_map<node, std::shared_ptr<compiled>> cache;
	std::vector<htref> pinned;
	size_t by_terms = 0, by_solver = 0, compiles = 0, eligible_parts = 0;
	// why a step went to the solver (TAU_SKOLEM_STATS)
	enum reason : size_t { warm_up, not_compiled, value_missing,
		not_ground, general_branch, reasons };
	size_t why_solver[reasons] = {};
	reason last_reason = warm_up;
	outcome fall(reason w) { last_reason = w; return outcome::fallback; }
	size_t verified = 0, verify_failed = 0;
	// TAU_SKOLEM_VERIFY: check every step the terms decide against the step
	// formula (substitute and normalize, as the solver path would)
	const bool verify = std::getenv("TAU_SKOLEM_VERIFY") != nullptr;

	~skolem_step_provider() override {
		if (std::getenv("TAU_SKOLEM_STATS"))
			std::fprintf(stderr, "skolem-run: %zu steps by terms, %zu by "
				"the solver, %zu parts compiled (%zu eligible); "
				"verified %zu, verification failed %zu\n",
				by_terms, by_solver, compiles, eligible_parts,
				verified, verify_failed);
		if (std::getenv("TAU_SKOLEM_STATS"))
			std::fprintf(stderr, "skolem-run: solver steps: %zu "
				"warm-up, %zu part not compiled, %zu value not in "
				"memory, %zu evaluation not ground, %zu general "
				"inequation branch\n", why_solver[warm_up],
				why_solver[not_compiled], why_solver[value_missing],
				why_solver[not_ground], why_solver[general_branch]);
		if (std::getenv("TAU_SKOLEM_STATS")) {
			std::map<std::string, size_t> not_compiled;
			for (const auto& [part, c] : cache)
				if (!c->eligible) ++not_compiled[c->why];
			std::string s;
			for (const auto& [why, n] : not_compiled)
				s += (s.empty() ? "" : ", ") + std::to_string(n)
					+ " " + why;
			if (!s.empty()) std::fprintf(stderr, "skolem-run: parts "
				"not compiled: %s\n", s.c_str());
		}
	}

	// Whether the values `all` satisfy every part of `step_spec` at `t`.
	bool check(const trefs& step_spec, const assignment<node>& memory,
		const solution<node>& all, int_t t)
	{
		assignment<node> m = memory;
		for (const auto& [k, v] : all) m[k] = v;
		for (tref part : step_spec) {
			auto at = update_to_time_point<node>(part, t);
			if (!at.has_value()) return false;
			auto n = normalize_non_temp<node>(
				rewriter::replace<node>(at.value(), m));
			if (!n.has_value() || !n.value()
				|| !tau::get(n.value()).equals_T())
			{
				std::fprintf(stderr, "skolem-run: step %lld: the "
					"values do not satisfy the step formula\n",
					(long long)t);
				return false;
			}
		}
		return true;
	}

	// The algebras the terms compile: Boolean algebras that solve_system
	// solves by its extreme solutions first. bv (arithmetic, cvc5), qlt
	// (points) and the others stay with the solver.
	static bool compiled_type(std::string tn) {
		if (!tn.empty() && tn[0] == ':') tn.erase(0, 1);
		return tn == "sbf" || tn == "tau" || tn == "qint";
	}

	static std::optional<tref> reduce(tref t) {
		auto x = bf_reduce_canonical<node>()(t);
		if (!x.has_value()) return std::nullopt;
		return x.value();
	}

	static bool has_var(tref t) {
		return tau::get(t).find_top(is_child<node, tau::variable>)
			!= nullptr;
	}

	static bool is_unknown(tref var_node) {
		// var_node: the `variable` node of an io var
		return !is_io_initial<node>(var_node)
			&& get_io_var_shift<node>(var_node) == 0
			&& !tau::get(var_node).is_input_variable();
	}

	// The unknowns of `t` in order of first appearance (bf-wrapped).
	static trefs unknowns_of(tref t) {
		trefs out;
		for (tref b : tau::get(t).select_top(is_child<node, tau::variable>)) {
			tref v = tau::get(b).first();
			if (!tau::get(v).child_is(tau::io_var)) continue;
			if (!is_unknown(v)) continue;
			if (std::none_of(out.begin(), out.end(), [&](tref w) {
				return tau::subtree_equals(w, b); })) out.push_back(b);
		}
		return out;
	}

	// Successive elimination as find_solution does it, the parameters kept:
	// eliminate the first unknown of f, recurse on g h, assign back
	// x := g' (maximum) or h (minimum) under the deeper assignments, every
	// unknown not assigned keeping its seed (1 or 0). Returns the condition
	// (the eliminated f, 0 where the equation has a solution) and the terms.
	static std::optional<tref> eliminate(tref f, bool maximum,
		subtree_map<node, tref>& sub, const trefs& all)
	{
		trefs us = unknowns_of(f);
		if (us.empty()) return f;
		tref x = us[0];
		const size_t tid = find_ba_type<node>(x);
		tref g = rewriter::replace<node>(f, x, tau::_1(tid));
		tref h = rewriter::replace<node>(f, x, tau::_0(tid));
		auto gh = reduce(tau::build_bf_and(g, h));
		if (!gh) return std::nullopt;
		auto cond = eliminate(*gh, maximum, sub, all);
		if (!cond) return std::nullopt;
		// as find_solution: an unknown not assigned yet (it left g h)
		// keeps its seed, 1 in maximum mode and 0 in minimum mode
		subtree_map<node, tref> m = sub;
		for (tref u : all)
			if (!tau::subtree_equals(u, x) && !m.contains(u))
				m.emplace(u, maximum ? tau::_1(find_ba_type<node>(u))
					: tau::_0(find_ba_type<node>(u)));
		auto val = reduce(rewriter::replace<node>(maximum
			? tau::build_bf_neg(g) : h, m));
		if (!val) return std::nullopt;
		sub[x] = *val;
		return cond;
	}

	// Join over the 0/1 points of the unknowns `others` of the difference
	// of each atom of `atoms` at x = 1 and x = 0: 0 exactly where no atom
	// depends on x (verification theorem). null when there are too many
	// unknowns, or when every atom depends on x everywhere.
	static tref free_condition(tref x, const trefs& others,
		const trefs& atoms)
	{
		if (others.size() > 5) return nullptr;
		const size_t tid = find_ba_type<node>(x);
		trefs ds;
		for (tref a : atoms) {
			tref d = tau::build_bf_xor(
				rewriter::replace<node>(a, x, tau::_1(tid)),
				rewriter::replace<node>(a, x, tau::_0(tid)));
			for (size_t m = 0; m < (size_t(1) << others.size()); ++m) {
				subtree_map<node, tref> pt;
				for (size_t j = 0; j < others.size(); ++j)
					pt.emplace(others[j], (m >> j) & 1
						? tau::_1(find_ba_type<node>(others[j]))
						: tau::_0(find_ba_type<node>(others[j])));
				ds.push_back(rewriter::replace<node>(d, pt));
			}
		}
		if (ds.empty()) return nullptr;
		auto z = reduce(ds.size() == 1 ? ds[0] : tau::build_bf_or(ds, tid));
		if (!z || tau::get(*z).equals_1()) return nullptr;
		return *z;
	}

	std::shared_ptr<compiled> compile(tref part) {
		auto c = std::make_shared<compiled>();
		++compiles;
		auto no = [&](std::string why) { c->why = std::move(why); return c; };
		if (mentions_ltl_state_var<node>(part)) return no("ltl state");
		std::optional<size_t> part_type;
		for (tref b : tau::get(part).select_top(
			is_child<node, tau::variable>))
		{
			tref v = tau::get(b).first();
			if (!tau::get(v).child_is(tau::io_var))
				return no("a variable that is not a stream");
			if (is_io_initial<node>(v)) return no("a fixed step");
			const std::string& name = get_var_name<node>(v);
			if (name == "u" || name == "this") return no("u or this");
			const size_t tid = find_ba_type<node>(b);
			auto tn = get_ba_type_name<node>(tid);
			if (!tn.has_value()) return no("type");
			if (!compiled_type(tn.value()))
				return no("an algebra the terms do not compile ("
					+ name + tn.value() + ")");
			// the equations of one type squeeze into one equation; a
			// part over several types would need a system per type
			if (part_type && *part_type != tid)
				return no("streams of more than one type");
			part_type = tid;
		}
		if (tau::get(part).find_top(is_temporal_quantifier<node>))
			return no("temporal operator");
		auto nf = normalize_non_temp<node>(part);
		if (!nf.has_value() || !nf.value()) return no("normalization");
		subtree_set<node> params;
		for (tref path : expression_paths<node>(nf.value())) {
			auto pn = normalize_non_temp<node>(path);
			if (!pn.has_value() || !pn.value()) return no("path");
			tref p = pn.value();
			if (tau::get(p).equals_F()) continue;
			trefs eqs, neqs;
			if (!tau::get(p).equals_T())
			for (tref a : get_cnf_wff_clauses<node>(p)) {
				const auto& at = tau::get(a);
				if (at.equals_T()) continue;
				if (!at.is(tau::wff) || !(at.child_is(tau::bf_eq)
					|| at.child_is(tau::bf_neq)))
					return no("an atom that is no (in)equation");
				tref d = tau::build_bf_xor(at[0].first(),
					at[0].second());
				(at.child_is(tau::bf_eq) ? eqs : neqs).push_back(d);
			}
			trefs us = unknowns_of(p);
			tref f = eqs.empty() ? nullptr
				: eqs.size() == 1 ? eqs[0]
				: tau::build_bf_or(eqs, find_ba_type<node>(eqs[0]));
			auto add_branch = [&](bool maximum) -> bool {
				subtree_map<node, tref> sub;
				branch br;
				if (f) {
					auto rf = reduce(f);
					if (!rf) return false;
					auto cond = eliminate(*rf, maximum, sub, us);
					if (!cond) return false;
					if (!tau::get(*cond).equals_0())
						br.cond = tau::geth(*cond);
				}
				for (tref x : us) {
					tref val = nullptr;
					if (auto it = sub.find(x); it != sub.end())
						val = it->second;
					else val = maximum ? tau::_1(find_ba_type<node>(x))
						: tau::_0(find_ba_type<node>(x));
					br.vars.push_back(tau::geth(x));
					br.terms.push_back(tau::geth(val));
					trefs others, atoms(eqs);
					for (tref y : us)
						if (!tau::subtree_equals(x, y)) others.push_back(y);
					atoms.insert(atoms.end(), neqs.begin(), neqs.end());
					tref z = free_condition(x, others, atoms);
					br.frees.push_back(z ? tau::geth(z) : htref());
				}
				for (tref g : neqs) br.neqs.push_back(tau::geth(g));
				c->branches.push_back(std::move(br));
				return true;
			};
			if (!add_branch(true)) return no("elimination");
			if (!neqs.empty()) {
				if (!add_branch(false)) return no("elimination");
				c->branches.back().fallback_if_solvable = true;
			}
		}
		// the parameters: every stream variable that is not an unknown
		auto collect = [&](tref t) {
			for (tref b : tau::get(t).select_top(
				is_child<node, tau::variable>))
				if (!is_unknown(tau::get(b).first())) params.insert(b);
		};
		for (const auto& br : c->branches) {
			for (const auto& z : br.frees) if (z) collect(z->get());
			if (br.cond) collect(br.cond->get());
			for (const auto& t : br.terms) collect(t->get());
			for (const auto& g : br.neqs) collect(g->get());
		}
		for (tref p : params) c->params.push_back(tau::geth(p));
		c->eligible = true;
		++eligible_parts;
		return c;
	}

	std::shared_ptr<compiled> get(tref part) {
		if (auto it = cache.find(part); it != cache.end()) return it->second;
		pinned.push_back(tau::geth(part));
		auto c = compile(part);
		LOG_DEBUG << "skolem-run: part " << (c->eligible ? "compiled, "
			: "not compiled (") << (c->eligible ? std::to_string(
			c->branches.size()) + " branches" : c->why + ")") << ": "
			<< LOG_FM(part);
		cache.emplace(part, c);
		return c;
	}

	// Evaluates the compiled part at step `t` under `mem`.
	outcome evaluate(const compiled& c, const assignment<node>& mem, int_t t,
		solution<node>& out)
	{
		subtree_map<node, tref> vals;
		for (const auto& ph : c.params) {
			auto at = update_to_time_point<node>(ph->get(), t);
			if (!at.has_value()) return fall(value_missing);
			auto it = mem.find(at.value());
			if (it == mem.end()) return fall(value_missing);
			vals.emplace(ph->get(), it->second);
		}
		auto ground = [&](tref term, const subtree_map<node, tref>& m)
			-> std::optional<tref>
		{
			auto v = reduce(rewriter::replace<node>(term, m));
			if (!v || has_var(*v)) return std::nullopt;
			return v;
		};
		for (const auto& br : c.branches) {
			if (br.cond) {
				auto e = ground(br.cond->get(), vals);
				if (!e) return fall(not_ground);
				if (!tau::get(*e).equals_0()) continue; // path unsolvable
			}
			subtree_map<node, tref> with = vals;
			std::vector<std::pair<tref, tref>> got;
			for (size_t i = 0; i < br.vars.size(); ++i) {
				auto v = ground(br.terms[i]->get(), vals);
				if (!v) return fall(not_ground);
				if (br.frees[i]) {
					auto z = ground(br.frees[i]->get(), vals);
					if (!z) return fall(not_ground);
					if (tau::get(*z).equals_0()) v = tau::_0(
						find_ba_type<node>(br.vars[i]->get()));
				}
				with[br.vars[i]->get()] = *v;
				got.emplace_back(br.vars[i]->get(), *v);
			}
			bool ok = true;
			for (const auto& g : br.neqs) {
				auto e = ground(g->get(), with);
				if (!e) return fall(not_ground);
				if (tau::get(*e).equals_0()) { ok = false; break; }
			}
			if (!ok) {
				if (br.fallback_if_solvable)
					return fall(general_branch);
				continue;
			}
			for (auto& [var, v] : got) {
				auto at = update_to_time_point<node>(var, t);
				if (!at.has_value()) return fall(value_missing);
				out.emplace(at.value(), v);
			}
			return outcome::solved;
		}
		return outcome::none;
	}

	// The terms' decision of step `t`: the outputs of every part, an empty
	// solution inside when no branch of a part applies (the step has no
	// solution), or nullopt when the solver must decide the step.
	std::optional<std::optional<solution<node>>> evaluate_step(
		const trefs& step_spec, const assignment<node>& memory,
		int_t time_point, int_t formula_time_point)
	{
		if (time_point != formula_time_point) {
			last_reason = warm_up;
			return std::nullopt;
		}
		std::vector<std::shared_ptr<compiled>> parts;
		for (tref part : step_spec) {
			auto c = get(part);
			if (!c->eligible) {
				last_reason = not_compiled;
				return std::nullopt;
			}
			parts.push_back(c);
		}
		assignment<node> local_memory = memory;
		solution<node> all;
		for (const auto& c : parts) {
			solution<node> out;
			switch (evaluate(*c, local_memory, time_point, out)) {
			case outcome::fallback: return std::nullopt;
			case outcome::none:
				return std::optional<solution<node>>();
			case outcome::solved: break;
			}
			for (auto& [var, v] : out) {
				local_memory.emplace(var, v);
				all.emplace(var, v);
			}
		}
		return std::optional<solution<node>>(std::move(all));
	}

	// The terms' decision of the step, taken before the probe
	// (decide_step) and kept for produce: nullopt when the solver decides.
	struct decided_step {
		int_t time_point;
		trefs parts;
		std::optional<std::optional<solution<node>>> e;
	};
	std::optional<decided_step> decided;

	// Called by interpreter::step before the probe of the alternatives,
	// when every part has one alternative: whether the terms decide the
	// step. Only then is the probe skipped. Otherwise the step runs as
	// without skolem-run, the probe and then the solver, so it makes the
	// same solver calls, and the fresh constants they number (<:splitN>)
	// and the ledger of fresh atomless values stay the same.
	bool decide_step(const trefs& parts, const assignment<node>& memory,
		int_t time_point, int_t formula_time_point)
	{
		auto e = evaluate_step(parts, memory, time_point,
			formula_time_point);
		const bool decides = e.has_value();
		decided = decided_step{ time_point, parts, std::move(e) };
		return decides;
	}

	result<std::optional<solution<node>>> produce(
		const trefs& step_spec, const assignment<node>& memory,
		int_t time_point, int_t formula_time_point) override
	{
		result<std::optional<solution<node>>> r;
		std::optional<std::optional<solution<node>>> e;
		if (decided && decided->time_point == time_point
			&& decided->parts == step_spec)
			e = std::move(decided->e);
		else e = evaluate_step(step_spec, memory, time_point,
			formula_time_point);
		decided.reset();
		if (!e) {
			++by_solver;
			++why_solver[last_reason];
			return base::produce(step_spec, memory, time_point,
				formula_time_point);
		}
		++by_terms;
		if (!*e) return r.with_value(std::nullopt);
		if (verify) {
			if (check(step_spec, memory, **e, time_point)) ++verified;
			else ++verify_failed;
		}
		return r.with_value(std::move(*e));
	}
};

#endif // __IDNI__TAU__SKOLEM_STEP_TMPL_H__
