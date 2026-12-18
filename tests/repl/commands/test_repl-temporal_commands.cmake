include(add_repl_test)

#
# Every temporal operator under the commands that keep it or refuse it, and
# the core and counter-strategy of each binary operator with a spare conjunct.
#

set(_o "o1[t]:bv[1] = 1")
set(_i "i1[t]:bv[1] = 1")
set(_oa "o1\\[t\\]:bv\\[1\\](' = 0| = 1)")
set(_ia "i1\\[t\\]:bv\\[1\\](' = 0| = 1)")
set(_plain --color false --benchmarks false)

# temporal_commands(<op> <formula> <printed regex>): the normal forms keep the
# operator, a substitution reaches under it, and solve and lgrs refuse it.
function(temporal_commands op formula printed)
	foreach(_cmd cnf mnf "onf o1" qelim)
		string(REPLACE " " "_" _name "${_cmd}")
		add_repl_test(temporal_commands-${op}-${_name}
			"fragment ctl_star. ${_cmd} ${formula}"
			"%1: ${printed}\n" NO_TRACE FLAGS ${_plain} REQUIRES bv)
	endforeach()
	add_repl_test(temporal_commands-${op}-subst
		"${formula}. s %1[${_o} / ${_i}]" "%2: [^\n]*i1\\[t\\]" NO_TRACE
		FAIL_REGEX "%2: [^\n]*o1\\[t\\]" FLAGS ${_plain} REQUIRES bv)
	foreach(_cmd solve lgrs)
		add_repl_test(temporal_commands-${op}-${_cmd}
			"${_cmd} ${formula}" "Found temporal quantifier in formula"
			NO_FAIL_REGEX NO_TRACE REQUIRES bv)
	endforeach()
endfunction()

temporal_commands(always "G (${_o})" "always ${_oa}")
temporal_commands(sometimes "F (${_o})" "F ${_oa}")
temporal_commands(once "G (O (${_o}))" "always \\(T S ${_oa}\\)")
temporal_commands(historically "G (H (${_o}))"
	"always (\\(F T ${_oa}\\)|!\\(T S \\(!${_oa}\\)\\))")
temporal_commands(until "(${_i}) U (${_o})" "${_ia} U ${_oa}")
temporal_commands(release "(${_i}) R (${_o})" "${_ia} R ${_oa}")
temporal_commands(weak_until "(${_o}) W (${_i})" "${_oa} W ${_ia}")
temporal_commands(since "G ((${_i}) S (${_o}))" "always \\(${_ia} S ${_oa}\\)")
temporal_commands(trigger "G ((${_i}) T (${_o}))" "always \\(${_ia} T ${_oa}\\)")
temporal_commands(path_all "A (G (${_o}))" "A always ${_oa}")
temporal_commands(path_some "E (F (${_o}))" "E F ${_oa}")

# An instantiation under the operator folds its atom.
foreach(_case "always;G" "sometimes;F")
	list(GET _case 0 _name)
	list(GET _case 1 _op)
	add_repl_test(temporal_commands-${_name}-inst
		"i (${_op} (${_o}))[o1[t]:bv[1] / 0]" "%1: F\n" NO_TRACE
		FLAGS ${_plain} REQUIRES bv)
endforeach()

# temporal_core(<op> <unrealizable formula> <printed regex>): the conjunct over
# o2 is realizable alone, so the core is the other one.
function(temporal_core op formula printed)
	set(_spec "(${formula}) && (G (o2[t]:bv[1] = 1))")
	add_repl_test(temporal_commands-${op}-unrealizable_core
		"unrealizable_core ${_spec}" "\n${printed}\n"
		NO_TRACE FLAGS ${_plain} REQUIRES ltlsynt bv)
	add_repl_test(temporal_commands-${op}-explain
		"explain ${_spec}"
		"unrealizable core:\n  ${printed}\n.*environment counter-strategy"
		FAIL_REGEX "core:\n[^\n]*\n  o2" NO_TRACE FLAGS ${_plain} REQUIRES ltlsynt bv)
endfunction()

temporal_core(until "(${_o}) U (${_i})" "${_oa} U ${_ia}")
temporal_core(release "(${_o}) R (${_i})" "${_oa} R ${_ia}")
temporal_core(since "G ((${_o}) S (${_i}))" "always \\(${_oa} S ${_ia}\\)")
temporal_core(trigger "G ((${_o}) T (${_i}))" "always \\(${_oa} T ${_ia}\\)")

# A core prints the type of each variable that is not a stream, so it reads
# back as it was decided: printed without it, the renamed bound variable of
# this core read as tau, and sat of the printed core answered T.
add_repl_test(temporal_commands-unrealizable_core_types_its_variables
	"unrealizable_core ex x (x:bv[1] != 0 && x:bv[1] != 1)"
	"ex [a-z0-9]+(:bv\\[1\\])? [a-z0-9]+:bv\\[1\\] != 0" REQUIRES bv)
add_raw_repl_test(temporal_commands-unrealizable_core_reads_back
	"c=$(${TAU_RUN} -e 'unrealizable_core ex x (x:bv[1] != 0 && x:bv[1] != 1)' 2>&1 | grep '^ex '); echo \"core=$c\"; ${TAU_RUN} -e \"sat $c\" 2>&1 | grep '^%'"
	"core=ex [a-z0-9]+(:bv\\[1\\])? [^~]*%1: F" FAIL_REGEX "%1: T" REQUIRES bv)
# A core of typed constants only keeps their types too: printed as
# `1+1 = 0`, it read back as tau, which has no arithmetic.
add_repl_test(temporal_commands-unrealizable_core_types_its_constants
	"unrealizable_core (1:bv[2] + 1:bv[2]) = 0:bv[2]"
	"1:bv\\[2\\] *\\+ *1:bv\\[2\\][^\n]*= *0:bv\\[2\\]" REQUIRES bv)
add_raw_repl_test(temporal_commands-unrealizable_core_of_constants_reads_back
	"c=$(${TAU_RUN} -e 'unrealizable_core (1:bv[2] + 1:bv[2]) = 0:bv[2]' 2>&1 | grep 'bv.2.*='); echo \"core=$c\"; ${TAU_RUN} -e \"sat $c\" 2>&1 | grep '^%'"
	"core=[^~]*%1: F" FAIL_REGEX "%1: T|no arithmetic" REQUIRES bv)
# The operand of a cast is typed on its own: the `{ 7 }:bv[3]` beside the
# cast says nothing of the width of the 1 under it, and printed as
# `(bv[3]) 1 = { 7 }:bv[3]` the core was refused by type inference.
add_repl_test(temporal_commands-unrealizable_core_types_a_cast_operand
	"unrealizable_core (bv[3]) 1:bv[2] = {7}:bv[3]"
	"\\(bv\\[3\\]\\) 1:bv\\[2\\] = \\{ 7 \\}:bv\\[3\\]" REQUIRES bv)
add_raw_repl_test(temporal_commands-unrealizable_core_of_a_cast_operand_reads_back
	"c=$(${TAU_RUN} -e 'unrealizable_core (bv[3]) 1:bv[2] = {7}:bv[3]' 2>&1 | grep '^(bv'); echo \"core=$c\"; ${TAU_RUN} -e \"sat $c\" 2>&1 | grep -E '^%|Incompatible'"
	"core=[^~]*%1: F" FAIL_REGEX "%1: T|Incompatible" REQUIRES bv)
# The cast gives its own type to the atom around it, so a 0 or 1 beside it
# needs none: 3 extended to 3 bits is not the 3-bit 1, which is 7.
add_repl_test(temporal_commands-unrealizable_core_cast_types_its_atom
	"unrealizable_core (bv[3]) 1:bv[2] = 1:bv[3]"
	"\\(bv\\[3\\]\\) 1:bv\\[2\\] = 1" REQUIRES bv)
add_raw_repl_test(temporal_commands-unrealizable_core_beside_a_cast_reads_back
	"c=$(${TAU_RUN} -e 'unrealizable_core (bv[3]) 1:bv[2] = 1:bv[3]' 2>&1 | grep '^(bv'); echo \"core=$c\"; ${TAU_RUN} -e \"sat $c\" 2>&1 | grep -E '^%|Incompatible'"
	"core=[^~]*%1: F" FAIL_REGEX "%1: T|Incompatible" REQUIRES bv)

# Every statement starts at step 0 in a core too (README "Lookback
# initialization"): always o1[t] = 1 meets o1[0] = 0 at step 0, and
# always o3[t] = 1 meets o3[1] = 0. Unguarded, o2[t-1] at step 0 reads
# before step 0, and the specification is refused, naming the read: no
# core comes from the old start.
add_repl_test(temporal_commands-unrealizable_core_read_before_step_0
	"unrealizable_core (always (o2[t-1]:bv[1] = 0 && o3[t]:bv[1] = 1 && o1[t]:bv[1] = 1)) && (o3[1]:bv[1] = 0) && (o1[0]:bv[1] = 0)"
	"o2\\[t-1\\](:bv\\[1\\])? at step 0 is a read before step 0"
	FAIL_REGEX "\nalways|\nrealizable|Assertion|Segmentation fault"
	NO_TRACE FLAGS ${_plain} REQUIRES ltlsynt bv)
# Guarded by [t > 0], the specification is decided. Its core, in the
# parts the start at step 0 writes, read back conflicts under the same
# start: sat of it is F.
add_raw_repl_test(temporal_commands-unrealizable_core_from_step_0_reads_back
	"c=$(${TAU_RUN} -e 'unrealizable_core (always (([t > 0] -> o2[t-1]:bv[1] = 0) && o3[t]:bv[1] = 1 && o1[t]:bv[1] = 1)) && (o3[1]:bv[1] = 0) && (o1[0]:bv[1] = 0)' 2>&1 | grep '^always ' | awk '{ printf \"%s(%s)\", (NR > 1 ? \" && \" : \"\"), $0 }'); echo \"core=$c\"; ${TAU_RUN} -e \"sat $c\" 2>&1 | grep '^%'"
	"core=\\(always [^~]*%1: F" FAIL_REGEX "%1: T|core=(\r|\n|$)"
	REQUIRES ltlsynt bv)
