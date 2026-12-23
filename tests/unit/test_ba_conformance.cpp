// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// What every Boolean algebra of the configured pack must satisfy, checked
// against the pack itself rather than against a list of algebras.
//
// test_ba_descriptor_pack.cpp proves a descriptor compiles; this proves it
// behaves. It folds over node_t::bas_tuple, so an algebra joins simply by being
// in TAU_BAS -- including one registered from outside the source tree, which
// otherwise has no runtime coverage at all. It declares no requirement in
// tests/CMakeLists.txt for the same reason: it must build in every pack.
//
// The laws run over the two constants a descriptor hands out, its literal one
// and zero. That is a two-element sublattice -- enough to catch a descriptor
// wired to the wrong predicate, not enough to test an algebra's theory, which
// stays with its own suite.

#include <algorithm>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "test_init.h"
#include "tau.h"

using namespace idni::tau_lang;

using node_t = tau_pack::node_t;
using tau = tree<node_t>;

namespace {

// A constant parsed from the descriptor's own literal, or nothing when the
// literal does not round-trip through parse().
template <typename BA>
std::optional<BA> parsed_literal(const std::string& src, tref type) {
	auto c = ba_descriptor<BA, node_t>::parse(src, type);
	if (!c.has_value()) return std::nullopt;
	if (!std::holds_alternative<BA>(c->first)) return std::nullopt;
	return std::get<BA>(c->first);
}

template <typename BA>
void check_type_system() {
	using desc = ba_descriptor<BA, node_t>;
	tref type = desc::type_tree();
	REQUIRE(type != nullptr);
	CHECK(std::string(desc::type_name).size() > 0);
	CHECK(desc::matches_type(type));
	CHECK(desc::matches_type(type));
	// the name inside the type tree is the descriptor's own
	CHECK(tau::get(type)[0].get_string() == std::string(desc::type_name));

	// a parameterized algebra round-trips its parameter; an unparameterized
	// one declares none of the trio and type_tree() is its only type
	if constexpr (ba_has_type_tree_for<node_t, BA>)
		if (auto param = desc::type_param(type); param)
			CHECK(desc::type_tree_for(param.value()) == type);
	CHECK(desc::owns_type(ba_types<node_t>::id(type)));
}

template <typename BA>
void check_literals_and_predicates() {
	using desc = ba_descriptor<BA, node_t>;
	tref type = desc::type_tree();
	// A type whose values are the points of an order (qlt) is no Boolean
	// algebra: its 0 and 1 are two distinct points, read back as such.
	if constexpr (desc::non_aba_omcat) {
		auto one = parsed_literal<BA>(desc::literal_one(type), type);
		auto zero = parsed_literal<BA>(desc::literal_zero(type), type);
		REQUIRE(one.has_value());
		REQUIRE(zero.has_value());
		CHECK_FALSE(one.value() == zero.value());
		CHECK_FALSE(desc::is_one(one.value()).value());
		CHECK_FALSE(desc::is_zero(zero.value()).value());
		return;
	}
	const std::string one_src = desc::literal_one(type);
	const std::string zero_src = desc::literal_zero(type);
	CHECK(one_src.size() > 0);
	CHECK(zero_src.size() > 0);
	CHECK(one_src != zero_src);

	auto one = parsed_literal<BA>(one_src, type);
	auto zero = parsed_literal<BA>(zero_src, type);
	REQUIRE(one.has_value());
	REQUIRE(zero.has_value());

	CHECK(desc::is_one(one.value()).value());
	CHECK(desc::is_zero(zero.value()).value());
	CHECK_FALSE(desc::is_zero(one.value()).value());
	CHECK_FALSE(desc::is_one(zero.value()).value());
	CHECK(desc::is_closed(one.value()).value());
	CHECK(desc::is_closed(zero.value()).value());
	// syntactic is the stronger claim of the two
	if (desc::is_syntactic_one(one.value()))
		CHECK(desc::is_one(one.value()).value());
	if (desc::is_syntactic_zero(zero.value()))
		CHECK(desc::is_zero(zero.value()).value());

	// what every alternative of the constants variant owes generic core
	CHECK(one.value() == true);
	CHECK(zero.value() == false);
	std::stringstream so, sz;
	so << one.value();
	sz << zero.value();
	CHECK(so.str().size() > 0);
	CHECK(sz.str().size() > 0);
}

// A constant a generated program holds as text is the same constant there.
template <typename BA>
void check_codegen_constants() {
	if constexpr (ba_has_codegen_constant<node_t, BA>) {
		using desc = ba_descriptor<BA, node_t>;
		tref type = desc::type_tree();
		for (const std::string& src
			: { desc::literal_one(type), desc::literal_zero(type) })
		{
			CAPTURE(src);
			auto x = parsed_literal<BA>(src, type);
			REQUIRE(x.has_value());
			auto text = desc::codegen_constant_text(x.value());
			REQUIRE(text.has_value());
			REQUIRE(text.value().has_value());
			auto read = desc::codegen_constant(type, *text.value());
			REQUIRE(read.has_value());
			CHECK(*read == x.value());
		}
	}
}

// The laws below compare values, and comparison is where an algebra backed by
// an external oracle leaves the process -- so an algebra declaring uses_oracle
// sits them out.
template <typename BA>
void check_boolean_laws() {
	using desc = ba_descriptor<BA, node_t>;
	// the points of an order (qlt) obey no Boolean law
	if constexpr (desc::non_aba_omcat) return;
	tref type = desc::type_tree();
	auto one_opt = parsed_literal<BA>(desc::literal_one(type), type);
	auto zero_opt = parsed_literal<BA>(desc::literal_zero(type), type);
	REQUIRE(one_opt.has_value());
	REQUIRE(zero_opt.has_value());
	const BA one = one_opt.value(), zero = zero_opt.value();

	// An algebra's operators may build a term rather than evaluate one -- bv is
	// a cvc5::Term, compared structurally -- so the laws are stated the way
	// core relies on them: equal after normalization.
	auto eq = [](const BA& a, const BA& b) {
		auto na = desc::normalize(a);
		auto nb = desc::normalize(b);
		REQUIRE(na.has_value());
		REQUIRE(nb.has_value());
		return na.value() == nb.value();
	};
	CHECK(eq(~one, zero));
	CHECK(eq(~zero, one));
	CHECK(eq(one & one, one));
	CHECK(eq(one | one, one));
	CHECK(eq(one & zero, zero));
	CHECK(eq(one | zero, one));
	CHECK(eq(one ^ one, zero));
	CHECK(eq(one & ~one, zero));
	CHECK(eq(one | ~one, one));
	CHECK(eq(~~one, one));
	// De Morgan over the pair
	CHECK(eq(~(one & zero), ~one | ~zero));
	CHECK(eq(~(one | zero), ~one & ~zero));

	// equal values hash equally
	CHECK(std::hash<BA>{}(one) == std::hash<BA>{}(one));

	// normalization fixes what is already normal
	auto n_one = desc::normalize(one);
	REQUIRE(n_one.has_value());
	CHECK(n_one.value() == one);
	auto n_zero = desc::normalize(zero);
	REQUIRE(n_zero.has_value());
	CHECK(n_zero.value() == zero);
	auto n_one_again = desc::normalize(n_one.value());
	REQUIRE(n_one_again.has_value());
	CHECK(n_one_again.value() == n_one.value());
}

// ── Optional capabilities ────────────────────────────────────────────────────
//
// Every block below is probed with the capability concepts of ba_descriptor.h
// and never by name, the way ba_pack_traits.h dispatches. A block that no algebra of the
// configured pack implements compiles to nothing, which is the point: the empty
// case is what a reduced pack exercises.

// Classification is a law, not a convention: an algebra is a Boolean algebra or
// an omega-categorical non-BA theory, never both. The folds core actually asks
// must agree with what the descriptor declares -- that seam is the whole point
// of a capability, and nothing else checks it.
template <typename BA>
void check_classification() {
	using desc = ba_descriptor<BA, node_t>;
	const size_t ba_type = ba_types<node_t>::id(desc::type_tree());

	static_assert(!(desc::atomless && desc::non_aba_omcat),
		"a BA is atomless or non-ABA omcat, never both");
	static_assert(!(desc::atomless && ba_has_modular_bits<node_t, BA>),
		"a finite BA has atoms");

	// doctest cannot decompose && inside its macros, so a predicate compared
	// here is named first rather than written inline
	const bool omcat_fold = pack_type_is_non_aba_omcat<node_t>(ba_type);
	CHECK(omcat_fold == desc::non_aba_omcat);

	constexpr bool declares_arith = ba_arith_ops_v<node_t, BA>;
	const bool arith_fold = pack_type_has_arith_ops<node_t>(ba_type);
	CHECK(arith_fold == declares_arith);

	// every other owner-gated fold answers exactly what the descriptor
	// declares, so an algebra cannot declare a capability core never sees
	const bool atomless_fold = pack_type_is_atomless<node_t>(ba_type);
	CHECK(atomless_fold == desc::atomless);
	const bool finite_fold = pack_type_is_finite<node_t>(ba_type);
	CHECK(finite_fold == ba_has_modular_bits<node_t, BA>);
	const bool oas_fold = pack_type_output_always_satisfiable<node_t>(ba_type);
	CHECK(oas_fold == ba_output_always_satisfiable_v<node_t, BA>);
	const bool witness_fold = pack_type_has_codegen_witness<node_t>(ba_type);
	CHECK(witness_fold == ba_has_codegen_witness<node_t, BA>);
	const bool zero_fold = pack_zero_constant<node_t>(ba_type) != nullptr;
	CHECK(zero_fold == ba_has_zero_constant<node_t, BA>);
	const bool value_fold = pack_value_constant<node_t>(ba_type, 0) != nullptr;
	CHECK(value_fold == ba_has_value_constant<node_t, BA>);
	const bool literal_fold =
		pack_literal_incomplete<node_t>(desc::type_tree(), "").has_value();
	CHECK(literal_fold == ba_has_literal_incomplete<node_t, BA>);
	const bool modular_fold = pack_modular_width<node_t>(ba_type) > 0;
	CHECK(modular_fold == ba_has_modular_bits<node_t, BA>);
}

// Atomlessness is the claim that between any two distinct elements a third
// exists; splitter is its constructive witness, so an algebra declaring the
// first owes a working second. Comparison-based, so an oracle-backed algebra
// sits it out.
template <typename BA>
void check_splitter() {
	using desc = ba_descriptor<BA, node_t>;
	if constexpr (!desc::atomless) return;
	else {
		tref type = desc::type_tree();
		auto one_opt = parsed_literal<BA>(desc::literal_one(type), type);
		auto zero_opt = parsed_literal<BA>(desc::literal_zero(type), type);
		REQUIRE(one_opt.has_value());
		REQUIRE(zero_opt.has_value());
		const BA one = one_opt.value(), zero = zero_opt.value();
		auto eq = [](const BA& a, const BA& b) {
			auto na = desc::normalize(a);
			auto nb = desc::normalize(b);
			REQUIRE(na.has_value());
			REQUIRE(nb.has_value());
			return na.value() == nb.value();
		};

		for (auto st : { splitter_type::lower, splitter_type::middle,
				splitter_type::upper })
		{
			auto split_r = desc::splitter(one, st);
			REQUIRE(split_r.has_value());
			auto norm_r = desc::normalize(split_r.value());
			REQUIRE(norm_r.has_value());
			const BA y = norm_r.value();
			// a proper sub-element: neither endpoint, and below one
			CHECK_FALSE(eq(y, zero));
			CHECK_FALSE(eq(y, one));
			CHECK(eq(y | one, one));
			CHECK(eq(y & one, y));
		}

		tref s = desc::splitter_one(type);
		CHECK(s != nullptr);
	}
}

// A modular algebra reads back the digits of every constant it builds, at
// each width it has; an unparameterized one has its own width only. It reads
// its one as every atom and its zero as none, whichever shape core gives the
// constant (a canonicalized one is a typed bf_t).
template <typename BA>
void check_modular_bits() {
	using desc = ba_descriptor<BA, node_t>;
	if constexpr (ba_has_modular_bits<node_t, BA>) {
		tref type = desc::type_tree();
		const size_t ba_type = ba_types<node_t>::id(type);
		const size_t width = desc::modular_width(ba_type);
		REQUIRE(width > 0);
		auto one = parsed_literal<BA>(desc::literal_one(type), type);
		auto zero = parsed_literal<BA>(desc::literal_zero(type), type);
		REQUIRE(one.has_value());
		REQUIRE(zero.has_value());
		auto read = [&](const BA& x) {
			return desc::modular_bits(ba_type, tau::get(tau::bf,
				tau::get_ba_constant(typename node_t::constant(x),
					ba_type)));
		};
		using bits_t = std::optional<std::string>;
		CHECK(read(one.value()) == bits_t{ std::string(width, '1') });
		CHECK(read(zero.value()) == bits_t{ std::string(width, '0') });

		std::vector<size_t> types{ ba_type };
		if constexpr (ba_has_type_tree_for<node_t, BA>) {
			constexpr unsigned short widths[] = { 1, 8, 64, 65, 128 };
			for (unsigned short w : widths) {
				const size_t t = ba_types<node_t>::id(desc::type_tree_for(w));
				CHECK(desc::modular_width(t) == w);
				types.push_back(t);
			}
		}
		for (size_t t : types) {
			const size_t n = desc::modular_width(t);
			INFO("width ", n);
			REQUIRE(n > 0);
			std::string alternating(n, '0');
			for (size_t i = 0; i < n; i += 2) alternating[i] = '1';
			std::string ends(n, '0');
			ends.front() = ends.back() = '1';
			for (const std::string& bits : { std::string(n, '0'),
				std::string(n, '1'), alternating, ends })
			{
				tref c = pack_modular_constant<node_t>(t, bits);
				REQUIRE(c != nullptr);
				CHECK(desc::modular_bits(t, c)
					== std::optional<std::string>{ bits });
				CHECK(pack_modular_bits<node_t>(t, c)
					== std::optional<std::string>{ bits });
			}
			CHECK(desc::modular_constant(t, std::string(n + 1, '0'))
				== nullptr);
		}
	}
}

// A variable denotes a value of its own type in every algebra, and in one
// that does not declare the capability every term does.
template <typename BA>
void check_domain_elements() {
	using desc = ba_descriptor<BA, node_t>;
	tref type = desc::type_tree();
	const size_t ba_type = ba_types<node_t>::id(type);
	CHECK(pack_term_is_domain_element<node_t>(ba_type,
		tau::build_bf_variable("x", ba_type)));
	if constexpr (!ba_has_term_is_domain_element<node_t, BA>) {
		auto one = parsed_literal<BA>(desc::literal_one(type), type);
		REQUIRE(one.has_value());
		CHECK(pack_term_is_domain_element<node_t>(ba_type,
			tau::get(tau::bf, tau::get_ba_constant(
				typename node_t::constant(one.value()), ba_type))));
	}
}

// The constant a term carries, located rather than indexed: how deeply a
// builder wraps it is not part of any contract. Empty when the term carries
// none, which is the ordinary case for a canonicalized zero or one.
template <typename BA>
std::optional<BA> constant_of(tref n) {
	if (n == nullptr) return std::nullopt;
	tref cn = tau::get(n).find_top(
		[](tref x) { return is<node_t>(x, tau::ba_constant); });
	if (cn == nullptr) return std::nullopt;
	auto c = tau::get(cn).get_ba_constant();
	if (!std::holds_alternative<BA>(c)) return std::nullopt;
	return std::get<BA>(c);
}

// What a term-producing capability owes: what it hands back must read back as
// the same value.
//
// The shape it hands back varies and that is core's business, not the
// algebra's: a syntactically zero or one constant is canonicalized into a
// *typed* bf_f/bf_t (hooks_bf.tmpl.h, cte), so bv's zero carries no ba_constant
// at all while qlt's {0} -- not qlt's zero, a dense linear order having no
// bottom -- stays one. serialize_constant renders both as the type's own
// literal, so the round trip is one statement covering both.
template <typename BA>
void check_term_round_trip(tref term, size_t ba_type, tref type) {
	using desc = ba_descriptor<BA, node_t>;
	using tt = typename tau::traverser;

	std::stringstream ss;
	auto ser = serialize_constant<node_t>(ss, term, ba_type);
	REQUIRE(ser.has_value());
	REQUIRE(ser.value());
	const std::string src = ss.str();
	REQUIRE(src.size() > 0);

	auto back = parsed_literal<BA>(src, type);
	REQUIRE(back.has_value());

	if (auto carried = constant_of<BA>(term)) {
		auto nb = desc::normalize(back.value());
		auto nc = desc::normalize(carried.value());
		REQUIRE(nb.has_value());
		REQUIRE(nc.has_value());
		CHECK(nb.value() == nc.value());
	}
	else if (tt(term) | tau::bf_f) CHECK(desc::is_zero(back.value()).value());
	else if (tt(term) | tau::bf_t) CHECK(desc::is_one(back.value()).value());
}

// zero_constant is the term core initializes an output of this type to
// (interpreter.tmpl.h, emit_default_zero), which for an algebra with no bottom
// is not its zero -- so what is asserted is the round trip, not the value.
template <typename BA>
void check_constant_builders() {
	using desc = ba_descriptor<BA, node_t>;
	tref type = desc::type_tree();
	const size_t ba_type = ba_types<node_t>::id(type);

	// a point type's splitter_one is a value of the type, not a set (qlt)
	if constexpr (desc::non_aba_omcat) {
		auto s = constant_of<BA>(desc::splitter_one(type));
		REQUIRE(s.has_value());
		if constexpr (requires { tau_constant_is_value(s.value()); })
			CHECK(tau_constant_is_value(s.value()));
	}

	if constexpr (ba_has_zero_constant<node_t, BA>) {
		tref zt = desc::zero_constant(ba_type);
		REQUIRE(zt != nullptr);
		CHECK(is<node_t>(zt, tau::bf));
		if (auto z = constant_of<BA>(zt)) CHECK(desc::is_closed(z.value()).value());
		check_term_round_trip<BA>(zt, ba_type, type);
	}

	if constexpr (ba_has_value_constant<node_t, BA>) {
		tref vt = desc::value_constant(ba_type, 0);
		REQUIRE(vt != nullptr);
		CHECK(is<node_t>(vt, tau::bf));
		if (auto v = constant_of<BA>(vt)) CHECK(desc::is_closed(v.value()).value());
		check_term_round_trip<BA>(vt, ba_type, type);
	}
}

// Points that only equality compares: every point asked for is new, whichever
// were given before, and the first two are the typed 0 and 1 of core.
template <typename BA>
void check_fresh_points() {
	using desc = ba_descriptor<BA, node_t>;
	if constexpr (ba_has_fresh_point<node_t, BA>) {
		static_assert(desc::non_aba_omcat);
		static_assert(!ba_has_dense_order<node_t, BA>);
		tref type = desc::type_tree();
		const size_t ba_type = ba_types<node_t>::id(type);
		std::vector<BA> values;
		trefs used;
		for (size_t i = 0; i < 300; ++i) {
			tref p = desc::fresh_point(ba_type, used);
			REQUIRE(p != nullptr);
			auto v = constant_of<BA>(p);
			REQUIRE(v.has_value());
			CHECK(tau_constant_is_value(v.value()));
			CHECK(std::ranges::find(values, v.value()) == values.end());
			check_term_round_trip<BA>(p, ba_type, type);
			values.push_back(v.value());
			used.push_back(p);
		}
		// the least one, so a point that is given back comes again
		used.erase(used.begin() + 7);
		CHECK(constant_of<BA>(desc::fresh_point(ba_type, used)) == values[7]);
		CHECK(parsed_literal<BA>(desc::literal_zero(type), type) == values[0]);
		CHECK(parsed_literal<BA>(desc::literal_one(type), type) == values[1]);
		CHECK(desc::fresh_point(ba_type,
			{ tau::build_bf_variable("x", ba_type) }) == nullptr);
	}
}

// What an algebra says a constant of its type is: a refused text is answered
// with it, so an example it gives (`... such as X`), and both ends of a range
// (`... from A to B`), are constants the algebra reads.
template <typename BA>
void check_constant_form() {
	using desc = ba_descriptor<BA, node_t>;
	if constexpr (ba_has_constant_form<node_t, BA>) {
		tref type = desc::type_tree();
		const std::string form = desc::constant_form(type);
		CAPTURE(form);
		CHECK_FALSE(form.empty());
		auto after = [&form](std::string_view mark, std::string_view end) {
			const size_t b = form.find(mark);
			if (b == std::string::npos) return std::string();
			const std::string rest = form.substr(b + mark.size());
			return rest.substr(0, rest.find(end));
		};
		std::vector<std::string> read{ after(" such as ", ", or ") };
		if (const std::string low = after(" from ", " to "); !low.empty()) {
			read.push_back(low);
			// a wide type spells its last number as a power
			if (const std::string high = after(" to ", " ");
				!high.starts_with("2^")) read.push_back(high);
		}
		for (const std::string& text : read) if (!text.empty()) {
			CAPTURE(text);
			CHECK(parsed_literal<BA>(text, type).has_value());
		}
		// the pack answers with the form that the algebra of the type gives
		CHECK(pack_constant_form<node_t>(type) == form);
	}
}

// How an algebra renders, when its own operator<< is not what Tau should print,
// and whether the algebra offered as the Boolean carrier can really carry one.
template <typename BA>
void check_rendering() {
	using desc = ba_descriptor<BA, node_t>;
	tref type = desc::type_tree();

	if constexpr (ba_has_print_constant<node_t, BA>) {
		auto one = parsed_literal<BA>(desc::literal_one(type), type);
		auto zero = parsed_literal<BA>(desc::literal_zero(type), type);
		REQUIRE(one.has_value());
		REQUIRE(zero.has_value());
		std::ostringstream po, pz;
		desc::print_constant(po, one.value());
		desc::print_constant(pz, zero.value());
		CHECK(po.str().size() > 0);
		CHECK(pz.str().size() > 0);
		CHECK(po.str() != pz.str());
	}

	if constexpr (ba_can_host_bool_v<node_t, BA>) {
		// a carrier must offer value_constant, the capability core's flag
		// output path resolves through
		CHECK(ba_has_value_constant<node_t, BA>);

		// the carrier's own type, which need not be type_tree()
		tref carrier = type;
		if constexpr (ba_has_bool_carrier_type<node_t, BA>)
			carrier = desc::bool_carrier_type();
		REQUIRE(carrier != nullptr);
		// a carrier must render and parse back a plain 1 and 0
		auto one = parsed_literal<BA>(desc::literal_one(carrier), carrier);
		auto zero = parsed_literal<BA>(desc::literal_zero(carrier), carrier);
		REQUIRE(one.has_value());
		REQUIRE(zero.has_value());
		CHECK(desc::is_one(one.value()).value());
		CHECK(desc::is_zero(zero.value()).value());
	}
}

// Each option of an algebra is named `<prefix>-<name>`, the rule
// pack_bind_options enforces at start.
template <typename BA>
void check_options() {
	using desc = ba_descriptor<BA, node_t>;
	if constexpr (ba_has_options<node_t, BA>) {
		const std::string prefix = ba_option_prefix<node_t, BA>();
		for (const auto& spec : desc::declared_options().options) {
			INFO(std::string{ "option " }, spec.name);
			CHECK(spec.name.starts_with(prefix + "-"));
		}
	}
}

// An algebra's decision for linear content agrees with its closed decision,
// on an alternation each way over its own type.
template <typename BA>
void check_closed_decisions() {
	if constexpr (ba_has_closed_linear_decision<node_t, BA>) {
		const size_t t = ba_types<node_t>::id(
			ba_descriptor<BA, node_t>::type_tree());
		const tref eq = tau::build_bf_eq(tau::build_bf_variable("x", t),
			tau::build_bf_variable("y", t));
		const tref x = tau::build_variable("x", t);
		const tref y = tau::build_variable("y", t);
		for (tref f : { tau::build_wff_all(x, tau::build_wff_ex(y, eq)),
			tau::build_wff_ex(x, tau::build_wff_all(y, eq)) })
		{
			auto linear = pack_decide_closed<node_t>(t, f,
				closed_decision::linear);
			auto plain = pack_decide_closed<node_t>(t, f);
			CHECK_FALSE(linear.has_error());
			CHECK_FALSE(plain.has_error());
			CHECK(std::move(linear).value_or(std::nullopt)
				== std::move(plain).value_or(std::nullopt));
		}
	}
}

template <typename BA>
void check_ba() {
	using desc = ba_descriptor<BA, node_t>;
	SUBCASE(desc::type_name) {
		check_type_system<BA>();
		check_literals_and_predicates<BA>();
		check_classification<BA>();
		check_constant_builders<BA>();
		check_codegen_constants<BA>();
		check_modular_bits<BA>();
		check_domain_elements<BA>();
		check_fresh_points<BA>();
		check_constant_form<BA>();
		check_rendering<BA>();
		check_options<BA>();
		check_closed_decisions<BA>();
		if constexpr (!ba_uses_oracle_v<node_t, BA>) {
			check_boolean_laws<BA>();
			check_splitter<BA>();
		}
	}
}

template <typename... BAs>
void check_pack(std::tuple<BAs...>*) {
	(check_ba<BAs>(), ...);
}

} // namespace

TEST_SUITE("configuration") {

	TEST_CASE("bdd_init") {
		bdd_init<Bool>();
	}
}

TEST_SUITE("every algebra of the configured pack") {

	TEST_CASE("satisfies its descriptor's contract") {
		check_pack(static_cast<typename node_t::bas_tuple*>(nullptr));
	}
}

// The TODO this closes: a refusal used to reach only the log, as an empty
// optional to the caller. Every reason in tau_spec::errors() must now
// survive as its own line in the returned result's report.
#ifdef TAU_PACK_HAS_BA_TAU
TEST_SUITE("tau constant parse reports why") {

	TEST_CASE("a tau constant that fails to parse carries its own reason") {
		using tau_t = tau_ba<TAU_PACK_BASE_BAS>;
		using desc = ba_descriptor<tau_t, node_t>;
		auto c = desc::parse("", desc::type_tree());
		CHECK_FALSE(c.has_value());
		CHECK(c.has_error());
		std::ostringstream oss;
		c.print(oss);
		CHECK(oss.str().find("No main formula") != std::string::npos);
	}
}
#endif

// What a pack WITHOUT a solver-bearing algebra must answer: the empty case
// of every fold whose non-empty case bv exercises. Built only in such a
// pack, so the default build never sees it and the nobv presets do.
#ifndef TAU_PACK_HAS_BA_BV
TEST_SUITE("fold empty cases without bv") {
	TEST_CASE("nothing in this pack solves, preprocesses or blasts") {
		tau::get_options opts;
		opts.parse.start = tau::wff;
		tref fm = tau::get("x = 0", opts).value_or(nullptr);
		REQUIRE(fm != nullptr);
		CHECK_FALSE(pack_can_solve<node_t>(fm));
		auto pre = pack_preprocess<node_t>(fm);
		REQUIRE(pre.has_value());
		CHECK(pre.value() == fm);
		CHECK_FALSE(pack_formula_is_preprocessable<node_t>(fm));
		CHECK_FALSE(pack_has_preprocessing_residue<node_t>(fm));
		static_assert(!pack_has_arithmetic_theory_v<node_t>);
		pack_visit_all<node_t>([&]<typename BA>() {
			static_assert(!ba_has_solve<node_t, BA>);
			const size_t id = ba_types<node_t>::id(
				ba_descriptor<BA, node_t>::type_tree());
			CHECK_FALSE(pack_solve<node_t, tref>(id, fm).value().has_value());
			CHECK_FALSE(pack_type_has_arith_ops<node_t>(id));
			CHECK_FALSE(pack_term_is_blasteable<node_t>(id, nullptr));
		});
		CHECK_FALSE(pack_type_has_codegen_witness<node_t>(
			ba_types<node_t>::id(pack_bool_carrier_type<node_t>())));
	}
}
#endif

// Pins the preprocess/result<tref> contract on a BA under this test's own
// control (ext_ba fails its preprocess on demand) rather than depending on
// a real BA's own failure conditions; runs wherever ext is in the pack.
#ifdef TAU_PACK_HAS_BA_EXT
TEST_SUITE("a failed preprocess carries a report") {
	TEST_CASE("not a null tree") {
		using desc = ba_descriptor<ext_ba, node_t>;
		tau::get_options opts;
		opts.parse.start = tau::wff;
		tref fm = tau::get("x = 0", opts).value_or(nullptr);
		REQUIRE(fm != nullptr);

		ext_ba::fail_preprocess_ = true;
		result<tref> pre = desc::preprocess(fm);
		ext_ba::fail_preprocess_ = false;

		CHECK_FALSE(pre.has_value());
		CHECK(pre.has_error());
		std::ostringstream oss;
		pre.print(oss);
		CHECK(oss.str().find("forced to fail") != std::string::npos);
	}
}

// Same deterministic-hook idiom as the preprocess case above, pinning that
// is_zero (standing in for is_zero/is_one/is_closed, all three converted the
// same way) reports a decision failure rather than a bare false.
TEST_SUITE("a failed is_zero carries a report") {
	TEST_CASE("not a bare false") {
		using desc = ba_descriptor<ext_ba, node_t>;

		ext_ba::fail_is_zero_ = true;
		result<bool> iz = desc::is_zero(ext_ba{ false });
		ext_ba::fail_is_zero_ = false;

		CHECK_FALSE(iz.has_value());
		CHECK(iz.has_error());
		std::ostringstream oss;
		iz.print(oss);
		CHECK(oss.str().find("forced to fail") != std::string::npos);
	}
}

// Same idiom again, pinning that simplify_term reports a failure to
// simplify rather than a bare null tree.
TEST_SUITE("a failed simplify_term carries a report") {
	TEST_CASE("not a null tree") {
		using desc = ba_descriptor<ext_ba, node_t>;
		tau::get_options opts;
		opts.parse.start = tau::wff;
		tref fm = tau::get("x = 0", opts).value_or(nullptr);
		REQUIRE(fm != nullptr);

		ext_ba::fail_simplify_term_ = true;
		result<tref> simp = desc::simplify_term(fm);
		ext_ba::fail_simplify_term_ = false;

		CHECK_FALSE(simp.has_value());
		CHECK(simp.has_error());
		std::ostringstream oss;
		simp.print(oss);
		CHECK(oss.str().find("forced to fail") != std::string::npos);
	}
}
#endif
