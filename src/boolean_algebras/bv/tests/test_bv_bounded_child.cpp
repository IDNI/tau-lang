// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

#include "boolean_algebras/bv/bv_ba.h"

namespace {

cvc5::Sort bv_sort(uint32_t w) { return cvc5_term_manager.mkBitVectorSort(w); }

cvc5::Term bv_value(uint32_t w, uint64_t v) {
	return cvc5_term_manager.mkBitVector(w, v);
}

// x * 1 = x, a zero low byte extends to 256, and no unsigned
// integer can be both below 3 and above 200.
std::vector<std::pair<cvc5::Term, bv_sat_status>> questions() {
	auto& tm = cvc5_term_manager;
	using K = cvc5::Kind;
	cvc5::Term c = tm.mkConst(bv_sort(8), "o1[t-1]");
	cvc5::Term x = tm.mkVar(bv_sort(8), "x");
	cvc5::Term y = tm.mkVar(bv_sort(8), "y");
	cvc5::Term z = tm.mkVar(bv_sort(16), "z");
	cvc5::Term nibble = tm.mkConst(bv_sort(4), "n");
	cvc5::Term product = tm.mkTerm(K::BITVECTOR_MULT, { x, y });
	cvc5::Term all_ex = tm.mkTerm(K::FORALL, {
		tm.mkTerm(K::VARIABLE_LIST, { x }),
		tm.mkTerm(K::EXISTS, { tm.mkTerm(K::VARIABLE_LIST, { y }),
			tm.mkTerm(K::EQUAL, { product, x }) }) });
	cvc5::Term low = tm.mkTerm(tm.mkOp(K::BITVECTOR_EXTRACT, { 7, 0 }), { z });
	cvc5::Term wide = tm.mkTerm(tm.mkOp(K::BITVECTOR_ZERO_EXTEND, { 8 }),
		{ c });
	cvc5::Term extended = tm.mkTerm(K::EXISTS, {
		tm.mkTerm(K::VARIABLE_LIST, { z }),
		tm.mkTerm(K::AND, {
			tm.mkTerm(K::EQUAL, { low, c }),
			tm.mkTerm(K::BITVECTOR_ULT, { wide, z }),
			tm.mkBoolean(true) }) });
	cvc5::Term unsat = tm.mkTerm(K::AND, {
		tm.mkTerm(K::BITVECTOR_ULT, { c, bv_value(8, 3) }),
		tm.mkTerm(K::BITVECTOR_UGT, { c, bv_value(8, 200) }),
		tm.mkTerm(K::DISTINCT, { nibble, bv_value(4, 9) }) });
	return { { all_ex, bv_sat_status::sat }, { extended, bv_sat_status::sat },
		{ unsat, bv_sat_status::unsat } };
}

} // namespace

TEST_SUITE("bounded child") {

	// Repeating an underconstrained search cannot prove independence of
	// allocation history. Check the invariant the fresh manager needs:
	// distinct constants stay distinct and every reference to one of them
	// reaches the same copy, including under an indexed operator.
	TEST_CASE("a model question keeps sharing and separates equal names") {
		using K = cvc5::Kind;
		auto& tm = cvc5_term_manager;
		auto a = tm.mkConst(bv_sort(8), "same");
		auto b = tm.mkConst(bv_sort(8), "same");
		auto low = tm.mkTerm(tm.mkOp(K::BITVECTOR_EXTRACT, { 3, 0 }), { a });
		auto q = tm.mkTerm(K::AND, {
			tm.mkTerm(K::DISTINCT, { a, b }),
			tm.mkTerm(K::EQUAL, { low, bv_value(4, 9) }) });
		cvc5::TermManager local;
		const auto copy = cvc5_copy_bv_terms(q, local);
		const auto& term = copy.at(q.getId());
		CHECK(term[0][0] == term[1][0][0]);
		CHECK(term[0][0] != term[0][1]);
		cvc5_solver solver(local);
		config_cvc5_solver(solver);
		solver.assertFormula(term);
		REQUIRE(solver.checkSat().isSat());
		CHECK(solver.getValue(copy.at(low.getId())).getBitVectorValue(2) == "1001");
	}

	// The same questions exercise the model copy and the solver options
	// under a command clock, in the process or in a child (bv_slice_first).
	TEST_CASE("quantifiers and indexed operators survive the model copy") {
		const auto before = cvc5_options;
		for (const auto& [q, expected] : questions()) {
			cvc5::TermManager local;
			const auto copy = cvc5_copy_bv_terms(q, local);
			const auto& term = copy.at(q.getId());
			CHECK(term.toString() == q.toString());
			for (auto set : { cvc5_option_set::baseline,
					cvc5_option_set::ext_rewrite_no_models }) {
				auto holding = [&] {
					auto solver = std::make_unique<cvc5_solver>(local);
					config_cvc5_solver(*solver, true, q.getKind() == cvc5::Kind::FORALL, set);
					solver->assertFormula(term);
					return solver;
				};
				using clock = std::chrono::steady_clock;
				limits_scope command(clock::now() + std::chrono::seconds(60));
				bool cut = false;
				CHECK(bv_check_sat(*holding(), clock::time_point::max(),
					cut, false, holding) == expected);
				CHECK_FALSE(cut);
			}
		}
		CHECK(cvc5_options == before);
	}

	// Only a check made in this process leaves a model in its solver.
	TEST_CASE("a small check under a command clock starts no child") {
		auto& tm = cvc5_term_manager;
		const auto c = tm.mkConst(bv_sort(8), "small");
		auto holding = [&] {
			auto solver = std::make_unique<cvc5_solver>();
			config_cvc5_solver_quantifier_free(*solver);
			solver->setOption("produce-models", "true");
			solver->assertFormula(tm.mkTerm(cvc5::Kind::EQUAL, {
				make_bitvector_mul(c, c), bv_value(8, 9) }));
			return solver;
		};
		const auto solver = holding();
		using clock = std::chrono::steady_clock;
		limits_scope command(clock::now() + std::chrono::seconds(60));
		bool cut = false;
		CHECK(bv_check_sat(*solver, clock::time_point::max(), cut, false,
			holding) == bv_sat_status::sat);
		CHECK_NOTHROW(solver->getValue(c));
	}

	TEST_CASE("a quantifier-free question uses the eager solver") {
		auto& tm = cvc5_term_manager;
		using K = cvc5::Kind;
		cvc5::Term c = tm.mkConst(bv_sort(8), "o1[0]");
		cvc5::Term sat = tm.mkTerm(K::AND, {
			tm.mkTerm(K::BITVECTOR_UGT, { c, bv_value(8, 3) }),
			tm.mkTerm(K::BITVECTOR_ULT, { c, bv_value(8, 200) }) });
		cvc5::Term unsat = tm.mkTerm(K::AND, {
			tm.mkTerm(K::BITVECTOR_ULT, { c, bv_value(8, 3) }),
			tm.mkTerm(K::BITVECTOR_UGT, { c, bv_value(8, 200) }) });
		for (const auto& [q, verdict] : { std::pair{ sat, bv_sat_status::sat },
			std::pair{ unsat, bv_sat_status::unsat } })
		{
			cvc5_solver solver;
			config_cvc5_solver_quantifier_free(solver);
			solver.assertFormula(q);
			CHECK(bv_status_of(solver.checkSat()) == verdict);
		}
	}

	// A missing optional used to tell both the verdict and model paths
	// to run the same failing search again inside the user's process.
	TEST_CASE("an exited solver child stops the search and leaves the next question usable") {
		if (!bounded_calls_available()) return;
		const auto never = std::chrono::steady_clock::time_point::max();
		bool cut = false;
		const auto failed = bv_child_check([]() -> bv_sat_status {
			std::_Exit(7);
		}, never, cut, false);
		auto failure = take_pending_report();
		CHECK(failed == bv_sat_status::unknown);
		CHECK_FALSE(cut);
		CHECK(time_budget_exhausted().empty());
		CHECK(report_has_code(failure, code::internal_error));
		CHECK(report_attr_value(failure, tau_lang::label::exit_code) == 7);
		CHECK(bv_child_check([] { return bv_sat_status::sat; },
			never, cut, false) == bv_sat_status::sat);
	}

#ifdef TAU_HAS_BOUNDED_CALL
	TEST_CASE("a child that fails reading the model requests no in-process retry") {
		// Decision-only cvc5 forbids getValue. The child reaches sat,
		// but cannot send a model and must not send a sat verdict alone.
		cvc5_solver solver;
		config_cvc5_solver_quantifier_free(solver);
		const auto x = cvc5_term_manager.mkConst(bv_sort(8), "x");
		solver.assertFormula(make_term_equal(x, bv_value(8, 7)));
		bool cut = false;
		bv_child_values values;
		auto status = values.check(solver, {x},
			std::chrono::steady_clock::time_point::max(), cut, false);
		auto failure = take_pending_report();
		CHECK(status == bv_sat_status::unknown);
		CHECK_FALSE(cut);
		CHECK(report_has_code(failure, code::internal_error));
	}
#endif

	// A child that ended without an answer met no limit of the user's, and
	// is no verdict: it gives unknown and an internal_error that carries the
	// child's error, notes no time budget (it was noted as one, and the
	// command answered a time limit nobody set), and its question is not
	// asked in the process, where cvc5 stops at no limit of the command and
	// a crash of it ends the process.
	TEST_CASE("a dead child gives an internal error, no budget, no retry") {
		take_time_budget_exhausted();
		take_time_budget_report();
		bool ran_out = false;
		bounded_outcome dead;
		dead.rep.error(code::runtime_error, "child exited",
			{{ tau_lang::label::exit_code, size_t{3} }});
		report failure;
		CHECK( bv_bounded_verdict(std::move(dead), ran_out, failure)
			== bv_sat_status::unknown );
		CHECK_FALSE( ran_out );
		CHECK( time_budget_exhausted().empty() );
		CHECK_FALSE( take_time_budget_report().has_error() );
		CHECK( failure.has_error() );
		CHECK( report_has_code(failure, code::internal_error) );
		// the child's own error travels with it
		CHECK( report_attr_value(failure, tau_lang::label::exit_code)
			== 3 );
		// a byte that is no verdict is no answer either
		bounded_outcome garbled;
		garbled.status = bounded_outcome::done;
		garbled.value = 9;
		report garbled_failure;
		CHECK( bv_bounded_verdict(std::move(garbled), ran_out,
			garbled_failure) == bv_sat_status::unknown );
		CHECK_FALSE( ran_out );
		CHECK( time_budget_exhausted().empty() );
		CHECK( report_has_code(garbled_failure, code::internal_error) );
	}

	// A child killed at its bound passed the time the user gave the
	// question: that stays unknown and notes the budget, with the child's
	// error, for the boundary of the unit of work to answer.
	TEST_CASE("a child past its bound notes the time budget") {
		take_time_budget_exhausted();
		take_time_budget_report();
		bool ran_out = false;
		report failure;
		bounded_outcome out;
		out.status = bounded_outcome::timed_out;
		out.rep.error(code::runtime_error, "child timed out",
			{{ tau_lang::label::timeout, size_t{1} }});
		CHECK( bv_bounded_verdict(std::move(out), ran_out, failure)
			== bv_sat_status::unknown );
		CHECK_FALSE( failure.has_error() );
		CHECK( ran_out );
		CHECK( take_time_budget_exhausted() == bv_solve_timeout_message() );
		auto rep = take_time_budget_report();
		CHECK( rep.has_error() );
		CHECK( report_attr_value(rep, tau_lang::label::timeout) == 1 );
	}
}
