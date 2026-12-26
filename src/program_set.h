// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Boolean expressions over sets of programs, compiled into one specification
// whose realizability decides whether the set is empty. A specification S
// denotes the set of causal programs that satisfy it on every input; `&` is
// the intersection of two such sets, `'` the complement within all causal
// programs, `|` the union. The complement and the union are not the
// negation and the disjunction of the specifications: a program is outside
// S when one input path breaks S, and a program is in S1 | S2 when it is
// in one of them for every input. Both are compiled with hidden outputs the
// system chooses before each step: one prediction stream per input for a
// complement, which pins the input path the program breaks S on, and one
// constant selector for a union. A symmetric difference is not expanded into
// those: it is compiled over one constant membership bit per distinct
// literal, so that its cost is linear in the expression.
// Why a complement and a union are compiled so: docs/design/tau_algebra.md.

#ifndef __IDNI__TAU__PROGRAM_SET_H__
#define __IDNI__TAU__PROGRAM_SET_H__

#include "ltl_aba.h"

namespace idni::tau_lang {

/**
 * @brief A Boolean expression over sets of programs.
 *
 * A literal is the main formula of a specification; the other kinds combine
 * their operands. The expression is a tree; `nnf_program_set` pushes the
 * complements to the literals before compilation. The symmetric difference
 * is a kind of its own, so that its operands are held once: written as
 * `(a & b') | (a' & b)` a chain of n terms would hold 2^n literals.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct program_set_expr {
	/// The kind of a node of the expression.
	enum class kind { literal, complement, intersection, set_union,
		symmetric_difference };

	kind op = kind::literal;              ///< The operation of this node.
	/// A part cut from an intersection already started at step zero.
	/// All its literals, including the ones kept whole, have that start.
	bool prepared_intersection = false;
	tref spec = nullptr;                  ///< The specification of a literal.
	std::vector<program_set_expr> args;   ///< The operands of an operation.

	/// The set of programs of specification @p spec (its main formula).
	static program_set_expr literal(tref spec);
	/// The complement of @p e within all causal programs.
	static program_set_expr complement(program_set_expr e);
	/// The programs in both @p a and @p b.
	static program_set_expr intersection(program_set_expr a,
		program_set_expr b);
	/// The programs in @p a or in @p b.
	static program_set_expr set_union(program_set_expr a, program_set_expr b);
	/// The programs in exactly one of @p a and @p b.
	static program_set_expr symmetric_difference(program_set_expr a,
		program_set_expr b);
};

/**
 * @brief A complemented literal of a compiled expression: the specification
 * the program breaks on the predicted input path, and the hidden streams
 * that predict that path.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct program_set_negative {
	tref spec = nullptr;                   ///< The literal, prepared.
	/// The prediction stream of each input, in the order of
	/// program_set_compiled::inputs.
	std::vector<std::string> predictions;
	/// The guard `always (x[t] = z[t-1] && …)` of its clause, as the compiled
	/// formula holds it: a compilation for an update replaces it with one
	/// that reads no step before the update (interpreter::update_specification).
	tref guard = nullptr;
};

/**
 * @brief A parameter of a program-set expression: an uninterpreted
 * constant `<:c>` of one of its literals, a constant symbol of the
 * signature that is never quantified. One name at one type is one parameter
 * in every literal it appears in; the same name at another type is another
 * parameter, as the type is part of the constant.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct program_set_parameter {
	std::string name;         ///< The name inside `<>`, as spelled (`:c`).
	size_t type = 0;          ///< Its type id.
	/// The constant as the literals hold it, a `bf`: the key of its value
	/// in program_set_with_values.
	tref constant = nullptr;
};

/**
 * @brief The result of compile_program_set.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct program_set_compiled {
	/// The specification whose realizability decides the expression's
	/// nonemptiness: a wff over the visible streams and the hidden ones.
	tref formula = nullptr;
	/// The input streams the literals read, name and type id, in the
	/// order they are first met, then those given to the compilation and
	/// the fresh ones of universe_inputs.
	std::vector<std::pair<std::string, size_t>> inputs;
	/// The inputs of the universe of programs that no literal reads and
	/// that were not given, added so that the complements of one
	/// intersection have the input paths they ask for (a program may read
	/// every input stream): names `w_ps_u<j>`, of the Boolean carrier. A
	/// run of the compiled specification feeds them; no user names them.
	std::vector<std::string> universe_inputs;
	/// The hidden output streams, name and type id: the predictions of
	/// every complemented literal, the selector of every union and the
	/// membership of every literal of a symmetric difference.
	std::vector<std::pair<std::string, size_t>> hidden;
	/// The complemented literals, in the order they are compiled.
	std::vector<program_set_negative<node>> negatives;
	/// The selector stream of each union, in the order they are compiled.
	std::vector<std::string> selectors;
	/// The membership stream of each distinct literal of an expression
	/// with a symmetric difference, in the order they are first met: a
	/// constant that is nonzero when the program is in the literal.
	std::vector<std::string> memberships;
	/// The parameters of the expression, in the order they are first met.
	std::vector<program_set_parameter<node>> parameters;
	/// True when it has no input, none read, given or added: the
	/// expression is then the plain Boolean combination of its literals,
	/// with no hidden stream.
	bool input_free = false;
};

/**
 * @brief The program-set expression a term of type tau spells: `{S}:tau`
 * is a literal, `'` the complement, `&` the intersection, `|` the union,
 * `^` the symmetric difference. A constant that is an expression
 * (tau_ba::term) is the expression it holds.
 *
 * The term is read as built. The construction hooks leave the Boolean
 * operations of tau constants spelled and apply only laws that keep the set
 * (`x | x'` is `1`, `x''` is `x`), so the term may be built with them on.
 * @tparam node Tree node type.
 * @param term A `bf` of type tau.
 * @return The expression, or an error naming the first subterm that is no
 * Boolean combination of tau constants, or a constant that carries
 * recurrence relations.
 */
template <NodeType node>
result<program_set_expr<node>> program_set_of_term(tref term);

/**
 * @brief The expression with every complement pushed to a literal.
 * @tparam node Tree node type.
 * @param e Expression to normalize.
 * @return An expression whose complements have literal operands only.
 */
template <NodeType node>
program_set_expr<node> nnf_program_set(const program_set_expr<node>& e);

/**
 * @brief The intersections whose union is @p e: its normal form
 * (nnf_program_set), with every intersection distributed over the unions
 * below it, so that each part holds literals, complemented literals and
 * intersections only. `(a | b) & c'` gives `a & c'` and `b & c'`, and
 * `(a & b)'` gives `a'` and `b'`, and `a ^ b` the parts of
 * `(a & b') | (a' & b)`. The set is nonempty exactly when one of the parts
 * is.
 * @tparam node Tree node type.
 * @param e Expression to split.
 * @param max The most parts to give (program_set_max_disjuncts_param
 * when the API decides a union).
 * @return The parts, in the order of the operands; empty when @p e has
 * more than @p max parts, which a chain of symmetric differences, each of
 * whose operands is copied into both sides, soon has.
 */
template <NodeType node>
std::vector<program_set_expr<node>> program_set_intersections(
	const program_set_expr<node>& e, size_t max);

/**
 * @brief What the question whether a set holds a program falls into.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct program_set_split {
	/// True: the set holds a program exactly when each of @c sets does.
	/// False: when one of them does, so never when there is none.
	bool all = false;
	std::vector<program_set_expr<node>> sets; ///< The sets to ask about.
};

/**
 * @brief Splits the question whether the set @p e holds a program.
 *
 * A union gives intersections. Within an intersection every part has fewer
 * statement occurrences, counted after starting the literals at step zero.
 * The parts keep that start through further splits and compilation.
 * In turn, the first that applies (api::program_set_realizable):
 * - a union, or a symmetric difference, is asked as its intersections
 *   (program_set_intersections, at most program_set_max_disjuncts_param): one
 *   of them holds a program;
 * - an intersection falls into parts that share nothing a program chooses
 *   once, an output, a value before step 0 or a constant: each holds one, as
 *   the programs of the parts play side by side. A specification is the
 *   intersection of its statements, `always (a && b)` of `always a` and
 *   `always b`, so its statements part, too;
 * - `X & Y1' & Y2'` is asked as `X & Y1'` and `X & Y2'`: a program breaks each
 *   Y on inputs of its own. Together the complements are one game with a
 *   prediction of every input for each of them, the product of their sizes,
 *   and alone each is one that other values ask about, too. This rests on the
 *   fixed universe of programs (compile_program_set, the universe inputs), and
 *   fails for what is chosen before the first input: `{o1[-1] = 0}:tau' &
 *   {o1[-1] != 0}:tau'` is empty, and neither complement is. A read back is
 *   such a read at the first steps. So X must read none of it and no two
 *   complements the same;
 * - `X & {a && b}:tau'` is asked as `X & {a}:tau'` and `X & {b}:tau'`, one of
 *   which holds a program. A statement that X holds, too, is not asked, so
 *   that two spellings of one value need no game.
 *
 * Kept whole are an intersection over finite traces, whose end a program
 * chooses once, and one with a literal in which not all it reads is seen: one
 * with a capture, a value of type tau, `this` or a hidden stream; and several
 * complements where a strategy is asked for, as none of the whole is built.
 * @tparam node Tree node type.
 * @param e Expression to split.
 * @return The sets it falls into, or nullopt when it is asked whole.
 */
template <NodeType node>
std::optional<program_set_split<node>> split_program_set(
	const program_set_expr<node>& e);

/**
 * @brief The parameters of the literals of @p e (program_set_parameter),
 * in the order they are first met; one entry per distinct name.
 * @tparam node Tree node type.
 * @param e Expression to inspect.
 * @return Its parameters.
 */
template <NodeType node>
std::vector<program_set_parameter<node>> program_set_parameters(
	const program_set_expr<node>& e);

/**
 * @brief The expression with the parameters given in @p values replaced by
 * their values in every literal: the fixed reading of those parameters. A
 * key is the constant as a literal holds it (program_set_parameter::constant,
 * or the `bf` that `build_bf_uconst` builds for that name and type); a
 * value is a `bf`. A parameter without a value stays the uninterpreted
 * constant it is.
 * @tparam node Tree node type.
 * @param e Expression whose parameters are fixed.
 * @param values The value of each fixed parameter.
 * @return The expression over the remaining parameters.
 */
template <NodeType node>
program_set_expr<node> program_set_with_values(const program_set_expr<node>& e,
	const subtree_map<node, tref>& values);

/**
 * @brief Compile a program-set expression into one specification.
 *
 * Every literal is prepared as a specification is for a decision: its
 * calls of the session's definitions expanded, every conjunct with no
 * future operator scoped by its `always`, forward references shifted. A
 * literal holding a call no definition applies to, a tau constant or a
 * hidden stream of another compilation is refused.
 *
 * With no input stream, none read by a literal and none declared
 * (program_set_declared_inputs), the expression is the plain Boolean
 * combination of its literals, since every program has one trace. Otherwise, after the
 * NNF, a positive literal is its specification; a complemented literal
 * `{ψ}:tau'` gets one hidden output `z` = `w_ps<n>_d_<x>` per
 * input `x` of the whole expression and the clause
 * `(always (x[t] = z[t-1] && …)) -> !ψ`, which asks
 * ψ to fail on the input path the predictions name, from the value chosen
 * before step 0 on. An intersection is a conjunction; a union gets one
 * hidden output `w_ps<n>_b`, constant from before step 0
 * (`always b[t] = b[t-1]`), that selects which operand's clauses hold
 * (`(always b[t-1] = 0) -> c` for the first, `(always b[t-1] != 0) -> c`
 * for the second).
 *
 * An expression with a symmetric difference is not put in that form, which
 * would hold each operand twice per level. Whether a program is in a
 * literal is a property of the program alone, so each distinct literal gets
 * one hidden constant `w_ps<n>_m`, a bit (`b = 0 || b = 1`) chosen before
 * step 0, with `(always m[t-1] != 0) -> c` for the clauses c of the
 * literal, and `(always m[t-1] = 0) -> c` for the clauses of its complement
 * (one prediction set for the literal, whatever the number of its
 * occurrences); each is written only when some occurrence needs it. The
 * expression itself is then one Boolean constraint over the bits,
 * `always f(m[t-1]) = 1`, that reads the symmetric difference as `+`. An
 * input-free expression is the Boolean combination of its literals as above,
 * each operand built once for each of its two polarities.
 *
 * An uninterpreted constant `<:c>` of a literal is a parameter of the
 * expression, a constant symbol of the signature: the literals keep it, and
 * the decision reads it as it reads the uninterpreted constants of any
 * specification. It is no input: a complement predicts the inputs only.
 *
 * Every statement of a literal is asked from step 0 on. One that reads back
 * says by a time constraint what holds before the step it reads exists
 * (prepare_literal).
 * @tparam node Tree node type.
 * @param e Expression to compile.
 * @param inputs Inputs the programs read besides those of the literals of
 * @p e: the declared ones (program_set_declared_inputs), whether a literal
 * reads them or not, since the interface of a program is the streams
 * declared; and those of an expression @p e is a part of, whose programs
 * read them all. A complement predicts each of them, and with one @p e is
 * never input-free.
 * @param in_run True for the update of a run, whose literals read at their
 * first steps the steps the run played.
 * @return The compiled specification and its hidden streams, or the error
 * of a refused literal.
 */
template <NodeType node>
result<program_set_compiled<node>> compile_program_set(
	const program_set_expr<node>& e,
	const std::vector<std::pair<std::string, size_t>>& inputs,
	bool in_run = false);

/**
 * @brief The intersections whose union is @p e, for a decision on the runs of
 * their literals (fixpoint_route_nonempty): of each, the prepared
 * specifications of its positive literals and those of its complemented ones.
 * compile_program_set joins them to one formula; here they stay apart. A read before step 0 is a
 * hidden uninterpreted constant in them, `<:_w_ps_d_<k>_<x>>`, one for all.
 * @tparam node Tree node type.
 * @param e Expression to split.
 * @param max The most intersections to give (program_set_intersections).
 * @return The intersections; none when there are more than @p max.
 */
template <NodeType node>
result<std::vector<program_set_part>> program_set_parts(
	const program_set_expr<node>& e, size_t max);

/// @p e over the inputs its own literals read and those the session
/// declares (program_set_declared_inputs of the io context of the
/// definitions).
template <NodeType node>
result<program_set_compiled<node>> compile_program_set(
	const program_set_expr<node>& e);

/**
 * @brief @p e over the inputs its own literals read alone, to decide whether
 * the set is empty; a program of it that is to be played has the interface
 * of the session (compile_program_set).
 *
 * The inputs no literal reads change no answer. With k > 1 complements in one
 * intersection the compilation adds inputs of the universe (`w_ps_u<j>`).
 * A complement predicts every input it
 * is compiled over, so a declared stream that nothing reads would add a
 * comparison of its width to the question.
 */
template <NodeType node>
result<program_set_compiled<node>> compile_program_set_to_decide(
	const program_set_expr<node>& e);

/**
 * @brief Whether ltlsynt is what decides @p compiled, the compiled specification of
 * a set of programs.
 *
 * The first steps of a literal that looks back are written out, with reads of the
 * steps before step 0 (constant_at_step_zero). The direct fixpoint route has no game
 * for such a read (fixpoint_route_detail::unplayable), and beside the hidden streams
 * of a complement over inputs or of a union no other way decides the formula. ltlsynt
 * gets a counter of the steps and a held copy of each value read at a fixed one, and
 * did not end for two literals with a look-back of 2 and one input. The runs of the
 * literals decide the same question (program_set_parts): each literal has a game of
 * its own there, and what it reads before step 0 is a constant.
 *
 * A set over no input has no hidden stream, and is left to the search for one trace:
 * for six unions of two statements that took 10 s, and the game on the runs more
 * than 15.
 * @tparam node Tree node type.
 * @param compiled The formula of a compilation (program_set_compiled::formula).
 */
template <NodeType node>
bool program_set_left_to_ltlsynt(tref compiled);

/**
 * @brief Whether the runs of the literals of @p e are asked before its compiled
 * specification: by `program-set-route runs` always, by `streams` where only ltlsynt
 * could decide that specification (program_set_left_to_ltlsynt).
 * @tparam node Tree node type.
 * @param e Expression to decide.
 */
template <NodeType node>
bool program_set_runs_first(const program_set_expr<node>& e);

/**
 * @brief The input streams @p ctx declares, as (name, type) in the order of
 * its map: the inputs of the interface of a program, which a program-set
 * expression is decided over whether a literal reads them or not (a
 * complement can answer a declared input that no literal reads). Declared
 * is by a declaration the parser read (`i1 : sbf := in console`, recorded
 * in `io_context::declared`): a stream an earlier command only names, which
 * the context also registers as an input by its name, is not one, so that
 * the verdict does not depend on what the session asked before.
 * @tparam node Tree node type.
 * @param ctx The I/O context of a session or of a run.
 * @return The declared inputs with a known type.
 */
template <NodeType node>
std::vector<std::pair<std::string, size_t>> program_set_declared_inputs(
	const io_context<node>& ctx);

} // namespace idni::tau_lang

#include "program_set.tmpl.h"

#endif // __IDNI__TAU__PROGRAM_SET_H__
