# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

# A verdict call of ltlsynt is not decomposed unless ltl-decompose is yes:
# the decomposition of Spot 2.16 and 2.16.3 can drop an assumption the
# system can break (src/backends/spot/spot.tmpl.h). The stub ltlsynt
# (tests/repl/stubs/decompose_ltlsynt) refuses a verdict call without
# --decompose=$TAU_STUB_DECOMPOSE (default no), which makes the answer
# UNKNOWN, and otherwise runs the real one; it writes one line per call to
# the file TAU_STUB_LOG, which each case prints after STUBLOG and checks:
# the stub ran, a call of the expected kind succeeded with the expected
# value, and no call was refused (so a retry cannot hide a refusal).
# Covered: a Mealy verdict with the default and with ltl-decompose yes,
# the Moore counter-strategy, and an AIGER export (--aiger --verify). Not
# covered here: the construction and size retries, which the real ltlsynt
# does not trigger on these formulas; they go through the same argument
# list in synthesize_once. The formula itself is checked at the backend in
# tests/unit/test_parse_hoa.cpp ("ltlsynt decomposition").
if(NOT WIN32)
	set(_decompose "TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/decompose_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH")
	set(_no_refusal "decompose stub|result=refused|UNKNOWN|Error|Aborted|core dumped")
	set(_spec "realizable (G(o2[t]:bv[1] = 1 <-> o3[t+1]:bv[1] = 1)) && (F(o1[t]:bv[1] = i1[t]:bv[1]))")
	add_raw_repl_test(ltlsynt_decompose-off_by_default
		"l=$(mktemp) && TAU_STUB_LOG=$l ${_decompose} ${TAU_RUN} -e \"${_spec}\"; echo STUBLOG; cat $l; rm -f $l"
		"%1: T\n.*STUBLOG\n(call [^\n]*\n)*call kind=verdict semantics=Mealy aiger=no decompose=no result=ok\n"
		FAIL_REGEX "${_no_refusal}"
		REQUIRES ltlsynt bv)
	add_raw_repl_test(ltlsynt_decompose-yes_is_passed
		"l=$(mktemp) && TAU_STUB_LOG=$l TAU_STUB_DECOMPOSE=yes ${_decompose} ${TAU_RUN} -e \"set ltl-decompose yes. ${_spec}\"; echo STUBLOG; cat $l; rm -f $l"
		"%1: T\n.*STUBLOG\n(call [^\n]*\n)*call kind=verdict semantics=Mealy aiger=no decompose=yes result=ok\n"
		FAIL_REGEX "${_no_refusal}"
		REQUIRES ltlsynt bv)
	# the counter-strategy, a Moore call
	add_raw_repl_test(ltlsynt_decompose-moore_counter_strategy
		"l=$(mktemp) && TAU_STUB_LOG=$l ${_decompose} TAU_LTL_WITNESS=1 ${TAU_RUN} -e \"ltl F (i1[t] = 1)\"; echo STUBLOG; cat $l; rm -f $l"
		"=== ENV COUNTER-STRATEGY \\(UNREAL witness\\) ===\n(  p[0-9]+ := [^\n]+\n)*HOA: v1\n.*STUBLOG\n(call [^\n]*\n)*call kind=verdict semantics=Moore aiger=no decompose=no result=ok\n"
		FAIL_REGEX "none: |${_no_refusal}"
		REQUIRES ltlsynt)
	# an AIGER export
	add_raw_repl_test(ltlsynt_decompose-aiger_export
		"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] >= i1[t]:bv[1])\\n' > $d/s.tau && TAU_STUB_LOG=$d/log ${_decompose} ${TAU_RUN} gen --aiger $d/s.tau; echo STUBLOG; cat $d/log; ls $d; rm -rf $d"
		"STUBLOG\n(call [^\n]*\n)*call kind=verdict semantics=Mealy aiger=yes decompose=no result=ok\n(call [^\n]*\n)*log\ns\\.aag\n"
		FAIL_REGEX "${_no_refusal}"
		REQUIRES hostfs bv ltlsynt)
endif()
