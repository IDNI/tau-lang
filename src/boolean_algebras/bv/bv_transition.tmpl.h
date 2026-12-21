// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef IDNI_TAU_BV_TRANSITION_TMPL_H
#define IDNI_TAU_BV_TRANSITION_TMPL_H

namespace idni::tau_lang {

template<NodeType node>
std::optional<bv_transition> bv_transition::compile(tref spec) {
	using T = tree<node>;
	if (!spec || pack_widening_active<node>()) return {};
	auto shape = [](const T& t, size_t symbol, size_t arity) {
		return t.is(symbol) && t.children_size() == arity;
	};
	const auto& root = T::get(spec);
	if (!shape(root, T::spec, 1) || !shape(root[0], T::main, 1)) return {};
	bv_transition p;
	auto typed = [&](const T& t) {
		auto type = t.get_ba_type();
		if (!is_bv_type_family<node>(type)) return false;
		auto w = get_bv_width<node>(type);
		if (!w.has_value() || !w.value() || w.value() > 64) return false;
		if (!p.bits) {
			p.bits = w.value();
			p.mask = ~word(0) >> (64-p.bits);
		}
		return p.bits == w.value();
	};
	auto literal = [&](const T& t) -> std::optional<word> {
		if (!(t.is_ba_constant() || t.is(T::bf_f) || t.is(T::bf_t)) || !typed(t))
			return {};
		auto s = bv_case_split_detail::bits_of<node>(t.get(), p.bits);
		if (!s) return {};
		word value = 0;
		for (char digit : *s) value = (value << 1) | word(digit == '1');
		return value;
	};
	auto stream = [&](const T& v, bool input) -> std::optional<std::string> {
		if (!shape(v, T::variable, 1) || !shape(v[0], T::io_var, 2)
			|| !shape(v[0][1], T::offset, 1) || !typed(v)
			|| io_var_direction<node>(v[0].get()) != (input ? 1u : 2u)) return {};
		const auto& name = get_var_name<node>(v.get());
		if (name.size() <= 1 || name[0] != (input ? 'i' : 'o')
			|| name.find_first_not_of("0123456789", 1) != std::string::npos) return {};
		return name;
	};
	auto now = [&](const T& t) {
		return shape(t, T::variable, 1) && get_var_name<node>(t.get()) == "t";
	};
	auto index = [](const auto& names, const auto& name) {
		return size_t(std::find(names.begin(), names.end(), name) - names.begin());
	};

	// Accept literal resets and one always-conditional in either order.
	// The parser can also place an implicit always around a reset.
	size_t budget = max_nodes, choices = 0;
	std::optional<tref> branch;
	std::vector<std::pair<tref, bool>> todo{{root[0].first(), false}};
	while (!todo.empty()) {
		if (!budget) return {};
		--budget;
		auto [ref, always] = todo.back();
		todo.pop_back();
		const auto& w = T::get(ref);
		if (!shape(w, T::wff, 1)) return {};
		const auto& t = w[0];
		if (shape(t, T::wff_and, 2)) {
			todo.emplace_back(t[1].get(), always);
			todo.emplace_back(t[0].get(), always);
		} else if (!always && shape(t, T::wff_always, 1)) {
			todo.emplace_back(t.first(), true);
		} else if (always && shape(t, T::wff_conditional, 3)) {
			if (branch) return {};
			branch = ref;
		} else {
			if (!always || !shape(t, T::bf_eq, 2) || !shape(t[0], T::bf, 1)
				|| !shape(t[1], T::bf, 1) || p.outputs.size() == max_names) return {};
			const auto& v = t[0][0];
			auto name = stream(v, false);
			if (!name || index(p.outputs, *name) != p.outputs.size()) return {};
			const auto& time = v[0][1][0];
			auto init = literal(t[1][0]);
			if (!init || !time.is_integer() || time.get_integer() != 0) return {};
			p.outputs.push_back(*name);
			p.seed.push_back(*init);
		}
	}
	if (!branch || p.outputs.empty()) return {};

	struct result { size_t slot; bool lag; };
	using cache = std::unordered_map<tref, result>;
	auto previous = [&](const T& t) -> std::optional<size_t> {
		auto name = stream(t, false);
		if (!name) return {};
		auto i = index(p.outputs, *name);
		const auto& off = t[0][1][0];
		if (i == p.outputs.size() || !shape(off, T::shift, 2) || !now(off[0])
			|| !off[1].is_num() || off[1].get_num() != 1) return {};
		return i;
	};
	auto expression = [&](auto&& self, const T& bf, cache& known, size_t depth)
		-> std::optional<result> {
		if (!budget || depth > 64 || !shape(bf, T::bf, 1)) return {};
		--budget;
		if (auto it = known.find(bf.get()); it != known.end()) return it->second;
		const auto& t = bf[0];
		auto save = [&](instruction inst, bool lag) {
			result r{p.code.size(), lag};
			p.code.push_back(inst);
			known.emplace(bf.get(), r);
			return r;
		};
		if (auto value = literal(t)) return save({op::literal, 0, 0, *value}, false);
		if (auto name = stream(t, true)) {
			if (!now(t[0][1][0])) return {};
			auto i = index(p.inputs, *name);
			if (i == max_names) return {};
			if (i == p.inputs.size()) p.inputs.push_back(*name);
			return save({op::input, i}, false);
		}
		if (auto i = previous(t)) return save({op::prev, *i}, true);
		if (t.children_size() != 2) return {};
		op code;
		if (t.is(T::bf_add)) code = op::add;
		else if (t.is(T::bf_sub)) code = op::sub;
		else if (t.is(T::bf_mul)) code = op::mul;
		else if (t.is(T::bf_div)) code = op::div;
		else if (t.is(T::bf_mod)) code = op::rem;
		else return {};
		auto a = self(self, t[0], known, depth+1);
		auto b = self(self, t[1], known, depth+1);
		if (!a || !b) return {};
		// For a literal 2^k the quotient selects the high bits and the
		// remainder selects the low k bits. Zero stays on the total path.
		const auto& right = p.code[b->slot];
		if (right.code == op::literal && std::has_single_bit(right.value)) {
			if (code == op::div)
				return save({op::shr, a->slot, 0, word(std::countr_zero(right.value))}, a->lag);
			if (code == op::rem)
				return save({op::low, a->slot, 0, right.value-1}, a->lag);
		}
		return save({code, a->slot, b->slot}, a->lag || b->lag);
	};

	auto conjuncts = [&](const T& head, auto visit) {
		trefs stack{head.get()};
		while (!stack.empty()) {
			if (!budget) return false;
			--budget;
			const auto& w = T::get(stack.back());
			stack.pop_back();
			if (!shape(w, T::wff, 1)) return false;
			const auto& t = w[0];
			if (shape(t, T::wff_and, 2)) {
				stack.push_back(t[1].get());
				stack.push_back(t[0].get());
			} else if (t.children_size() != 2 || !shape(t[0], T::bf, 1)
				|| !shape(t[1], T::bf, 1) || !visit(t)) return false;
		}
		return true;
	};
	auto emit_test = [&](const T& test, cache& known, std::vector<size_t>& jumps) {
		op cmp;
		if (test.is(T::bf_eq)) cmp = op::eq;
		else if (test.is(T::bf_neq)) cmp = op::ne;
		else if (test.is(T::bf_lt) || test.is(T::bf_gt)) cmp = op::lt;
		else if (test.is(T::bf_lteq) || test.is(T::bf_gteq)) cmp = op::le;
		else return false;
		// Discover inputs in source order before reversing a comparison.
		auto a = expression(expression, test[0], known, 0);
		auto b = expression(expression, test[1], known, 0);
		if (!a || !b) return false;
		if (test.is(T::bf_gt) || test.is(T::bf_gteq)) std::swap(a, b);
		jumps.push_back(p.code.size());
		p.code.push_back({cmp, a->slot, b->slot});
		return true;
	};
	auto emit_leaf = [&](const T& w, cache& known) {
		std::array<bool, max_names> assigned{};
		size_t count = 0;
		updates row;
		if (!conjuncts(w, [&](const T& eq) {
			if (!eq.is(T::bf_eq)) return false;
			const auto& v = eq[0][0];
			auto name = stream(v, false);
			if (!name || !now(v[0][1][0])) return false;
			auto i = index(p.outputs, *name);
			if (i == p.outputs.size() || assigned[i]) return false;
			assigned[i] = true;
			++count;
			// Validate even an identity assignment. Its value stays in
			// the state vector and needs neither a load nor a store.
			if (previous(eq[1][0]) == i) return true;
			auto rhs = expression(expression, eq[1], known, 0);
			if (!rhs || !rhs->lag) return false;
			row.emplace_back(i, rhs->slot);
			return true;
		}) || count != p.outputs.size()) return false;
		p.code.push_back({op::emit, p.leaves.size()});
		p.leaves.push_back(std::move(row));
		return true;
	};
	auto lower = [&](auto&& self, const T& w, cache known) -> bool {
		if (!budget || !shape(w, T::wff, 1)) return false;
		--budget;
		const auto& t = w[0];
		if (!shape(t, T::wff_conditional, 3)) return emit_leaf(w, known);
		if (++choices > max_tests) return false;
		// Only the true arm has evaluated every conjunct. The false arm
		// can reuse only the values known on entry to the guard.
		auto taken = known;
		std::vector<size_t> jumps;
		if (!conjuncts(t[0], [&](const T& test) {
			return emit_test(test, taken, jumps);
		})) return false;
		if (!self(self, t[1], std::move(taken))) return false;
		for (auto pc : jumps) p.code[pc].value = p.code.size();
		return self(self, t[2], std::move(known));
	};
	if (!lower(lower, T::get(*branch), {}) || p.code.size() > max_nodes) return {};

	// Only follow the initial false edges. Each candidate starts from
	// the empty cache and evaluates input == literal before any other
	// test. Jump to the *first* possible match and keep its ordinary
	// failure path, including later tests for the same tag.
	dispatch d;
	d.first.fill(max_nodes);
	size_t count = 0;
	while (d.fallback + 2 < p.code.size()) {
		auto pc = d.fallback;
		const auto& a = p.code[pc];
		const auto& b = p.code[pc+1];
		const auto& test = p.code[pc+2];
		if (a.code != op::input || (count && a.a != d.input)
			|| b.code != op::literal || b.value >= max_tests
			|| test.code != op::eq || test.a != pc || test.b != pc+1) break;
		d.input = a.a;
		if (d.first[b.value] == max_nodes) d.first[b.value] = pc;
		d.fallback = size_t(test.value);
		++count;
	}
	if (count >= 3) {
		for (auto& first : d.first) if (first == max_nodes) first = d.fallback;
		p.tags = d;
	}
	return p;
}

} // namespace idni::tau_lang
#endif
