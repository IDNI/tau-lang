// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_sbf_ba_helpers.h"
#ifdef DEBUG // in release it is included with tau.h
#	include "solver.h"
#endif
#include "test_integration-solver_helper.h"
#include "atomless_decode.h"
#include "boolean_algebras/ba_descriptor_named.h"
#include "boolean_algebras/ba_literal_parse.h"

TEST_SUITE("minterm_iterator") {


	TEST_CASE("with one var") {
		const char* sample = "x = 0.";
		tref n = get_nso_rr<node_t>(tau::get(sample).value_or(nullptr)).value().main->get();
#ifdef DEBUG
		using node = node_t;
		std::cout << "sample: " << TAU_DUMP_TO_STR(n) << "\n";
#endif // DEBUG
		tref fm = tt(n) | tau::bf_eq | tau::bf | tt::ref;
		minterm_iterator<node_t> it(fm);
#ifdef DEBUG
		using node = node_t;
		std::cout << "------------------------------------------------------\n";
		std::cout << "sample: " << TAU_DUMP_TO_STR(fm) << "\n";
		std::cout << "minterm: " << TAU_DUMP_TO_STR(*it) << "\n";
#endif // DEBUG
		CHECK ( ++it == minterm_iterator<node_t>::end );
	}

	TEST_CASE("with two vars") {
		const char* sample = "x | y = 0.";
		tref n = get_nso_rr<node_t>(tau::get(sample).value_or(nullptr)).value().main->get();
		tref fm = tt(n) | tau::bf_eq | tau::bf | tt::ref;
		minterm_iterator<node_t> it(fm);
#ifdef DEBUG
		using node = node_t;
		std::cout << "------------------------------------------------------\n";
		std::cout << "sample: " << TAU_DUMP_TO_STR(fm) << "\n";
		std::cout << "minterm: " << TAU_DUMP_TO_STR(*it) << "\n";
#endif // DEBUG
		size_t count = 1;
		++it;
		while (it != minterm_iterator<node_t>::end) {
#ifdef DEBUG
			std::cout << "minterm: " << TAU_DUMP_TO_STR(*it) << "\n";
#endif // DEBUG
			count++;
			++it;
		}
		CHECK ( count == 3 );
	}
	TEST_CASE("with three vars") {
		std::cout << "------------------------------------------------------\n";
		const char* sample = "x | y | z = 0.";
		tref n = get_nso_rr<node_t>(tau::get(sample).value_or(nullptr)).value().main->get();
		tref fm = tt(n) | tau::bf_eq | tau::bf | tt::ref;
		minterm_iterator<node_t> it(fm);
#ifdef DEBUG
		using node = node_t;
		std::cout << "------------------------------------------------------\n";
		std::cout << "sample: " << TAU_DUMP_TO_STR(fm) << "\n";
		std::cout << "minterm: " << TAU_DUMP_TO_STR(*it) << "\n";
#endif // DEBUG
		size_t count = 1;
		++it;
		while (it != minterm_iterator<node_t>::end) {
#ifdef DEBUG
			std::cout << "minterm: " << TAU_DUMP_TO_STR(*it) << "\n";
#endif // DEBUG
			count++;
			++it;
		}
		CHECK ( count == 7 );
	}
}

TEST_SUITE("minterm_range") {

	TEST_CASE("one var") {
		const char* sample = "x = 0.";
		tref n = get_nso_rr<node_t>(tau::get(sample).value_or(nullptr)).value().main->get();
		tref fm = tt(n) | tau::bf_eq | tau::bf | tt::ref;
		minterm_range<node_t> rng(fm);
		CHECK ( rng.begin() != rng.end() );
		CHECK ( ++rng.begin() == rng.end() );
	}

	TEST_CASE("two var") {
		const char* sample = "x | y = 0.";
		tref n = get_nso_rr<node_t>(tau::get(sample).value_or(nullptr)).value().main->get();
		tref fm = tt(n) | tau::bf_eq | tau::bf | tt::ref;
		minterm_range<node_t> rng(fm);
		size_t count = 0; for ([[maybe_unused]] const auto& i : rng) count++;
		CHECK ( count == 3 );
	}

	TEST_CASE("three var") {
		const char* sample = "x | y | z = 0.";
		tref n = get_nso_rr<node_t>(tau::get(sample).value_or(nullptr)).value().main->get();
		tref fm = tt(n) | tau::bf_eq | tau::bf | tt::ref;
		minterm_range<node_t> rng(fm);
		size_t count = 0; for ([[maybe_unused]] const auto& i : rng) count++;
		CHECK ( count == 7 );
	}

	TEST_CASE("first variable forced negative") {
		// x'y's single minterm carries a negated leading literal, so
		// reaching it walks the counter's skip-zero-coefficient path.
		// (update_choices_from's index-0 negative seeding is
		// unreachable: a false first choice at index 0 only coincides
		// with counter wrap-around, which exhausts first.)
		const char* sample = "x' & y = 0.";
		tref n = get_nso_rr<node_t>(tau::get(sample).value_or(nullptr)).value().main->get();
		tref fm = tt(n) | tau::bf_eq | tau::bf | tt::ref;
		minterm_range<node_t> rng(fm);
		size_t count = 0; for ([[maybe_unused]] const auto& i : rng) count++;
		CHECK ( count == 1 );
	}
}

TEST_SUITE("minterm_inequality_system_iterator") {

	TEST_CASE("no inequality") {
		inequality_system<node_t> sys;
		minterm_inequality_system_iterator<node_t> it(sys);
		CHECK ( (it == minterm_inequality_system_iterator<node_t>::end) );
	}

	TEST_CASE("a row with an empty minterm range exhausts the product") {
		const auto zero = tau::_0(sbf_type_id<node_t>());
		tref row;
		{
			use_hooks_guard<node_t> off(false);
			row = tau::get(tau::wff, tau::get(tau::bf_neq, zero, zero));
		}
		inequality_system<node_t> sys{row};
		minterm_inequality_system_iterator<node_t> it(sys);
		CHECK(it == it.end);
		CHECK(++it == it.end);
	}

	TEST_CASE("one inequality with one var") {
		const char* sample = "x != 0.";
		auto nso_rr = get_nso_rr<node_t>(tau::get(sample).value_or(nullptr));
		tref fm = nso_rr.value().main->get();
		inequality_system<node_t> sys; sys.insert(fm);
		minterm_inequality_system_iterator<node_t> it(sys);
		CHECK ( ++it == minterm_inequality_system_iterator<node_t>::end );
	}

	TEST_CASE("one inequality with two vars") {
		const char* sample = "x | y != 0.";
		auto nso_rr = get_nso_rr<node_t>(tau::get(sample).value_or(nullptr));
		tref fm = nso_rr.value().main->get();
		inequality_system<node_t> sys; sys.insert(fm);
		minterm_inequality_system_iterator<node_t> it(sys);
		size_t count = 1;
		++it;
		while (it != minterm_inequality_system_iterator<node_t>::end) { count++; ++it; }
		CHECK ( count == 3 );
	}

	TEST_CASE("one inequality with three vars") {
		const char* sample = "x | y | z != 0.";
		auto nso_rr = get_nso_rr<node_t>(tau::get(sample).value_or(nullptr));
		tref fm = nso_rr.value().main->get();
		inequality_system<node_t> sys; sys.insert(fm);
		minterm_inequality_system_iterator<node_t> it(sys);
		size_t count = 1; ++it;
		while (it != minterm_inequality_system_iterator<node_t>::end) { count++; ++it; }
		CHECK ( count == 7 );
	}

	TEST_CASE("two inequalities with one var") {
		const char* sample1 = "a != 0.";
		auto nso_rr = get_nso_rr<node_t>(tau::get(sample1).value_or(nullptr));
		tref fm1 = nso_rr.value().main->get();
		const char* sample2 = "x != 0.";
		nso_rr = get_nso_rr<node_t>(tau::get(sample2).value_or(nullptr));
		tref fm2 = nso_rr.value().main->get();
		inequality_system<node_t> sys; sys.insert(fm1); sys.insert(fm2);
		minterm_inequality_system_iterator<node_t> it(sys);
		CHECK ( ++it == minterm_inequality_system_iterator<node_t>::end );
	}

	TEST_CASE("two inequalities with two vars") {
		const char* sample1 = "a | b != 0.";
		auto nso_rr = get_nso_rr<node_t>(tau::get(sample1).value_or(nullptr));
		tref fm1 = nso_rr.value().main->get();
		const char* sample2 = "x | y != 0.";
		nso_rr = get_nso_rr<node_t>(tau::get(sample2).value_or(nullptr));
		tref fm2 = nso_rr.value().main->get();
		inequality_system<node_t> sys; sys.insert(fm1); sys.insert(fm2);
		minterm_inequality_system_iterator<node_t> it(sys);
		size_t count = 1;
		++it;
		while (it != minterm_inequality_system_iterator<node_t>::end) { count++; ++it; }
		CHECK ( count == 9 );
	}

	TEST_CASE("two inequalities with three vars") {
		const char* sample1 = "a | b |c != 0.";
		auto nso_rr = get_nso_rr<node_t>(tau::get(sample1).value_or(nullptr));
		tref fm1 = nso_rr.value().main->get();
		const char* sample2 = "x | y | z!= 0.";
		nso_rr = get_nso_rr<node_t>(tau::get(sample2).value_or(nullptr));
		tref fm2 = nso_rr.value().main->get();
		inequality_system<node_t> sys; sys.insert(fm1); sys.insert(fm2);
		minterm_inequality_system_iterator<node_t> it(sys);
		size_t count = 1; ++it;
		while (it != minterm_inequality_system_iterator<node_t>::end) { count++; ++it; }
		CHECK ( count == 49 );
	}
}

TEST_SUITE("minterm_inequality_system_range") {

	TEST_CASE("no inequality") {
		inequality_system<node_t> sys;
		minterm_inequality_system_range<node_t> range(sys);
		size_t count = 0; for ([[maybe_unused]] auto& i : range) count++;
		CHECK ( count == 0 );
	}

	TEST_CASE("one inequality with one var") {
		const char* sample = "x != 0.";
		auto nso_rr = get_nso_rr<node_t>(tau::get(sample).value_or(nullptr));
		tref fm = nso_rr.value().main->get();
		inequality_system<node_t> sys; sys.insert(fm);
		minterm_inequality_system_range<node_t> range(sys);
		size_t count = 0; for ([[maybe_unused]] auto& i : range) count++;
		CHECK ( count == 1 );
	}

	TEST_CASE("one inequality with two vars") {
		const char* sample = "x | y != 0.";
		auto nso_rr = get_nso_rr<node_t>(tau::get(sample).value_or(nullptr));
		tref fm = nso_rr.value().main->get();
		inequality_system<node_t> sys; sys.insert(fm);
		minterm_inequality_system_range<node_t> range(sys);
		size_t count = 0; for ([[maybe_unused]] auto& i : range) count++;
		CHECK ( count == 3 );
	}

	TEST_CASE("one inequality with three vars") {
		const char* sample = "x | y | z != 0.";
		auto nso_rr = get_nso_rr<node_t>(tau::get(sample).value_or(nullptr));
		tref fm = nso_rr.value().main->get();
		inequality_system<node_t> sys; sys.insert(fm);
		minterm_inequality_system_range<node_t> range(sys);
		size_t count = 0; for ([[maybe_unused]] auto& i : range) count++;
		CHECK ( count == 7 );
	}

	TEST_CASE("two inequalities with one var") {
		const char* sample1 = "a != 0.";
		auto nso_rr = get_nso_rr<node_t>(tau::get(sample1).value_or(nullptr));
		tref fm1 = nso_rr.value().main->get();
		const char* sample2 = "x != 0.";
		nso_rr = get_nso_rr<node_t>(tau::get(sample2).value_or(nullptr));
		tref fm2 = nso_rr.value().main->get();
		inequality_system<node_t> sys; sys.insert(fm1); sys.insert(fm2);
		minterm_inequality_system_range<node_t> range(sys);
		size_t count = 0; for ([[maybe_unused]] auto& i : range) count++;
		CHECK ( count == 1 );
	}

	TEST_CASE("two inequalities with two vars") {
		const char* sample1 = "a | b != 0.";
		auto nso_rr = get_nso_rr<node_t>(tau::get(sample1).value_or(nullptr));
		tref fm1 = nso_rr.value().main->get();
		const char* sample2 = "x | y != 0.";
		nso_rr = get_nso_rr<node_t>(tau::get(sample2).value_or(nullptr));
		tref fm2 = nso_rr.value().main->get();
		inequality_system<node_t> sys; sys.insert(fm1); sys.insert(fm2);
		minterm_inequality_system_range<node_t> range(sys);
		size_t count = 0; for ([[maybe_unused]] auto& i : range) count++;
		CHECK ( count == 9 );
	}

	TEST_CASE("two inequalities with three vars") {
		const char* sample1 = "a | b | c != 0.";
		auto nso_rr = get_nso_rr<node_t>(tau::get(sample1).value_or(nullptr));
		tref fm1 = nso_rr.value().main->get();
		const char* sample2 = "x | y | z!= 0.";
		nso_rr = get_nso_rr<node_t>(tau::get(sample2).value_or(nullptr));
		tref fm2 = nso_rr.value().main->get();
		inequality_system<node_t> sys; sys.insert(fm1); sys.insert(fm2);
		minterm_inequality_system_range<node_t> range(sys);
		size_t count = 0; for ([[maybe_unused]] auto& i : range) count++;
		CHECK ( count == 49 );
	}
}

// var_free_holds decides a variable-free equation; the full-LTL refusal of
// solve() used to be a DEBUG-only assertion and is a runtime error now.
TEST_SUITE("solver guards") {
	TEST_CASE("var_free_holds on constant equations") {
		tref t = get_nso_rr<node_t>(tau::get("1 = 1.").value_or(nullptr)).value().main->get();
		tref f = get_nso_rr<node_t>(tau::get("1 = 0.").value_or(nullptr)).value().main->get();
		CHECK( var_free_holds<node_t>(t).value() );
		CHECK_FALSE( var_free_holds<node_t>(f).value() );
	}
	TEST_CASE("solve refuses a formula with a full-LTL operator") {
		tref fm = get_nso_rr<node_t>(
			tau::get("(x = 1) U (y = 0).").value_or(nullptr)).value().main->get();
		REQUIRE( fm != nullptr );
		auto r = solve<node_t>(fm, solver_options{});
		CHECK_FALSE( r.has_value() );
	}
}

TEST_SUITE("minterm_iterator boundaries") {

	static tref bf_of(const char* src) {
		tref n = get_nso_rr<node_t>(tau::get(src).value_or(nullptr)).value().main->get();
		return tt(n) | tau::bf_eq | tau::bf | tt::ref;
	}

	TEST_CASE("a variable-free function has no minterm") {
		tref one = tau::_1(sbf_type_id<node_t>());
		minterm_iterator<node_t> it(one);
		CHECK ( it == minterm_iterator<node_t>::end );
		CHECK ( minterm_range<node_t>(one).empty() );
	}

	TEST_CASE("the all-negative minterm comes first when it is non-zero") {
		// (x | y)' = x'y': its only minterm is the first one tried
		tref f = (~tau::get(bf_of("x | y = 0."))).get();
		minterm_iterator<node_t> it(f);
		REQUIRE ( it != minterm_iterator<node_t>::end );
		CHECK ( ++it == minterm_iterator<node_t>::end );
	}

	TEST_CASE("a prefix whose cofactor is 0 skips the rest of its choices") {
		// (x | y | z)' vanishes once any variable is 1
		tref f = (~tau::get(bf_of("x | y | z = 0."))).get();
		minterm_range<node_t> rng(f);
		size_t count = 0; for ([[maybe_unused]] const auto& i : rng) count++;
		CHECK ( count == 1 );
	}
}

// solve_minterm_system over sbf, which needs options.type_id to read the
// coefficients: each minterm system with non-zero coefficients is solvable.
TEST_SUITE("solve_minterm_system over sbf") {

	static tref sbf_splitter_one_tref() {
		using node = tau_lang::node<bv, sbf_ba>;
		using tau = tree<node>;
		return tau::get(tau::bf, tau::get_ba_constant(typename tau::constant(sbf_splitter_one()), sbf_type<node>()));
	}

	static minterm_system<node_t> minterms_of(const std::vector<std::string>& src) {
		minterm_system<node_t> system;
		for (const auto& mt : src) system.insert(
			get_nso_rr<node_t>(tau::get(mt).value_or(nullptr)).value().main->get());
		return system;
	}

	static bool solves(const std::vector<std::string>& src) {
		auto system = minterms_of(src);
		solver_options options = {
			.splitter_one = sbf_splitter_one_tref(),
			.mode = solver_mode::general,
			.type_id = sbf_type_id<node_t>()
		};
		auto solution_r = solve_minterm_system<node_t>(system, options);
		if (!solution_r.has_value() || !solution_r.value().has_value())
			return false;
		auto solution = std::move(solution_r).value();
		bool check = true;
		for (tref equation : system)
			check = check && check_solution<node_t>(equation, solution.value());
		return check;
	}

	TEST_CASE("same exponent: {a} x and {b} x") {
		CHECK( solves({ "{a}:sbf x != 0.", "{b}:sbf x != 0." }) );
	}

	TEST_CASE("overlapping coefficients, one not within the other") {
		CHECK( solves({ "({a}:sbf | {b}:sbf) x != 0.", "{a}:sbf x' != 0." }) );
	}

	TEST_CASE("overlapping coefficients, the first within the second") {
		CHECK( solves({ "{a}:sbf x != 0.", "({a}:sbf | {b}:sbf) x' != 0." }) );
	}

	TEST_CASE("a coefficient that is zero once merged gives no solution") {
		CHECK( !solves({ "({a}:sbf & {a'}:sbf) x != 0." }) );
	}

	TEST_CASE("equal coefficients 1 take the splitter of one") {
		CHECK( solves({ "x : sbf != 0.", "(x : sbf)' != 0." }) );
	}

	TEST_CASE("equal coefficients other than 1 take their own splitter") {
		CHECK( solves({ "{a}:sbf x != 0.", "{a}:sbf x' != 0." }) );
	}

	TEST_CASE("disjoint coefficients are kept as they are") {
		CHECK( solves({ "{a}:sbf x != 0.", "{a}:sbf' x' != 0." }) );
	}

	// x = {a} solves the system, so the search that cannot split 1 says
	// so instead of answering that there is no solution.
	TEST_CASE("equal coefficients 1 without a splitter of one are undecided, "
		"never no solution") {
		auto system = minterms_of({ "x : sbf != 0.", "(x : sbf)' != 0." });
		solver_options options = {
			.splitter_one = nullptr,
			.mode = solver_mode::general,
			.type_id = sbf_type_id<node_t>()
		};
		auto solution_r = solve_minterm_system<node_t>(system, options);
		CHECK_FALSE( solution_r.has_value() );
		CHECK( report_has_code(solution_r.report(),
			code::unsupported_operation) );
	}

	// Without a splitter of 1, as over a two-element algebra: minterms
	// whose exponents contradict each other in no variable hold at one
	// point together, so their coefficients need no split.
	static bool solves_without_splitter(const std::vector<std::string>& src) {
		auto system = minterms_of(src);
		solver_options options = {
			.splitter_one = nullptr,
			.mode = solver_mode::general,
			.type_id = sbf_type_id<node_t>()
		};
		auto solution_r = solve_minterm_system<node_t>(system, options);
		if (!solution_r.has_value() || !solution_r.value().has_value())
			return false;
		auto solution = std::move(solution_r).value();
		bool check = true;
		for (tref equation : system)
			check = check && check_solution<node_t>(equation, solution.value());
		return check;
	}

	TEST_CASE("exponents over different variables need no splitter") {
		CHECK( solves_without_splitter({ "x : sbf != 0.", "z : sbf != 0." }) );
	}

	TEST_CASE("exponents agreeing on their common variable need no splitter") {
		CHECK( solves_without_splitter({
			"x : sbf & (y : sbf)' != 0.", "(y : sbf)' & z : sbf != 0." }) );
	}
}

// bv[1] is the two-element algebra and has no splitter: an inequality
// system over it is solved by one choice of minterms that agree with each
// other, which must not ask for a split.
TEST_SUITE("solve_inequality_system over a two-element algebra") {

	TEST_CASE("minterms over different variables") {
		CHECK( test_solve_inequality_system({
			"x : bv[1] & (y : bv[1])' != 0.", "z : bv[1] != 0." }, nullptr) );
	}

	TEST_CASE("minterms agreeing on their common variable") {
		CHECK( test_solve_inequality_system({
			"x : bv[1] & (y : bv[1])' != 0.",
			"(y : bv[1])' & (z : bv[1])' != 0." }, nullptr) );
	}

	TEST_CASE("minterms that contradict each other have no solution") {
		CHECK( !test_solve_inequality_system({
			"x : bv[1] & (y : bv[1])' != 0.",
			"y : bv[1] & (x : bv[1])' != 0." }, nullptr) );
	}
}

// Exercise the Boolean minterm solver directly. The ordinary bit-vector
// solver has a different entry point. Here the three bits stand for atoms.
TEST_CASE("three conflicting rows can use the parts named by other rows") {
	// x = 5, y = 1, z = 1, w = 2. A single cut of one cannot witness
	// x y, x' and x y' on different bits. The last two rows name two
	// atoms, and the complement of their union is the third.
	auto rows = build_inequality_system({
		"x:bv[3] & y:bv[3] != 0.", "(x:bv[3])' != 0.",
		"x:bv[3] & (y:bv[3])' != 0.", "{1}:bv[3] & z:bv[3] != 0.",
		"{2}:bv[3] & w:bv[3] != 0." });
	REQUIRE(rows.has_value());
	REQUIRE(rows->size() == 5);
	solver_options options{ .type_id = bv_type_id<node_t>(3) };
	auto s = solve_inequality_system<node_t>(*rows, options);
	REQUIRE(s.has_value());
	REQUIRE(s.value().has_value());
	tref all = tau::build_wff_and(trefs(rows->begin(), rows->end()));
	REQUIRE(get_free_vars<node_t>(rewriter::replace<node_t>(all, *s.value())).empty());
	CHECK(check_solution<node_t>(all, *s.value()));
}

// The three parts are the atoms of bv[3], but bv declares no splitter (its
// own solver decides its systems), so the search cannot know it: the failed
// search is no proof, and it says so instead of answering "no solution".
TEST_CASE("four incompatible rows on parts not known to be atoms are undecided") {
	auto rows = build_inequality_system({
		"x:bv[3] & y:bv[3] != 0.", "(x:bv[3])' & y:bv[3] != 0.",
		"x:bv[3] & (y:bv[3])' != 0.", "(x:bv[3])' & (y:bv[3])' != 0.",
		"{1}:bv[3] & z:bv[3] != 0.", "{2}:bv[3] & w:bv[3] != 0." });
	REQUIRE(rows.has_value());
	REQUIRE(rows->size() == 6);
	solver_options options{ .type_id = bv_type_id<node_t>(3) };
	auto s = solve_minterms_on_parts<node_t>(*rows, options);
	CHECK_FALSE(s.has_value());
	CHECK(report_has_code(s.report(), code::unsupported_operation));
}

TEST_CASE("a proper splitter can refine a coefficient into three witnesses") {
	auto rows = build_inequality_system({
		"{a}:sbf & x & y != 0.", "{a}:sbf & x' != 0.", "{a}:sbf & x & y' != 0." });
	REQUIRE(rows.has_value());
	REQUIRE(rows->size() == 3);
	solver_options options{ .type_id = sbf_type_id<node_t>() };
	auto s = solve_minterms_on_parts<node_t>(*rows, options);
	REQUIRE(s.has_value());
	REQUIRE(s.value().has_value());
	tref all = tau::build_wff_and(trefs(rows->begin(), rows->end()));
	REQUIRE(get_free_vars<node_t>(rewriter::replace<node_t>(all, *s.value())).empty());
	CHECK(check_solution<node_t>(all, *s.value()));
}

TEST_CASE("independent coefficients need only quadratically many parts") {
	// All 256 membership patterns exist. Every coefficient must meet
	// at least eight parts, but we need not construct every pattern.
	auto rows = build_inequality_system({
		"{a}:sbf x != 0.", "{b}:sbf x != 0.", "{c}:sbf x != 0.", "{d}:sbf x != 0.",
		"{e}:sbf x != 0.", "{f}:sbf x != 0.", "{g}:sbf x != 0.", "{h}:sbf x != 0." });
	REQUIRE(rows.has_value());
	REQUIRE(rows->size() == 8);
	solver_options options{ .type_id = sbf_type_id<node_t>() };
	trefs constants;
	for (tref m : *rows) constants.push_back(get_constant<node_t>(m, options.type_id));
	auto result = minterm_parts<node_t>(constants, options);
	REQUIRE(result.has_value());
	const auto& parts = result.value();
	CHECK(parts.size() <= 1 + constants.size() * constants.size());
	tref covered = tau::_0(options.type_id);
	for (tref p : parts) {
		auto overlap = minterm_is_zero<node_t>(tau::get(p) & tau::get(covered));
		REQUIRE(overlap.has_value());
		CHECK(overlap.value());
		covered = (tau::get(covered) | tau::get(p)).get();
	}
	auto missing = minterm_is_zero<node_t>(~tau::get(covered));
	REQUIRE(missing.has_value());
	CHECK(missing.value());
	for (tref c : constants) {
		size_t hits = 0;
		for (tref p : parts) {
			auto empty = minterm_is_zero<node_t>(tau::get(p) & tau::get(c));
			REQUIRE(empty.has_value());
			if (!empty.value()) ++hits;
		}
		CHECK(hits >= constants.size());
	}
}

TEST_SUITE("find_solution and solve_system edges") {

	static tref eq_of(const char* src) {
		return get_nso_rr<node_t>(tau::get(src).value_or(nullptr)).value().main->get();
	}

	TEST_CASE("find_solution of a disequality has no solution") {
		auto s = find_solution<node_t>(eq_of("x : sbf != 0."));
		REQUIRE( s.has_value() );
		CHECK( !s.value().has_value() );
	}

	TEST_CASE("find_solution of a variable-free equation has no solution") {
		tref eq;
		{
			use_hooks_guard<node_t> hooks_off(false);
			eq = tau::get(tau::wff, tau::get(tau::bf_eq, {
				tau::_1(sbf_type_id<node_t>()),
				tau::_0(sbf_type_id<node_t>()) }));
		}
		REQUIRE( tau::get(eq).child_is(tau::bf_eq) );
		auto s = find_solution<node_t>(eq);
		REQUIRE( s.has_value() );
		CHECK( !s.value().has_value() );
	}

	static solver_options sbf_options() {
		return { .mode = solver_mode::general,
			.type_id = sbf_type_id<node_t>() };
	}

	TEST_CASE("solve_system without an equality solves the inequalities") {
		equation_system<node_t> system;
		tref neq = eq_of("x : sbf != 0.");
		system.second.insert(neq);
		auto s = solve_system<node_t>(system, sbf_options());
		REQUIRE( s.has_value() );
		REQUIRE( s.value().has_value() );
		CHECK( check_solution<node_t>(neq, s.value().value()) );
	}

	TEST_CASE("an unrebuilt false inequality rules out both extreme seeds") {
		tref contradiction;
		{
			use_hooks_guard<node_t> hooks_off(false);
			tref zero = tau::_0(sbf_type_id<node_t>());
			contradiction = tau::build_bf_neq(zero, zero);
		}
		REQUIRE(tau::get(contradiction).child_is(tau::bf_neq));
		for (auto mode : { solver_mode::minimum, solver_mode::maximum }) {
			equation_system<node_t> system;
			system.second.insert(contradiction);
			system.second.insert(eq_of(mode == solver_mode::minimum
				? "x : sbf != 1." : "x : sbf != 0."));
			auto options = sbf_options();
			options.mode = mode;
			auto s = solve_system<node_t>(system, options);
			REQUIRE(s.has_value());
			CHECK_FALSE(s.value().has_value());
		}
	}

	TEST_CASE("solve_system without inequalities solves the equality") {
		equation_system<node_t> system;
		tref eq = eq_of("x : sbf = 0.");
		system.first = eq;
		auto s = solve_system<node_t>(system, sbf_options());
		REQUIRE( s.has_value() );
		REQUIRE( s.value().has_value() );
		CHECK( check_solution<node_t>(eq, s.value().value()) );
	}

	TEST_CASE("solve_system: an inequality the equality makes false") {
		// x = 0 leaves x != 0 no room
		equation_system<node_t> system;
		system.first = eq_of("x : sbf = 0.");
		system.second.insert(eq_of("x : sbf != 0."));
		auto s = solve_system<node_t>(system, sbf_options());
		REQUIRE( s.has_value() );
		CHECK( !s.value().has_value() );
	}
}

TEST_CASE("a minterm split without a constant reports an undecided coefficient") {
	const auto ty = sbf_type_id<node_t>();
	tref term = tau::build_bf_variable("x", ty);
	auto s = minterm_coefficient_value<node_t>(term);
	CHECK(s.has_error());
	CHECK_FALSE(s.has_value());
}

TEST_CASE("the atomless splitter ladder declines a nonconstant coefficient") {
	const auto ty = sbf_type_id<node_t>();
	tref term = tau::build_bf_variable("x", ty);
	solver_options options{ .type_id = ty };
	SUBCASE("coefficient") {
		auto s = atomless_coefficient_splitter<node_t>(term, options);
		REQUIRE(s.has_value());
		CHECK(s.value() == nullptr);
	}
	SUBCASE("bad") {
		auto s = atomless_bad_splitter<node_t>(term);
		REQUIRE(s.has_value());
		CHECK(s.value() == nullptr);
	}
}

TEST_SUITE("atomless_choose_value_ledger declines") {

	static tref sbf_one() {
		using node = tau_lang::node<bv, sbf_ba>;
		using tau = tree<node>;
		return tau::get(tau::bf, tau::get_ba_constant(typename tau::constant(sbf_splitter_one()), sbf_type<node>()));
	}

	static tref reduced(tref t) {
		return bf_reduce_canonical<node_t>()(t).value();
	}

	// The bf node of the constant {a}:sbf, in canonical form.
	static tref constant_a() {
		tref eq = get_nso_rr<node_t>(tau::get("x : sbf = {a}:sbf.")
			.value_or(nullptr)).value().main->get();
		tref c = tau::get(eq).find_top(is_child<node_t, tau::ba_constant>);
		REQUIRE( c != nullptr );
		return reduced(c);
	}

	static solver_options ledger_options(fresh_element_ledger& ledger) {
		return { .splitter_one = sbf_one(), .mode = solver_mode::general,
			.type_id = sbf_type_id<node_t>(), .ledger = &ledger };
	}

	TEST_CASE("a row whose cofactors are not complements") {
		fresh_element_ledger ledger;
		const size_t sbf = sbf_type_id<node_t>();
		std::vector<std::pair<tref, tref>> cofactors{
			{ tau::_0(sbf), constant_a() } };
		auto x = atomless_choose_value_ledger<node_t>(cofactors, sbf,
			ledger_options(ledger));
		REQUIRE( x.has_value() );
		CHECK( !x.value().has_value() );
	}

	// Not a decline: no size bounds the region, so it gives a value, and
	// the value is not {a}.
	TEST_CASE("the region gives a value") {
		fresh_element_ledger ledger;
		const size_t sbf = sbf_type_id<node_t>();
		tref a = constant_a();
		tref na = reduced((~tau::get(a)).get());
		std::vector<std::pair<tref, tref>> cofactors{ { a, na } };
		auto x = atomless_choose_value_ledger<node_t>(cofactors, sbf,
			ledger_options(ledger));
		REQUIRE( x.has_value() );
		REQUIRE( x.value().has_value() );
		tref v = x.value().value();
		tref differs = reduced(((tau::get(v) & tau::get(na))
			| (~tau::get(v) & tau::get(a))).get());
		CHECK_FALSE( tau::get(differs).equals_0() );
	}

	TEST_CASE("exclusions that leave no fresh region") {
		fresh_element_ledger ledger;
		const size_t sbf = sbf_type_id<node_t>();
		tref a = constant_a();
		tref na = reduced((~tau::get(a)).get());
		tref nna = reduced((~tau::get(na)).get());
		std::vector<std::pair<tref, tref>> cofactors{ { a, na }, { na, nna } };
		auto x = atomless_choose_value_ledger<node_t>(cofactors, sbf,
			ledger_options(ledger));
		REQUIRE( x.has_value() );
		CHECK( !x.value().has_value() );
	}
}

// A finite Boolean algebra built from src/boolean_algebras/_template: the
// four subsets of {a, b}. It is not atomless, so solve_inequality_system takes
// its minterm loop over it, and its `<` hook keeps an atom it cannot fold, so
// solve() takes its ordering branch. No in-tree algebra reaches either.
namespace idni::tau_lang {

/// @brief A subset of {a, b}: bit 0 is a, bit 1 is b.
struct quad {
	static constexpr const char* names[] = { "0", "a", "b", "1" };
	unsigned v = 0;
	// Copies made of a quad, so that a test can tell whether the constant
	// pool copies the values it holds; moves are not counted.
	static inline size_t copies = 0;
	quad() = default;
	explicit quad(unsigned value) : v(value) {}
	quad(const quad& other) : v(other.v) { ++copies; }
	quad(quad&&) = default;
	quad& operator=(const quad&) = default;
	quad& operator=(quad&&) = default;

	auto operator<=>(const quad&) const = default;
	// declaring operator==(bool) below would otherwise suppress this
	bool operator==(const quad&) const = default;
	bool operator==(bool b) const { return v == (b ? 3u : 0u); }

	quad operator~() const { return quad{ ~v & 3u }; }
	quad operator&(const quad& o) const { return quad{ v & o.v }; }
	quad operator|(const quad& o) const { return quad{ v | o.v }; }
	quad operator^(const quad& o) const { return quad{ v ^ o.v }; }
	quad operator+(const quad& o) const { return *this ^ o; }
};

inline std::ostream& operator<<(std::ostream& os, const quad& x) {
	return os << quad::names[x.v & 3u];
}

} // namespace idni::tau_lang

template<>
struct std::hash<idni::tau_lang::quad> {
	size_t operator()(const idni::tau_lang::quad& x) const noexcept {
		return x.v;
	}
};

namespace idni::tau_lang {

template <typename... PackBAs>
struct ba_descriptor<quad, node<PackBAs...>>
	: ba_descriptor_named<ba_descriptor<quad, node<PackBAs...>>,
		quad, node<PackBAs...>>
{
	using node_t = node<PackBAs...>;
	using named = ba_descriptor_named<ba_descriptor, quad, node_t>;
	using named::bf_constant;

	static constexpr const char* type_name = "quad";
	static constexpr int default_type_priority = 50;
	static constexpr bool atomless = false;
	static constexpr bool non_aba_omcat = false;

	static bool is_syntactic_one(const quad& x) { return x == true; }
	static bool is_syntactic_zero(const quad& x) { return x == false; }
	static result<bool> is_one(const quad& x) {
		return result<bool>{ x == true };
	}
	static result<bool> is_zero(const quad& x) {
		return result<bool>{ x == false };
	}
	static std::string literal_one(tref) { return "1"; }
	static std::string literal_zero(tref) { return "0"; }
	static result<quad> normalize(const quad& x) { return result<quad>{ x }; }
	// Neither atomless nor two-element, so it must split: 1 into a and b,
	// and every atom (or 0) into itself.
	static result<quad> splitter(const quad& x, splitter_type) {
		return result<quad>{ x.v == 3u ? quad{ 1 } : x };
	}
	static tref splitter_one(tref) { return bf_constant(quad{ 1 }); }

	// Its elimination row is the finite one: two atoms, a of weight 1 and
	// b of weight 2, so its values are the integers 0 .. 3.
	static size_t modular_width(size_t) { return 2; }
	// The two binary digits of the quad constant c, a bf or its child, b
	// first; nullopt for anything else.
	static std::optional<std::string> modular_bits(size_t, tref c) {
		using tau = tree<node_t>;
		const tau& t = tau::get(c);
		const tau& x = t.is(tau::bf) && t.has_child() ? t[0] : t;
		if (x.is(tau::bf_t)) return "11";
		if (x.is(tau::bf_f)) return "00";
		if (!x.is_ba_constant()) return std::nullopt;
		const auto k = x.get_ba_constant();
		const quad* q = std::get_if<quad>(&k);
		if (q == nullptr) return std::nullopt;
		return std::string{ (q->v & 2u) ? '1' : '0', (q->v & 1u) ? '1' : '0' };
	}
	// The quad constant of the two binary digits bits; nullptr when they
	// are not two binary digits.
	static tref modular_constant(size_t, std::string_view bits) {
		if (bits.size() != 2) return nullptr;
		for (char d : bits) if (d != '0' && d != '1') return nullptr;
		return bf_constant(quad{ (bits[0] == '1' ? 2u : 0u)
			| (bits[1] == '1' ? 1u : 0u) });
	}
	static tref simplify_symbol(tref sym) { return sym; }
	static result<tref> simplify_term(tref term) {
		return result<tref>{ term };
	}

	static result<typename node_t::constant_with_type> parse(
		const std::string& src, tref)
	{
		result<typename node_t::constant_with_type> r;
		for (unsigned v = 0; v != 4; ++v)
			if (src == quad::names[v]) return r.with_value(
				typed_pack_constant<quad, PackBAs...>(quad{ v }));
		r.error(code::parse_error, "not a quad literal",
			{{label::value, src}});
		return r;
	}
};

// x < y when x is a proper part of y. A comparison of two constants folds to
// T or F; any other is declined, so core keeps it as an atom.
template <typename... PackBAs>
struct ba_wff_hooks<quad, node<PackBAs...>> {
	using tau = tree<node<PackBAs...>>;

	static std::optional<quad> constant_of(const tau& t) {
		if (t.is(tau::bf_t)) return quad{ 3 };
		if (t.is(tau::bf_f)) return quad{ 0 };
		if (!t.is_ba_constant()) return std::nullopt;
		auto c = t.get_ba_constant();
		if (!std::holds_alternative<quad>(c)) return std::nullopt;
		return std::get<quad>(c);
	}

	// ch[0] is the bf_lt node; [i][0] is the i-th raw operand.
	static tref wff_lt(const tref* ch, tref r) {
		const auto x = constant_of(tau::get(ch[0])[0][0]);
		const auto y = constant_of(tau::get(ch[0])[1][0]);
		if (!x || !y) return nullptr;
		const bool lt = (*x & ~*y) == false && *x != *y;
		return tau::get(lt ? tau::_T() : tau::_F(), r);
	}
};

// The union-find type simplify_using_equality once kept a stack of, over
// this pack. The pack lives in this suite alone, so its copy constructor can
// be specialised here to count the terms each copy carries; no other suite
// sees the counter.
static size_t copied_equality_terms = 0;
using quad_equality_sets =
	union_find_with_sets<bool(tref, tref), node<quad, sbf_ba>>;
template <>
inline quad_equality_sets::union_find_with_sets(
	const quad_equality_sets& other)
	: parent(other.parent), next(other.next), _comp(other._comp)
{
	copied_equality_terms += parent.size();
}

static_assert(assert_pack_descriptors_complete<node<quad, sbf_ba>>(),
	"the descriptor of the test algebra quad is incomplete");

} // namespace idni::tau_lang

namespace {

using qnode = node<quad, sbf_ba>;
using qtau = tree<qnode>;

size_t quad_type_id() { return ba_type_id<quad, qnode>(); }

// tau_init names the types of the pack of the other suites only.
void quad_init() {
	static const bool named = tau_parser::instance().get_grammar()
		.add_dynamic("type_name", std::vector<std::string>{ "quad" })
		.has_value();
	REQUIRE( named );
}

// The formula of a one-atom spec over quad.
tref quad_atom(const char* src) {
	quad_init();
	auto spec = qtau::get(src);
	REQUIRE( spec.has_value() );
	auto rr = get_nso_rr<qnode>(spec.value());
	REQUIRE( rr.has_value() );
	return rr.value().main->get();
}

inequality_system<qnode> quad_system(std::initializer_list<tref> atoms) {
	inequality_system<qnode> sys;
	for (tref atom : atoms) sys.insert(atom);
	return sys;
}

// The constant v as a bf, the form of the splitter of one.
tref quad_bf(unsigned v) {
	return ba_descriptor<quad, qnode>::bf_constant(quad{ v });
}

solver_options quad_options(tref splitter_one) {
	return { .splitter_one = splitter_one, .mode = solver_mode::general,
		.type_id = quad_type_id() };
}

// Whether the atom holds under the solution, a variable the solution leaves
// free read as 0.
bool quad_holds(tref atom, const solution<qnode>& s) {
	tref ground = replace_free_vars_by<qnode>(
		rewriter::replace<qnode>(atom, s), qtau::_0_trimmed(quad_type_id()));
	auto v = bf_reduce_canonical<qnode>()(ground);
	return v.has_value() && qtau::get(v.value()).equals_T();
}

} // namespace

TEST_SUITE("simplify_using_equality over a finite algebra") {

	// Each disjunct sees the equalities of its enclosing conjunction and
	// adds its own. Opening a disjunct once copied the whole union-find,
	// so a formula with k disjuncts under u known terms cost k * u; a
	// disjunct now costs only what it adds, and nothing is copied.
	TEST_CASE("disjuncts inherit equality classes without copying them") {
		const size_t type = quad_type_id();
		const tref x = qtau::build_bf_variable("x", type);
		const tref y = qtau::build_bf_variable("y", type);
		const tref z = qtau::build_bf_variable("z", type);
		// x = 0 && (y = 0 && (z = y || z = 0) || y != 0 && z != 0)
		const tref f = qtau::build_wff_and(qtau::build_bf_eq_0(x),
			qtau::build_wff_or(
				qtau::build_wff_and(qtau::build_bf_eq_0(y),
					qtau::build_wff_or(qtau::build_bf_eq(z, y),
						qtau::build_bf_eq_0(z))),
				qtau::build_wff_and(qtau::build_bf_neq_0(y),
					qtau::build_bf_neq_0(z))));
		copied_equality_terms = 0;
		auto r = simplify_using_equality<qnode>(f);
		REQUIRE(r.has_value());
		CHECK(copied_equality_terms == 0);
	}
}

TEST_SUITE("the minterm loop over a finite algebra") {

	TEST_CASE("a minterm keeps a ground complement and drops only its literals") {
		tref neg, term, row;
		const size_t type = quad_type_id();
		const tref x = qtau::build_bf_variable("x", type);
		const tref y = qtau::build_bf_variable("y", type);
		const tref a = quad_bf(1);
		{
			// Preserve the syntax of a complement as a Tau constant does.
			use_hooks_guard<qnode> off(false);
			neg = qtau::build_bf_neg(a);
			term = qtau::build_bf_and(neg,
				qtau::build_bf_and(x, qtau::build_bf_neg(y)));
			row = qtau::build_bf_neq_0(term);
		}
		REQUIRE(qtau::get(neg).child_is(qtau::bf_neg));
		for (tref m : { term, row }) {
			const tref c = get_constant<qnode>(m, type);
			INFO( qtau::get(c).tree_to_str() );
			// The complement of {a} is {b}, whether folded or not. The
			// folded one is another node than the literal {b}: compared
			// by value and type.
			const bool kept = qtau::get(c).child_is(qtau::bf_neg);
			if (kept) {
				CHECK(qtau::subtree_equals(c, neg));
			} else {
				REQUIRE(qtau::get(c)[0].is_ba_constant());
				CHECK(std::get<quad>(qtau::get(c)[0]
					.get_ba_constant()) == quad{ 2 });
				CHECK(find_ba_type<qnode>(c) == type);
			}
			CHECK_EQ(get_exponent<qnode>(m).size(), 2u);
		}
	}

	TEST_CASE("a retained complement and its folded value denote the same atom") {
		const auto type = quad_type_id();
		const tref x = qtau::build_bf_variable("x", type);
		const tref a = quad_bf(1);
		tref old_row;
		{
			use_hooks_guard<qnode> off(false);
			old_row = qtau::build_bf_neq_0(qtau::build_bf_and(
				qtau::build_bf_neg(a), x));
		}
		// Both coefficients are b. Its only point cannot witness x
		// and its complement together, regardless of the spelling of b.
		const auto next = quad_atom("{b}:quad (x:quad)' != 0.");
		minterm_system<qnode> old;
		old.insert(old_row);
		auto answer = add_minterm_to_disjoint<qnode>(old, next, quad_options(a));
		REQUIRE(answer.has_value());
		CHECK_FALSE(answer.value().has_value());
	}

	// With either splitter of one the chosen atom itself is a witness.
	// Vary the name to exercise orders of the same three requirements.
	TEST_CASE("the first split must leave a witness for a later row") {
		for (std::string name : { "x", "y", "z", "v1" }) {
			const std::string x = name + ":quad";
			tref pos = quad_atom((x + " != 0.").c_str());
			tref neg = quad_atom(("(" + x + ")' != 0.").c_str());
			for (std::string atom : { "a", "b" }) {
				const auto row = "{" + atom + "}:quad " + x + " != 0.";
				tref forced = quad_atom(row.c_str());
				auto sys = quad_system({ pos, neg, forced });
				for (unsigned splitter : { 1u, 2u }) {
					CAPTURE(name);
					CAPTURE(atom);
					CAPTURE(splitter);
					auto s = solve_inequality_system<qnode>(
						sys, quad_options(quad_bf(splitter)));
					REQUIRE(s.has_value());
					CHECK(s.value().has_value());
					if (s.value())
						for (tref f : sys) CHECK(quad_holds(f, *s.value()));
				}
			}
		}
	}

	TEST_CASE("two independent components may need opposite orientations") {
		auto rows = quad_system({ quad_atom("{a}:quad x:quad != 0."),
			quad_atom("(x:quad)' != 0."), quad_atom("{b}:quad y:quad != 0."),
			quad_atom("(y:quad)' != 0.") });
		auto s = solve_minterms_on_two_parts<qnode>(rows, quad_options(quad_bf(1)));
		REQUIRE(s.has_value());
		REQUIRE(s.value().has_value());
		for (tref f : rows) CHECK(quad_holds(f, *s.value()));
	}

	TEST_CASE("three pairwise incompatible rows cannot use just two parts") {
		auto rows = quad_system({ quad_atom("x:quad y:quad != 0."),
			quad_atom("(x:quad)' != 0."), quad_atom("x:quad (y:quad)' != 0.") });
		auto s = solve_minterms_on_two_parts<qnode>(rows, quad_options(quad_bf(1)));
		REQUIRE(s.has_value());
		CHECK_FALSE(s.value().has_value());
	}

	TEST_CASE("quad is not atomless") {
		CHECK_FALSE( pack_type_is_atomless<qnode>(quad_type_id()) );
	}

	// The pool hands out the values it holds by reference: interning a
	// value it has and hashing a node that names one copy no value.
	TEST_CASE("a pool hit and a node hash read the constant without copying it") {
		const qnode::constant value{ quad{ 1 } };
		const size_t type = quad_type_id();
		const tref pooled = ba_constants<qnode>::get(value, type);
		REQUIRE( pooled != nullptr );
		const auto& v = qtau::get(pooled).value;
		quad::copies = 0;
		CHECK( ba_constants<qnode>::get(value, type) == pooled );
		CHECK( quad::copies == 0 );
		quad::copies = 0;
		CHECK( v.hashit() == v.hash );
		CHECK( quad::copies == 0 );
		quad::copies = 0;
		const auto shared = qtau::get(pooled).get_ba_constant_shared();
		// compared before CHECK, which might copy what it prints
		const bool read_back = std::get<quad>(*shared) == quad{ 1 };
		CHECK( quad::copies == 0 );
		CHECK( read_back );
	}

	// Control: the answers of the pool stay as they were. Another value
	// gets another node, a hit the same one, and both read back as
	// interned, by copy as well as shared.
	TEST_CASE("the pool keeps one node per value and reads each back") {
		const size_t type = quad_type_id();
		const tref a = ba_constants<qnode>::get(qnode::constant{ quad{ 1 } },
			type);
		const tref b = ba_constants<qnode>::get(qnode::constant{ quad{ 2 } },
			type);
		REQUIRE( a != nullptr );
		REQUIRE( b != nullptr );
		CHECK( a != b );
		CHECK( ba_constants<qnode>::get(qnode::constant{ quad{ 2 } }, type)
			== b );
		const size_t id = qtau::get(b).get_ba_constant_id();
		auto copy = ba_constants<qnode>::get(id);
		REQUIRE( copy.has_value() );
		CHECK( std::get<quad>(copy.value()) == quad{ 2 } );
		auto shared = ba_constants<qnode>::get_shared(id);
		REQUIRE( shared.has_value() );
		CHECK( std::get<quad>(*shared.value()) == quad{ 2 } );
		CHECK( std::get<quad>(qtau::get(a).get_ba_constant()) == quad{ 1 } );
		CHECK_FALSE( ba_constants<qnode>::get_shared(0).has_value() );
	}

	// x != 0 and x' != 0 ask for a value strictly inside 1: the minterms x
	// and x' both have the coefficient 1, which only the splitter of one
	// parts. Without it the search cannot tell that 1 is no atom, so it
	// answers an error naming the unsplit element, never "no solution":
	// x = a is one.
	TEST_CASE("a value strictly inside 1 needs the splitter of one") {
		auto sys = quad_system({ quad_atom("x:quad != 0."),
			quad_atom("(x:quad)' != 0.") });
		auto with = solve_inequality_system<qnode>(sys,
			quad_options(quad_bf(1)));
		REQUIRE( with.has_value() );
		REQUIRE( with.value().has_value() );
		for (tref atom : sys) CHECK( quad_holds(atom, with.value().value()) );
		auto without = solve_inequality_system<qnode>(sys,
			quad_options(nullptr));
		CHECK_FALSE( without.has_value() );
		CHECK( report_has_code(without.report(),
			code::unsupported_operation) );
	}

	// x | y != 0 and x y != 0: each choice of a minterm of x | y other than
	// x y needs the splitter of one; the loop goes on to x y, which needs
	// none.
	TEST_CASE("without a splitter the loop goes on to a choice that needs none") {
		auto sys = quad_system({ quad_atom("x:quad | y:quad != 0."),
			quad_atom("x:quad y:quad != 0.") });
		auto s = solve_inequality_system<qnode>(sys, quad_options(nullptr));
		REQUIRE( s.has_value() );
		REQUIRE( s.value().has_value() );
		for (tref atom : sys) CHECK( quad_holds(atom, s.value().value()) );
	}

	// {a} x != 0 and {a} x' != 0: x would hold the atom a and lack it. The
	// coefficients are both a, which the declared splitter gives back as an
	// atom, so the failed search refutes the system.
	TEST_CASE("an atom asked of x and of x' has no solution") {
		auto sys = quad_system({ quad_atom("{a}:quad x:quad != 0."),
			quad_atom("{a}:quad (x:quad)' != 0.") });
		for (tref one : { quad_bf(1), tref{} }) {
			const bool with_splitter = one != nullptr;
			CAPTURE( with_splitter );
			auto s = solve_inequality_system<qnode>(sys, quad_options(one));
			REQUIRE( s.has_value() );
			CHECK_FALSE( s.value().has_value() );
		}
	}

	TEST_CASE("a ground disjunction is evaluated before the coefficient zero test") {
		const tref a = quad_bf(1), b = quad_bf(2);
		tref product;
		{
			use_hooks_guard<qnode> off(false);
			const tref c = qtau::build_bf_or(a, qtau::build_bf_neg(b));
			product = qtau::build_bf_and(c, b);
		}
		// (a | b') b = a b = 0 in the four-element algebra.
		auto zero = minterm_is_zero<qnode>(qtau::get(product));
		REQUIRE(zero.has_value());
		CHECK(zero.value());
	}

	// x & {a} != {a} says that x lacks a. Read by its left side alone, as
	// x & {a} != 0, it would say that x holds a.
	TEST_CASE("an inequality l != r is solved as l + r != 0") {
		tref neq = quad_atom("x:quad & {a}:quad != {a}:quad.");
		const auto& atom = qtau::get(neq)[0];
		REQUIRE( atom.is(qtau::bf_neq) );
		REQUIRE_FALSE( qtau::get(atom.second()).equals_0() );
		auto s = solve_inequality_system<qnode>(quad_system({ neq }),
			quad_options(quad_bf(1)));
		REQUIRE( s.has_value() );
		REQUIRE( s.value().has_value() );
		CHECK( quad_holds(neq, s.value().value()) );
	}

	// x | {a} != x & {b}: the sides differ by a wherever x lies, so the row
	// folds to the constant a and holds for every x.
	TEST_CASE("a row that folds to a constant other than 0 holds for every x") {
		tref neq = quad_atom("x:quad | {a}:quad != x:quad & {b}:quad.");
		auto s = solve_inequality_system<qnode>(quad_system({ neq }),
			quad_options(nullptr));
		REQUIRE( s.has_value() );
		REQUIRE( s.value().has_value() );
		CHECK( quad_holds(neq, s.value().value()) );
	}

	// A row a caller decided already: T asks nothing, F leaves no solution.
	TEST_CASE("a row decided already") {
		tref neq = quad_atom("x:quad != 0.");
		auto sys = quad_system({ neq, qtau::_T() });
		auto s = solve_inequality_system<qnode>(sys, quad_options(nullptr));
		REQUIRE( s.has_value() );
		REQUIRE( s.value().has_value() );
		CHECK( quad_holds(neq, s.value().value()) );
		sys.insert(qtau::_F());
		auto f = solve_inequality_system<qnode>(sys, quad_options(nullptr));
		REQUIRE( f.has_value() );
		CHECK_FALSE( f.value().has_value() );
	}
}

TEST_CASE("atomless ordering distinguishes types hidden in the ordinary spelling") {
	// x:sbf and x:bv[8] print alike; their order must not depend on the
	// order the solver happened to collect them in.
	tref a = tau::build_bf_variable("x", sbf_type_id<node_t>());
	tref b = tau::build_bf_variable("x", bv_type_id<node_t>(8));
	REQUIRE(tau::get(a).to_str() == tau::get(b).to_str());
	CHECK(atomless_stable_sort<node_t>({a, b}) ==
		atomless_stable_sort<node_t>({b, a}));
}

TEST_SUITE("the ordering branch over a finite algebra") {

	// The rest, x != 0, x' != 0 and y' = 0, holds for y = 1 and x = a or
	// x = b, which the minterm loop finds with the splitter of one only
	// (without it, the rest is undecided, never refuted); both lie below
	// y. (x < 1 itself is built as x' != 0, no ordering atom.)
	TEST_CASE("an ordering atom the solution of the rest meets") {
		tref lt = quad_atom("x:quad < y:quad.");
		REQUIRE( is_ordering_atom<qnode>(lt) );
		equations<qnode> eqs;
		for (tref atom : { quad_atom("x:quad != 0."),
			quad_atom("(x:quad)' != 0."), quad_atom("(y:quad)' = 0."), lt })
				eqs.insert(atom);
		auto with = solve<qnode>(eqs, quad_options(quad_bf(1)));
		REQUIRE( with.has_value() );
		REQUIRE( with.value().has_value() );
		for (tref atom : eqs) CHECK( quad_holds(atom, with.value().value()) );
		auto without = solve<qnode>(eqs, quad_options(nullptr));
		CHECK_FALSE( without.has_value() );
		CHECK( report_has_code(without.report(),
			code::unsupported_operation) );
	}

	// The rest, x != 0 and y' = 0, is solved first by x = y = 1, which fails
	// x < y. Kept off 1, x takes a or b, with the splitter of one only, and
	// both lie below y = 1. Without it, x kept off 1 is undecided.
	TEST_CASE("an ordering atom another solution of the rest meets") {
		tref lt = quad_atom("x:quad < y:quad.");
		REQUIRE( is_ordering_atom<qnode>(lt) );
		equations<qnode> eqs;
		for (tref atom : { quad_atom("x:quad != 0."),
			quad_atom("(y:quad)' = 0."), lt }) eqs.insert(atom);
		auto with = solve<qnode>(eqs, quad_options(quad_bf(1)));
		REQUIRE( with.has_value() );
		REQUIRE( with.value().has_value() );
		for (tref atom : eqs) CHECK( quad_holds(atom, with.value().value()) );
		auto without = solve<qnode>(eqs, quad_options(nullptr));
		CHECK_FALSE( without.has_value() );
		CHECK( report_has_code(without.report(),
			code::unsupported_operation) );
	}

	// x != 0 and x < {a}: only 0 lies below the atom a, which x != 0
	// excludes. The solver does not know the order quad defines, so the
	// solutions of the rest it tries prove nothing: the system is
	// undecided, an error, and not "no solution".
	TEST_CASE("an ordering atom no solution tried meets is undecided") {
		tref lt = quad_atom("x:quad < {a}:quad.");
		REQUIRE( is_ordering_atom<qnode>(lt) );
		equations<qnode> eqs;
		eqs.insert(quad_atom("x:quad != 0."));
		eqs.insert(lt);
		auto s = solve<qnode>(eqs, quad_options(quad_bf(1)));
		CHECK_FALSE( s.has_value() );
		CHECK( report_has_code(s.report(), code::solver_error) );
		CHECK_FALSE( report_has_code(s.report(), code::unsat) );
	}

	// x != 0 and x < y: x = a and y = 1 solve it, but the rest, x != 0,
	// leaves y free, so no solution of the rest is checked against x < y
	// with a value of y. Answering no solution was wrong; the system is
	// undecided.
	TEST_CASE("an ordering atom over a variable the rest leaves free is "
		"not refuted")
	{
		tref lt = quad_atom("x:quad < y:quad.");
		REQUIRE( is_ordering_atom<qnode>(lt) );
		equations<qnode> eqs;
		eqs.insert(quad_atom("x:quad != 0."));
		eqs.insert(lt);
		auto s = solve<qnode>(eqs, quad_options(quad_bf(1)));
		if (s.has_value()) {
			REQUIRE( s.value().has_value() );
			for (tref atom : eqs)
				CHECK( quad_holds(atom, s.value().value()) );
		} else CHECK( report_has_code(s.report(), code::solver_error) );
	}

	// Two paths: x != 0 && x < {a}, which solve over its atoms leaves
	// undecided (above), and y != 0, which has a solution: the other path
	// answers. A path solve leaves undecided is passed over, as one the
	// point solver cannot decide; its error stopped the whole answer. Over
	// quad the formula's own normalization already refutes that path, so
	// this case guards the answer of the two paths in every order rather
	// than reaching the undecided path.
	TEST_CASE("a path whose ordering atoms are undecided gives way to "
		"another path")
	{
		// alone, the path has no solution (only 0 lies below {a})
		tref alone = quad_atom("x:quad != 0 && x:quad < {a}:quad.");
		auto u = solve<qnode>(alone, quad_options(quad_bf(1)));
		CHECK_FALSE( u.has_value() );
		// the paths are taken in an order of their own: each name and
		// each order of the two paths
		for (const char* src : {
			"(x:quad != 0 && x:quad < {a}:quad) || y:quad != 0.",
			"y:quad != 0 || (x:quad != 0 && x:quad < {a}:quad).",
			"(y:quad != 0 && y:quad < {a}:quad) || x:quad != 0.",
			"x:quad != 0 || (y:quad != 0 && y:quad < {a}:quad).",
			"(z:quad != 0 && z:quad < {a}:quad) || b:quad != 0.",
			"(b:quad != 0 && b:quad < {a}:quad) || z:quad != 0." })
		{
			CAPTURE(src);
			tref fm = quad_atom(src);
			auto s = solve<qnode>(fm, quad_options(quad_bf(1)));
			REQUIRE( s.has_value() );
			CHECK( quad_holds(fm, s.value()) );
		}
	}

	// The rest has no solution: x != 0 and x = 0. Every solution of the
	// system solves the rest, so this is a proof of no solution.
	TEST_CASE("an ordering atom beside a rest without solutions has none") {
		tref lt = quad_atom("x:quad < y:quad.");
		REQUIRE( is_ordering_atom<qnode>(lt) );
		equations<qnode> eqs;
		eqs.insert(quad_atom("x:quad != 0."));
		eqs.insert(quad_atom("x:quad = 0."));
		eqs.insert(lt);
		auto s = solve<qnode>(eqs, quad_options(quad_bf(1)));
		REQUIRE( s.has_value() );
		CHECK_FALSE( s.value().has_value() );
	}
}

// The per-coordinate atomless decode takes the zero of a coordinate no atom
// names alone. For `o1 & o2 != 0` that zero makes the atom false, although
// o1 = o2 = 1 satisfies it, so the decode has to find values anyway.
TEST_SUITE("atomless_decode_coordinates") {
	static result<std::optional<solution<node_t>>> decode_atom(
		const char* src)
	{
		tref atom = get_nso_rr<node_t>(tau::get(src).value_or(nullptr))
			.value().main->get();
		trefs coords;
		for (tref v : get_free_vars<node_t>(atom)) coords.push_back(v);
		fresh_element_ledger ledger;
		return atomless_decode_coordinates<node_t>({ atom }, coords,
			ledger);
	}

	TEST_CASE("a conjunction needing a nonzero first coordinate") {
		auto r = decode_atom("o1[0]:tau & o2[0]:tau != 0.");
		REQUIRE( r.has_value() );
		REQUIRE( r.value().has_value() );
		CHECK( r.value()->size() == 2 );
	}

	TEST_CASE("control: a plain disequality of two coordinates") {
		auto r = decode_atom("o1[0]:tau != o2[0]:tau.");
		REQUIRE( r.has_value() );
		REQUIRE( r.value().has_value() );
		CHECK( r.value()->size() == 2 );
	}

	TEST_CASE("control: an unsatisfiable atom still gives no values") {
		auto r = decode_atom("o1[0]:tau & o1[0]:tau' != 0.");
		REQUIRE( r.has_value() );
		CHECK_FALSE( r.value().has_value() );
	}
}

// ledger_commit_witness registers a committed value under its address
// (fresh_element_ledger::committed_index), so it must root the node for the
// rest of the run: a sweep frees every node no handle roots, and the tree
// store hands a freed slot to the next node it builds, which would then read
// as committed. atomless_decode_coordinates commits through it with raw
// trefs only, so the pin has to come from ledger_commit_witness itself.
//
// ORDER-SENSITIVE: this suite sweeps the process-wide node table with an
// empty keep set, so anything a later case in this binary still held as a
// raw tref would be freed under it. Keep it last in the file.
TEST_SUITE("ledger_commit_witness roots what it commits") {
	TEST_CASE("a committed value survives a gc sweep") {
		const size_t sbf = sbf_type_id<node_t>();
		tref eq = get_nso_rr<node_t>(tau::get("x : sbf = {a}:sbf.")
			.value_or(nullptr)).value().main->get();
		tref a = tau::get(eq).find_top(is_child<node_t, tau::ba_constant>);
		REQUIRE( a != nullptr );
		// {a}' folds to one new constant: built here, and held by
		// nothing but this raw tref.
		tref v = bf_reduce_canonical<node_t>()(
			(~tau::get(a)).get()).value();
		REQUIRE( tau::get(v).child_is(tau::ba_constant) );
		fresh_element_ledger ledger;
		auto committed = ledger_commit_witness<node_t>(ledger, v, sbf);
		REQUIRE( committed.has_value() );
		REQUIRE( ledger.is_committed(v) );
		const size_t m_before = tau::m_size();
		std::unordered_set<tref> keep;
		bintree<node_t>::gc(keep);
		// gc() fills `keep` with the survivors only when it sweeps
		REQUIRE( tau::m_size() < m_before );
		CHECK( keep.contains(v) );
	}
}
