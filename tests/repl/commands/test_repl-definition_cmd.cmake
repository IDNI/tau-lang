#
# definition command
#

include(add_repl_test)

# definition command rec_relation
add_repl_test(def_wff_cmd "g(Y) := T" "\\[1\\] g")

# definition command rec_relation
add_repl_test(def_bf_cmd "g(Y):tau := 1" "\\[1\\] g")

# definition command list
#
# no defs
add_repl_test(def_list_cmd "defs" "Definitions: empty")

# with defs
add_repl_test(def_list_cmd-with_defs "g(Y):tau := 1. defs" "\\[1\\] g")

# definition command print
#
# no defs
add_repl_test(def_print_cmd-empty "defs 1" "Definition does not exist \\(name=1\\)"
	NO_FAIL_REGEX)

# printing defs
add_repl_test(def_print_cmd-1 "g(Y):tau := 1. defs 1" "\\[1\\] g")
add_repl_test(def_print_cmd-2 "g(Y):tau := 1. f(Y) := T. defs 2" "\\[2\\] f")

# A definition of a head already defined replaces it and keeps its index.
add_repl_test(def_redefinition-replaces_body "f(x) := x. f(x) := x'. n f(a) = a" ": F")
add_repl_test(def_redefinition-keeps_index "f(x) := x. f(x) := x'" "\\[1\\] f\\(x\\) := x'" FAIL_REGEX "\\[2\\] [a-z]|Error")
add_repl_test(def_redefinition-one_listed "f(x) := x. g(x) := T. f(x) := x'. defs"
	"\\[1\\] f\\(x\\) := x'.*\\[2\\] g" FAIL_REGEX "\\[3\\] [a-z]|Error")
# A predicate redefined as a function, or a function as a predicate, is one
# head: the later definition replaces the earlier one, though one head is
# registered wrapped as a formula and the other as a term.
add_repl_test(def_redefinition-predicate_as_function
	"p(x) := x = 0. p(x) := x. defs"
	"Definitions:[\r\n]+ +\\[1\\] p\\(x\\) := x\\.[\r\n]"
	FAIL_REGEX "\\[2\\] p|Error")
add_repl_test(def_redefinition-function_as_predicate
	"p(x) := x. p(x) := x = 0. defs"
	"Definitions:[\r\n]+ +\\[1\\] p\\(x\\) := x = 0"
	FAIL_REGEX "\\[2\\] p|Error")

# A specification's own definition of a head is nearer to its calls than the
# session's, so it wins there.
add_repl_test(definitions-spec_own_wins-run
	"rd_z(x) := x = 0. run 2 steps rd_z(x) := x = 1. always rd_z(o1[t])."
	"o1\\[0\\] := T.*o1\\[1\\] := T" FAIL_REGEX "o1\\[[01]\\] := F|Error")
add_repl_test(definitions-spec_own_wins-sat
	"rd_z(x) := x = 0. sat rd_z(x) := x = 1. rd_z(1)."
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error")
add_repl_test(definitions-spec_own_wins-realizable
	"rd_z(x) := x = 0. realizable rd_z(x) := x = 1. always (rd_z(o1[t]) && o1[t] != 0)."
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error")
add_repl_test(definitions-spec_own_wins-one_of_two_heads
	"rd_a(x) := x = 0. rd_b(x) := x = 0. sat rd_a(x) := x = 1. rd_a(1) && rd_b(0)."
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error")
add_repl_test(definitions-spec_own_wins-renamed_parameter
	"rd_z(x) := x = 0. sat rd_z(y) := y = 1. rd_z(1)."
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error")
# A definition written inside a command is local to it: the next command is
# read with the session's definitions again, or with none. The first case is
# a control (the session's definition wins on a later line in any case); the
# second fails when a command's definition leaks into the next command.
add_repl_test(definitions-spec_own_is_forgotten-session_wins
	"rd_z(x) := x = 0. sat rd_z(x) := x = 1. rd_z(1). sat rd_z(1)."
	"%1: T[\r\n].*%2: F[\r\n]" FAIL_REGEX "%2: T|Error")
add_repl_test(definitions-spec_own_is_forgotten-unknown_after
	"sat lf(x) := x = 1. lf(1). sat lf(1)."
	"%1: T[\r\n].*no definition applies" FAIL_REGEX "%2: [TF]")
# Within a specification too, a later definition of a head replaces an earlier
# one whose parameters have other names, as a session definition does.
add_repl_test(definitions-spec_later_wins-renamed_parameter
	"sat rd_z(x) := x = 0. rd_z(y) := y = 1. rd_z(1)."
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error")

# not existing defs
add_repl_test(def_print_cmd-0 "g(Y):tau := 1. defs 0" "Definition does not exist.*name=0" NO_FAIL_REGEX)
add_repl_test(def_print_cmd-3 "g(Y):tau := 1. defs 3" "Definition does not exist.*name=3" NO_FAIL_REGEX)

# defining an input stream
add_repl_test(def_input_stream_cmd "data_in:tau := in console" "in console")

# defining an output stream
add_repl_test(def_output_stream_cmd "data_out:tau := out console" "out console")

# A typed head classifies a definition as functional, so a formula body
# cannot define it. Used to hard-crash (null tref from update_functional_rr
# inserted into the transformed map): the only acceptable outcome is a
# clean error, said once and not also as an unparsable constant.
add_repl_test(def_typed_head_formula_body_cmd "p5(u):sbf := u = 0" "cannot define a function"
	FAIL_REGEX "Unable to parse|cannot define a function.*cannot define a function")
# So is an operator applied to a call. Reading the operand as a bare call
# dropped the operator: `p(x):sbf := !q(x)` was stored as `p(x) := q(x)`.
add_repl_test(def_typed_head_negated_call_cmd
	"q(x:sbf) := x = 0. p(x):sbf := !q(x). defs"
	"a formula cannot define a function" FAIL_REGEX "\\[2\\] p\\(" NO_TRACE)
add_repl_test(def_typed_head_eventual_call_cmd
	"q(x:sbf) := x = 0. p(x):sbf := sometimes q(x). defs"
	"a formula cannot define a function" FAIL_REGEX "\\[2\\] p\\(" NO_TRACE)
add_repl_test(def_typed_head_semantic_negation_call_cmd
	"q(x:sbf) := x = 0. p(x):sbf := -q(x). defs"
	"a formula cannot define a function" FAIL_REGEX "\\[2\\] p\\(" NO_TRACE)

# Cases of one recurrence must agree on their argument types. Annotating
# only the base case used to leave an indexed call silently unexpanded and
# send an offset-free call into an enumeration that never terminates.
add_repl_test(definitions-rr_case_type_mismatch_indexed
	"k6[0](x) := (x:sbf = 0). k6[n](x) := k6[n-1](x) && x != 1. type Point = {a: sbf, b: sbf}. n ex p:Point k6[3](p.a)"
	"disagree" NO_FAIL_REGEX)
set_tests_properties("test_repl-definitions-rr_case_type_mismatch_indexed" PROPERTIES TIMEOUT 60)
add_repl_test(definitions-rr_case_type_mismatch_fixpoint
	"k7[0](x) := (x:sbf = 0). k7[n](x) := k7[n-1](x) && x != 1. type Point = {a: sbf, b: sbf}. n ex p:Point k7(p.a)"
	"disagree" NO_FAIL_REGEX)
set_tests_properties("test_repl-definitions-rr_case_type_mismatch_fixpoint" PROPERTIES TIMEOUT 60)

# A call whose argument types can never match its definition's parameter
# types used to be left silently unexpanded (the rules simply never fired);
# it is now rejected at assembly time with an error naming both sides. An
# untyped parameter or argument counts as tau -- that is how rule matching
# treats it -- so only a genuinely unmatchable pairing errors.
add_repl_test(definitions-call_arg_type_mismatch
	"pr2(u) := (u:sbf = 0). n pr2(z:tau)"
	"disagrees with" NO_FAIL_REGEX)
set_tests_properties("test_repl-definitions-call_arg_type_mismatch" PROPERTIES TIMEOUT 60)
# The whole-tuple form of the same defect (demo_4.4 territory): the Point
# flattens into sbf members, but the definition's second parameter is
# untyped (= tau), so the call could never match.
add_repl_test(definitions-whole_tuple_call_arg_type_mismatch
	"origin(u,v) := (u:sbf = 0 && v = 0). type Point = {a: sbf, b: sbf}. n (p:Point = p) && origin(p)"
	"disagrees with" NO_FAIL_REGEX)
set_tests_properties("test_repl-definitions-whole_tuple_call_arg_type_mismatch" PROPERTIES TIMEOUT 60)
# A definition whose call can never match a definition already given is
# refused before it is stored, as a mismatched indexed call is: an
# offset-free (fixed-point) call to an indexed family, and a call to a
# predicate, which the typed parse alone does not check. The refused
# definition is not listed.
add_repl_test(definitions-fixpoint_call_arg_type_mismatch_refused
	"dfm_b[0](x:tau):tau := 0. dfm_a(x:sbf):sbf := dfm_b(x). defs"
	"disagrees with the argument types"
	FAIL_REGEX "[[]2[]] dfm_a")
set_tests_properties("test_repl-definitions-fixpoint_call_arg_type_mismatch_refused" PROPERTIES TIMEOUT 60)
add_repl_test(definitions-predicate_call_arg_type_mismatch_refused
	"dpm_p(x:sbf) := x = 0. dpm_r(x:tau) := dpm_p(x). defs"
	"disagrees with the argument types"
	FAIL_REGEX "[[]2[]] dpm_r")
set_tests_properties("test_repl-definitions-predicate_call_arg_type_mismatch_refused" PROPERTIES TIMEOUT 60)
# The calls that agree are accepted.
add_repl_test(definitions-fixpoint_and_predicate_calls_that_agree
	"dfa_b[0](x:tau):tau := 0. dfa_a(x:tau):tau := dfa_b(x). dfa_p(x:sbf) := x = 0. dfa_r(x:sbf) := dfa_p(x). defs"
	"[[]4[]] dfa_r[(]x[)] := dfa_p[(]x[)]")
# Definitions that call each other with arguments of the other's types can
# never expand. The one given second is refused before it is stored, and the
# error names both definitions and both types.
add_repl_test(definitions-call_arg_type_mismatch_names_both_definitions
	"a[n](x:sbf) := b[n-1](x). b[n](x:tau) := a[n-1](x)."
	"the definition .*b.* := a.* calls a.* with an argument of type tau where the definition .*a.* := b.* takes sbf"
	NO_FAIL_REGEX TIMEOUT 60)
add_repl_test(definitions-call_arg_type_mismatch_plain_pair
	"a(x:sbf) := b(x). b(x:tau) := a(x)."
	"the definition .*b.* := a.* calls a.* with an argument of type tau where the definition .*a.* := b.* takes sbf"
	NO_FAIL_REGEX TIMEOUT 60)

# A typed constant passed as an argument carries its type on the argument
# expression, not on the untyped ref_arg around it.
add_repl_test(definitions-call_constant_arg_type_matches_sbf
	"g(x:sbf) := x:sbf. sat g({a}:sbf) = {a}:sbf."
	": T")
add_repl_test(definitions-call_constant_arg_type_matches_bv
	"g(x:bv[2]) := x:bv[2]. valid g({1}:bv[2]) = {1}:bv[2]."
	": T")
add_repl_test(definitions-call_constant_arg_width_mismatch
	"g(x:bv[2]) := x:bv[2]. sat g({1}:bv[4]) = {1}:bv[2]."
	"Incompatible type information" NO_FAIL_REGEX)

# A bare 0 or 1 passed to a predicate takes the type of its parameter, as an
# untyped constant in an atom takes the atom's type, and as a function's
# argument takes the function's type. It stayed untyped, so every such call
# was refused ("the call disagrees with the argument types of its definition
# and can never match"). Each case says that the call with the bare constant
# is the call with the typed constant, and the atom with the bare constant.
set(_peq "peq(a:sbf, b:sbf) := a = b")
set(_qeq "qeq(a:bv[4], b:bv[4]) := a = b")
set(_le "le(a:qlt, b:qlt) := a <= b")
set(_bare_fail "disagrees|Error|unresolved")
foreach(_c
	"sbf_zero@@${_peq}@@(peq(x:sbf, 0) <-> peq(x:sbf, 0:sbf)) && (peq(x:sbf, 0) <-> (x:sbf = 0))"
	"sbf_one@@${_peq}@@(peq(x:sbf, 1) <-> peq(x:sbf, 1:sbf)) && (peq(x:sbf, 1) <-> (x:sbf = 1))"
	"bv_zero@@${_qeq}@@(qeq(x:bv[4], 0) <-> qeq(x:bv[4], 0:bv[4])) && (qeq(x:bv[4], 0) <-> (x:bv[4] = 0))"
	"qlt_one@@${_le}@@(le(1, y:qlt) <-> le(1:qlt, y:qlt)) && (le(1, y:qlt) <-> (1 <= y:qlt))"
	# each argument takes its own parameter's type, though the two bare
	# zeros of m(0, 0) are one node of the tree
	"mixed_types@@m(a:qlt, b:sbf) := a <= 0 && b = 0@@(m(0, 0) <-> m(0:qlt, 0:sbf)) && (m(1, 1) <-> m(1:qlt, 1:sbf))"
	"under_all@@${_peq}@@all y:sbf (peq(y, 0) <-> (y = 0))"
	# a call that is a definition's whole body
	"body_alone@@${_peq}. pz(a:sbf) := peq(a, 0)@@(pz(x:sbf) <-> (x:sbf = 0)) && pz(0) && !pz(1)"
	"recurrence_step@@p[0](a:sbf) := a = 0. p[n](a:sbf) := p[n-1](a)@@p[2](0) && !p[2](1)")
	string(REPLACE "@@" ";" _p "${_c}")
	list(GET _p 0 _n)
	list(GET _p 1 _d)
	list(GET _p 2 _q)
	add_repl_test(definitions-call_bare_${_n} "${_d}. valid ${_q}"
		"%[0-9]+: T[\r\n]" FAIL_REGEX "${_bare_fail}")
endforeach()
# Controls, the same before and after: an annotated constant of another
# type is refused, and an untyped parameter reads a bare constant as tau.
add_repl_test(definitions-call_bare_annotated_other_type
	"${_peq}. valid peq(x:sbf, 1:bv[4])"
	"disagrees with the argument types|Incompatible type information"
	NO_FAIL_REGEX)
add_repl_test(definitions-call_bare_untyped_parameter
	"pu(a) := a = 0. valid pu(0) && !pu(1)"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "${_bare_fail}")

# A reference with no definition at all reaching solve is not an internal
# error: solve gives the error sat gives for an unresolved symbol.
add_repl_test(definitions-solve_unresolved_reference
	"type Point = {a: sbf, b: sbf}. solve x:Point = x && foo(x.a, x.b) && x.a != 0"
	"unresolved function or predicate symbol: no definition applies to it"
	NO_FAIL_REGEX)
set_tests_properties("test_repl-definitions-solve_unresolved_reference" PROPERTIES TIMEOUT 60)

# A definition body brings its own bound variables, numbered per formula, so
# the body's `ex b1` and a call site's `all b1` used to be the same name and
# the argument was captured on expansion: `all x (t(x))` answered T because it
# had become `all b1 (ex b1 (b1 != 0))`. The argument is only at risk when it
# is the innermost binder, hence the two nesting orders.
add_repl_test(definitions-quant_body_no_capture
	"t(a) := (ex c (a != 0)). valid all x (t(x))" ": F")
add_repl_test(definitions-quant_body_no_capture-inner
	"t(a) := (ex c (a != 0)). valid all y (all x (t(x)))" ": F")
add_repl_test(definitions-quant_body_no_capture-outer
	"t(a) := (ex c (a != 0)). valid all x (all y (t(x)))" ": F")
# The renaming must not break a body that does bind the argument's value.
add_repl_test(definitions-quant_body_witness
	"t(a) := (ex c (a = c)). valid all x (t(x))" ": T")

# A bound variable of the body handed to another definition is a value, not a
# pattern hole. It used to be turned into a capture, which left an unbound
# capture in the expansion -- `q1(0)` normalized to `1 != 0` and answered F.
add_repl_test(definitions-bound_var_as_ref_arg
	"q0(b) := (0 != b). q1(a) := (ex c (q0(c))). valid q1(0)" ": T")
add_repl_test(definitions-bound_var_as_fn_ref_arg
	"f(x) := x'. g(a) := (ex c (f(c) = 0)). valid g(0)" ": T")
# A head parameter passed on to another definition stays a pattern hole.
add_repl_test(definitions-head_var_as_ref_arg
	"q0(b) := (0 != b). q2(a) := q0(a). valid q2(1)" ": T")
add_repl_test(definitions-head_var_as_ref_arg-false
	"q0(b) := (0 != b). q2(a) := q0(a). valid q2(0)" ": F")

# A fex or fall in a body may bind the name of a parameter. Below that binder
# the name is the bound variable, so only the free occurrences of the
# parameter take the argument. All of them used to take it: f(0) below became
# 0' & (fex x 0), which is 0, so the query answered F.
set(_shadow_ok "%[0-9]+: T[\r\n]")
set(_shadow_bad "%[0-9]+: F|${TAU_REPL_DEFAULT_FAIL_REGEX}")
add_repl_test(definitions-fex_binder_shadows_parameter
	"f(x:sbf) := x' & (fex x:sbf x). valid f(0:sbf) = 1"
	"${_shadow_ok}" NO_TRACE FAIL_REGEX "${_shadow_bad}")
add_repl_test(definitions-fall_binder_shadows_parameter
	"f(x:sbf) := x' | (fall x:sbf x). valid f(1:sbf) = 0"
	"${_shadow_ok}" NO_TRACE FAIL_REGEX "${_shadow_bad}")
# The same with the parameter's type left to inference.
add_repl_test(definitions-fex_binder_shadows_untyped_parameter
	"f(x) := x' & (fex x:sbf x). valid f(0:sbf) = 1"
	"${_shadow_ok}" NO_TRACE FAIL_REGEX "${_shadow_bad}")
# The control: a binder of another name hides nothing.
add_repl_test(definitions-fex_binder_other_name
	"f(q:sbf) := q' & (fex x:sbf x). valid f(0:sbf) = 1"
	"${_shadow_ok}" NO_TRACE FAIL_REGEX "${_shadow_bad}")
# A binder hides only the parameter of its own name: y takes its argument
# below fex x.
add_repl_test(definitions-fex_binder_shadows_one_parameter
	"f(x:sbf, y:sbf) := (fex x:sbf x & y) | x. valid f(0:sbf, 1:sbf) = 1"
	"${_shadow_ok}" NO_TRACE FAIL_REGEX "${_shadow_bad}")
# The bound name handed to another definition is the bound variable too.
add_repl_test(definitions-fex_binder_shadows_ref_arg
	"g(y:sbf) := y. f(x:sbf) := x' & (fex x:sbf g(x)). valid f(0:sbf) = 1"
	"${_shadow_ok}" NO_TRACE FAIL_REGEX "${_shadow_bad}")
# A predicate's body, and a recurrence relation, which calculate_fixed_point
# unrolls one rule at a time.
add_repl_test(definitions-fex_binder_shadows_predicate_parameter
	"p(x:sbf) := (fex x:sbf x) = 1 && x = 0. valid p(0:sbf)"
	"${_shadow_ok}" NO_TRACE FAIL_REGEX "${_shadow_bad}")
add_repl_test(definitions-rec_fex_binder_shadows_parameter
	"g[0](x:sbf) := x'. g[n](x:sbf) := g[n-1](x) & (fex x:sbf x). valid g[1](0:sbf) = 1"
	"${_shadow_ok}" NO_TRACE FAIL_REGEX "${_shadow_bad}")

# Expanding a call must not capture a name. A binder in a definition body
# must leave the free names of the actual arguments free, and a binder
# around the call must leave the free names of the body free.
#
# definition_capture_test(<name> <T|F> <session> [TIMEOUT <sec>]): the
# verdict of the last command.
# definition_capture_refused(<name> <session>): the last command is
# refused, with no verdict.
function(definition_capture_test name verdict session)
	if(verdict STREQUAL "T")
		set(_wrong "F")
	else()
		set(_wrong "T")
	endif()
	add_repl_test(definitions-capture-${name} "${session}"
		"%[0-9]+: ${verdict}[\r\n]" NO_TRACE
		FAIL_REGEX "%[0-9]+: ${_wrong}|UNKNOWN|${TAU_REPL_DEFAULT_FAIL_REGEX}"
		${ARGN})
endfunction()
function(definition_capture_refused name session)
	add_repl_test(definitions-capture-${name} "${session}"
		"depends on the[\r\n ]+values of its arguments" NO_TRACE
		FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN")
endfunction()

# In g(z) := fex y (y & z), g(a) is the join of b & a over b, which is a
# (take b = 1), also when the argument is written y. Substituting the
# argument under the binder used to capture it: g(y) became the join of
# b & b, which is 1, so `g(y) = y` answered F and `g(y) = 1` T. The dual
# with fall and | gives the argument again, where a capture gave 0. The
# cases with another bound name (w) or argument (a), and the one below an
# enclosing binder of the query, are controls that kept their answer.
definition_capture_test(argument-fex_y_y_registered T
	"g(z) := fex y (y & z). valid g(y) = y.")
definition_capture_test(argument-fex_y_y_inline T
	"valid g(z) := fex y (y & z). g(y) = y.")
definition_capture_test(argument-fex_y_a_registered T
	"g(z) := fex y (y & z). valid g(a) = a.")
definition_capture_test(argument-fex_y_a_inline T
	"valid g(z) := fex y (y & z). g(a) = a.")
definition_capture_test(argument-fex_w_y_registered T
	"g(z) := fex w (w & z). valid g(y) = y.")
definition_capture_test(argument-fex_w_y_inline T
	"valid g(z) := fex w (w & z). g(y) = y.")
definition_capture_test(argument-fex_w_a_registered T
	"g(z) := fex w (w & z). valid g(a) = a.")
definition_capture_test(argument-fex_w_a_inline T
	"valid g(z) := fex w (w & z). g(a) = a.")
definition_capture_test(argument-fex_constant_sat T
	"g(z) := fex y (y & z). sat g(y) = 0.")
definition_capture_test(argument-fex_constant_valid F
	"g(z) := fex y (y & z). valid g(y) = 1.")
definition_capture_test(argument-fex_unused T
	"g(z) := fex y z. valid g(y) = y.")
definition_capture_test(argument-fex_nested T
	"g(z) := fex y (y & z). h(t) := g(t). valid h(y) = y.")
definition_capture_test(argument-fex_typed T
	"g(z:sbf):sbf := fex y:sbf (y & z). valid g(y:sbf) = y:sbf.")
definition_capture_test(argument-fex_bound T
	"g(z) := fex y (y & z). valid all y g(y) = y.")
definition_capture_test(argument-fall_y_y_registered T
	"g(z) := fall y (y | z). valid g(y) = y.")
definition_capture_test(argument-fall_y_y_inline T
	"valid g(z) := fall y (y | z). g(y) = y.")
definition_capture_test(argument-fall_y_a_registered T
	"g(z) := fall y (y | z). valid g(a) = a.")
definition_capture_test(argument-fall_y_a_inline T
	"valid g(z) := fall y (y | z). g(a) = a.")
definition_capture_test(argument-fall_w_y_registered T
	"g(z) := fall w (w | z). valid g(y) = y.")
definition_capture_test(argument-fall_w_y_inline T
	"valid g(z) := fall w (w | z). g(y) = y.")
definition_capture_test(argument-fall_w_a_registered T
	"g(z) := fall w (w | z). valid g(a) = a.")
definition_capture_test(argument-fall_w_a_inline T
	"valid g(z) := fall w (w | z). g(a) = a.")
definition_capture_test(argument-fall_constant_sat T
	"g(z) := fall y (y | z). sat g(y) = 1.")
definition_capture_test(argument-fall_constant_valid F
	"g(z) := fall y (y | z). valid g(y) = 0.")
definition_capture_test(argument-fall_unused T
	"g(z) := fall y z. valid g(y) = y.")
definition_capture_test(argument-fall_nested T
	"g(z) := fall y (y | z). h(t) := g(t). valid h(y) = y.")
definition_capture_test(argument-fall_typed T
	"g(z:sbf):sbf := fall y:sbf (y | z). valid g(y:sbf) = y:sbf.")
definition_capture_test(argument-fall_bound T
	"g(z) := fall y (y | z). valid all y g(y) = y.")
definition_capture_test(argument-shadow_formal T
	"f(x:sbf) := x' & (fex x:sbf x). valid f(0:sbf) = 1")
definition_capture_test(argument-shadow_formal2 T
	"f(x:sbf) := x' | (fall x:sbf x). valid f(1:sbf) = 0")

# In the other direction a free name of a definition stays free when the
# call stands under a binder of the caller: with f() := x, the join of f()
# over a bound x is the free x, not 1. This includes a free name that a
# call of another definition brings in one round later, in either order of
# the definitions, a predicate, an indexed and an indirect call.
definition_capture_test(path-caller F
	"f():=x:sbf. valid (fex x:sbf f())=1")
definition_capture_test(path-caller_dual F
	"f():=x:sbf. valid (fall x:sbf f())=0")
definition_capture_test(path-caller_control F
	"f():=x:sbf. valid (fex y:sbf f())=1")
definition_capture_test(path-future F
	"g(z:sbf):sbf := fex y:sbf (y & z & k()). k():sbf := y:sbf. valid g(x:sbf) = x:sbf")
definition_capture_test(path-future_safe F
	"g(z:sbf):sbf := fex w:sbf (w & z & k()). k():sbf := y:sbf. valid g(x:sbf) = x:sbf")
definition_capture_test(path-future_first F
	"k():sbf := y:sbf. g(z:sbf):sbf := fex y:sbf (y & z & k()). valid g(x:sbf) = x:sbf")

# An argument bound by the caller and a binder of the body of the same
# name are two variables: fall x of a term free of x is that term.
definition_capture_test(path-opposite T
	"f(z:sbf) := fex x:sbf z. valid (fall x:sbf f(x)) = 0")
definition_capture_test(path-opposite_dual T
	"f(z:sbf) := fall x:sbf z. valid (fex x:sbf f(x)) = 1")

# A fresh binder is needed at each unfolding. r[1](a) is the join of
# a ^ x over x, which is 1 for every a, so r[2](0) is 1. Reusing the bound
# name made the inner XOR vanish.
definition_capture_test(path-recursive T
	"r[0](z:sbf):=z. r[n](z:sbf):=fex x:sbf (z^r[n-1](x)). valid r[2](0:sbf) = 1")
definition_capture_test(path-predicate F
	"p1(z:sbf):=((fex x:sbf (z))=1). valid p1(x:sbf)")

# A binder of the body that shadows its own parameter (a control).
definition_capture_test(path-pred_shadow T
	"p1(x:sbf):=((fex x:sbf (x))=1). valid all x:sbf (p1(x))")
definition_capture_test(path-indexed F
	"p1[n](z:sbf):=(fex x:sbf (z)). valid (p1[1](x:sbf)=1)")
definition_capture_test(path-indirect F
	"h1(z:sbf):=(fex x:sbf (z)). p1(w:sbf):=((fex x:sbf (h1(w)))=1). valid p1(x:sbf)")

# A compound argument, a nested binder of the same name inside the body,
# and a body that also uses y free beside its binder.
definition_capture_test(path-names T
	"g(z:sbf):=fex y:sbf (y & z). valid g(y:sbf & a:sbf) = (y:sbf & a:sbf)")
definition_capture_test(path-nested_scope T
	"g(z:sbf):=fex y:sbf (y & (fall y:sbf (y | z))). valid g(y:sbf) = y:sbf")
definition_capture_test(path-separate T
	"g(z:sbf):=(fex y:sbf (y & z)) ^ y:sbf. valid g(y:sbf) = 0")
definition_capture_test(path-compound T
	"g(z:sbf):=fex y:sbf (y & z). valid g(y:sbf & a:sbf) = (a:sbf & y:sbf)")

# Controls: a guarded rule, a literal head matched by the text of a closed
# argument, and an unrelated sibling binder of another type.
definition_capture_test(path-overlap T
	"g(0:sbf):=0:sbf. g(z:sbf):=fex y:sbf (y & z). valid g(1:sbf) = 1")
definition_capture_test(path-literal T
	"p(fex y:sbf 1:sbf) := T. q() := p(fex y:sbf 1:sbf). valid q() || y:sbf = 0")
definition_capture_test(path-sibling T
	"sat (fex x:sbf x)=1 && (fex y:bv[2] y)=1")

# Controls: a closed argument written in a call keeps its text, so a
# literal head can still match it. A binder of the definition is renamed
# only where it would capture a name of the argument, not because another
# argument, disjunct, call or binder of the formula mentions the same name.
# Each case is run with the definitions in both orders. A call k(1) that
# matches no rule keeps its binder though k(0) expands elsewhere, and an
# argument whose y is bound has no free y.
definition_capture_test(closed-unrelated0 T
	"p(fex y:sbf 1:sbf) := T. q(z:sbf) := p(fex y:sbf z). valid q(1:sbf) || y:sbf = 0")
definition_capture_test(closed-unrelated1 T
	"q(z:sbf) := p(fex y:sbf z). p(fex y:sbf 1:sbf) := T. valid q(1:sbf) || y:sbf = 0")
definition_capture_test(closed-direct0 T
	"p(fex y:sbf 1:sbf) := T. q(z:sbf) := p(fex y:sbf z). valid q(1:sbf)")
definition_capture_test(closed-direct1 T
	"q(z:sbf) := p(fex y:sbf z). p(fex y:sbf 1:sbf) := T. valid q(1:sbf)")
definition_capture_test(closed-extra0 T
	"p(fex y:sbf 1:sbf) := T. q(z:sbf,w:sbf) := p(fex y:sbf z). valid q(1:sbf,y:sbf)")
definition_capture_test(closed-extra1 T
	"q(z:sbf,w:sbf) := p(fex y:sbf z). p(fex y:sbf 1:sbf) := T. valid q(1:sbf,y:sbf)")
definition_capture_test(closed-pair0 T
	"p(fex y:sbf 1:sbf) := T. q(z:sbf) := p(fex y:sbf z). valid q(1:sbf) && q(1:sbf)")
definition_capture_test(closed-pair1 T
	"q(z:sbf) := p(fex y:sbf z). p(fex y:sbf 1:sbf) := T. valid q(1:sbf) && q(1:sbf)")
definition_capture_test(closed-outside0 T
	"p(fex y:sbf 1:sbf) := T. q(z:sbf) := p(fex y:sbf 1:sbf) && z = 0. valid q(y:sbf) || y:sbf != 0")
definition_capture_test(closed-outside1 T
	"q(z:sbf) := p(fex y:sbf 1:sbf) && z = 0. p(fex y:sbf 1:sbf) := T. valid q(y:sbf) || y:sbf != 0")
definition_capture_test(closed-binder0 T
	"p(fex y:sbf 1:sbf) := T. q(z:sbf) := p(fex y:sbf z). valid all y:sbf q(1:sbf)")
definition_capture_test(closed-binder1 T
	"q(z:sbf) := p(fex y:sbf z). p(fex y:sbf 1:sbf) := T. valid all y:sbf q(1:sbf)")
definition_capture_test(closed-different_input T
	"k(0:sbf):sbf := y:sbf. p(fex y:sbf k(1:sbf)) := T. valid p(fex y:sbf k(1:sbf)) && k(0:sbf) = y:sbf")
definition_capture_test(closed-closed_under_binder T
	"p(fex y:sbf (fall y:sbf 1:sbf)) := T. q(z:sbf) := p(fex y:sbf z). valid q(fall y:sbf 1:sbf)")

# The call k(0) stays k(0); only k(1) brings in a free y, so the literal
# head p(fex y k(0)) must still match by text (controls). A name that the
# argument and the body both hold free must stay apart until the body is
# built: with g(z) := z ^ y, the join of g(y) over a bound y is 1, where
# folding y ^ y first gave 0.
definition_capture_test(alias-noop T
	"k(z:sbf):sbf := (k(z) & z') | (y & z). p(fex y:sbf k(0:sbf)) := T. valid p(fex y:sbf k(0:sbf)) && k(1:sbf) = y:sbf")
definition_capture_test(alias-noop_alt T
	"k(z:sbf):sbf := (k(z) & z') | (w & z). p(fex y:sbf k(0:sbf)) := T. valid p(fex y:sbf k(0:sbf)) && k(1:sbf) = w:sbf")
definition_capture_test(alias-noop_alone T
	"k(z:sbf):sbf := (k(z) & z') | (y & z). p(fex y:sbf k(0:sbf)) := T. valid p(fex y:sbf k(0:sbf))")
definition_capture_test(alias-noop_first T
	"p(fex y:sbf k(0:sbf)) := T. k(z:sbf):sbf := (k(z) & z') | (y & z). valid p(fex y:sbf k(0:sbf)) && k(1:sbf) = y:sbf")
definition_capture_test(alias-alias_xor T
	"g(z:sbf):sbf := z ^ y:sbf. valid (fex y:sbf g(y)) = 1")
definition_capture_test(alias-alias_xor_fall T
	"g(z:sbf):sbf := z ^ y:sbf. valid (fall y:sbf g(y)) = 0")
definition_capture_test(alias-alias_free T
	"g(z:sbf):sbf := y:sbf. valid (fex y:sbf g(y)) = y:sbf")
definition_capture_test(alias-alias_mixed T
	"g(z:sbf):sbf := y:sbf | z. valid (fall y:sbf g(y)) = y:sbf")

# A head with a literal binder over a call, at a call whose argument holds
# a variable. Which rule applies depends on the value of that argument,
# and the matching of such heads by text against an argument that a nested
# call could still rewrite is an open question. These calls are refused,
# before and after this change, and must stay refused until that question
# is settled: they must not turn into a verdict here.
definition_capture_refused(literal-self_y_fex
	"k(x:sbf,z:sbf):sbf := (k(x,z) & z') | (y:sbf & z). p(fex y:sbf k(y:sbf,0:sbf)) := T. valid p(fex y:sbf k(y:sbf,0:sbf)) && k(0:sbf,1:sbf) = y:sbf")
definition_capture_refused(literal-self_y_fall
	"k(x:sbf,z:sbf):sbf := (k(x,z) & z') | (y:sbf & z). p(fall y:sbf k(y:sbf,0:sbf)) := T. valid p(fall y:sbf k(y:sbf,0:sbf)) && k(0:sbf,1:sbf) = y:sbf")
definition_capture_refused(literal-self_w_fex
	"k(x:sbf,z:sbf):sbf := (k(x,z) & z') | (w:sbf & z). p(fex y:sbf k(y:sbf,0:sbf)) := T. valid p(fex y:sbf k(y:sbf,0:sbf)) && k(0:sbf,1:sbf) = w:sbf")
definition_capture_refused(literal-self_w_fall
	"k(x:sbf,z:sbf):sbf := (k(x,z) & z') | (w:sbf & z). p(fall y:sbf k(y:sbf,0:sbf)) := T. valid p(fall y:sbf k(y:sbf,0:sbf)) && k(0:sbf,1:sbf) = w:sbf")
definition_capture_refused(literal-pass_y_fex
	"k(x:sbf,z:sbf):sbf := (x & z') | (y:sbf & z). p(fex y:sbf y:sbf) := T. valid p(fex y:sbf k(y:sbf,0:sbf)) && k(0:sbf,1:sbf) = y:sbf")
definition_capture_refused(literal-pass_y_fall
	"k(x:sbf,z:sbf):sbf := (x & z') | (y:sbf & z). p(fall y:sbf y:sbf) := T. valid p(fall y:sbf k(y:sbf,0:sbf)) && k(0:sbf,1:sbf) = y:sbf")
definition_capture_refused(literal-pass_w_fex
	"k(x:sbf,z:sbf):sbf := (x & z') | (w:sbf & z). p(fex y:sbf y:sbf) := T. valid p(fex y:sbf k(y:sbf,0:sbf)) && k(0:sbf,1:sbf) = w:sbf")
definition_capture_refused(literal-pass_w_fall
	"k(x:sbf,z:sbf):sbf := (x & z') | (w:sbf & z). p(fall y:sbf y:sbf) := T. valid p(fall y:sbf k(y:sbf,0:sbf)) && k(0:sbf,1:sbf) = w:sbf")
definition_capture_refused(literal-erase_y_fex
	"k(x:sbf,z:sbf):sbf := (0:sbf & z') | (y:sbf & z). p(fex y:sbf 0:sbf) := T. valid p(fex y:sbf k(y:sbf,0:sbf)) && k(0:sbf,1:sbf) = y:sbf")
definition_capture_refused(literal-erase_y_fall
	"k(x:sbf,z:sbf):sbf := (0:sbf & z') | (y:sbf & z). p(fall y:sbf 0:sbf) := T. valid p(fall y:sbf k(y:sbf,0:sbf)) && k(0:sbf,1:sbf) = y:sbf")
definition_capture_refused(literal-erase_w_fex
	"k(x:sbf,z:sbf):sbf := (0:sbf & z') | (w:sbf & z). p(fex y:sbf 0:sbf) := T. valid p(fex y:sbf k(y:sbf,0:sbf)) && k(0:sbf,1:sbf) = w:sbf")
definition_capture_refused(literal-erase_w_fall
	"k(x:sbf,z:sbf):sbf := (0:sbf & z') | (w:sbf & z). p(fall y:sbf 0:sbf) := T. valid p(fall y:sbf k(y:sbf,0:sbf)) && k(0:sbf,1:sbf) = w:sbf")

# Controls with the same kind of head, where the argument that q passes
# on is closed once k(0, y) is expanded and gives the text of the head.
definition_capture_test(literal-q_unused_y T
	"q(z:sbf) := p(fex y:sbf (k(0:sbf,y) & z)). k(b:sbf,a:sbf):sbf := (b & y:sbf) | b'. p(fex y:sbf 1:sbf) := T. valid q(1:sbf)")
definition_capture_test(literal-q_unused_w T
	"q(z:sbf) := p(fex y:sbf (k(0:sbf,y) & z)). k(b:sbf,a:sbf):sbf := (b & w:sbf) | b'. p(fex y:sbf 1:sbf) := T. valid q(1:sbf)")
definition_capture_test(literal-q_cancel_y T
	"q(z:sbf) := p(fex y:sbf (k(0:sbf,y) & z)). k(b:sbf,a:sbf):sbf := (b & y:sbf) | (a & b) | b'. p(fex y:sbf 1:sbf) := T. valid q(1:sbf)")
definition_capture_test(literal-q_cancel_w T
	"q(z:sbf) := p(fex y:sbf (k(0:sbf,y) & z)). k(b:sbf,a:sbf):sbf := (b & w:sbf) | (a & b) | b'. p(fex y:sbf 1:sbf) := T. valid q(1:sbf)")
definition_capture_test(literal-q_actual_y T
	"q(z:sbf) := p(fex y:sbf (k(0:sbf,y) & z)). k(b:sbf,a:sbf):sbf := (b & y:sbf) | a. p(fex y:sbf y:sbf) := T. valid q(1:sbf)")
definition_capture_test(literal-q_actual_w T
	"q(z:sbf) := p(fex y:sbf (k(0:sbf,y) & z)). k(b:sbf,a:sbf):sbf := (b & w:sbf) | a. p(fex y:sbf y:sbf) := T. valid q(1:sbf)")

# For k(b,a) := (b & (a ^ y)) | b', k(0,y) is 1 whatever y is, so no
# binder needs renaming and the literal head p(fex y 1) still matches.
# Under fex y, k(1,y) is the bound y XOR the free one, whose join is 1
# (take the complement); treating the two as one name and simplifying
# first gave 0.
definition_capture_test(literal-both_y T
	"valid q(z:sbf) := p(fex y:sbf (k(0:sbf,y:sbf) & z)). k(b:sbf,a:sbf):sbf := (b & (a ^ y:sbf)) | b'. p(fex y:sbf 1:sbf) := T. q(1:sbf).")
definition_capture_test(literal-both_call_y T
	"valid q(z:sbf) := p(fex y:sbf (k(0:sbf,y:sbf) & z)). k(b:sbf,a:sbf):sbf := (b & (a ^ y:sbf)) | b'. p(fex y:sbf 1:sbf) := T. (fex y:sbf k(1:sbf,y:sbf)) = 1.")
definition_capture_test(literal-both_w T
	"valid q(z:sbf) := p(fex y:sbf (k(0:sbf,y:sbf) & z)). k(b:sbf,a:sbf):sbf := (b & (a ^ w:sbf)) | b'. p(fex y:sbf 1:sbf) := T. q(1:sbf).")
definition_capture_test(literal-both_call_w T
	"valid q(z:sbf) := p(fex y:sbf (k(0:sbf,y:sbf) & z)). k(b:sbf,a:sbf):sbf := (b & (a ^ w:sbf)) | b'. p(fex y:sbf 1:sbf) := T. (fex y:sbf k(1:sbf,y:sbf)) = 1.")

# A guarded rule whose catch-all binds y.
definition_capture_test(guarded_rule T
	"g[0](z:sbf) := 0:sbf. g[n](z:sbf) := fex y:sbf (y & z). valid g[1](y:sbf) = y:sbf")

# Deep nests, where every level needs its own renaming, which must stay
# cheap. Each level of the first is g(a) = a, so the nest is y again; a
# capture at the innermost call made it 1. In the second the free y of f()
# is under eight binders of y, none of which may bind it.
definition_capture_test(deep_call_nest T
	"g(z:sbf):sbf := fex y:sbf (y & z). valid g(g(g(g(g(g(g(g(y:sbf)))))))) = y:sbf"
	TIMEOUT 60)
definition_capture_test(deep_binder_nest T
	"f() := y:sbf. valid (fex y:sbf (fex y:sbf (fex y:sbf (fex y:sbf (fex y:sbf (fex y:sbf (fex y:sbf (fex y:sbf f())))))))) = y:sbf"
	TIMEOUT 60)

# The same two defects on a recurrence relation, which is unrolled by
# calculate_fixed_point one rule at a time rather than through nso_rr_apply's
# fixpoint loop, so the bodies it splices in keep their shifted ids. f
# alternates: f[n](y) is y = 0 for even n and y = 1 for odd n; its body hands
# its bound variable to the previous step, which used to leave `1 = 0` for
# every query below.
set(_rec_f "f[0](y) := y = 0. f[n](y) := ex x (f[n-1](x) && y = x')")
add_repl_test(definitions-rec_bound_var_step_1_true
	"${_rec_f}. normalize f[1](1)" ": T")
add_repl_test(definitions-rec_bound_var_step_1_false
	"${_rec_f}. normalize f[1](0)" ": F")
add_repl_test(definitions-rec_bound_var_step_2
	"${_rec_f}. normalize f[2](0)" ": T")
add_repl_test(definitions-rec_bound_var_step_3
	"${_rec_f}. normalize f[3](1)" ": T")
# f has no fixed point (it alternates), so f(0) is F.
add_repl_test(definitions-rec_bound_var_fixed_point
	"${_rec_f}. normalize f(0)" ": F")
# A quantified query over the unrolled recurrence (a control: it was right
# before as well).
add_repl_test(definitions-rec_bound_var_quantified_query
	"${_rec_f}. normalize all z (f[2](z) -> z = 0)" ": T")
# g[n](y) is T for every n (take c = y'); a query binder at the innermost
# position used to be captured by the body's `ex c` and answered F.
set(_rec_g "g[0](y) := ex c (c = y). g[n](y) := ex c (g[n-1](c) && c != y)")
add_repl_test(definitions-rec_quant_body_no_capture
	"${_rec_g}. normalize all z (g[2](z))" ": T")
add_repl_test(definitions-rec_quant_body_fixed_point
	"${_rec_g}. normalize g(0)" ": T")

# A fixed point call needs a recurrence of the relation it calls. h has only
# its initial condition, so its call has nothing to enumerate and is refused,
# with g defined beside it as without; g's own call is still answered. The
# recurrence of g used to count for h, and the enumeration of h(1) never
# ended, so a hang here ends at the test's timeout.
set(_rec_init_only "h[0](y) := y = 0")
set(_rec_init_only_refused
	"the recurrence relation has no rules other than initial conditions [(]value=h[(]1[)][)]")
add_repl_test(definitions-fixed_point_initial_condition_only
	"${_rec_init_only}. normalize h(1)"
	"${_rec_init_only_refused}" FAIL_REGEX "%[0-9]+: "
	TIMEOUT 60)
add_repl_test(definitions-fixed_point_needs_its_own_recurrence
	"g[n](y) := g[n-1](y) || y = 0. g[0](y) := F. ${_rec_init_only}. normalize h(1). normalize g(0)"
	"${_rec_init_only_refused}[^%]*%1: T[\r\n]" FAIL_REGEX "%[0-9]+: F|%2: "
	TIMEOUT 60)

# The value of a fixed point call comes from its own relation and the ones it
# reaches. h alternates F, T, F, ... from h[0], so the first value of its loop
# is F. g and c do not reach h: g's initial condition at 5 used to move the
# enumeration of h to start at 5 (giving T), and c's cycle used to refuse the
# call as cyclic.
set(_rec_alt "h[n](y) := !h[n-1](y). h[0](y) := F")
add_repl_test(definitions-fixed_point_alternating_first
	"${_rec_alt}. n h(1) fallback first" ": F")
add_repl_test(definitions-fixed_point_unrelated_initial_condition
	"${_rec_alt}. g[5](y) := F. n h(1) fallback first" ": F")
add_repl_test(definitions-fixed_point_unrelated_cycle
	"${_rec_alt}. c[n](y) := c[n](y) || y = 0. n h(1) fallback first" ": F")

# Past its initial condition no rule of h covers the argument 1 (h[n] is
# defined at 0 only), so h(1) is refused instead of enumerated without end;
# h(0) is T at every index. The initial condition firing at index 0 used to
# hide that no rule fires later. The error is a plain user error that shows
# the rule heads the call fails to match, h[n](0) among them.
set(_rec_at_zero "h[n](0) := T. h[0](y) := y = 0")
add_repl_test(definitions-fixed_point_argument_uncovered
	"${_rec_at_zero}. normalize h(1)"
	"no recurrence rule applies to the call past its fixed-offset rules.*value=h[[]1[]][(]1[)] expected=.*h[[]n[]][(]0[)]"
	FAIL_REGEX "giving up|%[0-9]+: " TIMEOUT 60)
add_repl_test(definitions-fixed_point_argument_covered
	"${_rec_at_zero}. normalize h(0)" ": T")

# A definition without arguments (issue #196): k() takes its type from its
# atom or its definition, as a call with arguments takes it from them. Left
# untyped, it never matched the typed head of k and was answered F.
set(_k0 "k() := {7}:bv[8]")
add_repl_test(definitions-zero_args_sat
	"${_k0}. sat k() = {7}:bv[8]" ": T")
add_repl_test(definitions-zero_args_valid
	"${_k0}. valid k() != {7}:bv[8]" ": F")
add_repl_test(definitions-zero_args_right_side
	"${_k0}. sat {7}:bv[8] = k()" ": T")
add_repl_test(definitions-zero_args_in_term
	"${_k0}. valid k() + {1}:bv[8] = {8}:bv[8]" ": T")
add_repl_test(definitions-zero_args_untyped_body
	"k() := 1. sat k() = 1" ": T")
add_repl_test(definitions-zero_args_qint
	"q() := {[0, 1/2)}:qint. valid q() != {[0, 1/2)}:qint" ": F")
# a call without arguments in the body of another definition
add_repl_test(definitions-zero_args_nested
	"${_k0}. j() := k(). valid j() = {7}:bv[8]" ": T")
add_repl_test(definitions-zero_args_nested_term
	"${_k0}. j() := k() + {1}:bv[8]. valid j() != {8}:bv[8]" ": F")
# A symbol no definition applies to gives no verdict: it is an error.
add_repl_test(definitions-undefined_symbol_is_error
	"sat u() = {7}:bv[8]" "unresolved function or predicate symbol: no definition applies"
	NO_FAIL_REGEX)
# So it is on every route to a decision: each command that decides refuses
# the call with that error before it decides anything. Through the LTL(ABA)
# pipeline they answered instead that the LTL skeleton has no proposition
# for the call, so realizability could not be decided (and `run` that the
# spec is not executable). normalize and qelim keep the call: a definition
# given later may still apply to it.
set(_unresolved "unresolved function or predicate symbol: no definition applies to it \\(value=q\\(")
set(_unresolved_fail "skeleton|UNKNOWN|could not be decided|not executable|%[0-9]+: [TF]")
set(_q_response "G (i1[t]:bv[8] = 1 -> F q(o1[t]:bv[8]))")
add_repl_test(definitions-undefined_predicate-sat_ltl
	"sat (G o1[t]:bv[8] = 1) U q(o1[t]:bv[8])" "${_unresolved}"
	FAIL_REGEX "${_unresolved_fail}")
add_repl_test(definitions-undefined_predicate-unsat_ltl
	"unsat (G o1[t]:bv[8] = 1) U q(o1[t]:bv[8])" "${_unresolved}"
	FAIL_REGEX "${_unresolved_fail}")
# the closed bitvector scope over the call that normalization leaves
add_repl_test(definitions-undefined_predicate-sat_ltl_closed_scope
	"sat (G o1[t]:bv[8] = 1) U (ex x (x:bv[8] * y:bv[8] = {1}:bv[8] && q(x)))"
	"${_unresolved}" FAIL_REGEX "${_unresolved_fail}")
add_repl_test(definitions-undefined_predicate-valid_ltl
	"valid ${_q_response}" "${_unresolved}" FAIL_REGEX "${_unresolved_fail}")
add_repl_test(definitions-undefined_predicate-realizable
	"realizable ${_q_response}" "${_unresolved}"
	FAIL_REGEX "${_unresolved_fail}")
add_repl_test(definitions-undefined_predicate-unrealizable
	"unrealizable ${_q_response}" "${_unresolved}"
	FAIL_REGEX "${_unresolved_fail}")
# the error alone, without the refusal of the skeleton beside it
add_repl_test(definitions-undefined_predicate-realizable_without_input
	"realizable F q(o1[t]:bv[8])" "${_unresolved}"
	FAIL_REGEX "${_unresolved_fail}")
# the call in the body of a definition the formula calls
add_repl_test(definitions-undefined_predicate-in_definition_body
	"p(x:bv[8]) := q(x). realizable G (i1[t]:bv[8] = 1 -> F p(o1[t]:bv[8]))"
	"${_unresolved}" FAIL_REGEX "${_unresolved_fail}")
add_repl_test(definitions-undefined_predicate-run
	"run ${_q_response}" "${_unresolved}" FAIL_REGEX "${_unresolved_fail}")
add_repl_test(definitions-undefined_predicate-ltl
	"ltl ${_q_response}" "${_unresolved}"
	FAIL_REGEX "${_unresolved_fail}|REFUSED")
add_repl_test(definitions-undefined_predicate-unrealizable_core
	"unrealizable_core ${_q_response}" "${_unresolved}"
	FAIL_REGEX "${_unresolved_fail}")
add_repl_test(definitions-undefined_predicate-explain
	"explain ${_q_response}" "${_unresolved}"
	FAIL_REGEX "${_unresolved_fail}")
# Control: a call of a definition is decided on the same route.
add_repl_test(definitions-defined_predicate-realizable
	"p(x:bv[8]) := x = 1. realizable G (i1[t]:bv[8] = 1 -> F p(o1[t]:bv[8]))"
	": T" REQUIRES ltlsynt)
# A predicate call whose argument names a type the pack does not own is a
# type error, reported like the same annotation anywhere else.
add_repl_test(definitions-predicate_call_unknown_type
	"p(x) := x = 0. n p(y:foo)" "y: the type foo is not one of "
	FAIL_REGEX "terminate|bad_variant_access")
add_repl_test(definitions-predicate_call_unknown_type_beside_atom
	"n p(y:foo) && x = 0" "y: the type foo is not one of "
	FAIL_REGEX "terminate|bad_variant_access")
# A parameter annotated with a type the pack does not own names the type,
# not a constant that failed to parse.
add_repl_test(definitions-predicate_param_unknown_type
	"p(x:foo) := q(x)." "x: the type foo is not one of "
	FAIL_REGEX "terminate|bad_variant_access|as a constant of type")

# a renamed parameter is the same head, so the new body replaces the old one
add_repl_test(def_renamed_parameter_replaces
	"f(x) := x = 0. f(y) := y = 1. defs. n f(0). n f(1)"
	"Definitions:\n *\\[1\\] f\\(y\\) := \\(?y = 1\\)?\\.\n.*%1: F.*%2: T"
	FLAGS -c false -B false NO_TRACE)
add_repl_test(def_renamed_function_parameter_replaces
	"g(x):sbf := x'. g(y):sbf := y. n g({a}:sbf)" "%1: \\{ a \\}:sbf"
	FLAGS -c false -B false NO_TRACE)
# a typed head registers twice, and renaming it replaces both registrations
add_repl_test(def_typed_renamed_parameter_replaces
	"f(x:sbf) := x = 0. f(y:sbf) := y = 1. defs" "\\[1\\] f\\(y"
	FAIL_REGEX "\\[2\\] f\\(" FLAGS -c false -B false NO_TRACE)
# a head redefined at other parameter types is the same head: the last
# definition replaces the first in the list, as in the registry, so no later
# command sees two cases that disagree on their argument types
add_repl_test(def_retyped_predicate_replaces
	"p(x:bv[8]) := x = 0. p(x:bv[16]) := x = 0. defs. sat p(y:bv[16])."
	"\\[1\\] p\\(.*: T"
	FAIL_REGEX "\\[2\\] p\\(|disagree on their argument types|Error"
	FLAGS -c false -B false NO_TRACE)
# control: the same typed head again still replaces it, and a head of another
# name is another definition
add_repl_test(def_retyped_predicate_control
	"p(x:bv[8]) := x = 0. q(x:bv[8]) := x = 1. p(y:bv[8]) := y = 1. defs"
	"\\[1\\] p\\(y.*\\[2\\] q\\("
	FAIL_REGEX "\\[3\\] [a-z]|Error" FLAGS -c false -B false NO_TRACE)
# ... a function redefined at another parameter type replaces it too
add_repl_test(def_retyped_function_replaces
	"f(x:bv[8]) := x + x. f(x:bv[16]) := x + 1. defs. sat f(y:bv[16]) = {3}:bv[16]."
	"Definitions:\n *\\[1\\] f\\(x\\):bv\\[16\\] := .*: T"
	FAIL_REGEX "\\[2\\] f\\(|disagree on their argument types|Error"
	FLAGS -c false -B false NO_TRACE)
# ... and so does a predicate redefined after a definition of another name
add_repl_test(def_retyped_predicate_replaces_after_another
	"p(x:bv[8]) := x = 0. q(x:sbf) := x = 1. p(x:bv[16]) := x = 1. defs. sat p(y:bv[16]) && q(z:sbf)."
	"Definitions:\n *\\[1\\] p\\(x\\) := \\(?x = 1\\)?\\.\n *\\[2\\] q\\(.*: T"
	FAIL_REGEX "\\[3\\] [a-z]|disagree on their argument types|Error"
	FLAGS -c false -B false NO_TRACE)
# control: another arity is another head, whatever the types
add_repl_test(def_retyped_other_arity_is_another_head
	"p(x:bv[8]) := x = 0. p(x:bv[16], y:bv[16]) := x = y. defs"
	"\\[1\\] p\\(x\\) := .*\\[2\\] p\\(x, y\\)"
	FAIL_REGEX "disagree on their argument types|Error"
	FLAGS -c false -B false NO_TRACE)
# a repeated parameter is another head
add_repl_test(def_repeated_parameter_is_another_head
	"h(x, x) := T. h(x, y) := F. defs" "\\[2\\] h\\(x, y\\)" NO_TRACE)
# a constant in the head is another head
add_repl_test(def_constant_head_is_another_head
	"k(0) := T. k(x) := F. defs" "\\[2\\] k\\(x\\)" NO_TRACE)
# a stream redeclaration replaces the earlier definition: defs lists the
# stream once, with its last definition
add_repl_test(def_stream_redeclaration-one_listed
	"o4:sbf := out console. o4:sbf := out console. defs"
	"Streams:[^\\[]*\\[1\\] o4:sbf := out console\\.[^\\[]*IO variables"
	FAIL_REGEX "\\[2\\] o4" NO_TRACE)
# ... also when an input stream is redeclared as an output
add_repl_test(def_stream_redeclaration-input_to_output
	"i3:sbf := in console. i3:sbf := out console. defs"
	"Streams:[^\\[]*\\[1\\] i3:sbf := out console\\.[^\\[]*IO variables"
	FAIL_REGEX "\\[2\\] i3" NO_TRACE)
# ... and a run sees only the last definition: a stream declared as an
# input and then as an output is an output
add_repl_test(def_stream_redeclaration-input_to_output-run
	"i3:sbf := in console. i3:sbf := out console. run 2 steps always i3[t]:sbf = 0"
	"i3\\[1\\] := 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|unsat")

# A definition acquires its temporal scope at its call site: its bare
# conjunct is not fixed as G in the body. Under F, `q()` only needs a step with
# o1 = 0 followed by o2 = 1, which G F (o1 = 1) does not exclude.
add_repl_test(definitions-bare_conjunct_scoped_at_call_under_sometimes
	"q() := o1[t]:sbf = 0 && F (o2[t]:sbf = 1). sat (G F (o1[t]:sbf = 1)) && F q()"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F" "Error" REQUIRES ltlsynt)
# Control: the same call still contradicts an invariant o1 = 1.
add_repl_test(definitions-bare_conjunct_call_under_sometimes_unsat
	"q() := o1[t]:sbf = 0 && F (o2[t]:sbf = 1). sat (G (o1[t]:sbf = 1)) && F q()"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T" "Error" REQUIRES ltlsynt)
# The scoping check reads such a body with its bare conjunct beside F scoped,
# as the call scopes it: the definition is kept, not refused as a bare atom.
add_repl_test(definitions-bare_conjunct_beside_sometimes_passes_scope_check
	"q() := o1[t]:sbf = 0 && F (o2[t]:sbf = 1). sat G (q())"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "must be scoped by a temporal quantifier|semantic error|%1: F|Error"
	REQUIRES ltlsynt)
# Control: a bare atom in an alternative of F in a body is scoped by no
# reading, and is still refused.
add_repl_test(definitions-bare_atom_beside_sometimes_alternative_refused
	"q() := o1[t]:sbf = 0 || F (o2[t]:sbf = 1). sat G (q())"
	"must be scoped by a temporal quantifier \\(value=o1\\[t\\]"
	NO_TRACE FAIL_REGEX "%1: [TF]")

# A prefix temporal operator word followed by a parenthesized formula is the
# operator, also when the formula is a single call that could stand as the
# argument of a call of that name: G(rd_z(o1[t])) is G (rd_z(o1[t])).
add_repl_test(temporal_word_call-run
	"rd_z(x) := x = 1. run 2 steps G(rd_z(o1[t]))"
	"o1\\[0\\] := T.*o1\\[1\\] := T" FAIL_REGEX "o1\\[[01]\\] := F|Error"
	TIMEOUT 60)
add_repl_test(temporal_word_call-always_realizable
	"rd_z(x) := x = 1. realizable always(rd_z(o1[t]))"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error" TIMEOUT 60)
add_repl_test(temporal_word_call-in_definition_body
	"rd_z(x) := x = 1. q(x) := G(rd_z(x)). defs"
	"q\\(x\\) := always rd_z\\(x\\)" FAIL_REGEX "G\\(|Error")
add_repl_test(temporal_word_call-history_store
	"rd_z(x) := x = 1. F(rd_z(o1[t]))"
	"%1: sometimes rd_z\\(o1" FAIL_REGEX "F\\(|Error")
# The words are reserved: no definition takes one as its name, so no call
# of such a name could be read as the operator instead.
add_repl_test(temporal_word_definition-refused_predicate
	"G(x) := x = 0"
	"G is reserved for a temporal operator" NO_FAIL_REGEX)
add_repl_test(temporal_word_definition-refused_function
	"always(x):sbf := x'"
	"always is reserved for a temporal operator" NO_FAIL_REGEX)
add_repl_test(temporal_word_definition-refused_in_spec
	"sat F(x) := x = 1. F(1)."
	"F is reserved for a temporal operator" NO_FAIL_REGEX)
# T is not a temporal operator word: a predicate may still be named T.
add_repl_test(temporal_word_definition-T_still_allowed
	"T(x) := x = 1. sat T(1)."
	"%1: T[\r\n]" FAIL_REGEX "reserved|%1: F|Error")
# Only a name that is exactly a temporal operator word is reserved. A name
# that merely starts with one (Ok, Above, alwaysOn) is an ordinary name, and
# its call is never read as the operator over the rest of the name: with
# k(x) := x = 0 defined, O k(1) would be F where Ok(1) is T.
foreach(_case
		"F;its;Fits" "G;ate;Gate" "O;k;Ok" "H;ot;Hot" "A;bove;Above" "E;ven;Even"
		"always;On;alwaysOn" "sometimes;Up;sometimesUp"
		"once;More;onceMore" "historically;On;historicallyOn")
	list(GET _case 0 _word)
	list(GET _case 1 _rest)
	list(GET _case 2 _name)
	add_repl_test(temporal_word_prefixed_name-${_word}
		"${_rest}(x) := x = 0. ${_name}(x) := x = 1. sat ${_name}(1)."
		"%1: T[\r\n]" FAIL_REGEX "reserved|%1: F|Error")
endforeach()
add_repl_test(temporal_word_prefixed_name-in_definition_body
	"k(x) := x = 0. Ok(x) := x = 1. q(x) := Ok(x). defs"
	"q\\(x\\) := [(]?Ok\\(x\\)[)]?" FAIL_REGEX "once|reserved|Error")
add_repl_test(temporal_word_prefixed_name-history_store
	"k(x) := x = 0. Ok(x) := x = 1. Ok(1)"
	"%1: Ok\\(1\\)" FAIL_REGEX "once|reserved|Error")

# A function that is an alias of another, b() := c(), in either order of
# the two definitions: b() = 0 is 0 = 0. It used to be left undecided.
foreach(order "b() := c(). c() := 0." "c() := 0. b() := c().")
	string(MD5 _h "${order}")
	string(SUBSTRING "${_h}" 0 6 _h)
	add_repl_test(definitions-alias_sat_${_h} "${order} sat b() = 0"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|%2|UNKNOWN|no verdict|Error|Assertion|Segmentation|Aborted" TIMEOUT 60)
	add_repl_test(definitions-alias_valid_${_h} "${order} valid b() = 0"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|%2|UNKNOWN|no verdict|Error|Assertion|Segmentation|Aborted" TIMEOUT 60)
	add_repl_test(definitions-alias_realizable_${_h} "${order} realizable b() = 0"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|%2|UNKNOWN|no verdict|Error|Assertion|Segmentation|Aborted" TIMEOUT 60)
	add_repl_test(definitions-alias_solve_${_h} "${order} solve b() = 0"
		"solution: [{][\r\n]+[}]" FAIL_REGEX "no solution|UNKNOWN|Error|Assertion|Segmentation|Aborted" TIMEOUT 60)
	add_repl_test(definitions-alias_normalize_${_h} "${order} n b() = 1"
		"%1: F[\r\n]" FAIL_REGEX "%1: T|%1: 0|%2|Error|Assertion|Segmentation|Aborted" TIMEOUT 60)
	add_repl_test(definitions-alias_run_${_h} "${order} run 1 steps always (b() = 0 && o1[t] = 1)"
		"o1[[]0[]] := T" FAIL_REGEX "UNKNOWN|Error|Assertion|Segmentation|Aborted" TIMEOUT 60)
endforeach()
# A function definition is listed with its return type. Type inference takes
# the annotation off the head and keeps it in the head's nodes, so a listing
# without it (`f() := 1.`) reads back as a function of type tau.
add_repl_test(def_function_return_type_echoed
	"f():bv[2] := 1" "\\[1\\] f\\(\\):bv\\[2\\] := 1\\."
	FAIL_REGEX "f\\(\\) := 1|Error" NO_TRACE REQUIRES bv)
add_repl_test(def_function_return_type_listed
	"f():bv[2] := 1. defs" "Definitions:\n *\\[1\\] f\\(\\):bv\\[2\\] := 1\\."
	FAIL_REGEX "f\\(\\) := 1|Error" NO_TRACE REQUIRES bv)
add_repl_test(def_function_sbf_return_type_listed
	"g(x):sbf := x'. defs" "\\[1\\] g\\(x\\):sbf := x'\\."
	FAIL_REGEX "g\\(x\\) := x'|Error" NO_TRACE)
# a tau function shows its type only where its body is a reference, which
# without the type defines a predicate
add_repl_test(def_function_tau_return_type_listed
	"h(x):tau := x. k(x):tau := h(x). defs"
	"\\[1\\] h\\(x\\) := x\\.\n *\\[2\\] k\\(x\\):tau := h\\(x\\)\\."
	FAIL_REGEX "k\\(x\\) := h\\(x\\)|Error" NO_TRACE)
# control: a predicate and an untyped tau function keep their listing
add_repl_test(def_function_return_type_control_predicate
	"p(x) := x = 0. defs" "\\[1\\] p\\(x\\) := [(]?x = 0[)]?\\."
	FAIL_REGEX "p\\(x\\):|Error" NO_TRACE)

# The fixed point of three rings of relations read by one relation. A ring
# of N relations holds T at step 0 in its first relation and each relation
# copies the one before it a step later, the first one negated: the token
# goes round and comes back negated, so a ring has period 2N, its first
# relation holding T at the steps n with n mod 2N < N. `ro` is T at step 0
# and from then on the conjunction of the first relations of the three
# rings at the step before. For rings of pairwise coprime sizes the state
# of all the relations repeats only after the least common multiple of the
# periods, 2*P*Q*R for sizes P, Q, R: with 5, 6 and 7 that is 420 steps, and
# the first repeat is at step 421, where the state is the one at step 1
# (step 0 differs, `ro` being T there by its rule and F at step 420). The
# values have no fixed point, so the search ends at that repeat: its first
# value `ro` at step 421 is the conjunction at step 420, where every ring
# is at the start of its period, T; its last value at step 420 is that at
# step 419, where every ring is at the end of its period, F.
# The search unfolded the call in full at every step, a chain of rules as
# long as the step for each of the three rings: about 3*420^2/2 rounds of
# the rules, where the other 18 relations take 2 rounds each at every step
# (about 420*18*2): five times and more the rounds the search takes now,
# which reads each step of `ro` from the values already known and unfolds
# in full only the value it returns. The timeout is meant to be met by that
# search and missed by the unfolding of every step (the time was not
# measured here); a set of three rings of 2, 3 and 5 is the control, with
# the same answers.
function(definition_ring_defs out prefix size)
	math(EXPR _last "${size} - 1")
	set(_defs "${prefix}0[0](y) := T. ${prefix}0[n](y) := !${prefix}${_last}[n-1](y).")
	foreach(_k RANGE 1 ${_last})
		math(EXPR _prev "${_k} - 1")
		string(APPEND _defs
			" ${prefix}${_k}[0](y) := F. ${prefix}${_k}[n](y) := ${prefix}${_prev}[n-1](y).")
	endforeach()
	set(${out} "${_defs}" PARENT_SCOPE)
endfunction()
function(definition_rings name size_a size_b size_c)
	definition_ring_defs(_ring_a ra ${size_a})
	definition_ring_defs(_ring_b rb ${size_b})
	definition_ring_defs(_ring_c rc ${size_c})
	set(_defs "${_ring_a} ${_ring_b} ${_ring_c} ro[0](y) := T. ro[n](y) := ra0[n-1](y) & rb0[n-1](y) & rc0[n-1](y).")
	add_repl_test(definitions-fixed_point_rings_${name}_first
		"${_defs} n ro(y) fallback first" "%1: T[\r\n]"
		FAIL_REGEX "%1: F|%2|limit reached|Error|Assertion|Segmentation|Aborted"
		TIMEOUT 100)
	add_repl_test(definitions-fixed_point_rings_${name}_last
		"${_defs} n ro(y) fallback last" "%1: F[\r\n]"
		FAIL_REGEX "%1: T|%2|limit reached|Error|Assertion|Segmentation|Aborted"
		TIMEOUT 100)
endfunction()
definition_rings(long 5 6 7)
definition_rings(short 2 3 5)

# A value read into a tau stream applies the definitions of the session, as
# the run of the specification does: the input `always rd_z(o1[t])` updates
# the run as `always o1[t] = 0` does (the control), and o1 is F from the step
# after it. It was refused as an open formula.
add_multiline_repl_test(definitions-session_definition_in_tau_input
	"o1\\[0\\] := T.*o1\\[1\\] := F"
	STDIN "rd_z(x) := x = 0.\\nrun 2 steps always (u[t] = i1[t] && o1[t] = 1).\\nalways rd_z(o1[t]).\\nF.\\nq\\nq\\n"
	FAIL_REGEX "open Tau formula|must be closed|o1\\[1\\] := T|Error")
add_multiline_repl_test(definitions-session_definition_in_tau_input-control
	"o1\\[0\\] := T.*o1\\[1\\] := F"
	STDIN "rd_z(x) := x = 0.\\nrun 2 steps always (u[t] = i1[t] && o1[t] = 1).\\nalways o1[t] = 0.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "open Tau formula|must be closed|o1\\[1\\] := T|Error")
