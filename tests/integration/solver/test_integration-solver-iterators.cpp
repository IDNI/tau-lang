// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_sbf_ba_helpers.h"
#ifdef DEBUG // in release it is included with tau.h
#	include "solver.h"
#endif
#include "test_integration-solver_helper.h"
#include "atomless_decode.h"
#include "boolean_algebras/ba_descriptor_named.h"
#include "boolean_algebras/ba_literal_parse.h"

// var_free_holds decides a variable-free equation; the full-LTL refusal of
// solve() used to be a DEBUG-only assertion and is a runtime error now.
TEST_SUITE("solver guards") {
	TEST_CASE("var_free_holds on constant equations") {
		tref t = get_nso_rr<node_t>(tau::get("1 = 1.").value_or(nullptr)).value().main->get();
		tref f = get_nso_rr<node_t>(tau::get("1 = 0.").value_or(nullptr)).value().main->get();
		CHECK( var_free_holds<node_t>(t).value() );
		CHECK_FALSE( var_free_holds<node_t>(f).value() );
	}
	TEST_CASE("solve refuses a formula with a full-LTL operator") {
		tref fm = get_nso_rr<node_t>(
			tau::get("(x = 1) U (y = 0).").value_or(nullptr)).value().main->get();
		REQUIRE( fm != nullptr );
		auto r = solve<node_t>(fm, solver_options{});
		CHECK_FALSE( r.has_value() );
	}
}

TEST_CASE("a proper splitter can refine a coefficient into three witnesses") {
	auto rows = build_inequality_system({
		"{a}:sbf & x & y != 0.", "{a}:sbf & x' != 0.", "{a}:sbf & x & y' != 0." });
	REQUIRE(rows.has_value());
	REQUIRE(rows->size() == 3);
	solver_options options{ .type_id = sbf_type_id<node_t>() };
	auto s = solve_inequality_system<node_t>(*rows, options);
	REQUIRE(s.has_value());
	REQUIRE(s.value().has_value());
	tref all = tau::build_wff_and(trefs(rows->begin(), rows->end()));
	REQUIRE(get_free_vars<node_t>(rewriter::replace<node_t>(all, *s.value())).empty());
	CHECK(check_solution<node_t>(all, *s.value()));
}

TEST_SUITE("find_solution and solve_system edges") {

	static tref eq_of(const char* src) {
		return get_nso_rr<node_t>(tau::get(src).value_or(nullptr)).value().main->get();
	}

	TEST_CASE("find_solution of a disequality has no solution") {
		auto s = find_solution<node_t>(eq_of("x : sbf != 0."));
		REQUIRE( s.has_value() );
		CHECK( !s.value().has_value() );
	}

	TEST_CASE("find_solution of a variable-free equation has no solution") {
		tref eq;
		{
			use_hooks_guard<node_t> hooks_off(false);
			eq = tau::get(tau::wff, tau::get(tau::bf_eq, {
				tau::_1(sbf_type_id<node_t>()),
				tau::_0(sbf_type_id<node_t>()) }));
		}
		REQUIRE( tau::get(eq).child_is(tau::bf_eq) );
		auto s = find_solution<node_t>(eq);
		REQUIRE( s.has_value() );
		CHECK( !s.value().has_value() );
	}

	static solver_options sbf_options() {
		return { .mode = solver_mode::general,
			.type_id = sbf_type_id<node_t>() };
	}

	TEST_CASE("solve_system without an equality solves the inequalities") {
		equation_system<node_t> system;
		tref neq = eq_of("x : sbf != 0.");
		system.second.insert(neq);
		auto s = solve_system<node_t>(system, sbf_options());
		REQUIRE( s.has_value() );
		REQUIRE( s.value().has_value() );
		CHECK( check_solution<node_t>(neq, s.value().value()) );
	}

	TEST_CASE("an unrebuilt false inequality rules out both extreme seeds") {
		tref contradiction;
		{
			use_hooks_guard<node_t> hooks_off(false);
			tref zero = tau::_0(sbf_type_id<node_t>());
			contradiction = tau::build_bf_neq(zero, zero);
		}
		REQUIRE(tau::get(contradiction).child_is(tau::bf_neq));
		for (auto mode : { solver_mode::minimum, solver_mode::maximum }) {
			equation_system<node_t> system;
			system.second.insert(contradiction);
			system.second.insert(eq_of(mode == solver_mode::minimum
				? "x : sbf != 1." : "x : sbf != 0."));
			auto options = sbf_options();
			options.mode = mode;
			auto s = solve_system<node_t>(system, options);
			REQUIRE(s.has_value());
			CHECK_FALSE(s.value().has_value());
		}
	}

	TEST_CASE("solve_system without inequalities solves the equality") {
		equation_system<node_t> system;
		tref eq = eq_of("x : sbf = 0.");
		system.first = eq;
		auto s = solve_system<node_t>(system, sbf_options());
		REQUIRE( s.has_value() );
		REQUIRE( s.value().has_value() );
		CHECK( check_solution<node_t>(eq, s.value().value()) );
	}

	TEST_CASE("solve_system: an inequality the equality makes false") {
		// x = 0 leaves x != 0 no room
		equation_system<node_t> system;
		system.first = eq_of("x : sbf = 0.");
		system.second.insert(eq_of("x : sbf != 0."));
		auto s = solve_system<node_t>(system, sbf_options());
		REQUIRE( s.has_value() );
		CHECK( !s.value().has_value() );
	}
}

TEST_CASE("a term with a variable is no constant") {
	const auto ty = sbf_type_id<node_t>();
	tref term = tau::build_bf_variable("x", ty);
	auto s = closed_value<node_t>(term);
	CHECK(s.has_error());
	CHECK_FALSE(s.has_value());
}

TEST_CASE("the atomless splitter ladder declines a nonconstant coefficient") {
	const auto ty = sbf_type_id<node_t>();
	tref term = tau::build_bf_variable("x", ty);
	solver_options options{ .type_id = ty };
	SUBCASE("coefficient") {
		auto s = atomless_coefficient_splitter<node_t>(term, options);
		REQUIRE(s.has_value());
		CHECK(s.value() == nullptr);
	}
	SUBCASE("bad") {
		auto s = atomless_bad_splitter<node_t>(term);
		REQUIRE(s.has_value());
		CHECK(s.value() == nullptr);
	}
}

TEST_SUITE("atomless_choose_value_ledger declines") {

	static tref sbf_one() {
		using node = tau_lang::node<bv, sbf_ba>;
		using tau = tree<node>;
		return tau::get(tau::bf, tau::get_ba_constant(typename tau::constant(sbf_splitter_one()), sbf_type<node>()));
	}

	static tref reduced(tref t) {
		return bf_reduce_canonical<node_t>()(t).value();
	}

	// The bf node of the constant {a}:sbf, in canonical form.
	static tref constant_a() {
		tref eq = get_nso_rr<node_t>(tau::get("x : sbf = {a}:sbf.")
			.value_or(nullptr)).value().main->get();
		tref c = tau::get(eq).find_top(is_child<node_t, tau::ba_constant>);
		REQUIRE( c != nullptr );
		return reduced(c);
	}

	static solver_options ledger_options(fresh_element_ledger& ledger) {
		return { .splitter_one = sbf_one(), .mode = solver_mode::general,
			.type_id = sbf_type_id<node_t>(), .ledger = &ledger };
	}

	TEST_CASE("a row whose cofactors are not complements") {
		fresh_element_ledger ledger;
		const size_t sbf = sbf_type_id<node_t>();
		std::vector<std::pair<tref, tref>> cofactors{
			{ tau::_0(sbf), constant_a() } };
		auto x = atomless_choose_value_ledger<node_t>(cofactors, sbf,
			ledger_options(ledger));
		REQUIRE( x.has_value() );
		CHECK( !x.value().has_value() );
	}

	// Not a decline: no size bounds the region, so it gives a value, and
	// the value is not {a}.
	TEST_CASE("the region gives a value") {
		fresh_element_ledger ledger;
		const size_t sbf = sbf_type_id<node_t>();
		tref a = constant_a();
		tref na = reduced((~tau::get(a)).get());
		std::vector<std::pair<tref, tref>> cofactors{ { a, na } };
		auto x = atomless_choose_value_ledger<node_t>(cofactors, sbf,
			ledger_options(ledger));
		REQUIRE( x.has_value() );
		REQUIRE( x.value().has_value() );
		tref v = x.value().value();
		tref differs = reduced(((tau::get(v) & tau::get(na))
			| (~tau::get(v) & tau::get(a))).get());
		CHECK_FALSE( tau::get(differs).equals_0() );
	}

	TEST_CASE("exclusions that leave no fresh region") {
		fresh_element_ledger ledger;
		const size_t sbf = sbf_type_id<node_t>();
		tref a = constant_a();
		tref na = reduced((~tau::get(a)).get());
		tref nna = reduced((~tau::get(na)).get());
		std::vector<std::pair<tref, tref>> cofactors{ { a, na }, { na, nna } };
		auto x = atomless_choose_value_ledger<node_t>(cofactors, sbf,
			ledger_options(ledger));
		REQUIRE( x.has_value() );
		CHECK( !x.value().has_value() );
	}
}

// A finite Boolean algebra built from src/boolean_algebras/_template: the
// four subsets of {a, b}. Its `<` hook keeps comparisons it cannot fold, but
// quad has no solver for that order.
namespace idni::tau_lang {

/// @brief A subset of {a, b}: bit 0 is a, bit 1 is b.
struct quad {
	static constexpr const char* names[] = { "0", "a", "b", "1" };
	unsigned v = 0;
	// Copies made of a quad, so that a test can tell whether the constant
	// pool copies the values it holds; moves are not counted.
	static inline size_t copies = 0;
	quad() = default;
	explicit quad(unsigned value) : v(value) {}
	quad(const quad& other) : v(other.v) { ++copies; }
	quad(quad&&) = default;
	quad& operator=(const quad&) = default;
	quad& operator=(quad&&) = default;

	auto operator<=>(const quad&) const = default;
	// declaring operator==(bool) below would otherwise suppress this
	bool operator==(const quad&) const = default;
	bool operator==(bool b) const { return v == (b ? 3u : 0u); }

	quad operator~() const { return quad{ ~v & 3u }; }
	quad operator&(const quad& o) const { return quad{ v & o.v }; }
	quad operator|(const quad& o) const { return quad{ v | o.v }; }
	quad operator^(const quad& o) const { return quad{ v ^ o.v }; }
	quad operator+(const quad& o) const { return *this ^ o; }
};

inline std::ostream& operator<<(std::ostream& os, const quad& x) {
	return os << quad::names[x.v & 3u];
}

} // namespace idni::tau_lang

template<>
struct std::hash<idni::tau_lang::quad> {
	size_t operator()(const idni::tau_lang::quad& x) const noexcept {
		return x.v;
	}
};

namespace idni::tau_lang {

template <typename... PackBAs>
struct ba_descriptor<quad, node<PackBAs...>>
	: ba_descriptor_named<ba_descriptor<quad, node<PackBAs...>>,
		quad, node<PackBAs...>>
{
	using node_t = node<PackBAs...>;
	using named = ba_descriptor_named<ba_descriptor, quad, node_t>;
	using named::bf_constant;

	static constexpr const char* type_name = "quad";
	static constexpr int default_type_priority = 50;
	static constexpr bool atomless = false;
	static constexpr bool non_aba_omcat = false;

	static bool is_syntactic_one(const quad& x) { return x == true; }
	static bool is_syntactic_zero(const quad& x) { return x == false; }
	static result<bool> is_one(const quad& x) {
		return result<bool>{ x == true };
	}
	static result<bool> is_zero(const quad& x) {
		return result<bool>{ x == false };
	}
	static std::string literal_one(tref) { return "1"; }
	static std::string literal_zero(tref) { return "0"; }
	static result<quad> normalize(const quad& x) { return result<quad>{ x }; }
	// Its elimination row is the finite one: two atoms, a of weight 1 and
	// b of weight 2, so its values are the integers 0 .. 3.
	static size_t modular_width(size_t) { return 2; }
	// The two binary digits of the quad constant c, a bf or its child, b
	// first; nullopt for anything else.
	static std::optional<std::string> modular_bits(size_t, tref c) {
		using tau = tree<node_t>;
		const tau& t = tau::get(c);
		const tau& x = t.is(tau::bf) && t.has_child() ? t[0] : t;
		if (x.is(tau::bf_t)) return "11";
		if (x.is(tau::bf_f)) return "00";
		if (!x.is_ba_constant()) return std::nullopt;
		const auto k = x.get_ba_constant();
		const quad* q = std::get_if<quad>(&k);
		if (q == nullptr) return std::nullopt;
		return std::string{ (q->v & 2u) ? '1' : '0', (q->v & 1u) ? '1' : '0' };
	}
	// The quad constant of the two binary digits bits; nullptr when they
	// are not two binary digits.
	static tref modular_constant(size_t, std::string_view bits) {
		if (bits.size() != 2) return nullptr;
		for (char d : bits) if (d != '0' && d != '1') return nullptr;
		return bf_constant(quad{ (bits[0] == '1' ? 2u : 0u)
			| (bits[1] == '1' ? 1u : 0u) });
	}
	static tref simplify_symbol(tref sym) { return sym; }
	static result<tref> simplify_term(tref term) {
		return result<tref>{ term };
	}

	static result<typename node_t::constant_with_type> parse(
		const std::string& src, tref)
	{
		result<typename node_t::constant_with_type> r;
		for (unsigned v = 0; v != 4; ++v)
			if (src == quad::names[v]) return r.with_value(
				typed_pack_constant<quad, PackBAs...>(quad{ v }));
		r.error(code::parse_error, "not a quad literal",
			{{label::value, src}});
		return r;
	}
};

// x < y when x is a proper part of y. A comparison of two constants folds to
// T or F; any other is declined, so core keeps it as an atom.
template <typename... PackBAs>
struct ba_wff_hooks<quad, node<PackBAs...>> {
	using tau = tree<node<PackBAs...>>;

	static std::optional<quad> constant_of(const tau& t) {
		if (t.is(tau::bf_t)) return quad{ 3 };
		if (t.is(tau::bf_f)) return quad{ 0 };
		if (!t.is_ba_constant()) return std::nullopt;
		auto c = t.get_ba_constant();
		if (!std::holds_alternative<quad>(c)) return std::nullopt;
		return std::get<quad>(c);
	}

	// ch[0] is the bf_lt node; [i][0] is the i-th raw operand.
	static tref wff_lt(const tref* ch, tref r) {
		const auto x = constant_of(tau::get(ch[0])[0][0]);
		const auto y = constant_of(tau::get(ch[0])[1][0]);
		if (!x || !y) return nullptr;
		const bool lt = (*x & ~*y) == false && *x != *y;
		return tau::get(lt ? tau::_T() : tau::_F(), r);
	}
};

// The union-find type simplify_using_equality once kept a stack of, over
// this pack. The pack lives in this suite alone, so its copy constructor can
// be specialised here to count the terms each copy carries; no other suite
// sees the counter.
static size_t copied_equality_terms = 0;
using quad_equality_sets =
	union_find_with_sets<bool(tref, tref), node<quad, sbf_ba>>;
template <>
inline quad_equality_sets::union_find_with_sets(
	const quad_equality_sets& other)
	: parent(other.parent), next(other.next), _comp(other._comp)
{
	copied_equality_terms += parent.size();
}

static_assert(!ba_descriptor_complete<quad, node<quad, sbf_ba>>,
	"an algebra with atoms and more than two elements brings a solver");

} // namespace idni::tau_lang

namespace {

using qnode = node<quad, sbf_ba>;
using qtau = tree<qnode>;

size_t quad_type_id() { return ba_type_id<quad, qnode>(); }

// tau_init names the types of the pack of the other suites only.
void quad_init() {
	static const bool named = tau_parser::instance().get_grammar()
		.add_dynamic("type_name", std::vector<std::string>{ "quad" })
		.has_value();
	REQUIRE( named );
}

// The formula of a one-atom spec over quad.
tref quad_atom(const char* src) {
	quad_init();
	auto spec = qtau::get(src);
	REQUIRE( spec.has_value() );
	auto rr = get_nso_rr<qnode>(spec.value());
	REQUIRE( rr.has_value() );
	return rr.value().main->get();
}

inequality_system<qnode> quad_system(std::initializer_list<tref> atoms) {
	inequality_system<qnode> sys;
	for (tref atom : atoms) sys.insert(atom);
	return sys;
}

// The constant v as a bf, the form of the splitter of one.
tref quad_bf(unsigned v) {
	return ba_descriptor<quad, qnode>::bf_constant(quad{ v });
}

solver_options quad_options(tref splitter_one) {
	return { .splitter_one = splitter_one, .mode = solver_mode::general,
		.type_id = quad_type_id() };
}

// Whether the atom holds under the solution, a variable the solution leaves
// free read as 0.
bool quad_holds(tref atom, const solution<qnode>& s) {
	tref ground = replace_free_vars_by<qnode>(
		rewriter::replace<qnode>(atom, s), qtau::_0_trimmed(quad_type_id()));
	auto v = bf_reduce_canonical<qnode>()(ground);
	return v.has_value() && qtau::get(v.value()).equals_T();
}

} // namespace

TEST_SUITE("simplify_using_equality over a finite algebra") {

	// Each disjunct sees the equalities of its enclosing conjunction and
	// adds its own. Opening a disjunct once copied the whole union-find,
	// so a formula with k disjuncts under u known terms cost k * u; a
	// disjunct now costs only what it adds, and nothing is copied.
	TEST_CASE("disjuncts inherit equality classes without copying them") {
		const size_t type = quad_type_id();
		const tref x = qtau::build_bf_variable("x", type);
		const tref y = qtau::build_bf_variable("y", type);
		const tref z = qtau::build_bf_variable("z", type);
		// x = 0 && (y = 0 && (z = y || z = 0) || y != 0 && z != 0)
		const tref f = qtau::build_wff_and(qtau::build_bf_eq_0(x),
			qtau::build_wff_or(
				qtau::build_wff_and(qtau::build_bf_eq_0(y),
					qtau::build_wff_or(qtau::build_bf_eq(z, y),
						qtau::build_bf_eq_0(z))),
				qtau::build_wff_and(qtau::build_bf_neq_0(y),
					qtau::build_bf_neq_0(z))));
		copied_equality_terms = 0;
		auto r = simplify_using_equality<qnode>(f);
		REQUIRE(r.has_value());
		CHECK(copied_equality_terms == 0);
	}
}

TEST_SUITE("a finite algebra without a solver of its own") {

	TEST_CASE("inequations name the type that has no solver for them") {
		auto s = solve_inequality_system<qnode>(quad_system({
			quad_atom("x:quad != 0."), quad_atom("(x:quad)' != 0.") }),
			quad_options(quad_bf(1)));
		REQUIRE_FALSE( s.has_value() );
		CHECK( report_fails_only_with(s.report(),
			code::unsupported_operation) );
	}

	// The pool hands out the values it holds by reference: interning a
	// value it has and hashing a node that names one copy no value.
	TEST_CASE("a pool hit and a node hash read the constant without copying it") {
		const qnode::constant value{ quad{ 1 } };
		const size_t type = quad_type_id();
		const tref pooled = ba_constants<qnode>::get(value, type);
		REQUIRE( pooled != nullptr );
		const auto& v = qtau::get(pooled).value;
		quad::copies = 0;
		CHECK( ba_constants<qnode>::get(value, type) == pooled );
		CHECK( quad::copies == 0 );
		quad::copies = 0;
		CHECK( v.hashit() == v.hash );
		CHECK( quad::copies == 0 );
		quad::copies = 0;
		const auto shared = qtau::get(pooled).get_ba_constant_shared();
		// compared before CHECK, which might copy what it prints
		const bool read_back = std::get<quad>(*shared) == quad{ 1 };
		CHECK( quad::copies == 0 );
		CHECK( read_back );
	}

	// Control: the answers of the pool stay as they were. Another value
	// gets another node, a hit the same one, and both read back as
	// interned, by copy as well as shared.
	TEST_CASE("the pool keeps one node per value and reads each back") {
		const size_t type = quad_type_id();
		const tref a = ba_constants<qnode>::get(qnode::constant{ quad{ 1 } },
			type);
		const tref b = ba_constants<qnode>::get(qnode::constant{ quad{ 2 } },
			type);
		REQUIRE( a != nullptr );
		REQUIRE( b != nullptr );
		CHECK( a != b );
		CHECK( ba_constants<qnode>::get(qnode::constant{ quad{ 2 } }, type)
			== b );
		const size_t id = qtau::get(b).get_ba_constant_id();
		auto copy = ba_constants<qnode>::get(id);
		REQUIRE( copy.has_value() );
		CHECK( std::get<quad>(copy.value()) == quad{ 2 } );
		auto shared = ba_constants<qnode>::get_shared(id);
		REQUIRE( shared.has_value() );
		CHECK( std::get<quad>(*shared.value()) == quad{ 2 } );
		CHECK( std::get<quad>(qtau::get(a).get_ba_constant()) == quad{ 1 } );
		CHECK_FALSE( ba_constants<qnode>::get_shared(0).has_value() );
	}

}

TEST_CASE("atomless ordering distinguishes types hidden in the ordinary spelling") {
	// x:sbf and x:bv[8] print alike; their order must not depend on the
	// order the solver happened to collect them in.
	tref a = tau::build_bf_variable("x", sbf_type_id<node_t>());
	tref b = tau::build_bf_variable("x", bv_type_id<node_t>(8));
	REQUIRE(tau::get(a).to_str() == tau::get(b).to_str());
	CHECK(atomless_stable_sort<node_t>({a, b}) ==
		atomless_stable_sort<node_t>({b, a}));
}

TEST_SUITE("the ordering branch over a finite algebra") {

	// x = a and y = 1 satisfy the first two systems. A splitter lets the
	// Boolean solver find a witness for the other rows, but gives it no
	// way to decide the order. The same error applies if the rest is
	// inconsistent or leaves y free.
	TEST_CASE("an order without a solver names the type and comparison") {
		tref lt = quad_atom("x:quad < y:quad.");
		tref below_a = quad_atom("x:quad < {a}:quad.");
		tref nz = quad_atom("x:quad != 0.");
		tref top = quad_atom("(y:quad)' = 0.");
		for (const auto& eqs : {
			quad_system({ nz, quad_atom("(x:quad)' != 0."), top, lt }),
			quad_system({ nz, top, lt }),
			quad_system({ nz, below_a }),
			quad_system({ nz, lt }),
			quad_system({ nz, quad_atom("x:quad = 0."), lt }) })
		{
			tref ord = eqs.contains(below_a) ? below_a : lt;
			REQUIRE( is_ordering_atom<qnode>(ord) );
			auto s = solve<qnode>(eqs, quad_options(quad_bf(1)));
			REQUIRE_FALSE( s.has_value() );
			const auto& rep = s.report();
			REQUIRE( report_fails_only_with(rep, code::unsupported_operation) );
			size_t errors = 0;
			for (const auto& n : rep.nodes()) {
				if (n.tag != code::unsupported_operation) continue;
				++errors;
				CHECK( node_attr_text(rep, n, tau_lang::label::type_name)
					== ba_types<qnode>::name_or_invalid(quad_type_id()) );
				CHECK( node_attr_text(rep, n, tau_lang::label::value)
					== qtau::get(ord).to_str() );
			}
			CHECK_EQ(errors, 1u);
		}
	}

	// Formula normalization can already refute x != 0 && x < {a}.
	// The other path must still supply a witness in either order.
	TEST_CASE("a path whose ordering atoms are undecided gives way to "
		"another path")
	{
		// alone, the path has no solution (only 0 lies below {a})
		tref alone = quad_atom("x:quad != 0 && x:quad < {a}:quad.");
		auto u = solve<qnode>(alone, quad_options(quad_bf(1)));
		CHECK_FALSE( u.has_value() );
		// the paths are taken in an order of their own: each name and
		// each order of the two paths
		for (const char* src : {
			"(x:quad != 0 && x:quad < {a}:quad) || y:quad != 0.",
			"y:quad != 0 || (x:quad != 0 && x:quad < {a}:quad).",
			"(y:quad != 0 && y:quad < {a}:quad) || x:quad != 0.",
			"x:quad != 0 || (y:quad != 0 && y:quad < {a}:quad).",
			"(z:quad != 0 && z:quad < {a}:quad) || b:quad != 0.",
			"(b:quad != 0 && b:quad < {a}:quad) || z:quad != 0." })
		{
			CAPTURE(src);
			tref fm = quad_atom(src);
			auto s = solve<qnode>(fm, quad_options(quad_bf(1)));
			REQUIRE( s.has_value() );
			CHECK( quad_holds(fm, s.value()) );
		}
	}
}

// The per-coordinate atomless decode takes the zero of a coordinate no atom
// names alone. For `o1 & o2 != 0` that zero makes the atom false, although
// o1 = o2 = 1 satisfies it, so the decode has to find values anyway.
TEST_SUITE("atomless_decode_coordinates") {
	static result<std::optional<solution<node_t>>> decode_atom(
		const char* src)
	{
		tref atom = get_nso_rr<node_t>(tau::get(src).value_or(nullptr))
			.value().main->get();
		trefs coords;
		for (tref v : get_free_vars<node_t>(atom)) coords.push_back(v);
		fresh_element_ledger ledger;
		return atomless_decode_coordinates<node_t>({ atom }, coords,
			ledger);
	}

	TEST_CASE("a conjunction needing a nonzero first coordinate") {
		auto r = decode_atom("o1[0]:tau & o2[0]:tau != 0.");
		REQUIRE( r.has_value() );
		REQUIRE( r.value().has_value() );
		CHECK( r.value()->size() == 2 );
	}

	TEST_CASE("control: a plain disequality of two coordinates") {
		auto r = decode_atom("o1[0]:tau != o2[0]:tau.");
		REQUIRE( r.has_value() );
		REQUIRE( r.value().has_value() );
		CHECK( r.value()->size() == 2 );
	}

	TEST_CASE("control: an unsatisfiable atom still gives no values") {
		auto r = decode_atom("o1[0]:tau & o1[0]:tau' != 0.");
		REQUIRE( r.has_value() );
		CHECK_FALSE( r.value().has_value() );
	}
}

// ledger_commit_witness registers a committed value under its address
// (fresh_element_ledger::committed_index), so it must root the node for the
// rest of the run: a sweep frees every node no handle roots, and the tree
// store hands a freed slot to the next node it builds, which would then read
// as committed. atomless_decode_coordinates commits through it with raw
// trefs only, so the pin has to come from ledger_commit_witness itself.
//
// ORDER-SENSITIVE: this suite sweeps the process-wide node table with an
// empty keep set, so anything a later case in this binary still held as a
// raw tref would be freed under it. Keep it last in the file.
TEST_SUITE("ledger_commit_witness roots what it commits") {
	TEST_CASE("a committed value survives a gc sweep") {
		const size_t sbf = sbf_type_id<node_t>();
		tref eq = get_nso_rr<node_t>(tau::get("x : sbf = {a}:sbf.")
			.value_or(nullptr)).value().main->get();
		tref a = tau::get(eq).find_top(is_child<node_t, tau::ba_constant>);
		REQUIRE( a != nullptr );
		// {a}' folds to one new constant: built here, and held by
		// nothing but this raw tref.
		tref v = bf_reduce_canonical<node_t>()(
			(~tau::get(a)).get()).value();
		REQUIRE( tau::get(v).child_is(tau::ba_constant) );
		fresh_element_ledger ledger;
		auto committed = ledger_commit_witness<node_t>(ledger, v, sbf);
		REQUIRE( committed.has_value() );
		REQUIRE( ledger.is_committed(v) );
		const size_t m_before = tau::m_size();
		std::unordered_set<tref> keep;
		bintree<node_t>::gc(keep);
		// gc() fills `keep` with the survivors only when it sweeps
		REQUIRE( tau::m_size() < m_before );
		CHECK( keep.contains(v) );
	}
}
