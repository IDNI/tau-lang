// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Independent accounts from tau_account_rules_repro.py, plus its amount echo.
// Run a fresh process for each of {fresh,reuse,prepared} N. Redirect stdout
// to the null device. Time the process to include opening and preparation.
#include "tau.h"
#include "prepared_step.h"

#include <array>
#include <charconv>
#include <iostream>
#include <limits>
#include <string_view>

using namespace idni::tau_lang;
using engine = api<tau_pack::node_t>;
using words = prepared_step::values;

// Zero selects a template with three host-supplied approver IDs. These
// inputs are trusted account configuration, never supplied by the signer.
static std::string rule(unsigned account) {
	auto key = [&](unsigned slot) {
		return (account ? "{ " + std::to_string(3 * account + slot + 1) + " }"
			: "i" + std::to_string(28 + slot) + "[t]") + ":bv[16]";
	};
	return "always ((o1[t]:bv[24] = i1[t]:bv[24]) && (("
		"(i1[t]:bv[24] > { 100000 }:bv[24] && i20[t]:bv[16] != " + key(2) + ") || "
		"(i1[t]:bv[24] > { 10000 }:bv[24] && i19[t]:bv[16] != " + key(1) + ") || "
		"(i1[t]:bv[24] > { 1000 }:bv[24] && i18[t]:bv[16] != " + key(0) + ")) "
		"? (o5[t]:bv[24] = 0) : (o5[t]:bv[24] = { 1 }:bv[24]))).";
}

static bool ordinary(auto& run, const words& in, const words& expected) {
	size_t t = static_cast<size_t>(run.time_point);
	std::map<stream_at, std::string> inputs, outputs;
	for (const auto& [name, v] : in) inputs[{name, t}] = std::to_string(v);
	for (const auto& [name, v] : expected) outputs[{name, t}] = std::to_string(v);
	auto result = engine::step(run, std::move(inputs));
	result.print_pending();
	return result.has_value() && *result == outputs;
}

int main(int argc, char** argv) {
	if (argc != 3) return 2;
	std::string_view mode = argv[1], count = argv[2];
	unsigned n;
	auto [end, ec] = std::from_chars(count.data(), count.data() + count.size(), n);
	if (ec != std::errc{} || end != count.data() + count.size() || !n
		|| n > (std::numeric_limits<uint16_t>::max() - 3) / 3
		|| (mode != "fresh" && mode != "reuse" && mode != "prepared")) return 2;
	auto init = tau_init<tau_pack::node_t>();
	init.print_pending();
	if (!init.has_value()) return 1;
	std::optional<interpreter<tau_pack::node_t>> run;
	std::optional<prepared_step> plan;
	if (mode != "fresh") {
		auto opened = engine::get_interpreter(rule(0));
		opened.print_pending();
		if (!opened.has_value()) return 1;
		if (mode == "prepared") {
			auto p = prepared_step::make(*opened);
			p.print_pending();
			if (!p.has_value() || !*p) return 1;
			plan = std::move(*p);
		} else run.emplace(std::move(*opened));
	}
	// Cross all signer subsets with each boundary and its successor.
	constexpr std::array amounts{0u, 1000u, 1001u, 10000u, 10001u, 100000u,
		100001u, (1u << 24) - 1};
	constexpr std::array limits{1000u, 10000u, 100000u};
	constexpr unsigned subsets = 1u << limits.size();
	for (unsigned k = 1; k <= n; ++k) {
		unsigned amount = amounts[((k - 1) / subsets) % amounts.size()];
		words in{{"i1", amount}};
		bool allow = true;
		for (unsigned j = 0; j < limits.size(); ++j) {
			unsigned id = 3 * k + j + 1;
			bool present = ((k - 1) & (1u << j)) != 0;
			in["i" + std::to_string(18 + j)] = present ? id : 0;
			if (mode != "fresh") in["i" + std::to_string(28 + j)] = id;
			if (amount > limits[j] && !present) allow = false;
		}
		words expected{{"o1", amount}, {"o5", allow}};
		if (mode == "fresh") {
			auto opened = engine::get_interpreter(rule(k));
			opened.print_pending();
			if (!opened.has_value() || !ordinary(*opened, in, expected)) return 1;
		} else if (plan) {
			if (plan->evaluate(in) != expected) return 1;
		} else if (!ordinary(*run, in, expected)) return 1;
	}
	std::cerr << mode << " checked " << n << " accounts\n";
}
