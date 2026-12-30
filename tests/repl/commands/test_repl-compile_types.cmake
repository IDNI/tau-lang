# `tau compile` over every type and the constructs of the language: the program
# prints what the interpreter prints over the same input. The EXPECT lines are
# the values the specification itself fixes, worked out from its meaning.
# nlang is left out, since its values come from an oracle over the network.
# KIND says which program is expected: the table of the machine run plays, whose
# constants went through the texts of their algebras, or one that solves.

include(add_compile_test)

# bv, int, float
add_compile_same_test(compile_types-bv_echo
	"always o1[t]:bv[8] = i1[t]:bv[8]."
	INPUT "5~250~7" EXPECT "o1[0] := 5~o1[1] := 250~o1[2] := 7")
add_compile_same_test(compile_types-bv_constant
	"always o1[t]:bv[8] = {42}:bv[8]."
	EXPECT "o1[0] := 42~o1[1] := 42~o1[2] := 42")
# modulo 256
add_compile_same_test(compile_types-bv_arithmetic
	"always o1[t]:bv[8] = i1[t]:bv[8] + {10}:bv[8]."
	INPUT "5~250~7" EXPECT "o1[0] := 15~o1[1] := 4~o1[2] := 17"
	KIND TABLE)
add_compile_same_test(compile_types-bv_choice
	"always (o1[t]:bv[8] > i1[t]:bv[8] || i1[t]:bv[8] = {255}:bv[8])."
	INPUT "5~250~7")
add_compile_same_test(compile_types-bv_lookback
	"always (([t > 0] -> o1[t]:bv[8] = o1[t-1]:bv[8] + i1[t]:bv[8]) && ([t = 0] -> o1[t]:bv[8] = i1[t]:bv[8]))."
	INPUT "5~250~7" EXPECT "o1[0] := 5~o1[1] := 255~o1[2] := 6")
add_compile_same_test(compile_types-bv_positions
	"o1[0]:bv[8] = {7}:bv[8] && o1[1]:bv[8] = {2}:bv[8] && o1[2]:bv[8] = {3}:bv[8]."
	EXPECT "o1[0] := 7~o1[1] := 2~o1[2] := 3")
add_compile_same_test(compile_types-bv_sometimes
	"(always o1[t]:bv[1] = i1[t]:bv[1]) && (sometimes o2[t]:bv[1] = 1)."
	INPUT "0~1~0" EXPECT "o1[0] := 0~o1[1] := 1~o1[2] := 0"
	KIND TABLE)
add_compile_same_test(compile_types-bv_response
	"always ((i1[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 1)) && (i1[t]:bv[1] = 0 -> F (o1[t]:bv[1] = 0)))."
	INPUT "0~1~0"
	KIND TABLE)
add_compile_same_test(compile_types-bv_past
	"always (o1[t]:bv[1] = 1 <-> O (i1[t]:bv[1] = 1))."
	INPUT "0~1~0" EXPECT "o1[0] := 0~o1[1] := 1~o1[2] := 1"
	KIND TABLE)
add_compile_same_test(compile_types-bv_constant_chosen
	"always (o1[t]:bv[8] = <:c>:bv[8] && <:c>:bv[8] > {250}:bv[8]).")
# i1 is asked for at every step, though only the next step reads it, also at step 1, where
# i2[1] * i2[0] = 21 is false whatever i2[1] is
add_compile_same_test(compile_types-bv_input_that_the_next_step_reads
	"always ([t > 0] -> ((o1[t]:bv[1] = 1 <-> i1[t-1]:bv[8] > {9}:bv[8]) && (o2[t]:bv[1] = 1 <-> i2[t]:bv[8] * i2[t-1]:bv[8] = {21}:bv[8]))) && (sometimes o3[t]:bv[1] = 1)."
	INPUT "10~0~0~3~10~7"
	EXPECT "o1[1] := 1~o2[1] := 0~o1[2] := 0~o2[2] := 1")
# x + x is every even number
add_compile_same_test(compile_types-bv_quantifier
	"always ((ex x x:bv[8] + x = i1[t]:bv[8]) <-> o1[t]:bv[1] = 1)."
	INPUT "5~250~7" EXPECT "o1[0] := 0~o1[1] := 1~o1[2] := 0"
	KIND TABLE)
add_compile_same_test(compile_types-int_arithmetic
	"always o1[t]:int[8] = i1[t]:int[8] - {1}:int[8]."
	INPUT "-5~100~7" EXPECT "o1[0] := -6~o1[1] := 99~o1[2] := 6")
add_compile_same_test(compile_types-int_sometimes
	"(always (o1[t]:bv[1] = 1 <-> i1[t]:int[8] < {-1}:int[8])) && (sometimes o2[t]:bv[1] = 1)."
	INPUT "-5~100~7" EXPECT "o1[0] := 1~o1[1] := 0~o1[2] := 0"
	KIND TABLE)
add_compile_same_test(compile_types-float_arithmetic
	"always o1[t]:float[5,11] = i1[t]:float[5,11] + {1.0}:float[5,11]."
	INPUT "1.5~-2.0~0.25" EXPECT "o1[0] := 2.5~o1[1] := -1.0~o1[2] := 1.25")
add_compile_same_test(compile_types-float_sometimes
	"(always (o1[t]:bv[1] = 1 <-> i1[t]:float[5,11] > {0.0}:float[5,11])) && (sometimes o2[t]:bv[1] = 1)."
	INPUT "1.5~-2.0~0.25" EXPECT "o1[0] := 1~o1[1] := 0~o1[2] := 1"
	KIND TABLE)
# a format without a short name; its program is the machine as well
set(_bfloat_spec "(always (o1[t]:bv[1] = 1 <-> i1[t]:float[8,8] > {0.5}:float[8,8])) && (sometimes o2[t]:bv[1] = 1).")
add_compile_same_test(compile_types-float_format_sometimes
	"${_bfloat_spec}"
	INPUT "1.5~-2.0~0.25" EXPECT "o1[0] := 1~o1[1] := 0~o1[2] := 0"
	KIND TABLE)

# qlt
add_compile_same_test(compile_types-qlt_echo
	"always o1[t]:qlt = i1[t]:qlt."
	INPUT "1~1/2~-3" EXPECT "o1[0] := 1~o1[1] := 1/2~o1[2] := -3")
add_compile_same_test(compile_types-qlt_between
	"always (o1[t]:qlt > {1/3}:qlt && o1[t]:qlt < {1/2}:qlt).")
add_compile_same_test(compile_types-qlt_growing
	"always (([t > 0] -> o1[t]:qlt > o1[t-1]:qlt) && o1[t]:qlt > i1[t]:qlt)."
	INPUT "1~1/2~-3")
add_compile_same_test(compile_types-qlt_sometimes
	"(always o1[t]:qlt = i1[t]:qlt) && (sometimes (o1[t]:qlt > {2}:qlt || o2[t]:qlt = {7}:qlt))."
	INPUT "1~1/2~-3" EXPECT "o1[0] := 1~o1[1] := 1/2~o1[2] := -3"
	KIND TABLE)
# o2 equals the input and o1 is below it. A table writes 0 for an output of an order type
# only where every value of it is right, wherever the other outputs stand: 0 is not below
# o2 = -5.
add_compile_same_test(compile_types-qlt_below_a_later_output
	"(always (o1[t]:qlt < o2[t]:qlt && o2[t]:qlt <= i1[t]:qlt && i1[t]:qlt <= o2[t]:qlt)) && (sometimes (o2[t]:qlt > {2}:qlt || o3[t]:qlt = {7}:qlt))."
	INPUT "-5~1~-3" EXPECT "o2[0] := -5~o2[1] := 1~o2[2] := -3")
# The same without a goal.
add_compile_same_test(compile_types-qlt_below_a_later_output_always
	"always (o1[t]:qlt < o2[t]:qlt && o2[t]:qlt <= i3[t]:qlt && i3[t]:qlt <= o2[t]:qlt)."
	INPUT "-5~1~-3" EXPECT "o2[0] := -5~o2[1] := 1~o2[2] := -3")
add_compile_same_test(compile_types-qlt_below_one_of_two_inputs
	"(always (o1[t]:qlt < o2[t]:qlt && (i2[t]:bv[1] = 1 -> o2[t]:qlt = i1[t]:qlt) && (i2[t]:bv[1] = 0 -> o2[t]:qlt = i3[t]:qlt))) && (sometimes (o2[t]:qlt > {2}:qlt || o3[t]:qlt = {7}:qlt))."
	INPUT "0~0~0~0~0~0" EXPECT "o2[0] := 0")
# The rule between the two outputs written last, so that o2 is placed before o1.
add_compile_same_test(compile_types-qlt_below_an_earlier_output
	"(always (o2[t]:qlt <= i1[t]:qlt && i1[t]:qlt <= o2[t]:qlt && o1[t]:qlt < o2[t]:qlt)) && (sometimes (o2[t]:qlt > {2}:qlt || o3[t]:qlt = {7}:qlt))."
	INPUT "-5~1~-3" EXPECT "o2[0] := -5~o2[1] := 1~o2[2] := -3")
# Each output can have any value beside one of the other that is not 0. Both cannot be 0.
add_compile_same_test(compile_types-qlt_not_both_zero
	"(always (o1[t]:qlt != 0 || o2[t]:qlt != 0 || i1[t]:qlt > {3}:qlt)) && (sometimes (o1[t]:qlt > {2}:qlt || o2[t]:qlt > {2}:qlt || o3[t]:qlt = {7}:qlt))."
	INPUT "-5~1~4")
# Copy the first point twice, then the second point. The current
# input alone gives the wrong answer after the first step.
add_compile_same_test(compile_types-qlt_previous_point
	"(always (([t = 0] -> o1[t]:qlt = i1[t]:qlt) && ([t > 0] -> o1[t]:qlt = i1[t-1]:qlt))) && (sometimes o2[t]:bv[1] = 1)."
	INPUT "1/2~-3~2" EXPECT "o1[0] := 1/2~o1[1] := 1/2~o1[2] := -3")
# The first two outputs are named values. The last is the complement
# of a partner with no name in the specification.
add_compile_same_test(compile_types-sbf_complement_partner
	"(always o1[t]:sbf = i1[t]:sbf') && (sometimes o2[t]:bv[1] = 1)."
	INPUT "0~1~X" EXPECT "o1[0] := 1~o1[1] := 0~o1[2] := X'")

# str: a text, one with a quote and a backslash, and bytes that are no text
add_compile_same_test(compile_types-str_echo
	"always o1[t]:str = i1[t]:str."
	INPUT "\"yes\"~\"\"~#x00ff"
	EXPECT "o1[0] := \"yes\"~o1[1] := \"\"~o1[2] := #x00ff")
add_compile_same_test(compile_types-str_constant
	"always (o1[t]:str = {\"a\"\"b\"}:str && o2[t]:str = {#x000a}:str)."
	EXPECT "o1[0] := \"a\"\"b\"~o2[0] := #x000a")

# sbf, qint, hsb, tau
add_compile_same_test(compile_types-sbf_operations
	"always o1[t]:sbf = i1[t]:sbf' | {Z}:sbf."
	INPUT "Z~1~0" EXPECT "o1[0] := 1~o1[1] := Z~o1[2] := 1")
add_compile_same_test(compile_types-sbf_constant
	"always o1[t]:sbf = {X & Y'}:sbf."
	EXPECT "o1[0] := X Y'~o1[1] := X Y'~o1[2] := X Y'")
# The machine can choose among named values once for each move. A set
# strictly below 1 comes before 1 even when it has code 2.
add_compile_same_test(compile_types-sbf_named_choice
	"always (o1[t]:sbf = {X}:sbf || o1[t]:sbf = {Y}:sbf)."
	KIND TABLE)
add_compile_same_test(compile_types-sbf_named_choice_with_one
	"always (o1[t]:sbf = {X}:sbf || o1[t]:sbf = 1)."
	EXPECT "o1[0] := X~o1[1] := X~o1[2] := X" KIND TABLE)
add_compile_same_test(compile_types-sbf_named_goals
	"(sometimes o1[t]:sbf = {X}:sbf) && (sometimes o1[t]:sbf = {Y}:sbf)."
	KIND TABLE)
add_compile_same_test(compile_types-qint_named_choice
	"always (o1[t]:qint = {[0, 1)}:qint || o1[t]:qint = {[1, 2)}:qint)."
	KIND TABLE)
add_compile_same_test(compile_types-sbf_sometimes
	"(always o1[t]:sbf = i1[t]:sbf) && (sometimes o2[t]:sbf = {X}:sbf)."
	INPUT "0~1~X" EXPECT "o1[0] := 0~o1[1] := 1~o1[2] := X"
	KIND TABLE)
add_compile_same_test(compile_types-qint_echo
	"always o1[t]:qint = i1[t]:qint."
	INPUT "[0,1)~[2,3)~[0,5)"
	EXPECT "o1[0] := [0, 1)~o1[1] := [2, 3)~o1[2] := [0, 5)")
add_compile_same_test(compile_types-qint_sometimes
	"(always o1[t]:qint = i1[t]:qint) && (sometimes o2[t]:qint = {[0, 1)}:qint)."
	INPUT "[0,1)~[2,3)~[0,5)"
	EXPECT "o1[0] := [0, 1)~o1[1] := [2, 3)~o1[2] := [0, 5)"
	KIND TABLE)
add_compile_same_test(compile_types-hsb_echo
	"always o1[t]:hsb = i1[t]:hsb."
	INPUT "x[0] < 0~x[1] < 0~top"
	EXPECT "o1[0] := x[0] < 0~o1[1] := x[1] < 0~o1[2] := top")
add_compile_same_test(compile_types-hsb_constant
	"always o1[t]:hsb = {x[0] < 0}:hsb."
	EXPECT "o1[0] := x[0] < 0~o1[1] := x[0] < 0~o1[2] := x[0] < 0")
add_compile_same_test(compile_types-tau_echo
	"always o1[t]:tau = i1[t]:tau."
	INPUT "{always o2[t]:sbf = 0.}~{T.}")
add_compile_same_test(compile_types-tau_constant
	"always o1[t]:tau = {always o2[t]:sbf = 0}:tau.")
# At depth zero the output is fixed to 1. o2 carries the value with its own c.
add_compile_same_test(compile_types-tau_value_keeps_its_constant
	"always (o1[t]:sbf = <:c>:sbf && <:c>:sbf = 1 && o2[t]:tau = { always o3[t]:sbf = <:c>:sbf }:tau)."
	EXPECT "o1[0] := 1~o2[0] := always o3[t]:sbf = <:c>:sbf")
# the rule read at step 0 holds from step 1 on
add_compile_same_test(compile_types-tau_update
	"always (u[t]:tau = i1[t]:tau && o2[t]:sbf = 0)."
	INPUT "{always o3[t]:sbf = 1.}~{T.}~{T.}"
	EXPECT "o2[0] := 0~o3[1] := 1~o3[2] := 1")

# a stream that a value names without a type is the stream of the program
add_compile_same_test(compile_types-tau_untyped_stream_sometimes
	"(always o1[t]:tau = i1[t]:tau) && (sometimes o2[t]:bv[8] = 1)."
	INPUT "{always o2[t] = 0.}~{always o2[t] = 1.}"
	EXPECT "o1[0] := always o2[t]:bv[8] = 0~o1[1] := always o2[t]:bv[8] = 1"
	KIND TABLE)

# so is one that only its declaration names (i7, an output here), one whose
# atom normalization drops (i2), and a member of a tuple no atom reads (o.b)
add_compile_same_test(compile_types-tau_declared_stream_sometimes
	"i7:bv[1] := out console. (always (i1[t]:tau = 0 <-> o2[t]:bv[1] = 1)) && (sometimes o3[t]:bv[1] = 1)."
	INPUT "{always i7[t] = 0.}~F" EXPECT "o2[0] := 0~o2[1] := 1" KIND TABLE)
# (a value refused for its type is asked for again, as every console value is)
add_compile_same_test(compile_types-tau_dropped_stream_sometimes
	"(always (i1[t]:tau = 0 <-> o2[t]:bv[1] = 1) && (always i2[t]:bv[1] = i2[t]:bv[1])) && (sometimes o3[t]:bv[1] = 1)."
	INPUT "{always i2[t]:sbf = 0.}~F" EXPECT "o2[0] := 1" KIND TABLE
	SAYS "a stream has another type than the run gives it")
add_compile_same_test(compile_types-tau_tuple_member_sometimes
	"type P = {a: bv[8], b: sbf}. o:P := out console. (always (i1[t]:tau = 0 <-> o2[t]:bv[1] = 1) && (always o[t].a = 1)) && (sometimes o3[t]:bv[1] = 1)."
	INPUT "{always o[t].b = 0.}~F" EXPECT "o2[0] := 0~o2[1] := 1" KIND TABLE)
# and streams no rule names: an input only by its declaration, which no program
# can keep at 0, and a tuple
add_compile_same_test(compile_types-tau_declared_input_sometimes
	"o7:bv[1] := in console. (always (i1[t]:tau = 0 <-> o2[t]:bv[1] = 1)) && (sometimes o3[t]:bv[1] = 1)."
	INPUT "{always o7[t] = 0.}~T" EXPECT "o2[0] := 1~o2[1] := 0" KIND TABLE)
add_compile_same_test(compile_types-tau_declared_tuple_sometimes
	"type P = {a: bv[8], b: sbf}. q:P := out console. (always (i1[t]:tau = 0 <-> o2[t]:bv[1] = 1)) && (sometimes o3[t]:bv[1] = 1)."
	INPUT "{always q[t].b = 0.}~F" EXPECT "o2[0] := 0~o2[1] := 1" KIND TABLE)

# the input this is the specification, which a table does not have. A program
# that never makes o3 1 does not meet it, so it is not 1.
add_compile_same_test(compile_types-tau_this_sometimes
	"(always ((this[t]:tau = 1 -> o4[t]:bv[1] = 1) && (this[t]:tau != 1 -> o4[t]:bv[1] = 0))) && (sometimes o3[t]:bv[1] = 1)."
	EXPECT "o4[0] := 0~o4[1] := 0~o4[2] := 0" KIND SOLVING)

# what several outputs leave open is chosen for all of them together
add_compile_same_test(compile_types-choices_of_two_outputs_sometimes
	"(always o1[t]:sbf != i1[t]:sbf) && (always o2[t]:bv[64] & {12}:bv[64] = {4}:bv[64]) && (sometimes o3[t]:bv[1] = 1)."
	INPUT "0~1~0" KIND TABLE)
# 5 has the bits 0100 under the mask 1100, as the preferred value has to
add_compile_same_test(compile_types-preferred_output_sometimes
	"(always o1[t]:bv[64] & {12}:bv[64] = {4}:bv[64]) && (sometimes o3[t]:bv[1] = 1)."
	EXPECT "o1[0] := 5~o1[1] := 5~o1[2] := 5" KIND TABLE)
if(TEST "test_repl-compile_types-preferred_output_sometimes")
	set_property(TEST "test_repl-compile_types-preferred_output_sometimes"
		APPEND PROPERTY ENVIRONMENT "TAU_OUTPUT_PREFER=o1=5")
endif()

# functions, definitions, tuples, two types at once
# f(1) = 1 makes f(x) at least x, so f(x) = 0 only for x = 0
add_compile_same_test(compile_types-function_quantifier
	"always ((ex f f(i1[t]:sbf) = 0 && f(1) = 1) <-> o1[t]:sbf = 1)."
	INPUT "X~0~1" EXPECT "o1[1] := 1")
add_compile_same_test(compile_types-function_definition
	"g(x:bv[8]) := x + {1}:bv[8]. always o1[t]:bv[8] = g(i1[t]:bv[8])."
	INPUT "5~250~7" EXPECT "o1[0] := 6~o1[1] := 251~o1[2] := 8")
add_compile_same_test(compile_types-predicate_definition
	"p(x:bv[8]) := x > {100}:bv[8]. always (o1[t]:bv[1] = 1 <-> p(i1[t]:bv[8]))."
	INPUT "5~250~7" EXPECT "o1[0] := 0~o1[1] := 1~o1[2] := 0")
add_compile_same_test(compile_types-tuple
	"type P = {a: bv[8], b: bv[8]}. i:P := in console. o:P := out console. always (o[t].a = i[t].b && o[t].b = i[t].a)."
	INPUT "{ a: \"7\", b: \"2\" }~{ a: \"3\", b: \"4\" }"
	EXPECT "o[0] := { a: \"2\", b: \"7\" }~o[1] := { a: \"4\", b: \"3\" }")
add_compile_same_test(compile_types-two_types
	"(always o1[t]:bv[8] = i1[t]:bv[8] + {1}:bv[8]) && (always o2[t]:qlt > i2[t]:qlt)."
	INPUT "5~1~250~1/2~7~-3" EXPECT "o1[0] := 6~o1[1] := 251~o1[2] := 8")
# Outputs over qlt that share nothing with the others are a game of their own in
# run, and two games have no machine for a table. With a goal over both outputs it
# is one game, but o2 is the first of 0, 1, 2 and so on above i2: 2 above 1, and 1
# above 1/2. No table has a case for each, so the program chooses as it runs.
add_compile_same_test(compile_types-two_types_sometimes
	"(always o1[t]:bv[1] = i1[t]:bv[1]) && (always o2[t]:qlt > i2[t]:qlt) && (sometimes o3[t]:bv[1] = 1)."
	INPUT "0~1~1~1/2~0~-3" EXPECT "o1[0] := 0~o1[1] := 1~o1[2] := 0"
	KIND SOLVING)
add_compile_same_test(compile_types-two_types_of_one_goal_sometimes
	"(always o1[t]:bv[1] = i1[t]:bv[1]) && (always o2[t]:qlt > i2[t]:qlt) && (sometimes (o1[t]:bv[1] = 1 && o2[t]:qlt > {4}:qlt || o3[t]:bv[1] = 1))."
	INPUT "0~1~1~1/2~0~-3" EXPECT "o2[0] := 2~o2[1] := 1~o2[2] := 0"
	KIND SOLVING)

# The constants a table holds: the least of a signed type, the negative zero of
# a float and its nan, one past 64 bits, a fraction past long long, a Boolean
# function.
add_compile_same_test(compile_types-constants_sometimes
	"(always o1[t]:bv[1] = i1[t]:bv[1]) && (sometimes (o2[t]:int[8] = {-128}:int[8] && o3[t]:float[5,11] = {-0.0}:float[5,11] && o4[t]:bv[128] = {340282366920938463463374607431768211454}:bv[128] && o5[t]:qlt = {-1/9223372036854775809}:qlt && o6[t]:sbf = {X & Y' | Z}:sbf && o7[t]:float[5,11] = {nan}:float[5,11]))."
	INPUT "0~1~0" EXPECT "o1[0] := 0~o1[1] := 1~o1[2] := 0"
	KIND TABLE)
add_compile_same_test(compile_types-qint_constants_sometimes
	"(always o1[t]:bv[1] = i1[t]:bv[1]) && (sometimes o2[t]:qint = {[-inf, -1/3) | [0.25, 9223372036854775809)}:qint) && (sometimes o2[t]:qint = {[1, 2)}:qint)."
	INPUT "0~1~0" EXPECT "o1[0] := 0~o1[1] := 1~o1[2] := 0"
	KIND TABLE)
# Constants the run chooses, the first of the text least: a = 0 makes b = 1.
add_compile_same_test(compile_types-chosen_constants_sometimes
	"(always (o2[t]:bv[1] = <:a>:bv[1] && o1[t]:bv[1] = <:b>:bv[1] && o4[t]:bv[1] = i1[t]:bv[1])) && (sometimes o3[t]:bv[1] = 1) && (always (<:b>:bv[1] = 1 || <:a>:bv[1] = 1))."
	INPUT "0~1" EXPECT "o1[0] := 1~o2[0] := 0~o4[1] := 1" KIND TABLE)
# a is chosen before b, by their names, though the text names b first: a = 0 makes b = 1
add_compile_same_test(compile_types-chosen_constants_of_a_definition_sometimes
	"f(x:bv[1]) := x = <:b>:bv[1]. (always (o2[t]:bv[1] = <:a>:bv[1] && f(o1[t]:bv[1]) && o4[t]:bv[1] = i1[t]:bv[1])) && (sometimes o3[t]:bv[1] = 1) && (always (<:a>:bv[1] = 1 || <:b>:bv[1] = 1))."
	INPUT "0~1" EXPECT "o1[0] := 1~o2[0] := 0~o4[1] := 1" KIND TABLE)
# The echo of a tau input keeps its symbol. The run chooses the outer b.
add_compile_same_test(compile_types-constant_named_by_an_input_sometimes
	"(always (o1[t]:tau = i1[t]:tau && o4[t]:bv[1] = <:b>:bv[1])) && (sometimes o3[t]:bv[1] = 1) && (always <:b>:bv[1] = 1)."
	INPUT "{always o3[t]:bv[1] = <:b>:bv[1].}"
	EXPECT "o1[0] := always o3[t]:bv[1] = <:b>:bv[1]~o4[0] := 1" KIND TABLE)
# the values of c lie between X & Y and (X & Y) | X', and the least one is taken
add_compile_same_test(compile_types-chosen_sbf_constant_sometimes
	"(always (o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:sbf = <:c>:sbf)) && (sometimes o3[t]:bv[1] = 1) && (always <:c>:sbf & {X}:sbf = {X & Y}:sbf)."
	INPUT "0~1" EXPECT "o1[0] := 0~o1[1] := 1~o2[0] := X Y" KIND TABLE)
# no part of the specification reads c, so the run has no value for it
add_compile_same_test(compile_types-constant_without_a_value_sometimes
	"(always o1[t]:bv[1] = i1[t]:bv[1]) && (sometimes o3[t]:bv[1] = 1) && (always <:c>:bv[8] = <:c>:bv[8])."
	INPUT "0~1" EXPECT "o1[0] := 0~o1[1] := 1" KIND SOLVING)
# The values of a float that no number names, read and printed by a table.
add_compile_same_test(compile_types-float_special_sometimes
	"(always o1[t]:float[5,11] = i1[t]:float[5,11]) && (sometimes o2[t]:bv[1] = 1)."
	INPUT "nan~-0.0~inf" EXPECT "o1[0] := nan~o1[1] := -0.0~o1[2] := inf"
	KIND TABLE)

# Streams bound to files, in both kinds of program: a sum over 32 bits has no table.
add_compile_same_test(compile_types-files
	"i1:bv[32] := in file(\"data.in\"). o1:bv[32] := out file(\"data.out\"). always (o1[t]:bv[32] = i1[t]:bv[32] + {1}:bv[32] && o2[t]:bv[32] = i1[t]:bv[32])."
	DATA "5~250" EXPECT "o2[0] := 5~o2[1] := 250" KIND SOLVING)
add_compile_same_test(compile_types-files_sometimes
	"i1:bv[1] := in file(\"data.in\"). o1:bv[1] := out file(\"data.out\"). (always (o1[t]:bv[1] = i1[t]:bv[1] && o3[t]:bv[1] = i1[t]:bv[1])) && (sometimes o2[t]:bv[1] = 1)."
	DATA "0~1" EXPECT "o3[0] := 0~o3[1] := 1" KIND TABLE)
# A value that is none of the type: the console asks for it again, and a row of a
# file, which belongs to its step, ends the run.
add_compile_same_test(compile_types-malformed_input
	"always o1[t]:bv[32] = i1[t]:bv[32] + {1}:bv[32]."
	INPUT "5~zz~7" EXPECT "o1[0] := 6~o1[1] := 8" KIND SOLVING
	SAYS "failed to parse the input value")
add_compile_same_test(compile_types-malformed_input_sometimes
	"(always o1[t]:bv[1] = i1[t]:bv[1]) && (sometimes o2[t]:bv[1] = 1)."
	INPUT "1~zz~0" EXPECT "o1[0] := 1~o1[1] := 0" KIND TABLE
	SAYS "failed to parse the input value")
add_compile_same_test(compile_types-malformed_row
	"i1:bv[32] := in file(\"data.in\"). always o1[t]:bv[32] = i1[t]:bv[32] + {1}:bv[32]."
	DATA "5~zz~7" EXPECT "o1[0] := 6" KIND SOLVING
	ERROR "failed to parse the input value")
add_compile_same_test(compile_types-malformed_row_sometimes
	"i1:bv[1] := in file(\"data.in\"). (always o1[t]:bv[1] = i1[t]:bv[1]) && (sometimes o2[t]:bv[1] = 1)."
	DATA "1~zz~0" EXPECT "o1[0] := 1" KIND TABLE
	ERROR "failed to parse the input value")
# A start that fails says what run says of it.
add_compile_same_test(compile_types-no_such_file
	"i1:bv[32] := in file(\"no_such_file.in\"). always o1[t]:bv[32] = i1[t]:bv[32] + {1}:bv[32]."
	KIND SOLVING ERROR "failed to open file")
# What run says about the specification a table says as well, in the same order.
add_compile_same_test(compile_types-warnings_sometimes
	"(always ([t < 0] -> o1[t]:bv[1] = 1)) && (sometimes o2[t]:bv[8] = 1)."
	KIND TABLE SAYS "this time constraint never holds")
add_compile_same_test(compile_types-warnings_of_a_part_at_step_0_sometimes
	"(H (o1[t]:bv[1] = 1)) && (sometimes o2[t]:bv[8] = 1)."
	KIND TABLE SAYS "a part with no future temporal operator")
# Nobody is asked whether to go on before the last fixed step of the
# specification, here step 3; the value at step 1 is the only one.
add_compile_same_test(compile_types-fixed_steps_sometimes
	"(sometimes o1[t]:bv[1] = 1) && o2[3]:bv[1] = i1[1]:bv[1]."
	INPUT "1" EXPECT "o2[3] := 1" KIND TABLE)
# An input that ends within a step.
add_compile_same_test(compile_types-input_ends_within_a_step
	"(always (o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:bv[1] = i2[t]:bv[1])) && (sometimes o3[t]:bv[1] = 1)."
	INPUT "1~0~1" EXPECT "o1[0] := 1~o2[0] := 0" KIND TABLE)
# A file that is missing: a table opens its streams itself.
add_compile_same_test(compile_types-missing_file
	"i1:bv[32] := in file(\"missing.in\"). always o1[t]:bv[32] = i1[t]:bv[32] + {1}:bv[32]."
	KIND SOLVING ERROR "failed to open file (name=missing.in)")
add_compile_same_test(compile_types-missing_file_sometimes
	"i1:bv[1] := in file(\"missing.in\"). (always o1[t]:bv[1] = i1[t]:bv[1]) && (sometimes o2[t]:bv[1] = 1)."
	KIND TABLE ERROR "failed to open file (name=missing.in)")
# i100 constrains nothing that is left open, and its file is opened all the same
add_compile_same_test(compile_types-missing_file_of_an_unread_input_sometimes
	"i100:bv[8] := in file(\"missing.in\"). (always (i100[t]:bv[8] = {5}:bv[8] -> o1[t]:bv[8] = {3}:bv[8] || o1[t]:bv[8] = {4}:bv[8])) && (always o1[t]:bv[8] = {3}:bv[8]) && (always o4[t]:bv[1] = i1[t]:bv[1]) && (sometimes o3[t]:bv[1] = 1)."
	INPUT "1" KIND TABLE ERROR "failed to open file (name=missing.in)")
# without the file its name widens the prompts
add_compile_same_test(compile_types-unread_input_sometimes
	"(always (i100[t]:bv[8] = {5}:bv[8] -> o1[t]:bv[8] = {3}:bv[8] || o1[t]:bv[8] = {4}:bv[8])) && (always o1[t]:bv[8] = {3}:bv[8]) && (always o4[t]:bv[1] = i1[t]:bv[1]) && (sometimes o3[t]:bv[1] = 1)."
	INPUT "1~0" EXPECT "o1[0] := 3~o4[0] := 1~o4[1] := 0" KIND TABLE)
# a tuple that constrains nothing is printed as one all the same
add_compile_same_test(compile_types-unread_tuple_sometimes
	"type P = {a: bv[8], b: bv[8]}. o:P := out console. (always (o[t].a <= {255}:bv[8] && o[t].b <= {255}:bv[8])) && (always o4[t]:bv[1] = i1[t]:bv[1]) && (sometimes o3[t]:bv[1] = 1)."
	INPUT "1~0" EXPECT "o4[0] := 1~o4[1] := 0" KIND TABLE)
# The value of i1 is that of o1, and at a step without it o2 is left open.
add_compile_same_test(compile_types-parts_of_two_outputs_sometimes
	"(always (o1[t]:bv[1] = i1[t]:bv[1] && (i1[t]:bv[1] = 0 || o2[t]:bv[1] = 1))) && (sometimes o3[t]:bv[1] = 1)."
	INPUT "1~0~1" EXPECT "o1[0] := 1~o2[0] := 1~o1[1] := 0~o1[2] := 1~o2[2] := 1"
	KIND TABLE)
# Read on a stack as large as the one of run: a stack of 8 MiB holds about 2600
# of these levels. The number of negations is even.
if(NOT WIN32)
	string(REPEAT "!(" 3000 _open)
	string(REPEAT ")" 3000 _close)
	add_compile_same_test(compile_types-nested_deeply
		"always ${_open}o1[t]:bv[32] = i1[t]:bv[32] + {1}:bv[32]${_close}."
		INPUT "5~7~9" EXPECT "o1[0] := 6~o1[1] := 8~o1[2] := 10" KIND SOLVING)
endif()
