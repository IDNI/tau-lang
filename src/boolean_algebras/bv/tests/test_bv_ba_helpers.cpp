// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

#include "boolean_algebras/bv/bv_ba.h"
#include "test_bv_sat_status.h"

#include <optional>
#include <sstream>
#include <string>

// A process at the memory limit of the operating system (ulimit -v) fails
// every allocation, so an allocation in a destructor at exit ends it with
// std::terminate. Every operator new of this suite's process fails once
// every_new_fails is set, which only a forked child does. Linux only, and
// not under the address sanitizer, which brings its own operator new.
#if defined(__linux__) && !defined(__EMSCRIPTEN__) \
	&& !defined(__SANITIZE_ADDRESS__)
#	define TAU_TEST_FAILING_NEW
#	if defined(__has_feature)
#		if __has_feature(address_sanitizer)
#			undef TAU_TEST_FAILING_NEW
#		endif
#	endif
#endif

#ifdef TAU_TEST_FAILING_NEW
#include <cstdlib>
#include <new>
namespace { bool every_new_fails = false; }
void* operator new(std::size_t n) {
	if (every_new_fails) throw std::bad_alloc();
	if (void* p = std::malloc(n ? n : 1)) return p;
	throw std::bad_alloc();
}
#endif // TAU_TEST_FAILING_NEW

// SO-2. is_bv_solvable_formula gates every solver shortcut in the normalizer
// and in anti-prenexing. It used to inspect `variable` nodes only, so a
// formula whose untranslatable part was something else -- an unresolved
// wff_ref, whose arguments are perfectly good bv-typed variables -- was
// declared solvable; bv_eval_node then had no case for it, returned nullopt and
// logged "Failed to translate the formula to cvc5" once per resolve pass plus
// the final gate (four times for a single normalize_non_temp), each time after
// a cvc5::Solver had been constructed and the tree walked.
TEST_SUITE("is_bv_solvable_formula") {

	static tref main_of(const char* sample) {
		auto r = get_nso_rr(sample);
		REQUIRE( r.has_value() );
		return r.value().main->get();
	}

	TEST_CASE("a plain sized bitvector formula is solvable") {
		CHECK( is_bv_solvable_formula<node_t>(
			main_of("ex x:bv[8] (x + { 1 }:bv[8] = { 0 }:bv[8]).")) );
	}

	TEST_CASE("an unresolved reference is not solvable") {
		// The translator has no case for `ref` (the nonterminal behind both
		// wff_ref and bf_ref), so the whole translation fails.
		CHECK( !is_bv_solvable_formula<node_t>(
			main_of("ex x:bv[8] (x + { 1 }:bv[8] = { 0 }:bv[8]"
				" && q(x)).")) );
	}

	TEST_CASE("a non-bv variable is not solvable") {
		// Control: the pre-existing variable check still holds.
		CHECK( !is_bv_solvable_formula<node_t>(
			main_of("ex x:bv[8] (x = { 0 }:bv[8] && y = 0).")) );
	}
}

TEST_SUITE("bv term helpers") {

	TEST_CASE("get_bv_size reads the annotated width") {
		tref fm = parse_wff_or_fail("X:bv[8] = { 0 }:bv[8]");
		REQUIRE( fm != nullptr );
		trefs vars = get_free_vars<node_t>(fm);
		REQUIRE( vars.size() == 1 );
		// get_bv_size expects a "type tree" (typed > type > subtype),
		// not the bare variable node -- get_ba_type_tree() synthesizes
		// that from the variable's ba_type id.
		CHECK( get_bv_size<node_t>(
			tau::get(vars[0]).get_ba_type_tree().value()).value() == 8 );
		tref fm16 = parse_wff_or_fail("Y:bv[16] = { 0 }:bv[16]");
		REQUIRE( fm16 != nullptr );
		trefs vars16 = get_free_vars<node_t>(fm16);
		REQUIRE( vars16.size() == 1 );
		CHECK( get_bv_size<node_t>(
			tau::get(vars16[0]).get_ba_type_tree().value()).value() == 16 );
	}

	TEST_CASE("normalize_bv is idempotent and cache-stable") {
		cvc5::Term one = cvc5_term_manager.mkBitVector(8, 1);
		cvc5::Term two = cvc5_term_manager.mkBitVector(8, 2);
		cvc5::Term sum = cvc5_term_manager.mkTerm(
			cvc5::Kind::BITVECTOR_ADD, { one, two });
		cvc5::Term n1 = normalize_bv(sum);
		// Idempotent: normalizing a normal form is the identity.
		CHECK( normalize_bv(n1) == n1 );
		// Cache-stable: the same input gives the same term again.
		CHECK( normalize_bv(sum) == n1 );
	}

#ifdef TAU_TEST_FAILING_NEW
	// The cache of normalize_bv holds the last reference to the terms it
	// was given. Destroying such a term allocates (cvc5 queues its node for
	// deletion), so a cache destroyed at exit, after the memory limit of the
	// operating system was reached, ended the process with std::terminate.
	TEST_CASE("exit allocates nothing for the terms normalize_bv keeps") {
		std::cout.flush();
		std::fflush(nullptr);
		const pid_t pid = fork();
		REQUIRE( pid >= 0 );
		if (pid == 0) {
			std::signal(SIGABRT, SIG_DFL);
			const cvc5::Sort s = cvc5_term_manager.mkBitVectorSort(8);
			for (uint32_t i = 0; i < 64; ++i)
				normalize_bv(cvc5_term_manager.mkTerm(
					cvc5::Kind::BITVECTOR_ADD, {
					cvc5_term_manager.mkConst(s,
						"exit_x" + std::to_string(i)),
					cvc5_term_manager.mkBitVector(8, i + 1) }));
			every_new_fails = true;
			std::exit(0);
		}
		int status = 0;
		REQUIRE( waitpid(pid, &status, 0) == pid );
		INFO( "wait status " << status );
		CHECK( (WIFEXITED(status) && WEXITSTATUS(status) == 0) );
	}
#endif // TAU_TEST_FAILING_NEW
}

TEST_SUITE("bv memos stay bounded") {

	// A run builds new bv terms at every step, and cvc5 gives a term it
	// builds again a new id: memos keyed by terms must not grow with the
	// length of the run.
	TEST_CASE("hash_bv_constant and normalize_bv keep at most bv_memo_limit entries") {
		const size_t n = bv_memo_limit + 1000;
		for (size_t i = 0; i < n; ++i) {
			cvc5::Term v = cvc5_term_manager.mkBitVector(32, (uint64_t) i);
			CHECK( hash_bv_constant(v) == hash_bv_constant(v) );
			CHECK( normalize_bv(v) == v );
		}
		CHECK( bv_hash_memo().size() <= bv_memo_limit );
#ifdef TAU_CACHE
		CHECK( bv_normalize_cache().size() <= bv_memo_limit );
#endif // TAU_CACHE
		// an emptied memo still gives the same hash
		cvc5::Term w = cvc5_term_manager.mkBitVector(32, (uint64_t) 7);
		const auto h = hash_bv_constant(w);
		bv_hash_memo().clear();
		CHECK( hash_bv_constant(w) == h );
	}
}

static std::string to_hex(size_t n) {
	std::ostringstream os;
	os << std::hex << n;
	return os.str();
}

TEST_SUITE("bv literals read in many spellings") {

	// The parser keeps the tree of every text it reads. A value read again
	// in another spelling (leading zeros, spaces, 0x or #x) is read in one
	// canonical spelling, so it adds no tree, and denotes the same constant.
	TEST_CASE("spellings of one value add no parser trees") {
		tref ty = bv_type<node_t>(16);
		auto value = [&](const std::string& s) {
			auto r = ba_constants<node_t>::get(s, ty);
			REQUIRE( r.has_value() );
			return r.value().first;
		};
		const auto five = value("5");
		CHECK( value("0x5") == five );
		CHECK( value("#b101") == five );
		const size_t before = bitvector_parser::tree::node_count();
		for (size_t i = 1; i <= 300; ++i) {
			const std::string z(i, '0');
			CHECK( value(z + "5") == five );
			CHECK( value("0x" + z + "5") == five );
			CHECK( value("#b" + z + "101") == five );
			CHECK( value(" " + z + "5 ") == five );
			CHECK( value("\t" + z + "5") == five );
			CHECK( value("\n#x" + z + "5\r") == five );
		}
		CHECK( bitvector_parser::tree::node_count() == before );
	}

	// The parser keeps the tree of every text it parses, so a literal of the
	// grammar is read without it: even distinct values add no tree, each
	// still denotes its own constant, and a text that is no literal is
	// still handed to the parser and refused.
	TEST_CASE("distinct values add no parser trees") {
		tref ty = bv_type<node_t>(16);
		auto value = [&](const std::string& s) {
			auto r = ba_constants<node_t>::get(s, ty);
			REQUIRE( r.has_value() );
			return r.value().first;
		};
		const auto zero = value("0");
		const size_t before = bitvector_parser::tree::node_count();
		// a constant is copy constructible but not assignable
		std::optional<decltype(value("0"))> prev;
		prev.emplace(zero);
		for (size_t i = 1; i <= 2000; ++i) {
			const std::string d = std::to_string(i * 7);
			const auto v = value(d);
			CHECK( v != *prev );
			CHECK( value("#x" + to_hex(i * 7)) == v );
			prev.emplace(v);
		}
		// the REPL's truncation check does not parse a complete literal
		// either (it used to parse each distinct spelling it was given)
		for (size_t i = 1; i <= 2000; ++i) {
			CHECK( !ba_descriptor<bv, node_t>::literal_incomplete(
				std::to_string(i * 7 + 100000)) );
			CHECK( !ba_descriptor<bv, node_t>::literal_incomplete(
				" #x" + to_hex(i * 7 + 100000) + " ") );
		}
		CHECK( bitvector_parser::tree::node_count() == before );
		// control: what is no literal is parsed (and refused) as before
		CHECK( !ba_constants<node_t>::get("12ab", ty).has_value() );
		CHECK( !ba_constants<node_t>::get("65536", ty).has_value() );
		CHECK( value("65535") != zero );
		// control: a truncated literal is still told from a complete one
		CHECK( ba_descriptor<bv, node_t>::literal_incomplete("#x") );
		CHECK( ba_descriptor<bv, node_t>::literal_incomplete("#b") );
	}

	TEST_CASE("leading white space preserves bitvector prefixes") {
		tref ty = bv_type<node_t>(8);
		auto five = ba_constants<node_t>::get("5", ty);
		REQUIRE( five.has_value() );
		for (const auto& s : { " 0x05", "\t0x05", "\n0X005\r", " 0b101 ",
				"\r\n0B00101", "\v\f0x5", " #x05", " #b101" }) {
			CAPTURE(s);
			auto r = ba_constants<node_t>::get(s, ty);
			CHECK( r.has_value() );
			if (r.has_value()) CHECK( r.value().first == five.value().first );
		}
	}

	// What does not give a constant is read as written.
	TEST_CASE("a literal past the width or malformed is still refused") {
		tref ty = bv_type<node_t>(8);
		CHECK( !ba_constants<node_t>::get("000256", ty).has_value() );
		CHECK( !ba_constants<node_t>::get("0x0100", ty).has_value() );
		CHECK( !ba_constants<node_t>::get("00x5", ty).has_value() );
		for (const auto& s : { " 0x", " 0x 5", " 0B102", " 0b1 0", " 0x100" }) {
			CAPTURE(s);
			CHECK( !ba_constants<node_t>::get(s, ty).has_value() );
		}
		CHECK( ba_constants<node_t>::get("000255", ty).has_value() );
	}
}

TEST_SUITE("bv width completion") {

	// x:bv = {5}:bv[8] propagates the constant's width to the variable via unify()'s children_size()==1 branch.
	TEST_CASE("variable infers width from a widthful constant: x:bv = { 5 }:bv[8]") {
		auto src = parse_wff_or_fail("x:bv = { 5 }:bv[8]");
		CHECK( src != nullptr );
		auto var = tau::get(src).find_top(is<node_t, tau::variable>);
		CHECK( var != nullptr );
		CHECK( tau::get(var).get_ba_type() == bv8_type_id<node_t>() );
	}

	// { 5 }:bv = x:bv[8]: same propagation, the other direction.
	TEST_CASE("constant infers width from a widthful variable: { 5 }:bv = x:bv[8]") {
		auto src = parse_wff_or_fail("{ 5 }:bv = x:bv[8]");
		CHECK( src != nullptr );
		auto cst = tau::get(src).find_top(is<node_t, tau::ba_constant>);
		CHECK( cst != nullptr );
		CHECK( tau::get(cst).get_ba_type() == bv8_type_id<node_t>() );
	}

	// x:bv = {5}:bv has no width anywhere and no cast to complete it from: a type error, never a pack default.
	TEST_CASE("no width anywhere is a type error: x:bv = { 5 }:bv") {
		tref src = tau::get("x:bv = { 5 }:bv", parse_wff()).value_or(nullptr);
		CHECK( src == nullptr );
	}

	// Inference leaves an explicit subtype, so get_bv_size never sees a null traverser here.
	TEST_CASE("inference leaves an explicit subtype for the accessor to read") {
		auto src = parse_wff_or_fail("(bv) x:bv[8] = 0");
		CHECK( src != nullptr );
		auto var = tau::get(src).find_top(is<node_t, tau::variable>);
		tref type_tree = get_ba_type_tree<node_t>(tau::get(var).get_ba_type());
		using tt = tau::traverser;
		CHECK( (tt(type_tree) | tau::type | tau::subtype | tt::ref) != nullptr );
	}

	// The checked accessor reports a widthless type instead of reading past it.
	TEST_CASE("get_bv_size reports a type_error on a genuinely widthless bv type tree") {
		tref widthless_type = tau::get(tau::typed,
			tau::get(tau::type, "bv"));
		auto r = get_bv_size<node_t>(widthless_type);
		CHECK_FALSE( r.has_value() );
		CHECK( report_has_code(r.report(), code::type_error) );
	}
}

TEST_SUITE("bv solver budgets and declines") {

	static tref closed_form(const char* sample) {
		auto r = get_nso_rr(sample);
		REQUIRE( r.has_value() );
		return r.value().main->get();
	}

	TEST_CASE("a zero bv-solve-timeout gives a question no deadline") {
		const size_t saved = bv_solve_timeout;
		bv_solve_timeout = 0;
		const auto none = bv_question_deadline();
		bv_solve_timeout = 60;
		const auto bounded = bv_question_deadline();
		bv_solve_timeout = saved;
		CHECK( none == std::chrono::steady_clock::time_point::max() );
		CHECK( bounded < std::chrono::steady_clock::time_point::max() );
	}

	TEST_CASE("a question ends by the earlier of the shared deadline and "
		"bv-solve-timeout") {
		using namespace std::chrono;
		const size_t saved = bv_solve_timeout;
		{
			time_budget_handled far_off(hours(1));
			bv_solve_timeout = 2;
			const auto before = steady_clock::now();
			const auto capped = bv_question_deadline();
			const auto after = steady_clock::now();
			CHECK( capped >= before + seconds(2) );
			CHECK( capped <= after + seconds(2) );
			bv_solve_timeout = 0;
			CHECK( bv_question_deadline() == *shared_deadline() );
		}
		{
			time_budget_handled near_by(seconds(1));
			bv_solve_timeout = 60;
			CHECK( bv_question_deadline() == *shared_deadline() );
		}
		bv_solve_timeout = saved;
	}

	// More seconds than the clock counts in nanoseconds is no bound, up to
	// the largest value the option takes.
	TEST_CASE("a bv-solve-timeout beyond the clock's range gives no deadline") {
		const size_t saved = bv_solve_timeout;
		bv_solve_timeout = 10'000'000'000;
		const auto past_the_clock = bv_question_deadline();
		bv_solve_timeout = std::numeric_limits<size_t>::max();
		const auto largest = bv_question_deadline();
		bv_solve_timeout = saved;
		CHECK( past_the_clock == std::chrono::steady_clock::time_point::max() );
		CHECK( largest == std::chrono::steady_clock::time_point::max() );
	}

	// The translator has no case for a reference, so both entry points
	// decline instead of answering. A formula solve_bv cannot read says
	// nothing about its models, so it declines with an error: an empty
	// value would read as "no solution".
	TEST_CASE("solve_bv declines a formula it cannot translate") {
		auto sol = solve_bv<node_t>(closed_form(
			"ex x:bv[8] (x + { 1 }:bv[8] = { 0 }:bv[8] && q(x))."));
		CHECK( sol.has_error() );
		CHECK( !sol.has_value() );
	}

	// The free x can be 2 while the witness is 1. Dropping ex x
	// would demand one value equal to both, in either operand order.
	TEST_CASE("an existential witness is independent of a free occurrence") {
		// Build the scopes before canonical renaming. Parsing the
		// whole formula would give the binder a fresh id already.
		tref one = parse_wff_or_fail("x:bv[8] = { 1 }:bv[8]");
		tref two = parse_wff_or_fail("x:bv[8] = { 2 }:bv[8]");
		REQUIRE( one );
		REQUIRE( two );
		trefs vars = get_free_vars<node_t>(one);
		REQUIRE( vars.size() == 1 );
		REQUIRE( get_free_vars<node_t>(two) == vars );
		tref ex = tau::build_wff_ex(vars.front(), one, false);
		for (tref fm : { tau::build_wff_and(ex, two),
				tau::build_wff_and(two, ex) }) {
			REQUIRE( get_free_vars<node_t>(fm).size() == 1 );
			CHECK( bv_formula_sat_status<node_t>(fm).value()
				== bv_sat_status::sat );
		}
	}

	TEST_CASE("the quantifier-free decision declines an untranslatable matrix") {
		const bool saved = bv_quantifier_free_decision;
		bv_quantifier_free_decision = true;
		auto st = bv_formula_sat_status<node_t>(closed_form(
			"ex x:bv[8] (x + { 2 }:bv[8] = { 0 }:bv[8] && q(x)).")).value();
		bv_quantifier_free_decision = saved;
		CHECK( !st.has_value() );
	}

	TEST_CASE("the linear decision takes the quantifier-free decision like the plain one") {
		struct restore_option {
			const bool saved = bv_quantifier_free_decision;
			~restore_option() { bv_quantifier_free_decision = saved; }
		} restore;
		bv_quantifier_free_decision = true;
		auto agree = [](const char* src, bv_sat_status expected) {
			tref fm = closed_form(src);
			CHECK( bv_formula_sat_status<node_t>(fm).value() == expected );
			// the answer of the plain one would serve the linear one
			tree<node_t>::clear_caches();
			CHECK( bv_formula_sat_status<node_t>(fm,
				closed_decision::linear).value() == expected );
		};
		agree("ex x:bv[8] (x + { 7 }:bv[8] = { 9 }:bv[8]).",
			bv_sat_status::sat);
		agree("ex x:bv[8] (x + x = { 3 }:bv[8]).", bv_sat_status::unsat);
		agree("all x:bv[8] (x + { 6 }:bv[8] = { 6 }:bv[8] + x).",
			bv_sat_status::sat);
		agree("all x:bv[8] (x + { 6 }:bv[8] = { 7 }:bv[8]).",
			bv_sat_status::unsat);
	}

	// An undecided question has no definite status: neither sat, unsat,
	// valid nor invalid.
	TEST_CASE("an untranslatable formula is neither unsat nor valid") {
		tref fm = closed_form(
			"ex x:bv[8] (x + { 1 }:bv[8] = { 0 }:bv[8] && q(x)).");
		CHECK( !bv_formula_sat_status<node_t>(fm).value().has_value() );
		CHECK_FALSE( bv_sat<node_t>(fm) );
		CHECK_FALSE( bv_unsat<node_t>(fm) );
		CHECK_FALSE( bv_valid<node_t>(fm) );
		CHECK_FALSE( bv_invalid<node_t>(fm) );
	}

	TEST_CASE("an unknown verdict is neither unsat nor valid") {
		tref fm = closed_form("ex x:bv[8] (x + { 1 }:bv[8] = { 2 }:bv[8]).");
		{
			time_budget_handled scope(std::chrono::seconds(0));
			CHECK( bv_formula_sat_status<node_t>(fm).value()
				== bv_sat_status::unknown );
			CHECK_FALSE( bv_sat<node_t>(fm) );
			CHECK_FALSE( bv_unsat<node_t>(fm) );
			CHECK_FALSE( bv_valid<node_t>(fm) );
		}
		CHECK( bv_sat<node_t>(fm) );
	}

	// The unknown of a spent budget answers for that budget only: the
	// formula is decided again once the scope closes, and nothing of the
	// scope's budget reaches a later question.
	TEST_CASE("a shared budget already spent leaves the question unknown") {
		tref fm = closed_form(
			"ex x:bv[8] (x + { 3 }:bv[8] = { 5 }:bv[8]).");
		{
			time_budget_handled scope(std::chrono::seconds(0));
			CHECK( bv_formula_sat_status<node_t>(fm).value()
				== bv_sat_status::unknown );
			CHECK( scope.ran_out() );
		}
		CHECK( bv_formula_sat_status<node_t>(fm).value() == bv_sat_status::sat );
		CHECK( time_budget_exhausted().empty() );
		CHECK( bv_formula_sat_status<node_t>(closed_form(
			"ex x:bv[8] (x + { 4 }:bv[8] = { 5 }:bv[8]).")).value()
			== bv_sat_status::sat );
	}
}

// A bitvector literal reaches cvc5 only once it is known to fit: cvc5 throws
// on one that does not, and the library raises no exception.
TEST_SUITE("bitvector_literal_fits") {

	TEST_CASE("values at the edge of the width") {
		CHECK( bitvector_literal_fits(8, "255", 10) );
		CHECK( !bitvector_literal_fits(8, "256", 10) );
		CHECK( bitvector_literal_fits(8, "11111111", 2) );
		CHECK( !bitvector_literal_fits(8, "111111111", 2) );
		CHECK( bitvector_literal_fits(8, "000000000011", 2) );
		CHECK( bitvector_literal_fits(8, "ff", 16) );
		CHECK( bitvector_literal_fits(8, "00FF", 16) );
		CHECK( !bitvector_literal_fits(8, "100", 16) );
		CHECK( bitvector_literal_fits(1, "0", 10) );
		CHECK( bitvector_literal_fits(1, "1", 10) );
		CHECK( !bitvector_literal_fits(1, "2", 10) );
		CHECK( bitvector_literal_fits(64, "18446744073709551615", 10) );
		CHECK( !bitvector_literal_fits(64, "18446744073709551616", 10) );
	}

	TEST_CASE("malformed input and widths cvc5 rejects") {
		CHECK( !bitvector_literal_fits(0, "0", 10) );
		CHECK( !bitvector_literal_fits(8, "", 10) );
		CHECK( !bitvector_literal_fits(8, "12", 2) );
		CHECK( !bitvector_literal_fits(8, "1a", 10) );
		CHECK( !bitvector_literal_fits(8, "-1", 10) );
		CHECK( !bitvector_literal_fits(8, "1", 8) );
	}

	// The bit count was found by halving the whole digit string once per bit,
	// so a long literal cost width * length digit operations (minutes for a
	// million digits at width 65535). The answer must not depend on that.
	TEST_CASE("a very long literal is decided without a pass per bit") {
		const size_t w = 65535;
		// refused by length alone
		CHECK( !bitvector_literal_fits(w, std::string(1000000, '9'), 10) );
		CHECK( !bitvector_literal_fits(w, std::string(1000000, '1'), 2) );
		CHECK( !bitvector_literal_fits(w, std::string(1000000, 'f'), 16) );
		// leading zeros do not count, however many
		CHECK( bitvector_literal_fits(w, std::string(1000000, '0') + "1", 10) );
		CHECK( bitvector_literal_fits(w, std::string(1000000, '0') + "1", 2) );
		// the exact edge of the width
		CHECK( bitvector_literal_fits(w, std::string(w, '1'), 2) );
		CHECK( !bitvector_literal_fits(w, std::string(w + 1, '1'), 2) );
		CHECK( bitvector_literal_fits(w, "7" + std::string(w / 4, 'f'), 16) );
		CHECK( !bitvector_literal_fits(w, "8" + std::string(w / 4, 'f'), 16) );
		// 10^19728 has 65535 bits, 10^19729 has 65538
		CHECK( bitvector_literal_fits(w, "1" + std::string(19728, '0'), 10) );
		CHECK( !bitvector_literal_fits(w, "1" + std::string(19729, '0'), 10) );
	}

	TEST_CASE("a constant that does not fit its type is a parse error") {
		CHECK( tau::get("{ 256 }:bv[8] = x", parse_wff()).value_or(nullptr) == nullptr );
		CHECK( parse_wff_or_fail("{ 255 }:bv[8] = x") != nullptr );
	}
}
