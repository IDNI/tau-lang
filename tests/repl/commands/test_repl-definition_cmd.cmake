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
# hide that no rule fires later.
set(_rec_at_zero "h[n](0) := T. h[0](y) := y = 0")
add_repl_test(definitions-fixed_point_argument_uncovered
	"${_rec_at_zero}. normalize h(1)"
	"no recurrence rule applies to the call past its fixed-offset rules.* giving up. [(]value=h[[]1[]][(]1[)][)]"
	FAIL_REGEX "%[0-9]+: " TIMEOUT 60)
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
