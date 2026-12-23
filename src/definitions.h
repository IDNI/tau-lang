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

#include <optional>
#include <unordered_map>
#include <vector>

#include "io_context.h"

namespace idni::tau_lang {

/**
 * @brief The reference of the definition head @p head below the wrappers
 * (bf, bf_ref, wff, wff_ref) that a head carries after type inference, a
 * type annotation beside it left out; @p head itself when it carries none.
 * A head is registered as written and again typed, a predicate's in
 * wff > wff_ref and a function's in bf > bf_ref: whether two heads are one
 * definition is decided on their references, so a later definition of the
 * same head replaces the earlier one whichever kind either was read as.
 */
template <NodeType node>
tref definition_head_ref(tref head) {
	using tau = tree<node>;
	while (head) {
		const auto& t = tau::get(head);
		if (t.is(tau::ref) || !(t.is(tau::bf) || t.is(tau::bf_ref)
			|| t.is(tau::wff) || t.is(tau::wff_ref))) break;
		tref only = nullptr;
		size_t count = 0;
		for (tref c : t.get_children())
			if (!tau::get(c).is(tau::typed)) { only = c; ++count; }
		if (count != 1) break;
		head = only;
	}
	return head;
}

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
	// a constant is compared by its name, never renamed
	auto is_uconst = [](const tau& t) {
		return t.is(tau::variable) && t.child_is(tau::uconst_name);
	};
	std::function<bool(tref, tref)> same = [&](tref x, tref y) {
		const auto& nx = tau::get(x);
		const auto& ny = tau::get(y);
		if (!(nx.value == ny.value)) {
			// a variable's name is below it, so only its type can differ here
			if (!(nx.is(tau::variable) && ny.is(tau::variable))) return false;
		}
		// only the names of two constants are compared: a constant
		// written with its type (`<:c>:tau`) keeps the type as a child
		if (is_uconst(nx) || is_uconst(ny))
			return is_uconst(nx) && is_uconst(ny)
				&& tau::get(nx.first()).value
					== tau::get(ny.first()).value;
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
	uint64_t h = (static_cast<uint64_t>(n.value.nt) << 1)
		^ (static_cast<uint64_t>(n.value.data) * 0x9e3779b97f4a7c15ull);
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
 * parent: a node built untyped takes the type of its first typed child
 * (tree::get), so a parent untyped first would take its typed child's type
 * back, and the bf and ref_arg above `x` would keep the parameter's type.
 */
template <NodeType node>
tref untyped_definition_head(tref head) {
	using tau = tree<node>;
	auto do_untype = [](tref n) { return tau::untype(n); };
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

	/** @brief What add() looks a head up by: the key of each head (the
	 *  head untyped, without the wrappers of a typed head) in the order of
	 *  `heads`, and the indices of the heads by the hash of their key.
	 *  A snapshot carries it, so a restore needs no rebuild. */
	struct head_index {
		std::vector<htref> keys;
		std::unordered_multimap<size_t, size_t> by_hash;
	};

	/**
	 * @brief Add or update the rule @p head → @p body.
	 *
	 * If a rule with the same head, up to its types and the names of its
	 * parameters, already exists, it is updated in-place: a head is
	 * registered as written and again after type inference, and a second
	 * copy would apply the rule twice per round. Found by the hash of its
	 * head: only the heads of the same hash are compared.
	 * @param head Rewrite rule head.
	 * @param body Rewrite rule body.
	 * @return Index of the (possibly updated) rule.
	 */
	size_t add(htref head, htref body) {
		// Each head's key is kept beside it and found by its hash, so a
		// registration untypes the new head only and compares it with the
		// heads of its own hash, not with every head.
		sync_index();
		const tref key = head_key(head);
		const size_t hash = definition_head_hash<node>(key);
		// Check if rule is updated
		size_t found = heads.size();
		const auto range = index.by_hash.equal_range(hash);
		for (auto it = range.first; it != range.second; ++it)
			if (it->second < found && same_definition_head<node>(
				index.keys[it->second]->get(), key))
					found = it->second;
		if (found < heads.size()) {
			// update definition
			heads[found] = head;
			bodies[found] = body;
			index.keys[found] = tau::geth(key);
			return found;
		}
		heads.push_back(head);
		bodies.push_back(body);
		index.keys.push_back(tau::geth(key));
		index.by_hash.emplace(hash, heads.size() - 1);
		return heads.size() - 1;
	}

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

	/** @brief Return a reference to the named input-stream definition map. */
	subtree_htref_map<node, size_t>& get_input_defs() {
		return ctx.inputs;
	}

	/** @brief Return a reference to the named output-stream definition map. */
	subtree_htref_map<node, size_t>& get_output_defs() {
		return ctx.outputs;
	}

	/**
	 * @brief Return a pointer to the global type scope, merging in I/O-context types.
	 *
	 * New bindings from the I/O context are inserted into `global_scope` on each call.
	 */
	subtree_map<node, size_t>* get_global_scope() {
		for (auto& [var, type] : ctx.types) {
			tref t = var->get();
			if (auto it = global_scope.find(t);
				it == global_scope.end())
					global_scope[t] = type;
		}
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
	 *  context, global type scope), for save()/restore() around an
	 *  isolated compile. */
	struct snapshot {
		std::vector<htref> heads;
		std::vector<htref> bodies;
		io_context<node> ctx;
		subtree_map<node, size_t> global_scope;
		head_index index;
	};

	/** @brief A copy of the current rule table, I/O context and type scope. */
	snapshot save() const {
		return { heads, bodies, ctx, global_scope, index };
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
		index = std::move(s.index);
	}

	/** @brief Capture of the rule table alone (heads and bodies): not the
	 *  I/O context nor the type scope, which outlive a command. */
	struct rules_snapshot {
		std::vector<htref> heads;
		std::vector<htref> bodies;
		head_index index;
	};

	/** @brief A copy of the current rule table only. */
	rules_snapshot save_rules() const {
		return { heads, bodies, index };
	}

	/**
	 * @brief Put the rule table back to @p s, leaving the I/O context and
	 * the type scope as they are.
	 * @param s a snapshot taken by save_rules(); it is moved from.
	 */
	void restore_rules(rules_snapshot s) {
		heads = std::move(s.heads);
		bodies = std::move(s.bodies);
		index = std::move(s.index);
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
		index = {};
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
	head_index index; // keys of heads, by hash; see sync_index()

	// The key of a head: its reference, untyped. The REPL registers a head
	// as written (a bare reference) and again after type inference (wrapped
	// in bf > bf_ref or wff > wff_ref): compare the references, so the typed
	// rule replaces the provisional one instead of standing beside it.
	static tref head_key(const htref& h) {
		return definition_head_ref<node>(
			untyped_definition_head<node>(h->get()));
	}

	// Builds the index when it does not describe `heads`: only add() changes
	// the heads and keeps it, and a snapshot restores it with them, so this
	// is a safeguard that costs one pass over the heads at most.
	void sync_index() {
		if (index.keys.size() == heads.size()) return;
		index = {};
		for (size_t i = 0; i < heads.size(); ++i) {
			const tref key = head_key(heads[i]);
			index.keys.push_back(tau::geth(key));
			index.by_hash.emplace(definition_head_hash<node>(key), i);
		}
	}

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
 * later specification is free to use the same names with other types.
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
	~definitions_scope() { if (saved) defs.restore(std::move(*saved)); }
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
