// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "fixpoint_route.h"
#include "ltl_aba.h"

namespace idni::tau_lang {

namespace fixpoint_route_detail {

template <NodeType node>
tref peel(tref n) {
	using tau = tree<node>;
	while (tau::get(n).child_is(tau::wff_parenthesis))
		n = tau::get(n)[0].first();
	return n;
}

// The conjuncts of @p fm, in order, with their parentheses peeled.
template <NodeType node>
trefs conjuncts(tref fm) {
	using tau = tree<node>;
	trefs out;
	for (trefs todo{ fm }; !todo.empty(); ) {
		tref n = peel<node>(todo.back());
		todo.pop_back();
		if (const auto& t = tau::get(n); t.child_is(tau::wff_and)) {
			todo.push_back(t[0].second());
			todo.push_back(t[0].first());
		} else out.push_back(n);
	}
	return out;
}

template <NodeType node>
bool has_temporal_operator(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top([](tref x) {
		return is_temporal_quantifier<node>(x)
			|| tau::get(x).is(tau::wff_once)
			|| tau::get(x).is(tau::wff_historically);
	}) != nullptr;
}

// A formula over fixed positions: no temporal operator, no time constraint
// and no stream read at a relative step.
template <NodeType node>
bool is_fixed_conjunct(tref n) {
	using tau = tree<node>;
	if (has_temporal_operator<node>(n)
		|| tau::get(n).find_top(is<node, tau::constraint>)) return false;
	for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>))
		if (!is_io_initial<node>(v)) return false;
	return true;
}

enum class part_kind { always, sometimes, recurring, fixed };

// The kind and the body of the statement @p n, or nullopt when it is none
// of the route's.
template <NodeType node>
std::optional<std::pair<part_kind, tref>> read_part(tref n) {
	using tau = tree<node>;
	n = peel<node>(n);
	const auto& t = tau::get(n);
	auto body_ok = [](tref b) { return !has_temporal_operator<node>(b); };
	if (t.child_is(tau::wff_sometimes)) {
		tref b = t[0].first();
		if (!body_ok(b)) return std::nullopt;
		return std::make_pair(part_kind::sometimes, b);
	}
	if (t.child_is(tau::wff_always)) {
		tref b = peel<node>(t[0].first());
		if (const auto& bt = tau::get(b); bt.child_is(tau::wff_sometimes)) {
			tref g = bt[0].first();
			if (!body_ok(g)) return std::nullopt;
			return std::make_pair(part_kind::recurring, g);
		}
		if (!body_ok(b)) return std::nullopt;
		return std::make_pair(part_kind::always, t[0].first());
	}
	if (is_fixed_conjunct<node>(n))
		return std::make_pair(part_kind::fixed, n);
	return std::nullopt;
}

} // namespace fixpoint_route_detail

/** @internal @copydoc fixpoint_route_shape @endinternal */
template <NodeType node>
std::optional<fixpoint_shape<node>> fixpoint_route_shape(tref fm) {
	using tau = tree<node>;
	using namespace fixpoint_route_detail;
	if (!fm || ltl_finite_routing() || has_program_set_stream<node>(fm))
		return std::nullopt;
	fixpoint_shape<node> s;
	// Sorts the parts of one side; false when one is not of the route.
	auto side = [](tref f, trefs& always, trefs& fixed, trefs& sometimes,
		trefs& recurring)
	{
		for (tref c : conjuncts<node>(f)) {
			auto p = read_part<node>(c);
			if (!p) return false;
			switch (p->first) {
			case part_kind::always:    always.push_back(p->second); break;
			case part_kind::sometimes: sometimes.push_back(p->second); break;
			case part_kind::recurring: recurring.push_back(p->second); break;
			case part_kind::fixed:     fixed.push_back(p->second); break;
			}
		}
		return true;
	};
	trefs outside;
	for (tref c : conjuncts<node>(fm)) {
		if (!tau::get(c).child_is(tau::wff_imply)) {
			outside.push_back(c);
			continue;
		}
		// one implication only: two make a Streett condition
		if (s.implication) return std::nullopt;
		s.implication = true;
		const auto& t = tau::get(c);
		if (!side(t[0].first(), s.assume_always, s.assume_fixed,
				s.assume_sometimes, s.assume_recurring)
			|| !side(t[0].second(), s.guarantee_always,
				s.guarantee_fixed, s.guarantee_sometimes,
				s.guarantee_recurring))
			return std::nullopt;
	}
	for (tref c : outside) {
		auto p = read_part<node>(c);
		if (!p) return std::nullopt;
		if (!s.implication) {
			switch (p->first) {
			case part_kind::always:
				s.guarantee_always.push_back(p->second); break;
			case part_kind::sometimes:
				s.guarantee_sometimes.push_back(p->second); break;
			case part_kind::recurring:
				s.guarantee_recurring.push_back(p->second); break;
			case part_kind::fixed:
				s.guarantee_fixed.push_back(p->second); break;
			}
			continue;
		}
		// Beside an implication a goal would be a second Streett pair.
		if (p->first == part_kind::always) s.hard_always.push_back(p->second);
		else if (p->first == part_kind::fixed)
			s.hard_fixed.push_back(p->second);
		else return std::nullopt;
	}
	return s;
}

} // namespace idni::tau_lang
