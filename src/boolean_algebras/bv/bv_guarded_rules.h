// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef IDNI_TAU_BV_GUARDED_RULES_H
#define IDNI_TAU_BV_GUARDED_RULES_H

#include "boolean_algebras/bv/bv_ba.h"
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace idni::tau_lang {

/** Current-step assignments over unsigned bit vectors. Compile a successfully
 * parsed get_spec_as_written tree. No tree references survive compilation.
 * A refusal gives no verdict. A conflict gives an input and two zero-based
 * conjunct positions. Values are exact-width binary strings, MSB first.
 */
class bv_guarded_rules {
public:
	using fields = std::map<std::string, std::string>;
	struct conflict {
		size_t first, second;
		fields inputs;
		std::string output, left, right;
	};

	template <NodeType node>
	static std::optional<bv_guarded_rules> compile(tref spec);

	const std::optional<conflict>& disagreement() const { return failure; }

	/// All and only the forced outputs. An inactive implication has no
	/// opinion. Never execute a conflicting rulebook, even on a quiet input.
	/// An optional projection still validates the complete input record.
	std::optional<fields> evaluate(const fields& event,
		std::optional<std::string_view> only = {}) const {
		if (failure || event.size() != inputs.size()) return {};
		values v(inputs.size());
		for (auto& [name, s] : inputs) {
			auto it = event.find(name);
			if (it == event.end() || it->second.size() != s.width
				|| it->second.find_first_not_of("01") != std::string::npos)
				return {};
			v[s.id] = it->second;
		}
		fields answer;
		auto emit = [&](const rule& r) {
			const auto& e = code[r.root];
			if (e.kind == op::copy) answer.emplace(r.output, v[e.a]);
			else if (auto p = demand(r.root, v)) answer.emplace(r.output, *p);
		};
		if (only) {
			auto p = by_output.find(*only);
			if (p == by_output.end()) return {};
			for (size_t i : p->second) emit(rules[i]);
		} else for (auto& r : rules) emit(r);
		return answer;
	}

private:
	bv_guarded_rules() = default;

	struct slot { size_t id, width; };
	using values = std::vector<std::string_view>;
	enum class op { compare, relation, both, either, negate, assign, when, choose, copy };
	struct expr {
		op kind;
		size_t a = 0, b = 0, c = 0;
		std::string bits = {};
	};
	struct rule {
		std::string output;
		size_t begin, root;
	};
	std::map<std::string, slot> inputs;
	std::vector<expr> code;
	std::vector<rule> rules;
	std::map<std::string, std::vector<size_t>, std::less<>> by_output;
	std::optional<conflict> failure;

	bool test(size_t i, const values& v) const {
		auto& e = code[i];
		switch (e.kind) {
			case op::both: return test(e.a, v) && test(e.b, v);
			case op::either: return test(e.a, v) || test(e.b, v);
			case op::negate: return !test(e.a, v);
			default: {
				// The three bits of the comparison mask mean <, =, >.
				int cmp = v[e.a].compare(e.kind == op::relation
					? v[e.c] : std::string_view(e.bits));
				return e.b & (cmp < 0 ? 1 : cmp == 0 ? 2 : 4);
			}
		}
	}

	const std::string* demand(size_t i, const values& v) const {
		auto& e = code[i];
		if (e.kind == op::assign) return &e.bits;
		if (test(e.a, v)) return demand(e.b, v);
		return e.kind == op::when ? nullptr : demand(e.c, v);
	}

	using partition = std::map<size_t, std::set<std::string, std::less<>>>;
	using groups = std::map<size_t, std::set<size_t>>;
	void cuts(const rule& r, partition& axes, groups& linked,
		const std::vector<size_t>& widths) const {
		for (size_t i = r.begin; i <= r.root; ++i) {
			auto& e = code[i];
			if (e.kind == op::relation) {
				linked[widths[e.a]].insert({e.a, e.c});
				continue;
			}
			if (e.kind != op::compare) continue;
			auto& axis = axes[e.a];
			if (axis.empty()) axis.emplace(e.bits.size(), '0');
			// Insert just the places where the truth value changes:
			// < to = at the literal, = to > at a non-wrapping successor.
			size_t changes = e.b ^ (e.b >> 1);
			if (changes & 1) axis.insert(e.bits);
			if (changes & 2)
				if (auto next = bv_case_split_detail::succ(e.bits))
					axis.insert(std::move(*next));
		}
	}

	// Literal tests induce intervals. For k related inputs of one width,
	// preserve the rank of each distinct value *inside* its interval. At
	// most k representatives per interval suffice even for a strict chain.
	static bool refine(partition& axes, const groups& linked, size_t limit) {
		for (auto& [width, ids] : linked) {
			std::set<std::string, std::less<>> points;
			points.emplace(width, '0');
			for (size_t id : ids) points.merge(axes[id]);
			auto fits = [&] {
				size_t left = limit;
				for (size_t i = 0; i < ids.size() && left; ++i) left /= points.size();
				return left != 0;
			};
			if (!fits()) return false;
			auto cuts = points;
			for (auto& base : cuts) {
				auto x = base;
				for (size_t rank = 1; rank < ids.size(); ++rank) {
					auto y = bv_case_split_detail::succ(x);
					if (!y || !points.insert(*y).second) break;
					if (!fits()) return false;
					x = std::move(*y);
				}
			}
			for (size_t id : ids) axes[id] = points;
		}
		return true;
	}

	// Check only pairs writing the same output. In reverse source order
	// the first conflict is exactly the pair left by forward deletion.
	bool check() {
		size_t remaining = 1u << 20;
		std::vector<size_t> widths(inputs.size());
		for (auto& [name, s] : inputs) widths[s.id] = s.width;
		values v(inputs.size());
		for (size_t i = rules.size(); i-- > 0;) {
			auto& a = rules[i];
			auto& peers = by_output[a.output];
			for (size_t j : peers) {
				auto& b = rules[j];
				// A pass-through output is admitted only on its own.
				if (code[a.root].kind == op::copy || code[b.root].kind == op::copy)
					return false;
				size_t cost = (a.root - a.begin + 1) + (b.root - b.begin + 1);
				if (cost > remaining) return false;
				partition axes;
				groups linked;
				cuts(a, axes, linked, widths);
				cuts(b, axes, linked, widths);
				if (!refine(axes, linked, remaining / cost)) return false;
				for (auto& [id, axis] : axes) {
					if (cost > remaining / axis.size()) return false;
					cost *= axis.size();
					v[id] = *axis.begin();
				}
				remaining -= cost;
				// Mixed radix traversal avoids recursion on the input count.
				for (;;) {
					auto l = demand(a.root, v), r = demand(b.root, v);
					if (l && r && *l != *r) {
						fields event;
						for (auto& [name, s] : inputs)
							event[name] = axes.contains(s.id)
								? std::string(v[s.id]) : std::string(s.width, '0');
						failure = conflict{i, j, std::move(event), a.output, *l, *r};
						return true;
					}
					auto p = axes.begin();
					for (; p != axes.end(); ++p) {
						auto& [id, axis] = *p;
						auto next = axis.upper_bound(v[id]);
						if (next != axis.end()) { v[id] = *next; break; }
						v[id] = *axis.begin();
					}
					if (p == axes.end()) break;
				}
				for (auto& [id, axis] : axes) v[id] = {};
			}
			peers.push_back(i);
		}
		return true;
	}
};

template <NodeType node>
std::optional<bv_guarded_rules> bv_guarded_rules::compile(tref spec) {
	using T = tree<node>;
	auto shape = [](const T& t, size_t nt, size_t n) {
		return t.is(nt) && t.children_size() == n;
	};
	if (!spec) return {};
	const auto& s = T::get(spec);
	if (!shape(s, T::spec, 1) || !shape(s[0], T::main, 1)
		|| !shape(s[0][0], T::wff, 1) || !shape(s[0][0][0], T::wff_always, 1))
		return {};

	bv_guarded_rules plan;
	std::map<std::string, size_t> outputs;
	size_t remaining = 32768, literal_bits = 1u << 23;
	auto current = [&](const T& v) {
		return shape(v, T::variable, 1) && shape(v[0], T::io_var, 2)
			&& shape(v[0][1], T::offset, 1)
			&& shape(v[0][1][0], T::variable, 1)
			&& get_var_name<node>(v[0][1][0].get()) == "t";
	};
	auto input = [&](const std::string& name, size_t width) -> std::optional<size_t> {
		if (!name.starts_with("i") || outputs.contains(name)) return {};
		auto p = plan.inputs.try_emplace(name, plan.inputs.size(), width).first;
		if (p->second.width != width) return {};
		return p->second.id;
	};
	// A guard is Boolean. In a branch only an assignment or a further
	// conditional/implication is legal. All leaves write the same output.
	auto read = [&](auto&& self, const T& w, std::string& out, bool guard,
		size_t depth) -> std::optional<size_t> {
		if (!remaining || depth > 96 || !shape(w, T::wff, 1)) return {};
		--remaining;
		const auto& t = w[0];
		auto append = [&](expr e) {
			plan.code.push_back(std::move(e));
			return plan.code.size() - 1;
		};
		if (guard && shape(t, T::wff_neg, 1)) {
			auto a = self(self, t[0], out, true, depth+1);
			if (!a) return {};
			return append({op::negate, *a});
		}
		if (guard && (shape(t, T::wff_and, 2) || shape(t, T::wff_or, 2))) {
			auto a = self(self, t[0], out, true, depth+1);
			auto b = self(self, t[1], out, true, depth+1);
			if (!a || !b) return {};
			return append({t.is(T::wff_and) ? op::both : op::either, *a, *b});
		}
		if (!guard && (shape(t, T::wff_imply, 2) || shape(t, T::wff_conditional, 3))) {
			auto a = self(self, t[0], out, true, depth+1);
			auto b = self(self, t[1], out, false, depth+1);
			if (!a || !b) return {};
			if (t.is(T::wff_imply)) return append({op::when, *a, *b});
			auto c = self(self, t[2], out, false, depth+1);
			if (!c) return {};
			return append({op::choose, *a, *b, *c});
		}
		size_t mask;
		switch (t.value.nt) {
			case T::bf_lt:   mask = 1; break;
			case T::bf_eq:   mask = 2; break;
			case T::bf_lteq: mask = 3; break;
			case T::bf_gt:   mask = 4; break;
			case T::bf_neq:  mask = 5; break;
			case T::bf_gteq: mask = 6; break;
			default: return {};
		}
		if (t.children_size() != 2 || !shape(t[0], T::bf, 1)
			|| !shape(t[1], T::bf, 1)) return {};
		const auto& v = t[0][0];
		const auto& k = t[1][0];
		if (!current(v) || io_var_direction<node>(v[0].get()) != (guard ? 1u : 2u))
			return {};
		auto type = v.get_ba_type();
		if (!is_bv_type_family<node>(type) || k.get_ba_type() != type) return {};
		auto width = get_bv_width<node>(type);
		if (!width.has_value() || width.value() > 4096) return {};
		auto& name = get_var_name<node>(v.get());
		if (!name.starts_with(guard ? "i" : "o")) return {};
		if (!guard) {
			if (mask != 2 || (!out.empty() && out != name) || plan.inputs.contains(name))
				return {};
			if (outputs.emplace(name, width.value()).first->second != width.value())
				return {};
			out = name;
			if (depth == 0 && current(k) && io_var_direction<node>(k[0].get()) == 1) {
				auto id = input(get_var_name<node>(k.get()), width.value());
				if (!id) return {};
				return append({op::copy, *id});
			}
		}
		if (guard && current(k) && io_var_direction<node>(k[0].get()) == 1) {
			auto a = input(name, width.value());
			auto b = input(get_var_name<node>(k.get()), width.value());
			if (!a || !b) return {};
			return append({op::relation, *a, mask, *b});
		}
		if (!k.is_ba_constant() || width.value() > literal_bits) return {};
		literal_bits -= width.value();
		auto bits = bv_case_split_detail::bits_of<node>(k.get(), width.value());
		if (!bits) return {};
		if (!guard) return append({op::assign, 0, 0, 0, std::move(*bits)});
		auto id = input(name, width.value());
		if (!id) return {};
		return append({op::compare, *id, mask, 0, std::move(*bits)});
	};
	// A large flat conjunction may have a deep left spine.
	trefs pending{s[0][0][0].first()};
	while (!pending.empty()) {
		auto& w = T::get(pending.back());
		pending.pop_back();
		if (!remaining || !shape(w, T::wff, 1)) return {};
		if (shape(w[0], T::wff_and, 2)) {
			--remaining;
			pending.push_back(w[0].second());
			pending.push_back(w[0].first());
			continue;
		}
		std::string name;
		auto begin = plan.code.size();
		auto root = read(read, w, name, false, 0);
		if (!root) return {};
		plan.rules.push_back({std::move(name), begin, *root});
	}
	if (!plan.check()) return {};
	return plan;
}

} // namespace idni::tau_lang

#endif
