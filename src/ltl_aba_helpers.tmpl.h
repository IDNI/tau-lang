// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// ltl_aba_helpers.tmpl.h - Helpers, formula analysis, skeleton, io classification

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "ltl_aba"

namespace idni::tau_lang {

// ── helpers ───────────────────────────────────────────────────────────────────

// The text @p x read @p n steps later: @p n nested operators @p op, each
// with its parenthesis (`X(X(x))`), built in one piece. Wrapping the text
// once per step copies all of it each time, which is quadratic in a delay.
inline std::string nested_next(std::string_view x, int_t n,
	std::string_view op = "X(")
{
	std::string s;
	if (n > 0) s.reserve(static_cast<size_t>(n) * (op.size() + 1) + x.size());
	for (int_t i = 0; i < n; ++i) s += op;
	s += x;
	if (n > 0) s.append(static_cast<size_t>(n), ')');
	return s;
}

// Operators the safety pipeline cannot decide satisfiability for.
inline bool sat_needs_ltl_pipeline(size_t nt) {
	return nt == tau_parser::wff_until || nt == tau_parser::wff_release
	    || nt == tau_parser::wff_weak_until || nt == tau_parser::wff_since
	    || nt == tau_parser::wff_trigger;
}

// Operators whose realizability needs the game. The safety pipeline
// answers satisfiability, and that is a different question once the
// environment can control an eventuality.
inline bool realizability_needs_game(size_t nt) {
	return nt == tau_parser::wff_sometimes || sat_needs_ltl_pipeline(nt);
}

// True if `n` is one of the ABA comparison predicates (bf_eq, bf_neq, …)
template <NodeType node>
static bool is_aba_comparison(tref n) {
	return is_atomic_fm<node>(n)
		|| tree<node>::get(n).child_is(node::type::bf_interval);
}

// Whether a node of `fm` meets `pred`, memoised per formula through
// cached. The closure type of `pred` names the cache, so each predicate
// keeps its own.
template <NodeType node, typename Pred>
static bool cached_find_top(tref fm, const Pred& pred) {
	static_assert(std::is_class_v<Pred>,
		"a closure type names the cache of its predicate");
	return cached<node, bool>(fm, [&] {
		return tree<node>::get(fm).find_top(pred) != nullptr; });
}

// True if the formula subtree has at least one io_var node.
template <NodeType node>
static bool has_io_var(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top(is<node, tau::io_var>) != nullptr;
}

// Whether @p n reads an uninterpreted constant. A constant is a symbol of
// the signature with one value for the whole question (README "Variables
// and uninterpreted constants"): every route keeps it in the formula as a
// free symbol, chosen once, before step 0.
template <NodeType node>
static bool reads_constant(tref n) {
	return tree<node>::get(n).find_top(is_uconst<node>) != nullptr;
}

// Whether a `{ }` block that @p n holds reads an uninterpreted constant, at
// any depth of nested blocks (`o1[t]:tau & { G(i1[t]:sbf & <:c>:sbf = 0)
// }:tau != 0`). A block is one node of the tree, so reads_constant does not
// see the constants it reads, and a closure over the variables of @p n does
// not bind them.
template <NodeType node>
static bool reads_constant_in_block(tref n) {
	using tau = tree<node>;
	for (tref c : tau::get(n).select_all([](tref m) {
		return tau::get(m).is_ba_constant(); }))
	{
		const auto& tc = tau::get(c);
		// a constant not parsed yet has no value to unpack
		if (!is_spec_type<node>(tc.get_ba_type())
			|| tc.get_ba_constant_id() == 0) continue;
		if (tref m = node::ba::unpack_tau_ba(tc.get_ba_constant()))
			if (reads_constant<node>(m)
				|| reads_constant_in_block<node>(m)) return true;
	}
	return false;
}

// A comparison that reads constants and no stream, such as `<:c> = 0`: a
// proposition of the skeleton like a comparison over streams, whose truth
// value is the same at every step (rigid).
template <NodeType node>
static bool is_constant_comparison(tref n) {
	return is_aba_comparison<node>(n) && !has_io_var<node>(n)
		&& reads_constant<node>(n);
}

// A formula that reads constants and no stream: a comparison of constants,
// or a residue the normalizer keeps over them (`ex x x * x = <:c>`). Like
// a comparison of constants it has one truth value for the whole play, a
// rigid proposition of the skeleton that the system chooses with the
// constants.
template <NodeType node>
static bool is_constant_proposition(tref n) {
	return !has_io_var<node>(n) && reads_constant<node>(n);
}

// True if the formula contains any past-LTL operator (S or T).
template <NodeType node>
static bool has_past_operators(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).find_top([](tref n) {
		const auto& t = tree<node>::get(n);
		if (!t.has_child()) return false;
		auto nt = t[0].value.nt;
		return nt == tau::wff_since || nt == tau::wff_trigger;
	}) != nullptr;
}

// True when an always body contains another always or a sometimes. The
// parser already splits the only harmless nestings, G(A && G B) into
// G A && G B and G(G B) into G B (unnest_nested_always, run from
// tau_tree_from_parser and api::infer), so a nested always that is still
// present here is either a genuine LTL nesting -- under a disjunction, a
// negation or an implication, as in G(A || G B) or G(!(G B)) -- or a tree
// built after parsing. The safety pipeline's always_to_unbounded_continuation
// requires a single always with no temporal operator inside it and, fed such
// a shape, aborts (Devel) or loops (Release); the LTL(ABA) pipeline decides
// all of them. The check is polarity-agnostic on purpose: G(!(G B)) is
// G(F(!B)) once the negation is pushed, and the same holds under an
// implication.
template <NodeType node>
static bool always_body_nests(tref body) {
	using tau = tree<node>;
	return tau::get(body).find_top([](tref n) {
		return is_child<node>(n, tau::wff_always)
		    || is_child<node>(n, tau::wff_sometimes);
	}) != nullptr;
}

// ── sat_has_ltl_operators / realizability_has_game_operators ──────────────────

/** @internal @copydoc sat_has_ltl_operators @endinternal */
// True if the formula has an operator the safety pipeline cannot decide
// satisfiability for.
template <NodeType node>
bool sat_has_ltl_operators(tref fm) {
	using tau = tree<node>;
	if (has_program_set_stream<node>(fm)) return true;
	// over finite traces the system may end the trace at any step, which
	// only the game decides; read before the cache, which ltl-semantics
	// does not key
	if (ltl_finite_routing()
		&& tau::get(fm).find_top(is_child_temporal_quantifier<node>))
		return true;
	return cached_find_top<node>(fm, [](tref n) {
		const auto& t = tree<node>::get(n);
		if (!t.has_child()) return false;
		size_t nt = t[0].value.get_nt();
		if (sat_needs_ltl_pipeline(nt)) return true;
		// A nested sometimes, or an always with any temporal operator
		// inside its body, is beyond the safety pipeline's clause
		// simplifier. Route it like U, R, W, S and T.
		if (nt == tau::wff_always)
			return always_body_nests<node>(t[0].first());
		if (nt == tau::wff_sometimes)
			return t[0][0].find_top(
				is<node, tau::wff_sometimes>) != nullptr
			    || t[0][0].find_top(
				is<node, tau::wff_always>) != nullptr;
		return false;
	});
}

/** @internal @copydoc realizability_has_game_operators @endinternal */
// True if the formula has an operator whose realizability needs the game.
template <NodeType node>
bool realizability_has_game_operators(tref fm) {
	using tau = tree<node>;
	if (has_program_set_stream<node>(fm)) return true;
	// over finite traces the system may end the trace at any step, which
	// only the game decides; read before the cache, which ltl-semantics
	// does not key
	if (ltl_finite_routing()
		&& tau::get(fm).find_top(is_child_temporal_quantifier<node>))
		return true;
	return cached_find_top<node>(fm, [](tref n) {
		const auto& t = tree<node>::get(n);
		if (!t.has_child()) return false;
		auto nt = t[0].value.get_nt();
		if (realizability_needs_game(nt)) return true;
		return nt == tau::wff_always
		    && always_body_nests<node>(t[0].first());
	});
}

// ── propositions: atoms or data subformulas ──────────────────────────────────
//
// Under `ltl-propositions atoms` a proposition of the skeleton stands for one
// comparison over a stream. Under `subformulas` it stands for a data
// subformula: a largest subformula that reads a stream and holds no node the
// skeleton keeps (a temporal operator, a path quantifier, a semantic
// negation, a time constraint). The Boolean structure inside it is decided
// on the data, never by ltlsynt. Inside a temporal operator, the data
// operands of a conjunction or a disjunction join one subformula; outside
// every temporal operator they stay apart, because each top-level clause
// starts at its own lookback (ltl_skeleton_with_testers). Under `atoms`, a
// comparison over constants alone that normalization left standing joins
// the comparisons of its type beside it (streamless_operand_groups).

// The names the value of @p f depends on: its streams, its other free
// variables and its uninterpreted constants.
template <NodeType node>
static std::set<std::string> formula_value_names(tref f) {
	using tau = tree<node>;
	std::set<std::string> names;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
		names.insert("s:" + get_var_name<node>(v));
	for (tref v : tau::get(f).get_free_vars())
		if (!tau::get(v).child_is(tau::io_var))
			names.insert("v:" + tau::get(v).to_str());
	for (tref u : tau::get(f).select_all(is_uconst<node>))
		names.insert("c:" + tau::get(u).to_str());
	return names;
}

// The comparisons `ltl-propositions hybrid` takes out of the data
// subformulas that hold them, as the last extract_data_atoms of this thread
// found them: each is, or is the negation of, a comparison of another
// proposition. The skeleton walk that follows the extraction reads them too.
template <NodeType node>
inline thread_local subtree_set<node> shared_comparisons;

// Whether @p n is a comparison the hybrid propositions keep apart.
template <NodeType node>
static bool is_shared_comparison(tref n) {
	return !shared_comparisons<node>.empty() && is_aba_comparison<node>(n)
		&& shared_comparisons<node>.contains(n);
}

// A node the skeleton keeps.
template <NodeType node>
static bool is_skeleton_operator(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::constraint) || t.child_is(tau::constraint)
		|| is_child_temporal_quantifier<node>(n);
}

// Whether an io_var of @p n reads a fixed step. Such a comparison stays a
// proposition of its own: the step counter hoists or latches it
// (collect_hoist_conjuncts, apply_step_counter_encoding).
template <NodeType node>
static bool reads_fixed_step(tref n) {
	using tau = tree<node>;
	for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v)) return true;
	return false;
}

// Only the finite held-copy rewrite leaves forward reads for the skeleton.
// The delay belongs to the comparison that reads the last operand.
template <NodeType node>
static int_t observation_delay(tref n) {
	if (!ltl_finite_decision) return 0;
	return cached<node, int_t>(n, [&] { return max_forward_offset<node>(n); });
}

// Whether @p n reads one fixed step and nothing else: the step counter
// relativizes such a proposition whole, at the step it reads, where every
// value it reads is known.
template <NodeType node>
static bool reads_one_fixed_step(tref n) {
	using tau = tree<node>;
	std::optional<int_t> step;
	for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>)) {
		if (!is_io_initial<node>(v)) return false;
		const int_t j = get_io_time_point<node>(v);
		if (step && *step != j) return false;
		step = j;
	}
	return step.has_value();
}

// Whether @p n is a data quantifier over streams that is one proposition of
// the skeleton whole, with the quantifier kept inside: a step formula that
// the normalizer left quantified. Its comparisons read a bound variable, so
// they are no propositions apart; the data game decides the whole formula
// in the closed mode of its regions (closed_decision_type), which needs
// every stream and every variable of it of the types of one algebra that
// decides closed formulas over them (bv, over any of its widths). Over any
// other type the quantifier stays no proposition, and the skeleton refuses
// it. A body holding a node the skeleton keeps, a call, a fixed step or a
// read the finite held copy delays is no step formula.
template <NodeType node>
static bool is_closed_quantified_proposition(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!is_child_quantifier<node>(n) || !has_io_var<node>(n)
		|| reads_constant<node>(n) || reads_fixed_step<node>(n)
		|| observation_delay<node>(n) != 0) return false;
	if (t.find_top([](tref m) {
		const auto& x = tau::get(m);
		return is_skeleton_operator<node>(m) || x.child_is(tau::wff_ref)
			|| x.child_is(tau::wff_semantic_neg)
			|| x.child_is(tau::wff_A) || x.child_is(tau::wff_E);
	})) return false;
	std::optional<size_t> tid, algebra;
	bool several = false;
	// not the time variable in a stream's offset, which has no owner
	for (tref v : t.select_top(is<node, tau::variable>)) {
		const size_t type = find_ba_type<node>(v);
		const auto o = pack_owner_index<node>(type);
		if (!o || (algebra && *algebra != *o)) return false;
		if (!tid) tid = type, algebra = o;
		else if (type != *tid) several = true;
	}
	if (!tid || !pack_type_decides_closed<node>(*tid)) return false;
	return !several || pack_type_decides_closed_across_types<node>(*tid);
}

// Whether @p n is one proposition of the skeleton. A quantifier and a
// definition call keep their comparisons apart: the data game encodes
// streams, not bound variables, and a call is no formula yet. A quantifier
// is one proposition whole where the data game decides it closed
// (is_closed_quantified_proposition). A negation
// stays in the skeleton, so `δ` and `!δ` are one proposition. A subformula
// reading one fixed step only is one (reads_one_fixed_step); one reading
// any other fixed step is not. Nor is one that holds a comparison the hybrid
// propositions keep apart (shared_comparisons): that comparison is a
// proposition of its own, and the operands next to it that hold none join
// one group as before (data_operand_group).
template <NodeType node>
static bool is_data_proposition(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.has_child() && is_constant_comparison<node>(n)) return true;
	if (!t.has_child() || !has_io_var<node>(n)) return false;
	if (is_aba_comparison<node>(n)) return true;
	if (is_closed_quantified_proposition<node>(n)) return true;
	if (!ltl_subformula_propositions() || !t.is(tau::wff)
		|| t.child_is(tau::wff_neg) || t.child_is(tau::wff_parenthesis))
			return false;
	if (!shared_comparisons<node>.empty()
		&& t.find_top(is_shared_comparison<node>)) return false;
	return !t.find_top([](tref m) {
		const auto& x = tau::get(m);
		return is_skeleton_operator<node>(m) || x.child_is(tau::wff_ex)
			|| x.child_is(tau::wff_all) || x.child_is(tau::wff_ref);
	}) && observation_delay<node>(n) == 0
		&& (!reads_fixed_step<node>(n) || reads_one_fixed_step<node>(n))
		// over finite traces a fixed step past 0 may be missing, which
		// each comparison reads on its own (a negation of one is true)
		&& !(ltl_finite_decision && reads_outside_trace<node>(n));
}

// Whether the operand @p n of a conjunction or a disjunction joins the data
// operands of its parent: a proposition reading no fixed step, or a
// subformula that reads no stream and holds no node the skeleton keeps. A
// comparison reading a fixed step stays apart, since the step counter may
// erase it (collect_hoist_conjuncts) or latch it, and the group must not
// change then. A quantified proposition stays one of its own: joined with
// other operands it would hold a quantifier, which no group may. So does a
// comparison the hybrid propositions keep apart.
template <NodeType node>
static bool is_data_operand(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.child_is(tau::wff_neg) || t.child_is(tau::wff_parenthesis))
		return is_data_operand<node>(t[0].first());
	return (is_data_proposition<node>(n) && !reads_fixed_step<node>(n)
			&& observation_delay<node>(n) == 0
			&& !is_closed_quantified_proposition<node>(n)
			&& !is_shared_comparison<node>(n))
		|| (!has_io_var<node>(n) && !t.find_top(is_skeleton_operator<node>));
}

// The operands of the conjunction or the disjunction @p n, through nested
// nodes of the same operator: the parser nests `a || b || F(c)` as
// `a || (b || F(c))`, and the group must not depend on that nesting.
template <NodeType node>
static trefs same_operator_operands(tref n) {
	using tau = tree<node>;
	const size_t nt = tau::get(n)[0].value.get_nt();
	trefs out;
	auto add = [&](auto& self, tref x) -> void {
		const auto& t = tau::get(x);
		tref y = t.child_is(tau::wff_parenthesis) ? t[0].first() : x;
		if (tau::get(y).child_is(nt)) {
			const auto& op = tau::get(y)[0];
			for (size_t i = 0; i < op.children_size(); ++i)
				self(self, op.child(i));
		} else out.push_back(x);
	};
	const auto& op = tau::get(n)[0];
	for (size_t i = 0; i < op.children_size(); ++i) add(add, op.child(i));
	return out;
}

// The operands @p ops of the conjunction or the disjunction @p n joined into
// one formula. It is built as written: the hooks would simplify it, and the
// extraction and the skeleton walker must build the very same tree.
template <NodeType node>
static tref join_operands(tref n, const trefs& ops) {
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false);
	const bool conj = tau::get(n).child_is(tau::wff_and);
	tref g = ops[0];
	for (size_t i = 1; i < ops.size(); ++i)
		g = conj ? tau::build_wff_and(g, ops[i])
			: tau::build_wff_or(g, ops[i]);
	return g;
}

// The data operands of the conjunction or the disjunction @p n joined into
// one proposition, or nullptr when @p n has fewer than two of them, none
// reading a stream, or no other operand (@p n is then a proposition, or
// none, of its own). The skeleton walker and the extraction both ask this,
// so they agree on the tree.
template <NodeType node>
static tref data_operand_group(tref n) {
	using tau = tree<node>;
	if (!ltl_subformula_propositions()) return nullptr;
	const auto& t = tau::get(n);
	const bool conj = t.child_is(tau::wff_and);
	if (!conj && !t.child_is(tau::wff_or)) return nullptr;
	trefs data;
	bool reads_stream = false, other = false;
	for (tref c : same_operator_operands<node>(n)) {
		if (!is_data_operand<node>(c)) { other = true; continue; }
		data.push_back(c);
		reads_stream = reads_stream || has_io_var<node>(c);
	}
	if (!other || !reads_stream || data.size() < 2) return nullptr;
	tref g = join_operands<node>(n, data);
	return is_data_proposition<node>(g) ? g : nullptr;
}

// Whether the operand @p n of a conjunction or a disjunction reads no stream
// but holds a comparison: a comparison over constants alone that
// normalization left standing, because it is true or false depending on
// where a named endpoint lies (`{0}:qlt ^ {b}:qlt != 0`). An operand holding
// a quantifier, a definition call or a node the skeleton keeps is not one,
// as no proposition holds them (is_data_proposition).
template <NodeType node>
static bool is_streamless_operand(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.has_child() && !has_io_var<node>(n)
		&& t.find_top([](tref m) { return is_aba_comparison<node>(m); })
		&& !t.find_top([](tref m) {
			const auto& x = tau::get(m);
			return is_skeleton_operator<node>(m) || x.child_is(tau::wff_ex)
				|| x.child_is(tau::wff_all) || x.child_is(tau::wff_ref);
		});
}

// Under `ltl-propositions atoms`, the operands of the conjunction or the
// disjunction @p n that read no stream (is_streamless_operand), each with
// the data operands of its type that read streams: one group per type, in
// the order the operands come, each to be joined into one proposition.
// Alone, such an operand is no proposition, and the skeleton cannot decide
// it. Joined, the data oracle reads it with the comparisons beside it, as
// under `subformulas`. A group holds one type, as every proposition of
// `atoms` does (independence_classes). A type with no operand reading a
// stream gets no group.
template <NodeType node>
static std::vector<trefs> streamless_operand_groups(tref n) {
	using tau = tree<node>;
	std::vector<trefs> groups;
	const auto& t = tau::get(n);
	if (ltl_subformula_propositions()
		|| (!t.child_is(tau::wff_and) && !t.child_is(tau::wff_or)))
			return groups;
	const trefs ops = same_operator_operands<node>(n);
	std::vector<size_t> types;
	for (tref c : ops)
		if (is_streamless_operand<node>(c)) {
			const size_t type = find_ba_type<node>(c);
			if (std::ranges::find(types, type) == types.end())
				types.push_back(type);
		}
	for (size_t type : types) {
		trefs group;
		bool reads_stream = false;
		for (tref c : ops) {
			const bool joins = has_io_var<node>(c)
				? is_data_operand<node>(c)
				: is_streamless_operand<node>(c);
			if (!joins || find_ba_type<node>(c) != type) continue;
			group.push_back(c);
			reads_stream = reads_stream || has_io_var<node>(c);
		}
		if (reads_stream) groups.push_back(std::move(group));
	}
	return groups;
}

// ── extract_data_atoms ────────────────────────────────────────────────────────

// Records @p n as a proposition unless an equal one is recorded.
template <NodeType node>
static void record_proposition(tref n,
	std::vector<std::pair<tref, std::string>>& atoms)
{
	for (auto& [existing, _] : atoms)
		if (tree<node>::subtree_equals(existing, n)) return;
	atoms.emplace_back(n, "p" + std::to_string(atoms.size()));
}

// Recursive helper: walk the AST and record each proposition
// (is_data_proposition), whether or not it is inside a temporal operator,
// so the atoms the S/T compile-away pass puts at the top level of the
// conjunction reach the skeleton too. Inside a temporal operator the data
// operands of a conjunction or a disjunction join one proposition
// (data_operand_group), as the skeleton walker reads them.
template <NodeType node>
static void collect_atoms(
    tref n,
    std::vector<std::pair<tref, std::string>>& atoms,
    bool inside_temporal)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!t.has_child()) return; // terminal node

	// All tref-level nodes are wff wrappers: t[0] is the actual operator.
	const auto& op = t[0];

	// If this is a temporal operator, mark children as "inside temporal".
	if (is_child_temporal_quantifier<node>(n)) {
		for (size_t i = 0; i < op.children_size(); ++i)
			collect_atoms<node>(op.child(i), atoms, true);
		return;
	}

	// Outside every temporal operator a conjunction or a disjunction is
	// split into its clauses, as ltl_skeleton_with_testers splits it: each
	// clause starts at its own lookback.
	const bool clause_split = !inside_temporal
		&& (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)
			|| t.child_is(tau::wff_parenthesis));
	if (!clause_split && is_data_proposition<node>(n)) {
		record_proposition<node>(n, atoms);
		return;
	}

	if (inside_temporal) if (tref g = data_operand_group<node>(n)) {
		record_proposition<node>(g, atoms);
		for (tref c : same_operator_operands<node>(n))
			if (!is_data_operand<node>(c))
				collect_atoms<node>(c, atoms, true);
		return;
	}
	if (inside_temporal) if (auto groups = streamless_operand_groups<node>(n);
		!groups.empty())
	{
		trefs joined;
		for (const trefs& g : groups) {
			record_proposition<node>(join_operands<node>(n, g), atoms);
			joined.insert(joined.end(), g.begin(), g.end());
		}
		for (tref c : same_operator_operands<node>(n))
			if (std::ranges::find(joined, c) == joined.end())
				collect_atoms<node>(c, atoms, true);
		return;
	}

	// Otherwise recurse: walk operator's children.
	for (size_t i = 0; i < op.children_size(); ++i)
		collect_atoms<node>(op.child(i), atoms, inside_temporal);
}

// Defined in ltl_aba_normalization.tmpl.h.
template <NodeType node>
static result<std::optional<bool>> aba_existential_feasibility(tref fm);

// The operand of the equation or disequation @p c that holds a variable or a
// stream when the other operand holds neither, else nullptr. The comparison
// may be spelled with the complement, as the normalizer keeps a bv[1]
// `x = 1`: `x' = 0`.
template <NodeType node>
static tref ground_comparison_term(tref c) {
	using tau = tree<node>;
	const auto& x = tau::get(c)[0];
	if (x.value.nt != tau::bf_eq && x.value.nt != tau::bf_neq) return nullptr;
	if (x.children_size() != 2) return nullptr;
	auto ground = [](tref t) {
		return !tau::get(t).find_top(is<node, tau::io_var>)
			&& !tau::get(t).find_top(is<node, tau::variable>);
	};
	const tref l = x.child(0), rr = x.child(1);
	if (ground(rr) && !ground(l)) return l;
	if (ground(l) && !ground(rr)) return rr;
	return nullptr;
}

// Whether @p a and @p b are comparisons ground_comparisons_overlap asks the
// algebra about: each an equation or disequation of a term against a ground
// term, the two terms over the same streams.
template <NodeType node>
static bool ground_comparisons_comparable(tref a, tref b) {
	using tau = tree<node>;
	const tref s = ground_comparison_term<node>(a);
	if (!s) return false;
	const tref t = ground_comparison_term<node>(b);
	if (!t) return false;
	// the streams each term reads, compared as sets: `x` and `x'` read one
	auto streams = [](tref x) {
		trefs v = tau::get(x).select_top(is_child<node, tau::io_var>);
		std::ranges::sort(v, tau::subtree_less);
		return v;
	};
	if (!tau::subtree_equals(s, t)) {
		const trefs vs = streams(s), vt = streams(t);
		if (vs.empty() || vs.size() != vt.size()) return false;
		for (size_t i = 0; i < vs.size(); ++i)
			if (!tau::subtree_equals(vs[i], vt[i])) return false;
	}
	return true;
}

// Whether the equations or disequations @p a and @p b, each of a term
// against a ground term, the two terms over the same streams, are one
// comparison, or one the negation of the other, in their algebra: no data
// meets one without the other, or no data meets both and none meets
// neither. Over a type of two values, such as bv[1], `x = 0`, `x != 1`,
// `x = 1` and `x' = 0` are; over a larger one they are not. A question the
// algebra leaves open is no overlap, and marks no verdict.
template <NodeType node>
static bool ground_comparisons_overlap(tref a, tref b) {
	using tau = tree<node>;
	if (!ground_comparisons_comparable<node>(a, b)) return false;
	auto never = [](tref x, tref y) {
		const auto v = aba_existential_feasibility<node>(
			tau::build_wff_and(x, y));
		return v.has_value() && v.value().has_value() && !*v.value();
	};
	const tref na = tau::build_wff_neg(a), nb = tau::build_wff_neg(b);
	return (never(a, nb) && never(na, b)) || (never(a, b) && never(na, nb));
}

/** @internal @copydoc extract_data_atoms @endinternal */
// Every proposition (is_data_proposition), under a temporal operator or not.
template <NodeType node>
std::vector<std::pair<tref, std::string>> extract_data_atoms(tref fm) {
	std::vector<std::pair<tref, std::string>> atoms;
	shared_comparisons<node>.clear();
	collect_atoms<node>(fm, atoms, false);
	if (!ltl_hybrid_propositions()) return atoms;
	using tau = tree<node>;
	// a quantified proposition is never split, and its comparisons, which
	// read its bound variable, split no other one
	auto comparisons = [](tref f) -> trefs {
		if (is_closed_quantified_proposition<node>(f)) return trefs{};
		return tau::get(f).select_all([](tref x) {
			return is_aba_comparison<node>(x) && has_io_var<node>(x); });
	};
	// whether the comparisons @p a and @p b are one comparison or one the
	// negation of the other: equal operands under the same or a
	// complementary operator, or one term against ground terms its algebra
	// shows equal or complementary (`x = 0` and `x = 1` over bv[1]). The
	// algebra is asked once for a pair: every round asks the same pairs
	// again, and a hundred comparisons of one stream are thousands of them.
	std::map<std::pair<tref, tref>, bool> asked;
	auto overlap = [&asked](tref a, tref b) {
		if (tau::subtree_equals(a, b)) return true;
		const auto& x = tau::get(a)[0];
		const auto& y = tau::get(b)[0];
		if (x.children_size() != 2 || y.children_size() != 2) return false;
		static const std::pair<size_t, size_t> pairs[] = {
			{ tau::bf_eq, tau::bf_neq }, { tau::bf_lt, tau::bf_nlt },
			{ tau::bf_lteq, tau::bf_nlteq }, { tau::bf_gt, tau::bf_ngt },
			{ tau::bf_gteq, tau::bf_ngteq } };
		const size_t nx = x.value.nt, ny = y.value.nt;
		bool complementary = false;
		for (auto [p, q] : pairs)
			if ((nx == p && ny == q) || (nx == q && ny == p))
				complementary = true;
		if (complementary && tau::subtree_equals(x.child(0), y.child(0))
			&& tau::subtree_equals(x.child(1), y.child(1))) return true;
		if (!ground_comparisons_comparable<node>(a, b)) return false;
		tref ka = tau::trim_right_sibling(a), kb = tau::trim_right_sibling(b);
		if (std::less<tref>()(kb, ka)) std::swap(ka, kb);
		const std::pair<tref, tref> key{ ka, kb };
		if (auto it = asked.find(key); it != asked.end()) return it->second;
		return asked[key] = ground_comparisons_overlap<node>(a, b);
	};
	// Each round takes out the comparisons of a data subformula that are,
	// or whose negations are, comparisons of another proposition: the
	// skeleton would lose what ties them, which the consistency constraints
	// then rebuild at a higher cost. Only they leave the subformula: the
	// operands that hold none stay one proposition, so one stream shared
	// with a goal does not turn a disjunction of a hundred comparisons into
	// a hundred propositions. A round adds only comparisons the
	// propositions held, so the rounds end.
	for (bool grew = true; grew; ) {
		grew = false;
		std::vector<trefs> cmps;
		for (const auto& [a, _] : atoms) cmps.push_back(comparisons(a));
		for (size_t i = 0; i < atoms.size(); ++i) {
			if (is_aba_comparison<node>(atoms[i].first)) continue;
			for (tref c : cmps[i]) {
				if (shared_comparisons<node>.contains(c)) continue;
				bool shared = false;
				for (size_t j = 0; j < atoms.size() && !shared; ++j)
					if (j != i) for (tref d : cmps[j])
						if (overlap(c, d)) { shared = true; break; }
				if (!shared) continue;
				LOG_DEBUG << "Comparison taken out of a data subformula, "
					"it belongs to another proposition: " << LOG_FM(c);
				shared_comparisons<node>.insert(c);
				grew = true;
			}
		}
		if (grew) {
			atoms.clear();
			collect_atoms<node>(fm, atoms, false);
		}
	}
	return atoms;
}

// ── ltl_skeleton ──────────────────────────────────────────────────────────────

// Find the proposition name for a given formula node, or "" if not a data atom.
template <NodeType node>
static std::string find_prop(
    tref n,
    const std::vector<std::pair<tref, std::string>>& atoms)
{
	using tau = tree<node>;
	for (auto& [f, name] : atoms)
		if (tau::subtree_equals(f, n)) return name;
	return "";
}

// True iff every io_var of `atom` sits at a constant absolute time position
// (as opposed to a relative index like o[t] or o[t-1]).
template <NodeType node>
static bool atom_is_positional(tref atom) {
	using tau = tree<node>;
	auto io_vars = tau::get(atom).select_top(is_child<node, tau::io_var>);
	if (io_vars.empty()) return false;
	for (tref v : io_vars) if (!is_io_initial<node>(v)) return false;
	return true;
}

// Highest absolute position among a positional atom's io_vars.
template <NodeType node>
static int_t atom_max_position(tref atom) {
	using tau = tree<node>;
	auto io_vars = tau::get(atom).select_top(is_child<node, tau::io_var>);
	return get_max_initial<node>(io_vars);
}

// The set of io_var names referenced by a (non-positional) atom.
template <NodeType node>
static std::set<std::string> atom_io_var_names(tref atom) {
	using tau = tree<node>;
	auto io_vars = tau::get(atom).select_top(is_child<node, tau::io_var>);
	std::set<std::string> names;
	for (tref v : io_vars) names.insert(get_var_name<node>(v));
	return names;
}

// The relative-time shift shared by every io_var of `atom`, or nullopt when
// the atom has no io_var, has a positional (absolute) io_var, or mixes
// io_vars at different relative shifts (no single reference step to align).
template <NodeType node>
static std::optional<int_t> atom_uniform_shift(tref atom) {
	using tau = tree<node>;
	auto io_vars = tau::get(atom).select_top(is_child<node, tau::io_var>);
	std::optional<int_t> shift;
	for (tref v : io_vars) {
		if (is_io_initial<node>(v)) return std::nullopt;
		int_t s = get_io_var_shift<node>(v);
		if (!shift) shift = s;
		else if (*shift != s) return std::nullopt;
	}
	return shift;
}

// The deepest lookback anywhere in @p body, nested operators included:
// the steps before the first one the body can be read at, which sizes the
// window of the data game.
template <NodeType node>
static int_t body_max_shift(tref body) {
	using tau = tree<node>;
	auto io_vars = tau::get(body).select_top(is_child<node, tau::io_var>);
	return get_max_shift<node>(io_vars, false);
}

// A rule whose body reads a past that does not exist yet is inactive, so
// the guard depth is the deepest lookback anywhere in the body, nested
// operators included -- see step_guard_prop. A lag on a program-set stream
// does not count: the system chose that value before the step, so a clause
// `always i1[t] = w_ps0_d_i1[t-1]` starts at step 0 and reads the value
// chosen before it (is_program_set_stream).
template <NodeType node>
static int_t body_max_lookback(tref body) {
	using tau = tree<node>;
	trefs io_vars;
	for (tref v : tau::get(body).select_top(is_child<node, tau::io_var>))
		if (!is_program_set_stream(get_var_name<node>(v)))
			io_vars.push_back(v);
	return get_max_shift<node>(io_vars, false);
}

// `x[t-k] = x[t-k]` on a stream x of @p fm: the literal that starts an
// always body at step k. It is built without the hooks, which would fold
// it. nullptr when @p fm reads fixed steps only, or no stream whose lookback
// counts: a program-set stream (a frozen constant among them) is skipped
// by body_max_lookback and pin_written_warm_ups, so an anchor on it would
// start nothing (review of #281: with <:c> frozen into such a stream,
// `G (([t >= 1] || <:c>:sbf = i1[0]:sbf) && F (o1[t-1] = 1))` split under
// ltl-compositional gave F; T is right).
template <NodeType node>
static tref lookback_anchor(tref fm, int_t k) {
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false);
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(v)
			|| is_program_set_stream(get_var_name<node>(v))) continue;
		const size_t type = tau::get(v).get_ba_type();
		tref name = get_var_name_node<node>(v);
		tref x = tau::get(v).is_input_variable()
			? build_in_var_at_t_minus<node>(name, (size_t)k, type)
			: build_out_var_at_t_minus<node>(name, (size_t)k, type);
		return tau::build_bf_eq(x, x);
	}
	return nullptr;
}

// A literal reading lookback k has no value before step k: it is not
// enforced there where it must hold, and cannot witness there where it
// must be found (see skel_ctx). Each such k under a temporal operator gets
// a step guard.
template <NodeType node>
static std::set<int_t> collect_step_guards(tref fm) {
	using tau = tree<node>;
	std::set<int_t> ks;
	for (tref op : tau::get(fm).select_all(is_child_temporal_quantifier<node>))
		for (tref a : tau::get(op).select_all([](tref n) {
			return is_aba_comparison<node>(n) && has_io_var<node>(n); }))
			if (int_t k = body_max_lookback<node>(a); k > 0) ks.insert(k);
	return ks;
}

// Every step guard of `fm`: its lookbacks' and its time constraints'
// (defined with time_constraint_skeleton).
template <NodeType node>
static std::set<int_t> collect_all_step_guards(tref fm);

// Groups relative-time atoms by (io_var name set, BA type) -- the family a
// shift-chain constraint can relate. Positional atoms and atoms mixing
// io_vars at different shifts are excluded (see atom_uniform_shift).
// Each family's index list is in atoms' discovery order.
template <NodeType node>
static std::map<std::pair<std::set<std::string>, size_t>, std::vector<size_t>>
group_shift_families(const std::vector<std::pair<tref, std::string>>& atoms)
{
	std::map<std::pair<std::set<std::string>, size_t>, std::vector<size_t>> families;
	for (size_t i = 0; i < atoms.size(); ++i) {
		tref a = atoms[i].first;
		if (atom_is_positional<node>(a)) continue;
		auto shift = atom_uniform_shift<node>(a);
		if (!shift) continue;
		auto names = atom_io_var_names<node>(a);
		if (names.empty()) continue;
		families[{std::move(names), find_ba_type<node>(a)}].push_back(i);
	}
	return families;
}

// Splits `fm` into maximal top-level conjuncts, descending through wff_and
// and unconditionally through a wff_always's body -- G is transparent
// scaffolding here, not a temporal wrapper of its own, so leaf classification
// below does the real positional/relative split.
// A leaf conjunct whose atoms are all positional, with no F/U/R/W/S/T and
// no data quantifier in it, is hoisted; conjuncts without positional
// content are left untouched. A conjunct that cannot be hoisted (it mixes a
// positional atom with relative-time content, or holds a temporal operator
// or a node the guard has no text for) puts its
// positional atoms in @p latched, and so does a hoistable conjunct sharing
// one of them, since a hoisted conjunct's atoms leave the propositions:
// each gets a latch (apply_step_counter_encoding).
// Returns the conjuncts to hoist, in discovery order.
template <NodeType node>
static std::vector<tref> collect_hoist_conjuncts(
    tref fm,
    const std::vector<std::pair<tref, std::string>>& atoms,
    trefs& latched)
{
	using tau = tree<node>;
	latched.clear();
	bool any_positional = false;
	for (auto& [a, name] : atoms)
		if (atom_is_positional<node>(a)) { any_positional = true; break; }
	if (!any_positional) return {};

	auto is_atom = [&](tref n) {
		for (auto& [a, name] : atoms)
			if (tau::subtree_equals(a, n)) return true;
		return false;
	};
	// Whether the guard of a hoisted conjunct has text for @p n: the
	// nodes build_guard_skel (apply_step_counter_encoding) renders, which
	// refuses every other one.
	std::function<bool(tref)> guard_renders = [&](tref n) {
		if (is_atom(n)) return true;
		const auto& t = tau::get(n);
		if (!t.has_child()) return true;
		const auto& op = t[0];
		switch (op.value.nt) {
		case tau::wff_t:
		case tau::wff_f:
		case tau::constraint:
			return true;
		case tau::wff_neg:
		case tau::wff_and:
		case tau::wff_or:
		case tau::wff_xor:
		case tau::wff_imply:
		case tau::wff_equiv:
		case tau::wff_rimply:
		case tau::wff_conditional:
			for (size_t i = 0; i < op.children_size(); ++i)
				if (!guard_renders(op.child(i))) return false;
			return true;
		default:
			return false;
		}
	};
	// the leaf conjuncts holding a positional atom, each with its atoms and
	// whether it can be hoisted
	struct leaf { tref n; trefs positional; bool hoistable; };
	std::vector<leaf> leaves;
	std::function<void(tref)> walk = [&](tref n) {
		const auto& t = tau::get(n);
		// a conjunction that is one proposition is one leaf
		if (t.has_child() && !is_atom(n)) {
			const auto& op = t[0];
			if (op.value.nt == tau::wff_and) {
				walk(op.first());
				walk(op.second());
				return;
			}
			if (op.value.nt == tau::wff_always) {
				walk(op.first());
				return;
			}
		}
		leaf l{ n, {}, true };
		for (auto& [a, name] : atoms) {
			if (!contains<node>(n, a)) continue;
			if (atom_is_positional<node>(a)) l.positional.push_back(a);
			else l.hoistable = false;
			// The guard of a hoisted conjunct reads a fixed step past
			// the end of a finite trace weakly; a latch reads it as the
			// missing value it is (false).
			if (ltl_finite_decision && atom_is_positional<node>(a)
				&& atom_max_position<node>(a) > 0) l.hoistable = false;
		}
		if (l.positional.empty()) return;
		// the guard of a hoisted conjunct reads its Boolean shape at one
		// step, so a temporal operator anywhere in it latches instead
		if (t.find_top(is_child_temporal_quantifier<node>))
			l.hoistable = false;
		// and it has text only for atoms, Boolean connectives and time
		// constraints (build_guard_skel): any other node, such as a data
		// quantifier whose comparisons read a fixed step, latches, so
		// the skeleton walk meets it as it meets one anywhere else
		if (l.hoistable && !guard_renders(n)) l.hoistable = false;
		leaves.push_back(std::move(l));
	};
	walk(fm);
	auto is_latched = [&](tref a) {
		return std::any_of(latched.begin(), latched.end(),
			[&](tref b) { return tau::subtree_equals(a, b); });
	};
	for (bool grew = true; grew; ) {
		grew = false;
		for (auto& l : leaves) {
			if (l.hoistable && std::any_of(l.positional.begin(),
				l.positional.end(), is_latched)) l.hoistable = false;
			if (l.hoistable) continue;
			for (tref a : l.positional)
				if (!is_latched(a)) { latched.push_back(a); grew = true; }
		}
	}
	std::vector<tref> hoist;
	for (auto& l : leaves)
		if (l.hoistable) hoist.push_back(l.n);
		else LOG_DEBUG << "Conjunct not hoistable, its positional atoms "
			"get a latch: " << LOG_FM(l.n);
	return hoist;
}

// ── Propositional LTL skeleton (one walker) ─────────────────────────────────
//
// skeleton_str is a thin wrapper delegating to the tester-emitting walker
// (skeleton_str_with_testers) with a scratch vector, so a guard added to
// the walker reaches both. Every ltl_skeleton call site is gated on
// !has_past, so past content reaching this entry is refused rather than
// emitted as a partial formula ltlsynt would misread.

// Where a subformula sits: `pos` its polarity, `univ` whether it must hold
// at every position of its scope (an obligation, as in a G body) or at some
// (a witness, as in an F body), both read after negations, and whether a
// temporal operator encloses it. `!G φ = F !φ`, so an operator gives its
// operands a mode from its own polarity. `alive`: inside an operand of S or
// T under a decision over finite traces, where a future operator reads only
// the steps of the trace (see past_operand_ctx). `both` marks a skeleton
// that is also read in the other polarity: an operand of `<->` or `^`, or a
// condition, written once.
struct skel_ctx {
	bool pos = true;
	bool univ = true;
	bool temporal = false;
	bool alive = false;
	bool both = false;
	/// The context under a negation: polarity flipped, mode kept.
	skel_ctx neg() const {
		skel_ctx c = *this;
		c.pos = !pos;
		return c;
	}
	/// The context of a temporal operator's operand whose mode at positive
	/// polarity is @p operand_univ; marks it as under a temporal operator.
	skel_ctx scope(bool operand_univ) const {
		skel_ctx c = *this;
		c.univ = pos ? operand_univ : !operand_univ;
		c.temporal = true;
		return c;
	}
	/// The context of a skeleton read in both polarities.
	skel_ctx both_ways() const {
		skel_ctx c = *this;
		c.both = true;
		return c;
	}
	/// The polarity a past tester records (past_temporal_tester).
	int polarity() const { return both ? 0 : pos ? 1 : -1; }
};

// The context of an operand of S or T. Over finite traces only the formula
// part of the skeleton is read through `ltlfilt --from-ltlf`; a tester's
// transition is appended after it and holds on every step, so a future
// operator in an operand would read the steps after the end of the trace,
// where nothing constrains the outputs (`F(O(F(o = 1))) && G(o = 0)` was
// satisfiable). There each future operator reads only the steps where
// ltl_alive_prop holds, as ltlfilt writes it; in the formula part, which
// ltlfilt relativises once more, this changes nothing.
inline skel_ctx past_operand_ctx(skel_ctx c) {
	c.alive = c.alive || ltl_finite_decision;
	return c;
}

// The skeleton of `n` in context `c`: a wff goes to
// skeleton_wff_with_testers; any other node is its atom's proposition, or
// "1" when it is no data atom. Testers for S/T are appended to `testers`.
template <NodeType node>
static result<std::string> skeleton_str_with_testers(
    tref n,
    const std::vector<std::pair<tref, std::string>>& atoms,
    std::vector<past_temporal_tester>& testers, skel_ctx c = {});

// The tester-free skeleton of `n`; an error when `n` needs a past tester or
// a step guard, which only ltl_skeleton_with_testers' callers drive.
template <NodeType node>
static result<std::string> skeleton_str(
    tref n,
    const std::vector<std::pair<tref, std::string>>& atoms)
{
	result<std::string> r;
	std::vector<past_temporal_tester> testers;
	TAU_TRY(auto s, skeleton_str_with_testers<node>(n, atoms, testers));
	if (!testers.empty()) {
		return r.with_error(code::solver_error,
			"skeleton_str: past operator (S/T) reached the "
			"non-tester LTL skeleton");
	}
	// ltl_skeleton's callers never drive a __step_ge prop: an undriven one
	// left in the string is an unbound atomic proposition ltlsynt cannot
	// parse, so refuse the same way the tester case does.
	if (!collect_all_step_guards<node>(n).empty()) {
		return r.with_error(code::solver_error,
			"skeleton_str: a lookback needing a step guard "
			"reached the non-driving LTL skeleton");
	}
	return r.with_value(std::move(s));
}

/** @internal @copydoc ltl_skeleton @endinternal */
template <NodeType node>
result<std::string> ltl_skeleton(
    tref fm,
    const std::vector<std::pair<tref, std::string>>& atoms)
{
	return skeleton_str<node>(fm, atoms);
}

// ── DFA temporal tester for pure-past LTL (ppLTLTT approach) ──────────────────
//
// Pure-past LTL operators (S, T) are not supported by ltlsynt.  Instead of
// emitting them literally, we encode them as DFA temporal testers following
// the ppLTLTT approach (Azzopardi et al., ATVA'23).
//
// Each S/T subformula is replaced by a fresh propositional state variable
// in the skeleton, and the DFA transition + initial condition are added as
// LTL constraints that ltlsynt handles natively (using only X, G, and
// propositional connectives).
//
// For φ S ψ ("φ Since ψ"):
//   Recurrence: (φ S ψ)(t) = ψ(t) ∨ (φ(t) ∧ (φ S ψ)(t−1))
//   Initial:    (φ S ψ)(−1) = false
//   DFA state:  __past_s{k}  tracks whether φ S ψ currently holds
//   Encoding:   !__past_s{k} && G(X(__past_s{k}) <-> (ψ_skel | (φ_skel & __past_s{k})))
//
// For φ T ψ ("φ Trigger ψ", dual of S):
//   φ T ψ = ¬(¬φ S ¬ψ)
//   DFA state:  __past_t{k}  tracks whether ¬φ S ¬ψ currently holds
//   Encoding:   !__past_t{k} && G(X(__past_t{k}) <-> (!ψ_skel | (!φ_skel & __past_t{k})))
//   Output:     !__past_t{k}  (negation because T = ¬S(¬,¬))

// past_temporal_tester is declared in ltl_aba.h.

// While is_ltl_aba_realizable decides exactly, a tester whose operands read
// the future is the environment's, and the system does not see it
// (ltl_past_testers_by_environment).
inline bool past_tester_by_environment(bool reads_future) {
	return ltl_past_testers_by_environment && reads_future;
}

// The prefix of the state variable of a tester the system does not see.
// Every proposition of a skeleton is named here (`p<k>` for a data atom,
// `__` and a name for bookkeeping), never after a user's stream, so only
// these testers carry it.
inline constexpr std::string_view hidden_tester_prefix = "__hidden_past_";

// The state variable of tester @p k, @p kind 's' for S and 't' for T. One
// the system does not see carries hidden_tester_prefix.
inline std::string past_tester_name(char kind, size_t k, bool reads_future) {
	std::string name = past_tester_by_environment(reads_future)
		? std::string(hidden_tester_prefix) : "__past_";
	return name + kind + std::to_string(k);
}

// The testers of @p input_props the system does not see, which go to
// ltlsynt as `--unobservable-ins=` (synthesis_options::unobservable_ins):
// the backend hides only the inputs it is given by name.
inline std::vector<std::string> hidden_tester_props(
	const std::vector<std::string>& input_props)
{
	std::vector<std::string> hidden;
	for (const auto& p : input_props)
		if (p.starts_with(hidden_tester_prefix)) hidden.push_back(p);
	return hidden;
}

// The proposition "step >= k", driven by append_step_guard_drivers; it
// keeps a lookback-k rule from witnessing or being enforced before the
// past it reads exists (see step_guarded).
inline std::string step_guard_prop(int_t k) {
	return "__step_ge" + std::to_string(k);
}

// Guards a literal reading lookback k (the safety engine's rule: a clause is
// active from the deepest lookback it reads): as an obligation it holds
// vacuously before step k, as a witness it cannot fire there. The atom's
// text sits under the literal's negation, so the guard is chosen for the
// effective literal: `g -> p` when polarity and mode agree, `g & p` else.
inline std::string step_guarded(int_t k, const std::string& p,
	const skel_ctx& c)
{
	if (k <= 0 || !c.temporal || ltl_skeleton_without_warm_up) return p;
	std::string g = step_guard_prop(k);
	return "(" + g + (c.pos == c.univ ? " -> " : " & ") + p + ")";
}

// The propositions the skeleton walker adds while it walks: the warm-up
// variants of a data subformula (guarded_proposition). solve_ltl_aba sets
// it for its walk; without it a variant that is no constant is refused.
template <NodeType node>
inline thread_local std::vector<std::pair<tref, std::string>>*
	skeleton_added_props = nullptr;

// The positional atoms apply_step_counter_encoding latched, each with the
// skeleton text that stands for it at every occurrence. solve_ltl_aba sets
// it for its walk.
template <NodeType node>
inline thread_local std::vector<std::pair<tref, std::string>>*
	skeleton_latched_atoms = nullptr;

// Whether the equalities @p a and @p b, each of one variable and one BA
// constant, compare the same variable with different constants, so no run
// makes both true: the values of one fixed step that
// hold_fixed_steps_beside_relative splits a comparison into.
template <NodeType node>
static bool latched_atoms_exclusive(tref a, tref b) {
	using tau = tree<node>;
	auto parts = [](tref atom) -> std::pair<tref, tref> {
		const auto& t = tau::get(atom);
		if (!t.has_child() || t[0].value.nt != tau::bf_eq
			|| t[0].children_size() != 2) return { nullptr, nullptr };
		auto is_var = [](tref s) {
			const auto& sd = tau::get(s);
			return sd.child_is(tau::variable) && sd[0].child_is(tau::io_var);
		};
		auto is_const = [](tref s) {
			return tau::get(s).child_is(tau::ba_constant);
		};
		tref l = t[0].child(0), r = t[0].child(1);
		if (is_var(l) && is_const(r)) return { l, r };
		if (is_const(l) && is_var(r)) return { r, l };
		return { nullptr, nullptr };
	};
	auto [va, ca] = parts(a);
	auto [vb, cb] = parts(b);
	return va && vb && tau::subtree_equals(va, vb)
		&& !tau::subtree_equals(tau::get(ca).first(), tau::get(cb).first());
}

// @p n with each comparison reading lookback @p L or more replaced by a
// constant: @p value where the comparison sits under an even number of
// negations, its complement under an odd one. nullptr for a node the
// replacement does not cross.
template <NodeType node>
static tref inactive_variant(tref n, int_t L, bool value) {
	using tau = tree<node>;
	auto inactive = [L](tref m) {
		return is_aba_comparison<node>(m) && has_io_var<node>(m)
			&& body_max_lookback<node>(m) >= L;
	};
	if (inactive(n)) return value ? tau::_T() : tau::_F();
	const auto& t = tau::get(n);
	if (!t.has_child() || !t.find_top(inactive)) return n;
	const auto& op = t[0];
	auto var = [&](tref x, bool v) { return inactive_variant<node>(x, L, v); };
	auto both = [](tref a, tref b) { return a && b; };
	switch (op.value.nt) {
	case tau::wff_parenthesis: return var(op.first(), value);
	case tau::wff_neg: {
		tref x = var(op.first(), !value);
		return x ? tau::build_wff_neg(x) : nullptr;
	}
	case tau::wff_and:
	case tau::wff_or: {
		tref out = nullptr;
		for (size_t i = 0; i < op.children_size(); ++i) {
			tref x = var(op.child(i), value);
			if (!x) return nullptr;
			out = !out ? x : op.value.nt == tau::wff_and
				? tau::build_wff_and(out, x) : tau::build_wff_or(out, x);
		}
		return out;
	}
	case tau::wff_imply: {
		tref a = var(op.first(), !value), b = var(op.second(), value);
		return both(a, b) ? tau::build_wff_or(tau::build_wff_neg(a), b)
			: nullptr;
	}
	case tau::wff_rimply: {
		tref a = var(op.second(), !value), b = var(op.first(), value);
		return both(a, b) ? tau::build_wff_or(tau::build_wff_neg(a), b)
			: nullptr;
	}
	// both polarities: expanded, then each occurrence replaced on its own
	case tau::wff_equiv:
	case tau::wff_xor: {
		tref a = op.first(), b = op.second();
		tref na = tau::build_wff_neg(a), nb = tau::build_wff_neg(b);
		tref e = op.value.nt == tau::wff_equiv
			? tau::build_wff_or(tau::build_wff_and(a, b),
				tau::build_wff_and(na, nb))
			: tau::build_wff_or(tau::build_wff_and(a, nb),
				tau::build_wff_and(na, b));
		return var(e, value);
	}
	case tau::wff_conditional: {
		tref cnd = op.first();
		return var(tau::build_wff_or(
			tau::build_wff_and(cnd, op.second()),
			tau::build_wff_and(tau::build_wff_neg(cnd), op.third())),
			value);
	}
	// a quantified proposition (is_closed_quantified_proposition): its
	// body keeps the polarity, and the quantifier stays over it
	case tau::wff_ex:
	case tau::wff_all: {
		tref body = var(op.second(), value);
		if (!body) return nullptr;
		return op.value.nt == tau::wff_ex
			? tau::build_wff_ex(op.first(), body, false)
			: tau::build_wff_all(op.first(), body, false);
	}
	default: return nullptr;
	}
}

// The name of the proposition for @p f, added through skeleton_added_props
// when no proposition of @p atoms or of the added ones is equal to it; ""
// when it has to be added and no walk collects added propositions.
template <NodeType node>
static std::string proposition_for(tref f,
	const std::vector<std::pair<tref, std::string>>& atoms)
{
	using props = std::vector<std::pair<tref, std::string>>;
	auto* added = skeleton_added_props<node>;
	const std::initializer_list<const props*> lists = { &atoms, added };
	for (const auto* list : lists)
		if (list) for (const auto& [a, name] : *list)
			if (tree<node>::subtree_equals(a, f)) return name;
	if (!added) return "";
	size_t next = 0;
	for (const auto* list : lists)
		if (list) for (const auto& [_, name] : *list)
			if (name.size() > 1 && name[0] == 'p'
				&& std::all_of(name.begin() + 1, name.end(), ::isdigit))
					next = std::max(next,
						(size_t) std::stoull(name.substr(1)) + 1);
	std::string name = "p" + std::to_string(next);
	added->emplace_back(f, name);
	LOG_DEBUG << "Warm-up variant of a data subformula added as " << name
		<< ": " << LOG_FM(f);
	return name;
}

// The skeleton of the proposition @p p for the data subformula @p n in
// context @p c. A comparison reading lookback k is inactive before step k,
// as step_guarded reads it. A subformula whose comparisons read lookbacks
// L1 < … < Lm stands, before step Lj, for its variant with the comparisons
// reading Lj or more inactive (inactive_variant): each such variant is a
// proposition of its own, or a constant, under the guard of its step.
template <NodeType node>
static result<std::string> guarded_proposition(tref n, const std::string& p,
	const skel_ctx& c,
	const std::vector<std::pair<tref, std::string>>& atoms)
{
	using tau = tree<node>;
	result<std::string> r;
	if (is_aba_comparison<node>(n))
		return r.with_value(step_guarded(body_max_lookback<node>(n), p, c));
	if (!c.temporal || ltl_skeleton_without_warm_up) return r.with_value(p);
	std::set<int_t> levels;
	for (tref m : tau::get(n).select_all([](tref x) {
		return is_aba_comparison<node>(x) && has_io_var<node>(x); }))
			if (int_t k = body_max_lookback<node>(m); k > 0)
				levels.insert(k);
	// the value an inactive comparison takes makes its literal hold where
	// it is asked for and fail where it would witness
	const bool value = c.pos == c.univ;
	std::string out = p;
	for (auto it = levels.rbegin(); it != levels.rend(); ++it) {
		const std::string g = step_guard_prop(*it);
		tref v = inactive_variant<node>(n, *it, value);
		if (!v) return r.with_error(code::unsupported_operation,
			"the LTL skeleton cannot start a data subformula whose "
			"comparisons read different lookbacks across this operator; "
			"realizability could not be decided",
			{{label::value, truncate_for_message(TAU_TO_STR(n))}});
		TAU_TRY(tref nv, normalize_non_temp<node>(v));
		if (tau::get(nv).equals_T()) { out = "(" + g + " -> " + out + ")"; continue; }
		if (tau::get(nv).equals_F()) { out = "(" + g + " & " + out + ")"; continue; }
		std::string q = proposition_for<node>(v, atoms);
		if (q.empty()) return r.with_error(code::unsupported_operation,
			"a data subformula whose comparisons read different lookbacks "
			"needs a proposition for its warm-up, and this skeleton adds "
			"none; realizability could not be decided",
			{{label::value, truncate_for_message(TAU_TO_STR(n))}});
		out = "((" + g + " & " + out + ") | (!" + g + " & " + q + "))";
	}
	return r.with_value(out);
}

// Whether an operand of the S or T node @p op holds a future operator.
template <NodeType node>
static bool past_operands_read_future(const tree<node>& op) {
	return tree<node>::get(op.first()).find_top(
			is_future_temporal_quantifier<node>)
		|| tree<node>::get(op.second()).find_top(
			is_future_temporal_quantifier<node>);
}

// Whether the comparison @p c reads step t beside a fixed step later than
// step 0, such as `o1[t] = i1[2]`. Before that step it reads the stream
// ahead (hold_fixed_steps_beside_relative).
template <NodeType node>
static bool reads_later_fixed_step_beside_relative(tref c) {
	using tau = tree<node>;
	if (!is_aba_comparison<node>(c)) return false;
	bool later = false, relative = false;
	for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>)) {
		if (!is_io_initial<node>(v)) relative = true;
		else if (get_io_time_point<node>(v) > 0) later = true;
	}
	return later && relative;
}

// The width of the bitvector type the stream variable @p v (a node whose
// child is an io_var) is read at, as written after it (`:bv[2]`); 0 for
// any other type.
template <NodeType node>
static int_t read_bv_width(tref v) {
	const std::string txt = tree<node>::get(v).to_str();
	const size_t at = txt.find(':');
	if (at == std::string::npos) return 0;
	const std::string type = txt.substr(at);
	if (!type.starts_with(":bv[") || type.back() != ']') return 0;
	return (int_t) std::stoi(type.substr(4, type.size() - 5));
}

// Whether every fixed step the comparison @p c reads is a bitvector of at
// most ltl-fixed-step-split-max-bits bits: over finite traces, inside a
// since or trigger, such a comparison is split into the values of its fixed
// steps (hold_fixed_steps_beside_relative), and reads no stream ahead.
template <NodeType node>
static bool fixed_steps_split_into_values(tref c) {
	using tau = tree<node>;
	for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>)) {
		if (!is_io_initial<node>(v)) continue;
		const int_t w = read_bv_width<node>(v);
		if (w <= 0 || (size_t) w > ltl_fixed_step_split_max_bits())
			return false;
	}
	return true;
}

// Whether an operand of the S or T node @p op reads a step later than the
// one it is asked at: it holds a future operator or, over finite traces, a
// comparison read ahead. That is a comparison the skeleton reads delayed
// (observation_delay) or, before hold_fixed_steps_beside_relative rewrites
// it so, one of step t with a later fixed step that is not split into the
// values of the fixed step. Its tester then reads the future: owned by the
// system it must predict the values ahead, so a loss of that game proves
// nothing, and the decision hides it from the system as it does a tester
// over a future operator. Asked before a decision starts, the semantics are
// the ones the decision will take (ltl_finite_reading).
template <NodeType node>
static bool past_operands_read_ahead(const tree<node>& op) {
	using tau = tree<node>;
	if (past_operands_read_future<node>(op)) return true;
	if (!ltl_finite_reading()) return false;
	auto ahead = [](tref n) {
		if (!is_aba_comparison<node>(n)) return false;
		return observation_delay<node>(n) > 0
			|| (reads_later_fixed_step_beside_relative<node>(n)
				&& !fixed_steps_split_into_values<node>(n));
	};
	return tau::get(op.first()).find_top(ahead)
		|| tau::get(op.second()).find_top(ahead);
}

// The guard of a whole operand of S or T, which reads lookback k: a witness
// cannot fire before step k, whatever the polarity of the literals inside it,
// and an obligation asks nothing there. A plain literal needs none of this:
// step_guarded reads its polarity.
template <NodeType node>
static std::string guarded_past_operand(tref operand, const std::string& p,
	bool witness)
{
	using tau = tree<node>;
	const int_t k = body_max_lookback<node>(operand);
	if (k <= 0 || ltl_skeleton_without_warm_up
		|| !tau::get(operand).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.child_is(tau::wff_since)
				|| t.child_is(tau::wff_trigger); })) return p;
	return "(" + step_guard_prop(k) + (witness ? " & " : " -> ") + p + ")";
}

// A time constraint over the step guards, which count absolute steps as
// the clauses' own warm-ups do: `[t > k]` is "step >= k + 1", and so on.
// Adds each guard it reads to @p ks when given.
template <NodeType node>
static std::string time_constraint_skeleton(tref ctn, std::set<int_t>* ks) {
	using tau = tree<node>;
	const auto& c = tau::get(ctn);
	const bool num_left = c[0][0].is(tau::num);
	const int_t k = get_payload_int<node>(num_left ? c[0][0] : c[0][1]);
	auto ge = [&](int_t j) -> std::string {
		if (j <= 0) return "1";
		if (ks) ks->insert(j);
		return step_guard_prop(j);
	};
	auto nt = c[0].value.nt;
	if (num_left) { // `k > t` is `t < k`
		if (nt == tau::ctn_gt) nt = tau::ctn_lt;
		else if (nt == tau::ctn_lt) nt = tau::ctn_gt;
		else if (nt == tau::ctn_gteq) nt = tau::ctn_lteq;
		else if (nt == tau::ctn_lteq) nt = tau::ctn_gteq;
	}
	switch (nt) {
	case tau::ctn_gteq: return ge(k);
	case tau::ctn_gt:   return ge(k + 1);
	case tau::ctn_lteq: return "!" + ge(k + 1);
	case tau::ctn_lt:   return "!" + ge(k);
	case tau::ctn_eq:   return "(" + ge(k) + " & !" + ge(k + 1) + ")";
	default:            return "!(" + ge(k) + " & !" + ge(k + 1) + ")";
	}
}

// The step guards the time constraints of @p fm read; unlike the lookback
// guards of collect_step_guards, they give no clause a warm-up.
template <NodeType node>
static std::set<int_t> collect_time_guards(tref fm) {
	using tau = tree<node>;
	std::set<int_t> ks;
	for (tref ctn : tau::get(fm).select_all(is<node, tau::constraint>))
		time_constraint_skeleton<node>(ctn, &ks);
	return ks;
}

template <NodeType node>
static std::set<int_t> collect_all_step_guards(tref fm) {
	auto ks = collect_step_guards<node>(fm);
	ks.merge(collect_time_guards<node>(fm));
	return ks;
}

// The step guards the skeleton of @p fm drives: under
// ltl_skeleton_without_warm_up the literals keep no lookback guard, and
// only the time constraints read one.
template <NodeType node>
static std::set<int_t> skeleton_step_guards(tref fm) {
	return ltl_skeleton_without_warm_up ? collect_time_guards<node>(fm)
		: collect_all_step_guards<node>(fm);
}

// The step from which the skeleton asks the clause @p fm: its deepest
// lookback, the warm-up of README "Lookback initialization", or step 0
// under ltl_skeleton_without_warm_up. A clause with no temporal operator,
// such as the root witness of a CTL* E, has no step guard but reads its
// lookback all the same. The parts of a split conjunction take their start
// from it too (ltl_output_groups), so that they start where the whole
// formula does.
template <NodeType node>
static int_t skeleton_clause_start(tref fm) {
	if (ltl_skeleton_without_warm_up) return 0;
	const auto ks = collect_step_guards<node>(fm);
	return std::max(ks.empty() ? 0 : *ks.rbegin(),
		body_max_lookback<node>(fm));
}

// The start of the clause of @p fm that holds @p c, the earliest one when
// several do. The clauses are the operands of the top-level conjunctions,
// disjunctions and parentheses, as ltl_skeleton_with_testers splits them.
template <NodeType node>
static int_t clause_start_of(tref fm, tref c) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.child_is(tau::wff_parenthesis))
		return clause_start_of<node>(t[0].first(), c);
	int_t start = -1;
	if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or))
		for (size_t i = 0; i < t[0].children_size(); ++i) {
			tref x = t[0].child(i);
			if (!contains<node>(x, c)) continue;
			const int_t k = clause_start_of<node>(x, c);
			start = start < 0 ? k : std::min(start, k);
		}
	return start < 0 ? skeleton_clause_start<node>(fm) : start;
}

// The words a message gives for a formula of kind @p nt that has no
// proposition in the skeleton: what the user writes, not the node name.
template <NodeType node>
std::string skeleton_kind_word(uint64_t nt) {
	using tau = tree<node>;
	if (nt == tau::wff_all) return "data quantifier `all`";
	if (nt == tau::wff_ex) return "data quantifier `ex`";
	return "subformula";
}

// Skeleton generation with temporal tester collection.
// When encountering S/T nodes, creates a DFA tester entry and returns
// the state variable name (or its negation for T) instead of the
// unsupported S/T operator string.
template <NodeType node>
static result<std::string> skeleton_wff_with_testers(
    tref n,
    const std::vector<std::pair<tref, std::string>>& atoms,
    std::vector<past_temporal_tester>& testers, skel_ctx c);

// Defined with the data game (ltl_aba_data_game.tmpl.h).
template <NodeType node>
static std::optional<bool> decide_closed_formula(tref q, report& rep);

template <NodeType node>
static result<std::string> skeleton_str_with_testers(
    tref n,
    const std::vector<std::pair<tref, std::string>>& atoms,
    std::vector<past_temporal_tester>& testers, skel_ctx c)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.is(tau::wff)) return skeleton_wff_with_testers<node>(n, atoms, testers, c);
	result<std::string> r;
	auto prop = find_prop<node>(n, atoms);
	return r.with_value(prop.empty() ? "1" : prop); // not a data atom: true
}

template <NodeType node>
static result<std::string> skeleton_wff_with_testers(
    tref n,
    const std::vector<std::pair<tref, std::string>>& atoms,
    std::vector<past_temporal_tester>& testers, skel_ctx c)
{
	using tau = tree<node>;
	result<std::string> r;
	const auto& t = tau::get(n);
	if (!t.has_child()) { return r.with_value("1"); } // a terminal node: true
	auto nt = t[0].value.nt;
	const auto& inner = t[0];

	if (const auto* latched = skeleton_latched_atoms<node>)
		for (const auto& [a, text] : *latched)
			if (tau::subtree_equals(a, n)) return r.with_value(text);

	// A held-copy prefix reads its proposition d steps later. Only this
	// observation can be missing at the finite end. Its enclosing clause
	// and its lookback guard are evaluated at the original step.
	if (const int_t d = is_aba_comparison<node>(n) ? observation_delay<node>(n) : 0) {
		const auto p = find_prop<node>(delay_part<node>(n, d), atoms);
		if (p.empty()) return r.with_error(code::internal_error,
			"the LTL skeleton has no proposition for a delayed comparison");
		// A plain read past the end of the trace is strong (false there),
		// a starred one weak (true there). The front end guards every
		// such comparison (guard_reads_past_end), so this only decides a
		// comparison the guard already settles; held copies read plainly.
		// In an operand of S or T (c.alive) the read is also a transition
		// of its tester, which holds on every step and is not relativised
		// to the trace: each step ahead reads the alive proposition itself,
		// as ltlfilt writes a strong or a weak next, so a value past the
		// end is false or true there as in the formula part.
		const auto [strong, weak] = forward_reach<node>(n);
		const std::string alive = ltl_alive_prop;
		// as nested_next, with the operator of each step
		std::string read;
		for (int_t i = 0; i < d; ++i) {
			const bool strong_next = i < strong || strong >= weak;
			if (!c.alive) read += strong_next ? "X[!](" : "X(";
			else if (strong_next) read += "X[!](" + alive + " & ";
			else read += "X(!" + alive + " | ";
		}
		read += p;
		read.append(static_cast<size_t>(d), ')');
		return r.with_value(step_guarded(body_max_lookback<node>(n), read, c));
	}

	auto prop = find_prop<node>(n, atoms);
	if (!prop.empty())
		return guarded_proposition<node>(n, prop, c, atoms);

	auto sk = [&](tref x, skel_ctx cx) {
		return skeleton_str_with_testers<node>(x, atoms, testers, cx);
	};
	// A connective using an operand in both polarities is expanded when a
	// guarded literal is inside, so each occurrence gets its own guard.
	auto has_guarded_atom = [&](tref x) {
		if (observation_delay<node>(x) > 0) return true;
		return c.temporal && tau::get(x).find_top([&](tref m) {
			return is_aba_comparison<node>(m) && has_io_var<node>(m)
				&& body_max_lookback<node>(m) > 0; }) != nullptr;
	};

	// A latched atom of a later step reads the future (F(...)), which would
	// make a past operand read the future. It has one value on the run, so
	// S or T is the disjunction over the values of its latched atoms, read
	// once at the operator's step. Only the assignments a run can give are
	// written: the values of one split fixed step are exclusive, so w bits
	// give 2^w + 1 cases and not 2^(2^w).
	if (auto* latched = skeleton_latched_atoms<node>;
		latched && (nt == tau::wff_since || nt == tau::wff_trigger))
	{
		std::vector<size_t> read;
		for (size_t i = 0; i < latched->size(); ++i)
			if ((*latched)[i].second.find("F(") != std::string::npos
				&& contains<node>(n, (*latched)[i].first))
					read.push_back(i);
		if (!read.empty()) {
			std::vector<std::string> texts;
			for (size_t i : read) texts.push_back((*latched)[i].second);
			auto restore = [&]() {
				for (size_t j = 0; j < read.size(); ++j)
					(*latched)[read[j]].second = texts[j];
			};
			auto exclusive = [&](size_t x, size_t y) {
				return latched_atoms_exclusive<node>(
					(*latched)[read[x]].first, (*latched)[read[y]].first);
			};
			// every assignment with no two exclusive atoms true
			std::vector<std::vector<bool>> assignments{ {} };
			for (size_t j = 0; j < read.size(); ++j) {
				std::vector<std::vector<bool>> next;
				for (auto& on : assignments) {
					bool can = true;
					for (size_t o = 0; o < j && can; ++o)
						can = !(on[o] && exclusive(o, j));
					if (can) {
						next.push_back(on);
						next.back().push_back(true);
					}
					on.push_back(false);
					next.push_back(std::move(on));
				}
				assignments = std::move(next);
			}
			std::string cases;
			for (const auto& on : assignments) {
				std::string lits;
				for (size_t i = 0; i < read.size(); ++i) {
					(*latched)[read[i]].second = on[i] ? "1" : "0";
					// false beside an exclusive true atom goes unsaid
					bool implied = false;
					for (size_t o = 0; o < read.size() && !on[i]; ++o)
						implied = implied || (on[o] && exclusive(o, i));
					if (!implied) lits += std::string(on[i] ? "" : "!")
						+ texts[i] + " & ";
				}
				auto rv = skeleton_wff_with_testers<node>(n, atoms, testers,
					c);
				restore();
				TAU_TRY(auto with, std::move(rv));
				cases += std::string(cases.empty() ? "" : " | ") + "("
					+ lits + with + ")";
			}
			return r.with_value("(" + cases + ")");
		}
	}

	switch (nt) {
	case tau::wff_t: return r.with_value("1");
	case tau::wff_f: return r.with_value("0");
	case tau::wff_neg: {
		TAU_TRY(auto phi, sk(inner.first(), c.neg()));
		return r.with_value("!" + phi);
	}
	case tau::wff_and:
	case tau::wff_or: {
		// N-ary: every child, not only the first two
		const std::string op = nt == tau::wff_and ? " & " : " | ";
		std::string out;
		// inside a temporal operator the data operands are one proposition
		tref group = c.temporal ? data_operand_group<node>(n) : nullptr;
		if (group) {
			// a rewrite after the extraction can leave a group the
			// extraction did not see; it joins the propositions then
			auto name = proposition_for<node>(group, atoms);
			if (name.empty()) return r.with_error(code::unsupported_operation,
				"the LTL skeleton has no proposition for a group of data "
				"operands; realizability could not be decided",
				{{label::value, truncate_for_message(TAU_TO_STR(group))}});
			TAU_TRY(out, guarded_proposition<node>(group, name, c, atoms));
		}
		// under `ltl-propositions atoms`, an operand that reads no stream
		// is one proposition with the comparisons of its type
		trefs joined;
		if (c.temporal)
			for (const trefs& g : streamless_operand_groups<node>(n)) {
				tref j = join_operands<node>(n, g);
				auto name = proposition_for<node>(j, atoms);
				if (name.empty()) return r.with_error(
					code::unsupported_operation,
					"the LTL skeleton has no proposition for a group of "
					"data operands; realizability could not be decided",
					{{label::value, truncate_for_message(TAU_TO_STR(j))}});
				TAU_TRY(auto sj, guarded_proposition<node>(j, name, c,
					atoms));
				out += (out.empty() ? "" : op) + sj;
				joined.insert(joined.end(), g.begin(), g.end());
			}
		trefs operands;
		if (group || !joined.empty())
			operands = same_operator_operands<node>(n);
		else for (size_t i = 0; i < inner.children_size(); ++i)
			operands.push_back(inner.child(i));
		for (tref x : operands) {
			if (group && is_data_operand<node>(x)) continue;
			if (std::ranges::find(joined, x) != joined.end()) continue;
			TAU_TRY(auto sx, sk(x, c));
			out += (out.empty() ? "" : op) + sx;
		}
		return r.with_value("(" + out + ")");
	}
	case tau::wff_imply: {
		TAU_TRY(auto phi, sk(inner.first(), c.neg()));
		TAU_TRY(auto psi, sk(inner.second(), c));
		return r.with_value("(" + phi + " -> " + psi + ")");
	}
	case tau::wff_rimply: {
		TAU_TRY(auto phi, sk(inner.second(), c.neg()));
		TAU_TRY(auto psi, sk(inner.first(), c));
		return r.with_value("(" + phi + " -> " + psi + ")");
	}
	case tau::wff_xor:
	case tau::wff_equiv: {
		tref a = inner.first(), b = inner.second();
		if (!has_guarded_atom(a) && !has_guarded_atom(b)) {
			TAU_TRY(auto phi, sk(a, c.both_ways()));
			TAU_TRY(auto psi, sk(b, c.both_ways()));
			return r.with_value("(" + phi + (nt == tau::wff_xor
				? " ^ " : " <-> ") + psi + ")");
		}
		// a <-> b = (a & b) | (!a & !b);  a ^ b = (a & !b) | (!a & b)
		TAU_TRY(auto ap, sk(a, c));
		TAU_TRY(auto an, sk(a, c.neg()));
		TAU_TRY(auto bp, sk(b, c));
		TAU_TRY(auto bn, sk(b, c.neg()));
		if (nt == tau::wff_equiv)
			return r.with_value("((" + ap + " & " + bp + ") | (!"
				+ an + " & !" + bn + "))");
		return r.with_value("((" + ap + " & !" + bn + ") | (!"
			+ an + " & " + bp + "))");
	}
	case tau::wff_conditional: {
		tref cnd = inner.first();
		TAU_TRY(auto then_s, sk(inner.second(), c));
		TAU_TRY(auto else_s, sk(inner.third(), c));
		if (!has_guarded_atom(cnd)) {
			TAU_TRY(auto cs, sk(cnd, c.both_ways()));
			return r.with_value("((" + cs + " -> " + then_s + ") & (!"
				+ cs + " -> " + else_s + "))");
		}
		// c ? x : y = (c & x) | (!c & y)
		TAU_TRY(auto cp, sk(cnd, c));
		TAU_TRY(auto cn, sk(cnd, c.neg()));
		return r.with_value("((" + cp + " & " + then_s + ") | (!" + cn
			+ " & " + else_s + "))");
	}
	// In an operand of S or T over finite traces (c.alive) each future
	// operator reads the steps of the trace only: the witness of F and U
	// is alive, the obligation of G, R and W ends with the trace.
	case tau::wff_always: {
		TAU_TRY(auto phi, sk(inner.first(), c.scope(true)));
		if (c.alive) phi = "!" + std::string(ltl_alive_prop) + " | " + phi;
		return r.with_value("G(" + phi + ")");
	}
	case tau::wff_sometimes: {
		TAU_TRY(auto phi, sk(inner.first(), c.scope(false)));
		if (c.alive) phi = std::string(ltl_alive_prop) + " & " + phi;
		return r.with_value("F(" + phi + ")");
	}
	case tau::wff_until: {
		TAU_TRY(auto phi, sk(inner.first(), c.scope(true)));
		TAU_TRY(auto psi, sk(inner.second(), c.scope(false)));
		if (c.alive) psi = "(" + std::string(ltl_alive_prop) + " & " + psi + ")";
		return r.with_value("(" + phi + " U " + psi + ")");
	}
	case tau::wff_release: {
		TAU_TRY(auto phi, sk(inner.first(), c.scope(false)));
		TAU_TRY(auto psi, sk(inner.second(), c.scope(true)));
		if (c.alive) psi = "(!" + std::string(ltl_alive_prop) + " | " + psi + ")";
		return r.with_value("(" + phi + " R " + psi + ")");
	}
	case tau::wff_weak_until: {
		TAU_TRY(auto phi, sk(inner.first(), c.scope(true)));
		TAU_TRY(auto psi, sk(inner.second(), c.scope(false)));
		if (c.alive) psi = "(!" + std::string(ltl_alive_prop) + " | " + psi + ")";
		return r.with_value("(" + phi + " W " + psi + ")");
	}

	// ── ppLTLTT temporal testers for past operators ──────────────────
	//
	// The state variable tracks the S/T recurrence from the PREVIOUS
	// step: __past_s{k}(t) holds iff (φ S ψ)(t−1) held.  The
	// replacement expression evaluates the recurrence at the CURRENT
	// step using the state variable.
	//
	//   (φ S ψ)(t) = ψ(t) ∨ (φ(t) ∧ (φ S ψ)(t−1))
	//             = ψ(t) ∨ (φ(t) ∧ __past_s{k}(t))
	//
	// The G(X(s) <-> ...) constraint updates the state variable for
	// the next step.  !s at t=0 encodes (φ S ψ)(−1) = false.
	// φ S ψ needs a ψ witness and φ at every step after it; φ T ψ, its
	// dual, needs ψ at every step back to a φ witness.
	case tau::wff_since: {
		TAU_TRY(auto phi_skel, sk(inner.first(), past_operand_ctx(c.scope(true))));
		TAU_TRY(auto psi_skel, sk(inner.second(), past_operand_ctx(c.scope(false))));
		phi_skel = guarded_past_operand<node>(inner.first(), phi_skel, false);
		psi_skel = guarded_past_operand<node>(inner.second(), psi_skel, true);
		const bool future = past_operands_read_ahead<node>(inner);
		std::string svar = past_tester_name('s', testers.size(), future);
		// Transition: next-step state = current evaluation of the S recurrence
		std::string eval = "(" + psi_skel + " | (" + phi_skel + " & " + svar + "))";
		testers.push_back({svar, false, eval, false, future, c.polarity()});
		// Return the CURRENT-step evaluation (not the state variable)
		return r.with_value(eval);
	}
	case tau::wff_trigger: {
		// φ T ψ = ¬(¬φ S ¬ψ)
		TAU_TRY(auto phi_skel, sk(inner.first(), past_operand_ctx(c.scope(false))));
		TAU_TRY(auto psi_skel, sk(inner.second(), past_operand_ctx(c.scope(true))));
		phi_skel = guarded_past_operand<node>(inner.first(), phi_skel, true);
		psi_skel = guarded_past_operand<node>(inner.second(), psi_skel, false);
		const bool future = past_operands_read_ahead<node>(inner);
		std::string svar = past_tester_name('t', testers.size(), future);
		// State tracks ¬φ S ¬ψ from the previous step
		std::string neg_eval = "(!" + psi_skel + " | (!" + phi_skel + " & " + svar + "))";
		testers.push_back({svar, false, neg_eval, true, future,
			c.polarity()});
		// T = ¬S(¬,¬): negate the current evaluation of the inner S
		return r.with_value("(!" + neg_eval + ")");
	}

	case tau::constraint:
		return r.with_value(time_constraint_skeleton<node>(t.first(), nullptr));
	case tau::wff_A:
	case tau::wff_E:
	case tau::wff_semantic_neg:
		// A, E or - that survived the CTL* reduction has no propositional
		// encoding; refuse instead of reading it as the constant "1".
		return r.with_error(code::solver_error,
		    "CTL* node (A / E / semantic negation) survived the CTL* "
		    "reduction and reached the propositional skeleton; it has no "
		    "sound propositional encoding");
	default: {
		if (has_io_var<node>(n) || is_constant_comparison<node>(n)) {
			auto p2 = find_prop<node>(n, atoms);
			if (!p2.empty())
				return guarded_proposition<node>(n, p2, c, atoms);
			// Every entry of the pipeline expands a data quantifier over
			// time of finitely many values (eliminate_quantifiers_over_time
			// in normalize, is_ltl_aba_realizable, game_constants_condition,
			// ltl_to_safety_formula_full and solve_ltl_aba): one here is
			// Tau's own error.
			if (is_finite_quantifier_over_time<node>(n))
				return r.with_error(code::internal_error,
					"a data quantifier over time whose variable has "
					"finitely many values reached the LTL skeleton "
					"unexpanded",
					{{label::value, truncate_for_message(
						TAU_TO_STR(n))}});
			// e.g. a data quantifier under a temporal operator over a type
			// of infinitely many values: no proposition stands for it,
			// and a constant would decide it
			return r.with_error(code::unsupported_operation,
				"the LTL skeleton has no proposition for a "
				+ skeleton_kind_word<node>(nt) + " over streams under a "
				"temporal operator; realizability could not be decided");
		}
		auto normalized = normalize_non_temp<node>(n);
		if (!normalized.has_value()) {
			r.merge(std::move(normalized));
			return r.with_error(code::solver_error,
				"skeleton_wff_with_testers: normalization failed");
		}
		tref nf_ref = normalized.value();
		r.merge(std::move(normalized));
		const auto& nf = tree<node>::get(nf_ref);
		if (nf.equals_T()) return r.with_value("1");
		if (nf.equals_F()) return r.with_value("0");
		// Its free variables: the constants it reads, and a variable of
		// the specification left free (rigid_names).
		const trefs& free_vars = nf.get_free_vars();
		const bool only_constants = std::ranges::all_of(free_vars,
			[](tref v) {
				return tau::get(v).child_is(tau::uconst_name); });
		if (free_vars.empty()) {
			// a closed residue: the decision of its type, where its owner
			// decides closed formulas, as the data game asks it
			report rep;
			auto v = decide_closed_formula<node>(nf_ref, rep);
			r.append(std::move(rep));
			if (v) return r.with_value(*v ? "1" : "0");
		} else if (only_constants && is_constant_proposition<node>(nf_ref)) {
			// a residue over constants has one value for the whole play,
			// as a comparison of constants has: a rigid proposition, which
			// solve_ltl_aba holds with G(p) | G(!p) and the data game
			// reads as a condition on the constants
			auto p = proposition_for<node>(nf_ref, atoms);
			if (!p.empty()) return r.with_value(p);
		}
		// a residue whose value neither normalization nor its type's
		// decision finds: a constant would answer a different question
		return r.with_error(code::unsupported_operation,
			"the LTL skeleton has no proposition for a "
			+ skeleton_kind_word<node>(nt) + " without streams that "
			"normalizes to neither T nor F ("
			+ truncate_for_message(nf.to_str())
			+ "); realizability could not be decided");
	}
	}
}

// The value of @p fm at a step after the end of a finite trace: an `always`
// holds there, a witness is missing, and a literal has no value.
template <NodeType node>
static std::optional<bool> value_past_trace_end(tref fm) {
	using tau = tree<node>;
	using tv = std::optional<bool>;
	const auto& t = tau::get(fm);
	if (!t.has_child()) return std::nullopt;
	const auto& op = t[0];
	auto sub = [&](size_t i) { return value_past_trace_end<node>(op.child(i)); };
	auto neg = [](tv a) { return a ? tv(!*a) : a; };
	auto both = [](tv a, tv b) {
		if ((a && !*a) || (b && !*b)) return tv(false);
		return a && b ? tv(true) : tv();
	};
	auto either = [&](tv a, tv b) { return neg(both(neg(a), neg(b))); };
	auto same = [](tv a, tv b) { return a && b ? tv(*a == *b) : tv(); };
	switch (op.get_type()) {
	case tau::wff_always: case tau::wff_weak_until: case tau::wff_release:
		return true;
	case tau::wff_sometimes: case tau::wff_until: return false;
	case tau::wff_neg: return neg(sub(0));
	case tau::wff_and: return both(sub(0), sub(1));
	case tau::wff_or: return either(sub(0), sub(1));
	case tau::wff_imply: return either(neg(sub(0)), sub(1));
	case tau::wff_rimply: return either(sub(0), neg(sub(1)));
	case tau::wff_equiv: return same(sub(0), sub(1));
	case tau::wff_xor: return neg(same(sub(0), sub(1)));
	default: return std::nullopt;
	}
}

// The steps @p c reads when it is a literal at fixed steps (rule 5 of
// "Lookback initialization"): every stream it reads at a fixed step
// (`x[k]`), and no temporal operator or time constraint besides the guards
// guard_reads_past_end gives a fixed read over finite traces (`F([t >= k])`
// and its negation). Such a literal has one value on the whole trace: each
// of its comparisons reads one value of it, or is false (negated: true)
// where the trace ends before that value. Empty for anything else.
template <NodeType node>
static std::set<int_t> fixed_literal_steps(tref c) {
	using tau = tree<node>;
	std::set<int_t> steps;
	for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>)) {
		if (!is_io_initial<node>(v)) return {};
		steps.insert(get_max_initial<node>(trefs{ v }));
	}
	if (steps.empty()) return {};
	// `F([t >= k])`, `F([t > k])` and `G([t < k])`, `G([t <= k])`: whether
	// the trace reaches a step, the same at every step of the trace
	auto is_guard = [](tref n) {
		const auto& t = tau::get(n);
		const bool f = t.child_is(tau::wff_sometimes);
		if (!f && !t.child_is(tau::wff_always)) return false;
		const auto& b = tau::get(t[0].first());
		if (!b.child_is(tau::constraint)) return false;
		const auto& ctn = b[0];
		const bool num_left = ctn[0][0].is(tau::num);
		auto nt = ctn[0].value.nt;
		const bool lower = nt == (num_left ? tau::ctn_lteq : tau::ctn_gteq)
			|| nt == (num_left ? tau::ctn_lt : tau::ctn_gt);
		const bool upper = nt == (num_left ? tau::ctn_gteq : tau::ctn_lteq)
			|| nt == (num_left ? tau::ctn_gt : tau::ctn_lt);
		return f ? lower : upper;
	};
	subtree_map<node, tref> guards;
	for (tref g : tau::get(c).select_all(is_guard)) guards[g] = tau::_T();
	tref rest = guards.empty() ? c : rewriter::replace<node>(c, guards);
	const auto& r = tau::get(rest);
	if (r.find_top(is_child_temporal_quantifier<node>)
		|| r.find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::constraint) || t.child_is(tau::constraint); }))
		return {};
	return steps;
}

// Whether @p c reads no stream, no variable, no time and no temporal
// operator: a comparison of constants only, as `{ o1[t] = 0 }:tau = 0`,
// whose streams are the constant's own. It has one value at every step,
// as a literal at fixed steps has on the whole trace.
template <NodeType node>
static bool reads_no_stream_or_time(tref c) {
	using tau = tree<node>;
	const auto& t = tau::get(c);
	return !t.find_top(is_child<node, tau::io_var>)
		&& !t.find_top(is_child_temporal_quantifier<node>)
		&& !t.find_top([](tref n) {
			const auto& x = tau::get(n);
			return x.is(tau::constraint) || x.child_is(tau::constraint)
				|| x.is(tau::variable); });
}

/** @internal @copydoc ltl_skeleton_with_testers @endinternal */
// Build the LTL skeleton with temporal testers for past operators.
// Returns the skeleton string and the list of testers. The caller must:
//   1. Append the tester constraints to the skeleton
//   2. Add the tester state variables to the output props
//   3. Drive collect_all_step_guards(fm) via append_step_guard_drivers
template <NodeType node>
result<std::pair<std::string, std::vector<past_temporal_tester>>>
ltl_skeleton_with_testers(
    tref fm,
    const std::vector<std::pair<tref, std::string>>& atoms)
{
	using tau = tree<node>;
	result<std::pair<std::string, std::vector<past_temporal_tester>>> r;
	std::vector<past_temporal_tester> testers;
	// Each top-level conjunct is a clause of the specification, and the
	// safety engine enforces a clause from the deepest lookback it reads:
	// nothing of it is asked during that warm-up, not even a lookback-free
	// literal or a witness. The clause's skeleton is therefore shifted
	// whole by X^k, which the per-literal guards alone cannot express for
	// an until (its blocked witness would still demand the left arm). A
	// clause that reads no past starts at step 0, so an always beside a
	// sometimes with a lookback keeps its full reach. The normal form
	// distributes a conjunction over a disjunction, so the clauses are
	// read through the top-level disjunctions as well, each shifted by
	// its own lookback: `always A && (sometimes B || sometimes C)` keeps B
	// and C from step 0 whatever A reads, as it does before the
	// distribution.
	std::function<result<std::string>(tref, bool)> clauses =
		[&](tref n, bool top) -> result<std::string>
	{
		result<std::string> r;
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_parenthesis))
			return clauses(t[0].first(), top);
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
			const bool conj = t.child_is(tau::wff_and);
			const std::string op = conj ? " & " : " | ";
			std::string out;
			for (size_t i = 0; i < t[0].children_size(); ++i) {
				TAU_TRY(auto x, clauses(t[0].child(i), false));
				out += (i ? op : "") + x;
			}
			// the top-level conjunction is the skeleton, written bare
			return r.with_value(top && conj ? out : "(" + out + ")");
		}
		const int_t k = skeleton_clause_start<node>(n);
		// A literal at fixed steps in the always part holds at the steps it
		// names, warm-up included (rule 5 of "Lookback initialization"),
		// and is asked on a finite trace that ends before them, where a
		// read past the end makes its comparison false. A finite trace may
		// end within the warm-up, so the literal keeps an always of its own
		// from step 0 instead of the shift: it has one value on the whole
		// trace (fixed_literal_steps). So does a conjunct that reads no
		// stream and no time, a comparison of constants only: it has one
		// value at every step, and under the shift a trace that ends within
		// the warm-up never asked it (G ({ o1[t] = 0 }:tau = 0 && o3[t] =
		// o3[t-1]) was T, its conjunct F). Infinite traces reach every step,
		// and the shift asks it there.
		trefs fixed, rest;
		if (k > 0 && ltl_finite_decision && t.child_is(tau::wff_always)) {
			std::function<void(tref)> split = [&](tref c) {
				const auto& ct = tau::get(c);
				if (ct.child_is(tau::wff_parenthesis))
					return split(ct[0].first());
				if (ct.child_is(tau::wff_and)) {
					for (size_t i = 0; i < ct[0].children_size(); ++i)
						split(ct[0].child(i));
					return;
				}
				(fixed_literal_steps<node>(c).empty()
					&& !reads_no_stream_or_time<node>(c) ? rest : fixed)
					.push_back(c);
			};
			split(t[0].first());
		}
		std::string held;
		tref shifted = n;
		if (!fixed.empty()) {
			TAU_TRY(held, skeleton_str_with_testers<node>(
				tau::build_wff_always(tau::build_wff_and(fixed)),
				atoms, testers));
			if (rest.empty()) return r.with_value("(" + held + ")");
			shifted = tau::build_wff_always(tau::build_wff_and(rest));
			held += " & ";
		}
		TAU_TRY(auto cs, skeleton_str_with_testers<node>(shifted, atoms,
			testers));
		// Spot's `X` is the weak next of LTLf: a trace may end before it. A
		// clause that cannot hold past the end needs its witness inside the
		// trace, so it takes the strong one.
		const std::string_view next = ltl_finite_decision
			&& value_past_trace_end<node>(shifted) == false ? "X[!](" : "X(";
		return r.with_value("(" + held + nested_next(cs, k, next) + ")");
	};
	TAU_TRY(std::string skel, clauses(fm, true));
	return r.with_value(std::make_pair(std::move(skel), std::move(testers)));
}

/** @internal @copydoc append_tester_constraints @endinternal */
// For each tester appends ` & !state_var & G(X(state_var) <-> transition)`,
// with `->` for `<->` where the tester is bounded from one side. The state
// tracks an S, for a T the S of the negations: its polarity is the T's
// flipped. By induction over the steps and the nesting, every operand then
// stays on the side its own polarity needs.
inline void append_tester_constraints(
    std::string& skeleton,
    const std::vector<past_temporal_tester>& testers, bool exact)
{
	for (const auto& t : testers) {
		// Initial condition: state_var starts false (strong past semantics)
		skeleton += " & !" + t.state_var;
		const std::string next = "X(" + t.state_var + ")";
		const int tracked = t.negate_output ? -t.polarity : t.polarity;
		// DFA transition
		if (exact || !t.reads_future || tracked == 0)
			skeleton += " & G(" + next + " <-> " + t.transition + ")";
		else if (tracked < 0)
			skeleton += " & G(" + t.transition + " -> " + next + ")";
		else skeleton += " & G(" + next + " -> " + t.transition + ")";
	}
}

// ── input / output classification ─────────────────────────────────────────────

/** @internal @copydoc is_pure_input_atom @endinternal */
// No io_var of `atom` classifies as an output under io_var_direction.
template <NodeType node>
bool is_pure_input_atom(tref atom) {
	// a proposition of constants is the system's: it chose them before
	// step 0
	if (is_constant_proposition<node>(atom)) return false;
	return !cached_find_top<node>(atom, [](tref n) {
		return io_var_direction<node>(n) == 2; });
}

/** @internal @copydoc atom_has_any_input @endinternal */
// True if the formula contains any io_var that is an input variable.
// Symmetric to is_pure_input_atom (which checks for absence of output vars).
template <NodeType node>
bool atom_has_any_input(tref atom) {
	return cached_find_top<node>(atom, [](tref n) {
		return io_var_direction<node>(n) == 1; });
}

/** @internal @copydoc has_program_set_stream @endinternal */
template <NodeType node>
bool has_program_set_stream(tref fm) {
	using tau = tree<node>;
	return cached_find_top<node>(fm, [](tref n) {
		return tau::get(n).is(tau::io_var)
			&& is_program_set_stream(get_var_name<node>(n)); });
}

} // namespace idni::tau_lang
