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
		return seed;
	}
	/// Atomless: every nonzero value E has a proper nonzero part, at worst
	/// its intersection with the guard of an output no literal of E reads
	/// (splitter(), which first tries the outputs E reads). This needs the universe of programs to hold an output
	/// of every stream name, also those no specification names; a universe
	/// fixed to the declared streams would make, e.g., the value of
	/// `{ always o1[t]:bv[1] = 0 }:tau` an atom when nothing else is
	/// declared.
	static constexpr bool atomless = true;
	static constexpr bool non_aba_omcat = false;

	/// True iff @p type_tree is the tau type, whose values are sets of
	/// programs (the set of programs that realize a specification).
	static bool matches_type(tref type_tree) {
		return is_tau_type<node_t>(type_tree);
	}

	/** @brief What a constant of the type is, for a refused one. */
	static std::string constant_form(tref) {
		return "a specification such as G o1[t] = 0";
	}

	/// The tau type tree.
	static tref type_tree() { return tau_type<node_t>(); }

	/// True iff @p ba_type_id is the id of the tau type.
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

	/// Whether @p x holds every program (its complement is empty; of a
	/// literal, its specification is valid); an error when the decision
	/// fails.
	static result<bool> is_one(const ba_t& x) { return x.is_one(); }

	/// Whether @p x holds no program (of a literal, its specification is
	/// unrealizable); an error when the decision fails.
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

	/// The literal of the tau one, `T`: the set of every program.
	static std::string literal_one(tref) { return "T"; }

	/// The literal of the tau zero, `F`: the empty set of programs.
	static std::string literal_zero(tref) { return "F"; }

	/// The normal form of @p x (normalize_tau), or the normalizer's error.
	static result<ba_t> normalize(const ba_t& x) { return normalize_tau(x); }

	/// A proper nonzero part of the nonzero value @p x, as a set of
	/// programs: a test of an output @p x already reads when one gives a
	/// proper part, else `x & { always o__split<n>[t]:tau = 0 }:tau` with
	/// an output no literal of @p x reads (tau_ba.tmpl.h splitter(), which
	/// proves 0 < split < x). Not a split of the main formula: the main of an
	/// expression is no specification of its set, and a formula strictly
	/// below a literal's can have the same programs or none.
	static result<ba_t> splitter(const ba_t& x, splitter_type st) {
		return idni::tau_lang::splitter<BaseBAs...>(x, st);
	}

	/// The bf constant holding tau_splitter_one, the splitter of one.
	static tref splitter_one(tref) {
		return tau::get(tau::bf, tau::get_ba_constant(
			typename tau::constant(tau_splitter_one<BaseBAs...>()),
			tau_type<node_t>()));
	}

	/// The main formula of the spec @p x embeds; @p x must have a main.
	static tref unpack(const ba_t& x) { return x.nso_rr.main->get(); }

	/// The constant embedding the formula @p t; never nullopt.
	static std::optional<ba_t> pack(tref t) { return ba_t{t}; }

	/// @p x as an update the run carries (tau_ba::run_update), when its
	/// specification, or one of the literals of its expression, reads a
	/// step before the one it is read at through a past operator, asks
	/// something only at steps its lookback reaches before its start, or
	/// asks for something once that a step before can meet;
	/// nullopt when it does none of these or is marked already. An expression (a union, a complement, ...) is an
	/// update too: the run compiles it into one specification with hidden
	/// streams before it revises (interpreter::update_specification).
	static std::optional<ba_t> as_run_update(const ba_t& x) {
		if (x.run_update || (!tau_ba_detail::reads_steps_before(x)
			&& !tau_ba_detail::goal_looks_back(x)
			&& !tau_ba_detail::asks_before_its_lookback(x)))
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

	/// The value @p x a computation built, when it has a shorter form: an
	/// expression that is decided empty is the literal F, and one that
	/// writes a literal more than once the expression with fewer literals
	/// the laws of Boolean algebras give
	/// (tau_ba_detail::with_fewer_literals). Nullopt for any other value,
	/// and for one whose emptiness is undecided.
	static std::optional<ba_t> computed_value(const ba_t& x) {
		if (!tau_ba_detail::is_expression(x)) return std::nullopt;
		const tau_constant_traces_scope traces;
		auto fewer = tau_ba_detail::with_fewer_literals<BaseBAs...>(x);
		const ba_t& v = fewer ? *fewer : x;
		if (tau_ba_detail::is_expression(v))
			if (auto zero = v.is_zero(); zero.has_value() && zero.value())
				return ba_t(tau::_F());
		return fewer;
	}

	/// @p sym unchanged: tau has no symbol simplification.
	static tref simplify_symbol(tref sym) { return sym; }

	/// @p term unchanged: tau has no term simplification.
	static result<tref> simplify_term(tref term) { return result<tref>{term}; }

	/// Parses @p src as the body of a tau constant (parse_tau).
	static result<typename node_t::constant_with_type>
	parse(const std::string& src, tref)
	{
		return parse_tau<BaseBAs...>(src);
	}

	/// Parses the stream value @p src: as parse(), and a term over tau
	/// constants is the set expression the operations of type tau give
	/// (parse_tau).
	static result<typename node_t::constant_with_type>
	parse_value(const std::string& src, tref)
	{
		return parse_tau<BaseBAs...>(src, true);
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
