// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// typed_line_note.h and the notes of parse_error_hint.h on a text alone: pure
// functions of the text, so no NodeType or BA setup is needed here.

#include "test_init.h"
#include "typed_line_note.h"

using namespace idni::tau_lang;

namespace {

bool holds(const std::string& text, std::string_view part) {
	return text.find(part) != std::string::npos;
}

// The note on @p text where the time t is loose, as api::check_spec_time asks
// for it: while the text is the one typed.
std::string loose(std::string_view text) {
	typed_text_scope typed(text);
	return loose_temporal_operator_note();
}

} // namespace

TEST_SUITE("a line stored as a formula") {

	TEST_CASE("a word near a command names the command") {
		CHECK( holds(stored_line_note("satt x = 0"), "did you mean `sat`") );
		CHECK( holds(stored_line_note("hlep"), "did you mean `help`") );
	}

	TEST_CASE("a command of other programs names the one of Tau") {
		CHECK( holds(stored_line_note("exit"), "did you mean `quit`") );
		// `run` alone goes on with the last run
		CHECK( holds(stored_line_note("step"), "did you mean `run`") );
		CHECK( holds(stored_line_note("prove x = x"), "did you mean `valid`") );
		for (const auto& [word, command] : foreign_commands) {
			CAPTURE(word);
			// each answer is a command, and no word is one itself
			CHECK( std::ranges::find(repl_command_words, command)
				!= repl_command_words.end() );
			CHECK( std::ranges::find(repl_command_words, word)
				== repl_command_words.end() );
		}
	}

	TEST_CASE("a command whose argument does not fit says so") {
		CHECK( holds(stored_line_note("sat"), "takes an argument") );
		CHECK( holds(stored_line_note("help nonsense"),
			"no help on `nonsense`") );
		CHECK( holds(stored_line_note("set time-limit"),
			"`set time-limit` gives no value, as `set time-limit <value>` "
			"does") );
		CHECK( holds(stored_line_note("sat %1 = 0"), "`sat %1`") );
	}

	TEST_CASE("a formula says nothing") {
		for (std::string_view f : { "x = 0", "fun y = 0", "bat y = 0", "sat = 0", "set' & x", "rain = 0",
			"G o1[t] = 0", "", "  " })
		{
			CAPTURE(f);
			CHECK( stored_line_note(f).empty() );
		}
	}
}

TEST_SUITE("a name that no option has") {

	TEST_CASE("the names one edit away, else those that hold it") {
		const std::vector<std::string> known{ "time-limit", "memory-limit",
			"ltl-timeout", "severity" };
		CHECK( like_names("time-limt", known)
			== std::vector<std::string>{ "time-limit" } );
		CHECK( like_names("limit", known)
			== std::vector<std::string>{ "time-limit", "memory-limit" } );
		CHECK( unknown_option_hint("severty", known, "get")
			== "did you mean `severity`?" );
		CHECK( unknown_option_hint("qqqq", known, "get")
			== "`get` lists the options" );
	}
}

TEST_SUITE("a quantifier binds a name") {

	TEST_CASE("binds_name") {
		CHECK( binds_name("ex x x = 0", "x") );
		CHECK( binds_name("all y, x:bv[8] x = y", "x") );
		CHECK_FALSE( binds_name("ex y x = y", "x") );
		CHECK_FALSE( binds_name("x = 0", "x") );
	}
}

TEST_SUITE("a temporal operator that ends early") {

	TEST_CASE("the operator and the connective are named") {
		CHECK( holds(loose("sat G [t > 0] -> o1[t] = 0"),
			"`G` ends before the `->`") );
		CHECK( holds(loose("always o1[t] = 0 && o2[t] = 0"),
			"`always` ends before the `&&`") );
	}

	TEST_CASE("none is named where none ends early") {
		CHECK( loose("sat o1[t] = 0").empty() );
		CHECK( loose("sat (G o1[t] = 0) && o2[t] = 0").empty() );
		CHECK( loose("G (o1[t] = 0 && o2[t] = 0)").empty() );
		CHECK( holds(loose("sat G o1[t] = 0 <-> o2[t] = 0"),
			"`G` ends before the `<->`: `G (... <-> ...)`") );
		CHECK( loose("sat G i1[t] = 0 ? o1[t] = 0 && o2[t] = 0 : T").empty() );
		CHECK( holds(loose("sat eventually o1[t] = 0"),
			"`eventually` is no word of Tau: write `sometimes`") );
		CHECK( holds(loose("sat G [t > 0] -> o1[t] = true"),
			"`G` ends before the `->`") );
		// where the loose part is one of several, none is guessed
		CHECK( loose("sat o1[t] = 0 && G o2[t] = 0 && F o3[t] = 0").empty() );
		CHECK( loose("sat F o1[t] = 0 && G o2[t] = 0 && o3[t] = 0").empty() );
		CHECK( loose("sat (G o1[t] = 0 || o1[0] = 1) && o2[t] = 0").empty() );
		// no text is typed: a caller of the library gave a tree
		CHECK( loose_temporal_operator_note().empty() );
	}
}

TEST_SUITE("an operator over a value") {

	std::string note(std::string_view text) {
		typed_text_scope typed(text);
		return operator_on_value_note();
	}

	TEST_CASE("the operator and the comparison to write are named") {
		CHECK( note("sat G o1[t]") == "`G` takes a formula, and a value "
			"follows it: compare the value, as in `G o1[t] = 0`" );
		CHECK( holds(note("sat always (o1[t] & o2[t])"),
			"as in `always o1[t] = 0`") );
		CHECK( holds(note("sat ex x x"), "as in `ex x x = 0`") );
		CHECK( holds(note("sat ex x x:bv[8]"), "as in `ex x x = 0`") );
		// a variable that nothing binds would be refused
		CHECK( holds(note("sat G x:bv[8]"), "as in `G (... = 0)`") );
		CHECK( holds(note("sat G y o1[t]"), "as in `G o1[t] = 0`") );
		// `ex x G (x = 0)` is refused too
		CHECK( holds(note("sat ex x G x"), "`ex x G` takes a formula") );
		CHECK( holds(note("sat ex x G x"), "as in `G (... = 0)`") );
		CHECK( holds(note("sat ex x G F x"), "as in `G F (... = 0)`") );
		CHECK( holds(note("sat ex x G o1[t]"), "as in `ex x G o1[t] = 0`") );
		CHECK( holds(note("sat G ex x x"), "as in `G ex x x = 0`") );
		CHECK( holds(note("sat all x:sbf ex y:bv[8], z x & y"),
			"as in `all x:sbf ex y:bv[8], z z = 0`") );
		CHECK( holds(note("sat G (o1[t] and o2[t])"),
			"`and` is no word of Tau") );
	}

	TEST_CASE("no other text gets it") {
		CHECK( note("sat p").empty() );
		CHECK( note("sat o1[t] & G").empty() );
		CHECK( note("G").empty() );
		CHECK( note("ex x.").empty() );
		CHECK( note("").empty() );
		CHECK( operator_on_value_note().empty() );
	}
}

TEST_SUITE("a command in a specification") {

	std::string note(const std::string& text, std::string_view at) {
		return command_in_specification_note(text, text.find(at));
	}

	TEST_CASE("the command of the line or of the statement is named") {
		CHECK( holds(note("sat G (o1[t] = 0 0)", "0 0"), "`sat` is a command") );
		CHECK( holds(note("x = 0. run G (o1[t] = 2)", "2"),
			"`run` is a command") );
		CHECK( holds(note("always o1[t] = 0.\nsat x = 2\n", "2"),
			"`sat` is a command") );
		// a text that parsed: the statement of words alone
		for (const char* text : { "G (o1[t] = 0).\nset charvar off.\n",
			"set charvar off.\nG (o1[t] = 0).", "G (o1[t] = 0). set charvar off",
			"x = 0.\n  set charvar off.  # as in the REPL\nG (o1[t] = 0).",
			"G (o1[t] = 0)\nset charvar off\n",
			"set charvar off\nG (o1[t] = 0)" })
		{
			CAPTURE(text);
			CHECK( holds(command_in_specification_note(text,
				std::string::npos), "an option is given beside the file, as "
					"in `tau --time-limit 5 FILE`") );
		}
	}

	TEST_CASE("a formula is no command") {
		for (const char* text : { "G (o1[t] = 0). set = 0.",
			"G (o1[t] = 0).\nx & y.\nset z = 0.\n", "x & y. valid x = 0.",
			"x & y\nset z = 0.", "x &\nset y z.\nG (o1[t] = 0).",
			"x y. set a b\n= 0.", "x y. set a b\n& c = 0.",
			"x y. # set a b.\n", "x y. run(x) := x." })
		{
			CAPTURE(text);
			CHECK( command_in_specification_note(text,
				std::string::npos).empty() );
		}
		CHECK( note("always o1[t] = 2", "2").empty() );
		CHECK( note("sat = 0 0", "0 0").empty() );
		CHECK( command_in_specification_note("", std::string::npos).empty() );
	}
}
