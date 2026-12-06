#
# fragment command + CTL* gate (AP2-2)
#

include(add_repl_test)

# switching fragments echoes the active fragment
add_repl_test(fragment_cmd-ltl "fragment ltl" "fragment: ltl")
add_repl_test(fragment_cmd-ctl_star "fragment ctl_star" "fragment: ctl_star")

# AP2-2: in the default (ltl) fragment, CTL* operators (A/E/-) must be
# rejected with the gate's diagnostic instead of being forwarded to the LTL
# pipeline.  This case needs NO_FAIL_REGEX because the diagnostic contains
# "Error". Matching the gate message distinguishes the rejection from any
# other failure.
add_repl_test(fragment_gate-sat_blocks_A_by_default
	"sat A (o1[t] = 1)" "require the ctl_star" NO_FAIL_REGEX)
add_repl_test(fragment_gate-normalize_blocks_A_by_default
	"normalize A (o1[t] = 1)" "require the ctl_star" NO_FAIL_REGEX)
add_repl_test(fragment_gate-run_blocks_A_by_default
	"run A (o1[t] = 1)" "require the ctl_star" NO_FAIL_REGEX)

# AP2-21: the `ltl` command's pipeline print had zero direct coverage.
# (fragment_cmd's unknown-name branch is grammar-unreachable: only
# `ltl`/`ctl_star` parse as fragment names, so it cannot be black-box
# tested.)
add_repl_test(ltl_cmd-realizable "ltl always o1[t] = 1" "REALIZABLE"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNREALIZABLE|UNKNOWN")
add_repl_test(ltl_cmd-unrealizable
	"ltl always (o1[t] = 1 && o1[t] != 1)" "UNREALIZABLE" NO_FAIL_REGEX)
