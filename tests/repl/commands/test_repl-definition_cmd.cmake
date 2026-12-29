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
	"Definitions:[\r\n]+ +\\[1\\] p\\(x\\) := [(]?x = 0[)]?\\.[\r\n]"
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
# a definition holds no operator of specifications: this is the opposite of the
# value of q, which no type sbf has
add_repl_test(def_typed_head_opposite_of_a_call_cmd
	"q(x:sbf) := x = 0. p(x):sbf := -q(x). defs"
	"no arithmetic operations" FAIL_REGEX "\\[2\\] p\\(" NO_TRACE)

# The rules of a recurrence are one definition: the type written in the base
# case holds for x in the step rule, which has none of its own, and the member
# of a tuple is an argument of that type. Two rules that write different types
# are refused (recurrence_case_conflict_precedes_the_call_in_its_body).
add_repl_test(definitions-rr_case_type_from_the_base_case_indexed
	"k6[0](x) := (x:sbf = 0). k6[n](x) := k6[n-1](x) && x != 1. type Point = {a: sbf, b: sbf}. n ex p:Point k6[3](p.a)"
	"%1: T[\r\n]" FAIL_REGEX "disagree|Error")
set_tests_properties("test_repl-definitions-rr_case_type_from_the_base_case_indexed" PROPERTIES TIMEOUT 60)
add_repl_test(definitions-rr_case_type_from_the_base_case_fixpoint
	"k7[0](x) := (x:sbf = 0). k7[n](x) := k7[n-1](x) && x != 1. type Point = {a: sbf, b: sbf}. n ex p:Point k7(p.a)"
	"%1: T[\r\n]" FAIL_REGEX "disagree|Error")
set_tests_properties("test_repl-definitions-rr_case_type_from_the_base_case_fixpoint" PROPERTIES TIMEOUT 60)

# A call whose argument types can never match its definition's parameter
# types used to be left silently unexpanded (the rules simply never fired);
# it is now rejected at assembly time with an error naming both sides. An
# parameter whose definition gives it no type takes that of its calls, so only
# one that is typed can disagree.
add_repl_test(definitions-call_arg_type_mismatch
	"pr2(u) := (u:sbf = 0). n pr2(z:tau)"
	"disagrees with" NO_FAIL_REGEX)
set_tests_properties("test_repl-definitions-call_arg_type_mismatch" PROPERTIES TIMEOUT 60)
# The whole-tuple form of the same defect (demo_4.4 territory): the Point
# flattens into sbf members, but the definition's second parameter is of type
# tau, so the call could never match.
add_repl_test(definitions-whole_tuple_call_arg_type_mismatch
	"origin(u,v:tau) := (u:sbf = 0 && v = 0). type Point = {a: sbf, b: sbf}. n (p:Point = p) && origin(p)"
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
# The calls that agree are accepted. A parameter that is not tau prints its
# type in the head: `dfa_r(x)` would read back over tau.
add_repl_test(definitions-fixpoint_and_predicate_calls_that_agree
	"dfa_b[0](x:tau):tau := 0. dfa_a(x:tau):tau := dfa_b(x). dfa_p(x:sbf) := x = 0. dfa_r(x:sbf) := dfa_p(x). defs"
	"[[]4[]] dfa_r[(]x:sbf[)] := dfa_p[(]x[)]")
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
	"sbf_zero@@${_peq}@@all x ((peq(x:sbf, 0) <-> peq(x:sbf, 0:sbf)) && (peq(x:sbf, 0) <-> (x:sbf = 0)))"
	"sbf_one@@${_peq}@@all x ((peq(x:sbf, 1) <-> peq(x:sbf, 1:sbf)) && (peq(x:sbf, 1) <-> (x:sbf = 1)))"
	"bv_zero@@${_qeq}@@all x ((qeq(x:bv[4], 0) <-> qeq(x:bv[4], 0:bv[4])) && (qeq(x:bv[4], 0) <-> (x:bv[4] = 0)))"
	"qlt_one@@${_le}@@all y ((le(1, y:qlt) <-> le(1:qlt, y:qlt)) && (le(1, y:qlt) <-> (1 <= y:qlt)))"
	# each argument takes its own parameter's type, though the two bare
	# zeros of m(0, 0) are one node of the tree
	"mixed_types@@m(a:qlt, b:sbf) := a <= 0 && b = 0@@(m(0, 0) <-> m(0:qlt, 0:sbf)) && (m(1, 1) <-> m(1:qlt, 1:sbf))"
	"under_all@@${_peq}@@all y:sbf (peq(y, 0) <-> (y = 0))"
	# a call that is a definition's whole body
	"body_alone@@${_peq}. pz(a:sbf) := peq(a, 0)@@(all x (pz(x:sbf) <-> (x:sbf = 0))) && pz(0) && !pz(1)"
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
	"${_peq}. valid all x peq(x:sbf, 1:bv[4])"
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
# definition_capture_test(<name> <T|F|formula> <session> [TIMEOUT <sec>]):
# the answer of the last command. The cases about a free name ask `n`, which
# takes one, for T or for the formula that is left.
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
# b & b, which is 1, so `g(y) = y` was y = 1 and `g(y) = 1` was T. The dual
# with fall and | gives the argument again, where a capture gave 0. The
# cases with another bound name (w) or argument (a), and the one below an
# enclosing binder of the query, are controls that kept their answer.
definition_capture_test(argument-fex_y_y_registered T
	"g(z) := fex y (y & z). n g(y) = y.")
definition_capture_test(argument-fex_y_y_inline T
	"n g(z) := fex y (y & z). g(y) = y.")
definition_capture_test(argument-fex_y_a_registered T
	"g(z) := fex y (y & z). n g(a) = a.")
definition_capture_test(argument-fex_y_a_inline T
	"n g(z) := fex y (y & z). g(a) = a.")
definition_capture_test(argument-fex_w_y_registered T
	"g(z) := fex w (w & z). n g(y) = y.")
definition_capture_test(argument-fex_w_y_inline T
	"n g(z) := fex w (w & z). g(y) = y.")
definition_capture_test(argument-fex_w_a_registered T
	"g(z) := fex w (w & z). n g(a) = a.")
definition_capture_test(argument-fex_w_a_inline T
	"n g(z) := fex w (w & z). g(a) = a.")
definition_capture_test(argument-fex_constant_sat T
	"g(z) := fex y (y & z). sat ex y g(y) = 0.")
definition_capture_test(argument-fex_constant_valid "y = 1"
	"g(z) := fex y (y & z). n g(y) = 1.")
definition_capture_test(argument-fex_unused T
	"g(z) := fex y z. n g(y) = y.")
definition_capture_test(argument-fex_nested T
	"g(z) := fex y (y & z). h(t) := g(t). n h(y) = y.")
definition_capture_test(argument-fex_typed T
	"g(z:sbf):sbf := fex y:sbf (y & z). n g(y:sbf) = y:sbf.")
definition_capture_test(argument-fex_bound T
	"g(z) := fex y (y & z). valid all y g(y) = y.")
definition_capture_test(argument-fall_y_y_registered T
	"g(z) := fall y (y | z). n g(y) = y.")
definition_capture_test(argument-fall_y_y_inline T
	"n g(z) := fall y (y | z). g(y) = y.")
definition_capture_test(argument-fall_y_a_registered T
	"g(z) := fall y (y | z). n g(a) = a.")
definition_capture_test(argument-fall_y_a_inline T
	"n g(z) := fall y (y | z). g(a) = a.")
definition_capture_test(argument-fall_w_y_registered T
	"g(z) := fall w (w | z). n g(y) = y.")
definition_capture_test(argument-fall_w_y_inline T
	"n g(z) := fall w (w | z). g(y) = y.")
definition_capture_test(argument-fall_w_a_registered T
	"g(z) := fall w (w | z). n g(a) = a.")
definition_capture_test(argument-fall_w_a_inline T
	"n g(z) := fall w (w | z). g(a) = a.")
definition_capture_test(argument-fall_constant_sat T
	"g(z) := fall y (y | z). sat ex y g(y) = 1.")
definition_capture_test(argument-fall_constant_valid "y = 0"
	"g(z) := fall y (y | z). n g(y) = 0.")
definition_capture_test(argument-fall_unused T
	"g(z) := fall y z. n g(y) = y.")
definition_capture_test(argument-fall_nested T
	"g(z) := fall y (y | z). h(t) := g(t). n h(y) = y.")
definition_capture_test(argument-fall_typed T
	"g(z:sbf):sbf := fall y:sbf (y | z). n g(y:sbf) = y:sbf.")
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
definition_capture_test(path-caller "x:sbf = 1"
	"f():=x:sbf. n (fex x:sbf f())=1")
definition_capture_test(path-caller_dual "x:sbf = 0"
	"f():=x:sbf. n (fall x:sbf f())=0")
definition_capture_test(path-caller_control "x:sbf = 1"
	"f():=x:sbf. n (fex y:sbf f())=1")
definition_capture_test(path-future "y:sbf x = x"
	"g(z:sbf):sbf := fex y:sbf (y & z & k()). k():sbf := y:sbf. n g(x:sbf) = x:sbf")
definition_capture_test(path-future_safe "y:sbf x = x"
	"g(z:sbf):sbf := fex w:sbf (w & z & k()). k():sbf := y:sbf. n g(x:sbf) = x:sbf")
definition_capture_test(path-future_first "y:sbf x = x"
	"k():sbf := y:sbf. g(z:sbf):sbf := fex y:sbf (y & z & k()). n g(x:sbf) = x:sbf")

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
definition_capture_test(path-predicate "x:sbf = 1"
	"p1(z:sbf):=((fex x:sbf (z))=1). n p1(x:sbf)")

# A binder of the body that shadows its own parameter (a control).
definition_capture_test(path-pred_shadow T
	"p1(x:sbf):=((fex x:sbf (x))=1). valid all x:sbf (p1(x))")
definition_capture_test(path-indexed "x:sbf = 1"
	"p1[n](z:sbf):=(fex x:sbf (z)). n (p1[1](x:sbf)=1)")
definition_capture_test(path-indirect "x:sbf = 1"
	"h1(z:sbf):=(fex x:sbf (z)). p1(w:sbf):=((fex x:sbf (h1(w)))=1). n p1(x:sbf)")

# A compound argument, a nested binder of the same name inside the body,
# and a body that also uses y free beside its binder.
definition_capture_test(path-names T
	"g(z:sbf):=fex y:sbf (y & z). n g(y:sbf & a:sbf) = (y:sbf & a:sbf)")
definition_capture_test(path-nested_scope T
	"g(z:sbf):=fex y:sbf (y & (fall y:sbf (y | z))). n g(y:sbf) = y:sbf")
definition_capture_test(path-separate T
	"g(z:sbf):=(fex y:sbf (y & z)) ^ y:sbf. n g(y:sbf) = 0")
definition_capture_test(path-compound T
	"g(z:sbf):=fex y:sbf (y & z). n g(y:sbf & a:sbf) = (a:sbf & y:sbf)")

# Control: an unrelated sibling binder of another type.
definition_capture_test(path-sibling T
	"sat (fex x:sbf x)=1 && (fex y:bv[2] y)=1")

# A name that the argument and the body both hold free must stay apart
# until the body is built: with g(z) := z ^ y, the join of g(y) over a
# bound y is 1, where folding y ^ y first gave 0.
definition_capture_test(alias-alias_xor T
	"g(z:sbf):sbf := z ^ y:sbf. n (fex y:sbf g(y)) = 1")
definition_capture_test(alias-alias_xor_fall T
	"g(z:sbf):sbf := z ^ y:sbf. n (fall y:sbf g(y)) = 0")
definition_capture_test(alias-alias_free T
	"g(z:sbf):sbf := y:sbf. n (fex y:sbf g(y)) = y:sbf")
definition_capture_test(alias-alias_mixed T
	"g(z:sbf):sbf := y:sbf | z. n (fall y:sbf g(y)) = y:sbf")

# A head holding a binder over a literal (p(fex y 1) := T) is no head of
# variables, and refused where it is defined.
add_repl_test(definitions-capture-literal_head_refused
	"p(fex y:sbf 1:sbf) := T. q(z:sbf) := p(fex y:sbf z). valid q(1:sbf)"
	"only[\r\n ]+variables[\r\n ]+as[\r\n ]+its[\r\n ]+arguments" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN|depends on the")

# A guarded rule whose catch-all binds y.
definition_capture_test(guarded_rule T
	"g[0](z:sbf) := 0:sbf. g[n](z:sbf) := fex y:sbf (y & z). n g[1](y:sbf) = y:sbf")

# Deep nests, where every level needs its own renaming, which must stay
# cheap. Each level of the first is g(a) = a, so the nest is y again; a
# capture at the innermost call made it 1. In the second the free y of f()
# is under eight binders of y, none of which may bind it.
definition_capture_test(deep_call_nest T
	"g(z:sbf):sbf := fex y:sbf (y & z). n g(g(g(g(g(g(g(g(y:sbf)))))))) = y:sbf"
	TIMEOUT 60)
definition_capture_test(deep_binder_nest T
	"f() := y:sbf. n (fex y:sbf (fex y:sbf (fex y:sbf (fex y:sbf (fex y:sbf (fex y:sbf (fex y:sbf (fex y:sbf f())))))))) = y:sbf"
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

# A fixed point call whose rule changes its argument, with a call of another
# relation in that argument. The enumeration follows only the relations the
# called one reaches, so the value of f(x) is put in before it; so is that of a
# call at an index, and of one that is a fixed point call again. q(v) is
# v = 0 || v = 1, and r(v) is 1.
set(_fp_grow "q[0](v:sbf) := v = 0. q[n](v:sbf) := q[n-1](v') || q[n-1](v)")
set(_fp_value "s[0](v:bv[2]) := v != { 1 }. s[n](v:bv[2]) := s[n-1](v * { 3 }). h[0](v:bv[2]) := v + v. h[n](v:bv[2]) := h[n-1](v)")
add_repl_test(definitions-fixed_point_call_of_a_function_in_its_argument
	"${_fp_grow}. f(z:sbf) := z'. valid all x:sbf (q(f(x)) <-> x = 0 || x = 1)"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "rror|unresolved" TIMEOUT 60)
# The sets {0,2,3} and {0,1,2} alternate. The default of s is F
# even at the even arguments supplied by h[1].
add_repl_test(definitions-fixed_point_call_of_an_index_in_its_argument
	"${_fp_value}. valid all x:bv[2] s(h[1](x))"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|rror|unresolved" TIMEOUT 60 REQUIRES bv)
add_repl_test(definitions-fixed_point_call_of_an_index_holds_nowhere
	"${_fp_value}. valid all x:bv[2] !s(h[1](x))"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|rror|unresolved" TIMEOUT 60 REQUIRES bv)
add_repl_test(definitions-fixed_point_call_of_a_fixed_point_in_its_argument
	"${_fp_grow}. h[0](v:sbf) := 0. h[n](v:sbf) := h[n-1](v) | v. w(z:sbf) := h(z). valid all x:sbf (q(w(x)) <-> x = 0 || x = 1)"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "rror|unresolved" TIMEOUT 60)
add_repl_test(definitions-fixed_point_term_call_of_a_function_in_its_argument
	"r[0](v:sbf) := v. r[n](v:sbf) := r[n-1](v') | r[n-1](v). f(z:sbf) := z'. valid all x:sbf r(f(x)) = 1"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "rror|unresolved" TIMEOUT 60)
add_repl_test(definitions-fixed_point_call_over_bitvectors
	"p[0](v:bv[2]) := v = 0. p[n](v:bv[2]) := p[n-1](v') || p[n-1](v). f(z:bv[2]) := z + z. valid all x:bv[2] (p(f(x)) <-> x = 0 || x = { 2 }:bv[2])"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "rror|unresolved" TIMEOUT 60 REQUIRES bv)
# s changes at 1 and 3, so its default is F. The last round contains
# both even values and therefore holds at h(x) = x + x.
add_repl_test(definitions-fixed_point_call_reads_the_fixed_point_in_its_argument
	"${_fp_value}. valid all x:bv[2] s(h(x))"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|rror|unresolved" TIMEOUT 60 REQUIRES bv)
add_repl_test(definitions-fixed_point_call_and_its_last_round
	"${_fp_value}. valid all x:bv[2] (!s(h(x)) && (s(h(x)) fallback last))"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|rror|unresolved" TIMEOUT 60 REQUIRES bv)
# The same call made by a rule, where the steps hold it: s[n-1](h(x)) alternates
# at an unknown h(x) and holds at x + x. The second line loops at the value too,
# for h(1) is 3 there: s is T and F in turns at 3.
set(_fp_made "w[0](v:bv[2]) := T. w[n](v:bv[2]) := s[n-1](h(v)). s[0](v:bv[2]) := v != { 1 }. s[n](v:bv[2]) := s[n-1](v * { 3 }).")
add_repl_test(definitions-fixed_point_of_steps_that_hold_a_fixed_point
	"${_fp_made} h[0](v:bv[2]) := v + v. h[n](v:bv[2]) := h[n-1](v). valid all x:bv[2] w(x)"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|rror|unresolved|limit" TIMEOUT 60 REQUIRES bv)
add_repl_test(definitions-fixed_point_of_steps_that_loop_at_a_fixed_point
	"${_fp_made} h[0](v:bv[2]) := v * { 3 }. h[n](v:bv[2]) := h[n-1](v). sat w({1}:bv[2])"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|rror|unresolved|limit" TIMEOUT 60 REQUIRES bv)
# A recurrence that hands its value at the step before to another one: the steps
# of h(x) are q(x), q(q(x)), ..., each of them x, or x' in turns when q
# complements.
add_repl_test(definitions-fixed_point_of_steps_nested_in_a_fixed_point
	"q[0](v:sbf) := v. q[n](v:sbf) := q[n-1](v). h[0](x:sbf) := x. h[n](x:sbf) := q(h[n-1](x)). valid all x:sbf (h(x) = x && q(h(x)) = x)"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|rror|limit" TIMEOUT 60)
add_repl_test(definitions-fixed_point_of_steps_nested_in_a_fixed_point_loops
	"q[0](v:sbf) := v'. q[n](v:sbf) := q[n-1](v). h[0](x:sbf) := x. h[n](x:sbf) := q(h[n-1](x)). valid all x:sbf h(x) = 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|rror|limit" TIMEOUT 60)
# A name without a definition in the argument: nothing is known of its value, so
# the loop has none, and the call is refused by a decision and kept by n.
add_repl_test(definitions-fixed_point_loop_at_an_undefined_name
	"${_fp_value}. sat s(u({1}:bv[2]))"
	"no definition applies" FAIL_REGEX "%[0-9]+: " TIMEOUT 60 REQUIRES bv)
add_repl_test(definitions-fixed_point_loop_at_an_undefined_name_under_a_quantifier
	"${_fp_value}. valid all x:bv[2] s(u(x))"
	"no definition applies" FAIL_REGEX "%[0-9]+: " TIMEOUT 60 REQUIRES bv)
add_repl_test(definitions-fixed_point_loop_at_an_undefined_name_normalized
	"${_fp_value}. n s(u({1}:bv[2]))"
	"%[0-9]+: s[(]u[(]" FAIL_REGEX "%[0-9]+: [TF]|rror" TIMEOUT 60 REQUIRES bv)
# A fallback is the value of a loop and gives an unknown name no meaning.
add_repl_test(definitions-fixed_point_loop_at_an_undefined_name_with_a_fallback
	"${_fp_value}. sat s(u({1}:bv[2])) fallback T"
	"no definition applies" FAIL_REGEX "%[0-9]+: " TIMEOUT 60 REQUIRES bv)
# a control: f is a variable here, and the loop at its value has the default F
add_repl_test(definitions-fixed_point_loop_at_an_application
	"s[0](v:sbf) := v = 0. s[n](v:sbf) := s[n-1](v'). valid all f s(f(1:sbf))"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|rror|no definition" TIMEOUT 60)
# a control: a call without a definition is refused
add_repl_test(definitions-fixed_point_call_undefined_in_its_argument
	"${_fp_grow}. sat ex x:sbf q(u(x))"
	"no definition applies" FAIL_REGEX "%[0-9]+: " TIMEOUT 60)
# A recurrence whose value depends on itself, through the argument of another
# one or its own: the call of it stays opaque there, and the command ends.
set(_fp_circular "q[0](v:sbf) := v. q[n](v:sbf) := q[n-1](v). h[0](x:sbf) := x. h[n](x:sbf) := q(h(x))")
add_repl_test(definitions-fixed_point_of_a_value_that_depends_on_itself
	"${_fp_circular}. sat ex x:sbf h(x) = 0"
	"needs the value that it defines" FAIL_REGEX "%[0-9]+: |limit|Segmentation|Aborted"
	TIMEOUT 60)
add_repl_test(definitions-fixed_point_of_a_value_that_depends_on_itself_normalized
	"${_fp_circular}. n h(x:sbf)" "%[0-9]+: [^\r\n]*h[(]"
	FAIL_REGEX "limit|Segmentation|Aborted" TIMEOUT 60)
# a control: two relations without the circle
add_repl_test(definitions-fixed_point_of_a_fixed_point_without_a_circle
	"q[0](v:sbf) := v. q[n](v:sbf) := q[n-1](v). h[0](x:sbf) := x. h[n](x:sbf) := h[n-1](x). valid all x:sbf q(h(x)) = x"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|rror|limit" TIMEOUT 60)

# sat and valid decide a fixed point call as normalize reads it. Their time
# check writes the calls out with the hooks off; the enumeration there
# refused the index of a step as no number (value=g[2-1](y)), and the
# command gave no verdict while normalize gave y = 0. The fail pattern
# names the refusals of a recurrence and any other error.
set(_fp_fail "no recurrence rule applies|the recurrence cannot be computed|rror")
set(_rec_or "g[n](x) := g[n-1](x) || x = 0. g[0](x) := F")
add_repl_test(definitions-fixed_point_call_sat
	"${_rec_or}. sat ex y g(y)" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "${_fp_fail}" TIMEOUT 60)
add_repl_test(definitions-fixed_point_call_valid_as_normalized
	"${_rec_or}. valid all y (g(y) <-> y = 0)" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "${_fp_fail}" TIMEOUT 60)
add_repl_test(definitions-fixed_point_fallback_call_sat
	"f[0](x) := x = 0. f[n](x) := f[n-1](x). sat (f(<:y>) fallback T) && <:z> = 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "${_fp_fail}" TIMEOUT 60)
# a term call: g alternates 0, 1, ..., and its last value is 1
add_repl_test(definitions-fixed_point_term_call_valid
	"g[0](x) := 0. g[n](x) := g[n-1](x)'. valid all y ((g(y) fallback last) = 1)"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "${_fp_fail}" TIMEOUT 60)

# The argument of a fixed point call may fold: {3}:bv[2], a | a' and x | x'
# are 1. The steps of p are T, F, F, ..., those of f are T, F, F, T, T, ... and
# those of g({3}) are 1, so the values are F, T and 1. The folding of the
# argument is no step of the recurrence.
set(_fp_folded_p "p[0](x:bv[2]) := T. p[n](x:bv[2]) := p[n-1](x) && x != x")
add_repl_test(definitions-fixed_point_folded_argument
	"${_fp_folded_p}. valid !p({3}:bv[2])" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "${_fp_fail}" TIMEOUT 60 REQUIRES bv)
add_repl_test(definitions-fixed_point_folded_argument_sat
	"${_fp_folded_p}. sat p({0}:bv[2])" "%[0-9]+: F[\r\n]"
	FAIL_REGEX "${_fp_fail}" TIMEOUT 60 REQUIRES bv)
set(_fp_folded_f "f[0](x:sbf) := T. f[1](x:sbf) := F. f[n](x:sbf) := f[n-1](x) || !f[n-2](x)")
add_repl_test(definitions-fixed_point_folded_argument_two_back
	"${_fp_folded_f}. valid f({a|a'}:sbf)" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "${_fp_fail}" TIMEOUT 60)
add_repl_test(definitions-fixed_point_folded_argument_quantified
	"${_fp_folded_f}. valid all x:sbf f(x | x')" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "${_fp_fail}" TIMEOUT 60)
add_repl_test(definitions-fixed_point_folded_argument_term
	"g[0](x:bv[2]):bv[2] := x. g[n](x:bv[2]):bv[2] := g[n-1](x) & x. valid g({3}:bv[2]):bv[2] = {3}:bv[2]"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "${_fp_fail}" TIMEOUT 60 REQUIRES bv)

# A decision reads the specification as written first, with nothing folded.
# The enumeration of a fixed point call folds what it rebuilds, `{1}` over
# bv[1] to 1 and `x + {0}` to x, and a fold is no rule that rewrites the call:
# a call that is folded only, at every index, has no rule. The control has
# nothing to fold.
set(_fp_id "p[n](y:bv[2]) := p[n-1](y). p[0](y:bv[2]) := y = ")
add_repl_test(definitions-fixed_point_call_at_a_written_one
	"${_fp_id} 1. sat p({3}:bv[2])" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|rror|limit" TIMEOUT 60 REQUIRES bv)
add_repl_test(definitions-fixed_point_call_at_a_written_zero
	"${_fp_id} 1. unsat p({0}:bv[2])" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|rror|limit" TIMEOUT 60 REQUIRES bv)
add_repl_test(definitions-fixed_point_call_at_a_written_two
	"${_fp_id} {2}. sat p({2}:bv[2])" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|rror|limit" TIMEOUT 60 REQUIRES bv)
add_repl_test(definitions-fixed_point_call_at_a_foldable_term
	"${_fp_id} {2}. valid all x:bv[2] (p(x + {0}) <-> x = {2})"
	"%[0-9]+: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|rror|limit" TIMEOUT 60 REQUIRES bv)
add_repl_test(definitions-fixed_point_call_at_a_written_zero_sbf
	"s[0](y:sbf) := y = 0. s[n](y:sbf) := s[n-1](y). valid s({0}:sbf)"
	"%[0-9]+: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|rror|limit" TIMEOUT 60)
add_repl_test(definitions-fixed_point_call_at_a_written_one_tau
	"s[0](y:tau) := y = 1. s[n](y:tau) := s[n-1](y). valid s({T}:tau)"
	"%[0-9]+: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|rror|limit" TIMEOUT 60)
add_repl_test(definitions-fixed_point_term_call_at_a_written_zero
	"f[0](y:bv[8]):bv[8] := y. f[n](y:bv[8]):bv[8] := f[n-1](y). sat f({0}:bv[8]) = {0}"
	"%[0-9]+: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|rror|limit" TIMEOUT 60 REQUIRES bv)
# the values from 3 on are T, T, T, F, and so on: a loop, whose value is F
add_repl_test(definitions-fixed_point_call_at_a_written_one_loops
	"f[0](y:bv[2]) := y != {2}. f[n](y:bv[2]) := f[n-1](y + {1}). sat f({3}:bv[2])"
	"%[0-9]+: F[\r\n]"
	FAIL_REGEX "%[0-9]+: T|rror|limit" TIMEOUT 60 REQUIRES bv)

# A decision reads a call at a constant index down to its base case, as
# normalize does: the time check of the formula expands the calls with the
# hooks off, and must still fold each index n-1 to a number, or f[1-1]
# never meets f[0] and the expansion runs for ever.
set(_rec_t "f[0](y) := T. f[n](y) := f[n-1](y)")
set(_rec_x "r[0](x) := x = 0. r[n](x) := r[n-1](x)")
add_repl_test(definitions-indexed_call_sat_reaches_base_case
	"${_rec_t}. sat ex y f[1](y)" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "rror|%[0-9]+: F" TIMEOUT 60)
add_repl_test(definitions-indexed_call_valid_reaches_base_case
	"${_rec_t}. valid all y f[3](y)" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "rror|%[0-9]+: F" TIMEOUT 60)
add_repl_test(definitions-indexed_call_of_fixed_read_sat_reaches_base_case
	"${_rec_x}. sat r[1](o1[0])" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "rror|%[0-9]+: F" TIMEOUT 60)
add_repl_test(definitions-indexed_call_valid_as_normalized
	"${_rec_x}. valid all y (r[2](y) <-> y = 0)" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "rror|%[0-9]+: F" TIMEOUT 60)
add_repl_test(definitions-indexed_call_under_always_reaches_base_case
	"${_rec_t}. sat always (o1[t] = 0 && f[1](i1[t]))" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "rror|%[0-9]+: F" TIMEOUT 60)
# controls: the base case called directly, and normalize of the same call
add_repl_test(definitions-indexed_call_at_base_sat
	"${_rec_x}. sat r[0](o1[0])" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "rror|%[0-9]+: F" TIMEOUT 60)
add_repl_test(definitions-indexed_call_normalize
	"${_rec_x}. normalize r[1](y)" "%[0-9]+: y = 0[\r\n]"
	FAIL_REGEX "rror" TIMEOUT 60)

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
set(_unresolved_fail "skeleton|UNKNOWN|could not be decided|not decided yet|no rule decides|not executable|%[0-9]+: [TF]")
set(_q_response "G (i1[t]:bv[8] = 1 -> F q(o1[t]:bv[8]))")
add_repl_test(definitions-undefined_predicate-sat_ltl
	"sat (G o1[t]:bv[8] = 1) U q(o1[t]:bv[8])" "${_unresolved}"
	FAIL_REGEX "${_unresolved_fail}")
add_repl_test(definitions-undefined_predicate-unsat_ltl
	"unsat (G o1[t]:bv[8] = 1) U q(o1[t]:bv[8])" "${_unresolved}"
	FAIL_REGEX "${_unresolved_fail}")
# the closed bitvector scope over the call that normalization leaves
add_repl_test(definitions-undefined_predicate-sat_ltl_closed_scope
	"sat (G o1[t]:bv[8] = 1) U (ex x (x:bv[8] * <:y>:bv[8] = {1}:bv[8] && q(x)))"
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
# The refusal says how to declare a type of one's own.
add_repl_test(definitions-unknown_type_names_the_declaration
	"n x:Byte = 0"
	"x: the type Byte is not one of [^\n]*declare it first, in a command of its own \\(type Byte = \\.\\.\\.\\)"
	NO_FAIL_REGEX)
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
	"p(x:bv[8]) := x = 0. p(x:bv[16]) := x = 0. defs. sat ex y p(y:bv[16])."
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
	"f(x:bv[8]) := x + x. f(x:bv[16]) := x + 1. defs. sat ex y f(y:bv[16]) = {3}:bv[16]."
	"Definitions:\n *\\[1\\] f\\(x:bv\\[16\\]\\):bv\\[16\\] := .*: T"
	FAIL_REGEX "\\[2\\] f\\(|disagree on their argument types|Error"
	FLAGS -c false -B false NO_TRACE)
# ... and so does a predicate redefined after a definition of another name
add_repl_test(def_retyped_predicate_replaces_after_another
	"p(x:bv[8]) := x = 0. q(x:sbf) := x = 1. p(x:bv[16]) := x = 1. defs. sat ex y, z (p(y:bv[16]) && q(z:sbf))."
	"Definitions:\n *\\[1\\] p\\(x:bv\\[16\\]\\) := \\(?x = 1\\)?\\.\n *\\[2\\] q\\(.*: T"
	FAIL_REGEX "\\[3\\] [a-z]|disagree on their argument types|Error"
	FLAGS -c false -B false NO_TRACE)
# control: another arity is another head, whatever the types
add_repl_test(def_retyped_other_arity_is_another_head
	"p(x:bv[8]) := x = 0. p(x:bv[16], y:bv[16]) := x = y. defs"
	"\\[1\\] p\\(x:bv\\[8\\]\\) := .*\\[2\\] p\\(x:bv\\[16\\], y:bv\\[16\\]\\)"
	FAIL_REGEX "disagree on their argument types|Error"
	FLAGS -c false -B false NO_TRACE)
# a repeated parameter is another head
add_repl_test(def_repeated_parameter_is_another_head
	"h(x, x) := T. h(x, y) := F. defs" "\\[2\\] h\\(x, y\\)" NO_TRACE)
# A definition takes only variables as its arguments: a head holding a
# constant is refused, naming the head, and nothing is stored. Such a head
# defined the predicate case by case, and the cases could conflict only when
# a call was evaluated, or describe no function at all.
set(_head_refused "only[\r\n ]+variables[\r\n ]+as[\r\n ]+its[\r\n ]+arguments")
add_repl_test(def_constant_head_refused
	"p(0) := F. defs" "The head p\\(0\\) of a definition.*${_head_refused}"
	FAIL_REGEX "\\[1\\] p\\(0\\)|%[0-9]+: " NO_TRACE)
add_repl_test(def_constant_head_beside_catch_all_refused
	"k(0) := T. k(x) := F. defs" "${_head_refused}"
	FAIL_REGEX "\\[2\\] k\\(x\\)" NO_TRACE)
# ... in a specification's own definitions too
add_repl_test(def_constant_head_in_spec_refused
	"sat p(0) := F. p(x) := T. p(0)." "${_head_refused}"
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN" NO_TRACE)
# ... and a bitvector constant in a function's head
add_repl_test(def_constant_head_bitvector_refused
	"f({1}:bv[8]):bv[8] := {2}:bv[8]. defs" "${_head_refused}"
	FAIL_REGEX "\\[1\\] f" NO_TRACE REQUIRES bv)
# Controls: the condition in the body, and a recurrence with an index.
add_repl_test(def_condition_in_the_body_is_stored
	"p(x) := x != 0. n p(0)" "%1: F[\r\n]" NO_TRACE)
add_repl_test(def_recurrence_with_index_is_stored
	"p[0](x) := F. p[n](x) := T. n p[0](x) || !p[1](x)" "%1: F[\r\n]"
	NO_TRACE)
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
# A body gets its scope at the call: the definition is kept, whatever stands
# beside F in it.
add_repl_test(definitions-bare_conjunct_beside_sometimes_passes_scope_check
	"q() := o1[t]:sbf = 0 && F (o2[t]:sbf = 1). sat G (q())"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "must be scoped by a temporal quantifier|semantic error|%1: F|Error"
	REQUIRES ltlsynt)
add_repl_test(definitions-bare_atom_beside_sometimes_alternative_scoped_at_call
	"q() := o1[t]:sbf = 0 || F (o2[t]:sbf = 1). sat G (q())"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "must be scoped by a temporal quantifier|%1: F|Error")
# Control: a call that brings the bare atom outside every temporal operator is
# refused.
add_repl_test(definitions-bare_atom_beside_sometimes_alternative_refused_at_call
	"q() := o1[t]:sbf = 0 || F (o2[t]:sbf = 1). n q()"
	"must be scoped by a temporal quantifier \\(value=o1\\[t\\]"
	NO_TRACE FAIL_REGEX "%1: ")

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
# The fail patterns read the answer only: the browser REPL page echoes the
# command, with its `G(` and `F(`.
add_repl_test(temporal_word_call-in_definition_body
	"rd_z(x) := x = 1. q(x) := G(rd_z(x)). defs"
	"q\\(x\\) := [(]?always rd_z\\(x\\)[)]?\\."
	FAIL_REGEX "\\] q\\(x\\) := [^\r\n]*G\\(|Error")
add_repl_test(temporal_word_call-history_store
	"rd_z(x) := x = 1. F(rd_z(o1[t]))"
	"%1: F rd_z\\(o1" FAIL_REGEX "%[0-9]+: [^\r\n]*F\\(|Error")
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
	"Definitions:.*q\\(x\\) := [(]?Ok\\(x\\)[)]?" FAIL_REGEX "once|reserved|Error")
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
	"g(x):sbf := x'. defs" "\\[1\\] g\\(x:sbf\\):sbf := x'\\."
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
# The conjunction is `&&`: written `&` it was a term, `ra0[n-1](y)` a call
# of a function no rule defines, and the search stopped at it ("no rule of
# the recurrence applies to a call it makes", value=ra0[0](0), the call read
# at the corners of y). `ro` is defined after the rings, so the time check
# writes its body out by their rules, at n - 1, n - 2, ... without end: it
# stopped only at its step bound, and a Devel build would abort on the shift
# of a shift (see definitions-body_calls_a_recurrence_at_n_minus_1).
# Measured on the top17h Devel build with `&&` and `ro` stated first (so the
# body is not written out): 3.7 s for the short rings and 49 s for the long
# ones, about half of it printing each rule at each application for the
# benchmark counts, which now print each rule once per normalization.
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
	set(_defs "${_ring_a} ${_ring_b} ${_ring_c} ro[0](y) := T. ro[n](y) := ra0[n-1](y) && rb0[n-1](y) && rc0[n-1](y).")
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

# A definition body that calls a recurrence at n - 1, stated after it: the
# time check writes the body out by the recurrence's rules, p[n-1](y) by
# p[n](y) := !p[n-1](y) to !p[n-2](y), and so on; no rule with a number
# matches an index n - k, so it never ends. The writing out kept the shift
# of a shift, (n - 1) - 1, which grew at each step until the step bound (the
# command ran past 15 s on the top17h Devel build); since a shift built with
# the hooks off goes through the shift hook, a Devel build would abort on its
# assertion of a variable operand there. It is now one shift, and a
# call at a lower index of a call on the path is a repeat: the body stays as
# written. ra0 is T, F, T, ... from 0 and ro[n] is ra0[n-1]: ro[4] is F, and
# ro from 1 on is T, F, ..., T first.
set(_body_lowered "ra0[0](y) := T. ra0[n](y) := !ra0[n-1](y). ro[0](y) := T. ro[n](y) := ra0[n-1](y).")
add_repl_test(definitions-body_calls_a_recurrence_at_n_minus_1
	"${_body_lowered} n ro[4](y)" "%1: F[\r\n]"
	FAIL_REGEX "%1: T|Error|Assertion|Segmentation|Aborted" TIMEOUT 60)
add_repl_test(definitions-body_calls_a_recurrence_at_n_minus_1_fixed_point
	"${_body_lowered} n ro(y) fallback first" "%1: T[\r\n]"
	FAIL_REGEX "%1: F|Error|Assertion|Segmentation|Aborted" TIMEOUT 60)

# A relation that calls itself with new arguments at each call,
# add(x, y) := add(pred(x), succ(y)), never ends whatever its arguments: the
# time check wrote the body of q out to its step bound, add(pred(pred(x)),
# succ(succ(x))) and so on, a call that grew at each step (past 60 s on the
# top17h Devel build). A call of such a relation on the path is a repeat
# whatever its arguments, and the body stays as written.
add_repl_test(definitions-body_calls_a_relation_calling_itself_on_new_arguments
	"add(x, y) := add(pred(x), succ(y)). q(x) := add(x, x). defs"
	"\\[2\\] q\\(x\\)"
	FAIL_REGEX "Error|Assertion|Segmentation|Aborted" TIMEOUT 60)

# The same for a recurrence that calls itself at n - 1 with a longer argument,
# as `u[n-1](r[n-1](x))` does. Where no head reads an argument, the indexes
# alone select the rules, and a call at a lower index is a repeat whatever its
# arguments; and a call of a relation that no rule at hand defines is left,
# however its argument is rewritten: u has no rule yet when its own body is
# checked. r is x and x' in turns, so that u[2] is u[0] of x'.
set(_longer "r[0](y:sbf) := y. r[n](y:sbf) := r[n-1](y)'. u[0](x:sbf) := x = 0. u[n](x:sbf) := u[n-1](r[n-1](x)).")
add_repl_test(definitions-recurrence_on_a_recurrence_in_its_argument
	"${_longer} valid all x:sbf (u[2](x) <-> x = 1)" "%[0-9]+: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|limit|Error|Assertion|Segmentation|Aborted"
	TIMEOUT 60)
add_repl_test(definitions-recurrence_on_a_double_recurrence_in_its_argument
	"q[0](y:sbf) := y. q[n](y:sbf) := q[n-1](q[n-1](y)). g[0](x:sbf) := x = 0. g[n](x:sbf) := g[n-1](q[n-1](x)). valid all x:sbf (g[2](x) <-> x = 0)"
	"%[0-9]+: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|limit|Error|Assertion|Segmentation|Aborted"
	TIMEOUT 60)
# a definition that calls such a recurrence, whose rules are then all at hand
add_repl_test(definitions-call_of_a_recurrence_on_a_recurrence_in_its_argument
	"${_longer} w[0](x:sbf) := T. w[n](x:sbf) := u[n](x). valid all x:sbf (w[2](x) <-> x = 1)"
	"%[0-9]+: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|limit|Error|Assertion|Segmentation|Aborted"
	TIMEOUT 60)
# a control: a head that repeats a parameter reads the arguments
add_repl_test(definitions-recurrence_whose_head_reads_its_arguments
	"h[n](x:sbf, x:sbf) := h[n-1](x, x'). h[n](x:sbf, y:sbf) := F. h[0](x:sbf, y:sbf) := T. w[0](x:sbf) := T. w[n](x:sbf) := h[n](x, x). n w[2](0:sbf)"
	"%[0-9]+: F[\r\n]"
	FAIL_REGEX "%[0-9]+: T|limit|Error|Assertion|Segmentation|Aborted"
	TIMEOUT 60)

# A definition written in a command stands before the session's one of the
# same head, whatever the types of the two. It was refused when they differ:
# both were taken for cases of one recurrence, and a function was typed by the
# session's.
add_multiline_repl_test(definitions-own_predicate_of_other_types
	"%1: T[\r\n]"
	STDIN "h(y:bv[2]) := y = 1.\\nsat h(y:sbf) := y = 0. h(0:sbf).\\nq\\n"
	FAIL_REGEX "disagree|Error|%1: F" REQUIRES bv)
add_multiline_repl_test(definitions-own_predicate_of_other_types_leaves_the_stored_one
	"%1: T[\r\n].*%[12]: T[\r\n]"
	STDIN "h(y:bv[2]) := y = 1.\\nsat h(y:sbf) := y = 0. h(0:sbf).\\nsat h(1:bv[2]).\\nq\\n"
	FAIL_REGEX "disagree|Error|: F" REQUIRES bv)
add_multiline_repl_test(definitions-own_function_of_another_type
	"%1: T[\r\n]"
	STDIN "f(y:bv[2]):bv[2] := y.\\nsat f(y:sbf):sbf := y'. f(0:sbf) = 1.\\nq\\n"
	FAIL_REGEX "Incompatible|failed|Error|%1: F" REQUIRES bv)
# A recurrence of the command gives the call k(v, w) its meaning, the fixed
# point, and the plain k of the session none.
add_multiline_repl_test(definitions-own_recurrence_beside_a_plain_definition
	"%1: T[\r\n]"
	STDIN "k(y:bv[2], w:bv[2]) := y = w.\\nsat k[0](y:sbf, w:bv[2]) := w = 0. k[n](y:sbf, w:bv[2]) := k[n-1](y, w). k(0:sbf, 0:bv[2]).\\nq\\n"
	FAIL_REGEX "disagree|Error|%1: F" REQUIRES bv)
# control: a rule of the command joins the stored rules of its recurrence
add_multiline_repl_test(definitions-own_step_of_a_stored_recurrence
	"%1: T.*%2: F[\r\n]"
	STDIN "k[0](y:sbf) := y = 0.\\nsat k[n](y:sbf) := k[n-1](y). k[3](0:sbf).\\nsat k[n](y:sbf) := k[n-1](y). k[3](1:sbf).\\nq\\n"
	FAIL_REGEX "disagree|unresolved|Error")

# A stored definition that no longer fits one it calls is reported when it is
# called, and by no other command. After h is defined again over another
# type, every command was refused for the sake of g, `sat {1}:sbf = 1` too.
set(_stale "h(y:bv[2]) := y = 0.\\ng(z:bv[2]) := h(z).\\nh(y:sbf) := y = 0.\\n")
add_multiline_repl_test(definitions-stale_call_leaves_other_commands
	"%1: T.*%2: F[\r\n]"
	STDIN "${_stale}sat {1}:sbf = 1.\\nsat h(1:sbf).\\nq\\n"
	FAIL_REGEX "disagrees|Error" REQUIRES bv)
add_multiline_repl_test(definitions-stale_call_is_reported_when_called
	"the definition g.* calls h.* with an argument of type bv\\[2\\] where the definition h.* takes sbf"
	STDIN "${_stale}sat g(0:bv[2]).\\nq\\n" NO_FAIL_REGEX REQUIRES bv)
# control: a definition called only inside a constant of type tau is found
add_multiline_repl_test(definitions-stored_definition_called_in_a_constant
	"%1: T[\r\n]"
	STDIN "c(y:sbf) := y = 0.\\nsat {c(o1[0]:sbf)}:tau = {o1[0]:sbf = 0}:tau.\\nq\\n"
	FAIL_REGEX "unresolved|closed|Error|%1: F")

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

# The parameters in the head of a definition print their types (tau needs
# none): printed without them, `p(a, b, c) := a < b && b < c` reads back as
# a predicate over tau, which another verdict answers.
add_repl_test(definitions-head_parameters_print_their_types
	"p(a:bv[1], b, c) := a < b && b < c. defs"
	"\\[1\\] p\\(a:bv\\[1\\], b:bv\\[1\\], c:bv\\[1\\]\\) := [(]?a < b && b < c[)]?\\."
	FAIL_REGEX "p\\(a, b, c\\)|Error" NO_TRACE REQUIRES bv)
# control: a parameter of type tau prints none
add_repl_test(definitions-tau_head_parameters_print_no_type
	"r(a, b) := a = b. defs" "\\[1\\] r\\(a, b\\) := [(]?a = b[)]?\\."
	FAIL_REGEX "r\\(a:|Error" NO_TRACE)

# A number is an argument of a call; a bare 1 is all ones there as everywhere
add_repl_test(definitions-bare_numeral_argument
	"h(a:bv[8], b:bv[8]) := a < b. normalize h(1, 2:bv[8])"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|rror")
add_repl_test(definitions-bare_numerals_argument
	"h(a:bv[8], b:bv[8]) := a < b. normalize h(2:bv[8], 3:bv[8])"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror")
# but not directly before a name
add_repl_test(definitions-digits_before_a_name_refused
	"h(a:bv[8], b:bv[8]) := a < b. normalize h(1, 2x)"
	"Syntax Error: Unexpected 'x'" NO_FAIL_REGEX)

# A definition over a recurrence whose argument changes at each step is stored
# as one whose argument stays is: at the index n no rule reads the argument, so
# the call at n - 1 repeats the call at n. ga[2](x) is x + 2 = 0.
add_multiline_repl_test(definitions-recurrence_with_a_changing_argument
	"\\[3\\] gb\\[n\\]\\(x:bv\\[8\\]\\) := .*%1: x = { 254 }:bv\\[8\\]"
	STDIN "ga[0](x:bv[8]) := x = 0\\nga[n](x:bv[8]) := ga[n-1](x + {1}:bv[8])\\ngb[n](x:bv[8]) := ga[n](x) && x != 0\\nnormalize gb[2](x:bv[8])\\nq\\nq\\n"
	FAIL_REGEX "Error|limit" TIMEOUT 60 REQUIRES bv)
# The argument changes on the way through another relation.
add_multiline_repl_test(definitions-recurrence_with_an_argument_changed_by_another
	"\\[4\\] gb\\[n\\]\\(x:bv\\[8\\]\\) := .*%1: x = { 254 }:bv\\[8\\]"
	STDIN "ga[0](x:bv[8]) := x = 0\\nga[n](x:bv[8]) := gc[n](x + {1}:bv[8])\\ngc[n](x:bv[8]) := ga[n-1](x)\\ngb[n](x:bv[8]) := ga[n](x) && x != 0\\nnormalize gb[2](x:bv[8])\\nq\\nq\\n"
	FAIL_REGEX "Error|limit" TIMEOUT 60 REQUIRES bv)

# A call means what its body means written in its place. A recurrence has no
# finite text to write out, and its call needs a temporal operator exactly when
# a body of it reads the step t. h(0) is the body at x = 0 here, as h[0](0) is
# T, alone and beside a G; at x = 1 it is F, as h[0](1) is.
foreach(_case "fixed_step|o7[0]:sbf = x"
	"no_stream|x = 0")
	string(FIND "${_case}" "|" _at)
	string(SUBSTRING "${_case}" 0 ${_at} _name)
	math(EXPR _at "${_at} + 1")
	string(SUBSTRING "${_case}" ${_at} -1 _body)
	set(_h "h[0](x:sbf) := x = 0. h[n](x:sbf) := ${_body} && h[n-1](x).")
	add_repl_test(definitions-recurrence_means_its_body_${_name}
		"sat ${_h} h(0:sbf)" "%1: T"
		FAIL_REGEX "must be scoped|too open|%1: F|UNKNOWN|Error" NO_TRACE REQUIRES ltlsynt)
	add_repl_test(definitions-recurrence_means_its_body_${_name}_beside_always
		"sat ${_h} h(0:sbf) && (G o9[t]:sbf = 0)" "%1: T"
		FAIL_REGEX "must be scoped|too open|%1: F|UNKNOWN|Error" NO_TRACE REQUIRES ltlsynt)
	add_repl_test(definitions-recurrence_means_its_body_${_name}_false_start
		"sat ${_h} h(1:sbf) && (G o9[t]:sbf = 0)" "%1: F"
		FAIL_REGEX "must be scoped|too open|%1: T|UNKNOWN|Error" NO_TRACE REQUIRES ltlsynt)
endforeach()
# It is played, too, as the specification of a run and as its update.
set(_h "h[0](x:sbf) := x = 0. h[n](x:sbf) := o7[0]:sbf = x && h[n-1](x).")
add_repl_test(definitions-recurrence_beside_always_is_played
	"run 3 steps ${_h} h(0:sbf) && (G o9[t]:sbf = 0)"
	"o7\\[0\\] := 0.*o9\\[0\\] := 0.*o9\\[1\\] := 0.*o9\\[2\\] := 0"
	FAIL_REGEX "must be scoped|too open|Error" NO_TRACE REQUIRES ltlsynt)
add_multiline_repl_test(definitions-recurrence_beside_always_updates_a_run
	"Updated specification[^\n]*\n.*o7\\[1\\] := 0.*o9\\[1\\] := 0.*o9\\[2\\] := 0.*o9\\[3\\] := 0"
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0)\\n${_h} h(0:sbf) && (G o9[t]:sbf = 0)\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "must be scoped|too open|no update was performed|Error"
	REQUIRES ltlsynt)
# A call of a function is a value at the step it is read at. In a comparison at
# a fixed step it needs no temporal operator, beside a G either: with or without
# recursion, with a fixed index or as a fixpoint.
foreach(_case "plain|k(x:sbf):sbf := x'.|k(0:sbf)"
	"fixed_index|k[0](x:sbf):sbf := x. k[n](x:sbf):sbf := k[n-1](x)'.|k[2](1:sbf)"
	"fixpoint|k[0](x:sbf):sbf := x. k[n](x:sbf):sbf := k[n-1](x).|k(1:sbf)"
	"rotate|k[0](x,y,z):sbf := x & y \\| z. k[n](x,y,z):sbf := k[n-1](y,z,x).|k[1](0,1,1)")
	string(REGEX MATCH "^([a-z_]+)[|](.*)[|]([^|]*)$" _parts "${_case}")
	set(_name "${CMAKE_MATCH_1}")
	set(_call "${CMAKE_MATCH_3}")
	string(REPLACE "\\|" "|" _def "${CMAKE_MATCH_2}")
	add_repl_test(definitions-function_value_beside_always_${_name}
		"run 2 steps ${_def} o7[0]:sbf = ${_call} && (G o9[t]:sbf = 0)"
		"o7\\[0\\] := 1.*o9\\[0\\] := 0.*o9\\[1\\] := 0"
		FAIL_REGEX "must be scoped|too open|Error" NO_TRACE REQUIRES ltlsynt)
	add_repl_test(definitions-function_value_beside_always_${_name}_other_value
		"sat ${_def} o7[0]:sbf = ${_call} && o7[0]:sbf = 0 && (G o9[t]:sbf = 0)"
		"%1: F" FAIL_REGEX "must be scoped|too open|%1: T|UNKNOWN|Error"
		NO_TRACE REQUIRES ltlsynt)
endforeach()
# A start value given by a function, as a program states it: with types and
# without, with the always first, through a predicate, as the start of a counter
# that reads ahead or back, from an input, and in the definition's fallback.
set(_start "start(x:bv[4]):bv[4] := x + {1}:bv[4].")
foreach(_case
	"bv|${_start} o1[0]:bv[4] = start({4}:bv[4]) && (G o9[t]:bv[4] = {0}:bv[4])|5"
	"identity|k(x:bv[4]):bv[4] := x. o1[0]:bv[4] = k({4}:bv[4]) && (G o9[t]:bv[4] = {0}:bv[4])|4"
	"untyped|k(x) := x'. o1[0] = k(0) && (G o9[t] = 0)|T"
	"always_first|${_start} (always o9[t]:bv[4] = {0}:bv[4]) && o1[0]:bv[4] = start({4}:bv[4])|5"
	"through_a_predicate|${_start} p(x:bv[4]) := o1[0]:bv[4] = start(x). p({4}:bv[4]) && (G o9[t]:bv[4] = {0}:bv[4])|5"
	"beside_a_look_back|${_start} o1[0]:bv[4] = start({4}:bv[4]) && (G ([t > 0] -> o9[t]:bv[4] = o9[t-1]:bv[4]))|5"
	"fallback|k[0](x:sbf):sbf := x. k[n](x:sbf):sbf := k[n-1](x). o1[0]:sbf = (k(1:sbf) fallback 0) && (G o9[t]:sbf = 0)|1"
	"at_step_0_of_an_always|${_start} (G ([t = 0] -> o1[t]:bv[4] = start({4}:bv[4]))) && (G o9[t]:bv[4] = {0}:bv[4])|5")
	string(REGEX MATCH "^([a-z_0-9]+)[|](.*)[|]([0-9T]+)$" _parts "${_case}")
	set(_name "${CMAKE_MATCH_1}")
	set(_spec "${CMAKE_MATCH_2}")
	add_repl_test(definitions-start_value_by_a_function_${_name}
		"run 2 steps ${_spec}" "o1\\[0\\] := ${CMAKE_MATCH_3}[\r\n]"
		FAIL_REGEX "must be scoped|too open|Error" NO_TRACE REQUIRES ltlsynt)
	add_repl_test(definitions-start_value_by_a_function_${_name}_sat
		"sat ${_spec}" "%1: T"
		FAIL_REGEX "must be scoped|too open|%1: F|UNKNOWN|Error" NO_TRACE REQUIRES ltlsynt)
endforeach()
add_repl_test(definitions-start_value_by_a_function_counter_that_reads_ahead
	"run 3 steps ${_start} o1[0]:bv[4] = start({4}:bv[4]) && (G o1[t+1]:bv[4] = start(o1[t]:bv[4]))"
	"o1\\[0\\] := 5.*o1\\[1\\] := 6.*o1\\[2\\] := 7"
	FAIL_REGEX "must be scoped|too open|Error" NO_TRACE REQUIRES ltlsynt)
add_repl_test(definitions-start_value_by_a_function_of_an_input
	"sat ${_start} o1[0]:bv[4] = start(i1[0]:bv[4]) && (G o9[t]:bv[4] = {0}:bv[4])"
	"%1: T" FAIL_REGEX "must be scoped|too open|%1: F|UNKNOWN|Error" NO_TRACE REQUIRES ltlsynt)
# README, Functions, predicates: f over the values of a recurrence g
add_repl_test(definitions-start_value_by_a_function_over_a_recurrence
	"run 2 steps g[0](x:sbf):sbf := x. g[n](x:sbf):sbf := g[n-1](x). f[0](x:sbf):sbf := 0. f[n](x:sbf):sbf := g[n](1) & g[n](0)'. o1[0]:sbf = f(1:sbf)' && (G o9[t]:sbf = 0)"
	"o1\\[0\\] := [01].*o9\\[0\\] := 0.*o9\\[1\\] := 0"
	FAIL_REGEX "must be scoped|too open" NO_TRACE REQUIRES ltlsynt)
# What reads a bare t stays refused, alone and beside a G: the function that
# reads it, one that calls it, its recurrence at a fixed index and as a fixpoint,
# one step back, a predicate, a time constraint, and a t in an argument.
set(_q "q(x:sbf):sbf := o7[t]:sbf. r(x:sbf):sbf := q(x)'.")
set(_qn "q[0](x:sbf):sbf := o7[t]:sbf. q[n](x:sbf):sbf := q[n-1](x).")
foreach(_case "read|${_q} o8[0]:sbf = q(0:sbf)" "read_through_another|${_q} o8[0]:sbf = r(0:sbf)"
	"fixed_index|${_qn} o8[0]:sbf = q[2](0:sbf)" "fixpoint|${_qn} o8[0]:sbf = q(0:sbf)"
	"one_step_back|q(x:sbf):sbf := o7[t-1]:sbf. o8[0]:sbf = q(0:sbf)"
	"argument|k(x:sbf):sbf := x'. o8[0]:sbf = k(o7[t]:sbf)"
	"predicate|p(x:sbf) := o7[t]:sbf = x. p(0:sbf)"
	"time_constraint|p(x:sbf) := [t = 0] && x = 0. p(0:sbf)")
	string(FIND "${_case}" "|" _at)
	string(SUBSTRING "${_case}" 0 ${_at} _name)
	math(EXPR _at "${_at} + 1")
	string(SUBSTRING "${_case}" ${_at} -1 _spec)
	add_repl_test(definitions-call_of_a_bare_step_is_refused_${_name}
		"sat ${_spec}" "too open|must be scoped" FAIL_REGEX "%1: [TF]" NO_TRACE)
	add_repl_test(definitions-call_of_a_bare_step_is_refused_${_name}_beside_always
		"sat ${_spec} && (G o9[t]:sbf = 0)" "too open|must be scoped"
		FAIL_REGEX "%1: [TF]" NO_TRACE)
	add_repl_test(definitions-call_of_a_bare_step_is_refused_${_name}_in_a_run
		"run 2 steps ${_spec} && (G o9[t]:sbf = 0)" "too open|must be scoped"
		FAIL_REGEX "o9\\[0\\] := " NO_TRACE)
endforeach()
# a function that reads a bare t is a bare t where it is called, in the
# argument of another call, too
foreach(_case "compared|o8[0]:sbf = q(0:sbf)" "in_an_argument|h(q(0:sbf))"
	"in_a_function|k(q(0:sbf)) = 0")
	string(FIND "${_case}" "|" _at)
	string(SUBSTRING "${_case}" 0 ${_at} _name)
	math(EXPR _at "${_at} + 1")
	string(SUBSTRING "${_case}" ${_at} -1 _body)
	add_repl_test(definitions-function_of_a_bare_step_is_refused_${_name}
		"sat q(x:sbf):sbf := o7[t]:sbf. k(x:sbf):sbf := x'. h[0](x:sbf) := x = 0. h[n](x:sbf) := x = 0 && h[n-1](x). ${_body} && (G o9[t]:sbf = 0)"
		"too open|must be scoped" FAIL_REGEX "%1: [TF]" NO_TRACE)
endforeach()
# a bare t in the body, also through another definition, stays refused
add_repl_test(definitions-recurrence_with_a_bare_step_is_refused
	"sat h[0](x:sbf) := x = 0. h[n](x:sbf) := o7[t]:sbf = x && h[n-1](x). h(0:sbf) && (G o9[t]:sbf = 0)"
	"too open|must be scoped" FAIL_REGEX "%1: [TF]" NO_TRACE)
add_repl_test(definitions-recurrence_that_calls_a_bare_step_is_refused
	"sat q(x:sbf) := o7[t]:sbf = x. h[0](x:sbf) := x = 0. h[n](x:sbf) := q(x) && h[n-1](x). h(0:sbf) && (G o9[t]:sbf = 0)"
	"too open|must be scoped" FAIL_REGEX "%1: [TF]" NO_TRACE)
add_repl_test(definitions-recurrence_with_a_step_in_its_argument_is_refused
	"sat h[0](x:sbf) := x = 0. h[n](x:sbf) := x = 0 && h[n-1](x). h(o7[t]:sbf) && (G o9[t]:sbf = 0)"
	"too open|must be scoped" FAIL_REGEX "%1: [TF]" NO_TRACE)
# A definition without an index that calls itself again under a temporal
# operator, directly or through another one, grows without end written out: its
# call beside a G is refused, not followed.
foreach(_case "itself|p(x:sbf) := (H (o1[t]:sbf = x)) && G (p(x))."
	"in_a_disjunction|p(x:sbf) := (G (o1[t]:sbf = x)) || G (p(x))."
	"through_another|q(x:sbf) := G (p(x)). p(x:sbf) := (F (o1[t]:sbf = x)) && q(x).")
	string(FIND "${_case}" "|" _at)
	string(SUBSTRING "${_case}" 0 ${_at} _name)
	math(EXPR _at "${_at} + 1")
	string(SUBSTRING "${_case}" ${_at} -1 _def)
	add_repl_test(definitions-recursion_under_time_is_refused_${_name}
		"${_def} sat p(0:sbf) && G (o3[t]:sbf = 0)"
		"must be scoped|unresolved|Error" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
endforeach()

# The names of the builtin operations on numbers are not reserved: a definition
# with the name and the number of arguments of a call is what the call means, in
# a command and in a run, compared and standing alone. No operation has the name neg: it is
# the control.
foreach(_name neg abs sqrt floor ceil trunc round rint bits frombits
	isnan iszero signbit)
	add_repl_test(definitions-own_function_named_${_name}
		"n ${_name}(x:bv[8]):bv[8] := x + {3}:bv[8]. ${_name}({2}:bv[8]) = {5}:bv[8]"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|takes|no arithmetic" NO_TRACE)
	add_repl_test(definitions-own_function_named_${_name}_in_a_run
		"run 2 steps ${_name}(x:sbf):sbf := x'. G o1[t]:sbf = ${_name}(0:sbf)"
		"o1\\[0\\] := 1.*o1\\[1\\] := 1" FAIL_REGEX "Error|takes|no arithmetic"
		NO_TRACE)
endforeach()
# a predicate, too, beside a temporal operator, under one and in a definition
foreach(_name neg abs sqrt floor ceil trunc round rint bits frombits isnan iszero
	signbit)
	add_repl_test(definitions-own_predicate_named_${_name}_in_formulas
		"valid ${_name}(x:sbf) := x = 0. p(x:sbf) := ${_name}(x). (${_name}(0:sbf) || F) && !${_name}(1:sbf) && (G ${_name}(0:sbf)) && p(0:sbf)"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|takes|gives" NO_TRACE)
	add_repl_test(definitions-own_predicate_named_${_name}_alone
		"n ${_name}(x:bv[8]) := x < {3}:bv[8]. ${_name}({2}:bv[8])"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|takes|gives" NO_TRACE)
	add_repl_test(definitions-own_predicate_named_${_name}
		"run 2 steps ${_name}(x:sbf) := o1[0]:sbf = x. ${_name}(1:sbf) && (G o2[t]:sbf = 0)"
		"o1\\[0\\] := 1.*o2\\[0\\] := 0" FAIL_REGEX "Error|takes|must be scoped"
		NO_TRACE REQUIRES ltlsynt)
endforeach()
# Where no definition has the name the builtin is meant: alone, in parentheses,
# in solve and as the last command of a line. The value is what floating point
# and int[n] say (README).
foreach(_case "opposite|-{2}:bv[8]|bv[8]|254" "opposite_int|-{2}:int[8]|int[8]|-2"
	"opposite_float|-{2.5}:f32|f32|-2.5" "abs|abs({-3}:int[8])|int[8]|3"
	"sqrt|sqrt({4.0}:f32)|f32|2.0" "floor|floor({2.5}:f32)|f32|2.0"
	"ceil|ceil({2.5}:f32)|f32|3.0" "trunc|trunc({-2.5}:f32)|f32|-2.0"
	"round|round({2.5}:f32)|f32|3.0" "rint|rint({2.5}:f32)|f32|2.0"
	"rem|rem({5.0}:f32, {3.0}:f32)|f32|-1.0"
	"copysign|copysign({1.0}:f32, {-2.0}:f32)|f32|-1.0"
	"fma|fma({2.0}:f32, {3.0}:f32, {1.0}:f32)|f32|7.0"
	"bits|bits({1.0}:f16):bv[16]|bv[16]|15360"
	"frombits|frombits({15360}:bv[16]):f16|f16|1.0"
	"opposite_of_opposite|-(-{2}:bv[8])|bv[8]|2")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _call)
	list(GET _case 2 _type)
	list(GET _case 3 _value)
	string(REPLACE "[" "\\[" _type_re "${_type}")
	string(REPLACE "]" "\\]" _type_re "${_type_re}")
	set(_value_re "[{] ${_value} [}]:${_type_re}")
	add_repl_test(definitions-builtin_alone_${_name}
		"n ${_call}" "%1: ${_value_re}" FAIL_REGEX "rror|failed|Invalid" NO_TRACE)
	add_repl_test(definitions-builtin_alone_${_name}_in_parentheses
		"n (${_call})" "%1: ${_value_re}" FAIL_REGEX "rror|failed|Invalid" NO_TRACE)
	add_repl_test(definitions-builtin_alone_${_name}_last_on_a_line
		"valid T. n ${_call}" "%1: T[\r\n].*%2: ${_value_re}"
		FAIL_REGEX "rror|failed|Invalid" NO_TRACE)
	add_repl_test(definitions-builtin_alone_${_name}_solved
		"solve x:${_type} = ${_call}" "x := ${_value_re}"
		FAIL_REGEX "rror|failed|Invalid|no solution" NO_TRACE)
endforeach()
# and a user's own of each name and number of arguments is, in the same places
foreach(_case "neg|x|x|{2}" "abs|x|x|{2}" "sqrt|x|x|{2}" "floor|x|x|{2}" "ceil|x|x|{2}"
	"trunc|x|x|{2}" "round|x|x|{2}" "rint|x|x|{2}" "bits|x|x|{2}" "frombits|x|x|{2}"
	"rem|x,y|x + y|{1}:bv[8], {1}" "copysign|x,y|x + y|{1}:bv[8], {1}"
	"fma|x,y,z|x + y + z|{1}:bv[8], {1}:bv[8], {0}")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _parameters)
	list(GET _case 2 _body)
	list(GET _case 3 _arguments)
	string(REPLACE "," ":bv[8], " _parameters "${_parameters}")
	set(_def "${_name}(${_parameters}:bv[8]):bv[8] := ${_body} + {3}:bv[8].")
	set(_call "${_name}(${_arguments}:bv[8])")
	add_repl_test(definitions-own_function_alone_${_name}
		"n ${_def} ${_call}" "%1: [{] 5 [}]:bv" FAIL_REGEX "rror|failed|takes" NO_TRACE)
	add_multiline_repl_test(definitions-own_function_alone_${_name}_solved
		"x := [{] 5 [}]:bv"
		STDIN "${_def}\\nsolve x:bv[8] = ${_call}\\nq\\n"
		FAIL_REGEX "rror|failed|takes|no solution")
	add_repl_test(definitions-own_function_alone_${_name}_last_on_a_line
		"${_def} valid T. n ${_call}" "%1: T[\r\n].*%2: [{] 5 [}]:bv"
		FAIL_REGEX "rror|failed|takes" NO_TRACE)
	add_repl_test(definitions-own_function_alone_${_name}_in_another_body
		"n ${_def} f() := ${_call}. f() = {5}:bv[8]" "%1: T[\r\n]"
		FAIL_REGEX "%1: F|rror|failed|takes" NO_TRACE)
endforeach()
foreach(_name rem copysign feq flt fge)
	add_repl_test(definitions-own_function_named_${_name}
		"n ${_name}(x:bv[8],y:bv[8]):bv[8] := x + y. ${_name}({2}:bv[8], {9}:bv[8]) = {11}:bv[8]"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|takes" NO_TRACE)
endforeach()
foreach(_name rem copysign feq flt fge)
	add_repl_test(definitions-own_predicate_named_${_name}
		"n ${_name}(x:bv[8],y:bv[8]) := x < y. ${_name}({2}:bv[8], {9}:bv[8])"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|takes" NO_TRACE)
endforeach()
add_repl_test(definitions-own_function_named_fma
	"n fma(x:bv[8],y:bv[8],z:bv[8]):bv[8] := x + y + z. fma({2}:bv[8], {9}:bv[8], {1}:bv[8]) = {12}:bv[8]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|takes" NO_TRACE)
# called in a product, under a complement, in an argument, by another definition
# and with its type written
add_repl_test(definitions-own_function_named_abs_in_terms
	"n abs(x:sbf):sbf := x'. f(x:sbf):sbf := abs(x). (abs(1:sbf) | abs(abs(1))' & abs(0):sbf) = 0 && f(0:sbf) = 1"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|no arithmetic" NO_TRACE)
add_multiline_repl_test(definitions-own_predicate_named_abs_on_its_own_line
	"%1: T[\r\n].*%2: F[\r\n]"
	STDIN "abs(x:sbf) := x = 0\\nsat abs(0:sbf) && (G o1[t]:sbf = 0)\\nsat abs(1:sbf) && (G o1[t]:sbf = 0)\\nq\\n"
	FAIL_REGEX "rror|gives a value" REQUIRES ltlsynt)
add_raw_repl_test(definitions-own_predicate_named_abs_in_a_file
	"d=$(mktemp -d) && printf 'abs(x:sbf) := o1[0]:sbf = x.\\nabs(1) && (G o2[t]:sbf = 0).\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; r=$?; rm -rf $d; exit $r"
	"o1\\[0\\] := 1" FAIL_REGEX "rror" REQUIRES hostfs ltlsynt)
# in a file a name counts in the lines above the one that states it, too
add_raw_repl_test(definitions-capital_names_stated_below_their_use_in_a_file
	"d=$(mktemp -d) && printf 'G Hot[t]:sbf = 1 && G Gas(o1[t]:sbf) = 0.\\nHot:sbf := out console.\\nGas(x:sbf):sbf := x.\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; r=$?; rm -rf $d; exit $r"
	"Hot\\[0\\] := 1" FAIL_REGEX "rror|unresolved| ot\\[" REQUIRES hostfs)
# stated on a line of its own, for the commands after it
add_multiline_repl_test(definitions-own_function_named_abs_on_its_own_line
	"%1: T[\r\n]"
	STDIN "abs(x:int[8]):int[8] := x + {3}:int[8]\\nn abs({-2}:int[8]) = {1}:int[8]\\nq\\n"
	FAIL_REGEX "%1: F|Error")
# a definition with another number of arguments leaves the builtin as it is
add_repl_test(definitions-own_function_named_abs_of_two_arguments
	"n abs(x:int[8],y:int[8]):int[8] := x + y. abs({-2}:int[8]) = {2}:int[8] && abs({-2}:int[8], {3}:int[8]) = {1}:int[8]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error" NO_TRACE)
# a builtin call that is the whole body of a definition is one, too
add_repl_test(definitions-body_is_a_builtin_test
	"n f(x:f32) := isnan(x). f({1.5}:f32)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|isnan[(].*%|Error" NO_TRACE)
add_repl_test(definitions-body_is_a_builtin_value
	"n f(x:int[8]):int[8] := abs(x). f({-2}:int[8]) = {2}:int[8]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error" NO_TRACE)

# In a constant of type tau a call means the definition as well, wherever that
# stands: in the same file, in the command, earlier on the line or in the session.
# The constant is read from its own text. dim and neg are the controls.
foreach(_name dim neg abs sqrt round bits frombits)
	set(_f "${_name}(x:bv[8]):bv[8] := x + {3}:bv[8]")
	set(_t "definitions-own_function_in_a_constant_${_name}")
	set(_other "{ G o1[t]:bv[8] = ${_name}({2}:bv[8]) && F o1[t]:bv[8] != {5}:bv[8] }:tau != 0")
	add_repl_test(${_t}_in_the_command
		"sat ${_f}. ${_other}" "%1: F[\r\n]" FAIL_REGEX "%1: T|rror|failed|Incompatible" NO_TRACE)
	add_repl_test(${_t}_same_line
		"${_f}. sat ${_other}" "%1: F[\r\n]" FAIL_REGEX "%1: T|rror|failed|Incompatible" NO_TRACE)
	add_multiline_repl_test(${_t}_earlier_line
		"%1: F[\r\n]" STDIN "${_f}\\nsat ${_other}\\nq\\n"
		FAIL_REGEX "%1: T|rror|failed|Incompatible")
	add_raw_repl_test(${_t}_in_a_file
		"d=$(mktemp -d) && printf '${_f}.\\nG o1[t]:tau = { G o2[t]:bv[8] = ${_name}({2}:bv[8]) }:tau.\\n' > $d/s.tau && ${TAU_RUN} --benchmarks false --quit $d/s.tau < /dev/null; r=$?; rm -rf $d; exit $r"
		"o1\\[0\\] := .*o2\\[t\\]:bv\\[8\\] = [{] 5 [}]" FAIL_REGEX "rror|failed|254" REQUIRES hostfs ltlsynt)
	add_multiline_repl_test(${_t}_in_an_update
		"o2\\[1\\] +:= 5[\r\n]"
		STDIN "${_f}\\nrun 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0)\\nG o2[t]:bv[8] = ${_name}({2}:bv[8])\\nF\\nq\\nq\\n"
		FAIL_REGEX "failed to parse|Incompatible|no update was performed" REQUIRES ltlsynt)
endforeach()
# asked before the definition too: the same text means the builtin then
add_multiline_repl_test(definitions-own_function_in_a_constant_asked_before_it
	"%1: F[\r\n].*%2: T[\r\n]"
	STDIN "sat { G o1[t]:int[8] = abs({-2}:int[8]) && F o1[t]:int[8] = {1}:int[8] }:tau != 0\\nabs(x:int[8]):int[8] := x + {3}:int[8]\\nsat { G o1[t]:int[8] = abs({-2}:int[8]) && F o1[t]:int[8] = {1}:int[8] }:tau != 0\\nq\\n"
	FAIL_REGEX "rror|failed")

# The same recurrence as in rounds_with_an_operator.txt, from a file.
add_raw_repl_test(definitions-call_in_a_constant_beside_a_temporal_operator_recurrence_in_a_file
	"d=$(mktemp -d) && printf '%s' \"dim[0](x:sbf) := G o1[t]:sbf = x. dim[n](x:sbf) := dim[n-1](x). (G o2[t]:sbf = 1) && { dim[2](1:sbf) && F o1[t]:sbf = 1 }:tau != 0.\" > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null 2>&1; rm -rf $d"
	"temporal operator always [(]G[)] in indexed rule dim\\[0\\]"
	FAIL_REGEX "o2\\[0\\] :=" REQUIRES hostfs ltlsynt)

# A call in a constant beside a temporal operator is scoped by what its body says,
# wherever the definition stands: in the command, in a file, on the line or before.
foreach(_case
	"predicate|dim(x:sbf) := G o1[t]:sbf = x|dim(1:sbf) && F o1[t]:sbf = 1|dim(1:sbf) && F o1[t]:sbf = 0"
	"predicate_fixed_step|dim(x:sbf) := o1[0]:sbf = x|dim(1:sbf) && G o1[t]:sbf = 1|dim(1:sbf) && G o1[t]:sbf = 0"
	"function|dim(x:sbf):sbf := x'|o1[0]:sbf = dim(0:sbf) && G o1[t]:sbf = 1|o1[0]:sbf = dim(0:sbf) && G o1[t]:sbf = 0"
	"fixpoint|dim[0](x:sbf) := x = 0. dim[n](x:sbf) := dim[n-1](x)|dim(0:sbf) && G o1[t]:sbf = 1|dim(1:sbf) && G o1[t]:sbf = 1"
	"recurrence_function|dim[0](x:sbf):sbf := x. dim[n](x:sbf):sbf := dim[n-1](x)'|o1[0]:sbf = dim[1](0:sbf) && G o1[t]:sbf = 1|o1[0]:sbf = dim[1](0:sbf) && G o1[t]:sbf = 0")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _def)
	list(GET _case 2 _some)
	list(GET _case 3 _none)
	set(_t "definitions-call_in_a_constant_beside_a_temporal_operator_${_name}")
	add_repl_test(${_t}_in_the_command
		"sat ${_def}. { ${_some} }:tau != 0" "%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed" NO_TRACE)
	add_repl_test(${_t}_in_the_command_without_a_program
		"sat ${_def}. { ${_none} }:tau != 0" "%1: F[\r\n]" FAIL_REGEX "%1: T|rror|failed" NO_TRACE)
	add_repl_test(${_t}_same_line
		"${_def}. sat { ${_some} }:tau != 0" "%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed" NO_TRACE)
	add_raw_repl_test(${_t}_in_a_file
		"d=$(mktemp -d) && printf '%s' \"${_def}. (G o2[t]:sbf = 1) && { ${_some} }:tau != 0.\" > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; r=$?; rm -rf $d; exit $r"
		"o2\\[0\\] := 1[\r\n]" FAIL_REGEX "rror|failed" REQUIRES hostfs ltlsynt)
endforeach()
# in an update: the constant is the value of a stream, or the update itself, or the
# specification sets u
add_multiline_repl_test(definitions-call_in_a_constant_value_of_an_update
	"Updated specification.*o1\\[1\\] +:= 0"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0)\\ndim(x:sbf) := G o2[t]:sbf = x. G o3[t]:tau = { dim(1:sbf) && F o2[t]:sbf = 1 }:tau\\nF\\nq\\nq\\n"
	FAIL_REGEX "failed|must be scoped" REQUIRES ltlsynt)
add_multiline_repl_test(definitions-call_in_a_constant_that_is_an_update
	"Updated specification.*o2\\[1\\] +:= 1"
	STDIN "dim(x:sbf) := G o2[t]:sbf = x\\nrun 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0)\\n{ dim(1:sbf) && F o2[t]:sbf = 1 }:tau\\nF\\nq\\nq\\n"
	FAIL_REGEX "failed|must be scoped" REQUIRES ltlsynt)
add_repl_test(definitions-call_in_a_constant_set_as_the_update
	"run 3 steps dim(x:sbf) := G o2[t]:sbf = x. u[0] = { dim(1:sbf) && F o2[t]:sbf = 1 }:tau && G o1[t]:sbf = 0"
	"Updated specification.*o2\\[1\\] +:= 1" FAIL_REGEX "failed|must be scoped" NO_TRACE REQUIRES ltlsynt)
# nested once: a constant in the formula of another
add_repl_test(definitions-call_in_a_constant_two_deep_same_line
	"dim(x:sbf) := G o1[t]:sbf = x. sat { G o3[t]:tau = { dim(1:sbf) && F o1[t]:sbf = 1 }:tau && F o3[t]:tau != 0 }:tau != 0"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed" NO_TRACE)
# a call that brings a bare step has none, there as elsewhere, and an unknown one
add_repl_test(definitions-call_in_a_constant_of_a_bare_step_is_refused
	"sat q(x:sbf) := o1[t]:sbf = x. { q(1:sbf) && F o1[t]:sbf = 0 }:tau != 0"
	"rror|failed|too open|must be scoped" FAIL_REGEX "%1: [TF]" NO_TRACE)
add_repl_test(definitions-call_in_a_constant_of_no_definition_is_refused
	"sat { zz(1:sbf) && F o1[t]:sbf = 0 }:tau != 0"
	"rror|failed|must be scoped" FAIL_REGEX "%1: [TF]" NO_TRACE)

# A definition that states no types is kept without them. A constant that calls it
# is the constant with the body written out: its streams are those of the command.
foreach(_case "alone|G o1[t] = 0|p()|G o1[t] = 0"
	"beside_true|G o1[t] = 0|p() && T|G o1[t] = 0"
	"two_streams|G o1[t] = o2[t]|p()|G o1[t] = o2[t]"
	"typed_beside_it|G o1[t] = 0|p()|G o1[t]:tau = 0"
	"another_type_beside_it|G o1[t] = 0|p()|G o1[t]:sbf = 0"
	"types_stated|G o1[t]:sbf = 0|p()|G o1[t]:sbf = 0"
	"sometimes|F o1[t] = 0|p() && G o2[t] = 1|(F o1[t] = 0) && G o2[t] = 1")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _body)
	list(GET _case 2 _call)
	list(GET _case 3 _written)
	set(_t "definitions-untyped_body_in_a_constant_${_name}")
	add_repl_test(${_t}
		"p() := ${_body}. valid { ${_call} }:tau = { ${_written} }:tau"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed" NO_TRACE)
	add_repl_test(${_t}_other_order
		"p() := ${_body}. valid { ${_written} }:tau = { ${_call} }:tau"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed" NO_TRACE)
	add_repl_test(${_t}_contained
		"p() := ${_body}. valid { ${_call} && G o3[t]:sbf = 1 }:tau <= { ${_written} }:tau"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed" NO_TRACE)
	add_repl_test(${_t}_not_the_complement
		"p() := ${_body}. sat ({ ${_call} }:tau & { ${_written} }:tau') != 0"
		"%1: F[\r\n]" FAIL_REGEX "%1: T|rror|failed" NO_TRACE)
	add_multiline_repl_test(${_t}_earlier_line
		"%1: T[\r\n]"
		STDIN "p() := ${_body}\\nvalid { ${_call} }:tau = { ${_written} }:tau\\nq\\n"
		FAIL_REGEX "%1: F|rror|failed")
endforeach()
# So where a part of the body states a type, with an input, and with a look-back.
foreach(_case
	"half_typed|(G o1[t]:tau = 0) && (G o2[t] = 1)|(G o1[t]:tau = 0) && (G o2[t]:tau = 1)"
	"half_typed_sbf|(G o1[t]:sbf = 0) && (G o2[t] = 1)|(G o1[t]:sbf = 0) && (G o2[t]:tau = 1)"
	"input|G o1[t] = i1[t]|G o1[t]:tau = i1[t]:tau"
	"look_back|G ([t > 0] -> o1[t] = o1[t-1])|G ([t > 0] -> o1[t]:tau = o1[t-1]:tau)"
	"look_ahead|G o1[t+1] = o1[t]|G o1[t+1]:tau = o1[t]:tau"
	"fixed_step|o1[0] = 1 && (G o2[t]:sbf = 0)|o1[0]:tau = 1 && (G o2[t]:sbf = 0)")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _body)
	list(GET _case 2 _written)
	set(_t "definitions-untyped_part_in_a_constant_${_name}")
	add_repl_test(${_t}
		"p() := ${_body}. sat { p() }:tau = { ${_written} }:tau"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed" NO_TRACE)
	add_repl_test(${_t}_other_order
		"p() := ${_body}. sat { ${_written} }:tau = { p() }:tau"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed" NO_TRACE)
	add_repl_test(${_t}_not_unequal
		"p() := ${_body}. sat { p() }:tau != { ${_written} }:tau"
		"%1: F[\r\n]" FAIL_REGEX "%1: T|rror|failed" NO_TRACE)
endforeach()
# A run compares the value of a stream with the text written out.
foreach(_case "predicate|p() := G o1[t] = 0|p()|G o1[t]:tau = 0"
	"function|k() := 1|G o1[t] = k()|G o1[t]:tau = 1")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _def)
	list(GET _case 2 _call)
	list(GET _case 3 _written)
	add_repl_test(definitions-untyped_body_compared_in_a_run_${_name}
		"${_def}. run 1 step G (o5[t]:tau = { ${_call} }:tau) && G ((o5[t]:tau = { ${_written} }:tau) -> o6[t]:sbf = 1) && G ((o5[t]:tau != { ${_written} }:tau) -> o6[t]:sbf = 0)"
		"o6\\[0\\] := 1[\r\n]" FAIL_REGEX "o6\\[0\\] := 0|rror|failed|closed" NO_TRACE REQUIRES ltlsynt)
endforeach()
# a body that is another formula is another constant
add_repl_test(definitions-untyped_body_in_a_constant_differs
	"p() := G o1[t] = 0. valid { p() }:tau = { G o1[t] = 1 }:tau"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|rror|failed" NO_TRACE)
add_repl_test(definitions-untyped_body_in_a_constant_through_another
	"q() := G o1[t] = 0. p() := q(). valid { p() }:tau = { G o1[t] = 0 }:tau"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed" NO_TRACE)
add_repl_test(definitions-untyped_body_in_a_constant_through_another_step
	"q() := o1[t] = 0. p() := G q(). valid { p() }:tau = { G o1[t] = 0 }:tau"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed" NO_TRACE)
add_multiline_repl_test(definitions-untyped_body_in_a_constant_of_an_update
	"Updated specification.*o1\\[1\\] +:= F"
	STDIN "p() := G o1[t] = 0\\nrun 3 steps G(u[t] = i1[t]) && G(o4[t]:sbf = 0)\\n{ p() }:tau & { G o1[t] = 0 }:tau\\nF\\nq\\nq\\n"
	FAIL_REGEX "failed|no update was performed" REQUIRES ltlsynt)
# a function without arguments has the type its own text gives it, else that of what the
# call stands beside, tau where that has none
foreach(_name k neg_k dim)
	foreach(_case "default|o1[t]|" "sbf|o1[t]:sbf|:sbf" "tau|o1[t]:tau|")
		string(REPLACE "|" ";" _case "${_case}")
		list(GET _case 0 _type)
		list(GET _case 1 _stream)
		list(GET _case 2 _own)
		set(_t "definitions-untyped_function_in_a_constant_${_name}_${_type}")
		add_repl_test(${_t}
			"${_name}()${_own} := 1. sat { G ${_stream} = ${_name}() }:tau != 0"
			"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed|closed" NO_TRACE)
		add_repl_test(${_t}_means_its_body
			"${_name}()${_own} := 1. valid { G ${_stream} = ${_name}() }:tau = { G ${_stream} = 1 }:tau"
			"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed|closed" NO_TRACE)
		add_repl_test(${_t}_and_no_other
			"${_name}()${_own} := 1. sat { G ${_stream} = ${_name}() && F ${_stream} = 0 }:tau != 0"
			"%1: F[\r\n]" FAIL_REGEX "%1: T|rror|failed|closed" NO_TRACE)
	endforeach()
	add_repl_test(definitions-untyped_function_in_a_constant_${_name}_at_step_0_beside_always
		"${_name}() := 1. sat { o1[0] = ${_name}() && (G o2[t]:sbf = 1) }:tau != 0"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed|closed" NO_TRACE)
	add_repl_test(definitions-untyped_function_in_a_constant_${_name}_at_step_0
		"${_name}() := 1. sat { o1[0] = ${_name}() }:tau != 0"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed|closed" NO_TRACE)
endforeach()
# two functions of two types in one constant, and one through another
add_repl_test(definitions-untyped_function_in_a_constant_at_two_types
	"k():sbf := 1. m() := 1. valid { G (o1[t]:sbf = k() && o2[t]:tau = m()) }:tau = { G (o1[t]:sbf = 1 && o2[t]:tau = 1) }:tau"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed|closed" NO_TRACE)
add_repl_test(definitions-untyped_function_in_a_constant_through_another
	"k():sbf := 1. h():sbf := k()'. valid { G o1[t]:sbf = h() }:tau = { G o1[t]:sbf = 0 }:tau"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed|closed" NO_TRACE)
# the comparison with a value of another type is refused inside braces as outside them
foreach(_case "outside|o1[0]:sbf = k()" "inside|{ o1[0]:sbf = k() }:tau != 0")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _question)
	add_repl_test(definitions-function_of_type_tau_beside_sbf_refused_${_name}
		"k():tau := 1. sat ${_question}" "Incompatible type information in k"
		NO_TRACE FAIL_REGEX "%1: ")
endforeach()

# In every place a definition can stand before the call: on the same line, on an
# earlier one, in the command, in a file; for a function and for a predicate;
# with the call alone and within a term or a formula. dim and neg are the controls.
foreach(_name dim neg abs sqrt round bits)
	set(_f "${_name}(x:bv[8]):bv[8] := x + {3}:bv[8]")
	set(_p "${_name}(x:sbf) := x = 0")
	set(_t "definitions-own_name_in_every_place_${_name}")
	add_repl_test(${_t}_function_same_line
		"${_f}. n ${_name}({2}:bv[8])" "%1: [{] 5 [}]:bv" FAIL_REGEX "rror|failed" NO_TRACE)
	add_repl_test(${_t}_function_same_line_in_a_term
		"${_f}. valid T. n ${_name}({2}:bv[8]) + {1}:bv[8]" "%2: [{] 6 [}]:bv" FAIL_REGEX "rror|failed" NO_TRACE)
	add_repl_test(${_t}_function_in_the_command
		"n ${_f}. ${_name}({2}:bv[8])" "%1: [{] 5 [}]:bv" FAIL_REGEX "rror|failed" NO_TRACE)
	add_multiline_repl_test(${_t}_function_earlier_line
		"[[]1[]] ${_name}[(]x.*%1: [{] 5 [}]:bv.*%2: T[\r\n]"
		STDIN "${_f}\\nn ${_name}({2}:bv[8])\\nn ${_name}({2}:bv[8]) = {5}:bv[8]\\nq\\n"
		FAIL_REGEX "rror|failed|%2: F")
	add_repl_test(${_t}_predicate_same_line
		"${_p}. n ${_name}(0:sbf)" "%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed" NO_TRACE)
	add_repl_test(${_t}_predicate_same_line_in_a_formula
		"${_p}. sat ${_name}(1:sbf) || (G o1[t]:sbf = 0) && ${_name}(1:sbf)" "%1: F[\r\n]"
		FAIL_REGEX "%1: T|rror|failed" NO_TRACE REQUIRES ltlsynt)
	add_repl_test(${_t}_predicate_in_the_command
		"n ${_p}. ${_name}(0:sbf) && T" "%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed" NO_TRACE)
	add_multiline_repl_test(${_t}_predicate_earlier_line
		"%1: T[\r\n].*%2: F[\r\n]"
		STDIN "${_p}\\nn ${_name}(0:sbf)\\nn ${_name}(1:sbf) && T\\nq\\n"
		FAIL_REGEX "rror|failed")
	add_raw_repl_test(${_t}_in_a_file
		"d=$(mktemp -d) && printf '${_f}.\\nq(x:bv[8]) := G o1[t]:bv[8] = ${_name}(x).\\nq({2}:bv[8]).\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; r=$?; rm -rf $d; exit $r"
		"o1\\[0\\] := 5[\r\n]" FAIL_REGEX "rror" REQUIRES hostfs ltlsynt)
endforeach()

# A function whose name starts like an operator is called in a term too, where it
# is defined: `Fun(1) = 0` is no `F un(1) = 0`. dim is the control.
foreach(_name dim Fun Gun Hash Op False Since Until alwaysOn onceMore)
	set(_f "${_name}(x:sbf):sbf := x'")
	set(_t "definitions-name_like_an_operator_${_name}")
	add_repl_test(${_t}_same_line
		"${_f}. sat ${_name}(1:sbf) = 0 && !(${_name}(0:sbf) = 0)" "%1: T[\r\n]" FAIL_REGEX "%1: F|rror" NO_TRACE)
	add_multiline_repl_test(${_t}_earlier_line
		"%1: T[\r\n].*%2: 1"
		STDIN "${_f}\\nn ${_name}(1:sbf) = 0\\nn ${_name}(0:sbf)\\nq\\n" FAIL_REGEX "%1: F|rror")
	add_repl_test(${_t}_in_the_command
		"sat ${_f}. G o1[t]:sbf = ${_name}(0:sbf) && F o1[t]:sbf = 0" "%1: F[\r\n]" FAIL_REGEX "%1: T|rror" NO_TRACE)
	add_repl_test(${_t}_recurrence
		"${_name}[0](x:sbf):sbf := x. ${_name}[n](x:sbf):sbf := ${_name}[n-1](x)'. n ${_name}[1](0:sbf) = 1"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|rror" NO_TRACE)
endforeach()

# As a call of any name finds a definition typed later, so does one of a name that
# a builtin has: the definition that calls it is read again. dim and neg, names of no
# builtin, are the controls.
foreach(_case "dim|bv[8]|2|3|5" "neg|bv[8]|2|3|5" "abs|int[8]|-2|3|1"
	"sqrt|f32|4.0|1.0|5.0" "round|f32|2.5|1.0|3.5")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _t)
	list(GET _case 2 _at)
	list(GET _case 3 _plus)
	list(GET _case 4 _value)
	add_multiline_repl_test(definitions-call_typed_before_the_definition_${_name}
		"%1: [{] ${_value} [}]:.*%2: [{] ${_at} [}]:"
		STDIN "f(x:${_t}):${_t} := ${_name}(x)\\n${_name}(x:${_t}):${_t} := x + {${_plus}}:${_t}\\nn f({${_at}}:${_t})\\n${_name}(x:${_t}):${_t} := x\\nn f({${_at}}:${_t})\\nq\\n"
		FAIL_REGEX "rror|failed|does not call it")
endforeach()
# It is read again in the modes it was typed in. 2^24 + 1 lies halfway between two
# floats and is 2^24 + 2 when rounded up, 2^24 when rounded to even; 8 + 8 is 16 in
# the five bits of `overflow off` and 0 in four. (An answer given before keeps its number.)
add_multiline_repl_test(definitions-read_again_in_its_rounding
	"%1: [{] 16777218[.]0 [}]:f32.*%1: [{] 16777218[.]0 [}]:f32"
	STDIN "rounding up\\nf(x:f32):f32 := round(x + {16777216.0}:f32)\\nrounding even\\nn f({1.0}:f32)\\nround(x:f32):f32 := x\\nn f({1.0}:f32)\\nq\\n"
	FAIL_REGEX "%2:|rror|failed|does not call it" REQUIRES bv)
add_multiline_repl_test(definitions-read_again_in_its_overflow
	"%1: T[\r\n].*%1: T[\r\n]"
	STDIN "overflow off\\np(x:bv[4]) := x + x = {16}:bv[5] && sqrt({1.0}:f32) = {1.0}:f32\\noverflow on\\nvalid p({8}:bv[4])\\nsqrt(x:f32):f32 := x\\nvalid p({8}:bv[4])\\nq\\n"
	FAIL_REGEX "%2:|rror|failed|does not call it" REQUIRES bv)
add_multiline_repl_test(definitions-read_again_with_its_names
	"%1: T[\r\n].*%1: T[\r\n]"
	STDIN "set charvar off\\np(foo:sbf) := foo = 0 && sqrt({1.0}:f32) = {1.0}:f32\\nset charvar on\\nvalid p(0:sbf)\\nsqrt(x:f32):f32 := x\\nvalid p(0:sbf)\\nq\\n"
	FAIL_REGEX "%2:|rror|failed|does not call it" REQUIRES bv)
# where the builtin does not take the type the earlier definition is refused, with
# the reason; typed after the user's own it is accepted
add_multiline_repl_test(definitions-call_typed_before_that_no_builtin_takes
	"sqrt takes floating-point values.*%1: [{] 5 [}]:bv\\[8\\]"
	STDIN "f(x:bv[8]):bv[8] := sqrt(x)\\nsqrt(x:bv[8]):bv[8] := x + {3}:bv[8]\\nf(x:bv[8]):bv[8] := sqrt(x)\\nn f({2}:bv[8])\\nq\\n"
	NO_FAIL_REGEX)
# In a constant of the earlier definition too, at depth one and two. (A constant that
# calls a function no builtin has the name of is refused until that is defined.)
foreach(_case "one|{ G o1[t]:int[8] = abs({-2}:int[8]) }:tau|{ G o1[t]:int[8] = AT }:tau"
	"two|{ G o2[t] = { G o1[t]:int[8] = abs({-2}:int[8]) }:tau }:tau|{ G o2[t] = { G o1[t]:int[8] = AT }:tau }:tau")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _depth)
	list(GET _case 1 _body)
	list(GET _case 2 _value)
	string(REPLACE "AT" "{2}:int[8]" _builtin "${_value}")
	string(REPLACE "AT" "{-2}:int[8]" _own "${_value}")
	add_multiline_repl_test(definitions-call_in_a_constant_typed_before_depth_${_depth}
		"%1: T[\r\n].*%2: F[\r\n].*%3: T[\r\n]"
		STDIN "g():tau := ${_body}\\nvalid g() = ${_builtin}\\nabs(x:int[8]):int[8] := x\\nvalid g() = ${_builtin}\\nvalid g() = ${_own}\\nq\\n"
		FAIL_REGEX "rror|failed|does not call it")
endforeach()
# and of a name that starts like an operator, which a term reads as that operator
foreach(_name dim Fun alwaysOn)
	add_multiline_repl_test(definitions-call_typed_before_like_an_operator_${_name}
		"%1: T[\r\n].*%2: F[\r\n]"
		STDIN "p(x:sbf) := ${_name}(x) = 0\\n${_name}(x:sbf):sbf := x\\nn p(0:sbf)\\n${_name}(x:sbf):sbf := x'\\nn p(0:sbf)\\nq\\n"
		FAIL_REGEX "rror|failed|does not call it")
endforeach()
# the builtin is meant until then
add_multiline_repl_test(definitions-builtin_until_the_name_is_defined
	"%1: [{] 2 [}]:int\\[8\\].*%2: [{] 1 [}]:int\\[8\\]"
	STDIN "f(x:int[8]):int[8] := abs(x)\\nn f({-2}:int[8])\\nabs(x:int[8]):int[8] := x + {3}:int[8]\\nn f({-2}:int[8])\\nq\\n"
	FAIL_REGEX "rror|failed|does not call it")
# An order in a body without types is the order of the type the constant gives it:
# of the numbers in bv[2] and int[4], `a & b' = 0` in sbf.
function(untyped_order_test name body values verdict)
	if(verdict STREQUAL T)
		set(_other F)
	else()
		set(_other T)
	endif()
	add_repl_test(definitions-untyped_order_in_a_constant_${name}
		"p() := ${body}. sat { p() && ${values} }:tau != 0"
		"%1: ${verdict}[\r\n]"
		FAIL_REGEX "%1: ${_other}|rror|failed|closed|invalid" NO_TRACE
		REQUIRES bv)
endfunction()
set(_1_2 "o1[0]:bv[2] = {1}:bv[2] && o2[0]:bv[2] = {2}:bv[2]")
set(_2_1 "o1[0]:bv[2] = {2}:bv[2] && o2[0]:bv[2] = {1}:bv[2]")
set(_2_2 "o1[0]:bv[2] = {2}:bv[2] && o2[0]:bv[2] = {2}:bv[2]")
untyped_order_test(less_or_equal "G o1[t] <= o2[t]" "${_1_2}" T)
untyped_order_test(less_or_equal_broken "G o1[t] <= o2[t]" "${_2_1}" F)
untyped_order_test(less "G o1[t] < o2[t]" "${_1_2}" T)
untyped_order_test(less_than_itself "G o1[t] < o2[t]" "${_2_2}" F)
untyped_order_test(greater "G o1[t] > o2[t]" "${_2_1}" T)
untyped_order_test(greater_broken "G o1[t] > o2[t]" "${_1_2}" F)
untyped_order_test(greater_or_equal "G o1[t] >= o2[t]" "${_2_1}" T)
untyped_order_test(greater_or_equal_broken "G o1[t] >= o2[t]" "${_1_2}" F)
untyped_order_test(negated "G !(o1[t] <= o2[t])" "${_2_1}" T)
untyped_order_test(negated_broken "G !(o1[t] <= o2[t])" "${_1_2}" F)
untyped_order_test(interval "G {1} <= o1[t] <= {2}" "${_2_1}" T)
untyped_order_test(interval_broken "G {1} <= o1[t] <= {2}"
	"o1[0]:bv[2] = {3}:bv[2]" F)
untyped_order_test(ahead "G o1[t+1] <= o2[t]"
	"o1[1]:bv[2] = {1}:bv[2] && o2[0]:bv[2] = {2}:bv[2]" T)
untyped_order_test(ahead_broken "G o1[t+1] <= o2[t]"
	"o1[1]:bv[2] = {2}:bv[2] && o2[0]:bv[2] = {1}:bv[2]" F)
untyped_order_test(back "G ([t > 0] -> o1[t-1] <= o2[t])"
	"o1[0]:bv[2] = {1}:bv[2] && o2[1]:bv[2] = {2}:bv[2]" T)
untyped_order_test(back_broken "G ([t > 0] -> o1[t-1] <= o2[t])"
	"o1[0]:bv[2] = {2}:bv[2] && o2[1]:bv[2] = {1}:bv[2]" F)
untyped_order_test(signed "G o1[t] >= 0" "o1[0]:int[4] = {1}:int[4]" T)
untyped_order_test(signed_broken "G o1[t] >= 0" "o1[0]:int[4] = {-1}:int[4]" F)
untyped_order_test(sets "G o1[t] <= o2[t]" "o1[0]:sbf = 0 && o2[0]:sbf = 1" T)
untyped_order_test(sets_broken "G o1[t] <= o2[t]"
	"o1[0]:sbf = 1 && o2[0]:sbf = 0" F)
untyped_order_test(through_another "G o1[t] <= o2[t]. q() := p()"
	"q() && ${_1_2}" T)
untyped_order_test(beside_a_function "G o1[t] <= o2[t]"
	"${_1_2} && (ex f all x:sbf f(x) = x)" T)
# an index is folded and the order is not
untyped_order_test(indexed "T. r[0]() := T. r[n]() := r[n-1]() && o1[1] <= o2[1]"
	"r[2]() && o1[1]:bv[2] = {1}:bv[2] && o2[1]:bv[2] = {2}:bv[2]" T)
untyped_order_test(indexed_broken
	"T. r[0]() := T. r[n]() := r[n-1]() && o1[1] <= o2[1]"
	"r[2]() && o1[1]:bv[2] = {2}:bv[2] && o2[1]:bv[2] = {1}:bv[2]" F)
add_repl_test(definitions-index_of_a_recurrence_as_a_step_in_a_constant_is_refused
	"r[0]() := T. r[n]() := r[n-1]() && o1[n] <= o2[n]. sat { r[2]() && o1[1]:bv[2] = {1}:bv[2] }:tau != 0"
	"in the brackets of a read or of a time constraint is the time" FAIL_REGEX "%1:"
	NO_TRACE REQUIRES bv)
# a call without an index is the fixed point, whose order waits for the type too
untyped_order_test(fixed_point "T. r[0]() := o1[t] <= o2[t]. r[n]() := r[n-1]()"
	"(G r()) && ${_1_2}" T)
untyped_order_test(fixed_point_broken
	"T. r[0]() := o1[t] <= o2[t]. r[n]() := r[n-1]()" "(G r()) && ${_2_1}" F)
untyped_order_test(fixed_point_signed
	"T. r[0]() := o1[t] >= 0. r[n]() := r[n-1]()"
	"(G r()) && o1[0]:int[4] = {1}:int[4]" T)
untyped_order_test(fixed_point_signed_broken
	"T. r[0]() := o1[t] >= 0. r[n]() := r[n-1]()"
	"(G r()) && o1[0]:int[4] = {-1}:int[4]" F)
# A definition that calls itself ends where the hooks fold its body: `0 = 0` and
# `0 <= 0` are true in every type, and `x ^ x` is 0.
untyped_order_test(ends_by_a_fold
	"h(1) && (G o1[t] <= o2[t]). h(x) := x = 0 || h(0)" "${_1_2}" T)
untyped_order_test(ends_by_a_fold_broken
	"h(1) && (G o1[t] <= o2[t]). h(x) := x = 0 || h(0)" "${_2_1}" F)
untyped_order_test(ends_by_a_fold_of_sets
	"h(1) && (G o1[t] <= o2[t]). h(x) := x = 0 || h(0)"
	"o1[0]:sbf = 0 && o2[0]:sbf = 1" T)
untyped_order_test(ends_by_a_fold_of_an_argument
	"h(1) && (G o1[t] <= o2[t]). h(x) := x = 0 || h(x ^ x)" "${_1_2}" T)
untyped_order_test(ends_by_a_fold_of_an_order
	"h(1) && (G o1[t] <= o2[t]). h(x) := x <= 0 || h(0)" "${_1_2}" T)
# the constant is the one with the body written out, also under an operation
add_repl_test(definitions-untyped_order_in_a_constant_is_its_body
	"p() := G o1[t] <= o2[t]. sat { p() && o1[0]:bv[2] = {1}:bv[2] }:tau = { (G o1[t]:bv[2] <= o2[t]:bv[2]) && o1[0]:bv[2] = {1}:bv[2] }:tau"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed|closed" NO_TRACE REQUIRES bv)
add_repl_test(definitions-untyped_order_in_a_constant_beside_a_complement
	"p() := G o1[t] <= o2[t]. sat ({ p() && ${_1_2} }:tau & { G o3[t]:sbf = 0 }:tau') != 0"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|failed|closed" NO_TRACE REQUIRES bv)
add_repl_test(definitions-untyped_order_in_a_constant_not_outside_it
	"p() := G o1[t] <= o2[t]. sat ({ p() && ${_1_2} }:tau & { (G o1[t]:bv[2] <= o2[t]:bv[2]) && ${_1_2} }:tau') != 0"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|rror|failed|closed" NO_TRACE REQUIRES bv)
# A definition that reads ahead, called in an update, asks its statement from the
# step the update is given at, as the update with the body written out does.
foreach(_case "called|p() := always o2[t]:bv[2] <= o3[t+1]:bv[2]|p()"
	"called_without_types|p() := always o2[t] <= o3[t+1]|p()"
	"beside_a_call|p() := always o4[t]:bv[2] = 0|(always o2[t]:bv[2] <= o3[t+1]:bv[2]) && p()"
	"written|q() := T|(always o2[t]:bv[2] <= o3[t+1]:bv[2])")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _def)
	list(GET _case 2 _body)
	add_multiline_repl_test(definitions-body_ahead_in_an_update_${_name}
		"Updated specification.*o3\\[1\\] *:= (\\{ )?2( \\})?\n"
		STDIN "${_def}\\nrun 3 steps G(u[t] = i1[t] && o2[t]:bv[2] = {1}:bv[2] && o3[t]:bv[2] != 0)\\n(always o3[t]:bv[2] = {2}:bv[2]) && ${_body}\\nF\\nF\\nq\\nq\\nq\\n"
		FAIL_REGEX "no update was performed|no program|rror|Assertion|Aborted"
		REQUIRES bv)
endforeach()
# A definition is expanded in the input. The streams it names agree with
# those in the input, and its constants are chosen there.
foreach(_case
	"signed|p() := (G o1[t] >= 0) && o9[0]:sbf = <:c>:sbf|p() && o1[0]:int[4] = {-1}:int[4]|F"
	"signed_met|p() := (G o1[t] >= 0) && o9[0]:sbf = <:c>:sbf|p() && o1[0]:int[4] = {1}:int[4]|always[^\r\n]*<:c>"
	"order|p() := (G o1[t] <= o2[t]) && o9[0]:sbf = <:c>:sbf|p() && ${_2_1}|F"
	"order_met|p() := (G o1[t] <= o2[t]) && o9[0]:sbf = <:c>:sbf|p() && ${_1_2}|always[^\r\n]*<:c>"
	"typed|p() := (G o1[t]:bv[2] = 0) && o9[0]:sbf = <:c>:sbf|p() && o1[0]:bv[2] = {1}:bv[2]|F"
	"typed_met|p() := (G o1[t]:bv[2] = 0) && o9[0]:sbf = <:c>:sbf|p() && o1[1]:bv[2] = 0|always[^\r\n]*<:c>"
	"ahead|p() := (G o1[t+1]:bv[2] = 0) && o9[0]:sbf = <:c>:sbf|p() && o1[1]:bv[2] = {1}:bv[2]|F"
	"ahead_met|p() := (G o1[t+1]:bv[2] = 0) && o9[0]:sbf = <:c>:sbf|p() && o1[0]:bv[2] = {1}:bv[2]|always[^\r\n]*<:c>"
	"same_stream|p() := o9[0]:sbf = <:c>:sbf|p() && o9[0]:sbf = 1|always[^\r\n]*<:c>"
	"same_stream_met|p() := o9[0]:sbf = <:c>:sbf|p() && o9[0]:sbf = 0|always[^\r\n]*<:c>"
	"argument|p(x) := x = <:c>:sbf|p(o9[0]:sbf) && o9[0]:sbf = 1|always[^\r\n]*<:c>"
	"indexed|p[0](x:sbf) := x = <:c>:sbf. p[n](x:sbf) := p[n-1](x)|p[2](o9[0]:sbf) && o9[0]:sbf = 1|always[^\r\n]*<:c>"
	"indexed_met|p[0](x:sbf) := x = <:c>:sbf. p[n](x:sbf) := p[n-1](x)|p[2](o9[0]:sbf) && o9[0]:sbf = 0|always[^\r\n]*<:c>"
	"through_another|q() := o9[0]:sbf = <:c>:sbf. p() := q()|p() && o9[0]:sbf = 1|always[^\r\n]*<:c>"
	"own_definition|p() := T|q() := o9[0]:sbf = <:c>:sbf. q() && o9[0]:sbf = 1|always[^\r\n]*<:c>"
	"own_beside_a_session_one|p() := G o1[t]:bv[2] = 0|q() := o9[0]:sbf = <:c>:sbf. q() && p() && o1[0]:bv[2] = {1}:bv[2]|F"
	# the input's own p(x) has the call without an index
	"own_beside_a_recurrence|p[0](x:sbf) := x = 1. p[n](x:sbf) := p[n-1](x)|p(x:sbf) := x = 0. p[2](1:sbf) && p(o9[0]:sbf) && o9[0]:sbf = 1|F"
	"own_with_the_constant_beside_a_recurrence|p[0](x:sbf) := x = 1. p[n](x:sbf) := p[n-1](x)|p(x:sbf) := x = <:c>:sbf. p[2](1:sbf) && p(o9[0]:sbf) && o9[0]:sbf = 1|always[^\r\n]*<:c>")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _def)
	list(GET _case 2 _input)
	list(GET _case 3 _value)
	add_multiline_repl_test(definitions-chosen_constant_in_an_input_${_name}
		"o5\\[0\\] := ${_value}"
		STDIN "${_def}.\\nrun 2 steps G(o5[t]:tau = i1[t]:tau && o6[t]:sbf = <:c>:sbf) && <:c>:sbf = 0\\n${_input}\\nF\\nq\\nq\\n"
		FAIL_REGEX "Failed to read step input|rror|Assertion|Aborted"
		REQUIRES bv)
endforeach()
# Inside the nested block choose c = 1. Both blocks are nonempty.
foreach(_case
	"block|p() := o9[0]:sbf = <:c>:sbf|o7[0]:tau = { p() && o9[0]:sbf = 1 }:tau|o7\\[0\\]:tau = [^\r\n]*<:c>:sbf[^\r\n]*"
	"block_negated|p() := o9[0]:sbf = <:c>:sbf|o7[0]:tau = { !p() && o9[0]:sbf = 0 }:tau|o7\\[0\\]:tau = [^\r\n]*<:c>:sbf[^\r\n]*"
	"index_of_its_own|p[0](x:sbf) := x = <:c>:sbf. p[n](x:sbf) := p[n-1](x)|p[0](x:sbf) := x = 1. p[2](o9[0]:sbf) && o9[0]:sbf = 1|o9\\[0\\]:sbf = 1")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _def)
	list(GET _case 2 _input)
	list(GET _case 3 _value)
	add_multiline_repl_test(definitions-chosen_constant_in_an_input_${_name}
		"o5\\[0\\] := always ${_value}[\r\n]"
		STDIN "${_def}.\\nrun 2 steps G(o5[t]:tau = i1[t]:tau && o6[t]:sbf = <:c>:sbf) && <:c>:sbf = 0\\n${_input}\\no8[0]:sbf = 0\\nq\\nq\\n"
		FAIL_REGEX "could not be read|Assertion|Aborted" REQUIRES bv)
endforeach()
