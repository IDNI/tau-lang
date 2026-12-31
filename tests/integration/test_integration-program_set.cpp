// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Verdicts of program-set expressions (src/program_set.h) through the API:
// the Boolean operations on sets of programs, the time boundaries of
// the first steps, memory, lookahead and the abstraction. One
// input i1, one visible output o1, type sbf.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "api.h"
#include "program_set.h"
#include <sstream>

using namespace idni::tau_lang;

namespace {

// The verdict of @p t by the runs of its literals, nullopt when that way leaves
// it to the compiled specification.
std::optional<bool> by_runs(tref t) {
	auto expr = program_set_of_term<node_t>(t);
	REQUIRE( expr.has_value() );
	// The term is a value: it reads a step before step 0 as its past, as
	// program_set_realizable(tref) does. A run is refused such a step.
	program_set_detail::floating_literals_scope floating;
	auto r = api<node_t>::program_set_by_runs(expr.value());
	REQUIRE_MESSAGE( r.has_value(), report_text_of(r) );
	return r.value();
}

// The nonemptiness verdict of the program-set expression @p term spells,
// parsed with the hooks off, so it is compiled as written. The runs of its
// literals, where they decide it, give the same one.
std::optional<bool> nonempty(const char* term) {
	tref t = nullptr;
	{
		// the decision itself runs with the hooks on
		use_hooks_guard<node_t> hooks_off(false);
		t = tau::get(term, parse_bf()).value_or(nullptr);
	}
	REQUIRE( t );
	auto r = api<node_t>::program_set_realizable(t);
	if (!r.has_value()) {
		// the report tells an undecided verdict from a refused expression
		std::ostringstream why;
		r.report().print(idni::diagnostics::sinks{
			.error = &why, .warning = &why, .info = {} },
			term::colors(false));
		MESSAGE( why.str() );
		return std::nullopt;
	}
	if (auto runs = by_runs(t)) CHECK( *runs == r.value() );
	return r.value();
}

const std::optional<bool> T = true, F = false;

// The term @p term spells, parsed with the hooks off.
tref term_of(const char* term) {
	use_hooks_guard<node_t> hooks_off(false);
	tref t = tau::get(term, parse_bf()).value_or(nullptr);
	REQUIRE( t );
	return t;
}

// The nonemptiness verdict of @p term with its first parameter fixed to
// 1 or to 0 of its type: the fixed reading through the API.
std::optional<bool> nonempty_with_first(const char* term, bool one) {
	tref t = term_of(term);
	auto compiled = api<node_t>::program_set_compile(t);
	REQUIRE( compiled.has_value() );
	REQUIRE( !compiled.value().parameters.empty() );
	const auto& p = compiled.value().parameters.front();
	subtree_map<node_t, tref> values;
	values[p.constant] = one ? tau::_1(p.type) : tau::_0(p.type);
	auto r = api<node_t>::program_set_realizable(t, values);
	if (!r.has_value()) return std::nullopt;
	return r.value();
}

} // namespace

#define PS_CASE(name) TEST_CASE(name * doctest::skip(!ltlsynt_available()))

TEST_SUITE("program_set Boolean operations") {

	PS_CASE("T1 the complement of the copier is nonempty") {
		CHECK( nonempty("{ always o1[t]:sbf = i1[t]:sbf }:tau'") == T );
	}
	PS_CASE("T2 a set and its complement are disjoint") {
		CHECK( nonempty("{ always o1[t]:sbf = i1[t]:sbf }:tau"
			" & { always o1[t]:sbf = i1[t]:sbf }:tau'") == F );
	}
	PS_CASE("T3 the copier is outside 'eventually 1': the zero input") {
		CHECK( nonempty("{ always o1[t]:sbf = i1[t]:sbf }:tau"
			" & { sometimes o1[t]:sbf = 1 }:tau'") == T );
	}
	PS_CASE("T4 copying entails the implication") {
		CHECK( nonempty("{ always o1[t]:sbf = i1[t]:sbf }:tau"
			" & { always (i1[t]:sbf = 1 -> o1[t]:sbf = 1) }:tau'") == F );
	}
	PS_CASE("T5 one branch of a union cannot fit both inputs") {
		CHECK( nonempty("({ always o1[t]:sbf = 1 }:tau | { always o1[t]:sbf = 0 }:tau)"
			" & { always ((i1[t]:sbf = 1) <-> (o1[t]:sbf = 1)) }:tau") == F );
	}
	PS_CASE("T6 no program forces the first input: the complement is everything") {
		CHECK( nonempty("{ always (i1[t]:sbf = 1 || [t > 0]) }:tau'") == T );
	}
	PS_CASE("T7 no program fails a tautology") {
		CHECK( nonempty("{ always o1[t]:sbf = o1[t]:sbf }:tau'") == F );
	}
	PS_CASE("T8 two distinct values share the atomless type") {
		CHECK( nonempty(
			"{ always ((i1[t]:sbf != 0 && i1[t]:sbf != 1) -> o1[t]:sbf != i1[t]:sbf) }:tau'"
			" & { always ((i1[t]:sbf != 0 && i1[t]:sbf != 1) -> o1[t]:sbf != i1[t]:sbf') }:tau'")
			== T );
	}
	// The first output may vary with the first input, which needs the
	// prediction chosen before step 0: both complements hold of the program
	// `o1[0] = i1[0]'`, each on its own first input. The third literal
	// brings the input into the expression: tau's programs read the
	// streams the expression names.
	PS_CASE("T9 the first output varies with the first input") {
		CHECK( nonempty("{ always (o1[t]:sbf = 1 || [t > 0]) }:tau'"
			" & { always (o1[t]:sbf != 1 || [t > 0]) }:tau'"
			" & { always o2[t]:sbf = i1[t]:sbf }:tau") == T );
	}
	// The universe of programs is fixed (one Boolean algebra, 21 Dec
	// 2026): every program may read any input stream, named or not. So
	// with no input named the two complements still meet, in a program
	// whose first output follows an input no literal reads. FLIPPED from
	// F, which gave each input-free program one trace.
	PS_CASE("T9' with no input named the two complements still meet") {
		CHECK( nonempty("{ always (o1[t]:sbf = 1 || [t > 0]) }:tau'"
			" & { always (o1[t]:sbf != 1 || [t > 0]) }:tau'") == T );
	}
	// FLIPPED from F for the same reason: with i1 kept at 0, the first
	// output may still follow another input, and break each implication
	// on some input sequence.
	PS_CASE("T10 the zero input path may have both first outputs by another input") {
		CHECK( nonempty(
			"{ (always i1[t]:sbf = 0) -> always (o1[t]:sbf != 1 || [t > 0]) }:tau'"
			" & { (always i1[t]:sbf = 0) -> always (o1[t]:sbf = 1 || [t > 0]) }:tau'")
			== T );
	}
	PS_CASE("T11 eventual but not recurring") {
		CHECK( nonempty("{ sometimes o1[t]:sbf = 1 }:tau"
			" & { always sometimes o1[t]:sbf = 1 }:tau'") == T );
	}
	PS_CASE("T12 emit 1 iff the input is nonzero") {
		CHECK( nonempty("{ always (i1[t]:sbf != 0 -> sometimes o1[t]:sbf = 1) }:tau"
			" & { sometimes o1[t]:sbf = 1 }:tau'") == T );
	}
	PS_CASE("T13 recurring entails eventual") {
		CHECK( nonempty("{ always sometimes o1[t]:sbf = 1 }:tau"
			" & { sometimes o1[t]:sbf = 1 }:tau'") == F );
	}
	PS_CASE("T15 the complement of everything is empty") {
		CHECK( nonempty("({ always o1[t]:sbf = 1 }:tau | { always o1[t]:sbf = 1 }:tau')'")
			== F );
	}
}

// The same without ltlsynt, and each decided by the runs: the expected values
// are those of the sets.
TEST_SUITE("program_set by the runs of the literals") {
	// The decision of a tree leaves the types of its streams in the session,
	// where they type the next question. Each has an empty session here: the
	// cases read o1 over sbf and over bv[1].
	std::optional<bool> runs(const char* term) {
		definitions_scope<node_t> session;
		definitions<node_t>::instance().clear();
		return by_runs(term_of(term));
	}

	TEST_CASE("one complement") {
		CHECK( runs("{ always o1[t]:sbf = i1[t]:sbf }:tau'") == T );
		CHECK( runs("{ always o1[t]:sbf = i1[t]:sbf }:tau"
			" & { always o1[t]:sbf = i1[t]:sbf }:tau'") == F );
		CHECK( runs("{ always o1[t]:sbf = i1[t]:sbf }:tau"
			" & { always (i1[t]:sbf = 1 -> o1[t]:sbf = 1) }:tau'") == F );
	}
	// some run satisfies both, but the environment ends every program of the
	// first literal that starts it: such a run is not in the core
	TEST_CASE("a run no program can make does not count") {
		CHECK( runs("{ always (o1[t]:sbf = 1 -> i1[t]:sbf = 1)"
			" && always (o1[t]:sbf = i1[t]:sbf || o1[t]:sbf = 0) }:tau"
			" & { sometimes i1[t]:sbf = 0 }:tau'") == T );
		CHECK( runs("{ (always (o1[t]:sbf = 1 || o1[t]:sbf = 0))"
			" && (o1[0]:sbf = 0 -> always i1[t]:sbf = 1) }:tau"
			" & { o1[0]:sbf = 1 }:tau'") == F );
	}
	TEST_CASE("two complements, each broken by a run of its own") {
		CHECK( runs("{ always (o1[t]:sbf = 1 || [t > 0]) }:tau'"
			" & { always (o1[t]:sbf != 1 || [t > 0]) }:tau'") == T );
		CHECK( runs("{ always o1[t]:sbf = 0 }:tau'"
			" & { sometimes o1[t]:sbf != 0 }:tau'") == T );
	}
	// the copier meets each side of the union on some inputs, on no side it
	// stays for all
	TEST_CASE("a union, one of its sets at a time") {
		CHECK( runs("({ always o1[t]:sbf = 1 }:tau | { always o1[t]:sbf = 0 }:tau)"
			" & { always ((i1[t]:sbf = 1) <-> (o1[t]:sbf = 1)) }:tau") == F );
		CHECK( runs("({ always o1[t]:sbf = 1 }:tau | { always o1[t]:sbf = 0 }:tau)"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau") == T );
	}
	TEST_CASE("two conditions on what recurs") {
		CHECK( runs("{ always sometimes o1[t]:sbf = 1 }:tau"
			" & { sometimes always o1[t]:sbf = 1 }:tau'") == T );
		CHECK( runs("{ always sometimes o1[t]:sbf = 1 }:tau"
			" & { sometimes o1[t]:sbf = 1 }:tau'") == F );
		CHECK( runs("{ (always sometimes i1[t]:sbf = 1)"
			" -> always sometimes o1[t]:sbf = 1 }:tau"
			" & { always sometimes o1[t]:sbf = 1 }:tau'") == T );
	}
	// an atomless type has a value strictly between 0 and any other
	TEST_CASE("a part of the input that is neither 0 nor the input") {
		CHECK( runs("{ always (o1[t]:sbf & i1[t]:sbf') = 0 }:tau"
			" & { always (o1[t]:sbf = 0 || o1[t]:sbf = i1[t]:sbf) }:tau'")
			== T );
		CHECK( runs("{ always (o1[t]:bv[1] & i1[t]:bv[1]') = 0 }:tau"
			" & { always (o1[t]:bv[1] = 0 || o1[t]:bv[1] = i1[t]:bv[1])"
			" }:tau'") == F );
	}
	// Each statement of a literal is asked from step 0 on, whatever the
	// statement beside it reads: `o1 = 0` holds at step 0 in the first literal
	// of the second question, too, so none of its programs is outside the other.
	TEST_CASE("literals that look back by different amounts") {
		CHECK( runs("{ always o1[t]:sbf = 0 }:tau'"
			" & { always o1[t]:sbf = 0 }:tau"
			" & { always o2[t]:sbf = i1[t-2]:sbf }:tau") == F );
		CHECK( runs("{ (always o1[t]:sbf = 0)"
			" && (always o2[t]:sbf = i1[t-1]:sbf) }:tau & { always o1[t]:sbf = 0 }:tau'") == F );
	}
	// `o1 = 0 until o2 = 1` is false at step 0 in the first set and true there in
	// the second, whatever the literal beside it reads. At a step before the
	// values it can be true for the first, with o2 = 1 there, and false for the
	// second, with o1 = 1 and o2 = 0, so each of the four meets has a program
	std::optional<bool> eventuality(bool once, const char* read,
		const char* outside)
	{
		const std::string x = std::string("{ (always o3[t]:bv[1] = ") + read
			+ (once ? ":bv[1]) && o2[0]:bv[1] = 0 && o1[0]:bv[1] = 1"
					" && o2[1]:bv[1] = 1 }:tau & { T since"
				: ":bv[1]) && o2[0]:bv[1] = 1 && o1[1]:bv[1] = 1"
					" && o2[1]:bv[1] = 0 }:tau & { F trigger")
			+ " ((o1[t]:bv[1] = 0) until (o2[t]:bv[1] = 1)) }:tau" + outside;
		return runs(x.c_str());
	}
	TEST_CASE("an eventuality under a past operator beside a look-back") {
		for (const char* read : { "i1[t]", "i1[t-1]" }) {
			CAPTURE(read);
			CHECK( eventuality(true, read, "'") == T );
			CHECK( eventuality(false, read, "") == T );
		}
	}
	// a known fault: the values are asked from step 0 only. The case passes
	// while a check fails and fails once all are right
	TEST_CASE("an eventuality at a step before two values"
		* doctest::should_fail())
	{
		for (const char* read : { "i1[t]", "i1[t-1]" }) {
			CAPTURE(read);
			CHECK( eventuality(true, read, "") == T );
			CHECK( eventuality(false, read, "'") == T );
		}
	}
	// the programs of the first literal break the second at step 0 alone, and
	// a statement beside that one looks back from step 1 on
	TEST_CASE("a literal and its complement leave no program out") {
		const std::string since = "{ o2[0]:bv[1] = 1"
			" && (always (([t = 0]) || o2[t]:bv[1] = 0))"
			" && (always o1[t]:bv[1] = 0) }:tau"
			" & { (always o2[t]:bv[1] = 0)"
			" && ((o1[t]:bv[1] = 0) since (o1[t-1]:bv[1] = 0)) }:tau";
		CHECK( runs(since.c_str()) == F );
		CHECK( runs((since + "'").c_str()) == T );
		const std::string until = "{ o3[0]:bv[1] = 1"
			" && (always (([t = 0]) || o3[t]:bv[1] = 0))"
			" && (always o1[t]:bv[1] = 0) && (always o4[t]:bv[1] = 0)"
			" && (always o5[t]:bv[1] = 1) }:tau"
			" & { ((always o1[t-1]:bv[1] = 0) || (always o2[t-1]:bv[1] = 0))"
			" && (always o3[t]:bv[1] = 0)"
			" && ((o4[t-1]:bv[1] = 0) until (o5[t]:bv[1] = 1)) }:tau";
		CHECK( runs(until.c_str()) == F );
		CHECK( runs((until + "'").c_str()) == T );
	}
	// what o2 was makes no difference, but the statement still starts at step
	// 1, which Tau notes on a stream of its own: no program breaks the
	// complement on that stream
	TEST_CASE("a look-back that makes no difference") {
		const std::string zero = "{ always o1[t]:bv[1] = 0 }:tau",
			either = " & { always ([t = 0]"
			" || (o1[t]:bv[1] = 0 && o2[t-1]:bv[1] = 0)"
			" || (o1[t]:bv[1] = 0 && o2[t-1]:bv[1] != 0)) }:tau";
		CHECK( runs((zero + either).c_str()) == T );
		CHECK( runs((zero + either + "'").c_str()) == F );
	}
	// what Tau remembers is emptied when this value changes: a question asked
	// again by another way is decided by that way
	TEST_CASE("a change of the way is seen") {
		const auto before =
			api_detail::semantic_options_fingerprint<node_t>();
		const auto saved = std::exchange(program_set_route_param,
			std::string("runs"));
		CHECK( api_detail::semantic_options_fingerprint<node_t>()
			!= before );
		program_set_route_param = saved;
		CHECK( api_detail::semantic_options_fingerprint<node_t>()
			== before );
	}
	TEST_CASE("a very large union is left to the compiled specification") {
		const size_t most = program_set_max_disjuncts_param;
		program_set_max_disjuncts_param = 1;
		CHECK_FALSE( runs("{ always o1[t]:sbf = 1 }:tau"
			" | { always o1[t]:sbf = i1[t]:sbf }:tau") );
		program_set_max_disjuncts_param = most;
	}
}

TEST_SUITE("program_set one type") {
	// There is one type: a value `{ S }:tau` is its set of programs, and
	// braces around a term of type tau are a syntax error (they made a
	// second type, the sets of programs, which is gone).
	TEST_CASE("braces around a term of type tau do not parse") {
		use_hooks_guard<node_t> hooks_off(false);
		for (const char* src : { "{{ T }}", "{ { T }:tau }",
			"{ { T }:tau | { F }:tau }" })
		{
			CAPTURE( src );
			CHECK( !tau::get(src, parse_bf()).has_value() );
		}
	}
	TEST_CASE("two values in one built term are a set expression") {
		tref a = term_of("{ T }:tau");
		tref b = term_of("{ F }:tau");
		tref both = nullptr;
		{
			use_hooks_guard<node_t> hooks_off(false);
			both = tau::build_bf_or(a, b);
		}
		auto r = api<node_t>::program_set_realizable(both);
		REQUIRE( r.has_value() );
		CHECK( r.value() );
	}
	// the meet that was refused as "a set and a formula" is the meet of
	// two values now
	TEST_CASE("a built meet of two values is decided") {
		tref a = term_of("{ T }:tau");
		tref b = term_of("{ always o1[t]:sbf = 0 }:tau");
		tref both = nullptr;
		{
			use_hooks_guard<node_t> hooks_off(false);
			both = tau::build_bf_and(a, b);
		}
		auto r = api<node_t>::program_set_realizable(both);
		REQUIRE( r.has_value() );
		CHECK( r.value() );
	}
}

TEST_SUITE("program_set Tau BA regressions") {

	PS_CASE("the copier is not included in constant zero") {
		CHECK( nonempty("{ always o1[t]:sbf = i1[t]:sbf }:tau"
			" & { always o1[t]:sbf = 0 }:tau'") == T );
	}
	PS_CASE("constant zero is not included in the copier") {
		CHECK( nonempty("{ always o1[t]:sbf = 0 }:tau"
			" & { always o1[t]:sbf = i1[t]:sbf }:tau'") == T );
	}
	PS_CASE("constant one is not included in constant zero") {
		CHECK( nonempty("{ always o1[t]:sbf = 1 }:tau"
			" & { always o1[t]:sbf = 0 }:tau'") == T );
	}
	PS_CASE("the copier is included in itself") {
		CHECK( nonempty("{ always o1[t]:sbf = i1[t]:sbf }:tau"
			" & { always o1[t]:sbf = i1[t]:sbf }:tau'") == F );
	}
}

TEST_SUITE("program_set time boundaries") {

	PS_CASE("B2 a lookback clause is enforced from step 1") {
		CHECK( nonempty("{ always o1[t]:sbf = o1[t-1]:sbf }:tau") == T );
	}
	// After a past with o1[-1] = 0, constant 1 changes the value at step 0;
	// after o1[-1] = 1 it keeps it.
	PS_CASE("B3 constant one is outside 'keep the last value' after a past of 0") {
		CHECK( nonempty("{ always o1[t]:sbf = 1 }:tau"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau'") == T );
	}
	PS_CASE("B3' constant one is in 'keep the last value' after a past of 1") {
		CHECK( nonempty("{ always o1[t]:sbf = 1 }:tau"
			" & { o1[-1]:sbf = 1 }:tau"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau'") == F );
	}
	PS_CASE("B4 one at step 0 and a change later is outside 'keep the last value'") {
		CHECK( nonempty("{ always (o1[t]:sbf = 1 || [t > 0]) }:tau"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau'") == T );
	}
	PS_CASE("W1 an intermediate lag is kept") {
		CHECK( nonempty("{ always o1[t]:sbf = i1[t-2]:sbf }:tau") == T );
	}
	PS_CASE("L1 lookahead is reindexed before the window") {
		CHECK( nonempty("{ always i1[t+2]:sbf = i1[t+2]:sbf }:tau") == T );
	}
	PS_CASE("L2 reindexing gives no future input") {
		CHECK( nonempty("{ always o1[t]:sbf = i1[t+1]:sbf }:tau") == F );
	}
	PS_CASE("S1 an output before the input it must equal") {
		CHECK( nonempty("{ always o1[t-1]:sbf = i1[t]:sbf }:tau") == F );
	}
}

TEST_SUITE("program_set lookback of one literal") {

	// The complement of a literal with no lookback is broken from step 0
	// whatever the other literals read: no program forces the first
	// input to be 1, so the complement is every program, and the
	// intersection is the programs that keep their output.
	PS_CASE("K1 a lookback of 1 beside a complement broken at step 0") {
		CHECK( nonempty("{ always o1[t]:sbf = o1[t-1]:sbf }:tau"
			" & { always (i1[t]:sbf = 1 || [t > 0]) }:tau'") == T );
	}
	PS_CASE("K2 a lookback of 1 beside a complement broken at step 0 or 1") {
		CHECK( nonempty("{ always o1[t]:sbf = o1[t-1]:sbf }:tau"
			" & { always (i1[t]:sbf = 1 || [t > 1]) }:tau'") == T );
	}
	PS_CASE("K3 the complement alone is every program") {
		CHECK( nonempty("{ always (i1[t]:sbf = 1 || [t > 0]) }:tau'") == T );
	}
	PS_CASE("K4 no lookback beside the complement") {
		CHECK( nonempty("{ always o1[t]:sbf = 0 }:tau"
			" & { always (i1[t]:sbf = 1 || [t > 0]) }:tau'") == T );
	}
	PS_CASE("K5 a lookback of 2 beside a complement broken at step 0 or 1") {
		CHECK( nonempty("{ always o1[t]:sbf = o1[t-2]:sbf }:tau"
			" & { always (i1[t]:sbf = 1 || [t > 1]) }:tau'") == T );
	}
	PS_CASE("K6 a lookback of 2 beside a complement broken up to step 2") {
		CHECK( nonempty("{ always o1[t]:sbf = o1[t-2]:sbf }:tau"
			" & { always (i1[t]:sbf = 1 || [t > 2]) }:tau'") == T );
	}
	// A program with a constant value that is neither 0 nor 1 satisfies
	// the first literal, and the zero input breaks the last one at step 0.
	PS_CASE("K7 two positive literals, one with a lookback, beside a complement") {
		CHECK( nonempty("({ always (o1[t]:sbf & i1[t]:sbf' = 0"
			" -> i1[t]:sbf != 0) }:tau"
			" & { always (o1[t]:sbf = o1[t-1]:sbf' || [t > 0]) }:tau)"
			" & { always (o1[t]:sbf | i1[t]:sbf = 1 || [t > 0]) }:tau'")
			== T );
	}
	// A positive literal keeps its own start too: no program forces the
	// first input to be 1, so the second set is empty and so is the
	// intersection.
	PS_CASE("K8 a lookback of 1 beside a positive literal asked at step 0") {
		CHECK( nonempty("{ always o1[t]:sbf = o1[t-1]:sbf }:tau"
			" & { always (i1[t]:sbf = 1 || [t > 0]) }:tau") == F );
	}
	PS_CASE("K8' the positive literal alone is empty") {
		CHECK( nonempty("{ always (i1[t]:sbf = 1 || [t > 0]) }:tau") == F );
	}
	// The same statements in one literal are the same set: every statement
	// is asked from step 0 on, where the read of the step before says
	// nothing, and no program forces the first input to be 1.
	PS_CASE("K9 the one-literal spelling asks step 0 too") {
		CHECK( nonempty("{ (always o1[t]:sbf = o1[t-1]:sbf)"
			" && (always (i1[t]:sbf = 1 || [t > 0])) }:tau") == F );
	}
	PS_CASE("K9' and one always with both statements") {
		CHECK( nonempty("{ always (o1[t]:sbf = o1[t-1]:sbf"
			" && (i1[t]:sbf = 1 || [t > 0])) }:tau") == F );
	}
	// The input-free case.
	PS_CASE("K10 input-free literals asked at step 0 beside a lookback") {
		CHECK( nonempty("{ always o1[t]:sbf = o1[t-1]:sbf }:tau"
			" & { always (o1[t]:sbf = 1 || [t > 0]) }:tau"
			" & { always (o1[t]:sbf = 0 || [t > 0]) }:tau") == F );
	}
	PS_CASE("K10' the same statements in one literal") {
		CHECK( nonempty("{ (always o1[t]:sbf = o1[t-1]:sbf)"
			" && (always (o1[t]:sbf = 1 || [t > 0]))"
			" && (always (o1[t]:sbf = 0 || [t > 0])) }:tau") == F );
	}
	// A statement that looks back leaves the start of those beside it: the
	// first statement of the first literal looks nowhere back and asks the
	// first output to be 1 at step 0, against the third literal's 0 (F).
	PS_CASE("K10'' a temporal always that looks back leaves the start beside it") {
		CHECK( nonempty("{ (always (o1[t]:sbf = 1 || [t > 0]))"
			" && (always sometimes o2[t-1]:sbf = 1) }:tau"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau"
			" & { always (o1[t]:sbf = 0 || [t > 0]) }:tau") == F );
	}
	// The law behind it: { P && Q } is { P } & { Q }, so it lies in each of
	// them, also where Q looks back below a temporal operator.
	PS_CASE("K10'' the set of two statements lies in the set of each") {
		const std::string p = "(always (o1[t]:sbf = 1 || [t > 0]))";
		const std::string q = "(always sometimes o2[t-1]:sbf = 1)";
		const std::string both = "{ " + p + " && " + q + " }:tau";
		const std::string sp = "{ " + p + " }:tau", sq = "{ " + q + " }:tau";
		CHECK( nonempty((both + " & " + sp + "'").c_str()) == F );
		CHECK( nonempty((both + " & " + sq + "'").c_str()) == F );
		CHECK( nonempty((sp + " & " + sq + " & " + both + "'").c_str()) == F );
		// controls: P alone is larger, and without the third literal of
		// K10'' the set has a program
		CHECK( nonempty((sp + " & " + both + "'").c_str()) == T );
		CHECK( nonempty((both + " & { always o1[t]:sbf = o1[t-1]:sbf }:tau")
			.c_str()) == T );
	}
	// Without the temporal statement the literal starts at step 0 and keeps
	// its demand there, so the three demands at step 0 clash (K10).
	PS_CASE("K10''' the same literal without the temporal statement") {
		CHECK( nonempty("{ (always (o1[t]:sbf = 1 || [t > 0]))"
			" && (always o2[t]:sbf = 1) }:tau"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau"
			" & { always (o1[t]:sbf = 0 || [t > 0]) }:tau") == F );
	}
	// An always with a temporal body is written back to the shared start as
	// the other statements are: beside a literal that reads three steps
	// back, the first literal below is still asked at step 0, where the
	// first output is 1 and so the second one must be 1 some time later,
	// against its 0 (F). Left as written, the statement started at step 3
	// and the set was nonempty.
	PS_CASE("K10-4 a temporal always is asked from step 0 beside a deeper lookback") {
		CHECK( nonempty("{ always (o1[t]:sbf = 1 -> sometimes o2[t]:sbf = 1) }:tau"
			" & { always o2[t]:sbf = 0 }:tau"
			" & { always (o1[0]:sbf = 1) }:tau"
			" & { always o3[t-3]:sbf = 0 }:tau") == F );
	}
	// The same on a side of a union: the other side is empty (its output is
	// 0 from step 3 on, and then not 0), so the union is as empty as the
	// side with the temporal statement.
	PS_CASE("K10-5 the same on one side of a union") {
		CHECK( nonempty("({ (always (o1[t]:sbf = 1 -> sometimes o2[t]:sbf = 1))"
			" && (always o2[t]:sbf = 0) && (always (o1[0]:sbf = 1)) }:tau"
			" | { (always o3[t-3]:sbf = 0) && (always o3[t]:sbf != 0) }:tau)") == F );
	}
	// Control: without the demand on the first output the first output
	// may stay 0 and the statement holds, deeper lookback or not.
	PS_CASE("K10-6 control: the same without the step-0 demand") {
		CHECK( nonempty("{ always (o1[t]:sbf = 1 -> sometimes o2[t]:sbf = 1) }:tau"
			" & { always o2[t]:sbf = 0 }:tau"
			" & { always o3[t-3]:sbf = 0 }:tau") == T );
	}
	// The selector of a union is constant from before step 0 beside a
	// literal with a lookback as well: a program whose constant value
	// follows the first input is on neither side.
	PS_CASE("K11 a union beside a lookback") {
		CHECK( nonempty("({ always o1[t]:sbf = 1 }:tau"
			" | { always o1[t]:sbf = 0 }:tau)"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau"
			" & { always (o1[t]:sbf = i1[t]:sbf || [t > 0]) }:tau") == F );
	}
	// The negation of a sometimes statement is an always statement, which
	// starts where the sometimes started, at step 0, and not with the
	// always part that a literal with a deeper lookback starts at step 1:
	// no program is both in a set and outside it. Both answered T.
	PS_CASE("K12 a complemented sometimes beside a lookback, input-free") {
		CHECK( nonempty("{ sometimes o2[t]:sbf = 0 }:tau'"
			" & { sometimes o2[t]:sbf = 0 }:tau"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau") == F );
	}
	PS_CASE("K13 a complemented sometimes beside a lookback on an input") {
		CHECK( nonempty("{ sometimes o2[t]:sbf = 0 }:tau'"
			" & { sometimes o2[t]:sbf = 0 }:tau"
			" & { always (i1[t-1]:sbf = 1 -> o2[t]:sbf = 0) }:tau") == F );
	}
	// The complement asks step 0 as well: the third literal sets the
	// first output to 0 there.
	PS_CASE("K14 a complemented sometimes is asked at step 0") {
		CHECK( nonempty("{ sometimes o2[t]:sbf = 0 }:tau'"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau"
			" & { always (o2[t]:sbf = 0 || [t > 0]) }:tau") == F );
	}
	// Control: a program that never outputs 0 and keeps the other output.
	PS_CASE("K14' control: without the step-0 demand") {
		CHECK( nonempty("{ sometimes o2[t]:sbf = 0 }:tau'"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau") == T );
	}
	// The excluded middle: no program is outside X and outside X'.
	PS_CASE("K15 (X | X')' is empty for X with a lookback") {
		CHECK( nonempty("(({ sometimes o2[t]:sbf = 0 }:tau"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau)"
			" | ({ sometimes o2[t]:sbf = 0 }:tau"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau)')'") == F );
	}
	// A literal's always statements are one part, which starts at the
	// deepest lookback among them, and so does the sometimes statement of
	// its complement: a program that outputs 1 at step 0 is in the literal
	// and not in its complement.
	PS_CASE("K16 the complement of two always statements starts with their part") {
		CHECK( nonempty("{ always (o1[t]:sbf = 0 && o2[t]:sbf = o2[t-1]:sbf) }:tau'"
			" & { always (o1[t]:sbf = 0 && o2[t]:sbf = o2[t-1]:sbf"
			" && o3[t]:sbf = 1) }:tau") == F );
	}
	PS_CASE("K17 a literal of two always statements meets its complement") {
		CHECK( nonempty("{ always (o1[t]:sbf = 0 && o2[t]:sbf = o2[t-1]:sbf) }:tau'"
			" & { always (o1[t]:sbf = 0 && o2[t]:sbf = o2[t-1]:sbf) }:tau") == F );
	}
	PS_CASE("K18 and on an input") {
		CHECK( nonempty("{ always (o1[t]:sbf = i1[t]:sbf"
			" && o2[t]:sbf = o2[t-1]:sbf) }:tau'"
			" & { always (o1[t]:sbf = i1[t]:sbf"
			" && o2[t]:sbf = o2[t-1]:sbf) }:tau") == F );
	}
	// Control: a program that outputs 0 and changes the other output.
	PS_CASE("K18' control: the complement holds a changing output") {
		CHECK( nonempty("{ always (o1[t]:sbf = 0 && o2[t]:sbf = o2[t-1]:sbf) }:tau'"
			" & { always o1[t]:sbf = 0 }:tau") == T );
	}
	// The complement of `sometimes always` is an always statement with a
	// temporal body, written as a weak until beside a literal that reads
	// back.
	PS_CASE("K19 a complemented sometimes-always meets its literal") {
		CHECK( nonempty("{ sometimes always o2[t]:sbf = 1 }:tau'"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau"
			" & { sometimes always o2[t]:sbf = 1 }:tau") == F );
	}
	PS_CASE("K19' control: without the literal") {
		CHECK( nonempty("{ sometimes always o2[t]:sbf = 1 }:tau'"
			" & { always o1[t]:sbf = o1[t-1]:sbf }:tau") == T );
	}
}

TEST_SUITE("program_set abstraction") {

	PS_CASE("R1 globally feasible letters are not enough") {
		CHECK( nonempty("{ (always o1[t]:sbf = o1[t-1]:sbf)"
			" && (always (i1[t]:sbf = 1 -> o1[t]:sbf = 1))"
			" && (always (i1[t]:sbf = 0 -> o1[t]:sbf = 0)) }:tau") == F );
	}
	PS_CASE("R1' without the last conjunct, constant one") {
		CHECK( nonempty("{ (always o1[t]:sbf = o1[t-1]:sbf)"
			" && (always (i1[t]:sbf = 1 -> o1[t]:sbf = 1)) }:tau") == T );
	}
}

TEST_SUITE("program_set bare literals") {

	// The compiled expression of @p term: the formula and the hidden
	// streams. The verdict cases above decide both spellings; these pin
	// that the bare one compiles to the formula of the `always` one.
	program_set_compiled<node_t> compiled(const char* term) {
		tref t = nullptr;
		{
			use_hooks_guard<node_t> hooks_off(false);
			t = tau::get(term, parse_bf()).value_or(nullptr);
		}
		REQUIRE( t );
		auto e = program_set_of_term<node_t>(t);
		REQUIRE( e.has_value() );
		auto c = compile_program_set<node_t>(e.value());
		REQUIRE( c.has_value() );
		return c.value();
	}

	void check_same_compilation(const char* bare, const char* scoped) {
		auto b = compiled(bare), s = compiled(scoped);
		CAPTURE( tau::get(b.formula).to_str() );
		CAPTURE( tau::get(s.formula).to_str() );
		CHECK( matches_tree_mod_and_or(b.formula, s.formula) );
		CHECK( b.hidden == s.hidden );
		CHECK( b.inputs == s.inputs );
		CHECK( b.input_free == s.input_free );
	}

	TEST_CASE("a bare literal compiles as its always") {
		check_same_compilation("{ always o1[t]:sbf = i1[t]:sbf }:tau",
			"{ always o1[t]:sbf = i1[t]:sbf }:tau");
	}
	TEST_CASE("a bare complement compiles as the complement of its always") {
		check_same_compilation("{ always o1[t]:sbf = i1[t]:sbf }:tau'",
			"{ always o1[t]:sbf = i1[t]:sbf }:tau'");
	}
	TEST_CASE("a bare intersection with a complement") {
		check_same_compilation(
			"{ always o1[t]:sbf = i1[t]:sbf }:tau & { always o1[t]:sbf = 0 }:tau'",
			"{ always o1[t]:sbf = i1[t]:sbf }:tau"
			" & { always o1[t]:sbf = 0 }:tau'");
	}
	TEST_CASE("a bare union") {
		check_same_compilation(
			"{ always o1[t]:sbf = i1[t]:sbf }:tau | { always o1[t]:sbf = 0 }:tau",
			"{ always o1[t]:sbf = i1[t]:sbf }:tau"
			" | { always o1[t]:sbf = 0 }:tau");
	}
	// No `always` is read into a formula: a conjunct that reads t beside an
	// always statement is refused, and a past operator with no future one
	// is a statement about step 0 alone. A program that keeps it there and
	// breaks it later is in the literal and not in its always.
	TEST_CASE("one bare conjunct beside an always one is refused") {
		use_hooks_guard<node_t> hooks_off(false);
		CHECK( tau::get("{ (o1[t]:sbf = i1[t]:sbf) && always (o2[t]:sbf = 0) }:tau'",
			parse_bf()).value_or(nullptr) == nullptr );
	}
	PS_CASE("a past operator with no future one holds at step 0") {
		CHECK( nonempty("{ (o1[t]:sbf = 1) S (o2[t]:sbf = 1) }:tau"
			" & { always ((o1[t]:sbf = 1) S (o2[t]:sbf = 1)) }:tau'") == T );
		CHECK( nonempty("{ always ((o1[t]:sbf = 1) S (o2[t]:sbf = 1)) }:tau"
			" & { (o1[t]:sbf = 1) S (o2[t]:sbf = 1) }:tau'") == F );
	}
	// A single complement of an input-free literal is empty exactly when
	// its negation is unsatisfiable, so it compiles to the negation; the
	// set is not that of the negation (the universe of programs is fixed,
	// see T9'), which only a second complement in the same intersection
	// shows.
	TEST_CASE("an input-free bare complement compiles to the negation of its always") {
		auto c = compiled("{ always o1[t]:sbf = 1 }:tau'");
		CHECK( c.input_free );
		CHECK( matches_wff_mod_and_or(c.formula,
			"!(always o1[t]:sbf = 1)") );
	}
}

// An uninterpreted constant of a literal is a parameter of the expression,
// a constant symbol read as in any specification and never quantified, or a
// given value (fixed, through the API). The cases named "control:" give the
// same answers on devel, where the option ltl-parameters still existed: they
// pin the reading that stays, not the removal.
TEST_SUITE("program_set parameters") {

	PS_CASE("control: T14 the value 0 keeps the input masked, the value 1 does not") {
		const char* e = "{ always (i1[t]:sbf & <:c> = 0) }:tau";
		CHECK( nonempty(e) == T );
		CHECK( nonempty_with_first(e, false) == T );
		CHECK( nonempty_with_first(e, true) == F );
	}
	PS_CASE("a fixed assignment reaches the literal and leaves its value alone") {
		// With the literal's c fixed to zero, its inner c can still be one.
		const char* e = "{ <:c>:sbf = 0 && { <:c>:sbf = 1 }:tau != 0 }:tau";
		CHECK( nonempty_with_first(e, false) == T );
		CHECK( nonempty_with_first(e, true) == F );
	}
	PS_CASE("control: P1 a parameter shared by two leaves is one value in both") {
		const char* e = "{ always o1[t]:sbf = <:c> }:tau"
			" & { always o1[t]:sbf != <:c> }:tau";
		CHECK( nonempty(e) == F );
	}
	PS_CASE("control: P2 the program may read the parameter") {
		const char* e = "{ always o1[t]:sbf = <:c> }:tau";
		CHECK( nonempty(e) == T );
	}
	PS_CASE("control: P3 the value 1 admits a constant program equal to 1") {
		const char* e = "{ always (o1[t]:sbf = <:c> && o1[t]:sbf = 1) }:tau";
		CHECK( nonempty(e) == T );
	}
	// The complement predicts the input only: the program that writes 0
	// and keeps o2 at c is broken on the path where i1 is c.
	PS_CASE("control: P4 a parameter is no input of a complement") {
		const char* e = "{ always (i1[t]:sbf = <:c> -> o1[t]:sbf = 1) }:tau'"
			" & { always o2[t]:sbf = <:c> }:tau";
		CHECK( nonempty(e) == T );
	}
	PS_CASE("control: P5 a program that always writes 1 breaks the implication on no path") {
		const char* e = "{ always (i1[t]:sbf = <:c> -> o1[t]:sbf = 1) }:tau'"
			" & { always o1[t]:sbf = 1 }:tau";
		CHECK( nonempty(e) == F );
	}
	PS_CASE("control: P6 a complement beside a literal with a parameter") {
		const char* e = "{ always (i1[t]:sbf & <:c> = 0) }:tau"
			" & { always o1[t]:sbf = 0 }:tau'";
		CHECK( nonempty(e) == T );
	}
}

// The statements of a specification that share no output are asked apart
// (split_program_set). An input ties none together.
TEST_SUITE("program_set statements that share no output") {

	// What the set @p term spells falls into: "all n", "one of n", or
	// "whole".
	std::string split_of(const std::string& term) {
		auto e = program_set_of_term<node_t>(term_of(term.c_str()));
		REQUIRE( e.has_value() );
		auto s = split_program_set<node_t>(e.value());
		return !s ? "whole" : (s->all ? "all " : "one of ")
			+ std::to_string(s->sets.size());
	}

	// two values that differ on the group of o2 only, and a third
	// spelling of the first
	constexpr const char* differs_a = "{ always (o1[t]:sbf = i1[t]:sbf"
		" && o2[t]:sbf = 0) }:tau";
	constexpr const char* differs_b = "{ always o1[t]:sbf = i1[t]:sbf"
		" && always o2[t]:sbf = 1 }:tau";
	constexpr const char* same_a = "{ always o2[t]:sbf = 0"
		" && always o1[t]:sbf = i1[t]:sbf }:tau";

	std::string op(const char* a, const char* o, const char* b) {
		return std::string(a) + o + b;
	}

	TEST_CASE("the statements fall into one part for each output") {
		CHECK( split_of("{ always (o1[t]:sbf = i1[t]:sbf"
			" && o2[t]:sbf = i1[t]:sbf) }:tau") == "all 2" );
		CHECK( split_of("{ always (o1[t]:sbf = i1[t]:sbf"
			" && o2[t]:sbf = o1[t]:sbf) }:tau") == "whole" );
		// the statements that write no output are one part
		CHECK( split_of("{ always (o1[t]:sbf = 0 && o2[t]:sbf = 0"
			" && i2[t]:sbf = 0 && i3[t]:sbf = 0) }:tau") == "all 3" );
		// each is a statement about the whole trace, whatever it reads
		CHECK( split_of("{ always o1[t]:sbf = 0 && o2[0]:sbf = 1 }:tau")
			== "all 2" );
		CHECK( split_of("{ always (o1[t]:sbf = 0"
			" && (o2[t]:sbf = 1 || [t > 0])) }:tau") == "all 2" );
		CHECK( split_of("{ always o1[t]:sbf = 0"
			" && sometimes o2[t]:sbf = 1 }:tau") == "all 2" );
	}
	TEST_CASE("a program outside a value breaks one of its statements") {
		// the statement both hold is not asked
		CHECK( split_of(op(differs_a, " & ", differs_b) + "'")
			== "one of 1" );
		CHECK( split_of(op(differs_a, " & ", same_a) + "'")
			== "one of 0" );
		CHECK( split_of("{ always (o1[t]:sbf = 0"
			" && o2[t]:sbf = 0) }:tau'") == "one of 2" );
		CHECK( split_of("{ always o1[t]:sbf = o2[t]:sbf }:tau"
			" & { always (o1[t]:sbf = 0 && o2[t]:sbf = 0) }:tau'")
			== "whole" );
	}
	TEST_CASE("a specification that reads a value before step 0 is one statement") {
		CHECK( split_of("{ always (o1[t]:sbf = o1[t-1]:sbf"
			" && o2[t]:sbf = 0) }:tau") == "whole" );
	}
	// The constant is one value for both outputs: o1 and o2 apart would read
	// it apart.
	TEST_CASE("an uninterpreted constant keeps the outputs it meets together") {
		CHECK( split_of("{ always (o1[t]:sbf = 0 && o2[t]:sbf = 1) }:tau"
			" & { always (o1[t]:sbf = <:c>:sbf"
			" && o2[t]:sbf = <:c>:sbf) }:tau'") == "whole" );
	}
	// The program that writes 0 to o1 and 1 to o2 is outside the second
	// value whatever c is.
	PS_CASE("an uninterpreted constant shared by two outputs is one value") {
		CHECK( nonempty("{ always (o1[t]:sbf = 0 && o2[t]:sbf = 1) }:tau"
			" & { always (o1[t]:sbf = <:c>:sbf"
			" && o2[t]:sbf = <:c>:sbf) }:tau'") == T );
	}
	PS_CASE("two values that differ on one output are not equal") {
		CHECK( nonempty(op(differs_a, " ^ ", differs_b).c_str()) == T );
		CHECK( nonempty(op(differs_a, " & ", differs_b).append("'")
			.c_str()) == T );
		CHECK( nonempty(op(differs_b, " & ", differs_a).append("'")
			.c_str()) == T );
	}
	PS_CASE("two spellings of one value are equal") {
		CHECK( nonempty(op(differs_a, " ^ ", same_a).c_str()) == F );
		CHECK( nonempty(op(same_a, " & ", differs_a).append("'")
			.c_str()) == F );
	}
	// At o1 the program is outside the complemented value, but no program
	// keeps the input i2 at 0: the intersection is empty.
	PS_CASE("a part with no program empties the intersection") {
		CHECK( nonempty("{ always (o1[t]:sbf = 0 && o2[t]:sbf = 0"
			" && i2[t]:sbf = 0) }:tau & { always o1[t]:sbf = 1 }:tau'")
			== F );
		CHECK( nonempty("{ always (o1[t]:sbf = 0 && o2[t]:sbf = 0)"
			" }:tau & { always o1[t]:sbf = 1 }:tau'") == T );
	}
}

// The compiled specification of an expression with parameters.
TEST_SUITE("program_set parameter compilation") {

	TEST_CASE("control: a parameter stays the constant it is in the literal") {
		auto c = api<node_t>::program_set_compile(
			term_of("{ always (i1[t]:sbf & <:c> = 0) }:tau"));
		REQUIRE( c.has_value() );
		REQUIRE( c.value().parameters.size() == 1 );
		CHECK( c.value().parameters[0].name == ":c" );
		CHECK( c.value().hidden.empty() );
		REQUIRE( c.value().inputs.size() == 1 );
		CHECK( c.value().inputs[0].first == "i1" );
		const std::string s = tau::get(c.value().formula).to_str();
		CHECK( s.find("<:c>") != std::string::npos );
		CHECK( s.find("w_ps") == std::string::npos );
	}

	TEST_CASE("control: one name is one parameter in every literal") {
		auto c = api<node_t>::program_set_compile(term_of(
			"{ always o1[t]:sbf = <:c> }:tau"
			" & { always o1[t]:sbf != <:c> }:tau"));
		REQUIRE( c.has_value() );
		CHECK( c.value().parameters.size() == 1 );
		CHECK( c.value().input_free );
		CHECK( c.value().hidden.empty() );
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("one name at two types is two parameters, each with its own value") {
		// A constant has one type in a command: written in one term,
		// the two literals are a type error and give no tree.
		{
			use_hooks_guard<node_t> hooks_off(false);
			CHECK( tau::get("{ always o1[t]:sbf = <:c>:sbf }:tau"
				" & { always o2[t]:bv[8] = <:c>:bv[8] }:tau",
				parse_bf()).value_or(nullptr) == nullptr );
		}
		// Each read on its own and joined by hand, as a caller of the
		// library may build it, the name is met at two types.
		tref sbf_literal = term_of("{ always o1[t]:sbf = <:c>:sbf }:tau");
		tref bv_literal = term_of("{ always o2[t]:bv[8] = <:c>:bv[8] }:tau");
		tref both = nullptr;
		{
			use_hooks_guard<node_t> hooks_off(false);
			both = tau::build_bf_and(sbf_literal, bv_literal);
		}
		auto expr = program_set_of_term<node_t>(both);
		REQUIRE( expr.has_value() );
		auto params = program_set_parameters<node_t>(expr.value());
		// the type is part of the constant: both are listed
		REQUIRE( params.size() == 2 );
		CHECK( params[0].name == ":c" );
		CHECK( params[1].name == ":c" );
		CHECK( params[0].type != params[1].type );
		// a value for the first fixes it alone: the other stays listed
		subtree_map<node_t, tref> values;
		values[params[0].constant] = tau::_1(params[0].type);
		auto fixed = program_set_with_values<node_t>(expr.value(), values);
		auto rest = program_set_parameters<node_t>(fixed);
		REQUIRE( rest.size() == 1 );
		CHECK( rest[0].type == params[1].type );
		// and a value for the listed second one leaves none
		values[params[1].constant] = tau::_1(params[1].type);
		CHECK( program_set_parameters<node_t>(
			program_set_with_values<node_t>(expr.value(), values))
				.empty() );
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE("control: two names are two parameters") {
		auto expr = program_set_of_term<node_t>(term_of(
			"{ always o1[t]:sbf = <:c>:sbf }:tau"
			" & { always o2[t]:sbf = <:d>:sbf }:tau"));
		REQUIRE( expr.has_value() );
		CHECK( program_set_parameters<node_t>(expr.value()).size() == 2 );
	}

	TEST_CASE("control: a complement predicts the input only, the parameter gets no stream") {
		auto c = api<node_t>::program_set_compile(term_of(
			"{ always (i1[t]:sbf = <:c> -> o1[t]:sbf = 1) }:tau'"));
		REQUIRE( c.has_value() );
		REQUIRE( c.value().hidden.size() == 1 );
		CHECK( c.value().hidden[0].first == "w_ps0_d_i1" );
		REQUIRE( c.value().negatives.size() == 1 );
		CHECK( c.value().negatives[0].predictions
			== std::vector<std::string>{ "w_ps0_d_i1" } );
		const std::string s = tau::get(c.value().formula).to_str();
		CHECK( s.find("<:c>") != std::string::npos );
	}

	// The streams are numbered in the order the literals are compiled,
	// the left operand first, whatever order the compiler evaluates the
	// arguments of a call in.
	TEST_CASE("two complements are numbered left to right") {
		auto c = api<node_t>::program_set_compile(term_of(
			"{ always (o1[t]:sbf = o1[t-1]:sbf && i1[t]:sbf = 0) }:tau'"
			" & { always o2[t]:sbf = i1[t]:sbf }:tau'"));
		REQUIRE( c.has_value() );
		REQUIRE( c.value().negatives.size() == 2 );
		// each predicts i1 and the input that tells the two input paths
		// apart, which break the one and the other literal
		REQUIRE( c.value().universe_inputs
			== std::vector<std::string>{ "w_ps_u0" } );
		REQUIRE( c.value().hidden.size() == 4 );
		CHECK( c.value().hidden[0].first == "w_ps0_d_i1" );
		CHECK( c.value().hidden[2].first == "w_ps1_d_i1" );
		REQUIRE( c.value().negatives[0].predictions.size() == 2 );
		REQUIRE( c.value().negatives[1].predictions.size() == 2 );
		CHECK( c.value().negatives[0].predictions[0] == "w_ps0_d_i1" );
		CHECK( c.value().negatives[1].predictions[0] == "w_ps1_d_i1" );
	}

	TEST_CASE("control: a single complement keeps the first stream") {
		auto c = api<node_t>::program_set_compile(term_of(
			"{ always o2[t]:sbf = i1[t]:sbf }:tau'"));
		REQUIRE( c.has_value() );
		REQUIRE( c.value().hidden.size() == 1 );
		CHECK( c.value().hidden[0].first == "w_ps0_d_i1" );
	}

	TEST_CASE("a fixed value leaves no parameter") {
		tref t = term_of("{ always (i1[t]:sbf & <:c> = 0) }:tau");
		auto expr = program_set_of_term<node_t>(t);
		REQUIRE( expr.has_value() );
		auto params = program_set_parameters<node_t>(expr.value());
		REQUIRE( params.size() == 1 );
		subtree_map<node_t, tref> values;
		values[params[0].constant] = tau::_1(params[0].type);
		auto fixed = program_set_with_values<node_t>(expr.value(), values);
		CHECK( program_set_parameters<node_t>(fixed).empty() );
		// the key built for the name and type is the same key
		subtree_map<node_t, tref> built;
		built[tau::build_bf_uconst("", "c", params[0].type)]
			= tau::_1(params[0].type);
		CHECK( program_set_parameters<node_t>(
			program_set_with_values<node_t>(expr.value(), built)).empty() );
	}

	TEST_CASE("a library assignment stops at the literal depth") {
		auto expr = program_set_of_term<node_t>(term_of(
			"{ o1[0]:tau = { o2[0]:tau = { o3[0]:sbf = <:c>:sbf }:tau"
			" && o4[0]:sbf = <:d>:sbf }:tau && o5[0]:sbf = <:c>:sbf }:tau"));
		REQUIRE( expr.has_value() );
		auto params = program_set_parameters<node_t>(expr.value());
		REQUIRE( params.size() == 1 );
		const auto type = params.front().type;
		subtree_map<node_t, tref> values;
		values[tau::build_bf_uconst("", "c", type)] = tau::_1(type);
		auto fixed = program_set_with_values<node_t>(expr.value(), values);
		CHECK( program_set_parameters<node_t>(fixed).empty() );
		REQUIRE( fixed.spec != nullptr );
		// Nested c survives even though the same spelling was bound above.
		const auto text = tau::get(fixed.spec).to_str();
		CHECK( text.find("<:c>") != std::string::npos );
		CHECK( text.find("<:d>") != std::string::npos );
		CHECK( program_set_parameters<node_t>(expr.value()).size() == 1 );
	}
}

// The semantic operators: at the top level of a
// specification -S, S1 &&& S2 and S1 ||| S2 are the complement,
// intersection and union of the sets of programs, the values
// { S }:tau', { S1 }:tau & { S2 }:tau and { S1 }:tau | { S2 }:tau (one
// Boolean algebra for type tau). Each is decided through the API as
// `realizable`, `sat` and `valid` ask it, and agrees with its values.
namespace {

std::optional<bool> api_verdict(result<bool> r) {
	if (!r.has_value()) {
		std::ostringstream why;
		r.report().print(idni::diagnostics::sinks{
			.error = &why, .warning = &why, .info = {} },
			term::colors(false));
		MESSAGE( why.str() );
		return std::nullopt;
	}
	return r.value();
}

// { S }:tau, the value (the set of programs) of the specification S
std::string set_of(const std::string& s) { return "{ " + s + " }:tau"; }

const std::string copier = "always o1[t]:sbf = i1[t]:sbf";
const std::string zero = "always o1[t]:sbf = 0";
// no program makes the environment raise its input
const std::string forced = "sometimes i1[t]:sbf = 1";

} // namespace

TEST_SUITE("semantic operators") {

	PS_CASE("each operator is the operation of sets on braces") {
		struct row {
			std::string semantic, braces;
			std::optional<bool> want;
		};
		const std::string C = "(" + copier + ")", Z = "(" + zero + ")",
			I = "(" + forced + ")";
		for (const row& x : std::initializer_list<row>{
			{ "-" + C, set_of(copier) + "'", T },
			{ "-" + I, set_of(forced) + "'", T },
			{ C + " &&& " + Z, set_of(copier) + " & " + set_of(zero), F },
			{ C + " &&& -" + Z, set_of(copier) + " & "
				+ set_of(zero) + "'", T },
			{ C + " ||| " + Z, set_of(copier) + " | " + set_of(zero), T },
			{ C + " &&& -" + C, set_of(copier) + " & "
				+ set_of(copier) + "'", F },
			{ I + " ||| " + I, set_of(forced) + " | " + set_of(forced), F },
			{ "--" + C, set_of(copier) + "''", T },
			{ "-" + I + " &&& " + Z, set_of(forced) + "' & "
				+ set_of(zero), T } })
		{
			CAPTURE( x.semantic );
			CHECK( api_verdict(api<node_t>::realizable(x.semantic))
				== x.want );
			CHECK( nonempty(x.braces.c_str()) == x.want );
		}
	}

	// sat of a set is its nonemptiness (sat means realizable), unsat its
	// emptiness, and valid holds when every program is in the set.
	PS_CASE("sat, unsat and valid of a set") {
		const std::string C = "(" + copier + ")";
		CHECK( api_verdict(api<node_t>::sat("-" + C)) == T );
		CHECK( api_verdict(api<node_t>::sat(C + " &&& -" + C)) == F );
		CHECK( api_verdict(api<node_t>::unsat(C + " &&& -" + C)) == T );
		CHECK( api_verdict(api<node_t>::valid(C + " ||| -" + C)) == T );
		CHECK( api_verdict(api<node_t>::valid("-" + C)) == F );
		CHECK( api_verdict(api<node_t>::valid(C)) == F );
		// De Morgan: -(S1 &&& S2) and -S1 ||| -S2 hold the same programs,
		// so their symmetric difference is empty
		const std::string Z = "(" + zero + ")";
		const std::string lhs = set_of(copier) + " & " + set_of(zero);
		const std::string rhs = set_of(copier) + "' | " + set_of(zero) + "'";
		CHECK( nonempty(("(" + lhs + ")' & (" + rhs + ")'").c_str()) == F );
		CHECK( nonempty(("(" + lhs + ") & (" + rhs + ")").c_str()) == F );
		CHECK( api_verdict(api<node_t>::sat("-(" + C + " &&& " + Z
			+ ") &&& " + C + " &&& " + Z)) == F );
	}

	// every program meets T and none meets F, so -T is the empty set and
	// -F the set of every program
	PS_CASE("the complements of T and F") {
		CHECK( api_verdict(api<node_t>::realizable("-T")) == F );
		CHECK( api_verdict(api<node_t>::sat("-T")) == F );
		CHECK( api_verdict(api<node_t>::unsat("-T")) == T );
		CHECK( api_verdict(api<node_t>::valid("-T")) == F );
		CHECK( api_verdict(api<node_t>::realizable("-F")) == T );
		CHECK( api_verdict(api<node_t>::sat("-F")) == T );
		CHECK( api_verdict(api<node_t>::unsat("-F")) == F );
		CHECK( api_verdict(api<node_t>::valid("-F")) == T );
	}

	// syntactic binds more strongly than semantic: a &&& b && c is
	// a &&& (b && c), and -a && b is -(a && b)
	PS_CASE("the syntactic operators bind more strongly") {
		CHECK( api_verdict(api<node_t>::realizable("(" + copier + ") &&& "
			"(" + copier + ") && (" + zero + ")")) == F );
		CHECK( api_verdict(api<node_t>::realizable("-(" + copier + ") && ("
			+ zero + ")")) == T );
	}

	TEST_CASE("below a syntactic operator a semantic one is refused") {
		for (const std::string& s : {
			"G (-(" + copier + "))",
			"(" + zero + ") && (-(" + copier + "))",
			"!(" + copier + " &&& " + zero + ")",
			std::string("ex x:sbf (-(always o1[t]:sbf = x))") })
		{
			CAPTURE( s );
			auto r = api<node_t>::realizable(s);
			REQUIRE( !r.has_value() );
			std::ostringstream why;
			r.report().print(idni::diagnostics::sinks{
				.error = &why, .warning = &why, .info = {} },
				term::colors(false));
			CHECK( why.str().find("allowed only at the top level")
				!= std::string::npos );
		}
	}
}
