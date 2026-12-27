// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for `bool` in the anti-prenex: a finite type of width 1 (§1),
// which takes the finite row of §7's type table through Bool's descriptor
// alone. Spec: anti_prenex.md §1 (FINITE TYPE, SINGLE-ATOM TYPE), §7 (the type
// table, "Finite — the router", "Finite (pure Boolean)", the blast).
//
// The pack is `node<bv, Bool>`, where `bool` is the default type. The ring
// sum is `^`, and a negative literal is spelled `!(l = r)`, the one negative
// shape the blast reads (invariant 4).
//
// A result is compared, up to ∧/∨ order, with the formula worked out by hand
// from the spec, every stored BDD spelled out first.

#include "test_init.h"
#include "test_Bool_helpers.h"
#include "anti_prenex/anti_prenex.h"
#include "anti_prenex/eliminate/blast.h"
#include "anti_prenex/eliminate/eliminate_block.h"
#include "anti_prenex/eliminate/finite.h"
#include "anti_prenex/eliminate/pure_finite.h"

#include <chrono>
#include <optional>
#include <string>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

using th = term_handle<node_t>;

size_t bool_id() {
	static const size_t id = ba_types<node_t>::id(
		ba_descriptor<Bool, node_t>::type_tree());
	return id;
}

tref parse(const char* sample) {
	auto rr = get_nso_rr(sample);
	REQUIRE(rr.has_value());
	return rr.value().main->get();
}

size_t binder_count(tref n) {
	return tau::get(n).select_all(is_child_quantifier<node_t>).size();
}

/// @p res has no binder left and is `y·z = 0`, the projection of
/// `∃x (x y = 0 ∧ x′ z = 0)`: the squeeze gives `f = x·y ∪ x′·z`, and
/// POSITIVE_CONDITION's `∀_x f` is `f₀·f₁ = z·y`.
void check_is_yz_zero(tref res) {
	CHECK(binder_count(res) == 0);
	CHECK(matches_tree_mod_and_or(th::convert_to_tau_terms(res),
		parse("y z = 0.")));
}

/// `qbf_node_max` for the scope of one case, restored on the way out.
struct qbf_node_max_guard {
	const size_t saved = ap::qbf_node_max;
	explicit qbf_node_max_guard(size_t v) { ap::qbf_node_max = v; }
	~qbf_node_max_guard() { ap::qbf_node_max = saved; }
};

/// The ctx of the query's outermost block — its leading run of binders of
/// one kind.
ap::ctx<node_t> ctx_of(tref q) {
	ap::block P;
	const bool ex = is_child<node_t>(q, tau::wff_ex);
	tref n = q;
	while (is_child_quantifier<node_t>(n)
		&& is_child<node_t>(n, tau::wff_ex) == ex)
	{
		P.push_back(tau::trim_right_sibling(ap::binder_var<node_t>(n)));
		n = tau::trim_right_sibling(ap::binder_body<node_t>(n));
	}
	REQUIRE(!P.empty());
	return ap::ctx<node_t>::for_component(P, false);
}

} // namespace

TEST_SUITE("anti_prenex/bool") {

TEST_CASE("Bool reads its constants as one binary digit") {
	const size_t b = bool_id();
	CHECK(pack_type_is_finite<node_t>(b));
	CHECK(pack_modular_width<node_t>(b) == 1);
	CHECK(!pack_type_has_arith_ops<node_t>(b));
	const tref one = pack_value_constant<node_t>(b, 1);
	const tref zero = pack_value_constant<node_t>(b, 0);
	REQUIRE(one != nullptr);
	REQUIRE(zero != nullptr);
	SUBCASE("the bf wrapper and its child") {
		CHECK(pack_modular_bits<node_t>(b, one) == std::optional<std::string>("1"));
		CHECK(pack_modular_bits<node_t>(b, zero) == std::optional<std::string>("0"));
		CHECK(pack_modular_bits<node_t>(b, tau::get(one).first())
			== std::optional<std::string>("1"));
		CHECK(pack_modular_bits<node_t>(b, tau::get(zero).first())
			== std::optional<std::string>("0"));
	}
	SUBCASE("a raw Bool constant") {
		const tref raw = tau::get_ba_constant(tau::constant(Bool(true)),
			ba_descriptor<Bool, node_t>::type_tree());
		CHECK(pack_modular_bits<node_t>(b, raw) == std::optional<std::string>("1"));
	}
	SUBCASE("a constant round-trips through its digit") {
		CHECK(pack_modular_constant<node_t>(b, "1") == one);
		CHECK(pack_modular_constant<node_t>(b, "0") == zero);
	}
	SUBCASE("malformed digits build nothing") {
		CHECK(pack_modular_constant<node_t>(b, "") == nullptr);
		CHECK(pack_modular_constant<node_t>(b, "2") == nullptr);
		CHECK(pack_modular_constant<node_t>(b, "01") == nullptr);
		CHECK(pack_modular_constant<node_t>(b, "10") == nullptr);
	}
	SUBCASE("a variable holds no digit") {
		CHECK(!pack_modular_bits<node_t>(b,
			tau::build_bf_variable("x", b)).has_value());
	}
}

TEST_CASE("bool takes the finite row, where ex does not distribute") {
	CHECK(ap::method<node_t>({ bool_id() }) == ap::method_kind::finite);
	CHECK(!ap::ex_distributes_over_negatives<node_t>({ bool_id() }));
}

TEST_CASE("the AN-2 pair through the anti-prenex entry") {
	CHECK(tau::get(ap::anti_prenex<node_t>(
		parse("ex x:bool (x != 0 && x' != 0).")).value()).equals_F());
	CHECK(tau::get(ap::anti_prenex<node_t>(
		parse("ex x:bool (x != 0).")).value()).equals_T());
}

TEST_CASE("a clause with no pin reaches the pure finite method") {
	const char* src = "ex x:bool (x y = 0 && x' z = 0).";
	SUBCASE("through the entry") {
		const tref in = parse(src);
		check_is_yz_zero(ap::anti_prenex<node_t>(in).value());
	}
	SUBCASE("called directly on the prepared clause") {
		const tref in = parse(src);
		const ap::block P{ tau::trim_right_sibling(
			ap::binder_var<node_t>(in)) };
		auto c = ap::ctx<node_t>::for_component(P, false);
		const trefs conjuncts = get_cnf_wff_clauses<node_t>(
			ap::prepare_terms<node_t>(tau::trim_right_sibling(
				ap::binder_body<node_t>(in))));
		check_is_yz_zero(ap::eliminate_pure_finite_clause<node_t>(
			conjuncts, P, c));
	}
}

TEST_CASE("the sweep decides a closed bool query") {
	auto decide = [](const char* src) {
		const tref q = parse(src);
		auto c = ctx_of(q);
		return ap::decide_finite<node_t>(q, c);
	};
	CHECK(decide("ex x:bool (!(x = 0) && !(x' = 0)).") == false);
	CHECK(decide("all x:bool ex y:bool !(x ^ y = 0).") == true);
	CHECK(decide("ex x:bool ex y:bool (x y = 1 && !(x = 1)).") == false);
	SUBCASE("a closed unit through the router") {
		const tref u = parse("ex x:bool (!(x = 0) && !(x' = 0)).");
		auto c = ctx_of(u);
		CHECK(tau::get(ap::decide_closed_finite_unit<node_t>(
			ap::prepare_terms<node_t>(u), c)).equals_F());
	}
}

// Bool declares no closed decision, so `ASK` answers `unknown` on every query
// over it, in a turn, alone and as the last decision (§7).
TEST_CASE("a solver with no answer gives up in its first turn, and the sweep "
	"decides alone") {
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"all x:bool ex y:bool ex z:bool (!(x ^ y = 0) && !(y ^ z = 0))."));
	auto c = ctx_of(k);
	const size_t before = ap::taint_count<node_t>();
	CHECK(ap::decide_finite<node_t>(k, c) == true);
	CHECK(ap::taint_count<node_t>() == before);
#ifdef TAU_CACHE
	CHECK(ap::lookup<node_t, ap::table::solver_memo>(k)
		== ap::answer::unknown);
	CHECK(ap::lookup<node_t, ap::table::qbf_memo>(k) == true);
#endif
}

TEST_CASE("a spent budget and an owner with no closed decision leave the query "
	"undecided, one taint and no message") {
	qbf_node_max_guard g(0);
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"all x:bool ex y:bool ex z:bool (!(x ^ y = 0) && !(x ^ z = 0) "
		"&& y ^ z = 0)."));
	auto c = ctx_of(k);
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	const size_t before = ap::taint_count<node_t>();
	CHECK(!ap::decide_finite<node_t>(k, c).has_value());
	CHECK(ap::taint_count<node_t>() == before + 1);
	CHECK(ap::call_cut_off().empty());
}

} // TEST_SUITE
