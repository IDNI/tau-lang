// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file bv_descriptor.tmpl.h
 * @brief Descriptor through which core reaches the bitvector Boolean algebra.
 *
 * bv is the only parameterized BA: `bv[8]` and `bv[16]` are distinct types of
 * one family, so the type-system members carry a bitwidth instead of being the
 * stubs every other descriptor uses. It answers to two families over the same
 * bits: `bv[n]`, read as unsigned numbers, and `int[n]`, read in two's
 * complement. The engines read `bv[n]` alone: the operators of `int[n]` whose
 * meaning depends on the sign are built with those of `bv[n]`
 * (heuristics/bv_lowering.h).
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_DESCRIPTOR_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_DESCRIPTOR_TMPL_H__

#include "boolean_algebras/bv/parser/bitvector_parser.generated.h"
#include "boolean_algebras/ba_descriptor.h"
#include "ba_types.h"
// For `max_blast_reentry_depth`, which bv_options.h binds; see its
// declaration comment for why the storage stays in core.
#include "antiprenexing/antiprenexing.h"
#include "boolean_algebras/bv/bv_options.h"

namespace idni::tau_lang {

// Defined in bv_codegen.tmpl.h, included at this file's end; declared here so
// the descriptor's own definition context can name it.
template <NodeType node>
static std::optional<tref> bv_codegen_witness(tref var, tref conj);
inline std::string bv_codegen_constant_text(const bv& value);
template <NodeType node>
static std::optional<bv> bv_codegen_constant(tref type_tree,
	const std::string& text);

/**
 * @brief The descriptor of bv in any pack that holds it: the mandatory
 * ba_descriptor surface plus bv's optional capabilities.
 * @tparam PackBAs The BAs of the pack.
 */
template <typename... PackBAs>
struct ba_descriptor<bv, node<PackBAs...>> {
	/// The node type of the pack.
	using node_t = node<PackBAs...>;
	/// The tree over that node type.
	using tau = tree<node_t>;

	/// The family name of the type, matched by `bv` and every `bv[n]`.
	static constexpr const char* type_name = "bv";
	/// The other families over the same bits: `int[n]`, two's complement,
	/// and `float[e,p]`, IEEE 754, with the short names of its formats.
	static constexpr std::array<std::string_view, 6> other_type_names{
		"int", "float", "f16", "f32", "f64", "f128" };
	/// The family name @p type_tree is written with: `bv`, `int`, or for a
	/// floating-point type its whole name, since its width does not give
	/// its format.
	static std::string family_name(tref type_tree) {
		if (const auto f = float_format<node_t>(type_tree))
			return float_core::type_name(*f);
		return is_int_type_family<node_t>(type_tree) ? "int" : "bv";
	}
	/// The type tree of `family[bitwidth]`, @p family a name of
	/// family_name.
	static tref family_type_tree(const std::string& family,
		unsigned short bitwidth)
	{
		if (const auto f = float_core::read_type_name(family))
			return float_type<node_t>(*f);
		return family == "int" ? int_type<node_t>(bitwidth)
			: bv_type<node_t>(bitwidth);
	}
	/// The type of width @p bitwidth in the family of @p ba_type.
	static size_t type_id_like(size_t ba_type, unsigned short bitwidth) {
		return bv_type_id_like<node_t>(ba_type, bitwidth);
	}
	/// The type id of `int[bitwidth]`.
	static size_t signed_type_id(unsigned short bitwidth) {
		return int_type_id<node_t>(bitwidth);
	}
	/// The type id of `bv[bitwidth]`.
	static size_t unsigned_type_id(unsigned short bitwidth) {
		return bv_type_id<node_t>(bitwidth);
	}
	/// Priority for the pack's default type (lower wins).
	static constexpr int default_type_priority = 50;

	/** @brief bv is an atomic Boolean algebra, and not ω-categorical. */
	static constexpr bool atomless = false;
	/// bv is not a non-ABA ω-categorical type.
	static constexpr bool non_aba_omcat = false;

	/** @brief bv supports the grammar's arithmetic term operators. */
	static constexpr bool arith_ops = true;

	/** @brief A bitvector holds a plain 0 or 1; one bit is enough for it. */
	static constexpr bool can_host_bool = true;
	/// The type core builds a plain 0/1 in when bv carries it: `bv[1]`.
	static tref bool_carrier_type() { return bv_type<node_t>(1); }

	/** @brief Render a value in decimal; cvc5's own operator<< does not. */
	static std::ostream& print_constant(std::ostream& os, const bv& x) {
		return os << (x.isBitVectorValue()
			? x.getBitVectorValue(10) : x.toString());
	}

	/**
	 * @brief Write a value of a stream so that an input reads it back as
	 * itself: in decimal, but the number one of a width above 1 braced,
	 * `{ 1 }`, which is the number one in a formula too, where a bare `1`
	 * is all ones. An input reads a bare `1` as the number one as well.
	 */
	static std::ostream& print_value(std::ostream& os, const bv& x) {
		if (x.isBitVectorValue() && x.getSort().getBitVectorSize() > 1
			&& x.getBitVectorValue(10) == "1")
				return os << "{ 1 }";
		return print_constant(os, x);
	}

	/// Render @p x as a number of the type @p ba_type: a signed decimal at
	/// `int[n]`, the shortest decimal of its value at `float[e,p]`, unsigned
	/// at `bv[n]`.
	static std::ostream& print_typed_constant(std::ostream& os, const bv& x,
		size_t ba_type)
	{
		const auto f = float_format<node_t>(ba_type);
		if (!f && !is_int_type_family<node_t>(ba_type))
			return print_constant(os, x);
		const bv v = x.isBitVectorValue() ? x : normalize_bv(x);
		if (f) return v.isBitVectorValue() ? os << float_text(v, *f)
			: print_constant(os, x);
		return v.isBitVectorValue() ? os << signed_decimal(v)
			: print_constant(os, x);
	}

	/// Whether a bare `1` at `bv[n]`, n > 1, is refused as it is at `int[n]`.
	/// It is read as the top, with a warning where a number is meant
	/// (bare_one_note).
	static constexpr bool refuses_bare_one = false;

	/// The message that refuses a bare `1` at `int[n]`, where all ones is
	/// the number -1, and at `float[e,p]`, where it is a NaN; empty at
	/// `bv[n]` unless refuses_bare_one.
	static std::string bare_one_refusal(size_t ba_type) {
		const bool is_float = is_float_type_family<node_t>(ba_type);
		if (!is_float && !is_int_type_family<node_t>(ba_type)) {
			if (!refuses_bare_one || !is_bv_type_family<node_t>(ba_type)
				|| modular_width(ba_type) < 2) return {};
			return "a bare 1 at bv[" + std::to_string(modular_width(ba_type))
				+ "] would be all ones, the greatest number: write {1} for "
				"the number one, 0' for all ones";
		}
		std::string name = ba_types<node_t>::name_or_invalid(ba_type);
		if (!name.empty() && name.front() == ':') name.erase(0, 1);
		if (is_float) return "a bare 1 at " + name + " would be all ones, "
			"which is no number (NaN): write {1.0} for the number one, 0' "
			"for all ones";
		return "a bare 1 at " + name + " would be all ones, the number -1: "
			"write {1} for the number one, {-1} or 0' for all ones";
	}

	/// The warning for a bare `1` at `bv[n]`, n > 1, where a number is meant;
	/// empty at `bv[1]`, where the top is the number one, and at the types
	/// that refuse a bare `1` (bare_one_refusal).
	static std::string bare_one_note(size_t ba_type) {
		if (refuses_bare_one || !is_bv_type_family<node_t>(ba_type)
			|| is_int_type_family<node_t>(ba_type)
			|| is_float_type_family<node_t>(ba_type)) return {};
		const size_t n = modular_width(ba_type);
		if (n < 2) return {};
		const std::string name = "bv[" + std::to_string(n) + "]";
		return "1 is the top element of " + name + ", all bits set ("
			+ (n < 64 ? std::to_string((uint64_t{ 1 } << n) - 1)
				: "2^" + std::to_string(n) + " - 1")
			+ "); the number one is {1}:" + name + " (0' says all bits set "
			"without this warning)";
	}

	/// The bottom and the top of `bv[n]` are the least and the greatest
	/// value; those of `int[n]` are 0 and -1, those of `float[e,p]` +0 and
	/// a NaN.
	static bool ends_order(size_t ba_type) {
		return !is_int_type_family<node_t>(ba_type)
			&& !is_float_type_family<node_t>(ba_type);
	}
	/// The least and the greatest value of `int[n]` and of `float[e,p]`,
	/// whose ends are others than the bottom and the top; nullptr for
	/// `bv[n]`. The least number is 10...0. The total order of IEEE 754 goes
	/// from the NaN of all ones up to the NaN 01...1.
	static tref order_end(size_t ba_type, bool greatest) {
		const size_t n = ends_order(ba_type) ? 0 : modular_width(ba_type);
		if (!n) return nullptr;
		const bool is_float = is_float_type_family<node_t>(ba_type);
		return modular_constant(ba_type, (greatest ? "0" : "1")
			+ std::string(n - 1, greatest || is_float ? '1' : '0'));
	}
	/// Whether arithmetic over @p ba_type gives a value of @p ba_type under
	/// `overflow off` too: a floating-point result is rounded to its type.
	static bool keeps_type(size_t ba_type) {
		return is_float_type_family<node_t>(ba_type);
	}

	/// Whether the number of @p t, of a type `float[e,p]`, has a value in the
	/// integer type @p target: it is finite and, without its fraction, in the
	/// range. nullptr for any other cast.
	static tref cast_guard(tref t, size_t target) {
		return float_cast_guard<node_t>(t, target);
	}

	/// The operators of `int[n]` and `float[e,p]` in @p fm written with those
	/// of `bv[n]`, or without @p all the terms over `float[e,p]` alone.
	static result<tref> lower_readings(tref fm, bool all = true) {
		return lower_bv_readings<node_t>(fm, all);
	}
	/// @p fm over `bv[n]` alone, for an engine (bv_carrier_view).
	static tref carrier_view(tref fm, subtree_map<node_t, tref>& written) {
		return bv_carrier_view<node_t>(fm, written);
	}
	/// The answer @p fm of the engine in the variables asked about.
	static tref written_view(tref fm,
		const subtree_map<node_t, tref>& written)
	{
		return bv_written_view<node_t>(fm, written);
	}
	/// @p fm as it is written: the inverse of lower_readings, for printing.
	static tref raise_readings(tref fm) {
		return raise_bv_readings<node_t>(fm);
	}
	/// Whether lower_readings writes the operator @p x of `int[n]` or
	/// `float[e,p]`, an order or a test among them, over the bits.
	static bool lowers(tref x) { return lowers_bv_reading<node_t>(x); }
	/// Whether @p x can be one of the orders written for one comparison: of
	/// the bits of a floating-point value.
	static bool is_lowered_comparison(tref x) {
		return compares_float_bits<node_t>(x);
	}

	/**
	 * @brief Hash a bv constant by content, not by cvc5 term creation id.
	 * See hash_bv_constant (backends/cvc5/cvc5.h) and GitHub #89.
	 */
	static std::uint64_t hash_constant(const bv& x) { return hash_bv_constant(x); }

	/// Whether @p type_tree is `bv` or some `bv[n]`.
	static bool matches_type(tref type_tree) {
		return is_bv_type_family<node_t>(type_tree);
	}

	/// The default bv type, `bv[default_bv_size]`.
	static tref type_tree() { return bv_type<node_t>(default_bv_size); }

	/// Whether the type id @p ba_type_id is of the bv family; false for an
	/// unknown id.
	static bool owns_type(size_t ba_type_id) {
		return is_bv_type_family<node_t>(ba_type_id);
	}

	/**
	 * @brief The bitwidth of `bv[n]`, or `nullopt` for a bare `bv`.
	 *
	 * Reads the subtype directly rather than through get_bv_width, which
	 * reports an error on absence; a bare type is an ordinary answer here.
	 */
	static std::optional<unsigned short> type_param(tref type_tree) {
		if (!matches_type(type_tree)) return std::nullopt;
		if (const auto f = float_format<node_t>(type_tree))
			return static_cast<unsigned short>(f->width());
		using tt = tau::traverser;
		auto subtype = tt(type_tree) | tau::type | tau::subtype | tt::ref;
		if (!subtype) return std::nullopt;
		const uint64_t width = tau::get(subtype)[0].get_num();
		// An out-of-range width is not a parameter of the bv family.
		if (width < 1 || width > 0xffff) return std::nullopt;
		return static_cast<unsigned short>(width);
	}

	/// The type id of `bv[bitwidth]`, registering the type if needed.
	static size_t type_id_for(unsigned short bitwidth) {
		return bv_type_id<node_t>(bitwidth);
	}

	/// The type tree of `bv[bitwidth]`.
	static tref type_tree_for(unsigned short bitwidth) {
		return bv_type<node_t>(bitwidth);
	}

	/// Whether @p x is literally the all-ones bitvector.
	static bool is_syntactic_one(const bv& x) {
		return is_bv_syntactic_one(x);
	}

	/// Whether @p x is literally the all-zeros bitvector.
	static bool is_syntactic_zero(const bv& x) {
		return is_bv_syntactic_zero(x);
	}

	/// Whether @p x is the top element, read off its value; an UNKNOWN error
	/// when cvc5 does not evaluate @p x to a value.
	static result<bool> is_one(const bv& x) {
		const bv v = x.isBitVectorValue() ? x : normalize_bv(x);
		if (v.isBitVectorValue()) return result<bool>{is_bv_syntactic_one(v)};
		result<bool> r;
		return r.with_error(code::solver_error, "UNKNOWN: a bv constant "
			"that cvc5 does not evaluate to a value");
	}

	/// Whether @p x is the bottom element, read off its value; an UNKNOWN
	/// error when cvc5 does not evaluate @p x to a value.
	static result<bool> is_zero(const bv& x) {
		const bv v = x.isBitVectorValue() ? x : normalize_bv(x);
		if (v.isBitVectorValue()) return result<bool>{is_bv_syntactic_zero(v)};
		result<bool> r;
		return r.with_error(code::solver_error, "UNKNOWN: a bv constant "
			"that cvc5 does not evaluate to a value");
	}

	/// Every bv constant is closed.
	static result<bool> is_closed(const bv&) { return result<bool>{true}; }

	/**
	 * @brief Width-dependent: the all-ones bitvector of this type's width,
	 * in decimal.
	 * @pre @p type_tree carries a width; empty otherwise.
	 */
	static std::string literal_one(tref type_tree) {
		auto width = get_bv_size<node_t>(type_tree);
		// The type carries a width: inference rejects a widthless `bv`, `bv[0]`
		// and a width past the maximum before any capability sees the type.
		DBG(assert(width.has_value());)
		if (!width.has_value()) return {};
		if (is_int_type_family<node_t>(type_tree)) return "-1";
		if (is_float_type_family<node_t>(type_tree))
			return "#b" + std::string(width.value(), '1');
		return make_bitvector_top_elem(width.value()).getBitVectorValue(10);
	}

	/// The all-zeros bitvector of @p type_tree's width, in decimal; the same
	/// precondition as literal_one.
	static std::string literal_zero(tref type_tree) {
		auto width = get_bv_size<node_t>(type_tree);
		DBG(assert(width.has_value());)
		if (!width.has_value()) return {};
		return make_bitvector_bottom_elem(width.value()).getBitVectorValue(10);
	}

	/// @p x simplified by cvc5; never fails.
	static result<bv> normalize(const bv& x) {
		return result<bv>{normalize_bv(x)};
	}

	/// The simplified form of the bv operator node @p sym.
	static tref simplify_symbol(tref sym) {
		return simplify_bv_symbol<node_t>(sym);
	}

	/// The simplified form of the bv term @p term; an error is carried in
	/// the report.
	static result<tref> simplify_term(tref term) {
		return simplify_bv_term<node_t>(term);
	}

	/** @brief The one parse that needs the type tree: it carries the width. */
	static result<typename node_t::constant_with_type>
	parse(const std::string& src, tref type_tree)
	{
		return parse_bv<PackBAs...>(src, type_tree);
	}

	// Optional capabilities: bv brings its own decision procedure, so generic
	// code asks the pack for one rather than naming solve_bv or
	// bv_formula_sat_status.

	/**
	 * @brief Solve @p form with bv's own solver.
	 * @return A satisfying assignment, or nullopt when the solver finds
	 *         none; the error of widening (if on) or of translating @p form
	 *         when it fails, since a failure says nothing about the
	 *         satisfiability of @p form.
	 */
	// Exact arithmetic must see the widened atoms before cvc5 does.
	static result<std::optional<solution<node_t>>> solve(tref form) {
		result<std::optional<solution<node_t>>> r;
		TAU_TRY(form, widen_arithmetic(form));
		TAU_TRY(auto sol, solve_bv<node_t>(form));
		return r.with_value(std::move(sol));
	}

	/**
	 * @brief Solve @p form for the model that is greatest (@p maximum) or
	 *        least as one number over the bits of its variables.
	 * @return As @ref solve, or an error when a step of the search stays
	 *         undecided: the model found is then not known to be extreme.
	 */
	static result<std::optional<solution<node_t>>> solve_extreme(tref form,
		bool maximum)
	{
		return solve_extreme_in_order(form, maximum, {});
	}

	static result<std::optional<solution<node_t>>> solve_extreme_in_order(
		tref form, bool maximum, const trefs& order)
	{
		result<std::optional<solution<node_t>>> r;
		TAU_TRY(form, widen_arithmetic(form));
		TAU_TRY(auto sol, solve_bv_model<node_t>(form, maximum, order));
		return r.with_value(std::move(sol));
	}

	/**
	 * @brief `true` when bv can solve @p form at all.
	 *
	 * Every variable must carry an explicit bitwidth; mixed-type formulas
	 * cannot be translated to cvc5.
	 */
	static bool can_solve(tref form) {
		return is_bv_solvable_formula<node_t>(form);
	}

	/**
	 * @brief Satisfiability of @p form after its exact arithmetic is
	 * widened: true, false, or nullopt when cvc5 gives up (a spent time
	 * budget) or the translation declines the formula.
	 *
	 * A widening refusal (a width past the widest type) and a translation
	 * error are the result's error, never "unsatisfiable" or "undecided":
	 * a caller that must answer reports the cause.
	 */
	static result<std::optional<bool>> sat_status_or_error(tref form,
		closed_decision decision = closed_decision::plain)
	{
		result<std::optional<bool>> r;
		// Exact arithmetic must see the widened atoms before cvc5 does.
		TAU_TRY(form, widen_arithmetic(form));
		TAU_TRY(auto status, bv_formula_sat_status<node_t>(form, decision));
		if (status == bv_sat_status::sat) return r.with_value(true);
		if (status == bv_sat_status::unsat) return r.with_value(false);
		return r.with_value(std::optional<bool>{});
	}

	/**
	 * @brief Definite satisfiability of @p form, or nullopt when undecided.
	 *
	 * cvc5 answering unknown, and translation failing, both mean "no definite
	 * answer" -- never "unsatisfiable".
	 * @param decision The decision bv_formula_sat_status poses.
	 */
	// A probe: every caller of pack_sat_status reads nullopt as "decide it
	// the long way", and that way runs solve(), which reports a widening
	// refusal (a width past the widest type) or a
	// translation error. Answering undecided
	// here loses no failure the user can see.
	static std::optional<bool> sat_status(tref form,
		closed_decision decision = closed_decision::plain)
	{
		return sat_status_or_error(form, decision).value_or(std::nullopt);
	}

	/**
	 * @brief The truth of the closed bitvector formula @p form, decided
	 * whole by its bits or cvc5 whatever its quantifier prefix; nullopt
	 * when the formula is not bv's or cvc5 gives up.
	 */
	// No long way follows a closed decision: the data game's regions and
	// the interpreter answer from it alone, so a widening refusal or a
	// translation error is the result's error, for them to report as the
	// cause, not an undecided answer that hides it.
	static result<std::optional<bool>> decide_closed(tref form) {
		if (!can_solve(form))
			return result<std::optional<bool>>{}.with_value(
				std::optional<bool>{});
		return sat_status_or_error(form);
	}
	/**
	 * @brief decide_closed within a little counted work: a small table for
	 * the bits, then bv_quick_units of cvc5; nullopt past them, and for a
	 * formula with circuits of more than bv_quick_gates.
	 */
	static result<std::optional<bool>> decide_closed_quick(tref form) {
		// a product or a quotient of n bits has about n * n gates
		size_t gates = 0;
		for (tref n : tau::get(form).select_all(is<node_t>({ tau::bf_mul,
			tau::bf_div, tau::bf_mod })))
		{
			const size_t width = get_bv_width<node_t>(
				find_ba_type<node_t>(n)).value_or(size_t{ 0 });
			gates += width * width;
		}
		if (!can_solve(form) || gates > bv_quick_gates)
			return result<std::optional<bool>>{}.with_value(
				std::optional<bool>{});
		return sat_status_or_error(form, closed_decision::quick);
	}
	/// decide_closed reads a formula over several widths at once: each
	/// width is a sort of its own in the bits and in cvc5.
	static constexpr bool decides_closed_across_types = true;

	/**
	 * @brief The truth of the closed bitvector formula @p form whose
	 * arithmetic is linear, decided whole by cvc5 under a fixed option set
	 * with its quantified check always within the question's time budget;
	 * nullopt when the formula is not bv's or the decision is undecided or
	 * cut off.
	 *
	 * Nested quantifier elimination is the option that decides wide
	 * quantified linear arithmetic best; the quantified formula takes no BDD
	 * step, since the caller's sweep covered it. The quantifier-free
	 * decision (`bv_quantifier_free_decision`) is taken as on the plain
	 * route (see bv_formula_sat_status).
	 *
	 * As for decide_closed, a widening refusal and a translation error are
	 * the result's error, never an undecided answer.
	 */
	static result<std::optional<bool>> decide_closed_linear(tref form) {
		if (!can_solve(form))
			return result<std::optional<bool>>{}.with_value(
				std::optional<bool>{});
		return sat_status_or_error(form, closed_decision::linear);
	}

	/**
	 * @brief Predicate-blast @p n; returns it unchanged unless BOTH the
	 * core master `preprocessing` switch and bv's own `bv_blasting` switch
	 * are on. A blasting failure carries its own report rather than a
	 * bare null tree.
	 */
	static result<tref> preprocess(tref n) {
		if (!preprocessing || !bv_blasting) return result<tref>{n};
		// its predicates are over bv[n]
		result<tref> r;
		subtree_map<node_t, tref> written;
		TAU_TRY(tref blasted, bv_predicate_blasting<node_t>(
			bv_carrier_view<node_t>(n, written)));
		return r.with_value(bv_written_view<node_t>(blasted, written));
	}

	/**
	 * @brief Eliminate a quantified bitvector variable tested only against
	 * constants; returns @p n unchanged when `bv_case_split` is disabled.
	 */
	static tref case_split_quantifiers(tref n) {
		return bv_case_split
			? bv_case_split_quantifiers<node_t>(n) : n;
	}

	/**
	 * @brief Substitute existentially quantified bitvector variables that a
	 * total definition in their scope determines and drop their binders;
	 * returns @p n unchanged when `bv_definitional_elimination` is disabled.
	 */
	static tref eliminate_definitional_existentials(tref n) {
		return bv_definitional_elimination
			? bv_eliminate_definitional_existentials<node_t>(n) : n;
	}

	/**
	 * @brief Elaborate bitvector arithmetic atoms to an overflow-free width;
	 * returns @p fm unchanged when `bv_widening` is disabled.
	 */
	static result<tref> widen_arithmetic(tref fm) {
		return bv_widening ? widen_bv_arithmetic<node_t>(fm) : result<tref>{fm};
	}

	/**
	 * @brief Whether `bv_widening` is currently on -- read (not applied) by
	 * callers that must key a cache on it, since it also gates the
	 * construction-time fit-gated folding hooks (bv_ba_hooks.tmpl.h), not
	 * just @ref widen_arithmetic.
	 */
	static bool widening_state() { return bv_widening; }

	/**
	 * @brief Whether a fold whose value depends on the width (a complement,
	 * the top element) waits for the widening pass
	 * (`bv_widening_holds_folds`).
	 */
	static bool widening_holds_folds() { return bv_widening_holds_folds(); }

	/**
	 * @brief While one lives, every formula is computed at the width of its
	 * types: the folds that wait for the widening pass are made and @ref
	 * widen_arithmetic changes nothing (`bv_widening_pass_scope`).
	 */
	using own_width_scope = bv_widening_pass_scope;

	/**
	 * @brief While one lives, formulas are computed as if no @ref
	 * own_width_scope did (`bv_outside_widening_pass_scope`).
	 */
	using outside_own_width_scope = bv_outside_widening_pass_scope;

	/**
	 * @brief Give the atoms of @p fm, computed at the width of their types, a
	 * shape that @ref widen_arithmetic leaves as it is
	 * (`pin_bv_atom_widths`).
	 */
	static result<tref> pin_atom_widths(tref fm) {
		return pin_bv_atom_widths<node_t>(fm);
	}

	/**
	 * @brief Whether the term @p t needs more bits than its type while folds
	 * wait for the widening pass (`bv_widening_exceeds_type`).
	 */
	static bool widening_exceeds_type(tref t) {
		return bv_widening_exceeds_type<node_t>(t);
	}

	/**
	 * @brief The largest width `overflow off` may give a bitvector term:
	 * the widest bitvector type (bv[65535]).
	 */
	static size_t max_width() { return bv_width_cap(); }

	/**
	 * @brief Set bv's OWN preprocessing switch (`bv_blasting`), not the
	 * core master `preprocessing`.
	 *
	 * This is what @ref pack_set_preprocessing (ba_pack_traits.h) calls for
	 * every BA that declares it -- so "set every BA's own switch" is what
	 * that capability has always meant; the core master is set separately,
	 * by `api::set_preprocessing`.
	 */
	static void set_preprocessing(bool enabled) { bv_blasting = enabled; }

	/// bv's options, each named `bv-<name>`.
	static const option_set& declared_options() { return bv_option_set; }
	/// Binds bv's options, declared by the pack, to bv's fields.
	static result<void> bind_options(options_repository& repo) {
		return bv_bind_options<node_t>(repo);
	}

	/**
	 * @brief `true` when @p form still carries a one-hot bit-mask conjunction
	 * left over from an earlier predicate-blasting pass.
	 *
	 * @see idni::tau_lang::has_blasting_residue for what the screen looks for
	 * and why closing an already-blasted scope's free variables must avoid
	 * cvc5's non-terminating alternation on it.
	 */
	static bool has_preprocessing_residue(tref form) {
		return idni::tau_lang::has_blasting_residue<node_t>(form);
	}

	/**
	 * @brief `true` when predicate blasting can make progress on @p form.
	 *
	 * Blasting rewrites embedded bv arithmetic/comparisons into per-bit
	 * predicates; it has nothing to rewrite when `is_bv_solvable_formula`
	 * rejected @p form because some variable's ba_type falls outside the bv
	 * family (`non_bv_variable`) -- every other rejection (an unresolved
	 * ref, a missing bitwidth, no bv content at all) leaves that judgment to
	 * the caller, so this only answers `false` for the one reason blasting
	 * itself can never resolve.
	 */
	static bool formula_is_preprocessable(tref form) {
		bv_unsolvable_reason reason = bv_unsolvable_reason::ok;
		is_bv_solvable_formula<node_t>(form, reason);
		return reason != bv_unsolvable_reason::non_bv_variable;
	}

	/**
	 * @brief `true` when @p term's own arithmetic operator has the constant
	 * argument predicate blasting needs.
	 *
	 * Only `*`, `/`, `%`, `<<` and `>>` are constrained -- each blasts only
	 * with a constant second (`*`: either) argument (bv_predicate_blasting.
	 * tmpl.h). `+`, `-` and a cast blast unconditionally, so anything else
	 * answers `true`.
	 */
	static bool term_is_blasteable(tref term) {
		const auto& t = tau::get(term);
		if (t.is(tau::bf_mul))
			return get_bvmul_arguments<node_t>(term).second != nullptr;
		if (t.is(tau::bf_shl) || t.is(tau::bf_shr)
			|| t.is(tau::bf_div) || t.is(tau::bf_mod))
			return get_arguments<node_t>(term).second != nullptr;
		return true;
	}

	/**
	 * @brief `true` when @p src is a truncated bv literal, not a bad one.
	 *
	 * Distinct from `parse` failing, which cannot tell the two apart; the REPL
	 * keeps reading on truncation and stops on a genuine syntax error.
	 * A literal of the grammar is complete, so it is not handed to the
	 * parser, which keeps the tree of every text it reads.
	 */
	static bool literal_incomplete(const std::string& src) {
		if (split_bv_literal(src)) return false;
		// a signed decimal of int[n], or its sign alone
		if (const auto at = src.find_first_not_of(bv_literal_space);
			at != std::string::npos && src[at] == '-')
		{
			const std::string rest = src.substr(at + 1);
			return rest.find_first_not_of(bv_literal_space)
				== std::string::npos;
		}
		auto result = bitvector_parser::instance()
			.parse(src.c_str(), src.size());
		return !result.found && result.parse_error.at_eof();
	}

	/** @brief What a constant of @p type_tree is, for a refused one. */
	static std::string constant_form(tref type_tree) {
		if (is_float_type_family<node_t>(type_tree))
			return "a decimal such as 1.5, inf, nan or the bits";
		const bool has_sign = is_int_type_family<node_t>(type_tree);
		auto width = get_bv_width<node_t>(type_tree);
		if (!width.has_value() || width.value() == 0) return "a number";
		const size_t bits = width.value() - (has_sign ? 1 : 0);
		const std::string top = bits < 64
			? std::to_string((uint64_t{ 1 } << bits) - 1)
			: "2^" + std::to_string(bits) + " - 1";
		const std::string low = !has_sign ? "0"
			: bits < 64 ? "-" + std::to_string(uint64_t{ 1 } << bits)
			: "-2^" + std::to_string(bits);
		return "a number from " + low + " to " + top;
	}

	/**
	 * @brief The bitvector of @p ba_type holding @p value, as a bf constant.
	 *
	 * The width comes from the type, so callers name a value and a type and
	 * never a bitwidth. nullptr when @p value does not fit the width.
	 * @pre @p ba_type carries a width, as for literal_one.
	 */
	static tref value_constant(size_t ba_type, size_t value) {
		auto width = get_bv_size<node_t>(get_ba_type_tree<node_t>(ba_type));
		DBG(assert(width.has_value());)
		if (!width.has_value()) return nullptr;
		if (!bitvector_value_fits(width.value(), value)) return nullptr;
		return tau::get(tau::bf, { tau::get_ba_constant(
			make_bitvector_value(width.value(), value),
			ba_type) });
	}

	/** @brief `<` compares unsigned integers, a total order on any terms. */
	static bool order_is_total(size_t, tref, tref) { return true; }

	/**
	 * @brief The first value of `bv[n]` in the unsigned order, all bits
	 * clear, as a bf constant (ba_has_value_enumeration); nullptr for a
	 * type without a width.
	 */
	static tref first_value(size_t ba_type) {
		auto width = get_bv_size<node_t>(get_ba_type_tree<node_t>(ba_type));
		if (!width.has_value()) return nullptr;
		return value_constant(ba_type, 0);
	}

	/**
	 * @brief The value after the value @p c of `bv[n]` in the unsigned
	 * order, as a bf constant: nullptr after all bits set, nullopt when
	 * @p c is no value of the type. Counted on the bits, so any width.
	 * The construction hooks write all bits clear as the typed `0` and all
	 * bits set as the typed `1`, which are read as those values.
	 */
	static std::optional<tref> next_value(size_t ba_type, tref c) {
		auto width = get_bv_size<node_t>(get_ba_type_tree<node_t>(ba_type));
		if (!width.has_value()) return std::nullopt;
		const auto& t = tau::get(c);
		const auto& x = t.is(tau::bf) && t.has_child() ? t[0] : t;
		std::string bits;
		if (x.is(tau::bf_f)) bits = std::string(width.value(), '0');
		else if (x.is(tau::bf_t)) bits = std::string(width.value(), '1');
		else {
			if (!x.is_ba_constant()) return std::nullopt;
			auto v = x.get_ba_constant();
			if (!std::holds_alternative<bv>(v)) return std::nullopt;
			const bv& b = std::get<bv>(v);
			if (!b.isBitVectorValue()) return std::nullopt;
			bits = b.getBitVectorValue(2);
		}
		if (bits.size() > width.value()) return std::nullopt;
		bits.insert(0, width.value() - bits.size(), '0');
		size_t i = bits.size();
		while (i > 0 && bits[i - 1] == '1') bits[--i] = '0';
		// all bits were set: c is the last value
		if (i == 0) return tref{ nullptr };
		bits[i - 1] = '1';
		return tau::get(tau::bf, { tau::get_ba_constant(
			make_bitvector_value(width.value(), bits, 2), ba_type) });
	}

	/**
	 * @brief The width of `bv[n]`: its values are read as unsigned
	 * integers modulo 2^n.
	 */
	static size_t modular_width(size_t ba_type) {
		auto width = get_bv_size<node_t>(get_ba_type_tree<node_t>(ba_type));
		// Advisory drop: a type without a width is not read modularly.
		return width.has_value() ? width.value() : 0;
	}

	/** @brief The n binary digits of the bv constant @p c, most significant
	 * first. */
	static std::optional<std::string> modular_bits(size_t ba_type, tref c) {
		const auto& t = tau::get(c);
		const auto& x = t.is(tau::bf) && t.has_child() ? t[0] : t;
		const size_t n = modular_width(ba_type);
		if (!n) return std::nullopt;
		if (x.is(tau::bf_f) || x.is(tau::bf_t))
			return std::string(n, x.is(tau::bf_t) ? '1' : '0');
		if (!x.is_ba_constant()) return std::nullopt;
		const auto v = x.get_ba_constant();
		const bv* b = std::get_if<bv>(&v);
		if (b == nullptr || !b->isBitVectorValue()) return std::nullopt;
		std::string bits = b->getBitVectorValue(2);
		if (bits.size() != n) return std::nullopt;
		return bits;
	}

	/** @brief The constant of `bv[n]` whose n binary digits, most
	 * significant first, are @p bits; nullptr when they are not. */
	static tref modular_constant(size_t ba_type, std::string_view bits) {
		const size_t n = modular_width(ba_type);
		if (!n || bits.size() != n
			|| bits.find_first_not_of("01") != std::string_view::npos)
				return nullptr;
		return tau::get(tau::bf, { tau::get_ba_constant(
			make_bitvector_value(n, std::string(bits), 2), ba_type) });
	}

	/**
	 * @brief The all-zeros bitvector of @p ba_type, wrapped as a bf constant.
	 * @pre @p ba_type carries a width, as for literal_one.
	 */
	static tref zero_constant(size_t ba_type) {
		auto width = get_bv_size<node_t>(get_ba_type_tree<node_t>(ba_type));
		DBG(assert(width.has_value());)
		if (!width.has_value()) return nullptr;
		return tau::get(tau::bf, { tau::get_ba_constant(
			make_bitvector_bottom_elem(width.value()),
			ba_type) });
	}

	/** @brief A constant satisfying @p conj as the value of @p var. */
	static std::optional<tref> codegen_witness(tref var, tref conj) {
		return bv_codegen_witness<node_t>(var, conj);
	}

	/** @brief @p value as the text a generated program holds. */
	static result<std::optional<std::string>> codegen_constant_text(
		const bv& value)
	{
		return result<std::optional<std::string>>(
			std::optional<std::string>(bv_codegen_constant_text(value)));
	}

	/** @brief The value codegen_constant_text wrote, of @p type_tree. */
	static std::optional<bv> codegen_constant(tref type_tree,
		const std::string& text)
	{
		return bv_codegen_constant<node_t>(type_tree, text);
	}
};

/// The bitvector extreme in the requested variable order, for pack_solve_extreme.
template <NodeType node>
result<std::optional<solution<node>>> tau_solve_extreme_in_order(const bv*,
	const node*, tref form, bool maximum, const trefs& order)
{
	return ba_descriptor<bv, node>::solve_extreme_in_order(form, maximum, order);
}

} // namespace idni::tau_lang

#include "boolean_algebras/bv/bv_ba_hooks_ext.tmpl.h"
#include "boolean_algebras/bv/bv_codegen.tmpl.h"

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_DESCRIPTOR_TMPL_H__
