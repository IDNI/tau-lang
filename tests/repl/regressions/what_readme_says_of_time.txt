# What README says of time, values of type tau, updates and past operators, sentence by
# sentence, as questions by readers who had not seen the code.

# README: "They are read as one specification, their conjunction: `A. B.` is `A && B`, with the
# same verdicts and the same runs."
readme_a_middle_statement_connects_first_and_last
	right T
	> sat { o1[0]:bv[1] = 0. G(o2[t]:bv[1] = o1[t]:bv[1]). o2[0]:bv[1] = 1. }:tau = 0

# README: "Definitions and stream declarations may stand before, between and after them."
readme_a_later_declaration_changes_the_player
	right T
	> sat { G(i7[t] = 1). p() := i7[0] = 1. p(). i7:bv[1] := out console. }:tau != 0

# README: "Definitions and stream declarations may stand before, between and after them."
readme_a_last_definition_used_by_first_statement
	right T
	> sat { p(). o1[1]:bv[1] = 0. p() := H(o1[t]:bv[1] = 1). }:tau != 0

# README: "Each statement says for itself when it holds: no `always` is added, and one that reads
# a time `t` outside every temporal operator is refused and named, whatever the others say."
readme_a_open_middle_statement_beside_false
	right refused
	right text o7
	> sat { F. o7[t]:bv[1] = 0. G(o7[t]:bv[1] = 0). }:tau = 0

# README: "A term beside a formula is an error, and all statements are read under one [overflow
# mode](#typed-widths-overflow-off) and one [rounding mode](#floating-point), so an `overflow` or
# a `rounding` directive stands before the first of them."
readme_a_term_between_two_closed_statements
	right refused
	> sat { o1[0] = 1. 0:sbf. o2[0] = 1. }:tau != 0

# README: "A term beside a formula is an error, and all statements are read under one [overflow
# mode](#typed-widths-overflow-off) and one [rounding mode](#floating-point), so an `overflow` or
# a `rounding` directive stands before the first of them."
readme_a_rounding_after_a_boolean_statement
	right refused
	> sat { o1[0] = 1. rounding down. o2[0] = 0. }:tau != 0

# README: "A term beside a formula is an error, and all statements are read under one [overflow
# mode](#typed-widths-overflow-off) and one [rounding mode](#floating-point), so an `overflow` or
# a `rounding` directive stands before the first of them."
readme_a_overflow_after_the_first_statement
	right refused
	> sat { o1[0] = 1. overflow off. o2[0]:bv[2] = 0. }:tau != 0

# README: "The same holds for a specification given to the API, for an update, for a rule on an
# input stream (`i0[0] : tau := always o5[t] = 1. always o6[t] = 0.`) and inside a constant, `{
# always o1[t] = 0. always o2[t] = 1. }:tau`; there a `.` between two statements is followed by a
# space or a new line."
readme_a_both_statements_of_a_console_value
	right o3 1
	> run 1 steps G(o3[t]:bv[1] = 1 <-> i1[t]:tau = 0)
	> G(o1[t]:bv[1] = 0). F(o1[t]:bv[1] = 1).

# README: "The same holds for a specification given to the API, for an update, for a rule on an
# input stream (`i0[0] : tau := always o5[t] = 1. always o6[t] = 0.`) and inside a constant, `{
# always o1[t] = 0. always o2[t] = 1. }:tau`; there a `.` between two statements is followed by a
# space or a new line."
readme_a_update_has_two_outputs
	right o5 x 1 1
	right o6 x 0 0
	> run 3 steps G(u[t] = { G(o5[t]:bv[1] = 1). G(o6[t]:bv[1] = 0). }:tau)

# README: "The same holds for a specification given to the API, for an update, for a rule on an
# input stream (`i0[0] : tau := always o5[t] = 1. always o6[t] = 0.`) and inside a constant, `{
# always o1[t] = 0. always o2[t] = 1. }:tau`; there a `.` between two statements is followed by a
# space or a new line."
readme_a_period_inside_a_named_input_rule
	right o1 1
	right o2 1
	> run 1 steps G(o1[t]:bv[1] = 1 <-> i1[t]:tau <= { o3[0]:bv[1] = 0 }:tau) && G(o2[t]:bv[1] = 1 <-> i1[t] <= { F(o4[t]:bv[1] = 1) }:tau && i1[t] != 0)
	> i1[0] : tau := G(o3[t]:bv[1] = 0). F(o4[t]:bv[1] = 1).

# README: "**On a line of the REPL a `.` ends the command**, so there `run A. B.` runs `A`, and
# then reads `B` as a command of its own: write `run A && B`."
readme_a_period_after_run_starts_a_new_question
	right o1 0
	right T
	> run 1 steps G(o1[t]:bv[1] = 0). sat o1[0]:bv[1] = 1

# README: "Without `: sbf`, `flip` would take its type from its call, and be of type `sbf` as well
# (see [The type of a definition](#the-type-of-a-definition))."
readme_a_untyped_flip_at_a_proper_sbf_element
	right T
	> flip(x) := x'
	> valid flip({a}:sbf) = {a'}:sbf

# README: "The number one over `bv[8]` stands in braces, `{ 1 }:bv[8]`: a bare `1` is the top of
# the type, all bits set, which is 255 there (see [`0` and `1` in
# bitvectors](#0-and-1-in-bitvectors))."
readme_a_top_and_unit_pass_through_one_function
	right T
	> flip(x) := x'
	> valid flip(1:bv[8]) = 0 && flip({1}:bv[8]) = {254}:bv[8]

# README: "which states that at each point in time after the first, either the conjunction of the
# current output with the previous output and with the current input, has to be 0, or, the output
# has to equal the input."
readme_a_neither_disjoint_nor_equal_at_second_step
	right F
	> sat G([t > 0] -> (o1[t]:bv[2] & o1[t-1] & i1[t] = 0 || o1[t] = i1[t])) && o1[0] = 1 && (i1[1] = 1 -> o1[1] = {2}:bv[2])

# README: "which states that at each point in time after the first, either the conjunction of the
# current output with the previous output and with the current input, has to be 0, or, the output
# has to equal the input."
readme_a_equality_can_rescue_a_nonempty_meet
	right T
	> sat G([t > 0] -> (o1[t]:bv[2] & o1[t-1] & i1[t] = 0 || o1[t] = i1[t])) && o1[0] = 1 && (i1[1] = 1 -> o1[1] = 1)

# README: "which defines a function (rather than a predicate) and alternates between 0 and 1
# depending on the parity of n in the `sbf` Boolean algebra (see below in [Type
# System](#type-system))."
readme_a_parity_of_two_calls_in_the_same_equation
	right T
	> g[0](y):sbf := 0
	> g[n](y):sbf := g[n-1](y)'
	> valid all y:sbf (g[4](y) = 0 && g[5](y) = 1)

# README: "For example, `G([t > 0] -> o1[t] & o1[t-1] & i1[t] = 0)` requires the current output,
# the preceding output and the current input to have empty intersection at every step after the
# first."
readme_a_only_the_third_factor_clears_the_meet
	right T
	> sat G([t > 0] -> o1[t]:bv[3] & o1[t-1] & i1[t] = 0) && o1[0] = {3}:bv[3] && (i1[1] = {6}:bv[3] -> o1[1] = {5}:bv[3])

# README: "For example the output stream variable `o1[t-2]` means "the value in output stream
# number 1 two time-steps ago"."
readme_a_second_previous_output_after_a_pulse
	right o1 1 0 1 0 1
	> run 5 steps o1[0]:bv[1] = 1 && o1[1] = 0 && G([t >= 2] -> o1[t] = o1[t-2])

# README: "For example `i2[t-3]` means "the input in the input stream 2 three time-steps ago"."
readme_a_third_previous_input_and_current_differ
	right o1 0 0 0 1 0
	input data 1 0 1 0 0
	> i2:bv[1] := in file("data")
	> run 5 steps G(o1[t]:bv[1] = 1 <-> ([t >= 3] && i2[t] != i2[t-3]))

# README: "The key point now is that a `G` (globally) statement will quantify all scoped `t`
# universally, while an `F` (eventually) statement will quantify them existentially."
readme_a_two_eventualities_need_not_share_a_step
	right T
	> sat (F(o1[t]:bv[1] = 0 && [t = 1])) && (F(o1[t] = 1 && [t = 0])) && G([t > 1] -> o1[t] = 1)

# README: "A specification, or a conjunct of one, that reads a stream at a relative step (`o1[t]`,
# `o1[t-1]`, `[t > 2]`) outside every temporal operator is refused as too open."
readme_a_unscoped_clock_in_dead_conditional
	right refused
	right text too open
	> sat T ? (G o1[t]:bv[1] = 1) : [t > 2]

# README: "This also applies inside a constant such as `{ o1[t] = 0 }:tau` and to a value typed
# for a stream of type `tau`."
readme_a_outer_always_does_not_close_a_quoted_clock
	right refused
	right text too open
	> sat G(o1[t]:tau = { [t = 1] || G(o2[t] = 0) }:tau)

# README: "This also applies inside a constant such as `{ o1[t] = 0 }:tau` and to a value typed
# for a stream of type `tau`."
readme_a_unscoped_time_in_an_ordinary_console_value
	open
	right text too open|outside a temporal operator
	right no o1\[0\] *:= [^\n]*o7
	> run 1 steps G(o1[t]:tau = i1[t]:tau)
	> o7[t]:bv[1] = 1
	> quit.

# README: "Fixed steps such as `o1[0] = 1` need no temporal operator, nor does a part that reads
# no stream (`<:c> = 0 && (sometimes o1[t] = <:c>)`), and a definition whose body reads a stream
# at a relative step is accepted where it is called under one."
readme_a_same_relative_body_under_past_and_future
	right T
	> lit() := o1[t]:bv[1] = 1
	> sat (H lit()) && F(!lit()) && o1[0] = 1

# README: "A specification starts at step 0: one that reads `t` outside every temporal operator is
# refused as too open (see above); a formula, or a conjunct of one, without a future operator,
# such as `H (o1[t] = 0)` or `(o1[t] = 1) S (o2[t] = 1)`, is a statement about step 0 only, as in
# TLSF and LTL, and each command warns about it and suggests writing `always (...)` around it to
# state it at every step; and `(o1[t] = 1) U [t = 0]` is satisfiable as written and unsatisfiable
# inside `G(...)`."
readme_a_warn_about_past_conjunct_beside_future
	open
	right T
	right text step 0 only
	right text always
	> sat (H(o1[t]:bv[1] = 1)) && F(o1[t] = 0)

# README: "`!(x < y)` does not give `y <= x` there."
readme_a_two_incomparable_sbf_parts_cover_top
	right T
	> sat ex x,y (x:sbf | y:sbf = 1 && x & y = 0 && !(x < y) && !(y <= x))

# README: "A quantifier can bind several variables at once, so `all x, y, z ...` is shorthand for
# `all x all y all z ...`, and likewise for `ex`."
readme_a_each_existential_depends_on_three_universals
	right T
	> valid all x,y,z ex a,b,c (a = x' && b = y' && c = z' && a & b & c = (x | y | z)')

# README: "The colon of `A ? B : C` can touch the first name in C, even if a type has that name
# too."
readme_a_tight_colon_in_a_nested_else
	right F
	> type w = bv[2]
	> sat all w:sbf (F ? T : (F ? T :w = 0))

# README: "The precedence of the logical operators/quantifiers is as follows (from higher
# precedence to lower): `! ...`, `F ...`, `G ...`, `O ...`, `H ...` > `... U ...`, `... R ...`,
# `... W ...`, `... S ...`, `... T ...` > `&&` > `^^` > `||` > `<->` > `<-` > `->` > `ex ... ...`
# > `all ... ...` > `... ? ... : ...` > and, loosest of all, the semantic operators `- ...` > `...
# &&& ...` > `... ||| ...` (see [Operator precedence](#operator-precedence))."
readme_a_equivalence_binds_before_reverse_implication
	right T
	> sat F <-> T <- F

# README: "The precedence of the logical operators/quantifiers is as follows (from higher
# precedence to lower): `! ...`, `F ...`, `G ...`, `O ...`, `H ...` > `... U ...`, `... R ...`,
# `... W ...`, `... S ...`, `... T ...` > `&&` > `^^` > `||` > `<->` > `<-` > `->` > `ex ... ...`
# > `all ... ...` > `... ? ... : ...` > and, loosest of all, the semantic operators `- ...` > `...
# &&& ...` > `... ||| ...` (see [Operator precedence](#operator-precedence))."
readme_a_exclusive_or_between_meet_and_join
	right T
	> sat T || T ^^ T && T

# README: "`O φ` (once: φ held at some step up to now) and `H φ` (historically: φ held at every
# step up to now) are the past duals of `F` and `G`, read as `true S φ` and `!(true S !φ)`; for
# example `G(o1[t] = 1 -> once i1[t] = 1)` says that every grant `o1` follows a request `i1`."
readme_a_once_includes_a_last_step_request
	right T
	> set ltl-semantics finite
	> sat G([t <= 1]) && F([t = 1]) && G(o1[t]:bv[1] = 1 <-> [t = 1]) && F(once(o1[t] = 1))

# README: "An operand of `S` or `T` may read the future, as in `O (F (i1[t] = 1))`; in a formula
# that reads an input, the operator's value at a step then depends on inputs not given yet."
readme_a_future_in_the_right_operand_of_trigger
	right F
	> realizable G([t = 0] -> (o1[t]:bv[1] = 1 <-> ((i2[t]:bv[1] = 0) T (F(i1[t]:bv[1] = 1)))))

# README: "Over finite traces (`ltl-semantics finite`) a future operator in an operand of `S` or
# `T` reads only the steps of the trace, as one outside them does:"
readme_a_historically_can_see_the_last_witness
	right T
	> set ltl-semantics finite
	> sat G([t <= 1]) && F([t = 1] && H(F([t = 1] && o1[t]:bv[1] = 1))) && o1[0] = 0

# README: "A top-level conjunct `O ψ` (or `H ψ`, `φ S ψ`, `φ T ψ`) is a statement about step 0,
# whatever stands beside it:"
readme_a_root_trigger_cannot_wait_for_the_second_step
	right F
	> sat ((G(o1[t]:bv[1] = 0)) T [t = 1]) && G([t >= 2] -> o2[t]:bv[1] = o2[t-2])

# README: "`run` executes a pure past formula with a lookback of its own as a safety formula, with
# each `S` compiled to an auxiliary output stream."
readme_a_since_with_a_guarded_previous_request
	right o1 0 0 1 1 0
	input data 0 1 0 0 0
	> i1:bv[1] := in file("data")
	> run 5 steps G(o1[t]:bv[1] = 1 <-> ([t < 4] S ([t > 0] && i1[t-1] = 1)))

# README: "The rewrite keeps the meaning, also under `U`, `R` and `W`:"
readme_a_weak_until_can_end_at_shifted_zero
	right T
	> sat ((o1[t]:bv[1] = 1) W (o1[t+2] = 1)) && o1[0] = 0 && o1[1] = 0 && o1[2] = 1

# README: "In a clause with `S` or `T` each past operator keeps to the steps it read before the
# rewrite: the steps the delay adds stand for steps before step 0, where `S` finds no witness and
# `T` asks nothing, so `G((o1[t+1] = 1) S (o2[t] = 1))` is `G((o1[t] = 1) S (o2[t-1] = 1 && [t >=
# 1]))` read from step 1."
readme_a_no_trigger_obligation_during_the_delay
	right T
	> sat G((o1[t+2]:bv[1] = 0) T (o2[t+1]:bv[1] = 1)) && o2[0] = 0

# README: "A forward shift moves that question to the corresponding delayed step."
readme_a_past_witness_at_the_wrong_delayed_step
	right F
	> sat ((o1[t+2]:bv[1] = 1) S (o2[t+1]:bv[1] = 1)) && o2[0] = 1 && o2[1] = 0 && o1[2] = 1

# README: "The [missing-step rules](#finite-traces-ltlf) apply inside `S` and `T` too."
readme_a_starred_left_trigger_at_the_last_step
	right T
	> set ltl-semantics finite
	> sat G([t <= 1]) && F([t = 1] && ((o1[t+1*]:bv[1] = 1) T [t = 1]))

# README: "`!=`, and `<=` and `>=` on a total order, are negations of these, so there it is the
# other way round."
readme_a_starred_order_under_historically
	right F
	> set ltl-semantics finite
	> sat F(H(o1[t+1*]:bv[2] <= o1[t]) && [t = 1]) && G([t <= 1])

# README: "The semantics are those in force when a command takes the formula, not when its line is
# read: a `set ltl-semantics` earlier on the same line applies, and a definition is read under the
# semantics of the command that calls it."
readme_a_later_command_on_line_calls_an_old_body
	right F
	> later() := G(o1[t+2]:bv[1] = 1)
	> set ltl-semantics finite. sat later()

# README: "So is a formula stored in the history as it was typed."
readme_a_stored_release_changes_to_finite
	right F
	> [t = 1] R (o1[t+1]:bv[1] = 1)
	> set ltl-semantics finite. sat %1 && G([t <= 1])

# README: "A future operator that a plain definition brings in leaves the conjuncts beside it as
# written, statements of their own."
readme_a_eventuality_from_a_call_does_not_extend_once
	right T
	> later() := F(o1[t]:bv[1] = 0)
	> sat later() && O(o1[t]:bv[1] = 1)

# README: "A forward reference in the offsets of a recurrence relation is refused."
readme_a_recursive_call_cannot_advance_even_in_a_branch
	right refused
	right text forward|offset|index
	> p[n](x) := (x = 0 ? T : p[n+1](x))

# README: "A decision remembers one bit for each `S`, `ψ ∨ (φ ∧ the bit one step back)`, and reads
# `T` as the dual `¬(¬φ S ¬ψ)`."
readme_a_trigger_remembers_failure_at_the_releasing_step
	right F
	> sat F([t = 2] && ([t = 1] T (o1[t]:bv[1] = 1))) && o1[1] = 0

# README: "`F φ ≡ T U φ`, `G φ ≡ ¬ F ¬ φ ≡ ⊥ R φ`, `φ W ψ ≡ G φ ∨ (φ U ψ)`."
readme_a_weak_until_branch_can_last_forever
	right T
	> valid (H(o1[t]:bv[1] = 1) W (o2[t]:bv[1] = 1)) <-> (G(H(o1[t] = 1)) || (H(o1[t] = 1) U (o2[t] = 1)))

# README: "`all x G φ` is `G all x φ` and `ex x F φ` is `F ex x φ`, where quantifier elimination
# then decides it as any other."
readme_a_existential_witness_at_one_past_step
	right T
	> sat ex x:sbf F([t = 1] && H(o1[t]:sbf = x) && x != 0 && x != 1)

# README: "`all x F φ` and `ex x G φ` do not exchange, since the value would then depend on the
# step."
readme_a_two_values_can_have_distinct_witness_times
	right T
	> sat (all x:bv[1] F(o1[t]:bv[1] = x)) && G(o1[t] = 1 <-> [t = 1])

# README: "In the same way `all` moves to the left of `U`, `W` and `S` and to the right of `R` and
# `T`, and `ex` to the other side, when the operand it does not move to has no `x`:"
readme_a_universal_left_of_since_at_the_witness
	right T
	> sat F([t = 1] && all x:sbf ((o1[t]:sbf = x) S [t = 1]))

# README: "In the same way `all` moves to the left of `U`, `W` and `S` and to the right of `R` and
# `T`, and `ex` to the other side, when the operand it does not move to has no `x`:"
readme_a_existential_left_of_trigger_can_stop_history
	right T
	> sat F([t = 1] && ex x:sbf ((o1[t]:sbf = x) T [t = 1]))

# README: "In the same way `all` moves to the left of `U`, `W` and `S` and to the right of `R` and
# `T`, and `ex` to the other side, when the operand it does not move to has no `x`:"
readme_a_existential_right_of_weak_until_can_be_unused
	right T
	> sat ex x:sbf ((o1[t]:sbf = 0) W (o2[t]:sbf != x && o2[t] = x))

# README: "A `historically` names a value as a `G` does, for the steps so far."
readme_a_historical_value_does_not_bind_the_next_step
	right T
	> sat F([t = 1] && ex x:sbf (H(o1[t]:sbf = x) && x = 0)) && o1[2] = 1

# README: "A formula typed alone, `subst`, `inst`, `select`, `subformulas` and `whatis` keep it as
# you wrote it, so that a stream is replaced in what you wrote:"
readme_a_substitution_preserves_the_historical_binder
	right ends
	right text ex [^\n]*o2
	right no o1\[t\]
	> subst F(ex x:sbf H(o1[t]:sbf = x)) [o1[t]:sbf / o2[t]:sbf]

# README: "The system wins every play where an assumption fails, so it may wait for the inputs
# before it settles which side it keeps:"
readme_a_initial_request_selects_which_guarantee
	right T
	> realizable ((i1[0]:bv[1] = 1) -> G(o1[t]:bv[1] = 1)) && ((i1[0] = 0) -> G(o1[t] = 0))

# README: "Over finite traces (`ltl-semantics finite`) the parts share the end of the trace, which
# the system chooses once, so the conjunction is decided whole, with the setting or without it."
readme_a_different_last_steps_cannot_be_chosen_per_output
	right F
	> set ltl-semantics finite. set ltl-compositional on
	> realizable G([t = 0] && o1[t]:bv[1] = 0) && F([t = 1] && o2[t]:bv[1] = 1)

# README: "The other parts keep their strategies and their states."
readme_a_other_part_keeps_its_alternation_after_update
	right o1 0 1 1 1
	right o2 1 0 1 0
	> set ltl-compositional on
	> run 4 steps G(o1[t]:bv[1] = 0) && o2[0]:bv[1] = 1 && G([t > 0] -> o2[t] != o2[t-1]) && G(u[t] = { G(o1[t]:bv[1] = 1) }:tau)

# README: "- At each time step, the environment provides inputs first; the system then produces
# outputs."
readme_a_adversary_cannot_react_to_the_current_output
	right T
	> realizable G([t > 0] -> (o1[t]:bv[1] = i1[t]:bv[1] ^ o1[t-1]))

# README: "A name that a text declares or defines is that name in the whole text: a file, or a
# line at the prompt, may read `Hot` above the line or the command that declares it, and it is
# never `H ot`."
readme_a_later_declaration_inside_a_constant_shadows_operator
	right T
	> sat { GHot[t] = 1. ot[0]:bv[1] = 0. Hot:bv[1] := out console. }:tau != 0

# README: "The system chooses the step at which the trace ends, so a specification is realizable
# when the system can always reach a step where the trace read so far meets it."
readme_a_last_step_depends_on_the_first_input
	right T
	> set ltl-semantics finite
	> realizable ((i1[0]:bv[1] = 0) <-> G([t = 0])) && G([t <= 1])

# README: "Where a plain read lies past the end of the trace (`i1[t+1]` at the last step, `o2[1]`
# on a trace of one step), an atomic relation is false there, as with the strong next of LTL on
# finite traces, and a comparison that abbreviates the negation of one is true."
readme_a_fixed_missing_value_inside_a_negated_history
	right T
	> set ltl-semantics finite
	> valid G([t = 0]) -> !(H(o1[1]:bv[2] = o1[1]))

# README: "`x != y` is `!(x = y)` in every type."
readme_a_string_disequality_at_the_last_step
	right T
	> set ltl-semantics finite
	> valid F(o1[t+1]:str != o1[t+1])

# README: "`x >= y` is `!(x < y)` and `x <= y` is `!(y < x)`, so both are true where a value is
# missing, and `<` and `>=`, `>` and `<=`, `=` and `!=` stay exact complements."
readme_a_both_total_order_bounds_hold_beyond_end
	right T
	> set ltl-semantics finite
	> sat G([t = 0]) && G(o1[t+1]:int[3] <= 0 && o1[t+1] >= {1}:int[3])

# README: "`x <= y` is `x & y' = 0`, false where a value is missing like `=`, `<`, `>` and `>=`,
# and only the forms written with `!` are negations."
readme_a_missing_interval_union_is_not_below_itself
	right F
	> set ltl-semantics finite
	> sat G(o1[t+1]:qint <= o1[t+1])

# README: "`x <= y` is `x & y' = 0`, false where a value is missing like `=`, `<`, `>` and `>=`,
# and only the forms written with `!` are negations."
readme_a_missing_program_set_is_not_above_bottom
	right F
	> set ltl-semantics finite
	> sat G(o1[t+1]:tau >= 0)

# README: "So `<=` is strong in `sbf` (a lattice order) and weak in `qlt` (a total order)."
readme_a_two_untyped_predicates_two_order_types
	right T
	> set ltl-semantics finite
	> low(x) := x <= x
	> below(x) := x <= x
	> sat G([t = 0] && low(o1[t+1]:qlt) && !below(o2[t+1]:sbf))

# README: "A test of floating-point values, such as `flt(x, y)` or `isnan(x)`, is an atomic
# relation too."
readme_a_starred_nan_test_and_its_negation
	right F
	> set ltl-semantics finite
	> sat G(!isnan(o1[t+1*]:f16))

# README: "`h(i1[t+1]) = 0` is false at the last step for every `h`."
readme_a_masked_read_inside_two_function_calls
	right F
	> set ltl-semantics finite
	> mask(x:bv[2]):bv[2] := x & 0
	> wrap(x:bv[2]):bv[2] := mask(x)
	> sat G(wrap(i1[t+1]:bv[2]) = 0)

# README: "Both rules apply inside `S`, `T`, `once` and `historically`."
readme_a_since_must_find_a_new_witness_at_end
	right F
	> set ltl-semantics finite
	> sat F([t = 1]) && G((o1[t+1]:bv[1] = 1) S [t = 0])

# README: "The direct fixpoint route alone decides such a formula; without it (`ltl-fixpoint-route
# off`, or a command that asks ltlsynt for an output) it is refused."
readme_a_pipeline_refuses_forward_read_in_trigger
	right refused
	right text ltl-fixpoint-route|trigger|read ahead
	> set ltl-semantics finite
	needs ltlsynt
	> set ltl-fixpoint-route off
	> realizable G((o1[t+1]:bv[1] = 1) T (i1[t]:bv[1] = 0))

# README: "A plain read `x[t-k]` says that there is a step `t-k` and compares its value, and a
# starred one, `x[t-k*]`, compares its value if there is such a step:"
readme_a_starred_predecessor_constrains_the_next_step
	right F
	> set ltl-semantics finite
	> sat F([t = 2]) && G(o1[t-2*]:bv[1] = 1) && o1[0] = 0

# README: "The same holds for every operator, inside `S`, `T`, `once` and `historically` too, and
# for a formula and its negation: on every trace exactly one of them holds."
readme_a_once_of_missing_inequality_persists
	right T
	> set ltl-semantics finite
	> valid G(O(o1[t-1]:bv[1] != 1))

# README: "A warning names each plain read that is asked at a step where it has no value and
# decides the answer there."
readme_a_two_decisive_reads_under_an_alternative
	right F
	right text o1\[t-1\]
	right text o2\[t-2\]
	> set ltl-semantics finite
	> sat G(o1[t-1]:bv[1] = 1 || o2[t-2]:bv[1] = 1)

# README: "`a <= b <= c` is the conjunction of its two comparisons."
readme_a_missing_left_bound_cannot_save_false_right_bound
	right F
	> set ltl-semantics finite
	> sat G([t = 0] && o1[t+1]:bv[2] <= o2[t]:bv[2] <= 0 && o2[t] = 1)

# README: "A constant of type tau is one value, whose specification is read over finite traces
# too, wherever the constant stands."
readme_a_finite_quote_passed_as_a_function_argument
	right T
	> set ltl-semantics finite
	> empty(x:tau) := x = 0
	> sat G(empty({ G(o1[t+1]:bv[1] = 0) }:tau))

# README: "In a constant, a relative read before 0 follows the finite-trace rule above."
readme_a_missing_relative_input_inside_a_value
	right T
	> set ltl-semantics finite
	> sat { H(i1[t-1]:bv[1] = 1) }:tau = 0

# README: "A fixed negative index such as `i1[-1]` still names a value of the past chosen by the
# program."
readme_a_fixed_input_before_the_trace_is_shared
	right T
	> set ltl-semantics finite
	> sat { H(i1[-1]:bv[1] = 1) }:tau & { i1[-1]:bv[1] = 0 }:tau = 0

# README: "Each statement starts at step 0, so `{ A }:tau & { B }:tau` is `{ A && B }:tau`."
readme_a_intersection_must_choose_one_end
	right T
	> set ltl-semantics finite
	> sat { G([t = 0] && o1[t]:bv[1] = 1) }:tau & { F([t = 1] && o2[t]:bv[1] = 1) }:tau = 0

# README: "The complement `{ F o1[t] = 0 || F o2[t-1] = 0 }:tau'` holds the programs that, on some
# input sequence, keep `o1[t] != 0` from step 0 on and `o2[t] != 0` up to the last step but one,
# and it is disjoint from `{ F o1[t] = 0 }:tau`."
readme_a_last_sample_can_be_zero_outside_the_union
	right T
	> set ltl-semantics finite
	> sat { F(o1[t]:bv[1] = 0) || F(o2[t-1]:bv[1] = 0) }:tau' & { G([t = 0] && o1[t]:bv[1] = 1 && o2[t]:bv[1] = 0) }:tau != 0

# README: "A run, a self-check of a verdict and `tau gen` follow a strategy over infinite traces,
# so `run` and `gen` refuse a specification while `ltl-semantics` is `finite`, and a realizable
# verdict is not self-checked."
readme_a_finite_run_refuses_even_a_stored_safety_rule
	right refused
	right text finite
	right no o1\[0\] :=
	> set ltl-semantics finite
	> G(o1[t]:bv[1] = 1)
	> run 1 steps %1

# README: "A formula stored in the history, and the body of a definition, are read again under the
# semantics of the command that uses them."
readme_a_stored_fixed_read_reused_on_infinite_trace
	right F
	> set ltl-semantics finite
	> o1[2]:bv[1] != 0 && G(o1[t]:bv[1] = 0)
	> set ltl-semantics infinite. sat %1

# README: "In a definition a `{ }:tau` constant keeps the semantics it was read under: after a
# change of setting, the REPL refuses the definition and asks for the line again."
readme_a_constant_in_definition_after_changing_semantics
	right refused
	right text again|re-enter|retype
	> set ltl-semantics finite
	> p() := { G(o1[t+1]:bv[1] = 0) }:tau = 0
	> set ltl-semantics infinite. sat p()

# README: "`solve` and `lgrs` look for values and not for steps: each read of a stream is a
# variable there, and `solve o1[t-1] = 1` answers `o1[t-1] := 1` under both semantics."
readme_a_solve_two_indices_as_distinct_variables
	right ends
	right text o1\[t-1\][^\n]*:= [^\n]*1
	right text o1\[t\][^\n]*:= [^\n]*0
	> set ltl-semantics finite
	> solve o1[t-1]:sbf = 1 && o1[t] = 0

# README: "A comparison reads an argument it uses, even through a function or an operator."
readme_a_selected_round_reads_through_a_mask
	right F
	> set ltl-semantics finite
	> r[0](x:sbf) := x & 0 = 0
	> r[n](x:sbf) := r[n-1](x)
	> sat G(r(o1[t+2]:sbf))

# README: "An unused argument contributes no read."
readme_a_unused_argument_of_selected_round_at_both_ends
	right T
	> set ltl-semantics finite
	> r[0](x:sbf,y:sbf) := y = 0
	> r[n](x:sbf,y:sbf) := r[n-1](x,y)
	> sat G(r(o1[t-1]:sbf,0:sbf) && r(o2[t+1]:sbf,0:sbf))

# README: "Tau refuses a possibly missing sample there, even a starred one."
readme_a_starred_second_argument_in_repeated_head
	right refused
	> set ltl-semantics finite
	> h[0](v,v,w) := w = 0
	> sat G(h[0](o1[t]:sbf,o2[t+1*]:sbf,0:sbf))

# README: "The third argument can read another step."
readme_a_starred_third_argument_outside_head_test
	right T
	> set ltl-semantics finite
	> h[0](v,v,w) := w = 0
	> sat G(h[0](0:sbf,0:sbf,o1[t+1*]:sbf))

# README: "What has happened can be told with `since` (`S`), `trigger` (`T`), `once` (`O`) and
# `historically` (`H`), over streams of every type."
readme_a_since_over_an_interval_union
	right F
	> sat G(o1[t]:qint = 0) && F((o2[t]:qint = 1) S (o1[t] != 0))

# README: "Steps between two that the formula names, all read alike, are one step that repeats,
# however many there are."
readme_a_empty_interval_between_two_adjacent_named_steps
	right F
	> sat G([t > 0] -> o1[t]:bv[1] != o1[t-1]) && o1[8] = 1 && o1[9] = 1

# README: "A win at any of these lengths suffices."
readme_a_only_the_third_step_can_finish
	right T
	> set ltl-semantics finite
	> realizable F([t = 2] && o1[t]:bv[1] = i1[t]:bv[1]) && G([t <= 2])

# README: "`ltl-export-strategy` prints a program of a realizable formula, with what each
# proposition stands for in its `tau-atom:` headers."
readme_a_strategy_headers_name_both_sides_of_echo
	right T
	right text HOA: v1
	right text tau-atom: [^\n]*i1
	right text tau-atom: [^\n]*o1
	> set ltl-export-strategy hoa
	> realizable G(o1[t]:bv[1] != i1[t]:bv[1])

# README: "The environment picks the inputs of a step before it sees the outputs of that step, so
# its strategy reads `o1[t-1]` and earlier:"
readme_a_witness_can_see_a_previous_prediction
	right F
	right text HOA: v1
	right text o1\[t-1\]
	> set ltl-witness on
	> realizable G(o1[t]:bv[1] = i1[t+1]:bv[1])

# README: "For example, the system can grant each request in turn, even if both inputs stay at 1
# forever."
readme_a_simultaneous_requests_can_be_answered_in_turn
	right T
	> realizable G(i1[t]:bv[1] = 1 -> F(o1[t]:bv[1] = 1)) && G(i2[t]:bv[1] = 1 -> F(o2[t]:bv[1] = 1)) && G(o1[t] != o2[t])

# README: "Each settles the answer, and a program for the stronger one is a program for the
# formula."
readme_a_losing_a_stronger_release_is_inconclusive
	right T
	> realizable ((o1[t]:bv[1] = 0) R (o2[t]:bv[1] = 1)) && F(o2[t] = 0)

# README: "The comparison is possible with `o1[t] = 1`, since an inner program can choose 0), or
# has an atomless type (`sbf`, `qint`, `hsb`, `tau`) read through comparisons of terms (`o1[t] =
# o1[t-1] | i1[t]`, `o1[t] & i1[t] != 0`), where at most 8 values are read together (a code then
# says which cells of the Venn diagram of those values are empty), a region is a BDD over codes of
# those values; otherwise, or when the codes take more than 1024 BDD variables, or when the nodes
# the regions still need outgrow its node limit (nodes no region needs any more are freed as the
# table fills), a region is a formula whose quantifiers the normalizer eliminates."
readme_a_quoted_block_can_choose_zero_for_its_parameter
	right T
	> realizable G(o1[t]:tau & { G(i1[t]:sbf & <:c>:sbf = 0) }:tau != 0 && o1[t] = 1)

# README: "`qlt` is a dense order with no operations, where it is a union of order types among the
# constants; and atoms mix types only through casts between bitvector widths, which are all
# finite."
readme_a_strict_rational_between_two_neighbours
	right T
	> realizable G(i1[t]:qlt < {1/2}:qlt -> (i1[t] < o1[t]:qlt && o1[t] < {1/2}:qlt))

# README: "On the bits of a bitvector wider than 4 bits, it holds the bits a later step reads, a
# step reads an input bit by bit (`(i1[t] & {4}) != 0`), only as far as its move depends on the
# bits, and an output is a value of its type."
readme_a_fifth_input_bit_remembered_for_the_next_move
	right o1 0 16 0 16
	input data 17 15 31 0
	> i1:bv[5] := in file("data")
	> run 4 steps o1[0]:bv[5] = 0 && G([t > 0] -> o1[t] = (i1[t-1] & {16}:bv[5]))

# README: "A goal can use those steps."
readme_a_second_previous_output_meets_the_update_goal
	right o1 1 0 0 0
	> run 4 steps o1[0]:bv[1] = 1 && o1[1] = 0 && u[0] = 0 && u[1] = { G(o1[t]:bv[1] = 0) && F(o1[t] != o1[t-2]) }:tau

# README: "Setting `A`, `B` or `D` prints a one-time warning and leaves the procedure unchanged."
readme_a_deprecated_algorithm_warns_once_across_changes
	right T
	right text [Dd]eprecated
	right no [Dd]eprecated.*[Dd]eprecated
	> set ltl-alg A
	> set ltl-alg D
	> realizable G(F(o1[t]:qlt < i1[t]:qlt))

# README: "`hsb` declares the retired `hsb-max-dimension` and `hsb-max-dnf-clauses`, which stay
# settable and have no effect."
readme_a_retired_dimension_limit_cannot_exclude_a_second_axis
	right T
	> set hsb-max-dimension 1
	> sat {x[0] < x[1]}:hsb != 0

# README: "**Other environment variables.** `TAU_BA_COMPONENT_FACTORING` sets the option
# `ba-component-factoring` at start, and `--ba-component-factoring` / `set ba-component-factoring`
# write it later (the decision by components is taken on a formula of `always` clauses that read
# their streams at the current step and at steps back, and declined where a unit refers to
# absolute time, through a `sometimes` clause, a stream read at a fixed time point or a constraint
# on the time point, and where an `always` clause holds a temporal operator of its own, so that
# the whole formula decides)."
readme_a_factoring_cannot_discard_a_fixed_contradiction
	right F
	> set ba-component-factoring on
	> sat G(o1[t]:bv[1] = 1) && G([t > 0] -> o2[t]:bv[1] = o2[t-1]) && o1[0] = 0

# README: "The self-check of a realizable verdict says that it did not run for a set of programs
# that reads `this`."
readme_a_self_check_names_this_in_a_program_set
	open
	right T
	right text this
	right text [Ss]kip|did not|not run
	> set ltl-self-check-steps 2
	> realizable (G(o1[t]:tau = this[t])) &&& (G(o2[t]:bv[1] = 1))

# README: "So `G a && b` is `(G a) && b`, `G a -> b` is `(G a) -> b`, `!a U b` is `(!a) U b`, `G a
# U b` is `(G a) U b`, and `a U b && c` is `(a U b) && c`."
readme_a_negation_does_not_take_the_whole_until
	right T
	> sat ![t = 1] U [t = 0]

# README: "So `G a && b` is `(G a) && b`, `G a -> b` is `(G a) -> b`, `!a U b` is `(!a) U b`, `G a
# U b` is `(G a) U b`, and `a U b && c` is `(a U b) && c`."
readme_a_globally_does_not_take_the_whole_until
	right T
	> sat G [t = 0] U [t = 0]

# README: "`U`, `R`, `W`, `S` and `T` share one level and group to the right:"
readme_a_release_of_until_groups_to_the_right
	right T
	> sat [t = 1] R [t = 0] U [t = 1]

# README: "The printer always parenthesises a binary temporal operand of a binary temporal
# operator."
readme_a_printed_trigger_around_nested_binary_operands
	right ends
	right text \([^\n]*(since| S )[^\n]*\) *(trigger|T) *\([^\n]*(release| R )[^\n]*\)
	> ((o1[t] = 0) S (o2[t] = 0)) T ((o3[t] = 0) R (o4[t] = 0))

# README: "Every statement of a specification starts at step 0: the formula that `sat`, `unsat`,
# `valid`, `realizable`, `unrealizable`, `unrealizable_core`, `explain`, `run` or `ltl` (which
# prints the verdict of `realizable`) takes, and the main formula of a spec file, is asked from
# step 0 on, each `always`, `sometimes` and `until` statement and each fixed position alike."
readme_a_until_cannot_start_after_an_unrelated_lookback
	right F
	> unrealizable ([t > 0] U [t = 0]) && G([t > 2] -> o1[t]:bv[1] = o1[t-3])

# README: "So is the formula such a command takes through a history reference (`sat %1`) or a call
# written alone (`sat p()`)."
readme_a_call_through_history_keeps_the_first_fixed_step
	right T
	> p() := F([t = 0] && o1[t]:bv[1] = 1) && G([t >= 2] -> o1[t] = o1[t-2])
	> p()
	> unsat %1 && o1[0]:bv[1] = 0

# README: "A result stored by a command stands for the result, with the start of each delayed
# statement written as a time constraint."
readme_a_normal_form_retains_both_delayed_starts
	right T
	> normalize G(o1[t+1]:bv[1] = 1) && G(o2[t+2]:bv[1] = 0)
	> sat %1 && o1[0]:bv[1] = 0 && o2[1]:bv[1] = 1

# README: "Each comparison that needs it has a truth value of its own at that step."
readme_a_one_occurrence_two_missing_steps
	right refused
	right text o1\[t-2\]
	> sat G([t < 2] -> (o1[t-2]:bv[1] = 0 <-> [t = 0]))

# README: "Every visit to that occurrence at that step uses the same truth."
readme_a_revisiting_the_initial_sample_under_once
	right F
	> sat G(O([t = 0] && o1[t-1]:bv[1] = 0) <-> [t = 0])

# README: "Two occurrences with the same text can differ."
readme_a_identical_text_on_opposite_sides_of_xor
	right refused
	right text before step 0
	> sat G([t = 0] -> ((o1[t-1]:bv[1] = 1) ^^ (o1[t-1] = 1)))

# README: "Tau refuses a specification if these choices can change its truth on any trace."
readme_a_even_a_losing_input_trace_can_expose_a_read
	right refused
	right text before step 0
	> realizable G(i1[t]:bv[1] = 0 && ([t = 0] -> o1[t-1]:bv[1] = 1))

# README: "2. **`always` and `sometimes` over a formula without temporal operators.** At each step
# before the deepest lookback of the formula, the statement is read at that fixed step."
readme_a_bounded_goal_before_the_deepest_read
	right T
	> sat F([t = 1] && o1[t-1]:bv[1] = 1) && G([t >= 3] -> o1[t] = o1[t-3]) && o1[0] = 1

# README: "A refusal names the read and the step."
readme_a_only_the_second_missing_step_matters
	right refused
	right text o2\[t-3\][^\n]*step 1
	> sat F([t = 1] && o2[t-3]:bv[1] = 1)

# README: "3. **`always sometimes` and `sometimes always`** over a formula without temporal
# operators accept lookbacks on infinite traces."
readme_a_eventual_stability_conflicts_with_recurrence
	right F
	> sat F(G(o1[t-2]:bv[1] = 1)) && G(F(o1[t-1] = 0))

# README: "5. **A formula with `t` outside every temporal operator** is not read at all: such a
# command refuses it as too open ("Time t occurs outside a temporal operator"), before the start
# at step 0 reads it, with or without a read back."
readme_a_open_negated_clock_before_missing_sample_check
	right refused
	right text Time t occurs outside a temporal operator
	right no read before step 0
	> unsat !([t > 1] && o2[t-2]:bv[1] = 0) && F(o2[t] = 0)

# README: "6. **Negation, implication and equivalence around statements.** Tau reads `!always B`
# as `sometimes !B`, `!sometimes B` as `always !B` and `a -> b` as `!a || b`."
readme_a_negative_goal_with_two_steps_of_history
	right T
	> valid !(F([t >= 2] && o1[t-2]:bv[1] = 1)) <-> G(o1[t] != 1)

# README: "All copies of one written occurrence share its truth value at a given step, including
# at a missing sample (see 7)."
readme_a_conditional_copies_share_the_missing_condition
	right T
	> valid G(o1[t-1]:bv[1] = 1 ? o2[t]:bv[1] = 0 : o2[t] != 1) <-> G(o2[t] = 0)

# README: "A `sometimes` statement under an `||` takes the fixed steps up to the deepest lookback
# of the whole formula."
readme_a_goal_in_disjunction_keeps_an_early_witness
	right T
	> sat ((F([t = 0] && o1[t]:bv[1] = 0)) || G([t >= 3] -> o1[t-3] = 1)) && o1[0] = 0

# README: "If it does, the command refuses the specification and names the reads that matter."
readme_a_only_a_read_that_can_matter_needs_a_choice
	right refused
	right text o2\[t-1\]
	> sat G(([t > 1] -> o1[t-2]:bv[1] = 0) && ([t = 0] -> o2[t-1]:bv[1] = 1))

# README: "Otherwise all choices agree and the verdict stands."
readme_a_consequent_forced_by_a_separate_fixed_fact
	right T
	> sat G([t = 0] -> (i1[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && o1[0] = 1

# README: "`ltl` and `run` check the same condition before showing a game or playing the first
# step."
readme_a_run_stops_before_emitting_the_independent_output
	right refused
	right text before step 0
	right no o2\[0\] :=
	> run 1 steps G(o2[t]:bv[1] = 0) && F([t = 0] && o1[t-1]:bv[1] = 1)

# README: "`ltl` and `run` check the same condition before showing a game or playing the first
# step."
readme_a_ltl_stops_before_describing_the_game
	right refused
	right text before step 0
	right no REALIZABLE|LTL skeleton
	> ltl G([t < 2] -> o1[t-2]:bv[1] = 0)

# README: "A verdict on a history reference uses the same check."
readme_a_stored_negation_cannot_hide_a_missing_sample
	right refused
	right text before step 0
	> !(F([t = 1] && o1[t-2]:bv[1] = 0))
	> valid %1

# README: "A core or an `after` query requires the remaining reads to be settled."
readme_a_one_played_step_does_not_cover_two
	right refused
	right text before (step 0|its first)|earlier value|not given
	> realizable G(o1[t]:bv[1] = o1[t-2]) after o1[0]:bv[1] = 1

# README: "The steps before the deepest lookback of the formula are written out as in 2, and each
# operator goes on from there."
readme_a_weak_until_survives_the_written_prefix
	right F
	> sat ([t < 3] W (o1[t]:bv[1] = 1)) && G(o1[t] = 0) && G([t >= 2] -> o2[t]:bv[1] = o1[t-2])

# README: "9. **Calls start as their bodies do.** Tau writes out a call before checking an
# argument that reads back."
readme_a_unused_missing_argument_through_a_wrapper
	right T
	> drop(x:sbf,y:sbf) := y = 0
	> keep(y:sbf) := drop(i1[t-2]:sbf,y)
	> sat G(keep(o1[t]:sbf)) && o1[0] = 0

# README: "The same rule applies at a given recurrence index."
readme_a_later_rule_drops_the_earlier_missing_read
	right T
	> p[0](x:sbf) := o1[t-1]:sbf = x
	> p[1](x:sbf) := o1[t]:sbf = x
	> sat G(p[1](0:sbf))

# README: "Without an index, Tau calculates the fixed point first and checks the resulting
# formula."
readme_a_fixed_point_retains_a_relevant_missing_read
	right refused
	right text before step 0
	> p[0](x:sbf) := o1[t-1]:sbf = x
	> p[n](x:sbf) := p[n-1](x)
	> sat G(p(0:sbf))

# README: "The surrounding formula can supply the type of a stream in the body."
readme_a_callers_bit_type_rules_out_an_intermediate_value
	right F
	> middle() := o1[t-1] != 0 && o1[t-1] != 1
	> sat F([t > 0] && middle()) && o1[0]:bv[1] = 0

# README: "In a constant on infinite traces, the read `o1[t-1]` at step 0 has the value of
# `o1[-1]`."
readme_a_second_predecessor_at_one_is_minus_one
	right T
	> valid { F([t = 1] && o1[t-2]:bv[1] = 1) }:tau = { o1[-1]:bv[1] = 1 }:tau

# README: "A constant that reads back beside a quantifier around a temporal operator is refused,
# unless its normal form is without that quantifier, as it is for a type of finitely many values,
# or one value of its variable serves every step."
readme_a_two_value_expansion_beside_a_past_sample
	right T
	> sat { (all x:bv[1] F(o1[t]:bv[1] = x)) && G(o1[t] != o1[t-1]) }:tau != 0

# README: "`run` follows infinite traces only: under `ltl-semantics finite` it refuses the
# specification (see [Finite traces (LTLf)](#finite-traces-ltlf)); a `run` with `ltl-semantics
# infinite` in force reads its formula as a decision over infinite traces does, also a history
# entry stored under finite semantics."
readme_a_finite_history_runs_with_an_infinite_successor
	right o1 0 1 1
	> set ltl-semantics finite
	> G(o1[t+1]:bv[1] = 1) && o1[0] = 0
	> set ltl-semantics infinite. run 3 steps %1

# README: "A formula that reads back beside a capture is refused."
readme_a_capture_beside_a_guarded_lookback
	open
	right refused
	right text capture|[$]a
	> normalize G([t > 0] -> o1[t-1]:sbf = $a)

# README: "A warning names a time constraint that holds at no step, such as `[t < 0]`, since it
# then has no effect."
readme_a_never_true_guard_in_a_predicate
	open
	right T
	right text never holds
	right text \[t < 0\]
	> p() := [t < 0]
	> sat G(p() -> o1[t]:bv[1] = 1) && o1[0] = 0

# README: "A quantifier with a temporal operator in its scope is moved under that operator,
# replaced by the value the formula names (under any connective, and in each of its cases),
# decided for both truth values of a part that does not read its variable (as in `G(ex x:sbf
# (o1[t]:sbf = x <-> F(o3[t]:sbf = 0)))`), or expanded over the values of a `bv[n]` variable (see
# [Semantics](#semantics)), and is then decided."
readme_a_choice_for_each_truth_of_an_independent_goal
	right T
	> realizable G(ex x:sbf (o1[t]:sbf != x ^^ F(i1[t]:sbf = 0)))

# README: "With `ltl-fixpoint-route off` a quantifier that has no temporal operator in its scope
# has no proposition either where it reads an uninterpreted constant or, over finite traces, an
# earlier step."
readme_a_quantified_product_with_parameter_in_one_eventuality
	open
	right T
	needs ltlsynt
	flags --ltl-fixpoint-route off
	> realizable F(all x:bv[3] (o1[t]:bv[3] * x = i1[t]:bv[3] * x + <:c>:bv[3]))

# README: "The message names the option: with the direct route on such a formula is answered."
readme_a_direct_game_can_choose_zero_for_the_product_offset
	right T
	> realizable F(all x:bv[3] (o1[t]:bv[3] * x = i1[t]:bv[3] * x + <:c>:bv[3]))

# README: "- A single choice works wherever any choice works, for all steps and stream values."
readme_a_bottom_serves_every_input_in_a_meet
	right T
	> realizable ex x:sbf G((i1[t]:sbf & x) = 0 && o1[t]:sbf = x)

# README: "A goal can read several relative steps, with no fixed read or deadline."
readme_a_arbitrarily_late_pairs_of_complements
	right T
	> realizable all x:sbf F(o1[t]:sbf = x && o1[t+1] = x')

# README: "The same rule applies to `qlt`, `qint` and `str`."
readme_a_every_interval_union_can_recur_in_pairs
	open
	right T
	> realizable G(all x:qint F(o1[t]:qint = x && o1[t+1] = x))

# README: "It can apply to one [independent part](#compositional-synthesis) even when another
# reads an input."
readme_a_string_enumeration_beside_a_bit_copier
	right T
	> realizable (all x:str F(o1[t]:str = x)) && G(o2[t]:bv[1] = i1[t]:bv[1])

# README: "`run` refuses such a specification when it has the update stream `u` or reads `this`,
# also where `realizable` is `T`: an update revises what was written, and the program that is
# played says less."
readme_a_outer_quantifier_with_a_this_read
	right refused
	right no o2\[0\] :=
	> run 1 steps ex x:sbf (G(o1[t]:sbf = x | i1[t]:sbf) && G(o2[t]:tau = this[t]))

# README: "For a past operator over a future operand that remains, `run` plays the game
# `realizable` decides with (see [Full LTL operators](#full-ltl-operators))."
readme_a_past_of_future_goal_forces_output_now
	right o1 1 1 1
	> run 3 steps G(o1[t]:bv[1] = 1 <-> O(F([t = 2] && o2[t]:bv[1] = 1))) && o2[2] = 1

# README: "This is the game that decides where the formula reads the operator both ways, under
# `<->`, `^^` or a condition, or where a future operator outside it settles what that side leaves
# open, as in `G(!O([t > 0] && i2[t-1] = 1 && G(i3[t] = 0)) || G(i3[t] = 0))`, which holds on
# every run."
readme_a_hidden_tester_cannot_choose_both_polarities
	right T
	> valid G(O(F(i1[t]:bv[1] = 1)) <-> (O(i1[t] = 1) || F(i1[t] = 1)))

# README: "- **Fixed steps beside relative time**: a fixed step (`i1[0]`, `o1[0]`) reads one value
# of the run, and it mixes with relative time (`o1[t]`) under any temporal operator:"
readme_a_fixed_first_output_inside_since
	right F
	> sat F([t = 2] && ((o1[t]:bv[1] = o1[0]) S [t = 0])) && o1[1] != o1[0]

# README: "Over infinite traces it does so in a formula with `S` or `T` too, where the value ahead
# delays its clause (see the forward references under [Full LTL operators](#full-ltl-operators))."
readme_a_until_the_trigger_the_fixed_input_is_unknown
	right F
	> realizable G(([t = 1]) T (o1[t]:bv[1] = i1[1]:bv[1]))

# README: "Over finite traces no clause is delayed: the comparison alone reads the value ahead,
# false where the trace ends before the fixed step, inside `S` or `T` too, whose tester then reads
# the future, as one over a future operand does."
readme_a_held_wide_word_missing_inside_once
	right F
	> set ltl-semantics finite
	> sat G([t < 2]) && F(O(o1[t]:bv[3] = i1[2]:bv[3]))

# README: "There a later fixed step of a bitvector of at most `ltl-fixed-step-split-max-bits` bits
# (2 by default) is split into its values instead, one case per value; a wider one, or one of any
# other type, reads its held copy."
readme_a_same_boundary_with_and_without_splitting
	right F
	right text %1: F
	> set ltl-semantics finite
	> sat G([t = 0]) && H(o1[t]:bv[2] = i1[1]:bv[2])
	> set ltl-fixed-step-split-max-bits 1
	> sat G([t = 0]) && H(o1[t]:bv[2] = i1[1]:bv[2])

# README: "In `G(X o1[t] = 1)` it is read as a variable `X` conjoined with `o1[t]`, and a warning
# says so (the same for `Y`); a specification command then refuses the free variable `X`."
readme_a_y_in_a_guard_is_a_variable
	right T
	> valid all Y:bv[1] (G([t > 0] -> Y o1[t]:bv[1] = 0) <-> G([t > 0] -> Y & o1[t] = 0))

# README: "`sat`, `realizable` and the test whether a `:tau` constant is 0 (`{ ... }:tau = 0`)
# read `u` as an output stream and `this` as an input stream of type `tau`."
readme_a_update_can_echo_the_current_specification_input
	right T
	> sat { G(u[t] = this[t]) }:tau != 0

# README: "They ask whether outputs, `u` among them, can be chosen for every input, `this` among
# them."
readme_a_update_cannot_echo_a_future_specification_input
	right F
	> realizable G(u[t] = this[t+1])

# README: "These decisions do not follow the revisions `run` makes with what `u` carries, and they
# do not put into `this` the specification that runs (see [Pointwise
# revision](#pointwise-revision))."
readme_a_verdict_does_not_install_a_conflicting_offer
	right T
	> sat G(o1[t]:bv[1] = 0 && u[t] = { G(o1[t]:bv[1] = 1) }:tau)

# README: "A program *realizes* a specification `S` when every run of it satisfies `S`, whatever
# the inputs are: the environment chooses the inputs, and the program chooses each output from the
# inputs up to its step."
readme_a_program_of_a_quote_cannot_predict_the_next_request
	right T
	> valid { G(o1[t]:bv[1] = i1[t+1]:bv[1]) }:tau = 0

# README: "The value gives one set for each past, including past inputs."
readme_a_past_input_selects_the_same_present_output
	right T
	> valid { O(o1[t]:bv[1] = i1[t-1]:bv[1]) }:tau = { o1[0]:bv[1] = i1[-1]:bv[1] }:tau

# README: "Both operands of a comparison use the same past."
readme_a_two_depths_of_one_past_are_independent
	right T
	> sat { i1[-1]:bv[1] = 0 }:tau & { i1[-2]:bv[1] = 1 }:tau != 0

# README: "`x = y` and `x <= y` must hold for every past."
readme_a_one_exceptional_past_breaks_an_inclusion
	right F
	> valid { o1[0]:bv[1] = 0 }:tau <= { o1[0]:bv[1] = i1[-2]:bv[1] }:tau

# README: "`x != y` means that the sets differ for **some** past."
readme_a_sets_can_differ_only_on_an_unequal_past
	right T
	> sat { o1[0]:bv[1] = i1[-1]:bv[1] }:tau != { o1[0]:bv[1] = i1[-2]:bv[1] }:tau

# README: "`{ S1 }:tau | { S2 }:tau` is `{ S1 ||| S2 }:tau`, `{ S1 }:tau & { S2 }:tau` is `{ S1
# &&& S2 }:tau`, and `{ S }:tau'` is `{ -S }:tau`."
readme_a_union_with_complement_inside_a_constant
	right T
	> valid { (o1[0]:bv[1] = 0) ||| -(G(o1[t]:bv[1] = i1[t]:bv[1])) }:tau = ({ o1[0]:bv[1] = 0 }:tau | { G(o1[t]:bv[1] = i1[t]:bv[1]) }:tau')

# README: "It must keep the same side."
readme_a_choice_cannot_follow_a_late_request
	right F
	> sat { F(i1[t]:bv[1] = 1) }:tau | { G(i1[t]:bv[1] = 0) && o1[0]:bv[1] = 1 }:tau != 0

# README: "* In `{ S1 || S2 }:tau` the side can depend on the input sequence."
readme_a_trace_disjunction_can_follow_a_late_request
	right T
	> sat { F(i1[t]:bv[1] = 1) || (G(i1[t]:bv[1] = 0) && o1[0]:bv[1] = 1) }:tau != 0

# README: "The complement `{ S }:tau'` contains the programs that break `S` on **some** input
# sequence."
readme_a_constant_output_outside_delayed_copiers
	right T
	> valid { G(o1[t]:bv[1] = 0) }:tau <= { G(o1[t+1]:bv[1] = i1[t]:bv[1]) }:tau'

# README: "The negation `{ !S }:tau` contains those that break it on **every** input sequence."
readme_a_constant_output_cannot_force_a_delayed_mismatch
	right T
	> valid { G(o1[t]:bv[1] = 0) }:tau & { !G(o1[t+1]:bv[1] = i1[t]:bv[1]) }:tau = 0

# README: "`{ S1 }:tau & { S2 }:tau` is `{ S1 && S2 }:tau`."
readme_a_intersection_shares_the_input_at_a_fixed_step
	right T
	> valid { G(o1[t]:bv[1] = i1[t]:bv[1]) }:tau & { o1[1]:bv[1] = 1 }:tau = { G(o1[t]:bv[1] = i1[t]:bv[1]) && o1[1] = 1 }:tau

# README: "Normalization, `solve` and quantifier elimination use the laws of Boolean algebra on
# `'`, `&` and `|` between values."
readme_a_elimination_cancels_both_halves_of_a_value
	right T
	> qelim all x:tau ((x & { G(o1[t]:bv[1] = 0) }:tau) | (x & { G(o1[t]:bv[1] = 0) }:tau') = x)

# README: "A command that asks for a formula refuses a value on its own, including a union,
# intersection or complement, even when a definition names it."
readme_a_named_union_is_still_a_value_to_unsat
	right refused
	right text != 0
	> both():tau := { o1[0]:bv[1] = 1 }:tau | { o1[0]:bv[1] = 0 }:tau
	> unsat both()

# README: "A command that asks for a formula refuses a value on its own, including a union,
# intersection or complement, even when a definition names it."
readme_a_valid_requires_a_comparison_after_a_complement
	right refused
	right text = 1
	> outside():tau := { G(o1[t]:bv[1] = 1) }:tau'
	> valid outside()

# README: "For `unsat` and `unrealizable` write the same comparison."
readme_a_unrealizable_reverses_nonemptiness_of_a_difference
	right F
	> unrealizable { G(o1[t]:bv[1] != i1[t]:bv[1]) }:tau & { o1[0]:bv[1] = 1 }:tau' != 0

# README: "The command itself reverses the answer."
readme_a_unsat_reverses_empty_intersection_test
	right T
	> unsat { G(o1[t]:bv[1] = i1[t]:bv[1]) }:tau & { o1[1]:bv[1] = 1 }:tau != 0

# README: "* For `valid` write `x = 1` to ask whether every program belongs to `x`."
readme_a_both_first_output_values_do_not_cover_all_programs
	right F
	> valid ({ o1[0]:bv[1] = 0 }:tau | { o1[0]:bv[1] = 1 }:tau) = 1

# README: "To inspect nonemptiness with `ltl`, `explain` or `unrealizable_core`, give the
# comparison `x != 0`."
readme_a_ltl_of_an_empty_difference
	right text \nUNREALIZABLE
	right no \nREALIZABLE
	> ltl { G(o1[t]:bv[1] = 0) }:tau & { o1[1]:bv[1] = 0 }:tau' != 0

# README: "They are now a syntax error, with a hint to write `{ S }:tau`, because the value `{ S
# }:tau` is itself that set."
readme_a_double_braces_around_a_semantic_union
	right refused
	right text braces
	right text tau
	> sat { { (o1[0]:bv[1] = 1) ||| (o1[0] = 0) }:tau }:tau != 0

# README: "A constant may still hold a comparison of constants inside its formula, as in `{ { ex x
# ex y ex z (x & y | z) = 0 }:tau = 0 }:tau` (see [Constants](#constants))."
readme_a_inner_value_compared_with_its_own_complement
	right T
	> valid { { o1[0]:bv[1] = 1 }:tau = { o1[0]:bv[1] = 1 }:tau' }:tau = 0

# README: "A constant applies the definitions it holds first, then those of the specification it
# is written in (also from the body of another definition there, and in a constant inside a
# constant), then those of the session."
readme_a_nested_local_rule_overrides_command_and_session
	right T
	> p(x:sbf) := x = 1
	> via(x:sbf) := p(x)
	> sat p(x:sbf) := x != 0. { { p(x:sbf) := x = 0. via(0:sbf) }:tau != 0 }:tau != 0

# README: "They are read as one text, rule by rule: a definition further out counts beside the
# nearer ones unless one of them has the same head, or is a recurrence that takes its calls."
readme_a_local_round_keeps_a_different_outer_round
	right T
	> p[0]() := T
	> p[1]() := T
	> sat { p[0]() := F. !p[0]() && p[1]() }:tau != 0

# README: "A redefinition changes the value from then on."
readme_a_redefinition_changes_an_indirect_constant
	right F
	right text %[0-9]+: T\n
	> p(x:sbf) := x = 0
	> via(x:sbf) := p(x)
	> sat { via(0:sbf) }:tau != 0
	> p(x:sbf) := x = 1
	> sat { via(0:sbf) }:tau != 0

# README: "For nonemptiness on infinite traces, the program may choose the past once for the whole
# expression."
readme_a_opposite_pasts_in_two_complemented_values
	right F
	> sat { i1[-1]:bv[1] = 0 }:tau' & { i1[-1]:bv[1] = 1 }:tau' != 0

# README: "Both `i1[-1]` and `i1[t-1]` at step 0 read the same input there."
readme_a_fixed_and_relative_inputs_cannot_disagree_at_zero
	right F
	> sat { i1[-1]:bv[1] = 0 }:tau & { F([t = 0] && i1[t-1]:bv[1] = 1) }:tau != 0

# README: "With semantic operators it refuses a fixed step before step 0 (`i1[-1]`), and an
# operand that reads back (`o1[t-1]` with no time constraint) reads what the same operand reads in
# braces, a value of the past."
readme_a_negative_fixed_input_in_a_complement
	right refused
	right text i1|negative|before step
	> realizable (G(o1[t]:bv[1] = 0)) &&& -(i1[-1]:bv[1] = 0)

# README: "With semantic operators it refuses a fixed step before step 0 (`i1[-1]`), and an
# operand that reads back (`o1[t-1]` with no time constraint) reads what the same operand reads in
# braces, a value of the past."
readme_a_relative_input_at_zero_can_have_a_past
	right T
	> realizable (G(o1[t]:bv[1] = i1[t-1]:bv[1])) &&& (o1[0] = 1)

# README: "A program may read an input that the specification does not mention, so the answer
# never depends on which inputs are declared."
readme_a_four_first_values_can_use_undeclared_inputs
	right T
	> realizable -(o1[0]:bv[2] != 0) &&& -(o1[0] != {1}:bv[2]) &&& -(o1[0] != {2}:bv[2]) &&& -(o1[0] != 1)

# README: "Inside a run the operations on tau-typed stream values are these operations as well."
readme_a_run_compares_a_union_with_a_trace_disjunction
	right o1 0 0
	> run 2 steps G(o2[t]:tau = ({ i1[0]:bv[1] = 0 }:tau | { i1[0]:bv[1] = 1 }:tau) && (o1[t]:bv[1] = 1 <-> o2[t] = { i1[0]:bv[1] = 0 || i1[0] = 1 }:tau))

# README: "`realizable S` asks `{ S }:tau != 0`, and `valid S` asks `{ S }:tau = 1`."
readme_a_valid_complement_of_an_impossible_prediction
	right T
	> valid -(G(o1[t]:bv[1] = i1[t+1]:bv[1]))

# README: "A semantic operator under a syntactic one (`(-A) || B`, `!(-A)`, `G(-A)`, `all x (-A)`)
# or in a definition is refused, with an error that says they are allowed only at the top level."
readme_a_intersection_in_the_else_branch
	right refused
	right text top level
	> realizable (o1[0]:bv[1] = 0 ? T : ((o2[0]:bv[1] = 0) &&& (o3[0]:bv[1] = 1)))

# README: "A semantic operator under a syntactic one (`(-A) || B`, `!(-A)`, `G(-A)`, `all x (-A)`)
# or in a definition is refused, with an error that says they are allowed only at the top level."
readme_a_union_inside_a_past_operator_in_a_constant
	right refused
	right text top level
	> sat { H((o1[t]:bv[1] = 1) ||| (o2[t]:bv[1] = 0)) }:tau != 0

# README: "Among the semantic ones, `-` binds most strongly, then `&&&`, then `|||`, and the
# binary ones group to the right."
readme_a_complement_before_intersection_before_union
	right T
	> realizable -(T) &&& F ||| (o1[0]:bv[1] = 1)

# README: "`sat` and `realizable` ask whether some program is in the set, `unsat` and
# `unrealizable` whether none is, and `valid` whether every program is."
readme_a_unrealizable_of_a_union_of_two_predictions
	right T
	> unrealizable (o1[0]:bv[1] = i1[1]:bv[1]) ||| (o1[0] != i1[1])

# README: "A specification may not name them, `ltl` names them first so that its trace can be
# read, and a run solves them at every step and never prints them."
readme_a_stored_selector_name_is_reserved_inside_a_literal
	right refused
	right text w_ps0_b
	> sat { w_ps0_b:bv[1] := out console. G(w_ps0_b[t] = 0) }:tau != 0

# README: "Two values are equal when the same programs are in both for every past, whatever hidden
# streams their compilations add: equality holds up to the hidden streams."
readme_a_same_past_reversing_prediction_and_union_order
	right T
	> valid ({ i1[-1]:bv[1] = 1 }:tau & ({ o1[0]:bv[1] = i1[0]:bv[1] }:tau' | { o1[0]:bv[1] = 0 }:tau)) = (({ o1[0]:bv[1] = 0 }:tau | { o1[0]:bv[1] = i1[0]:bv[1] }:tau') & { i1[-1]:bv[1] = 1 }:tau)

# README: "For `A &&& -C1 &&& -C2` Tau asks whether `A` is realizable and, for each complement,
# some run of a program of `A` breaks it."
readme_a_separate_counterexamples_for_one_copier
	right T
	> set program-set-route runs
	> realizable G(o1[t]:bv[1] = i1[t]:bv[1]) &&& -(o1[1] = 0) &&& -(o1[1] = 1)

# README: "All these runs must agree on the constants and the past chosen before step 0."
readme_a_separate_failures_must_share_a_past
	right F
	> set program-set-route runs
	> sat { G(o1[t]:bv[1] = i1[t-1]:bv[1]) }:tau & { o1[0]:bv[1] = 0 }:tau' & { o1[0]:bv[1] = 1 }:tau' != 0

# README: "What has no such game (a finite trace, a comparison of a fixed step with a moving one,
# more intersections than `program-set-max-disjuncts`) is answered by the compiled specification."
readme_a_finite_fallback_must_keep_one_end
	right F
	> set program-set-route runs
	> set ltl-semantics finite
	> realizable G([t <= 1] && o1[t]:bv[1] = 0) &&& F([t = 2] && o2[t]:bv[1] = 1)

# README: "With `both`, Tau tries both methods."
readme_a_both_routes_can_break_different_first_values
	right T
	right no internal error
	> set program-set-route both
	> realizable G(o1[t]:bv[1] != i1[t]:bv[1]) &&& -(o1[0] = 0) &&& -(o1[0] = 1)

# README: "For example, `(A ||| B) &&& C` has a program if either `A &&& C` or `B &&& C` has one."
readme_a_only_the_second_distributed_branch_can_win
	right T
	> set program-set-max-disjuncts 2
	> realizable (G(o1[t]:bv[1] = 0) ||| G(o1[t] != i1[t]:bv[1])) &&& (o1[0] != i1[0])

# README: "A symmetric difference splits into its two parts, `A` without `B` and `B` without `A`."
readme_a_only_the_reverse_difference_has_a_program
	right T
	> sat { G(o1[t]:bv[1] = 0) }:tau ^ { o1[0]:bv[1] = 0 }:tau != 0

# README: "A term of type `tau` with more is asked one choice of its sets after the other."
readme_a_last_pair_of_choices_is_the_only_winner
	right T
	> set program-set-max-disjuncts 1
	> sat ({ o1[0]:bv[2] = 0 }:tau | { o1[0]:bv[2] = {2} }:tau) & ({ o1[0]:bv[2] = 1 }:tau | { o1[0]:bv[2] = {2} }:tau) != 0

# README: "The sets of a choice that share an output are asked together."
readme_a_shared_output_bridges_two_choices
	right F
	> set program-set-max-disjuncts 1
	> sat ({ o1[0]:bv[1] = 0 }:tau | { o2[0]:bv[1] = 0 }:tau) & { o1[0]:bv[1] = o2[0]:bv[1] }:tau & { o2[0]:bv[1] = 1 }:tau != 0

# README: "Where these have no program, every choice with them is settled at once. 0 never splits
# by this option."
readme_a_zero_bound_does_not_drop_the_last_side
	right T
	> set program-set-max-disjuncts 0
	> sat ((o1[0]:bv[2] = 0) ||| (o1[0] = 1) ||| (o1[0] = {2}:bv[2])) &&& (o1[0] != 0 && o1[0] != 1)

# README: "Operands that share an uninterpreted constant, or a stream read before step 0, stay
# together: its one value is the same for all of them."
readme_a_disjoint_outputs_must_use_the_same_past_input
	right F
	> realizable (G(o1[t]:bv[1] = i1[t-1]:bv[1]) && o1[0] = 1) &&& (G(o2[t]:bv[1] = i1[t-1]) && o2[0] = 0)

# README: "For `X &&& -Y`, Tau looks for a group where a program of X breaks Y."
readme_a_one_group_breaks_an_excluded_conjunction
	right T
	> realizable G(o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:bv[1] = 1) &&& -(G(o1[t] = i1[t] && o2[t] = i1[t]))

# README: "Over finite traces the system ends the trace once for all the groups, and the
# intersection is decided whole."
readme_a_one_end_for_groups_with_opposite_deadlines
	right F
	> set ltl-semantics finite
	> sat G([t < 2] && o1[t]:bv[1] = 1) &&& G(F([t > 1] && o2[t]:bv[1] = 1))

# README: "The programs with *some* input sequence that reaches `χ` are `{ always !χ }:tau'`,
# written `-(always !χ)` as a specification:"
readme_a_reachability_on_one_input_of_the_copier
	right T
	> realizable G(o1[t]:bv[1] = i1[t]:bv[1]) &&& -(G([t = 0] || o1[t] != 1))

# README: "A request for one strategy of the whole keeps the complements together."
readme_a_two_complements_need_one_program_when_exporting
	right T
	> set ltl-export-strategy hoa
	> realizable (G(o1[t]:bv[1] = i1[t]:bv[1])) &&& -(o1[0] = 0) &&& -(o1[0] = 1)

# README: "When every trace of `S1` satisfies `S2`, every program that realizes `S1` realizes
# `S2`, so `{ S1 }:tau <= { S2 }:tau`; the converse does not hold."
readme_a_vacuous_inclusion_without_trace_implication
	right T
	> valid { i1[0]:bv[1] = 0 }:tau <= { o1[0]:bv[1] = 0 }:tau

# README: "Without the constraint it is `F`: after a past with `o1[-1] = 0` the right one asks
# `o1[0] = 0`."
readme_a_past_two_steps_away_can_break_inclusion
	right F
	> valid { G(o1[t]:bv[1] = 1) }:tau <= { G([t > 0] -> o1[t]:bv[1] = o1[t-2]) }:tau

# README: "`-term` is another operation than `-specification`: the opposite of a number, and the
# complement of a set of programs."
readme_a_same_call_under_numeric_and_program_minus
	right T
	> zero(x:int[4]):int[4] := x - x
	> sat (-zero({3}:int[4]) = 0) &&& -(zero({3}:int[4]) != 0)

# README: "In case of ambiguity the `-` is that of the term, so `-x = 0` is `(-x) = 0`."
readme_a_minus_before_a_parenthesized_sum_in_a_set
	right T
	> sat -(o1[0]:bv[3] + {2}) = 0 &&& (o1[0] = {6}:bv[3])

# README: "On `qlt` a bare `1` is the number one, and a negative number stands in braces."
readme_a_rational_one_and_its_negative_are_ordered
	right T
	> valid {-1}:qlt < 0 && 0:qlt < 1 && 1:qlt = {1}:qlt

# README: "A quantified term, a call with a `fallback` and a variable with the name of a temporal
# operator stand in parentheses behind a `-`, as in `-(fex x f(x))` and `-(G)`."
readme_a_minus_of_a_parenthesized_letter
	right T
	> valid all G:bv[3] (-(G) + G = 0)

# README: "Two `-` before a term do not touch: write `- -x` or `-(-x)`, and `y - -x`."
readme_a_two_spaced_minuses_on_a_program_value
	right T
	> valid - -{ G(o1[t]:bv[1] = 0) }:tau = { G(o1[t]:bv[1] = 0) }:tau

# README: "`<-` is always the arrow of two formulas, so `x < -y` takes the space."
readme_a_arrow_after_a_negative_comparison
	right T
	> valid all x:int[4] (x < -{2}:int[4]<-x = {-3}:int[4])

# README: "It tries up to four outputs in name order."
readme_a_fourth_output_can_still_split
	right ends
	right text x := [^\n]*o4\[t\]
	right no o__split
	> solve x:tau != 0 && x < { G(o4[t]:bv[2] != 0 && o3[t]:bv[1] = 0 && o2[t]:bv[1] = 0 && o1[t]:bv[1] = 0) }:tau

# README: "It tries up to four outputs in name order."
readme_a_fifth_output_is_outside_the_four_tried
	right ends
	right text x := [^\n]*o__split1\[t\]
	> solve x:tau != 0 && x < { G(o5[t]:bv[2] != 0 && o4[t]:bv[1] = 0 && o3[t]:bv[1] = 0 && o2[t]:bv[1] = 0 && o1[t]:bv[1] = 0) }:tau

# README: "It takes the first nonempty proper subset."
readme_a_first_proper_split_uses_zero_before_one
	right ends
	right text x := [^\n]*o1\[t\]:bv\[2\] = 0
	right no o__split
	> solve x:tau != 0 && x < { G(o1[t]:bv[2] != {2}:bv[2]) }:tau

# README: "It takes the least available n among the formulas involved, including nested
# constants."
readme_a_least_gap_among_nested_and_outer_names
	right ends
	right text x := [^\n]*o__split2\[t\]:tau
	right no o__split4
	> solve x:tau != 0 && x < { G(o__split3[t]:tau = { G(o__split1[t]:bv[1] = 0) }:tau) }:tau

# README: "Testing whether the first output is 0 gives a nonempty proper subset."
readme_a_two_choices_of_an_internal_constant_split_the_set
	right T
	> sat { G(o1[t]:bv[1] = <:c>:bv[1]) }:tau & { G(o1[t]:bv[1] = 0) }:tau != 0 && { G(o1[t]:bv[1] = <:c>:bv[1]) }:tau & { G(o1[t]:bv[1] = 0) }:tau' != 0

# README: "`solve x:tau != 0 && x < { always o1[t]:sbf = <:c>:sbf }:tau` gives a value for `x`
# alone, keeping `<:c>` symbolic in the set."
readme_a_solver_leaves_the_inner_bit_symbolic
	right ends
	right text x := [^\n]*<:c>
	right no <:c>(:bv\[1\])? *:=|o__split
	> solve x:tau != 0 && x < { G(o1[t]:bv[1] = <:c>:bv[1]) }:tau

# README: "On infinite traces the guard is `always o__split<n>[t]:tau = 0`."
readme_a_fresh_guard_for_a_fixed_word_is_global
	right ends
	right text x := [^\n]*always [^\n]*o__split1\[t\]:tau = 0
	right no sometimes
	> solve x:tau != 0 && x < { G(o1[t]:bv[2] = {2}) }:tau

# README: "Over finite traces (`ltl-semantics finite`) it is `sometimes (o__split<n>[t]:tau = 0 &&
# [t = 0])`, an obligation at step 0 alone, which every trace has."
readme_a_fresh_finite_guard_requires_step_zero_only
	right ends
	right text x := [^\n]*(sometimes|F )
	right text o__split1\[t\]:tau = 0
	right text \[t (=|<=) 0\]
	> set ltl-semantics finite
	> solve x:tau != 0 && x < { G(o1[t]:bv[2] = {2}) }:tau

# README: "It never depends on what the session declared or read before, so a split is the same in
# every session."
readme_a_unrelated_declared_split_stream_does_not_skip_one
	right ends
	right text x := [^\n]*o__split1\[t\]:tau
	right no o__split2
	> o__split1:sbf := out console
	> solve x:tau != 0 && x < { G(o2[t]:bv[1] = 1) }:tau

# README: "Split streams are not hidden: they are outputs like any other, and two values that
# differ on one are different elements, so `{ always o1[t]:sbf = 0 }:tau = { always o1[t]:sbf = 0
# && always o__split1[t]:tau = 0 }:tau` is `F`."
readme_a_two_different_split_streams_are_independent
	right F
	> valid { G(o__split1[t]:tau = 0) }:tau = { G(o__split2[t]:tau = 0) }:tau

# README: "The hidden streams Tau adds to decide a union or a complement (`w_ps...`), and the data
# game's own, are never part of a value, and a text that names one is refused."
readme_a_hidden_prediction_is_reserved_even_in_a_nested_value
	right refused
	right text w_ps0_d_i1
	> sat { { w_ps0_d_i1:bv[1] := out console. G(w_ps0_d_i1[t] = 1) }:tau != 0 }:tau != 0

# README: "`x & (x & y)'` is written `x & y'`."
readme_a_absorbed_factor_occurs_once_in_the_solution
	right ends
	right text x := [^\n]*o1\[t\]
	right text o2\[t\][^\n]*'
	right no o1\[t\][^\n]*o1\[t\]
	> solve x:tau = { G(o1[t]:bv[1] = 0) }:tau & ({ G(o1[t]:bv[1] = 0) }:tau & { G(o2[t]:bv[1] = 1) }:tau)'

# README: "No constant is replaced by another one, and none is left out because a decision said
# that it changes nothing."
readme_a_stronger_constraint_does_not_erase_a_written_constant
	right ends
	right text x := [^\n]*o1\[t\]
	right text o1\[0\]
	> solve x:tau = { G(o1[t]:bv[1] = 1) }:tau & { o1[0]:bv[1] = 1 }:tau

# README: "In a block, the choice belongs to the programs in that set (see [Uninterpreted
# constants](#uninterpreted-constants))."
readme_a_same_name_at_distinct_depths_can_differ
	right T
	> realizable <:c>:bv[1] = 1 && { G(i1[t]:bv[1] & <:c>:bv[1] = 0) }:tau != 0

# README: "The program inside the block can choose 0."
readme_a_inner_choice_is_independent_of_a_nonzero_outer_choice
	right T
	> normalize <:c>:sbf != 0 -> { G(i1[t]:sbf & <:c>:sbf = 0) }:tau != 0

# README: "`realizable { always o1[t]:sbf = <:c> }:tau != 0` also gives T, since a program can
# always write the value it chose."
readme_a_chosen_bit_must_stay_fixed_in_the_block
	right F
	> realizable { G(o1[t]:bv[1] = <:c>) && o1[0] != o1[1] }:tau != 0

# README: "The strategy can use those inputs and the steps already played to choose the outputs."
# 3159: "It cannot depend on later inputs." An output that must equal the input of the next step
# has to know it one step early.
an_output_cannot_name_the_input_of_the_next_step
	right F
	> sat always ([t > 0] -> o1[t-1]:bv[1] = i1[t]:bv[1])

an_atomless_output_cannot_name_the_input_of_the_next_step
	right F
	> sat always ([t > 0] -> o1[t-1]:sbf = i1[t]:sbf)

# The input of this step and the one of the step before are both known when o1 is chosen.
an_output_reads_the_input_of_its_step_and_of_the_step_before
	right T
	> sat always ([t > 0] -> o1[t]:bv[2] = i1[t]:bv[2] | i1[t-1]:bv[2])

# README: "For `G(o1[t] = i1[t] && ([t > 1] -> (i1[t-2] = 1 -> o2[t-1] = 1)))` the order of the
# values used at a step after step 1 is" o2[t-1] comes after i1[t-2], so it can follow it.
an_output_one_step_back_follows_an_input_two_steps_back
	right T
	> sat G(o1[t]:bv[1] = i1[t]:bv[1] && ([t > 1] -> (i1[t-2] = 1 -> o2[t-1]:bv[1] = 1)))

# o2[t-1] comes before i1[t], so it cannot follow it.
an_output_one_step_back_cannot_follow_the_input_of_the_step
	right F
	> sat G(o1[t]:bv[1] = i1[t]:bv[1] && ([t > 1] -> (i1[t] = 1 <-> o2[t-1]:bv[1] = 1)))

# README: "The inputs inside a `sometimes` are quantified in the same way: the specification must
# reach the `sometimes` whatever the inputs do." The goal asks the output of one step to guess the
# input of the next; the input can always differ.
a_goal_that_guesses_the_next_input_is_not_reached
	right F
	> sat sometimes ([t > 0] && o1[t-1]:bv[1] = i1[t]:bv[1])

# README: "The programs with some input sequence that reaches a goal are the complement `{ always
# i1[t] != 1 }:tau'`, written `-(always i1[t] != 1)` as a specification (see [Program-level
# combination of specifications](#program-level-combination-of-specifications))." No program keeps
# the input from 1, so every program is in the complement.
the_complement_of_a_demand_on_the_input_has_programs
	right T
	> sat -(always i1[t]:bv[1] != 1)

# README: "`sat G(o1[t]:bv[8] = o9[t]:bv[8]) && o9[2]:bv[8] = {30}:bv[8]` is `T`."
an_output_pinned_at_a_fixed_step_is_a_scenario
	right T
	> sat G(o1[t]:bv[8] = o9[t]:bv[8]) && o9[2]:bv[8] = {30}:bv[8]

# README: "Writing the pin as an assumption, `(G(i1[2] = …)) -> (…)`, makes it a condition on the
# environment instead: the guarantees have to hold only on the runs where the input takes that
# value." o1[1] is chosen before i1[2] is known; only on the runs where i1[2] is 30 must it equal
# it.
a_pinned_input_as_an_assumption_lets_an_output_name_it_early
	right T
	> sat (G (i1[2]:bv[8] = {30}:bv[8])) -> (o1[1]:bv[8] = i1[2]:bv[8])

# README: "Then `realizable` of a safety specification (an `always` with no `sometimes` and no
# full LTL operator, no `always` nested in another, and not over finite traces) asks its
# satisfiability first, and an unsatisfiable one is F without synthesis."
an_output_that_grows_for_ever_in_two_bits_is_not_realizable
	right F
	> realizable always ([t > 0] -> o1[t]:bv[2] > o1[t-1]:bv[2])

# README: "A formula that reads no input is realizable exactly when it is satisfiable, since the
# system chooses the whole trace, so when the realizability procedure gives it no verdict (a fixed
# step under `F`, say), the verdict of `sat` is taken."
a_fixed_step_under_a_goal_without_inputs_is_realizable
	right T
	> realizable sometimes o1[3]:bv[1] = 1

# README: "So do they for a Boolean combination of `always` and `sometimes` clauses that reads an
# input, such as `(G i1[t] = 1) -> (G o1[t] = 1)`: a strategy may wait for the inputs before it
# picks the disjunct it fulfils, so the disjuncts are not decided one by one."
an_assumption_on_all_inputs_before_a_guarantee
	right T
	> sat (G i1[t]:bv[1] = 1) -> (G o1[t]:bv[1] = 1)

# Neither side alone has a strategy; o1 waits at 0 until i1 is 1, then it is 1 once.
a_strategy_waits_for_the_input_before_it_picks_a_side
	right T
	> sat ((F i1[t]:bv[1] = 1) && (F o1[t]:bv[1] = 1)) || ((G i1[t]:bv[1] = 0) && (G o1[t]:bv[1] = 0))

a_strategy_waits_for_the_input_before_it_picks_a_side_realizable
	right T
	> realizable ((F i1[t]:bv[1] = 1) && (F o1[t]:bv[1] = 1)) || ((G i1[t]:bv[1] = 0) && (G o1[t]:bv[1] = 0))

two_sides_about_the_input_alone_cover_every_input
	right T
	> sat (sometimes i1[t]:bv[1] = 1) || (always i1[t]:bv[1] = 0)

# README: "`sat` and `realizable` decide it by one game, that of the [direct fixpoint
# route](#direct-fixpoint-route) or, where the route leaves the formula, of the [LTL
# pipeline](#realizability-algorithm), and agree in both directions."
a_weak_until_on_the_input_is_met_by_waiting
	right T
	> sat G ((o1[t]:bv[1] = 1) W (i1[t]:bv[1] = 1))

a_weak_until_on_the_input_is_met_by_waiting_realizable
	right T
	> realizable G ((o1[t]:bv[1] = 1) W (i1[t]:bv[1] = 1))

# README: "`valid φ` holds when no trace violates φ." Every trace that keeps the input at 0 has it
# 0 at some step.
an_implication_between_input_statements_holds_on_every_trace
	right T
	> valid (always i1[t]:bv[1] = 0) -> (sometimes i1[t]:bv[1] = 0)

# README: "`valid φ` is `unsat ! φ` with every input stream read as an output, for
# `always`/`sometimes` specifications as well as for full LTL, so that `valid φ` implies `sat φ`."
a_rule_true_of_every_trace_is_valid
	right T
	> valid always (o1[t]:bv[1] = i1[t]:bv[1] || o1[t]:bv[1] != i1[t]:bv[1])

a_valid_until_is_satisfiable
	right T
	> valid (i1[t]:bv[1] = 0) W (i1[t]:bv[1] = 1)
	> sat (i1[t]:bv[1] = 0) W (i1[t]:bv[1] = 1)

# README: "For example `valid sometimes i1[t] = 1` is F, since the input can stay 0 at every step,
# and `G (F i1[t] = 1)` is neither valid nor satisfiable: the inputs can stay 0, and the system
# cannot make them 1."
an_input_infinitely_often_one_is_not_valid
	right F
	> valid G (F i1[t]:bv[1] = 1)

an_input_infinitely_often_one_is_not_satisfiable
	right F
	> sat G (F i1[t]:bv[1] = 1)

# README: "A distant fixed step such as `[t = 100001]` or `o2[100000]` need not cost one game
# position per step." 3241: "This preserves the exact distance, including which steps are odd and
# which are even." o1 flips at every step from 0, so it is 1 exactly at the odd steps.
a_flipping_output_is_one_at_a_distant_odd_step
	right T
	> sat always ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]') && o1[0]:bv[1] = 0 && o1[100001]:bv[1] = 1

a_flipping_output_is_not_zero_at_a_distant_odd_step
	right F
	> sat always ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]') && o1[0]:bv[1] = 0 && always ([t = 100001] -> o1[t]:bv[1] = 0)

# README: "The same game can give the strategy for `run`." o1 at step 100001 is the other value
# than at step 0, so step 0 has to be 1.
a_run_chooses_step_zero_by_the_parity_of_a_distant_step
	right o1 1
	> run 1 step always ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]') && always ([t = 100001] -> o1[t]:bv[1] = 0)

# README: "An `always` body that reads its own step alone, such as `G([t > 100000] -> o1[t] =
# i1[t])`, can be checked at the fixed positions and one step of each stretch between time
# constraints." 3251: "This also applies with inputs, arithmetic and uninterpreted constants."
a_distant_guard_with_arithmetic_on_an_input
	right T
	> sat G([t > 100000] -> o1[t]:bv[8] = i1[t]:bv[8] + {1}:bv[8])

# README: "For rules that define their outputs one by one, Tau can skip directly to a distant
# guard, as in `[t > 19] -> o3[t] = o9[t-20]` beside `o9[t] = i2[t]` over a type other than
# `tau`." o3 at step 25 is the input of step 5, which the input chooses.
a_distant_copy_of_an_input_cannot_be_pinned
	right F
	> sat always (([t > 19] -> o3[t]:bv[8] = o9[t-20]:bv[8]) && o9[t] = i2[t]:bv[8] && ([t = 25] -> o3[t] = {7}:bv[8]))

# README: "Where a choice can leave a later step without a solution, the game looks ahead."
a_run_looks_ahead_to_a_distant_guard_over_bitvectors
	right o1 2
	> run 1 step always (([t > 0] -> o1[t]:bv[2] = o1[t-1]) && ([t > 500] -> o1[t] = {2}:bv[2]))

# README: "For example, `run 1 step always (([t > 0] -> o1[t]:sbf = o1[t-1]) && ([t > 50] -> o1[t]
# = 1))` writes 1 at step 0."
a_run_looks_ahead_to_a_distant_guard_over_sbf
	right o1 1
	> run 1 step always (([t > 0] -> o1[t]:sbf = o1[t-1]) && ([t > 50] -> o1[t] = 1))

# README: "If all disjuncts are `F`, the formula can still be `T`:" 3263: "`sat i1[0] = 0` and
# `sat i1[0] != 0` are `F`, and their disjunction is `T`."
three_sides_about_one_input_are_each_false_and_together_true
	right T
	> sat i1[0]:bv[2] = 0 || i1[0]:bv[2] = {1}:bv[2] || i1[0]:bv[2] > {1}:bv[2]

# README: "By default the strategy must meet the specification on infinite traces." A bit that
# flips at every step has no last step to flip at: true only on infinite traces.
a_bit_that_flips_for_ever
	right T
	> sat always (o1[t]:bv[1] = 1 -> o1[t+1]:bv[1] = 0) && always (o1[t]:bv[1] = 0 -> o1[t+1]:bv[1] = 1)

# README: "* A value leaves an answer when the specification can still be kept after it, whatever
# the inputs are." After a 0 on o1 the input would have to be 1, which it need not be. So 0 is
# never taken.
a_value_that_leaves_the_rule_to_the_input_is_not_taken
	right o1 1 1 1
	input i1 0 0 0
	> i1 : bv[1] := in file("i1")
	> run 3 steps G (([t > 0] && o1[t-1]:bv[1] = 0) -> i1[t]:bv[1] = 1)

# README: "Over a Boolean body in an atomic formula, normalization evaluates them through Boole's
# expansion:" 3370: "`fex x f` becomes `f[x:=0] | f[x:=1]` and `fall x f` becomes `f[x:=0] &
# f[x:=1]`, innermost first." fall z (x z | y) is y, and the join of y over x is y.
a_meet_inside_a_join_is_taken_first
	right T
	> valid all y ((fex x fall z (x & z | y:sbf)) = y)

# README: "So it does over a call of a function that has no definition, `fex x h:bf<sbf>[1->1](x)`
# is `h(0) | h(1)`, where the call is read by the values of the function (see [Functions and
# predicates](#functions-and-predicates))."
the_join_of_the_values_of_a_function
	right T
	> valid all h:bf<sbf>[1->1] ((fex x h(x)) = h(0) | h(1))

the_meet_of_the_values_of_a_function
	right T
	> valid all h:bf<sbf>[1->1] ((fall x h(x)) = h(0) & h(1))

# README: "Over bitvectors the solver decides such a term bit by bit: bit `i` of `fex x f` is 1
# when some value of `x` makes bit `i` of `f` 1, and bit `i` of `fall x f` is 1 when every value
# does." Twice a value never has bit 0, and every other bit for some value.
the_join_of_twice_every_value
	right T
	> valid (fex x (x * {2}:bv[4])) = {14}:bv[4]

# x + y is 0 for one x, so every bit of the meet is 0.
the_meet_of_every_sum_is_zero
	right T
	> valid all y:bv[4] (fall x (x + y)) = 0

# README: "So `(fex x (x + y:bv[4])) = 0` is unsatisfiable, since `x + y` takes every value as `x`
# does."
the_join_of_every_sum_is_one
	right T
	> valid all y:bv[4] (fex x (x + y)) = 1

# README: "The order of the operations is the following (from higher precedence to lower):" 3414:
# "`'` > `&` > `^` > `|` > `fex ... ...` > `fall ... ...`."
an_exclusive_or_binds_more_strongly_than_an_or
	right T
	> valid all x, y, z ((x:sbf | y ^ z) = (x | (y ^ z)))

an_and_binds_more_strongly_than_an_exclusive_or
	right T
	> valid all x, y, z ((x:sbf ^ y & z) = (x ^ (y & z)))

# README: "Holding z fixed, `f(x, z) ^ f(x', z)` equals `f(0, z) ^ f(1, z)`." 3462: "The same rule
# holds for `&` and `|`."
an_exclusive_or_of_a_value_and_its_mirror
	right T
	> valid all f:bf<sbf>[2->1] all x, z ((f(x, z) ^ f(x', z)) = (f(0, z) ^ f(1, z)))

a_meet_of_a_value_and_its_mirror
	right T
	> valid all f:bf<sbf>[2->1] all x, z ((f(x, z) & f(x', z)) = (f(0, z) & f(1, z)))

a_join_of_a_value_and_its_mirror_over_bitvectors
	right T
	> valid all f:bf<bv[8]>[2->1] all x, z ((f(x, z) | f(x', z)) = (f(0, z) | f(1, z)))

# README: "It is fixed by its 2^k values at the arguments 0 and 1:"
a_function_of_bitvectors_is_fixed_by_its_values_at_0_and_1
	right T
	> valid all f:bf<bv[8]>[1->1] all x f(x) = f(1) & x | f(0) & x'

a_function_of_type_sbf_1_can_be_the_complement
	right T
	> sat ex f:sbf[1] (f(0) = 1 && f(1) = 0)

# README: "A declared type stands for its definition here as well: with `type A = sbf`, `ex
# f:bf<A>[1->1]` is `ex f:bf<sbf>[1->1]`."
a_declared_algebra_of_a_function_lets_it_be_x1_at_zero
	right T
	> sat type A = sbf. ex f:bf<A>[1->1] f(0) = {x1}:sbf

# README: "`f(0)` below `ex f` applies this f, also when there is a definition of the same name."
# The definition would give 0 at 0.
a_bound_function_hides_a_definition_of_its_name
	right T
	> f(x) := x
	> sat ex f:bf<sbf>[1->1] f(0) = 1

# README: "You can omit the algebra or the brackets of a function with one value when applications
# and comparisons determine them." The brackets are left out; the application has two arguments.
a_function_of_two_arguments_without_its_brackets
	right T
	> sat ex f:bf<sbf> (f(0, 1) = {p}:sbf && f(1, 0) = 0)

# README: "A definition that gives a constant stands for this constant: with `h() := {x1}:sbf`,
# the formula `f = h()` says the same as `f = {x1}:sbf`."
a_constant_given_by_a_definition_is_the_identity
	right T
	> h() := {x1}:sbf
	> valid all f:sbf[1] (f = h() -> (all x f(x) = x))

# README: "`(f | g)(x)` is `f(x) | g(x)`."
a_join_of_functions_applied
	right T
	> valid all f:bf<sbf>[1->1] all g:bf<sbf>[1->1] all x ((f | g)(x) = f(x) | g(x))

an_exclusive_or_of_functions_applied
	right T
	> valid all f:bf<sbf>[1->1] all g:bf<sbf>[1->1] all x ((f ^ g)(x) = f(x) ^ g(x))

# README: "Both `f'(x)` and `(f)(x)'` give `(f(x))'`."
a_complement_of_a_function_applied
	right T
	> valid all f:bf<sbf>[1->1] all x (f'(x) = (f(x))' && (f)(x)' = (f(x))')

# README: "A name in the argument keeps its outer meaning." 3532: "For example, `(fex x f)(x)` is
# `f(x)`."
a_join_over_a_name_applied_to_that_name
	right T
	> valid all f:bf<sbf>[1->1] all x ((fex x f)(x) = f(x))

# README: "For ordinary element names `(x)(y)` is a product."
two_names_in_parentheses_are_a_product
	right T
	> valid all x:sbf all y:sbf ((x)(y) = x & y)

# README: "`x:bv[8](y)` gives the word `x`." 3540: "A space as in `x:bv[8] (y)` also gives the
# product." 3540: "With parentheses around the name, `(x:bv[8])(y)` is a product and `(x:sbf)(y)`
# applies the element." README 3540 says what the text gives; the program refuses it as an element
# applied to arguments: the program is wrong.
a_typed_word_touching_parentheses_gives_itself
	open
	right T
	> valid all x, y (x:bv[8](y) = x)

a_typed_word_before_a_space_is_a_product
	right T
	> valid all x, y (x:bv[8] (y) = x & y)

a_typed_word_in_parentheses_is_a_product
	right T
	> valid all x, y ((x:bv[8])(y) = x & y)

# README: "In `p(a:sbf) := a(0) = 0`, all three spellings `a(0)`, `a:sbf(0)` and `(a:sbf)(0)` give
# the value at 0, also where `a` has a definition." x1 at 0 is 0, at 1 it is 1.
a_bound_element_in_parentheses_with_its_type_at_zero
	right T
	> valid all x:sbf (x = {x1}:sbf -> (x:sbf)(0) = 0 && (x:sbf)(1) = 1)

# README: "In an algebra without letters, such as `bv[8]`, the element gives itself at every
# argument."
a_word_bound_with_its_type_applied_gives_itself
	right T
	> valid all x:bv[8] all y:bv[8] (x(y) = x)

# README: "Each call replaces the letters `x1`, ..., `xk` simultaneously by its k arguments." x1
# becomes x2 and x2 becomes x1 at once. 3546: "A term touching `(0)` is always read as an
# application." x1 becomes 0 and x2 stays. README names no exception for a value in braces; the
# program gives a syntax error at the parenthesis: the program is wrong.
a_constant_in_braces_touching_zero_is_applied
	open
	right T
	> valid {x1' x2}:sbf(0) = {x2}:sbf

# README: starts an application at "a typed name or a named constant"; a value in braces is
# neither, so the element is named first.
two_letters_are_swapped_at_once
	right T
	> valid all f:sbf (f = {x1 x2'}:sbf -> f({x2}:sbf, {x1}:sbf) = {x2 x1'}:sbf)

# README: "The other letters keep their values."
a_letter_past_the_arguments_stays
	right T
	> valid all f:sbf (f = {x1 x2}:sbf -> f(1) = {x2}:sbf)

# README: "When two conditions on a free element supply different numbers of arguments, the
# remaining letters keep their values." 3567: "For example, `a:sbf(0)` has the same value as
# `a:sbf(0, {x2}:sbf)`."
one_argument_or_two_with_the_second_x2
	right T
	> valid all a:sbf (a(0) = a(0, {x2}:sbf))

# README: "In `p(a:sbf) := a(0) = 0`, all three spellings `a(0)`, `a:sbf(0)` and `(a:sbf)(0)` give
# the value at 0, also where `a` has a definition."
a_typed_parameter_in_parentheses_is_applied_beside_a_definition
	right T
	> a(x) := 1
	> p(a:sbf) := (a:sbf)(0) = 0
	> sat p({x1}:sbf)

# README: "Where a stream or a member of a tuple is an element, write the type at each
# application, as in `o1[t]:sbf(0, 1) = 0` and `x.a:sbf(0) = x.a:sbf(1)`."
an_output_element_applied_at_its_step
	right T
	> sat always (o1[t]:sbf(0) = 1 && o1[t]:sbf(1) = 0)

# README: "As an argument the tuple counts as k arguments, so `g(f(x, y))` is composition."
a_swap_composed_with_itself_is_the_identity
	right T
	> valid all f:bf<sbf>[2->2] ((all x, y f(x, y) = (y, x)) -> (all x, y f(f(x, y)) = (x, y)))

# README: "Either pair can bind an element or a function." 3620: "For example, `valid all x,y:sbf
# (fex f:bf<sbf>[1->1] (f(x) & f(y)')) = (x ^ y)` gives `T`." The complement of a function f is a
# function as well, so the meet is the complement of that join.
the_meet_over_functions_of_a_value_or_another_complement
	right T
	> valid all x,y:sbf (fall f:bf<sbf>[1->1] (f(x) | f(y)')) = (x ^ y)'

# README: "A join can also range over applied elements." 3634: "`valid (fex x:sbf (x(0) ^ x(1))) =
# 1` gives `T`."
the_meet_over_applied_elements
	right T
	> valid (fall x:sbf (x(0) ^ x(1))) = 0

# README: "So `f < g` says more than `f <= g && f != g`, which allows equal values at some
# arguments: for `f(x) = 0` and `g(x) = x`, `f <= g` holds and `f < g` does not, since `x` can be
# 0."
two_functions_below_and_unequal_and_not_less
	right T
	> sat ex f:bf<sbf>[1->1] ex g:bf<sbf>[1->1] (f <= g && f != g && !(f < g))

less_is_below_and_unequal
	right T
	> valid all f:bf<sbf>[1->1] all g:bf<sbf>[1->1] (f < g -> (f <= g && f != g))

# README: "A constant of the algebra stands for a constant function."
a_function_below_a_number_at_every_argument
	right T
	> valid all f:bf<bv[2]>[1->1] (f < {2}:bv[2] <-> (all x f(x) < {2}:bv[2]))

# README: "It is the stronger one: the number 1 is less than 2, but `{1}:bv[2] & {2}:bv[2]'` is
# not 0."
one_is_not_below_two_in_the_algebra
	right T
	> valid {1}:bv[2] & {2}:bv[2]' != 0

# README: "`solve x & y | z = 0` prints its solution as constants of type `tau`."
an_untyped_solution_is_of_type_tau
	right text :tau
	> solve x & y | z = 0

a_function_with_1_at_zero_can_be_below_one_with_128
	right T
	> sat ex f:bf<bv[8]>[1->1] ex g:bf<bv[8]>[1->1] (f < g && f(0) = {1}:bv[8] && g(0) = {128}:bv[8])

# README: "A formula with free variables gives the condition on them." By the table beside it, the
# condition of the meet over every f is a = b.
every_function_zero_at_a_is_zero_at_b_exactly_when_a_is_b
	right T
	> valid all a:sbf all b:sbf (((all f:bf<sbf>[1->1] (f(a) = 0 -> f(b) = 0)) -> a = b) && (a = b -> (all f:bf<sbf>[1->1] (f(a) = 0 -> f(b) = 0))))

# README: "The result can be typed again, given to `solve` or preceded by `ex f`." f = 0 meets the
# condition f(0) & f(1) = 0.
a_condition_on_a_free_function_preceded_by_ex_f
	open
	right T
	> qelim ex x:sbf f:bf<sbf>[1->1](x) = 0
	> sat ex f:bf<sbf>[1->1] %1

a_function_for_each_step_can_give_every_input_at_zero
	right T
	> realizable always ex f:bf<sbf>[1->1] f(0) = i1[t]:sbf

# README: "Adding `o1[t] != i1[t]` still gives `T`."
one_function_for_all_steps_that_never_copies_the_input
	right T
	> realizable ex f:bf<sbf>[1->1] always (f(i1[t]:sbf) = o1[t]:sbf && o1[t] != i1[t])

one_function_of_bits_for_all_steps_that_never_copies_the_input
	right T
	> realizable ex f:bf<bv[1]>[1->1] always (f(i1[t]:bv[1]) = o1[t]:bv[1] && o1[t] != i1[t])

# README: "A function bound without a type gets the type in the head:"
a_function_bound_without_a_type_takes_the_head
	right T
	> thrice(f:bf<sbf>[1->1]) := all x f(f(f(x))) = f(x)
	> sat ex g thrice(g)

# README: "A term is given a name first: for `thrice(f | g)` write `ex h:bf<sbf>[1->1] (h = f | g
# && thrice(h))`."
a_join_of_two_functions_named_and_given
	right T
	> thrice(f:bf<sbf>[1->1]) := all x f(f(f(x))) = f(x)
	> valid all f:bf<sbf>[1->1] all g:bf<sbf>[1->1] ex h:bf<sbf>[1->1] (h = f | g && thrice(h))

# README: "A definition can take a [transformation](#transformations) in the same way."
a_transformation_given_to_a_definition
	right T
	> swaps(f:bf<sbf>[2->2]) := all x, y f(x, y) = (y, x)
	> sat ex f:bf<sbf>[2->2] swaps(f)

# README: "The type can stand on another occurrence, including in the caller of a rule that writes
# `<:c>(x)`."
the_type_of_a_function_constant_on_its_second_call
	right T
	> sat <:c>(0) = 0 && <:c>:bf<sbf>[1->1](1) = 1

an_element_constant_can_be_x1
	right T
	> sat <:c>:sbf(0) = 0 && <:c>(1) = 1

two_steps_of_a_stream_of_functions
	right T
	> o1:bf<sbf>[1->1] := out console
	> sat (o1[0](0) = 0) && (o1[1](0) = 1)

# README: "With `iMap : bf<bv[1]>[4->1] := in console` the program can copy a whole function at
# the same step." 3820: "It cannot predict the next one."
a_whole_function_copied_at_every_step
	right T
	> iMap : bf<bv[1]>[2->1] := in console
	> sat always o1[t]:bf<bv[1]>[2->1] = iMap[t]

a_whole_function_cannot_be_the_next_input
	right F
	> iMap : bf<bv[1]>[2->1] := in console
	> sat always ([t > 0] -> o1[t-1]:bf<bv[1]>[2->1] = iMap[t])

# README: "A hemimorphism, the first kind, need not keep `&` or `'`; what follows from the two
# equations alone is that a larger argument has a larger value."
a_hemi_can_give_a_set_and_its_complement_overlapping_images
	right T
	> sat ex h:hemi<sbf,sbf> (h({p}:sbf) & h({p'}:sbf) != 0)

# README: "They may be left out where the formula tells them, as in `ex h:hemi h(x:sbf) =
# y:bv[4]`; an operator whose algebras nothing tells is refused, and after `overflow off` they
# have to be written."
an_operator_whose_algebras_its_call_tells
	right T
	> sat ex h:hemi ex x ex y (h(x:sbf) = y:bv[4] && y != 0)

# README: "A declared type stands for its definition here as well: with `type A = sbf`, `ex
# h:hemi<A,bv[4]>` is `ex h:hemi<sbf,bv[4]>`."
an_operator_from_a_declared_algebra
	right T
	> sat type A = sbf. ex h:hemi<A,bv[4]> h({p}:sbf) = {3}:bv[4]

each_of_two_names_with_its_type_is_an_operator
	right T
	> valid all h:hemi<sbf,sbf>, g:hemi<sbf,sbf> (h(0) = 0 && g(0) = 0)

# README: "Over `bv[n]` the union is the bitwise "or", and `<=` is the order of numbers." 3927:
# "That `a` is a part of `b` is written `a & b' = 0` there." 1 is a part of 3, so its image is a
# part of the image of 3, and no larger number.
the_image_of_a_part_is_no_larger_number
	right T
	> valid all h:hemi<bv[2],bv[2]> h({1}:bv[2]) <= h({3}:bv[2])

# README: "For a specification using it directly, `sat` asks for some operator and `valid` for
# all."
every_constant_hemi_is_zero_at_zero
	right T
	> valid <:r>:hemi<sbf,sbf>(0) = 0

some_constant_hemi_is_one_at_one
	right T
	> sat <:r>:hemi<sbf,sbf>(1) = 1

a_constant_operator_in_a_definition_and_beside_it_on_a_disjoint_argument
	right T
	> J(x:sbf) := <:r>:hemi<sbf,sbf>(x) = x
	> sat J({p}:sbf) && <:r>({p'}:sbf) = {p}:sbf

# README: "An argument can change at every step while the operator stays fixed." 3977: "For
# example, after `J(x:sbf) := <:r>:hemi<sbf,sbf>(x) = 0`, `sat G J(i1[t]:sbf)` gives `T`."
a_fixed_operator_that_is_zero_at_every_input
	right T
	> J(x:sbf) := <:r>:hemi<sbf,sbf>(x) = 0
	> sat G J(i1[t]:sbf)

# README: "The prime in `<:c>(x)'` complements the value of the call for elements, functions and
# operators alike."
the_prime_after_a_call_of_an_operator_complements_its_value
	right T
	> valid <:r>:hemi<sbf,sbf>({p}:sbf)' & <:r>({p}:sbf) = 0

# README: "The value of `hemi(p -> a, q -> b)` at `x` is the union of the `a` and `b` whose block,
# `p` or `q`, meets `x`:"
a_written_hemi_at_an_argument_that_meets_no_block
	right T
	> valid hemi({p}:sbf -> {a}:sbf, {q}:sbf -> {b}:sbf)({p' & q'}:sbf) = 0

a_written_hemi_at_an_argument_that_meets_both_blocks
	right T
	> valid hemi({p}:sbf -> {a}:sbf, {q}:sbf -> {b}:sbf)({p & q}:sbf) = {a | b}:sbf

# README: "In a constant only the letters of the arguments are replaced, and the others stay:
# every `s:gh<bf<sbf>[1->1],bf<sbf>[1->1]>` gives `{x3}` at `{x3}`."
every_gh_keeps_a_constant_function
	right T
	> valid all s:gh<bf<sbf>[1->1],bf<sbf>[1->1]> s({x3}:sbf) = {x3}:sbf

# README: "A `hom` into a finite algebra is accepted with any condition:" 4060: "`sat ex
# h:hom<sbf,bv[1]> all x (h(x) = 0 -> x = 0)` is `F`."
a_hom_into_one_bit_is_zero_at_an_element_or_its_complement
	right T
	> sat ex h:hom<sbf,bv[1]> all x (h(x) = 0 || h(x') = 0)

# README: "Accepted of the others are those where some operators only have to be small, or only to
# be large, as in `all x h(x) <= a`, and two conditions on the hemimorphisms of a quantifier, `all
# x x <= r(x)` and `all x g(x) <= h(x)`,"
a_hemi_below_a_everywhere_is_a_at_p
	right T
	> sat ex h:hemi<sbf,sbf> ((all x h(x) <= {a}:sbf) && h({p}:sbf) = {a}:sbf)

# README: "For a `hom` or `hemi`, `fex x h(x)` is `h(1)` and `fall x h(x)` is 0."
the_join_of_a_hemi_over_its_arguments
	right T
	> valid all h:hemi<sbf,sbf> (fex x h(x)) = h(1)

the_meet_of_a_hom_over_its_arguments
	right T
	> valid all h:hom<sbf,sbf> (fall x h(x)) = 0

# README: "An `xhemi` preserves zero, so the meet is still zero, but its join may exceed `h(1)`,"
the_meet_of_an_xhemi_over_its_arguments
	right T
	> valid all h:xhemi<bv[2],bv[2]> (fall x h(x)) = 0

# README: "* a written `hemi` between different algebras in a term definition or in an argument
# passed across steps." 4096: "Write it where it is applied or define a formula, as in `J(x:bv[2],
# y:sbf) := (y = hemi({#b01}:bv[2] -> {a}:sbf)(x))`."
a_written_hemi_between_algebras_in_a_formula_definition
	right T
	> J(x:bv[2], y:sbf) := (y = hemi({#b01}:bv[2] -> {a}:sbf)(x))
	> valid J({3}:bv[2], {a}:sbf) && J({2}:bv[2], 0)

a_hemi_can_give_a_larger_argument_a_larger_value
	right T
	> sat ex h:hemi<sbf,sbf> (h({p}:sbf) = {q}:sbf && h({p | r}:sbf) = {q | s}:sbf)

# README: "| `min(x, y)` | unsigned minimum of two bitvectors |"
the_least_of_all_ones_and_the_number_one
	right T
	> valid min({255}:bv[8], {1}:bv[8]) = {1}:bv[8]

# README: "| `-x` | the opposite, `0 - x` |"
the_opposite_of_a_word_is_zero_minus_it
	right T
	> valid all x:bv[8] (-x = {0}:bv[8] - x)

# README: "A quantified bitvector variable is eliminated symbolically, at any width, when the
# conditions on it do not compete for its bits." The largest x below c' serves the one inequation.
an_equation_beside_one_inequation_over_a_word
	right T
	> valid all a:bv[8] all c:bv[8] ((ex x:bv[8] ((x & c) = 0 && (x & a) != 0)) <-> a & c' != 0)

two_competing_inequations_over_a_word_need_two_bits_together
	right T
	> valid all a:bv[8] all b:bv[8] ((ex x:bv[8] ((x & a) != 0 && (x' & b) != 0)) <-> (a != 0 && b != 0 && (a | b) & ((a | b) - {1}:bv[8]) != 0))

two_competing_inequations_over_sbf_need_only_two_nonzero_elements
	right T
	> valid all a:sbf all b:sbf ((ex x:sbf ((x & a) != 0 && (x' & b) != 0)) <-> (a != 0 && b != 0))

# Bit 2 of 4 lies above bit 1 of 6: 6 times 6 is 36, which is 4 modulo 16.
a_product_with_six_can_be_four
	right T
	> sat ex x:bv[4] x * {6}:bv[4] = {4}:bv[4]

# README: "A formula takes a bare `300` too, but bits in braces only, `{ #x12c }`."
bits_in_braces_and_a_bare_number_in_a_formula
	right T
	> valid {#x12c}:bv[16] = 300

# README: "`x + 2` adds two and `x + 1` adds `2^n - 1`, so write `x + {1}`, and read a bare `1` in
# a printed formula as "all ones"."
adding_a_bare_1_takes_one_away
	right T
	> valid all x:bv[8] (x + 1:bv[8] = x - {1}:bv[8])

a_cast_without_a_width_takes_the_width_of_the_other_side_below_it
	right T
	> sat ex x:bv[4] ((bv) x = {15}:bv[8])

# README: "`x + 5`, `255:bv[8]` and `10` are `x + {5}`, `{255}:bv[8]` and `{10}`."
a_bare_five_beside_a_sum_is_the_number
	right T
	> valid all x:bv[8] (x + 5 = x + {5}:bv[8])

# README: "`max({200}:bv[8], {100}:bv[8])` is `{200}:bv[8]`, although its bits are the negative
# number -56 in `int[8]`."
the_greater_of_200_and_100_as_bytes
	right T
	> valid max({200}:bv[8], {100}:bv[8]) = {200}:bv[8]

# README: "`int[n]`, for `n` from 1 to 65535, is the type of signed integers of `n` bits in two's
# complement."
a_signed_integer_of_one_bit_is_0_or_minus_1
	right T
	> valid all x:int[1] (x = 0 || x = {-1}:int[1])

# README: "From 2 on it needs no braces, as in `x:int[4] < 7`, and a negative one from `-2` down
# needs none either, but for the least number of the type, `{-8}:int[4]`."
bare_negative_numbers_beside_a_signed_word
	right T
	> sat ex x:int[4] (x < -2 && x > {-5}:int[4])

the_complement_of_zero_is_minus_one
	right T
	> valid {-1}:int[4] = 0'

# README: "| `>>` | copies the top bit in: `x >> k` is `x / 2^k` rounded down |" Down for the
# shift, toward zero for the division.
a_shift_of_minus_one_stays_minus_one
	right T
	> valid {-1}:int[8] >> {3} = {-1}:int[8] && {-1}:int[8] / {8}:int[8] = 0

# README: "| `/`, `%` | rounded toward zero; the remainder has the sign of the dividend |"
a_remainder_by_a_negative_divisor_has_the_sign_of_the_dividend
	right T
	> valid {3}:int[4] % {-2}:int[4] = {1}:int[4]

# README: "In a complement and in the Boolean order the bits count, not the number: the bottom `0`
# and the top, all ones, are 0 and -1, neither the least nor the greatest number."
every_signed_word_is_a_part_of_minus_one
	right T
	> valid all x:int[4] x & {-1}:int[4]' = 0

# README: "**Casts.** A cast gives the value of the target congruent to the number modulo `2^d`,
# `d` the width of the target: bits are dropped, or the source is extended by its own type, a `bv`
# with zeros and an `int` with copies of its top bit."
a_signed_word_cast_to_fewer_unsigned_bits
	right T
	> valid (bv[4]) {-1}:int[8] = {15}:bv[4]

a_signed_and_an_unsigned_word_cast_to_five_bits
	right T
	> valid (int[5]) {-1}:int[4] < (int[5]) {15}:bv[4]

# README: "The amount of a shift of an `int` may have another width than the value (that of a
# `bv[n]` is a `bv[n]` too, a cast changes its width), and counts as the number it is: by the
# width of `x` or more, `x << y` is 0 and `x >> y` is 0 or -1."
a_shift_by_the_width_or_more
	right T
	> valid all x:int[4] all y:bv[8] (y >= {4}:bv[8] -> (x << y = 0 && (x < 0 -> x >> y = {-1}:int[4]) && (x >= 0 -> x >> y = 0)))

# README: "A written amount has no type, so `x:int[4] >> {16}` shifts by 16, which is no number of
# `int[4]`;" 4367: "`{-1}` and `{2}:int[4]` are refused as amounts, and so is a floating-point
# value."
a_written_shift_by_sixteen_of_four_bits
	right T
	> valid all x:int[4] (x < 0 -> x >> {16} = {-1}:int[4])

# README: "Between `bv[n]` and `int[n]` it keeps the bits."
a_cast_of_200_to_a_signed_byte_keeps_the_bits
	right T
	> valid (int[8]) {200}:bv[8] = {-56}:int[8]

a_cast_of_minus_one_to_an_unsigned_byte_keeps_the_bits
	right T
	> valid (bv[8]) {-1}:int[8] = {255}:bv[8]

the_smallest_format_with_three_exponent_bits
	right T
	> valid all x:float[3,3] x = x

# README: "`{#x3fc00000}:f32` gives the bits, here those of 1.5: every pattern can be written so."
the_bits_of_one_and_a_half
	right T
	> valid {#x3fc00000}:f32 = {1.5}:f32

the_largest_f32_is_below_infinity
	right T
	> valid {3.4028235e38}:f32 < {inf}:f32

# README: "**Equality is that of the bits**, as in every Boolean algebra:" 4412: "`{0.0} = {-0.0}`
# is false, and a NaN equals itself."
the_two_zeros_differ_and_nan_equals_itself
	right T
	> valid {0.0}:f32 != {-0.0}:f32 && {nan}:f32 = {nan}:f32

# README: "**The order** `<`, `<=`, `>`, `>=`, with `min`, `max` and intervals, is the total order
# of IEEE 754: the NaNs with the sign bit, `-inf`, the negative numbers, `-0.0`, `0.0`, the
# positive numbers, `inf`, the other NaNs."
infinities_zeros_and_nan_in_order
	right T
	> valid {-inf}:f32 < {-1.0}:f32 && {-1.0}:f32 < {-0.0}:f32 && {-0.0}:f32 < {0.0}:f32 && {inf}:f32 < {nan}:f32

# README: "On numbers it is their order, and `x >= y` is `!(x < y)` for every two values."
at_least_is_not_less_for_every_two_floats
	right T
	> valid all x:float[3,3] all y:float[3,3] (x >= y <-> !(x < y))

# README: "An operation whose result is no number gives the one NaN `{nan}`, on every machine;
# there are no flags and no traps."
infinity_minus_infinity_is_the_one_nan
	right T
	> valid {inf}:f32 - {inf}:f32 = {nan}:f32

# README: "`x / 0` is an infinity or `{nan}`, never an error."
minus_one_divided_by_zero
	right T
	> valid {-1.0}:f32 / {0.0}:f32 = {-inf}:f32

# README: "The directive `rounding even | away | up | down | zero` says how, for what follows it,
# as `overflow` does: to nearest with ties to the even last digit (the default), to nearest with
# ties away from zero, toward `+inf`, toward `-inf`, toward zero." 2^24 + 3 lies between 2^24 + 2
# and 2^24 + 4.
a_sum_rounded_down
	right T
	> rounding down. sat {16777216.0}:f32 + {3.0} = {16777218.0}

a_sum_rounded_up
	right T
	> rounding up. sat {16777216.0}:f32 + {3.0} = {16777220.0}

# README: "An operation keeps the rounding it was written under, also in a definition used
# elsewhere."
a_definition_keeps_the_rounding_it_was_written_under
	right T
	> rounding up. g(x:f32) := x + {1.0}
	> rounding even. sat g({16777216.0}:f32) = {16777218.0}

# README: "`(int[8]) x` and `(bv[8]) x` of a floating-point `x` drop its fraction."
a_cast_to_f32_rounded_up
	right T
	> rounding up. sat (f32) {16777217}:int[32] = {16777218.0}

# README: "Where the type does not hold the number (a NaN, an infinity, 300 in an `int[8]`), the
# cast has no value under `overflow off` and the atom around it is false; under `overflow on` it
# is the nearest number of the type, and 0 for a NaN."
three_hundred_cast_to_eight_signed_bits
	right T
	> valid (int[8]) {300.0}:f32 = {127}:int[8]

nan_cast_to_eight_signed_bits
	right T
	> valid (int[8]) {nan}:f32 = 0

a_negative_float_cast_to_unsigned_bits
	right T
	> valid (bv[8]) {-3.5}:f32 = 0

# README: "A decimal without sign and exponent needs no braces, `1.5:f32` or `x + 0.25`."
a_bare_quarter_beside_a_float_sum
	right T
	> valid all x:f32 (x + 0.25 = x + {0.25}:f32)

# README: "In `int[n]` they are the signed `bvsdiv` and `bvsrem`:" 4492: "`x / 0` is -1 for a
# dividend from 0 up and 1 for a negative one, and `x % 0` is `x`."
a_signed_division_by_zero
	right T
	> valid all x:int[8] ((x >= 0 -> x / 0 = {-1}:int[8]) && (x < 0 -> x / 0 = {1}:int[8]) && x % 0 = x)

# README: "The same rule reaches `x / x` and `0 / x`: both are `{1}` and `0` only for `x != 0`,
# and the maximum at `x = 0`, so the normalizer leaves them unfolded while `x` is symbolic;" 4495:
# "`1 / 0` and `1 % 0` are the all-ones top element again."
a_word_divided_by_itself
	right T
	> valid all x:bv[8] ((x / x = {1}:bv[8] <-> x != 0) && (0 / x = 0 <-> x != 0))

# README: "An operation guarded by a conjunction is silent: the example above gives no warning."
a_division_guarded_by_a_conjunction_is_silent
	right T
	right no overflow:
	> realizable always ((i2[t]:bv[8] != 0 && o1[t]:bv[8] = i1[t]:bv[8] / i2[t]) || (i2[t] = 0 && o1[t] = 0))

# README: "A guard written as an implication is not:" 4537: "`always (i2[t]:bv[24] != { #x000000
# }:bv[24] -> o1[t]:bv[24] = i1[t]:bv[24] / i2[t]:bv[24])` leaves the atom free where the divisor
# is 0, a trace makes it true there, and the warning says that a controller can avoid it."
a_division_guarded_by_an_implication_warns
	right T
	right text overflow: the divisor is 0[^\n]*avoid
	> realizable always (i2[t]:bv[8] != 0 -> o1[t]:bv[8] = i1[t]:bv[8] / i2[t])

# README: "Only operations the check can state outside every binder are examined: an atom that
# reads a variable bound by a quantifier of the specification gives no warning."
a_division_by_a_bound_word_is_silent
	right T
	right no overflow:
	> realizable always ex x:bv[8] o1[t]:bv[8] = i1[t]:bv[8] / x

# README: "A nonzero constant divisor rules out division by zero, but a signed quotient can still
# wrap."
a_signed_division_by_minus_one_warns
	right T
	right text overflow:
	> realizable always o1[t]:int[8] = i1[t]:int[8] / {-1}:int[8]

# README: "`set overflow-warnings off` (`--overflow-warnings false`) turns the warnings off."
no_warning_when_the_warnings_are_off
	right T
	right no overflow:
	> set overflow-warnings off
	> realizable always o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]

# README: "`+`, `-`, `*` and `<<` are modular, with the SMT-LIB semantics of `bvadd`, `bvsub`,
# `bvmul` and `bvshl`: results wrap around at the bit width silently — there is no error, no flag
# and no carry bit."
sums_products_and_differences_wrap
	right T
	> valid {16777215}:bv[24] + {100}:bv[24] = {99}:bv[24] && {3355444}:bv[24] * {5}:bv[24] = {4}:bv[24] && {100}:bv[24] - {1000}:bv[24] = {16776316}:bv[24]

# README: "`overflow on` is the wrap-around arithmetic described above (`{1} + {3} = 0` in
# `bv[2]`)."
one_and_three_wrap_to_zero_in_two_bits
	right T
	> valid {1}:bv[2] + {3}:bv[2] = 0

one_and_three_are_four_in_three_bits_without_overflow
	right T
	> overflow off
	> sat {1}:bv[2] + {3}:bv[2] = {4}:bv[3]

# README: "* in the REPL and in `-e`, it holds from where it stands until the next `overflow`
# directive, on the same line too;"
the_directive_switched_back_on_one_line
	right T
	> overflow off. overflow on. valid {1}:bv[2] + {3}:bv[2] = 0

reset_brings_back_the_wrap
	right T
	> overflow off
	> reset
	> valid {1}:bv[2] + {3}:bv[2] = 0

# README: "* in a tau constant, it can precede a definition or the first statement:" 4670: "`{
# overflow off. all x:bv[8] ((bv[9]) x <= x + x) }:tau`."
a_constant_that_says_its_own_mode_is_every_program
	right T
	> valid { overflow off. all x:bv[8] ((bv[9]) x <= x + x) }:tau = 1

# README: "A definition made under `overflow off` keeps its exact arithmetic when called under
# `overflow on`, and the other way round."
an_exact_definition_called_under_the_wrap
	right T
	> overflow off
	> f(a:bv[8]) := a + a
	> overflow on
	> sat f({200}:bv[8]) = {400}:bv[9]

# 400 modulo 256 is 144.
a_wrapping_definition_called_without_overflow
	right T
	> g(a:bv[8]) := a + a
	> overflow off
	> sat g({200}:bv[8]) = {144}:bv[8]

# README: "| `a * b` | `W(a) + W(b)` |"
a_product_of_two_four_bit_words_has_eight_bits
	right T
	> overflow off
	> sat {15}:bv[4] * {15}:bv[4] = {225}:bv[8]

# README: "| `a << k`, `k` a written constant | `W(a) + k` |"
a_shift_left_by_two_has_two_bits_more
	right T
	> overflow off
	> sat {255}:bv[8] << {2} = {1020}:bv[10]

# README: "| `a >> k`, `k` a written constant | `W(a)` |"
a_shift_right_keeps_its_width
	right T
	> overflow off
	> sat {255}:bv[8] >> {2} = {63}:bv[8]

# README: "| `a / b` | `W(a)` |"
a_quotient_has_the_width_of_the_dividend
	right T
	> overflow off
	> sat {255}:bv[8] / {2}:bv[4] = {127}:bv[8]

# README: "| `a % b` | `W(b)` |"
a_remainder_has_the_width_of_the_divisor
	right T
	> overflow off
	> sat {255}:bv[8] % {16}:bv[5] = {15}:bv[5]

# README: "| `min(a, b)`, `max(a, b)` | `max(W(a), W(b))` |"
a_least_value_has_the_greater_width
	right T
	> overflow off
	> sat min({3}:bv[4], {200}:bv[8]) = {3}:bv[8]

# README: "a sum or a product counts at its own width: `(x:bv[8] + y:bv[8]) & {15}:bv[9]` has 9
# bits, and `(x:bv[8] + y:bv[8]) & z:bv[8]` is refused"
a_sum_and_a_word_of_its_width_in_a_meet
	right T
	> overflow off
	> valid all x:bv[8] all y:bv[8] (((x + y) & {15}:bv[9]) <= {15}:bv[9])

a_cast_without_a_width_narrows_under_the_wrap
	right T
	> sat (bv) {255}:bv[8] = {15}:bv[4]

# README: "When one or more successive right shifts discard every bit of an unsigned word, their
# zero contributes no bits to an enclosing arithmetic operation." The four bits of x are shifted
# out, so the sum has the two bits of 3.
a_word_shifted_out_adds_no_bits
	right T
	> overflow off
	> valid all x:bv[4] ((x >> {4}) + {3}:bv[2] = {3}:bv[2])

# README: "| `a - b`, both `bv` or both `int` | `int[max(W(a), W(b)) + 1]` if either width is
# positive, except that an `int` minus a widthless zero keeps its width."
a_signed_word_minus_a_bare_zero_keeps_its_width
	right T
	> overflow off
	> valid all x:int[8] (x - 0 = x)

# README: "| `-a`; `abs(a)`, `a` an `int` | `int[W(a) + 1]` |"
the_opposite_of_an_unsigned_word_is_signed_and_one_bit_wider
	right T
	> overflow off
	> sat -{200}:bv[8] = {-200}:int[9]

# README: "An operation is as wide inside a difference as it is alone:" 4736: "`0 << {3}` has 3
# bits in `(0 << {3}) - {1}:bv[2]` too, which is an `int[4]`."
a_shifted_zero_inside_a_difference
	right T
	> overflow off
	> sat (0 << {3}) - {1}:bv[2] = {-1}:int[4]

# README: "Write `-100` or `{-100}:int[8]`; for the least value write `{-128}:int[8]`."
a_minus_before_a_bare_hundred
	right T
	> overflow off
	> sat ex x:int[8] x = -100

# README: "Floating-point arithmetic keeps its type, so its operands and its result have one:"
# 4744: "`{1.0}:f16 + {1.0}:f16` is an `f16`, and to compare it with an `int`, or to add one, is a
# type error."
a_float_sum_keeps_its_format_without_overflow
	right T
	> overflow off
	> sat {1.0}:f16 + {1.0}:f16 = {2.0}:f16

# README: "The product in `g(a:bv[4]) := a * a` takes two four-bit operands and returns eight
# bits."
a_product_in_a_definition_returns_eight_bits
	right T
	> overflow off
	> g(a:bv[4]) := a * a
	> sat g({15}:bv[4]) = {225}:bv[8]

# README: "`x:bv[8] - y:bv[8] = z:bv[8]` has the types `int[9]` and `bv[8]`; write `(bv[8]) (x -
# y) = z` to compare modulo `2^8`, or `x - y = (int[9]) z` to compare the numbers;"
a_difference_compared_with_a_cast_word
	right T
	> overflow off
	> valid all x:bv[8] all y:bv[8] ((x - y = (int[9]) {0}:bv[8]) <-> x = y)

a_quotient_by_zero_equals_itself
	right T
	> overflow off
	> sat {5}:bv[8] / {0}:bv[8] = {5}:bv[8] / {0}:bv[8]

# README: "To require output zero in that case, write" 4849: "Replace `o1[t] = 0` with `T` to
# allow any output at zero."
a_controller_told_what_to_do_at_a_zero_divisor
	right T
	> overflow off
	> realizable always (i2[t]:bv[8] = 0 ? o1[t]:bv[8] = 0 : o1[t] = i1[t]:bv[8] / i2[t])

a_controller_allowed_anything_at_a_zero_divisor
	right T
	> overflow off
	> realizable always (i2[t]:bv[8] = 0 ? T : o1[t]:bv[8] = i1[t]:bv[8] / i2[t])

# README: "A nonzero divisor such as `x | {1}:bv[2]` needs no extra case."
a_divisor_that_is_never_zero
	right T
	> overflow off
	> valid all x:bv[2] all y:bv[2] (y / (x | {1}:bv[2]) <= y)

# README: "One that depends on a quotient at zero, such as `{ {5}:bv[3] / 0 = 0 }:tau`, is refused
# where a comparison asks for it, also when it is typed in during a run."
a_constant_that_hangs_on_a_quotient_by_zero_is_refused
	right refused
	> overflow off
	> sat { {5}:bv[3] / 0 = 0 }:tau != 0

# README: "For example, `(fex x:bv[2] (bv[2]) (f16) x) = {3}:bv[2]` holds because all four numbers
# survive the round trip."
a_join_of_round_trips_through_f16
	right T
	> overflow off
	> valid (fex x:bv[2] (bv[2]) (f16) x) = {3}:bv[2]

# README: "**A line of several commands.** Its commands run one by one, as under "Basic REPL
# commands": each is typed in the mode and the state the commands before it left, after an
# `overflow on|off` or a `reset` among them as after any other command."
two_sums_on_one_line_under_two_modes
	right T
	right no %[0-9]+: F
	> overflow off. sat {1}:bv[2] + {3}:bv[2] = {4}:bv[3]. overflow on. sat {1}:bv[2] + {3}:bv[2] = 0

# README: "A command refused when it is typed or run, or one that names a history entry that does
# not exist, does not stop the commands after it, unless `--error-quits` is set."
a_refused_command_does_not_stop_the_line
	right text %[0-9]+: T
	> sat x:bv[2] = 0. sat {1}:bv[2] = {1}:bv[2]

# README: "A line that does not parse runs none of its commands."
a_line_that_does_not_parse_runs_nothing
	right refused
	right no %[0-9]+: T
	> sat {1}:bv[2] = {1}:bv[2]. sat ((

# README: "Where no width is supplied, as in `x + (0 / y)`, Tau reserves the width of `y` for the
# quotient and allows for a carry in the sum." The sum then has nine bits, the width of the other
# side. The program gives the sum 8 bits: it allows for no carry, so the program is wrong.
a_sum_with_a_quotient_of_zero_has_a_carry_bit
	open
	right T
	> overflow off
	> sat ex x:bv[8] ex y:bv[8] (x + (0 / y) = (bv[9]) x)

# README: "The mode is about `bv[n]`: the arithmetic of `int[n]` stays modular under it, and is
# exact under `overflow off`."
a_signed_sum_wraps_with_widening
	right T
	> set bv-widening on
	> valid {127}:int[8] + {1}:int[8] = {-128}:int[8]

# README: "The only place a result is ever cut back down is an equality or a disequality with
# exactly one bare variable/stream side (an "assignment"): there, the *other* side is computed at
# `W` and then cast down, truncating, to the variable's own declared width — so `o1[t] = i1[t] +
# i2[t]` still stores the same wrapped sum as in the default mode, while `o1[t] = min(i1[t] +
# i2[t], K)` lets `min` see the exact, unwrapped sum before it clamps." 4959: "A side that the
# laws of the algebra make a bare variable when the formula is read is one too:" 4959: "`y | y`,
# `y''`, `y & 1`, `min(y, y)` and `y << 0` are `y`, so `x * {2} = (y | y)` is cut as `x * {2} = y`
# is, while `y + {0}` and `y * {1}` are a sum and a product, compared exactly."
twice_128_is_cut_into_y_or_y
	right T
	> set bv-widening on
	> sat ex x:bv[8] ex y:bv[8] (x * {2} = (y | y) && x = {128}:bv[8] && y = 0)

# README: "A quotient by 0 is the largest value of its dividend's width rather than all ones of
# `W`, so `x:bv[3] / y` is 7 for `y = 0` in every atom, as `x / {0}:bv[3]` is, and the `+` in `(x
# / y) + {1}` never wraps."
a_quotient_by_zero_plus_one_does_not_wrap_with_widening
	right T
	> set bv-widening on
	> valid all x:bv[3] ((x / {0}:bv[3]) + {1}:bv[3] > {7}:bv[3])

an_exact_product_of_constants_cut_into_a_word
	right T
	> set bv-widening on
	> sat ex x:bv[8] (x = {16}:bv[8] * {16}:bv[8] && x = 0)

a_difference_of_constants_wraps_at_eight_bits_without_widening
	right T
	> sat ({200}:bv[8] + {0}:bv[8]) - {201}:bv[8] = {255}:bv[8]

a_product_in_a_definition_wraps_without_widening
	right T
	> fn(a:bv[8]) := a * a
	> sat ex x:bv[8] (x = {16}:bv[8] && fn(x) <= {200}:bv[8])

# README: "* Subtraction still wraps on underflow:" 5162: "`-`'s needed width never grows on its
# own (`max(width(a), width(b))`), so an underflowing subtraction still wraps, just at `W` rather
# than at the base width when it sits above an already-widened operand."
a_difference_below_zero_wraps_with_widening
	right T
	> set bv-widening on
	> valid all x:bv[8] all y:bv[8] (x < y -> x - y > x)

# README: "* A variable-amount left shift is the one operation the mode cannot bound: accounting
# for every possible shift amount could need up to `w + 2^{w_v} - 1` bits, so `a << v` for a
# variable `v` still executes at `W` and can still wrap there."
a_shift_by_a_word_wraps_with_widening
	right T
	> set bv-widening on
	> sat ex x:bv[4] ex v:bv[4] (x << v = 0 && x = {1}:bv[4] && v = {4}:bv[4])

# README: "A shift by a written amount is not held to the cap when no side of its atom depends on
# the width it runs at (no `-`, `/`, complement or shift by a variable outside a cast): the amount
# moves down to a gap past every other bit of the atom, which keeps what the atom says, so with
# `bv-widening` on `sat ex x x:bv[64] << {18446744073709551615}:bv[64] != 0` is `T` (off, the
# shift wraps at 64 bits and it is `F`)."
a_shift_by_the_greatest_64_bit_amount_with_widening
	right T
	> set bv-widening on
	> sat ex x x:bv[64] << {18446744073709551615}:bv[64] != 0

a_sum_above_the_greatest_byte_with_widening
	right T
	> set bv-widening on
	> sat ex x:bv[8] ex y:bv[8] (x + y > {255}:bv[8])

# README: "Inputs are universally quantified, so a constraint on an input that only holds without
# wrap-around is rejected in the default mode and accepted with the mode on:"
twice_an_input_is_not_below_it_with_widening
	right T
	> set bv-widening on
	> sat always (o1[t]:bv[8] = { 1 }:bv[8] && i1[t]:bv[8] * { 2 }:bv[8] >= i1[t]:bv[8])

a_complement_of_a_product_without_widening
	right T
	> sat ex x ((x:bv[8] * { 255 }:bv[8])' <= { 200 }:bv[8])

# README: "A cast is always a boundary for this pass: whatever it wraps is left untouched — it
# computes exactly as it does in the default mode, at its own widths — and its result enters the
# surrounding widened computation at the cast's declared width, recovering its default-mode
# meaning even with the mode switched on — e.g. adding the cast to the query above, `sat ex x
# ((bv[8]) (x:bv[8] * { 255 }:bv[8])' <= { 200 }:bv[8]).`, answers `T` again with `--bv-widening`
# still on."
a_cast_complement_of_a_product_with_widening
	right T
	> set bv-widening on
	> sat ex x ((bv[8]) (x:bv[8] * { 255 }:bv[8])' <= { 200 }:bv[8])

# README: "The cap is the widest bitvector type, `bv[65535]`; the option `bv-max-width`, which
# used to lower it (1024 by default), is retired and has no effect."
a_lowered_width_option_has_no_effect
	right T
	> set bv-widening on
	> set bv-max-width 8
	> sat ex x:bv[8] ex y:bv[8] (x * y > {255}:bv[8])

# README: "A signed value cast to `bv[n]` is a value of `bv[n]` like any other, and what is
# computed with it there is exact."
a_cast_signed_value_plus_one_is_exact_with_widening
	right T
	> set bv-widening on
	> valid all x:int[8] ((bv[8]) x + {1}:bv[8] > (bv[8]) x)

# README: "A constant-amount shift, `a << k`, is fully accounted for and exact."
a_constant_shift_past_the_byte_is_exact_with_widening
	right T
	> set bv-widening on
	> sat ex x:bv[8] (x << {4}:bv[8] > {255}:bv[8])

the_minus_of_one_term_binds_less_strongly_than_the_prime
	right T
	> valid all x:bv[8] (-x' = -(x'))

# README: "Operators of one level chain left to right, so `a + b - c` parses as `(a + b) - c` and
# `a * b / c` as `(a * b) / c`."
a_difference_then_a_sum_from_the_left
	right T
	> valid {1}:bv[8] - {2}:bv[8] + {3}:bv[8] = {2}:bv[8]

a_product_then_a_quotient_from_the_left
	right T
	> valid {7}:bv[8] * {3}:bv[8] / {2}:bv[8] = {10}:bv[8]

a_remainder_then_a_product_from_the_left
	right T
	> valid {7}:bv[8] % {4}:bv[8] * {3}:bv[8] = {9}:bv[8]

# README: "' > { (bv[n]), - } > & > ^ > | > !& > !^ > !| > { %, *, / } > { -, + } > { <<, >> } >
# fex > fall" An or binds more strongly than a product: 2 * (1 | 2).
an_or_binds_more_strongly_than_a_product
	right T
	> valid {2}:bv[8] * {1}:bv[8] | {2}:bv[8] = {6}:bv[8]

# (1 | 2) !& 1 is 3 !& 1, the complement of 1.
a_nand_binds_less_strongly_than_an_or
	right T
	> valid {1}:bv[2] | {2}:bv[2] !& {1}:bv[2] = {2}:bv[2]

# 1 << (1 + 1).
a_sum_binds_more_strongly_than_a_shift
	right T
	> valid {1}:bv[8] << {1}:bv[8] + {1}:bv[8] = {4}:bv[8]

a_cast_binds_more_strongly_than_a_sum
	right T
	> valid (bv[8]) {15}:bv[4] + {1}:bv[8] = {16}:bv[8]

# README: "`(bv[n])` stands for every cast, `(int[n])` and `(f32)` too."
a_signed_cast_binds_more_strongly_than_a_sum
	right T
	> valid (int[8]) {7}:int[4] + {1}:int[8] = {8}:int[8]

a_float_cast_binds_more_strongly_than_a_product
	right T
	> valid (f32) {3}:int[8] * {0.5}:f32 = {1.5}:f32

a_signed_cast_binds_more_strongly_than_an_and
	right T
	> valid (int[8]) {-1}:int[4] & {15}:int[8] = {15}:int[8]

# README: "where `name` is the name of the function or predicate (it has to be a sequence of
# letters, digits and `_`, starting with a letter)". Digits and `_` after the first letter make a
# name.
name_of_a_predicate_may_hold_digits_and_underscores
	right T
	> a_1_b2(x:sbf) := x = 0
	> valid a_1_b2(0)

offset_just_above_the_largest_number_is_out_of_range
	right refused
	right text numeric literal is out of range
	> sat always o1[t-1073741824]:sbf = 0

# README: "An argument written as a bare `0` or `1` has the type of the parameter it is passed to,
# as an untyped constant in an atomic formula has the type of the atom." In `bv[8]` a bare `1` is
# the top, all bits set, 255.
bare_one_passed_to_a_bitvector_parameter_is_its_top
	right T
	> top8(a:bv[8]) := a = {255}:bv[8]
	> valid top8(1)

# README: "A parameter that stands only in the brackets of stream reads and time constraints is a
# time, and the call gives it the time variable". Here it stands in two reads, of an input and of
# an output: the output copies the input, and cannot also be 0 at step 0 whatever the input is.
time_parameter_in_two_reads_ties_them_at_one_step
	right T
	> cp(n) := o1[n]:sbf = i1[n]:sbf
	> sat always cp(t)

# README: "A command that decides or runs a sentence refuses such a free `t`, also where the
# definition does not read what the call gives it."
free_typed_t_is_refused_where_the_call_drops_it
	right refused
	> ign(x:sbf) := T
	> sat t:sbf = 0 && always ign(t)

free_typed_t_is_refused_by_run_too
	right refused
	> ign(x:sbf) := T
	> run 1 step t:sbf = 0 && always (ign(t) && o1[t]:sbf = 0)

# README: "A later definition of a head there replaces an earlier one, and two heads that differ
# only in the names of their parameters are one head." Inside one specification.
later_definition_in_a_specification_replaces_the_earlier
	right T
	> sat q(x) := x = 0. q(x) := x = 1. q(1).

heads_with_other_parameter_names_are_one_head
	right T
	> sat q(x) := x = 0. q(y) := y = 1. q(1).

# README: "A specification's own definition of a head is nearer to its calls than a definition of
# the same head given in the REPL session". Also when it names its parameter otherwise.
own_definition_with_another_parameter_name_is_nearer
	right T
	> w(x) := x = 1
	> sat w(y) := y = 0. w(0).

# README: "Equal means equal in value and not in text: `h(a & b, b & a)` takes `h(x, x)`, and
# `h(a, a')`, whose arguments differ whatever `a` is, the catch-all."
equal_in_value_takes_the_repeated_head
	right T
	> h(x, x) := T
	> h(x, y) := F
	> valid all a:sbf all b:sbf h(a | (b & a), a)

different_whatever_the_value_takes_the_catch_all
	right T
	> h(x, x) := T
	> h(x, y) := F
	> valid all a:sbf !h(a ^ 1, a)

# README: "A call is short for its body, so the calls in the arguments are written out first". Two
# calls deep.
calls_in_arguments_are_written_out_two_deep
	right T
	> h(x, x) := T
	> h(x, y) := F
	> f(z) := z'
	> valid h(f(f(1)), 1)

# README: "Outside the calculation of a fixed point, a call whose arguments there are equal for
# some values of what they read and different for others is refused." One argument a constant, the
# other a bound variable.
call_equal_for_one_value_only_is_refused
	right refused
	> h(x, x) := T
	> h(x, y) := F
	> sat ex a:sbf h(a, 0)

# README: "So is ... a call of another definition that hands such arguments on (`q(z)` under `q(x)
# := h(x, 0)`, ...)."
call_that_hands_on_an_argument_equal_for_some_values_is_refused
	right refused
	> h(x, x) := T
	> h(x, y) := F
	> q(x) := h(x, 0)
	> sat ex z:sbf q(z)

# README: "`q(x) := h(x, x)` hands on equal ones". Equal in value through two arguments of the
# caller.
call_that_hands_on_arguments_equal_in_value
	right T
	> h(x, x) := T
	> h(x, y) := F
	> q(x, y) := h(x & y, y & x)
	> valid all a:sbf all b:sbf q(a, b)

# README: "the more specific of two matching heads applies, whatever the order of the
# definitions". The catch-all first.
repeated_head_applies_when_defined_after_the_catch_all
	right T
	> g(x, y) := F
	> g(x, x) := T
	> valid g(0, 0)

# README: "In general the head with fewer index variables applies (`f[n,n](x)` before
# `f[n,m](x)`), then the head that repeats more parameters, and on a tie the one defined first."
fewer_index_variables_apply_whatever_the_order
	right T
	> f[n,m](x) := F
	> f[n,n](x) := T
	> valid f[2,2](0)

more_index_variables_apply_where_the_indices_differ
	right F
	> f[n,m](x) := F
	> f[n,n](x) := T
	> valid f[2,3](0)

tie_of_repeated_parameters_goes_to_the_first_defined
	right T
	> k(x, x, y) := T
	> k(x, y, y) := F
	> valid k(0, 0, 0)

tie_of_repeated_parameters_goes_to_the_first_defined_other_order
	right F
	> k(x, y, y) := F
	> k(x, x, y) := T
	> valid k(0, 0, 0)

# README: "A call that falls away while the text is read gives no error." The same both sides,
# under sat and ex.
call_that_falls_away_gives_no_error_under_ex
	right T
	> sat ex x:sbf (p(x) <-> p(x))

# README: "A function given its own type, as in `g:bf<sbf>[1->1](b)`, is already a variable."
# Bound by ex, the complement is such a function.
function_with_its_own_type_is_a_variable
	right T
	> valid ex g:bf<sbf>[1->1] all b:sbf g(b) = b'

# README: "For example, `qelim ex b:sbf g(b) = a` says that `a` lies between the meet and the join
# of `g(0)` and `g(1)`." Asked of every such function and `a`.
image_of_a_function_lies_between_meet_and_join
	right T
	> valid all g:bf<sbf>[1->1] all a:sbf ((ex b:sbf g(b) = a) <-> (g(0) & g(1) <= a && a <= g(0) | g(1)))

# README: "Together with the initial condition `rotate[0](x,y,z)`, `rotate[k](x,y,z)` can be
# calculated for any positive number `k`, and essentially rotates the arguments counterclockwise
# until reaching `rotate[0](...)`." Four rotations are one.
four_rotations_of_three_arguments_are_one
	right T
	> rotate[0](x,y,z) : sbf := x & y | z
	> rotate[n](x,y,z) : sbf := rotate[n-1](y,z,x)
	> valid all a:sbf all b:sbf all c:sbf rotate[4](a,b,c) = (b & c | a)

# README: "As a result, calling `h[3](w,x,y,z)` checks that each of the arguments `w, x, y, z`,
# read as a set of programs, has a program that keeps `o1` at 0." The first argument too, which
# `f[0]` reads last.
recurrence_of_predicates_checks_the_first_argument_last
	right F
	> f[0](w,x,y,z) := x & { G o1[t]:sbf = 0 }:tau != 0
	> f[n](w,x,y,z) := f[n-1](x,y,z,w)
	> h[0](w,x,y,z) := f[0](w,x,y,z)
	> h[n](w,x,y,z) := h[n-1](w,x,y,z) && f[n](w,x,y,z)
	> sat h[3]({ G o1[t]:sbf = 1 }:tau, {T}:tau, {T}:tau, {T}:tau)

# Two rounds less leave the first argument unread.
recurrence_of_predicates_leaves_the_first_argument_before_its_round
	right T
	> f[0](w,x,y,z) := x & { G o1[t]:sbf = 0 }:tau != 0
	> f[n](w,x,y,z) := f[n-1](x,y,z,w)
	> h[0](w,x,y,z) := f[0](w,x,y,z)
	> h[n](w,x,y,z) := h[n-1](w,x,y,z) && f[n](w,x,y,z)
	> sat h[2]({ G o1[t]:sbf = 1 }:tau, {T}:tau, {T}:tau, {T}:tau)

# README: "A rule may call any index, of its own relation or of another, a later one too". A fixed
# index calls a later fixed one of its own relation.
fixed_index_calls_a_later_index_of_its_own_relation
	right T
	> r[0](x:sbf) := r[5](x)
	> r[n](x:sbf) := x = 0
	> valid all x:sbf (r[0](x) <-> x = 0)

trigger_in_a_fixed_indexed_rule_is_refused
	right refused
	> r[0](x:sbf) := (o1[t]:sbf = x) T (o2[t]:sbf = 0)
	> sat G r[0](0)

historically_in_an_indexed_rule_is_refused
	right refused
	> r[n](x:sbf) := H (o1[t]:sbf = x)
	> sat G r[2](0)

# README: "The restriction follows calls through definitions."
once_reached_through_a_definition_in_an_indexed_rule_is_refused
	right refused
	> aux(x:sbf) := O (o1[t]:sbf = x)
	> r[n](x:sbf) := aux(x)
	> sat G r[2](0)

# README: "If adding or replacing a definition would introduce an operator into an existing
# recurrence, that statement is refused and the previous definitions stay in force." With the
# older aux, o1 is 0 at every step; with the refused one it would only once have been 0. The
# refusal before it prints an error, so the answer is asked as text.
refused_replacement_leaves_the_older_definition_in_force
	right text %[0-9]+: F
	> aux(x:sbf) := o1[t]:sbf = x
	> r[0](x:sbf) := aux(x)
	> r[n](x:sbf) := r[n-1](x)
	> aux(x:sbf) := O (o1[t]:sbf = x)
	> sat G r[3](0) && o1[1]:sbf = 1

# README: "Stream reads such as `o1[t]`, ... and conditions such as `[t > 0]` are allowed. A
# program inside braces, as in `x = { G (o1[t]:sbf = 1) }:tau`, is a value. Its operators belong
# to that program."
program_in_braces_with_an_operator_in_an_indexed_rule
	right T
	> r[0](x:tau) := x = { G (o1[t]:sbf = 1) }:tau
	> r[n](x:tau) := r[n-1](x)
	> sat r[2]({ G (o1[t]:sbf = 1) }:tau)

time_condition_in_an_indexed_rule
	right T
	> r[n](x:sbf) := [t > 0] -> o1[t]:sbf = x
	> sat G r[1](0) && o1[0]:sbf = 1

# README: "A rule may call its own index with different arguments. With `f[n](x:bv[8]) := x = {0}
# || f[n](x - {1})`, both `n f[5]({3}:bv[8])` and `n f({3}:bv[8])` give `T`." Asked by sat.
own_index_with_other_arguments_under_sat
	right T
	> f[n](x:bv[8]) := x = {0} || f[n](x - {1})
	> sat f[5]({3}:bv[8])

# README: "A definition without an index can have the name and the number of arguments of a
# recurrence. The one stated later then has the calls without an index: `h(x) := ...` after
# `h[0](x)` and `h[n](x)` takes them from the recurrence, which keeps the calls with an index".
definition_without_an_index_after_a_recurrence_takes_the_bare_calls
	right T
	> h[0](x:sbf) := x = 0
	> h[n](x:sbf) := h[n-1](x)
	> h(x:sbf) := x = 1
	> valid h(1)

# README: "The loop begins at the first step from which the values go round for ever." Steps T, T,
# F, T, F, ...: two equal steps at the start are no fixed point, and the loop T, F goes round from
# step 1.
two_equal_first_steps_are_no_fixed_point
	right F
	> g[0](x:sbf) := T
	> g[1](x:sbf) := T
	> g[n](x:sbf) := !g[n-1](x)
	> normalize g(x:sbf)

loop_after_two_equal_first_steps_ends_with_false
	right F
	> g[0](x:sbf) := T
	> g[1](x:sbf) := T
	> g[n](x:sbf) := !g[n-1](x)
	> normalize g(x:sbf) fallback last

loop_after_two_equal_first_steps_begins_with_true
	right T
	> g[0](x:sbf) := T
	> g[1](x:sbf) := T
	> g[n](x:sbf) := !g[n-1](x)
	> normalize g(x:sbf) fallback first

# README: "A fallback belongs to its call wherever the call stands, also when the call is the
# whole body of a definition, as in `q() := p() fallback T`." Asked by valid of the call alone.
fallback_in_the_body_of_a_definition_is_kept_by_valid
	right T
	> p[0]() := T
	> p[n]() := !p[n-1]()
	> q() := p() fallback T
	> valid q()

# README: "If no `fallback` clause is given, the default is `0` for functions and `F` for
# predicates." A function whose rounds alternate between x and x'.
loop_of_a_function_takes_the_default_zero
	right T
	> r[0](x:sbf):sbf := x
	> r[n](x:sbf):sbf := r[n-1](x)'
	> valid all a:sbf r(a):sbf = 0

# README: "If the requested relation stays the same throughout the repeat, it is the answer, even
# if a relation it calls keeps changing."
relation_that_stays_the_same_beside_a_looping_one_is_the_answer
	right T
	> k[0](x:sbf) := T
	> k[n](x:sbf) := !k[n-1](x)
	> m[0](x:sbf) := T
	> m[n](x:sbf) := k[n](x) || !k[n](x)
	> normalize m(x:sbf)

# README: "Tau refuses it where the choice changes its truth on some trace, as outside a
# recurrence ... So are two bases that hold the same comparison, one each, since these can differ
# at step 0." Two bases read o1 before step 0, and the rule between them only steps over one:
# where they differ the rounds go round, where they agree they rest.
two_bases_with_one_missing_read_each_are_refused
	right refused
	> p[0]() := o1[t-1]:sbf = 0
	> p[1]() := o1[t-1]:sbf = 0
	> p[n]() := p[n-2]()
	> sat G p()

parameter_on_the_tau_type_is_refused
	right refused
	right text The parameter is not one the type takes
	> sat ex x:tau[1] x = 0

# README: "The prefix `#x` is written in lower case. The prefixes `0x`/`0X` and `0b`/`0B` are read
# like `#x` and `#b`". Upper-case prefixes with upper-case digits.
upper_case_hex_prefix_and_digits_are_read
	right T
	> valid {0X1F}:bv[8] = {31}:bv[8]

upper_case_binary_prefix_is_read
	right T
	> valid {0B101}:bv[8] = {5}:bv[8]

# README: "A negative position, `o1[-1]`, is refused outside an update and the text of a `:tau`
# constant". Inside a definition.
negative_position_in_a_definition_is_refused
	right refused
	> p() := o1[-1]:sbf = 0
	> sat p()

# README: "A `*` after a fixed position or a shifted index (`o1[3*]`, `o1[t+1*]`, `o1[t-1*]`, not
# `o1[t*]`) marks a weak read."
star_on_the_current_step_is_refused
	right refused
	> sat G o1[t*]:sbf = 0

# README: "On infinite traces a read ahead or at a fixed step has a value, starred or not."
starred_fixed_step_has_a_value_on_infinite_traces
	right F
	> sat G (o1[t]:sbf = 0) && o1[3*]:sbf = 1

# README: "A starred read before the current step (`o1[t-k*]`) makes its comparison true at the
# steps `t < k`, where the step it reads does not exist". Two steps back leaves two steps free,
# and then binds.
two_steps_back_starred_leaves_the_first_two_steps_free
	right T
	> sat G (o1[t]:sbf = o1[t-2*]) && o1[0]:sbf = 0 && o1[1]:sbf = 1

two_steps_back_starred_binds_the_third_step
	right F
	> sat G (o1[t]:sbf = o1[t-2*]) && o1[0]:sbf = 0 && o1[2]:sbf = 1

# README: "`!=` is the negation of `=`, so `o1[t] != o1[t-1*]` is false at step 0 ... On a total
# order such as `bv` or `qlt`, `<=` and `>=` negate `>` and `<`."
starred_unequal_two_steps_back_is_false_at_the_start
	right F
	> sat G (o1[t]:sbf != o1[t-2*])

starred_at_most_on_bitvectors_is_false_at_step_zero
	right F
	> sat G (o1[t]:bv[8] <= o1[t-1*])

# README: "Elsewhere over infinite traces (a `{ }` constant, a specification with semantic
# operators, a definition or a formula stored in the history), `o1[t-k*]` requires a plain read at
# least `k` steps back in the same comparison. ... Any other starred lookback is refused there,
# and so is a starred negative position outside an update."
starred_lookback_alone_in_a_definition_is_refused
	right refused
	> p() := o1[t]:sbf = o1[t-1*]
	> sat G p()

starred_lookback_alone_in_a_constant_is_refused
	right refused
	> sat { G (o1[t]:sbf = o1[t-1*]) }:tau != 0

starred_negative_position_is_refused
	right refused
	> sat o1[-1*]:sbf = 0

# README: "a name starting with a lower-case `i` (or the special name `this`) is an input, and a
# name starting with a lower-case `o` (or the special name `u`) is an output." Longer names.
longer_name_beginning_with_o_is_an_output
	right T
	> sat G out_2[t]:sbf = 0

# README: "In the REPL a type given by a declaration of the stream, or by a definition that reads
# it, lasts until `reset`". By a definition that reads it, and gone after reset.
type_given_by_a_definition_that_reads_the_stream_lasts
	right refused
	> p() := o1[t]:sbf = 0
	> sat always o1[t]:tau = 0

type_given_by_a_declaration_is_gone_after_reset
	right T
	> o1 : sbf := out console
	> reset
	> sat always o1[t]:tau = 0

# README: "A type that a command finds lasts for the commands of its line only: after `sat always
# o1[t]:sbf = 0`, a line `sat always o1[t] = 0` reads `o1` as a `tau` stream." On the next line o1
# takes a value of type tau.
type_found_by_a_command_is_gone_on_the_next_line
	right T
	> sat always o1[t]:sbf = 0
	> sat always o1[t] = { G o2[t]:sbf = 0 }:tau

long_name_with_digits_and_underscores_is_a_variable_without_charvar
	right T
	> set charvar off
	> valid all a_1b:sbf all a_1c:sbf (a_1b = a_1c || a_1b != a_1c)

# README: "The constants of type `sbf` are read the same way: with `charvar` enabled `{ trade
# }:sbf` is the product `t & r & a & d & e`, the same element as `{ rated }:sbf`, and Tau warns
# about a word of four letters or more there." A letter written twice is the same factor.
letters_written_twice_in_an_sbf_constant_are_one_factor
	right T
	> valid {abba}:sbf = {ab}:sbf

# README: "A name that a quantifier of the text binds is that variable everywhere in it: `ex G1 G1
# = 0`". With H, where the rest would also read as `H (1 = 0)`.
bound_name_beginning_with_h_is_the_variable
	right T
	> sat ex H1:sbf H1 = 0

existential_inside_always_is_a_value_for_each_step
	right T
	> sat always (ex x o1[t]:sbf = x) && o1[0]:sbf = 0 && o1[1]:sbf = 1

free_variable_in_a_tau_constant_counts
	right refused
	> sat { z:sbf = z }:tau != 0

constants_with_the_same_name_after_the_colon_are_two
	right T
	> sat <foo:c>:sbf = 0 && <:c>:sbf = 1

# README: "No single choice makes the same constant both 0 and 1. Taking the two complementary
# cases covers every choice, so `valid { <:c>:sbf = 0 }:tau | { <:c>:sbf != 0 }:tau = 1` gives T."
# 0 and 1 are not complementary in `sbf`: a program may choose a value strictly between them,
# which neither block holds.
zero_and_one_of_an_atomless_constant_do_not_cover_every_choice
	right F
	> valid { <:c>:sbf = 0 }:tau | { <:c>:sbf = 1 }:tau = 1

# README: "At one depth, a type supplied by one block also types the same name in another block.
# ... The declaration can come from a later block ... Two types for one symbol are an error." The
# type comes from the later block: the two blocks then have no member in common.
type_of_a_constant_comes_from_a_later_block
	right T
	> valid ({ <:c> = 0 }:tau & { <:c>:bv[1] = 1 }:tau) = 0

two_types_for_one_constant_in_two_blocks_are_an_error
	right refused
	> sat { <:c>:bv[1] = 0 }:tau != 0 && { <:c> = {2}:bv[2] }:tau != 0

# README: "A formula that reads no stream, no time point and no definition, only constants, has
# one value at every step: `U`, `R`, `S` and `T` of such operands are their right operand ..., and
# `φ W ψ` is `φ || ψ`."
since_of_constant_operands_is_its_right_operand
	right F
	> sat ((<:c>:sbf = 0) S (<:c>:sbf = 1)) && <:c>:sbf = 0

weak_until_of_constant_operands_holds_with_its_left_operand
	right T
	> sat ((<:c>:sbf = 0) W (<:c>:sbf = 1)) && <:c>:sbf = 0

# README: "A `tau` value on a stream keeps its constants, including when a definition supplies the
# value or the run prints it. ... There is no assignment to `<:c>` in the run."
value_from_a_definition_keeps_its_constant_in_a_run
	right text o2\[0\][^\n]*<:c>
	right no <:c>[^\n]*:=
	> v():tau := { G (o3[t]:sbf = <:c>:sbf) }:tau
	> run 1 step G (o2[t]:tau = v())

# README: "Revision takes the specification in `u[t]` to depth zero, where its `<:c>` now has the
# type and value of the running program's `<:c>`." A value that is not the one a new constant
# would take.
applied_update_takes_the_value_of_the_running_constant
	needs ltlsynt
	right o2 x a a
	> run 3 steps <:c>:sbf = {a}:sbf && G (o1[t]:sbf = <:c>:sbf) && G (u[t] = { G (o2[t]:sbf = <:c>:sbf) }:tau)

# README: "`qint`: ... accepts both rational (`1/4`) and decimal (`0.25`) endpoint constants".
# Both in one interval.
interval_with_a_rational_and_a_decimal_endpoint
	right T
	> valid {[1/4,0.5)}:qint = {[0.25,1/2)}:qint

# README: "Variables bound by `ex` and `all`, and the unknowns of `solve`, can also be Boolean
# functions over one of the Boolean algebras among these, with a type such as `bf<bv[8]>[2->1]` or
# `sbf[2]`".
function_of_type_sbf_of_two_places_is_bound_by_ex
	right T
	> valid ex f:sbf[2] all x:sbf all y:sbf f(x, y) = x & y'

# In two commands: the first is answered, the second is not.
two_calls_at_two_types_in_two_commands_refuse_the_second
	right text %[0-9]+: T
	right no %[0-9]+: [TF].*%[0-9]+: [TF]
	right no terminate called|Assertion
	> foo(x, y) := x
	> valid all a:sbf foo(a, 0) = a
	> valid all b:bv[4] foo(b, 0) = b

# README: "A definition that is written anew starts without one, and a command that is refused
# gives none."
definition_written_anew_starts_without_a_type
	right T
	> p(x) := x = 0
	> valid all a:sbf p(a) || !p(a)
	> p(x) := x = 0
	> valid all b:bv[4] p(b) || !p(b)

refused_command_gives_a_definition_no_type
	right text %[0-9]+: T
	> p(x) := x = 0
	> valid all a:sbf p(a) && undefined_q(a)
	> valid all b:bv[4] p(b) || !p(b)

# README: "A rule of a recurrence that is written anew beside another one, as `w[n]` beside
# `w[0]`, takes the type that `w` has."
rule_written_anew_beside_a_typed_one_takes_its_type
	right text %[0-9]+: T
	right no %[0-9]+: [TF].*%[0-9]+: [TF]
	right no terminate called|Assertion
	> w[0](x) := x = 0
	> valid all a:sbf w[0](a) || !w[0](a)
	> w[n](x) := w[n-1](x)
	> sat ex b:bv[4] w[1](b)

# README: "A variable passed as an argument needs its own type or one from its context." The
# context is a later conjunct.
argument_takes_its_type_from_a_later_conjunct
	right T
	> p(x:sbf) := x = 0
	> sat ex a (p(a) && a = {x}:sbf & {x}:sbf')

# README: "{ always i1[t]:bv[1] = 0 }:tau' # every program: none keeps an input at 0". The same
# for an input of type sbf.
no_program_keeps_an_sbf_input_at_zero
	right T
	> valid { always i1[t]:sbf = 0 }:tau = 0

# README: "A number, and a quotient of two, needs no braces: `x:qlt < 1/2`, `x = 5` and `x =
# 0.45`, and here `0` and `1` are the rationals 0 and 1." 1 is no top: a rational lies above it.
one_in_a_qlt_term_is_the_rational_one
	right T
	> sat ex x:qlt x > 1

decimal_and_quotient_without_braces_are_rationals
	right T
	> valid all x:qlt (x = 0.45 -> x > 2/5 && x < 1/2)

# README: "A quantifier over a `qlt` variable is decided by cells: the constants cut the rationals
# into the constants themselves, the open gaps between them and the two rays beyond them". A gap
# holds more than one point.
open_gap_between_two_constants_holds_more_than_its_middle
	right T
	> sat ex x:qlt ({3}:qlt < x && x < {5}:qlt && x != {4}:qlt)

# README: "`qlt-cells-budget` and `qlt-cells-max-params` are retired: they stay settable, so
# scripts that set them still run, but change nothing."
retired_cells_budget_changes_no_answer
	right T
	> set qlt-cells-budget 1
	> valid all x:qlt all y:qlt all z:qlt (x < y && y < z -> x < z)

# README: "two names may be the same rational".
two_named_points_may_be_the_same_rational
	right T
	> sat {c}:qlt = {d}:qlt

# README: "{ "say ""no""" }:str # a quote inside is written twice: say "no"" README 6623: "{
# "C:\new }" }:str # every other character is itself, a backslash and a brace too" README 6624: "{
# #x00ff }:str # any bytes, two hexadecimal digits each". The same strings by their bytes.
doubled_quote_in_a_string_is_the_bytes_of_one_quote
	right T
	> valid { "say ""no""" }:str = { #x73617920226e6f22 }:str

backslash_and_brace_in_a_string_are_themselves
	right T
	> valid { "C:\new }" }:str = { #x433a5c6e6577207d }:str

# README: "Two strings are equal when their bytes are; two spellings of one accented letter
# differ." e with an acute accent, precomposed and composed.
two_spellings_of_one_accented_letter_differ
	right T
	> valid { #xc3a9 }:str != { #x65cc81 }:str

# README: "There are infinitely many strings, so there is always one more". One more beside two
# that a quantifier names.
one_more_string_beside_two_named_by_quantifiers
	right T
	> valid all x:str all z:str ex y:str (y != x && y != z && y != { "a" }:str)

# README: "Inside `{...}:qint`, a bare `0` and `1` are the algebraic bottom and top; any other
# bare number is rejected, because `qint` has no points".
bare_one_in_an_interval_constant_is_the_whole_line
	right T
	> valid {1}:qint = {[-inf,+inf)}:qint

# README: "`top` is the whole line, and `bot` (or `bottom`) the empty set."
bottom_of_the_intervals_is_the_empty_set
	right T
	> valid {bottom}:qint = 0

# README: "**Complement**: ℝ^d \ H_{w,b} = H_{−w,−b}. Negating the normal flips the lex-leading
# sign, hence flips open↔closed." In two dimensions.
complement_of_a_closed_half_space_is_the_open_one
	right T
	> valid {x[1] <= x[0]}:hsb' = {x[0] < x[1]}:hsb

# README: "Coefficients can appear before (`0.5*x[0]`) or after (`x[0]*0.5`) the variable." Both
# in one half-space against the other order.
coefficient_after_the_variable_is_the_same_as_before
	right T
	> valid {x[0]*0.5 + x[1]*2 + 0.7 < 0}:hsb = {0.5*x[0] + 2*x[1] + 0.7 < 0}:hsb

# README: "`bot`, `bottom` | Empty set".
bottom_of_the_polyhedra_is_the_empty_set
	right T
	> valid {bottom}:hsb = 0

# README: "A question the structure of the phrases settles needs no oracle and keeps its answer:
# `{nothing}:nlang = 0` and `{mammals}:nlang = {mammals}:nlang` are `T` without a key." A phrase
# or its negation is everything.
phrase_or_its_negation_is_everything_by_its_structure
	right T
	> valid {(mammals) or (not (mammals))}:nlang = {everything}:nlang

# README: "A stream has one type throughout a command, including the bodies of its `{ }:tau`
# constants and the definitions they call."
stream_of_two_types_inside_and_outside_a_tau_constant_is_refused
	right refused
	> sat o1[0]:sbf = 0 && { always o1[t]:bv[2] = 0 }:tau != 0

stream_of_two_types_through_a_definition_a_constant_calls_is_refused
	right refused
	> zero2() := o1[0]:bv[2] = 0
	> sat o1[0]:sbf = 0 && { zero2() }:tau != 0

# README: "the same conjuncts in the other order, `x = y:sbf && (all x x = y)`, are accepted ...
# in the body of a predicate that leaves the type of a parameter open both orders are accepted".
# The order that example 4 refuses, in a body.
quantifier_before_the_typing_conjunct_is_accepted_in_a_body
	right T
	> q(y) := (all x x = y) && y = {a}:sbf
	> valid all b:sbf !q(b)

name_beside_the_taken_ones_is_a_type
	right T
	> valid type intx = bv[8]. all x:intx all y:bv[8] (x = y || x != y)

# README: "Type definitions may reference types declared later in the same specification —
# resolution is order-independent." "The spellings `of (...)` and `/ (...)` are interchangeable,
# and so are `is` and `=`."
member_of_a_type_declared_later_in_the_specification
	right T
	> valid type Lx = {p: Px}. type Px = {a: sbf}. all v:Lx (v.p.a = 0 || v.p.a != 0)

parent_list_after_a_slash_and_is
	right T
	> valid type Base0 = {t: sbf}. type Ln0 / (Base0) is {q: sbf}. all v:Ln0 (v.t = v.q || v.t != v.q)

# README: "It is compared by position with any tuple of the same number of members; two tuples of
# declared types must also agree in the names of their members."
written_tuple_is_compared_by_position_with_a_declared_one
	right T
	> valid type P = {a: sbf, b: sbf}. all x:P all u:sbf all v:sbf (x = (u, v) <-> (x.a = u && x.b = v))

tuple_type_of_a_stream_does_not_type_a_variable_of_its_name
	right T
	> sat type P = {a: sbf, b: sbf}. G (o[t]:P = 0) && (ex o:sbf o = 1)

# README: "The constants `0:Point` and `1:Point` are the 0 and the 1 of the tuple type, and they
# expand to every member as a bare `0` or `1` does."
one_of_a_tuple_type_is_one_in_every_member
	right T
	> valid type P = {a: sbf, b: sbf}. all x:P (x = 1:P <-> (x.a = 1 && x.b = 1))

member_type_declared_later_lets_the_formula_be_asked
	right text %[0-9]+: T
	> type Lu = {p: Pu}
	> type Pu = sbf
	> sat ex v:Lu v.p = 0

# README: "a call expands a tuple argument by the members the definition's formal was read with,
# matched by name". The same members in another order.
call_matches_the_members_of_a_redeclared_type_by_name
	right T
	> type P = {a: sbf, b: sbf}
	> g(x:P) := x.a = 0 && x.b = 1
	> type P = {b: sbf, a: sbf}
	> valid all y:P (g(y) <-> (y.a = 0 && y.b = 1))

# README: "So `g(x:P)` and `g(x:sbf, y:sbf)` are one definition: the later replaces the earlier,
# with a warning".
tuple_parameter_replaces_two_scalar_parameters
	right text %[0-9]+: T
	right no %[0-9]+: F
	> type P = {a: sbf, b: sbf}
	> g(x:sbf, y:sbf) := x = 1
	> g(z:P) := z.a = 0
	> valid g(0, 0)

# README: "where `ctnvar` is a time variable (typically `t`) and `num` a non-negative integer. The
# constraint evaluates to `T` at the time points that satisfy it and to `F` elsewhere, so it acts
# as a guard on the rest of the formula." Every step is at least 0, so `[t >= 0]` holds at each of
# them.
time_constraint_at_least_zero_holds_at_every_step
	right T
	> valid G [t >= 0]

# The same sentence: `[t != 2]` is F at step 2 only, so the guarded rule asks nothing there.
time_constraint_unequal_frees_its_one_step
	right T
	> sat (G ([t != 2] -> o1[t]:sbf = 0)) && o1[2]:sbf = 1

time_constraint_unequal_binds_the_step_before
	right T
	> unsat (G ([t != 2] -> o1[t]:sbf = 0)) && o1[1]:sbf = 1

time_constraint_with_the_number_first_is_at_most
	right T
	> sat (G ([3 >= t] -> o1[t]:sbf = 0)) && o1[5]:sbf = 1

time_constraint_with_the_number_first_binds_its_own_step
	right T
	> unsat (G ([3 >= t] -> o1[t]:sbf = 0)) && o1[3]:sbf = 1

# README: "A time constraint may also sit under the operators of full LTL, where it reads the
# absolute step: `(o1[t] = 0) until (o1[t] = 1 && [t = 3])` asks `o1` to become `1` exactly at
# step 3, ..."
time_constraint_under_until_holds_back_the_steps_before
	right T
	> unsat ((o1[t]:sbf = 0) until (o1[t]:sbf = 1 && [t = 3])) && o1[2]:sbf = 1

# The same sentence: under `sometimes always` the constraint is read at the absolute step, and no
# step stays below 5 for ever.
time_constraint_under_sometimes_always_never_stays_below
	right T
	> unsat F G [t < 5]

time_constraint_under_sometimes_always_stays_above
	right T
	> valid F G [t > 5]

time_constraint_under_sometimes_always_beside_a_rule
	right T
	> unsat (always ([t > 2] -> o1[t]:sbf = 0)) && (sometimes always o1[t]:sbf = 1)

# README: "In `o1[t+1] = o2[t-1*]` each read is a quantifier. The plain read says there is a step
# after this one. The star says the comparison holds for every step one step before this one. On a
# trace of length one neither step exists. ... Tau refuses the comparison if the order changes the
# truth of the specification on any trace." A finite trace of length one is a trace of this
# specification. README 7274:
both_reads_missing_on_a_finite_trace_is_refused
	right refused
	needs ltlsynt
	flags --ltl-semantics finite
	> sat G o1[t+1]:sbf = o2[t-1*]:sbf

# The same paragraph: "If just one step is missing, both orders agree." Behind `[t > 0]` the step
# before is there wherever the comparison is read, and a trace of length one meets the rule at
# step 0.
one_read_missing_on_a_finite_trace_is_decided
	right T
	needs ltlsynt
	flags --ltl-semantics finite
	> sat G ([t > 0] -> o1[t+1]:sbf = o2[t-1*]:sbf)

# The same paragraph: "The self-comparison asks whether the next step exists." No finite trace has
# a next step at its last one, so the rule holds on none.
self_comparison_asks_for_the_next_step
	right T
	needs ltlsynt
	flags --ltl-semantics finite
	> unsat G o1[t+1]:sbf = o1[t+1]:sbf

# README: "`o1[t-1] = o2[t-2*]` is true at step 1, where only the starred step is missing, and
# open at step 0." Behind `[t > 0]` it is read from step 1 on; there it is true whatever o1[0] is.
# README 7287:
starred_read_missing_alone_is_true
	right T
	> sat (G ([t > 0] -> o1[t-1]:sbf = o2[t-2*]:sbf)) && o1[0]:sbf = 1 && (G o2[t]:sbf = 0)

# README: "A past operator does not keep it, because its operand is read at earlier steps: write
# the guard inside it, as in `G H ([t > 0] -> o1[t-1] = 0)`." Under H at step 1 the operand is
# read at step 0 too, where o1[-1] is missing, and the truth of the whole depends on it.
guard_outside_a_past_operator_does_not_cover
	right refused
	> sat G ([t > 0] -> H o1[t-1]:sbf = 0)

guard_inside_a_past_operator_covers
	right T
	> unsat (G H ([t > 0] -> o1[t-1]:sbf = 0)) && o1[2]:sbf = 1

# README: "... since a future operator and a quantifier keep the bound." Covered, the reads are
# asked from step 1 on, and o1 is 1 at every step. README 7303:
guard_outside_a_future_operator_covers
	right T
	> unsat (always ([t > 0] -> sometimes o1[t-1]:sbf = 0)) && always o1[t]:sbf = 1

guard_outside_a_quantifier_covers
	right T
	> unsat (G ([t > 0] -> all x:bv[1] (o1[t-1]:bv[1] = x || o2[t]:bv[1] = 1))) && G o2[t]:bv[1] = 0

# README: "All time variables except `run` ... name the same step, so `[s > 0]` covers `o1[t-1]`
# too." README 7303:
time_constraint_on_another_variable_covers
	right T
	> unsat (G ([s > 0] -> o1[t-1]:sbf = 0)) && o1[1]:sbf = 1

# README: "For nested semantic operators, `&&&`, `|||` or a semantic negation on finite traces,
# rewrite each operand separately." README 7303:
explicit_asks_to_rewrite_the_operands_of_a_union
	right text not rewritten|rewrite each operand
	> explicit (G o1[t-1]:bv[1] = 0) ||| (G o2[t]:bv[1] = 0)

explicit_asks_to_rewrite_the_operands_of_a_negated_intersection
	right text not rewritten|rewrite each operand
	> explicit -((G o1[t-1]:bv[1] = 0) &&& (G o2[t]:bv[1] = 0))

explicit_asks_to_rewrite_a_semantic_negation_on_finite_traces
	right text not rewritten|rewrite each operand
	flags --ltl-semantics finite
	> explicit -(G o1[t-1]:bv[1] = 0)

# README: "The statements a formula joins with `&&` form one clause. Its `always` statements start
# together at the deepest lookback `K` of any of them. Each is shifted forward by `K` (every
# stream offset `+ K`) when none has a time constraint, a fixed position or a past operator." K is
# 2; the statement that reads one step back is shifted by 2 as well. README 7335:
explicit_shifts_each_statement_of_a_clause_by_the_deepest_lookback
	right text o1\[t\](:sbf)? = 0
	right text o2\[t\+1\](:sbf)? = 0
	right no not rewritten
	> explicit (G o1[t-2]:sbf = 0) && (G o2[t-1]:sbf = 0)

# The same paragraph: "Otherwise each is guarded with `always ([t > K-1] -> ...)`" A time
# constraint in one statement guards both with K = 2.
explicit_guards_each_statement_of_a_clause_with_the_deepest_lookback
	right text \[t > 1\][^\n]*\[t > 1\]
	right no not rewritten
	> explicit (G o1[t-2]:sbf = 0) && (G ([t != 5] -> o2[t]:sbf = 1))

# A past operator in one statement guards the other as well.
explicit_guards_a_clause_with_a_past_operator
	right text \[t > 0\] -> o1\[t-1\]
	right no not rewritten
	> explicit (G o1[t-1]:sbf = 0) && (G H o2[t]:sbf = 0)

# The same paragraph: "Another statement, such as an `until`, is asked at step `k`: `sometimes ([t
# = k] && ...)`." Its own k is 1, not the K = 2 of the always statement; shifted forward by 1 it
# says the same.
explicit_asks_an_until_at_its_own_lookback
	right text \[t = 1\]|o3\[t\+1\]
	right no not rewritten
	> explicit (G o1[t-2]:sbf = 0) && ((o2[t-1]:sbf = 0) until (o3[t]:sbf = 1))

# The same sentence: an until asked at step 1 and the until shifted forward by 1 say the same.
until_asked_at_its_lookback_is_the_until_shifted_by_it
	right T
	> valid ((o2[t]:sbf = 0) until (o3[t+1]:sbf = 1)) <-> (sometimes ([t = 1] && ((o2[t-1]:sbf = 0) until (o3[t]:sbf = 1))))

# The same paragraph: "Under a negation and on the left of `->` the roles swap: an `always` there
# starts at its own lookback, and a `sometimes` there starts with the always part." The negated
# always starts at its own lookback 1, not at K = 2.
explicit_starts_a_negated_always_at_its_own_lookback
	right text \[t > 0\]|o2\[t\]
	right no not rewritten
	> explicit (G o1[t-2]:sbf = 0) && !(G o2[t-1]:sbf = 0)

# README: "Under `--ltl-semantics finite` every statement starts at step 0 already, and `explicit`
# writes out what each comparison says at the steps before its reads exist: ... a comparison
# written as a negation gets `[t < 1] || ...`, and so does one with a starred read. Nothing is
# shifted, and `explicit_valid` prints the same." README 7355:
explicit_on_finite_traces_lets_a_starred_read_hold
	right text \[t < 1\] \|\| o1\[t-1\*?\]
	flags --ltl-semantics finite
	> explicit G o1[t-1*]:sbf = 0

explicit_valid_on_finite_traces_prints_what_explicit_prints
	right text always \(\[t >= 1\] && o1\[t-1\]
	flags --ltl-semantics finite
	> explicit_valid G o1[t-1]:sbf = 0

explicit_on_finite_traces_shifts_nothing
	right text o2\[t-1\]
	right text o1\[t-2\]
	flags --ltl-semantics finite
	> explicit (G o1[t-2]:sbf = 0) && (G o2[t-1]:sbf = 0)

# README: "`explicit` does not rewrite a formula that calls a definition, ... it refuses with "not
# rewritten: explicit does not rewrite a formula with definition calls (...)", naming the first
# call."
explicit_names_the_first_of_two_calls
	right text definition calls \(q
	> p(x:sbf) := x = 0
	> q(x:sbf) := x = 1
	> explicit G (q(o1[t]:sbf) && p(o2[t-1]:sbf))

# The same sentence, of a call in a constant stored in the history.
explicit_refuses_a_call_in_a_stored_constant
	right text definition calls
	> p(x:sbf) := x = 0
	> { G p(o3[t]:sbf) }:tau != 0
	> explicit (G o1[t-1]:sbf = 0) && %

explicit_valid_refuses_a_future_operator_under_a_past_one
	right text not rewritten
	> explicit_valid G (o2[t-1]:sbf = 0 -> O F o1[t]:sbf = 0)

explicit_valid_refuses_a_constant_that_reads_back
	right text not rewritten
	> explicit_valid G (o1[t-1]:sbf = 0 -> o2[t]:tau = { G o3[t-1]:sbf = 0 }:tau)

# README: "A `{ }` constant reads back when the specification it holds reads a stream before the
# current step, `x[t-k]` with `k > 0`: in its main formula, in a definition that formula calls, or
# in a `{ }` constant inside them. Such a specification ... its statements start at step 0, and a
# read before step 0 that no time constraint covers is a value of the past, which the program
# chooses ..., so `{ G o1[t-1] = 0 }:tau != 0` is `T`." README 7379:
constant_reading_back_through_a_definition_has_a_program
	right T
	> sat { p(x:sbf) := o1[t-1]:sbf = x. G p(0) }:tau != 0

# The same paragraph: an uncovered read moves no start either; the sometimes is asked at step 0,
# where o1 is 0.
constant_with_an_uncovered_read_starts_every_statement_at_zero
	right F
	> sat { G o1[t]:sbf = 0 && G o2[t-1]:sbf = 0 && F ([t = 0] && o1[t]:sbf = 1) }:tau != 0

# The same paragraph: "A covered read moves the start of no other statement", two steps back.
constant_with_a_covered_read_two_back_starts_at_zero
	right F
	> sat { G o1[t]:sbf = 0 && G ([t > 1] -> o2[t-2]:sbf = 0) && F ([t = 0] && o1[t]:sbf = 1) }:tau != 0

# README: "Whether the specification passes the input on to `u` is not looked at: `u[t] = 0` where
# `i1[t] = 0` still refuses an update that `preview` finds good." README 7529:
preview_does_not_ask_whether_u_takes_the_input
	right text The update would be taken
	right o1 0 0
	input i1 0 0
	> i0:tau := in console
	> i1:bv[1] := in file("i1")
	> run 2 steps G ((i1[t] = 0 -> u[t] = 0) && (i1[t] = 1 -> u[t] = i0[t]) && o1[t]:bv[1] = 0)
	> preview G o1[t]:bv[1] = 1
	> F
	> F

# README: the table of reasons: "`restricts-inputs` | has a statement about inputs alone, which no
# program chooses | `always i7[t]:sbf = 0`"; README 7401: "A refused update changes nothing." The
# rule on o1 beside it is not taken either. README 7494, 7401:
update_with_a_rule_on_an_input_alone_changes_nothing
	right o1 0 0
	> i0:tau := in console
	> run 2 steps G (u[t] = i0[t] && o1[t]:sbf = 0)
	> (always i7[t]:sbf = 0) && (always o1[t]:sbf = 1)
	> F
	> F

# README: "... and with `o1` declared `bv[1]` and `o2` declared `sbf`, the value `{ always o1[t] =
# o2[t] }:tau` is refused, and as an input it is refused and asked for again." README 7570:
value_comparing_two_declared_types_is_refused
	right refused
	> o1 : bv[1] := out console
	> o2 : sbf := out console
	> sat { always o1[t] = o2[t] }:tau != 0

# Taken, the input would set o3 to 1 at step 1.
value_comparing_two_declared_types_is_asked_again
	right o3 0 0
	> o1 : bv[1] := out console
	> o2 : sbf := out console
	> i0:tau := in console
	> run 2 steps G (u[t] = i0[t] && o3[t]:bv[1] = 0)
	> always (o1[t] = o2[t] && o3[t]:bv[1] = 1)
	> F
	> F

# README: "An input that gives a stream another type is refused, even when the type is given on
# the other side of a comparison. With `o1` declared `sbf`, the input `G (o1[t] = {3}:bv[16])`
# gives `o1:bv[16] in the input, o1:sbf in the run`." README 7570:
input_typed_on_the_other_side_names_both_types
	right text o1:bv\[16\] in the input, o1:sbf in the run
	> o1 : sbf := out console
	> i0:tau := in console
	> run 1 step G (u[t] = i0[t] && o1[t] = 0)
	> G (o1[t] = {3}:bv[16])
	> F

# README: the table: "`o1[t] = {1} && o2[t] = {1}` | `{ G (o1[t] = 0) }:tau \| { G (o2[t] = 0)
# }:tau` | `o1 = 0` and `o2 = 1`. After a further update `o1[t] = {1}`, `o2 = 0`" The update at
# step 0 holds from step 1, the further one at step 2 from step 3. README 7703:
union_takes_its_first_side_and_a_later_update_the_other
	right o1 1 0 0 1
	right o2 1 1 1 0
	> i0:tau := in console
	> run 4 steps G (u[t] = i0[t] && o1[t]:bv[2] = {1}:bv[2] && o2[t]:bv[2] = {1}:bv[2])
	> { G (o1[t]:bv[2] = 0) }:tau | { G (o2[t]:bv[2] = 0) }:tau
	> F
	> G o1[t]:bv[2] = {1}:bv[2]
	> F

# README: "With `o1[t] = 0` running, `{ G (o1[t] = i1[t]) } | { G (o1[t] != i1[t]) }` plays `o1 =
# i1`." The side is kept for every input: o1 is 0 where i1 is 0, and 1 where i1 is 1. README 7714:
union_plays_its_first_side_for_every_input
	right o1 0 0 1
	input i1 1 0 1
	> i0:tau := in console
	> i1:bv[1] := in file("i1")
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0)
	> { G (o1[t]:bv[1] = i1[t]) }:tau | { G (o1[t]:bv[1] != i1[t]) }:tau
	> F
	> F

# README: "So what an earlier update took away does not come back by itself, and what a rule said
# beside others is no longer told apart: in the row with `o4`, `o1 = 3` runs then, and the update
# `o1[t] != 3 && o1[t] != 2` leaves 0 or 1, although `o1[t] != 0` was asked at first." With a
# preference for 0, the run plays 0 once 0 is allowed again. README 7705:
an_earlier_rule_said_beside_others_is_not_told_apart
	right o1 x 3 0 0
	> set output-prefer "o1=0"
	> i0:tau := in console
	> run 4 steps G (u[t] = i0[t] && o4[t]:bv[2] = {3}:bv[2] && o1[t]:bv[2] != 0)
	> G o4[t]:bv[2] = o1[t-1]:bv[2]
	> G (o1[t]:bv[2] != {3}:bv[2] && o1[t]:bv[2] != {2}:bv[2])
	> F
	> F

# README: "In particular, we require that `T` and `F` are reserved for truth values in Tau
# specifications (no variable name starts with one of them; a function or a predicate may be named
# `T`, and a type `T` or `F`)"
predicate_named_t
	right T
	> T(x:sbf) := x = 0
	> valid all y:sbf (T(y) <-> y = 0)

# The same paragraph: "An unindexed call to `min` or `max` with two arguments always denotes the
# builtin."
max_of_two_is_the_builtin_beside_a_definition
	right T
	> max(x:bv[8], y:bv[8]):bv[8] := {0}:bv[8]
	> valid max({3}:bv[8], {5}:bv[8]) = {5}:bv[8]

operator_word_before_a_parenthesis
	right T
	> p(x:sbf) := x = 0
	> valid (G(p(o1[t]:sbf))) <-> (G (p(o1[t]:sbf)))

# The same paragraph: "`Ok(1)` calls it, in a term too, as `Ok(1) = 0`, where a function `Ok` is
# defined, whatever the number of its arguments. In the same way `Ok[t]` is the stream `Ok` where
# that is declared, and else the operator `O` over `k[t]`."
name_after_an_operator_letter_with_two_arguments
	right T
	> Ok(x:bv[8], y:bv[8]):bv[8] := x
	> valid Ok({1}:bv[8], {2}:bv[8]) = {1}:bv[8]

# README: "Tau reserves every stream name that starts with `w_`, `o__ltl_s`, `o__ltl_ms`,
# `o__ltl_ctr` or `o__zero_` and is longer than that, as `w_a`, ..." `w_` itself is not longer
# than its prefix. A name that starts with neither i nor o is declared. README 8005:
stream_named_as_the_bare_prefix_is_the_users
	right T
	> w_ : sbf := out console
	> sat G w_[t] = 0

output_named_as_a_bare_reserved_prefix_is_the_users
	right T
	> sat G o__zero_[t]:sbf = 0

# README: "Use `set <option> <n>` for a count. Tau refuses a number outside the range of the
# count." README 8463:
count_refuses_a_negative_number
	right refused
	> set revision-history-steps -1

# README: "The results that are formulas or terms are stored in the REPL memory, the `T` or `F` of
# `sat`, `unsat`, `valid`, `realizable` and `unrealizable` included, ... The results of `solve`,
# `lgrs`, `run`, `ltl`, `explain`, `subformulas` and `unrealizable_core` are only printed."
verdict_of_unrealizable_is_stored
	right T
	> unrealizable G o1[t]:sbf = 0
	> valid !%1

# README: "A past operator begins at the first step of the formula, as in an update, and does not
# read the given steps."
past_operator_does_not_read_the_values_given_after
	right T
	> realizable G (H o1[t]:bv[1] = 1) after o1[0]:bv[1] = 0

past_operator_reads_the_values_given_after_when_they_fit
	right T
	> realizable G (H o1[t]:bv[1] = 1) after o1[0]:bv[1] = 1

# README: "An input that is not given can have had any value: the answer is T where one program
# fits all of them, and the same error where none does." README 9077:
input_not_given_is_any_value_where_one_program_fits
	right T
	> realizable G (o1[t]:bv[1] = 1 || i1[t-1]:bv[1] = 0) after o1[0]:bv[1] = 0

input_not_given_is_an_error_where_none_fits
	right refused
	> realizable G (o1[t]:bv[1] = i1[t-1]:bv[1]) after o1[0]:bv[1] = 0

# README: "A past operator begins at the first step of the formula, as in an update, and does not
# read the given steps." README: "`unrealizable <tau> after <values>`: the complement of it."
unrealizable_after_is_the_complement
	right F
	> unrealizable G (H o1[t]:bv[1] = 1) after o1[0]:bv[1] = 0

# README: "A specification with semantic operators ... is `T` when some program is in its set. To
# ask that question of a value, write `realizable {G o1[t]:sbf = 0}:tau != 0`." README 9049:
realizable_of_a_value_that_has_a_program
	right T
	> realizable {G o1[t]:sbf = 0}:tau != 0

input_after_a_condition_that_holds_has_no_line
	right o2 1 1 1
	right o1 1 x x
	> i1:bv[1] := in console
	> run 3 steps G ((o1[t]:bv[1] = i1[t] || ([t > 0] && o2[t-1]:bv[1] = 1)) && o2[t]:bv[1] = 1)
	> 1

# README: "Write the intended order inside the temporal operator: `[t < 1] || o1[t+1] = o2[t-1]`
# asks about every previous step first, and `o1[t+1] = o1[t+1] && ([t < 1] || o1[t+1] = o2[t-1])`
# requires the next step first." The same paragraph: "On a trace of length one neither step
# exists. Asking about every previous step first gives `T`. Requiring a next step first gives
# `F`." A trace of length one meets the first form, so its negation is not valid; the second form
# asks at the last step of every finite trace for a step after it, so no finite trace meets it.
# README 7274:
written_order_with_the_previous_step_first_holds_on_a_trace_of_one
	right F
	needs ltlsynt
	flags --ltl-semantics finite
	> valid !(G ([t < 1] || o1[t+1]:sbf = o2[t-1]:sbf))

written_order_with_the_next_step_first_holds_on_no_finite_trace
	right T
	needs ltlsynt
	flags --ltl-semantics finite
	> valid !(G (o1[t+1]:sbf = o1[t+1]:sbf && ([t < 1] || o1[t+1]:sbf = o2[t-1]:sbf)))

# README: "Write `[t < 2] || o1[t-1] = o2[t-2]` or `[t >= 1] && ([t < 2] || o1[t-1] = o2[t-2])`,
# or guard the rule by `[t >= 1] -> ...`." README 7303: "At the steps before the guard, `->` is
# true and `&&` is false" Under G the second form is false at step 0, so nothing meets it. README
# 7287, 7303:
guard_written_with_and_fails_at_the_step_before_it
	right T
	> unsat G ([t >= 1] && ([t < 2] || o1[t-1]:sbf = o2[t-2]:sbf))

# The first form compares from step 2 on: there o1[1] meets o2[0].
guard_written_with_or_compares_from_its_bound_on
	right T
	> unsat (G ([t < 2] || o1[t-1]:sbf = o2[t-2]:sbf)) && o1[1]:sbf = 1 && (G o2[t]:sbf = 0)

# README: "`F ([t > 0] -> o1[t-1] = 1)` holds at step 0 already, while `F ([t > 0] && o1[t-1] =
# 1)` needs a step whose value is 1." README 7303:
sometimes_behind_an_implication_holds_at_step_zero
	right T
	> sat (F ([t > 0] -> o1[t-1]:sbf = 1)) && (G o1[t]:sbf = 0)

sometimes_behind_a_conjunction_needs_a_value
	right T
	> unsat (F ([t > 0] && o1[t-1]:sbf = 1)) && (G o1[t]:sbf = 0)

# README: "The operand of a past operator is asked from its own deepest lookback on, and gets its
# own guard."
explicit_guards_the_operand_of_a_past_operator
	open
	right text (H|historically) *\(+\[t > 0\]
	right no not rewritten
	> explicit G H o1[t-1]:sbf = 0

# README: "On infinite traces `explicit -φ` writes the starts of `φ` into it as guards if `φ`
# contains no semantic operator." README 7303:
explicit_writes_the_start_of_a_semantic_negation_as_a_guard
	right text \[t > 0\]
	right no not rewritten
	> explicit -(G o1[t-1]:bv[1] = 0)

# README: "The index of a recurrence (`f[n](x) := f[n-1](x)`), a definition in the constant that
# its formula never calls, a comment and the text of a constant of another algebra (such as `{
# o1[t-1] = 0 }:nlang`) read no stream, and that text holds no definition call either (`{ h(0)
# }:nlang`)." README 7371: "Both commands refuse a `{ }:tau` constant that reads back" The
# constant below reads back only in a definition it never calls, so it does not read back. README
# 7371:
explicit_takes_a_constant_whose_reading_definition_is_never_called
	right text always
	right no not rewritten
	> explicit G (o3[t-1]:sbf = 0 && o4[t]:tau = { p(x:sbf) := o1[t-1]:sbf = x. G o2[t]:sbf = 0 }:tau)

explicit_takes_a_call_written_in_the_text_of_another_algebra
	right text always
	right no not rewritten
	> h(x:sbf) := x = 0
	> explicit G (o1[t-1]:sbf = 0 && o2[t]:nlang = { h(0) }:nlang)

# README: "When rules of the running specification give way to the update, the lines after it say
# at which steps, and which outputs no rule speaks of there; when none does, nothing more is
# printed." The update names a new output and contradicts no rule. README 7457:
update_that_contradicts_no_rule_prints_no_line_of_giving_way
	right text Updated specification
	right no takes the place|holds at every step|At a step where
	right o1 0 0 0
	right o2 x 1 1
	> i0:tau := in console
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0)
	> G o2[t]:bv[1] = 1
	> F
	> F

# README: "The condition is left out when it is long, or when the rules it is about read or give a
# value of a type such as `bv[n]`, `int[n]` or `f16` (not `qlt` or `str`); the line then begins
# with "At a step where they contradict the new rule"." README 7465:
condition_of_a_bitvector_rule_is_left_out
	right text At a step where they contradict the new rule
	right o1 1 2 1
	input i1 0 3 0
	> i0:tau := in console
	> i1:bv[2] := in file("i1")
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[2] = {1}:bv[2])
	> G (i1[t] = {3}:bv[2] -> o1[t]:bv[2] = {2}:bv[2])
	> F
	> F

# README: the table of reasons: "`unrealizable` | holds in some trace, but no choice of the
# outputs keeps it for every input | `always o5[t]:sbf = i7[t+1]:sbf`"; README 7397: "A refused
# update changes nothing." README 7495, 7397:
update_that_no_program_keeps_for_every_input_changes_nothing
	right o5 0 0 0
	input i7 1 1 1
	> i0:tau := in console
	> i7:bv[1] := in file("i7")
	> run 3 steps G (u[t] = i0[t] && o5[t]:bv[1] = 0)
	> always o5[t]:bv[1] = i7[t+1]
	> F
	> F

# README: the table: "`history` | depends on a missing or discarded sample, or needs a skipped
# input that no single move can handle | `o1[-9] = 1` at step 3" README 7847: "**A step before the
# run or before an output existed** has no sample. When deciding whether to **take** the update,
# each comparison written in it that needs the sample can be true or false independently at that
# step" At step 3, o1[-9] is step -5: no value of o1 there, also not the 0 that o1 plays. README
# 7499, 7847:
update_about_a_step_before_the_run_changes_nothing
	right o2 0 0 0 0 0
	> i0:tau := in console
	> run 5 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0)
	> F
	> F
	> F
	> o1[-9]:bv[1] = 0 && (G o2[t]:bv[1] = 1)
	> F

# README: "`o1[-k]` is the value at step `s+1-k`: `o1[-1]` is the value of the step that wrote the
# update." At step 3 that is o1[3], which is 0. README 7806:
update_about_the_step_that_wrote_it_is_taken
	right o2 0 0 0 0 1
	> i0:tau := in console
	> run 5 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0)
	> F
	> F
	> F
	> o1[-1]:bv[1] = 0 && (G o2[t]:bv[1] = 1)
	> F

# README: "An update can be refused because of the last value played. After `o1[s] = 0`, both
# `always (o1[t]:bv[1] = o1[t-1]:bv[1] && o1[t]:bv[1] = 1)` and `always o1[t-1]:bv[1] = 1` are
# refused. Both require `o1[s] = 1`." A second output shows whether the update was taken. README
# 7821:
update_refused_by_the_last_value_played
	right o1 0 0 0
	right o2 0 0 0
	> i0:tau := in console
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0)
	> always (o1[t-1]:bv[1] = 1 && o2[t]:bv[1] = 1)
	> F
	> F

update_taken_after_the_last_value_it_requires
	right o1 1 1 1
	right o2 0 1 1
	> i0:tau := in console
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 1 && o2[t]:bv[1] = 0)
	> always (o1[t-1]:bv[1] = 1 && o2[t]:bv[1] = 1)
	> F
	> F

update_that_holds_a_value_and_changes_it_is_refused
	right o1 0 0 0
	> i0:tau := in console
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0)
	> always (o1[t]:bv[1] = o1[t-1]:bv[1] && o1[t]:bv[1] = 1)
	> F
	> F

# README: "A rule on an input is an offer at the step that reads it for `u`, even if the
# specification sets `u` to 0 instead. The run checks the type when it reads the input. A conflict
# is an error of that step, which is not taken, and the run goes on with the next value." README
# 7552: "A stream of the running specification keeps its type, so an update that annotates it with
# another type is refused with a type error that names the stream and both types." i0 comes before
# i1 by name, so it is read before the condition is known. README 7539, 7552:
offer_that_u_does_not_take_is_still_checked_for_its_type
	right text o1[^\n]*(sbf[^\n]*bv\[1\]|bv\[1\][^\n]*sbf)
	right o1 0 0
	> i0:tau := in console
	> i1:bv[1] := in console
	> run 2 steps G ((i1[t] = 0 ? u[t] = 0 : u[t] = i0[t]) && o1[t]:bv[1] = 0)
	> G o1[t]:sbf = 1
	> F
	> 0
	> F
	> 0

# README: "A stream an update names without a type takes the type the session gives it (the run's
# type), and one the session has no type for is of type `tau`, also one declared without a type
# (`temp := in console`): the first update that names it gives it its type." The same paragraph:
# "A stream of the running specification keeps its type, so an update that annotates it with
# another type is refused with a type error that names the stream and both types." The first
# update gives o7 the type bv[1]; the second, of type sbf, is refused and asked again. README
# 7552:
first_update_types_a_stream_declared_without_a_type
	right o7 x 1 1
	right text o7[^\n]*(sbf[^\n]*bv\[1\]|bv\[1\][^\n]*sbf)
	> o7 := out console
	> i0:tau := in console
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0)
	> G o7[t]:bv[1] = 1
	> G o7[t]:sbf = 0
	> F
	> F

# README: "With `o1[0]:bv[1] = 1 && G(o3[t] = this[t])`, `this[0]` still holds the constraint on
# `o1[0]`, which step 0 has to meet, and from step 1 on it does not: the run played `o1[0]` as 1,
# which makes the constraint `T`."
this_holds_a_fixed_step_until_it_is_played
	right text o3\[0\][^\n]*o1\[0\]
	right no o3\[1\][^\n]*o1\[0\]
	> run 2 steps o1[0]:bv[1] = 1 && G (o3[t] = this[t])

# README: "In an update, `i2[-1]` is the value that `i2` has at the step that brings the update.
# So an update keeps a value of the present step for later steps" README 7664: "Where `i1` is 1,
# the value of `i2` is frozen: `o1` repeats it from the next step on, until `i1` is 1 again."
# README 7612: "An update takes the place of whatever contradicts it, a rule on `u` too." The
# second frozen value contradicts the first. README 7657, 7664, 7612:
second_frozen_value_takes_the_place_of_the_first
	right o1 x 2 2 2 3
	input i1 1 0 0 1 0
	input i2 2 3 1 3 0
	> i1:bv[1] := in file("i1")
	> i2:bv[2] := in file("i2")
	> run 5 steps G (i1[t] = 1 -> u[t] = { G o1[t]:bv[2] = i2[-1] }:tau)

# README: the table: "`o1[t] = 0` | `i2[t] = {1} -> o1[t] = {1}`, then `i2[t] = {1} -> o1[t] = 3`
# | 3 where `i2` is 1, and 0 elsewhere" The first update holds at step 1, the second from step 2
# on. README 7698:
second_conditional_update_wins_where_both_speak
	right o1 0 1 3 0 3
	input i2 1 1 1 0 1
	> i0:tau := in console
	> i2:bv[2] := in file("i2")
	> run 5 steps G (u[t] = i0[t] && o1[t]:bv[2] = 0)
	> G (i2[t] = {1}:bv[2] -> o1[t]:bv[2] = {1}:bv[2])
	> G (i2[t] = {1}:bv[2] -> o1[t]:bv[2] = {3}:bv[2])
	> F
	> F
	> F

# README: the table: "`o1[t] = {1} && ([t > 0] -> o2[t] = o1[t-1])` | `o1[t] = 0` | `o1 = 0`, and
# `o2` is 1 once more and then 0" README 7700:
rule_that_reads_back_shows_the_old_value_once_more
	right o1 1 0 0 0
	right o2 x 1 0 0
	> i0:tau := in console
	> run 4 steps G (u[t] = i0[t] && o1[t]:bv[2] = {1}:bv[2] && ([t > 0] -> o2[t]:bv[2] = o1[t-1]:bv[2]))
	> G o1[t]:bv[2] = 0
	> F
	> F
	> F

# README: the table: "`[t > 0] -> o1[t] = o1[t-1] + {1}` | `o1[t] != 0` | After a 3, with wrapping
# arithmetic, 1, 2, 3, 1, 2, 3, …" README 7702:
counter_that_may_not_be_zero_starts_again_at_one
	right o1 0 1 2 3 1 2 3 1
	> i0:tau := in console
	> run 8 steps G (u[t] = i0[t] && ([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2])) && o1[0]:bv[2] = 0
	> F
	> F
	> F
	> G o1[t]:bv[2] != 0
	> F
	> F
	> F
	> F

# README: "**An update that is a union** takes the side for which the least gives way and keeps to
# it for every input. The order of the sides does not matter." The sides of
# union_plays_its_first_side_for_every_input, written the other way round. README 7714:
union_plays_the_same_side_written_the_other_way_round
	right o1 0 0 1
	input i1 1 0 1
	> i0:tau := in console
	> i1:bv[1] := in file("i1")
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0)
	> { G (o1[t]:bv[1] != i1[t]) }:tau | { G (o1[t]:bv[1] = i1[t]) }:tau
	> F
	> F

# README: "**An update about some steps** is a rule that asks something at these steps only. The
# running rules give way there and hold on" README 7798: "An update written at step `s` holds from
# step `s+1` on, which is its step 0: its `o1[0]` is `o1[s+1]`" Written at step 0, the update's
# o1[2] is step 3. README 7736, 7798:
update_about_its_own_step_two
	right o1 1 1 1 0 1
	> i0:tau := in console
	> run 5 steps G (u[t] = i0[t] && o1[t]:bv[1] = 1)
	> o1[2]:bv[1] = 0
	> F
	> F
	> F
	> F

# README: "If a set says nothing after a last step, its complement needs a violation by that step.
# ... It asks nothing of later steps." The set speaks of the update's step 1 alone (step 2 of the
# run): the complement breaks it there, and the running rule holds at every other step. README
# says the program can write 0 "on some input"; the run reads i0 at that step, so which value it
# plays there is left open. README 7742:
complement_of_a_set_about_one_step_breaks_it_at_that_step
	right o1 1 1 x 1 1
	> i0:tau := in console
	> run 5 steps G (u[t] = i0[t] && o1[t]:bv[1] = 1)
	> { o1[1]:bv[1] = 1 }:tau'
	> F
	> F
	> F
	> F

# README: "**A rule with a past operator** (`O`, `H`, `S`, `T`) gives way and stays like any
# other, and what the operator remembers goes on, whatever an update sets." i1 is 1 at step 1, the
# update sets o1 to 0 at step 2 alone, and at step 3 O remembers step 1. README 7748:
past_operator_remembers_across_an_update_about_one_step
	right o1 0 1 0 1
	input i1 0 1 0 0
	> i0:tau := in console
	> i1:bv[1] := in file("i1")
	> run 4 steps G (u[t] = i0[t] && (o1[t]:bv[1] = 1 <-> O (i1[t] = 1)))
	> F
	> o1[0]:bv[1] = 0
	> F
	> F

# README: "Where that has no program, each goal `sometimes A` is met at the first step at which it
# can be whatever the inputs, one after the other in the order written, and the older rules give
# way for that step only" README 7798: "... and its `[t > 3]` begins to hold at step `s+5`." The
# goal can be met first at the update's step 2, which is step 3 of the run. README 7753 adds that
# how long a goal waits may change: the question asks the rule as it stands now. README 7753,
# 7798:
goal_with_a_time_constraint_is_met_at_its_first_step
	right o1 0 0 0 1 0
	> i0:tau := in console
	> run 5 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0)
	> F ([t > 1] && o1[t]:bv[1] = 1)
	> F
	> F
	> F
	> F

# README: "An update written at step `s` holds from step `s+1` on, which is its step 0: its
# `o1[0]` is `o1[s+1]`, and its `[t > 3]` begins to hold at step `s+5`." README 7798:
time_constraint_of_an_update_counts_from_its_step_zero
	right o2 x 0 0 0 0 1 1
	> i0:tau := in console
	> run 7 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0)
	> G (([t > 3] -> o2[t]:bv[1] = 1) && ([t <= 3] -> o2[t]:bv[1] = 0))
	> F
	> F
	> F
	> F
	> F
	> F

# README: "A rule that looks back reads the values the run played, and does not wait: `always
# o1[t] = i1[t-1]` asks `o1[s+1] = i1[s]`" The running specification reads i1 at every step.
# README 7807:
update_that_looks_back_copies_the_input_of_its_step
	right o1 0 1 0 1
	input i1 1 0 1 0
	> i0:tau := in console
	> i1:bv[1] := in file("i1")
	> run 4 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0 && o9[t]:bv[1] = i1[t])
	> G o1[t]:bv[1] = i1[t-1]
	> F
	> F
	> F

# README: "An update that starts a sequence of its own needs a guard, as a specification does: ...
# Without the guard it also asks `o1[s+1] = o1[s] + {1}`, and is refused unless `o1[s] = {4}`."
# README 7809:
sequence_without_a_guard_after_a_four_is_taken
	right o1 4 5 6 7
	> i0:tau := in console
	> run 4 steps G (u[t] = i0[t] && o1[t]:bv[4] = {4}:bv[4])
	> always ((o1[t]:bv[4] = o1[t-1]:bv[4] + {1}:bv[4]) && o1[0]:bv[4] = {5}:bv[4])
	> F
	> F
	> F

sequence_without_a_guard_after_a_three_is_refused
	right o1 3 3 3 3
	> i0:tau := in console
	> run 4 steps G (u[t] = i0[t] && o1[t]:bv[4] = {3}:bv[4])
	> always ((o1[t]:bv[4] = o1[t-1]:bv[4] + {1}:bv[4]) && o1[0]:bv[4] = {5}:bv[4])
	> F
	> F
	> F

# README: "By default the run keeps the last 32 steps for updates. Set `revision-history-steps`
# before playing them, for example to 40 for a longer history or to 0 for all steps. An update
# that needs a step no longer kept is refused." README 7843: "**A discarded sample** also has one
# unknown value per stream and step. Tau refuses an update that depends on which value it had. Two
# reads of that bit still agree. At the start of an update `i2[-2]` and `i2[t-2]` name the same
# step." Waits for README after the decision of 31 Dec: a value that an update reads and that the
# run no longer keeps counts like an input; the update is refused only where that value changes
# the set of programs, and the message names the value. Below, at step 4 with one step kept,
# o2[-3] is step 2, discarded. In the first question the value decides what o1 is, so it is
# refused and named; in the second both reads name one step and agree whatever it was, so it is
# taken (README 7843 says so too; 7827 alone would refuse it). README 7827, 7843:
update_that_depends_on_a_discarded_value_names_it
	open
	right o1 0 0 0 0 0 0
	right text (refus|not taken|not performed|kept|discard)[^\n]*o2|o2[^\n]*(refus|not taken|not performed|kept|discard)
	> set revision-history-steps 1
	> i0:tau := in console
	> run 6 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0 && o2[t]:bv[1] = 1)
	> F
	> F
	> F
	> F
	> G o1[t]:bv[1] = o2[-3]:bv[1]
	> F

update_whose_discarded_reads_agree_is_taken
	right o3 0 0 0 0 0 1
	> set revision-history-steps 1
	> i0:tau := in console
	> run 6 steps G (u[t] = i0[t] && o2[t]:bv[1] = 1 && o3[t]:bv[1] = 0)
	> F
	> F
	> F
	> F
	> G (o3[t]:bv[1] = 1 && ([t = 0] -> o2[-3]:bv[1] = o2[t-3]:bv[1]))
	> F

# A step that the run keeps is read as played: with every step kept, o1[-5] at step 5 is step 1.
# This one is decided by README as it stands and by the decision alike.
update_reads_an_old_step_where_the_run_keeps_every_step
	right o2 0 0 0 0 0 0 1
	> set revision-history-steps 0
	> i0:tau := in console
	> run 7 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0)
	> F
	> F
	> F
	> F
	> F
	> G (o2[t]:bv[1] = 1 <-> o1[-5]:bv[1] = 0)
	> F

update_that_reads_a_step_no_longer_kept_is_refused
	right o2 0 0 0 0 0 0 0
	> set revision-history-steps 2
	> i0:tau := in console
	> run 7 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0)
	> F
	> F
	> F
	> F
	> F
	> G (o2[t]:bv[1] = 1 <-> o1[-5]:bv[1] = 0)
	> F

# README: "`O`, `H`, `S` and `T` in a value begin at the value's own step 0, as in an update that
# is taken." i2 is 1 at step 0 of the run alone, before the first step of the update.
past_operator_of_an_update_does_not_see_the_run_before_it
	right o2 0 0 0 0
	input i2 1 0 0 0
	> i0:tau := in console
	> i2:bv[1] := in file("i2")
	> run 4 steps G (u[t] = i0[t] && o2[t]:bv[1] = 0 && o9[t]:bv[1] = i2[t])
	> F
	> G ((o2[t]:bv[1] = 1) <-> O (i2[t] = 1))
	> F
	> F

# README: "To count only steps of the update, write `O([t >= 0] && i2[t-1] = 1)`. The lookback at
# its first step still reads the step that wrote the update." The guard leaves out every step
# before the update, however far O sees; at its first step the read is step 1, the step that wrote
# it. README 7887:
past_operator_of_the_update_alone_reads_the_step_that_wrote_it
	right o2 0 0 1 1
	input i2 0 1 0 0
	> i0:tau := in console
	> i2:bv[1] := in file("i2")
	> run 4 steps G (u[t] = i0[t] && o2[t]:bv[1] = 0 && o9[t]:bv[1] = i2[t])
	> F
	> G ((o2[t]:bv[1] = 1) <-> O ([t >= 0] && i2[t-1] = 1))
	> F
	> F

# o3 shows that the update is taken.
past_operator_of_the_update_alone_leaves_out_the_steps_before
	right o2 0 0 0 0
	right o3 x x 1 1
	input i2 1 0 0 0
	> i0:tau := in console
	> i2:bv[1] := in file("i2")
	> run 4 steps G (u[t] = i0[t] && o2[t]:bv[1] = 0 && o9[t]:bv[1] = i2[t])
	> F
	> G (((o2[t]:bv[1] = 1) <-> O ([t >= 0] && i2[t-1] = 1)) && o3[t]:bv[1] = 1)
	> F
	> F

# README: "With `always (o1[t] = 0 && o2[t] = 0)` running, a preview of `always (i1[t] = 0 ->
# o1[t] = 1)` lists `always o1[t] = 0`, held as a whole until now, lost where `i1[t] = 0`; `o2` is
# not mentioned, so its statement stays and is not listed. After that update, a preview of `always
# (i2[t] = 0 -> o1[t] = 1)` lists `always o1[t] = 0` again, now as one that has given up steps
# before, with the steps it would lose beside those: `i2[t] = 0 && i1[t] != 0`." README 7517: "At
# a prompt of the REPL the same question is `preview` and the update, in place of the update"; the
# run stays as it is. README 7504, 7517:
preview_after_an_update_names_the_steps_still_to_lose
	right text where [^\n]*i2\[t\](:bv\[1\])? = 0
	right text where [^\n]*i1\[t\](:bv\[1\])? (!= 0|= 1)
	right no \n *(always )?o2\[t\](:bv\[1\])? = 0\n
	right o1 0 0 0
	input i1 1 1 1
	input i2 0 0 0
	> i0:tau := in console
	> i1:bv[1] := in file("i1")
	> i2:bv[1] := in file("i2")
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0)
	> G (i1[t] = 0 -> o1[t]:bv[1] = 1)
	> preview G (i2[t] = 0 -> o1[t]:bv[1] = 1)
	> F
	> F

# README: "A statement with a goal, as `sometimes o1[t] = 1`, is listed without a condition, since
# no single step breaks it" README 7504:
preview_lists_a_goal_without_a_condition
	right text The update would be taken
	right text No longer holds as a whole:\n *(sometimes|F) *\(?o2\[t\](:bv\[1\])? = 1
	right no \n *where 
	> i0:tau := in console
	> run 1 step G (u[t] = i0[t] && o1[t]:bv[1] = 0 && ([t < 3] -> o2[t]:bv[1] = 0)) && F o2[t]:bv[1] = 1
	> preview G o2[t]:bv[1] = 0
	> F

# README: "In `run always (u[t] = i1[t] && o1[t]:sbf = 0)`, the input `always o1[t] = 1` for
# `i1[0]` is applied, its `o1` being the run's `sbf` stream" A second update without a type is the
# run's sbf stream too, and replaces the first. README 7552:
two_updates_without_a_type_speak_of_the_stream_of_the_run
	right o1 0 1 0
	> i1:tau := in console
	> run 3 steps always (u[t] = i1[t] && o1[t]:sbf = 0)
	> always o1[t] = 1
	> always o1[t] = 0
	> F

# README: "An update is a specification, so its time `t` must stand under a temporal operator as
# well. The input `o1[t] = 1` for `i1[0]` is refused as too open, with the error the API's
# `update` gives, and no update is performed; the run goes on under its specification."
update_with_an_open_time_changes_nothing
	right o1 0 0 0
	> i0:tau := in console
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0)
	> o1[t]:bv[1] = 1
	> F
	> F

# README: "The lines go by what the rules say together, and not by how each was typed: with `o1[t]
# = 1` and `o2[t] = o1[t]` running, the rule of `o2` is `o2[t] = 1`, and it holds on when an
# update changes `o1` alone." README 7785: "With the option `revision-by-rule` on (off by
# default), ... the update takes the place of the rule of an output it speaks of where they
# contradict each other, and the rules of the others hold on. So in the row above with `o2[t] =
# o1[t]`, `o2` follows the new `o1`." README 7457, 7785:
rule_of_an_output_is_what_the_rules_say_together
	right o1 1 0 0
	right o2 1 1 1
	> i0:tau := in console
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 1 && o2[t]:bv[1] = o1[t])
	> G o1[t]:bv[1] = 0
	> F
	> F

revision_by_rule_lets_an_output_follow_the_new_one
	right o1 1 0 0
	right o2 1 0 0
	> set revision-by-rule on
	> i0:tau := in console
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 1 && o2[t]:bv[1] = o1[t])
	> G o1[t]:bv[1] = 0
	> F
	> F

# README: "The rules that an update brings are read by its value, not by its words: `o1[t] = 0 &&
# o2[t] = o1[t]` is the value `o1[t] = 0 && o2[t] = 0`." So after a second update of o1, o2 keeps
# 0 and does not follow. README 7785:
revision_by_rule_reads_an_update_by_its_value
	right o1 1 0 1
	right o2 1 0 0
	> set revision-by-rule on
	> i0:tau := in console
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 1 && o2[t]:bv[1] = 1)
	> G (o1[t]:bv[1] = 0 && o2[t]:bv[1] = o1[t])
	> G o1[t]:bv[1] = 1
	> F

# README: "**An input the run skipped** has one unknown value at that step. ... With a new `i2`,
# `G (i2[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 1)` requires 1 on `o1` at the first step." The run has
# not read i2 at step 0, so the 0 of its file does not count there; from the next step on the
# update reads i2. README 7832:
skipped_input_asks_for_the_answer_that_fits_every_value
	right o1 0 1 0 0
	input i2 0 0 0 0
	> i0:tau := in console
	> i2:bv[1] := in file("i2")
	> run 4 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0)
	> G (i2[t-1] = 1 -> o1[t]:bv[1] = 1)
	> F
	> F
	> F

# README: "For example, after `o1[s] = 0` the new `o9` does not matter in `always (o1[t-1]:bv[1] =
# 0 || o9[t-1]:bv[1] = 1 || [t > 0])`." After o1[s] = 1 it matters: the comparison with the
# missing o9[s] can be false, and nothing else holds at the first step. README 7847:
new_output_that_does_not_matter_after_a_zero
	right o2 0 1 1
	> i0:tau := in console
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0)
	> always ((o1[t-1]:bv[1] = 0 || o9[t-1]:bv[1] = 1 || [t > 0]) && o2[t]:bv[1] = 1)
	> F
	> F

new_output_that_matters_after_a_one
	right o2 0 0 0
	> i0:tau := in console
	> run 3 steps G (u[t] = i0[t] && o1[t]:bv[1] = 1 && o2[t]:bv[1] = 0)
	> always ((o1[t-1]:bv[1] = 0 || o9[t-1]:bv[1] = 1 || [t > 0]) && o2[t]:bv[1] = 1)
	> F
	> F

# README: "Tau refuses a starred lookback in a value that `u` takes at a later step (`u[t] =
# i1[t-1]`), in a complement or in a symmetric difference." README 7397: "A refused update changes
# nothing." Taken, the value would copy i5 to o5. README 7878, 7397:
starred_lookback_in_a_value_that_u_takes_later_is_refused
	right o5 0 0 0 0
	right text a weak read before the current step
	input i5 1 1 1 1
	> i1:tau := in console
	> i5:bv[1] := in file("i5")
	> run 4 steps G (([t > 0] -> u[t] = i1[t-1]) && ([t = 0] -> u[t] = 0) && o5[t]:bv[1] = 0 && o6[t]:bv[1] = i5[t])
	> G o5[t]:bv[1] = i5[t-1*]
	> F
	> F
	> F
	> F

# README: "All parts of a union or intersection use that same step. In `run always u[t] = i1[t] &
# i2[t]` the update must meet both proposals." README 7929:
intersection_of_two_proposals_meets_both
	right o1 0 1 1
	right o2 x 1 1
	> i1:tau := in console
	> i2:tau := in console
	> run 3 steps always (u[t] = i1[t] & i2[t] && o1[t]:bv[1] = 0)
	> G o1[t]:bv[1] = 1
	> G o2[t]:bv[1] = 1
	> F
	> F
	> F
	> F

# README: "`O`, `H`, `S` and `T` in a value begin at the value's own step 0, as in an update that
# is taken."
values_whose_past_operators_begin_at_their_own_step_0_are_equal
	right T
	> valid { always O (o1[t]:bv[1] = 1) }:tau = { always ([t = 0] -> o1[t]:bv[1] = 1) }:tau

# README: "`O`, `H`, `S` and `T` in a value begin at the value's own step 0, as in an update that
# is taken."
values_whose_past_operators_begin_at_their_own_step_0_are_not_unequal
	right F
	> valid { always O (o1[t]:bv[1] = 1) }:tau != { always ([t = 0] -> o1[t]:bv[1] = 1) }:tau

# README: "Each stream has one unknown value at each step before that past begins, the same in all
# values that are compared. For example, no program can satisfy `o9[-1]:bv[1] = i2[0]:bv[1]`."
# README 7924:
value_that_asks_a_past_output_to_equal_an_input_is_zero
	right T
	> valid { o9[-1]:bv[1] = i2[0]:bv[1] }:tau = 0

# README: "It is read as an update that takes effect there (see ...): `o1[t-1]` reads the last
# value played at its first step, and `[t = 0]` is that first step." README 9061:
first_step_after_the_values_is_step_zero_of_the_formula
	right F
	> realizable (G ([t = 0] -> o1[t]:bv[1] = 1)) && (G o1[t]:bv[1] = o1[t-1]:bv[1]) after o1[0]:bv[1] = 0

first_step_after_the_values_meets_the_value_played
	right T
	> realizable (G ([t = 0] -> o1[t]:bv[1] = 1)) && (G o1[t]:bv[1] = o1[t-1]:bv[1]) after o1[0]:bv[1] = 1

# README: "the last step they name is the last one played, and the formula starts at the next."
# README 9077: "A formula that can depend on an earlier value that is not given is an error that
# says so." Here the last step named is 2, and o1[2] is not given. README 9061, 9077:
last_step_named_by_another_stream_starts_the_formula
	right refused
	> realizable G (o1[t]:bv[1] = o1[t-1]:bv[1]) after o1[0]:bv[1] = 0 && o2[2]:bv[1] = 1

last_step_given_alone_needs_no_step_before_it
	right T
	> realizable G (o1[t]:bv[1] = o1[t-1]:bv[1]) after o1[2]:bv[1] = 0

# README: "an error of `realizable`, an UNKNOWN among them, is its error too."
unrealizable_after_has_the_error_of_realizable_after
	right refused
	> unrealizable G (o1[t]:bv[1] = o1[t-1]:bv[1]) after o1[0]:bv[1] = 0 && o2[2]:bv[1] = 1

# README: "The conjuncts are those the start at step 0 writes: `always B` over a lookback k counts
# as its instances at the steps before k and `always ([t > k-1] -> B)`" With k = 1, the instance
# at step 0 is not needed for the conflict, the rest is.
core_writes_the_start_of_a_lookback_as_a_guard
	open
	right text \[t > 0\] -> [^\n]*o1\[t-1\]
	right text o1\[1\]
	right no o1\[-1\]
	> unrealizable_core (G o1[t]:sbf = o1[t-1]:sbf) && o1[0]:sbf = 0 && o1[1]:sbf = 1
