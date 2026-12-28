// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// What gives way when a rule is updated by a rule (src/revision_rule.h), beside
// the same worked out with numbers, step by step, from the words at the head of
// that file. A place is the values of all outputs, as the last step left them.

#include "test_init.h"

#include <algorithm>
#include <functional>
#include <optional>
#include <random>
#include <set>
#include <tuple>
#include <vector>

#include "finite_regions.h"
#include "revision_goal.h"
#include "revision_rule.h"
#include "revision_rule_bits.h"

using namespace idni::tau_lang;

namespace {

using region = finite_regions::region;
using rule = revision_rule<finite_regions>;
using group = std::set<size_t>;

// The values of `outputs` outputs, `values` each, with `inputs` inputs.
struct table {
	size_t outputs, values, inputs, places = 1;
	finite_regions r;

	table(size_t k, size_t v, size_t i) : outputs(k), values(v), inputs(i),
		places(power(v, k)), r(places, i) { r.sizes.assign(k, v); }
	static size_t power(size_t v, size_t k) {
		return k ? v * power(v, k - 1) : 1; }
	size_t at(size_t p, size_t x, size_t y) const {
		return (p * inputs + x) * places + y; }
	size_t value(size_t p, size_t k) const {
		return p / power(values, outputs - 1 - k) % values; }
	bool same(size_t p, size_t q, const group& g) const {
		return std::ranges::all_of(g, [&](size_t k) {
			return value(p, k) == value(q, k); });
	}
	size_t apart(size_t p, size_t q, const group& g) const {
		return static_cast<size_t>(std::ranges::count_if(g, [&](size_t k) {
			return value(p, k) != value(q, k); }));
	}
	group all() const {
		group g;
		for (size_t k = 0; k < outputs; ++k) g.insert(k);
		return g;
	}

	// The places from which `f` can be kept for ever.
	std::vector<bool> kept(const region& f) const {
		std::vector<bool> w(places, true);
		for (bool again = true; again; ) {
			again = false;
			for (size_t p = 0; p < places; ++p) if (w[p])
				for (size_t x = 0; x < inputs; ++x) {
					bool some = false;
					for (size_t y = 0; y < places; ++y)
						some = some || (w[y] && f[at(p, x, y)]);
					if (!some) w[p] = false, again = true;
				}
		}
		return w;
	}

	// Whether the steps that lead to the places `w` part into those of `g` and those
	// of the other outputs: a step of each, for one input, make one together.
	bool apart(const region& f, const std::vector<bool>& w, const group& g) const {
		group others = all();
		for (size_t k : g) others.erase(k);
		std::vector<std::tuple<size_t, size_t, size_t>> steps;
		for (size_t p = 0; p < places; ++p) for (size_t x = 0; x < inputs; ++x)
			for (size_t y = 0; y < places; ++y)
				if (w[y] && f[at(p, x, y)]) steps.emplace_back(p, x, y);
		auto with = [&](size_t a, size_t b) {
			size_t c = 0;
			for (size_t k = 0; k < outputs; ++k)
				c = c * values + value(g.contains(k) ? a : b, k);
			return c;
		};
		for (const auto& [p, x, y] : steps) for (const auto& [q, z, u] : steps)
			if (x == z && !(w[with(y, u)] && f[at(with(p, q), x, with(y, u))]))
				return false;
		return true;
	}

	// The finest groups: of all sets that part the steps, for each output the
	// smallest that holds it.
	std::set<group> groups(const region& f, const std::vector<bool>& w) const {
		std::set<group> out;
		for (size_t k = 0; k < outputs; ++k) {
			group least = all();
			for (size_t m = 0; m < size_t{ 1 } << outputs; ++m) {
				group g;
				for (size_t j = 0; j < outputs; ++j) if (m >> j & 1) g.insert(j);
				if (g.contains(k) && g.size() < least.size() && apart(f, w, g))
					least = g;
			}
			out.insert(least);
		}
		return out;
	}

	// The steps that stay of `by` where it updates `older`, all outputs together.
	region stay(const region& older, const region& by) const {
		const group g = all();
		const auto fits = kept(older), can = kept(by);
		auto allowed = [&](size_t p, size_t x, size_t y) {
			return fits[y] && older[at(p, x, y)]; };
		auto step = [&](size_t p, size_t x, size_t y) {
			return can[y] && by[at(p, x, y)]; };
		const size_t none = places * inputs * outputs * 2;
		std::vector<size_t> now(r.n()), ever(r.n(), 0);
		for (size_t p = 0; p < places; ++p) for (size_t x = 0; x < inputs; ++x) {
			size_t nearest = none;
			for (size_t q = 0; q < places; ++q) for (size_t y = 0; y < places; ++y)
				if (allowed(q, x, y)) nearest = std::min(nearest, apart(p, q, g));
			for (size_t y = 0; y < places; ++y) {
				size_t n = none;
				for (size_t q = 0; q < places; ++q) if (apart(p, q, g) == nearest)
					for (size_t z = 0; z < places; ++z)
						if (allowed(q, x, z)) n = std::min(n, apart(y, z, g));
				now[at(p, x, y)] = n;
			}
		}
		for (bool again = true; again; ) {
			again = false;
			std::vector<size_t> next = ever;
			for (size_t p = 0; p < places; ++p) for (size_t x = 0; x < inputs; ++x)
				for (size_t y = 0; y < places; ++y) if (step(p, x, y)) {
					size_t worst = 0;
					for (size_t z = 0; z < inputs; ++z) {
						size_t best = none;
						for (size_t u = 0; u < places; ++u)
							if (step(y, z, u)) best = std::min(best, ever[at(y, z, u)]);
						worst = std::max(worst, best);
					}
					next[at(p, x, y)] = std::min(none, now[at(p, x, y)] + worst);
				}
			if (next != ever) ever = next, again = true;
		}
		// the place of each step in the order of the numbers from it on
		std::vector<size_t> word(r.n(), 0);
		for (bool again = true; again; ) {
			std::vector<std::pair<size_t, size_t>> next(r.n());
			for (size_t p = 0; p < places; ++p) for (size_t x = 0; x < inputs; ++x)
				for (size_t y = 0; y < places; ++y) if (step(p, x, y)) {
					size_t worst = 0;
					for (size_t z = 0; z < inputs; ++z) {
						size_t best = none * r.n();
						for (size_t u = 0; u < places; ++u)
							if (step(y, z, u)) best = std::min(best, word[at(y, z, u)]);
						worst = std::max(worst, best);
					}
					next[at(p, x, y)] = { now[at(p, x, y)], worst };
				}
			const std::set<std::pair<size_t, size_t>> order(next.begin(), next.end());
			std::vector<size_t> found;
			for (const auto& one : next) found.push_back(static_cast<size_t>(
				std::distance(order.begin(), order.find(one))));
			again = found != word, word = std::move(found);
		}
		region out(r.n(), false);
		for (size_t p = 0; p < places; ++p) for (size_t x = 0; x < inputs; ++x) {
			bool keeps = false;
			for (size_t y = 0; y < places; ++y)
				keeps = keeps || (step(p, x, y) && allowed(p, x, y));
			auto in = [&](size_t y) {
				return step(p, x, y) && (!keeps || allowed(p, x, y)); };
			std::pair<size_t, size_t> least{ none + 1, 0 };
			auto of = [&](size_t y) {
				return std::pair{ ever[at(p, x, y)], word[at(p, x, y)] }; };
			for (size_t y = 0; y < places; ++y) if (in(y))
				least = std::min(least, of(y));
			for (size_t y = 0; y < places; ++y)
				out[at(p, x, y)] = in(y) && of(y) == least;
		}
		return out;
	}
};

// Some conditions, each that one of a few values is, or is not, what it says.
region any_rule(const table& t, std::mt19937& rng, size_t most) {
	region f(t.r.n(), true);
	for (size_t c = 1 + rng() % most; c--; ) {
		region one(t.r.n(), false);
		for (size_t l = 1 + rng() % 3; l--; ) {
			const size_t of = rng() % 5, k = rng() % t.outputs,
				v = rng() % (of ? t.values : t.inputs);
			const bool is = rng() % 2;
			one = t.r.disj(one, t.r.where([&](size_t p, size_t x, size_t y) {
				return ((of == 0 ? x : t.value(of < 3 ? y : p, k)) == v) == is; }));
		}
		f = t.r.conj(f, one);
	}
	return f;
}

// One step for the same values before and inputs, as of a rule that counts.
region one_step_each(const table& t, std::mt19937& rng) {
	std::vector<size_t> to(t.places * t.inputs);
	for (size_t& y : to) y = rng() % t.places;
	return t.r.where([&](size_t p, size_t x, size_t y) {
		return to[p * t.inputs + x] == y; });
}

bool any(const std::vector<bool>& w) { return std::ranges::contains(w, true); }

// What `asks` holds for step `k`.
const region& at_step(const rule::steps& asks, size_t k) {
	size_t i = 0;
	while (i + 1 < asks.size() && k >= asks[i].times) k -= asks[i++].times;
	return asks[i].asks;
}

// The regions of a table over the bits of its values, one step back, those of a step
// and of its copies side by side.
struct in_bits {
	const table& t;
	size_t across;
	data_bdd bdd{ 1u << 20 };
	bit_regions r;

	static size_t width(size_t values) {
		size_t w = 0;
		while (size_t{ 1 } << w < values) ++w;
		return w;
	}
	static std::vector<bit_regions::stream> streams(const table& t) {
		std::vector<bit_regions::stream> out{ { true, width(t.inputs) } };
		out.resize(t.outputs + 1, { false, width(t.values) });
		return out;
	}
	in_bits(const table& t) : in_bits(t, streams(t)) {}
	in_bits(const table& t, const std::vector<bit_regions::stream>& of)
		: t(t), across((t.outputs + 1) * 6), r(bdd, of, 1,
			[this](size_t s, size_t k, size_t b) {
				return static_cast<uint32_t>(b * across + s * 6 + k); }) {}

	data_bdd::id is(size_t s, size_t k, size_t v) {
		data_bdd::id out = data_bdd::T;
		for (size_t b = r.streams[s].bits; b--; )
			out = bdd.conj(out, bdd.var(r.var(s, k, b), v >> b & 1));
		return out;
	}
	data_bdd::id step(size_t s) {
		const auto [p, x, y] = t.r.steps[s];
		data_bdd::id out = is(0, 0, x);
		for (size_t k = 0; k < t.outputs; ++k)
			out = bdd.conj(out, bdd.conj(is(k + 1, 0, t.value(y, k)),
				is(k + 1, 1, t.value(p, k))));
		return out;
	}
	data_bdd::id region_of(const region& x) {
		data_bdd::id out = data_bdd::F;
		for (size_t s = 0; s < t.r.n(); ++s)
			if (x[s]) out = bdd.disj(out, step(s));
		return out;
	}
	template <typename Steps>
	auto steps_of(const rule::steps& x) {
		Steps out;
		for (const auto& [asks, times] : x) out.emplace_back(region_of(asks), times);
		return out;
	}
};

// Sets of 8 points: a constant that is neither 0 nor 1, what an output was before a step,
// the input of the step and the output, and one set more.
struct sets_of_points {
	static constexpr size_t constant = 0, before = 1, in = 2, now = 3;
	data_bdd bdd{ 1u << 22 };
	cell_regions r{ bdd, { { false, 0 }, { true, 0 } }, 1,
		[](size_t, size_t, size_t) { return 0u; }, { values() } };

	static step_regions::set_values values() {
		step_regions::set_values g{ {}, 1, { { 0, 1 }, { 1, 0 }, { 0, 0 } } };
		g.cells.values = { 1, 1, 5 };
		g.cells.empty = { false, false };
		g.cells.layout(0);
		return g;
	}
	// The cells with which(c) are empty.
	template <typename Which>
	data_bdd::id empty(Which&& which) {
		return r.neg(r.sets[0].cells.some(bdd, set_cells::outputs, which)); }
	bool holds(data_bdd::id x, const std::array<size_t, 4>& v) const {
		std::set<uint32_t> full;
		for (size_t p = 0; p < 8; ++p) {
			size_t c = 0;
			for (size_t i = 0; i < v.size(); ++i) c |= (v[i] >> p & 1) << i;
			full.insert(r.sets[0].var(c));
		}
		while (x > data_bdd::T) {
			const auto n = bdd.nodes[x];
			x = full.contains(n.var) ? n.hi : n.lo;
		}
		return x == data_bdd::T;
	}
	std::array<size_t, 4> any_values(std::mt19937& rng) const {
		std::array<size_t, 4> v{};
		while (v[constant] == 0 || v[constant] == 255) {
			v = {};
			for (size_t p = 0; p < 8; p += 2) for (size_t& x : v)
				x |= (rng() % 2 ? size_t{ 3 } : size_t{ 0 }) << p;
		}
		return v;
	}
};

std::vector<region> one_by_one(const rule::steps& asks, size_t steps) {
	std::vector<region> out;
	for (size_t k = 0; k < steps; ++k) out.push_back(at_step(asks, k));
	return out;
}

// The steps that stay, and the parts of a rule, for rules as they are written.
template <typename R>
auto updated(revision_rule<R> of, const typename revision_rule<R>::steps& older,
	const typename revision_rule<R>::steps& by, const group& outputs)
{
	return of.update(of.lasting(older), of.lasting(by), outputs);
}
template <typename R>
auto parts_of(revision_rule<R>& of, const typename revision_rule<R>::steps& asks) {
	return of.parts(of.lasting(asks));
}

} // namespace

TEST_SUITE("a rule updated by a rule") {

	TEST_CASE("a rule with no output can restrict the first input or its past") {
		data_bdd bdd(1u << 10);
		bit_regions r(bdd, { { true, 1 } }, 1,
			[](size_t, size_t k, size_t) { return static_cast<uint32_t>(k); });
		revision_rule<bit_regions> of(r);
		const auto older = parts_of(of, { r.top() });
		CHECK(older.empty());
		const auto last = bdd.var(r.var(0, 1, 0)), now = bdd.var(r.var(0, 0, 0));
		for (auto first : { last, now }) {
			const auto after = of.revised(older, parts_of(of, { first, r.top() }));
			REQUIRE(after.size() == 1);
			CHECK(after.front().outputs.empty());
			CHECK(!of.same_after_all(older, after));
			// A past bit has its recorded value. No output can
			// force a 1 on the environment's first move.
			CHECK(of.answered(after.front().asks.front().asks)
				== (first == last ? last : data_bdd::F));
		}
		CHECK(!r.failed);
	}

	TEST_CASE("the steps that stay") {
		std::mt19937 rng(1);
		size_t asked = 0, forced = 0;
		for (size_t round = 0; round < 5000; ++round) {
			table t(1 + rng() % 2, 2 + rng() % 2, 2);
			const region older = any_rule(t, rng, 4), by = any_rule(t, rng, 3);
			if (!any(t.kept(older)) || !any(t.kept(by))) continue;
			const region right = t.stay(older, by);
			CHECK(updated(rule(t.r), { older }, { by }, t.all()) == rule::steps{ right });
			++asked, forced += !t.r.empty(t.r.minus(right, older));
		}
		CHECK(asked > 500);
		CHECK(forced > 200);
	}

	TEST_CASE("the same over the bits of the values") {
		using over_bits = revision_rule<bit_regions>;
		std::mt19937 rng(2);
		size_t asked = 0, forced = 0, staged = 0;
		for (size_t round = 0; round < 1500; ++round) {
			table t(1 + rng() % 2, rng() % 3 ? 2 : 4, 1 + rng() % 2);
			rule::steps older, by;
			for (auto* x : { &older, &by })
				for (size_t n = rng() % 3 ? 1 : 2; n--; )
					x->emplace_back(any_rule(t, rng, 4), 1 + rng() % 4);
			older.back().times = by.back().times = 1;
			rule of(t.r);
			if (t.r.empty(of.lasting(by).front().asks)) continue;
			in_bits b(t);
			const auto right = updated(of, older, by, t.all());
			const auto now = updated(over_bits(b.r), 
				b.steps_of<over_bits::steps>(older),
				b.steps_of<over_bits::steps>(by), t.all());
			CHECK(now == b.steps_of<over_bits::steps>(right));
			CHECK(!b.r.failed);
			++asked, forced += !t.r.empty(t.r.minus(right.back().asks,
				older.back().asks)), staged += right.size() > 1;
		}
		CHECK(asked > 500);
		CHECK(forced > 150);
		CHECK(staged > 50);
	}

	// A step changes the outputs that have values no step of the older rule has there.
	TEST_CASE("which outputs change, and which are free then") {
		table t(2, 3, 1);
		auto change = [&](auto older, auto by) {
			revision_rule<finite_regions> of(t.r);
			auto rule_of = [&](auto f) {
				return of.lasting({ { t.r.where([&](size_t, size_t, size_t y) {
					return f(t.value(y, 0), t.value(y, 1)); }), 1 } }); };
			std::vector<rule::meeting> met;
			(void) of.revised({ { t.all(), rule_of(older) } },
				{ { t.all(), rule_of(by) } }, &met);
			return met.empty() ? std::pair<group, group>{}
				: std::pair{ met[0].changed, met[0].free };
		};
		using two = std::pair<group, group>;
		auto o1 = [](size_t v) { return [=](size_t a, size_t) { return a == v; }; };
		auto alike = [](size_t a, size_t b) { return a == b; };
		auto apart = [](size_t a, size_t b) { return a != b; };
		auto both_0 = [](size_t a, size_t b) { return !a && !b; };
		auto one_0 = [](size_t a, size_t b) { return !a && b; };
		CHECK(change(alike, o1(0)) == two{});
		CHECK(change(alike, apart) == two{ { 0, 1 }, {} });
		CHECK(change(both_0, o1(1)) == two{ { 0 }, {} });
		CHECK(change(both_0, one_0) == two{ { 1 }, {} });
		CHECK(change(both_0, [](size_t a, size_t b) { return a && b; })
			== two{ { 0, 1 }, {} });
		// o1 < 2 left o2 open but beside 1, and with 2 nothing binds it
		CHECK(change([](size_t a, size_t b) { return a < 2 && !(a && b); }, o1(2))
			== two{ { 0, 1 }, { 1 } });
		// beside o1 = 0 every o2 was right, and with it stays every one
		CHECK(change([](size_t a, size_t) { return !a; }, o1(1)) == two{ { 0 }, {} });
	}

	// The order of choice is 0, 1, 2, ... and then -1, -2, ... where a number can be below 0.
	TEST_CASE("the first answers, and where a step leads to") {
		std::mt19937 rng(7);
		size_t some = 0;
		for (size_t round = 0; round < 600; ++round) {
			const table t(1 + rng() % 2, 4, 1 + rng() % 4);
			const bool below_0 = rng() % 2;
			auto streams = in_bits::streams(t);
			for (auto& s : streams) s.below_0 = below_0 && s.bits == 2;
			in_bits b(t, streams);
			// the place of a number with two bits in the order of choice
			auto turn = [&](size_t v) { return below_0 && v > 1 ? 5 - v : v; };
			auto turns = [&](size_t p) {
				size_t out = 0;
				for (size_t k = 0; k < t.outputs; ++k)
					out = out * t.values + turn(t.value(p, k));
				return out;
			};
			auto input = [&](size_t x) { return t.inputs > 2 ? turn(x) : x; };
			const region x = t.r.where([&](size_t, size_t, size_t) {
				return rng() % 5 == 0; });
			region first = t.r.bottom(), met = first, after = first;
			std::tuple least{ SIZE_MAX, SIZE_MAX };
			for (size_t p = 0; p < t.places; ++p) for (size_t i = 0; i < t.inputs; ++i)
				for (size_t y = 0; y < t.places; ++y) if (x[t.at(p, i, y)]) {
					least = std::min(least, { turns(p), input(i) });
					bool before = false;
					for (size_t z = 0; z < t.places; ++z) before = before
						|| (x[t.at(p, i, z)] && turns(z) < turns(y));
					first[t.at(p, i, y)] = !before;
				}
			met = t.r.where([&](size_t p, size_t i, size_t) {
				return std::tuple{ turns(p), input(i) } == least; });
			after = t.r.where([&](size_t from, size_t, size_t) {
				for (size_t p = 0; p < t.places; ++p)
					for (size_t i = 0; i < t.inputs; ++i)
						if (x[t.at(p, i, from)]) return true;
				return false;
			});
			const auto all = b.region_of(t.r.top()), of = b.region_of(x);
			// the input of the step before, which no rule reads, comes first too
			std::vector<bool> unread(b.across * 2 + 2);
			for (size_t k = 0; k < b.r.streams[0].bits; ++k)
				unread[b.r.var(0, 1, k)] = true;
			auto same = [&](data_bdd::id got, const region& right) {
				return b.bdd.conj(b.bdd.quantify(got, unread, true), all)
					== b.region_of(right);
			};
			CHECK(same(b.r.first_outputs(of), first));
			CHECK(same(b.r.first_met(of), met));
			CHECK(same(b.r.after(of), after));
			some += !t.r.empty(x);
		}
		CHECK(some > 400);
	}

	// Among sets 0 comes first, then the least, then 1.
	TEST_CASE("the first answers that are sets") {
		sets_of_points s;
		std::mt19937 rng(8);
		// what the step before set is kept or taken away, or the input is played
		const auto keeps = s.empty([&](size_t c) {
			return (c >> s.now & 1) && !(c >> s.before & 1); });
		const auto plays = s.empty([&](size_t c) {
			return (c >> s.now & 1) != (c >> s.in & 1); });
		const auto first = s.r.first_outputs(s.r.disj(keeps, plays));
		const auto only = s.r.first_outputs(plays);
		const auto after = s.r.after(plays);
		// all of the input and not nothing; what the step before set or the input
		const auto covers = s.r.minus(s.empty([&](size_t c) {
				return (c >> s.in & 1) && !(c >> s.now & 1); }),
			s.empty([&](size_t c) { return c >> s.now & 1; }));
		const auto one_of = s.r.disj(plays, s.empty([&](size_t c) {
			return (c >> s.now & 1) != (c >> s.before & 1); }));
		const auto least = s.r.first_outputs(covers),
			smaller = s.r.first_outputs(one_of);
		size_t none = 0, inside = 0;
		for (size_t round = 0; round < 2000; ++round) {
			auto v = s.any_values(rng);
			if (rng() % 2) v[s.now] = v[rng() % 2 ? s.in : s.before];
			if (rng() % 8 == 0) v[s.now] = 255;
			if (rng() % 8 == 0) v[s.in] = 0;
			none += !v[s.in];
			CHECK(s.holds(least, v)
				== (v[s.now] == (v[s.in] ? v[s.in] : 255)));
			const size_t both = v[s.in] & v[s.before];
			if (both == v[s.in] || both == v[s.before]) {
				++inside;
				CHECK(s.holds(smaller, v) == (v[s.now] == both));
			} else CHECK(s.holds(smaller, v) == (v[s.now] == v[s.in]
				|| v[s.now] == v[s.before]));
			CHECK(s.holds(first, v) == (v[s.now] == 0));
			CHECK(s.holds(only, v) == (v[s.now] == v[s.in]));
			CHECK(s.holds(after, v));
		}
		CHECK(none > 100);
		CHECK(inside > 100);
	}

	// A rule with one step for each input, and a value is left out: the inputs alone
	// choose until the rule gives way, and the values of the step in which it does are
	// told apart by how long they can keep it from there.
	TEST_CASE("the inputs choose the way") {
		using over_bits = revision_rule<bit_regions>;
		std::mt19937 rng(3);
		size_t alone = 0;
		for (size_t round = 0; round < 1000; ++round) {
			table t(1, 4, 2);
			const region older = one_step_each(t, rng);
			const size_t out = rng() % t.places;
			const region by = t.r.where([&](size_t, size_t, size_t y) {
				return y != out; });
			in_bits b(t);
			using steps = over_bits::steps;
			const steps right = b.steps_of<steps>(
				updated(rule(t.r), { older }, { by }, t.all()));
			CHECK(updated(over_bits(b.r), b.steps_of<steps>({ older }),
				b.steps_of<steps>({ by }), t.all()) == right);
			CHECK(!b.r.failed);
			alone += !any(t.kept(t.r.conj(older, by)));
		}
		CHECK(alone > 100);
	}

	// A counter over 32 bits, and 5 is left out: after 4 it goes on from 6, from where
	// the next change is 2^32 - 1 steps away.
	TEST_CASE("a wide counter") {
		data_bdd bdd(1u << 20);
		constexpr size_t wide = 32;
		bit_regions r(bdd, { { false, wide } }, 1, [](size_t, size_t k, size_t b) {
			return static_cast<uint32_t>(b * 6 + k); });
		auto bits = [&](size_t k) {
			bit_circuits::bits x;
			for (size_t b = 0; b < wide; ++b) x.push_back(bdd.var(r.var(0, k, b)));
			return x;
		};
		auto number = [&](uint32_t n) {
			bit_circuits::bits x;
			for (size_t b = 0; b < wide; ++b)
				x.push_back(n >> b & 1 ? data_bdd::T : data_bdd::F);
			return x;
		};
		auto is = [&](size_t k, uint32_t n) {
			return bit_circuits::same(bdd, bits(k), number(n)); };
		using over_bits = revision_rule<bit_regions>;
		const auto counts = bit_circuits::same(bdd, bits(0),
			bit_circuits::add(bdd, bits(1), number(1)));
		const auto not5 = bdd.neg(is(0, 5));
		const auto now = updated(over_bits(r), { counts }, { not5 }, { 0 });
		CHECK(now == over_bits::steps{ bdd.disj(bdd.conj(counts, not5),
			bdd.conj(is(1, 4), is(0, 6))) });
		CHECK(!r.failed);
	}

	// The same counter, which goes on only where the input is 1. It can come to the 5
	// from every value, so 6 is again the one from which that takes the longest.
	TEST_CASE("a wide counter of an input") {
		data_bdd bdd(1u << 20);
		constexpr size_t wide = 32;
		bit_regions r(bdd, { { false, wide }, { true, 1 } }, 1,
			[](size_t s, size_t k, size_t b) {
				return static_cast<uint32_t>(s ? k : 6 + b * 6 + k); });
		auto bits = [&](size_t k) {
			bit_circuits::bits x;
			for (size_t b = 0; b < wide; ++b) x.push_back(bdd.var(r.var(0, k, b)));
			return x;
		};
		auto number = [&](uint32_t n) {
			bit_circuits::bits x;
			for (size_t b = 0; b < wide; ++b)
				x.push_back(n >> b & 1 ? data_bdd::T : data_bdd::F);
			return x;
		};
		auto is = [&](size_t k, uint32_t n) {
			return bit_circuits::same(bdd, bits(k), number(n)); };
		using over_bits = revision_rule<bit_regions>;
		const auto in = bdd.var(r.var(1, 0, 0));
		const auto counts = bdd.ite(in, bit_circuits::same(bdd, bits(0),
			bit_circuits::add(bdd, bits(1), number(1))),
			bit_circuits::same(bdd, bits(0), bits(1)));
		const auto not5 = bdd.neg(is(0, 5));
		const auto now = updated(over_bits(r), { counts }, { not5 }, { 0 });
		CHECK(!r.failed);
		// after a 5, which the update does not allow, it cannot stay either
		CHECK(now == over_bits::steps{ bdd.disj(bdd.conj(counts, not5),
			bdd.conj(bdd.disj(bdd.conj(is(1, 4), in),
				bdd.conj(is(1, 5), bdd.neg(in))), is(0, 6))) });
	}

	// A value that is only handed on, from the second output to the first one 15 steps
	// later. Two copies of the values before a step, tied by a move of 15 places, take a
	// table of 2^15 paths: the table here is too small for that.
	TEST_CASE("a value that is handed on over many steps") {
		data_bdd bdd(1u << 14);
		constexpr size_t back = 15;
		bit_regions r(bdd, { { false, 1 }, { false, 1 } }, back,
			[](size_t s, size_t k, size_t) {
				return static_cast<uint32_t>(k * 2 + s); });
		using over_bits = revision_rule<bit_regions>;
		const auto one = bdd.var(r.var(1, 0, 0));
		const auto handed = bdd.ite(bdd.var(r.var(1, back, 0)),
			bdd.var(r.var(0, 0, 0)), bdd.neg(bdd.var(r.var(0, 0, 0))));
		const auto now = updated(over_bits(r), { one }, { handed }, { 0, 1 });
		CHECK(!r.failed);
		CHECK(now == over_bits::steps{ bdd.conj(one, handed) });
	}

	// Every region is asked at sets of 8 points: one with a point in a cell of the
	// values has two there, so that a further set can cut each cell in two.
	TEST_CASE("values of an atomless algebra") {
		std::mt19937 rng(2);
		size_t held = 0, asked = 0;
		for (size_t round = 0; round < 300; ++round) {
			sets_of_points s;
			auto one = [&] {
				const auto in = rng();
				const auto x = s.empty([&](size_t c) { return in >> c & 1; });
				return rng() % 2 ? x : s.r.neg(x);
			};
			auto any = [&] { return s.r.disj(s.r.conj(one(), one()), one()); };
			const auto x = any(), past = s.r.outputs(s.r.inputs(any(), true), true);
			for (size_t k = 0; k < 20; ++k) {
				std::array<size_t, 4> v = s.any_values(rng);
				auto some = [&](size_t value, auto&& f) {
					for (size_t n = 0; n < 256; ++n) {
						auto w = v;
						w[value] = n;
						if (f(n) && s.holds(x, w)) return true;
					}
					return false;
				};
				auto all = [](size_t) { return true; };
				const bool now = some(s.now, all);
				CHECK(s.holds(s.r.output(x, 0, true), v) == now);
				CHECK(s.holds(s.r.inputs(x, true), v) == some(s.in, all));
				CHECK(s.holds(s.r.past(x, 0), v) == some(s.before, all));
				CHECK(s.holds(s.r.neg(x), v) == !s.holds(x, v));
				CHECK(s.holds(s.r.other(x, 0), v) == some(s.now,
					[&](size_t n) { return n != v[s.now]; }));
				auto back = v;
				back[s.before] = v[s.now];
				CHECK(s.holds(s.r.later(past), v) == s.holds(past, back));
				held += now, ++asked;
			}
		}
		CHECK(held > asked / 10);
		CHECK(held < asked);
	}

	// o = 0, and now o & i = a & i: where a & i is 0, o stays 0.
	TEST_CASE("an update about a part of a set") {
		sets_of_points s;
		auto in = [](size_t c, size_t v) { return (c >> v & 1) != 0; };
		const auto zero = s.empty([&](size_t c) { return in(c, s.now); }),
			asks = s.empty([&](size_t c) {
				return in(c, s.in) && in(c, s.now) != in(c, s.constant); }),
			nothing = s.empty([&](size_t c) {
				return in(c, s.in) && in(c, s.constant); });
		using over_sets = revision_rule<cell_regions>;
		CHECK(updated(over_sets(s.r), { zero }, { asks }, { 0 }) == over_sets::steps{
			s.r.conj(asks, s.r.disj(zero, s.r.neg(nothing))) });
		CHECK(!s.r.failed);
	}

	// o2 = 1, and o1 = 1 after every 0 of o1; then not both are 1. After 1, 1 one of
	// them changes at every second step, and not o1 at each.
	TEST_CASE("of equal numbers the steps after decide") {
		table t(2, 2, 1);
		auto o = [&](size_t p, size_t k) { return t.value(p, k); };
		const auto now = updated(rule(t.r), { t.r.where([&](size_t p, size_t, size_t y) {
				return o(y, 1) && (o(p, 0) || o(y, 0)); }) },
			{ t.r.where([&](size_t, size_t, size_t y) {
				return !(o(y, 0) && o(y, 1)); }) }, t.all());
		CHECK(now == rule::steps{ t.r.where([&](size_t p, size_t, size_t y) {
			return o(y, 0) == !o(p, 0) && o(y, 1) == o(p, 0); }) });
	}

	// `o1 = 0 after an o2 = 1` and `o2 = 0 after an o1 = 0`; then `o2 = 1 after an
	// o2 = 0`. After 0, 0 both 0, 1 and 1, 1 change one output, and the step after them
	// none. The one after that does after 0, 1 and does not after 1, 1.
	TEST_CASE("a tie that a later step decides") {
		table t(2, 2, 1);
		auto o = [&](size_t p, size_t k) { return t.value(p, k); };
		const auto now = updated(rule(t.r), { t.r.where([&](size_t p, size_t, size_t y) {
				return (!o(p, 1) || !o(y, 0)) && (!o(y, 1) || o(p, 0)); }) },
			{ t.r.where([&](size_t p, size_t, size_t y) {
				return o(y, 1) || o(p, 1); }) }, t.all());
		CHECK(now == rule::steps{ t.r.where([&](size_t p, size_t, size_t y) {
			return y == (p == 0 || p == 2 ? 3u : p == 1 ? 0u : 1u); }) });
	}

	// o1 = i1 but after a 2, where only the input 0 has an answer: no program can go
	// on from a 2, and a later update leads there.
	TEST_CASE("an update says something after every value") {
		table t(1, 3, 2);
		rule of(t.r);
		const region by = t.r.where([&](size_t p, size_t x, size_t y) {
			return p == 2 ? !x && y == 1 : y == x; });
		const auto now = updated(of, { t.r.where([](size_t, size_t, size_t y) {
			return !y; }) }, { by }, t.all());
		CHECK(now == rule::steps{ by });
	}

	// Two of three values are left at each of the first steps, and one output changes
	// at each. The steps are not worked out one by one.
	TEST_CASE("a million first steps") {
		table t(1, 3, 1);
		const auto zero = t.r.where([](size_t, size_t, size_t y) { return !y; }),
			other = t.r.where([](size_t, size_t, size_t y) { return y > 0; });
		const auto now = updated(rule(t.r), { zero },
			{ { other, 1000000 }, t.r.top() }, { 0 });
		CHECK(now == rule::steps{ { other, 1000000 }, zero });
	}

	// An update comes in the middle of a run. What it chooses for the steps to come does
	// not go by those that are over. One of these that it says nothing of asks what it
	// did, or what the steps to come ask where they are in one stage with it.
	TEST_CASE("steps that are over") {
		std::mt19937 rng(9);
		size_t asked = 0, differ = 0;
		for (size_t round = 0; round < 2000; ++round) {
			table t(1 + rng() % 2, 2 + rng() % 2, 2);
			const region first = any_rule(t, rng, 3), then = any_rule(t, rng, 3),
				by = any_rule(t, rng, 3);
			const size_t change = 1 + rng() % 4, begins = 1 + rng() % 5,
				over = rng() % (begins + 1);
			const rule::steps older{ { first, change }, then },
				update{ { t.r.top(), begins }, by };
			if (!any(t.kept(then)) || !any(t.kept(by))) continue;
			const auto all = updated(rule(t.r), older, update, t.all()),
				now = updated(rule(t.r, {}, {}, over), older, update, t.all()),
				was = rule(t.r, {}, {}, over).lasting(older);
			for (size_t k = 0; k < 12; ++k) {
				const region& here = at_step(now, k);
				if (k >= over) CHECK(here == at_step(all, k));
				else if (was.size() > 1 && k < change && change <= over)
					CHECK(here == first);
				else CHECK((here == at_step(was, k) || here == at_step(now, over)));
				differ += here != at_step(all, k);
			}
			++asked;
		}
		CHECK(asked > 1000);
		CHECK(differ > 50);
	}

	// A counter that runs down leaves no choice, so its values are not counted.
	TEST_CASE("steps with one answer are not weighed") {
		struct counted : finite_regions {
			using finite_regions::finite_regions;
			mutable size_t asked = 0;
			region later(const region& x) const {
				++asked;
				return finite_regions::later(x);
			}
		};
		auto asked = [](size_t values) {
			counted r(values, 1);
			const auto zero = r.where([](size_t, size_t, size_t y) { return !y; }),
				down = r.where([](size_t p, size_t, size_t y) {
					return !p || y == p - 1; });
			CHECK(updated(revision_rule<counted>(r), { zero }, { down }, { 0 })
				== revision_rule<counted>::steps{ r.where([](size_t p, size_t, size_t y) {
					return y == (p ? p - 1 : 0); }) });
			return r.asked;
		};
		CHECK(asked(4) == asked(20));
	}

	// The step before decides both rules, and the second says nothing that the first
	// does not say for a program that keeps it.
	TEST_CASE("an update that says nothing new") {
		finite_regions r(3, 2);
		revision_rule<finite_regions> rule(r);
		const auto next = r.where([](size_t p, size_t, size_t y) {
				return p == 2 ? y == 2 : y < 2; }),
			weaker = r.where([](size_t p, size_t, size_t y) {
				return p == 2 || y != 2; }),
			stronger = r.where([](size_t, size_t x, size_t y) { return y == x; });
		const auto older = parts_of(rule, { next });
		CHECK(rule.same_after_all(older, rule.revised(older, parts_of(rule, { weaker }))));
		CHECK(rule.same_after_all(older, rule.revised(older, older)));
		CHECK(!rule.same_after_all(older, rule.revised(older, parts_of(rule, { stronger }))));
	}

	// 0 as long as it was 0, and no step after 1. "It stays" says the same after 0, and
	// it goes on after 1, where an update of one step can lead.
	TEST_CASE("an update that has a step where the rules have none") {
		finite_regions r(2, 1);
		revision_rule<finite_regions> rule(r);
		const auto stays = r.where([](size_t p, size_t, size_t y) { return y == p; }),
			at_0 = r.where([](size_t p, size_t, size_t y) { return !p && !y; });
		const auto older = parts_of(rule, { at_0 }),
			now = rule.revised(older, parts_of(rule, { stays }));
		REQUIRE(now.size() == 1);
		CHECK(now[0].asks[0].asks == stays);
		CHECK(!rule.same_after_all(older, now));
	}

	// The first of two outputs changes with either answer to the update, or the
	// second one does. Where a change of the first is no change, nothing else does.
	TEST_CASE("an output whose changes are not counted") {
		table t(2, 2, 2);
		const auto at = [](size_t a, size_t b) { return 2 * a + b; };
		const auto older = t.r.where([&](size_t, size_t x, size_t y) {
				return y == at(x, x); }),
			by = t.r.where([&](size_t, size_t x, size_t y) {
				return y == at(!x, x) || y == at(x, !x); }),
			first = t.r.where([&](size_t, size_t x, size_t y) {
				return y == at(!x, x); });
		CHECK(updated(rule(t.r), { older }, { by }, t.all())
			== rule::steps{ by });
		CHECK(updated(rule(t.r, {}, { 0 }), { older }, { by }, t.all())
			== rule::steps{ first });
	}

	// The first of three outputs says which of two rules is kept. With 0 the others are
	// 1 for ever, with 1 they stay as they are. After 0 0 0 the first rule has no step,
	// and goes on as from 0 1 1. The second one has a step from 1 0 0, which is nearer
	// but is about the other rule.
	TEST_CASE("an output that never changes is no part of a distance") {
		table t(3, 2, 1);
		const auto older = t.r.where([](size_t p, size_t, size_t y) {
				return p / 4 == 0 ? p == 3 && y == 3 : y == p; }),
			by = t.r.where([](size_t p, size_t, size_t y) {
				return p / 4 == y / 4; });
		const auto after_0 = [&](const rule::steps& now) {
			std::vector<size_t> to;
			for (size_t y = 0; y < 8; ++y)
				if (!t.r.empty(t.r.conj(now.back().asks, t.r.where(
					[&](size_t p, size_t, size_t q) { return !p && q == y; }))))
						to.push_back(y);
			return to;
		};
		CHECK(after_0(updated(rule(t.r, { 0 }), { older }, { by }, t.all()))
			== std::vector<size_t>{ 3 });
		CHECK(after_0(updated(rule(t.r), { older }, { by }, t.all()))
			== std::vector<size_t>{ 1, 2 });
	}

	// What an update asks at its first one or three steps only.
	TEST_CASE("first steps of their own") {
		std::mt19937 rng(3);
		size_t asked = 0;
		for (size_t round = 0; round < 300; ++round) {
			const size_t bits = 1 + round % 2, first_steps = (1u << bits) - 1;
			table t(1 + rng() % (3 - bits), 2, 2);
			const region older = any_rule(t, rng, 3), by = any_rule(t, rng, 3),
				first = any_rule(t, rng, 2);
			// one or two bits more count the first steps
			table u(t.outputs + bits, 2, 2);
			auto split = [&](size_t p) {
				return std::pair{ p >> bits, p & first_steps }; };
			auto counted = [&](const region& then, const region& start) {
				return u.r.where([&](size_t p, size_t x, size_t y) {
					const auto [q, gone] = split(p);
					const auto [z, now] = split(y);
					return now == std::min(gone + 1, first_steps)
						&& (gone < first_steps ? start : then)[t.at(q, x, z)];
				});
			};
			if (!any(t.kept(older)) || !any(t.kept(by))) continue;
			const region right = u.stay(counted(older, older),
				counted(by, first));
			const auto now = one_by_one(updated(rule(t.r), { older },
				{ { first, first_steps }, by }, t.all()), first_steps + 1);
			for (size_t p = 0; p < u.places; ++p) for (size_t x = 0; x < 2; ++x)
				for (size_t z = 0; z < t.places; ++z) {
					const auto [q, gone] = split(p);
					CHECK(now[gone][t.at(q, x, z)] == right[u.at(p, x,
						(z << bits) + std::min(gone + 1, first_steps))]);
				}
			++asked;
		}
		CHECK(asked > 100);
	}

	// Steps in a row that ask the same: three thousand of them, or twenty, end alike.
	TEST_CASE("many first steps") {
		std::mt19937 rng(4);
		size_t open = 0;
		for (size_t round = 0; round < 300; ++round) {
			table t(1 + rng() % 2, 2 + rng() % 2, 2);
			const region older = any_rule(t, rng, 3), by = any_rule(t, rng, 3),
				first = any_rule(t, rng, 2);
			if (!any(t.kept(older)) || !any(t.kept(by))) continue;
			auto after = [&](size_t times) {
				return updated(rule(t.r), { older }, { { first, times }, by },
					t.all()); };
			const auto few = after(20), many = after(3000);
			open += few.size() > 1;
			const auto last = one_by_one(few, 21);
			size_t from = 2980;
			for (const auto& s : last) CHECK(at_step(many, from++) == s);
			CHECK(at_step(many, 0) == last[0]);
		}
		CHECK(open > 100);
	}

	// An output with two values changes at each step up to one at which it is 0, so the
	// last step tells its value at each. After it the older rule holds again.
	TEST_CASE("steps are said as they were given") {
		table t(1, 2, 1);
		rule of(t.r);
		const auto changes = t.r.where([](size_t p, size_t, size_t y) {
			return p != y; });
		const auto zero = t.r.where([](size_t, size_t, size_t y) { return !y; });
		const rule::steps older{ zero },
			by{ { changes, 9 }, t.r.conj(changes, zero), t.r.top() };
		const auto now = updated(of, older, by, { 0 });
		CHECK(now.size() == 11);
		CHECK(of.as_given({ { 0 }, now }, by, of.lasting(by)) == rule::steps{
			{ changes, 9 }, t.r.conj(changes, zero), zero });
		CHECK(!of.as_given({ { 0 }, now }, older, of.lasting(older)));
	}

	// The same beside an output that is 1: each of the two is said by itself.
	TEST_CASE("steps are said as they were given for each output") {
		table t(2, 2, 1);
		rule of(t.r);
		const auto changes = t.r.where([&](size_t p, size_t, size_t y) {
			return t.value(p, 0) != t.value(y, 0); });
		const auto is = [&](size_t k, size_t v) {
			return t.r.where([&](size_t, size_t, size_t y) {
				return t.value(y, k) == v; }); };
		const rule::steps older{ t.r.conj(is(0, 0), is(1, 0)) },
			by{ { t.r.conj(changes, is(1, 1)), 9 },
				t.r.conj(t.r.conj(changes, is(0, 0)), is(1, 1)), is(1, 1) };
		const auto now = of.revised(parts_of(of, older), parts_of(of, by));
		REQUIRE(now.size() == 2);
		CHECK(now[0].asks.size() == 11);
		CHECK(of.as_given(now[0], by, of.lasting(by)) == rule::steps{
			{ changes, 9 }, t.r.conj(changes, is(0, 0)), is(0, 0) });
		CHECK(now[1].asks == rule::steps{ is(1, 1) });
	}

	TEST_CASE("steps said as they were given leave the same steps") {
		std::mt19937 rng(11);
		size_t said = 0;
		for (size_t round = 0; round < 3000; ++round) {
			table t(1, 2 + rng() % 2, 1 + rng() % 2);
			rule::steps older, by;
			for (auto* x : { &older, &by })
				for (size_t n = 1 + rng() % 3; n--; )
					x->emplace_back(any_rule(t, rng, 3), 1 + rng() % 5);
			older.back().times = by.back().times = 1;
			rule of(t.r);
			if (t.r.empty(of.lasting(by).front().asks)) continue;
			const auto now = updated(of, older, by, t.all());
			for (const auto* given : { &older, &by })
				if (const auto out = of.as_given({ t.all(), now }, *given,
					of.lasting(*given)))
				{
					++said;
					CHECK(out->size() < now.size());
					CHECK(one_by_one(of.lasting(*out), 20) == one_by_one(now, 20));
				}
		}
		CHECK(said > 0);
	}

	// o1 = 0, then another value than the one before for so many steps. What the
	// steps ask comes again after two of them, with more changes to come.
	TEST_CASE("first steps that come again two by two") {
		table t(1, 4, 1);
		const auto zero = t.r.where([](size_t, size_t, size_t y) { return !y; }),
			other = t.r.where([](size_t p, size_t, size_t y) { return y != p; });
		auto after = [&](size_t times) {
			return updated(rule(t.r), { zero }, { { other, times }, t.r.top() },
				{ 0 }); };
		const auto last = one_by_one(after(20), 21);
		const auto many = after(1000000);
		for (size_t k = 0; k < last.size(); ++k)
			CHECK(at_step(many, 999980 + k) == last[k]);
	}

	// A goal is met at the first step at which it can for every input, else never.
	TEST_CASE("a goal is asked for once") {
		std::mt19937 rng(7);
		size_t late = 0, never = 0;
		for (size_t round = 0; round < 2000; ++round) {
			table t(1 + rng() % 2, 2 + rng() % 2, 1 + rng() % 2);
			const region asks = any_rule(t, rng, 3);
			// the goal can say something else at its first two steps
			const rule::steps goal = rng() % 2
				? rule::steps{ any_rule(t, rng, 2) }
				: rule::steps{ { any_rule(t, rng, 2), 2 }, any_rule(t, rng, 2) };
			const auto kept = t.kept(asks);
			auto after = [&](const region& steps, const std::vector<bool>& to) {
				std::vector<bool> from(t.places, true);
				for (size_t p = 0; p < t.places; ++p)
					for (size_t x = 0; x < t.inputs; ++x) {
						bool some = false;
						for (size_t y = 0; y < t.places; ++y)
							some = some || (to[y] && steps[t.at(p, x, y)]);
						if (!some) from[p] = false;
					}
				return from;
			};
			// where the goal is met n steps later; every set there can be has
			// come up long before the last one
			std::vector<std::vector<bool>> met;
			for (size_t n = 0; n < 200; ++n) {
				auto from = after(t.r.conj(asks,
					n < 2 ? goal.front().asks : goal.back().asks), kept);
				for (size_t k = n; k--; ) from = after(asks, from);
				met.push_back(std::move(from));
			}
			const size_t start = rng() % t.places;
			const auto now = rule_meeting_goal(t.r, { asks }, goal, [&](const region& w) {
				return w[t.at(start, 0, 0)]; });
			const auto first = std::ranges::find_if(met,
				[&](const auto& from) { return from[start]; });
			CHECK(now.has_value() == (first != met.end()));
			if (!now) { ++never; continue; }
			const size_t n = static_cast<size_t>(first - met.begin());
			late += n > 0;
			rule::steps right;
			if (n) right.emplace_back(asks, n);
			right.push_back(t.r.conj(asks,
				n < 2 ? goal.front().asks : goal.back().asks));
			right.push_back(asks);
			CHECK(*now == right);
		}
		CHECK(late > 50);
		CHECK(never > 50);
	}

	TEST_CASE("the parts, and what they ask together") {
		std::mt19937 rng(2);
		size_t several = 0;
		for (size_t round = 0; round < 600; ++round) {
			table t(2 + rng() % 2, 2, 2);
			const region f = any_rule(t, rng, 5);
			const auto w = t.kept(f);
			if (!any(w)) continue;
			auto r = t.r;
			rule of(r);
			const auto parts = parts_of(of, { f });
			const auto groups = t.groups(f, w);
			region all = r.top();
			for (const auto& p : parts) {
				CHECK(groups.contains(p.outputs));
				all = r.conj(all, p.asks[0].asks);
			}
			several += parts.size() > 1;
			for (const auto& p : parts) {
				region asks = r.bottom();
				for (size_t a = 0; a < r.n(); ++a) {
					const auto [q, x, z] = r.steps[a];
					if (f[a] && w[z]) asks = r.disj(asks, r.where(
						[&](size_t b, size_t i, size_t y) { return i == x
							&& t.same(b, q, p.outputs)
							&& t.same(y, z, p.outputs); }));
				}
				CHECK(p.asks == rule::steps{ asks });
			}
			// from every place, also one that no program comes to
			for (size_t s = 0; s < r.n(); ++s)
				CHECK(all[s] == (f[s] && w[r.steps[s].to]));
		}
		CHECK(several > 50);
	}

	// Only the first step asks something, and only of the value before it.
	TEST_CASE("a first step that reads the value played alone") {
		table t(1, 2, 1);
		const region was0 = t.r.where([](size_t p, size_t, size_t) { return !p; });
		const rule::steps asks{ was0, t.r.top() };
		rule of(t.r);
		const auto parts = parts_of(of, asks);
		REQUIRE(parts.size() == 1);
		CHECK(parts[0].asks == asks);
		const auto now = of.revised(parts_of(of, { t.r.top() }), parts);
		REQUIRE(now.size() == 1);
		CHECK(of.answered(now[0].asks[0].asks) == was0);
	}

	// o1 was 0 a step ago, and o1 or o2 is 1: so o1 is always 0 and o2 always 1
	TEST_CASE("a rule about the step before says something about this one") {
		table t(2, 2, 1);
		auto o = [&](size_t p, size_t k) { return t.value(p, k); };
		const region older = t.r.where([&](size_t p, size_t, size_t y) {
			return !o(p, 0) && (o(y, 0) || o(y, 1)); }),
			by = t.r.where([&](size_t, size_t, size_t y) { return !o(y, 1); });
		rule of(t.r);
		const auto parts = parts_of(of, { older });
		REQUIRE(parts.size() == 2);
		const auto now = of.revised(parts, parts_of(of, { by }));
		REQUIRE(now.size() == 2);
		// o1 = 0 has nothing to do with the update of o2
		CHECK(now[0].outputs == group{ 0 });
		CHECK(now[0].asks == parts[0].asks);
		CHECK(now[1].asks == rule::steps{ by });
	}

	TEST_CASE("what an update does not touch stays, a tie is revised together") {
		table t(3, 2, 1);
		auto o = [&](size_t p, size_t k) { return t.value(p, k); };
		rule of(t.r);
		const auto older = parts_of(of, { t.r.where([&](size_t, size_t, size_t y) {
			return o(y, 0) && o(y, 1) == o(y, 2); }) });
		REQUIRE(older.size() == 2);
		// o1 and o2 are not both 1: one of them, or o2 with o3, gives way
		const auto now = of.revised(older, parts_of(of, { t.r.where(
			[&](size_t, size_t, size_t y) { return !(o(y, 0) && o(y, 1)); }) }));
		region both = t.r.top();
		for (const auto& p : now) both = t.r.conj(both, p.asks[0].asks);
		CHECK(both == t.r.where([&](size_t, size_t, size_t y) {
			return o(y, 0) && !o(y, 1) && !o(y, 2); }));
	}
}
