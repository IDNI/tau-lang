// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_DEFINITIONAL_ELIMINATION_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_DEFINITIONAL_ELIMINATION_TMPL_H__

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "bv_definitional_elimination"

namespace idni::tau_lang {

// Declared here as well: the plugin may be compiled ahead of the normal-form
// headers that define them.
template <NodeType node> tref to_nnf(tref fm);
template <NodeType node> tref order_atoms_to_literals(tref fm);

namespace bv_defelim_detail {

// The brute-force check below evaluates every assignment of up to this many
// atoms; the shift below would overflow past it.
inline constexpr size_t hard_atom_cap = 30;

// An atom of a propositional skeleton by its index, plain or negated.
struct lit { size_t v; bool neg; };

// One step of a compiled propositional skeleton: a constant, the atom `a` or
// its negation, or the conjunction or disjunction of the gates `a` and `b`.
struct gate {
	enum { top, bottom, atom, negated, conj, disj } kind;
	size_t a, b;
};

// The effective caps: the option values, the atom cap 0 (the option's
// "default") or above hard_atom_cap reading hard_atom_cap.
inline size_t clause_cap() { return bv_defelim_max_clauses; }
inline size_t atom_cap() {
	// 0 would stop every elimination at once; the option documents 0 = 30.
	if (bv_defelim_max_atoms == 0) return hard_atom_cap;
	return std::min<size_t>(bv_defelim_max_atoms, hard_atom_cap);
}
inline size_t subset_cap() { return bv_defelim_max_subset; }
inline size_t round_cap() { return bv_defelim_max_rounds; }

} // namespace bv_defelim_detail

// Identities used, in order:
//   (1) clauses with the same witness merge:
//         (D1 || x = c) && (D2 || x = c)  ==  ((D1 && D2) || x = c)
//   (2) a clause set whose D-conjunction is unsatisfiable forces x in every
//       cell; with pairwise-valid D_i || D_j the cells are exclusive and
//         ex x (/\_i (D_i || x = c_i) && psi(x))  ==  \/_i (!D_i && psi[x := c_i])
//       (non-exclusive cells keep the consistency atoms D_j || c_i = c_j;
//       without readers the right-hand side is T);
//   (3) same-kind binders commute, so a definition found in an inner scope
//       of the block may be used as long as x occurs only inside that scope.
// The propositional checks are a bounded brute force over the atoms of the
// guards in canonical spelling (order atoms as `<`, a bitvector `a <= b` as
// `!(b < a)`, then NNF), so `42 !< x` and `x !<= 42` are one atom in two
// polarities. Flattening of `D || (A && B)` into `(D || A), (D || B)` is
// capped, and a clause beyond the cap is a reader. Nothing else is touched.
//
// Most of its work reads trees and builds no node, so the polls of the tree
// store do not reach it: every loop and recursion below polls the limits of
// the command itself (poll_limits, global_limits.h). On a block of a few
// thousand binders, as the fixpoint implication of an always part that
// looks back 2000 steps gives, the elimination takes minutes, and a time
// limit must end it.
template <NodeType node>
tref bv_definitional_block_elimination(tref root, subtree_set<node>* settled) {
	using tau = tree<node>;
	using namespace bv_defelim_detail;
	LOG_TRACE << "bv_definitional_block_elimination/root: " << LOG_FM(root);
	auto is_wff_of = [](tref n, auto nt) {
		const tau& t = tau::get(n);
		return t.is(tau::wff) && t.child_is(nt);
	};
	auto lhs = [](tref n) { return tau::get(n)[0].first(); };
	auto rhs = [](tref n) { return tau::get(n)[0].second(); };
	// Whether the subtree n holds the subtree x (contains(n, x)), with the
	// answer kept for every subtree of n the search visits. The scopes of a
	// block nest and their conjuncts are subtrees of them, and each binder
	// asks of each of them every round: a search from scratch each time
	// walked the inner scopes again for every scope around them, and a run
	// of 21 steps of a bv[1] alternation spent minutes here. A tree is never
	// changed, so an answer stays true for the whole elimination.
	std::unordered_map<tref, std::unordered_map<tref, bool>> holds_memo;
	auto holds = [&holds_memo](tref n, tref x) -> bool {
		auto& memo = holds_memo[x];
		if (auto it = memo.find(n); it != memo.end()) return it->second;
		// post order: a node's answer once each of its children has one
		std::vector<std::pair<tref, bool>> stack{ { n, false } };
		while (!stack.empty()) {
			poll_limits();
			const auto [m, expanded] = stack.back();
			if (memo.contains(m)) { stack.pop_back(); continue; }
			if (tau::subtree_equals(m, x)) {
				memo.emplace(m, true);
				stack.pop_back();
				continue;
			}
			if (!expanded) {
				stack.back().second = true;
				for (tref c : tau::get(m).children())
					if (!memo.contains(c)) stack.push_back({ c, false });
				continue;
			}
			bool found = false;
			for (tref c : tau::get(m).children())
				if (memo.at(c)) { found = true; break; }
			memo.emplace(m, found);
			stack.pop_back();
		}
		return memo.at(n);
	};
	std::function<void(tref, std::vector<tref>&)> conjuncts =
		[&](tref s, std::vector<tref>& out) {
			poll_limits();
			if (is_wff_of(s, tau::wff_and)) {
				conjuncts(lhs(s), out); conjuncts(rhs(s), out);
			} else out.push_back(s);
		};
	std::function<void(tref, std::vector<tref>&)> disjuncts =
		[&](tref s, std::vector<tref>& out) {
			poll_limits();
			if (is_wff_of(s, tau::wff_or)) {
				disjuncts(lhs(s), out); disjuncts(rhs(s), out);
			} else out.push_back(s);
		};
	auto or_of = [&](const std::vector<tref>& ds) -> tref {
		return ds.size() == 1 ? ds[0] : tau::build_wff_or(ds);
	};
	auto and_of = [&](const std::vector<tref>& cs) -> tref {
		return cs.size() == 1 ? cs[0] : tau::build_wff_and(cs);
	};
	// The value of `var` when the term `b` -- a bf holding var once, as an
	// operand of a chain of `+` and `-` -- equals the term `s`, as a bf; null
	// when var sits anywhere else in b (under a product, a shift, a cast,
	// twice) or when s or an operand off the path mentions it. The path
	// carries var with coefficient +1 or -1, a unit of Z/2^w, so every step
	// is invertible: `l + x = s` gives `x = s - l`, `x - r = s` gives
	// `x = s + r`, `l - x = s` gives `x = l - s`. The caller knows that b
	// contains var, so the operand off the path is the only one searched.
	std::function<tref(tref, tref, tref)> solve_unit_sum =
		[&](tref var, tref b, tref s) -> tref {
			poll_limits();
			const tau& t = tau::get(b);
			if (!t.is(tau::bf)) return nullptr;
			const tau& op = t[0];
			if (op == tau::get(var)) return s;
			if (op.is(tau::bf_parenthesis))
				return solve_unit_sum(var, op[0].get(), s);
			if (!op.is(tau::bf_add) && !op.is(tau::bf_sub)) return nullptr;
			const bool add = op.is(tau::bf_add);
			tref l = op[0].get(), r = op[1].get();
			if (!holds(r, var))
				return solve_unit_sum(var, l, add
					? tau::build_bf_sub(s, r) : tau::build_bf_add(s, r));
			if (holds(l, var)) return nullptr;
			return solve_unit_sum(var, r, add
				? tau::build_bf_sub(s, l) : tau::build_bf_sub(l, s));
		};
	// `d` is `var = w` or `w = var` with w free of var, or an equation that
	// holds var once as a +-1 summand (`t1 + var + t2 = s`, solved to
	// `var = s - t1 - t2`): w as a term and as the bf node holding it.
	auto is_eq_of = [&](tref d, tref var, tref& t_out, tref& bf_out) -> bool {
		const tau& td = tau::get(d);
		if (!(td.is(tau::wff) && td.child_is(tau::bf_eq))) return false;
		const tau& atom = td[0];
		tref l = atom[0][0].get(), r = atom[1][0].get();
		const bool lv = tau::get(l) == tau::get(var);
		const bool rv = tau::get(r) == tau::get(var);
		if (lv && rv) return false;
		if (lv != rv) {
			tref w = lv ? r : l;
			if (holds(w, var)) return false;
			t_out = w; bf_out = lv ? atom[1].get() : atom[0].get();
			return true;
		}
		// Exact arithmetic (bv_widening) is no ring: x + y = s there does
		// not say x = s - y once the sum has grown past the type.
		if (bv_widening) return false;
		const bool lc = holds(atom[0].get(), var);
		const bool rc = holds(atom[1].get(), var);
		if (lc == rc) return false;
		tref v = lc ? solve_unit_sum(var, atom[0].get(), atom[1].get())
			: solve_unit_sum(var, atom[1].get(), atom[0].get());
		if (!v) return false;
		t_out = tau::get(v)[0].get(); bf_out = v;
		return true;
	};
	// Canonical spelling of a guard for the propositional checks. `a <= b`
	// becomes `!(b < a)` only over a bitvector type: the two atoms are
	// complementary in a total order and not in general.
	subtree_unordered_map<node, tref> canon_cache;
	auto canon = [&](tref g) -> tref {
		if (auto it = canon_cache.find(g); it != canon_cache.end())
			return it->second;
		tref h = order_atoms_to_literals<node>(g);
		auto le_to_lt = [&](tref m) -> tref {
			const tau& tm = tau::get(m);
			if (tm.is(tau::wff) && tm.child_is(tau::bf_lteq)) {
				const size_t type = find_ba_type<node>(m);
				if (type == 0 || !is_bv_type_family<node>(type)) return m;
				const tau& atom = tm[0];
				return tau::build_wff_neg(
					tau::build_bf_lt(atom.second(), atom.first()));
			}
			return m;
		};
		h = pre_order<node>(h).apply_unique(le_to_lt);
		return canon_cache[g] = to_nnf<node>(h);
	};
	// Flatten a clause mentioning x: D || (A && B) -> (D || A), (D || B),
	// recursively on the x side only, up to the clause cap.
	std::function<bool(tref, tref, std::vector<std::vector<tref>>&)> flatten =
		[&](tref var, tref c, std::vector<std::vector<tref>>& out) -> bool {
			poll_limits();
			if (out.size() > clause_cap()) return false;
			std::vector<tref> ds; disjuncts(c, ds);
			for (size_t i = 0; i < ds.size(); ++i) {
				if (is_wff_of(ds[i], tau::wff_and) && holds(ds[i], var)) {
					std::vector<tref> parts; conjuncts(ds[i], parts);
					for (tref p : parts) {
						std::vector<tref> rebuilt(ds.begin(), ds.end());
						rebuilt[i] = p;
						if (!flatten(var, or_of(rebuilt), out)) return false;
					}
					return true;
				}
			}
			out.push_back(ds);
			return out.size() <= clause_cap();
		};
	// D || x = c; D == nullptr is a bare equation; cbf is c as a bf; orig
	// is the flat clause.
	struct dclause { tref D; tref c; tref cbf; tref orig; };
	auto classify = [&](tref var, const std::vector<tref>& ds, dclause& dc) -> bool {
		int eqpos = -1; tref w = nullptr, wbf = nullptr;
		for (size_t i = 0; i < ds.size(); ++i) {
			if (!holds(ds[i], var)) continue;
			tref w2 = nullptr, w2bf = nullptr;
			if (eqpos >= 0 || !is_eq_of(ds[i], var, w2, w2bf)) return false;
			eqpos = static_cast<int>(i); w = w2; wbf = w2bf;
		}
		if (eqpos < 0) return false;
		std::vector<tref> rest;
		for (size_t i = 0; i < ds.size(); ++i)
			if (static_cast<int>(i) != eqpos) rest.push_back(ds[i]);
		dc = { rest.empty() ? nullptr : or_of(rest), w, wbf, or_of(ds) };
		return true;
	};
	auto is_bv_var = [&](tref v) {
		const size_t vt = tau::get(v).get_ba_type();
		return vt != 0 && is_bv_type_family<node>(vt);
	};
	// `end` is one past the last binder nested in this one's scope.
	struct binder { tref bnode; tref var; tref scope; size_t end; };
	// The `ex` binders in conjunct position under n0, outermost first: in
	// depth-first order, so the binders nested in one follow it.
	auto collect = [&](tref n0) {
		std::vector<binder> out;
		std::vector<std::pair<tref, size_t>> st{ { n0, SIZE_MAX } };
		std::vector<size_t> parent;
		while (!st.empty()) {
			poll_limits();
			auto [n, p] = st.back(); st.pop_back();
			if (!is_wff_of(n, tau::wff_ex)) continue;
			const tau& t = tau::get(n);
			parent.push_back(p);
			out.push_back({ n, t[0].first(), t[0].second(), 0 });
			std::vector<tref> cs; conjuncts(t[0].second(), cs);
			for (tref c : cs) if (is_wff_of(c, tau::wff_ex))
				st.push_back({ c, out.size() - 1 });
		}
		for (size_t i = out.size(); i-- > 0; ) {
			out[i].end = std::max(out[i].end, i + 1);
			if (parent[i] != SIZE_MAX)
				out[parent[i]].end = std::max(out[parent[i]].end,
					out[i].end);
		}
		return out;
	};
	// Rebuild the block along its binder chain only -- wff_and children and
	// binder scopes -- replacing each binder node b by fn(b) where fn
	// returns something else. Positions off the chain (a copy of a scope
	// under a negation, say) are never touched.
	std::function<tref(tref, const std::function<tref(tref)>&)> along =
		[&](tref n, const std::function<tref(tref)>& fn) -> tref {
			poll_limits();
			if (is_wff_of(n, tau::wff_and)) {
				tref l = along(lhs(n), fn), r = along(rhs(n), fn);
				return (l == lhs(n) && r == rhs(n)) ? n : tau::build_wff_and(l, r);
			}
			if (is_wff_of(n, tau::wff_ex)) {
				tref m = fn(n);
				if (m != n) return m;
				tref sc = along(rhs(n), fn);
				return sc == rhs(n) ? n : tau::build_wff_ex(lhs(n), sc, false);
			}
			return n;
		};
	// Propositional unsatisfiability of /\ D_i over canonical atoms
	// (complementary spellings are one variable's two polarities).
	subtree_unordered_map<node, bool> unsat_memo;
	auto prop_unsat_raw = [&](const std::vector<tref>& Ds) -> bool {
		std::vector<tref> atoms;
		subtree_unordered_map<node, size_t> index;   // canonical positive atom -> index
		auto atom_of = [&](tref a) -> std::optional<lit> {
			tref ca = canon(a);
			const tau& t = tau::get(ca);
			bool neg = false; tref pos = ca;
			if (t.is(tau::wff) && t.child_is(tau::wff_neg)) { neg = true; pos = t[0].first(); }
			if (auto it = index.find(pos); it != index.end()) return lit{ it->second, neg };
			tref npos = canon(tau::build_wff_neg(pos));
			if (auto it = index.find(npos); it != index.end()) return lit{ it->second, !neg };
			if (atoms.size() >= atom_cap()) return std::nullopt;
			index.emplace(pos, atoms.size()); atoms.push_back(pos);
			return lit{ atoms.size() - 1, neg };
		};
		// Each formula compiles to gates, every gate after the gates it
		// reads. They are data and not closures over closures: cl overflows
		// its stack on a std::function here that builds evaluators from
		// captured evaluators.
		std::vector<gate> gates;
		const size_t undecided = SIZE_MAX;
		std::function<size_t(tref)> compile = [&](tref f) -> size_t {
			const tau& t = tau::get(f);
			auto add = [&](gate g) { gates.push_back(g); return gates.size() - 1; };
			if (t.is(tau::wff) && (t.child_is(tau::wff_and) || t.child_is(tau::wff_or))) {
				const size_t a = compile(lhs(f)), b = compile(rhs(f));
				if (a == undecided || b == undecided) return undecided;
				return add({ t.child_is(tau::wff_and) ? gate::conj : gate::disj, a, b });
			}
			if (t.equals_T()) return add({ gate::top, 0, 0 });
			if (t.equals_F()) return add({ gate::bottom, 0, 0 });
			if (!is_atomic_fm<node>(f)
				&& !(t.is(tau::wff) && t.child_is(tau::wff_neg))) return undecided;
			auto l = atom_of(f);
			if (!l) return undecided;
			return add({ l->neg ? gate::negated : gate::atom, l->v, 0 });
		};
		std::vector<size_t> fs;
		for (tref D : Ds) {
			const size_t c = compile(D);
			if (c == undecided) return false;   // not decided: not refuted
			fs.push_back(c);
		}
		const uint32_t n = static_cast<uint32_t>(atoms.size());
		std::vector<char> value(gates.size());
		for (uint32_t m = 0; m < (1u << n); ++m) {
			poll_limits();
			for (size_t g = 0; g < gates.size(); ++g) {
				const gate& x = gates[g];
				switch (x.kind) {
					case gate::top: value[g] = 1; break;
					case gate::bottom: value[g] = 0; break;
					case gate::atom: value[g] = (m >> x.a) & 1u; break;
					case gate::negated: value[g] = !((m >> x.a) & 1u); break;
					case gate::conj: value[g] = value[x.a] && value[x.b]; break;
					case gate::disj: value[g] = value[x.a] || value[x.b]; break;
				}
			}
			bool all = true;
			for (size_t f : fs) if (!value[f]) { all = false; break; }
			if (all) return false;   // a satisfying assignment: not refuted
		}
		return true;
	};
	auto prop_unsat = [&](const std::vector<tref>& Ds) -> bool {
		for (tref D : Ds) if (!D) return true;   // a bare equation always forces
		tref key = and_of(Ds);
		if (auto it = unsat_memo.find(key); it != unsat_memo.end()) return it->second;
		return unsat_memo[key] = prop_unsat_raw(Ds);
	};
	struct def {
		tref scope;                   // the block scope the definition sits in
		std::vector<tref> consumed;   // its conjuncts that hold the defining clauses
		std::vector<dclause> defs;    // the chosen clauses D_i || x = c_i
		std::vector<tref> readers;    // every other piece mentioning x
	};
	// Cache per (var, scope): a scope changes its tref once something was
	// substituted in it.
	std::map<std::pair<tref, tref>, std::optional<def>> def_cache;
	auto find_def_in_scope = [&](tref var, const binder& b, def& d) -> bool {
		const std::pair<tref, tref> key{ var, b.scope };
		if (auto it = def_cache.find(key); it != def_cache.end()) {
			if (it->second) { d = *it->second; return true; }
			return false;
		}
		std::vector<tref> cs; conjuncts(b.scope, cs);
		def cand{ b.scope, {}, {}, {} };
		for (tref c : cs) {
			if (!holds(c, var)) continue;
			std::vector<std::vector<tref>> flat;
			if (!flatten(var, c, flat)) { cand.readers.push_back(c); continue; }
			std::vector<dclause> cdefs; std::vector<tref> creaders;
			for (auto& ds : flat) {
				dclause dc;
				if (classify(var, ds, dc)) cdefs.push_back(dc);
				else creaders.push_back(or_of(ds));
			}
			// A pure reader clause stays as it is.
			if (cdefs.empty()) { cand.readers.push_back(c); continue; }
			cand.consumed.push_back(c);
			cand.defs.insert(cand.defs.end(), cdefs.begin(), cdefs.end());
			cand.readers.insert(cand.readers.end(), creaders.begin(), creaders.end());
		}
		if (cand.defs.empty()) { def_cache[key] = std::nullopt; return false; }
		// (1) merge clauses with the same witness c
		struct merged { tref D; tref c; tref cbf; std::vector<tref> origs; bool dfalse; };
		std::vector<merged> ms; subtree_unordered_map<node, size_t> by_c;
		for (const dclause& dc : cand.defs) {
			auto it = by_c.find(dc.cbf);
			if (it == by_c.end()) {
				by_c.emplace(dc.cbf, ms.size());
				ms.push_back({ dc.D, dc.c, dc.cbf, { dc.orig }, dc.D == nullptr });
				continue;
			}
			merged& m = ms[it->second]; m.origs.push_back(dc.orig);
			if (m.dfalse || dc.D == nullptr) { m.dfalse = true; m.D = nullptr; }
			else m.D = tau::build_wff_and(m.D, dc.D);
		}
		// (2) the smallest subset whose D-conjunction is unsatisfiable is the
		// total definition; every other clause is a reader
		std::vector<size_t> chosen;
		for (size_t i = 0; i < ms.size() && chosen.empty(); ++i)
			if (ms[i].dfalse) chosen = { i };
		const size_t n = ms.size();
		for (size_t s = 2; s <= std::min<size_t>(subset_cap(), n) && chosen.empty(); ++s) {
			std::vector<size_t> idx(s);
			for (size_t i = 0; i < s; ++i) idx[i] = i;
			while (true) {
				poll_limits();
				std::vector<tref> Ds;
				for (size_t i : idx) Ds.push_back(ms[i].D);
				if (prop_unsat(Ds)) { chosen = idx; break; }
				// next combination
				int k = static_cast<int>(s) - 1;
				// k is non-negative at each idx access; the vector is indexed by size_t.
				while (k >= 0 && idx[static_cast<size_t>(k)]
						== n - s + static_cast<size_t>(k)) --k;
				if (k < 0) break;
				++idx[static_cast<size_t>(k)];
				for (size_t j = static_cast<size_t>(k) + 1; j < s; ++j)
					idx[j] = idx[j - 1] + 1;
			}
		}
		// no total definition in this scope
		if (chosen.empty()) { def_cache[key] = std::nullopt; return false; }
		d = def{ b.scope, cand.consumed, {}, cand.readers };
		std::vector<bool> is_chosen(n, false);
		for (size_t i : chosen) is_chosen[i] = true;
		for (size_t i = 0; i < n; ++i) {
			if (is_chosen[i]) d.defs.push_back({ ms[i].D, ms[i].c, ms[i].cbf, nullptr });
			else for (tref o : ms[i].origs) d.readers.push_back(o);
		}
		def_cache[key] = d;
		return true;
	};
	// A definition is looked for in the scope of the variable's binder
	// and in the scopes nested in it that still mention the variable;
	// any other scope cannot hold one the elimination may use.
	auto find_def = [&](tref var, const std::vector<binder>& chain,
		size_t at, def& d) -> bool
	{
		for (size_t j = at; j < chain[at].end; ) {
			poll_limits();
			if (!holds(chain[j].scope, var)) {
				j = chain[j].end;
				continue;
			}
			if (find_def_in_scope(var, chain[j], d)) return true;
			++j;
		}
		return false;
	};
	// Declined binders, by node: a binder is retried only once the block
	// around it changed.
	subtree_set<node> skip;
	subtree_map<node, def> prev_defs;
	for (size_t round = 0; round < round_cap(); ++round) {
		check_limits();
		auto chain = collect(root);
		// A definition found in the previous round stays valid while its
		// clauses are still top-level conjuncts of a block scope (by the
		// leaf choice no definition mentions the eliminated variable); its
		// readers are recomputed from the current scope.
		std::vector<std::pair<binder, def>> defs;
		for (size_t at = 0; at < chain.size(); ++at) {
			poll_limits();
			const binder& b = chain[at];
			if (!is_bv_var(b.var) || skip.contains(b.bnode)) continue;
			bool reused = false;
			if (auto it = prev_defs.find(b.var);
				it != prev_defs.end() && !it->second.consumed.empty())
			{
				for (const binder& s : chain) {
					poll_limits();
					std::vector<tref> cs; conjuncts(s.scope, cs);
					bool all_in = true;
					for (tref c : it->second.consumed) {
						bool f = false;
						for (tref x : cs) if (x == c) { f = true; break; }
						if (!f) { all_in = false; break; }
					}
					if (!all_in) continue;
					def d = it->second; d.scope = s.scope; d.readers.clear();
					for (tref c : cs) {
						if (!holds(c, b.var)) continue;
						bool consumed = false;
						for (tref k : d.consumed) if (k == c) { consumed = true; break; }
						if (!consumed) { d.readers.push_back(c); continue; }
						std::vector<std::vector<tref>> flat;
						if (!flatten(b.var, c, flat)) { d.readers.push_back(c); continue; }
						// A clause for x whose witness is not a chosen one
						// is a reader, as in find_def_in_scope.
						for (auto& ds : flat) {
							dclause dc;
							bool chosen = classify(b.var, ds, dc);
							if (chosen) {
								chosen = false;
								for (const dclause& k : d.defs)
									if (tau::get(k.cbf) == tau::get(dc.cbf)) {
										chosen = true; break;
									}
							}
							if (!chosen) d.readers.push_back(or_of(ds));
						}
					}
					defs.emplace_back(b, d); reused = true; break;
				}
			}
			if (reused) continue;
			def d;
			if (find_def(b.var, chain, at, d)) defs.emplace_back(b, d);
		}
		if (defs.empty()) {
			// Every binder of the block was searched with the scopes a
			// block starting at it would see, and none was declined,
			// so each of them, taken as a block of its own, is left
			// as it is.
			if (settled && skip.empty())
				for (const binder& b : chain) settled->insert(b.bnode);
			break;
		}
		prev_defs.clear();
		for (auto& pd : defs) prev_defs[pd.first.var] = pd.second;
		// Leaf first: a variable no other definition mentions.
		int pick = -1;
		for (size_t i = 0; i < defs.size() && pick < 0; ++i) {
			poll_limits();
			bool used = false;
			for (size_t j = 0; j < defs.size() && !used; ++j) {
				if (j == i) continue;
				// A definition made of clauses the eliminated one
				// consumes goes with them: the same equation solved
				// for each of its variables (`x + y = s` for x and for
				// y) mentions the other one in every solution, and
				// would otherwise block every variable of the sum.
				const auto& ci = defs[i].second.consumed;
				const auto& cj = defs[j].second.consumed;
				if (!cj.empty() && std::ranges::all_of(cj, [&](tref c) {
					return std::ranges::find(ci, c) != ci.end(); }))
					continue;
				for (const dclause& dc : defs[j].second.defs)
					if ((dc.D && holds(dc.D, defs[i].first.var))
						|| holds(dc.c, defs[i].first.var)) { used = true; break; }
			}
			if (!used) pick = static_cast<int>(i);
		}
		// every remaining definition mentions another one: nothing to do
		if (pick < 0) {
			LOG_DEBUG << "Every definition left mentions another defined "
				"variable, elimination stops at: " << LOG_FM(root);
			break;
		}
		// pick is in range after the guard above; defs is indexed by size_t.
		const binder bx = defs[static_cast<size_t>(pick)].first;
		const def d = defs[static_cast<size_t>(pick)].second;
		auto decline = [&](const char* why) {
			LOG_DEBUG << "Definition not used (" << why << "), variable kept: "
				<< LOG_FM(bx.var);
			skip.insert(bx.bnode);
		};
		if (!(d.scope == bx.scope || holds(bx.scope, d.scope))) {
			decline("the definition sits outside the variable's scope");
			continue;
		}
		if (d.scope != bx.scope) {
			// x must occur only inside the inner scope holding its definition.
			tref outside = along(bx.scope, [&](tref b) -> tref {
				return rhs(b) == d.scope ? tau::build_wff_ex(lhs(b), tau::_T(), false) : b; });
			if (holds(outside, bx.var)) {
				decline("the variable occurs outside the scope of its definition");
				continue;
			}
		}
		bool captured = false;
		for (const dclause& dc : d.defs) {
			auto tv = tau::get(dc.c).select_all(is_var_or_capture<node>());
			subtree_set<node> term_vars(tv.begin(), tv.end());
			if (tau::get(d.scope).find_top([&](tref n) {
				return is_logical_or_functional_quant<node>(n)
					&& term_vars.contains(tau::get(n).child(0)); })) { captured = true; break; }
		}
		if (captured) { decline("a witness would be captured by a binder in the scope"); continue; }
		// A witness reading a stream at the current step (`o1[t]`) is
		// captured as well when x occurs under a temporal operator of the
		// scope: the operator binds the time anew, and there `t` names
		// another step. So is one reading any stream (`i1[1]`) when x
		// occurs under `A` or `E`, which read it on other paths, and any
		// witness when x occurs under `-`, whose operand is its own game.
		if (std::ranges::any_of(d.defs, [&](const dclause& dc) {
			return moves_witness_out_of_context<node>(bx.var,
				dc.c, d.scope); }))
		{
			decline("a witness would be read at another step, on another "
				"path or in another game");
			continue;
		}
		// rest: the conjuncts of the scope free of x; psi: the readers
		std::vector<tref> cs; conjuncts(d.scope, cs);
		std::vector<tref> rest;
		for (tref c : cs) if (!holds(c, bx.var)) rest.push_back(c);
		const std::vector<tref>& psi = d.readers;
		auto subst = [&](tref body, tref w) -> tref {
			tref var = bx.var;
			auto query = [&var](tref n) -> bool {
				if (is<node>(n, tau::wff_all) || is<node>(n, tau::wff_ex))
					if (tau::subtree_equals(tau::get(n).child(0), var))
						return false;
				return true;
			};
			return holds(body, var)
				? tau::reget(rewriter::replace_if<node>(body, var, w, query)) : body;
		};
		// Exclusive cells: two clauses never force x to different values at
		// once when D_i || D_j is propositionally valid; the consistency
		// atoms are then not needed. The chosen subset is exhaustive by
		// construction, so "no clause forces x" never happens.
		bool exclusive = true;
		for (size_t i = 0; i < d.defs.size() && exclusive; ++i)
			for (size_t j = i + 1; j < d.defs.size() && exclusive; ++j) {
				poll_limits();
				if (tau::get(d.defs[i].c) == tau::get(d.defs[j].c)) continue;
				// D = F: that equation always forces
				if (!d.defs[i].D || !d.defs[j].D) { exclusive = false; break; }
				std::vector<tref> both{
					to_nnf<node>(tau::build_wff_neg(d.defs[i].D)),
					to_nnf<node>(tau::build_wff_neg(d.defs[j].D)) };
				if (!prop_unsat(both)) exclusive = false;
			}
		tref s2 = nullptr;
		if (psi.empty() && exclusive) s2 = tau::_T();
		else {
			std::vector<tref> alts;
			for (size_t i = 0; i < d.defs.size(); ++i) {
				std::vector<tref> parts;
				if (d.defs[i].D) parts.push_back(to_nnf<node>(tau::build_wff_neg(d.defs[i].D)));
				if (!exclusive) for (size_t j = 0; j < d.defs.size(); ++j) {
					if (j == i) continue;
					if (tau::get(d.defs[i].c) == tau::get(d.defs[j].c)) continue;
					tref eq = tau::build_bf_eq(d.defs[i].cbf, d.defs[j].cbf);
					parts.push_back(d.defs[j].D ? tau::build_wff_or(d.defs[j].D, eq) : eq);
				}
				for (tref q : psi) parts.push_back(subst(q, d.defs[i].c));
				alts.push_back(parts.empty() ? tau::_T() : and_of(parts));
			}
			s2 = or_of(alts);
		}
		if (!rest.empty()) { rest.push_back(s2); s2 = tau::build_wff_and(rest); }
		// One pass along the chain: the scope holding the definition becomes
		// s2, and x's own binder is dropped (x occurs nowhere any more).
		tref before = root;
		std::function<tref(tref)> rewrite = [&](tref b) -> tref {
			if (b == bx.bnode)
				return rhs(b) == d.scope ? s2 : along(rhs(b), rewrite);
			if (rhs(b) == d.scope) return tau::build_wff_ex(lhs(b), s2, false);
			return b;
		};
		root = along(root, rewrite);
		if (root == before) { decline("the scope was not rewritten"); continue; }
		LOG_DEBUG << "Variable " << LOG_FM(bx.var) << " eliminated by its "
			"definition" << (exclusive ? " (exclusive cells)" : "")
			<< ", block now: " << LOG_FM(root);
	}
	LOG_TRACE << "bv_definitional_block_elimination/root: " << LOG_FM(root);
	return root;
}

template <NodeType node>
tref bv_definitional_block_elimination(tref root) {
	return bv_definitional_block_elimination<node>(root, nullptr);
}

template <NodeType node>
tref bv_eliminate_definitional_existentials(tref fm) {
	using tau = tree<node>;
	// The binders of a block already found to hold no definition, which
	// would otherwise be searched again as blocks of their own, once per
	// level of a deep chain.
	subtree_set<node> settled;
	auto block = [&settled](tref n) -> tref {
		poll_limits();
		if (!is_child<node>(n, tau::wff_ex) || settled.contains(n))
			return n;
		return bv_definitional_block_elimination<node>(n, &settled);
	};
	LOG_TRACE << "bv_eliminate_definitional_existentials/fm: " << LOG_FM(fm);
	tref eliminated = pre_order<node>(fm).apply_unique(block);
	LOG_TRACE << "bv_eliminate_definitional_existentials/eliminated: " << LOG_FM(eliminated);
	return eliminated;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_DEFINITIONAL_ELIMINATION_TMPL_H__
