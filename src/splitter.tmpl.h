// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__SPLITTER_TMPL_H__
#define __IDNI__TAU__SPLITTER_TMPL_H__

#include "splitter.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "splitter"

namespace idni::tau_lang {

// Shared clause-removal engine behind the splitter searches: drops one
// DNF clause of fm at a time (replacing it by 0 for terms, F for
// formulas; clauses with temporary io streams are kept when check_temps)
// and offers each reduced formula to callback. Returns the first reduced
// formula callback accepts, fm unchanged when it accepts none, or nullptr
// when fm has no DNF clause.
template<typename ... BAs> requires BAsPack<BAs...>
tref split_path(tref fm, bool check_temps, const auto& callback) {
	using node = node<BAs...>;
	using tau = tree<node>;
	auto remove_clause = [&](tref clause) {
		// Do not delete temporary streams
		if (check_temps && has_temporary_io_var<node>(clause))
			return clause;
		return tau::get(fm).is_term()
			       ? tau::_0(find_ba_type<node>(fm))
			       : tau::_F();
	};
	return expression_paths<node>(fm).apply_only_if(remove_clause, callback);
}

// Splits the BA constant held by t: delegates to the element's own BA
// splitter and rewraps the result as a bf ba_constant tree of t's type.
// t must be a ba_constant node; an error of the BA's splitter is returned,
// and a type_error when the split is no value of t's type.
template <typename... BAs>
requires BAsPack<BAs...>
result<tref> tau_splitter(const tree<node<BAs...>>& t,
	splitter_type st = splitter_type::upper)
{
	using node = node<BAs...>;
	result<tref> r;
	DBG(assert(t.is_ba_constant());)
	TAU_TRY(auto v, node::ba::splitter(t.get_ba_constant(), st));
	// A split the type does not hold is refused, not wrapped as null.
	tref split = tree<node>::build_bf_ba_constant(v, t.get_ba_type());
	if (!split) return not_a_value_of_type<node>(r, t.get_ba_type());
	return r.with_value(split);
}

// If checking a temporal Tau formula F, we split a single DNF clause.
// In order to check if the split clause yields a splitter for F, we have that
// "fm" holds the clause, "splitter" holds the splitter of the clause and
// "spec" holds the original temporal Tau formula
// If we check a non-temporal Tau formula, it suffices to place it in "fm" and
// the proposed splitter in "splitter".
// Returns true when the candidate is satisfiable and not equivalent to what
// it replaces, both decided; false otherwise. A candidate whose question is
// left undecided (the rewritten clause does not normalize, or its
// satisfiability or the equivalence is not decided) is not taken either:
// accepting it could give a formula equivalent to the one it splits, while
// skipping it is safe, since every search ends with a candidate this
// function accepted or with the bad splitter, a splitter by construction.
// Its error joins the report as a rejected candidate. Once the time budget
// ran out, the error is the answer, and the callers stop their search.
template <typename... BAs>
requires BAsPack<BAs...>
result<bool> is_splitter(tref fm, tref splitter, tref spec_clause = nullptr) {
	using node = tau_lang::node<BAs...>;
	auto ask = [&]() -> result<bool> {
		result<bool> r;
		if (spec_clause) {
			// We are dealing with a temporal formula
			// NOTE: temporal upper splitters do not necessarily imply
			// fm; the implication check below (sat +
			// non-equivalence) is the correct gate.
			// No value when the definitions in the clause do not
			// settle.
			TAU_TRY(tref new_spec_clause,
				normalize_with_temp_simp<node>(rewriter::replace<node>(
					spec_clause, fm, splitter)));
			TAU_TRY(bool sat, is_tau_formula_sat<node>(new_spec_clause));
			if (!sat) return r.with_value(false);
			LOG_DEBUG << "Satisfiable candidate clause, compared with "
				"the spec clause: " << LOG_FM(new_spec_clause);
			TAU_TRY(bool eq, are_tau_equivalent<node>(
				new_spec_clause, spec_clause));
			return r.with_value(!eq);
		}
		// We are dealing with a non-temporal formula
		TAU_TRY(bool sat, is_non_temp_nso_satisfiable<node>(splitter));
		if (!sat) return r.with_value(false);
		TAU_TRY(bool eq, are_nso_equivalent<node>(splitter, fm));
		if (eq) return r.with_value(false);
		DBG(auto impl = is_nso_impl<node>(splitter, fm);
			assert(impl.has_value() && impl.value());)
		return r.with_value(true);
	};
	auto q = ask();
	if (q.has_value() || !time_budget_exhausted().empty()) return q;
	result<bool> r;
	append_rejected_candidate(r, "whether the candidate splits the formula "
		"could not be decided, so it is not taken",
		TAU_TO_STR(splitter), std::move(q).report());
	return r.with_value(false);
}

// Given an inequality literal f (g != 0) of clause, searches for a
// strictly smaller function implying g — by dropping disjuncts of g, or
// by splitting a coefficient inside one — such that swapping it into
// clause yields a splitter of original_fm. Returns the rewritten clause,
// or clause unchanged when no candidate passes is_splitter; a solver error
// stops the search and is returned.
template <typename... BAs>
requires BAsPack<BAs...>
result<tref> good_splitter_using_function(tref f, tref clause,
	tref fm_without_clause, tref original_fm, tref spec_clause) {
	using node = tau_lang::node<BAs...>;
	using tau = tree<node>;
	result<tref> r;
	// The points of an order that is no Boolean algebra (qlt) have no xor:
	// norm_equation leaves `x != y` as it is, so there is no `g != 0` to
	// shrink, and rebuilding one from the left operand would change the
	// literal. Such a literal has no splitter of this kind.
	if (pack_type_is_non_aba_omcat<node>(find_ba_type<node>(f)))
		return r.with_value(clause);
	tref func = norm_equation<node>(f);
	if (tau::get(func).equals_T() || tau::get(func).equals_F())
		return r.with_value(clause);
	DBG(assert(is<node>(tau::trim2(func), tau::bf));)
	func = tau::trim2(func);
	// First check if we have more than one disjunct
	tref new_clause = nullptr;
	auto check_splitter = [&](tref s) {
		if (tau::get(s).equals_0()) return false;
		new_clause = rewriter::replace<node>(clause, f, tau::build_bf_neq_0(s));
		if (tau::get(new_clause).equals_F()) return false;
		tref splitter_candidate = tau::build_wff_or(
			fm_without_clause, new_clause);
		auto splits = r.merge_take(is_splitter<BAs...>(
			original_fm, splitter_candidate, spec_clause));
		return splits.has_value() && splits.value();
	};
	tref s = split_path<BAs...>(func, true, check_splitter);
	if (s && tau::get(s) != tau::get(func)) return r.with_value(new_clause);
	// Find possible coefficient in each disjunct of f
	tref curr_path = nullptr;
	auto remove_path = [&](tref path) {
		curr_path = path;
		return tau::_0(find_ba_type<node>(path));
	};
	auto split_coeff = [&](tref curr_f) {
		if (r.has_error()) return false;
		tref coeff = tau::get(curr_path)
			.find_top(is<node, tau::ba_constant>);
		if (!coeff) return false;
		DBG(assert(is<node>(coeff, tau::ba_constant));)
		auto scoeff_opt = r.merge_take(
			tau_splitter<BAs...>(tau::get(coeff)));
		if (!scoeff_opt.has_value()) return false;
		const tau& scoeff_t = tau::get(*scoeff_opt);
		if (scoeff_t.equals_0()) return false;
		tref scoeff = scoeff_t.first();
		if (tau::get(scoeff) != tau::get(coeff)) {
			tref path = rewriter::replace<node>(curr_path, coeff, scoeff);
			curr_f = tau::build_bf_or(curr_f, path);
			new_clause = rewriter::replace<node>(clause, f,
				tau::build_bf_neq_0(curr_f));
			if (tau::get(new_clause).equals_F()) return false;
			tref splitter_candidate =
				tau::build_wff_or(fm_without_clause, new_clause);
			auto splits = r.merge_take(is_splitter<BAs...>(
				original_fm, splitter_candidate, spec_clause));
			if (splits.has_value() && splits.value())
				return true;
		}
		return false;
	};
	tref nfunc = expression_paths<node>(func).apply_only_if(remove_path, split_coeff);
	if (r.has_error()) return r;
	if (nfunc && tau::get(nfunc) != tau::get(func))
		return r.with_value(new_clause);
	return r.with_value(clause);
}

// Dual of good_splitter_using_function for an equality literal f
// (g = 0): searches for a function implied by g — weakening one CNF
// literal of a path to 1, or reverse-splitting a negated coefficient —
// such that swapping it into clause yields a splitter of original_fm.
// Returns the rewritten clause, or clause unchanged on failure; a solver
// error stops the search and is returned.
template <typename... BAs>
requires BAsPack<BAs...>
result<tref> good_reverse_splitter_using_function(tref f, splitter_type st,
	tref clause, tref fm_without_clause, tref original_fm, tref spec_clause) {
	using node = tau_lang::node<BAs...>;
	using tau = tree<node>;
	result<tref> r;
	// points that only `=` compares have no function g to weaken
	if (pack_type_is_equality_only<node>(find_ba_type<node>(f)))
		return r.with_value(clause);
	tref func = norm_equation<node>(f);
	if (tau::get(func).equals_T() || tau::get(func).equals_F())
		return r.with_value(clause);
	func = tau::trim2(func);
	DBG(assert(is<node>(func, tau::bf));)

	tref curr_path = nullptr;
	tref new_clause = nullptr;
	auto remove_path = [&](tref path) {
		curr_path = path;
		return tau::_0(find_ba_type<node>(path));
	};
	auto reverse_split_coeff = [&](tref coeff) {
		// Split the negated constant; a failed split keeps the
		// coefficient as it is.
		const auto& literal = tau::get(coeff)[0];
		const size_t type = literal.get_ba_type();
		// Tau keeps the complement as syntax in the tree. Its algebra
		// can still complement the value. For a deferred-width or
		// non-Boolean literal only a folded, typed complement is usable.
		if (!type) return coeff;
		tref neg = is_spec_type<node>(type)
			? tau::get_ba_constant(~literal.get_ba_constant(), type)
			: tau::trim(tau::build_bf_neg(coeff));
		if (!neg || !tau::get(neg).is_ba_constant()) return coeff;
		auto s_opt = r.merge_take(tau_splitter<BAs...>(tau::get(neg), st));
		if (!s_opt.has_value()) return coeff;
		// Negate again to get the reversed splitter
		return tau::build_bf_neg(*s_opt);
	};
	// curr_f is the function without the path: each literal is tried on
	// it, so a failed attempt leaves nothing behind for the next one.
	auto remove_literal = [&](tref curr_f) {
		if (r.has_error()) return false;
		// Remove single CNF clause form curr_path
		// Then check if we have a splitter
		trefs lits = get_cnf_bf_clauses<node>(curr_path);
		for (tref& lit : lits) {
			tref tmp = lit;
			lit = is_child<node>(lit, tau::ba_constant)
				      ? reverse_split_coeff(lit)
				      : tau::_1(find_ba_type<node>(lit));
			if (r.has_error()) return false;
			tref new_path = tau::build_bf_and(lits, find_ba_type<node>(lit));
			tref cand_f = tau::build_bf_or(curr_f, new_path);
			if (tau::get(cand_f).equals_1()) {
				lit = tmp;
				continue;
			}
			new_clause = rewriter::replace<node>(
				clause, f, tau::build_bf_eq_0(cand_f));
			// Check if splitting resulted in false
			if (tau::get(new_clause).equals_F()) {
				lit = tmp;
				continue;
			}
			tref splitter_candidate =
				tau::build_wff_or(fm_without_clause, new_clause);
			auto splits = r.merge_take(is_splitter<BAs...>(
				original_fm, splitter_candidate, spec_clause));
			if (splits.has_value() && splits.value())
				return true;
			lit = tmp;
		}
		return false;
	};
	tref nfunc = expression_paths<node>(func).apply_only_if(
		remove_path, remove_literal);
	if (r.has_error()) return r;
	if (tau::get(nfunc) != tau::get(func))
		return r.with_value(new_clause);
	return r.with_value(clause);
}

// The names of the streams @p f reads, also inside the tau constants it
// holds (a nested constant is read back with the same type scope).
template <NodeType node>
void stream_names_read(tref f, std::set<std::string>& names) {
	using tau = tree<node>;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
		names.insert(get_var_name<node>(v));
	for (tref c : tau::get(f).select_all([](tref n) {
		return tau::get(n).is_ba_constant(); }))
	{
		const auto& tc = tau::get(c);
		if (!is_spec_type<node>(tc.get_ba_type())) continue;
		if (tref m = node::ba::unpack_tau_ba(tc.get_ba_constant()))
			stream_names_read<node>(m, names);
	}
}

// The atom `o__split<n>[t]:tau = 0` of an output stream that no formula of
// @p avoid reads, n the least such. A program may write any output, also
// one a specification does not name. A test of such a stream splits the set
// of programs of a value of type tau (tau_ba.tmpl.h splitter()), and the
// traces of a formula. An uninterpreted constant does not: it is one symbol of the
// signature in every constant, and once its value is fixed a test of it
// holds of every program or of none. The name is a function of @p avoid
// alone, never of what the session declared or read before (determinism).
// The `o__split<n>` streams are ordinary output streams (engine_streams.h):
// a user may name one, and a printed split typed back names the same
// stream. Only the formulas of @p avoid matter: a stream none of them
// reads splits them whatever else names it. The tau algebra's splitter
// uses this stream only when no stream its value reads gives a proper
// part (tau_ba.tmpl.h splitter()).
template <NodeType node>
tref fresh_split_atom(const trefs& avoid) {
	using tau = tree<node>;
	std::set<std::string> names;
	for (tref f : avoid) stream_names_read<node>(f, names);
	size_t n = 1;
	while (names.contains("o__split" + std::to_string(n))) ++n;
	return tau::build_bf_eq_0(build_out_var_at_t<node>(
		tau::build_var_name("o__split" + std::to_string(n)),
		get_ba_type_id<node>(tau_type<node>())));
}

// The bad splitter of @p fm: `fm && o__split<n>[t]:tau = 0` for a stream that
// neither @p fm nor @p avoid reads. The whole formula is guarded, not one of
// its disjuncts: another disjunct may hold on every model of fm, and the
// guarded formula would then be fm again. The fresh stream is free in fm,
// so the result is a nonempty part of a nonempty fm, and a proper one.
template <typename... BAs>
requires BAsPack<BAs...>
tref tau_bad_splitter_avoiding(tref fm, tref avoid) {
	using node = tau_lang::node<BAs...>;
	using tau = tree<node>;
	return tau::build_wff_and(fm, fresh_split_atom<node>({ fm, avoid }));
}

// A split guard of the shape below over the atom @p atom, an atom at step
// t: `always atom`, and over finite traces `sometimes (atom && [t = 0])`.
// The tau algebra's splitter also builds its candidate parts over the
// streams a value reads with it (tau_ba.tmpl.h, split_over_read_streams).
template <NodeType node>
tref temporal_split_guard_on(tref atom) {
	using tau = tree<node>;
	if (!ltl_finite_routing()) return tau::build_wff_always(atom);
	return tau::build_wff_sometimes(tau::build_wff_and(atom,
		tau::build_wff_ctn_eq(tau::get(tau::ctnvar, "t"),
			tau::get(node(tau::num, (size_t) 0)))));
}

// The guard of a split, over the output `o__split<n>` of fresh_split_atom
// for the formulas @p avoid (n the least name none of them reads). Over
// finite traces: `sometimes (o__split<n>[t]:tau = 0 && [t = 0])`, an
// obligation at step 0 of its own. An always guard would share the warm-up
// of an always part it is conjoined with: over finite traces a formula can
// end before that part starts (`G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])`
// ends at step 0), and the guarded set would be the formula's again.
// Over infinite traces an always part is enforced from its start on, so
// `always o__split<n>[t]:tau = 0` is the guard there: cheaper to decide than
// an eventuality in every later value a run builds from it.
// Either guard is a specification of its own that a program meets by
// writing 0 on o__split<n> at step 0 (and on), and breaks by writing
// anything else there; this is what makes it split a value of type tau
// (the set of programs of a specification, tau_ba.tmpl.h splitter()).
template <NodeType node>
tref temporal_split_guard_avoiding(const trefs& avoid) {
	return temporal_split_guard_on<node>(fresh_split_atom<node>(avoid));
}

// The guard of the temporal bad splitter of the formula @p fm
// (temporal_split_guard_avoiding over fm alone).
template <NodeType node>
tref temporal_split_guard(tref fm) {
	return temporal_split_guard_avoiding<node>({ fm });
}

/** @internal @copydoc tau_bad_splitter @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref tau_bad_splitter(tref fm) {
	return tau_bad_splitter_avoiding<BAs...>(fm, fm);
}

// Return a splitter for the provided non-temporal formula, paired with its
// type: st when a real splitter is found (from an equality, then an
// inequality, then by dropping a disjunct), splitter_type::bad for the
// fallback. spec_clause is the temporal clause fm comes from, or nullptr.
// We assume the formula is fully normalized by normalizer
template <typename... BAs>
requires BAsPack<BAs...>
result<std::pair<tref, splitter_type>> nso_tau_splitter(tref fm,
				splitter_type st, tref spec_clause = nullptr)
{
	using node = tau_lang::node<BAs...>;
	using tau = tree<node>;
	result<std::pair<tref, splitter_type>> r;
	LOG_TRACE << "nso_tau_splitter/fm: " << LOG_FM(fm);
	if (st == splitter_type::bad)
		return r.with_value(std::make_pair(
			tau_bad_splitter<BAs...>(fm), splitter_type::bad));

	// Collect coefficients to produce splitters
	trefs constants = tau::get(fm)
		.select_top(is_child<node, tau::ba_constant>);

	tref curr_clause = nullptr;
	auto remove_clause = [&curr_clause](tref clause) {
		curr_clause = clause;
		return tau::_F();
	};
	auto split_equality = [&](tref curr_fm) {
		if (r.has_error()) return false;
		// check for equality parts
		trefs eqs = tau::get(curr_clause).select_top(
			is_child<node, tau::bf_eq>);
		for (tref eq : eqs) {
			if (r.has_error()) return false;
			size_t type_f = find_ba_type<node>(eq);
			// Check that term is typed, and that its type has a `<=`
			if (type_f > 0 && !pack_type_is_equality_only<node>(type_f)) {
				const trefs& vars_f = get_free_vars<node>(eq);
				for (tref c : constants) {
					// First check that types match
					size_t type_c = find_ba_type<node>(c);
					if (type_f != type_c) continue;
					// Try to convert f(x,...) = 0 to
					// f(x,...) = 0 && x < c'
					// for some free variable x in f
					for (tref v : vars_f) {
						tref new_clause =
							tau::build_wff_and(curr_clause,
								tau::build_bf_lteq(
									tau::get(tau::bf, v), c));
						if (tau::get(new_clause).equals_F())
							continue;
						tref new_fm = tau::build_wff_or(
							curr_fm, new_clause);
						auto splits = r.merge_take(
							is_splitter<BAs...>(
								fm, new_fm,
								spec_clause));
						if (r.has_error()) return false;
						if (splits.has_value()
							&& splits.value()) {
							curr_clause = new_clause;
							return true;
						}
					}
				}
			}
			auto s = r.merge_take(
				good_reverse_splitter_using_function<BAs...>(
					eq, st, curr_clause, curr_fm, fm,
					spec_clause));
			if (r.has_error()) return false;
			if (s.has_value()
				&& tau::get(*s) != tau::get(curr_clause)) {
				curr_clause = *s;
				return true;
			}
		}
		return false;
	};
	tref splitter = expression_paths<node>(fm).apply_only_if(
		remove_clause, split_equality);
	if (r.has_error()) return r;
	// Splitter found (guard against null when fm has no expression paths)
	if (splitter && tau::get(fm) != tau::get(splitter)) {
		LOG_DEBUG << "Splitter from strengthening an equality of the "
			<< "clause: " << LOG_FM(curr_clause);
		return r.with_value(std::make_pair(
			tau::build_wff_or(splitter, curr_clause), st));
	}

	auto split_inequality = [&](tref curr_fm) {
		if (r.has_error()) return false;
		// check for inequality parts
		trefs neqs = tau::get(curr_clause).select_top(
			is_child<node, tau::bf_neq>);
		for (tref neq : neqs) {
			if (r.has_error()) return false;

			size_t type_f = find_ba_type<node>(neq);
			// Check that term is typed. The conversion needs the
			// `g != 0` form of norm_equation, which a qlt literal
			// (no xor) does not have: its trimmed left operand is
			// not a difference, and `x >= c` would admit x = c.
			if (type_f > 0 && !pack_type_is_non_aba_omcat<node>(type_f)) {
				for (tref c : constants) {
					// Try to convert f != 0 to f >= c
					// First check that types match
					size_t type_c = find_ba_type<node>(c);
					if (type_f != type_c) continue;
					tref norm_neq = norm_equation<node>(neq);
					if (tau::get(norm_neq).equals_T() ||
						tau::get(norm_neq).equals_F())
						continue;
					DBG(assert(tau::get(norm_neq)[0][1].child_is(tau::bf_f));)
					tref gteq = tau::build_bf_gteq(tau::trim2(norm_neq), c);
					tref new_clause = tau::build_wff_and(
						rewriter::replace<node>(curr_clause,
							neq, tau::_T()), gteq);
					if (tau::get(new_clause).equals_F())
						continue;
					tref new_fm = tau::build_wff_or(
							curr_fm, new_clause);
					auto splits = r.merge_take(
						is_splitter<BAs...>(fm,
							new_fm, spec_clause));
					if (r.has_error()) return false;
					if (splits.has_value()
						&& splits.value()) {
						curr_clause = new_clause;
						return true;
					}
				}
			}
			auto s = r.merge_take(
				good_splitter_using_function<BAs...>(
					neq, curr_clause, curr_fm, fm,
					spec_clause));
			if (r.has_error()) return false;
			if (s.has_value()
				&& tau::get(*s) != tau::get(curr_clause)) {
				curr_clause = *s;
				return true;
			}
		}
		return false;
	};
	curr_clause = nullptr;
	splitter = expression_paths<node>(fm).apply_only_if(
		remove_clause, split_inequality);
	if (r.has_error()) return r;
	// Splitter found (guard against null when fm has no expression paths)
	if (splitter && tau::get(fm) != tau::get(splitter)) {
		LOG_DEBUG << "Splitter from strengthening an inequality of the "
			<< "clause: " << LOG_FM(curr_clause);
		return r.with_value(std::make_pair(
			tau::build_wff_or(splitter, curr_clause), st));
	}

	// Split disjunction if possible
	auto check_splitter = [&](tref s) {
		if (r.has_error()) return false;
		if (tau::get(fm) == tau::get(s)) return false;
		auto splits = r.merge_take(
			is_splitter<BAs...>(fm, s, spec_clause));
		if (r.has_error()) return false;
		return splits.has_value() && splits.value();
	};
	splitter = split_path<BAs...>(fm, true, check_splitter);
	if (r.has_error()) return r;
	// Guard against null: split_path returns nullptr when fm has no paths
	// (e.g. F, which has an empty DNF). Falls through to bad splitter.
	if (splitter && tau::get(fm) != tau::get(splitter)) {
		LOG_DEBUG << "Splitter from dropping a disjunct: "
			<< LOG_FM(splitter);
		return r.with_value(std::make_pair(splitter, st));
	}
	// return bad splitter by conjuncting new uninterpreted constant
	LOG_DEBUG << "No real splitter, falling back to a bad splitter";
	return r.with_value(std::make_pair(
		tau_bad_splitter<BAs...>(fm), splitter_type::bad));
}

/** @internal @copydoc tau_splitter(tref, splitter_type) @endinternal */
// Entry point: returns a formula strictly implying fm that is still
// satisfiable and not equivalent to it. Non-temporal formulas go to
// nso_tau_splitter; temporal ones are split per DNF clause, falling back
// to a bad splitter on the always part when no clause splits.
// This splits the traces of a formula. It is NOT the splitter of the tau
// algebra: a value `{ S }:tau` is the set of programs that realize S, and a
// formula that strictly implies S can have the same programs (an added
// disjunct no program needs) or none (a realizable S split into
// unrealizable parts). The algebra's splitter is tau_ba.tmpl.h splitter(),
// which intersects the value with the guard of a fresh output
// (temporal_split_guard_avoiding) and never calls this function.
// We assume fm to be normalized
template <typename... BAs>
requires BAsPack<BAs...>
result<tref> tau_splitter(tref fm, splitter_type st) {
	using node = tau_lang::node<BAs...>;
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "tau_splitter/fm: " << LOG_FM(fm);
	// First we decide if we deal with a temporal formula
	if (!has_temp_var<node>(fm)) {
		TAU_TRY(auto nso, nso_tau_splitter<BAs...>(fm, st));
		LOG_TRACE << "tau_splitter/nso.first: " << LOG_FM(nso.first);
		return r.with_value(nso.first);
	}
	LOG_DEBUG << "Temporal formula, splitting one DNF clause at a time: "
		<< LOG_FM(fm);

	auto splitter_of_clause = [&](tref clause)
		-> result<std::pair<tref, splitter_type>> {
		result<std::pair<tref, splitter_type>> cr;
		trefs specs = get_cnf_wff_clauses<node>(clause);
		bool good_splitter = false;
		for (tref& spec : specs) {
			bool is_aw = is_child<node>(spec, tau::wff_always);
			// Only always/sometimes conjuncts carry an inner
			// wff at [0].first(); a bare atomic conjunct (e.g.
			// `x = 0` in a clause that has_temp_var through another
			// conjunct) would have its left BF operand spliced back
			// as a formula. Skip anything not temporal-wrapped.
			if (!is_aw && !is_child<node>(spec, tau::wff_sometimes))
				continue;
			auto nso = cr.merge_take(nso_tau_splitter<BAs...>(
					tau::get(spec)[0].first(), st, clause));
			if (!nso.has_value()) return cr;
			auto [splitter, type] = *nso;
			if (type != splitter_type::bad) {
				LOG_DEBUG << "Splitter of the temporal conjunct "
					<< LOG_FM(spec) << ": " << LOG_FM(splitter);
				good_splitter = true;
				splitter = is_aw
					? tau::build_wff_always(splitter)
					: tau::build_wff_sometimes(splitter);
				// Replace the current spec with the good splitter
				spec = splitter;
				break;
			}
		}
		if (good_splitter)
			return cr.with_value(
				std::make_pair(tau::build_wff_and(specs), st));
		else return cr.with_value(
			std::make_pair(tau::_F(), splitter_type::bad));
	};

	// Fm is temporal, therefore the temporal layer is in DNF
	trefs clauses = get_dnf_wff_clauses<node>(fm);
	for (int_t i = 0; i < (int_t) clauses.size(); ++i) {
		// i stays signed for the erase offset below, so the clause
		// subscripts are converted once here.
		const size_t i_pos = static_cast<size_t>(i);
		// First check redundancy between current clause and rest: a
		// clause that implies another one adds no model to fm, so
		// dropping it leaves fm as it is.
		bool is_redundant = false;
		for (size_t j = 0; j < clauses.size(); ++j) {
			if ((size_t) i == j) continue;
			LOG_DEBUG << "Redundancy of the clause, checked against "
				"another clause: " << LOG_FM(clauses[i_pos]);
			auto impl = is_tau_impl<node>(clauses[i_pos], clauses[j]);
			if (!impl.has_value()) {
				// An undecided implication keeps the clause.
				append_rejected_candidate(r, "whether this clause implies "
					"another one is undecided", TAU_TO_STR(clauses[i_pos]),
					std::move(impl).report());
				continue;
			}
			const bool implied = impl.value();
			r.merge(std::move(impl));
			if (implied) {
				LOG_DEBUG << "Clause implies another one, dropped: "
					<< LOG_FM(clauses[i_pos]);
				clauses.erase(clauses.begin() + i);
				--i, is_redundant = true;
				break;
			}
		}
		if (is_redundant) continue;
		auto clause = r.merge_take(splitter_of_clause(clauses[i_pos]));
		if (!clause.has_value()) return r;
		auto [splitter, type] = *clause;
		if (type != splitter_type::bad) {
			// is_splitter compares a temporal split clause with its
			// clause for satisfiability and equivalence only, so the
			// disjunction is checked against fm here. It must imply fm.
			// It is fm again exactly when the other clauses cover what
			// the split left out: they imply the candidate, so fm
			// implies it exactly when the split clause's own clause does.
			trefs split_clauses = clauses;
			split_clauses[i_pos] = splitter;
			tref candidate = tau::build_wff_or(split_clauses);
			auto below = is_tau_impl<node>(candidate, fm);
			if (!below.has_value()) {
				// An undecided implication rejects the candidate.
				append_rejected_candidate(r, "whether the split formula "
					"implies the formula is undecided",
					TAU_TO_STR(splitter), std::move(below).report());
				continue;
			}
			const bool implies = below.value();
			r.merge(std::move(below));
			if (!implies) {
				LOG_DEBUG << "The split of the clause does not imply the "
					"formula, not used: " << LOG_FM(splitter);
				continue;
			}
			auto same = is_tau_impl<node>(clauses[i_pos], candidate);
			if (!same.has_value()) {
				// An undecided implication rejects the candidate.
				append_rejected_candidate(r, "whether the split clause "
					"leaves the formula as it is is undecided",
					TAU_TO_STR(splitter), std::move(same).report());
				continue;
			}
			const bool covered = same.value();
			r.merge(std::move(same));
			if (covered) {
				LOG_DEBUG << "The other clauses cover what the split "
					"of the clause leaves out, not used: "
					<< LOG_FM(splitter);
				continue;
			}
			LOG_DEBUG << "Clause replaced by its splitter: "
				<< LOG_FM(splitter);
			return r.with_value(candidate);
		}
	}
	if (clauses.size() == 1) {
		LOG_DEBUG << "No clause splits, bad splitter on the always part";
		// Conjunct always part with bad splitter
		// If there is no always part, create one
		// The guard goes on the complete formula, not into one always
		// part: another part may cover every model on its own, and the
		// guarded formula would be fm again.
		return r.with_value(tau::build_wff_and(
			temporal_split_guard<node>(fm), fm));
	}
	// No clause left implies another single one, but the others together
	// may still imply it; dropping a clause they do not imply is the
	// splitter for every type, bad included.
	for (size_t k = clauses.size(); k-- > 0;) {
		trefs others = clauses;
		others.erase(others.begin() + static_cast<int_t>(k));
		tref rest = tau::build_wff_or(others);
		LOG_DEBUG << "Clause checked for implication by the others: "
			<< LOG_FM(clauses[k]);
		auto implied = is_tau_impl<node>(clauses[k], rest);
		if (implied.has_value()) {
			const bool keep = implied.value();
			r.merge(std::move(implied));
			if (!keep) {
				LOG_DEBUG << "Clause not implied by the others, "
					<< "dropped as splitter: " << LOG_FM(clauses[k]);
				return r.with_value(rest);
			}
			continue;
		}
		// An undecided implication rejects the candidate.
		append_rejected_candidate(r, "whether the other clauses imply this one "
			"is undecided", TAU_TO_STR(clauses[k]),
			std::move(implied).report());
	}
	// No clause can be dropped: conjunct a bad splitter.
	LOG_DEBUG << "No clause can be dropped, conjoining a bad splitter";
	return r.with_value(tau::build_wff_and(
		temporal_split_guard<node>(fm), fm));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__SPLITTER_TMPL_H__
