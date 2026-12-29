// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The fold layer's contracts, one case per fold, against the configured
// pack. Anything that needs a particular algebra is under its
// TAU_PACK_HAS_BA_<ID> define so the file builds in every pack.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <sstream>
#include <vector>

namespace {
size_t tid(tref type_tree) { return ba_types<node_t>::id(type_tree); }

}


// A pack of two solving algebras and one without a solver, built only to
// route through: the folds read nothing of a pack but its bas_tuple and the
// descriptors' owns_type / solve. Each solver answers its own name, so a
// test sees which one the fold reached.
namespace two_solvers {
struct solver_a {};
struct solver_b {};
struct no_solver {};
struct fake_node {
	using bas_tuple = std::tuple<solver_a, solver_b, no_solver>;
};
// solver_a owns two ids, as a parameterised family owns its widths
constexpr size_t a_8 = 101, a_16 = 102, b_id = 201, none_id = 301,
	nobody = 999;
}

namespace idni::tau_lang {
template <>
struct ba_descriptor<two_solvers::solver_a, two_solvers::fake_node> {
	static constexpr const char* type_name = "solver_a";
	static bool owns_type(size_t t) {
		return t == two_solvers::a_8 || t == two_solvers::a_16;
	}
	static result<std::optional<std::string>> solve(tref) {
		return result<std::optional<std::string>>{
			std::optional<std::string>("solver_a") }; }
};
template <>
struct ba_descriptor<two_solvers::solver_b, two_solvers::fake_node> {
	static constexpr const char* type_name = "solver_b";
	static bool owns_type(size_t t) { return t == two_solvers::b_id; }
	static result<std::optional<std::string>> solve(tref) {
		return result<std::optional<std::string>>{
			std::optional<std::string>("solver_b") }; }
};
template <>
struct ba_descriptor<two_solvers::no_solver, two_solvers::fake_node> {
	static constexpr const char* type_name = "no_solver";
	static bool owns_type(size_t t) { return t == two_solvers::none_id; }
};
}

TEST_SUITE("pack_solve routes by the owner of the type") {
	using namespace two_solvers;

	TEST_CASE("an owner can abstain, but a general probe continues to the first answer") {
		size_t visits = 0;
		auto probe = [&]<typename BA>() -> std::optional<bool> {
			++visits;
			if constexpr (std::is_same_v<BA, solver_a>) return std::nullopt;
			return !std::is_same_v<BA, solver_b>;
		};
		CHECK_FALSE(pack_owner_apply<fake_node>(a_8, probe).has_value());
		CHECK(visits == 1);
		visits = 0;
		CHECK(pack_first_owner<fake_node>(probe) == std::optional<bool>{false});
		CHECK(visits == 2);
	}

	TEST_CASE("each solver answers for its own types only") {
		static_assert(ba_has_solve<fake_node, solver_a>);
		static_assert(ba_has_solve<fake_node, solver_b>);
		static_assert(!ba_has_solve<fake_node, no_solver>);
		CHECK(pack_solve<fake_node, std::string>(a_8, nullptr).value()
			== std::optional<std::string>("solver_a"));
		CHECK(pack_solve<fake_node, std::string>(a_16, nullptr).value()
			== std::optional<std::string>("solver_a"));
		CHECK(pack_solve<fake_node, std::string>(b_id, nullptr).value()
			== std::optional<std::string>("solver_b"));
	}

	TEST_CASE("an owner without solve and an unowned type answer nullopt") {
		CHECK_FALSE(pack_solve<fake_node, std::string>(none_id, nullptr)
			.value().has_value());
		CHECK_FALSE(pack_solve<fake_node, std::string>(nobody, nullptr)
			.value().has_value());
		CHECK_FALSE(pack_solve<fake_node, std::string>(size_t{0}, nullptr)
			.value().has_value());
	}

	TEST_CASE("pack_owner_index groups a BA's types and separates the BAs") {
		CHECK(pack_owner_index<fake_node>(a_8) == std::optional<size_t>(0));
		CHECK(pack_owner_index<fake_node>(a_16) == std::optional<size_t>(0));
		CHECK(pack_owner_index<fake_node>(b_id) == std::optional<size_t>(1));
		CHECK(pack_owner_index<fake_node>(none_id) == std::optional<size_t>(2));
		CHECK_FALSE(pack_owner_index<fake_node>(nobody).has_value());
		CHECK_FALSE(pack_owner_index<fake_node>(size_t{0}).has_value());
	}
}

// A pack whose algebras declare both closed decisions, the plain one alone,
// or neither. The two decisions of `both` answer differently, so a test sees
// which one the fold reached.
namespace closed_deciders {
using answer_t = idni::tau_lang::result<std::optional<bool>>;
inline answer_t decided(bool v) {
	return answer_t{}.with_value(std::optional<bool>{ v });
}
struct both {};
struct plain_only {};
struct neither {};
struct fake_node {
	using bas_tuple = std::tuple<both, plain_only, neither>;
};
constexpr size_t both_id = 401, plain_id = 402, neither_id = 403;
}

namespace idni::tau_lang {
template <>
struct ba_descriptor<closed_deciders::both, closed_deciders::fake_node> {
	static constexpr const char* type_name = "both";
	static bool owns_type(size_t t) { return t == closed_deciders::both_id; }
	static closed_deciders::answer_t decide_closed(tref) {
		return closed_deciders::decided(true);
	}
	static closed_deciders::answer_t decide_closed_linear(tref) {
		return closed_deciders::decided(false);
	}
};
template <>
struct ba_descriptor<closed_deciders::plain_only, closed_deciders::fake_node> {
	static constexpr const char* type_name = "plain_only";
	static bool owns_type(size_t t) { return t == closed_deciders::plain_id; }
	static closed_deciders::answer_t decide_closed(tref) {
		return closed_deciders::decided(true);
	}
};
template <>
struct ba_descriptor<closed_deciders::neither, closed_deciders::fake_node> {
	static constexpr const char* type_name = "neither";
	static bool owns_type(size_t t) { return t == closed_deciders::neither_id; }
};
}

TEST_SUITE("pack_decide_closed poses the decision the caller names") {
	using namespace closed_deciders;
	constexpr auto linear = closed_decision::linear;
	// The answer, an error read as undecided; no case below gives one.
	std::optional<bool> truth(answer_t a) {
		CHECK_FALSE(a.has_error());
		return std::move(a).value_or(std::nullopt);
	}

	TEST_CASE("an owner declaring both answers each decision by its own") {
		static_assert(ba_has_closed_decision<fake_node, both>
			&& ba_has_closed_linear_decision<fake_node, both>);
		CHECK(truth(pack_decide_closed<fake_node>(both_id, nullptr))
			== std::optional<bool>{ true });
		CHECK(truth(pack_decide_closed<fake_node>(both_id, nullptr,
			linear)) == std::optional<bool>{ false });
	}

	TEST_CASE("an owner without the linear decision answers it by its "
		"closed decision")
	{
		static_assert(ba_has_closed_decision<fake_node, plain_only>
			&& !ba_has_closed_linear_decision<fake_node, plain_only>);
		CHECK(truth(pack_decide_closed<fake_node>(plain_id, nullptr,
			linear)) == std::optional<bool>{ true });
	}

	TEST_CASE("an owner with neither and an unowned type answer nullopt") {
		static_assert(!ba_has_closed_decision<fake_node, neither>
			&& !ba_has_closed_linear_decision<fake_node, neither>);
		CHECK_FALSE(truth(pack_decide_closed<fake_node>(neither_id,
			nullptr)).has_value());
		CHECK_FALSE(truth(pack_decide_closed<fake_node>(neither_id,
			nullptr, linear)).has_value());
		CHECK_FALSE(truth(pack_decide_closed<fake_node>(999, nullptr,
			linear)).has_value());
	}
}

// A pack of two finite algebras, one with arithmetic and one without, each
// owning a type of width 2 and one of width 1. A constant's digits are all
// 0 for nullptr and all 1 otherwise, so a compared pair always orders.
namespace finite_orders {
struct lattice {};
struct word {};
struct fake_node {
	using bas_tuple = std::tuple<lattice, word>;
};
constexpr size_t lattice_2 = 501, lattice_1 = 502, word_2 = 503;

std::optional<std::string> digits(size_t n, tref c) {
	return std::string(n, c == nullptr ? '0' : '1');
}
}

namespace idni::tau_lang {
template <>
struct ba_descriptor<finite_orders::lattice, finite_orders::fake_node> {
	static constexpr const char* type_name = "lattice";
	static bool owns_type(size_t t) {
		return t == finite_orders::lattice_2 || t == finite_orders::lattice_1;
	}
	static size_t modular_width(size_t t) {
		return t == finite_orders::lattice_2 ? 2 : 1;
	}
	static std::optional<std::string> modular_bits(size_t t, tref c) {
		return finite_orders::digits(modular_width(t), c);
	}
	static tref modular_constant(size_t, std::string_view) { return nullptr; }
};
template <>
struct ba_descriptor<finite_orders::word, finite_orders::fake_node> {
	static constexpr const char* type_name = "word";
	static constexpr bool arith_ops = true;
	static bool owns_type(size_t t) { return t == finite_orders::word_2; }
	static size_t modular_width(size_t) { return 2; }
	static std::optional<std::string> modular_bits(size_t, tref c) {
		return finite_orders::digits(2, c);
	}
	static tref modular_constant(size_t, std::string_view) { return nullptr; }
};
}

TEST_SUITE("pack_order_compare reads digits on an arithmetic type only") {
	using namespace finite_orders;

	TEST_CASE("a finite type with arithmetic, or of width 1, is compared") {
		static_assert(ba_has_modular_bits<fake_node, word>
			&& ba_arith_ops_v<fake_node, word>);
		const tref one = tree<node_t>::_T();
		CHECK(pack_order_compare<fake_node>(word_2, nullptr, one)
			== std::optional<int>{ -1 });
		CHECK(pack_order_compare<fake_node>(lattice_1, one, nullptr)
			== std::optional<int>{ 1 });
		CHECK(pack_order_compare<fake_node>(lattice_1, one, one)
			== std::optional<int>{ 0 });
	}

	TEST_CASE("a finite type of width 2 without arithmetic is not") {
		static_assert(ba_has_modular_bits<fake_node, lattice>
			&& !ba_arith_ops_v<fake_node, lattice>);
		CHECK_FALSE(pack_order_compare<fake_node>(lattice_2, nullptr,
			tree<node_t>::_T()).has_value());
		CHECK_FALSE(pack_order_compare<fake_node>(999, nullptr, nullptr)
			.has_value());
		CHECK_FALSE(pack_order_compare<fake_node>(size_t{0}, nullptr,
			nullptr).has_value());
	}
}

TEST_SUITE("pack_owner_apply") {
	TEST_CASE("stops at the owner and answers nullopt for a type nobody owns") {
		std::vector<std::string> visited;
		auto probe = [&]<typename BA>() -> std::optional<std::string> {
			visited.push_back(ba_descriptor<BA, node_t>::type_name);
			return std::string(ba_descriptor<BA, node_t>::type_name);
		};
#ifdef TAU_PACK_HAS_BA_SBF
		const size_t sbf_id = tid(ba_descriptor<sbf_ba, node_t>::type_tree());
		auto r = pack_owner_apply<node_t>(sbf_id, probe);
		REQUIRE(r.has_value());
		CHECK(*r == "sbf");
		CHECK(visited.size() == 1);
		visited.clear();
#endif
		CHECK_FALSE(pack_owner_apply<node_t>(tid(untyped_type<node_t>()), probe).has_value());
		CHECK(visited.empty());
		CHECK_FALSE(pack_owner_apply<node_t>(size_t{0}, probe).has_value());
		CHECK(visited.empty());
	}
}

TEST_SUITE("owner-gated folds answer for the owner and empty otherwise") {
	TEST_CASE("pack_zero_constant / pack_value_constant") {
		CHECK(pack_zero_constant<node_t>(tid(untyped_type<node_t>())) == nullptr);
		CHECK(pack_value_constant<node_t>(tid(untyped_type<node_t>()), 1) == nullptr);
		CHECK(pack_zero_constant<node_t>(size_t{0}) == nullptr);
#ifdef TAU_PACK_HAS_BA_BV
		const size_t bv8 = ba_descriptor<bv, node_t>::type_id_for(8);
		CHECK(pack_zero_constant<node_t>(bv8) != nullptr);
		CHECK(pack_value_constant<node_t>(bv8, 1) != nullptr);
		CHECK(pack_value_constant<node_t>(bv8, 255) != nullptr);
		// a value wider than the type is refused, not truncated to 0
		CHECK(pack_value_constant<node_t>(bv8, 256) == nullptr);
		const size_t bv64 = ba_descriptor<bv, node_t>::type_id_for(64);
		CHECK(pack_value_constant<node_t>(bv64, SIZE_MAX) != nullptr);
#endif
#ifdef TAU_PACK_HAS_BA_SBF
		const size_t sbf_id = tid(ba_descriptor<sbf_ba, node_t>::type_tree());
		CHECK(pack_value_constant<node_t>(sbf_id, 0) != nullptr);
		CHECK(pack_value_constant<node_t>(sbf_id, 2) == nullptr);
		CHECK(pack_zero_constant<node_t>(sbf_id) == nullptr);
#endif
	}
	TEST_CASE("pack_modular_width / pack_modular_bits / pack_modular_constant") {
		CHECK(pack_modular_width<node_t>(tid(untyped_type<node_t>())) == 0);
		CHECK(pack_modular_width<node_t>(size_t{0}) == 0);
		CHECK_FALSE(pack_modular_bits<node_t>(size_t{0},
			tree<node_t>::_T()).has_value());
		CHECK(pack_modular_constant<node_t>(size_t{0}, "1") == nullptr);
#ifdef TAU_PACK_HAS_BA_BV
		const size_t bv8 = ba_descriptor<bv, node_t>::type_id_for(8);
		CHECK(pack_modular_width<node_t>(bv8) == 8);
		using bits_t = std::optional<std::string>;
		CHECK(pack_modular_bits<node_t>(bv8, pack_value_constant<node_t>(bv8, 200))
			== bits_t{ "11001000" });
		CHECK(pack_modular_bits<node_t>(bv8, build_bf_t_type<node_t>(bv8))
			== bits_t{ "11111111" });
		CHECK(pack_modular_bits<node_t>(bv8, build_bf_f_type<node_t>(bv8))
			== bits_t{ "00000000" });
		CHECK(pack_modular_constant<node_t>(bv8, "11001000")
			== pack_value_constant<node_t>(bv8, 200));
		CHECK(pack_modular_constant<node_t>(bv8, "1100100") == nullptr);
		CHECK(pack_modular_constant<node_t>(bv8, "1100100x") == nullptr);
		// the width is the type's own whether or not widening is on
		const bool widening = bv_widening;
		bv_widening = true;
		const bool active = pack_widening_active<node_t>();
		const size_t wide = pack_modular_width<node_t>(bv8);
		bv_widening = widening;
		CHECK(active);
		CHECK(wide == 8);
#endif
#ifdef TAU_PACK_HAS_BA_SBF
		const size_t sbf_id = tid(ba_descriptor<sbf_ba, node_t>::type_tree());
		CHECK(pack_modular_width<node_t>(sbf_id) == 0);
		CHECK_FALSE(pack_modular_bits<node_t>(sbf_id,
			build_bf_t_type<node_t>(sbf_id)).has_value());
		CHECK(pack_modular_constant<node_t>(sbf_id, "1") == nullptr);
#endif
	}
	TEST_CASE("pack_type_is_finite") {
		CHECK_FALSE(pack_type_is_finite<node_t>(size_t{0}));
#ifdef TAU_PACK_HAS_BA_BV
		using tau = tree<node_t>;
		// bv[n]'s digits are its atoms, digit i from the right the one of
		// weight 2^i.
		auto type = [](size_t n) {
			return ba_descriptor<bv, node_t>::type_id_for(
				static_cast<unsigned short>(n));
		};
		auto bits_of = [](size_t t, tref c) {
			return pack_modular_bits<node_t>(t, c);
		};
		auto ones_at = [](size_t n, std::initializer_list<size_t> at) {
			std::string s(n, '0');
			for (size_t i : at) s[n - 1 - i] = '1';
			return std::optional<std::string>{ s };
		};
		const size_t bv1 = type(1);
		CHECK(pack_type_is_finite<node_t>(bv1));
		CHECK(pack_modular_width<node_t>(bv1) == 1);
		CHECK(bits_of(bv1, pack_value_constant<node_t>(bv1, 0))
			== ones_at(1, {}));
		CHECK(bits_of(bv1, pack_value_constant<node_t>(bv1, 1))
			== ones_at(1, { 0 }));
		const size_t bv8 = type(8);
		CHECK(pack_type_is_finite<node_t>(bv8));
		CHECK(bits_of(bv8, pack_value_constant<node_t>(bv8, 6))
			== ones_at(8, { 1, 2 }));
		CHECK(bits_of(bv8, pack_value_constant<node_t>(bv8, 128))
			== ones_at(8, { 7 }));
		const size_t bv64 = type(64);
		CHECK(pack_modular_width<node_t>(bv64) == 64);
		CHECK(bits_of(bv64, pack_value_constant<node_t>(bv64,
			(size_t{1} << 63) | 1)) == ones_at(64, { 0, 63 }));
		// No 64-bit limit: a constant of bv[100] is read whole.
		const size_t bv100 = type(100);
		CHECK(pack_modular_width<node_t>(bv100) == 100);
		const std::string msb_first = *ones_at(100, { 2, 70, 99 });
		const tref wide = tau::get(tau::bf, tau::get_ba_constant(
			typename node_t::constant(
				make_bitvector_value(100, msb_first, 2)), bv100));
		CHECK(bits_of(bv100, wide) == ones_at(100, { 2, 70, 99 }));
		// What is no constant of the type has no bits.
		CHECK_FALSE(bits_of(type(16), pack_value_constant<node_t>(bv8, 6))
			.has_value());
		CHECK_FALSE(bits_of(bv8, tau::build_bf_variable("x", bv8)).has_value());
		// A bare bv is finite yet has no width, so no constant has digits.
		const size_t bare = tid(tau::get(tau::typed,
			tau::get(node_t(tau::type, dict("bv")))));
		CHECK(pack_type_is_finite<node_t>(bare));
		CHECK(pack_modular_width<node_t>(bare) == 0);
		CHECK_FALSE(bits_of(bare, build_bf_t_type<node_t>(bare))
			.has_value());
#endif
#ifdef TAU_PACK_HAS_BA_SBF
		const size_t sbf_id = tid(ba_descriptor<sbf_ba, node_t>::type_tree());
		CHECK_FALSE(pack_type_is_finite<node_t>(sbf_id));
#endif
	}
	TEST_CASE("pack_type_decides_closed / pack_decide_closed") {
		CHECK_FALSE(pack_type_decides_closed<node_t>(size_t{0}));
		// no owner: undecided, and no error
		CHECK(pack_decide_closed<node_t>(size_t{0}, tree<node_t>::_T())
			.value_or(true) == std::nullopt);
#ifdef TAU_PACK_HAS_BA_BV
		using tau = tree<node_t>;
		const size_t bv8 = ba_descriptor<bv, node_t>::type_id_for(8);
		CHECK(pack_type_decides_closed<node_t>(bv8));
		tau::get_options opts{ .parse = { .start = tau::wff } };
		auto closed = [&](const char* src) {
			tref f = tau::get(src, opts).value_or(nullptr);
			REQUIRE(f != nullptr);
			return pack_decide_closed<node_t>(bv8, f);
		};
		// an error reads as undecided here, which no check below accepts
		auto truth = [&](const char* src) {
			return closed(src).value_or(std::nullopt);
		};
		CHECK(truth("all x:bv[8] ex y:bv[8] x * y = x")
			== std::optional<bool>{ true });
		CHECK(truth("ex x:bv[8] all y:bv[8] x + y = y")
			== std::optional<bool>{ true });
		CHECK(truth("ex x:bv[8] all y:bv[8] x * y = {1}:bv[8]")
			== std::optional<bool>{ false });
		// A closed decision that fails has a cause, and the caller (the
		// data game's regions, the interpreter) must be able to report it:
		// a widening refusal is the result's error, not an undecided
		// answer. The product of two bv[8] needs 16 bits, past a cap of 12.
		const char* product = "ex o:bv[8] ex x:bv[8] ex y:bv[8] "
			"ex z:bv[8] o = min(x * y, z)";
		// restores the widening options even when a REQUIRE unwinds
		struct widening_scope {
			bool widening = bv_widening;
			size_t max_width = bv_max_width;
			explicit widening_scope(size_t cap) {
				bv_widening = true;
				bv_max_width = cap;
			}
			~widening_scope() {
				bv_widening = widening;
				bv_max_width = max_width;
			}
		};
		{
			widening_scope scope(12);
			auto refused = closed(product);
			CHECK_FALSE(refused.has_value());
			CHECK(refused.has_error());
			std::ostringstream why;
			refused.print(why);
			CHECK(why.str().find("exceeds") != std::string::npos);
		}
		// the same question under the widest type's cap is decided
		{
			widening_scope scope(bv_max_width);
			auto decided = closed(product);
			CHECK_FALSE(decided.has_error());
			CHECK(std::move(decided).value_or(std::nullopt)
				== std::optional<bool>{ true });
		}
		// The linear decision agrees with the closed one, alternation and
		// linear arithmetic included.
		auto both = [&](const char* src) {
			tref f = tau::get(src, opts).value_or(nullptr);
			REQUIRE(f != nullptr);
			const auto plain = pack_decide_closed<node_t>(bv8, f)
				.value_or(std::nullopt);
			CHECK(pack_decide_closed<node_t>(bv8, f, closed_decision::linear)
				.value_or(std::nullopt) == plain);
			CHECK(ba_descriptor<bv, node_t>::decide_closed_linear(f)
				.value_or(std::nullopt) == plain);
			// so does the quick one, where it answers
			CHECK(pack_decide_closed<node_t>(bv8, f, closed_decision::quick)
				.value_or(std::nullopt).value_or(*plain) == plain);
			return plain;
		};
		CHECK(both("all x:bv[8] ex y:bv[8] x + y = {5}:bv[8]")
			== std::optional<bool>{ true });
		CHECK(both("all x:bv[8] ex y:bv[8] y + y = x")
			== std::optional<bool>{ false });
		CHECK(both("ex x:bv[8] all y:bv[8] x + y = y")
			== std::optional<bool>{ true });
		CHECK(both("ex x:bv[8] all y:bv[8] x * y = {1}:bv[8]")
			== std::optional<bool>{ false });
		// a step whose table of bits is large
		tref apart = tau::get("all x:bv[32] ex y:bv[32] ex z:bv[32] ex w:bv[32] "
			"y != x && z != y && w != z && w > x && y < z || x > {9}:bv[32]",
			opts).value_or(nullptr);
		REQUIRE(apart != nullptr);
		CHECK(pack_type_decides_closed_quickly<node_t>(bv8));
		CHECK(pack_decide_closed<node_t>(bv8, apart, closed_decision::quick)
			.value_or(std::nullopt) == std::optional<bool>{ true });
#ifdef TAU_PACK_HAS_BA_SBF
		// A formula that is not bv's is no question of bv's.
		tref sbf_f = tau::get("all x:sbf ex y:sbf x = y", opts)
			.value_or(nullptr);
		REQUIRE(sbf_f != nullptr);
		CHECK_FALSE(ba_descriptor<bv, node_t>::decide_closed_linear(sbf_f)
			.value_or(std::nullopt).has_value());
#endif
#endif
#ifdef TAU_PACK_HAS_BA_SBF
		const size_t sbf_id = tid(ba_descriptor<sbf_ba, node_t>::type_tree());
		CHECK_FALSE(pack_type_decides_closed<node_t>(sbf_id));
#endif
	}
	TEST_CASE("pack_dense_order_compare / pack_dense_order_between") {
		CHECK_FALSE(pack_type_is_dense_order<node_t>(size_t{0}));
		CHECK(pack_dense_order_between<node_t>(size_t{0}, nullptr, nullptr)
			== nullptr);
#ifdef TAU_PACK_HAS_BA_QLT
		const size_t q = qlt_type_id<node_t>();
		CHECK(pack_type_is_dense_order<node_t>(q));
		tref zero = pack_zero_constant<node_t>(q);
		tref mid = pack_dense_order_between<node_t>(q, nullptr, nullptr);
		REQUIRE(zero != nullptr);
		REQUIRE(mid != nullptr);
		CHECK(pack_dense_order_compare<node_t>(q, zero, mid) == 0);
		tref above = pack_dense_order_between<node_t>(q, zero, nullptr);
		tref below = pack_dense_order_between<node_t>(q, nullptr, zero);
		REQUIRE(above != nullptr);
		REQUIRE(below != nullptr);
		CHECK(pack_dense_order_compare<node_t>(q, below, zero) == -1);
		CHECK(pack_dense_order_compare<node_t>(q, above, zero) == 1);
		tref between = pack_dense_order_between<node_t>(q, below, zero);
		REQUIRE(between != nullptr);
		CHECK(pack_dense_order_compare<node_t>(q, below, between) == -1);
		CHECK(pack_dense_order_compare<node_t>(q, between, zero) == -1);
		// the type's 0 is no point of the order
		CHECK_FALSE(pack_dense_order_compare<node_t>(q, zero,
			build_bf_f_type<node_t>(q)).has_value());
		// a point lies past the extreme long longs too
		auto point = [&](long long v) {
			const qlt_rational r(v, 1);
			return tau::get(tau::bf, tau::get_ba_constant(
				typename node_t::constant(qlt{r}), q));
		};
		tref max = point(std::numeric_limits<long long>::max());
		tref min = point(std::numeric_limits<long long>::min() + 1);
		tref past_max = pack_dense_order_between<node_t>(q, max, nullptr);
		tref past_min = pack_dense_order_between<node_t>(q, nullptr, min);
		REQUIRE(past_max);
		REQUIRE(past_min);
		CHECK(pack_dense_order_compare<node_t>(q, past_max, max) == 1);
		CHECK(pack_dense_order_compare<node_t>(q, past_min, min) == -1);
#endif
	}
#ifdef TAU_PACK_HAS_BA_QLT
	TEST_CASE("pack_dense_order_candidates gives the nearest integer in each gap and ray") {
		const size_t q = qlt_type_id<node_t>();
		tau::get_options opts{ .parse = { .start = tau::wff } };
		tref fm = tau::get("x:qlt != {-5/2}:qlt && x != {-3/2}:qlt "
			"&& x != {3/2}:qlt && x != {5/2}:qlt", opts).value_or(nullptr);
		REQUIRE(fm != nullptr);
		auto points = pack_dense_order_candidates<node_t>(q, fm);
		REQUIRE(points.has_value());
		// Five open cells and four endpoints. Denominator comes first,
		// then magnitude, then the positive point before its negative.
		const std::vector<qlt_rational> expected{
			{0, 1}, {2, 1}, {-2, 1}, {3, 1}, {-3, 1},
			{3, 2}, {-3, 2}, {5, 2}, {-5, 2} };
		REQUIRE(points->size() == expected.size());
		for (size_t i = 0; i < expected.size(); ++i) {
			const tref p = tau::get(tau::bf,
				ba_descriptor<qlt, node_t>::point_constant(q, expected[i]));
			CHECK(pack_dense_order_compare<node_t>(q, (*points)[i], p) == 0);
		}
	}
#endif
	TEST_CASE("pack_order_compare") {
		using order = std::optional<int>;
		CHECK(pack_order_compare<node_t>(size_t{0}, tree<node_t>::_T(),
			tree<node_t>::_F()) == order{});
#ifdef TAU_PACK_HAS_BA_BV
		const size_t bv8 = ba_descriptor<bv, node_t>::type_id_for(8);
		auto value = [&](size_t v) {
			return pack_value_constant<node_t>(bv8, v);
		};
		CHECK(pack_order_compare<node_t>(bv8, value(3), value(200))
			== order{ -1 });
		CHECK(pack_order_compare<node_t>(bv8, value(200), value(200))
			== order{ 0 });
		CHECK(pack_order_compare<node_t>(bv8, value(255), value(0)) == order{ 1 });
		CHECK(pack_order_compare<node_t>(bv8, build_bf_f_type<node_t>(bv8),
			value(1)) == order{ -1 });
		CHECK_FALSE(pack_order_compare<node_t>(bv8, value(3),
			tau::build_bf_variable("x", bv8)).has_value());
		const size_t bv1 = ba_descriptor<bv, node_t>::type_id_for(1);
		CHECK(pack_order_compare<node_t>(bv1,
			pack_value_constant<node_t>(bv1, 1),
			pack_value_constant<node_t>(bv1, 0)) == order{ 1 });
		// No 64-bit limit: 2^99 lies above 2^64 - 1.
		const size_t bv100 = ba_descriptor<bv, node_t>::type_id_for(100);
		auto wide = [&](const std::string& digits) {
			return tau::get(tau::bf, tau::get_ba_constant(
				typename node_t::constant(
					make_bitvector_value(100, digits, 2)), bv100));
		};
		const tref high = wide("1" + std::string(99, '0'));
		const tref low = wide(std::string(36, '0') + std::string(64, '1'));
		CHECK(pack_order_compare<node_t>(bv100, high, low) == order{ 1 });
		CHECK(pack_order_compare<node_t>(bv100, low, high) == order{ -1 });
#endif
#ifdef TAU_PACK_HAS_BA_QLT
		const size_t q = qlt_type_id<node_t>();
		tref zero = pack_zero_constant<node_t>(q);
		tref above = pack_dense_order_between<node_t>(q, zero, nullptr);
		REQUIRE(zero != nullptr);
		REQUIRE(above != nullptr);
		CHECK(pack_order_compare<node_t>(q, zero, above) == order{ -1 });
		CHECK(pack_order_compare<node_t>(q, above, zero) == order{ 1 });
		// the type's 0 is no point of the order
		CHECK_FALSE(pack_order_compare<node_t>(q, zero,
			build_bf_f_type<node_t>(q)).has_value());
#endif
#ifdef TAU_PACK_HAS_BA_SBF
		const size_t sbf_id = tid(ba_descriptor<sbf_ba, node_t>::type_tree());
		CHECK_FALSE(pack_order_compare<node_t>(sbf_id,
			build_bf_f_type<node_t>(sbf_id),
			build_bf_t_type<node_t>(sbf_id)).has_value());
#endif
	}
	TEST_CASE("pack_term_is_domain_element") {
		// No owner: every term of a Boolean algebra is an element.
		CHECK(pack_term_is_domain_element<node_t>(size_t{0},
			tau::build_bf_variable("x", 0)));
#ifdef TAU_PACK_HAS_BA_SBF
		const size_t sbf_id = tid(ba_descriptor<sbf_ba, node_t>::type_tree());
		CHECK(pack_term_is_domain_element<node_t>(sbf_id,
			tau::build_bf_variable("x", sbf_id)));
		CHECK(pack_term_is_domain_element<node_t>(sbf_id,
			build_bf_t_type<node_t>(sbf_id)));
#endif
#ifdef TAU_PACK_HAS_BA_QLT
		// A qlt variable is a point, and so is a constant, which is one
		// rational; the typed 0 and 1 and a compound term are not.
		const size_t q = qlt_type_id<node_t>();
		const qlt one{qlt_rational(1, 1)};
		auto interned = [&](qlt v) {
			return tau::get_ba_constant(typename node_t::constant(v), q);
		};
		auto dom = [&](tref t) {
			return pack_term_is_domain_element<node_t>(q, t);
		};
		const tref x = tau::build_bf_variable("x", q);
		REQUIRE(interned(one) != nullptr);
		const tref point = tau::get(tau::bf, interned(one));
		CHECK(dom(x));
		CHECK(dom(point));
		CHECK_FALSE(dom(build_bf_f_type<node_t>(q)));
		CHECK_FALSE(dom(build_bf_t_type<node_t>(q)));
		CHECK_FALSE(dom(tau::build_bf_and(x, point)));
		// Neither an infinity nor a failed fold is a point.
		CHECK(interned(qlt{qlt_rational::make_pos_inf()}) == nullptr);
		CHECK(interned(~one) == nullptr);
#endif
	}
	TEST_CASE("pack_type_is_atomless agrees with every descriptor's flag") {
		pack_visit_all<node_t>([]<typename BA>() {
			using desc = ba_descriptor<BA, node_t>;
			const bool fold = pack_type_is_atomless<node_t>(tid(desc::type_tree()));
			CHECK(fold == desc::atomless);
		});
		CHECK_FALSE(pack_type_is_atomless<node_t>(tid(untyped_type<node_t>())));
		CHECK_FALSE(pack_type_is_atomless<node_t>(size_t{0}));
	}
	TEST_CASE("pack_type_is_non_aba_omcat agrees with every descriptor's flag") {
		pack_visit_all<node_t>([]<typename BA>() {
			using desc = ba_descriptor<BA, node_t>;
			const bool fold = pack_type_is_non_aba_omcat<node_t>(tid(desc::type_tree()));
			CHECK(fold == desc::non_aba_omcat);
		});
		CHECK_FALSE(pack_type_is_non_aba_omcat<node_t>(size_t{0}));
	}
	TEST_CASE("pack_type_output_always_satisfiable is the declared flag and nothing else") {
		pack_visit_all<node_t>([]<typename BA>() {
			using desc = ba_descriptor<BA, node_t>;
			const bool fold = pack_type_output_always_satisfiable<node_t>(tid(desc::type_tree()));
			CHECK(fold == ba_output_always_satisfiable_v<node_t, BA>);
		});
		CHECK_FALSE(pack_type_output_always_satisfiable<node_t>(size_t{0}));
	}
	TEST_CASE("pack_type_has_arith_ops short-circuits on the null type id") {
		CHECK_FALSE(pack_type_has_arith_ops<node_t>(size_t{0}));
		CHECK_FALSE(pack_type_has_arith_ops<node_t>(tid(untyped_type<node_t>())));
	}
	TEST_CASE("pack_type_has_codegen_witness is the declared capability of the owner") {
		pack_visit_all<node_t>([]<typename BA>() {
			using desc = ba_descriptor<BA, node_t>;
			const bool fold = pack_type_has_codegen_witness<node_t>(tid(desc::type_tree()));
			CHECK(fold == ba_has_codegen_witness<node_t, BA>);
		});
		CHECK_FALSE(pack_type_has_codegen_witness<node_t>(size_t{0}));
	}
	TEST_CASE("pack_omcat_qe declines a type without the theory") {
		CHECK_FALSE(pack_omcat_qe<node_t>(tid(untyped_type<node_t>()), nullptr, nullptr).has_value());
		CHECK_FALSE(pack_omcat_qe<node_t>(size_t{0}, nullptr, nullptr).has_value());
	}
	TEST_CASE("pack_omcat_qe_residual is nullptr without an owner or without the capability") {
		CHECK(pack_omcat_qe_residual<node_t>(tid(untyped_type<node_t>()), nullptr, nullptr) == nullptr);
		CHECK(pack_omcat_qe_residual<node_t>(size_t{0}, nullptr, nullptr) == nullptr);
		size_t without = 0;
		pack_visit_all<node_t>([&]<typename BA>() {
			if constexpr (!ba_has_omcat_qe_residual<node_t, BA>) {
				using desc = ba_descriptor<BA, node_t>;
				CHECK(pack_omcat_qe_residual<node_t>(tid(desc::type_tree()), nullptr, nullptr) == nullptr);
				++without;
			}
		});
#ifdef TAU_PACK_HAS_BA_SBF
		CHECK(without > 0);
#endif
	}
	TEST_CASE("pack_codegen_witness / pack_codegen_constant are empty without an owner") {
		CHECK_FALSE(pack_codegen_witness<node_t>(size_t{0}, nullptr, nullptr).has_value());
		CHECK_FALSE(pack_codegen_constant<node_t>(untyped_type<node_t>(), "1").has_value());
	}
	TEST_CASE("pack_literal_incomplete: nullopt without an owner, an answer from one") {
		CHECK_FALSE(pack_literal_incomplete<node_t>(nullptr, "1").has_value());
		CHECK_FALSE(pack_literal_incomplete<node_t>(untyped_type<node_t>(), "1").has_value());
#ifdef TAU_PACK_HAS_BA_SBF
		tref sbf_t = ba_descriptor<sbf_ba, node_t>::type_tree();
		auto complete = pack_literal_incomplete<node_t>(sbf_t, "1");
		REQUIRE(complete.has_value());
		CHECK_FALSE(*complete);
#endif
	}
	TEST_CASE("pack_type_tree round-trips every family through pack_type_family_param") {
		pack_visit_all<node_t>([]<typename BA>() {
			using desc = ba_descriptor<BA, node_t>;
			tref t = pack_type_tree<node_t>(desc::type_name);
			REQUIRE(t != nullptr);
			auto fp = pack_type_family_param<node_t>(t);
			REQUIRE(fp.has_value());
			CHECK(fp->first == std::string(desc::type_name));
		});
		CHECK(pack_type_tree<node_t>("no_such_family") == nullptr);
		CHECK_FALSE(pack_type_family_param<node_t>(untyped_type<node_t>()).has_value());
#ifdef TAU_PACK_HAS_BA_BV
		tref b8 = pack_type_tree<node_t>("bv", 8);
		REQUIRE(b8 != nullptr);
		auto fp = pack_type_family_param<node_t>(b8);
		REQUIRE(fp.has_value());
		CHECK(fp->first == "bv");
		CHECK(fp->second == std::optional<unsigned short>(8));
		// int[n]: another family of the same algebra
		tref i8 = pack_type_tree<node_t>("int", 8);
		REQUIRE(i8 != nullptr);
		CHECK(i8 != b8);
		auto ip = pack_type_family_param<node_t>(i8);
		REQUIRE(ip.has_value());
		CHECK(ip->first == "int");
		CHECK(ip->second == std::optional<unsigned short>(8));
		const size_t bid = ba_types<node_t>::id(b8);
		const size_t iid = ba_types<node_t>::id(i8);
		CHECK(pack_owner_index<node_t>(iid) == pack_owner_index<node_t>(bid));
		CHECK(pack_ends_order<node_t>(bid));
		CHECK_FALSE(pack_ends_order<node_t>(iid));
		CHECK(pack_bare_one_refusal<node_t>(bid).empty());
		CHECK_FALSE(pack_bare_one_refusal<node_t>(iid).empty());
		// bv[8] warns of a bare 1, int[8] refuses it
		CHECK_FALSE(pack_bare_one_note<node_t>(bid).empty());
		CHECK(pack_bare_one_note<node_t>(iid).empty());
		CHECK(pack_type_with_width<node_t>(iid, 9)
			== ba_types<node_t>::id(pack_type_tree<node_t>("int", 9)));
		CHECK(pack_type_of_reading<node_t>(iid, false, 8) == bid);
		CHECK(pack_type_of_reading<node_t>(bid, true, 8) == iid);
		// float[e,p]: a format with a short name and one without
		for (const char* name : { "f16", "float[8,8]" }) {
			CAPTURE(name);
			tref f = pack_type_tree<node_t>(name, 16);
			REQUIRE(f != nullptr);
			auto p = pack_type_family_param<node_t>(f);
			REQUIRE(p.has_value());
			CHECK(p->first == name);
			CHECK(p->second == std::optional<unsigned short>(16));
		}
		CHECK(pack_type_tree<node_t>("f16", 16)
			!= pack_type_tree<node_t>("float[8,8]", 16));
		CHECK(pack_type_tree<node_t>("float[8,300]", 16) == nullptr);
		CHECK(pack_type_tree<node_t>("float", 16) == nullptr);
#endif
	}
	TEST_CASE("pack_type_tree refuses a parameter for an unparameterised family") {
#ifdef TAU_PACK_HAS_BA_SBF
		CHECK(pack_type_tree<node_t>("sbf") != nullptr);
		CHECK(pack_type_tree<node_t>("sbf", 8) == nullptr);
#endif
#ifdef TAU_PACK_HAS_BA_BV
		CHECK(pack_type_tree<node_t>("bv", 8) != nullptr);
#endif
	}
	TEST_CASE("the eight comparison-hook existence folds") {
		const size_t none = tid(untyped_type<node_t>());
		CHECK_FALSE(pack_ba_type_has_wff_lt_hook<node_t>(none));
		CHECK_FALSE(pack_ba_type_has_wff_lt_hook<node_t>(size_t{0}));
#ifdef TAU_PACK_HAS_BA_BV
		const size_t bv8 = ba_descriptor<bv, node_t>::type_id_for(8);
		CHECK(pack_ba_type_has_wff_lt_hook<node_t>(bv8));
		CHECK(pack_ba_type_has_wff_nlt_hook<node_t>(bv8));
		CHECK(pack_ba_type_has_wff_lteq_hook<node_t>(bv8));
		CHECK(pack_ba_type_has_wff_nlteq_hook<node_t>(bv8));
		CHECK(pack_ba_type_has_wff_gt_hook<node_t>(bv8));
		CHECK(pack_ba_type_has_wff_ngt_hook<node_t>(bv8));
		CHECK(pack_ba_type_has_wff_gteq_hook<node_t>(bv8));
		CHECK(pack_ba_type_has_wff_ngteq_hook<node_t>(bv8));
#endif
#ifdef TAU_PACK_HAS_BA_SBF
		CHECK_FALSE(pack_ba_type_has_wff_lt_hook<node_t>(tid(ba_descriptor<sbf_ba, node_t>::type_tree())));
#endif
	}
}

TEST_SUITE("accumulating folds") {
	TEST_CASE("pack_can_solve declines a formula no BA can translate") {
		// every core caller asks pack_sat_status only after this says yes
		tref fm = parse_wff_or_fail("x = 0");
		REQUIRE(fm != nullptr);
		CHECK_FALSE(pack_can_solve<node_t>(fm));
	}
#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("pack_sat_status answers definitely for a solvable formula") {
		tref sat = parse_wff_or_fail("x = { 1 }:bv[8]");
		tref unsat = parse_wff_or_fail("x = { 0 }:bv[8] && x = { 1 }:bv[8]");
		REQUIRE(sat != nullptr);
		REQUIRE(unsat != nullptr);
		REQUIRE(pack_can_solve<node_t>(sat));
		REQUIRE(pack_can_solve<node_t>(unsat));
		CHECK(pack_sat_status<node_t>(sat) == std::optional<bool>(true));
		CHECK(pack_sat_status<node_t>(unsat) == std::optional<bool>(false));
	}

	TEST_CASE("pack_solve reports a failed bv widening, never no solution") {
		// satisfiable (x = 0); its exact width is 17
		tref fm = parse_wff_or_fail("x:bv[8] * y:bv[8] + z:bv[8] < { 200 }:bv[8]");
		REQUIRE(fm != nullptr);
		const size_t bv8 = ba_descriptor<bv, node_t>::type_id_for(8);
		const bool widening = bv_widening;
		const size_t max_width = bv_max_width;
		bv_widening = true;
		bv_max_width = 16;
		auto capped = pack_solve<node_t, solution<node_t>>(bv8, fm);
		bv_max_width = 17;
		auto fits = pack_solve<node_t, solution<node_t>>(bv8, fm);
		bv_widening = widening;
		bv_max_width = max_width;
		CHECK(capped.has_error());
		CHECK_FALSE(capped.has_value());
		REQUIRE(fits.has_value());
		CHECK(fits.value().has_value());
	}

	TEST_CASE("pack_solve hands a bv formula to bv by its type") {
		tref fm = parse_wff_or_fail("x = { 1 }:bv[8]");
		REQUIRE(fm != nullptr);
		const size_t bv8 = ba_descriptor<bv, node_t>::type_id_for(8);
		auto sol = pack_solve<node_t, solution<node_t>>(bv8, fm);
		REQUIRE(sol.has_value());
		REQUIRE(sol.value().has_value());
		CHECK(sol.value()->size() == 1);
#ifdef TAU_PACK_HAS_BA_SBF
		const size_t sbf_id = tid(ba_descriptor<sbf_ba, node_t>::type_tree());
		CHECK_FALSE(pack_solve<node_t, solution<node_t>>(sbf_id, fm)
			.value().has_value());
#endif
	}
#endif
	TEST_CASE("component-factoring switch round-trips through the pack") {
		const bool before = pack_ba_component_factoring_enabled<node_t>();
		pack_set_ba_component_factoring<node_t>(!before);
		CHECK(pack_ba_component_factoring_enabled<node_t>()
			== (tau_pack::has_tau_ba ? !before : false));
		pack_set_ba_component_factoring<node_t>(before);
	}
}

TEST_SUITE("options") {
	TEST_CASE("pack_find_ba_option finds a declared name only") {
		CHECK(pack_find_ba_option<node_t>("no_such_family-blasting")
			== nullptr);
		CHECK(pack_has_option_prefix<node_t>("ba"));
		CHECK_FALSE(pack_has_option_prefix<node_t>("no_such_family"));
#ifdef TAU_PACK_HAS_BA_BV
		const option_spec* f = pack_find_ba_option<node_t>("bv-blasting");
		REQUIRE(f != nullptr);
		CHECK(std::holds_alternative<bool>(f->fallback));
		CHECK(pack_find_ba_option<node_t>("bv-no_such_option") == nullptr);
		CHECK(pack_has_option_prefix<node_t>("bv"));
#endif
#ifdef TAU_PACK_HAS_BA_SBF
		CHECK(pack_has_option_prefix<node_t>("sbf"));
#endif
	}
	TEST_CASE("a write of a BA option moves the options generation") {
		const option_spec* f = pack_find_ba_option<node_t>(
			"ba-decision-pins");
		REQUIRE(f != nullptr);
		const size_t before = ba_options_generation.load();
		const option_value v = idni::options().value(f->name);
		REQUIRE(idni::options().set(f->name, v).has_value());
		CHECK(ba_options_generation.load() != before);
	}
#ifdef TAU_PACK_HAS_BA_NLANG
	TEST_CASE("a text option refuses a word outside its set, and the key reads masked") {
		const llm_options saved = nlang_llm_options();
		auto& repo = idni::options();
		REQUIRE(repo.set_text("nlang-provider", "openai").has_value());
		CHECK_FALSE(repo.set_text("nlang-provider", "nobody").has_value());
		CHECK(repo.get_text("nlang-provider").value() == "openai");
		REQUIRE(repo.set_text("nlang-api-key", "sk-x").has_value());
		CHECK(repo.get_text("nlang-api-key").value() == "set");
		CHECK(nlang_llm_options().api_key == "sk-x");
		nlang_llm_options() = saved;
	}
#endif
	TEST_CASE("pack_ba_option_specs names each option once") {
		const auto& specs = pack_ba_option_specs<node_t>();
		for (size_t i = 0; i < specs.size(); ++i)
			for (size_t j = i + 1; j < specs.size(); ++j)
				CHECK(specs[i].name != specs[j].name);
	}
}

TEST_SUITE("carrier ranking") {
	TEST_CASE("ba_carrier_rank is a position in the comma list, -1 when absent") {
		static_assert(ba_carrier_rank("bv,sbf,bool", "bv") == 0);
		static_assert(ba_carrier_rank("bv,sbf,bool", "sbf") == 1);
		static_assert(ba_carrier_rank("bv,sbf,bool", "bool") == 2);
		static_assert(ba_carrier_rank("bv,sbf,bool", "b") == -1);
		static_assert(ba_carrier_rank("bv,sbf,bool", "bvx") == -1);
		static_assert(ba_carrier_rank("bv", "bv") == 0);
		static_assert(ba_carrier_rank("sbf", "bv") == -1);
		CHECK(true);
	}
	TEST_CASE("pack_bool_carrier_type is a type some BA declaring can_host_bool owns") {
		tref carrier = pack_bool_carrier_type<node_t>();
		REQUIRE(carrier != nullptr);
		bool owned_by_a_host = false;
		pack_visit_all<node_t>([&]<typename BA>() {
			if constexpr (ba_can_host_bool_v<node_t, BA>)
				if (ba_descriptor<BA, node_t>::matches_type(carrier))
					owned_by_a_host = true;
		});
		CHECK(owned_by_a_host);
	}
	TEST_CASE("pack_bool_carrier_type_among keeps the candidates it is given") {
		// every candidate: the pack's carrier; none: null
		CHECK(pack_bool_carrier_type_among<node_t>(
			[]<typename BA>() { return true; })
			== pack_bool_carrier_type<node_t>());
		CHECK(pack_bool_carrier_type_among<node_t>(
			[]<typename BA>() { return false; }) == nullptr);
#ifdef TAU_PACK_HAS_BA_SBF
		// sbf alone, whatever its rank
		CHECK(pack_bool_carrier_type_among<node_t>([]<typename BA>() {
			return std::is_same_v<BA, sbf_ba>; })
			== ba_descriptor<sbf_ba, node_t>::type_tree());
#endif
	}
	TEST_CASE("formula_bool_carrier_type is the first carrier the formula holds") {
		using tau = tree<node_t>;
		tau::get_options opts{ .parse = { .start = tau::wff } };
		auto fm = [&](const char* src) {
			tref f = tau::get(src, opts).value_or(nullptr);
			REQUIRE(f != nullptr);
			return f;
		};
		// no formula, and a formula over no carrier: the pack's
		CHECK(formula_bool_carrier_type<node_t>(nullptr)
			== pack_bool_carrier_type<node_t>());
		CHECK(formula_bool_carrier_type<node_t>(trefs{})
			== pack_bool_carrier_type<node_t>());
#ifdef TAU_PACK_HAS_BA_SBF
		const tref sbf_t = ba_descriptor<sbf_ba, node_t>::type_tree();
		// over sbf alone: sbf, in a pack whose carrier is bv[1] too
		CHECK(formula_bool_carrier_type<node_t>(
			fm("(always o1[t]:sbf = o1[t-1]:sbf) && (sometimes o1[t]:sbf = 1)"))
			== sbf_t);
		// the streams built in sbf keep the choice
		CHECK(formula_bool_carrier_type<node_t>(trefs{
			fm("sometimes o1[t]:sbf = 1"), fm("always o2[t]:sbf = 0") })
			== sbf_t);
#endif
#ifdef TAU_PACK_HAS_BA_BV
		// a bitvector stream anywhere: the pack's carrier, bv[1]
		CHECK(formula_bool_carrier_type<node_t>(
			fm("always o1[t]:bv[8] = i1[t]:bv[8]"))
			== pack_bool_carrier_type<node_t>());
#ifdef TAU_PACK_HAS_BA_SBF
		CHECK(formula_bool_carrier_type<node_t>(trefs{
			fm("sometimes o1[t]:sbf = 1"), fm("always o2[t]:bv[4] = 0") })
			== pack_bool_carrier_type<node_t>());
#endif
#endif
	}
	TEST_CASE("bool_carrier_scope sets the decision's carrier and restores it") {
		CHECK(bool_carrier_type<node_t>() == pack_bool_carrier_type<node_t>());
#ifdef TAU_PACK_HAS_BA_SBF
		using tau = tree<node_t>;
		tau::get_options opts{ .parse = { .start = tau::wff } };
		tref over_sbf = tau::get("sometimes o1[t]:sbf = 1", opts)
			.value_or(nullptr);
		REQUIRE(over_sbf != nullptr);
		const tref sbf_t = ba_descriptor<sbf_ba, node_t>::type_tree();
		const size_t sbf_id = tid(sbf_t);
		{
			bool_carrier_scope<node_t> outer(over_sbf);
			CHECK(bool_carrier_type<node_t>() == sbf_t);
			{
				// an inner decision over the pack's carrier gets its own
				bool_carrier_scope<node_t> inner(
					tid(pack_bool_carrier_type<node_t>()));
				CHECK(bool_carrier_type<node_t>()
					== pack_bool_carrier_type<node_t>());
			}
			CHECK(bool_carrier_type<node_t>() == sbf_t);
			{
				// by the id a run keeps
				bool_carrier_scope<node_t> again(sbf_id);
				CHECK(bool_carrier_type<node_t>() == sbf_t);
			}
			{
				// 0 is the pack's
				bool_carrier_scope<node_t> none(size_t{ 0 });
				CHECK(bool_carrier_type<node_t>()
					== pack_bool_carrier_type<node_t>());
			}
		}
#endif
		CHECK(bool_carrier_type<node_t>() == pack_bool_carrier_type<node_t>());
	}
}

// Two algebras with options, built only to route through pack_bind_options:
// `aa` names its option with its type prefix, `bb` does not.
namespace option_packs {
struct aa {};
struct bb {};
struct good_node { using bas_tuple = std::tuple<aa>; };
struct bad_node { using bas_tuple = std::tuple<aa, bb>; };
inline size_t aa_field = 1;
inline bool bb_bound = false;
inline const idni::option_set aa_set{ {
	{ "aa-limit", "aa", std::size_t{ 1 }, "a limit of aa" } } };
inline const idni::option_set bb_set{ {
	{ "width-max", "bb", std::size_t{ 1 }, "a limit of bb" } } };

// The first node of @p rep that carries the text attr @p lbl.
inline std::optional<std::string> attr_text(const report& rep,
	idni::int_t lbl)
{
	for (const auto& n : rep.nodes())
		if (auto t = node_attr_text(rep, n, lbl)) return t;
	return std::nullopt;
}
}

namespace idni::tau_lang {
template <typename Node>
struct ba_descriptor<option_packs::aa, Node> {
	static constexpr const char* type_name = "aa";
	static const option_set& declared_options() {
		return option_packs::aa_set;
	}
	static result<void> bind_options(options_repository& repo) {
		return repo.bind("aa-limit", option_packs::aa_field);
	}
};
template <typename Node>
struct ba_descriptor<option_packs::bb, Node> {
	static constexpr const char* type_name = "bb";
	static const option_set& declared_options() {
		return option_packs::bb_set;
	}
	static result<void> bind_options(options_repository&) {
		option_packs::bb_bound = true;
		return result<void>{};
	}
};
}

TEST_SUITE("pack_bind_options") {
	using namespace option_packs;
	using idni::options_repository;

	TEST_CASE("the configured pack binds on a fresh repository") {
		options_repository repo;
		CHECK(pack_bind_options<node_t>(repo).has_value());
	}

	TEST_CASE("an option with its type prefix is declared and bound") {
		options_repository repo;
		REQUIRE(pack_bind_options<good_node>(repo).has_value());
		REQUIRE(repo.find("aa-limit"));
		const size_t saved = aa_field;
		CHECK(repo.set_text("aa-limit", "7").has_value());
		CHECK(aa_field == 7);
		aa_field = saved;
	}

	TEST_CASE("an option without its type prefix stops the fold") {
		options_repository repo;
		bb_bound = false;
		auto r = pack_bind_options<bad_node>(repo);
		REQUIRE_FALSE(r.has_value());
		CHECK(report_has_code(r.report(), code::invalid_argument));
		CHECK(attr_text(r.report(), idni::tau_lang::label::name) == "width-max");
		CHECK(attr_text(r.report(), idni::tau_lang::label::type_name) == "bb");
		CHECK(attr_text(r.report(), idni::tau_lang::label::expected) == "bb-width-max");
		// aa comes first in the pack and is bound; bb is neither
		// declared nor bound
		CHECK(repo.find("aa-limit"));
		CHECK_FALSE(repo.find("width-max"));
		CHECK_FALSE(bb_bound);
	}
}
