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

// The deepest lookback of the streams @p n reads at t. A lag on a
// program-set stream, such as a frozen constant, gives no warm-up: its
// value was chosen before the step.
template <NodeType node>
int_t lookback_of(tref n) {
	int_t k = 0;
	for (tref v : io_vars_in<node>(n))
		if (!is_io_initial<node>(v)
			&& !is_program_set_stream(get_var_name<node>(v)))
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
// the first step that counts on and pinned at the step before.
struct monitor_plan {
	enum kind_t { seen, pending, held } kind = seen;
	tref p = nullptr, q = nullptr;  // pending: p, q; seen: q; held: q
	int_t start = 0;  // the clause's own start: no step before counts
	trefs fixed;      // held: literals at fixed steps that join its pin
};

// One side of `A -> G`, or the whole formula: a conjunction of always
// statements, G F, F and responses.
struct gr1_side {
	trefs always;       // the always part
	trefs fixed;        // literals at fixed steps
	int_t start = 0;    // the deepest lookback of the G statements
	trefs recurrences;  // the bodies of G F
	std::vector<monitor_plan> plans;  // F and responses
	bool temporal = false;
};

template <NodeType node>
std::optional<gr1_side> read_side(tref fm, bool responses,
	std::string& why)
{
	using tau = tree<node>;
	gr1_side side;
	auto refuse = [&](const char* w) { why = w; return std::nullopt; };
	for (tref c0 : get_cnf_wff_clauses<node>(fm)) {
		tref c = peel<node>(c0);
		if (tau::get(c).equals_T()) continue;
		if (temporal_free<node>(c)) {
			// a bare conjunct is an always statement (README rule 1)
			if (!split_fixed_steps<node>(c, side.always, side.fixed))
				return refuse("a conjunct mixes fixed steps and t");
			side.start = std::max(side.start, lookback_of<node>(c));
			continue;
		}
		side.temporal = true;
		if (tref g = sometimes_body<node>(c)) {
			if (reads_of<node>(g).first)
				return refuse("a sometimes body at a fixed step");
			monitor_plan m; m.kind = monitor_plan::seen;
			m.q = g, m.start = lookback_of<node>(g);
			side.plans.push_back(m);
			continue;
		}
		if (!tau::get(c).child_is(tau::wff_always))
			return refuse("a clause neither G nor F");
		tref body = peel<node>(tau::trim2(c));
		side.start = std::max(side.start, lookback_of<node>(body));
		// the always statements may arrive joined in one G
		for (tref part0 : get_cnf_wff_clauses<node>(body)) {
			tref part = peel<node>(part0);
			if (temporal_free<node>(part)) {
				if (!split_fixed_steps<node>(part, side.always,
					side.fixed))
						return refuse("a G body mixes fixed "
							"steps and t");
				continue;
			}
			if (tref g = sometimes_body<node>(part)) {
				if (reads_of<node>(g).first)
					return refuse("a G F body at a fixed step");
				side.recurrences.push_back(g);
				continue;
			}
			auto pq = responses ? response_of<node>(part) : std::nullopt;
			if (!pq) return refuse("a G body that is no safety, G F "
				"or response");
			if (reads_of<node>(pq->first).first
				|| reads_of<node>(pq->second).first)
					return refuse("a response at a fixed step");
			monitor_plan m; m.kind = monitor_plan::pending;
			m.p = pq->first, m.q = pq->second, m.start = -1;
			side.plans.push_back(m);
		}
	}
	// a response is a G statement: it starts with the always part
	for (auto& m : side.plans) if (m.start < 0) m.start = side.start;
	return side;
}

// The negation of @p n, pushed through F, G, && and ||; nullptr when @p n
// has another temporal operator.
template <NodeType node>
tref negate_temporal(tref n) {
	using tau = tree<node>;
	n = peel<node>(n);
	if (temporal_free<node>(n)) return tau::build_wff_neg(n);
	const auto& t = tau::get(n);
	if (t.child_is(tau::wff_sometimes) || t.child_is(tau::wff_always)) {
		tref body = negate_temporal<node>(tau::trim2(n));
		if (!body) return nullptr;
		return t.child_is(tau::wff_sometimes)
			? tau::build_wff_always(body) : tau::build_wff_sometimes(body);
	}
	if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
		tref a = negate_temporal<node>(t[0].first());
		tref b = negate_temporal<node>(t[0].second());
		if (!a || !b) return nullptr;
		return t.child_is(tau::wff_and) ? tau::build_wff_or(a, b)
			: tau::build_wff_and(a, b);
	}
	if (t.child_is(tau::wff_neg)) return t[0].first();
	return nullptr;
}

template <NodeType node>
void disjuncts_of(tref n, trefs& out) {
	using tau = tree<node>;
	n = peel<node>(n);
	if (tau::get(n).child_is(tau::wff_or)) {
		disjuncts_of<node>(tau::get(n)[0].first(), out);
		disjuncts_of<node>(tau::get(n)[0].second(), out);
	} else out.push_back(n);
}

// The candidate readings of @p fm as `A -> G`: written so, or a
// disjunction, one disjunct G and the negation of the others A (the form
// the realizability target arrives in).
template <NodeType node>
std::vector<std::pair<tref, tref>> implications_of(tref fm) {
	using tau = tree<node>;
	std::vector<std::pair<tref, tref>> found;
	fm = peel<node>(fm);
	const auto& t = tau::get(fm);
	if (t.child_is(tau::wff_imply)) {
		found.emplace_back(t[0].first(), t[0].second());
		return found;
	}
	trefs ds;
	disjuncts_of<node>(fm, ds);
	if (ds.size() < 2) return found;
	for (size_t g = 0; g < ds.size(); ++g) {
		tref a = tau::_T();
		bool ok = true;
		for (size_t k = 0; k < ds.size() && ok; ++k) {
			if (k == g) continue;
			tref na = negate_temporal<node>(ds[k]);
			if (!na) ok = false;
			else a = tau::build_wff_and(a, na);
		}
		if (ok) found.emplace_back(a, ds[g]);
	}
	return found;
}

} // namespace gr1_detail

/** @internal @copydoc recognize_gr1 @endinternal */
template <NodeType node>
result<std::optional<gr1_shape<node>>> recognize_gr1(tref fm) {
	using tau = tree<node>;
	using namespace gr1_detail;
	result<std::optional<gr1_shape<node>>> r;
	LOG_TRACE << "recognize_gr1/fm: " << LOG_FM(fm);
	auto refuse = [&](const std::string& why) {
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
		// a frozen uninterpreted constant is the one program-set stream
		// taken
		if (is_program_set_stream(name) && !name.starts_with("w_psc"))
			return refuse("a program-set stream");
		if (name.size() > 2 && name.starts_with("_g"))
			return refuse("a stream named as a GR(1) monitor");
		// the witnesses of a CTL* reduction keep the route they have
		if (name.starts_with("w_") && !name.starts_with("w_psc"))
			return refuse("a CTL* witness stream");
	}
	if (tau::get(fm).find_top([](tref n) {
		const auto& t = tree<node>::get(n);
		return t.is(tree<node>::wff_until) || t.is(tree<node>::wff_release)
			|| t.is(tree<node>::wff_weak_until)
			|| t.is(tree<node>::wff_since)
			|| t.is(tree<node>::wff_trigger); }))
		return refuse("an operator beyond G and F");

	std::string why;
	std::optional<gr1_side> as, gs;
	// Every reading means the same under the plain implication; the
	// strict one keeps the safety of A, so a reading whose A has a safety
	// part is taken first.
	for (const auto& [a, g] : implications_of<node>(fm)) {
		if (temporal_free<node>(a)) continue;
		auto sa = read_side<node>(a, false, why);
		auto sg = sa ? read_side<node>(g, true, why) : std::nullopt;
		if (!sa || !sg) continue;
		const bool safety = !sa->always.empty() || !sa->fixed.empty();
		if (!as || safety) as = std::move(sa), gs = std::move(sg);
		if (safety) break;
	}
	if (!gs) {
		if (!(gs = read_side<node>(fm, true, why))) return refuse(why);
		if (!gs->temporal) return refuse("no temporal clause");
	}
	const bool implication = as.has_value();
	const bool strict = implication && gr1_implication_param == "strict";

	gr1_shape<node> shape;
	const size_t mtype = get_ba_type_id<node>(bool_carrier_type<node>());
	auto set = [](tref var) { return tau::build_bf_neq_0(var); };
	auto unset = [](tref var) { return tau::build_bf_eq_0(var); };
	trefs initial, guarantees, assumptions;
	size_t count[3] = { 0, 0, 0 };
	// a literal at a fixed step after the step a monitor's pin names
	bool late_literal = false;
	// Adds the monitor of @p m; its name says what it watches.
	auto add_monitor = [&](monitor_plan m, const char* prefix,
		bool numbered) -> result<tref>
	{
		result<tref> r;
		std::string name = prefix;
		if (numbered) name += std::to_string(count[m.kind]++);
		tref n = tau::build_var_name(name);
		tref now = build_out_var_at_t<node>(n, mtype, "t");
		tref was = set(build_out_var_at_t_minus<node>(n, 1, mtype, "t"));
		tref next, reads, first_value;
		switch (m.kind) {
		case monitor_plan::seen:
			next = tau::build_wff_or(was, m.q), reads = m.q,
			first_value = m.q;
			break;
		case monitor_plan::pending:
			next = tau::build_wff_and(tau::build_wff_or(was, m.p),
				tau::build_wff_neg(m.q));
			reads = tau::build_wff_and(m.p, m.q);
			first_value = tau::build_wff_and(m.p, tau::build_wff_neg(m.q));
			break;
		case monitor_plan::held:
			next = tau::build_wff_and(was, m.q), reads = m.q,
			first_value = m.q;
			break;
		}
		const int_t from = std::max<int_t>({ lookback_of<node>(reads),
			m.start, 1 });
		shape.clauses.push_back({ tau::build_wff_equiv(set(now), next),
			from });
		// The value at the step before the first update: what the update
		// gives with the monitor unset (held: set), when that step counts.
		tref first = build_out_var_at_n<node>(n, from - 1, mtype);
		tref v = m.kind == monitor_plan::held ? tau::_T() : tau::_F();
		if (from - 1 >= m.start) {
			TAU_TRY(v, fm_at_time_point<node>(first_value,
				io_vars_in<node>(first_value), from - 1));
		}
		for (tref l : m.fixed) {
			if (get_max_initial<node>(io_vars_in<node>(l)) > from - 1)
				late_literal = true;
			v = tau::build_wff_and(v, l);
		}
		initial.push_back(tau::build_wff_equiv(set(first), v));
		shape.monitors.push_back(tau::trim(now));
		return r.with_value(now);
	};

	// the user's always part
	tref held = nullptr;   // _gh[t], the environment's safety held so far
	if (implication && (!as->always.empty() || !as->fixed.empty())) {
		monitor_plan m; m.kind = monitor_plan::held;
		m.q = conj<node>(as->always), m.start = as->start, m.fixed = as->fixed;
		TAU_TRY(held, add_monitor(m, "_gh", false));
		assumptions.push_back(set(held));
	}
	tref kept = nullptr;   // _gs[t], the system's safety held so far
	if (implication && !strict
		&& (!gs->always.empty() || !gs->fixed.empty()))
	{
		monitor_plan m; m.kind = monitor_plan::held;
		m.q = conj<node>(gs->always), m.start = gs->start, m.fixed = gs->fixed;
		TAU_TRY(kept, add_monitor(m, "_gs", false));
		shape.clauses.insert(shape.clauses.begin(), { tau::_T(), 0 });
	} else {
		tref body = conj<node>(gs->always);
		if (held) body = tau::build_wff_imply(set(held), body);
		shape.clauses.insert(shape.clauses.begin(), { body, gs->start });
		initial.insert(initial.end(), gs->fixed.begin(), gs->fixed.end());
		shape.user_safety = !gs->always.empty() || !gs->fixed.empty();
	}
	if (implication) {
		for (tref a : as->recurrences) assumptions.push_back(a);
		for (auto& m : as->plans) {
			TAU_TRY(tref a, add_monitor(m, "_ga", true));
			assumptions.push_back(set(a));
		}
	}
	for (tref g : gs->recurrences) guarantees.push_back(g);
	for (auto& m : gs->plans) {
		TAU_TRY(tref g, add_monitor(m, m.kind == monitor_plan::pending
			? "_gp" : "_gf", true));
		guarantees.push_back(m.kind == monitor_plan::pending
			? unset(g) : set(g));
	}
	if (kept) {
		if (guarantees.empty()) guarantees.push_back(set(kept));
		else for (tref& g : guarantees)
			g = tau::build_wff_and(g, set(kept));
	}
	if (late_literal)
		return refuse("a literal at a fixed step after the first step of "
			"the safety monitor");
	shape.guarantees = std::move(guarantees);
	shape.assumptions = std::move(assumptions);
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
	LOG_DEBUG << "GR(1) shape: " << shape.assumptions.size()
		<< " assumptions, " << shape.guarantees.size() << " guarantees, "
		<< shape.monitors.size() << " monitors, safety "
		<< LOG_FM(shape.safety);
	LOG_TRACE << "recognize_gr1/safety: " << LOG_FM(shape.safety);
	return r.with_value(std::move(shape));
}

} // namespace idni::tau_lang
