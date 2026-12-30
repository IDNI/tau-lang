// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_tau_operators.tmpl.h
 * @brief Template implementations for so_tau_operators.h.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_TAU_OPERATORS_TMPL_H__
#define __IDNI__TAU__SECOND_ORDER__SO_TAU_OPERATORS_TMPL_H__
#include "so_tau_operators.h"
#include "so_written.h"

namespace idni::tau_lang::second_order {

namespace detail {

/// The algebras of the operators and their atoms.
template <NodeType node>
struct typed_constants : closed_terms<node, true>, algebras {
	using tau = tree<node>;
	using base = closed_terms<node, true>;
	using base::type_of, base::sorts;
	typed_constants() {
		this->table.resize(2);
		this->sids.resize(2);
	}
	sid sort_of(size_t type) {
		for (sid s = 0; s < sorts.size(); ++s) if (sorts[s].type == type) return s;
		const sid s = static_cast<sid>(sorts.size());
		sorts.push_back({ type });
		sorts[s].ids.emplace(tau::_0(type), 0);
		sorts[s].ids.emplace(tau::_1(type), 1);
		return s;
	}
	sid of_constant(cid c) override { return this->sid_of(c); }
	bool is_atomless(sid s) override {
		return pack_type_is_atomless<node>(type_of(s)); }
	unsigned atoms(sid s) override {
		return static_cast<unsigned>(pack_modular_width<node>(type_of(s))); }
	cid atom(sid s, unsigned p) override {
		std::string bits(atoms(s), '0');
		bits[bits.size() - 1 - p] = '1'; // most significant first
		return this->add(pack_modular_constant<node>(type_of(s), bits), s);
	}
};

/// The operators of a formula over several algebras, for the translation.
template <NodeType node>
struct operator_symbols {
	using tau = tree<node>;
	/// An operator: its variable of the range, and its kind.
	struct link { tref range; opkind kind; };

	/// @p written has the names that variables had before they were renamed.
	explicit operator_symbols(const std::map<std::string, std::string>& written)
		: written(written) {}
	typed_constants<node> C;
	const std::map<std::string, std::string>& written;
	subtree_map<node, link> operators;   // by the variable of the domain
	subtree_set<node> ranges;

	static bool is_algebra(size_t type) {
		return pack_type_is_atomless<node>(type)
			|| pack_modular_width<node>(type) > 0;
	}
	/// The order of numbers is not the algebra's, but for bv[1].
	static bool reads_order(tref, size_t type) {
		return pack_modular_width<node>(type) <= 1
			&& tau::get(get_ba_type_tree<node>(type)).get_string() != "int";
	}
	static bool is_atom(tref w) { return is_operator_atom<node>(w); }
	/// The call in an operator's atom: 0 for h(t), 1 for its value.
	static tref part(tref atom, size_t i) {
		const trefs parts = call_arguments<node>(tau::get(atom)[0].first());
		if (parts.size() != 2 || !tau::get(parts[i]).child_is(tau::bf_ref))
			return nullptr;
		return tau::get(parts[i])[0].first();
	}
	/// Records the operators applied in @p n; the type of one that is not
	/// between Boolean algebras is returned.
	std::optional<size_t> read_operators(tref n) {
		for (tref a : tau::get(n).select_all(is_operator_atom<node>)) {
			tref in = part(a, 0), out = part(a, 1);
			tref h = in ? applied_variable<node>(in) : nullptr;
			tref r = out ? applied_variable<node>(out) : nullptr;
			if (!h || !r) continue;
			for (tref v : { h, r })
				if (const size_t type = tau::get(v).get_ba_type();
					!is_algebra(type) || !pack_ends_order<node>(type))
						return type;
			const std::string kind = tau::get(tau::get(a)[0].first())[0]
				.get_string();
			r = tau::trim_right_sibling(r);
			operators.try_emplace(tau::trim_right_sibling(h), link{ r,
				kind == apply_hemi ? opkind::hemi : kind == apply_hom
					? opkind::hom : opkind::xhemi });
			ranges.insert(r);
		}
		return {};
	}

	std::string name_of(tref v) const {
		std::string name = get_var_name<node>(v);
		if (auto it = written.find(name); it != written.end()) name = it->second;
		// a part of an operator is named after it
		if (const size_t i = name.find('@'); i && i != std::string::npos)
			name.resize(i);
		// a number is printed so
		return is_bound_var_name(name) ? "b" + name : name;
	}
	vid new_variable(ir& g, tref v) {
		const sid s = C.sort_of(tau::get(v).get_ba_type());
		if (auto h = operators.find(v); h != operators.end())
			return g.new_op(name_of(v), h->second.kind, s,
				C.sort_of(tau::get(h->second.range).get_ba_type()));
		const vid x = g.new_var(name_of(v));
		g.vars[x].sort = s;
		return x;
	}
};

/// @p n with every bound variable whose name another binder or a free variable
/// has renamed; @p written has the names that the text gave to some and gets those
/// that the new ones stand for.
template <NodeType node>
tref binders_apart(tref n, size_t& names,
	std::map<std::string, std::string>& written)
{
	using tau = tree<node>;
	std::set<std::string> taken;
	for (tref v : trefs(get_free_vars<node>(n)))
		taken.insert(get_var_name<node>(v));
	auto rename = [&](tref x) -> tref {
		tref v = bound_variable<node>(x);
		if (!v) return x;
		const std::string name = get_var_name<node>(v);
		if (taken.insert(name).second) return x;
		const std::string apart = "b@" + std::to_string(++names);
		auto it = written.find(name);
		written.emplace(apart, it == written.end() ? name : it->second);
		return with_binder_named<node>(x, apart);
	};
	// From the outside in: equal subformulas are one node, and only once the
	// quantifiers around two of them have names of their own do they differ
	// where one witness cannot serve both.
	subtree_unordered_map<node, tref> memo;
	std::function<tref(tref)> rec = [&](tref x) -> tref {
		x = tau::trim_right_sibling(x);
		if (!tau::get(x).has_child()) return x;
		if (auto it = memo.find(x); it != memo.end()) return it->second;
		tref y = rename(x);
		trefs ch;
		bool same = true;
		for (tref c : tau::get(y).children()) {
			ch.push_back(rec(c));
			same = same && ch.back() == tau::trim_right_sibling(c);
		}
		return memo[x] = same ? y : tau::get(tau::get(y).value, ch);
	};
	return rec(n);
}

/// An operator left in the tree need not have a name in the translation.
inline std::string operator_message(const std::optional<operator_refusal>& refusal = {}) {
	if (!refusal || refusal->why == operator_refusal::reason::unread)
		return (refusal ? "the operator " + refusal->op : "an operator")
			+ " is applied in a part of its scope that is not read as a formula "
			"over Boolean algebras, so its quantifier cannot be eliminated";
	const auto& why = *refusal;
	return "the operator " + why.op + " is applied to an argument with "
		+ why.var + ", which is bound by all within the scope of "
		+ why.op + " (by ex, where " + why.op + " is bound by all), and the "
		"algebra of the arguments has infinitely many elements. Formulas of "
		"this shape are undecidable in general. Bind it outside the "
		"quantifier over " + why.op + ", or take a finite algebra for the "
		"arguments, as in " + why.op + ":hemi<bv[4],sbf>";
}

/// The quantifier @p n without operators.
template <NodeType node>
result<tref> eliminate_operators_in(tref n, size_t& names) {
	using tau = tree<node>;
	result<tref> r;
	// A term binder pushed through an order-preserving map can now
	// bind the function in its argument. Read that table before the
	// operator translation, which treats applications as opaque.
	if (tau::get(n).find_top(is_functional_quantifier<node>)) {
		TAU_TRY(n, resolve_values<node>(n));
	}
	std::map<std::string, std::string> written = names_as_written<node>(n);
	n = binders_apart<node>(tau::trim_right_sibling(n), names, written);
	translation<node, operator_symbols<node>> tr(written, names);
	if (auto type = tr.read_operators(n); type) {
		r.error(code::type_error, "an operator is a map between Boolean "
			"algebras: " + ba_types<node>::name_or_invalid(*type) + " is "
			+ (operator_symbols<node>::is_algebra(*type)
				? "a type of numbers, take bv[n] for their bits" : "none"));
		return r;
	}
	operator_eliminator e(tr.g, tr.C);
	const auto psi = e.run(tr.formula(n));
	if (!psi) return r.with_error(code::unsupported_operation,
		operator_message(e.refused));
	TAU_LOG_METHOD << "Operators eliminated: one direction " << e.st.direction
		<< ", values " << e.st.values << " (" << e.st.selectors
		<< " with selectors), types " << e.st.types << ", columns "
		<< e.st.columns << ", places " << e.st.places;
	tref out = tr.back(*psi);
	if (has_operator<node>(out))
		return r.with_error(code::unsupported_operation, operator_message());
	return r.with_value(out);
}

// An open formula has no polarity for a graph axiom. Project the
// observed columns of each finite hom onto disjoint images. If an atom
// is missing it can take the rest of one. Otherwise the last image
// must take it. Every assignment coming from a hom is unchanged.
template <NodeType node>
tref open_hom_columns(tref phi) {
	using tau = tree<node>;
	using pass = constant_operator_pass<node>;
	// Lexicographic order of one-hot words is the order of at_atoms.
	std::map<std::string, std::map<std::string_view, tref>> columns;
	for (tref y : tau::get(phi).select_all([](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::bf) && t.child_is(tau::variable)
			&& t[0].child_is(tau::uconst_name);
	})) {
		auto image = pass::read_image(tau::get(y).first());
		if (!image || !image->column || pass::operator_name(image->type) != apply_hom)
			continue;
		const auto word = image->argument;
		if (std::ranges::count(word, '1') != 1) continue;
		columns[image->name].emplace(word, tau::trim_right_sibling(y));
	}
	use_hooks_guard<node> off(false);
	subtree_map<node, tref> values;
	for (const auto& [_, at] : columns) {
		tref rest = nullptr;
		const bool full = at.size() == at.begin()->first.size() - 2;
		for (const auto& [word, y] : at) {
			const bool last = word == at.rbegin()->first;
			if (last && full) {
				values.emplace(y, rest ? rest : tau::_1(tau::get(y).get_ba_type()));
				break;
			}
			if (rest) values.emplace(y, tau::build_bf_and(rest, y));
			if (last) break;
			tref no = tau::build_bf_neg(y);
			rest = rest ? tau::build_bf_and(rest, no) : no;
		}
	}
	return values.empty() ? phi : rewriter::replace<node>(phi, values);
}

} // namespace detail

template <NodeType node>
result<tref> name_operator_images(tref phi, typename tree<node>::facts_place place,
	const chosen_hemis& maps) {
	using tau = tree<node>;
	result<tref> r;
	// Substitution gives the arguments, but this may still be a round,
	// a literal, or a subformula. None of those chooses an operator.
	auto deferred = [](tref x) {
		const auto* s = detail::ref_symbol<node>(x);
		return s && (is_constant_operator(*s) || is_adjacent_call(*s));
	};
	if (phi && tau::get(phi).find_top(deferred)) {
		use_hooks_guard<node> off(false);
		const scoped_value highlighting{ pretty_printer_highlighting, false };
		const scoped_value indenting{ pretty_printer_indenting, false };
		const print_read_back_types_scope read_back;
		detail::constant_operator_pass<node> p;
		const tref written = phi;
		bool images = false;
		auto restore = [&](tref n) {
			const auto& t = tau::get(n);
			// Calls that could get a function or operator from a rule
			// were resolved before expansion. The rest are elements.
			if (t.is(tau::bf)) return p.resolve_adjacent(n);
			if (!t.is(tau::bf_ref) || !is_constant_operator<node>(t.first())) return n;
			images = true;
			return detail::constant_operator_pass<node>::as_written(t.first());
		};
		phi = post_order<node>(phi).apply_unique(restore);
		if (!images) return r.with_value(phi);
		p.defer_facts = true;
		p.read_kinds(phi, true);
		if (p.error) return r.with_error(code::type_error, *p.error);
		for (const auto& [name, map] : maps)
			if (p.constants.contains(name)) p.note_operator(name, map.type->get(), &map);
		if (p.error) return r.with_error(code::type_error, *p.error);
		phi = p.replaced(phi);
		if (p.error) return r.with_error(code::type_error, *p.error);
		// In the ordinary case only typed image variables were made.
		if (std::ranges::none_of(p.constants, [](const auto& entry) {
			return entry.second.atoms || entry.second.moving; })
			&& !tau::get(phi).find_top(is<node, tau::op_call>))
			return r.with_value(phi);
		if (std::ranges::any_of(p.constants, [](const auto& entry) {
			return entry.second.moving; })) {
			phi = p.with_facts(phi, place);
			if (p.error) return r.with_error(code::type_error, *p.error);
		}
		TAU_TRY(phi, link_operators<node>(phi));
		auto& defs = definitions<node>::instance();
		phi = infer_ba_types<node>(phi, defs.get_global_scope(), defs.get_definition_heads(),
			{ .use_defaults = true, .diagnostics = &r.report(), .comparisons_wait = true }).first;
		if (!phi) return r.with_error(code::type_error,
			"the arguments and values of the constant operator have incompatible types");
		TAU_TRY(phi, define_steps<node>(phi));
		if (auto* run = choosing_operators<node>;
			run && !run->written && place == tau::facts_place::conjunct) {
			for (const auto& [name, k] : p.constants) if (k.step || k.prescribed)
				run->maps.emplace(name, chosen_hemi{ tau::geth(k.type),
					k.step ? tau::geth(k.step) : htref{},
					k.prescribed ? tau::geth(k.prescribed) : htref{} });
			if (!run->maps.empty()) run->written = tau::geth(written);
		}
	}
	return r.with_value(phi);
}

template <NodeType node>
result<tref> eliminate_operators(tref phi,
	std::optional<typename tree<node>::facts_place> question) {
	using tau = tree<node>;
	result<tref> r;
	// A function parameter can now have been replaced by a constant.
	if (tref flat = constant_functions_as_elements<node>(phi); flat != phi) {
		TAU_TRY(phi, define_steps<node>(flat));
	}
	TAU_TRY(phi, name_operator_images<node>(phi, question.value_or(tau::facts_place::refused)));
	if (question == tau::facts_place::refused && !tau_constant_body_depth && phi) {
		// Check for columns in the same walk that finds operator atoms.
		bool operators = false;
		if (tau::get(phi).find_top([&](tref x) {
			operators |= is_operator_atom<node>(x);
			return is_uconst<node>(x) && tau::get(x).get_string().contains("(@hom:#b");
		})) {
			phi = detail::open_hom_columns<node>(phi);
			operators = has_operator<node>(phi);
		}
		if (!operators) return r.with_value(phi);
	} else if (!has_operator<node>(phi)) return r.with_value(phi);
	// `F [t >= k]`, step k exists, stands beside a comparison that reads step k
	// over finite traces (guard_reads_outside_trace). It holds no variable, so it
	// is a part like any other that is not read.
	auto over_time = [](tref n) {
		const auto& t = tau::get(n);
		return is_temporal_quantifier<node>(n) && !(t.is(tau::wff_sometimes)
			&& tau::get(t.first()).child_is(tau::constraint)); };
	return detail::eliminate_blocks<node>(phi, std::move(r), has_operator<node>,
		over_time, detail::eliminate_operators_in<node>);
}

template <NodeType node>
result<tref> eliminate_operators(tref phi) {
	return eliminate_operators<node>(phi, std::nullopt);
}

template <NodeType node>
result<tref> operator_domain(tref n, bool premise, const trefs& chosen,
	const chosen_hemis& maps) {
	using tau = tree<node>;
	using pass = detail::constant_operator_pass<node>;
	result<tref> r;
	if (!holds_operator_value<node>(n) && chosen.empty() && maps.empty()) return r.with_value(n);
	use_hooks_guard<node> off(false);
	pass p;
	for (const auto& [name, map] : maps) p.note_operator(name, map.type->get(), &map);
	trefs pending{ n };
	pending.insert(pending.end(), chosen.begin(), chosen.end());
	subtree_unordered_set<node> seen;
	subtree_map<node, tref> fixed;
	// Only a variable at this depth counts. A quoted specification
	// has a graph of its own. An argument can itself name an image.
	for (size_t i = 0; i < pending.size(); ++i) {
		for (tref v : tau::get(pending[i]).select_all([](tref x) {
			const auto& t = tau::get(x);
			return t.is(tau::variable) && t.child_is(tau::uconst_name);
		})) {
			if (!seen.insert(v).second) continue;
			const auto& var = tau::get(v);
			const auto& key = var[0].get_string();
			const auto id = var.get_ba_type();
			if (auto row = constant_corner::read(key)) {
				p.note_function(row->name, row->kind, row->bits.size(), id);
				continue;
			}
			auto image = pass::read_image(v);
			if (!image) {
				if (maps.contains(key)) return r.with_error(code::type_error,
					"the update uses the operator " + pass::shown(key) + " as an element");
				continue;
			}
			const auto& name = image->name;
			if (!image->type || !id || is_untyped<node>(id)) return r.with_error(code::type_error,
				"the algebra of the operator " + pass::shown(name) + " is unknown");
			p.note_operator(name, image->type);
			if (p.error) return r.with_error(code::type_error, *p.error);
			auto& k = p.constants.at(name);
			// Columns of a finite hemi or xhemi are independent.
			if (k.independent_columns()) continue;
			tref arg = nullptr;
			auto& cache = pass::arguments();
			if (auto it = cache.find(v); it != cache.end()) arg = it->second;
			else {
				const auto text = pass::image_key(image->argument, true);
				if (text.empty()) return r.with_error(code::type_error, "invalid operator image");
				const auto domain = pass::type_id(k.domain);
				if (text.starts_with("#b") && pack_modular_width<node>(domain) == text.size() - 2)
					arg = pack_modular_constant<node>(domain, text.substr(2));
				else {
					typename tau::get_options opts{ .parse = { .start = tau::bf },
						.reget_with_hooks = false };
					TAU_TRY(arg, tau::get("(" + text + ") & 1:" + pass::type_text(k.domain), opts));
				}
				cache.emplace(v, arg);
			}
			pending.push_back(arg);
			const tref y = tau::get_typed(tau::bf, v, id);
			// A block determines the image outright. Giving the player
			// a fresh constant and a law fixing its value would also put
			// that law in the specification quoted after the revision.
			if (k.step) fixed.emplace(y, p.value(y, name, k, arg));
			else k.at.emplace_back(arg, y);
		}
	}
	if (p.error) return r.with_error(code::type_error, *p.error);
	if (p.constants.empty()) return r.with_value(n);
	tref says = nullptr;
	const auto some = pass::free_name(n);
	for (auto& [name, k] : p.constants) {
		// After simplification a hom may have only part of its
		// partition left. Ask for an extension of those pairs.
		if (k.atoms != k.at.size()) k.atoms = 0;
		const tref prescribed = k.prescribed
			? detail::with_name<node>(k.prescribed, "h@" + name, some) : nullptr;
		if (tref fact = pass::fact(k, some, prescribed)) says = pass::both(says, fact);
	}
	if (!says && fixed.empty()) return r.with_value(n);
	if (!tau::get(n).is(tau::wff)) return r.with_error(code::type_error,
		"the graph of a constant operator needs a formula to decide");
	auto with_domain = [&](tref facts) {
		if (!facts) return n;
		return premise ? tau::build_wff_imply(facts, n) : tau::build_wff_and(n, facts);
	};
	if (!fixed.empty()) {
		// An image can occur inside the argument of a second image,
		// including one whose graph is still to be extended. Each
		// substitution exposes only strictly smaller arguments.
		says = with_domain(says);
		for (size_t i = 0; i < fixed.size(); ++i) {
			const tref before = says;
			says = rewriter::replace<node>(says, fixed);
			if (before == says) break;
		}
	}
	TAU_TRY(says, link_operators<node>(says));
	says = infer_ba_types<node>(says, nullptr, nullptr,
		{ .use_defaults = true, .diagnostics = &r.report(), .comparisons_wait = true }).first;
	if (!says) return r.with_error(code::type_error,
		"the arguments and values of the constant operator have incompatible types");
	if (!fixed.empty()) { TAU_TRY(says, define_steps<node>(says)); }
	TAU_TRY(says, eliminate_operators<node>(says));
	says = canonize_quantifier_ids<node>(says);
	return r.with_value(fixed.empty() ? with_domain(says) : says);
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_TAU_OPERATORS_TMPL_H__
