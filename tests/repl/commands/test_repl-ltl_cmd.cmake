#
# the `ltl` command
#

include(add_repl_test)

# the `ltl` command's pipeline print had zero direct coverage.
add_repl_test(ltl_cmd-realizable "ltl always o1[t] = 1" "REALIZABLE"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNREALIZABLE|UNKNOWN")
add_repl_test(ltl_cmd-unrealizable
	"ltl always (o1[t] = 1 && o1[t] != 1)" "UNREALIZABLE" NO_FAIL_REGEX)
