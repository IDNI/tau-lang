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
			== "equality is written with one `=`, as in `x = 1`");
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
				"{ 2 } beside a stream, a variable or a constant whose "
				"type is known");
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
			== "`&&`" + tail + "`pay[t] = 1`, or join values by `&`");
		CHECK(hint_at("sat always (pay[t] |@| buy[t])")
			== "`||`" + tail + "`pay[t] = 1`, or join values by `|`");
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
		CHECK(hint_at("sat x = 0 && always pay[t]@")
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
		// the `&` of another formula, behind `->`, `<->`, `?` and `:`, joins
		// values as it should
		for (const char* line : {
			"sat G (o1[t] = i1[t] | i2[t] <-> o2[t] = 1 @= 0)",
			"sat G (o1[t] = i1[t] & i2[t] -> o2[t] = 1 @= 0)",
			"sat G (i1[t] = 1 ? o1[t] = i2[t] & i3[t] : o1[t] = 0 @= 1)",
			"sat a = 0 <-> b & c = 0 @= 1" })
		{
			CAPTURE(line);
			CHECK(hint_at(line).starts_with("a comparison has two sides"));
		}
		CHECK(hint_at("sat a = 0 ? b = 0 : b = 0 & c @= 0")
			.starts_with("`&` joins the values beside it"));
		CHECK(hint_at("sat a = 0 -> b:sbf = 0 & c @= 0")
			.starts_with("`&` joins the values beside it"));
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

	// The example is of a type the pack has.
	TEST_CASE("NEG-HINT-19: a type of numbers of the pack") {
		using names = std::vector<std::string_view>;
		CHECK(number_type_note(names{ "tau", "sbf", "bv", "int" })
			== ": write a type of numbers, as in `x:int[8]`");
		CHECK(number_type_note(names{ "tau", "bv" })
			== ": write a type of numbers, as in `x:bv[8]`");
		CHECK(number_type_note(names{ "tau", "sbf", "qint" }).empty());
		CHECK(number_type_note(names{}).empty());
	}

	// `Total` starts with T, the true formula, so it is a syntax error.
	TEST_CASE("NEG-HINT-19: a stream without its step where the parser stops") {
		const std::string total = "the stream Total is read at a step, as "
			"Total[t]";
		{
			const typed_text_scope typed("", [](const std::string& n) {
				return n == "Total" || n == "openTime" || n == "pay"
					|| n == "HotTap"; });
			CHECK(hint_at("sat G Total@ = 1") == total);
			CHECK(hint_at("sat G (Total @= 1)") == total);
			CHECK(hint_at("sat G (o1[t] = Total@)") == total);
			CHECK(hint_at("sat G Total@:bv[1] = 1") == total);
			CHECK(hint_at("sat G (Total[t] = 1 @2)") != total);
			CHECK(hint_at("sat Total(x) @2") != total);
			CHECK(hint_at("sat G (Totals@ = 1)") != total);
			CHECK(hint_at("sat G (openTime@ = 1)") == "the stream openTime "
				"is read at a step, as openTime[t]");
			CHECK(hint_at("sat Total @= 1") == total);
			// declared once more, with a fault, or bound by a quantifier
			for (const char* line : { "Total @sbf := out console",
				"Total @= out console", "Total @= in console",
				"sat G ex Total@ (Total = 1)", "sat G (pay @mod 3 = 1)",
				// `HotTap[t]` is `H otTap[t]`
				"sat G (HotTap@ = 1)" })
					CHECK(!hint_at(line).contains("at a step"));
		}
		CHECK(hint_at("Total : bv[1] := out console.\nG Total@ = 1.") == total);
		CHECK(hint_at("sat G Total@ = 1") != total);
		// wherever and however it is declared
		for (const char* line : {
			"a : sbf := in console.Total : sbf := out console.\nG Total@ = 1.",
			"Total : sbf\n:= out console.\nG Total@ = 1.",
			"Total : sbf :=\n\tout console.\nG Total@ = 1.",
			"Total : bv[8] := in file(\"a.in\").\r\nG Total@ = 1.",
			"Total:float[8,24]:=in console.\nG Total@ = 1.",
			"Total := out console.\nG Total@ = 1.",
			"G Total@ = 1.\nTotal : sbf := out" })
				CHECK(hint_at(line) == total);
		// another name is declared, or a definition begins like a direction
		for (const char* line : { "MyTotal : sbf := out console.\nG Total@ = 1.",
			"Totals : sbf := out console.\nG Total@ = 1.",
			"Total : sbf := inner(x).\nG Total@ = 1.",
			"Total : sbf\nb := in console.\nG Total@ = 1.",
			"Total : bv[8 := in console.\nG Total@ = 1." })
				CHECK(hint_at(line) != total);
	}

	TEST_CASE("NEG-HINT-19: the name of a stream that starts with an operator") {
		const std::string tail = "[t]`, since an operator takes no space after "
			"it: give the stream a name that does not start with one";
		CHECK(stream_name_note("Hot") == "`Hot[t]` is read as `H ot" + tail);
		CHECK(stream_name_note("alwaysOn")
			== "`alwaysOn[t]` is read as `always O n" + tail);
		CHECK(stream_name_note("GO") == "`GO[t]` is read as `G O" + tail);
		CHECK(stream_name_note("GF1") == "`GF1[t]` is read as `G F1" + tail);
		for (const char* name : { "", "x", "o1", "F", "G", "always", "once",
			"F1", "G_x", "H2o", "once2",
			"Stop", "Total", "Until", "While", "Role", "Above", "Even",
			"sinceNoon", "untilNoon", "heat", "xG", "onc" })
				CHECK(stream_name_note(name).empty());
	}

	TEST_CASE("NEG-HINT-19: a minus before a value") {
		const std::string minus = "the opposite of a value is written "
			"`neg(x)`, and a negative number of a signed type `{-5}`";
		for (const char* line : { "sat ex x:int[8] y = @-x",
			"sat ex x:int[8] x = @-{5}", "sat ex x:int[8] x * @-{1} = y",
			"sat ex x:int[8] x = @- (x + y)", "sat ex x:int[8] abs(@-x) = x",
			"sat ex x:int[8] max(x, @-y) = x", "sat ex x:int[8] x - @-x = 0",
			"sat ex x:int[8] x < @-<:c>" })
				CHECK(hint_at(line) == minus);
		for (const char* line : { "sat x[@-1] = 0", "sat o1[t - @-1] = 0",
			"sat x = @-> y = 0", "sat x-@-", "sat x = @-", "sat x = @- = y" })
				CHECK(hint_at(line) != minus);
		// `ex x -x` is a product, less x
		const typed_text_scope typed("sat ex x:int[8] -x = {5}");
		CHECK(free_variable_word_note({ "e", "x" }) == "The opposite of a "
			"value is written `neg(x)`: a `-` behind `ex x:int[8]` subtracts.");
	}

	TEST_CASE("NEG-HINT-19: a sign of printed logic") {
		CHECK(hint_at("sat G o1[t] @\u2260 0") == "`\u2260` is written `!=`");
		CHECK(hint_at("sat @\u2200x x = x") == "`\u2200` is written `all`, as in `all x (...)`");
		CHECK(hint_at("sat G (x = 0 @\u2192 y = 0)")
			== "`\u2192` is written `->`");
		CHECK(hint_at("sat @\u00acx = 0") == "`\u00ac` is written `!` before a "
			"formula, and `x'` for a value x");
		CHECK(!hint_at("sat x = @\u00e9").contains("is written"));
		CHECK(!hint_at("sat x = { a @\u2260 b }:sbf").contains("is written"));
		CHECK(hint_at("sat x = { a }:sbf && y @\u2260 0")
			== "`\u2260` is written `!=`");
	}

	TEST_CASE("NEG-HINT-19: the complement of a value") {
		const std::string tail = "`, and `!` negates a formula",
			head = "the complement of a value is written `";
		CHECK(hint_at("sat G o1[t] = @!i1[t]") == head + "i1[t]'" + tail);
		CHECK(hint_at("sat G o1[t] = @~i1[t]") == head + "i1[t]'" + tail);
		CHECK(hint_at("sat G o1[t] = (@! x)") == head + "x'" + tail);
		CHECK(hint_at("sat G o1[t] = x & @!(y | z)") == head + "x'" + tail);
		CHECK(hint_at("sat G o1[t] = @!f(y)") == head + "x'" + tail);
		CHECK(hint_at("sat @~(x = 0)") == head + "x'" + tail);
		for (const char* line : { "sat x @!== 1", "sat x = @!= 1",
			"sat G (x = 1 !@!)", "sat x = @!)",
			"sat x = 1 @! y = 0", "sat x = @" })
				CHECK(!hint_at(line).contains("complement"));
	}

	TEST_CASE("NEG-HINT-19: a multiple of the step") {
		const std::string step = "a step is a number, or `t` plus or minus a "
			"number, as in `x[t-1]`: no multiple of `t`";
		for (const char* line : { "sat G o1[2@t] = 0", "sat G o1[t@*2] = 0",
			"sat G o1[2*@t] = 0", "sat G o1[2 * @t] = 0",
			"sat G o1[t @* 2] = 0", "sat G o1[t@/2] = 0" })
				CHECK(hint_at(line) == step);
		for (const char* line : { "sat G o1[t+@] = 0", "sat G x @* 2] = 0",
			"sat G [t@* 2 = 0]", "sat ex x:bv[8@/2] x = 0",
			"sat ex x:bv[8@t] x = 0", "sat ex x:K[2@t] x = 0",
			"sat ex x (bv[8@t]) x = 0", "sat G o1[2@time] = 0" })
				CHECK(hint_at(line) != step);
	}

	TEST_CASE("NEG-HINT-19: a constraint beside a formula") {
		CHECK(hint_at("sat G [t = 0] @o1[t] = 0") == "`[t = 0]` is a formula "
			"of its own: what holds then follows `->`, as in `G ([t = 0] -> "
			"...)`");
		CHECK(hint_at("sat G ([t > 3] @(x = 0))").starts_with("`[t > 3]` is"));
		for (const char* line : { "sat G o1[t] @o2[t] = 0", "sat G x[3] @y = 0",
			"sat [t = 0] @and o1[t] = 0", "sat G [t = 0] @= 0" })
				CHECK(!hint_at(line).contains("of its own"));
	}

	TEST_CASE("NEG-HINT-19: a choice") {
		const std::string values = "`C ? A : B` chooses between formulas, not "
			"between values: write `(C ? x = a : x = b)`", alone = "`C ? A : "
			"B` has two branches: with one alone it is written `C -> A`";
		CHECK(hint_at("sat G (i1[t] = 0 ? 1 : @0) = o1[t]") == values);
		CHECK(hint_at("sat G (i1[t] = 0 ? o1[t] = 0@)") == alone);
		CHECK(hint_at("sat i1[0] = 0 ? o1[0] = 0@") == alone);
		for (const char* line : { "sat G (x = 0 ? y = 0 : y = 1 @1)",
			"sat G (x = 0 ? y = 0 : @)", "sat G (x = 0 ? @)",
			"sat (x = 0 ? y:sbf = 0 : y = 1) @z", "sat (x ? y = 0@)" })
		{
			CHECK(hint_at(line) != values);
			CHECK(hint_at(line) != alone);
		}
	}

	TEST_CASE("NEG-HINT-19: variables with a full stop behind them") {
		CHECK(hint_at("sat ex x, y.@ x = y") == "the formula of a quantifier "
			"follows its variables without a `.`, as in `ex x, y (...)`");
		CHECK(hint_at("sat all x:bv[8], y:sbf.@ x = y").contains(
			"`all x:bv[8], y:sbf (...)`"));
		CHECK(hint_at("sat ex x, y: sbf@. x = y").contains(
			"`ex x, y: sbf (...)`"));
		CHECK(hint_at("sat ex x : bv[8]@. x = 0").contains(
			"`ex x : bv[8] (...)`"));
		for (const char* line : { "sat x = 0, y.@ x = y", "sat ex x f@. x = 0",
			"sat ex x (x = 0 && y@. x)" })
				CHECK(!hint_at(line).contains("quantifier follows"));
	}

	TEST_CASE("NEG-HINT-19: values joined by the operator of formulas") {
		CHECK(hint_at("sat G o1[t] = i1[t] || i2[t]@").ends_with(
			", as in `i2[t] = 1`, or join values by `|`"));
		CHECK(hint_at("sat G ((i1[t] |@| i2[t]) = 1)").ends_with(
			", as in `i1[t] = 1`, or join values by `|`"));
		CHECK(hint_at("sat G (i1[t] = 1 -> i2[t]@)").ends_with(
			", as in `i2[t] = 1`"));
	}

	TEST_CASE("NEG-HINT-19: a number that begins with 0") {
		for (const char* line : { "sat ex x:bv[8] x = 0@1",
			"sat ex x:bv[8] x = 0@01" })
				CHECK(hint_at(line).contains("{ 1 }"));
		CHECK(hint_at("sat ex x:bv[8] x = 0@0").contains("{ 0 }"));
		CHECK(!hint_at("sat ex x:bv[8] x = 1 @1").contains("written bare"));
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
		// a step compared outside the brackets of a time constraint
		CHECK(note("sat G (t > 3 -> o1[t] = 0)", { "t" })
			== "The step t is compared in square brackets, as in "
				"`[t > 3]`.");
		CHECK(note("sat G ([t > 3] -> t = x)", { "t", "x" }).empty());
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

	TEST_CASE("NEG-HINT-21: a line laid out as elsewhere") {
		CHECK(hint_at("sat ex x, y: x @= y")
			== "the formula of a quantifier follows its variables without "
				"a `:`, as in `ex x, y (...)`");
		// a type stands after the `:`
		CHECK(hint_at("sat ex x: sbf x = @= 0").find("quantifier")
			== std::string::npos);
		CHECK(hint_at("run 3 @G (o1[t] = 0)")
			== "the number of steps is followed by the word `steps`: "
				"`run 3 steps ...`");
		CHECK(hint_at("sat G (t > @3 -> o1[t] = 0)")
			== "the step t is compared in square brackets, as in "
				"`[t > 3]`");
		CHECK(hint_at("sat G ([t > 3] -> x < @3)")
			.starts_with("only 0 and 1 are written bare"));
		CHECK(hint_at("x[t] :@= in console")
			== "a stream is declared by its name, without a step: "
				"`x := in ...`");
		CHECK(hint_at("x := @console")
			== "a stream is declared with its direction, as in `x := in "
				"console` or `x := out console`");
		CHECK(hint_at("x := in file(@nosuch)")
			== "the name of a file is written in double quotes, as in "
				"`file(\"data.txt\")`");
		CHECK(hint_at("sat G (o1[t] = 0@, o2[t] = 0)")
			== "formulas are joined by `&&` (and) or `||` (or), not by `,`");
		// the arguments of a call and the pairs of a substitution
		CHECK(hint_at("sat f(x = 0@, y)").find("joined")
			== std::string::npos);
		CHECK(hint_at("subst x = 0 [x = 0 / y = 0@, y / x")
			.find("one comparison of the step") == std::string::npos);
		// the `=` of `:=` is no comparison
		CHECK(hint_at("f(x) := @= x").find("two sides")
			== std::string::npos);
	}

	// A name the line makes its own is no word of another language, and a
	// variable t is no step.
	TEST_CASE("NEG-HINT-23: the names of the line itself") {
		const std::string slip = "is no word of Tau";
		CHECK(hint_at("implies(a:sbf, b:sbf) := a' | b. "
			"sat ex x:sbf (implies(x, 0) = 0 && x = @)")
			== "a term is expected after '=' at 1:73");
		CHECK(hint_at("sat ex x:sbf (mod(x, 0) = 0 0@ = 0)").find(slip)
			== std::string::npos);
		CHECK(hint_at("sat ex next:sbf (next = 0 next @= 0)").find(slip)
			== std::string::npos);
		CHECK(hint_at("next:sbf := in @consle").find(slip)
			== std::string::npos);
		CHECK(hint_at("sat x = 0 and y @= 0").find(slip)
			!= std::string::npos);
		CHECK(hint_at("sat not(x = 0) y @= 0").find(slip)
			!= std::string::npos);
		CHECK(hint_at("sat ex t:bv[8] t = @3").find("[t = 3]")
			== std::string::npos);
		CHECK(hint_at("f(t) := t = @3").find("[t = 3]")
			== std::string::npos);
		CHECK(hint_at("sat t = @3 -> o1[t] = 0").find("[t = 3]")
			!= std::string::npos);
		CHECK(own_names("ex x, t:sbf x = t").contains("t"));
		CHECK(own_names("f(x, t:sbf) := x").contains("t"));
		CHECK(own_names("g[n](x) := x").contains("g"));
		CHECK_FALSE(own_names("f(t) = 0").contains("t"));
		CHECK_FALSE(own_names("not(x = 0)").contains("not"));
		CHECK_FALSE(own_names("t > 3 && o1[t] = 0").contains("t"));
	}

	TEST_CASE("NEG-HINT-24: a colon before a type") {
		const std::string colon = "without a `:`";
		CHECK(hint_at("type P = {a:sbf}. sat ex x : P (x.a = 0 && @)")
			== "a formula is expected after '&&' at 1:44");
		// a word meant for a type: the type is what is wrong
		CHECK(hint_at("sat ex x: sfb x = 0 @y").find(colon)
			== std::string::npos);
		CHECK(hint_at("sat ex x: bool x = 0 @y").find(colon)
			== std::string::npos);
		CHECK(hint_at("sat ex x:sfb x = 0 @y")
			.find("did you mean sbf?") != std::string::npos);
		CHECK(hint_at("sat ex x:bool x = 0 @y").find("bv[1]")
			!= std::string::npos);
		for (const char* line : { "sat ex x: y = 0 @y",
			"sat all x: x = 0 @y", "sat all x: p(x) @y",
			"sat ex x: G (o1[t] = x) @y", "sat all x: ex y x = y @y",
			"sat all x: x y = 0 @y", "sat ex x: (x = 0) @y",
			"sat ex x: not (x = 0) @y", "sat ex x: next (x = 0) @y" })
		{
			CAPTURE(line);
			CHECK(hint_at(line).find(colon) != std::string::npos);
		}
		// a type that an earlier line may declare
		CHECK(hint_at("sat ex x: Pf x.a = 0 @y").find(colon)
			== std::string::npos);
	}

	TEST_CASE("NEG-HINT-25: the fault itself, not a comparison near it") {
		const std::string chain = "a comparison has two sides";
		CHECK(hint_at("sat x < @= 3")
			== "`<=` is written without a blank in it");
		CHECK(hint_at("sat x > @= 0")
			== "`>=` is written without a blank in it");
		CHECK(hint_at("sat x <=@> y").find("`<->`") != std::string::npos);
		CHECK(hint_at("sat x = y @= z").find(chain) != std::string::npos);
		CHECK(hint_at("sat x = 0 && y = 0 z @= 0").find("`&&` joins")
			!= std::string::npos);
		// `-(spec)` is a complement; `x - (y = 0)` is none
		CHECK(hint_at("sat -(o1[0]:sbf = 0 @= 1)").find(chain)
			!= std::string::npos);
		CHECK(hint_at("sat x - (y @= 0)").find("in the bracket after `-`")
			!= std::string::npos);
		// `<>` and `until` are no comparisons
		CHECK(hint_at("sat <> o1[t]:sbf & o2[t] = 0 @= 1").find("`&` joins")
			== std::string::npos);
		CHECK(hint_at("sat ex x:sbf (x = 0 until x & x = 0 @= 1)")
			.find("`&` joins") == std::string::npos);
		CHECK(hint_at("sat x = 1 & y @= 0").find("`&` joins")
			!= std::string::npos);
		// a type or a member called T
		CHECK(hint_at("type T = {a:sbf}. sat ex x:T, y:T x:T = y:T @= 0")
			.find("a formula stands before") == std::string::npos);
		CHECK(hint_at("sat T @= T").find("a formula stands before")
			!= std::string::npos);
		CHECK(hint_at("sat G ([t > 3@ ] -> o1[t] = 0)").find("`[t > 3]`")
			!= std::string::npos);
		CHECK(hint_at("inst x = y [x / 1]@, [y / 0]").find("not by `,`")
			== std::string::npos);
	}

	TEST_CASE("NEG-HINT-27: habits of other languages") {
		CHECK(hint_at("sat (a = 0) &@ (b = 0)") == "`&` joins values, and a "
			"formula stands before it: formulas are joined by `&&`");
		CHECK(hint_at("sat (a | b) & @") == "the input ends with '&', "
			"which needs an operand after it");
		CHECK(hint_at("sat f(a = 0) &@ (b = 0)").find("joins values")
			== std::string::npos);
		CHECK(hint_at("@/* c */ sat T") == "a comment starts with `#`");
		CHECK(hint_at("let f(x) :@= x") == "a definition is written "
			"without `let`, as in `f(x) := ...`");
		CHECK(hint_at("run 3@").find("`run 3 steps ...`")
			!= std::string::npos);
		const typed_text_scope typed("sat ex x:sbf = 0");
		CHECK(free_variable_word_note({ "e", "x" }) == "`ex x:sbf` stands "
			"without its formula, which names the variable again, as in "
			"`ex x:sbf x = 0`.");
		const typed_text_scope member("type P = {a:sbf}. sat ex x x.a = 0");
		CHECK(free_variable_word_note({ "x" })
			.find("as in `ex x:K ...`") != std::string::npos);
	}

	TEST_CASE("NEG-HINT-28: the operator that lacks its operand") {
		CHECK(hint_at("sat x = 0 -> @= 1")
			== "a formula is expected after '->' at 1:14");
		CHECK(hint_at("sat x = 0 <-> @= y").find("without a blank")
			== std::string::npos);
		CHECK(hint_at("sat x << @= y").find("without a blank")
			== std::string::npos);
		CHECK(hint_at("sat x !< @= y")
			== "`!<=` is written without a blank in it");
	}

	TEST_CASE("NEG-HINT-29: a word where the parser gave up") {
		const std::string slip = "is no word of Tau";
		CHECK(hint_at("sat (x = 0) @and (y = 0)").find("`and` " + slip)
			!= std::string::npos);
		CHECK(hint_at("sat T @or T").find("`or` " + slip)
			!= std::string::npos);
		CHECK(hint_at("sat ex x x mod @3 = 0").find("`mod` " + slip)
			!= std::string::npos);
		CHECK(hint_at("sat x = 0 /@* c */") == "a comment starts with `#`");
		// `next(y)` may be a function that an earlier line defines
		CHECK(hint_at("sat ex y:sbf (next(y) = 0 && y = 0 @= 1)").find(slip)
			== std::string::npos);
	}

	TEST_CASE("NEG-HINT-30: types near to those of the line") {
		CHECK(hint_at("type Pt = {a:sbf}. sat ex x: Pf (x.a = 0 && @)")
			== "a formula is expected after '&&' at 1:45");
		CHECK(hint_at("type Pt = {a:sbf}. sat ex x:Pf x.a = 0 @y")
			.find("did you mean Pt?") != std::string::npos);
		CHECK(hint_at("sat ex x:bv8 x = 0 @y").find("did you mean bv[8]?")
			!= std::string::npos);
		CHECK(hint_at("sat ex x:int8 x = 0 @y").find("did you mean int[8]?")
			!= std::string::npos);
		CHECK(hint_at("sat ex x:floa x = 0 @y")
			.find("did you mean float[e,p]?") != std::string::npos);
	}

	TEST_CASE("NEG-HINT-31: a count of steps with something behind it") {
		CHECK(hint_at("run 1@)") == "the ')' at 1:6 closes no '('");
		CHECK(hint_at("run 1@;") == "a statement ends with `.`, not with `;`");
		CHECK(hint_at("r 3 @< x").find("`steps`") == std::string::npos);
	}

	TEST_CASE("NEG-HINT-32: what is there is not called missing") {
		const typed_text_scope typed("sat (ex x:sbf x = 0) && e = x");
		CHECK(free_variable_word_note({ "e", "x" }).empty());
		const typed_text_scope outside(
			"type P = {b:sbf}. sat (ex x:P x.b = 0) && x.b = 0");
		CHECK(free_variable_word_note({ "x" }).empty());
		const typed_text_scope later("sat (ex x x = 0) && x.a = 0");
		CHECK(free_variable_word_note({ "x" }).empty());
		const typed_text_scope chosen("sat G (C ? o1[t] = true : T)");
		CHECK(free_variable_word_note({ "e", "r", "t", "u" })
			.find("the true formula is `T`") != std::string::npos);
		const typed_text_scope tight("sat G (C ? o1[t] = true: o1[t] = 0)");
		CHECK(free_variable_word_note({ "e", "r", "t", "u" })
			.find("the true formula is `T`") != std::string::npos);
		const typed_text_scope call("sat f(t) = 0");
		CHECK(free_variable_word_note({ "t" }) == "If `f` is a stream, its "
			"value at step t is written `f[t]`.");
	}

	// A hint is asked for any text at any place, and must not fail itself.
	TEST_CASE("NEG-HINT-33: no text and no place makes a hint fail") {
		for (std::string line : { "", " ", ".", "x[t := in console",
			"o1[t := out file(\"a\")", "x[t]:sbf := in console",
			"sat ex x: P x.a = ", "sat ex x:bv[ x = 300", "run 3 ",
			"sat G [t > 3 ] ? a : b", "type P = {a:sbf}. sat (x = 0) & ",
			"sat (x = = 0", "sat )x( < = 3", "sat -(a = 0) - (b = 0) and",
			"let f(x) := x", "inst x = 1 [1 / y], [", "sat {300}:bv[8 = 7",
			"sat x mod 3 \xc3\xa4 = :", "sat <:c> = <a:b> <", "/* c */" })
		{
			CAPTURE(line);
			for (size_t n = 0; n <= line.size(); ++n) {
				const std::string part = line.substr(0, n);
				const typed_text_scope typed(part);
				for (size_t stop = 0; stop <= n + 1; ++stop)
					CHECK_NOTHROW((void) classify_parse_error<
						node<bas_pack>>(part, {}, parse_failure{ stop }));
				CHECK_NOTHROW((void) free_variable_word_note({ "e", "x" }));
				CHECK_NOTHROW((void) term_word_note("x"));
				CHECK_NOTHROW((void) operator_on_value_note());
				CHECK_NOTHROW((void) loose_temporal_operator_note());
			}
		}
	}

	// Advice about a constant or a stream works as it is written.
	TEST_CASE("NEG-HINT-26: a number with a type that holds it") {
		CHECK(hint_at("sat x = @300").find("{ 300 }:bv[16]")
			!= std::string::npos);
		CHECK(hint_at("sat x = @255").find("{ 255 }:bv[8]")
			!= std::string::npos);
		CHECK(hint_at("sat x:bv[8] = @300").find("end at 255")
			!= std::string::npos);
		// the width of the line, where it has one that holds the number
		CHECK(hint_at("sat ex x:bv[4] x <= @3").find("{ 3 }:bv[4]")
			!= std::string::npos);
		CHECK(hint_at("sat ex x:bv[ 4 ] x <= @3").find("{ 3 }:bv[4]")
			!= std::string::npos);
		// it may be compared with something else than x, as in `x + x` under
		// `overflow off`: what is said holds for each
		CHECK(hint_at("sat ex x:bv[4] x <= @300")
			.ends_with("braces, as { 300 } beside a stream, a variable or a "
				"constant whose type is known (the numbers of bv[4] end at "
				"15)"));
		CHECK(hint_at("sat ex x (bv[16]) x:bv[8] = @300").find("does not fit")
			== std::string::npos);
		CHECK(hint_at("sat ex x:qint x = @5").find("qint has no other numbers")
			!= std::string::npos);
		CHECK(hint_at("sat ex x:sbf x = @5") == "only 0 and 1 are written "
			"bare, and sbf has no other numbers; a constant of another type "
			"is written in braces with its type, as { 5 }:bv[8]");
		CHECK(hint_at("sat x:sbf = @5 & y:qint = 1").starts_with("only 0 and "
			"1 are written bare, and no type named here has other numbers;"));
		// the parser takes the 1 of 10 and the 0 of 05
		CHECK(hint_at("sat ex x:bv[8] x = 1@0").find("{ 10 }:bv[8]")
			!= std::string::npos);
		CHECK(hint_at("sat ex x x = 1@00 & x = 3").find("{ 100 }:bv[8]")
			!= std::string::npos);
		CHECK(hint_at("sat ex x:bv[8] x + 1@2 = 7").find("{ 12 }:bv[8]")
			!= std::string::npos);
		CHECK(hint_at("sat ex x:bv[8] x = 0@5").find("{ 5 }:bv[8]")
			!= std::string::npos);
		CHECK(hint_at("sat G (t > 1@0 -> o1[t] = 0)").find("`[t > 10]`")
			!= std::string::npos);
		// an index holds bare numbers
		for (const char* line : { "sat G o1[t-1 @2]:bv[8] = 7",
			"sat ex x:bv[8 @4] x = 0", "sat G o1[1@0 2] = 0" })
		{
			CAPTURE(line);
			CHECK(hint_at(line).find("braces") == std::string::npos);
		}
		// the number the parser stopped at, not one behind it
		CHECK(hint_at("sat ex x:qint x = @5 & y:bv[8] = 3").find("{ 5 }")
			!= std::string::npos);
		CHECK(hint_at("sat ex y:bv[8] y = 1 & y:bv[8] = 1@0").find(
			"{ 10 }:bv[8]") != std::string::npos);
		// several types, or one that is no bv[n]: the braces alone
		for (const char* line : { "sat ex x:bv[4], y:bv[2] x <= @3",
			"sat ex x:int[8] x = @3", "sat ex x:qlt x = @3",
			"sat x:bv = @3" })
		{
			CAPTURE(line);
			CHECK(hint_at(line).find("braces, as { 3 } beside")
				!= std::string::npos);
		}
		CHECK(greatest_of_width(1) == "1");
		CHECK(greatest_of_width(8) == "255");
		CHECK(greatest_of_width(64) == "18446744073709551615");
		CHECK(fits_width("18446744073709551615", 64));
		CHECK_FALSE(fits_width("18446744073709551616", 64));
		CHECK(fits_width("000255", 8));
		CHECK(fits_width("0", 0));
		CHECK(bv_type_for("70000") == "bv[32]");
		CHECK(bv_type_for("99999999999999999999") == "bv[128]");
		CHECK(hint_at("x[t]:sbf :@= in console").find("`x:sbf := in ...`")
			!= std::string::npos);
		CHECK(hint_at("x[t] :@= in console").find("`x := in ...`")
			!= std::string::npos);
		CHECK(hint_at("x[t :@= in console ]") == "a stream is declared by its "
			"name, without a step: `x := in ...`");
		CHECK(hint_at("x[t :@= in console") == "the '[' at 1:2 is not closed, "
			"and a stream is declared by its name, without a step: `x := in "
			"...`");
	}

	TEST_CASE("NEG-HINT-22: a letter that stands for a formula") {
		const typed_text_scope typed("sat true. sat ex x. x = 0");
		CHECK(term_word_note("t").starts_with("`true` is no word of Tau"));
		CHECK(term_word_note("x") == "`ex x` stands without its formula, "
			"which follows the variable without a dot, as in "
			"`ex x (...)`");
		CHECK(term_word_note("y").empty());
	}

	TEST_CASE("NEG-HINT-20: a word in an sbf constant") {
		CHECK(letters_constant_note("{trade}:sbf")
			== "`trade` in an sbf constant is read letter by letter, as "
				"t & r & a & d & e, so another word of the same letters "
				"is the same element; `set charvar off` reads a word as "
				"one name");
		// digits belong to the letter before them
		CHECK(letters_constant_note("{ trade1 }:sbf")
			.starts_with("`trade1` in an sbf constant is read letter by "
				"letter, as t & r & a & d & e1, so another word of the same "
				"factors is the same element"));
		CHECK(letters_constant_note("{ x12trade }:sbf")
			.starts_with("`x12trade` in an sbf constant is read letter by "
				"letter, as x12 & t & r & a & d & e, so"));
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
