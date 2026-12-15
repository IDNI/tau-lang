// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef IDNI_TAU_BV_RECURRENCE_TMPL_H
#define IDNI_TAU_BV_RECURRENCE_TMPL_H

namespace idni::tau_lang {

template<NodeType node>
std::optional<bv_recurrence> bv_recurrence::compile(tref spec) {
	return parse<node>(spec, nullptr);
}

template<NodeType node>
std::optional<bv_recurrence> bv_recurrence::parse(tref spec,
	std::vector<condition>* guard) {
	using T = tree<node>;
	auto shape = [](const T& t, size_t nt, size_t n) {
		return t.is(nt) && t.children_size() == n;
	};
	if (!spec || pack_widening_active<node>()) return {};
	const auto& root = T::get(spec);
	if (!shape(root, T::spec, 1) || !shape(root[0], T::main, 1)) return {};
	bv_recurrence p;
	auto typed = [&](const T& t) {
		auto type = t.get_ba_type();
		if (!is_bv_type_family<node>(type)) return false;
		auto w = get_bv_width<node>(type);
		if (!w.has_value() || !w.value() || w.value() > max_width) return false;
		if (!p.width) p.width = w.value();
		return p.width == w.value();
	};
	auto literal = [&](const T& t) -> std::optional<word> {
		if (!(t.is_ba_constant() || t.is(T::bf_f) || t.is(T::bf_t)) || !typed(t))
			return {};
		auto bits = bv_case_split_detail::bits_of<node>(t.get(), p.width);
		if (!bits || !valid(*bits, p.width)) return {};
		return word(*bits);
	};
	auto stream = [&](const T& t) {
		return shape(t, T::variable, 1) && shape(t[0], T::io_var, 2)
			&& shape(t[0][1], T::offset, 1);
	};
	auto numbered = [](const std::string& name, char prefix) {
		return name.size() > 1 && name[0] == prefix
			&& name.find_first_not_of("0123456789", 1) == std::string::npos;
	};

	// Collect all initializers first. A fixed equality may occur after
	// the transition that refers to it. G distributes over conjunction.
	size_t remaining = 4096;
	std::vector<std::pair<tref, bool>> pending{{root[0].first(), false}};
	trefs equations;
	std::optional<tref> branch;
	while (!pending.empty()) {
		if (!remaining) return {};
		--remaining;
		auto [ref, always] = pending.back();
		pending.pop_back();
		const auto& w = T::get(ref);
		if (!shape(w, T::wff, 1)) return {};
		const auto& t = w[0];
		if (shape(t, T::wff_and, 2)) {
			pending.emplace_back(t[1].get(), always);
			pending.emplace_back(t[0].get(), always);
			continue;
		}
		if (!always && shape(t, T::wff_always, 1)) {
			pending.emplace_back(t.first(), true);
			continue;
		}
		if (guard && always && shape(t, T::wff_conditional, 3)) {
			if (branch) return {};
			branch = t.get();
			continue;
		}
		if (!always || !shape(t, T::bf_eq, 2) || !shape(t[0], T::bf, 1)
			|| !shape(t[1], T::bf, 1)) return {};
		const auto& v = t[0][0];
		if (!stream(v) || !v[0][1][0].is_integer()) {
			if (equations.size() == max_vars) return {};
			equations.push_back(t.get());
			continue;
		}
		if (v[0][1][0].get_integer() != 0 || !typed(v)
			|| io_var_direction<node>(v[0].get()) != 2u) return {};
		const auto& name = get_var_name<node>(v.get());
		auto value = literal(t[1][0]);
		if (!numbered(name, 'o') || !value || p.seed.size() == max_vars
			|| !p.state_ids.emplace(name, p.seed.size()).second) return {};
		p.seed.push_back(*value);
	}
	const size_t n = p.seed.size();
	if (!n || (guard && (!branch || !equations.empty()))) return {};

	auto now = [&](const T& t) {
		return shape(t, T::variable, 1) && get_var_name<node>(t.get()) == "t";
	};
	auto column = [&](const T& v) -> std::optional<size_t> {
		if (!stream(v) || !typed(v)) return {};
		const auto& off = v[0][1][0];
		const auto& name = get_var_name<node>(v.get());
		auto direction = io_var_direction<node>(v[0].get());
		if (direction == 1u && numbered(name, 'i') && now(off)) {
			auto i = p.input_ids.try_emplace(name, p.input_ids.size()).first->second;
			if (i >= max_vars) return {};
			return 2*n + i;
		}
		auto it = p.state_ids.find(name);
		if (direction != 2u || it == p.state_ids.end()) return {};
		if (now(off)) return it->second;
		if (shape(off, T::shift, 2) && now(off[0]) && off[1].is_num()
			&& off[1].get_num() == 1) return n + it->second;
		return {};
	};

	// Accumulate lhs - rhs in [current | lagged | inputs | constant].
	auto add = [&](auto&& self, row& r, const T& bf, word scale, size_t depth,
		bool previous_only = false) -> bool {
		if (!remaining || depth > 64 || !shape(bf, T::bf, 1)) return false;
		--remaining;
		const auto& t = bf[0];
		if (auto c = literal(t)) {
			r.back() = r.back() + scale * *c;
			return true;
		}
		if (auto i = column(t)) {
			if (previous_only && *i < n) return false;
			r[*i] = r[*i] + scale;
			return true;
		}
		if (t.children_size() != 2 || !shape(t[0], T::bf, 1)
			|| !shape(t[1], T::bf, 1)) return false;
		if (t.is(T::bf_mul)) {
			for (size_t k : {0u, 1u})
				if (auto c = literal(t[k][0]))
					return self(self, r, t[1-k], scale * *c, depth+1, previous_only);
			return false;
		}
		if (!t.is(T::bf_add) && !t.is(T::bf_sub)) return false;
		return self(self, r, t[0], scale, depth+1, previous_only) &&
			self(self, r, t[1], t.is(T::bf_add) ? scale : word() - scale,
				depth+1, previous_only);
	};
	if (guard) {
		// Exactly G(test ? simultaneous update : hold). Check the
		// entire false branch, including coverage and multiplicity.
		const auto& choice = T::get(*branch);
		auto conjuncts = [&](const T& root, auto visit) {
			trefs todo{root.get()};
			while (!todo.empty()) {
				if (!remaining) return false;
				--remaining;
				const auto& w = T::get(todo.back());
				todo.pop_back();
				if (!shape(w, T::wff, 1)) return false;
				const auto& t = w[0];
				if (shape(t, T::wff_and, 2)) {
					todo.push_back(t[1].get());
					todo.push_back(t[0].get());
				} else if (t.children_size() != 2 || !shape(t[0], T::bf, 1)
					|| !shape(t[1], T::bf, 1) || !visit(t)) return false;
			}
			return true;
		};
		std::array<bool, max_vars> held{};
		if (!conjuncts(choice[2], [&](const T& t) {
			if (!t.is(T::bf_eq)) return false;
			auto a = column(t[0][0]), b = column(t[1][0]);
			if (!a || !b || *a >= n || *b != *a+n || held[*a]) return false;
			held[*a] = true;
			return true;
		})) return {};
		for (size_t i = 0; i < n; ++i) if (!held[i]) return {};
		if (!conjuncts(choice[1], [&](const T& t) {
			if (!t.is(T::bf_eq) || equations.size() == n) return false;
			equations.push_back(t.get());
			return true;
		})) return {};
		if (!conjuncts(choice[0], [&](const T& t) {
			if (guard->size() == max_vars) return false;
			relation op;
			if (t.is(T::bf_eq)) op = relation::eq;
			else if (t.is(T::bf_neq)) op = relation::ne;
			else if (t.is(T::bf_lt) || t.is(T::bf_gt)) op = relation::lt;
			else if (t.is(T::bf_lteq) || t.is(T::bf_gteq)) op = relation::le;
			else return false;
			const size_t first = t.is(T::bf_gt) || t.is(T::bf_gteq);
			row a(2*n+max_vars+1), b(a.size());
			if (!add(add, a, t[first], word(1), 0, true)
				|| !add(add, b, t[1-first], word(1), 0, true)) return false;
			guard->push_back({op, std::move(a), std::move(b)});
			return true;
		})) return {};
	}
	if (equations.size() != n) return {};
	for (auto eq : equations) {
		auto& r = p.step.emplace_back(2*n + max_vars + 1);
		const auto& t = T::get(eq);
		if (!add(add, r, t[0], word(1), 0)
			|| !add(add, r, t[1], word() - word(1), 0)) return {};
	}
	const auto end = row::difference_type(2*n + p.input_ids.size());
	for (auto& r : p.step) r.erase(r.begin()+end, r.end()-1);
	if (guard) for (auto& test : *guard)
		for (auto r : {&test.lhs, &test.rhs}) {
			r->erase(r->begin()+end, r->end()-1);
			r->erase(r->begin(), r->begin()+row::difference_type(n));
		}
	if (!p.solve()) return {};
	return p;
}

} // namespace idni::tau_lang
#endif
