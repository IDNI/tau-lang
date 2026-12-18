// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file tau_descriptor.tmpl.h
 * @brief Descriptor through which core reaches the tau wrapper algebra.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_DESCRIPTOR_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_DESCRIPTOR_TMPL_H__

#include "boolean_algebras/ba_descriptor.h"
#include "boolean_algebras/ba_pack_traits.h"
#include "boolean_algebras/tau/tau_ba_options.h"

namespace idni::tau_lang {

/** @brief tau_ba is the wrapper algebra embedding a whole Tau spec. */
template <typename... BAs>
struct is_tau_ba<tau_ba<BAs...>> : std::true_type {};

/**
 * @brief Descriptor of the tau wrapper algebra over base algebras
 * @p BaseBAs, seen from the pack node `node<PackBAs...>`.
 *
 * Mandatory surface of ba_descriptor_complete plus the optional
 * hash_constant and the component-factoring and decision-pin switches.
 */
template <typename... BaseBAs, typename... PackBAs>
struct ba_descriptor<tau_ba<BaseBAs...>, node<PackBAs...>> {
	using node_t = node<PackBAs...>;
	using tau = tree<node_t>;
	using ba_t = tau_ba<BaseBAs...>;

	static constexpr const char* type_name = "tau";
	static constexpr int default_type_priority = 0;

	/** @brief The 64-bit content hash: std::hash<tau_ba> keeps 32 bits on wasm32. */
	static std::uint64_t hash_constant(const ba_t& x) {
		std::uint64_t seed = rr_hash(x.nso_rr);
		if (x.term && x.term->get())
			idni::hash_combine(seed, tau::get(x.term->get()).hash);
		if (x.run_update) idni::hash_combine(seed, x.run_update);
		if (x.kind != tau_ba_kind::formula)
			idni::hash_combine(seed,
				static_cast<std::uint64_t>(x.kind));
		return seed;
	}
	static constexpr bool atomless = true;
	static constexpr bool non_aba_omcat = false;

	/// True iff @p type_tree is the tau type or the type of the sets of
	/// programs (program_set_type.h): one C++ element serves both, its
	/// kind telling them apart.
	static bool matches_type(tref type_tree) {
		return is_tau_type<node_t>(type_tree)
			|| is_program_set_type<node_t>(type_tree);
	}

	/// The tau type tree.
	static tref type_tree() { return tau_type<node_t>(); }

	/// True iff @p ba_type_id is the id of the tau type or of the sets of
	/// programs.
	static bool owns_type(size_t ba_type_id) {
		return is_spec_type<node_t>(ba_type_id);
	}


	// Purely syntactic: the main formula is literally T; no decision runs.
	static bool is_syntactic_one(const ba_t& x) {
		return is_tau_syntactic_one(x);
	}

	// Purely syntactic: the main formula is literally F; no decision runs.
	static bool is_syntactic_zero(const ba_t& x) {
		return is_tau_syntactic_zero(x);
	}

	/// Whether @p x is valid; an error when the decision fails.
	static result<bool> is_one(const ba_t& x) { return x.is_one(); }

	/// Whether @p x is unrealizable; an error when the decision fails.
	static result<bool> is_zero(const ba_t& x) { return x.is_zero(); }

	/// The condition on the uninterpreted constants under which @p x is
	/// empty, nullopt when it reads none (tau_zero_condition).
	static result<std::optional<tref>> zero_condition(const ba_t& x) {
		return tau_zero_condition<BaseBAs...>(x);
	}

	/// The condition on the uninterpreted constants under which @p x is 1,
	/// when it is 0 or 1 for every value of them (tau_one_condition).
	static result<std::optional<tref>> one_condition(const ba_t& x) {
		return tau_one_condition<BaseBAs...>(x);
	}

	template <typename Transform>
	static std::optional<ba_t> map_parameter_formulas(
		const ba_t& x, const Transform& transform) {
		return tau_map_parameter_formulas(x, transform);
	}

	/// Whether the spec embedded in @p x is closed (is_tau_closed).
	static result<bool> is_closed(const ba_t& x) { return is_tau_closed<BaseBAs...>(x); }

	/// The literal of the tau one, `T`; of the set of every program, the
	/// source `{T}:tau`, whose braces make the set of programs of T.
	static std::string literal_one(tref type_tree) {
		return type_tree && is_program_set_type<node_t>(type_tree)
			? "{T}:tau" : "T";
	}

	/// The literal of the tau zero, `F`; of the empty set of programs,
	/// the source `{F}:tau`.
	static std::string literal_zero(tref type_tree) {
		return type_tree && is_program_set_type<node_t>(type_tree)
			? "{F}:tau" : "F";
	}

	/// The normal form of @p x (normalize_tau), or the normalizer's error.
	static result<ba_t> normalize(const ba_t& x) { return normalize_tau(x); }

	// tau_splitter's documented precondition is a normalized formula;
	// establish it here, once, for every caller, the same way
	// tau_ba.tmpl.h's own free splitter() does. Routed through
	// normalize_for_splitter (memoized) rather than a raw normalizer()
	// call, since this is the solver's per-candidate hot path
	// (atomless_choose_value's ladder). A failed normalization is an
	// error in the caller's report, never a silent fallback, and the
	// splitter's own report travels the same way.
	static result<ba_t> splitter(const ba_t& x, splitter_type st) {
		result<ba_t> r;
		TAU_TRY(tref n, normalize_for_splitter(x.nso_rr));
		TAU_TRY(tref s, (tau_splitter<ba_t, BaseBAs...>(n, st)));
		return r.with_value(ba_t(x.kind, {}, s, nullptr));
	}

	/// The bf constant holding tau_splitter_one, the splitter of one, of
	/// the type @p type_tree (tau when null).
	static tref splitter_one(tref type_tree) {
		if (type_tree && is_program_set_type<node_t>(type_tree))
			return tau::get(tau::bf, tau::get_ba_constant(
				typename tau::constant(ba_t::lift(
					tau_splitter_one<BaseBAs...>())),
				program_set_type<node_t>()));
		return tau::get(tau::bf, tau::get_ba_constant(
			typename tau::constant(tau_splitter_one<BaseBAs...>()),
			tau_type<node_t>()));
	}

	/// The main formula of the spec @p x embeds; @p x must have a main.
	static tref unpack(const ba_t& x) { return x.nso_rr.main->get(); }

	/// The constant embedding the formula @p t; never nullopt.
	static std::optional<ba_t> pack(tref t) { return ba_t{t}; }

	/// @p x as an update the run carries (tau_ba::run_update), when it is
	/// a formula that reads a step before the one it is read at; nullopt
	/// when it reads none, is marked already or is a set of programs,
	/// which no stream holds.
	static std::optional<ba_t> as_run_update(const ba_t& x) {
		if (x.run_update || x.is_program_set()
			|| !tau_ba_detail::reads_steps_before(x))
			return std::nullopt;
		return ba_t(x, true);
	}

	/// Of @p x marked tau_ba::written_relative, true when it is
	/// syntactically one and false when it is syntactically zero once the
	/// mark is set aside; nullopt when it is unmarked or neither.
	static std::optional<bool> marked_syntactic_value(const ba_t& x) {
		if (!x.written_relative) return std::nullopt;
		const ba_t unmarked(x, x.run_update, false);
		if (is_tau_syntactic_zero(unmarked)) return false;
		if (is_tau_syntactic_one(unmarked)) return true;
		return std::nullopt;
	}

	/// @p sym unchanged: tau has no symbol simplification.
	static tref simplify_symbol(tref sym) { return sym; }

	/// @p term unchanged: tau has no term simplification.
	static result<tref> simplify_term(tref term) { return result<tref>{term}; }

	/// Parses @p src as a tau spec, or, when @p type_tree is the type of
	/// the sets of programs, as a closed term of type tau (parse_tau).
	static result<typename node_t::constant_with_type>
	parse(const std::string& src, tref type_tree)
	{
		return parse_tau<BaseBAs...>(src,
			type_tree && is_program_set_type<node_t>(type_tree));
	}

	/// Parses the stream value @p src: as parse(), and a term over tau
	/// constants is the formula the operators of formulas give, in term
	/// form (parse_tau).
	static result<typename node_t::constant_with_type>
	parse_value(const std::string& src, tref type_tree)
	{
		return parse_tau<BaseBAs...>(src,
			type_tree && is_program_set_type<node_t>(type_tree), true);
	}

	/// Set tau's component-factoring switch, owned by tau_ba.h.
	static void set_ba_component_factoring(bool state) {
		ba_component_factoring = state;
	}

	/// Set the cap on pinned decided rows, owned by tau_ba.h; the pins
	/// above it are released at once.
	static void set_ba_decision_pins(size_t n) {
		idni::tau_lang::ba_decision_pins = n;
		trim_decided_key_pins();
	}

	/// Read the cap on pinned decided rows, owned by tau_ba.h; 0 pins
	/// nothing.
	static size_t ba_decision_pins() {
		return idni::tau_lang::ba_decision_pins;
	}

	/// Read tau's component-factoring switch, owned by tau_ba.h.
	static bool ba_component_factoring_enabled() {
		return idni::tau_lang::ba_component_factoring;
	}

	/// The tau algebra's options, each named `ba-<name>`.
	static const option_set& declared_options() { return tau_ba_option_set; }
	/// Binds the tau algebra's options, declared by the pack, to its fields.
	static result<void> bind_options(options_repository& repo) {
		return tau_ba_bind_options<node_t>(repo);
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_DESCRIPTOR_TMPL_H__
