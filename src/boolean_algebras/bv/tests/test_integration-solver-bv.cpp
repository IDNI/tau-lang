// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "parser_helper.h"

#include "boolean_algebras/bv/bv_ba.h"

// GitHub #121: a conjunction of pure bitvector equalities. `var = constant`
// conjuncts are read off before the route is chosen, and the lgrs route is
// left above `lgrs_max_vars` distinct variables.
TEST_SUITE("solve: pure bitvector equalities") {

	static tref parse_form(const std::string& src) {
		return get_nso_rr<node_t>(tau::get(src).value_or(nullptr)).value().main->get();
	}

	static solver_options bv8_options() {
		tref type = ba_types<node_t>::type_tree(bv_type_id<node_t>(8)).value();
		return { .splitter_one = node_t::ba::splitter_one(type),
			.mode = solver_mode::general };
	}

	// The solution substituted into the formula normalizes to T.
	static bool solves(tref form, const solution<node_t>& sol) {
		tref inst = rewriter::replace<node_t>(form, sol);
		auto r = normalizer<node_t>(inst);
		return r.has_value() && tau::get(r.value()).equals_T();
	}

	// A free capture that bitvector comparisons read is bound by an
	// existential quantifier over the conjuncts that read it alone: the
	// conjuncts that read no capture stay conjuncts of the formula, which
	// the solver can split into parts that share no variable.
	TEST_CASE("a bound capture quantifies only the conjuncts that read it") {
		// a specification does not parse a free capture: w is put in its
		// place, then replaced by the capture $a
		tref form = parse_form("x:bv[8] < { 9 }:bv[8] && y:bv[8] > { 3 }:bv[8] && z:bv[8] < w:bv[8].");
		tref w = nullptr;
		for (tref v : get_free_vars<node_t>(form))
			if (tau::get(v).to_str().starts_with("w")) w = v;
		REQUIRE( w );
		form = rewriter::replace<node_t>(form, w, tau::get(tau::capture, "a"));
		REQUIRE( get_free_vars<node_t>(form).size() == 4 );
		auto binding = bind_solve_captures<node_t>(form);
		REQUIRE( binding.has_value() );
		tref bound = binding.value();
		REQUIRE( bound );
		CHECK( get_free_vars<node_t>(bound).size() == 3 );
		// x < 9 and y > 3 stay conjuncts, beside the quantified z < $a
		const trefs conjs = get_cnf_wff_clauses<node_t>(bound);
		CHECK( conjs.size() == 3 );
		size_t quantified = 0;
		for (tref c : conjs)
			if (tau::get(c).find_top(is_logical_or_functional_quant<node_t>)) {
				++quantified;
				CHECK( get_free_vars<node_t>(c).size() == 1 );
			}
		CHECK( quantified == 1 );
	}

	TEST_CASE("twelve variables assigned constants") {
		std::string src;
		for (int i = 0; i < 12; ++i)
			src += (i ? " && " : "") + std::string("o") + std::to_string(i)
				+ ":bv[8] = { " + std::to_string(i + 1) + " }:bv[8]";
		tref form = parse_form(src + ".");
		auto sol = solve<node_t>(form, bv8_options());
		REQUIRE( sol.has_value() );
		CHECK( sol.value().size() == 12 );
		for (const auto& [var, value] : sol.value())
			CHECK( tau::get(value)[0].is_ba_constant() );
		CHECK( solves(form, sol.value()) );
	}

	TEST_CASE("a constant read off into the equations that read it") {
		tref form = parse_form("o0:bv[8] = { 1 }:bv[8] && o1:bv[8] = o0:bv[8] + { 1 }:bv[8] && o2:bv[8] = o1:bv[8] | { 4 }:bv[8].");
		auto sol = solve<node_t>(form, bv8_options());
		REQUIRE( sol.has_value() );
		CHECK( sol.value().size() == 3 );
		CHECK( solves(form, sol.value()) );
	}

	TEST_CASE("two constants for one variable refute the clause") {
		tref form = parse_form("o0:bv[8] = { 1 }:bv[8] && o1:bv[8] = { 2 }:bv[8] && o0:bv[8] = { 2 }:bv[8].");
		auto sol = solve<node_t>(form, bv8_options());
		CHECK( !sol.has_value() );
	}

	TEST_CASE("the same constant twice is one assignment") {
		tref form = parse_form("o0:bv[8] = { 1 }:bv[8] && o0:bv[8] = { 1 }:bv[8] && o1:bv[8] = o0:bv[8].");
		auto sol = solve<node_t>(form, bv8_options());
		REQUIRE( sol.has_value() );
		CHECK( solves(form, sol.value()) );
	}

	// GitHub #136: a pure-equality partition gets constants, not a
	// reproductive solution such as x := x|y that no caller can commit.
	static bool ground(const solution<node_t>& sol) {
		for (const auto& [var, value] : sol)
			if (tau::get(value).find_top(is_child<node_t, tau::variable>))
				return false;
		return true;
	}

	TEST_CASE("equal variables get ground values") {
		tref form = parse_form("x:bv[8] = y:bv[8].");
		auto sol = solve<node_t>(form, bv8_options());
		REQUIRE( sol.has_value() );
		CHECK( sol.value().size() == 2 );
		CHECK( ground(sol.value()) );
		CHECK( solves(form, sol.value()) );
	}

	TEST_CASE("equal variables get ground values in minimum mode") {
		tref form = parse_form("x:bv[8] = y:bv[8] && y:bv[8] = z:bv[8].");
		solver_options op = bv8_options();
		op.mode = solver_mode::minimum;
		auto sol = solve<node_t>(form, op);
		REQUIRE( sol.has_value() );
		CHECK( sol.value().size() == 3 );
		CHECK( ground(sol.value()) );
		CHECK( solves(form, sol.value()) );
	}

	TEST_CASE("above the lgrs cap the pack solver answers") {
		const size_t saved = lgrs_max_vars;
		lgrs_max_vars = 1;
		tref form = parse_form("o0:bv[8] = o1:bv[8] && o1:bv[8] = o2:bv[8] && o2:bv[8] != { 0 }:bv[8].");
		auto sol = solve<node_t>(form, bv8_options());
		lgrs_max_vars = saved;
		REQUIRE( sol.has_value() );
		CHECK( solves(form, sol.value()) );
	}
}

TEST_SUITE("cvc5_solve simple") {

	// The model substituted into the formula normalizes to T.
	static bool satisfies(tref form, const solution<node_t>& sol) {
		tref inst = rewriter::replace<node_t>(form, sol);
		auto r = normalizer<node_t>(inst);
		return r.has_value() && tau::get(r.value()).equals_T();
	}

	// A formula the translator does not read says nothing about its
	// models: the answer is an error, never that there is no model.
	TEST_CASE("an untranslated formula gives an error, not no solution") {
		auto src = tau::get("x:bv[4] < f(x)", parse_opts_wff_no_hooks);
		REQUIRE( src.has_value() );
		REQUIRE( src.value() );
		auto s = solve_bv<node_t>(src.value());
		CHECK( !s.has_value() );
		CHECK( report_has_code(s.report(), code::unsupported_operation) );
		CHECK( !report_has_code(s.report(), code::unsat) );
	}

	// A deadline must not change the values. In particular a child
	// returning bits must preserve leading zeroes and field boundaries.
	TEST_CASE("a timed model keeps each variable's own width") {
		tref f = tau::get("x:bv[7] = {3}:bv[7] && y:bv[80] = "
			"{18446744073709551617}:bv[80]", parse_opts_wff_no_hooks)
			.value_or(nullptr);
		REQUIRE(f);
		limits_scope command(std::chrono::steady_clock::now() + std::chrono::seconds(30));
		auto found = solve_bv<node_t>(f);
		REQUIRE(found.has_value());
		REQUIRE(found.value().has_value());
		CHECK(found.value()->size() == 2);
		CHECK(satisfies(f, *found.value()));
	}

	TEST_CASE("under a command limit a model is found and none is made up") {
		// restored also when a REQUIRE below leaves the case
		struct time_limit_set {
			size_t saved = std::exchange(time_limit_param, 3600);
			~time_limit_set() { time_limit_param = saved; }
		} limit;
		auto factors = [](const char* hi) {
			return tau::get(std::string("x:bv[8] * y:bv[8] = { 143 }:bv[8]"
				" && x:bv[8] > { 1 }:bv[8] && y:bv[8] > { 1 }:bv[8]"
				" && x:bv[8] < { ") + hi + " }:bv[8] && y:bv[8] < { "
				+ hi + " }:bv[8]", parse_opts_wff_no_hooks)
				.value_or(nullptr);
		};
		tref sat = factors("16"), unsat = factors("11");
		REQUIRE( sat );
		REQUIRE( unsat );
		{
			limits_scope command;
			REQUIRE( limits_bound() );
			auto found = solve_bv<node_t>(sat);
			REQUIRE( found.has_value() );
			REQUIRE( found.value().has_value() );
			CHECK( satisfies(sat, found.value().value()) );
			// control: a formula with no model keeps its answer
			auto none = solve_bv<node_t>(unsat);
			REQUIRE( none.has_value() );
			CHECK( !none.value().has_value() );
			CHECK( time_budget_exhausted().empty() );
		}
	}

	TEST_CASE("X = { 1 }:bv[16]") {
		const char* sample = "X = { 1 }:bv[16]";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
	}

	TEST_CASE("X:bv[16] != X") {
		const char* sample = "X:bv[16] != X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		CHECK( !solution.has_value() );
	}

	TEST_CASE("X:bv[16] + { 0 } > { 0 }") {
		const char* sample = "X:bv[16] + { 0 } > { 0 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
	}

	TEST_CASE("X:bv[16] !> X") {
		const char* sample = "X:bv[16] !> X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
	}

	// take into account modular arithmetic
	TEST_CASE("X:bv[16] + { 1 } !> X") {
		const char* sample = "X:bv[16] + { 1 } !> X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
	}

	TEST_CASE("X:bv[16] >= X") {
		const char* sample = "X:bv[16] >= X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
	}

	// take into account modular arithmetic
	TEST_CASE("X:bv[16] >= X + { 1 }") {
		const char* sample = "X:bv[16] >= X + { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
	}

	TEST_CASE("X:bv[16] !>= X") {
		const char* sample = "X:bv[16] !>= X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		CHECK( !solution.has_value() );
	}

	TEST_CASE("X:bv[16] + { 1 } !>= X") {
		const char* sample = "X:bv[16] + { 1 } !>= X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
	}

	TEST_CASE("X:bv[16] <= X") {
		const char* sample = "X:bv[16] <= X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
	}

	// take into account modular arithmetic
	TEST_CASE("X:bv[16] + { 1 } <= X") {
		const char* sample = "X:bv[16] + { 1 } <= X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
	}

	TEST_CASE("X:bv[16] !<= X") {
		const char* sample = "X:bv[16] !<= X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		CHECK( !solution.has_value() );
	}

	TEST_CASE("X:bv[16] + { 1 } !<= X") {
		const char* sample = "X:bv[16] + { 1 } !<= X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
	}

	TEST_CASE("X:bv[16] < X") {
		const char* sample = "X:bv[16] < X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		CHECK( !solution.has_value() );
	}

	TEST_CASE("X:bv[16] - { 1 } < X") {
		const char* sample = "X:bv[16] - { 1 } < X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
	}

	TEST_CASE("X:bv[16] !< X") {
		const char* sample = "X:bv[16] !< X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
	}

	// take into account modular arithmetic
	TEST_CASE("X:bv[16] - { 1 } !< X") {
		const char* sample = "X:bv[16] - { 1 } !< X";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
	}

	TEST_CASE("variable") {
		const char* sample = "X:bv[16] = { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_neg") {
		const char* sample = "X:bv[16]' = { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_add") {
		const char* sample = "X:bv[16] + { 1 } = { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_sub") {
		const char* sample = "X:bv[16] - { 1 } = { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_mul") {
		const char* sample = "X:bv[16] * { 1 } = { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_div") {
		const char* sample = "X:bv[16] / { 1 } = { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_mod") {
		const char* sample = "X:bv[16] % { 2 } = { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_and") {
		const char* sample = "X:bv[16] & { 1 } = { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_nand") {
		const char* sample = "{ 2 } !& { 1 } = X:bv[16]";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_or") {
		const char* sample = "X:bv[16] | { 1 } = { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_nor") {
		const char* sample = "{ 2 } !| X:bv[16] = { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_xor") {
		const char* sample = "X:bv[16] ^ { 1 } = { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_xnor") {
		const char* sample = "X:bv[16] !^ { 1 } = { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_left_shift") {
		const char* sample = "X:bv[16] << { 1 } = { 2 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}

	TEST_CASE("cvc5_right_shift") {
		const char* sample = "X:bv[16] >> { 1 } = { 1 }";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( satisfies(src, solution.value()) );
		CHECK( solution.value().size() == 1 );
	}
}

TEST_SUITE("regression") {

	TEST_CASE("Andrei's example (y1)") {
		const char* sample = "G (((i5[t]:bv[64] * i6[t]:bv[64]) !<= ((i5[t]:bv[64] * i6[t]:bv[64]) >> { 3 }:bv[64])) ? o1[t]:bv[64] = (i5[t]:bv[64] * i6[t]:bv[64]) : o1[t]:bv[64] = (0 - (i5[t]:bv[64] * i6[t]:bv[64])))";
		tref src = tau::get(sample, parse_opts_wff).value_or(nullptr);
		// tau::get(src).print_tree(std::cout << "parse tree: ") << "\n";
		subtree_map<node_t, bv> vars, free_vars;
		auto bv_tree = bv_eval_node<node_t>(src, vars, free_vars);
		CHECK(bv_tree.has_value());
	}

	TEST_CASE("Andrei's example (y2)") {
		// Removed unused quantified vars (b5, b7 from outer all; duplicate b6 from inner all)
		const char* sample = "all b6 b6*b6 != b6 || b6*b6>>{ 3 }:bv[64] < b6*b6 || (all b6 (ex o1[1]:bv[64] b6*b6 = o1[1]:bv[64] && b6*b6 != o1[1]:bv[64]) || b6*b6 = b6*b6)";
		tref src = tau::get(sample, parse_opts_wff).value_or(nullptr);
		// tau::get(src).print_tree(std::cout << "parse tree: ") << "\n";
		subtree_map<node_t, bv> vars, free_vars;
		auto bv_tree = bv_eval_node<node_t>(src, vars, free_vars);
		CHECK(bv_tree.has_value());
	}

	// Disable due to excesive runtime
	/*TEST_CASE("Andrei's example (y3)") {
		const char* sample = "all b8 (ex b6, b4, b8 b8*b8>>{ 3 }:bv[64] !< b8*b8 && b8*b8 != b8*b8 && (all o1[3]:bv[64] b8*b8 != o1[3]:bv[64] || b8*b8 = o1[3]:bv[64])) || (ex b4, b4, b8 (all o1[2]:bv[64] b8*b8 != o1[2]:bv[64] || b8*b8 = o1[2]:bv[64]) && b8*b8>>{ 3 }:bv[64] !< b8*b8 && b8*b8 != b8*b8) || (all b10 b10*b8>>{ 3 }:bv[64] < b10*b8 || (all b9 b8*b10 != b9) || (ex b8, b10 (all o1[1]:bv[64] b8*b10 != o1[1]:bv[64] || b8*b10 = o1[1]:bv[64]) && b8*b10 != b8*b10) || (all b6, b4, b8 b8*b8>>{ 3 }:bv[64] < b8*b8 || (ex o1[4]:bv[64] b8*b8 = o1[4]:bv[64] && b8*b8 != o1[4]:bv[64]) || b8*b8 = b8*b8) && (all b6, b4, b8 b8*b8>>{ 3 }:bv[64] < b8*b8 || b8*b8 = b8*b8 || (ex o1[3]:bv[64] b8*b8 != o1[3]:bv[64] && b8*b8 = o1[3]:bv[64])) && (all b8, b10 b8*b10 = b8*b10 || (ex o1[1]:bv[64] b8*b10 != o1[1]:bv[64] && b8*b10 = o1[1]:bv[64])) && (all b4, b4, b8 (ex o1[2]:bv[64] b8*b8 != o1[2]:bv[64] && b8*b8 = o1[2]:bv[64]) || b8*b8>>{ 3 }:bv[64] < b8*b8 || b8*b8 = b8*b8)) && (all b10 (all b9 b8*b10 != b9) || (ex b8, b10 F) || b10*b8>>{ 3 }:bv[64] !< b10*b8 || (all b6, b4, b8 b8*b8>>{ 3 }:bv[64] < b8*b8 || (ex o1[4]:bv[64] b8*b8 = o1[4]:bv[64] && b8*b8 != o1[4]:bv[64]) || b8*b8 = b8*b8) && (all b6, b4, b8 b8*b8>>{ 3 }:bv[64] < b8*b8 || b8*b8 = b8*b8 || (ex o1[3]:bv[64] b8*b8 != o1[3]:bv[64] && b8*b8 = o1[3]:bv[64])) && (all b8, b10 T) && (all b4, b4, b8 (ex o1[2]:bv[64] b8*b8 != o1[2]:bv[64] && b8*b8 = o1[2]:bv[64]) || b8*b8>>{ 3 }:bv[64] < b8*b8 || b8*b8 = b8*b8))";
		tref src = tau::get(sample, parse_opts_wff).value_or(nullptr);
		tau::get(src).print_tree(std::cout << "parse tree: ") << "\n";
		subtree_map<node_t, bv> vars, free_vars;
		auto bv_tree = bv_eval_node<node_t>(src, vars, free_vars);
		CHECK(bv_tree.has_value());
	}*/
}

// BA-15: bv_eval_node's vars map
// is passed by reference, so the wff_all/wff_ex cases must save and restore
// any outer binding they shadow (nested quantifiers reusing the same name),
// or the outer "x" after the inner quantifier closes would fall through to
// the free-variable case and leak as an unbound variable in the solution.
TEST_SUITE("cvc5_solve quantifier shadowing") {
	TEST_CASE("outer x is still bound after an inner quantifier reuses the same name") {
		const char* sample =
			"ex x (x = { 1 }:bv[16] && (ex x (x = { 2 }:bv[16])) && x = { 1 }:bv[16])";
		auto src = tau::get(sample, parse_opts_wff_no_hooks).value_or(nullptr);
		auto solution = solve_bv<node_t>(src).value();
		REQUIRE( solution.has_value() );
		CHECK( solution->empty() );
	}
}

// The front end gives every bitvector type a width from 1 to 65535, so a
// width the translator cannot read comes only in a tree built by hand: here
// the type `bv` with no width.
TEST_SUITE("bv_eval_node and a width it cannot read") {

	static size_t widthless_bv_type_id() {
		return get_ba_type_id<node_t>(
			tau::get(tau::typed, tau::get(tau::type, "bv")));
	}

	static tref bv8_atom() {
		return tau::get("x:bv[8] = { 1 }:bv[8]", parse_opts_wff_no_hooks)
			.value_or(nullptr);
	}

	TEST_CASE("a variable whose width cannot be read declines and keeps the report") {
		tref src = bv8_atom();
		REQUIRE( src != nullptr );
		tref x = tau::get(src).find_top(is<node_t, tau::variable>);
		REQUIRE( x != nullptr );
		use_hooks_guard<node_t> hooks_off(false);
		tref form = rewriter::replace<node_t>(src, x,
			build_variable<node_t>("x", widthless_bv_type_id()));
		(void) take_pending_report();
		subtree_map<node_t, bv> vars, free_vars;
		auto t = bv_eval_node<node_t>(form, vars, free_vars);
		CHECK( !t.has_value() );
		CHECK( !t.has_error() );
		CHECK( report_has_code(take_pending_report(), code::type_error) );
	}

	// Without the binder its variable would be free, and `all x x = 1`
	// would be decided as `x = 1`, which a value of x satisfies.
	TEST_CASE("a binder whose width cannot be read declines the whole formula") {
		tref body = bv8_atom();
		REQUIRE( body != nullptr );
		use_hooks_guard<node_t> hooks_off(false);
		tref form = build_wff_all<node_t>(
			build_variable<node_t>("x", widthless_bv_type_id()), body,
			false);
		(void) take_pending_report();
		subtree_map<node_t, bv> vars, free_vars;
		auto t = bv_eval_node<node_t>(form, vars, free_vars);
		CHECK( !t.has_value() );
		CHECK( !t.has_error() );
		CHECK( report_has_code(take_pending_report(), code::type_error) );
	}
}

// A formula that masks single bits is not closed under its free variables for
// the solver: cvc5 does not end on what that gives.
TEST_SUITE("formulas that mask single bits stay off the solver path") {

	TEST_CASE("a mask of one bit is recognised") {
		CHECK( has_blasting_residue<node_t>(parse_wff_or_fail(
			"ex x (x:bv[4] & { 2 }:bv[4] = y:bv[4])")) );
	}

	// A formula the solver owns natively must keep its shortcut: bv
	// arithmetic carries no bit masks, so the screen leaves it alone.
	TEST_CASE("bv arithmetic is not residue") {
		CHECK( !has_blasting_residue<node_t>(parse_wff_or_fail(
			"ex x (x:bv[4] + y:bv[4] = { 1 }:bv[4])")) );
	}

	// Guards the screen against matching everything: ordinary bitwise
	// content over whole bitvectors is not residue.
	TEST_CASE("non-masking bitwise bv content is not residue") {
		CHECK( !has_blasting_residue<node_t>(parse_wff_or_fail(
			"ex x (x:bv[4] & y:bv[4] = z:bv[4])")) );
	}
}

// A closed question is asked without its binders where they can go.
TEST_SUITE("the matrix of a formula with binders") {

	const auto equal = [](const char* a, const char* b) {
		const size_t type = bv_type_id<node_t>(4);
		return tau::build_bf_eq(tau::build_bf_variable(a, type),
			tau::build_bf_variable(b, type));
	};
	const auto some_x = [](tref body) {
		return tau::build_wff_ex(tau::trim(tau::build_bf_variable("x",
			bv_type_id<node_t>(4))), body, false);
	};

	// The conjunction doubled forty times has 2^40 places and forty parts.
	TEST_CASE("a part that stands in many places is read once") {
		use_hooks_guard<node_t> hooks_off(false);
		tref body = equal("x", "y");
		for (size_t i = 0; i < 40; ++i) body = tau::build_wff_and(body, body);
		bool invert = true;
		const tref matrix = bv_decision_matrix<node_t>(some_x(body), invert);
		REQUIRE( matrix != nullptr );
		CHECK( tau::subtree_equals(matrix, body) );
		CHECK_FALSE( invert );
	}

	TEST_CASE("a binder that stands in two places stays") {
		use_hooks_guard<node_t> hooks_off(false);
		const tref bound = some_x(equal("x", "y"));
		bool invert = false;
		CHECK( bv_decision_matrix<node_t>(tau::build_wff_or(bound,
			tau::build_wff_and(equal("z", "y"), bound)), invert) == nullptr );
	}
}
