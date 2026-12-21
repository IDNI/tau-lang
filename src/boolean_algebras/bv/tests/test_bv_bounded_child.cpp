// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

#include "boolean_algebras/bv/bv_ba.h"
#include "bounded_child.h"

#include <filesystem>
#include <fstream>
#include <thread>

namespace {

// jobs of this suite's own children
std::optional<uint8_t> sleep_job(const std::string&) {
	std::this_thread::sleep_for(std::chrono::seconds(30));
	return 0;
}
std::optional<uint8_t> exit_job(const std::string&) { std::_Exit(3); }
std::optional<uint8_t> echo_job(const std::string& request) {
	return static_cast<uint8_t>(request.size());
}
[[maybe_unused]] const bool jobs_registered = (register_bounded_child("test-sleep", &sleep_job),
	register_bounded_child("test-exit", &exit_job),
	register_bounded_child("test-echo", &echo_job), true);

cvc5::Sort bv_sort(uint32_t w) { return cvc5_term_manager.mkBitVectorSort(w); }

cvc5::Term bv_value(uint32_t w, uint64_t v) {
	return cvc5_term_manager.mkBitVector(w, v);
}

// the verdict of @p q in this process, as bv_check_sat asks it
bv_sat_status in_process(const cvc5::Term& q, bool alternating,
	cvc5_option_set set = cvc5_options)
{
	cvc5::Solver solver(cvc5_term_manager);
	config_cvc5_solver(solver, true, alternating, set);
	solver.assertFormula(q);
	auto r = solver.checkSat();
	return r.isSat() ? bv_sat_status::sat
		: r.isUnknown() ? bv_sat_status::unknown : bv_sat_status::unsat;
}

// Questions over every shape the text carries: free constants, bound
// variables of both quantifiers, values, Booleans and indexed operators.
std::vector<std::pair<cvc5::Term, bool>> questions() {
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
	return { { all_ex, true }, { extended, false }, { unsat, false } };
}

} // namespace

TEST_SUITE("bounded child") {

	// Bit-blasting a product of two open values is factoring: a nonlinear
	// question is bounded with binders or without, a linear one is not.
	TEST_CASE("a question is bounded when it is nonlinear") {
		auto& tm = cvc5_term_manager;
		using K = cvc5::Kind;
		cvc5::Term x = tm.mkConst(bv_sort(48), "x");
		cvc5::Term y = tm.mkConst(bv_sort(48), "y");
		cvc5::Term product = tm.mkTerm(K::EQUAL, {
			tm.mkTerm(K::BITVECTOR_MULT, { x, y }), bv_value(48, 77) });
		CHECK(bv_needs_bound(product));
		cvc5::Term scaled = tm.mkTerm(K::EQUAL, {
			tm.mkTerm(K::BITVECTOR_MULT, { x, bv_value(48, 3) }),
			bv_value(48, 77) });
		CHECK_FALSE(bv_needs_bound(scaled));
		cvc5::Term sum = tm.mkTerm(K::EQUAL, {
			tm.mkTerm(K::BITVECTOR_ADD, { x, y }), bv_value(48, 77) });
		CHECK_FALSE(bv_needs_bound(sum));
	}

	TEST_CASE("a cvc5 term built again from its text is the same term") {
		for (const auto& [q, alternating] : questions()) {
			auto text = cvc5_term_to_text(q);
			REQUIRE( text.has_value() );
			auto back = cvc5_term_from_text(*text);
			REQUIRE( back.has_value() );
			CHECK( back->toString() == q.toString() );
			CHECK( in_process(*back, alternating)
				== in_process(q, alternating) );
		}
	}

	TEST_CASE("broken text builds no term") {
		CHECK( !cvc5_term_from_text("").has_value() );
		CHECK( !cvc5_term_from_text("2\nx").has_value() );
		auto text = cvc5_term_to_text(questions()[0].first);
		REQUIRE( text.has_value() );
		CHECK( !cvc5_term_from_text(text->substr(0, text->size() / 2))
			.has_value() );
	}

	TEST_CASE("a term of another sort gives no text") {
		auto& tm = cvc5_term_manager;
		cvc5::Term i = tm.mkConst(tm.getIntegerSort(), "i");
		CHECK( !cvc5_term_to_text(tm.mkTerm(cvc5::Kind::EQUAL,
			{ i, tm.mkInteger(1) })).has_value() );
	}

	TEST_CASE("the child job decides a question as the process does") {
		for (const auto& [q, alternating] : questions()) {
			auto request = bv_check_sat_request(q, alternating, false);
			REQUIRE( request.has_value() );
			auto v = bv_check_sat_child(*request);
			REQUIRE( v.has_value() );
			CHECK( static_cast<bv_sat_status>(*v)
				== in_process(q, alternating) );
		}
		CHECK( !bv_check_sat_child("99 0 0\n1\n").has_value() );
		CHECK( !bv_check_sat_child("0 0\n1\n").has_value() );
	}

	// The quantifier-free decision (bv_quantifier_free_decision) sends the
	// child a binder-free question with the flag that sets its solver up
	// as config_cvc5_solver_quantifier_free does.
	TEST_CASE("the child job decides a quantifier-free question") {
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
			auto request = bv_check_sat_request(q, false, true);
			REQUIRE( request.has_value() );
			CHECK( request->find(" 0 1\n") != std::string::npos );
			auto v = bv_check_sat_child(*request);
			REQUIRE( v.has_value() );
			CHECK( static_cast<bv_sat_status>(*v) == verdict );
		}
	}

	TEST_CASE("the child job decides under the set of its request") {
		const auto set = cvc5_option_set::ext_rewrite_no_models;
		const auto before = cvc5_options;
		for (const auto& [q, alternating] : questions()) {
			auto request = bv_check_sat_request(q, alternating, false, set);
			REQUIRE( request.has_value() );
			CHECK( request->starts_with("10 ") );
			auto v = bv_check_sat_child(*request);
			REQUIRE( v.has_value() );
			CHECK( static_cast<bv_sat_status>(*v)
				== in_process(q, alternating, set) );
		}
		CHECK( cvc5_options == before );
	}

	TEST_CASE("a question is decided in a new process of this program") {
		REQUIRE( bounded_children_available() );
		for (const auto& [q, alternating] : questions()) {
			auto request = bv_check_sat_request(q, alternating, false);
			REQUIRE( request.has_value() );
			auto out = run_bounded_child("bv-check-sat", *request, 60'000);
			REQUIRE( out.status == bounded_outcome::done );
			CHECK( static_cast<bv_sat_status>(out.value)
				== in_process(q, alternating) );
		}
	}

	// The answer of a child is one byte, so the model of a question
	// solved there (bv_model) comes back in a file of the parent: one
	// value per free constant, in the order bv_free_constants gives,
	// which the text of the question keeps.
	TEST_CASE("a model is solved in a new process of this program") {
		REQUIRE( bounded_children_available() );
		auto& tm = cvc5_term_manager;
		using K = cvc5::Kind;
		cvc5::Term x = tm.mkConst(bv_sort(8), "x");
		cvc5::Term y = tm.mkConst(bv_sort(8), "y");
		auto between = [&](const cvc5::Term& v, uint64_t hi) {
			return tm.mkTerm(K::AND, {
				tm.mkTerm(K::BITVECTOR_UGT, { v, bv_value(8, 1) }),
				tm.mkTerm(K::BITVECTOR_ULT, { v, bv_value(8, hi) }) });
		};
		// factors of 143 below hi: 11 and 13 below 16, none below 11
		auto factors = [&](uint64_t hi) {
			return tm.mkTerm(K::AND, {
				tm.mkTerm(K::EQUAL, {
					tm.mkTerm(K::BITVECTOR_MULT, { x, y }),
					bv_value(8, 143) }),
				between(x, hi), between(y, hi) });
		};
		auto file = idni::fs::temp_file::create("tau_test_bv_model", "");
		REQUIRE( file.has_value() );
		const std::string& path = file.value().path();
		cvc5::Term sat = factors(16);
		auto constants = bv_free_constants(sat);
		REQUIRE( constants.size() == 2 );
		auto text = cvc5_term_to_text(sat);
		REQUIRE( text.has_value() );
		auto back = cvc5_term_from_text(*text);
		REQUIRE( back.has_value() );
		auto rebuilt = bv_free_constants(*back);
		REQUIRE( rebuilt.size() == constants.size() );
		for (size_t i = 0; i < rebuilt.size(); ++i)
			CHECK( rebuilt[i].getSymbol() == constants[i].getSymbol() );
		auto request = bv_model_request(sat, false, path);
		REQUIRE( request.has_value() );
		auto out = run_bounded_child("bv-model", *request, 60'000);
		REQUIRE( out.status == bounded_outcome::done );
		CHECK( static_cast<bv_sat_status>(out.value) == bv_sat_status::sat );
		std::ifstream in(std::filesystem::path(idni::fs::to_path(path)),
			std::ios::binary);
		std::string first, second;
		REQUIRE( static_cast<bool>(std::getline(in, first)) );
		REQUIRE( static_cast<bool>(std::getline(in, second)) );
		REQUIRE( first.size() == 8 );
		REQUIRE( second.size() == 8 );
		CHECK( std::stoul(first, nullptr, 2) * std::stoul(second, nullptr, 2)
			== 143 );
		// control: a question with no model gives unsat and no values
		auto none = bv_model_request(factors(11), false, path);
		REQUIRE( none.has_value() );
		auto refuted = run_bounded_child("bv-model", *none, 60'000);
		REQUIRE( refuted.status == bounded_outcome::done );
		CHECK( static_cast<bv_sat_status>(refuted.value)
			== bv_sat_status::unsat );
		CHECK( !bv_model_child("0 0 0\n1\n").has_value() );
		CHECK( !bv_model_child("99 0 1\nf\n1\n").has_value() );
	}

	TEST_CASE("a child reads its request whole") {
		REQUIRE( bounded_children_available() );
		auto out = run_bounded_child("test-echo",
			std::string("a\r\n\x1A b\0c", 9), 60'000);
		REQUIRE( out.status == bounded_outcome::done );
		CHECK( out.value == 9 );
	}

	TEST_CASE("a child past its bound is timed out") {
		REQUIRE( bounded_children_available() );
		auto out = run_bounded_child("test-sleep", "", 1'000);
		CHECK( out.status == bounded_outcome::timed_out );
		CHECK( out.seconds < 20 );
		CHECK( out.rep.has_error() );
		CHECK( report_attr_value(out.rep, tau_lang::label::timeout) == 1 );
	}

	// A bound of a few milliseconds, what the later questions of a shared
	// budget get, is kept to the millisecond as run_bounded keeps it, not
	// rounded up to a whole second.
	TEST_CASE("a bound in milliseconds is not rounded up to seconds") {
		REQUIRE( bounded_children_available() );
		auto out = run_bounded_child("test-sleep", "", 50);
		CHECK( out.status == bounded_outcome::timed_out );
		CHECK( out.seconds < 0.9 );
		CHECK( out.rep.has_error() );
		// a child that answers within a bound of the same size is done
		auto control = run_bounded_child("test-echo", "abc", 60'000);
		CHECK( control.status == bounded_outcome::done );
		CHECK( control.value == 3 );
	}

	TEST_CASE("a child without an answer failed") {
		REQUIRE( bounded_children_available() );
		auto out = run_bounded_child("test-exit", "", 60'000);
		CHECK( out.status == bounded_outcome::failed );
		CHECK( out.rep.has_error() );
		CHECK( report_attr_value(out.rep, tau_lang::label::exit_code)
			== 3 );
		auto unknown = run_bounded_child("no-such-job", "", 60'000);
		CHECK( unknown.status == bounded_outcome::failed );
		CHECK( report_attr_value(unknown.rep,
			tau_lang::label::exit_code) == 2 );
	}

	// A child that ended without an answer met no limit of the user's, and
	// is no verdict: it gives unknown and an internal_error that carries the
	// child's error, notes no time budget (it was noted as one, and the
	// command answered a time limit nobody set), and its question is not
	// asked in the process, where cvc5 stops at no limit of the command and
	// a crash of it ends the process.
	TEST_CASE("a dead child gives an internal error, no budget, no retry") {
		REQUIRE( bounded_children_available() );
		take_time_budget_exhausted();
		take_time_budget_report();
		bool ran_out = false;
		auto dead = run_bounded_child("test-exit", "", 60'000);
		REQUIRE( dead.status == bounded_outcome::failed );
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
		REQUIRE( bounded_children_available() );
		take_time_budget_exhausted();
		take_time_budget_report();
		bool ran_out = false;
		report failure;
		auto out = run_bounded_child("test-sleep", "", 1'000);
		REQUIRE( out.status == bounded_outcome::timed_out );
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
