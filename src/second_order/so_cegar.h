// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_cegar.h
 * @brief Quantification over Boolean functions: the decision procedure for
 * the hard rest over an algebra 2^m of given bits, by counterexample-guided
 * abstraction refinement on the SAT solver CaDiCaL.
 *
 * `cegar_decide(I, F, phi, left, D)` decides the CLOSED sentence `ex F phi`
 * over B = 2^m, m = `D.width`, for any quantifier prefix: element and
 * function quantifiers in any order and at any place of the negation normal
 * form, nested under conjunctions and disjunctions. It answers true or
 * false, or `nullopt` when the budget runs out or the sentence holds
 * something the method does not read (below).
 *
 * BIT BY BIT. B = 2^m is the product of m copies of {0, 1} and every
 * operation of a term acts on each copy alone: bit i of t' & s, of t | s
 * and of t ^ s is the same operation on bit i of t and s, and bit i of an
 * application f(t_1, ..., t_k) = U_a f(a) t^a is bit i of the minterm
 * coefficient f(a) at a = (bit i of t_1, ..., bit i of t_k). So an element
 * variable is m Boolean variables, a k-ary function variable is its 2^k
 * minterm coefficients, m Boolean variables each (one each for the 0/1
 * coefficients of an sbf[k] variable), and an atom t = 0 is the conjunction
 * over the bits i of "bit i of t is 0" (t != 0 the disjunction). The
 * sentence becomes a quantified Boolean formula whose matrix is an
 * and-inverter graph (AIG). The bits are NOT independent: one quantifier
 * chooses all m bits of its variable at once and an atom joins the bits,
 * so the formula is decided as one game, never atom by atom. Where the points
 * can be asked apart all the same, so_pointwise.h asks with m = 1.
 *
 * PREFIX. The quantifiers are pulled out of the conjunctions and
 * disjunctions (sound: every binder introduces its own variables and the
 * sentence is closed) and grouped by alternation depth: a quantifier joins
 * the block of the nearest enclosing one when they agree and opens the next
 * block otherwise. That is the least number of alternations the tree
 * allows. A subformula shared by two places of the DAG gets its own bound
 * variables at each place.
 *
 * THE GAME (recursive abstraction refinement, as in RAReQS). In a game
 * Q_1 X_1 Q_2 X_2 ... psi the first player looks for a move tau on X_1:
 *   abstraction: the opponent is restricted to the counter-moves mu_1..mu_r
 *     found so far; tau must win against each, i.e. solve
 *     Q_1 (X_1, X_3^1..X_3^r) Q_2 (X_4^1..X_4^r) ... AND_j psi[mu_j/X_2,
 *     X_l^j/X_l], with fresh copies X_l^j of the deeper blocks. No solution:
 *     the first player loses.
 *   check: the opponent plays the rest of the game against tau, with the
 *     negated matrix. No winning counter-move: tau wins. Otherwise its move
 *     mu on X_2 is new (tau beats every earlier one) and refines the
 *     abstraction.
 * Every game object is kept across calls and takes the values of the outer
 * blocks as solver assumptions, so what it learned (its counter-moves, the
 * clauses of its SAT solvers) serves every later call. An abstraction with
 * one block (games of two or three blocks) is ONE incremental SAT solver to
 * which each refinement adds a copy; a deeper abstraction is rebuilt from
 * its copies at each refinement. A game of one block is one SAT call. The
 * copies are built with constant propagation, so a copy reads only the
 * minterm coefficients its counter-move reaches.
 *
 * BUDGET. One unit is one AIG node or Boolean variable made, one SAT call,
 * or one poll of the SAT solver's terminator (every few conflicts and
 * decisions). The count is deterministic. When it is spent, `nullopt`.
 *
 * NOT READ (the answer is then `nullopt`): `D.width == 0`; an opaque
 * leaf or an opaque atom; a function variable used as an element (as `tk::var`;
 * the elimination rewrites such uses into applications first); an
 * application whose number of arguments differs from the arity; a variable
 * bound nowhere (the sentence is not closed).
 *
 * CaDiCaL (MIT) is the copy built into the cvc5 library; its header is
 * external/cadical/cadical.hpp at the same release. A build without that
 * library defines TAU_SO_CEGAR_NO_SAT, and every call then answers
 * `nullopt`.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_CEGAR_H__
#define __IDNI__TAU__SECOND_ORDER__SO_CEGAR_H__

#include <initializer_list>
#include <memory>
#include <optional>

#include "so_ir.h"

#ifndef TAU_SO_CEGAR_NO_SAT
#include "../../external/cadical/cadical.hpp"
#endif

namespace idni::tau_lang::second_order {

/// The algebra 2^width by the bits of its constants.
struct digits {
	unsigned width = 0;
	std::function<bool(cid, unsigned)> bit{};
};

#ifndef TAU_SO_CEGAR_NO_SAT
namespace cegar_impl {

/// The work counter of one decision.
struct budget {
	uint64_t left = 0;
	bool out = false;
	bool spend(uint64_t n = 1) {
		if (out) return false;
		if (left < n) { left = 0; out = true; return false; }
		left -= n;
		return true;
	}
};

/// An and-inverter graph. Node 0 is the constant false; a literal is
/// 2 * node + sign, so 0 is false and 1 is true. AND nodes are hash-consed
/// and fold constants, equal and opposite arguments.
struct aig {
	static constexpr uint32_t F = 0, T = 1;
	static constexpr uint32_t NIL = UINT32_MAX;
	struct node { uint32_t a, b; }; // an input: a = b = NIL

	explicit aig(budget& b) : B(b) { nodes.push_back({ 0, 0 }); }

	budget& B;
	std::vector<node> nodes;

	static uint32_t neg(uint32_t x) { return x ^ 1u; }
	bool is_input(uint32_t n) const { return nodes[n].a == NIL; }

	/// A fresh input; returns its positive literal.
	uint32_t input() {
		B.spend();
		nodes.push_back({ NIL, NIL });
		return 2u * static_cast<uint32_t>(nodes.size() - 1);
	}
	uint32_t mk_and(uint32_t x, uint32_t y) {
		if (x == F || y == F) return F;
		if (x == T) return y;
		if (y == T) return x;
		if (x == y) return x;
		if ((x ^ 1u) == y) return F;
		if (x > y) std::swap(x, y);
		const uint64_t key = (static_cast<uint64_t>(x) << 32) | y;
		if (auto it = strash.find(key); it != strash.end()) return 2u * it->second;
		B.spend();
		nodes.push_back({ x, y });
		const uint32_t n = static_cast<uint32_t>(nodes.size() - 1);
		strash.emplace(key, n);
		return 2u * n;
	}
	uint32_t mk_or(uint32_t x, uint32_t y) { return neg(mk_and(neg(x), neg(y))); }
	uint32_t mk_xor(uint32_t x, uint32_t y) {
		return mk_or(mk_and(x, neg(y)), mk_and(neg(x), y));
	}
	uint32_t mk_ite(uint32_t s, uint32_t t, uint32_t e) {
		if (t == e) return t;
		return mk_or(mk_and(s, t), mk_and(neg(s), e));
	}

	/// The copy of @p root in which each input in @p map (input node ->
	/// literal) is replaced; other inputs stay. Iterative, memoized.
	uint32_t subst(uint32_t root, const std::unordered_map<uint32_t, uint32_t>& map) {
		std::unordered_map<uint32_t, uint32_t> memo; // node -> literal of its copy
		auto lit_of = [&](uint32_t l) { return memo.at(l >> 1) ^ (l & 1u); };
		std::vector<uint32_t> st{ root >> 1 };
		while (!st.empty()) {
			const uint32_t n = st.back();
			if (memo.contains(n)) { st.pop_back(); continue; }
			if (n == 0) { memo.emplace(0, F); st.pop_back(); continue; }
			if (is_input(n)) {
				auto it = map.find(n);
				memo.emplace(n, it == map.end() ? 2u * n : it->second);
				st.pop_back();
				continue;
			}
			const node nd = nodes[n];
			const uint32_t a = nd.a >> 1, b = nd.b >> 1;
			const bool ra = memo.contains(a), rb = memo.contains(b);
			if (!ra) st.push_back(a);
			if (!rb) st.push_back(b);
			if (!ra || !rb) continue;
			st.pop_back();
			memo.emplace(n, mk_and(lit_of(nd.a), lit_of(nd.b)));
		}
		return lit_of(root);
	}

private:
	std::unordered_map<uint64_t, uint32_t> strash;
};

/// Spends one unit of the budget at each poll; stops the solver when the
/// budget is spent.
struct ticker : CaDiCaL::Terminator {
	explicit ticker(budget& b) : B(b) {}
	budget& B;
	bool terminate() override { return !B.spend(); }
};

/// Values of input nodes: the outer blocks of a game, or a move.
using assignment = std::vector<std::pair<uint32_t, bool>>;

/// One incremental CaDiCaL instance over AIG cones (Tseitin encoding).
struct sat {
	sat(aig& a, budget& b) : A(a), B(b), tk(b) { s.connect_terminator(&tk); }
	~sat() { s.disconnect_terminator(); }
	sat(const sat&) = delete;
	sat& operator=(const sat&) = delete;

	aig& A;
	budget& B;
	CaDiCaL::Solver s;
	ticker tk;
	std::unordered_map<uint32_t, int> var; // AIG node -> solver variable
	int nv = 0;
	bool dead = false;                     // the false root was asserted

	/// Asserts the AIG literal @p l.
	void add_root(uint32_t l) {
		if (l == aig::T) return;
		if (l == aig::F) { dead = true; return; }
		encode(l >> 1);
		s.add(slit(l));
		s.add(0);
	}
	/// 10 satisfiable, 20 unsatisfiable, 0 budget spent.
	int solve(const assignment& assume) {
		if (!B.spend()) return 0;
		if (dead) return 20;
		for (auto [n, v] : assume)
			if (auto it = var.find(n); it != var.end())
				s.assume(v ? it->second : -it->second);
		const int r = s.solve();
		return r == 10 || r == 20 ? r : 0;
	}
	/// The model's value of an input node (false when the solver never saw it).
	bool value(uint32_t n) {
		auto it = var.find(n);
		return it != var.end() && s.val(it->second) > 0;
	}

private:
	int slit(uint32_t l) {
		const int v = var.at(l >> 1);
		return (l & 1u) ? -v : v;
	}
	void clause(std::initializer_list<int> c) {
		for (int x : c) s.add(x);
		s.add(0);
	}
	void encode(uint32_t root) {
		if (var.contains(root)) return;
		std::vector<uint32_t> st{ root };
		while (!st.empty()) {
			const uint32_t n = st.back();
			if (var.contains(n)) { st.pop_back(); continue; }
			if (A.is_input(n)) { var.emplace(n, ++nv); st.pop_back(); continue; }
			// an AND node: its arguments are never constants (folded)
			const aig::node nd = A.nodes[n];
			const uint32_t a = nd.a >> 1, b = nd.b >> 1;
			const bool ra = var.contains(a), rb = var.contains(b);
			if (!ra) st.push_back(a);
			if (!rb) st.push_back(b);
			if (!ra || !rb) continue;
			st.pop_back();
			const int v = ++nv;
			var.emplace(n, v);
			const int x = slit(nd.a), y = slit(nd.b);
			clause({ -v, x });
			clause({ -v, y });
			clause({ v, -x, -y });
		}
	}
};

/**
 * A game: blocks of inputs, owned alternately by the first player, who
 * wants `matrix` true, and the second, who wants it false. Inputs in no
 * block are the values of outer blocks, given to `solve`.
 */
struct game {
	game(aig& a, budget& b, std::vector<std::vector<uint32_t>> bl, uint32_t mx)
		: A(a), B(b), blocks(std::move(bl)), matrix(mx) {}

	aig& A;
	budget& B;
	std::vector<std::vector<uint32_t>> blocks;
	uint32_t matrix;

	/// Whether the first player wins under @p params; its winning move on
	/// blocks[0] in @p move. nullopt: budget spent.
	std::optional<bool> solve(const assignment& params, std::vector<bool>* move) {
		if (B.out) return std::nullopt;
		if (blocks.size() <= 1) return solve_base(params, move);
		if (!check) {
			check = std::make_unique<game>(A, B,
				std::vector<std::vector<uint32_t>>(blocks.begin() + 1, blocks.end()),
				aig::neg(matrix));
		}
		const std::vector<uint32_t>& X = blocks[0];
		for (;;) {
			// --- a candidate that beats every counter-move found so far
			std::vector<bool> tau(X.size(), false);
			if (!copies.empty()) {
				if (blocks.size() <= 3) {
					const int r = abs->solve(params);
					if (r == 0) return std::nullopt;
					if (r == 20) return false;
					for (size_t i = 0; i < X.size(); ++i) tau[i] = abs->value(X[i]);
				} else {
					game G = abstraction();
					std::vector<bool> m2;
					auto r = G.solve(params, &m2);
					if (!r) return std::nullopt;
					if (!*r) return false;
					for (size_t i = 0; i < X.size(); ++i) tau[i] = m2[i];
				}
			}
			// --- can the opponent beat it?
			assignment p2 = params;
			for (size_t i = 0; i < X.size(); ++i) p2.emplace_back(X[i], tau[i]);
			std::vector<bool> mu;
			auto r = check->solve(p2, &mu);
			if (!r) return std::nullopt;
			if (!*r) {
				if (move) *move = std::move(tau);
				return true;
			}
			refine(mu);
			if (B.out) return std::nullopt;
		}
	}

private:
	struct copy {
		uint32_t root;                                // the matrix under one counter-move
		std::vector<std::vector<uint32_t>> fresh;     // fresh[l]: copy of blocks[l], l >= 2
	};
	std::unique_ptr<sat> base;     // a game of at most one block
	std::unique_ptr<game> check;   // the opponent's game: blocks[1..], negated matrix
	std::vector<copy> copies;      // one per counter-move
	std::unique_ptr<sat> abs;      // the abstraction when it has one block

	std::optional<bool> solve_base(const assignment& params, std::vector<bool>* move) {
		if (!base) {
			base = std::make_unique<sat>(A, B);
			base->add_root(matrix);
		}
		const int r = base->solve(params);
		if (r == 0) return std::nullopt;
		if (r == 20) return false;
		if (move) {
			move->clear();
			if (!blocks.empty())
				for (uint32_t n : blocks[0]) move->push_back(base->value(n));
		}
		return true;
	}

	/// Adds the copy of the matrix in which the opponent plays @p mu.
	void refine(const std::vector<bool>& mu) {
		std::unordered_map<uint32_t, uint32_t> map;
		for (size_t i = 0; i < blocks[1].size(); ++i)
			map.emplace(blocks[1][i], mu[i] ? aig::T : aig::F);
		copy c;
		c.fresh.resize(blocks.size());
		for (size_t l = 2; l < blocks.size(); ++l)
			for (uint32_t n : blocks[l]) {
				const uint32_t x = A.input();
				map.emplace(n, x);
				c.fresh[l].push_back(x >> 1);
			}
		c.root = A.subst(matrix, map);
		if (blocks.size() <= 3) {
			if (!abs) abs = std::make_unique<sat>(A, B);
			abs->add_root(c.root);
		}
		copies.push_back(std::move(c));
	}

	/// The abstraction as a game of blocks.size() - 2 blocks.
	game abstraction() {
		std::vector<std::vector<uint32_t>> bl(blocks.size() - 2);
		bl[0] = blocks[0];
		uint32_t mx = aig::T;
		for (const copy& c : copies) {
			for (size_t l = 2; l < blocks.size(); ++l) {
				auto& dst = bl[l == 2 ? 0 : l - 2];
				dst.insert(dst.end(), c.fresh[l].begin(), c.fresh[l].end());
			}
			mx = A.mk_and(mx, c.root);
		}
		return game(A, B, std::move(bl), mx);
	}
};

/// The translation of the sentence into blocks of inputs and an AIG matrix.
struct translator {
	translator(ir& i, aig& a, const digits& d) : I(i), A(a), D(d), m(d.width) {}

	ir& I;
	aig& A;
	const digits& D;
	const unsigned m;
	bool fail = false;
	std::vector<std::vector<uint32_t>> levels; // input nodes; level 0 existential

	uint32_t sentence(const std::vector<vid>& F, fid phi) {
		levels.assign(1, {});
		for (vid v : F)
			if (!env.contains(v)) bind(v, 0);
		return formula(phi, 0);
	}

private:
	struct binding {
		std::vector<uint32_t> lits;
		uint32_t serial = 0;
	};
	std::unordered_map<vid, binding> env;
	uint32_t serials = 0;
	std::map<std::pair<tid, std::vector<uint32_t>>, std::vector<uint32_t>> tmemo;
	std::map<std::pair<uint32_t, std::vector<uint32_t>>, uint32_t> fmemo;
	std::unordered_map<fid, bool, id_hash> binder_memo;

	void bind(vid v, unsigned level) {
		const var_info& vi = I.vars[v];
		size_t n = m;
		if (vi.fn) {
			// Each input costs one unit, even before the first gate.
			n = vi.bool_coeffs ? 1 : m;
			for (unsigned i = 0; i < vi.arity; ++i) {
				if (n > A.B.left / 2 || n > SIZE_MAX / 2) {
					fail = true;
					return;
				}
				n *= 2;
			}
		}
		binding b;
		b.serial = ++serials;
		b.lits.reserve(n);
		for (size_t i = 0; i < n && !A.B.out; ++i) {
			const uint32_t l = A.input();
			b.lits.push_back(l);
			levels[level].push_back(l >> 1);
		}
		if (A.B.out) { fail = true; return; }
		env[v] = std::move(b);
	}

	/// The bindings the free variables of a node have here.
	std::vector<uint32_t> signature(const varset& fv) {
		std::vector<uint32_t> s;
		s.reserve(fv.size());
		for (vid v : fv) {
			auto it = env.find(v);
			s.push_back(it == env.end() ? 0 : it->second.serial);
		}
		return s;
	}

	bool has_binder(fid x) {
		if (auto it = binder_memo.find(x); it != binder_memo.end()) return it->second;
		const fnode n = I.f(x);
		bool r = n.k == fk::ex || n.k == fk::all;
		if (!r && (n.k == fk::conj || n.k == fk::disj))
			for (fid c : n.ch) if (has_binder(c)) { r = true; break; }
		binder_memo.emplace(x, r);
		return r;
	}

	/// Bit i of f(args) for the minterm coefficients in @p b.
	uint32_t mux(const binding& b, bool boolc,
		const std::vector<std::vector<uint32_t>>& args, unsigned i,
		size_t j, size_t a)
	{
		if (j == args.size()) return b.lits[boolc ? a : a * m + i];
		const uint32_t s = args[j][i];
		if (s == aig::F) return mux(b, boolc, args, i, j + 1, a);
		if (s == aig::T) return mux(b, boolc, args, i, j + 1, a | (size_t(1) << j));
		return A.mk_ite(s, mux(b, boolc, args, i, j + 1, a | (size_t(1) << j)),
			mux(b, boolc, args, i, j + 1, a));
	}

	/// The m bits of a term.
	std::vector<uint32_t> term(tid x) {
		std::vector<uint32_t> r(m, aig::F);
		if (fail) return r;
		auto key = std::make_pair(x, signature(I.fv_t(x)));
		if (auto it = tmemo.find(key); it != tmemo.end()) return it->second;
		const tnode n = I.t(x);
		switch (n.k) {
		case tk::zero: break;
		case tk::one: r.assign(m, aig::T); break;
		case tk::var: {
			auto it = env.find(n.a);
			if (I.is_fn(n.a) || it == env.end()) { fail = true; break; }
			r = it->second.lits;
			break;
		}
		case tk::cst:
			for (unsigned i = 0; i < m; ++i) r[i] = D.bit(n.a, i) ? aig::T : aig::F;
			break;
		case tk::leaf: fail = true; break;
		case tk::neg: {
			auto c = term(n.ch[0]);
			for (unsigned i = 0; i < m; ++i) r[i] = aig::neg(c[i]);
			break;
		}
		case tk::conj: case tk::disj: case tk::xr: {
			auto c = term(n.ch[0]), d = term(n.ch[1]);
			for (unsigned i = 0; i < m; ++i)
				r[i] = n.k == tk::conj ? A.mk_and(c[i], d[i])
					: n.k == tk::disj ? A.mk_or(c[i], d[i]) : A.mk_xor(c[i], d[i]);
			break;
		}
		case tk::app: {
			auto it = env.find(n.a);
			if (!I.is_fn(n.a) || it == env.end()
				|| n.ch.size() != I.vars[n.a].arity) { fail = true; break; }
			std::vector<std::vector<uint32_t>> args;
			for (tid c : n.ch) args.push_back(term(c));
			if (fail) break;
			const binding& b = env.at(n.a);
			const bool boolc = I.vars[n.a].bool_coeffs;
			for (unsigned i = 0; i < m; ++i) r[i] = mux(b, boolc, args, i, 0, 0);
			break;
		}
		}
		if (A.B.out) fail = true;
		if (!fail) tmemo.emplace(std::move(key), r);
		return r;
	}

	/// The matrix literal of a formula whose binders join the blocks from
	/// @p level on (even levels existential).
	uint32_t formula(fid x, unsigned level) {
		if (fail) return aig::F;
		const bool shared = !has_binder(x);
		std::pair<uint32_t, std::vector<uint32_t>> key;
		if (shared) {
			key = { x.v, signature(I.fv(x)) };
			if (auto it = fmemo.find(key); it != fmemo.end()) return it->second;
		}
		const fnode n = I.f(x);
		uint32_t r = aig::F;
		switch (n.k) {
		case fk::t: r = aig::T; break;
		case fk::f: r = aig::F; break;
		case fk::eq0: {
			r = aig::T;
			for (uint32_t b : term(n.a)) r = A.mk_and(r, aig::neg(b));
			break;
		}
		case fk::ne0: {
			r = aig::F;
			for (uint32_t b : term(n.a)) r = A.mk_or(r, b);
			break;
		}
		case fk::conj:
			r = aig::T;
			for (fid c : n.ch) {
				r = A.mk_and(r, formula(c, level));
				if (r == aig::F || fail) break;
			}
			break;
		case fk::disj:
			r = aig::F;
			for (fid c : n.ch) {
				r = A.mk_or(r, formula(c, level));
				if (r == aig::T || fail) break;
			}
			break;
		case fk::ex: case fk::all: {
			const bool exists = n.k == fk::ex;
			const unsigned lv = exists == (level % 2 == 0) ? level : level + 1;
			if (levels.size() <= lv) levels.resize(lv + 1);
			std::vector<std::pair<vid, std::optional<binding>>> saved;
			for (vid v : n.vars) {
				auto it = env.find(v);
				saved.emplace_back(v, it == env.end() ? std::nullopt
					: std::optional<binding>(it->second));
				bind(v, lv);
			}
			r = formula(n.ch[0], lv);
			for (auto it = saved.rbegin(); it != saved.rend(); ++it) {
				if (it->second) env[it->first] = *it->second;
				else env.erase(it->first);
			}
			break;
		}
		case fk::opaque: fail = true; break;
		}
		if (A.B.out) fail = true;
		if (shared && !fail) fmemo.emplace(std::move(key), r);
		return r;
	}
};

} // namespace cegar_impl
#endif // TAU_SO_CEGAR_NO_SAT

/**
 * @brief Decides the closed sentence `ex F phi` over the algebra @p D, for any
 * prefix inside @p phi.
 * @return true or false; nullopt when the @p left work units, of which it takes
 * what it spends, are not enough or the sentence holds what the method does not
 * read (see the file comment).
 */
inline std::optional<bool> cegar_decide(ir& I, const std::vector<vid>& F,
	fid phi, uint64_t& left, const digits& D)
{
#ifdef TAU_SO_CEGAR_NO_SAT
	(void)I; (void)F; (void)phi; (void)left; (void)D;
	return std::nullopt;
#else
	using namespace cegar_impl;
	if (D.width == 0) return std::nullopt;
	struct account {
		uint64_t& left;
		budget B{ left };
		~account() { left = B.left; }
	} spent{ left };
	budget& B = spent.B;
	aig A(B);
	translator tr(I, A, D);
	uint32_t matrix = tr.sentence(F, phi);
	if (tr.fail || B.out) return std::nullopt;
	// the blocks by alternation, empty ones dropped and neighbours merged
	std::vector<std::vector<uint32_t>> blocks;
	bool first_exists = true, have = false, last_exists = true;
	for (size_t l = 0; l < tr.levels.size(); ++l) {
		if (tr.levels[l].empty()) continue;
		const bool ex = l % 2 == 0;
		if (have && ex == last_exists)
			blocks.back().insert(blocks.back().end(),
				tr.levels[l].begin(), tr.levels[l].end());
		else {
			if (!have) first_exists = ex;
			blocks.push_back(tr.levels[l]);
		}
		have = true;
		last_exists = ex;
	}
	// the first player wants the matrix true: negate for a universal one
	if (!first_exists) matrix = aig::neg(matrix);
	game G(A, B, std::move(blocks), matrix);
	auto r = G.solve({}, nullptr);
	if (!r) return std::nullopt;
	return first_exists ? *r : !*r;
#endif
}
/// The same over B = 2^m, m = `I.C.bits()`.
inline std::optional<bool> cegar_decide(ir& I, const std::vector<vid>& F,
	fid phi, uint64_t budget)
{
	return cegar_decide(I, F, phi, budget, { I.C.bits(),
		[&I](cid c, unsigned i) { return I.C.bit(c, i); } });
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_CEGAR_H__
