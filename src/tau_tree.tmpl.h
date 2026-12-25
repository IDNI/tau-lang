// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_TREE_TMPL_H__
#define __IDNI__TAU__TAU_TREE_TMPL_H__

#include <map>
#include <set>
#include <string>

#include "tau_tree.h"
#include "boolean_algebras/ba_pack_traits.h"
#include "parse_error_hint.h"
#include "ref_types_inference.h"

namespace idni::tau_lang {

// -----------------------------------------------------------------------------
// Tau tree implementation declarations
// -----------------------------------------------------------------------------

template <NodeType node> struct ba_types;
template <NodeType node> struct ba_constants;
template <NodeType node> struct get_hook;

// No default arguments here: normal_forms.h declares them.
template <NodeType node, bool is_wff, bool fuse_atoms>
tref push_negation_one_in(tref fm);
template <NodeType node>
tref apply_xor_def(tref fm);

// -----------------------------------------------------------------------------

/**
 * @brief Extract the signature of the recurrence-relation reference @p n:
 * its name, offset arity and argument arity.
 * @param n A `ref` node, or one in the wrappers a definition head or a call
 * can have (unwrap_to_ref). The signature of any other tree is empty.
 */
template <NodeType node>
rr_sig get_rr_sig(tref n);

/**
 * @brief Collect the `rec_relation` definitions under @p r as rewriter
 * rules, one (head, body) pair per definition in tree order, with each
 * body's I/O variables classified against @p ctx (see resolve_io_vars,
 * tau_tree_extractors.tmpl.h); heads are kept verbatim. Accepts a single
 * `rec_relation` or a `start`/`spec` tree whose definitions section is
 * scanned; a null @p r yields an empty rule set.
 */
template <NodeType node>
rewriter::rules get_rec_relations(io_context<node>& ctx, tref r);
/** @brief Overload using the global `definitions` singleton's I/O context. */
template <NodeType node>
rewriter::rules get_rec_relations(tref r);

/**
 * @brief Split parsed input @p ref into recurrence rules plus a main
 * formula (an `rr`), classifying I/O variables in the main and the rule
 * bodies against @p ctx. A bare `bf`/`ref` becomes a rule-free main taken
 * verbatim; a single `rec_relation` yields rules with a null main.
 * @return a failed report when @p ref is null, no main formula is found,
 * an I/O variable remains unclassified after resolve_io_vars (neither a
 * declared stream nor named like one), or validate_rr_case_types or
 * validate_rr_call_types rejects the rules.
 */
template <NodeType node>
result<rr<node>> get_nso_rr(io_context<node>& ctx, tref ref);
/** @brief Overload using the global `definitions` singleton's I/O context. */
template <NodeType node>
result<rr<node>> get_nso_rr(tref ref);

/** @brief Declared for tau_spec; documented in satisfiability.h. */
template <NodeType node>
result<tref> pin_written_warm_ups(tref fm);

/**
 * @brief Append to @p leaves the maximal subtrees of @p n that are not
 * themselves headed by @p branch, flattening the (arbitrarily deep)
 * @p branch spine left to right. A subtree occurring several times is
 * appended once per occurrence; a null @p n appends nothing. Runs with
 * time and memory linear in the output size (see the note at the
 * definition in tau_tree_extractors.tmpl.h).
 */
template <NodeType node>
void get_leaves(tref n, typename node::type branch, trefs& leaves,
	trefs* inner = nullptr);
/** @brief As above, returning the leaves as a fresh vector. */
template <NodeType node>
trefs get_leaves(tref n, typename node::type branch);

/**
 * @brief Return the disjuncts of formula @p n: the leaves of its `wff_or`
 * spine, i.e. the clauses when @p n is in DNF. A disjunction-free @p n
 * comes back as the single element.
 */
template <NodeType node>
trefs get_dnf_wff_clauses(tref n);
/**
 * @brief Return the conjuncts of formula @p n: the leaves of its
 * `wff_and` spine, i.e. the clauses when @p n is in CNF.
 */
template <NodeType node>
trefs get_cnf_wff_clauses(tref n);
/**
 * @brief Return the disjuncts of term @p n: the leaves of its `bf_or`
 * spine, i.e. the clauses when @p n is in DNF.
 */
template <NodeType node>
trefs get_dnf_bf_clauses(tref n);
/**
 * @brief Return the conjuncts of term @p n: the leaves of its `bf_and`
 * spine, i.e. the clauses when @p n is in CNF.
 */
template <NodeType node>
trefs get_cnf_bf_clauses(tref n);
/**
 * @brief Formula @p fm without the conjuncts that repeat an earlier one
 * (structural equality, the first kept, the order kept): a top conjunct
 * equal to an earlier one, a conjunct of an `always` body repeated in that
 * body, and a conjunct of an `always` body that an earlier `always` body
 * holds when both bodies read the same steps relative to t (same lookback
 * and lookahead, so the same start and end) and the body keeps them
 * without it. An `always` left with no conjunct is dropped. The formula is
 * equivalent (A && A = A); @p fm itself is returned when nothing repeats.
 */
template <NodeType node>
tref drop_repeated_conjuncts(tref fm);

/**
 * @brief Provides a range over the paths of a term or formula. If the formula has
 * temporal quantifiers, a path is the conjunction of temporally quantified formulas.
 * In other words, disjunctions underneath a temporal quantifier are not taken
 * into account.
 *
 * Preconditions and contracts:
 * - A term is read through `&` and `|` only; each `bf` node on the way first
 *   takes one step of negation pushing and xor expansion
 *   (`A ^ B` as `A B' | A' B`), so removing a path expands the xors on it up
 *   to the removed fork and leaves every other xor as written. Anything else
 *   is a literal.
 * - `apply(transform, callback)` invokes `callback(nullptr)` once on its
 *   first iteration before any path result exists.
 * - A formula is read through `&&` and `||` only: a disjunction is a fork
 *   when it is reached through conjunctions and disjunctions. A subformula
 *   under any other node (a negation, an implication, an equivalence, an
 *   exclusive or, a conditional, a quantifier, a temporal operator) is one
 *   conjunct of the paths that reach it, with its own disjunctions left in
 *   place: `!(X || Y)` is one path, never the two paths `!X` and `!Y`. The
 *   disjunction of the paths is therefore equivalent to the formula, also
 *   for one that is not in DNF (one whose temporal layer the normalizer
 *   leaves as written). A consumer that reads a path as a clause of always
 *   and sometimes statements checks that shape itself
 *   (`temporal_layer_is_positive`).
 * @tparam node Tree node class
 */
template <NodeType node>
struct expression_paths {
	using tau = tree<node>;
	/// Wrap @p expr, the term or formula whose paths are enumerated.
	explicit expression_paths(tref expr) : _expr(expr) {}
	/// Forward iterator materializing one path per dereference, steered by
	/// a stack of left/right decisions, one per disjunction fork met so far.
	struct iterator {
		using iterator_category = std::forward_iterator_tag;
		using value_type = tref;
		using difference_type = std::ptrdiff_t;
		using pointer = tref*;
		using reference = tref&;

		/// Iterator positioned on the first path of @p expr; a null
		/// @p expr is the end iterator.
		explicit iterator(tref expr) : _expr(expr) {}
		/// Get path according to decisions
		value_type operator*();
		/// Adjust decisions to point to next path.
		/// WARNING: Only use after calling operator*() at least once on
		/// current state
		iterator& operator++();
		/// Apply the function f to current path and return the result
		/// while erasing the path from _expr; nullptr, with nothing
		/// erased, when f leaves the path unchanged or the expression is
		/// null.
		/// NOTE that this changes the result of operator*()
		tref apply(const auto& f);
		/// Restore the expression saved by the last apply().
		void undo_apply();
		/// The expression as it stands after the applies so far.
		tref get_expr() const { return _expr; }
		/// Equal when both wrap equal expressions and their decisions
		/// agree, a missing trailing decision counting as left.
		bool operator==(const iterator& other) const;
		/// Negation of operator==.
		bool operator!=(const iterator& other) const;
	private:
		// True is left, false is right
		std::vector<bool> decisions;
		bool keep_path = false;
		tref _expr;
		tref _prev_expr;
	};
	/// Iterator on the first path of the wrapped expression.
	iterator begin() const;
	/// The end iterator (a null expression).
	iterator end() const;
	/// Apply path_transform on each path while replacing the path with
	/// the result in the expression. Note that this affects Boole normal
	/// form structure.
	tref apply(const auto& path_transform);
	/// Apply path_transform on each path while replacing the path with
	/// the result in the expression. Note that this affects Boole normal
	/// form structure.
	/// If callback returns false, the current result is returned
	tref apply(const auto& path_transform, const auto& callback);
	/// Apply path_transform on the first pre-order path. If callback returns
	/// false on the result, leave the expression unchanged and try the next
	/// path until callback returns true or all paths are visited.
	/// Note that this affects Boole normal form structure, if callback
	/// returns true on any path
	tref apply_only_if(const auto& path_transform, const auto& callback);
private:
	tref _expr;
};

/** @brief Return the BA type id stored in @p n's node value. */
template <NodeType node>
size_t get_ba_type(tref n);

/**
 * @brief Descend from @p var to its naming leaf, unwrapping `bf`,
 * `variable` and `io_var` layers until a `var_name` or `uconst_name`
 * node is found; a `ba_constant` or `var_name` argument is returned
 * itself.
 * @return The naming node, or nullptr when none exists.
 */
template <NodeType node>
tref get_var_name_node(tref var);
/**
 * @brief Return the name string of @p var's naming leaf (see
 * get_var_name_node), or a reference to a static empty string when
 * there is none.
 */
template <NodeType node>
const std::string& get_var_name(tref var);
/**
 * @brief Return the dict string id of @p var's naming leaf, or 0 when
 * there is none.
 */
template <NodeType node>
size_t get_var_name_sid(tref var);

// The io_var helpers below expect the enclosing `variable` node whose
// first child is an `io_var` carrying an offset: x[3] addresses an
// absolute time point ("initial position"), x[t] the current step and
// x[t-N] a lookback of N steps ("shift").
/** @brief True iff @p io_var addresses an absolute (integer) time point. */
template <NodeType node>
bool is_io_initial(tref io_var);
/** @brief True iff @p io_var's offset is a shift of the form t-N. */
template <NodeType node>
bool is_io_shift(tref io_var);
/**
 * @brief Return the absolute time point of an initial-position variable.
 * Only valid when is_io_initial holds.
 */
template <NodeType node>
int_t get_io_time_point(tref io_var);
/**
 * @brief Return the lookback N of a shifted offset t-N. Only valid when
 * is_io_shift holds.
 */
template <NodeType node>
int_t get_io_shift(tref io_var);
/**
 * @brief Read a node's inline payload as `int_t`.
 * The shift, time-point and capture-name payloads it reads are small
 * non-negative values, so one past `int_t`'s range is a caller bug.
 */
template <NodeType node>
int_t get_payload_int(const tree<node>& n);
/**
 * @brief Return the lookback N for an offset of the form t-N, and 0 for
 * any other offset form (current step or absolute time point).
 */
template <NodeType node>
int_t get_io_var_shift(tref io_var);
/**
 * @brief Return the largest lookback (get_io_var_shift) over @p io_vars,
 * 0 when none is shifted. With @p ignore_temps, streams whose name
 * begins with '_' (interpreter temporaries) are skipped.
 */
template <NodeType node>
int_t get_max_shift(const trefs& io_vars, bool ignore_temps = false);
/**
 * @brief Return the deepest lookback of @p fm: the largest get_io_var_shift
 * over every io variable in it, nested temporal operators included.
 */
template <NodeType node>
int_t get_deepest_lookback(tref fm);
/**
 * @brief Return the largest absolute time point among the
 * initial-position variables of @p io_vars, or -1 when there is none.
 */
template <NodeType node>
int_t get_max_initial(const trefs& io_vars);

/**
 * @brief Return the free variables and captures of @p n, deduplicated
 * and sorted by `subtree_less`, excluding bound occurrences and the
 * offset variables inside io_vars; entries are stored without right
 * siblings. The result lives in a per-tree cache, so the reference
 * stays valid until that cache is cleared. A null @p n, or one that is
 * neither `bf` nor `wff`, yields a static empty vector.
 */
template <NodeType node>
const trefs& get_free_vars(tref n);

/// A cached answer of `get_free_vars`: a `trefs` that names its nodes to the
/// collector. The free variables are stored without right siblings, so one of
/// them can be a node that nothing but the cache holds (the `k` of `f[k-1]`
/// has the shift beside it, and its trimmed copy is a node of its own). A tree
/// cache walks no plain `trefs` value (the parser's utility/tree.h), so a sweep
/// freed such a node under the entry of a live formula, and the next
/// `get_free_vars` handed the freed node out.
struct free_vars_list : trefs {
	free_vars_list() = default;
	free_vars_list(const trefs& v) : trefs(v) {}
	free_vars_list(trefs&& v) : trefs(std::move(v)) {}
	void for_each_tref(auto&& f) const { for (tref t : *this) f(t); }
};

/// Where a node's free variables are kept.
template <NodeType node>
using free_vars_cache_t = subtree_unordered_map<node, free_vars_list>;

/**
 * @brief The free variables of @p n if `get_free_vars` has already answered
 * for it, and null otherwise.
 *
 * A read-only lookup: it computes nothing, walks nothing and stores nothing.
 * It answers under the same key convention as `get_free_vars`, so a `bf` or
 * `wff` wrapper and what it wraps share one answer, and a null @p n or one
 * that is neither `bf` nor `wff` yields null. The pointer is into the same
 * cache and is subject to the same rule: it must not be held across a
 * collection.
 */
template <NodeType node>
const trefs* cached_free_vars(tref n);

/**
 * @brief The names of the free variables of @p fm, sorted and without
 * repeats: the variables (get_free_vars) that are neither a stream
 * (`o1[t]`, `i1[0]`) nor an uninterpreted constant (`<:x>`). A variable
 * that occurs only in the offsets of a call (`f[n](..)`) indexes it and is
 * left out; a member of a tuple variable `x` (flattened to `x.a`) is named
 * by `x`, and a member of a tuple constant `<:p>` (flattened to `:p.a`) is
 * a constant. A term or reference is read through its formulas and terms.
 *
 * A specification has none (README, "Variables and uninterpreted
 * constants").
 */
template <NodeType node>
std::vector<std::string> free_variable_names(tref fm);

/**
 * @brief The names of the free variables (free_variable_names) of the
 * specification @p spec as written: of its main formula, and of the body of
 * each definition the main formula calls, directly or through another
 * definition, less the variables of the definition's head. An applied
 * name in term position without a definition counts too. The definitions
 * are those of @p spec (a spec root) and @p defs (head, body).
 */
template <NodeType node>
std::vector<std::string> spec_free_variable_names(tref spec,
	const std::vector<std::pair<tref, tref>>& defs = {});

/// Keep one use for the advice when a function is the only free name.
template <NodeType node>
struct specification_variables {
	std::vector<std::string> names;
	tref function = nullptr;
	bool function_in_body = false;
	bool empty() const { return names.empty(); }
};

template <NodeType node>
specification_variables<node> variables_as_written(tref spec,
	const std::vector<std::pair<tref, tref>>& defs);

template <NodeType node>
std::string spec_free_variables_message(const specification_variables<node>& vars,
	bool formula = false, bool over_time = false, tref written = nullptr);

template <NodeType node>
std::vector<rr_sig> calls_in(tref n);
template <NodeType node>
std::vector<rr_sig> calls_at_any_depth(tref n, bool& all);
template <NodeType node>
bool holds_tau_value(tref fm);

// A definition as its head and body.
template <NodeType node>
using call_definitions = std::vector<std::pair<tref, tref>>;

template <NodeType node, typename calls_of_t = decltype(&calls_in<node>)>
std::vector<size_t> definitions_reached(std::vector<rr_sig> calls,
	const call_definitions<node>& defs, calls_of_t calls_of = &calls_in<node>,
	const trefs& local = {});

template <NodeType node>
call_definitions<node> called_definitions(tref fm,
	const call_definitions<node>& all);

/**
 * @brief The heads of the definitions of @p fm, a spec root; none for
 * anything else.
 */
template <NodeType node>
trefs stated_heads(tref fm);
template <NodeType node>
std::vector<rr_sig> own_definition_heads(tref fm);

/**
 * @brief The definitions of @p registered that @p fm, a formula, a term or
 * a spec root, calls, and those their bodies call, also in the constants
 * of type tau. A definition the spec states itself takes precedence.
 */
template <NodeType node>
rewriter::rules registered_definitions_called(tref fm,
	const rewriter::rules& registered);

/**
 * @brief The error of a command whose formula has the free variables @p names
 * (not empty), a specification command or, with @p formula, `sat`, `unsat` or
 * `valid`: it names each one and says how to write it instead. With
 * @p over_time the formula has a temporal operator or a stream: a quantifier
 * in front of one is decided only for a type with finitely many values. It
 * begins with what the typed text shows (free_variable_word_note): somebody
 * who wrote `eventually` has to be told about that word, not about the
 * variables a, e, l, n, t, u, v and y.
 */
inline std::string spec_free_variables_message(
	const std::vector<std::string>& names, bool formula = false,
	bool over_time = false, bool functions = false)
{
	std::string list, uconsts;
	for (const auto& n : names) {
		if (!list.empty()) list += ", ";
		list += n;
		if (!functions) {
			if (!uconsts.empty()) uconsts += ", ";
			uconsts += "<:" + n + ">";
		}
	}
	const bool one = names.size() == 1;
	std::string m = functions
		? list + " are free variables. Bind each name where it occurs or define the functions."
		: formula && over_time
		? list + (one ? " is a free variable: write " : " are free variables: write ")
			+ uconsts + (one ? " for an uninterpreted constant, which has one "
				"value for the whole trace, or quantify it"
				: " for uninterpreted constants, which have one value for the "
				"whole trace, or quantify them")
			+ " inside the temporal operator, as in `always (ex " + list
			+ " ...)`."
		: formula
		? list + (one ? " is a free variable: quantify it, as in `ex "
				: " are free variables: quantify them, as in `ex ")
			+ list + " ...` or `all " + list + " ...`, or write " + uconsts
			+ (one ? " for an uninterpreted constant."
				: " for uninterpreted constants.")
		: one
		? list + " is a free variable. A specification cannot have one: "
			"write " + uconsts + " for an uninterpreted constant, or "
			"bind " + list + " with a quantifier."
		: list + " are free variables. A specification cannot have "
			"them: write " + uconsts + " for uninterpreted constants, "
			"or bind " + list + " with quantifiers.";
	// `X` and `Y` are often meant as next and previous operators, which
	// Tau does not have (warn_next_operator_names says so where the
	// formula is decided; here the command refuses it first)
	for (const auto& n : names)
		if (n == "X") m += " X is not an operator: the value of a stream "
			"at the next step is a forward index such as o1[t+1].";
		else if (n == "Y") m += " Y is not an operator: the value of a "
			"stream at the previous step is a lookback such as o1[t-1].";
	// `bot:qint` without braces is the product of the variables b, o and t
	// (one variable `bot` without charvar), not the least element, which is
	// written `{bot}:qint`: say so when the names spell one of the words
	const std::set<std::string> given(names.begin(), names.end());
	auto spells = [&given](std::string_view w) {
		if (given.contains(std::string(w))) return true;
		for (char c : w)
			if (!given.contains(std::string(1, c))) return false;
		return true;
	};
	for (std::string_view w : { "bottom", "bot", "top" })
		if (spells(w)) {
			m += " `" + std::string(w) + "` written without braces is read "
				"as variables: the least and the greatest element are "
				"written {bot}:T and {top}:T.";
			break;
		}
	if (const std::string note = free_variable_word_note(names);
		!note.empty()) m = note + " " + m;
	return m;
}

/**
 * @brief The error of a command that takes a formula and was given @p t, a
 * term, a spec root whose main is one, or null: it names the term and says
 * that a formula compares values.
 */
template <NodeType node>
std::string no_formula_message(tref t) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	const std::string message(messages::invalid_formula);
	if (t && tau::get(t).is(tau::spec))
		t = tt(t) | tau::main | tau::bf | tt::ref;
	if (!t || !tau::get(t).is(tau::bf)) return message;
	if (const std::string note = operator_on_value_note(); !note.empty())
		return message + ": " + note;
	const std::string e = truncate_for_message(tau::get(t).to_str());
	return message + ": " + e + " is a value, and a formula compares "
		"values, as in " + (e.size() <= 40 ? e : "x") + " = 0";
}

/**
 * @brief Partition @p fms into the connected groups of formulas linked by
 * a shared free variable of @p vars, preserving the order of @p fms.
 */
template <NodeType node>
std::vector<trefs> group_by_shared_vars(const trefs& fms, const trefs& vars);

/**
 * @brief True if @p n contains an io_var (any offset form, constant
 * positions included) or, lacking one, a `constraint`.
 */
template <NodeType node>
bool has_temp_var(tref n);

/**
 * @brief Report (as a warning in the result) a Tau-formula BA constant in
 * @p fm that is not closed, i.e. still has free variables. A constant not
 * converted yet (BA constant id 0) is skipped.
 * @return true when an open constant is found; the error of `is_closed`
 * on failure.
 */
template <NodeType node>
result<bool> has_open_tau_fm_in_constant(tref fm);

/**
 * @brief Whether a temporal quantifier nested inside another is invalid
 * in @p fm: always false, since full LTL lets temporal quantifiers nest
 * freely.
 */
template <NodeType node>
bool invalid_nesting_of_temp_quants(tref fm);

/**
 * @brief True when @p n is a data quantifier over time: `all` or `ex` (the
 * wff around it) binding a variable, whose scope holds a temporal operator
 * of LTL (G, F, U, R, W, S, T) and no semantic negation (-). Its variable has one value in the whole scope, at every
 * step the operators there read.
 */
template <NodeType node>
bool is_quantifier_over_time(tref n);

/**
 * @brief True when @p n is a data quantifier over time
 * (is_quantifier_over_time) whose variable's type has finitely many values
 * that its algebra lists (pack_first_value): bool and bv[n]. The
 * conjunction (`all`) or disjunction (`ex`) of its scope over those values
 * is the quantifier itself.
 */
template <NodeType node>
bool is_finite_quantifier_over_time(tref n);

/**
 * @brief @p fm with each data quantifier over time (is_quantifier_over_time)
 * moved inward by the exchanges that hold on every trace, whatever the type:
 * `all x G φ` is `G all x φ` and `ex x F φ` is `F ex x φ`; `all` distributes
 * over `&&` and `ex` over `||`; an operand of `&&` or `||` without x leaves
 * the scope; a quantifier whose variable does not occur in its scope is
 * dropped; `all` goes to the left of U, W and S and to the right of R and T,
 * `ex` to the other side, when the other operand does not read x. `all x F φ`
 * and `ex x G φ` are not exchanges.
 *
 * A quantifier goes away when its scope says what the value is: with `x = s`
 * beside the rest, where s does not change in time or the rest reads x at the
 * current step only, and with @p keep also with `G (x = v && φ)`, which says
 * that x is v now and that v keeps its value (`G (v[t+1*] = v[t] && φ)` with v
 * for x). `all` is the dual. Only the pass that reads a formula first keeps
 * values, as the start of a statement and the end of a trace are settled there.
 * A part of the scope that holds a temporal operator, does not read x and stands
 * under Boolean connectives alone has one truth value for all x, so the
 * quantifier is decided for both, as in `ex x (o1[t] = x <-> F φ)`; not over a
 * type of finitely many values, which are listed.
 *
 * A quantifier that none of this removes stays. One whose scope has no temporal
 * operator left is left to quantifier elimination. @p fm itself when nothing moves.
 */
template <NodeType node>
tref commute_quantifiers_over_time(tref fm, bool keep = false);

/**
 * @brief True when @p fm has a temporal quantifier and some part of it,
 * past the Boolean connectives, is not in the scope of one; the report
 * (info) names that part. The check reads @p fm after
 * commute_quantifiers_over_time, and a data quantifier over time of
 * finitely many values (is_finite_quantifier_over_time) counts as a
 * connective: it is the conjunction or disjunction of its instances.
 */
template <NodeType node>
result<bool> missing_temp_quants(tref fm);

/**
 * @brief Report a non-temporal quantifier in @p fm whose bound variable
 * occurs free inside a temporal quantifier in its scope: a plain binding
 * may not reach across a temporal quantifier. The answer is true when the
 * formula has the problem; the report names the variable and the quantifier.
 */
template <NodeType node>
result<bool> invalid_nesting_of_quants(tref fm);

/**
 * @brief Report a recurrence-relation reference in @p fm carrying a
 * negative integer offset.
 * @return true when one is found, with an info naming the reference.
 */
template <NodeType node>
result<bool> has_negative_offset(tref fm);

/**
 * @brief Aggregate front-end validity gate: true when any of
 * invalid_nesting_of_quants, has_open_tau_fm_in_constant,
 * invalid_nesting_of_temp_quants, missing_temp_quants or
 * has_negative_offset rejects @p fm.
 * Each check that rejects records a warning naming the offending part.
 * Fails when a check that can fail does.
 */
template <NodeType node>
result<bool> has_semantic_error(tref fm);

/**
 * @brief Rewrite `G(A && G(B))` to `G(A) && G(B)`, recursively, so a
 * parse of `G(A) && G(B)` reads back as written. Returns @p fm unchanged
 * when there is nothing to rewrite; a null @p fm is returned as is.
 */
template <NodeType node>
tref unnest_nested_always(tref fm);

/**
 * @brief True when @p n is a temporal operator other than the past ones
 * (S, T): G, F, U, R or W.
 */
template <NodeType node>
bool is_future_temporal_quantifier(tref n);

/**
 * @brief always_of_bare_conjuncts_with on each outermost formula of @p fm that
 * has a future temporal operator. Returns @p fm unchanged when there is
 * nothing to rewrite; a null @p fm is returned as is. No implicit always is
 * read into a formula, and a bare conjunct is read at step 0: the parse
 * applies it only to check a fragment, a formula given back as written that
 * gets its time scope where it is used.
 */
template <NodeType node>
tref scope_bare_clauses(tref fm);

/**
 * @brief Rewrite every forward reference `x[t+k]` of @p fm into lookbacks.
 *
 * Each top-level clause is read k steps later, its streams k steps further
 * back and its time constraints k steps later, where k is its furthest
 * forward reference; the `always` clauses, which share one start, move
 * together, also one with a temporal operator in its body when the formula
 * has a future operator (without one, a conjunct with since or trigger is a
 * clause of its own, read from its own lookback). A clause starts
 * at its deepest lookback, so it keeps its meaning. A since or trigger in a
 * delayed clause keeps to the steps it read before: the steps the delay adds
 * before them stand for steps before step 0, where a since finds no witness
 * and a trigger asks nothing. Run after scope_bare_clauses. An error for a
 * forward reference in the offsets of a reference, for one in a clause with
 * E over inputs, and for one in a clause with since or trigger under E or A.
 * A specification that states definitions keeps them, and the formulas that
 * call one, as written: nso_rr_apply delays the formula once its calls are
 * expanded, as the same formula written in place (a formula without a call
 * whose future operator a call brought in gets the bare conjuncts beside it
 * scoped as `always` first, as scope_bare_clauses does at parse). An error for a formula with
 * since or trigger and no future operator of its own that calls a
 * registered definition with one. For a command line
 * (defer_past_forward_shift) a formula with a clause with since or trigger
 * that reads ahead, a formula that calls a definition, and the body of a
 * definition are returned as written, for the command that takes the formula
 * to shift once its calls are expanded. A starred lookback `x[t-k*]` becomes
 * the plain `x[t-k]` where its comparison, or the body of the always
 * statement that holds it, reads k or more steps back with a plain read, so
 * that its clause starts at step k or later all the same; an error for any
 * other starred lookback, and for a starred negative position `x[-k*]`.
 * A quantifier whose value a stream keeps, `ex x G (o1[t] = x)`, is replaced by
 * that stream first, `G (o1[t+1] = o1[t])`, except for a command that gives the
 * formula back as written (quantified_values_as_written).
 */
template <NodeType node>
result<tref> shift_forward_references(tref fm);

/**
 * @brief The formula @p c marked as the condition under which the comparison
 * beside it has a value, or with @p mark false without the mark. `overflow off`
 * writes `x / y = z` as `x / y = z && y != 0`: the comparison alone is decided by
 * the steps it reads outside the trace, not `y != 0` for itself. The mark is on
 * a formula as it is typed. Once its starred reads are decided, and its
 * constraints written, it has none (conditions_unmarked): the condition is a
 * formula like the same one written by the user.
 */
template <NodeType node>
tref condition_of_comparison(tref c, bool mark = true);

/// A conversion that needs a domain check when its function is expanded.
template <NodeType node>
inline bool is_partial_cast(tref x) {
	const auto& t = tree<node>::get(x);
	return t.is(tree<node>::bf_cast) && t.value.data == cast_partial;
}

template <NodeType node>
bool holds_partial_cast(tref fm) {
	using tau = tree<node>;
#ifdef TAU_CACHE
	using cache_t = subtree_unordered_map<node, bool>;
	static cache_t& cache = tau::template create_cache<cache_t>();
	if (auto it = cache.find(fm); it != cache.end()) return it->second;
#endif
	const bool found = tau::get(fm).find_top(is_partial_cast<node>) != nullptr;
#ifdef TAU_CACHE
	cache.emplace(fm, found);
#endif
	return found;
}

/// Check an expanded term on its own, or constrain each atom of a
/// formula while the predicates that receive the terms still stand.
template <NodeType node>
result<tref> guard_partial_casts(tref fm);

/// The order to keep until its operands are typed, or null if ready to fold.
template <NodeType node>
tref pending_order(tref op);

/// Both the meet and join over a variable need a value at every argument.
template <NodeType node>
inline tref condition_under_binder(tref x, tref g) {
	using tau = tree<node>;
	for (tref y : get_free_vars<node>(g))
		if (tau::subtree_equals(y, x)) return tau::build_wff_all(x, g, false);
	return g;
}

/// Whether @p c is marked by condition_of_comparison.
template <NodeType node>
bool is_condition_of_comparison(tref c);

/// @p fm without the marks of condition_of_comparison.
template <NodeType node>
tref conditions_unmarked(tref fm);

struct step_missing;

/// Which reads guard_reads_outside_trace guards, and what it is told of them.
template <NodeType node>
struct trace_guards {
	/// Over infinite traces: only a starred read back is decided. A plain one of a
	/// step that does not exist is left open, and there is no end.
	bool infinite = false;
	/// Of an update, read over infinite traces: the steps that do not exist.
	const step_missing* update = nullptr;
	/// The reads past the end of the trace too, not only those before step 0.
	bool past_end = true;
	/// Only the comparisons that pack_lower_readings writes otherwise.
	bool lowered_only = false;
	/// Also a formula that calls a definition, whose arguments read no other
	/// step: the body of a recurrence, which is unfolded and folded round by
	/// round.
	bool with_calls = false;
	/// Formulas in it that are read over infinite traces.
	const std::set<tref>* over_infinite = nullptr;
	/// The types of the streams, by name, for a formula without types.
	const std::map<std::string, size_t>* types = nullptr;
	/// Refuse an order between floating-point values that is written over the
	/// bits already and has no constraint: of a formula read over infinite
	/// traces, where no comparison gets one.
	bool refuse_orders_over_bits = false;
	/// Name the plain reads whose missing step decides the answer.
	bool warn = false;
};

/**
 * @brief The formula @p fm, read over finite traces, with the constraint
 * beside each comparison that the steps it reads exist, so that its value where
 * they do not is fixed whatever is folded later. @p fm itself while
 * reads_as_written is set. The definitions @p fm states, and a formula that
 * calls one, are left alone: a comparison of the body that reads an argument
 * is there once the call is expanded (nso_rr_apply).
 *
 * With trace_guards::refuse_orders_over_bits an error for an order between
 * floating-point values: it is written over the bits already, where
 * `x >= {0.0}` and `x > {-0.0}` are one formula, and only the first of them is
 * true where the value is missing.
 */
template <NodeType node>
result<tref> guard_reads_outside_trace(tref fm,
	const trace_guards<node>& g = {});

/// The error of trace_guards::refuse_orders_over_bits.
inline constexpr const char order_over_bits_message[] =
	"over finite traces an order between floating-point values that reads "
	"another step is taken only as it is typed, not out of a formula read "
	"under `ltl-semantics infinite` and not by substitution: type it again";

/// The error of trace_guards::refuse_orders_over_bits for @p fm, when it has one.
template <NodeType node>
result<void> refuse_orders_over_bits(tref fm);

/**
 * @brief guard_reads_outside_trace(@p fm, @p g), and the comparisons of each
 * formula it does not leave alone written over the types the engines know
 * (pack_lower_readings). Over finite traces type inference leaves the
 * comparisons for this: written so before, they no longer say what was asked.
 */
template <NodeType node>
result<tref> comparisons_over_finite(tref fm, const trace_guards<node>& g = {});

/// Whether comparisons must wait for the domain of a conversion, the steps
/// a definition reads over finite traces or a definition in an enclosing text.
template <NodeType node>
bool waits_for_expansion(tref fm);

/// @p fm built again with the hooks, which fold it, but for its definitions and
/// the formulas that call one when it waits_for_expansion.
template <NodeType node>
tref reget_read_now(tref fm);

/// reget_read_now(@p fm) with canonical quantifier ids.
template <NodeType node>
tref reget_canonized(tref fm);

/**
 * @brief The formula @p fm, which a decision or a run takes from step 0, with
 * each statement that reads ahead delayed by itself (delay_alone) and started at
 * step 0 again, since a delayed statement reads back. With one delay for all, a
 * rule beside one that reads k steps ahead would remember k steps of its own
 * streams, and would speak of a step already played, where an update takes it
 * away. @p fm itself when it reads nothing ahead, still holds a call, or has a
 * statement that cannot be delayed so. With @p mark a read before step 0 that
 * stays open becomes a mark (zero_open_mark) and does not refuse the formula.
 */
template <NodeType node>
result<tref> delay_and_start(tref fm, bool mark = false);

/**
 * @brief The formula @p fm, which a decision or a run takes over infinite
 * traces, with every statement started at step 0, as
 * shift_forward_references starts a formula a command written on its line
 * takes: rewritten so that the start the engine gives each clause does not
 * matter, or an error when the rule is not decided for it. Run after
 * scope_bare_clauses and before any shift. @p fm is returned as is when
 * there is nothing to rewrite.
 */
template <NodeType node>
result<tref> start_at_step_zero(tref fm);

/**
 * @brief The formula @p fm of a constant of type tau as a decision reads it:
 * started at step 0 (start_at_step_zero), as the same formula is as a
 * specification.
 *
 * A decision starts each clause at the deepest lookback of its statements, so
 * `always o3[t] = 1` beside `always ([t > 0] -> o1[t] = o1[t-1])` would be
 * asked from step 1 on, and `{ A && B }:tau` would hold more programs than
 * `{ A }:tau & { B }:tau`. `x[t-k]` at a step u < k is the read `x[u-k]` of a
 * fixed step before step 0, a value of the past: so the formula at step 0
 * says of the past what it says of any step before, and formulas that are
 * equivalent stay so once started. An error for a formula the start is not
 * written out for (a capture beside a read back, a read further back than
 * zero_start_max_lookback): read from another step it would be another value.
 * A formula read over finite traces is returned as it is: there each
 * comparison says itself whether the step it reads exists
 * (guard_reads_outside_trace).
 */
template <NodeType node>
result<tref> constant_at_step_zero(tref fm);

} // namespace idni::tau_lang

#include "dict.h"      // string pool accessed with dict() functions
#include "rr.h"        // recurrence relations structure
#include "ba_types.h"  // ba types dictionary

namespace idni::tau_lang {
	// Defined in tau_bdd.h. A BDD-backed term keeps its BDD in the store, so
	// a `BDD_ID` node's hash and order, find_biggest_var_id, get_free_vars
	// and substitute read it there; substitute also writes one.
	template <NodeType node> struct tau_term_bdd_handle;
	template <NodeType node> struct tau_term_bdd;
} // namespace idni::tau_lang

#include "tau_tree_builders.h"

#include "ba_types_inference.h"

#include "io_context.h"

// ADT type registry declarations. adt_types.tmpl.h (which needs the
// traverser and select_all, not yet defined here) is included further below,
// next to tau_tree_from_parser.tmpl.h -- see adt_types.h's file header.
#include "adt/adt_types.h"
// ADT flattener declarations; same split as adt_types.h/.tmpl.h, for the
// same reason -- see adt_flatten.h's file header.
#include "adt/adt_flatten.h"

#include "tau_tree_node.tmpl.h"
#include "tau_tree_traverser.tmpl.h"
#include "tau_tree_printers.tmpl.h"
#include "tau_tree_queries.tmpl.h"

#include "tau_tree_extractors.tmpl.h"  // TODO rename this file to proper name?
// Must come after tau_tree_extractors.tmpl.h: substitute's occurrence guard
// is get_free_vars.
#include "tau_tree_substitute.tmpl.h"
#include "tau_tree_from_parser.tmpl.h"

// Must come after tau_tree_from_parser.tmpl.h: adt_types.tmpl.h uses the
// traverser (`tt`) and `select_all`, defined earlier in this same block
// (tau_tree_traverser.tmpl.h, tau_tree_queries.tmpl.h). See adt_types.h's
// file header for why this is split from its own include.
#include "adt/adt_types.tmpl.h"
// adt_flatten.tmpl.h uses adt_registry (just included above), the traverser,
// is<node,...>, and tree<node>::build_* (declared in tau_tree.h, included at
// the top of this file, with tau_tree_builders.h/.tmpl.h already pulled in
// via tau_tree_builders.h above) -- see adt_flatten.h's file header.
#include "adt/adt_flatten.tmpl.h"

#include "hooks.h"

#include "tau_spec.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "tau_tree"

namespace idni::tau_lang {

// -----------------------------------------------------------------------------
// Tau tree templates implementation

//------------------------------------------------------------------------------
// handles

template <NodeType node>
tref tree<node>::get() const { return base_t::get(); }

template <NodeType node>
const tree<node>& tree<node>::get(const tref id) {
	static_assert(sizeof(tree) == sizeof(bintree<node>),
		"a tree is viewed in place of its node, so it adds no bytes");
	DBG(assert(id != nullptr);)
	return (const tree&) base_t::get(id);
}

template <NodeType node>
const tree<node>& tree<node>::get(const htref& h) {
	return (const tree&) base_t::get(h);
}

template <NodeType node>
htref tree<node>::geth(tref h) {
	DBG(assert(h != nullptr);)
	return base_t::geth(h);
}

template <NodeType node>
size_t tree<node>::m_size() {
	return bintree<node>::M().size();
}

template <NodeType node>
trefs tree<node>::select_top(const auto& query) const {
	trefs selected;
	size_t visited = 0;
	// visit_unique passes no node equal (lcrs_tree::subtree_equals) to one
	// it passed before, which is the equality the library's select_top
	// searches the selected nodes by: no search is needed
	auto select = [&query, &selected, &visited](tref n) {
		if (++visited % size_t{ limits_poll_period } == 0) check_limits();
		if (!query(n)) return true;
		selected.push_back(n);
		return false;
	};
	pre_order<node>(get()).visit_unique(select);
	return selected;
}

template <NodeType node>
void tree<node>::clear_caches() {
	std::unique_lock lock(bintree<node>::mutex());
	for (const auto& cb : bintree<node>::gc_callbacks) cb({});
}

template <NodeType node>
htref tree<node>::geth(const tree& n) {
	return geth(n.get());
}

//------------------------------------------------------------------------------
// creation with tref childs

// A constant node is a pool id under a type, and a node value takes any
// pair: every node the tree makes passes here (get_raw, get, replace_value),
// and a pair the pool would not have interned is no node (nullptr), in every
// build. The id of a qint interval under qlt printed as a qlt set.
template <NodeType node>
static bool constant_node_fits(const node& v) {
	return v.nt != tree<node>::ba_constant || v.data == 0
		|| ba_constants<node>::fits(v.get_ba_constant_id(), v.ba_type);
}

// Every node built is a poll of the limits of the command (global_limits.h):
// the work of a command builds nodes as it goes, so it ends at a limit.
template <NodeType node>
tref tree<node>::get_raw(const node& v, const tref* ch, size_t len, tref r) {
	if (!constant_node_fits<node>(v)) return nullptr;
	poll_limits();
	return base_t::get_raw(v, ch, len, r);
}

template <NodeType node>
tref tree<node>::get(const node& v) {
	return get(v, (const tref*) nullptr, 0, nullptr);
}

template <NodeType node>
tref tree<node>::get(const node& v, tref ch) {
	return get(v, &ch, 1);
}

template <NodeType node>
tref tree<node>::get(const node& v, tref ch1, tref ch2) {
	return get(v, { ch1, ch2 });
}

template <NodeType node>
tref tree<node>::get(const node& v, const tref* ch, size_t len, tref r) {
	if (!constant_node_fits<node>(v)) return nullptr;
	poll_limits();
	// Types belong to the tree even when rewriting is off. A wrapper
	// takes its value's type, a Boolean operator or comparison the common
	// type of its operands. Arithmetic and conversions get their working
	// types explicitly. An offset, a binder or a call's arguments never
	// supply the type of the result.
	auto inherited = [&]() -> size_t {
		if (v.ba_type || !len) return 0;
		switch (v.nt) {
		case bf: case ref_arg: case bf_ref: {
			const auto& c = tau::get(ch[0]);
			// A raw call can be a pattern. The reference and the
			// enclosing term carry separate constraints until typed.
			if (c.is(bf_ref) && !base_t::use_hooks) return 0;
			// A written destination alone does not type the source.
			if (c.is(bf_cast) && c.has_child() && !c.first_tree().get_ba_type())
				return 0;
			return c.get_ba_type();
		}
		case bf_fall: case bf_fex:
			return tau::get(ch[len - 1]).get_ba_type();
		case bf_and: case bf_or: case bf_xor: case bf_neg:
		case bf_nand: case bf_nor: case bf_xnor:
		case bf_eq: case bf_neq: case bf_lt: case bf_nlt:
		case bf_lteq: case bf_nlteq: case bf_gt: case bf_ngt:
		case bf_gteq: case bf_ngteq: case bf_interval: case bf_float_test: {
			const size_t type = tau::get(ch[0]).get_ba_type();
			for (size_t i = 1; type && i < len; ++i)
				if (tau::get(ch[i]).get_ba_type() != type) return 0;
			return type;
		}
		default: return 0;
		}
	};
	const size_t type = inherited();
	auto build = [&](const node& value) {
		// A numeric shift n - k is an index. Even without rewriting
		// it must reach the base case of an indexed definition.
		if (!base_t::use_hooks) return v.nt == tau::shift && len == 2
			? get_hook<node>::shift(value, ch, len, r) : get_raw(value, ch, len, r);
		if (!base_t::is_hooked()) base_t::set_hook(
			[](const node& v, const tref* ch, size_t len, tref r) {
				return get_hook<node>{}(v, ch, len, r);
			});
		// Call the same hook directly without taking the hook lock again.
		return get_hook<node>{}(value, ch, len, r);
	};
	return type ? build(v.ba_retype(type)) : build(v);
}

// A new right sibling or a new value builds a node in the base store
// (bintree<T>::get), which never comes back through get above: each
// polls here, or a rewrite made of these alone would never stop at a limit.
template <NodeType node>
tref tree<node>::get(tref n, tref r) {
	poll_limits();
	return base_t::get(n, r);
}

template <NodeType node>
tref tree<node>::replace_value(const node& v) const {
	if (!constant_node_fits<node>(v)) return nullptr;
	poll_limits();
	return base_t::replace_value(v);
}

template <NodeType node>
tref tree<node>::get(const node& v, const trefs& ch, tref r) {
	return get(v, ch.data(), ch.size(), r);
}

template <NodeType node>
tref tree<node>::get(const node& v, const std::initializer_list<tref>& ch, tref r) {
	return get(v, std::data(ch), ch.size(), r);
}

//------------------------------------------------------------------------------
// creation with node childs

template <NodeType node>
tref tree<node>::get(const node& v, const node& child) {
	return get(v, get(child));
}

template <NodeType node>
tref tree<node>::get(const node& v, const node& ch1, const node& ch2)
{
	return get(v, get(ch1), get(ch2));
}

template <NodeType node>
tref tree<node>::get(const node& v, const node* ch, size_t len, tref r)
{
	trefs nch;
	for (size_t i = 0; i < len; ++i) nch.push_back(get(ch[i]));
	return get(v, std::data(nch), len, r);
}

template <NodeType node>
tref tree<node>::get(const node& v, const std::vector<node>& ch, tref r)
{
	return get(v, ch.data(), ch.size(), r);
}

template <NodeType node>
tref tree<node>::get(const node& v, const std::initializer_list<node>& ch, tref r)
{
	return get(v, std::data(ch), ch.size(), r);
}

//------------------------------------------------------------------------------
// creation of node::type and children

template <NodeType node>
tref tree<node>::get(const node::type& nt) { return get(node(nt)); }

template <NodeType node>
tref tree<node>::get(const node::type& nt, tref ch) {
	return get(node(nt), ch);
}

template <NodeType node>
tref tree<node>::get(const node::type& nt, tref ch1, tref ch2) {
	return get(node(nt), ch1, ch2);
}

template <NodeType node>
tref tree<node>::get(const node::type& nt, const tref* ch, size_t len, tref r) {
	return get(node(nt), ch, len, r);
}

template <NodeType node>
tref tree<node>::get(const node::type& nt, const trefs& ch, tref r) {
	return get(node(nt), ch, r);
}

template <NodeType node>
tref tree<node>::get(const node::type& nt,
	const std::initializer_list<tref>& ch, tref r)
{
	return get(node(nt), ch, r);
}

template <NodeType node>
tref tree<node>::get(const node::type& nt, const std::string& str) {
	return get(node(nt, dict(str)));
}

template<NodeType node>
tref tree<node>::get_typed(const typename node::type& nt, size_t ba_type_id) {
	return get(node::ba_typed(nt, ba_type_id));
}

template<NodeType node>
tref tree<node>::get_typed(const typename node::type& nt, tref ch,
	size_t ba_type_id) {
	return get(node::ba_typed(nt, ba_type_id), ch);
}

template<NodeType node>
tref tree<node>::get_typed(const typename node::type& nt, tref ch1, tref ch2,
	size_t ba_type_id) {
	return get(node::ba_typed(nt, ba_type_id), ch1, ch2);
}

template<NodeType node>
tref tree<node>::get_typed(const typename node::type& nt, const tref* ch,
			size_t len, size_t ba_type_id, tref r) {
	return get(node::ba_typed(nt, ba_type_id), ch, len, r);
}

template<NodeType node>
tref tree<node>::get_typed(const typename node::type& nt, const trefs& ch,
			size_t ba_type_id, tref r) {
	return get(node::ba_typed(nt, ba_type_id), ch, r);
}

template<NodeType node>
tref tree<node>::get_typed(const typename node::type& nt,
			const std::initializer_list<tref>& ch, size_t ba_type_id, tref r) {
	return get(node::ba_typed(nt, ba_type_id), ch, r);
}

template<NodeType node>
tref tree<node>::get_typed(const typename node::type& nt,
	const std::string& str, size_t ba_type_id) {
	return get(node(nt, dict(str), true, ba_type_id));
}

//------------------------------------------------------------------------------
// terminals

template <NodeType node>
tref tree<node>::get_num(uint64_t n) {
	return get(node(tree<node>::num, n));
}

template <NodeType node>
tref tree<node>::get_integer(int_t n) {
	return get(node(integer, node::integer_data(n)));
}

// constants

// The error of a constant the pool refused for the type @p ba_type_id
// (ba_constant_fits_type), in @p r. Any result type: the callers that wrap
// a constant with build_bf_ba_constant return their own.
template <NodeType node, typename T>
result<T> not_a_value_of_type(result<T>& r, size_t ba_type_id) {
	auto nm = r.merge_take(ba_types<node>::name(ba_type_id));
	return r.with_error(code::type_error,
		"the constant is not a value of its type",
		{{label::type_name, nm.value_or(std::string())}});
}

template <NodeType node>
tref tree<node>::get_ba_constant(const constant& constant, tref type_tree)
{
	return ba_constants<node>::get(constant,
				       get_ba_type_id<node>(type_tree));
}

template <NodeType node>
tref tree<node>::get_ba_constant(const constant& constant, size_t ba_type_id)
{
	return ba_constants<node>::get(constant, ba_type_id);
}

template <NodeType node>
result<tref> tree<node>::get_ba_constant(
	const std::string& constant_source,
	tref type_tree)
{
	return get_ba_constant_from_source(dict(constant_source),
		get_ba_type_id<node>(type_tree));
}

template <NodeType node>
result<tref> tree<node>::get_ba_constant_from_source(
	size_t constant_source_sid,
	size_t ba_type_id)
{
	result<tref> r;
	TAU_TRY(tref type_tree, ba_types<node>::type_tree(ba_type_id));
	DBG(assert(ba_type_id > 0);)

	auto parsed = ba_constants<node>::get(dict(constant_source_sid),
		type_tree);
	// neither a value nor an error: no algebra of the pack owns the type
	const bool unowned = !parsed.has_value() && !parsed.has_error();
	auto cnst = r.merge_take(std::move(parsed));
	if (!cnst) {
		auto nm = r.merge_take(ba_types<node>::name(ba_type_id));
		const std::string value(dict(constant_source_sid));
		const std::string type_name = nm.value_or(std::string());
		// the types of the pack only say something when the type is not
		// one of them
		if (unowned) return r.with_error(code::parse_error,
			messages::constant_of_type_failed,
			{{label::value, value}, {label::type_name, type_name},
			 {label::expected, std::string(node::ba::types_joined())}});
		return r.with_error(code::parse_error,
			messages::constant_of_type_failed,
			{{label::value, value}, {label::type_name, type_name}});
	}
	tref value = get_ba_constant(cnst->first, type_tree);
	if (!value) return not_a_value_of_type<node>(r, ba_type_id);
	return r.with_value(value);
}

template <NodeType node>
result<tref> tree<node>::get_ba_constant(size_t constant_id, size_t ba_type_id) {
	result<tref> r;
	TAU_TRY(auto c, ba_constants<node>::get_shared(constant_id));
	// the pool refuses a constant its type does not hold: a qint
	// interval's id given the type qlt is no qlt value
	tref value = get_ba_constant(*c, ba_type_id);
	if (!value) return not_a_value_of_type<node>(r, ba_type_id);
	return r.with_value(value);
}

template <NodeType node>
tref tree<node>::get_ba_constant(
	const std::pair<constant, tref>& typed_const)
{
	return get_ba_constant(typed_const.first,
			       get_ba_type_id<node>(typed_const.second));
}

template <NodeType node>
tref tree<node>::get_ba_constant(
	const std::optional<std::pair<constant, tref>>& typed_const)
{
	if (!typed_const) return nullptr;
	return get_ba_constant(typed_const.value());
}


// -----------------------------------------------------------------------------
// children

template <NodeType node>
size_t tree<node>::children_size() const {
	return base_t::children_size();
}

template <NodeType node>
bool tree<node>::get_children(tref *child, size_t& len) const {
	return base_t::get_children(child, len);
}

template <NodeType node>
tref_range<node> tree<node>::children() const {
	return base_t::children();
}

template <NodeType node>
tree_range<tree<node>> tree<node>::children_trees() const{
	return tree_range<tree<node>>(this->l);
}

template <NodeType node>
tref tree<node>::only_child() const {
	return base_t::only_child();
}

template<NodeType node>
bool tree<node>::has_child() const {
	return base_t::has_child();
}

template <NodeType node>
tref tree<node>::trim() const { return first(); }

template <NodeType node>
tref tree<node>::trim(tref t) { return get(t).first(); }

template <NodeType node>
tref tree<node>::trim2() const { return first_tree().first(); }

template <NodeType node>
tref tree<node>::trim2(tref t) { return get(t)[0].first(); }

template <NodeType node>
trefs tree<node>::get_children() const {
	return base_t::get_children();
}

template <NodeType node>
tref tree<node>::child(size_t n) const { return base_t::child(n);}

template <NodeType node>
tref tree<node>::first() const { return child(0); }

template <NodeType node>
tref tree<node>::second() const { return child(1); }

template <NodeType node>
tref tree<node>::third() const { return child(2); }

template <NodeType node>
const tree<node>& tree<node>::child_tree(size_t n) const {
	tref c = child(n); DBG(assert(c != nullptr);)
	return get(c);
}

template <NodeType node>
typename tree<node>::traverser tree<node>::operator()() const {
	return traverser(get());
}

template <NodeType node>
const tree<node>& tree<node>::operator[](size_t n) const {
	return child_tree(n);
}

template <NodeType node>
const tree<node>& tree<node>::first_tree() const {
	return child_tree(0);
}

template <NodeType node>
const tree<node>& tree<node>::second_tree() const {
	return child_tree(1);
}

template <NodeType node>
const tree<node>& tree<node>::third_tree() const {
	return child_tree(2);
}

template <NodeType node>
const tree<node>& tree<node>::only_child_tree() const {
	tref c = only_child(); DBG(assert(c != nullptr);)
	return get(c);
}

template <NodeType node>
const tree<node>& tree<node>::right_sibling_tree() const {
	tref s = this->right_sibling(); DBG(assert(s != nullptr);)
	return get(s);
}

template <NodeType node>
tref tree<node>::reget(tref n) {
	auto reget_node = [](tref n) -> tref {
		const auto& t = tree<node>::get(n);
		trefs children;
		for (tref child : t.children())
			children.push_back(child);
		return tree<node>::get(t.value, children, t.right_sibling());
	};
	return post_order<node>(n).apply_unique(reget_node);
}

//------------------------------------------------------------------------------
// nt category helpers

template <NodeType node>
bool tree<node>::is_string_nt(size_t nt) {
	switch (nt) {
		case sym: case type: case type_name: case new_type_name:
		case source: case capture:
		case var_name: case uconst_name: case file_name:
		case ctnvar: case option_name: case option_value: case member_name:
			return true;
		default: return false;
	}
}

template <NodeType node>
bool tree<node>::is_digital_nt(size_t nt) {
	return nt == num || nt == history_id;
}

template <NodeType node>
bool tree<node>::is_term_nt(size_t nt) {
	// Deliberately wider than the free idni::tau_lang::is_term_nt used by
	// node's constructor (see tau_tree_node.tmpl.h): this is the full
	// is-a-term predicate used by is_term(), covering the extended bf
	// arithmetic/functional operators and capture as well.
	switch (nt) {
		case bf:
		case ba_constant:
		case bf_fall:
		case bf_fex:
		case bf_ref:
		case bf_or:
		case bf_nor:
		case bf_xor:
		case bf_xnor:
		case bf_add:
		case bf_sub:
		case bf_mul:
		case bf_div:
		case bf_mod:
		case bf_shr:
		case bf_shl:
		case bf_min:
		case bf_max:
		case bf_and:
		case bf_nand:
		case bf_neg:
		case bf_cast:
		case bf_float_op:
		case bf_t:
		case bf_f:
		case variable:
		case capture: // capture only appears under terms now, otherwise error
			return true;
		default: return false;
	}
}

template <NodeType node>
bool tree<node>::is_term_nt(size_t nt, size_t parent_nt) {
	switch (nt) {
		case ref: return parent_nt == bf_ref;
		case application: return true;
		default: return is_term_nt(nt);
	}
}

//------------------------------------------------------------------------------
// fast access helpers

template <NodeType node>
uint64_t tree<node>::data() const {
	return this->value.get_data();
}

template <NodeType node>
uint64_t tree<node>::child_data() const {
	return first_tree().value.get_data();
}

template <NodeType node>
bool tree<node>::is(size_t nt) const {
	return this->value.nt == nt;
}

template <NodeType node>
bool tree<node>::is_string() const { return is_string_nt(this->value.nt); }

template <NodeType node>
bool tree<node>::is_integer() const { return is(integer); }

template <NodeType node>
bool tree<node>::is_num() const { return is(num) || is(history_id); }

template <NodeType node>
bool tree<node>::is_ba_constant() const { return is(ba_constant); }

template <NodeType node>
bool tree<node>::is_term() const { return is_term_nt(this->value.nt) || is(io_var); }

template <NodeType node>
bool tree<node>::is_input_variable() const {
	auto x = tt(*this);
	if (x.is(bf)) x = x | variable;
	if (x && x.is(variable)) x = x | io_var;
	return x && x.is(io_var) && (x | tt::data) == 1;
}

template <NodeType node>
bool tree<node>::is_output_variable() const {
	auto x = tt(*this);
	if (x.is(bf)) x = x | variable;
	if (x && x.is(variable)) x = x | io_var;
	return x && x.is(io_var) && (x | tt::data) == 2;
}

template <NodeType node>
bool tree<node>::equals_0() const {
	return is_child<node>(get(), tau::bf_f);
}

template <NodeType node>
bool tree<node>::equals_1() const {
	return is_child<node>(get(), tau::bf_t);
}

template <NodeType node>
bool tree<node>::equals_F() const {
	return is_child<node>(get(), tau::wff_f);
}

template <NodeType node>
bool tree<node>::equals_T() const {
	return is_child<node>(get(), tau::wff_t);
}

template <NodeType node>
bool tree<node>::child_is(size_t nt) const {
	if (!has_child()) return false;
	return first_tree().is(nt);
}

template <NodeType node>
node::type tree<node>::get_type() const {
	return static_cast<node::type>(this->value.nt);
}

template <NodeType node>
const std::string& tree<node>::get_type_name() const {
	return this->value.name();
}

template <NodeType node>
const std::string& tree<node>::get_string() const {
	DBG(assert(is_string());)
	return dict(get_string_id());
}

template <NodeType node>
size_t tree<node>::get_string_id() const {
	DBG(assert(is_string());)
	// The pool id is stored at full width; size_t indexes the pool.
	const uint64_t sid = this->data();
	DBG(assert(sid <= static_cast<uint64_t>(
		std::numeric_limits<size_t>::max()));)
	return static_cast<size_t>(sid);
}

template <NodeType node>
int_t tree<node>::get_integer() const {
	DBG(assert(is_integer());)
	return static_cast<int_t>(this->value.data);
}

template <NodeType node>
uint64_t tree<node>::get_num() const {
	DBG(assert(is_num());)
	return this->value.get_data();
}

template <NodeType node>
size_t tree<node>::get_ba_constant_id() const {
	DBG(assert(is_ba_constant());)
	// ba_constants indexes its pool with size_t.
	const size_t id = static_cast<size_t>(this->data());
	return id;
}

template <NodeType node>
tree<node>::constant tree<node>::get_ba_constant() const {
	return *get_ba_constant_shared();
}

template <NodeType node>
std::shared_ptr<const typename tree<node>::constant>
	tree<node>::get_ba_constant_shared() const
{
	DBG(assert(is_ba_constant());)
	// ba_constants indexes its pool with size_t.
	const size_t id = static_cast<size_t>(this->data());
	auto c = ba_constants<node>::get_shared(id);
	if (c.has_value()) return std::move(c.value());
	// the report of the invalid id waits for the next boundary
	note_pending_failure(std::move(c));
	return std::make_shared<const constant>();
}

template <NodeType node>
size_t tree<node>::get_ba_type() const {
	// Commented as now we also type bf nodes with ba_type
	//if (this->value.nt == bf)
	//	return child_tree(0).get_ba_type();
	return this->value.ba_type;
}

template<NodeType node>
result<tref> tree<node>::get_ba_type_tree() const {
	return ba_types<node>::type_tree(this->get_ba_type());
}

template <NodeType node>
const trefs& tree<node>::get_free_vars() const {
	return tau_lang::get_free_vars<node>(get());
}

template<NodeType node>
tref tree<node>::untype(tref term) {
	const tau& n = tau::get(term);
	trefs ch;
	for (auto c : n.get_children())
		if (!tau::get(c).is(tau::typed)) ch.push_back(c);
	// A ba_constant keeps its type: its data field is always a BA
	// constants pool index (node::hashit reads the pool unconditionally),
	// and constants of different types are distinct
	// values anyway, so there is nothing to erase -- clearing the type
	// would only detach the node from its algebra.
	auto retyped = n.is(tau::ba_constant) ? n.value
		: n.value.ba_retype(untyped_type_id<node>());
	return ch.empty() ? tau::get(retyped) : tau::get(retyped, ch);
}

template<NodeType node>
tref untype(tref term) {
	return tree<node>::untype(term);
}

} // namespace idni::tau_lang

template<typename... BAs> requires idni::tau_lang::BAsPack<BAs...>
size_t std::hash<idni::tau_lang::node<BAs...>>::operator()(
	const idni::tau_lang::node<BAs...>& n) const noexcept {
	// A 64-bit hash mixed into a size_t bucket loses bits on purpose.
	return static_cast<size_t>(n.hash);
}

#endif // __IDNI__TAU__TAU_TREE_TMPL_H__
