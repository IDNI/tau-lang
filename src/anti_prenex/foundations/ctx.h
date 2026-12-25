// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ctx.h
 * @brief Anti-prenexing foundations: `ctx` (the §1 ctx table), the call's
 * time limit (§3), FAIL (§7), `EXPAND`'s case budget (§6) and the driver's
 * attempts (§4), the memo tables — the six §1 result tables, the caches of six
 * pure functions, and the structural per-node facet tables — the memo wrapper
 * with its taint rule (§1 cache scope), and the flush.
 *
 * Every table is an entry of `enum class table` with a `table_traits`
 * specialisation and a static GC-registered `create_cache` instance. A
 * `gated` table — a result table or a pure-function cache — exists under
 * `#ifdef TAU_CACHE` only, which is off in Debug, and no result may depend on
 * a hit. An unconditional table — a structural facet — always exists, so its
 * accessors may return references: `store` and `memoised` return a reference
 * for an unconditional table and a value for a gated one, split by a
 * `requires` clause.
 *
 * THE `#ifdef` LIVES IN ctx.tmpl.h's `table_ptr` ALONE. Consumers reach a
 * table only through `find`, `lookup`, `store`, `memoised` and
 * `flush_solver_dependent`, each of which sees a missing table as a miss, a
 * no-op, or plain computation.
 *
 * Taint and flush are the §1 policies for knobs that sit in no key. TAINT: a
 * computation that hit a budget returns its result but writes no entry.
 * FLUSH: when the solver configuration changes, every table whose entries
 * could embed a solver verdict is cleared. `qbf_memo` is exempt from every
 * flush. TIME LIMIT: a check point past the deadline is a taint source, so a
 * computation it cut short writes no entry either; so are a FAIL and the end
 * of an attempt.
 *
 * Single-threaded, like every knob and cache in the library.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__CTX_H__
#define __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__CTX_H__

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

#include "fwd.h"
#include "options.h"
#include "bounded_call.h"
#include "heuristics/normalize_arith.h"

/// The reference-returning `store` and `memoised` hand back a reference into
/// a table, never to an argument. GCC's `-Wdangling-reference` heuristic,
/// however, flags any call that returns a reference and takes a CLASS-TYPE
/// temporary, however that temporary is passed. The `atoms` fill is exactly
/// that shape (`store(n, tref_set{…})`), so without this attribute such a
/// call would be an error under `-Werror`. Measured on GCC 16: the scalar
/// facets (`size_memo`, `negative_tree_memo`) never trip it, the `tref_set`
/// one always does. The attribute (GCC 14+) states what the heuristic cannot
/// see; elsewhere it expands to nothing.
#if defined(__has_cpp_attribute) && __has_cpp_attribute(gnu::no_dangling)
#	define TAU_ANTI_PRENEX_NO_DANGLING [[gnu::no_dangling]]
#else
#	define TAU_ANTI_PRENEX_NO_DANGLING
#endif

namespace idni::tau_lang::anti_prenexing {

// --- ctx ------------------------------------------------------------------------

/**
 * @brief §1 `ctx`, the per-component context set up by §5 `PUSH_EX_BLOCK`.
 *
 * The GLOBAL members of the spec's table — `taint_count` and the memo tables
 * — are not stored here. They are reached through `taint_count<node>()` and
 * the table functions below (§1: "the global tables, cross-run, never
 * reset"). The CALL STATE — `expand_depth` and `expand_cases` — is the
 * call's, shared by its components (`case_budget_scope`). Everything stored
 * here is component-scoped, but for `kf`, the phase's callback.
 */
template <NodeType node>
struct ctx {
	/// The component's block `P`, outermost first: the block in scope that the
	/// phase 4 `SIMPLIFY` calls bind (§3 orientation).
	block P;
	/// §1 `prio`: variable priority, inner → HIGHER rank, over `1..|P|`.
	/// §1 `order` is the BDD library's own, the same for every component.
	prio_map<node> prio;
	/// The six knobs (§1 ctx table), copied from options.h at setup.
	size_t subsume_max       = anti_prenexing::subsume_max;
	size_t qbf_node_max      = anti_prenexing::qbf_node_max;
	size_t qbf_open_node_max = anti_prenexing::qbf_open_node_max;
	size_t case_max          = anti_prenexing::case_max;
	size_t accept_growth     = anti_prenexing::accept_growth;
	size_t accept_floor      = anti_prenexing::accept_floor;
	/// §1 `keep_functional`: emit `∀_X`/`∃_X` symbolically instead of
	/// discharging them. Part of the `push_memo` / `elim_memo` keys.
	bool keep_functional = false;
	/// §1 `ctx.kf`, PHASE STATE: the caller's callback, asked once per chain
	/// `DISCHARGE` emits in keep mode. Held by reference, so the callback
	/// outlives every component it is set for; the default keeps nothing.
	std::reference_wrapper<const keep_functional_fn<node>> kf =
		keep_no_functional<node>;

	/**
	 * @brief §5 setup for one component: `P` itself, `prio` over `P`, the
	 * knobs read from options.h AT THIS CALL, and `keep_functional`.
	 *
	 * `prio` ranks the variables outside @p arithmetic outermost, then
	 * those in it, each group in `P`'s order. `EXPAND` expands first the
	 * disjunct whose innermost variable ranks lowest, so the variables no
	 * arithmetic atom reads are expanded away before the others.
	 *
	 * @param arithmetic the block variables some atom reads together with
	 *        an arithmetic operator or a cast (`connected_components`)
	 */
	static ctx for_component(const block& P, bool keep_functional,
		const subtree_unordered_set<node>& arithmetic = {});
};

/// `ctx.prio[x]`, inner → HIGHER (§1). Every block variable is ranked.
template <NodeType node>
int_t prio_of(tref x, const ctx<node>& c);

/// The innermost variable of a non-empty `vs`: the highest `ctx.prio`.
template <NodeType node>
tref innermost(const block& vs, const ctx<node>& c);

// --- taint ----------------------------------------------------------------------

/// §1 `taint_count`: the number of budget hits so far. GLOBAL, never gated.
/// `taint()` alone raises it, and only the end of an attempt puts it back, whose
/// result is dropped (`attempt_scope`); the memo wrapper reads it and caches
/// only across an unchanged count.
template <NodeType node>
size_t taint_count();

/// The one increment every source of taint calls. The counter is per `node`
/// type: a taint source templated on another node type must name the
/// FORMULA node type here, the one whose tables the wrapper guards.
template <NodeType node>
void taint();

// --- the call: its time limit, FAIL and the case budget --------------------------

/// What the entry reports when the call met a FAIL.
struct failure {
	code kind;
	const char* message;
};

/// §7 `FAIL`'s default reason: a node the route cannot read.
inline constexpr failure routing_failure{ code::internal_error,
	"anti-prenexing routed a node outside the pure and linear fragment "
	"to the finite sweep" };

namespace detail {

/// The state of one `anti_prenex` call, held by `call_scope`.
struct call_state {
	/// `time_point::max()` is no limit.
	std::chrono::steady_clock::time_point deadline =
		std::chrono::steady_clock::time_point::max();
	bool expired = false;
	bool failed = false;
	/// The first FAIL's reason, read once `failed` holds.
	failure why = routing_failure;
	/// §3 the algebra's message of the first question cut off before the
	/// deadline; empty when none was.
	std::string cut_off;
	/// §1 `expand_depth`: the finite `EXPAND`s open on the current path.
	size_t expand_depth = 0;
	/// §1 `expand_cases`: the cases spent under the outermost one of them.
	size_t expand_cases = 0;
	/// §1 `attempt_left`: what the running attempt may still cost; nothing
	/// outside one.
	std::optional<size_t> attempt_left;
};

} // namespace detail

/**
 * @brief The state of one `anti_prenex` call: §3 `time_limit`, whose
 * deadline is `limit` from construction or the enclosing call's deadline,
 * whichever is earlier, the expired and failed flags, which start lowered,
 * the cut-off message, which starts empty, the case budget's state (§6),
 * which starts at zero, and the attempt (§4), which starts as none; the
 * enclosing call's state comes back at destruction, so a nested call's expiry
 * or cut-off never marks it and an attempt around it does not bound it. A limit
 * past the clock's range, such as `anti_prenex`'s default `duration::max()`,
 * is no limit.
 */
class call_scope {
public:
	explicit call_scope(std::chrono::steady_clock::duration limit);
	~call_scope();
	call_scope(const call_scope&) = delete;
	call_scope& operator=(const call_scope&) = delete;
private:
	detail::call_state saved;
};

/**
 * @brief §3 a CHECK POINT: should the running call stop? Yes once it met a
 * FAIL (§7), once a budget ran out in the unit of work around it
 * (`time_budget_exhausted`, bounded_call.h), which leaves the unit without an
 * answer, once the running attempt ended (`attempt_scope`), and once its
 * deadline is reached, which marks it expired. A yes
 * taints (§1 cache scope) each time it is given, so every computation the
 * caller's graceful exit cuts short stays out of the taint-aware tables. One
 * clock read under a limit, none without one or after a FAIL.
 *
 * The limits of the user's command (global_limits.h) are read here too. One
 * that is reached ends the whole command by `limit_reached`, not this call
 * alone: the scopes put their state back as it unwinds, and no computation it
 * cuts short writes a table entry.
 */
template <NodeType node>
bool call_should_stop();

/// Has a check point of the running call found its deadline reached?
inline bool time_limit_expired();

/// The bound of a solver question posed in the running call (§7 `ASK`).
struct question_bound {
	/// The time the question ends by at the latest; `time_point::max()` when
	/// only `per_question` bounds it.
	std::chrono::steady_clock::time_point deadline;
	/// The most it may take: the time left to `deadline`, or the enclosing
	/// shared deadline's cap of one question, or the turn, whichever is
	/// smallest.
	std::chrono::steady_clock::duration per_question;
};

/**
 * @brief §7 the bound of a solver question posed now: the running call's
 * deadline, or an enclosing shared deadline (bounded_call.h) when that ends
 * first, whose cap of one question it keeps, and at most @p turn from now
 * when one is given (§7 `DECIDE_FINITE`); nothing without a limit or a turn.
 * One clock read under a limit or a turn, none without either.
 */
inline std::optional<question_bound> ask_bound(
	std::optional<std::chrono::steady_clock::duration> turn = std::nullopt);

/**
 * @brief §7 `FAIL`: the running call met a node its route cannot read, a
 * routing bug and never a verdict, or a block variable with no type (§5).
 * Taints (§1 cache scope) and marks the call failed, so that every later
 * check point exits and the entry returns an error (§3) reading @p why, the
 * first FAIL's.
 */
template <NodeType node>
void fail(const failure& why = routing_failure);

/// Has the running call met a FAIL?
inline bool call_failed();

/// The reason of the running call's first FAIL; meaningful once it failed.
inline const failure& call_failure();

/// §7 `ASK`: keeps @p message as the running call's cut-off message unless
/// it keeps one already.
inline void note_cut_off(const std::string& message);

/// The algebra's message of the running call's first question cut off
/// before its deadline (§3); empty when none was.
inline const std::string& call_cut_off();

/**
 * @brief §6 THE CASE BUDGET: the scope of one finite `EXPAND`, open for all
 * of it. The outermost one of a path opens a fresh budget of
 * `expand_case_max` cases, which every finite `EXPAND` nested in its cases
 * shares; the depth comes back at destruction, on every return.
 */
class case_budget_scope {
public:
	case_budget_scope();
	~case_budget_scope();
	case_budget_scope(const case_budget_scope&) = delete;
	case_budget_scope& operator=(const case_budget_scope&) = delete;
	/// Spend one live case: false once the budget is past.
	bool spend();
};

/**
 * @brief §4 AN ATTEMPT: the computation in the scope ends once it cost
 * @p max, because its caller has another route to the same result. The cost
 * counts work, never time, so a run repeats itself. From the end on every
 * check point says stop: what comes back is unfinished and the caller drops
 * it, and with it the taints and the cases spent (`case_budget_scope`), whose
 * counts are back at destruction. A solver's decision has no such count, so an
 * attempt poses no question: the first one ends it (`ask`). One attempt runs
 * at a time.
 */
template <NodeType node>
class attempt_scope {
public:
	explicit attempt_scope(size_t max);
	~attempt_scope();
	attempt_scope(const attempt_scope&) = delete;
	attempt_scope& operator=(const attempt_scope&) = delete;
private:
	const size_t taints, cases;
};

/// §4 does an attempt run?
inline bool in_attempt();

/// §4 has the running attempt ended? No outside one.
inline bool attempt_ended();

/// §4 the budget of a computation that has @p budget of its own: within an
/// attempt at most what that has left.
inline size_t within_attempt(size_t budget);

/// §4 the running attempt, if any, pays @p cost and ends with nothing left.
inline void charge_attempt(size_t cost);

/// §4 the running attempt, if any, pays @p cost for a step about to be taken: is
/// it over then? A yes taints, as a check point's does, for the step is not
/// taken.
template <NodeType node>
bool ends_attempt(size_t cost);

// --- the tables -------------------------------------------------------------------

/// Every table of the module: the six §1 result tables and the caches of six
/// pure functions (gated), and the structural per-node facet tables
/// (unconditional).
enum class table {
	// §1 result tables — gated
	push_memo,     ///< `(REWRAP(φ, X), keep_functional) → formula`; also EXPAND's state memo
	elim_memo,     ///< `(REWRAP(clause, X), keep_functional) → formula`
	cof_memo,      ///< `(term, x) → cof_entry`; filled and read by COF
	plain_cof_memo, ///< `(term, y) → cof_entry`; the plain regime's pin match
	solver_memo,   ///< canonical closed query → sat / unsat / unknown
	qbf_memo,      ///< canonical closed pure-Boolean query → T / F; never flushed
	// caches of pure functions — gated
	term_of_memo,  ///< equation → its BDD ring sum (`term_of`)
	mem_size_memo, ///< term → `‖term‖` (`mem_size`)
	simplify_term_memo, ///< plain term → its `simplify_term`
	normalize_arith_memo, ///< plain term → its lone-term spelling (`spelled`)
	shrink_memo,   ///< §3 `(c, d)` → does `d` evaluate to T under `ENV(c)` (evaluate.h)
	entail_memo,   ///< §3 `(e, d)` → does `d` evaluate to T under `ENV⁺(e)` (evaluate.h)
	// structural per-node facets — unconditional
	atoms_memo,    ///< §1: formula node → the atoms occurring in it, units opaque (subst.h)
	size_memo,     ///< §1 `|φ|` (dag.h `formula_size`, its only writer)
	neg_memo,      ///< §1 `neg(φ)` (dag.h `neg_of`/`set_neg`; filled by nnf.h)
	closed_join_memo, ///< §1 `closed_join(φ)` flag (dag.h `is_closed_join`/`set_closed_join`)
	negative_tree_memo, ///< §1 NEGATIVE TREE flag (dag.h `is_negative_tree`)
	linear_memo,   ///< §3 LINEAR verdict (terms.h `is_linear_arithmetic`)
	arith_form_memo, ///< §1 plain term → its arithmetic form (terms.h `arith_form_of`)
	count_         ///< NOT a table: the enumerator count, so `all_tables` sizes itself
};

/// Every table, in enum order. `flush_solver_dependent` walks this list and
/// acts on the `solver_flushed` flag rather than on a hand-written set, so a
/// new table cannot be forgotten there. The array is sized by `count_` and
/// the assertion below checks it position by position, so a table added
/// ANYWHERE in the enum — appended included — and not listed here is a
/// compile error rather than a table the flush silently skips.
inline constexpr std::array<table, static_cast<size_t>(table::count_)>
all_tables = {
	table::push_memo, table::elim_memo, table::cof_memo,
	table::plain_cof_memo, table::solver_memo, table::qbf_memo,
	table::term_of_memo, table::mem_size_memo, table::simplify_term_memo,
	table::normalize_arith_memo, table::shrink_memo, table::entail_memo,
	table::atoms_memo, table::size_memo, table::neg_memo,
	table::closed_join_memo, table::negative_tree_memo, table::linear_memo,
	table::arith_form_memo
};
static_assert([] {
		for (size_t i = 0; i < all_tables.size(); ++i)
			if (static_cast<size_t>(all_tables[i]) != i) return false;
		return true;
	}(),
	"`all_tables` must list every table exactly once, in enum order");

/// Structural hash of a `(tref, tref)` key, consistent with
/// `subtree_pair_equal<node, tref>`; both ignore right siblings. The two
/// CONTENT hashes are mixed by `idni::hash_combine`. Never hand a `tref`
/// itself to `hash_combine` or to `std::hash<std::pair<…>>`: those route it
/// through `portable_hash`, i.e. hash it by POINTER, so equal keys would get
/// unequal hashes and the entry would be lost.
template <NodeType node>
struct tref_pair_hash {
	size_t operator()(const std::pair<tref, tref>& k) const {
		std::uint64_t seed = hash_lcrs_tref<node>{}(k.first);
		idni::hash_combine(seed, hash_lcrs_tref<node>{}(k.second));
		return static_cast<size_t>(seed);
	}
};

/// Structural hash of a `(tref, bool)` key, consistent with
/// `subtree_pair_equal<node, bool>`. Same warning as above.
template <NodeType node>
struct tref_bool_hash {
	size_t operator()(const std::pair<tref, bool>& k) const {
		std::uint64_t seed = hash_lcrs_tref<node>{}(k.first);
		idni::hash_combine(seed, k.second);
		return static_cast<size_t>(seed);
	}
};

/**
 * @brief Key, value and map type of each table, plus its three policies:
 * `gated` (exists under `TAU_CACHE` only), `taint_aware` (the wrapper writes
 * only across an unchanged `taint_count`), and `solver_flushed` (cleared by
 * `flush_solver_dependent`).
 */
template <NodeType node, table T>
struct table_traits;

template <NodeType node>
struct table_traits<node, table::push_memo> {
	using key_t   = std::pair<tref, bool>;
	using value_t = tref;
	using map_t   = std::unordered_map<key_t, value_t, tref_bool_hash<node>,
		subtree_pair_equal<node, bool>>;
	static constexpr bool gated          = true;
	static constexpr bool taint_aware    = true;
	static constexpr bool solver_flushed = true;
};

template <NodeType node>
struct table_traits<node, table::elim_memo> {
	using key_t   = std::pair<tref, bool>;
	using value_t = tref;
	using map_t   = std::unordered_map<key_t, value_t, tref_bool_hash<node>,
		subtree_pair_equal<node, bool>>;
	static constexpr bool gated          = true;
	static constexpr bool taint_aware    = true;
	static constexpr bool solver_flushed = true;
};

template <NodeType node>
struct table_traits<node, table::cof_memo> {
	using key_t   = std::pair<tref, tref>;
	using value_t = cof_entry;
	using map_t   = std::unordered_map<key_t, value_t, tref_pair_hash<node>,
		subtree_pair_equal<node, tref>>;
	static constexpr bool gated          = true;
	static constexpr bool taint_aware    = false;
	static constexpr bool solver_flushed = false;
};

/// The plain regime's records apart from `COF`'s: a term with no decision
/// variable is one node in both regimes, and a substitution reaches into a
/// leaf where a restrict does not.
template <NodeType node>
struct table_traits<node, table::plain_cof_memo>
	: table_traits<node, table::cof_memo> {};

template <NodeType node>
struct table_traits<node, table::solver_memo> {
	using key_t   = tref;
	using value_t = answer;
	using map_t   = subtree_unordered_map<node, value_t>;
	static constexpr bool gated          = true;
	static constexpr bool taint_aware    = false;
	static constexpr bool solver_flushed = true;
};

template <NodeType node>
struct table_traits<node, table::qbf_memo> {
	using key_t   = tref;
	using value_t = bool;
	using map_t   = subtree_unordered_map<node, value_t>;
	static constexpr bool gated          = true;
	static constexpr bool taint_aware    = false;
	static constexpr bool solver_flushed = false; ///< exempt from every flush (§1)
};

/// A pure function of its key under the one library order: no taint, no
/// solver verdict in an entry.
template <NodeType node>
struct table_traits<node, table::term_of_memo> {
	using key_t   = tref;
	using value_t = tref;
	using map_t   = subtree_unordered_map<node, value_t>;
	static constexpr bool gated          = true;
	static constexpr bool taint_aware    = false;
	static constexpr bool solver_flushed = false;
};

template <NodeType node>
struct table_traits<node, table::mem_size_memo> {
	using key_t   = tref;
	using value_t = size_t;
	using map_t   = subtree_unordered_map<node, value_t>;
	static constexpr bool gated          = true;
	static constexpr bool taint_aware    = false;
	static constexpr bool solver_flushed = false;
};

template <NodeType node>
struct table_traits<node, table::simplify_term_memo>
	: table_traits<node, table::term_of_memo> {};

template <NodeType node>
struct table_traits<node, table::normalize_arith_memo>
	: table_traits<node, table::term_of_memo> {};

template <NodeType node>
struct table_traits<node, table::shrink_memo> {
	using key_t   = std::pair<tref, tref>;
	using value_t = bool;
	using map_t   = std::unordered_map<key_t, value_t, tref_pair_hash<node>,
		subtree_pair_equal<node, tref>>;
	static constexpr bool gated          = true;
	static constexpr bool taint_aware    = false;
	static constexpr bool solver_flushed = false;
};

template <NodeType node>
struct table_traits<node, table::entail_memo>
	: table_traits<node, table::shrink_memo> {};

template <NodeType node>
struct table_traits<node, table::atoms_memo> {
	using key_t   = tref;
	using value_t = tref_set; ///< sorted by `subtree_less<node>`, GC-walked (fwd.h)
	using map_t   = subtree_unordered_map<node, value_t>;
	static constexpr bool gated          = false;
	static constexpr bool taint_aware    = false;
	static constexpr bool solver_flushed = false;
};

template <NodeType node>
struct table_traits<node, table::size_memo> {
	using key_t   = tref;
	using value_t = size_t;
	using map_t   = subtree_unordered_map<node, value_t>;
	static constexpr bool gated          = false;
	static constexpr bool taint_aware    = false;
	static constexpr bool solver_flushed = false;
};

template <NodeType node>
struct table_traits<node, table::neg_memo> {
	using key_t   = tref;
	using value_t = tref; ///< a bare `tref` value is walked by GC introspection
	using map_t   = subtree_unordered_map<node, value_t>;
	static constexpr bool gated          = false;
	static constexpr bool taint_aware    = false;
	static constexpr bool solver_flushed = false;
};

template <NodeType node>
struct table_traits<node, table::negative_tree_memo> {
	using key_t   = tref;
	using value_t = bool;
	using map_t   = subtree_unordered_map<node, value_t>;
	static constexpr bool gated          = false;
	static constexpr bool taint_aware    = false;
	static constexpr bool solver_flushed = false;
};

template <NodeType node>
struct table_traits<node, table::linear_memo>
	: table_traits<node, table::negative_tree_memo> {};

/// Presence is the facet: only `true` is ever stored.
template <NodeType node>
struct table_traits<node, table::closed_join_memo>
	: table_traits<node, table::negative_tree_memo> {};

/// The atoms of a form are not subtrees of its key: `arith_form` opts into
/// the collector's introspection, which pins them.
template <NodeType node>
struct table_traits<node, table::arith_form_memo> {
	using key_t   = tref;
	using value_t = arith_form;
	using map_t   = subtree_unordered_map<node, value_t>;
	static constexpr bool gated          = false;
	static constexpr bool taint_aware    = false;
	static constexpr bool solver_flushed = false;
};

/**
 * @brief The table instance, or `nullptr` when it does not exist (a gated
 * table with `TAU_CACHE` off). The ONLY place the module spells
 * `#ifdef TAU_CACHE` is this function's definition in ctx.tmpl.h. An
 * unconditional table is a function-local static `create_cache` reference, as
 * `get_free_vars`' is.
 */
template <NodeType node, table T>
typename table_traits<node, T>::map_t* table_ptr();

// --- reads, writes, the wrapper, the flush -------------------------------------------
// Template parameters are `<node, table>` throughout, the order of
// `table_traits`, and both are always spelled explicitly, since a `key_t`
// parameter is a non-deduced context: `find<node, table::push_memo>(key)`.
//
// LIFETIME of a pointer or reference INTO a table: it stays valid across
// every later insertion, because the maps are node-based `unordered_map`s,
// which keep mapped values put across a rehash — so a recursive fill may hold
// a parent's reference while its children insert. It is invalidated only by a
// `bintree<node>::gc()` sweep, which REBUILDS every registered table. Nothing
// in this module sweeps (the callers are the interpreter's `maybe_gc` and the
// tests), so a facet reference is good for the length of a run; copy it
// before any call that can sweep. dag.h states the same rule for
// `get_free_vars`.
//
// `store` and `memoised` come in two forms, chosen by the table's `gated`
// flag: an unconditional table always has storage and hands out a REFERENCE,
// while a gated table has none with `TAU_CACHE` off and can only return a
// VALUE. The split is a `requires` clause rather than a second name, so a
// caller that asks a gated table for a reference fails to compile in both
// build types instead of in Release alone.

/// Pointer to the entry for `key`, or `nullptr` on a miss or a missing table.
/// A plain read; the lazy fills go through `memoised` below.
template <NodeType node, table T>
const typename table_traits<node, T>::value_t*
find(const typename table_traits<node, T>::key_t& key);

/// Read table `T`: a copy of the entry for `key`, or nothing.
template <NodeType node, table T>
std::optional<typename table_traits<node, T>::value_t>
lookup(const typename table_traits<node, T>::key_t& key);

/// Write an UNCONDITIONAL table and return a reference to the stored value.
/// Insert or assign: an entry is a pure function of its key, so a rewrite
/// stores the same value and any outstanding reference stays valid.
template <NodeType node, table T>
	requires (!table_traits<node, T>::gated)
TAU_ANTI_PRENEX_NO_DANGLING
const typename table_traits<node, T>::value_t&
store(const typename table_traits<node, T>::key_t& key,
	typename table_traits<node, T>::value_t value);

/// Write a GATED table, or do nothing when it does not exist. No return
/// value: with `TAU_CACHE` off there is nothing to hand back a reference to.
template <NodeType node, table T>
	requires (table_traits<node, T>::gated)
void store(const typename table_traits<node, T>::key_t& key,
	typename table_traits<node, T>::value_t value);

/**
 * @brief §1/§6 memo wrapper for a GATED table: return the entry for `key`,
 * and on a miss compute `compute()` and record it.
 *
 * For a `taint_aware` table the result is recorded only if `taint_count` is
 * unchanged across the computation; a hit inside the computation is a hit
 * inside every enclosing one, so transitivity comes for free. For every other
 * table it is recorded unconditionally. The result is always returned; a
 * tainted result is returned but never cached. When the table does not exist
 * this is a plain `compute()` and nothing else.
 */
template <NodeType node, table T, typename Compute>
	requires (table_traits<node, T>::gated)
typename table_traits<node, T>::value_t
memoised(const typename table_traits<node, T>::key_t& key, Compute&& compute);

/**
 * @brief The same wrapper for an UNCONDITIONAL table: compute on the first
 * query, store, and hand back a reference into the table, so that an
 * accessor can return `const trefs&`.
 *
 * No structural table is `taint_aware`: a facet is a pure function of its
 * node, and a budget hit cannot change it.
 *
 * `compute()` may recurse into `memoised` on the same table — the reference
 * this call returns survives those insertions (see LIFETIME above) — but
 * recursion costs one frame per level, so the facet accessors of dag.h and
 * subst.h fill their tables in a post-order walk with `find` / `store` per
 * node instead.
 */
template <NodeType node, table T, typename Compute>
	requires (!table_traits<node, T>::gated)
TAU_ANTI_PRENEX_NO_DANGLING
const typename table_traits<node, T>::value_t&
memoised(const typename table_traits<node, T>::key_t& key, Compute&& compute);

/// §1 FLUSH: when the solver configuration changes, clear every
/// `solver_flushed` table (`solver_memo`, `push_memo`, `elim_memo`) as a
/// whole, since an entry carries no record of whether it embedded a solver
/// verdict. `qbf_memo` is exempt, its entries being mathematical truths, and
/// so are the pure-function caches and every structural table.
template <NodeType node>
void flush_solver_dependent();

} // namespace idni::tau_lang::anti_prenexing

#include "ctx.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__CTX_H__
