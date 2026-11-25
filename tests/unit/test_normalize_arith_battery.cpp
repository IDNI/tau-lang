// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A battery for the arithmetic spelling: `normalize_arith` and the atoms
// `simplify_atom` spells keep their value under every assignment, equal forms
// give one node, and a normalised elaborated atom stays elaborated. The
// oracle is cvc5: `bv_formula_sat_status` decides `T ≠ S` over the trees as
// they stand, built without hooks, so no spelling enters the query. Corpora
// come from a fixed seed or from enumeration.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "heuristics/normalize_arith.h"
#include "anti_prenex/foundations/terms.h"

#ifdef TAU_PACK_HAS_BA_BV

#include <array>
#include <functional>
#include <random>

#include "boolean_algebras/bv/bv_ba.h"
#include "boolean_algebras/bv/heuristics/bv_widening.h"

namespace ap = idni::tau_lang::anti_prenexing;

namespace {

size_t bvt(size_t n) { return bv_type_id<node_t>(n); }

// Leaves are built with hooks, which type them; `binary` types the rest.
tref bvvar(const std::string& name, size_t n) {
	use_hooks_guard<node_t> g(true);
	return tau::build_bf_variable(name, bvt(n));
}

tref k(const modular_word& w) {
	use_hooks_guard<node_t> g(true);
	return pack_modular_constant<node_t>(bvt(w.width()), w.to_bits());
}
tref k(uint64_t v, size_t n) { return k(modular_word(n, v)); }

/// `l nt r` as a `bf`. Without hooks a node gets no type of its own, so it
/// is given the type of @p l, which the hooks would propagate.
tref binary(node_t::type nt, tref l, tref r) {
	if (tau::use_hooks) return tau::get(tau::bf, tau::get(nt, l, r));
	const size_t type = tau::get(l).get_ba_type();
	return tau::get_typed(tau::bf, tau::get_typed(nt, l, r, type), type);
}

tref add(tref l, tref r)  { return binary(tau::bf_add, l, r); }
tref sub(tref l, tref r)  { return binary(tau::bf_sub, l, r); }
tref mul(tref l, tref r)  { return binary(tau::bf_mul, l, r); }
tref shl(tref l, tref r)  { return binary(tau::bf_shl, l, r); }
tref shr(tref l, tref r)  { return binary(tau::bf_shr, l, r); }
tref band(tref l, tref r) { return binary(tau::bf_and, l, r); }
tref bor(tref l, tref r)  { return binary(tau::bf_or, l, r); }
tref bxor(tref l, tref r) { return binary(tau::bf_xor, l, r); }
tref bdiv(tref l, tref r) { return binary(tau::bf_div, l, r); }
tref bmod(tref l, tref r) { return binary(tau::bf_mod, l, r); }
tref bmin(tref l, tref r) { return binary(tau::bf_min, l, r); }
tref bmax(tref l, tref r) { return binary(tau::bf_max, l, r); }

tref cmp(tref t) {
	if (tau::use_hooks) return build_bf_neg<node_t>(t);
	const size_t type = tau::get(t).get_ba_type();
	return tau::get_typed(tau::bf, tau::get_typed(tau::bf_neg, t, type),
		type);
}

tref cast(tref t, size_t n) {
	if (tau::use_hooks) return build_bf_cast<node_t>(t, bvt(n));
	return tau::get_typed(tau::bf, tau::get_typed(tau::bf_cast, t, bvt(n)),
		bvt(n));
}

tref eq(tref l, tref r)  { return build_bf_eq<node_t>(l, r); }
tref lt(tref l, tref r)  { return build_bf_lt<node_t>(l, r); }
tref neg(tref a)         { return build_wff_neg<node_t>(a); }

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }
std::string str(tref t) { return t ? tau::get(t).to_str() : "(null)"; }

const auto keep = [](tref t) { return t; };
tref norm(tref t) { return normalize_arith<node_t>(t, keep); }
tref spell(tref a) { return ap::simplify_atom<node_t>(a); }

std::pair<tref, tref> ordered(tref a, tref b) {
	return tau::subtree_less(b, a) ? std::pair{ b, a } : std::pair{ a, b };
}

enum class verdict { equivalent, different, unknown };

std::ostream& operator<<(std::ostream& os, verdict v) {
	return os << (v == verdict::equivalent ? "equivalent"
		: v == verdict::different ? "different" : "unknown");
}

verdict decide(tref query) {
	const auto s = bv_formula_sat_status<node_t>(query)
		.value_or(std::nullopt);
	if (!s || *s == bv_sat_status::unknown) return verdict::unknown;
	return *s == bv_sat_status::unsat ? verdict::equivalent
		: verdict::different;
}

verdict same_value(tref a, tref b) {
	if (same(a, b)) return verdict::equivalent;
	use_hooks_guard<node_t> g(false);
	return decide(build_bf_neq<node_t>(a, b));
}

verdict same_truth(tref a, tref b) {
	if (same(a, b)) return verdict::equivalent;
	use_hooks_guard<node_t> g(false);
	return decide(build_wff_or<node_t>(
		build_wff_and<node_t>(a, build_wff_neg<node_t>(b)),
		build_wff_and<node_t>(build_wff_neg<node_t>(a), b)));
}

/// `normalize_arith` with the caller's identity and with bv's own Boolean
/// simplifier: both spellings keep the value of @p t.
void check_term(tref t) {
	REQUIRE(tau::get(t).get_ba_type() != 0);
	const tref s = norm(t);
	INFO("input:   ", str(t));
	INFO("spelled: ", str(s));
	CHECK(same_value(t, s) == verdict::equivalent);
	const tref b = simplify_bv_term<node_t>(t).value_or(nullptr);
	REQUIRE(b != nullptr);
	if (same(b, s)) return;
	INFO("simplify_bv_term: ", str(b));
	CHECK(same_value(t, b) == verdict::equivalent);
}

void check_atom(tref a) {
	const tref s = spell(a);
	INFO("atom:    ", str(a));
	INFO("spelled: ", str(s));
	CHECK(same_truth(a, s) == verdict::equivalent);
}

/// Every input of a group normalises to one node.
void check_one_node(const std::function<tref(tref)>& f,
	const std::vector<tref>& group)
{
	REQUIRE(!group.empty());
	const tref first = f(group.front());
	for (tref t : group) {
		const tref r = f(t);
		INFO("input:  ", str(t));
		INFO("gives:  ", str(r));
		INFO("first gives: ", str(first));
		CHECK(same(r, first));
	}
}

/// The constants a width makes interesting: 0, 1, 2^(n-1), 2^(n-1) + 1,
/// 2^n - 1.
std::vector<modular_word> edge_values(size_t n) {
	const modular_word one(n, 1), half = one.shl(n - 1);
	std::vector<modular_word> r{ modular_word(n), one };
	for (const modular_word& w : { half, half + one, -one })
		if (std::ranges::find(r, w) == r.end()) r.push_back(w);
	return r;
}

using binary_op = tref (*)(tref, tref);
const binary_op binaries[] = { add, sub, mul, shl, shr, band, bxor, bdiv, bor,
	bmod, bmin, bmax };

/// Terms of one width over two or three variables, from a fixed seed: the
/// raw output of `mt19937_64` is fixed by the standard, unlike the
/// distributions. A cast reads an operand of another width over its own
/// variables `u` and `v`.
struct generator {
	std::mt19937_64 rng;
	size_t n;
	size_t vars = 3;

	generator(size_t width, uint64_t seed) : rng(seed), n(width) {}

	size_t pick(size_t m) { return size_t(rng() % m); }

	tref variable(size_t w) {
		static const char* own[] = { "x", "y", "z" };
		static const char* other[] = { "u", "v" };
		return w == n ? bvvar(own[pick(vars)], w)
			: bvvar(other[pick(2)], w);
	}

	tref constant(size_t w) {
		const auto edges = edge_values(w);
		if (pick(4)) return k(edges[pick(edges.size())]);
		return k(modular_word(w, rng()));
	}

	tref leaf(size_t w) { return pick(3) ? variable(w) : constant(w); }

	tref term(size_t depth) { return term(depth, n); }

	tref term(size_t depth, size_t w) {
		if (depth == 0 || pick(5) == 0) return leaf(w);
		auto sub_term = [&] { return term(depth - 1, w); };
		// indices into `binaries`, the form operators twice; 12 is the
		// complement, 13 a cast
		static constexpr size_t ops[] = { 0, 0, 1, 1, 2, 2, 3, 3, 4, 5,
			6, 7, 8, 9, 10, 11, 12, 12, 13, 13 };
		const size_t op = ops[pick(std::size(ops))];
		if (op == 12) return cmp(sub_term());
		if (op == 13) {
			size_t m = 1 + pick(5);
			if (m == w) m = w == 1 ? 2 : w - 1;
			return cast(term(depth - 1, m), w);
		}
		// operands one after the other: the order of arguments is unspecified
		const tref l = sub_term();
		const tref r = op == 3 && pick(2) ? k(pick(w + 2), w) : sub_term();
		return binaries[op](l, r);
	}

	/// A sum of up to three monomials with edge coefficients over atoms a
	/// form reads, opaque ones included, plus a constant.
	tref linear() {
		const tref x = bvvar("x", n), y = bvvar("y", n), z = bvvar("z", n);
		const tref atoms[] = { x, y, z, x, y, mul(x, y), bdiv(x, y),
			band(x, z), cast(bvvar("u", n + 1), n), cmp(y), bmin(x, y),
			bmax(x, y), bmax(y, x) };
		const auto edges = edge_values(n);
		tref t = nullptr;
		for (size_t i = 0, m = 1 + pick(3); i < m; ++i) {
			const tref c = k(pick(3) ? edges[pick(edges.size())]
				: modular_word(n, rng()));
			const tref mono = mul(c, atoms[pick(std::size(atoms))]);
			t = !t ? mono : pick(3) ? add(t, mono) : sub(t, mono);
		}
		return pick(2) ? add(t, constant(n)) : t;
	}
};

/// Every binary operator over every pair of `x`, `y` and the edge
/// constants, a complement and a cast of each, built without hooks.
std::vector<tref> depth_one_terms(size_t n) {
	use_hooks_guard<node_t> g(false);
	std::vector<tref> leaves{ bvvar("x", n), bvvar("y", n) };
	for (const modular_word& w : edge_values(n)) leaves.push_back(k(w));
	std::vector<tref> r;
	for (binary_op op : binaries)
		for (tref l : leaves)
			for (tref m : leaves) r.push_back(op(l, m));
	for (tref l : leaves) r.push_back(cmp(l));
	for (size_t m = 1; m <= 5; ++m) {
		if (m == n) continue;
		r.push_back(cast(bvvar("u", m), n));
		r.push_back(cast(add(bvvar("u", m), bvvar("v", m)), n));
	}
	return r;
}

/// The atoms of each SIMPLIFY_ATOM arithmetic rule at width @p n >= 2.
std::vector<tref> rule_atoms(size_t n) {
	const tref x = bvvar("x", n), y = bvvar("y", n), z = bvvar("z", n);
	const modular_word one(n, 1), half = one.shl(n - 1);
	const tref kh = k(half), k1 = k(one), k2 = k(2, n);
	std::vector<tref> r;
	// PIN, one and two lone variables, a variable on both sides, a cast
	for (tref a : { eq(add(y, k1), x), eq(x, add(y, z)), eq(add(k1, mul(k2,
		y)), z), eq(x, add(x, y)), eq(sub(x, y), x), eq(y, x), eq(x, y),
		eq(cast(bvvar("u", n + 1), n), add(x, y)), eq(cast(x, n + 1),
		cast(y, n + 1)) }) r.push_back(a), r.push_back(neg(a));
	const size_t top = (size_t{1} << n) - 1;
	for (size_t c = 0; c <= top; ++c) {
		const tref kc = k(c, n);
		// SIGN, the tie included, and VALUATION
		r.push_back(eq(add(mul(kh, x), mul(kh, y)), kc));
		r.push_back(eq(sub(mul(kh, x), y), kc));
		r.push_back(eq(mul(kh, x), kc));
		r.push_back(eq(mul(k2, x), kc));
		r.push_back(neg(eq(mul(k2, x), kc)));
		r.push_back(eq(add(mul(k2, x), mul(k(4, n), y)), kc));
		// a form with no monomial
		r.push_back(eq(add(x, k1), add(x, kc)));
		r.push_back(neg(eq(add(sub(x, y), y), add(x, kc))));
		// TWO SIDES
		r.push_back(eq(sub(x, y), kc));
		r.push_back(eq(add(x, y), add(z, kc)));
		r.push_back(eq(add(mul(k(3, n), x), y), sub(mul(kh, z), kc)));
		// CONSTANT RIGHT and BOUNDARY
		for (tref t : { x, add(x, k1), add(x, y), mul(k2, x),
			add(mul(k2, x), k1), sub(kc, y) })
		{
			r.push_back(lt(kc, t));
			r.push_back(lt(t, kc));
			r.push_back(neg(lt(kc, t)));
		}
	}
	return r;
}

/// Atoms over generated sides: every constant against each side, and
/// pairs of sides, under `=`, `<` and their negations.
std::vector<tref> generated_atoms(size_t n, size_t sides, uint64_t seed) {
	generator g(n, seed);
	std::vector<tref> ts;
	for (size_t i = 0; i < sides; ++i)
		ts.push_back(n >= 2 && g.pick(2) ? g.linear()
			: g.term(1 + g.pick(2)));
	std::vector<tref> r;
	const size_t top = (size_t{1} << n) - 1;
	for (tref t : ts)
		for (size_t c = 0; c <= top; ++c) {
			r.push_back(eq(t, k(c, n)));
			r.push_back(lt(t, k(c, n)));
			r.push_back(lt(k(c, n), t));
		}
	for (size_t i = 0; i + 1 < ts.size(); ++i) {
		const tref l = ts[i], m = ts[i + 1];
		for (tref a : { eq(l, m), lt(l, m), lt(m, l) })
			r.push_back(a), r.push_back(neg(a));
	}
	return r;
}

/// Sets `bv_widening` for the enclosing scope.
struct bv_widening_scope {
	bool prev;
	bv_widening_scope() : prev(bv_widening) { bv_widening = true; }
	~bv_widening_scope() { bv_widening = prev; }
};

tref parse_term(const std::string& s, bool hooks = true) {
	tau::get_options opts{ .parse = { .start = tau::bf },
		.reget_with_hooks = hooks };
	const tref t = tau::get(s, opts).value_or(nullptr);
	REQUIRE(t != nullptr);
	return t;
}

tref parse_atom(const std::string& s) {
	const tref t = tau::get(s, parse_wff()).value_or(nullptr);
	REQUIRE(t != nullptr);
	return t;
}

} // namespace

TEST_SUITE("normalize_arith battery: equivalence") {

	TEST_CASE("the oracle tells values apart") {
		const tref x = bvvar("x", 4), y = bvvar("y", 4);
		CHECK(same_value(x, add(x, k(1, 4))) == verdict::different);
		CHECK(same_value(add(x, y), add(y, x)) == verdict::equivalent);
		CHECK(same_value(mul(x, k(2, 4)), shl(x, k(1, 4)))
			== verdict::equivalent);
		CHECK(same_value(bdiv(x, x), k(1, 4)) == verdict::different);
		CHECK(same_truth(lt(x, k(1, 4)), eq(x, k(0, 4)))
			== verdict::equivalent);
		CHECK(same_truth(lt(x, k(1, 4)), eq(x, k(1, 4)))
			== verdict::different);
	}

	TEST_CASE("depth one, every operator over the edge constants") {
		for (size_t n = 1; n <= 4; ++n)
			for (tref t : depth_one_terms(n)) check_term(t);
	}

	TEST_CASE("generated terms, built with and without hooks") {
		for (size_t n = 1; n <= 4; ++n)
			for (bool hooks : { true, false }) {
				generator g(n, 0x5eed0000 + 16 * n + hooks);
				for (size_t i = 0; i < 150; ++i) {
					g.vars = 2 + g.pick(2);
					const size_t depth = 2 + g.pick(3);
					tref t;
					{
						use_hooks_guard<node_t> h(hooks);
						t = g.term(depth);
					}
					check_term(t);
				}
			}
	}

	TEST_CASE("generated linear terms") {
		for (size_t n = 2; n <= 4; ++n) {
			generator g(n, 0x11ea0000 + n);
			for (size_t i = 0; i < 60; ++i) check_term(g.linear());
		}
	}

	TEST_CASE("the atoms of every rule keep their truth value") {
		for (size_t n = 2; n <= 4; ++n)
			for (tref a : rule_atoms(n)) check_atom(a);
	}

	TEST_CASE("atoms over generated sides keep their truth value") {
		for (size_t n = 1; n <= 4; ++n)
			for (tref a : generated_atoms(n, 10, 0xa70b0000 + n))
				check_atom(a);
	}

	TEST_CASE("width 1 atoms") {
		const tref x = bvvar("x", 1), y = bvvar("y", 1), z = bvvar("z", 1);
		for (tref t : { add(x, y), sub(x, y), mul(x, y), mul(add(x, y),
			sub(z, x)), cmp(add(x, y)), shl(x, y), bdiv(add(x, y), z),
			cast(add(bvvar("u", 3), bvvar("v", 3)), 1) })
			for (tref r : { z, k(0, 1), k(1, 1), add(z, x) })
				for (tref a : { eq(t, r), lt(t, r), lt(r, t) })
					check_atom(a), check_atom(neg(a));
	}
}

TEST_SUITE("normalize_arith battery: lattice") {

	TEST_CASE("LATTICE PAIRS keeps the value") {
		for (size_t n = 2; n <= 4; ++n) {
			const tref x = bvvar("x", n), y = bvvar("y", n),
				z = bvvar("z", n), k3 = k(3, n);
			const tref mx = bmax(x, y), mn = bmin(y, x);
			for (tref t : { sub(mx, mn), add(mul(k3, mx), mn),
				sub(cmp(mx), mn), add(add(mx, z), mn),
				sub(mul(k3, add(mx, mn)), mul(k3, mx)),
				add(add(bmax(mx, z), bmin(mx, z)), bmin(x, y)) })
					check_term(t);
		}
	}

	TEST_CASE("the rows on two lattice terms or a shared operand") {
		for (size_t n = 2; n <= 4; ++n) {
			const tref x = bvvar("x", n), y = bvvar("y", n);
			for (tref s : { x, add(x, k(1, n)) })
				for (tref t : { y, mul(k(2, n), y) })
					for (tref a : { lt(s, bmin(s, t)), lt(s, bmin(t, s)),
						lt(bmax(s, t), s), lt(bmax(t, s), s),
						lt(bmax(s, t), bmin(t, s)),
						lt(bmin(s, t), bmax(t, s)), eq(bmax(s, t),
						bmin(s, t)), eq(sub(bmax(s, t), bmin(t, s)),
						k(0, n)), lt(bmin(s, t), t), lt(s, bmax(s, t)),
						lt(bmin(t, s), s), lt(t, bmax(t, s)),
						eq(bmin(s, t), s), eq(t, bmin(s, t)),
						eq(bmax(t, s), s), eq(add(bmin(s, t), y), add(s, y)),
						eq(mul(k(2, n), bmin(s, t)), mul(k(2, n), s)) })
							check_atom(a), check_atom(neg(a));
		}
	}

	TEST_CASE("a shared operand: the equation, its order literal and BOUNDARY's arrival are one node") {
		for (size_t n = 2; n <= 4; ++n) {
			const tref x = bvvar("x", n), y = bvvar("y", n);
			const tref k1 = k(1, n);
			for (tref s : { x, add(x, k1) })
				for (tref t : { y, mul(k(2, n), y), k(2, n) }) {
					check_one_node(spell, { eq(bmin(s, t), s),
						eq(s, bmin(t, s)), neg(lt(t, s)),
						lt(sub(bmin(s, t), s), k1) });
					check_one_node(spell, { eq(bmax(s, t), s),
						neg(lt(s, t)), lt(sub(s, bmax(t, s)), k1) });
					check_one_node(spell, { lt(bmin(s, t), s), lt(t, s) });
					check_one_node(spell, { lt(s, bmax(t, s)), lt(s, t) });
				}
		}
	}

	TEST_CASE("CONSTANT OPERAND: every constant operand against every constant side") {
		for (size_t n : { size_t{3}, size_t{4} }) {
			const tref x = bvvar("x", n);
			const size_t top = (size_t{1} << n) - 1;
			for (size_t c = 0; c <= top; ++c) {
				const tref kc = k(c, n);
				const tref ms[] = { bmin(x, kc), bmin(kc, x), bmax(x, kc),
					bmax(kc, x) };
				for (size_t d = 0; d <= top; ++d) {
					const tref kd = k(d, n);
					for (tref m : ms)
						for (tref a : { lt(m, kd), lt(kd, m), eq(m, kd) })
							check_atom(a);
					for (tref a : { lt(ms[0], kd), lt(kd, ms[2]),
						eq(kd, ms[1]), eq(ms[3], kd) }) check_atom(neg(a));
				}
			}
		}
	}

	TEST_CASE("THE MINUEND ROW keeps the truth value") {
		for (size_t n = 2; n <= 4; ++n) {
			const tref x = bvvar("x", n), y = bvvar("y", n),
				z = bvvar("z", n);
			const size_t top = (size_t{1} << n) - 1;
			auto monuses = [](tref s, tref t) {
				return std::vector<tref>{ sub(s, bmin(s, t)),
					sub(s, bmin(t, s)), sub(bmax(s, t), t) };
			};
			std::vector<tref> ss{ x, add(x, k(1, n)) };
			for (const modular_word& w : edge_values(n)) ss.push_back(k(w));
			for (tref s : ss)
				for (tref m : monuses(s, y))
					for (tref E : { m, sub(m, bmin(m, z)),
						sub(bmax(m, z), z) })
					{
						for (tref a : { lt(s, E), lt(m, E), lt(E, s) })
							check_atom(a), check_atom(neg(a));
						for (size_t c = 0; c <= top; ++c)
							check_atom(lt(E, k(c, n))),
							check_atom(lt(k(c, n), E));
					}
		}
	}

	TEST_CASE("an atom and its CONSTANT RIGHT or BOUNDARY spelling are one node") {
		for (size_t n : { size_t{3}, size_t{4} }) {
			const tref x = bvvar("x", n);
			const size_t top = (size_t{1} << n) - 1;
			const tref k0 = k(0, n), k1 = k(1, n), kt = k(top, n);
			for (size_t c = 0; c <= top; ++c)
				for (tref m : { bmin(x, k(c, n)), bmax(k(c, n), x) }) {
					check_one_node(spell, { lt(m, k1), eq(m, k0),
						eq(k0, m) });
					check_one_node(spell, { lt(m, kt), neg(eq(m, kt)) });
					for (size_t d = 0; d < top; ++d)
						check_one_node(spell, { lt(k(d, n), m),
							neg(lt(m, k(d + 1, n))) });
				}
		}
	}
}

TEST_SUITE("normalize_arith battery: widths above 64") {

	TEST_CASE("constants fold and coefficients near 2^(n-1) are signed") {
		for (size_t n : { size_t{65}, size_t{72}, size_t{128} }) {
			const tref x = bvvar("x", n), y = bvvar("y", n);
			const modular_word one(n, 1), half = one.shl(n - 1),
				w64 = modular_word(n, UINT64_MAX);
			// built without hooks, so that the spelling does the folding
			std::vector<tref> in;
			{
				use_hooks_guard<node_t> g(false);
				in = { add(k(w64), k(one)), mul(k(w64), k(w64)),
					sub(k(one), k(w64 + one)), add(mul(k(half), x),
					mul(k(half), x)), mul(k(half + one), x),
					add(x, k(half)), add(x, k(half + one)),
					shl(x, k(n - 1, n)), sub(mul(k(half + one), x),
					mul(k(half), y)) };
			}
			const tref expected[] = { k(w64 + one), k(w64 * w64), k(-w64),
				k(modular_word(n)), sub(k(modular_word(n)), mul(k(half
				- one), x)), add(x, k(half)), sub(x, k(half - one)),
				mul(k(half), x), sub(mul(k(half), y), mul(k(half - one),
				x)) };
			for (size_t i = 0; i < in.size(); ++i) {
				INFO("input: ", str(in[i]));
				INFO("gives: ", str(norm(in[i])));
				CHECK(same(norm(in[i]), expected[i]));
			}
			// a dense coefficient is beyond the oracle's reach here, so
			// these sums keep to sparse ones
			for (tref t : { add(add(x, k(w64)), k(one)), cmp(add(x, k(w64))),
				shl(add(x, y), k(64, n)), sub(add(x, k(half)), add(y,
				k(half + one))) }) check_term(t);
		}
	}

	TEST_CASE("valuation and two sides") {
		for (size_t n : { size_t{65}, size_t{72}, size_t{128} }) {
			const auto [a, b] = ordered(bvvar("x", n), bvvar("y", n));
			const modular_word one(n, 1), p63 = one.shl(63),
				p64 = one.shl(64);
			CHECK(tau::get(spell(eq(mul(k(p64), a), k(p63)))).equals_F());
			CHECK(tau::get(spell(neg(eq(mul(k(p64), a), k(p63)))))
				.equals_T());
			const tref kept = eq(mul(k(p64), a), k(p64));
			CHECK(same(spell(kept), kept));
			CHECK(same(spell(eq(sub(a, b), k(p64))),
				eq(a, add(b, k(p64)))));
			// at bv[65], 2^64 is 2^(n-1), which is added
			CHECK(same(spell(eq(sub(b, a), k(p64))), eq(a, n == 65
				? add(b, k(p64)) : sub(b, k(p64)))));
			for (tref t : { eq(sub(mul(k(p64), a), b), k(p63)),
				eq(add(a, k(p64)), add(b, k(-one))), lt(add(a, k(one)),
				k(one)), lt(k(-one - one), a) }) check_atom(t);
		}
	}
}

TEST_SUITE("normalize_arith battery: canonicity") {

	const size_t n = 8;

	TEST_CASE("the complement bridge") {
		const tref x = bvvar("x", n);
		check_one_node(norm, { cmp(x), sub(k(255, n), x),
			sub(sub(k(0, n), x), k(1, n)), add(mul(k(255, n), x),
			k(255, n)), cmp(add(sub(x, x), x)) });
		check_one_node(norm, { cmp(add(x, k(1, n))), sub(k(254, n), x),
			add(cmp(x), k(255, n)) });
		check_one_node(norm, { cmp(mul(k(2, n), x)),
			sub(k(255, n), mul(k(2, n), x)) });
	}

	TEST_CASE("the constant leads") {
		const tref x = bvvar("x", n);
		check_one_node(norm, { sub(k(5, n), x), add(sub(k(0, n), x),
			k(5, n)), add(cmp(x), k(6, n)), add(mul(k(255, n), x),
			k(5, n)) });
		check_one_node(norm, { sub(k(0, n), x), mul(x, k(255, n)),
			sub(cmp(x), k(255, n)) });
	}

	TEST_CASE("content order: permuted summands and factors") {
		const tref x = bvvar("x", n), y = bvvar("y", n), z = bvvar("z", n);
		const std::array<tref, 3> atoms{ x, bdiv(y, z), band(x, y) };
		const std::array<tref, 3> monos{ mul(k(3, n), cast(bvvar("u", 16),
			n)), mul(k(200, n), y), k(7, n) };
		for (const auto& as : { atoms, monos }) {
			std::vector<tref> sums, products;
			std::array<size_t, 3> p{ 0, 1, 2 };
			do {
				const tref a = as[p[0]], b = as[p[1]], c = as[p[2]];
				sums.push_back(add(add(a, b), c));
				sums.push_back(add(a, add(b, c)));
				products.push_back(mul(mul(a, b), c));
				products.push_back(mul(a, mul(b, c)));
			} while (std::ranges::next_permutation(p).found);
			check_one_node(norm, sums);
			check_one_node(norm, products);
		}
	}

	TEST_CASE("SIGN: a form and its negative give one atom") {
		const auto [a, b] = ordered(bvvar("x", n), bvvar("y", n));
		const tref h = k(128, n), z = k(0, n);
		check_one_node(spell, { eq(add(mul(h, a), b), z),
			eq(sub(mul(h, a), b), z), eq(add(b, mul(h, a)), z),
			eq(z, add(mul(h, a), b)), eq(mul(h, a), sub(z, b)),
			eq(add(add(mul(h, a), b), k(1, n)), k(1, n)) });
		// every coefficient 2^(n-1)
		check_one_node(spell, { eq(mul(h, a), h), eq(add(mul(h, a), h), z),
			eq(sub(z, mul(h, a)), h) });
		check_one_node(spell, { eq(add(mul(h, a), mul(h, b)), h),
			eq(mul(h, a), add(mul(h, b), h)), eq(sub(mul(h, a),
			mul(h, b)), h) });
		// two sides of a general form
		const tref c = bvvar("z", n);
		check_one_node(spell, { eq(sub(a, b), add(c, k(3, n))),
			eq(sub(b, a), sub(k(253, n), c)), eq(add(c, b), sub(a,
			k(3, n))), eq(sub(sub(a, b), c), k(3, n)) });
	}

	TEST_CASE("PIN: the side of a lone variable") {
		const tref i = bvvar("i", n), o = bvvar("o", n);
		check_one_node(spell, { eq(add(i, k(1, n)), o),
			eq(o, add(i, k(1, n))), eq(o, add(k(1, n), i)) });
		check_one_node(spell, { neg(eq(add(i, k(1, n)), o)),
			neg(eq(o, add(k(1, n), i))) });
		const auto [a, b] = ordered(bvvar("a", n), bvvar("b", n));
		check_one_node(spell, { eq(a, b), eq(b, a) });
		check_one_node(spell, { neg(eq(a, b)), neg(eq(b, a)) });
	}

	TEST_CASE("BOUNDARY: as the equation written directly") {
		const tref x = bvvar("x", n), y = bvvar("y", n);
		const tref x1 = add(x, k(1, n)), t = add(x, y);
		check_one_node(spell, { lt(x1, k(1, n)), eq(x1, k(0, n)),
			eq(k(0, n), x1), eq(x, k(255, n)) });
		check_one_node(spell, { lt(k(254, n), x1), eq(x1, k(255, n)),
			eq(x, k(254, n)) });
		check_one_node(spell, { lt(t, k(1, n)), eq(t, k(0, n)) });
		check_one_node(spell, { lt(k(0, n), t), neg(eq(t, k(0, n))) });
		check_one_node(spell, { lt(t, k(255, n)), neg(eq(t, k(255, n))) });
		check_one_node(spell, { lt(k(3, n), t), neg(lt(t, k(4, n))) });
		CHECK(tau::get(spell(lt(t, k(0, n)))).equals_F());
	}

	TEST_CASE("width 1: arithmetic as Boolean") {
		const tref x = bvvar("x", 1), y = bvvar("y", 1), z = bvvar("z", 1);
		check_one_node(norm, { add(x, y), sub(x, y), bxor(x, y) });
		check_one_node(norm, { mul(x, y), band(x, y) });
		check_one_node(spell, { eq(add(x, y), z), eq(sub(x, y), z),
			eq(bxor(x, y), z) });
	}
}

TEST_SUITE("normalize_arith battery: widening") {

	// A widened atom, simplified, widens to itself.
	TEST_CASE("a normalised elaborated atom stays elaborated") {
		bv_widening_scope widen;
		for (const char* s : {
			"o:bv[8] = min(x:bv[8] * y:bv[8], { 200 }:bv[8])",
			"o:bv[8] = x:bv[8] + y:bv[8] + { 1 }:bv[8]",
			"x:bv[8] * y:bv[8] <= z:bv[8]",
			"x:bv[8] * y:bv[8] < z:bv[8]",
			"x:bv[8] + y:bv[8] = z:bv[8] + w:bv[8]",
			"x:bv[8] + y:bv[8] != z:bv[8] + { 255 }:bv[8]",
			"x:bv[8] + y:bv[8] < z:bv[8]",
			"x:bv[8] * { 3 }:bv[8] + y:bv[8] = z:bv[8] * { 2 }:bv[8]",
			"(x:bv[8] + y:bv[8]) * z:bv[8] = w:bv[8] * { 2 }:bv[8]",
			"x:bv[8] + { 1 }:bv[8] < { 1 }:bv[8]",
			"{ 3 }:bv[8] < x:bv[8] + y:bv[8]",
			"(x:bv[8] << { 2 }:bv[8]) = y:bv[8] + z:bv[8]",
			"(x:bv[8] + y:bv[8]) / z:bv[8] = w:bv[8]",
			"x:bv[4] * y:bv[4] + z:bv[4] * w:bv[4] = { 0 }:bv[4]",
			"x:bv[4] + y:bv[4] + z:bv[4] = x:bv[4] + { 1 }:bv[4]",
			"x:bv[4] - y:bv[4] = z:bv[4] + w:bv[4]",
			"o:bv[8] = x:bv[8] * { 2 }:bv[8] - x:bv[8] - x:bv[8] + { 5 }:bv[8]",
			"x:bv[8] * y:bv[8] + z:bv[8] = x:bv[8] * y:bv[8] + { 7 }:bv[8]",
			"x:bv[8] = x:bv[8] * y:bv[8] + { 1 }:bv[8]",
			"x:bv[8] + y:bv[8] < y:bv[8] + x:bv[8] + { 1 }:bv[8]" })
		{
			const tref a = parse_atom(s);
			const tref w = widen_bv_arithmetic<node_t>(a).value_or(nullptr);
			REQUIRE(w != nullptr);
			const tref n = spell(w);
			const tref again = widen_bv_arithmetic<node_t>(n)
				.value_or(nullptr);
			INFO("atom:       ", std::string(s));
			INFO("widened:    ", str(w));
			INFO("normalised: ", str(n));
			INFO("again:      ", str(again));
			CHECK(same_truth(w, n) == verdict::equivalent);
			CHECK(same(again, n));
		}
	}
}

TEST_SUITE("normalize_arith battery: former bv simplification cases") {

	std::vector<std::string> differential_corpus() {
		const std::vector<std::string> arith = { "+", "-", "*", "/" };
		const std::vector<std::string> nonblock = { "<<", ">>", "%", "&",
			"|", "^", "!&", "!|", "!^" };
		auto leaf = [](int i, int w, bool c) {
			return c ? "{" + std::to_string(1 + i % 3) + "}:bv["
				+ std::to_string(w) + "]"
				: "v" + std::to_string(1 + i % 4) + ":bv["
				+ std::to_string(w) + "]";
		};
		std::vector<std::string> r = {
			"((i1:bv[8]+i2:bv[8])<<{1}:bv[8])+i3:bv[8]",
			"((i1:bv[8]+i2:bv[8])<<{1}:bv[8])+((i3:bv[8]+i4:bv[8])<<{1}:bv[8])",
			"((i1:bv[8]*i2:bv[8])%{3}:bv[8])*i4:bv[8]",
			"((i1:bv[8]+i2:bv[8])&i3:bv[8])+i4:bv[8]",
			"((i1:bv[8]+i2:bv[8])|i3:bv[8])+i4:bv[8]",
			"((i1:bv[8]+i2:bv[8])^i3:bv[8])+i4:bv[8]" };
		for (int w : { 2, 4 }) {
			for (const auto& a : arith)
				for (const auto& nb : nonblock) {
					const std::string block = "(" + leaf(0, w, false) + a
						+ leaf(1, w, false) + ")", other = leaf(2, w, true);
					r.push_back("(" + block + ")" + nb + other);
					r.push_back(other + nb + "(" + block + ")");
					const std::string seam = "((" + leaf(0, w, false) + a
						+ leaf(1, w, true) + ")" + nb + leaf(2, w, false)
						+ ")", tail = leaf(3, w, true);
					r.push_back(seam + a + tail);
					r.push_back(tail + a + seam);
				}
			for (const auto& a1 : arith)
				for (const auto& a2 : arith)
					r.push_back("((" + leaf(0, w, false) + a1 + leaf(1, w,
						true) + ")" + a2 + leaf(2, w, false) + ")" + a1
						+ leaf(3, w, true));
		}
		for (const char* nb : { "<<", ">>", "%", "&", "|", "^" })
			for (const auto& a : arith)
				r.push_back("((v1:bv[4]" + a + "v2:bv[4])" + nb
					+ "v3:bv[4])" + a + "((v4:bv[4]" + a + "{2}:bv[4])"
					+ nb + "v3:bv[4])");
		for (const auto& nb : nonblock)
			r.push_back("((v1:bv[4]'+v2:bv[4])" + nb + "v3:bv[4])+v4:bv[4]");
		return r;
	}

	TEST_CASE("the differential corpus keeps its value") {
		for (const std::string& s : differential_corpus())
			check_term(parse_term(s));
	}

	TEST_CASE("an opaque division stays unfolded") {
		for (const char* s : { "x:bv[8] / x:bv[8]",
			"x:bv[8] * y:bv[8] / y:bv[8]", "{0}:bv[8] / x:bv[8]" })
		{
			const tref t = parse_term(s), r = norm(t);
			INFO("input: ", std::string(s));
			INFO("gives: ", str(r));
			CHECK(tau::get(r).find_top(is<node_t>(tau::bf_div)) != nullptr);
			check_term(t);
		}
		for (const char* s : { "{1}:bv[64] / X:bv[64]",
			"{1}:bv[64] / X:bv[64] / {2}:bv[64]" })
		{
			const tref t = parse_term(s);
			INFO("input: ", std::string(s));
			INFO("gives: ", str(norm(t)));
			CHECK(same(norm(t), t));
		}
	}

	TEST_CASE("an atom keeps both operands") {
		const tref x = bvvar("x", 8), y = bvvar("y", 8), z = bvvar("z", 8),
			a = bvvar("a", 8), b = bvvar("b", 8), c = bvvar("c", 8),
			d = bvvar("d", 8), w = bvvar("w", 8);
		auto sum_of = [](tref p, tref q) {
			const auto [l, r] = ordered(p, q);
			return add(l, r);
		};
		CHECK(same(norm(parse_term("(x:bv[8] & y:bv[8]) + z:bv[8]")),
			sum_of(band(x, y), z)));
		CHECK(same(norm(parse_term(
			"((a:bv[8] + b:bv[8]) & c:bv[8]) + d:bv[8]")),
			sum_of(band(sum_of(a, b), c), d)));
		CHECK(same(norm(parse_term("(a:bv[8] + {1}:bv[8]) & {5}:bv[8]")),
			band(add(a, k(1, 8)), k(5, 8))));
		CHECK(same(norm(parse_term(
			"(bv[8]) (x:bv[4] + {9}:bv[4]) + {1}:bv[8]")),
			add(cast(sub(bvvar("x", 4), k(7, 4)), 8), k(1, 8))));
		CHECK(same(norm(parse_term("x:bv[8] - (y:bv[8] >> {1}:bv[8])")),
			sub(x, shr(y, k(1, 8)))));
		CHECK(same(norm(parse_term("x:bv[8] + (y:bv[8] & z:bv[8])")),
			sum_of(x, band(y, z))));
		CHECK(same(norm(parse_term(
			"x:bv[8] - ((y:bv[8] - z:bv[8]) >> {1}:bv[8])")),
			sub(x, shr(sub(y, z), k(1, 8)))));
		// monomials compare by their first atoms
		const auto [p, q] = ordered(y, z);
		const tref yz = mul(p, q);
		CHECK(same(norm(parse_term("y:bv[8] * z:bv[8] + w:bv[8]")),
			tau::subtree_less(w, p) ? add(w, yz) : add(yz, w)));
	}

	TEST_CASE("x / 0 is the top element") {
		for (bool hooks : { true, false }) {
			const tref r = norm(parse_term("x:bv[8] / {0}:bv[8]", hooks));
			INFO(str(r));
			CHECK(pack_modular_bits<node_t>(bvt(8), r)
				== std::optional<std::string>("11111111"));
		}
	}

	TEST_CASE("constants fold at bv[64]") {
		const tref x = bvvar("X", 64);
		for (bool hooks : { true, false }) {
			CHECK(same(norm(parse_term("{1}:bv[64] + {2}:bv[64]", hooks)),
				k(3, 64)));
			CHECK(same(norm(parse_term("{1}:bv[64] * {2}:bv[64]", hooks)),
				k(2, 64)));
			CHECK(same(norm(parse_term("{1}:bv[64] + X:bv[64]", hooks)),
				add(x, k(1, 64))));
			CHECK(same(norm(parse_term("{1}:bv[64] - X:bv[64]", hooks)),
				sub(k(1, 64), x)));
		}
	}

	TEST_CASE("terms parsed without hooks") {
		const tref x = bvvar("X", 8);
		CHECK(same(norm(parse_term("{1}:bv[8] + {2}:bv[8] + {3}:bv[8]",
			false)), k(6, 8)));
		CHECK(same(norm(parse_term(
			"{1}:bv[8] + X:bv[8] + {2}:bv[8] + {3}:bv[8]", false)),
			add(x, k(6, 8))));
		CHECK(same(norm(parse_term("{2}:bv[8] * X:bv[8] * {3}:bv[8]",
			false)), mul(k(6, 8), x)));
	}
}

#endif // TAU_PACK_HAS_BA_BV
