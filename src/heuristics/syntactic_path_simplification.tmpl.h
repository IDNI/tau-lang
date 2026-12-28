// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__HEURISTICS__SYNTACTIC_PATH_SIMPLIFICATION_TMPL_H__
#define __IDNI__TAU__HEURISTICS__SYNTACTIC_PATH_SIMPLIFICATION_TMPL_H__

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "syntactic_path_simplification"

namespace idni::tau_lang {

// Forward declaration: defined in normal_forms.tmpl.h, included after this
// file. This is the first declaration the compiler sees, so the defaults of
// `rewrite_neq` and `strict_order_literals` live here. The main entry passes
// `false` for the first: the sweep files a negated equality under its
// equality's key in every spelling, so `!=` needs no rewrite on the way in
// and nothing to restore on the way out. `strict_order_literals = true` is
// the anti-prenexing module's `NORMALIZE_OPERATORS`.
template <NodeType node, bool rewrite_neq = true,
	bool strict_order_literals = false>
tref normalize_atomic_formula_operators(tref fm);

// ── Internal helpers ─────────────────────────────────────────────────────────

/**
 * @internal
 * @brief Strict ordering used to sort conjuncts: equality atoms (`bf_eq`)
 * sort before non-equality atoms; among same-kind atoms, `subtree_less`
 * breaks ties.
 * @tparam node Tree node type.
 * @param l Left atom.
 * @param r Right atom.
 * @return `true` if @p l strictly precedes @p r.
 *
 * @par Example
 * @code{.cpp}
 * // "x = 0" (equality) precedes "y != 0" (non-equality) (see
 * // tests/integration/test_integration-heuristics-syntactic_path_simplification.cpp:12-17).
 * tref eq_atm  = get_nso_rr("x = 0.").value().main->get();
 * tref neq_atm = get_nso_rr("y != 0.").value().main->get();
 * CHECK( syntactic_path_simplification_wff_comp<node_t>(eq_atm, neq_atm) == true );
 * CHECK( syntactic_path_simplification_wff_comp<node_t>(neq_atm, eq_atm) == false );
 * @endcode
 * @endinternal
 */
template <NodeType node>
bool syntactic_path_simplification_wff_comp(tref l, tref r) {
	using tau = tree<node>;
	if (tau::get(l).child_is(tau::bf_eq))
		if (tau::get(r).child_is(tau::bf_eq))
			return tau::subtree_less(l,r);
		else return true;
	else {
		if (tau::get(r).child_is(tau::bf_eq))
			return false;
		else return tau::subtree_less(l, r);
	}
}

// ── The path sweep ───────────────────────────────────────────────────────────
//
// One pre-order traversal carrying a scoped environment of literal keys. At a
// conjunction top the literal conjuncts are pushed as keys (l -> T, !m -> m:F)
// before the descent; every node then costs one environment lookup, a hit
// returns the key's value without descending. Keys are popped in `up`. A
// literal conjunct's position returns T from `up` so the rest of the spine
// folds through the hooks, and its processed form is re-emitted in a sorted
// block conjoined with the rest -- the same output shape the eager
// substitution produced, at one visit per node.
//
// The traversal is pre_order::apply (side effects allowed, `up` fires for
// every node `f` was applied to). apply_unique cannot be used: its memo key
// cannot carry the environment. `f` refuses the descent through a one-shot
// flag consumed by the immediately following `visit` call -- the convention
// the former `skip` used, without its structural matching.
//
// A result is remembered under the node and the facts in force that matter to
// it (anti_prenex.md §10); under no facts it lives across calls. The version
// names one environment, so a repeat visit under it is one lookup.
//
// Variable capture is decided at a match, not at binder entry: the sweep
// keeps the variables of the binders open along its path, every key records
// the depth of that stack when it was pushed, and a key applies to a node
// only if none of its free variables is bound by a binder entered since. A
// key pushed inside a binder over its own variable keeps firing there; the
// same key met inside a nested binder over that variable does not. Free
// variables are therefore collected only for a key that is found or that
// matters to a node. Entering a binder advances the environment version,
// since it changes which keys apply.
//
// A key that bounds a term against a constant also tightens that term's
// RANGE (anti_prenex.md §1), which answers the keys on the term an exact
// lookup misses. A bound lives while the key that set it is in force with
// the value that set it, so it is captured with that key; it changes on the
// key's undo record and version.

/**
 * @brief Modes of the path sweep.
 */
struct path_sweep_options {
	/// Open disjunction frames too: a disjunct is assumed false in its
	/// siblings and a tautological disjunction folds to T (stage 2).
	bool tautologies = false;
	/// Treat every binder body as a leaf (the spec's §4 unit rule for
	/// layer 1). By default binder bodies are entered under the keys in
	/// force, with the capture guard.
	bool units_opaque = false;
	/// Formula level only: a junction member of the dual connective is a
	/// key too, assumed with its complement `compound_neg(member)` in its
	/// siblings; `nullptr` from the callback, or no callback, makes none.
	tref (*compound_neg)(tref) = nullptr;
	/// The size limit `compound_neg` applies. The sweep does not read it:
	/// a result kept across calls is filed under it, as it changes results.
	size_t compound_size_max = 0;
	/// The BDD-backed regime (anti_prenex.md §1): an order atom's side is
	/// read as an equation there holds it (`range_term`).
	bool backed_terms = false;
	/// Term level only, and set there: folds that depend on the width still
	/// wait (`pack_widening_holds_folds`), so `1 ^ x` is not `x'` yet. The
	/// sweep does not read it: a result kept across calls is filed under it.
	bool folds_wait = false;
};

// ── Literal keys ─────────────────────────────────────────────────────────────

template <NodeType node>
size_t single_atom_equation_type(tref a) {
	if (!is_child<node>(a, tree<node>::bf_eq)) return 0;
	const size_t type = find_ba_type<node>(a);
	return pack_modular_width<node>(type) == 1 ? type : 0;
}

namespace literal_key_detail {

/// A constant side of an atom: `0`, `1` or a BA constant.
template <NodeType node>
bool is_constant_side(tref s) {
	const tree<node>& t = tree<node>::get(s);
	return t.equals_0() || t.equals_1() || t.child_is(tree<node>::ba_constant);
}

/// The complement of the side @p s of @p type: the complement edge of a
/// BDD-backed side, the hooked `s'` of any other.
template <NodeType node>
tref complement_side(tref s, size_t type) {
	using th = tau_term_bdd_handle<node>;
	if (!th::is_bdd_backed(s)) return tree<node>::build_bf_neg(s);
	return th::convert_to_tau_node_or_term(
		th::convert_to_handle(s).bdd_not(), type);
}

/// The side @p s of @p type with its complement stripped, and whether it had
/// one: `1` is the complemented `0`, a BDD-backed side carries the complement
/// edge, a plain side is `t'`, and of a constant and its complement the
/// content-second is the complemented one, as the term BDD files a leaf.
template <NodeType node>
std::pair<tref, bool> strip_complement(tref s, size_t type) {
	using tau = tree<node>;
	using th = tau_term_bdd_handle<node>;
	const tau& t = tau::get(s);
	if (t.equals_1()) return { _0<node>(type), true };
	if (th::is_bdd_backed(s)) {
		const auto h = th::convert_to_handle(s);
		if (!h.get().inv) return { s, false };
		return { th::convert_to_tau_node_or_term(h.bdd_not(), type), true };
	}
	if (t.child_is(tau::bf_neg)) return { tau::trim2(s), true };
	if (t.child_is(tau::ba_constant) && t[0].get_ba_type() > 0) {
		const tau& k = t[0];
		const auto nk = ~k.get_ba_constant();
		if (folds_exactly<node>(nk)) {
			const tref c = build_bf_ba_constant<node>(nk, k.get_ba_type());
			if (tau::get(c).child_is(tau::ba_constant)
				&& tau::subtree_less(c, s)) return { c, true };
		}
	}
	return { s, false };
}

/// An atom between a term and a constant: `t < k`, `k < t`, or `t = k` in
/// either orientation. The sides keep their right siblings: `term` is
/// trimmed where it is stored.
struct constant_atom {
	enum shape_t : uint8_t { below, above, equal }; // t < k, k < t, t = k
	tref term; tref constant; shape_t shape;
};

template <NodeType node>
std::optional<constant_atom> constant_atom_of(tref key) {
	using tau = tree<node>;
	const tau& t = tau::get(key);
	if (!t.is(tau::wff)) return std::nullopt;
	const tau& c = t[0];
	const bool lt = c.is(tau::bf_lt);
	if (!lt && !c.is(tau::bf_eq)) return std::nullopt;
	const tref l = c.first(), r = c.second();
	const bool lk = is_constant_side<node>(l), rk = is_constant_side<node>(r);
	if (lk == rk) return std::nullopt;
	if (!lt) return constant_atom{ lk ? r : l, lk ? l : r, constant_atom::equal };
	return rk ? constant_atom{ l, r, constant_atom::below }
		: constant_atom{ r, l, constant_atom::above };
}

/// What the RANGEs read of a type: its modular width n, and whether it has
/// arithmetic as well as n > 0.
struct type_facts { size_t width = 0; bool arith = false; };

/// The facts of @p type, asked of the pack once per type id.
template <NodeType node>
type_facts facts_of(size_t type) {
	// A type id is never reassigned (ba_types::id), so its answer stays true.
	static thread_local std::vector<std::optional<type_facts>> memo;
	if (memo.size() <= type) memo.resize(type + 1);
	if (!memo[type]) {
		const size_t w = pack_modular_width<node>(type);
		memo[type] = type_facts{ w,
			w > 0 && pack_type_has_arith_ops<node>(type) };
	}
	return *memo[type];
}

/// The digits of a constant as a word, and whether they are all 0 (false)
/// or all 1 (true); both nullopt when the digits cannot be read.
struct constant_word {
	std::optional<modular_word> word;
	std::optional<bool> top;
};

/// The digits of the constant @p c of @p type, read once per BA constant.
template <NodeType node>
constant_word constant_word_of(size_t type, tref c) {
	using tau = tree<node>;
	auto decode = [type, c] {
		const auto bits = pack_modular_bits<node>(type, c);
		if (!bits) return constant_word{};
		constant_word w{ modular_word::from_bits(*bits), std::nullopt };
		if (bits->find('1') == std::string::npos) w.top = false;
		else if (bits->find('0') == std::string::npos) w.top = true;
		return w;
	};
	// A BA constant's leaf carries its type: read as that type, its digits
	// are a property of the leaf.
	const tau& t = tau::get(c);
	if (!t.child_is(tau::ba_constant) || t[0].get_ba_type() != type)
		return decode();
	return cached<node, constant_word>(t.first(), decode);
}

/// Of a BOUNDARY EQUATION `t = 0` or `t = 2ⁿ − 1` (§1 RANGE), on a type with
/// arithmetic and a modular width n: whether its constant is the top,
/// `2ⁿ − 1`; nullopt for any other atom.
template <NodeType node>
std::optional<bool> boundary_top(const constant_atom& a, size_t type) {
	using tau = tree<node>;
	if (a.shape != constant_atom::equal) return std::nullopt;
	if (!facts_of<node>(type).arith) return std::nullopt;
	const tau& k = tau::get(a.constant);
	if (k.equals_0()) return false;
	if (k.equals_1()) return true;
	return constant_word_of<node>(type, a.constant).top;
}

/// The term the RANGE of @p a is filed under (§1 RANGE): its term as an
/// equation holds it. With @p backed_terms an order atom's side, which stays
/// plain in the formula, is converted as an equation's side is.
template <NodeType node>
tref range_term(const constant_atom& a, bool backed_terms) {
	const tref t = tree<node>::trim_right_sibling(a.term);
	if (!backed_terms || a.shape == constant_atom::equal) return t;
	return tau_term_bdd_handle<node>::convert_to_tau_node_or_term(t);
}

/// The constant 1 or 2ⁿ − 1 of a boundary equation over @p type, as a word.
template <NodeType node>
modular_word boundary_word(size_t type, bool top) {
	const modular_word one(facts_of<node>(type).width, 1);
	return top ? -one : one;
}

/// The ORDER COMPARISON of two bound constants of @p type.
template <NodeType node>
std::optional<int> compare(size_t type, const range_point& a,
	const range_point& b)
{
	if (a.word) {
		const auto c = *a.word <=> *b.word;
		return (c > 0) - (c < 0);
	}
	return pack_order_compare<node>(type, a.constant, b.constant);
}

/// Whether the constants of @p type compare as the words their binary
/// digits read (§1 ORDER COMPARISON).
template <NodeType node>
bool compares_as_words(size_t type) {
	const type_facts f = facts_of<node>(type);
	return f.width == 1 || f.arith;
}

/// The constant @p c as a bound's constant; nullopt when its digits cannot
/// be read.
template <NodeType node>
std::optional<range_point> range_point_of(size_t type, bool words,
	tref c)
{
	if (!words) return range_point{ std::nullopt, c };
	std::optional<modular_word> w = constant_word_of<node>(type, c).word;
	if (!w) return std::nullopt;
	return range_point{ std::move(w), nullptr };
}

} // namespace literal_key_detail

template <NodeType node>
tref single_atom_complement(tref a) {
	using tau = tree<node>;
	using namespace literal_key_detail;
	const size_t type = single_atom_equation_type<node>(a);
	if (type == 0) return nullptr;
	const tau& e = tau::get(a)[0];
	const tref l = tau::trim_right_sibling(e.first());
	const tref r = tau::trim_right_sibling(e.second());
	if (is_constant_side<node>(l))
		return tau::build_bf_eq(complement_side<node>(l, type), r);
	return tau::build_bf_eq(l, complement_side<node>(r, type));
}

template <NodeType node>
canon_t literal_key(tref n) {
	using tau = tree<node>;
	using namespace literal_key_detail;
	if (is_child<node>(n, tau::wff_neg)) {
		const canon_t in = literal_key<node>(tau::trim2(n));
		return {in.key, !in.flipped};
	}
	const size_t type = single_atom_equation_type<node>(n);
	if (type == 0) return {n, false};
	const tau& c = tau::get(n)[0];
	const auto [l, lc] = strip_complement<node>(
		tau::trim_right_sibling(c.first()), type);
	const auto [r, rc] = strip_complement<node>(
		tau::trim_right_sibling(c.second()), type);
	if (!lc && !rc) return {n, false};
	const tref k = tau::build_bf_eq(l, r);
	// A key the hooks fold is no atom: the equation is then its own.
	if (!is_child<node>(k, tau::bf_eq)) return {n, false};
	return {k, lc != rc};
}

template <NodeType node>
canon_t formula_literal_key(tref n) {
	using tau = tree<node>;
	const tau& t = tau::get(n);
	if (!t.is(tau::wff)) return {n, false};
	const tau& c = t[0];
	switch (c.value.nt) {
	case tau::wff_neg: {
		const canon_t in = formula_literal_key<node>(c.first());
		return {in.key, !in.flipped};
	}
	case tau::bf_neq: {
		const canon_t in = literal_key<node>(
			tau::build_bf_eq(c.first(), c.second()));
		return {in.key, !in.flipped};
	}
	case tau::bf_lteq:
		if (!order_is_total<node>(c.first(), c.second()))
			return {n, false};
		return {tau::build_bf_lt(c.second(), c.first()), true};
	case tau::bf_nlt:
		return {tau::build_bf_lt(c.first(), c.second()), true};
	case tau::bf_nlteq:
		if (!order_is_total<node>(c.first(), c.second()))
			return {tau::build_bf_lteq(c.first(), c.second()),
				true};
		return {tau::build_bf_lt(c.second(), c.first()), false};
	case tau::bf_gt:
		return {tau::build_bf_lt(c.second(), c.first()), false};
	case tau::bf_gteq:
		if (!order_is_total<node>(c.first(), c.second()))
			return {tau::build_bf_lteq(c.second(), c.first()),
				false};
		return {tau::build_bf_lt(c.first(), c.second()), true};
	case tau::bf_ngt:
		return {tau::build_bf_lt(c.second(), c.first()), true};
	case tau::bf_ngteq:
		if (!order_is_total<node>(c.first(), c.second()))
			return {tau::build_bf_lteq(c.second(), c.first()),
				true};
		return {tau::build_bf_lt(c.first(), c.second()), false};
	default: return literal_key<node>(n);
	}
}

template <NodeType node, typename F>
bool for_each_derived_key(tref key, bool value, F&& f) {
	using tau = tree<node>;
	if (!value || !is_child<node>(key, tau::bf_lt)) return false;
	const tau& lt = tau::get(key)[0];
	const tref a = lt.first(), b = lt.second();
	for (const tref k : { tau::build_bf_lt(b, a),
		tau::build_bf_eq(a, b), tau::build_bf_eq(b, a) })
	{
		// The hooks may decide a key; a constant is no key.
		if (tau::get(k).equals_T() || tau::get(k).equals_F()) continue;
		// `k` fails, so its filed key takes the flip.
		const canon_t fk = formula_literal_key<node>(k);
		if (f(fk.key, fk.flipped)) return true;
	}
	return false;
}

template <NodeType node>
tref formula_literal_handle(tref n) {
	tref handle = nullptr;
	range_source_of<node>(formula_literal_key<node>(n).key, std::nullopt,
		false, &handle);
	return handle;
}

template <NodeType node>
std::optional<range_source> range_source_of(tref key,
	std::optional<bool> value, bool backed_terms, tref* handle)
{
	using namespace literal_key_detail;
	if (handle) *handle = key;
	if (auto t = time_bound_of<node>(key)) {
		if (handle) *handle = t->clock;
		if (!value) return std::nullopt;
		// The clock is its own handle, distinct from every BA term.
		// Its cuts compare as unsigned words, without a BA type.
		const bool upper = t->upper == *value;
		return range_source{ t->clock, 0, true, upper,
			{ { modular_word(64, t->cut), nullptr }, upper } };
	}
	const auto a = constant_atom_of<node>(key);
	if (!a) return std::nullopt;
	const bool equal = a->shape == constant_atom::equal;
	const size_t type = equal || value ? find_ba_type<node>(key) : 0;
	const std::optional<bool> top = equal
		? boundary_top<node>(*a, type) : std::nullopt;
	if (equal && !top) return std::nullopt;
	const tref term = range_term<node>(*a, backed_terms);
	if (handle) *handle = term;
	if (!value) return std::nullopt;
	if (equal) {
		// t = 0 holding is the upper (1, strict), failing the lower
		// (1, non-strict); t = 2ⁿ − 1 holding is the lower (2ⁿ − 1,
		// non-strict), failing the upper (2ⁿ − 1, strict).
		const bool upper = *value != *top;
		return range_source{ term, type, true, upper,
			{ { boundary_word<node>(type, *top), nullptr }, upper } };
	}
	const bool words = compares_as_words<node>(type);
	// Off the word order, ¬(t < k) is k ≤ t only between values of a total
	// order, and only a constant the type orders is placed.
	if (!words && (!order_is_total<node>(a->term, a->constant)
		|| pack_order_compare<node>(type, a->constant, a->constant)
			!= 0)) return std::nullopt;
	auto at = range_point_of<node>(type, words, a->constant);
	if (!at) return std::nullopt;
	// t < k holding is the upper (k, strict), failing the lower
	// (k, non-strict); k < t holding the lower (k, strict), failing the
	// upper (k, non-strict).
	return range_source{ term, type, words,
		(a->shape == constant_atom::below) == *value,
		{ std::move(*at), *value } };
}

template <NodeType node>
bool tighter(size_t type, bool upper, const order_bound& a,
	const order_bound& b)
{
	const auto c = literal_key_detail::compare<node>(type, a.at, b.at);
	return c && tighter(upper, *c <=> 0, a.strict && !b.strict);
}

template <NodeType node>
bool range_crosses(size_t type, const order_bound& upper,
	const order_bound& lower)
{
	const auto c = literal_key_detail::compare<node>(type, upper.at,
		lower.at);
	return c && range_crosses(*c <=> 0, upper.strict || lower.strict);
}

template <NodeType node, typename F>
std::optional<bool> range_lookup(tref key, bool backed_terms, F&& find) {
	using namespace literal_key_detail;
	const auto a = constant_atom_of<node>(key);
	const auto time = a ? std::nullopt : time_bound_of<node>(key);
	if (!a && !time) return std::nullopt;
	const std::optional<term_range<const order_bound*>> r =
		find(time ? time->clock : range_term<node>(*a, backed_terms));
	if (!r || (!r->upper && !r->lower)) return std::nullopt;
	std::optional<range_point> k;
	bool flipped = false;
	if (time) {
		k = range_point{ modular_word(64, time->cut), nullptr };
		flipped = !time->upper; // t >= cut is !(t < cut)
	} else if (a->shape == constant_atom::equal) {
		const auto t = boundary_top<node>(*a, r->type);
		if (!t) return std::nullopt;
		flipped = *t;
		k = range_point{ boundary_word<node>(r->type, flipped), nullptr };
	} else k = range_point_of<node>(r->type, r->words, a->constant);
	if (!k) return std::nullopt;
	const bool below = time || a->shape != constant_atom::above;
	// t < k: T when h < k, or h = k strict; F when k ≤ l.
	// k < t: T when k < l, or k = l strict; F when h ≤ k.
	const order_bound* near_by = below ? r->upper : r->lower;
	const order_bound* far_off = below ? r->lower : r->upper;
	if (near_by) {
		const auto c = below ? compare<node>(r->type, near_by->at, *k)
			: compare<node>(r->type, *k, near_by->at);
		if (c && (*c < 0 || (*c == 0 && near_by->strict))) return !flipped;
	}
	if (far_off) {
		const auto c = below ? compare<node>(r->type, *k, far_off->at)
			: compare<node>(r->type, far_off->at, *k);
		if (c && *c <= 0) return flipped;
	}
	return std::nullopt;
}

/**
 * @internal
 * @brief Level traits of the sweep: the formula level (`wff`) and the term
 * level (`bf`) differ only in node kinds, constants, builders and order.
 */
template <NodeType node, bool is_wff> struct path_sweep_level;

template <NodeType node>
struct path_sweep_level<node, true> {
	using tau = tree<node>;
	static constexpr auto top  = tau::wff;
	static constexpr auto land = tau::wff_and;
	static constexpr auto lor  = tau::wff_or;
	static constexpr auto lneg = tau::wff_neg;
	static bool is_or_like(const tau& c) { return c.is(tau::wff_or); }
	static bool is_binder(const tau& c) {
		return c.is(tau::wff_ex) || c.is(tau::wff_all);
	}
	/// Connectives the sweep descends through; everything else is a leaf
	/// (atoms, references, temporal operators, constants -- rulings 1, 2).
	static bool is_connective(const tau& c) {
		return is_binder(c) || tau_lang::is_connective(c.value.nt);
	}
	static bool is_true(tref n)  { return tau::get(n).equals_T(); }
	static bool is_false(tref n) { return tau::get(n).equals_F(); }
	static tref constant(bool v, tref) { return v ? _T<node>() : _F<node>(); }
	static tref join(bool conj, tref l, tref r) {
		return conj ? tau::build_wff_and(l, r) : tau::build_wff_or(l, r);
	}
	static tref join_all(bool conj, const trefs& v, tref) {
		return conj ? tau::build_wff_and(v) : tau::build_wff_or(v);
	}
	static bool visit(tref n) { return is_formula<node>(n); }
	static bool less(tref l, tref r) {
		return syntactic_path_simplification_wff_comp<node>(l, r);
	}
	/// `formula_literal_key`, named as the level-generic code calls it.
	static constexpr canon_t (*canon)(tref) = &formula_literal_key<node>;
};

template <NodeType node>
struct path_sweep_level<node, false> {
	using tau = tree<node>;
	static constexpr auto top  = tau::bf;
	static constexpr auto land = tau::bf_and;
	static constexpr auto lor  = tau::bf_or;
	static constexpr auto lneg = tau::bf_neg;
	static bool is_or_like(const tau& c) {
		return c.is(tau::bf_or) || c.is(tau::bf_xor);
	}
	static bool is_binder(const tau& c) {
		return c.is(tau::bf_fex) || c.is(tau::bf_fall);
	}
	static bool is_connective(const tau& c) {
		return c.is(tau::bf_and) || c.is(tau::bf_or) || c.is(tau::bf_xor)
			|| c.is(tau::bf_neg) || is_binder(c);
	}
	static bool is_true(tref n)  { return tau::get(n).equals_1(); }
	static bool is_false(tref n) { return tau::get(n).equals_0(); }
	static tref constant(bool v, tref like) {
		const size_t t = find_ba_type<node>(like);
		return v ? _1<node>(t) : _0<node>(t);
	}
	static tref join(bool conj, tref l, tref r) {
		return conj ? tau::build_bf_and(l, r) : tau::build_bf_or(l, r);
	}
	static tref join_all(bool conj, const trefs& v, tref like) {
		const size_t t = find_ba_type<node>(like);
		return conj ? tau::build_bf_and(v, t) : tau::build_bf_or(v, t);
	}
	static bool visit(tref n) {
		return is_boolean_operation<node>(n) || is<node, tau::bf>(n);
	}
	static bool less(tref l, tref r) { return tau::subtree_less(l, r); }
	/// A term literal has one negative spelling, `t'`.
	static canon_t canon(tref n) {
		const tau& t = tau::get(n);
		if (!t.is(tau::bf) || !t[0].is(tau::bf_neg)) return {n, false};
		const canon_t in = canon(t[0].first());
		return {in.key, !in.flipped};
	}
};

/**
 * @internal
 * @brief The sweep's state: environment, frames, per-node markers, memo.
 */
template <NodeType node, bool is_wff>
struct path_sweep {
	using tau = tree<node>;
	using L = path_sweep_level<node, is_wff>;

	explicit path_sweep(path_sweep_options o) : opts(o) {}

	tref run(tref root) {
		DBG(assert(tau::use_hooks);) // every fold below is a construction hook
		tref res = sweep(root);
		DBG(assert(markers.empty() && frames.empty() && undo.empty()
			&& bound.empty() && ranges.empty() && range_undos.empty()
			&& compound_keys.empty() && ceilings.empty());)
		return res;
	}

	/// @p root swept with the conjuncts of @p context in force; nullptr
	/// when they contradict.
	tref run_under(tref context, tref root) {
		DBG(assert(tau::use_hooks);)
		tref res = push_context(context) ? sweep(root) : nullptr;
		pop_keys_to(0);
		DBG(assert(markers.empty() && frames.empty() && undo.empty()
			&& bound.empty() && ranges.empty() && range_undos.empty()
			&& compound_keys.empty() && ceilings.empty());)
		return res;
	}

private:
	// ── environment ───────────────────────────────────────────────────
	/// The place of a compound member among those of its join: its size,
	/// then its position, counted from 1.
	using rank = std::pair<size_t, size_t>;
	/// `bound_mark`: the bound stack's depth when the key was pushed;
	/// only binders entered since can capture the key. `join`: the frame it
	/// belongs to. `of`: the rank of the member it stands for, {} when that
	/// is an atom.
	struct entry { bool value; size_t bound_mark; size_t join; rank of; };
	/// The record that undoes one `push_key`, down to the version the
	/// environment had before it.
	struct undo_record {
		tref key; bool had_previous; entry previous;
		uint64_t version_before;
		bool range_changed = false; // undone with the top of `range_undos`
		bool compound = false;      // undone with the top of `compound_keys`
	};
	subtree_unordered_map<node, entry> keys;
	std::vector<undo_record> undo;
	/// The keys pushed that are a whole subformula, which matter to a node
	/// by their own list; a key pushed twice is here twice.
	trefs compound_keys;
	/// One side of a RANGE and the key, with the value, that set it;
	/// `key` is nullptr for a side never set.
	struct range_bound : order_bound { tref key = nullptr; bool value = false; };
	using range = term_range<range_bound>;
	struct range_undo { tref term; bool upper; bool fresh; range_bound previous; };
	/// The RANGE of each term bounded on this path (§1 RANGE).
	subtree_unordered_map<node, range> ranges;
	std::vector<range_undo> range_undos;

	/// The variables of the binders open along the traversal path, and
	/// each variable's positions on that stack (innermost last). A key
	/// applies to a node only if none of its free variables is bound by
	/// a binder entered since the key was pushed -- a binder entered
	/// before it binds the very variable the key talks about. The test
	/// runs only for a key that is found or that matters to a node.
	trefs bound;
	subtree_unordered_map<node, std::vector<size_t>> bound_at;
	/// The id of the environment's current state and the source of the
	/// next one. Every change mints a fresh id and every undo restores
	/// the id the change found, so equal ids mean the same keys in force
	/// with the same values and the same suspensions -- which is all the
	/// fast path needs to know about the environment.
	uint64_t version = 0;
	uint64_t next_version = 0;

	/// Whether the key @p k is a whole subformula rather than an atom: it
	/// matters to a node by its own list, not by being on the node's.
	static bool compound(tref k) { return L::is_connective(tau::get(k)[0]); }

	/// The key's entry if it applies here: in force, holding in the member
	/// swept, and not captured by a binder entered since its push.
	const entry* find_active(tref n) const {
		auto it = keys.find(n);
		if (it == keys.end() || !holds_here(it->second)) return nullptr;
		if (captured(n, it->second)) return nullptr;
		return &it->second;
	}
	/// A member may come back rewritten, and what it was is then no fact
	/// for the members its own rewriting rests on. So the key of a compound
	/// member holds in the members of its join after it by rank only: by
	/// size, as a key occurs whole in nothing smaller than itself. An atom
	/// is never rewritten and holds in every member.
	bool holds_here(const entry& e) const {
		return e.of == rank{} || e.join >= frames.size()
			|| e.of < frames[e.join].member;
	}
	bool captured(tref key, const entry& e) const {
		if (bound.size() <= e.bound_mark) return false; // no binder since
		for (tref v : get_free_vars<node>(key)) {
			const auto it = bound_at.find(v);
			if (it != bound_at.end() && !it->second.empty()
				&& it->second.back() >= e.bound_mark) return true;
		}
		return false;
	}
	void push_bound(tref v) {
		bound_at[v].push_back(bound.size());
		bound.push_back(v);
		version = ++next_version; // which keys apply has changed
	}
	void pop_bound() {
		const auto it = bound_at.find(bound.back());
		DBG(assert(it != bound_at.end() && !it->second.empty());)
		it->second.pop_back();
		bound.pop_back();
	}
	/// `true` when the RANGE the key tightens crosses; @p source, when
	/// given, receives what the key sets in a RANGE.
	bool push_key(tref key, bool value,
		std::optional<range_source>* source = nullptr, rank of = {})
	{
		const entry e{value, bound.size(), frames.size(), of};
		auto [it, fresh] = keys.try_emplace(key, e);
		undo.push_back({key, !fresh, fresh ? entry{} : it->second,
				version});
		if (compound(key)) {
			undo.back().compound = true;
			compound_keys.push_back(key);
		}
		version = ++next_version;
		if (!fresh) it->second = e;
		if constexpr (!is_wff) return false;
		auto s = range_source_of<node>(key, value, opts.backed_terms);
		if (!s) return false;
		const bool crossed = bind_range(*s, key, value);
		if (source) *source = std::move(s);
		return crossed;
	}
	void pop_keys_to(size_t mark) {
		while (undo.size() > mark) {
			const undo_record& u = undo.back();
			if (u.had_previous) keys[u.key] = u.previous;
			else keys.erase(u.key);
			if (u.compound) compound_keys.pop_back();
			if (u.range_changed) {
				range_undo& ru = range_undos.back();
				if (ru.fresh) ranges.erase(ru.term);
				else {
					range& r = ranges.find(ru.term)->second;
					(ru.upper ? r.upper : r.lower) =
						std::move(ru.previous);
				}
				range_undos.pop_back();
			}
			version = u.version_before;
			undo.pop_back();
		}
	}

	// ── ranges (§1 RANGE) ─────────────────────────────────────────────
	bool live(const range_bound& b) const {
		if (b.key == nullptr) return false;
		const entry* e = find_active(b.key);
		return e && e->value == b.value;
	}
	/// Tightens a RANGE by @p s, set by @p key holding @p value; a side no
	/// longer live is replaced whatever its tightness. `true` when the
	/// RANGE then crosses.
	bool bind_range(const range_source& s, tref key, bool value) {
		auto [it, fresh] = ranges.try_emplace(s.term,
			range{ s.type, s.words, {}, {} });
		range& r = it->second;
		range_bound& side = s.upper ? r.upper : r.lower;
		if (live(side) && !tighter<node>(r.type, s.upper, s.bound, side))
			return false;
		range_undos.push_back({ s.term, s.upper, fresh, std::move(side) });
		undo.back().range_changed = true;
		side = range_bound{ s.bound, key, value };
		return live(s.upper ? r.lower : r.upper)
			&& range_crosses<node>(r.type, r.upper, r.lower);
	}

	/// The value the live sides of its term's RANGE give @p key (§1 LOOKUP),
	/// when the term matters to the node swept.
	std::optional<bool> range_value(tref key) const {
		if constexpr (!is_wff) return std::nullopt;
		if (ranges.empty()) return std::nullopt;
		return range_lookup<node>(key, opts.backed_terms,
			[this](tref term) -> std::optional<term_range<const order_bound*>>
		{
			const auto it = ranges.find(term);
			if (it == ranges.end() || !governed(term))
				return std::nullopt;
			const range& r = it->second;
			return term_range<const order_bound*>{ r.type, r.words,
				live(r.upper) ? &r.upper : nullptr,
				live(r.lower) ? &r.lower : nullptr };
		});
	}
	/// The value of @p key on this path: its entry's, else its RANGE's.
	std::optional<bool> value_of(tref key) {
		if (const entry* e = find_governed(key)) return e->value;
		return range_value(key);
	}

	// ── what matters (anti_prenex.md §10) ─────────────────────────────
	/// The list that governs the lookups now: the LIST of the innermost
	/// node swept as a whole, nullptr outside every node. `gov_ok` when it
	/// lies within every ceiling.
	const trefs* gov = nullptr;
	bool gov_ok = true;
	/// The lists of the nodes whose rebuilt form is swept again, when that
	/// form's list does not lie within theirs: their list still governs.
	std::vector<const trefs*> ceilings;

	static bool on(const trefs& list, tref x) {
		return std::ranges::binary_search(list, x,
			[](tref a, tref b) { return tau::subtree_less(a, b); });
	}
	static bool subset(const trefs& part, const trefs& whole) {
		return std::ranges::all_of(part,
			[&whole](tref x) { return on(whole, x); });
	}
	/// Whether the atom key or term @p x is on the governing lists.
	bool governed(tref x) const {
		if (gov == nullptr) return true;
		return on(*gov, x) && (gov_ok || std::ranges::all_of(ceilings,
			[x](const trefs* c) { return on(*c, x); }));
	}
	/// Whether the key @p key matters to the node swept: an atom key on
	/// its list, a compound key whose own list lies within it.
	bool matters(tref key) {
		if (gov == nullptr) return true;
		if (!compound(key)) return governed(key);
		const trefs& l = list_of(key);
		return subset(l, *gov) && (gov_ok || std::ranges::all_of(ceilings,
			[&l](const trefs* c) { return subset(l, *c); }));
	}
	/// The key's entry if it applies here and matters to the node swept;
	/// a key that does not matter is not there.
	const entry* find_governed(tref key) {
		const entry* e = find_active(key);
		return e && matters(key) ? e : nullptr;
	}

	/// A LIST as the cache holds it. The collector keeps its keys only
	/// because it names them: most are built for it and occur in no tree.
	struct listed {
		trefs keys;
		size_t size; // the literals and the nodes listed on their own in it
		void for_each_tref(auto&& f) const { for (tref k : keys) f(k); }
	};
	/// The LIST of @p n: the keys of the literals the sweep meets in it,
	/// the keys derived from them and the terms they bound, sorted. A link
	/// of a chain in it adds its operands to the chain's node, as it has
	/// no list of its own.
	const trefs& list_of(tref n) { return listed_of(n).keys; }
	const listed& listed_of(tref n) {
		static by_node<node, listed>& cache =
			tau::template create_cache<by_node<node, listed>>();
		const size_t mode = size_t{ opts.units_opaque }
			| size_t{ is_wff && opts.backed_terms } << 1;
		if (const auto it = cache.find({ n, mode }); it != cache.end())
			return it->second;
		auto less = [](tref a, tref b) { return tau::subtree_less(a, b); };
		auto equal = [](tref a, tref b) { return tau::subtree_equals(a, b); };
		// What the node being listed holds so far: single keys in
		// `loose`, lists of nodes listed on their own in `parts`.
		struct open_list { tref at; size_t loose_mark, parts_mark, size = 1; };
		trefs loose;
		std::vector<const trefs*> parts;
		std::vector<open_list> open;
		subtree_unordered_set<node> opened;
		auto add_range_term = [&](tref key) {
			tref h = nullptr;
			range_source_of<node>(key, std::nullopt, opts.backed_terms, &h);
			if (h != key) loose.push_back(tau::trim_right_sibling(h));
		};
		auto add_leaf = [&](tref m) {
			if (L::is_true(m) || L::is_false(m)) return;
			const tref key = tau::trim_right_sibling(L::canon(m).key);
			loose.push_back(key);
			if (!open.empty()) ++open.back().size;
			if constexpr (is_wff) {
				add_range_term(key);
				for_each_derived_key<node>(key, true, [&](tref k, bool) {
					loose.push_back(tau::trim_right_sibling(k));
					add_range_term(k);
					return false;
				});
			}
		};
		auto combine = [&](const open_list& f) {
			for (size_t i = f.parts_mark; i < parts.size(); ++i)
				loose.insert(loose.end(), parts[i]->begin(),
					parts[i]->end());
			parts.resize(f.parts_mark);
			trefs out(loose.begin()
				+ static_cast<std::ptrdiff_t>(f.loose_mark), loose.end());
			loose.resize(f.loose_mark);
			std::ranges::sort(out, less);
			out.erase(std::ranges::unique(out, equal).begin(), out.end());
			return out;
		};
		auto down = [&](tref m, tref parent) -> bool {
			const tau& t = tau::get(m);
			if (!t.is(L::top)) return true;
			const tau& c = t[0];
			if (!L::is_connective(c)
				|| (opts.units_opaque && L::is_binder(c)))
				return add_leaf(m), false;
			if (m != n) {
				if (parent && tau::get(parent).is(c.value.nt)
					&& !opened.contains(m))
				{
					opened.insert(m);
					return true;
				}
				if (const auto it = cache.find({ m, mode });
					it != cache.end())
				{
					parts.push_back(&it->second.keys);
					open.back().size += it->second.size;
					return false;
				}
			}
			open.push_back({ m, loose.size(), parts.size() });
			return true;
		};
		auto up = [&](tref m) {
			if (open.empty() || open.back().at != m) return;
			const open_list f = open.back();
			open.pop_back();
			const listed& l = cache.emplace(std::pair{ m, mode },
				listed{ combine(f), f.size }).first->second;
			if (open.empty()) return;
			parts.push_back(&l.keys);
			open.back().size += l.size;
		};
		auto visit = [](tref m) { return L::visit(m); };
		pre_order<node>(n).visit(down, visit, up);
		// A leaf owns nothing: its keys are its list.
		if (const auto it = cache.find({ n, mode }); it != cache.end())
			return it->second;
		return cache.emplace(std::pair{ n, mode },
			listed{ combine({ n, 0, 0 }), 1 }).first->second;
	}

	// ── frames ────────────────────────────────────────────────────────
	static constexpr rank after_all{ static_cast<size_t>(-1), 0 };
	/// An open join.
	struct frame {
		bool conj = true;               // conjunction or disjunction
		size_t undo_mark = 0;
		uint64_t version = 0;           // the environment's between members
		/// The compound member being swept; after them all when it has no
		/// key, as nothing rests on it then.
		rank member = after_all;
		std::unordered_set<tref> literal_positions;
		/// The compound members that have a key, by position.
		std::unordered_map<tref, rank> ranks;
		std::unordered_set<tref> spine;             // inner wrappers
		subtree_unordered_map<node, bool> pushed;   // its keys
		trefs literal_results;
	};
	std::vector<frame> frames;

	/// The innermost join when the node entered is one of its members or
	/// inner wrappers: its grandparent in this sweep's walk is the join's
	/// top or a spine wrapper. A deeper node equal to a position is no position.
	frame* member_join() {
		const size_t s = markers.size();
		if (s < sweep_base + 2) return nullptr;
		if (const kind_t k = markers[s - 2].kind; k != join_top && k != spine)
			return nullptr;
		return &frames.back();
	}
	/// Between the two, the keys in force are those before @p r by rank.
	void enter_member(rank r) {
		frames.back().member = r;
		version = ++next_version;
	}
	void leave_member() {
		frames.back().member = after_all;
		version = frames.back().version;
	}
	// ── per-node markers ──────────────────────────────────────────────
	enum kind_t : uint8_t {
		plain,       // descend; rebuild; post-check; memo
		final_,      // no descent, result is final
		spine,       // inner spine wrapper of the innermost join
		join_top,    // opened a join frame
		binder_,     // put its variable on the bound stack
		literal_pos, // a literal conjunct's position; may hold a bound variable
	};
	struct marker {
		tref orig; kind_t kind;
		bool ranked; // a compound member that has a key
		/// The environment's version when the node's own computation
		/// starts. `up` is back at that state by the time it memoises.
		uint64_t version;
		bool bound; // the node's binder variable is on the bound stack
		/// The list that governs the lookups inside the node: its own,
		/// or its parent's for a link and any node not swept as a whole.
		const trefs* list = nullptr;
		bool ok = true;     // `list` lies within every ceiling
		bool memo = false;  // remembered under its own list
		size_t facts = 0;   // the FACT SET it is remembered under
	};
	std::vector<marker> markers;
	/// The markers below it belong to the walk this re-sweep runs inside.
	size_t sweep_base = 0;
	bool no_descend = false;

	tref finish(marker m, tref result) {
		m.kind = final_;
		markers.push_back(m);
		no_descend = true;
		return result;
	}

	// ── memo: (node, FACT SET) -> result ─────────────────────────────
	/// One fact of a FACT SET: a key in force with its value, or a live
	/// side of the RANGE of the term `subject`.
	struct fact {
		enum fact_kind : uint8_t { key_false, key_true, upper, lower };
		tref subject;
		fact_kind kind;
		order_bound bound{};
		bool operator==(const fact& o) const {
			return kind == o.kind && bound.strict == o.bound.strict
				&& bound.at.word == o.bound.at.word
				&& tau::subtree_equals(subject, o.subject)
				&& tau::subtree_equals(bound.at.constant,
					o.bound.at.constant);
		}
		bool operator<(const fact& o) const {
			if (tau::subtree_less(subject, o.subject)) return true;
			return tau::subtree_equals(subject, o.subject) && kind < o.kind;
		}
	};
	struct fact_hash {
		size_t operator()(const fact& f) const {
			const tref c = f.bound.at.constant;
			std::uint64_t seed = 0;
			hash_combine(seed, hash_lcrs_tref<node>{}(f.subject), f.kind,
				f.bound.strict,
				f.bound.at.word ? f.bound.at.word->hash() : 0,
				c ? hash_lcrs_tref<node>{}(c) : 0);
			return static_cast<size_t>(seed);
		}
	};
	fact_sets<fact, fact_hash> sets;
	/// Scratch of `facts_of`, kept to spare an allocation per node.
	std::vector<fact> collected;
	/// (node, fact set) -> result, for this call.
	by_node<node, tref> store;
	/// (node, version) -> result: a repeat visit under one environment
	/// skips forming the fact set.
	by_node<node, tref> fast;

	/// The store of results under the empty fact set, kept across calls,
	/// one per set of switches and keyed by the node and the size limit.
	static by_node<node, tref>* global_store(const path_sweep_options& o) {
#ifdef TAU_CACHE
		using cache_t = by_node<node, tref>;
		static const std::array<cache_t*, 32> stores = [] {
			std::array<cache_t*, 32> s;
			for (cache_t*& c : s)
				c = &tau::template create_cache<cache_t>();
			return s;
		}();
		return stores[size_t{ o.tautologies } | size_t{ o.units_opaque } << 1
			| size_t{ o.compound_neg != nullptr } << 2
			| size_t{ o.backed_terms } << 3
			| size_t{ o.folds_wait } << 4];
#else
		(void)o;
		return nullptr;
#endif // TAU_CACHE
	}
	size_t global_limit() const {
		return opts.compound_neg ? opts.compound_size_max : 0;
	}

	/// The FACT SET of the facts in force that matter to the node of
	/// @p list: the atom keys on it, the live RANGE sides of the terms on
	/// it, by content order; then the compound keys whose list lies within
	/// it. Whichever is shorter is walked: the list or what is in force.
	size_t facts_of(const trefs& list) {
		collected.clear();
		auto add_key = [this](tref k, const entry& e) {
			if (compound(k) || !holds_here(e) || captured(k, e)) return;
			collected.push_back({ k, e.value ? fact::key_true
				: fact::key_false });
		};
		auto add_range = [this](tref t, const range& r) {
			if (live(r.upper)) collected.push_back({ t, fact::upper, r.upper });
			if (live(r.lower)) collected.push_back({ t, fact::lower, r.lower });
		};
		if (list.size() <= keys.size() + ranges.size()) {
			for (tref x : list)
				if (const auto k = keys.find(x); k != keys.end())
					add_key(k->first, k->second);
				else if (const auto r = ranges.find(x); r != ranges.end())
					add_range(r->first, r->second);
		} else {
			for (const auto& [k, e] : keys) if (on(list, k)) add_key(k, e);
			for (const auto& [t, r] : ranges) if (on(list, t)) add_range(t, r);
			std::ranges::sort(collected, std::less<>{});
		}
		const auto atoms = static_cast<std::ptrdiff_t>(collected.size());
		for (tref c : compound_keys) {
			if (!subset(list_of(c), list)) continue;
			if (const entry* e = find_active(c)) collected.push_back({ c,
				e->value ? fact::key_true : fact::key_false });
		}
		const auto from = collected.begin() + atoms;
		std::sort(from, collected.end(), std::less<>{});
		collected.erase(std::unique(from, collected.end()), collected.end());
		size_t id = 0;
		for (const fact& f : collected) id = sets.add(id, f);
		return id;
	}

	/// The result remembered for @p m's node here, or nullptr. On a miss
	/// @p m takes the fact set its result is to be stored under.
	tref memo_find(marker& m) {
		if (const auto it = fast.find({ m.orig, m.version }); it != fast.end())
			return it->second;
		m.facts = facts_of(*m.list);
		tref hit = nullptr;
		if (const auto it = store.find({ m.orig, m.facts }); it != store.end())
			hit = it->second;
		else if (auto* g = m.facts == 0 ? global_store(opts) : nullptr)
			if (const auto it = g->find({ m.orig, global_limit() });
				it != g->end())
					hit = store.emplace(std::pair{ m.orig, m.facts },
						it->second).first->second;
		if (hit) fast.emplace(std::pair{ m.orig, m.version }, hit);
		return hit;
	}
	void memo_store(const marker& m, tref res) {
		// `up` has undone whatever the node's own descent pushed, so the
		// environment is the one `down` saw -- the state the marker's
		// version names.
		DBG(assert(m.version == version);)
		fast.emplace(std::pair{ m.orig, m.version }, res);
		store.emplace(std::pair{ m.orig, m.facts }, res);
		if (m.facts != 0) return;
		// Stored trimmed: a value shared across calls must not carry
		// the sibling of the position that first produced it.
		if (auto* g = global_store(opts)) g->emplace(
			std::pair{ m.orig, global_limit() },
			tau::trim_right_sibling(res));
	}

	const path_sweep_options opts;

	/// One traversal of `n` under the keys currently in force. Re-entrant:
	/// a join whose rebuilt form exposes a literal that was not a key
	/// re-sweeps itself from `up` (see `exposes_new_literal`), on top of
	/// the frames and markers of the traversal in progress.
	tref sweep(tref n) {
		auto f = [this](tref m) { return down(m); };
		auto visit = [this](tref m) {
			if (no_descend) return no_descend = false, false;
			return L::visit(m);
		};
		auto up = [this](tref r) { return this->up(r); };
		const size_t base = sweep_base;
		sweep_base = markers.size();
		tref res = pre_order<node>(n).apply(f, visit, up);
		sweep_base = base;
		return res;
	}

	/// A binder over a constant body is that constant: ∃x.T ≡ T, ∃x.F ≡ F,
	/// and the same for ∀ and the term-level `fex`/`fall`. The hooks do
	/// not fold this shape, and the sweep produces it whenever a body
	/// collapses under the keys in force.
	static tref fold_binder(tref r) {
		const tau& t = tau::get(r);
		if (!t.is(L::top) || !L::is_binder(t[0])) return r;
		tref body = t[0].second();
		if (L::is_true(body) || L::is_false(body)) return body;
		return r;
	}

	/// Whether `rest` -- the join rebuilt by the traversal, in which every
	/// literal position has folded away -- has a top-level literal that
	/// was not a key of the frame that produced it: a non-literal member
	/// (a disjunction, say) that folded to a literal under the keys. Such
	/// a literal is a key for its siblings, which were processed without
	/// it -- the eager substitution found it by re-descending into the
	/// substituted rest; the sweep re-sweeps the join, which pushes it and
	/// terminates since keys only grow along the chain.
	///
	/// A literal position whose processed form differs from its original
	/// (a binder whose body was simplified) is deliberately not a trigger:
	/// its original key was pushed before any sibling was traversed and
	/// folded every sibling occurrence on the way down, so the rewritten
	/// form could only match a sibling that spelled it out to begin with.
	/// Re-sweeping for it would traverse the whole join once per rewritten
	/// binder, which is quadratic on nested quantifiers.
	bool exposes_new_literal(tref rest, const frame& fr) {
		trefs leaves;
		get_leaves<node>(rest, fr.conj ? L::land : L::lor, leaves);
		for (tref l : leaves) {
			const tau& lt = tau::get(l);
			if (!lt.is(L::top)) continue;
			const tau& lc = lt[0];
			if (lc.is(L::land) || L::is_or_like(lc)) continue;
			if (L::is_true(l) || L::is_false(l)) continue;
			const canon_t k = L::canon(l);
			const tref key = k.key;
			const bool value = fr.conj != k.flipped;
			if (auto it = fr.pushed.find(key);
				it != fr.pushed.end() && it->second == value) continue;
			if (const auto v = value_of(key); v && *v == value) continue;
			return true;
		}
		return false;
	}

	// ── down ──────────────────────────────────────────────────────────
	tref down(tref n) {
		DBG(assert(!no_descend);)
		const tau& t = tau::get(n);
		marker m{ n, plain, false, version, false, gov, gov_ok };
		if (!t.is(L::top)) return markers.push_back(m), n;
		if (frame* fr = member_join()) {
			if (fr->literal_positions.contains(n)) return enter_literal(n, m);
			if (fr->spine.contains(n)) {
				m.kind = spine;
				return markers.push_back(m), n;
			}
			if (const auto it = fr->ranks.find(n); it != fr->ranks.end()) {
				enter_member(it->second);
				m.ranked = true;
				m.version = version;
			}
		}
		if (const canon_t k = L::canon(n); const auto v = value_of(k.key))
			return finish(m, L::constant(*v != k.flipped, n));
		const tau& c = t[0];
		// Never memoised: its result is itself.
		if (!L::is_connective(c) || (opts.units_opaque && L::is_binder(c)))
			return finish(m, n);
		// A link of a chain is swept as a part of the chain's node, under
		// its list: listing every link on its own is quadratic in the chain.
		if (markers.size() <= sweep_base
			|| !tau::get(markers.back().orig).is(c.value.nt))
		{
			m.list = &list_of(n);
			m.ok = gov_ok || std::ranges::all_of(ceilings,
				[&m](const trefs* l) { return subset(*m.list, *l); });
			// A ceiling refuses some lookups of a node whose list leaves
			// it, so that node's result is not remembered.
			m.memo = m.ok;
			gov = m.list;
			gov_ok = m.ok;
			if (m.memo) if (const tref hit = memo_find(m))
				return finish(m, hit);
		}
		if (c.is(L::land)) return open_join(n, m, true);
		if (opts.tautologies && c.is(L::lor)) return open_join(n, m, false);
		if (L::is_binder(c)) return enter_binder(n, m);
		return markers.push_back(m), n;
	}

	tref open_join(tref n, marker m, bool conj) {
		frame fr;
		fr.conj = conj;
		fr.undo_mark = undo.size();
		trefs leaves, inner;
		get_leaves<node>(n, conj ? L::land : L::lor, leaves, &inner);
		struct bounding { tref literal; tref key; range_source source; };
		std::vector<bounding> bounding_literals;
		for (tref l : leaves) {
			const tau& lt = tau::get(l);
			if (!lt.is(L::top)) continue;
			const tau& lc = lt[0];
			if (lc.is(L::land) || L::is_or_like(lc)) {
				if (push_compound(l, conj, fr)) {
					pop_keys_to(fr.undo_mark);
					return finish(m, L::constant(!conj, n));
				}
				continue;
			}
			if (L::is_true(l) || L::is_false(l)) continue;
			const canon_t k = L::canon(l);
			const tref key = k.key;
			const bool value = conj != k.flipped;
			if (const auto held = value_of(key)) {
				if (*held == value) continue; // redundant
				// A contradiction (conjunction) or a tautology
				// (disjunction): the join is decided here.
				pop_keys_to(fr.undo_mark);
				return finish(m, L::constant(!conj, n));
			}
			std::optional<range_source> source;
			// A crossing RANGE decides the join as a key held both ways.
			const rank of = L::is_connective(under_negation(l))
				? next_rank(l, fr) : rank{};
			if (push_key(key, value, &source, of)
				|| push_asymmetry(key, value))
			{
				pop_keys_to(fr.undo_mark);
				return finish(m, L::constant(!conj, n));
			}
			fr.pushed.emplace(key, value);
			fr.literal_positions.insert(l);
			if (source) bounding_literals.push_back(
				{ l, key, std::move(*source) });
		}
		// A literal strictly looser than its term's RANGE, as another
		// literal of this junction set it, folds as a key the frame holds;
		// a tie folds nothing (§3 PATH SWEEP).
		for (const auto& [l, key, s] : bounding_literals) {
			const range& r = ranges.find(s.term)->second;
			const range_bound& side = s.upper ? r.upper : r.lower;
			if (tau::subtree_equals(side.key, key)) continue;
			if (const auto it = fr.pushed.find(side.key);
				it == fr.pushed.end() || it->second != side.value)
					continue;
			if (tighter<node>(r.type, s.upper, side, s.bound))
				fr.literal_positions.erase(l);
		}
		for (tref s : inner)
			if (tau::get(s).is(L::top)) fr.spine.insert(s);
		fr.version = version;
		frames.push_back(std::move(fr));
		m.kind = join_top;
		return markers.push_back(m), n;
	}

	/// The rank of the compound member @p l, which it is filed under.
	rank next_rank(tref l, frame& fr) {
		const rank r{ listed_of(l).size, fr.ranks.size() + 1 };
		fr.ranks.emplace(l, r);
		return r;
	}

	/// The keys of `open_join`'s loop for the conjuncts of @p context,
	/// without a frame, a compound conjunct keyed as itself; `false` when
	/// they contradict.
	bool push_context(tref context) {
		for (tref l : get_leaves<node>(context, L::land)) {
			if (L::is_true(l)) continue;
			if (L::is_false(l)) return false;
			const tau& lc = tau::get(l)[0];
			if (lc.is(L::land) || L::is_or_like(lc)) {
				if (!find_active(l)) push_key(l, true);
				continue;
			}
			const canon_t k = L::canon(l);
			const bool value = !k.flipped;
			if (const auto held = value_of(k.key)) {
				if (*held != value) return false;
				continue;
			}
			if (push_key(k.key, value)
				|| push_asymmetry(k.key, value)) return false;
		}
		return true;
	}

	/// Pushes the keys `for_each_derived_key` derives from @p key; `true`
	/// when a key in force says otherwise, which decides the join.
	bool push_asymmetry(tref key, bool value) {
		if constexpr (!is_wff) return false;
		return for_each_derived_key<node>(key, value, [this](tref k, bool v) {
			if (const auto held = value_of(k)) return *held != v;
			return push_key(k, v);
		});
	}

	/// A compound member `l` and its complement as keys, `l` holding its
	/// frame's value; `true` when a key in force contradicts them, which
	/// decides the join.
	bool push_compound(tref l, bool conj, frame& fr) {
		if constexpr (!is_wff) return false;
		if (opts.compound_neg == nullptr) return false;
		const tref nl = opts.compound_neg(l);
		if (nl == nullptr) return false;
		// A member that is a key already folds by it.
		if (const entry* e = find_governed(l)) return e->value != conj;
		const entry* e = find_governed(nl);
		if (e && e->value == conj) return true;
		const rank of = next_rank(l, fr);
		push_key(l, conj, nullptr, of);
		if (!e) push_key(nl, !conj, nullptr, of);
		return false;
	}

	tref enter_binder(tref n, marker m) {
		push_bound(tau::get(n)[0].first());
		m.kind = binder_; m.bound = true;
		return markers.push_back(m), n;
	}

	/// The atom, binder or connective that the (possibly negated) literal
	/// @p n is made of.
	static const tau& under_negation(tref n) {
		const tau& c = tau::get(n)[0];
		return c.is(L::lneg) ? c[0][0] : c;
	}

	tref enter_literal(tref n, marker m) {
		m.kind = literal_pos;
		const tau& inner = under_negation(n);
		// An atom-shaped literal is re-emitted verbatim: nothing inside it
		// can hold a key, and its own key must not fire on itself.
		if (!L::is_connective(inner)) return finish_literal(m, n);
		if (L::is_binder(inner) && opts.units_opaque) return finish_literal(m, n);
		// Compound literal: entered as the member it is, so its own key
		// does not fire on its own subtree (`!(ex v B)` holds its own atom).
		if (L::is_binder(inner)) {
			push_bound(inner.first());
			m.bound = true;
		}
		enter_member(frames.back().ranks.at(n));
		m.ranked = true;
		return markers.push_back(m), n;
	}

	/// A literal position whose subtree is not entered still reports its
	/// (verbatim) form through the literal path of `up`.
	tref finish_literal(marker m, tref n) {
		m.kind = literal_pos;
		markers.push_back(m);
		no_descend = true;
		return n;
	}

	// ── up ────────────────────────────────────────────────────────────
	/// The node's own list governs its post-check; its parent's, after.
	tref up(tref r) {
		const marker m = markers.back();
		markers.pop_back();
		gov = m.list;
		gov_ok = m.ok;
		r = leave(m, r);
		if (markers.empty()) gov = nullptr, gov_ok = true;
		else gov = markers.back().list, gov_ok = markers.back().ok;
		return r;
	}

	tref leave(const marker& m, tref r) {
		switch (m.kind) {
		case final_:
			if (m.ranked) leave_member();
			return r;
		case spine: return r;
		case plain: {
			tref res = post_check(fold_binder(r), m);
			if (m.ranked) leave_member();
			else if (m.memo) memo_store(m, res);
			return res;
		}
		case binder_: {
			pop_bound();
			version = m.version;
			tref res = post_check(fold_binder(r), m);
			if (m.memo) memo_store(m, res);
			return res;
		}
		case literal_pos: {
			if (m.bound) pop_bound();
			if (m.ranked) leave_member();
			r = fold_binder(r);
			frame& fr = frames.back();
			const bool conj = fr.conj;
			if (conj ? L::is_false(r) : L::is_true(r)) return r; // decides the join
			if (conj ? L::is_true(r) : L::is_false(r)) return r; // vanished
			fr.literal_results.push_back(r);
			return L::constant(conj, r); // the spine folds it away
		}
		case join_top: {
			frame fr = std::move(frames.back());
			frames.pop_back();
			pop_keys_to(fr.undo_mark);
			const bool conj = fr.conj;
			tref res = r;
			if (!(conj ? L::is_false(r) : L::is_true(r))) {
				trefs& lits = fr.literal_results;
				std::ranges::stable_sort(lits, L::less);
				lits.erase(std::unique(lits.begin(), lits.end(),
					tau::subtree_equals), lits.end());
				tref block = L::join_all(conj, lits, m.orig);
				res = L::join(conj, block, r);
				if (exposes_new_literal(r, fr)) res = resweep(res, m);
			}
			res = post_check(res, m);
			if (m.ranked) leave_member();
			else if (m.memo) memo_store(m, res);
			return res;
		}
		}
		return r;
	}

	/// @p res, rebuilt from @p m's node, swept again from its top. The
	/// node's list still governs: when @p res holds a key off it, that list
	/// becomes a ceiling over every lookup of the second sweep.
	tref resweep(tref res, const marker& m) {
		const bool ceiled = !subset(list_of(res), *m.list);
		if (ceiled) {
			ceilings.push_back(m.list);
			gov_ok = false;
		}
		res = sweep(res);
		if (ceiled) ceilings.pop_back();
		gov = m.list;
		gov_ok = m.ok;
		return res;
	}

	/// A node that became equal to a key in force only after its subtree
	/// was rewritten still takes the key's value.
	tref post_check(tref r, const marker& m) {
		if (r == m.orig) return r;
		if (const canon_t k = L::canon(r); const auto v = value_of(k.key))
			return L::constant(*v != k.flipped, r);
		return r;
	}
};

/**
 * @internal
 * @brief The formula-level path sweep: within every conjunction, each literal
 * conjunct is assumed (a bare conjunct true, a negated one false) in the rest
 * of the conjunction, and a conjunction whose assumptions contradict collapses
 * to `F`. One traversal, one environment lookup per node; see `path_sweep`.
 * @tparam node Tree node type.
 * @param root Formula to sweep.
 * @param opts Sweep modes (`path_sweep_options`).
 * @return @p root with contradictory conjunctions collapsed to `F`.
 *
 * @par Example
 * @code{.cpp}
 * // "x = 0 && !(x = 0)" collapses to F (see
 * // tests/integration/test_integration-heuristics-syntactic_path_simplification.cpp).
 * tref fm = get_nso_rr("x = 0 && !(x = 0).").value().main->get();
 * tref res = syntactic_path_simplification_simplify_wff<node_t>(fm);
 * CHECK( tau::get(res).equals_F() );
 * @endcode
 * @endinternal
 */
template <NodeType node>
tref syntactic_path_simplification_simplify_wff(tref root,
	path_sweep_options opts = {})
{
	// Substitution must fold `T && T` even for a raw tree.
	use_hooks_guard<node> hooks_on(true);
	return path_sweep<node, true>(opts).run(root);
}

/**
 * @internal
 * @brief The term-level twin of `syntactic_path_simplification_simplify_wff`:
 * within every `bf_and`, each factor is assumed (a bare factor `1`, a negated
 * one `0`) in the rest, and a contradictory conjunction collapses to `0`.
 * @tparam node Tree node type.
 * @param root Boolean term to sweep.
 * @param opts Sweep modes (`path_sweep_options`).
 * @return @p root with contradictory conjunctions collapsed to `0`.
 *
 * @par Example
 * @code{.cpp}
 * // "x & x'" collapses to 0.
 * tref fm = get_bf_nso_rr("", "x & x'").value().main->get();
 * tref res = syntactic_path_simplification_simplify_bf<node_t>(fm);
 * CHECK( tau::get(res).equals_0() );
 * @endcode
 * @endinternal
 */
template <NodeType node>
tref syntactic_path_simplification_simplify_bf(tref root,
	path_sweep_options opts = {})
{
	// Substitution must fold `1 & 1` even for a raw tree.
	use_hooks_guard<node> hooks_on(true);
	opts.folds_wait = pack_widening_holds_folds<node>(
		find_ba_type<node>(root));
	return path_sweep<node, false>(opts).run(root);
}

// ── Public functions ──────────────────────────────────────────────────────────

/** @internal @copydoc syntactic_path_simplification @endinternal */
template <NodeType node>
tref syntactic_path_simplification(tref fm) {
	using tau = tree<node>;
	// No entry cache: the sweep's cross-call memo answers at the root
	// (no fact in force) with one lookup, and the passes before it
	// carry their own caches.
	LOG_TRACE << "syntactic_path_simplification/fm: " << LOG_FM(fm);
	// One sweep with both kinds of assumption in force along every path: a
	// conjunct is true in its siblings, a disjunct false in its siblings. A
	// contradictory conjunction folds to F/0, a tautological disjunction to
	// T/1. It replaces the former contradiction sweep, negation, second
	// sweep and negation, and simplifies at least as much: every path saw
	// only one kind of assumption before.
	path_sweep_options opts;
	opts.tautologies = true;
	tref res = nullptr;
	if (tau::get(fm).is_term()) {
		if (tau::get(fm).equals_0() || tau::get(fm).equals_1()) return fm;
		res = syntactic_path_simplification_simplify_bf<node>(
			push_negation_in<node, false>(fm), opts);
	} else {
		if (tau::get(fm).equals_F() || tau::get(fm).equals_T()) return fm;
		res = push_negation_in<node>(syntactic_path_simplification_simplify_wff<node>(
			normalize_atomic_formula_operators<node, false>(to_nnf<node>(fm)), opts));
	}
	LOG_TRACE << "syntactic_path_simplification/res: " << LOG_FM(res);
	return res;
}

/** @internal @copydoc syntactic_path_simplification_unsat_on_unchanged_negations @endinternal */
template <NodeType node>
tref syntactic_path_simplification_unsat_on_unchanged_negations(tref fm) {
	using tau = tree<node>;
	// The entry cache measured on 2026-08-15 (satisfiability2's
	// mixed_lookback medians 11.23/12.88 s with it vs 11.51/16.09 s
	// without) is now the sweep's cross-call memo at the root: same one
	// lookup on a repeat, and every untouched subtree of a near-repeat
	// answers the same way.
	if (tau::get(fm).is_term()) {
		if (tau::get(fm).equals_0() || tau::get(fm).equals_1()) return fm;
		return syntactic_path_simplification_simplify_bf<node>(fm);
	}
	return syntactic_path_simplification_simplify_wff<node>(fm);
}

template <NodeType node>
tref syntactic_path_simplification_under(tref context, tref fm) {
	auto prepare = [](tref f) {
		return normalize_atomic_formula_operators<node, false>(
			to_nnf<node>(f));
	};
	LOG_TRACE << "syntactic_path_simplification_under/context: "
		<< LOG_FM(context);
	LOG_TRACE << "syntactic_path_simplification_under/fm: " << LOG_FM(fm);
	path_sweep_options opts;
	opts.tautologies = true;
	const tref prepared = prepare(fm);
	tref res = path_sweep<node, true>(opts).run_under(
		prepare(context), prepared);
	// The preparation alone is no simplification.
	if (res == prepared) res = fm;
	else if (res) res = push_negation_in<node>(res);
	LOG_TRACE << "syntactic_path_simplification_under/res: " << LOG_FM(res);
	return res;
}

template <NodeType node>
tref syntactic_path_simplification_unchanged_negations(tref fm,
	tref (*compound_neg)(tref), size_t compound_size_max, bool backed_terms)
{
	using tau = tree<node>;
	// Both kinds of assumption, and `units_opaque` false, so a binder body
	// is entered under the keys in force. What the plain entry runs BEFORE
	// its sweep is left out: no `to_nnf` and no
	// `normalize_atomic_formula_operators`, the two rewrites that would
	// fuse a negation into an atom.
	path_sweep_options opts;
	opts.tautologies = true;
	opts.compound_neg = compound_neg;
	opts.compound_size_max = compound_size_max;
	opts.backed_terms = backed_terms;
	if (tau::get(fm).is_term()) {
		if (tau::get(fm).equals_0() || tau::get(fm).equals_1()) return fm;
		// A term has no negated atoms to preserve, so it takes the
		// same preparation as in the plain entry.
		return syntactic_path_simplification_simplify_bf<node>(
			push_negation_in<node, false>(fm), opts);
	}
	if (tau::get(fm).equals_F() || tau::get(fm).equals_T()) return fm;
	return syntactic_path_simplification_simplify_wff<node>(fm, opts);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__HEURISTICS__SYNTACTIC_PATH_SIMPLIFICATION_TMPL_H__
