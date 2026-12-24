#
# valid command
#

include(add_repl_test)

# the valid command checks if no trace violates a Tau formula and prints
# T or F
add_repl_test(valid_cmd-t "valid T" ": T")
add_repl_test(valid_cmd-formula "valid all x (x = 0)" ": F")
add_repl_test(valid_cmd-excluded_middle "valid all x (x=0 || !x=0)" ": T")

# tautologies (always T)
add_repl_test(valid_cmd-tautology "valid T || F"         ": T")

# non-tautologies
add_repl_test(valid_cmd-F         "valid F"              ": F")
add_repl_test(valid_cmd-not_valid "valid all X (X = 0)"          ": F")
add_repl_test(valid_cmd-not_valid2 "valid all X (X != 0)"        ": F")

# valid with rec-relation defs
add_repl_test(valid_cmd-rr_pred "p(X) := T. valid all t (p(t))" ": T")

# history references
add_repl_test(valid_cmd-mem_rel  "T.  valid %-0"  "%1[^:]*: T.*%[0-9]+[^:]*: T")
add_repl_test(valid_cmd-mem_abs  "T.  valid %1"   "%1[^:]*: T.*%[0-9]+[^:]*: T")
add_repl_test(valid_cmd-mem_last "T.  valid %"    "%1[^:]*: T.*%[0-9]+[^:]*: T")
add_repl_test(valid_cmd-mem_F    "F.  valid %"    "%1[^:]*: F.*%[0-9]+[^:]*: F")

# satisfiability: bv (cvc5)
add_repl_test(valid_cmd-bv-cvc5-implicit_exists_neg   "valid ! (all x x + <:y> = { 1 }:bv[4])"           ": T")
add_repl_test(valid_cmd-bv-cvc5-positive_neg          "valid ! (all x x > { 0 }:bv[4])"               ": T")
add_repl_test(valid_cmd-bv-cvc5-plus_one_eq_neg       "valid ! (all x x + { 1 } = { 1 }:bv[4])"       ": T")
add_repl_test(valid_cmd-bv-cvc5-plus_one_lt_neg       "valid ! (all x x + { 1 } < { 1 }:bv[4])"       ": T")
add_repl_test(valid_cmd-bv-cvc5-typed_plus_one_lt_neg "valid ! (all x x + { 1 }:bv[4] < { 1 }:bv[4])" ": T")

# hooks: two-sided `valid (A) <-> (B)` equivalence, migrated from tests/unit/test_hooks.cpp
add_repl_test(valid_cmd-hooks_wff_imply-02_t_imply_x_eq_x            "valid (T -> <:x> = 0) <-> (<:x> = 0)"                      ": T")
add_repl_test(valid_cmd-hooks_wff_imply-03_x_imply_f_eq_negx         "valid all x (((x = 0) -> F) <-> (!(x = 0)))"                 ": T")
add_repl_test(valid_cmd-hooks_wff_imply-06_non_degenerate_not_t      "valid all x, y ((x = 0) -> (y = 0))"                            ": F")
add_repl_test(valid_cmd-hooks_wff_imply-06_non_degenerate_not_f      "valid all x, y (!((x = 0) -> (y = 0)))"                         ": F")

add_repl_test(valid_cmd-hooks_wff_rimply-01_x_rimply_y_eq_y_imply_x  "valid all x, y (((x = 0) <- (y = 0)) <-> ((y = 0) -> (x = 0)))" ": T")
add_repl_test(valid_cmd-hooks_wff_rimply-02_f_rimply_x_eq_negx       "valid all x ((F <- (x = 0)) <-> (!(x = 0)))"                 ": T")
add_repl_test(valid_cmd-hooks_wff_rimply-03_x_rimply_t_eq_x          "valid ((<:x> = 0) <- T) <-> (<:x> = 0)"                    ": T")

add_repl_test(valid_cmd-hooks_wff_equiv-01_f_equiv_x_eq_negx         "valid all x ((F <-> (x = 0)) <-> (!(x = 0)))"                ": T")
add_repl_test(valid_cmd-hooks_wff_equiv-02_t_equiv_x_eq_x            "valid (T <-> (<:x> = 0)) <-> (<:x> = 0)"                   ": T")
add_repl_test(valid_cmd-hooks_wff_equiv-03_x_equiv_f_eq_negx         "valid all x (((x = 0) <-> F) <-> (!(x = 0)))"                ": T")
add_repl_test(valid_cmd-hooks_wff_equiv-04_x_equiv_t_eq_x            "valid ((<:x> = 0) <-> T) <-> (<:x> = 0)"                   ": T")

add_repl_test(valid_cmd-hooks_wff_conditional-01_f_cond_x_y_eq_y     "valid all x, y ((F ? (x = 0) : (y = 0)) <-> (y = 0))"           ": T")
add_repl_test(valid_cmd-hooks_wff_conditional-02_t_cond_x_y_eq_x     "valid (T ? (<:x> = 0) : (<:y> = 0)) <-> (<:x> = 0)"           ": T")
add_repl_test(valid_cmd-hooks_wff_conditional-03_z_cond_x_x_eq_x     "valid all x, z (((z = 0) ? (x = 0) : (x = 0)) <-> (x = 0))"     ": T")
add_repl_test(valid_cmd-hooks_wff_conditional-04_non_degenerate_ne_x "valid all x, y, z (((z = 0) ? (x = 0) : (y = 0)) <-> (x = 0))"     ": F")
add_repl_test(valid_cmd-hooks_wff_conditional-04_non_degenerate_ne_y "valid all x, y, z (((z = 0) ? (x = 0) : (y = 0)) <-> (y = 0))"     ": F")

add_repl_test(valid_cmd-hooks_wff_lt_lteq-01_lt_expansion            "valid all x, y ((x < y) <-> ((x & y') = 0 && x != y))"          ": T")
add_repl_test(valid_cmd-hooks_wff_lt_lteq-02_lteq_expansion          "valid all x, y ((x <= y) <-> ((x & y') = 0))"                   ": T")

# AP1-1: the same normalization failure, reached through valid_spec's
# is_tau_impl call instead of is_tau_formula_sat. `valid` reports the
# structured error instead of deciding a verdict.
add_repl_test(valid_cmd-oscillating_definition
	"f(x) := f(x)'. valid f(1) = 0" "comes back to itself with the same arguments" NO_FAIL_REGEX)

# issue #132: `valid` takes a formula; a term is rejected instead of aborting
# on a cvc5 exception
add_repl_test(valid_cmd-issue132_bv1_term "valid x:bv[1]" "Invalid formula" NO_FAIL_REGEX)
add_repl_test(valid_cmd-issue132_bv1_constant "valid 0:bv[1]" "Invalid formula" NO_FAIL_REGEX)
add_repl_test(valid_cmd-issue132_bv64_term "valid x:bv[64]" "Invalid formula" NO_FAIL_REGEX)
add_repl_test(valid_cmd-issue132_sbf_term "valid x:sbf" "Invalid formula" NO_FAIL_REGEX)
add_repl_test(valid_cmd-issue132_bv_formula_control "valid <:x>:bv[1] = <:x>:bv[1]" ": T")

# a top-level sometimes is decided, not rejected as a Boolean combination
# of models
add_repl_test(valid_cmd-issue144_sometimes_tautology "valid sometimes (o1[t] = 0 || o1[t] != 0)" ": T")
add_repl_test(valid_cmd-issue144_sometimes_input_tautology "valid sometimes (i1[t] = 0 || i1[t] != 0)" ": T")
add_repl_test(valid_cmd-issue144_sometimes_atom "valid sometimes o1[t] = 1" ": F")
add_repl_test(valid_cmd-issue144_always_implies_sometimes "valid (always o1[t] = 1) -> (sometimes o1[t] = 1)" ": T")
add_repl_test(valid_cmd-issue144_sometimes_implies_always "valid (sometimes o1[t] = 1) -> (always o1[t] = 1)" ": F")
# The constant-one input refutes GF(i1 = 0). A stream outside the
# formula cannot change that trace or impose a type on the temporary
# output that stands for i1.
add_multiline_repl_test(valid_cmd-fresh_output_direction
	"%1: F[\r\n]"
	"o_in_i1:sbf := in console" "o_in_i1_:sbf := in console"
	"valid G F (i1[t]:sbf = 0)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: T" REQUIRES ltlsynt)
add_multiline_repl_test(valid_cmd-fresh_output_type
	"%1: F[\r\n]"
	"o_in_i1:bv[2] := out console" "valid G F (i1[t]:sbf = 0)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: T" REQUIRES bv)

# The temporary output used by valid must not claim a type in the
# session. A later command can still declare that name as an input.
add_multiline_repl_test(valid_cmd-fresh_output_released
	"%1: F.*%1: F[\r\n]"
	"valid G F (i1[t]:sbf = 0)" "o_in_i1:bv[2] := in console"
	"realizable o_in_i1[0]:bv[2] = 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|Incompatible type information|%[12]: T" REQUIRES bv)

# validity is over traces: a trace whose input is never 1 violates these, so
# the input must not be read universally when `always ¬ψ` is decided
add_repl_test(valid_cmd-issue144_sometimes_input_atom "valid sometimes i1[t] = 1" ": F")
add_repl_test(valid_cmd-issue144_sometimes_input_or_output "valid sometimes (o1[t] = 1 || i1[t] = 1)" ": F")
add_repl_test(valid_cmd-issue144_sometimes_or_always_input "valid (sometimes i1[t] = 1) || (always i1[t] = 1)" ": F")
add_repl_test(valid_cmd-issue144_input_excluded_middle "valid (sometimes i1[t] = 1) || (always i1[t] != 1)" ": T")

# GitHub #148: a qlt disequality removes one point of a dense order, which
# empties the set only when the other constraints pin the variable to that point
add_repl_test(valid_cmd-qlt_neq-constant_singleton "valid ex x ({1}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != <:a>:qlt)" ": F")
add_repl_test(valid_cmd-qlt_neq-symbolic_singleton_equivalence "valid all a, b ((ex x (a:qlt <= x:qlt && x:qlt <= a:qlt && x:qlt != b:qlt)) <-> a:qlt != b:qlt)" ": T")
add_repl_test(valid_cmd-qlt_neq-constant_singleton_equivalence "valid all a ((ex x ({1}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != a:qlt)) <-> a:qlt != {1}:qlt)" ": T")
add_repl_test(valid_cmd-qlt_neq-open_constant_interval "valid all a (ex x ({0}:qlt < x:qlt && x:qlt < {1}:qlt && x:qlt != a:qlt))" ": T")
add_repl_test(valid_cmd-qlt_neq-closed_constant_interval "valid all a (ex x ({0}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != a:qlt))" ": T")
add_repl_test(valid_cmd-qlt_neq-open_symbolic_interval "valid all a, b, c (a:qlt < b:qlt -> (ex x (a:qlt < x:qlt && x:qlt < b:qlt && x:qlt != c:qlt)))" ": T")
add_repl_test(valid_cmd-qlt_neq-closed_symbolic_interval "valid all a, b, c (a:qlt < b:qlt -> (ex x (a:qlt <= x:qlt && x:qlt <= b:qlt && x:qlt != c:qlt)))" ": T")

# A chain of <-> over always and sometimes statements that read step t: each
# <-> negates a conjunction, and the temporal layer's DNF grew clauses
# reduce could not fold while the always statements of a clause were merged
# before every reduce. Four statements took minutes; the answers come from
# Spot (ltlfilt) on the same formulas.
add_repl_test(valid_cmd-iff_chain_of_always_statements_is_associative
	"valid ((((G (o1[t]:bv[1] = {1}:bv[1])) <-> (G (o2[t]:bv[1] = {1}:bv[1]))) <-> (G (o3[t]:bv[1] = {1}:bv[1]))) <-> (G (o4[t]:bv[1] = {1}:bv[1]))) <-> (((G (o1[t]:bv[1] = {1}:bv[1])) <-> (G (o2[t]:bv[1] = {1}:bv[1]))) <-> ((G (o3[t]:bv[1] = {1}:bv[1])) <-> (G (o4[t]:bv[1] = {1}:bv[1]))))"
	": T" TIMEOUT 60)
# valid decides the negation of the normal form. Unless the temporal layer
# is put in reduced DNF, the 16 clauses of such a chain do not fold, and
# their negation has a path for every choice of one literal per clause,
# millions for four statements. Associativity holds whatever the
# statements are.
add_repl_test(valid_cmd-iff_chain_of_always_and_sometimes_is_associative
	"valid ((((G (o1[t]:bv[1] = {1}:bv[1])) <-> (F (o2[t]:bv[1] = {1}:bv[1]))) <-> (G (o3[t]:bv[1] = {1}:bv[1]))) <-> (F (o4[t]:bv[1] = {1}:bv[1]))) <-> (((G (o1[t]:bv[1] = {1}:bv[1])) <-> (F (o2[t]:bv[1] = {1}:bv[1]))) <-> ((G (o3[t]:bv[1] = {1}:bv[1])) <-> (F (o4[t]:bv[1] = {1}:bv[1]))))"
	": T" TIMEOUT 60)
add_repl_test(valid_cmd-iff_chain_of_always_and_sometimes_is_satisfiable
	"sat ((((G (o1[t]:bv[1] = {1}:bv[1])) <-> (F (o2[t]:bv[1] = {1}:bv[1]))) <-> (G (o3[t]:bv[1] = {1}:bv[1]))) <-> (F (o4[t]:bv[1] = {1}:bv[1])))"
	": T" TIMEOUT 60)
add_repl_test(valid_cmd-iff_chain_of_always_and_sometimes_is_not_valid
	"valid ((((G (o1[t]:bv[1] = {1}:bv[1])) <-> (F (o2[t]:bv[1] = {1}:bv[1]))) <-> (G (o3[t]:bv[1] = {1}:bv[1]))) <-> (F (o4[t]:bv[1] = {1}:bv[1])))"
	": F" TIMEOUT 60)
add_repl_test(valid_cmd-iff_chain_over_two_streams_is_not_valid
	"valid ((((G (o1[t]:bv[1] = {0}:bv[1])) || (F (o2[t]:bv[1] = {0}:bv[1]))) <-> ((G (o2[t]:bv[1] = {1}:bv[1])) <-> (F (o2[t]:bv[1] = {1}:bv[1])))) <-> (((G (o2[t]:bv[1] = {0}:bv[1])) && (F (o2[t]:bv[1] = {0}:bv[1]))) || (G (o1[t]:bv[1] = {1}:bv[1]))))"
	": F" TIMEOUT 60)
add_repl_test(valid_cmd-iff_chain_over_two_streams_is_satisfiable
	"sat ((((G (o1[t]:bv[1] = {0}:bv[1])) || (F (o2[t]:bv[1] = {0}:bv[1]))) <-> ((G (o2[t]:bv[1] = {1}:bv[1])) <-> (F (o2[t]:bv[1] = {1}:bv[1])))) <-> (((G (o2[t]:bv[1] = {0}:bv[1])) && (F (o2[t]:bv[1] = {0}:bv[1]))) || (G (o1[t]:bv[1] = {1}:bv[1]))))"
	": T" TIMEOUT 60)

# Conjoined `!(G a && G b)` over streams of their own, with no <-> at all:
# each is one goal `F (!a || !b)`. Pushed over the conjunction as it stands
# each gave `F !a || F !b`, and ten of them 1024 clauses where the
# normal form has ten goals. The size is
# checked in test_integration-wff_normalization; here the normal form of
# three pairs, and its meaning.
set(_pairs3 "!((G (o1[t]:bv[1] = 0)) && (G (o4[t]:bv[1] = 0))) && !((G (o2[t]:bv[1] = 0)) && (G (o5[t]:bv[1] = 0))) && !((G (o3[t]:bv[1] = 0)) && (G (o6[t]:bv[1] = 0)))")
set(_pairs3_expanded "((F (o1[t]:bv[1] != 0)) || (F (o4[t]:bv[1] != 0))) && ((F (o2[t]:bv[1] != 0)) || (F (o5[t]:bv[1] != 0))) && ((F (o3[t]:bv[1] != 0)) || (F (o6[t]:bv[1] != 0)))")
add_repl_test(valid_cmd-negated_always_pairs_normal_form
	"normalize ${_pairs3}"
	"%1: F \\([^&\r\n]*\\|\\|[^&\r\n]*\\) && F \\([^&\r\n]*\\|\\|[^&\r\n]*\\) && F \\([^&\r\n]*\\|\\|[^&\r\n]*\\)(\r|\n|$)"
	TIMEOUT 60)
add_repl_test(valid_cmd-negated_always_pairs_is_satisfiable
	"sat ${_pairs3}" ": T" TIMEOUT 60)
add_repl_test(valid_cmd-negated_always_pairs_exclude_a_pair
	"sat (${_pairs3}) && (G (o2[t]:bv[1] = 0 && o5[t]:bv[1] = 0))"
	": F" TIMEOUT 60)
add_repl_test(valid_cmd-negated_always_pairs_imply_their_expansion
	"valid (${_pairs3}) -> (${_pairs3_expanded})" ": T" TIMEOUT 60)
add_repl_test(valid_cmd-negated_always_pairs_follow_from_their_expansion
	"valid (${_pairs3_expanded}) -> (${_pairs3})" ": T" TIMEOUT 60)
add_repl_test(valid_cmd-negated_always_pairs_do_not_fix_one_stream
	"valid (${_pairs3}) -> (F (o1[t]:bv[1] != 0))" ": F" TIMEOUT 60)

# A chain of <-> over statements that all have the same lookback: they all
# start at that step, so the chain is put in DNF as one over statements that
# read step t. Four such statements ran past any timeout while every
# non-zero lookback was sent the other way. Every statement starts at step
# 0, so each reads one step ahead, which the delay reads one step back from
# step 1 on: these are (((G a <-> F b) <-> G c) <-> F d) for
# a = (o1 <-> X o1) and so on, and the answers are those of Spot (ltlfilt)
# for that formula.
set(_same1 "(G (o1[t+1]:bv[1] = o1[t]:bv[1]))")
set(_same2 "(F (o2[t+1]:bv[1] = o2[t]:bv[1]))")
set(_same3 "(G (o3[t+1]:bv[1] = o3[t]:bv[1]))")
set(_same4 "(F (o4[t+1]:bv[1] = o4[t]:bv[1]))")
set(_same_chain "(((${_same1} <-> ${_same2}) <-> ${_same3}) <-> ${_same4})")
add_repl_test(valid_cmd-iff_chain_with_one_lookback_is_satisfiable
	"sat ${_same_chain}" ": T" TIMEOUT 60)
add_repl_test(valid_cmd-iff_chain_with_one_lookback_is_not_valid
	"valid ${_same_chain}" ": F" TIMEOUT 60)
add_repl_test(valid_cmd-iff_chain_with_one_lookback_is_associative
	"valid ${_same_chain} <-> ((${_same1} <-> ${_same2}) <-> (${_same3} <-> ${_same4}))"
	": T" TIMEOUT 60)
# its negation with the last statement turned is the same chain
add_repl_test(valid_cmd-iff_chain_with_one_lookback_negated
	"valid ${_same_chain} <-> !(((${_same1} <-> ${_same2}) <-> ${_same3}) <-> (G (o4[t+1]:bv[1] != o4[t]:bv[1])))"
	": T" TIMEOUT 60)
# Statements with different lookbacks started at different steps (beside a
# statement that looks two steps back the first one started at step 2 and
# left o1[0] free). Every statement starts at step 0 now. The implication
# holds for every value chosen for the samples before step 0, as its
# antecedent asks what its consequent does: T, which the interpreter may
# refuse, naming the reads, since it bounds each occurrence of a read on
# its own. In the equivalence the missing sample of o2 decides the verdict:
# sat names the read, never answering.
set(_unequal_open ": [TF](\r|\n|$)|Assertion|Segmentation fault|terminate called")
add_repl_test(valid_cmd-iff_of_unequal_lookbacks_keeps_the_starts
	"valid ((G (o1[t-1]:bv[1] = 0)) && (G (o2[t-2]:bv[1] = 0))) -> (G (o1[t-1]:bv[1] = 0))"
	"before step 0|: T(\r|\n|$)"
	FAIL_REGEX ": F(\r|\n|$)|Assertion|Segmentation fault|terminate called" TIMEOUT 60)
add_repl_test(valid_cmd-iff_of_unequal_lookbacks_differs_from_equal_ones
	"sat ((G (o1[t]:bv[1] = 1)) <-> (G (o2[t]:bv[1] = o2[t-1]:bv[1]))) && (F (o1[t]:bv[1] = 0)) && (G (o2[t]:bv[1] = o2[t-1]:bv[1]))"
	"before step 0" FAIL_REGEX "${_unequal_open}" TIMEOUT 60)

# A bare conjunct at a fixed step beside a sometimes statement holds at that
# step: o2[0] is not both 0 and 1. The conjunct was dropped, and the negated
# implication satisfiable. The control asks for 1 at another step.
add_repl_test(valid_cmd-fixed_step_beside_a_goal_at_it
	"valid (o2[0]:sbf = 0) -> !(F(o2[0]:sbf = 1))"
	"%1: T[\r\n]" FAIL_REGEX "%1: F" REQUIRES sbf)
add_repl_test(valid_cmd-fixed_step_beside_a_goal_after_it
	"valid (o2[0]:sbf = 0) -> !(F(o2[1]:sbf = 1))"
	"%1: F[\r\n]" FAIL_REGEX "%1: T" REQUIRES sbf)

# A statement about step 0 alone beside one that always holds and reads a step
# back. The negation was one clause, which starts at step 1 because of that read,
# and the first statement can no longer be broken there. The control's first
# statement holds whatever o1[0] is.
set(_holds "((always ([t > 0] -> o3[t]:TY = o3[t-1]:TY)) || (sometimes ([t > 0] && o3[t]:TY != o3[t-1]:TY)))")
set(_open_holds "((always o3[t]:TY = o3[t-1]:TY) || (sometimes o3[t]:TY != o3[t-1]:TY))")
set(_first_until "((o1[t]:TY = 0) until ([t > 0]))")
set(_first_weak "((o1[t]:TY = 0 || [t > 0]) W F)")
set(_first_nested "(([t > 0] || ((o1[t]:TY = 0) until (o2[t]:TY = 1))) W F)")
set(_first_nothing "((o1[t]:TY = 0) until ([t > 0] || o1[t]:TY != 0))")
foreach(_ty "sbf" "bv[1]")
	string(REGEX REPLACE "[^a-z]" "" _n "${_ty}")
	foreach(_case "until F T" "weak F T" "nested F T" "nothing T F")
		string(REPLACE " " ";" _case "${_case}")
		list(GET _case 0 _first)
		list(GET _case 1 _right)
		list(GET _case 2 _wrong)
		set(_plain "valid ${_first_${_first}} && ${_holds}")
		set(_value "valid { ${_first_${_first}} && ${_open_holds} }:tau = 1")
		foreach(_form "plain" "value")
			string(REPLACE "TY" "${_ty}" _q "${_${_form}}")
			add_repl_test(valid_cmd-step_0_beside_a_read_back_${_first}_${_form}_${_n}
				"${_q}" "%1: ${_right}[\r\n]" FAIL_REGEX "%1: ${_wrong}"
				TIMEOUT 60 REQUIRES ltlsynt sbf bv)
		endforeach()
	endforeach()
endforeach()
# the same beside a statement that reads a step ahead
set(_ahead "((always o3[t+1]:bv[1] = o3[t]:bv[1]) || (sometimes o3[t+1]:bv[1] != o3[t]:bv[1]))")
add_repl_test(valid_cmd-step_0_beside_a_read_ahead
	"valid ((o1[t]:bv[1] = 0) until ([t > 0])) && ${_ahead}"
	"%1: F[\r\n]" FAIL_REGEX "%1: T" TIMEOUT 60 REQUIRES ltlsynt bv)
add_repl_test(valid_cmd-step_0_beside_a_read_ahead_holds
	"valid ((o1[t]:bv[1] = 0) until ([t > 0] || o1[t]:bv[1] != 0)) && ${_ahead}"
	"%1: T[\r\n]" FAIL_REGEX "%1: F" TIMEOUT 60 REQUIRES ltlsynt bv)
# A statement that holds at step 0 only beside one that always holds and reads
# another step: the negation was asked from step 1 on, where the first is false.
set(_at_0 "(sometimes [t = 0])")
set(_any_pair "(always ([t > 0] -> (o3[t]:bv[1] = 0 || o3[t-1]:bv[1] = 0 || (o3[t]:bv[1] = 1 && o3[t-1]:bv[1] = 1))))")
set(_weak_holds "((o2[t]:bv[1] = 0) W T)")
string(REPLACE "TY" "bv[1]" _back "${_holds}")
foreach(_case "back" "ahead" "any_pair")
	add_repl_test(valid_cmd-holds_at_step_0_beside_${_case}
		"valid ${_at_0} && ${_${_case}}"
		"%1: T[\r\n]" FAIL_REGEX "%1: F" TIMEOUT 60 REQUIRES bv)
endforeach()
add_repl_test(valid_cmd-holds_at_step_0_beside_a_weak_until
	"valid ${_at_0} && ${_any_pair} && ${_weak_holds}"
	"%1: T[\r\n]" FAIL_REGEX "%1: F" TIMEOUT 60 REQUIRES ltlsynt bv)
add_repl_test(valid_cmd-may_fail_at_step_0_beside_back
	"valid (sometimes ([t = 0] && o1[t]:bv[1] = 0)) && ${_back}"
	"%1: F[\r\n]" FAIL_REGEX "%1: T" TIMEOUT 60 REQUIRES bv)
# A statement that a read ahead delays, asked from step 1 on, beside one that reads
# back or nowhere, each true on every trace. `!` over the whole conjunction lost the
# start of the first one where its reads fold away.
set(_delayed "([t = 0] until ([t > 0] && (o1[t+1]:bv[1] = 0 || o1[t+1]:bv[1] = 1)))")
set(_delayed_left "(([t = 0] && (o1[t+1]:bv[1] = 0 || o2[t+1]:bv[1] = 0 || (o1[t+1]:bv[1] = 1 && o2[t+1]:bv[1] = 1))) until [t > 0])")
set(_delayed_other "(([t = 0] && (o3[t+1]:bv[1] = 0 || o4[t+1]:bv[1] = 0 || (o3[t+1]:bv[1] = 1 && o4[t+1]:bv[1] = 1))) until [t > 0])")
set(_nested "(always (([t = 0] || [t > 0]) && (sometimes [t > 3])))")
set(_pair_ahead "(always (o3[t+1]:bv[1] = 0 || o3[t]:bv[1] = 0 || (o3[t+1]:bv[1] = 1 && o3[t]:bv[1] = 1)))")
foreach(_case "delayed any_pair" "delayed_left any_pair" "nested any_pair"
	"delayed pair_ahead" "delayed_left pair_ahead" "nested pair_ahead"
	"delayed weak_holds" "delayed_left weak_holds" "delayed_left delayed_other")
	string(REPLACE " " ";" _case "${_case}")
	list(GET _case 0 _one)
	list(GET _case 1 _other)
	add_repl_test(valid_cmd-${_one}_beside_${_other}
		"valid ${_${_one}} && ${_${_other}}"
		"%1: T[\r\n]" FAIL_REGEX "%1: F" TIMEOUT 60 REQUIRES ltlsynt bv)
endforeach()
# the controls: one trace breaks the first statement at step 1
add_repl_test(valid_cmd-delayed_may_fail_beside_any_pair
	"valid ([t = 0] until ([t > 0] && o1[t+1]:bv[1] = 0)) && ${_any_pair}"
	"%1: F[\r\n]" FAIL_REGEX "%1: T" TIMEOUT 60 REQUIRES ltlsynt bv)
add_repl_test(valid_cmd-delayed_follows_from_a_fixed_step
	"valid (o5[0]:bv[1] = 0) -> ${_delayed}"
	"%1: T[\r\n]" FAIL_REGEX "%1: F" TIMEOUT 60 REQUIRES ltlsynt bv)

# A statement delayed by a read ahead whose literal of that read folds away,
# beside one that always holds and reads back less far, as far, or further. Each
# trace that breaks it does so from step 0 on: o1 = 0 1 1 ..., o1 = 0 0 1 1 ...
# and o1 = 0 0 1 ..., with o2 = 0 throughout.
set(_back_2 "((always ([t > 1] -> o3[t]:bv[1] = o3[t-2]:bv[1])) || (sometimes ([t > 1] && o3[t]:bv[1] != o3[t-2]:bv[1])))")
set(_ahead_1 "(sometimes (o1[t+1]:bv[1] = o1[0]:bv[1] || (sometimes o2[t+1]:bv[1] = 1)))")
set(_ahead_2 "(sometimes (o1[t+2]:bv[1] = o1[1]:bv[1] || (sometimes o2[t+2]:bv[1] = 1)))")
set(_ahead_at_0 "(sometimes ([t < 1] && (o1[t+1]:bv[1] = 1 || o1[t+2]:bv[1] = 0 || (sometimes o2[t+1]:bv[1] = 1))))")
set(_ahead_1_holds "(sometimes (o1[t+1]:bv[1] != o1[0]:bv[1] || (sometimes o1[t+1]:bv[1] = o1[0]:bv[1])))")
set(_ahead_2_holds "(sometimes (o1[t+2]:bv[1] != o1[1]:bv[1] || (sometimes o1[t+2]:bv[1] = o1[1]:bv[1])))")
foreach(_one "ahead_1" "ahead_2" "ahead_at_0" "ahead_1_holds" "ahead_2_holds")
	set(_right F)
	set(_wrong T)
	if (_one MATCHES "_holds$")
		set(_right T)
		set(_wrong F)
	endif()
	foreach(_other "back" "back_2")
		add_repl_test(valid_cmd-${_one}_beside_${_other}
			"valid ${_${_one}} && ${_${_other}}"
			"%1: ${_right}[\r\n]" FAIL_REGEX "%1: ${_wrong}"
			TIMEOUT 60 REQUIRES ltlsynt bv)
	endforeach()
	# the same formula under two commands of one line: sat reads it as written
	add_repl_test(valid_cmd-${_one}_beside_back_after_sat
		"sat ${_${_one}} && ${_back}. valid ${_${_one}} && ${_back}"
		"%1: T[\r\n].*%[12]: ${_right}[\r\n]" FAIL_REGEX "%2: ${_wrong}"
		TIMEOUT 60 REQUIRES ltlsynt bv)
endforeach()
