// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BACKENDS__BDDS__BDD_HANDLE_H__
#define __IDNI__TAU__BACKENDS__BDDS__BDD_HANDLE_H__

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "backends/bdds/babdd.h"
#include "backends/bdds/var_dict.h"
#include "backends/bdds/bdd_canonical.h"
#include "splitter_types.h"

namespace idni::tau_lang {

template<typename B, bdd_options o> struct bdd_handle;
/// Shared pointer to the interned handle of a BDD over leaf algebra @p B
/// with engine options @p o; the value type the BDD-backed algebras use.
template<typename B, bdd_options o = bdd_options<>::create()>
using hbdd = sp<bdd_handle<B, o>>;

// --- Custom operators for hbdd ---
// hbdd is a shared_ptr, so these give it value semantics: the
// comparisons dereference and compare the wrapped handles; operator==
// also checks the interning invariant that equal contents implies the
// very same handle object. Comparison against bool tests for the
// constant one/zero. The logical operators &, | and ~ forward to the
// handle members below, and both + and ^ denote symmetric difference
// (xor): the Bool engine's own, built from &, | and ~ over any other
// leaf algebra.
/**
 * @brief Three-way comparison of the functions of two handles.
 *
 * Over Bool (sbf), an order that depends only on the two functions and the
 * names of their variables, never on the session's history: by hash(), and
 * two different functions whose hashes meet by canonical_compare, which
 * splits them on their names. A tree orders its sbf constants by their
 * hashes and, when two meet, by this comparison. Over another leaf algebra,
 * the order of the engine's references.
 */
template<typename B, bdd_options o = bdd_options<>::create()>
std::strong_ordering operator<=> (const hbdd<B, o>& x, const hbdd<B, o>& y) {
	if constexpr (std::is_same_v<B, Bool>) {
		if (*x == *y) return std::strong_ordering::equal;
		if (const auto c = x->hash() <=> y->hash(); c != 0) return c;
		return canonical_compare(x, y) <=> 0;
	} else return *x <=> *y;
}
/// Less-than over the wrapped handles.
template<typename B, bdd_options o = bdd_options<>::create()>
auto operator< (const hbdd<B, o>& x, const hbdd<B, o>& y) {
	return (x <=> y) < 0;
}
/// Less-or-equal over the wrapped handles.
template<typename B, bdd_options o = bdd_options<>::create()>
auto operator<= (const hbdd<B, o>& x, const hbdd<B, o>& y) {
	return (x <=> y) <= 0;
}
/// Greater-than over the wrapped handles.
template<typename B, bdd_options o = bdd_options<>::create()>
auto operator> (const hbdd<B, o>& x, const hbdd<B, o>& y) {
	return (x <=> y) > 0;
}
/// Greater-or-equal over the wrapped handles.
template<typename B, bdd_options o = bdd_options<>::create()>
auto operator>= (const hbdd<B, o>& x, const hbdd<B, o>& y) {
	return (x <=> y) >= 0;
}
/// Equality of the wrapped handles. Equal contents must mean the same
/// interned handle; a pair that breaks that is a defect of the interning,
/// reported at the next operation boundary (as a checked error, not an
/// assert, so a release build reports it too). The answer is the equality
/// of the contents either way.
template<typename B, bdd_options o = bdd_options<>::create()>
auto operator== (const hbdd<B, o>& x, const hbdd<B, o>& y) {
	const bool equal = *x == *y;
	// the public handle comparison, not the private reference
	if ((x.get() == y.get()) != equal) {
		result<bool> r;
		r.error(code::runtime_error, "two distinct handles denote one "
			"BDD: the handle table is inconsistent");
		note_pending_failure(std::move(r));
	}
	return equal;
}
/// Negation of `x == y`.
template<typename B, bdd_options o = bdd_options<>::create()>
auto operator!= (const hbdd<B, o>& x, const hbdd<B, o>& y) {
	return !(x == y);
}
// --------------------------------

/// Whether @p x is the constant one (@p b true) or zero (@p b false).
template<typename B, bdd_options o = bdd_options<>::create()>
bool operator==(const hbdd<B, o>& x, bool b) {
	return b ? x->is_one() : x->is_zero();
}

/// Conjunction; forwards to `bdd_handle::operator&`.
template<typename B, bdd_options o = bdd_options<>::create()>
hbdd<B, o> operator&(const hbdd<B, o> &x, const hbdd<B, o> &y) {
	return (*x) & y;
}

/// Disjunction; forwards to `bdd_handle::operator|`.
template<typename B, bdd_options o = bdd_options<>::create()>
hbdd<B, o> operator|(const hbdd<B, o> &x, const hbdd<B, o> &y) {
	return (*x) | y;
}

/// Symmetric difference (xor): the Bool engine's own, built from &, | and ~
/// over any other leaf algebra.
template<typename B, bdd_options o = bdd_options<>::create()>
hbdd<B, o> operator+(const hbdd<B, o> &x, const hbdd<B, o> &y) {
	if constexpr (std::is_same_v<B, Bool>) return (*x) ^ y;
	else return (y & ~x) | (x & ~y);
}

/// Symmetric difference; same as `x + y`.
template<typename B, bdd_options o = bdd_options<>::create()>
hbdd<B, o> operator^(const hbdd<B, o> &x, const hbdd<B, o> &y) {
	return x + y;
}

/// Complement; forwards to `bdd_handle::operator~`.
template<typename B, bdd_options o = bdd_options<>::create()>
hbdd<B, o> operator~(const hbdd<B, o>& x) { return ~(*x); }

/* What both handles share: the order of the variable NAMES. The order of
 * the variables in the engine is the order in which the process first met
 * their names, so it depends on what a session did before. A splitter and a
 * witness, which that order would decide, are computed in the order of the
 * names instead, by Shannon expansion on the least name: the same value with
 * the same names gives the same result in every session. H is the handle
 * type; it gives is_constant, get_vars, sub0, sub1, bit and hfalse.
 */
template <typename H>
struct bdd_by_name {
	using hb = sp<H>;

	/// The name of variable @p v (or of the variable of literal @p v);
	/// x<id> when var_dict has none.
	static std::string var_name(int_t v) {
		const int_t id = v < 0 ? -v : v;
		auto n = var_dict(static_cast<sym_t>(id));
		return n.has_value() ? n.value() : "x" + std::to_string(id);
	}

	/// The variables of this function, ordered by name.
	std::vector<int_t> vars_by_name() const {
		std::vector<std::pair<std::string, int_t>> named;
		for (int_t v : self().get_vars()) named.emplace_back(var_name(v), v);
		std::ranges::sort(named);
		std::vector<int_t> r;
		for (const auto& nv : named) r.push_back(nv.second);
		return r;
	}

	/// v h | v' l, for a variable v
	static hb by_var(int_t v, const hb& h, const hb& l) {
		return (H::bit(true, static_cast<uint_t>(v)) & h)
			| (H::bit(false, static_cast<uint_t>(v)) & l);
	}

	/// The rank of each variable of this function in vars_by_name order.
	std::map<int_t, size_t> name_ranks() const {
		std::map<int_t, size_t> rank;
		for (int_t v : vars_by_name()) rank.emplace(v, rank.size());
		return rank;
	}

	/// The variable of this function of the least rank in @p rank, which
	/// ranks (at least) all its variables: the front of vars_by_name,
	/// without a name lookup or a sort at every level of a recursion.
	int_t least_by_rank(const std::map<int_t, size_t>& rank) const {
		int_t best = 0;
		size_t best_rank = 0;
		for (int_t v : self().get_vars())
			if (const size_t r = rank.at(v); best == 0 || r < best_rank)
				best = v, best_rank = r;
		return best;
	}

	// The splitter candidates: keep one clause (lower), about half of the
	// clauses (middle), all but one (upper) of the DNF, read with the
	// variable of the least name on top. Names, not the engine's ids,
	// decide which clauses go, so the answer does not depend on the order
	// in which the session first saw the names. The names are ordered once,
	// for the whole function (@p rank); every function met in the recursion
	// has a subset of its variables.
	static hb rm_clause_by_name(const hb& x,
		const std::map<int_t, size_t>& rank)
	{
		if (x->is_constant()) return H::hfalse;
		const int_t v = x->least_by_rank(rank);
		hb h = x->sub1(static_cast<size_t>(v)),
			l = x->sub0(static_cast<size_t>(v));
		if (l->is_zero())
			return by_var(v, rm_clause_by_name(h, rank), H::hfalse);
		if (h->is_constant()) return by_var(v, h, rm_clause_by_name(l, rank));
		return by_var(v, rm_clause_by_name(h, rank), l);
	}
	static hb rm_all_except_one_clause_by_name(const hb& x,
		const std::map<int_t, size_t>& rank)
	{
		if (x->is_constant()) return H::hfalse;
		const int_t v = x->least_by_rank(rank);
		hb h = x->sub1(static_cast<size_t>(v)),
			l = x->sub0(static_cast<size_t>(v));
		if (h->is_one()) return H::bit(true, static_cast<uint_t>(v));
		if (l->is_one()) return H::bit(false, static_cast<uint_t>(v));
		if (h->is_zero()) return by_var(v, H::hfalse,
			rm_all_except_one_clause_by_name(l, rank));
		return by_var(v, rm_all_except_one_clause_by_name(h, rank),
			H::hfalse);
	}
	static hb rm_half_clauses_by_name(const hb& x,
		const std::map<int_t, size_t>& rank)
	{
		if (x->is_constant()) return H::hfalse;
		const int_t v = x->least_by_rank(rank);
		hb h = x->sub1(static_cast<size_t>(v)),
			l = x->sub0(static_cast<size_t>(v));
		if (l->is_zero())
			return by_var(v, rm_half_clauses_by_name(h, rank), H::hfalse);
		return by_var(v, h, H::hfalse);
	}

	/// The variable named x<k> for the least k >= 1 whose name this
	/// function does not use: a generator chosen by names alone, never by
	/// the slots a session filled first.
	sym_t fresh_var_by_name() const {
		std::set<std::string> used;
		for (int_t v : self().get_vars()) used.insert(var_name(v));
		for (size_t k = 1; ; ++k)
			if (std::string n = "x" + std::to_string(k); !used.contains(n))
				return var_dict(n);
	}

	/// A splitter of @p f, the function of this handle: some s with
	/// 0 < s < f. lower/middle/upper try to keep one clause / about half
	/// the clauses / all but one clause of the DNF in the order of the
	/// variable names; when the candidate degenerates (F, or equal to f)
	/// -- and always for `bad` -- f is conjoined with a variable it does
	/// not use (fresh_var_by_name).
	static hb split_by_name(const hb& f, splitter_type st) {
		hb s = H::hfalse;
		const auto rank = st == splitter_type::bad
			? std::map<int_t, size_t>{} : f->name_ranks();
		switch(st) {
			case splitter_type::lower:
				s = rm_all_except_one_clause_by_name(f, rank); break;
			case splitter_type::middle:
				s = rm_half_clauses_by_name(f, rank); break;
			case splitter_type::upper:
				s = rm_clause_by_name(f, rank); break;
			case splitter_type::bad: break;
		}
		if (!s->is_zero() && !(*s == *f)) return s;
		return f & H::bit(true, static_cast<uint_t>(f->fresh_var_by_name()));
	}

private:
	const H& self() const { return static_cast<const H&>(*this); }
};

/** Shared-pointer handle over the static bdd<B, o> engine -- the public
 * BDD interface used by sbf_ba and the solver. A handle wraps one
 * bdd_ref; handles are hash-consed in the static maps Mn (nodes) and
 * Mb (leaf constants), so each distinct decoded node or constant has
 * exactly one live handle and pointer equality coincides with value
 * equality (see the operator== check above). The maps hold owning
 * shared_ptrs: a handle lives until a collection (collect) finds that
 * only its map holds it. htrue/hfalse are the interned constant handles,
 * set up by bdd_init().
 */
template<typename B, bdd_options o = bdd_options<>::create()>
struct bdd_handle : bdd_by_name<bdd_handle<B, o>> {
	using bdd_by_name<bdd_handle<B, o>>::var_name;
	using bdd_ref = bdd_reference<o.has_varshift(), o.has_inv_order(), o.id_bits(), o.shiftW>;
	typedef bdd_node<bdd_ref> bdd_node_t;
	typedef std::unordered_map<bdd_node_t, std::shared_ptr<bdd_handle>> mn_type;
	typedef std::map<B, std::shared_ptr<bdd_handle>> mb_type;
	// Built on first use, so a table exists whatever the order in which
	// static initializers run.
	static mn_type& Mn() { static mn_type m; return m; }
	static mb_type& Mb() { static mb_type m; return m; }
	inline static hbdd<B, o> htrue, hfalse;

	// bdd_init seeds the engine and the constant handles.

	/// The order of the engine's references, which follows the session's
	/// history; hash() and the operator<=> of hbdd over Bool do not.
	auto operator<=>(const bdd_handle& x) const { return b <=> x.b; }
	/// Whether the two denote the same function.
	bool operator==(const bdd_handle& x) const { return b == x.b; }

	// Hash-consing factories: return THE handle for a function,
	// creating and interning it (and its bdd universe entry) on
	// first sight. A function the full BDD node table cannot hold
	// (see bdd_node_table_exhausted) gets the interned hfalse, as the
	// engine answers F for it.

	/// Handle for a decoded decision node, keyed in Mn
	static hbdd<B, o> get(const bdd_node_t& x) {
		if (auto it = Mn().find(x); it != Mn().end())
			return it->second;//.lock();
		bdd_ref r = bdd<B, o>::add(x);
		// a full table gave F for x; hfalse is null only while
		// bdd_init interns the F node itself
		if (r == bdd<B, o>::F && hfalse) return hfalse;
		hbdd<B, o> h = std::make_shared<bdd_handle<B, o>>();
		h->b = r;
		Mn().emplace(x, h);
		return h;
	}

	/// Handle for a leaf constant of B, keyed in Mb
	static hbdd<B, o> get(const B& x) {
		if (auto it = Mb().find(x); it != Mb().end())
			return it->second;//.lock();
		bdd_ref r = bdd<B, o>::add(x);
		if (r == bdd<B, o>::F && hfalse) return hfalse;
		hbdd<B, o> h = std::make_shared<bdd_handle<B, o>>();
		h->b = r;
		Mb().emplace(x, h);
		return h;
	}

	/// Handle for a bdd value: dispatch on leaf vs node
	static hbdd<B, o>
	        get(const bdd<B, o>& x) {
		return x.leaf() ? get(std::get<B>(x))
			: get(std::get<bdd_node_t>(x));
	}

	/// Handle for an engine reference: decode, then dispatch
	static hbdd<B, o> get(bdd_ref t) {
		return get(bdd<B, o>::get(t));
	}

	/// Decode this handle's reference into its bdd value
	bdd<B, o> get() const {
		return bdd<B, o>::get(b);
	}

	/// Drops the handles only Mn()/Mb() hold, then frees the engine
	/// entries the other handles do not reach (bdd::sweep). Only between
	/// units of work: a bdd_ref kept anywhere but in a handle may name a
	/// freed entry afterwards. Over a leaf algebra other than Bool only
	/// when forced: the growth that starts an unforced collection is the
	/// default Bool table's.
	static void collect(bool force = true) {
		if (!force) return;
		std::vector<bdd_ref> roots;
		auto keep_held = [&roots](auto& table) {
			std::erase_if(table, [&roots](const auto& e) {
				if (e.second.use_count() == 1) return true;
				roots.push_back(e.second->b);
				return false;
			});
		};
		keep_held(Mn());
		keep_held(Mb());
		bdd<B, o>::sweep(roots);
	}

	/// Whether this function is a constant (depends on no variable).
	bool is_constant() const { return get().leaf(); }

	/// Whether this is the constant zero.
	bool is_zero() const { return b == bdd<B, o>::F; }
	/// Whether this is the constant one.
	bool is_one() const { return b == bdd<B, o>::T; }

	/// The interned constant one.
	static hbdd<B, o> one() {
		return get(bdd<B, o>::T);
	}

	/// The interned constant zero.
	static hbdd<B, o> zero() {
		return get(bdd<B, o>::F);
	}

	/// The literal of variable @p v (> 0): the variable itself when @p b is
	/// true, its complement otherwise.
	static hbdd<B, o> bit(bool b, uint_t v) {
		DBG(assert(v > 0);)
		hbdd<B, o> r = get(bdd<B, o>::bit(
			signed_lit(v, !b)));
		DBG(assert(r);)
		return r;
	}

	/// Constant of B this function collapses to when universally
	/// quantified over all its variables: the conjunction of its leaf
	/// constants.
	B get_uelim() const { return bdd<B, o>::get_uelim(b); }
	/// Constant of B this function collapses to when existentially
	/// quantified over all its variables: the disjunction of its leaf
	/// constants.
	B get_eelim() const { return bdd<B, o>::get_eelim(b); }

	/// Conjunction. Leaf shortcuts: a true/false operand returns the
	/// other operand/hfalse without touching the engine; two leaves
	/// meet directly in B; a single leaf operand is pushed into the
	/// other's leaves via bdd_and(ref, B)
	hbdd<B, o> operator&(const hbdd<B, o>& x) const {
		const bdd<B, o> &xx = x->get();
		const bdd<B, o> &yy = get();
		if (xx.leaf()) {
			if (std::get<B>(xx) == true) return get(b);
			if (std::get<B>(xx) == false) return hfalse;
			if (yy.leaf())
				return	bdd_handle<B, o>::get(
					std::get<B>(xx) & std::get<B>(yy));
			return get(bdd<B, o>::bdd_and(b, std::get<B>(xx)));
		} else if (yy.leaf()) {
			if (std::get<B>(yy) == true) return x;
			if (std::get<B>(yy) == false) return hfalse;
			return get(bdd<B, o>::bdd_and(x->b, std::get<B>(yy)));
		}
		return get(bdd<B, o>::bdd_and(x->b, b));
	}

	/// Disjunction: De Morgan over &, complement being free
	hbdd<B, o> operator|(const hbdd<B, o>& x) const {
		return ~((~x) & (~*this));
	}

	/// Complement
	hbdd<B, o> operator~() const {
		return get(bdd<B, o>::bdd_not(b));
	}

	/// Existential quantification of variable v
	hbdd<B, o> ex(int_t v) const {
		return get(bdd<B, o>::ex(b, lit_var(v)));
	}

	/// Universal quantification of variable v
	hbdd<B, o> all(int_t v) const {
		return get(bdd<B, o>::all(b, lit_var(v)));
	}

	/// Substitute the function x for variable v
	hbdd<B, o>
	subst(size_t v, const hbdd<B, o>& x) const {
		return get(bdd<B, o>::subst(b, (uint_t) v, x->b));
	}

	/// Restrict v := 0 (low cofactor)
	hbdd<B, o> sub0(size_t v) const {
		return get(bdd<B, o>::cofactor(b, (uint_t) v, false));
	}

	/// Restrict v := 1 (high cofactor)
	hbdd<B, o> sub1(size_t v) const {
		return get(bdd<B, o>::cofactor(b, (uint_t) v, true));
	}

	/// Computes exactly
	///   this[v := f|v=0] | this[v := ~(f|v=1)],
	/// i.e. this evaluated at the least (f|v=0) and greatest
	/// (~(f|v=1)) solutions for v of the equation f = 0
	hbdd<B, o>
	condition(size_t v, const hbdd<B, o>& f) const {
		return subst(v, f->sub0(v)) | subst(v, ~(f->sub1(v)));
	}

	/// Enumerate the DNF: f is called once per nonzero clause with its
	/// leaf constant and signed literals; returning false stops the
	/// enumeration (see bdd::dnf)
	void dnf(std::function<bool(const std::pair<B, std::vector<int_t>>&)> f)
		const
	{
		std::vector<int_t> v;
		bdd<B, o>::dnf(b, v, [f](
			const std::pair<B, std::vector<int_t>>& v)
		{
			return f(v);
		});
	}

	/// The full DNF as a set of (leaf constant, literals) clauses
	std::set<std::pair<B, std::vector<int_t>>> dnf() const {
		std::set<std::pair<B, std::vector<int_t>>> r;
		dnf([&r](auto& x) { r.insert(x); return true; });
		return r;
	}

	/// The number of clauses of the DNF, saturating at @p cap.
	size_t dnf_clauses(size_t cap) const {
		std::map<bdd_ref, size_t> memo;
		return bdd<B, o>::dnf_clauses(b, cap, memo);
	}

	/// Print in Shannon form (see bdd::print_factored), with at most
	/// @p budget nodes; false when it ran out.
	bool print_factored(std::ostream& os, size_t budget,
		const auto& name) const
	{
		return bdd<B, o>::print_factored(os, b, budget, name);
	}

	/// The variables this function depends on.
	std::set<int_t> get_vars() const {
		std::set<int_t> r;
		return bdd<B, o>::get_vars(b, r), r;
	}

	/// Witness zero: an assignment of constants of B to variables
	/// under which this function evaluates to zero (see
	/// bdd::get_one_zero); this must have a zero
	result<std::map<int_t, B>> get_one_zero() const {
		result<std::map<int_t, B>> r;
		std::map<int_t, B> m;
		TAU_TRY([[maybe_unused]] bool ok, (bdd<B, o>::get_one_zero(b, m)));
		return r.with_assert_check_value(std::move(m));
	}

	/// Simultaneously substitute the mapped functions for the mapped
	/// variables; unmapped variables are kept
	hbdd<B, o> compose(const std::map<int_t, hbdd<B, o>>& m) const {
		std::map<int_t, bdd_ref> p;
		for (auto& x : m) p.emplace(x.first, x.second->b);
		return get(bdd<B, o>::compose(b, p));
	}

	/// Evaluate under the total assignment m (must cover all vars)
	B eval(std::map<int_t, B>& m) const { return bdd<B, o>::eval(b, m); }

	/** Loewenheim's General Reproductive Solution of f = 0, f being
	 * this function (Taba book, Theorem 1.8): with Z the witness zero
	 * from get_one_zero(), returns phi with
	 *   phi_i = z_i * f + x_i * f'
	 * per variable x_i. Substituting X by phi(X) satisfies f = 0 for
	 * every X, and the image of phi is exactly the solution set
	 * {X | f(X) = 0} (phi fixes every solution). Returns the empty
	 * map when f is zero (any X solves, no substitution needed);
	 * f must not be one (no solution exists). An error is the report of
	 * a failed get_one_zero().
	 */
	result<std::map<int_t, hbdd<B, o>>> lgrs() const {
		result<std::map<int_t, hbdd<B, o>>> r;
		std::map<int_t, hbdd<B, o>> m;
		if (b == bdd<B, o>::F) return r.with_assert_check_value(std::move(m));
		DBG(assert((b != bdd<B, o>::T));)
		TAU_TRY(auto z, get_one_zero());
		for (const auto& kv : z)
			m.emplace(kv.first,	((*this) & get(kv.second)) |
						(bit(true, (uint_t) kv.first) & ~*this));
		return r.with_assert_check_value(std::move(m));
	}

	/// A splitter of this function: some s with 0 < s < this, chosen by
	/// the names of its variables (see bdd_by_name::split_by_name).
	hbdd<B, o> splitter (splitter_type st) {
		return this->split_by_name(get(b), st);
	}

	/// Hash of the wrapped reference.
	std::uint64_t hash() const { return bdd_ref::hash(b); }
#ifndef DEBUG
private:
#endif
	/// The wrapped engine reference.
	bdd_ref b;
};

/** Handle specialization for the two-element algebra Bool, wrapping the
 * bdd<Bool, o> engine specialization. Members not commented here
 * follow the contracts documented on the primary template above; the
 * leaf shortcuts of & and | are unnecessary (the only leaves are the
 * constants the engine already handles), ^ is added on top of the
 * engine's exclusive or and and_many() on top of its n-ary conjunction.
 */

template<bdd_options o>
struct bdd_handle<Bool, o> : bdd_by_name<bdd_handle<Bool, o>> {
	using bdd_by_name<bdd_handle<Bool, o>>::var_name;
	using bdd_ref = bdd_reference<o.has_varshift(), o.has_inv_order(), o.id_bits(), o.shiftW>;
	typedef bdd_node<bdd_ref> bdd_node_t;
	typedef std::unordered_map<bdd_node_t, std::shared_ptr<bdd_handle>> mn_type;
	typedef std::map<Bool, std::shared_ptr<bdd_handle>> mb_type;
	// Built on first use, so a table exists whatever the order in which
	// static initializers run.
	static mn_type& Mn() { static mn_type m; return m; }
	static mb_type& Mb() { static mb_type m; return m; }
	inline static hbdd<Bool, o> htrue, hfalse;

	// bdd_init seeds the engine and the constant handles.

	/// The order of the engine's references, which follows the session's
	/// history; hash() and the operator<=> of hbdd over Bool do not.
	auto operator<=>(const bdd_handle& x) const { return b <=> x.b; }
	/// Whether the two denote the same function.
	bool operator==(const bdd_handle& x) const { return b == x.b; }

	/// Handle for a decoded decision node, keyed in Mn
	static hbdd<Bool, o> get(const bdd_node_t& x) {
		if (auto it = Mn().find(x); it != Mn().end())
			return it->second;//.lock();
		bdd_ref r = bdd<Bool, o>::add(x);
		// a full table, or a reached node cap, gave F for x (see the
		// primary template)
		if (r == bdd<Bool, o>::F && hfalse) return hfalse;
		hbdd<Bool, o> h = std::make_shared<bdd_handle<Bool, o>>();
		h->b = r;
		Mn().emplace(x, h);
		return h;
	}

	/// Handle for an engine reference: decode, then dispatch
	static hbdd<Bool, o> get(bdd_ref t) {
		return get(bdd<Bool, o>::get(t));
	}

	/// The only Bool constants are the interned true/false handles
	static hbdd<Bool, o> get(Bool b) {
		return b == true ? htrue : hfalse;
	}

	/// Decode this handle's reference into its bdd value
	bdd<Bool, o> get() const {
		return bdd<Bool, o>::get(b);
	}

	/// Drops the handles only Mn() holds, then frees the engine entries
	/// the other handles do not reach (bdd::sweep). Only between units of
	/// work: a bdd_ref kept anywhere but in a handle may name a freed entry
	/// afterwards. Unforced, only a default table (no fixed ids) that
	/// passed 2^idW entries and doubled since the last collection.
	static void collect(bool force = true) {
		using engine = bdd<Bool, o>;
		static size_t next_sweep = 0;
		auto entries = [] {
			return engine::Mn.size() + Mn().size()
				+ engine::and_memo.size() + engine::all_memo.size();
		};
		if (!force) {
			if constexpr (o.fixed_ids) return;
			else {
				const auto n = entries();
				if (n < (size_t{1} << o.idW) || n < next_sweep) return;
				// An allocation failure during optional maintenance
				// leaves the engine usable. Retry after more growth.
				next_sweep = 2 * n;
			}
		}
		std::vector<bdd_ref> roots;
		std::erase_if(Mn(), [&roots](const auto& e) {
			if (e.second.use_count() == 1) return true;
			roots.push_back(e.second->b);
			return false;
		});
		engine::sweep(roots);
		if (!force) {
			// A large completed command can leave a much smaller live
			// table. Release its oversized backing arrays at this sweep.
			if (engine::V.capacity() / 4 > engine::V.size())
				engine::V.shrink_to_fit();
			if (engine::free_ids.capacity() / 4 > engine::free_ids.size())
				engine::free_ids.shrink_to_fit();
			if (Mn().bucket_count() / 4 > Mn().size())
				Mn().rehash(Mn().size());
		}
		// Charge the next scan to intervening growth. Include holes in
		// the scan cost when a live handle holds a high-numbered slot.
		next_sweep = 2 * (entries() + engine::free_ids.size());
	}

	/// Whether this function is a constant (depends on no variable).
	bool is_constant() const { return is_one() || is_zero(); }

	/// Whether this is the constant zero.
	bool is_zero() const { return b == bdd<Bool, o>::F; }
	/// Whether this is the constant one.
	bool is_one() const { return b == bdd<Bool, o>::T; }

	/// The interned constant one.
	static hbdd<Bool, o> one() {
		return get(bdd<Bool, o>::T);
	}

	/// The interned constant zero.
	static hbdd<Bool, o> zero() {
		return get(bdd<Bool, o>::F);
	}

	/// The literal of variable @p v (> 0), complemented when @p b is false.
	static hbdd<Bool, o> bit(bool b, uint_t v) {
		DBG(assert(v > 0);)
		hbdd<Bool, o> r = get(bdd<Bool, o>::bit(
			signed_lit(v, !b)));
		DBG(assert(r);)
		return r;
	}

	/// Conjunction of the leaf constants (universal elimination of all variables).
	Bool get_uelim() const { return bdd<Bool, o>::get_uelim(b); }
	/// Disjunction of the leaf constants (existential elimination of all variables).
	Bool get_eelim() const { return bdd<Bool, o>::get_eelim(b); }

	/// Conjunction.
	hbdd<Bool, o> operator&(const hbdd<Bool, o>& x) const {
		return get(bdd<Bool, o>::bdd_and(x->b, b));
	}

	/// Complement.
	hbdd<Bool, o> operator~() const {
		return get(bdd<Bool, o>::bdd_not(b));
	}

	/// Disjunction (De Morgan over & with output inverters).
	hbdd<Bool, o> operator|(const hbdd<Bool, o>& x) const {
		if constexpr (o.has_inv_out()) return ~((~x) & (~*this));
		return get(bdd<Bool, o>::bdd_or(x->b, b));
	}

	/// Exclusive or.
	hbdd<Bool, o> operator^(const hbdd<Bool, o>& x) const {
		return get(bdd<Bool, o>::bdd_xor(x->b, b));
	}

	/// n-ary conjunction of all handles in v (see bdd::bdd_and_many)
	static hbdd<Bool, o> and_many(const std::vector<hbdd<Bool, o>>& v) {
		std::vector<bdd_ref> x;
		for (const auto& e : v) x.push_back(e->b);
		return get(bdd<Bool, o>::bdd_and_many(x));
	}

	/// Existential quantification of variable v
	hbdd<Bool, o> ex(int_t v) const {
		return get(bdd<Bool, o>::ex(b, lit_var(v)));
	}

	/// Universal quantification of variable v
	hbdd<Bool, o> all(int_t v) const {
		return get(bdd<Bool, o>::all(b, lit_var(v)));
	}

	hbdd<Bool, o> quantify(std::vector<uint_t> vs, bool universal) const {
		return get(bdd<Bool, o>::quantify(b, std::move(vs), universal));
	}

	/// The relational product ∃vs (this ∧ x) (see bdd::and_exists)
	hbdd<Bool, o> and_exists(const hbdd<Bool, o>& x, std::vector<uint_t> vs)
		const
	{
		return get(bdd<Bool, o>::and_exists(b, x->b, std::move(vs)));
	}

	/// Substitute the function x for variable v
	hbdd<Bool, o> subst(size_t v, const hbdd<Bool, o>& x) const {
		return get(bdd<Bool, o>::subst(b, (uint_t) v, x->b));
	}

	/// Restrict v := 0 (low cofactor)
	hbdd<Bool, o> sub0(size_t v) const {
		return get(bdd<Bool, o>::sub0(b, (uint_t) v));
	}

	/// Restrict v := 1 (high cofactor)
	hbdd<Bool, o> sub1(size_t v) const {
		return get(bdd<Bool, o>::sub1(b, (uint_t) v));
	}

	/// `this[v := f|v=0] | this[v := ~(f|v=1)]`, as in the primary template.
	hbdd<Bool, o> condition(size_t v, const hbdd<Bool, o>& f) const {
		return subst(v, f->sub0(v)) | subst(v, ~(f->sub1(v)));
	}

	/// Enumerate the DNF clauses; @p f returning false stops the enumeration.
	void dnf(std::function<bool(const std::pair<Bool, std::vector<int_t>>&)>
		f) const
	{
		std::vector<int_t> v;
		bdd<Bool, o>::dnf(b, v, [f](
			const std::pair<Bool, std::vector<int_t>>& v)
		{
			return f(v);
		});
	}

	/// The full DNF as a set of (leaf constant, literals) clauses
	std::set<std::pair<Bool, std::vector<int_t>>> dnf() const {
		std::set<std::pair<Bool, std::vector<int_t>>> r;
		dnf([&r](auto& x) { r.insert(x); return true; });
		return r;
	}

	/// The number of clauses of the DNF, saturating at @p cap.
	size_t dnf_clauses(size_t cap) const {
		std::map<bdd_ref, size_t> memo;
		return bdd<Bool, o>::dnf_clauses(b, cap, memo);
	}

	/// Print in Shannon form (see bdd::print_factored), with at most
	/// @p budget nodes; false when it ran out.
	bool print_factored(std::ostream& os, size_t budget,
		const auto& name) const
	{
		return bdd<Bool, o>::print_factored(os, b, budget, name);
	}

	/// The literals of the nodes on the path from the root along which each
	/// node has one branch to F (+v when its low branch is F, -v when its
	/// high one is), in the order of the path, and the function below the
	/// last of them. This function is the conjunction of the two, and the
	/// function below depends on none of the literals' variables. The path
	/// is walked on no stack: it is as long as the function has such
	/// literals.
	std::pair<std::vector<int_t>, hbdd<Bool, o>> leading_cube() const {
		using eng = bdd<Bool, o>;
		std::vector<int_t> lits;
		bdd_ref y = b;
		while (!eng::leaf(y)) {
			const auto n = eng::get_node(y);
			if (n.l == eng::F)
				lits.push_back(signed_lit(n.v, false)), y = n.h;
			else if (n.h == eng::F)
				lits.push_back(signed_lit(n.v, true)), y = n.l;
			else break;
		}
		return { std::move(lits), get(y) };
	}

	/// Number the subfunctions, children first; see bdd::number_nodes.
	long number_nodes(const auto& f) const {
		std::map<bdd_ref, long> ids;
		return bdd<Bool, o>::number_nodes(b, ids, f);
	}

	/// The variables this function depends on.
	std::set<int_t> get_vars() const {
		std::set<int_t> r;
		return bdd<Bool, o>::get_vars(b, r), r;
	}

	/// Witness zero: an assignment under which this function is zero; this must have a zero.
	result<std::map<int_t, Bool>> get_one_zero() const {
		result<std::map<int_t, Bool>> r;
		std::map<int_t, Bool> m;
		// The path of bdd::get_one_zero, read with the variable of the
		// least name on top, so the witness does not depend on the
		// engine's order.
		if (!is_one()) {
			hbdd<Bool, o> f = get(b);
			while (!f->is_constant()) {
				const int_t v = f->vars_by_name().front();
				hbdd<Bool, o> l = f->sub0(static_cast<size_t>(v));
				const bool high = l->is_one();
				m.emplace(v, high);
				f = high ? f->sub1(static_cast<size_t>(v)) : l;
			}
			return r.with_assert_check_value(std::move(m));
		}
		TAU_TRY([[maybe_unused]] bool ok, (bdd<Bool, o>::get_one_zero(b, m)));
		return r.with_assert_check_value(std::move(m));
	}

	/// Simultaneously substitute the mapped functions for the mapped variables.
	hbdd<Bool, o> compose(const std::map<int_t, hbdd<Bool, o>>& m) const {
		std::map<int_t, bdd_ref> p;
		for (auto& x : m) p.emplace(x.first, x.second->b);
		return get(bdd<Bool, o>::compose(b, p));
	}

	/// Evaluate under the total assignment m (must cover all vars)
	Bool eval(std::map<int_t, Bool>& m) const {
		return bdd<Bool, o>::eval(b, m);
	}

	/// Loewenheim's General Reproductive Solution of `this = 0`, as in the primary template.
	result<std::map<int_t, hbdd<Bool, o>>> lgrs() const {
		result<std::map<int_t, hbdd<Bool, o>>> r;
		std::map<int_t, hbdd<Bool, o>> m;
		if (b == bdd<Bool, o>::F) return r.with_assert_check_value(std::move(m));
		DBG(assert((b != bdd<Bool, o>::T));)
		TAU_TRY(auto z, get_one_zero());
		for (const auto& kv : z)
			m.emplace(kv.first,	((*this) & get(kv.second)) |
						  (bit(true, static_cast<uint_t>(kv.first)) & ~*this));
		return r.with_assert_check_value(std::move(m));
	}

	/// A splitter of this function, as in the primary template.
	hbdd<Bool, o> splitter (splitter_type st) {
		return this->split_by_name(get(b), st);
	}

	/**
	 * @brief A 64-bit hash of this function that depends only on the
	 * function and the names of its variables.
	 *
	 * The engine's references do not: the variable numbers follow the
	 * order in which the process first met the names, and the node ids the
	 * order in which it built the nodes. Over Bool the hash is the value of
	 * the function's multilinear polynomial, which every reduced decision
	 * diagram of the function computes whatever its variable order, at the
	 * point where each variable takes name_point of its name, in the field
	 * of the integers modulo 2^61 - 1. Equal functions over equal names get
	 * equal hashes in every session; two different functions have
	 * different polynomials, which meet at that point only by chance.
	 * Computed once per handle, each node once, and not below a node whose
	 * function a live handle has hashed already. Over another leaf algebra,
	 * the hash of the reference (the primary template).
	 */
	std::uint64_t hash() const {
		if (!hashed) hash_value = name_polynomial(b), hashed = true;
		return hash_value;
	}

	/// The point of the variable named @p name in name_polynomial: an FNV-1a
	/// hash of the name's bytes, taken into 2 .. 2^61 - 2.
	static std::uint64_t name_point(const std::string& name) {
		std::uint64_t h = 14695981039346656037ull;
		for (char c : name)
			h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
		return 2 + h % (name_hash_field::p - 2);
	}

	/// The value of the multilinear polynomial of @p r over Bool at the
	/// point name_point gives (see hash()): 1 for T, 0 for F, and
	/// l + x (h - l) for a node of variable x and cofactors h and l. Each
	/// node once, without recursion (a path is as long as the variables).
	static std::uint64_t name_polynomial(bdd_ref r) {
		using engine = bdd<Bool, o>;
		using F = name_hash_field;
		// the points by variable number, 0 until computed; var_dict never
		// gives a number another name
		static std::vector<std::uint64_t> points;
		auto point = [](uint_t v) {
			if (v >= points.size()) points.resize(size_t{v} + 1, 0);
			if (!points[v]) points[v] = name_point(var_name((int_t) v));
			return points[v];
		};
		std::unordered_map<bdd_ref, std::uint64_t> value;
		auto known = [&value](bdd_ref x) -> std::optional<std::uint64_t> {
			if (engine::leaf(x))
				return std::uint64_t{ x == engine::T ? 1u : 0u };
			if (auto it = value.find(x); it != value.end())
				return it->second;
			return std::nullopt;
		};
		std::vector<bdd_ref> todo{ r };
		while (!todo.empty()) {
			const bdd_ref x = todo.back();
			if (known(x)) { todo.pop_back(); continue; }
			const bdd_node_t n = engine::get_node(x);
			// a function a live handle has hashed already: its value, so
			// a function built on a hashed one in a few new nodes is
			// hashed in as many steps
			if (auto it = Mn().find(n); it != Mn().end()
				&& it->second->hashed)
			{
				value.emplace(x, it->second->hash_value);
				todo.pop_back();
				continue;
			}
			const auto h = known(n.h), l = known(n.l);
			if (!h) todo.push_back(n.h);
			if (!l) todo.push_back(n.l);
			if (!h || !l) continue;
			todo.pop_back();
			value.emplace(x, F::add(*l, F::mul(point(n.v), F::sub(*h, *l))));
			++name_polynomial_nodes;
		}
		return *known(r);
	}

	/// The nodes name_polynomial has evaluated, for the tests of its cost.
	inline static size_t name_polynomial_nodes = 0;

	/// Arithmetic modulo the prime p = 2^61 - 1 in 64-bit words only, the
	/// same on every target.
	struct name_hash_field {
		static constexpr std::uint64_t p = (std::uint64_t{1} << 61) - 1;
		/// @p x modulo p, for any 64-bit @p x.
		static std::uint64_t reduce(std::uint64_t x) {
			x = (x & p) + (x >> 61);
			return x >= p ? x - p : x;
		}
		/// a + b, a - b and a b modulo p, for a, b < p.
		static std::uint64_t add(std::uint64_t a, std::uint64_t b) {
			return reduce(a + b);
		}
		static std::uint64_t sub(std::uint64_t a, std::uint64_t b) {
			return reduce(a + (p - b));
		}
		static std::uint64_t mul(std::uint64_t a, std::uint64_t b) {
			const std::uint64_t a1 = a >> 32, a0 = a & 0xffffffffu,
				b1 = b >> 32, b0 = b & 0xffffffffu;
			// a b = a1 b1 2^64 + m 2^32 + a0 b0 with m = a1 b0 + a0 b1;
			// 2^61 = 1 modulo p, so 2^64 = 8, and with m = m1 2^29 + m0,
			// m 2^32 = m1 + m0 2^32. Every summand stays below 2^62.
			const std::uint64_t m = a1 * b0 + a0 * b1;
			const std::uint64_t mid = (m >> 29)
				+ ((m & ((std::uint64_t{1} << 29) - 1)) << 32);
			return add(add(reduce((a1 * b1) << 3), reduce(mid)),
				reduce(a0 * b0));
		}
	};
#ifndef DEBUG
	private:
#endif
	/// The wrapped engine reference.
	bdd_ref b;
	/// hash(), once computed.
	mutable std::uint64_t hash_value = 0;
	mutable bool hashed = false;
};

/// Trait: true for shared_ptr types (i.e. for hbdd handles)
template<typename T> constexpr bool is_sp{};
template<typename T> constexpr bool is_sp<sp<T>>{true};

/// Overload of babdd.h's get_one for handle types: returns the interned
/// constant one handle instead of a constant of B.
template<typename B> B get_one() requires is_sp<B> {
	return B::element_type::one();
}

/// Overload of babdd.h's get_zero for handle types: returns the interned
/// constant zero handle.
template<typename B> B get_zero() requires is_sp<B> {
	return B::element_type::zero();
}

/// Idempotent per-(B, o) engine setup, which must run before the engine is
/// used (tau_init runs it for the Bool engine of sbf): fixes the T/F
/// references (with output
/// inverters both point at universe entry 0, F carrying the out bit;
/// otherwise F is entry 0 and T entry 1), seeds the universe with the
/// constant entries and interns the htrue/hfalse handles. Over B the
/// entry is the constant one, zero being its out-inverted alias. Over
/// Bool the entries are degenerate sentinel nodes (children pointing at
/// the constants themselves) in place of leaf values, so constant
/// references decode to a node like any other. An engine without NODE_CAP
/// registers its collect with collect_bdd_tables; one with it is emptied by
/// the code that set its cap (bdd_reset), which may keep references outside
/// handles.
template<typename B, bdd_options o = bdd_options<>::create()> void bdd_init() {
	using bdd_ref = bdd_reference<o.has_varshift(), o.has_inv_order(), o.id_bits(), o.shiftW>;
	using engine = bdd<B, o>;

	if (!engine::V.empty()) return;
	if constexpr (o.has_inv_out()) {
		engine::T = bdd_ref(0,0,0);
		engine::F = bdd_ref(0,1,0);
	} else {
		engine::F = bdd_ref(0,0,0);
		engine::T = bdd_ref(0,0,1);
	}
	auto& V = engine::V;
	const auto& T = engine::T;
	const auto& F = engine::F;
	if constexpr (!std::is_same_v<B, Bool>) {
		auto one = get_one<B>();
		V.emplace_back(one);
		engine::Mb.emplace(one, 0);
	} else if constexpr (o.has_varshift()) {
		if constexpr (!o.has_inv_out()) {
			V.emplace_back(F,F);
			engine::Mn.emplace(V[0],0);
			V.emplace_back(T,T);
			engine::Mn.emplace(V[1],1);
		} else {
			V.emplace_back(T,T);
			engine::Mn.emplace(V[0],0);
		}
	} else {
		if constexpr (!o.has_inv_out()) {
			V.emplace_back(0,F,F);
			engine::Mn.emplace(V[0],0);
			V.emplace_back(0,T,T);
			engine::Mn.emplace(V[1],1);
		} else {
			V.emplace_back(0, T, T);
			engine::Mn.emplace(V[0], 0);
		}
	}
	bdd_handle<B, o>::hfalse = bdd_handle<B, o>::get(F);
	bdd_handle<B, o>::htrue = bdd_handle<B, o>::get(T);
	if constexpr (!o.has_node_cap()) {
		auto& cs = bdd_collectors();
		if (std::find(cs.begin(), cs.end(), &bdd_handle<B, o>::collect)
			== cs.end())
			cs.push_back(&bdd_handle<B, o>::collect);
	}
}

/// Empties the Bool universe of (B, o), releasing its storage, and seeds it
/// again with bdd_init; no handle or reference of it may be live across the
/// call. The process-wide full-table flag stays as it is.
template<typename B, bdd_options o = bdd_options<>::create()>
	requires std::same_as<B, Bool>
void bdd_reset() {
	using engine = bdd<B, o>;
	using handle = bdd_handle<B, o>;
	// Assigning a fresh container frees its storage, which clear() keeps.
	auto release = [](auto& x) { x = std::remove_cvref_t<decltype(x)>(); };
	handle::htrue = handle::hfalse = nullptr;
	release(handle::Mn()), release(handle::Mb());
	release(engine::V), engine::Mn.clear(), release(engine::free_ids);
	engine::release_memos();
	if constexpr (o.has_node_cap()) {
		engine::node_cap = SIZE_MAX, engine::node_cap_reached = false;
		engine::stop_hook = nullptr, engine::stopped_by_hook = false;
		engine::poll_countdown = engine::stop_poll_interval;
	}
	bdd_init<B, o>();
}

/// A constant whose DNF has more clauses prints in Shannon form.
inline constexpr size_t bdd_print_dnf_clauses = 256;
// a canonical cover of more than 12 atoms is printed up to the same bound
static_assert(bdd_canonical_detail::diagram_max_clauses
	== bdd_print_dnf_clauses);
/// The most nodes a constant prints in Shannon form.
inline constexpr size_t bdd_print_factored_nodes = size_t{1} << 20;

/// Prints @p f as `1`, `0`, or its DNF clauses joined by ` | `, each clause
/// an optional `{constant}` followed by its literals (`x` or `x'`) by name
/// from var_dict; a literal whose name var_dict cannot give is omitted.
/// A DNF of more than bdd_print_dnf_clauses clauses prints in Shannon form
/// instead (see bdd::print_factored), whose size follows the BDD's; past
/// bdd_print_factored_nodes nodes it ends in `...` and leaves an error.
/// Over Bool, a function prints its canonical clauses (printed_clauses)
/// instead: of at most 12 atoms however many (at most 2048), of more atoms
/// when they are at most 256.
/// A null handle prints as `null`.
template<typename B, bdd_options o = bdd_options<>::create()>
std::ostream& operator<<(std::ostream& os, const hbdd<B, o>& f) {
	if (!f) return os << "null";
	if (f == bdd_handle<B, o>::htrue) return os << '1';
	if (f == bdd_handle<B, o>::hfalse) return os << '0';
	// Over Bool, a function prints the clauses of the canonical order of
	// atoms (bdd_canonical.h, printed_clauses), so its text does not depend
	// on the session; any other, and one printed_clauses leaves to the
	// engine, prints the engine's clauses (dnf), or in Shannon form when
	// they are more than bdd_print_dnf_clauses, counted before they are
	// built.
	auto canonical = printed_clauses(f);
	if (!canonical && f->dnf_clauses(bdd_print_dnf_clauses + 1)
		> bdd_print_dnf_clauses)
	{
		auto name = [](uint_t v) {
			auto n = var_dict(static_cast<sym_t>(v));
			if (n.has_value()) return n.value();
			note_pending_failure(std::move(n));
			return std::string("?");
		};
		if (!f->print_factored(os, bdd_print_factored_nodes, name)) {
			os << "...";
			result<bool> r;
			r.error(code::out_of_range, "the constant is too large to "
				"print", {{label::limit, bdd_print_factored_nodes}});
			note_pending_failure(std::move(r));
		}
		return os;
	}
	std::set<std::pair<B, std::vector<int_t>>> dnf = canonical
		? std::move(*canonical) : f->dnf();
	size_t n = dnf.size();
	std::set<std::string> ss;
	for (auto& c : dnf) {
		std::set<std::string> s;
		assert(!(c.first == false));
		std::stringstream t;
		if (!(c.first == true)) t << '{' << c.first << '}';
		for (int_t v : c.second)
			if (auto name = var_dict(v < 0 ? -v : v); name.has_value())
				s.insert(v < 0 ? name.value() + "'" : name.value());
			// the report of the literal waits for the next boundary
			else note_pending_failure(std::move(name));
		bool first = true;
		for (auto& x : s) {
			if (!first) t << " "; else first = false;
			t << x;
		}
		ss.insert(t.str());
	}
	// The separator count comes from the deduped set, not dnf.
	n = ss.size();
	for (auto& s : ss) {
		os << s;
		if (--n) os << " | ";
	}
	return os;
}

} // namespace idni::tau_lang

#endif
