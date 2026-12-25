// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file tau_tree.h
 * @brief Central AST type and associated traversal/builder/printer/query API for Tau.
 *
 * Defines:
 * - `BAsPack` / `NodeType` concepts
 * - `node<BAs...>` — packed bit-field tree node
 * - `tree<node>` — Tau formula AST, extending `lcrs_tree<node>`
 *   with traversal (`traverser`), builders (`build_wff_*`, `build_bf_*`, etc.),
 *   pretty-printing, and query helpers
 * - Printer, query and printer free functions
 * - `std::hash<node<BAs...>>` specialization
 *
 * Threading contract: the tree layer keeps process-wide state without
 * synchronization: the `use_hooks` flag (`use_hooks_guard`), the string
 * pool of `dict`, the cache of nonterminal name hashes, the pool of
 * interned free-variable sets and the counter of the fresh names of
 * `build_variable(type_id)`. One thread at a time builds or reads trees,
 * as `api.h` asks of the whole library.
 */

#ifndef __IDNI__TAU__TAU_TREE_H__
#define __IDNI__TAU__TAU_TREE_H__

#include <algorithm>
#include <bitset>
#include <concepts>
#include <functional>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <initializer_list>
#include <tuple>
#include <type_traits>
#include <unordered_set>


#include "defs.h"
#include "tau_string_hash.h"
#include "tau_diagnostics.h"
#include "global_limits.h"
#include "limited_reading.h"
#include "tau_parser.generated.h"
#include "parse_tree_depth.h"

namespace idni::tau_lang {

/// The data of a `bf_cast` node: what the cast does between a
/// floating-point type and another type.
enum cast_mark : size_t {
	/// Keeps the bits: the cast of a lowered tree.
	cast_lowered = 0,
	/// Converts the number: a cast as it is written, `(T) x`.
	cast_written = 1,
	/// Keeps the bits: `bits(x)` and `frombits(b)`, as they are written.
	cast_bits = 2,
	/// Converts the number with a domain condition at the use of a function.
	cast_partial = 3
};

// -----------------------------------------------------------------------------
// concepts

/** @brief Concept satisfied by a non-empty BA pack. */
template <typename... BAs>
concept BAsPack = sizeof...(BAs) > 0;

/**
 * @brief Concept satisfied by a valid Tau AST node type.
 *
 * Requires:
 * - `node::type` — nonterminal enum (`tau_parser::nonterminal`)
 * - `node::constant` — BA variant type alias
 * - `node::ba` — dispatcher type alias
 * - `nt`, `term`, `ba_type`, `data` fields convertible to integral types
 */
template <typename node>
concept NodeType = requires {
	typename node::type;
	typename node::constant;
	typename node::ba;
	{ std::declval<node>().nt } -> std::convertible_to<size_t>;
	{ std::declval<node>().term } -> std::convertible_to<bool>;
	{ std::declval<node>().ba_type } -> std::convertible_to<size_t>;
	{ std::declval<node>().data } -> std::convertible_to<size_t>;
};

// -----------------------------------------------------------------------------
// forward declarations

template <NodeType node> struct rr;
template <NodeType node> struct ba_constants;
template <typename... BAs> requires BAsPack<BAs...> struct base_ba_dispatcher;
template <typename... BAs> requires BAsPack<BAs...> struct tau_ba;
template <NodeType node> struct io_context;
template <NodeType node> struct tau_spec;
/// A BDD reference, node plus output inversion. Defined in tau_bdd.h; named
/// here because `substitute` keeps a list of them for its compose.
template <NodeType node> struct tau_bdd_ref;

/// Container for names a parse grows into type_name, keyed by whatever
/// alphabet tau_parser uses. One instance must span all parses of a spec.
using tau_dynamic_context = idni::dynamic_context<tau_parser::char_type>;

/// Whether @p source holds a run of at least 64 letters, digits or '_': the
/// inputs whose parse parse_tau_text makes cheaper. A shorter input is
/// parsed with the grammar as configured, at no cost.
inline bool has_long_ascii_word(std::string_view source) {
	size_t run = 0;
	for (char c : source) {
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
			|| (c >= '0' && c <= '9') || c == '_')
		{
			if (++run == 64) return true;
		} else run = 0;
	}
	return false;
}

// These commands precede a bare expression in the CLI grammar. Their
// arguments use neither formula nor term productions. Try that reading
// only for a single command, so another one can still be an expression.
inline bool try_cli_command_grammar(std::string_view text) {
	constexpr std::string_view space = " \t\r\n\v\f";
	const auto first = text.find_first_not_of(space);
	if (first == text.npos) return false;
	text.remove_prefix(first);
	const auto verb = text.substr(0, text.find_first_of(space));
	if (verb != "type" && verb != "get" && verb != "set") return false;
	// No comments, quotes or definition syntax (":=") can hide an
	// additional command or an earlier alternative of cli_command.
	if (text.find_first_not_of("abcdefghijklmnopqrstuvwxyz"
		"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-=. \t\r\n\v\f") != text.npos)
		return false;
	const auto dot = text.find('.');
	if (dot == text.npos) return true;
	if (dot != text.find_last_not_of(space)) return false;
	// In "set x ." the full grammar can store "set x" as a term.
	// Without expressions the final dot becomes the option value.
	return verb != "set" || (text[dot - 1] != '='
		&& space.find(text[dot - 1]) == space.npos);
}

// Only admit chains of equalities of sums of simple atoms. A longer
// name can hide an earlier alternative of the full grammar: in var
// mode "x=yUT" reads as "x = y U T". The gate must check the *whole*
// input, even when the first 32 separators look safe.
//
//   atom   = (lowercase-letter digits* | 0 | 1) [":sbf"]
//   sum    = atom ("|" atom)*
//   clause = sum "=" sum | "(" [("ex" | "all") variable] sum "=" sum ")"
//
// Each sum has just one possible top-level operator; likewise the
// chain of clauses. The full grammar excludes that operator on the
// left, so induction on the number of separators gives the right fold.
// Parentheses end a quantifier's scope before the next conjunction.
inline bool try_chain_grammar(std::string_view s, bool cli) {
	if (s.size() < 64) return false;
	constexpr std::string_view space = " \t\r\n\v\f";
	auto skip = [&] {
		s.remove_prefix(std::min(s.size(), s.find_first_not_of(space)));
	};
	auto take = [&](std::string_view token) {
		if (!s.starts_with(token)) return false;
		s.remove_prefix(token.size());
		skip();
		return true;
	};
	auto atom = [&](bool variable) {
		if (s.empty()) return false;
		if ('a' <= s.front() && s.front() <= 'z') {
			s.remove_prefix(1);
			while (!s.empty() && '0' <= s.front() && s.front() <= '9')
				s.remove_prefix(1);
		} else if (!variable && (s.front() == '0' || s.front() == '1'))
			s.remove_prefix(1);
		else return false;
		if (s.starts_with(":sbf")) s.remove_prefix(4);
		if (variable && (s.empty() || space.find(s.front()) == space.npos))
			return false;
		skip();
		return true;
	};
	size_t separators = 0;
	auto sum = [&] {
		if (!atom(false)) return false;
		while (take("|")) {
			if (!atom(false)) return false;
			++separators;
		}
		return true;
	};
	skip();
	if (cli && !take("sat ")) return false;
	for (;;) {
		const bool group = take("(");
		if (group && (take("ex ") || take("all "))) {
			if (!atom(true)) return false;
		}
		if (!sum() || !take("=") || !sum() || (group && !take(")")))
			return false;
		if (!take("&&")) break;
		++separators;
	}
	take(".");
	return s.empty() && separators >= 32;
}

/**
 * @brief The guards of the Tau grammar (parser/tau.tgf): the configured ones,
 * and the ones that the last parse needed.
 *
 * A change of the guards rebuilds the productions and the character classes of
 * the whole grammar, which costs as much as the parse of a short line. So the
 * guards of a parse stay in force, and a run of REPL lines of one kind changes
 * them once. The configured guards are therefore read here, not in the
 * grammar, and code that calls the parser itself calls use_configured() first.
 */
struct tau_guards {
	using guard_set = std::set<std::string>;

	/// The guards that configure() set, else the defaults of the grammar.
	static const guard_set& configured() {
		return kept_ ? *kept_ : in_force();
	}
	/// Configures @p guards for every text from now on.
	static void configure(const guard_set& guards) {
		if (guards != in_force()) tau_parser::instance().get_grammar()
			.set_enabled_productions(guards);
		// last, since @p guards can be configured()
		kept_.reset();
	}
	/// Puts @p guards in force for the next parse.
	static void use(const guard_set& guards) {
		if (guards == in_force()) return;
		if (!kept_) kept_ = in_force();
		tau_parser::instance().get_grammar()
			.set_enabled_productions(guards);
		if (*kept_ == guards) kept_.reset();
	}
	static void use_configured() { if (kept_) use(*kept_); }
	static const guard_set& in_force() {
		return tau_parser::instance().get_grammar().opt().enabled_guards;
	}

private:
	/// The configured guards while others are in force.
	inline static std::optional<guard_set> kept_ = {};
};

/**
 * @brief Parses the text of @p text with the Tau parser, leaving out the
 * alternatives that cannot take part in an accepted parse of it.
 *
 * A REPL line (start `cli`) is read with the guard `loosedot` off and
 * `strictdot` on (parser/tau.tgf, definitions): in a `sat` or `run`
 * argument, as between commands, a '.' with no space on either side ends no
 * definition. Every other start reads a '.' as configured.
 *
 * Long chains of && and | first try a list of simple operands. A
 * quantifier must be inside parentheses. A mixed operator or
 * prefix outside the subset falls back to the full grammar. Both paths
 * produce the same right-associated tree in tau_tree_from_parser.
 *
 * In a run of letters every position starts a possible reference name, a
 * possible indexed stream name and, in `var` mode, an operand of a product
 * without a separator. The first two need a `(` and a `[` to complete; the
 * third can only win over the single variable the run spells when some
 * punctuation is there. The grammar puts them under the guards `has_call`,
 * `has_index` and `nosep` (parser/tau.tgf), which are on by default. For a
 * text with a long run of letters and none of that punctuation, the parse
 * runs with the guard off: the chart then grows linearly in the run instead
 * of quadratically, and an accepted parse is the one the full grammar
 * selects. A text the narrowed grammar rejects is parsed again with those
 * three guards as configured (and a REPL line still with its '.' read
 * strictly), so that its error report (expected tokens, a line that ends
 * too early) is the full one. The guards of the last parse stay in force
 * (tau_guards).
 */
inline tau_parser::result parse_tau_text(limited_reading& text,
	tau_parser::parse_options options)
{
	auto& p = tau_parser::instance();
	auto& grammar = p.get_grammar();
	const std::string& source = text.text();
	const size_t start = options.start == SIZE_MAX
		? grammar.start_literal().n() : options.start;
	// the guards of every parse below: a REPL line reads a '.' strictly
	std::set<std::string> base = tau_guards::configured();
	if (start == tau_parser::cli) {
		base.erase("loosedot");
		base.insert("strictdot");
	}
	const bool whole_text = !options.max_length
		&& options.eof == std::char_traits<char>::eof();
	if (whole_text && start == tau_parser::cli && base.contains("general")
		&& !base.contains("chains") && grammar.opt().auto_disambiguate
		&& grammar.opt().nodisambig_list.empty()
		&& options.tree_path == idni::parse_tree_path::bintree_path
		&& try_cli_command_grammar(source))
	{
		auto command = base;
		for (auto guard : { "general", "nosep", "has_call", "has_index" })
			command.erase(guard);
		tau_guards::use(command);
		auto r = text.parse(p, options);
		if (r.found || text.stopped()) return r;
		// A variable can have the spelling of a command. Retry with
		// the full grammar for that reading and for error positions.
		text.restart();
	}
	tau_guards::use(base);
	const bool ordinary_start = start == tau_parser::start
		|| start == tau_parser::cli || start == tau_parser::fm_or_term
		|| start == tau_parser::spec || start == tau_parser::spec_multiline;
	if (whole_text && ordinary_start && base.contains("general")
		&& !base.contains("chains")
		&& grammar.opt().auto_disambiguate
		&& grammar.opt().nodisambig_list.empty()
		&& options.tree_path == idni::parse_tree_path::bintree_path
		&& try_chain_grammar(source, start == tau_parser::cli))
	{
		auto chains = base;
		chains.erase("general");
		chains.erase("nosep");
		chains.insert("chains");
		tau_guards::use(chains);
		auto r = text.parse(p, options);
		if (r.found || text.stopped()) return r;
		text.restart();
		tau_guards::use(base);
	}
	if (!has_long_ascii_word(source)) return text.parse(p, options);
	if (!ordinary_start || !base.contains("has_call")
		|| !base.contains("has_index")
		|| !base.contains("nosep")) return text.parse(p, options);
	const bool skip_ref = source.find('(') == source.npos;
	const bool skip_io = source.find('[') == source.npos;
	bool skip_product = false;
	if (base.contains("var") && !base.contains("charvar")
		&& grammar.opt().auto_disambiguate
		&& grammar.opt().nodisambig_list.empty()
		&& options.tree_path == idni::parse_tree_path::bintree_path)
	{
		// Each possible operand of a product without a separator is then
		// a plain var_name, and their concatenation is the one variable
		// the rule order of bf prefers.
		std::string_view body(source);
		const auto last = body.find_last_not_of(" \t\r\n\v\f");
		if (last != body.npos && body[last] == '.')
			body = body.substr(0, last);
		skip_product = body.find_first_of("([{$<':.") == body.npos;
	}
	if (!skip_ref && !skip_io && !skip_product)
		return text.parse(p, options);
	std::set<std::string> narrowed = base;
	if (skip_ref) narrowed.erase("has_call");
	if (skip_io) narrowed.erase("has_index");
	if (skip_product) narrowed.erase("nosep");
	tau_guards::use(narrowed);
	auto r = text.parse(p, options);
	// a reading cut short by a limit is answered by the caller
	if (r.found || text.stopped()) return r;
	text.restart();
	tau_guards::use(base);
	return text.parse(p, options);
}

// -----------------------------------------------------------------------------
// htref-keyed containers

/**
 * @brief Transparent comparator ordering `htref` keys by `subtree_less` on the
 * underlying `tref`, enabling heterogeneous lookup by raw `tref`.
 */
template <NodeType node>
struct subtree_htref_less {
	using is_transparent = void;
	/// Normalize either key form to the `tref` that `subtree_less` orders.
	static tref to_tref(const htref& h) { return h->get(); }
	static tref to_tref(tref t) { return t; }
	bool operator()(const auto& a, const auto& b) const {
		return subtree_less<node>{}(to_tref(a), to_tref(b));
	}
};

/**
 * @brief Ordered map keyed by `htref` with heterogeneous `tref` lookup.
 *
 * The `htref` keys pin the referenced bintree nodes alive across
 * `bintree<node>::gc()` (via the non-expired `weak_ptr` entries in `M`), so
 * long-lived maps of this type need no explicit keep-walk. Iteration order
 * matches `subtree_map` (ordered by `subtree_less` on the underlying `tref`).
 */
template <NodeType node, typename PT>
using subtree_htref_map = std::map<htref, PT, subtree_htref_less<node>>;

/**
 * @brief Packed bit-field AST node for Tau formula trees.
 *
 * A `node` encodes the nonterminal id (`nt`) and a `term` flag as bit-fields,
 * with separate fields for inline data (`data`), a BA type id (`ba_type`),
 * and a pre-computed hash (`hash`). The term flag indicates whether this is a
 * term (bf) or formula (wff).
 *
 * `node` also exports type aliases (`constant`, `ba`) so they are accessible
 * everywhere a `node` type parameter is in scope, avoiding repeated template
 * argument threading.
 *
 * @tparam BAs Pack of Boolean algebra types satisfying `BAsPack`.
 */
template <typename... BAs>
requires BAsPack<BAs...>
struct node {
	using node_t = node<BAs...>;
	using type = tau_parser::nonterminal;   ///< Nonterminal enum type.
	using constant = std::variant<BAs...>;  ///< BA constant variant type.
	using bas_tuple = std::tuple<BAs...>;   ///< BA pack, for descriptor folds.
	using constant_with_type = std::pair<constant, tref>;
	using ba = tau_lang::base_ba_dispatcher<BAs...>; ///< BA dispatcher alias.

	// Pinned to 64 bits rather than following size_t: on wasm32 size_t is
	// 32 bits, which would shrink data_bits well below int_t's 32-bit
	// range and corrupt any negative value stored in `data`. Fixing T
	// keeps `data`'s width, and therefore the sign/range semantics of
	// every stored integer, the same on every target.
	using T = uint64_t;

	// bit sizes
	static constexpr size_t bits      = std::numeric_limits<T>::digits;
	static constexpr size_t nt_bits   = tau_parser_data::nt_bits;
	// Two 1-bit fields (term and ext) share the word with nt and data, so
	// both must be accounted for here, not just one.
	static constexpr size_t data_bits = bits - nt_bits - 2;

	// masks and shifts
	// Built from T, not size_t: on wasm32 size_t is 32 bits, so shifting
	// it by data_bits (more than 32) would be undefined behavior.
	static constexpr T nt_mask = (T(1) << nt_bits) - T(1);
	static constexpr T data_mask = (T(1) << data_bits) - T(1);
	static constexpr size_t ext_shift = data_bits;
	static constexpr size_t term_shift = ext_shift + 1;
	static constexpr size_t nt_shift = term_shift + 1;
	static_assert(nt_shift + nt_bits == bits,
		"nt/term/ext/data must exactly fill the word");

	const T nt   : nt_bits   = 0; ///< Nonterminal id.
	const T term : 1         = 0; ///< 1 = is term (bf), 0 = is formula (wff).
	const T ext  : 1         = 0; ///< 1 = data stored in child (not yet used).
	const T data : data_bits = 0; ///< Inline data (meaning depends on `nt`).
	const uint32_t ba_type;       ///< Boolean-algebra type id.
	const uint64_t hash;          ///< Pre-computed hash for fast equality checks.

	/**
	 * @brief Generic constructor.
	 * @param nt Nonterminal id.
	 * @param data Inline data payload.
	 * @param is_term 1 if this node is a term.
	 * @param ba_type BA type id.
	 * @param ext Extension flag (unused, always 0).
	 */
	constexpr node(size_t nt = 0, T data = 0, size_t is_term = 0,
			size_t ba_type = 0, size_t ext = 0) noexcept;

	/** @brief Return a copy with the BA type id changed to @p new_ba. */
	node ba_retype(size_t new_ba) const;
	/** @brief Return a copy with the inline data changed to @p new_data. */
	node replace_data(T new_data) const;

	/** @brief Construct a BA-constant node with value index @p v and type @p ba_tid. */
	static constexpr node_t ba_constant(T v, size_t ba_tid = 0);

	/** @brief Construct a BA-typed terminal node of type @p nt with BA type @p ba_tid. */
	static constexpr node_t ba_typed(type nt, size_t ba_tid = 0);

	/** @brief Construct an input I/O-variable node with type @p ba_tid. */
	static constexpr node_t input_variable(size_t ba_tid = 0);
	/** @brief Construct an output I/O-variable node with type @p ba_tid. */
	static constexpr node_t output_variable(size_t ba_tid = 0);

	/** @brief Return the string name of nonterminal @p nt. */
	static const std::string& name(size_t nt);
	/** @brief Return the string name of this node's nonterminal. */
	const std::string& name() const;

	/** @brief Return this node's nonterminal id narrowed to `size_t`. */
	size_t get_nt() const;

	/** @brief Return this node's string pool id narrowed to `size_t`. */
	size_t get_string_id() const;
	/** @brief Return this node's BA-constant registry id narrowed to `size_t`. */
	size_t get_ba_constant_id() const;

	/** @brief Reinterpret the inline `data` field as `int_t`. */
	int_t as_int() const;
	/**
	 * @brief The inline `data` of an integer node: the 32-bit pattern of
	 * @p i, which fits data_bits, so as_int() reads @p i back on every target.
	 */
	static constexpr T integer_data(int_t i) {
		return static_cast<T>(static_cast<uint32_t>(i));
	}

	/** @brief Return the full 64-bit payload. */
	uint64_t get_data() const;

	/**
	 * @brief Three-way comparison: by hash, then nt, ba_type and ext, then
	 * the pooled string for a string nonterminal or the raw data otherwise.
	 * The term bit is not compared (it follows from nt).
	 */
	std::weak_ordering operator<=>(const node& that) const;
	/** @brief Strict less-than. */
	constexpr bool     operator<  (const node& that) const;
	/** @brief Less-than-or-equal. */
	constexpr bool     operator<= (const node& that) const;
	/** @brief Greater-than. */
	constexpr bool     operator>  (const node& that) const;
	/** @brief Greater-than-or-equal. */
	constexpr bool     operator>= (const node& that) const;
	/** @brief Equality. */
	constexpr auto     operator== (const node& that) const;
	/** @brief Inequality. */
	constexpr auto     operator!= (const node& that) const;

	/**
	 * @brief Compute this node's content hash (the value that initializes
	 * `hash`): nt, the type name, ext, and the pooled string or constant
	 * content rather than the pool index.
	 */
	uint64_t hashit() const;
};

/// @brief Placeholder for parser nonterminal grouping.
/// Defined to support parser integration hooks; may be extended in future.
struct tau_parser_nonterminal_groups {
	// Enum for parser infrastructure compatibility
	enum parser_nt : size_t {
		typeable_symbol = 1000  ///< Placeholder nonterminal id for typeable symbols
	};
};

/**
 * @brief Tau formula AST, extending `lcrs_tree<node>` with Tau-specific operations.
 *
 * `tree<node>` is the central data structure for Tau terms and formulas.
 * It is typically created through the static `get(...)` factory overloads or
 * transformed from a `tau_parser::tree` parse result.
 *
 * Key sub-APIs (each in its own `.tmpl.h` implementation file):
 * - **Direct tree API** (`get`, `child`, `trim`, etc.)
 * - **Traverser** (`traverser` / `tt`) — fluent tree navigation via `|` / `||`
 * - **Builders** (`build_wff_*`, `build_bf_*`, etc.) — formula construction
 * - **From-parser** (`get(string)`, `get(parse_result)`) — parse-to-tree conversion
 *
 * @tparam node Tree node type satisfying `NodeType` (usually `node<BAs...>`).
 */
template <NodeType node>
struct
#ifdef _MSC_VER
	// MSVC places only the first empty base at offset 0 and pads the class
	// for the others. A tree must be exactly its node: get() views a node of
	// the parser's storage as a tree, and a tree copy reads sizeof(tree) bytes.
	__declspec(empty_bases)
#endif
	tree : public lcrs_tree<node>, public tau_parser_nonterminals,
	    public tau_parser_nonterminal_groups {
	using node_type = node;
	using base_t = lcrs_tree<node>;
	using parse_tree = tau_parser::tree;
	using tau = tree<node>;
	using constant = node::constant;
	using constant_with_type = node::constant_with_type;

	struct get_options; // fwd

	// -----------------------------------------------------------------------
	// Direct tree API
	// -----------------------------------------------------------------------

	/** @brief Return a `tref` for this node instance. */
	tref get() const;
	/** @brief Return the `tree` object for @p id. */
	static const tree& get(const tref id);
	/** @brief Return the `tree` object for handle @p h. */
	static const tree& get(const htref& h);
	/** @brief Return a handle ref for @p id. */
	static htref geth(tref id);
	/** @brief Return a handle ref for @p n. */
	static htref geth(const tree& n);
	/** @brief Number of interned tree nodes (size of `bintree<node>::M()`). */
	static size_t m_size();
	/**
	 * @brief The topmost nodes of this tree that satisfy @p query, in pre
	 * order, each equal subtree once: what `lcrs_tree::select_top` gives,
	 * in time linear in the nodes visited.
	 *
	 * The parser library's select_top searches the nodes selected so far
	 * for each new one, which is quadratic in their number: an executable
	 * that writes out each step up to a far fixed step names one io
	 * variable per step, and each walk of it took seconds at 12000 steps
	 * and did not end at 100000. The visit already passes each equal
	 * subtree once, by the same equality, so that search never finds one.
	 * A walk that visits many nodes checks the limits of the command
	 * every `limits_poll_period` nodes, so a time or memory limit stops it.
	 */
	trefs select_top(const auto& query) const;
	/**
	 * @brief Empty every cache made with `create_cache` and drop what the
	 * other gc callbacks index.
	 *
	 * Runs the gc callbacks with no survivor. No node is freed, so the
	 * callback of an index that is no cache (`ba_types::type_tree_to_idx`)
	 * makes it whole again then. It must not list the nodes: it runs
	 * after a command that used up the memory, and a list of all of them
	 * takes hundreds of megabytes there.
	 * Must not run while a caller holds a reference into a cache.
	 */
	static void clear_caches();

	/** @brief Transform parse tree @p t to a tree using @p options. */
	static result<tref> get(const tau_parser::tree& t, get_options& options);
	/** @brief Transform parse tree @p t to a tree using @p options (rvalue). */
	static result<tref> get(const tau_parser::tree& t, get_options&& options);
	/** @brief Re-register tree @p n in post-order (useful after structural edits). */
	static tref reget(tref n);

	/** @brief Create node @p v with children @p ch without triggering hooks. */
	static tref get_raw(const node& v, const tref* ch = nullptr,
					size_t len = 0, tref r = nullptr);

	/** @brief Return a copy of @p n with right sibling updated to @p r. */
	static tref get(tref n, tref r);

	/** @brief Return a copy of this node with its value replaced by @p v. */
	tref replace_value(const node& v) const;

	/** @brief Create a leaf node with value @p v. */
	static tref get(const node& v);
	/** @brief Create node @p v with single child @p ch. */
	static tref get(const node& v, tref ch);
	/** @brief Create node @p v with children @p ch1, @p ch2. */
	static tref get(const node& v, tref ch1, tref ch2);
	/** @brief Create node @p v with @p len children from array @p ch. */
	static tref get(const node& v, const tref* ch, size_t len, tref r = nullptr);
	/** @brief Create node @p v with children from vector @p ch. */
	static tref get(const node& v, const trefs& ch, tref r = nullptr);
	/** @brief Create node @p v with children from initializer list @p ch. */
	static tref get(const node& v, const std::initializer_list<tref>& ch, tref r = nullptr);

	/** @brief Create node @p v with single child node @p ch. */
	static tref get(const node& v, const node& ch);
	/** @brief Create node @p v with two child nodes @p ch1, @p ch2. */
	static tref get(const node& v, const node& ch1, const node& ch2);
	/** @brief Create node @p v with @p len child nodes from @p ch array. */
	static tref get(const node& v, const node* ch, size_t len, tref r = nullptr);
	/** @brief Create node @p v with children from @p ch vector. */
	static tref get(const node& v, const std::vector<node>& ch, tref r = nullptr);
	/** @brief Create node @p v with children from initializer list @p ch. */
	static tref get(const node& v, const std::initializer_list<node>& ch, tref r = nullptr);

	/** @brief Create a leaf of nonterminal type @p nt. */
	static tref get(const node::type& nt);
	/** @brief Create a node of type @p nt with single child @p ch. */
	static tref get(const node::type& nt, tref ch);
	/** @brief Create a node of type @p nt with children @p ch1, @p ch2. */
	static tref get(const node::type& nt, tref ch1, tref ch2);
	/** @brief Create a node of type @p nt with @p len children from @p ch. */
	static tref get(const node::type& nt, const tref* ch, size_t len, tref r = nullptr);
	/** @brief Create a node of type @p nt with children vector @p ch. */
	static tref get(const node::type& nt, const trefs& ch, tref r = nullptr);
	/** @brief Create a node of type @p nt with children from initializer list. */
	static tref get(const node::type& nt, const std::initializer_list<tref>& ch, tref r = nullptr);
	/** @brief Create a string terminal node of type @p nt. */
	static tref get(const node::type& nt, const std::string& str);

	/** @brief Create a typed leaf of type @p nt with BA type @p ba_type_id. */
	static tref get_typed(const node::type& nt, size_t ba_type_id);
	/** @brief Create a typed node with single child and BA type. */
	static tref get_typed(const node::type& nt, tref ch, size_t ba_type_id);
	/** @brief Create a typed node with two children and BA type. */
	static tref get_typed(const node::type& nt, tref ch1, tref ch2, size_t ba_type_id);
	/** @brief Create a typed node with @p len children from @p ch. */
	static tref get_typed(const node::type& nt, const tref* ch, size_t len,
				size_t ba_type_id, tref r = nullptr);
	/** @brief Create a typed node with children vector and BA type. */
	static tref get_typed(const node::type& nt, const trefs& ch, size_t ba_type_id, tref r = nullptr);
	/** @brief Create a typed node with children list and BA type. */
	static tref get_typed(const node::type& nt,
				const std::initializer_list<tref>& ch, size_t ba_type_id, tref r = nullptr);
	/** @brief Create a typed string terminal with BA type. */
	static tref get_typed(const node::type& nt, const std::string& str, size_t ba_type_id);

	/**
	 * @brief Create a `num` literal node from @p n. The node keeps only the
	 * low `node::data_bits` bits of @p n, so @p n must fit them.
	 */
	static tref get_num(uint64_t n);
	/** @brief Create an `integer` literal node from @p i. */
	static tref get_integer(int_t i);

	/** @brief Create a BA-constant node from @p constant and type tree @p type_tree. */
	static tref get_ba_constant(const constant& constant, const tref type_tree);
	/** @brief Create a BA-constant node from @p constant and type id @p ba_type_id. */
	static tref get_ba_constant(const constant& constant, size_t ba_type_id);
	/**
	 * @brief Parse source string @p constant_source as a constant of the
	 * type @p type_tree names; same contract as `get_ba_constant_from_source`.
	 */
	static result<tref> get_ba_constant(const std::string& constant_source, tref type_tree);
	/**
	 * @brief Parse the pre-interned source @p constant_source_sid as a
	 * constant of type @p ba_type_id (`> 0`).
	 * @return The constant node, or a `parse_error` naming the source and
	 * the type when the source does not parse for that type.
	 */
	static result<tref> get_ba_constant_from_source(size_t constant_source_sid, size_t ba_type_id);
	/**
	 * @brief Create a BA-constant node from pre-registered constant id and
	 * type id; fails when @p constant_id is not in the pool.
	 */
	static result<tref> get_ba_constant(size_t constant_id, size_t ba_type_id);
	/** @brief Create a BA-constant node from a typed-constant pair. */
	static tref get_ba_constant(const std::pair<constant, tref>& typed_const);
	/** @brief Create a BA-constant node from an optional typed-constant pair; nullptr when empty. */
	static tref get_ba_constant(const std::optional<std::pair<constant, tref>>& typed_const);


	// -----------------------------------------------------------------------
	// Children
	// -----------------------------------------------------------------------
	/** @brief Return the number of direct children. */
	size_t children_size() const;
	/** @brief Fill @p ch array with up to @p len child refs; update @p len. */
	bool get_children(tref *ch, size_t& len) const;
	/** @brief Return child refs as a vector. */
	trefs get_children() const;
	/** @brief Return a lazy range over child refs. */
	tref_range<node> children() const;
	/** @brief Return a lazy range over child `tree` objects. */
	tree_range<tree> children_trees() const;

	/** @brief Return the @p n-th child ref (0-indexed). */
	tref child(size_t n) const;
	/** @brief Return the first child ref. */
	tref first()  const;
	/** @brief Return the second child ref. */
	tref second() const;
	/** @brief Return the third child ref. */
	tref third()  const;
	/** @brief Return the only child ref (asserts exactly one child). */
	tref only_child() const;
	/** @brief Return `true` if this node has at least one child. */
	bool has_child() const;

	/** @brief Return the first child's ref (shorthand for `first()`). */
	tref trim() const;
	/** @brief Return the first child's ref for @p t. */
	static tref trim(tref t);
	/** @brief Return the first child of the first child's ref. */
	tref trim2() const;
	/** @brief Return the first child of the first child's ref for @p t. */
	static tref trim2(tref t);

	/** @brief Return the @p n-th child as a `tree` reference. */
	const tree& operator[](size_t n) const;
	/** @brief Return the @p n-th child as a `tree` reference. */
	const tree& child_tree(size_t n) const;
	/** @brief Return the first child as a `tree` reference. */
	const tree& first_tree()  const;
	/** @brief Return the second child as a `tree` reference. */
	const tree& second_tree() const;
	/** @brief Return the third child as a `tree` reference. */
	const tree& third_tree()  const;
	/** @brief Return the only child as a `tree` reference. */
	const tree& only_child_tree() const;
	/** @brief Return the right sibling as a `tree` reference. */
	const tree& right_sibling_tree() const;

	// -----------------------------------------------------------------------
	// Printing / debugging
	// -----------------------------------------------------------------------
	/**
	 * @brief Pretty-print this node to @p o. Text for the user shows the
	 * operators pack_lower_readings rewrote as they are written
	 * (pack_raise_readings), unless @p as_is.
	 */
	std::ostream& print(std::ostream& o, bool as_is = false) const;
	/** @brief Print the subtree structure to @p o, indented by @p s. */
	std::ostream& print_tree(std::ostream& o, size_t s = 0) const;
	/** @brief Return a pretty-printed string for this node. */
	std::string to_str() const;
	/** @brief Return the subtree structure as a string. */
	std::string tree_to_str() const;
	/** @brief Return a debug dump string for this subtree. */
	std::string dump_to_str(bool subtree = true) const;
	/** @brief Dump this subtree to @p os. */
	std::ostream& dump(std::ostream& os, bool subtree = true) const;
	/** @brief Dump this subtree to `std::cout`. */
	const tree& dump(bool subtree = true) const;
	/** @brief Dump subtree rooted at @p n to @p os. */
	static std::ostream& dump(std::ostream& os, tref n, bool subtree = true);

	// -----------------------------------------------------------------------
	// Node type category helpers
	// -----------------------------------------------------------------------
	/** @brief Return `true` if @p nt represents a numeric terminal. */
	static bool is_digital_nt(size_t nt);
	/** @brief Return `true` if @p nt represents a string terminal. */
	static bool is_string_nt(size_t nt);
	/** @brief Return `true` if @p nt is a term nonterminal under parent @p parent_nt. */
	static bool is_term_nt(size_t nt, size_t parent_nt);
	/** @brief Return `true` if @p nt is any term nonterminal. */
	static bool is_term_nt(size_t nt);

	// -----------------------------------------------------------------------
	// Fast access helpers
	// -----------------------------------------------------------------------
	/** @brief Return the full 64-bit payload. */
	uint64_t data() const;
	/** @brief Return the full 64-bit payload of the first child. */
	uint64_t child_data() const;

	/** @brief Return `true` if this node's nonterminal id equals @p nt. */
	bool is(size_t nt) const;
	/** @brief Return `true` if this node stores a string. */
	bool is_string() const;
	/** @brief Return `true` if this node stores an integer. */
	bool is_integer() const;
	/** @brief Return `true` if this node stores a num literal. */
	bool is_num() const;
	/** @brief Return `true` if this is a BA-constant node. */
	bool is_ba_constant() const;
	/** @brief Return `true` if this is a term (bf) node. */
	bool is_term() const;
	/** @brief Return `true` if this is an input I/O variable. */
	bool is_input_variable() const;
	/** @brief Return `true` if this is an output I/O variable. */
	bool is_output_variable() const;

	/** @brief Return `true` if this node equals the BA zero constant. */
	bool equals_0() const;
	/** @brief Return `true` if this node equals the BA one constant. */
	bool equals_1() const;
	/** @brief Return `true` if this node equals the wff `F` constant. */
	bool equals_F() const;
	/** @brief Return `true` if this node equals the wff `T` constant. */
	bool equals_T() const;

	/** @brief Return `true` if the first child's nonterminal id equals @p nt. */
	bool child_is(size_t nt) const;

	/** @brief Return this node's nonterminal as a `node::type` enum value. */
	node::type get_type() const;
	/** @brief Return the string name of this node's nonterminal. */
	const std::string& get_type_name() const;
	/** @brief Return the string stored in this terminal node. */
	const std::string& get_string() const;
	/** @brief Return this node's string pool id narrowed to `size_t`. */
	size_t get_string_id() const;
	/** @brief Return the integer stored in this terminal node. */
	int_t get_integer() const;
	/** @brief Return the full 64-bit payload of this num literal. */
	uint64_t get_num() const;
	/** @brief Return the BA-constant registry id for this node. */
	size_t get_ba_constant_id() const;
	/**
	 * @brief Return the BA constant value for this node; a
	 * default-constructed constant when the pool lookup fails.
	 */
	constant get_ba_constant() const;
	/**
	 * @brief The pooled BA constant of this node, shared instead of
	 * copied (ba_constants::get_shared); a default-constructed constant
	 * when the pool lookup fails, as get_ba_constant().
	 */
	std::shared_ptr<const constant> get_ba_constant_shared() const;
	/** @brief Return the BA type id for this node. */
	size_t get_ba_type() const;
	/** @brief Return the BA type tree of this node's type id, or the error of the lookup. */
	result<tref> get_ba_type_tree() const;
	/** @brief Return the free variables reachable from this node. */
	const trefs& get_free_vars() const;

	/** @brief Return a copy of @p term with its own BA type annotation and
 * `typed` children removed. Shallow: descendants keep their types, and
 * ba_constants keep theirs (their data is a typed pool index). */
	static tref untype(tref term);

	// -----------------------------------------------------------------------
	// Substitution (tau_tree_substitute.tmpl.h)
	// -----------------------------------------------------------------------

	/// Applied once to every reference argument the substitution changed,
	/// and to every changed node a `hook_target` names. The identity by
	/// default.
	using argument_hook = std::function<tref(tref)>;
	/// Asked of every node before the walk enters it. An empty one is no
	/// guard at all: the walk then enters everything and asks nothing.
	using descent_guard = std::function<bool(tref)>;
	/// Names the nodes that go through the argument hook as well once the
	/// substitution changed them. An empty one names none.
	using hook_target = std::function<bool(tref)>;

	/**
	 * @brief This subtree with every occurrence of @p that replaced by
	 * @p with.
	 *
	 * One pre-order walk over the original subtree. It stops at every node
	 * it replaces, so a replacement is never entered again: the
	 * substitution is simultaneous, and @p that may occur inside @p with.
	 *
	 * @p that is any subtree and is matched exactly as given, by content.
	 * A variable is the common key, bare or as the `bf(variable)` term;
	 * either spelling identifies the variable for the occurrence guard and
	 * the compose. In the BDD regime a key and its replacement are `bf`
	 * terms.
	 *
	 * When every key is a variable, a `wff` or `bf` node is entered only if
	 * one of them may be free in it: a chain link is entered on its chain's
	 * answer, a node with a cached answer on its own. An untouched subtree
	 * comes back as the same tref, and a key rebound below a node is left
	 * alone.
	 *
	 * @p with is prepared once: the bound variables of every binder inside
	 * it, inside the leaves of a BDD-backed one included, are renamed apart
	 * (`rename_apart`), so no binder of this subtree shares an id with one
	 * of @p with. Binder ids are never renumbered here. A BDD-backed @p with
	 * stays its BDD: an occurrence in the tree (a BDD leaf, a reference
	 * argument, an order atom) receives its spelling
	 * (`convert_to_tau_terms`), built once per call on first need.
	 *
	 * A BDD-backed term keeps its variables in the BDD store, not as tree
	 * nodes, and is rewritten there: its leaves first, by this same
	 * substitution and only when a key is free in one of them, then one
	 * `bdd_compose` for the key variables, each replacement as its own BDD
	 * (a plain one built under the library's one order).
	 *
	 * A reference argument is rewritten by this same substitution and then
	 * passed through @p on_argument, once per argument that changed,
	 * however many places reach it. A reference nested inside an argument
	 * is finished first.
	 *
	 * A node @p hooked names is rewritten whole the same way and, if that
	 * changed it, passed through @p on_argument once per call however many
	 * places reach it; its parent is rebuilt around the hook's result. The
	 * default names no node.
	 *
	 * @p descend, when one is given, is asked of every node before the
	 * walk enters it: the root, the nodes of a BDD leaf and the nodes of a
	 * reference argument alike. A node it turns away is left as it stands,
	 * everything under it included, occurrences included. Under
	 * `while_is_boolean_operation`, which enters the Boolean operations
	 * and the functional quantifiers alone, a key must be given as the
	 * `bf`-wrapped term: a bare `variable` node is no Boolean operation
	 * and is never visited. The default is no guard, and no node is asked.
	 *
	 * Every rebuilt node goes through the hooked `tree::get`, so the
	 * construction hooks apply on the way up. Nothing else is re-shaped
	 * beyond what @p on_argument returns: a chain keeps its nesting minus
	 * the rewritten members.
	 */
	tref substitute(tref that, tref with,
		const argument_hook& on_argument = identity,
		const descent_guard& descend = {},
		const hook_target& hooked = {}) const;
	/** @brief This subtree with every key of @p changes replaced by its value, all at once. */
	tref substitute(const subtree_map<node, tref>& changes,
		const argument_hook& on_argument = identity,
		const descent_guard& descend = {},
		const hook_target& hooked = {}) const;

	/// A substitution PREPARED once and applied by any number of walks
	/// (`substitute(tref, const substitution&, ...)`), each walk reusing
	/// what an earlier one built. One thread at a time.
	struct substitution {
		/// Matched node → its replacement; a variable key in its `bf`
		/// wrapper.
		subtree_map<node, tref> changes;
		/// Key variable → its replacement, ordered by the variable.
		/// Duplicates are kept: two keys naming one variable are two
		/// pairs, and the compose is entitled to see both. The
		/// occurrence guard searches this and the BDD compose iterates
		/// it, so one container serves both.
		std::vector<std::pair<tref, tref>> by_variable;
		/// Every key is a variable, so the occurrence guard applies.
		bool keys_are_variables = true;
		/// The node types the keys have. A match is by content and
		/// content includes the type, so a node of no key's type
		/// cannot be one and is never looked up.
		std::bitset<size_t(1) << node::nt_bits> key_types;
		/// The free variables of the replacements, for Debug's capture
		/// check; empty in Release.
		trefs free_in_with;
		/// Reference argument or named node → its result after the
		/// hook, so a shared one is rewritten once, whichever walk
		/// meets it first; every walk over one substitution therefore
		/// passes the same hook.
		mutable subtree_unordered_map<node, tref> hook_memo;
		/// The caller's guard, asked before entering a node at every
		/// depth the call reaches, so the leaves of a BDD and the
		/// arguments of a reference see the one the top saw. Null
		/// where there is none, which is what spares a plain
		/// substitution a call per node. It points at the caller's
		/// argument, which outlives the walk.
		const descent_guard* descend = nullptr;
		/// The caller's `hook_target`, null where there is none, which
		/// spares a plain substitution a call per node. It points at the
		/// caller's argument, which outlives the walk.
		const hook_target* hooked = nullptr;
		/// The key variables with their replacements as BDDs, in the
		/// order a compose wants them. Built at the first BDD-backed node
		/// a walk meets, at whatever depth, and reused by every later
		/// one. Empty is an answer, hence the flag.
		mutable bool compose_prepared = false;
		mutable std::vector<std::pair<tref, tau_bdd_ref<node>>>
			compose_subs;
		/// A BDD-backed replacement → its spelling, built at its first
		/// occurrence in the tree.
		mutable subtree_unordered_map<node, tref> spellings;
	};
	/**
	 * @brief @p changes prepared for walks over @p formula, or over any
	 * term whose ids @p formula's largest id bounds: that id is the base
	 * the replacements' bound variables are renamed apart from.
	 */
	static substitution prepare(tref formula,
		const subtree_map<node, tref>& changes);
	/**
	 * @brief The walk of `substitute` over @p formula, by the prepared
	 * @p s. @p hook_root false exempts @p formula itself from the named
	 * kind: it is a node a caller rewrites whole and hooks.
	 */
	static tref substitute(tref formula, const substitution& s,
		const argument_hook& on_argument, bool hook_root = true);

	/// The bound variables of @p t, from formula binders and functional
	/// quantifiers alike, the leaves of its BDD-backed terms included,
	/// trimmed and sorted by `subtree_less`.
	static trefs bound_vars(tref t);
	/**
	 * @brief @p t with every bound variable renamed so that none equals a
	 * bound variable of @p n: each numeric id `k` becomes `k + base`, where
	 * `base` is the largest id in @p n or @p t. Every new id lies above
	 * every id in either tree, so one replacement over @p t renames
	 * without capture; it reaches the leaves of a BDD-backed term, which
	 * are rebuilt through `map_leaves`. The map is keyed by the variable
	 * node, so binders sharing an id are renamed alike, together with
	 * every occurrence in their scope. A bound variable whose name is not
	 * a number is left alone.
	 */
	static tref rename_apart(tref n, tref t);

	// -----------------------------------------------------------------------
	// From-parser API (tau_tree_from_parser.tmpl.h)
	// -----------------------------------------------------------------------

	/// Where the facts about the constants that a text applies as operators
	/// stand (second_order/so_link_operators.h): with the formula of a decision
	/// or a run, or as the premise of what is asked to be valid. A text for
	/// neither is refused.
	enum class facts_place { refused, conjunct, premise };

	/**
	 * @brief Options controlling parse-to-tree conversion.
	 */
	struct get_options {
		tau_parser::parse_options parse{};          ///< Underlying parser options.
		bool infer_ba_types = true;                 ///< Run BA type inference.
		bool flatten_adts = true;                   ///< Flatten ADT type_defs before inference.
		bool use_default_types = true;              ///< Fall back to tau type for unknowns.
		bool reget_with_hooks = true;               ///< Re-register nodes through hooks.
		// A command line: a formula with a forward reference in a clause
		// with since or trigger, a formula that calls a definition, and a
		// definition are left as written, for the command that takes the
		// formula to shift (defer_past_forward_shift).
		bool defer_past_forward_shift = false;
		// The text is an argument of solve: a name that it applies and that
		// has no definition is a free function, one of the unknowns, as under
		// the solve command.
		bool asks_functions = false;
		const std::vector<htref>* definition_heads = nullptr; ///< Known definition heads.
		subtree_map<node, size_t>* global_scope = nullptr;    ///< Pre-known global types.
		io_context<node>* context = nullptr;        ///< I/O stream context.
		/// A stream definition registers its stream in `context` but does
		/// not declare it (io_context::declared): the REPL declares it
		/// when its command runs (io_context::declare), so a declaration
		/// later on a line, after a `reset.` or refused, does not reach the
		/// commands before it.
		bool defer_declarations = false;
		// `type_def` trees accepted by earlier, separate parses, so a later
		// part of the same spec (or a later REPL line) can still resolve an
		// earlier `type` statement's name via adt_flatten's registry. The
		// parser's own resolution of that name is parse.dynamic_ctx's job.
		const std::vector<htref>* session_type_defs = nullptr;
		// Receives the tree as written: transformed from the parse tree,
		// before type inference and the rewrites after it (forward
		// references shifted into lookbacks). Read by the early-time
		// analysis (early_time.h).
		tref* as_written = nullptr;
		// Warn about the bare conjuncts, read at step 0 only, of a
		// specification the input states (warn_implicit_always_of_input).
		bool warn_implicit_always = false;
		// A decision or run checks the written input before any time shifts.
		result<bool> (*check_spec_time)(tref) = nullptr;
		// The tree a REPL history reference that stands as a formula
		// (`sat (%1) && ...`) stands for, spliced in before type inference
		// so that it keeps the types it has; nullptr refuses the reference
		// (the callee reports why). Null: such a reference stays as parsed.
		const std::function<tref(tref)>* history_lookup = nullptr;
		// The products of the parse tree that are written like applications
		// (products_like_applications), for a caller that has the text.
		const std::unordered_set<tref>* like_applications = nullptr;
		/// The text of the parse, to find them in: set by get(text).
		const std::string* source = nullptr;
		// A parsed subformula can get its time binder from a later caller.
		bool keep_free_time = false;
		// Receives the typed tree with its bare clauses scoped, before its
		// forward references are shifted and its operators written over the
		// types the engines read (type_inference_options::as_typed): a REPL
		// history entry keeps it, for a decision that takes the entry over
		// infinite traces to start every statement at step 0
		// (repl_evaluator::get_spec_as_written), and for a command that reads
		// it under the other trace semantics.
		tref* before_shift = nullptr;
		// With check_spec_time: the formula is one a decision or a run
		// takes, and every statement of it starts at step 0
		// (start_reads_at_zero_scope). A revision that an update applies
		// to a running interpreter clears it: it is checked as written, but
		// its statements keep the start the engine gives them.
		bool start_at_zero = true;
		// For a text that is no command: a command says it by its name.
		facts_place operator_facts = facts_place::refused;
	};

	/** @brief Convert parser @p result to a tree using @p options. */
	static result<tref> get(tau_parser::result& result, get_options& options);
	/** @brief Convert parser @p result to a tree using @p options (rvalue). */
	static result<tref> get(tau_parser::result& result, get_options&& options);
	/** @brief Parse @p str with default options. */
	static result<tref> get(const std::string& str);
	/** @brief Parse @p str with @p options. */
	static result<tref> get(const std::string& str, get_options& options);
	/** @brief Parse @p str with @p options (rvalue). */
	static result<tref> get(const std::string& str, get_options&& options);
	/** @brief Parse from stream @p is with @p options. */
	static result<tref> get(std::istream& is, get_options& options);
	/** @brief Parse from stream @p is with @p options (rvalue). */
	static result<tref> get(std::istream& is, get_options&& options);
	/** @brief Parse file @p filename with @p options. */
	static result<tref> get_from_file(const std::string& filename, get_options& options);
	/** @brief Parse file @p filename with @p options (rvalue). */
	static result<tref> get_from_file(const std::string& filename, get_options&& options);

	// -----------------------------------------------------------------------
	// Traverser / tt API (tau_tree_traverser.tmpl.h)
	// -----------------------------------------------------------------------

	struct traverser; // forward declaration

	/**
	 * @brief Typed value extractor for `traverser` pipelines.
	 *
	 * Used via `tt | extractor<T>` to pull typed data out of a traversal.
	 * @tparam result_type The extracted value type.
	 */
	template <typename result_type>
	struct extractor {
		using function = std::function<result_type(const traverser&)>;
		/** @brief Construct from a callable @p e. */
		extractor(const function& e);
		/** @brief Invoke the extractor on traverser @p t. */
		result_type operator()(const traverser& t) const;
	private:
		function e;
	};

	/**
	 * @brief Fluent tree-navigation wrapper.
	 *
	 * A `traverser` wraps one or more `tref` values. Use `| nt` to descend to
	 * the first child with nonterminal @p nt, `|| nt` to collect all such
	 * children, and `| extractor<T>` to extract a typed value.
	 */
	struct traverser {
		using type = typename node::type;

		/** @brief Construct a null traverser. */
		traverser();
		/** @brief Construct a traverser wrapping a single ref @p r. */
		traverser(tref r);
		/** @brief Construct a traverser wrapping a tree @p r. */
		traverser(const tree& r);
		/** @brief Construct a traverser from an optional ref. */
		traverser(const std::optional<tref>& r);
		/** @brief Construct a traverser from a handle ref. */
		traverser(const htref& r);
		/** @brief Construct a traverser over multiple refs. */
		traverser(const trefs& n);

		/** @brief Return `true` if this traverser holds at least one value. */
		bool has_value() const;
		/** @brief Explicit bool conversion: `true` if non-empty. */
		explicit operator bool() const;
		/** @brief Return the single ref value (asserts exactly one). */
		tref value() const;
		/** @brief Return the single value as a `tree` reference. */
		const tree& value_tree() const;
		/** @brief Return the @p n-th child of the single value as a `tree`. */
		const tree& operator[](size_t n) const;
		/** @brief Return all held refs as a vector. */
		trefs values() const;
		/** @brief Return each held ref wrapped in its own traverser. */
		std::vector<traverser> traversers() const;
		/** @brief Alias for `traversers()`. */
		std::vector<traverser> operator()() const;
		/** @brief Return `true` if the single value's nonterminal id equals @p nt. */
		bool is(size_t nt) const;
		/** @brief Return `true` if this traverser holds no values. */
		bool empty() const;
		/** @brief Return the number of held values. */
		size_t size() const;

		// Pre-defined extractors
		static const extractor<tref>                ref;            ///< Extract the single `tref`.
		static const extractor<trefs>               refs;           ///< Extract all `tref` values.
		static const extractor<htref>               handle;         ///< Extract as `htref`.
		static const extractor<const tree<node>&>   Tree;           ///< Extract the `tree` reference.
		static const extractor<traverser>           dump;           ///< Debug tool: dump to std::cout and return `*this`.
		static const extractor<traverser>           print_tree;     ///< Debug tool: print subtree to std::cout and return `*this`.
		static const extractor<type>                nt;             ///< Extract the nonterminal type.
		static const extractor<std::string>         string;         ///< Extract stored string.
		static const extractor<int_t>               integer;        ///< Extract stored integer.
		static const extractor<uint64_t>            num;            ///< Extract stored num.
		static const extractor<size_t>              data;           ///< Extract inline data.
		static const extractor<size_t>              ba_constant_id; ///< Extract BA-constant id.
		static const extractor<size_t>              ba_type;        ///< Extract BA type id.
		static const extractor<constant>            ba_constant;    ///< Extract BA constant value.
		static const extractor<traverser>           only_child;     ///< Descend to only child.
		static const extractor<traverser>           first;          ///< Descend to first child.
		static const extractor<traverser>           second;         ///< Descend to second child.
		static const extractor<traverser>           third;          ///< Descend to third child.
		static const extractor<traverser>           fourth;         ///< Descend to fourth child.
		static const extractor<traverser>           children;       ///< Collect all children.
		static const extractor<tref_range<node>>    children_range; ///< Lazy child ref range.
		static const extractor<tree_range<tree<node>>> children_trees_range; ///< Lazy child tree range.
		/** @brief Create a function-wrapping extractor from @p fn. */
		static const extractor<traverser> f(const auto& fn);

		/** @brief Descend to the first child with nonterminal @p nt. */
		traverser operator|(size_t nt) const;
		/** @brief Collect all children with nonterminal @p nt. */
		traverser operator||(size_t nt) const;
		/** @brief Extract a typed value using @p e. */
		template <typename result_type>
		result_type operator|(const extractor<result_type>&) const;
		/** @brief Extract a typed value using @p e (alias for `operator|`). */
		template <typename result_type>
		result_type operator||(const extractor<result_type>&) const;
	private:
		/** @brief Keep the non-null refs of @p n; no value if none. */
		void set_values(const trefs& n);
		bool has_value_ = true;
		trefs values_{};
	};

	/** @brief Wrap this node in a `traverser`. */
	traverser operator()() const;

	// -----------------------------------------------------------------------
	// Builder API (tau_tree_builders.tmpl.h): each member forwards to the
	// free function of the same name declared in tau_tree_builders.h.
	// -----------------------------------------------------------------------


	/** @brief Return the BA zero constant for type @p type_id. */
	static tref _0(size_t type_id);
	/** @brief Return the BA one constant for type @p type_id. */
	static tref _1(size_t type_id);
	/** @brief Return the wff `F` (false) constant. */
	static tref _F();
	/** @brief Return the wff `T` (true) constant. */
	static tref _T();
	/** @brief Return the trimmed (child-only) BA zero for @p type_id. */
	static tref _0_trimmed(size_t type_id);
	/** @brief Return the trimmed BA one for @p type_id. */
	static tref _1_trimmed(size_t type_id);
	/** @brief Return the trimmed wff `F`. */
	static tref _F_trimmed();
	/** @brief Return the trimmed wff `T`. */
	static tref _T_trimmed();
	/** @brief Return the `tree` for BA zero of @p type_id. */
	static const tree<node>& get_0(size_t type_id);
	/** @brief Return the `tree` for BA one of @p type_id. */
	static const tree<node>& get_1(size_t type_id);
	/** @brief Return the `tree` for wff `F`. */
	static const tree<node>& get_F();
	/** @brief Return the `tree` for wff `T`. */
	static const tree<node>& get_T();
	/** @brief Return the trimmed `tree` for BA zero of @p type_id. */
	static const tree<node>& get_0_trimmed(size_t type_id);
	/** @brief Return the trimmed `tree` for BA one of @p type_id. */
	static const tree<node>& get_1_trimmed(size_t type_id);
	/** @brief Return the trimmed `tree` for wff `F`. */
	static const tree<node>& get_F_trimmed();
	/** @brief Return the trimmed `tree` for wff `T`. */
	static const tree<node>& get_T_trimmed();

	// Formula builders
	/** @brief Build `sometimes n`. */
	static tref build_wff_sometimes(tref n);
	/** @brief Build `always n`. */
	static tref build_wff_always(tref n);
	// LTL(ABA) operators (F/finally is build_wff_sometimes above)
	/** @brief Build `l U r` — strong until (r must eventually hold). */
	static tref build_wff_until(tref l, tref r);
	/** @brief Build `l R r` — release (r holds up to and incl. first l). */
	static tref build_wff_release(tref l, tref r);
	/** @brief Build `l W r` — weak until (like U, but r may never hold). */
	static tref build_wff_weak_until(tref l, tref r);
	/** @brief Build `l S r` — since (past: r held once, l ever since). */
	static tref build_wff_since(tref l, tref r);
	/** @brief Build `l T r` — trigger (past dual of S). */
	static tref build_wff_trigger(tref l, tref r);
	/** @brief Build `x ? y : z` conditional. */
	static tref build_wff_conditional(tref x, tref y, tref z);
	/** @brief Build `all bound_var. subformula`. */
	static tref build_wff_all(tref bound_var, tref subformula,
		bool calculate_quant_id = true);
	/** @brief Build `all bound_vars[0], ..., bound_vars[n-1]. subformula`. */
	static tref build_wff_all_many(const trefs& bound_vars, tref subformula);
	/** @brief Build `ex bound_var. subformula`. */
	static tref build_wff_ex(tref bound_var, tref subformula,
		bool calculate_quant_id = true);
	/** @brief Build `ex bound_vars[0], ..., bound_vars[n-1]. subformula`. */
	static tref build_wff_ex_many(const trefs& bound_vars, tref subformula);
	/** @brief Build `l -> r`. */
	static tref build_wff_imply(tref l, tref r);
	/** @brief Build `l <- r`. */
	static tref build_wff_rimply(tref l, tref r);
	/** @brief Build `l <-> r`. */
	static tref build_wff_equiv(tref l, tref r);
	/** @brief Build `l || r`. */
	static tref build_wff_or(tref l, tref r);
	/** @brief Build disjunction over all formulas in @p wffs. */
	static tref build_wff_or(const auto& wffs);
	/** @brief Build `l ^^ r`. */
	static tref build_wff_xor(tref l, tref r);
	/** @brief Build `l && r`. */
	static tref build_wff_and(tref l, tref r);
	/** @brief Build conjunction over all formulas in @p wffs. */
	static tref build_wff_and(const auto& wffs);
	/** @brief Build `! n`. */
	static tref build_wff_neg(tref n);

	// Constraint builders
	/** @brief Build `ctnvar != num` constraint. */
	static tref build_wff_ctn_neq(tref ctnvar, tref num);
	/** @brief Build `ctnvar == num` constraint. */
	static tref build_wff_ctn_eq(tref ctnvar, tref num);
	/** @brief Build `ctnvar >= num` constraint. */
	static tref build_wff_ctn_gteq(tref ctnvar, tref num);
	/** @brief Build `ctnvar > num` constraint. */
	static tref build_wff_ctn_gt(tref ctnvar, tref num);
	/** @brief Build `ctnvar <= num` constraint. */
	static tref build_wff_ctn_lteq(tref ctnvar, tref num);
	/** @brief Build `ctnvar < num` constraint. */
	static tref build_wff_ctn_lt(tref ctnvar, tref num);

	// Term relational builders (wff using bf)
	/** @brief Build the interval `x <= y <= z`, as `x <= y && y <= z`. */
	static tref build_bf_interval(tref x, tref y, tref z);
	/** @brief Build `l = r`. */
	static tref build_bf_eq(tref l, tref r);
	/** @brief Build `l = 0`. */
	static tref build_bf_eq_0(tref l);
	/** @brief Build `l = 1`. */
	static tref build_bf_eq_1(tref l);
	/** @brief Build `l != r`. */
	static tref build_bf_neq(tref l, tref r);
	/** @brief Build `l != 0`. */
	static tref build_bf_neq_0(tref l);
	/** @brief Build `l <= r`. */
	static tref build_bf_lteq(tref l, tref r);
	/** @brief Build `!(l <= r)`. */
	static tref build_bf_nlteq(tref l, tref r);
	/** @brief Build `l > r`. */
	static tref build_bf_gt(tref l, tref r);
	/** @brief Build `!(l > r)`. */
	static tref build_bf_ngt(tref l, tref r);
	/** @brief Build `l >= r`. */
	static tref build_bf_gteq(tref l, tref r);
	/** @brief Build `!(l >= r)`. */
	static tref build_bf_ngteq(tref l, tref r);
	/** @brief Build `l < r`. */
	static tref build_bf_lt(tref l, tref r);
	/** @brief Build `!(l < r)`. */
	static tref build_bf_nlt(tref l, tref r);

	// Term (bf) builders
	/** @brief Build `fall l r`. */
	static tref build_bf_fall(tref l, tref r,
		bool calculate_quant_id = true);
	/** @brief Build `fex l r`. */
	static tref build_bf_fex(tref l, tref r,
		bool calculate_quant_id = true);
	/** @brief Build `l | r`. */
	static tref build_bf_or(tref l, tref r);
	/** @brief Build disjunction of all terms in @p bfs with type @p type_id. */
	static tref build_bf_or(const auto& bfs, size_t type_id);
	/** @brief Build `l !| r` (negated or). */
	static tref build_bf_nor(tref l, tref r);
	/** @brief Build `l ^ r`. */
	static tref build_bf_xor(tref l, tref r);
	/** @brief Build `l !^ r` (negated xor). */
	static tref build_bf_xnor(tref l, tref r);
	/** @brief Build `l & r`. */
	static tref build_bf_and(tref l, tref r);
	/** @brief Build conjunction of all terms in @p bfs with type @p type_id. */
	static tref build_bf_and(const auto& bfs, size_t type_id);
	/** @brief Build `l !& r` (negated and). */
	static tref build_bf_nand(tref l, tref r);
	/** @brief Build `l'` (complement). */
	static tref build_bf_neg(tref l);
	/** @brief Build `l << r` (left shift). */
	static tref build_bf_shl(tref l, tref r);
	/** @brief Build `l >> r` (right shift). */
	static tref build_bf_shr(tref l, tref r);
	/** @brief Build `l + r`. */
	static tref build_bf_add(tref l, tref r);
	/** @brief Build `l - r`. */
	static tref build_bf_sub(tref l, tref r);
	/** @brief Build `l * r`. */
	static tref build_bf_mul(tref l, tref r);
	/** @brief Build `l / r`. */
	static tref build_bf_div(tref l, tref r);
	/** @brief Build `l % r`. */
	static tref build_bf_mod(tref l, tref r);
	/** @brief Build `min(l, r)` (unsigned bitvector minimum). */
	static tref build_bf_min(tref l, tref r);
	/** @brief Build `max(l, r)` (unsigned bitvector maximum). */
	static tref build_bf_max(tref l, tref r);

	// Terminal, variable and constant builders
	/** @brief Build the `1` (top) constant of type @p ba_tid (`> 0`). */
	static tref build_bf_t_type(size_t ba_tid);
	/** @brief Build the `0` (bottom) constant of type @p ba_tid (`> 0`). */
	static tref build_bf_f_type(size_t ba_tid);
	/** @brief Build a raw BA-constant node for @p constant with type @p ba_type_id. */
	static tref build_ba_constant(const constant& constant, size_t ba_type_id);
	/** @brief Build a `bf` BA-constant node, optionally with right sibling @p right. */
	static tref build_bf_ba_constant(const constant& constant, size_t ba_type_id, tref right = nullptr);
	/** @brief Build the uninterpreted constant `<name1:name2>` of type @p type_id. */
	static tref build_bf_uconst(const std::string& name1, const std::string& name2, size_t type_id);
	/** @brief Build a variable-name node from string id @p sid. */
	static tref build_var_name(size_t sid);
	/** @brief Build a variable-name node from @p name. */
	static tref build_var_name(const std::string& name);
	/**
	 * @brief Build the var_name node `<prefix><index>`: "i" for input
	 * streams, "o" for output streams (the out-var builders pass "o").
	 */
	static tref build_var_name_indexed(size_t index,
		const std::string& prefix = "i");
	/** @brief Build a canonised I/O variable from @p name. */
	static tref build_canonized_io_var(const std::string& name);
	/**
	 * @brief Build a typed variable with a fresh name `_X<n>`, from a
	 * global counter (not thread-safe).
	 */
	static tref build_variable(size_t type_id);
	/** @brief Build a typed variable with name node @p var_name_node. */
	static tref build_variable(tref var_name_node, size_t type_id);
	/** @brief Build a typed variable from string @p name. */
	static tref build_variable(const std::string& name, size_t type_id);
	/** @brief Build a bf-level typed variable. */
	static tref build_bf_variable(tref var_name_node, size_t type_id);
	/** @brief Build a bf-level typed variable (auto name). */
	static tref build_bf_variable(size_t type_id);
	/** @brief Build a bf-level typed variable from @p name. */
	static tref build_bf_variable(const std::string& name, size_t type_id);
	/** @brief Build an untyped bf-level variable from @p name. */
	static tref build_bf_variable(const std::string& name);
	/** @brief Build an input I/O variable. */
	static tref build_in_var(tref var_name_node, size_t type_id);
	/** @brief Build an input I/O variable with explicit offset node. */
	static tref build_in_var(tref var_name_node, tref offset_node, size_t type_id);
	/** @brief Build an input variable at discrete time position @p pos. */
	static tref build_in_var_at_n(tref var_name_node, int_t pos, size_t type_id);
	/** @brief Build an input variable at position @p pos from @p name. */
	static tref build_in_var_at_n(const std::string& name, int_t pos, size_t type_id);
	/** @brief Build an indexed input variable at position @p pos. */
	static tref build_in_var_at_n_indexed(size_t index, int_t pos, size_t type_id);
	/** @brief Build an input variable at the current time symbol @p t. */
	static tref build_in_var_at_t(tref var_name_node, size_t type_id, std::string t = "t");
	/** @brief Build an indexed input variable at @p t. */
	static tref build_in_var_at_t_indexed(size_t index, size_t type_id, std::string t = "t");
	/** @brief Build an input variable at `t - shift`. */
	static tref build_in_var_at_t_minus(tref var_name_node, size_t shift, size_t type_id, std::string t = "t");
	/** @brief Build an input variable at `t - shift` from @p var_name. */
	static tref build_in_var_at_t_minus(const std::string& var_name, size_t shift, size_t type_id, std::string t = "t");
	/** @brief Build an indexed input variable at `t - shift`. */
	static tref build_in_var_at_t_minus_indexed(size_t index, size_t shift, size_t type_id, std::string t = "t");
	/** @brief Build an output I/O variable. */
	static tref build_out_var(tref var_name_node, size_t type_id);
	/** @brief Build an output I/O variable with explicit offset node. */
	static tref build_out_var(tref var_name_node, tref offset_node, size_t type_id);
	/** @brief Build an output variable at position @p pos. */
	static tref build_out_var_at_n(tref var_name_node, int_t pos, size_t type_id);
	/** @brief Build an output variable at position @p pos from @p name. */
	static tref build_out_var_at_n(const std::string& name, int_t pos, size_t type_id);
	/** @brief Build an indexed output variable at position @p pos. */
	static tref build_out_var_at_n_indexed(size_t index, int_t pos, size_t type_id);
	/** @brief Build an output variable at @p t. */
	static tref build_out_var_at_t(tref var_name_node, size_t type_id, std::string t = "t");
	/** @brief Build an indexed output variable at @p t. */
	static tref build_out_var_at_t_indexed(size_t index, size_t type_id, std::string t = "t");
	/** @brief Build an output variable at `t - shift`. */
	static tref build_out_var_at_t_minus(tref var_name_node, size_t shift, size_t type_id, std::string t = "t");
	/** @brief Build an output variable at `t - shift` from @p io_var_node. */
	static tref build_out_var_at_t_minus(const std::string& io_var_node, size_t shift, size_t type_id, std::string t = "t");
	/** @brief Build an indexed output variable at `t - shift`. */
	static tref build_out_var_at_t_minus_indexed(size_t index, size_t shift, size_t type_id, std::string t = "t");

	/** @brief Build a full `spec` tree from an `rr<node>` recurrence relation. */
	static tref build_spec(const rr<node>& nso_rr);

	// Reference and symbol builders
	/** @brief Build a symbol node from string id @p sid. */
	static tref build_sym(size_t sid);
	/** @brief Build a symbol node from @p sym_name. */
	static tref build_sym(const std::string& sym_name);
	/** @brief Build an offsets node from @p offsets vector. */
	static tref build_offsets(const trefs& offsets);
	/** @brief Build an offsets node from @p offset string. */
	static tref build_offsets(const std::string& offset);
	/** @brief Build an offsets node from @p offsets string vector. */
	static tref build_offsets(const std::vector<std::string>& offsets);
	/** @brief Build a shift node for @p var at @p shift. */
	static tref build_shift(tref var, size_t shift);
	/**
	 * @brief Build a shift node `var_name - shift` over the untyped variable
	 * named @p var_name. The free `build_shift` by name takes a type id
	 * before the shift instead.
	 */
	static tref build_shift(const std::string& var_name, size_t shift);
	/** @brief Build a `ref_args` node from @p args. */
	static tref build_ref_args(const trefs& args);
	/** @brief Build a `ref_args` node from variable names and type @p type_id. */
	static tref build_ref_args(const std::vector<std::string>& vars, size_t type_id);
	/** @brief Build a recurrence-relation reference `sym(args)`. */
	static tref build_ref(tref sym, const trefs& args);
	/** @brief Build a recurrence-relation reference from @p sym_name. */
	static tref build_ref(const std::string& sym_name, const trefs& args);
	/** @brief Build a full RR reference `sym[offsets](args)`. */
	static tref build_rr_ref(tref sym, const trefs& offsets, const trefs& args);
	/** @brief Build `sym_name[offsets](args)`. */
	static tref build_rr_ref(const std::string& sym_name, const trefs& offsets, const trefs& args);
	/** @brief Build `sym_name[offset](args)` from a single string offset. */
	static tref build_rr_ref(const std::string& sym_name, const std::string offset, const trefs& args);
	/** @brief Build `sym_name[offset](args)` from an integer offset. */
	static tref build_rr_ref(const std::string& sym_name, size_t offset, const trefs& args);
	/** @brief Build `sym[offset - shift](args)`. */
	static tref build_rr_ref(tref sym, tref offset, size_t shift, const trefs& args);
	/** @brief Build `sym_name[offset - shift](args)`. */
	static tref build_rr_ref(const std::string& sym_name, tref offset, size_t shift, const trefs& args);
	/** @brief Build `sym_name[offset_str - shift](args)`. */
	static tref build_rr_ref(const std::string& sym_name, const std::string& offset, size_t shift, const trefs& args);

private:
	using tt = traverser;

	/**
	 * @brief Prepare one (@p key, @p value) pair into @p s: the
	 * replacement renamed apart against @p formula, the variable the key
	 * names recorded for the guard and the compose.
	 */
	static void prepare(substitution& s, tref formula, tref key, tref value);
	/** @brief Put @p s in the shape the walk reads it in, once every pair is prepared. */
	static void finish(substitution& s);

};

/**
 * @brief Return `compute()`, memoized on the tree @p key when TAU_CACHE is on.
 *
 * The memo is one tree cache (`create_cache`) per instantiation, so per
 * type of @p compute: give each call site a lambda of its own, never a
 * function pointer or a `std::function`, which would share one memo
 * between call sites. @p compute runs before the entry is stored, so it
 * may create trees and call back into the same memo.
 */
template <NodeType node, typename value_t, typename compute_t>
value_t cached(tref key, compute_t&& compute) {
#ifdef TAU_CACHE
	using cache_t = subtree_unordered_map<node, value_t>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	if (auto it = cache.find(key); it != cache.end()) return it->second;
	value_t result = compute();
	cache.emplace(key, result);
	return result;
#else
	(void)key;
	return compute();
#endif // TAU_CACHE
}

/**
 * @brief Whether a node of @p fm meets @p pred, memoized per formula through
 * `cached`. The closure type of @p pred names the cache, so each predicate
 * keeps its own.
 */
template <NodeType node, typename Pred>
bool cached_find_top(tref fm, const Pred& pred) {
	static_assert(std::is_class_v<Pred>,
		"a closure type names the cache of its predicate");
	return cached<node, bool>(fm, [&] {
		return tree<node>::get(fm).find_top(pred) != nullptr; });
}

/** @brief Return a copy of @p term with its own BA type annotation and
 * `typed` children removed. Shallow: descendants keep their types, and
 * ba_constants keep theirs (their data is a typed pool index). */
template <NodeType node>
tref untype(tref term);

/** @brief @p formula with @p that replaced by @p with; see `tree<node>::substitute`. */
template <NodeType node>
tref substitute(tref formula, tref that, tref with,
	const typename tree<node>::argument_hook& on_argument = identity,
	const typename tree<node>::descent_guard& descend = {},
	const typename tree<node>::hook_target& hooked = {});

/** @brief @p formula with every key of @p changes replaced by its value; see `tree<node>::substitute`. */
template <NodeType node>
tref substitute(tref formula, const subtree_map<node, tref>& changes,
	const typename tree<node>::argument_hook& on_argument = identity,
	const typename tree<node>::descent_guard& descend = {},
	const typename tree<node>::hook_target& hooked = {});

// ---------------------------------------------------------------------------
// Printer free functions (tau_tree_printers.tmpl.h)
// ---------------------------------------------------------------------------

/** @brief Print BA variant @p v to @p os. */
template <typename... BAs>
requires BAsPack<BAs...>
std::ostream& operator<<(std::ostream& os, const std::variant<BAs...>& v);

/** @brief Print node @p n to @p os. */
template <typename... BAs>
requires BAsPack<BAs...>
std::ostream& operator<<(std::ostream& os, const node<BAs...>& n);

/** @brief Pretty-print tree @p t to @p os. */
template <NodeType node>
std::ostream& operator<<(std::ostream& os, const tree<node>& t);

/** @brief Print traverser @p tt to @p os. */
template <NodeType node>
std::ostream& operator<<(std::ostream& os,
				const typename tree<node>::traverser& tt);

/** @brief Print rewriter rule @p r to @p os. */
template <NodeType node>
std::ostream& print(std::ostream& os, const rewriter::rule& r);
/** @brief Print rewriter rules @p rs to @p os. */
template <NodeType node>
std::ostream& print(std::ostream& os, const rewriter::rules& rs);
/** @brief Print recurrence relation @p rr_ to @p os. */
template <NodeType node>
std::ostream& print(std::ostream& os, const rr<node>& rr_);

/** @brief Return a string representation of rewriter rule @p r. */
template <NodeType node>
std::string to_str(const rewriter::rule& r);
/** @brief Return a string representation of rewriter rules @p rs. */
template <NodeType node>
std::string to_str(const rewriter::rules& rs);
/** @brief Return a string representation of recurrence relation @p rr_. */
template <NodeType node>
std::string to_str(const rr<node>& rr_);

/**
 * @brief Return @p x as `LOG_VAL` prints it in a log line.
 *
 * A `tref` or `htref` prints as its formula (`null` when empty, its size
 * when it unfolds to more than `log_max_nodes` nodes), an
 * optional as its value or `none`, a pair as `(a, b)`, a range of pairs as
 * `{k := v, ...}`, another range as `{a, b}`, a bool as `true`/`false`,
 * anything else with its own `operator<<`. Elements print by the same rules.
 */
template <NodeType node, typename T>
std::string log_value(const T& x);

/** @brief Dump rewriter rule @p r to @p os. */
template <NodeType node>
std::ostream& dump(std::ostream& os, const rewriter::rule& r);
/** @brief Dump rewriter rules @p rs to @p os. */
template <NodeType node>
std::ostream& dump(std::ostream& os, const rewriter::rules& rs);
/** @brief Dump recurrence relation @p rr_ to @p os. */
template <NodeType node>
std::ostream& dump(std::ostream& os, const rr<node>& rr_);

/** @brief Return a debug-dump string for rewriter rule @p r. */
template <NodeType node>
std::string dump_to_str(const rewriter::rule& r);
/** @brief Return a debug-dump string for rewriter rules @p rs. */
template <NodeType node>
std::string dump_to_str(const rewriter::rules& rs);
/** @brief Return a debug-dump string for recurrence relation @p rr_. */
template <NodeType node>
std::string dump_to_str(const rr<node>& rr_);

// ---------------------------------------------------------------------------
// Query free functions (tau_tree_queries.tmpl.h)
// ---------------------------------------------------------------------------

/** @brief Return `true` if @p n has nonterminal id @p nt. */
template <NodeType node>
bool is(tref n, size_t nt);

/** @brief Return `true` if @p n has nonterminal @p nt (template param). */
template <NodeType node, typename node::type nt>
bool is(tref n);

/** @brief Return a predicate that tests `is<node>(n, nt)`. */
template <NodeType node>
inline std::function<bool(tref)> is(size_t nt);

/** @brief Return `true` if @p n's nonterminal is in @p nts. */
template <NodeType node>
bool is(tref n, std::initializer_list<size_t> nts);

/** @brief Return a predicate that tests `is<node>(n, nts)`. */
template <NodeType node>
inline std::function<bool(tref)> is(std::initializer_list<size_t> nts);

/** @brief Return `true` if the first child of @p n has nonterminal @p nt. */
template <NodeType node>
bool is_child(tref n, size_t nt);

/** @brief Return `true` if the first child of @p n has nonterminal @p nt (template param). */
template <NodeType node, size_t nt>
bool is_child(tref n);

/** @brief Return a predicate that tests `is_child<node>(n, nt)`. */
template <NodeType node>
inline std::function<bool(tref)> is_child(size_t nt);

/** @brief Return `true` if the first child of @p n is any quantifier. */
template <NodeType node>
bool is_child_quantifier(tref n);

/** @brief Return `true` if @p n is a SPINE node: a `wff` wrapping the same
 * connective (`wff_and` or `wff_or`) as its parent operator node @p parent,
 * on either nesting side, as `get_leaves` flattens. A null @p parent is no
 * operator node. */
template <NodeType node>
bool is_spine(tref n, tref parent);

/** @brief Return `true` if @p n is a temporal operator: `always`,
 * `sometimes`, or the LTL operators F/U/R/W/S/T. */
template <NodeType node>
bool is_temporal_quantifier(tref n);

/** @brief Return `true` if the first child of @p n is a temporal operator
 * (same set as is_temporal_quantifier). */
template <NodeType node>
bool is_child_temporal_quantifier(tref n);

/** @brief Return `true` if @p n is a BA element: a `ba_constant`, a `variable`, `1` or `0`. */
template <NodeType node>
bool is_ba_element(tref n);

/** @brief Return `true` if @p n is an uninterpreted constant's name node (`uconst_name`). */
template <NodeType node>
bool is_uconst(tref n);

/** @brief Return `true` if @p n is an I/O variable (input or output). */
template <NodeType node>
bool is_io_var(tref n);

/**
 * @brief @p n with each `neg(a)` and `abs(a)` as the call it is written as.
 *
 * They are read as a marked `0 - a` and `max(a, 0 - a)` until the tree is
 * typed. The mark is not in the text of those, and without it they mean
 * another number where `a` is a floating-point value: `0.0 - 0.0` is `0.0`,
 * `neg(0.0)` is `-0.0`. A text that is read again needs the calls.
 */
template <NodeType node>
tref with_written_sign_calls(tref n);

/** @brief Return `true` if @p n is an input I/O variable. */
template <NodeType node>
bool is_input_var(tref n);

/** @brief Return `true` if @p n is an output I/O variable. */
template <NodeType node>
bool is_output_var(tref n);

/**
 * @brief Classify an io_var's direction: 0 unknown, 1 input, 2 output.
 *
 * Reads the direction tag in the node's data; untagged, falls back to the
 * name (`i...` or `this` is input, `o...` or `u` is output). 0 for a node
 * that is not an `io_var`.
 */
template <NodeType node>
size_t io_var_direction(tref n);

/** @brief Return `true` if @p n is a formula variable or capture variable. */
template <NodeType node>
bool is_var_or_capture(tref n);

/** @brief Return a predicate that tests `is_var_or_capture<node>`. */
template <NodeType node>
inline std::function<bool(tref)> is_var_or_capture();

/** @brief Return `true` if @p n is a logical quantifier (`all` or `ex`); see `is_functional_quantifier`. */
template <NodeType node>
bool is_quantifier(tref n);

/** @brief Return `true` if @p n is a functional quantifier (`fall`, `fex`). */
template <NodeType node>
bool is_functional_quantifier(tref n);

/** @brief Return `true` if @p n is a logical or functional quantifier. */
template <NodeType node>
bool is_logical_or_functional_quant(tref n);

/** @brief Return `true` if @p sub_fm appears as a subtree of @p fm. */
template <NodeType node>
bool contains(tref fm, tref sub_fm);

/**
 * @brief Return `true` if @p term reads a stream at a time relative to the
 * current step: it holds a stream reference whose offset is not an integer,
 * such as `o1[t]` or `o1[t-1]`, or one built without an offset (the
 * two-argument `build_in_var` and `build_out_var`), which names no step, so
 * that nothing says it has one value at every step.
 */
template <NodeType node>
bool reads_stream_at_relative_time(tref term);

/**
 * @brief Return `true` if the value of @p term may depend on the step it is read
 * at: it reads a stream at a relative time (`o1[t]`, `o1[t-1]`, no offset), or
 * holds a reference, which stands for a definition not known here that may do so
 * (`k() := o1[t]`). A read at a fixed step (`i1[1]`) has one value at every step.
 */
template <NodeType node>
bool depends_on_step(tref term);

/**
 * @brief Return `true` if @p n, a formula node, may read its operands at other
 * steps than its own: a temporal operator, or a predicate call, whose
 * definition is not known here and may hold one (`k(y) := G(o1[t] = y)`).
 */
template <NodeType node>
bool may_read_other_steps(tref n);

/**
 * @brief Return `true` if putting @p term in place of @p var in @p scope
 * moves @p term to a place where it no longer denotes the value @p var stood
 * for. A substitution `ex var (var = term && phi) == phi[var := term]` is
 * then not an identity, and every pass that eliminates a quantifier by a
 * witness declines such a term. @p var has one value in the whole of
 * @p scope; a term has it only as far as what it holds carries:
 *
 * - A read of a stream at a relative time (`o1[t]`, `o1[t-1]`, an offset
 *   that is not an integer, or no offset) names another step under any
 *   temporal operator, which binds the time anew.
 * - A reference (`k()`, `k(y)`) counts as such a read. Its definition is
 *   not known here, since a known one is expanded first, and may be given
 *   later as a read at the current step (`k() := o1[t]`). For the same
 *   reason var inside a predicate call of the scope (`k(x)`) counts as
 *   under a temporal operator: a later `k(y) := G(o1[t] = y)` reads it at
 *   every step from the current one on. A function call (`h(x) = 0`) does
 *   not, since a function body is a term read at the step of the call.
 * - A read of a stream at a fixed step (`i1[1]`) has one value at every
 *   step, so it may go under `G`, `F`, `U` and the like.
 *
 * So the answer is `true` when @p var occurs in @p scope under a temporal
 * operator and @p term reads a stream at a relative time or holds a
 * reference, or under `-`.
 */
template <NodeType node>
bool moves_witness_out_of_context(tref var, tref term, tref scope);

/** @brief Return `true` if @p n is a `wff` whose child is an (in)equality or order comparison. */
template <NodeType node>
bool is_atomic_fm(tref n);

/**
 * @brief Return `true` if the term @p term denotes one point of
 * @p ba_type, a non-ABA omega-categorical type whose variables are points:
 * a variable, the typed 0 or 1 of such a type (its rationals 0 and 1), or a
 * constant that is one of the type's values (tau_constant_is_value, found
 * by ADL; for an algebra without it, a constant its owner orders against
 * itself).
 */
template <NodeType node>
bool is_point_term(size_t ba_type, tref term);

/**
 * @brief Return `true` if the algebra owning the type @p a and @p b compare
 * in answers that its `<` is total between them (pack_order_is_total);
 * `false` when it does not answer. Only then do the laws of a total order
 * (`a >= b` is `!(a < b)`, `a <= a`) hold.
 */
template <NodeType node>
bool order_is_total(tref a, tref b);

/**
 * @brief The points that stand for every point of the equality-only type
 * @p ba_type (pack_type_is_equality_only) in @p fms: first the ones its typed
 * 0 and 1 name, then those of its constants in @p fms, each once, and last
 * the least point different from all of them. Two points that no constant of
 * @p fms names give each of @p fms the same truth, with its other variables
 * quantified.
 */
template <NodeType node>
trefs equality_points(size_t ba_type, const trefs& fms);

/** @brief Return `true` if @p n is a CLI command node. */
template <NodeType node>
bool is_cli_cmd(tref n);

/** @brief Return `true` if @p n has an `fp_fallback` whose value is neither `first` nor `last`. */
template <NodeType node>
bool has_fallback (tref n);

/** @brief Return `true` if @p eq is a `wff` equation `=` with a variable on either side. */
template <NodeType node>
bool is_equational_assignment(tref eq);

/** @brief Return `true` if @p op is `&`, `|`, `^`, `'`, `fex` or `fall` (the node itself, not its child). */
template <NodeType node>
bool is_boolean_operation(tref op);

/** @brief Return `true` if @p op is a formula (wff). */
template <NodeType node>
bool is_formula(tref op);

// Visiting continuation predicates (for use with `visit`, `find`,...)

/** @brief Return `true` if @p n is a `bf` or a Boolean operation (see `is_boolean_operation`). */
template <NodeType node>
bool while_is_boolean_operation(tref n);

/** @brief Return `true` if @p n is a formula (wff). */
template <NodeType node>
bool while_is_formula(tref n);

/**
 * @brief Return `true` if @p n itself is a non-Boolean operation: arithmetic,
 * shift, `!&`/`!|`/`!^`, min/max or a cast. Descendants are not inspected.
 */
template <NodeType node>
bool is_non_boolean_term(tref n);

// Fast extractors (not depending in extractors, just direct access to the tree structure)

/**
 * @brief Return the body of the temporal operator that @p n is, or that is
 * @p n's child; @p n otherwise.
 */
template <NodeType node>
tref get_temporally_quantified_formula(tref n);

/**
 * @brief RAII guard for the process-global `tree<node>::use_hooks` flag.
 *
 * `use_hooks` is a static member, so a pass that disables construction hooks
 * for the duration of a traversal has to restore it on *every* exit, early
 * returns included: leaving hooks disabled corrupts every tree built
 * afterwards in the process. Assigning `true` unconditionally at the end is
 * wrong too: it force-enables hooks for a caller that had deliberately
 * disabled them. The flag is not per thread: while a guard turns the hooks
 * off, every thread builds its trees without them.
 *
 * @par Example
 * @code
 * {
 *     use_hooks_guard<node> g(false); // hooks off inside this scope
 *     res = pre_order<node>(fm).apply(f, visit, up);
 * }                                   // previous value restored here
 * @endcode
 */
template <NodeType node>
struct use_hooks_guard {
	/// Save the current `use_hooks` and set it to @p enable.
	explicit use_hooks_guard(bool enable)
		: previous_(tree<node>::use_hooks)
	{
		tree<node>::use_hooks = enable;
	}
	/// Restore the saved `use_hooks`.
	~use_hooks_guard() { tree<node>::use_hooks = previous_; }
	use_hooks_guard(const use_hooks_guard&) = delete;
	use_hooks_guard& operator=(const use_hooks_guard&) = delete;
private:
	bool previous_;
};

/// True while the calls in a constant of type tau are written out, whose bodies
/// are typed with it afterwards: the hooks keep an order between terms without a
/// type as it is, since what it says depends on the type.
inline thread_local bool orders_wait_for_types = false;

/// The extent of orders_wait_for_types.
struct orders_wait_for_types_scope {
	bool saved = orders_wait_for_types;
	explicit orders_wait_for_types_scope(bool on) {
		orders_wait_for_types = on; }
	~orders_wait_for_types_scope() { orders_wait_for_types = saved; }
	orders_wait_for_types_scope(const orders_wait_for_types_scope&) = delete;
	orders_wait_for_types_scope& operator=(
		const orders_wait_for_types_scope&) = delete;
};

/// What the hooks do now, for the key of a memo that rebuilds formulas: nothing
/// (0), all their rules (1), or all but those of an order that waits for its
/// type (2).
template <NodeType node>
int hooks_state() {
	return !tree<node>::use_hooks ? 0 : orders_wait_for_types ? 2 : 1;
}

} // namespace idni::tau_lang

/** @brief Hash specialization for `node<BAs...>` enabling use in unordered containers. */
template <typename... BAs> requires idni::tau_lang::BAsPack<BAs...>
struct std::hash<idni::tau_lang::node<BAs...>> {
	size_t operator()(const idni::tau_lang::node<BAs...>& n) const noexcept;
};

#include "tau_tree.tmpl.h"

#endif // __IDNI__TAU__TAU_TREE_H__
