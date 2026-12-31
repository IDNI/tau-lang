#
# A Tau constant keeps its formula with its reads ahead moved back: a
# statement that reads only ahead, `always o2[t+1] = 1`, is delayed to
# `always o2[t] = 1`, and must then start one step later. The literal
# `o2[t-1] = o2[t-1]` that kept its start was folded away by the
# construction hooks, so the statement started at step 0 beside a fixed
# read: `{o2[0] = 0 && always o2[t+1] = 1}` asked o2[0] = 1 and was 0. A
# constant now keeps that start with a time constraint, `always ([t < 1]
# || o2[t] = 1)`, as the same formula at top level does with its warm-up.
#

include(add_repl_test)
include(tau_repl_pack)

set(_read_ahead_start_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")

# read_ahead_start_test(<name> <cmd> <verdict> <wrong>): the verdict of the
# one command, failing on the verdict <wrong>
function(read_ahead_start_test name cmd verdict wrong)
	add_repl_test(tau_constant_read_ahead_start-${name} "${cmd}"
		"%1: ${verdict}\n" NO_TRACE
		FAIL_REGEX "${_read_ahead_start_fail}|%1: ${wrong}\n"
		REQUIRES ltlsynt)
endfunction()

# o2 is 0 at step 0 and 1 from step 1 (or 2) on.
read_ahead_start_test(fixed_read_beside_one_ahead
	"sat {o2[0] = 0 && always o2[t+1] = 1}:tau != 0" T F)
read_ahead_start_test(fixed_read_beside_two_ahead
	"sat {o2[0] = 0 && always o2[t+2] = 1}:tau != 0" T F)
# Controls: o2[1] is 1 by the statement; the statement alone holds.
read_ahead_start_test(fixed_read_inside_the_statement
	"sat {o2[1] = 0 && always o2[t+1] = 1}:tau != 0" F T)
read_ahead_start_test(statement_alone
	"sat {always o2[t+1] = 1}:tau != 0" T F)
# A sometimes that reads ahead takes no witness before its start: o2 is 1
# from step 1 on, so o2[t+1] is never 0.
read_ahead_start_test(sometimes_takes_no_witness_before_its_start
	"sat {o2[0] = 0 && always ([t > 0] -> o2[t] = 1) && sometimes o2[t+1] = 0}:tau != 0"
	F T)
# A formula without a temporal operator is one invariant from step 0.
read_ahead_start_test(invariant_beside_fixed_read
	"sat {always (o2[t+1] = 1 && o2[0] = 0)}:tau != 0" T F)
# An until, a weak until and a release that read ahead: nothing is asked of
# o3[0], which each formula fixes to the value the statement does not ask.
read_ahead_start_test(delayed_until
	"sat {o2[0] = 0 && o3[0] = 1 && (o3[t+1] = 0 U o2[t+1] = 1)}:tau != 0" T F)
read_ahead_start_test(delayed_until_left_side
	"sat {o3[0] = 1 && o2[1] = 0 && o3[1] = 1 && ((o3[t+1] = 0) U (o2[t+1] = 1))}:tau != 0"
	F T)
read_ahead_start_test(delayed_until_without_witness
	"sat {o2[0] = 1 && ((o3[t+1] = 0) U (o2[t+1] = 1)) && (always ([t > 0] -> o2[t] = 0))}:tau != 0"
	F T)
read_ahead_start_test(delayed_weak_until
	"sat {o3[0] = 1 && ((o3[t+1] = 0) W (o2[t+1] = 1)) && (always o2[t] = 0)}:tau != 0"
	T F)
read_ahead_start_test(delayed_release
	"sat {o3[0] = 1 && ((o2[t] = 1) R (o3[t+1] = 0)) && (always o2[t] = 0)}:tau != 0"
	T F)

# read_ahead_start_test over bitvectors
function(read_ahead_start_bv_test name cmd verdict wrong)
	add_repl_test(tau_constant_read_ahead_start-${name} "${cmd}"
		"%1: ${verdict}\n" NO_TRACE
		FAIL_REGEX "${_read_ahead_start_fail}|%1: ${wrong}\n"
		REQUIRES ltlsynt bv)
endfunction()

# A read ahead keeps the type written on it, also where no other read of the
# constant tells it.
read_ahead_start_bv_test(typed_always
	"sat {G (o2[t+1]:bv[1] = 1)}:tau != 0" T F)
read_ahead_start_bv_test(typed_two_streams
	"sat {G (o2[t+1]:bv[1] = o3[t+1]:bv[1])}:tau != 0" T F)
read_ahead_start_bv_test(typed_sometimes
	"sat {F (o2[t+1]:bv[1] = 1)}:tau != 0" T F)
read_ahead_start_bv_test(typed_both_values
	"sat {(G (o2[t+1]:bv[1] = 1)) && (F (o2[t+2]:bv[1] = 0))}:tau != 0" F T)
# A once or a historically that reads ahead, whatever the other statements of the
# constant read. A value that is compared can begin after any past: the read at
# the step before it is o1[0], so `O (o1[t+1] = 1)` holds with o1[0] = 1 and
# o1[1] = 0, and `H (o1[t+1] = 1)` asks o1[1] = 1 after every past.
read_ahead_start_bv_test(once_step_1
	"sat {(O (o1[t+1]:bv[1] = 1)) && o1[1]:bv[1] = 0}:tau != 0" T F)
tau_repl_open(tau_constant_read_ahead_start-once_step_1)
read_ahead_start_bv_test(once_other_steps
	"sat {(O (o1[t+1]:bv[1] = 1)) && o1[0]:bv[1] = 0 && o1[2]:bv[1] = 0}:tau != 0" T F)
read_ahead_start_bv_test(once_negated
	"sat {(!(O (o1[t+1]:bv[1] = 1))) && o1[1]:bv[1] = 1}:tau != 0" F T)
read_ahead_start_bv_test(historically_step_1
	"sat {(H (o1[t+1]:bv[1] = 1)) && o1[1]:bv[1] = 0}:tau != 0" F T)
read_ahead_start_bv_test(historically_other_steps
	"sat {(H (o1[t+1]:bv[1] = 1)) && o1[0]:bv[1] = 0 && o1[2]:bv[1] = 0}:tau != 0" T F)
read_ahead_start_bv_test(historically_always
	"sat {(H (G (o1[t+1]:bv[1] = 1))) && o1[2]:bv[1] = 0}:tau != 0" F T)
read_ahead_start_bv_test(historically_always_step_0
	"sat {(H (G (o1[t+1]:bv[1] = 1))) && o1[0]:bv[1] = 0}:tau != 0" T F)
read_ahead_start_bv_test(once_step_1_beside_lookback
	"sat {(O (o1[t+1]:bv[1] = 1)) && (G (o2[t-3]:bv[1] = 1 || o2[t]:bv[1] = 1)) && o1[1]:bv[1] = 0}:tau != 0" T F)
tau_repl_open(tau_constant_read_ahead_start-once_step_1_beside_lookback)
read_ahead_start_bv_test(once_other_steps_beside_lookback
	"sat {(O (o1[t+1]:bv[1] = 1)) && (G (o2[t-3]:bv[1] = 1 || o2[t]:bv[1] = 1)) && o1[0]:bv[1] = 0 && o1[2]:bv[1] = 0}:tau != 0" T F)
read_ahead_start_bv_test(once_negated_beside_lookback
	"sat {(!(O (o1[t+1]:bv[1] = 1))) && (G (o2[t-3]:bv[1] = 1 || o2[t]:bv[1] = 1)) && o1[1]:bv[1] = 1}:tau != 0" F T)
read_ahead_start_bv_test(historically_step_1_beside_lookback
	"sat {(H (o1[t+1]:bv[1] = 1)) && (G (o2[t-3]:bv[1] = 1 || o2[t]:bv[1] = 1)) && o1[1]:bv[1] = 0}:tau != 0" F T)
read_ahead_start_bv_test(historically_other_steps_beside_lookback
	"sat {(H (o1[t+1]:bv[1] = 1)) && (G (o2[t-3]:bv[1] = 1 || o2[t]:bv[1] = 1)) && o1[0]:bv[1] = 0 && o1[2]:bv[1] = 0}:tau != 0" T F)
read_ahead_start_bv_test(historically_always_beside_lookback
	"sat {(H (G (o1[t+1]:bv[1] = 1))) && (G (o2[t-3]:bv[1] = 1 || o2[t]:bv[1] = 1)) && o1[2]:bv[1] = 0}:tau != 0" F T)
read_ahead_start_bv_test(historically_always_step_0_beside_lookback
	"sat {(H (G (o1[t+1]:bv[1] = 1))) && (G (o2[t-3]:bv[1] = 1 || o2[t]:bv[1] = 1)) && o1[0]:bv[1] = 0}:tau != 0" T F)
read_ahead_start_bv_test(once_implied
	"sat {((i1[1]:bv[1] = 1) || (G (o1[t]:bv[1] = 1))) -> (O (o1[t+1]:bv[1] = 1))}:tau != 0" T F)
read_ahead_start_bv_test(once_or_always
	"sat {((O (o1[t+1]:bv[1] = 1)) || (G (o3[t]:bv[1] = 1))) && o1[1]:bv[1] = 0 && o3[4]:bv[1] = 0}:tau != 0" T F)
tau_repl_open(tau_constant_read_ahead_start-once_or_always)
read_ahead_start_bv_test(once_fixed_step
	"sat {((O (o1[0]:bv[1] = 1)) -> (G (o2[t+1]:bv[1] = 1))) && o1[0]:bv[1] = 1 && o2[1]:bv[1] = 0}:tau != 0" F T)
read_ahead_start_bv_test(once_read_now_simplifies_away
	"sat {(O ((o2[t]:bv[1] = 1 && !(o2[t]:bv[1] = 1)) || o1[t+1]:bv[1] = 1)) && o1[2]:bv[1] = 0}:tau != 0" T F)

# A definition a constant calls, of the session or its own: its reads ahead
# keep their start as those written in the constant do. r() asks o1 = 1 from
# step 1 on and says nothing of o1[0]; q() asks for a 1 at some step after 0.
set(_r_ahead "r() := always o1[t+1]:bv[1] = 1")
set(_q_ahead "q() := sometimes o1[t+1]:bv[1] = 1")
read_ahead_start_bv_test(session_definition_as_written_out
	"${_r_ahead}. valid { r() }:tau = { always o1[t+1]:bv[1] = 1 }:tau" T F)
read_ahead_start_bv_test(session_definition_not_from_step_0
	"${_r_ahead}. valid { r() }:tau = { always o1[t]:bv[1] = 1 }:tau" F T)
read_ahead_start_bv_test(session_definition_beside_step_0
	"${_r_ahead}. valid { r() && o1[0]:bv[1] = 0 }:tau = 0" F T)
read_ahead_start_bv_test(session_definition_in_a_side
	"${_r_ahead}. realizable r() &&& o1[0]:bv[1] = 0" T F)
read_ahead_start_bv_test(session_definition_with_a_parameter
	"p(x:bv[1]) := always o1[t+1]:bv[1] = x. valid { p(1) && o1[0]:bv[1] = 0 }:tau = 0"
	F T)
read_ahead_start_bv_test(own_definition_as_written_out
	"valid { ${_r_ahead}. r() }:tau = { always o1[t+1]:bv[1] = 1 }:tau" T F)
read_ahead_start_bv_test(own_definition_beside_step_0
	"valid { ${_r_ahead}. r() && o1[0]:bv[1] = 0 }:tau = 0" F T)
# No later step can be 1, and a 1 at step 0 is not one the statement asks for.
read_ahead_start_bv_test(session_sometimes_in_a_side
	"${_q_ahead}. realizable q() &&& ((always o1[t+1]:bv[1] = 0) && o1[0]:bv[1] = 1)"
	F T)
read_ahead_start_bv_test(session_sometimes_in_an_intersection
	"${_q_ahead}. valid { q() }:tau & { always o1[t+1]:bv[1] = 0 }:tau = 0" T F)
# On the input that is 1 at every step the second side leaves no 1 after step 0.
read_ahead_start_bv_test(session_sometimes_against_an_input
	"${_q_ahead}. realizable q() &&& always o1[t+1]:bv[1] != i1[t]:bv[1]" F T)

# A value typed into a run is read alike: r() is its body written out.
add_multiline_repl_test(tau_constant_read_ahead_start-session_definition_in_a_value
	"o1\\[0\\] := 1[\r\n].*o1\\[1\\] := 0"
	"r() := always o9[t+1]:bv[1] = 1"
	"run 2 steps G((i1[t]:tau = { always o9[t+1]:bv[1] = 1 }:tau -> o1[t]:bv[1] = 1) && (i1[t]:tau != { always o9[t+1]:bv[1] = 1 }:tau -> o1[t]:bv[1] = 0))"
	"r()"
	"always o9[t]:bv[1] = 1"
	FAIL_REGEX "o1\\[0\\] := 0" REQUIRES bv ltlsynt)

# The first steps of a constant are asked as its definitions say it: o3 is o1
# at step 0 too, where the normal form writes o3[t] = o1[t-1].
set(_s_back "(always o1[t]:bv[1] = o1[t-1]:bv[1]) && (always o3[t]:bv[1] = o1[t]:bv[1])")
read_ahead_start_bv_test(session_definition_first_step
	"s() := ${_s_back}. valid { s() && o1[0]:bv[1] = 0 && o3[0]:bv[1] = 1 }:tau = 0"
	T F)
read_ahead_start_bv_test(session_definition_first_step_in_a_side
	"s() := ${_s_back}. realizable s() &&& (o1[0]:bv[1] = 0 && o3[0]:bv[1] = 1)"
	F T)
read_ahead_start_bv_test(own_definition_first_step
	"valid { s() := ${_s_back}. s() && o1[0]:bv[1] = 0 && o3[0]:bv[1] = 1 }:tau = 0"
	T F)

# The calls are expanded before the constant is normalized: an operator over a
# call stays, though the call shows no stream.
read_ahead_start_bv_test(session_definition_under_sometimes
	"p() := o1[t]:bv[1] = 0. valid { (sometimes p()) && o1[0]:bv[1] = 1 }:tau = 0"
	F T)

# The sides in the other order, and beside a rule that looks back.
read_ahead_start_bv_test(session_definition_in_the_other_side
	"${_r_ahead}. realizable o1[0]:bv[1] = 0 &&& r()" T F)
read_ahead_start_bv_test(session_definition_in_either_side_step_1
	"${_r_ahead}. realizable o1[1]:bv[1] = 0 &&& r()" F T)
read_ahead_start_bv_test(session_definition_beside_a_look_back
	"${_r_ahead}. valid { r() }:tau & { always o3[t]:bv[1] = o3[t-1]:bv[1] }:tau & { o1[0]:bv[1] = 0 }:tau = 0" F T)
read_ahead_start_bv_test(session_definition_after_a_look_back
	"${_r_ahead}. valid { o1[1]:bv[1] = 0 }:tau & { always o3[t]:bv[1] = o3[t-1]:bv[1] }:tau & { r() }:tau = 0" T F)
