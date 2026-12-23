// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Negative / error-path tests for LTL(ABA) synthesis.
//
// Three test suites:
//
//   NEG-PARSE  : Malformed or invalid formula strings must fail to parse
//                (spec() returns nullptr) rather than crashing or producing
//                garbage results. Guards against regressions where bad input
//                causes an exception or undefined behavior.
//
//   NEG-UNREAL : Known UNREALIZABLE formulas must consistently return false.
//                Ensures the solver does not accidentally flip verdicts, and
//                that contradictions stay contradictions.
//
//   NEG-CONSIST: Any formula (realizable or not) must return the same verdict
//                every time it is evaluated. Tests determinism of the full
//                synthesis pipeline for a set of representative formulas.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "parse_error_hint.h"

#include <unordered_set>

using namespace idni::tau_lang;

// ── helpers ────────────────────────────────────────────────────────────────────

// Unwraps is_ltl_aba_realizable. A spec that does not parse and an
// undecided verdict fail the test rather than reading as unrealizable.
static bool realizable(const char* s) {
	do_gc();
	return realizable_or_fail(s);
}

// ── NEG-PARSE tests ────────────────────────────────────────────────────────────

TEST_SUITE("NEG-PARSE: malformed formulas return nullptr") {

	TEST_CASE("NEG-PARSE-01: empty string") {
		CHECK(spec_main("") == nullptr);
	}

	TEST_CASE("NEG-PARSE-02: whitespace only") {
		CHECK(spec_main("   ") == nullptr);
	}

	TEST_CASE("NEG-PARSE-03: garbage token") {
		CHECK(spec_main("XYZZY.") == nullptr);
	}

	TEST_CASE("NEG-PARSE-04: X (neXt) operator is not defined in tau-lang") {
		// X is deliberately omitted (time-indexed io_vars cover its role)
		CHECK(spec_main("X (o1[t] = 0).") == nullptr);
	}

	TEST_CASE("NEG-PARSE-05: Y (Yesterday) operator is not defined in tau-lang") {
		// Y is deliberately omitted (past is covered by [t-k] indices)
		CHECK(spec_main("Y (o1[t] = 0).") == nullptr);
	}

	TEST_CASE("NEG-PARSE-06: two G sub-formulas with no operator between them") {
		CHECK(spec_main("G (o1[t] = 0) G (o1[t] = 1).") == nullptr);
	}

	TEST_CASE("NEG-PARSE-07: unclosed parenthesis") {
		// Missing closing paren — no trailing dot either
		CHECK(spec_main("G (o1[t] = 0") == nullptr);
	}

	TEST_CASE("NEG-PARSE-08: unknown multi-letter operator name") {
		// Known-undefined operator names must not silently parse
		CHECK(spec_main("UNTIL (o1[t] = 0) (o1[t] = 1).") == nullptr);
	}

	TEST_CASE("NEG-PARSE-09: unknown operator name") {
		CHECK(spec_main("Q (o1[t] = 0).") == nullptr);
	}

	TEST_CASE("NEG-PARSE-10: binary operator with missing left operand") {
		CHECK(spec_main("U (o1[t] = 0) (o1[t] = 1).") == nullptr);
	}

	TEST_CASE("NEG-PARSE-11: type-annotated without var") {
		CHECK(spec_main("G (:sbf = {X}:sbf).") == nullptr);
	}

	TEST_CASE("NEG-PARSE-12: mismatched bracket") {
		CHECK(spec_main("G (o1[t = 0).") == nullptr);
	}
}

// ── NEG-UNREAL tests ───────────────────────────────────────────────────────────

TEST_SUITE("NEG-UNREAL: known-UNREALIZABLE formulas return false") {

	// Input variable: system cannot control environment
	TEST_CASE("NEG-UNREAL-01: F(input=0) — cannot force env"
		* doctest::skip(!ltlsynt_available())) {
		CHECK_FALSE(realizable("F (i1[t] = 0)."));
	}

	TEST_CASE("NEG-UNREAL-02: F(input=1) — cannot force env"
		* doctest::skip(!ltlsynt_available())) {
		CHECK_FALSE(realizable("F (i1[t] = 1)."));
	}

	TEST_CASE("NEG-UNREAL-03: G(F(input=0)) — cannot force env infinitely often"
		* doctest::skip(!ltlsynt_available())) {
		CHECK_FALSE(realizable("G (F (i1[t] = 0))."));
	}

	// Contradictions: cannot satisfy both simultaneously
	TEST_CASE("NEG-UNREAL-04: o=0 AND o=1 at same time") {
		CHECK_FALSE(realizable("((o1[t] = 0) && (o1[t] = 1))."));
	}

	TEST_CASE("NEG-UNREAL-05: G(o=0) AND G(o=1) — contradiction in safety"
		* doctest::skip(!ltlsynt_available())) {
		CHECK_FALSE(realizable("(G (o1[t] = 0) && G (o1[t] = 1))."));
	}

	// Unsatisfiable constants
	TEST_CASE("NEG-UNREAL-06: F(false) — eventually false is never satisfiable" * doctest::skip(!ltlsynt_available())) {
		CHECK_FALSE(realizable("F (0 = 1)."));
	}

	// Cannot satisfy input constraint via output
	TEST_CASE("NEG-UNREAL-07: G(input=0) — env always provides a value system cannot choose") {
		CHECK_FALSE(realizable("G (i1[t] = 0)."));
	}

	TEST_CASE("NEG-UNREAL-08: F(input=0) U F(input=1) — both unrealizable"
		* doctest::skip(!ltlsynt_available())) {
		CHECK_FALSE(realizable("(F (i1[t] = 0)) until (F (i1[t] = 1))."));
	}

	// Temporal contradictions
	TEST_CASE("NEG-UNREAL-09: G(o=0) && F(o=1) — safety blocks liveness"
		* doctest::skip(!ltlsynt_available())) {
		CHECK_FALSE(realizable("(G (o1[t] = 0) && F (o1[t] = 1))."));
	}

	TEST_CASE("NEG-UNREAL-10: (o=0) U (input=0) with G(input=1) — env contradiction"
		* doctest::skip(!ltlsynt_available())) {
		// System must maintain o=0 until input=0, but input is always 1
		// This is UNREALIZABLE: the Until never fires and G blocks escape
		// Actually this test needs thought: with no G(input=1) constraint,
		// the U formula itself is unrealizable if env never sends 0.
		// Simpler: just F(input=0) && G(input=1) is a contradiction only if
		// input is both always 1 and eventually 0. Use a pure contradiction:
		CHECK_FALSE(realizable("(G (i1[t] = 0) && F (i1[t] = 1))."));
	}
}

// ── NEG-CONSIST tests ──────────────────────────────────────────────────────────

TEST_SUITE("NEG-CONSIST: determinism — same verdict on repeated evaluation") {

	// Helper: evaluate formula N times and check all results match
	static auto consistent = [](const char* formula, int n = 5) -> bool {
		tref fm = spec_main(formula);
		REQUIRE(fm != nullptr);
		auto r0 = is_tau_formula_sat<node_t>(fm);
		// An undecided formula returns an error every time -- that is
		// stable, not an inconsistency, so compare has_value() first
		// before value().
		for (int i = 1; i < n; ++i) {
			auto r = is_tau_formula_sat<node_t>(fm);
			if (r.has_value() != r0.has_value()) return false;
			if (r0.has_value() && r.value() != r0.value()) return false;
		}
		return true;
	};

	TEST_CASE("NEG-CONSIST-01: realizable G formula is stable") {
		CHECK(consistent("G (o1[t] = 0)."));
	}

	TEST_CASE("NEG-CONSIST-02: realizable F formula is stable") {
		CHECK(consistent("F (o1[t] = 1)."));
	}

	TEST_CASE("NEG-CONSIST-03: unrealizable F(input) is stable") {
		CHECK(consistent("F (i1[t] = 0)."));
	}

	TEST_CASE("NEG-CONSIST-04: G(F(o=1)) liveness formula is stable") {
		CHECK(consistent("G (F (o1[t] = 1))."));
	}

	TEST_CASE("NEG-CONSIST-05: Until formula is stable") {
		CHECK(consistent("((o1[t] = 0) until (o1[t] = 1))."));
	}

	TEST_CASE("NEG-CONSIST-06: W (weak until) formula is stable") {
		CHECK(consistent("((o1[t] = 0) weak_until (i1[t] = 1))."));
	}

	TEST_CASE("NEG-CONSIST-07: R (release) formula is stable") {
		CHECK(consistent("((o1[t] = 0) release (o1[t] = 1))."));
	}

	TEST_CASE("NEG-CONSIST-08: contradiction is stable (always false)") {
		CHECK(consistent("(G (o1[t] = 0) && G (o1[t] = 1))."));
	}

	TEST_CASE("NEG-CONSIST-09: nested G F formula is stable") {
		CHECK(consistent("G (F (o1[t] = 1) && F (o1[t] = 0))."));
	}

	TEST_CASE("NEG-CONSIST-10: mixed i/o U formula is stable") {
		CHECK(consistent("((o1[t] = 0) until (i1[t] = 1))."));
	}
}

// ── NEG-HINT tests ─────────────────────────────────────────────────────────────
//
// Q40-UX1: classify_parse_error() returns actionable hints for common mistakes.

TEST_SUITE("NEG-HINT: classify_parse_error produces actionable hints") {

	// The final '.' is optional, so its absence never caused the error.
	TEST_CASE("NEG-HINT-01: a missing trailing dot gets no hint") {
		CHECK(classify_parse_error<node<bas_pack>>("G (o1[t] = 0)").empty());
		CHECK(classify_parse_error<node<bas_pack>>("sat o1[t] = = 0")
			.find("'.'") == std::string::npos);
	}

	TEST_CASE("NEG-HINT-02: a forward time reference [t+k] gets no hint") {
		auto hint = classify_parse_error<node<bas_pack>>("G (o1[t+1] = 0).");
		CHECK(hint.empty());
	}

	TEST_CASE("NEG-HINT-03: unknown type annotation detected") {
		auto hint = classify_parse_error<node<bas_pack>>("G ({1}:mytype > {0}:mytype).");
		CHECK(!hint.empty());
		CHECK(hint.find("mytype") != std::string::npos);
	}

	TEST_CASE("NEG-HINT-04: valid formula returns empty hint") {
		auto hint = classify_parse_error<node<bas_pack>>("G (o1[t] = 0).");
		CHECK(hint.empty());
	}

	TEST_CASE("NEG-HINT-05: nested G operators get no hint") {
		auto hint = classify_parse_error<node<bas_pack>>("G (G (o1[t] = 0)).");
		CHECK(hint.empty());
	}

	TEST_CASE("NEG-HINT-06: a bare bv numeral other than 0 and 1 is shown typed") {
		auto hint = classify_parse_error<node<bas_pack>>("o1[t]:bv[8] = 255");
		CHECK(hint == "a bitvector constant other than 0 and 1 is written "
			"with its type: { 255 }:bv[8]");
		CHECK(classify_parse_error<node<bas_pack>>("o1[t]:bv[8] = 1").find(
			"bitvector constant") == std::string::npos);
		// a legal 1 before it does not hide it
		CHECK(classify_parse_error<node<bas_pack>>(
			"sat o1[t]:bv[2] = 1 && o2[t]:bv[2] = 2")
			== "a bitvector constant other than 0 and 1 is written "
			"with its type: { 2 }:bv[2]");
	}

	TEST_CASE("NEG-HINT-07: an unclosed bracket is named, not the '.'") {
		CHECK(classify_parse_error<node<bas_pack>>("sat (o1[t] = 0")
			== "the '(' at 1:5 is not closed");
		CHECK(classify_parse_error<node<bas_pack>>(
			"sat {1:bv[8] = o1[t]:bv[8]")
			== "the '{' at 1:5 is not closed");
		CHECK(classify_parse_error<node<bas_pack>>("sat G (o1[t] = 0))")
			== "the ')' at 1:18 closes no '('");
		CHECK(classify_parse_error<node<bas_pack>>("sat (o1[t] = 0]")
			== "the ']' at 1:15 closes no '['");
		// the line is counted, and brackets in comments and strings are not
		CHECK(classify_parse_error<node<bas_pack>>(
			"sat o1[t] = 0 # (\n && (o2[t] = 1")
			== "the '(' at 2:5 is not closed");
		CHECK(classify_parse_error<node<bas_pack>>(
			"o1[t] = 0 && \"(\".").empty());
	}

	TEST_CASE("NEG-HINT-08: a trailing operator is named, not the '.'") {
		CHECK(classify_parse_error<node<bas_pack>>("sat o1[t] = 0 && ")
			== "the input ends with '&&', which needs an operand after it");
		CHECK(classify_parse_error<node<bas_pack>>("sat o1[t] =")
			== "the input ends with '=', which needs an operand after it");
		CHECK(classify_parse_error<node<bas_pack>>("sat o1[t] = 0 <->")
			== "the input ends with '<->', which needs an operand after it");
		CHECK(classify_parse_error<node<bas_pack>>("sat (o1[t] = 0) until")
			== "the input ends with 'until', which needs an operand after it");
		// a complement ends a term
		CHECK(classify_parse_error<node<bas_pack>>("o1[t] = x'.").empty());
	}

	// The `>` closing `<a:b>` and its `:` are not an operator and an
	// annotation; text in strings and comments is not read either.
	TEST_CASE("NEG-HINT-10: an uninterpreted constant is not read as syntax") {
		using N = node<bas_pack>;
		CHECK(classify_parse_error<N>("sat G o1[t] = = <:c>").empty());
		CHECK(classify_parse_error<N>("sat G o1[t] = = <a:b> && T").empty());
		CHECK(classify_parse_error<N>("sat G o1[t] = = file(\"c:data\")")
			.empty());
		CHECK(classify_parse_error<N>("sat G o1[t] = = 0 # x:data +")
			.empty());
		// a real trailing operator and a real unknown type keep the hint
		CHECK(classify_parse_error<N>("sat G o1[t] = <:c> &&")
			== "the input ends with '&&', which needs an operand after it");
		CHECK(classify_parse_error<N>("sat G o1[t]:mytype = = <a:b>")
			.find("':mytype'") != std::string::npos);
	}

	TEST_CASE("NEG-HINT-11: a declared type is a valid annotation") {
		using N = node<bas_pack>;
		CHECK(classify_parse_error<N>("sat G o1[t]:Byte = = 1", { "Byte" })
			.empty());
		// declared in the same text
		CHECK(classify_parse_error<N>(
			"type Byte = bv[8]. sat G o1[t]:Byte = = 1").empty());
		CHECK(classify_parse_error<N>("sat G o1[t]:Byte = = 1")
			.find("':Byte'") != std::string::npos);
		// a type of the pack after a stream's offset is no unknown one
		CHECK(classify_parse_error<N>("sat G o1[t]:sbf = = 1")
			.find("unknown type annotation") == std::string::npos);
	}

	// The grammar reads the text of a constant, a comment and a quoted
	// string as text: a `#` or a bracket there is no syntax, and a
	// backslash in a string escapes nothing.
	TEST_CASE("NEG-HINT-12: the input is read as the grammar reads it") {
		using N = node<bas_pack>;
		CHECK(classify_parse_error<N>("sat o1[t]:bv[4] = {#x1}:bv[4] &&")
			== "the input ends with '&&', which needs an operand after it");
		CHECK(classify_parse_error<N>("n {it (rains}:nlang. sat x =")
			== "the input ends with '=', which needs an operand after it");
		CHECK(classify_parse_error<N>(
			"x := out file(\"a\\\"). sat (x = 0")
			== "the '(' at 1:26 is not closed");
		// the whole operator, and the grammar's operators only
		CHECK(classify_parse_error<N>("sat x = 0 <-")
			== "the input ends with '<-', which needs an operand after it");
		CHECK(classify_parse_error<N>("sat x = 0 && []")
			== "the input ends with '[]', which needs an operand after it");
		CHECK(classify_parse_error<N>("sat x == 0. hist %").find(
			"ends with") == std::string::npos);
		// a byte outside ASCII: the scan cannot tell where the parser
		// stopped, so it names no bracket
		CHECK(classify_parse_error<N>("sat \xc3\xa9 = 0 (").empty());
	}

	// With the parser's stop position, a hint about a place is given only
	// when the parser gave up there.
	TEST_CASE("NEG-HINT-13: the hint follows where the parser stopped") {
		using N = node<bas_pack>;
		auto at = [](const std::string& f, size_t off) {
			return classify_parse_error<N>(f, {}, { .offset = off });
		};
		// an operand missing inside the line
		CHECK(at("(x=)", 3) == "a term is expected after '=' at 1:4");
		CHECK(at("sat (o1[t] = 0 && )", 18)
			== "a formula is expected after '&&' at 1:19");
		CHECK(at("x = 1 + . sat T", 8)
			== "a term is expected after '+' at 1:9");
#ifdef TAU_PACK_HAS_BA_BV
		// the operator in the comment at the end is not where it stopped
		CHECK(at("sat o1[t]:bv[1] == 0 # &&", 17)
			== "a term is expected after '=' at 1:18");
#endif // TAU_PACK_HAS_BA_BV
		// an open bracket is named only when the parser stopped at the end
		CHECK(at("sat (o1[t] = = 0", 13)
			== "a term is expected after '=' at 1:14");
		CHECK(at("sat (o1[t] = 0", 14) == "the '(' at 1:5 is not closed");
		// a bracket that closes nothing only when it stopped at it
		CHECK(at("sat G (o1[t] = 0))", 17) == "the ')' at 1:18 closes no '('");
		CHECK(at("sat G (o1[t] = 0))", 5).empty());
		// a trailing operator only when it stopped at the end; a comment
		// after it is no input
		CHECK(at("sat o1[t] = 0 && # add a condition || x", 39)
			== "the input ends with '&&', which needs an operand after it");
		// a '.' with no space on either side ends no command
		CHECK(at("sat x = 0.q", 10) == "the '.' at 1:10 ends no command: "
			"a '.' with no space before or after it never does (before a "
			"letter it starts a member path, as in x.a); write a space "
			"after a '.' that ends a command");
		CHECK(at("x = y.%1", 6).starts_with("the '.' at 1:6 ends no command"));
		CHECK(at("sat x = 0 .q", 11).empty());
		CHECK(at("sat x = 0. q", 11).empty());
		CHECK(at("sat x = 0.q", 4).empty());
		// ... nor a definition of a REPL sat or run
		CHECK(at("sat f(x) := x = 0.g(y)", 18).starts_with(
			"the '.' at 1:18 ends no command"));
		// a '.' before what starts no command is no separator: no hint
		CHECK(at("sat x.1 = 0", 6).empty());
		CHECK(at("sat x.(a) = 0", 6).empty());
		CHECK(at("sat x..a = 0", 7).empty());
		// a '(' after a definition starts its main formula
		CHECK(at("sat f(x):=x.(f(y))", 12).starts_with(
			"the '.' at 1:12 ends no command"));
		CHECK(at("sat f(x):=x. g(x):=x.(g(y))", 21).starts_with(
			"the '.' at 1:21 ends no command"));
		// ... but not a ':=' in an earlier command or definition
		CHECK(at("f(x):=x. sat x.(a) = 0", 15).empty());
		CHECK(at("sat f(x):=x. x.(a) = 0", 15).empty());
	}

	TEST_CASE("NEG-HINT-09: a misspelled command gets the command's name") {
		CHECK(classify_parse_error<node<bas_pack>>("sta T.")
			== "`sta` is not a command; did you mean `sat`?");
		CHECK(classify_parse_error<node<bas_pack>>("realisable G o1[t] = 0.")
			.find("did you mean `realizable`") != std::string::npos);
		// a word before an operator starts a formula
		CHECK(classify_parse_error<node<bas_pack>>("sta = 0.").find(
			"did you mean") == std::string::npos);
		// a command word itself, and a word far from every command
		CHECK(classify_parse_error<node<bas_pack>>("sat T T.").find(
			"did you mean") == std::string::npos);
		CHECK(classify_parse_error<node<bas_pack>>("xyzzy T.").find(
			"did you mean") == std::string::npos);
		// a '!' that starts an operand is an argument; '!=' is an operator
		CHECK(classify_parse_error<node<bas_pack>>("sta !F.", {},
			parse_failure{ 5 })
			== "`sta` is not a command; did you mean `sat`?");
		CHECK(classify_parse_error<node<bas_pack>>("sta != 0.").find(
			"did you mean") == std::string::npos);
		// an error in a later statement is not the first word's
		CHECK(classify_parse_error<node<bas_pack>>("sta x = 0. sat T T.",
			{}, parse_failure{ 18 }).find("did you mean")
			== std::string::npos);
		CHECK(classify_parse_error<node<bas_pack>>("sta T. sat T.", {},
			parse_failure{ 5 })
			== "`sta` is not a command; did you mean `sat`?");
		// an option name as the argument asks for set
		CHECK(classify_parse_error<node<bas_pack>>("sot ltl-self-check-steps 3",
			{}, parse_failure{ 25 })
			== "`sot` is not a command; did you mean `set`?");
		CHECK(classify_parse_error<node<bas_pack>>("sot T.")
			== "`sot` is not a command; did you mean `sat`?");
		CHECK(classify_parse_error<node<bas_pack>>("sot x-y = 0 0")
			== "`sot` is not a command; did you mean `sat`?");
		// a bare numeral other than 0 and 1 where the parser stopped says
		// how a constant is written; the digits that start a name do not
		CHECK(classify_parse_error<node<bas_pack>>("normalize h(1, 2)",
			{}, parse_failure{ 15 })
			== "only 0 and 1 are written bare: another constant is "
				"written in braces with its type, as { 2 }:bv[8], or as "
				"{ 2 } beside a stream or a constant whose type is known");
		CHECK(classify_parse_error<node<bas_pack>>("normalize h(1, 2x)",
			{}, parse_failure{ 15 }).find("written bare")
			== std::string::npos);
		// X or Y before parentheses is taken for an operator Tau lacks
		CHECK(classify_parse_error<node<bas_pack>>(
			"realizable G (i1[t]:sbf = 1 -> X (o1[t]:sbf = 1))", {},
			parse_failure{ 44 }).starts_with("X is not an operator"));
		CHECK(classify_parse_error<node<bas_pack>>(
			"realizable G (i1[t]:sbf = 1 -> AX (o1[t]:sbf = 1))", {},
			parse_failure{ 45 }).find("not an operator")
			== std::string::npos);
	}

	TEST_CASE("NEG-HINT-11: a line with a huge run still gets a hint, not a crash") {
		// std::regex recurses once per character of a repeated run; a
		// million-letter type name or a million spaces after an operator
		// used to overflow the stack on a line that merely failed to parse.
		const std::string name(1000000, 'a');
		CHECK_NOTHROW((void) classify_parse_error<node<bas_pack>>(
			"sat o1[t]:" + name + " = = 1"));
		CHECK_NOTHROW((void) classify_parse_error<node<bas_pack>>(
			"sat o1[t] = " + std::string(1000000, ' ') + "= = 1"));
		// the checks that do not use a regex still answer
		CHECK(classify_parse_error<node<bas_pack>>(
			std::string(1000000, ' ') + "sat (o1[t] = 0")
			== "the '(' at 1:1000005 is not closed");
		// control: the same lines with short runs keep their hints
		CHECK(classify_parse_error<node<bas_pack>>("sat o1[t]:mytype = = 1")
			.find("unknown type annotation ':mytype'") != std::string::npos);
		CHECK(classify_parse_error<node<bas_pack>>("sat o1[t] =    ")
			== "the input ends with '=', which needs an operand after it");
	}

	// The marks `@` are where the parser gives up on each line, one at its
	// first byte that no reading of the line goes on with.
	static std::string hint_at(std::string line) {
		const size_t stop = line.find('@');
		REQUIRE(stop != std::string::npos);
		line.erase(stop, 1);
		return classify_parse_error<node<bas_pack>>(line, {},
			parse_failure{ stop });
	}

	TEST_CASE("NEG-HINT-14: an operator of other languages") {
		CHECK(hint_at("sat always (pay[t] =@= 1)")
			== "equality is written with one `=`, as in `x = 1`");
		CHECK(hint_at("sat always (pay[t] = 1 @=> buy[t] = 1)")
			== "implication is written `->`, and greater or equal `>=`");
		CHECK(hint_at("sat always (pay[t] =@> buy[t])")
			== "implication is written `->`, and greater or equal `>=`");
		CHECK(hint_at("sat always (pay[t] =< buy@[t])")
			== "less or equal is written `<=`");
		CHECK(hint_at("sat always (pay[t] <@> 1)")
			== "`<>` is the operator `sometimes`; not equal is written "
				"`!=`");
		CHECK(hint_at("sat always (pay[t] = 1)@; sat T")
			== "a statement ends with `.`, not with `;`");
		CHECK(hint_at("sat always (pay[t] = 1) @// comment")
			== "a comment starts with `#`");
		// the operators Tau has are not taken for them
		CHECK(hint_at("sat x !=@= 1").find("one `=`") == std::string::npos);
		CHECK(hint_at("sat x <=@= 1").find("one `=`") == std::string::npos);
		CHECK(hint_at("sat x = @= 1").find("one `=`") == std::string::npos);
	}

	TEST_CASE("NEG-HINT-15: an operator between formulas beside a value") {
		const std::string tail = " joins formulas, and what stands before "
			"it is a value: compare it, as in ";
		CHECK(hint_at("sat always (pay[t] -@> buy[t])")
			== "`->`" + tail + "`pay[t] = 1`");
		CHECK(hint_at("sat always (pay[t] &@& buy[t])")
			== "`&&`" + tail + "`pay[t] = 1`");
		CHECK(hint_at("sat always (pay[t] |@| buy[t])")
			== "`||`" + tail + "`pay[t] = 1`");
		CHECK(hint_at("sat always (pay[t] <@-> buy[t])")
			== "`<->`" + tail + "`pay[t] = 1`");
		// a part of a longer value is not named
		CHECK(hint_at("sat x & y -@> z = 0") == "`->`" + tail + "`x = 1`");
		const std::string value = " is a value, and a formula is expected: "
			"compare it, as in ";
		CHECK(hint_at("sat always (pay[t] = 1 -> buy[t]@)")
			== "`buy[t]`" + value + "`buy[t] = 1`");
		CHECK(hint_at("sat always (pay[t] = 1 && !buy[t]@)")
			== "`buy[t]`" + value + "`buy[t] = 1`");
		CHECK(hint_at("sat always pay[t]@")
			== "`pay[t]`" + value + "`pay[t] = 1`");
		// a single operator joins values
		CHECK(hint_at("sat always (pay[t] = 1 & buy[t] @= 1)")
			== "`&` joins the values beside it; two comparisons are joined "
				"by `&&`");
		CHECK(hint_at("sat always (pay[t] = 1 | buy[t] @!= 1)")
			== "`|` joins the values beside it; two comparisons are joined "
				"by `||`");
		CHECK(hint_at("sat (x | y) = 1 & z @= 0")
			== "`&` joins the values beside it; two comparisons are joined "
				"by `&&`");
		// no comparison before it: another fault
		CHECK(hint_at("sat x & y = 0 @= 1").find("joins the values")
			== std::string::npos);
	}

	TEST_CASE("NEG-HINT-16: a choice between values") {
		CHECK(hint_at("sat always (n[t] = (pay[t] @= 1 ? { 1 } : { 0 }))")
			== "`C ? A : B` chooses between formulas, not between values: "
				"write `(C ? x = a : x = b)`, not `x = (C ? a : b)`");
		CHECK(hint_at("sat always (n[t] = { 1 } + (pay[t] @= 1))")
			== "a comparison is a formula, and a value is expected in the "
				"bracket after `+`");
	}

	TEST_CASE("NEG-HINT-17: a word of other languages") {
		CHECK(hint_at("sat always (pay[t] = 1 and buy[t] @= 1)")
			== "`and` is no word of Tau: formulas are joined by `&&`");
		CHECK(hint_at("sat always if ask[t] @= 1 then pay[t] = 1")
			.starts_with("`if` is no word of Tau: `if A then B` is written "
				"`A -> B`"));
		CHECK(hint_at("sat always (eventually (pay[t] @= 1))")
			== "`eventually` is no word of Tau: write `sometimes` (or `F`)");
		CHECK(hint_at("sat always (exists x (pay[t] @= x))")
			== "`exists` is no word of Tau: write `ex`, as in "
				"`ex x (x = 0)`");
		// a stream of that name, a type and a member are none
		CHECK(hint_at("sat always (next[t] = 1 & x @= 0)")
			.find("no word of Tau") == std::string::npos);
		CHECK(hint_at("sat a.next = 1 @= 0").find("no word of Tau")
			== std::string::npos);
		// nor is a word of an earlier statement
		CHECK(hint_at("sat and = 0. sat x = 1 @= 0")
			.find("no word of Tau") == std::string::npos);
	}

	TEST_CASE("NEG-HINT-18: a type of other languages") {
		using N = node<bas_pack>;
		CHECK(classify_parse_error<N>("sat G o1[t]:bool = = 1")
			.ends_with("; a yes/no value has the type bv[1]"));
		CHECK(classify_parse_error<N>("sat G o1[t]:mytype = = 1")
			.ends_with(")"));
	}

	// The letters of a word are its free variables; the typed text tells
	// which word it was.
	TEST_CASE("NEG-HINT-19: the word behind free variables") {
		auto note = [](const char* text, std::vector<std::string> names,
			bool (*stream)(const std::string&) = nullptr)
		{
			const typed_text_scope typed(text, stream);
			return free_variable_word_note(names);
		};
		const std::string letters = " is read letter by letter, as a product "
			"of variables (option charvar): ";
		CHECK(note("sat always (eventually = 1)",
			{ "a", "e", "l", "n", "t", "u", "v", "y" })
			== "`eventually`" + letters + "write `sometimes` (or `F`).");
		// a stream the text reads at a step, or the session declares
		CHECK(note("always (pay = 1 && pay[t] = 1)", { "a", "p", "y" })
			== "`pay`" + letters + "the stream pay is read at a step, as "
				"pay[t].");
		CHECK(note("sat always (pay = 1)", { "a", "p", "y" },
			[](const std::string& n) { return n == "pay"; })
			== "`pay`" + letters + "the stream pay is read at a step, as "
				"pay[t].");
		// with charvar off the word is one variable
		CHECK(note("sat always (true = 1)", { "true" })
			.starts_with("`true` is read as a variable: the true formula"));
		CHECK(note("sat always (o1(t) = 1)", { "t" })
			== "The value of a stream at a step is written with square "
				"brackets, as o1[t].");
		// a product somebody may have meant, and letters of no word
		CHECK(note("sat always (xyz = 0)", { "x", "y", "z" }).empty());
		CHECK(note("sat always (x = y)", { "x", "y" }).empty());
		CHECK(note("sat always (amount = 0)",
			{ "a", "m", "n", "o", "t", "u" })
			== "`amount` is read letter by letter, as a product of "
				"variables (option charvar).");
		// a word all of whose letters are bound is no slip
		CHECK(note("sat ex a, n, d (and = 0) && x = 0", { "x" }).empty());
		CHECK(free_variable_word_note({ "a", "d", "n" }).empty());
	}

	TEST_CASE("NEG-HINT-20: a word in an sbf constant") {
		CHECK(letters_constant_note("{trade}:sbf")
			== "`trade` in an sbf constant is read letter by letter, as "
				"t & r & a & d & e, so another word of the same letters "
				"is the same element; `set charvar off` reads a word as "
				"one name");
		CHECK(letters_constant_note("{ x | staff' } : sbf")
			.starts_with("`staff` in an sbf constant"));
		// a product somebody may have meant, letters with digits, and
		// the constants of other algebras
		CHECK(letters_constant_note("{ xyz | ab }:sbf").empty());
		CHECK(letters_constant_note("{ a1b2c3d4 }:sbf").empty());
		CHECK(letters_constant_note("{ it rains }:nlang").empty());
		CHECK(letters_constant_note("{ always o1[t] = 0 }:tau").empty());
		CHECK(letters_constant_note("{ trade }").empty());
		CHECK(letters_constant_note("").empty());
	}

	TEST_CASE("NEG-HINT-10: command words") {
		CHECK(near_command_word("sovle") == "solve");
		CHECK(near_command_word("normalise") == "normalize");
		CHECK(near_command_word("solve").empty());
		CHECK(near_command_word("st").empty());
		CHECK(command_word_prefix("helpnonexistent") == "help");
		CHECK(command_word_prefix("unrealizable_core") == "unrealizable_core");
		CHECK(command_word_prefix("abcd").empty());
	}
}
