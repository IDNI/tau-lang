# realizable command

include(add_repl_test)

# Over atoms that each test a stream of their own (x = c, x != c, x' = c),
# the abstraction is exact and ltlsynt's verdict needs no data game, whose
# regions grow with every atom: eight response properties took over a minute.
# A verdict alone does not show which route gave it, so the cases that mean
# the abstraction also ask for its line, "(independent propositions)". A
# formula over more than eight stream positions is split into parts, each
# with its own line, so these cases also fail on a part decided by another
# route ("] REALIZABLE (" or "] UNREALIZABLE (" not followed by
# "independent"), and match the numbered verdict at the end of its line.
# Each part must be decided by its own success line: eight and seven lines
# "REALIZABLE (independent propositions)", so that one such line beside
# bare refinement lines "[ltl_aba] REALIZABLE" fails (fifth review). The
# T is the last numbered answer: a later one, such as `%1: F`, fails (sixth
# review).
add_repl_test(realizable_cmd-independent_props-eight_responses_sat
	"sat ((((((((G ((o1[t]:bv[1] = {1}:bv[1]) -> (F (o2[t]:bv[1] = {1}:bv[1])))) && (G ((o3[t]:bv[1] = {1}:bv[1]) -> (F (o4[t]:bv[1] = {1}:bv[1]))))) && (G ((o5[t]:bv[1] = {1}:bv[1]) -> (F (o6[t]:bv[1] = {1}:bv[1]))))) && (G ((o7[t]:bv[1] = {1}:bv[1]) -> (F (o8[t]:bv[1] = {1}:bv[1]))))) && (G ((o9[t]:bv[1] = {1}:bv[1]) -> (F (o10[t]:bv[1] = {1}:bv[1]))))) && (G ((o11[t]:bv[1] = {1}:bv[1]) -> (F (o12[t]:bv[1] = {1}:bv[1]))))) && (G ((o13[t]:bv[1] = {1}:bv[1]) -> (F (o14[t]:bv[1] = {1}:bv[1]))))) && (G ((o15[t]:bv[1] = {1}:bv[1]) -> (F (o16[t]:bv[1] = {1}:bv[1])))))"
	"\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|REALIZABLE \\([^i]|%1: T[\r\n].*%[0-9]+: "
	TIMEOUT 60 REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)
add_repl_test(realizable_cmd-independent_props-seven_requests
	"realizable (((((((G ((i1[t]:bv[1] = {1}:bv[1]) -> (F (o1[t]:bv[1] = {1}:bv[1])))) && (G ((i2[t]:bv[1] = {1}:bv[1]) -> (F (o2[t]:bv[1] = {1}:bv[1]))))) && (G ((i3[t]:bv[1] = {1}:bv[1]) -> (F (o3[t]:bv[1] = {1}:bv[1]))))) && (G ((i4[t]:bv[1] = {1}:bv[1]) -> (F (o4[t]:bv[1] = {1}:bv[1]))))) && (G ((i5[t]:bv[1] = {1}:bv[1]) -> (F (o5[t]:bv[1] = {1}:bv[1]))))) && (G ((i6[t]:bv[1] = {1}:bv[1]) -> (F (o6[t]:bv[1] = {1}:bv[1]))))) && (G ((i7[t]:bv[1] = {1}:bv[1]) -> (F (o7[t]:bv[1] = {1}:bv[1])))))"
	"\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*\\] REALIZABLE \\(independent propositions\\)[^\r\n]*[\r\n].*%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|REALIZABLE \\([^i]|%1: T[\r\n].*%[0-9]+: "
	TIMEOUT 60 REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)
add_repl_test(realizable_cmd-independent_props-unrealizable
	"realizable (G (o1[t]:bv[1] = {1}:bv[1])) && (F (!(o1[t]:bv[1] = {1}:bv[1])))"
	": F" REQUIRES ltlsynt)
# a request the system then stops answering: the abstraction has no
# strategy, and over independent propositions that is the verdict
add_repl_test(realizable_cmd-independent_props-unrealizable_by_abstraction
	"realizable G ((i1[t]:bv[8] = {3}:bv[8]) -> F (o1[t]:bv[8] = {5}:bv[8])) && F (G (o1[t]:bv[8] != {5}:bv[8]))"
	"UNREALIZABLE \\(independent propositions\\).*: F[\r\n]"
	REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)
# two streams in one atom: the data game still decides
add_repl_test(realizable_cmd-independent_props-related_streams_unchanged
	"realizable (G (o1[t]:bv[2] = i1[t]:bv[2])) && (G (F (o1[t]:bv[2] != {0}:bv[2])))"
	"UNREALIZABLE \\(data game\\).*: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|independent propositions"
	REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# An atom is an independent proposition only if its stream can make it true
# and can make it false. These cases took qlt atoms that hold for every point
# (o1[t] != {[0,1]}:qlt, o1[t]' != {1}:qlt, o1[t]' != 0): ltlsynt, which sees
# a free prop, found a strategy whose first move makes the atom false, and the
# abstraction took it. Since a qlt value is one rational (#323), an interval
# under :qlt and the complement of a qlt term are refused, so these formulas
# are refused before any verdict. qlt_point_takes_both_values and the cases
# of the other algebras test the rule where an atom takes both values; no
# algebra has a reachable atom with one truth value left.
foreach(_cmd sat realizable)
	add_repl_test(realizable_cmd-independent_props-qlt_interval_always_differs-${_cmd}
		"${_cmd} !(T S (o1[t]:qlt != {[0,1]}:qlt))"
		"A qlt constant holds one rational" NO_TRACE
		FAIL_REGEX "%[0-9]+:|independent propositions|Assert|Abort|Segmentation|terminate called")
endforeach()
add_repl_test(realizable_cmd-independent_props-qlt_interval_always_differs-historically
	"realizable !(H (o1[t]:qlt != {[0,1]}:qlt))"
	"A qlt constant holds one rational" NO_TRACE
	FAIL_REGEX "%[0-9]+:|independent propositions|Assert|Abort|Segmentation|terminate called")
add_repl_test(realizable_cmd-independent_props-qlt_complement_never_a_point
	"sat !(T S (o1[t]:qlt' != {1}:qlt))"
	"The type :qlt is not a Boolean algebra" NO_TRACE
	FAIL_REGEX "%[0-9]+:|independent propositions|Assert|Abort|Segmentation|terminate called")
add_repl_test(realizable_cmd-independent_props-qlt_complement_never_empty
	"realizable !(T S (o1[t]:qlt' != 0))"
	"The type :qlt is not a Boolean algebra" NO_TRACE
	FAIL_REGEX "%[0-9]+:|independent propositions|Assert|Abort|Segmentation|terminate called")
# under future operators, and beside atoms that are independent propositions
add_repl_test(realizable_cmd-independent_props-qlt_interval_always_differs-until
	"sat (o2[t]:bv[1] = 1) U (!(o1[t]:qlt != {[0,1]}:qlt))"
	"A qlt constant holds one rational" NO_TRACE
	FAIL_REGEX "%[0-9]+:|independent propositions|Assert|Abort|Segmentation|terminate called")
add_repl_test(realizable_cmd-independent_props-qlt_complement_never_a_point-until
	"realizable !(T U (o1[t]:qlt' != {1}:qlt)) && G F (o2[t]:bv[8] = {3}:bv[8])"
	"The type :qlt is not a Boolean algebra" NO_TRACE
	FAIL_REGEX "%[0-9]+:|independent propositions|Assert|Abort|Segmentation|terminate called")
add_repl_test(realizable_cmd-independent_props-qlt_interval_always_differs-beside_requests
	"realizable G ((i1[t]:bv[1] = 1) -> F (o2[t]:bv[1] = 1)) && !(H (o1[t]:qlt != {[0,1]}:qlt))"
	"A qlt constant holds one rational" NO_TRACE
	FAIL_REGEX "%[0-9]+:|independent propositions|Assert|Abort|Segmentation|terminate called")
# with named ends: an interval between two names is refused too
add_repl_test(realizable_cmd-independent_props-qlt_named_open_interval_always_differs
	"sat !(T S (o1[t]:qlt != {(a,b)}:qlt))"
	"A qlt constant holds one rational" NO_TRACE
	FAIL_REGEX "%[0-9]+:|independent propositions|Assert|Abort|Segmentation|terminate called")
add_repl_test(realizable_cmd-independent_props-qlt_named_interval_undecided
	"realizable !(T S (o1[t]:qlt != {[a,b]}:qlt))"
	"A qlt constant holds one rational" NO_TRACE
	FAIL_REGEX "%[0-9]+:|independent propositions|Assert|Abort|Segmentation|terminate called")
# a point is met by one value and missed by another: still decided by the
# abstraction
add_repl_test(realizable_cmd-independent_props-qlt_point_takes_both_values
	"sat !(T S (o1[t]:qlt != {1}:qlt))"
	"\\] REALIZABLE \\(independent propositions\\).*: T[\r\n]"
	REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)
add_repl_test(realizable_cmd-independent_props-qlt_complement_takes_both_values
	"realizable !(T S (o1[t]:qlt' != {(-inf,1) | (1,+inf)}:qlt))"
	"A qlt constant holds one rational, and an infinity is none" NO_TRACE
	FAIL_REGEX "%[0-9]+:|independent propositions|Assert|Abort|Segmentation|terminate called")
# An algebra whose feasibility is assumed instead of checked, as nlang's is,
# proves neither value of its atoms: the data game decides, as before. The
# environment keeps the case away from a real oracle.
add_repl_test(realizable_cmd-independent_props-nlang_assumed_not_proven
	"sat !(T S (o1[t]:nlang != {it rains}:nlang))"
	"\\] REALIZABLE \\(data game\\).*: T[\r\n]" NO_TRACE
	ENV TAU_LTL_FIXPOINT_ROUTE=off TAU_NLANG_PROVIDER= TAU_NLANG_ENDPOINT= TAU_NLANG_MODEL=
		TAU_NLANG_API_KEY= OPENAI_API_KEY= ANTHROPIC_API_KEY= TAU_NLANG_EFFORT=
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|independent propositions"
	REQUIRES ltlsynt)
# The warning that an nlang output atom is taken as feasible belongs to each
# query, not to the process: a second query in the same session says it too.
# Before, it was printed for the first query only.
add_multiline_repl_test(realizable_cmd-nlang_assumption_warned_in_every_query
	"taken as feasible.*: T[\r\n].*taken as feasible.*: T[\r\n]"
	STDIN "realizable G (F (o1[t]:nlang = {the sun is shining}:nlang))\\nrealizable G (F (o2[t]:nlang = {it rains}:nlang))\\nq\\n"
	ENV TAU_NLANG_PROVIDER= TAU_NLANG_ENDPOINT= TAU_NLANG_MODEL=
		TAU_NLANG_API_KEY= OPENAI_API_KEY= ANTHROPIC_API_KEY= TAU_NLANG_EFFORT=
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: F[\r\n]|Assert|Abort"
	REQUIRES ltlsynt)
# control: a single query keeps its warning and its answer
add_multiline_repl_test(realizable_cmd-nlang_assumption_warned_single_query
	"taken as feasible.*: T[\r\n]"
	STDIN "realizable G (F (o1[t]:nlang = {the sun is shining}:nlang))\\nq\\n"
	ENV TAU_NLANG_PROVIDER= TAU_NLANG_ENDPOINT= TAU_NLANG_MODEL=
		TAU_NLANG_API_KEY= OPENAI_API_KEY= ANTHROPIC_API_KEY= TAU_NLANG_EFFORT=
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: F[\r\n]|Assert|Abort"
	REQUIRES ltlsynt)

# the realizable command checks if a Tau specification is realizable and
# prints T or F
add_repl_test(realizable_cmd-t "realizable T" ": T")
add_repl_test(realizable_cmd-f "realizable F" ": F")
add_repl_test(realizable_cmd-formula "realizable <:x> = 0" ": T")

# realizable specs
add_repl_test(realizable_cmd-wff_sat   "realizable <:X> = 0"        ": T")
add_repl_test(realizable_cmd-wff_sat2  "realizable <:X> != 0"       ": T")
add_repl_test(realizable_cmd-disjunct  "realizable <:X> = 0 || <:Y> = 0" ": T")

# unrealizable specs
add_repl_test(realizable_cmd-contradiction "realizable <:X> = 0 && <:X> != 0"  ": F")

# temporal cases: a system can always force one of its own outputs, but
# it cannot force a value onto an input it merely reads
add_repl_test(realizable_cmd-output_eventually "realizable F (o1[t] = 0)"      ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-input_eventually  "realizable F (i1[t] = 0)"      ": F" REQUIRES ltlsynt)
# The self-check turns the growth-triggered sweeps off for its own run only.
add_repl_test(realizable_cmd-self_check_keeps_gc_growth_factor
	"realizable G(F(o1[t]:bv[1] = 1)). get gc-growth-factor"
	"gc-growth-factor: 1\\.5" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-self_check_keeps_set_gc_growth_factor
	"set gc-growth-factor 2.5. realizable G(F(o1[t]:bv[1] = 1)). get gc-growth-factor"
	": T.*gc-growth-factor: 2\\.5" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-nested_temporal   "realizable G (F (o1[t] = 0))"  ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-always_output     "realizable always (o1[t] = 0)" ": T")

# with rec-relation defs
add_repl_test(realizable_cmd-rr_pred "p(X) := X = 0. realizable p(<:c>)" ": T")

# history references
add_repl_test(realizable_cmd-mem_rel  "T.   realizable %-0"  "%1[^:]*: T.*%[0-9]+[^:]*: T")
add_repl_test(realizable_cmd-mem_abs  "T.   realizable %1"   "%1[^:]*: T.*%[0-9]+[^:]*: T")
add_repl_test(realizable_cmd-mem_last "T.   realizable %"    "%1[^:]*: T.*%[0-9]+[^:]*: T")
add_repl_test(realizable_cmd-mem_F    "F.   realizable %"    "%1[^:]*: F.*%[0-9]+[^:]*: F")

# satisfiability: bool
add_repl_test(realizable_cmd-bool-equal_lookback_one_st "realizable (always ([t > 0] -> o1[t-1] = 0)) && (sometimes ([t > 0] && o1[t] = 1 && o1[t-1] = 0))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bool-smaller_lookback_one_st "realizable (always ([t > 0] -> (o1[t] = o1[t-1] && o1[t-1] = 1))) && (sometimes o2[t] = 0)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bool-greater_lookback_one_st "realizable (always ([t > 0] -> o1[t] = o1[t-1])) && (sometimes ([t > 1] && o1[t] != o1[t-2]))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bool-equal_lookback_two_st "realizable (always o1[t] = 0) && (sometimes o1[t] = 0) && (sometimes o1[t] = 1)." ": F")
add_repl_test(realizable_cmd-bool-greater_lookback_two_st_1 "realizable (always (o1[t] = 1 && o2[t] = 1)) && (sometimes ([t > 0] && o1[t-1] = 1)) && (sometimes ([t > 1] && o2[t-2] = 0))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bool-greater_lookback_two_st_2 "realizable (always (o1[t] = 1 && o2[t] = 1)) && (sometimes ([t > 0] && o1[t-1] = 0)) && (sometimes ([t > 1] && o2[t-2] = 1))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bool-smaller_lookback_two_st_1 "realizable (always ([t > 1] -> (o1[t-2] = 0 && o2[t-2] = 0))) && (sometimes o1[t] = 1) && (sometimes ([t > 0] && o1[t-1] = 0))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bool-smaller_lookback_two_st_2 "realizable (always ([t > 1] -> (o1[t-2] = 0 && o2[t-2] = 0))) && (sometimes o1[t] = 0) && (sometimes ([t > 0] && o1[t-1] = 1))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bool-mixed_lookback_two_st_1 "realizable (always ([t > 1] -> o1[t-2] = 1)) && (sometimes ([t > 2] && o1[t-3] = 0)) && (sometimes o1[t] = 1)." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bool-mixed_lookback_two_st_2 "realizable (always ([t > 1] -> o1[t-2] = 1)) && (sometimes ([t > 2] && o1[t-3] = 1)) && (sometimes o1[t] = 0)." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bool-this_stream_is_input_stream "realizable G (this[t] < 1)." ": F")

# satisfiability: sbf
add_repl_test(realizable_cmd-sbf-constant_zero_always_sat "realizable (always o1[t]:sbf = 0)." ": T")
add_repl_test(realizable_cmd-sbf-constant_one_always_sat "realizable (always o1[t]:sbf = 1)." ": T")
add_repl_test(realizable_cmd-sbf-loopback_always_sat "realizable (always ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf))." ": T")
add_repl_test(realizable_cmd-sbf-contradictory_constants_always_unsat "realizable (always o1[t]:sbf = 0) && (always o1[t]:sbf = 1)." ": F")
add_repl_test(realizable_cmd-sbf-constant_zero_sometimes_sat "realizable (sometimes o1[t]:sbf = 0)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-sbf-constant_one_sometimes_sat "realizable (sometimes o1[t]:sbf = 1)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-sbf-always_zero_and_sometimes_zero_sat "realizable (always o1[t]:sbf = 0) && (sometimes o1[t]:sbf = 0)." ": T")
add_repl_test(realizable_cmd-sbf-always_one_conflicts_with_sometimes_zero_unsat "realizable (always o1[t]:sbf = 1) && (sometimes o1[t]:sbf = 0)." ": F")
add_repl_test(realizable_cmd-sbf-loopback_and_constant_always_unsat "realizable (always ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf)) && (always ([t > 0] -> o1[t-1]:sbf = 1)) && (sometimes o1[t]:sbf = 0)." ": F" REQUIRES ltlsynt)

# satisfiability: hsb
add_repl_test(realizable_cmd-hsb-top_always_sat "realizable (always o1[t]:hsb = {top}:hsb)." ": T")
add_repl_test(realizable_cmd-hsb-top_and_bot_always_unsat "realizable (always o1[t]:hsb = {top}:hsb) && (always o1[t]:hsb = {bot}:hsb)." ": F")
add_repl_test(realizable_cmd-hsb-sometimes_top_sat "realizable (sometimes o1[t]:hsb = {top}:hsb)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-hsb-always_top_and_sometimes_top_sat "realizable (always o1[t]:hsb = {top}:hsb) && (sometimes o1[t]:hsb = {top}:hsb)." ": T")
add_repl_test(realizable_cmd-hsb-always_top_conflicts_sometimes_bot_unsat "realizable (always o1[t]:hsb = {top}:hsb) && (sometimes o1[t]:hsb = {bot}:hsb)." ": F")
add_repl_test(realizable_cmd-hsb-loopback_sat "realizable (always ([t > 0] -> o1[t]:hsb = o1[t-1]:hsb))." ": T")

# satisfiability: qint
add_repl_test(realizable_cmd-qint-half_open_interval_sat "realizable (always o1[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-qint-fractional_interval_sat "realizable (always o1[t]:qint = {[1/4, 3/4)}:qint)." ": T")
add_repl_test(realizable_cmd-qint-union_of_intervals_sat "realizable (always o1[t]:qint = {[-1, 0) | [1, 2)}:qint)." ": T")
add_repl_test(realizable_cmd-qint-disjoint_intervals_always_unsat "realizable (always o1[t]:qint = {[0, 1/2)}:qint) && (always o1[t]:qint = {[1/2, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-qint-interval_sometimes_sat "realizable (sometimes o1[t]:qint = {[0, 1)}:qint)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-qint-consistent_always_and_sometimes_sat "realizable (always o1[t]:qint = {[0, 1)}:qint) && (sometimes o1[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-qint-always_half_unit_conflicts_sometimes_different_interval_unsat "realizable (always o1[t]:qint = {[0, 1/2)}:qint) && (sometimes o1[t]:qint = {[1/4, 3/4)}:qint)." ": F")
add_repl_test(realizable_cmd-qint-loopback_constant_sat "realizable (always ([t > 0] -> o1[t]:qint = o1[t-1]:qint))." ": T")

# satisfiability: qlt
add_repl_test(realizable_cmd-qlt-positive_always_sat "realizable (always o1[t]:qlt > {0}:qlt)." ": T")
add_repl_test(realizable_cmd-qlt-constant_equality_sat "realizable (always o1[t]:qlt = {1/2}:qlt)." ": T")
add_repl_test(realizable_cmd-qlt-contradictory_bounds_unsat "realizable (always o1[t]:qlt > {3/4}:qlt) && (always o1[t]:qlt < {1/4}:qlt)." ": F")
add_repl_test(realizable_cmd-qlt-contradictory_equalities_unsat "realizable (always o1[t]:qlt = {1/3}:qlt) && (always o1[t]:qlt = {2/3}:qlt)." ": F")
add_repl_test(realizable_cmd-qlt-open_interval_sat "realizable (always (o1[t]:qlt > {1/4}:qlt && o1[t]:qlt < {3/4}:qlt))." ": T")
add_repl_test(realizable_cmd-qlt-negative_open_interval_sat "realizable (always (o1[t]:qlt > {-1}:qlt && o1[t]:qlt < {0}:qlt))." ": T")
add_repl_test(realizable_cmd-qlt-degenerate_open_interval_unsat "realizable (always (o1[t]:qlt > {1/2}:qlt && o1[t]:qlt < {1/2}:qlt))." ": F")
add_repl_test(realizable_cmd-qlt-sometimes_positive_sat "realizable (sometimes o1[t]:qlt > {0}:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-qlt-always_positive_sometimes_below_one_sat "realizable (always o1[t]:qlt > {0}:qlt) && (sometimes o1[t]:qlt < {1}:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-qlt-always_half_conflicts_sometimes_above_three_quarter_unsat "realizable (always o1[t]:qlt = {1/2}:qlt) && (sometimes o1[t]:qlt > {3/4}:qlt)." ": F")
add_repl_test(realizable_cmd-qlt-strictly_increasing_sat "realizable (always ([t > 0] -> o1[t]:qlt > o1[t-1]:qlt))." ": T")

# qlt shapes a T_3 encoding with one output and one input slot cannot hold,
# decided by the default path. The direction of a stream is its declaration,
# not its first letter.
add_repl_test(realizable_cmd-qlt-fast_path-outputs_named_i_sat "ia:qlt := out console. ib:qlt := out console. realizable F(ia[t]:qlt > {0}:qlt && ib[t]:qlt < {0}:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-qlt-fast_path-input_named_o_unsat "oin:qlt := in console. realizable F(oin[t]:qlt > {0}:qlt)." ": F" REQUIRES ltlsynt)
# A positional atom is not the current value.
add_repl_test(realizable_cmd-qlt-fast_path-positional_atom_sat "realizable (always o1[2]:qlt = {5}:qlt) && F(o1[t]:qlt > {7}:qlt)." ": T" REQUIRES ltlsynt)
# Two input streams, which T_3's single input slot would have conflated.
add_repl_test(realizable_cmd-qlt-fast_path-two_inputs_unsat "realizable F(o1[t]:qlt > {0}:qlt) && G(!(i1[t]:qlt > {0}:qlt && i2[t]:qlt < {0}:qlt))." ": F" REQUIRES ltlsynt)
# A join or a meet of qlt streams is a type error: qlt is no Boolean algebra.
add_repl_test(realizable_cmd-qlt-fast_path-two_stream_join_refused "realizable F((o1[t]:qlt | {9}:qlt) = i1[t]:qlt)." "The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE)
# A type whose witness is past long long (above LLONG_MAX, or between two
# adjacent integers at the top) is judged at that exact witness.
foreach(_alg auto)
	add_repl_test(realizable_cmd-qlt-fast_path-above_llong_max_alg_${_alg}_sat "realizable F(o1[t]:qlt > {9223372036854775807}:qlt)." ": T" ENV TAU_LTL_ALG=${_alg} REQUIRES ltlsynt)
	add_repl_test(realizable_cmd-qlt-fast_path-below_minus_llong_max_alg_${_alg}_sat "realizable F(o1[t]:qlt < {-9223372036854775807}:qlt)." ": T" ENV TAU_LTL_ALG=${_alg} REQUIRES ltlsynt)
	add_repl_test(realizable_cmd-qlt-fast_path-between_top_integers_alg_${_alg}_sat "realizable F(o1[t]:qlt > {9223372036854775806}:qlt && o1[t]:qlt < {9223372036854775807}:qlt)." ": T" ENV TAU_LTL_ALG=${_alg} REQUIRES ltlsynt)
endforeach()

# satisfiability: tau_ba
add_repl_test(realizable_cmd-tau_ba-constant_t_always_sat "realizable (always o1[t] = {T})." ": T")
add_repl_test(realizable_cmd-tau_ba-constant_f_always_sat "realizable (always o1[t] = {F})." ": T")
add_repl_test(realizable_cmd-tau_ba-loopback_always_sat "realizable (always ([t > 0] -> o1[t] = o1[t-1]))." ": T")
add_repl_test(realizable_cmd-tau_ba-t_and_f_conflict_always_unsat "realizable (always o1[t] = {T}) && (always o1[t] = {F})." ": F")
add_repl_test(realizable_cmd-tau_ba-constant_t_sometimes_sat "realizable (sometimes o1[t] = {T})." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-tau_ba-constant_f_sometimes_sat "realizable (sometimes o1[t] = {F})." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-tau_ba-always_t_and_sometimes_t_sat "realizable (always o1[t] = {T}) && (sometimes o1[t] = {T})." ": T")
add_repl_test(realizable_cmd-tau_ba-always_t_conflicts_with_sometimes_f_unsat "realizable (always o1[t] = {T}) && (sometimes o1[t] = {F})." ": F")
add_repl_test(realizable_cmd-tau_ba-multi_output_sat "realizable (always o1[t] = {<:z> = 0}) && (always o2[t] = {<:x> = 0}) && (always o3[t] = {<:y> = 0})." ": T")

# satisfiability: mixed
add_repl_test(realizable_cmd-mixed-simple_always_no_loopback "realizable (always (o1[t]:bv[4] = { 1 } && o2[t] = 1))." ": T")
add_repl_test(realizable_cmd-mixed-simple_always_loopback_in_tau "realizable (always ([t > 1] -> (o1[t]:bv[4] = { 1 } && o2[t-2] = o2[t])))." ": T")
add_repl_test(realizable_cmd-mixed-simple_always_loopback_in_bv "realizable (always ([t > 1] -> (o1[t]:bv[4] = o1[t-2] && o2[t] = 1)))." ": T")
add_repl_test(realizable_cmd-mixed-simple_always_loopback_in_bv_and_tau "realizable (always ([t > 1] -> (o1[t]:bv[4] = o1[t-2] && o2[t] = o2[t])))." ": T")
add_repl_test(realizable_cmd-mixed-simple_always_constant_position "realizable (always o1[0]:bv[4] = { 1 } && o2[0] = 1)." ": T")
# A fixed step under an F that reads no input: realizable answers as sat.
foreach(_fm "F(o1[0]:sbf = 1)" "F(o1[2]:sbf = 1)" "F(o1[0]:sbf = 1 && o1[t]:sbf = 0)")
	string(MAKE_C_IDENTIFIER "${_fm}" _id)
	add_repl_test(realizable_cmd-fixed_step_under_f-sat-${_id} "sat ${_fm}" ": T")
	add_repl_test(realizable_cmd-fixed_step_under_f-${_id} "realizable ${_fm}" ": T")
endforeach()
add_repl_test(realizable_cmd-fixed_step_under_f-unsat
	"realizable F(o1[0]:sbf = 1 && o1[0]:sbf = 0)" ": F")
# A fixed step under F beside a G goes through ltlsynt, and no UNKNOWN
# line precedes the verdict.
add_repl_test(realizable_cmd-fixed_step_under_f-g_contradicts
	"realizable F(o1[2]:sbf = 1) && G(o1[t]:sbf = 0)" ": F"
	FAIL_REGEX "UNKNOWN|Error" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-fixed_step_under_f-g_agrees
	"realizable F(o1[2]:sbf = 1) && G(o1[t]:sbf = 1)" ": T"
	FAIL_REGEX "UNKNOWN|Error" REQUIRES ltlsynt)
# ltlsynt's default construction (lar) needs more acceptance sets than Spot
# allows for this formula, which goes to ltlsynt as written (it has U), and
# exits without a verdict; asked again with acd, ltlsynt decides it. A
# construction asked for with ltl-synth-algo chooses how the verdict is
# found, not the verdict: it is replaced the same way, with a warning. The
# data game decides this formula, and takes from ltlsynt only the game
# arena (synthesize_game), so the warning says the game is that of acd.
set(_overflow "((T U (G (o1[t]:bv[1] = {0}:bv[1]))) || ((G (T U (o1[t]:bv[1] = {1}:bv[1]))) <-> ((T U (o2[t]:bv[1] = {0}:bv[1])) <-> (G (o2[t]:bv[1] = o1[t]:bv[1])))))")
add_repl_test(realizable_cmd-default_construction_overflow
	"realizable ${_overflow}" ": T" FAIL_REGEX "UNKNOWN|Error" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-default_construction_overflow-sat
	"sat ${_overflow}" ": T" FAIL_REGEX "UNKNOWN|Error" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-default_construction_overflow-lar_falls_back
	"set ltl-synth-algo lar. realizable ${_overflow}"
	"with the construction --algo=lar \\(Too many acceptance sets used[^)]*\\), so the game is that of --algo=acd.*%[0-9]+: T"
	FAIL_REGEX "UNKNOWN|internal error|Error" REQUIRES ltlsynt)
# Under a SAT level of ltl-simplification, ltlsynt exits 2 also after a
# verdict, so the exit code does not tell a construction that gave up; what
# ltlsynt wrote on stderr does, as above.
add_repl_test(realizable_cmd-default_construction_overflow-sat_simplification
	"set ltl-simplification bwoa-sat. realizable ${_overflow}" ": T"
	FAIL_REGEX "UNKNOWN|internal error|Error" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-default_construction_overflow-lar_falls_back-sat_simplification
	"set ltl-simplification bwoa-sat. set ltl-synth-algo lar. realizable ${_overflow}"
	"with the construction --algo=lar \\(Too many acceptance sets used[^)]*\\), so the game is that of --algo=acd.*%[0-9]+: T"
	FAIL_REGEX "UNKNOWN|internal error|Error" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-mixed-simple_sometimes_no_loopback "realizable (sometimes (o1[t]:bv[4] = { 0 } || o2[t] = 0))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-mixed-simple_sometimes_loopback_in_tau "realizable (sometimes ([t > 1] && (o1[t]:bv[4] = { 0 } || o2[t-2] = o2[t])))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-mixed-simple_sometimes_loopback_in_bv "realizable (sometimes ([t > 1] && (o1[t]:bv[4] = o1[t-2] || o2[t] = 0)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-mixed-simple_sometimes_loopback_in_bv_and_tau "realizable (sometimes ([t > 1] && (o1[t]:bv[4] = o1[t-2] || o2[t] = o2[t])))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-mixed-mixing_always_and_sometimes_sat "realizable (always (o1[t+1]:bv[4] = o1[t] && o2[t+1] = o2[t])) || (sometimes (o1[t]:bv[4] = { 1 } && o2[t] = 1))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-mixed-mixing_always_and_sometimes_unsat "realizable (always (o1[t]:bv[4] = { 1 } && o2[t] = 1)) && (sometimes ([t > 0] && (o1[t-1]:bv[4] = { 0 } || o2[t-1] = 0)))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-mixed-qlt_and_bool_always_sat "realizable (always (o1[t]:qlt > {0}:qlt && o2[t] = 1))." ": T")
add_repl_test(realizable_cmd-mixed-qlt_and_bool_unsat_from_qlt_contradiction "realizable (always (o1[t]:qlt > {3/4}:qlt && o1[t]:qlt < {1/4}:qlt && o2[t] = 1))." ": F")
add_repl_test(realizable_cmd-mixed-qlt_positive_sometimes_and_bool_sometimes_sat "realizable (sometimes o1[t]:qlt > {0}:qlt) && (sometimes o2[t] = 0)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-mixed-qlt_and_bv_4_always_sat "realizable (always (o1[t]:qlt = {1/2}:qlt && o2[t]:bv[4] = { 1 }))." ": T")
add_repl_test(realizable_cmd-mixed-qlt_contradiction_with_bv_4_unsat "realizable (always o1[t]:qlt > {3/4}:qlt) && (always o1[t]:qlt < {1/4}:qlt) && (always o2[t]:bv[4] = { 1 })." ": F")
add_repl_test(realizable_cmd-mixed-hsb_top_and_bool_always_sat "realizable (always (o1[t]:hsb = {top}:hsb && o2[t] = 1))." ": T")
add_repl_test(realizable_cmd-mixed-hsb_conflict_with_bool_sometimes_unsat "realizable (always o1[t]:hsb = {top}:hsb) && (always o1[t]:hsb = {bot}:hsb) && (sometimes o2[t] = 1)." ": F")
add_repl_test(realizable_cmd-mixed-qint_interval_and_bool_always_sat "realizable (always (o1[t]:qint = {[0, 1)}:qint && o2[t] = 0))." ": T")
add_repl_test(realizable_cmd-mixed-qint_contradiction_with_bool_unsat "realizable (always o1[t]:qint = {[0, 1/2)}:qint) && (always o1[t]:qint = {[1/2, 1)}:qint) && (always o2[t] = 1)." ": F")
add_repl_test(realizable_cmd-mixed-qlt_hsb_and_bv_4_three_streams_sat "realizable (always (o1[t]:qlt = {1/2}:qlt && o2[t]:hsb = {top}:hsb && o3[t]:bv[4] = { 1 }))." ": T")
add_repl_test(realizable_cmd-mixed-qlt_hsb_and_bv_4_qlt_contradiction_unsat "realizable (always o1[t]:qlt > {3/4}:qlt) && (always o1[t]:qlt < {1/4}:qlt) && (always o2[t]:hsb = {top}:hsb) && (always o3[t]:bv[4] = { 1 })." ": F")
add_repl_test(realizable_cmd-mixed-tau_and_sbf_always_sat "realizable (always (o1[t] = 1 && o2[t]:sbf = 1))." ": T")
add_repl_test(realizable_cmd-mixed-sbf_contradiction_with_tau_unsat "realizable (always o2[t]:sbf = 0) && (always o2[t]:sbf = 1) && (always o1[t] = 1)." ": F")
add_repl_test(realizable_cmd-mixed-sbf_and_qint_always_sat "realizable (always (o1[t]:sbf = 1 && o2[t]:qint = {[0, 1)}:qint))." ": T")
add_repl_test(realizable_cmd-mixed-sbf_contradiction_with_qint_unsat "realizable (always o1[t]:sbf = 1) && (sometimes o1[t]:sbf = 0) && (always o2[t]:qint = {[0, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-mixed-sbf_and_hsb_always_sat "realizable (always (o1[t]:sbf = 1 && o2[t]:hsb = {top}:hsb))." ": T")
add_repl_test(realizable_cmd-mixed-sbf_contradiction_with_hsb_unsat "realizable (always o1[t]:sbf = 1) && (sometimes o1[t]:sbf = 0) && (always o2[t]:hsb = {top}:hsb)." ": F")
add_repl_test(realizable_cmd-mixed-sbf_and_bv_4_always_sat "realizable (always (o1[t]:sbf = 1 && o2[t]:bv[4] = { 1 }))." ": T")
add_repl_test(realizable_cmd-mixed-sbf_contradiction_with_bv_unsat "realizable (always o1[t]:sbf = 1) && (sometimes o1[t]:sbf = 0) && (always o2[t]:bv[4] = { 1 })." ": F")
add_repl_test(realizable_cmd-mixed-qint_and_hsb_always_sat "realizable (always (o1[t]:qint = {[0, 1)}:qint && o2[t]:hsb = {top}:hsb))." ": T")
add_repl_test(realizable_cmd-mixed-qint_contradiction_with_hsb_unsat "realizable (always o1[t]:qint = {[0, 1/2)}:qint) && (always o1[t]:qint = {[1/2, 1)}:qint) && (always o2[t]:hsb = {top}:hsb)." ": F")
add_repl_test(realizable_cmd-mixed-qint_and_bv_4_always_sat "realizable (always (o1[t]:qint = {[0, 1)}:qint && o2[t]:bv[4] = { 1 }))." ": T")
add_repl_test(realizable_cmd-mixed-qint_contradiction_with_bv_unsat "realizable (always o1[t]:qint = {[0, 1/2)}:qint) && (always o1[t]:qint = {[1/2, 1)}:qint) && (always o2[t]:bv[4] = { 1 })." ": F")
add_repl_test(realizable_cmd-mixed-hsb_and_bv_4_always_sat "realizable (always (o1[t]:hsb = {top}:hsb && o2[t]:bv[4] = { 1 }))." ": T")
add_repl_test(realizable_cmd-mixed-hsb_contradiction_with_bv_unsat "realizable (always o1[t]:hsb = {top}:hsb) && (always o1[t]:hsb = {bot}:hsb) && (always o2[t]:bv[4] = { 1 })." ": F")
add_repl_test(realizable_cmd-mixed-all_five_bas_independent_constraints_sat "realizable (always (o1[t]:sbf = 1 && o2[t] = 1 && o3[t]:qint = {[0, 1)}:qint && o4[t]:hsb = {top}:hsb && o5[t]:bv[4] = { 1 }))." ": T")
add_repl_test(realizable_cmd-mixed-sbf_contradiction_in_presence_of_all_five_bas_unsat "realizable (always o1[t]:sbf = 1) && (sometimes o1[t]:sbf = 0) && (always o2[t] = 1) && (always o3[t]:qint = {[0, 1)}:qint) && (always o4[t]:hsb = {top}:hsb) && (always o5[t]:bv[4] = { 1 })." ": F")

# satisfiability: bv
add_repl_test(realizable_cmd-bv-equal_lookback_one_st "realizable (always ([t > 0] -> o1[t-1]:bv[16] = { 0 })) && (sometimes ([t > 0] && o1[t]:bv[16] = { 1 } && o1[t-1]:bv[16] = { 0 }))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bv-smaller_lookback_one_st "realizable (always ([t > 0] -> (o1[t]:bv[16] = o1[t-1]:bv[16] && o1[t-1]:bv[16] = { 1 }))) && (sometimes o2[t]:bv[16] = { 0 })." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bv-greater_lookback_one_st "realizable (always ([t > 0] -> o1[t]:bv[16] = o1[t-1]:bv[16])) && (sometimes ([t > 1] && o1[t]:bv[16] != o1[t-2]:bv[16]))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bv-equal_lookback_two_st "realizable (always o1[t]:bv[16] = { 0 }) && (sometimes o1[t]:bv[16] = { 0 }) && (sometimes o1[t]:bv[16] = { 1 })." ": F")
add_repl_test(realizable_cmd-bv-simple_conditional_case "realizable (always (i1[t]:bv[16] = { 1 } ? o1[t]:bv[16] = { 0 } : o1[t]:bv[16] = { 1 }))." ": T")
add_repl_test(realizable_cmd-bv-simple_andreis_test_case "realizable always (((i1[t] + i2[t]) <= ((i1[t] + i2[t]) >> { 3 }:bv[16])) ? o1[t] = (i1[t] + i2[t]) : o1[t] = (i1[t] + i2[t])')." ": T")
add_repl_test(realizable_cmd-bv-greater_lookback_two_st_1 "realizable (always (o1[t]:bv[4] = { 1 } && o2[t]:bv[4] = { 1 })) && (sometimes ([t > 0] && o1[t-1]:bv[4] = { 1 })) && (sometimes ([t > 1] && o2[t-2]:bv[4] = { 0 }))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bv-greater_lookback_two_st_2 "realizable (always (o1[t]:bv[4] = { 1 } && o2[t]:bv[4] = { 1 })) && (sometimes ([t > 0] && o1[t-1]:bv[4] = { 0 })) && (sometimes ([t > 1] && o2[t-2]:bv[4] = { 1 }))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bv-smaller_lookback_two_st_1 "realizable (always ([t > 1] -> (o1[t-2]:bv[4] = { 0 } && o2[t-2]:bv[4] = { 0 }))) && (sometimes o1[t]:bv[4] = { 1 }) && (sometimes ([t > 0] && o1[t-1]:bv[4] = { 0 }))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bv-smaller_lookback_two_st_2 "realizable (always ([t > 1] -> (o1[t-2]:bv[4] = { 0 } && o2[t-2]:bv[4] = { 0 }))) && (sometimes o1[t]:bv[4] = { 0 }) && (sometimes ([t > 0] && o1[t-1]:bv[4] = { 1 }))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bv-mixed_lookback_two_st_1 "realizable (always ([t > 1] -> o1[t-2]:bv[4] = { 1 })) && (sometimes ([t > 2] && o1[t-3]:bv[4] = { 0 })) && (sometimes o1[t]:bv[4] = { 1 })." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bv-mixed_lookback_two_st_2 "realizable (always ([t > 1] -> o1[t-2]:bv[4] = { 1 })) && (sometimes ([t > 2] && o1[t-3]:bv[4] = { 1 })) && (sometimes o1[t]:bv[4] = { 0 })." ": F" REQUIRES ltlsynt)

# satisfiability: bv (cvc5)
add_repl_test(realizable_cmd-bv-cvc5-exists_sat            "realizable all x ex y x + y = { 1 }:bv[4]"      ": T")
add_repl_test(realizable_cmd-bv-cvc5-implicit_exists_unsat "realizable all x x + <:y> = { 1 }:bv[4]"         ": F")
add_repl_test(realizable_cmd-bv-cvc5-positive_unsat        "realizable all x x > { 0 }:bv[4]"               ": F")
add_repl_test(realizable_cmd-bv-cvc5-plus_one_eq_unsat     "realizable all x x + { 1 } = { 1 }:bv[4]"       ": F")
add_repl_test(realizable_cmd-bv-cvc5-plus_one_lt_unsat     "realizable all x x + { 1 } < { 1 }:bv[4]"       ": F")
add_repl_test(realizable_cmd-bv-cvc5-typed_plus_one_lt_unsat "realizable all x x + { 1 }:bv[4] < { 1 }:bv[4]" ": F")

# ltl: benchmarks
add_repl_test(realizable_cmd-ltl_benchmarks-lb_01_request_grant_g_i1_f_o1 "realizable G ((i1[t] = 1) -> F ((o1[t] = 1)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_benchmarks-lb_02_safety_echo_g_o1_i1 "realizable G ((o1[t] = 1) <-> (i1[t] = 1))." ": T")
add_repl_test(realizable_cmd-ltl_benchmarks-lb_03_reactive_response_g_i1_x_o1 "realizable G ([t > 0] -> ((i1[t-1] = 1) -> (o1[t] = 1)))." ": T")
add_repl_test(realizable_cmd-ltl_benchmarks-lb_04_always_grant_impossibility_g_o1_f_o1 "realizable (G ((o1[t] = 1))) && (F ((o1[t] = 0)))." ": F")
add_repl_test(realizable_cmd-ltl_benchmarks-lb_05_fairness_g_wrapped_g_i1_f_o1 "realizable G ((i1[t] = 1) -> (F ((o1[t] = 1))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_benchmarks-lb_06_mutual_exclusion_g_o1_o2 "realizable G (!((o1[t] = 1) && (o2[t] = 1)))." ": T")
add_repl_test(realizable_cmd-ltl_benchmarks-lb_07_arbiter_g_i1_f_o1_g_i2_f_o2_g_o1_o2 "realizable (G ((i1[t] = 1) -> F ((o1[t] = 1)))) && (G ((i2[t] = 1) -> F ((o2[t] = 1)))) && (G (!((o1[t] = 1) && (o2[t] = 1))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_benchmarks-lb_08_weak_until_o1_1_w_i1_1 "realizable ((o1[t] = 1) weak_until (i1[t] = 1))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_benchmarks-lb_09_persistence_f_g_o1 "realizable F (G ((o1[t] = 1)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_benchmarks-lb_10_priority_arbiter_g_i1_o1_o1_i1_i2 "realizable G (((i1[t] = 1) -> (o1[t] = 1))  && ((o1[t] = 1) -> ((i1[t] = 1) || (i2[t] = 1))))." ": T")

# ltl: multi_type_oracle
add_repl_test(realizable_cmd-ltl_multi_type_oracle-mt_01_g_qlt_real_g_sbf_real_real "realizable G ((o1[t]:qlt > {0}:qlt) && (o2[t]:sbf = {X & Y}:sbf))." ": T")
add_repl_test(realizable_cmd-ltl_multi_type_oracle-mt_02_g_qlt_unreal_g_sbf_real_unreal "realizable G ((o1[t]:qlt > {1}:qlt) && (o1[t]:qlt < {0}:qlt) && (o2[t]:sbf = {X & Y}:sbf))." ": F")
add_repl_test(realizable_cmd-ltl_multi_type_oracle-mt_03_g_qlt_f_bv_real "realizable G ((o1[t]:qlt > {0}:qlt) && (o1[t]:qlt < {1}:qlt)) && F ((o2[t]:bv[8] = {181}:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_multi_type_oracle-mt_04_g_qlt_g_sbf_g_bv_all_real_real "realizable (G ((o1[t]:qlt = {1/2}:qlt))) && (G ((o2[t]:sbf = {X | (Y & Z)}:sbf))) && (G ((o3[t]:bv[8] = {240}:bv[8])))." ": T")
add_repl_test(realizable_cmd-ltl_multi_type_oracle-mt_05_g_qlt_g_qint_both_real_real "realizable G ((o1[t]:qlt = {3/4}:qlt)) && G ((o2[t]:qint = {[0,1/2)}:qint))." ": T")
add_repl_test(realizable_cmd-ltl_multi_type_oracle-mt_06_f_qlt_f_sbf_both_reachable_real "realizable F ((o1[t]:qlt = {1/3}:qlt)) && F ((o2[t]:sbf = {X & Y}:sbf))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_multi_type_oracle-mt_07_g_qlt_past_g_sbf_current_real "realizable G ([t > 0] -> ((o1[t]:qlt > {0}:qlt) && (o1[t-1]:qlt >= {0}:qlt))) && G ((o2[t]:sbf = {X & Y}:sbf))." ": T")

# ltl: soundness_regression
add_repl_test(realizable_cmd-ltl_soundness_regression-three_qlt_atoms_in_f_each_individually_feasible "realizable F ((o1[t]:qlt > {0}:qlt) && (o1[t]:qlt < {1}:qlt) && (o1[t]:qlt > {1/2}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_soundness_regression-three_sbf_atoms_in_g_all_mutually_consistent "realizable G ((o1[t]:sbf = {X & Y}:sbf) && (o2[t]:sbf = {X | Y}:sbf) && (o3[t]:sbf = {X & Y & Z}:sbf))." ": T")
add_repl_test(realizable_cmd-ltl_soundness_regression-three_bv_atoms_independent_variables "realizable G ((o1[t]:bv[8] = {181}:bv[8]) && (o2[t]:bv[8] = {240}:bv[8]) && (o3[t]:bv[8] = {15}:bv[8]))." ": T")
add_repl_test(realizable_cmd-ltl_soundness_regression-triple_over_single_qlt_output_unsat "realizable G ((o1[t]:qlt = {1/4}:qlt) && (o1[t]:qlt = {1/2}:qlt) && (o1[t]:qlt = {3/4}:qlt))." ": F")
add_repl_test(realizable_cmd-ltl_soundness_regression-triple_with_output_lookback_real_not_spuriously_blocked "realizable F ( [t > 1] && (o1[t] = 0) && (o1[t-1] = 1) && (o1[t-2] = 0) )." ": T" REQUIRES ltlsynt)

# ltl: many_sorted
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0001_qlt_bv_g_implication_across_types "realizable G (o1[t]:qlt > {1/2}:qlt -> o2[t]:bv[8] = {42}:bv[8])." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0002_qlt_bv_f_conjunction_both_satisfiable_independently "realizable (F (o1[t]:qlt = {2/3}:qlt)) && (F (o2[t]:bv[8] = {181}:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0003_qlt_bv_unreal_contradictory_implication_forces_impossible_bv "realizable G (o1[t]:qlt > {0}:qlt && (o1[t]:qlt > {0}:qlt -> o2[t]:bv[8] = {0}:bv[8] && o2[t]:bv[8] = {255}:bv[8]))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0004_qlt_bv_until_across_types "realizable (o1[t]:qlt > {0}:qlt) until (o2[t]:bv[8] = {15}:bv[8])." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0005_qlt_sbf_g_safety_with_both_types_constrained "realizable G (o1[t]:qlt > {0}:qlt && o1[t]:qlt < {1}:qlt && o2[t]:sbf = {X & Y}:sbf)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0006_qlt_sbf_unreal_qlt_contradiction_poisons_conjunction "realizable G (o1[t]:qlt > {1}:qlt && o1[t]:qlt < {0}:qlt && o2[t]:sbf = {X}:sbf)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0007_qlt_sbf_past_reference_on_qlt_current_sbf "realizable G ([t > 0] -> (o1[t]:qlt > o1[t-1]:qlt && o2[t]:sbf = {X | (Y & Z)}:sbf))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0008_qlt_hsb_g_conjunction_both_realizable "realizable G (o1[t]:qlt = {1/2}:qlt && o2[t]:hsb = {top}:hsb)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0009_qlt_hsb_f_liveness_across_types "realizable (F (o1[t]:qlt > {2/3}:qlt)) && (F (o2[t]:hsb != {bot}:hsb))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0010_qlt_hsb_implication_from_qlt_to_hsb "realizable G (o1[t]:qlt > {0}:qlt -> o2[t]:hsb = {top}:hsb)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0011_qlt_qint_g_both_constant_outputs "realizable G (o1[t]:qlt = {3/4}:qlt && o2[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0012_qlt_qint_temporal_nesting_f_g_across_types "realizable (F (G (o1[t]:qlt > {0}:qlt))) && (F (o2[t]:qint = {[1/4, 3/4)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0013_qlt_qint_unreal_qlt_forces_impossible_range "realizable G (o1[t]:qlt = {1/2}:qlt && o1[t]:qlt = {2/3}:qlt)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0014_qlt_tau_g_safety_with_tau_true "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0015_qlt_tau_unreal_tau_contradiction_via_implication "realizable G (o1[t]:qlt > {0}:qlt && (o1[t]:qlt > {0}:qlt -> o2[t]:tau = {T.}:tau && o2[t]:tau = {F.}:tau))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0016_qlt_tau_f_conjunction_across_types "realizable (F (o1[t]:qlt > {1/2}:qlt)) && (F (o2[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0017_bv_sbf_g_conjunction_both_constant "realizable G (o1[t]:bv[8] = {42}:bv[8] && o2[t]:sbf = {X & Y}:sbf)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0018_bv_sbf_until_bv_holds_until_sbf_achieved "realizable (o1[t]:bv[8] = {181}:bv[8]) until (o2[t]:sbf = {X}:sbf)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0019_bv_sbf_unreal_bv_contradiction_poisons_formula "realizable G (o1[t]:bv[8] = {0}:bv[8] && o1[t]:bv[8] = {255}:bv[8] && o2[t]:sbf = {X}:sbf)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0020_bv_hsb_g_disjunction_across_types "realizable G (o1[t]:bv[8] = {42}:bv[8] || o2[t]:hsb = {top}:hsb)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0021_bv_hsb_f_conjunction "realizable (F (o1[t]:bv[8] = {255}:bv[8])) && (F (o2[t]:hsb = {top}:hsb))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0022_bv_hsb_until_across_types "realizable (o1[t]:bv[8] = {15}:bv[8]) until (o2[t]:hsb != {bot}:hsb)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0023_bv_qint_g_both_constant "realizable G (o1[t]:bv[8] = {181}:bv[8] && o2[t]:qint = {[1/4, 3/4)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0024_bv_qint_unreal_bv_contradicts_itself "realizable G (o1[t]:bv[8] = {42}:bv[8] && o1[t]:bv[8] = {0}:bv[8])." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0025_bv_qint_f_liveness_both_types "realizable (F (o1[t]:bv[8] = {255}:bv[8])) && (F (o2[t]:qint = {[-1, 0) | [1, 2)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0026_bv_tau_g_implication "realizable G (o1[t]:bv[8] = {42}:bv[8] -> o2[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0027_bv_tau_unreal_bv_always_0_implies_tau_true_and_false "realizable G (o1[t]:bv[8] = {0}:bv[8] && (o1[t]:bv[8] = {0}:bv[8] -> o2[t]:tau = {T.}:tau && o2[t]:tau = {F.}:tau))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0028_bv_tau_f_conjunction_across_types "realizable (F (o1[t]:bv[8] = {42}:bv[8])) && (F (o2[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0029_sbf_hsb_g_both_constant "realizable G (o1[t]:sbf = {X & Y}:sbf && o2[t]:hsb = {top}:hsb)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0030_sbf_hsb_f_conjunction "realizable (F (o1[t]:sbf = {X | (Y & Z)}:sbf)) && (F (o2[t]:hsb != {bot}:hsb))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0031_sbf_hsb_unreal_sbf_x_and_not_x_simultaneously "realizable G (o1[t]:sbf = {X}:sbf && o1[t]:sbf = {X}:sbf' && o2[t]:hsb = {top}:hsb)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0032_sbf_qint_g_conjunction "realizable G (o1[t]:sbf = {X}:sbf && o2[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0033_sbf_qint_until_across_types "realizable (o1[t]:sbf = {X & Y}:sbf) until (o2[t]:qint = {[1/4, 3/4)}:qint)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0034_sbf_qint_unreal_forced_sbf_negation_contradiction "realizable G (o1[t]:sbf = {X}:sbf && o1[t]:sbf = {X}:sbf' && o2[t]:qint = {[0, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0035_sbf_tau_g_both_constant "realizable G (o1[t]:sbf = {X | (Y & Z)}:sbf && o2[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0036_sbf_tau_f_liveness "realizable (F (o1[t]:sbf = {X ^ Y}:sbf)) && (F (o2[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0037_sbf_tau_unreal_tau_forced_t_and_f "realizable G (o1[t]:sbf = {X}:sbf && (o1[t]:sbf = {X}:sbf -> o2[t]:tau = {T.}:tau && o2[t]:tau = {F.}:tau))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0038_hsb_qint_f_both_types "realizable (F (o1[t]:hsb = {top}:hsb)) && (F (o2[t]:qint = {[0, 1)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0039_hsb_qint_g_conjunction "realizable G (o1[t]:hsb = {top}:hsb && o2[t]:qint = {[1/4, 3/4)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0040_hsb_qint_until_across_types "realizable (o1[t]:hsb != {bot}:hsb) until (o2[t]:qint = {[-1, 0) | [1, 2)}:qint)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0041_hsb_tau_g_conjunction "realizable G (o1[t]:hsb = {top}:hsb && o2[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0042_hsb_tau_f_liveness "realizable (F (o1[t]:hsb != {bot}:hsb)) && (F (o2[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0043_hsb_tau_implication_from_hsb_to_tau "realizable G (o1[t]:hsb = {top}:hsb -> o2[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0044_qint_tau_g_conjunction "realizable G (o1[t]:qint = {[0, 1)}:qint && o2[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0045_qint_tau_f_liveness_both "realizable (F (o1[t]:qint = {[1/4, 3/4)}:qint)) && (F (o2[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0046_qint_tau_unreal_qint_identity_contradiction "realizable G (o1[t]:qint = {[0, 1)}:qint && !(o1[t]:qint = {[0, 1)}:qint) && o2[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0047_qlt_bv_g_f_liveness_on_both_types_alternating "realizable G (F (o1[t]:qlt > {1/2}:qlt && o2[t]:bv[8] = {42}:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0048_sbf_bv_until_across_types "realizable (o1[t]:sbf = {X}:sbf) until (o2[t]:bv[8] != {0}:bv[8])." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0049_qlt_sbf_input_output_with_mixed_types "realizable G ((i1[t]:qlt > {0}:qlt -> o1[t]:sbf = {X & Y}:sbf) && (i1[t]:qlt <= {0}:qlt -> o1[t]:sbf = {X | (Y & Z)}:sbf))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0050_qlt_bv_unreal_bv_stuck_at_contradictory_values "realizable G ([t > 0] -> (o1[t]:qlt > o1[t-1]:qlt && o2[t]:bv[8] = {42}:bv[8] && o2[t]:bv[8] = {0}:bv[8]))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0051_qlt_bv_sbf_g_safety_three_outputs "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X & Y}:sbf)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0052_qlt_bv_sbf_implication_chain_across_types "realizable G ((o1[t]:qlt > {1/2}:qlt -> o2[t]:bv[8] = {255}:bv[8]) && (o2[t]:bv[8] = {255}:bv[8] -> o3[t]:sbf = {X}:sbf))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0053_qlt_bv_sbf_unreal_qlt_forces_bv_contradiction "realizable G (o1[t]:qlt > {0}:qlt && (o1[t]:qlt > {0}:qlt -> o2[t]:bv[8] = {0}:bv[8] && o2[t]:bv[8] = {255}:bv[8]) && o3[t]:sbf = {X}:sbf)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0054_qlt_bv_sbf_f_liveness_three_types "realizable (F (o1[t]:qlt = {2/3}:qlt)) && (F (o2[t]:bv[8] = {181}:bv[8])) && (F (o3[t]:sbf = {X | (Y & Z)}:sbf))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0055_qlt_bv_sbf_until_on_qlt_with_g_on_bv_sbf "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (G (o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X ^ Y}:sbf))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0056_qlt_bv_sbf_g_f_on_all_three_types "realizable G (F (o1[t]:qlt > {1/2}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0057_qlt_bv_sbf_unreal_g_constant_then_f_different "realizable (G (o1[t]:qlt = {0}:qlt)) && (F (o1[t]:qlt = {1}:qlt))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0058_qlt_bv_sbf_past_reference_mixed "realizable G ([t > 0] -> (o1[t]:qlt > o1[t-1]:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X & Y}:sbf))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0059_qlt_bv_hsb_g_safety_three_outputs "realizable G (o1[t]:qlt = {1/2}:qlt && o2[t]:bv[8] = {240}:bv[8] && o3[t]:hsb = {top}:hsb)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0060_qlt_bv_hsb_f_liveness_three_types "realizable (F (o1[t]:qlt > {2/3}:qlt)) && (F (o2[t]:bv[8] = {255}:bv[8])) && (F (o3[t]:hsb != {bot}:hsb))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0061_qlt_bv_hsb_unreal_bv_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o2[t]:bv[8] = {0}:bv[8] && o3[t]:hsb = {top}:hsb)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0062_qlt_bv_hsb_implication_from_qlt_to_bv_with_hsb "realizable G (o3[t]:hsb = {top}:hsb && (o1[t]:qlt > {1/2}:qlt -> o2[t]:bv[8] = {255}:bv[8]))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0063_qlt_bv_hsb_until_on_qlt_f_on_bv_hsb "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (F (o2[t]:bv[8] = {181}:bv[8])) && (F (o3[t]:hsb = {top}:hsb))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0064_qlt_bv_hsb_past_reference_on_qlt_g_on_bv_hsb "realizable G ([t > 0] -> (o1[t]:qlt > o1[t-1]:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:hsb = {top}:hsb))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0065_qlt_bv_hsb_unreal_qlt_always_positive_but_f_requires_negative "realizable (G (o1[t]:qlt > {0}:qlt)) && (F (o1[t]:qlt < {0}:qlt))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0066_qlt_bv_qint_g_safety_three_types "realizable G (o1[t]:qlt = {3/4}:qlt && o2[t]:bv[8] = {15}:bv[8] && o3[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0067_qlt_bv_qint_f_liveness_three_types "realizable (F (o1[t]:qlt = {1/2}:qlt)) && (F (o2[t]:bv[8] = {42}:bv[8])) && (F (o3[t]:qint = {[1/4, 3/4)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0068_qlt_bv_qint_unreal_qlt_contradiction "realizable G (o1[t]:qlt = {1/2}:qlt && o1[t]:qlt = {2/3}:qlt && o2[t]:bv[8] = {42}:bv[8])." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0069_qlt_bv_qint_implication_chain_across_three_types "realizable G ((o1[t]:qlt > {0}:qlt -> o2[t]:bv[8] = {255}:bv[8]) && (o2[t]:bv[8] = {255}:bv[8] -> o3[t]:qint = {[0, 1)}:qint))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0070_qlt_bv_qint_until_on_bv_with_g_on_qlt_qint "realizable (G (o1[t]:qlt > {0}:qlt && o1[t]:qlt < {1}:qlt)) && ((o2[t]:bv[8] = {42}:bv[8]) until (o2[t]:bv[8] = {255}:bv[8])) && (F (o3[t]:qint = {[1/4, 3/4)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0071_qlt_bv_qint_past_reference_with_three_types "realizable G ([t > 0] -> (o1[t]:qlt > o1[t-1]:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:qint = {[-1, 0) | [1, 2)}:qint))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0072_qlt_bv_tau_g_safety_three_types "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0073_qlt_bv_tau_f_liveness_three_types "realizable (F (o1[t]:qlt = {2/3}:qlt)) && (F (o2[t]:bv[8] = {181}:bv[8])) && (F (o3[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0074_qlt_bv_tau_unreal_tau_forced_to_contradictory_values "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:tau = {T.}:tau && o3[t]:tau = {F.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0075_qlt_bv_tau_implication_from_qlt_to_tau_with_bv_guard "realizable G (o2[t]:bv[8] = {42}:bv[8] && (o1[t]:qlt > {1/2}:qlt -> o3[t]:tau = {T.}:tau))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0076_qlt_bv_tau_until_on_qlt_with_g_on_bv_tau "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt < {1}:qlt)) && (G (o2[t]:bv[8] = {42}:bv[8] && o3[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0077_qlt_bv_tau_unreal_bv_forever_0_and_f_requires_non_0 "realizable (G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {0}:bv[8])) && (F (o2[t]:bv[8] != {0}:bv[8]))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0078_qlt_sbf_hsb_g_safety_three_types "realizable G (o1[t]:qlt = {1/2}:qlt && o2[t]:sbf = {X & Y}:sbf && o3[t]:hsb = {top}:hsb)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0079_qlt_sbf_hsb_f_liveness_three_types "realizable (F (o1[t]:qlt > {2/3}:qlt)) && (F (o2[t]:sbf = {X ^ Y}:sbf)) && (F (o3[t]:hsb != {bot}:hsb))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0080_qlt_sbf_hsb_unreal_qlt_contradiction "realizable G (o1[t]:qlt > {1}:qlt && o1[t]:qlt < {0}:qlt && o2[t]:sbf = {X}:sbf && o3[t]:hsb = {top}:hsb)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0081_qlt_sbf_hsb_implication_from_sbf_to_hsb "realizable G (o1[t]:qlt > {0}:qlt && (o2[t]:sbf = {X}:sbf -> o3[t]:hsb = {top}:hsb))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0082_qlt_sbf_hsb_until_on_sbf_with_g_on_qlt_hsb "realizable (G (o1[t]:qlt > {0}:qlt && o1[t]:qlt < {1}:qlt)) && ((o2[t]:sbf = {X & Y}:sbf) until (o2[t]:sbf = {X | (Y & Z)}:sbf)) && (F (o3[t]:hsb = {top}:hsb))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0083_qlt_sbf_hsb_past_reference_on_qlt_with_sbf_hsb "realizable G ([t > 0] -> (o1[t]:qlt > o1[t-1]:qlt && o2[t]:sbf = {X}:sbf && o3[t]:hsb = {top}:hsb))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0084_qlt_sbf_qint_g_safety_three_types "realizable G (o1[t]:qlt = {3/4}:qlt && o2[t]:sbf = {X | (Y & Z)}:sbf && o3[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0085_qlt_sbf_qint_f_liveness_three_types "realizable (F (o1[t]:qlt = {1/2}:qlt)) && (F (o2[t]:sbf = {X ^ Y}:sbf)) && (F (o3[t]:qint = {[1/4, 3/4)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0086_qlt_sbf_qint_unreal_sbf_contradiction "realizable G (o2[t]:sbf = {X}:sbf && o2[t]:sbf = {X}:sbf' && o1[t]:qlt > {0}:qlt && o3[t]:qint = {[0, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0087_qlt_sbf_qint_until_on_qlt_with_g_on_sbf_qint "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (G (o2[t]:sbf = {X}:sbf && o3[t]:qint = {[-1, 0) | [1, 2)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0088_qlt_sbf_qint_implication_from_qlt_to_sbf "realizable G (o3[t]:qint = {[0, 1)}:qint && (o1[t]:qlt > {1/2}:qlt -> o2[t]:sbf = {X & Y}:sbf))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0089_qlt_sbf_tau_g_safety_three_types "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:sbf = {X & Y}:sbf && o3[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0090_qlt_sbf_tau_unreal_tau_g_f_contradiction "realizable (G (o1[t]:qlt > {0}:qlt && o2[t]:sbf = {X}:sbf && o3[t]:tau = {T.}:tau)) && (F (o3[t]:tau = {F.}:tau))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0091_qlt_sbf_tau_f_liveness_three_types "realizable (F (o1[t]:qlt = {2/3}:qlt)) && (F (o2[t]:sbf = {X | (Y & Z)}:sbf)) && (F (o3[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0092_qlt_sbf_tau_implication_from_sbf_to_tau "realizable G (o1[t]:qlt > {0}:qlt && (o2[t]:sbf = {X}:sbf -> o3[t]:tau = {T.}:tau))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0093_qlt_sbf_tau_f_on_sbf_and_tau_with_qlt_guard "realizable (G (o1[t]:qlt > {0}:qlt && o1[t]:qlt < {1}:qlt)) && (F (o2[t]:sbf = {X & Y}:sbf)) && (F (o3[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0094_qlt_hsb_qint_g_safety_three_types "realizable G (o1[t]:qlt = {1/2}:qlt && o2[t]:hsb = {top}:hsb && o3[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0095_qlt_hsb_qint_f_liveness_three_types "realizable (F (o1[t]:qlt > {2/3}:qlt)) && (F (o2[t]:hsb != {bot}:hsb)) && (F (o3[t]:qint = {[1/4, 3/4)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0096_qlt_hsb_qint_unreal_qlt_contradiction "realizable G (o1[t]:qlt > {1}:qlt && o1[t]:qlt < {0}:qlt && o2[t]:hsb = {top}:hsb && o3[t]:qint = {[0, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0097_qlt_hsb_qint_until_on_qlt_with_g_on_hsb_qint "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (G (o2[t]:hsb = {top}:hsb && o3[t]:qint = {[-1, 0) | [1, 2)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0098_qlt_hsb_tau_g_safety_three_types "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:hsb = {top}:hsb && o3[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0099_qlt_hsb_tau_f_liveness_three_types "realizable (F (o1[t]:qlt = {2/3}:qlt)) && (F (o2[t]:hsb != {bot}:hsb)) && (F (o3[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0100_qlt_hsb_tau_unreal_tau_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:hsb = {top}:hsb && o3[t]:tau = {T.}:tau && o3[t]:tau = {F.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0101_qlt_hsb_tau_implication_from_qlt_to_hsb_with_tau "realizable G (o3[t]:tau = {T.}:tau && (o1[t]:qlt > {1/2}:qlt -> o2[t]:hsb = {top}:hsb))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0102_qlt_qint_tau_g_safety_three_types "realizable G (o1[t]:qlt = {3/4}:qlt && o2[t]:qint = {[0, 1)}:qint && o3[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0103_qlt_qint_tau_f_liveness_three_types "realizable (F (o1[t]:qlt = {1/2}:qlt)) && (F (o2[t]:qint = {[1/4, 3/4)}:qint)) && (F (o3[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0104_qlt_qint_tau_unreal_qlt_contradiction "realizable G (o1[t]:qlt = {1/2}:qlt && o1[t]:qlt = {2/3}:qlt && o2[t]:qint = {[0, 1)}:qint && o3[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0105_qlt_qint_tau_implication_from_qlt_to_tau_with_qint "realizable G (o2[t]:qint = {[0, 1)}:qint && (o1[t]:qlt > {1/2}:qlt -> o3[t]:tau = {T.}:tau))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0106_bv_sbf_hsb_g_safety_three_types "realizable G (o1[t]:bv[8] = {42}:bv[8] && o2[t]:sbf = {X & Y}:sbf && o3[t]:hsb = {top}:hsb)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0107_bv_sbf_hsb_f_liveness_three_types "realizable (F (o1[t]:bv[8] = {255}:bv[8])) && (F (o2[t]:sbf = {X ^ Y}:sbf)) && (F (o3[t]:hsb != {bot}:hsb))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0108_bv_sbf_hsb_unreal_bv_contradiction "realizable G (o1[t]:bv[8] = {0}:bv[8] && o1[t]:bv[8] = {255}:bv[8] && o2[t]:sbf = {X}:sbf && o3[t]:hsb = {top}:hsb)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0109_bv_sbf_hsb_until_on_bv_with_g_on_sbf_hsb "realizable ((o1[t]:bv[8] = {42}:bv[8]) until (o1[t]:bv[8] = {255}:bv[8])) && (G (o2[t]:sbf = {X}:sbf && o3[t]:hsb = {top}:hsb))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0110_bv_sbf_qint_g_safety_three_types "realizable G (o1[t]:bv[8] = {181}:bv[8] && o2[t]:sbf = {X | (Y & Z)}:sbf && o3[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0111_bv_sbf_qint_f_liveness_three_types "realizable (F (o1[t]:bv[8] = {42}:bv[8])) && (F (o2[t]:sbf = {X & Y}:sbf)) && (F (o3[t]:qint = {[1/4, 3/4)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0112_bv_sbf_qint_unreal_sbf_forced_to_x_and_complement "realizable G (o2[t]:sbf = {X}:sbf && o2[t]:sbf = {X}:sbf' && o1[t]:bv[8] = {42}:bv[8] && o3[t]:qint = {[0, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0113_bv_sbf_qint_implication_from_bv_to_sbf "realizable G (o3[t]:qint = {[0, 1)}:qint && (o1[t]:bv[8] = {42}:bv[8] -> o2[t]:sbf = {X & Y}:sbf))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0114_bv_sbf_tau_g_safety_three_types "realizable G (o1[t]:bv[8] = {42}:bv[8] && o2[t]:sbf = {X}:sbf && o3[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0115_bv_sbf_tau_unreal_bv_never_0_but_f_requires_0 "realizable (G (o1[t]:bv[8] = {42}:bv[8] && o2[t]:sbf = {X}:sbf && o3[t]:tau = {T.}:tau)) && (F (o1[t]:bv[8] = {0}:bv[8]))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0116_bv_sbf_tau_f_liveness_three_types "realizable (F (o1[t]:bv[8] = {181}:bv[8])) && (F (o2[t]:sbf = {X ^ Y}:sbf)) && (F (o3[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0117_bv_sbf_tau_until_on_bv_with_g_on_sbf_tau "realizable ((o1[t]:bv[8] = {42}:bv[8]) until (o1[t]:bv[8] = {255}:bv[8])) && (G (o2[t]:sbf = {X}:sbf && o3[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0118_bv_hsb_qint_g_safety_three_types "realizable G (o1[t]:bv[8] = {255}:bv[8] && o2[t]:hsb = {top}:hsb && o3[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0119_bv_hsb_qint_unreal_bv_contradiction "realizable G (o1[t]:bv[8] = {42}:bv[8] && o1[t]:bv[8] = {0}:bv[8] && o2[t]:hsb = {top}:hsb && o3[t]:qint = {[0, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0120_bv_hsb_qint_f_liveness_three_types "realizable (F (o1[t]:bv[8] = {15}:bv[8])) && (F (o2[t]:hsb != {bot}:hsb)) && (F (o3[t]:qint = {[1/4, 3/4)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0121_bv_hsb_tau_g_safety_three_types "realizable G (o1[t]:bv[8] = {42}:bv[8] && o2[t]:hsb = {top}:hsb && o3[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0122_bv_hsb_tau_unreal_tau_contradiction "realizable G (o1[t]:bv[8] = {42}:bv[8] && o2[t]:hsb = {top}:hsb && o3[t]:tau = {T.}:tau && o3[t]:tau = {F.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0123_bv_hsb_tau_f_liveness_three_types "realizable (F (o1[t]:bv[8] = {255}:bv[8])) && (F (o2[t]:hsb != {bot}:hsb)) && (F (o3[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0124_bv_qint_tau_g_safety_three_types "realizable G (o1[t]:bv[8] = {181}:bv[8] && o2[t]:qint = {[0, 1)}:qint && o3[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0125_bv_qint_tau_unreal_bv_g_f_contradiction "realizable (G (o1[t]:bv[8] = {42}:bv[8] && o2[t]:qint = {[0, 1)}:qint && o3[t]:tau = {T.}:tau)) && (F (o1[t]:bv[8] = {0}:bv[8]))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0126_bv_qint_tau_f_liveness_three_types "realizable (F (o1[t]:bv[8] = {255}:bv[8])) && (F (o2[t]:qint = {[1/4, 3/4)}:qint)) && (F (o3[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0127_sbf_hsb_qint_g_safety_three_types "realizable G (o1[t]:sbf = {X & Y}:sbf && o2[t]:hsb = {top}:hsb && o3[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0128_sbf_hsb_qint_unreal_sbf_contradiction "realizable G (o1[t]:sbf = {X}:sbf && o1[t]:sbf = {X}:sbf' && o2[t]:hsb = {top}:hsb && o3[t]:qint = {[0, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0129_sbf_hsb_tau_g_safety_three_types "realizable G (o1[t]:sbf = {X | (Y & Z)}:sbf && o2[t]:hsb = {top}:hsb && o3[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0130_hsb_qint_tau_g_safety_three_types "realizable G (o1[t]:hsb = {top}:hsb && o2[t]:qint = {[0, 1)}:qint && o3[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0131_qlt_bv_sbf_hsb_g_safety_four_outputs "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X & Y}:sbf && o4[t]:hsb = {top}:hsb)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0132_qlt_bv_sbf_hsb_f_liveness_four_types "realizable (F (o1[t]:qlt = {2/3}:qlt)) && (F (o2[t]:bv[8] = {181}:bv[8])) && (F (o3[t]:sbf = {X ^ Y}:sbf)) && (F (o4[t]:hsb != {bot}:hsb))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0133_qlt_bv_sbf_hsb_unreal_qlt_contradiction "realizable G (o1[t]:qlt > {1}:qlt && o1[t]:qlt < {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0134_qlt_bv_sbf_hsb_implication_chain_across_four_types "realizable G ((o1[t]:qlt > {1/2}:qlt -> o2[t]:bv[8] = {255}:bv[8]) && (o2[t]:bv[8] = {255}:bv[8] -> o3[t]:sbf = {X}:sbf) && o4[t]:hsb = {top}:hsb)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0135_qlt_bv_sbf_hsb_until_on_qlt_with_g_on_bv_sbf_hsb "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (G (o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X | (Y & Z)}:sbf && o4[t]:hsb = {top}:hsb))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0136_qlt_bv_sbf_hsb_g_f_on_all_four_types "realizable G (F (o1[t]:qlt > {1/2}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0137_qlt_bv_sbf_hsb_unreal_bv_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {0}:bv[8] && o2[t]:bv[8] = {255}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0138_qlt_bv_sbf_hsb_past_reference_on_qlt "realizable G ([t > 0] -> (o1[t]:qlt > o1[t-1]:qlt && o2[t]:bv[8] = {15}:bv[8] && o3[t]:sbf = {X & Y}:sbf && o4[t]:hsb = {top}:hsb))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0139_qlt_bv_sbf_hsb_input_output "realizable G ((i1[t]:qlt > {0}:qlt -> o1[t]:bv[8] = {255}:bv[8]) && o2[t]:sbf = {X}:sbf && o3[t]:hsb = {top}:hsb)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0140_qlt_bv_sbf_hsb_until_on_qlt_with_g_on_rest "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (G (o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0141_qlt_bv_sbf_qint_g_safety_four_types "realizable G (o1[t]:qlt = {3/4}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X & Y}:sbf && o4[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0142_qlt_bv_sbf_qint_f_liveness_four_types "realizable (F (o1[t]:qlt = {1/2}:qlt)) && (F (o2[t]:bv[8] = {181}:bv[8])) && (F (o3[t]:sbf = {X | (Y & Z)}:sbf)) && (F (o4[t]:qint = {[1/4, 3/4)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0143_qlt_bv_sbf_qint_unreal_sbf_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o3[t]:sbf = {X}:sbf' && o4[t]:qint = {[0, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0144_qlt_bv_sbf_qint_implication_chain "realizable G ((o1[t]:qlt > {1/2}:qlt -> o2[t]:bv[8] = {255}:bv[8]) && o3[t]:sbf = {X}:sbf && o4[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0145_qlt_bv_sbf_qint_until_on_sbf "realizable (G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8])) && ((o3[t]:sbf = {X & Y}:sbf) until (o3[t]:sbf = {X | (Y & Z)}:sbf)) && (F (o4[t]:qint = {[-1, 0) | [1, 2)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0146_qlt_bv_sbf_qint_past_reference "realizable G ([t > 0] -> (o1[t]:qlt > o1[t-1]:qlt && o2[t]:bv[8] = {15}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:qint = {[0, 1)}:qint))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0147_qlt_bv_sbf_qint_unreal_qlt_g_f_contradiction "realizable (G (o1[t]:qlt = {1/2}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:qint = {[0, 1)}:qint)) && (F (o1[t]:qlt = {2/3}:qlt))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0148_qlt_bv_sbf_qint_g_f_liveness_on_all_four "realizable G (F (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:qint = {[0, 1)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0149_qlt_bv_sbf_tau_g_safety_four_types "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X & Y}:sbf && o4[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0150_qlt_bv_sbf_tau_f_liveness_four_types "realizable (F (o1[t]:qlt = {2/3}:qlt)) && (F (o2[t]:bv[8] = {181}:bv[8])) && (F (o3[t]:sbf = {X ^ Y}:sbf)) && (F (o4[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0151_qlt_bv_sbf_tau_unreal_tau_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:tau = {T.}:tau && o4[t]:tau = {F.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0152_qlt_bv_sbf_tau_implication_chain "realizable G ((o1[t]:qlt > {1/2}:qlt -> o2[t]:bv[8] = {255}:bv[8]) && (o3[t]:sbf = {X}:sbf -> o4[t]:tau = {T.}:tau))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0153_qlt_bv_sbf_tau_until_on_qlt_f_on_bv "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (F (o2[t]:bv[8] = {42}:bv[8])) && (G (o3[t]:sbf = {X}:sbf && o4[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0154_qlt_bv_sbf_tau_input_output "realizable G ((i1[t]:qlt > {0}:qlt -> o1[t]:bv[8] = {255}:bv[8]) && o2[t]:sbf = {X}:sbf && o3[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0155_qlt_bv_sbf_tau_unreal_qlt_always_positive_but_f_requires_non_positive "realizable (G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:tau = {T.}:tau)) && (F (o1[t]:qlt <= {0}:qlt))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0156_qlt_bv_hsb_qint_g_safety_four_types "realizable G (o1[t]:qlt = {1/2}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0157_qlt_bv_hsb_qint_f_liveness_four_types "realizable (F (o1[t]:qlt > {2/3}:qlt)) && (F (o2[t]:bv[8] = {255}:bv[8])) && (F (o3[t]:hsb != {bot}:hsb)) && (F (o4[t]:qint = {[1/4, 3/4)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0158_qlt_bv_hsb_qint_unreal_bv_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {0}:bv[8] && o2[t]:bv[8] = {255}:bv[8] && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0159_qlt_bv_hsb_qint_implication "realizable G (o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint && (o1[t]:qlt > {1/2}:qlt -> o2[t]:bv[8] = {255}:bv[8]))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0160_qlt_bv_hsb_qint_until_on_qlt_with_g_on_rest "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (G (o2[t]:bv[8] = {42}:bv[8] && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[-1, 0) | [1, 2)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0161_qlt_bv_hsb_qint_past_reference "realizable G ([t > 0] -> (o1[t]:qlt > o1[t-1]:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0162_qlt_bv_hsb_tau_g_safety_four_types "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:hsb = {top}:hsb && o4[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0163_qlt_bv_hsb_tau_f_liveness_four_types "realizable (F (o1[t]:qlt = {2/3}:qlt)) && (F (o2[t]:bv[8] = {255}:bv[8])) && (F (o3[t]:hsb != {bot}:hsb)) && (F (o4[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0164_qlt_bv_hsb_tau_unreal_tau_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:hsb = {top}:hsb && o4[t]:tau = {T.}:tau && o4[t]:tau = {F.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0165_qlt_bv_hsb_tau_implication_from_qlt_to_tau "realizable G (o2[t]:bv[8] = {42}:bv[8] && o3[t]:hsb = {top}:hsb && (o1[t]:qlt > {1/2}:qlt -> o4[t]:tau = {T.}:tau))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0166_qlt_bv_hsb_tau_unreal_bv_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o2[t]:bv[8] = {0}:bv[8] && o3[t]:hsb = {top}:hsb && o4[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0167_qlt_bv_qint_tau_g_safety_four_types "realizable G (o1[t]:qlt = {3/4}:qlt && o2[t]:bv[8] = {15}:bv[8] && o3[t]:qint = {[0, 1)}:qint && o4[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0168_qlt_bv_qint_tau_f_liveness_four_types "realizable (F (o1[t]:qlt = {1/2}:qlt)) && (F (o2[t]:bv[8] = {42}:bv[8])) && (F (o3[t]:qint = {[1/4, 3/4)}:qint)) && (F (o4[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0169_qlt_bv_qint_tau_unreal_qlt_contradiction "realizable G (o1[t]:qlt = {1/2}:qlt && o1[t]:qlt = {2/3}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:qint = {[0, 1)}:qint && o4[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0170_qlt_bv_qint_tau_until_on_qlt_with_g_on_rest "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (G (o2[t]:bv[8] = {42}:bv[8] && o3[t]:qint = {[0, 1)}:qint && o4[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0171_qlt_bv_qint_tau_implication_chain "realizable G ((o1[t]:qlt > {1/2}:qlt -> o2[t]:bv[8] = {255}:bv[8]) && o3[t]:qint = {[0, 1)}:qint && o4[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0172_qlt_bv_qint_tau_past_reference "realizable G ([t > 0] -> (o1[t]:qlt > o1[t-1]:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:qint = {[0, 1)}:qint && o4[t]:tau = {T.}:tau))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0173_qlt_sbf_hsb_qint_g_safety_four_types "realizable G (o1[t]:qlt = {1/2}:qlt && o2[t]:sbf = {X & Y}:sbf && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0174_qlt_sbf_hsb_qint_unreal_sbf_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:sbf = {X}:sbf && o2[t]:sbf = {X}:sbf' && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0175_qlt_sbf_hsb_qint_f_liveness_four_types "realizable (F (o1[t]:qlt > {2/3}:qlt)) && (F (o2[t]:sbf = {X ^ Y}:sbf)) && (F (o3[t]:hsb != {bot}:hsb)) && (F (o4[t]:qint = {[1/4, 3/4)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0176_qlt_sbf_hsb_qint_until_on_sbf_with_g_on_rest "realizable (G (o1[t]:qlt > {0}:qlt && o1[t]:qlt < {1}:qlt)) && ((o2[t]:sbf = {X & Y}:sbf) until (o2[t]:sbf = {X | (Y & Z)}:sbf)) && (G (o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0177_qlt_sbf_hsb_tau_g_safety_four_types "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:sbf = {X & Y}:sbf && o3[t]:hsb = {top}:hsb && o4[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0178_qlt_sbf_hsb_tau_unreal_tau_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:sbf = {X}:sbf && o3[t]:hsb = {top}:hsb && o4[t]:tau = {T.}:tau && o4[t]:tau = {F.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0179_qlt_sbf_hsb_tau_f_liveness_four_types "realizable (F (o1[t]:qlt = {2/3}:qlt)) && (F (o2[t]:sbf = {X ^ Y}:sbf)) && (F (o3[t]:hsb != {bot}:hsb)) && (F (o4[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0180_qlt_sbf_hsb_tau_implication_from_sbf_to_tau "realizable G (o1[t]:qlt > {0}:qlt && o3[t]:hsb = {top}:hsb && (o2[t]:sbf = {X}:sbf -> o4[t]:tau = {T.}:tau))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0181_qlt_sbf_qint_tau_g_safety_four_types "realizable G (o1[t]:qlt = {3/4}:qlt && o2[t]:sbf = {X | (Y & Z)}:sbf && o3[t]:qint = {[0, 1)}:qint && o4[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0182_qlt_sbf_qint_tau_unreal_sbf_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:sbf = {X}:sbf && o2[t]:sbf = {X}:sbf' && o3[t]:qint = {[0, 1)}:qint && o4[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0183_qlt_sbf_qint_tau_f_liveness_four_types "realizable (F (o1[t]:qlt = {1/2}:qlt)) && (F (o2[t]:sbf = {X & Y}:sbf)) && (F (o3[t]:qint = {[1/4, 3/4)}:qint)) && (F (o4[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0184_qlt_hsb_qint_tau_g_safety_four_types "realizable G (o1[t]:qlt = {1/2}:qlt && o2[t]:hsb = {top}:hsb && o3[t]:qint = {[0, 1)}:qint && o4[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0185_qlt_hsb_qint_tau_unreal_qlt_contradiction "realizable G (o1[t]:qlt > {1}:qlt && o1[t]:qlt < {0}:qlt && o2[t]:hsb = {top}:hsb && o3[t]:qint = {[0, 1)}:qint && o4[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0186_qlt_hsb_qint_tau_f_liveness_four_types "realizable (F (o1[t]:qlt > {2/3}:qlt)) && (F (o2[t]:hsb != {bot}:hsb)) && (F (o3[t]:qint = {[1/4, 3/4)}:qint)) && (F (o4[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0187_bv_sbf_hsb_qint_g_safety_four_types "realizable G (o1[t]:bv[8] = {42}:bv[8] && o2[t]:sbf = {X & Y}:sbf && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0188_bv_sbf_hsb_qint_unreal_bv_contradiction "realizable G (o1[t]:bv[8] = {0}:bv[8] && o1[t]:bv[8] = {255}:bv[8] && o2[t]:sbf = {X}:sbf && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0189_bv_sbf_hsb_tau_g_safety_four_types "realizable G (o1[t]:bv[8] = {181}:bv[8] && o2[t]:sbf = {X | (Y & Z)}:sbf && o3[t]:hsb = {top}:hsb && o4[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0190_sbf_hsb_qint_tau_g_safety_four_types "realizable G (o1[t]:sbf = {X & Y}:sbf && o2[t]:hsb = {top}:hsb && o3[t]:qint = {[0, 1)}:qint && o4[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0191_qlt_bv_sbf_hsb_qint_g_safety_five_types "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X & Y}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0192_qlt_bv_sbf_hsb_qint_f_liveness_five_types "realizable (F (o1[t]:qlt = {2/3}:qlt)) && (F (o2[t]:bv[8] = {181}:bv[8])) && (F (o3[t]:sbf = {X ^ Y}:sbf)) && (F (o4[t]:hsb != {bot}:hsb)) && (F (o5[t]:qint = {[1/4, 3/4)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0193_qlt_bv_sbf_hsb_qint_unreal_qlt_contradiction "realizable G (o1[t]:qlt > {1}:qlt && o1[t]:qlt < {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0194_qlt_bv_sbf_hsb_qint_implication_chain "realizable G ((o1[t]:qlt > {1/2}:qlt -> o2[t]:bv[8] = {255}:bv[8]) && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0195_qlt_bv_sbf_hsb_qint_until_on_qlt_with_g_on_rest "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (G (o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X & Y}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0196_qlt_bv_sbf_hsb_qint_unreal_bv_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {0}:bv[8] && o2[t]:bv[8] = {255}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0197_qlt_bv_sbf_hsb_qint_g_f_liveness_five_types "realizable G (F (o1[t]:qlt > {1/2}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0198_qlt_bv_sbf_hsb_qint_past_reference "realizable G ([t > 0] -> (o1[t]:qlt > o1[t-1]:qlt && o2[t]:bv[8] = {15}:bv[8] && o3[t]:sbf = {X & Y}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0199_qlt_bv_sbf_hsb_tau_g_safety_five_types "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X & Y}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0200_qlt_bv_sbf_hsb_tau_f_liveness_five_types "realizable (F (o1[t]:qlt = {2/3}:qlt)) && (F (o2[t]:bv[8] = {255}:bv[8])) && (F (o3[t]:sbf = {X ^ Y}:sbf)) && (F (o4[t]:hsb != {bot}:hsb)) && (F (o5[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0201_qlt_bv_sbf_hsb_tau_unreal_tau_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:tau = {T.}:tau && o5[t]:tau = {F.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0202_qlt_bv_sbf_hsb_tau_implication_chain "realizable G ((o1[t]:qlt > {1/2}:qlt -> o2[t]:bv[8] = {255}:bv[8]) && (o3[t]:sbf = {X}:sbf -> o5[t]:tau = {T.}:tau) && o4[t]:hsb = {top}:hsb)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0203_qlt_bv_sbf_hsb_tau_unreal_sbf_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o3[t]:sbf = {X}:sbf' && o4[t]:hsb = {top}:hsb && o5[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0204_qlt_bv_sbf_hsb_tau_input_output "realizable G ((i1[t]:qlt > {0}:qlt -> o1[t]:bv[8] = {255}:bv[8]) && o2[t]:sbf = {X}:sbf && o3[t]:hsb = {top}:hsb && o4[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0205_qlt_bv_sbf_hsb_tau_until_on_qlt_with_g_on_rest "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (G (o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X & Y}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0206_qlt_bv_sbf_qint_tau_g_safety_five_types "realizable G (o1[t]:qlt = {3/4}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X & Y}:sbf && o4[t]:qint = {[0, 1)}:qint && o5[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0207_qlt_bv_sbf_qint_tau_f_liveness_five_types "realizable (F (o1[t]:qlt = {1/2}:qlt)) && (F (o2[t]:bv[8] = {181}:bv[8])) && (F (o3[t]:sbf = {X | (Y & Z)}:sbf)) && (F (o4[t]:qint = {[1/4, 3/4)}:qint)) && (F (o5[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0208_qlt_bv_sbf_qint_tau_unreal_qlt_g_f_contradiction "realizable (G (o1[t]:qlt = {1/2}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:qint = {[0, 1)}:qint && o5[t]:tau = {T.}:tau)) && (F (o1[t]:qlt = {2/3}:qlt))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0209_qlt_bv_sbf_qint_tau_until_on_sbf_with_g_on_rest "realizable (G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8])) && ((o3[t]:sbf = {X & Y}:sbf) until (o3[t]:sbf = {X | (Y & Z)}:sbf)) && (G (o4[t]:qint = {[0, 1)}:qint && o5[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0210_qlt_bv_sbf_qint_tau_past_reference "realizable G ([t > 0] -> (o1[t]:qlt > o1[t-1]:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:qint = {[0, 1)}:qint && o5[t]:tau = {T.}:tau))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0211_qlt_bv_hsb_qint_tau_g_safety_five_types "realizable G (o1[t]:qlt = {1/2}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint && o5[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0212_qlt_bv_hsb_qint_tau_f_liveness_five_types "realizable (F (o1[t]:qlt > {2/3}:qlt)) && (F (o2[t]:bv[8] = {255}:bv[8])) && (F (o3[t]:hsb != {bot}:hsb)) && (F (o4[t]:qint = {[1/4, 3/4)}:qint)) && (F (o5[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0213_qlt_bv_hsb_qint_tau_unreal_bv_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o2[t]:bv[8] = {0}:bv[8] && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint && o5[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0214_qlt_bv_hsb_qint_tau_until_on_qlt_with_g_on_rest "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (G (o2[t]:bv[8] = {42}:bv[8] && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint && o5[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0215_qlt_bv_hsb_qint_tau_implication "realizable G (o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint && o5[t]:tau = {T.}:tau && (o1[t]:qlt > {1/2}:qlt -> o2[t]:bv[8] = {255}:bv[8]))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0216_qlt_sbf_hsb_qint_tau_g_safety_five_types "realizable G (o1[t]:qlt = {3/4}:qlt && o2[t]:sbf = {X & Y}:sbf && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint && o5[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0217_qlt_sbf_hsb_qint_tau_unreal_sbf_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:sbf = {X}:sbf && o2[t]:sbf = {X}:sbf' && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint && o5[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0218_qlt_sbf_hsb_qint_tau_f_liveness_five_types "realizable (F (o1[t]:qlt > {2/3}:qlt)) && (F (o2[t]:sbf = {X ^ Y}:sbf)) && (F (o3[t]:hsb != {bot}:hsb)) && (F (o4[t]:qint = {[1/4, 3/4)}:qint)) && (F (o5[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0219_bv_sbf_hsb_qint_tau_g_safety_five_types "realizable G (o1[t]:bv[8] = {181}:bv[8] && o2[t]:sbf = {X | (Y & Z)}:sbf && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint && o5[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0220_bv_sbf_hsb_qint_tau_unreal_bv_contradiction "realizable G (o1[t]:bv[8] = {42}:bv[8] && o1[t]:bv[8] = {0}:bv[8] && o2[t]:sbf = {X}:sbf && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint && o5[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0221_6_type_g_safety_all_six_outputs "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X & Y}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0222_6_type_f_liveness_all_six_types "realizable (F (o1[t]:qlt = {2/3}:qlt)) && (F (o2[t]:bv[8] = {181}:bv[8])) && (F (o3[t]:sbf = {X ^ Y}:sbf)) && (F (o4[t]:hsb != {bot}:hsb)) && (F (o5[t]:qint = {[1/4, 3/4)}:qint)) && (F (o6[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0223_6_type_unreal_qlt_contradiction "realizable G (o1[t]:qlt > {1}:qlt && o1[t]:qlt < {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0224_6_type_unreal_bv_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {0}:bv[8] && o2[t]:bv[8] = {255}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0225_6_type_unreal_sbf_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o3[t]:sbf = {X}:sbf' && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0226_6_type_unreal_tau_contradiction "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau && o6[t]:tau = {F.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0227_6_type_implication_chain_across_all_six "realizable G ((o1[t]:qlt > {1/2}:qlt -> o2[t]:bv[8] = {255}:bv[8]) && (o3[t]:sbf = {X}:sbf -> o6[t]:tau = {T.}:tau) && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0228_6_type_until_on_qlt_with_g_on_five "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (G (o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X & Y}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0229_6_type_g_f_liveness_on_all_six "realizable G (F (o1[t]:qlt > {1/2}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0230_6_type_past_reference_on_qlt_with_five_others "realizable G ([t > 0] -> (o1[t]:qlt > o1[t-1]:qlt && o2[t]:bv[8] = {15}:bv[8] && o3[t]:sbf = {X & Y}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau))." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0231_6_type_input_output_across_six_types "realizable G ((i1[t]:qlt > {0}:qlt -> o1[t]:bv[8] = {255}:bv[8]) && o2[t]:sbf = {X}:sbf && o3[t]:hsb = {top}:hsb && o4[t]:qint = {[0, 1)}:qint && o5[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0232_6_type_until_on_qlt_with_g_on_five "realizable ((o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)) && (G (o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0233_6_type_unreal_g_always_half_but_f_needs_different "realizable (G (o1[t]:qlt = {1/2}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau)) && (F (o1[t]:qlt = {2/3}:qlt))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0234_6_type_unreal_bv_always_42_but_f_needs_0 "realizable (G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8])) && (F (o2[t]:bv[8] = {0}:bv[8]))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0235_6_type_until_on_bv_with_g_on_five "realizable (G (o1[t]:qlt > {0}:qlt && o1[t]:qlt < {1}:qlt)) && ((o2[t]:bv[8] = {42}:bv[8]) until (o2[t]:bv[8] = {0}:bv[8])) && (G (o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0236_6_type_negation_on_bv_with_five_other_types "realizable G (!(o2[t]:bv[8] = {0}:bv[8]) && o1[t]:qlt > {0}:qlt && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0237_6_type_mixed_temporal_operators_across_all_types "realizable (G (o1[t]:qlt > {0}:qlt && o3[t]:sbf = {X & Y}:sbf && o4[t]:hsb = {top}:hsb && o6[t]:tau = {T.}:tau)) && (F (o2[t]:bv[8] = {255}:bv[8])) && (F (o5[t]:qint = {[1/4, 3/4)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0238_6_type_until_on_sbf_with_f_on_bv_and_g_on_rest "realizable (G (o1[t]:qlt > {0}:qlt && o1[t]:qlt < {1}:qlt)) && (F (o2[t]:bv[8] = {181}:bv[8])) && ((o3[t]:sbf = {X & Y}:sbf) until (o3[t]:sbf = {X | (Y & Z)}:sbf)) && (G (o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0239_6_type_unreal_qlt_positive_forever_but_f_needs_non_positive "realizable (G (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau)) && (F (o1[t]:qlt <= {0}:qlt))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0240_6_type_disjunction_across_two_types_with_four_constant_guards "realizable G ((o1[t]:qlt > {0}:qlt || o2[t]:bv[8] = {255}:bv[8]) && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0241_6_type_varied_constants_across_all_types "realizable G ((o1[t]:qlt = {-1}:qlt || o1[t]:qlt = {1/2}:qlt) && o2[t]:bv[8] = {181}:bv[8] && o3[t]:sbf = {X | (Y & Z)}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[-1, 0) | [1, 2)}:qint && o6[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0242_6_type_unreal_qlt_forced_equal_two_different_values_with_five_other_types "realizable G (o1[t]:qlt = {1/2}:qlt && o1[t]:qlt = {2/3}:qlt && o2[t]:bv[8] = {42}:bv[8] && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0243_6_type_mixed_f_and_g_with_diverse_constants "realizable (F (o1[t]:qlt = {1/2}:qlt)) && (G (o2[t]:bv[8] = {15}:bv[8] && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint)) && (F (o3[t]:sbf = {X ^ Y}:sbf)) && (F (o6[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0244_6_type_until_on_bv_with_g_on_five "realizable (G (o1[t]:qlt > {0}:qlt)) && ((o2[t]:bv[8] = {42}:bv[8]) until (o2[t]:bv[8] = {255}:bv[8])) && (G (o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0245_6_type_input_output_implication_qlt_bv_with_all_six_types "realizable G ((i1[t]:qlt > {1/2}:qlt -> o2[t]:bv[8] = {255}:bv[8]) && (i1[t]:qlt <= {1/2}:qlt -> o2[t]:bv[8] = {0}:bv[8]) && o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0246_6_type_g_f_on_qlt_and_bv_with_g_on_rest "realizable G (F (o1[t]:qlt > {0}:qlt && o2[t]:bv[8] = {42}:bv[8]) && o3[t]:sbf = {X & Y}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0247_6_type_unreal_qlt_always_positive_but_f_needs_negative "realizable (G (o1[t]:qlt > {0}:qlt && o6[t]:tau = {T.}:tau)) && (F (o1[t]:qlt < {0}:qlt))." ": F")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0248_6_type_g_f_mixed_with_until_across_types "realizable (G (F (o1[t]:qlt > {1/2}:qlt))) && ((o2[t]:bv[8] = {42}:bv[8]) until (o2[t]:bv[8] = {255}:bv[8])) && (G (o3[t]:sbf = {X}:sbf && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0249_6_type_complex_implication_with_disjunction_and_negation "realizable G ((!(o1[t]:qlt = {0}:qlt) -> o2[t]:bv[8] = {255}:bv[8] || o3[t]:sbf = {X}:sbf) && o4[t]:hsb = {top}:hsb && o5[t]:qint = {[0, 1)}:qint && o6[t]:tau = {T.}:tau)." ": T")
add_repl_test(realizable_cmd-ltl_many_sorted-ms_0250_6_type_comprehensive_six_type_with_varied_temporal_ops "realizable (G (o1[t]:qlt > {0}:qlt && o1[t]:qlt < {1}:qlt && o3[t]:sbf = {X & Y}:sbf && o4[t]:hsb = {top}:hsb && o6[t]:tau = {T.}:tau)) && (F (o2[t]:bv[8] = {181}:bv[8])) && ((o5[t]:qint = {[0, 1)}:qint) until (o5[t]:qint = {[1/4, 3/4)}:qint))." ": T" REQUIRES ltlsynt)

# ltl: correctness
# EQUIV-01: r1 == r2, and CHECK(r1) -> both T
add_repl_test(realizable_cmd-ltl_correctness-equiv_01_r1_g_o_eq_0 "realizable G (o1[t] = 0)." ": T")
add_repl_test(realizable_cmd-ltl_correctness-equiv_01_r2_not_f_not_o_eq_0 "realizable ! F (! (o1[t] = 0))." ": T")
# EQUIV-03: F(o=0) == T U (o=0); r1 == r2, and CHECK(r1) -> both T
add_repl_test(realizable_cmd-ltl_correctness-equiv_03_r1_f_o_eq_0 "realizable F (o1[t] = 0)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_correctness-equiv_03_r2_t_until_o_eq_0 "realizable T until (o1[t] = 0)." ": T" REQUIRES ltlsynt)
# EQUIV-04: r1 == r2, and CHECK(r1) -> both T
add_repl_test(realizable_cmd-ltl_correctness-equiv_04_r1_g_o_eq_0_and_g_o_eq_0 "realizable G (o1[t] = 0) && G (o1[t] = 0)." ": T")
# EQUIV-05: r1 == r2, and CHECK(r1) -> both T
add_repl_test(realizable_cmd-ltl_correctness-equiv_05_r1_g_o_eq_1_and_g_o_eq_1 "realizable G (o1[t] = 1) && G (o1[t] = 1)." ": T")
add_repl_test(realizable_cmd-ltl_correctness-equiv_05_r2_g_o_eq_1 "realizable G (o1[t] = 1)." ": T")
# EQUIV-06: CHECK(u); CHECK(w) -> both T directly
add_repl_test(realizable_cmd-ltl_correctness-equiv_06_u_o_eq_1_until_o_eq_0 "realizable (o1[t] = 1) until (o1[t] = 0)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_correctness-equiv_06_w_o_eq_1_weak_until_o_eq_0 "realizable (o1[t] = 1) weak_until (o1[t] = 0)." ": T" REQUIRES ltlsynt)
# EQUIV-07: CHECK(u); CHECK(w) -> both T directly
add_repl_test(realizable_cmd-ltl_correctness-equiv_07_u_o_eq_0_until_o_eq_1 "realizable (o1[t] = 0) until (o1[t] = 1)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_correctness-equiv_07_w_o_eq_0_weak_until_o_eq_1 "realizable (o1[t] = 0) weak_until (o1[t] = 1)." ": T" REQUIRES ltlsynt)
# EQUIV-09: direct literal CHECK -> T
add_repl_test(realizable_cmd-ltl_correctness-equiv_09_g_f_o_eq_0 "realizable G (F (o1[t] = 0))." ": T" REQUIRES ltlsynt)
# EQUIV-10: direct literal CHECK -> T
add_repl_test(realizable_cmd-ltl_correctness-equiv_10_g_f_o_eq_1 "realizable G (F (o1[t] = 1))." ": T" REQUIRES ltlsynt)
# EQUIV-13: direct literal CHECK_FALSE -> F
add_repl_test(realizable_cmd-ltl_correctness-equiv_13_g_o_eq_0_and_g_o_eq_1 "realizable G (o1[t] = 0) && G (o1[t] = 1)." ": F")
# EQUIV-14: direct literal CHECK_FALSE -> F
add_repl_test(realizable_cmd-ltl_correctness-equiv_14_f_o_eq_0_and_g_o_eq_1 "realizable F (o1[t] = 0) && G (o1[t] = 1)." ": F" REQUIRES ltlsynt)
# EQUIV-15: direct literal CHECK_FALSE -> F
add_repl_test(realizable_cmd-ltl_correctness-equiv_15_f_mixed_atom_tau "realizable F ((o1[t] & i1[t]) = {T.}:tau)." ": F" REQUIRES ltlsynt)
# EQUIV-16: direct literal CHECK -> T
add_repl_test(realizable_cmd-ltl_correctness-equiv_16_g_o_eq_i_tau "realizable G (o1[t]:tau = i1[t]:tau)." ": T")
# EQUIV-17: r1 == r2, and CHECK(r1) -> both T
add_repl_test(realizable_cmd-ltl_correctness-equiv_17_r1_g_o_sbf_x_and_y "realizable G (o1[t]:sbf = {X & Y}:sbf)." ": T")
add_repl_test(realizable_cmd-ltl_correctness-equiv_17_r2_not_f_not_o_sbf_x_and_y "realizable ! F (! (o1[t]:sbf = {X & Y}:sbf))." ": T")
# EQUIV-18: r1 == r2, and CHECK(r1) -> both T
add_repl_test(realizable_cmd-ltl_correctness-equiv_18_r1_g_o_sbf_x_and_y_and_g_o_sbf_x_and_y "realizable G (o1[t]:sbf = {X & Y}:sbf) && G (o1[t]:sbf = {X & Y}:sbf)." ": T")
# EQUIV-02/08/11/12: r1 == r2, and CHECK(r1) -> both T (output-controlled).
add_repl_test(realizable_cmd-ltl_correctness-equiv_02_r2_not_f_not_o_eq_1 "realizable ! F (! (o1[t] = 1))." ": T")
# EQUIV-08: (o=0) R (o=1) == !(!(o=0) U !(o=1)); release satisfied by o=1 forever -> both T.
add_repl_test(realizable_cmd-ltl_correctness-equiv_08_r1_o_eq_0_release_o_eq_1 "realizable (o1[t] = 0) release (o1[t] = 1)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_correctness-equiv_08_r2_not_not_o_eq_0_until_not_o_eq_1 "realizable ! ((! (o1[t] = 0)) until (! (o1[t] = 1)))." ": T" REQUIRES ltlsynt)
# EQUIV-11: !!G(o=0) == G(o=0); G(o=0) realizable -> both T.
add_repl_test(realizable_cmd-ltl_correctness-equiv_11_r2_not_not_g_o_eq_0 "realizable ! ! G (o1[t] = 0)." ": T")
# EQUIV-12: !!F(o=1) == F(o=1); F(o=1) realizable -> both T.
add_repl_test(realizable_cmd-ltl_correctness-equiv_12_r1_f_o_eq_1 "realizable F (o1[t] = 1)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_correctness-equiv_12_r2_not_not_f_o_eq_1 "realizable ! ! F (o1[t] = 1)." ": T" REQUIRES ltlsynt)

# CROSS-01: ltl_r == safe_r, and CHECK(ltl_r) -> both T
add_repl_test(realizable_cmd-ltl_correctness-cross_01_safe_o_eq_0 "realizable always (o1[t] = 0)." ": T")
# CROSS-02: ltl_r == safe_r, and CHECK(ltl_r) -> both T
add_repl_test(realizable_cmd-ltl_correctness-cross_02_safe_o_eq_1 "realizable always (o1[t] = 1)." ": T")
# CROSS-03: ltl_r == safe_r, and CHECK(ltl_r) -> both T
add_repl_test(realizable_cmd-ltl_correctness-cross_03_safe_o_eq_i_tau "realizable always (o1[t]:tau = i1[t]:tau)." ": T")
# CROSS-04: ltl_r == safe_r, and CHECK(ltl_r) -> both T
add_repl_test(realizable_cmd-ltl_correctness-cross_04_ltl_g_o_eq_i_lookback_tau "realizable G (o1[t+1]:tau = i1[t]:tau)." ": T")
add_repl_test(realizable_cmd-ltl_correctness-cross_04_safe_o_eq_i_lookback_tau "realizable G ([t > 0] -> (o1[t]:tau = i1[t-1]:tau))." ": T")
# CROSS-05: ltl_r == safe_r, and CHECK_FALSE(ltl_r) -> both F
add_repl_test(realizable_cmd-ltl_correctness-cross_05_ltl_g_mixed_atom_tau "realizable G ((o1[t] & i1[t]) = {T.}:tau)." ": F")
add_repl_test(realizable_cmd-ltl_correctness-cross_05_safe_mixed_atom_tau "realizable always ((o1[t] & i1[t]) = {T.}:tau)." ": F")
# CROSS-06: ltl_r == safe_r, and CHECK(ltl_r) -> both T
add_repl_test(realizable_cmd-ltl_correctness-cross_06_safe_o_sbf_x_and_y "realizable always (o1[t]:sbf = {X & Y}:sbf)." ": T")
# CROSS-07: ltl_r == safe_r, and CHECK(ltl_r) -> both T
add_repl_test(realizable_cmd-ltl_correctness-cross_07_ltl_g_o_bv8_b10110101 "realizable G (o1[t]:bv[8] = {#b10110101}:bv[8])." ": T")
add_repl_test(realizable_cmd-ltl_correctness-cross_07_safe_o_bv8_b10110101 "realizable always (o1[t]:bv[8] = {#b10110101}:bv[8])." ": T")
# CROSS-08: ltl_r == safe_r, and CHECK(ltl_r) -> both T
add_repl_test(realizable_cmd-ltl_correctness-cross_08_ltl_g_o_and_o_eq_0 "realizable G ((o1[t] & o1[t]) = 0)." ": T")
add_repl_test(realizable_cmd-ltl_correctness-cross_08_safe_o_and_o_eq_0 "realizable always ((o1[t] & o1[t]) = 0)." ": T")
# The adversarial-strategy TEST_SUITE is migrated in test_repl-run_cmd.cmake.

# by_grammar
add_repl_test(realizable_cmd-by_grammar-shape_a_01_f_f_f_a1 "realizable F (F (F (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_02_f_f_g_a1 "realizable F (F (G (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_03_f_f_a1 "realizable F (F (! (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_04_f_g_f_a1 "realizable F (G (F (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_05_f_g_g_a1 "realizable F (G (G (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_06_f_g_a1 "realizable F (G (! (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_07_f_f_a1 "realizable F (! (F (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_08_f_g_a1 "realizable F (! (G (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_09_f_a1 "realizable F (! (! (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_10_g_f_f_a1 "realizable G (F (F (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_11_g_f_g_a1 "realizable G (F (G (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_12_g_f_a1 "realizable G (F (! (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_13_g_g_f_a1 "realizable G (G (F (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_14_g_g_g_a1 "realizable G (G (G (o1[t]:qlt > {0}:qlt)))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_a_15_g_g_a1 "realizable G (G (! (o1[t]:qlt > {0}:qlt)))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_a_16_g_f_a1 "realizable G (! (F (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_17_g_f_a1_g_g_triggers_nested_g_restriction "realizable G (G (! (F (o1[t]:qlt > {0}:qlt))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_18_g_a1 "realizable G (! (! (o1[t]:qlt > {0}:qlt)))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_a_19_f_f_a1 "realizable ! (F (F (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_20_f_g_a1 "realizable ! (F (G (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_21_f_a1 "realizable ! (F (! (o1[t]:qlt > {0}:qlt)))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_a_22_g_f_a1 "realizable ! (G (F (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_23_g_g_a1 "realizable ! (G (G (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_24_g_a1 "realizable ! (G (! (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_25_f_a1 "realizable ! (! (F (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_a_26_g_a1 "realizable ! (! (G (o1[t]:qlt > {0}:qlt)))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_a_27_a1 "realizable G (! (! (! (o1[t]:qlt > {0}:qlt))))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_b_01_f_a1_u_a2_u_a3_left_nested_u_at_depth_3 "realizable F (((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt)) until (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_b_02_f_a1_u_a2_u_a3_right_assoc_u "realizable F ((o1[t]:qlt > {0}:qlt) until ((o2[t]:qlt > {0}:qlt) until (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_b_03_g_a1_u_a2_u_under_g "realizable G ((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_b_04_f_a1_r_a2_r_a3_left_nested_r "realizable F (((o1[t]:qlt > {0}:qlt) release (o2[t]:qlt > {0}:qlt)) release (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_b_05_g_a1_r_a2_r_a3_right_assoc_r_under_g "realizable G ((o1[t]:qlt > {0}:qlt) release ((o2[t]:qlt > {0}:qlt) release (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_b_06_f_a1_w_a2_w_a3_left_nested_w "realizable F (((o1[t]:qlt > {0}:qlt) weak_until (o2[t]:qlt > {0}:qlt)) weak_until (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_b_07_g_a1_w_a2_w_a3_right_assoc_w_under_g "realizable G ((o1[t]:qlt > {0}:qlt) weak_until ((o2[t]:qlt > {0}:qlt) weak_until (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_b_08_f_a1_s_a2_s_a3_left_nested_s_since "realizable F (((o1[t]:qlt > {0}:qlt) since (o2[t]:qlt > {0}:qlt)) since (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_b_09_g_a1_s_a2_s_a3_right_assoc_s_under_g "realizable G ((o1[t]:qlt > {0}:qlt) since ((o2[t]:qlt > {0}:qlt) since (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_b_10_f_a1_t_a2_t_a3_left_nested_t_trigger "realizable F (((o1[t]:qlt > {0}:qlt) trigger (o2[t]:qlt > {0}:qlt)) trigger (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_b_11_g_a1_t_a2_t_a3_right_assoc_t_under_g "realizable G ((o1[t]:qlt > {0}:qlt) trigger ((o2[t]:qlt > {0}:qlt) trigger (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_b_12_a1_u_a2_s_a2_r_a3_t_a1_all_five_binary_temporal_ops "realizable ((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt)) since (((o2[t]:qlt > {0}:qlt) release (o3[t]:qlt > {0}:qlt)) trigger (o1[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_b_13_f_a1_u_a2_s_a2_r_a3_mixed_temporal_at_depth_3 "realizable F (((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt)) since ((o2[t]:qlt > {0}:qlt) release (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_c_01_f_a1_a2_a3 "realizable F (((o1[t]:qlt > {0}:qlt) && (o2[t]:qlt > {0}:qlt)) && (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_c_02_f_a1_a2_a3 "realizable F ((o1[t]:qlt > {0}:qlt) && ((o2[t]:qlt > {0}:qlt) && (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_c_03_g_a1_a2_a3_under_g_at_depth_3 "realizable G (((o1[t]:qlt > {0}:qlt) && (o2[t]:qlt > {0}:qlt)) && (o3[t]:qlt > {0}:qlt))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_c_04_f_a1_a2_a3 "realizable F (((o1[t]:qlt > {0}:qlt) || (o2[t]:qlt > {0}:qlt)) || (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_c_05_g_a1_a2_a3 "realizable G ((o1[t]:qlt > {0}:qlt) || ((o2[t]:qlt > {0}:qlt) || (o3[t]:qlt > {0}:qlt)))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_c_06_f_a1_a2_a3 "realizable F (((o1[t]:qlt > {0}:qlt) ^^ (o2[t]:qlt > {0}:qlt)) ^^ (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_c_07_g_a1_a2_a3 "realizable G ((o1[t]:qlt > {0}:qlt) ^^ ((o2[t]:qlt > {0}:qlt) ^^ (o3[t]:qlt > {0}:qlt)))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_c_08_f_a1_a2_a3 "realizable F (((o1[t]:qlt > {0}:qlt) -> (o2[t]:qlt > {0}:qlt)) -> (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_c_09_g_a1_a2_a3 "realizable G ((o1[t]:qlt > {0}:qlt) -> ((o2[t]:qlt > {0}:qlt) -> (o3[t]:qlt > {0}:qlt)))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_c_10_f_a1_a2_a3 "realizable F (((o1[t]:qlt > {0}:qlt) <- (o2[t]:qlt > {0}:qlt)) <- (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_c_11_g_a1_a2_a3 "realizable G ((o1[t]:qlt > {0}:qlt) <- ((o2[t]:qlt > {0}:qlt) <- (o3[t]:qlt > {0}:qlt)))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_c_12_f_a1_a2_a3 "realizable F (((o1[t]:qlt > {0}:qlt) <-> (o2[t]:qlt > {0}:qlt)) <-> (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_c_13_g_a1_a2_a3 "realizable G ((o1[t]:qlt > {0}:qlt) <-> ((o2[t]:qlt > {0}:qlt) <-> (o3[t]:qlt > {0}:qlt)))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_c_14_f_a1_a2_a2_a3_mixed_boolean_depth_3 "realizable F (((o1[t]:qlt > {0}:qlt) && (o2[t]:qlt > {0}:qlt)) || ((o2[t]:qlt > {0}:qlt) -> (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_c_15_g_a1_a2_a2_a3 "realizable G (((o1[t]:qlt > {0}:qlt) || (o2[t]:qlt > {0}:qlt)) && ((o2[t]:qlt > {0}:qlt) <-> (o3[t]:qlt > {0}:qlt)))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_d_01_bf_eq_f_f_f_o1_1_2_qlt "realizable F (F (F (o1[t]:qlt = {1/2}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_d_02_bf_neq_f_f_f_o1_1_2_qlt "realizable F (F (F (o1[t]:qlt != {1/2}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_d_03_bf_lt_f_f_f_o1_1_qlt "realizable F (F (F (o1[t]:qlt < {1}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_d_04_bf_nlt_f_f_f_o1_1_qlt "realizable F (F (F (o1[t]:qlt !< {1}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_d_05_bf_lteq_f_f_f_o1_1_qlt "realizable F (F (F (o1[t]:qlt <= {1}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_d_06_bf_nlteq_f_f_f_o1_0_qlt "realizable F (F (F (o1[t]:qlt !<= {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_d_08_bf_ngt_f_f_f_o1_1_qlt "realizable F (F (F (o1[t]:qlt !> {1}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_d_09_bf_gteq_f_f_f_o1_0_qlt "realizable F (F (F (o1[t]:qlt >= {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_d_10_bf_ngteq_f_f_f_o1_1_qlt "realizable F (F (F (o1[t]:qlt !>= {1}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_d_11_bf_eq_nested_g_f_o1_0_qlt "realizable G (F (o1[t]:qlt = {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_d_12_bf_gt_in_u_g_a2_u_o1_0_qlt "realizable G ((o2[t]:qlt > {0}:qlt) until (o1[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_e_01_f_f_f_0_o1_1_qlt "realizable F (F (F ({0}:qlt <= o1[t]:qlt <= {1}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_e_02_g_0_o1_1_qlt "realizable G ({0}:qlt <= o1[t]:qlt <= {1}:qlt)." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_e_03_f_g_f_1_o1_2_qlt "realizable F (G (F ({-1}:qlt <= o1[t]:qlt <= {2}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_e_04_interval_u_interval "realizable ({0}:qlt <= o1[t]:qlt <= {1}:qlt) until ({0}:qlt <= o2[t]:qlt <= {1}:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_e_05_g_interval_interval "realizable G (({0}:qlt <= o1[t]:qlt <= {1}:qlt) && ({0}:qlt <= o2[t]:qlt <= {1}:qlt))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_f_01_bf_and_f_f_f_o1_x_y_sbf "realizable F (F (F (o1[t]:sbf = {X & Y}:sbf)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_f_02_bf_or_f_f_f_o1_x_y_z_sbf "realizable F (F (F (o1[t]:sbf = {X | (Y & Z)}:sbf)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_f_03_bf_xor_f_f_f_o1_x_y_sbf "realizable F (F (F (o1[t]:sbf = {X ^ Y}:sbf)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_f_04_bf_and_of_constants_g_f_o1_x_z_x_y_sbf "realizable G (F (o1[t]:sbf = ({X | Z}:sbf & {X & Y}:sbf)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_f_05_bf_or_of_constants_g_f_o1_x_y_y_z_sbf "realizable G (F (o1[t]:sbf = ({X & Y}:sbf | {Y & Z}:sbf)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_f_06_bf_xor_of_constants_g_f_o1_x_y_x_z_sbf "realizable G (F (o1[t]:sbf = ({X & Y}:sbf ^ {X | Z}:sbf)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_f_07_bf_or_in_u_at_depth_3 "realizable (o1[t]:sbf = {X & Y}:sbf) until (G (F (o2[t]:sbf = {X | Z}:sbf)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_g_01_f_f_f_o1_x_sbf "realizable F (F (F (o1[t]:sbf = {X}:sbf')))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_g_02_g_o1_x_y_sbf "realizable G (o1[t]:sbf = {X & Y}:sbf')." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_g_03_g_f_o1_x_z_sbf "realizable G (F (o1[t]:sbf = {X | Z}:sbf'))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_g_04_o1_x_sbf_u_o2_y_z_sbf "realizable (o1[t]:sbf = {X}:sbf') until (o2[t]:sbf = {Y & Z}:sbf')." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_h_01_f_f_f_o1_bv_8_b10110101_2_bv_8 "realizable F (F (F (o1[t]:bv[8] = {181}:bv[8] >> {2}:bv[8])))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_h_02_g_f_o1_bv_8_b00001111_1_bv_8 "realizable G (F (o1[t]:bv[8] = {15}:bv[8] << {1}:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_h_03_o1_bv_8_b11110000_1_u_o2_bv_8_b10110101_2 "realizable (o1[t]:bv[8] = {240}:bv[8] >> {1}:bv[8]) until (o2[t]:bv[8] = {181}:bv[8] << {2}:bv[8])." ": T" REQUIRES ltlsynt)
# A data quantifier over a temporal formula binds one value for its whole
# scope. `all x G` and `ex x F` move under the operator (j_02, j_03); `all x F`
# and `ex x G` are the conjunction and the disjunction over the values (j_01,
# j_04, j_05, at two bits: each value is an instance). j_03, F (all x G (o1 =
# x)), is unrealizable: one output equals every value at once.
add_repl_test(realizable_cmd-by_grammar-shape_j_01_g_all_x_f_f_f_o1_bv_2_x_bv_2 "realizable G (all x F (F (F (o1[t]:bv[2] = x:bv[2]))))." "%1: T[\r\n]" FAIL_REGEX "%1: F|could not be decided|UNKNOWN|Error" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_j_02_g_ex_x_f_f_f_o1_bv_8_x_bv_8 "realizable G (ex x F (F (F (o1[t]:bv[8] = x:bv[8]))))." "%1: T[\r\n]" FAIL_REGEX "%1: F|could not be decided|UNKNOWN|Error" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_j_03_f_all_x_g_o1_bv_8_x_bv_8 "realizable F (all x G (o1[t]:bv[8] = x:bv[8]))." "%1: F[\r\n]" FAIL_REGEX "%1: T|could not be decided|UNKNOWN|Error" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_j_04_f_ex_x_g_f_o1_bv_2_x_bv_2 "realizable F (ex x G (F (o1[t]:bv[2] = x:bv[2])))." "%1: T[\r\n]" FAIL_REGEX "%1: F|could not be decided|UNKNOWN|Error" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_j_05_g_all_x_ex_y_f_o1_bv_2_x_o2_bv_2_y "realizable G (all x ex y F ((o1[t]:bv[2] = x:bv[2]) && (o2[t]:bv[2] = y:bv[2])))." "%1: T[\r\n]" FAIL_REGEX "%1: F|could not be decided|UNKNOWN|Error" REQUIRES ltlsynt)
# Control, T before and after: j_03 with a constant in place of x.
add_repl_test(realizable_cmd-by_grammar-shape_j_03_control_f_g_o1_constant_bv_8 "realizable F (G (o1[t]:bv[8] = {5}:bv[8]))." "%1: T[\r\n]" FAIL_REGEX "%1: F|could not be decided|UNKNOWN|Error" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_k_01_f_f_t_wff_t_in_f "realizable F (F T)." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_k_02_g_t "realizable G T." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_k_03_g_f_t "realizable G (F T)." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_k_04_t_u_t "realizable T U T." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_k_05_t_u_a1_u_t "realizable T U ((o1[t]:qlt > {0}:qlt) U T)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_k_06_g_a1_t "realizable G ((o1[t]:qlt > {0}:qlt) && T)." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_k_07_g_a1_u_a2_t "realizable G (((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt)) && T)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_k_08_f_f_f_unrealizable_innermost_f_is_wff_f "realizable F (F (F))." ": F")
add_repl_test(realizable_cmd-by_grammar-shape_k_09_g_a1_t_u_t "realizable G ((o1[t]:qlt > {0}:qlt) && (T U T))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_l_01_f_f_a1_a2_a3 "realizable F (F ((o1[t]:qlt > {0}:qlt) ? (o2[t]:qlt > {0}:qlt) : (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_l_02_g_a1_a2_a3 "realizable G ((o1[t]:qlt > {0}:qlt) ? (o2[t]:qlt > {0}:qlt) : (o3[t]:qlt > {0}:qlt))." ": T")
add_repl_test(realizable_cmd-by_grammar-shape_l_03_f_a1_f_a2_g_a3_nested_operators_in_branches "realizable F ((o1[t]:qlt > {0}:qlt) ? (F (o2[t]:qlt > {0}:qlt)) : (G (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_l_04_g_a1_g_f_a2_f_g_a3_depth_3_in_branches "realizable G ((o1[t]:qlt > {0}:qlt) ? (G (F (o2[t]:qlt > {0}:qlt))) : (F (G (o3[t]:qlt > {0}:qlt))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_l_05_ternary_u_ternary "realizable ((o1[t]:qlt > {0}:qlt) ? (o2[t]:qlt > {0}:qlt) : (o3[t]:qlt > {0}:qlt)) until ((o2[t]:qlt > {0}:qlt) ? (o3[t]:qlt > {0}:qlt) : (o1[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_01_tau_f_f_f_o1_tau_t "realizable F (F (F (o1[t]:tau = {T.}:tau)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_02_tau_g_f_o1_tau_t "realizable G (F (o1[t]:tau = {T.}:tau))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_03_tau_o1_tau_t_u_g_f_o1_tau_t "realizable (o1[t]:tau = {T.}:tau) until (G (F (o1[t]:tau = {T.}:tau)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_05_sbf_g_f_f_o1_x_y_sbf "realizable G (F (F (o1[t]:sbf = {X & Y}:sbf)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_07_bv_f_f_f_o1_b10110101_bv_8 "realizable F (F (F (o1[t]:bv[8] = {181}:bv[8])))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_08_bv_g_f_f_o1_b00001111_bv_8 "realizable G (F (F (o1[t]:bv[8] = {15}:bv[8])))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_09_bv_o1_b11110000_u_g_f_o2_b10110101 "realizable (o1[t]:bv[8] = {240}:bv[8]) until (G (F (o2[t]:bv[8] = {181}:bv[8])))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_10_dyadic_f_f_f_o1_1_4_3_4 "realizable F (F (F (o1[t]:qint = {[1/4, 3/4)}:qint)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_11_dyadic_g_f_o1_1_0_1_2 "realizable G (F (o1[t]:qint = {[-1, 0) | [1, 2)}:qint))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_12_dyadic_o1_0_1_u_g_f_o2_1_4_3_4 "realizable (o1[t]:qint = {[0, 1)}:qint) until (G (F (o2[t]:qint = {[1/4, 3/4)}:qint)))." ": T" REQUIRES ltlsynt)
# A qlt output is a point, so it never equals two points at once (the old
# `GF(o = (0,1))`: no point equals an interval), and it can meet a point
# between 0 and 1 again and again.
add_repl_test(realizable_cmd-by_grammar-shape_m_14_qlt_g_f_o1_0_1_qlt "realizable G (F (o1[t]:qlt = {0}:qlt && o1[t]:qlt = {1}:qlt))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_14b_qlt_g_f_o1_between_0_1 "realizable G (F ({0}:qlt < o1[t]:qlt && o1[t]:qlt < {1}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_15_qlt_o1_1_2_u_g_f_o2_0 "realizable (o1[t]:qlt = {1/2}:qlt) until (G (F (o2[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_16_nlang_f_f_f_o1_it_is_raining_nlang "realizable F (F (F (o1[t]:nlang = {it is raining}:nlang)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_17_nlang_g_f_o1_the_sun_is_shining_nlang "realizable G (F (o1[t]:nlang = {the sun is shining}:nlang))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_m_18_nlang_o1_it_is_raining_u_g_f_o2_the_sun_is_shining "realizable (o1[t]:nlang = {it is raining}:nlang) until (G (F (o2[t]:nlang = {the sun is shining}:nlang)))." ": T" REQUIRES ltlsynt)
# Every statement starts at step 0. In the nested F, U and S shapes below
# the system meets the goal at a step past the read back, so no value of a
# read before step 0 changes the verdict: T, as before. Beside a read back
# these statements are refused for now (not supported yet), never F.
add_repl_test(realizable_cmd-by_grammar-shape_n_01_f_f_f_o1_t_1_0_qlt "realizable F (F (F (o1[t-1]:qlt > {0}:qlt)))." "this statement beside a read before the current step is not supported yet|: T(\r|\n|$)" FAIL_REGEX ": F(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_n_02_f_f_f_o1_t_2_0_qlt "realizable F (F (F (o1[t-2]:qlt > {0}:qlt)))." "this statement beside a read before the current step is not supported yet|: T(\r|\n|$)" FAIL_REGEX ": F(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_n_03_f_f_f_o1_t_3_0_qlt "realizable F (F (F (o1[t-3]:qlt > {0}:qlt)))." "this statement beside a read before the current step is not supported yet|: T(\r|\n|$)" FAIL_REGEX ": F(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_n_04_g_f_o1_t_1_0_qlt "realizable G (F (o1[t-1]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_n_05_g_f_o1_t_2_0_qlt "realizable G (F (o1[t-2]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_n_06_g_f_o1_t_3_0_qlt "realizable G (F (o1[t-3]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_n_07_o1_t_1_0_u_f_o1_t_2_0 "realizable (o1[t-1]:qlt > {0}:qlt) until (F (o1[t-2]:qlt > {0}:qlt))." "this statement beside a read before the current step is not supported yet|: T(\r|\n|$)" FAIL_REGEX ": F(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_n_08_f_f_o1_t_1_0_s_o1_t_2_0_s_with_lookback "realizable F (F ((o1[t-1]:qlt > {0}:qlt) since (o1[t-2]:qlt > {0}:qlt)))." "this statement beside a read before the current step is not supported yet|: T(\r|\n|$)" FAIL_REGEX ": F(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_n_09_f_f_f_o1_t_1_x_y_sbf_sbf_lookback "realizable F (F (F (o1[t-1]:sbf = {X & Y}:sbf)))." "this statement beside a read before the current step is not supported yet|: T(\r|\n|$)" FAIL_REGEX ": F(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_n_10_g_f_o1_t_1_b10110101_bv_8_bv_lookback "realizable G (F (o1[t-1]:bv[8] = {181}:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_o_01_f_f_f_i1_0_qlt_unrealizable "realizable F (F (F (i1[t]:qlt > {0}:qlt)))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_o_02_g_f_f_i1_0_qlt_unrealizable "realizable G (F (F (i1[t]:qlt > {0}:qlt)))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_o_03_f_f_g_i1_0_qlt_unrealizable "realizable F (F (G (i1[t]:qlt > {0}:qlt)))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_o_04_f_i1_0_u_f_i2_0_unrealizable "realizable F ((i1[t]:qlt > {0}:qlt) until (F (i2[t]:qlt > {0}:qlt)))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_o_05_g_f_f_i1_b10110101_bv_8_unrealizable "realizable G (F (F (i1[t]:bv[8] = {181}:bv[8])))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_o_06_i1_0_u_f_f_i2_0_unrealizable "realizable (i1[t]:qlt > {0}:qlt) until (F (F (i2[t]:qlt > {0}:qlt)))." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_p_01_f_a1_u_a2_a2_r_a3 "realizable F (((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt)) && ((o2[t]:qlt > {0}:qlt) release (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_p_02_g_a1_a2_u_a3 "realizable G (((o1[t]:qlt > {0}:qlt) || (o2[t]:qlt > {0}:qlt)) until (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_p_03_f_a1_u_g_a2_a3 "realizable F ((! (o1[t]:qlt > {0}:qlt)) until (G ((o2[t]:qlt > {0}:qlt) && (o3[t]:qlt > {0}:qlt))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_p_04_f_a1_g_a2_f_a3 "realizable (F (o1[t]:qlt > {0}:qlt)) && (G (o2[t]:qlt > {0}:qlt)) && (F (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_p_05_f_a1_s_a2_u_g_a3 "realizable F (((o1[t]:qlt > {0}:qlt) since (o2[t]:qlt > {0}:qlt)) until (G (! (o3[t]:qlt > {0}:qlt))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_p_06_g_a1_w_a2_f_a3_a1 "realizable G (((o1[t]:qlt > {0}:qlt) weak_until (o2[t]:qlt > {0}:qlt)) && (F ((o3[t]:qlt > {0}:qlt) || (o1[t]:qlt > {0}:qlt))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_p_07_f_f_a1_f_a2_f_a3_f_a1 "realizable F (((F (o1[t]:qlt > {0}:qlt)) -> (F (o2[t]:qlt > {0}:qlt))) && ((F (o3[t]:qlt > {0}:qlt)) -> (F (o1[t]:qlt > {0}:qlt))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_p_08_f_f_a1_g_f_a2_a3 "realizable F ((F (o1[t]:qlt > {0}:qlt)) <-> (G (F ((o2[t]:qlt > {0}:qlt) && (o3[t]:qlt > {0}:qlt)))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_p_09_g_f_b1_sbf_f_g_f_o2_bv_8 "realizable (G (F (o1[t]:sbf = {X | (Y & Z)}:sbf))) && (F (G (F (o2[t]:bv[8] = {181}:bv[8]))))." ": T" REQUIRES ltlsynt)
# G F meets the goal past the reads back: T, or refused for now (see
# shape_n above)
add_repl_test(realizable_cmd-by_grammar-shape_p_10_a1_t_1_s_a2_t_2_u_g_f_a3_t_3 "realizable ((o1[t-1]:qlt > {0}:qlt) since (o2[t-2]:qlt > {0}:qlt)) until (G (F (o3[t-3]:qlt > {0}:qlt)))." "this statement beside a read before the current step is not supported yet|: T(\r|\n|$)" FAIL_REGEX ": F(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_p_11_f_a1_f_a2_u_a3_g_a3_w_a2 "realizable F ((o1[t]:qlt > {0}:qlt) ? (F ((o2[t]:qlt > {0}:qlt) until (o3[t]:qlt > {0}:qlt))) : (G ((o3[t]:qlt > {0}:qlt) weak_until (o2[t]:qlt > {0}:qlt))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_p_12_f_f_f_a1_g_g_g_a2_f_g_f_a3 "realizable (F (F (F (o1[t]:qlt > {0}:qlt)))) && (G (G (G (o2[t]:qlt > {0}:qlt)))) && (F (G (F (o3[t]:qlt > {0}:qlt))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_01_f_a1_a1_u_a2_u_a2_s_a3_of_unary_u_as_u_left "realizable ((F (o1[t]:qlt > {0}:qlt)) || ((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt))) until ((o2[t]:qlt > {0}:qlt) since (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_02_g_a1_a2_r_a3_of_g_r_as_u_left_a1_as_right "realizable ((G (o1[t]:qlt > {0}:qlt)) && ((o2[t]:qlt > {0}:qlt) release (o3[t]:qlt > {0}:qlt))) until (o1[t]:qlt > {0}:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_03_a1_u_f_a2_a2_w_a3_of_f_w_as_u_right "realizable (o1[t]:qlt > {0}:qlt) until ((F (o2[t]:qlt > {0}:qlt)) ^^ ((o2[t]:qlt > {0}:qlt) weak_until (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_04_f_a1_g_a2_u_a2_s_a3_of_unary_as_u_left "realizable ((F (o1[t]:qlt > {0}:qlt)) -> (G (o2[t]:qlt > {0}:qlt))) until ((o2[t]:qlt > {0}:qlt) since (o3[t]:qlt > {0}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_05_a1_u_a2_f_a3_u_g_a1_a2_r_a3_and_combos "realizable ((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt) <- (F (o3[t]:qlt > {0}:qlt))) until ((G (o1[t]:qlt > {0}:qlt)) && ((o2[t]:qlt > {0}:qlt) release (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_06_f_a1_a1_u_a2_u_g_a2_a2_s_a3_and_as_u_operands "realizable ((F (o1[t]:qlt > {0}:qlt)) <-> ((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt))) until ((G (o2[t]:qlt > {0}:qlt)) || ((o2[t]:qlt > {0}:qlt) since (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_07_f_a1_a2_u_a3_r_g_a1_a2_w_a3 "realizable ((F (o1[t]:qlt > {0}:qlt)) || ((o2[t]:qlt > {0}:qlt) until (o3[t]:qlt > {0}:qlt))) release ((G (o1[t]:qlt > {0}:qlt)) && ((o2[t]:qlt > {0}:qlt) weak_until (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_08_g_a1_a1_u_a2_r_f_a3_a2_r_a3_and_as_r_operands "realizable ((G (o1[t]:qlt > {0}:qlt)) ^^ ((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt))) release ((F (o3[t]:qlt > {0}:qlt)) -> ((o2[t]:qlt > {0}:qlt) release (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_09_f_a1_a2_s_a3_w_g_a2_a1_t_a3 "realizable ((F (o1[t]:qlt > {0}:qlt)) && ((o2[t]:qlt > {0}:qlt) since (o3[t]:qlt > {0}:qlt))) weak_until ((G (o2[t]:qlt > {0}:qlt)) || ((o1[t]:qlt > {0}:qlt) trigger (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_10_f_a1_a1_r_a2_w_g_a3_a2_u_a3_and_as_w_operands "realizable ((F (o1[t]:qlt > {0}:qlt)) <- ((o1[t]:qlt > {0}:qlt) release (o2[t]:qlt > {0}:qlt))) weak_until ((G (o3[t]:qlt > {0}:qlt)) <-> ((o2[t]:qlt > {0}:qlt) until (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_11_a1_u_a2_f_a3_s_g_a1_a2_r_a3_and_as_s_operands "realizable (((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt)) || (F (o3[t]:qlt > {0}:qlt))) since ((G (o1[t]:qlt > {0}:qlt)) && ((o2[t]:qlt > {0}:qlt) release (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_12_f_a1_g_a2_s_a1_w_a2_f_a3_and_as_s_operands "realizable ((F (o1[t]:qlt > {0}:qlt)) ^^ (G (o2[t]:qlt > {0}:qlt))) since (((o1[t]:qlt > {0}:qlt) weak_until (o2[t]:qlt > {0}:qlt)) -> (F (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_13_f_a1_a2_w_a3_t_g_a2_a1_u_a3 "realizable ((F (o1[t]:qlt > {0}:qlt)) || ((o2[t]:qlt > {0}:qlt) weak_until (o3[t]:qlt > {0}:qlt))) trigger ((G (o2[t]:qlt > {0}:qlt)) && ((o1[t]:qlt > {0}:qlt) until (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_14_g_a1_a1_s_a2_t_f_a3_a2_t_a3_and_as_t_operands "realizable ((G (o1[t]:qlt > {0}:qlt)) <- ((o1[t]:qlt > {0}:qlt) since (o2[t]:qlt > {0}:qlt))) trigger ((F (o3[t]:qlt > {0}:qlt)) <-> ((o2[t]:qlt > {0}:qlt) trigger (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_15_g_f_a1_a1_u_a2_u_a2_s_a3_user_example_wrapped_in_g "realizable G (((F (o1[t]:qlt > {0}:qlt)) || ((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt))) until ((o2[t]:qlt > {0}:qlt) since (o3[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_16_f_g_a1_a2_r_a3_w_a1_u_a2_f_a3_wrapped_in_f "realizable F ((((G (o1[t]:qlt > {0}:qlt)) && ((o2[t]:qlt > {0}:qlt) release (o3[t]:qlt > {0}:qlt)))) weak_until (((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt)) || (F (o3[t]:qlt > {0}:qlt))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_17_f_f_a1_a1_u_a2_u_a2_s_a3_g_a1_w_a2_combo_inside_f_at_depth_3 "realizable F ((((F (o1[t]:qlt > {0}:qlt)) || ((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt))) until ((o2[t]:qlt > {0}:qlt) since (o3[t]:qlt > {0}:qlt))) && (G ((o1[t]:qlt > {0}:qlt) weak_until (o2[t]:qlt > {0}:qlt))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_18_sbf_type_f_b1_b1_u_b2_u_b2_s_b1_sbf_version_of_user_pattern "realizable ((F (o1[t]:sbf = {X | (Y & Z)}:sbf)) || ((o1[t]:sbf = {X | (Y & Z)}:sbf) until (o2[t]:sbf = {X & Y}:sbf))) until ((o2[t]:sbf = {X & Y}:sbf) since (o1[t]:sbf = {X | (Y & Z)}:sbf))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_19_f_a1_g_a2_a1_u_a2_u_a2_r_a3_f_a1 "realizable (((F (o1[t]:qlt > {0}:qlt)) && (G (o2[t]:qlt > {0}:qlt))) || ((o1[t]:qlt > {0}:qlt) until (o2[t]:qlt > {0}:qlt))) until (((o2[t]:qlt > {0}:qlt) release (o3[t]:qlt > {0}:qlt)) ^^ (F (o1[t]:qlt > {0}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_q_20_f_a1_g_a2_u_g_a3_a1_r_a2_s_f_a3_g_a1 "realizable ((F (o1[t]:qlt > {0}:qlt)) -> (G (o2[t]:qlt > {0}:qlt))) until (((G (o3[t]:qlt > {0}:qlt)) <- ((o1[t]:qlt > {0}:qlt) release (o2[t]:qlt > {0}:qlt))) since ((F (o3[t]:qlt > {0}:qlt)) <-> (G (o1[t]:qlt > {0}:qlt))))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_r_01_bf_add_f_f_f_o1_2_7_bv_8 "realizable F (F (F (o1[t]:bv[8] + {2}:bv[8] = {7}:bv[8])))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_r_02_bf_add_g_f_o1_3_8_bv_8 "realizable G (F (o1[t]:bv[8] + {3}:bv[8] = {8}:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_r_03_bf_sub_f_f_f_o1_2_3_bv_8 "realizable F (F (F (o1[t]:bv[8] - {2}:bv[8] = {3}:bv[8])))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_r_04_bf_sub_g_f_o1_1_4_bv_8 "realizable G (F (o1[t]:bv[8] - {1}:bv[8] = {4}:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_r_05_bf_mul_f_f_f_o1_3_6_bv_8 "realizable F (F (F (o1[t]:bv[8] * {3}:bv[8] = {6}:bv[8])))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_r_06_bf_mul_g_f_o1_2_4_bv_8 "realizable G (F (o1[t]:bv[8] * {2}:bv[8] = {4}:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_r_07_bf_div_f_f_f_o1_2_4_bv_8 "realizable F (F (F (o1[t]:bv[8] / {2}:bv[8] = {4}:bv[8])))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_r_08_bf_div_g_f_o1_3_2_bv_8 "realizable G (F (o1[t]:bv[8] / {3}:bv[8] = {2}:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_r_09_bf_mod_f_f_f_o1_3_1_bv_8 "realizable F (F (F (o1[t]:bv[8] % {3}:bv[8] = {1}:bv[8])))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_r_10_bf_mod_g_f_o1_5_2_bv_8 "realizable G (F (o1[t]:bv[8] % {5}:bv[8] = {2}:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_r_11_arithmetic_in_u_o1_2_5_u_o2_3_6_bv_8_realizable "realizable (o1[t]:bv[8] + {2}:bv[8] = {5}:bv[8]) until (o2[t]:bv[8] * {3}:bv[8] = {6}:bv[8])." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_r_12_mixed_arithmetic_ops_f_f_o1_1_5_o2_1_4_bv_8 "realizable F (F ((o1[t]:bv[8] + {1}:bv[8] = {5}:bv[8]) && (o2[t]:bv[8] - {1}:bv[8] = {4}:bv[8])))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_s_01_f_f_f_o1_sbf_1_bf_t_in_sbf "realizable F (F (F (o1[t]:sbf = 1)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_s_02_g_f_o1_sbf_1_bf_t_in_g_f "realizable G (F (o1[t]:sbf = 1))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_s_03_g_f_o1_bv_8_1_bv_8_typed_bf_t_in_bv "realizable G (F (o1[t]:bv[8] = 1:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_s_04_o1_sbf_1_u_o2_sbf_1_bf_t_on_both_sides_of_u "realizable (o1[t]:sbf = 1) until (o2[t]:sbf = 1)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_s_05_f_f_f_o1_sbf_0_bf_f_in_sbf "realizable F (F (F (o1[t]:sbf = 0)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_s_06_g_f_o1_sbf_0_bf_f_in_g_f "realizable G (F (o1[t]:sbf = 0))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_s_07_g_f_o1_bv_8_0_bv_8_typed_bf_f_in_bv "realizable G (F (o1[t]:bv[8] = 0:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_s_08_o1_sbf_0_s_o2_sbf_1_bf_f_and_bf_t_in_s "realizable (o1[t]:sbf = 0) since (o2[t]:sbf = 1)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_u_02_contradiction_g_o1_0_f_o1_1 "realizable G (o1[t] = 0) && F (o1[t] = 1)." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_u_03_boolean_false_spec "realizable G (o1[t] = 0 && o1[t] = 1)." ": F")
add_repl_test(realizable_cmd-by_grammar-shape_u_04_explicit_f_always_false "realizable G (F)." ": F")
add_repl_test(realizable_cmd-by_grammar-shape_u_05_output_must_equal_two_different_constants_simultaneously "realizable G (o1[t]:sbf = {1}:sbf && o1[t]:sbf = {0}:sbf)." ": F")
add_repl_test(realizable_cmd-by_grammar-shape_u_06_output_must_change_but_also_stay_the_same "realizable G ([t > 0] -> o1[t] = o1[t-1]) && F ([t > 0] && o1[t] != o1[t-1])." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_u_07_disjunction_of_contradictions "realizable G ((o1[t] = 0 && o1[t] = 1) || (o2[t] = 0 && o2[t] = 1))." ": F")
add_repl_test(realizable_cmd-by_grammar-shape_u_08_qlt_contradiction_o1_between_equal "realizable G (o1[t]:qlt > {1}:qlt && o1[t]:qlt < {1}:qlt)." ": F")
add_repl_test(realizable_cmd-by_grammar-shape_u_09_qlt_top_is_refused "realizable G (o1[t]:qlt < {top}:qlt)." "A qlt constant holds one rational" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(realizable_cmd-by_grammar-shape_u_10_g_o1_0_g_o1_0 "realizable G (o1[t] = 0) && G (o1[t] != 0)." ": F")
add_repl_test(realizable_cmd-by_grammar-shape_u_11_implication_contradiction_g_t_f "realizable G (T -> F)." ": F")
add_repl_test(realizable_cmd-by_grammar-shape_u_12_two_outputs_with_cross_dependency_cycle "realizable G (o1[t] = o2[t]) && G (o1[t] != o2[t])." ": F")
add_repl_test(realizable_cmd-by_grammar-shape_u_13_bv_contradiction_o1_bv_8_0_and_o1_bv_8_0 "realizable G (o1[t]:bv[8] = {0}:bv[8] && o1[t]:bv[8] != {0}:bv[8])." ": F")
add_repl_test(realizable_cmd-by_grammar-shape_u_14_contradictory_eventually_and_globally "realizable F (o1[t] = 1) && G (o1[t] = 0)." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-by_grammar-shape_u_15_f_f_always_unrealizable "realizable F (F)." ": F")

# ltl_qlt_bv (tests/unit/test_ltl_qlt_bv.cpp) -- VERDICT PORTION ONLY.

# ltl_qlt_bv: qlt_realizability
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_01_g_half "realizable G (o1[t]:qlt = {1/2}:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_02_g_two_thirds "realizable G (o1[t]:qlt = {2/3}:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_03_f_one_third "realizable F (o1[t]:qlt = {1/3}:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_04_g_open_interval_0_1 "realizable G (o1[t]:qlt > {0}:qlt && o1[t]:qlt < {1}:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_05_g_open_interval_half_three_quarters "realizable G (o1[t]:qlt > {1/2}:qlt && o1[t]:qlt < {3/4}:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_06_g_mirror_i1 "realizable G (o1[t]:qlt = i1[t]:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_07_g_mirror_lookback_i1 "realizable G ([t > 0] -> o1[t]:qlt = i1[t-1]:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_08_g_neq_i1 "realizable G (o1[t]:qlt != i1[t]:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_10_u_gt0_eq_half "realizable (o1[t]:qlt > {0}:qlt) until (o1[t]:qlt = {1/2}:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_11_g_half_or_two_thirds "realizable G (o1[t]:qlt = {1/2}:qlt || o1[t]:qlt = {2/3}:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_12_f_gt_third_and_g_lt1 "realizable F (o1[t]:qlt > {1/3}:qlt) && G (o1[t]:qlt < {1}:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_13_s_quarter_three_quarters "realizable (o1[t]:qlt = {1/4}:qlt) since (o1[t]:qlt = {3/4}:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_14_g_lookback_lt_strictly_increasing "realizable G ([t > 0] -> o1[t-1]:qlt < o1[t]:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_15_g_gt_lookback_increasing "realizable G ([t > 0] -> o1[t]:qlt > o1[t-1]:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_16_g_empty_interval_unreal "realizable G (o1[t]:qlt > {1}:qlt && o1[t]:qlt < {0}:qlt)." ": F")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_17_g_eq_i1_and_gt1_unreal "realizable G (o1[t]:qlt = i1[t]:qlt && o1[t]:qlt > {1}:qlt)." ": F")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_18_f_eq_i1_and_lt0_unreal "realizable F (o1[t]:qlt = i1[t]:qlt && o1[t]:qlt < {0}:qlt)." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_19_g_gt_i1_and_lt_i1_unreal "realizable G (o1[t]:qlt > i1[t]:qlt && o1[t]:qlt < i1[t]:qlt)." ": F")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_21_g_gt1_and_g_lt0_unreal "realizable G (o1[t]:qlt > {1}:qlt) && G (o1[t]:qlt < {0}:qlt)." ": F")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_22_g_eq_i1_and_f_neq_i1_unreal "realizable G (o1[t]:qlt = i1[t]:qlt) && F (o1[t]:qlt != i1[t]:qlt)." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_23_u_gt0_lt0_realizable_at_t0 "realizable (o1[t]:qlt > {0}:qlt) until (o1[t]:qlt < {0}:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_27_s_half_third_and_g_neq_third_unreal "realizable (o1[t]:qlt = {1/2}:qlt) since (o1[t]:qlt = {1/3}:qlt) && G (o1[t]:qlt != {1/3}:qlt)." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_28_r_gt0_lt0 "realizable (o1[t]:qlt > {0}:qlt) release (o1[t]:qlt < {0}:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_29_g_gt_and_lt_lookback_unreal "realizable G ([t > 0] -> o1[t]:qlt > o1[t-1]:qlt) && G ([t > 0] -> o1[t]:qlt < o1[t-1]:qlt)." ": F")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_30_g_ge_or_le_i1_tautology "realizable G (o1[t]:qlt >= i1[t]:qlt || o1[t]:qlt <= i1[t]:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_31_w_half_two_thirds "realizable (o1[t]:qlt = {1/2}:qlt) weak_until (o1[t]:qlt = {2/3}:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_32_g_neq_lookback_always_change "realizable G ([t > 0] -> o1[t]:qlt != o1[t-1]:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_33_u_i1_lookback2_lookback1 "realizable (o1[t+2]:qlt = i1[t]:qlt) until (o1[t+2]:qlt = i1[t+1]:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_34_f_g_half_eventually_constant "realizable F (G (o1[t]:qlt = {1/2}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_35_g_f_third_infinitely_often "realizable G (F (o1[t]:qlt = {1/3}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_36_s_gt_quarter_lt_three_quarters "realizable (o1[t]:qlt > {1/4}:qlt) since (o1[t]:qlt < {3/4}:qlt)." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_37_g_lookback_half_implies_two_thirds "realizable G ([t > 0] -> (o1[t-1]:qlt = {1/2}:qlt -> o1[t]:qlt = {2/3}:qlt))." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_39_g_neq_i1_and_neq_lookback "realizable G ([t > 0] -> (o1[t]:qlt != i1[t]:qlt && o1[t]:qlt != i1[t-1]:qlt))." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-qr_40_r_half_two_thirds "realizable (o1[t]:qlt = {1/2}:qlt) release (o1[t]:qlt = {2/3}:qlt)." ": T" REQUIRES ltlsynt)

# ltl_qlt_bv: bv_realizability
add_repl_test(realizable_cmd-ltl_qlt_bv-br_02_g_const_b11110000 "realizable G (o1[t]:bv[8] = {#b11110000}:bv[8])." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-br_03_f_const_255 "realizable F (o1[t]:bv[8] = {255}:bv[8])." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-br_04_g_neq_const_b10110101 "realizable G (o1[t]:bv[8] != {#b10110101}:bv[8])." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-br_05_g_mirror_i1 "realizable G (o1[t]:bv[8] = i1[t]:bv[8])." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-br_06_g_mirror_lookback_i1 "realizable G ([t > 0] -> o1[t]:bv[8] = i1[t-1]:bv[8])." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-br_07_g_neq_i1 "realizable G (o1[t]:bv[8] != i1[t]:bv[8])." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-br_08_u_b00001111_b11110000 "realizable (o1[t]:bv[8] = {#b00001111}:bv[8]) until (o1[t]:bv[8] = {#b11110000}:bv[8])." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-br_09_s_b10101010_b01010101 "realizable (o1[t]:bv[8] = {#b10101010}:bv[8]) since (o1[t]:bv[8] = {#b01010101}:bv[8])." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-br_10_g_const_lookback "realizable G ([t > 0] -> o1[t]:bv[8] = o1[t-1]:bv[8])." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-br_11_g_eq_i1_and_neq_const_unreal "realizable G (o1[t]:bv[8] = i1[t]:bv[8] && o1[t]:bv[8] != {#b10110101}:bv[8])." ": F")
add_repl_test(realizable_cmd-ltl_qlt_bv-br_12_g_eq_i1_and_f_neq255_and_g_i1_255_unreal "realizable G (o1[t]:bv[8] = i1[t]:bv[8]) && F (o1[t]:bv[8] != {255}:bv[8]) && G (i1[t]:bv[8] = {255}:bv[8])." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-br_13_g_neq_lookback_and_eq_lookback_unreal "realizable G ([t > 0] -> o1[t]:bv[8] != o1[t-1]:bv[8]) && G ([t > 0] -> o1[t]:bv[8] = o1[t-1]:bv[8])." ": F")
add_repl_test(realizable_cmd-ltl_qlt_bv-br_14_u_and_g_neq_unreal "realizable (o1[t]:bv[8] = {#b00000000}:bv[8]) until (o1[t]:bv[8] = {#b11111111}:bv[8]) && G (o1[t]:bv[8] != {#b11111111}:bv[8])." ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-br_15_g_eq_lookback_and_g_i1_neq_lookback_unreal "realizable G ([t > 0] -> o1[t]:bv[8] = i1[t-1]:bv[8]) && G ([t > 0] -> i1[t]:bv[8] != i1[t-1]:bv[8])." ": F")
add_repl_test(realizable_cmd-ltl_qlt_bv-br_16_g_const_or_const_choice "realizable G (o1[t]:bv[8] = {#b10110101}:bv[8] || o1[t]:bv[8] = {#b11110000}:bv[8])." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-br_17_f_g_const_255_eventually_constant "realizable F (G (o1[t]:bv[8] = {255}:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-br_18_g_f_const_b01010101_infinitely_often "realizable G (F (o1[t]:bv[8] = {#b01010101}:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-br_19_r_const5_b00001111 "realizable (o1[t]:bv[8] = {5}:bv[8]) release (o1[t]:bv[8] = {#b00001111}:bv[8])." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-br_20_g_neq_lookback_i1 "realizable G ([t > 0] -> o1[t]:bv[8] != i1[t-1]:bv[8])." ": T")

# ltl_qlt_bv: grammar_fuzz (GF-08/09/10 build an io_context manually, not migrated)
add_repl_test(realizable_cmd-ltl_qlt_bv-gf_01_depth1_qlt_neq_quarter "realizable G (o1[t]:qlt != {1/4}:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-gf_02_depth1_bv_neq_b10101010 "realizable G (o1[t]:bv[8] != {#b10101010}:bv[8])." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-gf_03_depth2_qlt_g_f_neq0_neq1 "realizable G (F (o1[t]:qlt != {0}:qlt && o1[t]:qlt != {1}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-gf_04_depth2_bv_f_g_const_b11001100 "realizable F (G (o1[t]:bv[8] = {#b11001100}:bv[8]))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-gf_05_depth3_qlt_g_f_g_half "realizable G (F (G (o1[t]:qlt = {1/2}:qlt)))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-gf_06_nested_u_qlt_quarter_half_three_quarters "realizable (o1[t]:qlt = {1/4}:qlt) until ((o1[t]:qlt = {1/2}:qlt) until (o1[t]:qlt = {3/4}:qlt))." ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-ltl_qlt_bv-gf_07_qlt_lookback2_lookback1 "realizable G ([t > 1] -> (o1[t]:qlt != o1[t-2]:qlt && o1[t]:qlt != o1[t-1]:qlt))." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-gf_08_multi_output_qlt_gt0_lt1 "realizable G (o1[t]:qlt > {0}:qlt && o2[t]:qlt < {1}:qlt)." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-gf_09_multi_output_bv_const_and_const "realizable G (o1[t]:bv[8] = {#b11110000}:bv[8] && o2[t]:bv[8] = {#b00001111}:bv[8])." ": T")
add_repl_test(realizable_cmd-ltl_qlt_bv-gf_10_s_nested_multi_output_qlt "realizable G ((o1[t]:qlt > {1/4}:qlt) since (o2[t]:qlt < {3/4}:qlt))." ": T" REQUIRES ltlsynt)

# After the initial step a two-bit stream cannot increase forever.
add_repl_test(realizable_cmd-bv-guarded_strict_increase_unrealizable "realizable G ([t > 0] -> o1[t]:bv[2] > o1[t-1]:bv[2])." ": F")

# Initial conditions of an outputs-only spec are hoisted to a step counter;
# the stream they fix stays free at every later step. The system owns every
# stream, so each of these is realizable exactly when it is satisfiable.
add_repl_test(realizable_cmd-initial_value_constant_stream_with_sometimes
	"realizable (always ([t > 0] -> (o1[0] = 0 && o1[t] = o1[t-1]))) && (sometimes o2[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-delay_chain_initial_conditions_sometimes
	"realizable (always ([t > 0] -> (o1[0] = 0 && o2[0] = 0 && o2[t] = o1[t-1]))) && (sometimes o2[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-delay_chain_initial_conditions_sometimes_neq
	"realizable (always ([t > 0] -> (o1[0] = 0 && o2[0] = 0 && o2[t] = o1[t-1]))) && (sometimes o2[t] != 0)" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-delay_chain_initial_conditions_sometimes_first_stage
	"realizable (always ([t > 0] -> (o1[0] = 0 && o2[0] = 0 && o2[t] = o1[t-1]))) && (sometimes o1[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-delay_chain_initial_conditions_sometimes_at_step_1
	"realizable (always ([t > 0] -> (o1[1] = 0 && o2[1] = 0 && o2[t] = o1[t-1]))) && (sometimes o2[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-delay_chain_initial_conditions_sometimes_lookback_2
	"realizable (always ([t > 1] -> (o1[0] = 0 && o2[0] = 0 && o2[t] = o1[t-2]))) && (sometimes o2[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-delay_chain_3_stages_initial_conditions_sometimes
	"realizable (always ([t > 0] -> (o1[0] = 0 && o2[0] = 0 && o3[0] = 0 && o2[t] = o1[t-1] && o3[t] = o2[t-1]))) && (sometimes o3[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-delay_chain_5_stages_initial_conditions_sometimes
	"realizable (always ([t > 0] -> (o1[0] = 0 && o2[0] = 0 && o3[0] = 0 && o4[0] = 0 && o5[0] = 0 && o2[t] = o1[t-1] && o3[t] = o2[t-1] && o4[t] = o3[t-1] && o5[t] = o4[t-1]))) && (sometimes o5[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-delay_chain_initial_conditions_sometimes_input_tautology
	"realizable (always ([t > 0] -> (o1[0] = 0 && o2[0] = 0 && o2[t] = o1[t-1] && (i1[t] = 0 || i1[t] != 0)))) && (sometimes o2[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-delay_chain_initial_conditions_sometimes_bv
	"realizable (always ([t > 0] -> (o1[0]:bv[8] = 0 && o2[0]:bv[8] = 0 && o2[t]:bv[8] = o1[t-1]:bv[8]))) && (sometimes o2[t]:bv[8] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-delay_chain_initial_conditions_sometimes_sbf
	"realizable (always ([t > 0] -> (o1[0]:sbf = 0 && o2[0]:sbf = 0 && o2[t]:sbf = o1[t-1]:sbf))) && (sometimes o2[t]:sbf = 1)" ": T" REQUIRES ltlsynt)
# the chain still carries the initial zero forward when o1 is pinned to it
add_repl_test(realizable_cmd-delay_chain_initial_conditions_pinned_source_unrealizable
	"realizable (always ([t > 0] -> (o1[0] = 0 && o2[0] = 0 && o2[t] = o1[t-1] && o1[t] = 0))) && (sometimes o2[t] = 1)" ": F" REQUIRES ltlsynt)
# the environment keeps i1 away from 0
add_repl_test(realizable_cmd-delay_chain_initial_conditions_sometimes_input_unrealizable
	"realizable (always ([t > 0] -> (o1[0] = 0 && o2[0] = 0 && o2[t] = o1[t-1]))) && (sometimes (o2[t] = 1 && i1[t] = 0))" ": F" REQUIRES ltlsynt)

# The environment picks each input after the history is fixed. o2[t] is
# o1[t-1], fixed a step before i1[t], so o2 cannot be made to meet i1; the
# synthesis game played on the data shows it.
add_repl_test(realizable_cmd-data_check_history_fixed_before_input
	"realizable G ([t > 0] -> o2[t]:bv[1] = o1[t-1]:bv[1]) && G (F (o2[t]:bv[1] = i1[t]:bv[1]))" ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-data_check_past_atom_against_input
	"realizable G (o2[t]:bv[1] = 0) && G (F (!(i1[t-1]:bv[1] = o2[t-1]:bv[1])))" ": F" REQUIRES ltlsynt)
# o1 copies i1 one step later, so the same relation one step back is won.
add_repl_test(realizable_cmd-data_check_copy_of_past_input
	"realizable G ([t > 0] -> o2[t]:bv[1] = o1[t-1]:bv[1]) && G (F (o2[t]:bv[1] = i1[t-1]:bv[1]))" ": T" REQUIRES ltlsynt)
# The relations make o1 repeat every six steps and flip every two, which no
# stream does; only a chain longer than the lookback window shows it, and
# the chain is blocked once the strategy loses against the data.
add_repl_test(realizable_cmd-data_check_chain_longer_than_window
	"realizable (always ([t > 1] -> (o2[t]:bv[1] = o1[t-2]:bv[1] && o3[t]:bv[1] = o2[t-2]:bv[1] && !(o1[t]:bv[1] = o3[t]:bv[1]) && o3[t-2]:bv[1] = o1[t]:bv[1]))) && (sometimes ([t > 0] && o1[t-1]:bv[1] = 1))" ": F" REQUIRES ltlsynt)
# A claim over an input the strategy cannot see is observed: set o1 to the
# input seen at the step before, or output the terminal constant at once.
add_repl_test(realizable_cmd-data_check_observed_copy_then_check
	"realizable (always ([t > 0] -> (o2[0]:bv[1] = 1 && o2[t]:bv[1] = o1[t-1]:bv[1]))) && (sometimes ([t > 0] && i1[t-1]:bv[1] = o1[t-1]:bv[1]))" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-data_check_observed_until_past_input
	"realizable (o1[t+1]:sbf = i1[t]:sbf) until (o1[t+1]:sbf = {X&Y}:sbf)" ": T" REQUIRES ltlsynt)
# The claim o1[t] = i1[t-1] cannot be forced whenever its edge fires, since
# the history has decided i1[t-1]: it gets an observation, and the observed
# pass decides what the data game on codes alone
# (TAU_TEST_DATA_GAME_NO_FORMULAS, a hook of the tests) leaves open
add_repl_test(realizable_cmd-observed_pass_decides_until_past_input
	"realizable (o1[t+1]:sbf = i1[t]:sbf) until (o1[t+1]:sbf = {X&Y}:sbf)" ": T"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|data game"
	REQUIRES ltlsynt ENV TAU_LTL_FIXPOINT_ROUTE=off TAU_TEST_DATA_GAME_NO_FORMULAS=1)

# The synthesis game played on the data decides what the abstraction over
# the atoms leaves open or rejects: inputs are picked by the environment at
# each step, after the history, and outputs after them.
add_repl_test(realizable_cmd-data_game_history_fixed_before_input_tau
	"realizable G ([t > 0] -> o2[t] = o1[t-1]) && G (F (o2[t] = i1[t]))" ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-data_game_delayed_copy_of_past_input
	"realizable (always ([t > 0] -> (o1[1]:bv[1] = 1 && o2[t]:bv[1] = o1[t-1]:bv[1]))) && (sometimes ([t > 0] && i1[t-1]:bv[1] = o2[t]:bv[1]))" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-data_game_value_fixed_two_steps_before_input
	"realizable (always ([t > 0] -> (o1[0]:bv[1] = 0 && o1[t]:bv[1] = o2[t-1]:bv[1]))) && (sometimes ([t > 0] && i1[t-1]:bv[1] = o1[t-1]:bv[1]))" ": F" REQUIRES ltlsynt)
# no input sequence avoids i1[t-1] = i1[t] || i1[t-1] = 1 for two steps
add_repl_test(realizable_cmd-data_game_unavoidable_input_goal
	"realizable (sometimes ([t > 0] && o2[t]:bv[1] = i2[t-1]:bv[1])) && (sometimes ([t > 0] && (i1[t-1]:bv[1] = i1[t]:bv[1] || i1[t-1]:bv[1] = 1)))" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-data_game_unavoidable_input_goal_ltl
	"realizable (T U (o2[t+1]:bv[1] = i2[t]:bv[1])) && (T U ((i1[t]:bv[1] = i1[t+1]:bv[1] || i1[t]:bv[1] = 1)))" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-data_game_mirrored_input_goal
	"realizable (always (o2[1]:bv[1] = 0 && o2[0]:bv[1] = 0 && o1[t]:bv[1] = i1[t]:bv[1])) && (sometimes ([t > 0] && (!(o1[t]:bv[1] = 1) || i1[t-1]:bv[1] = 1)))" ": T" REQUIRES ltlsynt)
# the always part reads two steps back, so the goal holds during its warm-up
add_repl_test(realizable_cmd-data_game_outputs_goal_in_warm_up
	"realizable (always ([t > 1] -> ((o1[0] = 1 || o2[0] = 1) && o2[t] = o1[t-1] && (o2[t-1] = 1 && o2[t-1] = o1[t-1]) && !(o1[t-2] = 0)))) && (sometimes ([t > 0] && o1[t] = o2[t-1]))" ": T" REQUIRES ltlsynt)
# o2 is always 1, so the environment keeps i2 at 0
add_repl_test(realizable_cmd-data_game_constant_output_against_input
	"realizable (always ([t > 0] -> o2[t-1]:bv[1] = 1)) && (sometimes i2[t]:bv[1] = o2[t]:bv[1])" ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-data_game_constant_output_against_input_ltl
	"realizable (G ([t > 0] -> o2[t-1]:bv[1] = 1)) && (T U (i2[t]:bv[1] = o2[t]:bv[1]))" ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-data_game_sat_ltl_spelling
	"sat (G ([t > 0] -> o2[t-1]:bv[1] = 1)) && (T U (i2[t]:bv[1] = o2[t]:bv[1]))" ": F" REQUIRES ltlsynt)
# Over the default type these streams are read only through equalities, so
# the game is played on codes of the values: o2 and o3 repeat o1 two steps later, and o3
# is o1 two steps back, so o3[t-1] = 1 && o2[t] = o3[t-1] never holds.
add_repl_test(realizable_cmd-data_game_equalities_over_default_type
	"realizable (always ([t > 1] -> (o1[0] = 1 && o3[0] = 0 && o2[t] = o1[t-2] && o3[t] = o2[t-2] && o3[t-2] = o1[t-2]))) && (sometimes ([t > 0] && (o3[t-1] = 1 && o2[t] = o3[t-1])))" ": F" REQUIRES ltlsynt)

# An abstraction over the atoms without a winning strategy is no proof: its
# consistency constraints quantify the inputs universally, so they forbid
# i1[t] = o1[t-1], which the environment's i1 can make true. With o1 = 0
# every i1 meets one of the four atoms a step later; the game on the values
# of bv[2] decides it.
add_repl_test(realizable_cmd-abstraction_without_strategy_input_after_output
	"realizable F ([t > 0] && (i1[t]:bv[2] = o1[t-1]:bv[2] || i1[t]:bv[2] = o1[t-1]:bv[2]' || i1[t]:bv[2] = { 1 }:bv[2] || i1[t]:bv[2] = { 2 }:bv[2]))" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-abstraction_without_strategy_sat_ltl_spelling
	"sat T U (i1[t+1]:bv[2] = o1[t]:bv[2] || i1[t+1]:bv[2] = o1[t]:bv[2]' || i1[t+1]:bv[2] = { 1 }:bv[2] || i1[t+1]:bv[2] = { 2 }:bv[2])" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-abstraction_without_strategy_sat_sometimes_spelling
	"sat sometimes ([t > 0] && (i1[t]:bv[2] = o1[t-1]:bv[2] || i1[t]:bv[2] = o1[t-1]:bv[2]' || i1[t]:bv[2] = { 1 }:bv[2] || i1[t]:bv[2] = { 2 }:bv[2]))" ": T")
# the same once the abstraction's strategy is blocked for edges no data
# realizes and no strategy is left
add_repl_test(realizable_cmd-abstraction_refined_without_strategy
	"realizable (G (F (o1[t]:bv[2] = { 2 }:bv[2]))) && (G (F ((((o1[t+1]:bv[2] != i1[t]:bv[2] || i1[t+2]:bv[2] = o1[t+1]:bv[2]') && (o1[t]:bv[2] = i1[t]:bv[2] || o1[t+2]:bv[2] = 0))) W (o1[t]:bv[2] != i1[t+2]:bv[2]))))" ": T" REQUIRES ltlsynt)
# without the constants the environment picks an i1 outside both atoms
add_repl_test(realizable_cmd-abstraction_without_strategy_unrealizable
	"realizable F ([t > 0] && (i1[t]:bv[2] = o1[t-1]:bv[2] || i1[t]:bv[2] = o1[t-1]:bv[2]'))" ": F" REQUIRES ltlsynt)
# A value compared with the complement of another is read on codes of the
# pairs {v, v'}, so the game is played on the codes instead of on formulas.
add_repl_test(realizable_cmd-data_game_complement_codes
	"realizable (always ([t > 1] -> (o2[0] = 0 && (o1[t-1] = 1 -> o2[t] = 1) && i1[t-2] = o1[t]'))) && (sometimes ([t > 0] && (o1[t] = 1 && o2[t] = o2[t-1]'))) && (sometimes ([t > 0] && (o1[t-1] = i2[t-1])))" ": T" TIMEOUT 60 REQUIRES ltlsynt)

# A type with few elements read by arithmetic or by constants other than 0
# and 1 is played on its values: the environment keeps i1 odd, and o2 = 2 then meets o2 * i1 = 2
add_repl_test(realizable_cmd-data_game_bv_arithmetic_values
	"realizable (always ([t > 0] -> o2[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2])) && (sometimes (o2[t]:bv[2] * i1[t]:bv[2] = {2}:bv[2] || i1[t]:bv[2] = {0}:bv[2] || i1[t]:bv[2] = {2}:bv[2]))" ": T" REQUIRES ltlsynt)

# A bitvector stream of more than 4 bits is played on its bits, each
# comparison a circuit over them: i1[t] + i1[t-1] never exceeds 1 when the
# environment keeps i1 at 0
add_repl_test(realizable_cmd-data_game_bv_bits_sum_of_inputs
	"realizable (G ({1}:bv[8] = o1[t]:bv[8])) && (F ([t > 0] && o1[t]:bv[8] < (i1[t]:bv[8] + i1[t-1]:bv[8])))" ": F" REQUIRES ltlsynt)
# o1 falls by at least 2 a step, wrapping around 0, and meets 3
add_repl_test(realizable_cmd-data_game_bv_bits_falling_output
	"realizable (always ([t > 0] -> ((o1[t]:bv[8] + {1}:bv[8]) < o1[t-1]:bv[8]))) && (sometimes ([t > 0] && {3}:bv[8] = o1[t-1]:bv[8]))" ": T" REQUIRES ltlsynt)
# 3 is invertible modulo 2^16, so o2 meets the goal at step 0, before the
# always part starts
add_repl_test(realizable_cmd-data_game_bv_bits_product_by_constant
	"realizable (always ([t > 0] -> o2[t]:bv[16] = o1[t-1]:bv[16] + i1[t]:bv[16])) && (sometimes o2[t]:bv[16] * {3}:bv[16] = {1000}:bv[16] + i1[t]:bv[16])" ": T" REQUIRES ltlsynt)
# against i1 = 4094 only o1 = 4095 is above it, one more than i1
add_repl_test(realizable_cmd-data_game_bv_bits_difference_with_past_input
	"realizable (always (o1[t]:bv[12] > i1[t]:bv[12] || i1[t]:bv[12] = {4095}:bv[12])) && (sometimes ([t > 0] && o1[t]:bv[12] - i1[t-1]:bv[12] = {2}:bv[12]))" ": F" REQUIRES ltlsynt)
# o1 cannot fall forever through 8-bit values; the unrolling that finds it
# out is decided on the bits of the values
add_repl_test(realizable_cmd-bv_falling_output
	"realizable (G ([t > 0] -> ((o1[t]:bv[8] < o1[t-1]:bv[8]) && (({4}:bv[8] * o1[t-1]:bv[8]) < o1[t]:bv[8])))) && (F ([t > 0] && ({7}:bv[8] * o1[t-1]:bv[8]) != {7}:bv[8]))" ": F")
if(TEST "test_repl-realizable_cmd-bv_falling_output")
	set_tests_properties("test_repl-realizable_cmd-bv_falling_output"
		PROPERTIES TIMEOUT 120)
endif()

# Products of two 16-bit values: the regions keep the quantifiers the
# normalizer leaves standing and are decided whole. The environment keeps i1
# at 0, so o1 * o2 != 0 needs o1 != 0, and o1 <= 0 * o1 never holds.
add_repl_test(realizable_cmd-data_game_bv_closed_regions_wide_product
	"realizable (G (i1[t]:bv[16] != (o1[t]:bv[16] * o2[t]:bv[16]))) && (G (F (o1[t]:bv[16] <= (i1[t]:bv[16] * o1[t]:bv[16]))))" ": F")
# no inputs: the system picks every value, products of two 12-bit values of
# different steps among them; its slowest question needs 6 to 8 s alone and
# over 10 s under a loaded test run. With no limit the game is decided: it
# takes 100 s in release and 130 s unoptimized alone, and more under load.
add_repl_test(realizable_cmd-data_game_bv_closed_regions_product_of_steps
	"realizable (always ([t > 1] -> ((({955}:bv[12] * o1[t-2]:bv[12]) <= o1[t-1]:bv[12]) && (({2982}:bv[12] + o1[t]:bv[12]) <= o1[t]:bv[12])))) && (sometimes ([t > 0] && (o1[t-1]:bv[12] = {424}:bv[12]) && ({1900}:bv[12] != o1[t-1]:bv[12]))) && (sometimes ([t > 1] && (o1[t-2]:bv[12] * o1[t-1]:bv[12]) <= o1[t-1]:bv[12]))"
	": T" TIMEOUT 900 FAIL_REGEX "UNKNOWN" REQUIRES ltlsynt)

# A consistency question with a product of two 12-bit values stops on its
# time budget or, where the bits of the product fit the second attempt's
# table of 2^22 nodes within that budget, is decided there: T, since o1 = 1
# and o2 = 0 meet the right side of the until at the first step whatever
# i1 is. Never F, nor a hang.
add_repl_test(realizable_cmd-bv_budget_wide_product
	"realizable (((i1[t+1]:bv[12] = (o2[t]:bv[12] + o1[t+1]:bv[12])) && (o2[t+1]:bv[12] != i1[t+1]:bv[12])) U ((i1[t+1]:bv[12] = o2[t]:bv[12]) || ((o2[t+1]:bv[12] * o1[t+1]:bv[12]) < (o1[t+1]:bv[12] + o1[t+1]:bv[12]))))"
	"%[0-9]+: T|bitvector time limit reached [(]bv-solve-timeout, 3 s[)]"
	FLAGS --bv-solve-timeout 3 NO_TRACE
	FAIL_REGEX "%[0-9]+: F|UNKNOWN" TIMEOUT 120)
# one with products of 8-bit values of different steps stops on its budget
add_repl_budget_test(realizable_cmd-bv_budget_products_of_steps
	"realizable (always ([t > 1] -> (((o2[t]:bv[8] * {1}:bv[8]) <= o1[t-1]:bv[8]) && (o1[t-2]:bv[8] = i1[t-1]:bv[8])))) && (sometimes ([t > 1] && (((o2[t]:bv[8] - o2[t-1]:bv[8]) != (o1[t]:bv[8] * o2[t-2]:bv[8])) || ((o1[t-1]:bv[8] * {3}:bv[8]) < (i1[t-2]:bv[8] * i1[t-1]:bv[8]))))) && (sometimes ([t > 1] && ((o2[t]:bv[8] != (i1[t-2]:bv[8] + {2}:bv[8])) || ((o2[t]:bv[8] * o1[t-2]:bv[8]) != i1[t]:bv[8]))))")

# Streams of a dense order read through order comparisons are played on the
# order type of the window: how its values and the constants compare.
# The environment keeps i1 decreasing below o1[t-1], so o1 never repeats.
add_repl_test(realizable_cmd-data_game_order_types_input_below_output
	"realizable (G (o1[t]:qlt <= i1[t]:qlt)) && (F ([t > 0] && ({0}:qlt != o2[t-1]:qlt && o1[t]:qlt = o1[t-1]:qlt)))" ": F" REQUIRES ltlsynt)
# the environment keeps i1 constant
add_repl_test(realizable_cmd-data_game_order_types_until_input_changes
	"realizable (({1/2}:qlt > i1[t+1]:qlt) U (i1[t+1]:qlt != i1[t]:qlt))" ": F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-data_game_order_types_constant_input_below_one
	"realizable (always ([t > 0] -> {0}:qlt = o1[t-1]:qlt)) && (sometimes ([t > 0] && (i1[t-1]:qlt = i1[t-1]:qlt || i1[t]:qlt < o1[t-1]:qlt))) && (sometimes ([t > 0] && (i1[t-1]:qlt != i1[t]:qlt || {1}:qlt <= i1[t]:qlt)))" ": F" REQUIRES ltlsynt)
# an i1 at most 1 is copied into o1, which must stay above 1
add_repl_test(realizable_cmd-data_game_order_types_copied_input_above_one
	"realizable (always ([t > 0] -> (o1[t]:qlt = i1[t-1]:qlt && {1}:qlt < o1[t-1]:qlt))) && (sometimes ([t > 1] && o1[t]:qlt <= o1[t-2]:qlt))" ": F" REQUIRES ltlsynt)
# o2 stays below 1 and o1 climbs from 0 to 1/2 over two steps
add_repl_test(realizable_cmd-data_game_order_types_outputs_climb
	"realizable (always ([t > 0] -> o2[t-1]:qlt < {1}:qlt)) && (sometimes ([t > 0] && ({1/2}:qlt <= o1[t]:qlt && o1[t-1]:qlt <= o2[t]:qlt))) && (sometimes ([t > 0] && o1[t-1]:qlt != o2[t]:qlt))" ": T" REQUIRES ltlsynt)

# A stream of a small type read only through equalities has too few values
# for equality codes; the data game codes it by its bits instead.
add_repl_test(realizable_cmd-data_game_small_type_equalities
	"realizable (G(F(o1[t]:bv[2] = i1[t-1]:bv[2]))) && (G(F(o2[t]:bv[2] = i1[t-2]:bv[2]))) && (F(G(o2[t]:bv[2] != o1[t-1]:bv[2])))"
	"REALIZABLE \\(data game\\)"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNREALIZABLE|UNKNOWN" REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# The data game reads a skeleton of more than 30 propositions (33 here):
# nothing caps the propositions of a game.
# An unoptimized build needs minutes for this game.
add_repl_test(realizable_cmd-data_game_many_props
	"realizable G(F(o1[t]:bv[8] = i1[t]:bv[8])) && G(i1[t]:bv[8] = {1}:bv[8] -> o1[t]:bv[8] != {1}:bv[8]) && G(i1[t]:bv[8] = {2}:bv[8] -> o1[t]:bv[8] != {2}:bv[8]) && G(i1[t]:bv[8] = {3}:bv[8] -> o1[t]:bv[8] != {3}:bv[8]) && G(i1[t]:bv[8] = {4}:bv[8] -> o1[t]:bv[8] != {4}:bv[8]) && G(i1[t]:bv[8] = {5}:bv[8] -> o1[t]:bv[8] != {5}:bv[8]) && G(i1[t]:bv[8] = {6}:bv[8] -> o1[t]:bv[8] != {6}:bv[8]) && G(i1[t]:bv[8] = {7}:bv[8] -> o1[t]:bv[8] != {7}:bv[8]) && G(i1[t]:bv[8] = {8}:bv[8] -> o1[t]:bv[8] != {8}:bv[8]) && G(i1[t]:bv[8] = {9}:bv[8] -> o1[t]:bv[8] != {9}:bv[8]) && G(i1[t]:bv[8] = {10}:bv[8] -> o1[t]:bv[8] != {10}:bv[8]) && G(i1[t]:bv[8] = {11}:bv[8] -> o1[t]:bv[8] != {11}:bv[8]) && G(i1[t]:bv[8] = {12}:bv[8] -> o1[t]:bv[8] != {12}:bv[8]) && G(i1[t]:bv[8] = {13}:bv[8] -> o1[t]:bv[8] != {13}:bv[8]) && G(i1[t]:bv[8] = {14}:bv[8] -> o1[t]:bv[8] != {14}:bv[8]) && G(i1[t]:bv[8] = {15}:bv[8] -> o1[t]:bv[8] != {15}:bv[8]) && G(i1[t]:bv[8] = {16}:bv[8] -> o1[t]:bv[8] != {16}:bv[8])"
	"UNREALIZABLE \\(data game\\)" REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# The self-check of a realizable sbf verdict plays the data game's strategy,
# and decoding a step's values substitutes the values decided so far into
# the disequalities still to solve. One the substitution decided (true or
# false) was read as a disequality by the atomless solver, which crashed.
add_repl_test(realizable_cmd-sbf_decode_atom_decided_by_earlier_values
	"realizable G (F (((o1[t]:sbf | i1[t]:sbf) & (o2[t]:sbf)') != ((o1[t]:sbf)' | o2[t]:sbf)))"
	": T" FAIL_REGEX "Segmentation|Aborted|core dumped|Error" REQUIRES ltlsynt)

# The self-check runs the specification and reads its clauses on the trace.
# A time constraint in a clause that reads no step before t gives the run no
# warm-up, so the trace has o1 = 1 from step 0 on, as the clause asks.
add_repl_test(realizable_cmd-self_check_time_constraint_without_lookback
	"realizable always (o1[t]:sbf = 1 && ([t > 2] -> o2[t]:sbf = 1))"
	": T" FAIL_REGEX "UNKNOWN|violates|contradicts|Error" REQUIRES ltlsynt)

# With bv-widening an output equated with arithmetic keeps the low bits of the
# exact value (README, "Exact (widened) arithmetic mode"). The self-check
# reads each clause on the run as the decision does: both inputs at 255 make
# o1 254 for the sum, 1 for the product and 254 for the shift by 1, and each
# keeps its clause. The sometimes clause takes the verdict to the LTL
# pipeline, whose T the check reads.
add_repl_test(realizable_cmd-self_check_widened_sum
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] + i2[t]:bv[8] && sometimes o2[t]:bv[1] = 1"
	": T" FAIL_REGEX "UNKNOWN|violates|Error" FLAGS --bv-widening REQUIRES ltlsynt bv)
add_repl_test(realizable_cmd-self_check_widened_product
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] * i2[t]:bv[8] && sometimes o2[t]:bv[1] = 1"
	": T" FAIL_REGEX "UNKNOWN|violates|Error" FLAGS --bv-widening REQUIRES ltlsynt bv)
add_repl_test(realizable_cmd-self_check_widened_shift_by_constant
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] << {1}:bv[8] && sometimes o2[t]:bv[1] = 1"
	": T" FAIL_REGEX "UNKNOWN|violates|Error" FLAGS --bv-widening REQUIRES ltlsynt bv)
# Widening reads no qlt atom, so the check reads a qlt stream at its value as
# without widening. The run writes o1 without reading i1, and the check draws
# i1 as the algebra's 0 or 1, which no qlt point equals: pinned to it, each
# disjunct read false and the check found this tautology violated.
add_repl_test(realizable_cmd-self_check_widened_qlt_tautology
	"realizable G(i1[t]:qlt != {42}:qlt || i1[t]:qlt != {43}:qlt) && F(o1[t]:qlt = {1}:qlt)"
	": T" FAIL_REGEX "UNKNOWN|violates|Error" FLAGS --bv-widening REQUIRES ltlsynt)
# An uninterpreted constant is one value for the whole run, chosen before
# the first input (README "Parameters"). Under a liveness part the game
# chose it anew at every step, and these were answered T.
add_repl_test(realizable_cmd-constant_is_one_value
	"realizable (G (o1[t]:sbf = <:c>)) && (F (o1[t]:sbf = 0)) && (F (o1[t]:sbf = 1))"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-constant_is_one_value_under_sometimes
	"realizable (always o1[t]:sbf = <:c>) && (sometimes o1[t]:sbf = 0) && (sometimes o1[t]:sbf = 1)"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-constant_cannot_alternate
	"realizable (G (o1[t]:sbf = <:c>)) && (G (F (o1[t]:sbf = 0))) && (G (F (o1[t]:sbf != 0)))"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-constant_of_type_tau_is_one_value
	"realizable (G (o1[t]:tau = <:c>)) && (F (o1[t]:tau = 0)) && (F (o1[t]:tau = 1))"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-two_constants_are_one_value_each
	"realizable (G (o1[t]:sbf = <:c>)) && (G (o2[t]:sbf = <:d>)) && (F (o1[t]:sbf = 0)) && (F (o2[t]:sbf = 1)) && (F (o1[t]:sbf = 1))"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
# a lookback elsewhere, covered from step 1; the constant is still one
# value from before step 0
add_repl_test(realizable_cmd-constant_is_one_value_beside_a_lookback
	"realizable (G ([t > 0] -> o2[t]:sbf = o2[t-1]:sbf)) && (F ((o1[t]:sbf = <:c>) && (<:c> = 0))) && (F ((o1[t]:sbf = <:c>) && (<:c> = 1)))"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
# what one value can do is still realizable
add_repl_test(realizable_cmd-constant_one_value_suffices
	"realizable (G (o1[t]:sbf = <:c>)) && (F (o1[t]:sbf = 0))"
	": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-two_constants_may_differ
	"realizable (G (o1[t]:sbf = <:c>)) && (G (o2[t]:sbf = <:d>)) && (F (o1[t]:sbf != o2[t]:sbf))"
	": T" REQUIRES ltlsynt)
# the value is chosen before the first input: o1[0] = i1[0] needs it
# after; F over another output only sends the spec to the game
add_repl_test(realizable_cmd-constant_is_chosen_before_the_input
	"realizable (G (o1[t]:sbf = <:c>)) && (o1[0]:sbf = i1[0]:sbf) && (F (o2[t]:sbf = 1))"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-constant_after_the_input_control
	"realizable (G (o1[t]:sbf = i1[t]:sbf)) && (F (o2[t]:sbf = 1))"
	": T" REQUIRES ltlsynt)
# run plays the constant too; it stopped at step 0 with "write: the output
# key is not an io variable"
add_repl_test(realizable_cmd-run_holds_the_constant
	"o1:sbf := out console. run 3 steps (G (o1[t]:sbf = <:c>)) && (F (o1[t]:sbf = 0))."
	"o1\\[0\\] := 0.*o1\\[1\\] := 0.*o1\\[2\\] := 0"
	FAIL_REGEX "not an io variable|rror" REQUIRES ltlsynt)
# A constant a revision of a run of the data game brings is chosen once, at
# the revision, from the values the revised game is won for, and the game
# is played with it. The revision was skipped as undecided and the update
# was lost.
add_multiline_repl_test(realizable_cmd-revision_with_a_constant_chooses_it
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1.*o91\\[1\\] *:= 1.*o91\\[2\\] *:= 1"
	STDIN "run 3 steps (G (u[t] = i1[t])) && (G (F (o90[t]:sbf = 1))).\\n(G (o91[t]:sbf = <:c>)) && (F (o91[t]:sbf = 1))\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "o91\\[[12]\\] *:= 0|could not be decided|no update was performed|UNKNOWN"
	TIMEOUT 120 REQUIRES ltlsynt)
# the least value of a bitvector the revised game is won for; the run writes
# the number one of a bv[2] stream as { 1 }
add_multiline_repl_test(realizable_cmd-revision_with_a_bitvector_constant
	"<:k>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[2\\].*o92\\[1\\] *:= \\{ 1 \\}[\r\n].*o92\\[2\\] *:= \\{ 1 \\}[\r\n]"
	STDIN "run 3 steps (G (u[t] = i1[t])) && (G (F (o90[t]:bv[1] = {1}:bv[1]))).\\n(G (o92[t]:bv[2] = <:k>:bv[2])) && (F (o92[t]:bv[2] != 0))\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "o92\\[[12]\\] *:= 0|could not be decided|no update was performed|UNKNOWN"
	TIMEOUT 120 REQUIRES ltlsynt)
# no value wins the revised game: the update is refuted, not undecided,
# and no value is chosen. Here the update alone is unsat for every value of
# <:c> (o91 cannot be 1 once and 0 once while it equals one constant), so
# as a tau constant it is 0 and u = i1 solves to 0: the run refuses the rule
# by that warning before any revised game is played.
add_multiline_repl_test(realizable_cmd-revision_with_a_constant_no_value_wins
	"the updated specification is unsat; no update was performed|update rule was provided on input stream i1 but the update stream u solved to 0; the rule was not applied"
	STDIN "run 3 steps (G (u[t] = i1[t])) && (G (F (o90[t]:sbf = 1))).\\n(G (o91[t]:sbf = <:c>)) && (F (o91[t]:sbf = 1)) && (F (o91[t]:sbf = 0))\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "o91\\[[0-9]+\\] *:=|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |could not be decided|UNKNOWN"
	TIMEOUT 120 REQUIRES ltlsynt)

# An uninterpreted constant is a symbol of the signature: one value for the
# whole question, chosen once, before step 0 (README "Variables and
# uninterpreted constants"). The game keeps it a free symbol of the formula,
# and a run chooses its value once, before the first step, from the values
# the game is won for. It was held in a hidden output `always w[t] = w[t-1]`,
# which every reader of the formula took for a stream of the user's.

# No implicit always: a formula of past operators only, and a since beside
# an always, speak of step 0, where [t = 0] holds, with a constant as
# without one. Under always the first fails at step 1, and the since asks
# o1 = 1 from step 1 on, which G o1 = 0 breaks.
add_repl_test(realizable_cmd-constant_keeps_a_past_formula_at_step_0
	"sat H ([t = 0] && <:c>:sbf = 0)"
	": T" FAIL_REGEX ": F|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-constant_keeps_a_since_formula_at_step_0
	"sat (o1[t]:sbf = 1 S [t = 0]) && G (o1[t]:sbf = 0) && <:c>:sbf = 0"
	"%[0-9]+: T" FAIL_REGEX "%[0-9]+: F|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-constant_keeps_an_always_past_formula_an_invariant
	"sat G (H ([t = 0] && <:c>:sbf = 0))"
	": F" FAIL_REGEX ": T|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-constant_keeps_an_always_since_formula_an_invariant
	"sat (G (o1[t]:sbf = 1 S [t = 0])) && G (o1[t]:sbf = 0) && <:c>:sbf = 0"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|UNKNOWN" REQUIRES ltlsynt)
# with c = 1 and o1 = 1 at every step under always; the self-check of the
# strategy said it was violated, and the run wrote o1 = 0 at every step. The
# since read at step 0 (no implicit always) holds there whatever o1 is, so
# the run holds o1 at the value of c, either one.
add_repl_test(realizable_cmd-constant_beside_since_is_realizable
	"realizable (o1[t]:sbf = 1 S [t = 0]) && G (<:c>:sbf = o1[t]:sbf)"
	": T" FAIL_REGEX "UNKNOWN|: F" REQUIRES ltlsynt)
add_multiline_repl_test(realizable_cmd-run_of_a_constant_beside_since
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1.*o1\\[0\\] := 1.*o1\\[1\\] := 1.*o1\\[2\\] := 1.*o1\\[3\\] := 1|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0.*o1\\[0\\] := 0.*o1\\[1\\] := 0.*o1\\[2\\] := 0.*o1\\[3\\] := 0"
	STDIN "o1:sbf := out console. run 4 steps (o1[t]:sbf = 1 S [t = 0]) && G (<:c>:sbf = o1[t]:sbf).\\nq\\nq\\n"
	FAIL_REGEX "rror" REQUIRES ltlsynt)
add_multiline_repl_test(realizable_cmd-run_of_a_constant_beside_always_since
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1.*o1\\[0\\] := 1.*o1\\[1\\] := 1.*o1\\[2\\] := 1.*o1\\[3\\] := 1"
	STDIN "o1:sbf := out console. run 4 steps (G (o1[t]:sbf = 1 S [t = 0])) && G (<:c>:sbf = o1[t]:sbf).\\nq\\nq\\n"
	FAIL_REGEX ":= 0|rror" REQUIRES ltlsynt)
# The run counted the lag of the hidden output as a lookback: step 0 became
# a warm-up step, and o1[0] := 0 broke G o1[t] = <:c> beside o1[1] := a.
add_multiline_repl_test(realizable_cmd-run_holds_a_constant_from_step_0
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a \\}.*o1\\[0\\] := a.*o1\\[1\\] := a.*o1\\[2\\] := a"
	STDIN "o1:sbf := out console. run 3 steps (G o1[t]:sbf = <:c>:sbf) && (F o1[t]:sbf = {a}:sbf).\\nq\\nq\\n"
	FAIL_REGEX "o1\\[0\\] := 0|rror" REQUIRES ltlsynt)
# and it registered the hidden output in the session, where `defs` listed it
add_multiline_repl_test(realizable_cmd-run_of_a_constant_adds_no_stream
	"o1:sbf := out console"
	STDIN "o1:sbf := out console. run 3 steps (G o1[t]:sbf = <:c>:sbf) && (F o1[t]:sbf = {a}:sbf).\\nq\\ndefs\\nq\\n"
	FAIL_REGEX "w_ps|rror" REQUIRES ltlsynt)
# Over finite traces the lag of the hidden output was a warm-up step at
# which the system could end the trace: T, where each value gives F.
add_repl_test(realizable_cmd-finite_constant_is_one_value
	"set ltl-semantics finite. realizable G(i1[1]:bv[1] = <:c>)"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
# From PR #286: a disjunction of always statements over an input has no
# game operator, yet no single path of the safety pipeline decides it, so the
# game does (disjunction_needs_game). The constant must be 0 exactly when the
# first input is, which no value chosen before it can be.
add_repl_test(realizable_cmd-constant_before_the_input_under_a_disjunction
	"realizable G(o1[t] = <:c>) && (G(i1[0] = 0 && o1[0] = 0) || G(i1[0] != 0 && o1[0] != 0))"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
# CONTROL: the development branch gives this answer too.
add_repl_test(realizable_cmd-control_constant_before_the_input_in_one_invariant
	"realizable G(o1[t] = <:c> && (i1[0] = 0 <-> o1[0] = 0))"
	": F" FAIL_REGEX ": T")
add_repl_test(realizable_cmd-sat_constant_before_the_input_under_a_disjunction
	"sat G(o1[t] = <:c>) && (G(i1[0] = 0 && o1[0] = 0) || G(i1[0] != 0 && o1[0] != 0))"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-sbf_constant_before_the_input_under_a_disjunction
	"realizable G(o1[t]:sbf = <:c>) && (G(i1[0]:sbf = 0 && o1[0]:sbf = 0) || G(i1[0]:sbf != 0 && o1[0]:sbf != 0))"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-bv_constant_before_the_input_under_a_disjunction
	"realizable G(o1[t]:bv[2] = <:c>) && (G(i1[0]:bv[2] = 0 && o1[0]:bv[2] = 0) || G(i1[0]:bv[2] != 0 && o1[0]:bv[2] != 0))"
	": F" FAIL_REGEX ": T|UNKNOWN" REQUIRES ltlsynt)
# another output may follow the input beside the constant
# CONTROL: the development branch gives this answer too.
add_repl_test(realizable_cmd-control_constant_beside_a_disjunction
	"realizable G(o1[t]:sbf = <:c>) && (G(i1[0]:sbf = 0 && o2[0]:sbf = 0) || G(i1[0]:sbf != 0 && o2[0]:sbf != 0))"
	": T" REQUIRES ltlsynt)
# run takes the same route (the disjunction route of make_interpreter): it
# stopped at step 0 with "write: the output key is not an io variable". Both
# disjuncts give o1[0] = 0, so the constant is 0 at every step.
add_multiline_repl_test(realizable_cmd-run_holds_the_constant_under_a_disjunction
	"o1\\[0\\] := 0.*o1\\[1\\] := 0.*o1\\[2\\] := 0"
	STDIN "run 3 steps G(o1[t]:sbf = <:c>) && (G(i1[0]:sbf = 0 && o2[0]:sbf = 0 && o1[0]:sbf = 0) || G(i1[0]:sbf != 0 && o2[0]:sbf != 0 && o1[0]:sbf = 0)).\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "not an io variable|rror|unsat" REQUIRES ltlsynt)
# and it refuses the specification whose constant would follow the input
add_multiline_repl_test(realizable_cmd-run_refuses_a_constant_after_the_input
	"not executable"
	STDIN "run 2 steps G(o1[t]:sbf = <:c>) && (G(i1[0]:sbf = 0 && o1[0]:sbf = 0) || G(i1[0]:sbf != 0 && o1[0]:sbf != 0)).\\n1\\n1\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[0-9]\\] := |not an io variable" REQUIRES ltlsynt)
# the route of fixed steps the safety pipeline cannot execute (the step
# counter) holds the constant as well; it stopped with the same error
add_multiline_repl_test(realizable_cmd-run_holds_the_constant_beside_fixed_steps
	"o3\\[0\\] := 0.*o3\\[1\\] := 0.*o3\\[2\\] := 0.*o3\\[3\\] := 0"
	STDIN "run 4 steps (always ([t > 0] -> (o2[1] = 1 && o2[0] = 0 && o2[t] = o1[t-1] && o1[t-1] = 1 && o3[t]:sbf = <:c> && o3[0]:sbf = 0))).\\nq\\nq\\n"
	FAIL_REGEX "not an io variable|rror|unsat" REQUIRES ltlsynt)

# the constant is one value with the self-check off too
# CONTROL: the development branch gives this answer too.
add_repl_test(realizable_cmd-control_constant_is_one_value_without_self_check
	"set ltl-self-check-steps 0. realizable (G (o1[t]:sbf = <:c>)) && (F (o1[t]:sbf = 0)) && (F (o1[t]:sbf = 1))"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
# a run of a goal over a constant writes its rows
# CONTROL: the development branch gives this answer too.
add_multiline_repl_test(realizable_cmd-control_run_writes_rows_for_a_goal_over_a_constant
	"o1\\[0\\] := .*o1\\[1\\] := .*o1\\[2\\] := "
	STDIN "run 3 steps F (o1[t]:sbf = <:c>).\\nq\\nq\\n"
	FAIL_REGEX "not an io variable|rror" REQUIRES ltlsynt)

# The self-check read the run with each comparison's constant free:
# `!(o1[t] = <:c>)` read as "no value of c is o1[t]", a violation of a
# strategy that keeps o1 = c'.
add_repl_test(realizable_cmd-self_check_reads_the_constant_under_a_negation
	"realizable (always !(o1[t]:sbf = <:c>:sbf)) && (sometimes o2[t]:sbf = 1)"
	": T" FAIL_REGEX "UNKNOWN|: F" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-self_check_reads_the_constant_under_an_implication
	"realizable (always (o1[t]:sbf = <:c>:sbf -> o2[t]:sbf = 1)) && (sometimes o3[t]:sbf = 1)"
	": T" FAIL_REGEX "UNKNOWN|: F" REQUIRES ltlsynt)

# From the self-check branch of PR #286's stack: the self-check reads the run
# with the value the run chose for a constant. With the constant free in each
# comparison, `0 = <:c>` was satisfiable on its own beside `<:c> = 1`.
add_repl_test(realizable_cmd-self_check_reads_the_chosen_constant
	"realizable G(!(O(o1[t]:sbf = <:c>))) && G(o1[t]:sbf = 0) && G(<:c>:sbf = 1)"
	": T" FAIL_REGEX "UNKNOWN|: F" REQUIRES ltlsynt)
# CONTROL: the development branch gives this answer too.
add_repl_test(realizable_cmd-control_self_check_off_same_verdict
	"set ltl-self-check-steps 0. realizable G(!(O(o1[t]:sbf = <:c>))) && G(o1[t]:sbf = 0) && G(<:c>:sbf = 1)"
	": T" FAIL_REGEX "UNKNOWN|: F" REQUIRES ltlsynt)
# the clauses are taken from the formula as written, and a comparison reads
# the chosen value when it is evaluated. The verdict is T: `H [t = 0]` holds
# at step 0, and its conjunct has a future operator, so it is read at step 0.
# The formula reads no stream, so no program runs it and the self-check does
# not apply to it (self_check_applies): the answer is T unchecked. `run`
# chooses c = 0 and plays the formula with the value in it,
# `(H [t = 0] || F (0 != 0)) && G (0 = 0)`: there the future operator is
# gone, `H [t = 0]` is read as `G (H [t = 0])`, and `run` finds the
# specification unrealizable, as the development branch's `run` does.
# CONTROL: the development branch gives this answer too.
add_repl_test(realizable_cmd-control_self_check_classifies_before_the_constant_value
	"realizable (H [t = 0] || F (<:c>:sbf != 0)) && G(<:c>:sbf = 0)"
	": T" FAIL_REGEX "UNKNOWN|: F|contradicts itself" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-self_check_reads_a_free_constant_once
	"realizable G(!O(<:c>:sbf = 0 && <:c>:sbf = 1)) && G(o1[t]:sbf = 0)"
	": T" FAIL_REGEX "UNKNOWN|: F" REQUIRES ltlsynt)

# A zero first input needs c = 0, a nonzero one c = 1, and the constant is
# one value, chosen before any input: F for sat and realizable over every
# type. The constant was held only under a game operator, and this
# disjunction reaches the game later: devel answered T over sbf and tau.
foreach(_ty sbf tau bv1 bv8)
	if(_ty STREQUAL "bv1")
		set(_t "bv[1]")
	elseif(_ty STREQUAL "bv8")
		set(_t "bv[8]")
	else()
		set(_t "${_ty}")
	endif()
	# CONTROL over bv: the development branch answers F there too
	set(_control "")
	if(_ty MATCHES "^bv")
		set(_control "control_")
	endif()
	foreach(_cmd realizable sat)
		add_repl_test(realizable_cmd-${_control}${_cmd}_constant_before_a_first_input_${_ty}
			"${_cmd} always (o[t]:${_t} = <:c>) && (G(i[0]:${_t} = 0 && o[0]:${_t} = 0) || G(i[0]:${_t} != 0 && o[0]:${_t} = 1))"
			"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T" REQUIRES ltlsynt)
	endforeach()
endforeach()
# run refuses it before it reads an input; it read one and stopped with
# "the output key is not an io variable (value=<:c>)"
add_multiline_repl_test(realizable_cmd-run_refuses_a_constant_before_a_first_input
	"not executable: it is unrealizable"
	STDIN "run 1 steps always (o[t]:sbf = <:c>) && (G(i[0]:sbf = 0 && o[0]:sbf = 0) || G(i[0]:sbf != 0 && o[0]:sbf = 1)).\\n1\\nq\\nq\\n"
	FAIL_REGEX "i\\\\[0\\\\] :|:= |not an io variable" REQUIRES ltlsynt)

# From the update branch of PR #286 (d7b2a677e..266e813eb), on the run chosen values:

# A revision keeps the constants the run has chosen. The run kept its part as
# written, and a revision solved it again with the update: <:c>, chosen 0,
# went on as 1, and o1[1] with it. The update now reads the constant at its
# value, so one that needs another value is declined.
# (run-inputs branch) the input is read at the run's value of the
# constant before it reaches the update stream: an update the value
# makes false arrives as F, and no update is tried.
add_multiline_repl_test(realizable_cmd-update_cannot_choose_the_constant_again
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0.*o1\\[1\\] := 0"
	STDIN "run 2 steps always (u[t] = i1[t]) && G(o1[t]:sbf = <:c>)\\nG(o2[t]:sbf = <:c>) && o2[0]:sbf = 1\\nF\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1|o1\\[1\\] := 1|o2\\[1\\] :=|pdated specification")
# (run-inputs branch) the input is read at the run's value of the
# constant before it reaches the update stream: an update the value
# makes false arrives as F, and no update is tried.
add_multiline_repl_test(realizable_cmd-update_cannot_choose_the_bv_constant_again
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0.*o1\\[1\\] := 0"
	STDIN "run 2 steps always (u[t] = i1[t]) && G(o1[t]:bv[2] = <:c>)\\nG(o2[t]:bv[2] = <:c>) && o2[0]:bv[2] = {1}:bv[2]\\nF\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := [{] 1|o1\\[1\\] := [{] 1|o2\\[1\\] :=|pdated specification")
# (run-inputs branch) the input is read at the run's value of the
# constant before it reaches the update stream: an update the value
# makes false arrives as F, and no update is tried.
add_multiline_repl_test(realizable_cmd-update_cannot_choose_the_tau_constant_again
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0.*o1\\[1\\] := F"
	STDIN "run 2 steps always (u[t] = i1[t]) && G(o1[t]:tau = <:c>)\\nG(o2[t]:tau = <:c>) && o2[0]:tau = 1\\nF\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1|o1\\[1\\] := T|o2\\[1\\] :=|pdated specification")
# an update that agrees with the value is applied, and the constant is
# chosen once
add_multiline_repl_test(realizable_cmd-update_reads_the_chosen_constant
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0.*pdated specification.*o1\\[1\\] := 0.*o2\\[1\\] := 0"
	STDIN "run 2 steps always (u[t] = i1[t]) && G(o1[t]:sbf = <:c>)\\nG(o2[t]:sbf = <:c>)\\nF\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |no update")
# a constant an update names first is chosen with that update and kept: the
# second update chose it again, as 1
# (run-inputs branch) the input is read at the run's value of the
# constant before it reaches the update stream: an update the value
# makes false arrives as F, and no update is tried.
add_multiline_repl_test(realizable_cmd-constant_of_an_update_is_kept
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0.*o2\\[1\\] := 0.*o2\\[2\\] := 0"
	STDIN "run 3 steps always (u[t] = i1[t]) && G(o1[t]:sbf = 0)\\nG(o2[t]:sbf = <:c>)\\nG(o3[t]:sbf = <:c>) && o3[0]:sbf = 1\\nF\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1|o3\\[2\\] :=")
# A run the data game plays holds the constant in a hidden output. An update
# naming the constant was skipped whatever it asked; it reads the value the
# output has, so one that agrees is applied and one that contradicts is not.
# (run-inputs branch) the input is read at the run's value of the
# constant before it reaches the update stream: an update the value
# makes false arrives as F, and no update is tried.
add_multiline_repl_test(realizable_cmd-revision_reads_the_held_constant
	"o1\\[1\\] := 0.*o2\\[1\\] := 0"
	STDIN "run 2 steps always (u[t] = i1[t]) && G(o1[t]:bv[1] = <:c>) && F(o1[t]:bv[1] = 0)\\nG(o2[t]:bv[1] = <:c>)\\nF\\nq\\n"
	FAIL_REGEX "no update was performed|rror" REQUIRES ltlsynt)
# (run-inputs branch) the input is read at the run's value of the
# constant before it reaches the update stream: an update the value
# makes false arrives as F, and no update is tried.
add_multiline_repl_test(realizable_cmd-sbf_revision_reads_the_held_constant
	"o1\\[1\\] := 0.*o2\\[1\\] := 0"
	STDIN "run 2 steps always (u[t] = i1[t]) && G(o1[t]:sbf = <:c>) && F(o1[t]:sbf = 0)\\nG(o2[t]:sbf = <:c>)\\nF\\nq\\n"
	FAIL_REGEX "no update was performed|rror" REQUIRES ltlsynt)
# (run-inputs branch) the input is read at the run's value of the
# constant before it reaches the update stream: an update the value
# makes false arrives as F, and no update is tried.
add_multiline_repl_test(realizable_cmd-revision_cannot_contradict_the_held_constant
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0.*o1\\[1\\] := 0"
	STDIN "run 2 steps always (u[t] = i1[t]) && G(o1[t]:bv[1] = <:c>) && F(o1[t]:bv[1] = 0)\\nG(o2[t]:bv[1] = <:c>) && o2[0]:bv[1] = {1}:bv[1]\\nF\\nq\\n"
	FAIL_REGEX "o2\\[1\\] :=|Updated specification|could not be decided" REQUIRES ltlsynt)
# The run keeps a part as written, with the values of its constants beside
# it. Kept with the value in it, G(o1[t]:sbf & <:c> = 0) at <:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0 was T,
# and an update that does not touch o1 stopped the run writing o1: a revision
# rebuilds the streams from the parts.
# CONTROL: the development branch gives this answer too.
add_multiline_repl_test(realizable_cmd-control_update_keeps_an_output_the_constant_frees
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0.*o1\\[1\\] := 0.*o2\\[1\\] := 1.*o1\\[2\\] := 0.*o2\\[2\\] := 1"
	STDIN "run 3 steps always (u[t] = i1[t]) && G(o1[t]:sbf & <:c> = 0)\\nG(o2[t]:sbf = 1)\\nF\\nF\\nq\\n"
	FAIL_REGEX "no update|rror")
# A constant has one type. An update that names a constant of the run
# without determining its type gives it the default type tau; the update is
# declined with the advice to annotate it, where it chose the constant
# again (o2[1] := T beside <:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0).
# (run-inputs branch) the input itself is refused: one name, one type.
# (round 3, item 5c) the refusal does not end the run: the next line is
# read for the same step and the run goes on.
add_multiline_repl_test(realizable_cmd-update_names_the_constant_without_its_type
	"annotate the constant in the input with its type.*o1\\[0\\] *:= 0[\r\n].*o1\\[1\\] *:= 0[\r\n]"
	STDIN "run 2 steps always (u[t] = i1[t]) && G(o1[t]:sbf = <:c>)\\nG(o2[t] = <:c>) && o2[0] = 1\\nF\\nF\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1|o2\\[[0-9]\\] *:=|pdated specification|rror|Assertion|Segmentation fault|terminate called")
# (run-inputs branch) the input itself is refused: one name, one type.
add_multiline_repl_test(realizable_cmd-game_update_names_the_constant_without_its_type
	"annotate the constant in the input with its type"
	STDIN "run 2 steps always (u[t] = i1[t]) && G(o1[t]:sbf = <:c>) && F(o1[t]:sbf = 0)\\nG(o2[t] = <:c>) && o2[0] = 1\\nF\\nq\\n"
	FAIL_REGEX "o2\\[1\\] :=|pdated specification" REQUIRES ltlsynt)
# a run of the game that chose 1 for its constant: the update reads 1
add_multiline_repl_test(realizable_cmd-game_update_reads_a_nonzero_constant
	"o1\\[0\\] := 1.*pdated specification.*o1\\[1\\] := 1.*o2\\[1\\] := 1"
	STDIN "run 2 steps always (u[t] = i1[t]) && G(o1[t]:sbf = <:c>) && F(o1[t]:sbf = 1)\\nG(o2[t]:sbf = <:c>)\\nF\\nq\\n"
	FAIL_REGEX "no update was performed|o2\\[1\\] := 0|rror" REQUIRES ltlsynt)
# A revision decides with the constants at their values: G(o1[t] = <:c>) at
# <:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0 is G(o1[t] = 0), which the update G(o1[t] = 1) replaces. Read as
# written, the old part allowed <:c> = 1 beside the update, its value then
# killed the revision, and the update was declined; devel chose <:c> again.
add_multiline_repl_test(realizable_cmd-update_replaces_the_part_of_a_chosen_constant
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0.*pdated specification.*o1\\[1\\] := 1.*o1\\[2\\] := 1"
	STDIN "run 3 steps always (u[t] = i1[t]) && G(o1[t]:sbf = <:c>)\\nG(o1[t]:sbf = 1)\\nF\\nF\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1|no update|rror")
# The streams of a revision are those of the run and of the update as given:
# a value can drop a stream from a formula, and the run stopped writing it.
add_multiline_repl_test(realizable_cmd-update_writes_a_stream_its_constant_frees
	"o2\\[1\\] := 0.*o3\\[1\\] := 1.*o2\\[2\\] := 0.*o3\\[2\\] := 1"
	STDIN "run 3 steps always (u[t] = i1[t]) && G(o1[t]:sbf = 0)\\nG(o2[t]:sbf & <:c> = 0) && G(o3[t]:sbf = 1)\\nF\\nF\\nq\\n"
	FAIL_REGEX "no update|rror")
# CONTROL: the development branch gives this answer too.
add_multiline_repl_test(realizable_cmd-control_revision_keeps_the_streams_a_constant_frees
	"o1\\[1\\] := 0.*o2\\[1\\] := 1.*o5\\[1\\] := 0.*o1\\[2\\] := 0.*o2\\[2\\] := 1.*o5\\[2\\] := 0"
	STDIN "run 3 steps always (u[t] = i1[t]) && G(o1[t]:sbf & <:c> = 0) && G(i2[t]:sbf & <:c> = 0 || o5[t]:sbf = 1)\\nG(o2[t]:sbf = 1)\\nF\\nF\\nq\\n"
	FAIL_REGEX "no update|rror")
# CONTROL: the development branch gives this answer too.
add_multiline_repl_test(realizable_cmd-control_game_revisions_keep_an_output_the_constant_frees
	"o1\\[4\\] := .*o2\\[4\\] := .*o3\\[4\\] := .*o1\\[5\\] := .*o2\\[5\\] := .*o3\\[5\\] := "
	STDIN "run 6 steps always (u[t] = i1[t]) && G(o1[t]:sbf & <:c> = 0) && F(o4[t]:sbf = 1)\\nG(o2[t]:sbf = 1)\\nG(o3[t]:sbf = 1)\\nF\\nF\\nF\\nF\\nq\\n"
	FAIL_REGEX "no update|rror" REQUIRES ltlsynt)

# c13a-01: the update needs <:c> != 0 beside the kept o1 = <:c>; the run
# chose <:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0, so the update cannot be satisfied and is declined. Devel
# accepted it and printed <:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1.
# (run-inputs branch) the input is read at the run's value of the
# constant before it reaches the update stream: an update the value
# makes false arrives as F, and no update is tried.
add_multiline_repl_test(realizable_cmd-update_cannot_choose_a_nonzero_constant_again
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0.*o1\\[3\\] := 0"
	STDIN "run 4 steps always (o1[t]:sbf = <:c>:sbf && u[t] = i1[t]).\\nF\\nalways (o2[t]:sbf = <:c>:sbf && <:c>:sbf != 0)\\nF\\nF\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1|o2\\[[0-9]\\] :=|pdated specification")
# A patch the run cannot satisfy at its value of the constant is declined:
# o[t] & <:c> != 0 is false for every o at <:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0, whatever it replaces.
# Devel accepted it and chose <:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1.
# (run-inputs branch) the input is read at the run's value of the
# constant before it reaches the update stream: an update the value
# makes false arrives as F, and no update is tried.
add_multiline_repl_test(realizable_cmd-patch_false_at_the_chosen_constant_is_declined
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0.*o\\[2\\] := 0"
	STDIN "run 3 steps always (u[t] = i[t] && o[t]:sbf = <:c>).\\nF.\\nalways o[t]:sbf & <:c> != 0.\\nF.\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1|pdated specification")

# Review of the named values. 1: the abstraction lets the environment set
# a comparison with a constant step by step, so its loss is no F; c = 0
# wins. With a node table of one node (TAU_TEST_DATA_GAME_MAX_NODES, a hook
# of the tests) the data game over formulas decides it.
# CONTROL: the development branch gives this answer too (the first branch
# of this stack, 9a51bc784, did not).
add_repl_test(realizable_cmd-control_formula_game_with_a_constant_is_realizable
	"set ltl-self-check-steps 0. realizable G F(i1[t]:bv[1] <:c>:bv[1] = 0)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|UNKNOWN|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	ENV TAU_LTL_FIXPOINT_ROUTE=off TAU_TEST_DATA_GAME_MAX_NODES=1 REQUIRES ltlsynt)
# CONTROL: the development branch gives this answer too (the first branch
# of this stack, 9a51bc784, did not).
add_repl_test(realizable_cmd-control_input_and_constant_comparison_is_realizable
	"set ltl-self-check-steps 0. realizable G F(i1[t]:bv[1] <:c>:bv[1] = 0)"
	": T" FAIL_REGEX ": F|UNKNOWN" REQUIRES ltlsynt)
# 2: the solver returns a partial model of c = 0 || d = 0; the values are
# completed after solving and checked against the condition. Every model
# is right (c = 0 with d = 0 or 1, or d = 0); the rows follow the values.
set(_partial_rows "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:d>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o1\\[0\\] := 0[\r\n]+o2\\[0\\] := 0[\r\n]|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:d>(:[a-z]+(\\[[0-9]+\\])?)? := 1[\r\n].*o1\\[0\\] := 0[\r\n]+o2\\[0\\] := 1[\r\n]|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := [^\r\n]+[\r\n]+<:d>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o2\\[0\\] := 0[\r\n]")
set(_partial_wrong "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |<:d>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:d>(:[a-z]+(\\[[0-9]+\\])?)? := |<:c>(:[a-z]+(\\[[0-9]+\\])?)? := ([^0\r\n]|0[^\r\n])[^\r\n]*[\r\n]+<:d>(:[a-z]+(\\[[0-9]+\\])?)? := 1|o[0-9]\\[[2-9]\\] *:=|UNKNOWN|rror|specification is unsat|Assertion|Segmentation fault|terminate called")
add_multiline_repl_test(realizable_cmd-run_completes_a_partial_model
	"${_partial_rows}"
	STDIN "run 2 steps G(o1[t]:sbf = <:c>:sbf) && G(o2[t]:bv[1] = <:d>:bv[1]) && F(o3[t]:sbf = 1 && (<:c>:sbf = 0 || <:d>:bv[1] = 0)).\\nq\\n"
	FAIL_REGEX "${_partial_wrong}|o3\\[0\\] *:= [^1]" REQUIRES ltlsynt)
add_multiline_repl_test(realizable_cmd-safety_run_completes_a_partial_model
	"${_partial_rows}"
	STDIN "run 2 steps G(o1[t]:sbf = <:c>:sbf && o2[t]:bv[1] = <:d>:bv[1] && (<:c>:sbf = 0 || <:d>:bv[1] = 0)).\\nq\\n"
	FAIL_REGEX "${_partial_wrong}|not an io variable")
# 3: the default value is typed: {0} is a rational, the Boolean 0 is none
add_multiline_repl_test(realizable_cmd-run_gives_a_rational_constant_a_rational
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 0 \\}:qlt.*o1\\[0\\] := 0.*o1\\[1\\] := 0"
	STDIN "run 2 steps G(o1[t]:qlt = <:c>:qlt).\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |<:d>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:d>(:[a-z]+(\\[[0-9]+\\])?)? := |unsat|UNKNOWN|rror")
add_multiline_repl_test(realizable_cmd-game_run_gives_a_rational_constant_a_rational
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 0 \\}:qlt.*o1\\[0\\] := 0.*o2\\[0\\] := 1.*o1\\[1\\] := 0"
	STDIN "run 2 steps G(o1[t]:qlt = <:c>:qlt) && F(o2[t]:bv[1] != 0).\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |<:d>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:d>(:[a-z]+(\\[[0-9]+\\])?)? := |unsat|UNKNOWN|rror" REQUIRES ltlsynt)
# 4: a value is printed once the run accepts it; the first disjunct chose
# a value and was then rejected, after the value had been printed.
# (With several clauses the values are chosen before the clause, from the
# condition that some clause is executable, c = 1 || c = 0. Either value
# is right; the run writes the rows of its value, and prints it once.)
add_multiline_repl_test(realizable_cmd-run_prints_only_the_accepted_value
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o1\\[0\\] *:= 0[\r\n].*o1\\[1\\] *:= 0[\r\n]|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1[\r\n].*o1\\[0\\] *:= 1[\r\n].*o1\\[1\\] *:= 1[\r\n]"
	STDIN "run 2 steps (G(o1[t]:sbf = <:c>:sbf && <:c> = 1) && G(o2[t]:qlt = <:d>:qlt)) || G(o1[t]:sbf = <:c>:sbf && <:c> = 0).\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |<:d>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:d>(:[a-z]+(\\[[0-9]+\\])?)? := |<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o1\\[[0-9]\\] *:= 1|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1[\r\n].*o1\\[[0-9]\\] *:= 0|o1\\[[2-9]\\] *:=|rror|UNKNOWN|Assertion|Segmentation fault|terminate called")
# Under the least-model rule an sbf value other than 0 that the condition
# does not force is the least in the canonical order of sbf values over
# the atoms of the condition (choose_constant_values): of a and b, b, which
# leaves out the row a b' that a takes in. The cases below pin it in every
# session.
# 5: the value is a function of the specification: fresh, after other
# commands, whatever the order of independent conjuncts. Renamed, the
# value moves with the name the solver gives the default.
add_multiline_repl_test(realizable_cmd-constant_value_fresh
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ b \\}:sbf[\r\n]"
	STDIN "run 1 steps G(o[t]:sbf = <:c>:sbf && (<:c> = {a} || <:c> = {b})).\\nq\\n"
	FAIL_REGEX "UNKNOWN|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a \\}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |Assertion|Segmentation fault|terminate called")
add_multiline_repl_test(realizable_cmd-constant_value_primed
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ b \\}:sbf[\r\n]"
	STDIN "{de}:sbf.\\n{b}:sbf.\\nrun 1 steps G(o[t]:sbf = <:c>:sbf && (<:c> = {a} || <:c> = {b})).\\nq\\n"
	FAIL_REGEX "UNKNOWN|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a \\}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |Assertion|Segmentation fault|terminate called")
add_multiline_repl_test(realizable_cmd-constant_value_conjunct_order
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ b \\}:sbf[\r\n].*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ b \\}:sbf[\r\n]"
	STDIN "run 1 steps G((o1[t]:sbf = <:c>:sbf && (<:c> = {a} || <:c> = {b})) && o2[t]:sbf = {de}:sbf).\\nrun 1 steps G(o2[t]:sbf = {de}:sbf && (o1[t]:sbf = <:c>:sbf && (<:c> = {a} || <:c> = {b}))).\\nq\\n"
	FAIL_REGEX "UNKNOWN|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a \\}|Assertion|Segmentation fault|terminate called")
add_multiline_repl_test(realizable_cmd-constant_value_renamed
	"steps G[(]o[^\r\n]*<:a>:bv\\[2\\] &&.*<:a>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:b>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[2\\][\r\n].*steps G[(]o[^\r\n]*<:b>:bv\\[2\\] &&.*<:b>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:a>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[2\\][\r\n]"
	STDIN "run 1 steps G(o[t]:bv[2] = <:a>:bv[2] && <:a> != <:b>:bv[2]).\\nrun 1 steps G(o[t]:bv[2] = <:b>:bv[2] && <:b> != <:a>:bv[2]).\\nq\\n"
	FAIL_REGEX "rror|UNKNOWN")

# A member of a constant of a tuple type is a constant too: <:c>.a is one
# value, chosen before the first input, so it cannot follow i1[0]. It was
# flattened into a free variable `:c.a`, and these were T (review of the
# constants group). An annotation after the member path types the member.
add_repl_test(realizable_cmd-constant_member_before_the_input
	"type Pair = {a:sbf, b:sbf}. realizable G(o1[t]:sbf = <:c>.a:sbf) && (G(i1[0]:sbf = 0 && o1[0]:sbf = 0) || G(i1[0]:sbf != 0 && o1[0]:sbf != 0))"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-sat_constant_member_before_the_input
	"type Pair = {a:sbf, b:sbf}. sat G(o1[t]:sbf = <:c>.a:sbf) && (G(i1[0]:sbf = 0 && o1[0]:sbf = 0) || G(i1[0]:sbf != 0 && o1[0]:sbf != 0))"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)
add_repl_test(realizable_cmd-constant_member_is_a_constant
	"type Pair = {a:sbf, b:sbf}. n G(o1[t]:sbf = <:c>.a:sbf)"
	"<:c>[.]a" FAIL_REGEX "[^<]:c[.]a")
# the tuple type after a member path is not the member's type
add_repl_test(realizable_cmd-constant_member_annotated_with_its_tuple_type_refused
	"type Pair = {a:sbf, b:sbf}. n G(o1[t]:sbf = <:c>.a:Pair)"
	"Incompatible type information in <:c>[.]a, expected :sbf, found :Pair" NO_FAIL_REGEX)

# Review of round 2. The value of a constant is a
# function of the specification alone: the same after either primer, and
# through a history entry, whose printed order follows the session.
add_multiline_repl_test(realizable_cmd-constant_value_after_primer_a_via_history
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ b \\}:sbf[\r\n]"
	STDIN "{a}:sbf.\\nn G(o[t]:sbf = <:c>:sbf && (<:c> = {a} || <:c> = {b})).\\nrun 1 steps \\045.\\nq\\nq\\n"
	FAIL_REGEX "UNKNOWN|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a \\}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |Assertion|Segmentation fault|terminate called")
# (Devel chose a after this primer and b after the other; both take b
# now, the least of the two.)
add_multiline_repl_test(realizable_cmd-constant_value_after_primer_b_via_history
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ b \\}:sbf[\r\n]"
	STDIN "{b}:sbf.\\nn G(o[t]:sbf = <:c>:sbf && (<:c> = {a} || <:c> = {b})).\\nrun 1 steps \\045.\\nq\\nq\\n"
	FAIL_REGEX "UNKNOWN|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a \\}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |Assertion|Segmentation fault|terminate called")
# A value strictly between 0 and 1: the condition names no atom, so the
# least value is over x1, the splitter of 1: x1', whatever the session met
# before (devel gave a' after {a} and b' after {b}, and x1' in a fresh
# session).
foreach(_tag fresh a b)
	set(_primer "")
	if(NOT _tag STREQUAL "fresh")
		set(_primer "{${_tag}}:sbf.\\n")
	endif()
	add_multiline_repl_test(realizable_cmd-constant_strictly_inside_takes_the_least_${_tag}
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ x1' \\}:sbf[\r\n].*o\\[0\\] *:= x1'[\r\n]"
		STDIN "${_primer}run 1 steps G(o[t]:sbf = <:c>:sbf && <:c> != 0 && <:c> != 1).\\nq\\nq\\n"
	FAIL_REGEX "UNKNOWN|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |Assertion|Segmentation fault|terminate called")
endforeach()
# A block that reads a constant is the condition it places on the constant
# (the block-condition branch): the run chooses c from it, the least value
# other than 0 (a bitvector, so that the least is 1; over sbf a value other
# than 0 has no order and the run is refused), and writes it at every step.
# Decided with the constant free, the block let the run choose c := 0 and
# write 0,0,0 against the block's requirement at step 1; the named values
# alone refused the run.
add_multiline_repl_test(realizable_cmd-run_reads_the_condition_of_a_block
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[8\\][\r\n].*o\\[0\\] *:= \\{ 1 \\}[\r\n].*o\\[1\\] *:= \\{ 1 \\}[\r\n].*o\\[2\\] *:= \\{ 1 \\}[\r\n]"
	STDIN "run 3 steps G(o[t]:bv[8] = <:c>:bv[8] && ([t = 1] -> { <:c>:bv[8] != {0}:bv[8] }:tau != 0)).\\nq\\nq\\n"
	FAIL_REGEX "block of the specification|o\\[[3-9]\\] *:=|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |rror|UNKNOWN|unsat|Assertion|Segmentation fault|terminate called")
# Only legal points of the type: no rational equals the Boolean top. Any
# point other than 0 is right; the rows are points.
# CONTROL: the development branch gives a point too.
add_multiline_repl_test(realizable_cmd-control_rational_constant_takes_a_rational_point
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ -?[0-9]+(/[0-9]+)? \\}:qlt[\r\n].*o\\[0\\] := -?[0-9]+(/[0-9]+)?[\r\n].*o\\[1\\] := -?[0-9]+(/[0-9]+)?[\r\n]"
	STDIN "run 2 steps G(o[t]:qlt = <:c>:qlt && <:c> != {0}:qlt).\\nq\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 0 \\}|o\\[[0-9]\\] *:= 0[\r\n]|o\\[[2-9]\\] *:=|UNKNOWN|rror|unsat|Assertion|Segmentation fault|terminate called")
# Review of round 3, items 1, 2 and 4.
# 1. The same run after a session met a or b first: the condition c != 0
# && c != 1 takes its least value, in both sessions, in either order of the
# conjuncts. (Sorted by printed form, an earlier round chose a c after one
# primer and the union after the other; a later one refused the run.)
foreach(_met a b)
	add_multiline_repl_test(realizable_cmd-constant_value_same_after_primer_${_met}
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ [^}\r\n]+ \\}:sbf[\r\n]"
		STDIN "p(x) := x = {${_met}}:sbf.\\nrun 1 steps G(o[t]:sbf=<:c> && <:c>!=0 && <:c>!=1 && o2[t]:sbf={a|b}:sbf && o3[t]:sbf={ac}:sbf).\\nq\\n"
	FAIL_REGEX "UNKNOWN|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |Assertion|Segmentation fault|terminate called")
	add_multiline_repl_test(realizable_cmd-constant_value_same_after_primer_${_met}_swapped
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ [^}\r\n]+ \\}:sbf[\r\n]"
		STDIN "p(x) := x = {${_met}}:sbf.\\nrun 1 steps G(o[t]:sbf=<:c> && <:c>!=0 && <:c>!=1 && o3[t]:sbf={ac}:sbf && o2[t]:sbf={a|b}:sbf).\\nq\\n"
	FAIL_REGEX "UNKNOWN|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |Assertion|Segmentation fault|terminate called")
endforeach()
# 2. A constant of a dense order is one point. The interval written in the
# text is no candidate for it: taken as the value, no output equals it.
# CONTROL: devel emits a point inside too. Every integer is outside the
# open interval (2,3).
add_multiline_repl_test(realizable_cmd-control_rational_constant_is_no_interval
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ [0-9]+(/[0-9]+)? \\}:qlt[\r\n].*o\\[0\\] *:= [0-9]+(/[0-9]+)?[\r\n]"
	STDIN "run 1 steps G(o[t]:qlt=<:c> && <:c> > {2}:qlt && <:c> < {3}:qlt).\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ \\(|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ -?[0-9]+ \\}|rror|UNKNOWN|unsat|Assertion|Segmentation fault|terminate called")
# 4. The constants in the order of the text: a takes 0 first, which leaves
# b only values strictly between 0 and 1, of which it takes the least
# (devel printed no value of the constants, and a later round refused the
# run).
add_multiline_repl_test(realizable_cmd-constants_in_text_order
	"<:a>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:b>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ [^}\r\n]+ \\}:sbf[\r\n]"
	STDIN "run 1 steps F(o[t]:sbf=1 && (<:a>:sbf!=0 || (<:b>:sbf!=0 && <:b>!=1))).\\nq\\n"
	FAIL_REGEX "UNKNOWN|<:a>(:[a-z]+(\\[[0-9]+\\])?)? := [^0]|Assertion|Segmentation fault|terminate called" REQUIRES ltlsynt)
add_multiline_repl_test(realizable_cmd-safety_constants_in_text_order
	"<:a>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:b>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ x1' \\}:sbf[\r\n]"
	STDIN "run 1 steps G(o[t]:sbf=<:a> && o2[t]:sbf=<:b> && (<:a>!=0 || (<:b>!=0 && <:b>!=1))).\\nq\\n"
	FAIL_REGEX "UNKNOWN|<:a>(:[a-z]+(\\[[0-9]+\\])?)? := [^0]|Assertion|Segmentation fault|terminate called")
# CONTROL (the development branch runs it too; the tip before this round
# refused it): a value the condition forces is taken, though no candidate
# written in the text gives it (the text has { a }, the constant is its
# complement): o2 = c ^ { a } is 1.
add_multiline_repl_test(realizable_cmd-control_constant_takes_the_value_its_condition_forces
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := [^\r\n]*[\r\n].*o2\\[0\\] *:= 1[\r\n]"
	STDIN "run 1 steps G(o[t]:sbf=<:c> && (<:c>^{a}:sbf)=1 && o2[t]:sbf=<:c>^{a}:sbf).\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |rror|UNKNOWN|Assertion|Segmentation fault|terminate called")

# Review of round 3, item 3, on every route: a history entry, inline, a
# specification file (and the string entry of the API, IAX-CONST-04). Each
# of the four ways a value is chosen (the default, P = T, which is 0; 1; a
# written value; a computed one) used to break the block's requirement at
# step 1. The block is now the condition c != v, which the run's choice of
# c reads with P: the run writes c at both steps, and c is not v. (The
# named values alone refused the run on every route.)
foreach(_case "default@T@0" "one@<:c>!={0}@1" "written@<:c>={2} || <:c>={3}@2" "computed@{1}<<:c> && <:c><{2}@3/2")
	string(REPLACE "@" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _p)
	list(GET _parts 2 _v)
	set(_spec "G(o[t]:qlt=<:c> && (${_p}) && ([t=1] -> {<:c>:qlt!={${_v}}:qlt}:tau!=0))")
	set(_ran "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ [^}\r\n]+ \\}:qlt[\r\n].*o\\[0\\] *:= [^\r\n]+[\r\n].*o\\[1\\] *:= [^\r\n]+[\r\n]")
	set(_wrong_any "block of the specification|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ ${_v} \\}|o\\[[0-9]\\] *:= ${_v}[\r\n]|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |rror|UNKNOWN|unsat|Assertion|Segmentation fault|terminate called")
	# a run of two steps writes no third row; a file runs until its
	# inputs end
	set(_wrong "o\\[[2-9]\\] *:=|${_wrong_any}")
	add_multiline_repl_test(realizable_cmd-run_reads_a_block_through_history_${_name}
		"steps %[.].*${_ran}"
		STDIN "n ${_spec}.\\nrun 2 steps \\045.\\nq\\nq\\n"
		FAIL_REGEX "${_wrong}")
	add_multiline_repl_test(realizable_cmd-run_reads_a_block_inline_${_name}
		"${_ran}"
		STDIN "run 2 steps ${_spec}.\\nq\\nq\\n"
		FAIL_REGEX "${_wrong}")
	# a shell command line (add_raw_repl_test): not on Windows
	if(NOT WIN32 AND NOT EMSCRIPTEN)
		add_raw_repl_test(realizable_cmd-run_reads_a_block_in_a_file_${_name}
			"printf '${_spec}.\\n' > cnv_block_${_name}.tau && ${TAU_RUN} cnv_block_${_name}.tau -q < /dev/null; rm -f cnv_block_${_name}.tau"
			"${_ran}"
			FAIL_REGEX "${_wrong_any}" REQUIRES hostfs)
	endif()
endforeach()
# an update is such a route too: its block was folded when the input was
# parsed, the update was applied at <:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0, and o2[1] := 0 broke it.
# Read at c = 0, the block is F, so the update is false at its step 1 and
# is not performed (it was refused).
add_multiline_repl_test(realizable_cmd-update_with_a_block_that_reads_a_constant_reads_the_value
	"o1\\[0\\] *:= 0[\r\n].*o1\\[1\\] *:= 0[\r\n]"
	STDIN "run 2 steps always (u[t] = i1[t]) && G(o1[t]:sbf = <:c>)\\nG(o2[t]:sbf = <:c> && ([t = 1] -> { <:c>:sbf != 0 }:tau != 0)).\\nF\\nF\\nq\\n"
	FAIL_REGEX "pdated specification|o2\\[[0-9]\\] *:= |block of the input reads|rror|Assertion|Segmentation fault|terminate called")

# Review round 3, found in the first build of the fixes above (round 4).
# A history reference inside a formula, `(%) && ...`, is read as the printed
# form of the stored result, whose order of values follows the session
# ({ b } || { a } after a session met a). The texts the entry came from
# are read before it, so both sessions choose a, as `run 1 steps %.` does
# (the first build chose b after the primer a).
# (Both sessions take b, the least of the two values.)
foreach(_met a b)
	add_multiline_repl_test(realizable_cmd-constant_value_after_primer_${_met}_via_a_reference_in_a_formula
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ b \\}:sbf[\r\n]"
		STDIN "{${_met}}:sbf.\\nn G(o[t]:sbf = <:c>:sbf && (<:c> = {a} || <:c> = {b})).\\nrun 1 steps (\\045) && G(o2[t]:sbf = 0).\\nq\\nq\\n"
	FAIL_REGEX "UNKNOWN|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a \\}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |Assertion|Segmentation fault|terminate called")
endforeach()
# The setup refuses a block that reads a constant only when the run holds
# that constant (the specification as it reaches the run still reads it).
# An entry derived by `subst` from a text whose block read the constant no
# longer has it: the run writes a at both steps (the first build refused
# it, reading the block in the text the entry came from).
# CONTROL: devel writes a at both steps too.
add_multiline_repl_test(realizable_cmd-control_run_of_an_entry_the_constant_was_substituted_out_of
	"steps %[.].*o\\[0\\] *:= a[\r\n].*o\\[1\\] *:= a[\r\n]"
	STDIN "n G(o[t]:sbf = <:c>:sbf && ([t = 1] -> { <:c>:sbf != 0 }:tau != 0)).\\nsubst \\045 [<:c> / {a}:sbf].\\nrun 2 steps \\045.\\nq\\nq\\n"
	FAIL_REGEX "block of the specification|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |o\\[[0-9]\\] *:= [^a]|o\\[[0-9]\\] *:= a[^\r\n]|o\\[[2-9]\\] *:=|rror|Assertion|Segmentation fault|terminate called")
# A constant that only a block reads is the run's: the block is the
# condition c != 0, and the run chooses c from it (the least, 1, of bv[8]),
# prints it, and writes its rows. Inline and through history alike. (Devel and the named values alone
# folded the block to T and printed no value; two such blocks that
# contradict each other, `{<:c> = 0}:tau != 0 && {<:c> != 0}:tau != 0`, ran
# there, and are now unsatisfiable.)
add_multiline_repl_test(realizable_cmd-run_with_a_constant_only_a_block_reads
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[8\\][\r\n].*o\\[0\\] *:= 0[\r\n].*o\\[1\\] *:= 0[\r\n]"
	STDIN "run 2 steps G({ <:c>:bv[8] != {0}:bv[8] }:tau != 0 && o[t]:sbf = 0).\\nq\\nq\\n"
	FAIL_REGEX "block of the specification|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |o\\[[0-9]\\] *:= [^0]|o\\[[0-9]\\] *:= 0[^\r\n]|o\\[[2-9]\\] *:=|rror|Assertion|Segmentation fault|terminate called")
add_multiline_repl_test(realizable_cmd-history_run_with_a_constant_only_a_block_reads
	"steps %[.].*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[8\\][\r\n].*o\\[0\\] *:= 0[\r\n].*o\\[1\\] *:= 0[\r\n]"
	STDIN "n G({ <:c>:bv[8] != {0}:bv[8] }:tau != 0 && o[t]:sbf = 0).\\nrun 2 steps \\045.\\nq\\nq\\n"
	FAIL_REGEX "block of the specification|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |o\\[[0-9]\\] *:= [^0]|o\\[[0-9]\\] *:= 0[^\r\n]|o\\[[2-9]\\] *:=|rror|Assertion|Segmentation fault|terminate called")
add_multiline_repl_test(realizable_cmd-run_with_blocks_that_contradict_each_other
	"(Tau specification is unsat|no choice of the uninterpreted constants)"
	STDIN "run 2 steps G({ <:c>:sbf = 0 }:tau != 0 && { <:c>:sbf != 0 }:tau != 0 && o[t]:sbf = 0).\\nq\\nq\\n"
	FAIL_REGEX "block of the specification|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |o\\[[0-9]\\] *:=|Assertion|Segmentation fault|terminate called")

# A run reads its tau-valued inputs with the constants at the values it
# chose, inside the blocks too. The run chose <:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0, so the first input
# { <:c> != 0 } is 0 and the second { <:c> = 0 } is 1: o1 = 1, 0, 1, 0.
# Each input was decided with the constant free: 0, 0, 1, 0.
add_multiline_repl_test(realizable_cmd-run_input_reads_the_chosen_constant
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0.*o1\\[0\\] := 1.*o1\\[1\\] := 0.*o1\\[2\\] := 1.*o1\\[3\\] := 0"
	STDIN "run 4 steps G (<:c>:sbf = 0 && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\n<:c>:sbf != 0.\\n<:c>:sbf = 0.\\nF.\\nT.\\nq\\n"
	FAIL_REGEX "rror")

# Determinism: the same input prints the same text in
# every run and session. A run prints the values it chose in the order the
# constants first occur in the text, on the safety route and on the game
# route, fresh and after other commands, whatever their names.
add_multiline_repl_test(realizable_cmd-chosen_constants_print_in_text_order_two
	"<:z>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:a>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]"
	STDIN "run 1 steps G(o1[t]:sbf = <:z> && o2[t]:sbf = <:a>).\\nq\\n"
	FAIL_REGEX "<:a>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:z>(:[a-z]+(\\[[0-9]+\\])?)? := |<:z>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:z>(:[a-z]+(\\[[0-9]+\\])?)? := |rror|Assertion|Segmentation fault|terminate called")
add_multiline_repl_test(realizable_cmd-chosen_constants_print_in_text_order_three
	"<:z>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:a>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:m>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]"
	STDIN "run 1 steps G(o1[t]:sbf = <:z> && o2[t]:sbf = <:a> && o3[t]:sbf = <:m>).\\nq\\n"
	FAIL_REGEX "<:a>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:z>(:[a-z]+(\\[[0-9]+\\])?)? := |<:m>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:a>(:[a-z]+(\\[[0-9]+\\])?)? := |<:z>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:z>(:[a-z]+(\\[[0-9]+\\])?)? := |rror|Assertion|Segmentation fault|terminate called")
add_multiline_repl_test(realizable_cmd-chosen_constants_print_in_text_order_after_commands
	"<:a>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o4\\[0\\] := 0[\r\n].*<:z>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:a>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:m>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o1\\[0\\] := 0[\r\n]+o2\\[0\\] := 0[\r\n]+o3\\[0\\] := 0[\r\n]"
	STDIN "sat x:sbf = <:m> && y:sbf = <:a>.\\nrun 1 steps G(o4[t]:sbf = <:a>).\\nrun 1 steps G(o1[t]:sbf = <:z> && o2[t]:sbf = <:a> && o3[t]:sbf = <:m>).\\nq\\n"
	FAIL_REGEX "<:m>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:m>(:[a-z]+(\\[[0-9]+\\])?)? := |<:z>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:z>(:[a-z]+(\\[[0-9]+\\])?)? := |<:a>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:a>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:a>(:[a-z]+(\\[[0-9]+\\])?)? := |rror|Assertion|Segmentation fault|terminate called")
add_multiline_repl_test(realizable_cmd-chosen_constants_print_in_text_order_renamed
	"<:m>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:z>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:a>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]"
	STDIN "run 1 steps G(o1[t]:sbf = <:m> && o2[t]:sbf = <:z> && o3[t]:sbf = <:a>).\\nq\\n"
	FAIL_REGEX "<:z>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:m>(:[a-z]+(\\[[0-9]+\\])?)? := |<:a>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:z>(:[a-z]+(\\[[0-9]+\\])?)? := |<:m>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:m>(:[a-z]+(\\[[0-9]+\\])?)? := |rror|Assertion|Segmentation fault|terminate called")
# (over bitvectors: z, the first written, takes 0, a the least value left,
# 1; over sbf a would need a value other than 0 with no order, refused)
add_multiline_repl_test(realizable_cmd-chosen_constants_print_in_text_order_game
	"<:z>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:a>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[2\\]"
	STDIN "run 1 steps (G o1[t]:bv[2] = <:z>) && (G o2[t]:bv[2] = <:a>) && (F o1[t]:bv[2] != o2[t]:bv[2]).\\nq\\n"
	FAIL_REGEX "<:a>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:z>(:[a-z]+(\\[[0-9]+\\])?)? := |rror|UNKNOWN" REQUIRES ltlsynt)

# (run-inputs branch, second review) In the live zero-indicator with its
# requirement written as a block, the block folded away, the input named the
# constant first, and the run wrote 1 where 0 was required. The block is now
# the condition c != 0, from which the run chooses c (the least, 1, of
# bv[8]); the input <:c> = 0 is read at that value, F, and gives 1; T
# gives 0. (The named values alone
# held no value of c and refused the input, which read with the constant
# free was T and wrote 0.)
add_multiline_repl_test(realizable_cmd-run_input_cannot_contradict_a_block
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[8\\][\r\n].*o1\\[0\\] *:= 1[\r\n].*o1\\[1\\] *:= 0[\r\n]"
	STDIN "run 2 steps G({ <:c>:bv[8] != {0}:bv[8] }:tau != 0 && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\n<:c>:bv[8] = {0}:bv[8].\\nT.\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |o1\\[0\\] *:= 0|o1\\[1\\] *:= 1|o1\\[[2-9]\\] *:=|rror|Assertion|Segmentation fault|terminate called")

# (run-inputs branch, review round 3, item 5)
# (a) A constant of the run named with another type inside a local
# definition of the input: the checks read the main formula of the value,
# where the definition's constant is not, and the input went through as a
# label (o2[0] := <:c> = 0). The input is refused, and the next one is read.
add_multiline_repl_test(realizable_cmd-run_input_definition_with_another_type_is_refused
	"annotate the constant in the input with its type.*o1\\[0\\] *:= 0[\r\n]+o2\\[0\\] *:= T[\r\n]"
	STDIN "run 1 steps G(o1[t]:sbf=<:c> && o2[t]:tau=i1[t]:tau).\\ng(x:bv[1]) := x=<:c>:bv[1]. g(0:bv[1]).\\nT.\\nq\\n"
	FAIL_REGEX "o2\\[0\\] *:= <:c>|rror|Assertion|Segmentation fault|terminate called")
# A local definition that reads a constant of the run reads it at the run's
# value: g(0) is 0 = <:c>, T at <:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0. The definition kept the constant
# as a name (o2[0] := <:c> = 0).
add_multiline_repl_test(realizable_cmd-run_input_definition_reads_the_chosen_constant
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o1\\[0\\] *:= 0[\r\n]+o2\\[0\\] *:= T[\r\n]"
	STDIN "run 1 steps G(o1[t]:sbf=<:c> && o2[t]:tau=i1[t]:tau).\\ng(x:sbf) := x=<:c>:sbf. g(0:sbf).\\nq\\n"
	FAIL_REGEX "o2\\[0\\] *:= <:c>|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |rror|Assertion|Segmentation fault|terminate called")
# (b) A constant the specification reads whose only mention folds away has
# a value all the same, its type's default: an input that names it reads it
# there, on the inline route and from a specification file, where the
# folded specification no longer showed the name. `<:c> != 0` is F at
# c = 0 and gives 1. Such an input was refused, since the run had no value.
add_multiline_repl_test(realizable_cmd-run_input_names_a_folded_constant
	"<:c>(:sbf)? := 0[\r\n].*o1\\[0\\] *:= 1[\r\n]"
	STDIN "run 1 steps G((<:c>:sbf = 0 || <:c>:sbf != 0) && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0))).\\n<:c>:sbf != 0.\\nF.\\nq\\n"
	FAIL_REGEX "refused|o1\\[0\\] *:= 0|rror|Assertion|Segmentation fault|terminate called")
# (a shell command line, add_raw_repl_test: not on Windows)
if(NOT WIN32 AND NOT EMSCRIPTEN)
	add_raw_repl_test(realizable_cmd-file_run_input_names_a_folded_constant
		"printf 'G((<:c>:sbf = 0 || <:c>:sbf != 0) && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0))).\\n' > cnv_no_value.tau && printf '<:c>:sbf != 0.\\nF.\\n' | ${TAU_RUN} cnv_no_value.tau -q; rm -f cnv_no_value.tau"
		"o1\\[0\\] *:= 1[\r\n]"
		FAIL_REGEX "refused|o1\\[0\\] *:= 0|rror|Assertion|Segmentation fault|terminate called" REQUIRES hostfs)
endif()
# (d) An update that is false at the value the run chose arrives as F, and
# the planner that says why an update is declined is not asked: said here.
add_multiline_repl_test(realizable_cmd-update_false_at_the_chosen_constant_is_said
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*it is false at the values the run has chosen for its uninterpreted constants; no update was performed.*o1\\[1\\] *:= 0[\r\n]"
	STDIN "run 2 steps always (u[t]=i1[t]) && G(o1[t]:sbf=<:c>)\\nG(o2[t]:sbf=<:c> && <:c>:sbf!=0).\\nF.\\nq\\n"
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1|o2\\[[0-9]\\] *:= |pdated specification|rror|Assertion|Segmentation fault|terminate called")
# (e) A revision of a run the data game plays keeps the streams the update
# names as written, as the safety revision does: at <:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0 the update
# says nothing of o2, which the run still writes.
add_multiline_repl_test(realizable_cmd-game_revision_writes_a_stream_its_constant_frees
	"o2\\[1\\] *:= 0[\r\n].*o3\\[1\\] *:= 1[\r\n].*o2\\[2\\] *:= 0[\r\n].*o3\\[2\\] *:= 1[\r\n]"
	STDIN "run 3 steps always (u[t] = i1[t]) && G(o1[t]:sbf = <:c>) && F(o1[t]:sbf = 0)\\nG(o2[t]:sbf & <:c> = 0) && G(o3[t]:sbf = 1)\\nF\\nF\\nq\\n"
	FAIL_REGEX "no update|rror|Assertion|Segmentation fault|terminate called" REQUIRES ltlsynt)
add_multiline_repl_test(realizable_cmd-safety_revision_writes_a_stream_the_chosen_constant_frees
	"o2\\[1\\] *:= 0[\r\n].*o3\\[1\\] *:= 1[\r\n].*o2\\[2\\] *:= 0[\r\n].*o3\\[2\\] *:= 1[\r\n]"
	STDIN "run 3 steps always (u[t] = i1[t]) && G(o1[t]:sbf = <:c>)\\nG(o2[t]:sbf & <:c> = 0) && G(o3[t]:sbf = 1)\\nF\\nF\\nq\\n"
	FAIL_REGEX "no update|rror|Assertion|Segmentation fault|terminate called")

# An update whose block reads a constant the update brings (block review,
# 6 December): the block was decided when its input was read, with the
# constant free, and the update was applied with d := 0, at which the block
# { always (i3 & d' = 0) } is empty (o2 = 0, 0). The update is declined, and
# the run goes on with its specification.
add_multiline_repl_test(realizable_cmd-update_with_a_block_reading_a_constant_it_brings_is_declined
	"block of the update reads an uninterpreted constant the update brings.*o1\\[2\\] *:= 0[\r\n]"
	STDIN "run 3 steps always (u[t] = i1[t]) && G(o1[t]:sbf = 0)\\nG(o2[t]:sbf = <:d>:sbf && { always (i3[t]:sbf & <:d>:sbf\\047 = 0) }:tau != 0).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "pdated specification|<:d>(:[a-z]+(\\[[0-9]+\\])?)? := |o2\\[[0-9]\\] *:=|Assertion|Segmentation fault|terminate called")
# A block of the update that reads a constant of a finite type the update
# brings is read, with the input, as the condition it places on the value:
# over bv[2], { always (o3 < d) } has a program for every d but 0, so the
# update chooses d := 1, the least value that meets it, and o2 follows it.
add_multiline_repl_test(realizable_cmd-update_with_a_bv_block_reading_a_constant_it_brings
	"Updated specification.*o2\\[1\\] *:= (\\{ )?1( \\})?[\r\n].*o2\\[2\\] *:= (\\{ )?1( \\})?[\r\n]"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[2] = 0)\\nG(o2[t]:bv[2] = <:d>:bv[2] && { always (o3[t]:bv[2] < <:d>:bv[2]) }:tau != 0).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "block of the update reads|o2\\[[0-9]\\] *:= (\\{ )?0( \\})?[\r\n]|no update was performed|rror|Assertion|Segmentation fault|terminate called"
	REQUIRES ltlsynt bv)
# Control: with d = 0 written beside the block, the update is false at
# every value, and the run goes on with its specification.
add_multiline_repl_test(realizable_cmd-update_with_a_bv_block_its_constant_breaks
	"o1\\[2\\] *:= 0[\r\n]"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[2] = 0)\\nG(o2[t]:bv[2] = <:d>:bv[2] && <:d>:bv[2] = {0}:bv[2] && { always (o3[t]:bv[2] < <:d>:bv[2]) }:tau != 0).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[0-9]\\] *:=|Assertion|Segmentation fault|terminate called"
	REQUIRES ltlsynt bv)
