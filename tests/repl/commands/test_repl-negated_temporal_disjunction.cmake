#
# A formula with a U, R, W, S or T, or with a G or F inside another, keeps
# its temporal layer as written, with its negations in place: !(X || Y) stays
# !(X || Y). The paths of such a
# formula fork only at a disjunction reached through conjunctions and
# disjunctions, so a negated disjunction is one path and is never read as
# the two paths !X and !Y, which would make it !X || !Y. The cases below
# take every reader of those paths through a negated disjunction of two
# temporal formulas: the value of a tau constant, its meet, an update of a
# running specification and the goals the update planner reads off it.
# `T U x` is `F x`, written so that the formula is kept as written.
#

include(add_repl_test)
include(tau_repl_pack)

# With p for o1[t] = 1, !(G F p || F !p) is false on every trace: if a zero
# ever occurs F !p holds, otherwise G F p does. The tau-valued output gets F
# in both spellings; it used to get !G F p || !F !p and !G F p || !(T U !p),
# which the all-ones trace satisfies.
add_multiline_repl_test(negated_temporal_disjunction-tau_output_sometimes
	"o9\\[0\\] *:= F[\r\n]"
	STDIN "run 1 steps always (o9[t]:tau = { !((G F (o1[t]:bv[1] = 1)) || (F !(o1[t]:bv[1] = 1))) }:tau)\\nq\\nq\\n"
	FAIL_REGEX "o9\\[0\\] *:= [^F]|Error" REQUIRES ltlsynt bv)
add_multiline_repl_test(negated_temporal_disjunction-tau_output_until
	"o9\\[0\\] *:= F[\r\n]"
	STDIN "run 1 steps always (o9[t]:tau = { !((G F (o1[t]:bv[1] = 1)) || (T U !(o1[t]:bv[1] = 1))) }:tau)\\nq\\nq\\n"
	FAIL_REGEX "o9\\[0\\] *:= [^F]|Error" REQUIRES ltlsynt bv)
# the decisions of the same formula, which never read its paths
add_repl_test(negated_temporal_disjunction-sat_control
	"sat !((G F (o1[t]:bv[1] = 1)) || (T U !(o1[t]:bv[1] = 1)))"
	": F" FAIL_REGEX ": T|UNKNOWN" REQUIRES ltlsynt bv)
add_repl_test(negated_temporal_disjunction-valid_control
	"valid (G F (o1[t]:bv[1] = 1)) || (T U !(o1[t]:bv[1] = 1))"
	": T" FAIL_REGEX ": F|UNKNOWN" REQUIRES ltlsynt bv)

# A satisfiable negated disjunction stays whole in the constant ...
add_repl_test(negated_temporal_disjunction-constant_kept_whole
	"n { !((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) }:tau"
	"%1: \\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\) \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always|Error" REQUIRES ltlsynt bv)
# ... also beside a conjunct, and as the left side of an implication
add_repl_test(negated_temporal_disjunction-constant_conjunct_kept_whole
	"n { (T U (o1[t]:bv[1] = 1)) && !((G (o2[t]:bv[1] = 1)) || (F (o3[t]:bv[1] = 1))) }:tau"
	"%1: \\{ T U o1\\[t\\]:bv\\[1\\] = 1 && !\\(always o2\\[t\\]:bv\\[1\\] = 1 \\|\\| F o3\\[t\\]:bv\\[1\\] = 1\\) \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always|Error" REQUIRES ltlsynt bv)
add_repl_test(negated_temporal_disjunction-constant_implication_kept_whole
	"n { ((G F (o1[t]:bv[1] = 1)) || (F (o3[t]:bv[1] = 1))) -> (T U (o2[t]:bv[1] = 1)) }:tau"
	"%1: \\{ !\\(always F o1\\[t\\]:bv\\[1\\] = 1 \\|\\| F o3\\[t\\]:bv\\[1\\] = 1\\) \\|\\| T U o2\\[t\\]:bv\\[1\\] = 1 \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always|Error" REQUIRES ltlsynt bv)
# An unsatisfiable one is dropped as a whole: G p || F !p is valid, so only
# the until is left. Its two halves, !G p and !F !p, are each satisfiable.
add_repl_test(negated_temporal_disjunction-constant_unsat_disjunct_dropped
	"n { (T U (o1[t]:bv[1] = 1)) || !((G (o2[t]:bv[1] = 1)) || (F (o2[t]:bv[1] = 0))) }:tau"
	"%1: \\{ T U o1\\[t\\]:bv\\[1\\] = 1 \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*(!always|!F)|Error" REQUIRES ltlsynt bv)
# The meet with G (o1 = 1) is empty: the constant asks for a step with
# o1 != 1. Read as two paths, the path of the until survived the meet.
add_repl_test(negated_temporal_disjunction-constant_meet_is_empty
	"n { !((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) }:tau & { G (o1[t]:bv[1] = 1) }:tau"
	"%1: 0[\r\n]" NO_TRACE FAIL_REGEX "%1: [^\n]*T U|Error" REQUIRES ltlsynt bv)

# An update that is a negated disjunction holds as a whole: o1 is 0 at some
# step and o3 is never 1 again, although the running specification says
# o3[t] = 1. Read as !G (o1 = 1) || !(T U (o3 = 1)), the update was met by
# its first half alone and the run went on with o3 = 1.
add_multiline_repl_test(negated_temporal_disjunction-update_holds_as_a_whole
	"Updated specification[^\n]*!\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\).*o1\\[2\\] *:= 0.*o3\\[2\\] *:= 0.*o3\\[4\\] *:= 0"
	STDIN "run 5 steps always (u[t] = i1[t] && o3[t]:bv[1] = 1).\\nF.\\n!((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "o3\\[[234]\\] *:= 1|!always o1" REQUIRES ltlsynt bv)
# An unsatisfiable one is no update, in the until spelling too.
add_multiline_repl_test(negated_temporal_disjunction-unsat_update_not_applied
	"u\\[1\\] *:= F[\r\n].*the rule was not applied"
	STDIN "run 3 steps always (u[t] = i1[t] && o2[t]:bv[1] = 0).\\nF.\\n!((G F (o1[t]:bv[1] = 1)) || (T U !(o1[t]:bv[1] = 1))).\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Updated specification" REQUIRES ltlsynt bv)
# The update planner reads the sometimes statements of an update as its
# goals. A sometimes below a negation is none: the update !(F (o5 = 0)) &&
# !(T U (o4 = 1)) asks that o5 is never 0 again. The running o5[t] = o5[t-1]
# cannot go on from o5 = 0 with it and gives way. (Every statement starts at
# step 0: [t > 0] covers the read back and, over the whole running body, keeps
# u from step 1 on as before, so the update is read at step 3 and takes effect
# at step 4.) The planner used to offer
# the running specification with the goal F (o5 = 0) instead, and the run
# went on with o5 = 0.
add_multiline_repl_test(negated_temporal_disjunction-update_goal_below_negation
	"Updated specification[^\n]*!F o5\\[t\\]:bv\\[1\\] = 0 && !\\(T U o4\\[t\\]:bv\\[1\\] = 1\\).*o5\\[4\\] *:= 1"
	STDIN "run 5 steps always ([t > 0] -> (u[t] = i1[t] && o5[t]:bv[1] = o5[t-1])) && (G F (o1[t]:bv[1] = 1)).\\nF.\\nF.\\n!(F (o5[t]:bv[1] = 0)) && !(T U (o4[t]:bv[1] = 1)).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Updated specification[^\n]*&& F o5|o5\\[4\\] *:= 0" REQUIRES ltlsynt bv)
# The same candidate, the running specification with the sometimes statements
# of the update, dropped an until of the update: (F (o6 = 1)) &&
# ((o4 = 0) U (o5 = 1)) was applied as the goal F (o6 = 1) alone, and o5
# stayed 0 for ever. The update is now applied as a whole: o5[t] = o5[t-1]
# gives way and o5 becomes 1.
add_multiline_repl_test(negated_temporal_disjunction-update_keeps_its_until
	"Updated specification[^\n]* U o5\\[t\\]:bv\\[1\\] = 1"
	STDIN "run 6 steps always ([t > 0] -> (u[t] = i1[t] && o5[t]:bv[1] = o5[t-1])) && (G F (o1[t]:bv[1] = 1)).\\nF.\\nF.\\n(F (o6[t]:bv[1] = 1)) && ((o4[t]:bv[1] = 0) U (o5[t]:bv[1] = 1)).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Updated specification[^\n]*o5\\[t-1\\]" REQUIRES ltlsynt bv)

# The other operators that keep a temporal layer as written: R, W, S, T,
# and once and historically, which the parser reads as T S x and !(T S !x).
# With p for o1[t] = 1 and Y for the second disjunct, the trace with o1 = 0
# at step 0 and Y true at step 0 satisfies !G p || !Y, the old reading, and
# not !(G p || Y). Y holds there for o2 R o3 and o2 W o3 when o3 stays 1, for
# o2 S o3 when o3 is 1 at step 0, for G (o2 T o3) when o3 stays 1, for
# G once o2 when o2 is 1 at step 0, and for historically o2 when o2 stays 1.
add_repl_test(negated_temporal_disjunction-constant_release_kept_whole
	"n { !((G (o1[t]:bv[1] = 1)) || ((o2[t]:bv[1] = 1) R (o3[t]:bv[1] = 1))) }:tau"
	"%1: \\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| o2\\[t\\]:bv\\[1\\] = 1 R o3\\[t\\]:bv\\[1\\] = 1\\) \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always|Error" REQUIRES ltlsynt bv)
add_repl_test(negated_temporal_disjunction-constant_weak_until_kept_whole
	"n { !((G (o1[t]:bv[1] = 1)) || ((o2[t]:bv[1] = 1) W (o3[t]:bv[1] = 1))) }:tau"
	"%1: \\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| o2\\[t\\]:bv\\[1\\] = 1 W o3\\[t\\]:bv\\[1\\] = 1\\) \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always|Error" REQUIRES ltlsynt bv)
add_repl_test(negated_temporal_disjunction-constant_since_kept_whole
	"n { !((G (o1[t]:bv[1] = 1)) || ((o2[t]:bv[1] = 1) S (o3[t]:bv[1] = 1))) }:tau"
	"%1: \\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| o2\\[t\\]:bv\\[1\\] = 1 S o3\\[t\\]:bv\\[1\\] = 1\\) \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always|Error" REQUIRES ltlsynt bv)
add_repl_test(negated_temporal_disjunction-constant_trigger_kept_whole
	"n { !((G (o1[t]:bv[1] = 1)) || (G ((o2[t]:bv[1] = 1) T (o3[t]:bv[1] = 1)))) }:tau"
	"%1: \\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| always \\(o2\\[t\\]:bv\\[1\\] = 1 T o3\\[t\\]:bv\\[1\\] = 1\\)\\) \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always|Error" REQUIRES ltlsynt bv)
add_repl_test(negated_temporal_disjunction-constant_once_kept_whole
	"n { !((G (o1[t]:bv[1] = 1)) || (G (once (o2[t]:bv[1] = 1)))) }:tau"
	"%1: \\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| always \\(T S o2\\[t\\]:bv\\[1\\] = 1\\)\\) \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always|Error" REQUIRES ltlsynt bv)
add_repl_test(negated_temporal_disjunction-constant_historically_kept_whole
	"n { !((G (o1[t]:bv[1] = 1)) || (historically (o2[t]:bv[1] = 1))) }:tau"
	"%1: \\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| !\\(T S \\(!o2\\[t\\]:bv\\[1\\] = 1\\)\\)\\) \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always|Error" REQUIRES ltlsynt bv)

# A constant keeps <-, <->, ^^ and ? : as written, and their expansions
# negate the disjunction on one side: with q for o3[t] = 1 and r for
# o4[t] = 1, (G p || F q) <-> G r has the path !(G p || F q) && !G r, which
# was read as the two paths !G p && !G r and !F q && !G r. Each expected value
# below was checked against Spot (ltlfilt --equivalent-to), and each old
# value is not equivalent to the formula.
add_repl_test(negated_temporal_disjunction-constant_reverse_implication_kept_whole
	"n { (G (o4[t]:bv[1] = 1)) <- ((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) }:tau"
	"%1: \\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\) \\|\\| always o4\\[t\\]:bv\\[1\\] = 1 \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always o1|Error" REQUIRES ltlsynt bv)
add_repl_test(negated_temporal_disjunction-constant_equivalence_kept_whole
	"n { ((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) <-> (G (o4[t]:bv[1] = 1)) }:tau"
	"%1: \\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\) && !always o4\\[t\\]:bv\\[1\\] = 1 \\|\\| always o4\\[t\\]:bv\\[1\\] = 1 && always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| always o4\\[t\\]:bv\\[1\\] = 1 && T U o3\\[t\\]:bv\\[1\\] = 1 \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always o1|Error" REQUIRES ltlsynt bv)
add_repl_test(negated_temporal_disjunction-constant_exclusive_or_kept_whole
	"n { ((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) ^^ (G (o4[t]:bv[1] = 1)) }:tau"
	"%1: \\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\) && always o4\\[t\\]:bv\\[1\\] = 1 \\|\\| !always o4\\[t\\]:bv\\[1\\] = 1 && always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| !always o4\\[t\\]:bv\\[1\\] = 1 && T U o3\\[t\\]:bv\\[1\\] = 1 \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always o1|Error" REQUIRES ltlsynt bv)
add_repl_test(negated_temporal_disjunction-constant_conditional_kept_whole
	"n { ((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) ? (G (o4[t]:bv[1] = 1)) : (G (o5[t]:bv[1] = 1)) }:tau"
	"%1: \\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\) && always o5\\[t\\]:bv\\[1\\] = 1 \\|\\| always o4\\[t\\]:bv\\[1\\] = 1 && always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| always o4\\[t\\]:bv\\[1\\] = 1 && T U o3\\[t\\]:bv\\[1\\] = 1 \\|\\| always o4\\[t\\]:bv\\[1\\] = 1 && always o5\\[t\\]:bv\\[1\\] = 1 \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always o1|Error" REQUIRES ltlsynt bv)

# The operations of the algebra on such a constant. With N for
# !(G p || F q), the join N | G p and the symmetric difference N ^ G p are
# both N || G p (N implies !G p). The trace with o1 = 0 and o3 = 1 at step 0
# falsifies N || G p, so neither is T, the old value of both. Each prints
# as that formula, or as a term over N and G p, either holding N whole; the
# difference also as G p || !G p && N, its folded form. The
# double complement is N again, not the split !G p || !F q.
add_repl_test(negated_temporal_disjunction-constant_join_kept_whole
	"n { !((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) }:tau | { (G (o1[t]:bv[1] = 1)) }:tau"
	"%1: \\{ (!\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\) \\|\\| always o1\\[t\\]:bv\\[1\\] = 1|[^\n]*\\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\) \\}:tau'?[^\n]*) \\}:tau"
	NO_TRACE FAIL_REGEX "%1: \\{ T \\}|Error" REQUIRES ltlsynt bv)
add_repl_test(negated_temporal_disjunction-constant_symmetric_difference_kept_whole
	"n { !((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) }:tau ^ { (G (o1[t]:bv[1] = 1)) }:tau"
	"%1: \\{ (always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1 && always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| !always o1\\[t\\]:bv\\[1\\] = 1 && !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\)|always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| !always o1\\[t\\]:bv\\[1\\] = 1 && !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\)|[^\n]*\\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\) \\}:tau'?[^\n]*) \\}:tau"
	NO_TRACE FAIL_REGEX "%1: \\{ T \\}|Error" REQUIRES ltlsynt bv)
add_repl_test(negated_temporal_disjunction-constant_double_complement_kept_whole
	"n { !((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) }:tau''"
	"%1: \\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\) \\}:tau"
	NO_TRACE FAIL_REGEX "%1: [^\n]*!always|Error" REQUIRES ltlsynt bv)

# Comparisons: N equals !G p && !F q (De Morgan), and N is below !G p.
# Both used to be F.
add_repl_test(negated_temporal_disjunction-constant_equals_de_morgan
	"n { !((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) }:tau = { !(G (o1[t]:bv[1] = 1)) && !(T U (o3[t]:bv[1] = 1)) }:tau"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F|UNKNOWN|Error" REQUIRES ltlsynt bv)
add_repl_test(negated_temporal_disjunction-constant_below_its_half
	"n { !((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) }:tau <= { !(G (o1[t]:bv[1] = 1)) }:tau"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F|UNKNOWN|Error" REQUIRES ltlsynt bv)

# The value solve gives a variable equal to N is N.
add_repl_test(negated_temporal_disjunction-solve_value_kept_whole
	"solve x:tau = { !((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) }:tau"
	"x := \\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\) \\}:tau"
	NO_TRACE FAIL_REGEX "x := [^\n]*!always|Error" REQUIRES ltlsynt bv)

# The value of a tau output that is a meet or a join with such a
# constant: the meet N & G p is empty (F), the join N | G p is N || G p
# (or printed as a term over N and G p).
# They used to be !F q && G p and T.
add_multiline_repl_test(negated_temporal_disjunction-tau_output_of_a_meet
	"o9\\[0\\] *:= F[\r\n]"
	STDIN "run 1 steps always (o9[t]:tau = ({ !((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) }:tau & { (G (o1[t]:bv[1] = 1)) }:tau))\\nq\\nq\\n"
	FAIL_REGEX "o9\\[0\\] *:= [^F]|Error" REQUIRES ltlsynt bv)
add_multiline_repl_test(negated_temporal_disjunction-tau_output_of_a_join
	"o9\\[0\\] *:= (!\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\) \\|\\| always o1\\[t\\]:bv\\[1\\] = 1|[^\n]*\\{ !\\(always o1\\[t\\]:bv\\[1\\] = 1 \\|\\| T U o3\\[t\\]:bv\\[1\\] = 1\\) \\}:tau'?[^\n]*)"
	STDIN "run 1 steps always (o9[t]:tau = ({ !((G (o1[t]:bv[1] = 1)) || (T U (o3[t]:bv[1] = 1))) }:tau | { (G (o1[t]:bv[1] = 1)) }:tau))\\nq\\nq\\n"
	FAIL_REGEX "o9\\[0\\] *:= T[\r\n]|Error" REQUIRES ltlsynt bv)
