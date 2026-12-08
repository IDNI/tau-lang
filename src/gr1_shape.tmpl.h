// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// recognize_gr1: the specifications the GR(1) engine takes, and the
// monitors that keep the past their guarantees read.

#include "gr1.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "gr1_shape"

namespace idni::tau_lang {

namespace gr1_detail {

template <NodeType node>
tref peel(tref n) {
	using tau = tree<node>;
	while (tau::get(n).child_is(tau::wff_parenthesis))
		n = tau::get(n)[0].first();
	return n;
}

template <NodeType node>
bool temporal_free(tref n) {
	return !tree<node>::get(n).find_top(is_temporal_quantifier<node>);
}

template <NodeType node>
trefs io_vars_in(tref n) {
	return tree<node>::get(n).select_top(is_child<node, tree<node>::io_var>);
}

// The deepest lookback of the streams @p n reads at t.
template <NodeType node>
int_t lookback_of(tref n) {
	int_t k = 0;
	for (tref v : io_vars_in<node>(n))
		if (!is_io_initial<node>(v))
			k = std::max(k, get_io_var_shift<node>(v));
	return k;
}

// The stream positions of @p n at fixed steps, and at t.
template <NodeType node>
std::pair<bool, bool> reads_of(tref n) {
	bool fixed = false, relative = false;
	for (tref v : io_vars_in<node>(n))
		(is_io_initial<node>(v) ? fixed : relative) = true;
	return { fixed, relative };
}

// The operand of a sometimes clause @p n, when its body is temporal-free.
template <NodeType node>
tref sometimes_body(tref n) {
	using tau = tree<node>;
	n = peel<node>(n);
	if (!tau::get(n).child_is(tau::wff_sometimes)) return nullptr;
	tref b = tau::trim2(n);
	return temporal_free<node>(b) ? b : nullptr;
}

// p and q of a response body `p -> F q` (also `!p || F q`).
template <NodeType node>
std::optional<std::pair<tref, tref>> response_of(tref body) {
	using tau = tree<node>;
	body = peel<node>(body);
	const auto& t = tau::get(body);
	if (t.child_is(tau::wff_imply)) {
		tref p = t[0].first(), q = sometimes_body<node>(t[0].second());
		if (q && temporal_free<node>(p)) return std::make_pair(p, q);
		return std::nullopt;
	}
	if (t.child_is(tau::wff_or)) {
		tref a = t[0].first(), b = t[0].second();
		for (int k = 0; k < 2; ++k, std::swap(a, b))
			if (tref q = sometimes_body<node>(b);
				q && temporal_free<node>(a))
					return std::make_pair(
						tau::build_wff_neg(a), q);
	}
	return std::nullopt;
}

// A body that holds at every step: its literals at fixed steps go to
// @p initial, the rest to @p always. False when a conjunct mixes both.
template <NodeType node>
bool split_fixed_steps(tref body, trefs& always, trefs& initial) {
	for (tref c : get_cnf_wff_clauses<node>(body)) {
		auto [fixed, relative] = reads_of<node>(c);
		if (fixed && relative) return false;
		(fixed ? initial : always).push_back(c);
	}
	return true;
}

template <NodeType node>
tref conj(const trefs& fs) {
	using tau = tree<node>;
	tref r = tau::_T();
	for (tref f : fs) r = tau::build_wff_and(r, f);
	return r;
}

// A monitor m with `m[t] != 0 <-> next(m[t-1] != 0, body)`, updated from
// step `start` on and pinned at the step before.
struct monitor_plan {
	std::string name;
	bool pending;    // _gp: (prev || p) && !q; otherwise seen: prev || g
	tref p, q;       // seen: q is g, p unused
	int_t start;     // the clause's own start: no step before counts
};

} // namespace gr1_detail

/** @internal @copydoc recognize_gr1 @endinternal */
template <NodeType node>
result<std::optional<gr1_shape<node>>> recognize_gr1(tref fm) {
	using tau = tree<node>;
	using namespace gr1_detail;
	result<std::optional<gr1_shape<node>>> r;
	LOG_TRACE << "recognize_gr1/fm: " << LOG_FM(fm);
	auto refuse = [&](const char* why) {
		LOG_DEBUG << "Not a GR(1) shape: " << why;
		return r.with_value(std::nullopt);
	};
	if (!fm) return refuse("no formula");
	if (tau::get(fm).find_top(is<node, tau::constraint>))
		return refuse("a time constraint");
	if (tau::get(fm).find_top(is<node, tau::ref>))
		return refuse("an unresolved symbol");
	if (tau::get(fm).find_top(is_uconst<node>))
		return refuse("an uninterpreted constant");
	if (has_ctl_star_operators<node>(fm))
		return refuse("a CTL* operator");
	for (tref v : io_vars_in<node>(fm)) {
		const std::string name = get_var_name<node>(v);
		if (is_program_set_stream(name)) return refuse("a program-set stream");
		if (name.size() > 2 && name.starts_with("_g"))
			return refuse("a stream named as a GR(1) monitor");
	}
	if (tau::get(fm).find_top([](tref n) {
		const auto& t = tree<node>::get(n);
		return t.is(tree<node>::wff_until) || t.is(tree<node>::wff_release)
			|| t.is(tree<node>::wff_weak_until)
			|| t.is(tree<node>::wff_since)
			|| t.is(tree<node>::wff_trigger); }))
		return refuse("an operator beyond G and F");

	trefs always_part, initial, guarantees;
	std::vector<monitor_plan> plans;
	// the lookbacks of the G statements, which start the always part
	int_t always_start = 0;
	bool has_temporal = false;
	for (tref c0 : get_cnf_wff_clauses<node>(fm)) {
		tref c = peel<node>(c0);
		if (tau::get(c).equals_T()) continue;
		if (temporal_free<node>(c)) {
			// a bare conjunct is an always statement (README rule 1)
			if (!split_fixed_steps<node>(c, always_part, initial))
				return refuse("a conjunct mixes fixed steps and t");
			always_start = std::max(always_start, lookback_of<node>(c));
			continue;
		}
		has_temporal = true;
		if (tref g = sometimes_body<node>(c)) {
			if (reads_of<node>(g).first)
				return refuse("a sometimes body at a fixed step");
			plans.push_back({ "", false, nullptr, g, lookback_of<node>(g) });
			continue;
		}
		if (!tau::get(c).child_is(tau::wff_always))
			return refuse("a top-level clause neither G nor F");
		tref body = peel<node>(tau::trim2(c));
		always_start = std::max(always_start, lookback_of<node>(body));
		// the always statements may arrive joined in one G
		for (tref part0 : get_cnf_wff_clauses<node>(body)) {
			tref part = peel<node>(part0);
			if (temporal_free<node>(part)) {
				if (!split_fixed_steps<node>(part, always_part,
					initial))
						return refuse("a G body mixes fixed "
							"steps and t");
				continue;
			}
			if (tref g = sometimes_body<node>(part)) {
				if (reads_of<node>(g).first)
					return refuse("a G F body at a fixed step");
				guarantees.push_back(g);
				continue;
			}
			if (auto pq = response_of<node>(part)) {
				if (reads_of<node>(pq->first).first
					|| reads_of<node>(pq->second).first)
						return refuse("a response at a fixed "
							"step");
				plans.push_back({ "", true, pq->first, pq->second,
					-1 });
				continue;
			}
			return refuse("a G body that is no safety, G F or "
				"response");
		}
	}
	if (!has_temporal) return refuse("no temporal clause");

	gr1_shape<node> shape;
	const size_t mtype = get_ba_type_id<node>(bool_carrier_type<node>());
	auto set = [](tref var) { return tau::build_bf_neq_0(var); };
	auto unset = [](tref var) { return tau::build_bf_eq_0(var); };
	shape.clauses.push_back({ conj<node>(always_part), always_start });
	size_t seen = 0, pending = 0;
	for (auto& m : plans) {
		// a response is a G statement: it starts with the always part
		if (m.start < 0) m.start = always_start;
		m.name = m.pending ? "_gp" + std::to_string(pending++)
			: "_gf" + std::to_string(seen++);
		tref name = tau::build_var_name(m.name);
		tref now = build_out_var_at_t<node>(name, mtype, "t");
		tref prev = build_out_var_at_t_minus<node>(name, 1, mtype, "t");
		tref was = set(prev);
		tref next = m.pending
			? tau::build_wff_and(tau::build_wff_or(was, m.p),
				tau::build_wff_neg(m.q))
			: tau::build_wff_or(was, m.q);
		tref reads = m.pending ? tau::build_wff_and(m.p, m.q) : m.q;
		const int_t from = std::max<int_t>({ lookback_of<node>(reads),
			m.start, 1 });
		shape.clauses.push_back({ tau::build_wff_equiv(set(now), next),
			from });
		// The value at the step before the first update: what the update
		// gives with the monitor unset, when that step counts.
		tref first = build_out_var_at_n<node>(name, from - 1, mtype);
		tref pin = unset(first);
		if (from - 1 >= m.start) {
			tref at = m.pending ? tau::build_wff_and(m.p,
				tau::build_wff_neg(m.q)) : m.q;
			TAU_TRY(tref v, fm_at_time_point<node>(at,
				io_vars_in<node>(at), from - 1));
			pin = tau::build_wff_equiv(set(first), v);
		}
		initial.push_back(pin);
		shape.monitors.push_back(tau::trim(now));
		guarantees.push_back(m.pending ? unset(now) : set(now));
	}
	shape.guarantees = std::move(guarantees);
	shape.initial = conj<node>(initial);
	trefs bodies;
	for (const auto& c : shape.clauses) bodies.push_back(c.body);
	shape.safety = conj<node>(bodies);
	subtree_set<node> seen_vars;
	auto collect = [&](tref f) {
		for (tref v : io_vars_in<node>(f))
			if (!is_io_initial<node>(v) && seen_vars.insert(v).second)
				shape.io_vars.push_back(v);
	};
	collect(shape.safety);
	for (tref g : shape.guarantees) collect(g);
	for (tref a : shape.assumptions) collect(a);
	// a stream read at fixed steps only is quantified at its steps too
	std::set<std::string> names;
	for (tref v : shape.io_vars) names.insert(get_var_name<node>(v));
	for (tref v : io_vars_in<node>(shape.initial)) {
		if (!names.insert(get_var_name<node>(v)).second) continue;
		tref name = get_var_name_node<node>(v);
		const size_t type = tau::get(v).get_ba_type();
		shape.io_vars.push_back(tau::trim(tau::get(v)[0].is_input_variable()
			? build_in_var_at_t<node>(name, type, "t")
			: build_out_var_at_t<node>(name, type, "t")));
	}
	LOG_DEBUG << "GR(1) shape: " << shape.guarantees.size()
		<< " guarantees, " << shape.monitors.size() << " monitors, safety "
		<< LOG_FM(shape.safety);
	LOG_TRACE << "recognize_gr1/safety: " << LOG_FM(shape.safety);
	return r.with_value(std::move(shape));
}

} // namespace idni::tau_lang
