// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "tau_pack.h"
#include "test_tau_helpers.h"
#include "boolean_algebras/qlt/parser/qlt_parser.generated.h"
#include "test_grammar_helpers.h"

using namespace idni::tau_lang;
using namespace qlt_parser_data;

TEST_SUITE("qlt grammar parsing") {

// ===========================================================================
// Top-level constants
// ===========================================================================

TEST_CASE_TEMPLATE_INVOKE(grammar_constants, qlt_parser);

// ===========================================================================
// Singleton notation (bare rational or identifier -> [r, r])
// ===========================================================================

TEST_CASE("qlt: parse singleton integer '0'") { CHECK(grammar_parses<qlt_parser>("0")); }

TEST_CASE("qlt: parse singleton integer '5'") { CHECK(grammar_parses<qlt_parser>("5")); }

TEST_CASE("qlt: parse singleton negative integer '-3'") { CHECK(grammar_parses<qlt_parser>("-3")); }

TEST_CASE("qlt: parse singleton fraction '1/3'") { CHECK(grammar_parses<qlt_parser>("1/3")); }

TEST_CASE("qlt: parse singleton decimal '0.5'") { CHECK(grammar_parses<qlt_parser>("0.5")); }

TEST_CASE("qlt: parse singleton identifier 'a'") { CHECK(grammar_parses<qlt_parser>("a")); }

TEST_CASE("qlt: parse singleton identifier 'x_1'") { CHECK(grammar_parses<qlt_parser>("x_1")); }

TEST_CASE("qlt: parse singleton identifier 'foo'") { CHECK(grammar_parses<qlt_parser>("foo")); }

// ===========================================================================
// Closed-closed intervals [a, b]
// ===========================================================================

TEST_CASE("qlt: parse closed-closed interval [0, 1]") { CHECK(grammar_parses<qlt_parser>("[0, 1]")); }

TEST_CASE("qlt: parse closed-closed singleton [3, 3]") { CHECK(grammar_parses<qlt_parser>("[3, 3]")); }

TEST_CASE("qlt: parse closed-closed interval with fractions [1/3, 2/3]") { CHECK(grammar_parses<qlt_parser>("[1/3, 2/3]")); }

TEST_CASE("qlt: parse closed-closed interval with decimals [0.1, 0.9]") { CHECK(grammar_parses<qlt_parser>("[0.1, 0.9]")); }

TEST_CASE("qlt: parse closed-closed interval with negatives [-2, -1]") { CHECK(grammar_parses<qlt_parser>("[-2, -1]")); }

// ===========================================================================
// Closed-open intervals [a, b)
// ===========================================================================

TEST_CASE("qlt: parse closed-open interval [0, 1)") { CHECK(grammar_parses<qlt_parser>("[0, 1)")); }

TEST_CASE("qlt: parse closed-open interval [1, 2)") { CHECK(grammar_parses<qlt_parser>("[1, 2)")); }

TEST_CASE("qlt: parse closed-open interval with fraction [1/4, 3/4)") { CHECK(grammar_parses<qlt_parser>("[1/4, 3/4)")); }

TEST_CASE("qlt: parse closed-open interval with decimal [0.25, 0.75)") { CHECK(grammar_parses<qlt_parser>("[0.25, 0.75)")); }

// ===========================================================================
// Open-closed intervals (a, b]
// ===========================================================================

TEST_CASE("qlt: parse open-closed interval (0, 1]") { CHECK(grammar_parses<qlt_parser>("(0, 1]")); }

TEST_CASE("qlt: parse open-closed interval (-1, 0]") { CHECK(grammar_parses<qlt_parser>("(-1, 0]")); }

TEST_CASE("qlt: parse open-closed interval with fraction (1/4, 3/4]") { CHECK(grammar_parses<qlt_parser>("(1/4, 3/4]")); }

// ===========================================================================
// Open-open intervals (a, b)
// ===========================================================================

TEST_CASE("qlt: parse open-open interval (0, 1)") { CHECK(grammar_parses<qlt_parser>("(0, 1)")); }

TEST_CASE("qlt: parse open-open interval (-1, 1)") { CHECK(grammar_parses<qlt_parser>("(-1, 1)")); }

TEST_CASE("qlt: parse open-open interval with fraction (1/3, 2/3)") { CHECK(grammar_parses<qlt_parser>("(1/3, 2/3)")); }

// ===========================================================================
// Intervals with infinity endpoints
// ===========================================================================

TEST_CASE("qlt: parse (-inf, 0)") { CHECK(grammar_parses<qlt_parser>("(-inf, 0)")); }

TEST_CASE("qlt: parse (0, +inf)") { CHECK(grammar_parses<qlt_parser>("(0, +inf)")); }

TEST_CASE("qlt: parse (-inf, +inf)") { CHECK(grammar_parses<qlt_parser>("(-inf, +inf)")); }

TEST_CASE("qlt: parse [-inf, 0)") { CHECK(grammar_parses<qlt_parser>("[-inf, 0)")); }

TEST_CASE("qlt: parse (0, inf)") { CHECK(grammar_parses<qlt_parser>("(0, inf)")); }

// ===========================================================================
// Intervals with symbolic (named constant) endpoints
// ===========================================================================

TEST_CASE("qlt: parse interval with symbolic endpoint [a, b)") { CHECK(grammar_parses<qlt_parser>("[a, b)")); }

TEST_CASE("qlt: parse closed-closed symbolic singleton [c, c]") { CHECK(grammar_parses<qlt_parser>("[c, c]")); }

TEST_CASE("qlt: parse open interval with named constants (lo, hi)") { CHECK(grammar_parses<qlt_parser>("(lo, hi)")); }

// ===========================================================================
// Union of intervals
// ===========================================================================

TEST_CASE("qlt: parse union [0, 1) | [2, 3)") { CHECK(grammar_parses<qlt_parser>("[0, 1) | [2, 3)")); }

TEST_CASE("qlt: parse union (-1, 0) | (1, 2)") { CHECK(grammar_parses<qlt_parser>("(-1, 0) | (1, 2)")); }

TEST_CASE("qlt: parse union of mixed bracket types [0, 1) | (2, 3]") { CHECK(grammar_parses<qlt_parser>("[0, 1) | (2, 3]")); }

TEST_CASE("qlt: parse union of three intervals") { CHECK(grammar_parses<qlt_parser>("[0, 1) | [2, 3) | [4, 5)")); }

TEST_CASE("qlt: parse union with fractional intervals [1/4, 1/2) | [3/4, 1)") { CHECK(grammar_parses<qlt_parser>("[1/4, 1/2) | [3/4, 1)")); }

// ===========================================================================
// Whitespace handling
// ===========================================================================

TEST_CASE("qlt: parse with leading/trailing whitespace") { CHECK(grammar_parses<qlt_parser>("  [0, 1)  ")); }

TEST_CASE("qlt: parse interval with internal whitespace [ 0 , 1 )") { CHECK(grammar_parses<qlt_parser>("[ 0 , 1 )")); }

TEST_CASE("qlt: parse union with extra whitespace around |") { CHECK(grammar_parses<qlt_parser>("[0, 1)  |  [2, 3)")); }

TEST_CASE("qlt: parse top with surrounding whitespace") { CHECK(grammar_parses<qlt_parser>("  top  ")); }

// ===========================================================================
// Integration with parse_qlt dispatcher: a qlt value is one rational or one
// name. The grammar still reads the set forms of the earlier language, and
// the evaluator refuses them with a hint to qint.
// ===========================================================================

// The parse of @p src as a qlt constant is refused with the qint hint.
static bool refused_as_a_set(const std::string& src) {
	auto r = parse_qlt<TAU_PACK_BASE_BAS>(src);
	if (r.has_value()) return false;
	for (auto& n : r.report().nodes())
		if (r.report().str(n.key).find("A qlt constant holds one rational")
			!= std::string::npos) return true;
	return false;
}

TEST_CASE("qlt: dispatcher refuses top, bot and bottom") {
	CHECK(refused_as_a_set("{top}"));
	CHECK(refused_as_a_set("{bot}"));
	CHECK(refused_as_a_set("{bottom}"));
}

// top, bot and bottom are elements of a Boolean algebra, and qlt is not one:
// the refusal says so and advises no form that is refused itself (it advised
// comparing the point with the ends, and `{[top,top]}` writing `{top}:qlt`).
TEST_CASE("qlt: top, bot and bottom are refused as qlt is no Boolean algebra") {
	for (std::string src : { "{top}", "{bot}", "{bottom}", "{[top, top]}",
		"{[bot, bot]}", "{[0, top)}", "{(bottom, 1]}", "{top | 1/0}",
		"{1/2 | bot}", "{(0, 1) | bottom}" })
	{
		CAPTURE(src);
		auto r = parse_qlt<TAU_PACK_BASE_BAS>(src);
		REQUIRE_FALSE(r.has_value());
		std::string said;
		for (auto& n : r.report().nodes())
			said += std::string(r.report().str(n.key)) + "\n";
		CHECK(said.find("The type qlt is not a Boolean algebra, so it "
			"has no top and no bottom") != std::string::npos);
		CHECK(said.find("Use qint for sets of rationals")
			!= std::string::npos);
		CHECK(said.find("compare the point") == std::string::npos);
		CHECK(said.find("write the point") == std::string::npos);
	}
}

// An infinite end or part, and the name minf that is kept for an infinity:
// refused, and no comparison with the ends is advised (a comparison with
// `{inf}:qlt` is refused itself); `{minf}` was a named point.
TEST_CASE("qlt: an infinity or minf advises no comparison") {
	for (std::string src : { "{[inf, inf]}", "{[-inf, -inf]}", "{[0, +inf)}",
		"{(0, inf) | 5}", "{[minf, minf]}", "{[minf, 0)}", "{minf}",
		"{infinity}", "{+infinity}", "{-infinity}",
		"{[infinity, infinity]}", "{[0, infinity)}",
		"{(-infinity, 0)}" })
	{
		CAPTURE(src);
		auto r = parse_qlt<TAU_PACK_BASE_BAS>(src);
		REQUIRE_FALSE(r.has_value());
		std::string said;
		for (auto& n : r.report().nodes())
			said += std::string(r.report().str(n.key)) + "\n";
		CHECK(said.find("compare the point") == std::string::npos);
		CHECK(said.find("write the point") == std::string::npos);
	}
}

TEST_CASE("qlt: dispatcher refuses every interval") {
	for (std::string src : { "{[0, 1)}", "{(0, 1]}", "{[0, 1]}", "{(0, 1)}",
		"{[3, 3]}", "{[c, c]}", "{[a, b]}", "{(-inf, +inf)}", "{[-inf, 0]}",
		"[0, 1)", "{[1/3, 2/3)}", "{[0.1, 0.9)}", "{[+5, +13/2]}" })
	{
		CAPTURE(src);
		CHECK(refused_as_a_set(src));
	}
}

TEST_CASE("qlt: dispatcher refuses every union, also one of points") {
	for (std::string src : { "{[0, 1) | [2, 3)}", "{1 | 2}", "{c | (1, 2)}",
		"{0 | (1, 2)}", "{top | 1/0}", "{bot | (1, 2)}" })
	{
		CAPTURE(src);
		CHECK(refused_as_a_set(src));
	}
}

TEST_CASE("qlt: dispatcher parse_qlt singleton integer") {
	auto result = parse_qlt<TAU_PACK_BASE_BAS>("{3}");
	REQUIRE(result.has_value());
	auto val = std::get<qlt>(result->first);
	auto p = qlt_point_of(val);
	REQUIRE(p.has_value());
	CHECK(*p == qlt_rational(3, 1));
}

TEST_CASE("qlt: dispatcher parse_qlt singleton fraction") {
	auto result = parse_qlt<TAU_PACK_BASE_BAS>("{1/3}");
	REQUIRE(result.has_value());
	auto p = qlt_point_of(std::get<qlt>(result->first));
	REQUIRE(p.has_value());
	CHECK(*p == qlt_rational(1, 3));
}

TEST_CASE("qlt: dispatcher parse_qlt singleton identifier") {
	auto result = parse_qlt<TAU_PACK_BASE_BAS>("{myconst}");
	REQUIRE(result.has_value());
	auto val = std::get<qlt>(result->first);
	CHECK(val.pieces.size() == 1);
	CHECK(val.pieces[0].lo.val.is_sym());
	CHECK(val.pieces[0].lo.val.sym == "myconst");
	CHECK(val.pieces[0].lo == val.pieces[0].hi);
}

TEST_CASE("qlt: a point may carry a leading +") {
	auto plus = parse_qlt<TAU_PACK_BASE_BAS>("{+5}");
	auto bare = parse_qlt<TAU_PACK_BASE_BAS>("{5}");
	REQUIRE(plus.has_value());
	REQUIRE(bare.has_value());
	CHECK(std::get<qlt>(plus->first) == std::get<qlt>(bare->first));
	CHECK_FALSE(parse_qlt<TAU_PACK_BASE_BAS>("{+-5}").has_value());
}

// ===========================================================================
// Error cases
// ===========================================================================

TEST_CASE("qlt: reject bare +inf as singleton") {
	auto result = parse_qlt<TAU_PACK_BASE_BAS>("{+inf}");
	CHECK_FALSE(result.has_value());
}

TEST_CASE("qlt: reject bare -inf as singleton") {
	auto result = parse_qlt<TAU_PACK_BASE_BAS>("{-inf}");
	CHECK_FALSE(result.has_value());
}

// A literal that parses but has no value carries the reason as an error.
TEST_CASE("qlt: an invalid literal is an error of qlt_eval_parse_tree") {
	for (std::string src : { "[1, 0)", "(3, 3)", "+inf", "1/0",
		"[0, 1] | [1, 0)", "[0, 1/0]", "[0, 1]", "top", "bot" })
	{
		CAPTURE(src);
		auto parsed = qlt_parser::instance().parse(src.c_str(), src.size());
		REQUIRE(parsed.found);
		auto t = qlt_parser::tree::traverser(parsed.get_shaped_tree2())
			| qlt_parser::qlt;
		REQUIRE(t.has_value());
		auto r = qlt_eval_parse_tree(t);
		CHECK_FALSE(r.has_value());
		CHECK(r.has_error());
	}
}

// The descriptor's splitter_one is the point 1/2, not any singleton.
// Control: it was 1/2 before round 4 as well (the free qlt_splitter_one()
// was the set, see "splitter_one is the point 1/2" in test_qlt.cpp).
TEST_CASE("qlt: control: the descriptor's splitter_one is the point 1/2") {
	tref s = ba_descriptor<qlt, node_t>::splitter_one(qlt_type<node_t>());
	REQUIRE(s != nullptr);
	const auto& t = tau::get(s);
	REQUIRE(t.has_child());
	REQUIRE(t[0].is_ba_constant());
	auto v = t[0].get_ba_constant();
	REQUIRE(std::holds_alternative<qlt>(v));
	auto p = qlt_point_of(std::get<qlt>(v));
	REQUIRE(p.has_value());
	CHECK(*p == qlt_rational(1, 2));
}

// The pool interns a constant only under a type that holds it, in every
// build: a set is no qlt value, and a qint interval's pool id given the
// type qlt is refused instead of read as a qlt constant.
TEST_CASE("qlt: the pool refuses a set and a qint interval retagged as qlt") {
	const size_t qlt_id = ba_types<node_t>::id(qlt_type<node_t>());
	const qlt_endpoint zero{ qlt_rational(0, 1), qlt_bound::OPEN };
	const qlt_endpoint one{ qlt_rational(1, 1), qlt_bound::OPEN };
	const qlt open_unit{ { { zero, one } } };
	CHECK(tau::get_ba_constant(node_t::constant(open_unit), qlt_id)
		== nullptr);
	auto interval = tau::get_ba_constant(std::string("[0,1)"),
		qint_type<node_t>());
	REQUIRE(interval.has_value());
	const size_t cid = tau::get(interval.value()).get_ba_constant_id();
	auto retagged = tau::get_ba_constant(cid, qlt_id);
	CHECK(!retagged.has_value());
	if (retagged.has_value())
		MESSAGE("retagged: " << tau::get(retagged.value()).to_str());
	// the same id keeps its own type, and a point is a qlt value
	CHECK(tau::get_ba_constant(cid,
		ba_types<node_t>::id(qint_type<node_t>())).has_value());
	CHECK(tau::get_ba_constant(node_t::constant(qlt_splitter_one()),
		qlt_id) != nullptr);
}

// The bf wrapping of a constant its type refuses is no node: it was a bf
// with a null child, which the type propagation of tree::get dereferenced.
// Control: a point is wrapped as a bf whose child is the pool's node.
TEST_CASE("qlt: the bf wrapping of a refused constant is no node") {
	const size_t qlt_id = ba_types<node_t>::id(qlt_type<node_t>());
	const qlt_endpoint zero{ qlt_rational(0, 1), qlt_bound::OPEN };
	const qlt_endpoint one{ qlt_rational(1, 1), qlt_bound::OPEN };
	const qlt open_unit{ { { zero, one } } };
	tref wrapped = tau::build_bf_ba_constant(
		node_t::constant(open_unit), qlt_id);
	CHECK_MESSAGE(wrapped == nullptr,
		"wrapped: " << (wrapped ? tau::get(wrapped).to_str()
					: std::string("no node")));
	const node_t::constant half(qlt_splitter_one());
	tref pt = tau::get_ba_constant(half, qlt_id);
	REQUIRE(pt != nullptr);
	tref bf = tau::build_bf_ba_constant(half, qlt_id);
	REQUIRE(bf != nullptr);
	CHECK(tau::get(bf).is(tau::bf));
	CHECK(tau::get(bf)[0].get() == pt);
}

// A node is a pair (pool id, type) and the tree API takes any pair: the pool
// id of the qint interval [0,1) under the type qlt was a node that printed
// as a qlt set, and a point's id under qint a qint constant no interval
// stands for. The tree makes no such node, in every build, through get,
// get_raw or a retyped copy of a node; an id keeps its own type.
TEST_CASE("qlt: the tree makes no constant node of an id under a type that does not hold it") {
	const size_t qlt_id = ba_types<node_t>::id(qlt_type<node_t>());
	const size_t qint_id = ba_types<node_t>::id(qint_type<node_t>());
	auto interval = tau::get_ba_constant(std::string("[0,1)"),
		qint_type<node_t>());
	REQUIRE(interval.has_value());
	const size_t cid = tau::get(interval.value()).get_ba_constant_id();
	auto shows = [](tref n) {
		return n ? tau::get(n).to_str() : std::string("no node");
	};
	tref by_get = tau::get(node_t::ba_constant(cid, qlt_id));
	CHECK_MESSAGE(by_get == nullptr, "get: " << shows(by_get));
	tref by_raw = tau::get_raw(node_t::ba_constant(cid, qlt_id),
		nullptr, 0);
	CHECK_MESSAGE(by_raw == nullptr, "get_raw: " << shows(by_raw));
	tref by_retype = tau::get(
		tau::get(interval.value()).value.ba_retype(qlt_id));
	CHECK_MESSAGE(by_retype == nullptr, "retyped: " << shows(by_retype));
	// the other direction: a point is a value of qlt alone
	tref half = tau::get_ba_constant(
		node_t::constant(qlt_splitter_one()), qlt_id);
	REQUIRE(half != nullptr);
	const size_t pid = tau::get(half).get_ba_constant_id();
	tref as_qint = tau::get(node_t::ba_constant(pid, qint_id));
	CHECK_MESSAGE(as_qint == nullptr, "a point as qint: " << shows(as_qint));
	// each id under its own type is the node the pool gave
	CHECK(tau::get(node_t::ba_constant(cid, qint_id)) == interval.value());
	CHECK(tau::get(node_t::ba_constant(pid, qlt_id)) == half);
}

// The evaluator reads an untyped 1 as the rational 1, so it is a cell end
// of the elimination: `{c} < 1` depends on c. With the untyped 1 missed,
// every naming put c at 0 and the comparison folded to T.
TEST_CASE("qlt: a name below an untyped 1 stays open") {
	qlt_rational name;
	REQUIRE(qlt_rational::parse("c", name));
	const qlt_endpoint c{ name, qlt_bound::CLOSED };
	tref ct = tau::get(tau::bf, tau::get_ba_constant(
		node_t::constant(qlt{ { { c, c } } }),
		ba_types<node_t>::id(qlt_type<node_t>())));
	tref lt = tau::build_bf_lt(ct, tau::_1(0));
	REQUIRE(lt != nullptr);
	CAPTURE(tau::get(lt).to_str());
	CHECK_FALSE(tau::get(lt).equals_T());
	CHECK_FALSE(tau::get(lt).equals_F());
	tref gt = tau::build_bf_lt(tau::_1(0), ct);
	REQUIRE(gt != nullptr);
	CAPTURE(tau::get(gt).to_str());
	CHECK_FALSE(tau::get(gt).equals_T());
	CHECK_FALSE(tau::get(gt).equals_F());
}

// The data game's witness of an empty gap is no point: (2, 0) holds none
// (it gave the midpoint 1). A gap that holds points gives one inside it.
TEST_CASE("qlt: no witness in an empty gap") {
	using desc = ba_descriptor<qlt, node_t>;
	const size_t q = ba_types<node_t>::id(qlt_type<node_t>());
	auto point = [&](long long v) {
		return tau::get(tau::bf, tau::get_ba_constant(
			node_t::constant(qlt{ { { { qlt_rational(v, 1),
				qlt_bound::CLOSED }, { qlt_rational(v, 1),
				qlt_bound::CLOSED } } } }), q));
	};
	tref two = point(2), zero = point(0);
	tref w = desc::dense_order_between(q, two, zero);
	CHECK(w == nullptr);
	if (w) MESSAGE("witness of (2, 0): " << tau::get(w).to_str());
	tref inside = desc::dense_order_between(q, zero, two);
	REQUIRE(inside != nullptr);
	CHECK(desc::dense_order_compare(q, zero, inside) == -1);
	CHECK(desc::dense_order_compare(q, inside, two) == -1);
}

// A value in use that names an unknown point cannot be told apart from a
// pick: no pick (0 was picked, though c may be 0).
TEST_CASE("qlt: a pick refuses an unresolved exclusion") {
	qlt_rational c;
	REQUIRE(qlt_rational::parse("c", c));
	REQUIRE(c.is_sym());
	auto picked = qlt_pick_point(std::nullopt, std::nullopt, { c });
	CHECK_FALSE(picked.has_value());
	if (picked) MESSAGE("picked: " << picked->to_string());
	CHECK_FALSE(qlt_pick_point(qlt_rational(0, 1), qlt_rational(1, 1),
		{ c }).has_value());
	// known values in use are skipped
	auto free = qlt_pick_point(std::nullopt, std::nullopt,
		{ qlt_rational(0, 1) });
	REQUIRE(free.has_value());
	CHECK(*free != qlt_rational(0, 1));
}

// A point term of qlt is recognised explicitly: a variable, the typed 0 and
// 1 (the rationals, which were rejected), and a constant that is a value of
// qlt. An inexact singleton is no value, and the pool does not take it.
TEST_CASE("qlt: point terms are recognised explicitly") {
	const size_t q = ba_types<node_t>::id(qlt_type<node_t>());
	CHECK(is_point_term<node_t>(q, build_bf_t_type<node_t>(q)));
	CHECK(is_point_term<node_t>(q, build_bf_f_type<node_t>(q)));
	const qlt_endpoint two{ qlt_rational(2, 1), qlt_bound::CLOSED };
	tref pt = tau::get_ba_constant(node_t::constant(qlt{ { { two, two } } }),
		q);
	REQUIRE(pt != nullptr);
	CHECK(is_point_term<node_t>(q, tau::get(tau::bf, pt)));
	qlt inexact{ { { two, two } } };
	inexact.inexact = true;
	CHECK(tau::get_ba_constant(node_t::constant(inexact), q) == nullptr);
}

TEST_CASE("qlt: reject malformed interval (missing closing bracket)") { CHECK_FALSE(grammar_parses<qlt_parser>("[0, 1")); }

TEST_CASE("qlt: reject malformed interval (missing comma)") { CHECK_FALSE(grammar_parses<qlt_parser>("[0 1)")); }

TEST_CASE("qlt: reject empty string") {
	auto result = parse_qlt<TAU_PACK_BASE_BAS>("{}");
	CHECK_FALSE(result.has_value());
}

} // TEST_SUITE
