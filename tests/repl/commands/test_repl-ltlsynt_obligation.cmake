# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

# Every verdict call of ltlsynt leaves out two shortcuts that answer wrongly
# in Spot 2.16 and 2.16.3 (src/backends/spot/spot.tmpl.h): the on-the-fly
# obligation solver (--obligation-synthesis=no), and under Moore semantics
# the direct strategy (--bypass=no). The stub ltlsynt
# (tests/repl/stubs/verdict_options_ltlsynt) refuses a verdict call without
# them, which makes the answer UNKNOWN, and otherwise runs the real one.
# The formulas themselves are checked at the backend in
# tests/unit/test_parse_hoa.cpp ("ltlsynt obligation solver").
if(NOT WIN32)
	set(_verdict_options "TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/verdict_options_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH")
	# a Mealy verdict
	add_raw_repl_test(ltlsynt_obligation-verdict_without_obligation_solver
		"${_verdict_options} ${TAU_RUN} -e \"realizable (G(o2[t]:bv[1] = 1 <-> o3[t+1]:bv[1] = 1)) && (F(o1[t]:bv[1] = i1[t]:bv[1]))\""
		"%1: T\n"
		FAIL_REGEX "UNKNOWN|verdict_options stub|Error|Aborted|core dumped"
		REQUIRES ltlsynt bv)
	# the counter-strategy, a Moore call
	add_raw_repl_test(ltlsynt_obligation-moore_counter_strategy_without_shortcuts
		"${_verdict_options} TAU_LTL_WITNESS=1 ${TAU_RUN} -e \"ltl F (i1[t] = 1)\""
		"=== ENV COUNTER-STRATEGY \\(UNREAL witness\\) ===\n(  p[0-9]+ := [^\n]+\n)*HOA: v1\n"
		FAIL_REGEX "none: |verdict_options stub|Error|Aborted|core dumped"
		REQUIRES ltlsynt)
endif()
