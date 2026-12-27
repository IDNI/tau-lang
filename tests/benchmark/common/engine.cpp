// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The questions to the tau library; see engine.h. The node pack is the one the
// anti-prenex suites run on (bitvectors plus Bool).

#include "tau.h"
#include "anti_prenex/anti_prenex.h"

#include "engine.h"

#include <algorithm>
#include <cctype>
#include <stdexcept>

#include <malloc.h>

namespace bench {

using namespace idni::tau_lang;

namespace {

using node_t = node<bv, Bool>;
using tau = tree<node_t>;
using steady = std::chrono::steady_clock;

tref parse(const std::string& text) {
	if (!tau_init<node_t>().has_value()) throw std::runtime_error(
		"the tau library does not initialise");
	// Stream variables such as `i1_3` need multi-letter names.
	api<node_t>::set_charvar(false);
	auto parsed = tau::get(text);
	if (!parsed.has_value() || !parsed.value()) throw std::runtime_error(
		"the formula does not parse");
	auto spec = get_nso_rr<node_t>(parsed.value());
	if (!spec.has_value() || !spec.value().main) throw std::runtime_error(
		"the formula does not parse");
	// The parser keeps its Earley state until its next parse; a trivial one
	// frees it for the question to reuse under the cap.
	(void)tau::get(std::string("T"));
	malloc_trim(0);
	parse_done();
	return spec.value().main->get();
}

// A verdict value is one word, so the first error line loses its blanks and
// commas.
std::string error_word(const result<tref>& r) {
	std::string line;
	idni::diagnostics::sinks first;
	first.error = [&](std::string_view l) { if (line.empty()) line = l; };
	r.report().print(first, idni::term::colors(false));
	line.resize(std::min(line.find('\n'), line.size()));
	for (char& c : line) if (std::isspace((unsigned char) c) || c == ',') c = '_';
	return "error(" + line + ")";
}

} // namespace

verdict engine_verdict(const std::string& formula, double timeout_s,
	bool residual)
{
	const tref phi = parse(formula);
	// The call exits by itself before the runner kills the child.
	const double limit_s = timeout_s - std::min(1.0, timeout_s / 10);
	const steady::time_point start = steady::now();
	const auto got = anti_prenexing::anti_prenex<node_t>(phi,
		anti_prenexing::keep_no_functional<node_t>,
		std::chrono::duration_cast<steady::duration>(
			std::chrono::duration<double>(limit_s)));
	const double ms = ms_since(start);
	if (got.has_error()) return { error_word(got), 0, ms };
	if (report_has_code(got.report(), code::warning))
		return { "timeout", 0, ms };
	const auto& answer = tau::get(got.value());
	verdict v{ "open", 0, ms, residual ? answer.to_str() : "" };
	if (answer.equals_T()) v.value = "T";
	else if (answer.equals_F()) v.value = "F";
	else v.binders = answer.select_all(is_child_quantifier<node_t>).size();
	return v;
}

verdict oracle_verdict(const std::string& formula) {
	const tref phi = parse(formula);
	const steady::time_point start = steady::now();
	const auto status = bv_formula_sat_status<node_t>(phi);
	const double ms = ms_since(start);
	// A translation error and a declined translation both leave the solver
	// without a formula to decide.
	if (!status.has_value() || !status.value())
		return { "untranslated", 0, ms };
	switch (*status.value()) {
	case bv_sat_status::sat:   return { "T", 0, ms };
	case bv_sat_status::unsat: return { "F", 0, ms };
	default:                   return { "unknown", 0, ms };
	}
}

} // namespace bench
