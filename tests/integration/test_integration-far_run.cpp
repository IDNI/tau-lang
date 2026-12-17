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
#include <string>
#include <vector>

namespace {

// Sets the hooks of the run side while alive and clears its counters.
struct run_hooks {
	continuation_schedule_setting mode;
	int_t min_run, inject;
	bool inject_fail;
	explicit run_hooks(continuation_schedule_setting m, int_t giveup = -1,
		bool fail = false)
		: mode(continuation_run_mode), min_run(continuation_run_min_run),
		  inject(continuation_run_inject_giveup),
		  inject_fail(continuation_run_inject_demote_fail)
	{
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

} // namespace

TEST_SUITE("far fixed steps: the run side") {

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

	TEST_CASE("shapes out of scope take the step-by-step build") {
		run_hooks h(continuation_schedule_setting::force);
		auto pinned = build_far_run<node_t>(always_of("always (o1[t]:bv[1] "
			"= o1[0]:bv[1] && o2[40]:bv[1] = 1)."), 0, 0);
		CHECK( pinned.executable == nullptr );
		auto input = build_far_run<node_t>(always_of("always (o1[t]:bv[1] "
			"= i1[t-1]:bv[1] && o1[40]:bv[1] = 0)."), 0, 0);
		CHECK( input.executable == nullptr );
		CHECK( fallbacks(continuation_run_fallback_reason::inputs) == 1 );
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
			"always (o2[t]:bv[1] = o1[t-1]:bv[1] && o3[t]:bv[1] = "
				"o3[t-5]:bv[1] && o1[4]:bv[1] = 1 && o2[45]:bv[1] = 1).",
		};
		for (const char* spec : specs) {
			CAPTURE(spec);
			std::vector<std::string> off;
			{
				run_hooks h(continuation_schedule_setting::off);
				off = run_of(spec, 8);
			}
			{
				run_hooks h(continuation_schedule_setting::force);
				CHECK( run_of(spec, 8) == off );
				CHECK( continuation_run_engaged > 0 );
				CHECK( continuation_run_served > 0 );
				CHECK( continuation_run_demoted == 0 );
			}
			for (int_t k : { 0, 1, 3, 6 }) {
				CAPTURE(k);
				run_hooks h(continuation_schedule_setting::force, k);
				CHECK( run_of(spec, 8) == off );
				CHECK( continuation_run_demoted == 1 );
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
}
