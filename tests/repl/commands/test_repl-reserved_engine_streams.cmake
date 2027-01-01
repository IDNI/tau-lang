# README reserves the names that start with `w_`, `o__ltl_s`, `o__ltl_ms`,
# `o__ltl_ctr`, `o__zero_`, `_e` or `_f`. Among them are the hidden streams
# `w_ps...` of a compiled value of type tau (the universe inputs `w_ps_u<j>`,
# predictions, selectors and memberships). The parse refuses a text that
# declares one or reads one, in a specification or in the body of a constant,
# before the types are inferred. It refuses `o__ltl_alive`, `o__code<n>`,
# `o__class`, `o__bit<n>`, `o__dg_before...` and `i__written<n>` too, which
# README leaves to the user (free_case). A `w_ps` stream read in a specification is refused by `run`
# and the verdicts as before (test_repl-refuses_like_run.cmake).
# The streams that values Tau prints name, the split streams `o__split<n>`
# of a value of type tau and the self-check's `o__chk<n>`, are ordinary
# output streams (one namespace of streams): a user may
# declare and read them anywhere, and a printed value typed back names the
# same stream.
#

include(add_repl_test)

set(_res_words "Stream name uses a reserved internal prefix: Tau names the hidden streams it adds itself so")
set(_res_fail "%[0-9]+: [TF]|ssert|Segmentation|Aborted")

# reserved_case(<name> <command> <stream> [REQUIRES ...]): the command is
# refused for naming <stream>, and gives no verdict
function(reserved_case name cmd stream)
	add_repl_test(reserved_engine_streams-${name} "${cmd}"
		"${_res_words}[^\n]*name=${stream}"
		FAIL_REGEX "${_res_fail}" ${ARGN})
endfunction()

# free_case(<name> <command> <answer> [REQUIRES ...]): README does not reserve
# the name, so the command is answered. Tau still refuses it: a known fault.
function(free_case name cmd answer)
	add_repl_test(reserved_engine_streams-${name} "${cmd}" "${answer}" ${ARGN})
	tau_repl_open(reserved_engine_streams-${name})
endfunction()

# --- declarations ------------------------------------------------------------
reserved_case(declare_universe_input "w_ps_u0:sbf := in console." w_ps_u0 REQUIRES sbf)
reserved_case(declare_selector_output "w_ps0_b:sbf := out console." w_ps0_b REQUIRES sbf)
reserved_case(declare_update_selector_output "w_psup1_0_b:sbf := out console." w_psup1_0_b REQUIRES sbf)
free_case(declare_alive_output "o__ltl_alive:sbf := out console. defs"
	"IO variables:[ \t\r\n]*o__ltl_alive:sbf := out console" REQUIRES sbf)
free_case(declare_code_output "o__code2:sbf := out console. defs"
	"IO variables:[ \t\r\n]*o__code2:sbf := out console" REQUIRES sbf)
free_case(declare_bit_output "o__bit0:bv[1] := out console. defs"
	"IO variables:[ \t\r\n]*o__bit0:bv\\[1\\] := out console" REQUIRES bv)
free_case(declare_look_ahead_output "o__dg_before1:sbf := out console. defs"
	"IO variables:[ \t\r\n]*o__dg_before1:sbf := out console" REQUIRES sbf)
add_repl_test(reserved_engine_streams-declare_written_value_input
	"i__written0:sbf := in console. defs" "IO variables:[ \t\r\n]*i__written0:sbf := in console"
	FAIL_REGEX "reserved|ssert|Segmentation|Aborted" REQUIRES sbf)
# a refused declaration declares nothing
add_multiline_repl_test(reserved_engine_streams-refused_declaration_leaves_no_stream
	"${_res_words}[^\n]*name=w_ps0_c"
	"w_ps0_c:sbf := out console."
	"defs"
	FAIL_REGEX "\\] w_ps0_c:sbf := out|ssert|Segmentation|Aborted" REQUIRES sbf)
# the streams of printed values are ordinary streams: declared as written
add_repl_test(reserved_engine_streams-declare_split_output_accepted
	"o__split1:sbf := out console. defs" "IO variables:[ \t\r\n]*o__split1:sbf := out console"
	FAIL_REGEX "reserved|ssert|Segmentation|Aborted" REQUIRES sbf)
add_repl_test(reserved_engine_streams-declare_self_check_input_accepted
	"o__chk2:sbf := in console. defs" "IO variables:[ \t\r\n]*o__chk2:sbf := in console"
	FAIL_REGEX "reserved|ssert|Segmentation|Aborted" REQUIRES sbf)

# --- reads in a specification ------------------------------------------------
free_case(data_game_stream_in_spec "realizable G o__code0[t]:sbf = i1[t]:sbf" "%1: T[\r\n]" REQUIRES sbf)
free_case(class_stream_in_spec "sat G o__class[t]:sbf = 1" "%1: T[\r\n]" REQUIRES sbf)
free_case(bit_stream_in_spec "sat G o__bit3[t]:bv[1] = 1" "%1: T[\r\n]" REQUIRES bv)
free_case(alive_stream_in_spec "sat G o__ltl_alive[t]:sbf = 1" "%1: T[\r\n]" REQUIRES sbf)
# an output nothing else constrains: realizable, sat
add_repl_test(reserved_engine_streams-split_stream_in_spec_accepted
	"realizable G o__split1[t]:sbf = 0" "%1: T[\r\n]"
	FAIL_REGEX "reserved|%1: F|ssert|Segmentation|Aborted" REQUIRES sbf)
add_repl_test(reserved_engine_streams-self_check_stream_in_spec_accepted
	"sat G o__chk1[t]:sbf = 0" "%1: T[\r\n]"
	FAIL_REGEX "reserved|%1: F|ssert|Segmentation|Aborted" REQUIRES sbf)

# --- reads in the body of a constant of type tau -----------------------------
# a universe input in a literal would be the carrier input a compile of the
# value adds (program_set.h)
reserved_case(universe_input_in_constant "normalize {always o1[t]:sbf = w_ps_u0[t]:sbf}:tau = 0" w_ps_u0 REQUIRES sbf)
reserved_case(prediction_in_constant "sat {always o1[t]:sbf = w_ps0_d_i1[t]:sbf}:tau != 0" w_ps0_d_i1 REQUIRES sbf)
reserved_case(selector_in_nested_constant "normalize {G o2[t]:tau = {G w_ps0_b[t]:sbf = 0}:tau}:tau = 0" w_ps0_b REQUIRES sbf)
free_case(class_stream_in_constant "normalize {always o__class[t]:sbf = 0}:tau = 0" "%1: F[\r\n]" REQUIRES sbf)
free_case(alive_stream_in_constant "sat {always o__ltl_alive[t]:sbf = 1}:tau != 0" "%1: T[\r\n]" REQUIRES sbf)
# the printed split guard, typed back: realizable (some program writes 0 on
# o__split1), so not 0
add_repl_test(reserved_engine_streams-split_stream_in_constant_accepted
	"normalize {always o__split1[t]:tau = 0}:tau = 0" "%1: F[\r\n]"
	FAIL_REGEX "reserved|%1: T|ssert|Segmentation|Aborted")
add_repl_test(reserved_engine_streams-split_stream_in_nested_constant_accepted
	"normalize {G o2[t]:tau = {G o__split2[t]:sbf = 0}:tau}:tau = 0" "%1: F[\r\n]"
	FAIL_REGEX "reserved|%1: T|ssert|Segmentation|Aborted" REQUIRES sbf)
add_repl_test(reserved_engine_streams-self_check_stream_in_constant_accepted
	"sat {always o__chk1[t]:sbf = 0}:tau != 0" "%1: T[\r\n]"
	FAIL_REGEX "reserved|%1: F|ssert|Segmentation|Aborted" REQUIRES sbf)
# one namespace: two constants that name o__split1 speak of one stream, so
# writing 0 there at every step and never writing 0 there are disjoint, and
# the split guard meets a value that constrains the same stream
add_repl_test(reserved_engine_streams-split_stream_is_one_stream
	"sat {always o__split1[t]:tau = 0}:tau & {always o__split1[t]:tau != 0}:tau = 0 && {always o__split1[t]:tau = 0}:tau & {always (o__split1[t]:tau = 0 && o1[t]:tau = 0)}:tau != 0"
	"%1: T[\r\n]"
	FAIL_REGEX "reserved|%1: F|UNKNOWN|ssert|Segmentation|Aborted" REQUIRES ltlsynt)

# --- names that only look alike are the user's ------------------------------
add_repl_test(reserved_engine_streams-split_word_without_index_is_free
	"normalize {always o__splitx[t]:sbf = 0}:tau = 0" "%1: F[\r\n]"
	FAIL_REGEX "reserved|%1: T" REQUIRES sbf)
add_repl_test(reserved_engine_streams-split_prefix_alone_is_free
	"o__split:sbf := out console. defs" "IO variables:[ \t\r\n]*o__split:sbf := out console"
	FAIL_REGEX "reserved|ssert|Segmentation|Aborted" REQUIRES sbf)
add_repl_test(reserved_engine_streams-check_word_is_free
	"normalize {always o__check1[t]:sbf = 0}:tau = 0" "%1: F[\r\n]"
	FAIL_REGEX "reserved|%1: T" REQUIRES sbf)

# --- Tau's own uses still work -----------------------------------------------
# the solver's split of 1 is the guard over o__split1, built by Tau
add_repl_test(reserved_engine_streams-solver_split_prints_its_stream
	"solve x:tau != 0 && x != 1" "x := [^\n]*o__split1\\[t\\]:tau"
	FAIL_REGEX "reserved|rror")
# a split below a value: the guard is Tau's, the value the user's
add_repl_test(reserved_engine_streams-split_below_a_value
	"solve x:tau != 0 && x < {G o1[t]:sbf = 0}:tau" "x := [^\n]*o__split1\\[t\\]:tau"
	FAIL_REGEX "reserved|rror" REQUIRES sbf)
# the self-check parses its own values over o__chk1 and o__chk2 (smoke: a
# pool that failed to build would fall back to 0 and 1 silently)
add_repl_test(reserved_engine_streams-self_check_plays_its_own_values
	"realizable G o1[t]:tau = i1[t]:tau" "%1: T[\r\n]"
	FLAGS --ltl-self-check-steps 16
	FAIL_REGEX "reserved|%1: F|ssert|Segmentation|Aborted" REQUIRES ltlsynt)
