// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Runs that are given steps and updates, and what they show: for the tests that
// compare a run with a new one that was given the same alone.

#ifndef __IDNI__TAU__TESTS__TEST_API_RUNS_H__
#define __IDNI__TAU__TESTS__TEST_API_RUNS_H__

#include "test_init.h"
#include "test_tau_helpers.h"

#include <map>
#include <set>
#include <sstream>

using tau_api = api<node_t>;

#include "test_api-fixture.h"

namespace {

using run_t = interpreter<node_t>;
using inputs_t = std::map<std::string, std::string>;

inline std::string text_of(const report& rep) {
	std::ostringstream os;
	os << rep;
	return os.str();
}

inline run_t built(const std::string& spec) {
	return api_value(tau_api::get_interpreter(spec), spec);
}

inline std::string words(const inputs_t& inputs) {
	std::string out;
	for (const auto& [name, value] : inputs) out += name + "=" + value + " ";
	return out;
}

inline tau_api::step_outcome played(run_t& i, const inputs_t& inputs) {
	INFO(words(inputs));
	CAPTURE(i.time_point);
	return API_VALUE(tau_api::take_step(i, inputs));
}

// Ask before applying the revision. Both answers have the same contract.
inline void check_revision(run_t& i, const std::string& rule, const auto& check) {
	CAPTURE(rule);
	for (bool preview : { true, false }) {
		CAPTURE(preview);
		auto r = preview ? tau_api::can_extend(i, rule) : tau_api::update(i, rule);
		INFO(api_report(r.report()));
		check(r);
	}
}

inline void check_accepted(const result<bool>& r) {
	CHECK_MESSAGE(r.has_value(), api_report(r.report()));
	if (r.has_value()) CHECK(r.value());
}

inline void check_open_revision(run_t& i, const std::string& rule,
	const std::string& variable, std::string (*show)(const report&) = text_of)
{
	check_revision(i, rule, [&](const result<bool>& r) {
		CAPTURE(variable);
		CHECK(r.has_value());
		if (r.has_value()) CHECK_FALSE(r.value());
		CHECK(show(r.report()).find(variable + " is a free variable")
			!= std::string::npos);
	});
}

inline run_t clone_of(const run_t& i, const interpreter_options& options = {}) {
	return API_VALUE(tau_api::clone(i, options));
}

inline checkpoint<node_t> checkpoint_of(const run_t& i) {
	return API_VALUE(tau_api::checkpoint_of(i));
}

inline void restore(run_t& i, const checkpoint<node_t>& at) {
	auto done = tau_api::restore(i, at);
	REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
}

// Something a run is given: the inputs of a step, or an update.
struct event {
	inputs_t inputs;
	std::string update;
	bool is_step() const { return update.empty(); }
};

inline std::string words(const update_result& u) {
	return std::string(update_status_name(u.status)) + "/"
		+ (u.reason ? std::string(update_refusal_name(*u.reason)) : "") + "/"
		+ std::to_string(u.revision_before) + "/"
		+ std::to_string(u.revision_after);
}

// All that the outcome of a step says, in one line.
inline std::string words(const result<tau_api::step_outcome>& r) {
	if (!r.has_value()) return "error";
	std::string out;
	for (const auto& [at, v] : r.value().outputs) out += at.name + "["
		+ std::to_string(at.time_point) + "]:" + v.type + "=" + v.text + " ";
	for (const auto& at : r.value().missing) out += "missing " + at.name + " ";
	return out + words(r.value().update);
}

inline std::string give(run_t& i, const event& e) {
	if (e.is_step()) return words(tau_api::take_step(i, e.inputs));
	auto r = tau_api::update(i, e.update);
	return (r.has_value() ? r.value() ? "yes " : "no " : "error ")
		+ words(tau_api::last_update(i));
}

// All that a run shows of its state.
inline std::string shown(run_t& i) {
	std::string out = std::to_string(i.time_point) + " "
		+ std::to_string(tau_api::spec_revision(i)) + " "
		+ tau_api::current_spec(i) + " asks for";
	std::set<std::string> names;
	for (const auto& at : API_VALUE(tau_api::get_inputs_for_step(i)))
		names.insert(at.name);
	for (const auto& name : names) out += " " + name;
	return out;
}

// A specification, and the events the tests give its runs.
struct subject {
	std::string spec;
	std::vector<event> events;
	bool plays_a_game = false;
};

// The inputs of a step: each of @p names with one of @p values.
inline std::vector<event> steps(const std::vector<std::string>& names,
	const std::vector<std::string>& values)
{
	std::vector<event> all{ {} };
	for (const auto& name : names) {
		std::vector<event> more;
		for (const auto& e : all) for (const auto& v : values) {
			more.push_back(e);
			more.back().inputs[name] = v;
		}
		all = std::move(more);
	}
	return all;
}

inline std::vector<subject> subjects() {
	std::vector<subject> all;
	auto add = [&](std::string spec, std::vector<event> events,
		std::vector<std::string> updates, bool game = false)
	{
		for (auto& u : updates) events.push_back({ {}, std::move(u) });
		all.push_back({ std::move(spec), std::move(events), game });
	};
	// a router: rules arrive on an input
	auto rules = steps({ "i0", "i7" }, { "F" });
	for (const char* rule : { "always o5[t]:sbf = i7[t]:sbf.",
		"always o6[t]:sbf = i7[t-1]:sbf.",
		"always (o5[t]:sbf = 0 && o5[t]:sbf = 1).",
		"always o5[t]:sbf = 0." })
		for (const char* i7 : { "0", "1" })
			rules.push_back({ { { "i0", rule }, { "i7", i7 } }, "" });
	add("always ((!(i0[t] = 0)) ? (u[t] = i0[t] && o0[t] = 0) : o0[t] = 1).",
		rules, { "always o7[t]:sbf = 1" });
	// an update that arrives one step late, and `this` in it
	add("(always ([t > 0] -> u[t] = i0[t-1])) && u[0] = 0 "
		"&& (always o1[t]:sbf = i1[t]:sbf).",
		{ { { { "i0", "F" }, { "i1", "0" } }, "" },
		  { { { "i0", "always o2[t]:sbf = i1[t]:sbf." }, { "i1", "1" } }, "" },
		  { { { "i0", "always o2[t]:sbf = 0." }, { "i1", "1" } }, "" } }, {});
	// lookbacks, an output left open, a fixed step, a goal
	add("(always ([t > 0] -> o1[t]:bv[8] = i1[t-1]:bv[8])) "
		"&& (always o2[t]:bv[8] >= i1[t]:bv[8]) "
		"&& o3[4]:bv[8] = {7}:bv[8] "
		"&& (sometimes o4[t]:bv[8] = {3}:bv[8]).",
		steps({ "i1" }, { "0", "5", "200" }),
		{ "always o2[t]:bv[8] = {255}:bv[8]", "always o5[t]:bv[8] = o1[t-2]:bv[8]",
		  "always o1[t]:bv[8] = {1}:bv[8]" });
	// a past operator and an uninterpreted constant
	add("always ((o1[t]:bv[1] = 1 <-> ((i1[t]:bv[1] = 1) since "
		"(i2[t]:bv[1] = 1))) && o2[t]:bv[8] = <:c>:bv[8]).",
		steps({ "i1", "i2" }, { "0", "1" }),
		{ "always o3[t]:bv[8] = <:c>:bv[8]" });
	// a strategy with a state
	add("G((i1[t]:bv[1] = 1 -> F(o1[t]:bv[1] = 1)) && F(o1[t]:bv[1] = 0)).",
		steps({ "i1" }, { "0", "1" }), { "always o2[t]:bv[1] = 1" }, true);
	return all;
}

// A run at step 4 that an update has just revised. The update looks back three
// steps, so its first steps read what the run played before it. revised_answer
// is what step @p t, from 4 on, then gives for revised_input(t).
inline run_t just_revised() {
	run_t i = built("always o1[t]:bv[8] = i1[t]:bv[8].");
	for (size_t t = 0; t < 4; ++t)
		give(i, { { { "i1", std::to_string(t + 1) } }, "" });
	const std::string done = give(i, { {},
		"always o2[t]:bv[8] = o1[t-3]:bv[8] + o1[t-1]:bv[8]" });
	CHECK_MESSAGE(done.starts_with("yes"), done);
	return i;
}
inline event revised_input(size_t t) {
	return { { { "i1", std::to_string(t + 1) } }, "" };
}
inline std::string revised_answer(size_t t) {
	const std::string at = "[" + std::to_string(t) + "]:bv[8]=";
	return "o1" + at + std::to_string(t + 1) + " o2" + at
		+ std::to_string(t - 2 + t) + " ";
}

// The last answer and the state of a new run of @p spec that is given the
// events @p given alone.
inline std::pair<std::string, std::string> replayed(const std::string& spec,
	const std::vector<event>& given)
{
	run_t i = built(spec);
	std::string last;
	for (const event& e : given) last = give(i, e);
	return { last, shown(i) };
}

} // namespace

#endif // __IDNI__TAU__TESTS__TEST_API_RUNS_H__
