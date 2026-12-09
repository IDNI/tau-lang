// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "heuristics/simplify_options.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "bv_ba_simplification"

namespace idni::tau_lang {

using namespace cvc5;
using namespace idni;

// The inverse operator used to cancel @p operation when moving an operand
// across a block: bf_add <-> bf_sub and bf_mul <-> bf_div. Anything else is an
// unsupported operation -- see the caller-bug note in the body.
template<NodeType node>
result<typename node::type> inverse_of(size_t operation) {
	using tau = tree<node>;

	result<typename node::type> r;
	if (operation == tau::bf_add) return r.with_value(tau::bf_sub);
	if (operation == tau::bf_mul) return r.with_value(tau::bf_div);
	if (operation == tau::bf_sub) return r.with_value(tau::bf_add);
	if (operation == tau::bf_div) return r.with_value(tau::bf_mul);
	// Every caller in this file only ever passes one of the four operators
	// above; reaching here means a caller bug, not a malformed term.
	DBG(assert(false && "inverse_of: operation is not one of bf_add/bf_sub/bf_mul/bf_div");)
	return r.with_error(code::unsupported_operation,
		"inverse_of: unsupported operation",
		{{ label::value, node::name(operation) }});
}

// The identity element for an associative @p operation: 0 for bf_add, the
// numeric one for bf_mul. Only these two are ever passed as the direct
// (non-inverse) operator of a block (see the DBG asserts in
// combine_diff/build_simplification). Note that `1` (bf_t) is the all-ones
// top element of a bitvector type, not its multiplicative identity, so the
// bf_mul identity is built as the constant value 1 of the type's width.
template<NodeType node>
result<tref> identity_of(size_t operation, size_t type) {
	using tau = tree<node>;
	result<tref> r;

	if (operation == tau::bf_add) return r.with_value(_0<node>(type));
	if (operation == tau::bf_mul) {
		TAU_TRY(size_t width, get_bv_width<node>(get_ba_type_tree<node>(type)));
		return r.with_value(tau::build_bf_ba_constant(make_bitvector_value(width, 1), type));
	}
	DBG(assert(false && "identity_of: operation must be bf_add or bf_mul");)
	return r.with_error(code::unsupported_operation,
		"identity_of: unsupported operation", {{ label::value, operation }});
}

// Both overloads return/accept *bare* (unwrapped) values: a lone leaf
// operand as-is, or an unwrapped operation(...)-kind node for two or more
// folded operands. tau::bf-wrap is applied only where a value is used as an
// operand of another operation(...) call, never around the final result.
// The final result replaces the block's top node (a bf_add/bf_sub/bf_mul
// node -- bf_div is never a block root, see simplify_block_root), whose own
// parent already supplies its "bf" wrapper. Wrapping the final result again
// nests the whole term in one more redundant "bf" layer -- harmless for a
// lone leaf (leaves aren't re-wrapped by a later round), but for a
// multi-operand result this re-detects the same operation(...) node as a
// "new" block on every subsequent round and re-wraps it again, growing the
// term forever instead of reaching a fixpoint.
/**
 * @internal
 * @brief Splits @p arguments into a folded variable-side term and a folded
 * constant-side term for a single associative @p operation.
 *
 * Constants (`ba_constant` and the `T`/`F` elements) are combined pairwise
 * via @p operation into one bare term; variables -- and any other
 * non-constant operand, e.g. an opaque subtree contributed by a nested
 * block (see @ref collect_block_operand) -- are combined into another.
 * Either side may be `nullptr` if no operand of that kind was present. No
 * operand kind is ever dropped: a `variable`-only classification of the
 * non-constant side would silently drop an opaque operand (an `&`
 * sub-term, a cast, a `bf_ref` call, ...) and delete part of the term (see
 * @ref simplify_blocks).
 * @tparam node Tree node type.
 * @param arguments Operands to fold (variables, constants or opaque terms).
 * @param operation The associative bf operator to fold with (`bf_add` etc.).
 * @param type BA type identifier (unused directly, kept for signature symmetry).
 * @return Pair of (folded variable term or `nullptr`, folded constant term or `nullptr`).
 *
 * @par Example
 * @code{.cpp}
 * // Folding [X, {1}, {2}] with bf_add: variables={X}, constants={1}+{2}.
 * // Operands must be operator nodes -- take the op() of each parsed term
 * // first, or every operand is classified as a non-constant term.
 * auto pbf = parse_bf();
 * tref x  = tau::op(tau::get("X:bv[8]", pbf));
 * tref c1 = tau::op(tau::get("{1}:bv[8]", pbf));
 * tref c2 = tau::op(tau::get("{2}:bv[8]", pbf));
 * auto [vars, ctes] = build_simplification<node_t>({x, c1, c2}, tau::bf_add, bv_type_id<node_t>(8));
 * // tau::get(vars).to_str() == "X"
 * // tau::get(ctes).to_str() == "{ 1 }:bv[8]+{ 2 }:bv[8]" (not yet folded to
 * // { 3 }:bv[8] -- that happens when the caller's own fixpoint loop
 * // re-visits this constant-only subterm as its own block)
 * @endcode
 * @endinternal
 */
template<NodeType node>
std::pair<tref, tref> build_simplification(const trefs& arguments, size_t operation, [[maybe_unused]] size_t type) {
	using tau = tree<node>;

	tref ctes = nullptr;
	tref vars = nullptr;

	for (const tref& op : arguments) {
		auto nt = tau::get(op).get_type();
		switch (nt) {
			case tau::ba_constant: case tau::bf_t: case tau::bf_f:
				ctes = ctes ? tau::get_bare(operation, { tau::finish_bf(ctes), tau::as_bf(op) })
					: op;
				break;
			// tau::variable, and anything else (an opaque non-constant
			// subtree contributed by collect_block_operand): fold
			// identically -- both are "unknown" values for this operation.
			default:
				vars = vars ? tau::get_bare(operation, { tau::finish_bf(vars), tau::as_bf(op) })
					: op;
				break;
		}
	}
	return {vars, ctes};
}

/**
 * @internal
 * @brief Combines a "direct" side and an "inverse" side into a single bare
 * term: `args_side operation^-1 invs_side` (e.g. `args_side - invs_side`
 * when @p operation is `bf_add`).
 *
 * Never introduces a spurious identity operand: either side may be
 * `nullptr` (e.g. `1 - X` has a constant only on the args side and a
 * variable only on the invs side), and unconditionally wrapping a null
 * `tref` would crash tree construction.
 * @tparam node Tree node type.
 * @param operation The associative operator whose inverse combines the two sides.
 * @param type BA type identifier, used to build the identity (0 for bf_add,
 * 1 for bf_mul) when @p args_side is absent.
 * @param args_side The direct-side term, or `nullptr`.
 * @param invs_side The inverse-side term, or `nullptr`.
 * @return The combined bare term, or `nullptr` if both sides are absent.
 *
 * @par Example
 * @code{.cpp}
 * // Only an inverse side present, operation=bf_add: builds bf_sub(0, X)
 * tref x = tau::op(tau::get("X:bv[8]", parse_bf()));
 * tref res = combine_diff<node_t>(tau::bf_add, bv_type_id<node_t>(8), nullptr, x);
 * CHECK( tau::get(res).is(tau::bf_sub) );
 * @endcode
 * @endinternal
 */
template<NodeType node>
result<tref> combine_diff(size_t operation, size_t type, tref args_side, tref invs_side) {
	using tau = tree<node>;
	result<tref> r;

	DBG(assert((operation == tau::bf_add || operation == tau::bf_mul)
		&& "combine_diff: operation must be the direct (non-inverse) associative operator");)

	if (!args_side && !invs_side) return r.with_value(nullptr);
	if (!invs_side) return r.with_value(args_side);
	if (!args_side) {
		TAU_TRY(tref id, identity_of<node>(operation, type));
		TAU_TRY(auto inverse, inverse_of<node>(operation));
		return r.with_value(tau::get_bare(inverse, id,
			tau::finish_bf(invs_side)));
	}
	TAU_TRY(auto inverse, inverse_of<node>(operation));
	return r.with_value(tau::get_bare(inverse, tau::finish_bf(args_side),
		tau::finish_bf(invs_side)));
}

/**
 * @internal
 * @brief Folds one associative block, given its direct operands @p arguments
 * and its inverse-side operands @p inverses.
 *
 * Only the additive family is a group here. `+`/`-` are associative and
 * commutative in Z/2^n and mutually inverse, so operands may be reordered and
 * a term occurring on both sides cancels. `*`/`/` share none of that:
 * `bvudiv` is not the inverse of `bvmul` (`X*Y/Y != X` as soon as `X*Y` wraps
 * -- bv[4], X=5, Y=4 gives 1 -- and `X/X` is all ones at X=0), division does
 * not reassociate (`a/(b/c) != (a/b)/c`, `(a*b)/c != a*(b/c)` once either
 * product wraps), and neither BA element (`0` = all zeros, `1` = all ones) is
 * the multiplicative identity, so there is no identity to seed an absent side
 * with. A multiplicative block is therefore folded only when it holds no
 * division at all, in which case it is a pure product and regrouping is
 * sound; `simplify_blocks` recovers the pure-product sub-blocks of a block it
 * declined here by descending into the block top's operands.
 * @tparam node Tree node type.
 * @param arguments Direct-side operands.
 * @param inverses Inverse-side operands.
 * @param operation The block's canonical operator (`bf_add` or `bf_mul`).
 * @param type BA type identifier used to build the `0` identity.
 * @return The folded bare term, or `nullptr` when no sound fold exists.
 * @endinternal
 */
template<NodeType node>
result<tref> build_simplification(const trefs& arguments, const trefs& inverses, size_t operation, size_t type) {
	using tau = tree<node>;
	result<tref> r;

	DBG(assert((operation == tau::bf_add || operation == tau::bf_mul)
		&& "build_simplification: operation must be the direct (non-inverse) associative operator");)

	// A multiplicative block holding any division (a non-empty inverse
	// side) has no sound fold (see the note above): bvudiv is not bvmul's
	// inverse. collect_block_operand never puts anything on the inverse
	// side of a bf_mul run in the first place (bf_div is always opaque,
	// never joins a run -- see simplify_block_root), so this is normally
	// a no-op; kept as an explicit guard rather than an assumed invariant.
	if (operation != tau::bf_add && !inverses.empty()) return r.with_value(nullptr);

	// Cancelling a common operand (a + b - b = a) is only sound for
	// bf_add: bitvector division truncates, so a * b / b == a does not
	// hold in general. invs is structurally always empty for bf_mul
	// (division never folds into a block), so this is a no-op there anyway.
	trefs args = arguments;
	trefs invs = inverses;
	if (operation == tau::bf_add) {
		for (const tref& arg : arguments) {
			auto it = std::find_if(invs.begin(), invs.end(),
				[&arg](tref x) { return tau::subtree_equals(x, arg); });
			if (it != invs.end()) {
				invs.erase(it);
				args.erase(std::find(args.begin(), args.end(), arg));
			}
		}
	}

	if (invs.empty()) {
		auto [vars, ctes] = build_simplification<node>(args, operation, type);
		// bare, like every other return here: `identity_of` is bf-wrapped
		// (it goes through `_0`/`_1`), and returning it directly would nest
		// the replacement in a second bf layer
		if (!vars && !ctes) return r.with_value(_0_trimmed<node>(type));
		if (!vars) return r.with_value(ctes);
		if (!ctes) return r.with_value(vars);
		return r.with_value(tau::get_bare(operation, { tau::finish_bf(vars), tau::finish_bf(ctes) }));
	}

	// Everything below is additive-only: a multiplicative block with a
	// non-empty inverse side already returned nullptr above, so `_0(type)`
	// is the additive identity here and never a bogus multiplicative one.
	if (args.empty()) {
		auto [vars, ctes] = build_simplification<node>(invs, operation, type);
		// bare, like every other return here: `identity_of` is bf-wrapped
		// (it goes through `_0`/`_1`), and returning it directly would nest
		// the replacement in a second bf layer
		if (!vars && !ctes) return r.with_value(_0_trimmed<node>(type));
		TAU_TRY(tref id, identity_of<node>(operation, type));
		TAU_TRY(auto inverse, inverse_of<node>(operation));
		if (!vars) return r.with_value(tau::get_bare(inverse, id,
			tau::finish_bf(ctes)));
		if (!ctes) return r.with_value(tau::get_bare(inverse, id,
			tau::finish_bf(vars)));
		return r.with_value(tau::get_bare(inverse,
			id,
			tau::finish_bf(
				tau::get_bare(operation, { tau::finish_bf(vars), tau::finish_bf(ctes) }))));
	}

	auto [invs_vars, invs_ctes] = build_simplification<node>(invs, operation, type);
	auto [args_vars, args_ctes] = build_simplification<node>(args, operation, type);

	TAU_TRY(tref vars, combine_diff<node>(operation, type, args_vars, invs_vars));
	TAU_TRY(tref ctes, combine_diff<node>(operation, type, args_ctes, invs_ctes));
	// bare, like every other return here: see the notes above.
	if (!vars && !ctes) return r.with_value(_0_trimmed<node>(type));
	if (!vars) return r.with_value(ctes);
	if (!ctes) return r.with_value(vars);
	return r.with_value(tau::get_bare(operation, { tau::finish_bf(vars), tau::finish_bf(ctes) }));
}

// Forward declaration: simplify_block_root and collect_block_operand are
// mutually recursive (a block operand that isn't part of the current
// associative run is simplified as its own independent subtree, which may
// itself be -- or contain -- a block).
template<NodeType node>
result<std::pair<trefs, trefs>> collect_block_operand(tref n, size_t operation, subtree_map<node, tref>& changes);

/**
 * @internal
 * @brief Recursive core of `simplify_blocks`: if @p n is a `+`/`-`/`*`
 * block root, folds its associative run via `collect_block_operand` and
 * `build_simplification`, recording the replacement in @p changes;
 * otherwise it recurses into each child as an independent block.
 *
 * `/` is deliberately opaque, like `&`/`<<`/etc: bitvector division
 * truncates, so it is neither invertible into a `*` run (`X / (A/B)` is
 * not `X * B / A`) nor safely reorderable with `*`. Folding stops at a
 * `/` node and resumes independently inside its operands.
 *
 * Each call owns its own local state; nothing is shared across sibling
 * subtrees.
 * @tparam node Tree node type.
 * @param n Bare (already `trim`med) subtree to process.
 * @param changes Rewrite map from block-top node to folded replacement,
 * accumulated across the whole recursion.
 * @return true, or an error on a null subtree or a malformed block.
 *
 * @par Example
 * @code{.cpp}
 * // {1}:bv[8] + X:bv[8] + {2}:bv[8]: one additive block, folds to X + {3}
 * // (see src/boolean_algebras/bv/tests/test_integration-heuristics-bv_ba_custom_simplification.cpp).
 * auto pbf = parse_bf();
 * tref src = tau::get("{1}:bv[8] + X:bv[8] + {2}:bv[8]", pbf);
 * auto changes = simplify_blocks<node_t>(src);
 * tref simplified = rewriter::replace<node_t>(src, changes);
 * // tau::get(simplified) == tau::get(tau::get("X:bv[8] + {3}:bv[8]", pbf))
 * @endcode
 * @endinternal
 */
template<NodeType node>
result<bool> simplify_block_root(tref n, subtree_map<node, tref>& changes) {
	using tau = tree<node>;
	result<bool> r;

	if (!n) {
		DBG(assert(false && "simplify_block_root: null subtree");)
		return r.with_error(code::internal_error,
			"simplify_block_root: null subtree");
	}

	auto nt = tau::get(n).get_type();
	if (nt == tau::bf_add || nt == tau::bf_sub || nt == tau::bf_mul) {
		auto inverse = (nt == tau::bf_sub);
		auto operation = nt;
		if (inverse) { TAU_TRY(operation, inverse_of<node>(nt)); }
		auto type = tau::get(n).get_ba_type();
		TAU_TRY(auto operands, collect_block_operand<node>(n, operation, changes));
		auto& [args, invs] = operands;

		// A binary block operator always contributes at least two leaves
		// to its own run, so this is structurally unreachable; kept as a
		// documented, checked invariant rather than trusted silently.
		DBG(assert((!args.empty() || !invs.empty())
			&& "simplify_block_root: block collected no operands");)
		if (args.empty() && invs.empty()) {
			return r.with_error(code::internal_error,
				"simplify_block_root: block collected no operands",
				{{label::name, node::name(nt)}});
		}

		TAU_TRY(changes[n], build_simplification<node>(args, invs, operation, type));
		// A `bf` node above the block runs its hook over the
		// replacement when the rewriter rebuilds it; an operator above
		// the block does not.
		if (!tree_wrappers() && changes[n])
			changes[n] = tau::finish_bf(changes[n]);
		return r.with_value(true);
	}

	for (tref c : tau::get(n).children()) {
		TAU_TRY([[maybe_unused]] bool ok, simplify_block_root<node>(c, changes));
	}
	return r.with_value(true);
}

/**
 * @internal
 * @brief Contributes @p n to the associative run being collected for
 * @p operation. If @p n is a same-family `+`/`-` node, splits it into its
 * two operands and recurses, applying @p operation's inverse swap to the
 * second operand's (args, invs) when @p n itself is the inverse form (e.g.
 * `-` inside a `+` run). Anything else -- a leaf, a different-family block
 * (e.g. `*` nested in a `+` run), `/` (always opaque, never part of a run --
 * see `simplify_block_root`), or a non-block operator -- does not belong to
 * this run: it is simplified independently via `simplify_block_root` and
 * contributed as exactly one opaque operand, the same as a leaf.
 * @tparam node Tree node type.
 * @param n Bare subtree to fold into the run.
 * @param operation The run's associative operator (`bf_add` or `bf_mul`).
 * @param changes Rewrite map, forwarded to any nested block this discovers.
 * @return `(args, invs)`: @p n's operands on the "direct" and "inverse" side.
 *
 * @par Example
 * `a - (b - c)`: recursing into `(b - c)` gives `(args=[b], invs=[c])`;
 * the outer `-` swaps that to `(args=[c], invs=[b])` before merging with
 * `a`, giving `(args=[a, c], invs=[b])`, i.e. `(a + c) - b`.
 * @endinternal
 */
template<NodeType node>
result<std::pair<trefs, trefs>> collect_block_operand(tref n, size_t operation, subtree_map<node, tref>& changes) {
	using tau = tree<node>;
	result<std::pair<trefs, trefs>> r;

	if (!n) {
		DBG(assert(false && "collect_block_operand: null subtree");)
		return r.with_error(code::internal_error,
			"collect_block_operand: null subtree");
	}

	auto nt = tau::get(n).get_type();
	if (nt == tau::bf_add || nt == tau::bf_sub || nt == tau::bf_mul) {
		auto inverse = (nt == tau::bf_sub);
		auto nt_op = nt;
		if (inverse) { TAU_TRY(nt_op, inverse_of<node>(nt)); }
		if (nt_op == operation) {
			DBG(assert(tau::get(n).children_size() == 2
				&& "collect_block_operand: block operator is not binary");)
			auto left  = tau::op(tau::get(n).child(0));
			auto right = tau::op(tau::get(n).child(1));
			TAU_TRY(auto left_operands, collect_block_operand<node>(left, operation, changes));
			TAU_TRY(auto right_operands, collect_block_operand<node>(right, operation, changes));
			auto& [args, invs] = left_operands;
			auto& [rargs, rinvs] = right_operands;
			if (inverse) std::swap(rargs, rinvs);
			args.insert(args.end(), rargs.begin(), rargs.end());
			invs.insert(invs.end(), rinvs.begin(), rinvs.end());
			return r.with_value(std::pair<trefs, trefs>{ std::move(args), std::move(invs) });
		}
	}

	// Not part of this run: simplify independently (may register nested
	// block replacements in `changes`) and contribute the original
	// subtree as one opaque operand. The actual substitution is applied
	// by the caller's rewriter::replace, possibly needing another
	// fixpoint round to fully flatten, like constant folding.
	TAU_TRY([[maybe_unused]] bool ok, simplify_block_root<node>(n, changes));
	return r.with_value(std::pair<trefs, trefs>{ trefs{n}, trefs{} });
}

/**
 * @internal
 * @brief Scans @p n for maximal `+`/`-`/`*` associative blocks and
 * folds each one's variable and constant operands together.
 *
 * Any operator that is not `bf_add`/`bf_sub`/`bf_mul` -- `/` (bitvector
 * division truncates, so it is neither invertible into a `*` run nor
 * safely reorderable with `*`; see `simplify_block_root`), `&`, `|`, `^`,
 * `<<`, `>>`, `mod`, `cast`, `interval`, ... -- terminates a block above
 * it and is recursed into as fresh, independent blocks.
 * Repeatedly re-run by `bv_ba_custom_simplification` until a fixpoint.
 * @tparam node Tree node type.
 * @param n Term to scan for foldable blocks.
 * @return Rewrite map from original block-top node to its folded replacement.
 * @endinternal
 */
template<NodeType node>
result<subtree_map<node, tref>> simplify_blocks(const tref& n) {
	result<subtree_map<node, tref>> r;
	subtree_map<node, tref> changes;
	TAU_TRY([[maybe_unused]] bool ok, simplify_block_root<node>(n, changes));
	return r.with_value(std::move(changes));
}

/** @internal @copydoc bv_ba_custom_simplification @endinternal */
template<NodeType node>
result<tref> bv_ba_custom_simplification(const tref term) {
	// Loop simplify_blocks to a fixpoint. A visited set stops an
	// oscillating cycle, and the global max_simplify_rounds (0 = unlimited)
	// an ever-growing rewrite; hitting the cap is a warning that keeps the
	// partial simplification as the value.
	tref current = term;
	std::unordered_set<tref> visited{current};
	size_t round = 0;
	result<tref> r;
	LOG_TRACE << "bv_ba_custom_simplification/term: " << LOG_FM(term);
	for (; !max_simplify_rounds || round < max_simplify_rounds; ++round) {
		TAU_TRY(auto changes, simplify_blocks<node>(current));
		tref next = rewriter::replace<node>(current, changes);
		if (next == current) {
			LOG_DEBUG << "No block left to fold, fixed point reached at round "
				<< LOG_VAL(round);
			break;
		}
		if (visited.contains(next)) {
			LOG_DEBUG << "Folding cycles back to an earlier term at round "
				<< LOG_VAL(round) << ", stopped at: " << LOG_FM(next);
			current = next;
			break;
		}
		LOG_DEBUG << "Blocks of +, - and * folded: " << LOG_FM(next);
		visited.insert(next);
		current = next;
	}
	if (max_simplify_rounds && round == max_simplify_rounds)
		r.warning("bv_ba_custom_simplification: exceeded max-simplify-rounds "
			"without reaching a fixpoint or cycle, returning the partial "
			"simplification",
			{{ label::limit, max_simplify_rounds }});

	LOG_TRACE << "bv_ba_custom_simplification/current: " << LOG_FM(current);
	return r.with_value(current);
}

} // namespace idni::tau_lang