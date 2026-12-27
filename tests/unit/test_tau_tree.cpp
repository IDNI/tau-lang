// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include <set>
#include <algorithm>
#include <initializer_list>
#include <random>
#include <string>

// ── tree::build_shift(const std::string&, size_t) (TT-1) ────────────────────

TEST_SUITE("parse_whole_integer and parse_whole_double") {
	TEST_CASE("integers") {
		CHECK(parse_whole_integer<int>("0") == 0);
		CHECK(parse_whole_integer<int>("2147483647") == 2147483647);
		CHECK(parse_whole_integer<int>("-5") == -5);
		CHECK_FALSE(parse_whole_integer<int>("2147483648").has_value());
		CHECK_FALSE(parse_whole_integer<int>("").has_value());
		CHECK_FALSE(parse_whole_integer<int>("12x").has_value());
		CHECK_FALSE(parse_whole_integer<int>(" 1").has_value());
		CHECK_FALSE(parse_whole_integer<uint64_t>("18446744073709551616")
			.has_value());
		CHECK(parse_whole_integer<uint64_t>("18446744073709551615")
			== UINT64_MAX);
	}
	TEST_CASE("doubles") {
		CHECK(parse_whole_double("2.5") == 2.5);
		CHECK(parse_whole_double("3") == 3.0);
		CHECK_FALSE(parse_whole_double("").has_value());
		CHECK_FALSE(parse_whole_double("1..5").has_value());
		CHECK_FALSE(parse_whole_double("2.5x").has_value());
		CHECK_FALSE(parse_whole_double(std::string(400, '9')).has_value());
	}
}

TEST_SUITE("tree::get and operand types") {
	TEST_CASE("a term and its argument have the same type with either hook setting") {
		const size_t type = tau_type_id<node_t>();
		tref x = tau::build_variable("x", type);
		auto argument = [&](bool hooks) {
			use_hooks_guard<node_t> use(hooks);
			return tau::get(tau::ref_arg, tau::get(tau::bf, x));
		};
		tref a = argument(false);
		CHECK(tau::get(a).get_ba_type() == type);
		CHECK(tau::get(a)[0].get_ba_type() == type);
		CHECK(a == argument(true));
	}

	TEST_CASE("a raw call keeps the result type supplied by its caller") {
		const size_t type = tau_type_id<node_t>();
		tref ref = tau::get_typed(tau::bf_ref, tau::build_ref("f", {}), type);
		use_hooks_guard<node_t> off(false);
		tref raw = tau::get(tau::bf, ref);
		CHECK(tau::get(raw).get_ba_type() == 0);
		CHECK(tau::get(raw)[0].get_ba_type() == type);
		tref typed = tau::get_typed(tau::bf, ref, type);
		CHECK(tau::get(typed).get_ba_type() == type);
		use_hooks_guard<node_t> on(true);
		CHECK(tau::get(tau::bf, ref) == typed);
	}

	TEST_CASE("time does not become the type of a rebuilt stream read") {
		auto read = [](bool hooks) {
			use_hooks_guard<node_t> use(hooks);
			return tau::build_out_var_at_t_minus("o1", 1, 0);
		};
		tref o = read(true);
		CHECK(tau::get(o).get_ba_type() == 0);
		CHECK(tau::get(o)[0].get_ba_type() == 0);
		CHECK(o == read(false));
	}
}

TEST_SUITE("tree::build_shift") {

	TEST_CASE("string overload builds a shift over a fresh variable") {
		tref s = tau::build_shift(std::string("x"), 3);
		REQUIRE(s != nullptr);
		CHECK(tau::get(s).is(tau::shift));
		CHECK(tau::get(s)[1].get_num() == 3);
		CHECK(get_var_name<node_t>(tau::get(s)[0].get()) == "x");
	}
}

// ── tree::build_offsets(const std::string&/vector<string>&) (TT-10) ─────────

TEST_SUITE("tree::build_offsets") {

	TEST_CASE("string overload builds a single offset variable") {
		tref o = tau::build_offsets(std::string("n"));
		REQUIRE(o != nullptr);
		CHECK(tau::get(o).is(tau::offsets));
		CHECK(tau::get(o)[0].is(tau::offset));
		CHECK(tau::get(o)[0][0].is(tau::variable));
		CHECK(get_var_name<node_t>(tau::get(o)[0][0].get()) == "n");
	}

	TEST_CASE("vector overload builds an offset variable per name") {
		tref o = tau::build_offsets(strings{"n", "m"});
		REQUIRE(o != nullptr);
		CHECK(tau::get(o).is(tau::offsets));
		CHECK(get_var_name<node_t>(tau::get(o)[0][0].get()) == "n");
		CHECK(get_var_name<node_t>(tau::get(o)[1][0].get()) == "m");
	}
}

// (TT1-11: the node::extension round-trip suite was deleted with the API --
// the packing could not round-trip any nt >= 256 and had no callers.)

// ── get_var_name/get_var_name_sid null-node safety (TT-17) ──────────────────

TEST_SUITE("get_var_name null-node safety") {

	TEST_CASE("get_var_name returns empty string instead of crashing") {
		tref bogus = tau::get_num(5);
		CHECK(get_var_name<node_t>(bogus).empty());
	}

	TEST_CASE("get_var_name_sid returns 0 instead of crashing") {
		tref bogus = tau::get_num(5);
		CHECK(get_var_name_sid<node_t>(bogus) == 0);
	}
}

// ── canonize_quantifier_ids (TT-3) ───────────────────────────────────────────
//
// canonize_quantifier_ids renames bound variables to a canonical
// depth-based numeric name so that alpha-equivalent formulas become
// structurally identical. build_wff_ex/all(..., calculate_quant_id=true)
// and build_wff_ex_many/build_wff_all_many implement the exact same
// numbering scheme (see their doc comments), so they make a convenient,
// self-checking ground truth: build the same structure once with
// calculate_quant_id=false (an uncanonicalized "raw" input) and once with
// calculate_quant_id=true (the canonical "expected" output), and check
// that canonize_quantifier_ids maps the former to the latter.

namespace {

tref x_eq_0_bf(const char* name) {
	return build_bf_variable<node_t>(name, tau_type_id<node_t>());
}

tref x_eq_0(const char* name) {
	return tau::build_bf_eq_0(x_eq_0_bf(name));
}

} // namespace

TEST_SUITE("canonize_quantifier_ids") {

	TEST_CASE("nested quantifiers are renamed depth-first, innermost first") {
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref y = tau::build_variable(std::string("y"), tau_type_id<node_t>());
		tref body = tau::build_wff_and(x_eq_0("x"), x_eq_0("y"));

		// raw: ex x (ex y (x=0 && y=0)), bound vars left as-is
		tref raw = tau::build_wff_ex(x,
			tau::build_wff_ex(y, body, false), false);

		// expected: build_wff_ex_many computes ids the same way, with the
		// last bound var (y) innermost -- exactly the raw shape above
		tref expected = tau::build_wff_ex_many({ x, y }, body);

		CHECK(canonize_quantifier_ids<node_t>(raw) == expected);
	}

	TEST_CASE("sibling quantifiers (not nested) both get the innermost id") {
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref y = tau::build_variable(std::string("y"), tau_type_id<node_t>());

		tref raw = tau::build_wff_and(
			tau::build_wff_ex(x, x_eq_0("x"), false),
			tau::build_wff_ex(y, x_eq_0("y"), false));

		tref expected = tau::build_wff_and(
			tau::build_wff_ex(x, x_eq_0("x"), true),
			tau::build_wff_ex(y, x_eq_0("y"), true));

		CHECK(canonize_quantifier_ids<node_t>(raw) == expected);
	}

	TEST_CASE("shadowed quantifiers: reusing the same name renames by innermost active scope") {
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref body = x_eq_0("x");

		// raw: ex x (ex x (x=0)), same variable rebound in the inner scope
		tref raw = tau::build_wff_ex(x,
			tau::build_wff_ex(x, body, false), false);

		// expected: building the same nesting with calculate_quant_id=true
		// renames the inner x (and its occurrence in body) to "1" first;
		// the outer build_wff_ex then finds no remaining "x" to rename
		// (already renamed away by the inner call) so its own bound var
		// becomes an unused "2" -- exactly what shadowing should produce
		tref expected_inner = tau::build_wff_ex(x, body, true);
		tref expected = tau::build_wff_ex(x, expected_inner, true);

		CHECK(canonize_quantifier_ids<node_t>(raw) == expected);
	}

	// The id of a binder is 1 + the largest id of the binders nested in it:
	// siblings of different heights, under one parent, must leave the
	// parent the height of the tallest, whatever the order they come in.
	TEST_CASE("a binder's id follows its tallest nested binder, siblings in any order") {
		auto var = [](const char* n) {
			return tau::build_variable(std::string(n),
				tau_type_id<node_t>());
		};
		// ex a ( ex b (b=0)  &&  ex c ex d ex e (e=0)  &&  ex f (f=0) )
		auto build = [&](bool canon) {
			auto ex = [&](const char* n, tref f) {
				return tau::build_wff_ex(var(n), f, canon);
			};
			tref tall = ex("c", ex("d", ex("e", x_eq_0("e"))));
			tref s1 = ex("b", x_eq_0("b")), s2 = ex("f", x_eq_0("f"));
			return ex("a", tau::build_wff_and(s1,
				tau::build_wff_and(tall, s2)));
		};
		CHECK(canonize_quantifier_ids<node_t>(build(false))
			== build(true));
	}

	// A long chain of nested binders: the ids were found by a walk over
	// the whole stack of open binders at each one (quadratic in the depth).
	// The expected formula comes from build_wff_ex_many, which numbers the
	// same chain in one pass. The size keeps the traversal depth safe; the
	// timeout is generous.
	TEST_CASE("a deep chain of nested binders gets ids by depth" * doctest::timeout(120)) {
		const size_t depth = 2000;
		trefs vars;
		for (size_t i = 0; i < depth; ++i)
			vars.push_back(tau::build_variable(
				"v" + std::to_string(i), tau_type_id<node_t>()));
		tref body = tau::build_wff_and(x_eq_0("v0"),
			x_eq_0(("v" + std::to_string(depth - 1)).c_str()));
		tref raw = body;
		for (size_t i = depth; i-- > 0;)
			raw = tau::build_wff_ex(vars[i], raw, false);
		CHECK(canonize_quantifier_ids<node_t>(raw)
			== tau::build_wff_ex_many(vars, body));
	}

	TEST_CASE("functional quantifiers are numbered like formula binders") {
		// bf_fall/bf_fex share ONE id space and ONE depth count with
		// wff_all/wff_ex, so a chain of functional quantifiers is numbered
		// by depth exactly as a chain of formula binders is, and
		// build_bf_fex(..., calculate_quant_id=true) is the same
		// self-checking ground truth used above.
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref y = tau::build_variable(std::string("y"), tau_type_id<node_t>());
		tref body = tau::build_bf_or(x_eq_0_bf("x"), x_eq_0_bf("y"));
		tref raw = tau::build_bf_fex(x,
			tau::build_bf_fex(y, body, false), false);

		tref expected = tau::build_bf_fex(x,
			tau::build_bf_fex(y, body, true), true);

		CHECK(canonize_quantifier_ids<node_t>(raw) == expected);
	}

	// A part of a formula holds the numbered variables of the binders around
	// it free. The ids of its own binders keep clear of them.
	TEST_CASE("no binder takes the number of a free variable") {
		using names = std::vector<std::string>;
		auto var = [](const char* n) {
			return tau::build_variable(std::string(n),
				tau_type_id<node_t>());
		};
		auto ex = [&](const char* n, tref f) {
			return tau::build_wff_ex(var(n), f, false);
		};
		// the variable the outermost binder of f binds, then the free ones
		auto bound_and_free = [](tref f) {
			names r{ get_var_name<node_t>(tau::trim2(f)) };
			for (tref v : get_free_vars<node_t>(f))
				r.push_back(get_var_name<node_t>(v));
			return r;
		};
		auto both = [](const char* a, const char* b) {
			return tau::build_wff_and(x_eq_0(a), x_eq_0(b));
		};
		// ex a (a = 0 && 1 = 0): a may not become 1
		tref one = canonize_quantifier_ids<node_t>(ex("a", both("a", "1")));
		CHECK(bound_and_free(one) == names{ "2", "1" });
		CHECK(canonize_quantifier_ids<node_t>(one) == one);
		// two binders take two numbers in a row: 1 is not taken, 2 is
		CHECK(bound_and_free(canonize_quantifier_ids<node_t>(
				ex("a", ex("b", tau::build_wff_and(
					both("a", "b"), x_eq_0("2"))))))
			== names{ "4", "2" });
		// a number above every id is in no one's way
		CHECK(bound_and_free(canonize_quantifier_ids<node_t>(
				ex("a", both("a", "2"))))
			== names{ "1", "2" });
	}

	TEST_CASE("a functional quantifier lowers an enclosing binder's id") {
		// The depth count spans the two kinds, so the formula binder over
		// a functional one is 2, not the 1 a formula-only count gives.
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref y = tau::build_variable(std::string("y"), tau_type_id<node_t>());
		tref inner = tau::build_bf_eq_0(
			tau::build_bf_fex(y, x_eq_0_bf("y"), false));
		tref raw = tau::build_wff_ex(x, inner, false);

		tref one = tau::build_variable(std::string("1"), tau_type_id<node_t>());
		tref two = tau::build_variable(std::string("2"), tau_type_id<node_t>());
		tref expected = tau::build_wff_ex(two, tau::build_bf_eq_0(
			tau::build_bf_fex(one, x_eq_0_bf("1"), false)), false);

		CHECK(canonize_quantifier_ids<node_t>(raw) == expected);
	}

	TEST_CASE("a fresh formula binder id clears the functional subscripts below") {
		// build_wff_ex(..., true) mints find_biggest_var_id + 1. The
		// scan has to see the `fex 1` inside the term: minting 1 again
		// would put the new binder on the subscript's name.
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref one = tau::build_variable(std::string("1"), tau_type_id<node_t>());
		tref term = tau::build_bf_eq_0(
			tau::build_bf_fex(one, x_eq_0_bf("1"), false));
		tref got = tau::build_wff_ex(x,
			tau::build_wff_and(x_eq_0("x"), term), true);
		CHECK(get_var_name<node_t>(tau::trim2(got)) == "2");
	}

	TEST_CASE("substitute re-canonicalizes across the two kinds") {
		// The API re-runs the pass whenever the replacement holds a
		// functional quantifier — `tree::substitute` leaves the ids it
		// finds alone — and the pass handles one, so the
		// enclosing formula binder is renumbered over the shared depth
		// count instead of colliding with the subscript.
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref z = tau::build_variable(std::string("z"), tau_type_id<node_t>());
		tref fm = tau::build_wff_ex(x,
			tau::build_wff_and(x_eq_0("x"), x_eq_0("y")), true);
		tref with = tau::build_bf_fex(z, x_eq_0_bf("z"), false);
		tref got = canonize_quantifier_ids<node_t>(
			tau::get(fm).substitute(x_eq_0_bf("y"), with));

		tref one = tau::build_variable(std::string("1"), tau_type_id<node_t>());
		tref two = tau::build_variable(std::string("2"), tau_type_id<node_t>());
		tref expected = tau::build_wff_ex(two, tau::build_wff_and(x_eq_0("2"),
			tau::build_bf_eq_0(tau::build_bf_fex(one, x_eq_0_bf("1"), false))),
			false);
		CHECK(got == expected);
	}

	TEST_CASE("a formula part without binders is renamed whole") {
		// The binder-free part `(x=0 && y=0) || z=0` sits beside an inner
		// binder, so the walk renames it in one piece under `ex x`.
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref y = tau::build_variable(std::string("y"), tau_type_id<node_t>());
		tref part = tau::build_wff_or(
			tau::build_wff_and(x_eq_0("x"), x_eq_0("y")), x_eq_0("z"));
		tref inner = tau::build_wff_ex(y,
			tau::build_wff_and(x_eq_0("y"), x_eq_0("x")), false);
		tref raw = tau::build_wff_ex(x,
			tau::build_wff_and(part, inner), false);

		tref expected = tau::build_wff_ex(x, tau::build_wff_and(part,
			tau::build_wff_ex(y, tau::build_wff_and(x_eq_0("y"),
				x_eq_0("x")), true)), true);

		CHECK(canonize_quantifier_ids<node_t>(raw) == expected);
	}

	TEST_CASE("a shared binder-free formula under a binder is renamed once per node") {
		// Each level uses the previous one twice, so the tree doubles per
		// level while the shared nodes stay few.
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref body = tau::build_wff_or(x_eq_0("x"), x_eq_0("y"));
		for (size_t i = 0; i < 12; ++i)
			body = tau::build_wff_or(
				tau::build_wff_and(body, x_eq_0("x")),
				tau::build_wff_and(body, x_eq_0("y")));
		tref raw = tau::build_wff_ex(x, body, false);

		tref expected = tau::build_wff_ex(x, body, true);

		CHECK(canonize_quantifier_ids<node_t>(raw) == expected);
	}
}

// ── build_binder: fresh ids ──────────────────────────────────────────────────
//
// The four binder builders share build_binder. With calculate_quant_id the
// fresh id is one above every purely numeric variable name in the body,
// bound or free, and only the free occurrences of the bound variable are
// renamed -- the rename stops at an inner binder of the same variable.

TEST_SUITE("build_binder: fresh ids") {

	namespace {
	tref v(const char* name) {
		return tau::build_variable(std::string(name), tau_type_id<node_t>());
	}
	std::string bound_name(tref n) {
		return get_var_name<node_t>(tau::trim2(n));
	}
	}

	TEST_CASE("wff: an inner binder of the same name keeps it") {
		// ex x. (x = 0 & ex x. x = 0): the outer x becomes 1, the inner
		// binder and its occurrence stay x.
		tref inner = tau::build_wff_ex(v("x"), x_eq_0("x"), false);
		tref got = tau::build_wff_ex(v("x"),
			tau::build_wff_and(x_eq_0("x"), inner), true);
		tref expected = tau::build_wff_ex(v("1"),
			tau::build_wff_and(x_eq_0("1"), inner), false);
		CHECK(got == expected);
	}

	TEST_CASE("bf: an inner functional quantifier of the same name keeps it") {
		tref inner = tau::build_bf_fex(v("x"), x_eq_0_bf("x"), false);
		tref got = tau::build_bf_fex(v("x"),
			tau::build_bf_or(x_eq_0_bf("x"), inner), true);
		tref expected = tau::build_bf_fex(v("1"),
			tau::build_bf_or(x_eq_0_bf("1"), inner), false);
		CHECK(got == expected);
	}

	TEST_CASE("wff: the fresh id clears a free numeric variable") {
		// (ex 1. 1 = 0) & 2 = 0, with 2 free -- a fragment of some
		// `ex 2. ...`. The fresh id must skip past 2, not take it.
		tref body = tau::build_wff_and(
			tau::build_wff_ex(v("1"), x_eq_0("1"), false), x_eq_0("2"));
		CHECK(bound_name(tau::build_wff_all(v("y"), body, true)) == "3");
	}

	TEST_CASE("bf: the fresh id clears a free numeric variable") {
		tref body = tau::build_bf_or(
			tau::build_bf_fex(v("1"), x_eq_0_bf("1"), false), x_eq_0_bf("2"));
		CHECK(bound_name(tau::build_bf_fall(v("y"), body, true)) == "3");
	}

	TEST_CASE("wff: a free numeric variable below a numeric binder is seen") {
		// ex 1. (1 = 0 & 2 = 0), 2 free: the scan must not stop at the
		// numeric binder on the way to it.
		tref body = tau::build_wff_ex(v("1"),
			tau::build_wff_and(x_eq_0("1"), x_eq_0("2")), false);
		CHECK(bound_name(tau::build_wff_ex(v("y"), body, true)) == "3");
	}

	TEST_CASE("bf: a free numeric variable below a numeric binder is seen") {
		tref body = tau::build_bf_fex(v("1"),
			tau::build_bf_or(x_eq_0_bf("1"), x_eq_0_bf("2")), false);
		CHECK(bound_name(tau::build_bf_fex(v("y"), body, true)) == "3");
	}

	TEST_CASE("the block form renames only the free occurrences too") {
		tref inner = tau::build_wff_ex(v("x"), x_eq_0("x"), false);
		tref got = tau::build_wff_all_many({ v("x") },
			tau::build_wff_and(x_eq_0("x"), inner));
		tref expected = tau::build_wff_all(v("1"),
			tau::build_wff_and(x_eq_0("1"), inner), false);
		CHECK(got == expected);
	}

	TEST_CASE("the block form numbers the last variable innermost, above the body") {
		// body binds 1 and has 2 free: x, y become 4, 3 -- y innermost.
		tref body = tau::build_wff_and(
			tau::build_wff_ex(v("1"), x_eq_0("1"), false), x_eq_0("2"));
		tref got = tau::build_wff_ex_many({ v("x"), v("y") },
			tau::build_wff_and(body, tau::build_wff_and(x_eq_0("x"), x_eq_0("y"))));
		CHECK(bound_name(got) == "4");
		CHECK(bound_name(tau::get(got)[0].second()) == "3");
	}

	// A Boole-decomposed term is a DAG whose shared cofactors
	// are exponentially larger as a tree. p_k = x_k p_{k-1} | x_k' p_{k-1}'
	// has 2^k paths down to x0; renaming the bound x0 must visit each shared
	// subterm once instead of once per path (2^32 here, i.e. never).
	TEST_CASE("a bound variable at the bottom of a shared-cofactor DAG is renamed once per subterm") {
		auto parity = [](const std::string& bottom) {
			tref p = x_eq_0_bf(bottom.c_str());
			for (size_t k = 1; k <= 32; ++k) {
				tref v = x_eq_0_bf(("x" + std::to_string(k)).c_str());
				p = tau::build_bf_or(tau::build_bf_and(v, p),
					tau::build_bf_and(tau::build_bf_neg(v),
						tau::build_bf_neg(p)));
			}
			return p;
		};
		tref x0 = tau::build_variable(std::string("x0"), tau_type_id<node_t>());
		tref one = tau::build_variable(std::string("1"), tau_type_id<node_t>());
		tref raw = tau::build_wff_ex(x0,
			tau::build_bf_eq_0(parity("x0")), false);
		tref expected = tau::build_wff_ex(one,
			tau::build_bf_eq_0(parity("1")), false);
		CHECK(canonize_quantifier_ids<node_t>(raw) == expected);
		// Without a binder there is nothing to rename.
		tref free = tau::build_bf_eq_0(parity("x0"));
		CHECK(canonize_quantifier_ids<node_t>(free) == free);
	}
}

// ── log_value (LOG_FM / LOG_VAL) ─────────────────────────────────────────────

TEST_SUITE("log_value") {

	TEST_CASE("prints formulas, collections, substitutions, optionals and bools") {
		tref t = tau::_T(), f = tau::_F();
		CHECK(log_value<node_t>(t) == "T");
		CHECK(log_value<node_t>(static_cast<tref>(nullptr)) == "null");
		CHECK(log_value<node_t>(tau::geth(t)) == "T");
		CHECK(log_value<node_t>(trefs{ t, f }) == "{T, F}");
		CHECK(log_value<node_t>(std::map<tref, tref>{ { t, f } })
			== "{T := F}");
		CHECK(log_value<node_t>(std::pair<tref, tref>{ t, f }) == "(T, F)");
		CHECK(log_value<node_t>(std::optional<tref>{}) == "none");
		CHECK(log_value<node_t>(std::optional<tref>{ f }) == "F");
		CHECK(log_value<node_t>(true) == "true");
		CHECK(log_value<node_t>(size_t{ 3 }) == "3");
	}

	TEST_CASE("a formula past log-max-nodes prints as its size") {
		// 32 levels of shared cofactors unfold to about 2^32 nodes.
		tref p = x_eq_0_bf("x0");
		for (size_t k = 1; k <= 32; ++k) {
			tref v = x_eq_0_bf(("x" + std::to_string(k)).c_str());
			p = tau::build_bf_or(tau::build_bf_and(v, p),
				tau::build_bf_and(tau::build_bf_neg(v),
					tau::build_bf_neg(p)));
		}
		const size_t saved = log_max_nodes;
		log_max_nodes = 1000;
		CHECK(log_value<node_t>(p) == "<formula of more than 1000 nodes>");
		tref small = x_eq_0_bf("x0");
		CHECK(log_value<node_t>(small) == tau::get(small).to_str());
		log_max_nodes = saved;
	}
}

// ── build_wff_all_many / build_rr_ref (TT-4) ────────────────────────────────

TEST_SUITE("tree::build_wff_all_many") {

	TEST_CASE("nests with the last bound var innermost, mirroring build_wff_ex_many") {
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref y = tau::build_variable(std::string("y"), tau_type_id<node_t>());
		tref body = tau::build_wff_and(x_eq_0("x"), x_eq_0("y"));

		tref all_many = tau::build_wff_all_many({ x, y }, body);
		REQUIRE(all_many != nullptr);

		tref expected = tau::build_wff_all(x,
			tau::build_wff_all(y, body, false), false);
		expected = canonize_quantifier_ids<node_t>(expected);

		CHECK(all_many == expected);
	}
}

TEST_SUITE("build_rr_ref") {

	TEST_CASE("tref sym, offsets, args") {
		tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		tref sym = tau::build_sym("f");
		tref r = tau::build_rr_ref(sym, trefs{}, trefs{ x });
		REQUIRE(r != nullptr);
		CHECK(tau::get(r).is(tau::ref));
		CHECK(tau::get(r).children_size() == 2); // no offsets: sym, ref_args
		CHECK(tau::get(r).to_str() == "f(x)");
	}

	TEST_CASE("string sym_name, offsets, args matches the tref-sym overload") {
		tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		tref sym = tau::build_sym("f");
		tref by_tref = tau::build_rr_ref(sym, trefs{}, trefs{ x });
		tref by_name = tau::build_rr_ref(std::string("f"), trefs{}, trefs{ x });
		CHECK(by_tref == by_name);
	}

	TEST_CASE("string sym_name, string offset, args builds a named offset var") {
		tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		tref r = tau::build_rr_ref(std::string("f"), std::string("n"), trefs{ x });
		REQUIRE(r != nullptr);
		CHECK(tau::get(r).is(tau::ref));
		CHECK(tau::get(r).children_size() == 3); // sym, offsets, ref_args
	}

	TEST_CASE("string offset is a plain variable, as the offset grammar has it") {
		tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		tref n = tau::build_variable(std::string("n"), untyped_type_id<node_t>());
		CHECK(tau::build_rr_ref(std::string("f"), std::string("n"), trefs{ x })
			== tau::build_rr_ref(std::string("f"), trefs{ n }, trefs{ x }));
	}

	TEST_CASE("string sym_name, size_t offset, args builds an integer offset") {
		tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		tref r = tau::build_rr_ref(std::string("f"), size_t{ 2 }, trefs{ x });
		REQUIRE(r != nullptr);
		CHECK(tau::get(r).is(tau::ref));
		CHECK(tau::get(r).children_size() == 3);
	}

	TEST_CASE("tref sym, tref offset, shift, args") {
		tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		tref sym = tau::build_sym("f");
		tref off = tau::build_variable(std::string("n"), tau_type_id<node_t>());
		tref r = tau::build_rr_ref(sym, off, size_t{ 3 }, trefs{ x });
		REQUIRE(r != nullptr);
		CHECK(tau::get(r).is(tau::ref));
		CHECK(tau::get(r).children_size() == 3);
	}

	TEST_CASE("string sym_name, tref offset, shift, args matches the tref-sym overload") {
		tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		tref sym = tau::build_sym("f");
		tref off = tau::build_variable(std::string("n"), tau_type_id<node_t>());
		tref by_tref = tau::build_rr_ref(sym, off, size_t{ 3 }, trefs{ x });
		tref by_name = tau::build_rr_ref(std::string("f"), off, size_t{ 3 }, trefs{ x });
		CHECK(by_tref == by_name);
	}

	TEST_CASE("string sym_name, string offset, shift, args") {
		tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		tref r = tau::build_rr_ref(std::string("f"), std::string("n"), size_t{ 3 }, trefs{ x });
		REQUIRE(r != nullptr);
		CHECK(tau::get(r).is(tau::ref));
		CHECK(tau::get(r).children_size() == 3);
	}
}

// ── expression_paths::apply / apply_only_if (TT-12) ─────────────────────────
//
// apply(transform, callback) uses a *pre-check* protocol: callback(res) is
// evaluated on the result accumulated so far, BEFORE each path is
// processed (the very first call sees res == nullptr). apply_only_if uses
// a *post-check-with-undo* protocol: it transforms a path first, checks
// the callback on that candidate, and if rejected, undoes the transform
// (restoring the untouched expression) before moving to the next path; on
// acceptance it stops immediately, applying only that single path's change.

TEST_SUITE("expression_paths::apply and apply_only_if") {

	// exactly one wff_or -> exactly two paths
	const char* sample = "(a=0||b=0)&&x=0.";

	TEST_CASE("apply: callback is checked before each path is processed") {
		tref fm = get_nso_rr(sample).value().main->get();
		trefs seen;
		auto record_and_continue = [&](tref res) {
			seen.push_back(res);
			return true;
		};
		auto identity = [](tref path) { return path; };
		expression_paths<node_t>(fm).apply(identity, record_and_continue);
		// num_paths (2) + 1: called once more before the loop finally
		// exits, and the very first call happens before any path is seen
		REQUIRE(seen.size() == 3);
		CHECK(seen.front() == nullptr);
	}

	TEST_CASE("apply: returning false immediately stops before touching any path") {
		tref fm = get_nso_rr(sample).value().main->get();
		size_t calls = 0;
		auto reject_immediately = [&](tref) { ++calls; return false; };
		auto to_T = [](tref) { return tau::_T(); };
		tref result = expression_paths<node_t>(fm).apply(to_T, reject_immediately);
		CHECK(calls == 1);
		CHECK(result == nullptr);
	}

	TEST_CASE("apply_only_if: rejecting every candidate undoes every transform") {
		tref fm = get_nso_rr(sample).value().main->get();
		trefs seen;
		auto reject_all = [&](tref res) {
			seen.push_back(res);
			return false;
		};
		auto to_T = [](tref) { return tau::_T(); };
		tref result = expression_paths<node_t>(fm).apply_only_if(to_T, reject_all);
		// the callback is only ever shown an already-transformed candidate
		for (tref s : seen) CHECK(s != nullptr);
		CHECK(seen.size() == 2); // both paths were tried and rejected
		// every transform was undone -> the original expression is restored
		CHECK(result == fm);
	}

	TEST_CASE("apply_only_if: accepting the first candidate stops immediately") {
		tref fm = get_nso_rr(sample).value().main->get();
		size_t calls = 0;
		auto accept_first = [&](tref) { ++calls; return true; };
		auto to_T = [](tref) { return tau::_T(); };
		tref result = expression_paths<node_t>(fm).apply_only_if(to_T, accept_first);
		CHECK(calls == 1); // never tries the second path
		REQUIRE(result != nullptr);
		CHECK(result != fm);
	}
}

// ── TT-21: assorted untested extractors / tau_spec / tau_bdd helpers ────────

TEST_SUITE("io helper extractors") {

	TEST_CASE("get_io_time_point/get_max_initial read an absolute time point") {
		tref v = build_in_var_at_n<node_t>("i", 5, tau_type_id<node_t>());
		tref tv = tau::trim(v);
		CHECK(get_io_time_point<node_t>(tv) == 5);
		CHECK(get_max_initial<node_t>(trefs{ tv }) == 5);
	}

	TEST_CASE("get_max_initial returns -1 when no io var is an initial one") {
		tref v = build_in_var<node_t>(build_var_name<node_t>("i"),
			tau::get(tau::offset, tau::build_shift(std::string("t"), 2)), tau_type_id<node_t>());
		tref tv = tau::trim(v);
		CHECK(get_max_initial<node_t>(trefs{ tv }) == -1);
	}

	TEST_CASE("get_io_shift reads a relative (shift) time point") {
		tref v = build_in_var<node_t>(build_var_name<node_t>("i"),
			tau::get(tau::offset, tau::build_shift(std::string("t"), 3)), tau_type_id<node_t>());
		tref tv = tau::trim(v);
		CHECK(get_io_shift<node_t>(tv) == 3);
	}

	TEST_CASE("get_max_shift takes the largest shift across io vars") {
		tref v1 = build_in_var<node_t>(build_var_name<node_t>("i"),
			tau::get(tau::offset, tau::build_shift(std::string("t"), 2)), tau_type_id<node_t>());
		tref v2 = build_in_var<node_t>(build_var_name<node_t>("j"),
			tau::get(tau::offset, tau::build_shift(std::string("t"), 5)), tau_type_id<node_t>());
		trefs vars{ tau::trim(v1), tau::trim(v2) };
		CHECK(get_max_shift<node_t>(vars) == 5);
	}

	TEST_CASE("get_max_shift with ignore_temps skips underscore-prefixed vars") {
		tref v1 = build_in_var<node_t>(build_var_name<node_t>("i"),
			tau::get(tau::offset, tau::build_shift(std::string("t"), 2)), tau_type_id<node_t>());
		tref v2 = build_in_var<node_t>(build_var_name<node_t>("_tmp"),
			tau::get(tau::offset, tau::build_shift(std::string("t"), 10)), tau_type_id<node_t>());
		trefs vars{ tau::trim(v1), tau::trim(v2) };
		CHECK(get_max_shift<node_t>(vars, false) == 10);
		CHECK(get_max_shift<node_t>(vars, true) == 2);
	}
}

// The always clauses share one start, so shift_forward_references delays
// them together, and with them a conjunct with a statement that joins them
// from under `||`, `!` or `->` (README "Lookback initialization").
TEST_SUITE("shift_forward_references") {

	// The main formula of `src` with its forward references shifted (the
	// parse shifts them already; a second shift changes nothing), with no
	// construction hook folding a written literal.
	static tref shifted(const char* src) {
		use_hooks_guard<node_t> hooks_off(false);
		auto r = shift_forward_references<node_t>(spec_or_fail(src));
		REQUIRE( r.has_value() );
		return r.value();
	}

	// The deepest lookback `fm` reads the stream `name` with: 0 for `[t]`
	// alone, -1 when a forward reference to it is left.
	static int_t lookback(tref fm, const char* name) {
		int_t k = 0;
		for (tref v : tau::get(fm).select_top(
			is_child<node_t, tau::io_var>))
		{
			if (get_var_name<node_t>(v) != name
				|| is_io_initial<node_t>(v)) continue;
			if (tau::get(v).find_top(is<node_t, tau::fwd_shift>))
				return -1;
			k = std::max(k, get_io_var_shift<node_t>(v));
		}
		return k;
	}

	// Whether every term node `bf` of `fm` has its type, as a debug parse
	// checks.
	static bool terms_typed(tref fm) {
		for (tref n : tau::get(fm).select_all(is<node_t, tau::bf>))
			if (tau::get(n).get_ba_type() == 0) return false;
		return true;
	}

	TEST_CASE("shift_forward_references: an always statement under || moves with the always clauses") {
		// one step later, all of them, each with its start as a time
		// constraint: o1 is read at t-1, o2 and o3 at t
		tref fm = shifted("(G(o1[t] = 0)) && "
			"((G(o2[t+1] = 1)) || (G(o3[t+1] = 1))).");
		CHECK( terms_typed(fm) );
		CHECK( lookback(fm, "o1") == 1 );
		CHECK( lookback(fm, "o2") == 0 );
		CHECK( lookback(fm, "o3") == 0 );
		CHECK( tau::get(fm).find_top(
			is<node_t, tau::constraint>) != nullptr );
		// the forward reference in an always clause
		fm = shifted("(G(o1[t+1] = 0)) && "
			"((G(o2[t] = 1)) || (G(o3[t] = 1))).");
		CHECK( lookback(fm, "o1") == 0 );
		CHECK( lookback(fm, "o2") == 1 );
		CHECK( lookback(fm, "o3") == 1 );
		// by the furthest forward reference among them all
		fm = shifted("(G(o1[t] = 0)) && ((G(o2[t+2] = 1)) || "
			"((G(o3[t+1] = 1)) && ((G(o4[t] = 1)) || (G(o5[t-1] = 1))))).");
		CHECK( lookback(fm, "o1") == 2 );
		CHECK( lookback(fm, "o2") == 0 );
		CHECK( lookback(fm, "o3") == 1 );
		CHECK( lookback(fm, "o4") == 2 );
		CHECK( lookback(fm, "o5") == 3 );
	}

	TEST_CASE("shift_forward_references: a statement read under a negation") {
		// !F is an always statement
		tref fm = shifted("(G(o1[t] = 0)) && !(F(o2[t+1] = 0)).");
		CHECK( lookback(fm, "o1") == 1 );
		CHECK( lookback(fm, "o2") == 0 );
		// so is the F on the left of ->, as the G on its right
		fm = shifted("(G(o1[t] = 0)) && "
			"((F(o2[t+1] = 0)) -> (G(o3[t] = 1))).");
		CHECK( lookback(fm, "o1") == 1 );
		CHECK( lookback(fm, "o3") == 1 );
		fm = shifted("(G(o1[t] = 0)) && "
			"((G(o3[t] = 1)) <- (F(o2[t+1] = 0))).");
		CHECK( lookback(fm, "o1") == 1 );
		CHECK( lookback(fm, "o3") == 1 );
		// <-> reads both sides both ways
		fm = shifted("(G(o1[t] = 0)) && "
			"((F(o2[t+1] = 1)) <-> (F(o3[t] = 1))).");
		CHECK( lookback(fm, "o1") == 1 );
		CHECK( lookback(fm, "o3") == 1 );
	}

	TEST_CASE("shift_forward_references: a sometimes statement is delayed alone") {
		tref fm = shifted("(G(o1[t] = 0)) && "
			"((F(o2[t+1] = 1)) || (F(o3[t+1] = 1))).");
		CHECK( lookback(fm, "o1") == 0 );
		CHECK( lookback(fm, "o2") == 0 );
		CHECK( lookback(fm, "o3") == 0 );
		// !G is a sometimes statement, as the G on the left of ->
		fm = shifted("(G(o1[t] = 0)) && !(G(o2[t+1] = 0)).");
		CHECK( lookback(fm, "o1") == 0 );
		CHECK( lookback(fm, "o2") == 0 );
		fm = shifted("(G(o1[t] = 0)) && "
			"((G(o2[t+1] = 0)) -> (F(o3[t] = 1))).");
		CHECK( lookback(fm, "o1") == 0 );
		CHECK( lookback(fm, "o3") == 1 );
		// and beside always clauses that move, it stays
		fm = shifted("(G(o1[t] = 0)) && (G(o2[t+1] = 1)) && "
			"(F(o3[t] = 1)).");
		CHECK( lookback(fm, "o1") == 1 );
		CHECK( lookback(fm, "o2") == 0 );
		CHECK( lookback(fm, "o3") == 0 );
	}

	TEST_CASE("shift_forward_references: a since that reads only ahead is asked at step 0") {
		// delayed by one step, it is `([t != 1] || ...) W F`, a clause of its
		// own beside the always statements, with no time outside a temporal
		// operator
		for (const char* text : { "O (o1[t+1] = 1).",
			"H (o1[t+1] = 1).", "!(O (o1[t+1] = 1)).",
			"(o2[t+1] = 1) S (o1[t+1] = 1).",
			"(O (o1[t+1] = 1)) && (G (o2[t] = 1)).",
			"(O (o1[t+1] = 1)) || (G (o2[t] = 1)).",
			"H (G (o1[t+1] = 1))." })
		{
			CAPTURE( text );
			tref fm = shifted(text);
			CHECK( terms_typed(fm) );
			CHECK( lookback(fm, "o1") == 0 );
			CHECK( tau::get(fm).find_top(
				is_child<node_t, tau::wff_weak_until>) != nullptr );
			CHECK( !tau::get(fm).find_top_until(
				is_child<node_t, tau::io_var>,
				is_temporal_quantifier<node_t>) );
		}
	}

	TEST_CASE("shift_forward_references: a since outside every statement moves no other statement") {
		tref fm = shifted("(G (o1[t] = 0)) && "
			"((o2[t+1] = 1) S (o3[t] = 1)).");
		CHECK( lookback(fm, "o1") == 0 );
		CHECK( lookback(fm, "o2") == 0 );
		CHECK( lookback(fm, "o3") == 1 );
		// nor does another one, which reads ahead by more steps
		fm = shifted("((o2[t+1] = 1) T (o3[t] = 1)) && "
			"((o5[t+2] = 1) T (o4[t] = 1)).");
		CHECK( lookback(fm, "o3") == 1 );
		CHECK( lookback(fm, "o4") == 2 );
		// the always statement of each would share one start
		CHECK( tau::get(fm).find_top(
			is_child<node_t, tau::wff_always>) == nullptr );
		// under a connective, and one that reads nothing ahead
		for (const char* text : {
			"(G (o1[t] = 0)) && ((o2[t+1] = 1) T (o3[t] = 1)).",
			"(G (o1[t] = 0)) && ((O (o3[t] = 1 && o2[t+1] = 1)) || "
				"(F (o4[t] = 1))).",
			"(G (o1[t] = 0)) && !((o2[t+1] = 1) S (o3[t] = 1))." })
		{
			CAPTURE( text );
			fm = shifted(text);
			CHECK( terms_typed(fm) );
			CHECK( lookback(fm, "o1") == 0 );
			CHECK( lookback(fm, "o2") == 0 );
			CHECK( lookback(fm, "o3") == 1 );
		}
		// `F a` under a negation is an always statement, `G !a`: it is delayed
		// with the since beside it, and the always statements share one start,
		// so the other one is delayed by as much
		fm = shifted("(G (o1[t] = 0)) && ((F (o4[t] = 1)) -> "
			"(O (o3[t] = 1 && o2[t+1] = 1))).");
		CHECK( terms_typed(fm) );
		CHECK( lookback(fm, "o1") == 1 );
		CHECK( lookback(fm, "o4") == 1 );
		CHECK( lookback(fm, "o2") == 0 );
		CHECK( lookback(fm, "o3") == 1 );
		fm = shifted("(G (o1[t+1] = 0)) && (O (o3[t] = 1)).");
		CHECK( lookback(fm, "o3") == 0 );
	}

	TEST_CASE("shift_forward_references: a delayed read keeps the type written on it") {
		use_hooks_guard<node_t> hooks_off(false);
		// as the body of a constant is read before the types are inferred
		tau::get_options opts{ .parse = { .start = tau::spec },
			.infer_ba_types = false, .reget_with_hooks = false };
		// (of two types: equal ones are one node)
		auto r = tau::get("G (o1[t+1]:sbf = 0 && o2[t]:tau = 0).", opts);
		REQUIRE( r.has_value() );
		auto count = [&](auto what) {
			return tau::get(r.value()).select_all(what).size(); };
		CHECK( count(is_child<node_t, tau::io_var>) > 0 );
		CHECK( count(is<node_t, tau::typed>)
			== count(is_child<node_t, tau::io_var>) );
	}
}

TEST_SUITE("semantic-error predicates") {

	TEST_CASE("has_negative_offset flags a negative ref offset, accepts a positive one") {
		tref sym = tau::build_sym("f");
		trefs args = trefs{ x_eq_0_bf("x") };
		tref bad = tau::build_rr_ref(sym, trefs{ tau::get_integer(-1) }, args);
		tref good = tau::build_rr_ref(sym, trefs{ tau::get_integer(1) }, args);
		auto bad_res = has_negative_offset<node_t>(bad);
		CHECK(bad_res.has_value());
		CHECK(bad_res.value());
		auto good_res = has_negative_offset<node_t>(good);
		CHECK(good_res.has_value());
		CHECK(!good_res.value());
	}

	TEST_CASE("invalid_nesting_of_temp_quants never flags nesting: full LTL allows it") {
		// Full LTL supports free nesting of temporal quantifiers (G(F p),
		// F(G p), etc.); the historical safety-fragment restriction that
		// rejected such nesting no longer applies (see
		// invalid_nesting_of_temp_quants's doc comment).
		tref inner = tau::build_wff_sometimes(x_eq_0("x"));
		tref nested = tau::build_wff_always(inner);
		CHECK(!invalid_nesting_of_temp_quants<node_t>(nested));
		CHECK(!invalid_nesting_of_temp_quants<node_t>(tau::build_wff_always(x_eq_0("x"))));
	}

	TEST_CASE("missing_temp_quants flags a part of the formula outside any temporal quantifier") {
		// a stream read at the step t, which nothing gives
		const tref o1 = build_out_var_at_t<node_t>(
			tau::build_var_name("o1"), tau_type_id<node_t>());
		CHECK(missing_temp_quants<node_t>(tau::build_wff_and(
			tau::build_wff_always(x_eq_0("x")),
			tau::build_bf_eq_0(o1))).value());
		// a part that reads no stream says the same at every step
		CHECK(!missing_temp_quants<node_t>(tau::build_wff_and(
			tau::build_wff_always(x_eq_0("x")), x_eq_0("y"))).value());
		CHECK(!missing_temp_quants<node_t>(
			tau::build_wff_always(x_eq_0("x"))).value());
	}

	TEST_CASE("invalid_nesting_of_quants on a non-temporal quantifier wrapping a temporal one") {
		// invalid_nesting_of_quants looks up get_free_vars on the temporal
		// quantifier node found by is_temporal_quantifier (the bare
		// wff_always/wff_sometimes node, not wrapped in an outer `wff`);
		// get_free_vars only recognizes nodes typed exactly `wff`/`bf`
		// (tau_tree_extractors.tmpl.h) and returns an empty set otherwise,
		// so the capture check can never see a free variable here and this
		// predicate is observed to always return false for this shape.
		// Pinning down the current (surprising) behavior rather than the
		// documented intent.
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref bad = tau::build_wff_ex(x, tau::build_wff_always(x_eq_0("x")), false);
		tref good = tau::build_wff_always(
			tau::build_wff_ex(x, x_eq_0("x"), false));
		CHECK(!invalid_nesting_of_quants<node_t>(bad).value());
		CHECK(!invalid_nesting_of_quants<node_t>(good).value());
	}

	TEST_CASE("has_semantic_error aggregates the individual predicates") {
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		const tref o1 = build_out_var_at_t<node_t>(
			tau::build_var_name("o1"), tau_type_id<node_t>());
		// a stream read at the step t, which nothing gives
		tref bad = tau::build_wff_and(tau::build_wff_always(x_eq_0("x")),
			tau::build_bf_eq_0(o1));
		auto bad_r = has_semantic_error<node_t>(bad);
		REQUIRE(bad_r.has_value());
		CHECK(*bad_r);
		// x has one value for all steps, and with 0 the formula holds: `sat`
		// says T
		tref one_value = tau::build_wff_ex(x, tau::build_wff_always(
			tau::build_wff_or(x_eq_0("x"), tau::build_bf_eq_0(o1))), false);
		auto one_value_r = has_semantic_error<node_t>(one_value);
		REQUIRE(one_value_r.has_value());
		CHECK(!*one_value_r);
		// here the operator names it: the formula says T
		tref named = tau::build_wff_ex(x,
			tau::build_wff_always(x_eq_0("x")), false);
		auto named_r = has_semantic_error<node_t>(named);
		REQUIRE(named_r.has_value());
		CHECK(!*named_r);
		auto good_r = has_semantic_error<node_t>(
			get_nso_rr("x=0.").value().main->get());
		REQUIRE(good_r.has_value());
		CHECK(!*good_r);
	}
}

// ── expression_paths: multi-level paths, terms, iterator equality ───────────
//
// Coverage-driven additions (2026-08-01). tau_tree_extractors.tmpl.h measured
// 85.3% line coverage, and its single largest cold region is inside
// expression_paths<node>::iterator::apply(). The TT-12 suite above uses
// "(a=0||b=0)&&x=0." -- exactly ONE wff_or -- so `decisions` never holds more
// than one element and three groups of lines never ran:
//
//   * the "go left" / "go right" arms that exclude the not-taken branch when
//     the current disjunction is NOT the last decision (needs >= 2 wff_or on
//     one path),
//   * the `term` arm, which looks for bf_or/bf_xor rather than wff_or (needs
//     expression_paths over a Boolean function rather than a formula),
//   * iterator::operator==' s two asymmetric branches, which compare decision
//     vectors of differing length.

TEST_SUITE("expression_paths: multi-level and term paths") {

	// Collect paths with a range-for. This is the only safe way: see the
	// ITERATOR CONTRACT note at the end of this suite -- building a container
	// from begin()/end() corrupts the heap.
	auto collect = [](tref e) {
		trefs out;
		for (tref p : expression_paths<node_t>(e)) out.push_back(p);
		return out;
	};

	// Two independent disjunctions -> 2 * 2 = 4 paths, and decisions grows to
	// size 2, so the non-final-decision arms of the remove lambda run.
	TEST_CASE("two disjunctions enumerate four paths") {
		tref fm = get_nso_rr("(a=0||b=0)&&(c=0||d=0)&&x=0.")
			.value().main->get();
		trefs paths = collect(fm);
		CHECK(paths.size() == 4);
		// every enumerated path is a distinct formula
		for (size_t i = 0; i < paths.size(); ++i)
			for (size_t j = i + 1; j < paths.size(); ++j)
				CHECK(paths[i] != paths[j]);
	}

	TEST_CASE("three disjunctions enumerate eight paths") {
		tref fm = get_nso_rr("(a=0||b=0)&&(c=0||d=0)&&(e=0||f=0).")
			.value().main->get();
		trefs paths = collect(fm);
		CHECK(paths.size() == 8);
	}

	// apply() over a multi-level expression exercises the excluded-subtree
	// bookkeeping that a single-disjunction expression never reaches.
	TEST_CASE("apply over two disjunctions visits every path") {
		tref fm = get_nso_rr("(a=0||b=0)&&(c=0||d=0)&&x=0.")
			.value().main->get();
		trefs seen;
		auto record = [&](tref res) { seen.push_back(res); return true; };
		auto identity = [](tref path) { return path; };
		expression_paths<node_t>(fm).apply(identity, record);
		// pre-check protocol: one call per path plus a final one
		CHECK(seen.size() == 5);
		CHECK(seen.front() == nullptr);
	}

	TEST_CASE("apply_only_if over two disjunctions undoes all on rejection") {
		tref fm = get_nso_rr("(a=0||b=0)&&(c=0||d=0)&&x=0.")
			.value().main->get();
		auto reject_all = [](tref) { return false; };
		auto to_T = [](tref) { return tau::_T(); };
		tref result = expression_paths<node_t>(fm)
			.apply_only_if(to_T, reject_all);
		CHECK(result == fm);   // fully restored
	}

	// The `term` arm: over a Boolean function, the split points are bf_or and
	// bf_xor rather than wff_or, and exhaustion yields _0 rather than _F.
	TEST_CASE("paths over a term split on bf_or") {
		static tau::get_options bf_opts{ .parse = { .start = tau::bf } };
		tref term = tau::get("a|b", bf_opts).value_or(nullptr);
		REQUIRE(term != nullptr);
		trefs paths = collect(term);
		CHECK(paths.size() == 2);
	}

	TEST_CASE("paths over a term split on bf_xor") {
		static tau::get_options bf_opts{ .parse = { .start = tau::bf } };
		tref term = tau::get("a^b", bf_opts).value_or(nullptr);
		REQUIRE(term != nullptr);
		trefs paths = collect(term);
		REQUIRE(paths.size() == 2);
		CHECK(matches_bf_mod_and_or(paths[0], "a&b'"));
		CHECK(matches_bf_mod_and_or(paths[1], "a'&b"));
	}

	TEST_CASE("an xor off the removed path survives an accepted apply_only_if") {
		tref term = parse_bf_or_fail("(a^b)|c");
		auto drop_c = [](tref path) {
			return matches_bf_mod_and_or(path, "c") ? tau::_0(0) : path;
		};
		auto accept = [](tref) { return true; };
		tref result = expression_paths<node_t>(term)
			.apply_only_if(drop_c, accept);
		REQUIRE(result != nullptr);
		CHECK(matches_bf_mod_and_or(result, "a^b"));
	}

	TEST_CASE("a negated disjunction is one path") {
		trefs paths = collect(parse_bf_or_fail("(a|b)'"));
		REQUIRE(paths.size() == 1);
		CHECK(matches_bf_mod_and_or(paths[0], "a'&b'"));
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("a disjunction under arithmetic is one path") {
		tref term = parse_bf_or_fail("(x:bv[8]|y:bv[8])+z:bv[8]");
		trefs paths = collect(term);
		REQUIRE(paths.size() == 1);
		CHECK(paths[0] == term);
	}
#endif

	TEST_CASE("a formula whose atoms hold an xor keeps its atoms") {
		tref fm = parse_wff_or_fail("(a^b)&d=0||c=0");
		trefs paths = collect(fm);
		trefs clauses = get_dnf_wff_clauses<node_t>(fm);
		REQUIRE(paths.size() == 2);
		REQUIRE(clauses.size() == 2);
		for (tref p : paths)
			CHECK(std::find_if(clauses.begin(), clauses.end(),
				[p](tref c) { return tau::get(c) == tau::get(p); })
				!= clauses.end());
		CHECK(std::any_of(paths.begin(), paths.end(), [](tref p) {
			return tau::get(p).find_top(is<node_t, tau::bf_xor>)
				!= nullptr; }));
	}

	TEST_CASE("apply_only_if over an xor term returns the input when all are rejected") {
		tref term = parse_bf_or_fail("(a^b)|c");
		auto reject_all = [](tref) { return false; };
		auto to_0 = [](tref) { return tau::_0(0); };
		CHECK(expression_paths<node_t>(term)
			.apply_only_if(to_0, reject_all) == term);
	}

	TEST_CASE("apply over a term transforms a path") {
		static tau::get_options bf_opts{ .parse = { .start = tau::bf } };
		tref term = tau::get("a|b", bf_opts).value_or(nullptr);
		REQUIRE(term != nullptr);
		size_t calls = 0;
		auto accept_first = [&](tref) { ++calls; return true; };
		auto to_0 = [](tref) { return tau::_0(0); };
		tref result = expression_paths<node_t>(term)
			.apply_only_if(to_0, accept_first);
		CHECK(calls == 1);
		REQUIRE(result != nullptr);
	}

	// iterator::operator== compares decision vectors, and has separate arms
	// for "mine is shorter" and "theirs is shorter"; a begin() iterator (no
	// decisions yet) against an advanced one reaches both, depending on
	// which side is on the left.
	TEST_CASE("iterators at different decision depths compare correctly") {
		tref fm = get_nso_rr("(a=0||b=0)&&(c=0||d=0)&&x=0.")
			.value().main->get();
		expression_paths<node_t> paths(fm);
		auto first = paths.begin();
		auto advanced = paths.begin();
		++advanced;
		CHECK(first != advanced);
		CHECK(advanced != first);   // exercises the mirrored branch
		auto same = paths.begin();
		CHECK(first == same);
		// an exhausted iterator equals end() from either side
		auto it = paths.begin();
		size_t guard = 0;
		while (it != paths.end() && guard++ < 16) ++it;
		CHECK(it == paths.end());
		CHECK(paths.end() == it);
	}

	// ITERATOR CONTRACT BUG found while writing this suite (2026-08-01).
	//
	// expression_paths<node>::iterator declares
	//     using iterator_category = std::forward_iterator_tag;
	// (src/tau_tree.tmpl.h:57) but it is NOT a forward iterator:
	//
	//   * operator*() is non-const and mutates the iterator's state, and
	//   * operator++() carries the comment "WARNING: Only use after calling
	//     operator*() at least once on current state".
	//
	// That is a single-pass, dereference-before-increment iterator, i.e. at
	// most an input iterator. Standard algorithms trust the declared tag, and
	// for a forward iterator std::vector's range constructor is entitled to
	// call std::distance(first, last) to size its buffer -- which increments
	// WITHOUT dereferencing, violating the documented precondition.
	//
	// The observable result of
	//     trefs p{ ep.begin(), ep.end() };
	// is heap corruption ("free(): invalid size" / "corrupted size vs.
	// prev_size") once the expression has more than one path. The assertions
	// still pass and the path count is still right, so the damage is silent
	// and only aborts later in unrelated code.
	//
	// No production caller hits this: every use in src/ is either a range-for
	// over a single temporary or apply()/apply_only_if(), all of which are
	// genuine single passes that dereference before incrementing.
	// tests/unit/test_normal_forms.cpp ("normal forms: dnf paths" case 4) does
	// use the begin()/end() form and survives only because its sample yields
	// exactly one path.
	//
	// Fix belongs in src/: declare std::input_iterator_tag, which makes the
	// standard library stop assuming multi-pass and takes the distance-first
	// path out of play.
}

// ── TT-22: extractor branch coverage ────────────────────────────────────────
//
// Coverage-driven additions (2026-08-01), branch pass. After correcting the
// raw gcovr numbers for template-instantiation multiplicity and for the
// permanently one-sided branch that every LOG_TRACE/LOG_DEBUG contributes
// (BOOST_LOG_STREAM_SEV tests "is this channel enabled", which is always
// false in a test run), tau_tree_extractors.tmpl.h sat at 54.6% real branch
// coverage -- the worst of any substantial file whose gaps are reachable
// from a unit test.
//
// The suites below take the *untested polarity* of conditionals whose lines
// already execute. That is the class of gap line coverage cannot see: the
// line runs, but only ever one way.

namespace {

// An io_var as it exists before resolve_io_vars classifies it: data() == 0,
// i.e. neither an input nor an output yet.
tref unresolved_io_var(const std::string& name) {
	return tau::get(tau::bf, tau::get_typed(tau::variable,
		tau::get(tau::io_var, { build_var_name<node_t>(name),
			tau::get(tau::offset,
				tau::build_shift(std::string("t"), 0)) }),
		tau_type_id<node_t>()));
}

} // namespace

TEST_SUITE("resolve_io_vars direction classification") {

	// io_prefixed_io_var is a four-way condition
	//   (name[0]=='i' || name=="this") ? IN
	//                                  : (name[0]=='o' || name=="u") ? OUT
	//                                                                : unresolved
	// and only the leading-'i' arm had ever been taken.

	TEST_CASE("a leading 'i' marks an input") {
		io_context<node_t> ctx;
		tref r = resolve_io_vars<node_t>(ctx, unresolved_io_var("i1"));
		CHECK(tau::get(r).is_input_variable());
	}

	TEST_CASE("the name \"this\" marks an input") {
		io_context<node_t> ctx;
		tref r = resolve_io_vars<node_t>(ctx, unresolved_io_var("this"));
		CHECK(tau::get(r).is_input_variable());
	}

	TEST_CASE("a leading 'o' marks an output") {
		io_context<node_t> ctx;
		tref r = resolve_io_vars<node_t>(ctx, unresolved_io_var("o1"));
		CHECK(tau::get(r).is_output_variable());
	}

	TEST_CASE("the name \"u\" marks an output") {
		io_context<node_t> ctx;
		tref r = resolve_io_vars<node_t>(ctx, unresolved_io_var("u"));
		CHECK(tau::get(r).is_output_variable());
	}

	TEST_CASE("an unprefixed name stays unresolved") {
		io_context<node_t> ctx;
		tref r = resolve_io_vars<node_t>(ctx, unresolved_io_var("zzz"));
		CHECK(!tau::get(r).is_input_variable());
		CHECK(!tau::get(r).is_output_variable());
	}

	// The context lookups run before the name heuristic, so a name the
	// heuristic would reject is still resolved once it is registered.

	// EX-1 (FIXED) -- the io_context lookups used to be dead code.
	//
	// resolve_io_vars' lambda fires on the `io_var` node and used to look
	// the context up with canonize<node>(n). canonize expects the enclosing
	// `variable` node: it does `tt(new_t) | tau::io_var | tau::var_name`,
	// i.e. descends into an io_var CHILD. Handed the io_var itself that
	// selector found nothing, canonize returned its argument unchanged --
	// offset subtree and all -- so the key could never equal one registered
	// by add_input_console/add_output_console, which store
	// build_canonized_io_var<node>(name) == variable(io_var(var_name)).
	// Both lookups were therefore unreachable and classification always
	// fell through to the name heuristic.
	//
	// resolve_io_vars now builds the key the registrars' way, so an
	// explicitly registered stream resolves whatever its name looks like.

	TEST_CASE("EX-1: a registered input resolves an unprefixed name") {
		io_context<node_t> ctx;
		ctx.add_input_console("zzz", tau_type_id<node_t>());
		tref r = resolve_io_vars<node_t>(ctx, unresolved_io_var("zzz"));
		CHECK(tau::get(r).is_input_variable());
	}

	TEST_CASE("EX-1: a registered output resolves an unprefixed name") {
		io_context<node_t> ctx;
		ctx.add_output_console("zzz", tau_type_id<node_t>());
		tref r = resolve_io_vars<node_t>(ctx, unresolved_io_var("zzz"));
		CHECK(tau::get(r).is_output_variable());
	}

	TEST_CASE("EX-1: the context wins over the name heuristic") {
		// "o1" would be classified an output by name alone; registering
		// it as an input must take precedence, which only works if the
		// lookup actually hits.
		io_context<node_t> ctx;
		ctx.add_input_console("o1", tau_type_id<node_t>());
		tref r = resolve_io_vars<node_t>(ctx, unresolved_io_var("o1"));
		CHECK(tau::get(r).is_input_variable());
	}

	// canonize itself is unchanged: it is still only correct on the
	// enclosing `variable` node. This pins that contract so a future caller
	// cannot repeat EX-1 by handing it an io_var and assuming it copes.
	TEST_CASE("EX-1: canonize is only correct on the enclosing variable") {
		tref v = unresolved_io_var("zzz");
		tref var_node = tau::get(v)[0].get();
		tref io_node = tau::get(var_node)[0].get();
		tref key = build_canonized_io_var<node_t>("zzz");
		CHECK(canonize<node_t>(var_node) == key);  // the shape it wants
		CHECK(canonize<node_t>(io_node) != key);   // the shape it cannot take
	}
}

TEST_SUITE("get_nso_rr early returns") {

	// get_nso_rr accepts more than a whole spec; three of its four entry
	// shapes had no test, and each returns a differently-shaped rr.

	TEST_CASE("a null tree yields no rr") {
		CHECK(!get_nso_rr<node_t>(nullptr).has_value());
	}

	TEST_CASE("a bare bf becomes an rr that is all main and no relations") {
		tref b = tau::get("x", parse_bf()).value_or(nullptr);
		REQUIRE(b != nullptr);
		auto r = get_nso_rr<node_t>(b);
		REQUIRE(r.has_value());
		CHECK(r->rec_relations.empty());
		CHECK(r->main->get() == b);
	}

	TEST_CASE("a lone rec_relation becomes an rr that is all relations and no main") {
		tref defs = tau::get("f(x) := x.", parse_rec_relations()).value_or(nullptr);
		REQUIRE(defs != nullptr);
		tref rel = tau::get(defs)[0].get();
		REQUIRE(tau::get(rel).is(tau::rec_relation));
		auto r = get_nso_rr<node_t>(rel);
		REQUIRE(r.has_value());
		CHECK(r->rec_relations.size() == 1);
		CHECK(r->main == nullptr);
	}
}

TEST_SUITE("get_var_name_node unwrapping") {

	// get_var_name_node tries the terminals directly, then peels one
	// wrapper at a time (bf -> variable -> io_var). Only the plain
	// bf/variable route was exercised.

	TEST_CASE("a var_name node is its own name node") {
		tref vn = build_var_name<node_t>("x");
		CHECK(get_var_name_node<node_t>(vn) == vn);
		CHECK(get_var_name<node_t>(vn) == "x");
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("a ba_constant is returned as-is, not descended into") {
		// A bv literal is used rather than a :tau one: a :tau
		// ba_constant only survives parsing when a :tau variable
		// anchors it, which would drag a whole spec into this test.
		tref c = tau::get("{1}:bv[8]", parse_bf()).value_or(nullptr);
		REQUIRE(c != nullptr);
		tref cte = tau::get(c).find_top(is<node_t, tau::ba_constant>);
		REQUIRE(cte != nullptr);
		CHECK(get_var_name_node<node_t>(cte) == cte);
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE("unwraps bf -> variable -> var_name") {
		tref v = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		REQUIRE(tau::get(v).is(tau::bf));
		CHECK(get_var_name<node_t>(v) == "x");
	}

	TEST_CASE("unwraps an io_var down to its var_name") {
		tref v = unresolved_io_var("i1");
		CHECK(get_var_name<node_t>(v) == "i1");
		CHECK(get_var_name_sid<node_t>(v) == dict("i1"));
	}

	TEST_CASE("finds a uconst_name rather than a var_name") {
		tref u = build_bf_uconst<node_t>("a", "b", tau_type_id<node_t>());
		REQUIRE(u != nullptr);
		tref n = get_var_name_node<node_t>(u);
		REQUIRE(n != nullptr);
		CHECK(tau::get(n).is(tau::uconst_name));
	}
}

TEST_SUITE("semantic-error predicates: the untested polarity") {

	// Each predicate below runs inside tau::get (tau_tree_from_parser.tmpl.h
	// calls has_semantic_error and returns nullptr when it fires), so the
	// rejection IS the observable contract. Asserting on tau::get also walks
	// the has_semantic_error || chain past the earlier predicates, which is
	// where most of its uncovered branches were.

	TEST_CASE("an open tau constant is rejected, a closed one accepted") {
		CHECK(tau::get("x:tau = { y = 0 }.").value_or(nullptr) == nullptr);
		CHECK(tau::get("x:tau = { all y y = 0 }.").value_or(nullptr) != nullptr);
	}

	TEST_CASE("a fallback belongs to a fixed point call, also in a body") {
		// a call with an index is no fixed point call
		CHECK(tau::get("g[n](x) := g[n-1](x) fallback T."
			"g[0](x) := T."
			"g(x).").value_or(nullptr) == nullptr);
		CHECK(tau::get("g[n](x) := !g[n-1](x)."
			"g[0](x) := T."
			"g(x) fallback T.").value_or(nullptr) != nullptr);
		CHECK(tau::get("g[n](x) := !g[n-1](x)."
			"g[0](x) := T."
			"q(x) := g(x) fallback T."
			"q(x).").value_or(nullptr) != nullptr);
	}

	TEST_CASE("a call beside an inline temporal clause is scoped by its definition") {
		// The body of scoped_r is under always, so scoped_r() needs no
		// scope of its own under ->; the body of bare_b is not, so the
		// call written out reads o1[t] outside any temporal quantifier.
		CHECK(tau::get("scoped_r() := always (o1[t] = 1)."
			"scoped_r() -> (always (o1[t] != 0)).").value_or(nullptr)
			!= nullptr);
		CHECK(tau::get("bare_b() := o1[t] = 1."
			"bare_b() || (always (o1[t] = 0)).").value_or(nullptr)
			== nullptr);
	}

	TEST_CASE("nested temporal quantifiers are accepted") {
		// Full LTL allows temporal quantifiers to nest (G(F p), F(G p));
		// the historical safety-fragment restriction that rejected such
		// nesting is gone, so this parses rather than erroring out. See
		// "invalid_nesting_of_temp_quants never flags nesting: full LTL
		// allows it" in the suite above, which pins the predicate that
		// used to reject it.
		CHECK(tau::get("always (sometimes x = 0).").value_or(nullptr) != nullptr);
		CHECK(tau::get("always x = 0.").value_or(nullptr) != nullptr);
	}
}

TEST_SUITE("get_free_vars edge inputs") {

	TEST_CASE("a null tree has no free variables") {
		CHECK(get_free_vars<node_t>(nullptr).empty());
	}

	TEST_CASE("a node that is neither bf nor wff has no free variables") {
		// The early type guard: only bf/wff roots are analysed.
		CHECK(get_free_vars<node_t>(build_var_name<node_t>("x")).empty());
	}

	// get_free_vars' is_binder covers four node types; only the two wff
	// quantifiers had ever been seen. The functional (bf) quantifiers bind
	// exactly the same way.

	TEST_CASE("bf_fall binds its variable, leaving the other free") {
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref body = tau::build_bf_and(
			build_bf_variable<node_t>("x", tau_type_id<node_t>()),
			build_bf_variable<node_t>("y", tau_type_id<node_t>()));
		const trefs& fv = get_free_vars<node_t>(
			tau::build_bf_fall(x, body, false));
		REQUIRE(fv.size() == 1);
		CHECK(get_var_name<node_t>(fv[0]) == "y");
	}

	TEST_CASE("bf_fex binds its variable, leaving the other free") {
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref body = tau::build_bf_and(
			build_bf_variable<node_t>("x", tau_type_id<node_t>()),
			build_bf_variable<node_t>("y", tau_type_id<node_t>()));
		const trefs& fv = get_free_vars<node_t>(
			tau::build_bf_fex(x, body, false));
		REQUIRE(fv.size() == 1);
		CHECK(get_var_name<node_t>(fv[0]) == "y");
	}

	// An unrolled lookback is a chain of conjuncts as long as the lookback
	// (`o1[t] = o1[t-2000]` unrolls to thousands). The walk kept a call
	// frame for each conjunct and overflowed the stack on a long chain; it
	// keeps its own stack now, so the depth is bounded by memory only.

	// a_1 && (a_2 && (... && a_n)), each a_i over its own variable: the
	// right operand of every conjunction is the next one (the spine).
	auto conjunct_chain = [](const std::string& prefix, size_t n) {
		tref chain = x_eq_0((prefix + std::to_string(n - 1)).c_str());
		for (size_t i = n - 1; i-- > 0; )
			chain = tau::build_wff_and(
				x_eq_0((prefix + std::to_string(i)).c_str()), chain);
		return chain;
	};

	TEST_CASE("a conjunction chain of 200000 conjuncts has all its variables") {
		const size_t n = 200000;
		const trefs& fv = get_free_vars<node_t>(conjunct_chain("deep", n));
		CHECK(fv.size() == n);
		CHECK(std::is_sorted(fv.begin(), fv.end(), tau::subtree_less));
	}

	TEST_CASE("a short chain keeps its variables, a binder removes its own") {
		// The control of the deep case: the same shape, small, and a
		// binder over its first variable inside.
		tref chain = conjunct_chain("short", 3);
		const trefs& fv = get_free_vars<node_t>(chain);
		REQUIRE(fv.size() == 3);
		std::set<std::string> names;
		for (tref v : fv) names.insert(get_var_name<node_t>(v));
		CHECK(names == std::set<std::string>{"short0", "short1", "short2"});
		tref x = tau::build_variable(std::string("short0"),
			tau_type_id<node_t>());
		const trefs& bound = get_free_vars<node_t>(tau::build_wff_ex(x, chain));
		names.clear();
		for (tref v : bound) names.insert(get_var_name<node_t>(v));
		CHECK(names == std::set<std::string>{"short1", "short2"});
	}

	TEST_CASE("the walk stops at the time limit of the command") {
		// The walk builds no node, so the polls of the tree store never
		// reach it: it polls the limits itself. The formula is built before
		// the command opens, then walked in a command whose time has
		// already passed, with a whole poll period before the next check.
		tref chain = conjunct_chain("limited", 20000);
		const size_t saved = time_limit_param;
		time_limit_param = 1;
		limit_kind reached = limit_kind::none;
		{
			limits_scope command;
			limits().deadline = limits_state::clock::now();
			limits_countdown = limits_poll_period;
			try { get_free_vars<node_t>(chain); }
			catch (const limit_reached& e) { reached = e.kind; }
		}
		time_limit_param = saved;
		CHECK(reached == limit_kind::time);
		// Outside a command the same formula is answered in full.
		CHECK(get_free_vars<node_t>(chain).size() == 20000);
	}
}

// ── direct coverage for live extractor/builder functions ─────────────

TEST_SUITE("extractor/builder direct coverage") {

	TEST_CASE("get_free_vars_appearance_order preserves appearance order") {
		tau::get_options opts = { .parse = { .start = tau::bf } };
		tref fm = tau::get("zy | ax", opts).value_or(nullptr);
		REQUIRE( fm != nullptr );
		trefs vars = get_free_vars_appearance_order<node_t>(fm);
		REQUIRE( vars.size() == 4 );
		CHECK( get_var_name<node_t>(vars[0]) == "z" );
		CHECK( get_var_name<node_t>(vars[1]) == "y" );
		CHECK( get_var_name<node_t>(vars[2]) == "a" );
		CHECK( get_var_name<node_t>(vars[3]) == "x" );
	}

	TEST_CASE("unnest_nested_always: G(A && G(B)) becomes G(A) && G(B)") {
		tref a = x_eq_0("x");
		tref b = x_eq_0("y");
		tref nested = build_wff_always<node_t>(tau::build_wff_and(
			a, build_wff_always<node_t>(b)));
		tref res = unnest_nested_always<node_t>(nested);
		// top must be a conjunction of two always blocks, none nested
		REQUIRE( tau::get(res)[0].is(tau::wff_and) );
		trefs gs = tau::get(res).select_all(is<node_t, tau::wff_always>);
		CHECK( gs.size() == 2 );
		for (tref g : gs)
			CHECK( !tau::get(g).find_top(is<node_t, tau::wff_and>) );
	}

	TEST_CASE("get_rr_sig: name and arities, stable across argument names") {
		tau::get_options opts = { .parse = { .start = tau::wff } };
		tref px = tau::get("p(x)", opts).value_or(nullptr);
		tref py = tau::get("p(y)", opts).value_or(nullptr);
		tref qxy = tau::get("q[t](x, y)", opts).value_or(nullptr);
		REQUIRE( px != nullptr );
		REQUIRE( py != nullptr );
		REQUIRE( qxy != nullptr );
		rr_sig sp = get_rr_sig<node_t>(
			tau::get(px).find_top(is<node_t, tau::wff_ref>));
		rr_sig sq = get_rr_sig<node_t>(
			tau::get(qxy).find_top(is<node_t, tau::wff_ref>));
		CHECK( sp == get_rr_sig<node_t>(
			tau::get(py).find_top(is<node_t, tau::wff_ref>)) );
		CHECK( sp.arg_arity == 1 );
		CHECK( sp.offset_arity == 0 );
		CHECK( sq.arg_arity == 2 );
		CHECK( sq.offset_arity == 1 );
		CHECK( sp != sq );
		CHECK( dict(sp.name) == "p" );
		// the wrappers a head read as a formula and as a term has
		tref p = tau::get(px).find_top(is<node_t, tau::ref>);
		CHECK( get_rr_sig<node_t>(build_wff_ref<node_t>(
			build_bf_ref<node_t>(p, tau_type_id<node_t>()))) == sp );
		CHECK( get_rr_sig<node_t>(tau::_T()) == rr_sig{} );
	}

	TEST_CASE("find_called: its own entry, else an indexed one for a call without an index") {
		const size_t f = dict(std::string("f")), g = dict(std::string("g"));
		const std::map<rr_sig, int> known{ { { f, 1, 1 }, 1 },
			{ { f, 2, 1 }, 2 }, { { g, 0, 1 }, 3 }, { { g, 1, 1 }, 4 } };
		auto value = [&](const rr_sig& call,
			bool (*usable)(const int&) = nullptr)
		{
			const auto it = find_called(known, call, usable);
			return it == known.end() ? 0 : it->second;
		};
		CHECK( value({ f, 0, 1 }) == 1 );
		CHECK( value({ f, 2, 1 }) == 2 );
		CHECK( value({ f, 3, 1 }) == 0 );
		CHECK( value({ f, 0, 2 }) == 0 );
		CHECK( value({ g, 0, 1 }) == 3 );
		CHECK( value({ g, 0, 1 }, [](const int& v) { return v != 3; }) == 4 );
		CHECK( value({ g, 0, 1 }, [](const int&) { return false; }) == 0 );
	}

	TEST_CASE("build_bf_cast wraps the operand in a typed cast node") {
		// an untyped operand: the cast is no identity
		tref x = build_bf_variable<node_t>("x");
		tref cast = build_bf_cast<node_t>(x, tau_type_id<node_t>());
		REQUIRE( cast != nullptr );
		CHECK( tau::get(cast).find_top(is<node_t, tau::bf_cast>) );
	}

	TEST_CASE("build_bf_cast to the operand's own type is the operand") {
		tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		tref cast = build_bf_cast<node_t>(x, tau_type_id<node_t>());
		REQUIRE( cast != nullptr );
		CHECK( !tau::get(cast).find_top(is<node_t, tau::bf_cast>) );
		CHECK( cast == x );
	}

	TEST_CASE("build_bf_interval desugars to x <= y && y <= z") {
		tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		tref y = build_bf_variable<node_t>("y", tau_type_id<node_t>());
		tref z = build_bf_variable<node_t>("z", tau_type_id<node_t>());
		tref iv = build_bf_interval<node_t>(x, y, z);
		REQUIRE( iv != nullptr );
		// No bf_interval node survives: the builder desugars to a
		// conjunction of the two bounds (whose lteq atoms the tau-type
		// hooks may rewrite further into equational form).
		CHECK( tau::get(iv)[0].is(tau::wff_and) );
		CHECK( iv == build_wff_and<node_t>(
			build_bf_lteq<node_t>(x, y),
			build_bf_lteq<node_t>(y, z)) );
	}
}

// NF-12: get_unbindable_relative_offset had a worked example in its own
// header doc (normalizer.h) that existed nowhere as a test.
TEST_SUITE("get_unbindable_relative_offset (NF-12)") {

	// Built directly with the ref builders rather than parsing the header
	// doc's spec: builder construction pins the function's own contract
	// without depending on parser typing of an ill-formed definition.
	TEST_CASE("unbound relative offset in a body is reported; bound is not") {
		tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		// body contains r[n](x) -- a ref carrying a variable offset `n`
		tref body = tau::build_rr_ref(std::string("r"),
			std::string("n"), trefs{ x });
		// head `f(x)` declares no offset: the `n` in the body is unbound
		tref f_head = tau::build_rr_ref(std::string("f"),
			trefs{}, trefs{ x });
		CHECK( get_unbindable_relative_offset<node_t>(f_head, body)
			!= nullptr );
		// head `r[n](x)` declares `[n]`, which binds the body's `n`
		tref r_head = tau::build_rr_ref(std::string("r"),
			std::string("n"), trefs{ x });
		CHECK( get_unbindable_relative_offset<node_t>(r_head, body)
			== nullptr );
	}
}

#ifndef DEBUG
TEST_SUITE("dict") {

	TEST_CASE("an unknown string id reads as the empty string, without a throw") {
		CHECK( dict(size_t(-1)).empty() );
	}
}
#endif // DEBUG

TEST_SUITE("dict references") {

	TEST_CASE("a string keeps its id, and an id gives its string") {
		const size_t a = dict("dict_test_a"), b = dict("dict_test_b");
		CHECK( a != b );
		CHECK( dict("dict_test_a") == a );
		CHECK( dict(a) == "dict_test_a" );
		CHECK( dict(b) == "dict_test_b" );
	}

	TEST_CASE("a pooled string keeps its address while the pool grows") {
		const size_t id = dict("dict_reference_probe");
		const std::string* held = &dict(id);
		// more new strings than the pool holds: it at least doubles
		const size_t more = S().size() + 64;
		for (size_t i = 0; i < more; ++i)
			dict("dict_reference_filler_" + std::to_string(i));
		CHECK( &dict(id) == held );
		CHECK( *held == "dict_reference_probe" );
	}
}

TEST_SUITE("nonterminal categories") {

	TEST_CASE("the terminals that hold a pooled string") {
		const size_t strings[] = { tau::sym, tau::type, tau::type_name,
			tau::new_type_name, tau::source, tau::capture, tau::var_name,
			tau::uconst_name, tau::file_name, tau::ctnvar,
			tau::option_name, tau::option_value, tau::member_name };
		for (size_t nt : strings) CHECK( tau::is_string_nt(nt) );
		const size_t others[] = { tau::bf, tau::wff, tau::variable,
			tau::io_var, tau::ba_constant, tau::num, tau::integer };
		for (size_t nt : others) CHECK_FALSE( tau::is_string_nt(nt) );
	}

	TEST_CASE("the terminals that hold a number") {
		CHECK( tau::is_digital_nt(tau::num) );
		CHECK( tau::is_digital_nt(tau::history_id) );
		const size_t others[] = { tau::integer, tau::var_name,
			tau::ba_constant, tau::bf };
		for (size_t nt : others) CHECK_FALSE( tau::is_digital_nt(nt) );
	}
}

// ── get_free_vars: per-subtree cache keeps scope handling intact ─────────────
//
// get_free_vars memoizes the free-variable sets of spine subtrees (binders,
// and connectives with a connective or binder child) across calls. These
// cases warm the cache through an enclosing formula and then ask for its
// subtrees, checking that a cached answer equals a direct one: binder
// subtraction still applies at every level, sibling context does not leak,
// and the result stays trimmed and sorted.
TEST_SUITE("get_free_vars cache") {

	static std::set<std::string> names(const trefs& vs) {
		std::set<std::string> out;
		for (tref v : vs) out.insert(get_var_name<node_t>(v));
		return out;
	}
	static tref var(const char* n) {
		return tau::build_variable(std::string(n), tau_type_id<node_t>());
	}

	TEST_CASE("subtree answers after warming through the parent match direct ones") {
		// F = ex a ((a=0 && (b=0 || c=0)) && ex d (d=0 && e=0))
		tref left = tau::build_wff_and(x_eq_0("a"),
			tau::build_wff_or(x_eq_0("b"), x_eq_0("c")));
		tref inner_body = tau::build_wff_and(x_eq_0("d"), x_eq_0("e"));
		tref inner = tau::build_wff_ex(var("d"), inner_body, false);
		tref body = tau::build_wff_and(left, inner);
		tref F = tau::build_wff_ex(var("a"), body, false);

		// Warm: the whole formula first.
		CHECK(names(get_free_vars<node_t>(F)) == std::set<std::string>{ "b", "c", "e" });
		// Then every spine subtree, each of which the walk above visited.
		CHECK(names(get_free_vars<node_t>(body)) == std::set<std::string>{ "a", "b", "c", "e" });
		CHECK(names(get_free_vars<node_t>(inner)) == std::set<std::string>{ "e" });
		CHECK(names(get_free_vars<node_t>(inner_body)) == std::set<std::string>{ "d", "e" });
		CHECK(names(get_free_vars<node_t>(left)) == std::set<std::string>{ "a", "b", "c" });
	}

	TEST_CASE("results are sorted by subtree_less and right-sibling-trimmed") {
		tref body = tau::build_wff_and(
			tau::build_wff_and(x_eq_0("q"), x_eq_0("p")),
			tau::build_wff_or(x_eq_0("s"), x_eq_0("r")));
		tref F = tau::build_wff_ex(var("s"), body, false);
		const trefs& fv = get_free_vars<node_t>(F);
		REQUIRE(fv.size() == 3);
		CHECK(std::is_sorted(fv.begin(), fv.end(), tau::subtree_less));
		for (tref v : fv) CHECK(!tau::get(v).has_right_sibling());
		// The cached body answer is the same vector shape, plus the bound one.
		const trefs& bv = get_free_vars<node_t>(body);
		REQUIRE(bv.size() == 4);
		CHECK(std::is_sorted(bv.begin(), bv.end(), tau::subtree_less));
		for (tref v : bv) CHECK(!tau::get(v).has_right_sibling());
	}

	TEST_CASE("an accumulating conjunction of independent clauses") {
		// The shape from IDNI/tau-lang#90: k independent clauses conjoined one
		// at a time, each query seeing the previous conjunction as a subtree.
		tref acc = nullptr;
		std::set<std::string> expect;
		for (int i = 0; i < 40; ++i) {
			std::string a = "u" + std::to_string(i), b = "v" + std::to_string(i);
			tref clause = tau::build_wff_or(x_eq_0(a.c_str()), x_eq_0(b.c_str()));
			acc = acc ? tau::build_wff_and(acc, clause) : clause;
			expect.insert(a); expect.insert(b);
			CHECK(names(get_free_vars<node_t>(acc)) == expect);
		}
		// Binding one variable at the top removes exactly that one.
		tref F = tau::build_wff_ex(var("u7"), acc, false);
		std::set<std::string> minus = expect; minus.erase("u7");
		CHECK(names(get_free_vars<node_t>(F)) == minus);
	}

	TEST_CASE("a chain is taken apart without losing a nested chain of another"
		" connective")
	{
		// The `||` inside the `&&` chain is an operand of it, not a link,
		// and keeps an answer of its own.
		tref nested = tau::build_wff_or(
			tau::build_wff_and(x_eq_0("c"), x_eq_0("d")), x_eq_0("e"));
		tref F = tau::build_wff_and(
			tau::build_wff_and(tau::build_wff_or(x_eq_0("a"), x_eq_0("b")),
				nested), x_eq_0("f"));
		CHECK(names(get_free_vars<node_t>(F))
			== std::set<std::string>{ "a", "b", "c", "d", "e", "f" });
		CHECK(names(get_free_vars<node_t>(nested))
			== std::set<std::string>{ "c", "d", "e" });
	}

	TEST_CASE("a subformula several branches reach is answered once and"
		" consistently")
	{
		// shared appears under both sides of the conjunction, and as a
		// whole formula of its own.
		tref shared = tau::build_wff_and(x_eq_0("s1"),
			tau::build_wff_and(x_eq_0("s2"), x_eq_0("s3")));
		tref F = tau::build_wff_and(tau::build_wff_and(x_eq_0("p"), shared),
			tau::build_wff_and(x_eq_0("q"), shared));
		CHECK(names(get_free_vars<node_t>(F))
			== std::set<std::string>{ "p", "q", "s1", "s2", "s3" });
		CHECK(names(get_free_vars<node_t>(shared))
			== std::set<std::string>{ "s1", "s2", "s3" });
		// And the other way round: the shared answer first, the whole
		// formula after it.
		tref other = tau::build_wff_or(x_eq_0("t1"), x_eq_0("t2"));
		CHECK(names(get_free_vars<node_t>(other))
			== std::set<std::string>{ "t1", "t2" });
		CHECK(names(get_free_vars<node_t>(tau::build_wff_and(other, F)))
			== std::set<std::string>{ "p", "q", "s1", "s2", "s3",
				"t1", "t2" });
	}

	TEST_CASE("a Boolean term grown one factor at a time") {
		// Term structure carries free variables as formula structure does,
		// and is asked about through the equation that wraps it.
		tref acc = nullptr;
		std::set<std::string> expect;
		for (int i = 0; i < 40; ++i) {
			std::string w = "w" + std::to_string(i);
			tref v = build_bf_variable<node_t>(w, tau_type_id<node_t>());
			acc = acc ? tau::build_bf_and(acc, v) : v;
			expect.insert(w);
			CHECK(names(get_free_vars<node_t>(tau::build_bf_eq_0(acc)))
				== expect);
		}
	}

	TEST_CASE("a binder over a term chain subtracts its own variable") {
		// all x ((x & y) = 0): the bound variable is taken out of a set
		// the term chain produced.
		tref x = build_bf_variable<node_t>(std::string("x"),
			tau_type_id<node_t>());
		tref y = build_bf_variable<node_t>(std::string("y"),
			tau_type_id<node_t>());
		tref body = tau::build_bf_eq_0(tau::build_bf_and(x, y));
		CHECK(names(get_free_vars<node_t>(body))
			== std::set<std::string>{ "x", "y" });
		tref F = tau::build_wff_all(var("x"), body, false);
		CHECK(names(get_free_vars<node_t>(F)) == std::set<std::string>{ "y" });
	}

	TEST_CASE("a closed formula has no free variables and says so twice") {
		tref F = tau::build_wff_ex(var("z"),
			tau::build_wff_and(x_eq_0("z"), x_eq_0("z")), false);
		CHECK(get_free_vars<node_t>(F).empty());
		CHECK(get_free_vars<node_t>(F).empty());
	}
}

// ── tree::substitute (tau_tree_substitute.tmpl.h) ───────────────────────
//
// Never assert on to_str() of a BDD-backed term: `BDD_ID` is an unreachable
// production of the grammar. Identity is checked through trefs (hash-consed)
// and through BDD refs (canonical under the library's one order).

namespace {

/// Any `BDD_ID` node anywhere in the tree.
bool has_bdd_id(tref n) {
	return tau::get(n).find_top([](tref m) {
		return tau::get(m).is(tau::BDD_ID); }) != nullptr;
}

tref bf(const char* s) {
	tref t = tau::get(s, parse_bf()).value_or(nullptr);
	REQUIRE(t != nullptr);
	return t;
}
tref wff(const char* s) {
	tref t = tau::get(s, parse_wff()).value_or(nullptr);
	REQUIRE(t != nullptr);
	return t;
}
/// The trimmed `variable` node of a one-variable term — the shape decision
/// variables and free-variable sets hold.
tref vr(const char* s) { return tau::trim(bf(s)); }

/// The first node of kind `nt` below `n` (the root included).
tref find_kind(tref n, size_t nt) {
	return tau::get(n).find_top([nt](tref m) {
		return tau::get(m).is(nt); });
}

/// The bound variable of the first binder of kind `nt` below `n`.
std::string binder_id(tref n, size_t nt) {
	tref q = find_kind(n, nt);
	REQUIRE(q != nullptr);
	return get_var_name<node_t>(tau::get(q).first());
}

/// Semantic equality of two terms: equal ROBDDs over all their variables
/// (leaves opaque). Both are spelled out first, so a leaf holding a `BDD_ID`
/// compares by its content.
bool same_function(tref a, tref b) {
	using bdd  = tau_term_bdd<node_t>;
	using hbdd = term_handle<node_t>;
	return bdd::build_bdd(hbdd::convert_to_tau_terms(a))
		== bdd::build_bdd(hbdd::convert_to_tau_terms(b));
}

/// A reference `r(<args>)` as a `bf` term. The grammar's `ref_arg` is `bf`
/// only, so a FORMULA argument — the shape a re-simplification hook is
/// visible on — is built, not parsed.
tref ref_term(const trefs& args) {
	return tau::get(tau::bf, tau::get(tau::bf_ref, tau::build_ref("r", args)));
}

} // namespace

TEST_SUITE("tree::substitute") {
	using bdd  = tau_term_bdd<node_t>;
	using hbdd = term_handle<node_t>;

	TEST_CASE("substitute x→z in BDD of xy gives BDD of yz") {
		tau::get_options opts = { .parse = { .start = tau::bf } };
#ifdef TAU_CACHE
		bdd::clear_caches();
#endif
		// Build BDD for "xy" and register as a BDD_ID tau node in U
		tref node_xy = hbdd::convert_to_tau_node(tau::get("xy", opts).value_or(nullptr));
		// Substitute x → z across the formula containing the BDD node
		tref result_node = tau::get(node_xy).substitute(
			tau::get("x", opts).value_or(nullptr), tau::get("z", opts).value_or(nullptr));
		// Retrieve the tau term for the resulting BDD (y is above z, by name)
		tref result_term = hbdd::U.find(hbdd::key_of(result_node))
			->second.to_tau_term(1);
		CHECK(tau::get(result_term).to_str() == "yz");
	}

	TEST_CASE("a plain formula: the occurrences go, and a formula without the key comes back as itself") {
		tref x = vr("x");
		tref phi = wff("x & a = 0 && b & c = 0");
		tref res = tau::get(phi).substitute(bf("x"), bf("z"));
		CHECK(res != phi);
		CHECK(res == wff("z & a = 0 && b & c = 0"));
		// the bare spelling of both key and replacement: the same result
		CHECK(tau::get(phi).substitute(x, tau::trim(bf("z"))) == res);
		// nothing to do: the same tref, spelling and all
		tref psi = wff("b & c = 0");
		CHECK(tau::get(psi).substitute(bf("x"), bf("z")) == psi);
	}

	TEST_CASE("a bare variable key with a bare replacement keeps the wrapper") {
		// A key is matched as given: a bare `variable` key is met at
		// the variable node, and the `bf` wrapper around it is rebuilt
		// over the replacement.
		tref x = vr("x");
		tref f = build_bf_and<node_t>(bf("a"), bf("x"));
		tref yz = build_bf_and<node_t>(bf("y"), bf("z"));
		tref want = build_bf_and<node_t>(bf("a"), yz);
		CHECK(tau::get(f).substitute(x, tau::trim(yz)) == want);
		// the wrapped spelling of both gives the same node
		CHECK(tau::get(f).substitute(bf("x"), yz) == want);
		// a bare constant replacement keeps the wrapper too
		CHECK(tau::get(bf("x")).substitute(x, tau::trim(bf("1")))
			== bf("1"));
	}

	TEST_CASE("a BDD-backed term: the leaves are entered and the decision variable composes") {
#ifdef TAU_CACHE
		bdd::clear_caches();
#endif
		tref f = hbdd::convert_to_tau_node(bf("x & r(x)"));
		REQUIRE(hbdd::is_bdd_backed(f));
		// The replacement is plain: the compose builds its BDD, and the
		// leaf rewrite — x hides inside the reference argument — puts it
		// in as it stands.
		tref t = bf("y & z");
		REQUIRE(!has_bdd_id(t));
		tref s = tau::get(f).substitute(bf("x"), t);
		CHECK(hbdd::is_bdd_backed(s));
		CHECK(same_function(s, bf("y & z & r(y & z)")));
		// the finish: nothing BDD-backed remains anywhere
		CHECK(!has_bdd_id(hbdd::convert_to_tau_terms(s)));
		// a BDD-backed replacement composes as its own BDD and reaches
		// the leaf spelled, which gives the same result
		tref backed = hbdd::convert_to_tau_node(t);
		REQUIRE(hbdd::is_bdd_backed(backed));
		CHECK(tau::get(f).substitute(bf("x"), backed) == s);
		// and the plain path over the same term agrees as a function,
		// with no BDD anywhere
		CHECK(same_function(s,
			tau::get(bf("x & r(x)")).substitute(bf("x"), t)));
	}

	TEST_CASE("a replacement holding variables below the key is re-canonicalised") {
		tref p = vr("p");
#ifdef TAU_CACHE
		bdd::clear_caches();
#endif
		// p·a ∪ p′·b; a ← p·c puts variables that sit below `a` by name
		// into its place, which the compose re-orders
		tref f = hbdd::convert_to_tau_node(bf("pa|p'b"));
		REQUIRE(hbdd::is_bdd_backed(f));
		tref s = tau::get(f).substitute(bf("a"), bf("p & c"));
		CHECK(hbdd::is_bdd_backed(s));
		CHECK(bdd::is_ordered(hbdd::convert_to_handle(s).get()));
		CHECK(get_free_vars<node_t>(s).size() == 3);
		CHECK(std::ranges::binary_search(get_free_vars<node_t>(s), p,
			tau::subtree_less));
		CHECK(same_function(s, bf("pc|p'b")));
	}

	TEST_CASE("a reference argument is reached, and the hook runs once per touched argument") {
		tref x = vr("x"), z = vr("z");
		// (S·v2) ∪ (S·v3) with S = x·r(x, ψ(x)): the two occurrences of
		// S are two spellings of one content, so S is rewritten once
		// and each of the reference's two touched arguments is
		// re-emitted exactly once.
		tref psi = wff("x & v1 = 0");
		tref S = build_bf_and<node_t>(bf("x"),
			ref_term(trefs{ bf("x"), psi }));
		tref f = build_bf_or<node_t>(build_bf_and<node_t>(S, bf("v2")),
			build_bf_and<node_t>(S, bf("v3")));
		size_t calls = 0;
		auto count = [&calls](tref a) { ++calls; return a; };
		tref s = tau::get(f).substitute(bf("x"), bf("z"), count);
		CHECK(calls == 2);
		CHECK(s != f);
		const trefs& fv = get_free_vars<node_t>(s);
		CHECK(!std::binary_search(fv.begin(), fv.end(), x, tau::subtree_less));
		CHECK(std::binary_search(fv.begin(), fv.end(), z, tau::subtree_less));
		// Both copies were rewritten, the argument formula with them.
		tref S_z = build_bf_and<node_t>(bf("z"),
			ref_term(trefs{ bf("z"), wff("z & v1 = 0") }));
		CHECK(s == build_bf_or<node_t>(build_bf_and<node_t>(S_z, bf("v2")),
			build_bf_and<node_t>(S_z, bf("v3"))));
		// An argument the key does not reach is not re-emitted.
		tref g = build_bf_and<node_t>(bf("x"),
			ref_term(trefs{ bf("v1"), wff("v1 & v4 = 0") }));
		calls = 0;
		(void) tau::get(g).substitute(bf("x"), bf("z"), count);
		CHECK(calls == 0);
	}

	TEST_CASE("a shared reference argument is re-emitted once per call") {
		// The SAME `ref_arg` node under two different references. The
		// traversal's own cache does not cover it — a node the walk
		// changes never enters that cache — so the call-wide argument
		// memo is what keeps the hook to one run.
		tref psi = wff("x & v1 = 0");
		tref f = build_bf_and<node_t>(ref_term(trefs{ psi }),
			ref_term(trefs{ bf("v9"), psi }));
		size_t calls = 0;
		auto count = [&calls](tref a) { ++calls; return a; };
		tref s = tau::get(f).substitute(bf("x"), bf("z"), count);
		CHECK(s != f);
		CHECK(calls == 1);
	}

	TEST_CASE("the substitution is simultaneous: a key inside the replacement stays") {
		tref res = tau::get(bf("x & a")).substitute(bf("x"), bf("x & b"));
		CHECK(same_function(res, bf("x & b & a")));
	}

	TEST_CASE("a replacement carrying a functional quantifier is renamed apart") {
		tref unit = wff("ex z (x & z = 0)");    // z is "1"
		tref t = bf("fall w (w | q5)");         // w is "1" as well
		REQUIRE(binder_id(unit, tau::wff_ex) == "1");
		REQUIRE(binder_id(t, tau::bf_fall) == "1");
		tref res = tau::get(unit).substitute(bf("x"), t);
		// the unit's binder keeps its id; the subscript moved above it
		CHECK(binder_id(res, tau::wff_ex) == "1");
		CHECK(binder_id(res, tau::bf_fall) != "1");
		// the free variables are the replacement's, unchanged by the rename
		CHECK(get_free_vars<node_t>(res).size() == 1);
		CHECK(get_free_vars<node_t>(res)[0] == vr("q5"));
		// a BDD-backed replacement keeps its subscript inside a leaf, and
		// the rename reaches it there
#ifdef TAU_CACHE
		bdd::clear_caches();
#endif
		tref tb = hbdd::convert_to_tau_node(bf("p & (fall w (w | r(q5)))"));
		REQUIRE(hbdd::is_bdd_backed(tb));
		REQUIRE(binder_id(hbdd::convert_to_tau_terms(tb), tau::bf_fall)
			== "1");
		tref resb = tau::get(unit).substitute(bf("x"), tb);
		CHECK(binder_id(resb, tau::wff_ex) == "1");
		CHECK(binder_id(hbdd::convert_to_tau_terms(resb), tau::bf_fall)
			!= "1");
		CHECK(get_free_vars<node_t>(resb).size() == 2);   // p and q5
	}

	TEST_CASE("rename apart: the base counts ids that live only inside a BDD_ID") {
		// The largest ids around may occur ONLY inside a backed term —
		// a decision variable has no tree node at all. If the base
		// missed them, a renamed subscript could land on one and the
		// clash would surface when the BDD is spelled out again.
		tref x = vr("x");
#ifdef TAU_CACHE
		bdd::clear_caches();
#endif
		tref p5 = tau::build_variable("5", tau::get(x).get_ba_type());
		tref f = hbdd::convert_to_tau_node(tau::build_bf_and(
			tau::get(tau::bf, x), tau::get(tau::bf, p5)));
		REQUIRE(hbdd::is_bdd_backed(f));
		// "5" has no variable node left in the term, and the base still sees it
		CHECK(tau::get(f).find_top([](tref m) {
			return tau::get(m).is(tau::variable); }) == nullptr);
		CHECK(find_biggest_var_id<node_t>(f) == 5);
		// the piece holds `q5` free in a reference, so the chain stays
		tref t = bf("fall w (w | r(q5))");      // the subscript is "1"
		REQUIRE(binder_id(t, tau::bf_fall) == "1");
		tref res = tau::get(f).substitute(bf("x"), t);
		// the chain is a leaf of the composed BDD; spell the term to read
		// its subscript
		CHECK(binder_id(hbdd::convert_to_tau_terms(res), tau::bf_fall)
			== "6");                        // 1 + base, base = 5
		// the same when "5" is BOUND inside a leaf: the subscript of a
		// chain the build keeps as one leaf, so no variable of the term,
		// free or decision, carries it
		tref g = hbdd::convert_to_tau_node(tau::build_bf_and(
			tau::get(tau::bf, x), tau::build_bf_fall(p5,
				tau::build_bf_or(tau::get(tau::bf, p5),
					ref_term(trefs{ bf("q") })), false)));
		REQUIRE(hbdd::is_bdd_backed(g));
		REQUIRE(get_free_vars<node_t>(g).size() == 2);  // x and q
		CHECK(find_biggest_var_id<node_t>(g) == 5);
		std::vector<std::string> ids;
		auto subscripts = [&ids](tref m) {
			if (tau::get(m).is(tau::bf_fall)) ids.push_back(
				get_var_name<node_t>(tau::get(m).first()));
			return true;
		};
		pre_order<node_t>(hbdd::convert_to_tau_terms(
			tau::get(g).substitute(bf("x"), t))).visit_unique(subscripts);
		std::ranges::sort(ids);
		CHECK(ids == std::vector<std::string>{ "5", "6" });
	}

	TEST_CASE("the walk descends into a binder and keeps it") {
		tref unit = wff("ex z (x & z = 0)");
		CHECK(tau::subtree_equals(tau::get(unit).substitute(bf("x"), bf("y")),
			wff("ex z (y & z = 0)")));
		// two levels, a mixed kind: the ids are 2 and 1, neither is `y`
		tref deep = wff("all w ex z (x & z = w)");
		CHECK(tau::subtree_equals(tau::get(deep).substitute(bf("x"), bf("y")),
			wff("all w ex z (y & z = w)")));
		// x ← x changes nothing, so nothing is re-shaped: the same tref
		tref two = wff("x = 0 && x = 1");
		CHECK(tau::get(two).substitute(bf("x"), bf("x")) == two);
		// and an untouched member of a rewritten chain is reused
		tref d = wff("a = 0 || b = 0");
		tref r = tau::get(build_wff_and<node_t>(wff("x = 0"), d))
			.substitute(bf("x"), bf("y"));
		tref kept = tau::get(r).find_top([](tref m) {
			return tau::get(m).is(tau::wff)
				&& tau::get(m).child_is(tau::wff_or); });
		REQUIRE(kept != nullptr);
		CHECK(tau::trim_right_sibling(kept) == d);
	}

	TEST_CASE("the rebuild goes through the construction hooks") {
		auto sub = [](const char* fm, const char* with) {
			return tau::get(wff(fm)).substitute(bf("x"), bf(with));
		};
		CHECK(tau::get(sub("x = 0", "1")).equals_F());
		CHECK(tau::get(sub("x = y", "y")).equals_T());
		// a chain folds around a decided atom
		CHECK(tau::get(sub("x = 0 && b = 0", "1")).equals_F());
		CHECK(tau::subtree_equals(sub("x = 0 || b = 0", "1"), wff("b = 0")));
		// the TERM hooks fold inside a rewritten side before the atom is
		// rebuilt: y′·y is 0, and 0 = 0 is T
		CHECK(tau::get(sub("x & y = 0", "y'")).equals_T());
		// what no hook folds stays: the deep folding is the caller's
		tref r = sub("x & y = 0", "z'");
		REQUIRE(is_atomic_fm<node_t>(r));
		CHECK(find_kind(r, tau::bf_neg) != nullptr);
		// a negated atom keeps its negation; a negated decided atom folds
		CHECK(tau::subtree_equals(sub("!(x = 0)", "y"), wff("!(y = 0)")));
		CHECK(tau::get(sub("!(x = 0)", "0")).equals_F());
	}

	TEST_CASE("a node built with the hooks off is rebuilt through them") {
		tref a = wff("x = 0"), b = wff("b = 0");
		// a genuine `wff_imply` node exists only with the hooks off;
		// rebuilt, it goes through the imply hook
		tref imp;
		{
			use_hooks_guard<node_t> g(false);
			imp = tau::get(tau::wff, tau::get(tau::wff_imply, a, b));
		}
		REQUIRE(tau::get(imp).child_is(tau::wff_imply));
		CHECK(tau::subtree_equals(tau::get(imp).substitute(bf("x"), bf("y")),
			build_wff_imply<node_t>(wff("y = 0"), b)));
		// without the key it is untouched, hooks or not
		CHECK(tau::get(imp).substitute(bf("q"), bf("y")) == imp);
#ifdef TAU_PACK_HAS_BA_BV
		// an ORDER atom over bitvectors keeps its shape
		tref lt = wff("x:bv[8] & z:bv[8] <= y:bv[8]");
		tref r = tau::get(lt).substitute(bf("x:bv[8]"), bf("w:bv[8]"));
		REQUIRE(find_kind(r, tau::bf_lteq) != nullptr);
#endif // TAU_PACK_HAS_BA_BV
		// a Boolean ORDER atom, built with the hooks off as the parser
		// builds it, comes back as the hooks' equation f·g′ = 0
		tref bx = tau::build_bf_variable("x", 0),
		     by = tau::build_bf_variable("y", 0),
		     bz = tau::build_bf_variable("z", 0);
		tref bl;
		{
			use_hooks_guard<node_t> g(false);
			bl = tau::build_bf_lteq(bx, by);
		}
		tref rb = tau::get(bl).substitute(bx, bz);
		CHECK(is_child<node_t>(rb, tau::bf_eq));
		CHECK(tau::subtree_equals(rb, tau::build_bf_eq_0(
			build_bf_and<node_t>(bz, build_bf_neg<node_t>(by)))));
	}

	TEST_CASE("a temporal operator is entered like any other node") {
		tref alw = tau::build_wff_always(wff("x = 0"));
		REQUIRE(is_child_temporal_quantifier<node_t>(alw));
		tref r = tau::get(alw).substitute(bf("x"), bf("y"));
		CHECK(r != alw);
		CHECK(tau::subtree_equals(r,
			tau::build_wff_always(wff("y = 0"))));
	}

	TEST_CASE("the hook's result IS the new argument") {
		tref R = ref_term(trefs{ wff("x = 0") });
		auto to_T = [](tref) { return tau::_T(); };
		tref m = tau::get(R).substitute(bf("x"), bf("y"), to_T);
		tref ra = find_kind(m, tau::ref_arg);
		REQUIRE(ra != nullptr);
		CHECK(tau::get(ra)[0].equals_T());
	}

	TEST_CASE("a named node goes through the hook once, after its arguments") {
		// The atom `x·r(x) = 0` twice: shared, and holding a reference
		// argument of its own.
		tref A = tau::build_bf_eq_0(build_bf_and<node_t>(bf("x"),
			ref_term(trefs{ bf("x") })));
		tref f = tau::build_wff_and(tau::build_wff_or(A, wff("v2 = 0")),
			tau::build_wff_or(A, wff("v3 = 0")));
		std::vector<size_t> seen;
		auto record = [&seen](tref n) {
			seen.push_back(tau::get(n).get_type());
			return n;
		};
		tref A_z = tau::build_bf_eq_0(build_bf_and<node_t>(bf("z"),
			ref_term(trefs{ bf("z") })));
		tref want = tau::build_wff_and(
			tau::build_wff_or(A_z, wff("v2 = 0")),
			tau::build_wff_or(A_z, wff("v3 = 0")));
		CHECK(tau::get(f).substitute(bf("x"), bf("z"), record, {},
			is_atomic_fm<node_t>) == want);
		CHECK(seen == std::vector<size_t>{ tau::bf, tau::wff });
		// with no named kind the argument alone reaches the hook
		seen.clear();
		CHECK(tau::get(f).substitute(bf("x"), bf("z"), record) == want);
		CHECK(seen == std::vector<size_t>{ tau::bf });
	}

	TEST_CASE("the hook's result IS the new named node, folded into its parent") {
		tref f = tau::build_wff_and(wff("x & v1 = 0"), wff("v2 = 0"));
		auto to_T = [](tref) { return tau::_T(); };
		CHECK(tau::get(f).substitute(bf("x"), bf("z"), to_T, {},
			is_atomic_fm<node_t>) == wff("v2 = 0"));
	}

	TEST_CASE("a rebound key is left alone") {
		tref unit = wff("ex x (x & s1 = 0)");   // the bound x is "1"
		tref bx = tau::trim_right_sibling(
			tau::get(find_kind(unit, tau::wff_ex)).first());
		CHECK(tau::get(unit).substitute(tau::get(tau::bf, bx), bf("z")) == unit);
		// at a site where the key IS free, the rebinding unit rides along
		tref phi = build_wff_and<node_t>(wff("x & s2 = 0"), unit);
		tref res = tau::get(phi).substitute(bf("x"), bf("z"));
		CHECK(res != phi);
		CHECK(res == build_wff_and<node_t>(wff("z & s2 = 0"), unit));
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("the descent guard stops at an arithmetic operator") {
		// The key sits twice in one term: in a Boolean position and
		// under a bitvector sum.
		tref f = bf("x:bv[8] & (x:bv[8] + { 1 }:bv[8])");
		tref x = bf("x:bv[8]"), y = bf("y:bv[8]");
		// the default guard enters everything, so both occurrences go
		CHECK(tau::get(f).substitute(x, y)
			== bf("y:bv[8] & (y:bv[8] + { 1 }:bv[8])"));
		// the Boolean guard leaves the sum, and the occurrence in it,
		// as they stand
		tref kept = tau::get(f).substitute(x, y, idni::identity,
			while_is_boolean_operation<node_t>);
		CHECK(kept == bf("y:bv[8] & (x:bv[8] + { 1 }:bv[8])"));
		CHECK(get_free_vars<node_t>(kept).size() == 2);
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE("the descent guard stops at a reference, so the hook never runs") {
		tref f = build_bf_and<node_t>(bf("x"), ref_term(trefs{ bf("x") }));
		size_t calls = 0;
		auto count = [&calls](tref a) { ++calls; return a; };
		tref r = tau::get(f).substitute(bf("x"), bf("z"), count,
			while_is_boolean_operation<node_t>);
		// the argument keeps its occurrence and is never re-emitted
		CHECK(calls == 0);
		CHECK(r == build_bf_and<node_t>(bf("z"),
			ref_term(trefs{ bf("x") })));
	}

	TEST_CASE("the descent guard rides into the leaves of a BDD-backed term") {
#ifdef TAU_CACHE
		bdd::clear_caches();
#endif
		// p·(∀w (w ∪ a)) ∪ p′·b: the chain is a leaf, and `a` sits at a
		// Boolean position of its body, no decision variable of the term,
		// so that leaf is all there is to rewrite
		tref f = hbdd::convert_to_tau_node(bf("p & (fall w (w | a)) | p' & b"));
		REQUIRE(hbdd::is_bdd_backed(f));
		tref s = tau::get(f).substitute(bf("a"), bf("z"), idni::identity,
			while_is_boolean_operation<node_t>);
		REQUIRE(hbdd::is_bdd_backed(s));
		CHECK(bdd::is_ordered(hbdd::convert_to_handle(s).get()));
		CHECK(same_function(s, bf("p & (fall w (w | z)) | p' & b")));
	}

	TEST_CASE("the descent guard enters the body of a functional quantifier") {
		tref t = bf("fall w (w | x)");
		CHECK(tau::subtree_equals(tau::get(t).substitute(bf("x"),
			bf("y"), idni::identity,
			while_is_boolean_operation<node_t>),
			bf("fall w (w | y)")));
	}
}

TEST_SUITE("tree::substitute through a nested BDD_ID") {
	using bdd  = tau_term_bdd<node_t>;
	using hbdd = term_handle<node_t>;

	// Its own suite because it pins a `BDD_ID` inside a BDD leaf, and the
	// BDD store is never swept: the universe keeps that entry for the rest
	// of the process, which any later `U.size()` check would count. This
	// file has none, so the placement is free here.
	TEST_CASE("a backed term whose leaf holds a backed term") {
		tref x = vr("x"), p = vr("p"), c = vr("c"), z = vr("z");
#ifdef TAU_CACHE
		bdd::clear_caches();
#endif
		// x·c inside a reference argument, which makes the whole
		// reference a LEAF of an outer BDD: x is a decision variable of
		// BOTH and is composed out of both by one call.
		tref inner = hbdd::convert_to_tau_node(bf("x & c"));
		REQUIRE(hbdd::is_bdd_backed(inner));
		tref f = hbdd::convert_to_tau_node(rewriter::replace<node_t>(
			bf("x & p & r(a)"), bf("a"), inner));
		REQUIRE(hbdd::is_bdd_backed(f));
		REQUIRE(bdd::is_ordered(hbdd::convert_to_handle(f).get()));
		tref s = tau::get(f).substitute(bf("x"), bf("z"));
		CHECK(hbdd::is_bdd_backed(s));
		const trefs& fv = get_free_vars<node_t>(s);
		CHECK(!std::binary_search(fv.begin(), fv.end(), x,
			tau::subtree_less));
		for (tref v : { p, c, z })
			CHECK(std::binary_search(fv.begin(), fv.end(), v,
				tau::subtree_less));
		// the finish reaches the nested node too
		CHECK(!has_bdd_id(hbdd::convert_to_tau_terms(s)));
	}

}

// ── builders with no caller in the suite (coverage 2026-09-16) ──────────────
TEST_SUITE("tree::cold builders") {
	TEST_CASE("indexed io-var builders name streams by index, direction and shift") {
		const size_t ty = tau::get(tau::build_variable("x", 0)).get_ba_type();
		tref i_t   = tau::build_in_var_at_t_indexed(1, ty);
		tref i_tm2 = tau::build_in_var_at_t_minus_indexed(1, 2, ty);
		tref i_n3  = tau::build_in_var_at_n_indexed(1, 3, ty);
		tref o_t   = tau::build_out_var_at_t_indexed(2, ty);
		tref o_tm1 = tau::build_out_var_at_t_minus_indexed(2, 1, ty);
		tref o_n0  = tau::build_out_var_at_n_indexed(2, 0, ty);
		for (tref v : {i_t, i_tm2, i_n3, o_t, o_tm1, o_n0}) REQUIRE(v != nullptr);
		// The printed form carries the type suffix; compare the stream part.
		auto stream = [](tref v) {
			std::string s = tau::get(v).to_str();
			auto colon = s.find(':');
			return colon == std::string::npos ? s : s.substr(0, colon);
		};
		CHECK(stream(i_t)   == "i1[t]");
		CHECK(stream(i_tm2) == "i1[t-2]");
		CHECK(stream(i_n3)  == "i1[3]");
		// The out-var builders used to reuse the "i" prefix of the in-var
		// ones, producing an output stream with an input name.
		CHECK(stream(o_t)   == "o2[t]");
		CHECK(stream(o_tm1) == "o2[t-1]");
		CHECK(stream(o_n0)  == "o2[0]");
		CHECK(tau::get(tau::build_var_name_indexed(7)).is(tau::var_name));
		CHECK(tau::get(tau::build_var_name_indexed(7)).to_str() == "i7");
		CHECK(tau::get(tau::build_var_name_indexed(7, "o")).to_str() == "o7");
	}

	TEST_CASE("constant-time-constraint builders match the parsed forms") {
		// A ctnvar node comes out of a parsed constraint; the builders
		// rebuild each comparison around it.
		tau::get_options o; o.parse.start = tau::wff; o.reget_with_hooks = false;
		tref parsed = tau::get("[n = 2]", o).value_or(nullptr);
		REQUIRE(parsed != nullptr);
		using tt = tau::traverser;
		tref ctnvar = tt(parsed) | tau::constraint | tau::ctn_eq | tau::ctnvar | tt::ref;
		tref two    = tt(parsed) | tau::constraint | tau::ctn_eq | tau::num | tt::ref;
		REQUIRE(ctnvar != nullptr);
		REQUIRE(two != nullptr);
		// `=` and `!=` are desugared by the hooks into the two-sided
		// forms, the four order comparisons are kept as single nodes.
		CHECK(tau::get(tau::build_wff_ctn_eq(ctnvar, two)).to_str()   == "[n <= 2] && [n >= 2]");
		CHECK(tau::get(tau::build_wff_ctn_neq(ctnvar, two)).to_str()  == "[n < 2] || [n > 2]");
		CHECK(tau::get(tau::build_wff_ctn_lt(ctnvar, two)).to_str()   == "[n < 2]");
		CHECK(tau::get(tau::build_wff_ctn_lteq(ctnvar, two)).to_str() == "[n <= 2]");
		CHECK(tau::get(tau::build_wff_ctn_gt(ctnvar, two)).to_str()   == "[n > 2]");
		CHECK(tau::get(tau::build_wff_ctn_gteq(ctnvar, two)).to_str() == "[n >= 2]");
	}

	TEST_CASE("derived Boolean-function builders") {
		tref x = tau::build_bf_variable("x");
		tref y = tau::build_bf_variable("y");
		REQUIRE(tau::build_bf_nand(x, y) != nullptr);
		REQUIRE(tau::build_bf_nor(x, y) != nullptr);
		REQUIRE(tau::build_bf_xnor(x, y) != nullptr);
		REQUIRE(tau::build_bf_ngteq(x, y) != nullptr);
		REQUIRE(tau::build_bf_eq_1(x) != nullptr);
		// nand/nor/xnor are their own node kinds with their own spelling
		CHECK(tau::get(tau::build_bf_nand(x, y)).to_str() == "x!&y");
		CHECK(tau::get(tau::build_bf_nor(x, y)).to_str()  == "x!|y");
		CHECK(tau::get(tau::build_bf_xnor(x, y)).to_str() == "x!^y");
		// `!>=` folds through the hooks into the residual-is-nonzero form.
		CHECK(tau::get(tau::build_bf_ngteq(x, y)).to_str() == "yx' != 0");
		// typed zero (the builder asserts a real BA type id, so ask for tau's)
		tref f = tau::build_bf_f_type(tau_type_id<node_t>());
		REQUIRE(f != nullptr);
		CHECK(tau::get(f).equals_0());
	}

}

// ── tree<node> node-level API ───────────────────────────────────────────────
TEST_SUITE("tree node-level API") {

	TEST_CASE("children given as nodes are wrapped into trees") {
		node_t a(tau::var_name, dict("a"));
		node_t b(tau::var_name, dict("b"));
		node_t args(tau::ref_args);
		tref one = tau::get(args, a);
		REQUIRE( tau::get(one).children_size() == 1 );
		CHECK( tau::get(one)[0].get_string() == "a" );
		tref two = tau::get(args, a, b);
		REQUIRE( tau::get(two).children_size() == 2 );
		CHECK( tau::get(two)[1].get_string() == "b" );
		const node_t arr[] = { a, b, a };
		tref three = tau::get(args, arr, 3);
		CHECK( tau::get(three).children_size() == 3 );
		CHECK( tau::get(args, std::vector<node_t>{ a, b }) == two );
		CHECK( tau::get(args, std::initializer_list<node_t>{ a, b }) == two );
		tref ch[] = { tau::get(a), tau::get(b) };
		CHECK( tau::get(tau::ref_args, ch, 2) == two );
	}

	TEST_CASE("typed construction carries the type id") {
		const size_t ty = tau_type_id<node_t>();
		tref vn = tau::build_var_name(std::string("x"));
		tref ch[] = { vn };
		tref v1 = tau::get_typed(tau::variable, ch, 1, ty);
		tref v2 = tau::get_typed(tau::variable, trefs{ vn }, ty);
		tref v3 = tau::get_typed(tau::variable,
			std::initializer_list<tref>{ vn }, ty);
		CHECK( v1 == v2 );
		CHECK( v1 == v3 );
		CHECK( tau::get(v1).get_ba_type() == ty );
		tref s = tau::get_typed(tau::var_name, std::string("y"), ty);
		CHECK( tau::get(s).get_string() == "y" );
		CHECK( tau::get(s).get_ba_type() == ty );
	}

	TEST_CASE("structural accessors") {
		tau::get_options o; o.parse.start = tau::wff; o.reget_with_hooks = false;
		tref fm = tau::get("x = 0 ? y = 0 : z = 0", o).value_or(nullptr);
		REQUIRE( fm != nullptr );
		const tau& cond = tau::get(fm)[0];
		REQUIRE( cond.is(tau::wff_conditional) );
		CHECK( cond.second_tree().get() == cond.second() );
		CHECK( cond.third_tree().get() == cond.third() );
		CHECK( tau::get(fm).only_child_tree().get() == cond.get() );
		CHECK( tau::get(fm).trim() == cond.get() );
		tref ch[3];
		size_t len = 3;
		REQUIRE( cond.get_children(ch, len) );
		CHECK( len == 3 );
		CHECK( ch[2] == cond.third() );
		size_t n = 0;
		for (const auto& c : cond.children_trees()) { (void)c; ++n; }
		CHECK( n >= 1 );
		CHECK( tau::geth(tau::get(fm))->get() == fm );
	}

	TEST_CASE("child_data reads the first child's payload") {
		tref sh = tau::build_shift(std::string("x"), 4);
		const tau& t = tau::get(sh);
		// shift = variable, num
		CHECK( tau::get(t.second()).get_num() == 4 );
		tref n = tau::get(tau::offset, tau::get_num(7));
		CHECK( tau::get(n).child_data() == 7 );
	}

	TEST_CASE("is_num accepts a history id, is_term_nt reads ref by its parent") {
		tref h = tau::get(node_t(tau::history_id, 3));
		CHECK( tau::get(h).is_num() );
		CHECK( tau::is_term_nt(tau::ref, tau::bf_ref) );
		CHECK( !tau::is_term_nt(tau::ref, tau::wff_ref) );
		CHECK( tau::is_term_nt(tau::bf_and, tau::wff) );
	}

	TEST_CASE("input and output variables are told apart") {
		const size_t ty = tau_type_id<node_t>();
		tref i = tau::build_in_var_at_n(std::string("i1"), 0, ty);
		tref o = tau::build_out_var_at_n(std::string("o1"), 0, ty);
		CHECK( tau::get(i).is_input_variable() );
		CHECK( !tau::get(i).is_output_variable() );
		CHECK( tau::get(o).is_output_variable() );
		CHECK( !tau::get(o).is_input_variable() );
	}

	TEST_CASE("the quantifiers a replacement brings in canonize after substitute") {
		tref x = tau::build_variable(std::string("x"), tau_type_id<node_t>());
		tref y = tau::build_variable(std::string("y"), tau_type_id<node_t>());
		tref a = x_eq_0("a");
		tref b = x_eq_0("b");
		tref fm = tau::build_wff_and(a, b);
		tref with = tau::build_wff_ex(x, x_eq_0("x"), false);
		tref with2 = tau::build_wff_all(y, x_eq_0("y"), false);
		tref r1 = canonize_quantifier_ids<node_t>(
			tau::get(fm).substitute(a, with));
		CHECK( tau::get(r1).to_str() == "(ex b1 b1 = 0) && b = 0" );
		subtree_map<node_t, tref> changes{ { a, with }, { b, with2 } };
		tref r2 = canonize_quantifier_ids<node_t>(
			tau::get(fm).substitute(changes));
		CHECK( tau::get(r2).to_str() == "(ex b1 b1 = 0) && (all b1 b1 = 0)" );
		subtree_map<node_t, tref> plain{ { a, b } };
		CHECK( tau::get(fm).substitute(plain) == tau::build_wff_and(b, b) );
	}

	TEST_CASE("constants built from a source, an id or a typed pair") {
#ifdef TAU_PACK_HAS_BA_SBF
		auto c = tau::get_ba_constant(std::string("a"), sbf_type<node_t>());
		REQUIRE( c.has_value() );
		CHECK( tau::get(c.value()).to_str() == "{ a }:sbf" );
		const size_t cid = tau::get(c.value()).get_ba_constant_id();
		auto again = tau::get_ba_constant(cid, sbf_type_id<node_t>());
		REQUIRE( again.has_value() );
		CHECK( again.value() == c.value() );
		auto k = tau::get(c.value()).get_ba_constant();
		CHECK( tau::get_ba_constant(std::make_pair(k, sbf_type<node_t>()))
			== c.value() );
		CHECK( tau::get_ba_constant(std::optional<std::pair<
			node_t::constant, tref>>{ std::make_pair(k, sbf_type<node_t>()) })
			== c.value() );
#endif
		CHECK( tau::get_ba_constant(std::optional<std::pair<
			node_t::constant, tref>>{}) == nullptr );
		CHECK( tau::get_ba_constant(size_t(-1), tau_type_id<node_t>())
			.has_error() );
	}

#ifdef TAU_PACK_HAS_BA_SBF
	TEST_CASE("a constant source that does not parse is a parse error") {
		auto c = tau::get_ba_constant(std::string("a &&& b"),
			sbf_type<node_t>());
		CHECK_FALSE( c.has_value() );
		CHECK( c.has_error() );
	}
#endif

	// Every node the store builds is a poll of the limits of the command
	// (global_limits.h). A new right sibling and a new value are built in
	// the base store, not through tau's get: they polled nothing, so a
	// rewrite made of them alone ran on past its limit. Each is run here in
	// a command whose time has passed, with its own build as the next check.
	TEST_CASE("a new right sibling or value polls the limits of the command") {
		tref n = tau::build_var_name(std::string("polled_a"));
		tref r = tau::build_var_name(std::string("polled_b"));
		node_t v(tau::var_name, dict("polled_c"));
		auto reached_by = [](auto&& build) {
			const size_t saved = time_limit_param;
			time_limit_param = 1;
			limit_kind reached = limit_kind::none;
			{
				limits_scope command;
				limits().deadline = limits_state::clock::now();
				limits_countdown = 1;
				try { build(); }
				catch (const limit_reached& e) { reached = e.kind; }
			}
			time_limit_param = saved;
			return reached;
		};
		CHECK( reached_by([&] { (void) tau::get(n, r); }) == limit_kind::time );
		CHECK( reached_by([&] { (void) tau::get(n).replace_value(v); })
			== limit_kind::time );
		// Outside a command the same builds give their nodes.
		tref sib = tau::get(n, r);
		REQUIRE( sib != nullptr );
		CHECK( tau::get(sib).get_string() == "polled_a" );
		CHECK( tau::get(sib).right_sibling() == r );
		tref nv = tau::get(n).replace_value(v);
		REQUIRE( nv != nullptr );
		CHECK( tau::get(nv).get_string() == "polled_c" );
	}
}

// ── tree<node> builder wrappers ─────────────────────────────────────────────
TEST_SUITE("tree builder wrappers") {

	TEST_CASE("constant trees") {
		CHECK( tau::get_F().equals_F() );
		CHECK( tau::get_T().equals_T() );
		CHECK( tau::get_F_trimmed().is(tau::wff_f) );
		CHECK( tau::get_T_trimmed().is(tau::wff_t) );
		const size_t ty = tau_type_id<node_t>();
		CHECK( tau::get_0_trimmed(ty).is(tau::bf_f) );
		CHECK( tau::get_1_trimmed(ty).is(tau::bf_t) );
		CHECK( tau::get(tau::build_bf_t_type(ty)).equals_1() );
	}

	TEST_CASE("past and weak temporal connectives") {
		tref a = x_eq_0("a");
		tref b = x_eq_0("b");
		CHECK( tau::get(tau::build_wff_weak_until(a, b)).to_str() == "a = 0 W b = 0" );
		CHECK( tau::get(tau::build_wff_since(a, b)).to_str() == "a = 0 S b = 0" );
		CHECK( tau::get(tau::build_wff_trigger(a, b)).to_str() == "a = 0 T b = 0" );
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("bitvector arithmetic builders") {
		const size_t ty = bv8_type_id<node_t>();
		tref x = tau::build_bf_variable(std::string("x"), ty);
		tref y = tau::build_bf_variable(std::string("y"), ty);
		CHECK( tau::get(tau::build_bf_shl(x, y)).to_str() == "x<<y" );
		CHECK( tau::get(tau::build_bf_shr(x, y)).to_str() == "x>>y" );
		CHECK( tau::get(tau::build_bf_add(x, y)).to_str() == "x+y" );
		CHECK( tau::get(tau::build_bf_sub(x, y)).to_str() == "x-y" );
		CHECK( tau::get(tau::build_bf_mul(x, y)).to_str() == "x*y" );
		CHECK( tau::get(tau::build_bf_div(x, y)).to_str() == "x/y" );
		CHECK( tau::get(tau::build_bf_mod(x, y)).to_str() == "x%y" );
		CHECK( tau::get(tau::build_bf_min(x, y)).to_str() == "min(x, y)" );
		CHECK( tau::get(tau::build_bf_max(x, y)).to_str() == "max(x, y)" );
		tref c = bv_constant<node_t>(8, 5);
		const auto k = tau::get(c).get_ba_constant();
		CHECK( tau::build_ba_constant(k, ty) == c );
		tref bc = tau::build_bf_ba_constant(k, ty);
		CHECK( tau::get(bc).is(tau::bf) );
		CHECK( tau::get(bc)[0].get() == c );
	}
#endif

	TEST_CASE("variable builders") {
		const size_t ty = tau_type_id<node_t>();
		tref vn = tau::build_var_name(dict("v"));
		CHECK( vn == tau::build_var_name(std::string("v")) );
		CHECK( tau::build_variable(vn, ty)
			== tau::build_variable(std::string("v"), ty) );
		CHECK( tau::build_bf_variable(vn, ty)
			== tau::build_bf_variable(std::string("v"), ty) );
		const fresh_name_scope<node_t> names;
		tref f1 = tau::build_variable(ty);
		tref f2 = tau::build_variable(ty);
		CHECK( f1 != f2 );
		CHECK( get_var_name<node_t>(f1).starts_with("_X") );
		tref bf = tau::build_bf_variable(ty);
		CHECK( tau::get(bf).is(tau::bf) );
		CHECK( get_var_name<node_t>(bf).starts_with("_X") );
		tref u = tau::build_bf_uconst("p", "q", ty);
		CHECK( tau::get(u).to_str() == "<p:q>" );
		tref io = tau::build_canonized_io_var("i3");
		CHECK( tau::get(io).is(tau::variable) );
		CHECK( tau::get(io)[0].is(tau::io_var) );
		CHECK( get_var_name<node_t>(io) == "i3" );
	}

	// The names follow from the formulas of the scope alone, not from what
	// was named before.
	TEST_CASE("fresh_name_scope") {
		const size_t ty = tau_type_id<node_t>();
		auto next = [&] {
			return get_var_name<node_t>(tau::build_variable(ty)); };
		{
			const fresh_name_scope<node_t> names;
			CHECK( next() == "_X0" );
			CHECK( next() == "_X1" );
			{
				const fresh_name_scope<node_t> inner;
				CHECK( next() == "_X0" );
			}
			CHECK( next() == "_X2" );
		}
		const fresh_name_scope<node_t> names;
		CHECK( next() == "_X0" );
	}

	TEST_CASE("fresh_name_scope: past the names of its formulas") {
		const size_t ty = tau_type_id<node_t>();
		auto eq0 = [&](const std::string& name) {
			return tau::build_bf_eq_0(tau::build_bf_variable(name, ty)); };
		auto first = [&](const trefs& fms) {
			const fresh_name_scope<node_t> names(fms);
			return get_var_name<node_t>(tau::build_variable(ty));
		};
		CHECK( first({ eq0("_X7") }) == "_X8" );
		CHECK( first({ eq0("_X7"), nullptr, eq0("_X11"), eq0("_X3") })
			== "_X12" );
		// names of other families
		CHECK( first({ eq0("X7"), eq0("_X"), eq0("_X7a"), eq0("7") })
			== "_X0" );
	}

	TEST_CASE("stream builders") {
		const size_t ty = tau_type_id<node_t>();
		auto stream = [](tref v) {
			std::string s = tau::get(v).to_str();
			auto colon = s.find(':');
			return colon == std::string::npos ? s : s.substr(0, colon);
		};
		tref in_n = tau::build_var_name(std::string("in"));
		tref out_n = tau::build_var_name(std::string("out"));
		tref off = tau::get(tau::offset, tau::get_num(2));
		CHECK( stream(tau::build_in_var(in_n, ty)) == "in" );
		CHECK( stream(tau::build_in_var(in_n, off, ty)) == "in[2]" );
		CHECK( stream(tau::build_in_var_at_n(in_n, 4, ty)) == "in[4]" );
		CHECK( stream(tau::build_in_var_at_t(in_n, ty)) == "in[t]" );
		CHECK( stream(tau::build_in_var_at_t_minus(in_n, 1, ty)) == "in[t-1]" );
		CHECK( stream(tau::build_in_var_at_t_minus(std::string("in"), 3, ty)) == "in[t-3]" );
		CHECK( stream(tau::build_out_var(out_n, ty)) == "out" );
		CHECK( stream(tau::build_out_var(out_n, off, ty)) == "out[2]" );
		CHECK( stream(tau::build_out_var_at_n(out_n, 4, ty)) == "out[4]" );
		CHECK( stream(tau::build_out_var_at_t(out_n, ty)) == "out[t]" );
		CHECK( stream(tau::build_out_var_at_t_minus(out_n, 1, ty)) == "out[t-1]" );
		CHECK( stream(tau::build_out_var_at_t_minus(std::string("out"), 3, ty)) == "out[t-3]" );
		CHECK( tau::get(tau::build_in_var(in_n, ty)).is_input_variable() );
		CHECK( tau::get(tau::build_out_var(out_n, ty)).is_output_variable() );
	}

	TEST_CASE("reference builders") {
		const size_t ty = tau_type_id<node_t>();
		CHECK( tau::build_sym(dict("g")) == tau::build_sym(std::string("g")) );
		tref n = tau::build_variable(std::string("n"), untyped_type_id<node_t>());
		tref offs = tau::build_offsets(trefs{ n });
		CHECK( offs == tau::build_offsets(std::string("n")) );
		tref x = tau::build_variable(std::string("x"), ty);
		tref sh = tau::build_shift(x, 2);
		CHECK( tau::get(sh).is(tau::shift) );
		CHECK( tau::get(sh)[1].get_num() == 2 );
		tref args = tau::build_ref_args(strings{ "x", "y" }, ty);
		CHECK( tau::get(args).children_size() == 2 );
		CHECK( args == tau::build_ref_args(trefs{
			tau::build_bf_variable(std::string("x"), ty),
			tau::build_bf_variable(std::string("y"), ty) }) );
		tref r = tau::build_ref(tau::build_sym(std::string("g")),
			trefs{ tau::build_bf_variable(std::string("x"), ty) });
		CHECK( tau::get(r).to_str() == "g(x)" );
	}

	TEST_CASE("build_spec rebuilds a spec from its rr") {
		auto nso_rr = get_nso_rr("g(x) := x = 0. g(y).");
		REQUIRE( nso_rr.has_value() );
		tref spec = tau::build_spec(nso_rr.value());
		REQUIRE( spec != nullptr );
		CHECK( tau::get(spec).is(tau::spec) );
		CHECK( tau::get(spec).to_str() == "g(x) := (x = 0). g(y)." );
	}
}

// ── printers ────────────────────────────────────────────────────────────────
TEST_SUITE("tree printers") {

	static tref raw_tree(const std::string& src,
		typename node_t::type start = tau::spec)
	{
		tau::get_options o; o.parse.start = start; o.reget_with_hooks = false;
		return tau::get(src, o).value_or(nullptr);
	}

	static std::string raw(const char* src,
		typename node_t::type start = tau::spec)
	{
		tref t = raw_tree(src, start);
		return t ? tau::get(t).to_str() : std::string("<parse failed>");
	}

	// The printed form parses back to the same tree.
	static bool round_trips(const char* src,
		typename node_t::type start = tau::spec)
	{
		tref t = raw_tree(src, start);
		if (!t) return false;
		return raw_tree(tau::get(t).to_str(), start) == t;
	}

	// Compare the typed trees before rewriting. Juxtaposition can regroup
	// a product, so compare those factors as in the normal form tests.
	static void copy_result(const std::string& input,
		typename node_t::type start = tau::spec)
	{
		CAPTURE(input);
		const tref original = raw_tree(input, start);
		REQUIRE(original != nullptr);
		// The argument of the function 0 or 1 is not in the text: `0(x)`
		// cannot be typed. The value is the same without it.
		const tref written = with_functions_0_and_1_as_values<node_t>(
			original);
		for (bool all : { false, true }) {
			CAPTURE(all);
			const auto text = [&] {
				print_read_back_types_scope read_back;
				print_all_types_scope show(all);
				return tau::get(original).to_str();
			}();
			CAPTURE(text);
			const tref copy = raw_tree(text, start);
			REQUIRE(copy != nullptr);
			CHECK(matches_tree_mod_and_or(copy, written));
		}
	}

	TEST_CASE("products can spell an operator between two formulas") {
		for (std::string word : { "U", "R", "W", "S", "until", "release",
			"since", "trigger" }) {
			std::string factors;
			for (char c : word) factors += std::string(" & ") + c;
			copy_result("x <= y" + factors + " & z <= w.");
			copy_result("x = y" + factors + " & f(z).");
			copy_result("f(x)" + factors + " & z = w.");
		}
		CHECK(raw("x = y & S & z.") == "x = ySz.");
		CHECK(raw("x <= y & z <= w.") == "x <= yz <= w.");
		copy_result("x <= y & U1 <= z.");
		copy_result("x <= y & u & n & t & i & l1 <= z.");
		copy_result("U <= (fex U U|0) <= y.");
		copy_result("x <= (fall b S & y) <= z.");
		copy_result("f(x) & f & a & l & l & b & a & c & k & g(z) = 0.");
#ifdef TAU_PACK_HAS_BA_SBF
		copy_result("1 <= o1[0]:sbf & S & i1[0]:sbf <= 1.");
		copy_result("all S:sbf x:sbf <= y & S & z <= 1.");
		// a term, which is no specification unless its type is tau
		copy_result("x:sbf ^ y:sbf", tau::bf);
		copy_result("1:sbf", tau::bf);
#endif
	}

	TEST_CASE("a temporal sign and a factor keep their places") {
		for (const auto* src : {
			"F (U & x = y).", "F (U0 = y).", "F (Up(x)).", "F (Uf(x) = y).",
			"(x = z) R (U & x = y).", "(x = z) R (U0 = y).",
			"(x = G & U) R (y = z).", "(x = G & U0) R (y = z).",
			"x = (fall b (Sf(b))).", "(x = (fall b (U & b))) U (y = z).",
			"x <= (fall b (until(b))) <= y.",
			"F (p(x) fallback (x = y && y = z)).",
			"F (u & n & t & i & l & x = y).",
			"(x = z & u & n & t & i & l) R (y = z).",
			"(x = (fex b U)) S (y = z).",
			"(x = z) R (f(x) & S & y = z).",
			"(x = z & S & f(x)) R (y = z).",
			"(x = G & U) T (Sp(x)).",
			"F (until(p(x))).",
			"!(p(x) fallback (ex b (x = b && b = z))).",
			"always (p(x) fallback (x = y || y = z))." })
				copy_result(src);
		// The existing split wins, or the sign cannot continue the term.
		CHECK(raw("F (U2 = y).") == "F U2 = y.");
		CHECK(raw("F (until(x)).") == "F until(x).");
		CHECK(raw("(x = z) U (U & x = y).") == "x = z U Ux = y.");
		CHECK(raw("(x = G & S) R (y = z).") == "x = GS R y = z.");
		CHECK(raw("(x = G & U) T (y = z).") == "x = GU T y = z.");
		CHECK(raw("F (p(x) fallback (x = y)).") == "F p(x) fallback x = y.");
	}

	TEST_CASE("random formulas with names that can be operators keep their tree") {
		std::mt19937 rng(72031);
		auto pick = [&](std::initializer_list<const char*> choices) {
			return std::string(choices.begin()[rng() % choices.size()]);
		};
		auto term = [&] {
			auto a = pick({"U", "R", "S", "W", "G", "H", "O", "x", "y"});
			auto b = pick({"U", "S", "W", "R", "x", "U0", "G1", "S1", "U2"});
			switch (rng() % 5) {
				case 0: return "(" + b + ")";
				case 1: return pick({"Sf", "Uf", "until", "release"}) + "(x)";
				case 2: {
					auto q = pick({"fall", "fex"});
					return "(" + q + " b (" + pick({"Sf(b)", "until(b)",
						"Upward(b)", a.c_str()}) + "))";
				}
				case 3: return "(fall b (" + a + " & b))";
				default: return "(" + a + " & " + b + ")";
			}
		};
		auto atom = [&] {
			switch (rng() % 6) {
				case 0: return pick({"Up(x)", "Sp(x)", "Rp(x)", "Wp(x)", "p(x)"});
				case 1: return "x <= " + term() + " <= y";
				case 2: return "p(x) fallback (x = y " + pick({"&&", "||", "->"})
					+ " y = z)";
				default: {
					auto lhs = term();
					return lhs + " = " + term();
				}
			}
		};
		for (size_t i = 0; i < 4200; ++i) {
			CAPTURE(i);
			auto fm = atom();
			const auto depth = 1 + rng() % 3;
			for (size_t j = 0; j < depth; ++j) {
				if (rng() % 2) fm = pick({"F", "F", "always", "!"}) + " (" + fm + ")";
				else {
					auto other = atom();
					if (rng() % 2) std::swap(fm, other);
					fm = "(" + fm + ") " + pick({"U", "R", "W", "S", "T"})
						+ " (" + other + ")";
				}
			}
			CAPTURE(fm);
			const tref original = raw_tree(fm + ".");
			REQUIRE(original != nullptr);
			const auto text = [&] {
				print_read_back_types_scope read_back;
				return tau::get(original).to_str();
			}();
			CAPTURE(text);
			CHECK(raw_tree(text) == original);
		}
	}

	TEST_CASE("a call after F keeps its name beside a temporal sign") {
		for (std::string name : { "S", "T", "U", "R", "W" })
			for (std::string sign : { "S", "T", "U", "R", "W" })
				copy_result("(F (" + name + "p(x))) " + sign + " (x = 0).");
		copy_result("(F (p(x))) U (x = 0).");
	}

	TEST_CASE("an initial product stays a history entry") {
		copy_result("n & o1[0]:tau = 0", tau::cli);
		copy_result("r & o1[0]:tau = 0", tau::cli);
		copy_result("s & a & t & o1[0]:tau = 0", tau::cli);
	}

	struct restore_charvar {
		bool original = api<node_t>::get_charvar();
		~restore_charvar() { api<node_t>::set_charvar(original); }
	};

	TEST_CASE("a quantifier in an interval can expose part of a long name") {
		restore_charvar restore;
		api<node_t>::set_charvar(false);
		copy_result("x <= (fall b Sy) <= z.");
		copy_result("x <= (fex b untilNext) <= z.");
		copy_result("F (weak_untilNext = y).");
		copy_result("(x = z) S (releaseNext = y).");
		copy_result("x = (fex b (Sf(b))).");
	}

	TEST_CASE("a function in the head of a definition and in its call") {
		restore_charvar restore;
		for (bool charvar : { true, false }) {
			CAPTURE(charvar);
			api<node_t>::set_charvar(charvar);
			copy_result("d(f:bf<sbf>[1->1]) := f(0) = 0. "
				"ex g:bf<sbf>[1->1] d(g).");
			copy_result("d(x:sbf, f:bf<sbf>[2->1]) := f(x, 0) = x. "
				"all y:sbf ex g:bf<sbf>[2->1] (d(y, g) && g(y, y) = 0).");
			copy_result("d(f:sbf[1]) := f(0) = 0. all g:sbf[1] d(g).");
			copy_result("d(f:bf<bv[8]>[1->1], g:bf<sbf>[1->1]) := "
				"f({3}:bv[8]) = 0 && g(0) = 1. ex f:bf<bv[8]>[1->1] "
				"ex g:bf<sbf>[1->1] d(f, g).");
			copy_result("d(f:bf<bf<sbf>[1->1]>[1->1]) := (f(0))(1) = 0. "
				"ex g:bf<bf<sbf>[1->1]>[1->1] d(g).");
			// the body does not apply it, the head alone says that it is one
			copy_result("d(f:bf<sbf>[1->1]) := e(f). "
				"ex g:bf<sbf>[1->1] d(g).");
			// the f after the definition is not the one of its head
			copy_result("d(f:bf<sbf>[1->1]) := f(0) = 1. "
				"f:bf<sbf>[1->1](0) = 0.");
		}
		api<node_t>::set_charvar(false);
		copy_result("both(first:bf<sbf>[1->1], second:bf<sbf>[1->1]) := "
			"first(0) = second(1). ex left:bf<sbf>[1->1] both(left, left).");
	}

	TEST_CASE("a binder list belongs to its immediate body") {
		for (std::string q : { "fex", "fall" }) {
			copy_result("g(" + q + " x " + q + " y x & y) = 0.");
			copy_result("g(z, " + q + " x " + q + " y x & y, w) = 0.");
			copy_result("(" + q + " x f(" + q + " y y & x)) = 0.");
		}
		copy_result("ex x (p(x) fallback (ex y y = x)).");
	}

	TEST_CASE("a temporal operator stays outside a fixpoint fallback") {
		CHECK(raw("(p() fallback first) U T.") == "p() fallback first U T.");
		for (std::string end : { "first", "last" })
			for (std::string op : { "U", "R", "W", "S", "T" })
				copy_result("p[0]() := T. p[n]() := p[n-1](). (p() fallback "
					+ end + ") " + op + " (z = 0).");
	}

	TEST_CASE("comparisons and connectives the hooks would rewrite") {
		for (const char* src : { "x <= y.", "x !<= y.", "x > y.", "x !> y.",
			"x >= y.", "x !>= y.", "x <= y <= z.", "x = 0 -> y = 0.",
			"x = 0 <-> y = 0." })
		{
			const std::string input = src;
			CAPTURE(input);
			CHECK( raw(src) == src );
			CHECK( round_trips(src) );
		}
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("bitvector operators") {
		CHECK( raw("x:bv[8] / y = 0.") == "x/y = 0." );
		CHECK( raw("x:bv[8] % y = 0.") == "x%y = 0." );
		CHECK( raw("x:bv[8] << y = 0.") == "x<<y = 0." );
		CHECK( raw("x:bv[8] >> y = 0.") == "x>>y = 0." );
	}
#endif

	TEST_CASE("functional quantifiers and constraints") {
		CHECK( raw("(fall x, y xy) = 0.") == "fall b2, b1 b2 b1 = 0." );
		CHECK( raw("(fex x xy) = 0.") == "fex b1 b1 y = 0." );
		for (const char* src : { "[n != 2].", "[n >= 2].", "[n > 2].",
			"[n <= 2].", "[n < 2]." })
		{
			const std::string input = src;
			CAPTURE(input);
			CHECK( raw(src) == src );
		}
	}

	TEST_CASE("references with a fixpoint fallback") {
		for (const char* src : {
			"g[n](x) := g[n-1](x). g[0](x) := T. g(x) fallback first.",
			"g[n](x) := g[n-1](x). g[0](x) := T. g(x) fallback last." })
		{
			const std::string input = src;
			CAPTURE(input);
			CHECK( raw(src) == src );
			CHECK( round_trips(src) );
		}
	}

	TEST_CASE("repl commands") {
		CHECK( raw("nnf %-1", tau::cli) == "nnf %-1" );
		CHECK( raw("mnf %2", tau::cli) == "mnf %2" );
		CHECK( raw("dnf x = 0. cnf x = 0", tau::cli) == "dnf x = 0. cnf x = 0" );
		CHECK( raw("defs. defs 1", tau::cli) == "defs . defs 1" );
		CHECK( raw("history. history %1", tau::cli) == "history . history %1" );
		CHECK( raw("quit. version. clear. help", tau::cli)
			== "quit . version . clear . help " );
		for (const char* src : { "nnf %-1", "mnf %2", "dnf x = 0. cnf x = 0",
			"defs. defs 1", "history. history %1",
			"quit. version. clear. help", "get", "toggle charvar",
			"valid x = 0. sat x = 0",
			"unsat x = 0. run x = 0. normalize x = 0. solve x = 0" })
		{
			const std::string input = src;
			CAPTURE(input);
			CHECK( round_trips(src, tau::cli) );
		}
	}

	TEST_CASE("repl commands with separators print back to themselves") {
		for (const char* src : { "onf x x = 0", "set charvar off",
			"instantiate x = 0 [x / 0]", "substitute x = 0 [x / y]",
			"instantiate x = 0 [x / 0, y / 1] [z / 0]",
			"substitute x = 0 [x / y, y / x] [z / 0]",
			"x = 0 ? y = 0 : z = 0", "x = 0" })
		{
			const std::string input = src, printed = raw(src, tau::cli);
			CAPTURE(input);
			CAPTURE(printed);
			CHECK( round_trips(src, tau::cli) );
		}
		CHECK( raw("set charvar off", tau::cli) == "set charvar off" );
		CHECK( raw("onf x x = 0", tau::cli) == "onf x x = 0" );
		CHECK( raw("x = 0 ? y = 0 : z = 0", tau::cli)
			== "x = 0 ? y = 0 : z = 0" );
	}

	TEST_CASE("bound-variable names start past the largest b<n> in the formula") {
		CHECK( raw("all x b3x = 0.") == "all b4 b3 b4 = 0." );
		CHECK( raw("all x bxx = 0.") == "all b1 bb1 b1 = 0." );
		// a name too long for int_t saturates the fresh id
		CHECK( raw("all x b99999999999999999999x = 0.")
			== "all b2147483647 b99999999999999999999 b2147483647 = 0." );
	}

	TEST_CASE("highlighting and indenting decorate the output") {
		tref t = raw_tree("all x x = 0 && (y = 0 || z = 0).");
		REQUIRE( t != nullptr );
		const std::string plain = tau::get(t).to_str();
		// tau_init turns the program's one colour switch off
		const bool colors_were = idni::TC.enabled;
		idni::TC.set(true);
		pretty_printer_highlighting = true;
		const std::string hl = tau::get(t).to_str();
		pretty_printer_highlighting = false;
		idni::TC.set(colors_were);
		pretty_printer_indenting = true;
		const std::string ind = tau::get(t).to_str();
		pretty_printer_indenting = false;
		CHECK( plain == "all b1 b1 = 0 && (y = 0 || z = 0)." );
		CHECK( hl.find("\033[") != std::string::npos );
		CHECK( ind == "all b1 b1 = 0 && (\n\t\ty = 0 || z = 0)\n\t." );
		CHECK( tau::get(t).to_str() == plain );
	}

	TEST_CASE("a ba_constant node with an id outside the pool prints INVALID") {
		std::stringstream ss;
		ss << node_t::ba_constant(size_t(1) << 30, tau_type_id<node_t>());
		CHECK( ss.str().find("{ INVALID }") != std::string::npos );
	}

	// Two such nodes hash alike, as a default constant, and stay distinct.
	TEST_CASE("ba_constant nodes with ids outside the pool hash and compare") {
		auto a = node_t::ba_constant(size_t(1) << 30, tau_type_id<node_t>());
		auto b = node_t::ba_constant((size_t(1) << 30) + 1, tau_type_id<node_t>());
		CHECK( a.hash == b.hash );
		CHECK( a != b );
	}

	TEST_CASE("io_context lists remapped streams") {
		io_context<node_t> ctx;
		ctx.input_remaps.emplace("i1", nullptr);
		ctx.output_remaps.emplace("o1", nullptr);
		std::stringstream ss;
		ss << ctx;
		CHECK( ss.str().find("IO variables:    none\n") != std::string::npos );
		CHECK( ss.str().find("Input remaps:  i1\n") != std::string::npos );
		CHECK( ss.str().find("Output remaps: o1\n") != std::string::npos );
	}

	TEST_CASE("dump renders rules and recurrence relations") {
		auto nso_rr = get_nso_rr("g(x) := x = 0. g(y).");
		REQUIRE( nso_rr.has_value() );
		const auto& rr_ = nso_rr.value();
		REQUIRE( rr_.rec_relations.size() == 1 );
		std::string one = dump_to_str<node_t>(rr_.rec_relations[0]);
		std::string all = dump_to_str<node_t>(rr_.rec_relations);
		std::string whole = dump_to_str<node_t>(rr_);
		CHECK( one == all );
		CHECK( whole.starts_with(all) );
		CHECK( whole.size() > all.size() );
		CHECK( one.find(" := ") != std::string::npos );
		std::stringstream ss;
		auto* old = std::cout.rdbuf(ss.rdbuf());
		const tau& m = tau::get(rr_.main).dump();
		std::cout.rdbuf(old);
		CHECK( &m == &tau::get(rr_.main) );
		CHECK( ss.str() == tau::get(rr_.main).dump_to_str() );
	}
}

// Last in the file: the sweep reaches every cache.
TEST_SUITE("free variables across a garbage collection") {

	// The answer of get_free_vars is cached, and its variables are stored
	// without right siblings. The k of f[k-1] has the shift beside it, so
	// its stored copy is a node only the cache holds. A sweep freed that
	// node while the entry of the live formula stayed, until the cached
	// value named its nodes to the collector.
	TEST_CASE("the cached free variables of a live formula outlive a sweep") {
		for (const char* src : { "f[k-1](x) = 0", "g[k-1](x)" }) {
			const htref fm = tau::geth(parse_wff_or_fail(src));
			REQUIRE( get_free_vars<node_t>(fm->get()).size() == 2 );
			// A sweep leaves every node it kept in its argument; the
			// sizes agree when it ran.
			std::unordered_set<tref> kept;
			tau_term_bdd<node_t>::collect_live_refs(kept);
			tau::gc(kept);
			REQUIRE( kept.size() == tau::m_size() );
			// pointers are compared, no node is read
			const trefs* cached = cached_free_vars<node_t>(fm->get());
			if (cached) for (tref v : *cached) CHECK( kept.contains(v) );
			const trefs& again = get_free_vars<node_t>(fm->get());
			CHECK( again.size() == 2 );
			for (tref v : again) CHECK( kept.contains(v) );
		}
	}
}
