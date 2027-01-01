// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The limits of one call (with_limits) and the token that cancels it from
// another thread: the call ends as one stopped by a limit does, says why, and
// leaves the calls after it as they were.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <chrono>
#include <thread>

using tau_api = api<node_t>;

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

namespace {

using namespace std::chrono_literals;
using clock_type = std::chrono::steady_clock;

std::string text_of(const report& rep) {
	std::ostringstream os;
	os << rep;
	return os.str();
}

// A specification whose text alone the parser reads for many seconds.
std::string long_spec() {
	std::string text = "always (x1 != y1";
	for (int i = 2; i <= 1000; ++i) text += " && x" + std::to_string(i)
		+ " != y" + std::to_string(i);
	return text + ").";
}

bool says(const report& rep, std::string_view what) {
	return text_of(rep).find(what) != std::string::npos;
}

// Cancels @p token after @p delay, on a thread of its own.
struct canceller {
	std::thread thread;
	canceller(std::shared_ptr<cancel_token> token,
		std::chrono::milliseconds delay)
		: thread([token = std::move(token), delay] {
			std::this_thread::sleep_for(delay);
			token->cancel();
		}) {}
	~canceller() { thread.join(); }
};

// The bound on how long a cancelled call goes on: generous, for a loaded
// machine, and far below what the uncancelled call takes.
constexpr auto soon = 5s;

} // namespace

TEST_SUITE("the limits of one call") {

	TEST_CASE("a cancelled token stops a call before it starts") {
		auto token = std::make_shared<cancel_token>();
		token->cancel();
		CHECK(token->is_cancelled());
		auto r = with_limits({ .cancel = token },
			[] { return tau_api::sat("o1[t] = 0"); });
		CHECK(!r.has_value());
		CHECK(says(r.report(), cancelled_message));
		// the next call has no token
		auto after = tau_api::sat("always o1[t] = 0");
		REQUIRE_MESSAGE(after.has_value(), text_of(after.report()));
		CHECK(after.value());
	}

	TEST_CASE("a token cancels a call from another thread") {
		const std::string spec = long_spec();
		using call = std::function<report()>;
		const std::vector<std::pair<std::string, call>> calls = {
			{ "sat", [&] { return tau_api::sat(spec).report(); } },
			{ "realizable", [&] {
				return tau_api::realizable(spec).report(); } },
			{ "unsat_core", [&] {
				return tau_api::unsat_core(spec).report(); } },
			{ "get_interpreter", [&] {
				return tau_api::get_interpreter(spec).report(); } },
		};
		for (const auto& [name, run] : calls) {
			CAPTURE(name);
			auto token = std::make_shared<cancel_token>();
			const call_limits limits{ .cancel = token };
			const auto start = clock_type::now();
			report rep;
			{
				canceller later(token, 100ms);
				call_limits_scope scope(limits);
				rep = run();
			}
			CHECK(clock_type::now() - start < soon);
			CHECK(rep.has_error());
			CHECK(says(rep, cancelled_message));
		}
		CHECK(tau_api::sat("always o1[t] = 0").value_or(false));
	}

	TEST_CASE("a time limit of one call leaves the option alone") {
		REQUIRE(tau_api::get_time_limit() == 0);
		const std::string spec = long_spec();
		const auto start = clock_type::now();
		auto r = with_limits({ .time = 200ms },
			[&] { return tau_api::sat(spec); });
		CHECK(clock_type::now() - start < soon);
		CHECK(!r.has_value());
		CHECK(says(r.report(), "time limit reached"));
		CHECK(tau_api::get_time_limit() == 0);
		CHECK(limits_of_call() == nullptr);
		CHECK(tau_api::sat("always o1[t] = 0").value_or(false));
	}

	// 0 is no limit, also where the option sets one.
	TEST_CASE("a call can take off the limit of the option") {
		tau_api::set_time_limit(1);
		with_limits({ .time = 0ms }, [] {
			limits_scope command;
			CHECK(!limits_deadline().has_value());
			return 0;
		});
		{
			limits_scope command;
			CHECK(limits_deadline().has_value());
		}
		tau_api::set_time_limit(0);
	}

	TEST_CASE("the memory limit of one call") {
		with_limits({ .memory_mb = 7 }, [] {
			limits_scope command;
			CHECK(limits_memory() == uint64_t{ 7 } << 20);
			return 0;
		});
		limits_scope command;
		CHECK(limits_memory() == 0);
	}

	// A share of the limits (limits_share) that ends must not take back a
	// cancellation.
	TEST_CASE("a share of the limits keeps a cancellation") {
		auto token = std::make_shared<cancel_token>();
		const call_limits limits{ .cancel = token };
		call_limits_scope scope(limits);
		limits_scope command;
		limits_share share(50);
		token->cancel();
		CHECK_THROWS_AS(check_limits(), limit_reached);
		CHECK(share.end());
		CHECK(limits_scope::reached() == limit_kind::cancelled);
	}

	// The host's own question, asked on the thread of the call.
	TEST_CASE("a call ends when its host says it is interrupted") {
		static int asked;
		asked = 0;
		const call_limits limits{ .interrupted = [] {
			return ++asked > 3; } };
		const auto start = clock_type::now();
		auto r = with_limits(limits,
			[spec = long_spec()] { return tau_api::sat(spec); });
		CHECK(clock_type::now() - start < soon);
		CHECK(!r.has_value());
		CHECK(says(r.report(), cancelled_message));
		CHECK(asked == 4);
	}

	// The answer came another way while the text was read. That is no limit,
	// and nothing after it is bound by one.
	TEST_CASE("a reading that is not needed any more reaches no limit") {
		const call_limits limits{ .time = 600s };
		call_limits_scope scope(limits);
		limits_scope command;
		int asked = 0;
		const std::function<bool()> answered = [&] { return ++asked == 50; };
		const question_answered_scope stop(answered);
		CHECK_THROWS_AS((void)tree<node_t>::get(long_spec()), question_answered);
		CHECK(limits_scope::reached() == limit_kind::none);
	}

	TEST_CASE("the wait on a child process sees the token") {
		if (!bounded_calls_available()) return;
		auto token = std::make_shared<cancel_token>();
		const call_limits limits{ .cancel = token };
		call_limits_scope scope(limits);
		limits_scope command;
		canceller later(token, 100ms);
		const auto start = clock_type::now();
		bool stopped = false;
		try {
			run_bounded([]() -> uint8_t {
				std::this_thread::sleep_for(60s);
				return 0;
			}, no_bound_ms);
		} catch (const limit_reached& e) {
			stopped = e.kind == limit_kind::cancelled;
		}
		CHECK(stopped);
		CHECK(clock_type::now() - start < soon);
	}

	// A call that can be cancelled, and is not, gives what any other gives.
	TEST_CASE("a token that is not used changes no answer") {
		auto outputs = [](const call_limits& limits) {
			tau_api::reset_definitions();
			call_limits_scope scope(limits);
			auto i = tau_api::get_interpreter("always ((o1[t] = i1[t] "
				"|| o2[t] = i1[t]') && o3[t] != 0).");
			REQUIRE_MESSAGE(i.has_value(), text_of(i.report()));
			std::vector<std::map<stream_at, std::string>> steps;
			for (const char* in : { "T", "F", "T" }) {
				auto r = tau_api::step(i.value(), { { { "i1",
					(size_t)i.value().time_point }, in } }, false);
				REQUIRE_MESSAGE(r.has_value(), text_of(r.report()));
				steps.push_back(r.value());
			}
			return steps;
		};
		CHECK(outputs({}) == outputs({
			.cancel = std::make_shared<cancel_token>() }));
	}

#ifdef TAU_PACK_HAS_BA_BV
	// A question cvc5 works on: products of two values of 64 bits.
	const char* hard_product = "always (i1[t]:bv[64] * i2[t]:bv[64] "
		"= { 18446744073709551557 }:bv[64] && i1[t]:bv[64] != { 1 }:bv[64] "
		"&& i2[t]:bv[64] != { 1 }:bv[64] && i1[t] * i1[t] = i2[t] + i1[t]).";

	TEST_CASE("a token cancels a question of the bitvector solver") {
		if (!bounded_calls_available()) return;
		// i1 has another type in the cases above
		tau_api::reset_definitions();
		auto token = std::make_shared<cancel_token>();
		canceller later(token, 500ms);
		const auto start = clock_type::now();
		auto r = with_limits({ .cancel = token },
			[] { return tau_api::valid(hard_product); });
		const auto took = clock_type::now() - start;
		// one the solver answers first is no test of the token
		if (r.has_value()) {
			MESSAGE("decided before the token was used");
			return;
		}
		CHECK_MESSAGE(says(r.report(), cancelled_message), text_of(r.report()));
		CHECK(took < soon);
	}

	TEST_CASE("the solver gives the same answers when it can be cancelled") {
		const call_limits limits{
			.cancel = std::make_shared<cancel_token>() };
		for (const char* spec : {
			"always o1[t]:bv[16] + o2[t]:bv[16] = i1[t]:bv[16].",
			"always o1[t]:bv[16] * o1[t]:bv[16] = i1[t]:bv[16].",
			"always (o1[t]:bv[32] > i1[t]:bv[32]).",
			"always i1[t]:bv[16] + i2[t]:bv[16] "
				"= i2[t]:bv[16] + i1[t]:bv[16]." })
		{
			CAPTURE(spec);
			tau_api::reset_definitions();
			auto plain = tau_api::realizable(spec);
			tree<node_t>::clear_caches();
			auto held = with_limits(limits,
				[&] { return tau_api::realizable(spec); });
			REQUIRE(plain.has_value() == held.has_value());
			if (plain.has_value()) CHECK(plain.value() == held.value());
		}
	}
#endif // TAU_PACK_HAS_BA_BV
}
