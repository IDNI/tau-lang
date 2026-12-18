#
# Messages and help texts: `ltl` of an invariant, the usage lines of
# `tau --help`, and the words an option takes
#

include(add_repl_test)

# `ltl` of a formula under G said "Formula has no LTL operators (treated as
# G(phi))": G is one of them, and the formula is decided as an invariant.
add_repl_test(messages-ltl_of_an_invariant_names_g
	"ltl G (o1[t]:sbf = 1)"
	"After normalization the formula has no temporal operator other than G \\(always\\): it goes to the safety pipeline"
	FAIL_REGEX "no LTL operators|UNREALIZABLE" NO_TRACE TIMEOUT 120)

# `tau gen --help` printed `tau [ <specification file> ] gen [ options ]`,
# the file optional, and `tau gen` without one is refused.
add_raw_repl_test(messages-gen_help_names_the_file
	"${TAU_RUN} gen --help"
	"tau gen \\[ options \\] <specification file>"
	FAIL_REGEX "\\[ <specification file> \\] gen")
# `tau --help` printed the command as required, while `tau` alone opens the
# REPL.
add_raw_repl_test(messages-help_says_tau_alone_opens_the_repl
	"${TAU_RUN} --help"
	"Without a command, tau runs the specification file given, or opens the REPL without one"
	FAIL_REGEX "tau \\[ <specification file> \\] \\[ options \\] <command>")
# `tau --benchmarks=false --help` printed "print benchmarks (enabled by
# default) (default: false)".
add_raw_repl_test(messages-help_benchmarks_once
	"${TAU_RUN} --benchmarks=false --help"
	"--benchmarks[^\r\n]*print benchmarks \\(default: "
	FAIL_REGEX "enabled by default\\) \\(default")

# severity and ltl-alg refuse a word they do not take naming the words they
# take (the other word options do so on the option-range branch).
add_repl_test(messages-severity_names_its_words
	"set severity foo"
	"name=severity value=foo expected=trace\\|debug\\|info\\|warning\\|error"
	NO_FAIL_REGEX NO_TRACE)
add_raw_repl_test(messages-severity_flag_names_its_words
	"${TAU_RUN} --severity foo -e T"
	"name=severity value=foo expected=trace\\|debug\\|info\\|warning\\|error"
	NO_FAIL_REGEX)
add_repl_test(messages-ltl_alg_names_its_words
	"set ltl-alg C"
	"name=ltl-alg value=C expected=A\\|B\\|D\\|auto"
	NO_FAIL_REGEX NO_TRACE)
