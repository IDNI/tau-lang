# Values of type tau are sets of programs: 0 is the empty set, `&`, `|`, `^`
# and `'` are the operations of sets.

include(add_repl_test)

# o1 = 0 at every step, and o1 = 1 at some step.
add_repl_test(examples_programs-meet_that_holds_no_program
	"realizable {G o1[t]:bv[1] = 0}:tau & {G F o2[t-1]:bv[1] = 1}:tau & {F o1[t]:bv[1] != 0}:tau != 0"
	": F"
	REQUIRES bv)

# As above, beside a set that reads an input.
add_repl_test(examples_programs-meet_that_holds_no_program_with_an_input
	"realizable {G o1[t]:bv[1] = 0}:tau & {G F o2[t-1]:bv[1] = 1}:tau & {F o1[t]:bv[1] != 0}:tau & {G o3[t]:bv[1] = i1[t]:bv[1]}:tau != 0"
	": F"
	REQUIRES bv)

# o1 = 0 and o2 = 1 at every step.
add_repl_test(examples_programs-meet_that_holds_a_program
	"realizable {G o1[t]:bv[1] = 0}:tau & {G F o2[t-1]:bv[1] = 1}:tau & {F o1[t]:bv[1] = 0}:tau != 0"
	": T"
	REQUIRES bv)

# A program with o1 = 0 whose other outputs are 1 is in the first set only.
add_repl_test(examples_programs-sum_of_five_sets
	"realizable {G o1[t]:bv[1] = 0}:tau ^ {G o2[t]:bv[1] = 0}:tau ^ {G o3[t]:bv[1] = 0}:tau ^ {G o4[t]:bv[1] = 0}:tau ^ {G o5[t]:bv[1] = 0}:tau != 0"
	": T"
	REQUIRES bv)

# a ^ a = 0.
add_repl_test(examples_programs-sum_of_a_set_with_itself
	"realizable {G o1[t]:bv[1] = 0}:tau ^ {G o1[t]:bv[1] = 0}:tau != 0"
	": F"
	REQUIRES bv)

# Each constant has its own definition f.
add_repl_test(examples_programs-union_of_two_with_definitions
	"sat { f(x:sbf) := x = 0. G f(o1[t]:sbf) }:tau | { f(x:sbf) := x = 1. G f(o1[t]:sbf) }:tau != 0"
	": T")

# A law of every Boolean algebra.
add_repl_test(examples_programs-meet_below_its_part
	"valid ({G o1[t]:bv[1] = 0}:tau & {G ([t > 0] -> o2[t-1]:bv[1] = 0)}:tau) <= {G o1[t]:bv[1] = 0}:tau"
	": T"
	REQUIRES bv)

# The order of qlt is dense.
add_repl_test(examples_programs-constant_between_two_points
	"sat <:c>:qlt = {1}:qlt && { always (o1[t]:qlt > <:c>:qlt && o1[t]:qlt < {2}:qlt) }:tau != 0"
	": T"
	REQUIRES qlt)

# The inner c = 0 masks all inputs.
add_repl_test(examples_programs-constant_against_an_input
	"sat { always (i1[t]:sbf & <:c> = 0) }:tau != 0 && <:c>:sbf = {x}:sbf"
	": T")

# With inner c = 1 the input can break the mask, so the complement is nonempty.
add_repl_test(examples_programs-complement_of_a_mask
	"sat <:c>:sbf = 0 && { G(i1[t]:sbf & <:c>:sbf = 0) }:tau' = 0"
	": F"
	REQUIRES ltlsynt)

# o1 = 1 at every step.
add_repl_test(examples_programs-statement_or_statement
	"sat { always o1[t]:bv[1] = 1 || always i1[t]:bv[1] = 0 }:tau != 0"
	": T"
	REQUIRES bv)

# x = 1 and a nonzero constant.
add_repl_test(examples_programs-constant_inside_a_meet
	"sat ex x:tau (x & { <:c>:sbf != 0 && always o1[t]:sbf = 0 }:tau != 0)"
	": T")

# Inner c = 0 permits output 1 even when outer c = 3.
add_repl_test(examples_programs-constant_outside_the_output_bound
	"sat ex x:tau (x & { always o1[t]:bv[2] > <:c>:bv[2] }:tau != 0) && <:c>:bv[2] = {3}:bv[2]"
	": T"
	REQUIRES bv)

# o1 = i1 gives neither 0 nor 1 for sure at step 0.
add_repl_test(examples_programs-copy_is_in_both_complements
	"realizable { o1[0]:bv[1] = 0 }:tau' & { o1[0]:bv[1] = 1 }:tau' & { G(o1[t]:bv[1] = i1[t]:bv[1]) }:tau != 0"
	": T"
	REQUIRES bv ltlsynt)

# The second set lies in the first.
add_repl_test(examples_programs-always_0_is_not_in_the_complement
	"realizable { o1[0]:bv[1] = 0 }:tau' & { G(o1[t]:bv[1] = 0) }:tau != 0"
	": F"
	REQUIRES bv)

# Choose c = 0 inside.
add_repl_test(examples_programs-constant_not_below_every_input
	"sat <:c>:sbf = {x}:sbf && { always (i1[t]:sbf & <:c>:sbf = 0) }:tau != 0"
	": T")

# It moves the start of no other constant.
add_repl_test(examples_programs-read_ahead_in_one_constant
	"sat {G o1[t]:bv[1] = 0}:tau & {G o2[t+1]:bv[1] = 1}:tau & {o2[0]:bv[1] = 0}:tau != 0"
	": T"
	REQUIRES bv)

# o1[0] = 0 is asked by the first.
add_repl_test(examples_programs-read_ahead_in_one_constant_against_step_0
	"sat {G o1[t]:bv[1] = 0}:tau & {G o2[t+1]:bv[1] = 1}:tau & {o1[0]:bv[1] = 1}:tau != 0"
	": F"
	REQUIRES bv)

# (A ^ B) & A = A & B'.
add_repl_test(examples_programs-sum_met_with_its_part
	"valid ({G o1[t]:bv[1] = 0}:tau ^ {G o2[t]:bv[1] = 0}:tau) & {G o1[t]:bv[1] = 0}:tau = {G o1[t]:bv[1] = 0}:tau & {G o2[t]:bv[1] = 0}:tau'"
	": T"
	REQUIRES bv)

# A set and its complement.
add_repl_test(examples_programs-semantic_contradiction
	"realizable (o1[0]:sbf = 1) &&& -(o1[0]:sbf = 1)"
	": F")

# A set and its complement.
add_repl_test(examples_programs-set_and_complement_with_sometimes
	"realizable {sometimes o2[t]:sbf = 0}:tau' & {sometimes o2[t]:sbf = 0}:tau & {always ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf)}:tau != 0"
	": F")

# A set and its complement.
add_repl_test(examples_programs-set_and_complement_on_finite_traces
	"realizable {always o2[t]:sbf = 0}:tau & {always o2[t]:sbf = 0}:tau' & {always ([t > 0] -> i1[t-1]:sbf = 1)}:tau != 0"
	": F"
	FLAGS --ltl-semantics finite)

# {P}' & {P && Q} is empty.
add_repl_test(examples_programs-complement_met_with_a_smaller_set
	"realizable {always (o1[t]:sbf = 0 && ([t > 0] -> o2[t]:sbf = o2[t-1]:sbf))}:tau' & {always (o1[t]:sbf = 0 && ([t > 0] -> o2[t]:sbf = o2[t-1]:sbf) && o3[t]:sbf = 1)}:tau != 0"
	": F")

# o1 is of type sbf in both operands.
add_repl_test(examples_programs-type_of_a_stream_across_operands
	"realizable (o1[0]:sbf = 1) &&& (o1[0] = 0)"
	": F")

# The program does not choose i1[0].
add_multiline_repl_test(examples_programs-input_asked_for_by_an_operand
	": F"
	STDIN "i1:sbf := in console\\no1:sbf := out console\\nrealizable (o1[0] = 0) &&& (i1[0] = 1)\\nq\\nq\\n")

# Some program does not keep o1 = 0.
add_repl_test(examples_programs-definition_called_in_an_operand
	"p(x:sbf) := x = 0. realizable -(G p(o1[t]:sbf))"
	": T")

# Both sets are o1 = 0 at every step.
add_repl_test(examples_programs-set_against_its_other_spelling
	"realizable (G o1[t]:sbf = 0) &&& -(G ([t > 0] -> o1[t-1]:sbf = 0))"
	": F")

# g[n](x) = A | B for n > 0.
add_multiline_repl_test(examples_programs-recurrence_of_unions
	": T"
	STDIN "g[0](y):tau := {always i1[t]:bv[1] = 0}:tau\\ng[n](y):tau := g[n-1](y) | {o1[0]:bv[1] = 1}:tau\\nvalid all x:tau g(x):tau = ({always i1[t]:bv[1] = 0}:tau | {o1[0]:bv[1] = 1}:tau)\\nq\\nq\\n"
	REQUIRES bv ltlsynt)

# Every set but 0 has a smaller one that is not 0.
add_repl_test(examples_programs-no_atoms
	"valid all x:tau (x != 0 -> ex y:tau (y != 0 && y < x))"
	": T")

# A law of every Boolean algebra.
add_repl_test(examples_programs-join_of_two_zeros
	"valid all x:tau all y:tau (x = 0 && y = 0 -> (x | y) = 0)"
	": T")

# The inner constants are the same set.
add_repl_test(examples_programs-constant_inside_a_constant
	"sat (G o1[t]:bv[1] = 0) && { { G o1[t] = 0 }:tau = { G o1[t]:bv[1] = 0 }:tau }:tau != 0"
	": T"
	REQUIRES bv)

# o2 has the type written beside it.
add_repl_test(examples_programs-type_from_the_rest_of_the_line
	"sat { G o2[t]:bv[1] = 1 }:tau != 0 && (G o2[t] = 1)"
	": T"
	REQUIRES bv)

# A | (A & B) = A.
add_repl_test(examples_programs-absorption
	"sat {always o1[t]:bv[1] = 0}:tau | ({always o1[t]:bv[1] = 0}:tau & {always o2[t]:bv[1] = 0}:tau) = {always o1[t]:bv[1] = 0}:tau"
	": T"
	REQUIRES bv)

# A & A' is empty.
add_repl_test(examples_programs-meet_with_complements
	"sat {always o1[t]:bv[1] = 0}:tau & {always o1[t]:bv[1] = 0}:tau' & {always o2[t]:bv[1] = 0}:tau' = 0"
	": T"
	REQUIRES bv)

# A & (A | B) = A.
add_repl_test(examples_programs-absorption_of_a_join
	"sat {always o1[t]:bv[1] = 0}:tau & ({always o1[t]:bv[1] = 0}:tau | {always o2[t]:bv[1] = 0}:tau) = {always o1[t]:bv[1] = 0}:tau"
	": T"
	REQUIRES bv)

# It gives 0 for one input and 1 for another.
add_repl_test(examples_programs-copy_of_the_first_input
	"sat ({ o3[0]:bv[1] = i1[0]:bv[1] }:tau & { o3[0]:bv[1] != 0 }:tau' & { o3[0]:bv[1] != 1 }:tau') != 0"
	": T"
	REQUIRES bv ltlsynt)

# A & A' is empty.
add_repl_test(examples_programs-meet_with_its_complement
	"sat {always o1[t]:sbf = 0}:tau & {always o1[t]:sbf = 0}:tau' != 0"
	": F")

# It moves the start of no other constant.
add_repl_test(examples_programs-read_back_in_one_constant
	"sat {G o1[t]:sbf = 0}:tau & {G o2[t-1]:sbf = 0}:tau & {o1[0]:sbf = 1}:tau != 0"
	": F")

# The same set.
add_repl_test(examples_programs-order_of_six_conjuncts
	"sat {G(o1[t]:sbf = 0 && o2[t]:sbf = 0 && o3[t]:sbf = 0 && o4[t]:sbf = 0 && o5[t]:sbf = 0 && o6[t]:sbf = 0)}:tau = {G(o6[t]:sbf = 0 && o5[t]:sbf = 0 && o4[t]:sbf = 0 && o3[t]:sbf = 0 && o2[t]:sbf = 0 && o1[t]:sbf = 0)}:tau"
	": T")

# Some program does not keep "o1 is never 1".
add_repl_test(examples_programs-complement_of_never
	"realizable -(!(sometimes o1[t]:bv[1] = 1))"
	": T"
	REQUIRES bv)

# Equality is symmetric.
add_multiline_repl_test(examples_programs-order_of_the_two_sides
	": T.*: T"
	STDIN "sat { always o1[t]:bv[1] = 1 }:tau = { always o1[t] = 1 }:tau\\nsat { always o1[t] = 1 }:tau = { always o1[t]:bv[1] = 1 }:tau\\nq\\nq\\n"
	REQUIRES bv)

# o1[0] = 1, so "once o1" holds at every step.
add_repl_test(examples_programs-once_from_step_1_on
	"sat {(always ([t > 0] -> (o2[t-1]:bv[1] = 0 || once o1[t]:bv[1] = 1))) && o2[0]:bv[1] = 1 && o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0}:tau != 0"
	": T"
	REQUIRES bv)

# The since asks o3[0] = 1.
add_repl_test(examples_programs-since_against_an_always
	"valid (G (o3[t]:bv[1] = 0)) -> !((o2[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1))"
	": T"
	REQUIRES bv)

# A & A' is empty.
add_repl_test(examples_programs-set_complement_and_a_third_set
	"realizable { o1[0]:bv[1] = 0 }:tau & { o1[0]:bv[1] = 0 }:tau' & { o2[0]:bv[1] = 0 }:tau' != 0"
	": F"
	REQUIRES bv)

# A & A' is empty.
add_repl_test(examples_programs-set_complement_and_a_third_set_as_an_equation
	"sat ({ o1[0]:bv[1] = 0 }:tau & { o1[0]:bv[1] = 0 }:tau' & { o2[0]:bv[1] = 0 }:tau') != 0"
	": F"
	REQUIRES bv)

# The first set asks o1[0] = 0.
add_repl_test(examples_programs-step_0_beside_a_definition_that_reads_back
	"sat ({ G o1[t]:sbf = 0 }:tau & { q(x) := o2[t-1]:sbf = x. G q(0) }:tau & { o1[0]:sbf = 1 }:tau) != 0"
	": F")

# <:c> is 2, and p asks for that.
add_repl_test(examples_programs-constant_as_an_argument
	"p(x:bv[2]) := x = {2}:bv[2]. sat p(<:c>) && <:c>:bv[2] = {2}:bv[2]"
	"%1: T"
	REQUIRES bv)

# A program that keeps o1 at 0 is in the set, so x has to bring every other one.
add_repl_test(examples_programs-least_set_that_completes_another
	"solve --min (x:tau | {always o1[t]:sbf = 0}:tau = 1)"
	"x := { (always o1\\[t\\]:sbf = 0 }:tau'|(F|sometimes) o1\\[t\\]:sbf != 0 }:tau)")

# f = 1 exists, whatever the program does, so every program is in the set.
add_repl_test(examples_programs-function_quantified_in_a_constant
	"sat { ex f:bf<sbf>[1->1] f(0) = 1 }:tau != 0"
	"%1: T")

# A program meets both statements exactly when it is in both sets. The second one
# reads the step before, and only under its own guard.
add_repl_test(examples_programs-conjunction_in_braces_is_the_meet
	"valid {(always o1[t]:bv[1] = 0) && (always ([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]))}:tau = {always o1[t]:bv[1] = 0}:tau & {always ([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1])}:tau"
	"%1: T"
	REQUIRES bv)

# x.a and x.b are two names, x.ax.b is none.
add_repl_test(examples_programs-members_of_a_tuple_side_by_side
	"type P = {a:tau, b:tau}. n (x:P = x) && (x.a & x.b = 1)"
	"%1: "
	FAIL_REGEX "x\\.ax\\.b|Error|Assertion|Aborted")

# o2, o3 and o4 at 1 meet both statements.
add_repl_test(examples_programs-since_beside_a_guarded_read_back
	"sat ({ always ((o3[t]:bv[1] = 1) S (o4[t]:bv[1] = 1)) }:tau & { always ([t < 1] || o2[t-1]:bv[1] = 1) }:tau) != 0"
	"%1: T"
	REQUIRES bv)
