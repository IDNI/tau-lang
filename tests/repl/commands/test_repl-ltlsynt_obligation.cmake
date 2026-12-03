# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

# Every verdict call of ltlsynt leaves out two shortcuts that answer wrongly
# in Spot 2.16 and 2.16.3 (src/backends/spot/spot.tmpl.h): the on-the-fly
# obligation solver (--obligation-synthesis=no), and the direct strategy
# (--bypass=no), which is wrong under Moore semantics. The stub ltlsynt
# (tests/repl/stubs/verdict_options_ltlsynt) refuses a verdict call without
# them, which makes the answer UNKNOWN, and otherwise runs the real one; it
# writes one line per call to the file TAU_STUB_LOG, which each case prints
# after STUBLOG and checks: the stub ran, a call of the expected kind
# succeeded, and no call was refused (so a retry cannot hide a refusal).
# Covered: a Mealy verdict, the Moore counter-strategy, and an AIGER
# export (--aiger --verify). Not covered here: the construction and size
# retries, which the real ltlsynt does not trigger on these formulas; they
# go through the same argument list in synthesize_once. The formulas
# themselves are checked at the backend in tests/unit/test_parse_hoa.cpp
# ("ltlsynt obligation solver").
if(NOT WIN32)
	set(_verdict_options "TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/verdict_options_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH")
	set(_no_refusal "verdict_options stub|result=refused|UNKNOWN|Error|Aborted|core dumped")
	# a Mealy verdict
	add_raw_repl_test(ltlsynt_obligation-verdict_without_obligation_solver
		"l=$(mktemp) && TAU_STUB_LOG=$l ${_verdict_options} ${TAU_RUN} -e \"realizable (G(o2[t]:bv[1] = 1 <-> o3[t+1]:bv[1] = 1)) && (F(o1[t]:bv[1] = i1[t]:bv[1]))\"; echo STUBLOG; cat $l; rm -f $l"
		"%1: T\n.*STUBLOG\n(call [^\n]*\n)*call kind=verdict semantics=Mealy aiger=no result=ok\n"
		FAIL_REGEX "${_no_refusal}"
		REQUIRES ltlsynt bv)
	# the counter-strategy, a Moore call
	add_raw_repl_test(ltlsynt_obligation-moore_counter_strategy_without_shortcuts
		"l=$(mktemp) && TAU_STUB_LOG=$l ${_verdict_options} TAU_LTL_WITNESS=1 ${TAU_RUN} -e \"ltl F (i1[t] = 1)\"; echo STUBLOG; cat $l; rm -f $l"
		"=== ENV COUNTER-STRATEGY \\(UNREAL witness\\) ===\n(  p[0-9]+ := [^\n]+\n)*HOA: v1\n.*STUBLOG\n(call [^\n]*\n)*call kind=verdict semantics=Moore aiger=no result=ok\n"
		FAIL_REGEX "none: |${_no_refusal}"
		REQUIRES ltlsynt)
	# an AIGER export
	add_raw_repl_test(ltlsynt_obligation-aiger_export_without_obligation_solver
		"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] >= i1[t]:bv[1])\\n' > $d/s.tau && TAU_STUB_LOG=$d/log ${_verdict_options} ${TAU_RUN} gen --aiger $d/s.tau; echo STUBLOG; cat $d/log; ls $d; rm -rf $d"
		"STUBLOG\n(call [^\n]*\n)*call kind=verdict semantics=Mealy aiger=yes result=ok\n(call [^\n]*\n)*log\ns\\.aag\n"
		FAIL_REGEX "${_no_refusal}"
		REQUIRES hostfs bv ltlsynt)
endif()
