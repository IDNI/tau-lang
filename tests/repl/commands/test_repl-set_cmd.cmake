#
# set command
#

include(add_repl_test)

add_repl_test(set_cmd-status "set status off"  "status: *false")
add_repl_test(set_cmd-color "set color off"  "color: *false")
# warning is a severity word, and reads back as itself
add_repl_test(set_cmd-severity_warning "set severity warning. get severity"
	"severity: *warning")
# An empty text gives a word option its default, and a quoted value ends at
# its closing quote, before the next command of the line.
add_repl_test(set_cmd-empty_text_gives_the_default
	"set ltl-semantics finite. set ltl-propositions atoms. set ltl-semantics \\\"\\\". set ltl-propositions \\\"\\\". get ltl-semantics. get ltl-propositions"
	"ltl-semantics: *infinite.*ltl-propositions: *hybrid")
# A quoted value takes the escapes of a file name. \x5c is the backslash that
# tau reads, and a value with a '"' or a backslash prints quoted and escaped.
add_multiline_repl_test(set_cmd-quoted_value_escaped_quote
	"spot-bin: \"a\\\\\"b\"[\r\n]"
	STDIN "set spot-bin \"a\\x5c\"b\"\\nq\\n")
add_multiline_repl_test(set_cmd-quoted_value_escaped_backslash
	"spot-bin: \"a\\\\\\\\b\"[\r\n]"
	STDIN "set spot-bin \"a\\x5c\\x5cb\"\\nq\\n")
add_multiline_repl_test(set_cmd-quoted_value_unknown_escape
	"Syntax Error: Unexpected 'q'"
	STDIN "set spot-bin \"a\\x5cqb\"\\nq\\n" NO_FAIL_REGEX)
add_repl_test(set_cmd-quoted_value_without_escape
	"set spot-bin \\\"/a b/.tau/x\\\"" "spot-bin: /a b/\\.tau/x[\r\n]")
# An option only the command line reads is refused, by set and by the flag
# commands, and keeps its value.
add_repl_test(set_cmd-command_line_option_refused "set quit true. get quit"
	"read only when tau starts.*name=quit.*quit: *false" NO_FAIL_REGEX)
add_repl_test(set_cmd-command_line_flag_refused
	"enable experimental. get experimental"
	"read only when tau starts.*name=experimental.*experimental: *false"
	NO_FAIL_REGEX)

# Regression test for AP-N1: set_cmd() used to memoize its setters map in a
# static local, whose lambdas captured the *first* call's `this`/value by
# reference. Every later "set" command in the same session then read those
# stale references instead of its own value. Issuing three "set" commands
# in one session and checking that the last one actually took effect
# catches that regression.
add_repl_test(set_cmd-multiple_in_one_session
	"set status off. set color off. set status on. get status"
	"status:[ ]+true")

# --- numeric limit options ---------------------------------------------------
#
# Unified limit options (2026-08-17): every limit has a CLI and a REPL option;
# 0 means unlimited (spec-size-warn: off), the gc knobs keep raw semantics.
# Each test sets a value and reads it back through the library global the
# algorithm actually consults, so it proves the whole set->api->get chain.

# A count past the CLI's bound (LONG_MAX) is refused, as the CLI refuses it,
# never wrapped (2^64 would wrap to 0, which reads as unlimited).
add_repl_test(set_cmd-count_past_size_max_refused
	"set max-enum-steps 7. set max-enum-steps 18446744073709551616. get max-enum-steps"
	"does not take the value.*name=max-enum-steps.*max-enum-steps: *7" NO_FAIL_REGEX)
add_repl_test(set_cmd-bv_blastdepth
	"set bv-blastdepth 8. get bv-blastdepth" "bv-blastdepth: *8")
add_repl_test(set_cmd-block_squeeze_cap
	"set block-squeeze-cap 64. get block-squeeze-cap" "block-squeeze-cap: *64")
add_repl_test(set_cmd-max_def_passes
	"set max-def-passes 40. get max-def-passes" "max-def-passes: *40")
add_repl_test(set_cmd-max_enum_steps
	"set max-enum-steps 33. get max-enum-steps" "max-enum-steps: *33")
add_repl_test(set_cmd-max_probe_steps
	"set max-probe-steps 44. get max-probe-steps" "max-probe-steps: *44")
add_repl_test(set_cmd-max_probe_steps_unlimited
	"set max-probe-steps 0. get max-probe-steps" "max-probe-steps: *0")
add_repl_test(set_cmd-max_rewrite_rounds
	"set max-rewrite-rounds 21. get max-rewrite-rounds" "max-rewrite-rounds: *21")
add_repl_test(set_cmd-gc_min_size
	"set gc-min-size 512. get gc-min-size" "gc-min-size: *512")
# gc-growth-factor is the one decimal-valued option; its value exercises the
# option_value => (alnum | '.')+ grammar extension.
add_repl_test(set_cmd-gc_growth_factor_decimal
	"set gc-growth-factor 2.5. get gc-growth-factor" "gc-growth-factor: *2.5")
add_repl_test(set_cmd-spec_size_warn
	"set spec-size-warn 4096. get spec-size-warn" "spec-size-warn: *4096")
add_repl_test(set_cmd-max_consistency_subsets
	"set max-consistency-subsets 7. get max-consistency-subsets" "max-consistency-subsets: *7")
add_repl_test(set_cmd-cache_bound
	"set cache-bound 99. get cache-bound" "cache-bound: *99")
add_repl_test(set_cmd-max_cover_products
	"set max-cover-products 17. get max-cover-products" "max-cover-products: *17")
# The two pre-existing numeric options now accept 0 as "unlimited" (they
# rejected 0 before this change, so no meaning was lost).
add_repl_test(set_cmd-block_max_splits_zero_unlimited
	"set block-max-splits 512. set block-max-splits 0. get block-max-splits"
	"block-max-splits: *0")
add_repl_test(set_cmd-block_max_rounds_roundtrip
	"set block-max-rounds 1000. get block-max-rounds" "block-max-rounds: *1000")
add_repl_test(set_cmd-ba_decision_pins_roundtrip
	"set ba-decision-pins 12. get ba-decision-pins" "ba-decision-pins: *12")
add_repl_test(set_cmd-ba_decision_pins_zero_is_none
	"set ba-decision-pins 0. get ba-decision-pins" "ba-decision-pins: *none")

# bv declares case-split-max-tests as its own option, addressed
# bv-case-split-max-tests, present when bv is in the configured pack. The
# command names the option but not the BA, so REQUIRES bv carries the pack
# gate, as bv-blastdepth's family does.
add_repl_test(set_cmd-bv_case_split_max_tests_roundtrip
	"set bv-case-split-max-tests 7. get bv-case-split-max-tests"
	"bv-case-split-max-tests: *7" REQUIRES bv)
add_repl_test(set_cmd-bv_case_split_max_tests_zero_unlimited
	"set bv-case-split-max-tests 7. set bv-case-split-max-tests 0. get bv-case-split-max-tests"
	"bv-case-split-max-tests: *0" REQUIRES bv)
add_repl_test(set_cmd-bv_case_split_max_growth_roundtrip
	"set bv-case-split-max-growth 7. get bv-case-split-max-growth"
	"bv-case-split-max-growth: *7" REQUIRES bv)
add_repl_test(set_cmd-bv_case_split_max_growth_zero_unlimited
	"set bv-case-split-max-growth 7. set bv-case-split-max-growth 0. get bv-case-split-max-growth"
	"bv-case-split-max-growth: *0" REQUIRES bv)
# Numeric options reject flag values and non-numbers.
add_repl_test(set_cmd-max_enum_steps_flag_value_rejected
	"set max-enum-steps on" "does not take the value.*name=max-enum-steps" NO_FAIL_REGEX)
add_repl_test(set_cmd-gc_growth_factor_bad_value_rejected
	"set gc-growth-factor 1..5" "does not take the value.*name=gc-growth-factor" NO_FAIL_REGEX)

# --- bv widening (exact bitvector arithmetic) -------------------------------
# bv-widening is a flag, bv-max-width a count; each round-trips through the
# api setter and back out of `get`. bv-max-width 0 does not mean unlimited:
# it leaves the current cap unchanged (the api setter ignores 0), so setting
# it after a real value reads that value back, not "unlimited".
add_repl_test(set_cmd-bvwidening_on
	"set bv-widening on. get bv-widening" "bv-widening: *true")
add_repl_test(set_cmd-bvwidening_off_again
	"set bv-widening on. set bv-widening off. get bv-widening"
	"bv-widening: *false")
add_repl_test(set_cmd-bvmaxwidth
	"set bv-max-width 64. get bv-max-width" "bv-max-width: *64")
add_repl_test(set_cmd-bvmaxwidth_zero_keeps_current
	"set bv-max-width 64. set bv-max-width 0. get bv-max-width" "bv-max-width: *64")
add_repl_test(set_cmd-bvmaxwidth_flag_value_rejected
	"set bv-max-width on" "does not take the value.*name=bv-max-width" NO_FAIL_REGEX)
add_repl_test(set_cmd-bvmaxwidth_past_size_max_refused
	"set bv-max-width 64. set bv-max-width 18446744073709551680. get bv-max-width"
	"does not take the value.*name=bv-max-width.*bv-max-width: *64" NO_FAIL_REGEX)
add_repl_test(set_cmd-bvmaxwidth_enable_rejected
	"enable bv-max-width" "takes a count, not a flag" NO_FAIL_REGEX)
# The mode actually changes what the decision procedures answer: 16 * 16
# wraps to 0 at 8 bits in the default mode and is 256 -- never 0 -- once the
# exact mode is on, in the same session.
add_repl_test(set_cmd-bvwidening_changes_semantics
	"sat {16}:bv[8] * {16}:bv[8] = {0}:bv[8]. set bv-widening on. sat {16}:bv[8] * {16}:bv[8] = {0}:bv[8]"
	"%1.*: T.*%2.*: F")
# The normalizer caches are keyed on the formula only, so a set that changes a
# semantic option empties them: the second normalize computes again (its scope
# shows the inner steps) instead of answering from the first one's cache.
add_repl_test(set_cmd-option_change_drops_normalizer_cache
	"normalize (x & y) = 0 && x = 0. set lgrs-max-vars 7. normalize (x & y) = 0 && x = 0"
	"lgrs-max-vars: *7[^%]*anti_prenex")
# ... and one that says "no effect" does not
add_repl_test(set_cmd-option_without_effect_keeps_normalizer_cache
	"normalize (x & y) = 0 && x = 0. set cqe-max-clauses 7. normalize (x & y) = 0 && x = 0"
	"cqe-max-clauses: *7.*%1: x = 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|cqe-max-clauses: *7.*anti_prenex")
add_repl_test(set_cmd-ba_option_change_drops_normalizer_cache
	"normalize (x & y) = 0 && x = 0. set bv-definitional-elimination off. normalize (x & y) = 0 && x = 0"
	"bv-definitional-elimination: *false[^%]*anti_prenex")

# set prints the option it changed; these setters had no case.
add_repl_test(set_cmd-preprocessing_off "set preprocessing off" "preprocessing: *false")
add_repl_test(set_cmd-ba_component_factoring_off "set ba-component-factoring off" "ba-component-factoring: *false")
add_repl_test(set_cmd-cqe_max_clauses "set cqe-max-clauses 7" "cqe-max-clauses: *7")
# a flag value that is no on/off spelling leaves the option as it was
add_repl_test(set_cmd-bool_invalid_value "set status maybe"
	"does not take the value.*name=status" NO_FAIL_REGEX)
# std::stod throws on "..", which the grammar admits as a decimal
add_repl_test(set_cmd-gc_growth_factor_not_a_number "set gc-growth-factor .."
	"does not take the value.*name=gc-growth-factor" NO_FAIL_REGEX)
# a BA flag option refuses a value that is no on/off spelling
add_repl_test(set_cmd-ba_flag_invalid_value "set bv-blasting maybe"
	"does not take the value.*name=bv-blasting" REQUIRES bv NO_FAIL_REGEX)
# a count option with a documented range refuses a value outside it, so the
# value `get` shows is the one in force
add_repl_test(set_cmd-fixed_step_split_bits_above_16
	"set ltl-fixed-step-split-max-bits 17" "outside 0\\.\\.16" NO_FAIL_REGEX)
add_repl_test(set_cmd-ltl_max_game_aps_above_30
	"set ltl-max-game-aps 1000" "outside 0\\.\\.30" NO_FAIL_REGEX)
add_repl_test(set_cmd-ltl_max_game_aps_refused_keeps_value
	"set ltl-max-game-aps 12. set ltl-max-game-aps 31. get ltl-max-game-aps"
	"outside 0\\.\\.30.*ltl-max-game-aps: *12" NO_FAIL_REGEX)
add_repl_test(set_cmd-ltl_max_game_aps_in_range
	"set ltl-max-game-aps 30. get ltl-max-game-aps" "ltl-max-game-aps: *30")
# qlt-t3-cap and bv-defelim-max-atoms are clamped to 30 where they are used,
# so a larger value is refused, and 0 shows as 0 (read as 30), not unlimited
add_repl_test(set_cmd-qlt_t3_cap_above_30
	"set qlt-t3-cap 100. get qlt-t3-cap"
	"outside 0\\.\\.30.*qlt-t3-cap: *20" NO_FAIL_REGEX REQUIRES qlt)
add_repl_test(set_cmd-qlt_t3_cap_zero_and_in_range
	"set qlt-t3-cap 0. get qlt-t3-cap. set qlt-t3-cap 30. get qlt-t3-cap"
	"qlt-t3-cap: *0[\r\n].*qlt-t3-cap: *30" NO_FAIL_REGEX REQUIRES qlt)
add_repl_test(set_cmd-bv_defelim_max_atoms_above_30
	"set bv-defelim-max-atoms 100. get bv-defelim-max-atoms"
	"outside 0\\.\\.30.*bv-defelim-max-atoms: *18" NO_FAIL_REGEX REQUIRES bv)
add_repl_test(set_cmd-bv_defelim_max_atoms_zero_and_in_range
	"set bv-defelim-max-atoms 0. get bv-defelim-max-atoms. set bv-defelim-max-atoms 30. get bv-defelim-max-atoms"
	"bv-defelim-max-atoms: *0[\r\n].*bv-defelim-max-atoms: *30"
	NO_FAIL_REGEX REQUIRES bv)
