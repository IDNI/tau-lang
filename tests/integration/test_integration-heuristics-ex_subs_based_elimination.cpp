// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "parser_helper.h"

#include "heuristics/ex_subs_based_elimination.h"


TEST_SUITE("ex_subs_based_elimination") {

	TEST_CASE("simple case subs applied (y1)") {
		const char* sample =
			"x = a && y = b";
		auto var = build_variable<node_t>("x", tau_type_id<node_t>()); // tau typed variable 'x'
		tref ex_clause = tau::get(sample, parse_opts_wff).value_or(nullptr);
		tref result = ex_subs_based_elimination<node_t>(var, ex_clause);
		CHECK( result != ex_clause );
	}

	TEST_CASE("simple case subs applied (y2)") {
		const char* sample =
			"(x = a || x = c) && x = b";
		auto var = build_variable<node_t>("x", tau_type_id<node_t>()); // tau typed variable 'x'
		tref ex_clause = tau::get(sample, parse_opts_wff).value_or(nullptr);
		tref result = ex_subs_based_elimination<node_t>(var, ex_clause);
		CHECK( result != ex_clause );
	}

	TEST_CASE("simple case no subs applied (y1)") {
		const char* sample =
			"x & a = 0 && y = b";
		auto var = build_variable<node_t>("x", tau_type_id<node_t>()); // tau typed variable 'x'
		tref ex_clause = tau::get(sample, parse_opts_wff).value_or(nullptr);
		tref result = ex_subs_based_elimination<node_t>(var, ex_clause);
		CHECK( result == ex_clause );
	}

	TEST_CASE("simple case no subs applied (y2)") {
		const char* sample =
			"(x = a || x = c) && x & b = 1";
		auto var = build_variable<node_t>("x", tau_type_id<node_t>()); // tau typed variable 'x'
		tref ex_clause = tau::get(sample, parse_opts_wff).value_or(nullptr);
		tref result = ex_subs_based_elimination<node_t>(var, ex_clause);
		CHECK( result == ex_clause );
	}

	TEST_CASE("simple case neg no subs applied (y2)") {
		const char* sample =
			"x' & b = 1";
		auto var = build_variable<node_t>("x", tau_type_id<node_t>()); // tau typed variable 'x'
		tref ex_clause = tau::get(sample, parse_opts_wff).value_or(nullptr);
		tref result = ex_subs_based_elimination<node_t>(var, ex_clause);
		CHECK( result == ex_clause );
	}

	TEST_CASE("occurs check: no subs when candidate contains var") {
		// x = x|y is not a valid substitution for x (x occurs in x|y);
		// substituting would leak the bound variable free
		const char* sample =
			"x = x | y && y = b";
		auto var = build_variable<node_t>("x", tau_type_id<node_t>()); // tau typed variable 'x'
		tref ex_clause = tau::get(sample, parse_opts_wff).value_or(nullptr);
		tref result = ex_subs_based_elimination<node_t>(var, ex_clause);
		CHECK( result == ex_clause );
	}

	TEST_CASE("occurs check: self-referential eq skipped, valid eq used") {
		// ex x (x = x|y && x = 0) ≡ y = 0: the candidate x|y must be
		// rejected but x = 0 is a valid substitution, so the result
		// must not contain x anymore
		const char* sample =
			"x = x | y && x = 0";
		auto var = build_variable<node_t>("x", tau_type_id<node_t>()); // tau typed variable 'x'
		tref ex_clause = tau::get(sample, parse_opts_wff).value_or(nullptr);
		tref result = ex_subs_based_elimination<node_t>(var, ex_clause);
		CHECK( result != ex_clause );
		CHECK( !contains<node_t>(result, var) );
	}

	TEST_CASE("occurs check: trivial self equation ignored") {
		const char* sample =
			"x = x && y = b";
		auto var = build_variable<node_t>("x", tau_type_id<node_t>()); // tau typed variable 'x'
		tref ex_clause = tau::get(sample, parse_opts_wff).value_or(nullptr);
		tref result = ex_subs_based_elimination<node_t>(var, ex_clause);
		CHECK( result == ex_clause );
	}

	TEST_CASE("capture check: no subs when term var is re-bound by inner quantifier") {
		// x = y && ex y (x & y = 0): substituting x := y inside the inner
		// 'ex y' scope would capture y, so the substitution must be
		// rejected entirely. The clause is built programmatically with
		// calculate_quant_id = false because both the parser and the
		// default builders alpha-rename bound variables; the eliminators,
		// however, can produce such repeated-name shapes internally
		auto var = build_variable<node_t>("x", tau_type_id<node_t>()); // tau typed variable 'x'
		auto y = build_variable<node_t>("y", tau_type_id<node_t>());
		auto bx = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		auto by = build_bf_variable<node_t>("y", tau_type_id<node_t>());
		tref eq = build_bf_eq<node_t>(bx, by);
		tref inner = build_bf_eq_0<node_t>(build_bf_and<node_t>(bx, by));
		tref ex_clause = build_wff_and<node_t>(eq,
			build_wff_ex<node_t>(y, inner, false));
		tref result = ex_subs_based_elimination<node_t>(var, ex_clause);
		CHECK( result == ex_clause );
	}

	TEST_CASE("shadowing: an inner binder of the eliminated variable is kept") {
		// x = y && ex x (x & z = 0): the inner x is another variable, so
		// x := y applies to the first conjunct only. Built with
		// calculate_quant_id = false, as above, so the binders share
		// their name.
		auto var = build_variable<node_t>("x", tau_type_id<node_t>()); // tau typed variable 'x'
		auto inner_x = build_variable<node_t>("x", tau_type_id<node_t>());
		auto bx = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		auto by = build_bf_variable<node_t>("y", tau_type_id<node_t>());
		auto bz = build_bf_variable<node_t>("z", tau_type_id<node_t>());
		tref eq = build_bf_eq<node_t>(bx, by);
		tref inner = build_wff_ex<node_t>(inner_x,
			build_bf_eq_0<node_t>(build_bf_and<node_t>(bx, bz)), false);
		tref ex_clause = build_wff_and<node_t>(eq, inner);
		tref result = ex_subs_based_elimination<node_t>(var, ex_clause);
		CHECK( result != ex_clause );
		CHECK( tau::subtree_equals(result, inner) );
	}

	TEST_CASE("capture check: subs applied when inner binder is distinct from term vars") {
		// same shape but the inner quantifier binds z, not y, so x := y
		// is capture-free and must be applied
		auto var = build_variable<node_t>("x", tau_type_id<node_t>()); // tau typed variable 'x'
		auto z = build_variable<node_t>("z", tau_type_id<node_t>());
		auto bx = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		auto by = build_bf_variable<node_t>("y", tau_type_id<node_t>());
		auto bz = build_bf_variable<node_t>("z", tau_type_id<node_t>());
		tref eq = build_bf_eq<node_t>(bx, by);
		tref inner = build_bf_eq_0<node_t>(build_bf_and<node_t>(bx, bz));
		tref ex_clause = build_wff_and<node_t>(eq,
			build_wff_ex<node_t>(z, inner, false));
		tref result = ex_subs_based_elimination<node_t>(var, ex_clause);
		CHECK( result != ex_clause );
		CHECK( !contains<node_t>(result, var) );
	}

	// The whole-formula driver used to decline any scope holding a wff_or
	// *anywhere*, so a witness sitting in a plain top-level conjunct was
	// ignored as soon as some unrelated conjunct was a disjunction -- exactly
	// the shape nested conditionals produce. The quantifier then survived into
	// the Boole-decomposition stage, which is exponential in the atom count,
	// and `run` on such a spec never finished.
	TEST_CASE("driver: subs applied through a scope holding disjunctions") {
		tref fm = tau::get("ex x (x = a && (y = 0 || z = 0))", parse_opts_wff).value_or(nullptr);
		REQUIRE( fm != nullptr );
		tref result = ex_subs_based_elimination<node_t>(fm);
		CHECK( result != fm );
		CHECK( tau::get(result).find_top(is_quantifier<node_t>) == nullptr );
	}

	// The complement of the case above: when the only equation for the bound
	// variable sits *under* a disjunction it is not a witness for the whole
	// clause, so nothing may be substituted. `preorder`'s traversal stopping
	// at wff_or is what enforces this, which is why the driver does not need
	// to test for disjunctions itself.
	TEST_CASE("driver: no subs when the only equation is under a disjunction") {
		tref fm = tau::get("ex x ((x = a || x = b) && y = 0)", parse_opts_wff).value_or(nullptr);
		REQUIRE( fm != nullptr );
		CHECK( ex_subs_based_elimination<node_t>(fm) == fm );
	}

	// An io variable built without an offset (the two-argument
	// build_in_var and build_out_var) has its name as its only child. The
	// witness check asked is_io_initial for its offset, a child that is not
	// there, also when the scope holds no temporal operator. Such a term
	// names no step, so it counts as a read at a relative time: a witness
	// where the variable stays at the current step, none under a temporal
	// operator.
	TEST_CASE("witness check: an io variable without an offset") {
		auto var = build_variable<node_t>("x", tau_type_id<node_t>()); // tau typed variable 'x'
		auto bx = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		auto by = build_bf_variable<node_t>("y", tau_type_id<node_t>());
		for (tref v : { build_out_var<node_t>(build_var_name<node_t>("o1"),
				tau_type_id<node_t>()),
			build_in_var<node_t>(build_var_name<node_t>("i1"),
				tau_type_id<node_t>()) })
		{
			CHECK( reads_stream_at_relative_time<node_t>(v) );
			tref eq = build_bf_eq<node_t>(bx, v);
			tref reader = build_bf_eq<node_t>(by, bx);
			// ex x (x = v && y = x)
			tref ex_clause = build_wff_and<node_t>(eq, reader);
			CHECK( !moves_witness_out_of_context<node_t>(var, v, ex_clause) );
			tref result = ex_subs_based_elimination<node_t>(var, ex_clause);
			CHECK( result != ex_clause );
			CHECK( !contains<node_t>(result, var) );
			// ex x (x = v && G(y = x))
			tref under = build_wff_and<node_t>(eq,
				build_wff_always<node_t>(reader));
			CHECK( moves_witness_out_of_context<node_t>(var, v, under) );
			CHECK( ex_subs_based_elimination<node_t>(var, under) == under );
		}
	}

	// What a witness holds decides the operators it may be moved under: one
	// that reads no stream goes under a path quantifier, a stream at a fixed
	// step only under the temporal operators of one path, and a stream at a
	// relative time under none. Nothing goes under a semantic negation.
	TEST_CASE("witness check: by what the witness holds and where the variable occurs") {
		auto var = build_variable<node_t>("x", tau_type_id<node_t>()); // tau typed variable 'x'
		auto bx = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		tref atom = build_bf_eq<node_t>(
			build_bf_variable<node_t>("z", tau_type_id<node_t>()), bx);
		tref constant = tau::_1(tau_type_id<node_t>());
		tref variable = build_bf_variable<node_t>("y", tau_type_id<node_t>());
		tref fixed = build_out_var_at_n<node_t>("o1", 0, tau_type_id<node_t>());
		tref relative = build_out_var_at_t<node_t>(
			build_var_name<node_t>("o1"), tau_type_id<node_t>(), "t");
		tref plain = atom;
		tref under_g = build_wff_always<node_t>(atom);
		tref under_a = build_wff_A<node_t>(atom);
		tref under_e = build_wff_E<node_t>(atom);
		tref under_neg = build_wff_semantic_neg<node_t>(atom);
		// a path quantifier or a semantic negation below a temporal operator
		tref under_g_a = build_wff_always<node_t>(build_wff_or<node_t>(
			build_bf_eq<node_t>(variable, constant), under_a));
		auto moves = [&](tref witness, tref scope) {
			return moves_witness_out_of_context<node_t>(var, witness, scope);
		};
		for (tref witness : { constant, variable }) {
			for (tref scope : { plain, under_g, under_a, under_e,
					under_g_a })
				CHECK( !moves(witness, scope) );
			CHECK( moves(witness, under_neg) );
		}
		for (tref scope : { plain, under_g })
			CHECK( !moves(fixed, scope) );
		for (tref scope : { under_a, under_e, under_neg, under_g_a })
			CHECK( moves(fixed, scope) );
		CHECK( !moves(relative, plain) );
		for (tref scope : { under_g, under_a, under_e, under_neg, under_g_a })
			CHECK( moves(relative, scope) );
		// A reference has no body here, and its definition may be given
		// later as a read at the current step (`k() := o1[t]`): it counts
		// as a stream at a relative time, with or without an argument.
		for (const char* sample : { "z:tau = k():tau", "z:tau = k(y:tau):tau" }) {
			tref eq = tau::get(sample, parse_opts_wff).value_or(nullptr);
			REQUIRE( eq != nullptr );
			tref reference = tau::get(eq).find_top(is<node_t, tau::bf_ref>);
			REQUIRE( reference != nullptr );
			CHECK( !moves(reference, plain) );
			for (tref scope : { under_g, under_a, under_e, under_neg,
					under_g_a })
				CHECK( moves(reference, scope) );
		}
		// where the variable does not occur under the operator, nothing moves
		tref beside = build_wff_and<node_t>(atom, build_wff_A<node_t>(
			build_bf_eq<node_t>(variable, constant)));
		CHECK( !moves(fixed, beside) );
		CHECK( !moves(relative, beside) );
	}
}
