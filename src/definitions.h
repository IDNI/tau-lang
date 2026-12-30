// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file definitions.h
 * @brief Singleton registry of function/predicate definitions and I/O stream definitions.
 *
 * `definitions<node>` manages rewrite rules (head–body pairs), the I/O context
 * (named input/output stream bindings), and the global type scope used during
 * type inference.
 */

#ifndef DEFINITIONS_H
#define DEFINITIONS_H

#include <algorithm>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

#include "io_context.h"
#include "scoped_value.h"

namespace idni::tau_lang {

/**
 * @brief True when the definition heads @p a and @p b are one head up to the
 * names of their parameters: equal node for node, with a one-to-one renaming
 * between their variables, so `f(x)` matches `f(y)` and not `f(x, x)` `f(x, y)`.
 * An uninterpreted constant is a symbol of the signature, never renamed:
 * `p(<:c>')` and `p(<:d>')` are two heads, as a head matches a call by
 * the constant's name. The heads are compared below their type-inference
 * wrappers (definition_head_ref), so a predicate and a function of one
 * head are one definition: the later replaces the earlier.
 */
template <NodeType node>
bool same_definition_head(tref a, tref b) {
	using tau = tree<node>;
	std::map<tref, tref> forward, backward;
	std::function<bool(tref, tref)> same = [&](tref x, tref y) {
		const auto& nx = tau::get(x);
		const auto& ny = tau::get(y);
		if (!(nx.value == ny.value)) {
			// a variable's name is below it, so only its type can differ here
			if (!(nx.is(tau::variable) && ny.is(tau::variable))) return false;
		}
		// only the names of two constants are compared: a constant
		// written with its type (`<:c>:tau`) keeps the type as a child
		const bool x_constant = uconst_variable<node>(nx), y_constant = uconst_variable<node>(ny);
		if (x_constant || y_constant)
			return x_constant && y_constant && nx.first_tree().value == ny.first_tree().value;
		if ((nx.is(tau::variable) || nx.is(tau::capture))
			&& !is_io_var<node>(x) && !is_io_var<node>(y))
		{
			if (nx.get_ba_type() != ny.get_ba_type()) return false;
			auto [f, fnew] = forward.try_emplace(x, y);
			auto [b, bnew] = backward.try_emplace(y, x);
			return f->second == y && b->second == x;
		}
		const trefs cx = nx.get_children(), cy = ny.get_children();
		if (cx.size() != cy.size()) return false;
		for (size_t i = 0; i < cx.size(); ++i)
			if (!same(cx[i], cy[i])) return false;
		return true;
	};
	a = definition_head_ref<node>(a);
	b = definition_head_ref<node>(b);
	if (!a || !b) return a == b;
	return same(a, b);
}

namespace detail {

template <NodeType node>
uint64_t definition_head_hash_of(tref x) {
	using tau = tree<node>;
	const auto& n = tau::get(x);
	// a variable or a capture can be renamed, and an uninterpreted
	// constant is a variable: only its kind is kept
	if (n.is(tau::variable)) return 1;
	if (n.is(tau::capture)) return 2;
	// which functions a parameter ranges over is part of its type
	const uint64_t data = n.is(tau::ref_arg) ? 0 : n.value.data;
	uint64_t h = (static_cast<uint64_t>(n.value.nt) << 1)
		^ (data * 0x9e3779b97f4a7c15ull);
	for (tref c : n.get_children()) {
		// a type annotation is not part of the head
		if (tau::get(c).is(tau::typed)) continue;
		h ^= definition_head_hash_of<node>(c) + 0x9e3779b97f4a7c15ull
			+ (h << 6) + (h >> 2);
	}
	return h;
}

} // namespace detail

/**
 * @brief A hash of the definition head @p head that two heads for which
 * same_definition_head holds always share: a necessary condition, so heads
 * of different hashes are different heads and only heads of one hash need
 * the full comparison. It reads the head as written or typed alike (a type
 * annotation, a variable's name and its type are left out), without
 * building an untyped copy, and looks through the wrappers (bf, wff, bf_ref,
 * wff_ref) that a head registered after type inference carries around the
 * reference of the head as written.
 */
template <NodeType node>
size_t definition_head_hash(tref head) {
	head = definition_head_ref<node>(head);
	return head ? static_cast<size_t>(
		detail::definition_head_hash_of<node>(head)) : 0;
}

/**
 * @brief The definition head @p head with its types left out, as the heads
 * are compared up to their types (same_definition_head): `p(x:bv[8])` and
 * `p(x:bv[16])` give one head. The children are untyped before their
 * parent: a wrapper takes the type of its term (tree::get), so
 * the bf and ref_arg above `x` would otherwise keep the parameter's type.
 * A parameter that is a function is one of the type `bf<B>[n->1]` (so_link.h).
 */
template <NodeType node>
tref untyped_definition_head(tref head) {
	using tau = tree<node>;
	auto do_untype = [](tref n) {
		const auto& t = tau::get(n);
		return tau::untype(t.is(tau::ref_arg)
			? tau::get(tau::ref_arg, t.first()) : n);
	};
	return post_order<node>(head).apply_unique(do_untype);
}

/**
 * @brief The number of parameters the definition head @p head was written
 * with. A tuple parameter `x:P` became one parameter per member, named by
 * its path (`x.a`, `x.b`; adt_flatten), so neighbours that are members of
 * one variable count as one. Two heads of one definition can differ in it:
 * `g(x:P)`, P of two members of sbf, and `g(x:sbf, y:sbf)`.
 */
template <NodeType node>
size_t written_parameters(tref head) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	size_t n = 0;
	std::string last; // the tuple the parameter before is a member of
	for (tref v : (tt(definition_head_ref<node>(head)) | tau::ref_args
		|| tau::ref_arg || tau::bf || tau::variable || tau::var_name).values())
	{
		const std::string name = tau::get(v).get_string();
		const size_t dot = name.find('.');
		const std::string root = dot == std::string::npos
			? std::string() : name.substr(0, dot);
		if (root.empty() || root != last) ++n;
		last = root;
	}
	return n;
}

/**
 * @brief Where each definition of a list stands, by its head. A definition takes the
 * place of an earlier one of the same head (same_definition_head), and a new one stands
 * at the end. A case `h[n](x)` of a recurrence takes the definitions `h(x)` out of the
 * list, since a call `h(x)` asks for its fixed point from then on. So where a list holds
 * both forms, `h(x)` was stated later and has the calls without an index.
 */
template <NodeType node>
struct definition_places {
	/// The place @p at of a definition once those at the places @p out, the last one
	/// first, are gone from the list.
	struct placed { size_t at; std::vector<size_t> out; };

	/// Puts a definition of the head @p head in. The heads are compared as they are
	/// given: untyped (untyped_definition_head) for a list that holds one definition
	/// of a head whatever its types. A definition of the list that is not @p stated
	/// again, only read again, takes none out.
	placed put(tref head, bool stated = true) {
		const size_t hash = definition_head_hash<node>(head);
		placed p{ keys.size(), {} };
		for (auto [k, end] = by_hash.equal_range(hash); k != end; ++k)
			if (same_definition_head<node>(keys[k->second]->get(), head))
				p.at = k->second;
		const bool fresh = p.at == keys.size();
		rr_sig sig = get_rr_sig<node>(head);
		if (!sig.offset_arity) without_index.insert(sig);
		else if (stated || fresh) {
			sig.offset_arity = 0;
			if (without_index.erase(sig))
				for (size_t i = keys.size(); i-- > 0; )
					if (get_rr_sig<node>(keys[i]->get()) == sig)
						p.out.push_back(i);
		}
		put_at(keys, { p.at, {} }, tree<node>::geth(head));
		if (fresh) by_hash.emplace(hash, p.at);
		if (p.out.empty()) return p;
		take_out(keys, p);
		for (size_t i : p.out) if (i < p.at) --p.at;
		by_hash.clear();
		for (size_t i = 0; i < keys.size(); ++i) by_hash.emplace(
			definition_head_hash<node>(keys[i]->get()), i);
		return p;
	}

	/// Takes those that are gone out of @p list, one of those that stand in these
	/// places.
	template <typename T>
	static void take_out(std::vector<T>& list, const placed& p) {
		for (size_t i : p.out) list.erase(
			list.begin() + static_cast<std::ptrdiff_t>(i));
	}

	/// Puts @p value into @p list at @p p.
	template <typename T>
	static void put_at(std::vector<T>& list, const placed& p, T value) {
		take_out(list, p);
		if (p.at == list.size()) list.push_back(std::move(value));
		else list[p.at] = std::move(value);
	}

private:
	std::vector<htref> keys; // the heads, which are pinned
	std::unordered_multimap<size_t, size_t> by_hash; // their places
	std::set<rr_sig> without_index;
};

/** @brief A list of definitions, each in its place (definition_places). */
template <NodeType node>
struct placed_definitions {
	/// Puts @p rule in: true when it takes the place of another one. Two heads
	/// that differ in their types are two with @p typed, as in one text, and one
	/// without it, as in a session. One that is not @p stated again takes none out.
	bool put(const rewriter::rule& rule, bool typed = false, bool stated = true) {
		const tref head = rule.first->get();
		const auto p = places.put(typed ? head
			: untyped_definition_head<node>(head), stated);
		const bool replaces = !p.out.empty() || p.at != rules.size();
		definition_places<node>::put_at(rules, p, rule);
		return replaces;
	}

	rewriter::rules rules;
	definition_places<node> places;
};

/// Whether the definition @p own of a text has the name of a recurrence among @p called,
/// definitions of the session, and no index. The session's count as stated before those
/// of the text, so @p own stands behind them in a joined list.
template <NodeType node>
bool stands_behind(tref own, const rewriter::rules& called) {
	const auto& d = tree<node>::get(own);
	return d.is(tree<node>::rec_relation) && std::ranges::any_of(called,
		[sig = get_rr_sig<node>(d.first())](const rewriter::rule& rule) {
			return takes_calls_of(get_rr_sig<node>(rule.first->get()), sig);
		});
}

/// The definitions @p own of a text joined with those @p called of the session.
template <NodeType node>
trefs with_called_definitions(trefs own, const rewriter::rules& called) {
	using tau = tree<node>;
	for (const auto& [head, body] : called)
		own.push_back(tau::get(tau::rec_relation, head->get(), body->get()));
	std::ranges::stable_partition(own, [&called](tref d) {
		return !stands_behind<node>(d, called); });
	return own;
}

/// The main formula of @p own with the definitions it states, as one text. Two texts with
/// the same main formula can mean different things by it.
template <NodeType node>
tref text_of(const rr<node>& own) {
	using tau = tree<node>;
	const tref main = own.main->get();
	return own.rec_relations.empty() ? main
		: tau::get(tau::spec, tau::get(tau::definitions,
			with_called_definitions<node>({}, own.rec_relations)),
			tau::get(tau::main, main));
}

/// Heads stated in a text or earlier on its input line. A recurrence takes
/// the calls without an index. Otherwise a nearer rule replaces only the
/// same head, up to types and parameter names. The text keeps the heads live.
template <NodeType node>
struct nearer_heads {
	nearer_heads() = default;
	explicit nearer_heads(const trefs& heads) {
		for (tref head : heads) add(head);
	}

	void add(tref head) {
		const auto sig = get_rr_sig<node>(head);
		if (sig.offset_arity) recurrences.insert({ sig.name, 0, sig.arg_arity });
		by_hash.emplace(definition_head_hash<node>(head), head);
	}

	bool replaces(tref other) const {
		if (by_hash.empty()) return false;
		if (!recurrences.empty() && recurrences.contains(get_rr_sig<node>(other)))
			return true;
		auto [it, end] = by_hash.equal_range(definition_head_hash<node>(other));
		if (it == end) return false;
		const tref key = untyped_definition_head<node>(other);
		for (; it != end; ++it)
			if (same_definition_head<node>(key,
				untyped_definition_head<node>(it->second))) return true;
		return false;
	}

private:
	std::unordered_multimap<size_t, tref> by_hash;
	std::set<rr_sig> recurrences;
};

/// Those of the surrounding definitions that count beside a text's own.
template <NodeType node>
rewriter::rules definitions_beside(const trefs& own, rewriter::rules given) {
	if (own.empty() || given.empty()) return given;
	const nearer_heads<node> here(own);
	std::erase_if(given, [&here](const auto& rule) {
		return here.replaces(rule.first->get()); });
	return given;
}

/// Puts the surrounding definitions that still count after those of the text.
template <NodeType node>
void add_given_definitions(rewriter::rules& own, const rewriter::rules& given) {
	if (given.empty()) return;
	nearer_heads<node> here;
	for (const auto& [head, _] : own) here.add(head->get());
	for (const auto& rule : given)
		if (!here.replaces(rule.first->get())) own.push_back(rule);
}

/**
 * @brief Registry of function/predicate definitions and I/O stream bindings.
 *
 * Singleton (access via `instance()`). Stores ordered head–body rule pairs,
 * delegates I/O stream definitions to an embedded `io_context<node>`, and
 * maintains a global type scope.
 * @tparam node Tree node type satisfying `NodeType`.
 */
template<NodeType node>
struct definitions {
	using tau = tree<node>;

	/// During a REPL command the session can supply the definitions a
	/// text calls as read beside its own, including inside a quotation.
	using reader = std::function<idni::diagnostics::result<htrefs>(tref)>;
	inline static thread_local const reader* read_with = nullptr;
	struct reading_scope : scoped_value<const reader*> {
		explicit reading_scope(const reader* read)
			: scoped_value<const reader*>(read_with, read) {}
	};

	/**
	 * @brief Add or update the rule @p head → @p body.
	 *
	 * If a rule with the same head, up to its types and the names of its
	 * parameters, already exists, it is updated in-place: a head is
	 * registered as written and again after type inference, and a second
	 * copy would apply the rule twice per round. A case of a recurrence takes
	 * the rules without an index of its name out (definition_places).
	 * @param head Rewrite rule head.
	 * @param body Rewrite rule body.
	 * @param stated False for a rule of the table that is only read again.
	 * @return Index of the (possibly updated) rule.
	 */
	size_t add(htref head, htref body, bool stated = true) {
		const auto p = places.put(
			untyped_definition_head<node>(head->get()), stated);
		definition_places<node>::put_at(heads, p, std::move(head));
		definition_places<node>::put_at(bodies, p, std::move(body));
		return p.at;
	}

	/**
	 * @brief Add a definition as the session states it. A running command adds the rules
	 * it reads as well, typed, by add() alone.
	 * @param anew False for a definition that is only read again. One that is written anew
	 * has no type of the calls before it.
	 */
	size_t state(htref head, htref body, bool anew = true) {
		auto calls = [](const htref& n) {
			return tau::geth(second_order::as_calls<node>(n->get())); };
		stated.put({ calls(head), calls(body) }, false, anew);
		const auto sig = get_rr_sig<node>(head->get());
		if (anew && std::erase_if(types_taken, [&sig](const type_from_call& t) {
			return t.belongs_to(sig, 0); })) tau::clear_caches();
		return add(std::move(head), std::move(body), anew);
	}

	/** @brief Whether the session states the definition @p d of a text as it stands there. */
	bool is_stated(tref d) const {
		const auto& t = tau::get(d);
		return std::ranges::any_of(stated.rules, [&t](const rewriter::rule& rule) {
			return tau::subtree_equals(rule.first->get(), t.first())
				&& tau::subtree_equals(rule.second->get(), t.second());
		});
	}

	/// The types that the definitions of the session, and of the texts around a constant
	/// that is read, took from their calls (types_from_calls), in the order in which they
	/// did.
	std::vector<type_from_call> types_taken;

	/// The constants of a text call its definitions as the text does, so these have one
	/// type in all of them. The types that the calls in the constants give the definitions
	/// @p own of a text are kept to the end of the scope.
	struct text_scope {
		text_scope() { instance().texts.emplace_back(); }
		explicit text_scope(const rewriter::rules& own) : text_scope() {
			for (const auto& [head, _] : own) add(get_rr_sig<node>(head->get()));
		}
		void add(const rr_sig& sig) { instance().texts.back().insert(sig); }
		size_t depth() const { return instance().texts.size(); }
		~text_scope() {
			auto& defs = instance();
			std::erase_if(defs.types_taken, [&defs](const type_from_call& t) {
				return t.text == defs.texts.size(); });
			defs.texts.pop_back();
		}
		text_scope(const text_scope&) = delete;
		text_scope& operator=(const text_scope&) = delete;
	};

	/// The heads that the texts around a constant state, the nearest text last.
	std::vector<std::set<rr_sig>> texts;

	// The type belongs to a signature, but the arithmetic belongs to
	// each definition. A joined text can take p[0] from around a value
	// and p[n] from the session. Keep the session heads alongside the
	// type owners, for just the inference that borrows those owners.
	struct rule_sources {
		const std::map<rr_sig, size_t>& owners;
		subtree_set<node> session;
	};
	inline static thread_local const rule_sources* sources = nullptr;

	/** @brief The heads of @p rules from @p first on, which a text calls and does not state,
	 *  each with where it stands: in the nearest text around that states it, else in the
	 *  session (type_from_call::text). */
	std::map<rr_sig, size_t> called(const rewriter::rules& rules, size_t first) const {
		std::map<rr_sig, size_t> given;
		for (; first < rules.size(); ++first) {
			const auto sig = get_rr_sig<node>(rules[first].first->get());
			size_t text = texts.size();
			while (text && !texts[text - 1].contains(sig)) --text;
			given.emplace(sig, text);
		}
		return given;
	}

	/** @brief Take back the types taken since there were @p count of them. */
	void keep_types(size_t count) {
		if (count < types_taken.size()) types_taken.erase(
			types_taken.begin() + static_cast<std::ptrdiff_t>(count),
			types_taken.end());
	}

	/// What is refused gives no definition a type: the types taken since the start of the
	/// scope are taken back at its end, unless they are @ref kept.
	struct types_scope {
		bool kept = false;
		const size_t before = instance().types_taken.size();
		~types_scope() { if (!kept) instance().keep_types(before); }
	};

	/** @brief The rules in their places, for a list that begins with them. */
	placed_definitions<node> placed() const { return { get_sym_defs(), places }; }

	/** @brief Return a pointer to the ordered list of rule heads. */
	const std::vector<htref>* get_definition_heads() const {
		return &heads;
	}

	/** @brief Build and return the full list of head–body rewriter rules. */
	rewriter::rules get_sym_defs() const {
		rewriter::rules r;
		for (size_t i = 0; i < heads.size(); ++i)
			r.emplace_back(heads[i], bodies[i]);
		return r;
	}

	/** @brief Whether the rules are as they were typed, under either trace
	 *  semantics (rr::as_typed): a session that registers its definitions
	 *  again when the semantics changes says so. */
	bool as_typed = false;

	/** @brief Return a pointer to the embedded I/O context. */
	io_context<node>* get_io_context() {
		return &ctx;
	}

	/**
	 * @brief Return a pointer to the global type scope, merging in I/O-context types.
	 *
	 * New bindings from the I/O context are inserted into `global_scope` on each call.
	 */
	subtree_map<node, size_t>* get_global_scope() {
		for (const auto& [var, type] : ctx.types)
			global_scope.try_emplace(var->get(), type);
		return &global_scope;
	}

	/**
	 * @brief Replace the global type scope with @p global_scope.
	 * @param global_scope the new scope, taken by value; pass
	 * `std::move(...)` to avoid the copy.
	 */
	void set_global_scope(subtree_map<node, size_t> global_scope) {
		this->global_scope = std::move(global_scope);
	}

	/** @brief Capture of every mutable per-spec field (rule table, I/O
	 *  context, global type scope, types taken from calls), for
	 *  save()/restore() around an isolated compile. */
	struct snapshot {
		std::vector<htref> heads;
		std::vector<htref> bodies;
		io_context<node> ctx;
		subtree_map<node, size_t> global_scope;
		definition_places<node> places;
		placed_definitions<node> stated;
		std::vector<type_from_call> types_taken;
	};

	/** @brief A copy of the current rule table, I/O context and type scope. */
	snapshot save() const {
		return { heads, bodies, ctx, global_scope, places, stated, types_taken };
	}

	/**
	 * @brief Replace the rule table, I/O context and type scope with @p s.
	 * @param s a snapshot taken by save(); it is moved from.
	 */
	void restore(snapshot s) {
		heads = std::move(s.heads);
		bodies = std::move(s.bodies);
		ctx = std::move(s.ctx);
		global_scope = std::move(s.global_scope);
		places = std::move(s.places);
		stated = std::move(s.stated);
		types_taken = std::move(s.types_taken);
	}

	/** @brief Capture of the rule table alone (heads and bodies): not the
	 *  I/O context nor the type scope, which outlive a command. */
	struct rules_snapshot {
		std::vector<htref> heads;
		std::vector<htref> bodies;
		definition_places<node> places;
	};

	/** @brief A copy of the current rule table only. */
	rules_snapshot save_rules() const {
		return { heads, bodies, places };
	}

	/**
	 * @brief Put the rule table back to @p s, leaving the I/O context and
	 * the type scope as they are.
	 * @param s a snapshot taken by save_rules(); it is moved from.
	 */
	void restore_rules(rules_snapshot s) {
		heads = std::move(s.heads);
		bodies = std::move(s.bodies);
		places = std::move(s.places);
	}

	/** @brief Return a reference to the per-node type map in the I/O context. */
	subtree_htref_map<node, size_t>& get_types() {
		return ctx.types;
	}

	/** @brief Return the number of registered rules. */
	size_t size() const {
		DBG(assert(heads.size() == bodies.size());)
		return heads.size();
	}

	/** @brief Return the last registered rule as a head–body pair; requires size() > 0. */
	rewriter::rule back() const {
		return std::make_pair(heads.back(), bodies.back());
	}

	/** @brief Return rule @p i as a head–body pair; @p i must be below size(). */
	rewriter::rule operator[](const size_t i) const {
		return std::make_pair(heads[i], bodies[i]);
	}

	/** @brief Return the process-global singleton `definitions` instance.
	 *  NOTE: NOT thread-safe. The tau library assumes single-threaded access.
	 *  Do not access this singleton from multiple threads concurrently. */
	static definitions& instance() {
		static definitions d;
		// No gc callback may clear this registry: collect_live_refs
		// pins every global_scope key, and ctx.{types,inputs,outputs}
		// are htref-keyed maps whose nodes survive gc by construction.
		return d;
	}

	/** @brief Clear all rules, I/O context, and type scope. */
	void clear() {
		heads.clear();
		bodies.clear();
		places = {};
		stated = {};
		types_taken.clear();
		ctx.clear();
		global_scope.clear();
	}

	/**
	 * @brief Insert every raw tref held by this registry into @p keep.
	 *
	 * `heads`/`bodies` are htrefs and `ctx.{types,inputs,outputs}` are
	 * htref-keyed (auto-tracked via the non-expired weak_ptr entries in
	 * `M`), so only the tref-keyed `global_scope` needs walking.
	 * @param keep Set of tree nodes to preserve across gc.
	 */
	void collect_live_refs(std::unordered_set<tref>& keep) const {
		for (auto& [k, _] : global_scope) keep.insert(k);
	}
private:
	definitions() = default;

	std::vector<htref> heads = {};
	std::vector<htref> bodies = {};
	definition_places<node> places; // of the heads, untyped
	placed_definitions<node> stated; // by the session, as its texts hold them

	io_context<node> ctx; // input and output definitions
	subtree_map<node, size_t> global_scope;
};

/// Whether the session declares a stream @p name (`pay : bv[1] := in console`),
/// for typed_text::is_stream.
template <NodeType node>
bool is_declared_stream(const std::string& name) {
	const auto& ctx = definitions<node>::instance().get_io_context();
	return ctx && ctx->declared.contains(name);
}

/**
 * @brief Leaves the session as it was: the definitions, the stream
 * declarations and the stream types that exist when the scope starts are the
 * ones that exist when it ends, also on unwinding.
 *
 * Reading a specification records its streams and their types in the
 * session, where they type every later one. A call that only answers a
 * question (sat, realizable, unsat_core) must not leave them there, and
 * neither must a build from text, whose interpreter has them for itself: a
 * later specification is free to use the same names with other types. The type
 * that a call in it gave a definition of the session stays with the definition.
 *
 * The type scope of the saved state is keyed by raw trefs, which a sweep of
 * the tree store during the call cannot see (definitions::collect_live_refs
 * walks the current one only), so this scope pins them.
 */
template <NodeType node>
class definitions_scope {
public:
	definitions_scope()
		: defs(definitions<node>::instance()), saved(defs.save())
	{
		pinned.reserve(saved->global_scope.size());
		for (const auto& [v, _] : saved->global_scope)
			pinned.push_back(tree<node>::geth(v));
	}
	~definitions_scope() {
		if (!saved) return;
		saved->types_taken = std::move(defs.types_taken);
		defs.restore(std::move(*saved));
	}
	definitions_scope(const definitions_scope&) = delete;
	definitions_scope& operator=(const definitions_scope&) = delete;

	/// What the call recorded stays in the session.
	void keep() { saved.reset(); }

private:
	definitions<node>& defs;
	std::optional<typename definitions<node>::snapshot> saved;
	std::vector<htref> pinned;
};

}

#endif //DEFINITIONS_H
