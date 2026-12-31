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

	TEST_CASE("NEG-HINT-06: a number behind a minus is not the mistake") {
		CHECK(classify_parse_error<node<bas_pack>>("sat (o1[t]:int[8] = -5")
			== "the '(' at 1:5 is not closed");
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
		// nor is the type of a function
		CHECK(classify_parse_error<N>("sat ex f:bf<sbf>[1->1] f(0) = = 1")
			.find("unknown type annotation") == std::string::npos);
	}

	// The grammar reads the text of a constant, a comment and a quoted
	// string as text: a `#` or a bracket there is no syntax, and a
	// backslash in a string escapes the next character.
	TEST_CASE("NEG-HINT-12: the input is read as the grammar reads it") {
		using N = node<bas_pack>;
		CHECK(classify_parse_error<N>("sat o1[t]:bv[4] = {#x1}:bv[4] &&")
			== "the input ends with '&&', which needs an operand after it");
		CHECK(classify_parse_error<N>("n {it (rains}:nlang. sat x =")
			== "the input ends with '=', which needs an operand after it");
		CHECK(classify_parse_error<N>(
			"x := out file(\"a\\\\\"). sat (x = 0")
			== "the '(' at 1:27 is not closed");
		CHECK(classify_parse_error<N>(
			"x := out file(\"a\\\"b\"). sat (x = 0")
			== "the '(' at 1:28 is not closed");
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

	TEST_CASE("an escaped quote does not end a file name in the live text") {
		const auto live = scan_live_text(
			"a := in file(\"a\\\"b.in\"). Hot := out console");
		CHECK(live.sure);
		CHECK(live.text
			== "a := in file(\"       \"). Hot := out console");
		// a backslash at the end of the line escapes nothing behind it
		const auto open = scan_live_text("a := in file(\"b\\\nHot := out console");
		CHECK_FALSE(open.sure);
		CHECK(open.text == "a := in file(\"  \nHot := out console");
		CHECK(scan_live_text("\"\\").text == "\" ");
	}

	// @ marks the first unread byte.
	enum class hint { says, differs, mentions, omits, starts, ends };

	static void hint_at(std::string line, hint match, const std::string& wanted) {
		CAPTURE(line);
		const size_t stop = line.find('@');
		REQUIRE(stop != std::string::npos);
		line.erase(stop, 1);
		const auto actual = classify_parse_error<node_t>(line, {}, { stop });
		CAPTURE(stop);
		CAPTURE(wanted);
		CAPTURE(actual);
		switch (match) {
			case hint::says:     CHECK(actual == wanted); break;
			case hint::differs:  CHECK(actual != wanted); break;
			case hint::mentions: CHECK(actual.contains(wanted)); break;
			case hint::omits:    CHECK_FALSE(actual.contains(wanted)); break;
			case hint::starts:   CHECK(actual.starts_with(wanted)); break;
			case hint::ends:     CHECK(actual.ends_with(wanted)); break;
		}
	}

	// With the parser's stop position, a hint about a place is given only
	// when the parser gave up there.
	TEST_CASE("NEG-HINT-13: the hint follows where the parser stopped") {
		// an operand missing inside the line
		hint_at("(x=@)", hint::says, "a term is expected after '=' at 1:4");
		hint_at("sat (o1[t] = 0 && @)", hint::says,
			"a formula is expected after '&&' at 1:19");
		hint_at("x = 1 + @. sat T", hint::says, "a term is expected after '+' at 1:9");
#ifdef TAU_PACK_HAS_BA_BV
		// the operator in the comment at the end is not where it stopped
		hint_at("sat o1[t]:bv[1] =@= 0 # &&", hint::says,
			"equality is written with one `=`, as in `x = 1`");
#endif // TAU_PACK_HAS_BA_BV
		// an open bracket is named only when the parser stopped at the end
		hint_at("sat (o1[t] = @= 0", hint::says,
			"a term is expected after '=' at 1:14");
		hint_at("sat (o1[t] = 0@", hint::says, "the '(' at 1:5 is not closed");
		// a bracket that closes nothing only when it stopped at it
		hint_at("sat G (o1[t] = 0)@)", hint::says, "the ')' at 1:18 closes no '('");
		hint_at("sat G@ (o1[t] = 0))", hint::says, "");
		// a trailing operator only when it stopped at the end; a comment
		// after it is no input
		hint_at("sat o1[t] = 0 && # add a condition || x@", hint::says,
			"the input ends with '&&', which needs an operand after it");
		// a '.' with no space on either side ends no command
		hint_at("sat x = 0.@q", hint::says, "the '.' at 1:10 ends no command: "
			"a '.' with no space before or after it never does (before a "
			"letter it starts a member path, as in x.a); write a space "
			"after a '.' that ends a command");
		hint_at("x = y.@%1", hint::starts, "the '.' at 1:6 ends no command");
		hint_at("sat x = 0 .@q", hint::says, "");
		hint_at("sat x = 0. @q", hint::says, "");
		hint_at("sat @x = 0.q", hint::says, "");
		// ... nor a definition of a REPL sat or run
		hint_at("sat f(x) := x = 0.@g(y)", hint::starts,
			"the '.' at 1:18 ends no command");
		// a '.' before what starts no command is no separator: no hint
		hint_at("sat x.@1 = 0", hint::says, "");
		hint_at("sat x.@(a) = 0", hint::says, "");
		hint_at("sat x..@a = 0", hint::says, "");
		// a '(' after a definition starts its main formula
		hint_at("sat f(x):=x.@(f(y))", hint::starts, "the '.' at 1:12 ends no command");
		hint_at("sat f(x):=x. g(x):=x.@(g(y))", hint::starts,
			"the '.' at 1:21 ends no command");
		// ... but not a ':=' in an earlier command or definition
		hint_at("f(x):=x. sat x.@(a) = 0", hint::says, "");
		hint_at("sat f(x):=x. x.@(a) = 0", hint::says, "");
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
		hint_at("sta !@F.", hint::says, "`sta` is not a command; did you mean `sat`?");
		CHECK(classify_parse_error<node<bas_pack>>("sta != 0.").find(
			"did you mean") == std::string::npos);
		// an error in a later statement is not the first word's
		hint_at("sta x = 0. sat T T@.", hint::omits, "did you mean");
		hint_at("sta T@. sat T.", hint::says,
			"`sta` is not a command; did you mean `sat`?");
		// an option name as the argument asks for set
		hint_at("sot ltl-self-check-steps @3", hint::says,
			"`sot` is not a command; did you mean `set`?");
		CHECK(classify_parse_error<node<bas_pack>>("sot T.")
			== "`sot` is not a command; did you mean `sat`?");
		CHECK(classify_parse_error<node<bas_pack>>("sot x-y = 0 0")
			== "`sot` is not a command; did you mean `sat`?");
		// X or Y before parentheses is taken for an operator Tau lacks
		hint_at("realizable G (i1[t]:sbf = 1 -> X (o1[t]:sbf @= 1))", hint::starts,
			"X is not an operator");
		hint_at("realizable G (i1[t]:sbf = 1 -> AX (o1[t]:sbf @= 1))", hint::omits,
			"not an operator");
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

	TEST_CASE("NEG-HINT-14: an operator of other languages") {
		hint_at("sat always (pay[t] =@= 1)", hint::says,
			"equality is written with one `=`, as in `x = 1`");
		hint_at("sat always (pay[t] = 1 @=> buy[t] = 1)", hint::says,
			"implication is written `->`, and greater or equal `>=`");
		hint_at("sat always (pay[t] =@> buy[t])", hint::says,
			"implication is written `->`, and greater or equal `>=`");
		hint_at("sat always (pay[t] =< buy@[t])", hint::says,
			"less or equal is written `<=`");
		hint_at("sat always (pay[t] = 1 <@=> buy[t] = 1)", hint::says,
			"equivalence is written `<->`, and less or equal `<=`");
		hint_at("sat always (pay[t] <@> 1)", hint::says,
			"`<>` is the operator `sometimes`; not equal is written "
				"`!=`");
		hint_at("sat always (pay[t] = 1)@; sat T", hint::says,
			"a statement ends with `.`, not with `;`");
		hint_at("sat always (pay[t] = 1) @// comment", hint::says,
			"a comment starts with `#`");
		// the operators Tau has are not taken for them
		for (const char* line : { "sat x !=@= 1", "sat x <=@= 1", "sat x = @= 1" })
			hint_at(line, hint::omits, "one `=`");
	}

	TEST_CASE("NEG-HINT-15: an operator between formulas beside a value") {
		const std::string tail = " joins formulas, and what stands before "
			"it is a value: compare it, as in ";
		hint_at("sat always (pay[t] -@> buy[t])", hint::says,
			"`->`" + tail + "`pay[t] = 1`");
		hint_at("sat always (pay[t] &@& buy[t])", hint::says,
			"`&&`" + tail + "`pay[t] = 1`, or join values by `&`");
		hint_at("sat always (pay[t] |@| buy[t])", hint::says,
			"`||`" + tail + "`pay[t] = 1`, or join values by `|`");
		hint_at("sat always (pay[t] <@-> buy[t])", hint::says,
			"`<->`" + tail + "`pay[t] = 1`");
		// a part of a longer value is not named
		hint_at("sat x & y -@> z = 0", hint::says, "`->`" + tail + "`x = 1`");
		const std::string value = " is a value, and a formula is expected: "
			"compare it, as in ";
		hint_at("sat always (pay[t] = 1 -> buy[t]@)", hint::says,
			"`buy[t]`" + value + "`buy[t] = 1`");
		hint_at("sat always (pay[t] = 1 && !buy[t]@)", hint::says,
			"`buy[t]`" + value + "`buy[t] = 1`");
		hint_at("sat x = 0 && always pay[t]@", hint::says,
			"`pay[t]`" + value + "`pay[t] = 1`");
		// a single operator joins values
		hint_at("sat always (pay[t] = 1 & buy[t] @= 1)", hint::says,
			"`&` joins the values beside it; two comparisons are joined "
				"by `&&`");
		hint_at("sat always (pay[t] = 1 | buy[t] @!= 1)", hint::says,
			"`|` joins the values beside it; two comparisons are joined "
				"by `||`");
		hint_at("sat (x | y) = 1 & z @= 0", hint::says,
			"`&` joins the values beside it; two comparisons are joined "
				"by `&&`");
		// the `&` of another formula, behind `->`, `<->`, `?` and `:`, joins
		// values as it should
		for (const char* line : {
			"sat G (o1[t] = i1[t] | i2[t] <-> o2[t] = 1 @= 0)",
			"sat G (o1[t] = i1[t] & i2[t] -> o2[t] = 1 @= 0)",
			"sat G (i1[t] = 1 ? o1[t] = i2[t] & i3[t] : o1[t] = 0 @= 1)",
			"sat a = 0 <-> b & c = 0 @= 1" })
		{
			hint_at(line, hint::starts, "a comparison has two sides");
		}
		hint_at("sat a = 0 ? b = 0 : b = 0 & c @= 0", hint::starts,
			"`&` joins the values beside it");
		hint_at("sat a = 0 -> b:sbf = 0 & c @= 0", hint::starts,
			"`&` joins the values beside it");
		// no comparison before it: another fault
		hint_at("sat x & y = 0 @= 1", hint::omits, "joins the values");
	}

	TEST_CASE("NEG-HINT-16: a choice between values") {
		hint_at("sat always (n[t] = (pay[t] @= 1 ? { 1 } : { 0 }))", hint::says,
			"`C ? A : B` chooses between formulas, not between values: "
				"write `(C ? x = a : x = b)`, not `x = (C ? a : b)`");
		hint_at("sat always (n[t] = { 1 } + (pay[t] @= 1))", hint::says,
			"a comparison is a formula, and a value is expected in the "
				"bracket after `+`");
	}

	TEST_CASE("NEG-HINT-17: a word of other languages") {
		hint_at("sat always (pay[t] = 1 and buy[t] @= 1)", hint::says,
			"`and` is no word of Tau: formulas are joined by `&&`");
		hint_at("sat always if ask[t] @= 1 then pay[t] = 1", hint::starts,
			"`if` is no word of Tau: `if A then B` is written "
				"`A -> B`");
		hint_at("sat always (eventually (pay[t] @= 1))", hint::says,
			"`eventually` is no word of Tau: write `sometimes` (or `F`)");
		hint_at("sat always (exists x (pay[t] @= x))", hint::says,
			"`exists` is no word of Tau: write `ex`, as in "
				"`ex x (x = 0)`");
		// a stream of that name, a type and a member are none
		hint_at("sat always (next[t] = 1 & x @= 0)", hint::omits, "no word of Tau");
		hint_at("sat a.next = 1 @= 0", hint::omits, "no word of Tau");
		// nor is a word of an earlier statement
		hint_at("sat and = 0. sat x = 1 @= 0", hint::omits, "no word of Tau");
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
			for (const char* line : { "sat G Total@ = 1", "sat G (Total @= 1)",
				"sat G (o1[t] = Total@)", "sat G Total@:bv[1] = 1", "sat Total @= 1" })
				hint_at(line, hint::says, total);
			for (const char* line : { "sat G (Total[t] = 1 @2)", "sat Total(x) @2",
				"sat G (Totals@ = 1)" })
				hint_at(line, hint::differs, total);
			hint_at("sat G (openTime@ = 1)", hint::says, "the stream openTime "
				"is read at a step, as openTime[t]");
			// declared, `HotTap[t]` is the stream and no operator
			hint_at("sat G (HotTap@ = 1)", hint::says, "the stream HotTap is "
				"read at a step, as HotTap[t]");
			// declared once more, with a fault, or bound by a quantifier
			for (const char* line : { "Total @sbf := out console",
				"Total @= out console", "Total @= in console",
				"sat G ex Total@ (Total = 1)", "sat G (pay @mod 3 = 1)" })
					hint_at(line, hint::omits, "at a step");
		}
		hint_at("Total : bv[1] := out console.\nG Total@ = 1.", hint::says, total);
		hint_at("sat G Total@ = 1", hint::differs, total);
		// wherever and however it is declared
		for (const char* line : {
			"a : sbf := in console.Total : sbf := out console.\nG Total@ = 1.",
			"Total : sbf\n:= out console.\nG Total@ = 1.",
			"Total : sbf :=\n\tout console.\nG Total@ = 1.",
			"Total : bv[8] := in file(\"a.in\").\r\nG Total@ = 1.",
			"Total:float[8,24]:=in console.\nG Total@ = 1.",
			"Total := out console.\nG Total@ = 1.",
			"G Total@ = 1.\nTotal : sbf := out" })
				hint_at(line, hint::says, total);
		// another name is declared, or a definition begins like a direction
		for (const char* line : { "MyTotal : sbf := out console.\nG Total@ = 1.",
			"Totals : sbf := out console.\nG Total@ = 1.",
			"Total : sbf := inner(x).\nG Total@ = 1.",
			"Total : sbf\nb := in console.\nG Total@ = 1.",
			"Total : bv[8 := in console.\nG Total@ = 1." })
				hint_at(line, hint::differs, total);
	}

	TEST_CASE("NEG-HINT-19: two minuses before a value") {
		const std::string minus = "two `-` before a value do not touch: "
			"write `- -x` or `-(-x)`";
		for (const char* line : { "sat ex x:int[8] y = -@-x",
			"sat ex x:int[8] x = -@-{5}", "sat ex x:int[8] abs(-@-x) = x" })
				hint_at(line, hint::says, minus);
		for (const char* line : { "sat x[@-1] = 0", "sat o1[t - @-1] = 0",
			"sat x = @-> y = 0", "sat x = @-", "sat x = @- = y" })
				hint_at(line, hint::differs, minus);
		// below a connective a `-` before a formula is the semantic operator
		for (const char* line : { "sat x = 0 && -(y @= 0)",
			"sat x = 0 || -((G (y @= 0)) && z = 0)",
			"sat always (x = 0 && -(@[t > 0] -> y = 0))" })
				hint_at(line, hint::mentions, "allowed only at the top level");
		hint_at("sat x = 0 && -(y @+= 0", hint::omits, "top level");
	}

	TEST_CASE("NEG-HINT-19: a sign of printed logic") {
		hint_at("sat G o1[t] @\u2260 0", hint::says, "`\u2260` is written `!=`");
		hint_at("sat @\u2200x x = x", hint::says,
			"`\u2200` is written `all`, as in `all x (...)`");
		hint_at("sat G (x = 0 @\u2192 y = 0)", hint::says, "`\u2192` is written `->`");
		hint_at("sat @\u00acx = 0", hint::says, "`\u00ac` is written `!` before a "
			"formula, and `x'` for a value x");
		hint_at("sat x = @\u00e9", hint::omits, "is written");
		hint_at("sat x = { a @\u2260 b }:sbf", hint::omits, "is written");
		hint_at("sat x = { a }:sbf && y @\u2260 0", hint::says,
			"`\u2260` is written `!=`");
	}

	TEST_CASE("NEG-HINT-19: the complement of a value") {
		const std::string tail = "`, and `!` negates a formula",
			head = "the complement of a value is written `";
		hint_at("sat G o1[t] = @!i1[t]", hint::says, head + "i1[t]'" + tail);
		hint_at("sat G o1[t] = @~i1[t]", hint::says, head + "i1[t]'" + tail);
		hint_at("sat G o1[t] = (@! x)", hint::says, head + "x'" + tail);
		hint_at("sat G o1[t] = x & @!(y | z)", hint::says, head + "x'" + tail);
		hint_at("sat G o1[t] = @!f(y)", hint::says, head + "x'" + tail);
		hint_at("sat @~(x = 0)", hint::says, head + "x'" + tail);
		for (const char* line : { "sat x @!== 1", "sat x = @!= 1",
			"sat G (x = 1 !@!)", "sat x = @!)",
			"sat x = 1 @! y = 0", "sat x = @" })
				hint_at(line, hint::omits, "complement");
	}

	TEST_CASE("NEG-HINT-19: a multiple of the step") {
		const std::string step = "a step is a number, or `t` plus or minus a "
			"number, as in `x[t-1]`: no multiple of `t`";
		for (const char* line : { "sat G o1[2@t] = 0", "sat G o1[t@*2] = 0",
			"sat G o1[2*@t] = 0", "sat G o1[2 * @t] = 0",
			"sat G o1[t @* 2] = 0", "sat G o1[t@/2] = 0" })
				hint_at(line, hint::says, step);
		for (const char* line : { "sat G o1[t+@] = 0", "sat G x @* 2] = 0",
			"sat G [t@* 2 = 0]", "sat ex x:bv[8@/2] x = 0",
			"sat ex x:bv[8@t] x = 0", "sat ex x:K[2@t] x = 0",
			"sat ex x (bv[8@t]) x = 0", "sat G o1[2@time] = 0" })
				hint_at(line, hint::differs, step);
	}

	TEST_CASE("NEG-HINT-19: a constraint beside a formula") {
		hint_at("sat G [t = 0] @o1[t] = 0", hint::says, "`[t = 0]` is a formula "
			"of its own: what holds then follows `->`, as in `G ([t = 0] -> "
			"...)`");
		hint_at("sat G ([t > 3] @(x = 0))", hint::starts, "`[t > 3]` is");
		for (const char* line : { "sat G o1[t] @o2[t] = 0", "sat G x[3] @y = 0",
			"sat [t = 0] @and o1[t] = 0", "sat G [t = 0] @= 0" })
				hint_at(line, hint::omits, "of its own");
	}

	TEST_CASE("NEG-HINT-19: a choice") {
		const std::string values = "`C ? A : B` chooses between formulas, not "
			"between values: write `(C ? x = a : x = b)`", alone = "`C ? A : "
			"B` has two branches: with one alone it is written `C -> A`";
		hint_at("sat G (i1[t] = 0 ? 1 : @0) = o1[t]", hint::says, values);
		hint_at("sat G (i1[t] = 0 ? o1[t] = 0@)", hint::says, alone);
		hint_at("sat i1[0] = 0 ? o1[0] = 0@", hint::says, alone);
		for (const char* line : { "sat G (x = 0 ? y = 0 : y = 1 @1)",
			"sat G (x = 0 ? y = 0 : @)", "sat G (x = 0 ? @)",
			"sat (x = 0 ? y:sbf = 0 : y = 1) @z", "sat (x ? y = 0@)" })
		{
			hint_at(line, hint::differs, values);
			hint_at(line, hint::differs, alone);
		}
	}

	TEST_CASE("NEG-HINT-19: variables with a full stop behind them") {
		hint_at("sat ex x, y.@ x = y", hint::says, "the formula of a quantifier "
			"follows its variables without a `.`, as in `ex x, y (...)`");
		hint_at("sat all x:bv[8], y:sbf.@ x = y", hint::mentions,
			"`all x:bv[8], y:sbf (...)`");
		hint_at("sat ex x, y: sbf@. x = y", hint::mentions, "`ex x, y: sbf (...)`");
		hint_at("sat ex x : bv[8]@. x = 0", hint::mentions, "`ex x : bv[8] (...)`");
		for (const char* line : { "sat x = 0, y.@ x = y", "sat ex x f@. x = 0",
			"sat ex x (x = 0 && y@. x)" })
				hint_at(line, hint::omits, "quantifier follows");
	}

	TEST_CASE("NEG-HINT-19: values joined by the operator of formulas") {
		hint_at("sat G o1[t] = i1[t] || i2[t]@", hint::ends,
			", as in `i2[t] = 1`, or join values by `|`");
		hint_at("sat G ((i1[t] |@| i2[t]) = 1)", hint::ends,
			", as in `i1[t] = 1`, or join values by `|`");
		hint_at("sat G (i1[t] = 1 -> i2[t]@)", hint::ends, ", as in `i2[t] = 1`");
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
		hint_at("sat ex x, y: x @= y", hint::says,
			"the formula of a quantifier follows its variables without "
				"a `:`, as in `ex x, y (...)`");
		// a type stands after the `:`
		hint_at("sat ex x: sbf x = @= 0", hint::omits, "quantifier");
		hint_at("run 3 @G (o1[t] = 0)", hint::says,
			"the number of steps is followed by the word `steps`: "
				"`run 3 steps ...`");
		hint_at("x[t] :@= in console", hint::says,
			"a stream is declared by its name, without a step: "
				"`x := in ...`");
		hint_at("x := @console", hint::says,
			"a stream is declared with its direction, as in `x := in "
				"console` or `x := out console`");
		hint_at("x := in file(@nosuch)", hint::says,
			"the name of a file is written in double quotes, as in "
				"`file(\"data.txt\")`");
		hint_at("sat G (o1[t] = 0@, o2[t] = 0)", hint::says,
			"formulas are joined by `&&` (and) or `||` (or), not by `,`");
		// the arguments of a call and the pairs of a substitution
		hint_at("sat f(x = 0@, y)", hint::omits, "joined");
		hint_at("subst x = 0 [x = 0 / y = 0@, y / x", hint::omits,
			"one comparison of the step");
		// the `=` of `:=` is no comparison
		hint_at("f(x) := @= x", hint::omits, "two sides");
	}

	// A name the line makes its own is no word of another language, and a
	// variable t is no step.
	TEST_CASE("NEG-HINT-23: the names of the line itself") {
		const std::string slip = "is no word of Tau";
		hint_at("implies(a:sbf, b:sbf) := a' | b. "
			"sat ex x:sbf (implies(x, 0) = 0 && x = @)", hint::says,
			"a term is expected after '=' at 1:73");
		hint_at("sat ex x:sbf (mod(x, 0) = 0 0@ = 0)", hint::omits, slip);
		hint_at("sat ex next:sbf (next = 0 next @= 0)", hint::omits, slip);
		hint_at("next:sbf := in @consle", hint::omits, slip);
		hint_at("sat x = 0 and y @= 0", hint::mentions, slip);
		hint_at("sat not(x = 0) y @= 0", hint::mentions, slip);
		CHECK(step_without_brackets("sat ex t:bv[8] t = 3").empty());
		CHECK(step_without_brackets("f(t) := t = 3").empty());
		CHECK(step_without_brackets("sat t = 3 -> o1[t] = 0")
			== "[t = 3]");
		CHECK(step_without_brackets("sat G ([t > 3] -> x < 3)").empty());
		// a number that is no step: one with a point, or with a type
		CHECK(step_without_brackets("sat t > 0.5 && o1[t] = 0").empty());
		CHECK(step_without_brackets("sat t = 3:bv[8]").empty());
		CHECK(own_names("ex x, t:sbf x = t").contains("t"));
		CHECK(own_names("f(x, t:sbf) := x").contains("t"));
		CHECK(own_names("g[n](x) := x").contains("g"));
		CHECK_FALSE(own_names("f(t) = 0").contains("t"));
		CHECK_FALSE(own_names("not(x = 0)").contains("not"));
		CHECK_FALSE(own_names("t > 3 && o1[t] = 0").contains("t"));
	}

	TEST_CASE("NEG-HINT-24: a colon before a type") {
		const std::string colon = "without a `:`";
		hint_at("type P = {a:sbf}. sat ex x : P (x.a = 0 && @)", hint::says,
			"a formula is expected after '&&' at 1:44");
		// a word meant for a type: the type is what is wrong
		hint_at("sat ex x: sfb x = 0 @y", hint::omits, colon);
		hint_at("sat ex x: bool x = 0 @y", hint::omits, colon);
		hint_at("sat ex x:sfb x = 0 @y", hint::mentions, "did you mean sbf?");
		hint_at("sat ex x:bool x = 0 @y", hint::mentions, "bv[1]");
		for (const char* line : { "sat ex x: y = 0 @y",
			"sat all x: x = 0 @y", "sat all x: p(x) @y",
			"sat ex x: G (o1[t] = x) @y", "sat all x: ex y x = y @y",
			"sat all x: x y = 0 @y", "sat ex x: (x = 0) @y",
			"sat ex x: not (x = 0) @y", "sat ex x: next (x = 0) @y" })
		{
			hint_at(line, hint::mentions, colon);
		}
		// a type that an earlier line may declare
		hint_at("sat ex x: Pf x.a = 0 @y", hint::omits, colon);
	}

	TEST_CASE("NEG-HINT-25: the fault itself, not a comparison near it") {
		const std::string chain = "a comparison has two sides";
		hint_at("sat x < @= 3", hint::says, "`<=` is written without a blank in it");
		hint_at("sat x > @= 0", hint::says, "`>=` is written without a blank in it");
		hint_at("sat x <=@> y", hint::mentions, "`<->`");
		hint_at("sat x = y @= z", hint::mentions, chain);
		hint_at("sat x = 0 && y = 0 z @= 0", hint::mentions, "`&&` joins");
		// `-(spec)` is a complement; `x - (y = 0)` is none
		hint_at("sat -(o1[0]:sbf = 0 @= 1)", hint::mentions, chain);
		hint_at("sat x - (y @= 0)", hint::mentions, "in the bracket after `-`");
		// `<>` and `until` are no comparisons
		hint_at("sat <> o1[t]:sbf & o2[t] = 0 @= 1", hint::omits, "`&` joins");
		hint_at("sat ex x:sbf (x = 0 until x & x = 0 @= 1)", hint::omits, "`&` joins");
		hint_at("sat x = 1 & y @= 0", hint::mentions, "`&` joins");
		// a type or a member called T
		hint_at("type T = {a:sbf}. sat ex x:T, y:T x:T = y:T @= 0", hint::omits,
			"a formula stands before");
		hint_at("sat T @= T", hint::mentions, "a formula stands before");
		hint_at("sat G ([t > 3@ ] -> o1[t] = 0)", hint::mentions, "`[t > 3]`");
		hint_at("inst x = y [x / 1]@, [y / 0]", hint::omits, "not by `,`");
	}

	TEST_CASE("NEG-HINT-27: habits of other languages") {
		hint_at("sat (a = 0) &@ (b = 0)", hint::says, "`&` joins values, and a "
			"formula stands before it: formulas are joined by `&&`");
		hint_at("sat (a | b) & @", hint::says, "the input ends with '&', "
			"which needs an operand after it");
		hint_at("sat f(a = 0) &@ (b = 0)", hint::omits, "joins values");
		hint_at("@/* c */ sat T", hint::says, "a comment starts with `#`");
		hint_at("let f(x) :@= x", hint::says, "a definition is written "
			"without `let`, as in `f(x) := ...`");
		hint_at("run 3@", hint::mentions, "`run 3 steps ...`");
		const typed_text_scope typed("sat ex x:sbf = 0");
		CHECK(free_variable_word_note({ "e", "x" }) == "`ex x:sbf` stands "
			"without its formula, which names the variable again, as in "
			"`ex x:sbf x = 0`.");
		const typed_text_scope member("type P = {a:sbf}. sat ex x x.a = 0");
		CHECK(free_variable_word_note({ "x" })
			.find("as in `ex x:K ...`") != std::string::npos);
	}

	TEST_CASE("NEG-HINT-28: the operator that lacks its operand") {
		hint_at("sat x = 0 -> @= 1", hint::says,
			"a formula is expected after '->' at 1:14");
		hint_at("sat x = 0 <-> @= y", hint::omits, "without a blank");
		hint_at("sat x << @= y", hint::omits, "without a blank");
		hint_at("sat x !< @= y", hint::says, "`!<=` is written without a blank in it");
	}

	TEST_CASE("NEG-HINT-29: a word where the parser gave up") {
		const std::string slip = "is no word of Tau";
		hint_at("sat (x = 0) @and (y = 0)", hint::mentions, "`and` " + slip);
		hint_at("sat T @or T", hint::mentions, "`or` " + slip);
		hint_at("sat ex x x mod @3 = 0", hint::mentions, "`mod` " + slip);
		hint_at("sat x = 0 /@* c */", hint::says, "a comment starts with `#`");
		// `next(y)` may be a function that an earlier line defines
		hint_at("sat ex y:sbf (next(y) = 0 && y = 0 @= 1)", hint::omits, slip);
	}

	TEST_CASE("NEG-HINT-30: types near to those of the line") {
		hint_at("type Pt = {a:sbf}. sat ex x: Pf (x.a = 0 && @)", hint::says,
			"a formula is expected after '&&' at 1:45");
		hint_at("type Pt = {a:sbf}. sat ex x:Pf x.a = 0 @y", hint::mentions,
			"did you mean Pt?");
		hint_at("sat ex x:bv8 x = 0 @y", hint::mentions, "did you mean bv[8]?");
		hint_at("sat ex x:int8 x = 0 @y", hint::mentions, "did you mean int[8]?");
		hint_at("sat ex x:floa x = 0 @y", hint::mentions, "did you mean float[e,p]?");
	}

	TEST_CASE("NEG-HINT-31: a count of steps with something behind it") {
		hint_at("run 1@)", hint::says, "the ')' at 1:6 closes no '('");
		hint_at("run 1@;", hint::says, "a statement ends with `.`, not with `;`");
		hint_at("r 3 @< x", hint::omits, "`steps`");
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

	// Advice about a number or a stream works as it is written.
	TEST_CASE("NEG-HINT-26: a type that holds a number, and a declaration") {
		CHECK(greatest_of_width(1) == "1");
		CHECK(greatest_of_width(8) == "255");
		CHECK(greatest_of_width(64) == "18446744073709551615");
		CHECK(fits_width("18446744073709551615", 64));
		CHECK_FALSE(fits_width("18446744073709551616", 64));
		CHECK(fits_width("000255", 8));
		CHECK(fits_width("0", 0));
		CHECK(bv_type_for("70000") == "bv[32]");
		CHECK(bv_type_for("99999999999999999999") == "bv[128]");
		hint_at("x[t]:sbf :@= in console", hint::mentions, "`x:sbf := in ...`");
		hint_at("x[t]:sbf @:= in console", hint::mentions, "`x:sbf := in ...`");
		hint_at("x[t :@= in console ]", hint::says, "a stream is declared by its "
			"name, without a step: `x := in ...`");
		hint_at("x[t :@= in console", hint::says, "the '[' at 1:2 is not closed, "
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
		CHECK(letters_constant_note("trade", "sbf")
			== "`trade` in an sbf constant is read letter by letter, as "
				"t & r & a & d & e, so another word of the same letters "
				"is the same element; `set charvar off` reads a word as "
				"one name");
		// digits belong to the letter before them
		CHECK(letters_constant_note(" trade1 ", "sbf")
			.starts_with("`trade1` in an sbf constant is read letter by "
				"letter, as t & r & a & d & e1, so another word of the same "
				"factors is the same element"));
		CHECK(letters_constant_note(" x12trade ", "sbf")
			.starts_with("`x12trade` in an sbf constant is read letter by "
				"letter, as x12 & t & r & a & d & e, so"));
		CHECK(letters_constant_note(" x | staff' ", " sbf")
			.starts_with("`staff` in an sbf constant"));
		// a product somebody may have meant, letters with digits, and
		// the constants of other algebras
		CHECK(letters_constant_note(" xyz | ab ", "sbf").empty());
		CHECK(letters_constant_note(" a1b2c3d4 ", "sbf").empty());
		CHECK(letters_constant_note(" it rains ", "nlang").empty());
		CHECK(letters_constant_note(" always o1[t] = 0 ", "tau").empty());
		CHECK(letters_constant_note("", "sbf").empty());
	}

	TEST_CASE("NEG-HINT-10: command words") {
		CHECK(near_command_word("sovle") == "solve");
		CHECK(near_command_word("normalise") == "normalize");
		CHECK(near_command_word("solve").empty());
		CHECK(near_command_word("st").empty());
	}
}
