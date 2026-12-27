#
# `run` refuses a specification for two errors of the user before it builds a
# program: a stream named with a reserved internal prefix, and a variable left
# free. Every command that gives a verdict on such a specification refuses it
# with the same error, before any verdict. Before, `realizable` answered T,
# or, where the self-check ran, gave its internal error, as if Tau
# contradicted itself; `sat` gave that internal error too.
#
# Each case asks the command, prints a marker value, and then runs the same
# specification. It expects the error once before the marker, from the
# command, and once after it, from `run`; no verdict, no UNKNOWN and no other
# numbered value.
#

include(add_repl_test)

set(_refuses_like_run_marker "{2}:bv[2]")
set(_refuses_like_run_marked "%1: \\{ 2 \\}:bv\\[2\\]")
set(_refuses_like_run_fail "%[0-9]+: [TF]|%2: |UNKNOWN|contradicts itself|ssert|Segmentation|Aborted")
set(_refuses_like_run_free "y is a free variable\\. A specification cannot have one: write <:y> for an uninterpreted constant, or bind y with a quantifier\\.")
set(_refuses_like_run_reserved "Stream name uses a reserved internal prefix \\(name=o__warmup\\)")

# add_refuses_like_run_test(<name> <command> <spec> <error> [add_repl_test options])
function(add_refuses_like_run_test name command spec error)
	add_repl_test(refuses_like_run-${name}
		"${command} ${spec}. ${_refuses_like_run_marker}. run 2 steps ${spec}."
		"${error}\n(.*\n)?${_refuses_like_run_marked}\n(.*\n)?${error}\n"
		FAIL_REGEX "${_refuses_like_run_fail}"
			"${error}.*${error}.*${_refuses_like_run_marked}"
			"${_refuses_like_run_marked}.*${error}.*${error}"
		NO_TRACE ${ARGN})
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
	"set ltl-self-check-steps 64. sat G(o1[t]:sbf = x). run 2 steps G(o1[t]:sbf = x)."
	"not checked on a run of its program[^\n]*\n(.*\n)?%1: T\n.*x is a free variable\\. A specification cannot have one"
	FAIL_REGEX "contradicts itself|%1: F|%2: |UNKNOWN|ssert|Segmentation|Aborted")

# Controls, the same before and after: an uninterpreted constant keeps the
# specification closed, and a definition the specification calls is read as
# `run` reads it.
add_repl_test(refuses_like_run-uninterpreted_constant_is_closed
	"realizable G(o1[t]:sbf = <:c>:sbf). run 2 steps G(o1[t]:sbf = <:c>:sbf)."
	"%1: T\n.*o1\\[1\\] := "
	FAIL_REGEX "contradicts itself|free variables|%1: F|%2: |UNKNOWN|ssert|Segmentation|Aborted")
add_repl_test(refuses_like_run-definition_is_closed
	"g(v:sbf) := o1[t]:sbf = v. realizable G g(0:sbf). run 2 steps G g(0:sbf)."
	"%1: T\n.*o1\\[1\\] := "
	FAIL_REGEX "contradicts itself|free variables|%1: F|%2: |UNKNOWN|ssert|Segmentation|Aborted")

# A stream name Tau generates is no name of the user's. valid decides the
# negation, whose clause keeps its warm-up with the marker o__warmup; the
# input is checked once, as written, and the negation is decided as Tau
# prepared it. Before: the refusal of o__warmup, then UNKNOWN. The until
# holds at step 0 on a trace with o2 = 1, so its negation is not valid.
# The formula is read over finite traces, where its clause keeps the start
# at its lookback and with it the warm-up: over infinite traces every
# statement starts at step 0, and an until beside a read back is refused
# there as not supported yet.
set(_generated_marker "!((o1[t]:bv[2] = {1}:bv[2]) U ((o2[t]:bv[2] = {1}:bv[2]) && o3[t-1]:bv[2] = o3[t-1]:bv[2]))")
add_repl_test(refuses_like_run-valid_generated_marker
	"set ltl-semantics finite. valid ${_generated_marker}."
	"\n%1: F\n"
	FAIL_REGEX "reserved|%1: T|%2: |UNKNOWN|contradicts itself|ssert|Segmentation|Aborted"
	NO_TRACE REQUIRES ltlsynt bv)
add_repl_test(refuses_like_run-valid_generated_marker_unchecked
	"set ltl-semantics finite. valid ${_generated_marker}."
	"\n%1: F\n"
	FAIL_REGEX "reserved|%1: T|%2: |UNKNOWN|contradicts itself|ssert|Segmentation|Aborted"
	FLAGS --ltl-self-check-steps 0 NO_TRACE REQUIRES ltlsynt bv)

# A program set's hidden streams are named w_ps...; a stream the user names
# so is refused as `run` refuses it, and with it the rest of the
# specification is checked. Before: T with the check off, the internal
# error with it on. The free variable y is refused first, by `run` and by
# the commands that refuse one (review/ohad-prs); sat and valid read y as
# a constant, so they refuse the stream name, and `run` then y.
set(_program_set_prefix "G(w_psfoo[t]:bv[2] = y:bv[2]) && G(o__warmup[t]:bv[2] = {1}:bv[2])")
set(_refuses_like_run_w_ps "Stream name uses a reserved internal prefix \\(name=w_psfoo\\)")
foreach(cmd realizable unrealizable_core)
	add_refuses_like_run_test(${cmd}_program_set_prefix ${cmd}
		"${_program_set_prefix}" "${_refuses_like_run_free}" REQUIRES bv)
endforeach()
foreach(cmd sat valid)
	add_repl_test(refuses_like_run-${cmd}_program_set_prefix
		"${cmd} ${_program_set_prefix}. ${_refuses_like_run_marker}. run 2 steps ${_program_set_prefix}."
		"${_refuses_like_run_w_ps}\n(.*\n)?${_refuses_like_run_marked}\n(.*\n)?${_refuses_like_run_free}\n"
		FAIL_REGEX "${_refuses_like_run_fail}"
		NO_TRACE REQUIRES bv)
endforeach()
add_refuses_like_run_test(realizable_program_set_prefix_unchecked realizable
	"${_program_set_prefix}" "${_refuses_like_run_free}"
	FLAGS --ltl-self-check-steps 0 REQUIRES bv)

# The whole input is checked, its definitions too, as a spec file is: a
# definition given with the specification, and one entered on its own,
# whose reserved name would otherwise reach a later specification that
# calls it. Before: realizable answered T, and `run` ran in the REPL what
# it refuses from a file.
add_refuses_like_run_test(realizable_definition_in_input realizable
	"g(v:sbf) := o__warmup[t]:sbf = v. G(o1[t]:sbf = 0)"
	"Stream name uses a reserved internal prefix \\(name=o__warmup\\)"
	REQUIRES bv sbf)
add_repl_test(refuses_like_run-definition_entered
	"g(v:sbf) := o__warmup[t]:sbf = v. realizable G(o1[t]:sbf = 0)."
	"Stream name uses a reserved internal prefix \\(name=o__warmup\\)\n(.*\n)?%1: T\n"
	FAIL_REGEX "\\[1\\] g|%1: F|%2: |UNKNOWN|contradicts itself|ssert|Segmentation|Aborted"
	NO_TRACE REQUIRES sbf)
# The AIGER export checks its input as written, before simplification
# folds the reserved name away. Before: it wrote the circuit.
add_raw_repl_test(refuses_like_run-aiger_checks_input_as_written
	"d=$(mktemp -d) && cd $d && printf 'G((o__warmup[t]:bv[1] = o__warmup[t]:bv[1]) && o1[t]:bv[1] = i1[t]:bv[1]).\\n' | ${TAU_RUN} gen --aiger -; ls $d; rm -rf $d"
	"Stream name uses a reserved internal prefix \\(name=o__warmup\\)"
	FAIL_REGEX "generated:|a[.]aag|contradicts itself|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt bv)

# ltl explains the formula realizable decides, and asks realizable for its
# verdict: it refuses the same input first, with `run`'s error. Before: its
# trace, the error, then UNKNOWN.
add_refuses_like_run_test(ltl_reserved ltl
	"${_reserved_safety}" "${_refuses_like_run_reserved}" REQUIRES bv)
add_refuses_like_run_test(ltl_free_variable ltl
	"${_free_game}" "${_refuses_like_run_free}" REQUIRES ltlsynt bv)
