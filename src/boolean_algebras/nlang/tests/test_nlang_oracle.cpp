// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <chrono>
#include <compare>
#include <limits>
#include <optional>

#ifndef _WIN32
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "test_init.h"
#include "tau_pack.h"
#include "global_limits.h"
#include "boolean_algebras/nlang/nlang_ba.h"

using namespace idni::tau_lang;

namespace {

// Sets an environment variable for the scope and restores its old value.
struct scoped_env {
	scoped_env(const char* name, const char* value) : name(name) {
		auto old = test_env(name);
		old.print_pending();
		REQUIRE(old.has_value());
		saved = old.value();
		setenv(name, value, 1);
	}
	~scoped_env() {
		if (saved) setenv(name, saved->c_str(), 1);
		else unsetenv(name);
	}
	const char* name;
	std::optional<std::string> saved;
};

// Points the oracle at a closed local port, so every request fails at once
// with no network access.
struct failing_endpoint {
	scoped_env no_proxy_upper{ "NO_PROXY", "*" };
	scoped_env no_proxy_lower{ "no_proxy", "*" };
	llm_options saved = nlang_llm_options();
	size_t saved_timeout = nlang_http_timeout_sec;
	failing_endpoint() {
		nlang_llm_options().api_key = "test-key";
		nlang_llm_options().endpoint = "http://127.0.0.1:9";
		nlang_http_timeout_sec = 2;
	}
	~failing_endpoint() {
		nlang_llm_options() = saved;
		nlang_http_timeout_sec = saved_timeout;
	}
};

#ifndef _WIN32
// Points the oracle at a socket of this machine that takes every
// connection and never answers, so a request ends at nlang-http-timeout.
// The socket calls name the global functions: test_init.h brings std into
// scope, and for an unqualified bind libc++'s std::bind is the better match.
struct silent_endpoint {
	scoped_env no_proxy_upper{ "NO_PROXY", "*" };
	scoped_env no_proxy_lower{ "no_proxy", "*" };
	llm_options saved = nlang_llm_options();
	size_t saved_timeout = nlang_http_timeout_sec;
	int fd = ::socket(AF_INET, SOCK_STREAM, 0);
	silent_endpoint() {
		REQUIRE( fd >= 0 );
		sockaddr_in a{};
		a.sin_family = AF_INET;
		a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		socklen_t len = sizeof a;
		REQUIRE( ::bind(fd, reinterpret_cast<sockaddr*>(&a), len) == 0 );
		REQUIRE( ::listen(fd, 8) == 0 );
		REQUIRE( ::getsockname(fd, reinterpret_cast<sockaddr*>(&a), &len)
			== 0 );
		nlang_llm_options().api_key = "test-key";
		nlang_llm_options().endpoint = "http://127.0.0.1:"
			+ std::to_string(ntohs(a.sin_port));
		nlang_http_timeout_sec = 1;
	}
	~silent_endpoint() {
		nlang_llm_options() = saved;
		nlang_http_timeout_sec = saved_timeout;
		if (fd >= 0) ::close(fd);
	}
};
#endif

} // namespace

TEST_SUITE("nlang oracle") {

// The UNKNOWN error a question without an answer carries.
static bool unknown(const report& rep) {
	return report_has_code(rep, code::solver_error);
}

TEST_CASE("a failed request is an UNKNOWN error and is not cached") {
	failing_endpoint ep;
	auto q = llm_query("ping");
	CHECK( q.has_error() );
	CHECK( unknown(q.report()) );
	const size_t before = llm_cache_size();
	CHECK( unknown(llm_is_empty("the sky is green").report()) );
	CHECK( unknown(llm_is_universal("the sky is green").report()) );
	CHECK( unknown(llm_equivalent("the sky is green", "grass is blue")
		.report()) );
	CHECK( unknown(llm_stronger_statement("the sky is green").report()) );
	CHECK( unknown(llm_decompose("the sky is green").report()) );
	CHECK( llm_cache_size() == before );
}

// Without a key the descriptor's decisions say UNKNOWN: a contradiction
// is never taken for a satisfiable constant.
TEST_CASE("without a key a decision the structure leaves open is UNKNOWN") {
	scoped_env no_openai{ "OPENAI_API_KEY", "" };
	scoped_env no_anthropic{ "ANTHROPIC_API_KEY", "" };
	scoped_env no_tau{ "TAU_NLANG_API_KEY", "" };
	const llm_options saved = nlang_llm_options();
	nlang_llm_options() = {};
	nlang_llm_options().provider = "openai";
	nlang_ba c{ "it rains and it does not rain" };
	CHECK( normalize_nlang(c).has_error() );
	auto structural = nlang_ba{ "it rains" } & ~nlang_ba{ "it rains" };
	auto n = normalize_nlang(structural);
	REQUIRE( n.has_value() );
	CHECK( is_nlang_zero(n.value()) );
	nlang_llm_options() = saved;
}

// A constant leaves the process only when a decision needs it: parsing one
// against an endpoint that fails every request still succeeds.
TEST_CASE("parsing a constant asks the oracle nothing") {
	failing_endpoint ep;
	const size_t before = llm_request_count();
	auto c = parse_nlang<TAU_PACK_BASE_BAS>("{it rains and it pours}");
	REQUIRE( c.has_value() );
	const auto& v = std::get<nlang_ba>(c->first);
	CHECK( v.fm->k == nlang_ba::formula::kind::atom );
	CHECK( llm_request_count() == before );
	// a decision does ask
	CHECK( normalize_nlang(v).has_error() );
	CHECK( llm_request_count() > before );
}

// A statement cannot close the quotes it is written in.
TEST_CASE("a statement goes into a prompt as a JSON string") {
	CHECK( llm_json_string("it's \"so\"\n") == "\"it's \\\"so\\\"\\n\"" );
	CHECK( llm_json_string(std::string("a\x01" "b")) == "\"a\\u0001b\"" );
}

// The seconds of nlang-http-timeout become milliseconds without overflow:
// a value too large for the transport is no cap of its own, and the time
// left to the command still bounds the request.
TEST_CASE("the timeout of a request saturates instead of overflowing") {
	constexpr long long ms_max = std::numeric_limits<long>::max();
	auto t = llm_timeout(0, std::nullopt);
	CHECK( t.ms == 0 );
	CHECK( !t.by_command );
	t = llm_timeout(2, std::nullopt);
	CHECK( t.ms == 2000 );
	CHECK( !t.by_command );
	// the earlier of the two ends the request
	t = llm_timeout(2, 1500);
	CHECK( t.ms == 1500 );
	CHECK( t.by_command );
	t = llm_timeout(2, 3000);
	CHECK( t.ms == 2000 );
	CHECK( !t.by_command );
	t = llm_timeout(0, 3000);
	CHECK( t.ms == 3000 );
	CHECK( t.by_command );
	// the time left is one ms at least, and at most what the transport takes
	t = llm_timeout(0, -5);
	CHECK( t.ms == 1 );
	CHECK( t.by_command );
	t = llm_timeout(0, std::numeric_limits<long long>::max());
	CHECK( t.ms == ms_max );
	// the largest value that fits, and the ones past it
	const size_t fits = static_cast<size_t>(ms_max / 1000);
	CHECK( llm_timeout(fits, std::nullopt).ms
		== static_cast<long long>(fits) * 1000 );
	for (size_t huge : { fits + 1,
		static_cast<size_t>(std::numeric_limits<long long>::max() / 1000)
			+ 1,
		std::numeric_limits<size_t>::max() })
	{
		CAPTURE( huge );
		t = llm_timeout(huge, std::nullopt);
		CHECK( t.ms == 0 );
		CHECK( !t.by_command );
		t = llm_timeout(huge, 4000);
		CHECK( t.ms == 4000 );
		CHECK( t.by_command );
	}
	// a smaller transport limit saturates the same way
	CHECK( llm_timeout(5, std::nullopt, 5000).ms == 5000 );
	CHECK( llm_timeout(6, std::nullopt, 5000).ms == 0 );
	t = llm_timeout(6, 9000, 5000);
	CHECK( t.ms == 5000 );
	CHECK( t.by_command );
}

TEST_CASE("equivalence recognizes structural spellings of both constants") {
	failing_endpoint ep;
	using F = nlang_ba::formula;
	const auto one = nlang_ba::from_fm(F::mk_not(F::mk_bot()));
	const auto zero = nlang_ba::from_fm(F::mk_not(F::mk_top()));
	const auto requests = llm_request_count();
	CHECK( nlang_ba::top().semantically_equal(one).value() );
	CHECK( one.semantically_equal(nlang_ba::top()).value() );
	CHECK( nlang_ba::bottom().semantically_equal(zero).value() );
	CHECK( zero.semantically_equal(nlang_ba::bottom()).value() );
	CHECK( !one.semantically_equal(nlang_ba::bottom()).value() );
	CHECK( !zero.semantically_equal(nlang_ba::top()).value() );
	const auto rain = F::mk_atom("rain");
	const auto either = nlang_ba::from_fm(F::mk_or(rain, F::mk_not(rain)));
	const auto both = nlang_ba::from_fm(F::mk_and(rain, F::mk_not(rain)));
	CHECK( nlang_ba::top().semantically_equal(either).value() );
	CHECK( both.semantically_equal(nlang_ba::bottom()).value() );
	const auto atom = nlang_ba::from_string("not (nothing)");
	CHECK( atom.to_string() == one.to_string() );
	CHECK( !nlang_ba::top().semantically_equal(atom).value() );
	CHECK( !atom.semantically_equal(nlang_ba::top()).value() );
	CHECK( !atom.semantically_equal(one).value() );
	CHECK( !one.semantically_equal(atom).value() );
	const auto same = either.semantically_equal(one);
	CHECK( (same.has_value() && same.value()) );
	const auto different = either.semantically_equal(both);
	CHECK( (different.has_value() && !different.value()) );
	CHECK( llm_request_count() == requests );
}

TEST_CASE("without a key equivalence is decided by the text alone or UNKNOWN") {
	scoped_env no_openai{ "OPENAI_API_KEY", "" };
	scoped_env no_anthropic{ "ANTHROPIC_API_KEY", "" };
	scoped_env no_tau{ "TAU_NLANG_API_KEY", "" };
	const llm_options saved = nlang_llm_options();
	nlang_llm_options() = {};
	nlang_llm_options().provider = "openai";
	const size_t before = llm_cache_size();
	CHECK( llm_equivalent("the sky is green", "the sky is green").value() );
	CHECK( !llm_equivalent("nothing", "the sky is green").value() );
	CHECK( !llm_equivalent("the sky is green", "everything").value() );
	CHECK( llm_equivalent("the sky is green", "grass is blue").has_error() );
	CHECK( llm_equivalent("grass is blue", "the sky is green").has_error() );
	CHECK( llm_cache_size() == before );
	nlang_llm_options() = saved;
}

// The name the configuration error of rep gives: a code::not_found node
// that names what is not set up; nullopt when rep has none.
static std::optional<std::string> configuration_named(const report& rep) {
	for (const auto& n : rep.nodes())
		if (n.tag == code::not_found)
			if (auto name = node_attr_text(rep, n,
					tau_lang::label::name))
				return name;
	return std::nullopt;
}

// No answer for want of a key is a configuration error that names the
// option, which the self-check of a verdict reads; a request that fails is
// UNKNOWN alone.
TEST_CASE("without a key the error names nlang-api-key") {
	scoped_env no_openai{ "OPENAI_API_KEY", "" };
	scoped_env no_anthropic{ "ANTHROPIC_API_KEY", "" };
	scoped_env no_tau{ "TAU_NLANG_API_KEY", "" };
	const llm_options saved = nlang_llm_options();
	nlang_llm_options() = {};
	nlang_llm_options().provider = "openai";
	auto q = llm_query("ping");
	CHECK( q.has_error() );
	CHECK( configuration_named(q.report())
		== std::optional<std::string>{ "nlang-api-key" } );
	CHECK( configuration_named(llm_is_empty("the sky is green").report())
		== std::optional<std::string>{ "nlang-api-key" } );
	nlang_llm_options() = saved;
	failing_endpoint ep;
	auto failed = llm_query("ping");
	CHECK( unknown(failed.report()) );
	CHECK( !configuration_named(failed.report()) );
}

#ifndef _WIN32
// A request that meets nlang-http-timeout meets a time limit the user set:
// its error carries label::timeout, as the error of a bounded call does,
// so the self-check of a verdict reads it as that limit. A request refused
// at once does not.
TEST_CASE("a request stopped by nlang-http-timeout carries the timeout") {
	{
		silent_endpoint ep;
		auto q = llm_query("ping");
		CHECK( q.has_error() );
		CHECK( unknown(q.report()) );
		CHECK( report_has_attr(q.report(), tau_lang::label::timeout) );
	}
	failing_endpoint ep;
	auto refused = llm_query("ping");
	CHECK( unknown(refused.report()) );
	CHECK( !report_has_attr(refused.report(),
		tau_lang::label::timeout) );
}

// The time limit of the command bounds a request that nlang-http-timeout
// does not (here a cap of a minute): the request ends at the limit, and
// the command's limit is what it meets, not an UNKNOWN answer.
// A cap too large to count in milliseconds is no cap of its own, and the
// command's limit still stops the request.
TEST_CASE("the time limit of the command stops a request") {
	for (size_t cap : { size_t{ 60 }, std::numeric_limits<size_t>::max() }) {
		CAPTURE( cap );
		silent_endpoint ep;
		nlang_http_timeout_sec = cap;
		const size_t saved = time_limit_param;
		time_limit_param = 1;
		std::optional<limit_kind> reached;
		const auto start = std::chrono::steady_clock::now();
		{
			limits_scope command;
			try { (void) llm_query("ping"); }
			catch (const limit_reached& e) { reached = e.kind; }
		}
		const auto took = std::chrono::steady_clock::now() - start;
		time_limit_param = saved;
		REQUIRE( reached.has_value() );
		CHECK( *reached == limit_kind::time );
		CHECK( took < std::chrono::seconds(20) );
	}
}

// Control: a time limit longer than nlang-http-timeout changes nothing,
// the request ends at nlang-http-timeout with its UNKNOWN answer.
TEST_CASE("nlang-http-timeout stops a request before a later time limit") {
	silent_endpoint ep;
	const size_t saved = time_limit_param;
	time_limit_param = 60;
	{
		limits_scope command;
		auto q = llm_query("ping");
		CHECK( q.has_error() );
		CHECK( unknown(q.report()) );
		CHECK( report_has_attr(q.report(), tau_lang::label::timeout) );
		CHECK( limits_scope::reached() == limit_kind::none );
	}
	time_limit_param = saved;
}
#endif

// An atom that reads "nothing" is bottom, and the order agrees with ==.
// A split of a disjunction is a proper part: never an empty operand, never
// the whole value. The structure decides these cases; a request that is
// still needed fails at once here, which is an error, not a part.
TEST_CASE("a split of a disjunction is a proper part or an error") {
	failing_endpoint endpoint;
	using F = nlang_ba::formula;
	auto split = [](const nlang_ba::fptr& fm) {
		return nlang_splitter(nlang_ba::from_fm(fm), splitter_type::lower);
	};
	// A literal folds these when it is read; a decomposition by the oracle
	// still builds them raw, so the splitter is given the raw trees.
	const auto rain = F::mk_atom("it is raining");
	for (const auto& fm : { F::mk_or(F::mk_bot(), rain),
		F::mk_or(rain, F::mk_bot()), F::mk_or(rain, rain) })
	{
		CAPTURE( fm->to_string() );
		auto s = split(fm);
		CHECK( (s.has_error() || !is_nlang_zero(s.value())) );
		if (s.has_value())
			CHECK( s.value().to_string() != fm->to_string() );
	}
	auto two = split(*parse_nlang_grammar(
		"(it is raining) or (it is snowing)"));
	REQUIRE( two.has_value() );
	CHECK( two.value().to_string() == nlang_ba{ "it is raining" }.to_string() );
}

// Every walk over a formula and its destruction take a loop, not a call
// per nesting level: a formula nested a hundred thousand deep goes through
// each entry point without overflowing the stack, with the answers of the
// shallow forms.
TEST_CASE("a formula nested 100000 deep goes through every entry point") {
	using F = nlang_ba::formula;
	constexpr size_t deep = 100000;
	failing_endpoint ep;
	llm_clear_cache();
	const size_t requests = llm_request_count();
	// negations, conjunctions and disjunctions in turn around @p leaf
	auto chain = [](nlang_ba::fptr leaf) {
		auto f = std::move(leaf);
		for (size_t i = 0; i != deep; ++i) switch (i % 3) {
			case 0:  f = F::mk_not(std::move(f)); break;
			case 1:  f = F::mk_and(std::move(f), F::mk_atom("b")); break;
			default: f = F::mk_or(F::mk_atom("c"), std::move(f)); break;
		}
		return f;
	};
	const auto a = nlang_ba::from_fm(chain(F::mk_atom("a")));
	const auto same = nlang_ba::from_fm(chain(F::mk_atom("a")));
	const auto other = nlang_ba::from_fm(chain(F::mk_atom("z")));

	// structural equality and order: the innermost atoms decide
	CHECK( a.fm->struct_eq(*same.fm) );
	CHECK( !a.fm->struct_eq(*other.fm) );
	CHECK( a == same );
	CHECK( a != other );
	CHECK( std::is_eq(a <=> same) );
	CHECK( std::is_lt(a <=> other) );
	CHECK( std::is_gt(other <=> a) );
	CHECK( a < other );
	CHECK( a.semantically_equal(same).value() );
	const auto not_a = ~a;
	CHECK( not_a.fm->is_complement_of(*same.fm) );
	CHECK( same.fm->is_complement_of(*not_a.fm) );
	CHECK( !not_a.fm->is_complement_of(*other.fm) );
	CHECK( (a & ~same) == nlang_ba::bottom() );
	CHECK( (a | ~same) == nlang_ba::top() );

	// atoms everywhere: structure decides neither constant
	CHECK( !nlang_syntactic_is_constant(a.fm, true) );
	CHECK( !nlang_syntactic_is_constant(a.fm, false) );

	// around bottom, `(everything) and` and `(nothing) or` keep the value
	// and a negation flips it: structure decides at every level
	auto k = F::mk_bot();
	bool top = false;
	for (size_t i = 0; i != deep; ++i) switch (i % 3) {
		case 0:  k = F::mk_and(F::mk_top(), std::move(k)); break;
		case 1:  k = F::mk_not(std::move(k)); top = !top; break;
		default: k = F::mk_or(F::mk_bot(), std::move(k)); break;
	}
	const auto constant = nlang_ba::from_fm(k);
	CHECK( nlang_syntactic_is_constant(k, true) == top );
	CHECK( nlang_syntactic_is_constant(k, false) == !top );
	CHECK( is_nlang_one(constant) == top );
	CHECK( is_nlang_zero(constant) == !top );
	CHECK( nlang_is_constant(k, true).value() == top );
	CHECK( nlang_is_constant(k, false).value() == !top );
	auto n = normalize_nlang(constant);
	REQUIRE( n.has_value() );
	CHECK( n.value() == (top ? nlang_ba::top() : nlang_ba::bottom()) );
	CHECK( llm_request_count() == requests );

	// negations around an atom: the oracle is asked about the atom, once
	auto negations = F::mk_atom("a");
	for (size_t i = 0; i != deep; ++i)
		negations = F::mk_not(std::move(negations));
	CHECK( nlang_is_constant(negations, true).has_error() );
	CHECK( llm_request_count() == requests + 1 );

	// a split goes down a chain of `(nothing) or` to its first proper part
	auto split = F::mk_or(F::mk_atom("a"), F::mk_atom("b"));
	for (size_t i = 0; i != deep; ++i)
		split = F::mk_or(F::mk_bot(), std::move(split));
	auto s = nlang_splitter(nlang_ba::from_fm(split), splitter_type::lower);
	REQUIRE( s.has_value() );
	CHECK( s.value() == nlang_ba{ "a" } );

	// a deep formula shared by another handle stays whole when that
	// handle goes, and is freed with the last one
	auto shared = chain(F::mk_atom("a"));
	{
		auto holder = F::mk_not(shared);
		CHECK( holder->inner == shared );
	}
	CHECK( shared->struct_eq(*a.fm) );
	shared = nullptr;
	CHECK( a.fm->struct_eq(*same.fm) );
}

// A chain of `^` holds its left operand twice per step: the nodes stay
// linear in the length, the unfolded text doubles. Hashing, comparing and
// deciding by structure walk the nodes, not the text.
namespace {
nlang_ba nlang_xor_chain(size_t atoms) {
	nlang_ba x{ "statement 0" };
	for (size_t i = 1; i < atoms; ++i)
		x = x ^ nlang_ba{ "statement " + std::to_string(i) };
	return x;
}
}

TEST_CASE("a chain of xor is hashed, compared and decided by its nodes") {
	failing_endpoint endpoint;
	const nlang_ba one = nlang_xor_chain(40), two = nlang_xor_chain(40);
	// equal, built apart: nothing is shared between the two
	CHECK( one.fm != two.fm );
	CHECK( one == two );
	CHECK( std::is_eq(one <=> two) );
	CHECK( nlang_hash(one) == nlang_hash(two) );
	CHECK( std::hash<nlang_ba>{}(one) == std::hash<nlang_ba>{}(two) );
	CHECK( one.semantically_equal(two).value() );
	const nlang_ba other = nlang_xor_chain(39);
	CHECK( one != other );
	CHECK( std::is_neq(one <=> other) );
	CHECK( nlang_hash(one) != nlang_hash(other) );
	CHECK( !is_nlang_zero(one) );
	CHECK( !is_nlang_one(one) );
	// the structure leaves it open, and the oracle (down here) is the
	// next question: an UNKNOWN error, not a hang
	auto n = normalize_nlang(one);
	CHECK( n.has_error() );
}

// The text of a chain is the one thing that is exponential: it is the
// limits of the command that stop it, with the limit as the answer.
TEST_CASE("printing a chain of xor stops at the limits of the command") {
	const nlang_ba chain = nlang_xor_chain(40);
	const size_t saved_time = time_limit_param;
	const size_t saved_memory = memory_limit_param;
	time_limit_param = 2;
	memory_limit_param = 256;
	std::optional<limit_kind> reached;
	{
		limits_scope command;
		try { (void) chain.to_string(); }
		catch (const limit_reached& e) { reached = e.kind; }
	}
	time_limit_param = saved_time;
	memory_limit_param = saved_memory;
	REQUIRE( reached.has_value() );
	CHECK( (*reached == limit_kind::time || *reached == limit_kind::memory) );
}

// Control: a short chain keeps its text and its hash, in or out of a command.
TEST_CASE("a short xor keeps its text and the hash of its text") {
	nlang_ba a{ "a" }, b{ "b" }, c{ "c" };
	const nlang_ba x = a ^ b ^ c;
	const std::string text = x.to_string();
	CHECK( (a ^ b).to_string()
		== "((a) or (b)) and (not ((a) and (b)))" );
	CHECK( nlang_hash(x) == tau_string_hash(text) );
	const size_t saved = time_limit_param;
	time_limit_param = 60;
	{
		limits_scope command;
		CHECK( x.to_string() == text );
	}
	time_limit_param = saved;
	CHECK( x == (a ^ b ^ c) );
	CHECK( x != (a ^ c ^ b) );
}

TEST_CASE("the order of nlang values agrees with equality") {
	nlang_ba atom_nothing = nlang_ba::from_fm(
		nlang_ba::formula::mk_atom("nothing"));
	CHECK( atom_nothing == nlang_ba::bottom() );
	CHECK( std::is_eq(atom_nothing <=> nlang_ba::bottom()) );
	// an atom that prints like a compound is not that compound
	nlang_ba a{ "a" }, b{ "b" };
	nlang_ba compound = a & b;
	nlang_ba lookalike = nlang_ba::from_fm(
		nlang_ba::formula::mk_atom(compound.to_string()));
	CHECK( lookalike.to_string() == compound.to_string() );
	CHECK( lookalike != compound );
	CHECK( std::is_neq(lookalike <=> compound) );
}

// The text of a constant is what parse_nlang reads back, also when an atom
// holds parentheses or backslashes: the compound forms printed them bare, so
// the grammar did not match and the whole text became one new atom.
TEST_CASE("the printed text of a value reads back as the same value") {
	using F = nlang_ba::formula;
	auto read_back = [](const nlang_ba& v) {
		auto c = parse_nlang<TAU_PACK_BASE_BAS>("{" + v.to_string() + "}");
		REQUIRE( c.has_value() );
		return std::get<nlang_ba>(c->first);
	};
	for (const char* text : { "it is fine :)", "a (b", "f(x) > 3",
		"(a) and (b)", "back\\slash", "a\\(b", "plain" })
	{
		CAPTURE( text );
		auto atom = F::mk_atom(text);
		auto other = F::mk_atom("it rains");
		// Each tree is one the operators build: a literal is read through
		// them, so a raw tree they would fold (`(a) and (a)`) reads back
		// as the folded value.
		for (auto fm : { F::mk_not(atom), F::mk_and(atom, other),
			F::mk_or(other, atom), F::mk_not(F::mk_and(atom, other)) })
		{
			auto v = nlang_ba::from_fm(fm);
			CAPTURE( v.to_string() );
			CHECK( read_back(v) == v );
		}
	}
	// a value that is one atom keeps its text, parentheses included, and
	// the oracle is given the text as it is
	nlang_ba fine{ "it is fine :)" };
	CHECK( fine.to_string() == "it is fine :)" );
	CHECK( read_back(fine) == fine );
	nlang_ba negated = nlang_ba::from_fm(F::mk_not(fine.fm));
	CHECK( negated.to_string() == "not (it is fine :\\))" );
	CHECK( negated.to_string(false) == "not (it is fine :))" );
	// control: a text without parentheses prints as before
	nlang_ba rains{ "it rains" };
	CHECK( nlang_ba::from_fm(F::mk_not(rains.fm)).to_string()
		== "not (it rains)" );
	CHECK( nlang_ba::from_fm(F::mk_and(rains.fm, fine.fm)).to_string()
		== "(it rains) and (it is fine :\\))" );
}

}
