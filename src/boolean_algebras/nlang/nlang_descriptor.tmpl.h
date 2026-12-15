// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file nlang_descriptor.tmpl.h
 * @brief Descriptor through which core reaches the nlang Boolean algebra.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__NLANG__NLANG_DESCRIPTOR_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__NLANG__NLANG_DESCRIPTOR_TMPL_H__

#include "boolean_algebras/nlang/parser/nlang_parser.generated.h"
#include "boolean_algebras/ba_descriptor_named.h"
#include "boolean_algebras/ba_literal_parse.h"
#include "ba_types.h"
#include "boolean_algebras/nlang/nlang_options.h"

namespace idni::tau_lang {

/**
 * @brief Descriptor of the nlang Boolean algebra in the pack @p PackBAs.
 * @tparam PackBAs The BAs of the configured pack.
 */
template <typename... PackBAs>
struct ba_descriptor<nlang_ba, node<PackBAs...>>
	: ba_descriptor_named<ba_descriptor<nlang_ba, node<PackBAs...>>,
		nlang_ba, node<PackBAs...>>
{
	/// The node type of the pack.
	using node_t = node<PackBAs...>;
	/// The tree type of the pack.
	using tau = tree<node_t>;
	/// The members derived from type_name (ba_descriptor_named).
	using named = ba_descriptor_named<ba_descriptor, nlang_ba, node_t>;
	using named::bf_constant;

	/// Type name used in annotations (`:nlang`).
	static constexpr const char* type_name = "nlang";
	/// The value order for atomless witness selection, independent of pool ids.
	static std::weak_ordering witness_order(const nlang_ba& x, const nlang_ba& y) {
		return x <=> y;
	}

	/// Default-type priority; lower wins.
	static constexpr int default_type_priority = 50;

	/** @brief The 64-bit content hash: std::hash<nlang_ba> keeps 32 bits on wasm32. */
	static std::uint64_t hash_constant(const nlang_ba& x) { return nlang_hash(x); }
	/// nlang is atomless.
	static constexpr bool atomless = true;
	/// nlang is a Boolean algebra, not a non-aba omcat.
	static constexpr bool non_aba_omcat = false;
	// answers come from an LLM oracle, so comparing two constants can leave
	// the process and need not be reproducible
	static constexpr bool uses_oracle = true;

	/**
	 * @brief No past output can leave the current constraint unsatisfiable.
	 *
	 * There is no operation here by which history exhausts the admissible
	 * outputs: `o = p` is met by emitting `p` whatever came before, and being
	 * atomless, even a chain such as `o[t] < o[t-1]` can always be continued.
	 * So satisfiable at one step means satisfiable at every step, and core may
	 * answer a formula no input constrains by feasibility alone instead of the
	 * safety fixpoint. A bounded or finite algebra must not declare this --
	 * `bv[8]` runs out of room at `o[t] = o[t-1] + 1`.
	 */
	static constexpr bool output_always_satisfiable_by_system = true;

	/// nlang's options, each named `nlang-<name>`.
	static const option_set& declared_options() { return nlang_option_set; }
	/// Binds nlang's options, declared by the pack, to nlang's fields.
	static result<void> bind_options(options_repository& repo) {
		return nlang_bind_options(repo);
	}

	/// @brief `true` if @p x is the one constant (`is_nlang_one`).
	static bool is_syntactic_one(const nlang_ba& x) { return is_nlang_one(x); }

	/// @brief `true` if @p x is the zero constant (`is_nlang_zero`).
	static bool is_syntactic_zero(const nlang_ba& x) { return is_nlang_zero(x); }

	/// @brief Whether @p x is a tautology: by structure, else by the
	/// oracle; an UNKNOWN error when the oracle gives no answer.
	static result<bool> is_one(const nlang_ba& x) {
		return nlang_is_constant(x.fm, true);
	}

	/// @brief Whether @p x is a contradiction: by structure, else by the
	/// oracle; an UNKNOWN error when the oracle gives no answer.
	static result<bool> is_zero(const nlang_ba& x) {
		return nlang_is_constant(x.fm, false);
	}

	/// @brief Source text of the one constant, "everything".
	static std::string literal_one(tref) { return "everything"; }

	/// @brief Source text of the zero constant, "nothing".
	static std::string literal_zero(tref) { return "nothing"; }

	/// @brief @p x normalized by `normalize_nlang`; an UNKNOWN error when
	/// the oracle gives no answer.
	static result<nlang_ba> normalize(const nlang_ba& x) {
		return normalize_nlang(x);
	}

	/// @brief A splitter of @p x (`nlang_splitter`); an UNKNOWN error when
	/// the oracle gives no answer.
	static result<nlang_ba> splitter(const nlang_ba& x, splitter_type st) {
		return nlang_splitter(x, st);
	}

	/// @brief The splitter of one, as a bf constant tree of the nlang type.
	static tref splitter_one(tref) {
		return bf_constant(nlang_splitter_one());
	}

	/// @brief Returns @p sym: nlang has no symbol simplification.
	static tref simplify_symbol(tref sym) {
		return simplify_nlang_symbol(sym);
	}

	/// @brief Returns @p term: nlang has no term simplification.
	static result<tref> simplify_term(tref term) { return result<tref>{simplify_nlang_term(term)}; }

	/**
	 * @brief Parses @p src as an nlang constant; the type tree is ignored.
	 * @return The constant with the nlang type, or the parse error.
	 */
	static result<typename node_t::constant_with_type>
	parse(const std::string& src, tref)
	{
		return parse_nlang<PackBAs...>(src);
	}
	/**
	 * @brief `true` when @p src is a truncated nlang literal, not a bad one.
	 *
	 * Distinct from `parse` failing, which cannot tell the two apart; the REPL
	 * keeps reading on truncation and stops on a genuine syntax error.
	 */
	static bool literal_incomplete(const std::string& src) {
		return literal_incomplete_with<nlang_parser>(src);
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__NLANG__NLANG_DESCRIPTOR_TMPL_H__
