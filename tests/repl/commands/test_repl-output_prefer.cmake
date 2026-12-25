# output-prefer (TAU_OUTPUT_PREFER): soft preferences on the outputs of
# each step. Without them G (o1[t] < {10}) runs 8, 8, 8 and
# G (o1[t] = 1 || o2[t] = 1) runs (0, 1), (0, 1), (1, 0).
include(add_repl_test)

add_repl_test(output_prefer-value
	"o1:bv[8] := out console. run 3 steps G (o1[t] < {10}:bv[8])."
	"o1\\[0\\] := 3[^0-9].*o1\\[1\\] := 3[^0-9].*o1\\[2\\] := 3[^0-9]"
	NO_TRACE ENV TAU_OUTPUT_PREFER=o1=3)
# a preference no output of the step can keep is dropped
add_repl_test(output_prefer-unkeepable_is_dropped
	"o1:bv[8] := out console. run 2 steps G (o1[t] > {2}:bv[8] && o1[t] < {10}:bv[8])."
	"o1\\[0\\] := [3-9][^0-9].*o1\\[1\\] := [3-9][^0-9]"
	NO_TRACE ENV TAU_OUTPUT_PREFER=o1=0)
# when both cannot hold, the earlier preference is kept
add_repl_test(output_prefer-order_o1_first
	"o1:bv[1] := out console. o2:bv[1] := out console. run 3 steps G (o1[t] = 1 || o2[t] = 1)."
	"o1\\[0\\] := 0.*o2\\[0\\] := 1.*o1\\[1\\] := 0.*o2\\[1\\] := 1.*o1\\[2\\] := 0.*o2\\[2\\] := 1"
	NO_TRACE ENV "TAU_OUTPUT_PREFER=o1=0,o2=0")
add_repl_test(output_prefer-order_o2_first
	"o1:bv[1] := out console. o2:bv[1] := out console. run 3 steps G (o1[t] = 1 || o2[t] = 1)."
	"o1\\[0\\] := 1.*o2\\[0\\] := 0.*o1\\[1\\] := 1.*o2\\[1\\] := 0.*o1\\[2\\] := 1.*o2\\[2\\] := 0"
	NO_TRACE ENV "TAU_OUTPUT_PREFER=o2=0,o1=0")
# prev keeps the value of the step before
add_repl_test(output_prefer-prev
	"o1:bv[1] := out console. o2:bv[1] := out console. run 3 steps G (o1[t] = 1 || o2[t] = 1)."
	"o1\\[0\\] := 0.*o2\\[0\\] := 1.*o1\\[1\\] := 0.*o2\\[1\\] := 1.*o1\\[2\\] := 0.*o2\\[2\\] := 1"
	NO_TRACE ENV "TAU_OUTPUT_PREFER=o1=prev,o2=prev")
# the blanks around names and values are removed
add_repl_test(output_prefer-get_trims
	"get output-prefer"
	"output-prefer: *o1=3,o2=prev" NO_FAIL_REGEX NO_TRACE
	ENV "TAU_OUTPUT_PREFER= o1 = 3 , o2=prev ")
# a comma inside a value's braces or parentheses does not split the entry
add_repl_test(output_prefer-comma_in_value
	"get output-prefer"
	"output-prefer: *o1=[{] f\\(x,y\\) = 0 [}],o2=prev" NO_FAIL_REGEX NO_TRACE
	ENV "TAU_OUTPUT_PREFER=o1={ f(x,y) = 0 } , o2=prev")
add_env_error_test(output_prefer-without_value_is_an_error
	TAU_OUTPUT_PREFER=o1)
add_env_error_test(output_prefer-bad_name_is_an_error
	TAU_OUTPUT_PREFER=1o=0)
# a stream name starts with a letter: '_' starts only internal streams
add_env_error_test(output_prefer-underscore_name_is_an_error
	TAU_OUTPUT_PREFER=_motor=1)
# a value the stream's type does not parse is an error of the run
add_repl_test(output_prefer-unparsable_value
	"o1:bv[8] := out console. run 1 steps G (o1[t] < {10}:bv[8])."
	"failed to parse the output-prefer value" NO_FAIL_REGEX NO_TRACE
	ENV TAU_OUTPUT_PREFER=o1=abc)
# o1 = o2 is brought about at step 0, where o1 comes first: both are 5. After that
# nothing is asked of either, and each takes the point it prefers.
add_repl_test(output_prefer-data_game_move
	"run 3 steps ((o2[t]:qlt = o2[t]:qlt) U (o1[t]:qlt = o2[t]:qlt))."
	"o1\\[0\\] := 5[^0-9].*o2\\[0\\] := 5[^0-9].*o1\\[1\\] := 5[^0-9].*o2\\[1\\] := -7/2[^0-9].*o1\\[2\\] := 5[^0-9].*o2\\[2\\] := -7/2[^0-9]"
	NO_TRACE ENV "TAU_OUTPUT_PREFER=o1=5,o2=-7/2" TAU_LTL_FIXPOINT_ROUTE=off
	REQUIRES qlt ltlsynt)
# a complement value keeps the comma after it as the separator
add_repl_test(output_prefer-complement_value_then_comma
	"get output-prefer"
	"output-prefer: *o1=x',o2=prev" NO_FAIL_REGEX NO_TRACE
	ENV "TAU_OUTPUT_PREFER=o1=x',o2=prev")
# A value is read as in an input file. A bare `1` on a bv stream is the
# number one, as the same text is as an input (all ones is `255`), and a
# value written with the type suffix of an input, `{3}:bv[8]`, is the
# number 3 and not a parse error of the step. The spec keeps o1 in the
# formula and allows every value but 7, so the step keeps the preference.
add_repl_test(output_prefer-bare_one_is_the_number_one
	"o1:bv[8] := out console. run 2 steps G (o1[t] != {7}:bv[8])."
	"o1\\[0\\] := \\{ 1 \\}[^0-9].*o1\\[1\\] := \\{ 1 \\}[^0-9]"
	NO_TRACE ENV TAU_OUTPUT_PREFER=o1=1
	FAIL_REGEX "o1\\[[01]\\] := 255|failed to parse the output-prefer value")
add_repl_test(output_prefer-braced_value_with_type
	"o1:bv[8] := out console. run 2 steps G (o1[t] != {7}:bv[8])."
	"o1\\[0\\] := 3[^0-9].*o1\\[1\\] := 3[^0-9]"
	NO_TRACE ENV "TAU_OUTPUT_PREFER=o1={3}:bv[8]"
	FAIL_REGEX "failed to parse the output-prefer value")
# control: a bare value other than `1` is the number it names, as before
add_repl_test(output_prefer-bare_number_on_a_free_output
	"o1:bv[8] := out console. run 2 steps G (o1[t] != {7}:bv[8])."
	"o1\\[0\\] := 3[^0-9].*o1\\[1\\] := 3[^0-9]"
	NO_TRACE ENV TAU_OUTPUT_PREFER=o1=3
	FAIL_REGEX "failed to parse the output-prefer value")

# A run that plays the moves of its game keeps a preference that some winning
# move has. The fixed step of o3 leaves the game without a Mealy machine.
add_repl_test(output_prefer-game_keeps_the_first_of_two
	"run 3 steps G (o1[t]:bv[1] = 1 || o2[t]:bv[1] = 1) && F (o9[t]:sbf = 1) && o3[1000]:sbf = 0."
	"o1\\[0\\] := 1.*o2\\[0\\] := 0.*o1\\[1\\] := 1.*o2\\[1\\] := 0.*o1\\[2\\] := 1.*o2\\[2\\] := 0"
	NO_TRACE ENV "TAU_OUTPUT_PREFER=o2=0,o1=0")
# o1 cannot have the 9 that o2 took, and is still above 3
add_repl_test(output_prefer-game_drops_what_no_move_has
	"run 2 steps G (o1[t]:bv[4] > {3}:bv[4] && o2[t]:bv[4] != o1[t]:bv[4]) && F (o9[t]:sbf = 1) && o3[1000]:sbf = 0."
	"o1\\[0\\] := ([4-8]|1[0-5])[^0-9].*o2\\[0\\] := 9[^0-9].*o1\\[1\\] := ([4-8]|1[0-5])[^0-9].*o2\\[1\\] := 9[^0-9]"
	NO_TRACE ENV "TAU_OUTPUT_PREFER=o2=9,o1=9")
# the next entry for a stream counts where the first cannot be kept
add_repl_test(output_prefer-game_takes_the_second_entry
	"run 2 steps G (o1[t]:bv[4] > {3}:bv[4]) && F (o9[t]:sbf = 1) && o3[1000]:sbf = 0."
	"o1\\[0\\] := 6[^0-9].*o1\\[1\\] := 6[^0-9]"
	NO_TRACE ENV "TAU_OUTPUT_PREFER=o1=2,o1=6")
# the input, 0 at every step, leaves o1 free
add_multiline_repl_test(output_prefer-game_output_an_input_leaves_free
	"o1\\[0\\] := 1.*o1\\[1\\] := 1.*o1\\[2\\] := 1"
	STDIN "run 3 steps G (i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1) && F (o9[t]:sbf = 1) && o3[1000]:sbf = 0\\n0\\n0\\n0\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=1")
# a preference never puts off a goal for good: o1 is 1 at some step
add_repl_test(output_prefer-game_goal_comes_first
	"run 6 steps G (o2[t]:bv[1] = o1[t]:bv[1]) && F (o1[t]:bv[1] = 1) && o3[1]:sbf = 0."
	"o1\\[[0-5]\\] := 1"
	NO_TRACE ENV "TAU_OUTPUT_PREFER=o1=0")
# outputs that share the parts of one element
add_repl_test(output_prefer-game_outputs_of_one_element
	"run 2 steps G ((o1[t]:sbf | o2[t]:sbf) = 1) && F (o9[t]:sbf = 1) && o3[1000]:sbf = 0."
	"o1\\[0\\] := 0.*o2\\[0\\] := 1.*o1\\[1\\] := 0.*o2\\[1\\] := 1"
	NO_TRACE ENV "TAU_OUTPUT_PREFER=o1=0,o2=0")
# no move reads o1, an element of type tau, before the step that fixes it
add_repl_test(output_prefer-game_output_a_later_step_fixes
	"run 2 steps G (o2[t]:bv[1] = 1) && F (o9[t]:sbf = 1) && o1[1000]:tau = 0."
	"o1\\[0\\] := T.*o2\\[0\\] := 1.*o1\\[1\\] := T.*o2\\[1\\] := 1"
	NO_TRACE ENV "TAU_OUTPUT_PREFER=o1=T")
