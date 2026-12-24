// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The run side of far fixed steps (build_far_run, far_run and the
// interpreter's registry, src/satisfiability.tmpl.h and
// src/interpreter.tmpl.h). Each case is near enough for the step-by-step
// computation to be fast, with the run side forced on, so the two can be
// compared: the executables are equivalent at every step, the window-sized
// formula of each warm-up step has the same solutions as the executable at
// that step, and a run plays what the step-by-step run plays.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace {

// Sets the hooks of the run side while alive and clears its counters.
struct run_hooks {
	continuation_schedule_setting mode;
	int_t min_run, inject;
	bool inject_fail, own_step;
	explicit run_hooks(continuation_schedule_setting m, int_t giveup = -1,
		bool fail = false)
		: mode(continuation_run_mode), min_run(continuation_run_min_run),
		  inject(continuation_run_inject_giveup),
		  inject_fail(continuation_run_inject_demote_fail),
		  own_step(own_step_bodies)
	{
		// a part asked at each step alone takes neither executable
		own_step_bodies = false;
		continuation_run_mode = m;
		continuation_run_min_run = 0;
		continuation_run_inject_giveup = giveup;
		continuation_run_inject_demote_fail = fail;
		continuation_run_engaged = 0;
		continuation_run_served = 0;
		continuation_run_demoted = 0;
		continuation_run_demote_failed = 0;
		for (size_t& f : continuation_run_fallback) f = 0;
	}
	~run_hooks() {
		continuation_run_mode = mode;
		continuation_run_min_run = min_run;
		continuation_run_inject_giveup = inject;
		continuation_run_inject_demote_fail = inject_fail;
		own_step_bodies = own_step;
	}
	run_hooks(const run_hooks&) = delete;
	run_hooks& operator=(const run_hooks&) = delete;
};

size_t fallbacks(continuation_run_fallback_reason why) {
	return continuation_run_fallback[static_cast<size_t>(why)];
}

trefs io_vars_of(tref fm) {
	return tau::get(fm).select_top(is_child<node_t, tau::io_var>);
}

// The always part of the one path of @p spec after normalization.
tref always_of(const char* spec) {
	auto n = normalize_with_temp_simp<node_t>(spec_or_fail(spec));
	REQUIRE( n.has_value() );
	REQUIRE( get_dnf_wff_clauses<node_t>(n.value()).size() == size_t{ 1 } );
	tref aw = tau::get(n.value()).find_top(
		is_child<node_t, tau::wff_always>);
	REQUIRE( aw != nullptr );
	return aw;
}

// @p f at step @p t, every position after t bound existentially and the
// result normalized.
tref exists_after(tref f, int_t t) {
	auto at = fm_at_time_point<node_t>(f, io_vars_of(f), t);
	REQUIRE( at.has_value() );
	tref g = at.value();
	trefs later;
	for (tref v : io_vars_of(g))
		if (is_io_initial<node_t>(v) && get_io_time_point<node_t>(v) > t)
			later.push_back(v);
	std::sort(later.begin(), later.end(), [](tref a, tref b) {
		return get_io_time_point<node_t>(a)
			> get_io_time_point<node_t>(b); });
	for (tref v : later) g = tau::build_wff_ex(v, g, false);
	auto n = normalize_non_temp<node_t>(g);
	REQUIRE( n.has_value() );
	return n.value();
}

bool equivalent(tref a, tref b) {
	auto ab = is_nso_impl<node_t>(a, b);
	auto ba = is_nso_impl<node_t>(b, a);
	REQUIRE( ab.has_value() );
	REQUIRE( ba.has_value() );
	return ab.value() && ba.value();
}

// The outputs of @p steps steps of @p spec, one "name := value" line each,
// in order.
std::vector<std::string> run_of(const char* spec, size_t steps,
	std::vector<std::string>* errors = nullptr)
{
	std::vector<std::string> lines;
	io_context<node_t> ctx;
	auto maybe_i = interpreter<node_t>::make_interpreter(spec_or_fail(spec),
		ctx);
	REQUIRE( maybe_i.has_value() );
	auto& i = maybe_i.value();
	for (size_t k = 0; k < steps; ++k) {
		auto s = i.step();
		if (!s.has_value()) {
			if (errors) {
				std::string text;
				for (const auto& n : s.report().nodes())
					text += std::string(s.report().str(n.key)) + "\n";
				errors->push_back(text);
			}
			lines.push_back("failed");
			continue;
		}
		REQUIRE( s.value().first.has_value() );
		std::vector<std::string> step_lines;
		for (const auto& [var, value] : s.value().first.value())
			step_lines.push_back(tau::get(var).to_str() + " := "
				+ tau::get(value).to_str());
		std::sort(step_lines.begin(), step_lines.end());
		lines.insert(lines.end(), step_lines.begin(), step_lines.end());
	}
	return lines;
}

// The values of a run_of run by stream and step: the line "o1[4] := 1"
// gives runs["o1"][4] = "1".
std::map<std::string, std::map<int_t, std::string>> by_stream(
	const std::vector<std::string>& lines)
{
	std::map<std::string, std::map<int_t, std::string>> runs;
	for (const std::string& line : lines) {
		const size_t open = line.find('['), close = line.find(']'),
			eq = line.find(" := ");
		if (open == std::string::npos || close == std::string::npos
			|| eq == std::string::npos || close < open) continue;
		runs[line.substr(0, open)][static_cast<int_t>(std::stol(
			line.substr(open + 1, close - open - 1)))]
				= line.substr(eq + 4);
	}
	return runs;
}

// The messages of the errors and warnings of @p rep, one per node.
std::vector<std::string> messages_of(const report& rep) {
	std::vector<std::string> out;
	for (size_t k = 0; k < rep.nodes().size(); ++k)
		if (diag::is_error(rep.nodes()[k].tag)
			|| diag::is_warning(rep.nodes()[k].tag))
			out.push_back(rep.format_message(k));
	return out;
}

size_t count_of(const std::vector<std::string>& msgs, const std::string& m) {
	return static_cast<size_t>(std::ranges::count_if(msgs,
		[&](const std::string& x) {
			return x.find(m) != std::string::npos; }));
}

// The update @p psi after @p before steps of @p spec, then @p after
// steps: the outputs of all steps, and the errors and warnings of the
// update in @p update_messages; @p performed tells whether it was made.
std::vector<std::string> run_with_update(const char* spec, size_t before,
	const char* psi, size_t after, std::vector<std::string>& update_messages,
	bool& performed)
{
	std::vector<std::string> lines;
	io_context<node_t> ctx;
	auto maybe_i = interpreter<node_t>::make_interpreter(spec_or_fail(spec),
		ctx);
	REQUIRE( maybe_i.has_value() );
	auto& i = maybe_i.value();
	auto play = [&](size_t steps) {
		for (size_t k = 0; k < steps; ++k) {
			auto s = i.step();
			REQUIRE( s.has_value() );
			REQUIRE( s.value().first.has_value() );
			std::vector<std::string> step_lines;
			for (const auto& [var, value] : s.value().first.value())
				step_lines.push_back(tau::get(var).to_str() + " := "
					+ tau::get(value).to_str());
			std::sort(step_lines.begin(), step_lines.end());
			lines.insert(lines.end(), step_lines.begin(),
				step_lines.end());
		}
	};
	play(before);
	auto u = i.update(spec_or_fail(psi));
	REQUIRE( u.has_value() );
	performed = u.value();
	update_messages = messages_of(u.report());
	play(after);
	return lines;
}

} // namespace

TEST_SUITE("far fixed steps: the run side") {

	TEST_CASE("the interpreter keeps the walk across long gaps") {
		run_hooks h(continuation_schedule_setting::automatic);
		io_context<node_t> ctx;
		auto built = interpreter<node_t>::make_interpreter(spec_or_fail(
			"always (o1[t]:bv[1] = o1[t-1]:bv[1]' && "
			"o1[50000]:bv[1] = 0 && o1[100001]:bv[1] = 1)."), ctx);
		REQUIRE(built.has_value());
		auto& i = built.value();
		REQUIRE(i.ubt_ctn.size() == 1);
		REQUIRE(i.ubt_ctn.front().size() == 1);
		// The stored part has the two pins, the relative body and
		// the last instance. No step in the middle is materialized.
		CHECK(io_vars_of(i.ubt_ctn[0][0]->get()).size() <= 6);
		for (int pass = 0; pass < 2; ++pass) {
			if (pass) REQUIRE(i.reset().has_value());
			for (int k = 0; k < 3; ++k) {
				auto step = i.step();
				REQUIRE(step.has_value());
				REQUIRE(step.value().first.has_value());
				const auto& values = *step.value().first;
				REQUIRE(values.size() == 1);
				CHECK(tau::get(values.begin()->second).to_str()
					== std::to_string(k % 2));
			}
		}
		CHECK(continuation_run_demoted == 0);
		CHECK(continuation_run_served >= 6);
	}

	TEST_CASE("reset restores the full prefix after a failed fallback") {
		run_hooks h(continuation_schedule_setting::force, 1, true);
		io_context<node_t> ctx;
		auto built = interpreter<node_t>::make_interpreter(spec_or_fail(
			"always (o1[t]:bv[1] = o1[t-1]:bv[1] && "
			"o1[8]:bv[1] = 1)."), ctx);
		REQUIRE(built.has_value());
		auto& i = built.value();
		REQUIRE(i.step().has_value());
		REQUIRE_FALSE(i.step().has_value());
		REQUIRE(continuation_run_demote_failed == 1);
		REQUIRE(i.reset().has_value());
		for (int k = 0; k < 11; ++k) {
			auto step = i.step();
			REQUIRE(step.has_value());
			REQUIRE(step.value().first.has_value());
			const auto& values = *step.value().first;
			REQUIRE(values.size() == 1);
			CHECK(tau::get(values.begin()->second).to_str() == "1");
		}
	}

	// o1 is constant and 1 at 40: the executable of the run side is the
	// step-by-step one at every step, and the formula a warm-up step asks
	// has the same solutions as the executable at that step, given the
	// conjuncts with a last position before it (which a valid history
	// holds).
	TEST_CASE("lookahead: executables and window-sized formulas agree") {
		const char* spec = "always (o1[t]:bv[1] = o1[t-1]:bv[1] "
			"&& o1[40]:bv[1] = 1).";
		tref aw = always_of(spec);
		tref head = nullptr;
		{
			run_hooks h(continuation_schedule_setting::off);
			auto x = transform_to_execution<node_t>(aw, 0, false, 0);
			REQUIRE( x.has_value() );
			head = x.value();
		}
		run_hooks h(continuation_schedule_setting::force);
		auto fb = build_far_run<node_t>(aw, 0, 0);
		REQUIRE( fb.executable != nullptr );
		REQUIRE( fb.run != nullptr );
		CHECK( continuation_run_engaged == 1 );
		auto compact = build_far_run_with_walk<node_t>(aw, 0, 0, true);
		REQUIRE(compact.run != nullptr);
		REQUIRE(compact.executable != nullptr);
		const tref expanded = tau::build_wff_and(compact.executable,
			compact.run->omitted_prefix());
		const far_run<node_t>& run = *fb.run;
		CHECK( run.s == 1 );
		CHECK( run.P == 41 );
		CHECK( get_max_initial<node_t>(io_vars_of(fb.executable)) == 41 );
		CHECK( get_max_shift<node_t>(io_vars_of(fb.executable)) == 1 );
		for (int_t t : { 0, 1, 2, 20, 40, 41, 42, 45 }) {
			CAPTURE(t);
			auto xr = fm_at_time_point<node_t>(fb.executable,
				io_vars_of(fb.executable), t);
			auto xh = fm_at_time_point<node_t>(head, io_vars_of(head), t);
			REQUIRE( xr.has_value() );
			REQUIRE( xh.has_value() );
			CHECK( equivalent(xr.value(), xh.value()) );
			auto restored = fm_at_time_point<node_t>(expanded,
				io_vars_of(expanded), t);
			REQUIRE(restored.has_value());
			CHECK(equivalent(restored.value(), xr.value()));
		}
		for (int_t t = 0; t <= run.P + 2; ++t) {
			CAPTURE(t);
			tref z = run.surrogate(t);
			REQUIRE( z != nullptr );
			// what the surrogate leaves out: the fixed conjuncts and the
			// instances of U with a last position before t
			tref low = tau::_T();
			for (const auto& [g, c] : run.fixed)
				if (g < t) low = tau::build_wff_and(low, c->get());
			for (int_t u = run.s; u < t && u < run.run_end; ++u) {
				auto inst = fm_at_time_point<node_t>(run.U->get(),
					io_vars_of(run.U->get()), u);
				REQUIRE( inst.has_value() );
				low = tau::build_wff_and(low, inst.value());
			}
			tref lhs = exists_after(fb.executable, t);
			auto rhs = normalize_non_temp<node_t>(tau::build_wff_and(low,
				exists_after(z, t)));
			REQUIRE( rhs.has_value() );
			CHECK( equivalent(lhs, rhs.value()) );
		}
	}

	// A read back guarded by a time constraint: the tail alone fixes
	// nothing at its own step, and the flag of the guard, which keeps its
	// last initial value, is what X fixes at its last position. The run
	// side builds the part, with the highest fixed position and the
	// lookback of the step-by-step executable, and its runs are the
	// step-by-step ones. In the last, the guard [t > 1] leaves the step
	// 1 instance out, which o1[0] = 1 and o1[1] = 0 would contradict.
	TEST_CASE("a guarded read back is built with its walk") {
		const char* specs[] = {
			("always (([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]) "
				"&& o1[20]:bv[1] = 1)."),
			("always (([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]') "
				"&& o1[21]:bv[1] = 1)."),
			("always (([t > 1] -> o1[t]:bv[1] = o1[t-1]:bv[1]) "
				"&& o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0 "
				"&& o1[20]:bv[1] = 0)."),
		};
		for (const char* spec : specs) {
			CAPTURE(spec);
			tref aw = always_of(spec);
			tref head = nullptr;
			{
				run_hooks h(continuation_schedule_setting::off);
				auto x = transform_to_execution<node_t>(aw, 0, false,
					0);
				REQUIRE( x.has_value() );
				head = x.value();
			}
			{
				run_hooks h(continuation_schedule_setting::force);
				auto fb = build_far_run<node_t>(aw, 0, 0);
				REQUIRE( fb.executable != nullptr );
				REQUIRE( fb.run != nullptr );
				CHECK( fallbacks(continuation_run_fallback_reason::cert_hip)
					== 0 );
				const trefs xr = io_vars_of(fb.executable);
				const trefs xh = io_vars_of(head);
				CHECK( get_max_initial<node_t>(xr) == fb.run->P );
				CHECK( get_max_initial<node_t>(xr)
					== get_max_initial<node_t>(xh) );
				CHECK( get_max_shift<node_t>(xr)
					== get_max_shift<node_t>(xh) );
				for (int_t t : { 0, 1, 2, 3, 10, 20, 21, 22, 25 }) {
					CAPTURE(t);
					auto at_r = fm_at_time_point<node_t>(fb.executable,
						xr, t);
					auto at_h = fm_at_time_point<node_t>(head, xh, t);
					REQUIRE( at_r.has_value() );
					REQUIRE( at_h.has_value() );
					CHECK( equivalent(at_r.value(), at_h.value()) );
				}
			}
			std::vector<std::string> off;
			{
				run_hooks h(continuation_schedule_setting::off);
				off = run_of(spec, 6);
			}
			run_hooks h(continuation_schedule_setting::force);
			CHECK( run_of(spec, 6) == off );
			CHECK( continuation_run_engaged > 0 );
			CHECK( continuation_run_served > 0 );
			CHECK( continuation_run_demoted == 0 );
		}
	}

	// A pinned value the tail does not carry (o1[t-1] = 1 forces o1[t] =
	// 1, o1[t-1] = 0 forces nothing): whether the run side builds the
	// part or takes the step-by-step build, its runs are the step-by-step
	// ones, so a certificate that accepts too much shows here.
	TEST_CASE("a pin the tail does not carry keeps the step-by-step runs") {
		const char* specs[] = {
			("always (([t > 0] -> (o1[t-1]:bv[1] = 0 "
				"|| o1[t]:bv[1] = 1)) && o1[20]:bv[1] = 0)."),
			("always (([t > 1] -> (o1[t-1]:bv[1] = 0 "
				"|| o1[t]:bv[1] = 1)) && o1[0]:bv[1] = 1 "
				"&& o1[20]:bv[1] = 0)."),
		};
		for (const char* spec : specs) {
			CAPTURE(spec);
			std::vector<std::string> off;
			{
				run_hooks h(continuation_schedule_setting::off);
				off = run_of(spec, 6);
			}
			run_hooks h(continuation_schedule_setting::force);
			CHECK( run_of(spec, 6) == off );
		}
	}

	TEST_CASE("shapes out of scope take the step-by-step build") {
		run_hooks h(continuation_schedule_setting::force);
		auto pinned = build_far_run<node_t>(always_of("always (o1[t]:bv[1] "
			"= o1[0]:bv[1] && o2[40]:bv[1] = 1)."), 0, 0);
		CHECK( pinned.executable == nullptr );
		// the input at 39 can be 1: refuted, which the step-by-step build
		// says
		auto refuted = build_far_run<node_t>(always_of("always ([t > 0] -> "
			"(o1[t]:bv[1] = i1[t-1]:bv[1] && o1[40]:bv[1] = 0))."), 0, 0);
		CHECK( refuted.executable == nullptr );
		auto sum = build_far_run<node_t>(always_of("always (o1[t]:bv[8] = "
			"o1[t-1]:bv[8] + 1 && o1[40]:bv[8] = 0)."), 0, 0);
		CHECK( sum.executable == nullptr );
	}

	TEST_CASE("off builds nothing") {
		run_hooks h(continuation_schedule_setting::off);
		auto fb = build_far_run<node_t>(always_of("always (o1[t]:bv[1] = "
			"o1[t-1]:bv[1] && o1[40]:bv[1] = 1)."), 0, 0);
		CHECK( fb.executable == nullptr );
		CHECK( continuation_run_engaged == 0 );
	}

	// A run plays what the step-by-step run plays, also when a give-up is
	// injected at a step: the step is redone on the step-by-step
	// executable.
	TEST_CASE("runs agree, with and without a give-up") {
		const char* specs[] = {
			"always (o1[t]:bv[1] = o1[t-1]:bv[1] && o1[40]:bv[1] = 1).",
			"always (o1[t]:bv[1] = o1[t-1]:bv[1]' && o1[41]:bv[1] = 1).",
			("always (o2[t]:bv[1] = o1[t-1]:bv[1] && o3[t]:bv[1] = "
				"o3[t-5]:bv[1] && o1[4]:bv[1] = 1 && o2[45]:bv[1] = 1)."),
		};
		// The first two specifications fix every output; the third
		// leaves o1 free but at 4 (and 44), and o3 free but for its
		// period, and a free output may take another value on the run
		// side (README): there the outputs it fixes are compared, and
		// the run is checked against the specification.
		auto agree = [](size_t spec_idx, const std::vector<std::string>& a,
			const std::vector<std::string>& b)
		{
			if (spec_idx < 2) {
				CHECK( a == b );
				return;
			}
			CHECK( a.size() == b.size() );
			auto ra = by_stream(a), rb = by_stream(b);
			CHECK( ra["o1"][4] == rb["o1"][4] );
			CHECK( ra["o2"][5] == rb["o2"][5] );
			CHECK( ra["o2"][5] == ra["o1"][4] );
			for (int_t t = 1; t < 8; ++t) {
				CAPTURE(t);
				CHECK( rb["o2"][t] == rb["o1"][t - 1] );
				if (t >= 5) {
					CHECK( rb["o3"][t] == rb["o3"][t - 5] );
				}
			}
		};
		for (size_t idx = 0; idx < std::size(specs); ++idx) {
			const char* spec = specs[idx];
			CAPTURE(spec);
			std::vector<std::string> off;
			{
				run_hooks h(continuation_schedule_setting::off);
				off = run_of(spec, 8);
			}
			{
				run_hooks h(continuation_schedule_setting::force);
				agree(idx, off, run_of(spec, 8));
				CHECK( continuation_run_engaged > 0 );
				CHECK( continuation_run_served > 0 );
				CHECK( continuation_run_demoted == 0 );
			}
			for (int_t k : { 0, 3, 6 }) {
				CAPTURE(k);
				run_hooks h(continuation_schedule_setting::force, k);
				agree(idx, off, run_of(spec, 8));
				CHECK( continuation_run_demoted == 1 );
			}
		}
	}

	// A part that reads an input: the run plays what the specification
	// fixes, asks for an input at the steps something reads it and at no
	// other, and does the same when a give-up is injected at a step.
	TEST_CASE("a part that reads an input beside a far guard") {
		using tau_api = api<node_t>;
		using values = std::map<std::string, std::vector<int>>;
		struct subject {
			const char* spec;
			size_t first_asked;
			// the output that keeps its 1 whatever the input is, so that
			// the input is not asked for once it is 1; none for nullptr
			const char* settled;
			// whether the values of a run up to step t keep the spec at t
			bool (*kept)(const values&, size_t t);
		};
		const subject subjects[] = {
			{ "always ([t > 8] -> o1[t]:bv[1] = i1[t-1]:bv[1]).", 8,
				nullptr,
				[](const values& v, size_t t) {
					return t <= 8 || v.at("o1")[t] == v.at("i1")[t - 1];
				} },
			{ "always ([t > 8] -> o1[t]:bv[1] = "
				"(o1[t-1]:bv[1] | i1[t]:bv[1])).", 9, "o1",
				[](const values& v, size_t t) {
					return t <= 8 || v.at("o1")[t]
						== (v.at("o1")[t - 1] | v.at("i1")[t]);
				} },
			{ "always (([t > 0] -> o2[t]:bv[1] = (o2[t-1]:bv[1] | "
				"i1[t]:bv[1])) && ([t > 8] -> o1[t]:bv[1] = "
				"o2[t-1]:bv[1])).", 1, "o2",
				[](const values& v, size_t t) {
					return (t == 0 || v.at("o2")[t]
							== (v.at("o2")[t - 1] | v.at("i1")[t]))
						&& (t <= 8 || v.at("o1")[t]
							== v.at("o2")[t - 1]);
				} },
		};
		auto check_run = [](const subject& s) {
			tau_api::reset_definitions();
			auto made = tau_api::get_interpreter(s.spec);
			REQUIRE( made.has_value() );
			auto& i = made.value();
			values v;
			for (size_t t = 0; t < 14; ++t) {
				CAPTURE(t);
				// 0 up to step 6, then 1 0 1 1 0 1 1
				const int given = t > 6 && t % 3 != 2;
				v["i1"].push_back(given);
				auto asked = tau_api::get_inputs_for_step(i);
				REQUIRE( asked.has_value() );
				const bool settled = s.settled && t > 0
					&& v.at(s.settled)[t - 1] == 1;
				CHECK( !asked.value().empty()
					== (t >= s.first_asked && !settled) );
				std::map<std::string, std::string> in;
				if (!asked.value().empty())
					in["i1"] = std::to_string(given);
				auto done = tau_api::take_step(i, in);
				REQUIRE( done.has_value() );
				for (const char* o : { "o1", "o2" }) v[o].push_back(0);
				for (const auto& [at, value] : done.value().outputs)
					if (v.contains(at.name))
						v[at.name][t] = value.text != "0";
				CHECK( s.kept(v, t) );
			}
		};
		for (const subject& s : subjects) {
			CAPTURE(s.spec);
			{
				run_hooks h(continuation_schedule_setting::off);
				check_run(s);
			}
			{
				run_hooks h(continuation_schedule_setting::force);
				check_run(s);
				CHECK( continuation_run_engaged > 0 );
				CHECK( continuation_run_served > 0 );
				CHECK( continuation_run_demoted == 0 );
			}
			for (int k : { 0, 4, 9 }) {
				CAPTURE(k);
				run_hooks h(continuation_schedule_setting::force, k);
				check_run(s);
			}
		}
	}

	// The step-by-step build of a part taken back fails: the run stops at
	// that step, and every later step says so again.
	TEST_CASE("a failed step-by-step build stops the run") {
		run_hooks h(continuation_schedule_setting::force, 2, true);
		std::vector<std::string> errors;
		auto lines = run_of("always (o1[t]:bv[1] = o1[t-1]:bv[1] && "
			"o1[40]:bv[1] = 1).", 4, &errors);
		REQUIRE( lines.size() >= 4 );
		CHECK( lines[0] != "failed" );
		CHECK( lines[1] != "failed" );
		CHECK( lines[lines.size() - 1] == "failed" );
		CHECK( lines[lines.size() - 2] == "failed" );
		REQUIRE( errors.size() == 2 );
		for (const std::string& e : errors)
			CHECK( e.find("could not be built in full")
				!= std::string::npos );
		CHECK( continuation_run_demote_failed == 1 );
	}

	// A dropped attempt's notes come back one by one: one the redo does
	// not repeat (a question the redo answers from what the attempt
	// cached) is put back even when the redo notes something else, and
	// one the redo repeats is there once.
	TEST_CASE("a dropped attempt's notes are put back note by note") {
		(void) take_pending_report();
		report earlier;
		earlier.warning("a note before the attempt");
		note_pending_report(std::move(earlier));
		const size_t pending_nodes = pending_report().nodes().size();
		report dropped;
		dropped.error(code::internal_error, "a question the redo finds cached");
		dropped.warning("a question both ask");
		dropped.info("a timing of the attempt");
		report redo;
		redo.warning("a question both ask");
		redo.warning("a question of the redo only");
		note_pending_report(std::move(redo));
		restore_unrepeated(std::move(dropped), pending_nodes);
		auto msgs = messages_of(take_pending_report());
		CHECK( count_of(msgs, "a note before the attempt") == 1 );
		CHECK( count_of(msgs, "a question the redo finds cached") == 1 );
		CHECK( count_of(msgs, "a question both ask") == 1 );
		CHECK( count_of(msgs, "a question of the redo only") == 1 );
		CHECK( msgs.size() == 4 );
	}

	// What a question on a window-sized formula notes is set aside for the
	// attempt, never left pending, so a dropped attempt does not put it
	// back; the notes pending before the scope stay.
	TEST_CASE("notes of a window-sized question are set aside") {
		(void) take_pending_report();
		report earlier;
		earlier.warning("pending before");
		note_pending_report(std::move(earlier));
		report aside;
		{
			far_only_notes scope(aside);
			report w;
			w.error(code::internal_error, "a crashed window-sized question");
			note_pending_report(std::move(w));
		}
		auto pending = messages_of(take_pending_report());
		CHECK( pending.size() == 1 );
		CHECK( count_of(pending, "pending before") == 1 );
		auto set_aside = messages_of(aside);
		CHECK( set_aside.size() == 1 );
		CHECK( count_of(set_aside, "a crashed window-sized question") == 1 );
		// nothing pending now: restoring the attempt's other notes after
		// a redo that noted nothing does not bring this one back
		restore_unrepeated(report{}, 0);
		CHECK( take_pending_report().nodes().empty() );
	}

	// A give-up injected past the warm-up comes after the step provider
	// solved the step spec, which then holds the run-side executable of
	// the registered part: what that solve noted goes with the dropped
	// attempt, so the run notes what the run with the run side off notes.
	// Each solve of a part notes a warning no other solve repeats.
	TEST_CASE("a dropped attempt's solve of a far part leaves no note") {
		const char* spec = "always (o1[t]:bv[1] = o1[t-1]:bv[1] && "
			"o1[40]:bv[1] = 1).";
		const int_t giveup = 43;
		const size_t steps = static_cast<size_t>(giveup) + 1;
		struct note_hook {
			note_hook() {
				continuation_run_inject_note = true;
				continuation_run_injected_notes = 0;
			}
			~note_hook() { continuation_run_inject_note = false; }
			note_hook(const note_hook&) = delete;
			note_hook& operator=(const note_hook&) = delete;
		} hook;
		auto injected = []() {
			return count_of(messages_of(take_pending_report()),
				"an injected note of a step question");
		};
		std::vector<std::string> off, force;
		size_t off_notes = 0, force_notes = 0;
		{
			run_hooks h(continuation_schedule_setting::off);
			(void) take_pending_report();
			off = run_of(spec, steps);
			off_notes = injected();
		}
		{
			run_hooks h(continuation_schedule_setting::force, giveup);
			(void) take_pending_report();
			force = run_of(spec, steps);
			force_notes = injected();
			CHECK( continuation_run_engaged > 0 );
			CHECK( continuation_run_demoted == 1 );
		}
		CHECK( force == off );
		CHECK( off_notes > 0 );
		CHECK( force_notes == off_notes );
	}

	// An error raised before any registered part is read (a step past the
	// last time point) is the step-by-step path's own: the attempt keeps
	// it, and no part is built step by step for it.
	TEST_CASE("an error before any part is read takes nothing back") {
		run_hooks h(continuation_schedule_setting::force);
		io_context<node_t> ctx;
		auto maybe_i = interpreter<node_t>::make_interpreter(spec_or_fail(
			"always (o1[t]:bv[1] = o1[t-1]:bv[1] && "
			"o1[40]:bv[1] = 1)."), ctx);
		REQUIRE( maybe_i.has_value() );
		auto& i = maybe_i.value();
		for (size_t k = 0; k < 2; ++k) REQUIRE( i.step().has_value() );
		CHECK( continuation_run_engaged > 0 );
		i.time_point = last_time_point;
		auto s = i.step(assignment<node_t>{});
		CHECK( !s.has_value() );
		CHECK( count_of(messages_of(s.report()),
			"the last one Tau represents") >= 1 );
		CHECK( continuation_run_demoted == 0 );
		CHECK( continuation_run_demote_failed == 0 );
	}

	// An update that revises a registered part takes its step-by-step
	// executable back at the commit, as the step-by-step path holds it:
	// the update reports what it reports with the run side off, nothing
	// of the build, and the run goes on as it does off.
	TEST_CASE("an update commit builds without a trace") {
		const char* spec = "always (o1[t]:bv[1] = o1[t-1]:bv[1] && "
			"o1[40]:bv[1] = 1).";
		const char* psi = "always (o1[t]:bv[1] = 1 && "
			"o2[t]:bv[1] = o1[t]:bv[1]).";
		std::vector<std::string> off_msgs, force_msgs, off, force;
		bool off_done = false, force_done = false;
		{
			run_hooks h(continuation_schedule_setting::off);
			off = run_with_update(spec, 2, psi, 3, off_msgs, off_done);
		}
		{
			run_hooks h(continuation_schedule_setting::force);
			force = run_with_update(spec, 2, psi, 3, force_msgs,
				force_done);
			CHECK( continuation_run_engaged > 0 );
			CHECK( continuation_run_demoted == 1 );
			CHECK( continuation_run_demote_failed == 0 );
		}
		CHECK( off_done );
		CHECK( force_done == off_done );
		CHECK( force_msgs == off_msgs );
		CHECK( force == off );
	}
}

// A part with a solution at every step whatever was played before it is
// asked at each step alone (own_step_body): it plays what the step-by-step
// executable plays, and any other part keeps an executable that looks ahead.
struct own_step_hooks {
	continuation_schedule_setting mode = continuation_run_mode;
	bool on = own_step_bodies;
	int_t reach = own_step_min_reach;
	explicit own_step_hooks(bool own) {
		continuation_run_mode = continuation_schedule_setting::off;
		own_step_bodies = own;
		own_step_min_reach = 1;
		own_step_built = 0;
	}
	~own_step_hooks() {
		continuation_run_mode = mode;
		own_step_bodies = on;
		own_step_min_reach = reach;
	}
	own_step_hooks(const own_step_hooks&) = delete;
	own_step_hooks& operator=(const own_step_hooks&) = delete;
};

// Whether an update made of rules is kept as rules.
struct revision_hooks {
	bool saved = interpreter<node_t>::revision_by_rules;
	explicit revision_hooks(bool by_rules) {
		interpreter<node_t>::revision_by_rules = by_rules;
	}
	~revision_hooks() { interpreter<node_t>::revision_by_rules = saved; }
	revision_hooks(const revision_hooks&) = delete;
	revision_hooks& operator=(const revision_hooks&) = delete;
};

TEST_SUITE("a part asked at each step alone") {

	// o9 is 0, 1, 0, 1, ... from its value at step 0
	const std::string toggles = "o9[0]:bv[1] = 0 && "
		"(always ([t > 0] -> o9[t]:bv[1] = o9[t-1]:bv[1]')) && ";

	TEST_CASE("it plays what the step-by-step executable plays") {
		for (const std::string& rest : {
			// a guard at, past and far past the look back
			std::string("(always ([t > 0] -> o3[t]:bv[1] = o9[t-1]:bv[1]))"),
			std::string("(always ([t > 4] -> o3[t]:bv[1] = o9[t-5]:bv[1]))"),
			std::string("(always ([t > 7] -> o3[t]:bv[1] = o9[t-2]:bv[1]))"),
			// both sides of a guard, and one step
			std::string("(always ([t > 3] ? o3[t]:bv[1] = o9[t-3]:bv[1]"
				" : o3[t]:bv[1] = 1))"),
			std::string("(always ([t = 6] -> o3[t]:bv[1] = o9[t-1]:bv[1]))"
				" && (always ([t != 6] -> o3[t]:bv[1] = 1))"),
			// first steps written out, in runs and with gaps
			std::string("o3[0]:bv[1] = 1 && o3[1]:bv[1] = 1 && "
				"o3[2]:bv[1] = 0 && o3[3]:bv[1] = 1 && "
				"(always ([t > 3] -> o3[t]:bv[1] = o3[t-4]:bv[1]))") })
		{
			const std::string spec = toggles + rest + ".";
			CAPTURE( spec );
			std::vector<std::string> ahead, alone;
			{
				own_step_hooks h(false);
				ahead = run_of(spec.c_str(), 14);
				CHECK( own_step_built == 0 );
			}
			{
				own_step_hooks h(true);
				alone = run_of(spec.c_str(), 14);
				CHECK( own_step_built > 0 );
			}
			CHECK( alone == ahead );
		}
	}

	// o1 is constant and 1 from step 6 on, so it is 1 from step 0 on: step 0
	// has to know. A read of an earlier step alone, which step t cannot
	// change, is asked where o1 is chosen.
	TEST_CASE("a choice a later step depends on is looked ahead") {
		for (const char* spec : {
			"always ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]) && "
				"always ([t > 5] -> o1[t]:bv[1] = 1).",
			"always (o2[t]:bv[1] = 0) && "
				"always ([t > 4] -> o1[t-1]:bv[1] = 1)." })
		{
			CAPTURE( spec );
			std::vector<std::string> ahead, asked;
			{
				own_step_hooks h(false);
				ahead = run_of(spec, 9);
			}
			{
				own_step_hooks h(true);
				asked = run_of(spec, 9);
			}
			CHECK( asked == ahead );
			auto o1 = by_stream(asked)["o1"];
			for (int_t t = 4; t < 9; ++t) CHECK( o1[t] == "1" );
		}
	}

	// after reset the first steps are asked as in the first run
	TEST_CASE("a reset plays the same run again") {
		own_step_hooks h(true);
		io_context<node_t> ctx;
		// started at step 0, as a command starts it: as the text stands the
		// part starts at its look back, and o9 is free at the steps 1 to 4
		auto started = start_at_step_zero<node_t>(spec_or_fail((toggles
			+ "(always ([t > 4] -> o3[t]:bv[1] = o9[t-5]:bv[1]))."
				).c_str()));
		REQUIRE( started.has_value() );
		auto built = interpreter<node_t>::make_interpreter(
			started.value(), ctx);
		REQUIRE( built.has_value() );
		CHECK( own_step_built > 0 );
		auto& i = built.value();
		for (int pass = 0; pass < 2; ++pass) {
			CAPTURE( pass );
			if (pass) REQUIRE( i.reset().has_value() );
			for (int_t t = 0; t < 9; ++t) {
				CAPTURE( t );
				auto s = i.step();
				REQUIRE( s.has_value() );
				REQUIRE( s.value().first.has_value() );
				for (const auto& [var, value] : *s.value().first) {
					const std::string v = tau::get(var).to_str();
					const std::string x = tau::get(value).to_str();
					if (v.starts_with("o9"))
						CHECK( x == std::to_string(t % 2) );
					else if (t > 4) CHECK( x == std::to_string((t - 5) % 2) );
				}
			}
		}
	}

	// The statement starts at its look back, step 4, which the text does not
	// say, and the update comes before.
	TEST_CASE("an update before a part starts leaves it its start") {
		const char* spec = "always (o9[t]:bv[1] = 1 && "
			"o3[t]:bv[1] = o9[t-4]:bv[1]).";
		const char* psi = "always ([t > 0] -> "
			"o5[t]:bv[1] = o5[t-1]:bv[1]').";
		std::vector<std::string> ahead, alone, ahead_msgs, alone_msgs;
		bool ahead_done = false, alone_done = false;
		{
			own_step_hooks h(false);
			ahead = run_with_update(spec, 2, psi, 8, ahead_msgs,
				ahead_done);
		}
		{
			own_step_hooks h(true);
			alone = run_with_update(spec, 2, psi, 8, alone_msgs,
				alone_done);
			CHECK( own_step_built > 0 );
		}
		CHECK( alone_done == ahead_done );
		CHECK( by_stream(alone)["o3"] == by_stream(ahead)["o3"] );
		CHECK( by_stream(alone)["o9"] == by_stream(ahead)["o9"] );
	}

	// An update made of rules is kept as rules, which needs no executable. The
	// revision operator writes new parts. The updates marked true leave one that is
	// asked at each step alone: a time constraint is left in it, it looks back, every
	// step has a solution, and no fixed step stands inside a disjunction of it, as
	// o9[0] does after the last update.
	TEST_CASE("an update plays what its step-by-step executable plays") {
		const std::string spec = toggles
			+ "(always ([t > 2] -> o3[t]:bv[1] = o9[t-3]:bv[1])).";
		const std::vector<std::pair<const char*, bool>> updates{
			{ "always ([t > 4] -> o5[t]:bv[1] = o9[t-5]:bv[1]).", true },
			{ "always (o5[t]:bv[1] = o9[t-4]:bv[1]).", false },
			{ "always ([t > 1] -> o3[t]:bv[1] = o9[t-1]:bv[1]).", true },
			{ "always ([t < 3] -> o3[t]:bv[1] = 1).", false } };
		for (const auto& update : updates) for (bool by_rules : { true, false })
		{
			const char* psi = update.first;
			CAPTURE( psi );
			CAPTURE( by_rules );
			revision_hooks way(by_rules);
			std::vector<std::string> ahead, alone, ahead_msgs, alone_msgs;
			bool ahead_done = false, alone_done = false;
			{
				own_step_hooks h(false);
				ahead = run_with_update(spec.c_str(), 7, psi, 10,
					ahead_msgs, ahead_done);
			}
			{
				own_step_hooks h(true);
				alone = run_with_update(spec.c_str(), 7, psi, 10,
					alone_msgs, alone_done);
				if (by_rules) CHECK( own_step_built == 1 );
				else if (update.second) CHECK( own_step_built > 1 );
			}
			CHECK( ahead_done );
			CHECK( alone_done );
			CHECK( alone == ahead );
		}
	}
}
