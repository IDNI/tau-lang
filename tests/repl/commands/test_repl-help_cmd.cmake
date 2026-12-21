#
# help command
#

include(add_repl_test)

# basic help command
add_repl_test(help_cmd-full "help" "General")
add_repl_test(help_cmd-shortened "h" "General")

# help normalize command
add_repl_test(help_normalize_command_cmd-full "help normalize" "the normalize command")
add_repl_test(help_shortened_normalize_cmd "h normalize" "the normalize command")

# help qelim command
add_repl_test(help_qelim_command_cmd-full "help qelim" "the qelim command eliminates")
add_repl_test(help_shortened_qelim_cmd "h qelim" "the qelim command eliminates")

# help normalize command with shortened command
add_repl_test(help_normalize_cmd_shortened "help n" "the normalize command")
add_repl_test(help_shortened_normalize_cmd-shortened "h n" "the normalize command")

# help dnf
add_repl_test(help_shortened-dnf_cmd "h dnf" "dnf converts")
add_repl_test(help_dnf_cmd "help dnf" "dnf converts")

# help cnf command
add_repl_test(help_shortened-cnf_cmd "h cnf" "cnf converts")
add_repl_test(help_cnf_cmd "help cnf" "cnf converts")

# help nnf command
add_repl_test(help_shortened-nnf_cmd "h nnf" "nnf converts")
add_repl_test(help_nnf_cmd "help nnf" "nnf converts")

# help mnf command
add_repl_test(help_shortened-mnf_cmd "h mnf" "mnf converts")
add_repl_test(help_mnf_cmd "help mnf" "mnf converts")

# help pnf command
add_repl_test(help_shortened-pnf_cmd "h pnf" "pnf converts")
add_repl_test(help_pnf_cmd "help pnf" "pnf converts")

# help onf command
add_repl_test(help_shortened-onf_cmd "h onf" "onf converts")
add_repl_test(help_onf_cmd "help onf" "onf converts")

# help history command
add_repl_test(help_shortened-history_cmd "h history" "the history")
add_repl_test(help_history_cmd "help history" "the history")
add_repl_test(help_shortened-history_shortened_m_cmd "h hist" "the history")
add_repl_test(help-history_shortened_m_cmd "help hist" "the history")
# a history reference symbol shows the help of the history
add_repl_test(help_history_reference_cmd "help %" "the history")
add_repl_test(help_relative_history_reference_cmd "help %-" "the history")

# help solve names the types of the pack the --<type> option takes
add_repl_test(help_solve_names_the_types_of_the_pack "help solve"
	"--<type>[^\n]*qint" REQUIRES qint)

# help set / help get list the numeric limit options (2026-08-17)
add_repl_test(help_set_lists_numeric_options "help set" "time-limit")
add_repl_test(help_get_lists_gc_options "help get" "gc-growth-factor")
# 0 is not unlimited for every numeric option: the help names the exceptions.
add_repl_test(help_set_names_zero_exceptions "help set"
	"ba-decision-pins +[^\n]*none or 0 keeps none.*ltl-max-game-aps +[^\n]*0 = 30")

# A command word whose argument the command does not take is read as a term,
# the product of its letters; a warning says so instead of storing it
# silently. A misspelled command gets the command's name in its hint.
add_repl_test(help_cmd-unknown_topic_is_not_read_silently "help nonexistent"
	"command `help`" NO_FAIL_REGEX)
add_repl_test(help_cmd-unknown_fragment_is_not_read_silently "fragment foo."
	"command `fragment`" NO_FAIL_REGEX)
add_repl_test(help_cmd-misspelled_command_gets_a_hint "sta T."
	"did you mean `sat`" NO_FAIL_REGEX)
# The fail patterns read the warning, which quotes the command word: the
# browser REPL page opens with a banner that says "help command".
add_repl_test(help_cmd-a_product_of_variables_gets_no_warning "ab cd"
	"abcd" FAIL_REGEX "command `|rror")
# The warning is about the word the user typed. A formula over a variable
# whose name a command word begins, or over letters that spell one, names no
# command and gets none; with charvar off `help nonexistent` is two
# variables, and still not the command.
add_repl_test(help_cmd-a_longer_name_is_no_command "helpful_2 = 0."
	"helpful_2 = 0" FLAGS --charvar=false FAIL_REGEX "command `|rror")
add_repl_test(help_cmd-spelled_out_letters_are_no_command "h e l p x = 0."
	"helpx = 0" FAIL_REGEX "command `|rror")
add_repl_test(help_cmd-unknown_topic_without_charvar "help nonexistent"
	"command `help`" FLAGS --charvar=false NO_FAIL_REGEX)
