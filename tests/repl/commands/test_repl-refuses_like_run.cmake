#
# `run` refuses a specification for two errors of the user before it builds a
# program: a stream named with a reserved internal prefix, and a variable left
# free. Every command that gives a verdict on such a specification refuses it
# with the same error, before any verdict. Before, `realizable` answered T,
# or, where the self-check ran, gave its internal error, as if Tau
# contradicted itself; `sat` gave that internal error too.
#
# Each case asks the command and then runs the same specification, and
# expects the same error from both.
#

include(add_repl_test)

set(_refuses_like_run_fail "%1: [TF]|contradicts itself|ssert|Segmentation|Aborted")
set(_refuses_like_run_free "cannot appear free \\(value=y\\)\nthe specification contains free variables")
set(_refuses_like_run_reserved "Stream name uses a reserved internal prefix \\(name=o__warmup\\)")

# add_refuses_like_run_test(<name> <command> <spec> <error> [add_repl_test options])
function(add_refuses_like_run_test name command spec error)
	add_repl_test(refuses_like_run-${name}
		"${command} ${spec}. run 2 steps ${spec}."
		"${error}\n.*${error}"
		FAIL_REGEX "${_refuses_like_run_fail}"
		${ARGN})
endfunction()

# A free variable, decided by the game. Before: the internal error of the
# check, "could not be built".
set(_free_game "G(o1[t]:bv[2] = y:bv[2]) && G F(o2[t]:bv[2] = i1[t]:bv[2])")
add_refuses_like_run_test(realizable_free_variable_game realizable
	"${_free_game}" "${_refuses_like_run_free}" REQUIRES ltlsynt bv)
add_refuses_like_run_test(unrealizable_free_variable unrealizable
	"${_free_game}" "${_refuses_like_run_free}" REQUIRES ltlsynt bv)
add_refuses_like_run_test(unrealizable_core_free_variable unrealizable_core
	"${_free_game}" "${_refuses_like_run_free}" REQUIRES ltlsynt bv)
add_refuses_like_run_test(explain_free_variable explain
	"${_free_game}" "${_refuses_like_run_free}" REQUIRES ltlsynt bv)

# A free variable, decided by the safety fixpoints. Before: the internal
# error, and with the check off, T.
set(_free_safety "G(o1[t]:bv[2] = y:bv[2] + i1[t]:bv[2]) && G(o1[t]:bv[2] != i1[t]:bv[2])")
add_refuses_like_run_test(realizable_free_variable_safety realizable
	"${_free_safety}" "${_refuses_like_run_free}" REQUIRES bv)
add_refuses_like_run_test(realizable_free_variable_unchecked realizable
	"${_free_safety}" "${_refuses_like_run_free}"
	FLAGS --ltl-self-check-steps 0 REQUIRES bv)

# A free variable and no stream: the whole-query solver, which no check
# follows. Before: T.
add_refuses_like_run_test(realizable_free_variable_no_stream realizable
	"y:bv[2] = {1}:bv[2]" "${_refuses_like_run_free}" REQUIRES bv)

# A reserved stream name. Before: the internal error of the check, and with
# the check off, T.
set(_reserved_safety "G(o__warmup[t]:bv[2] = i1[t]:bv[2])")
add_refuses_like_run_test(realizable_reserved_safety realizable
	"${_reserved_safety}" "${_refuses_like_run_reserved}" REQUIRES bv)
add_refuses_like_run_test(realizable_reserved_unchecked realizable
	"${_reserved_safety}" "${_refuses_like_run_reserved}"
	FLAGS --ltl-self-check-steps 0 REQUIRES bv)
add_refuses_like_run_test(realizable_reserved_game realizable
	"G F(o__warmup[t]:bv[2] = i1[t-1]:bv[2])" "${_refuses_like_run_reserved}"
	REQUIRES ltlsynt bv)
set(_reserved_output "G(o__warmup[t]:bv[2] = {1}:bv[2])")
foreach(cmd sat unsat valid)
	add_refuses_like_run_test(${cmd}_reserved ${cmd}
		"${_reserved_output}" "${_refuses_like_run_reserved}" REQUIRES bv)
endforeach()

# sat decides open formulas, and `run` refuses one: the T of sat has no
# program to be checked on, so it stands, with a warning. Before: the
# internal error of the check.
add_repl_test(refuses_like_run-sat_free_variable_unchecked
	"sat G(o1[t]:sbf = x). run 2 steps G(o1[t]:sbf = x)."
	"not checked on a run of its program[^\n]*\n(.*\n)?%1: T\n.*the specification contains free variables"
	FAIL_REGEX "contradicts itself|%1: F|ssert|Segmentation|Aborted")

# Controls, the same before and after: an uninterpreted constant keeps the
# specification closed, and a definition the specification calls is read as
# `run` reads it.
add_repl_test(refuses_like_run-uninterpreted_constant_is_closed
	"realizable G(o1[t]:sbf = <:c>:sbf). run 2 steps G(o1[t]:sbf = <:c>:sbf)."
	"%1: T\n.*o1\\[1\\] := "
	FAIL_REGEX "contradicts itself|free variables|%1: F|ssert|Segmentation|Aborted")
add_repl_test(refuses_like_run-definition_is_closed
	"g(v:sbf) := o1[t]:sbf = v. realizable G g(0:sbf). run 2 steps G g(0:sbf)."
	"%1: T\n.*o1\\[1\\] := "
	FAIL_REGEX "contradicts itself|free variables|%1: F|ssert|Segmentation|Aborted")
