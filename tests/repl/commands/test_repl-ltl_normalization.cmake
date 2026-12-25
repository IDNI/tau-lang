#
# The options that steer the feasibility checks of the LTL(ABA) pipeline
# (ltl-max-observations; phi-delta-crosscheck, which is retired) leave every
# verdict as it is, and the step-counter encoding of fixed-position atoms
# tells a stream from a longer name ending in it. The AIGER export turns
# each comparison of bv[1] terms into a Boolean formula over the bits of
# its streams: the circuits below are the ones ltlsynt verifies, and an
# ltlsynt stub gives the ones it refuses. Past 22 atoms of one type the
# k-ary consistency pass walks the positive subsets, the joint valuations of
# input atoms are searched as far as the subset cap allows, and an atom false
# at every step forbids only atoms of its own type.
#

include(add_repl_test)
include(tau_repl_pack)

# phi-delta-crosscheck is retired: the closed form of Phi_Delta it compared
# against the solver is gone, so the option parses, changes no verdict and
# its help says so.
add_repl_test(ltl_normalization-phi_delta_crosscheck_keeps_realizable
	"set phi-delta-crosscheck true. realizable G(F(o1[t]:sbf = 0)) && G(F(o1[t]:sbf != 0))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_normalization-phi_delta_crosscheck_keeps_unrealizable
	"set phi-delta-crosscheck true. realizable G(F(o1[t]:sbf = 0)) && F(G(o1[t]:sbf != 0))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_normalization-phi_delta_crosscheck_ineligible_shape
	"set phi-delta-crosscheck true. realizable G(F(o1[t]:sbf = 1)) && G(F(o1[t]:sbf = 0))"
	": T" REQUIRES ltlsynt)

# The free-variable bound of the qlt fast path of the feasibility checks is
# fixed at 2, the default it had; the option that moved it, ltl-qe-max-vars,
# is gone. Setting it, reading it or passing it as a flag is refused as an
# unknown option, and nothing is set or answered.
add_repl_test(ltl_normalization-qe_max_vars_set_is_unknown
	"set ltl-qe-max-vars 3" "Unknown option \\(name=ltl-qe-max-vars\\)"
	NO_TRACE FAIL_REGEX "ltl-qe-max-vars: |%[0-9]+: ")
add_repl_test(ltl_normalization-qe_max_vars_get_is_unknown
	"get ltl-qe-max-vars" "Unknown option \\(name=ltl-qe-max-vars\\)"
	NO_TRACE FAIL_REGEX "ltl-qe-max-vars: |%[0-9]+: ")
# A refused flag ends tau with exit status 1 before any command runs.
add_raw_repl_test(ltl_normalization-qe_max_vars_flag_is_unknown
	"out=$(${TAU_RUN} --ltl-qe-max-vars 3 -e 'sat T' 2>&1); echo \"exit=$? $out\""
	"exit=1 [^\r\n]*Unknown option \\(name=--ltl-qe-max-vars\\)"
	FAIL_REGEX "exit=[02-9]|%[0-9]+: ")
add_raw_repl_test(ltl_normalization-qe_max_vars_short_flag_is_unknown
	"out=$(${TAU_RUN} -k 3 -e 'sat T' 2>&1); echo \"exit=$? $out\""
	"exit=1 [^\r\n]*Unknown option \\(name=-k\\)"
	FAIL_REGEX "exit=[02-9]|%[0-9]+: ")
# Controls: the order chain o1 < o2 < o3 < 0 < 5 < o1 over three outputs is
# refused, an output below two other outputs that differ is satisfiable, and
# an until over one output is realizable.
add_repl_test(ltl_normalization-qe_three_variable_order_chain_unrealizable
	"realizable G F(o1[t]:qlt < o2[t]:qlt && o2[t]:qlt < o3[t]:qlt && o3[t]:qlt < {0}:qlt && o1[t]:qlt > {5}:qlt)"
	": F" REQUIRES qlt ltlsynt)
add_repl_test(ltl_normalization-qe_three_variable_sat
	"sat G(o1[t]:qlt < o2[t]:qlt && o1[t]:qlt < o3[t]:qlt && o2[t]:qlt != o3[t]:qlt)"
	": T" FAIL_REGEX ": F|UNKNOWN" REQUIRES qlt ltlsynt)
add_repl_test(ltl_normalization-qe_one_variable_until_realizable
	"realizable (o1[t]:qlt > {0}:qlt) U (o1[t]:qlt < {0}:qlt)"
	": T" REQUIRES qlt ltlsynt)

# ltl-max-observations is retired: the combinations of observations no data
# produces are assumed away whatever the option holds, and the verdict is the
# one of the default. (An until that reads back is refused beside the start
# at step 0, so the input is read at the current step.)
add_repl_test(ltl_normalization-max_observations_is_retired
	"set ltl-max-observations 1. realizable (o1[t]:sbf = i1[t]:sbf) until (o1[t]:sbf = {X&Y}:sbf)"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_normalization-max_observations_default_keeps_verdict
	"realizable (o1[t]:sbf = i1[t]:sbf) until (o1[t]:sbf = {X&Y}:sbf)"
	": T" REQUIRES ltlsynt)

# `o1[2]` inside `oo1[2]` is a fixed position of another stream.
add_repl_test(ltl_normalization-fixed_position_inside_longer_name
	"realizable (always o1[2]:sbf = oo1[2]:sbf) && F(o1[t]:sbf != 0)"
	": T" REQUIRES ltlsynt)

# The step-counter encoding moves each fixed position of a hoisted conjunct
# to the counter's step on the tree, typed constants and all, and a moved
# atom equal to one the formula reads at step t shares its proposition.
add_repl_test(ltl_normalization-fixed_position_typed_constant_in_branch
	"realizable (i1[0]:bv[8] = 1 ? (o1[1]:bv[8] = {3}:bv[8]) : (o1[1] = 0)) && G F(o1[t] = 1)"
	": T" REQUIRES bv ltlsynt)
add_repl_test(ltl_normalization-fixed_position_typed_constant_product
	"realizable (o1[1]:bv[8] < i1[0]:bv[8] * {3}:bv[8]) && G F(o1[t] = 1)"
	": F" REQUIRES bv ltlsynt)
# Every statement starts at step 0, so the lookback atoms below are written
# forward: the delay reads them back as before.
add_repl_test(ltl_normalization-fixed_position_same_as_lookback_atom
	"realizable (o1[1]:bv[8] = i1[0]:bv[8]) && G(o1[t+1] = i1[t])"
	": T" REQUIRES bv ltlsynt)
add_repl_test(ltl_normalization-fixed_position_against_lookback_atom
	"realizable (o1[1]:bv[8] = i1[0]:bv[8] + {1}:bv[8]) && G(o1[t+1] = i1[t])"
	": F" FAIL_REGEX "Error|: T|UNKNOWN" REQUIRES bv ltlsynt)
# A moved atom is spelled as the formula's atoms are, its time variable
# untyped, so the pair of atoms checked for consistency shares its
# variables: o1[0] = i1[0]' and o1[t] = i1[t] at step 0 ask i1[0] = i1[0]'.
add_repl_test(ltl_normalization-fixed_position_against_present_atom_sbf
	"realizable (o1[0]:sbf = i1[0]:sbf') && G(o1[t]:sbf = i1[t]:sbf)"
	": F" FAIL_REGEX "Error|: T|UNKNOWN" REQUIRES ltlsynt)
# A weak fixed read moves to the plain read at the counter's step, where it
# is inside the trace, and contradicts the formula's own lookback atom.
add_repl_test(ltl_normalization-weak_fixed_position_against_lookback_atom
	"realizable (o1[1*]:bv[8] = i1[0]:bv[8] + {1}:bv[8]) && G(o1[t+1] = i1[t])"
	": F" FAIL_REGEX "Error|: T" REQUIRES bv ltlsynt)
add_repl_test(ltl_normalization-fixed_position_two_back_typed_constant
	"realizable (o1[2]:bv[8] != {3}:bv[8] * i1[0]:bv[8]) && G(o1[t+2]:bv[8] = i1[t]:bv[8] * {3}:bv[8])"
	": F" REQUIRES bv ltlsynt)

# `tau gen --aiger` writes the circuit of `spec`, then the case prints it.
function(add_aiger_circuit_test name spec expected)
	add_raw_repl_test(aiger-${name}
		"d=$(mktemp -d) && printf '${spec}\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" && cat \"$d/s.aag\"; r=$?; rm -rf \"$d\"; exit $r"
		"${expected}" REQUIRES hostfs bv ltlsynt)
endfunction()

# o1 != (i1 & i2) | i1' is o1 = i1 & !i2: one AND of i1 and !i2.
add_aiger_circuit_test(neq_of_or_and_complement
	"G(o1[t]:bv[1] != (i1[t]:bv[1] & i2[t]:bv[1]) | i1[t]:bv[1]'\\'')"
	"\naag 3 2 0 1 1\n2\n4\n6\n6 (2 5|5 2)\n")
# o1 > i1 & i2 unless i1 = 1: o1 = 1 serves every input, and so does o1 = !i1.
add_aiger_circuit_test(gt_of_and
	"G(o1[t]:bv[1] > (i1[t]:bv[1] & i2[t]:bv[1]) || i1[t]:bv[1] = 1)"
	"\naag 2 2 0 1 0\n2\n4\n[13]\n")
# A stream may be named true or false, which Spot's formula language reads
# as constants: the export lost the input and wrote a constant output, and
# an output so named failed. Each name is a proposition of its own now.
add_aiger_circuit_test(input_named_true
	"true : bv[1] := in console.\\nlamp : bv[1] := out console.\\nG(lamp[t]:bv[1] = true[t]:bv[1])"
	"\naag 1 1 0 1 0\n2\n2\ni0 true\no0 lamp\n")
add_aiger_circuit_test(input_named_false
	"false : bv[1] := in console.\\nlamp : bv[1] := out console.\\nG(lamp[t]:bv[1] = false[t]:bv[1])"
	"\naag 1 1 0 1 0\n2\n2\ni0 false\no0 lamp\n")
add_aiger_circuit_test(output_named_true
	"lamp : bv[1] := in console.\\ntrue : bv[1] := out console.\\nG(true[t]:bv[1] = lamp[t]:bv[1])"
	"\naag 1 1 0 1 0\n2\n2\ni0 lamp\no0 true\n")
# o1 = 1, or o1 = i1
add_aiger_circuit_test(gteq
	"G(o1[t]:bv[1] >= i1[t]:bv[1])"
	"\naag 1 1 0 1 0\n2\n[12]\n")
add_aiger_circuit_test(lteq
	"G(o1[t]:bv[1] <= i1[t]:bv[1])"
	"\naag 1 1 0 1 0\n2\n0\n")
add_aiger_circuit_test(lt_unless_zero
	"G(o1[t]:bv[1] < i1[t]:bv[1] || i1[t]:bv[1] = 0)"
	"\naag 1 1 0 1 0\n2\n0\n")
# o1 = i1 + i2 is the exclusive or of the inputs: no constant output.
add_aiger_circuit_test(xor
	"G(o1[t]:bv[1] = (i1[t]:bv[1] + i2[t]:bv[1]))"
	"\naag [0-9]+ 2 0 1 [1-9][0-9]*\n.*o0 o1\n")
# Streams named like the skeleton's propositions: the bit formula of the
# atom p0 names the stream p1, which the replacement of p1 rewrote, and the
# export lost the output p1.
add_aiger_circuit_test(streams_named_like_propositions
	"p0 : bv[1] := in console.\\np1 : bv[1] := out console.\\n(G (p1[t]:bv[1] = 1)) && (G ((p0[t]:bv[1] = 1) -> (F (p1[t]:bv[1] = 1))))"
	"\naag 1 1 0 1 0\n2\n1\ni0 p0\no0 p1\n")
# ltlsynt lowercases the names of its --ins and --outs lists, so a stream
# whose name holds an uppercase letter goes to it as a proposition of Tau's
# own, and the circuit names the stream.
add_aiger_circuit_test(streams_named_with_uppercase_letters
	"reqWrite : bv[1] := in console.\\ngrantRead : bv[1] := out console.\\n(always ((reqWrite[t]:bv[1] = 1) -> (grantRead[t]:bv[1] = 1)))"
	"\naag [0-9]+ 1 [0-9]+ 1 [0-9]+\n.*\ni0 reqWrite\no0 grantRead\n")

# More than 22 atoms of one type: the k-ary consistency pass walks their
# positive subsets instead of enumerating minimal ones. o1 = o2, o2 = {1}
# and o1 = {2} hold pairwise but not together, which the walk forbids; the
# lookback atom of o6 is skipped. No count of subsets stops the walk. Each atom
# sits under its own F, so each is a proposition of its own. Over atoms: the
# default groups propositions by stream, which leaves 20 of o5. Every
# statement starts at step 0, so the goals are written one step ahead: the
# clause is read a step later, where its atoms are those read at t and the
# lookback o6[t] = o6[t-1] (a read of o6 before step 0 is refused, and a
# guard [t > 0] on it cost ltlsynt minutes).
set(_k_ary_walk_atoms "o1[t+1]:bv[8] = o2[t+1]:bv[8] || o2[t+1]:bv[8] = {1}:bv[8] || o1[t+1]:bv[8] = {2}:bv[8] || o6[t+1]:bv[8] = o6[t]:bv[8] || o5[t+1]:bv[8] = {10}:bv[8] || o5[t+1]:bv[8] = {11}:bv[8] || o5[t+1]:bv[8] = {12}:bv[8] || o5[t+1]:bv[8] = {13}:bv[8] || o5[t+1]:bv[8] = {14}:bv[8] || o5[t+1]:bv[8] = {15}:bv[8] || o5[t+1]:bv[8] = {16}:bv[8] || o5[t+1]:bv[8] = {17}:bv[8] || o5[t+1]:bv[8] = {18}:bv[8] || o5[t+1]:bv[8] = {19}:bv[8] || o5[t+1]:bv[8] = {20}:bv[8] || o5[t+1]:bv[8] = {21}:bv[8] || o5[t+1]:bv[8] = {22}:bv[8] || o5[t+1]:bv[8] = {23}:bv[8] || o5[t+1]:bv[8] = {24}:bv[8] || o5[t+1]:bv[8] = {25}:bv[8] || o5[t+1]:bv[8] = {26}:bv[8] || o5[t+1]:bv[8] = {27}:bv[8] || o5[t+1]:bv[8] = {28}:bv[8] || o5[t+1]:bv[8] = {29}:bv[8]")
string(REPLACE " || " ") || F(" _k_ary_walk_goals "F(${_k_ary_walk_atoms})")
add_repl_test(ltl_normalization-k_ary_walk_forbids_a_triple
	"ltl ${_k_ary_walk_goals}"
	"\n  G\\(!\\(p[0-9]+ && p[0-9]+ && p[0-9]+\\)\\)\n.*\nREALIZABLE"
	NO_TRACE REQUIRES ltlsynt ENV TAU_LTL_FIXPOINT_ROUTE=off "TAU_LTL_PROPOSITIONS=atoms")
# max-consistency-subsets is retired: with 3, which stopped the walk after 3
# subset checks ("k-ary consistency walk capped after 3 subset checks"), the
# walk runs on and the verdict is the same.
add_repl_test(ltl_normalization-k_ary_walk_option_has_no_effect
	"set max-consistency-subsets 3. realizable ${_k_ary_walk_goals}"
	": T" FAIL_REGEX "walk capped|UNKNOWN"
	NO_TRACE REQUIRES ltlsynt ENV TAU_LTL_FIXPOINT_ROUTE=off "TAU_LTL_PROPOSITIONS=atoms")
# A subset that holds a forbid already in the skeleton is never checked: the
# 20 exclusive comparisons of o5, whose pairs are forbidden, spend no check,
# and o1 = o2, o2 = {1} and o1 = {2} spend one; the skeleton still forbids the
# triple with the option set.
add_repl_test(ltl_normalization-k_ary_forbidden_pairs_spend_no_check
	"set max-consistency-subsets 3. ltl ${_k_ary_walk_goals}"
	"\n  G\\(!\\(p[0-9]+ && p[0-9]+ && p[0-9]+\\)\\)\n.*\nREALIZABLE"
	FAIL_REGEX "walk capped" NO_TRACE REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# Twenty comparisons of one input, exactly one of which holds at every step:
# any two can be false together, all twenty cannot. Without the assumption
# that excludes that valuation, ltlsynt lets the environment keep all twenty
# false. max-consistency-subsets is retired: whatever it holds (a cap of 1
# or one below 2^20 used to skip the group, say so, and leave the verdict to
# the fallback), the group is checked and the assumption found.
set(_input_partition "F(i1[t]:bv[32] = {0}:bv[32])")
foreach(_value RANGE 1 18)
	string(APPEND _input_partition " || F(i1[t]:bv[32] = {${_value}}:bv[32])")
endforeach()
string(APPEND _input_partition " || F(i1[t]:bv[32] > {18}:bv[32])")
foreach(_cap IN ITEMS 0 1 1048575 1048576)
	add_repl_test(ltl_normalization-input_valuations_cap_${_cap}
		"set max-consistency-subsets ${_cap}. realizable ${_input_partition}"
		": T"
		FAIL_REGEX "exceed the consistency subset cap|UNKNOWN|${TAU_REPL_DEFAULT_FAIL_REGEX}"
		NO_TRACE REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)
endforeach()

# An atom kept false at every step forbids only atoms of its own type: the
# sbf atom beside the bitvector one stays free, and o2 meets the goal.
add_repl_test(ltl_normalization-globally_false_atom_skips_other_types
	"ltl (G(o1[t]:bv[8] != {3}:bv[8])) && ((o1[t]:bv[8] = {3}:bv[8]) U (o2[t]:sbf = 0))"
	"LTL skeleton: \\(G\\(!p0\\)\\) & \\(\\(p0 U p1\\)\\).*\nREALIZABLE"
	NO_TRACE REQUIRES ltlsynt ENV TAU_LTL_FIXPOINT_ROUTE=off)

# An ltlsynt whose circuit or machine `tau gen` cannot take
# (tests/repl/stubs/odd_ltlsynt): no circuit, a truncated one, one ltlsynt
# did not verify, an UNREALIZABLE answer `realizable` contradicts, and an
# unverified machine, after which `--machine` follows `run`.
if(NOT WIN32)
	set(_odd_ltlsynt "TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH")
	function(add_odd_aiger_test name expected)
		add_raw_repl_test(aiger-${name}
			"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] >= i1[t]:bv[1])\\n' > \"$d/s.tau\" && TAU_STUB_LTLSYNT=${name} ${_odd_ltlsynt} ${TAU_RUN} gen --aiger \"$d/s.tau\"; r=$?; ls \"$d\"; rm -rf \"$d\"; exit $r"
			"${expected}" FAIL_REGEX "s\\.aag|Aborted|core dumped"
			REQUIRES hostfs bv ltlsynt
			ENV TAU_LTL_FIXPOINT_ROUTE=off)
	endfunction()
	add_odd_aiger_test(aiger_no_circuit "ltlsynt printed no AIGER circuit")
	add_odd_aiger_test(aiger_truncated "the AIGER circuit of ltlsynt is truncated")
	add_odd_aiger_test(aiger_unverified "ltlsynt did not verify the AIGER circuit")
	add_odd_aiger_test(aiger_unrealizable "the AIGER export and `realizable` disagree on this specification; nothing is emitted \\(value=realizable says T\\)")
	# A circuit ltlsynt calls verified that breaks the specification: its
	# o1 copies i1, where o1 must repeat i1 a step later. The circuit
	# written is played on the self-check's traces, which find the step it
	# breaks the specification at, and nothing is written.
	add_raw_repl_test(aiger-aiger_copies_input
		"d=$(mktemp -d) && printf 'always ([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1]).\\n' > \"$d/s.tau\" && TAU_STUB_LTLSYNT=aiger_copies_input ${_odd_ltlsynt} ${TAU_RUN} gen --aiger \"$d/s.tau\"; r=$?; ls \"$d\"; rm -rf \"$d\"; exit $r"
		"the AIGER circuit violates the specification at step [1-9][0-9]*; nothing is written"
		FAIL_REGEX "s\\.aag|Aborted|core dumped"
		REQUIRES hostfs bv ltlsynt
		ENV TAU_LTL_FIXPOINT_ROUTE=off)
	# A circuit that leaves an output of the formula out is not written: the
	# output would have no value, and its clauses could not be read.
	add_raw_repl_test(aiger-aiger_drops_output
		"d=$(mktemp -d) && printf 'always o1[t]:bv[1] = i1[t]:bv[1].\\n' > \"$d/s.tau\" && TAU_STUB_LTLSYNT=aiger_drops_output ${_odd_ltlsynt} ${TAU_RUN} gen --aiger \"$d/s.tau\"; r=$?; ls \"$d\"; rm -rf \"$d\"; exit $r"
		"the AIGER circuit gives no value to the output o1; nothing is written"
		FAIL_REGEX "s\\.aag|Aborted|core dumped"
		REQUIRES hostfs bv ltlsynt
		ENV TAU_LTL_FIXPOINT_ROUTE=off)
	# The program then carries the machine that plays what `run` plays.
	add_raw_repl_test(aiger-machine_unverified_follows_run
		"d=$(mktemp -d) && printf 'G(o1[t+1]:bv[1] = i1[t]:bv[1])\\n' > \"$d/s.tau\" && TAU_STUB_LTLSYNT=machine_unverified ${_odd_ltlsynt} ${TAU_RUN} gen --machine \"$d/s.tau\" -o \"$d/out\" && grep -q 'program::run_table(' \"$d/out/main.cpp\" && echo AS_RUN; r=$?; rm -rf \"$d\"; exit $r"
		"--machine: the spec has no bit machine to play[^\n]*\n[^\n]*ltlsynt did not verify the strategy.*AS_RUN|AS_RUN.*--machine: the spec has no bit machine to play[^\n]*\n[^\n]*ltlsynt did not verify the strategy"
		FAIL_REGEX "Aborted|core dumped" REQUIRES hostfs bv ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)
endif()

# Nested G and F stay as written: in DNF these fairness pairs needed more
# acceptance sets than ltlsynt allows, and the answer was UNKNOWN.
add_repl_test(ltl_normalization-fairness_pairs_stay_as_written
	"realizable (((((!(G (F (i1[t]:bv[1] = {0}:bv[1])))) || (G (F (o2[t]:bv[1] = {1}:bv[1])))) && ((!(F (G ((i1[t]:bv[1] = {1}:bv[1]) || (o2[t]:bv[1] = {0}:bv[1]))))) || (G (F ((o1[t]:bv[1] = {1}:bv[1]) || (o2[t]:bv[1] = {0}:bv[1])))))) && (((!(G (F ((i2[t]:bv[1] = {0}:bv[1]) && (i2[t]:bv[1] = {1}:bv[1]))))) || (G (F (o2[t]:bv[1] = {0}:bv[1])))) && ((!(G (F (o2[t]:bv[1] = {0}:bv[1])))) || (G (F (!(o2[t]:bv[1] = {0}:bv[1]))))))) && (((!(G (F (!(o1[t]:bv[1] = {1}:bv[1]))))) || (G (F (o1[t]:bv[1] = {0}:bv[1])))) && ((!(G (F (i1[t]:bv[1] = {1}:bv[1])))) || (G (F (o2[t]:bv[1] = {1}:bv[1]))))))"
	": T" FAIL_REGEX "UNKNOWN" REQUIRES ltlsynt bv)

# Left as written, a formula with nested G and F keeps its negations: the
# LTL pipeline pushes them. Read as a DNF by expression_paths, !(X || Y)
# became !X || !Y and these answers flipped.
add_repl_test(ltl_normalization-negated_nested_disjunction_kept_whole
	"sat !((G (F (o1[t]:bv[1] = {1}:bv[1]))) || (F (o1[t]:bv[1] = {0}:bv[1])))"
	": F" FAIL_REGEX ": T|UNKNOWN" REQUIRES ltlsynt bv)
add_repl_test(ltl_normalization-nested_implication_kept_whole
	"valid (G ((F (o1[t]:bv[1] = {1}:bv[1])) && (o1[t]:bv[1] = {1}:bv[1]))) -> (G (o1[t]:bv[1] = {1}:bv[1]))"
	": T" FAIL_REGEX ": F|UNKNOWN" REQUIRES ltlsynt bv)

# Absorption needs no DNF and still runs on a formula left as written:
# (A || B) && B is B, and (A && B) || B is B. Here A, a quantifier over a
# nested F, is an operand the LTL pipeline does not read: with it left in
# place the answer was UNKNOWN, and B alone is realizable.
add_repl_test(ltl_normalization-absorption_before_as_written
	"realizable ((G (all x (F (i1[t] = x)))) || (F (o1[t]:bv[1] = 1))) && (F (o1[t]:bv[1] = 1))"
	": T" FAIL_REGEX ": F|UNKNOWN" REQUIRES ltlsynt bv)
add_repl_test(ltl_normalization-absorption_before_as_written_swapped
	"realizable (F (o1[t]:bv[1] = 1)) && ((F (o1[t]:bv[1] = 1)) || (G (all x (F (i1[t] = x)))))"
	": T" FAIL_REGEX ": F|UNKNOWN" REQUIRES ltlsynt bv)
add_repl_test(ltl_normalization-absorption_before_as_written_dual
	"realizable ((G (all x (F (i1[t] = x)))) && (F (o1[t]:bv[1] = 1))) || (F (o1[t]:bv[1] = 1))"
	": T" FAIL_REGEX ": F|UNKNOWN" REQUIRES ltlsynt bv)
# the same with U for the inner F
add_repl_test(ltl_normalization-absorption_before_as_written_until
	"realizable ((G (all x (F (i1[t] = x)))) || (T U (o1[t]:bv[1] = 1))) && (T U (o1[t]:bv[1] = 1))"
	": T" FAIL_REGEX ": F|UNKNOWN" REQUIRES ltlsynt bv)
# what is left is decided as before: with G (o1 = 0) beside it, F (o1 = 1)
# is unrealizable
add_repl_test(ltl_normalization-absorption_before_as_written_unrealizable
	"realizable ((G (all x (F (i1[t] = x)))) || (F (o1[t]:bv[1] = 1))) && (F (o1[t]:bv[1] = 1)) && (G (o1[t]:bv[1] = 0))"
	": F" FAIL_REGEX ": T|UNKNOWN" REQUIRES ltlsynt bv)
# The absorbed formula is printed without the absorbed operand. With a
# lookback a clause starts at its deepest one and A && B need not imply B:
# nothing is absorbed then.
add_repl_test(ltl_normalization-absorption_prints_what_is_left
	"n ((G (F (o1[t]:bv[1] = 1))) || (T U (o2[t]:bv[1] = 1))) && (T U (o2[t]:bv[1] = 1))"
	"%1: T U o2\\[t\\]:bv\\[1\\] = 1[\r\n]" NO_TRACE REQUIRES ltlsynt bv)
add_repl_test(ltl_normalization-no_absorption_with_lookback
	"n ((G (F (o1[t-1]:bv[1] = 1))) || (T U (o2[t]:bv[1] = 1))) && (T U (o2[t]:bv[1] = 1))"
	"%1: [^\n]*always F o1\\[t-1\\]:bv\\[1\\] = 1[^\n]*&& T U o2\\[t\\]:bv\\[1\\] = 1[\r\n]" NO_TRACE REQUIRES ltlsynt bv)

# A time constraint beside nested G and F does not send them through the
# DNF when its statements share no stream with theirs: the fairness pairs
# above with G([t >= 1] -> o3[t] = 1) appended are decided as without it.
# In the DNF the answer was UNKNOWN again.
add_repl_test(ltl_normalization-fairness_pairs_beside_time_constraint
	"realizable (((((!(G (F (i1[t]:bv[1] = {0}:bv[1])))) || (G (F (o2[t]:bv[1] = {1}:bv[1])))) && ((!(F (G ((i1[t]:bv[1] = {1}:bv[1]) || (o2[t]:bv[1] = {0}:bv[1]))))) || (G (F ((o1[t]:bv[1] = {1}:bv[1]) || (o2[t]:bv[1] = {0}:bv[1])))))) && (((!(G (F ((i2[t]:bv[1] = {0}:bv[1]) && (i2[t]:bv[1] = {1}:bv[1]))))) || (G (F (o2[t]:bv[1] = {0}:bv[1])))) && ((!(G (F (o2[t]:bv[1] = {0}:bv[1])))) || (G (F (!(o2[t]:bv[1] = {0}:bv[1]))))))) && (((!(G (F (!(o1[t]:bv[1] = {1}:bv[1]))))) || (G (F (o1[t]:bv[1] = {0}:bv[1])))) && ((!(G (F (i1[t]:bv[1] = {1}:bv[1])))) || (G (F (o2[t]:bv[1] = {1}:bv[1])))))) && G([t >= 1] -> o3[t]:bv[1] = 1)"
	": T" FAIL_REGEX ": F|UNKNOWN" REQUIRES ltlsynt bv)
# the time constraint is still read: against G (o3 = 0) it is unrealizable
add_repl_test(ltl_normalization-fairness_pairs_beside_unrealizable_time_constraint
	"realizable (((((!(G (F (i1[t]:bv[1] = {0}:bv[1])))) || (G (F (o2[t]:bv[1] = {1}:bv[1])))) && ((!(F (G ((i1[t]:bv[1] = {1}:bv[1]) || (o2[t]:bv[1] = {0}:bv[1]))))) || (G (F ((o1[t]:bv[1] = {1}:bv[1]) || (o2[t]:bv[1] = {0}:bv[1])))))) && (((!(G (F ((i2[t]:bv[1] = {0}:bv[1]) && (i2[t]:bv[1] = {1}:bv[1]))))) || (G (F (o2[t]:bv[1] = {0}:bv[1])))) && ((!(G (F (o2[t]:bv[1] = {0}:bv[1])))) || (G (F (!(o2[t]:bv[1] = {0}:bv[1]))))))) && (((!(G (F (!(o1[t]:bv[1] = {1}:bv[1]))))) || (G (F (o1[t]:bv[1] = {0}:bv[1])))) && ((!(G (F (i1[t]:bv[1] = {1}:bv[1])))) || (G (F (o2[t]:bv[1] = {1}:bv[1])))))) && G([t >= 1] -> o3[t]:bv[1] = 1) && G(o3[t]:bv[1] = 0)"
	": F" FAIL_REGEX ": T|UNKNOWN" REQUIRES ltlsynt bv)
# and a run meets it: o3 is 1 from step 1 on, beside G F (o1 = 1)
add_multiline_repl_test(ltl_normalization-nested_run_beside_time_constraint
	"o3\\[1\\] *:= 1.*o3\\[2\\] *:= 1"
	STDIN "run 3 steps (G (F (o1[t]:bv[1] = 1))) && G([t >= 1] -> o3[t]:bv[1] = 1)\\nq\\nq\\n"
	FAIL_REGEX "o3\\[[12]\\] *:= 0|Error" REQUIRES ltlsynt bv)
# A time constraint on a stream of the nested operators keeps the DNF route,
# as before: the formula is printed in normal form (o1' = 0 for o1 = 1), and
# beside an independent one as written.
add_repl_test(ltl_normalization-time_constraint_on_nested_stream_keeps_dnf
	"n (G (F (o1[t]:bv[1] = 1))) && G([t >= 1] -> o1[t]:bv[1] = 0)"
	"%1: [^\n]*F o1\\[t\\]:bv\\[1\\]' = 0" NO_TRACE FAIL_REGEX "F o1\\[t\\]:bv\\[1\\] = 1|Error" REQUIRES bv)
add_repl_test(ltl_normalization-independent_time_constraint_as_written
	"n (G (F (o1[t]:bv[1] = 1))) && G([t >= 1] -> o3[t]:bv[1] = 1)"
	"%1: [^\n]*F o1\\[t\\]:bv\\[1\\] = 1" NO_TRACE FAIL_REGEX "F o1\\[t\\]:bv\\[1\\]' = 0|Error" REQUIRES bv)
add_repl_test(ltl_normalization-time_constraint_on_nested_stream_verdict
	"realizable (G (F (o1[t]:bv[1] = 1))) && G([t >= 1] -> o1[t]:bv[1] = 0)"
	": F" FAIL_REGEX ": T|UNKNOWN" REQUIRES ltlsynt bv)

# A clause reading ahead is delayed (shift_forward_references), and its
# delayed reads keep the time variable as the parser spells it, so they are
# the variables the formula's other atoms read. o1[t+1] = i1[t] at step 0
# asks o1[1] = i1[0], which the fixed positions contradict: over sbf
# i1[0] = i1[0]' has no solution, over bv[8] i1[0] = i1[0] + 1 neither.
# Typed nat by the delay, o1[t] and i1[t-1] were other variables than the
# moved fixed positions read, and the contradiction was missed.
add_repl_test(ltl_normalization-delayed_clause_against_fixed_position_sbf
	"realizable (o1[1]:sbf = i1[0]:sbf') && G(o1[t+1]:sbf = i1[t]:sbf)"
	": F" FAIL_REGEX "Error|: T|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(ltl_normalization-delayed_clause_against_fixed_position_bv
	"realizable (o1[1]:bv[8] = i1[0]:bv[8] + {1}:bv[8]) && G(o1[t+1]:bv[8] = i1[t]:bv[8])"
	": F" FAIL_REGEX "Error|: T|UNKNOWN" REQUIRES bv ltlsynt)
# Controls: the fixed positions agree with the delayed clause, which the
# system meets by copying i1[t] to o1[t+1].
add_repl_test(ltl_normalization-delayed_clause_with_fixed_position_sbf
	"realizable (o1[1]:sbf = i1[0]:sbf) && G(o1[t+1]:sbf = i1[t]:sbf)"
	": T" FAIL_REGEX "Error|: F|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(ltl_normalization-delayed_clause_with_fixed_position_bv
	"realizable (o1[1]:bv[8] = i1[0]:bv[8]) && G(o1[t+1]:bv[8] = i1[t]:bv[8])"
	": T" FAIL_REGEX "Error|: F|UNKNOWN" REQUIRES bv ltlsynt)
