#
# The path simplification replaces each conjunct of a conjunction by T where
# the conjunction holds it, and a Boole split replaces its pivot atom by T in
# one branch and by F in the other. Both values hold at the step the formula
# is read at. A temporal operator reads its operand at other steps, where an
# atom that reads a stream at a relative step (`o1[t]`) can have another
# value, so such an atom is not replaced below one. An atom that reads
# streams at fixed steps only (`o1[0]`), or none, has one value at every step
# and is still replaced there. Each verdict below was checked with Spot on
# the formula with one proposition per atom.
#

include(add_repl_test)
include(tau_repl_pack)

# o1 = 0 at one step k and o1 != 0 at every other step is a model: at k the
# first disjunct holds, since o1 != 0 at k + 1, and the second one elsewhere.
# Replacing the o1[t] = 0 under F by T made the always body `o1[t] != 0`.
add_repl_test(path_simplification_under_temporal-eventually_under_always
	"sat G((o1[t]:sbf = 0 && F(o1[t]:sbf != 0)) || o1[t]:sbf != 0) && F(o1[t]:sbf = 0)"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F" "Error" REQUIRES ltlsynt)
add_repl_test(path_simplification_under_temporal-eventually_under_always_bv
	"sat G((o1[t]:bv[8] = 0 && F(o1[t]:bv[8] != 0)) || o1[t]:bv[8] != 0) && F(o1[t]:bv[8] = 0)"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F" "Error" REQUIRES ltlsynt)
# The normal form keeps the operand of F. The reads are one step back: a
# nested G or F that reads the current step is kept as written before path
# simplification runs (#257), so with `o1[t]` the case would not reach the
# simplification this file tests.
add_repl_test(path_simplification_under_temporal-normalize_keeps_eventually_operand
	"normalize G((o1[t-1]:sbf = 0 && F(o1[t-1]:sbf != 0)) || o1[t-1]:sbf != 0)"
	"%1: always \\(o1\\[t-1\\]:sbf != 0 \\|\\| (o1\\[t-1\\]:sbf = 0 && )?F o1\\[t-1\\]:sbf != 0\\)[\r\n]"
	NO_TRACE FAIL_REGEX "%1: always o1\\[t-1\\]:sbf != 0[\r\n]" "Error")

# An always under an always. Once o1 = 0, o2 = 0 at each later step with
# o1 = 0: o1 = 0 at one step only, with o2 = 0 there and o2 != 0 at every
# other step, is a model.
add_repl_test(path_simplification_under_temporal-always_under_always
	"sat G((o1[t]:sbf = 0 && G(o1[t]:sbf != 0 || o2[t]:sbf = 0)) || o1[t]:sbf != 0) && F(o1[t]:sbf = 0) && G(F(o2[t]:sbf != 0))"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F" "Error" REQUIRES ltlsynt)
# The other way round: once o1 = 0 it stays 0, so it cannot also be nonzero
# infinitely often. Replacing the inner o1[t] = 0 by T dropped the first
# always, and the answer was T.
add_repl_test(path_simplification_under_temporal-always_under_always_unsat
	"sat G((o1[t]:sbf = 0 && G(o1[t]:sbf = 0)) || o1[t]:sbf != 0) && F(o1[t]:sbf = 0) && G(F(o1[t]:sbf != 0))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T" "Error" REQUIRES ltlsynt)

# A conjunction path: the step with o1 = 0 needs o2 = 0 there or o1 != 0
# later. o1 = 0 and then o1 != 0, with o2 != 0 throughout, is a model.
add_repl_test(path_simplification_under_temporal-conjunction_path
	"sat F(o1[t]:sbf = 0 && (o2[t]:sbf = 0 || F(o1[t]:sbf != 0))) && G(o2[t]:sbf != 0)"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F" "Error" REQUIRES ltlsynt)
add_repl_test(path_simplification_under_temporal-normalize_conjunction_path_keeps_eventually
	"normalize G(o1[t]:sbf = 0 && (o2[t]:sbf = 0 || F(o1[t]:sbf != 0)))"
	"%1: always \\(o1\\[t\\]:sbf = 0 && \\(o2\\[t\\]:sbf = 0 \\|\\| F o1\\[t\\]:sbf != 0\\)\\)[\r\n]"
	NO_TRACE FAIL_REGEX "%1: always \\(o2\\[t\\]:sbf = 0 && o1\\[t\\]:sbf = 0\\)[\r\n]" "Error")

# With an input: the system sets o1 to i1 at one step and to i1' at every
# other step.
add_repl_test(path_simplification_under_temporal-realizable_input
	"realizable G((o1[t]:sbf = i1[t]:sbf && F(o1[t]:sbf != i1[t]:sbf)) || o1[t]:sbf != i1[t]:sbf) && F(o1[t]:sbf = i1[t]:sbf)"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F" "Error" REQUIRES ltlsynt)

# The Boole split of anti-prenexing. The block of
# `ex x ((x = o1[t] || o2[t] = 0) && F(x != o1[t]))` splits on x = o1[t],
# which also occurs under F, where o1[t] names a later step. The branch where
# the pivot is false keeps that F conjunct; replacing the atom under F as
# well made it T, and the normal form was `always o2[t]:sbf = 0`. The normal
# form needs no quantifier: where o2 is not 0 the witness is o1 at that step,
# and F asks that o1 changes later; a step back, that is o1[t] != o1[t-1], from
# step 1 on.
add_repl_test(path_simplification_under_temporal-boole_split_keeps_eventually
	"normalize G(ex x:sbf ((x = o1[t]:sbf || o2[t]:sbf = 0) && F(x != o1[t]:sbf)))"
	"%1: always \\(o2\\[t-1\\]:sbf = 0 \\|\\| \\[t < 1\\] \\|\\| F o1\\[t\\]:sbf != o1\\[t-1\\]:sbf\\)[\r\n]"
	NO_TRACE FAIL_REGEX "%1: always o2\\[t\\]:sbf = 0[\r\n]" "Error")
# It says the same as the question, and the normal form without F does not.
add_repl_test(path_simplification_under_temporal-boole_split_means_a_later_change
	"valid (G(ex x:sbf ((x = o1[t]:sbf || o2[t]:sbf = 0) && F(x != o1[t]:sbf)))) <-> (G(o2[t]:sbf = 0 || F(o1[t+1]:sbf != o1[t]:sbf)))"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F" "Error" REQUIRES ltlsynt)
add_repl_test(path_simplification_under_temporal-boole_split_means_more_than_a_zero
	"valid (G(ex x:sbf ((x = o1[t]:sbf || o2[t]:sbf = 0) && F(x != o1[t]:sbf)))) <-> (G(o2[t]:sbf = 0))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T" "Error" REQUIRES ltlsynt)

# Controls: what holds at every step may be replaced. The normal form need not
# do so below a temporal operator, but it means the same.
# No temporal operator.
add_repl_test(path_simplification_under_temporal-no_temporal_operator_simplified
	"normalize (x = 0 && y != 0) || x != 0"
	"%1: x != 0 \\|\\| y != 0[\r\n]" NO_TRACE)
# A fixed step, below F: `o1[0] = 0 && F(o1[0] != 0)` is F.
add_repl_test(path_simplification_under_temporal-fixed_step_simplified_under_eventually
	"normalize G((o1[0]:sbf = 0 && F(o1[0]:sbf != 0)) || o1[0]:sbf != 0). valid (%1) <-> (G(o1[0]:sbf != 0))"
	"%2: T[\r\n]" NO_TRACE FAIL_REGEX "%2: F|UNKNOWN" "Error" REQUIRES ltlsynt)
add_repl_test(path_simplification_under_temporal-fixed_step_conjunction_path_simplified
	"normalize G(o1[0]:sbf = 0 && (o2[t]:sbf = 0 || F(o1[0]:sbf != 0 && o3[t]:sbf = 0))). valid (%1) <-> (G(o1[0]:sbf = 0 && o2[t]:sbf = 0))"
	"%2: T[\r\n]" NO_TRACE FAIL_REGEX "%2: F|UNKNOWN" "Error" REQUIRES ltlsynt)
add_repl_test(path_simplification_under_temporal-fixed_step_unsat
	"sat G((o1[0]:sbf = 0 && F(o1[0]:sbf != 0)) || o1[0]:sbf != 0) && F(o1[0]:sbf = 0)"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T" "Error" REQUIRES ltlsynt)
# A variable reads no stream: `x != 0` under F is false where `x = 0`
# holds, and the F may be dropped or stay. Reads one step back, as above.
add_repl_test(path_simplification_under_temporal-variable_simplified_under_eventually
	"normalize G(x = 0 && (o2[t-1]:sbf = 0 || F(x != 0 && o3[t-1]:sbf = 0)))"
	"%1: always \\((x = 0 && o2\\[t-1\\]:sbf = 0|o2\\[t-1\\]:sbf = 0 && x = 0|x = 0 && \\(o2\\[t-1\\]:sbf = 0 \\|\\| F \\(x != 0 && o3\\[t-1\\]:sbf = 0\\)\\))\\)[\r\n]"
	NO_TRACE)

# These formulas held the old semantic negation `-` (a negated
# realizability verdict) under ex and G, where path simplification once
# rewrote below it. `-` is now the complement of a set of programs, allowed
# only at the top level of a specification (test_repl-semantic_operators),
# so each formula is refused before any simplification.
foreach(_case
	"sat_|sat G(ex x:sbf (o1[0]:sbf = 0 && (o1[0]:sbf != 0 || -(o1[0]:sbf != 0)) && x = 0))"
	"qelim_|qelim G(ex x:sbf (o1[0]:sbf = 0 && (o1[0]:sbf != 0 || -(o1[0]:sbf != 0)) && x = 0))"
	"variable_sat_|sat G(ex y:sbf (x:sbf = 0 && (x:sbf != 0 || -(x:sbf != 0)) && y = 0))"
	"variable_qelim_|qelim G(ex y:sbf (x:sbf = 0 && (x:sbf != 0 || -(x:sbf != 0)) && y = 0))")
	string(FIND "${_case}" "|" _bar)
	string(SUBSTRING "${_case}" 0 ${_bar} _name)
	math(EXPR _from "${_bar} + 1")
	string(SUBSTRING "${_case}" ${_from} -1 _cmd)
	add_repl_test(path_simplification_under_temporal-semantic_complement_${_name}refused
		"${_cmd}"
		"allowed only at the top level of a specification" NO_TRACE NO_FAIL_REGEX)
endforeach()



#
# A reference to a definition (`k()`, `k(y)`). One whose definition is known
# is expanded before the simplification. One that is still there has none
# yet, and the definition may come after the normal form, as a read at the
# current step: `k() := o1[t]`. So a reference counts as such a read, and
# its value is not carried below a temporal operator.
#

# With `k() := o1[t]`, o1 = 0 first and nonzero from then on is a model.
# Replacing the `k() = 0` under F by T made the always body `k() != 0`, and
# the answer for the normal form was F.
add_repl_test(path_simplification_under_temporal-reference_defined_later_sat
	"normalize G((k():sbf = 0 && F(k():sbf != 0)) || k():sbf != 0) && F(o1[t]:sbf = 0). k() := o1[t]:sbf. sat %1"
	"%2: T[\r\n]" NO_TRACE FAIL_REGEX "%2: F" "Error" REQUIRES ltlsynt)
# The disjunct `o1[t-1] = 0` takes the always body off the current step
# (#257 keeps it as written otherwise); `F k() != 0` stays.
add_repl_test(path_simplification_under_temporal-reference_keeps_eventually_operand
	"normalize G((k():sbf = 0 && F(k():sbf != 0)) || k():sbf != 0 || o1[t-1]:sbf = 0) && F(o1[t]:sbf = 0)"
	"%1: always \\(o1\\[t-1\\]:sbf = 0 \\|\\| k\\(\\) != 0(:sbf)? \\|\\| (k\\(\\) = 0(:sbf)? && )?F k\\(\\) != 0(:sbf)?\\) && F o1\\[t\\]:sbf = 0[\r\n]"
	NO_TRACE FAIL_REGEX "%1: always \\(o1\\[t-1\\]:sbf = 0 \\|\\| k\\(\\) != 0(:sbf)?\\) && " "Error")
# The same with a parameter.
add_repl_test(path_simplification_under_temporal-reference_with_parameter_defined_later_sat
	"normalize G((k(<:y>:sbf):sbf = 0 && F(k(<:y>:sbf):sbf != 0)) || k(<:y>:sbf):sbf != 0) && F(o1[t]:sbf = 0). k(y:sbf) := y & o1[t]:sbf. sat %1"
	"%2: T[\r\n]" NO_TRACE FAIL_REGEX "%2: F" "Error" REQUIRES ltlsynt)
# Controls. A definition given before is expanded, and the formula is then one
# about a fixed step, as above.
add_repl_test(path_simplification_under_temporal-reference_defined_before_simplified
	"k() := o1[0]:sbf. normalize G((k():sbf = 0 && F(k():sbf != 0)) || k():sbf != 0). valid (%1) <-> (G(o1[0]:sbf != 0))"
	"%2: T[\r\n]" NO_TRACE FAIL_REGEX "%2: F|UNKNOWN" "Error" REQUIRES ltlsynt)
# No temporal operator: the value of a reference is replaced at its step.
add_repl_test(path_simplification_under_temporal-reference_simplified_at_its_step
	"normalize (k():sbf = 0 && k():sbf != 0) || x = 0"
	"%1: x = 0[\r\n]" NO_TRACE)

# An atom over a fixed step is kept below F too. `o1[0] = 0 && F(o1[0] != 0)`
# is F, which the decision still finds.
add_repl_test(path_simplification_under_temporal-fixed_step_kept_under_eventually
	"normalize G((o1[0]:sbf = 0 && F(o1[0]:sbf != 0)) || o1[0]:sbf != 0)"
	"%1: always \\(o1\\[0\\]:sbf != 0 \\|\\| o1\\[0\\]:sbf = 0 && F o1\\[0\\]:sbf != 0\\)[\r\n]" NO_TRACE)
# Controls. A definition given before is expanded.
add_repl_test(path_simplification_under_temporal-reference_defined_before_expanded
	"k() := o1[0]:sbf. normalize G((k():sbf = 0 && F(k():sbf != 0)) || k():sbf != 0)"
	"%1: always \\(o1\\[0\\]:sbf != 0 \\|\\| o1\\[0\\]:sbf = 0 && F o1\\[0\\]:sbf != 0\\)[\r\n]" NO_TRACE)
