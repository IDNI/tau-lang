# The printed form of an sbf value of at most 12 atoms depends only on the
# value and the names of its variables: a canonical cover computed with the
# atoms in order of name, literals and clauses sorted as text. Before, the
# clauses were the paths of the decision diagram in the order in which the
# session first saw the names, so the same value printed differently after
# other commands, or when the names came in another order inside one
# constant. A value of more than 12 atoms gets the same cover, computed on
# the engine's own diagram, while it has at most 256 clauses. Each case
# below printed otherwise on devel 4641b3a1b (the text devel printed is in
# the comment), except those marked as controls.

include(add_repl_test)

# devel: %2: { a' c d | c d' }:sbf (d seen first)
add_repl_test(sbf_canonical_print-after_other_value
	"n {d}:sbf. n {c & (a' | d')}:sbf"
	"%2: \\{ a' c \\| c d' \\}:sbf[\r\n]" NO_TRACE)
# devel: %1: { a c d' | a' c }:sbf
add_repl_test(sbf_canonical_print-alone
	"n {c & (a' | d')}:sbf"
	"%1: \\{ a' c \\| c d' \\}:sbf[\r\n]" NO_TRACE)
# devel: %2: { a b' | b }:sbf
add_repl_test(sbf_canonical_print-two_atoms_seen_in_reverse
	"n {b}:sbf. n {a | b}:sbf"
	"%2: \\{ a \\| b \\}:sbf[\r\n]" NO_TRACE)
# devel: %3: { x y z' | x z }:sbf
add_repl_test(sbf_canonical_print-three_atoms_seen_in_reverse
	"n {z}:sbf. n {y}:sbf. n {x & (y | z)}:sbf"
	"%3: \\{ x y \\| x z \\}:sbf[\r\n]" NO_TRACE)
# devel: %1: { a d' | d }:sbf (the order inside one constant counted too)
add_repl_test(sbf_canonical_print-order_inside_the_constant
	"n {d | a}:sbf"
	"%1: \\{ a \\| d \\}:sbf[\r\n]" NO_TRACE)
# devel: %1: { a b c e f' | a b c e' | a b' e f' | a b' e' | b c' e f' | b c' e' | e f }:sbf
add_repl_test(sbf_canonical_print-five_atoms
	"n {e f | b c' | a}:sbf"
	"%1: \\{ a \\| b c' \\| e f \\}:sbf[\r\n]" NO_TRACE)
# devel: %4: { a b' c' e' f | a b' c' f' | a c e' f | a c f' | b c' e' f | b c' f' | e f }:sbf
add_repl_test(sbf_canonical_print-five_atoms_after_other_values
	"n {f}:sbf. n {e}:sbf. n {c}:sbf. n {e f | b c' | a}:sbf"
	"%4: \\{ a \\| b c' \\| e f \\}:sbf[\r\n]" NO_TRACE)
# names of several letters (var mode) are ordered as text, x10 before x2;
# devel: %2: { x10 x2' | x2 }:sbf
add_repl_test(sbf_canonical_print-names_of_several_letters
	"n {x2}:sbf. n {x10 | x2}:sbf"
	"%2: \\{ x10 \\| x2 \\}:sbf[\r\n]" FLAGS --charvar false NO_TRACE)
# a value reached through solve; devel: x := { a d' | d }:sbf
add_repl_test(sbf_canonical_print-solve_value
	"solve x:sbf = {d | a}:sbf"
	"x := \\{ a \\| d \\}:sbf[\r\n]" NO_TRACE)
# devel: x := { a' c d | c d' }:sbf
add_repl_test(sbf_canonical_print-solve_value_after_other_value
	"n {d}:sbf. solve x:sbf = {c & (a' | d')}:sbf"
	"x := \\{ a' c \\| c d' \\}:sbf[\r\n]" NO_TRACE)
# a stream value printed by run; devel: o1[0] := a d' | d
add_repl_test(sbf_canonical_print-run_output
	"o1:sbf := out console. run 1 steps G (o1[t] = {d | a}:sbf)"
	"o1\\[0\\] := a \\| d[\r\n]" NO_TRACE)
# a history entry read back; devel: %1/%: { a d' | d }:sbf
add_repl_test(sbf_canonical_print-history_entry
	"n {d | a}:sbf. history %1"
	"%1/%: \\{ a \\| d \\}:sbf[\r\n]" NO_TRACE)
# control: a multiplexer whose data atoms come before its selectors in name
# order prints as its eight clauses, as on devel; the paths of the decision
# diagram in name order would be 651 clauses
add_repl_test(sbf_canonical_print-multiplexer
	"n {x' y' z' a | x' y' z b | x' y z' c | x' y z d | x y' z' e | x y' z f | x y z' g | x y z h}:sbf"
	"%1: \\{ a x' y' z' \\| b x' y' z \\| c x' y z' \\| d x' y z \\| e x y' z' \\| f x y' z \\| g x y z' \\| h x y z \\}:sbf[\r\n]" NO_TRACE)
# control, round trip: the printed text reads back as the value
add_repl_test(sbf_canonical_print-reads_back
	"n ({e f | b c' | a}:sbf = {a | b c' | e f}:sbf)"
	"%1: T[\r\n]" NO_TRACE)
# 12 atoms, the most the canonical form covers;
# devel: %1: { a b c d e f g h i j k l' | b c d e f g h i j k l }:sbf
add_repl_test(sbf_canonical_print-twelve_atoms
	"n {(l | a) b c d e f g h i j k}:sbf"
	"%1: \\{ a b c d e f g h i j k \\| b c d e f g h i j k l \\}:sbf[\r\n]" NO_TRACE)
# control: 12 atoms after a value that gives l the first id print as alone
add_repl_test(sbf_canonical_print-twelve_atoms_after_other_value
	"n {l}:sbf. n {(l | a) b c d e f g h i j k}:sbf"
	"%2: \\{ a b c d e f g h i j k \\| b c d e f g h i j k l \\}:sbf[\r\n]" NO_TRACE)
# 13 atoms: the cover is computed on the engine's diagram, splitting on the
# atoms in order of name; devel printed the engine's clauses, with m first:
# %1: { a b c d e f g h i j k l m' | b c d e f g h i j k l m }:sbf
add_repl_test(sbf_canonical_print-thirteen_atoms
	"n {(m | a) b c d e f g h i j k l}:sbf"
	"%1: \\{ a b c d e f g h i j k l \\| b c d e f g h i j k l m \\}:sbf[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|a'|m'" NO_TRACE)
# devel, with a first: %1: { a b c d e f g h i j k l | a' b c d e f g h i j k l m }:sbf
add_repl_test(sbf_canonical_print-thirteen_atoms_other_order_inside
	"n {(a | m) b c d e f g h i j k l}:sbf"
	"%1: \\{ a b c d e f g h i j k l \\| b c d e f g h i j k l m \\}:sbf[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|a'|m'" NO_TRACE)
# the same value after a value that gives m the first id; devel:
# %2: { a b c d e f g h i j k l m' | b c d e f g h i j k l m }:sbf
add_repl_test(sbf_canonical_print-thirteen_atoms_after_other_value
	"n {m}:sbf. n {(a | m) b c d e f g h i j k l}:sbf"
	"%2: \\{ a b c d e f g h i j k l \\| b c d e f g h i j k l m \\}:sbf[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|a'|m'" NO_TRACE)
# a value of 32 atoms and 65536 clauses is printed, and the next command
# still answers (its covers are too large, and the print leaves the shared
# node table usable);
# devel: %2: { v8 v9 w8 w9' | v8 v9 w8' | w8 w9 }:sbf
add_repl_test(sbf_canonical_print-large_value_then_another
	"n {(a0 | b0) & (a1 | b1) & (a2 | b2) & (a3 | b3) & (a4 | b4) & (a5 | b5) & (a6 | b6) & (a7 | b7) & (a8 | b8) & (a9 | b9) & (a10 | b10) & (a11 | b11) & (a12 | b12) & (a13 | b13) & (a14 | b14) & (a15 | b15)}:sbf. n {w8 w9 | v8 v9}:sbf"
	"%2: \\{ v8 v9 \\| w8 w9 \\}:sbf[\r\n]" NO_TRACE TIMEOUT 300)

# The 512 choices have a dual cover of nine clauses. Parity has no
# short cover in either polarity and takes the name-ordered Shannon form.
foreach(order IN ITEMS forward reverse)
	if(order STREQUAL "forward")
		set(atoms "a0 b0 a1 b1 a2 b2 a3 b3 a4 b4 a5 b5 a6 b6 a7 b7 a8 b8")
	else()
		set(atoms "b8 a8 b7 a7 b6 a6 b5 a5 b4 a4 b3 a3 b2 a2 b1 a1 b0 a0")
	endif()
	add_repl_test(sbf_canonical_print-nine_pairs_${order}
		"n {${atoms}}:sbf. n {(a0 | b0) & (a1 | b1) & (a2 | b2) & (a3 | b3) & (a4 | b4) & (a5 | b5) & (a6 | b6) & (a7 | b7) & (a8 | b8)}:sbf"
		"%2: \\{ \\(a0 \\| b0\\) \\(a1 \\| b1\\) \\(a2 \\| b2\\) \\(a3 \\| b3\\) \\(a4 \\| b4\\) \\(a5 \\| b5\\) \\(a6 \\| b6\\) \\(a7 \\| b7\\) \\(a8 \\| b8\\) \\}:sbf[\r\n]" NO_TRACE)
	add_repl_test(sbf_canonical_print-parity_${order}
		"n {${atoms}}:sbf. n {a0 ^ a1 ^ a2 ^ a3 ^ a4 ^ a5 ^ a6 ^ a7 ^ a8 ^ b0 ^ b1 ^ b2 ^ b3}:sbf"
		"%2: \\{ a0 \\^ \\(a1 \\^ \\(a2 " NO_TRACE)
endforeach()
