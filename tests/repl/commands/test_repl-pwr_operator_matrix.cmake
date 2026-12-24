#
# Pointwise revision of a running specification for every temporal operator:
# the spec holds o1 at 0 under the operator, and the update, read from the
# input of the u stream at step 1, asks o1 = 1 under an operator. The update
# is applied at step 1, so from step 2 on the outputs meet it. The pairs of
# one operator on both sides come first, then the pairs of two operators that
# revise() handles by a case of its own, then a clause the update does not
# touch, which the revision keeps, and the updates with U, R, W, S or T that
# only the data game plays, and the CTL* fragment. An update with H reads
# the steps before it, where the spec held o1 at 0, so H (o1 = 1) holds at
# no step it covers: that update is unsat and the run keeps the spec.
#

include(add_repl_test)

set(_z "o1[t]:bv[1] = 0")
set(_one "o1[t]:bv[1] = 1")
set(_z2 "o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0")
set(_one2 "o1[t]:bv[1] = 1 && o2[t]:bv[1] = 1")

# pwr_run(<name> <spec> <update> <regex>): run 5 steps of the spec next to
# the u stream, update it at step 1, and match the outputs.
function(pwr_run name spec update regex)
	add_multiline_repl_test(pwr_matrix-${name}
		"Updated specification[^\n]*\n.*${regex}"
		STDIN "run 5 steps (always u[t] = i1[t]) && (${spec}).\\nF.\\n${update}.\\nF.\\nF.\\nF.\\nq\\nq\\n"
		FAIL_REGEX "Error|UNKNOWN|no update was performed" REQUIRES ltlsynt)
endfunction()

set(_o1_after "o1\\[2\\] := 1.*o1\\[3\\] := 1.*o1\\[4\\] := 1")

# pwr_unsat(<name> <spec> <update>): as pwr_run, for an update that holds at
# no step it covers once it reads the steps before it; o1 stays 0. The `;`
# of the refusal is written `[;]`, so that it does not split the pattern.
function(pwr_unsat name spec update)
	add_multiline_repl_test(pwr_matrix-${name}
		"the updated specification is unsat[;] no update was performed.*o1\\[2\\] := 0.*o1\\[3\\] := 0.*o1\\[4\\] := 0"
		STDIN "run 5 steps (always u[t] = i1[t]) && (${spec}).\\nF.\\n${update}.\\nF.\\nF.\\nF.\\nq\\nq\\n"
		FAIL_REGEX "Error|UNKNOWN|Updated specification" REQUIRES ltlsynt)
endfunction()

set(_o12_at_2 "o1\\[2\\] := 1\n.*o2\\[2\\] := 1\n")

# one operator on both sides
pwr_run(G_G "G(${_z})" "G(${_one})" "${_o1_after}")
pwr_run(F_G "F(${_z})" "G(${_one})" "${_o1_after}")
pwr_run(GF_G "G(F(${_z}))" "G(${_one})" "${_o1_after}")
pwr_run(O_O "G(O(${_z}))" "G(O(${_one}))" "o1\\[2\\] := 1")
pwr_unsat(H_H "G(H(${_z}))" "G(H(${_one}))")
pwr_run(U_U "(${_z}) U (${_z2})" "(${_one}) U (${_one2})" "o1\\[2\\] := 1")
pwr_run(R_R "(${_z}) R (${_z2})" "(${_one}) R (${_one2})" "${_o12_at_2}")
pwr_run(W_W "(${_z}) W (${_z2})" "(${_one}) W (${_one2})" "o1\\[2\\] := 1")
pwr_run(S_S "G((${_z}) S (${_z2}))" "G((${_one}) S (${_one2}))"
	"${_o12_at_2}.*o1\\[3\\] := 1.*o1\\[4\\] := 1")
pwr_run(T_T "G((${_z}) T (${_z2}))" "G((${_one}) T (${_one2}))"
	"${_o12_at_2}")

# two operators: a G spec against an R update revises the invariant of R,
# an R spec against a G update keeps R, an F spec meets a U or a W update
# at once, and a mismatch keeps the update
pwr_run(R_G "(${_z}) R (${_z2})" "G(${_one})" "${_o1_after}")
pwr_run(F_W "F(${_z})" "(${_one}) W (${_one2})" "o1\\[2\\] := 1")
pwr_run(F_U "F(${_z})" "(${_one}) U (${_one2})" "o1\\[2\\] := 1")
pwr_run(U_R "(${_z}) U (${_z2})" "(${_one}) R (${_one2})" "${_o12_at_2}")
pwr_run(H_G "G(H(${_z}))" "G(${_one})" "${_o1_after}")

# a clause over o3 is no part of the conflict and survives the revision
pwr_run(keep_U "(G(o3[t]:bv[1] = 1)) && ((${_z}) U (${_z2}))"
	"(${_one}) U (${_one2})"
	"o1\\[2\\] := 1.*o3\\[2\\] := 1.*o3\\[3\\] := 1.*o3\\[4\\] := 1")
pwr_run(keep_S "(G(o3[t]:bv[1] = 1)) && (G((${_z}) S (${_z2})))"
	"G((${_one}) S (${_one2}))"
	"${_o12_at_2}.*o3\\[2\\] := 1.*o3\\[3\\] := 1.*o3\\[4\\] := 1")

# A step-formula spec against an update with U, R, W, S or T under G or at
# the top level: only the data game plays such an update, and the run goes
# on without an undecided step continuation.
pwr_run(G_GT "G(${_z})" "G((${_one}) T (${_one2}))" "${_o12_at_2}")
pwr_run(G_GS "G(${_z})" "G((${_one}) S (${_one2}))" "${_o12_at_2}")
pwr_run(G_GU "G(${_z})" "G((${_one}) U (${_one2}))" "o1\\[2\\] := 1")
pwr_run(G_GR "G(${_z})" "G((${_one}) R (${_one2}))" "${_o12_at_2}")
pwr_run(G_GO "G(${_z})" "G(O(${_one}))" "o1\\[2\\] := 1")
pwr_unsat(G_GH "G(${_z})" "G(H(${_one}))")
pwr_run(G_S "G(${_z})" "(${_one}) S (${_one2})" "${_o12_at_2}")
pwr_run(G_T "G(${_z})" "(${_one}) T (${_one2})" "${_o12_at_2}")
# an update on another output adds its part and keeps the spec
pwr_run(G_GT_other_output "G(o2[t]:bv[1] = 0)" "G((${_one}) T (${_one}))"
	"o1\\[2\\] := 1\n.*o2\\[2\\] := 0\n.*o1\\[3\\] := 1\n.*o2\\[3\\] := 0")

# A pwr_unsat row passes only on the refusal and the play after it together.
# A `;` in its pattern would split CTest's PASS_REGULAR_EXPRESSION into
# alternatives, each enough alone: the refusal without the play after it, or
# the play after another refusal. Each row is checked against both.
foreach(_row H_H G_GH)
	if(NOT TEST test_repl-pwr_matrix-${_row})
		continue()
	endif()
	get_test_property(test_repl-pwr_matrix-${_row} PASS_REGULAR_EXPRESSION
		_patterns)
	set(_partial no)
	foreach(_pattern IN LISTS _patterns)
		foreach(_transcript IN ITEMS "the updated specification is unsat"
			"another reason: no update was performed\no1[2] := 0\no1[3] := 0\no1[4] := 0")
			if("${_transcript}" MATCHES "${_pattern}")
				set(_partial yes)
			endif()
		endforeach()
	endforeach()
	add_test(NAME test_repl-pwr_matrix-${_row}-refusal_whole
		COMMAND ${CMAKE_COMMAND} -E echo "accepts a partial refusal: ${_partial}")
	set_tests_properties(test_repl-pwr_matrix-${_row}-refusal_whole PROPERTIES
		PASS_REGULAR_EXPRESSION "accepts a partial refusal: no")
endforeach()

# The CTL* fragment: an A in the update is played as the LTL formula it
# reduces to, a spec with an E gives way to a realizable update, and an E
# update replaces the conflicting part, of a step-formula spec or of one
# with an E, whose witnesses it keeps apart from its own.
function(pwr_run_ctl_star name spec update regex)
	add_multiline_repl_test(pwr_matrix-${name}
		"Updated specification[^\n]*\n.*${regex}"
		STDIN "fragment ctl_star.\\nrun 4 steps (always u[t] = i1[t]) && (${spec}).\\nF.\\n${update}.\\nF.\\nF.\\nq\\nq\\n"
		FAIL_REGEX "Error|UNKNOWN|No solution|no update was performed"
		REQUIRES ltlsynt)
endfunction()

pwr_run_ctl_star(ctl_G_AG "G(${_z})" "A(G(${_one}))"
	"o1\\[2\\] := 1.*o1\\[3\\] := 1")
pwr_run_ctl_star(ctl_AG_AG "A(G(${_z}))" "A(G(${_one}))"
	"o1\\[2\\] := 1.*o1\\[3\\] := 1")
pwr_run_ctl_star(ctl_AG_G "A(G(${_z}))" "G(${_one})"
	"o1\\[2\\] := 1.*o1\\[3\\] := 1")
pwr_run_ctl_star(ctl_EG_G "E(G(${_z}))" "G(${_one})"
	"o1\\[2\\] := 1.*o1\\[3\\] := 1")
pwr_run_ctl_star(ctl_G_EF "G(${_z})" "E(F(${_one}))" "o1\\[2\\] := 1")
pwr_run_ctl_star(ctl_EF_EG "E(F(${_z}))" "E(G(${_one}))"
	"o1\\[2\\] := 1.*o1\\[3\\] := 1")
pwr_run_ctl_star(ctl_EG_EG "E(G(${_z}))" "E(G(${_one}))"
	"o1\\[2\\] := 1.*o1\\[3\\] := 1")
pwr_run_ctl_star(ctl_EG_E_other_output "E(G(${_z}))"
	"E(G(o2[t]:bv[1] = 1))"
	"o1\\[2\\] := 0\n.*o2\\[2\\] := 1\n.*o1\\[3\\] := 0\n.*o2\\[3\\] := 1")
# An E over always statements, in an update of a run that plays no game: its
# body is played on every path, beside a new output too.
pwr_run_ctl_star(ctl_G_EG "G(${_z})" "E(G(${_one}))"
	"o1\\[2\\] := 1.*o1\\[3\\] := 1")
pwr_run_ctl_star(ctl_G_EG_and_new_output "G(${_z})"
	"(E(G(${_one}))) && (G(o2[t]:bv[1] = 1))"
	"o1\\[2\\] := 1\n.*o2\\[2\\] := 1\n.*o1\\[3\\] := 1\n.*o2\\[3\\] := 1")
pwr_run_ctl_star(ctl_G_EG_other_output "G(${_z})"
	"E(G(o2[t]:bv[1] = 1))"
	"o1\\[2\\] := 0\n.*o2\\[2\\] := 1\n.*o1\\[3\\] := 0\n.*o2\\[3\\] := 1")
pwr_run_ctl_star(ctl_G_EF_and_EG "G(${_z})"
	"(E(F(${_one}))) && (E(G(o2[t]:bv[1] = 1)))"
	"o1\\[2\\] := 1\n.*o2\\[2\\] := 1\n.*o2\\[3\\] := 1")
# An E at every step is played by the data game.
pwr_run_ctl_star(ctl_G_GE "G(${_z})" "G(E(${_one}))"
	"o1\\[2\\] := 1.*o1\\[3\\] := 1")
# Two E's that need different paths: no program plays both bodies on every
# path, so the data game takes over the run. The run writes the update
# itself, so i2 is its only input and names the path: from the second step
# of the update on, o1 is 1 on the path where i2 is 1 and 0 where it is 0.
# The update is a value from before the first step of the game, which has no
# verdict on whether it is 1 and which the game does not read.
set(_two_paths "(E(G([t = 0] || (${_one} && i2[t]:bv[1] = 1)))) && (E(G([t = 0] || (${_z} && i2[t]:bv[1] = 0))))")
foreach(_i2 IN ITEMS 0 1)
	add_multiline_repl_test(pwr_matrix-ctl_G_two_paths_${_i2}
		"Updated specification[^\n]*\n.*o1\\[3\\] := ${_i2}\n.*o1\\[4\\] := ${_i2}"
		STDIN "fragment ctl_star.\\ni2:bv[1] := in console.\\nrun 5 steps (G(([t = 1] && u[t]:tau = { ${_two_paths} }:tau) || (!([t = 1]) && u[t]:tau = 0))) && (G(o9[t]:bv[1] = i2[t]:bv[1])) && (G(${_z})).\\n0\\n0\\n0\\n${_i2}\\n${_i2}\\nq\\nq\\n"
		FAIL_REGEX "Error|UNKNOWN|cannot decide|no update was performed"
		REQUIRES ltlsynt)
endforeach()
# The prefix w_ is reserved for the witnesses of an E, so a stream w_<digits>
# has no declaration: an update that names one, of any length, is refused by
# its name, and the run goes on.
foreach(_w IN ITEMS w_1 w_99999999999)
	add_multiline_repl_test(pwr_matrix-ctl_E_update_names_${_w}
		"undefined I/O stream ${_w}: [^\n]*\n.*o1\\[2\\] := 0\n.*o1\\[3\\] := 0"
		STDIN "fragment ctl_star.\\nrun 4 steps (always u[t] = i1[t]) && (G(${_z})).\\nF.\\n(E(G(${_one}))) && (G(${_w}[t]:bv[1] = 0)).\\nF.\\nF.\\nF.\\nq\\nq\\n"
		FAIL_REGEX "UNKNOWN|Updated specification|o1\\[[0-9]\\] := 1"
		REQUIRES ltlsynt)
endforeach()
pwr_run_ctl_star(ctl_keep_EF_EG "(G(o2[t]:bv[1] = 1)) && (E(F(${_z})))"
	"E(G(${_one}))"
	"o1\\[2\\] := 1\n.*o2\\[2\\] := 1\n.*o1\\[3\\] := 1\n.*o2\\[3\\] := 1")

# An update with two always statements that the normalizer keeps apart (one
# nests a sometimes) is revised with both: the revision read the first one
# only and dropped `G o5 = 1`, so o5 kept its old value 0. The update is read
# at step 1 and holds from step 2: every value from there on is matched whole.
# The revised spec is one always that holds both recurring goals, the running
# `F o1 = 1` and the update's `F o6 = 1`, as written, in either order.
set(_o5_is_1 "o5\\[2\\] := 1[\r\n].*o5\\[3\\] := 1[\r\n].*o5\\[4\\] := 1[\r\n]")
set(_o5_not_1 "o5\\[[2-4]\\] := ([^1\r\n]|1[^\r\n])")
set(_gf1 "F o1\\[t\\]:bv\\[1\\] = 1")
set(_gf6 "F o6\\[t\\]:bv\\[1\\] = 1")
set(_o1_o6_recur "Updated specification \\([0-9]+ chars\\): always \\(([^()\n]*${_gf1}[^()\n]*${_gf6}|[^()\n]*${_gf6}[^()\n]*${_gf1})[^()\n]*\\)[\r\n]")
add_multiline_repl_test(pwr_matrix-update_keeps_its_second_always
	"${_o1_o6_recur}.*${_o5_is_1}"
	STDIN "run 5 steps (always u[t] = i1[t]) && (G (o5[t]:bv[1] = 0)) && (G F (o1[t]:bv[1] = 1)).\\nF.\\n(G F (o6[t]:bv[1] = 1)) && G (o5[t]:bv[1] = 1).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Error|UNKNOWN|no update was performed|${_o5_not_1}" REQUIRES ltlsynt)
# a control, which devel passes too: the same update in the other order kept
# both already
add_multiline_repl_test(pwr_matrix-update_keeps_its_first_always
	"${_o1_o6_recur}.*${_o5_is_1}"
	STDIN "run 5 steps (always u[t] = i1[t]) && (G (o5[t]:bv[1] = 0)) && (G F (o1[t]:bv[1] = 1)).\\nF.\\nG (o5[t]:bv[1] = 1) && (G F (o6[t]:bv[1] = 1)).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Error|UNKNOWN|no update was performed|${_o5_not_1}" REQUIRES ltlsynt)
# three always statements: devel kept the first only, so o2 stayed 0 and o4
# was never written; the revised spec is one always that holds `F o3 = 1`
add_multiline_repl_test(pwr_matrix-update_keeps_its_three_always
	"Updated specification \\([0-9]+ chars\\): always \\([^()\n]*F o3\\[t\\]:bv\\[1\\] = 1[^()\n]*\\)[\r\n].*o2\\[2\\] := 1[\r\n].*o4\\[2\\] := 1[\r\n].*o2\\[3\\] := 1[\r\n].*o4\\[3\\] := 1[\r\n].*o2\\[4\\] := 1[\r\n].*o4\\[4\\] := 1[\r\n]"
	STDIN "run 5 steps (always u[t] = i1[t]) && (G (o2[t]:bv[1] = 0)).\\nF.\\n(G F (o3[t]:bv[1] = 1)) && (G (o2[t]:bv[1] = 1)) && (G (o4[t]:bv[1] = 1)).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Error|UNKNOWN|no update was performed|o[24]\\[[2-4]\\] := ([^1\r\n]|1[^\r\n])" REQUIRES ltlsynt)
# The parts of the running spec that the update does not touch join the
# data game's fallback candidate after it is built. `G (o1 = 0)` refutes the
# running `F (o1 = 1)`, and the fallback gave up every goal of the
# alternative, the untouched `F (o4 = 1)` among them: o4 was never 1 again.
set(_o4_goal "Updated specification[^\n]*F o4\\[t\\]:bv\\[1\\](' = 0| = 1)[^\n]*\n")
set(_o4_once ".*o4\\[[1-4]\\] := 1[\r\n]")
set(_o1_not_0 "o1\\[[1-4]\\] := ([^0\r\n]|0[^\r\n])")
set(_o4_goals "(always u[t] = i1[t]) && F(o1[t]:bv[1] = 0) && F(o1[t]:bv[1] = 1) && F(o4[t]:bv[1] = 1)")
add_multiline_repl_test(pwr_matrix-game_fallback_keeps_an_untouched_goal
	"${_o4_goal}${_o4_once}"
	STDIN "run 5 steps ${_o4_goals}.\\nG(o1[t]:bv[1] = 0).\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Error|UNKNOWN|no update was performed|${_o1_not_0}" REQUIRES ltlsynt)
# the same through a disjunctive update: the revision by its first clause
# `G (o1 = 0)` gives the fallback, which kept no `F (o4 = 1)` either; devel
# installed the whole update with it
add_multiline_repl_test(pwr_matrix-game_fallback_of_a_disjunct_keeps_an_untouched_goal
	"${_o4_goal}${_o4_once}"
	STDIN "run 5 steps ${_o4_goals}.\\nG(o1[t]:bv[1] = 0) || (F(o5[t]:bv[1] = 1) && F(o6[t]:bv[1] = 1) && F(o7[t]:bv[1] = 1)).\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Error|UNKNOWN|no update was performed" REQUIRES ltlsynt)
# When the game refutes every candidate of the revision by the first update
# clause, the revision by the next clause is tried before the update alone.
# The left arm cannot hold after the o1[1] = 1 the specification asks (o1
# stays 1, so never 0); devel installed the whole update and dropped the
# running `o2 = o1'`,
# which the revision by the right arm `G (o1 = 1)` keeps: one always with o2
# in it, no disjunction of the update.
set(_next_clause_spec "(always u[t] = i1[t]) && G(o2[t]:bv[1] = o1[t]:bv[1]') && F(o1[t]:bv[1] = 0) && F(o1[t]:bv[1] = 1) && o1[1]:bv[1] = 1")
set(_next_clause_left "(G(o1[t]:bv[1] = o1[t-1]:bv[1]) && F(o1[t]:bv[1] = 0))")
set(_next_clause_right "G(o1[t]:bv[1] = 1)")
set(_next_clause_kept "o1\\[1\\] := 1[\r\n][^~]*Updated specification \\([0-9]+ chars\\): always \\([^\n]*o2\\[t\\]:bv\\[1\\][^\n]*\\)[\r\n][^~]*o1\\[2\\] := 1[\r\n][^~]*o2\\[2\\] := 0[\r\n][^~]*o1\\[4\\] := 1[\r\n][^~]*o2\\[4\\] := 0[\r\n]")
set(_next_clause_wrong "Error|UNKNOWN|no update was performed|Updated specification[^\n]*\\|\\||o1\\[[234]\\] := 0|o2\\[[234]\\] := 1")
add_multiline_repl_test(pwr_matrix-game_revises_by_the_next_clause
	"${_next_clause_kept}"
	STDIN "run 5 steps ${_next_clause_spec}.\\nF.\\n${_next_clause_left} || ${_next_clause_right}.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${_next_clause_wrong}" REQUIRES ltlsynt)
# a control, which devel passes too: with the arms in the other order the
# revision by the first clause keeps `o2 = o1'` already
add_multiline_repl_test(pwr_matrix-game_revises_by_the_first_clause
	"${_next_clause_kept}"
	STDIN "run 5 steps ${_next_clause_spec}.\\nF.\\n${_next_clause_right} || ${_next_clause_left}.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${_next_clause_wrong}" REQUIRES ltlsynt)
