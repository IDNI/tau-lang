// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The early-time analysis (src/early_time.h): the bound a time constraint
// gives, which reads a formula asks before the step they exist, the
// warning, and rewrite_explicit_time.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <array>

namespace {

// The tree of `src` as written: no type inference, no forward shift.
tref written(const std::string& src) {
	tref aw = nullptr;
	tau::get_options opts{ .infer_ba_types = false,
		.reget_with_hooks = false, .as_written = &aw };
	auto r = tau::get(src, opts);
	return r.has_value() ? aw : nullptr;
}

// The top-most formula of `src`.
tref wff_of(const std::string& src) {
	tref aw = written(src);
	return aw ? tau::get(aw).find_top(is<node_t, tau::wff>) : nullptr;
}

size_t bound(const std::string& src, bool holds = true) {
	tref w = wff_of(src);
	CAPTURE(src);
	REQUIRE( w != nullptr );
	return early_time_guard_bound<node_t>(w, holds);
}

std::vector<early_time_read> uncovered(const std::string& src) {
	tref w = written(src);
	CAPTURE(src);
	REQUIRE( w != nullptr );
	return early_time_uncovered_reads<node_t>(w);
}

// The rewrite of `src` and its printed form.
std::string rewritten(const std::string& src) {
	auto r = rewrite_explicit_time<node_t>(written(src));
	return r.has_value() ? early_time_str<node_t>(r.value())
		: std::string("ERROR");
}

std::string rewritten_valid(const std::string& src) {
	auto r = rewrite_explicit_time<node_t>(written(src), true);
	return r.has_value() ? early_time_str<node_t>(r.value())
		: std::string("ERROR");
}

// The refusal of the rewrite of the tree t, "" when it is rewritten.
std::string refusal(tref t) {
	auto r = rewrite_explicit_time<node_t>(t);
	if (r.has_value()) return {};
	std::stringstream os;
	r.report().print(os);
	return os.str();
}

// The tree of `src` after type inference, without the hooks, as the REPL
// stores a formula: its tau constants hold their specifications as values,
// as in a history entry (with the hooks, `{ ... }:tau != 0` is folded).
tref inferred(const std::string& src) {
	tau::get_options opts{ .reget_with_hooks = false };
	auto r = tau::get(src, opts);
	return r.has_value() ? r.value() : nullptr;
}

// Whether the printed rewrite parses again and covers every read.
bool rewrite_round_trips(const std::string& src) {
	std::string out = rewritten(src);
	if (out == "ERROR") return false;
	tref again = written(out);
	return again && uncovered(out).empty();
}

constexpr size_t never = early_time_never;

// The limit @p f reached, run as a command whose time limit passed before
// it started, with a whole poll period of polls before the next check;
// none when @p f returned.
template <typename F>
limit_kind past_the_time_limit(F&& f) {
	const size_t saved = time_limit_param;
	time_limit_param = 1;
	limit_kind reached = limit_kind::none;
	{
		limits_scope command;
		limits().deadline = limits_state::clock::now();
		limits_countdown = limits_poll_period;
		try { f(); }
		catch (const limit_reached& e) { reached = e.kind; }
	}
	time_limit_param = saved;
	return reached;
}

// `(always o1[t] = 0) && (always o2[t] = 0) && ...` with n conjuncts
std::string many_conjuncts(size_t n) {
	std::string s;
	for (size_t i = 0; i < n; ++i)
		s += std::string(i ? " && " : "") + "(always o"
			+ std::to_string(i % 3 + 1) + "[t] = 0)";
	return s;
}

// The tree of many_conjuncts(n) as written, built from its three
// statements: the parser reads a long chain of conjunctions in more than
// quadratic time (1000 conjuncts took 173 s in a Devel build, 5000 far past
// the test timeout), and no limit of the walk bounds the parse. The hooks
// are off, as they are for a tree read as written, so no conjunct is
// folded into another.
tref many_conjuncts_written(size_t n) {
	std::array<tref, 3> statements{};
	for (size_t k = 0; k < statements.size(); ++k) {
		statements[k] = wff_of("always o" + std::to_string(k + 1)
			+ "[t] = 0");
		REQUIRE( statements[k] != nullptr );
	}
	use_hooks_guard<node_t> hooks_off(false);
	tref fm = nullptr;
	for (size_t i = 0; i < n; ++i)
		fm = fm ? tau::build_wff_and(fm, statements[i % 3])
			: statements[i % 3];
	return fm;
}

} // namespace

TEST_SUITE("early_time_guard_bound") {

	TEST_CASE("each constraint form, either side, true") {
		CHECK( bound("[t >= 3]") == 3 );
		CHECK( bound("[3 <= t]") == 3 );
		CHECK( bound("[t > 3]") == 4 );
		CHECK( bound("[3 < t]") == 4 );
		CHECK( bound("[t = 3]") == 3 );
		CHECK( bound("[3 = t]") == 3 );
		CHECK( bound("[t != 3]") == 0 );
		CHECK( bound("[t != 0]") == 1 );
		CHECK( bound("[t < 3]") == 0 );
		CHECK( bound("[3 > t]") == 0 );
		CHECK( bound("[t <= 3]") == 0 );
		CHECK( bound("[3 >= t]") == 0 );
		CHECK( bound("[t < 0]") == never );
		CHECK( bound("[t != 0] && [t != 1]") == 2 );
		CHECK( bound("[t != 1] && [t > 0]") == 2 );
	}

	TEST_CASE("each constraint form, false") {
		CHECK( bound("[t >= 3]", false) == 0 );
		CHECK( bound("[t > 3]", false) == 0 );
		CHECK( bound("[t = 3]", false) == 0 );
		CHECK( bound("[t = 0]", false) == 1 );
		CHECK( bound("[t != 3]", false) == 3 );
		CHECK( bound("[t < 3]", false) == 3 );
		CHECK( bound("[3 > t]", false) == 3 );
		CHECK( bound("[t <= 3]", false) == 4 );
		CHECK( bound("[3 >= t]", false) == 4 );
		CHECK( bound("[t >= 0]", false) == never );
	}

	TEST_CASE("polarity through the connectives") {
		CHECK( bound("![t < 2]") == 2 );
		CHECK( bound("!![t > 1]") == 2 );
		CHECK( bound("[t > 1] && [t > 4]") == 5 );
		CHECK( bound("[t > 1] || [t > 4]") == 2 );
		CHECK( bound("!([t < 2] || [t < 5])") == 5 );
		CHECK( bound("!([t > 1] && o1[t] = 0)") == 0 );
		CHECK( bound("[t < 2] -> [t > 6]") == 2 );
		CHECK( bound("([t < 2] -> F)", false) == 0 );
		CHECK( bound("T", false) == never );
		CHECK( bound("F") == never );
		CHECK( bound("o1[t] = 0") == 0 );
		CHECK( bound("all x ([t > 2] && x = 0)") == 3 );
		CHECK( bound("G [t > 2]") == 0 );
	}

	TEST_CASE("the conditional, xor, equivalence, <- and ex") {
		CHECK( bound("[t > 2] ? [t > 5] : F") == 6 );
		CHECK( bound("[t > 2] ? [t > 5] : F", false) == 0 );
		CHECK( bound("[t > 2] ^^ [t > 5]") == 3 );
		CHECK( bound("[t > 2] ^^ [t > 5]", false) == 0 );
		CHECK( bound("[t > 2] <-> [t > 5]") == 0 );
		CHECK( bound("[t > 2] <-> [t > 5]", false) == 3 );
		CHECK( bound("[t > 5] <- [t > 2]") == 0 );
		CHECK( bound("[t > 5] <- [t > 2]", false) == 3 );
		CHECK( bound("ex x ([t > 2] && x = 0)") == 3 );
	}
}

TEST_SUITE("early_time_uncovered_reads") {

	TEST_CASE("a read without a guard") {
		auto u = uncovered("G o1[t-1] = 0");
		REQUIRE( u.size() == 1 );
		CHECK( u[0].lookback == 1 );
		CHECK( u[0].bound == 0 );
		CHECK( early_time_read_str<node_t>(u[0].read) == "o1[t-1]" );
	}

	TEST_CASE("guards through ->, <-, &&, || and !") {
		CHECK( uncovered("G ([t > 0] -> o1[t-1] = 0)").empty() );
		CHECK( uncovered("G ([t >= 1] -> o1[t-1] = 0)").empty() );
		CHECK( uncovered("G ([1 <= t] -> o1[t-1] = 0)").empty() );
		CHECK( uncovered("G ([0 < t] -> o1[t-1] = 0)").empty() );
		CHECK( uncovered("G (o1[t-1] = 0 <- [t > 0])").empty() );
		CHECK( uncovered("G ([t > 0] && o1[t-1] = 0)").empty() );
		CHECK( uncovered("G (o1[t-1] = 0 && [t > 0])").empty() );
		CHECK( uncovered("G (![t > 0] || o1[t-1] = 0)").empty() );
		CHECK( uncovered("G ([t < 1] || o1[t-1] = 0)").empty() );
		CHECK( uncovered("G (!([t < 1] || o1[t-1] != 0))").empty() );
		CHECK( uncovered("G (!([t > 0] -> o1[t-1] = 0))").empty() );
		CHECK( uncovered("G ([t != 0] -> o1[t-1] = 0)").empty() );
		CHECK( uncovered("G ([t = 2] -> o1[t-2] = 0)").empty() );
		CHECK( uncovered("G (([t != 0] && [t != 1]) -> o1[t-2] = 0)")
			.empty() );
		CHECK( uncovered("G ([t > 0] ? o1[t-1] = 0 : o1[t] = 0)").empty() );
	}

	TEST_CASE("guards that do not cover") {
		CHECK( uncovered("G ([t != 3] -> o1[t-1] = 0)").size() == 1 );
		CHECK( uncovered("G ([t < 3] -> o1[t-1] = 0)").size() == 1 );
		CHECK( uncovered("G ([t > 0] || o1[t-1] = 0)").size() == 1 );
		CHECK( uncovered("G ([t > 0] ? o1[t] = 0 : o1[t-1] = 0)").size() == 1 );
		CHECK( uncovered("G ([t > 0] <-> o1[t-1] = 0)").size() == 1 );
		auto u = uncovered("G ([t > 0] -> o1[t-2] = 0)");
		REQUIRE( u.size() == 1 );
		CHECK( u[0].lookback == 2 );
		CHECK( u[0].bound == 1 );
	}

	TEST_CASE("future operators and quantifiers carry the bound") {
		CHECK( uncovered("G ([t > 0] -> G o1[t-1] = 0)").empty() );
		CHECK( uncovered("G ([t > 0] -> F (o1[t-1] = 0 U o2[t] = 0))").empty() );
		CHECK( uncovered("F ([t > 1] && G F o1[t-2] = 0)").empty() );
		CHECK( uncovered("G ([t > 0] -> all x o1[t-1] = x)").empty() );
		CHECK( uncovered("G all x ([t > 0] -> o1[t-1] = x)").empty() );
		CHECK( uncovered("F ([t > 0] && G o1[t-1] = 0)").empty() );
	}

	TEST_CASE("past operators do not carry it") {
		CHECK( uncovered("G ([t > 0] -> H (o1[t-1] = 0))").size() == 1 );
		CHECK( uncovered("G ([t > 0] -> O (o1[t-1] = 0))").size() == 1 );
		CHECK( uncovered("G ([t > 0] -> (o1[t] = 0 S o1[t-1] = 0))")
			.size() == 1 );
		CHECK( uncovered("G H ([t > 0] -> o1[t-1] = 0)").empty() );
		// the left operand of S and T is asked from step 1 on (review
		// c14-02): one step back is covered there, two are not
		CHECK( uncovered("G (o1[t-1] = 0 S o1[t] = 1)").empty() );
		CHECK( uncovered("G (o1[t-1] = 0 T o1[t] = 1)").empty() );
		CHECK( uncovered("G (o1[t-2] = 0 S o1[t] = 1)").size() == 1 );
		CHECK( uncovered("G (o1[t-2] = 0 T o1[t] = 1)").size() == 1 );
		CHECK( uncovered("G (o1[t] = 1 S o1[t-1] = 0)").size() == 1 );
		// an S asked only at step 0 asks only its right operand
		CHECK( uncovered("G ([t = 0] -> (o1[t-2] = 0 S o2[t] = 1))")
			.empty() );
		CHECK( uncovered("G ([t = 1] -> (o1[t-2] = 0 S o2[t] = 1))")
			.size() == 1 );
		CHECK( uncovered("G (o1[t] = 0 T ([t > 0] && o1[t-1] = 0))")
			.empty() );
	}

	TEST_CASE("fixed positions and forward reads need no cover") {
		CHECK( uncovered("G (o1[3] = 0 && o2[t+1] = o2[t])").empty() );
		CHECK( uncovered("o1[0] = 0 && G o1[t+1] = o1[t]").empty() );
	}

	TEST_CASE("several reads, several lookbacks") {
		auto u = uncovered("G ([t > 0] -> (o1[t-1] = 0 && o2[t-2] = 0))");
		REQUIRE( u.size() == 1 );
		CHECK( u[0].lookback == 2 );
		auto v = uncovered("G ([t > 1] -> o1[t-1] = 0) && G o2[t-3] = 0");
		REQUIRE( v.size() == 1 );
		CHECK( v[0].lookback == 3 );
		CHECK( uncovered("G (o1[t-1] = 0 && o2[t-2] = 0)").size() == 2 );
	}

	TEST_CASE("a guard on another time variable covers") {
		CHECK( uncovered("G ([s > 0] -> o1[t-1] = 0)").empty() );
	}

	// a past operator that no step asks asks its operands at no step
	TEST_CASE("a past operator asked at no step reads nothing") {
		CHECK( uncovered("G ([t < 0] -> (o1[t] = 0 S o2[t-1] = 1))")
			.empty() );
		CHECK( uncovered("G ([t < 0] -> H o1[t-1] = 0)").empty() );
	}

	TEST_CASE("definition bodies") {
		CHECK( uncovered("p(x) := o1[t-1] = x. G p(0)").size() == 1 );
		CHECK( uncovered("p(x) := [t > 0] -> o1[t-1] = x. G p(0)")
			.empty() );
	}

	// The formula of `-φ` is a specification of its own: a guard outside
	// does not cover its reads, a guard inside does
	TEST_CASE("the formula of a semantic negation starts on its own") {
		auto u = uncovered("G ([t > 0] -> -(o1[t-1] = 0))");
		REQUIRE( u.size() == 1 );
		CHECK( u[0].lookback == 1 );
		CHECK( u[0].bound == 0 );
		CHECK( uncovered("G (o2[t] = 0 && -(G ([t > 0] -> i1[t-1] = 0)))")
			.empty() );
	}
}

TEST_SUITE("early_time_warning") {

	TEST_CASE("names the read, the step and both forms") {
		auto w = early_time_warning<node_t>(written("G o1[t-1] = 0"));
		CHECK( w.find("o1[t-1] is read at step 0, where it does not "
			"exist; the atom is false there") != std::string::npos );
		CHECK( w.find("from step 1 on") != std::string::npos );
		CHECK( w.find("shifted forward") != std::string::npos );
	}

	TEST_CASE("no forward form beside a time constraint") {
		auto w = early_time_warning<node_t>(
			written("G ([t != 3] -> o1[t-1] = 0)"));
		CHECK( !w.empty() );
		CHECK( w.find("shifted forward") == std::string::npos );
	}

	TEST_CASE("nothing for a covered specification") {
		CHECK( early_time_warning<node_t>(
			written("G ([t > 0] -> o1[t-1] = 0)")).empty() );
	}

	TEST_CASE("each suggestion is covered and parses") {
		for (const char* src : { "G o1[t-1] = 0",
			"G ([t != 3] -> o1[t-1] = 0)", "F o1[t-2] = 1",
			"(o1[t] = 0) U (o1[t-1] = 1)", "G H (o1[t-1] = 0)",
			"G (o1[t] = 0 S o1[t-1] = 1)" })
		{
			auto w = early_time_warning<node_t>(written(src));
			CAPTURE(src);
			REQUIRE( !w.empty() );
			for (const char* lead : { "write: ", "forward: " }) {
				auto at = w.find(lead);
				if (at == std::string::npos) continue;
				auto from = at + std::string(lead).size();
				std::string form = w.substr(from,
					w.find('\n', from) - from);
				CAPTURE(form);
				CHECK( written(form) != nullptr );
				CHECK( uncovered(form).empty() );
			}
		}
	}
}

TEST_SUITE("rewrite_explicit_time") {

	TEST_CASE("a lag on a program set's hidden stream starts nothing later") {
		// the system chose w_ps0_d_i1 before the step it is read at, so
		// the statement starts at step 0 (body_max_lookback) and is not
		// shifted, nor reported as an early read
		CHECK( uncovered("G o1[t] = w_ps0_d_i1[t-1]").empty() );
		CHECK( rewritten("G o1[t] = w_ps0_d_i1[t-1]")
			== "always o1[t] = w_ps0_d_i1[t-1]." );
		// control: the same lag on a stream of the user starts at 1
		CHECK( uncovered("G o1[t] = o2[t-1]").size() == 1 );
		CHECK( rewritten("G o1[t] = o2[t-1]")
			== "always o1[t+1] = o2[t]." );
	}

	TEST_CASE("a formula with no early read is kept") {
		CHECK( rewritten("G o1[t] = 0") == "always o1[t] = 0." );
		CHECK( rewritten("G ([t > 0] -> o1[t-1] = 0)")
			== tau::get(written("G ([t > 0] -> o1[t-1] = 0)")).to_str() );
	}

	TEST_CASE("the always part shifted together") {
		CHECK( rewritten("G o1[t-1] = 0") == "always o1[t] = 0." );
		// both statements start at the deepest lookback, 2
		CHECK( rewritten("(G o1[t] = 1) && (G o2[t] = o2[t-2])")
			== "always o1[t+2] = 1 && always o2[t+2] = o2[t]." );
	}

	TEST_CASE("the always part guarded together") {
		std::string r = rewritten(
			"(G ([t != 5] -> o1[t] = 1)) && (G o2[t] = o2[t-1])");
		CHECK( r.find("[t > 0]") != std::string::npos );
		CHECK( rewrite_round_trips(
			"(G ([t != 5] -> o1[t] = 1)) && (G o2[t] = o2[t-1])") );
	}

	// A future operator in the formula of `-φ` is no statement of the
	// formula around it: a top-level `-φ` is a bare conjunct, not refused
	TEST_CASE("a semantic negation of a statement is a bare conjunct") {
		CHECK( refusal(written("(G o1[t-1] = 0) && -(G i1[t] = 0)"))
			.empty() );
		CHECK( refusal(written("(G o1[t-1] = 0) && -(F i1[t] = 0)"))
			.empty() );
	}

	TEST_CASE("a sometimes statement starts at its own lookback") {
		CHECK( rewritten("F o1[t-2] = 1") == "F o1[t] = 1." );
		CHECK( rewrite_round_trips("F ([t != 4] && o1[t-2] = 1)") );
	}

	TEST_CASE("each result covers every read and parses") {
		for (const char* src : { "G o1[t-1] = 0", "o1[t-1] = 0",
			"(G o1[t] = 0) && (G F o2[t-1] = 1) && (F o1[t] != 0)",
			"(o1[t] = 0) U (o1[t-1] = 1)",
			"G (o1[t] = 1 -> O (o2[t-1] = 1))",
			"G H (o1[t-2] = 0)",
			"(G o1[0] = 1) && (G o2[t] = o2[t-1])",
			"!(G o1[t-1] = 0)",
			"(F o1[t-1] = 1) || (F o2[t-2] = 1)" })
		{
			CAPTURE(src);
			CHECK( rewrite_round_trips(src) );
		}
	}

	TEST_CASE("valid reads the clauses of the negation") {
		// the G on the left joins the always part (start 1), the one on
		// the right starts at its own lookback, 0
		CHECK( rewritten_valid(
			"((G(o1[t] = 0)) && (G(o2[t-1] = 1))) -> (G(o1[t] = 0))")
			== "always ([t > 0] -> o1[t] = 0) && always ([t > 0] -> "
			"o2[t-1] = 1) -> always o1[t] = 0." );
		// as sat reads it, `->` is a disjunction: each alternative starts
		// at its own lookback, guarded
		CHECK( rewritten(
			"((G(o1[t] = 0)) && (G(o2[t-1] = 1))) -> (G(o1[t] = 0))")
			== "always o1[t] = 0 && always ([t > 0] -> o2[t-1] = 1) -> "
			"always o1[t] = 0." );
	}

	TEST_CASE("past operands are asked from their own lookback") {
		// H: at every step, so the guard is `->`
		CHECK( rewritten("G (o1[t] = 1 -> H (o2[t-1] = 1))").find(
			"!(T S ([t > 0] && !o2[t-1] = 1))") != std::string::npos );
		// O: at some step, so the guard is `&&`
		CHECK( rewritten("G (o1[t] = 1 -> O (o2[t-1] = 1))").find(
			"T S ([t > 0] && o2[t-1] = 1)") != std::string::npos );
	}

	TEST_CASE("each alternative of a disjunction starts on its own") {
		CHECK( rewritten("(G [t > 0]) || (G ([t = 0] && o2[t-1] = 0))")
			== "always [t > 0] || always ([t > 0] -> [t = 0] && "
			"o2[t-1] = 0)." );
	}

	TEST_CASE("shapes that are refused") {
		for (const char* src : {
			"p(x) := o1[t-1] = x. G p(0)",
			"p(x) := (o1[t-1] = x && o1[t-1] != x). G O p(0)",
			"p(x:sbf) := H (x = 0). G ([t > 0] -> p(o1[t-1]:sbf))",
			"G q(o1[t-1])",
			"(G [t > 0]) <-> (G ([t = 0] && o2[t-1] = 0))",
			"(G [t > 0]) ^^ (G o2[t-1] = 0)",
			"((G o1[t] = 0) && (G o2[t-1] = 1)) || (F o3[t] = 1)",
			"G O (G o1[t-1] = 0)" })
		{
			CAPTURE(src);
			CHECK( rewritten(src) == "ERROR" );
		}
	}

	// A statement with A or E in it is never shifted, so a start written
	// into it is a guard, and the guard put the path operator under `->`,
	// where the engine has no sound reduction of A: sat refused each
	// rewrite below, and gave the first formula F. With nothing to start
	// later the statement is kept.
	TEST_CASE("a path operator in a statement that starts later is refused") {
		for (const char* src : { "(A o1[t-1] = 0) && "
			"F ([t = 0] && o1[t] = 1)",
			"(A o1[t] = 0) && (G o2[t-1] = 0)",
			"G (o2[t] = 0 && A (o1[t-1] = 0))",
			"!(E (o1[t-1] = 0)) && (G o2[t] = 0)",
			"(E (o1[t-1] = 0)) && (G o2[t] = 0)" })
		{
			CAPTURE(src);
			auto r = rewrite_explicit_time<node_t>(written(src));
			REQUIRE( !r.has_value() );
			std::stringstream os;
			r.report().print(os);
			CHECK( os.str().find("not rewritten: a path operator A or E in "
				"a statement that starts after step 0") != std::string::npos );
		}
		CHECK( rewritten("(A o1[t] = 0) && (G o2[t] = 0)") != "ERROR" );
	}

	// Under the guard of an always or a sometimes statement the engine
	// still reduces an E read positively and an A read negatively (`E !`),
	// and an A or E inside a semantic negation, which it decides with the
	// formula of the negation before it reads the guard: sat of each kept
	// formula below and of its rewrite agree. An E read negatively there
	// is `A !` under `->`, which has no reduction.
	TEST_CASE("a path operator the guard keeps reduced is kept") {
		for (const char* src : {
			"G (o2[t-1] = 0 && -(A (F i1[t] = 1)))",
			"(G o3[t-1] = 0) && G (o2[t] = 0 && -(A (F i1[t] = 1)))",
			"(G o3[t-1] = 0) && G (o2[t] = 0 && E (F o1[t] = 1))",
			"(G o3[t-1] = 0) && G (o2[t] = 0 && !(A (F o1[t] = 1)))" })
		{
			CAPTURE(src);
			const std::string out = rewritten(src);
			CHECK( out != "ERROR" );
			CHECK( out.find("[t > 0] ->") != std::string::npos );
		}
		CHECK( rewritten("(G o3[t-1] = 0) && G (o2[t] = 0 && "
			"!(E (F o1[t] = 1)))") == "ERROR" );
		CHECK( rewritten("(G o3[t-1] = 0) && G (o2[t] = 0 && "
			"(A (F o1[t] = 1) <-> o4[t] = 0))") == "ERROR" );
	}

	// Beside U, R, W or a past operator the engine does not start a
	// negated sometimes with the always part (review c14-04): `sat` of the
	// first formula is F today, and a rewrite that guards `G o3` from step 2
	// makes it T. Without such an operator the negated sometimes is an
	// always statement and the rewrite stays.
	TEST_CASE("a negated sometimes beside an until is refused") {
		for (const char* src : {
			"!(F ((o1[t-2] = 0) U (o2[t] = 1))) && (G o3[t] = 0) && "
				"(F ([t = 0] && o3[t] = 1))",
			"!(F o1[t-2] = 0) && ((o2[t] = 1) U (o2[t] = 0))",
			"!(F o1[t-2] = 0) && G ((o2[t] = 1) R (o2[t] = 0))",
			"!(F o1[t-2] = 0) && G H o2[t] = 1",
			"(F ((o1[t-2] = 0) U (o2[t] = 1))) -> F o1[t] = 1",
			// nested in a statement (second review): F today, T after a
			// rewrite that guards the G statements
			"(G !F ((o1[t-1] = 0) U (o2[t] = 1))) && (G o3[t] = 0) && "
				"(F ([t = 0] && o3[t] = 1))" })
		{
			CAPTURE(src);
			auto r = rewrite_explicit_time<node_t>(written(src));
			REQUIRE( !r.has_value() );
			std::stringstream os;
			r.report().print(os);
			CHECK( os.str().find("a negated sometimes beside an until")
				!= std::string::npos );
		}
		CHECK( rewritten("!(F o1[t-2] = 0) && (G o3[t] = 0) && "
			"(F ([t = 0] && o3[t] = 1))") == "!F ([t > 1] && o1[t-2] = 0) "
			"&& always ([t > 1] -> o3[t] = 0) && F ([t = 0] && o3[t] = 1)." );
		CHECK( rewritten("!(F ((o2[t] = 1) U (o2[t] = 0))) && (G o3[t] = 0)")
			!= "ERROR" );
	}

	// The formula of a semantic negation is a specification of its own: a
	// negated sometimes in it is not one beside the until around it, so the
	// refusal does not name it. The same formula without the negation is
	// refused.
	TEST_CASE("a negated sometimes in a semantic negation is not refused "
		"as one beside an until") {
		auto text = [](const char* src) {
			auto r = rewrite_explicit_time<node_t>(written(src));
			if (r.has_value()) return std::string();
			std::stringstream os;
			r.report().print(os);
			return os.str();
		};
		const std::string key = "a negated sometimes beside an until";
		CHECK( text("(-(G !F (o1[t] = 0))) && (G o3[t-1] = 0) && "
			"(o2[t] = 0 U o2[t] = 1)").find(key) == std::string::npos );
		CHECK( text("(G !F (o1[t] = 0)) && (G o3[t-1] = 0) && "
			"(o2[t] = 0 U o2[t] = 1)").find(key) != std::string::npos );
	}

	// Today one clause takes an alternative of each disjunction and the
	// top-level statements, and its always statements start together. Each
	// of these formulas is T today and F after a rewrite that starts an
	// alternative at its own lookback.
	TEST_CASE("always statements sharing a clause across a disjunction") {
		for (const char* src : {
			"((G o3[t] = 0) || (G o2[t] = 0)) && (G o1[t-2] = 0) && "
				"(F ([t = 0] && o3[t] = 1)) && (F ([t = 0] && o2[t] = 1))",
			"((G o3[t] = 0) || (G o2[t] = 0)) && ((G o1[t-2] = 0) || "
				"(G o4[t-2] = 0)) && (F ([t = 0] && o3[t] = 1)) && "
				"(F ([t = 0] && o2[t] = 1))",
			"((G o1[t-2] = 1) || (G o2[t] = 1)) && (G o3[t] = 0)",
			// a forward read beside the alternatives moves today's start
			// (second review): T today, F for the formula kept as it is
			"((G o3[t] = 0) || (G o2[t] = 0)) && (G o1[t+2] = 0) && "
				"F ([t = 0] && o3[t] = 1 && o2[t] = 1)",
			// a forward read beside a time constraint in a disjunction
			// (fourth review): F today, T for the formula kept as it is
			"(G [t >= 0]) || (G ([t < 5] && o1[t+1] = 0))" })
		{
			CAPTURE(src);
			auto r = rewrite_explicit_time<node_t>(written(src));
			REQUIRE( !r.has_value() );
			std::stringstream os;
			r.report().print(os);
			CHECK( (os.str().find("share a clause across a disjunction")
				!= std::string::npos || os.str().find("a forward read "
				"beside an always statement") != std::string::npos) );
		}
		// a forward read where no two always statements can share a clause
		// keeps its meaning (third review): not refused
		CHECK( rewritten("(G o1[t+1] = 0) || (G o2[t] = 0)")
			== "always o1[t+1] = 0 || always o2[t] = 0." );
		// alternatives that start where the always part starts: guarded
		// together, nothing shifted
		CHECK( rewritten("((G o1[t-2] = 1) || (G o2[t-2] = 1)) && "
			"(G o3[t-2] = 0)") == "(always ([t > 1] -> o1[t-2] = 1) || "
			"always ([t > 1] -> o2[t-2] = 1)) && always ([t > 1] -> "
			"o3[t-2] = 0)." );
	}

	// a call of a definition is refused (ninth review: expanding it changed
	// verdicts), whether the definition is in the specification or not; a
	// definition no formula calls is kept with the specification
	TEST_CASE("definition calls are refused") {
		for (const char* src : { "g(y) := y = 0. G g(o1[t-1])",
			"G g(o1[t-1])", "h(x) := [t = 0]. F h(o2[t-1])",
			"h(x) := F || T. !h(0)",
			"h[0](x) := x = 0. h[n](x) := h[n-1](x). G h[2](o1[t])" })
		{
			CAPTURE(src);
			auto r = rewrite_explicit_time<node_t>(written(src));
			REQUIRE( !r.has_value() );
			std::stringstream os;
			r.report().print(os);
			CHECK( os.str().find("explicit does not rewrite a formula with "
				"definition calls") != std::string::npos );
		}
		CHECK( rewritten("g(x, z) := x = z. T") == "g(x, z) := (x = z). T." );
	}

	// A definition that no call reaches reads nothing and changes no
	// verdict: it is kept as written, whatever it reads or holds (it was
	// refused as a definition that reads back or holds a past operator,
	// and its reads were reported as uncovered)
	TEST_CASE("a definition that no call reaches is kept as written") {
		CHECK( rewritten("g(x) := o1[t-1] = x. G o2[t-1] = 0")
			== "g(x) := (o1[t-1] = x). always o2[t] = 0." );
		for (const char* src : {
			"p(x) := (o1[t-1] = x && o1[t-1] != x). T",
			"p(x) := O (o1[t] = x). T",
			"p(x) := O (F o1[t] = x). T",
			"p(x) := -(G o1[t-1] = x). G o2[t] = 0",
			"p(x) := o1[t-1] = x. q(x) := p(x). G o2[t-1] = 0" })
		{
			CAPTURE(src);
			std::string r = rewritten(src);
			CHECK( r != "ERROR" );
			// kept as written: its read is not moved
			CHECK( r.find("o1[t") != std::string::npos );
		}
		// a call still refuses, however deep the read is
		CHECK( rewritten("p(x) := o1[t-1] = x. q(x) := p(x). G q(0)")
			== "ERROR" );
		// the warning still reads the body: a definition may be called
		// later
		CHECK( uncovered("p(x) := o1[t-1] = x. T").size() == 1 );
	}

	// The text of a constant written with the type of another algebra is
	// no specification: it reads no stream (below), and call-like text in
	// it is no call. It was read as a formula of tau, and `h(0)` refused
	// the rewrite as a definition call.
	TEST_CASE("call-like text in a constant of another algebra is no call") {
		for (const char* src : { "G o2[t] = { h(0) }:sbf && o3[t-1] = 0",
			"(G o3[t-1] = 0) && (G o2[t] = { h(0) }:sbf)" })
		{
			CAPTURE(src);
			tref w = written(src);
			REQUIRE( w != nullptr );
			CHECK( refusal(w) == "" );
		}
		// as a constant of tau it is a call
		tref w = written("(G o3[t-1] = 0) && (G o2[t] = { h(0) }:tau)");
		REQUIRE( w != nullptr );
		CHECK( refusal(w).find("explicit does not rewrite a formula with "
			"definition calls") != std::string::npos );
	}

	// The formula in a `{ }` constant is not rewritten, so a constant that
	// reads back is refused, a covered read too (today it moves the start
	// of the rest of the specification). Whether it reads back is read on
	// the specification it holds, as a tree: a read `x[t-k]`, k > 0, in its
	// main formula, in a definition that formula calls or in a constant
	// inside them. A test on its text refused the index of a recurrence,
	// `f[n-1]`, and missed a read split by a comment.
	TEST_CASE("a { } constant that reads back is refused") {
		for (const char* src : {
			"{ o1[t-1] = 0 }:tau != 0",
			"{ G ([t > 0] -> o1[t-1] = 0) }:tau != 0",
			"{ { o1[t-1] = 0 }:tau != 0. }:tau != 0",
			"{ o1[t # a comment\n - 1] = 0 }:tau != 0",
			"{ f[0](x) := x = 0. f[n](x) := f[n-1](x). o1[t-2] = 0 }:tau != 0",
			"G o2[t] = { o1[t-1] = 0 }" })
		{
			CAPTURE(src);
			tref w = written(src);
			REQUIRE( w != nullptr );
			CHECK( refusal(w).find("not rewritten: a { } constant that "
				"reads back") != std::string::npos );
		}
	}

	TEST_CASE("a { } constant that reads no stream back is kept") {
		CHECK( rewritten("{ f[0](x) := x = 0. f[n](x) := f[n-1](x). T }:tau"
			" != 0") == "{ f[0](x) := x = 0. f[n](x) := f[n-1](x). T }:tau"
			" != 0." );
		for (const char* src : {
			"{ o1[t-0] = 0 }:tau != 0",
			"{ o1[t+1] = o1[3] && o1[-1] = 0 }:tau != 0",
			// a definition that the formula never calls
			"{ p(x) := o1[t-1] = x. T }:tau != 0",
			"{ o1[t] = 0 # not o1[t-1]\n }:tau != 0",
			"{ i1 : tau := in file(\"a[b-1]\"). T }:tau != 0",
			// the text of a constant of another algebra
			"G o2[t] = { o1[t-1] = 0 }:sbf" })
		{
			CAPTURE(src);
			tref w = written(src);
			REQUIRE( w != nullptr );
			CHECK( refusal(w) == "" );
		}
	}

	// A constant that holds its value, as in a history entry, is read from
	// the specification of the value: its main formula and the definitions
	// it calls.
	TEST_CASE("a { } constant is read from the value it holds") {
		tref called = inferred("{ q(x) := o9[t-1] = x. G q(0) }:tau != 0");
		tref recurrence = inferred("{ f[0](x) := x = 0. "
			"f[n](x) := f[n-1](x). G o9[t] = 0 }:tau != 0");
		tref unused = inferred(
			"{ q(x) := o9[t-1] = x. G o9[t] = 0 }:tau != 0");
		REQUIRE( called != nullptr );
		REQUIRE( recurrence != nullptr );
		REQUIRE( unused != nullptr );
		// each still holds its constant
		CHECK( tau::get(called).find_top(is<node_t, tau::ba_constant>)
			!= nullptr );
		CHECK( tau::get(recurrence).find_top(is<node_t, tau::ba_constant>)
			!= nullptr );
		CHECK( tau::get(unused).find_top(is<node_t, tau::ba_constant>)
			!= nullptr );
		// its call is refused, as the call of the constant written is
		CHECK( refusal(called).find("explicit does not rewrite a formula "
			"with definition calls") != std::string::npos );
		CHECK( refusal(recurrence) == "" );
		CHECK( refusal(unused) == "" );
	}

	TEST_CASE("finite traces: guarded, never shifted") {
		const std::string saved = ltl_semantics_param;
		struct restore { std::string s; ~restore() {
			ltl_semantics_param = s; } } r{ saved };
		ltl_semantics_param = "finite";
		CHECK( rewritten("G i1[t-1] = 0")
			== "always ([t > 0] -> i1[t-1] = 0)." );
		CHECK( rewritten("F o1[t-1] = 1") == "F ([t > 0] && o1[t-1] = 1)." );
		CHECK( rewritten("(o1[t] = 0) U (o1[t-1] = 1)") == "ERROR" );

		// typed: the sat calls fix the type of o1 for the later cases
		const std::string source = "G (o1[0]:sbf = 0 && o1[t]:sbf = "
			"o1[t-1]:sbf) && F ([t = 0] && o1[t]:sbf != 0)";
		const auto out = rewritten(source);
		CAPTURE(out);
		CHECK( out == "always o1[0]:sbf = 0 && always ([t > 0] -> "
			"o1[t]:sbf = o1[t-1]:sbf) && F ([t = 0] && o1[t]:sbf != 0)." );
		CHECK( rewritten(out) == out );
		if (ltlsynt_available()) {
			auto before = api<node_t>::sat(source);
			auto after = api<node_t>::sat(out);
			REQUIRE( before.has_value() );
			REQUIRE( after.has_value() );
			CHECK_FALSE( before.value() );
			CHECK_FALSE( after.value() );
		}
		// The same initializer in an alternative of a disjunction and in
		// a sometimes read negatively: there it keeps no always of its
		// own, and the guard would drop it on a one-step trace (both
		// rewrites answered T, the formulas F).
		for (const char* src : { "((G (o1[0] = 0 && o1[t] = o1[t-1])) || "
			"(G o2[t] = 1)) && F ([t = 0] && o1[t] != 0 && o2[t] != 1)",
			"!(F (o1[0] != 0 || o1[t] != o1[t-1])) && "
			"F ([t = 0] && o1[t] != 0)" })
		{
			CAPTURE(src);
			auto r = rewrite_explicit_time<node_t>(written(src));
			REQUIRE( !r.has_value() );
			std::stringstream os;
			r.report().print(os);
			CHECK( os.str().find("not rewritten: a fixed initializer in an "
				"always statement that is not a top-level always under "
				"finite semantics") != std::string::npos );
		}
	}

	// Today `-φ` is decided apart, φ started at its own deepest read: the
	// reads in φ do not start the always part around it. sat of the first
	// formula is F (o2[0] = 0 and o2[0] = 1); guarding the always part from
	// step 1, as their lookback asked, made it T. φ is rewritten as a
	// specification of its own, with guards only; without a read back, φ
	// is kept as it is. The statement around it is guarded, not shifted.
	TEST_CASE("a semantic negation is a specification of its own") {
		CHECK( rewritten("(G (o2[t] = 0 && -(G i1[t-1] = 0))) && "
			"F ([t = 0] && o2[t] = 1)") == "always (o2[t] = 0 && "
			"-(always ([t > 0] -> i1[t-1] = 0))) && "
			"F ([t = 0] && o2[t] = 1)." );
		// today φ starts at step 1, where its always part (o2[t] = 0)
		// leaves o2[0] free: φ is realizable and `-φ` is F
		CHECK( rewritten("G (o3[t] = 0 && -((G (o2[t] = 0 && "
			"o1[t-1] = 0)) && F ([t = 0] && o2[t] = 1)))") == "always "
			"(o3[t] = 0 && -(always ([t > 0] -> o2[t] = 0 && o1[t-1] = 0) "
			"&& F ([t = 0] && o2[t] = 1)))." );
		// nested: each formula on its own
		CHECK( rewritten("G (o3[t] = 0 && -(G (o2[t] = 0 && "
			"-(G i1[t-2] = 0))))") == "always (o3[t] = 0 && -(always "
			"(o2[t] = 0 && -(always ([t > 1] -> i1[t-2] = 0)))))." );
		// a formula that reads no stream back is kept as it is, whatever
		// its shape (a path operator at its top would be refused)
		CHECK( rewritten("G (o3[t] = 0 && -(A (F i1[t] = 1)) && "
			"-(G i1[t-1] = 0))") != "ERROR" );
		// a second rewrite keeps the first
		for (const char* src : {
			"(G (o2[t] = 0 && -(G i1[t-1] = 0))) && F ([t = 0] && o2[t] = 1)",
			"G (o3[t] = 0 && -(G (o2[t] = 0 && -(G i1[t-2] = 0))))" })
		{
			const std::string once = rewritten(src);
			CAPTURE(once);
			REQUIRE( once != "ERROR" );
			CHECK( rewritten(once) == once );
		}
		// a refusal inside φ refuses the whole
		auto r = rewrite_explicit_time<node_t>(written("G (o3[t] = 0 && "
			"-((o1[t-1] = 0) <-> (G o2[t] = 0)))"));
		REQUIRE( !r.has_value() );
		std::stringstream os;
		r.report().print(os);
		CHECK( os.str().find("in the formula of a semantic negation")
			!= std::string::npos );
		// a definition is not rewritten: a read back in the formula of a
		// semantic negation in a definition that a call reaches refuses
		// (the call refuses first); one that no call reaches is kept
		CHECK( rewritten("p(x) := -(G o1[t-1] = x). G p(0)") == "ERROR" );
		CHECK( rewritten("p(x) := -(G o1[t-1] = x). G o2[t] = 0")
			!= "ERROR" );
		CHECK( rewritten("(G (o2[t] = 0 && -(G i1[t] = 0))) && "
			"F ([t = 0] && o2[t] = 1)") == "always (o2[t] = 0 && "
			"-(always i1[t] = 0)) && F ([t = 0] && o2[t] = 1)." );
		CHECK( rewritten("(G o2[t-1] = 0) && -(i1[t] = 0)") == "always "
			"([t > 0] -> o2[t-1] = 0) && always ([t > 0] -> -(i1[t] = 0))." );
	}

	TEST_CASE("the operand of H is guarded as well as the witness of O") {
		std::string r = rewritten("H (O (o1[t-1] = 1))");
		CAPTURE(r);
		CHECK( r.find("T S ([t > 0] && o1[t-1] = 1)") != std::string::npos );
		CHECK( r.find("[t > 0] && !(T S") != std::string::npos );
	}

	// infinite traces reach every step: the guarded initializer is asked
	TEST_CASE("an initializer in an alternative is guarded on infinite "
		"traces") {
		CHECK( rewritten("((G (o1[0] = 0 && o1[t] = o1[t-1])) || "
			"(G o2[t] = 1)) && F ([t = 0] && o1[t] != 0 && o2[t] != 1)")
			== "(always ([t > 0] -> o1[0] = 0 && o1[t] = o1[t-1]) || "
			"always o2[t] = 1) && F ([t = 0] && o1[t] != 0 && "
			"o2[t] != 1)." );
		CHECK( rewritten("!(F (o1[0] != 0 || o1[t] != o1[t-1])) && "
			"F ([t = 0] && o1[t] != 0)") == "!F ([t > 0] && (o1[0] != 0 || "
			"o1[t] != o1[t-1])) && F ([t = 0] && o1[t] != 0)." );
	}

	TEST_CASE("a fixed initializer keeps a G of its own") {
		std::string r = rewritten("(G (o2[0] = 0 && o2[t] = o2[t-1])) "
			"&& (G ([t != 3] -> o1[t] = 0))");
		CAPTURE(r);
		CHECK( r.find("always o2[0] = 0 && always ([t > 0] -> o2[t] = "
			"o2[t-1])") != std::string::npos );
	}

	// A fixed initializer that compares with a { } constant is one as
	// well: the engine asks `o2[0] = { 1 }:sbf` during the warm-up, as it
	// asks `o2[0] = 0`. It was guarded with the rest, and on a finite trace
	// that ends before the guard opens the guard dropped it: the rewrite of
	// the formula below was T under finite semantics, the formula F.
	TEST_CASE("a fixed initializer with a { } constant keeps a G of its own") {
		const std::string src = "(G (o2[0]:sbf = { 1 }:sbf && o1[t]:sbf = "
			"o1[t-1]:sbf)) && F ([t = 0] && o2[t]:sbf = 0)";
		const std::string want = "always o2[0]:sbf = { 1 }:sbf && always "
			"([t > 0] -> o1[t]:sbf = o1[t-1]:sbf) && F ([t = 0] && "
			"o2[t]:sbf = 0).";
		CHECK( rewritten(src) == want );
		const std::string saved = ltl_semantics_param;
		struct restore { std::string s; ~restore() {
			ltl_semantics_param = s; } } r{ saved };
		ltl_semantics_param = "finite";
		const auto out = rewritten(src);
		CAPTURE(out);
		CHECK( out == want );
		// in an alternative it keeps no G of its own: refused
		CHECK( rewritten("((G (o1[0] = { 1 }:sbf && o1[t] = o1[t-1])) || "
			"(G o2[t] = 1)) && F ([t = 0] && o1[t] = 0 && o2[t] != 1)")
			== "ERROR" );
		if (ltlsynt_available()) {
			auto before = api<node_t>::sat(src);
			auto after = api<node_t>::sat(out.substr(0, out.size() - 1));
			REQUIRE( before.has_value() );
			REQUIRE( after.has_value() );
			CHECK_FALSE( before.value() );
			CHECK_FALSE( after.value() );
		}
	}

	// A conjunct that holds a { } constant and no stream says the same at
	// every step as well: it keeps a G of its own. On the tip it stayed
	// under the guard, and under finite semantics the rewrite was T, the
	// formula F.
	TEST_CASE("a conjunct with only a { } constant keeps a G of its own") {
		const std::string src = "G ({ o1[t] = 0 }:tau = 0 && "
			"o3[t] = o3[t-1])";
		// on infinite traces the always part is shifted
		CHECK( rewritten(src).find("o3[t+1] = o3[t]") != std::string::npos );
		const std::string saved = ltl_semantics_param;
		struct restore { std::string s; ~restore() {
			ltl_semantics_param = s; } } r{ saved };
		ltl_semantics_param = "finite";
		const auto out = rewritten(src);
		CAPTURE(out);
		CHECK( out.rfind("always {", 0) == 0 );
		CHECK( out.find("}:tau = 0 && always ([t > 0] -> "
			"o3[t] = o3[t-1]).") != std::string::npos );
		if (ltlsynt_available()) {
			auto before = api<node_t>::sat(src);
			auto after = api<node_t>::sat(out.substr(0, out.size() - 1));
			REQUIRE( before.has_value() );
			REQUIRE( after.has_value() );
			CHECK_FALSE( before.value() );
			CHECK_FALSE( after.value() );
		}
	}

	TEST_CASE("a constant named <:untyped> is printed as it is") {
		CHECK( rewritten("G o1[t-1]:sbf = <:untyped>:sbf").find(
			"<:untyped>") != std::string::npos );
	}

	TEST_CASE("the rewrite is idempotent") {
		for (const char* src : { "G o1[t-1] = 0",
			"(G ([t != 5] -> o1[t] = 1)) && (G o2[t] = o2[t-1])",
			"F ([t != 4] && o1[t-2] = 1)",
			// review c14-05: the split fixed initializer, and a negated
			// until (its rewrite was a negated sometimes, which the second
			// pass took into the always part)
			"G (o2[0] = 0 && o2[t] = o2[t-1])",
			"(G (o2[0] = 0 && o2[t] = o2[t-1])) && (G ([t != 3] -> o1[t] = 0))",
			"!((o1[t-2] = 0) U (o2[t] = 1)) && (G o3[t] = 0) && "
				"(F ([t = 0] && o3[t] = 1))",
			"!((o1[t-1] = 0) R (o2[t] = 1))",
			// third review: shifted to F (o1[t] = o1[t+1]), the second
			// rewrite refused its own output (a forward read beside the
			// alternatives); now guarded
			"F (o1[t-1] = o1[t]) && ((G o3[t] = 0) || (G o2[t] = 0))" })
		{
			CAPTURE(src);
			std::string once = rewritten(src);
			REQUIRE( once != "ERROR" );
			CHECK( rewritten(once) == once );
		}
		// the guarded form, pinned (fourth review: the check above alone
		// also held for a rewrite that dropped the statement)
		CHECK( rewritten("F (o1[t-1] = o1[t]) && ((G o3[t] = 0) || "
			"(G o2[t] = 0))") == "F ([t > 0] && o1[t-1] = o1[t]) && "
			"(always o3[t] = 0 || always o2[t] = 0)." );
	}
}

// The analysis built no node, so no limit poll reached it: with thousands
// of top-level conjuncts it ran past a time limit
TEST_SUITE("early_time_uncovered_reads_limits") {
	TEST_CASE("a time limit already passed stops the walk over many conjuncts") {
		tref w = many_conjuncts_written(5000);
		REQUIRE( w != nullptr );
		CHECK( past_the_time_limit([&] {
			early_time_uncovered_reads<node_t>(w); }) == limit_kind::time );
	}
	TEST_CASE("control: a few conjuncts poll too seldom to reach the limit") {
		tref w = written(many_conjuncts(3));
		REQUIRE( w != nullptr );
		CHECK( past_the_time_limit([&] {
			CHECK( early_time_uncovered_reads<node_t>(w).empty() ); })
			== limit_kind::none );
	}
	TEST_CASE("control: the reads are the same with a guard among many") {
		auto r = uncovered("always o1[t-1] = 0 && always o2[t] = 0 && "
			"always o3[t] = 0");
		REQUIRE( r.size() == 1 );
		CHECK( r[0].lookback == 1 );
	}
}

// review c15-api-20: the warning was added by the string overload of
// get_interpreter only; a caller holding a tau_spec got none
TEST_SUITE("early_time_api") {
	TEST_CASE("get_interpreter from a tau_spec warns") {
#ifdef _WIN32
		REQUIRE( _putenv_s("TAU_EARLY_TIME_WARNINGS_TEMPORARY", "1") == 0 );
#else
		REQUIRE( setenv("TAU_EARLY_TIME_WARNINGS_TEMPORARY", "1", 1) == 0 );
#endif
		// read once: nothing in this suite asks it before
		REQUIRE( early_time_warnings_on() );
		// always sometimes: every statement starts at step 0, and
		// `always o1[t-1]:sbf = 0` is refused there before any warning;
		// always sometimes is accepted with any read in it, and still
		// reads o1[t-1] at step 0
		tau_spec<node_t> spec;
		REQUIRE( spec.parse("always sometimes o1[t-1]:sbf = 0.") );
		auto r = api<node_t>::get_interpreter(spec);
		REQUIRE( r.has_value() );
		std::stringstream os;
		r.report().print(os);
		CHECK( os.str().find("o1[t-1] is read at step 0")
			!= std::string::npos );
	}
}
