#
# get and set — extended coverage
#

include(add_repl_test)

# get individual options
add_repl_test(get_cmd-severity      "get severity"      "severity:")
add_repl_test(get_cmd-charvar       "get charvar"       "charvar:")
add_repl_test(get_cmd-highlighting  "get highlighting"  "highlighting:")
add_repl_test(get_cmd-indenting     "get indenting"     "indenting:")

# set severity
add_repl_test(set_cmd-severity_info  "set severity info"  "severity: *info")
add_repl_test(set_cmd-severity_error "set severity error" "severity: *error")

# set charvar
add_repl_test(set_cmd-charvar_on  "set charvar on"  "charvar: *true")
add_repl_test(set_cmd-charvar_off "set charvar off" "charvar: *false")

# set highlighting
add_repl_test(set_cmd-highlighting_on  "set highlighting on"  "highlighting: *true")
add_repl_test(set_cmd-highlighting_off "set highlighting off" "highlighting: *false")

# set indenting
add_repl_test(set_cmd-indenting_on  "set indenting on"  "indenting: *true")
add_repl_test(set_cmd-indenting_off "set indenting off" "indenting: *false")

# set benchmarks
add_repl_test(set_cmd-benchmarks_on  "set benchmarks on"  "benchmarks: *true")
add_repl_test(set_cmd-benchmarks_off "set benchmarks off" "benchmarks: *false")

# invalid severity value
add_repl_test(set_cmd-severity_invalid "set severity foobar" "does not take the value.*name=severity" NO_FAIL_REGEX)

# get with equals-sign syntax
add_repl_test(set_cmd-status_equals "set status = off" "status: *false")

# LTL(ABA) synthesis knobs: get shows the effective value, set round-trips
# through the api setter, an unknown algorithm letter is rejected.
add_repl_test(get_cmd-time_limit         "get time-limit"         "time-limit: *0")
add_repl_test(set_cmd-time_limit         "set time-limit 7"       "time-limit: *7")
add_repl_test(set_cmd-time_limit_off     "set time-limit 0"       "time-limit: *0")
add_repl_test(get_cmd-update_time_limit  "get update-time-limit"  "update-time-limit: *0")
add_repl_test(set_cmd-update_time_limit  "set update-time-limit 7" "update-time-limit: *7")
add_repl_test(get_cmd-memory_limit       "get memory-limit"       "memory-limit: *0")
add_repl_test(set_cmd-memory_limit       "set memory-limit 2048"  "memory-limit: *2048")
add_repl_test(get_cmd-ltl_alg            "get ltl-alg"            "ltl-alg: *auto")
add_repl_test(set_cmd-ltl_alg_b          "set ltl-alg B"          "ltl-alg: *B")
add_repl_test(set_cmd-ltl_alg_lowercase  "set ltl-alg d"          "ltl-alg: *D")
add_repl_test(set_cmd-ltl_alg_auto       "set ltl-alg B. set ltl-alg auto. get ltl-alg" "ltl-alg: *auto")
add_repl_test(set_cmd-ltl_alg_invalid "set ltl-alg C"      "does not take the value.*name=ltl-alg" NO_FAIL_REGEX)
# ltl-alg A, B and D are deprecated and have no effect: setting one prints
# one warning, however often it is set (set_cmd-ltl_alg_b reads the value
# back). FAIL_REGEX matches a second copy of the warning.
add_repl_test(set_cmd-ltl_alg_b_warns_once
	"set ltl-alg B. set ltl-alg A. set ltl-alg B. get ltl-alg"
	"[(]Warning[)] ltl-alg B is deprecated and has no effect"
	FAIL_REGEX "Error|is deprecated and has no effect.*is deprecated and has no effect")
# D gets the same warning as A and B, once, and reads back.
add_repl_test(set_cmd-ltl_alg_d_warns_once
	"set ltl-alg D. set ltl-alg D. get ltl-alg"
	"[(]Warning[)] ltl-alg D is deprecated and has no effect.*ltl-alg: *D"
	FAIL_REGEX "Error|ltl-alg D is deprecated.*ltl-alg D is deprecated")
# Under D the default routing still decides qlt: a realizable and an
# unrealizable control, each after the named warning.
add_repl_test(set_cmd-ltl_alg_d_qlt_still_decides_sat
	"set ltl-alg D. realizable (G(F(o1[t]:qlt > {0}:qlt))) && (G(F(o1[t]:qlt < {0}:qlt)))."
	"[(]Warning[)] ltl-alg D is deprecated and has no effect.*: T"
	FAIL_REGEX "Error|UNKNOWN" REQUIRES ltlsynt qlt)
add_repl_test(set_cmd-ltl_alg_d_qlt_still_decides_unsat
	"set ltl-alg D. realizable F(o1[t]:qlt > {0}:qlt) && G(!(i1[t]:qlt > {0}:qlt && i2[t]:qlt < {0}:qlt))."
	"[(]Warning[)] ltl-alg D is deprecated and has no effect.*: F"
	FAIL_REGEX "Error|UNKNOWN" REQUIRES ltlsynt qlt)
add_repl_test(help_set_marks_ltl_alg_deprecated
	"help set" "ltl-alg[^\n]*\n?[^\n]*DEPRECATED")
# ltl-guard-max-cubes is gone: setting or reading it is an unknown option
add_repl_test(get_cmd-ltl_guard_max_cubes_is_unknown "get ltl-guard-max-cubes"
	"Unknown option \\(name=ltl-guard-max-cubes\\)"
	NO_TRACE FAIL_REGEX "ltl-guard-max-cubes: ")
add_repl_test(set_cmd-ltl_guard_max_cubes_is_unknown "set ltl-guard-max-cubes 9"
	"Unknown option \\(name=ltl-guard-max-cubes\\)"
	NO_TRACE FAIL_REGEX "ltl-guard-max-cubes: ")
add_repl_test(help_set_lists_ltl_options "help set" "ltl-alg")
add_repl_test(help_set_lists_time_limit "help set" "time-limit")
add_repl_test(help_set_lists_memory_limit "help set" "memory-limit")

# The retired semantic pointwise-revision option is a Boolean option like
# factoring: get/set/enable/disable/toggle all reach the same stored switch.
add_repl_test(get_cmd-pwr_semantic          "get pwr-semantic"            "pwr-semantic: *false")
add_repl_test(set_cmd-pwr_semantic_on       "set pwr-semantic on"         "pwr-semantic: *true")
add_repl_test(enable_cmd-pwr_semantic       "enable pwr-semantic. get pwr-semantic"  "pwr-semantic: *true")
add_repl_test(disable_cmd-pwr_semantic      "enable pwr-semantic. disable pwr-semantic. get pwr-semantic" "pwr-semantic: *false")
add_repl_test(toggle_cmd-pwr_semantic       "toggle pwr-semantic. get pwr-semantic" "pwr-semantic: *true")
add_repl_test(help_set_lists_pwr_semantic   "help set" "pwr-semantic")

# pwr-semantic is deprecated and has no effect: turning it on prints one
# warning that names the default fast-mode revision, however often it is set.
# FAIL_REGEX matches a second copy of the warning.
add_repl_test(set_cmd-pwr_semantic_on_warns_once
	"set pwr-semantic on. set pwr-semantic off. set pwr-semantic on. get pwr-semantic"
	"[(]Warning[)] the option pwr-semantic [(]semantic revision[)] is deprecated.*default fast-mode pointwise revision"
	FAIL_REGEX "Error|is deprecated and has no effect.*is deprecated and has no effect")
add_repl_test(enable_cmd-pwr_semantic_warns
	"enable pwr-semantic. get pwr-semantic"
	"[(]Warning[)] the option pwr-semantic [(]semantic revision[)] is deprecated"
	FAIL_REGEX "Error|is deprecated and has no effect.*is deprecated and has no effect")
# Control: the default (off) and an explicit off say nothing about it, and
# the option reads back as before.
add_repl_test(get_cmd-pwr_semantic_default_no_warning
	"get pwr-semantic" "pwr-semantic: *false"
	FAIL_REGEX "Error|deprecated")
add_repl_test(set_cmd-pwr_semantic_off_no_warning
	"set pwr-semantic off. get pwr-semantic" "pwr-semantic: *false"
	FAIL_REGEX "Error|deprecated")
add_repl_test(help_set_marks_pwr_semantic_deprecated
	"help set" "pwr-semantic[^\n]*\n?[^\n]*DEPRECATED")
# The two synthesis caps promoted from header constants.
add_repl_test(get_cmd-ltl_refinement_rounds  "get ltl-refinement-rounds"    "ltl-refinement-rounds: *0")
# The self-check is off by default and on in the tests: the harness gives
# every test that sets none TAU_LTL_SELF_CHECK_STEPS=64
# (cmake/tau-cross-test-environment.cmake).
add_repl_test(get_cmd-ltl_self_check_steps "get ltl-self-check-steps" "ltl-self-check-steps: *64")
add_raw_repl_test(get_cmd-ltl_self_check_steps_off_by_default
	"env -u TAU_LTL_SELF_CHECK_STEPS ${TAU_RUN} -e 'get ltl-self-check-steps'"
	"ltl-self-check-steps: *0[\r\n]")
add_raw_repl_test(get_cmd-ltl_self_check_steps_from_the_command_line
	"env -u TAU_LTL_SELF_CHECK_STEPS ${TAU_RUN} --ltl-self-check-steps 16 -e 'get ltl-self-check-steps'"
	"ltl-self-check-steps: *16[\r\n]")
add_repl_test(get_cmd-ltl_fixed_step_split_max_bits "get ltl-fixed-step-split-max-bits" "ltl-fixed-step-split-max-bits: *2")
add_repl_test(get_cmd-ltl_max_game_aps "get ltl-max-game-aps" "ltl-max-game-aps: *30")
add_repl_test(set_cmd-ltl_self_check_steps_off "set ltl-self-check-steps 0" "ltl-self-check-steps: *0")
add_repl_test(set_cmd-ltl_refinement_rounds  "set ltl-refinement-rounds 3"  "ltl-refinement-rounds: *3")
add_repl_test(set_cmd-ltl_refinement_rounds_unlimited "set ltl-refinement-rounds 0" "ltl-refinement-rounds: *0")
add_repl_test(get_cmd-ltl_window_max_paths    "get ltl-window-max-paths"      "ltl-window-max-paths: *0")
add_repl_test(set_cmd-ltl_window_max_paths    "set ltl-window-max-paths 12"   "ltl-window-max-paths: *12")
# Promoted from header constants: the default each shipped with, a set that
# reads back, and the listing in `help set`.
add_repl_test(get_cmd-ltl_max_observations "get ltl-max-observations" "ltl-max-observations: *0")
add_repl_test(set_cmd-ltl_max_observations "set ltl-max-observations 3" "ltl-max-observations: *3")
add_repl_test(set_cmd-ltl_max_observations_is_not_clamped "set ltl-max-observations 99" "ltl-max-observations: *99")
add_repl_test(set_cmd-ltl_max_observations_zero "set ltl-max-observations 0" "ltl-max-observations: *0")
add_repl_test(set_cmd-time_limit_clamps "set time-limit 99999999" "time-limit: *31622400")
# The options the two limits replace are gone: each is an unknown option,
# in the REPL as on the command line.
foreach(_opt ltl-timeout ltl-closed-regions-timeout ltl-data-game-max-nodes
		ltl-data-game-max-memo ltl-data-game-max-combinations)
	add_repl_test(get_cmd-${_opt}_is_unknown
		"get ${_opt}" "Unknown option \\(name=${_opt}\\)" NO_FAIL_REGEX)
	add_repl_test(set_cmd-${_opt}_is_unknown
		"set ${_opt} 1" "Unknown option \\(name=${_opt}\\)" NO_FAIL_REGEX)
	add_raw_repl_test(cli-${_opt}_is_unknown
		"out=$(${TAU_RUN} --${_opt} 1 -e 'get time-limit' 2>&1); echo \"exit=$? $out\""
		"exit=[1-9].*${_opt}" NO_FAIL_REGEX)
	add_raw_repl_test(help_set_does_not_list_${_opt}
		"${TAU_RUN} -e 'help set'" "time-limit" FAIL_REGEX "${_opt}")
endforeach()
# Options that capped a result without being a time or memory limit are gone
# too: the size of the values the solver builds, the revision alternatives a
# run keeps, and the states of an ltlsynt strategy.
foreach(_opt max-constant-size max-revision-alts ltl-hoa-max-states)
	add_repl_test(get_cmd-${_opt}_is_unknown
		"get ${_opt}" "Unknown option \\(name=${_opt}\\)" NO_FAIL_REGEX)
	add_repl_test(set_cmd-${_opt}_is_unknown
		"set ${_opt} 1" "Unknown option \\(name=${_opt}\\)" NO_FAIL_REGEX)
	add_raw_repl_test(cli-${_opt}_is_unknown
		"out=$(${TAU_RUN} --${_opt} 1 -e 'get time-limit' 2>&1); echo \"exit=$? $out\""
		"exit=[1-9].*${_opt}" NO_FAIL_REGEX)
	add_raw_repl_test(help_set_does_not_list_${_opt}
		"${TAU_RUN} -e 'help set'" "time-limit" FAIL_REGEX "${_opt}")
endforeach()
# The tree node budget is gone: the tree store counts under memory-limit, as
# any memory a command takes. tref-budget and tref-budget-soft are unknown
# options, and so are their short forms -y and -C.
foreach(_opt tref-budget tref-budget-soft)
	add_repl_test(get_cmd-${_opt}_is_unknown
		"get ${_opt}" "Unknown option \\(name=${_opt}\\)" NO_FAIL_REGEX)
	add_repl_test(set_cmd-${_opt}_is_unknown
		"set ${_opt} 1" "Unknown option \\(name=${_opt}\\)" NO_FAIL_REGEX)
	add_raw_repl_test(cli-${_opt}_is_unknown
		"out=$(${TAU_RUN} --${_opt} 1 -e 'get time-limit' 2>&1); echo \"exit=$? $out\""
		"exit=[1-9].*${_opt}" NO_FAIL_REGEX)
	add_raw_repl_test(help_set_does_not_list_${_opt}
		"${TAU_RUN} -e 'help set'" "memory-limit" FAIL_REGEX "${_opt}")
endforeach()
foreach(_short y C)
	add_raw_repl_test(cli-short_${_short}_is_unknown
		"out=$(${TAU_RUN} -${_short} 1 -e 'get time-limit' 2>&1); echo \"exit=$? $out\""
		"exit=[1-9][0-9]* .*Unknown option" NO_FAIL_REGEX)
endforeach()
# Control: the memory limit, under which the store now counts, is still an
# option and reads back what was set.
add_repl_test(set_cmd-memory_limit_beside_the_removed_budget
	"set memory-limit 4096. get memory-limit" "memory-limit: *4096")
# Control: the run options beside max-revision-alts, which bound nothing a
# run answers, are still known and read back what was set.
add_repl_test(set_cmd-run_options_beside_the_removed_caps
	"set revision-history-steps 7. set spec-size-warn 9. get revision-history-steps. get spec-size-warn"
	"revision-history-steps: *7.*spec-size-warn: *9")
add_repl_test(get_cmd-ltl_propositions "get ltl-propositions"
	"ltl-propositions: *hybrid")
add_repl_test(set_cmd-ltl_propositions "set ltl-propositions atoms"
	"ltl-propositions: *atoms")
add_repl_test(set_cmd-ltl_propositions_subformulas
	"set ltl-propositions subformulas. get ltl-propositions"
	"ltl-propositions: *subformulas\n.*ltl-propositions: *subformulas")
add_repl_test(set_cmd-ltl_propositions_bad_word "set ltl-propositions terms"
	"does not take the value \\(name=ltl-propositions value=terms expected=[^)]*subformulas[^)]*\\)"
	NO_FAIL_REGEX)
add_repl_test(help_set_lists_ltl_propositions "help set" "ltl-propositions")
add_repl_test(set_cmd-ltl_export_strategy_bad_word "set ltl-export-strategy bogus"
	"does not take the value \\(name=ltl-export-strategy value=bogus expected=[^)]*hoa[^)]*\\)" NO_FAIL_REGEX)
add_repl_test(get_cmd-ltl_mealy_max_states "get ltl-mealy-max-states" "ltl-mealy-max-states: *0")
add_repl_test(set_cmd-ltl_mealy_max_states "set ltl-mealy-max-states 0" "ltl-mealy-max-states: *0")
add_repl_test(get_cmd-ltl_mealy_max_edges "get ltl-mealy-max-edges" "ltl-mealy-max-edges: *0")
add_repl_test(set_cmd-ltl_mealy_max_edges "set ltl-mealy-max-edges 12" "ltl-mealy-max-edges: *12")
add_repl_test(get_cmd-program_set_max_disjuncts "get program-set-max-disjuncts" "program-set-max-disjuncts: *64")
add_repl_test(set_cmd-program_set_max_disjuncts "set program-set-max-disjuncts 0" "program-set-max-disjuncts: *0")
add_repl_test(get_cmd-compile_max_table_edges "get compile-max-table-edges" "compile-max-table-edges: *400")
add_repl_test(set_cmd-compile_max_table_edges "set compile-max-table-edges 12" "compile-max-table-edges: *12")
add_repl_test(get_cmd-compile_build_timeout "get compile-build-timeout" "compile-build-timeout: *0")
add_repl_test(set_cmd-compile_build_timeout "set compile-build-timeout 12" "compile-build-timeout: *12")
add_repl_test(set_cmd-compile_build_timeout_off "set compile-build-timeout 0" "compile-build-timeout: *0")
add_repl_test(get_cmd-normalize_timeout "get normalize-timeout" "normalize-timeout: *0")
add_repl_test(set_cmd-normalize_timeout "set normalize-timeout 12" "normalize-timeout: *12")
add_repl_test(set_cmd-normalize_timeout_off "set normalize-timeout 12. set normalize-timeout 0" "normalize-timeout: *0")
add_repl_test(get_cmd-bf_dependence_max_nodes "get bf-dependence-max-nodes" "bf-dependence-max-nodes: *65536")
add_repl_test(set_cmd-bf_dependence_max_nodes "set bf-dependence-max-nodes 0" "bf-dependence-max-nodes: *0")
add_repl_test(get_cmd-log_max_nodes "get log-max-nodes" "log-max-nodes: *10000")
add_repl_test(set_cmd-log_max_nodes "set log-max-nodes 0" "log-max-nodes: *0")
add_repl_test(get_cmd-bv_blasting_max_nodes "get bv-blasting-max-nodes" "bv-blasting-max-nodes: *500000")
add_repl_test(set_cmd-bv_blasting_max_nodes "set bv-blasting-max-nodes 12" "bv-blasting-max-nodes: *12")
add_repl_test(get_cmd-bv_bitblast_max_width "get bv-bitblast-max-width" "bv-bitblast-max-width: *16")
add_repl_test(set_cmd-bv_bitblast_max_width "set bv-bitblast-max-width 8" "bv-bitblast-max-width: *8")
add_repl_test(get_cmd-bv_bitblast_qf_max_nodes "get bv-bitblast-qf-max-nodes" "bv-bitblast-qf-max-nodes: *16384")
add_repl_test(set_cmd-bv_bitblast_qf_max_nodes "set bv-bitblast-qf-max-nodes 0" "bv-bitblast-qf-max-nodes: *0")
foreach(opt ltl-max-observations
		ltl-mealy-max-states ltl-mealy-max-edges compile-max-table-edges
		program-set-max-disjuncts compile-build-timeout normalize-timeout
		bf-dependence-max-nodes log-max-nodes)
	add_repl_test(help_set_lists_${opt} "help set" "${opt}")
endforeach()
add_repl_test(get_cmd-qlt_const_output_max "get qlt-const-output-max"   "qlt-const-output-max: *100")
add_repl_test(set_cmd-qlt_const_output_max "set qlt-const-output-max 7" "qlt-const-output-max: *7")
add_repl_test(help_set_marks_qlt_const_output_max_no_effect
	"help set" "qlt-const-output-max[^\n]*\n?[^\n]*no effect" REQUIRES qlt)
add_repl_test(get_cmd-qlt_cells_budget "get qlt-cells-budget"   "qlt-cells-budget: *0")
add_repl_test(set_cmd-qlt_cells_budget "set qlt-cells-budget 9" "qlt-cells-budget: *9")
add_repl_test(get_cmd-qlt_cells_max_params "get qlt-cells-max-params"   "qlt-cells-max-params: *0")
add_repl_test(set_cmd-qlt_cells_max_params "set qlt-cells-max-params 3" "qlt-cells-max-params: *3")
add_repl_test(get_cmd-hsb_max_dimension "get hsb-max-dimension"   "hsb-max-dimension: *0")
add_repl_test(set_cmd-hsb_max_dimension "set hsb-max-dimension 9" "hsb-max-dimension: *9")
add_repl_test(get_cmd-hsb_max_dnf_clauses "get hsb-max-dnf-clauses"   "hsb-max-dnf-clauses: *0")
add_repl_test(set_cmd-hsb_max_dnf_clauses "set hsb-max-dnf-clauses 9" "hsb-max-dnf-clauses: *9")

# GitHub #121: the solver's lgrs-route variable cap is a count option.
add_repl_test(get_cmd-lgrs_max_vars           "get lgrs-max-vars"        "lgrs-max-vars: *8")
add_repl_test(set_cmd-lgrs_max_vars           "set lgrs-max-vars 3"      "lgrs-max-vars: *3")
add_repl_test(set_cmd-lgrs_max_vars_unlimited "set lgrs-max-vars 0"      "lgrs-max-vars: *0")
add_repl_test(help_set_lists_lgrs_max_vars    "help set"               "lgrs-max-vars")
# GitHub #126: the step's definitional propagation is a Boolean option.
add_repl_test(get_cmd-step_definitional_propagation              "get step-definitional-propagation"           "step-definitional-propagation: *true")
add_repl_test(set_cmd-step_definitional_propagation_off          "set step-definitional-propagation off"       "step-definitional-propagation: *false")
add_repl_test(enable_cmd-step_definitional_propagation           "enable step-definitional-propagation. get step-definitional-propagation" "step-definitional-propagation: *true")
add_repl_test(disable_cmd-step_definitional_propagation          "enable step-definitional-propagation. disable step-definitional-propagation. get step-definitional-propagation" "step-definitional-propagation: *false")
add_repl_test(toggle_cmd-step_definitional_propagation           "toggle step-definitional-propagation. get step-definitional-propagation" "step-definitional-propagation: *false")
add_repl_test(help_set_lists_step_definitional_propagation       "help set"               "step-definitional-propagation")
# A revision that keeps the rules of a specification one by one is an option, off
# by default.
add_repl_test(get_cmd-revision_by_rule "get revision-by-rule" "revision-by-rule: *false")
add_repl_test(set_cmd-revision_by_rule_on "set revision-by-rule on" "revision-by-rule: *true")
add_repl_test(help_set_lists_revision_by_rule "help set" "revision-by-rule")
# Whether updates made of rules are kept as rules is a Boolean option, on by default.
add_repl_test(get_cmd-ltl_falling_quantity    "get ltl-falling-quantity"    "ltl-falling-quantity: *false")
add_repl_test(set_cmd-ltl_falling_quantity_on "set ltl-falling-quantity on" "ltl-falling-quantity: *true")
add_repl_test(get_cmd-revision_by_rules       "get revision-by-rules"      "revision-by-rules: *true")
add_repl_test(set_cmd-revision_by_rules_off   "set revision-by-rules off"  "revision-by-rules: *false")
