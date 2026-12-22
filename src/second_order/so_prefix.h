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
 *   (2) two applications of one function that can meet, for some values of
 *       the bound variables of each, hold every universal variable they
 *       share at a common position.
 *
 * With t^s (y_t + y_s) = 0 joined to the equation for two applications that
 * can meet, the result is equivalent to the block in every Boolean algebra.
 * For an inequation the same is met with
 * the complement. For a formula of more atoms this is false; only values
 * named in front of the prefix are then right.
 *
 * OPENING. Where (1) or (2) fails, one application is opened on one variable,
 * f(t(v)) = v f(t(1)) | v' f(t(0)), which leaves the other applications of v
 * as they are: h(u1, .., ur) beside e1(u1), .., er(ur) takes 2 (r - 1) new
 * applications, while opening whole variables takes more than 2^r. The plan of openings is made on the argument tuples alone,
 * before any term is touched, so its size is known in advance. All of it is
 * carried out before the first value is named: the equations between values
 * are those between the applications left at the end, and a value named while
 * others are still to be opened would miss some.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_PREFIX_H__
#define __IDNI__TAU__SECOND_ORDER__SO_PREFIX_H__

#include <functional>
#include <tuple>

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
	/// Over one atom (one bit) every literal is an equation, and equations
	/// join along disjunctions too: a = 0 || b = 0 is a & b = 0.
	prefix_reader(ir& g, ops& op, const std::set<vid>& F) : g(g), op(op), F(F),
		one_bit(g.C.bits() == 1) {}
	ir& g;
	ops& op;
	const std::set<vid>& F;
	const bool one_bit;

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
		if (n.k == (eq ? fk::eq0 : fk::ne0) || (one_bit && n.k == fk::ne0))
			return true;
		if (n.k != (eq ? fk::conj : fk::disj) && n.k != fk::ex && n.k != fk::all
			&& !(one_bit && n.k == fk::disj)) return false;
		for (vid v : n.vars) if (g.is_fn(v)) return false;
		return std::ranges::all_of(n.ch, [&](fid c) { return shape(c, eq); });
	}
	std::optional<prefixed> rec(fid phi, bool eq) {
		const fnode n = g.f(phi);
		if (n.k == fk::eq0 || n.k == fk::ne0) return prefixed{ eq, {},
			eq && n.k == fk::ne0 ? g.neg(n.a) : n.a };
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
		const bool share = n.k == fk::conj; // all goes over &&, ex over ||
		const bool meet = eq && n.k == fk::disj;
		prefixed out{ eq, { { share, {} } }, meet ? g.one() : g.zero() };
		for (fid c : n.ch) {
			auto p = rec(c, eq);
			if (!p) return p;
			if (p->blocks.empty() || p->blocks[0].all != share)
				p->blocks.insert(p->blocks.begin(), prefix_block{ share, {} });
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
			out.term = meet ? g.conj(out.term, *t) : g.disj(out.term, *t);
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

/**
 * @brief The plan of openings for one block, on the argument tuples alone.
 *
 * A state is the set of applications left (its leaves) and what was opened on
 * which variable; an application met again is the one already opened. After
 * every opening the FREE ones follow: a leaf both of whose halves exist gains
 * nothing by staying. The cost of a plan is the number of applications it
 * creates, then the number left to be named.
 */
struct prefix_planner {
	struct state { std::set<tid> leaves; std::map<tid, vid> opened{}; };
	struct move { tid x; vid v; bool operator<(const move& o) const {
		return std::pair(x, v) < std::pair(o.x, o.v); } };
	struct plan {
		state end;
		size_t created = 0;
		std::pair<size_t, size_t> cost() const {
			return { created, end.leaves.size() }; }
	};
	using conflict = std::set<move>; ///< the openings that act on it directly

	prefix_planner(ir& g, const std::vector<prefix_block>& blocks) : g(g),
		blocks(blocks)
	{
		for (size_t i = 0; i < blocks.size(); ++i)
			for (vid v : blocks[i].vars) block_of[v] = i;
	}
	ir& g;
	const std::vector<prefix_block>& blocks;
	std::map<vid, size_t> block_of;
	size_t max_apps = 256;       ///< the most applications a plan may leave
	/// States of each search for a better plan. On 250 random blocks 200 of
	/// them created 1258 applications in all, a full search 1256, none 1259.
	size_t search_budget = 200;
	/// Pairs of applications compared, over all plans tried. When they are
	/// spent the best plan so far stands; whole variables, tried first, do
	/// not count, so there always is one unless it is too large.
	size_t work = 200000;
	/// For the tests: take openings by this number, not the cheapest plan.
	/// Every plan that ends without a conflict is right.
	std::optional<uint32_t> any{};

	/// The cheapest plan found, or nullopt when every one leaves more
	/// applications than allowed. Simple policies first, then a search that
	/// starts from the best of them: on the variables a conflict names, which
	/// is quick, and then on all variables, which is exact when it ends
	/// within its budget.
	std::optional<plan> best(const std::set<tid>& apps) {
		state s0{ apps };
		plan p0{ s0 };
		free_moves(p0.end);
		if (any) return finish(p0, [&](const plan&, const std::vector<option>& os) {
			*any = *any * 1103515245u + 12345u;
			return static_cast<size_t>((*any >> 16) % os.size()); });
		std::optional<plan> b;
		auto offer = [&](std::optional<plan> p) {
			if (p && (!b || p->cost() < b->cost())) b = std::move(p); };
		auto first = [](const plan&, const std::vector<option>&) { return size_t(0); };
		if (conflicts(p0.end.leaves).empty()) return p0;
		for (int order : { 0, 1, 2 }) offer(whole_variables(p0, order));
		offer(finish(p0, first));
		offer(finish(p0, [&](const plan& p, const std::vector<option>& os) {
			// lookahead: finish the most promising openings, keep the cheapest
			size_t at = 0;
			std::optional<std::pair<size_t, size_t>> c;
			for (size_t i = 0; i < os.size() && i < 4; ++i) {
				auto e = finish(plan{ os[i].after, p.created + os[i].made }, first);
				if (e && (!c || e->cost() < *c)) c = e->cost(), at = i;
			}
			return at;
		}));
		std::set<vid> in;
		for (tid x : apps) for (vid v : held(x)) in.insert(v);
		if (in.size() <= 6) for (size_t m = 0; work
			&& m < (size_t(1) << in.size()); ++m)
		{
			plan p = p0;
			size_t i = 0;
			for (vid v : in) if ((m >> i++) & 1) open_whole(p, v);
			if (p.end.leaves.size() <= max_apps && spend(p.end.leaves)
				&& conflicts(p.end.leaves).empty()) offer(std::move(p));
		}
		for (bool all : { false, true }) {
			size_t left = search_budget;
			search(p0, {}, all, b, left);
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
	const std::set<vid>& held(tid x) {
		auto [it, fresh] = held_memo.try_emplace(x);
		if (fresh) for (tid c : g.t(x).ch)
			if (const tnode& n = g.t(c); n.k == tk::var && block_of.contains(n.a))
				it->second.insert(n.a);
		return it->second;
	}
	/**
	 * @brief Can the two applications of one function never be the same point,
	 * whatever values the bound variables of each take? Then the tuples do not
	 * unify when the bound variables of one are renamed apart: 0 and 1 fall
	 * together, as in f(v, v) against f(0, 1), or a term and its complement.
	 */
	bool clash(tid x, tid y) {
		auto [it, fresh] = clash_memo.try_emplace(std::minmax(x, y), false);
		if (fresh) it->second = no_unifier(x, y);
		return it->second;
	}
	/// What stands against naming the leaves @p s.
	std::vector<conflict> conflicts(const std::set<tid>& s) {
		std::vector<conflict> out;
		for (auto i = s.begin(); i != s.end(); ++i) {
			const std::set<vid>& d = held(*i);
			const size_t inc = incomplete(*i);
			conflict late;
			for (vid v : d) if (block_of[v] > inc) late.insert({ *i, v });
			if (!late.empty()) out.push_back(std::move(late));
			for (auto j = s.begin(); j != i; ++j) {
				const auto& c = between(*i, *j);
				out.insert(out.end(), c.begin(), c.end());
			}
		}
		return out;
	}
	/// The variables in one order that keeps the blocks, those of an `all`
	/// block most held first.
	std::vector<std::pair<vid, bool>> order(const std::set<tid>& s) {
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
	bool spend(const std::set<tid>& s) {
		const size_t n = s.size() * (s.size() + 1) / 2;
		if (work < n) { work = 0; return false; }
		work -= n;
		return true;
	}
	struct option { move m; state after; size_t made; };
	std::map<tid, std::set<vid>> held_memo;
	std::map<std::pair<tid, tid>, bool> clash_memo;
	std::map<std::pair<tid, tid>, std::vector<conflict>> pair_memo;

	/// The first `all` block x does not hold entirely, or blocks.size().
	size_t incomplete(tid x) {
		const std::set<vid>& d = held(x);
		for (size_t i = 0; i < blocks.size(); ++i)
			if (blocks[i].all && !std::ranges::all_of(blocks[i].vars,
				[&](vid v) { return d.contains(v); })) return i;
		return blocks.size();
	}
	bool no_unifier(tid x, tid y) {
		// nodes: a bound variable of x, one of y, a term both share
		using key = std::pair<int, uint32_t>;
		std::map<key, key> up;
		std::function<key(key)> find = [&](key k) {
			auto it = up.try_emplace(k, k).first;
			return it->second == k ? k : it->second = find(it->second); };
		auto name = [&](tid c, int side) {
			const tnode& n = g.t(c);
			return n.k == tk::var && block_of.contains(n.a) ? key{ side, n.a }
				: key{ 0, c };
		};
		const std::vector<tid> a = g.t(x).ch, b = g.t(y).ch;
		for (size_t i = 0; i < a.size(); ++i) {
			const key p = find(name(a[i], 1)), q = find(name(b[i], 2));
			if (p != q) up[p] = q;
		}
		if (find({ 0, g.zero() }) == find({ 0, g.one() })) return true;
		for (const auto& cs : { a, b }) for (tid c : cs) {
			if (name(c, 1).first) continue;
			const tid n = g.neg(c);
			if (up.contains({ 0, n }) && find({ 0, c }) == find({ 0, n })) return true;
		}
		return false;
	}
	/// The conflicts of two leaves with each other.
	const std::vector<conflict>& between(tid x, tid y) {
		auto [it, fresh] = pair_memo.try_emplace({ x, y });
		if (!fresh) return it->second;
		std::vector<conflict> out;
		const std::set<vid> dx = held(x), dy = held(y);
		if (g.t(x).a == g.t(y).a && !clash(x, y)) {
			conflict c;
			const std::vector<tid> p = g.t(x).ch, q = g.t(y).ch;
			for (vid v : dx) {
				if (!dy.contains(v) || !blocks[block_of[v]].all) continue;
				bool common = false;
				for (size_t k = 0; k < p.size(); ++k)
					common = common || (p[k] == q[k] && p[k] == g.var(v));
				if (!common) c.insert({ x, v }), c.insert({ y, v });
			}
			if (!c.empty()) out.push_back(std::move(c));
		}
		if (const size_t b = incomplete(x); b < blocks.size() && b == incomplete(y)) {
			conflict cx, cy;
			for (vid v : blocks[b].vars) {
				if (dx.contains(v) && !dy.contains(v)) cx.insert({ x, v });
				if (dy.contains(v) && !dx.contains(v)) cy.insert({ y, v });
			}
			if (!cx.empty() && !cy.empty()) {
				cx.insert(cy.begin(), cy.end());
				out.push_back(std::move(cx));
			}
		}
		return pair_memo[{ x, y }] = std::move(out);
	}

	/// Opens x on v and takes the free openings; the applications created.
	size_t open(state& s, tid x, vid v) {
		size_t made = 0;
		s.leaves.erase(x);
		s.opened[x] = v;
		const auto [a, b] = halves(x, v);
		for (tid h : { a, b })
			if (!s.opened.contains(h) && s.leaves.insert(h).second) ++made;
		free_moves(s);
		return made;
	}
	void free_moves(state& s) {
		for (bool again = true; again; ) {
			again = false;
			for (tid x : s.leaves) {
				for (vid v : held(x)) {
					const auto [a, b] = halves(x, v);
					auto there = [&](tid h) {
						return s.leaves.contains(h) || s.opened.contains(h); };
					if (!there(a) || !there(b)) continue;
					s.opened[x] = v;
					again = true;
					break;
				}
				if (again) { s.leaves.erase(x); break; }
			}
		}
	}
	void open_whole(plan& p, vid v) {
		for (bool again = true; again; ) {
			again = false;
			for (tid x : p.end.leaves) if (held(x).contains(v)) {
				p.created += open(p.end, x, v);
				again = true;
				break;
			}
		}
	}
	/// The openings on @p moves, the most promising first: least growth the
	/// leaves in conflict can still cause, then fewest applications created,
	/// then the innermost variable.
	std::vector<option> options_of(const state& s, const std::set<move>& moves) {
		std::vector<std::tuple<double, size_t, size_t, move, option>> os;
		for (const move& m : moves) {
			option o{ m, s, 0 };
			o.made = open(o.after, m.x, m.v);
			std::set<tid> in;
			if (spend(o.after.leaves)) for (const conflict& c : conflicts(o.after.leaves))
				for (const move& n : c) in.insert(n.x);
			double grow = 0;
			for (tid x : in) grow += static_cast<double>(
				uint64_t(1) << std::min<size_t>(held(x).size(), 40));
			os.emplace_back(grow, o.made, blocks.size() - block_of[m.v], m,
				std::move(o));
		}
		std::ranges::sort(os, [](const auto& a, const auto& b) {
			return std::tie(std::get<0>(a), std::get<1>(a), std::get<2>(a), std::get<3>(a))
				< std::tie(std::get<0>(b), std::get<1>(b), std::get<2>(b), std::get<3>(b)); });
		std::vector<option> out;
		for (auto& o : os) out.push_back(std::move(std::get<4>(o)));
		return out;
	}
	static std::set<move> named_by(const std::vector<conflict>& cs) {
		std::set<move> ms;
		for (const conflict& c : cs) ms.insert(c.begin(), c.end());
		return ms;
	}
	template <typename Pick>
	std::optional<plan> finish(plan p, Pick&& pick) {
		while (true) {
			if (p.end.leaves.size() > max_apps
				|| (!any && !spend(p.end.leaves))) return std::nullopt;
			const auto cs = conflicts(p.end.leaves);
			if (cs.empty()) return p;
			auto os = options_of(p.end, named_by(cs));
			const size_t i = pick(p, os);
			p.created += os[i].made;
			p.end = std::move(os[i].after);
		}
	}
	/// Whole variables, outermost (0), innermost (1), or the one in the fewest
	/// leaves (2) first.
	std::optional<plan> whole_variables(plan p, int how) {
		while (true) {
			if (p.end.leaves.size() > max_apps) return std::nullopt;
			if (conflicts(p.end.leaves).empty()) return p;
			std::map<vid, size_t> uses;
			for (tid x : p.end.leaves) for (vid v : held(x)) ++uses[v];
			std::optional<std::tuple<size_t, size_t, vid>> b;
			for (auto [v, n] : uses) {
				const size_t at = block_of[v];
				const auto c = std::tuple(how == 2 ? n : 0,
					how == 1 ? blocks.size() - at : at, how == 1 ? ~v : v);
				if (!b || c < *b) b = c;
			}
			open_whole(p, how == 1 ? ~std::get<2>(*b) : std::get<2>(*b));
		}
	}
	/// Branch and bound: a leaf in conflict is opened on one of its variables
	/// or kept for good, and then every conflict it is in is the other side's.
	void search(const plan& p, std::set<tid> kept, bool all,
		std::optional<plan>& b, size_t& left)
	{
		if (!left || !spend(p.end.leaves)) return;
		--left;
		if (p.end.leaves.size() > max_apps || (b && p.created > b->created)) return;
		const auto cs = conflicts(p.end.leaves);
		if (cs.empty()) {
			if (!b || p.cost() < b->cost()) b = p;
			return;
		}
		std::set<move> ms;
		for (const conflict& c : cs) {
			bool open_side = false;
			for (const move& m : c) if (!kept.contains(m.x)) {
				open_side = true;
				ms.insert(m);
			}
			if (!open_side) return;
		}
		const auto os = options_of(p.end, ms);
		const tid x = os[0].m.x;
		std::set<move> mine;
		for (const move& m : ms) if (m.x == x) mine.insert(m);
		if (all) for (vid v : held(x)) mine.insert({ x, v });
		for (auto& o : options_of(p.end, mine))
			if (!b || p.created + o.made <= b->created)
				search({ std::move(o.after), p.created + o.made }, kept, all, b, left);
		kept.insert(x);
		search(p, std::move(kept), all, b, left);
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
	const auto plan = pl.best({ as.begin(), as.end() });
	if (!plan) return std::nullopt;
	std::map<tid, tid> written;
	std::function<tid(tid)> write = [&](tid x) -> tid {
		const auto it = plan->end.opened.find(x);
		if (it == plan->end.opened.end()) return x;
		if (auto w = written.find(x); w != written.end()) return w->second;
		const tid v = g.var(it->second);
		const auto [x0, x1] = pl.halves(x, it->second);
		const tid w0 = write(x0), w1 = write(x1);
		return written[x] = g.disj(g.conj(v, w1), g.conj(g.neg(v), w0));
	};
	substitution all;
	for (tid x : as) if (plan->end.opened.contains(x)) all.apps[x] = write(x);
	p->term = *op.subst(p->term, all);
	opened += plan->end.opened.size();
	// the named form
	const auto left = apps();
	const auto order = pl.order(plan->end.leaves);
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
