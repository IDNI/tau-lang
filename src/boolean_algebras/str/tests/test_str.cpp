// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The values of the type str: reading, printing, their order, the string
// invented when a program must have a new one, and the sets under them.

#include <algorithm>
#include <random>
#include <set>

#include "test_init.h"
#include "test_tau_helpers.h"
#include "tau_brace_body.h"

using namespace idni::tau_lang;

namespace {

std::string bytes(std::initializer_list<int> bs) {
	std::string s;
	for (int b : bs) s += static_cast<char>(b);
	return s;
}

// The string `src` denotes, or "refused: " and the reason.
std::string reading(std::string_view src) {
	auto r = str_read(src);
	return r.value ? *r.value : "refused: " + r.error;
}

bool refused(std::string_view src, std::string_view reason) {
	auto r = str_read(src);
	CAPTURE(r.error);
	return !r.value && r.error.find(reason) != std::string::npos;
}

} // namespace

TEST_SUITE("literals") {
	TEST_CASE("text stands for itself") {
		CHECK( reading("\"a\"") == "a" );
		CHECK( reading("  { \"two words\" } ") == "two words" );
		CHECK( reading("\"\"") == "" );
		CHECK( reading("\"}{ # /* always o1[t] = 0 */\"")
			== "}{ # /* always o1[t] = 0 */" );
		CHECK( reading("\"\xc3\xa9\xe2\x82\xac\"") == "\xc3\xa9\xe2\x82\xac" );
		CHECK( reading("\" a \"") == " a " );
	}
	TEST_CASE("a backslash is a backslash, a quote is written twice") {
		CHECK( reading("\"a\\n\"") == "a\\n" );
		CHECK( reading("\"\\\"") == "\\" );
		CHECK( reading("\"say \"\"no\"\"\"") == "say \"no\"" );
		CHECK( reading("\"\"\"\"") == "\"" );
	}
	TEST_CASE("bytes in hexadecimal") {
		CHECK( reading("#x") == "" );
		CHECK( reading("#x00fF") == bytes({ 0, 255 }) );
		CHECK( reading("{ #x61 }") == "a" );
	}
	TEST_CASE("what is no literal, with the reason") {
		CHECK( refused("", "write \"\" for the empty string") );
		CHECK( refused("{ }", "write \"\" for the empty string") );
		CHECK( refused("abc", "write { \"abc\" }:str") );
		CHECK( refused("abc", "or <:abc>:str") );
		CHECK( refused("two words", "write { \"two words\" }:str") );
		CHECK_FALSE( refused("two words", "<:") );
		CHECK( refused("\"a", "closing quote") );
		CHECK( refused("\"\"\"", "closing quote") );
		CHECK( refused("\"a\" b", "text after the closing quote") );
		CHECK( refused("\"a\nb\"", "#x610a62") );
		CHECK( refused("\"\xff\"", "#xff") );
		CHECK( refused("#x0", "two hexadecimal digits") );
		CHECK( refused("#x0g", "two hexadecimal digits") );
		CHECK( refused("#61", "two hexadecimal digits") );
		CHECK( refused("{ \"a\"", "closing brace") );
	}
	TEST_CASE("printed as text when it is text, else as bytes") {
		CHECK( str_literal("") == "\"\"" );
		CHECK( str_literal("a \"b\"") == "\"a \"\"b\"\"\"" );
		CHECK( str_literal("\xc3\xa9") == "\"\xc3\xa9\"" );
		CHECK( str_literal("a\n") == "#x610a" );
		CHECK( str_literal(bytes({ 0 })) == "#x00" );
		// an unfinished character, a surrogate, a longer spelling than
		// needed, a control character of two bytes, past the last character
		for (auto s : { bytes({ 0xc3 }), bytes({ 0xed, 0xa0, 0x80 }),
			bytes({ 0xc0, 0x80 }), bytes({ 0xc2, 0x85 }),
			bytes({ 0xf4, 0x90, 0x80, 0x80 }) })
				CHECK( str_literal(s).starts_with("#x") );
	}
	TEST_CASE("what is printed reads back") {
		std::vector<std::string> all{ "" };
		for (int a = 0; a < 256; ++a) {
			all.push_back(bytes({ a }));
			for (int b = 0; b < 256; ++b) all.push_back(bytes({ a, b }));
		}
		std::mt19937 rng(1);
		const std::string some = "\"{}#x\\a \xc3\xa9\xe2\x82\xac\n";
		for (int i = 0; i < 20000; ++i) {
			std::string s;
			for (size_t n = rng() % 9; n--; ) s += some[rng() % some.size()];
			all.push_back(s);
		}
		size_t wrong = 0;
		for (const auto& s : all) {
			const std::string l = str_literal(s);
			if (reading(l) != s || reading("{ " + l + " }") != s) ++wrong;
			if (l.find('\n') != std::string::npos) ++wrong;
		}
		CHECK( wrong == 0 );
	}
}

TEST_SUITE("strings in a generated program") {
	TEST_CASE("the text of a string is printable ASCII and reads back") {
		for (const std::string& x : { std::string(), std::string("a \"b\" \\ ?\?/"),
			std::string("\xc3\xa9"), std::string("a\n"), bytes({ 0, 255 }) })
		{
			const auto text = str_codegen_constant_text(str_ba::of(x));
			REQUIRE( text.has_value() );
			CHECK( std::ranges::all_of(*text,
				[](char c) { return c >= ' ' && c <= '~'; }) );
			const auto back = str_codegen_constant(*text);
			REQUIRE( back.has_value() );
			CHECK( *back == str_ba::of(x) );
		}
		CHECK_FALSE( str_codegen_constant_text(str_ba::constant(true)).has_value() );
		CHECK_FALSE( str_codegen_constant("a").has_value() );
	}
}

TEST_SUITE("invented strings") {
	TEST_CASE("shorter strings first, then byte by byte") {
		CHECK( str_order("", "a") < 0 );
		CHECK( str_order("b", "aa") < 0 );
		CHECK( str_order("ab", "b") > 0 );
		CHECK( str_order("a", "\xff") < 0 );
		CHECK( str_order("a", "a") == 0 );
	}
	TEST_CASE("the next string") {
		CHECK( str_next("") == bytes({ 0 }) );
		CHECK( str_next(bytes({ 0 })) == bytes({ 1 }) );
		CHECK( str_next(bytes({ 255 })) == bytes({ 0, 0 }) );
		CHECK( str_next(bytes({ 'a', 255 })) == bytes({ 'b', 0 }) );
	}
	TEST_CASE("the least string outside a finite set") {
		CHECK( str_fresh({}) == "" );
		CHECK( str_fresh({ "a", "b" }) == "" );
		CHECK( str_fresh({ "" }) == bytes({ 0 }) );
		CHECK( str_fresh({ "", bytes({ 1 }), bytes({ 0 }), "" })
			== bytes({ 2 }) );
		CHECK( str_of_end(false) == "" );
		CHECK( str_of_end(true) == bytes({ 0 }) );
	}
}

TEST_SUITE("sets of strings") {
	// membership, by the definition of the representation
	bool in(const std::string& s, const str_ba& x) {
		return (std::ranges::find(x.strings, s) != x.strings.end())
			!= x.cofinite;
	}
	TEST_CASE("the operations are those of the sets") {
		const std::vector<std::string> some{ "", "a", "b", "ab" };
		std::vector<str_ba> sets;
		for (size_t m = 0; m < 16; ++m)
			for (bool cofinite : { false, true }) {
				str_ba x{ {}, cofinite };
				for (size_t i = 0; i < 4; ++i)
					if (m >> i & 1) x.strings.push_back(some[i]);
				std::ranges::sort(x.strings, str_less{});
				sets.push_back(x);
			}
		std::vector<std::string> points = some;
		points.push_back("in none of them");
		size_t wrong = 0;
		for (const auto& x : sets) for (const auto& y : sets) {
			bool same = true;
			for (const auto& s : points) {
				const bool a = in(s, x), b = in(s, y);
				same = same && a == b;
				wrong += in(s, x & y) != (a && b);
				wrong += in(s, x | y) != (a || b);
				wrong += in(s, x ^ y) != (a != b);
				wrong += in(s, ~x) == a;
			}
			wrong += (x == y) != same;
			wrong += ((x <=> y) == 0) != same;
			wrong += same && str_hash(x) != str_hash(y);
		}
		CHECK( wrong == 0 );
	}
	TEST_CASE("a value is a set of one string") {
		CHECK( tau_constant_is_value(str_ba::of("a")) );
		CHECK_FALSE( tau_constant_is_value(str_ba::constant(false)) );
		CHECK_FALSE( tau_constant_is_value(str_ba::constant(true)) );
		CHECK_FALSE( tau_constant_is_value(
			str_ba::of("a") | str_ba::of("b")) );
		CHECK_FALSE( tau_constant_is_value(~str_ba::of("a")) );
	}
}

TEST_SUITE("the braces around a constant") {
	TEST_CASE("a quoted text they begin with is one piece") {
		auto closes = [](const std::string& s) {
			return brace_group_end(s, 0) == s.size(); };
		CHECK( closes("{ \"a}b\" }") );
		CHECK( closes("{\"{\"}") );
		CHECK( closes("{ \"a\"\"}\" }") );
		CHECK( closes("{ always o1[t]:str = { \"}\" }:str }") );
		CHECK( closes("{ {\"}\"}:str = { \"{\" }:str }") );
	}
	TEST_CASE("any other quote is a character") {
		const std::string two = "{ 5\" pipe }:nlang | { 6\" pipe }:nlang";
		CHECK( brace_group_end(two, 0) == two.find('}') + 1 );
		const std::string both = "{ say \"} and \"{ }";
		CHECK( brace_group_end(both, 0) == both.find('}') + 1 );
		// the quoted text ends on its line
		const std::string line = "{ \"a\n}\" }";
		CHECK( brace_group_end(line, 0) == line.find('}') + 1 );
		CHECK( brace_group_end("{ \"}\"", 0) == std::string::npos );
	}
	TEST_CASE("where a quoted text ends") {
		auto text = [](const std::string& s) {
			return s.substr(0, quoted_text_end(s, 0)); };
		CHECK( text(" \"a\" b") == " \"a\"" );
		CHECK( text("\"a\"\"b\" c\"") == "\"a\"\"b\"" );
		CHECK( text("\"a\tb\"") == "\"a\tb\"" );
		CHECK( text(" a \"b\"") == "" );
		for (const char* open : { "", " ", "\"", "\"a", "\"a\nb\"",
			"\"a\rb\"", "\"a\fb\"", "\"a\x7f\"" })
		{
			CAPTURE(open);
			CHECK( text(open) == "" );
		}
	}
}

TEST_SUITE("generated code") {
	// The C++ literal read back by the rules of C++: three octal digits a
	// character, and the length beside it.
	TEST_CASE("no byte of a string leaves its C++ literal") {
		std::string all;
		for (int b = 0; b < 256; ++b) all += static_cast<char>(b);
		for (const std::string& s : { std::string(), std::string("?" "?/\"\\"),
			std::string("*/ #include"), all })
		{
			const std::string code = str_cpp_literal(s);
			const std::string open = "::std::string(\"";
			REQUIRE( code.starts_with(open) );
			std::string back;
			size_t i = open.size();
			for (; code[i] == '\\'; i += 4)
				back += static_cast<char>((code[i + 1] - '0') * 64
					+ (code[i + 2] - '0') * 8 + (code[i + 3] - '0'));
			CHECK( back == s );
			CHECK( code.substr(i)
				== "\", " + std::to_string(s.size()) + ")" );
		}
	}
}
