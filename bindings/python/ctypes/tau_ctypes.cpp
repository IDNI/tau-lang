// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// C API implementation for Python/ctypes bindings.
// Provides realizability checking and Mealy machine synthesis/execution.

#include "tau.h"
#include "tau_pack.h"
#include "parse_error_hint.h"
#include "api.h"

#include "tau_ctypes.h"

#include <boost/log/core.hpp>
#include <limits>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <memory>
#include <atomic>
#include <cstdio>
#include <optional>
#include <sstream>
#include <vector>

namespace {
using namespace idni::tau_lang;
using node_t = idni::tau_lang::tau_pack::node_t;
using tau    = tree<node_t>;
using tau_api = api<node_t>;

std::mutex g_mtx;
// Per thread: the lock ends when an entry point returns, before the caller
// has copied the string it returned (ctypes runs other threads meanwhile).
thread_local std::string g_last_error;
thread_local std::string g_step_result;
thread_local std::string g_output_vars_result;
thread_local std::string g_input_vars_result;

bool g_logging_disabled = false;
void disable_logging_once() {
	if (g_logging_disabled) return;
	boost::log::core::get()->set_logging_enabled(false);
	g_logging_disabled = true;
}

// Runs tau_init and reads the TAU_* variables, once. A failure stays in
// g_init_error and answers every entry point that needs the engine.
std::string g_init_error;
void init_once() {
	static bool done = false;
	if (done) return;
	done = true;
	auto init = tau_init<node_t>();
	if (init.has_value()) init.merge(idni::options().load_env("TAU_"));
	if (init.has_value()) return;
	std::ostringstream oss;
	oss << init.report();
	g_init_error = "init: " + oss.str();
}

// The engine's options, one repository for every thread: idni::options() is
// the calling thread's own, and tau_init declares the options into the one
// current on its thread.
idni::options_repository& engine_options() {
	static idni::options_repository repo;
	return repo;
}

// The lock of an entry point, with the engine's options current on the
// calling thread and the engine initialized.
struct engine_lock {
	std::lock_guard<std::mutex> lg{ g_mtx };
	idni::options_scope options{ engine_options() };
	engine_lock() {
		disable_logging_once();
		init_once();
	}
};

// Handle counter for synthesized interpreters
std::atomic<int64_t> g_next_handle{1};
std::unordered_map<int64_t, std::unique_ptr<interpreter<node_t>>> g_interpreters;

// ---------------------------------------------------------------------------
// Minimal JSON helpers (no external library dependency)
// ---------------------------------------------------------------------------

void skip_ws(const char*& p) {
	while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
}

// The four hex digits at p as a number, or nullopt.
std::optional<unsigned> parse_hex4(const char* p) {
	unsigned v = 0;
	for (int i = 0; i < 4; ++i) {
		const char c = p[i];
		v <<= 4;
		if (c >= '0' && c <= '9') v |= c - '0';
		else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
		else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
		else return std::nullopt;
	}
	return v;
}

void append_utf8(std::string& out, unsigned cp) {
	if (cp < 0x80) out += static_cast<char>(cp);
	else if (cp < 0x800) {
		out += static_cast<char>(0xC0 | (cp >> 6));
		out += static_cast<char>(0x80 | (cp & 0x3F));
	} else if (cp < 0x10000) {
		out += static_cast<char>(0xE0 | (cp >> 12));
		out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
		out += static_cast<char>(0x80 | (cp & 0x3F));
	} else {
		out += static_cast<char>(0xF0 | (cp >> 18));
		out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
		out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
		out += static_cast<char>(0x80 | (cp & 0x3F));
	}
}

// Decodes the \uXXXX at p, which points at the 'u', leaving p on its last
// digit. A UTF-16 surrogate pair spans two escapes.
bool parse_json_unicode(const char*& p, std::string& out) {
	auto cp = parse_hex4(p + 1);
	if (!cp) return false;
	p += 4;
	if (*cp >= 0xDC00 && *cp <= 0xDFFF) return false;
	if (*cp >= 0xD800 && *cp <= 0xDBFF) {
		if (p[1] != '\\' || p[2] != 'u') return false;
		auto low = parse_hex4(p + 3);
		if (!low || *low < 0xDC00 || *low > 0xDFFF) return false;
		p += 6;
		*cp = 0x10000 + ((*cp - 0xD800) << 10) + (*low - 0xDC00);
	}
	append_utf8(out, *cp);
	return true;
}

// Parse a JSON-quoted string. p must point at the opening '"'.
// Advances p past the closing '"'. Returns the unescaped content.
bool parse_json_string(const char*& p, std::string& out) {
	if (*p != '"') return false;
	++p;
	out.clear();
	while (*p && *p != '"') {
		if (*p == '\\') {
			++p;
			if (!*p) return false;
			switch (*p) {
				case '"':  out += '"';  break;
				case '\\': out += '\\'; break;
				case '/':  out += '/';  break;
				case 'n':  out += '\n'; break;
				case 't':  out += '\t'; break;
				case 'r':  out += '\r'; break;
				case 'b':  out += '\b'; break;
				case 'f':  out += '\f'; break;
				case 'u':
					if (!parse_json_unicode(p, out)) return false;
					break;
				default:   return false;
			}
		} else {
			out += *p;
		}
		++p;
	}
	if (*p != '"') return false;
	++p;
	return true;
}

// Parse a JSON object {"key": "value", ...} into a map. A key written twice
// is an error: taking one of its values would drop an input without a word.
bool parse_json_object(const char* json,
	std::map<std::string, std::string>& out)
{
	out.clear();
	if (!json) return true; // NULL treated as empty
	const char* p = json;
	skip_ws(p);
	if (*p != '{') return false;
	++p;
	skip_ws(p);
	if (*p == '}') { // empty object
		++p;
		skip_ws(p);
		return *p == '\0';
	}
	while (true) {
		skip_ws(p);
		std::string key, value;
		if (!parse_json_string(p, key)) return false;
		skip_ws(p);
		if (*p != ':') return false;
		++p;
		skip_ws(p);
		if (!parse_json_string(p, value)) return false;
		if (!out.emplace(std::move(key), std::move(value)).second)
			return false;
		skip_ws(p);
		if (*p == '}') break;
		if (*p != ',') return false;
		++p;
	}
	++p; // the closing '}', nothing but whitespace may follow it
	skip_ws(p);
	return *p == '\0';
}

// Escape a string for JSON output.
std::string json_escape(const std::string& s) {
	std::string out;
	out.reserve(s.size() + 4);
	for (char c : s) {
		switch (c) {
			case '"':  out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n";  break;
			case '\r': out += "\\r";  break;
			case '\t': out += "\\t";  break;
			default:
				if (static_cast<unsigned char>(c) < 0x20) {
					char hex[7];
					std::snprintf(hex, sizeof hex, "\\u%04x",
						static_cast<unsigned>(c));
					out += hex;
				} else out += c;
				break;
		}
	}
	return out;
}

// Build a JSON object string from a stream_at→string map + state.
std::string build_step_json(
	const std::map<stream_at, std::string>& outputs, int64_t state)
{
	std::ostringstream ss;
	ss << "{\"outputs\": {";
	bool first = true;
	for (const auto& [sa, val] : outputs) {
		if (!first) ss << ", ";
		ss << "\"" << json_escape(sa.name) << "\": \""
		   << json_escape(val) << "\"";
		first = false;
	}
	ss << "}, \"state\": " << state << "}";
	return ss.str();
}

// Build a JSON array of strings.
std::string build_json_array(const std::vector<std::string>& items) {
	std::ostringstream ss;
	ss << "[";
	for (size_t i = 0; i < items.size(); ++i) {
		if (i > 0) ss << ", ";
		ss << "\"" << json_escape(items[i]) << "\"";
	}
	ss << "]";
	return ss.str();
}

// Sets the last error to the report of @p r, as an internal error.
template <typename Result>
void set_internal_error(const Result& r) {
	std::ostringstream oss;
	oss << r.report();
	g_last_error = "internal: " + oss.str();
}

// Runs @p body as an entry point: under the lock, logging off and the last
// error cleared, unless the engine failed to initialize; an exception is reported as an internal error and
// answered with @p on_error.
template <typename T, typename Body>
T guarded_call(T on_error, Body&& body) {
	engine_lock lock;
	g_last_error = g_init_error;
	if (!g_init_error.empty()) return on_error;
	try {
		return body();
	} catch (const std::exception& e) {
		g_last_error = std::string("internal: ") + e.what();
	} catch (...) {
		g_last_error = "internal: unknown exception";
	}
	return on_error;
}

// The interpreter @p handle names, or null with "invalid handle" as the
// last error.
interpreter<node_t>* find_interpreter(int64_t handle) {
	auto it = g_interpreters.find(handle);
	if (it != g_interpreters.end()) return it->second.get();
	g_last_error = "invalid handle";
	return nullptr;
}

// Whether the stream @p name is one of @p streams, the streams of the
// machine itself. The io_context an interpreter carries is a copy of the
// process-wide one, which holds the streams of every specification read
// since the last reset, so it is not the machine's own.
template <typename streams_t>
bool has_stream(const streams_t& streams, const std::string& name) {
	for (const auto& [var, _] : streams)
		if (get_var_name<node_t>(var) == name) return true;
	return false;
}

// Sets the last error to the parse error of @p formula, with its hint.
void set_parse_error(const char* formula) {
	g_last_error = "parse error";
	auto hint = classify_parse_error<node_t>(formula);
	if (!hint.empty()) g_last_error += ": " + hint;
}

// The realizability verdict of the spec, as the nanobind module and the
// string api give it; nullopt when it has none, with the reason in
// g_last_error and @p parse_failed set when the spec does not parse.
std::optional<bool> realizable_verdict(const char* formula,
	bool& parse_failed)
{
	auto r = tau_api::realizable(std::string(formula));
	if (r.has_value()) return r.value();
	parse_failed = report_has_code(r.report(),
		idni::tau_lang::code::parse_error);
	if (parse_failed) set_parse_error(formula);
	else set_internal_error(r);
	return std::nullopt;
}

} // anonymous namespace

// ---------------------------------------------------------------------------
// Realizability (existing)
// ---------------------------------------------------------------------------

extern "C" int tau_lang_decide(const char* formula) {
	return guarded_call(TAU_LTL_INTERNAL_ERR, [&] {
		if (!formula) {
			g_last_error = "null formula pointer";
			return TAU_LTL_INTERNAL_ERR;
		}
		bool parse_failed = false;
		auto real = realizable_verdict(formula, parse_failed);
		if (!real) return parse_failed ? TAU_LTL_PARSE_ERROR
			: TAU_LTL_INTERNAL_ERR;
		return *real ? TAU_LTL_REALIZABLE : TAU_LTL_UNREALIZABLE;
	});
}

extern "C" const char* tau_lang_last_error(void) {
	return g_last_error.c_str();
}

// ---------------------------------------------------------------------------
// Mealy machine synthesis and execution
// ---------------------------------------------------------------------------

extern "C" int64_t tau_lang_synthesize(const char* formula) {
	return guarded_call<int64_t>(TAU_LTL_SYNTH_INTERNAL_ERR, [&]() -> int64_t {
		if (!formula) {
			g_last_error = "null formula pointer";
			return TAU_LTL_SYNTH_INTERNAL_ERR;
		}
		// get_interpreter decides realizability itself: it refuses an
		// unrealizable spec with code::unsat.
		auto interp_opt = tau_api::get_interpreter(std::string(formula));
		if (!interp_opt.has_value()) {
			const auto& rep = interp_opt.report();
			if (report_has_code(rep, idni::tau_lang::code::parse_error)) {
				set_parse_error(formula);
				return TAU_LTL_SYNTH_PARSE_ERROR;
			}
			if (report_has_code(rep, idni::tau_lang::code::unsat)) {
				g_last_error = "formula is unrealizable";
				return TAU_LTL_SYNTH_UNREALIZABLE;
			}
			set_internal_error(interp_opt);
			return TAU_LTL_SYNTH_INTERNAL_ERR;
		}
		int64_t handle = g_next_handle.fetch_add(1);
		g_interpreters[handle] = std::make_unique<interpreter<node_t>>(
			std::move(interp_opt.value()));
		return handle;
	});
}

extern "C" const char* tau_lang_mealy_step(int64_t handle,
	const char* input_json)
{
	return guarded_call<const char*>(nullptr, [&]() -> const char* {
		g_step_result.clear();
		auto* interp = find_interpreter(handle);
		if (!interp) return nullptr;

		// Parse input JSON into stream_at map
		std::map<std::string, std::string> input_map;
		if (input_json && *input_json) {
			if (!parse_json_object(input_json, input_map)) {
				g_last_error = "malformed input JSON";
				return nullptr;
			}
		}

		// Build the inputs map expected by api::step
		std::map<stream_at, std::string> inputs;
		for (const auto& [name, value] : input_map) {
			// api::step looks a name up in the shared context, which
			// also holds the inputs of other machines.
			if (name != "this" && !has_stream(interp->inputs, name)) {
				g_last_error = "Input stream not found in context: "
					+ name;
				return nullptr;
			}
			inputs[{name, static_cast<size_t>(interp->time_point)}] = value;
		}

		// Execute one step — always use with-inputs overload
		// (the no-args overload reads from stdin via console streams).
		// interactive=false: skip auto_continue check which is only
		// relevant for CLI pause/prompt — C API callers manage their
		// own stepping loop.
		auto result = tau_api::step(*interp, std::move(inputs),
			/*interactive=*/false);
		if (!result.has_value()) {
			set_internal_error(result);
			return nullptr;
		}

		// Build JSON result including state
		g_step_result = build_step_json(
			result.value(), static_cast<int64_t>(interp->time_point));
		return g_step_result.c_str();
	});
}

extern "C" const char* tau_lang_mealy_output_vars(int64_t handle) {
	return guarded_call<const char*>(nullptr, [&]() -> const char* {
		g_output_vars_result.clear();
		auto* interp = find_interpreter(handle);
		if (!interp) return nullptr;

		std::vector<std::string> output_names;
		// The machine's own outputs, not those of the shared context.
		for (const auto& [var, _] : interp->outputs) {
			if (!interpreter<node_t>::is_excluded_output(var))
				output_names.push_back(get_var_name<node_t>(var));
		}

		g_output_vars_result = build_json_array(output_names);
		return g_output_vars_result.c_str();
	});
}

extern "C" const char* tau_lang_mealy_input_vars(int64_t handle) {
	return guarded_call<const char*>(nullptr, [&]() -> const char* {
		g_input_vars_result.clear();
		auto* interp = find_interpreter(handle);
		if (!interp) return nullptr;

		auto needed = tau_api::get_inputs_for_step(*interp);
		if (!needed.has_value()) {
			set_internal_error(needed);
			return nullptr;
		}
		std::vector<std::string> input_names;
		for (const auto& sa : needed.value()) {
			input_names.push_back(sa.name);
		}

		g_input_vars_result = build_json_array(input_names);
		return g_input_vars_result.c_str();
	});
}

extern "C" int64_t tau_lang_mealy_state(int64_t handle) {
	return guarded_call<int64_t>(-1, [&]() -> int64_t {
		auto* interp = find_interpreter(handle);
		return interp ? static_cast<int64_t>(interp->time_point) : -1;
	});
}

extern "C" void tau_lang_mealy_free(int64_t handle) {
	guarded_call(0, [&] {
		g_interpreters.erase(handle);
		return 0;
	});
}

extern "C" int64_t tau_lang_reset(void) {
	return guarded_call<int64_t>(-1, [] {
		// The machines go first: an interpreter holds raw trefs the
		// sweep in api::reset cannot see.
		g_interpreters.clear();
		return static_cast<int64_t>(tau_api::reset());
	});
}

namespace {

const tau_api::count_limit* find_limit(const char* name) {
	if (!name) return nullptr;
	for (const auto& l : tau_api::count_limits())
		if (std::string_view(l.name) == name) return &l;
	return nullptr;
}

thread_local std::string g_names_result;
thread_local std::string g_algorithm_result;
thread_local std::string g_option_result;
thread_local std::string g_option_names_result;

// Sets the last error to the report of the failed @p r.
template <typename Result>
void set_report_error(const Result& r) {
	std::ostringstream oss;
	oss << r.report();
	g_last_error = oss.str();
}

} // namespace

extern "C" int tau_lang_set_limit(const char* name, uint64_t value) {
	return guarded_call(-1, [&] {
		const auto* l = find_limit(name);
		if (!l) {
			g_last_error = std::string("no runtime limit named ")
				+ (name ? name : "(null)");
			return -1;
		}
		l->set(static_cast<size_t>(value));
		return 0;
	});
}

extern "C" int tau_lang_get_limit(const char* name, uint64_t* value) {
	return guarded_call(-1, [&] {
		const auto* l = find_limit(name);
		if (!l) {
			g_last_error = std::string("no runtime limit named ")
				+ (name ? name : "(null)");
			return -1;
		}
		if (value) *value = static_cast<uint64_t>(l->get());
		return 0;
	});
}

extern "C" const char* tau_lang_limit_names(void) {
	return guarded_call<const char*>(nullptr, [] {
		std::vector<std::string> names;
		for (const auto& l : tau_api::count_limits())
			names.emplace_back(l.name);
		g_names_result = build_json_array(names);
		return g_names_result.c_str();
	});
}

extern "C" void tau_lang_set_gc_growth_factor(double factor) {
	guarded_call(0, [&] {
		tau_api::set_gc_growth_factor(factor);
		return 0;
	});
}

extern "C" double tau_lang_get_gc_growth_factor(void) {
	return guarded_call(std::numeric_limits<double>::quiet_NaN(), [] {
		return tau_api::get_gc_growth_factor();
	});
}

extern "C" void tau_lang_set_ltl_algorithm(const char* algorithm) {
	guarded_call(0, [&] {
		tau_api::set_ltl_algorithm(algorithm ? algorithm : "");
		return 0;
	});
}

extern "C" const char* tau_lang_get_ltl_algorithm(void) {
	return guarded_call<const char*>(nullptr, [] {
		g_algorithm_result = tau_api::get_ltl_algorithm();
		return g_algorithm_result.c_str();
	});
}

extern "C" int tau_lang_set_option(const char* name, const char* text) {
	return guarded_call(-1, [&] {
		if (!name || !text) {
			g_last_error = "null option name or text";
			return -1;
		}
		auto r = idni::options().set_text(name, text);
		if (!r.has_value()) {
			set_report_error(r);
			return -1;
		}
		return 0;
	});
}

extern "C" const char* tau_lang_get_option(const char* name) {
	return guarded_call<const char*>(nullptr, [&]() -> const char* {
		if (!name) {
			g_last_error = "null option name";
			return nullptr;
		}
		auto r = idni::options().get_text(name);
		if (!r.has_value()) {
			set_report_error(r);
			return nullptr;
		}
		g_option_result = r.value();
		return g_option_result.c_str();
	});
}

extern "C" const char* tau_lang_option_names(void) {
	return guarded_call<const char*>(nullptr, [] {
		g_option_names_result = build_json_array(idni::options().names());
		return g_option_names_result.c_str();
	});
}
