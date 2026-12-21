// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The shared command line and CSV words; see cli.h.

#include "cli.h"

#include <sstream>

namespace bench {

unsigned to_unsigned(const std::string& s, const std::string& flag) {
	if (s.empty() || s.find_first_not_of("0123456789") != std::string::npos
		|| s.size() > 9) throw std::invalid_argument(
			flag + ": not an unsigned integer: '" + s + "'");
	return static_cast<unsigned>(std::stoul(s));
}

double to_seconds(const std::string& s, const std::string& flag) {
	char* end = nullptr;
	const double v = std::strtod(s.c_str(), &end);
	if (*end || !(v > 0)) throw std::invalid_argument(
		flag + ": not a positive number: '" + s + "'");
	return v;
}

std::vector<std::string> to_items(const std::string& s,
	const std::string& flag)
{
	std::vector<std::string> out;
	std::istringstream is(s);
	for (std::string item; std::getline(is, item, ',');)
		out.push_back(item);
	if (out.empty()) throw std::invalid_argument(flag + ": empty list");
	return out;
}

std::vector<unsigned> to_list(const std::string& s, const std::string& flag) {
	std::vector<unsigned> out;
	for (const std::string& item : to_items(s, flag))
		out.push_back(to_unsigned(item, flag));
	return out;
}

std::string csv_safe(std::string s) {
	for (char& c : s) if (c == ',' || c == '\n') c = ';';
	return s;
}

std::string word(const child_run& r) {
	switch (r.how) {
	case child_run::end::answered:      return r.answer.value;
	case child_run::end::timeout:       return "timeout";
	case child_run::end::parse_timeout: return "parse-timeout";
	case child_run::end::out_of_memory: return "out-of-memory";
	case child_run::end::error:         break;
	}
	return "error(" + csv_safe(r.reason) + ")";
}

std::string outcome(const std::string& oracle, const child_run& engine,
	char expected)
{
	const std::string want(1, expected);
	if ((oracle == "T" || oracle == "F") && oracle != want)
		return "GENERATOR?";
	if (const std::string got = word(engine); got == "T" || got == "F")
		return got == want ? "correct" : "WRONG";
	switch (engine.how) {
	case child_run::end::answered:
		// the engine's own exit at its limit counts as the runner's kill
		return engine.answer.value == "timeout" ? "timeout" : "undecided";
	case child_run::end::timeout:       return "timeout";
	case child_run::end::parse_timeout: return "parse-timeout";
	case child_run::end::out_of_memory: return "out-of-memory";
	case child_run::end::error:         break;
	}
	return "error";
}

} // namespace bench
