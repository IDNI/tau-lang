// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "tau_pack.h"
#include "test_tau_helpers.h"

#include <thread>

namespace {
// tau_ba<bv, sbf_ba> is a different (smaller) node type than the ambient
// `node_t`/`tau` that test_tau_helpers.h defines for the rest of the suite
// (the 6-BA tau_ba<TAU_PACK_BASE_BAS> pack). `tref`s are
// only valid within the tree pool of the node type they were created in, so
// formulas fed to tau_ba<bv, sbf_ba> must be built via `small_tau`, not the
// ambient `tau` (see tests/unit/test_base_ba_dispatcher.cpp).
using small_node = idni::tau_lang::node<
	idni::tau_lang::tau_ba<idni::tau_lang::bv, idni::tau_lang::sbf_ba>,
	idni::tau_lang::bv, idni::tau_lang::sbf_ba>;
using small_tau = idni::tau_lang::tree<small_node>;

result<rr<small_node>> small_get_nso_rr(const char* sample) {
	tref spec = small_tau::get(sample).value_or(nullptr);
	if (spec == nullptr) return {};
	return idni::tau_lang::get_nso_rr<small_node>(spec);
}
} // namespace

TEST_SUITE("cpp operators") {

	TEST_CASE("Ohad's example: ex X ( { ex X ( X = {ex Y (Y = 0).}). } = 0).") {
		const char* sample = "ex X ( { ex X ( X = { ( ex Y Y = 0).}). } = 0).";
		CHECK( normalize_and_check(sample, tau::wff_f) );
	}
}

TEST_SUITE("allowing unresolved rr's in normalization") {

	TEST_CASE("f[0](x).") {
		const char* sample = "f[0](x).";
		CHECK( normalize_and_check(sample, "f[0](x)") );
	}

	TEST_CASE("ex x f[0](x).") {
		const char* sample = "ex x f[0](x).";
		CHECK( normalize_and_check(sample, "ex b1 f[0](b1)") );
	}

	TEST_CASE("ex x f[0](x) && x = 0.") {
		// anti_prenex_block performs substitution-based elimination:
		// ex x (f[0](x) && x = 0) → f[0](0)  (x must be 0, so substitute)
		const char* sample = "ex x f[0](x) && x = 0.";
		CHECK( normalize_and_check(sample, "f[0](0)") );
	}

	TEST_CASE("ex x f[0](x) && x != 0.") {
		const char* sample = "ex x f[0](x) && x != 0.";
		CHECK( normalize_and_check_mod_and_or(sample,
			"ex b1 b1 != 0 && f[0](b1)") );
	}
}

TEST_SUITE("tau_ba dispatcher helpers") {
	TEST_CASE("pack/unpack roundtrip preserves main formula") {
		using dispatcher = base_ba_dispatcher<tau_ba<bv, sbf_ba>, bv, sbf_ba>;
		auto nso = small_get_nso_rr("x = 0.");
		REQUIRE(nso.has_value());
		tref fm = nso->main->get();
		auto packed = dispatcher::pack_tau_ba(fm);
		REQUIRE(packed.has_value());
		CHECK(std::holds_alternative<tau_ba<bv, sbf_ba>>(*packed));
		tref unpacked = dispatcher::unpack_tau_ba(*packed);
		REQUIRE(unpacked != nullptr);
		CHECK(small_tau::get(unpacked) == small_tau::get(fm));
	}

	TEST_CASE("is_closed accepts io-only free variables") {
		auto nso = small_get_nso_rr("i1[t] = o1[t].");
		REQUIRE(nso.has_value());
		CHECK(is_tau_closed(tau_ba<bv, sbf_ba>(nso->main->get())).value());
	}

	TEST_CASE("is_closed rejects ordinary free variables") {
		auto nso = small_get_nso_rr("x = 0.");
		REQUIRE(nso.has_value());
		CHECK(!is_tau_closed(tau_ba<bv, sbf_ba>(nso->main->get())).value());
	}
}

// A block that reads an uninterpreted constant is empty or not by the
// constant's value. Its emptiness as a verdict is that condition only when
// the condition is T or F; otherwise it is undecided, and an undecided
// element equals neither false nor not false.
TEST_SUITE("emptiness that depends on a constant") {
	TEST_CASE("a block whose emptiness is a condition is no verdict") {
		auto nso = small_get_nso_rr("<:c>:sbf != 0.");
		REQUIRE(nso.has_value());
		tau_ba<bv, sbf_ba> x(nso->main->get());
		CHECK(!x.is_zero().has_value());
		CHECK(!(x == false));
		CHECK(!(x != false));
	}
	TEST_CASE("a block whose emptiness is undecided is not nonzero") {
		auto nso = small_get_nso_rr("always (i1[t]:sbf & <:c>:sbf = 0).");
		REQUIRE(nso.has_value());
		tau_ba<bv, sbf_ba> x(nso->main->get());
		CHECK(!x.is_zero().has_value());
		CHECK(!(x != false));
	}
}

// Undecided stays undecided through the wrappers: the variant of a pack,
// the tree of a constant, `!= true` as well as `!= false`, and the solver's
// check of a variable-free comparison.
TEST_SUITE("undecided emptiness through the wrappers") {
	using small_tau_ba = tau_ba<bv, sbf_ba>;
	small_tau_ba element(const char* src) {
		auto nso = small_get_nso_rr(src);
		REQUIRE(nso.has_value());
		return small_tau_ba(nso->main->get());
	}
	TEST_CASE("a block that depends on a constant is neither 1 nor not 1") {
		auto x = element("<:c>:sbf != 0.");
		CHECK(!x.is_one().has_value());
		CHECK(!(x == true));
		CHECK(!(x != true));
	}
	TEST_CASE("the variant of an undecided block is not nonzero") {
		small_node::constant v{ element("always (i1[t]:sbf & <:c>:sbf = 0).") };
		CHECK(!(v == false));
		CHECK(!(v != false));
		CHECK(!(v != true));
	}
	TEST_CASE("the tree of an undecided block is not nonzero") {
		small_node::constant v{ element("always (i1[t]:sbf & <:c>:sbf = 0).") };
		tref t = small_tau::get(small_tau::bf, small_tau::get_ba_constant(
			v, tau_type<small_node>()));
		CHECK(!(small_tau::get(t) == false));
		CHECK(!(small_tau::get(t) != false));
	}
	TEST_CASE("a variable-free comparison of an undecided block does not hold") {
		auto nso = small_get_nso_rr(
			"{ always (i1[t]:sbf & <:c>:sbf = 0) }:tau = 0.");
		REQUIRE(nso.has_value());
		auto h = var_free_holds<small_node>(nso->main->get());
		CHECK(!h.has_value());
		CHECK(report_has_code(h.report(), code::unsupported_operation));
	}
	// Built without the hooks, A = 0 and A != 0 keep the tau leaf; the
	// check rebuilds them with the hooks, which put opposite conditions on
	// c in its place. Neither holds as a verdict: both are undecided.
	TEST_CASE("comparisons of a block that depends on a constant, built without hooks") {
		auto x = element("<:c>:sbf != 0.");
		tref eq0, ne0;
		{
			use_hooks_guard<small_node> off(false);
			tref a = small_tau::get(small_tau::bf,
				small_tau::get_ba_constant(small_node::constant(x),
					tau_type<small_node>()));
			eq0 = small_tau::build_bf_eq_0(a);
			ne0 = small_tau::build_bf_neq_0(a);
		}
		for (tref eq : { eq0, ne0 }) {
			auto h = var_free_holds<small_node>(eq);
			CHECK(!h.has_value());
			CHECK(report_has_code(h.report(),
				code::unsupported_operation));
		}
	}
}

// The run's value scope counts per thread (Astra's b8): a worker sees 0
// while its parent holds the scope, and its own scope does not reach the
// parent.
TEST_CASE("the run value scope is counted per thread") {
	unsigned outside = 99, inside = 99, after = 99;
	{
		run_values_scope run;
		std::thread worker([&] {
			outside = run_values_depth;
			{
				run_values_scope nested;
				run_values_scope nested2;
				inside = run_values_depth;
			}
			after = run_values_depth;
		});
		worker.join();
		CHECK(run_values_depth == 1);
	}
	CHECK(run_values_depth == 0);
	CHECK(outside == 0);
	CHECK(inside == 2);
	CHECK(after == 0);
}

// The proof-local session puts back the hooks switch and the depth of the
// budget boundaries when an exception leaves it: with_budget counts its
// depth without a guard, and a hooks switch can be set the same way.
TEST_CASE("the proof-local session restores hooks and budget depth on unwinding") {
	using idni::tau_lang::tau_ba_detail::private_session_scope;
	const bool hooks = tau::use_hooks;
	const int depth = with_budget_depth();
	bool thrown = false;
	try {
		private_session_scope<node_t> scope([](const std::string&) {
			return false; });
		auto r = with_budget<node_t>([]() -> result<bool> {
			tau::use_hooks = !tau::use_hooks;
			throw std::runtime_error("inside the proof");
		});
		(void)r;
	} catch (const std::runtime_error&) { thrown = true; }
	CHECK(thrown);
	CHECK(tau::use_hooks == hooks);
	CHECK(with_budget_depth() == depth);
}


// A run's update is read as what it denotes, with the session's definitions
// applied (fifth review, B5 (a)): a constant passed to an argument the rule
// ignores is no reading of it, and one read only in a rule body is.
TEST_CASE("an update to a run is read with the session's definitions applied") {
	api<node_t>::reset_definitions();
	REQUIRE(api<node_t>::get_predicate_def("pt(x:sbf) := T").has_value());
	REQUIRE(api<node_t>::get_predicate_def(
		"pc(x:sbf) := <:c>:sbf = x").has_value());
	auto maybe_i = api<node_t>::get_interpreter(
		"G(o1[t]:sbf = <:c>:sbf && <:c>:sbf = 0).");
	REQUIRE(maybe_i.has_value());
	auto& i = maybe_i.value();
	REQUIRE(i.step(assignment<node_t>{}).has_value());
	// p(<:c>) is T: no reading of c, so no refusal
	auto noop = api<node_t>::update(i, "pt(<:c>:sbf)");
	CHECK_FALSE(report_has_code(noop.report(), code::unsupported_operation));
	// pc(0) is <:c> = 0: it reads the constant the run has chosen
	auto dep = api<node_t>::can_extend(i, "pc(0:sbf)");
	CHECK(report_has_code(dep.report(), code::unsupported_operation));
	maybe_i = result<interpreter<node_t>>{};
	api<node_t>::reset_definitions();
}
