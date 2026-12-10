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

#include <cctype>
#include <set>

#include "io_context.h"

namespace idni::tau_lang {

/**
 * @brief True when the definition heads @p a and @p b are one head up to the
 * names of their parameters: equal node for node, with a one-to-one renaming
 * between their variables, so `f(x)` matches `f(y)` and not `f(x, x)` `f(x, y)`.
 * An uninterpreted constant is a symbol of the signature, never renamed:
 * `p(<:c>')` and `p(<:d>')` are two heads, as a head matches a call by
 * the constant's name.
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
	return same(a, b);
}

/**
 * @brief @p head without its types: the inferred ones and the written ones
 * (`typed` children, as in `x:bv[2]`). A function eliminated into formulas
 * is stored as written and a rewrite rule typed; compared through this, a
 * head of one and a head of the other match when they name one function.
 */
template <NodeType node>
tref head_without_types(tref head) {
	using tau = tree<node>;
	auto do_untype = [](tref n) { return tau::untype(n); };
	std::function<tref(tref)> strip = [&](tref x) -> tref {
		const auto& n = tau::get(x);
		trefs ch;
		bool changed = false;
		for (tref c : n.children()) {
			if (tau::get(c).is(tau::typed)) { changed = true; continue; }
			tref r = strip(c);
			changed |= r != c;
			ch.push_back(r);
		}
		return changed ? tau::get(n.value, ch) : x;
	};
	return strip(pre_order<node>(head).apply_unique(do_untype));
}

/**
 * @brief Whether the definition heads @p a and @p b name one function: the
 * same head without types (same_definition_head, up to parameter names), or
 * the same printed head once its written types (`:bv[2]`) are taken out,
 * for a head whose annotation the tree keeps in another form.
 */
template <NodeType node>
bool same_function_head(tref a, tref b) {
	if (same_definition_head<node>(head_without_types<node>(a),
		head_without_types<node>(b))) return true;
	auto text = [](tref h) {
		const std::string s = tree<node>::get(h).to_str();
		std::string o;
		for (size_t i = 0; i < s.size(); ++i) {
			if (s[i] == ':' && i + 1 < s.size()
				&& std::isalpha(static_cast<unsigned char>(s[i + 1])))
			{
				size_t k = i + 1;
				while (k < s.size() && (std::isalnum(
					static_cast<unsigned char>(s[k])) || s[k] == '_')) ++k;
				if (k < s.size() && s[k] == '[') {
					while (k < s.size() && s[k] != ']') ++k;
					if (k < s.size()) ++k;
				}
				i = k - 1;
				continue;
			}
			if (s[i] != ' ') o += s[i];
		}
		return o;
	};
	return text(a) == text(b);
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

	/**
	 * @brief Add or update the rule @p head → @p body.
	 *
	 * If a rule with the same head, up to its types and the names of its
	 * parameters, already exists, it is updated in-place: a head is
	 * registered as written and again after type inference, and a second
	 * copy would apply the rule twice per round. Linear in the number of
	 * rules.
	 * @param head Rewrite rule head.
	 * @param body Rewrite rule body.
	 * @return Index of the (possibly updated) rule.
	 */
	size_t add(htref head, htref body) {
		auto do_untype = [](tref n) { return tau::untype(n); };
		auto untyped = [&do_untype](const htref& h) {
			return pre_order<node>(h->get()).apply_unique(do_untype);
		};
		tref key = untyped(head);
		// A rule replaces a function of the same head that was
		// eliminated into formulas (a later definition wins).
		drop_eliminated(head->get());
		// Check if rule is updated
		for (size_t i = 0; i < heads.size(); ++i) {
			if (same_definition_head<node>(untyped(heads[i]), key)) {
				// update definition
				heads[i] = head;
				bodies[i] = body;
				return i;
			}
		}
		heads.push_back(head);
		bodies.push_back(body);
		return heads.size() - 1;
	}

	/**
	 * @brief What is known of a function that is eliminated into formulas
	 * at its calls instead of being a rewrite rule: a function with
	 * arithmetic under `overflow off`, or one defined by cases
	 * (ba_types_inference_elim.tmpl.h).
	 */
	struct eliminated_info {
		bool off = false;        ///< defined under `overflow off`
		bool arith = false;      ///< its body holds untyped arithmetic
		size_t result_type = 0;  ///< 0: determined at each call
	};

	/**
	 * @brief Store the definition @p def (a rec_relation, as written) as a
	 * function eliminated at its calls. It replaces an eliminated function
	 * and a rewrite rule of the same head.
	 */
	void add_eliminated(htref def, eliminated_info info) {
		tref h = tree<node>::get(def->get()).first();
		drop_eliminated(h);
		for (size_t i = 0; i < heads.size(); ++i)
			if (same_function_head<node>(heads[i]->get(), h))
			{
				heads.erase(heads.begin() + static_cast<std::ptrdiff_t>(i));
				bodies.erase(bodies.begin() + static_cast<std::ptrdiff_t>(i));
				break;
			}
		eliminated.emplace_back(def, info);
	}

	/** @brief The eliminated functions, in the order of definition. */
	const std::vector<std::pair<htref, eliminated_info>>&
		get_eliminated() const { return eliminated; }

	/** @brief The info of the eliminated function @p def, or nullptr. */
	const eliminated_info* find_eliminated(tref def) const {
		for (const auto& [d, i] : eliminated)
			if (d->get() == def) return &i;
		return nullptr;
	}

	/** @brief The info of the eliminated function whose head is @p head up
	 *  to types and parameter names, or nullptr. */
	const eliminated_info* find_eliminated_head(tref head) const {
		for (const auto& [d, i] : eliminated)
			if (same_function_head<node>(
				tree<node>::get(d->get()).first(), head)) return &i;
		return nullptr;
	}

	/** @brief What the last type inference found about the eliminated
	 *  functions it saw defined: read by the REPL when it stores them. */
	std::map<tref, eliminated_info>& classified() { return classified_; }

	/** @brief For a definition classified() that a line writes at several
	 *  places and that is eliminated only at some of them (a rule member
	 *  written before and after its family's eliminated definition): those
	 *  places (the indices of the commands), where the REPL stores it as
	 *  eliminated; it stores it as a rule at the others. */
	std::map<tref, std::set<long>>& classified_places() {
		return classified_places_;
	}

	/** @brief The predicates stored as written because they call a function
	 *  eliminated into formulas, by their heads without types: the mode
	 *  (`overflow off`) of their definition, which they keep where they are
	 *  used (ba_types_inference_elim.tmpl.h). */
	std::map<std::string, bool>& written_modes() { return written_modes_; }

	/** @brief The modes that the last type inference found for the
	 *  predicates it checked to store as written, by their heads: the REPL
	 *  moves one into written_modes() when it stores the predicate, so that
	 *  a line refused after the check changes nothing. Kept by clear(): a
	 *  `reset` on a line comes before the definitions after it are stored. */
	std::map<std::string, bool>& written_modes_pending() {
		return written_modes_pending_;
	}

	/**
	 * @brief Decides the satisfiability of a typed formula for the
	 * warnings about a function defined by cases (no value, two values);
	 * set by the REPL, which can call the solver. Empty: the warnings are
	 * read on the text and say "may".
	 */
	std::function<std::optional<bool>(tref)> sat_hook;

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
		std::vector<std::pair<htref, eliminated_info>> eliminated;
		io_context<node> ctx;
		subtree_map<node, size_t> global_scope;
		std::map<std::string, bool> written_modes;
	};

	/** @brief A copy of the current rule table, I/O context and type scope. */
	snapshot save() const {
		return { heads, bodies, eliminated, ctx, global_scope,
			written_modes_ };
	}

	/**
	 * @brief Replace the rule table, I/O context and type scope with @p s.
	 * @param s a snapshot taken by save(); it is moved from.
	 */
	void restore(snapshot s) {
		heads = std::move(s.heads);
		bodies = std::move(s.bodies);
		eliminated = std::move(s.eliminated);
		ctx = std::move(s.ctx);
		global_scope = std::move(s.global_scope);
		written_modes_ = std::move(s.written_modes);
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
		eliminated.clear();
		classified_.clear();
		classified_places_.clear();
		written_modes_.clear();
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

	// Removes the eliminated function whose head is @p h up to types and
	// parameter names.
	void drop_eliminated(tref h) {
		for (size_t i = 0; i < eliminated.size(); ++i)
			if (same_function_head<node>(
				tree<node>::get(eliminated[i].first->get()).first(), h))
			{
				eliminated.erase(eliminated.begin()
					+ static_cast<std::ptrdiff_t>(i));
				return;
			}
	}

	std::vector<std::pair<htref, eliminated_info>> eliminated = {};
	std::map<tref, eliminated_info> classified_ = {};
	std::map<tref, std::set<long>> classified_places_ = {};
	std::map<std::string, bool> written_modes_ = {};
	std::map<std::string, bool> written_modes_pending_ = {};

	std::vector<htref> heads = {};
	std::vector<htref> bodies = {};

	io_context<node> ctx; // input and output definitions
	subtree_map<node, size_t> global_scope;
};

}

#endif //DEFINITIONS_H
