// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "parser_helper.h"

#include "ba_types_inference.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"


bool check_vars(tref inferred, std::vector<std::pair<std::string, size_t>>& expected) {
	auto vars = tau::get(inferred).select_top(is<node_t, tau::variable>);
	if (vars.empty() && expected.size() > 0) {
		TAU_LOG_ERROR << "No variables found in.";
		return false;
	}
	if (vars.size() != expected.size()) {
		TAU_LOG_ERROR << "Expected " << expected.size()
			<< " variables, found " << vars.size();
		return false;
	}
	for (size_t i = 0; i < expected.size(); i++) {
		auto [expected_name, expected_type] = expected[i];
		auto name = get_var_name<node_t>(vars[i]);
		if (name != expected_name) {
			TAU_LOG_ERROR << "Variable " << (i+1)
				<< " expected name '" << expected_name
				<< "', found '" << name;
			return false;
		}
		size_t vtype = tau::get(vars[i]).get_ba_type();
		if (vtype != expected_type) {
			TAU_LOG_ERROR << "Variable '" << name
			<< "' expected type " << ba_types<node_t>::name(expected_type).value()
			<< ", found " << ba_types<node_t>::name(vtype).value();
			return false;
		}
		TAU_LOG_TRACE << "Variable " << name << " matched\n";
	}
	return true;
}

bool check_refs(tref inferred, std::vector<size_t>& expected) {
	auto ref_parents = tau::get(inferred).select_top(is_child<node_t, tau::ref>);
	if (ref_parents.empty() && expected.size() > 0) {
		TAU_LOG_ERROR << "No refs found";
		return false;
	}
	if (ref_parents.size() != expected.size()) {
		TAU_LOG_ERROR << "Expected " << expected.size()
			<< " refs, found " << ref_parents.size();
		return false;
	}
	for (size_t i = 0; i < expected.size(); i++) {
		size_t rtype = tau::get(ref_parents[i])[0].get_type();
		if (rtype != expected[i]) {
			TAU_LOG_ERROR << "Ref '" << ref_parents[i]
				<< "' expected type " << expected[i]
				<< ", found " << rtype;
			return false;
		}
		TAU_LOG_TRACE << "Ref '" << ref_parents[i] << " matched\n";
	}
	return true;
}

bool check_ctes(tref inferred, std::vector<size_t>& expected) {
	auto ctes = tau::get(inferred).select_top(is<node_t, tau::ba_constant>);
	if (ctes.empty() && expected.size() > 0) {
		TAU_LOG_ERROR << "No constants found";
		return false;
	}
	if (ctes.size() != expected.size()) {
		TAU_LOG_ERROR << "Expected " << expected.size()
			<< " constants, found " << ctes.size();
		return false;
	}
	for (size_t i = 0; i < expected.size(); i++) {
		size_t ctype = tau::get(ctes[i]).get_ba_type();
		if (ctype != expected[i]) {
			TAU_LOG_ERROR << "Constant '" << ctes[i]
				<< "' expected type " << ba_types<node_t>::name(expected[i]).value()
				<< ", found " << ba_types<node_t>::name(ctype).value();
			return false;
		}
		TAU_LOG_TRACE << "Constant '" << ctes[i] << " matched\n";
	}
	return true;
}

bool check_bf_ctes(tref inferred, std::vector<size_t>& expected) {
	auto is_bf_constant = [](tref n) -> bool {
		using tau = tree<node_t>;

		return tau::get(n).is(tau::bf_t) || tau::get(n).is(tau::bf_f);
	};
	auto ctes = tau::get(inferred).select_top(is_bf_constant);
	if (ctes.empty() && expected.size() > 0) {
		TAU_LOG_ERROR << "No constants found";
		return false;
	}
	if (ctes.size() != expected.size()) {
		TAU_LOG_ERROR << "Expected " << expected.size()
			<< " constants, found " << ctes.size();
		return false;
	}
	for (size_t i = 0; i < expected.size(); i++) {
		size_t ctype = tau::get(ctes[i]).get_ba_type();
		if (ctype != expected[i]) {
			TAU_LOG_ERROR << "Constant '" << ctes[i]
				<< "' expected type " << ba_types<node_t>::name(expected[i]).value()
				<< ", found " << ba_types<node_t>::name(ctype).value();
			return false;
		}
		TAU_LOG_TRACE << "Constant '" << ctes[i] << " matched\n";
	}
	return true;
}

bool check_bv_ctes(tref inferred, std::vector<size_t>& expected) {
	auto ctes = tau::get(inferred).select_top(is<node_t, tau::ba_constant>);
	if (ctes.empty() && expected.size() > 0) {
		TAU_LOG_ERROR << "No constants found";
		return false;
	}
	if (ctes.size() != expected.size()) {
		TAU_LOG_ERROR << "Expected " << expected.size()
			<< " constants, found " << ctes.size();
		return false;
	}
	for (size_t i = 0; i < expected.size(); i++) {
		size_t ctype = tau::get(ctes[i]).get_ba_type();
		if (ctype != expected[i]) {
			TAU_LOG_ERROR << "Constant '" << ctes[i]
				<< "' expected type " << ba_types<node_t>::name(expected[i]).value()
				<< ", found " << ba_types<node_t>::name(ctype).value();
			return false;
		}
	}
	return true;
}

TEST_SUITE("infer_ba_types: variables and constants") {

	TEST_CASE("a repeated entry keeps a signed shift's written count and its neighbour's type") {
		const use_hooks_guard<node_t> off(false);
		tref written = tau::get("-x:int[4] << {1} = 0 && y:bv[8] = {2}",
			parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE(written);
		tref typed = nullptr;
		REQUIRE(infer_ba_types<node_t>(written, nullptr, nullptr,
			{ .unlowered = &typed }).first);
		REQUIRE(typed);
		const tref shift = tau::get(written).find_top(is<node_t, tau::bf_shl>);
		REQUIRE(shift);
		// Each %N && %N adds one conjunction, sharing both its operands.
		constexpr size_t depth = 14;
		for (size_t i = 0; i < depth; ++i) {
			written = tau::build_wff_and(written, written);
			typed = tau::build_wff_and(typed, typed);
		}
		tref entry = history_syntax<node_t>(written, typed);
		REQUIRE(entry);
		for (size_t i = 0; i < depth; ++i) {
			REQUIRE(tau::get(entry).child_is(tau::wff_and));
			const auto& both = tau::get(entry)[0];
			CHECK(tau::subtree_equals(both.first(), both.second()));
			entry = both.second();
		}
		REQUIRE(tau::get(entry).child_is(tau::wff_and));
		const auto& pair = tau::get(entry)[0];
		const tref kept = pair[0].find_top(is<node_t, tau::bf_shl>);
		REQUIRE(kept);
		CHECK(tau::subtree_equals(tau::get(kept).second(), tau::get(shift).second()));
		const tref two = pair[1].find_top(is<node_t, tau::ba_constant>);
		REQUIRE(two);
		CHECK(tau::get(two).get_ba_type() == bv8_type_id<node_t>());
	}

	TEST_CASE("simple case 1") {
		tref parsed = tau::get("x = 1", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 1 (y2)") {
		tref parsed = tau::get("1 = x", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 2") {
		tref parsed = tau::get("x = 1:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 2 (y2)") {
		tref parsed = tau::get("1:sbf = x", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 3") {
		tref parsed = tau::get("x = 1:tau", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 3 (y2)") {
		tref parsed = tau::get("1:tau = x", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 4") {
		tref parsed = tau::get("x = { #b1001 }:bv[16]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv16_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 4 (y2)") {
		tref parsed = tau::get("x = { #b1001 }:bv[8]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	// `1` is the top of bv[8], all ones, so it types x as `x:bv[8] = 1` does
	TEST_CASE("simple case 4 (one of a bitvector type)") {
		tref parsed = tau::get("x = 1:bv[8]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 4 (a constant wider than its type)") {
		tref parsed = tau::get("x = { 300 }:bv[8]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("simple case 4 (one of a bitvector type and another width)") {
		tref parsed = tau::get("x = 1:bv[8] && x = { 15 }:bv[4]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("simple case 4 (y3)") {
		tref parsed = tau::get("x:bv[16] =  { #b1001 }", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<size_t> {
			bv16_type_id<node_t>()
		};
		CHECK( check_bv_ctes(inferred, expected) );
	}

	TEST_CASE("simple case 4 (y4)") {
		tref parsed = tau::get("x:bv[16] ={ 1 }", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<size_t> {
			bv16_type_id<node_t>()
		};
		CHECK( check_bv_ctes(inferred, expected) );
	}

	TEST_CASE("simple case 7") {
		tref parsed = tau::get("x:sbf = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()},
			{"y", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 7 (y2)") {
		tref parsed = tau::get("x = y:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()},
			{"y", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 8") {
		tref parsed = tau::get("x:tau = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()},
			{"y", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 8 (y2)") {
		tref parsed = tau::get("x = y:tau", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()},
			{"y", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 9") {
		tref parsed = tau::get("x:bv[16] = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv16_type_id<node_t>()},
			{"y", bv16_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 9 (y2)") {
		tref parsed = tau::get("x = y:bv[16]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv16_type_id<node_t>()},
			{"y", bv16_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 9 (y3)") {
		tref parsed = tau::get("x:bv[8] = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()},
			{"y", bv8_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 9 (y4)") {
		tref parsed = tau::get("x = y:bv[8]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()},
			{"y", bv8_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("type chaining (tau) right to left") {
		tref parsed = tau::get("x = y && y = z:tau", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()},
			{"y", tau_type_id<node_t>()},
			{"z", tau_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("type chaining (tau) left to right") {
		tref parsed = tau::get("x:tau = y && y = z", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()},
			{"y", tau_type_id<node_t>()},
			{"z", tau_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("type chaining (sbf) right to left") {
		tref parsed = tau::get("x = y && y = z:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()},
			{"y", sbf_type_id<node_t>()},
			{"z", sbf_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("type chaining (sbf) left to right") {
		tref parsed = tau::get("x:sbf = y && y = z", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()},
			{"y", sbf_type_id<node_t>()},
			{"z", sbf_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("type chaining (bv) left to right") {
		tref parsed = tau::get("x:bv[16] = y && y = z", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv16_type_id<node_t>()},
			{"y", bv16_type_id<node_t>()},
			{"z", bv16_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("type chaining (bv[8]) left to right") {
		tref parsed = tau::get("x:bv[8] = y && y = z", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()},
			{"y", bv8_type_id<node_t>()},
			{"z", bv8_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("type chaining (bv) right to left") {
		tref parsed = tau::get("x = y && y = z:bv[16]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv16_type_id<node_t>()},
			{"y", bv16_type_id<node_t>()},
			{"z", bv16_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("type chaining (bv[8]) right to left") {
		tref parsed = tau::get("x = y && y = z:bv[8]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()},
			{"y", bv8_type_id<node_t>()},
			{"z", bv8_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	// ex quantifiers behave the same as all quantifiers for type inference
	// so no neede to test them separately

	TEST_CASE("all bv") {
		tref parsed = tau::get("all x:bv[16] x = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv16_type_id<node_t>()},
			{"y", bv16_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("all bv (y2)") {
		tref parsed = tau::get("all x x:bv[16] = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv16_type_id<node_t>()},
			{"y", bv16_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("all bv (y3)") {
		tref parsed = tau::get("all x x = y:bv[16]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv16_type_id<node_t>()},
			{"y", bv16_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("all bv[8]") {
		tref parsed = tau::get("all x:bv[8] x = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()},
			{"y", bv8_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("all bv[8] (y2)") {
		tref parsed = tau::get("all x x:bv[8] = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()},
			{"y", bv8_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("all bv[8] (y3)") {
		tref parsed = tau::get("all x x = y:bv[8]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()},
			{"y", bv8_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("all sbf") {
		tref parsed = tau::get("all x:sbf x = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()},
			{"y", sbf_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("all sbf (y2)") {
		tref parsed = tau::get("all x x:sbf = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()},
			{"y", sbf_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("all sbf (y3)") {
		tref parsed = tau::get("all x x = y:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()},
			{"y", sbf_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("all tau") {
		tref parsed = tau::get("all x:tau x = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()},
			{"y", tau_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("all tau (y2)") {
		tref parsed = tau::get("all x x:tau = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()},
			{"y", tau_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("all tau (y3)") {
		tref parsed = tau::get("all x x = y:tau", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()},
			{"y", tau_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple explicit tau constant") {
		tref parsed = tau::get("x = { T }:tau", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple explicit tau constant  (y2)") {
		tref parsed = tau::get("{ T }:tau = x", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple explicit sbf constant") {
		tref parsed = tau::get("x = { x }:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple explicit sbf constant (y2)") {
		tref parsed = tau::get("{ x }:sbf = x", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple failing case") {
		tref parsed = tau::get("x:tau = x:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("simple failing case (y2)") {
		tref parsed = tau::get("x:tau = {x}:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("simple failing case (y3)") {
		tref parsed = tau::get("x:tau = 1:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("simple failing case (y4)") {
		tref parsed = tau::get("x:tau ={ 1 }", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("simple failing case (y5)") {
		tref parsed = tau::get("x:tau = x:bv[16]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("bv constants") {
		tref parsed = tau::get("{ #b1 }:bv[16] = { #b0 } :bv[16] & { #b10 }", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected_ctes = std::vector<size_t> {
			bv16_type_id<node_t>(),
			bv16_type_id<node_t>(),
			bv16_type_id<node_t>()
		};
		CHECK( check_bv_ctes(inferred, expected_ctes) );
	}

	TEST_CASE("bv8 constants") {
		tref parsed = tau::get("{ #b1 } : bv[8] = { #b0 } : bv[8] & { #b10 } :bv[8]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		if (parsed == nullptr) {
			TAU_LOG_ERROR << "Parsing failed";
			return;
		}
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected_ctes = std::vector<size_t> {
			bv8_type_id<node_t>(),
			bv8_type_id<node_t>(),
			bv8_type_id<node_t>()
		};
		CHECK( check_bv_ctes(inferred, expected_ctes) );
	}

	TEST_CASE("sbf constants") {
		tref parsed = tau::get("{ 0 } : sbf = { 1 } { 0 } : sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		if (parsed == nullptr) {
			TAU_LOG_ERROR << "Parsing failed";
			return;
		}
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected_ctes = std::vector<size_t> {
			sbf_type_id<node_t>(),
			sbf_type_id<node_t>()
		};
		CHECK( check_ctes(inferred, expected_ctes) );
	}

	TEST_CASE("sbf constants (y2)") {
		tref parsed = tau::get("{ 0 } = { 1 } & { 0 } : sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		if (parsed == nullptr) {
			TAU_LOG_ERROR << "Parsing failed";
			return;
		}
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected_ctes = std::vector<size_t> {
			sbf_type_id<node_t>(),
			sbf_type_id<node_t>()
		};
		CHECK( check_ctes(inferred, expected_ctes) );
	}

	TEST_CASE("tau constants") {
		tref parsed = tau::get("{ F } = { T } { F }", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		if (parsed == nullptr) {
			TAU_LOG_ERROR << "Parsing failed";
			return;
		}
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected_ctes = std::vector<size_t> {
			tau_type_id<node_t>(),
			tau_type_id<node_t>()
		};
		CHECK( check_ctes(inferred, expected_ctes) );
	}

	TEST_CASE("complex case: Ohad's example") {
		tref parsed = tau::get("all x x = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()},
			{"y", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("complex case: Ohad's example (y2)") {
		using node = node_t;
		tref parsed = tau::get("(all x x = y) && x = y:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		if (inferred != nullptr) {
			TAU_LOG_TRACE << "Expected nullptr got: " << TAU_LOG_FM_TREE(inferred);
		}
		CHECK( inferred == nullptr );
	}

	TEST_CASE("complex case: shadowing") {
		tref parsed = tau::get("all x (all x x = 1:sbf)", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()},
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("complex case: shadowing (y2)") {
		tref parsed = tau::get("all x ((all x x = 1:sbf) && x = 1:tau)", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()},
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("complex case: bv[8] chaining") {
		tref parsed = tau::get("all x x & y = z && y = { 1 }:bv[8]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()},
			{"y", bv8_type_id<node_t>()},
			{"z", bv8_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("mixed sbf and tau") {
		tref parsed = tau::get("ex x ex y x = 0:tau && xy != 0:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("bv width conflict between a binder and a constant") {
		tref parsed = tau::get("ex x :bv[16] x = 1 : bv[8]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}
}

TEST_SUITE("infer_ba_types: symbols") {

	template<typename node_t::type nt>
	bool check_symbol(tref inferred,
			size_t expected_type) {
		auto syms = tau::get(inferred).select_top(is<node_t, nt>);
		if (syms.empty()) {
			TAU_LOG_ERROR << "No symbols found";
			return false;
		}
		for (auto& s : syms) {
			auto stype = tau::get(s).get_ba_type();
			if (stype != expected_type) {
				TAU_LOG_ERROR << "Symbol '" << node_t::name(nt)
					<< "' expected type " << ba_types<node_t>::name(expected_type).value()
					<< ", found " << ba_types<node_t>::name(stype).value();
				return false;
			}
		}
		return true;
	}

	TEST_CASE("tau bf_eq symbol") {
		tref parsed = tau::get("x:tau = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_eq>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("sbf bf_eq symbol") {
		tref parsed = tau::get("x:sbf = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_eq>(inferred, sbf_type_id<node_t>()) );
	}

	TEST_CASE("bv bf_eq symbol") {
		tref parsed = tau::get("x:bv[16] = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_eq>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv[8] bf_eq symbol") {
		tref parsed = tau::get("x:bv[8] = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_eq>(inferred, bv8_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_eq symbol involving constant") {
		tref parsed = tau::get("x:tau = { x = 0 }", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_eq>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_eq symbol involving bf_t") {
		tref parsed = tau::get("x:tau = 1", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_eq>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_eq symbol involving bf_f") {
		tref parsed = tau::get("x:tau = 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_eq>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_neq symbol") {
		tref parsed = tau::get("x:tau != 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_neq>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_lteq symbol") {
		tref parsed = tau::get("x:tau <= 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_lteq>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_nlteq symbol") {
		tref parsed = tau::get("x:tau !<= 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_nlteq>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_gt symbol") {
		tref parsed = tau::get("x:tau > 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_gt>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_ngt symbol") {
		tref parsed = tau::get("x:tau !> 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_ngt>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_gteq symbol") {
		tref parsed = tau::get("x:tau >= 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_gteq>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_ngteq symbol") {
		tref parsed = tau::get("x:tau !>= 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_ngteq>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_lt symbol") {
		tref parsed = tau::get("x:tau < 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_lt>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_nlt symbol") {
		tref parsed = tau::get("x:tau !< 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_nlt>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_interval symbol") {
		tref parsed = tau::get("x:tau <= y <= z", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_interval>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("sbf bf_interval symbol") {
		tref parsed = tau::get("x:sbf <= y <= z", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_interval>(inferred, sbf_type_id<node_t>()) );
	}

	TEST_CASE("bv bf_interval symbol") {
		tref parsed = tau::get("x:bv[16] <= y <= z", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_interval>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv bf_and symbol") {
		tref parsed = tau::get("x:bv[16] & y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_and>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv bf_or symbol") {
		tref parsed = tau::get("x:bv[16] | y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_or>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_and symbol") {
		tref parsed = tau::get("x:tau & y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_and>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_or symbol") {
		tref parsed = tau::get("x:tau | y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_or>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_xor symbol") {
		tref parsed = tau::get("x:tau ^ y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_xor>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_neg symbol") {
		tref parsed = tau::get("x:tau'", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_neg>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("bv bf_neg symbol") {
		tref parsed = tau::get("x:bv[16]'", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_neg>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv bf_add symbol") {
		tref parsed = tau::get("x:bv[16] + y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_add>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv bf_sub symbol") {
		tref parsed = tau::get("x:bv[16] - y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_sub>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv bf_mul symbol") {
		tref parsed = tau::get("x:bv[16] * y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_mul>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv bf_div symbol") {
		tref parsed = tau::get("x:bv[16] / y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_div>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv bf_mod symbol") {
		tref parsed = tau::get("x:bv[16] % y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_mod>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv bf_shr symbol") {
		tref parsed = tau::get("x:bv[16] >> y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_shr>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv bf_shl symbol") {
		tref parsed = tau::get("x:bv[16] << y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_shl>(inferred, bv16_type_id<node_t>()) );
	}

	// min/max parse as builtins (bf_min/bf_max, not bf_ref) and type like
	// the other bv-only term operators: one operand's annotation fixes
	// the node's type and propagates to the other operand.
	TEST_CASE("bv bf_min symbol") {
		tref parsed = tau::get("min(x:bv[16], y)", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_min>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv bf_max symbol") {
		tref parsed = tau::get("max(x:bv[16], y)", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_max>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv[8] bf_shl symbol") {
		tref parsed = tau::get("x:bv[8] << y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_shl>(inferred, bv8_type_id<node_t>()) );
	}

	TEST_CASE("tau bf_shl symbol") {
		tref parsed = tau::get("x:tau << y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("sbf bf_shl symbol") {
		tref parsed = tau::get("x:sbf << y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("sbf xor symbol") {
		tref parsed = tau::get("x:sbf ^ y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_xor>(inferred, sbf_type_id<node_t>()) );
	}

	TEST_CASE("sbf xor symbol (y2)") {
		tref parsed = tau::get("x:sbf ^ 1", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_xor>(inferred, sbf_type_id<node_t>()) );
	}

	TEST_CASE("sbf xor symbol (y3)") {
		tref parsed = tau::get("1 ^ y:sbf", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_xor>(inferred, sbf_type_id<node_t>()) );
	}

	TEST_CASE("tau xor symbol") {
		tref parsed = tau::get("x ^ y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_xor>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau xor symbol (y2)") {
		tref parsed = tau::get("x ^ 1", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_xor>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("tau xor symbol (y3)") {
		tref parsed = tau::get("1 ^ y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_xor>(inferred, tau_type_id<node_t>()) );
	}

	TEST_CASE("bv xor symbol") {
		tref parsed = tau::get("x:bv[16] ^ y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_xor>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv xor symbol (y2)") {
		tref parsed = tau::get("x:bv[16] ^ 1", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_xor>(inferred, bv16_type_id<node_t>()) );
	}

	TEST_CASE("bv xor symbol (y3)") {
		tref parsed = tau::get("1 ^ y:bv[16]", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( check_symbol<tau::bf_xor>(inferred, bv16_type_id<node_t>()) );
	}
}

TEST_SUITE("infer_ba_types: bf formulas") {

	TEST_CASE("simple case 1") {
		tref parsed = tau::get("x", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case 2") {
		tref parsed = tau::get("f[8](x)", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		//DBG(LOG_INFO << "Inferred: " << tau::get(inferred).tree_to_str();)
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}
}

TEST_SUITE("infer_ba_types: cli commands") {

	TEST_CASE("simple case (y1)") {
		tref parsed = tau::get("x = 1", parse_opts_cli_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("simple case (y2)") {
		tref parsed = tau::get("n f(x)", parse_opts_cli_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}
}

TEST_SUITE("infer_ba_types: I/O vars") {

	TEST_CASE("different time stamp propagation") {
		tref parsed = tau::get("i1[t] = o1[t] && i1[t-1] = 1:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"i1", sbf_type_id<node_t>()},
			{"o1", sbf_type_id<node_t>()},
			{"i1", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}
}

TEST_SUITE("bitvectors") {

	TEST_CASE("Propagation of bv type") {
		//DBG(using node = node_t;)
		tref parsed = tau::get("o1[t]:bv[16] = o1[t-1] + o1[t-2] && o1[0] = { 1 } && o1[1] = { 1 }", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		//DBG(std::cout << "Inferred: " << LOG_FM_TREE(inferred);)
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"o1", bv_type_id<node_t>(16)},
			{"o1", bv_type_id<node_t>(16)},
			{"o1", bv_type_id<node_t>(16)},
			{"o1", bv_type_id<node_t>(16)},
			{"o1", bv_type_id<node_t>(16)}
		};
		CHECK( check_vars(inferred, expected) );
	}
}

TEST_SUITE("infer_ba_types: definitions") {

	TEST_CASE("absent typing") {
		tref parsed = tau::get("g[n](x) := g[n-1](x).", parse_opts_definitions_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"n", untyped_type_id<node_t>()},
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("functional sbf typing: right position") {
		tref parsed = tau::get("g[n](x) := g[n-1](x):sbf.", parse_opts_definitions_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"n", untyped_type_id<node_t>()},
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("functional sbf typing: left position") {
		tref parsed = tau::get("g[n](x):sbf := g[n-1](x).", parse_opts_definitions_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"n", untyped_type_id<node_t>()},
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("predicate sbf: in the body") {
		tref parsed = tau::get("g[n](x) := g[n-1](x:sbf).", parse_opts_definitions_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"n", untyped_type_id<node_t>()},
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	// The call in the body gives the parameter its type, before any default.
	TEST_CASE("a predicate parameter takes the type of a call before the default") {
		tref parsed = tau::get("p[n](x) := p[n-1](x:tau).",
			parse_opts_definitions_no_infer).value_or(nullptr);
		REQUIRE(parsed != nullptr);
		type_inference_options opts{ .default_type = sbf_type_id<node_t>() };
		std::vector<std::pair<std::string, size_t>> expected{
			{"n", untyped_type_id<node_t>()}, {"x", tau_type_id<node_t>()}
		};
		for (bool use_defaults : { true, false }) {
			CAPTURE(use_defaults);
			opts.use_defaults = use_defaults;
			auto [typed, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, opts);
			REQUIRE(typed != nullptr);
			CHECK(check_vars(typed, expected));
		}
	}

	TEST_CASE("predicate sbf: in the head") {
		tref parsed = tau::get("g[n](x:sbf) := g[n-1](x) && T.", parse_opts_definitions_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"n", untyped_type_id<node_t>()},
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("predicate sbf: right position") {
		tref parsed = tau::get("g[n](x:sbf) := g[n-1](x).", parse_opts_definitions_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"n", untyped_type_id<node_t>()},
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("incompatible types") {
		tref parsed = tau::get("g[n](x:tau) := g[n-1](x:sbf).", parse_opts_definitions_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred == nullptr );
		DBG(if (inferred) TAU_LOG_INFO << "Inferred: " << tau::get(inferred).tree_to_str();)
	}
}

TEST_SUITE("type_inference_options") {

	static auto no_defaults_use = type_inference_options { .use_defaults = false };

	// A bound variable left untyped at the close of its scope is tau with
	// defaults off too, and so is the free variable it equals.
	TEST_CASE("no use defaults: Ohad's example (y2) is a type mismatch") {
		tref parsed = tau::get("(all x x = y) && x = y:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("no use defaults: a bound variable typed inside its scope") {
		tref parsed = tau::get("(all x x = y:sbf) && x = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred != nullptr );
	}

	TEST_CASE("use defaults: x >> y") {
		tref parsed = tau::get("x >> y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("no use defaults: x >> y") {
		tref parsed = tau::get("x >> y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("use defaults: x << y") {
		tref parsed = tau::get("x << y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("no use defaults: x << y") {
		tref parsed = tau::get("x << y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("use defaults: x + y") {
		tref parsed = tau::get("x + y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("no use defaults: x + y") {
		tref parsed = tau::get("x + y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("use defaults: x - y") {
		tref parsed = tau::get("x - y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("no use defaults: x - y") {
		tref parsed = tau::get("x - y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("use defaults: x % y") {
		tref parsed = tau::get("x % y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("no use defaults: x % y") {
		tref parsed = tau::get("x % y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("use defaults: x * y") {
		tref parsed = tau::get("x * y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("no use defaults: x * y") {
		tref parsed = tau::get("x * y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("use defaults: x / y") {
		tref parsed = tau::get("x / y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("no use defaults: x / y") {
		tref parsed = tau::get("x / y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("use defaults: x !| y") {
		tref parsed = tau::get("x !| y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("no use defaults: x !| y") {
		tref parsed = tau::get("x !| y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("use defaults: x !^ y") {
		tref parsed = tau::get("x !^ y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("no use defaults: x !^ y") {
		tref parsed = tau::get("x !^ y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("use defaults: x !& y") {
		tref parsed = tau::get("x !& y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("no use defaults: x !& y") {
		tref parsed = tau::get("x !& y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("use defaults: x | y") {
		tref parsed = tau::get("x | y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( inferred != parsed );
	}

	TEST_CASE("no use defaults: x | y") {
		tref parsed = tau::get("x | y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("use defaults: x ^ y") {
		tref parsed = tau::get("x ^ y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( inferred != parsed );
	}

	TEST_CASE("no use defaults: x ^ y") {
		tref parsed = tau::get("x ^ y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("use defaults: x & y") {
		tref parsed = tau::get("x & y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( inferred != parsed );
	}

	TEST_CASE("no use defaults: x & y") {
		tref parsed = tau::get("x & y", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("use defaults: y'") {
		tref parsed = tau::get("y'", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( inferred != parsed );
	}

	TEST_CASE("no use defaults: y'") {
		tref parsed = tau::get("y'", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr, no_defaults_use);
		CHECK( inferred == parsed );
	}

	TEST_CASE("incremental construction of terms in api: success") {
		tref y = tau::get("y:bv[16]", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( y != nullptr );
		auto inferred_y = infer_ba_types<node_t>(y, nullptr, nullptr, no_defaults_use).first;
		//CHECK ( inferred_y == y);
		tref x = tau::get("x", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( x != nullptr );
		auto inferred_x = infer_ba_types<node_t>(x, nullptr, nullptr, no_defaults_use).first;
		CHECK( inferred_x == x );
		CHECK( is_buildable<node_t>(tau::bf_and, inferred_x, inferred_y) );
		auto x_and_y = build_bf_and<node_t>(inferred_x, inferred_y);
		auto inferred_x_and_y = infer_ba_types<node_t>(x_and_y, nullptr, nullptr, no_defaults_use).first;
		REQUIRE( inferred_x_and_y != nullptr);
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv16_type_id<node_t>()},
			{"y", bv16_type_id<node_t>()},
		};
		CHECK( check_vars(inferred_x_and_y, expected) );
	}

	TEST_CASE("incremental construction of terms in api: fail") {
		tref y = tau::get("y:sbf", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( y != nullptr );
		auto inferred_y = infer_ba_types<node_t>(y, nullptr, nullptr, no_defaults_use).first;
		//CHECK ( inferred_y == y);
		tref x = tau::get("x", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( x != nullptr );
		auto inferred_x = infer_ba_types<node_t>(x, nullptr, nullptr, no_defaults_use).first;
		CHECK( inferred_x == x );
		CHECK( !is_buildable<node_t>(tau::bf_add, inferred_x, inferred_y) );
	}
}

TEST_SUITE("regression tests") {

	TEST_CASE("satisfiability3/qual_lookback_one_st") {
		tref parsed = tau::get("(G o1[t-1]:bv[16] = { 0 }) && (F (o1[t]:bv[16] = { 1 } && o1[t-1]:bv[16] = { 0 }))", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"o1", bv16_type_id<node_t>()},
			{"o1", bv16_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
		auto expected_ctes = std::vector<size_t> {
			bv16_type_id<node_t>(),
			bv16_type_id<node_t>()
		};
		CHECK( check_ctes(inferred, expected_ctes) );
	}

	TEST_CASE("splitter/Tau_splitter_7") {
		tref parsed = tau::get("(F o1[t] = 1)", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"o1", tau_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
		auto expected_bf_ctes = std::vector<size_t> {
			tau_type_id<node_t>()
		};
		CHECK( check_bf_ctes(inferred, expected_bf_ctes) );
	}

	TEST_CASE("Lucca's question") {
		tref parsed = tau::get("(ex x:sbf x = 0) && (ex x:tau x = 0)", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()},
			{"x", tau_type_id<node_t>()},
		};
		CHECK( check_vars(inferred, expected) );
		CHECK( check_vars(inferred, expected) );
		auto expected_bf_ctes = std::vector<size_t> {
			sbf_type_id<node_t>(),
			tau_type_id<node_t>()
		};
		CHECK( check_bf_ctes(inferred, expected_bf_ctes) );
	}

	TEST_CASE("nso_rr_execution/wff_rec_relation: direct substitution") {
		tref parsed = tau::get("g(x):tau fallback 1", parse_opts_cli_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
		auto expected_bf_ctes = std::vector<size_t> {
			tau_type_id<node_t>()
		};
		CHECK( check_bf_ctes(inferred, expected_bf_ctes) );
	}

	TEST_CASE("nso_rr_fixed_point/fallback type mismatch") {
		tref parsed = tau::get("g(x):tau fallback 1:sbf", parse_opts_cli_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("nso_rr_fixed_point/fallback type mismatch (modified)") {
		tref parsed = tau::get("g(x) fallback 1:sbf", parse_opts_cli_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
		auto expected_bf_ctes = std::vector<size_t> {
			sbf_type_id<node_t>()
		};
		CHECK( check_bf_ctes(inferred, expected_bf_ctes) );
	}

	TEST_CASE("nso_rr_execution/wff_rec_relation: direct substitution") {
		tref parsed = tau::get("g(x:tau) fallback T", parse_opts_cli_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("nso_rr_execution/direct substitution, wff_rec_relation case") {
		tref parsed = tau::get("g[0, 0](y:tau) := y."
			"h[0, 0](y:tau) := y."
			"g[0, 0](y:tau) && h[0, 0](1:tau)."
		, parse_opts_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"y", tau_type_id<node_t>()}
		};
		auto expected_bf_ctes = std::vector<size_t> {
			tau_type_id<node_t>()
		};
		CHECK( check_vars(inferred, expected) );
		CHECK( check_bf_ctes(inferred, expected_bf_ctes) );
	}

	TEST_CASE("nso_rr_fixed_point/loop fallback T") {
		tref parsed = tau::get("g(x) fallback T", parse_opts_cli_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", tau_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("Lucca's constant parsing example (y1)") {
		tref parsed = tau::get("x = {1}:bv[16] && x = y:bv[32]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("Lucca's constant parsing example (y2)") {
		tref parsed = tau::get("x = 1 && x = y:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("Andrei's example") {
		tref parsed = tau::get("G (u[t]:tau = i0[t]:tau && (o2[t]:bv[16] = 0 || i2[t]:bv[16] !< i1[t]:bv[16]) && (o2[t]:bv[16] = { 1 }:bv[16] || i2[t]:bv[16] < i1[t]:bv[16]) && (i3[t]:bv[16] != i4[t]:bv[16] || o3[t]:bv[16] = 0) && (o3[t]:bv[16] = { 1 }:bv[16] || i3[t]:bv[16] = i4[t]:bv[16]) && (i1[t]:bv[16] != 0 || o4[t]:bv[16] = 0) && (o4[t]:bv[16] = { 1 }:bv[16] || i1[t]:bv[16] = 0) && o1[t]:bv[16] = i1[t]:bv[16] && (i0[t]:bv[16]|i1[t]:bv[16] != 0 || i1[t]:bv[16] = 0))", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("improper function type inference in formula (y3)") {
		tref parsed = tau::get("all x:sbf f(x:tau) = 1", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("improper function type inference in cli") {
		tref parsed = tau::get("f(x):sbf", parse_opts_cli_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("improper function type inference in formula (y1)") {
		tref parsed = tau::get("f(x):sbf = 1", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
		auto expected_bf_ctes = std::vector<size_t> {
			sbf_type_id<node_t>()
		};
		CHECK( check_bf_ctes(inferred, expected_bf_ctes) );
	}

	TEST_CASE("improper function type inference in formula (y2)") {
		tref parsed = tau::get("all x:sbf f(x):tau = 1", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("improper function type inference in formula (y4)") {
		tref parsed = tau::get("f(x:tau):sbf = 1", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("Issue 52 (y1)") {
		// Original test used bare :bv which unified with :bv[15].
		// With mandatory bitwidths, conflicting explicit sizes are a type error.
		tref parsed = tau::get("x:bv[16] = {1}:bv[15]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("Issue 52 (y2)") {
		// Original test used bare :bv which unified with :bv[15].
		// With mandatory bitwidths, conflicting explicit sizes are a type error.
		tref parsed = tau::get("x:bv[15] = {1}:bv[16]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("Issue 52 (y3)") {
		// Original test used bare :bv which unified with :bv[15].
		// With mandatory bitwidths, conflicting explicit sizes are a type error.
		tref parsed = tau::get("x:bv[15] = 1:bv[16]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("Andrei's question (y1)") {
		tref parsed = tau::get("o11[t]:bv[64] = i3[t]:bv[64]|i4[t]:bv[64]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred != nullptr );
	}

	TEST_CASE("Andrei's question (y2)") {
		tref parsed = tau::get("G ((i0[t]:tau = 0 || o0[t]:tau = 0 && u[t]:tau = i0[t]:tau) && (i0[t]:tau != 0 || o0[t]:tau' = 0) && i1[t]:bv[64] = o1[t]:bv[64] && (o2[t]:bv[1] = 0 || i2[t]:bv[64] !< o1[t]:bv[64]) && (o2[t]:bv[1]' = 0 || i2[t]:bv[64] < o1[t]:bv[64]) && (o1[t]:bv[64] != 0 || o4[t]:bv[1] = 0) && (o4[t]:bv[1]' = 0 || o1[t]:bv[64] = 0) && (i3[t]:bv[64] != i4[t]:bv[64] || o3[t]:bv[1] = 0) && (o3[t]:bv[1]' = 0 || i3[t]:bv[64] = i4[t]:bv[64]) && o11[t]:bv[64] = 0 && (i4[t]:bv[64]|i3[t]:bv[64] = 0 || o11[t]:bv[64] = i3[t]:bv[64]|i4[t]:bv[64]) && (i4[t]:bv[64]|i3[t]:bv[64] != 0 || o11[t]:bv[64] = i4[t]:bv[64]'i3[t]:bv[64]') && (i4[t]:bv[64]|i3[t]:bv[64] = 0 || o11[t]:bv[64] = i3[t]:bv[64]|i4[t]:bv[64]) && (i4[t]:bv[64]|i3[t]:bv[64] != 0 || o11[t]:bv[64] = i4[t]:bv[64]'i3[t]:bv[64]') && o12[t]:bv[64] = { 1 }:bv[64] && o10[t]:bv[64] = 0 && (i1[t]:bv[64]&({ 170 }:bv[64]|i3[t]:bv[64])|i1[t]:bv[64]'i2[t]:bv[64]&({ 170 }:bv[64]|i3[t]:bv[64]) = 0 || o8[t]:bv[64] = i1[t]:bv[64]&(i3[t]:bv[64]|{ 170 }:bv[64])|i1[t]:bv[64]'i2[t]:bv[64]&(i3[t]:bv[64]|{ 170 }:bv[64])) && (i1[t]:bv[64]&({ 170 }:bv[64]|i3[t]:bv[64])|i1[t]:bv[64]'i2[t]:bv[64]&({ 170 }:bv[64]|i3[t]:bv[64]) != 0 || o8[t]:bv[64] = { 18446744073709551445 }:bv[64] i1[t]:bv[64]i3[t]:bv[64]'|i1[t]:bv[64]'&({ 18446744073709551445 }:bv[64] i3[t]:bv[64]'|i2[t]:bv[64]')))", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred != nullptr );
	}

	TEST_CASE("a cast with its own width is left untouched: (bv[16]) x:bv[8] = 0") {
		// A deliberate width change (widening x from 8 to 16 bits) is not
		// an incomplete annotation and must not be rewritten.
		tref parsed = tau::get("(bv[16]) x:bv[8] = 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto casts = tau::get(inferred).select_top(is<node_t, tau::bf_cast>);
		CHECK( casts.size() == 1 );
		if (!casts.empty())
			CHECK( tau::get(casts[0]).get_ba_type() == bv16_type_id<node_t>() );
	}

	TEST_CASE("a bare family adopts its sibling's width: x:bv = y:bv[8]") {
		tref parsed = tau::get("x:bv = y:bv[8]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()},
			{"y", bv8_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
	}

	TEST_CASE("a bare cast adopts the width of the other side of its atom: (bv) x:bv[8] = y:bv[16]") {
		// x sits under the cast, a boundary of its own, and keeps its own
		// declared width; only the cast's own bare type unifies with y.
		tref parsed = tau::get("(bv) x:bv[8] = y:bv[16]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()},
			{"y", bv16_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
		auto casts = tau::get(inferred).select_top(is<node_t, tau::bf_cast>);
		CHECK( casts.size() == 1 );
		if (!casts.empty())
			CHECK( tau::get(casts[0]).get_ba_type() == bv16_type_id<node_t>() );
	}

	TEST_CASE("a bare cast over a narrower operand: (bv) x:bv[1] = { 3 }:bv[2]") {
		// x sits under the cast, its own boundary, and keeps its declared
		// width even though it is narrower than the cast's resolved type.
		tref parsed = tau::get("(bv) x:bv[1] = { 3 }:bv[2]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv_type_id<node_t>(1)}
		};
		CHECK( check_vars(inferred, expected) );
		auto casts = tau::get(inferred).select_top(is<node_t, tau::bf_cast>);
		CHECK( casts.size() == 1 );
		if (!casts.empty())
			CHECK( tau::get(casts[0]).get_ba_type() == bv_type_id<node_t>(2) );
		auto expected_ctes = std::vector<size_t> { bv_type_id<node_t>(2) };
		CHECK( check_ctes(inferred, expected_ctes) );
	}

	TEST_CASE("a cast with its own narrower width leaves its operand alone: (bv[8]) x:bv[4] = y") {
		tref parsed = tau::get("(bv[8]) x:bv[4] = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv_type_id<node_t>(4)},
			{"y", bv8_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
		auto casts = tau::get(inferred).select_top(is<node_t, tau::bf_cast>);
		CHECK( casts.size() == 1 );
		if (!casts.empty())
			CHECK( tau::get(casts[0]).get_ba_type() == bv8_type_id<node_t>() );
	}

	TEST_CASE("a bare cast completes its width from its own operand: (bv) x:bv[8] = 0") {
		tref parsed = tau::get("(bv) x:bv[8] = 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
		auto casts = tau::get(inferred).select_top(is<node_t, tau::bf_cast>);
		CHECK( casts.size() == 1 );
		if (!casts.empty())
			CHECK( tau::get(casts[0]).get_ba_type() == bv8_type_id<node_t>() );
		auto expected_bf_ctes = std::vector<size_t> { bv8_type_id<node_t>() };
		CHECK( check_bf_ctes(inferred, expected_bf_ctes) );
	}

	TEST_CASE("a bare constant merges with its atom sibling: (bv) { 5 }:bv = x:bv[8]") {
		tref parsed = tau::get("(bv) { 5 }:bv = x:bv[8]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
		auto casts = tau::get(inferred).select_top(is<node_t, tau::bf_cast>);
		CHECK( casts.size() == 1 );
		if (!casts.empty())
			CHECK( tau::get(casts[0]).get_ba_type() == bv8_type_id<node_t>() );
		auto expected_ctes = std::vector<size_t> { bv8_type_id<node_t>() };
		CHECK( check_ctes(inferred, expected_ctes) );
	}

	TEST_CASE("a bare cast operand adopts its atom sibling's width: (bv) x:bv = y:bv[8]") {
		tref parsed = tau::get("(bv) x:bv = y:bv[8]", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()},
			{"y", bv8_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
		auto casts = tau::get(inferred).select_top(is<node_t, tau::bf_cast>);
		CHECK( casts.size() == 1 );
		if (!casts.empty())
			CHECK( tau::get(casts[0]).get_ba_type() == bv8_type_id<node_t>() );
	}

	TEST_CASE("a bare family with no cast is a type error: x:bv = 0") {
		tref parsed = tau::get("x:bv = 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("a bare cast over a bare operand is a type error: (bv) x:bv = 0") {
		tref parsed = tau::get("(bv) x:bv = 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("a bare cast over untyped operands is a type error: (bv) x = y") {
		tref parsed = tau::get("(bv) x = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("a bare cast over an untyped variable is a type error: (bv) x = 0") {
		tref parsed = tau::get("(bv) x = 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}
}

TEST_SUITE("typed annotations as structural children") {

	// Helper: check no node in tree has a typed structural child
	static bool no_typed_structural_children(tref root) {
		bool clean = true;
		auto f = [&](tref n) {
			for (auto c : tau::get(n).get_children())
				if (tau::get(c).is(tau::typed)) { clean = false; return false; }
			return clean;
		};
		pre_order<node_t>(root).search_unique(f);
		return clean;
	}

	TEST_CASE("before inference: variable with :sbf has typed structural child") {
		tref parsed = tau::get("x:sbf = 1", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto vars = tau::get(parsed).select_top(is<node_t, tau::variable>);
		CHECK( vars.size() == 1 );
		bool has_typed = false;
		for (auto c : tau::get(vars[0]).get_children())
			if (tau::get(c).is(tau::typed)) { has_typed = true; break; }
		CHECK( has_typed );
		// And ba_type must be 0 (not pre-stamped)
		CHECK( tau::get(vars[0]).get_ba_type() == 0 );
	}

	TEST_CASE("after inference: variable with :sbf has ba_type stamped, no typed child") {
		tref parsed = tau::get("x:sbf = 1", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto vars = tau::get(inferred).select_top(is<node_t, tau::variable>);
		CHECK( vars.size() == 1 );
		CHECK( tau::get(vars[0]).get_ba_type() == sbf_type_id<node_t>() );
		CHECK( no_typed_structural_children(inferred) );
	}

	TEST_CASE("before inference: bf_t with :sbf has typed structural child") {
		tref parsed = tau::get("1:sbf = x", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto bfts = tau::get(parsed).select_top(is<node_t, tau::bf_t>);
		CHECK( bfts.size() == 1 );
		bool has_typed = false;
		for (auto c : tau::get(bfts[0]).get_children())
			if (tau::get(c).is(tau::typed)) { has_typed = true; break; }
		CHECK( has_typed );
		CHECK( tau::get(bfts[0]).get_ba_type() == 0 );
	}

	TEST_CASE("after inference: bf_t with :sbf has ba_type stamped, no typed child") {
		tref parsed = tau::get("1:sbf = x", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto bfts = tau::get(inferred).select_top(is<node_t, tau::bf_t>);
		CHECK( bfts.size() == 1 );
		CHECK( tau::get(bfts[0]).get_ba_type() == sbf_type_id<node_t>() );
		CHECK( no_typed_structural_children(inferred) );
	}

	TEST_CASE("after inference: bf_f with :tau has ba_type stamped, no typed child") {
		tref parsed = tau::get("0:tau = x", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto bffs = tau::get(inferred).select_top(is<node_t, tau::bf_f>);
		CHECK( bffs.size() == 1 );
		CHECK( tau::get(bffs[0]).get_ba_type() == tau_type_id<node_t>() );
		CHECK( no_typed_structural_children(inferred) );
	}

	TEST_CASE("after inference: type annotation propagates from bf_t to variable") {
		tref parsed = tau::get("x = 1:sbf", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", sbf_type_id<node_t>()}
		};
		CHECK( check_vars(inferred, expected) );
		CHECK( no_typed_structural_children(inferred) );
	}

	TEST_CASE("after inference: type annotation propagates from variable to bf_f") {
		tref parsed = tau::get("x:tau = 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto bffs = tau::get(inferred).select_top(is<node_t, tau::bf_f>);
		CHECK( bffs.size() == 1 );
		CHECK( tau::get(bffs[0]).get_ba_type() == tau_type_id<node_t>() );
		CHECK( no_typed_structural_children(inferred) );
	}

	TEST_CASE("no typed children remain anywhere after inference on complex formula") {
		tref parsed = tau::get("x:bv[16] = y && z:sbf = 1", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		CHECK( no_typed_structural_children(inferred) );
	}
}

// Coverage-driven additions (2026-08-01). ba_types_inference.tmpl.h measured
// 84.8% line coverage; the 122 uncovered lines are almost entirely the
// error-propagation arms (parse_error / inference_error / scope_error) that
// infer_ba_types raises per syntactic position. Every pre-existing test in this
// file asserts the SUCCESS shape (`inferred != nullptr`), so the conflict paths
// never ran.
//
// infer_ba_types returns {nullptr, {}} on a type conflict. The rejection cases
// below were each confirmed empirically to be rejected today; the accepting
// cases are positive controls, so a change that made the checker reject
// everything could not make this suite pass vacuously.
namespace {

// True when the input parses AND type inference succeeds.
bool infers(const std::string& src, tau::get_options opts) {
	tref parsed = tree<node_t>::get(src, opts).value_or(nullptr);
	if (!parsed) return false;             // did not even parse
	auto [inferred, _] = infer_ba_types<node_t>(parsed);
	return inferred != nullptr;
}

bool infers_wff(const std::string& src) {
	return infers(src, parse_opts_wff_no_infer);
}

bool infers_bf(const std::string& src) {
	return infers(src, parse_opts_bf_no_infer);
}

} // namespace

TEST_SUITE("ba_types_inference: type conflicts are rejected") {

	TEST_CASE("a zero quotient needs no carry unless its divisor can vanish") {
		overflow_mode_scope exact(true);
		CHECK( infers_wff("x:bv[65535] + (0 / {1}:bv[3]) = z:bv[65535]") );
		CHECK( infers_wff("x:bv[65535] + (0 / (y:bv[3] | {1})) = z:bv[65535]") );
		CHECK_FALSE( infers_wff("x:bv[65535] + (0 / {0}:bv[3]) = z:bv[65535]") );
	}

	TEST_CASE("a right shift that exhausts an unsigned word contributes no carry") {
		overflow_mode_scope exact(true);
		// Adding zero fits at the width limit, and also leaves x exactly two bits wide.
		CHECK( infers_wff("x:bv[65535] + (y:bv[3] >> {3}) = z:bv[65535]") );
		CHECK( infers_wff("x:bv + (y:bv[3] >> {3}) = z:bv[2]") );
		// Only at width 49 does the sum need a carry while the second factor adds no bits.
		CHECK( infers_wff("x:bv + (x >> {48}) = (x * (x >> {49})) << {1}") );
	}

	// Two different BA families on the two sides of one equation.
	TEST_CASE("conflicting families across an equation") {
		CHECK( !infers_wff("x:bv[8] = y:sbf") );
		CHECK( !infers_wff("o[t]:tau = i[t]:sbf") );
	}

	// Same variable annotated twice with incompatible types. This exercises
	// the resolver's unification failure rather than a local mismatch.
	TEST_CASE("one variable annotated with two families") {
		CHECK( !infers_wff("x:bv[8] = 0 && x:sbf = 0") );
	}

	// Bitvectors of different widths are distinct types, not implicitly
	// widened -- an explicit ((bv[16]) x:bv[8]) cast is required.
	TEST_CASE("bitvector widths do not implicitly unify") {
		CHECK( !infers_wff("x:bv[8] = y:bv[16]") );
	}

	// The conflict arms are per syntactic position, so a conflict nested
	// inside a quantifier body goes through the wff_ex / wff_all arms.
	TEST_CASE("conflicts inside quantifier bodies") {
		CHECK( !infers_wff("ex x (x:bv[8] = 0 && x:sbf = 0)") );
		CHECK( !infers_wff("all x (x:bv[8] = 0 && x:sbf = 0)") );
	}

	// A quantifier that binds a typed variable whose body contradicts the
	// binder's annotation.
	TEST_CASE("quantifier binder conflicting with its body") {
		CHECK( !infers_wff("ex x:bv[8] (x:sbf = 0)") );
	}

	// Terms, not just formulas, reject mixed families.
	TEST_CASE("conflicting families inside a term") {
		CHECK( !infers_bf("x:sbf + y:bv[8]") );
	}

	// min/max are bitvector-only builtins: operands from any other BA
	// family are a type-resolution error even when they are consistent
	// with each other.
	TEST_CASE("min/max reject non-bitvector operands") {
		CHECK( !infers_bf("min(x:sbf, y:sbf)") );
		CHECK( !infers_bf("max(x:sbf, y:sbf)") );
		CHECK( !infers_bf("min(x:sbf, y)") );
		CHECK( !infers_bf("max(x:sbf, y)") );
	}

	// Positive controls: consistent annotations must still be accepted, so
	// the rejections above are meaningful.
	TEST_CASE("consistent annotations are accepted") {
		CHECK( infers_wff("x:bv[8] = y:bv[8]") );
		CHECK( infers_wff("x:sbf = y:sbf") );
		CHECK( infers_bf("min(x:bv[8], y:bv[8])") );
		CHECK( infers_bf("max(x:bv[8], y:bv[8])") );
		CHECK( infers_wff("ex x:bv[8] (x = 0)") );
		CHECK( infers_wff("all x:bv[8] (x = 0)") );
		CHECK( infers_bf("x:bv[8] + y:bv[8]") );
		// An explicit cast is the sanctioned way to cross widths.
		CHECK( infers_wff("((bv[16]) x:bv[8]) = y:bv[16]") );
	}

	// A cast is a type boundary wherever it sits, not only as the direct
	// child of a comparison: its operand is typed from its own annotation
	// and must not be re-walked from the enclosing equation's scope (that
	// re-walk used to record a null replacement for the operand constant
	// and abort in update_default, or report a spurious width conflict
	// under a Boolean operator).
	TEST_CASE("cast nested under an operator keeps its boundary") {
		CHECK( infers_wff("((bv[16]) x:bv[8]) * y:bv[16] = z:bv[16]") );
		CHECK( infers_wff("y:bv[16] * ((bv[16]) x:bv[8]) = z:bv[16]") );
		CHECK( infers_wff("((bv[16]) x:bv[8]) + y:bv[16] = z:bv[16]") );
		CHECK( infers_wff("((bv[16]) { 255 }:bv[8]) * { 5 }:bv[16] = z:bv[16]") );
		CHECK( infers_wff("((bv[16]) { 255 }:bv[8]) & y:bv[16] = z:bv[16]") );
		CHECK( infers_wff("((bv[16]) x:bv[8]) * { 5 }:bv[16] > { 255 }:bv[16]") );
		CHECK( infers_wff("((bv[8]) (((bv[16]) x:bv[8]) * { 5 }:bv[16])) = z:bv[8]") );
		// bare cast as a Boolean operand: not the io variable `bv[16]`
		CHECK( infers_wff("(bv[16]) x:bv[8] & y:bv[16] = z:bv[16]") );
	}

	// A cast operand is typed from its own annotations, or from an
	// enclosing binder that declares the variable; an operand nobody
	// types is an inference error, not an untyped node for the solver to
	// abort on.
	TEST_CASE("cast operand typing") {
		CHECK( !infers_wff("(bv[8]) y = { 1 }:bv[8]") );
		CHECK( infers_wff("ex x:bv[8] ((bv[16]) x = { 5 }:bv[16])") );
		CHECK( infers_wff("(bv[8]) fall x:bv[4] x = { 1 }:bv[8]") );
		CHECK( !infers_wff("(bv[8]) fall x x = { 1 }:bv[8]") );
	}

	// A cast only ever targets a bitvector width, so a non-bitvector
	// operand is an inference error. Every one of these used to pass
	// inference untouched and abort inside the solver's cast translation
	// (Debug: "bv type must have explicit bitwidth"; Release: a core
	// dump) -- for a variable, an uninterpreted constant and a stream
	// alike, and for a bare term as much as for an atomic formula.
	TEST_CASE("cast operand must be a bitvector") {
		CHECK( !infers_wff("(bv[8]) x:sbf = y:bv[8]") );
		CHECK( !infers_wff("(bv[8]) x:tau = y:bv[8]") );
		CHECK( !infers_wff("(bv[8]) <:c>:tau = y:bv[8]") );
		CHECK( !infers_wff("(bv[8]) i1[t]:sbf = o1[t]:bv[8]") );
		CHECK( !infers_wff("ex x:sbf ((bv[8]) x = y:bv[8])") );
		CHECK( !infers_bf("(bv[8]) x:sbf") );
		CHECK( !infers_bf("(bv[8]) (x:sbf & y:sbf)") );
		// A nested cast's operand is judged by that cast, not the outer one.
		CHECK( !infers_wff("(bv[16]) ((bv[8]) x:sbf) = y:bv[16]") );
		// Positive controls: bitvector operands of any width stay accepted.
		CHECK( infers_wff("(bv[8]) x:bv[4] = y:bv[8]") );
		CHECK( infers_wff("(bv[8]) i1[t]:bv[4] = o1[t]:bv[8]") );
		CHECK( infers_bf("(bv[8]) x:bv[16]") );
	}

	// The other direction: the cast's RESULT is a member of the enclosing
	// atom's type scope, so it cannot meet a non-bitvector sibling, and
	// an untyped sibling takes the cast's own width.
	TEST_CASE("cast result unifies with its enclosing scope") {
		CHECK( !infers_wff("((bv[8]) x:bv[4]) & y:sbf = 0") );
		CHECK( !infers_wff("(bv[8]) x:bv[4] = y:sbf") );
		CHECK( !infers_wff("(bv[8]) x:bv[4] = y:tau") );
		CHECK( !infers_wff("(bv[8]) x:bv[4] = (bv[16]) y:bv[4]") );
		CHECK( infers_wff("(bv[8]) x:bv[4] = y") );
		CHECK( infers_wff("((bv[8]) x:bv[4]) & y = 0") );
		CHECK( infers_wff("(bv[8]) x:bv[4] = (bv[8]) y:bv[16]") );
		// The width an untyped sibling takes IS the cast's width.
		tref fm = tree<node_t>::get("(bv[8]) x:bv[4] = y", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( fm != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(fm);
		REQUIRE( inferred != nullptr );
		tref y = nullptr;
		for (tref v : tree<node_t>::get(inferred).select_all(is<node_t>(tau::variable)))
			if (tree<node_t>::get(v).to_str().rfind("y", 0) == 0) y = v;
		REQUIRE( y != nullptr );
		CHECK( tree<node_t>::get(y).get_ba_type() == bv_type_id<node_t>(8) );
	}
}

// Definitions and calls need the scopes of a whole specification.
namespace {

// True when the definitions block parses AND type inference succeeds.
bool infers_defs(const std::string& src) {
	tref parsed = tree<node_t>::get(src, parse_opts_definitions_no_infer).value_or(nullptr);
	if (!parsed) return false;
	auto [inferred, _] = infer_ba_types<node_t>(parsed);
	return inferred != nullptr;
}

// Same, for a whole spec (definitions plus a main formula).
bool infers_spec(const std::string& src) {
	tref parsed = tree<node_t>::get(src, parse_opts_no_infer).value_or(nullptr);
	if (!parsed) return false;
	auto [inferred, _] = infer_ba_types<node_t>(parsed);
	return inferred != nullptr;
}

} // namespace

TEST_SUITE("ba_types_inference: conflicts in definitions and references") {

	TEST_CASE("a call completes the other side's family") {
		const std::string defs = "f(x):bv[8] := x'. ";
		CHECK( infers_spec(defs + "f(a) = b:bv.") );
		CHECK( infers_spec(defs + "f(a) + {1} = b:bv.") );
		CHECK( !infers_spec(defs + "f(a) = b:int.") );
	}

	TEST_CASE("a fallback call shares the result type of the fixed point") {
		const std::string defs = "f[0](x):bv[2] := 0. "
			"f[n](x):bv[2] := f[n-1](x)'. ";
		const std::string use = "(f(a):bv[2] fallback g(a)) = {1}.";
		for (bool off : { false, true }) {
			overflow_mode_scope mode(off);
			CHECK( infers_spec(defs + "g(x):bv[2] := x. " + use) );
			CHECK( !infers_spec(defs + "g(x):bv[3] := x. " + use) );
		}
	}

	TEST_CASE("an unindexed head owns its signature beside an indexed head") {
		overflow_mode_scope exact(true);
		const std::string defs = "f[0](b:bv[16]) := b. f(a:bv[8]) := a. ";
		CHECK( infers_spec(defs + "f({1}:bv[8]) = {1}:bv[8].") );
		CHECK( !infers_spec(defs + "f({1}:bv[16]) = {1}:bv[16].") );
	}

	TEST_CASE("a functional definition body conflicting with its parameter") {
		CHECK( !infers_defs("f(x:bv[8]) := x:sbf.") );
	}

	TEST_CASE("a predicate definition body conflicting with its parameter") {
		CHECK( !infers_defs("f(x:bv[8]) := x:sbf = 0.") );
	}

	// One type covers the head, body and parameters of a function.
	TEST_CASE("TI-1: a reference argument of the wrong family is rejected") {
		CHECK( !infers_defs("f(x:bv[8]) := x."
				    "g(y:sbf) := f(y).") );
	}

	// Two calls to differently typed definitions in a scope that has no
	// type of its own: only the first definition in structural order used
	// to be consulted, so the atom was accepted or rejected depending on
	// how the two calls happened to be ordered.
	TEST_CASE("calls to differently typed definitions in an untyped scope are rejected") {
		CHECK( !infers_spec("f(x:bv[8]) := x. g(x:sbf) := x."
				    "ex y f(y) = g(y).") );
		CHECK( !infers_spec("f(x:bv[8]) := x. g(x:sbf) := x."
				    "ex y g(y) = f(y).") );
	}

	TEST_CASE("calls to equally typed definitions in an untyped scope are accepted") {
		CHECK( infers_spec("f(x:bv[8]) := x. g(x:bv[8]) := x."
				   "ex y f(y) = g(y).") );
	}

	// fp_fallback accepts first | last | capture | ref | wff | bf
	// (parser/tau.tgf), so a fallback carries its own inferable expression
	// and its own conflict arm, separate from the definition it guards.

	// These stop at infer_ba_types and never execute the spec -- see TI-2
	// for why executing one of them is not an option.

	// TI-2 (FIXED) -- a fallback whose type conflicts with the reference it
	// guards used to be ACCEPTED, while the same annotation one position to
	// the left (a definition body) was rejected.
	//
	// Cause: a fallback is written at the call site, inside whatever scope
	// encloses the reference, but infer_ba_types opened a fresh scope for
	// the whole ref-with-fallback ("we must deal with it as a rec
	// relation"). That is right for the reference's own arguments and wrong
	// for the fallback: `x:sbf` shadowed the enclosing `x:bv[8]` instead of
	// conflicting with it. The fallback's typeables are now checked against
	// the enclosing scope before the new scope hides them.
	//
	// It mattered beyond tidiness: `tau <spec> -q` on this exact sample
	// produced no result within a 120s timeout, where the matching-fallback
	// version below reaches execution immediately. That is also why this
	// suite asserts at inference level only -- an execution-level assertion
	// would have hung the suite rather than failed it.
	TEST_CASE("TI-2: a conflicting bf fallback is rejected") {
		CHECK( !infers_spec("g[n](x:bv[8]) := g[n-1](x)."
				    "g[0](x:bv[8]) := x."
				    "all x:bv[8] (g(x) fallback x:sbf) = 0.") );
	}

	TEST_CASE("a matching bf fallback is accepted") {
		CHECK( infers_spec("g[n](x:bv[8]) := g[n-1](x)."
				   "g[0](x:bv[8]) := x."
				   "all x:bv[8] (g(x) fallback x) = 0.") );
	}

	TEST_CASE("a reference used as the fallback is itself typed") {
		CHECK( infers_spec("f(x:bv[8]) := x."
				   "g[n](x:bv[8]) := g[n-1](x)."
				   "g[0](x:bv[8]) := x."
				   "all x:bv[8] (g(x) fallback f(x)) = 0.") );
	}

	TEST_CASE("consistent definitions and references are accepted") {
		CHECK( infers_defs("f(x:bv[8]) := x.") );
		CHECK( infers_defs("f(x:bv[8]) := x:bv[8] = 0.") );
		CHECK( infers_defs("f(x:bv[8]) := x."
				   "g(y:bv[8]) := f(y).") );
	}
}

TEST_SUITE("ba_types_inference: io definitions, binders and fallbacks") {

	// A bv[8] function recurrence for the fallback calls below.
	static const std::string g_bv8 =
		"g[n](x:bv[8]) := g[n-1](x). g[0](x:bv[8]) := x. ";

	TEST_CASE("a typed io definition seeds its stream") {
		tref parsed = tree<node_t>::get(
			"i1 : sbf := in console. o1[t] = i1[t].",
			parse_opts_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		trefs streams = tree<node_t>::get(inferred).select_top(
			is<node_t, tau::variable>);
		CHECK( streams.size() == 2 );
		for (tref v : streams) {
			CAPTURE( get_var_name<node_t>(v) );
			CHECK( tree<node_t>::get(v).get_ba_type()
				== sbf_type_id<node_t>() );
		}
	}

	TEST_CASE("an io definition needs a complete type and one type") {
		// a bare family has no sibling to take its parameter from
		CHECK( !infers_spec("i1 : bv := in console. o1[t] = i1[t].") );
		CHECK( !infers_spec("i1 : sbf := in console. "
				    "i1 : tau := in console. o1[t] = i1[t].") );
		CHECK( !infers_spec("i1 : sbf := in console. o1[t] = i1[t]:tau.") );
	}

	TEST_CASE("definition heads and bodies reject conflicting annotations") {
		CHECK( !infers_defs("f(x:sbf, x:tau) := x.") );
		CHECK( !infers_defs("p(x:sbf, x:tau) := x = 0.") );
		CHECK( !infers_defs("f(x:sbf):tau := x.") );
		CHECK( !infers_defs("f(x) := x:sbf | x:tau.") );
		CHECK( !infers_defs("f(x):tau := y:sbf.") );
		CHECK( !infers_defs("f(x) := 1:sbf | 1:tau.") );
		CHECK( !infers_defs("f(x) := x | { 1 }:sbf | { 0 }:tau.") );
	}

	TEST_CASE("a raw order waits for the width of arithmetic on either side") {
		auto opts = parse_opts_wff_no_infer;
		opts.reget_with_hooks = true;
		for (const char* text : { "x + y <= z", "z <= x + y" }) {
			tref fm = tau::get(text, opts).value_or(nullptr);
			REQUIRE(fm != nullptr);
			CHECK(tau::get(fm).child_is(tau::bf_lteq));
			tref sum = tau::get(fm).find_top(is<node_t>(tau::bf_add));
			REQUIRE(sum != nullptr);
			CHECK(tau::get(sum).get_ba_type() == 0);
		}
	}

	TEST_CASE("a call over finite traces leaves the working width open") {
		tref fm = tau::get("((bv[8]) x) + f(y) <= z",
			parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE(fm != nullptr);
		const auto saved = std::exchange(ltl_semantics_param, "finite");
		tref kept = reget_read_now<node_t>(fm);
		ltl_semantics_param = saved;
		REQUIRE(kept != nullptr);
		tref sum = tau::get(kept).find_top(is<node_t>(tau::bf_add));
		REQUIRE(sum != nullptr);
		CHECK(tau::get(sum).get_ba_type() == 0);
	}

	TEST_CASE("a call inside a definition must match the callee's type") {
		CHECK( !infers_defs("g(x:sbf) := x. f(x:tau) := g(x).") );
		CHECK( !infers_defs("f(x:tau) := g(x). g(x:sbf) := x.") );
		CHECK( !infers_defs("f(x:tau) := g(x). g(y) := h(y). h(z:sbf) := z.") );
		CHECK( !infers_defs("g(x):sbf := x. f(x):tau := g(x).") );
		CHECK( infers_defs("g(x:sbf) := x. f(x:sbf) := g(x).") );
		CHECK( infers_defs("f(x:tau) := g(x). g(x:tau) := x = 0.") );
	}

	TEST_CASE("a binder must agree with a cast operand it binds") {
		CHECK( !infers_wff("ex x:bv[8] ((bv[16]) x:bv[4] = 0)") );
		CHECK( !infers_wff("ex x:bv[8] ((bv[16]) (x:bv[4] & x:bv[8]) = 0)") );
		CHECK( infers_wff("ex x:bv[8] ((bv[16]) x:bv[8] = 0)") );
	}

	TEST_CASE("terms, commands and reference arguments reject conflicts") {
		CHECK( !infers_bf("x:sbf & x:tau") );
		CHECK( !infers("n x:sbf & x:tau", parse_opts_cli_no_infer) );
		CHECK( !infers("n x:sbf = x:tau", parse_opts_cli_no_infer) );
		CHECK( !infers("n f(x:sbf) & f(x:tau)", parse_opts_cli_no_infer) );
		CHECK( infers("n x:sbf = 0", parse_opts_cli_no_infer) );
		CHECK( !infers_wff("all x:sbf p(x:tau)") );
		CHECK( !infers_wff("all x:sbf p(x:tau, y)") );
		CHECK( !infers_spec("f(x) := x. f(x:sbf, x:tau) = 0.") );
		CHECK( !infers_spec("f(x:sbf) := x. f(y:tau) = 0.") );
		CHECK( !infers_spec("f(x:sbf) := x. ex x:sbf f(x:tau) = 0.") );
	}

	TEST_CASE("a fallback call checks its arguments and its fallback") {
		CHECK( !infers_spec(g_bv8 + "(g(x:sbf, x:tau) fallback 0) = 0.") );
		CHECK( !infers_spec(g_bv8 + "(g(x) fallback (x:sbf | x:tau)) = 0.") );
		CHECK( !infers_spec(g_bv8 + "(g(x:bv[8]):sbf fallback 0) = 0.") );
		CHECK( !infers_spec(g_bv8 + "(g(x:bv[8]) fallback y:sbf) = 0.") );
		CHECK( !infers_spec(g_bv8 + "(g(x:sbf) fallback y:bv[8]) = 0.") );
		CHECK( !infers_spec(g_bv8 + "(g(x) fallback (1:sbf | 1:tau)) = 0.") );
		CHECK( !infers_spec(g_bv8 + "(g(x) fallback (1:bv[8] | { 2 }:bv[16])) = 0.") );
		CHECK( !infers_spec("h(x:sbf) := x. g[n](x) := g[n-1](x). "
				    "g[0](x) := x. (g(x:bv[8]) fallback h(x)) = 0.") );
		CHECK( !infers_spec("h(x:sbf) := x. g[n](x) := g[n-1](x). "
				    "g[0](x) := x. (g(x) fallback h(x):tau) = 0.") );
		CHECK( !infers_spec("p[n](x) := p[n-1](x). p[0](x:sbf) := x = 0. "
				    "p(x:sbf, x:tau) fallback T.") );
		// a fallback agreeing with its enclosing binder is accepted
		CHECK( infers_spec(g_bv8 + "all x:bv[8] (g(x) fallback x:bv[8]) = 0.") );
	}

	TEST_CASE("a predicate fallback may itself be a reference") {
		CHECK( infers_spec("q(x:sbf) := x = 0. p[n](x) := p[n-1](x). "
				   "p[0](x:sbf) := x = 0. p(x:sbf) fallback q(x).") );
		CHECK( infers_spec("q(x) := x = 0. p[n](x) := p[n-1](x). "
				   "p[0](x) := x = 0. p(x) fallback q(x).") );
	}
}

TEST_SUITE("a constant in a cast operand") {

	// The operand of the cast, typed, and the types of its constants.
	void check_operand(const char* src, size_t x_type,
		std::vector<size_t> expected_ctes)
	{
		CAPTURE(src);
		tref parsed = tau::get(src, parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", x_type}, {"y", bv8_type_id<node_t>()} };
		CHECK( check_vars(inferred, expected) );
		CHECK( check_ctes(inferred, expected_ctes) );
	}

	TEST_CASE("a constant takes the type of its sibling, not the cast type") {
		const size_t bv16 = bv16_type_id<node_t>();
		check_operand("(bv[8]) (x:bv[16] >> {8}) = y", bv16, { bv16 });
		check_operand("(bv[8]) (x:bv[16] + {8}) = y", bv16, { bv16 });
		check_operand("(bv[8]) (x:bv[16] & {255}) = y", bv16, { bv16 });
		check_operand("(bv[8]) (x:bv[16] << {4}) = y", bv16, { bv16 });
	}

	TEST_CASE("a parameter annotation takes the type of its sibling") {
		const size_t bv16 = bv16_type_id<node_t>();
		check_operand("(bv[8]) (x:bv[16] >> {8}:bv) = y", bv16, { bv16 });
	}

	TEST_CASE("a nested cast gives its own type to its sibling") {
		check_operand("(bv[8]) ((bv[16]) x:bv[32] >> {8}) = y",
			bv_type_id<node_t>(32), { bv16_type_id<node_t>() });
	}

	TEST_CASE("an operand without a typed leaf stays an error") {
		CHECK( !infers_wff("(bv[8]) ({1} + {2}) = y") );
	}

	TEST_CASE("a cast keeps its boundary: (bv[16]) x:bv[8] = c") {
		tref parsed = tau::get("(bv[16]) x:bv[8] = c",
			parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		REQUIRE( inferred != nullptr );
		auto expected = std::vector<std::pair<std::string, size_t>> {
			{"x", bv8_type_id<node_t>()}, {"c", bv16_type_id<node_t>()} };
		CHECK( check_vars(inferred, expected) );
	}
}

TEST_SUITE("a cast beside typed arithmetic") {

	// tau_spec::get infers each part, then the whole spec once more.
	bool spec_infers(const std::string& main) {
		api<node_t>::reset_definitions();
		tau_spec<node_t> spec;
		REQUIRE( spec.parse("o1 : bv[8] := out console.\n"
			"o2 : bv[8] := out console.\n"
			"o3 := out console.\n" + main) );
		bool inferred = spec.get().has_value();
		api<node_t>::reset_definitions();
		return inferred;
	}

	TEST_CASE("a cast of the same stream") {
		CHECK( spec_infers("o1[t] = o1[t-1] + {1} && o1[t] = (bv[8]) o1[t].") );
	}

	TEST_CASE("a typed constant") {
		CHECK( spec_infers("o1[t] = o1[t-1] + {1}:bv[8] && o1[t] = (bv[8]) o1[t].") );
	}

	TEST_CASE("the cast first") {
		CHECK( spec_infers("o1[t] = (bv[8]) o1[t] && o1[t] = o1[t-1] + {1}.") );
	}

	TEST_CASE("a cast of another stream") {
		CHECK( spec_infers("o1[t] = o1[t-1] + {1} && o2[t] = (bv[8]) o2[t].") );
	}

	TEST_CASE("no cast") {
		CHECK( spec_infers("o1[t] = o1[t-1] + {1} && o2[t] = o2[t].") );
	}

	TEST_CASE("a cast of a typed constant") {
		CHECK( spec_infers("o1[t] = o1[t-1] + {1} && o2[t] = (bv[8]) {3}:bv[8].") );
	}

	TEST_CASE("a disjunction") {
		CHECK( spec_infers("o1[t] = o1[t-1] + {1} || o1[t] = (bv[8]) o1[t].") );
	}

	TEST_CASE("arithmetic without a type stays an error") {
		CHECK( !spec_infers("o3[t] = o3[t-1] + o3[t-1].") );
	}
}

TEST_SUITE("arithmetic over a type without arithmetic") {

	// The report of the refused formula @p src.
	std::string refusal(const char* src) {
		CAPTURE(src);
		tref parsed = tau::get(src, parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		report rep;
		auto [inferred, _] = infer_ba_types<node_t>(parsed, nullptr, nullptr,
			{ .diagnostics = &rep });
		CHECK( inferred == nullptr );
		std::stringstream ss;
		ss << rep;
		return ss.str();
	}

	const std::string by_default = ", so it takes the default type. The type ";
	const std::string no_arithmetic = " has no arithmetic operations";

	TEST_CASE("a term with no type names the default type as the cause") {
		const std::string text = refusal("x + y = 0");
		CAPTURE(text);
		CHECK( text.find("No type found for x+y" + by_default)
			!= std::string::npos );
		CHECK( text.find(no_arithmetic) != std::string::npos );
	}

	TEST_CASE("a written type is named alone") {
		const std::string text = refusal("x:sbf + y = 0");
		CAPTURE(text);
		CHECK( text.find("The type :sbf" + no_arithmetic)
			!= std::string::npos );
		CHECK( text.find("No type found") == std::string::npos );
	}

	TEST_CASE("an opposite that took the default type under overflow off") {
		overflow_mode_scope exact(true);
		const std::string text = refusal("x + (-y) = 0");
		CAPTURE(text);
		CHECK( text.find("No type found for ") != std::string::npos );
		CHECK( text.find(by_default) != std::string::npos );
	}
}

TEST_SUITE("ba_types lookups and buildability") {

	// An id past the registered types is reported, not clamped.
	TEST_CASE("an unregistered type id has no name and no type tree") {
		const size_t past = ba_types<node_t>::count();
		CHECK( !ba_types<node_t>::name(past).has_value() );
		CHECK( !ba_types<node_t>::type_tree(past).has_value() );
	}

	// Only the binary term operators have a buildability answer.
	TEST_CASE("a negation is not buildable from two operands") {
		tref x = tau::get("x", parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( x != nullptr );
		CHECK( !is_buildable<node_t>(tau::bf_neg, x, x) );
		CHECK( is_buildable<node_t>(tau::bf_or, x, x) );
	}
}

TEST_SUITE("ba_types_inference: leaf updates report what update_tref reports") {

	// The scope types the canonical form of @p leaf as @p scope_type, while
	// the leaf itself carries its own annotation.
	std::variant<tref, inference_error, parse_error> update_leaf_in_scope(
			const char* src, size_t nt, size_t scope_type) {
		tref parsed = tau::get(src, parse_opts_bf_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		tref leaf = tau::get(parsed).find_top(
			[nt](tref n) { return tau::get(n).is(nt); });
		REQUIRE( leaf != nullptr );
		type_scoped_resolver<node_t> resolver;
		resolver.open({ { canonize<node_t>(leaf), scope_type } });
		auto types = resolver.current_types();
		return nt == tau::ba_constant
			? update_ba_constant<node_t>(resolver, leaf, types, {})
			: update_tref<node_t>(resolver, leaf, types, {});
	}

	TEST_CASE("a variable whose annotation does not unify with its scope") {
		auto updated = update_leaf_in_scope("x:bv[16]", tau::variable,
			bv8_type_id<node_t>());
		CHECK( std::holds_alternative<inference_error>(updated) );
	}

	TEST_CASE("a constant whose annotation does not unify with its scope") {
		auto updated = update_leaf_in_scope("{ 1 }:bv[16]", tau::ba_constant,
			bv8_type_id<node_t>());
		CHECK( std::holds_alternative<inference_error>(updated) );
	}

	TEST_CASE("a constant whose annotation unifies with its scope is parsed") {
		auto updated = update_leaf_in_scope("{ 1 }:bv[16]", tau::ba_constant,
			bv16_type_id<node_t>());
		REQUIRE( std::holds_alternative<tref>(updated) );
		CHECK( tau::get(std::get<tref>(updated)).get_ba_type()
			== bv16_type_id<node_t>() );
	}
}

TEST_SUITE("ba_types_inference: an annotation naming a type the pack does not own") {

	TEST_CASE("in a predicate call") {
		tref parsed = tau::get("p(y:foo)", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("in a predicate call beside an atom") {
		tref parsed = tau::get("p(y:foo) && x = 0", parse_opts_wff_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}

	TEST_CASE("in a predicate definition") {
		tref parsed = tau::get("p(x:foo) := q(x). p(y).", parse_opts_no_infer).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		auto [inferred, _] = infer_ba_types<node_t>(parsed);
		CHECK( inferred == nullptr );
	}
}

TEST_SUITE("ba_types_inference: the constants of type tau of one command") {

	TEST_CASE("every one is read, however many there are") {
		use_hooks_guard<node_t> hooks_off(false);
		constexpr size_t n = 5000;
		tref fm = tau::_F();
		for (size_t k = 0; k < n; ++k) {
			tref atom = tau::get("{ [t = " + std::to_string(k)
				+ "] }:tau = 0", parse_opts_wff_no_infer).value_or(nullptr);
			REQUIRE( atom != nullptr );
			fm = tau::build_wff_or(fm, atom);
		}
		const auto bodies = tau_constant_bodies<node_t>(fm, nullptr, nullptr);
		CHECK( bodies.size() == n );
	}
}
