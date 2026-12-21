// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_prefix.h
 * @brief Function blocks over ONE atom: `ex F Q v. E = 0`, or `!= 0`, with a
 * prefix Q of any alternation.
 *
 * NAMING INSIDE THE PREFIX. An application whose arguments are bound
 * variables, 0, 1 and terms free of bound variables can be replaced by an
 * element variable y bound right after the last of its variables, when
 *
 *   (1) every universal variable before that place is one of its arguments,
 *       for one order of the variables inside each block, and
 *   (2) two applications of one function that can meet (no position holds 0
 *       in one and 1 in the other) hold every universal variable they share
 *       at a common position.
 *
 * With t^s (y_t + y_s) = 0 joined to the equation for two applications that
 * can meet, the result is equivalent to the block in every Boolean algebra.
 * For an inequation the same is met with
 * the complement. For a formula of more atoms this is false; only values
 * named in front of the prefix are then right.
 *
 * OPENING. Where (1) or (2) fails, one application is opened on one variable,
 * f(t(v)) = v f(t(1)) | v' f(t(0)), which leaves the other applications of v
 * as they are. The plan of openings is made on the argument tuples alone,
 * before any term is touched, so its size is known in advance. All of it is
 * carried out before the first value is named: the equations between values
 * are those between the applications left at the end, and a value named while
 * others are still to be opened would miss some.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_PREFIX_H__
#define __IDNI__TAU__SECOND_ORDER__SO_PREFIX_H__

#include "so_ops.h"

namespace idni::tau_lang::second_order {

/// The quantifiers before one atom, outermost first.
struct prefix_block {
	bool all;
	std::vector<vid> vars;
};

/// One atom under a prefix: `term = 0` when `eq`, `term != 0` otherwise.
struct prefixed {
	bool eq = true;
	std::vector<prefix_block> blocks;
	tid term = 0;
};

/**
 * @brief phi as one atom under a prefix, or nullopt when it has another
 * shape. Equations join along conjunctions, `a = 0 && b = 0` being
 * `a | b = 0`, and inequations along disjunctions.
 *
 * The quantifiers that commute with the connective (`all` with a conjunction)
 * are shared by its members: their variables are identified so that
 * applications of one function become the same application where they can.
 */
struct prefix_reader {
	prefix_reader(ir& g, ops& op, const std::set<vid>& F) : g(g), op(op), F(F) {}
	ir& g;
	ops& op;
	const std::set<vid>& F;

	std::optional<prefixed> read(fid phi) {
		for (bool eq : { true, false })
			if (shape(phi, eq)) {
				auto p = rec(phi, eq);
				if (!p) return p;
				std::vector<prefix_block> bs;
				for (auto& b : p->blocks) {
					if (b.vars.empty()) continue;
					if (!bs.empty() && bs.back().all == b.all)
						bs.back().vars.insert(bs.back().vars.end(),
							b.vars.begin(), b.vars.end());
					else bs.push_back(std::move(b));
				}
				p->blocks = std::move(bs);
				return p;
			}
		return std::nullopt;
	}

private:
	bool shape(fid phi, bool eq) {
		const fnode& n = g.f(phi);
		if (n.k == (eq ? fk::eq0 : fk::ne0)) return true;
		if (n.k != (eq ? fk::conj : fk::disj) && n.k != fk::ex && n.k != fk::all)
			return false;
		for (vid v : n.vars) if (g.is_fn(v)) return false;
		return std::ranges::all_of(n.ch, [&](fid c) { return shape(c, eq); });
	}
	std::optional<prefixed> rec(fid phi, bool eq) {
		const fnode n = g.f(phi);
		if (n.k == fk::eq0 || n.k == fk::ne0) return prefixed{ eq, {}, n.a };
		if (n.k == fk::ex || n.k == fk::all) {
			auto p = rec(n.ch[0], eq);
			if (!p) return p;
			prefix_block b{ n.k == fk::all, {} };
			substitution s;
			for (vid v : n.vars) {
				b.vars.push_back(g.fresh(g.vars[v].name));
				s.vars[v] = g.var(b.vars.back());
			}
			auto t = op.subst(p->term, s);
			if (!t) return std::nullopt; // a variable hidden in a leaf
			p->term = *t;
			if (!p->blocks.empty() && p->blocks[0].all == b.all)
				p->blocks[0].vars.insert(p->blocks[0].vars.begin(),
					b.vars.begin(), b.vars.end());
			else p->blocks.insert(p->blocks.begin(), std::move(b));
			return p;
		}
		// members one by one, every prefix starting with the shared kind
		prefixed out{ eq, { { eq, {} } }, g.zero() };
		for (fid c : n.ch) {
			auto p = rec(c, eq);
			if (!p) return p;
			if (p->blocks.empty() || p->blocks[0].all != eq)
				p->blocks.insert(p->blocks.begin(), prefix_block{ eq, {} });
			substitution s = align(out, *p);
			for (vid& v : p->blocks[0].vars) {
				auto it = s.vars.find(v);
				if (it != s.vars.end()) v = g.t(it->second).a;
			}
			auto t = op.subst(p->term, s);
			if (!t) return std::nullopt;
			for (size_t i = 0; i < p->blocks.size(); ++i) {
				if (i == out.blocks.size()) out.blocks.push_back(
					{ p->blocks[i].all, {} });
				for (vid v : p->blocks[i].vars)
					if (std::ranges::find(out.blocks[i].vars, v)
						== out.blocks[i].vars.end())
							out.blocks[i].vars.push_back(v);
			}
			out.term = g.disj(out.term, *t);
		}
		return out;
	}
	/// Names from the first block of @p a for variables of the first block of
	/// @p b, each used once, under which an application of b is one of a.
	substitution align(const prefixed& a, const prefixed& b) {
		substitution s;
		const std::set<vid> to(a.blocks[0].vars.begin(), a.blocks[0].vars.end());
		const std::set<vid> from(b.blocks[0].vars.begin(), b.blocks[0].vars.end());
		std::set<vid> used;
		for (tid x : apps(b.term)) for (tid y : apps(a.term)) {
			const tnode m = g.t(x), n = g.t(y);
			if (m.a != n.a) continue;
			std::map<vid, vid> add;
			std::set<vid> taken = used;
			bool ok = true;
			for (size_t i = 0; i < m.ch.size() && ok; ++i) {
				const tnode &p = g.t(m.ch[i]), &q = g.t(n.ch[i]);
				if (p.k != tk::var || !from.contains(p.a)) {
					ok = m.ch[i] == n.ch[i];
					continue;
				}
				if (q.k != tk::var || !to.contains(q.a)) { ok = false; continue; }
				if (auto it = s.vars.find(p.a); it != s.vars.end())
					ok = g.t(it->second).a == q.a;
				else if (auto jt = add.find(p.a); jt != add.end())
					ok = jt->second == q.a;
				else if (ok = taken.insert(q.a).second; ok) add[p.a] = q.a;
			}
			if (!ok) continue;
			for (auto [v, w] : add) s.vars[v] = g.var(w);
			used = std::move(taken);
			break;
		}
		return s;
	}
	std::vector<tid> apps(tid t) {
		std::vector<tid> all, out;
		std::set<tid> seen;
		op.apps_t(t, all, seen);
		for (tid a : all) if (F.contains(g.t(a).a)) out.push_back(a);
		return out;
	}
};

/// The plan of openings for one block, on the argument tuples.
struct prefix_planner {
	using state = std::set<tid>;             // the applications present
	struct move { tid x; vid v; bool operator<(const move& o) const {
		return std::pair(x, v) < std::pair(o.x, o.v); } };
	struct plan { std::vector<move> moves; state end; size_t created = 0; };

	prefix_planner(ir& g, const std::vector<prefix_block>& blocks) : g(g),
		blocks(blocks)
	{
		for (size_t i = 0; i < blocks.size(); ++i)
			for (vid v : blocks[i].vars) block_of[v] = i;
	}
	ir& g;
	const std::vector<prefix_block>& blocks;
	std::map<vid, size_t> block_of;
	size_t max_apps = 256;
	/// For the tests: take openings by this number, not the cheapest plan.
	/// Every plan that ends without a conflict is right.
	std::optional<uint32_t> any{};

	/// The cheapest plan of those tried, or nullopt when every one leaves
	/// more applications than allowed.
	std::optional<plan> best(const state& s) {
		if (any) return run(s, 3);
		std::optional<plan> b;
		for (int policy = 0; policy < 3; ++policy) {
			auto p = run(s, policy);
			if (p && (!b || std::pair(p->created, p->end.size())
				< std::pair(b->created, b->end.size()))) b = std::move(p);
		}
		return b;
	}
	/// The two applications x is opened into on v.
	std::pair<tid, tid> halves(tid x, vid v) {
		const tnode n = g.t(x);
		std::vector<tid> c0 = n.ch, c1 = n.ch;
		for (size_t i = 0; i < n.ch.size(); ++i)
			if (n.ch[i] == g.var(v)) c0[i] = g.zero(), c1[i] = g.one();
		return { g.app(n.a, std::move(c0)), g.app(n.a, std::move(c1)) };
	}
	/// The bound variables among the arguments of x.
	std::set<vid> held(tid x) {
		std::set<vid> d;
		for (tid c : g.t(x).ch)
			if (const tnode& n = g.t(c); n.k == tk::var && block_of.contains(n.a))
				d.insert(n.a);
		return d;
	}
	/// Can the two applications of one function never be the same point?
	bool clash(tid x, tid y) {
		const tnode &a = g.t(x), &b = g.t(y);
		for (size_t i = 0; i < a.ch.size(); ++i)
			if ((a.ch[i] == g.zero() && b.ch[i] == g.one())
				|| (a.ch[i] == g.one() && b.ch[i] == g.zero())) return true;
		return false;
	}
	/// The first `all` block x does not hold entirely, or blocks.size().
	size_t incomplete(const std::set<vid>& d) {
		for (size_t i = 0; i < blocks.size(); ++i)
			if (blocks[i].all && !std::ranges::all_of(blocks[i].vars,
				[&](vid v) { return d.contains(v); })) return i;
		return blocks.size();
	}
	/// The openings that can remove what stands against naming s; `in` are the
	/// applications concerned.
	std::set<move> conflicts(const state& s, std::set<tid>& in) {
		std::set<move> out;
		const std::vector<tid> xs(s.begin(), s.end());
		std::vector<std::set<vid>> d;
		std::vector<size_t> inc;
		for (tid x : xs) { d.push_back(held(x)); inc.push_back(incomplete(d.back())); }
		auto against = [&](size_t i, vid v) { out.insert({ xs[i], v }); in.insert(xs[i]); };
		for (size_t i = 0; i < xs.size(); ++i) {
			for (vid v : d[i]) if (block_of[v] > inc[i]) against(i, v);
			for (size_t j = 0; j < i; ++j) {
				if (inc[i] == inc[j] && inc[i] < blocks.size()) {
					std::vector<vid> a, b;
					for (vid v : blocks[inc[i]].vars) {
						if (d[i].contains(v) && !d[j].contains(v)) a.push_back(v);
						if (d[j].contains(v) && !d[i].contains(v)) b.push_back(v);
					}
					if (!a.empty() && !b.empty()) {
						for (vid v : a) against(i, v);
						for (vid v : b) against(j, v);
					}
				}
				if (g.t(xs[i]).a != g.t(xs[j]).a || clash(xs[i], xs[j])) continue;
				for (vid v : d[i]) {
					if (!d[j].contains(v) || !blocks[block_of[v]].all) continue;
					const auto &p = g.t(xs[i]).ch, &q = g.t(xs[j]).ch;
					bool common = false;
					for (size_t k = 0; k < p.size(); ++k)
						if (p[k] == q[k] && p[k] == g.var(v)) common = true;
					if (!common) against(i, v), against(j, v);
				}
			}
		}
		return out;
	}
	/// The variables in one order that keeps the blocks, those of an `all`
	/// block most held first.
	std::vector<std::pair<vid, bool>> order(const state& s) {
		std::map<vid, size_t> uses;
		for (tid x : s) for (vid v : held(x)) ++uses[v];
		std::vector<std::pair<vid, bool>> out;
		for (const auto& b : blocks) {
			std::vector<vid> vs = b.vars;
			std::ranges::stable_sort(vs, [&](vid a, vid c) {
				return uses[a] > uses[c]; });
			for (vid v : vs) out.push_back({ v, b.all });
		}
		return out;
	}

private:
	size_t open(state& s, const move& m) {
		auto [a, b] = halves(m.x, m.v);
		const size_t made = size_t(!s.contains(a)) + size_t(!s.contains(b));
		s.erase(m.x);
		s.insert(a);
		s.insert(b);
		return made;
	}
	/// 0: one application at a time, the opening after which the applications
	/// in conflict can still make the fewest coefficients. 1, 2: whole
	/// variables, the innermost or the outermost first.
	std::optional<plan> run(state s, int policy) {
		plan p;
		while (true) {
			std::set<tid> in;
			const std::set<move> ms = conflicts(s, in);
			if (ms.empty()) break;
			if (s.size() > max_apps) return std::nullopt;
			if (policy == 0) {
				std::optional<std::tuple<double, size_t, size_t, move>> b;
				for (const move& m : ms) {
					state t = s;
					const size_t made = open(t, m);
					std::set<tid> left;
					conflicts(t, left);
					double grow = 0;
					for (tid x : left) grow += static_cast<double>(
						uint64_t(1) << std::min<size_t>(held(x).size(), 40));
					auto c = std::tuple(grow, made, blocks.size() - block_of[m.v], m);
					if (!b || c < *b) b = c;
				}
				const move m = std::get<3>(*b);
				p.created += open(s, m);
				p.moves.push_back(m);
				continue;
			}
			if (policy == 3) {
				*any = *any * 1103515245u + 12345u;
				const move m = *std::next(ms.begin(), static_cast<
					std::ptrdiff_t>((*any >> 16) % ms.size()));
				p.created += open(s, m);
				p.moves.push_back(m);
				continue;
			}
			vid v = ms.begin()->v;
			for (const move& m : ms) {
				const auto a = std::pair(block_of[m.v], m.v), b = std::pair(block_of[v], v);
				if (policy == 1 ? a > b : a < b) v = m.v;
			}
			for (tid x : state(s)) if (held(x).contains(v)) {
				p.created += open(s, { x, v });
				p.moves.push_back({ x, v });
			}
		}
		if (s.size() > max_apps) return std::nullopt;
		p.end = std::move(s);
		return p;
	}
};

/**
 * @brief `ex F phi` for a phi with one atom, or nullopt when phi has another
 * shape or the plan leaves more than @p max_apps applications. @p opened
 * counts the openings made.
 */
inline std::optional<fid> name_in_prefix(ir& g, ops& op, const std::set<vid>& F,
	fid phi, size_t max_apps, size_t& opened,
	std::optional<uint32_t> any_plan = {})
{
	auto p = prefix_reader(g, op, F).read(phi);
	if (!p) return std::nullopt;
	std::set<vid> bound;
	for (const auto& b : p->blocks) bound.insert(b.vars.begin(), b.vars.end());
	if (op.hidden_in_leaf_t(p->term, bound)) return std::nullopt;
	auto apps = [&] {
		std::vector<tid> all, out;
		std::set<tid> seen;
		op.apps_t(p->term, all, seen);
		for (tid a : all) if (F.contains(g.t(a).a)) out.push_back(a);
		return out;
	};
	// an argument that is a compound term of bound variables or functions of F
	// is opened at its position: f(.. t ..) = t f(.. 1 ..) | t' f(.. 0 ..)
	for (bool again = true; again; ) {
		again = false;
		for (tid a : apps()) {
			const tnode n = g.t(a);
			for (size_t i = 0; i < n.ch.size() && !again; ++i) {
				const tid t = n.ch[i];
				if (g.t(t).k == tk::var) continue;
				const varset& fv = g.fv_t(t);
				if (std::ranges::none_of(fv, [&](vid v) {
					return bound.contains(v) || F.contains(v); })) continue;
				std::vector<tid> c0 = n.ch, c1 = n.ch;
				c0[i] = g.zero();
				c1[i] = g.one();
				substitution s;
				s.apps[a] = g.disj(g.conj(t, g.app(n.a, std::move(c1))),
					g.conj(g.neg(t), g.app(n.a, std::move(c0))));
				p->term = *op.subst(p->term, s);
				again = true;
			}
			if (again) break;
		}
		if (apps().size() > max_apps) return std::nullopt;
	}
	prefix_planner pl(g, p->blocks);
	pl.max_apps = max_apps;
	pl.any = any_plan;
	const auto as = apps();
	auto plan = pl.best({ as.begin(), as.end() });
	if (!plan) return std::nullopt;
	for (const auto& m : plan->moves) {
		auto [x0, x1] = pl.halves(m.x, m.v);
		substitution s;
		s.apps[m.x] = g.disj(g.conj(g.var(m.v), x1), g.conj(g.neg(g.var(m.v)), x0));
		p->term = *op.subst(p->term, s);
	}
	opened += plan->moves.size();
	// the named form
	const auto left = apps();
	const auto order = pl.order({ left.begin(), left.end() });
	std::vector<std::vector<vid>> after(order.size() + 1);
	substitution s;
	for (tid x : left) {
		const auto d = pl.held(x);
		size_t level = 0;
		for (size_t i = 0; i < order.size(); ++i)
			if (d.contains(order[i].first)) level = i + 1;
		const vid y = g.fresh(g.vars[g.t(x).a].name);
		after[level].push_back(y);
		s.apps[x] = g.var(y);
	}
	tid side = g.zero();
	for (size_t i = 0; i < left.size(); ++i) for (size_t j = 0; j < i; ++j) {
		if (g.t(left[i]).a != g.t(left[j]).a || pl.clash(left[i], left[j])) continue;
		side = g.disj(side, g.conj(g.exponent(g.t(left[i]).ch, g.t(left[j]).ch),
			g.xr(s.apps[left[i]], s.apps[left[j]])));
	}
	const tid named = *op.subst(p->term, s);
	fid r = p->eq ? g.eq0(g.disj(named, side)) : g.ne0(g.conj(named, g.neg(side)));
	for (size_t i = order.size() + 1; i-- > 0; ) {
		r = g.ex(after[i], r);
		if (i > 0) r = order[i - 1].second ? g.all({ order[i - 1].first }, r)
			: g.ex({ order[i - 1].first }, r);
	}
	return r;
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_PREFIX_H__
