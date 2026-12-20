// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "boolean_algebras/bv/bv_recurrence.h"
#include "boolean_algebras/bv/bv_observer.h"
#include "boolean_algebras/bv/bv_monitor.h"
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
	// Follow every reachable edge with every weight pair. A different
	// history reaching the same concrete state must give the same memory.
	for (unsigned l = 0; l < 16; ++l) {
		auto o = bv_observer::compile(*p, pair_at(l));
		REQUIRE(o);
		auto value = [&](unsigned s) { return two((s%4)*(l%4) + (s/4)*(l/4)); };
		auto start = o->initial();
		CHECK(start.value == value(9));
		std::map<unsigned, bv_observer::memory> memory{{9, start.state}};
		for (auto s : queue) for (unsigned u = 0; u < 4; ++u) {
			auto t = edge[s][u];
			auto out = o->next(memory.at(s), {{"i1", two(u)}});
			REQUIRE(out);
			CHECK(out->value == value(t));
			auto pos = memory.emplace(t, out->state).first;
			CHECK(pos->second == out->state);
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
	fields weight{{"o8", one}};
	auto w = p->check(weight, top);
	REQUIRE(w);
	CHECK_FALSE(w->holds);
	CHECK(w->tick == 1);
	CHECK_FALSE(w->pulse);
	// Both observation paths must include the drift even without inputs.
	auto observer = bv_observer::compile(*p, weight);
	auto monitor = bv_monitor::compile(*p, {weight});
	REQUIRE(observer);
	REQUIRE(monitor);
	auto a = observer->next(observer->initial().state, {});
	auto b = monitor->next(monitor->initial().state, {});
	REQUIRE(a);
	REQUIRE(b);
	CHECK(a->value == zero);
	CHECK(b->values == std::vector<std::string>{zero});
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

TEST_CASE("Emitted values may be forgotten, delayed balances may not") {
	auto diff = read_system("o21[0]:bv[3] = {2}:bv[3] && o22[0]:bv[3] = {3}:bv[3] && "
		"always (o21[t]:bv[3] = o21[t-1]:bv[3] + i21[t]:bv[3] && "
		"o22[t]:bv[3] = o21[t-1]:bv[3]).");
	REQUIRE(diff);
	CHECK_FALSE(bv_observer::compile(*diff, {{"o21","001"}}));
	auto direct = bv_observer::compile(*diff, {{"o21","001"},{"o22","111"}});
	REQUIRE(direct);
	CHECK(direct->state_bits() == 0);
	CHECK(direct->initial().value == "111");
	CHECK_FALSE(direct->next({}, {{"i21","102"}}));
	CHECK_FALSE(direct->next({}, {{"i21","1"}}));
	CHECK_FALSE(direct->next({}, {}));
	CHECK_FALSE(direct->next({0}, {{"i21","111"}}));
	auto tick = direct->next({}, {{"i21","110"}});
	REQUIRE(tick);
	CHECK(tick->value == "110");
	CHECK(tick->state.empty());

	auto lag = read_system("o21[0]:bv[3] = {0}:bv[3] && o22[0]:bv[3] = {0}:bv[3] && "
		"o23[0]:bv[3] = {0}:bv[3] && always (o21[t]:bv[3] = o21[t-1]:bv[3] + i21[t]:bv[3] && "
		"o22[t]:bv[3] = o22[t-1]:bv[3] + o21[t-1]:bv[3] && "
		"o23[t]:bv[3] = o23[t-1]:bv[3] + o22[t-1]:bv[3]).");
	REQUIRE(lag);
	auto delayed = bv_observer::compile(*lag, {{"o21","000"},{"o22","000"},{"o23","001"}});
	REQUIRE(delayed);
	CHECK(delayed->state_bits() == 9);
	CHECK_FALSE(delayed->next({0,2}, {{"i21","000"}}));
	auto s = delayed->initial();
	for (unsigned i = 0; i < 6; ++i) {
		auto t = delayed->next(s.state, {{"i21", i ? "000" : "001"}});
		REQUIRE(t);
		CHECK(t->value == std::bitset<3>(i ? i*(i-1)/2 : 0).to_string());
		s = *t;
	}
}

TEST_CASE("An even observation crosses limb boundaries without cancelling its power of two") {
	auto p = read_system("o24[0]:bv[384] = {0}:bv[384] && always "
		"(o24[t]:bv[384] = o24[t-1]:bv[384] + {1}:bv[384]).");
	REQUIRE(p);
	std::string zeros(351, '0');
	auto o = bv_observer::compile(*p, {{"o24", std::bitset<33>(3).to_string()+zeros}});
	REQUIRE(o);
	CHECK(o->state_bits() == 33);
	auto s = o->initial();
	REQUIRE(s.state.size() == 5);
	for (size_t i = 1; i < 16; ++i) {
		auto next = o->next(s.state, {});
		REQUIRE(next);
		CHECK(next->value == std::bitset<33>(3*i).to_string()+zeros);
		s = *next;
	}
}

TEST_CASE("Mixed precision coordinates share a byte") {
	auto p = read_system("o25[0]:bv[8] = {7}:bv[8] && o26[0]:bv[8] = {1}:bv[8] && "
		"always (o25[t]:bv[8] = o25[t-1]:bv[8] + {4}:bv[8] * i25[t]:bv[8] && "
		"o26[t]:bv[8] = o26[t-1]:bv[8] + o25[t-1]:bv[8] + {2}:bv[8] * i26[t]:bv[8] - {7}:bv[8]).");
	REQUIRE(p);
	auto o = bv_observer::compile(*p, {{"o25","00000000"},{"o26","00000001"}});
	REQUIRE(o);
	CHECK(o->state_bits() == 13);
	auto s = o->initial();
	unsigned x = 7, y = 1;
	auto byte = [](unsigned v) { return std::bitset<8>(v).to_string(); };
	for (unsigned i = 0; i < 256; ++i) {
		auto next = o->next(s.state, {{"i25",byte(i)},{"i26",byte(255-i)}});
		REQUIRE(next);
		y = (y+x+2*(255-i)-7)&255;
		x = (x+4*i)&255;
		CHECK(next->value == byte(y));
		s = *next;
	}
}

TEST_CASE("A joint observation shares coordinates and keeps the requested order") {
	auto p = read_system("o31[0]:bv[8] = {7}:bv[8] && o32[0]:bv[8] = {1}:bv[8] && "
		"always (o31[t]:bv[8] = o31[t-1]:bv[8] + {4}:bv[8] * i31[t]:bv[8] && "
		"o32[t]:bv[8] = o32[t-1]:bv[8] + o31[t-1]:bv[8] + {2}:bv[8] * i32[t]:bv[8] - {7}:bv[8]).");
	REQUIRE(p);
	fields a{{"o31","00000001"},{"o32","00000000"}};
	fields b{{"o31","00000000"},{"o32","00000001"}};
	CHECK_FALSE(bv_monitor::compile(*p, {}));
	CHECK_FALSE(bv_monitor::compile(*p, {a, {{"o31","00000001"}}}));
	CHECK_FALSE(bv_monitor::compile(*p, std::vector<fields>(33, a)));
	auto m = bv_monitor::compile(*p, {b,a,b});
	REQUIRE(m);
	CHECK(m->state_bits() == 13);
	auto r = m->initial();
	CHECK_FALSE(m->next({0,32}, {{"i31","00000000"},{"i32","00000000"}}));
	unsigned x = 7, y = 1;
	auto byte = [](unsigned v) { return std::bitset<8>(v).to_string(); };
	for (unsigned i = 0; i < 256; ++i) {
		auto t = m->next(r.state, {{"i31",byte(i)},{"i32",byte(255-i)}});
		REQUIRE(t);
		y = (y+x+2*(255-i)-7)&255;
		x = (x+4*i)&255;
		CHECK(t->applied);
		CHECK(t->values == std::vector<std::string>{byte(y),byte(x),byte(y)});
		r = *t;
	}
}

TEST_CASE("A simultaneous transfer either updates both balances or holds both") {
	auto parsed = api<node_t>::get_spec_as_written(
		"o41[0]:bv[4] = {12}:bv[4] && o42[0]:bv[4] = {6}:bv[4] && always ("
		"(i41[t]:bv[4] <= o41[t-1]:bv[4] && i41[t]:bv[4] <= {15}:bv[4] - o42[t-1]:bv[4] && "
		"i42[t]:bv[4] != {0}:bv[4]) ? "
		"(o41[t]:bv[4] = o41[t-1]:bv[4] - i41[t]:bv[4] && "
		"o42[t]:bv[4] = o42[t-1]:bv[4] + i41[t]:bv[4]) : "
		"(o41[t]:bv[4] = o41[t-1]:bv[4] && o42[t]:bv[4] = o42[t-1]:bv[4])).");
	REQUIRE(parsed.has_value());
	CHECK_FALSE(plan::compile<node_t>(parsed.value()));
	fields a{{"o41","0001"},{"o42","0000"}}, b{{"o41","0000"},{"o42","0001"}};
	fields sum{{"o41","0001"},{"o42","0001"}};
	auto m = bv_monitor::compile_guarded<node_t>(parsed.value(), {a,b,sum});
	REQUIRE(m);
	CHECK(m->state_bits() == 4);
	auto just_sum = bv_monitor::compile_guarded<node_t>(parsed.value(), {sum});
	REQUIRE(just_sum);
	CHECK(just_sum->state_bits() == 4); // constant total, variable guard
	auto names = m->input_names();
	REQUIRE(names.size() == 2);
	auto bits = [](unsigned v) { return std::bitset<4>(v).to_string(); };
	for (unsigned paid = 0; paid <= 9; ++paid) {
		auto s = m->next(m->initial().state, {{"i41",bits(paid)},{"i42","0001"}});
		REQUIRE(s);
		CHECK(s->applied);
		for (unsigned u = 0; u < 16; ++u) for (unsigned flag : {0u,1u,15u}) {
			auto event = fields{{"i41",bits(u)},{"i42",bits(flag)}};
			auto t = m->next(s->state, event);
			REQUIRE(t);
			bool take = flag && u <= 12-paid && 6+paid+u <= 15;
			auto total = paid + (take ? u : 0);
			CHECK(t->applied == take);
			CHECK(t->values == std::vector<std::string>{bits(12-total),bits(6+total),bits(2)});
			if (!take) CHECK(t->state == s->state);
			auto native = m->initial_words();
			REQUIRE(native);
			native->state = s->state;
			std::array<std::uint64_t,2> input{u,flag};
			if (names[0] == "i42") std::swap(input[0], input[1]);
			REQUIRE(m->step_words(*native, input));
			CHECK(native->applied == take);
			CHECK(native->state == t->state);
			CHECK(native->values == std::vector<std::uint64_t>{12-total,6+total,2});
		}
	}
	auto s = m->initial_words();
	REQUIRE(s);
	const auto before = *s;
	CHECK_FALSE(m->step_words(*s, std::array<std::uint64_t,2>{0,16}));
	CHECK_FALSE(m->step_words(*s, {}));
	CHECK(s->values == before.values);
	CHECK(s->state == before.state);
	CHECK(s->applied == before.applied);
	CHECK_FALSE(m->next({}, {{"i41","0000"},{"i42","0000"}}));
	CHECK_FALSE(m->next(m->initial().state, {{"i41","11x1"},{"i42","0000"}}));

	// Identical payments can apply twice, then hold when room runs out.
	// A zero payment still counts, even though the balances do not change.
	const fields pay{{"i41","0100"},{"i42","0001"}};
	const fields zero{{"i41","0000"},{"i42","0001"}};
	std::vector<fields> events{pay,pay,pay,pay,zero};
	auto log = m->replay(events);
	REQUIRE(log);
	REQUIRE(log->size() == 4);
	CHECK(log->at(0).tick == 0);
	CHECK(log->at(0).values == m->initial().values);
	CHECK(log->at(1).tick == 1);
	CHECK(log->at(2).tick == 2);
	CHECK(log->at(2).values == std::vector<std::string>{"0100","1110","0010"});
	CHECK(log->at(3).tick == 5);
	CHECK(log->at(3).values == log->at(2).values);
	events.back() = pay;
	events.back()["i42"] = "000x";
	CHECK_FALSE(m->replay(events));
	events.back().erase("i42");
	CHECK_FALSE(m->replay(events));
	auto empty = m->replay({});
	REQUIRE(empty);
	REQUIRE(empty->size() == 1);
	CHECK(empty->front().values == m->initial().values);
}

TEST_CASE("A hold can make an already emitted value observable again") {
	const std::string init = "o51[0]:bv[3] = {2}:bv[3] && o52[0]:bv[3] = {3}:bv[3] && ";
	const std::string step = "(o51[t]:bv[3] = o51[t-1]:bv[3] + i51[t]:bv[3] && "
		"o52[t]:bv[3] = o51[t-1]:bv[3])";
	const std::string hold = "(o51[t]:bv[3] = o51[t-1]:bv[3] && o52[t]:bv[3] = o52[t-1]:bv[3])";
	const std::string test = "i52[t]:bv[3] = {1}:bv[3]";
	fields l{{"o51","001"},{"o52","111"}};
	auto p = read_system(init+"always "+step+".");
	REQUIRE(p);
	auto free = bv_monitor::compile(*p, {l,l});
	REQUIRE(free);
	CHECK(free->state_bits() == 0);
	auto guarded = [&](const std::string& source) {
		auto parsed = api<node_t>::get_spec_as_written(init+"always ("+source+").");
		REQUIRE(parsed.has_value());
		return bv_monitor::compile_guarded<node_t>(parsed.value(), {l,l});
	};
	auto m = guarded(test+" ? "+step+" : "+hold);
	REQUIRE(m);
	CHECK(m->state_bits() == 3);
	auto s = m->initial();
	CHECK(s.values[0] == "111");
	for (const auto& flag : {"000","001","000","000"}) {
		auto t = m->next(s.state, {{"i51", "100"},{"i52", flag}});
		REQUIRE(t);
		CHECK(t->values[0] == (t->applied ? "100" : s.values[0]));
		s = *t;
	}
	CHECK(s.values[0] == "100");
	CHECK_FALSE(guarded(step));
	CHECK_FALSE(guarded(test+" ? "+step+" : "+step));
	CHECK_FALSE(guarded(test+" ? "+step+" : o51[t]:bv[3] = o51[t-1]:bv[3]"));
	CHECK_FALSE(guarded("o51[t]:bv[3] = {1}:bv[3] ? "+step+" : "+hold));
	CHECK_FALSE(guarded("o51[t-1]:bv[3] * i51[t]:bv[3] = {0}:bv[3] ? "+step+" : "+hold));
	CHECK_FALSE(guarded("("+test+" || "+test+") ? "+step+" : "+hold));
}

TEST_CASE("Wide guards compare wrapped unsigned words, including a partial top limb") {
	auto parsed = api<node_t>::get_spec_as_written(
		"o53[0]:bv[65] = {1}:bv[65] && always ("
		"(i53[t]:bv[65] > o53[t-1]:bv[65] - {2}:bv[65]) ? "
		"o53[t]:bv[65] = o53[t-1]:bv[65] + i53[t]:bv[65] : "
		"o53[t]:bv[65] = o53[t-1]:bv[65]).");
	REQUIRE(parsed.has_value());
	auto m = bv_monitor::compile_guarded<node_t>(parsed.value(),
		{{{"o53",std::string(64,'0')+"1"}}});
	REQUIRE(m);
	CHECK_FALSE(m->initial_words());
	auto s = m->next(m->initial().state, {{"i53",std::string(65,'1')}});
	REQUIRE(s);
	CHECK_FALSE(s->applied);
	CHECK(s->values == m->initial().values);
}

TEST_CASE("Constant modular difference does not determine unsigned order") {
	auto spec = api<node_t>::get_spec_as_written(
		"o61[0]:bv[3] = {0}:bv[3] && o62[0]:bv[3] = {1}:bv[3] && always ("
		"(o61[t-1]:bv[3] < o62[t-1]:bv[3]) ? "
		"(o61[t]:bv[3] = o61[t-1]:bv[3] + i61[t]:bv[3] && "
		"o62[t]:bv[3] = o62[t-1]:bv[3] + i61[t]:bv[3]) : "
		"(o61[t]:bv[3] = o61[t-1]:bv[3] && o62[t]:bv[3] = o62[t-1]:bv[3])).");
	REQUIRE(spec.has_value());
	auto m = bv_monitor::compile_guarded<node_t>(spec.value(), {{{"o61","111"},{"o62","001"}}});
	REQUIRE(m);
	CHECK(m->state_bits() == 3);
	auto reset = m->initial();
	auto a = m->next(reset.state, {{"i61","111"}});
	REQUIRE(a);
	CHECK(a->applied); // (0,1) -> (7,0)
	CHECK(a->values == reset.values);
	CHECK(a->state != reset.state);
	auto b = m->next(a->state, {{"i61","111"}});
	REQUIRE(b);
	CHECK_FALSE(b->applied);
	CHECK(b->state == a->state);
	CHECK(b->values == reset.values);
}

TEST_CASE("An equality guard shares one coordinate with the difference readout") {
	auto spec = api<node_t>::get_spec_as_written(
		"o71[0]:bv[40] = {0}:bv[40] && o72[0]:bv[40] = {0}:bv[40] && always ("
		"(o71[t-1]:bv[40] = o72[t-1]:bv[40]) ? "
		"(o71[t]:bv[40] = o71[t-1]:bv[40] + i71[t]:bv[40] && "
		"o72[t]:bv[40] = o72[t-1]:bv[40] + i72[t]:bv[40]) : "
		"(o71[t]:bv[40] = o71[t-1]:bv[40] && o72[t]:bv[40] = o72[t-1]:bv[40])).");
	REQUIRE(spec.has_value());
	fields diff{{"o71",std::bitset<40>(1).to_string()},{"o72",std::string(40,'1')}};
	auto m = bv_monitor::compile_guarded<node_t>(spec.value(), {diff});
	REQUIRE(m);
	CHECK(m->state_bits() == 40);
	auto s = m->initial_words();
	REQUIRE(s);
	std::array<std::uint64_t,2> u{0,1};
	if (m->input_names().front() == "i72") std::swap(u[0], u[1]);
	REQUIRE(m->step_words(*s, u));
	CHECK(s->applied);
	const auto wrapped = (std::uint64_t(1) << 40) - 1;
	CHECK(s->values[0] == wrapped);
	REQUIRE(m->step_words(*s, u));
	CHECK_FALSE(s->applied);
	CHECK(s->values[0] == wrapped);
}

TEST_CASE("A disequality guard needs only the significant bits of its state difference") {
	auto spec = api<node_t>::get_spec_as_written(
		"o73[0]:bv[3] = {1}:bv[3] && o74[0]:bv[3] = {0}:bv[3] && always ("
		"({2}:bv[3] * o73[t-1]:bv[3] + i75[t]:bv[3] != "
		"{2}:bv[3] * o74[t-1]:bv[3] + {1}:bv[3]) ? "
		"(o73[t]:bv[3] = o73[t-1]:bv[3] + i73[t]:bv[3] && "
		"o74[t]:bv[3] = o74[t-1]:bv[3] + i74[t]:bv[3]) : "
		"(o73[t]:bv[3] = o73[t-1]:bv[3] && o74[t]:bv[3] = o74[t-1]:bv[3])).");
	REQUIRE(spec.has_value());
	auto m = bv_monitor::compile_guarded<node_t>(spec.value(), {{{"o73","000"},{"o74","000"}}});
	REQUIRE(m);
	CHECK(m->state_bits() == 2);
	fields event{{"i73","011"},{"i74","000"},{"i75","111"}};
	auto s = m->initial();
	for (const auto& flag : {"111","000","001"}) {
		event["i75"] = flag;
		auto t = m->next(s.state, event);
		REQUIRE(t);
		CHECK(t->applied == (event["i75"] == "000"));
		s = *t;
	}
}
