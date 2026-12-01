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
# The normal form keeps the operand of F.
add_repl_test(path_simplification_under_temporal-normalize_keeps_eventually_operand
	"normalize G((o1[t]:sbf = 0 && F(o1[t]:sbf != 0)) || o1[t]:sbf != 0)"
	"%1: always \\(o1\\[t\\]:sbf != 0 \\|\\| F o1\\[t\\]:sbf != 0\\)[\r\n]"
	NO_TRACE FAIL_REGEX "%1: always o1\\[t\\]:sbf != 0[\r\n]" "Error")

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
# well made it T, and the normal form was `always o2[t]:sbf = 0`. (The other
# branch substitutes the witness o1[t] for x under F, a separate issue.)
add_repl_test(path_simplification_under_temporal-boole_split_keeps_eventually
	"normalize G(ex x:sbf ((x = o1[t]:sbf || o2[t]:sbf = 0) && F(x != o1[t]:sbf)))"
	"%1: .*F b1 != o1\\[t\\]:sbf"
	NO_TRACE FAIL_REGEX "%1: always o2\\[t\\]:sbf = 0[\r\n]" "Error")

# Controls: what holds at every step is still replaced.
# No temporal operator.
add_repl_test(path_simplification_under_temporal-no_temporal_operator_simplified
	"normalize (x = 0 && y != 0) || x != 0"
	"%1: x != 0 \\|\\| y != 0[\r\n]" NO_TRACE)
# A fixed step, below F: `o1[0] = 0 && F(o1[0] != 0)` is F.
add_repl_test(path_simplification_under_temporal-fixed_step_simplified_under_eventually
	"normalize G((o1[0]:sbf = 0 && F(o1[0]:sbf != 0)) || o1[0]:sbf != 0)"
	"%1: always o1\\[0\\]:sbf != 0[\r\n]" NO_TRACE)
add_repl_test(path_simplification_under_temporal-fixed_step_conjunction_path_simplified
	"normalize G(o1[0]:sbf = 0 && (o2[t]:sbf = 0 || F(o1[0]:sbf != 0 && o3[t]:sbf = 0)))"
	"%1: always \\(o2\\[t\\]:sbf = 0 && o1\\[0\\]:sbf = 0\\)[\r\n]" NO_TRACE)
add_repl_test(path_simplification_under_temporal-fixed_step_unsat
	"sat G((o1[0]:sbf = 0 && F(o1[0]:sbf != 0)) || o1[0]:sbf != 0) && F(o1[0]:sbf = 0)"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T" "Error" REQUIRES ltlsynt)
# A variable reads no stream.
add_repl_test(path_simplification_under_temporal-variable_simplified_under_eventually
	"normalize G(x = 0 && (o2[t]:sbf = 0 || F(x != 0 && o3[t]:sbf = 0)))"
	"%1: always \\(o2\\[t\\]:sbf = 0 && x = 0\\)[\r\n]" NO_TRACE)
