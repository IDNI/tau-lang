#
# Paths of the Boolean-algebra plugins that the other files leave unreached:
# the nlang oracle against a local stub endpoint and nlang's structural
# folds, and the bitvector, qlt, hsb, qint and tau algebras on inputs that
# take their less common branches.
#

include(add_repl_test)
include(tau_repl_pack)

# nlang with no API key: the structural folds decide what they can, and any
# other question is the configuration error that names the key, never a
# default answer and never UNKNOWN.
set(_ba_paths_no_key TAU_NLANG_PROVIDER= TAU_NLANG_ENDPOINT= TAU_NLANG_MODEL=
	TAU_NLANG_API_KEY= OPENAI_API_KEY= ANTHROPIC_API_KEY= TAU_NLANG_EFFORT=)
add_repl_test(ba_paths-nlang_structural_folds_without_a_key
	"n {(it rains) or (not (it rains))}:nlang. n {(it rains) and (not (it rains))}:nlang. n {(nothing) and (it rains)}:nlang. n {(everything) or (it rains)}:nlang"
	": 1:nlang[\r\n].*: 0:nlang[\r\n].*: 0:nlang[\r\n].*: 1:nlang[\r\n]"
	ENV ${_ba_paths_no_key})
# The same tautology under 10000 nots has a parse tree of 20000 levels,
# which the parser shapes with a stack frame per level. The CLI reads on a
# stack of 1 GiB (main.cpp), and the depth limit follows the stack of the
# reading thread, so it is read and folds to 1, as under 100 nots: a fixed
# limit of 10000 levels, sized for 8 MiB, refused it. Windows and wasm keep
# the fixed 16 MiB stack they link, and the line is too long for a Windows
# command line.
if(NOT WIN32 AND NOT EMSCRIPTEN)
	string(REPEAT "not (" 10000 _deep_nots_open)
	string(REPEAT ")" 10000 _deep_nots_close)
	add_repl_test(ba_paths-nlang_nested_10000_deep_folds
		"n {${_deep_nots_open}(it rains) or (not (it rains))${_deep_nots_close}}:nlang"
		": 1:nlang[\r\n]"
		FAIL_REGEX "too deep to be read|core dumped|Segmentation fault"
		TIMEOUT 300 ENV ${_ba_paths_no_key})
endif()
# control: under 100 nots it still folds to 1 with no key
string(REPEAT "not (" 100 _nots_open)
string(REPEAT ")" 100 _nots_close)
add_repl_test(ba_paths-nlang_nested_100_deep_folds
	"n {${_nots_open}(it rains) or (not (it rains))${_nots_close}}:nlang"
	": 1:nlang[\r\n]" FAIL_REGEX "too deep to be read|core dumped|Segmentation fault"
	ENV ${_ba_paths_no_key})
# nlang is defunct: a command that uses a constant or a type of it warns, and
# its answer stays the same
add_repl_test(ba_paths-nlang_constant_warns_that_it_is_defunct
	"sat {it rains}:nlang = {it rains}:nlang"
	"nlang is defunct: do not rely on it"
	ENV ${_ba_paths_no_key} REQUIRES nlang)
add_repl_test(ba_paths-nlang_type_warns_that_it_is_defunct
	"solve x:nlang < {it rains}:nlang && x != 0"
	"nlang is defunct: do not rely on it"
	NO_FAIL_REGEX ENV ${_ba_paths_no_key} REQUIRES nlang)
set(_nlang_no_key "the nlang oracle has no API key: set nlang-api-key")
# A literal reads its connectives through the folds, so `(nothing) or (it
# rains)` is the atom itself and its equality with it needs no key.
add_repl_test(ba_paths-nlang_join_with_nothing_is_its_operand_without_a_key
	"sat {(nothing) or (it rains)}:nlang = {it rains}:nlang"
	"%1: T[\r\n]" FAIL_REGEX "no API key|UNKNOWN|%1: F"
	ENV ${_ba_paths_no_key} REQUIRES nlang)
# control: a join the structure does not settle still asks the oracle
add_repl_test(ba_paths-nlang_join_of_two_atoms_still_asks_without_a_key
	"sat {(it pours) or (it rains)}:nlang = {it rains}:nlang"
	"${_nlang_no_key}" FAIL_REGEX "%1: [TF]|UNKNOWN"
	ENV ${_ba_paths_no_key} REQUIRES nlang)
add_repl_test(ba_paths-nlang_open_constant_without_a_key_names_the_key
	"n {it rains}:nlang" "${_nlang_no_key}" FAIL_REGEX "UNKNOWN"
	ENV ${_ba_paths_no_key})
# a contradiction the structure does not show is not taken as satisfiable
add_repl_test(ba_paths-nlang_contradiction_without_a_key_names_the_key
	"sat {it rains and it does not rain}:nlang != 0"
	"${_nlang_no_key}" FAIL_REGEX "%1: T|UNKNOWN" ENV ${_ba_paths_no_key})
# asked several times, printed once
add_raw_repl_test(ba_paths-nlang_missing_key_printed_once
	"env TAU_NLANG_PROVIDER= TAU_NLANG_ENDPOINT= TAU_NLANG_MODEL= TAU_NLANG_API_KEY= OPENAI_API_KEY= ANTHROPIC_API_KEY= TAU_NLANG_EFFORT= ${TAU_RUN} -c false -B false -e 'sat {it rains and it does not rain}:nlang != 0' 2>&1 | grep -c 'has no API key'; echo end"
	"^1\nend" NO_FAIL_REGEX REQUIRES nlang)
add_repl_test(ba_paths-nlang_stronger_statement_without_a_key
	"solve x:nlang < {it rains}:nlang && x != 0"
	"${_nlang_no_key}" FAIL_REGEX "x := |UNKNOWN" ENV ${_ba_paths_no_key})

# nlang against tests/repl/stubs/nlang_llm/server.py, which serves one mode
# on a free loopback port and points tau at it. Its header lists the modes
# and the fixed world the oracle questions are answered from.
find_program(TAU_PYTHON3_PROGRAM python3)
if(NOT CMAKE_HOST_WIN32 AND TAU_PYTHON3_PROGRAM)
	set(_nlang_stub "${CMAKE_CURRENT_SOURCE_DIR}/../stubs/nlang_llm/server.py")
	# add_nlang_stub_test(<name> <mode> <flags> <cmds> <regex> [options...])
	function(add_nlang_stub_test name mode flags cmds regex)
		add_raw_repl_test(ba_paths-nlang_stub-${name}
			"\"${TAU_PYTHON3_PROGRAM}\" -I \"${_nlang_stub}\" ${mode} -- ${TAU_RUN} ${flags} -e \"${cmds}\""
			"${regex}" ${ARGN})
	endfunction()

	# decomposition, contradiction, tautology, a disjunction with a
	# negation, and braces that hold no JSON
	add_nlang_stub_test(openai_world openai ""
		"n {it rains and it pours}:nlang. n {a square circle exists}:nlang. n {it is always so}:nlang. n {it rains or it pours}:nlang. n {mind the braces}:nlang"
		"{ \\(it rains\\) and \\(it pours\\) }:nlang.*: 0:nlang[\r\n].*: 1:nlang[\r\n].*{ \\(it rains\\) or \\(not \\(it pours\\)\\) }:nlang.*{ mind the braces }:nlang")
	# a decomposition with one malformed node is not taken in part: the
	# statement stays one atom, which is kept, so it is asked once
	add_nlang_stub_test(malformed_decomposition_keeps_the_statement openai ""
		"n {it rains unless it pours}:nlang. n {it rains unless it pours}:nlang"
		"{ it rains unless it pours }:nlang"
		FAIL_REGEX "Error|\\(it rains\\) or|stub: decompose it rains unless it pours[\r\n].*stub: decompose it rains unless it pours[\r\n]")
	# braces in the prose before the object do not hide it
	add_nlang_stub_test(braces_before_the_decomposition openai ""
		"n {it rains plus it pours}:nlang"
		"{ \\(it rains\\) and \\(it pours\\) }:nlang")
	# a reply cut at the endpoint's own length limit (openai sends no
	# nlang-max-tokens) is no answer; a reply cut at nlang-max-tokens is the
	# user's limit, tested below
	add_nlang_stub_test(reply_cut_at_the_length_limit_is_unanswered length ""
		"n {it rains and it pours}:nlang"
		"the nlang oracle did not answer the question \\(the reply holds no answer: the reply stopped with length"
		FAIL_REGEX "{ \\(it rains\\) and \\(it pours\\) }|UNKNOWN")
	# a reply with no yes or no is no answer, and is not kept: the second
	# question is asked again
	add_nlang_stub_test(answer_without_yes_or_no_is_no_answer openai ""
		"n {i am unsure}:nlang. n {i am unsure}:nlang"
		"stub: empty i am unsure[\r\n].*stub: empty i am unsure[\r\n].*the nlang oracle did not answer the question \\(the reply is not a plain yes or no"
		FAIL_REGEX "UNKNOWN")
	# a reply that begins with no and goes on is not a no: the oracle did
	# not answer, so no question (is it a tautology) is asked after it. The
	# tautology question may come before it, and is answered no.
	add_nlang_stub_test(hedged_answer_is_no_answer openai ""
		"n {a hedge grows}:nlang"
		"stub: empty a hedge grows[\r\n].*the nlang oracle did not answer the question \\(the reply is not a plain yes or no"
		FAIL_REGEX "stub: empty a hedge grows[\r\n].*stub: universal a hedge grows|UNKNOWN")
	# a statement cannot close the quotes around it in a prompt
	add_nlang_stub_test(statement_with_quotes_reaches_the_oracle_whole openai ""
		"n {it's a 'square circle' \\\"really\\\"}:nlang"
		"stub: empty it's a 'square circle' .really.[\r\n].*: 0:nlang[\r\n]" NO_FAIL_REGEX)
	add_nlang_stub_test(anthropic_world anthropic ""
		"n {it rains and it pours}:nlang. n {a square circle exists}:nlang. n {it is always so}:nlang"
		"{ \\(it rains\\) and \\(it pours\\) }:nlang.*: 0:nlang[\r\n].*: 1:nlang[\r\n]")
	# the splitter asks for a stronger statement once and trims it; a second
	# solve asks nothing again
	add_nlang_stub_test(stronger_statement_is_asked_once openai ""
		"solve x:nlang < {it rains}:nlang && x != 0. solve x:nlang < {it rains}:nlang && x != 0"
		"x := { \\(it rains\\) and \\(\\(it rains\\) and \\(not \\(it rains heavily\\)\\)\\) }:nlang"
		FAIL_REGEX "Error|stub: stronger it rains[\r\n].*stub: stronger it rains[\r\n]|stub: decompose it rains[\r\n].*stub: decompose it rains[\r\n]")
	# a stronger statement that trims to nothing is no answer
	add_nlang_stub_test(stronger_statement_of_dots_is_no_answer openai ""
		"solve x:nlang < {count the dots}:nlang && x != 0"
		"the nlang oracle did not answer the question \\(the reply is empty"
		FAIL_REGEX "x := |UNKNOWN")
	# every reply that holds no answer is an error that says so, never a
	# constant and never UNKNOWN
	set(_no_answer "the nlang oracle did not answer the question \\(")
	set(_decided "{ \\(it rains\\) and \\(it pours\\) }|UNKNOWN")
	add_nlang_stub_test(http_status_is_unanswered status:503 ""
		"n {it rains and it pours}:nlang"
		"${_no_answer}the endpoint answered HTTP 503"
		FAIL_REGEX "${_decided}")
	add_nlang_stub_test(reply_not_json_is_unanswered badjson ""
		"n {it rains and it pours}:nlang"
		"${_no_answer}the reply holds no answer: the reply is not JSON"
		FAIL_REGEX "${_decided}")
	add_nlang_stub_test(reply_without_choices_is_unanswered nochoices ""
		"n {it rains and it pours}:nlang"
		"${_no_answer}the reply holds no answer: the reply has no choices"
		FAIL_REGEX "${_decided}")
	add_nlang_stub_test(error_without_message_is_unanswered typeerror ""
		"n {it rains and it pours}:nlang"
		"${_no_answer}the reply holds no answer: the endpoint reported an error"
		FAIL_REGEX "${_decided}")
	add_nlang_stub_test(refusal_is_unanswered refusal ""
		"n {it rains and it pours}:nlang"
		"${_no_answer}the reply holds no answer: the reply stopped with refusal"
		FAIL_REGEX "${_decided}")
	# a request that nlang-http-timeout stops, and a reply cut at
	# nlang-max-tokens, reached a limit the user set, which the error names
	set(_limit_reached "was reached before the nlang oracle answered")
	set(_timeout_reached
		"the time limit nlang-http-timeout \\(1 s\\) ${_limit_reached}")
	add_nlang_stub_test(timeout_is_the_users_limit slow
		"--nlang-http-timeout 1"
		"n {it rains and it pours}:nlang"
		"${_timeout_reached}"
		FAIL_REGEX "${_decided}|did not answer the question" TIMEOUT 120)
	add_nlang_stub_test(reply_cut_at_max_tokens_is_the_users_limit maxtokens
		"--nlang-max-tokens 64"
		"n {it rains and it pours}:nlang"
		"the token limit nlang-max-tokens \\(64\\) ${_limit_reached}"
		FAIL_REGEX "${_decided}|did not answer the question" TIMEOUT 120)
	# nlang-http-timeout is a time limit the user sets. The program of the
	# verdict asks the oracle at step 0, so the self-check meets that limit
	# there, and the answer is the limit's own error, as for any time limit
	# met during the check, not Tau contradicting itself.
	add_nlang_stub_test(self_check_meets_the_timeout slow
		"--nlang-http-timeout 1"
		"sat !(T S (o1[t]:nlang != {it rains}:nlang))"
		"${_timeout_reached}"
		FAIL_REGEX "contradicts itself|%1: [TF]" TIMEOUT 120
		REQUIRES ltlsynt)
endif()

# bv constants written with a 0x, 0X, 0b or 0B prefix read as #x and #b
add_repl_test(ba_paths-bv_literal_prefixes
	"n x:bv[8] = {0x1F}:bv[8]. n y:bv[8] = {0b101}:bv[8]. n z:bv[8] = {0X1f}:bv[8]. n w:bv[8] = {0B11}:bv[8]"
	"x = { 31 }:bv\\[8\\].*y = { 5 }:bv\\[8\\].*z = { 31 }:bv\\[8\\].*w = { 3 }:bv\\[8\\]")
# predicate blasting declines a shift or a division by a variable, so the
# atom keeps its operator
add_repl_test(ba_paths-bv_blasting_declines_a_shift_by_a_variable
	"n ex y:bv[8] (x:bv[8] << y) = { 4 }:bv[8]"
	"ex b1 x<<b1 = { 4 }:bv\\[8\\]"
	FLAGS --preprocessing true --bv-bitblast-max-width 0)
# the all-ones constant, which the hooks print as 1, is a divisor like any
# other: the quotient is 1 at 7 and 0 below it
add_repl_test(ba_paths-bv_all_ones_divisor
	"normalize ex x:bv[3] (x / {7}:bv[3] = y:bv[3] && x > {6}:bv[3])"
	"%1: y = \\{ 1 \\}:bv\\[3\\][\r\n]" FAIL_REGEX "Error"
	FLAGS --bv-widening false)
add_repl_test(ba_paths-bv_blasting_reads_an_all_ones_multiplier
	"normalize ex x:bv[3] (x * {7}:bv[3] = y:bv[3] && x < {2}:bv[3])"
	"%1: [^\r\n]*y" FAIL_REGEX "%1: ex |Error"
	FLAGS --preprocessing true --bv-widening false)
add_repl_test(ba_paths-bv_blasting_all_ones_values
	"sat ex x:bv[3] (x = {7}:bv[3] && x / {7}:bv[3] = {1}:bv[3]). sat ex x:bv[3] (x = {3}:bv[3] && x * {7}:bv[3] = {5}:bv[3]). sat ex x:bv[3] (x = {7}:bv[3] && x % {7}:bv[3] != 0)"
	": T[\r\n].*: T[\r\n].*: F[\r\n]"
	FLAGS --preprocessing true --bv-widening false)
add_repl_test(ba_paths-bv_blasting_declines_a_division_by_a_variable
	"n ex y:bv[8] (x:bv[8] / y) = { 4 }:bv[8]"
	"ex b1 x/b1 = { 4 }:bv\\[8\\]"
	FLAGS --preprocessing true --bv-bitblast-max-width 0)

# A bare 0 or 1 in a qlt term is the rational, not an end of the order.
add_repl_test(ba_paths-qlt_qelim_bare_zero_is_a_bound
	"qelim ex x:qlt (0 < x && x < y:qlt)"
	"%1[^\r\n]*: \\{ 0 \\}:qlt < y|%1[^\r\n]*: y > \\{ 0 \\}:qlt" NO_TRACE)
add_repl_test(ba_paths-qlt_qelim_below_bare_zero_exists
	"qelim ex x:qlt (x < 0 && x < y:qlt)" "%1[^\r\n]*: T[\r\n]" NO_TRACE)

# qint endpoints: an exponent scales the mantissa, a value past 64 bits is
# kept exactly, an exponent past 10000 does not parse, and an interval closes
# with `)`
add_repl_test(ba_paths-qint_exponent_endpoints
	"n x:qint = {[1.5e2, 2e2)}:qint" "x = { \\[150, 200\\) }:qint")
add_repl_test(ba_paths-qint_endpoints_past_64_bits
	"n x:qint = {[1e30, 2e30)}:qint"
	"x = { \\[1000000000000000000000000000000, 2000000000000000000000000000000\\) }:qint")
add_repl_test(ba_paths-qint_exponent_out_of_range
	"n x:qint = {[1e10001, 2e10001)}:qint"
	"Unable to parse { \\[1e10001, 2e10001\\) } as a constant of type qint" NO_FAIL_REGEX)
add_repl_test(ba_paths-qint_closed_interval_is_a_syntax_error
	"n x:qint = {[1, 2]}:qint" "Syntax Error: Unexpected '\\]'" NO_FAIL_REGEX)
# an interval whose lower end is not below its upper end is empty
add_repl_test(ba_paths-qint_empty_interval
	"n x:qint = {[2, 1)}:qint" "Empty qint interval" NO_FAIL_REGEX)

# a tau constant with its own recurrence relation joins and meets other
# constants: {f(y) := y = 0. ex x f(x).} is T
add_repl_test(ba_paths-tau_constant_with_a_definition
	"n {f(y) := y = 0. ex x f(x).}:tau & {ex z z = 0.}:tau. n {f(y) := y = 0. ex x f(x).}:tau | {all z z = 0.}:tau"
	"%1[^\r\n]*: 1[\r\n].*%1[^\r\n]*: 1[\r\n]")

# A rule written inside a constant reads back, so the constant starts at step 1
# and meets the others only from there on: no program keeps o1 at 0 from step 0
# and has o1[0] = 1. The three groupings of one meet agree.
foreach(_case IN ITEMS
		"first|({ G o1[t]:sbf = 0 }:tau & @Q@) & {o1[0]:sbf = 1}:tau"
		"last|{ G o1[t]:sbf = 0 }:tau & (@Q@ & {o1[0]:sbf = 1}:tau)"
		"apart|{o1[0]:sbf = 1}:tau & ({ G o1[t]:sbf = 0 }:tau & @Q@)")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _meet)
	string(REPLACE "@Q@" "{ q(x:sbf) := o2[t-1]:sbf = x. G q(0:sbf) }:tau"
		_meet "${_meet}")
	add_repl_test(ba_paths-tau_constant_rule_reads_back_${_name}
		"sat ${_meet} != 0" "%1: F[\r\n]" NO_TRACE REQUIRES ltlsynt)
endforeach()

# `< 1` and `= 1` of a formula ask whether its complement is 0, that no
# program meets its negation, not whether every trace meets it: the environment
# keeps i1 at 0, but no program makes it.
add_repl_test(ba_paths-tau_constant_over_an_input_is_one
	"n {F i1[t]:sbf = 1}:tau = 1" "%1: T[\r\n]" NO_TRACE)
add_repl_test(ba_paths-tau_constant_over_an_input_is_not_below_one
	"n {F i1[t]:sbf = 1}:tau < 1" "%1: F[\r\n]" NO_TRACE)
add_repl_test(ba_paths-tau_constant_over_an_input_not_below_one
	"n {F i1[t]:sbf = 1}:tau !< 1" "%1: T[\r\n]" NO_TRACE)

# An indexed recurrence inside a tau constant reaches its base case, as it
# does at top level, and one without a base case ends instead of hanging.
add_repl_test(ba_paths-tau_constant_indexed_recurrence
	"n {g[n](y) := g[n-1](y). g[0](y) := y = 0. ex x g[1](x).}:tau"
	"%1[^\r\n]*: 1" NO_TRACE TIMEOUT 60)
add_repl_test(ba_paths-tau_constant_indexed_recurrence_without_base_case
	"n {g[n](y) := g[n-1](y). g[2](x).}:tau"
	"semantic error" NO_TRACE NO_FAIL_REGEX TIMEOUT 60)

# Between several bounds with one side strict the interval is empty or
# infinite, so an excluded point does not keep the quantifier.
add_repl_test(ba_paths-qlt_qelim_several_lower_bounds
	"qelim ex x:qlt (y:qlt < x && w:qlt < x && x < z:qlt && x != {1}:qlt)"
	"%1[^\r\n]*: y:qlt < z && w:qlt < z" NO_TRACE FAIL_REGEX "ex b")
# with every bound closed and one upper bound the single-point case is
# exact: the point z must not be the excluded 1 unless the interval is wider
add_repl_test(ba_paths-qlt_qelim_closed_bounds_keep_the_point
	"qelim ex x:qlt (y:qlt <= x && w:qlt <= x && x <= z:qlt && x != {1}:qlt)"
	"%1[^\r\n]*: z:qlt !< y && z:qlt !< w && \\(z != \\{ 1 \\}:qlt \\|\\| y:qlt < z && w:qlt < z\\)[\r\n]" NO_TRACE
	FAIL_REGEX "ex b|Error")
# qlt eliminates one variable at a time; a binder of another variable at the
# top of the conjuncts it reads is one of them, not that variable's
# quantifier. `ex w all z (...)` is T (w = y), not `all w (...)`; the
# bounds on w under `ex z` stay (w lies in [0, 1)), and with w > 3 as well
# there is no w.
add_repl_test(ba_paths-qlt_qelim_binder_of_another_variable
	"qelim ex y:qlt ex w:qlt all z:qlt (z:qlt <= y:qlt || y = z || y = w:qlt)"
	"%1[^\r\n]*: T[\r\n]" NO_TRACE)
add_repl_test(ba_paths-qlt_qelim_keeps_bounds_under_another_binder
	"qelim ex y:qlt (w:qlt != {9}:qlt && ex z:qlt (z:qlt = w:qlt && {0}:qlt <= w && w < {1}:qlt && z:qlt < y:qlt))"
	"%1[^\r\n]*: w !< \\{ 0 \\}:qlt && w < \\{ 1 \\}:qlt && w != \\{ 9 \\}:qlt[\r\n]" NO_TRACE)
add_repl_test(ba_paths-qlt_qelim_bounds_under_another_binder_refute
	"qelim ex w:qlt (w:qlt > {3}:qlt && ex y:qlt (w:qlt != {9}:qlt && ex z:qlt (z:qlt = w:qlt && {0}:qlt <= w && w < {1}:qlt && z:qlt < y:qlt)))"
	"%1[^\r\n]*: F[\r\n]" NO_TRACE)
# The same through sat, valid and normalize, which the anti-prenex
# elimination sends through qlt's elimination of each variable of a block.
add_repl_test(ba_paths-qlt_sat_binder_of_another_variable
	"sat ex y:qlt ex w:qlt all z:qlt (z:qlt <= y:qlt || y = z || y = w:qlt)"
	"%1[^\r\n]*: T[\r\n]" NO_TRACE)
add_repl_test(ba_paths-qlt_valid_negated_binder_of_another_variable
	"valid !(ex y:qlt ex w:qlt all z:qlt (z:qlt <= y:qlt || y = z || y = w:qlt))"
	"%1[^\r\n]*: F[\r\n]" NO_TRACE)
add_repl_test(ba_paths-qlt_valid_open_binder_of_another_variable
	"valid ex y:qlt all z:qlt (z:qlt <= y:qlt || y = z || y = w:qlt)"
	"%1[^\r\n]*: T[\r\n]" NO_TRACE)
add_repl_test(ba_paths-qlt_normalize_keeps_bounds_under_another_binder
	"normalize ex y:qlt (w:qlt != {9}:qlt && ex z:qlt (z:qlt = w:qlt && {0}:qlt <= w && w < {1}:qlt && z:qlt < y:qlt))"
	"%1[^\r\n]*: w !< \\{ 0 \\}:qlt && w < \\{ 1 \\}:qlt && w != \\{ 9 \\}:qlt[\r\n]" NO_TRACE)
add_repl_test(ba_paths-qlt_sat_bounds_under_another_binder_refute
	"sat ex w:qlt (w:qlt > {3}:qlt && ex y:qlt (w:qlt != {9}:qlt && ex z:qlt (z:qlt = w:qlt && {0}:qlt <= w && w < {1}:qlt && z:qlt < y:qlt)))"
	"%1[^\r\n]*: F[\r\n]" NO_TRACE)
# a width bv does not take is refused where it is written, with the range,
# before anything is stored; a missing one is named as missing
add_repl_test(ba_paths-bv_width_out_of_range
	"sat ex x:bv[0] x = 0"
	"a bitvector width is a number from 1 to 65535 \\(value=bv\\[0\\]\\)" NO_FAIL_REGEX)
add_multiline_repl_test(ba_paths-bv_width_zero_not_stored
	"a bitvector width is a number from 1 to 65535[^~]*history is empty"
	"x:bv[0]" "history" NO_FAIL_REGEX)
add_repl_test(ba_paths-bv_width_above_range "whatis x:bv[65536]"
	"a bitvector width is a number from 1 to 65535 \\(value=bv\\[65536\\]\\)"
	FAIL_REGEX "BA type" NO_TRACE)
add_repl_test(ba_paths-bv_width_largest "whatis x:bv[65535]"
	"BA type: :bv\\[65535\\]" NO_TRACE)
add_repl_test(ba_paths-bv_width_zero_cast "n (bv[0]) x:bv[8] = 0"
	"a bitvector width is a number from 1 to 65535"
	FAIL_REGEX "get_bv_width|%1" NO_TRACE)
add_raw_repl_test(ba_paths-bv_width_zero_exit_status
	"out=$(${TAU_RUN} -b false --error-quits -e \"x:bv[0]\" 2>&1); echo \"exit=$? $out\""
	"^exit=1 .*a bitvector width is a number from 1 to 65535" NO_FAIL_REGEX)
# a family that takes no parameter refuses one: sbf[8] is no new type
add_repl_test(ba_paths-parameter_on_a_type_that_takes_none
	"n x:sbf[8] = 0" "Incomplete type :sbf\\[8\\] .*The parameter is not one the type takes"
	NO_FAIL_REGEX)
add_repl_test(ba_paths-bv_width_missing
	"sat ex x:bv x = 0"
	"Incomplete type :bv .*The type needs a parameter" NO_FAIL_REGEX)
# an hsb constant prints with the digits of its exact value; the two
# conjuncts may print in either order
add_repl_test(ba_paths-hsb_constant_prints_every_digit
	"n o1[t]:hsb = {x[0] < 1.0000001}:hsb && o2[t]:hsb = {x[0] < 1.0000002}:hsb"
	"x\\[0\\] - 1\\.0000001 < 0 .*x\\[0\\] - 1\\.0000002 < 0|x\\[0\\] - 1\\.0000002 < 0 .*x\\[0\\] - 1\\.0000001 < 0" NO_TRACE)

# Over inputs no program forces `G i1 = 0` nor its complement, so both are 0 of
# type tau and their join is 1: that the difference of two terms is 0 does not
# order them, and q does not leave as a variable that only raises or lowers the
# truth.
add_repl_test(ba_paths-tau_join_with_a_constant_over_an_input
	"n all q:tau (q | {always i1[t]:sbf = 0}:tau) = 0" "%1: F[\r\n]")
add_repl_test(ba_paths-tau_ring_sum_with_a_constant_over_an_input
	"n ex q:tau ({always i1[t]:sbf = 0}:tau ^ q:tau) != 0" "%1: T[\r\n]")
add_repl_test(ba_paths-tau_meet_with_a_constant_over_an_input
	"n all q:tau (q & {always i1[t]:sbf = 0}:tau) = 0" "%1: T[\r\n]")
