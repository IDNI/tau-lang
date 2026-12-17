#
# What the listings show: `help type` explains the type statement,
# `definitions` lists the types, and `history` says what it holds.
#

include(add_repl_test)

# Before, `help type` was read as the term helptype and stored at %1.
add_repl_test(listings-help_type
	"help type"
	"a type statement names a type.*type <name> = <type> +defines an alias"
	NO_TRACE FAIL_REGEX "%1|helptype")
# control: a help topic that was a word already keeps its text
add_repl_test(listings-help_history_keeps_its_text
	"help history"
	"the history command shows all stored Tau expressions"
	NO_TRACE FAIL_REGEX "%1: |helphistory")
add_repl_test(listings-help_lists_type
	"help" "\n  type +define a type" NO_TRACE)

# Before, `definitions` printed "Definitions: empty" and no type.
add_repl_test(listings-definitions_lists_the_types
	"type word = sbf. type Point = {a: sbf, b: sbf}. definitions"
	"Types:\n *\\[1\\] type word = sbf\n *\\[2\\] type Point = \\{a:sbf, b:sbf\\}\n"
	NO_TRACE FAIL_REGEX "Types: empty")
# control: with no type the listing says so, and the definitions and streams
# keep their sections
add_repl_test(listings-definitions_without_types
	"definitions"
	"Definitions: empty\nTypes: empty\nStreams: empty\n"
	NO_TRACE)
add_repl_test(listings-reset_clears_the_types
	"type word = sbf. reset. definitions"
	"Definitions: empty\nTypes: empty\nStreams: empty\n"
	NO_TRACE FAIL_REGEX "Types:\n")

# solve prints its assignment without storing it: the empty history says
# what it holds. Before, "history is empty" alone.
add_repl_test(listings-history_says_what_it_holds
	"solve x:sbf = 0. history"
	"history is empty: it holds the formulas and terms entered alone and the results printed as %<number>\n"
	NO_TRACE)
