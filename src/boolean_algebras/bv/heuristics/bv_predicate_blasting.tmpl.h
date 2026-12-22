// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_PREDICATE_BLASTING_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_PREDICATE_BLASTING_TMPL_H__

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "bv_predicate_blasting"

namespace idni::tau_lang {

/**
 * @brief Extracts the arguments of a bitvector multiplication term.
 *
 * If one child is a bitvector constant, returns (non-constant, constant).
 * Otherwise, returns (nullptr, nullptr).
 *
 * @tparam node Node type
 * @param term The term to analyze
 * @return Pair of (non-constant, constant) or (nullptr, nullptr)
 *
 * @par Example
 * @code{.cpp}
 * // "x * { 6 }:bv[4]" -> (x, { 6 }:bv[4])
 * tref fm = get_nso_rr("x * { 6 }:bv[4] = 0.").value().main->get();
 * tref mul_term = tau::trim(tau::get(fm)[0].first());
 * auto [var, cst] = get_bvmul_arguments<node_t>(mul_term);
 * // tau::get(var).to_str() == "x", tau::get(cst).to_str() == "{ 6 }:bv[4]"
 * @endcode
 */
template <NodeType node>
static std::pair<tref, tref> get_bvmul_arguments(tref term) {
	using tau = tree<node>;

	auto left = tau::get(term).child(0);
	auto right = tau::get(term).child(1);

	if (tref cl = as_bv_constant<node>(left)) return std::make_pair(right, cl);
	if (tref cr = as_bv_constant<node>(right)) return std::make_pair(left, cr);

	// None of the factors is constant, we cannot blast this multiplication.
	return std::make_pair(nullptr, nullptr);
}

/**
 * @brief Extracts the arguments of a bitvector division/modulo or shift term.
 *
 * If the right child is a bitvector constant, returns (left, right).
 * Otherwise, returns (nullptr, nullptr).
 *
 * @tparam node Node type
 * @param term The term to analyze
 * @return Pair of (dividend, divisor) or (nullptr, nullptr)
 *
 * @par Example
 * @code{.cpp}
 * // "x / { 3 }:bv[4]" -> (x, { 3 }:bv[4])
 * tref fm = get_nso_rr("x / { 3 }:bv[4] = 0.").value().main->get();
 * tref div_term = tau::trim(tau::get(fm)[0].first());
 * auto [dividend, divisor] = get_arguments<node_t>(div_term);
 * // tau::get(dividend).to_str() == "x", tau::get(divisor).to_str() == "{ 3 }:bv[4]"
 * @endcode
 */
template <NodeType node>
static std::pair<tref, tref> get_arguments(tref term) {
	using tau = tree<node>;

	auto left = tau::get(term).child(0);
	auto right = tau::get(term).child(1);

	if (tref cr = as_bv_constant<node>(right)) return std::make_pair(left, cr);

	// Divisor/modulo/count is not constant, we cannot blast this division/modulo/shift.
	return std::make_pair(nullptr, nullptr);
}

// Memo for bit_slice, shared across one quantify_aux_vars elimination
// attempt: keyed by (term, bit index).
template<NodeType node>
using bit_slice_memo = std::unordered_map<std::pair<tref, size_t>,
	std::optional<typename tau_term_bdd<node>::ref>>;

/**
 * @brief The bits of one bv variable as BDD decision variables: per bit
 * index, the fresh variable standing for the bit and the bit atom
 * `V & {2^i}` (`bit<node>`) it stands for. `slot` numbers the bv variable
 * among all that ever had bits minted.
 */
struct minted_bits {
	/// The bound on a bit index, and the stride of one bit's id range.
	static constexpr std::uint64_t max_bits = std::uint64_t{1} << 20;
	static constexpr std::uint64_t slots = std::uint64_t{1} << 40;
	size_t slot = 0;
	std::vector<std::pair<tref, tref>> bits;
	void for_each_tref(auto&& f) const {
		for (const auto& [v, a] : bits) f(v), f(a);
	}
};

/**
 * @brief The first @p width bits of the bv variable @p w (trimmed) as
 * decision variables, minted once per (variable, bit) and kept while @p w
 * lives.
 *
 * The BDD library orders variables, so a bit enters a BDD as a fresh
 * variable of its own, mapped back to its atom when the BDD is spelled. Its
 * decimal id makes the library's order (highest id first) BIT-MAJOR: every
 * variable's bit i sits above any bit i+1, and within one bit the variables
 * follow their slots. Requires @p width <= `minted_bits::max_bits`.
 */
template<NodeType node>
static result<const minted_bits*> bit_variables(tref w, size_t width) {
	using tau = tree<node>;
	using table_t = std::unordered_map<tref, minted_bits>;
	static table_t& table = tree<node>::template create_cache<table_t>();
	static size_t next_slot = 0;
	result<const minted_bits*> r;
	auto [it, fresh] = table.try_emplace(w);
	minted_bits& m = it->second;
	if (fresh) m.slot = next_slot++;
	DBG(assert(width <= minted_bits::max_bits
		&& m.slot < minted_bits::slots);)
	const size_t type = tau::get(w).get_ba_type();
	for (size_t i = m.bits.size(); i < width; ++i) {
		const std::uint64_t id = (minted_bits::max_bits - i)
			* minted_bits::slots + (minted_bits::slots - 1 - m.slot);
		TAU_TRY(tref atom, bit<node>(tau::get(tau::bf, w),
			static_cast<int_t>(i)));
		m.bits.emplace_back(tau::build_variable(std::to_string(id), type),
			tau::get(tau::bf, tau::trim(atom)));
	}
	return r.with_value(&m);
}

/// The bits of the bv variables one elimination attempt slices, by variable.
template<NodeType node>
using bit_variables_of = subtree_unordered_map<node, const minted_bits*>;

/**
 * @brief Builds the BDD for a blasted bf term's bit-@p i.
 *
 * Recurses structurally over bf_and/bf_or/bf_xor/bf_neg -- all bitwise, so
 * bit i of the combination is the bdd_and/bdd_or/bdd_xor-via-bdd_and-or/
 * bdd_not of bit i of each operand. At a bv variable leaf, the decision
 * variable is the fresh variable @p vars holds for that bit (see
 * bit_variables), built via from_bit. Combining BDD refs directly, one leaf
 * at a time, keeps every bit a decision variable of its own.
 * At a bv constant leaf, evaluates bit i directly to the T/F terminal.
 * Declines (value holds std::nullopt) on anything else -- casts, unresolved
 * recurrence calls, non-bv content -- rather than guess; a genuine failure
 * (bit<node>'s own nso_rr_apply erroring) is a no-value result instead,
 * its report merged in.
 *
 * Memoized by (t, i): a bvadd/bvsub accumulator's xor chain is shared
 * across every bit position, so naive re-slicing is O(width) per bit,
 * O(width^2) per atom, times O(width) atoms sharing the accumulator --
 * O(width^3) without this.
 *
 * @tparam node Node type
 * @param t The (bf-wrapped) term to slice
 * @param i Bit index (0 = least significant)
 * @param vars The bits of the variables that may be met
 * @param memo (t, i) -> BDD memo
 * @return The bit-i BDD wrapped in std::optional (std::nullopt if t cannot
 * be sliced), or no value at all with an error report on genuine failure
 */
template<NodeType node>
static result<std::optional<typename tau_term_bdd<node>::ref>> bit_slice(
	tref t, size_t i, const bit_variables_of<node>& vars,
	bit_slice_memo<node>& memo)
{
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using ref = typename tbdd::ref;
	using opt_ref = std::optional<ref>;

	result<opt_ref> r;
	if (const auto it = memo.find(std::pair{t, i}); it != memo.end())
		return r.with_value(it->second);
	opt_ref res;
	switch (tau::get(t).get_type()) {
		case tau::bf: {
			TAU_TRY(res, bit_slice<node>(tau::trim(t), i, vars, memo));
			break;
		}
		case tau::bf_and: case tau::bf_or: case tau::bf_xor: {
			const tau& tt = tau::get(t);
			TAU_TRY(auto l, bit_slice<node>(tt.first(), i, vars, memo));
			if (!l) break;
			TAU_TRY(auto rhs, bit_slice<node>(tt.second(), i, vars, memo));
			if (!rhs) break;
			if (tt.is(tau::bf_and)) res = tbdd::bdd_and(*l, *rhs);
			else if (tt.is(tau::bf_or)) res = tbdd::bdd_or(*l, *rhs);
			else res = tbdd::bdd_xor(*l, *rhs);
			break;
		}
		case tau::bf_neg: {
			TAU_TRY(auto c, bit_slice<node>(tau::get(t).first(), i, vars, memo));
			if (c) res = tbdd::bdd_not(*c);
			break;
		}
		case tau::variable: {
			if (auto it = vars.find(t); it != vars.end()
				&& i < it->second->bits.size())
				res = tbdd::from_bit(it->second->bits[i].first);
			break;
		}
		case tau::ba_constant: {
			if (!is_bv_constant<node>(t)) break;
			const auto cte = std::get<bv>(tau::get(t).get_ba_constant());
			if (!cte.isBitVectorValue()) break;
			std::string bv_str = cte.getBitVectorValue();
			if (i >= bv_str.size()) break;
			res = (bv_str[bv_str.size() - 1 - i] == '1') ? tbdd::T : tbdd::F;
			break;
		}
		// the top and the bottom element: every bit 1, every bit 0
		case tau::bf_t: case tau::bf_f: {
			const size_t type = tau::get(t).get_ba_type();
			if (type == 0 || !is_bv_type_family<node>(type)) break;
			TAU_TRY(size_t width, get_bv_width<node>(type));
			if (i >= width) break;
			res = tau::get(t).is(tau::bf_t) ? tbdd::T : tbdd::F;
			break;
		}
		default: break;
	}
	memo.emplace(std::pair{t, i}, res);
	return r.with_value(res);
}

/**
 * @brief Builds a BDD for a blasted WFF whose atoms are bv (dis)equalities.
 *
 * wff_and/wff_or combine via the existing CNF/DNF clause extractors and
 * bdd_and/bdd_or; wff_neg via bdd_not; wff_equiv via
 * bdd_ite(A, B, not B); wff_t/wff_f map to the BDD terminals directly. An
 * atom bf_eq(t1, t2) (which also covers bf_eq_0, always represented as
 * bf_eq(t, 0)) becomes an AND, over every bit i, of NOT(BDD of
 * bit_slice(t1 xor t2, i)) -- "bit i of t1 xor t2 is zero"; bf_neq is the
 * same, negated.
 *
 * Declines (returns std::nullopt) on any atom that is not a bv-typed
 * (dis)equality -- bf_lt/bf_gt/... (div/mod's side conditions; out of v1
 * scope) -- or on any wff node this function does not recognise.
 *
 * @tparam node Node type
 * @param f The (wff-wrapped) formula to build a BDD for
 * @param vars The bits of the variables that may be met (see bit_slice)
 * @param memo bit_slice's memo, shared across the whole call
 * @return The BDD reference, or std::nullopt on decline
 */
template<NodeType node>
static std::optional<typename tau_term_bdd<node>::ref> build_wff_bdd(tref f,
	const bit_variables_of<node>& vars, bit_slice_memo<node>& memo)
{
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using ref = typename tbdd::ref;

	// bitwidth-many negated bit-BDDs ANDed via bdd_and_many rather than
	// folded pairwise with bdd_and: bdd_and_many does a proper multi-way
	// Shannon split (smallest variable across ALL operands at once, with
	// subsumption elimination), which stays tractable in TAU_CACHE-less
	// Debug builds where pairwise bdd_and has no memoization to fall
	// back on.
	auto zero_test = [&](tref t1, tref t2) -> std::optional<ref> {
		if (!is_bv_type_family<node>(tau::get(t1).get_ba_type()))
			return std::nullopt;
		auto bw = get_bv_type_bitwidth<node>(t1);
		// build_wff_bdd stays optional-only, so a genuine get_bv_type_bitwidth
		// failure has no report channel to travel out through here and folds
		// into the same decline an ordinary "cannot slice" is.
		if (!bw.has_value()) return std::nullopt;
		size_t bitwidth = bw.value();
		tref x = tau::build_bf_xor(t1, t2);
		typename tbdd::refs bits;
		bits.reserve(bitwidth);
		for (size_t i = 0; i < bitwidth; ++i) {
			auto s = bit_slice<node>(x, i, vars, memo);
			// build_wff_bdd stays optional-only, so a genuine bit_slice
			// failure has no report channel to travel out through here and
			// folds into the same decline an ordinary "cannot slice" is.
			if (!s.has_value() || !*s) return std::nullopt;
			bits.push_back(tbdd::bdd_not(**s));
		}
		return tbdd::bdd_and_many(std::move(bits));
	};

	switch (tau::get(f).get_type()) {
		case tau::wff: return build_wff_bdd<node>(tau::trim(f), vars, memo);
		case tau::wff_t: return tbdd::T;
		case tau::wff_f: return tbdd::F;
		case tau::wff_and: {
			typename tbdd::refs clauses;
			for (tref c : get_cnf_wff_clauses<node>(f)) {
				auto r = build_wff_bdd<node>(c, vars, memo);
				if (!r) return std::nullopt;
				clauses.push_back(*r);
			}
			return tbdd::bdd_and_many(std::move(clauses));
		}
		case tau::wff_or: {
			typename tbdd::refs clauses;
			for (tref d : get_dnf_wff_clauses<node>(f)) {
				auto r = build_wff_bdd<node>(d, vars, memo);
				if (!r) return std::nullopt;
				clauses.push_back(*r);
			}
			return tbdd::bdd_or_many(std::move(clauses));
		}
		case tau::wff_neg: {
			auto r = build_wff_bdd<node>(tau::get(f).first(), vars, memo);
			if (!r) return std::nullopt;
			return tbdd::bdd_not(*r);
		}
		case tau::wff_equiv: {
			const tau& tf = tau::get(f);
			auto a = build_wff_bdd<node>(tf.first(), vars, memo);
			if (!a) return std::nullopt;
			auto b = build_wff_bdd<node>(tf.second(), vars, memo);
			if (!b) return std::nullopt;
			return tbdd::bdd_ite(*a, *b, tbdd::bdd_not(*b));
		}
		case tau::bf_eq: {
			const tau& tf = tau::get(f);
			return zero_test(tf.first(), tf.second());
		}
		case tau::bf_neq: {
			const tau& tf = tau::get(f);
			auto r = zero_test(tf.first(), tf.second());
			if (!r) return std::nullopt;
			return tbdd::bdd_not(*r);
		}
		default: return std::nullopt;
	}
}

/**
 * @brief Converts a post-elimination BDD back to a WFF (not a term).
 *
 * IMPORTANT: this is deliberately not to_tau_term wrapped as `= 0`. That
 * would be unsound here: to_tau_term conjoins masked leaf terms at the term
 * level, and masked terms of different bit positions have disjoint masks,
 * so their term-AND is identically zero. (Sanity check: phi = "bit 0 of V
 * is 1"; the term route yields bit(V,0) wrapped `= 0`, asserting the
 * opposite.) This instead rebuilds the disjunction of guarded branches at
 * the formula level: for a decision on the bit variable of v = bit(V, i),
 * of mask m, with branches high/low, ( (v=m) && high ) || ( (v=0) && low ),
 * the atoms is_bit_one and is_bit_zero build. Both are equations:
 * `eliminate_block_over_clause` keeps the binder of a bitvector variable
 * over a disequation. Memoized by BDD ref.
 *
 * @tparam node Node type
 * @param x BDD reference to convert
 * @param atom_of The bit atom each bit variable stands for
 * @param mask_of The mask of each bit variable's bit, or nullptr when it
 * has none (the bit is then read as `!(v=0)`)
 * @param memo BDD ref -> wff memo
 * @return The equivalent wff
 */
template<NodeType node>
static tref bdd_to_wff(typename tau_term_bdd<node>::ref x,
	const auto& atom_of, const auto& mask_of,
	std::unordered_map<typename tau_term_bdd<node>::ref, tref>& memo)
{
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;

	if (x == tbdd::T) return _T<node>();
	if (x == tbdd::F) return _F<node>();
	if (const auto it = memo.find(x); it != memo.end()) return it->second;

	const tref var = tbdd::get_var(x);
	tref v = atom_of(var);
	const tref mask = mask_of(var);
	tref hw = bdd_to_wff<node>(tbdd::child(x, true), atom_of, mask_of, memo);
	tref lw = bdd_to_wff<node>(tbdd::child(x, false), atom_of, mask_of,
		memo);

	tref pos = mask ? tau::build_bf_eq(v, mask)
		: tau::build_wff_neg(tau::build_bf_eq_0(v));
	tref neg = tau::build_bf_eq_0(v);
	const tau& hwt = tau::get(hw);
	const tau& lwt = tau::get(lw);
	tref res;
	if (hwt.equals_T() && lwt.equals_F()) res = pos;
	else if (hwt.equals_F() && lwt.equals_T()) res = neg;
	else {
		tref hi = hwt.equals_F() ? _F<node>()
			: hwt.equals_T() ? pos : tau::build_wff_and(pos, hw);
		tref lo = lwt.equals_F() ? _F<node>()
			: lwt.equals_T() ? neg : tau::build_wff_and(neg, lw);
		res = tau::get(hi).equals_F() ? lo
			: tau::get(lo).equals_F() ? hi
			: tau::build_wff_or(hi, lo);
	}
	memo.emplace(x, res);
	return res;
}

/**
 * @brief Counts the unique BDD nodes reachable from @p x.
 *
 * Used as quantify_aux_vars's defensive budget check: a cheap, meaningful
 * proxy for "how big has the running BDD gotten" (as opposed to counting
 * abstract bdd_and/bdd_ex calls, which says little about actual size when
 * TAU_CACHE is off and calls can recurse without memoization).
 *
 * @tparam node Node type
 * @param x BDD reference to measure
 * @param seen Visited-node set (dedupes shared sub-BDDs); pass a fresh one
 *        per top-level call
 * @return Number of unique non-terminal nodes reachable from x
 */
template<NodeType node>
static size_t bdd_node_count(typename tau_term_bdd<node>::ref x,
	std::unordered_set<typename tau_term_bdd<node>::ref>& seen)
{
	using tbdd = tau_term_bdd<node>;
	if (x == tbdd::T || x == tbdd::F) return 0;
	if (!seen.insert(x).second) return 0;
	return 1 + bdd_node_count<node>(tbdd::child(x, true), seen)
		 + bdd_node_count<node>(tbdd::child(x, false), seen);
}

/**
 * @brief Collects the decision variables (bit variables, see bit_variables)
 * reachable from a BDD -- its support.
 *
 * Used by quantify_aux_vars to schedule per-BIT early quantification: a
 * plain visited-node walk, same traversal shape as bdd_node_count, deduping
 * shared sub-BDDs so a diamond-shaped BDD is still linear, not exponential.
 * BDDs here are small (one blasted conjunct at a time), so this stays cheap.
 *
 * @tparam node Node type
 * @param x BDD reference to walk
 * @param support Output set of decision-variable trefs (accumulated)
 * @param seen Visited-node set (dedupes shared sub-BDDs); pass a fresh one
 *        per top-level call
 */
template<NodeType node>
static void collect_bdd_support(typename tau_term_bdd<node>::ref x,
	subtree_set<node>& support,
	std::unordered_set<typename tau_term_bdd<node>::ref>& seen)
{
	using tbdd = tau_term_bdd<node>;
	if (x == tbdd::T || x == tbdd::F) return;
	if (!seen.insert(x).second) return;
	support.insert(tbdd::get_var(x));
	collect_bdd_support<node>(tbdd::child(x, true), support, seen);
	collect_bdd_support<node>(tbdd::child(x, false), support, seen);
}

/**
 * @brief Existentially quantifies the auxiliary variables introduced during
 * blasting on top of subformula.
 *
 * Unlike build_wff_ex_many, the quantifier ids are chosen above any numeric
 * variable occurring in subformula -- bound or free. Operands may contain
 * variables bound by quantifiers outside the atomic being blasted (already
 * renamed to their canonical numeric form), and reusing such an id here
 * would capture them.
 *
 * @tparam node Node type
 * @param vars The auxiliary variables to quantify (innermost last)
 * @param subformula The formula to quantify over
 * @return The quantified formula, or (still a value, never an error) the
 * best fallback reached so far on any of this function's several early-out
 * paths; no value at all only on a genuine internal failure
 *
 * @par Example
 * Internal plumbing of the `*_predicate` functions (`eq_predicate`,
 * `lt_predicate`, ...): it closes over the fresh variables that
 * `atomic_blasting` and the constraints of `bvadd`/`bvsub`/`bvmul`/`bvdiv`/
 * `bvmod` introduce. Given `vars = [v0, v1]` (say the sum of one `bvadd` and
 * its carry, a bitvector whose bit i is the carry into bit i) and a
 * `subformula` whose highest numeric variable id is `5`, it builds
 * `ex v0 (ex v1 (subformula))` and renames `v1` to `6` and `v0` to `7`: the
 * last variable is the innermost and is numbered first. It then eliminates
 * both quantifiers, through `resolve_quantifiers2` or, when that leaves them,
 * bit by bit over the term BDD; when the bit-level elimination declines or
 * passes `bv-blasting-max-nodes`, they stay in the result.
 */
template<NodeType node>
static result<tref> quantify_aux_vars(const trefs& vars, tref subformula) {
	using tau = tree<node>;

	result<tref> r;
	if (vars.empty()) return r.with_value(subformula);
	LOG_TRACE << "quantify_aux_vars/vars: " << LOG_VAL(vars);
	LOG_TRACE << "quantify_aux_vars/subformula: " << LOG_FM(subformula);
	// Free numeric names count too: subformula is a fragment of the
	// formula being blasted, whose other binders' ids are free here.
	int_t id = find_biggest_var_id<node>(subformula);
	subtree_map<node, tref> changes;
	tref res = subformula;
	for (tref v : vars | std::views::reverse) {
		changes.emplace(v, tau::build_variable(std::to_string(++id),
			tau::get(v).get_ba_type()));
		res = tau::build_wff_ex(v, res, false);
	}
	res = rewriter::replace<node>(res, changes);
	// The aux variables just wrapped (carries/borrows/partial products/...)
	// retain a bv BA-type tag but are ordinary Boole-decomposable content --
	// always eliminate/push them here, regardless of nominal bv typing.
	// Scoped to exactly this local wrapping (not the whole formula being
	// blasted), so a still-unresolved, genuinely bv-typed quantifier
	// elsewhere (e.g. a user-level variable `x` still appearing in an
	// unblasted comparison atom like `x = 3`, since it has no arithmetic
	// to blast) is not caught up in it.
	//
	// Uses resolve_quantifiers2's BDD-based elimination directly, not
	// anti_prenex_block's generic Boole decomposition: blasted arithmetic
	// (e.g. XOR-expanded sum/carry constraints) commonly introduces
	// disjunctions and many atoms, and naive atom-by-atom Boole
	// decomposition scales combinatorially with atom count where BDD
	// elimination does not.
	tref result = resolve_quantifiers2<node>(res, eliminability<node>::none());

	// resolve_quantifiers2's fast path only handles a single-atom body;
	// blasted arithmetic's conjunction of carry/definition constraints
	// doesn't match that shape and is returned unchanged, leaving these
	// aux quantifiers stuck. Detect that (any renamed aux variable still
	// wff_ex-bound in the result) and fall back to bit-level BDD
	// elimination: sound because bv[N] is a product of N 2-valued BAs, so
	// eliminating a bv variable is exactly eliminating its bits
	// independently, each a genuine Boolean (Shannon) existential over
	// the registered tau_term_bdd engine.
	subtree_set<node> aux_images;
	for (tref v : vars) aux_images.insert(changes[v]);
	bool stuck = false;
	auto has_stuck_aux = [&](tref m) {
		if (is_child<node>(m, tau::wff_ex) && aux_images.contains(tau::trim2(m)))
			stuck = true;
		return true;
	};
	pre_order<node>(result).visit_unique(has_stuck_aux);
	if (!stuck) {
		LOG_TRACE << "quantify_aux_vars/result: " << LOG_FM(result);
		return r.with_value(result);
	}

	// Collect every bv-typed variable occurring in the renamed body (aux
	// images and any surviving free variables alike) and take each one's
	// bits as BDD decision variables, ranked bit-major/variable-minor (all
	// vars' bit i adjacent) as the library orders them, so a variable
	// narrower than the widest one present is simply absent from the
	// higher ranks.
	tref body = res;
	for (size_t i = 0; i < vars.size(); ++i) body = tau::get(body)[0].second();
	trefs occurring;
	subtree_set<node> seen;
	auto collect_vars = [&](tref m) {
		if (is<node, tau::variable>(m)
			&& is_bv_type_family<node>(tau::get(m).get_ba_type())
			&& seen.insert(m).second)
			occurring.push_back(tau::trim_right_sibling(m));
		return true;
	};
	pre_order<node>(body).visit_unique(collect_vars);
	bit_variables_of<node> bit_vars;
	size_t max_bitwidth = 0;
	for (tref w : occurring) {
		TAU_TRY(size_t bw, get_bv_type_bitwidth<node>(w));
		// wider than the bit ids reach: bail out safely
		if (bw > minted_bits::max_bits) return r.with_value(result);
		TAU_TRY(const minted_bits* bits, bit_variables<node>(w, bw));
		bit_vars.emplace(w, bits);
		max_bitwidth = std::max(max_bitwidth, bw);
	}
	std::ranges::sort(occurring, {}, [&bit_vars](tref w) {
		return bit_vars.at(w)->slot; });
	// Per bit variable: its rank, the variable it is a bit of, its atom,
	// the mask of its bit, and whether that variable is an aux image.
	struct bit_info {
		int_t rank;
		tref owner;
		tref atom;
		tref mask;
		bool aux;
	};
	subtree_unordered_map<node, bit_info> bit_of;
	int_t rank = 0;
	for (size_t i = 0; i < max_bitwidth; ++i)
		for (tref w : occurring)
			if (const auto& bits = bit_vars.at(w)->bits; i < bits.size())
				bit_of.emplace(bits[i].first, bit_info{ rank++, w,
					bits[i].second, bit_mask_cte<node>(i, bits.size()),
					aux_images.contains(w) });

	// Early quantification, at per-BIT granularity: fold the top-level
	// conjuncts in batches (see the batching loop below) instead of
	// building one BDD for the whole (potentially large) conjunction and
	// quantifying everything at the end. Each aux BIT (not whole aux
	// variable) is existentially closed the moment the last conjunct
	// reaching it has been folded in -- sound because pushing an
	// existential past conjuncts whose BDD does not depend on the bound
	// decision variable is a standard equivalence, and each bit(V,i) is
	// itself an independent Boolean (Shannon) decision variable of the
	// registered tau_term_bdd engine. This is what makes chained/nested
	// arithmetic tractable: without it, the whole body's BDD (spanning
	// every carry/borrow bit of every chained bvadd/bvsub at once) blows
	// up.
	//
	// Per-bit (not per-variable) granularity matters: bit i of a
	// bvadd/bvsub carry/borrow variable is only reached by a couple of
	// adjacent conjuncts (ripple structure: conjunct k's BDD touches bits
	// ~k and k+1), so each bit can be closed shortly after its last use,
	// keeping the live BDD frontier short.
	//
	// Conjuncts' BDDs are built once, upfront (the ranks are already
	// fixed), so their actual support -- the decision variables they reach
	// -- is known before conjuncts are ordered into batches. Order: sorted
	// by the HIGHEST rank in each conjunct's support, lowest rank as a
	// tie-break, original position as a final tie-break. Since the ranks
	// are bit-major (all variables' bit i before any variable's bit i+1),
	// sorting by highest support rank tracks chain adjacency: a
	// conjunct touching only bit i sorts near other bit-i/(i+1)
	// conjuncts, and a wide-spanning conjunct sorts after every conjunct
	// that could still shorten its support once folded in.
	trefs conjuncts = get_cnf_wff_clauses<node>(body);
	if (conjuncts.empty()) conjuncts.push_back(body);

	bit_slice_memo<node> slice_memo;
	using tbdd = tau_term_bdd<node>;
	std::vector<typename tbdd::ref> conjunct_bdds;
	conjunct_bdds.reserve(conjuncts.size());
	for (tref c : conjuncts) {
		auto cbdd = build_wff_bdd<node>(c, bit_vars, slice_memo);
		if (!cbdd) { // decline path: keep today's result
			LOG_DEBUG << "Conjunct has no bit-level BDD, aux quantifiers "
				"left in place: " << LOG_FM(c);
			return r.with_value(result);
		}
		conjunct_bdds.push_back(*cbdd);
	}
	std::vector<subtree_set<node>> supports(conjuncts.size());
	for (size_t k = 0; k < conjuncts.size(); ++k) {
		std::unordered_set<typename tbdd::ref> seen;
		collect_bdd_support<node>(conjunct_bdds[k], supports[k], seen);
	}

	const int_t no_bit = rank; // sorts last
	std::vector<std::tuple<int_t, int_t, size_t>> ranked;
	ranked.reserve(conjuncts.size());

	// Branch-aware conjunct grouping. Global rank-only order interleaves
	// independent aux-var chains bit-by-bit (the ranks are bit-major across
	// ALL occurring variables), so a shared producer feeding two
	// downstream consumer chains keeps BOTH chains' carry/borrow bits
	// simultaneously live for most of the fold -- `running` then carries
	// their joint state, which is what grows geometrically. Fix: identify
	// which aux var each conjunct "defines" -- the aux bit with the
	// highest rank in its support, sound because a recurrence
	// conjunct's output bit always outranks its inputs (bit-major: a
	// higher bit index always outranks any bit at a lower or equal
	// index) -- group conjuncts by that owner, and schedule whole groups
	// in producer-before-consumer (topological) order so one chain
	// retires before an unrelated one starts, instead of interleaving.
	// Within a group, and among ungrouped (no-aux) conjuncts, the
	// highest-rank-first order is kept unchanged.
	//
	// This only changes the SCHEDULE (a permutation of conjuncts);
	// last_use_bit/elim_at below are recomputed from whatever order
	// results, so soundness never depends on this order being a "good"
	// one -- only correctness-relevant property is that it is total,
	// which any permutation satisfies.
	std::vector<int_t> max_rank_of(conjuncts.size()), min_rank_of(conjuncts.size());
	std::vector<tref> owner_of(conjuncts.size(), nullptr);
	for (size_t k = 0; k < conjuncts.size(); ++k) {
		int_t max_rank = -1, min_rank = no_bit, aux_max_rank = -1;
		tref aux_owner = nullptr;
		for (tref b : supports[k]) {
			const bit_info& bi = bit_of.at(b);
			max_rank = std::max(max_rank, bi.rank);
			min_rank = std::min(min_rank, bi.rank);
			if (bi.aux && bi.rank > aux_max_rank) {
				aux_max_rank = bi.rank;
				aux_owner = bi.owner;
			}
		}
		if (supports[k].empty()) max_rank = min_rank = no_bit;
		max_rank_of[k] = max_rank;
		min_rank_of[k] = min_rank;
		owner_of[k] = aux_owner; // nullptr: conjunct defines/uses no aux var
	}

	// Group conjuncts by owner; group_order_seen keeps first-seen order
	// for a deterministic DFS start order below.
	subtree_unordered_map<node, std::vector<size_t>> groups;
	std::vector<tref> group_order_seen;
	std::vector<size_t> ungrouped;
	for (size_t k = 0; k < conjuncts.size(); ++k) {
		if (tref o = owner_of[k]; o) {
			if (!groups.contains(o)) group_order_seen.push_back(o);
			groups[o].push_back(k);
		} else ungrouped.push_back(k);
	}

	// Producer -> consumer edges: group g depends on every other aux var
	// whose bits g's own conjuncts reference -- but only those that are
	// themselves a real group (own at least one conjunct as their
	// argmax-rank owner). An aux var can be referenced via a bit's owner
	// without ever being any conjunct's argmax owner (e.g. its own
	// defining conjunct's argmax happens to be a different, more
	// downstream aux var's bit) -- such a var has no conjuncts of its
	// own to schedule as a block, so it is not a DFS/finish_order node;
	// skipping it here is what keeps groups.at(g) below total.
	subtree_unordered_map<node, trefs> deps;
	for (tref g : group_order_seen) {
		subtree_set<node> d;
		for (size_t k : groups.at(g))
			for (tref b : supports[k])
				if (const bit_info& bi = bit_of.at(b); bi.aux)
					if (tref o = bi.owner; o != g && groups.contains(o))
						d.insert(o);
		deps.emplace(g, trefs(d.begin(), d.end()));
	}

	// Iterative DFS topological sort (dependencies finish before the
	// group that depends on them): a group is appended to finish_order
	// only after every group it depends on already is, which keeps each
	// chain's own conjuncts contiguous and orders whole chains
	// producer-before-consumer.
	std::vector<tref> finish_order;
	subtree_set<node> visited;
	for (tref start : group_order_seen) {
		if (visited.contains(start)) continue;
		std::vector<std::pair<tref, size_t>> stack;
		stack.emplace_back(start, 0);
		visited.insert(start);
		while (!stack.empty()) {
			auto& [g, idx] = stack.back();
			const trefs* dl = nullptr;
			if (auto it = deps.find(g); it != deps.end()) dl = &it->second;
			if (dl && idx < dl->size()) {
				tref d = (*dl)[idx];
				++idx;
				if (visited.insert(d).second) stack.emplace_back(d, 0);
			} else {
				finish_order.push_back(g);
				stack.pop_back();
			}
		}
	}

	auto by_rank = [&](size_t a, size_t b) {
		return std::tie(max_rank_of[a], min_rank_of[a])
			< std::tie(max_rank_of[b], min_rank_of[b]);
	};
	auto append_sorted = [&](std::vector<size_t> idxs) {
		std::stable_sort(idxs.begin(), idxs.end(), by_rank);
		for (size_t k : idxs)
			ranked.emplace_back(max_rank_of[k], min_rank_of[k], k);
	};
	for (tref g : finish_order) append_sorted(groups.at(g));
	append_sorted(ungrouped);

	// Last conjunct (in the sorted/fold order) whose support reaches each
	// aux bit -- that's when it becomes safe to existentially close that
	// bit. Only aux-variable images' bits are ever tracked here, so
	// free-variable bits are never targeted for elimination. A bit absent
	// from every conjunct's support has nothing to eliminate: the BDD
	// never mentions it in the first place.
	std::unordered_map<tref, size_t> last_use_bit;
	for (size_t j = 0; j < ranked.size(); ++j) {
		size_t k = std::get<2>(ranked[j]);
		for (tref b : supports[k])
			if (bit_of.at(b).aux) last_use_bit[b] = j;
	}
	std::vector<trefs> elim_at(ranked.size());
	for (const auto& [b, j] : last_use_bit) elim_at[j].push_back(b);

	// Defensive budget, `bv_blasting_max_nodes` unique BDD nodes (500k by
	// default; 0 = unlimited). TAU_CACHE is off in Debug
	// (project convention), so bdd_and/bdd_ex recursion has no memo to
	// fall back on if the live frontier turns out bigger than expected
	// for some formula shape early quantification doesn't help with, while
	// the size check itself (a bounded traversal) stays cheap below that
	// ceiling. Exceeding it aborts to the same fallback a decline uses --
	// the path must be structurally unable to hang, not just fast in the
	// common case.
	const size_t node_budget = bv_blasting_max_nodes
		? bv_blasting_max_nodes : std::numeric_limits<size_t>::max();
	std::unordered_set<typename tbdd::ref> size_scratch;
	auto node_count_of = [&](typename tbdd::ref x) {
		size_scratch.clear();
		return bdd_node_count<node>(x, size_scratch);
	};
	// Cache of `running`'s own node count, refreshed only when it matters
	// rather than on every batch (per-bit scheduling reassigns `running`
	// every loop iteration, so a real bdd_node_count scan on every change
	// would itself dominate wall time):
	//  - periodically (every RESCAN_EVERY_BATCHES batches), so a
	//    systematic gap between the cheap additive estimate and
	//    bdd_and_many's actual (possibly non-additive, due to internal
	//    sharing/cancellation) result size cannot silently accumulate
	//    past the budget between true-ups;
	//  - as soon as the estimate gets within RESCAN_HEADROOM_FRACTION of
	//    the budget, so the expensive-but-exact check is available with
	//    margin before a true overrun, when it matters most.
	// Between true-ups, `running_nodes` is simply set to the cheap
	// additive estimate (already gated at <= node_budget by the pre-fold
	// decline below), which keeps the pre-fold estimate for the next
	// batch reasonably accurate without paying for a real scan.
	constexpr size_t RESCAN_EVERY_BATCHES = 8;
	constexpr double RESCAN_HEADROOM_FRACTION = 0.5;
	size_t running_nodes = 0;
	size_t batches_since_rescan = 0;
	// Always-exact rescan: used as the backstop itself, and after every
	// aux-bit elimination (bdd_ex), whose effect on BDD size has no cheap
	// additive proxy the way bdd_and_many's operands do.
	auto rescan = [&](typename tbdd::ref x) {
		running_nodes = node_count_of(x);
		batches_since_rescan = 0;
		return running_nodes;
	};
	auto over_budget = [&](typename tbdd::ref x) {
		return rescan(x) > node_budget;
	};
	// Amortized post-fold check: `estimate` is the same additive estimate
	// already computed pre-fold for this batch (see new_members_estimate
	// below), reused here as a cheap stand-in for `x`'s true node count.
	auto over_budget_after_fold = [&](typename tbdd::ref x, size_t estimate) {
		if (batches_since_rescan + 1 >= RESCAN_EVERY_BATCHES ||
			estimate >= size_t(static_cast<double>(node_budget)
				* RESCAN_HEADROOM_FRACTION))
			return rescan(x) > node_budget;
		running_nodes = estimate;
		++batches_since_rescan;
		return false;
	};
	// Pre-emptive budget: `over_budget(running)` below only fires AFTER
	// bdd_and_many has already paid for the fold. Estimate the cost from
	// running's cached size plus this batch's NEW members only (each
	// counted independently -- cheap, bounded traversals, no aliasing
	// assumed) and decline before spending that time if it already looks
	// too big; the post-call check stays as the backstop for folds whose
	// RESULT balloons past what the operands alone predicted.
	auto new_members_estimate = [&](const typename tbdd::refs& new_members) {
		size_t total = running_nodes;
		for (auto& b : new_members) total += node_count_of(b);
		return total;
	};

	// Multiway batching: instead of folding conjuncts into `running` one
	// bdd_and at a time, gather every consecutive conjunct up to (and
	// including) the next one that triggers an elimination into a single
	// batch, and combine `running` with the whole batch via bdd_and_many
	// in one call -- bdd_and_many's multi-way Shannon split (smallest
	// variable across ALL operands at once, with subsumption elimination)
	// does far less redundant work than the same result built through
	// repeated pairwise bdd_and. Mirrors the same fix already applied to
	// zero_test's per-bit ANDing above. Batches may now be a single
	// conjunct (or a small handful) -- that is the point of per-bit
	// scheduling: the frontier between elimination points is meant to
	// stay short.
	//
	// A batch boundary must fall exactly at elim_at[j]: eliminating an aux
	// bit is only sound once the last conjunct reaching it (per the
	// last_use_bit computation above) is already folded into `running`,
	// so that conjunct must be the LAST member of the batch immediately
	// preceding the elimination -- the next batch starts right after it.
	typename tbdd::ref running = tbdd::T;
	size_t batch_start = 0;
	for (size_t j = 0; j < ranked.size(); ++j) {
		if (elim_at[j].empty() && j + 1 < ranked.size())
			continue; // extend the batch; not yet at a boundary or the end
		typename tbdd::refs batch;
		batch.reserve(j - batch_start + 2);
		batch.push_back(running);
		typename tbdd::refs new_members;
		new_members.reserve(j - batch_start + 1);
		for (size_t m = batch_start; m <= j; ++m) {
			auto c = conjunct_bdds[std::get<2>(ranked[m])];
			batch.push_back(c);
			new_members.push_back(c);
		}
		size_t estimate = new_members_estimate(new_members);
		if (estimate > node_budget) {
			LOG_DEBUG << "Bit-level elimination over bv-blasting-max-nodes "
				"(estimated before the fold), aux quantifiers left in place: "
				<< LOG_VAL(estimate);
			return r.with_value(result);
		}
		running = tbdd::bdd_and_many(std::move(batch));
		if (over_budget_after_fold(running, estimate)) {
			LOG_DEBUG << "Bit-level elimination over bv-blasting-max-nodes "
				"after a fold, aux quantifiers left in place: "
				<< LOG_VAL(running_nodes);
			return r.with_value(result);
		}
		if (!elim_at[j].empty()) {
			running = tbdd::bdd_ex(running, elim_at[j]);
			if (over_budget(running)) {
				LOG_DEBUG << "Bit-level elimination over bv-blasting-max-nodes "
					"after eliminating aux bits, aux quantifiers left in "
					"place: " << LOG_VAL(running_nodes);
				return r.with_value(result);
			}
		}
		batch_start = j + 1;
	}
	std::unordered_map<typename tbdd::ref, tref> wff_memo;
	auto atom_of = [&bit_of](tref b) { return bit_of.at(b).atom; };
	auto mask_of = [&bit_of](tref b) { return bit_of.at(b).mask; };
	tref eliminated = bdd_to_wff<node>(running, atom_of, mask_of, wff_memo);
	LOG_TRACE << "quantify_aux_vars/eliminated: " << LOG_FM(eliminated);
	return r.with_value(eliminated);
}

/**
 * @brief Performs predicate blasting for bitvector terms.
 *
 * Traverses the term, replacing supported bitvector operations with existentially
 * quantified variables and predicates.
 *
 * @tparam node Node type
 * @param term The term to blast
 * @param changes Map of subtree replacements
 * @param vars Vector to collect introduced variables
 * @return The pair (constraint, rewritten term): the constraint conjoins the
 * definitions of the fresh variables (null when the term has no arithmetic
 * to blast), the rewritten term has each blasted operation replaced by its
 * variable; both null when an operation declines to blast; no value, with
 * an error report, on failure
 *
 * @par Example
 * @code{.cpp}
 * // Called by every *_predicate function to resolve embedded arithmetic
 * // before the top-level comparison itself is handled; see @ref lt_predicate
 * // and @ref bvadd for the arithmetic this rewrites in practice.
 * tref fm = get_nso_rr(
 *     "ex x (x = { 3 }:bv[4] && x + { 5 }:bv[4] = { 8 }:bv[4]).").value().main->get();
 * tref blasted = bv_predicate_blasting<node_t>(fm).value_or(nullptr);
 * CHECK( tau::get(normalizer<node_t>(blasted).value_or(nullptr)).equals_T() );
 * @endcode
 */
template<NodeType node>
static result<std::pair<tref /* predicate */, tref /* transformed */>> atomic_blasting(tref term, trefs& vars, subtree_map<node, tref>& changes) {
	using tau = tree<node>;
	using ret_t = std::pair<tref, tref>;

	tref predicate = nullptr;
	result<ret_t> r;

	// The walk below replaces each operation by a fresh variable, and the
	// caller constrains and quantifies that variable outside the atom. That
	// is wrong for an operation under fex or fall. In `fex y (x + y)` the
	// constraint reads y outside its binder, where y is free. In
	// `fex y (y & (x + 1))` the fresh variable stays under the binder, and
	// the steps after blasting split on it there. Both answered F for valid
	// formulas. Such an atom is declined, so the formula is not blasted.
	auto is_rewritten = [](tref n) {
		switch (tau::get(n).get_type()) {
			case tau::bf_add: case tau::bf_sub: case tau::bf_mul:
			case tau::bf_div: case tau::bf_mod: case tau::bf_shl:
			case tau::bf_shr: case tau::bf_min: case tau::bf_max:
			case tau::bf_cast: return true;
			default: return false;
		}
	};
	auto binder_with_operation = [&is_rewritten](tref n) {
		return is_functional_quantifier<node>(n)
			&& tau::get(n).find_top(is_rewritten) != nullptr;
	};
	if (tau::get(term).find_top(binder_with_operation)) {
		r.warning("bv predicate blasting: an operation under fex or "
			"fall, declining to blast");
		return r.with_value(ret_t{ nullptr, nullptr });
	}

	// A floating-point operation has no predicate over masks here: the bits
	// and the solver read its circuit (floating_point/float_core.h).
	if (tau::get(term).find_top(is<node, tau::bf_float_op>))
		return r.with_value(ret_t{ nullptr, nullptr });

	auto type_id = tau::get(term).get_ba_type();

	// Traversal control only, set directly from each step's own outcome
	// (merge_take's optional, or a local decline condition) -- never
	// derived by reading r's report back. Same abort shape as HEAD; the
	// report carries the reason, not the decision.
	bool unresolved = false;

	// The result variable of an operation must carry that operation's own BA
	// type, not the atomic's. Under a width-changing cast the two differ:
	// for `(bv[4]) (a + b) = c` with `a, b : bv[8]` the atomic is bv[4], so
	// the addend's result variable would be 4 bits wide while `bvadd`
	// derives its bit count from the 8-bit augend, and the constraint mixes
	// two widths (cvc5 raises "Subexpressions must have the same type").
	// The atomic's type stays as the fallback for an untyped operation node.
	auto result_type_of = [type_id](tref t) {
		size_t t_id = tau::get(t).get_ba_type();
		return t_id ? t_id : type_id;
	};

	// Operands may have been replaced by fresh variables already (post-order
	// traversal blasts inner operations first), so resolve them through the
	// changes map, defaulting to the original subtree.
	//
	// `changes` is keyed by the *bare* operation node, while every probe
	// passes the parent's child, which the grammar wraps in a `bf`
	// (`bf_add => bf '+' bf`). The key is therefore trimmed on lookup, and
	// the fresh variable re-wrapped on a hit, so the operand shape a caller
	// gets back is the same either way. Probing with the wrapped child never
	// matched, which left the outer constraint built over the raw inner
	// arithmetic term instead of the inner fresh variable.
	auto lookup = [&changes](tref c) -> tref {
		auto it = changes.find(tau::trim(c));
		return it != changes.end() ? tau::get(tau::bf, it->second) : c;
	};

	// Conjoin a new constraint into the accumulated predicate. merge_take
	// always folds the child's report into r, so a genuine nso_rr_apply
	// failure travels out with it already explained; a value-less decline
	// gets its own note here since the child left none.
	auto conjoin = [&](result<tref> current) {
		auto v = r.merge_take(std::move(current));
		if (!v) { unresolved = true; return; } // failure: child's report already merged
		if (!*v) {
			r.warning("bv predicate blasting: an arithmetic sub-term "
				"declined to blast");
			unresolved = true;
			return;
		}
		predicate = predicate
			? build_wff_and<node>(predicate, *v)
			: *v;
	};

	auto f = [&](tref t) {
		auto nt = tau::get(t).get_type();
		// Each hoisted intermediate must be typed from ITS OWN subterm's
		// width, not a single width shared across the whole atom: a
		// widened "truncating assignment" atom (o = ...) resets its own
		// ba_type back to base_w via the outer cast while everything
		// inside that cast still runs at the wider, per-subterm W (the
		// amended D2/D3 widening rule) -- t is exactly that subterm here,
		// already retyped to its own correct width by widen_bv_arithmetic.
		//
		// For a tree the widening pass never touched, the per-subterm type
		// usually IS the atom's own type (type inference unifies every
		// operand of an atom to one width), so this reads as an identity
		// change there -- but not universally: a user-written cast around
		// arithmetic is a type boundary, so subterms on either side of it
		// genuinely differ in width, and taking the width from the subterm
		// fixes a latent width bug in exactly those atoms, widening mode
		// or not.
		auto type_id = tau::get(t).get_ba_type();

		switch (nt) {
			case tau::bf_add: case tau::bf_sub: {
				auto result = build_variable<node>(result_type_of(t));
				auto bf_result = tau::get(tau::bf, result);
				auto left = lookup(tau::get(t).child(0));
				auto right = lookup(tau::get(t).child(1));
				vars.push_back(result);
				changes[t] = result;
				conjoin((nt == tau::bf_add)
					? bvadd<node>(left, right, bf_result, vars)
					: bvsub<node>(left, right, bf_result, vars));
				break;
			}
			case tau::bf_shl: case tau::bf_shr: {
				auto [shiftand_raw, count] = get_arguments<node>(t);
				if (!count) {
					r.warning("bv predicate blasting: shift amount is not "
						"a bitvector constant, declining to blast");
					unresolved = true; break;
				}
				auto shiftand = lookup(shiftand_raw);
				auto shifted = tau::build_variable(result_type_of(t));
				auto bf_shifted = tau::get(tau::bf, shifted);
				vars.push_back(shifted);
				changes[t] = shifted;
				conjoin((nt == tau::bf_shl)
					? bvshl<node>(shiftand, count, bf_shifted)
					: bvshr<node>(shiftand, count, bf_shifted));
				break;
			}
			case tau::bf_mul: {
				auto [factor_raw, constant] = get_bvmul_arguments<node>(t);
				if (!constant) {
					r.warning("bv predicate blasting: bvmul has no "
						"constant factor, declining to blast");
					unresolved = true; break;
				}
				auto factor = lookup(factor_raw);
				auto product = tau::build_variable(result_type_of(t));
				auto bf_product = tau::get(tau::bf, product);
				vars.push_back(product);
				changes[t] = product;
				conjoin(bvmul<node>(factor, constant, bf_product, vars));
				break;
			}
			case tau::bf_div: case tau::bf_mod: {
				auto [dividend_raw, divisor] = get_arguments<node>(t);
				if (!divisor) {
					r.warning("bv predicate blasting: divisor/modulus is "
						"not a bitvector constant, declining to blast");
					unresolved = true; break;
				}
				auto dividend = lookup(dividend_raw);
				auto result = tau::build_variable(result_type_of(t));
				auto bf_result = tau::get(tau::bf, result);
				vars.push_back(result);
				changes[t] = result;
				conjoin((nt == tau::bf_mod)
					? bvmod<node>(dividend, divisor, bf_result, vars)
					: bvdiv<node>(dividend, divisor, bf_result, vars));
				break;
			}
			case tau::bf_cast: {
				auto child = tau::get(t).child(0);
				auto src = lookup(child);
				// The cast's target width IS this subterm's own width,
				// i.e. exactly the type_id computed above -- no separate
				// lookup needed.
				auto result = tau::build_variable(type_id);
				auto bf_result = tau::get(tau::bf, result);
				// Each width is checked on its own: two independent
				// failures must not compare equal and be read as a
				// same-size cast (f returns bool, so no TAU_TRY here).
				auto src_width = r.merge_take(get_bv_type_bitwidth<node>(src));
				if (!src_width) { unresolved = true; break; }
				auto target_width = r.merge_take(get_bv_type_bitwidth<node>(result));
				if (!target_width) { unresolved = true; break; }
				// Same-size cast: just substitute with the source.
				// src is a bf node while t (bf_cast) sits under a bf
				// wrapper, so strip the bf level to avoid bf { bf {..} }.
				if (*src_width == *target_width) {
					changes[t] = tau::trim(src);
					break;
				}
				// Different sizes: introduce variable and predicate
				vars.push_back(result);
				changes[t] = result;
				conjoin(bvcast<node>(src, bf_result));
				break;
			}
			case tau::bf_min: case tau::bf_max: {
				auto left = lookup(tau::get(t).child(0));
				auto right = lookup(tau::get(t).child(1));
				auto result = tau::build_variable(result_type_of(t));
				auto bf_result = tau::get(tau::bf, result);
				vars.push_back(result);
				changes[t] = result;
				conjoin((nt == tau::bf_min)
					? bvmin<node>(left, right, bf_result)
					: bvmax<node>(left, right, bf_result));
				break;
			}
			// Nand, nor and xnor are treated in the hooks so we never get those
			// cases at this point.
			default: {

				break;
			}
		}
		// The visitor contract is: return true to continue the traversal,
		// false to abort it (we only abort once a subterm is unresolved).
		return !unresolved;
	};

	post_order<node>(term).search_unique(f);
	// A failed step left its error in r, which goes out without a value; a
	// decline gives the null pair.
	if (r.has_error()) return r;
	if (unresolved) return r.with_value(ret_t{ nullptr, nullptr });
	// We reconstruct the original bf and wrap it
	auto modified = rewriter::replace<node>(term, changes);
	return r.with_value(ret_t{ predicate, modified });
}

/**
 * @internal
 * @brief Blasts an atomic comparison whose top-level relation itself needs
 * no per-bit decomposition (equality/inequality), only its arithmetic
 * sub-terms do.
 *
 * Runs `atomic_blasting` to rewrite any embedded arithmetic (e.g. `x+1`)
 * into a fresh variable plus a conjoined constraint, then returns the
 * (possibly unchanged) comparison conjoined with that constraint,
 * existentially quantifying the fresh auxiliary variables. Shared plumbing
 * for `eq_predicate` and `neq_predicate`.
 * @tparam node Tree node type.
 * @param atomic The atomic `=`/`!=` comparison to blast.
 * @param complement Whether to blast the other relation, `!=` for `=` and
 * `=` for `!=`, of the same operands.
 * @return The blasted predicate; a null tree when the atom declines to
 * blast; no value, with an error report, on failure.
 *
 * @par Example
 * @code{.cpp}
 * // "x + { 1 }:bv[4] = { 5 }:bv[4]": the embedded addition is blasted into
 * // a fresh variable constrained by bvadd, conjoined with the equality.
 * tref fm = get_nso_rr(
 *     "x + { 1 }:bv[4] = { 5 }:bv[4].").value().main->get();
 * tref atomic = tau::trim(tau::get(fm)[0].get());
 * tref res = keep_comparison_predicate<node_t>(atomic).value_or(nullptr);
 * CHECK( res != nullptr );
 * @endcode
 * @endinternal
 */
template<NodeType node>
static result<tref> keep_comparison_predicate(tref atomic,
	bool complement = false)
{
	using tau = tree<node>;

	subtree_map<node, tref> changes;
	trefs vars;
	result<tref> r;
	TAU_TRY(auto blasting, atomic_blasting<node>(atomic, vars, changes));
	auto [predicate, blasted] = blasting;
	if (!blasted) return r.with_value(nullptr);

	// If the atomic contains no blastable arithmetic, predicate is null and
	// the (unchanged) atomic itself is the result. Its complement is the
	// other relation; a comparison the hooks folded is negated instead.
	auto wff_blasted = tau::get(tau::wff, blasted);
	if (const auto& cmp = tau::get(blasted); complement)
		wff_blasted = cmp.is(tau::bf_eq)
			? tau::build_bf_neq(cmp.child(0), cmp.child(1))
			: cmp.is(tau::bf_neq)
			? tau::build_bf_eq(cmp.child(0), cmp.child(1))
			: tau::build_wff_neg(wff_blasted);
	TAU_TRY(auto quantified, quantify_aux_vars<node>(vars, predicate
		? tau::build_wff_and(predicate, wff_blasted)
		: wff_blasted));
	return r.with_value(quantified);
}

/**
 * @brief Blasts an equality predicate over bitvectors.
 *
 * @tparam node Node type
 * @param atomic The atomic equality predicate
 * @return The blasted predicate; a null tree when the atom declines to
 * blast; no value, with an error report, on failure
 *
 * @par Example
 * @code{.cpp}
 * // Dispatched for "=" atoms by wff_predicate_blasting (see bf_eq case);
 * // exercised e.g. by "x + { 5 }:bv[4] = { 8 }:bv[4]" (see
 * // src/boolean_algebras/bv/tests/test_integration-heuristics-bv_predicate_blasting.cpp).
 * tref fm = get_nso_rr(
 *     "ex x (x = { 3 }:bv[4] && x + { 5 }:bv[4] = { 8 }:bv[4]).").value().main->get();
 * tref blasted = bv_predicate_blasting<node_t>(fm).value_or(nullptr);
 * CHECK( tau::get(normalizer<node_t>(blasted).value_or(nullptr)).equals_T() );
 * @endcode
 */
template<NodeType node>
static result<tref> eq_predicate(tref atomic) {
	return keep_comparison_predicate<node>(atomic);
}

/**
 * @brief Blasts an inequality predicate over bitvectors.
 *
 * @tparam node Node type
 * @param atomic The atomic inequality predicate
 * @return The blasted predicate; a null tree when the atom declines to
 * blast; no value, with an error report, on failure
 *
 * @par Example
 * @code{.cpp}
 * // Dispatched for "!=" atoms; x != x is never satisfiable (see
 * // src/boolean_algebras/bv/tests/test_integration-heuristics-bv_predicate_blasting.cpp).
 * tref fm = get_nso_rr("ex x x:bv[4] != x:bv[4].").value().main->get();
 * tref blasted = bv_predicate_blasting<node_t>(fm).value_or(nullptr);
 * CHECK( tau::get(normalizer<node_t>(blasted).value_or(nullptr)).equals_F() );
 * @endcode
 */
template<NodeType node>
static result<tref> neq_predicate(tref atomic) {
	return keep_comparison_predicate<node>(atomic);
}

/// @internal The order an ordering atom asserts of its left operand against
/// its right one; a negated ordering asserts the complementary order.
enum class bv_order { lt, gt, lteq, gteq };

/**
 * @internal
 * @brief Blasts an ordering atom over bitvectors in the order @p order.
 *
 * `atomic_blasting` rewrites the arithmetic of @p atomic, and the two
 * operands it leaves are compared through the `_bvlt` recurrence, either
 * way round; a non-strict order adds their equality as a disjunct. Every
 * order stays a positive recurrence: negated, the recurrence would test the
 * bits of a quantified operand in disequations, and
 * `eliminate_block_over_clause` keeps the binder of a bitvector variable
 * over a disequation.
 *
 * @tparam node Node type
 * @param atomic The ordering atom
 * @param order The order it asserts
 * @return The blasted predicate; a null tree when the atom declines to
 * blast; no value, with an error report, on failure
 * @endinternal
 */
template<NodeType node>
static result<tref> ordering_predicate(tref atomic, bv_order order) {
	using tau = tree<node>;

	subtree_map<node, tref> changes;
	trefs vars;
	result<tref> r;

	TAU_TRY(auto blasting, atomic_blasting<node>(atomic, vars, changes));
	auto [predicate, blasted] = blasting;
	if (!blasted) return r.with_value(nullptr);

	auto left = tau::get(blasted).child(0);
	auto right = tau::get(blasted).child(1);
	const bool greater = order == bv_order::gt || order == bv_order::gteq;
	TAU_TRY(auto applied, greater ? bvgt<node>(left, right)
		: bvlt<node>(left, right));
	if (!applied) return r.with_value(nullptr);
	if (order == bv_order::lteq || order == bv_order::gteq)
		applied = tau::build_wff_or(applied, tau::build_bf_eq(left, right));

	TAU_TRY(auto quantified, quantify_aux_vars<node>(vars, predicate
		? tau::build_wff_and(predicate, applied)
		: applied));
	return r.with_value(quantified);
}

/**
 * @brief Blasts a less-than predicate over bitvectors.
 *
 * @tparam node Node type
 * @param atomic The atomic less-than predicate
 * @return The blasted predicate; a null tree when the atom declines to
 * blast; no value, with an error report, on failure
 *
 * @par Example
 * @code{.cpp}
 * // Dispatched for "<" atoms, delegating to bvlt after atomic_blasting
 * // resolves any embedded arithmetic (see
 * // src/boolean_algebras/bv/tests/test_integration-heuristics-bv_predicate_blasting.cpp).
 * tref fm = get_nso_rr(
 *     "ex x (x = { 2 }:bv[2] && x < { 3 }:bv[2]).").value().main->get();
 * tref blasted = bv_predicate_blasting<node_t>(fm).value_or(nullptr);
 * CHECK( tau::get(normalizer<node_t>(blasted).value_or(nullptr)).equals_T() );
 * @endcode
 */
template<NodeType node>
static result<tref> lt_predicate(tref atomic) {
	return ordering_predicate<node>(atomic, bv_order::lt);
}

/**
 * @brief Blasts a greater-than predicate over bitvectors.
 *
 * @tparam node Node type
 * @param atomic The atomic greater-than predicate
 * @return The blasted predicate; a null tree when the atom declines to
 * blast; no value, with an error report, on failure
 *
 * @par Example
 * @code{.cpp}
 * // Dispatched for ">" atoms; x > x is never satisfiable (see
 * // src/boolean_algebras/bv/tests/test_integration-heuristics-bv_predicate_blasting.cpp).
 * tref fm = get_nso_rr("ex x x:bv[4] > x:bv[4].").value().main->get();
 * tref blasted = bv_predicate_blasting<node_t>(fm).value_or(nullptr);
 * CHECK( tau::get(normalizer<node_t>(blasted).value_or(nullptr)).equals_F() );
 * @endcode
 */
template<NodeType node>
static result<tref> gt_predicate(tref atomic) {
	return ordering_predicate<node>(atomic, bv_order::gt);
}

/**
 * @brief Blasts a less-than-or-equal predicate over bitvectors.
 *
 * @tparam node Node type
 * @param atomic The atomic less-than-or-equal predicate
 * @return The blasted predicate; a null tree when the atom declines to
 * blast; no value, with an error report, on failure
 *
 * @par Example
 * @code{.cpp}
 * // Dispatched for "<=" atoms: 2 <= 3 for 2-bit bitvectors (see
 * // src/boolean_algebras/bv/tests/test_integration-heuristics-bv_predicate_blasting.cpp).
 * tref fm = get_nso_rr(
 *     "ex x (x = { 2 }:bv[2] && x <= { 3 }:bv[2]).").value().main->get();
 * tref blasted = bv_predicate_blasting<node_t>(fm).value_or(nullptr);
 * CHECK( tau::get(normalizer<node_t>(blasted).value_or(nullptr)).equals_T() );
 * @endcode
 */
template<NodeType node>
static result<tref> lteq_predicate(tref atomic) {
	return ordering_predicate<node>(atomic, bv_order::lteq);
}

/**
 * @brief Blasts a greater-than-or-equal predicate over bitvectors.
 *
 * @tparam node Node type
 * @param atomic The atomic greater-than-or-equal predicate
 * @return The blasted predicate; a null tree when the atom declines to
 * blast; no value, with an error report, on failure
 *
 * @par Example
 * @code{.cpp}
 * // Dispatched for ">=" atoms: all x, x >= x (see
 * // src/boolean_algebras/bv/tests/test_integration-heuristics-bv_predicate_blasting.cpp).
 * tref fm = get_nso_rr("all x x:bv[4] >= x:bv[4].").value().main->get();
 * tref blasted = bv_predicate_blasting<node_t>(fm).value_or(nullptr);
 * CHECK( tau::get(normalizer<node_t>(blasted).value_or(nullptr)).equals_T() );
 * @endcode
 */
template<NodeType node>
static result<tref> gteq_predicate(tref atomic) {
	return ordering_predicate<node>(atomic, bv_order::gteq);
}

/**
 * @brief Blasts a not-less-than predicate over bitvectors.
 *
 * @tparam node Node type
 * @param atomic The atomic not-less-than predicate
 * @return The blasted predicate; a null tree when the atom declines to
 * blast; no value, with an error report, on failure
 *
 * @par Example
 * @code{.cpp}
 * // Dispatched for "!<" atoms: 2 !< 2 is T (equal case) (see
 * // src/boolean_algebras/bv/tests/test_integration-heuristics-bv_predicate_blasting.cpp).
 * tref fm = get_nso_rr(
 *     "ex x (x = { 2 }:bv[4] && x !< { 2 }:bv[4]).").value().main->get();
 * tref blasted = bv_predicate_blasting<node_t>(fm).value_or(nullptr);
 * CHECK( tau::get(normalizer<node_t>(blasted).value_or(nullptr)).equals_T() );
 * @endcode
 */
template<NodeType node>
static result<tref> nlt_predicate(tref atomic) {
	return ordering_predicate<node>(atomic, bv_order::gteq);
}

/**
 * @brief Blasts a not-greater-than predicate over bitvectors.
 *
 * @tparam node Node type
 * @param atomic The atomic not-greater-than predicate
 * @return The blasted predicate; a null tree when the atom declines to
 * blast; no value, with an error report, on failure
 *
 * @par Example
 * @code{.cpp}
 * // Dispatched for "!>" atoms: 2 !> 2 is T (equal case) (see
 * // src/boolean_algebras/bv/tests/test_integration-heuristics-bv_predicate_blasting.cpp,
 * // TEST_SUITE("bvngt"), "bvngt: 2 !> 2 is T (equal case)").
 * tref fm = get_nso_rr(
 *     "ex x (x = { 2 }:bv[4] && x !> { 2 }:bv[4]).").value().main->get();
 * tref blasted = bv_predicate_blasting<node_t>(fm).value_or(nullptr);
 * CHECK( tau::get(normalizer<node_t>(blasted).value_or(nullptr)).equals_T() );
 * @endcode
 */
template<NodeType node>
static result<tref> ngt_predicate(tref atomic) {
	return ordering_predicate<node>(atomic, bv_order::lteq);
}

/**
 * @brief Blasts a not-less-than-or-equal predicate over bitvectors.
 *
 * @tparam node Node type
 * @param atomic The atomic not-less-than-or-equal predicate
 * @return The blasted predicate; a null tree when the atom declines to
 * blast; no value, with an error report, on failure
 *
 * @par Example
 * @code{.cpp}
 * // Dispatched for "!<=" atoms: 3 !<= 1 is T (see
 * // src/boolean_algebras/bv/tests/test_integration-heuristics-bv_predicate_blasting.cpp).
 * tref fm = get_nso_rr(
 *     "ex x (x = { 3 }:bv[2] && x !<= { 1 }:bv[2]).").value().main->get();
 * tref blasted = bv_predicate_blasting<node_t>(fm).value_or(nullptr);
 * CHECK( tau::get(normalizer<node_t>(blasted).value_or(nullptr)).equals_T() );
 * @endcode
 */
template<NodeType node>
static result<tref> nlteq_predicate(tref atomic) {
	return gt_predicate<node>(atomic);
}

/**
 * @brief Blasts a not-greater-than-or-equal predicate over bitvectors.
 *
 * @tparam node Node type
 * @param atomic The atomic not-greater-than-or-equal predicate
 * @return The blasted predicate; a null tree when the atom declines to
 * blast; no value, with an error report, on failure
 *
 * @par Example
 * @code{.cpp}
 * // Dispatched for "!>=" atoms: 0 !>= 1 is T (see
 * // src/boolean_algebras/bv/tests/test_integration-heuristics-bv_predicate_blasting.cpp,
 * // TEST_SUITE("bvngteq"), "bvngteq: 0 !>= 1 is T").
 * tref fm = get_nso_rr(
 *     "ex x (x = { 0 }:bv[4] && x !>= { 1 }:bv[4]).").value().main->get();
 * tref blasted = bv_predicate_blasting<node_t>(fm).value_or(nullptr);
 * CHECK( tau::get(normalizer<node_t>(blasted).value_or(nullptr)).equals_T() );
 * @endcode
 */
template<NodeType node>
static result<tref> ngteq_predicate(tref atomic) {
	return lt_predicate<node>(atomic);
}

/**
 * @brief Does @p atomic contain a variable outside the bv family, or a
 * bv-typed variable with no explicit bitwidth?
 *
 * Blasting only rewrites arithmetic/comparisons over bv-typed operands; a
 * variable left outside that family (e.g. one type inference never gave a
 * bv type, left at ba_type 0) is nothing blasting can resolve, and the
 * blasting machinery assumes every variable it walks is bv-typed with a
 * known bitwidth. Used to decline blasting such an atom cleanly (no
 * change) instead.
 *
 * @tparam node Node type
 * @param atomic The atomic comparison to check
 * @return true if a disqualifying variable is present
 */
template<NodeType node>
static bool has_non_bv_operand(tref atomic) {
	using tau = tree<node>;
	bool bad = false;
	auto check = [&](tref n) {
		if (!is<node, tau::variable>(n)) return true;
		size_t t = tau::get(n).get_ba_type();
		if (!is_bv_type_family<node>(t)) return bad = true, false;
		// a bv type without a width disqualifies the operand; the report
		// waits for the next boundary
		if (auto bw = get_bv_type_bitwidth<node>(n); !bw.has_value())
			return note_pending_failure(std::move(bw)), bad = true, false;
		return true;
	};
	pre_order<node>(atomic).search_unique(check);
	return bad;
}

/**
 * @internal
 * @brief Sorts the comparison atoms of @p f by how the elimination of their
 * quantifiers reads them: negated under an odd number of negations and
 * universal binders, since a universal block is eliminated through its dual
 * `ex x !phi`, and as they are otherwise.
 *
 * An atom reached both ways, or under a connective that reads its operands
 * both ways (an equivalence, an exclusive or, a temporal operator), lands in
 * both sets.
 *
 * @tparam node Node type
 * @param f The formula to walk
 * @param negated The atoms read negated
 * @param plain The atoms read as they are
 * @endinternal
 */
template<NodeType node>
static void atom_polarity(tref f, subtree_set<node>& negated,
	subtree_set<node>& plain)
{
	using tau = tree<node>;
	subtree_set<node> seen[2];
	std::vector<std::pair<tref, bool>> todo{ { f, false } };
	while (!todo.empty()) {
		auto [n, neg] = todo.back();
		todo.pop_back();
		if (!seen[neg].insert(n).second) continue;
		const auto& t = tau::get(n);
		switch (t.get_type()) {
			case tau::bf_eq: case tau::bf_neq: case tau::bf_lt:
			case tau::bf_gt: case tau::bf_lteq: case tau::bf_gteq:
			case tau::bf_nlt: case tau::bf_ngt: case tau::bf_nlteq:
			case tau::bf_ngteq: case tau::bf_interval:
				(neg ? negated : plain).insert(n);
				break;
			case tau::bf: break;
			case tau::wff: case tau::wff_and: case tau::wff_or:
				for (tref c : t.children()) todo.emplace_back(c, neg);
				break;
			case tau::wff_neg: todo.emplace_back(t.first(), !neg); break;
			case tau::wff_ex: todo.emplace_back(t.second(), neg); break;
			case tau::wff_all: todo.emplace_back(t.second(), !neg); break;
			case tau::wff_imply:
				todo.emplace_back(t.first(), !neg);
				todo.emplace_back(t.second(), neg);
				break;
			default:
				for (tref c : t.children()) {
					todo.emplace_back(c, neg);
					todo.emplace_back(c, !neg);
				}
		}
	}
}

/**
 * @brief Recursively blasts all bitvector formulas in a formula.
 *
 * Traverses the formula, replacing atomic bitvector predicates with their blasted forms.
 *
 * @tparam node Node type
 * @param term The formula to blast
 * @return The formula with predicates blasted, atoms of other algebras kept
 * as they are; @p term unchanged (still a value) when some bitvector atom
 * cannot be blasted (all-or-nothing); no value with an error report on a
 * genuine internal failure
 *
 * @par Example
 * @code{.cpp}
 * // This is what bv_predicate_blasting (the public entry point) calls
 * // internally; see @ref bv_predicate_blasting for a worked example.
 * tref fm = get_nso_rr(
 *     "ex x (x = { 3 }:bv[4] && x + { 5 }:bv[4] = { 8 }:bv[4]).").value().main->get();
 * tref blasted = wff_predicate_blasting<node_t>(fm).value_or(nullptr);
 * CHECK( tau::get(normalizer<node_t>(blasted).value_or(nullptr)).equals_T() );
 * @endcode
 */
template<NodeType node>
static result<tref> wff_predicate_blasting(tref term) {
	using tau = tree<node>;

	subtree_map<node, tref> changes;
	result<tref> r;
	LOG_TRACE << "wff_predicate_blasting/term: " << LOG_FM(term);

	// All-or-nothing: bv reasoning still needs every bv atom, so ANY bv atom
	// that cannot be blasted, decline or failure, stops the whole walk.
	// Traversal control only, set directly from each
	// atom's own outcome below -- never derived by reading r's report back.
	bool unresolved = false;

	// The blasted tests of an atom are equations, and the elimination of a
	// bitvector variable keeps its binder over a disequation. An atom the
	// elimination reads negated therefore blasts as the negation of its
	// complement, whose tests come out of that negation as equations.
	subtree_set<node> negated, plain;
	atom_polarity<node>(term, negated, plain);
	auto read_negated = [&](tref atomic) {
		return negated.contains(atomic) && !plain.contains(atomic);
	};
	// The operations atomic_blasting rewrites.
	auto is_blasted_arithmetic = [](tref n) {
		switch (tau::get(n).get_type()) {
			case tau::bf_add: case tau::bf_sub: case tau::bf_shl:
			case tau::bf_shr: case tau::bf_mul: case tau::bf_div:
			case tau::bf_mod: case tau::bf_cast: case tau::bf_min:
			case tau::bf_max:
				return true;
			default: return false;
		}
	};

	auto f = [&](tref t) {
		auto nt = tau::get(t).get_type();

		auto rebuild_default = [&]() {
			// just replace the children if needed, the current node will be
			// reconstructed in the post-order traversal
			trefs ch;
			for (tref c : tau::get(t).children()) {
				if (changes.find(c) != changes.end())
					ch.push_back(changes[c]);
				else ch.push_back(c);
			}

			if (auto new_t = tau::get(tau::get(t).value, ch.data(), ch.size()); new_t != t)
				changes[t] = new_t;
		};

		// complement blasts the complementary comparison of the same
		// operands.
		auto blast = [&](tref atomic, const auto& blaster,
			const auto& complement) -> tref
		{
				// Decline cleanly (no change to this atom) rather than
				// hand a mixed-type atom to machinery that assumes every
				// operand is bv-typed -- see has_non_bv_operand.
				if (has_non_bv_operand<node>(atomic)) {
					LOG_DEBUG << "Atom has a non-bv or unwidthed operand, "
						"blasting declined: " << LOG_FM(atomic);
					r.warning("bv predicate blasting: atom has a "
						"non-bv-typed or unwidthed operand, declining");
					unresolved = true;
					return t;
				}
				// An = or != without arithmetic stays as it is, and so
				// does it read negated: blasting must leave its own output
				// unchanged, or the re-entry of anti-prenexing on it never
				// ends.
				const auto& at = tau::get(atomic);
				const bool flip = read_negated(atomic)
					&& ((!at.is(tau::bf_eq) && !at.is(tau::bf_neq))
						|| at.find_top(is_blasted_arithmetic));
				// merge_take always folds the blaster's report into r, so
				// a genuine nso_rr_apply failure travels out with it
				// already explained; a value-less decline gets its own
				// note here since the child left none.
				auto v = r.merge_take(flip ? complement(atomic)
					: blaster(atomic));
				if (!v) { unresolved = true; return t; } // failure: child's report already merged
				if (!*v) {
					LOG_DEBUG << "Atom declined to blast: " << LOG_FM(atomic);
					r.warning("bv predicate blasting: atom declined to "
						"blast");
					unresolved = true;
					return t;
				}
				tref blasted = flip ? tau::build_wff_neg(*v) : *v;
				// The atomic being replaced sits under a wff node and
				// the blasters return wff-level trees, so strip the
				// wff wrapper to avoid wff { wff { ... } } nestings
				// that defeat hook-based simplification.
				changes[t] = tau::trim(blasted);
				return blasted;
		};
		auto complement_comparison = [](tref atomic) {
			return keep_comparison_predicate<node>(atomic, true);
		};

		// Other BA types (qlt, sbf, tau, hsb, nlang, ...) reuse these node
		// kinds for their own comparisons, already resolved by their own
		// ba_wff_hooks specialization, and such an atom is kept as it is.
		// An equality, a disequality or an interval goes to the bv
		// blasters when some operand carries a bv BA-type.
		auto has_bv_operand = [&]() {
			for (tref c : tau::get(t).children())
				if (is_bv_type_family<node>(tau::get(c).get_ba_type()))
					return true;
			return false;
		};
		// The ordering blasters are bit-recurrences that read the
		// bitwidth from the LEFT operand (see bvlt/bvgt/... in
		// bv_predicate_blasting_comparisons.tmpl.h), so an ordering goes
		// to them only when its left operand carries the bv type. Keeping
		// a half-typed atom is conservative; type unification stamps both
		// sides on every real path.
		auto is_bv_operands = [&]() {
			tref l = tau::get(t).child(0);
			return is_bv_type_family<node>(tau::get(l).get_ba_type());
		};

		// An ordering blaster reads only the operands of its atom, so the
		// blaster of the complementary order blasts the complement.
		switch (nt) {
			case tau::bf_eq: {
				if (has_bv_operand()) blast(t, eq_predicate<node>,
					complement_comparison);
				else rebuild_default();
				break;
			}
			case tau::bf_neq: {
				if (has_bv_operand()) blast(t, neq_predicate<node>,
					complement_comparison);
				else rebuild_default();
				break;
			}
			case tau::bf_lt: {
				if (is_bv_operands()) blast(t, lt_predicate<node>,
					gteq_predicate<node>);
				else rebuild_default();
				break;
			}
			case tau::bf_gt: {
				if (is_bv_operands()) blast(t, gt_predicate<node>,
					lteq_predicate<node>);
				else rebuild_default();
				break;
			}
			case tau::bf_lteq: {
				if (is_bv_operands()) blast(t, lteq_predicate<node>,
					gt_predicate<node>);
				else rebuild_default();
				break;
			}
			case tau::bf_gteq: {
				if (is_bv_operands()) blast(t, gteq_predicate<node>,
					lt_predicate<node>);
				else rebuild_default();
				break;
			}
			case tau::bf_nlt: {
				if (is_bv_operands()) blast(t, nlt_predicate<node>,
					lt_predicate<node>);
				else rebuild_default();
				break;
			}
			case tau::bf_ngt: {
				if (is_bv_operands()) blast(t, ngt_predicate<node>,
					gt_predicate<node>);
				else rebuild_default();
				break;
			}
			case tau::bf_nlteq: {
				if (is_bv_operands()) blast(t, nlteq_predicate<node>,
					lteq_predicate<node>);
				else rebuild_default();
				break;
			}
			case tau::bf_ngteq: {
				if (is_bv_operands()) blast(t, ngteq_predicate<node>,
					gteq_predicate<node>);
				else rebuild_default();
				break;
			}
			case tau::bf_interval: {
				if (!has_bv_operand()) {
					rebuild_default();
					break;
				}
				tref lo  = tau::get(t)[0].get();
				tref mid = tau::get(t)[1].get();
				tref hi  = tau::get(t)[2].get();
				// a <= b <= c is equivalent to (a <= b) && (b <= c);
				// blast each comparison separately and conjoin the results.
				// Read negated, it is the negation of its complement,
				// (a > b) || (b > c).
				const bool flip = read_negated(t);
				tref lo_le_mid = tau::get(tau::bf_lteq, lo, mid);
				tref mid_le_hi = tau::get(tau::bf_lteq, mid, hi);
				const auto bound = flip ? gt_predicate<node>
					: lteq_predicate<node>;
				auto left  = r.merge_take(bound(lo_le_mid));
				auto right = r.merge_take(bound(mid_le_hi));
				// Failure: child reports already merged above.
				if (!left || !right) { unresolved = true; break; }
				if (!*left || !*right) {
					r.warning("bv predicate blasting: interval bound "
						"declined to blast");
					unresolved = true;
					break;
				}
				changes[t] = tau::trim(flip
					? tau::build_wff_neg(tau::build_wff_or(*left, *right))
					: tau::build_wff_and(*left, *right));
				break;
			}
			default: {
				rebuild_default();
				break;
			}
		}
		// The visitor contract is: return true to continue the traversal,
		// false to abort it (we only abort once an atom cannot be blasted).
		return !unresolved;
	};

	post_order<node>(term).search_unique(f);

	// A failed atom left its error in r, which goes out without a value.
	if (r.has_error()) {
		LOG_DEBUG << "Predicate blasting failed on an atom of: "
			<< LOG_FM(term);
		return r;
	}
	if (unresolved) {
		LOG_DEBUG << "Predicate blasting is all-or-nothing, formula left "
			"unblasted: " << LOG_FM(term);
		// An ordinary decline: the untouched term (not nullptr) is the
		// legitimate value.
		return r.with_value(term);
	}

	// quantify_aux_vars already anti-prenexes each blasted atomic's own
	// freshly-introduced auxiliary quantifiers (scoped locally, so a
	// still-unresolved genuinely bv-typed quantifier elsewhere in `term`
	// is left untouched); nothing further to do here.
	tref blasted = changes.find(term) != changes.end() ? changes[term] : term;
	LOG_DEBUG << "Formula after predicate blasting: " << LOG_FM(blasted);
	LOG_TRACE << "wff_predicate_blasting/blasted: " << LOG_FM(blasted);
	return r.with_value(blasted);
}

/** @internal @copydoc bv_predicate_blasting @endinternal */
template<NodeType node>
inline result<tref> bv_predicate_blasting(tref term) {
	return wff_predicate_blasting<node>(term);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_PREDICATE_BLASTING_TMPL_H__
