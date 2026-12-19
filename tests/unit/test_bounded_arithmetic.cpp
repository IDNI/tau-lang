// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "bounded_arithmetic.h"

namespace {

struct operands {
	size_t type;
	explicit operands(unsigned short width) : type(ba_descriptor<bv, node_t>::type_id_for(width)) {}
	tref input(const std::string& name) const {
		return tau::build_in_var_at_t(tau::build_var_name(name), type);
	}
	tref a = input("i1"), b = input("i2"), d = input("i3"),
		q = input("i4"), rem = input("i5");

	bool evaluate(tref form, std::map<tref, tref> values) const {
		auto f = api<node_t>::substitute(form, values);
		REQUIRE(f.has_value());
		if (f.value() == tau::_T()) return true;
		if (f.value() == tau::_F()) return false;
		INFO("ground formula " << tau::get(f.value()));
		auto decision = pack_decide_closed<node_t>(type, f.value());
		REQUIRE(decision.has_value());
		return *decision;
	}
	tref val(size_t n) const { return pack_value_constant<node_t>(type, n); }
};

} // namespace

TEST_SUITE("Bounded arithmetic") {
	TEST_CASE("unsigned product uses all carrier bits") {
		operands x(8);
		auto square = build_bounded_product<node_t>(4, x.a, x.a, x.q);
		REQUIRE(square.has_value());
		CHECK(x.evaluate(square.value(), {{x.a, x.val(15)}, {x.q, x.val(225)}}));
		CHECK_FALSE(x.evaluate(square.value(), {{x.a, x.val(15)}, {x.q, x.val(1)}}));
		auto r = build_bounded_product<node_t>(4, x.a, x.b, x.q);
		REQUIRE(r.has_value());
		CHECK(x.evaluate(r.value(), {{x.a, x.val(15)}, {x.b, x.val(15)}, {x.q, x.val(225)}}));
		CHECK_FALSE(x.evaluate(r.value(), {{x.a, x.val(16)}, {x.b, x.val(16)}, {x.q, x.val(0)}}));
	}

	TEST_CASE("remainder and distance to a multiple") {
		operands x(8);
		for (auto mode : { quotient_rounding::down, quotient_rounding::up }) {
			auto r = build_bounded_division<node_t>(4, x.a, x.b, x.d, x.q, x.rem, mode);
			REQUIRE(r.has_value());
			auto accepts = [&](size_t a, size_t b, size_t d, size_t q, size_t s) {
				return x.evaluate(r.value(), {{x.a, x.val(a)}, {x.b, x.val(b)},
					{x.d, x.val(d)}, {x.q, x.val(q)}, {x.rem, x.val(s)}});
			};
			CHECK(accepts(5, 4, 7, 2, 6) == (mode == quotient_rounding::down));
			CHECK(accepts(5, 4, 7, 3, 1) == (mode == quotient_rounding::up));
			CHECK(accepts(0, 15, 1, 0, 0));
			CHECK(accepts(15, 15, 15, 15, 0));
			CHECK_FALSE(accepts(0, 1, 0, 0, 0));
			CHECK_FALSE(accepts(12, 1, 4, mode == quotient_rounding::up ? 4 : 2, 4));
			CHECK_FALSE(accepts(4, 4, 1, 16, 0));
			CHECK_FALSE(accepts(16, 16, 1, 0, 0));
		}
	}

	TEST_CASE("rounded quotient without a residual input") {
		operands x(8);
		for (auto mode : { quotient_rounding::down, quotient_rounding::up }) {
			auto r = build_bounded_quotient<node_t>(4, x.a, x.b, x.d, x.q, mode);
			REQUIRE(r.has_value());
			auto accepts = [&](size_t a, size_t b, size_t d, size_t q) {
				return x.evaluate(r.value(), {{x.a, x.val(a)}, {x.b, x.val(b)},
					{x.d, x.val(d)}, {x.q, x.val(q)}});
			};
			CHECK(accepts(5, 4, 7, 2) == (mode == quotient_rounding::down));
			CHECK(accepts(5, 4, 7, 3) == (mode == quotient_rounding::up));
			CHECK(accepts(15, 15, 15, 15));
			CHECK(accepts(0, 15, 1, 0));
			CHECK_FALSE(accepts(0, 0, 0, 0));
			CHECK_FALSE(accepts(12, 1, 4, 2));
			CHECK_FALSE(accepts(12, 1, 4, 4));
			CHECK_FALSE(accepts(15, 15, 15, 0));
			CHECK_FALSE(accepts(0, 0, 15, 15));
			CHECK_FALSE(accepts(16, 1, 2, 8));
			CHECK_FALSE(accepts(1, 16, 2, 8));
			CHECK_FALSE(accepts(0, 0, 16, 0));
			CHECK_FALSE(accepts(4, 4, 1, 16));
		}
	}

	TEST_CASE("quotient at the minimum carrier width with aliased factors") {
		operands x(224);
		auto d = tau::build_bf_sub(tau::build_bf_shl(x.val(1), x.val(112)), x.val(1));
		auto a = tau::build_bf_sub(d, x.val(1));
		// (d - 1)^2 = (d - 2)d + 1.
		for (auto mode : { quotient_rounding::down, quotient_rounding::up }) {
			auto r = build_bounded_quotient<node_t>(112, x.a, x.a, x.d, x.q, mode);
			REQUIRE(r.has_value());
			CHECK(x.evaluate(r.value(), {{x.a, a}, {x.d, d}, {x.q, a}})
				== (mode == quotient_rounding::up));
			CHECK(x.evaluate(r.value(), {{x.a, a}, {x.d, d},
				{x.q, tau::build_bf_sub(a, x.val(1))}}) == (mode == quotient_rounding::down));
		}
	}

	TEST_CASE("bind a divisor to the same inputs as the numerator") {
		operands x(8);
		auto remaining = x.input("i6");
		auto diff = build_bounded_difference<node_t>(4, x.d, x.b, remaining);
		auto up = build_bounded_division<node_t>(4, x.a, x.b, remaining,
			x.q, x.rem, quotient_rounding::up);
		REQUIRE(diff.has_value());
		REQUIRE(up.has_value());
		auto check = tau::build_wff_and(diff.value(), up.value());
		auto accepts = [&](size_t before, size_t divisor, size_t q, size_t r) {
			return x.evaluate(check, {{x.a, x.val(5)}, {x.b, x.val(4)},
				{x.d, x.val(before)}, {remaining, x.val(divisor)},
				{x.q, x.val(q)}, {x.rem, x.val(r)}});
		};
		CHECK(accepts(11, 7, 3, 1));
		CHECK_FALSE(accepts(11, 5, 4, 0));
		CHECK_FALSE(accepts(4, 0, 0, 0));
		CHECK_FALSE(accepts(3, 255, 1, 235));
		CHECK_FALSE(accepts(16, 12, 2, 4));
	}

	TEST_CASE("exclusive bound above the host word size") {
		operands x(256);
		auto up = build_bounded_division<node_t>(112, x.a, x.b, x.d, x.q,
			x.rem, quotient_rounding::up);
		REQUIRE(up.has_value());
		auto bound = tau::build_bf_shl(x.val(1), x.val(112));
		auto d = tau::build_bf_sub(bound, x.val(1));
		auto a = tau::build_bf_sub(d, x.val(1));
		// (d - 1)^2 = (d - 2)d + 1, so both quotient and slack equal d - 1.
		CHECK(x.evaluate(up.value(), {{x.a, a}, {x.b, a}, {x.d, d},
			{x.q, a}, {x.rem, a}}));
		CHECK_FALSE(x.evaluate(up.value(), {{x.a, a}, {x.b, a}, {x.d, d},
			{x.q, a}, {x.rem, x.val(1)}}));
	}

	TEST_CASE("invalid signatures produce a diagnostic") {
		operands x(8), y(16);
		auto name = tau::build_var_name(std::string("i6"));
		for (auto arg : { y.a, x.val(1), tau::build_out_var_at_t(name, x.type),
				tau::build_in_var_at_t_minus(name, 1, x.type),
				tau::build_in_var_at_n(name, 0, x.type) })
			CHECK(build_bounded_product<node_t>(4, x.a, arg, x.q).has_error());
		for (auto arg : { tref{}, y.a, x.val(1),
				tau::build_in_var_at_t_minus(name, 1, x.type) })
			CHECK(build_bounded_quotient<node_t>(4, x.a, x.b, arg, x.q,
				quotient_rounding::up).has_error());
		CHECK(build_bounded_quotient<node_t>(5, x.a, x.b, x.d, x.q,
			quotient_rounding::up).has_error());
		CHECK(build_bounded_quotient<node_t>(4, x.a, x.b, x.d, x.q,
			static_cast<quotient_rounding>(9)).has_error());
		CHECK(build_bounded_product<node_t>(4, nullptr, x.b, x.q).has_error());
		CHECK(build_bounded_division<node_t>(4, x.a, x.b, x.d,
			x.q, nullptr, quotient_rounding::up).has_error());
		CHECK(build_bounded_division<node_t>(4, x.a, x.b, x.d,
			x.q, x.rem, static_cast<quotient_rounding>(9)).has_error());
		{
			bool enabled = bv_widening;
			bv_widening = true;
			auto attempt = build_bounded_product<node_t>(4, x.a, x.b, x.q);
			bv_widening = enabled;
			CHECK(attempt.has_error());
		}
		for (size_t bits : { size_t{0}, size_t{5}, SIZE_MAX })
			CHECK(build_bounded_product<node_t>(bits, x.a, x.b, x.q).has_error());
	}
}
