// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "boolean_algebras/tau/tau_ba.h"

#include <map>
#include <set>
#include <unordered_map>

#include "tau_spec.h"
#include "tau_diagnostics.h"
#include "reset_hooks.h"
#include "ltl_aba_limits.h"
#include "boolean_algebras/ba_pack_traits.h"
#include "backends/bdds/babdd.h"

#include <algorithm>
#include <cctype>
#include <deque>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "tau_ba"

namespace idni::tau_lang {

// tau_memory_budget.h, which comes later (private_session_scope)
inline int& with_budget_depth();

namespace detail {

// Memos for the normalize passes on immutable tau constants: trees are
// hash-consed, so keying by the constant's main tref turns a repeat pass
// into a lookup, and a row lives as long as its key tree.
template <typename node>
struct tau_decision_cache {
	/// Memo of `normalize_tau`: main tree -> normalized main. One table
	/// per routing: under `ltl-semantics finite` a constant is read over
	/// finite traces at command level and over infinite ones inside an LTL
	/// decision (`ltl_finite_routing`), and the normal forms can differ.
	static auto& normalize_memo() {
		using cache_t = subtree_unordered_map<node, tref>;
		static cache_t& inf = tree<node>::template create_cache<cache_t>();
		static cache_t& fin = tree<node>::template create_cache<cache_t>();
		return ltl_finite_routing() ? fin : inf;
	}
	/// Memo of `normalize_for_splitter`: main tree -> normalized formula,
	/// one table per routing as for `normalize_memo`.
	static auto& splitter_normalize_memo() {
		using cache_t = subtree_unordered_map<node, tref>;
		static cache_t& inf = tree<node>::template create_cache<cache_t>();
		static cache_t& fin = tree<node>::template create_cache<cache_t>();
		return ltl_finite_routing() ? fin : inf;
	}
	/// The main of a complement built by `operator~` -> the main of the
	/// element it negates (`negates_realizable`). Simplified complements
	/// keep that link only under the routing that simplified them.
	static auto& complement_bases() {
		using cache_t = subtree_unordered_map<node, tref>;
		static cache_t& inf = tree<node>::template create_cache<cache_t>();
		static cache_t& fin = tree<node>::template create_cache<cache_t>();
		return ltl_finite_routing() ? fin : inf;
	}
	/// The term of an intersection -> whether the compilation that keeps
	/// the start of each operand refused it (`main_with_own_starts`). One
	/// table per routing as for `normalize_memo`: over finite traces the
	/// compilation writes each start as a clause of its own, and refuses
	/// a literal it cannot write so (compile_program_set).
	static auto& own_starts_refused() {
		using cache_t = subtree_unordered_map<node, bool>;
		static cache_t& inf = tree<node>::template create_cache<cache_t>();
		static cache_t& fin = tree<node>::template create_cache<cache_t>();
		return ltl_finite_routing() ? fin : inf;
	}
};

} // namespace detail

// Main formula of `fm` with its temporal quantifiers normalized;
// normalize_scopes=false leaves the formulas below the temporal
// quantifiers as they are. Used by ~, &, |, ^ below so newly combined
// mains stay in a comparable form; the rec relations are left untouched.
template <typename... BAs>
requires BAsPack<BAs...>
static result<tref> normalized_tau_ba_main(const tau_ba<BAs...>& fm) {
	using node = typename tau_ba<BAs...>::node;
	// Memoised per main tree: every Boolean operation on constants
	// (~, &, |, +) normalises the temporal layer of its operands, and the
	// same constants are operands over and over. Same key discipline as
	// cached_tau_ba_predicate: the main tree identifies the element only
	// when it carries no recurrence relations.
	result<tref> r;
	if (!fm.nso_rr.rec_relations.empty()) {
		tref main = fm.nso_rr.main->get();
		TAU_TRY(tref normalized,
			(normalize_temporal_quantifiers<node, false>(main)));
		return r.with_value(normalized);
	}
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	tref key = fm.nso_rr.main->get();
	if (auto it = cache.find(key); it != cache.end())
		return r.with_value(it->second);
	// compute before emplace: normalisation can create new trees, and a
	// rehash of `cache` must not happen with a half-built entry in it.
	TAU_TRY(tref res, (normalize_temporal_quantifiers<node, false>(key)));
	return r.with_value(cache.insert_or_assign(key, res).first->second);
}

// The API decides a program-set expression (api::program_set_realizable);
// api.h is included after the algebras, and the call resolves when the
// member is instantiated.
template <NodeType node> struct api;

// The values of the constants a specification is realizable for, as the
// data game gives them exactly (ltl_aba.h, included after the algebras).
template <NodeType node>
result<tref> ltl_data_game_constants_condition(tref fm);

// The set expression of a set of programs (program_set.h). A set built by
// `~`, `|`, `+`, or by `&` with such an operand, keeps the expression it
// came from beside the Boolean combination of its formulas in its main;
// when the expression reads an input the two differ and the expression
// decides.
namespace tau_ba_detail {

template <typename... BAs>
static tref element_main(const tau_ba<BAs...>& x) {
	return x.nso_rr.main ? x.nso_rr.main->get() : nullptr;
}

template <typename... BAs>
static tref element_term_tree(const tau_ba<BAs...>& x) {
	return x.term ? x.term->get() : nullptr;
}

// Whether the term of @p x is the bare constant `1` or `0` of the term
// form (tau_ba::term_constant): the element prints as that constant.
template <typename... BAs>
static bool has_term_constant(const tau_ba<BAs...>& x) {
	using tau = tree<typename tau_ba<BAs...>::node>;
	tref t = element_term_tree(x);
	return t && (tau::get(t).child_is(tau::bf_t)
		|| tau::get(t).child_is(tau::bf_f));
}

// Whether @p x is a formula in term form (tau_ba::is_term_form) whose main
// the hooks must not fold into the typed `bf_t` or `bf_f`: that prints as
// the formula `T` or `F`, and a term equal to 1 or 0 is committed as the
// term `1` or `0` (decision 12; canonicalize_committed_value reads the
// form from the element). `{ X }:tau | { X }:tau'` has main T, and was
// folded into T before any commit could read its form.
template <typename... BAs>
static bool keeps_term_form(const tau_ba<BAs...>& x) {
	return has_term_constant(x)
		|| (element_term_tree(x) && !x.is_program_set());
}

// Whether @p t calls a definition, also inside the tau constants it holds.
// Its meaning then depends on the session's definitions, and a memo keyed
// by the tree would outlive a redefinition: the same query would answer
// differently after other commands (determinism).
template <typename node>
static bool reads_definitions(tref t) {
	using tau = tree<node>;
	if (!t) return false;
	if (tau::get(t).find_top(is<node, tau::ref>)) return true;
	for (tref c : tau::get(t).select_all([](tref n) {
		return tau::get(n).is_ba_constant(); }))
	{
		const auto& tc = tau::get(c);
		if (!is_spec_type<node>(tc.get_ba_type())) continue;
		if (reads_definitions<node>(
			node::ba::unpack_tau_ba(tc.get_ba_constant()))) return true;
	}
	return false;
}

template <typename... BAs>
static tref expanded_main(const tau_ba<BAs...>& x);

// Whether a literal of the term or formula @p t reads an input stream; a
// literal is read with its definitions applied, since a definition can
// read an input (`p(x) := G(i1[t] = x)`).
template <typename... BAs>
static bool reads_input(tref t) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (!t) return false;
	if (tau::get(t).is(tau::wff)) return atom_has_any_input<node>(t);
	for (tref c : tau::get(t).select_all([](tref n) {
		return tau::get(n).is_ba_constant(); }))
	{
		const auto& tc = tau::get(c);
		if (!is_spec_type<node>(tc.get_ba_type())) continue;
		auto cst = tc.get_ba_constant();
		if (auto* e = std::get_if<tau_ba<BAs...>>(&cst);
			e && reads_input<BAs...>(expanded_main(*e))) return true;
	}
	return false;
}

// The kind of the result of a binary operation on @p x and @p y. A formula
// and a set are a type error that type inference refuses before any
// operation runs; should they meet here, the report waits for the next
// boundary and the formula is read as its set of programs.
template <typename... BAs>
static tau_ba_kind joined_kind(const tau_ba<BAs...>& x,
	const tau_ba<BAs...>& y)
{
	if (x.is_program_set() == y.is_program_set()) return x.kind;
	note_pending_failure(result<void>{}.with_error(code::type_error,
		std::string(messages::formula_and_program_set_do_not_combine)));
	return tau_ba_kind::program_set;
}

// The formula of @p x alone: its rules and main, without its term.
template <typename... BAs>
static tau_ba<BAs...> formula_part(const tau_ba<BAs...>& x) {
	return tau_ba<BAs...>(x.nso_rr.rec_relations, x.nso_rr.main);
}

// @p x marked as a formula written with a read at a relative step other
// than t (tau_ba::written_relative) when @p written. A set of programs
// keeps the start of each of its sets and is not marked.
template <typename... BAs>
static tau_ba<BAs...> marked_written_relative(const tau_ba<BAs...>& x,
	bool written)
{
	if (!written || x.written_relative || x.is_program_set()) return x;
	return tau_ba<BAs...>(x, x.run_update, true);
}

// Whether the set expression of a set of programs reads an input: then
// its decisions and its printing go through the expression.
template <typename... BAs>
static bool has_input_term(const tau_ba<BAs...>& x) {
	return x.is_program_set() && x.term
		&& reads_input<BAs...>(element_term_tree(x));
}

// Whether @p x is read by its normalization alone (run_normalizes_to): an
// update the run carries (tau_ba::run_update), inside a run
// (run_update_scope). Whether it has a program depends on the steps
// before the one it takes effect at, which the element does not know, and
// deciding it from step 0 answers another question: after `i2[0] = 1`,
// `G(O(i2[t] = 1))` has a program, though it has none from step 0. So it
// is 0 or 1 only when its normalization is F or T, none of its paths is
// decided, and the revision decides it with the run's steps. Any other
// value, a tau value of the run that flows into no update among them, is
// decided as a specification is.
template <typename... BAs>
static bool read_with_run(const tau_ba<BAs...>& x) {
	return x.run_update && run_update_depth > 0 && x.nso_rr.main;
}

// Whether the formula of @p x, its main or a recurrence relation, reads a
// step before the one it is read at: a past operator (`S`, `T`, `O`, `H`).
// An update the run carries with such a formula is read by its
// normalization alone (read_with_run).
template <typename... BAs>
static bool reads_steps_before(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	auto reads = [](tref fm) {
		return fm && tau::get(fm).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.child_is(tau::wff_since)
				|| t.child_is(tau::wff_trigger)
				|| t.child_is(tau::wff_once)
				|| t.child_is(tau::wff_historically);
		}) != nullptr;
	};
	if (!x.nso_rr.main) return false;
	if (reads(x.nso_rr.main->get())) return true;
	for (const auto& rel : x.nso_rr.rec_relations)
		if (reads(rel.second->get())) return true;
	return false;
}

// The most complements one intersection holds in an expression and in its
// complement, with the complements pushed to the literals; nullopt when
// every intersection is empty whatever the inputs (it holds `F` or `T'`).
template <NodeType node>
struct complement_counts {
	std::optional<size_t> pos; // of the expression
	std::optional<size_t> neg; // of its complement
};

// The sum of two counts (an intersection), the larger (a union).
static inline std::optional<size_t> sum_counts(
	const std::optional<size_t>& a, const std::optional<size_t>& b)
{
	if (!a || !b) return std::nullopt;
	return *a + *b;
}
static inline std::optional<size_t> max_counts(
	const std::optional<size_t>& a, const std::optional<size_t>& b)
{
	if (!a) return b;
	if (!b) return a;
	return std::max(*a, *b);
}

// The counts of @p e wanted (@p want_pos, @p want_neg), in one pass: a
// symmetric difference holds each operand in both polarities and copies
// nothing. It counts like the expanded `(a & b') | (a' & b)`, its
// complement like `(a & b) | (a' & b')`.
template <NodeType node>
static complement_counts<node> complement_counts_of(
	const program_set_expr<node>& e, bool want_pos, bool want_neg)
{
	using Expr = program_set_expr<node>;
	using kind = typename Expr::kind;
	using tau = tree<node>;
	auto spec_is = [](const Expr& lit, bool one) {
		const auto& t = tau::get(lit.spec);
		return one ? t.equals_T() : t.equals_F();
	};
	switch (e.op) {
	case kind::literal: {
		complement_counts<node> r;
		if (want_pos && !spec_is(e, false)) r.pos = 0;
		if (!want_neg || spec_is(e, true)) return r;
		// The streams of the literal are read with the session's
		// definitions applied, as reads_input reads them: a literal
		// that reaches its streams only through a definition asks for
		// a path as well. The spec as it is when the application
		// fails (the report waits for the next boundary).
		tref spec = e.spec;
		if (tau::get(spec).find_top(is<node, tau::ref>)) {
			use_hooks_guard<node> hooks_on(true);
			auto applied = apply_defs_to_spec<node>(spec);
			if (applied.has_value()) spec = applied.value();
			else note_pending_failure(std::move(applied));
		}
		// A complement of a literal over no stream is none or every
		// program, and asks for no path of its own.
		r.neg = tau::get(spec).find_top(
			is_child<node, tau::io_var>) ? 1 : 0;
		return r;
	}
	case kind::complement: {
		auto a = complement_counts_of<node>(e.args[0], want_neg, want_pos);
		return { a.neg, a.pos };
	}
	case kind::intersection: {
		auto a = complement_counts_of<node>(e.args[0], want_pos, want_neg);
		auto b = complement_counts_of<node>(e.args[1], want_pos, want_neg);
		return { sum_counts(a.pos, b.pos), max_counts(a.neg, b.neg) };
	}
	case kind::set_union: {
		auto a = complement_counts_of<node>(e.args[0], want_pos, want_neg);
		auto b = complement_counts_of<node>(e.args[1], want_pos, want_neg);
		return { max_counts(a.pos, b.pos), sum_counts(a.neg, b.neg) };
	}
	case kind::symmetric_difference: {
		auto a = complement_counts_of<node>(e.args[0], true, true);
		auto b = complement_counts_of<node>(e.args[1], true, true);
		return {
			max_counts(sum_counts(a.pos, b.neg), sum_counts(a.neg, b.pos)),
			max_counts(sum_counts(a.pos, b.pos), sum_counts(a.neg, b.neg)) };
	}
	}
	return { 0, 0 };
}

// The most complements one intersection of @p e holds, with the
// complements of @p e pushed to its literals; nullopt when every
// intersection is empty whatever the inputs (it holds `F` or `T'`).
template <NodeType node>
static std::optional<size_t> complements_per_intersection(
	const program_set_expr<node>& e)
{
	return complement_counts_of<node>(e, true, false).pos;
}

// Whether the input-free term of @p x is empty (@p of_one false) or
// everything (@p of_one true) only as long as the expression it ends up in
// reads no input: two complements in one intersection ask for two paths,
// which one trace has not and an input gives.
template <typename... BAs>
static bool decision_awaits_inputs(const tau_ba<BAs...>& x, bool of_one) {
	using node = typename tau_ba<BAs...>::node;
	using expr = program_set_expr<node>;
	if (!x.is_program_set() || !x.term) return false;
	auto e = program_set_of_term<node>(element_term_tree(x));
	if (!e.has_value()) return note_pending_failure(std::move(e)), false;
	expr pushed = nnf_program_set<node>(
		of_one ? expr::complement(e.value()) : e.value());
	return complements_per_intersection<node>(pushed).value_or(0) >= 2;
}

// Whether the set expression of @p x says more than the main @p main beside
// it, so that the element keeps it and prints it. A complement or a union
// of sets is not the Boolean combination of their formulas in its main,
// which differs from it once the expression reads an input, even when its
// literals read none. A main of F or T that no input changes is the
// element in every expression.
template <typename... BAs>
static bool term_outlives_main(const tau_ba<BAs...>& x, tref main) {
	using node = typename tau_ba<BAs...>::node;
	if (!x.is_program_set() || !x.term) return false;
	if (!main) return true;
	const auto& m = tree<node>::get(main);
	return !((m.equals_F() || m.equals_T())
		&& !decision_awaits_inputs(x, m.equals_T()));
}

// The term of the element: its own, else the constant `{main}:tau` of its
// formula, built with the hooks off so that it stays a leaf.
template <typename... BAs>
static tref element_term(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (tref t = element_term_tree(x); t) return t;
	use_hooks_guard<node> hooks_off(false);
	return tau::get(tau::bf, tau::get_ba_constant(
		typename node::constant(formula_part(x)), tau_type<node>()));
}

// The constant the term @p t is, when it is one tau constant.
template <typename... BAs>
static std::optional<tau_ba<BAs...>> constant_of_term(tref t) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	const auto& n = tau::get(t);
	if (n.has_child() && n[0].is_ba_constant()
		&& is_tau_type<node>(n[0].get_ba_type()))
	{
		auto cst = n[0].get_ba_constant();
		if (auto* e = std::get_if<tau_ba<BAs...>>(&cst)) return *e;
	}
	return std::nullopt;
}

// The term of the complement of @p x: a double complement is the element.
template <typename... BAs>
static tref complement_term(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false);
	tref t = element_term(x);
	if (tau::get(t).child_is(tau::bf_neg)) return tau::get(t)[0].first();
	return tau::build_bf_neg(t);
}

// The normalized main of @p x for a Boolean operator, which is total: a
// main that does not normalize is used as it is, and the report of the
// failure waits for the next boundary.
template <typename... BAs>
requires BAsPack<BAs...>
static tref normalized_main_or_own(const tau_ba<BAs...>& x) {
	auto normalized = normalized_tau_ba_main(x);
	if (normalized.has_value()) return normalized.value();
	note_pending_failure(std::move(normalized));
	return x.nso_rr.main->get();
}

// A call of a definition: its name and the number of its arguments.
using call_key = std::pair<std::string, size_t>;

template <typename node>
static call_key key_of_call(tref r) {
	using tau = tree<node>;
	call_key key;
	for (tref c : tau::get(r).get_children()) {
		const auto& ct = tau::get(c);
		if (ct.is(tau::sym)) key.first = ct.get_string();
		else if (ct.is(tau::ref_args)) key.second = ct.children_size();
	}
	return key;
}

// The definitions @p x holds, by name and arity of their heads.
template <typename... BAs>
static std::set<call_key> defined_calls(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	std::set<call_key> defined;
	for (const auto& [head, body] : x.nso_rr.rec_relations) {
		tref h = head->get();
		if (!tau::get(h).is(tau::ref))
			h = tau::get(h).find_top(is<node, tau::ref>);
		if (h) defined.insert(key_of_call<node>(h));
	}
	return defined;
}

// The calls in @p main and in the bodies of @p x that no definition of @p x
// answers: the ones the session's definitions answer.
template <typename... BAs>
static std::set<call_key> session_calls(const tau_ba<BAs...>& x, tref main,
	const std::set<call_key>& defined)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	std::set<call_key> calls;
	auto scan = [&](tref t) {
		for (tref r : tau::get(t).select_all(is<node, tau::ref>))
			if (auto k = key_of_call<node>(r); !defined.contains(k))
				calls.insert(k);
	};
	scan(main);
	for (const auto& [head, body] : x.nso_rr.rec_relations)
		scan(body->get());
	return calls;
}

// The definitions of @p x for the name and arity @p key, in order.
template <typename... BAs>
static rewriter::rules definitions_of(const tau_ba<BAs...>& x,
	const call_key& key)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	rewriter::rules out;
	for (const auto& rule : x.nso_rr.rec_relations) {
		tref h = rule.first->get();
		if (!tau::get(h).is(tau::ref))
			h = tau::get(h).find_top(is<node, tau::ref>);
		if (h && key_of_call<node>(h) == key) out.push_back(rule);
	}
	return out;
}

// @p t with the name of every call listed in @p names replaced.
template <typename node>
static tref rename_calls(tref t, const std::map<call_key, std::string>& names,
	std::unordered_map<tref, tref>& memo)
{
	using tau = tree<node>;
	if (auto it = memo.find(t); it != memo.end()) return it->second;
	trefs children;
	bool changed = false;
	for (tref c : tau::get(t).get_children()) {
		tref renamed = rename_calls<node>(c, names, memo);
		changed = changed || renamed != c;
		children.push_back(renamed);
	}
	if (tau::get(t).is(tau::ref))
		if (auto it = names.find(key_of_call<node>(t)); it != names.end()) {
			for (tref& c : children)
				if (tau::get(c).is(tau::sym))
					c = tau::get(tau::sym, it->second);
			changed = true;
		}
	if (!changed) return memo[t] = t;
	const auto value = tau::get(t).value;
	return memo[t] = tau::get(value, children);
}

// The rules of @p a and @p b side by side, for the mains @p am and @p bm
// of an operation on the two constants. A definition is local to the
// constant that holds it: one list of rules gives a call to the first rule
// that matches, so the constant that comes second would read the
// definition of the other when both define a name, and one that defines a
// name would answer the call of the other that means the session's
// definition of it. The name is then changed to a new one in the constant
// that can take it (the later one when both define it differently), in its
// rules and in its main. Two constants that define a name the same way
// share its rules as before.
template <typename... BAs>
requires BAsPack<BAs...>
static rewriter::rules merge_rules_by_name(const tau_ba<BAs...>& a,
	const tau_ba<BAs...>& b, tref& am, tref& bm)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (a.nso_rr.rec_relations.empty() && b.nso_rr.rec_relations.empty())
		return {};
	const auto defined_a = defined_calls<BAs...>(a);
	const auto defined_b = defined_calls<BAs...>(b);
	const auto session_a = session_calls<BAs...>(a, am, defined_a);
	const auto session_b = session_calls<BAs...>(b, bm, defined_b);
	std::map<call_key, std::string> rename_a, rename_b;
	// a name that is no name in either constant
	std::set<std::string> used;
	for (const auto* keys : { &defined_a, &defined_b, &session_a,
		&session_b })
			for (const auto& k : *keys) used.insert(k.first);
	auto fresh = [&used](const call_key& k) {
		for (size_t i = 1;; ++i)
			if (auto name = k.first + "_" + std::to_string(i);
				used.insert(name).second) return name;
	};
	for (const auto& k : defined_b)
		if (session_a.contains(k) || (defined_a.contains(k)
			&& definitions_of<BAs...>(a, k) != definitions_of<BAs...>(b, k)))
				rename_b.emplace(k, fresh(k));
	for (const auto& k : defined_a)
		if (session_b.contains(k)) rename_a.emplace(k, fresh(k));
	// the trees keep their shape: only the names change
	use_hooks_guard<node> hooks_off(false);
	rewriter::rules out;
	auto add = [&](const tau_ba<BAs...>& x, tref& m,
		const std::map<call_key, std::string>& names)
	{
		// one memo per constant: a subtree both mains share is renamed
		// by the names of each, not by those of the first that met it
		std::unordered_map<tref, tref> memo;
		if (!names.empty()) m = rename_calls<node>(m, names, memo);
		for (const auto& [head, body] : x.nso_rr.rec_relations)
			out.emplace_back(
				names.empty() ? head
					: tau::geth(rename_calls<node>(head->get(), names, memo)),
				names.empty() ? body
					: tau::geth(rename_calls<node>(body->get(), names, memo)));
	};
	add(a, am, rename_a);
	add(b, bm, rename_b);
	return out;
}

} // namespace tau_ba_detail

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(const rewriter::rules& rec_relations, htref main)
		: nso_rr({ rec_relations, main }) {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(const rewriter::rules& rec_relations, tref main)
		: nso_rr({ rec_relations, tau::geth(main) }) {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(htref main) : nso_rr({ main }) {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(tref main) : nso_rr({ tau::geth(main) }) {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(const rewriter::rules& rec_relations, tref main,
	tref term)
	: nso_rr(rec_relations, tau::geth(main)),
	  term(term ? tau::geth(term) : htref{}) {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(const tau_ba<BAs...>& x, bool run_update)
	: nso_rr(x.nso_rr), term(x.term), run_update(run_update),
	  kind(x.kind), written_relative(x.written_relative) {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(const tau_ba<BAs...>& x, bool run_update,
	bool written_relative)
	: nso_rr(x.nso_rr), term(x.term), run_update(run_update),
	  kind(x.kind), written_relative(written_relative) {}

template<typename ... BAs> requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba() : nso_rr() {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(tau_ba_kind k, const rewriter::rules& rec_relations,
	tref main, tref term)
	: nso_rr(rec_relations, main ? tau::geth(main) : htref{}),
	  term(term ? tau::geth(term) : htref{}), kind(k) {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::lift(const tau_ba<BAs...>& f) {
	if (f.is_program_set()) {
		note_pending_failure(result<void>{}.with_error(code::type_error,
			"braces make a set of programs of a term of type tau, not "
			"of a set of programs"));
		return f;
	}
	return tau_ba<BAs...>(tau_ba_kind::program_set, f.nso_rr.rec_relations,
		tau_ba_detail::element_main(f), nullptr);
}

template <typename... BAs>
requires BAsPack<BAs...>
auto tau_ba<BAs...>::operator<=>(const tau_ba<BAs...>&) const = default;

namespace tau_ba_detail {

// Whether @p m reads a stream at a relative offset. Mains that read none
// hold always parts that all start at step 0.
template <typename node>
static bool reads_relative_offset(tref m) {
	using tau = tree<node>;
	return m && tau::get(m).find_top([](tref n) {
		const auto& x = tau::get(n);
		return x.is(tau::shift) || x.is(tau::fwd_shift); });
}

/**
 * @internal
 * @brief The negation @p nnf of the main of a formula constant, in
 * negation normal form, with each always statement outside every temporal
 * operator written as a clause of its own, `φ W F`
 * (program_set_detail::always_as_own_clause).
 *
 * The normalized main holds one always part per clause, so the always
 * statements of the negation are the negations of its sometimes
 * statements, each of which starts at its own lookback. A decision would
 * merge them into one always part that starts at the deepest lookback
 * among them, and the steps before that start would go unasked: the
 * complement of `{ F o1[t] = 0 || F o2[t-1] = 0 }:tau` would leave o1[0]
 * free, where the constant asks o1[0] = 0, and would not be disjoint from
 * it, on finite traces (a trace of one step) and on infinite ones alike.
 * As a clause of its own each keeps its start: over infinite traces
 * `φ W F` is `always φ` from its own deepest lookback, and over finite
 * ones it also asks nothing past the end of the trace. The negation of a
 * merged always part is one sometimes statement of the disjunction of the
 * negated bodies, which keeps the start of the part, and the negation of
 * `φ W F` is `F !φ` (to_nnf, `ψ R T = T`). Negations that read no stream
 * at a relative offset and those of CTL* (`A`, `E`, `-`) are left as they
 * are.
 * @endinternal
 */
template <typename node>
static tref complement_own_starts(tref nnf) {
	if (!reads_relative_offset<node>(nnf)
		|| tau_lang::has_ctl_star_operators<node>(nnf)) return nnf;
	tref own = program_set_detail::always_as_own_clause<node>(nnf);
	if (own != nnf) {
		LOG_DEBUG << "Complement with the start of each of its always "
			"statements: " << LOG_FM(own);
	}
	return own;
}

} // namespace tau_ba_detail

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator~() const {
	// Inside a run an update the run carries keeps the negation in place:
	// its normalization, which reads it (read_with_run), then folds
	// `x & x'` to F. The complement of such an update is one.
	if (tau_ba_detail::read_with_run(*this))
		return tau_ba<BAs...>(tau_ba<BAs...>(nso_rr.rec_relations,
			tau::geth(tau::build_wff_neg(nso_rr.main->get()))), true);
	if (run_update)
		return tau_ba<BAs...>(~tau_ba<BAs...>(*this, false), true);
	// Push the negation in at the end in order to keep normalized forms
	// after double negation of formulas.
	// The negation of the specification is not the complement of its set
	// of programs: one input path breaking it puts a program outside. The
	// expression `x'` is kept beside the negation, and decides once the
	// expression it ends up in reads an input (program_set.h).
	if (is_program_set()) {
		tref t = tau_ba_detail::complement_term(*this);
		if (auto c = tau_ba_detail::constant_of_term<BAs...>(t))
			return lift(*c);
		auto nmain = to_nnf<node>(tau::build_wff_neg(
			tau_ba_detail::normalized_main_or_own(*this)));
		return tau_ba<BAs...>(kind, nso_rr.rec_relations, nmain, t);
	}
	// Each always statement of the complement keeps its start
	// (complement_own_starts).
	auto nmain = tau::geth(tau_ba_detail::complement_own_starts<
		node>(to_nnf<node>(tau::build_wff_neg(
			tau_ba_detail::normalized_main_or_own(*this)))));
	// The main identifies the element only without rec relations.
	if (nso_rr.rec_relations.empty())
		detail::tau_decision_cache<node>::complement_bases()
			.insert_or_assign(nmain->get(), nso_rr.main->get());
	auto nrec_relations = nso_rr.rec_relations;
	return tau_ba_detail::marked_written_relative(
		tau_ba<BAs...>(nrec_relations, nmain), written_relative);
}

/**
 * @internal
 * @brief Whether @p fm is the negation of a specification that is
 * realizable as written (`operator~` records the specification it
 * negates). A program that realizes a specification produces a trace of
 * it, and that trace violates the negation: the negation is not valid
 * over traces, and `is_one` and the validity pass of `normalize_tau` need
 * no trace decision of it. The base's realizability is its own memoized
 * `is_zero`, computed when it is not known yet; an undecided or
 * unrealizable base says nothing about the negation.
 * @endinternal
 */
template <typename... BAs>
requires BAsPack<BAs...>
static bool negates_realizable(const tau_ba<BAs...>& fm) {
	using node = typename tau_ba<BAs...>::node;
	if (!fm.nso_rr.main || !fm.nso_rr.rec_relations.empty()) return false;
	auto& bases = detail::tau_decision_cache<node>::complement_bases();
	auto it = bases.find(fm.nso_rr.main->get());
	if (it == bases.end()) return false;
	auto zero = tau_ba<BAs...>(tree<node>::geth(it->second)).is_zero();
	const bool realizable = zero.has_value() && !zero.value();
	if (realizable)
		LOG_DEBUG << "Negation of a realizable specification, not valid "
			"over traces: " << LOG_FM(fm.nso_rr.main->get());
	return realizable;
}

namespace tau_ba_detail {

/**
 * @internal
 * @brief The main of the input-free intersection term @p t written so that
 * each of its positive literals keeps the start of its own always part, or
 * nullptr when they all start at one step: the conjunction of the mains of
 * its operands is then that main.
 *
 * A decision merges the always parts of a conjunction into one clause that
 * starts at the deepest lookback among them, so the steps before it go
 * unasked for an operand that starts earlier:
 * `{ always o1[t] = 0 }:tau & { always o2[t-1] = 0 }:tau` would admit
 * o1[0] = 1 and would not be below its first operand. The compilation of
 * the term writes each positive literal back to its own start
 * (delay_always_part). A term that calls a session definition is left to
 * the conjunction, since the compiled literals hold the definitions as they
 * are now, and so is a term that is no plain program-set expression (a
 * nested tau constant, rec relations).
 *
 * Over finite traces a complement keeps its starts as well: the negation
 * of a sometimes statement of a complemented literal is an always
 * statement, which the conjunction would start with the always part of
 * the other operands, so that `{F(o1[t] = 0 && [t = 0]) && G o2[t-1] =
 * 1}:tau & {F(o1[t] = 0 && [t = 0])}:tau'` would admit o1[0] = 0. A trace
 * may end before a delayed start, so each start is written there as a
 * clause of its own (compile_program_set).
 *
 * When the starts differ and the compilation refuses the term (a
 * complemented CTL* literal), the conjunction would answer with the merged
 * start: the result is then the error of the meet
 * (messages::tau_meet_own_starts_refused) with the refusal beside it.
 * @endinternal
 */
template <typename... BAs>
requires BAsPack<BAs...>
static result<tref> main_with_own_starts(tref t) {
	using node = typename tau_ba<BAs...>::node;
	using expr = program_set_expr<node>;
	result<tref> r;
	if (reads_input<BAs...>(t) || reads_definitions<node>(t))
		return r.with_value(nullptr);
	auto e = program_set_of_term<node>(t);
	if (!e.has_value()) return r.with_value(nullptr);
	auto prepared = program_set_detail::prepare_literals<node>(e.value());
	if (!prepared.has_value()) return r.with_value(nullptr);
	// the starts of the always parts of the positive literals, and over
	// finite traces those of the always statements of the complements
	// (complement_always_starts), which the compilation keeps there
	std::set<int_t> starts;
	const bool finite = ltl_finite_routing();
	auto collect = [&](const auto& self, const expr& x) -> void {
		if (x.op == expr::kind::complement) {
			if (finite && !x.args.empty() && x.args[0].op
				== expr::kind::literal)
				program_set_detail::complement_always_starts<node>(
					x.args[0].spec, starts);
			return;
		}
		if (x.op == expr::kind::literal) {
			starts.insert(program_set_detail::always_part_lookback<node>(
				x.spec));
			return;
		}
		for (const auto& a : x.args) self(self, a);
	};
	collect(collect, nnf_program_set<node>(prepared.value()));
	if (starts.size() < 2) return r.with_value(nullptr);
	auto compiled = r.merge_take(compile_program_set<node>(e.value()));
	if (!compiled) return r.with_error(code::unsupported_operation,
		messages::tau_meet_own_starts_refused,
		{{label::value, truncate_for_message(
			tree<node>::get(t).to_str())}});
	if (!compiled->input_free || !compiled->formula)
		return r.with_value(nullptr);
	LOG_DEBUG << "Intersection with the starts of its operands: "
		<< LOG_FM(compiled->formula);
	return r.with_value(compiled->formula);
}

/**
 * @internal
 * @brief @p lhs and @p rhs, the mains of the operands of a conjunction,
 * written so that each keeps the starts of its always parts.
 *
 * A decision merges the always statements of a clause into one always part
 * that starts at the deepest lookback among them, where the steps before
 * it go unasked (and over finite traces a trace may end before that start,
 * where the part asks nothing at all). In the
 * conjunction of `{ always o1[t] = 0 }:tau` and `{ always o2[t-1] = 0 }:tau`
 * the first statement would start at step 1, and in that of
 * `{ sometimes (o1[t] = 0 && [t = 0]) && always o2[t-1] = 1 }:tau` with the
 * complement of `{ sometimes (o1[t] = 0 && [t = 0]) }:tau`, the always
 * statement `always (o1[t] != 0 || [t != 0])` would too, leaving o1[0] free:
 * neither conjunction is below its first operand. When the always parts of
 * the two operands start at different steps, whether or not both operands
 * have one, each operand's always part is written as a clause of its own
 * (program_set_detail::always_parts_as_own_clauses), which starts at its
 * own lookback, as in the operand: over infinite traces `φ W F` is
 * `always φ` from there. An operand with a conjunct whose start depends on
 * the clause it ends up in keeps the conjunction as it was. Mains that
 * read no stream at a relative offset and those of CTL* (`A`, `E`, `-`)
 * are left as they are.
 * @endinternal
 */
template <typename node>
static void meet_own_starts(tref& lhs, tref& rhs) {
	if (!lhs || !rhs
		|| !(reads_relative_offset<node>(lhs)
			|| reads_relative_offset<node>(rhs))
		|| tau_lang::has_ctl_star_operators<node>(lhs)
		|| tau_lang::has_ctl_star_operators<node>(rhs)) return;
	tref l = to_nnf<node>(lhs);
	tref r = to_nnf<node>(rhs);
	std::set<int_t> ls, rs;
	program_set_detail::always_part_lookbacks<node>(l, ls);
	program_set_detail::always_part_lookbacks<node>(r, rs);
	// An operand without an always part (only sometimes statements, or
	// the complement of a constant of sometimes statements, whose always
	// statements are clauses of their own) still has the other one's
	// starts written out when they differ.
	std::set<int_t> all = ls;
	all.insert(rs.begin(), rs.end());
	if (all.size() < 2) return;
	tref lo = program_set_detail::always_parts_as_own_clauses<node>(l);
	tref ro = program_set_detail::always_parts_as_own_clauses<node>(r);
	if (!lo || !ro) return;
	LOG_DEBUG << "Conjunction with the starts of its operands: "
		<< LOG_FM(lo) << " and " << LOG_FM(ro);
	lhs = lo;
	rhs = ro;
}

// The error of @p x when it is an intersection whose compilation with the
// start of each operand was refused (main_with_own_starts), else nothing.
// Its main is then the conjunction, which a decision must not read.
template <typename... BAs>
requires BAsPack<BAs...>
static result<void> own_starts_refusal(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	result<void> r;
	tref t = element_term_tree(x);
	if (!x.is_program_set() || !t || !x.nso_rr.rec_relations.empty()
		|| !tau::get(t).child_is(tau::bf_and)) return r;
	auto& memo = detail::tau_decision_cache<node>::own_starts_refused();
	if (auto it = memo.find(t); it != memo.end()) {
		if (!it->second) return r;
	} else if (!reads_relative_offset<node>(element_main(x))) return r;
	auto own = main_with_own_starts<BAs...>(t);
	memo.insert_or_assign(t, !own.has_value());
	(void)r.merge_take(std::move(own));
	return r;
}

} // namespace tau_ba_detail

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator&(const tau_ba<BAs...>& other) const {
	// an operation on an update the run carries is one (run_update)
	if ((run_update || other.run_update) && !is_program_set()
		&& !other.is_program_set())
		return tau_ba<BAs...>(tau_ba<BAs...>(*this, false)
			& tau_ba<BAs...>(other, false), true);
	auto lhs = tau_ba_detail::normalized_main_or_own(*this);
	auto rhs = tau_ba_detail::normalized_main_or_own(other);
	// The intersection of two sets of programs is the conjunction of the
	// specifications, but each operand keeps its own warm-up, which the
	// one always part of the conjunction does not: an operand that came
	// from an expression or reads an input keeps the expression
	// (program_set.h), and an input-free one whose always parts start at
	// different steps is written with each start kept
	// (main_with_own_starts), beside the expression. When that compilation
	// is refused, the element keeps the expression and the conjunction, and
	// its decision gives the refusal (own_starts_refusal).
	using tau_ba_detail::expanded_main, tau_ba_detail::reads_input;
	const tau_ba_kind k = tau_ba_detail::joined_kind(*this, other);
	if (k == tau_ba_kind::program_set) {
		tref t;
		{
			use_hooks_guard<node> hooks_off(false);
			t = tau::build_bf_and(tau_ba_detail::element_term(*this),
				tau_ba_detail::element_term(other));
		}
		tref own = nullptr;
		bool refused = false;
		if (nso_rr.rec_relations.empty()
			&& other.nso_rr.rec_relations.empty()
			&& (tau_ba_detail::reads_relative_offset<node>(lhs)
				|| tau_ba_detail::reads_relative_offset<node>(rhs)))
		{
			// the report of a refusal is given again by the decision
			auto m = tau_ba_detail::main_with_own_starts<BAs...>(t);
			refused = !m.has_value();
			if (!refused) own = m.value();
			detail::tau_decision_cache<node>::own_starts_refused()
				.insert_or_assign(t, refused);
		}
		if (own || refused || term || other.term
			|| reads_input<BAs...>(expanded_main(*this))
			|| reads_input<BAs...>(expanded_main(other)))
		{
			use_hooks_guard<node> hooks_off(false);
			auto rules = tau_ba_detail::merge_rules_by_name<BAs...>(
				*this, other, lhs, rhs);
			return tau_ba<BAs...>(k, rules, own ? own
				: drop_repeated_conjuncts<node>(
					tau::build_wff_and(lhs, rhs)), t);
		}
	}
	// Each operand keeps the starts of its always parts (meet_own_starts).
	if (nso_rr.rec_relations.empty() && other.nso_rr.rec_relations.empty())
		tau_ba_detail::meet_own_starts<node>(lhs, rhs);
	auto nrec_relations = tau_ba_detail::merge_rules_by_name<BAs...>(
		*this, other, lhs, rhs);
	// Two specs that share clauses (a spec and the one it grew into)
	// join with each shared clause once: a copy only multiplies the paths
	// the decisions of the element expand.
	return tau_ba_detail::marked_written_relative(tau_ba<BAs...>(k,
		nrec_relations, drop_repeated_conjuncts<node>(
			tau::build_wff_and(lhs, rhs)), nullptr),
		written_relative || other.written_relative);
}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator|(const tau_ba<BAs...>& other) const {
	// as in operator&
	if ((run_update || other.run_update) && !is_program_set()
		&& !other.is_program_set())
		return tau_ba<BAs...>(tau_ba<BAs...>(*this, false)
			| tau_ba<BAs...>(other, false), true);
	auto lhs = tau_ba_detail::normalized_main_or_own(*this);
	auto rhs = tau_ba_detail::normalized_main_or_own(other);
	// A program of a union of sets is in one operand for every input, which
	// the disjunction of the specifications does not say: the expression is
	// kept beside the disjunction, compiled with a selector when it decides
	// (program_set.h).
	const tau_ba_kind k = tau_ba_detail::joined_kind(*this, other);
	if (k == tau_ba_kind::program_set) {
		use_hooks_guard<node> hooks_off(false);
		auto rules = tau_ba_detail::merge_rules_by_name<BAs...>(
			*this, other, lhs, rhs);
		return tau_ba<BAs...>(k, rules, tau::build_wff_or(lhs, rhs),
			tau::build_bf_or(tau_ba_detail::element_term(*this),
				tau_ba_detail::element_term(other)));
	}
	auto nrec_relations = tau_ba_detail::merge_rules_by_name<BAs...>(
		*this, other, lhs, rhs);
	auto nmain = tau::geth(tau::build_wff_or(lhs, rhs));
	return tau_ba_detail::marked_written_relative(
		tau_ba<BAs...>(nrec_relations, nmain),
		written_relative || other.written_relative);
}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator+(const tau_ba<BAs...>& other) const {
	// as in operator&
	if ((run_update || other.run_update) && !is_program_set()
		&& !other.is_program_set())
		return tau_ba<BAs...>(tau_ba<BAs...>(*this, false)
			+ tau_ba<BAs...>(other, false), true);
	auto lhs = tau_ba_detail::normalized_main_or_own(*this);
	auto rhs = tau_ba_detail::normalized_main_or_own(other);
	// The symmetric difference of sets holds a complement and a union: the
	// expression is kept beside it like theirs (program_set.h).
	const tau_ba_kind k = tau_ba_detail::joined_kind(*this, other);
	if (k == tau_ba_kind::program_set) {
		use_hooks_guard<node> hooks_off(false);
		auto rules = tau_ba_detail::merge_rules_by_name<BAs...>(
			*this, other, lhs, rhs);
		return tau_ba<BAs...>(k, rules, tau::build_wff_xor(lhs, rhs),
			build_bf_xor<node>(tau_ba_detail::element_term(*this),
				tau_ba_detail::element_term(other)));
	}
	// The exclusive or of constants that read back, outside CTL*, is
	// `(x & y') | (x' & y)`, whose complements and meets keep the start of
	// each always statement (complement_own_starts, meet_own_starts): the
	// decision of `x ^ y` would push the negations in itself and merge the
	// negated sometimes statements of an operand into one always part.
	if ((tau_ba_detail::reads_relative_offset<node>(lhs)
			|| tau_ba_detail::reads_relative_offset<node>(rhs))
		&& !tau_lang::has_ctl_star_operators<node>(lhs)
		&& !tau_lang::has_ctl_star_operators<node>(rhs))
		return (*this & ~other) | (~*this & other);
	rewriter::rules nrec_relations =
		tau_ba_detail::merge_rules_by_name<BAs...>(*this, other, lhs, rhs);
	auto nmain = tau::geth(tau::build_wff_xor(lhs, rhs));
	return tau_ba_detail::marked_written_relative(
		tau_ba<BAs...>(nrec_relations, nmain),
		written_relative || other.written_relative);
}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator^(const tau_ba<BAs...>& other) const {
	return *this + other;
}

/// The key trees pin_decided_key keeps alive, oldest first. One deque for
/// the program, whichever translation unit decides, so that setting the cap
/// releases every pin above it.
inline std::deque<htref>& decided_key_pins() {
	static std::deque<htref> pins;
	static const bool reset_registered =
		(on_reset([] { pins.clear(); }), true);
	(void)reset_registered;
	return pins;
}

/// Releases the oldest pins until at most `ba_decision_pins` are held. The
/// option `ba-decision-pins` and the api setter call it when they set the cap.
inline void trim_decided_key_pins() {
	auto& pins = decided_key_pins();
	while (pins.size() > ba_decision_pins) pins.pop_front();
}

/*
 * Memoise a Tau-BA constant/valid test over the element's main tree.
 *
 * `is_zero`/`is_one` are what every layer above probes a Tau-BA leaf with --
 * `nso_ba`'s `operator==(tree, bool)` routes through `node::ba::is_zero/is_one`,
 * so each BDD node reduction over Tau-BA content asks the question at least
 * once. Unlike every other BA in the pack, answering it here costs a full
 * temporal decision procedure (`normalizer` re-normalizes and re-applies the
 * recurrence relations, then `is_tau_formula_sat`/`is_tau_impl` unroll the spec
 * to its unbounded continuation). Quantifier elimination over Tau-BA content
 * asks it tens of thousands of times about a handful of distinct elements, so
 * without memoisation a single elimination step runs for hours. Measured on a
 * `run` over nested conditionals with `:tau` streams: 35843 `is_one` and 35892
 * `is_zero` calls in the first two minutes over *three* distinct elements,
 * driving 71735 `transform_to_execution` and 215590 `normalize` calls; the memo
 * takes those to 11 and 26.
 *
 * This is a memo over an unchanged predicate, so no test pins it directly --
 * the existing tau_ba suites cover the answers and the cost is not something a
 * suite can assert without becoming a timing test.
 *
 * Deliberately NOT under `#ifdef TAU_CACHE`: this keeps the algorithm out of a
 * pathological regime rather than shaving a constant factor, and Debug builds
 * (where `TAU_CACHE` is off) run the same specs and the same tests.
 *
 * Registered through `tree<node>`'s GC-aware cache registry, so entries whose
 * key does not survive a sweep are dropped. Keyed by the element's main tree,
 * which is only a complete identity when the element carries no recurrence
 * relations -- `rewriter::rules` is not a tref-shaped key, and `normalizer`
 * folds those rules into the answer. Elements that carry them are therefore
 * computed uncached.
 */
/// Keeps the trees behind the most recent decided rows alive across the
/// interpreter's per-step sweep, so a decision made for a constant at one
/// step is found again at the next (GitHub #92). The caches themselves are
/// registered with the GC and drop any row whose key does not survive; a
/// pinned key survives. Bounded: the oldest pin is released first once
/// `ba_decision_pins` handles are held, and 0 disables the pinning.
template <typename node>
static void pin_decided_key(tref key) {
	if (ba_decision_pins != 0)
		decided_key_pins().push_back(tree<node>::geth(key));
	trim_decided_key_pins();
}

/**
 * @internal
 * @brief Memoise a Tau-BA constant/valid test over the element's main tree
 * (the note above `pin_decided_key` gives the reasons and the key
 * discipline).
 * @param fm The element to decide.
 * @param cache The memo of this predicate, keyed by main tree; used only
 * when @p fm has no recurrence relations.
 * @param compute Decides the normalized formula: `result<bool>(tref)`.
 * @return The verdict, or the report of a failed normalization or decision
 * (a failure is not memoized).
 * @endinternal
 */
template <typename... BAs>
requires BAsPack<BAs...>
static result<bool> cached_tau_ba_predicate(const tau_ba<BAs...>& fm,
	subtree_unordered_map<typename tau_ba<BAs...>::node, bool>& cache,
	auto&& compute)
{
	using node = typename tau_ba<BAs...>::node;
	result<bool> r;
	if (!fm.nso_rr.rec_relations.empty()
		|| tau_ba_detail::reads_definitions<node>(fm.nso_rr.main->get()))
	{
		auto normalized = r.merge_take(normalizer<node>(fm.nso_rr));
		if (!normalized) return r;
		auto res = r.merge_take(compute(*normalized));
		if (!res) return r;
		return r.with_value(*res);
	}
	tref key = fm.nso_rr.main->get();
	if (auto it = cache.find(key); it != cache.end())
		return r.with_value(it->second);
	auto normalized = r.merge_take(normalizer<node>(fm.nso_rr));
	if (!normalized) return r;
	// compute() before emplace: it can create new trees, and a rehash of
	// `cache` must not happen with a half-built entry in it.
	++tau_ba_predicate_misses;
	auto res = r.merge_take(compute(*normalized));
	if (!res) return r;
	pin_decided_key<node>(key);
	return r.with_value(cache.insert_or_assign(key, *res).first->second);
}

// Splits @p fm into its CNF clauses, an `always` clause further into one
// `always` per clause of its body. Returns 0 with the clauses in @p units,
// or -1 (leaving @p units untouched) when there are fewer than two.
template <typename node>
static int factored_tau_units(tref fm, trefs& units) {
	using tau = tree<node>;
	trefs clauses = get_cnf_wff_clauses<node>(fm);
	for (size_t i = 0; i < clauses.size(); ++i) {
		if (tau::get(clauses[i]).child_is(tau::wff_always)) {
			trefs aw = get_cnf_wff_clauses<node>(
				tau::trim2(clauses[i]));
			clauses[i] = tau::build_wff_always(aw[0]);
			for (size_t j = 1; j < aw.size(); ++j)
				clauses.push_back(
					tau::build_wff_always(aw[j]));
		}
	}
	if (clauses.size() < 2) return -1;
	units = std::move(clauses);
	return 0;
}

// In the body of an `always` unit: a constraint on the time point, a stream
// read at a fixed time point, or a temporal operator of its own.
template <typename node>
static bool at_absolute_time(tref t) {
	using tau = tree<node>;
	const auto& n = tau::get(t);
	return n.is(tau::constraint)
		|| (n.child_is(tau::io_var) && is_io_initial<node>(t))
		|| is_temporal_quantifier<node>(t);
}

/**
 * @brief Whether a unit refers to absolute time.
 *
 * The decision of a formula takes quantities from the formula as a whole,
 * among them the step from which its always part is enforced; a unit or a
 * group decided on its own takes them from itself. An `always` unit whose
 * streams are read at the current step and at steps back from it says the
 * same from every step, so its verdict does not depend on that step. A
 * `sometimes` clause, a stream read at a fixed time point and a constraint
 * on the time point refer to absolute time: their verdict can depend on
 * that step. Two kinds of unit are left to the decision of the whole
 * formula with them: a unit that is no `always` unit, and an `always` unit
 * whose body holds a temporal operator of its own, for which the decision
 * of the whole formula may take another procedure than the decision of a
 * group.
 */
template <typename node>
static bool refers_to_absolute_time(tref unit) {
	using tau = tree<node>;
	return !tau::get(unit).child_is(tau::wff_always)
		|| tau::get(tau::trim2(unit)).find_top(at_absolute_time<node>);
}

/**
 * @internal
 * @brief Per-support-component zero/one decision for a `:tau` constant:
 * its realizability and its validity.
 *
 * `is_zero`/`is_one` decide a constant by running the full temporal decision
 * procedure over its formula. When that formula is a conjunction of units
 * with pairwise disjoint free supports -- the shape a constant takes when
 * independent clauses accumulate into it -- every question pays for all
 * units, although the answer factors: a model of each unit assigns only its
 * own variables, so the programs of units over disjoint supports compose
 * where no unit refers to absolute time (`refers_to_absolute_time`), and
 * validity distributes over conjunction.
 * `factored_tau_realizable`/`factored_tau_valid`
 * decide per unit group and cache the verdicts per group (the `create_cache`
 * discipline of `cached_tau_ba_predicate`, compute before emplace), so a
 * constant that grows by one clause pays for that clause.
 *
 * Supports are compared by variable NAME, not by variable node: `o1[t]`,
 * `o1[t-1]` and `o1[0]` are one stream and must land in one group (a
 * node-identity grouping such as `group_by_shared_vars` would keep them
 * apart); the time offset variable is not part of the support
 * (`get_free_vars` does not descend into io variables). Bound-variable names
 * are included, which can only merge groups, never split them.
 *
 * Conservative gates, each falling back to the monolithic path: any embedded
 * BA constant inside a unit (its support is invisible from the outside), any
 * free variable without a printable name, fewer than two groups, and any
 * unit that refers to absolute time (`refers_to_absolute_time`). A single
 * `always` hull is split into per-unit hulls first (`always` distributes
 * over conjunction). Both decisions are taken at start time 0, which is the
 * only start time the callers use.
 * @endinternal
 */
// Component-wise realizability, the zero test of a constant (decided by
// is_tau_formula_sat, which despite its name decides this realizability);
// -1 = not applicable (fall back), 0 = unrealizable, 1 = realizable. A group whose
// decision fails gives no value and its report; the failure is not cached.
template <typename node>
static result<int> factored_tau_realizable(tref fm) {
	using tau = tree<node>;
	result<int> r;
	trefs units;
	if (factored_tau_units<node>(fm, units) < 0) return r.with_value(-1);
	// one pass over the body of a unit finds an embedded constant and a
	// reference to absolute time
	for (tref u : units)
		if (!tau::get(u).child_is(tau::wff_always)
			|| tau::get(tau::trim2(u)).find_top([](tref t) {
				return tree<node>::get(t).is_ba_constant()
					|| at_absolute_time<node>(t); }))
			return r.with_value(-1);
	std::vector<std::vector<std::string>> supp(units.size());
	for (size_t i = 0; i < units.size(); ++i)
		for (tref v : tau::get(units[i]).get_free_vars()) {
			const std::string& nm = get_var_name<node>(v);
			if (nm.empty()) return r.with_value(-1);
			supp[i].push_back(nm);
		}
	// Group the units by shared names. Each name is looked up once in a map
	// to the component that holds it, and merged components are joined in
	// a union-find over component slots, so the grouping costs near
	// linear in the total support instead of a scan of every component
	// name for every unit. A slot keeps its place in creation order, which
	// the loop below reads; a merged-away slot is left empty. A merge
	// puts the units in the order the earlier name-by-name scan gave: the
	// lowest hit slot, then the unit, then the other hit slots from the
	// last to the first, so the conjunction built per group, its memo key
	// and the order of the decisions stay as they were.
	std::vector<trefs> cc;
	std::vector<size_t> up; // union-find parent of a slot
	auto root = [&up](size_t c) {
		while (up[c] != c) c = up[c] = up[up[c]];
		return c;
	};
	std::unordered_map<std::string, size_t> owner;
	size_t groups = 0;
	for (size_t i = 0; i < units.size(); ++i) {
		std::vector<size_t> hit;
		for (const auto& nm : supp[i])
			if (auto it = owner.find(nm); it != owner.end())
				hit.push_back(root(it->second));
		std::sort(hit.begin(), hit.end());
		hit.erase(std::unique(hit.begin(), hit.end()), hit.end());
		size_t base;
		if (hit.empty()) {
			base = cc.size();
			cc.push_back(trefs{ units[i] });
			up.push_back(base);
			++groups;
		} else {
			base = hit[0];
			cc[base].push_back(units[i]);
			for (size_t k = hit.size(); k-- > 1; ) {
				size_t c = hit[k];
				cc[base].insert(cc[base].end(),
					cc[c].begin(), cc[c].end());
				cc[c].clear();
				up[c] = base;
				--groups;
			}
		}
		for (const auto& nm : supp[i]) owner[nm] = base;
	}
	if (groups < 2) return r.with_value(-1);
	// drop the merged-away slots
	std::erase_if(cc, [](const trefs& g) { return g.empty(); });
	// one memo per routing (finite traces at command level, infinite ones
	// inside an LTL decision), as for the verdicts of is_zero / is_one
	using cache_t = subtree_unordered_map<node, bool>;
	static cache_t& cache_inf = tree<node>::template create_cache<cache_t>();
	static cache_t& cache_fin = tree<node>::template create_cache<cache_t>();
	cache_t& cache = ltl_finite_routing() ? cache_fin : cache_inf;
	bool all_realizable = true;
	for (size_t c = 0; c < cc.size() && all_realizable; ++c) {
		tref f = cc[c][0];
		for (size_t j = 1; j < cc[c].size(); ++j)
			f = tau::build_wff_and(f, cc[c][j]);
		if (auto it = cache.find(f); it != cache.end()) {
			all_realizable = it->second;
			continue;
		}
		// compute() before emplace: it can create new trees, and a
		// rehash of `cache` must not happen with a half-built entry.
		LOG_DEBUG << "Realizability of the component: " << LOG_FM(f);
		auto realizable = r.merge_take(is_tau_formula_sat<node>(f));
		if (!realizable) return r;
		pin_decided_key<node>(f);
		cache.insert_or_assign(f, *realizable);
		all_realizable = *realizable;
	}
	return r.with_value(all_realizable ? 1 : 0);
}

// Unit-wise validity (distributes over conjunction unconditionally);
// -1 = not applicable, 0 = not valid, 1 = valid. A unit whose decision fails
// gives no value and its report; the failure is not cached.
template <typename node>
static result<int> factored_tau_valid(tref fm) {
	using tau = tree<node>;
	result<int> r;
	trefs units;
	if (factored_tau_units<node>(fm, units) < 0) return r.with_value(-1);
	// one memo per routing, as in factored_tau_realizable
	using cache_t = subtree_unordered_map<node, bool>;
	static cache_t& cache_inf = tree<node>::template create_cache<cache_t>();
	static cache_t& cache_fin = tree<node>::template create_cache<cache_t>();
	cache_t& cache = ltl_finite_routing() ? cache_fin : cache_inf;
	bool all = true;
	for (size_t i = 0; i < units.size() && all; ++i) {
		// A unit holding a tau constant that calls a session definition
		// is decided under the definitions as they are now: a verdict
		// kept by the unit's tree would outlive a redefinition.
		const bool memoize
			= !tau_ba_detail::reads_definitions<node>(units[i]);
		if (memoize)
			if (auto it = cache.find(units[i]); it != cache.end()) {
				all = it->second;
				continue;
			}
		// the units before this one are valid. A unit that is not valid
		// ends the loop, and the units after it are not read: it does
		// not refer to absolute time, so it is not valid from any step,
		// and neither is the conjunction.
		if (refers_to_absolute_time<node>(units[i]))
			return r.with_value(-1);
		LOG_DEBUG << "Validity of the unit: " << LOG_FM(units[i]);
		auto imp = r.merge_take(is_tau_impl<node>(tau::_T(), units[i]));
		if (!imp) return r;
		if (memoize) {
			pin_decided_key<node>(units[i]);
			cache.insert_or_assign(units[i], *imp);
		}
		all = *imp;
	}
	return r.with_value(all ? 1 : 0);
}

// Whether the set of programs of the term @p key is empty: the term is
// compiled and the compiled specification decided
// (api::program_set_realizable). Memoized by the term; the memo is one of
// the tree's caches, which a BA option write clears. A term whose constants
// call a session definition is not memoized: the tree outlives a
// redefinition and would answer from the old body.
template <typename... BAs>
requires BAsPack<BAs...>
static result<bool> term_is_zero(tref key) {
	using node = typename tau_ba<BAs...>::node;
	using cache_t = subtree_unordered_map<node, bool>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	result<bool> r;
	const bool memoize = !tau_ba_detail::reads_definitions<node>(key);
	if (memoize)
		if (auto it = cache.find(key); it != cache.end())
			return r.with_value(it->second);
	TAU_TRY(auto expr, program_set_of_term<node>(key));
	auto nonempty = r.merge_take(api<node>::program_set_realizable(expr));
	if (!nonempty) return r;
	if (!memoize) return r.with_value(!*nonempty);
	pin_decided_key<node>(key);
	return r.with_value(cache.insert_or_assign(key, !*nonempty).first->second);
}

template <typename... BAs>
requires BAsPack<BAs...>
result<std::optional<tref>> tau_zero_condition(const tau_ba<BAs...>& x);

namespace tau_ba_detail {
/// Depth of tau_zero_condition in progress: inside it the decisions of
/// the parts of an element are the plain ones.
inline thread_local unsigned zero_condition_depth = 0;

template <typename... BAs>
static bool element_reads_uconst(const tau_ba<BAs...>& x);

/// A condition on the constants is a verdict whatever their values when it
/// is valid or unrealizable (it reads no stream, so it then holds at no
/// value). The normalizer gives T or F for most; one it leaves as a
/// formula (a valid DNF over several constants, the condition of a
/// complement) is decided as an element without constants is: valid by
/// is_tau_impl(T, ·), empty by the realizability is_tau_formula_sat
/// decides, the constants free in both. Any other condition is returned as
/// it is: it is neither valid nor unrealizable. When neither decision gives a verdict, the error of the
/// one that failed is passed on (a decision that fails is no answer that
/// the condition depends on the constants); a verdict of one of them
/// stands whatever the other gave. Memoized by the condition, verdicts and
/// conditions alone, never an error: an undecided one comes back on every
/// is_zero / is_one of its element (the splitter and the strategy export
/// ask in loops), and it reads no stream, so its answer is the same each
/// time.
template <typename node>
static result<tref> decided_condition(tref cond) {
	using tau = tree<node>;
	result<tref> r;
	if (tau::get(cond).equals_T() || tau::get(cond).equals_F())
		return r.with_value(cond);
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& memo = tau::template create_cache<cache_t>();
	if (auto it = memo.find(cond); it != memo.end())
		return r.with_value(it->second);
	TAU_TRY(tref nc, normalizer<node>(cond));
	tref d = cond;
	if (tau::get(nc).equals_T() || tau::get(nc).equals_F()) d = nc;
	else {
		auto valid = is_tau_impl<node>(tau::_T(), nc);
		if (valid.has_value() && valid.value()) d = tau::_T();
		else {
			auto realizable = is_tau_formula_sat<node>(nc);
			if (realizable.has_value() && !realizable.value())
				d = tau::_F();
			else if (!realizable.has_value()) {
				(void)r.merge_take(std::move(realizable));
				return r;
			} else if (!valid.has_value()) {
				(void)r.merge_take(std::move(valid));
				return r;
			}
		}
	}
	memo.emplace(cond, d);
	return r.with_value(d);
}

// The refusal of a set of programs @p x whose formula, with its definitions
// applied, reads a stream at a fixed step before step 0, else nothing. A
// program of the set plays its specification from step 0, so the set is
// anchored there, as a specification is, and such a read is refused as
// there (stream_before_start_message): no program plays that step. The
// emptiness of a set is no zero test of a constant of type tau, whose past
// the system chooses. A constant compared inside the formula keeps its own
// reading: select_top does not look inside a constant. A constant of type
// tau the formula holds is a closed value, decided as in a specification
// (prepare_literal).
template <typename... BAs>
requires BAsPack<BAs...>
static result<void> set_literal_refusal(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	result<void> r;
	if (!x.is_program_set()) return r;
	tref m = expanded_main(x);
	if (!m) return r;
	for (tref v : tau::get(m).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v) && get_io_time_point<node>(v) < 0)
			return r.with_error(code::unsupported_operation, "a "
				+ std::string(messages::
					program_set_literal_before_start_refused)
				+ ": the stream position "
				+ tau::get(v).to_str() + " is before step 0, which no "
				"run plays");
	return r;
}
} // namespace tau_ba_detail

// The reading of an update the run carries (read_with_run): whether its
// normalization is T (@p one) or F. Nothing else is decided, so an
// expression of such values is 0 only when it is a contradiction of its
// parts as written, like `x & x'`. One memo per routing, as for the
// decisions below.
template <typename... BAs>
static result<bool> run_normalizes_to(const tau_ba<BAs...>& x, bool one) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	using cache_t = subtree_unordered_map<node, bool>;
	static cache_t& zero_inf = tau::template create_cache<cache_t>();
	static cache_t& zero_fin = tau::template create_cache<cache_t>();
	static cache_t& one_inf = tau::template create_cache<cache_t>();
	static cache_t& one_fin = tau::template create_cache<cache_t>();
	const bool fin = ltl_finite_routing();
	cache_t& cache = one ? (fin ? one_fin : one_inf)
		: (fin ? zero_fin : zero_inf);
	return cached_tau_ba_predicate(x, cache,
		[one](tref normalized) -> result<bool> {
			const auto& n = tau::get(normalized);
			return result<bool>{}.with_value(
				one ? n.equals_T() : n.equals_F());
		});
}

template <typename... BAs>
requires BAsPack<BAs...>
result<bool> tau_ba<BAs...>::is_zero() const {
	if (!nso_rr.main) return result<bool>{}.with_value(true);
	// An update the run carries is read by its normalization alone, before
	// any reading below: each of them decides the element or its parts.
	if (tau_ba_detail::read_with_run(*this))
		return run_normalizes_to(*this, false);
	if (result<bool> r;
		!r.merge_ok(tau_ba_detail::own_starts_refusal(*this))) return r;
	if (result<bool> r; !r.merge_ok(
		tau_ba_detail::set_literal_refusal(*this))) return r;
	// An element that reads an uninterpreted constant is empty or not
	// according to the constant's value: deciding it with a value chosen
	// for it alone answers another question. Where no condition on the
	// value can be given, its emptiness is undecided, whichever route
	// asks (the comparison hooks put the condition in place where one is
	// given).
	if (tau_ba_detail::zero_condition_depth == 0) {
		auto zc = tau_zero_condition<BAs...>(*this);
		if (!zc.has_value()) {
			result<bool> r;
			(void)r.merge_take(std::move(zc));
			return r;
		}
		// A condition on a constant's value is a verdict only when it is
		// T or F; otherwise the emptiness is undecided here, and the
		// comparison hooks put the condition in place.
		if (tref cond = zc.value().value_or(nullptr)) {
			result<bool> r;
			TAU_TRY(cond, tau_ba_detail::decided_condition<node>(cond));
			if (tau::get(cond).equals_T()) return r.with_value(true);
			if (tau::get(cond).equals_F()) return r.with_value(false);
			std::stringstream ss;
			ss << "the emptiness of " << tau::get(tau_ba_detail::
				element_term(*this)) << " depends on the value of an "
				"uninterpreted constant: it is empty exactly when "
				<< tau::get(cond);
			return r.with_error(code::unsupported_operation, ss.str());
		}
	}
	if (tau_ba_detail::has_input_term(*this)) {
		// The complement of one specification is empty when every program
		// is in it, that is when every trace satisfies it: a causal program
		// produces any one trace. That is the validity the plain element
		// decides, which needs no game.
		using tau = tree<node>;
		tref t = term->get();
		if (tau::get(t).child_is(tau::bf_neg))
			if (auto c = tau_ba_detail::constant_of_term<BAs...>(
				tau::get(t)[0].first()); c && !c->term)
			{
				result<bool> r;
				auto one = r.merge_take(c->is_one());
				if (!one) return r;
				return r.with_value(*one);
			}
		return term_is_zero<BAs...>(t);
	}
	// A verdict is read over finite traces at command level and over
	// infinite ones inside an LTL decision under `ltl-semantics finite`,
	// and the two can differ: one memo per routing, so that the context
	// that asks first does not answer for the other.
	using cache_t = subtree_unordered_map<node, bool>;
	static cache_t& cache_inf = tau::template create_cache<cache_t>();
	static cache_t& cache_fin = tau::template create_cache<cache_t>();
	cache_t& cache = ltl_finite_routing() ? cache_fin : cache_inf;
	return cached_tau_ba_predicate(*this, cache,
		[](tref normalized) -> result<bool> {
			result<bool> r;
			if (ba_component_factoring) {
				auto f = r.merge_take(
					factored_tau_realizable<node>(normalized));
				if (!f) return r;
				if (*f >= 0) return r.with_value(*f == 0);
			}
			LOG_DEBUG << "Realizability of the whole constant: "
				<< LOG_FM(normalized);
			auto realizable = r.merge_take(
				is_tau_formula_sat<node>(normalized));
			if (!realizable) return r;
			return r.with_value(!*realizable);
		});
}

template <typename... BAs>
requires BAsPack<BAs...>
bool tau_ba<BAs...>::is_term_form() const {
	return term && term->get();
}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::term_constant(bool one) {
	const size_t tid = tau_type_id<node>();
	return tau_ba<BAs...>(rewriter::rules{}, one ? tau::_T() : tau::_F(),
		one ? tau::build_bf_t_type(tid) : tau::build_bf_f_type(tid));
}

template <typename... BAs>
requires BAsPack<BAs...>
result<bool> tau_ba<BAs...>::is_one() const {
	if (!nso_rr.main) return result<bool>{}.with_value(false);
	// as in is_zero
	if (tau_ba_detail::read_with_run(*this))
		return run_normalizes_to(*this, true);
	if (result<bool> r;
		!r.merge_ok(tau_ba_detail::own_starts_refusal(*this))) return r;
	if (result<bool> r; !r.merge_ok(
		tau_ba_detail::set_literal_refusal(*this))) return r;
	// An element that reads an uninterpreted constant is every program or
	// not according to the constant's value: it is one exactly when its
	// complement is empty, a condition that is a verdict only when it is
	// T or F (as in is_zero).
	if (tau_ba_detail::zero_condition_depth == 0
		&& tau_ba_detail::element_reads_uconst<BAs...>(*this))
	{
		result<bool> r;
		auto zc = tau_zero_condition<BAs...>(~(*this));
		if (!zc.has_value()) {
			(void)r.merge_take(std::move(zc));
			return r;
		}
		if (tref cond = zc.value().value_or(nullptr)) {
			TAU_TRY(cond, tau_ba_detail::decided_condition<node>(cond));
			if (tau::get(cond).equals_T()) return r.with_value(true);
			if (tau::get(cond).equals_F()) return r.with_value(false);
			std::stringstream ss;
			ss << "whether " << tau::get(tau_ba_detail::element_term(
				*this)) << " holds every program depends on the "
				"value of an uninterpreted constant: it does exactly "
				"when " << tau::get(cond);
			return r.with_error(code::unsupported_operation, ss.str());
		}
	}
	// every program is in the set when none is in its complement
	if (tau_ba_detail::has_input_term(*this))
		return term_is_zero<BAs...>(tau_ba_detail::complement_term(*this));
	// A constant that reads back, outside CTL*, is every program when its
	// complement, whose always statements keep their starts
	// (complement_own_starts), is empty: the validity of its main would
	// read the negation with those statements in one always part.
	if (tref m = nso_rr.main->get(); !is_program_set()
		&& tau_ba_detail::reads_relative_offset<node>(m)
		&& !tau_lang::has_ctl_star_operators<node>(m))
		return (~(*this)).is_zero();
	if (negates_realizable(*this)) return result<bool>{}.with_value(false);
	// A verdict is read over finite traces at command level and over
	// infinite ones inside an LTL decision under `ltl-semantics finite`,
	// and the two can differ: one memo per routing, so that the context
	// that asks first does not answer for the other.
	using cache_t = subtree_unordered_map<node, bool>;
	static cache_t& cache_inf = tau::template create_cache<cache_t>();
	static cache_t& cache_fin = tau::template create_cache<cache_t>();
	cache_t& cache = ltl_finite_routing() ? cache_fin : cache_inf;
	return cached_tau_ba_predicate(*this, cache,
		[](tref normalized) -> result<bool> {
			result<bool> r;
			if (ba_component_factoring) {
				auto f = r.merge_take(
					factored_tau_valid<node>(normalized));
				if (!f) return r;
				if (*f >= 0) return r.with_value(*f == 1);
			}
			LOG_DEBUG << "Validity of the whole constant: "
				<< LOG_FM(normalized);
			auto valid = r.merge_take(
				is_tau_impl<node>(tau::_T(), normalized));
			if (!valid) return r;
			return r.with_value(*valid);
		});
}

namespace tau_ba_detail {

template <typename... BAs>
static bool element_reads_uconst(const tau_ba<BAs...>& x);

// Whether the tree @p t reads an uninterpreted constant, also through the
// tau constants it holds.
template <typename... BAs>
static bool reads_uconst(tref t) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (!t) return false;
	if (tau::get(t).find_top(is_uconst<node>)) return true;
	for (tref c : tau::get(t).select_all([](tref n) {
		return tau::get(n).is_ba_constant(); }))
	{
		const auto& tc = tau::get(c);
		if (!is_spec_type<node>(tc.get_ba_type())) continue;
		auto cst = tc.get_ba_constant();
		if (auto* e = std::get_if<tau_ba<BAs...>>(&cst);
			e && element_reads_uconst<BAs...>(*e)) return true;
	}
	return false;
}

// The main of @p x with its own rules and the session's definitions
// applied: a constant read only in a definition's body is read by the
// element. The main itself when it calls no definition; the main as it is
// when the application fails (its report waits for the next boundary).
template <typename... BAs>
static tref expanded_main(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	tref m = element_main(x);
	if (!m || (x.nso_rr.rec_relations.empty()
		&& !tau::get(m).find_top(is<node, tau::ref>))) return m;
	use_hooks_guard<node> hooks_on(true);
	auto applied = nso_rr_apply<node>(x.nso_rr);
	if (!applied.has_value()) {
		note_pending_failure(std::move(applied));
		return m;
	}
	tref a = applied.value();
	auto simp = apply_defs_to_spec<node>(a);
	if (!simp.has_value()) {
		note_pending_failure(std::move(simp));
		return a;
	}
	return simp.value();
}

template <typename... BAs>
static bool element_reads_uconst(const tau_ba<BAs...>& x) {
	if (reads_uconst<BAs...>(expanded_main(x))
		|| reads_uconst<BAs...>(element_term_tree(x))) return true;
	for (const auto& [head, body] : x.nso_rr.rec_relations)
		if (reads_uconst<BAs...>(head->get())
			|| reads_uconst<BAs...>(body->get())) return true;
	return false;
}

// Whether @p f reads no stream, no time point and no temporal operator.
template <typename node>
static bool without_time(tref f) {
	using tau = tree<node>;
	return !tau::get(f).find_top([](tref n) {
		return is_io_var<node>(n) || tau::get(n).is(tau::constraint)
			|| is_temporal_quantifier<node>(n);
	});
}

// The conjuncts of @p f, an `always` or `sometimes` of a formula without
// time read as that formula, an `always` of a conjunction as a conjunction
// of `always`.
template <typename node>
static void time_conjuncts(tref f, trefs& out) {
	using tau = tree<node>;
	const auto& t = tau::get(f);
	if (t.child_is(tau::wff_and)) {
		time_conjuncts<node>(t[0].first(), out);
		time_conjuncts<node>(t[0].second(), out);
		return;
	}
	if (t.child_is(tau::wff_always) || t.child_is(tau::wff_sometimes)) {
		tref body = tau::trim2(f);
		if (without_time<node>(body)) {
			time_conjuncts<node>(body, out);
			return;
		}
		// Over finite traces an always part starts at its deepest
		// lookback, and the program may end the trace before: a
		// conjunct taken out of it would hold from step 0 instead.
		if (t.child_is(tau::wff_always) && !ltl_finite_routing()
			&& tau::get(body).child_is(tau::wff_and))
		{
			trefs parts;
			time_conjuncts<node>(body, parts);
			for (tref p : parts)
				if (without_time<node>(p)) out.push_back(p);
				else out.push_back(tau::build_wff_always(p));
			return;
		}
	}
	out.push_back(f);
}

template <typename node>
static tref conjunction(const trefs& fs) {
	using tau = tree<node>;
	if (fs.empty()) return tau::_T();
	tref f = fs[0];
	for (size_t i = 1; i < fs.size(); ++i) f = tau::build_wff_and(f, fs[i]);
	return f;
}

// The names of the free variables of @p f that are no uninterpreted
// constant, and those variables.
template <typename node>
static std::set<std::string> plain_free_vars(tref f, trefs* vars = nullptr) {
	using tau = tree<node>;
	std::set<std::string> names;
	for (tref v : tau::get(f).get_free_vars()) {
		if (tau::get(v).find_top(is_uconst<node>)) continue;
		names.insert(get_var_name<node>(v));
		if (vars) vars->push_back(v);
	}
	return names;
}

// Whether @p f reads a constant of a non-aba omega-categorical type (qlt)
// together with a temporal operator. Its decision goes through a game that
// sets the initial point itself and can find no program for a value that
// has one (`T U (<:c>:qlt = {2}:qlt)` normalizes to F), so no condition
// on the constant is drawn from it as it is: tau_zero_condition reads it
// at one value of each order type of the constant instead.
template <typename node>
static bool omcat_constant_in_time(tref f) {
	using tau = tree<node>;
	return tau::get(f).find_top(is_temporal_quantifier<node>)
		&& tau::get(f).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::variable)
				&& t.child_is(tau::uconst_name)
				&& pack_type_is_non_aba_omcat<node>(
					t.get_ba_type()); });
}

// A proof-local copy of the session's definitions for the duration of a
// proof that builds streams of its own: the session's rules, streams and
// types, without any stream whose name @p hide accepts, so that no session
// declaration of such a name reaches the proof (the decision re-reads
// streams by name against the session's context). Whatever the proof
// registers goes into the copy, and the session's state as it was is put
// back when the scope ends, also on unwinding. Both copies are made before
// the session is touched; putting back is a move. The hooks switch and the
// depth of the budget boundaries are put back too: a code path that sets
// either and is left by an exception does not restore it.
template <typename node>
struct private_session_scope {
	using defs_t = definitions<node>;
	typename defs_t::snapshot saved;
	const bool saved_hooks = tree<node>::use_hooks;
	const int saved_budget_depth = with_budget_depth();
	template <typename Hide>
	explicit private_session_scope(Hide hide)
		: saved(defs_t::instance().save())
	{
		auto local = saved;
		auto drop = [&hide](auto& m) {
			for (auto it = m.begin(); it != m.end(); )
				if (hide(get_var_name<node>(key_tree(it->first))))
					it = m.erase(it);
				else ++it;
		};
		drop(local.ctx.types);
		drop(local.ctx.inputs);
		drop(local.ctx.outputs);
		drop(local.global_scope);
		defs_t::instance().restore(std::move(local));
	}
	~private_session_scope() {
		tree<node>::use_hooks = saved_hooks;
		with_budget_depth() = saved_budget_depth;
		defs_t::instance().restore(std::move(saved));
	}
	private_session_scope(const private_session_scope&) = delete;
	private_session_scope& operator=(const private_session_scope&) = delete;
private:
	static tref key_tree(const htref& k) { return k->get(); }
	static tref key_tree(tref k) { return k; }
};

// The session's types of streams, hidden while a constant of type tau is
// read: the constant is a specification of its own and is typed by itself,
// as an update is, so a stream it names without a type is tau whatever the
// session or the formula around it gives that stream. The session's
// declarations of inputs and outputs stay: they give a stream's direction.
// When the scope ends, also on unwinding, the session keeps its own types;
// a stream it had no type for keeps the one the reading gave it, as any line
// records the streams it reads (a run of a program-set term reads them).
template <typename node>
struct own_types_scope {
	using defs_t = definitions<node>;
	subtree_htref_map<node, size_t> saved_types;
	subtree_map<node, size_t> saved_scope;
	own_types_scope()
		: saved_types(std::exchange(defs_t::instance().get_types(), {}))
		, saved_scope(std::exchange(
			*defs_t::instance().get_global_scope(), {}))
	{}
	~own_types_scope() {
		auto& defs = defs_t::instance();
		for (const auto& [var, type] : defs.get_types())
			saved_types.try_emplace(var, type);
		for (const auto& [var, type] : *defs.get_global_scope())
			saved_scope.try_emplace(var, type);
		defs.get_types() = std::move(saved_types);
		defs.set_global_scope(std::move(saved_scope));
	}
	own_types_scope(const own_types_scope&) = delete;
	own_types_scope& operator=(const own_types_scope&) = delete;
};

// Whether the formula @p fm is shown realizable for every value of the
// uninterpreted constants @p params it reads. The question is about the
// constants and is asked from outside the logic, which never quantifies a
// constant (a constant is a symbol of the signature, program_set.h). The
// answer is one sided: T says so, F only that it was not shown.
//
// Each constant is stood in for by a fresh input stream, and realizability
// is asked, in two readings; T when either is realizable. The formula is
// Tau's (a stand-in, the hidden streams of a compiled program set), so it is
// decided without realizable's check of the user's input
// (decide_realizable):
// - the input at the current step, `i[t]`: a strategy that wins whatever
//   value the environment gives at each step wins for every value held
//   over the whole trace. It adds no lookback, so each clause keeps its
//   start (over finite traces a program may end the trace before a clause
//   that reads back starts).
// - the input at step 0, `i[0]`: a strategy that wins for every value the
//   environment gives at step 0 is, restricted to one value, a strategy
//   for that value. It decides what needs the value fixed over time
//   (`o1[t-1] = c`, `o1[0] = c`), which `i[t]` cannot.
// Both hold of a game only: a path quantifier or a semantic negation in
// @p fm reads the stand-in as no rigid value (tau_zero_condition).
template <typename node>
result<bool> realizable_for_every_value(tref fm,
	const std::vector<program_set_parameter<node>>& params)
{
	using tau = tree<node>;
	result<bool> r;
	// fresh names, inputs by their first letter, none the formula reads
	std::vector<std::string> used, chosen;
	for (tref v : tau::get(fm).select_all(is_child<node, tau::io_var>))
		used.push_back(get_var_name<node>(v));
	struct stand_in { tref var; tref now; tref at_0; };
	std::vector<stand_in> inputs;
	size_t k = 0;
	for (const auto& p : params) {
		std::string name;
		do name = "i__every" + std::to_string(k++);
		while (std::ranges::find(used, name) != used.end());
		chosen.push_back(name);
		inputs.push_back({
			program_set_detail::value_key_variable<node>(p.constant),
			build_in_var_at_t<node>(build_var_name<node>(name), p.type),
			build_in_var_at_n<node>(name, 0, p.type) });
	}
	// the constants as the compiled literals hold them, matched by their
	// variable, as program_set_with_values matches them
	auto with_inputs = [&](bool at_0) {
		subtree_map<node, tref> changes;
		for (tref c : tau::get(fm).select_all(
			program_set_detail::is_parameter_constant<node>))
		{
			for (const auto& in : inputs)
				if (in.var == tau::trim(c)) {
					changes[c] = at_0 ? in.at_0 : in.now;
					break;
				}
		}
		return changes.empty() ? fm : substitute<node>(fm, changes);
	};
	// a session declaration of a chosen name must not make it an output;
	// the user's own streams, which the formula reads, keep theirs
	private_session_scope<node> private_session([&](const std::string& n) {
		return std::ranges::find(chosen, n) != chosen.end(); });
	TAU_TRY(bool now, api<node>::decide_realizable(with_inputs(false)));
	if (now || inputs.empty()) return r.with_value(now);
	TAU_TRY(bool at_0, api<node>::decide_realizable(with_inputs(true)));
	return r.with_value(at_0);
}

// Whether the program-set expression @p expr is shown nonempty for every
// value of the uninterpreted constants it reads: its compiled specification
// realizable for every value (realizable_for_every_value), one sided as
// that is. Under every interpretation of the constants some program is then
// in it; F only says that this was not shown, and the caller then gives no
// condition (UNKNOWN).
template <typename node>
result<bool> nonempty_for_every_value(const program_set_expr<node>& expr) {
	result<bool> r;
	TAU_TRY(auto compiled, compile_program_set<node>(expr));
	TAU_TRY(bool every, realizable_for_every_value<node>(
		compiled.formula, compiled.parameters));
	return r.with_value(every);
}

// Whether a literal of the program-set term of @p x holds a path quantifier
// or a semantic negation: the stand-in input of a constant is no rigid
// value there (realizable_for_every_value), and the plain decision of the
// term resolves a negation with the constant chosen afresh. True also when
// the term is no program-set expression; its report waits for the next
// boundary.
template <typename... BAs>
static bool term_literal_branches(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using expr = program_set_expr<node>;
	auto e = program_set_of_term<node>(element_term(x));
	if (!e.has_value()) return note_pending_failure(std::move(e)), true;
	auto branches = [](const auto& self, const expr& y) -> bool {
		if (y.op == expr::kind::literal)
			return tau_lang::has_ctl_star_operators<node>(y.spec);
		return std::ranges::any_of(y.args,
			[&](const expr& a) { return self(self, a); });
	};
	return branches(branches, e.value());
}

// The formula @p fm with each semantic negation `-ψ` whose ψ reads an
// uninterpreted constant replaced by its truth value, where that truth
// value is the same at every value of the constants. `-ψ` is a closed
// statement about ψ, one truth value at every step and on every path;
// resolved with the constant read afresh, as a decision reads it (one value
// chosen before step 0), it would hold of another value than the formula
// around it reads. So: T when ψ is unrealizable, which it then is at every
// value; F when ψ is shown realizable at every value, the constants stood
// in for by inputs fixed at step 0 (realizable_for_every_value); otherwise
// `!W`, where W is the set of values ψ is realizable for, as the data game
// of ψ gives it exactly (ltl_data_game_constants_condition): a formula over
// the constants alone, so one truth value at every step and on every path,
// as `-ψ` has. Nested ones are replaced first, and a `-ψ` whose ψ reads no
// constant stays. Nullopt where one is not read so: ψ holds a path
// quantifier, a definition, a free variable or a tau constant that reads a
// constant, the negation lies under a data quantifier or below a node with
// an operand that is no formula, or its truth depends on the value and the
// data game gives no exact W without a quantifier (or the traces are
// finite, which that game does not play).
template <typename... BAs>
static result<std::optional<tref>> rigid_semantic_negations(tref fm) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	result<std::optional<tref>> r;
	const auto& t = tau::get(fm);
	if (!t.has_child()
		|| !t.find_top(tau_lang::is<node, tau::wff_semantic_neg>))
		return r.with_value(std::optional<tref>(fm));
	// a negation of the subtree @p f that reads a constant
	auto negation_reads = [](tref f) -> bool {
		return tau::get(f).find_top([](tref n) {
			return tau::get(n).is(tau::wff_semantic_neg)
				&& reads_uconst<BAs...>(n); }) != nullptr;
	};
	// @p fm as it is, unless one of its negations reads a constant
	auto kept = [&]() {
		return negation_reads(fm) ? std::optional<tref>()
			: std::optional<tref>(fm);
	};
	const auto& op = t[0];
	if (t.child_is(tau::wff_semantic_neg)) {
		TAU_TRY(auto inner, rigid_semantic_negations<BAs...>(op.first()));
		if (!inner) return r.with_value(std::nullopt);
		tref psi = *inner;
		if (!reads_uconst<BAs...>(psi)) return r.with_value(
			std::optional<tref>(psi == op.first() ? fm
				: tau::build_wff_semantic_neg(psi)));
		auto through_a_constant = [](tref n) {
			const auto& c = tau::get(n);
			if (!c.is_ba_constant() || !is_spec_type<node>(c.get_ba_type()))
				return false;
			auto v = c.get_ba_constant();
			auto* e = std::get_if<tau_ba<BAs...>>(&v);
			return e && element_reads_uconst<BAs...>(*e);
		};
		if (!plain_free_vars<node>(psi).empty()
			|| tau::get(psi).find_top([&](tref n) {
				const auto& u = tau::get(n);
				return u.is(tau::wff_A) || u.is(tau::wff_E)
					|| u.is(tau::ref) || through_a_constant(n); }))
			return r.with_value(std::nullopt);
		// ψ is a part of the user's formula, not a whole specification:
		// decided without run's check of one, as resolve_semantic_negations
		// decides it
		TAU_TRY(bool some, api<node>::decide_realizable(psi));
		if (!some) return r.with_value(std::optional<tref>(tau::_T()));
		std::vector<program_set_parameter<node>> params;
		program_set_detail::collect_parameters<node>(psi, params);
		TAU_TRY(bool every, realizable_for_every_value<node>(psi, params));
		if (every) return r.with_value(std::optional<tref>(tau::_F()));
		// the truth of `-ψ` depends on the value: it is the condition `!W`
		if (ltl_finite_routing()) return r.with_value(std::nullopt);
		auto by_data_game = [&]() -> result<tref> {
			result<tref> r;
			TAU_TRY(tref target, api<node>::realizability_target(psi));
			auto w = r.merge_take(
				ltl_data_game_constants_condition<node>(target));
			if (!w) return r;
			return r.with_value(*w);
		};
		auto won = by_data_game();
		// A quantifier left in W would stand under the temporal operators
		// around `-ψ`, where no decision reads one.
		if (won.has_value() && won.value() && !tau::get(won.value())
			.find_top(is_quantifier<node>))
		{
			tref w = won.value();
			r.append(std::move(won).report());
			LOG_DEBUG << "The values of the constants a semantic negation "
				"is false for: " << LOG_FM(w);
			return r.with_value(std::optional<tref>(
				tau::get(w).equals_T() ? tau::_F()
				: tau::get(w).equals_F() ? tau::_T()
				: tau::build_wff_neg(w)));
		}
		append_rejected_candidate(r, "the data game gives no exact condition "
			"on the constants", TAU_TO_STR(psi), std::move(won).report());
		return r.with_value(std::nullopt);
	}
	// data quantifiers bind variables a replaced body would lose
	if (t.child_is(tau::wff_ex) || t.child_is(tau::wff_all))
		return r.with_value(kept());
	trefs ch;
	bool changed = false;
	for (size_t i = 0; i < op.children_size(); ++i) {
		tref c = op.child(i);
		if (!tau::get(c).is(tau::wff)) return r.with_value(kept());
		TAU_TRY(auto f, rigid_semantic_negations<BAs...>(c));
		if (!f) return r.with_value(std::nullopt);
		changed |= *f != c;
		ch.push_back(*f);
	}
	if (!changed) return r.with_value(std::optional<tref>(fm));
	return r.with_value(std::optional<tref>(
		tau::get(t.value, tau::get(op.value, ch))));
}

// The number of values of the type @p tid when pack_value_constant names
// each of them: the two of bool, 2^n for a bitvector of n bits read
// modularly. 0 for any other type: an atomless or an order type has
// infinitely many values, a bitvector under widening has no modular width,
// and a width of 64 bits or more has a count that no size_t holds.
template <typename node>
static size_t finite_value_count(size_t tid) {
	if (is_bool_type<node>(tid)) return 2;
	const size_t width = pack_modular_width<node>(tid);
	if (!width || width >= std::numeric_limits<size_t>::digits) return 0;
	return size_t{ 1 } << width;
}

// A point of a cell of a dense order, with the formula over a constant that
// says the constant is in that cell; `gap` when the cell is no single point.
template <typename node>
struct dense_order_cell {
	tref value = nullptr;
	tref formula = nullptr;
	bool gap = false;
};

// A constant of a dense order given a point of a gap: the cells of the
// constants after it are cut by that point, which stands for the constant.
template <typename node>
struct dense_order_placed {
	tref value = nullptr;
	tref constant = nullptr;
	size_t type = 0;
};

// The cells of the dense order of the parameter @p p that the ends of the
// constants of the literals of @p expr and the point 0, the value of every
// stream before step 0 (input_before_start), cut the order into: one point
// of each, in the order of the order, with the formula over the constant of
// @p p that says it is in that cell. A point of @p placed is named by its
// constant in the formulas. Every point of a cell gives the expression the
// same set of programs up to an automorphism of the order that fixes every
// end, so one point decides the cell. Nullopt when the points cannot be
// listed or ordered (a named end: the position of another constant).
template <typename node>
static std::optional<std::vector<dense_order_cell<node>>> dense_order_cells(
	const program_set_expr<node>& expr, const program_set_parameter<node>& p,
	const std::vector<dense_order_placed<node>>& placed)
{
	using tau = tree<node>;
	using expr_t = program_set_expr<node>;
	tref zero = pack_zero_constant<node>(p.type);
	if (!zero) return std::nullopt;
	tref ends;
	{
		// the formula only lists the ends: the hooks must not fold the 0
		use_hooks_guard<node> hooks(false);
		ends = tau::build_bf_eq(p.constant, zero);
		auto add = [&](const auto& self, const expr_t& e) -> void {
			if (e.op == expr_t::kind::literal)
				ends = tau::build_wff_and(ends, e.spec);
			for (const auto& a : e.args) self(self, a);
		};
		add(add, expr);
	}
	auto points = pack_dense_order_candidates<node>(p.type, ends);
	if (!points) return std::nullopt;
	trefs sorted;
	for (tref x : *points) {
		size_t at = sorted.size();
		for (; at > 0; --at) {
			auto o = pack_dense_order_compare<node>(p.type,
				sorted[at - 1], x);
			if (!o || *o == 0) return std::nullopt;
			if (*o < 0) break;
		}
		sorted.insert(sorted.begin() + (std::ptrdiff_t) at, x);
	}
	// the cells alternate from a ray to a ray: gap, end, gap, ..., gap
	if (sorted.size() % 2 == 0) return std::nullopt;
	auto named = [&](tref x) {
		for (const auto& q : placed)
			if (q.type == p.type && pack_dense_order_compare<node>(
				p.type, q.value, x) == std::optional<int>(0))
					return q.constant;
		return x;
	};
	std::vector<dense_order_cell<node>> cells;
	for (size_t k = 0; k < sorted.size(); ++k) {
		dense_order_cell<node> cell{ sorted[k], nullptr, k % 2 == 0 };
		if (!cell.gap)
			cell.formula = tau::build_bf_eq(p.constant, named(sorted[k]));
		else {
			cell.formula = tau::_T();
			if (k > 0) cell.formula = tau::build_wff_and(cell.formula,
				tau::build_bf_lt(named(sorted[k - 1]), p.constant));
			if (k + 1 < sorted.size()) cell.formula = tau::build_wff_and(
				cell.formula, tau::build_bf_lt(p.constant,
					named(sorted[k + 1])));
		}
		cells.push_back(cell);
	}
	return cells;
}

// The condition on the constants of the program set @p expr that @p values
// leaves without a value, under which it has no program: what the routes
// of tau_zero_condition for a constant of infinitely many values give,
// once the constants in @p values are fixed in the literals. T when its
// compiled specification is unrealizable (then at every value of them), F
// when it is shown realizable for every value (realizable_for_every_value),
// else `!W`, W the values the data game of that specification is won for,
// which holds the constants rigid (ltl_data_game_constants_condition).
// Nullopt where no such condition is given: a literal holds a path
// quantifier or a semantic negation, which reads a constant afresh where
// the compiled specification holds it at one value; the traces are finite,
// which the data game does not play; or the game gives no exact W.
template <typename node>
static result<std::optional<tref>> empty_for_rigid_constants(
	const program_set_expr<node>& expr, const subtree_map<node, tref>& values)
{
	using tau = tree<node>;
	using expr_t = program_set_expr<node>;
	result<std::optional<tref>> r;
	// A constant can sit in the body of a definition a literal calls: the
	// values go in once the calls are expanded (program_set_realizable).
	TAU_TRY(auto expanded, program_set_detail::map_literals<node>(
		expr, program_set_detail::expand_literal<node>));
	auto branches = [](const auto& self, const expr_t& y) -> bool {
		if (y.op == expr_t::kind::literal)
			return tau_lang::has_ctl_star_operators<node>(y.spec);
		return std::ranges::any_of(y.args,
			[&](const expr_t& a) { return self(self, a); });
	};
	if (branches(branches, expanded)) return r.with_value(std::nullopt);
	TAU_TRY(auto compiled, compile_program_set<node>(
		program_set_with_values<node>(expanded, values)));
	TAU_TRY(bool some, api<node>::decide_realizable(compiled.formula));
	if (!some) return r.with_value(std::optional<tref>(tau::_T()));
	TAU_TRY(bool every, realizable_for_every_value<node>(
		compiled.formula, compiled.parameters));
	if (every) return r.with_value(std::optional<tref>(tau::_F()));
	if (ltl_finite_routing()) return r.with_value(std::nullopt);
	auto by_data_game = [&]() -> result<tref> {
		result<tref> r;
		TAU_TRY(tref target,
			api<node>::realizability_target(compiled.formula));
		auto w = r.merge_take(
			ltl_data_game_constants_condition<node>(target));
		if (!w) return r;
		return r.with_value(*w);
	};
	auto won = by_data_game();
	if (won.has_value() && won.value()) {
		tref w = won.value();
		r.append(std::move(won).report());
		return r.with_value(std::optional<tref>(
			tau::get(w).equals_T() ? tau::_F()
			: tau::get(w).equals_F() ? tau::_T()
			: tau::build_wff_neg(w)));
	}
	append_rejected_candidate(r, "the data game gives no exact condition "
		"on the constants", TAU_TO_STR(compiled.formula),
		std::move(won).report());
	return r.with_value(std::nullopt);
}

// The condition on the constants of the program set @p expr under which it
// has no program, when every constant has finitely many values
// (finite_value_count) or is a point of a dense order: the disjunction,
// over the assignments at which the set is empty, of the formulas that give
// them. A constant of finitely many values takes each of them, given by an
// equality; one of a dense order takes one point of each of its cells
// (dense_order_cells), cut by the constants assigned before it, given by
// the formula of the cell. A set that is empty at every assignment gives T,
// at none F. Each assignment fixes the constants in the literals before the
// set is compiled, so what the compile holds rigid (a stand-in input, the
// one path a path quantifier picks, the initial point a game sets) plays no
// part. The decisions poll the limits, and so does the walk over the
// assignments, which grows with the product of the numbers of values and
// cells. Nullopt when a constant has neither, or its cells are not listed.
// With @p rigid_rest, a constant that has neither is not listed but left a
// constant, and each assignment of the others is joined with the
// condition on those left under which the set is then empty
// (empty_for_rigid_constants); nullopt where that gives none.
template <typename node>
static result<std::optional<tref>> empty_at_values(
	const program_set_expr<node>& expr, bool rigid_rest = false)
{
	using tau = tree<node>;
	result<std::optional<tref>> r;
	std::vector<program_set_parameter<node>> params;
	bool rest = false;
	for (const auto& p : program_set_parameters<node>(expr))
		if (finite_value_count<node>(p.type)
			|| pack_type_is_dense_order<node>(p.type))
				params.push_back(p);
		else if (rigid_rest) rest = true;
		else return r.with_value(std::nullopt);
	if (params.empty()) return r.with_value(std::nullopt);
	tref empty_at = tau::_F();
	bool every_assignment_empty = true;
	subtree_map<node, tref> values;
	std::vector<dense_order_placed<node>> placed;
	// The constants from the i-th on, each earlier one at its value in
	// `values` as `here` says: false when the values or the cells of one
	// are not listed.
	auto assign = [&](const auto& self, size_t i, tref here)
		-> result<bool>
	{
		result<bool> r;
		if (i == params.size()) {
			poll_limits();
			if (rest) {
				TAU_TRY(auto e,
					empty_for_rigid_constants<node>(expr, values));
				if (!e) return r.with_value(false);
				if (!tau::get(*e).equals_T())
					every_assignment_empty = false;
				if (!tau::get(*e).equals_F())
					empty_at = tau::build_wff_or(empty_at,
						tau::get(*e).equals_T() ? here
						: tau::build_wff_and(here, *e));
				return r.with_value(true);
			}
			TAU_TRY(bool nonempty,
				api<node>::program_set_realizable(expr, values));
			if (nonempty) every_assignment_empty = false;
			else empty_at = tau::build_wff_or(empty_at, here);
			return r.with_value(true);
		}
		const auto& p = params[i];
		if (const size_t n = finite_value_count<node>(p.type)) {
			for (size_t k = 0; k < n; ++k) {
				tref v = pack_value_constant<node>(p.type, k);
				if (!v) return r.with_value(false);
				values.insert_or_assign(p.constant, v);
				TAU_TRY(bool listed, self(self, i + 1, tau::build_wff_and(
					here, tau::build_bf_eq(p.constant, v))));
				if (!listed) return r.with_value(false);
			}
			values.erase(p.constant);
			return r.with_value(true);
		}
		auto cells = dense_order_cells<node>(
			program_set_with_values<node>(expr, values), p, placed);
		if (!cells) return r.with_value(false);
		LOG_DEBUG << "Cells a dense-order constant is read at, one point "
			"each: " << cells->size();
		for (const auto& cell : *cells) {
			values.insert_or_assign(p.constant, cell.value);
			if (cell.gap) placed.push_back({ cell.value, p.constant,
				p.type });
			auto sub = self(self, i + 1,
				tau::build_wff_and(here, cell.formula));
			if (cell.gap) placed.pop_back();
			TAU_TRY(bool listed, std::move(sub));
			if (!listed) return r.with_value(false);
		}
		values.erase(p.constant);
		return r.with_value(true);
	};
	TAU_TRY(bool listed, assign(assign, 0, tau::_T()));
	if (!listed) return r.with_value(std::nullopt);
	return r.with_value(std::optional<tref>(
		every_assignment_empty ? tau::_T() : empty_at));
}

} // namespace tau_ba_detail

/**
 * @internal
 * @brief The condition on the uninterpreted constants under which the
 * element @p x is the empty set of programs, or nullopt when the element
 * reads no uninterpreted constant.
 *
 * An uninterpreted constant `<:c>` is one symbol of the signature: inside a
 * tau constant it denotes the value it denotes outside. So, once the value
 * is fixed, a constant that reads it is either empty or not, and its
 * emptiness is a condition on the value, which belongs to the formula the
 * constant appears in. Deciding the emptiness with the constant chosen
 * afresh would let the block and the formula around it read two values
 * (`<:c> = 0 && { <:c> != 0 }:tau != 0` would be T).
 *
 * The normalized spec is split into its conjuncts; an `always` or a
 * `sometimes` of a formula without streams is that formula, and an `always`
 * of a conjunction is a conjunction of `always`. The conjuncts without
 * streams, time constraints or temporal operators make the part P, the
 * others the part R. Then, with the other free variables xs of P closed
 * existentially:
 * - R empty: the element is empty iff `!(ex xs P)`;
 * - R reads no uninterpreted constant: the element is empty iff R is
 *   unrealizable, else iff `!(ex xs P)`;
 * - R reads one: if R is unrealizable for every value it is empty (`T`);
 *   if R is shown nonempty for every value (nonempty_for_every_value,
 *   asked from outside the logic) it is empty iff `!(ex xs P)`; otherwise,
 *   where every constant has finitely many values or is a point of a
 *   dense order, R is read at each assignment of values, a point of a
 *   dense order at one point of each cell its order type names
 *   (empty_at_values), and the element is empty iff `!(ex xs P)` or the
 *   constants are one of the assignments at which R is empty; for any
 *   other type, the data game of R, which holds the constants rigid,
 *   gives the values W for which R has a program
 *   (ltl_data_game_constants_condition), and the element is empty iff
 *   `!(ex xs P)` or `!W`; where that game gives no exact W the condition
 *   is not expressed and the result is an error. R with a qlt constant, a
 *   path quantifier, a semantic negation or a program-set term with
 *   inputs is read at each assignment first, a constant of another type
 *   of infinitely many values beside a qlt one left a constant with the
 *   condition the routes above give it at each assignment
 *   (empty_for_rigid_constants); a qlt constant or a path quantifier not
 *   so read gives the error. For other types a semantic
 *   negation that reads a constant is then replaced by its truth value
 *   where that is the same at every value, else by the condition on the
 *   constants under which it holds, as the data game of its operand gives
 *   it (rigid_semantic_negations), and R, so replaced, and a term with
 *   inputs are read as above; a negation with neither gives the error.
 * Each error names the route that gave no condition.
 * P and R sharing a free variable other than a constant makes P empty and R
 * the whole spec, and so does a qlt constant read with a temporal
 * operator (omcat_constant_in_time). Inside a run's step or update
 * (run_values_depth) this returns nullopt.
 * @endinternal
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<std::optional<tref>> tau_zero_condition(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	using namespace tau_ba_detail;
	result<std::optional<tref>> r;
	if (!x.nso_rr.main
		|| run_values_depth > 0 || !element_reads_uconst<BAs...>(x))
		return r.with_value(std::nullopt);
	// the decisions below are those of the parts, read plainly
	++zero_condition_depth;
	struct depth_guard { ~depth_guard() { --zero_condition_depth; } } dg;
	// The routes below decide R as the literal of a set of programs
	// (program_set_of_term). A constant of type tau keeps there the reading
	// of its zero test, whose past before step 0 the system chooses; a set
	// of programs keeps the refusal of a read before step 0, inside a
	// constant as well (prepare_literal).
	struct zero_test_literal_scope {
		bool saved;
		explicit zero_test_literal_scope(bool on) : saved(std::exchange(
			program_set_detail::zero_test_literal, on)) {}
		~zero_test_literal_scope() {
			program_set_detail::zero_test_literal = saved;
		}
		zero_test_literal_scope(const zero_test_literal_scope&) = delete;
		zero_test_literal_scope& operator=(
			const zero_test_literal_scope&) = delete;
	} literal_scope(!x.is_program_set());
	// Memoized by the main with its definitions applied, when the element
	// is a plain constant, apart for finite traces.
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache_inf = tau::template create_cache<cache_t>();
	static cache_t& cache_fin = tau::template create_cache<cache_t>();
	const bool finite = ltl_finite_routing();
	cache_t& cache = finite ? cache_fin : cache_inf;
	tref key = expanded_main(x);
	const bool memoize = !x.term && !reads_definitions<node>(key);
	if (memoize)
		if (auto it = cache.find(key); it != cache.end())
			return r.with_value(std::optional<tref>(it->second));
	// The refusals: the text of the refusal of each element whose condition
	// is not supported, kept so that the same element is refused once, by
	// the same words. A refusal is asked again by every comparison hook and
	// every is_zero / is_one that reaches the element, each time with the
	// same words, as one report it must say them once. The text is a
	// function of the term of the element only, so it is kept by the term
	// of an element that has one; the decision to refuse, by the main of a
	// plain constant, as the condition is.
	using refusal_cache_t = subtree_unordered_map<node, std::string>;
	static refusal_cache_t& refusal_inf =
		tau::template create_cache<refusal_cache_t>();
	static refusal_cache_t& refusal_fin =
		tau::template create_cache<refusal_cache_t>();
	refusal_cache_t& refusals = finite ? refusal_fin : refusal_inf;
	tref refusal_key = x.term ? element_term_tree(x) : key;
	const bool keep_refusal = x.term ? refusal_key != nullptr : memoize;
	// @p why names the route that gave no condition.
	auto unsupported_error = [&](std::string_view why = {}) {
		if (keep_refusal) {
			auto it = refusals.find(refusal_key);
			if (it != refusals.end()) return r.with_error(
				code::unsupported_operation, it->second);
		}
		std::stringstream ss;
		ss << "the set of programs of " << tau::get(element_term(x))
			<< " " << messages::tau_constant_condition_refused;
		if (!why.empty()) ss << ": " << why;
		if (keep_refusal) {
			pin_decided_key<node>(refusal_key);
			refusals.insert_or_assign(refusal_key, ss.str());
		}
		return r.with_error(code::unsupported_operation, ss.str());
	};
	auto done = [&](tref cond) {
		if (memoize) {
			pin_decided_key<node>(key);
			cache.insert_or_assign(key, cond);
		}
		return std::optional<tref>(cond);
	};
	// A plain constant refused before is refused again, at once.
	if (memoize && refusals.contains(key)) return unsupported_error();
	// An element whose term reads an input is decided by its term: its
	// condition is that of a set of programs, decided below as R. So is one
	// that reads a qlt constant together with a temporal operator, which
	// is not normalized (omcat_constant_in_time) but read cell by cell.
	const bool omcat_in_time = omcat_constant_in_time<node>(key);
	trefs p, rest;
	if (has_input_term(x) || omcat_in_time) rest.push_back(nullptr);
	else {
		TAU_TRY(tref phi, normalizer<node>(x.nso_rr));
		trefs units;
		time_conjuncts<node>(phi, units);
		for (tref u : units)
			(without_time<node>(u) ? p : rest).push_back(u);
		if (!p.empty() && !rest.empty()) {
			auto pv = plain_free_vars<node>(conjunction<node>(p));
			auto rv = plain_free_vars<node>(conjunction<node>(rest));
			for (const auto& n : pv) if (rv.contains(n)) {
				p.clear();
				rest = { phi };
				break;
			}
		}
	}
	// the condition under which P is false
	auto p_false = [&]() {
		tref pf = conjunction<node>(p);
		trefs vars;
		plain_free_vars<node>(pf, &vars);
		if (!vars.empty()) pf = tau::build_wff_ex_many(vars, pf);
		return tau::build_wff_neg(pf);
	};
	if (rest.empty()) return r.with_value(done(p_false()));
	// the element R stands for
	std::optional<tau_ba<BAs...>> re;
	if (rest.size() == 1 && rest[0] == nullptr) re.emplace(x);
	else re.emplace(conjunction<node>(rest));
	bool r_reads = element_reads_uconst<BAs...>(*re);
	// R read at each assignment of values to its constants, when each has
	// finitely many or is a point of a dense order, read at one point of
	// each cell (empty_at_values): the condition under which the element
	// is empty, or nullopt when a constant has neither or no name for its
	// values. A value is part of the literals, so no decision has a
	// constant to keep rigid. With @p rigid_rest, the constants of other
	// types are left constants, and each assignment is joined with their
	// condition (empty_at_values).
	auto by_values = [&](bool rigid_rest = false)
		-> result<std::optional<tref>>
	{
		result<std::optional<tref>> r;
		// The compile names its hidden streams `w_ps...`: a session
		// declaration of such a name must not reach the proof.
		private_session_scope<node> private_session([](const std::string& n) {
			return n.starts_with("w_ps"); });
		auto expr = program_set_of_term<node>(element_term(*re));
		if (!expr.has_value()) return r.with_value(std::nullopt);
		TAU_TRY(auto empty_at, empty_at_values<node>(expr.value(),
			rigid_rest));
		if (!empty_at) return r.with_value(std::nullopt);
		if (tau::get(*empty_at).equals_T() || tau::get(*empty_at).equals_F())
			return r.with_value(std::optional<tref>(
				tau::get(*empty_at).equals_T() ? tau::_T() : p_false()));
		return r.with_value(std::optional<tref>(
			tau::build_wff_or(p_false(), *empty_at)));
	};
	// Where R reads a constant, its decisions must hold the constant
	// rigid, one value on every path and at every step. Where they do not
	// by themselves, the condition is first given value by value
	// (by_values), and for constants of infinitely many values:
	// - a path quantifier in R: the path E picks is not bound by the
	//   stand-in input that holds the constant; no condition is given;
	// - a program-set term with inputs: its compiled specification holds
	//   the constant as any specification does, and its stand-in input
	//   at step 0 is the constant fixed on every path, unless a literal
	//   holds a path quantifier or a semantic negation (no condition);
	// - a semantic negation in R: each `-ψ` that reads the constant is
	//   replaced by its truth value where that is the same at every value,
	//   else by `!W`, W the exact values the data game of ψ is won for
	//   (rigid_semantic_negations); otherwise no condition is given.
	//   Over finite traces there is no semantic negation to read.
	// - a constant of a non-aba omega-categorical type (qlt): its game
	//   route sets the initial point itself and can find no program for
	//   a value that has one. Its values are infinitely many, but its
	//   order types over the ends of the constants of R are finitely
	//   many, and by_values reads one value of each. A constant of
	//   another type with infinitely many values beside it is left a
	//   constant there, and at each value of the qlt constant it gets the
	//   condition the routes below give it (empty_for_rigid_constants),
	//   unless a path quantifier or a semantic negation reads it. Where
	//   none is given, no condition is: none of the routes above or below
	//   holds a qlt constant rigid.
	if (r_reads) {
		tref rf = rest[0] ? conjunction<node>(rest) : element_main(x);
		const bool input_term = has_input_term(x);
		const bool path_quantifier = tau::get(rf).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::wff_A) || t.is(tau::wff_E); });
		const bool semantic_negation = !input_term && tau::get(rf).find_top(
			tau_lang::is<node, tau::wff_semantic_neg>);
		const bool omcat = omcat_in_time
			|| tau::get(rf).find_top([](tref n) {
				const auto& t = tau::get(n);
				return t.is(tau::variable)
					&& t.child_is(tau::uconst_name)
					&& pack_type_is_non_aba_omcat<node>(
						t.get_ba_type()); });
		if (omcat || input_term || path_quantifier || semantic_negation) {
			auto cond = by_values(omcat && !path_quantifier);
			if (!cond.has_value()) {
				(void)r.merge_take(std::move(cond));
				return r;
			}
			if (cond.value()) return r.with_value(done(*cond.value()));
			if (path_quantifier) return unsupported_error(
				"a path quantifier reads it, and the path it picks is "
				"not held to one value of the constant");
			// the routes below hold no qlt constant rigid
			if (omcat) return unsupported_error(
				"its qlt constant is read at one value of each of its "
				"order types, and these are not listed, or at one of them "
				"a constant of another type of infinitely many values "
				"gets no exact condition");
			if (input_term) {
				if (term_literal_branches<BAs...>(x))
					return unsupported_error(
						"a set of its term over inputs holds a path "
						"quantifier or a semantic negation, which reads "
						"the constant afresh where the compiled term "
						"holds it at one value");
			} else {
				if (ltl_finite_routing()) return unsupported_error(
					"a semantic negation reads it, and over finite "
					"traces no decision gives the values its operand "
					"is realizable for (the data game that gives them "
					"plays infinite traces)");
				auto resolved = rigid_semantic_negations<BAs...>(rf);
				if (!resolved.has_value()) {
					(void)r.merge_take(std::move(resolved));
					return r;
				}
				if (!resolved.value()) return unsupported_error(
					"a semantic negation reads it whose truth is not "
					"one condition on the constant: it lies under a "
					"data quantifier, its operand holds a path "
					"quantifier, a definition, a free variable or a "
					"block that reads the constant, or the data game "
					"of its operand gives no exact values");
				LOG_DEBUG << "Semantic negations that read a constant "
					"replaced: " << LOG_FM(*resolved.value());
				re.emplace(*resolved.value());
				r_reads = element_reads_uconst<BAs...>(*re);
			}
		}
	}
	auto zero = r.merge_take(re->is_zero());
	if (!zero) return r;
	if (*zero) return r.with_value(done(tau::_T()));
	if (!r_reads) return r.with_value(done(p_false()));
	// R is nonempty for some value; whether it is for every value is asked
	// of the logic from outside (nonempty_for_every_value).
	// Only the verdict of that question is kept, not its warnings.
	auto every_value = [&]() -> result<bool> {
		result<bool> r;
		// The compile names its hidden streams `w_ps...`: a session
		// declaration of such a name must not reach the proof.
		private_session_scope<node> private_session([](const std::string& n) {
			return n.starts_with("w_ps"); });
		TAU_TRY(auto expr, program_set_of_term<node>(element_term(*re)));
		TAU_TRY(bool v, nonempty_for_every_value<node>(expr));
		return r.with_value(v);
	};
	auto every = every_value();
	if (!every.has_value()) {
		(void)r.merge_take(std::move(every));
		return r;
	}
	if (every.value()) return r.with_value(done(p_false()));
	// R is empty at some values and not at others: where the constants
	// have finitely many, each value decides.
	auto cond = by_values();
	if (!cond.has_value()) {
		(void)r.merge_take(std::move(cond));
		return r;
	}
	if (cond.value()) return r.with_value(done(*cond.value()));
	// Otherwise the data game of R, whose regions hold the constants
	// rigid, gives the values W it is won for: R is empty exactly at !W.
	// That game plays infinite traces. nullptr when it gives no exact W.
	auto by_data_game = [&]() -> result<tref> {
		result<tref> r;
		if (finite) return r.with_value(nullptr);
		// The compile names its hidden streams `w_ps...`: a session
		// declaration of such a name must not reach the game.
		private_session_scope<node> private_session([](const std::string& n) {
			return n.starts_with("w_ps"); });
		TAU_TRY(auto expr, program_set_of_term<node>(element_term(*re)));
		TAU_TRY(auto compiled, compile_program_set<node>(expr));
		// the formula decide_realizable decides for R
		TAU_TRY(tref target,
			api<node>::realizability_target(compiled.formula));
		auto w = r.merge_take(
			ltl_data_game_constants_condition<node>(target));
		if (!w) return r;
		return r.with_value(*w);
	};
	auto won = by_data_game();
	if (won.has_value() && won.value()) {
		tref w = won.value();
		r.append(std::move(won).report());
		LOG_DEBUG << "The values of the constants the data game of R is "
			"won for: " << LOG_FM(w);
		if (tau::get(w).equals_T()) return r.with_value(done(p_false()));
		if (tau::get(w).equals_F()) return r.with_value(done(tau::_T()));
		return r.with_value(done(
			tau::build_wff_or(p_false(), tau::build_wff_neg(w))));
	}
	// no condition is given: the refusal stands, and what the game found
	// explains it
	append_rejected_candidate(r, "the data game gives no exact condition "
		"on the constants", TAU_TO_STR(element_term(*re)),
		std::move(won).report(), false);
	if (finite) return unsupported_error("over finite traces no decision "
		"gives the values its part with streams has a program for (the "
		"data game that gives them plays infinite traces)");
	return unsupported_error("the data game of its part with streams, "
		"which holds the constant rigid, gives no exact set of values it "
		"has a program for");
}

/**
 * @internal
 * @brief The condition on the uninterpreted constants under which the
 * element @p x is 1, when @p x is 0 or 1 for every value of them: its spec,
 * once normalized, reads no stream, no time point and no temporal operator,
 * so it holds on every trace or on none. Nullopt for any other element, and
 * where tau_zero_condition gives nullopt.
 *
 * The block is then the case split on that condition P: a comparison
 * A[{x}] that reads the block is `(P && A[1]) || (!P && A[0])`, decided in
 * the formula around the block, where its conditions on the constants
 * apply (`<:c>:tau = { <:c>:tau = 0 }:tau` is F: at c = 0 the block is 1,
 * at c != 0 it is 0).
 * @endinternal
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<std::optional<tref>> tau_one_condition(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	using namespace tau_ba_detail;
	result<std::optional<tref>> r;
	if (!x.nso_rr.main
		|| run_values_depth > 0 || has_input_term(x)
		|| !element_reads_uconst<BAs...>(x))
		return r.with_value(std::nullopt);
	// Memoized by the main with its definitions applied, for a plain
	// constant, apart for finite traces; an element that is not 0 or 1 by
	// a condition is kept apart, as the caches hold no null tree.
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache_inf = tau::template create_cache<cache_t>();
	static cache_t& cache_fin = tau::template create_cache<cache_t>();
	using flag_cache_t = subtree_unordered_map<node, bool>;
	static flag_cache_t& other_inf =
		tau::template create_cache<flag_cache_t>();
	static flag_cache_t& other_fin =
		tau::template create_cache<flag_cache_t>();
	const bool finite = ltl_finite_routing();
	cache_t& cache = finite ? cache_fin : cache_inf;
	flag_cache_t& other = finite ? other_fin : other_inf;
	tref key = expanded_main(x);
	const bool memoize = !x.term && !reads_definitions<node>(key);
	if (memoize) {
		if (auto it = cache.find(key); it != cache.end())
			return r.with_value(std::optional<tref>(it->second));
		if (other.contains(key)) return r.with_value(std::nullopt);
	}
	if (omcat_constant_in_time<node>(key))
		return r.with_value(std::nullopt);
	TAU_TRY(tref phi, normalizer<node>(x.nso_rr));
	trefs units;
	time_conjuncts<node>(phi, units);
	tref cond = nullptr;
	if (std::ranges::all_of(units, without_time<node>)) {
		cond = conjunction<node>(units);
		trefs vars;
		plain_free_vars<node>(cond, &vars);
		if (!vars.empty()) cond = tau::build_wff_ex_many(vars, cond);
	}
	if (memoize) {
		pin_decided_key<node>(key);
		if (cond) cache.insert_or_assign(key, cond);
		else other.insert_or_assign(key, true);
	}
	return r.with_value(cond ? std::optional<tref>(cond) : std::nullopt);
}

// The scoped parameters of a block occur in its expanded specification and
// in the term that records program-set operations on its input streams.
template <typename... BAs, typename Transform>
requires BAsPack<BAs...>
std::optional<tau_ba<BAs...>> tau_map_parameter_formulas(
	const tau_ba<BAs...>& x, const Transform& transform) {
	using namespace tau_ba_detail;
	if (run_values_depth || !x.nso_rr.main || !element_reads_uconst(x))
		return std::nullopt;
	tref main = expanded_main(x), term = element_term_tree(x);
	tref new_main = transform(main);
	tref new_term = term ? transform(term) : nullptr;
	if (new_main == main && new_term == term) return std::nullopt;
	return marked_written_relative(
		tau_ba<BAs...>(x.kind, {}, new_main, new_term),
		x.written_relative);
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const tau_ba<BAs...>& other, const bool& b) {
	// The contract of `x == b` (ba_descriptor_complete): true only when it
	// is decided, so an undecided element equals neither truth value. The
	// report of the decision is that of is_one() / is_zero().
	return b ? other.is_one().value_or(false)
		 : other.is_zero().value_or(false);
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const bool& b, const tau_ba<BAs...>& other) {
	return other == b;
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const tau_ba<BAs...>& lhs, const tau_ba<BAs...>& rhs) {
	return lhs.kind == rhs.kind && lhs.nso_rr.main == rhs.nso_rr.main &&
		lhs.nso_rr.rec_relations == rhs.nso_rr.rec_relations &&
		tau_ba_detail::element_term_tree(lhs)
			== tau_ba_detail::element_term_tree(rhs) &&
		lhs.run_update == rhs.run_update &&
		lhs.written_relative == rhs.written_relative;
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator!=(const tau_ba<BAs...>& other, const bool& b) {
	// The negation of `other == b` (devel's contract, test_tau_ba): an
	// undecided element equals neither truth value, so it is unequal to
	// both. A verdict asks is_zero() / is_one(), whose failed decision is
	// the undecided answer.
	return !(other == b);
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator!=(const bool& b, const tau_ba<BAs...>& other) {
	return !(other == b);
}

/// Normalizes a tau_ba constant: applies its rec relations to the main
/// formula (nso_rr_apply) and simplifies its unrealizable and valid
/// subformulas (simp_tau_unsat_valid). The
/// result carries the normalized main only — the rec relations, already
/// applied, are not copied into the returned tau_ba — or the report of a
/// failed step. Memoized by main tree when @p fm has no rec relations and
/// the BDD node table is not exhausted.
template <typename... BAs>
requires BAsPack<BAs...>
result<tau_ba<BAs...>> normalize_tau(const tau_ba<BAs...>& fm) {
	using node = typename tau_ba<BAs...>::node;
	using cache = detail::tau_decision_cache<node>;
	// A qlt constant under a temporal operator: the decisions that would
	// simplify the element can find no program for a value that has one
	// (omcat_constant_in_time); the element is kept as it is.
	if (fm.nso_rr.main && tau_ba_detail::omcat_constant_in_time<node>(
		tau_ba_detail::expanded_main(fm)))
		return result<tau_ba<BAs...>>{}.with_value(fm);
	// Inside a run an update the run carries is read by its normalization
	// alone (read_with_run): none of its paths is decided, the memo, whose
	// rows are decided, is neither read nor written, and the normal form
	// is an update the run carries.
	if (tau_ba_detail::read_with_run(fm)) {
		result<tau_ba<BAs...>> r;
		TAU_TRY(tref normalized, normalizer<node>(fm.nso_rr));
		return r.with_value(tau_ba<BAs...>(
			tau_ba<BAs...>(tree<node>::geth(normalized)), true));
	}
	// An element whose term reads an input folds to F or T when its set
	// of programs is empty or everything; an undecided set stays as it
	// is, with the decision's report as a warning. The main of an
	// input-free term is the set it denotes, and is normalized below.
	if (tau_ba_detail::has_input_term(fm)) {
		result<tau_ba<BAs...>> r;
		auto zero = fm.is_zero();
		if (zero.has_value() && zero.value())
			return r.with_value(tau_ba<BAs...>(fm.kind, {},
				tree<node>::_F(), nullptr));
		auto one = zero.has_value() ? fm.is_one() : result<bool>{};
		if (one.has_value() && one.value())
			return r.with_value(tau_ba<BAs...>(fm.kind, {},
				tree<node>::_T(), nullptr));
		for (auto* d : { &zero, &one }) if (!d->has_value()) {
			report rep = std::move(*d).report();
			rep.demote_errors_to_warnings();
			r.append(std::move(rep));
		}
		return r.with_value(fm);
	}
	// A formula read in term form keeps that form through the solver
	// so the interpreter can commit its zero and one as terms. A set
	// keeps its expression when another input could change its meaning.
	auto with_term = [&](tref main) {
		return tau_ba_detail::marked_written_relative(
			tau_ba<BAs...>(fm.kind, {}, main,
				(!fm.is_program_set() || tau_ba_detail::term_outlives_main(fm, main))
					? tau_ba_detail::element_term_tree(fm) : nullptr),
			fm.written_relative);
	};
	// The main tref identifies the constant only when it carries no rec
	// relations and calls no definition, so only that case may use the memo.
	bool memoize = fm.nso_rr.rec_relations.empty()
		&& !tau_ba_detail::reads_definitions<node>(fm.nso_rr.main->get());
	auto& memo = cache::normalize_memo();
	tref key = fm.nso_rr.main->get();
	if (memoize) {
		if (auto it = memo.find(key); it != memo.end())
			return result<tau_ba<BAs...>>{ with_term(it->second) };
	}
	result<tau_ba<BAs...>> r;
	const bool may_be_valid = !negates_realizable(fm);
	TAU_TRY(tref applied, nso_rr_apply<node>(fm.nso_rr));
	LOG_DEBUG << "Constant to normalize: " << LOG_FM(applied);
	TAU_TRY(tref simplified, simp_tau_unsat_valid<node>(applied, 0, false,
		may_be_valid));
	if (memoize && !bdd_node_table_exhausted) {
		memo.insert_or_assign(key, simplified);
		// Normalization can rebuild a complement. The trace of its
		// realizable base still refutes it after impossible paths
		// have been removed. Keep that proof for the next validity check.
		if (!may_be_valid && key != simplified
			&& !tree<node>::get(simplified).equals_F()) {
			auto& bases = cache::complement_bases();
			if (auto it = bases.find(key); it != bases.end()) {
				tref base = it->second;
				if (base != simplified) bases.emplace(simplified, base);
			}
		}
	}
	return r.with_value(with_term(simplified));
}

/// Memoized normalizer<node>(nso_rr) for the splitter's normalized-formula
/// precondition (ba_descriptor<tau_ba<...>>::splitter), called once per
/// candidate inside atomless_choose_value's splitter ladder. Deliberately a
/// separate cache from normalize_memo: normalizer() only normalizes, unlike
/// normalize_tau's own simp_tau_unsat_valid pass, so the two aren't
/// interchangeable. Returns the normalized formula (never null) or the
/// normalizer's report.
template <typename node>
result<tref> normalize_for_splitter(const rr<node>& nso_rr) {
	using cache = detail::tau_decision_cache<node>;
	// The main tref identifies the rr only when it carries no rec
	// relations and calls no definition, so only that case may use the memo.
	bool memoize = nso_rr.rec_relations.empty()
		&& !tau_ba_detail::reads_definitions<node>(nso_rr.main->get());
	auto& memo = cache::splitter_normalize_memo();
	tref key = nso_rr.main->get();
	if (memoize) {
		if (auto it = memo.find(key); it != memo.end())
			return result<tref>{it->second};
	}
	result<tref> r;
	TAU_TRY(tref normalized, normalizer<node>(nso_rr));
	// The normalizer never succeeds with a null formula; a null here is
	// the normalizer breaking its contract.
	if (!normalized)
		return r.with_error(code::runtime_error,
			"normalizer returned a null formula");
	if (memoize && !bdd_node_table_exhausted)
		memo.insert_or_assign(key, normalized);
	return r.with_value(normalized);
}

/// Purely syntactic check: the main formula is literally T. No rec
/// relations are applied and no decision runs — a semantically
/// valid but non-literal main returns false (use is_one() for that).
/// An input-free term whose answer depends on the inputs of the
/// expression it ends up in is not literal either (decision_awaits_inputs).
template <typename... BAs>
requires BAsPack<BAs...>
bool is_tau_syntactic_one(const tau_ba<BAs...>& fm) {
	return tree<node<tau_ba<BAs...>, BAs...>>::get(fm.nso_rr.main).equals_T()
		&& !fm.written_relative
		&& !tau_ba_detail::keeps_term_form(fm)
		&& !tau_ba_detail::decision_awaits_inputs(fm, true);
}

/// Purely syntactic check: the main formula is literally F. No rec
/// relations are applied and no realizability check runs — an
/// unrealizable but non-literal main returns false (use is_zero() for that).
/// An input-free term whose answer depends on the inputs of the
/// expression it ends up in is not literal either (decision_awaits_inputs).
template <typename... BAs>
requires BAsPack<BAs...>
bool is_tau_syntactic_zero(const tau_ba<BAs...>& fm) {
	return tree<node<tau_ba<BAs...>, BAs...>>::get(fm.nso_rr.main).equals_F()
		&& !fm.written_relative
		&& !tau_ba_detail::keeps_term_form(fm)
		&& !tau_ba_detail::decision_awaits_inputs(fm, false);
}

template <typename... BAs>
requires BAsPack<BAs...>
result<tau_ba<BAs...>> splitter(const tau_ba<BAs...>& fm, splitter_type st) {
	using node = tau_lang::node<tau_ba<BAs...>, BAs...>;
	result<tau_ba<BAs...>> r;
	if (tau_ba_detail::has_input_term(fm))
		return r.with_error(code::unsupported_operation,
			"a program-set expression over inputs has no splitter");
	TAU_TRY(tref n, normalize_for_splitter<node>(fm.nso_rr));
	TAU_TRY(tref s, (tau_splitter<tau_ba<BAs...>, BAs...>(n, st)));
	return r.with_value(tau_ba<BAs...>(fm.kind, {}, s, nullptr));
}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_splitter_one() {
	return tau_ba<BAs...>(tau_bad_splitter<tau_ba<BAs...>, BAs...>());
}

template <typename... BAs>
requires BAsPack<BAs...>
result<bool> is_tau_closed(const tau_ba<BAs...>& fm) {
	using node = tau_lang::node<tau_ba<BAs...>, BAs...>;
	using tau = tree<node>;
	result<bool> r;
	// The parser decides this with the hooks off, but an indexed
	// recurrence g[n] := g[n-1] only reaches its base case when the hooks
	// fold the offset n-1 of each step; unfolded, it rewrites forever.
	use_hooks_guard<node> hooks_on(true);
	auto applied = r.merge_take(nso_rr_apply<node>(fm.nso_rr));
	if (!applied) return r;
	TAU_TRY(tref simp_fm, apply_defs_to_spec<node>(*applied));
	if (tau::get(simp_fm).find_top(is<node, tau::ref>))
		return r.with_value(false);
	const trefs& vars = get_free_vars<node>(simp_fm);
	for (tref v : vars) {
		const tau& t = tau::get(v);
		if (!(t.child_is(tau::io_var)
			|| t.child_is(tau::uconst_name)))
				return r.with_value(false);
	}
	return r.with_value(true);
}

namespace tau_ba_detail {

// Whether the specification @p written, as it was typed (tau_spec::
// as_written), reads at a relative step other than t (`x[t-k]`, `x[t+k]`):
// a stream or a call in its main formula, or a stream in a definition
// when that formula calls one. What tau_ba::written_relative marks.
template <NodeType node>
static bool written_reads_relative(tref written) {
	using tau = tree<node>;
	if (!written) return false;
	auto relative = [](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::shift) || t.is(tau::fwd_shift);
	};
	bool calls = false;
	for (tref m : tau::get(written).select_top(is<node, tau::main>)) {
		if (tau::get(m).find_top(relative)) return true;
		if (tau::get(m).find_top(is<node, tau::ref>)) calls = true;
	}
	if (calls)
		for (tref v : tau::get(written).select_all(is<node, tau::io_var>))
			if (tau::get(v).find_top(relative)) return true;
	return false;
}

// The formula a closed term @p t of type tau stands for, its operators
// read as those of formulas; an error when @p t is no such term. A leaf
// that type inference left untyped is a formula constant, read from its
// source.
template <typename... BAs>
requires BAsPack<BAs...>
static result<tau_ba<BAs...>> formula_of_term(tref t) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	result<tau_ba<BAs...>> r;
	auto refuse = [&](tref at) {
		return r.with_error(code::type_error,
			"Braces make a set of programs only around a closed term "
			"of type tau, a Boolean combination of tau constants; "
			"found " + truncate_for_message(tau::get(at).to_str()));
	};
	const auto& n = tau::get(t);
	if (!n.is(tau::bf) || !n.has_child()) return refuse(t);
	const auto& c = n[0];
	if (c.is(tau::bf_t)) return r.with_value(tau_ba<BAs...>(tau::_T()));
	if (c.is(tau::bf_f)) return r.with_value(tau_ba<BAs...>(tau::_F()));
	if (c.is_ba_constant()) {
		const size_t ty = c.get_ba_type();
		if (c.data() == 0 && c.has_child()
			&& c.first_tree().is(tau::source)
			&& (!ty || is_untyped<node>(ty)))
		{
			TAU_TRY(auto parsed, parse_tau<BAs...>(
				c.first_tree().get_string()));
			auto* e = std::get_if<tau_ba<BAs...>>(&parsed.first);
			if (!e || e->is_program_set()) return refuse(t);
			return r.with_value(formula_part(*e));
		}
		if (!is_tau_type<node>(ty)) return refuse(t);
		auto cst = c.get_ba_constant();
		auto* e = std::get_if<tau_ba<BAs...>>(&cst);
		if (!e || e->is_program_set()) return refuse(t);
		return r.with_value(formula_part(*e));
	}
	auto operand = [&](size_t i) {
		return formula_of_term<BAs...>(c.child(i));
	};
	// The operators of the algebra keep the start of each always statement
	// (complement_own_starts, meet_own_starts), which the plain negation
	// and conjunction of the formulas merge.
	if (c.is(tau::bf_neg)) {
		TAU_TRY(auto a, operand(0));
		return r.with_value(formula_part(~a));
	}
	if (!c.is(tau::bf_and) && !c.is(tau::bf_or) && !c.is(tau::bf_xor))
		return refuse(t);
	// tau_ba is not assignable (const members): accumulate by emplace
	std::optional<tau_ba<BAs...>> acc;
	{
		TAU_TRY(auto first, operand(0));
		acc.emplace(std::move(first));
	}
	for (size_t i = 1; i < c.children_size(); ++i) {
		TAU_TRY(auto next, operand(i));
		if (c.is(tau::bf_and))
			acc.emplace(formula_part(*acc & next));
		else if (c.is(tau::bf_or))
			acc.emplace(formula_part(*acc | next));
		else acc.emplace(formula_part(*acc + next));
	}
	return r.with_value(std::move(*acc));
}

// Prints the set expression @p t: each leaf as braces around its formula
// constant, `{ { A }:tau }`, so that the text reads back as the same set.
template <typename... BAs>
static void print_set_term(std::ostream& os, tref t) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	const auto& n = tau::get(t);
	if (!n.is(tau::bf) || !n.has_child()) { os << n; return; }
	const auto& c = n[0];
	auto binary = [&](const char* op) {
		os << "(";
		for (size_t i = 0; i < c.children_size(); ++i) {
			if (i) os << " " << op << " ";
			print_set_term<BAs...>(os, c.child(i));
		}
		os << ")";
	};
	if (c.is(tau::bf_neg)) {
		print_set_term<BAs...>(os, c.child(0));
		os << "'";
	}
	else if (c.is(tau::bf_and)) binary("&");
	else if (c.is(tau::bf_or)) binary("|");
	else if (c.is(tau::bf_xor)) binary("^");
	else if (c.is(tau::bf_t)) os << "{ {T}:tau }";
	else if (c.is(tau::bf_f)) os << "{ {F}:tau }";
	else os << "{ " << n << " }";
}

} // namespace tau_ba_detail

template <typename... BAs>
requires BAsPack<BAs...>
result<typename node<tau_ba<BAs...>, BAs...>::constant_with_type>
	parse_tau(const std::string& src, bool as_program_set, bool as_value)
{
	using node = tau_lang::node<tau_ba<BAs...>, BAs...>;
	result<typename node::constant_with_type> r;
	using tau = tree<node>;
	using out_t = result<typename node::constant_with_type>;
	auto element = [&](tau_ba<BAs...> e) -> out_t {
		return r.with_value(typename node::constant_with_type{
			std::variant<tau_ba<BAs...>, BAs...>(std::move(e)),
			tau_type<node>() });
	};
	// -, &&& and ||| combine whole specifications, never inside a value
	semantic_operators_refused_scope no_semantic_operators;
	const auto body = classify_brace_body(src);
	if (body == brace_body_kind::open_lift)
		return r.with_error(code::type_error, "Braces make a set of "
			"programs only around a closed term of type tau; { "
			+ truncate_for_message(src) + " } holds a variable, a "
			"stream or an uninterpreted constant");
	if (as_program_set) {
		if (body != brace_body_kind::lift)
			return r.with_error(code::type_error, std::string(
				messages::formula_and_program_set_do_not_combine)
				+ "; { " + truncate_for_message(src)
				+ " } is a formula");
		tref t = nullptr;
		{
			// the operators are those of formulas, applied below
			use_hooks_guard<node> hooks_off(false);
			typename tau::get_options term_opts{
				.parse = { .start = tau::bf } };
			auto term = r.merge_take(tau::get(src, term_opts));
			if (!term || !*term) {
				if (!r.has_error()) r.error(code::parse_error,
					"Failed to parse a set of programs");
				return r;
			}
			t = *term;
		}
		TAU_TRY(auto f, tau_ba_detail::formula_of_term<BAs...>(t));
		return r.with_value(typename node::constant_with_type{
			std::variant<tau_ba<BAs...>, BAs...>(
				tau_ba<BAs...>::lift(f)),
			program_set_type<node>() });
	}
	// The bare constant `1` or `0` written as a value of type tau: the
	// term form's one or zero (decision 12), which prints back as it is.
	auto bare_constant = [](tref t) -> std::optional<bool> {
		if (!t || !tau::get(t).is(tau::bf)) return std::nullopt;
		const size_t ty = tau::get(t).get_ba_type();
		if (ty && !is_untyped<node>(ty) && !is_tau_type<node>(ty))
			return std::nullopt;
		if (tau::get(t).child_is(tau::bf_t)) return true;
		if (tau::get(t).child_is(tau::bf_f)) return false;
		return std::nullopt;
	};
	auto is_tau_term = [](tref t) {
		return t && tau::get(t).is(tau::bf)
			&& is_tau_type<node>(tau::get(t).get_ba_type());
	};
	// Why a value written with a connective is no term over tau constants,
	// reported if it is no other value either.
	std::optional<result<tau_ba<BAs...>>> term_failure;
	auto add_term_failure = [&]() {
		if (term_failure) r.merge(std::move(*term_failure));
		term_failure.reset();
	};
	if (as_value) {
		// A stream value written as a term over tau constants is the
		// formula the operators of formulas give, in term form (decision
		// 12). It is read with the hooks off, which would fold the term
		// into one constant; what reads as no such term is read below.
		std::string_view text = src;
		while (!text.empty() && std::isspace(
			static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
		if (text.ends_with('.')) text.remove_suffix(1);
		tref t = nullptr;
		{
			use_hooks_guard<node> hooks_off(false);
			typename tau::get_options term_opts{
				.parse = { .start = tau::bf } };
			if (auto term = tau::get(std::string(text), term_opts);
				term.has_value()) t = term.value();
		}
		// The bare constant `1` or `0`, with its period or not: the term
		// form's one or zero. Read as a specification it is a term that
		// stands where a formula must be, which the parse refuses.
		if (auto one = bare_constant(t))
			return element(tau_ba<BAs...>::term_constant(*one));
		const bool connective = t && tau::get(t).is(tau::bf)
			&& (tau::get(t).child_is(tau::bf_neg)
				|| tau::get(t).child_is(tau::bf_and)
				|| tau::get(t).child_is(tau::bf_or)
				|| tau::get(t).child_is(tau::bf_xor));
		if (connective) {
			auto f = tau_ba_detail::formula_of_term<BAs...>(t);
			if (f.has_value())
				return element(tau_ba<BAs...>(
					f.value().nso_rr.rec_relations,
					f.value().nso_rr.main->get(), t));
			term_failure.emplace(std::move(f));
		}
	}
	// Braces around a term of type tau make a set of programs, so a term
	// of type tau is no value of a tau constant.
	auto refuse_term = [&]() -> out_t {
		add_term_failure();
		return r.with_error(code::type_error, as_value
			? "A value of type tau is a formula or a term over closed "
				"tau constants: " + truncate_for_message(src)
			: "Braces around a term of type tau make a set of programs, "
				"not a tau: { " + truncate_for_message(src) + " } takes "
				"no :tau, and its term must be closed");
	};
	if (!as_value && body == brace_body_kind::lift) return refuse_term();
	// typed by itself, not in the session's stream types
	tau_ba_detail::own_types_scope<node> own_types;
	// A constant keeps its main as the construction hooks fold it, so a
	// statement its reads ahead delay keeps its start with a time
	// constraint (tau_constant_shift). A stream value is decided from step
	// 0 as it is, also when it is parsed inside a constant's parse.
	tau_constant_shift_scope constant_shift(!as_value);
	tau_spec<node> s;
	s.no_implicit_always_warning();
	if (!s.parse(src)) {
		typename tau::get_options term_opts{
			.parse = { .start = tau::bf } };
		if (auto term = tau::get(src, term_opts); term.has_value()) {
			if (auto one = bare_constant(term.value()))
				return element(tau_ba<BAs...>::term_constant(*one));
			if (is_tau_term(term.value())) return refuse_term();
		}
		add_term_failure();
		for (const auto& error : s.errors())
			r.error(code::parse_error, error);
		if (s.errors().empty())
			r.error(code::parse_error, "Failed to parse tau constant");
		return r;
	}
	auto read = s.get_nso_rr();
	if (!read.has_value()) add_term_failure();
	TAU_TRY(auto nso_rr, std::move(read));
	// a source that is a term parses as a specification whose main is
	// that term
	if (nso_rr.main && nso_rr.rec_relations.empty())
		if (auto one = bare_constant(nso_rr.main->get()))
			return element(tau_ba<BAs...>::term_constant(*one));
	if (nso_rr.main && is_tau_term(nso_rr.main->get())) return refuse_term();
	// A constant keeps its main with its reads ahead moved back, and the
	// read that kept their start may fold away (`o1[t-1] = o1[t-1]` is
	// T): whether it read at t-k or t+k as typed is marked beside it, for
	// a decision or a run that takes it as its specification. A stream
	// value is decided from step 0 as it is, and is not marked.
	const bool written = !as_value
		&& tau_ba_detail::written_reads_relative<node>(s.as_written());
	return element(tau_ba_detail::marked_written_relative(
		tau_ba<BAs...>(nso_rr.rec_relations, nso_rr.main), written));
}

template <typename... BAs>
requires BAsPack<BAs...>
std::ostream& operator<<(std::ostream& os, const tau_ba<BAs...>& rs) {
	// A set of programs prints as its set expression, each leaf as braces
	// around its formula constant, so that it reads back as a set.
	if (rs.is_program_set()) {
		const bool by_term = rs.term && (tau_ba_detail::has_input_term(rs)
			|| tau_ba_detail::has_term_constant(rs)
			|| tau_ba_detail::term_outlives_main(rs,
				tau_ba_detail::element_main(rs)));
		tau_ba_detail::print_set_term<BAs...>(os, by_term ? rs.term->get()
			: tau_ba_detail::element_term(
				tau_ba_detail::formula_part(rs)));
		return os;
	}
	// A formula prints as its main; the term form's one and zero print as
	// the constant `1` or `0` (term_constant).
	if (tau_ba_detail::has_term_constant(rs))
		return os << tree<node<tau_ba<BAs...>, BAs...>>::get(rs.term->get());
	return print<node<tau_ba<BAs...>, BAs...>>(os, rs.nso_rr);
}

} // namespace idni::tau_lang
