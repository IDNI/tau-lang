// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// One syntax for the values of a bitvector: every form a formula accepts
// reads as the same value on an input, a bare decimal is the number it names
// there, and what a run writes reads back as itself.

#include "test_init.h"
#include "test_tau_helpers.h"

using tau_api = api<node_t>;

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

#ifdef TAU_PACK_HAS_BA_BV

namespace {

std::string text_of(const report& rep) {
	std::ostringstream os;
	os << rep;
	return os.str();
}

// The number whose binary digits are @p bits, in base ten and sixteen.
std::string decimal(const std::string& bits) {
	std::string digits = "0"; // the last digit first
	for (char b : bits) {
		int carry = b - '0';
		for (char& d : digits) {
			const int x = 2 * (d - '0') + carry;
			d = static_cast<char>('0' + x % 10);
			carry = x / 10;
		}
		if (carry) digits.push_back(static_cast<char>('0' + carry));
	}
	return { digits.rbegin(), digits.rend() };
}
std::string hexadecimal(std::string bits) {
	while (bits.size() % 4) bits.insert(bits.begin(), '0');
	std::string hex;
	for (size_t i = 0; i < bits.size(); i += 4)
		hex += "0123456789abcdef"[std::stoi(bits.substr(i, 4),
			nullptr, 2)];
	return hex;
}

// The digits in an output, without the braces of the number one.
std::string digits_of(const std::string& written) {
	std::string d;
	for (char c : written) if (std::isdigit((unsigned char)c)) d += c;
	return d;
}

struct echo {
	interpreter<node_t> i;
	static echo of(const std::string& type) {
		tau_api::reset_definitions();
		auto made = tau_api::get_interpreter("always o1[t]:" + type
			+ " = i1[t]:" + type + ".");
		REQUIRE_MESSAGE(made.has_value(), text_of(made.report()));
		return { std::move(made.value()) };
	}
	result<tau_api::step_outcome> give(const std::string& value) {
		return tau_api::take_step(i, { { "i1", value } });
	}
	std::string written(const std::string& value) {
		auto r = give(value);
		if (!r.has_value()) return "refused: " + text_of(r.report());
		return r.value().outputs.begin()->second.text;
	}
};

} // namespace

TEST_SUITE("bitvector values on an input") {

	TEST_CASE("every form of a value is that value, and it reads back") {
		for (size_t width : std::initializer_list<size_t>{ 1, 2, 8, 24, 64,
			384 }) {
			const std::string type = "bv[" + std::to_string(width) + "]";
			auto run = echo::of(type);
			const std::string zeros(width, '0'), top(width, '1');
			std::vector<std::string> values{ zeros, top,
				zeros.substr(1) + "1", top.substr(1) + "0" };
			if (width > 1) values.push_back(zeros.substr(2) + "10");
			for (const std::string& bits : values) {
				const std::string n = decimal(bits),
					hex = "#x" + hexadecimal(bits), bin = "#b" + bits;
				CAPTURE(type);
				CAPTURE(n);
				const std::string written = run.written(n);
				CHECK(digits_of(written) == n);
				for (const std::string& form : { "{" + n + "}",
					"{ " + n + " }:" + type, "{ " + bin + " }:" + type,
					bin, written })
				{
					CAPTURE(form);
					CHECK(run.written(form) == written);
				}
				// the hexadecimal digits of another width are wider
				if (width % 4) continue;
				CHECK(run.written(hex) == written);
				CHECK(run.written("{ " + hex + " }:" + type) == written);
			}
		}
	}

	// A formula keeps a bare 1 as the top, all ones; braced, and on an
	// input, it is the number one.
	TEST_CASE("the number one and the top") {
		auto run = echo::of("bv[8]");
		CHECK(run.written("1") == "{ 1 }");
		CHECK(run.written("255") == "255");
		for (const auto& [formula, expected] :
			std::vector<std::pair<std::string, std::string>>{
				{ "1", "255" }, { "{ 1 }", "{ 1 }" } })
		{
			tau_api::reset_definitions();
			auto i = tau_api::get_interpreter(
				"always o1[t]:bv[8] = " + formula + ".");
			REQUIRE_MESSAGE(i.has_value(), text_of(i.report()));
			auto r = tau_api::take_step(i.value(), {});
			REQUIRE_MESSAGE(r.has_value(), text_of(r.report()));
			CHECK(r.value().outputs[{ "o1", 0 }].text == expected);
		}
	}

	TEST_CASE("a value too wide, or with a type and no braces, is refused") {
		auto run = echo::of("bv[8]");
		for (const char* value : { "256", "{256}", "{ 300 }:bv[8]",
			"200:bv[8]", "{ 5 }:bv[16]" })
		{
			CAPTURE(value);
			CHECK(!run.give(value).has_value());
		}
		// the run goes on
		CHECK(run.written("7") == "7");
	}

	TEST_CASE("a bare number in a formula: the error names the braces") {
		auto named = [](const report& rep) {
			const std::string why = text_of(rep);
			INFO(why);
			CHECK(why.find("{ 200 }") != std::string::npos);
		};
		const std::string spec = "always o1[t]:bv[8] = 200";
		auto built = tau_api::get_interpreter(spec + ".");
		CHECK(!built.has_value());
		named(built.report());
		auto asked = tau_api::sat(spec + ".");
		CHECK(!asked.has_value());
		named(asked.report());
		auto run = echo::of("bv[8]");
		auto updated = tau_api::update(run.i, spec);
		CHECK(!updated.has_value());
		named(updated.report());
	}
}

#endif // TAU_PACK_HAS_BA_BV
