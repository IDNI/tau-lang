// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The marking of declared stream names that start like an operator
// (src/declared_names.h): which words are marked, that every position stays, and
// that the text comes back.

#include "test_init.h"
#include "declared_names.h"

using namespace idni::tau_lang;

namespace {

// @p text marked, with ^ before each letter that has a mark.
std::string shown(const std::string& text, const declared_name_set& before = {}) {
	const std::string m = mark_declared_names(text,
		[&](std::string_view n) { return before.contains(n); });
	REQUIRE( m.size() == text.size() );
	CHECK( unmarked(m) == text );
	std::string out;
	for (size_t i = 0; i < m.size(); ++i) {
		if (m[i] != text[i]) out += '^';
		out += text[i];
	}
	return out;
}

} // namespace

TEST_CASE("a declared name that starts like an operator is marked") {
	CHECK( shown("G Hot[t] = 1", { "Hot" }) == "G ^Hot[t] = 1" );
	CHECK( shown("GHot[t] = 1", { "Hot" }) == "G^Hot[t] = 1" );
	CHECK( shown("GFHot[t-1] = Hot[0]", { "Hot" }) == "GF^Hot[t-1] = ^Hot[0]" );
	CHECK( shown("G alwaysOn[t] = 1", { "alwaysOn" }) == "G ^alwaysOn[t] = 1" );
	CHECK( shown("Ghot[t] = 1", { "Ghot", "hot" }) == "^Ghot[t] = 1" );
}

TEST_CASE("no other text is marked") {
	for (const char* s : { "G Hot[t] = 1", "G H ot[t] = 1", "Glamp[t] = 1", "x[",
		"[", ":= in", "", "f(x) := inner(x). Hot[t]" })
			CHECK( shown(s, { "lamp", "x", "ot" }) == s );
	CHECK( shown("G H ot[t] = 1", { "Hot" }) == "G H ot[t] = 1" );
}

TEST_CASE("the names the text declares itself") {
	CHECK( shown("Hot:sbf := out console.\nG Hot[t] = 1")
		== "Hot:sbf := out console.\nG ^Hot[t] = 1" );
	CHECK( shown("a := in console. Sink:tau := out file(\"x\"). F Sink[t] = 1")
		== "a := in console. Sink:tau := out file(\"x\"). F ^Sink[t] = 1" );
	CHECK( declared_names_in("a:bv[8] := in console.\n  Hot := out console. "
		"p(x) := x = 0. inner := y")
		== declared_name_set{ "a", "Hot" } );
	// also where a command stands before the declaration
	CHECK( declared_names_in("run 2 steps Hot:bv[8] := out console. G Hot[t] = 1")
		== declared_name_set{ "Hot" } );
	CHECK( shown("G Hot[t] = 1. Hot:sbf := out console")
		== "G ^Hot[t] = 1. Hot:sbf := out console" );
}

TEST_CASE("a stream named by an operator letter, beside a time constraint") {
	CHECK( shown("G G[t] = 1 && G[t > 0] -> x = 1", { "G" })
		== "G ^G[t] = 1 && G[t > 0] -> x = 1" );
}

namespace {

// @p text marked for the definitions of @p before beside those it states.
std::string called(const std::string& text, const std::string& before = "") {
	names_before names;
	names.add(before);
	const std::string m = mark_names(text,
		[](std::string_view) { return false; }, names);
	REQUIRE( m.size() == text.size() );
	CHECK( unmarked(m) == text );
	std::string out;
	for (size_t i = 0; i < m.size(); ++i) {
		if (m[i] != text[i]) out += '^';
		out += text[i];
	}
	return out;
}

} // namespace

TEST_CASE("a definition with the name of a builtin value is what its call means") {
	CHECK( called("abs(x) := x = 0. abs(0) && T")
		== "^abs(x) := x = 0. ^abs(0) && T" );
	CHECK( called("sat abs({2}:bv[8]) && T", "abs(x:bv[8]) := x < {3}:bv[8].")
		== "sat ^abs({2}:bv[8]) && T" );
	CHECK( called("abs(x:bv[8]):bv[8] := x. abs((y)) + sqrt(y)")
		== "^abs(x:bv[8]):bv[8] := x. ^abs((y)) + sqrt(y)" );
	CHECK( called("rem[0](x, y) := x. rem[n](x, y) := y. rem(f(a, b), {1, 2})")
		== "^rem[0](x, y) := x. ^rem[n](x, y) := y. ^rem(f(a, b), {1, 2})" );
}

TEST_CASE("the number of arguments does not count, the name does") {
	for (const char* s : { "abs(x)", "abs(x, y) + xabs(x)", "abs()", "abs(",
		"n abs(x)\nlamp := out console" }) CHECK( called(s, "") == s );
	CHECK( called("abs(x, y) := x. abs(x)") == "^abs(x, y) := x. ^abs(x)" );
	CHECK( called("absolute(x) := x. abs(x)") == "absolute(x) := x. abs(x)" );
	CHECK( called("abs(x) = y:bv[8]. k(x) := x") == "abs(x) = y:bv[8]. k(x) := x" );
}

TEST_CASE("neither the text of a constant nor a comment is marked") {
	CHECK( shown("{ G Hot[t] = 1 }:tau != 0 && G Hot[t] = 1", { "Hot" })
		== "{ G Hot[t] = 1 }:tau != 0 && G ^Hot[t] = 1" );
	CHECK( shown("# {\nG Hot[t] = 1 # Hot[t] }", { "Hot" })
		== "# {\nG ^Hot[t] = 1 # Hot[t] }" );
	CHECK( shown("{ { a } Hot[t] } Hot[t]", { "Hot" })
		== "{ { a } Hot[t] } ^Hot[t]" );
	CHECK( shown("{ Hot[t]", { "Hot" }) == "{ ^Hot[t]" );
	CHECK( called("abs({2}:bv[8]) = { abs(x) }:tau", "abs(x) := x.")
		== "^abs({2}:bv[8]) = { abs(x) }:tau" );
	CHECK( called("# abs(x) := x\nabs(y)") == "# abs(x) := x\nabs(y)" );
}

TEST_CASE("an escaped quote does not end a file name") {
	CHECK( shown("a := in file(\"a\\\"b.in\"). Hot:sbf := out console. G Hot[t] = 1")
		== "a := in file(\"a\\\"b.in\"). Hot:sbf := out console. G ^Hot[t] = 1" );
	CHECK( declared_names_in("a := in file(\"a\\\"b.in\"). Hot := out console")
		== declared_name_set{ "a", "Hot" } );
	CHECK( shown("a := in file(\"\\\" Hot[t]\"). G Hot[t] = 1", { "Hot" })
		== "a := in file(\"\\\" Hot[t]\"). G ^Hot[t] = 1" );
	// an escaped backslash escapes no quote
	CHECK( shown("a := in file(\"b\\\\\"). G Hot[t] = 1", { "Hot" })
		== "a := in file(\"b\\\\\"). G ^Hot[t] = 1" );
	// a backslash at the end of the text
	CHECK( shown("Hot[t] \"\\", { "Hot" }) == "^Hot[t] \"\\" );
}

TEST_CASE("a character that is a mark is none in the text itself") {
	const std::string m = mark_declared_names("G \x03ot[t] = 1",
		[](std::string_view) { return true; });
	CHECK( m == "G \x7fot[t] = 1" );
	CHECK( unmarked(m).find("Hot") == std::string::npos );
}

TEST_CASE("a syntax error quotes what was typed, not its mark") {
	// as the parser reports the marked text
	CHECK( unmarked_error("Syntax Error: Unexpected '\\x7f' at 1:2 (2): X\x7f",
		"X\x16 = 0", 1)
		== "Syntax Error: Unexpected '\\x16' at 1:2 (2): X\x16" );
	CHECK( unmarked_error("Syntax Error: Unexpected '\\x7f' at 1:2 (2): X\x7f",
		"X\x07 = 0", 1)
		== "Syntax Error: Unexpected '\\a' at 1:2 (2): X\x07" );
	CHECK( unmarked_error("Syntax Error: Unexpected '\\x1c' at 1:8 (8): x = 0 0\x1c",
		"x = 0 0.5", 7)
		== "Syntax Error: Unexpected '.' at 1:8 (8): x = 0 0." );
	CHECK( unmarked_error("Syntax Error: Unexpected '\\a' at 1:1 (1): \x07",
		"U1[t] = 0", 0) == "Syntax Error: Unexpected 'U' at 1:1 (1): U" );
	// what no mark is about stays
	CHECK( unmarked_error("Syntax Error: Unexpected '=' at 1:3 (3): x =",
		"x == 0", 2) == "Syntax Error: Unexpected '=' at 1:3 (3): x =" );
	CHECK( unmarked_error("Syntax Error: Unexpected end of file at 1:3 (3): x =",
		"x =", 3) == "Syntax Error: Unexpected end of file at 1:3 (3): x =" );
}

TEST_CASE("a definition whose name starts like an operator") {
	CHECK( called("Fun(x) := x'. Fun(1) = 0") == "^Fun(x) := x'. ^Fun(1) = 0" );
	CHECK( called("alwaysOn[0](x) := x. alwaysOn[n](x) := alwaysOn[n-1](x)")
		== "^alwaysOn[0](x) := x. ^alwaysOn[n](x) := ^alwaysOn[n-1](x)" );
	// a tuple stands for as many arguments as it has members
	CHECK( called("Go(p) = 0", "Go(p:P):sbf := p.a.") == "^Go(p) = 0" );
	CHECK( called("Fun(1) = 0", "Fun(x, y) := x. un(x) := x.") == "^Fun(1) = 0" );
	for (const char* s : { "G(x = 0)", "F un(1) = 0" })
		CHECK( called(s, "Fun(x, y) := x. un(x) := x.") == s );
	CHECK( called("G(p(x)) && F(x = 0)", "G1(x) := x.") == "G(p(x)) && F(x = 0)" );
}

TEST_CASE("whether a definition calls a name") {
	CHECK( definition_calls("f(x) := abs(x) + 1", "abs", 1) );
	CHECK( definition_calls("abs(x) := abs(x)", "abs", 1) );
	CHECK( !definition_calls("abs(x) := x", "abs", 1) );
	CHECK( !definition_calls("f(x) := abs(x, x)", "abs", 1) );
	CHECK( !definition_calls("f(x) := xabs(x)", "abs", 1) );
	CHECK( !definition_calls("", "abs", 1) );
	// in a constant, at any depth, and with an index
	CHECK( definition_calls("g() := { G o1[t]:sbf = abs(0:sbf) }:tau", "abs", 1) );
	CHECK( definition_calls("g() := { { G abs(o1[t]) = 0 }:tau = 1 }:tau", "abs", 1) );
	CHECK( definition_calls("g(x) := Fun[2](x)", "Fun", 1) );
}

TEST_CASE("the names whose definition must be known before a call is read") {
	for (const char* s : { "abs", "bits", "Fun", "alwaysOn", "Ok" })
		CHECK( needs_definition_first(s) );
	for (const char* s : { "dim", "neg", "negate", "fun", "G", "always" })
		CHECK( !needs_definition_first(s) );
}

TEST_CASE("the point of a number") {
	auto points = [](const char* s) {
		std::string m = mark_names(s, [](std::string_view) { return false; }, {});
		CHECK( unmarked(m) == s );
		for (char& c : m) if (c == '\x1c') c = '^';
		return m;
	};
	CHECK( points("x = 0.5") == "x = 0^5" );
	CHECK( points("x = 10.25. y = 1.0.") == "x = 10^25. y = 1^0." );
	CHECK( points("f(x) := x < 0.5. f(2)") == "f(x) := x < 0^5. f(2)" );
	CHECK( points("1.2.3") == "1^2.3" );
	CHECK( points("set gc-growth-factor 1.1") == "set gc-growth-factor 1^1" );
	for (const char* s : { "T.1", "x5.1", "x = 0. 5 = y", "x = 5.", "x.a = 0",
		"{0.5}:f16", "a := in file(\"v1.2\").", "# 0.5", "x_1.5", ".5" })
		CHECK( points(s) == s );
}

TEST_CASE("the type keyword and the annotation of the type in a command") {
	auto command = [](const std::string& s) {
		std::string m = mark_names(s, [](std::string_view) { return false; },
			{}, true);
		CHECK( unmarked(m) == s );
		return m;
	};
	CHECK( command("sat type A = sbf. x:A = 0 ? T : F")
		== "sat \x1eype A = sbf. x\x1d" "A = 0 ? T : F" );
	for (const char* s : { "sat type = x. T", "n subtype A = sbf. T",
		"n { type A = sbf. T }:tau", "x := in file(\"type A = sbf. T\")",
		"sat T. # type A = sbf." })
		CHECK( command(s) == s );
}

TEST_CASE("the ':' of a type beside a conditional") {
	auto colons = [](const char* s) {
		names_before before;
		before.types = { "bv", "sbf", "f16" };
		std::string m = mark_names(s, [](std::string_view) { return false; },
			before);
		CHECK( unmarked(m) == s );
		for (char& c : m) if (c == '\x1d') c = '^';
		return m;
	};
	CHECK( colons("a = 0 ? r = {2}:bv[2] : r = 0:sbf")
		== "a = 0 ? r = {2}^bv[2] : r = 0^sbf" );
	CHECK( colons("x:f16 = 0?y=0:z=0") == "x^f16 = 0?y=0:z=0" );
	CHECK( colons("type A = bv[2]. x:A = 0 ? y = z:A : w = 0")
		== "type A = bv[2]. x^A = 0 ? y = z^A : w = 0" );
	for (const char* s : { "r = {2}:bv[2]", "a ? <b:sbf> = 0 : < c:sbf > = 0",
		"a ? b = 0 : bv[2] = 0", "a ? b = 0:bvs[2] = 0", "{ a ? b:sbf : c }:tau",
		"a # ? b:sbf", "a ? b = 0:A = 0", "atype A = 0 ? b:A : c" })
		CHECK( colons(s) == s );
	// a type that the text declares, before the conditional or after it
	CHECK( colons("type A = sbf. a = 0 ? y = z:A : b:sbf = 0")
		== "type A = sbf. a = 0 ? y = z^A : b^sbf = 0" );
	CHECK( colons("y:P = 0 ? a : b. type P of (Q) = {x:Q}. type Q = sbf")
		== "y^P = 0 ? a : b. type P of (Q) = {x:Q}. type Q = sbf" );
}

TEST_CASE("a variable that starts like an operator") {
	auto variables = [](const std::string& s) {
		const std::string m = mark_names(s,
			[](std::string_view) { return false; }, names_before{});
		REQUIRE( m.size() == s.size() );
		CHECK( unmarked(m) == s );
		std::string out;
		for (size_t i = 0; i < m.size(); ++i) {
			if (m[i] != s[i]) out += '^';
			out += s[i];
		}
		return out;
	};
	// a number right behind the operator
	CHECK( variables("G2 = x") == "^G2 = x" );
	CHECK( variables("historically12:bv[8] < x") == "^historically12:bv[8] < x" );
	CHECK( variables("GG2 = 1") == "G^G2 = 1" );
	CHECK( variables("alwaysG2' = 1") == "always^G2' = 1" );
	// an operator between two formulas as well: `(y = z S) U (2 = x)` is meant by
	// nobody who writes this
	CHECK( variables("y = z S U2 = x") == "y = z S ^U2 = x" );
	CHECK( variables("since2 = 1") == "^since2 = 1" );
	// behind another variable of one letter
	CHECK( variables("y = z S aU2 = x") == "y = z S a^U2 = x" );
	CHECK( variables("G2:bv[8] := out console. G2:bv[8] = x")
		== "G2:bv[8] := out console. ^G2:bv[8] = x" );
	CHECK( variables("a12b3G4 = x") == "a12b3^G4 = x" );
	// a declared stream, and types and constants beside a conditional
	for (const char* s : { "oG2:bv[8] := out console", "G2:sbf := out console",
		"iS3 : bf<sbf>[2->1] := in console", "GG2 := out console",
		"p: H2 := in console. a = 0 ? b = 0 : c = 0",
		"p : H2 := in console. a = 0 ? b = 0 : c = 0",
		"(<: G2> = 0) ? x = 0 : y = 0", "(<a : G2> = 0) ? x = 0 : y = 0" })
			CHECK( variables(s) == s );
	CHECK( variables("G2 # text\n = 1") == "^G2 # text\n = 1" );
	CHECK( variables("x & G2 = 0") == "x & ^G2 = 0" );
	CHECK( variables("a = 0 ? b = 0 : G2 = 1") == "a = 0 ? b = 0 : ^G2 = 1" );
	CHECK( variables("a = 0 ? b = 0: G2 = 1") == "a = 0 ? b = 0: ^G2 = 1" );
	// the grammar takes the mark for a letter of HO2
	CHECK( variables("x = HO2 & y") == "x = H^O2 & y" );
	// the pattern of a replacement, not a step or a time constraint
	CHECK( variables("G2 = x [G2 = x / T]") == "^G2 = x [^G2 = x / T]" );
	// a name that a quantifier binds
	CHECK( variables("ex Gun Gun = 1") == "ex ^Gun ^Gun = 1" );
	CHECK( variables("ex x:bv[8], Hash:bf<sbf>[2->1], Op GHash = x && Op = 1 && G un = 0")
		== "ex x:bv[8], ^Hash:bf<sbf>[2->1], ^Op G^Hash = x && ^Op = 1 && G un = 0" );
	CHECK( variables("ex f:bf<bf<sbf>[1->1]>[1->1], Op Op = 1")
		== "ex f:bf<bf<sbf>[1->1]>[1->1], ^Op ^Op = 1" );
	CHECK( variables("fex Gun:sbf (Gun x)") == "fex ^Gun:sbf (^Gun x)" );
	CHECK( variables("ex G1 G1 = 0") == "ex ^G1 ^G1 = 0" );
	// neither, or a name of another kind
	for (const char* s : { "G 2 = x", "G1 = 0", "G0 = 0", "F2 = 1", "since 2 = 1",
		"G2x = 1", "G2 x = 1", "Go2 = 1", "Gun = 1", "ex Foo Foo = 1",
		"x:G2 = 1", "x :G2 = 1", "<:G2> = 1", "type G2 = x", "[G2 > 0]",
		"G2[t] = 1", "G2(0) = 1", "x.G2 = 1", "a := in file(\"G2=1\")",
		"# G2 = 1", "{ G2 = 1 }:tau", "ex x Gun = x" })
			CHECK( variables(s) == s );
}

TEST_CASE("nested calls close once each, with only their own commas") {
	const size_t depth = 10000;
	const std::string prefix = "i1:bv[3] := in console. sat ";
	std::string line = prefix;
	for (size_t i = 0; i < depth; ++i) line += "abs(";
	line += "Fun[2]((x,y),{2}:bv[3])";
	line.append(depth, ')');
	const declared_names_detail::outside_constants source(line);
	size_t remaining = depth + 1;
	bool in_order = true;
	declared_names_detail::named_calls(source.text, needs_definition_first,
		[&](size_t at, std::string_view, size_t parts, bool head) {
			// The indexed call finishes first, then each unary abs.
			if (!remaining) { in_order = false; return; }
			--remaining;
			if (head || parts != (remaining == depth ? 2u : 1u)
				|| at != prefix.size() + 4 * remaining) in_order = false;
		});
	CHECK(in_order);
	CHECK(remaining == 0);
}
