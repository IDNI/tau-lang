include(add_repl_test)

#
# The nestings of two temporal operators the other suites leave out: for each,
# a formula Spot finds realizable and one it does not, neither of them valid.
# tests/sweep/ltl_sweep.py checks every such formula and the normal forms.
#

set(_o "o1[t]:bv[1] = 1")
set(_i "i1[t]:bv[1] = 1")

# ltl_interplay(<outer> <inner> <realizable formula> <unrealizable formula>)
function(ltl_interplay outer inner real unreal)
	foreach(_case "T|${real}" "F|${unreal}")
		string(REPLACE "|" ";" _parts "${_case}")
		list(GET _parts 0 _verdict)
		list(GET _parts 1 _f)
		add_repl_test(ltl_interplay-${outer}_${inner}-realizable_${_verdict}
			"realizable ${_f}" ": ${_verdict}\n" NO_TRACE REQUIRES ltlsynt)
		add_repl_test(ltl_interplay-${outer}_${inner}-not_valid_${_verdict}
			"valid ${_f}" ": F\n" NO_TRACE REQUIRES ltlsynt)
	endforeach()
endfunction()

ltl_interplay(O U "O ((${_o}) U (${_o}))"
	"O ((${_o}) U (${_i}))")
ltl_interplay(O R "O ((${_o}) R (${_o}))"
	"O ((${_o}) R (${_i}))")
ltl_interplay(O W "O ((${_o}) W (${_o}))"
	"O ((${_i}) W (${_i}))")
ltl_interplay(O S "O ((${_o}) S (${_o}))"
	"O ((${_o}) S (${_i}))")
ltl_interplay(O T "O ((${_o}) T (${_o}))"
	"O ((${_o}) T (${_i}))")
ltl_interplay(H U "H ((${_o}) U (${_o}))"
	"H ((${_o}) U (${_i}))")
ltl_interplay(H R "H ((${_o}) R (${_o}))"
	"H ((${_o}) R (${_i}))")
ltl_interplay(H W "H ((${_o}) W (${_o}))"
	"H ((${_i}) W (${_i}))")
ltl_interplay(H S "H ((${_o}) S (${_o}))"
	"H ((${_o}) S (${_i}))")
ltl_interplay(H T "H ((${_o}) T (${_o}))"
	"H ((${_o}) T (${_i}))")
ltl_interplay(U O "(${_o}) U (O (${_o}))"
	"(${_o}) U (O (${_i}))")
ltl_interplay(U H "(${_o}) U (H (${_o}))"
	"(${_o}) U (H (${_i}))")
ltl_interplay(U T "(${_o}) U ((${_o}) T (${_o}))"
	"(${_o}) U ((${_o}) T (${_i}))")
ltl_interplay(R O "(${_o}) R (O (${_o}))"
	"(${_o}) R (O (${_i}))")
ltl_interplay(R H "(${_o}) R (H (${_o}))"
	"(${_o}) R (H (${_i}))")
ltl_interplay(R S "(${_o}) R ((${_o}) S (${_o}))"
	"(${_o}) R ((${_o}) S (${_i}))")
ltl_interplay(W O "(${_o}) W (O (${_o}))"
	"(${_i}) W (O (${_i}))")
ltl_interplay(W H "(${_o}) W (H (${_o}))"
	"(${_i}) W (H (${_i}))")
ltl_interplay(S O "(${_o}) S (O (${_o}))"
	"(${_o}) S (O (${_i}))")
ltl_interplay(S H "(${_o}) S (H (${_o}))"
	"(${_o}) S (H (${_i}))")
ltl_interplay(T O "(${_o}) T (O (${_o}))"
	"(${_o}) T (O (${_i}))")
ltl_interplay(T H "(${_o}) T (H (${_o}))"
	"(${_o}) T (H (${_i}))")

# A tautology that reads before step 0, such as o1[t-1] = o1[t-1], reads a
# missing sample at step 0, where every statement starts (README "Lookback
# initialization"). A statement that can depend on it is refused; the others
# are decided.
set(_interplay_refused ": [TF](\r|\n|$)|Assertion|Segmentation fault|terminate called")
# [t = 0] holds at step 0, where o1[t-1] is missing: not decided by the rule
add_repl_test(ltl_temporal-negated_until_read_before_step_0
	"sat !(T U ([t = 0] && o1[t-1] = o1[t-1]))" "reads? before step 0"
	FAIL_REGEX "${_interplay_refused}" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-negated_nested_sometimes_read_before_step_0
	"sat !(F(F([t = 0] && o1[t-1] = o1[t-1])))" "reads? before step 0"
	FAIL_REGEX "${_interplay_refused}" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-valid_release_spelling_read_before_step_0
	"valid F R !([t = 0] && o1[t-1] = o1[t-1])" "reads? before step 0"
	FAIL_REGEX "${_interplay_refused}" REQUIRES ltlsynt)
# [t >= 1] is false at step 0: F by the rule
add_repl_test(ltl_temporal-valid_always_with_past_body_read_before_step_0
	"valid G(O(o1[t-1] = o1[t-1]) && [t >= 1])" ": F(\r|\n|$)"
	FAIL_REGEX "before step 0|not supported|: T(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
# F U x asks x at step 0, where [t > 0] is false, so the negated until holds
# and o1 is free: T by the rule
add_repl_test(ltl_temporal-negated_until_in_disjunction_read_before_step_0
	"realizable (!(F U ([t > 0] && (i1[t-1]:bv[1] = i1[t-1]:bv[1]))) || G(o1[t]:bv[1] = i1[t]:bv[1])) && G(o1[t]:bv[1] != i1[t]:bv[1])"
	": T(\r|\n|$)"
	FAIL_REGEX "before step 0|not supported|: F(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt bv)
# without a lookback the negated until stays false
add_repl_test(ltl_temporal-negated_until_without_lookback
	"sat !(T U ([t = 0] && o1[t] = o1[t]))" ": F"
	FAIL_REGEX ": T|Error" REQUIRES ltlsynt)
# the operand holds at step 1, whatever the sample before step 0: F by the
# rule
add_repl_test(ltl_temporal-negated_until_constraint_at_start
	"sat !(T U ([t = 1] && o1[t-1] = o1[t-1]))" ": F(\r|\n|$)"
	FAIL_REGEX "before step 0|not supported|: T(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
# F [t = 0] holds at step 0, so the negated conjunction holds: T by the rule
add_repl_test(ltl_temporal-negated_conjunction_read_before_step_0
	"sat !(!(F [t=0]) && (T U ([t>=1] && o1[t-1]:bv[1]=o1[t-1]:bv[1])))"
	": T(\r|\n|$)"
	FAIL_REGEX "before step 0|not supported|: F(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt bv)
# G [t >= 1] is false at step 0: F by the rule
add_repl_test(ltl_temporal-negated_nested_sometimes_beside_always
	"sat (!(F(F([t=0] && o1[t-1]:bv[1]=o1[t-1]:bv[1]))) && G [t>=1])"
	": F(\r|\n|$)"
	FAIL_REGEX "before step 0|not supported|: T(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-negated_sometimes_always_beside_always
	"sat (!(F(G([t=0] && o1[t-1]=o1[t-1]))) && G [t>=1])"
	": F" FAIL_REGEX ": T|Error" REQUIRES ltlsynt)
# A past operator's operand that reads before step 0: O([t = 0] && ...) at
# step 0 holds or not with the missing sample, not decided by the rule.
add_repl_test(ltl_temporal-past_operand_read_before_step_0
	"sat G(O([t=0] && o1[t-1]=o1[t-1]))" "reads? before step 0"
	FAIL_REGEX "${_interplay_refused}" REQUIRES ltlsynt)
# O([t >= 1]) is false at step 0: F by the rule
add_repl_test(ltl_temporal-past_operands_read_before_step_0
	"sat G(O([t>=1]) && O([t=0] && o1[t-1]=o1[t-1]) && o2[t-1]:bv[1]=0)"
	": F(\r|\n|$)"
	FAIL_REGEX "before step 0|not supported|: T(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt bv)
# control: without a lookback the operand witnesses at step 0
add_repl_test(ltl_temporal-past_operand_without_lookback
	"sat G(O([t=0] && o1[t]=o1[t]))" ": T"
	FAIL_REGEX ": F|Error" REQUIRES ltlsynt)
# !O([t >= 1]) holds at step 0, so the negated statement is false: F by the
# rule
add_repl_test(ltl_temporal-negated_sometimes_past_witness_read_before_step_0
	"sat !(F ((!O([t>=1]) || !O([t=0] && o1[t-1]=o1[t-1]))))"
	": F(\r|\n|$)"
	FAIL_REGEX "before step 0|not supported|: T(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-negated_until_past_witness_read_before_step_0
	"sat !(T U ((!O([t>=1]) || !O([t=0] && o1[t-1]=o1[t-1]))))"
	": F(\r|\n|$)"
	FAIL_REGEX "before step 0|not supported|: T(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
# The run of the negated until plays every step: the until asks its right
# side at step 0, where [t > 0] is false, so o1 is free.
add_multiline_repl_test(ltl_temporal-run_negated_until_read_before_step_0
	"Execution step: 3"
	STDIN "run 4 steps (!(F U ([t>0] && i1[t-1]:bv[1]=i1[t-1]:bv[1])) || G(o1[t]:bv[1]=i1[t]:bv[1])) && G(o2[t]:bv[1]=(o1[t]:bv[1] ^ i1[t]:bv[1])).\\n1\\n0\\n1\\n0\\nq\\nq\\n"
	FAIL_REGEX "before step 0|not supported|Assertion|Segmentation fault|terminate called"
	REQUIRES ltlsynt bv)
