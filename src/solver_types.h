// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file solver_types.h
 * @brief The solver's vocabulary types, without the solver's templates.
 *
 * Split out of solver.h so a BA plugin can name a solution or a solver_options
 * in its descriptor: solver.h ends by including solver.tmpl.h, whose folds call
 * back into the descriptors, so a descriptor including it would close a cycle.
 */

#ifndef __IDNI__TAU__SOLVER_TYPES_H__
#define __IDNI__TAU__SOLVER_TYPES_H__

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <set>

#include "tau_tree.h"

namespace idni::tau_lang {

/**
 * @typedef typed_nso
 * @brief A tree node (unused alias).
 */
using typed_nso = tref;

/**
 * @typedef var
 * @brief A variable node.
 */
using var = tref;

/**
 * @typedef minterm
 * @brief A minterm node: a conjunction of possibly negated variables.
 */
using minterm = tref;

/**
 * @typedef equality
 * @brief An equation node `f = 0`.
 */
using equality = tref;

/**
 * @typedef inequality
 * @brief An inequation node `f != 0`.
 */
using inequality = tref;

/**
 * @typedef equation
 * @brief An equation or inequation node.
 */
using equation = tref;

/**
 * @typedef equations
 * @brief Alias for a set of tau tree nodes.
 */
template <NodeType node>
using equations = subtree_set<node>;

/**
 * @typedef equation_system
 * @brief An optional equality and a set of inequalities, read as their
 * conjunction.
 */
template<NodeType node>
using equation_system = std::pair<std::optional<equality>,
				  std::set<inequality, subtree_less<node>>>;

/**
 * @typedef inequality_system
 * @brief Alias for a set of inequalities.
 */
template<NodeType node>
using inequality_system = subtree_set<node>;

/**
 * @typedef minterm_system
 * @brief A set of minterm inequalities.
 */
template<NodeType node>
using minterm_system = subtree_set<node>;

/**
 * @typedef solution
 * @brief A map of variables to the values (terms) assigned to them.
 */
template<NodeType node>
using solution = subtree_map<node, tref>;

/**
 * @enum solver_mode
 * @brief Which solution solve_system looks for.
 *
 * `maximum` and `minimum` look only for a maximal or a minimal solution and
 * give none when it fails; `general` tries a maximal one, then a minimal
 * one, then the general procedure.
 */
enum solver_mode {
	maximum, /**< Maximum mode */
	minimum, /**< Minimum mode */
	general  /**< General mode */
};

/**
 * @struct fresh_element_ledger
 * @brief Registry of atomless-witness generators minted disjoint from a
 * finite exclusion set, permanently independent of it (TABA, Homomorphisms
 * and Hemimorphisms) as long as later questions use a recorded superset of
 * the mint-time exclusion set (monotone scope).
 *
 * Membership is by `tref` identity (hash-consed), keeping this struct
 * untemplated on `node`.
 */
struct fresh_element_ledger {
	/// One minted value and the exclusion set it is disjoint from.
	struct generator {
		size_t index; /**< Position in generators, returned by mint() */
		tref value; /**< The minted splitter share */
		trefs disjoint_from; /**< Exclusion set in scope at mint time */
	};
	/// Every minted generator, in mint order (index == position).
	std::vector<generator> generators;

	// GC roots: this ledger's storage is invisible to interpreter::
	// collect_live_refs' `keep` set, so per-run values must be pinned here
	// against a later bintree<node>::gc() sweep. htref stays untemplated
	// (plain htree::sp); the tref<->htref conversion happens at the call
	// site in solver.tmpl.h.
	htrefs pins;

	// Records a generator built disjoint from disjoint_from at mint time and
	// returns its index. Pinning is the caller's job (pin(), below) -- this
	// method only compares/copies by identity, never dereferences.
	size_t mint(tref value, trefs disjoint_from) {
		size_t index = generators.size();
		generators.push_back({ index, value, std::move(disjoint_from) });
		return index;
	}

	// Root h against the next bintree<node>::gc() sweep for the rest of
	// this run.
	void pin(htref h) { pins.push_back(std::move(h)); }

	// Monotone-scope invariant: exclusion must be a recorded superset of
	// the generator's mint-time disjoint-from set. Asserts it in DEBUG
	// builds only; a no-op otherwise.
	void consult([[maybe_unused]] size_t index,
			[[maybe_unused]] const trefs& exclusion) const {
		DBG(for ([[maybe_unused]] tref e : generators.at(index).disjoint_from)
			assert(std::find(exclusion.begin(), exclusion.end(), e)
				!= exclusion.end());)
	}

	/// How much the ledger holds; what was recorded after it can be taken
	/// back (forget_since), as a step that fails does.
	struct extent {
		size_t generators = 0, pins = 0;
		std::map<size_t, htref> regions = {}; // fresh_regions
	};
	extent reach() const {
		return { generators.size(), pins.size(), fresh_regions };
	}
	/// Takes back what was recorded since the ledger reached @p e. It
	/// allocates nothing: a step that a failed allocation ended needs it.
	void forget_since(extent&& e) {
		std::erase_if(committed_index, [&e](const auto& kv) {
			return kv.second >= e.generators; });
		if (generators.size() > e.generators) generators.resize(e.generators);
		if (pins.size() > e.pins) pins.resize(e.pins);
		fresh_regions.swap(e.regions);
	}

	// Values actually committed as a step's output (ledger_commit_witness),
	// distinct from `generators` (mostly the ladder's internal bookkeeping).
	// A row's target found here needs no disjointness re-check (freeness);
	// anything else does. Keyed on the tref bit pattern, not the tref
	// itself (comparing unrelated pointers with < is UB).
	std::map<uintptr_t, size_t> committed_index;

	// Only the debug scope checks read the exclusion history.
	trefs committed_values() const {
		trefs values;
		DBG(values.reserve(committed_index.size());
		for (const auto& kv : committed_index)
			values.push_back(generators.at(kv.second).value);)
		return values;
	}

	// Marks value as ledger-expressed for the rest of this run, recording a
	// generator entry (disjoint_from = every value committed before it, in
	// DEBUG builds) so consult() can still answer a later monotone-scope
	// question about it.
	// Returns the generator index. The key is the node's address, so the
	// node must stay rooted while the ledger lives: ledger_commit_witness,
	// the one caller, pins it first.
	size_t register_committed(tref value) {
		size_t index = mint(value, committed_values());
		committed_index.emplace(reinterpret_cast<uintptr_t>(value), index);
		return index;
	}

	// True iff value was registered via register_committed this run --
	// category (a) in the fast exclusion path's partition.
	bool is_committed(tref value) const {
		return committed_generator(value).has_value();
	}

	// Generator index of a previously committed value, for consult().
	std::optional<size_t> committed_generator(tref value) const {
		auto it = committed_index.find(reinterpret_cast<uintptr_t>(value));
		if (it == committed_index.end()) return std::nullopt;
		return it->second;
	}

	// The still-fully-fresh region of each BA type, shrunk by every
	// register_committed so a further split of it stays disjoint from
	// everything committed (freeness); no entry means "the whole carrier".
	// A step commits outputs of several types, and a region holds only
	// values of its own type. Held as htref and reassigned (never mutated)
	// on every shrink. A region need not contain the committed values (the
	// complement of a constant folds into a new constant); those are pinned
	// on their own (ledger_commit_witness).
	std::map<size_t, htref> fresh_regions;
	template <NodeType node>
	tref region(size_t type) const {
		auto it = fresh_regions.find(type);
		tref v = it == fresh_regions.end() ? nullptr : it->second->get();
		return v ? v : tree<node>::_1(type);
	}
};

/**
 * @struct solver_options
 * @brief Options of one solver call.
 */
struct solver_options {
	/// A splitter of the top element, used when a value must lie strictly
	/// inside 1; may be null.
	tref splitter_one = nullptr; /**< Splitter option */
	solver_mode mode = solver_mode::general; /**< Solver mode option */
	/// Type id of the algebra the system is over.
	size_t type_id = 0;
	/// Without a ledger (nullptr) every value comes from the general solver.
	fresh_element_ledger* ledger = nullptr; /**< Fresh-generator ledger, per interpreter run; nullptr = today's behavior */
	/// The coordinates as written, in first-appearance order. A point
	/// coordinate removed by simplification is unbounded. Coordinates
	/// of other types determine when a tuple uses the product order.
	trefs asked_points = {};
	/// Set by the product order of the minimum and maximum modes for the
	/// atoms of one group of related types: the answer is a solution that
	/// no other one lies strictly beyond in the order of their solver, and
	/// the caller checks it in the product order.
	bool one_group = false;

	// An existence question needs no coordinate order.
	solver_options any_solution() const {
		return { splitter_one, general, type_id, ledger, {}, one_group };
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__SOLVER_TYPES_H__
