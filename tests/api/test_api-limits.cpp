// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <new>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <vector>

using tau_api = api<node_t>;

namespace {

// Restores a global to the value it had when the guard was made, also when
// a REQUIRE ends the case before its last line.
template <typename T>
struct restore_on_exit {
	T& ref;
	T saved;
	explicit restore_on_exit(T& r) : ref(r), saved(r) {}
	~restore_on_exit() { ref = saved; }
	restore_on_exit(const restore_on_exit&) = delete;
	restore_on_exit& operator=(const restore_on_exit&) = delete;
};

} // namespace

TEST_SUITE("Tau API - runtime limits") {

	// Loads the environment with @p var set to @p text, then removes the
	// variable. True when every option takes its variable.
	static bool load_env_with(const char* var, const char* text) {
		setenv(var, text, 1);
		const bool ok = idni::options().load_env("TAU_").has_value();
		unsetenv(var);
		return ok;
	}

	// The fixpoint searches of the temporal normalization end on their own
	// (satisfiability.tmpl.h); the time and memory limits are their only
	// bounds, so no limit or option caps their steps.
	TEST_CASE("the temporal searches have no step cap") {
		for (const auto& l : tau_api::count_limits()) {
			CAPTURE( l.name );
			CHECK( std::string(l.name) != "max_fixpoint_steps" );
			CHECK( std::string(l.name) != "max_flag_search_steps" );
		}
		for (const char* n : { "max-fixpoint-steps",
			"max-flag-search-steps" })
		{
			CAPTURE( n );
			CHECK_FALSE( idni::options().set_text(n, "9").has_value() );
		}
	}

	// Raw-stored size_t caps: 0 means unlimited and is stored as 0.
	TEST_CASE("plain caps write their globals verbatim") {
		struct row { void (*set)(size_t); size_t* global; };
		const row rows[] = {
			{ &tau_api::set_block_squeeze_cap,   &block_squeeze_cap },
			{ &tau_api::set_max_def_passes,      &max_def_passes },
			{ &tau_api::set_max_enum_steps,      &max_enum_steps },
			{ &tau_api::set_max_probe_steps,     &max_probe_steps },
			{ &tau_api::set_max_rewrite_rounds,  &max_rewrite_rounds },
		};
		for (const row& r : rows) {
			const size_t saved = *r.global;
			r.set(77);
			CHECK( *r.global == 77 );
			r.set(0);
			CHECK( *r.global == 0 );
			*r.global = saved;
		}
		const size_t saved_pins = ba_decision_pins;
		tau_api::set_ba_decision_pins(77);
		CHECK( ba_decision_pins == 77 );
		tau_api::set_ba_decision_pins(0);
		CHECK( ba_decision_pins == 0 );
		ba_decision_pins = saved_pins;
	}

	// max_blast_reentry_depth (heuristics/preprocess_placement.h) is bv's
	// bv-blastdepth CLI/REPL option, and the api reaches it in every pack.
	TEST_CASE("max_blast_reentry_depth writes its global verbatim") {
		const size_t saved = max_blast_reentry_depth;
		tau_api::set_max_blast_reentry_depth(77);
		CHECK( tau_api::get_max_blast_reentry_depth() == 77 );
		tau_api::set_max_blast_reentry_depth(0);
		CHECK( tau_api::get_max_blast_reentry_depth() == 0 );
		max_blast_reentry_depth = saved;
	}

	// The two decrementing block budgets map 0 to SIZE_MAX instead.
	TEST_CASE("block budgets map 0 to SIZE_MAX") {
		const size_t s1 = block_boole_max_splits;
		const size_t s2 = block_max_rounds;
		tau_api::set_block_max_splits(512);
		CHECK( block_boole_max_splits == 512 );
		tau_api::set_block_max_splits(0);
		CHECK( block_boole_max_splits
			== std::numeric_limits<size_t>::max() );
		CHECK( tau_api::get_block_max_splits() == 0 );
		tau_api::set_block_max_rounds(33);
		CHECK( block_max_rounds == 33 );
		tau_api::set_block_max_rounds(0);
		CHECK( block_max_rounds
			== std::numeric_limits<size_t>::max() );
		CHECK( tau_api::get_block_max_rounds() == 0 );
		block_boole_max_splits = s1;
		block_max_rounds = s2;
	}

	// The block budgets read and write 0 by name too, as their setters do.
	TEST_CASE("block budgets map 0 to SIZE_MAX by name") {
		const size_t saved = block_boole_max_splits;
		CHECK( idni::options().set_text("block-max-splits", "0")
			.has_value() );
		CHECK( block_boole_max_splits
			== std::numeric_limits<size_t>::max() );
		CHECK( idni::options().get_text("block-max-splits").value()
			== "0" );
		CHECK( idni::options().set_text("block-max-splits", "9")
			.has_value() );
		CHECK( block_boole_max_splits == 9 );
		block_boole_max_splits = saved;
	}

	// The two limits of a command: each setter writes its parameter, and
	// the environment writes the same parameter once, when it is loaded.
	TEST_CASE("time and memory limits: environment and setter write one "
		"value")
	{
		const size_t st = time_limit_param, sm = memory_limit_param;
		CHECK( tau_api::get_time_limit() == 0 );
		CHECK( tau_api::get_memory_limit() == 0 );
		CHECK( load_env_with("TAU_TIME_LIMIT", "17") );
		CHECK( tau_api::get_time_limit() == 17 );
		tau_api::set_time_limit(9);
		CHECK( time_limit_param == 9 );
		tau_api::set_time_limit(0);
		CHECK( tau_api::get_time_limit() == 0 );
		// Garbage in the environment is an error and changes nothing.
		CHECK_FALSE( load_env_with("TAU_TIME_LIMIT", "abc") );
		CHECK( tau_api::get_time_limit() == 0 );
		// Values above the most clamp.
		tau_api::set_time_limit(time_limit_max + 1);
		CHECK( tau_api::get_time_limit() == time_limit_max );
		CHECK( load_env_with("TAU_MEMORY_LIMIT", "512") );
		CHECK( tau_api::get_memory_limit() == 512 );
		tau_api::set_memory_limit(memory_limit_max + 1);
		CHECK( tau_api::get_memory_limit() == memory_limit_max );
		time_limit_param = st;
		memory_limit_param = sm;
	}

	// What a command adds counts against its memory limit, never what the
	// process held before it. A limit reached throws again at each check of
	// the command, and once its boundary closed it nothing throws.
	TEST_CASE("the memory limit bounds what a command adds") {
		static uint64_t tables = 0;
		add_memory_accountant([] { return tables; });
		const size_t sm = memory_limit_param;
		memory_limit_param = 16;
		const auto measured = [] {
			std::this_thread::sleep_for(std::chrono::milliseconds(25));
			check_limits();
		};
		tables = uint64_t{ 64 } << 20; // held before the command
		{
			limits_scope command;
			CHECK( limits_scope::reached() == limit_kind::none );
			CHECK( limits_memory_left() > 0 );
			CHECK_NOTHROW( measured() );
			tables += uint64_t{ 32 } << 20;
			CHECK_THROWS_AS( measured(), limit_reached );
			CHECK( limits_scope::reached() == limit_kind::memory );
			CHECK( limits_memory_left() == 0 );
			CHECK_THROWS_AS( check_limits(), limit_reached );
			command.close();
			CHECK_NOTHROW( check_limits() );
		}
		// the next command starts from what the process holds then
		{
			limits_scope command;
			CHECK( limits_scope::reached() == limit_kind::none );
			CHECK_NOTHROW( measured() );
		}
		tables = 0;
		memory_limit_param = sm;
	}

	// A table that first registers its accountant while a command runs was
	// held before the command: the first command of a session, which
	// registers the tree store, is not charged for the nodes already
	// interned.
	TEST_CASE("an accountant registered in a command is in its baseline") {
		static uint64_t late = 0;
		const restore_on_exit<size_t> memory(memory_limit_param);
		memory_limit_param = 16;
		late = uint64_t{ 64 } << 20; // held before the command
		{
			limits_scope command;
			add_memory_accountant_in_command([] { return late; });
			std::this_thread::sleep_for(std::chrono::milliseconds(25));
			CHECK_NOTHROW( check_limits() );
			CHECK( limits_scope::reached() == limit_kind::none );
			// what the command adds still counts
			late += uint64_t{ 32 } << 20;
			std::this_thread::sleep_for(std::chrono::milliseconds(25));
			CHECK_THROWS_AS( check_limits(), limit_reached );
		}
		late = 0;
	}

	// The time a command waits for its user does not count.
	TEST_CASE("a wait for the user does not count in the time limit") {
		const size_t st = time_limit_param;
		time_limit_param = 1;
		{
			limits_scope command;
			const auto before = limits_deadline();
			REQUIRE( before.has_value() );
			{
				limits_pause waiting;
				std::this_thread::sleep_for(
					std::chrono::milliseconds(50));
			}
			const auto after = limits_deadline();
			REQUIRE( after.has_value() );
			CHECK( *after - *before >= std::chrono::milliseconds(50) );
		}
		time_limit_param = st;
	}

	// The time a command spent being read counts in its time limit: the
	// outermost scope that opens next takes it, once. A command whose
	// reading took all of the time starts with its time limit reached, and
	// an api call that opens the command, as a run's setup does, answers
	// the limit without running.
	TEST_CASE("the reading of a command counts in its time limit") {
		using namespace std::chrono_literals;
		using clock = limits_state::clock;
		const auto says = [](const auto& rep, std::string_view text) {
			for (const auto& n : rep.nodes())
				if (rep.str(n.key).find(text) != std::string::npos)
					return true;
			return false;
		};
		const size_t st = time_limit_param;
		time_limit_param = 1;
		{
			limits_reading read(400ms);
			const auto before = clock::now();
			limits_scope command;
			const auto after = clock::now();
			CHECK( limits_scope::reached() == limit_kind::none );
			const auto deadline = limits_deadline();
			REQUIRE( deadline.has_value() );
			CHECK( *deadline >= before + 600ms );
			CHECK( *deadline <= after + 600ms );
			CHECK( limits_spent_reading() == clock::duration::zero() );
			// an inner scope shares the deadline
			limits_scope inner;
			CHECK( limits_deadline() == deadline );
		}
		{
			limits_reading read(2s);
			limits_scope command;
			CHECK( limits_scope::reached() == limit_kind::time );
			CHECK_THROWS_AS( check_limits(), limit_reached );
		}
		{
			limits_reading read(2s);
			auto r = tau_api::sat("ex x x = 0");
			CHECK_FALSE( r.has_value() );
			CHECK( says(r.report(), "time limit reached") );
		}
		// nothing is left to charge: the next call is answered
		CHECK( limits_spent_reading() == clock::duration::zero() );
		auto next = tau_api::sat("ex x x = 0");
		REQUIRE( next.has_value() );
		CHECK( next.value() );
		time_limit_param = st;
	}

	// The REPL reads a line in one pass: each command counts its share, in
	// proportion to the length of its text.
	TEST_CASE("a line's reading is shared by the length of its commands") {
		using namespace std::chrono_literals;
		const std::vector<size_t> lengths{ 1, 2, 6 };
		CHECK( reading_share(9s, lengths, 0, 3) == 1s );
		CHECK( reading_share(9s, lengths, 1, 3) == 2s );
		CHECK( reading_share(9s, lengths, 2, 3) == 6s );
		// lengths that tell none: equal shares
		CHECK( reading_share(9s, lengths, 0, 2) == 4500ms );
		CHECK( reading_share(9s, { 0, 0, 0 }, 1, 3) == 3s );
		CHECK( reading_share(9s, lengths, 3, 3) == 0s );
		CHECK( reading_share(0s, lengths, 0, 3) == 0s );
		// the total summed once for the line gives the same shares
		const long double total = reading_total(lengths, 3);
		CHECK( std::fabs(total - 9.0L) < 1e-9L );
		for (size_t i = 0; i < 4; ++i)
			CHECK( reading_share(9s, lengths, i, 3, total)
				== reading_share(9s, lengths, i, 3) );
		// a count it does not tell
		CHECK( std::fabs(reading_total(lengths, 2)) < 1e-9L );
		CHECK( reading_share(9s, lengths, 0, 2, reading_total(lengths, 2))
			== 4500ms );
	}

	// A line of many commands charges each its share: the sum of the
	// lengths is made once for the line, so the charging is linear in the
	// count of commands (it took the square of it, tens of seconds at this
	// size, when every share summed all the lengths again).
	TEST_CASE("a line of many commands is charged in linear time") {
		using namespace std::chrono_literals;
		const size_t count = 400000;
		std::vector<size_t> lengths(count, 2);
		const auto read = 4000000ns;
		const long double total = reading_total(lengths, count);
		CHECK( std::fabs(total - 800000.0L) < 1e-6L );
		const auto start = std::chrono::steady_clock::now();
		auto charged = read - read;
		for (size_t i = 0; i < count; ++i)
			charged += reading_share(read, lengths, i, count, total);
		const auto took = std::chrono::steady_clock::now() - start;
		// every command has the same share and the shares add up to the reading
		CHECK( reading_share(read, lengths, 0, count, total) == 10ns );
		CHECK( charged == read );
		CHECK( took < 20s );
		// the control: the form that sums the lengths itself agrees
		CHECK( reading_share(read, lengths, 7, count)
			== reading_share(read, lengths, 7, count, total) );
		// a count other than the lengths': equal shares
		CHECK( std::fabs(reading_total(lengths, count - 1)) < 1e-9L );
		CHECK( reading_share(read, lengths, 0, count - 1,
			reading_total(lengths, count - 1)) == 10ns );
	}

	// The parser stops reading at the limit: it takes 8 s and more on a
	// fast core to read this conjunction of 320 disequalities, and the call
	// answers the limit of 1 s within 3 s of it, what a loaded machine adds
	// to the position the parser was reading.
	TEST_CASE("the time limit stops the reading of a long formula") {
		using clock = std::chrono::steady_clock;
		std::string fm = "<:x1> != <:y1>";
		for (size_t i = 2; i <= 320; ++i) fm += " && <:x"
			+ std::to_string(i) + "> != <:y" + std::to_string(i) + ">";
		const size_t st = time_limit_param;
		time_limit_param = 1;
		const auto start = clock::now();
		auto r = tau_api::sat(fm);
		const auto took = clock::now() - start;
		time_limit_param = st;
		CHECK_FALSE( r.has_value() );
		bool named = false;
		for (const auto& n : r.report().nodes())
			if (r.report().str(n.key).find("time limit reached")
				!= std::string::npos) named = true;
		CHECK( named );
		CHECK( took < std::chrono::seconds(4) );
	}

	// A destructor that checks the limits while the limit unwinds the stack
	// does not throw again, which would end the process.
	TEST_CASE("a check while a limit unwinds the stack does not throw") {
		struct checks_when_destroyed {
			~checks_when_destroyed() { check_limits(); }
		};
		const size_t st = time_limit_param;
		time_limit_param = 1;
		bool caught = false;
		{
			limits_reading read(std::chrono::seconds(2));
			limits_scope command;
			REQUIRE( limits_scope::reached() == limit_kind::time );
			try {
				checks_when_destroyed checks;
				check_limits();
			} catch (const limit_reached& e) {
				caught = e.kind == limit_kind::time;
			}
			// the check after the unwinding throws again
			CHECK_THROWS_AS( check_limits(), limit_reached );
		}
		time_limit_param = st;
		CHECK( caught );
	}

	// Work that blocks without polling (a solver running in this process)
	// returns after the deadline with fewer polls than a period behind it,
	// so no poll checked the limits. The boundary of the command checks
	// when the work returns: its answer is the limit, not the value the
	// late work computed.
	TEST_CASE("a command whose work returned after its time limit has no "
		"value") {
		// restored when a REQUIRE ends the case too
		struct restore {
			size_t saved = time_limit_param;
			~restore() { time_limit_param = saved; }
		} restore_time_limit;
		time_limit_param = 1;
		// the work passes its deadline and polls less than a period
		const auto late = [] {
			limits().deadline = limits_state::clock::now();
			limits_countdown = limits_poll_period;
			for (int i = 0; i < 10; ++i) poll_limits();
			return result<bool>{}.with_value(true);
		};
		// the control: the same work within its limit keeps its value
		const auto in_time = [] {
			for (int i = 0; i < 10; ++i) poll_limits();
			return result<bool>{}.with_value(true);
		};
		auto a = with_budget<node_t>(late);
		CHECK_FALSE( a.has_value() );
		CHECK( a.has_error() );
		auto b = within_limits(late);
		CHECK_FALSE( b.has_value() );
		CHECK( b.has_error() );
		auto c = limited_step<node_t>(late);
		CHECK_FALSE( c.has_value() );
		CHECK( c.has_error() );
		auto d = with_budget<node_t>(in_time);
		REQUIRE( d.has_value() );
		CHECK( d.value() == true );
		auto e = within_limits(in_time);
		REQUIRE( e.has_value() );
		CHECK( e.value() == true );
		auto f = limited_step<node_t>(in_time);
		REQUIRE( f.has_value() );
		CHECK( f.value() == true );
		// the call inside a command that opened the limits already (the
		// REPL's line) answers the limit itself, before the command
		// prints the value: the same late work, one level down
		{
			limits_scope command;
			auto g = with_budget<node_t>(late);
			CHECK_FALSE( g.has_value() );
			CHECK( g.has_error() );
		}
		{
			limits_scope command;
			auto h = with_budget<node_t>(in_time);
			REQUIRE( h.has_value() );
			CHECK( h.value() == true );
		}
	}

	TEST_CASE("ltl algorithm: an unknown word is an error by name") {
		const std::string saved = ltl_algorithm_param;
		tau_api::set_ltl_algorithm("");
		CHECK( ltl_algorithm_choice() == "" );
		CHECK( load_env_with("TAU_LTL_ALG", "D") );
		CHECK( ltl_algorithm_choice() == "D" );
		tau_api::set_ltl_algorithm("b");
		CHECK( ltl_algorithm_choice() == "B" );
		tau_api::set_ltl_algorithm("auto");
		CHECK( ltl_algorithm_choice() == "" );
		// The setter takes any word and reads an unknown one as auto; the
		// option refuses it.
		tau_api::set_ltl_algorithm("C");
		CHECK( ltl_algorithm_choice() == "" );
		CHECK_FALSE( load_env_with("TAU_LTL_ALG", "C") );
		CHECK_FALSE( idni::options().set_text("ltl-alg", "C")
			.has_value() );
		CHECK( ltl_algorithm_param == "C" );
		ltl_algorithm_param = saved;
	}

	TEST_CASE("ltl propositions: the setter, the getter and the option "
		"write one value") {
		restore_on_exit saved(ltl_propositions_param);
		CHECK( tau_api::get_ltl_propositions() == "hybrid" );
		for (const char* mode : { "atoms", "subformulas", "hybrid" }) {
			REQUIRE( tau_api::set_ltl_propositions(mode).has_value() );
			CHECK( tau_api::get_ltl_propositions() == mode );
			CHECK( idni::options().get_text("ltl-propositions").value()
				== mode );
		}
		REQUIRE( idni::options().set_text("ltl-propositions", "atoms")
			.has_value() );
		CHECK( tau_api::get_ltl_propositions() == "atoms" );
		CHECK_FALSE( ltl_subformula_propositions() );
		CHECK_FALSE( tau_api::set_ltl_propositions("terms").has_value() );
		CHECK( tau_api::get_ltl_propositions() == "atoms" );
		CHECK_FALSE( idni::options().set_text("ltl-propositions", "terms")
			.has_value() );
		CHECK( tau_api::get_ltl_propositions() == "atoms" );
	}

	// ltl-qe-max-vars is gone: the api has no setter or getter of it,
	// count_limits() no entry, the option registry no option, and its
	// variable is not read (a garbage value is no error).
	template <typename A>
	static constexpr bool has_ltl_qe_max_vars =
		requires { A::set_ltl_qe_max_vars(size_t{ 2 }); }
		|| requires { A::get_ltl_qe_max_vars(); };

	TEST_CASE("ltl-qe-max-vars is on no surface") {
		CHECK_FALSE( has_ltl_qe_max_vars<tau_api> );
		for (const auto& l : tau_api::count_limits())
			CHECK( std::string(l.name) != "ltl_qe_max_vars" );
		CHECK_FALSE( idni::options().set_text("ltl-qe-max-vars", "3")
			.has_value() );
		CHECK_FALSE( idni::options().get_text("ltl-qe-max-vars")
			.has_value() );
		CHECK( load_env_with("TAU_LTL_QE_MAX_VARS", "abc") );
	}

	TEST_CASE("ltl game caps write their parameters verbatim") {
		const size_t s3 = ltl_max_refinement_rounds_param;
		const size_t s4 = ltl_window_max_paths_param;
		const size_t s5 = ltl_max_observations_param;
		tau_api::set_ltl_max_refinement_rounds(9);
		CHECK( ltl_max_refinement_rounds_param == 9 );
		tau_api::set_ltl_max_refinement_rounds(0);
		CHECK( ltl_max_refinement_rounds_param == 0 );
		tau_api::set_ltl_window_max_paths(11);
		CHECK( ltl_window_max_paths_param == 11 );
		tau_api::set_ltl_max_observations(99);
		CHECK( ltl_max_observations_param == 99 );
		tau_api::set_ltl_max_observations(0);
		CHECK( ltl_max_observations_param == 0 );
		ltl_max_observations_param = s5;
		ltl_max_refinement_rounds_param = s3;
		ltl_window_max_paths_param = s4;
	}

	// ltl-guard-max-cubes is gone: a HOA label is read into all its cubes.
	// The api has no setter or getter of it, count_limits() no entry, the
	// option registry no option, and its variable is not read (a garbage
	// value is no error).
	template <typename A>
	static constexpr bool has_ltl_guard_max_cubes =
		requires { A::set_ltl_guard_max_cubes(size_t{ 2 }); }
		|| requires { A::get_ltl_guard_max_cubes(); };

	TEST_CASE("ltl-guard-max-cubes is on no surface") {
		CHECK_FALSE( has_ltl_guard_max_cubes<tau_api> );
		for (const auto& l : tau_api::count_limits())
			CHECK( std::string(l.name) != "ltl_guard_max_cubes" );
		CHECK_FALSE( idni::options().set_text("ltl-guard-max-cubes", "3")
			.has_value() );
		CHECK_FALSE( idni::options().get_text("ltl-guard-max-cubes")
			.has_value() );
		CHECK( load_env_with("TAU_LTL_GUARD_MAX_CUBES", "abc") );
	}

	TEST_CASE("consistency caps write their parameters verbatim") {
		const size_t s3 = max_consistency_subsets_param;
		const size_t s4 = max_cover_products_param;
		tau_api::set_max_consistency_subsets(13);
		CHECK( max_consistency_subsets_param == 13 );
		tau_api::set_max_consistency_subsets(0);
		CHECK( max_consistency_subsets_param == 0 );
		tau_api::set_max_cover_products(17);
		CHECK( max_cover_products_param == 17 );
		tau_api::set_max_cover_products(0);
		CHECK( max_cover_products_param == 0 );
		max_consistency_subsets_param = s3;
		max_cover_products_param = s4;
	}

	// Each of these caps takes its environment variable when the
	// environment is loaded, and a later setter call writes over it. The
	// retired ones (refinement rounds, window paths, consistency subsets,
	// cover products) are still read and written, though they bound nothing.
	TEST_CASE("ltl game caps: environment and setter write one value") {
		struct cap {
			const char* var;
			size_t* param;
			size_t (*effective)();
		};
		const cap caps[] = {
			{ "TAU_LTL_SELF_CHECK_STEPS",
				&ltl_self_check_steps_param,
				&ltl_self_check_steps },
			{ "TAU_LTL_FIXED_STEP_SPLIT_MAX_BITS",
				&ltl_fixed_step_split_max_bits_param,
				&ltl_fixed_step_split_max_bits },
			{ "TAU_LTL_REFINEMENT_ROUNDS",
				&ltl_max_refinement_rounds_param,
				[] { return ltl_max_refinement_rounds_param; } },
			{ "TAU_LTL_WINDOW_MAX_PATHS",
				&ltl_window_max_paths_param,
				[] { return ltl_window_max_paths_param; } },
			{ "TAU_LTL_MAX_OBSERVATIONS",
				&ltl_max_observations_param,
				[] { return ltl_max_observations_param; } },
			{ "TAU_MAX_CONSISTENCY_SUBSETS",
				&max_consistency_subsets_param,
				[] { return max_consistency_subsets_param; } },
			{ "TAU_MAX_COVER_PRODUCTS",
				&max_cover_products_param,
				[] { return max_cover_products_param; } }
		};
		for (const auto& c : caps) {
			CAPTURE( c.var );
			const size_t saved = *c.param;
			CHECK( load_env_with(c.var, "7") );
			CHECK( c.effective() == 7 );
			// 0 is a value (unlimited; for a retired option, the default).
			CHECK( load_env_with(c.var, "0") );
			CHECK( c.effective() == 0 );
			CHECK_FALSE( load_env_with(c.var, "-3") );
			CHECK_FALSE( load_env_with(c.var, "abc") );
			CHECK( c.effective() == 0 );
			*c.param = 11;
			CHECK( c.effective() == 11 );
			*c.param = saved;
		}
	}

	// The refinement, window, observation, consistency-subsets and
	// cover-products options are retired: they change no verdict, so the
	// memos must not see them move.
	TEST_CASE("the retired refinement, window, observation, consistency and "
		"cover options are not part of the budget fingerprint") {
		const uint64_t base = verdict_budget_fingerprint<node_t>();
		const size_t s2 = ltl_max_observations_param;
		const size_t s3 = ltl_max_refinement_rounds_param;
		const size_t s4 = ltl_window_max_paths_param;
		const size_t s5 = max_consistency_subsets_param;
		const size_t s6 = max_cover_products_param;
		tau_api::set_ltl_max_refinement_rounds(
			ltl_max_refinement_rounds_param + 1);
		CHECK( verdict_budget_fingerprint<node_t>() == base );
		ltl_max_refinement_rounds_param = s3;
		tau_api::set_ltl_window_max_paths(ltl_window_max_paths_param + 1);
		CHECK( verdict_budget_fingerprint<node_t>() == base );
		ltl_window_max_paths_param = s4;
		tau_api::set_ltl_max_observations(ltl_max_observations_param + 1);
		CHECK( verdict_budget_fingerprint<node_t>() == base );
		ltl_max_observations_param = s2;
		tau_api::set_max_consistency_subsets(
			max_consistency_subsets_param + 1);
		CHECK( verdict_budget_fingerprint<node_t>() == base );
		max_consistency_subsets_param = s5;
		tau_api::set_max_cover_products(max_cover_products_param + 1);
		CHECK( verdict_budget_fingerprint<node_t>() == base );
		max_cover_products_param = s6;
		CHECK( verdict_budget_fingerprint<node_t>() == base );
	}

	// max-constant-size, max-revision-alts and ltl-hoa-max-states are gone:
	// the first two changed what a command answers (a value given up for
	// its size, a preference tier dropped from a revision) without being a
	// time or memory limit, and the third had no effect. The api has no
	// setter or getter of them, count_limits() no entry, the option
	// registry no option, and their variables are not read (a garbage value
	// is no error).
	template <typename A>
	static constexpr bool has_removed_caps =
		requires { A::set_max_constant_size(size_t{ 2 }); }
		|| requires { A::get_max_constant_size(); }
		|| requires { A::set_max_revision_alts(size_t{ 2 }); }
		|| requires { A::get_max_revision_alts(); }
		|| requires { A::set_ltl_hoa_max_states(size_t{ 2 }); }
		|| requires { A::get_ltl_hoa_max_states(); };

	TEST_CASE("the options that capped a result are on no surface") {
		CHECK_FALSE( has_removed_caps<tau_api> );
		for (const char* name : { "max_constant_size", "max_revision_alts",
			"ltl_hoa_max_states" })
		{
			for (const auto& l : tau_api::count_limits())
				CHECK( std::string(l.name) != name );
		}
		for (const char* option : { "max-constant-size",
			"max-revision-alts", "ltl-hoa-max-states" })
		{
			CHECK_FALSE( idni::options().set_text(option, "3")
				.has_value() );
			CHECK_FALSE( idni::options().get_text(option).has_value() );
		}
		CHECK( load_env_with("TAU_MAX_CONSTANT_SIZE", "abc") );
		CHECK( load_env_with("TAU_MAX_REVISION_ALTS", "abc") );
		CHECK( load_env_with("TAU_LTL_HOA_MAX_STATES", "abc") );
	}

	// tref-budget and tref-budget-soft are gone: the tree store counts
	// under the memory limit, like any other memory a command takes. The
	// api has no setter or getter of them, count_limits() no entry, the
	// option registry no option, and their variables are not read.
	template <typename A>
	static constexpr bool has_tref_budget =
		requires { A::set_tref_budget(size_t{ 2 }); }
		|| requires { A::get_tref_budget(); }
		|| requires { A::set_tref_budget_soft_percent(size_t{ 2 }); }
		|| requires { A::get_tref_budget_soft_percent(); };

	TEST_CASE("the tree node budget is on no surface") {
		CHECK_FALSE( has_tref_budget<tau_api> );
		for (const auto& l : tau_api::count_limits())
			CHECK( std::string(l.name).find("tref") == std::string::npos );
		for (const char* option : { "tref-budget", "tref-budget-soft" }) {
			CHECK_FALSE( idni::options().set_text(option, "3")
				.has_value() );
			CHECK_FALSE( idni::options().get_text(option).has_value() );
		}
		CHECK( load_env_with("TAU_TREF_BUDGET", "abc") );
		CHECK( load_env_with("TAU_TREF_BUDGET_SOFT", "abc") );
	}

	// A limit reached is no verdict, so nothing is memoized under it: the
	// limits are not part of the fingerprint.
	TEST_CASE("the limits are not part of the budget fingerprint") {
		const uint64_t base = verdict_budget_fingerprint<node_t>();
		const size_t st = time_limit_param, sm = memory_limit_param;
		tau_api::set_time_limit(5);
		tau_api::set_memory_limit(4096);
		CHECK( verdict_budget_fingerprint<node_t>() == base );
		time_limit_param = st;
		memory_limit_param = sm;
	}

	// A value from the environment is part of the same fingerprint: a memo
	// made under one budget must not answer a query made under another,
	// however the budget was set. A retired option, which bounds nothing,
	// does not move it.
	TEST_CASE("a loaded environment moves the budget fingerprint") {
		struct env { const char* var; size_t* param; bool moves; };
		const env vars[] = {
			{ "TAU_LTL_STRATEGY_MAX_STATES", &ltl_strategy_max_states_param,
				true },
			{ "TAU_LTL_MAX_GAME_APS", &ltl_max_game_aps_param, false },
			{ "TAU_LTL_MAX_OBSERVATIONS", &ltl_max_observations_param, false },
			{ "TAU_MAX_CONSISTENCY_SUBSETS",
				&max_consistency_subsets_param, false },
			{ "TAU_MAX_COVER_PRODUCTS", &max_cover_products_param, false } };
		for (const auto& e : vars) {
			CAPTURE( e.var );
			const size_t saved = *e.param;
			*e.param = 12;
			const uint64_t base = verdict_budget_fingerprint<node_t>();
			CHECK( load_env_with(e.var, "13") );
			CHECK( (verdict_budget_fingerprint<node_t>() != base) == e.moves );
			*e.param = 12;
			CHECK( verdict_budget_fingerprint<node_t>() == base );
			*e.param = saved;
		}
	}

	// The verdict memos are keyed on the formula; the budget fingerprint
	// is what tells them a runtime budget moved in between.
	TEST_CASE("verdict budget fingerprint moves with every budget") {
		const uint64_t base = verdict_budget_fingerprint<node_t>();
		const std::string saved_alg = ltl_algorithm_param;
		// A, B and D are retired: they route as auto does
		tau_api::set_ltl_algorithm("D");
		CHECK( verdict_budget_fingerprint<node_t>() == base );
		tau_api::set_ltl_algorithm("B");
		CHECK( verdict_budget_fingerprint<node_t>() == base );
		ltl_algorithm_param = saved_alg;
		CHECK( verdict_budget_fingerprint<node_t>() == base );
	}

	// pwr-semantic, which has no effect, ships off and reads back.
	TEST_CASE("pwr semantic fallback ships off and round-trips") {
		const bool saved = pwr_semantic_fallback;
		CHECK_FALSE( pwr_semantic_fallback );
		tau_api::set_pwr_semantic_fallback(true);
		CHECK( pwr_semantic_fallback );
		tau_api::set_pwr_semantic_fallback(false);
		CHECK_FALSE( pwr_semantic_fallback );
		pwr_semantic_fallback = saved;
	}

	// ltl-compositional ships off, round-trips and moves the fingerprint.
	TEST_CASE("ltl compositional ships off and round-trips") {
		const bool saved = ltl_compositional_param;
		CHECK_FALSE( ltl_compositional_param );
		const auto base = verdict_budget_fingerprint<node_t>();
		tau_api::set_ltl_compositional(true);
		CHECK( ltl_compositional_param );
		CHECK( verdict_budget_fingerprint<node_t>() != base );
		tau_api::set_ltl_compositional(false);
		CHECK_FALSE( ltl_compositional_param );
		CHECK( verdict_budget_fingerprint<node_t>() == base );
		ltl_compositional_param = saved;
	}

	// ltl-minimize-strategy ships off, round-trips and moves the fingerprint.
	TEST_CASE("ltl minimize strategy ships off and round-trips") {
		const bool saved = ltl_minimize_strategy_param;
		CHECK_FALSE( ltl_minimize_strategy_param );
		const auto base = verdict_budget_fingerprint<node_t>();
		tau_api::set_ltl_minimize_strategy(true);
		CHECK( ltl_minimize_strategy_param );
		CHECK( verdict_budget_fingerprint<node_t>() != base );
		tau_api::set_ltl_minimize_strategy(false);
		CHECK_FALSE( ltl_minimize_strategy_param );
		CHECK( verdict_budget_fingerprint<node_t>() == base );
		ltl_minimize_strategy_param = saved;
	}

	// ltl-verify-strategy ships off, round-trips and moves the fingerprint.
	TEST_CASE("ltl verify strategy ships off and round-trips") {
		const bool saved = ltl_verify_strategy_param;
		CHECK_FALSE( ltl_verify_strategy_param );
		CHECK_FALSE( ltlsynt_options().check );
		const auto base = verdict_budget_fingerprint<node_t>();
		tau_api::set_ltl_verify_strategy(true);
		CHECK( ltl_verify_strategy_param );
		CHECK( ltlsynt_options().check );
		CHECK( verdict_budget_fingerprint<node_t>() != base );
		tau_api::set_ltl_verify_strategy(false);
		CHECK_FALSE( ltl_verify_strategy_param );
		CHECK( verdict_budget_fingerprint<node_t>() == base );
		ltl_verify_strategy_param = saved;
	}

	// An algebra's options steer how its formulas are decided, and the
	// memos are keyed on the formula alone, so each write moves it.
	TEST_CASE("BA options and preprocessing are part of the budget fingerprint") {
		auto& repo = idni::options();
		for (const option_spec& spec : pack_ba_option_specs<node_t>()) {
			CAPTURE(spec.name);
			// the key reads back as set or unset, not as itself
			if (spec.name == "nlang-api-key") continue;
			const uint64_t before = verdict_budget_fingerprint<node_t>();
			REQUIRE( repo.set(spec.name, repo.value(spec.name))
				.has_value() );
			CHECK( verdict_budget_fingerprint<node_t>() != before );
		}
		const uint64_t base = verdict_budget_fingerprint<node_t>();
		const bool saved = preprocessing;
		tau_api::set_preprocessing(!saved);
		CHECK( verdict_budget_fingerprint<node_t>() != base );
		tau_api::set_preprocessing(saved);
		CHECK( verdict_budget_fingerprint<node_t>() == base );
	}

	TEST_CASE("the repository refuses a name no option has") {
		auto& repo = idni::options();
		for (const char* name : { "nope-nothing", "nothing", "-x", "bv-" })
		{
			CAPTURE(name);
			auto set = repo.set_text(name, "1");
			CHECK_FALSE( set.has_value() );
			CHECK( set.report().has_error() );
			CHECK_FALSE( repo.get_text(name).has_value() );
		}
	}

#ifdef TAU_PACK_HAS_BA_NLANG
	TEST_CASE("nlang text options round-trip by name") {
		auto& repo = idni::options();
		for (const char* name : { "nlang-provider", "nlang-endpoint",
			"nlang-model", "nlang-api-key", "nlang-effort",
			"nlang-max-tokens", "nlang-fallback", "nlang-http-timeout",
			"nlang-cache-max" })
				CHECK( repo.find(name) != nullptr );
		restore_on_exit saved(nlang_llm_options());
		nlang_llm_options() = {};

		REQUIRE( repo.set_text("nlang-model", "my-model-1").has_value() );
		CHECK( repo.get_text("nlang-model").value() == "my-model-1" );
		CHECK( nlang_llm_options().model == "my-model-1" );

		REQUIRE( repo.set_text("nlang-endpoint", "http://localhost:8080/v1")
			.has_value() );
		CHECK( repo.get_text("nlang-endpoint").value()
			== "http://localhost:8080/v1" );

		// a closed set of words: another one is refused and changes nothing
		REQUIRE( repo.set_text("nlang-provider", "anthropic").has_value() );
		auto bad = repo.set_text("nlang-provider", "nobody");
		CHECK_FALSE( bad.has_value() );
		CHECK( report_has_code(bad.report(), code::invalid_argument) );
		CHECK( repo.get_text("nlang-provider").value() == "anthropic" );
		CHECK_FALSE( repo.set_text("nlang-effort", "extreme").has_value() );
		REQUIRE( repo.set_text("nlang-effort", "high").has_value() );
		CHECK( repo.get_text("nlang-effort").value() == "high" );

		// the empty text clears the option
		CHECK( repo.set_text("nlang-model", "").has_value() );
		CHECK( nlang_llm_options().model.empty() );
	}

	TEST_CASE("the nlang key never reads back") {
		auto& repo = idni::options();
		restore_on_exit saved(nlang_llm_options());
		REQUIRE( repo.set_text("nlang-api-key", "sk-secret").has_value() );
		CHECK( repo.get_text("nlang-api-key").value() == "set" );
		CHECK( nlang_llm_options().api_key == "sk-secret" );
	}

	TEST_CASE("a text option and a numeric one refuse a value of the other kind") {
		auto& repo = idni::options();
		for (const char* name : { "nlang-model", "nlang-api-key" }) {
			CAPTURE(name);
			CHECK_FALSE( repo.set(name, option_value{ std::size_t{ 1 } })
				.has_value() );
		}
		for (const char* name : { "nlang-max-tokens", "nlang-fallback" }) {
			CAPTURE(name);
			CHECK_FALSE( repo.set_text(name, "x").has_value() );
		}
	}

	TEST_CASE("nlang-max-tokens and nlang-fallback round-trip by name") {
		auto& repo = idni::options();
		restore_on_exit saved(nlang_llm_options());
		REQUIRE( repo.set_text("nlang-max-tokens", "512").has_value() );
		CHECK( nlang_llm_options().max_tokens == 512 );
		// 0 is kept, and a request then asks for the default
		REQUIRE( repo.set_text("nlang-max-tokens", "0").has_value() );
		CHECK( repo.get_text("nlang-max-tokens").value() == "0" );
		CHECK( llm_config_from_env().max_tokens == llm_default_max_tokens );
		REQUIRE( repo.set_text("nlang-fallback", "off").has_value() );
		CHECK_FALSE( nlang_llm_options().fallback );
		REQUIRE( repo.set_text("nlang-fallback", "on").has_value() );
		CHECK( nlang_llm_options().fallback );
	}
#endif

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("bv options round-trip by name") {
		auto& repo = idni::options();
		CHECK( repo.find("bv-widening") != nullptr );
		restore_on_exit saved_elim(bv_definitional_elimination);
		restore_on_exit saved_atoms(bv_defelim_max_atoms);
		restore_on_exit saved_width(bv_max_width_option);
		REQUIRE( repo.set_text("bv-definitional-elimination", "off")
			.has_value() );
		CHECK_FALSE( bv_definitional_elimination );
		CHECK( repo.get_text("bv-definitional-elimination").value()
			== "false" );
		REQUIRE( repo.set_text("bv-definitional-elimination", "on")
			.has_value() );
		CHECK( bv_definitional_elimination );

		REQUIRE( repo.set_text("bv-defelim-max-atoms", "5").has_value() );
		CHECK( bv_defelim_max_atoms == 5 );

		// bv-max-width is retired: it takes 0 as its default, and the
		// width widening may compute at stays the widest type
		REQUIRE( repo.set_text("bv-max-width", "12").has_value() );
		CHECK( bv_max_width_option == 12 );
		CHECK( bv_max_width == bv_type_max_width );
		CHECK( bv_width_cap() == bv_type_max_width );
		REQUIRE( repo.set_text("bv-max-width", "0").has_value() );
		CHECK( bv_max_width_option == bv_max_width_default );
		CHECK( bv_max_width_default == bv_type_max_width );
	}

	// The case-split cap follows the block budgets: 0 = unlimited = SIZE_MAX.
	TEST_CASE("bv case split cap maps 0 to SIZE_MAX") {
		auto& repo = idni::options();
		restore_on_exit saved(bv_case_split_max_tests);
		REQUIRE( repo.set_text("bv-case-split-max-tests", "3").has_value() );
		CHECK( bv_case_split_max_tests == 3 );
		REQUIRE( repo.set_text("bv-case-split-max-tests", "0").has_value() );
		CHECK( repo.get_text("bv-case-split-max-tests").value() == "0" );
		CHECK( bv_case_split_max_tests
			== std::numeric_limits<size_t>::max() );
	}

	TEST_CASE("bv case split growth cap maps 0 to SIZE_MAX") {
		auto& repo = idni::options();
		restore_on_exit saved(bv_case_split_max_growth);
		REQUIRE( repo.set_text("bv-case-split-max-growth", "3").has_value() );
		CHECK( bv_case_split_max_growth == 3 );
		REQUIRE( repo.set_text("bv-case-split-max-growth", "0").has_value() );
		CHECK( repo.get_text("bv-case-split-max-growth").value() == "0" );
		CHECK( bv_case_split_max_growth
			== std::numeric_limits<size_t>::max() );
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE("interpreter statics") {
		const size_t sw = interpreter<node_t>::spec_size_warn_threshold;
		const size_t gm = interpreter<node_t>::gc_min_size;
		const double gf = interpreter<node_t>::gc_growth_factor;
		tau_api::set_spec_size_warn(4096);
		CHECK( interpreter<node_t>::spec_size_warn_threshold == 4096 );
		tau_api::set_gc_min_size(512);
		CHECK( interpreter<node_t>::gc_min_size == 512 );
		tau_api::set_gc_growth_factor(2.5);
		CHECK( interpreter<node_t>::gc_growth_factor
			== doctest::Approx(2.5) );
		CHECK( tau_api::get_gc_growth_factor() == doctest::Approx(2.5) );
		interpreter<node_t>::spec_size_warn_threshold = sw;
		interpreter<node_t>::gc_min_size = gm;
		interpreter<node_t>::gc_growth_factor = gf;
	}

	// Enum setters: in-range casts, out-of-range clamps to the default.
	TEST_CASE("set_preprocess_placement clamps to per_leaf") {
		const preprocess_site saved = preprocess_placement;
		tau_api::set_preprocess_placement(0);
		CHECK( preprocess_placement == preprocess_site::per_leaf );
		tau_api::set_preprocess_placement(1);
		CHECK( preprocess_placement == preprocess_site::per_block );
		tau_api::set_preprocess_placement(2);
		CHECK( preprocess_placement == preprocess_site::per_formula );
		tau_api::set_preprocess_placement(99);
		CHECK( preprocess_placement == preprocess_site::per_leaf );
		tau_api::set_preprocess_placement(-1);
		CHECK( preprocess_placement == preprocess_site::per_leaf );
		preprocess_placement = saved;
	}

	TEST_CASE("set_preprocess_method clamps to anti_prenex_result") {
		const preprocess_mode saved = preprocess_method;
		tau_api::set_preprocess_method(0);
		CHECK( preprocess_method == preprocess_mode::anti_prenex_result );
		tau_api::set_preprocess_method(1);
		CHECK( preprocess_method == preprocess_mode::defer );
		tau_api::set_preprocess_method(5);
		CHECK( preprocess_method == preprocess_mode::anti_prenex_result );
		preprocess_method = saved;
	}

	TEST_CASE("set_solver_placement clamps to eager") {
		const solver_site saved = solver_placement;
		tau_api::set_solver_placement(0);
		CHECK( solver_placement == solver_site::eager );
		tau_api::set_solver_placement(1);
		CHECK( solver_placement == solver_site::per_closed_block );
		tau_api::set_solver_placement(2);
		CHECK( solver_placement == solver_site::per_formula );
		tau_api::set_solver_placement(7);
		CHECK( solver_placement == solver_site::eager );
		solver_placement = saved;
	}

	// NOTE the asymmetric default: out-of-range clamps to
	// ext_rewrite_no_models (the shipped default), NOT to baseline.
	TEST_CASE("set_cvc5_options clamps to ext_rewrite_no_models") {
		const cvc5_option_set saved = cvc5_options;
		tau_api::set_cvc5_options(
			static_cast<int>(cvc5_option_set::baseline));
		CHECK( cvc5_options == cvc5_option_set::baseline );
		tau_api::set_cvc5_options(
			static_cast<int>(cvc5_option_set::combined_best));
		CHECK( cvc5_options == cvc5_option_set::combined_best );
		tau_api::set_cvc5_options(999);
		CHECK( cvc5_options == cvc5_option_set::ext_rewrite_no_models );
		cvc5_options = saved;
	}
	// The normalizer and tree caches are keyed on the formula alone: a
	// setter that changes a semantic option empties them, one that leaves
	// the options as they were keeps them. A write of a BA option always
	// empties them.
	TEST_CASE("a semantic option change empties the tree caches") {
		using cache_t = subtree_unordered_map<node_t, tref>;
		static cache_t& cache = tau::template create_cache<cache_t>();
		tref key = tau::_T();
		auto fill = [&] { cache.clear(); cache.emplace(key, key); };
		const size_t saved_vars = lgrs_max_vars;

		fill();
		tau_api::set_lgrs_max_vars(saved_vars);
		CHECK( cache.contains(key) );
		tau_api::set_lgrs_max_vars(saved_vars + 1);
		CHECK_FALSE( cache.contains(key) );
		tau_api::set_lgrs_max_vars(saved_vars);

		fill();
		auto& repo = idni::options();
		const bool factoring = ba_component_factoring;
		CHECK( repo.set("ba-component-factoring", option_value{ !factoring })
			.has_value() );
		CHECK_FALSE( cache.contains(key) );
		CHECK( repo.set("ba-component-factoring", option_value{ factoring })
			.has_value() );

		// a display option is not semantic
		fill();
		tau_api::set_indenting(!pretty_printer_indenting);
		tau_api::set_indenting(!pretty_printer_indenting);
		CHECK( cache.contains(key) );
		cache.clear();
	}

	// Every count limit the bindings enumerate reads back what its setter
	// wrote, through the getter of the same name. The floor is the number of
	// count limits api::count_limits() lists (34): one retired lowers it,
	// so a shorter list is a lost entry.
	TEST_CASE("every count limit round-trips through its getter") {
		const auto limits = tau_api::count_limits();
		CHECK( limits.size() >= 34 );
		for (const auto& l : limits) {
			CAPTURE( l.name );
			const size_t saved = l.get();
			l.set(7);
			CHECK( l.get() == 7 );
			l.set(saved);
			CHECK( l.get() == saved );
		}
	}

	// The names follow the setters, so a binding can build set_<name> and
	// get_<name> from them.
	TEST_CASE("count limit names are unique and name a setter") {
		std::set<std::string> seen;
		for (const auto& l : tau_api::count_limits())
			CHECK( seen.insert(l.name).second );
		for (const char* n : { "ltl_mealy_max_states",
			"ltl_mealy_max_edges", "compile_max_table_edges",
			"program_set_max_disjuncts",
			"ltl_max_observations", "time_limit", "memory_limit",
			"bf_dependence_max_nodes", "max_blast_reentry_depth",
			"log_max_nodes", "normalize_timeout" })
		{
			CAPTURE( n );
			CHECK( seen.contains(n) );
		}
	}

	TEST_CASE("the limits that are not a count read back") {
		const std::string alg = ltl_algorithm_param;
		tau_api::set_ltl_algorithm("d");
		CHECK( tau_api::get_ltl_algorithm() == "D" );
		tau_api::set_ltl_algorithm("auto");
		CHECK( tau_api::get_ltl_algorithm() == "auto" );
		ltl_algorithm_param = alg;
	}

	// A data fixpoint ends on its own (ltl_aba_data_game.tmpl.h); the time
	// and memory limits are its only bounds, so ltl-data-fixpoint-rounds is
	// gone: the api has no setter or getter of it, count_limits() no entry,
	// the option registry no option, and its variable is not read (a
	// garbage value is no error).
	template <typename A>
	static constexpr bool has_ltl_data_fixpoint_rounds =
		requires { A::set_ltl_data_fixpoint_rounds(size_t{ 2 }); }
		|| requires { A::get_ltl_data_fixpoint_rounds(); };

	TEST_CASE("ltl-data-fixpoint-rounds is on no surface") {
		CHECK_FALSE( has_ltl_data_fixpoint_rounds<tau_api> );
		for (const auto& l : tau_api::count_limits())
			CHECK( std::string(l.name) != "ltl_data_fixpoint_rounds" );
		CHECK_FALSE( idni::options().set_text("ltl-data-fixpoint-rounds",
			"3").has_value() );
		CHECK_FALSE( idni::options().get_text("ltl-data-fixpoint-rounds")
			.has_value() );
		CHECK( load_env_with("TAU_LTL_DATA_FIXPOINT_ROUNDS", "abc") );
	}

	// The retired observation option reads back what was set, and 0 and a
	// large value are no bound.
	TEST_CASE("the retired ltl observation option reads back what was set") {
		const size_t saved = ltl_max_observations_param;
		tau_api::set_ltl_max_observations(5);
		CHECK( tau_api::get_ltl_max_observations() == 5 );
		tau_api::set_ltl_max_observations(0);
		CHECK( tau_api::get_ltl_max_observations() == 0 );
		tau_api::set_ltl_max_observations(1000);
		CHECK( tau_api::get_ltl_max_observations() == 1000 );
		ltl_max_observations_param = saved;
	}

	// ltl-max-game-aps has no effect, so it is no part of the fingerprint.
	TEST_CASE("ltl-max-game-aps is not in the budget fingerprint") {
		const size_t s1 = ltl_max_game_aps_param;
		const uint64_t base = verdict_budget_fingerprint<node_t>();
		tau_api::set_ltl_max_game_aps(3);
		CHECK( verdict_budget_fingerprint<node_t>() == base );
		ltl_max_game_aps_param = s1;
		CHECK( verdict_budget_fingerprint<node_t>() == base );
	}
	// Every count setter keeps the count a valid long.
	TEST_CASE("count setters saturate a value above LONG_MAX") {
		constexpr long lmax = std::numeric_limits<long>::max();
		auto check = [](void (*set)(size_t), auto* param) {
			using T = std::remove_pointer_t<decltype(param)>;
			const T saved = *param;
			set(std::numeric_limits<size_t>::max());
			CHECK( *param == static_cast<T>(lmax) );
			set((size_t) lmax + 1);
			CHECK( *param == static_cast<T>(lmax) );
			set(42);
			CHECK( *param == 42 );
			*param = saved;
		};
		check(&tau_api::set_max_consistency_subsets,
			&max_consistency_subsets_param);
		check(&tau_api::set_max_cover_products, &max_cover_products_param);
		check(&tau_api::set_ltl_max_refinement_rounds,
			&ltl_max_refinement_rounds_param);
		check(&tau_api::set_ltl_self_check_steps,
			&ltl_self_check_steps_param);
		check(&tau_api::set_ltl_fixed_step_split_max_bits,
			&ltl_fixed_step_split_max_bits_param);
		{
			// each bit doubles the cases of the split, so it reads at most 16
			const size_t saved = ltl_fixed_step_split_max_bits_param;
			tau_api::set_ltl_fixed_step_split_max_bits(20);
			CHECK( tau_api::get_ltl_fixed_step_split_max_bits() == 16 );
			tau_api::set_ltl_fixed_step_split_max_bits(saved);
		}
		check(&tau_api::set_ltl_max_game_aps, &ltl_max_game_aps_param);
		{
			// the retired option still reads at most 30
			const size_t saved = ltl_max_game_aps_param;
			tau_api::set_ltl_max_game_aps(40);
			CHECK( tau_api::get_ltl_max_game_aps() == 30 );
			tau_api::set_ltl_max_game_aps(12);
			CHECK( tau_api::get_ltl_max_game_aps() == 12 );
			tau_api::set_ltl_max_game_aps(saved);
		}
		check(&tau_api::set_ltl_window_max_paths,
			&ltl_window_max_paths_param);
		check(&tau_api::set_ltl_max_observations,
			&ltl_max_observations_param);
	}

	// The two switches write the field that the option of the same name
	// reads.
	TEST_CASE("step-definitional-propagation: the setter writes what the "
		"option reads") {
		struct restore {
			const bool saved = interpreter<node_t>::definitional_propagation;
			~restore() {
				tau_api::set_step_definitional_propagation(saved);
			}
		} guard;
		for (bool on : { false, true }) {
			tau_api::set_step_definitional_propagation(on);
			auto text = idni::options().get_text(
				"step-definitional-propagation");
			REQUIRE( text.has_value() );
			CHECK( text.value() == (on ? "true" : "false") );
		}
	}

#ifdef TAU_PACK_HAS_BA_TAU
	TEST_CASE("ba-component-factoring: the setter writes what the option "
		"reads") {
		struct restore {
			const bool saved = ba_component_factoring;
			~restore() { tau_api::set_ba_component_factoring(saved); }
		} guard;
		for (bool on : { false, true }) {
			tau_api::set_ba_component_factoring(on);
			auto text = idni::options().get_text("ba-component-factoring");
			REQUIRE( text.has_value() );
			CHECK( text.value() == (on ? "true" : "false") );
		}
	}
#endif // TAU_PACK_HAS_BA_TAU

	// Operator new calls give_up_memory_reserve when an allocation fails
	// (global_limits.h). The cases call it themselves: no memory is filled.
	TEST_CASE("a failed allocation reaches the memory limit of the command") {
		struct restore {
			const std::new_handler before = std::get_new_handler();
			~restore() {
				std::set_new_handler(before);
				for (auto& part : memory_reserve)
					std::free(part.exchange(nullptr));
				allocation_failed = false;
			}
		} guard;
		auto checked = [] {
			try { check_limits(); }
			catch (const limit_reached& e) { return e.kind; }
			return limit_kind::none;
		};
		keep_memory_reserve();
		REQUIRE_FALSE( memory_reserve_given_up() );
		SUBCASE("the work goes on to its next check") {
			limits_scope command;
			CHECK( checked() == limit_kind::none );
			CHECK_NOTHROW( give_up_memory_reserve() );
			CHECK( memory_reserve[1].load() != nullptr );
			CHECK( checked() == limit_kind::memory );
		}
		SUBCASE("a second one before that check ends the work") {
			limits_scope command;
			CHECK_NOTHROW( give_up_memory_reserve() );
			CHECK_THROWS_AS( give_up_memory_reserve(), std::bad_alloc );
			CHECK( memory_reserve[1].load() == nullptr );
			CHECK( checked() == limit_kind::memory );
		}
		SUBCASE("it counts on whatever thread it failed") {
			limits_scope command;
			std::thread([] { give_up_memory_reserve(); }).join();
			CHECK( checked() == limit_kind::memory );
		}
		SUBCASE("the reading of a line outside a command ends at once") {
			limit_kind stopped = limit_kind::none;
			const auto r = within_reading_deadline({}, stopped, [] {
				give_up_memory_reserve();
				return result<bool>{}.with_value(true);
			});
			CHECK_FALSE( r.has_value() );
			CHECK( stopped == limit_kind::memory );
		}
		SUBCASE("a share of the limits leaves the rest to the command") {
			limits_scope command;
			limits_share share(50);
			give_up_memory_reserve();
			CHECK( checked() == limit_kind::memory );
			CHECK( share.end() );
			CHECK( checked() == limit_kind::none );
		}
		// the next command has the reserve again and starts afresh
		CHECK( clear_left_after_limit<node_t>() );
		CHECK_FALSE( memory_reserve_given_up() );
		limits_scope next;
		CHECK( checked() == limit_kind::none );
	}
}
