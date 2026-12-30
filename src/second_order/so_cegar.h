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
 * false, or `nullopt` when the budget runs out or translation reaches
 * something the method does not read. A constant can cut a junction short.
 *
 * BIT BY BIT. B = 2^m is the product of m copies of {0, 1} and every
 * operation of a term acts on each copy alone: bit i of t' & s, of t | s
 * and of t ^ s is the same operation on bit i of t and s, and bit i of an
 * application f(t_1, ..., t_k) = U_a f(a) t^a is bit i of the minterm
 * coefficient f(a) at a = (bit i of t_1, ..., bit i of t_k). So an element
 * variable is m Boolean variables. A function gets the bits of its
 * coefficients as applications reach them, in its own block even when
 * first read in a later one (one bit shared across the width for an
 * sbf[k] coefficient). An atom t = 0 is the conjunction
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
 * UNSUPPORTED WHEN REACHED (then `nullopt`): `D.width == 0`; an opaque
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
#include <span>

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

	static uint32_t neg(uint32_t x) { return x == NIL ? NIL : x ^ 1u; }
	bool is_input(uint32_t n) const { return nodes[n].a == NIL; }

	/// A fresh input; returns its positive literal.
	uint32_t input() {
		if (!B.spend()) return NIL;
		nodes.push_back({ NIL, NIL });
		return 2u * static_cast<uint32_t>(nodes.size() - 1);
	}
	uint32_t mk_and(uint32_t x, uint32_t y) {
		if (B.out) return NIL;
		if (x == F || y == F) return F;
		if (x == T) return y;
		if (y == T) return x;
		if (x == y) return x;
		if ((x ^ 1u) == y) return F;
		if (x > y) std::swap(x, y);
		const uint64_t key = (static_cast<uint64_t>(x) << 32) | y;
		if (auto it = strash.find(key); it != strash.end()) return 2u * it->second;
		if (!B.spend()) return NIL;
		nodes.push_back({ x, y });
		const uint32_t n = static_cast<uint32_t>(nodes.size() - 1);
		strash.emplace(key, n);
		return 2u * n;
	}
	uint32_t mk_or(uint32_t x, uint32_t y) { return neg(mk_and(neg(x), neg(y))); }
	uint32_t mk_xor(uint32_t x, uint32_t y) {
		const auto a = mk_and(x, neg(y));
		return mk_or(a, mk_and(neg(x), y));
	}
	uint32_t mk_ite(uint32_t s, uint32_t t, uint32_t e) {
		if (t == e) return t;
		const auto a = mk_and(s, t);
		return mk_or(a, mk_and(neg(s), e));
	}

	/// Both copying and encoding need children before parents. Visiting
	/// a node can append to nodes, so take its two literals by value.
	void postorder(uint32_t root, auto& done, auto visit) {
		if (done.contains(root)) return;
		std::vector<uint32_t> st{ root };
		while (!st.empty() && !B.out) {
			const auto n = st.back();
			if (done.contains(n)) { st.pop_back(); continue; }
			const node nd = nodes[n];
			if (n && !is_input(n)) {
				const uint32_t a = nd.a >> 1, b = nd.b >> 1;
				if (!done.contains(a)) st.push_back(a);
				if (!done.contains(b)) st.push_back(b);
				if (st.back() != n) continue;
			}
			st.pop_back();
			visit(n, nd);
		}
	}

	/// Copy with inputs in map replaced by literals. Other inputs stay.
	uint32_t subst(uint32_t root, const std::unordered_map<uint32_t, uint32_t>& map) {
		std::unordered_map<uint32_t, uint32_t> memo;
		auto lit = [&](uint32_t l) { return memo.at(l >> 1) ^ (l & 1u); };
		postorder(root >> 1, memo, [&](uint32_t n, node nd) {
			if (!n) memo.emplace(n, F);
			else if (is_input(n)) {
				auto it = map.find(n);
				memo.emplace(n, it == map.end() ? 2u * n : it->second);
			} else memo.emplace(n, mk_and(lit(nd.a), lit(nd.b)));
		});
		return B.out ? NIL : lit(root);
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
	sat(const sat&) = delete;
	sat& operator=(const sat&) = delete;

	aig& A;
	budget& B;
	// Outlives the solver. A limit can end the search in the middle, and after that the
	// solver takes no call but the one that deletes it.
	ticker tk;
	CaDiCaL::Solver s;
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
		A.postorder(root, var, [&](uint32_t n, aig::node nd) {
			const int v = ++nv;
			var.emplace(n, v);
			if (A.is_input(n)) return;
			const int x = slit(nd.a), y = slit(nd.b);
			clause({ -v, x });
			clause({ -v, y });
			clause({ v, -x, -y });
		});
	}
};

/**
 * A game: blocks of inputs, owned alternately by the first player, who
 * wants `matrix` true, and the second, who wants it false. Inputs in no
 * block are the values of outer blocks, given to `solve`.
 */
struct game {
	using prefix = std::span<const std::vector<uint32_t>>;
	game(aig& a, budget& b, prefix bl, uint32_t mx)
		: A(a), B(b), blocks(bl), matrix(mx) {}

	aig& A;
	budget& B;
	prefix blocks; // the sentence or the enclosing abstraction owns the prefix
	uint32_t matrix;

	/// Whether the first player wins under @p params; its winning move on
	/// blocks[0] in @p move. nullopt: budget spent.
	std::optional<bool> solve(assignment& params, std::vector<bool>* move) {
		if (B.out) return std::nullopt;
		if (blocks.size() <= 1) return solve_base(params, move);
		if (!check) check = std::make_unique<game>(A, B, blocks.subspan(1), aig::neg(matrix));
		const std::vector<uint32_t>& X = blocks[0];
		for (;;) {
			// --- a candidate that beats every counter-move found so far
			std::vector<bool> tau(X.size(), false);
			if (abs || !copies.empty()) {
				if (blocks.size() <= 3) {
					const int r = abs->solve(params);
					if (r == 0) return std::nullopt;
					if (r == 20) return false;
					for (size_t i = 0; i < X.size(); ++i) tau[i] = abs->value(X[i]);
				} else {
					std::vector<bool> m2;
					auto r = abstraction(params, m2);
					if (!r) return std::nullopt;
					if (!*r) return false;
					for (size_t i = 0; i < X.size(); ++i) tau[i] = m2[i];
				}
			}
			// --- can the opponent beat it?
			const size_t outer = params.size();
			for (size_t i = 0; i < X.size(); ++i) params.emplace_back(X[i], tau[i]);
			std::vector<bool> mu;
			auto r = check->solve(params, &mu);
			params.resize(outer);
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
		const bool deep = blocks.size() > 3;
		if (deep) c.fresh.resize(blocks.size());
		for (size_t l = 2; l < blocks.size(); ++l)
			for (uint32_t n : blocks[l]) {
				const uint32_t x = A.input();
				if (B.out) return;
				map.emplace(n, x);
				if (deep) c.fresh[l].push_back(x >> 1);
			}
		c.root = A.subst(matrix, map);
		if (B.out) return;
		if (!deep) {
			if (!abs) abs = std::make_unique<sat>(A, B);
			abs->add_root(c.root);
		} else copies.push_back(std::move(c));
	}

	/// The abstraction as a game of blocks.size() - 2 blocks.
	std::optional<bool> abstraction(assignment& params, std::vector<bool>& move) {
		std::vector<std::vector<uint32_t>> bl(blocks.size() - 2);
		bl[0] = blocks[0];
		uint32_t mx = aig::T;
		for (const copy& c : copies) {
			for (size_t l = 2; l < blocks.size(); ++l) {
				auto& dst = bl[l == 2 ? 0 : l - 2];
				dst.insert(dst.end(), c.fresh[l].begin(), c.fresh[l].end());
			}
			mx = A.mk_and(mx, c.root);
			if (B.out) return std::nullopt;
		}
		return game(A, B, bl, mx).solve(params, &move);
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
		for (vid v : F) {
			if (!env.contains(v)) bind(v, 0);
			if (fail) return aig::NIL;
		}
		return formula(phi, 0);
	}

private:
	struct binding {
		// An element's bits, or the initial consecutive coefficient bits
		// of a function (argument zero fastest, then the output bit).
		std::vector<uint32_t> lits;
		uint32_t serial = 0;
		unsigned level = 0;
		std::map<std::vector<bool>, uint32_t> rows;
	};
	std::unordered_map<vid, binding> env;
	uint32_t serials = 0;
	std::map<std::pair<tid, std::vector<uint32_t>>, std::vector<uint32_t>> tmemo;
	std::map<std::pair<uint32_t, std::vector<uint32_t>>, uint32_t> fmemo;
	std::unordered_map<fid, bool, id_hash> binder_memo;

	uint32_t input(unsigned level) {
		const uint32_t x = A.input();
		if (A.B.out) fail = true;
		else levels[level].push_back(x >> 1);
		return x;
	}
	void bind(vid v, unsigned level) {
		binding b;
		b.serial = ++serials;
		b.level = level;
		if (!I.is_fn(v)) {
			if (m > A.B.left) { A.B.spend(m); fail = true; return; }
			b.lits.reserve(m);
			for (unsigned i = 0; i < m; ++i) b.lits.push_back(input(level));
		}
		env.insert_or_assign(v, std::move(b));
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
		const fnode& n = I.f(x);
		bool r = n.k == fk::ex || n.k == fk::all;
		if (!r && (n.k == fk::conj || n.k == fk::disj))
			for (fid c : n.ch) if (has_binder(c)) { r = true; break; }
		binder_memo.emplace(x, r);
		return r;
	}

	/// Equal argument literals make one choice. The complete corner
	/// and the output bit identify a coefficient across all applications.
	uint32_t mux(binding& b, const std::vector<uint32_t>& args, unsigned bit) {
		auto fixed = [](uint32_t x) -> std::optional<bool> {
			if (x <= aig::T) return x == aig::T;
			return {};
		};
		auto select = [&](uint32_t x, uint32_t lo, uint32_t hi) {
			return fail || A.B.out ? aig::NIL : A.mk_ite(x, hi, lo);
		};
		// Each of the 2^d distinct corners costs at least one input,
		// including those already allocated for this binding.
		const uint64_t room = A.B.left + b.rows.size() + b.lits.size();
		const auto width = static_cast<size_t>(std::bit_width(room));
		bool full = false;
		auto stop = [&](size_t d) -> std::optional<uint32_t> {
			full = d == args.size();
			if (!A.B.out && d < width) return {};
			fail = true;
			return aig::NIL;
		};
		size_t ordinal = 0;
		const size_t k = args.size();
		const bool fits = k < static_cast<size_t>(std::bit_width(size_t(-1)))
			&& bit <= high_bits(size_t(-1), k);
		auto value = [&](const std::vector<bool>& row) {
			// A full walk is in table order. Keep consecutive inputs in
			// a vector until the first gap, without hashing a key per row.
			if (fits && (full || !b.lits.empty())) {
				size_t i = bit;
				if (full) i = (i << k) | ordinal++;
				else for (size_t j = k; j-- > 0; ) i = (i << 1) | row[j];
				if (i < b.lits.size()) return b.lits[i];
				if (i == b.lits.size() && b.rows.empty()) {
					const auto x = input(b.level);
					if (!fail) b.lits.push_back(x);
					return x;
				}
			}
			// Sparse or wider than a machine word. The fixed-width
			// suffix is zero throughout for a bit coefficient.
			auto key = row;
			for (unsigned i = 0; i < static_cast<unsigned>(std::bit_width(m - 1)); ++i)
				key.push_back(((bit >> i) & 1u) != 0);
			auto [it, fresh] = b.rows.try_emplace(std::move(key));
			if (fresh) it->second = input(b.level);
			return it->second;
		};
		return at_corners(args, fixed, select, value, std::identity{}, stop);
	}

	/// The m bits of a term. Entries in tmemo stay put during recursion.
	const std::vector<uint32_t>& term(tid x) {
		static const std::vector<uint32_t> none;
		if (fail) return none;
		auto key = std::make_pair(x, signature(I.fv_t(x)));
		if (auto it = tmemo.find(key); it != tmemo.end()) return it->second;
		const tnode& n = I.t(x);
		std::vector<uint32_t> r(m, aig::F);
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
			if (!D.bit) { fail = true; break; }
			for (unsigned i = 0; i < m; ++i) r[i] = D.bit(n.a, i) ? aig::T : aig::F;
			break;
		case tk::leaf: fail = true; break;
		case tk::neg: {
			const auto& c = term(n.ch[0]);
			if (fail) break;
			for (unsigned i = 0; i < m; ++i) r[i] = aig::neg(c[i]);
			break;
		}
		case tk::conj: case tk::disj: case tk::xr: {
			const auto& c = term(n.ch[0]);
			const auto& d = term(n.ch[1]);
			if (fail) break;
			for (unsigned i = 0; i < m && !A.B.out; ++i)
				r[i] = n.k == tk::conj ? A.mk_and(c[i], d[i])
					: n.k == tk::disj ? A.mk_or(c[i], d[i]) : A.mk_xor(c[i], d[i]);
			break;
		}
		case tk::app: {
			auto it = env.find(n.a);
			if (!I.is_fn(n.a) || it == env.end()
				|| n.ch.size() != I.vars[n.a].arity) { fail = true; break; }
			std::vector<const std::vector<uint32_t>*> args;
			for (tid c : n.ch) {
				args.push_back(&term(c));
				if (fail) return none;
			}
			std::vector<uint32_t> at(args.size());
			for (unsigned i = 0; i < m && !fail && !A.B.out; ++i) {
				for (size_t j = 0; j < args.size(); ++j) at[j] = (*args[j])[i];
				r[i] = mux(it->second, at, I.vars[n.a].bool_coeffs ? 0 : i);
			}
			break;
		}
		}
		if (A.B.out) fail = true;
		if (fail) return none;
		return tmemo.emplace(std::move(key), std::move(r)).first->second;
	}

	/// The matrix literal of a formula whose binders join the blocks from
	/// @p level on (even levels existential).
	uint32_t formula(fid x, unsigned level) {
		if (fail) return aig::NIL;
		const bool shared = !has_binder(x);
		std::pair<uint32_t, std::vector<uint32_t>> key;
		if (shared) {
			key = { x.v, signature(I.fv(x)) };
			if (auto it = fmemo.find(key); it != fmemo.end()) return it->second;
		}
		const fnode& n = I.f(x);
		uint32_t r = aig::F;
		switch (n.k) {
		case fk::t: r = aig::T; break;
		case fk::f: r = aig::F; break;
		case fk::eq0: case fk::ne0:
			for (uint32_t bit : term(n.a)) {
				r = A.mk_or(r, bit);
				if (A.B.out || r == aig::T) break;
			}
			if (n.k == fk::eq0) r = aig::neg(r);
			break;
		case fk::conj: case fk::disj:
			r = n.k == fk::conj ? aig::T : aig::F;
			for (fid c : n.ch) {
				const auto part = formula(c, level);
				if (fail) break;
				r = n.k == fk::conj ? A.mk_and(r, part) : A.mk_or(r, part);
				if (A.B.out || r == (n.k == fk::conj ? aig::F : aig::T)) break;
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
					: std::optional<binding>(std::move(it->second)));
				bind(v, lv);
				if (fail) break;
			}
			r = formula(n.ch[0], lv);
			for (auto it = saved.rbegin(); it != saved.rend(); ++it) {
				if (it->second) env[it->first] = std::move(*it->second);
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
 * what it spends, are not enough or translation reaches an unsupported node.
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
	uint32_t matrix;
	std::vector<std::vector<uint32_t>> blocks;
	bool first_exists = true, last_exists = true;
	{
		translator tr(I, A, D);
		matrix = tr.sentence(F, phi);
		if (tr.fail || B.out) return std::nullopt;
		// Drop empty levels and merge neighbours before releasing the translation.
		for (size_t l = 0; l < tr.levels.size(); ++l) {
			if (tr.levels[l].empty()) continue;
			const bool ex = l % 2 == 0;
			if (!blocks.empty() && ex == last_exists)
				blocks.back().insert(blocks.back().end(),
					tr.levels[l].begin(), tr.levels[l].end());
			else {
				if (blocks.empty()) first_exists = ex;
				blocks.push_back(std::move(tr.levels[l]));
			}
			last_exists = ex;
		}
	}
	// the first player wants the matrix true: negate for a universal one
	if (!first_exists) matrix = aig::neg(matrix);
	game G(A, B, blocks, matrix);
	assignment params;
	auto r = G.solve(params, nullptr);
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
