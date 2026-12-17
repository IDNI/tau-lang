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

# A statement read under a negation keeps the start of its clause, the
# deepest lookback it is written with, also where the literal carrying it is
# a tautology (README "Lookback initialization"). Here the clause starts at
# step 1, where [t = 0] never holds.
add_repl_test(ltl_temporal-negated_until_keeps_written_start
	"sat !(T U ([t = 0] && o1[t-1] = o1[t-1]))" ": T"
	FAIL_REGEX ": F|Error" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-negated_nested_sometimes_keeps_written_start
	"sat !(F(F([t = 0] && o1[t-1] = o1[t-1])))" ": T"
	FAIL_REGEX ": F|Error" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-valid_release_spelling_keeps_written_start
	"valid F R !([t = 0] && o1[t-1] = o1[t-1])" ": T"
	FAIL_REGEX ": F|Error" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-valid_always_with_past_body_keeps_written_start
	"valid G(O(o1[t-1] = o1[t-1]) && [t >= 1])" ": T"
	FAIL_REGEX ": F|Error" REQUIRES ltlsynt)
# the negated until under a disjunction is false from its start at step 1, so
# the other operand has to hold, and it contradicts the always beside it
add_repl_test(ltl_temporal-negated_until_in_disjunction_keeps_written_start
	"realizable (!(F U ([t > 0] && (i1[t-1]:bv[1] = i1[t-1]:bv[1]))) || G(o1[t]:bv[1] = i1[t]:bv[1])) && G(o1[t]:bv[1] != i1[t]:bv[1])"
	": F" FAIL_REGEX ": T|Error" REQUIRES ltlsynt bv)
# without a lookback, or with a constraint that holds at the start, the
# negated until stays false
add_repl_test(ltl_temporal-negated_until_without_lookback
	"sat !(T U ([t = 0] && o1[t] = o1[t]))" ": F"
	FAIL_REGEX ": T|Error" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-negated_until_constraint_at_start
	"sat !(T U ([t = 1] && o1[t-1] = o1[t-1]))" ": F"
	FAIL_REGEX ": T|Error" REQUIRES ltlsynt)
# Where the clause of a negated statement holds more than the statement, the
# statement is left as written: the eventuality F [t = 0] keeps its witness at
# step 0 under the negated conjunction, and the always part G [t >= 1] keeps
# its start at step 0 beside a negated sometimes with a temporal body.
add_repl_test(ltl_temporal-negated_conjunction_keeps_sibling_start
	"sat !(!(F [t=0]) && (T U ([t>=1] && o1[t-1]:bv[1]=o1[t-1]:bv[1])))"
	": T" FAIL_REGEX ": F|Error" REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-negated_nested_sometimes_beside_always
	"sat (!(F(F([t=0] && o1[t-1]:bv[1]=o1[t-1]:bv[1]))) && G [t>=1])"
	": F" FAIL_REGEX ": T|Error" REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-negated_sometimes_always_beside_always
	"sat (!(F(G([t=0] && o1[t-1]=o1[t-1]))) && G [t>=1])"
	": F" FAIL_REGEX ": T|Error" REQUIRES ltlsynt)
# A past operator's operand starts at its own deepest lookback, also where
# the literal carrying it is a tautology: O remembers no witness at step 0.
add_repl_test(ltl_temporal-past_operand_keeps_written_start
	"sat G(O([t=0] && o1[t-1]=o1[t-1]))" ": F"
	FAIL_REGEX ": T|Error" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-past_operands_keep_their_own_starts
	"sat G(O([t>=1]) && O([t=0] && o1[t-1]=o1[t-1]) && o2[t-1]:bv[1]=0)"
	": F" FAIL_REGEX ": T|Error" REQUIRES ltlsynt bv)
# control: without a lookback the operand witnesses at step 0
add_repl_test(ltl_temporal-past_operand_without_lookback
	"sat G(O([t=0] && o1[t]=o1[t]))" ": T"
	FAIL_REGEX ": F|Error" REQUIRES ltlsynt)
# a past witness inside a negated statement keeps its own guard
add_repl_test(ltl_temporal-negated_sometimes_keeps_past_witness_guard
	"sat !(F ((!O([t>=1]) || !O([t=0] && o1[t-1]=o1[t-1]))))"
	": F" FAIL_REGEX ": T|Error" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-negated_until_keeps_past_witness_guard
	"sat !(T U ((!O([t>=1]) || !O([t=0] && o1[t-1]=o1[t-1]))))"
	": F" FAIL_REGEX ": T|Error" REQUIRES ltlsynt)
# The run of the negated until: from step 1 on its clause is false, so the
# other operand copies the input, and the xor monitor writes 0 (every bit).
add_multiline_repl_test(ltl_temporal-run_negated_until_every_bit
	"o1\\[0\\] := 1.*o2\\[0\\] := 0.*o1\\[1\\] := 0.*o2\\[1\\] := 0.*o1\\[2\\] := 1.*o2\\[2\\] := 0.*o1\\[3\\] := 0.*o2\\[3\\] := 0"
	STDIN "run 4 steps (!(F U ([t>0] && i1[t-1]:bv[1]=i1[t-1]:bv[1])) || G(o1[t]:bv[1]=i1[t]:bv[1])) && G(o2[t]:bv[1]=(o1[t]:bv[1] ^ i1[t]:bv[1])).\\n1\\n0\\n1\\n0\\nq\\nq\\n"
	REQUIRES ltlsynt bv)
