// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "boolean_algebras/bv/bv_recurrence.h"
#include <bitset>

namespace {
using plan = bv_recurrence;
using fields = plan::fields;
std::optional<plan> read_system(const std::string& s) {
	auto parsed = api<node_t>::get_spec_as_written(s);
	REQUIRE_MESSAGE(parsed.has_value(), s);
	return plan::compile<node_t>(parsed.value());
}
std::string two(unsigned n) { return std::bitset<2>(n).to_string(); }
fields pair_at(unsigned i) { return {{"o1", two(i)}, {"o2", two(i/4)}}; }
}

TEST_CASE("Coupled equations with an even first pivot agree with concrete reachability") {
	auto p = read_system("o1[0]:bv[2] = {1}:bv[2] && o2[0]:bv[2] = {2}:bv[2] && "
		"always (o2[t]:bv[2] = {2}:bv[2] * o1[t]:bv[2] + o2[t-1]:bv[2] + i1[t]:bv[2] && "
		"o1[t]:bv[2] = o1[t-1]:bv[2] + o2[t]:bv[2]).");
	REQUIRE(p);
	do_gc();
	CHECK(p->initial() == pair_at(9));
	// Enumerate the original equalities, without using elimination.
	unsigned edge[16][4]{};
	for (unsigned s = 0; s < 16; ++s) for (unsigned u = 0; u < 4; ++u) {
		unsigned solutions = 0;
		for (unsigned t = 0; t < 16; ++t)
			if (t/4 == (2*(t%4) + s/4 + u)%4 && t%4 == (s%4 + t/4)%4) {
				++solutions;
				edge[s][u] = t;
			}
		REQUIRE(solutions == 1);
		auto v = p->next(pair_at(s), {{"i1", two(u)}});
		REQUIRE(v);
		CHECK(*v == pair_at(edge[s][u]));
	}
	// Fill the whole table before a path can visit a later state.
	for (unsigned s = 0; s < 16; ++s) for (unsigned u = 0; u < 4; ++u) {
		unsigned t = s;
		for (unsigned k = 0; k <= 19; ++k) {
			CHECK(p->advance(pair_at(s), {{"i1", two(u)}}, k) == pair_at(t));
			t = edge[t][u];
		}
	}
	// BFS to a fixed point, no assumed horizon. Compare every linear
	// observable and target, including non-unit weights.
	std::array<int, 16> distance;
	distance.fill(-1);
	std::vector<unsigned> queue{9};
	distance[9] = 0;
	for (size_t i = 0; i < queue.size(); ++i) {
		auto s = queue[i];
		for (auto t : edge[s]) if (distance[t] == -1) {
			distance[t] = distance[s] + 1;
			queue.push_back(t);
		}
	}
	for (unsigned l = 0; l < 16; ++l) for (unsigned k = 0; k < 4; ++k) {
		auto ok = [&](unsigned s) { return ((l%4)*(s%4) + (l/4)*(s/4))%4 == k; };
		auto w = p->check(pair_at(l), two(k));
		REQUIRE(w);
		auto bad = std::find_if_not(queue.begin(), queue.end(), ok);
		REQUIRE(w->holds == (bad == queue.end()));
		if (w->holds) continue;
		CHECK(w->tick == size_t(distance[*bad]));
		if (w->pulse) CHECK(*w->pulse == "i1");
		unsigned s = 9;
		for (size_t i = 0; i < w->tick; ++i) s = edge[s][i == 0 && w->pulse];
		CHECK_FALSE(ok(s));
	}
}

TEST_CASE("An independent input pulse can first appear at the last required tick") {
	auto p = read_system("o3[0]:bv[3] = 0:bv[3] && o4[0]:bv[3] = 0:bv[3] && "
		"o5[0]:bv[3] = 0:bv[3] && always ("
		"o3[t]:bv[3] = o3[t-1]:bv[3] + i2[t]:bv[3] - i3[t]:bv[3] && "
		"o4[t]:bv[3] = o4[t-1]:bv[3] + o3[t-1]:bv[3] && "
		"o5[t]:bv[3] = o5[t-1]:bv[3] + o4[t-1]:bv[3]).");
	REQUIRE(p);
	auto w = p->check({{"o3","000"}, {"o4","000"}, {"o5","001"}}, "000");
	REQUIRE(w);
	REQUIRE_FALSE(w->holds);
	CHECK(w->tick == 3);
	REQUIRE(w->pulse);
	auto state = p->initial();
	for (size_t i = 1; i <= 3; ++i) {
		fields event{{"i2","000"}, {"i3","000"}};
		if (i == 1) event.at(*w->pulse) = "001";
		auto t = p->next(state, event);
		REQUIRE(t);
		state = *t;
		CHECK((state.at("o5") != "000") == (i == 3));
	}
}

TEST_CASE("Conservation is modular and survives wraparound") {
	auto p = read_system("o6[0]:bv[24] = {2}:bv[24] && o7[0]:bv[24] = {5}:bv[24] && "
		"always (o6[t]:bv[24] = o6[t-1]:bv[24] - i4[t]:bv[24] && "
		"o7[t]:bv[24] = o7[t-1]:bv[24] + i4[t]:bv[24]).");
	REQUIRE(p);
	auto bits = [](unsigned u) { return std::bitset<24>(u).to_string(); };
	fields l{{"o6", bits(1)}, {"o7", bits(1)}}, event{{"i4", bits(3)}};
	auto w = p->check(l, bits(7));
	REQUIRE(w);
	CHECK(w->holds);
	auto t = p->next(p->initial(), event);
	REQUIRE(t);
	CHECK(t->at("o6") == bits(0xffffff));
	CHECK(t->at("o7") == bits(8));
	CHECK(p->advance(p->initial(), event, UINT64_MAX) ==
		fields{{"o6", bits(5)}, {"o7", bits(2)}});
	CHECK_FALSE(p->next({}, event));
	CHECK_FALSE(p->next(l, {}));
	CHECK_FALSE(p->next(l, {{"i4", bits(1)}, {"i5", bits(0)}}));
	CHECK_FALSE(p->advance(l, {{"i4", "1"}}, 0));
	CHECK_FALSE(p->check(l, "0"));
	CHECK_FALSE(p->check({{"o6", bits(1)}}, bits(0)));
	CHECK_FALSE(p->next(l, {{"i4", std::string(24, '2')}}));
}

TEST_CASE("384-bit inverse, arithmetic one, Boolean top and zero-input drift") {
	auto p = read_system("o8[0]:bv[384] = 1:bv[384] && always "
		"({3}:bv[384] * o8[t]:bv[384] = o8[t-1]:bv[384] + {1}:bv[384]).");
	REQUIRE(p);
	std::string zero(384, '0'), top(384, '1'), one = zero;
	one.back() = '1';
	CHECK(p->initial().at("o8") == top);
	fields z{{"o8", zero}};
	CHECK(p->next(p->initial(), {}) == z);
	// (2 * 2^384 + 1)/3
	std::string inverse;
	for (int i = 0; i < 191; ++i) inverse += "10";
	inverse += "11";
	CHECK(p->next(z, {}) == fields{{"o8", inverse}});
	auto w = p->check({{"o8", one}}, top);
	REQUIRE(w);
	CHECK_FALSE(w->holds);
	CHECK(w->tick == 1);
	CHECK_FALSE(w->pulse);
}

TEST_CASE("Unsupported shapes give no verdict") {
	const std::string a = "o9[0]:bv[4] = {3}:bv[4] && ";
	const std::string b = "o10[0]:bv[4] = {6}:bv[4] && ";
	const std::string x = "o9[t]:bv[4]", y = "o10[t]:bv[4]", lag = "o9[t-1]:bv[4]";
	CHECK_FALSE(read_system("always " + x + " = " + lag + "."));
	CHECK_FALSE(read_system(a + b + "always (" + x + " + " + y + " = " + lag
		+ " && " + y + " + " + x + " = o10[t-1]:bv[4])."));
	CHECK_FALSE(read_system(a + "always " + x + " = {8}:bv[4] * " + lag
		+ " + {8}:bv[4] * " + lag + "."));
	CHECK_FALSE(read_system("o11[0]:bv[385] = {1}:bv[385] && "
		"always o11[t]:bv[385] = o11[t-1]:bv[385]."));
	CHECK_FALSE(read_system(a + "always " + x + " = " + lag + " + o10[t-1]:bv[4]."));
	CHECK_FALSE(read_system(a + "always {2}:bv[4] * " + x + " = " + lag + "."));
	CHECK_FALSE(read_system(a + "always " + x + " = " + lag + " * i9[t]:bv[4]."));
	CHECK_FALSE(read_system(a + "always " + x + " = o9[t-2]:bv[4]."));
	CHECK_FALSE(read_system(a + "always " + x + " = " + lag + " + i9[t-1]:bv[4]."));
	CHECK_FALSE(read_system(a + "sometimes " + x + " = " + lag + "."));
	CHECK_FALSE(read_system(a + "always " + x + " = " + lag + " - " + lag + " + {1}:bv[4]."));
	CHECK_FALSE(read_system(a + b + "always (" + x + " = {5}:bv[4] && "
		+ y + " = o10[t-1]:bv[4] + {1}:bv[4])."));
	// Both rows have a lag until elimination cancels the second.
	CHECK_FALSE(read_system(a + b + "always (" + x + " = " + lag + " && "
		+ y + " + " + x + " = " + lag + ")."));
	auto parsed = api<node_t>::get_spec_as_written(a + "always " + x + " = " + lag + ".");
	REQUIRE(parsed.has_value());
	REQUIRE(plan::compile<node_t>(parsed.value()));
	auto prev = bv_widening;
	bv_widening = true;
	auto refused = plan::compile<node_t>(parsed.value());
	bv_widening = prev;
	CHECK_FALSE(refused);
}
