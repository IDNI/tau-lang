# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

# A verdict call of ltlsynt is not decomposed unless ltl-decompose is yes:
# the decomposition of Spot 2.16 and 2.16.3 can drop an assumption the
# system can break (src/backends/spot/spot.tmpl.h). The stub ltlsynt
# (tests/repl/stubs/decompose_ltlsynt) refuses a verdict call without
# --decompose=$TAU_STUB_DECOMPOSE (default no), which makes the answer
# UNKNOWN, and otherwise runs the real one. The formula itself is checked
# at the backend in tests/unit/test_parse_hoa.cpp ("ltlsynt
# decomposition").
if(NOT WIN32)
	set(_decompose "TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/decompose_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH")
	set(_spec "realizable (G(o2[t]:bv[1] = 1 <-> o3[t+1]:bv[1] = 1)) && (F(o1[t]:bv[1] = i1[t]:bv[1]))")
	add_raw_repl_test(ltlsynt_decompose-off_by_default
		"${_decompose} ${TAU_RUN} -e \"${_spec}\""
		"%1: T\n"
		FAIL_REGEX "UNKNOWN|decompose stub|Error|Aborted|core dumped"
		REQUIRES ltlsynt bv)
	add_raw_repl_test(ltlsynt_decompose-yes_is_passed
		"TAU_STUB_DECOMPOSE=yes ${_decompose} ${TAU_RUN} -e \"set ltl-decompose yes. ${_spec}\""
		"%1: T\n"
		FAIL_REGEX "UNKNOWN|decompose stub|Error|Aborted|core dumped"
		REQUIRES ltlsynt bv)
endif()
