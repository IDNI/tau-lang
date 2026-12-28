#
# help command — extended coverage for previously untested topics
#

include(add_repl_test)

# run command
add_repl_test(help_run_cmd        "help run"     "run command")
add_repl_test(help_run_short_cmd  "h run"        "run command")
add_repl_test(help_r_cmd          "help r"       "run command")

# solve command
add_repl_test(help_solve_cmd      "help solve"   "solve command")
add_repl_test(help_s_solve_cmd    "h solve"      "solve command")

# lgrs command
add_repl_test(help_lgrs_cmd       "help lgrs"    "lgrs command")

# sat/valid/unsat
add_repl_test(help_sat_cmd        "help sat"     "sat command")
add_repl_test(help_valid_cmd      "help valid"   "valid command")
add_repl_test(help_unsat_cmd      "help unsat"   "unsat command")

# realizable/unrealizable
add_repl_test(help_realizable_cmd   "help realizable"   "realizable command")
add_repl_test(help_unrealizable_cmd "help unrealizable" "unrealizable command")
add_repl_test(help_unrealizable_core_cmd "help unrealizable_core"
	"unrealizable_core command.*it prints `realizable` when the specification is\nrealizable\n")
add_repl_test(help_explain_cmd "help explain" "explain command says why")

# ltl command
add_repl_test(help_ltl_cmd        "help ltl"     "ltl shows how Tau reached the verdict")

# Help for commands that need formulas gives the comparison or the
# specification to play. A value alone is never a usage example.
add_repl_test(help_run_term_cmd "help run" "without the braces"
	FAIL_REGEX "run <term>")
add_repl_test(help_valid_term_cmd "help valid" "valid E = 1"
	FAIL_REGEX "valid <term>")
foreach(_cmd sat unsat realizable unrealizable unrealizable_core explain ltl)
	add_repl_test(help_${_cmd}_term_cmd "help ${_cmd}" "${_cmd} E != 0"
		FAIL_REGEX "${_cmd} <term>")
endforeach()

# subst command
add_repl_test(help_subst_cmd      "help subst"   "substitute command")
add_repl_test(help_sub_short_cmd  "help s"       "substitute command")

# inst command
add_repl_test(help_inst_cmd       "help inst"    "instantiate replaces one or more variables")
add_repl_test(help_i_cmd          "help i"       "instantiate replaces one or more variables")

# set/get/enable/disable/toggle
add_repl_test(help_set_cmd        "help set"     "sets option to value")
add_repl_test(help_get_cmd        "help get"     "prints the value of the given option")
add_repl_test(help_enable_cmd     "help enable"  "enables option")
add_repl_test(help_disable_cmd    "help disable" "disables option")
add_repl_test(help_toggle_cmd     "help toggle"  "toggles option value")

# definitions command
add_repl_test(help_defs_cmd       "help defs"        "definitions command")
add_repl_test(help_definitions_cmd "help definitions" "definitions command")

# clear command
add_repl_test(help_clear_cmd      "help clear"   "clear")
add_repl_test(help_c_cmd          "help c"       "clear")

# new commands
add_repl_test(help_whatis_cmd     "help whatis"  "whatis command")
add_repl_test(help_reset_cmd      "help reset"   "reset command")

# examples
add_repl_test(help_examples_cmd   "help examples" "examples")
add_repl_test(help_example_cmd    "help example"  "examples")

# help arms for the run-session commands (previously the switch
# had no case for them and printed nothing)
add_repl_test(help_stop_cmd     "help stop"     "discard the stored run session")

add_repl_test(help_version_cmd "help version" "version prints the current Tau version")
add_repl_test(help_quit_cmd "help quit" "quit exits the Tau repl")
add_repl_test(help_memory_cmd "help memory"
	"the memory command prints the running interpreter's current")
