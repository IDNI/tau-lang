// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.txt

// This module binds the public api (src/api.h) and nothing else. Every entry
// point forwards to an api<node> method. If the api does not cover a
// capability, add it to the api first, and then bind it here.

#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/vector.h>
#include <nanobind/stl/map.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/tuple.h>

#include <nanobind/stl/bind_vector.h>
#include <nanobind/stl/bind_map.h>

#include <chrono>
#include <cmath>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string_view>
#include <type_traits>

#include "tau.h"
#include "tau_pack.h"
#include "preferences.h"
#include "cli_options.h"
#include "env_names.h"
#include "boolean_algebras/str/str_value.h"

namespace nb = nanobind;
using namespace nb::literals;

using node_t = idni::tau_lang::tau_pack::node_t;

using interpreter_t = idni::tau_lang::interpreter<node_t>;
using checkpoint_t = idni::tau_lang::checkpoint<node_t>;
using cancel_token = idni::tau_lang::cancel_token;
using call_limits = idni::tau_lang::call_limits;
using update_result = idni::tau_lang::update_result;
using tau_api = idni::tau_lang::api<node_t>;

using stream_at = idni::tau_lang::stream_at;
using interpreter_options = idni::tau_lang::interpreter_options;

using serialized_constant_input_stream =
	idni::tau_lang::serialized_constant_input_stream;
using serialized_constant_output_stream =
	idni::tau_lang::serialized_constant_output_stream;
using console_input_stream = idni::tau_lang::console_input_stream;
using console_output_stream = idni::tau_lang::console_output_stream;
using console_prompt_input_stream = idni::tau_lang::console_prompt_input_stream;
using console_prompt_output_stream = idni::tau_lang::console_prompt_output_stream;
using file_input_stream = idni::tau_lang::file_input_stream;
using file_output_stream = idni::tau_lang::file_output_stream;
using vector_input_stream = idni::tau_lang::vector_input_stream;
using vector_output_stream = idni::tau_lang::vector_output_stream;

using input_streams_remap = idni::tau_lang::input_streams_remap;
using output_streams_remap = idni::tau_lang::output_streams_remap;

using report_t = idni::tau_lang::report;
using code_t   = idni::tau_lang::code;

// A report flattened into something nanobind can hand to Python. The three
// display bands are kept apart so a caller can show errors without losing
// the warnings and the timing/count scopes that came with a success.
struct py_report {
	std::vector<std::string> errors;
	std::vector<std::string> warnings;
	std::vector<std::string> infos;
	std::vector<int> codes;          // raw code tag per report node
	std::vector<std::string> code_names;
	bool has_error = false;
	// True when the report carries code::invalid_state, the
	// step-awaiting-input protocol (tau_diagnostics.h).
	bool awaiting_input = false;
	std::string text;                // operator<< rendering
};

static py_report make_py_report(const report_t& rep) {
	py_report out;
	out.has_error = rep.has_error();
	out.awaiting_input = idni::tau_lang::step_awaiting_input(rep);
	for (const auto& n : rep.nodes()) {
		out.codes.push_back(static_cast<int>(n.tag));
		out.code_names.emplace_back(idni::diagnostics::code_name(n.tag));
	}
	// These are data, not display, so render them without colour. `text`
	// keeps it: that field is the human rendering.
	static const idni::term::colors plain(false);
	rep.print(idni::diagnostics::sinks{
		.error   = [&](std::string_view l) { out.errors.emplace_back(l); },
		.warning = [&](std::string_view l) { out.warnings.emplace_back(l); },
		.info    = [&](std::string_view l) { out.infos.emplace_back(l); },
	}, plain);
	std::ostringstream os;
	os << rep;
	out.text = os.str();
	return out;
}

// Value plus report. Deliberately not an Optional and deliberately not a
// raise: raising on error throws away the warnings and the timed scopes that
// a *successful* call accumulates, which is exactly what a consumer wanting
// both the error and the timings needs. `unwrap()` is there for callers that
// do prefer an exception.
//
// The value is type-erased: nanobind binds concrete types, so a py_result<T>
// would need one Python class per T.
struct py_result {
	nb::object value;
	py_report report;
	bool has_value = false;
};

// The engine's options, one repository for every thread: idni::options() is
// the calling thread's own, and tau_init declares the options into the one
// current on its thread, so a call from another thread would meet an empty
// repository.
static idni::options_repository& engine_options() {
	static idni::options_repository repo;
	return repo;
}

// The engine for one call: its options current on the calling thread, one
// thread at a time (neither the engine nor a repository is safe to share).
// Taken with Python's lock released, always in that order (engine_section):
// a thread that waited here with Python's lock held would stop the call it
// waits for whenever that needs Python (a stream object it drops).
struct options_lock {
	static std::mutex& mutex() {
		static std::mutex mtx;
		return mtx;
	}
	std::lock_guard<std::mutex> lg{ mutex() };
	idni::options_scope scope{ engine_options() };
};

// The messages of the engine during the call of this thread: severity and
// text (api::set_message_handler).
using severity_t = tau_api::severity_level;
static std::vector<std::pair<severity_t, std::string>>& call_messages() {
	static thread_local std::vector<std::pair<severity_t, std::string>> m;
	return m;
}

// Whether this thread is in an engine call.
static thread_local bool in_engine = false;

// An object of the engine as Python holds it. Python drops one on any thread,
// also while a call runs on another: it then waits for the next call to
// destroy it, since the engine shares its store of trees with that call.
template <typename T>
struct py_held {
	std::unique_ptr<T> engine;
	explicit py_held(T&& made)
		: engine(std::make_unique<T>(std::move(made))) {}
	py_held(py_held&&) = default;
	py_held& operator=(py_held&&) = delete;
	~py_held() {
		if (!engine) return;
		if (!in_engine) {
			std::unique_lock<std::mutex> free(options_lock::mutex(),
				std::try_to_lock);
			if (free.owns_lock()) { engine.reset(); return; }
		}
		std::lock_guard<std::mutex> lock(waiting_mutex());
		waiting().push_back(std::move(engine));
	}
	// Destroys the objects that waited; in an engine call.
	static void destroy_waiting() {
		std::vector<std::unique_ptr<T>> dropped;
		{
			std::lock_guard<std::mutex> lock(waiting_mutex());
			dropped.swap(waiting());
		}
	}
private:
	static std::mutex& waiting_mutex() {
		static std::mutex mtx;
		return mtx;
	}
	// leaked: what waits when the process ends is not destroyed then
	static std::vector<std::unique_ptr<T>>& waiting() {
		static auto* list = new std::vector<std::unique_ptr<T>>;
		return *list;
	}
};
using py_interpreter = py_held<interpreter_t>;
using py_checkpoint = py_held<checkpoint_t>;

// Runs @p f, which touches no Python object, in the engine: Python's other
// threads go on meanwhile, one of them can cancel the call, and calls of
// several threads take turns.
template <typename F>
static auto engine_section(F&& f) {
	nb::gil_scoped_release released;
	options_lock lock;
	struct inside {
		inside() { in_engine = true; }
		~inside() { in_engine = false; }
	} here;
	py_interpreter::destroy_waiting();
	py_checkpoint::destroy_waiting();
	return f();
}

// Whether a signal that raises in Python (Ctrl-C) arrived. Python runs its
// signal handlers on its main thread, which is in the engine: looked at 20
// times a second. The exception stays set for the end of the call.
static bool python_interrupted() {
	using clock = std::chrono::steady_clock;
	static thread_local clock::time_point next{};
	const auto now = clock::now();
	if (now < next) return false;
	next = now + std::chrono::milliseconds(50);
	nb::gil_scoped_acquire python;
	return PyErr_Occurred() || PyErr_CheckSignals() != 0;
}

// The limits of one call, as Python gives them.
struct py_limits {
	std::optional<double> time;     // seconds
	std::optional<size_t> memory;   // MB
	std::shared_ptr<cancel_token> cancel;
};

static call_limits limits_from(const py_limits* given) {
	call_limits l;
	l.interrupted = &python_interrupted;
	if (!given) return l;
	if (given->time) {
		if (!(*given->time >= 0))
			throw nb::value_error("the time of Limits is negative");
		// a limit below a millisecond is one, 0 is none
		const double ms = std::min(std::ceil(*given->time * 1000), 1e15);
		l.time = std::chrono::milliseconds(static_cast<int64_t>(ms));
	}
	l.memory_mb = given->memory;
	l.cancel = given->cancel;
	return l;
}

// The function set_message_handler() was given; None without one.
static nb::object& python_message_handler() {
	static auto* handler = new nb::object(nb::none());
	return *handler;
}

// The word of a severity, as set_severity takes it.
static std::string severity_word(severity_t level) {
	return std::get<std::string>(
		idni::tau_lang::severity_codec{}.to_value(level));
}

// One engine call: @p f gives a result<T> under the limits @p given, or the
// limits set for every call. The messages of the engine go into the report of
// the call, or to the handler of set_message_handler(). The value is converted
// eagerly, so it owns its data and outlives this result.
template <typename F>
static py_result engine_call(const py_limits* given, F&& f) {
	using R = std::invoke_result_t<F>;
	const call_limits limits = limits_from(given);
	std::optional<R> r;
	std::vector<std::pair<severity_t, std::string>> messages;
	py_result out;
	engine_section([&] {
		call_messages().clear();
		r.emplace(idni::tau_lang::with_limits(limits, f));
		out.report = make_py_report(r->report());
		messages.swap(call_messages());
	});
	// Ctrl-C ended it
	if (PyErr_Occurred()) throw nb::python_error();
	if (const nb::object handler = python_message_handler();
		!handler.is_none())
	{
		for (const auto& [level, text] : messages)
			try { handler(severity_word(level), text); }
			catch (nb::python_error& e) {
				e.discard_as_unraisable("tau message handler");
			}
	} else for (auto& [level, text] : messages)
		(level >= severity_t::error ? out.report.errors
			: level == severity_t::warning ? out.report.warnings
			: out.report.infos).push_back(std::move(text));
	out.has_value = r->has_value();
	if constexpr (std::is_void_v<typename R::value_type>)
		out.value = nb::none();
	else out.value = out.has_value
		? nb::cast(std::move(*r).value(), nb::rv_policy::move)
		: nb::none();
	return out;
}

// A result that needs no engine.
static py_result error_result(code_t c, std::string_view message) {
	idni::tau_lang::result<bool> r;
	r.error(c, message);
	py_result out;
	out.report = make_py_report(r.report());
	out.value = nb::none();
	return out;
}

// Writes option @p name from @p text and reads its text back.
static idni::tau_lang::result<std::string> set_option_text(
	const std::string& name, const std::string& text)
{
	idni::tau_lang::result<std::string> r;
	TAU_TRY_VOID(idni::options().set_text(name, text));
	TAU_TRY(std::string read, idni::options().get_text(name));
	return r.with_value(std::move(read));
}

// The report of tau_init() and of the environment at module init. The
// module loads either way, so a failed init raises from each engine call
// instead of from the import.
static py_report init_report;
static bool init_failed = false;

static void raise_if_init_failed() {
	if (init_failed) throw std::runtime_error(init_report.text);
}

// Sets the severity from its word, and gives the word back.
static idni::tau_lang::result<std::string> set_severity_text(
	const std::string& word)
{
	idni::tau_lang::result<std::string> r;
	TAU_TRY(auto level, idni::tau_lang::severity_codec{}.from_value(word));
	tau_api::set_severity(level);
	return r.with_value(word);
}

// The value of @p r, or RuntimeError with its report.
static nb::object unwrapped(py_result&& r) {
	if (!r.has_value) throw std::runtime_error(r.report.text);
	return std::move(r.value);
}

static constexpr const char* released_message =
	"this interpreter was built before the last reset() and cannot be used";

// A call @p f on the interpreter of @p self, which gives a result<T>: an
// error for an interpreter that a reset() released.
template <typename F>
static py_result interpreter_call(py_interpreter& self,
	const py_limits* limits, F&& f)
{
	raise_if_init_failed();
	if (tau_api::released(*self.engine))
		return error_result(code_t::invalid_argument, released_message);
	return engine_call(limits, [&] { return f(*self.engine); });
}

// The same for a call that has no result to carry the report.
template <typename F>
static auto interpreter_value(const py_interpreter& self, F&& f) {
	if (tau_api::released(*self.engine))
		throw std::runtime_error(released_message);
	return engine_section([&] { return f(*self.engine); });
}

// What became of an update, in words.
struct py_update {
	std::string status;
	std::optional<std::string> reason;
	std::tuple<size_t, size_t> revision;
	explicit py_update(const update_result& u)
		: status(idni::tau_lang::update_status_name(u.status)),
		revision(u.revision_before, u.revision_after)
	{
		if (u.reason) reason = std::string(
			idni::tau_lang::update_refusal_name(*u.reason));
	}
};

// An output: its text as written, which reads back as the same value, and the
// name of its type.
struct py_value {
	std::string text, type;
	// The family of the type: `bv` of `bv[24]`.
	static std::string family(const std::string& type) {
		return type.substr(0, type.find('['));
	}
	// Whether the values of the family @p f are numbers.
	static bool is_number(const std::string& f) {
		return f == "bv" || f == "int" || f == "float" || f == "qlt";
	}
	// The string a value of the type str is; nullopt for another type.
	std::optional<std::string> string() const {
		if (family(type) != "str") return std::nullopt;
		return idni::tau_lang::str_read(text).value;
	}
	// str() of a value: its text as written, a string as itself, so that
	// input_text reads either back as the same value.
	nb::object python_str() const {
		const auto s = string();
		const std::string& out = s ? *s : text;
		PyObject* u = PyUnicode_DecodeUTF8(out.data(),
			(Py_ssize_t)out.size(), nullptr);
		if (!u) throw nb::python_error();
		return nb::steal(u);
	}
	// bytes() of a value of the type str.
	nb::bytes python_bytes() const {
		const auto s = string();
		if (!s) throw nb::type_error(("a value " + text + " of type " + type
			+ " is no string; str() gives its text").c_str());
		return nb::bytes(s->data(), s->size());
	}
	// The number a value of a number type is.
	nb::object number() const {
		std::string digits = text;
		if (digits.starts_with('{'))
			digits = digits.substr(1, digits.find('}') - 1);
		std::erase(digits, ' ');
		const bool negative = digits.starts_with('-');
		if (!is_number(family(type)) || digits.size() == negative
			|| digits.find_first_not_of("0123456789", negative)
				!= std::string::npos)
			throw nb::type_error(("a value " + text + " of type " + type
				+ " is no whole number").c_str());
		return nb::steal(PyLong_FromString(digits.c_str(), nullptr, 10));
	}
};

// What an update would do.
struct py_preview {
	py_update update;
	std::vector<tau_api::lost_statement> lost;
};

// What interpreter.step() did.
struct py_step {
	std::map<std::string, py_value> outputs;
	std::vector<std::string> missing;
	py_update update;
};

// What step() gives Python for the outcome @p done.
static py_step step_for_python(tau_api::step_outcome&& done) {
	py_step out{ {}, {}, py_update(done.update) };
	for (auto& [at, v] : done.outputs) out.outputs.insert_or_assign(at.name,
		py_value{ std::move(v.text), std::move(v.type) });
	for (auto& at : done.missing) out.missing.push_back(at.name);
	return out;
}

// The text an input stream @p name of type @p type reads for @p value: text
// as it is, a number as the number it is, True and False as the top and the
// bottom of the type. A stream of the type str takes str and bytes as the
// string itself, whatever is in it: a text from outside is never read as Tau
// syntax.
static std::string input_text(const std::string& name,
	const std::string& type, nb::handle value)
{
	const std::string family = py_value::family(type);
	if (nb::isinstance<nb::str>(value)) {
		std::string text = nb::cast<std::string>(value);
		return family == "str" ? idni::tau_lang::str_literal(text) : text;
	}
	if (nb::isinstance<py_value>(value))
		return nb::cast<const py_value&>(value).text;
	if (nb::isinstance<nb::bytes>(value)) {
		const auto b = nb::cast<nb::bytes>(value);
		if (family == "str") return idni::tau_lang::str_literal(
			std::string_view(b.c_str(), b.size()));
		throw nb::type_error(("the input stream " + name + " is of type "
			+ type + ", which takes no bytes; give the text of a value")
			.c_str());
	}
	if (nb::isinstance<nb::bool_>(value)) {
		const bool top = nb::cast<bool>(value);
		if ((py_value::is_number(family) && type != "bv[1]")
			|| family == "str")
			throw nb::type_error(("the input stream " + name + " is of "
				"type " + type + ", which has no value for True or "
				"False; give a " + (family == "str" ? "str or bytes"
					: "number")).c_str());
		if (family == "tau") return top ? "T" : "F";
		return top ? "1" : "0";
	}
	if (nb::isinstance<nb::int_>(value)) {
		if (!type.empty() && !py_value::is_number(family))
			throw nb::type_error(("the input stream " + name + " is of "
				"type " + type + ", which has no numbers; give " +
				(family == "str" ? "a str or bytes"
					: "the text of a value, True or False")).c_str());
		return nb::cast<std::string>(nb::str(value));
	}
	throw nb::type_error(("the value of the input stream " + name
		+ " is neither text nor a number").c_str());
}

// The inputs of a step as text: @p given maps a stream, by its name or as a
// stream_at, to its value.
template <typename Key>
static std::map<Key, std::string> input_texts(const py_interpreter& self,
	nb::dict given)
{
	const auto types = interpreter_value(self, [](const interpreter_t& i) {
		return tau_api::input_types(i); });
	std::map<Key, std::string> texts;
	for (auto [key, value] : given) {
		std::string name;
		if constexpr (std::is_same_v<Key, stream_at>)
			name = nb::cast<stream_at>(key).name;
		else name = nb::cast<std::string>(key);
		auto type = types.find(name);
		texts[nb::cast<Key>(key)] = input_text(name,
			type == types.end() ? std::string{} : type->second, value);
	}
	return texts;
}

NB_MAKE_OPAQUE(input_streams_remap);
NB_MAKE_OPAQUE(output_streams_remap);

bool leak_warnings() {
#ifdef DEBUG
	return true;
#endif
	return false;
}

NB_MODULE(tau, m) {
	{
		options_lock lock;
		auto init = idni::tau_lang::tau_init<node_t>();
		if (init.has_value())
			init.merge(idni::options().load_env("TAU_"));
		// a misspelled TAU_ variable is read by nothing: init_report
		// names it beside the variable meant, as the CLI warns at start
		if (init.has_value()) init.merge(idni::tau_lang::
			misspelled_option_variables(idni::options(), "TAU_"));
		init_report = make_py_report(init.report());
		init_failed = !init.has_value();
		// the process and its standard streams are the host's
		tau_api::set_message_handler([](severity_t level,
			const std::string& text) {
				call_messages().emplace_back(level, text); });
		tau_api::set_console(false);
	}

	m.doc() = "Python bindings for the Tau public api (src/api.h). "
		"The module binds api methods only. Add a missing "
		"capability to the api first, and then bind it here.";

	nb::set_leak_warnings(leak_warnings());

	m.def("init_report", []() { return init_report; },
		"The report of the engine initialization at module import.");

	// The CLI's --color, for embedders. report fields are always plain
	// (see make_py_report); this governs what the engine writes to stdout.
	m.def("set_colors", [](bool state) {
			engine_section([state] { tau_api::set_colors(state); }); },
		"state"_a, "Enable or disable ANSI colour in engine output.");

	m.def("set_console", [](bool on) {
			engine_section([on] { tau_api::set_console(on); });
		}, "on"_a,
		"Whether the engine may use the standard streams of the process. "
		"Off at import: its messages go into the report of each call "
		"(or to the handler of set_message_handler), an interpreter returns "
		"its outputs only, and a step that needs an input nobody gave says "
		"so. On, messages and the outputs of the interpreters built from "
		"then on are printed, and an input without a stream is asked for "
		"on the console.");
	m.def("get_console", &tau_api::get_console,
		"Whether the engine may use the standard streams (set_console).");
	m.def("set_message_handler", [](nb::object handler) {
			python_message_handler() = std::move(handler);
		}, "handler"_a.none(),
		"Give the messages of the engine to handler(severity, text) in "
		"place of the report of the call that gave them. It is called when "
		"that call has ended, in the order of the messages. None takes it "
		"away again.");
	// it would keep the module alive
	nb::module_::import_("atexit").attr("register")(
		m.attr("set_message_handler"), nb::none());

	m.def("reset_definitions", []() {
			engine_section([] { tau_api::reset_definitions(); }); },
		"Drop all registered definitions, stream declarations and stream "
		"types, so the next spec may type a stream differently. "
		"Interpreters already built keep their own streams.");

	// The global I/O context owns the last successful stream remaps.
	// Release their Python references while the interpreter is still live.
	nb::module_::import_("atexit").attr("register")(m.attr("reset_definitions"));

	m.def("reset", []() {
			return engine_section([] { return tau_api::reset(); }); },
		"Return the engine to a fresh state: drop the definitions, empty "
		"the caches and free every tree node nothing holds. Options keep "
		"their values. An interpreter built before the call is released: "
		"calling it gives an error, and interpreter.released reads True. "
		"Returns the number of tree nodes freed.");

	// The output switches of the CLI, for embedders.
	m.def("set_charvar", [](bool state) {
			engine_section([state] { tau_api::set_charvar(state); });
		}, "state"_a,
		"Single-character variable names, the CLI's --charvar.");
	m.def("set_indenting", [](bool state) {
			engine_section([state] { tau_api::set_indenting(state); });
		}, "state"_a,
		"Indent pretty-printed output, the CLI's --indenting.");
	m.def("set_highlighting", [](bool state) {
			engine_section([state] { tau_api::set_highlighting(state); });
		}, "state"_a,
		"ANSI highlighting of pretty-printed output, the CLI's "
		"--highlighting.");
	m.def("set_print_types", [](bool state) {
			engine_section([state] { tau_api::set_print_types(state); });
		}, "state"_a,
		"Print the type of every variable and constant in pretty-printed "
		"output, the CLI's --print-types.");
	m.def("get_charvar", &tau_api::get_charvar,
		"Whether variable names are single characters (set_charvar).");
	m.def("get_indenting", &tau_api::get_indenting,
		"Whether pretty-printed output is indented (set_indenting).");
	m.def("get_highlighting", &tau_api::get_highlighting,
		"Whether pretty-printed output is highlighted (set_highlighting).");
	m.def("get_print_types", &tau_api::get_print_types,
		"Whether pretty-printed output carries every type "
		"(set_print_types).");
	m.def("get_colors", &tau_api::get_colors,
		"Whether engine output uses ANSI colour (set_colors).");
	m.def("get_severity",
		[]() { return severity_word(tau_api::get_severity()); },
		"The lowest level of the engine's own output, as the word "
		"set_severity takes.");
	m.def("set_severity",
		[](const std::string& level) {
			raise_if_init_failed();
			return engine_call(nullptr,
				[&] { return set_severity_text(level); });
		}, "level"_a,
		"The lowest level of the engine's own output: trace, debug, info, "
		"warning or error, the CLI's --severity. error silences the info lines "
		"a run prints. Returns a result carrying the word; no value, and "
		"the reason in the report, for any other word.");

	// Runtime budgets and engine switches. Each forwards to the api
	// setter of the same name, the one the CLI option and the REPL `set`
	// option of the same meaning write.
	struct count_setter {
		const char* name;
		void (*set)(size_t);
		const char* doc;
	};
	static constexpr count_setter count_setters[] = {
		{ "set_time_limit", &tau_api::set_time_limit,
			"Seconds one call may take (--time-limit); past them it "
			"answers that its time limit is reached. 0 = none." },
		{ "set_update_time_limit", &tau_api::set_update_time_limit,
			"Seconds an update of a run may take (--update-time-limit); "
			"one that takes longer is refused, and the run goes on. "
			"0 = none." },
		{ "set_memory_limit", &tau_api::set_memory_limit,
			"Megabytes one call may add to what tau holds, the "
			"processes it runs counted whole (--memory-limit); past "
			"them it answers that its memory limit is reached. "
			"0 = none." },
		{ "set_block_max_splits", &tau_api::set_block_max_splits,
			"Per-block Boole-decomposition split budget in "
			"anti-prenexing (--block-max-splits); 0 = unlimited." },
		{ "set_block_max_rounds", &tau_api::set_block_max_rounds,
			"Anti-prenexing quantifier-block driver rounds "
			"(--block-max-rounds); 0 = unlimited." },
		{ "set_cqe_max_clauses", &tau_api::set_cqe_max_clauses,
			"DNF clauses complete quantifier elimination may "
			"distribute one scope into (--cqe-max-clauses); "
			"0 = unlimited." },
		{ "set_lgrs_max_vars", &tau_api::set_lgrs_max_vars,
			"Distinct variables above which a pure-equality "
			"bitvector system goes to the solver instead of being "
			"solved algebraically per width (--lgrs-max-vars); "
			"default 8, 0 = unlimited." },
		{ "set_block_squeeze_cap", &tau_api::set_block_squeeze_cap,
			"Operand-set size above which block squeezing declines "
			"(--block-squeeze-cap); 0 = unlimited." },
		{ "set_max_def_passes", &tau_api::set_max_def_passes,
			"No effect (--max-def-passes); definition expansion "
			"is bounded by the limits of the command." },
		{ "set_max_enum_steps", &tau_api::set_max_enum_steps,
			"No effect (--max-enum-steps); the enumeration of a "
			"recurrence relation is bounded by the limits of the "
			"command." },
		{ "set_max_probe_steps", &tau_api::set_max_probe_steps,
			"No effect (--max-probe-steps); the check of a residual "
			"recurrence reference always ends." },
		{ "set_max_rewrite_rounds", &tau_api::set_max_rewrite_rounds,
			"No effect (--max-rewrite-rounds); rewriting is bounded "
			"by the limits of the command." },
		{ "set_gc_min_size", &tau_api::set_gc_min_size,
			"Tree-node count floor before the interpreter's gc may "
			"trigger (--gc-min-size); default 256." },
		{ "set_spec_size_warn", &tau_api::set_spec_size_warn,
			"Warn when an updated specification exceeds this many "
			"characters (--spec-size-warn); 0 = off." },
		{ "set_revision_history_steps",
			&tau_api::set_revision_history_steps,
			"Played steps a run keeps for its revisions "
			"(--revision-history-steps); default 32, 0 = every "
			"step." },
		{ "set_max_consistency_subsets",
			&tau_api::set_max_consistency_subsets,
			"k-ary consistency subset checks per atom group in "
			"LTL(ABA) synthesis (--max-consistency-subsets); no "
			"effect, the checks are not capped. Default "
			"TAU_MAX_CONSISTENCY_SUBSETS or 0." },
		{ "set_cache_bound", &tau_api::set_cache_bound,
			"Bound of the synthesis caches and the verdict memos keyed "
			"on a start time (--cache-bound); default 4096, "
			"0 = unbounded." },
		{ "set_max_cover_products", &tau_api::set_max_cover_products,
			"The ABA oracle's mixed-type coverage expansion "
			"(--max-cover-products); no effect, the expansion is "
			"not capped. Default TAU_MAX_COVER_PRODUCTS or 0." },
		{ "set_ltl_max_refinement_rounds",
			&tau_api::set_ltl_max_refinement_rounds,
			"ABA-oracle refinement rounds of a realizability check "
			"(--ltl-refinement-rounds); no effect, the refinement is "
			"not capped." },
		{ "set_ltl_self_check_steps",
			&tau_api::set_ltl_self_check_steps,
			"Steps of the run that checks a realizable verdict of the "
			"LTL pipeline (--ltl-self-check-steps); a violated clause, "
			"a run that stops before its last step, or a program "
			"that cannot be built is an internal error. Default 64, "
			"0 = no check." },
		{ "set_ltl_strategy_max_states",
			&tau_api::set_ltl_strategy_max_states,
			"Most states of a strategy of ltlsynt, after "
			"ltl-minimize-strategy (--ltl-strategy-max-states); "
			"above it ltlsynt is asked again with SAT minimisation, "
			"and a strategy still above it is used, with a warning. "
			"Default 0 = no bound." },
		{ "set_ltl_fixed_step_split_max_bits",
			&tau_api::set_ltl_fixed_step_split_max_bits,
			"Over finite traces only: widest bitvector whose later "
			"fixed step, compared with step t inside since or trigger, "
			"is split into its values (--ltl-fixed-step-split-max-bits); "
			"a wider one, and any other type, reads a held copy there, as "
			"every such fixed step does over infinite traces. Default 2, "
			"0 = never split, at most 16." },
		{ "set_ltl_max_game_aps",
			&tau_api::set_ltl_max_game_aps,
			"No effect: the product game it capped is gone "
			"(--ltl-max-game-aps). Default 30, at most 30, 0 = 30." },
		{ "set_ltl_window_max_paths",
			&tau_api::set_ltl_window_max_paths,
			"Strategy paths the multi-step window oracle examines "
			"per check (--ltl-window-max-paths); no effect, the walk "
			"is not capped." },
		{ "set_program_set_max_disjuncts",
			&tau_api::set_program_set_max_disjuncts,
			"Intersections a program-set union is decided as, one by "
			"one (--program-set-max-disjuncts); past it the expression "
			"is decided as one specification. Default 64, "
			"0 = never split." },
		{ "set_ltl_max_observations",
			&tau_api::set_ltl_max_observations,
			"Observation props whose impossible joint values the "
			"synthesis skeleton assumes away "
			"(--ltl-max-observations); no effect, they are not "
			"capped." },
		{ "set_ltl_mealy_max_states",
			&tau_api::set_ltl_mealy_max_states,
			"States of the Mealy view a data-game strategy is played "
			"through (--ltl-mealy-max-states); default 4096, "
			"0 = no view." },
		{ "set_ltl_mealy_max_edges",
			&tau_api::set_ltl_mealy_max_edges,
			"Edges of the Mealy view a data-game strategy is played "
			"through (--ltl-mealy-max-edges); default 65536, "
			"0 = no view." },
		{ "set_compile_max_table_edges",
			&tau_api::set_compile_max_table_edges,
			"Edges of a Mealy view gen/compile carries as a table "
			"(--compile-max-table-edges); default 400, 0 = none." },
		{ "set_compile_build_timeout",
			&tau_api::set_compile_build_timeout,
			"Seconds the cmake build of compile may take "
			"(--compile-build-timeout); no effect, the build is "
			"stopped only by the time or memory limit. Default 0." },
		{ "set_normalize_timeout",
			&tau_api::set_normalize_timeout,
			"Seconds one quantifier elimination may take, whoever asks "
			"for it (a normalization, qelim, the API); a quantifier left "
			"then makes a normalization answer UNKNOWN "
			"(--normalize-timeout); default 0, 0 = no limit." },
		{ "set_bf_dependence_max_nodes",
			&tau_api::set_bf_dependence_max_nodes,
			"BDD nodes built to tell whether a Boolean function "
			"depends on a variable (--bf-dependence-max-nodes); "
			"default 65536, 0 = unlimited." },
		{ "set_log_max_nodes",
			&tau_api::set_log_max_nodes,
			"Most nodes of a formula a debug or trace line prints "
			"(--log-max-nodes); default 10000, 0 = unlimited." },
		{ "set_max_blast_reentry_depth",
			&tau_api::set_max_blast_reentry_depth,
			"Blast-block re-entry nesting in anti-prenexing "
			"(--bv-blastdepth); 0 = unlimited." },
		{ "set_ba_decision_pins", &tau_api::set_ba_decision_pins,
			"Decided tau-algebra rows whose key tree is kept alive "
			"across the step sweep (--ba-decision-pins); default "
			"4096, 0 = none." },
	};
	for (const count_setter& s : count_setters)
		m.def(s.name, [set = s.set](size_t n) {
			engine_section([&] { set(n); }); }, "n"_a, s.doc);
	// One getter per count setter, reading back the value in force: the
	// one set, else the TAU_* environment fallback, else the default.
	static std::deque<std::string> getter_names;
	for (const auto& l : tau_api::count_limits()) {
		getter_names.push_back(std::string("get_") + l.name);
		m.def(getter_names.back().c_str(), l.get,
			"The value in force of the limit the setter of the same "
			"name sets; 0 = unlimited where the setter reads it so.");
	}
	m.def("get_gc_growth_factor", &tau_api::get_gc_growth_factor,
		"The gc growth factor in force.");
	m.def("get_ltl_algorithm", &tau_api::get_ltl_algorithm,
		"The deprecated synthesis algorithm choice: A, B, D or auto; "
		"none has an effect.");
	m.def("get_ltl_propositions", &tau_api::get_ltl_propositions,
		"What one proposition of an LTL skeleton stands for: atoms, "
		"subformulas or hybrid.");

	// Each flag has a setter and a getter of the same name; the doc says
	// what the flag does.
	struct flag_setter {
		const char* name;
		void (*set)(bool);
		const char* get_name;
		bool (*get)();
		const char* doc;
	};
	static constexpr flag_setter flag_setters[] = {
		{ "set_preprocessing", &tau_api::set_preprocessing,
			"get_preprocessing", &tau_api::get_preprocessing,
			"Master BA preprocessing switch (--preprocessing); a "
			"BA's own pass needs its own option on too, e.g. "
			"bv-blasting." },
		{ "set_ba_component_factoring",
			&tau_api::set_ba_component_factoring,
			"get_ba_component_factoring",
			&tau_api::get_ba_component_factoring,
			"Decide tau-algebra constants per support component "
			"(--ba-component-factoring)." },
		{ "set_pwr_semantic_fallback",
			&tau_api::set_pwr_semantic_fallback,
			"get_pwr_semantic_fallback",
			&tau_api::get_pwr_semantic_fallback,
			"Deprecated, no effect (--pwr-semantic): the default "
			"fast-mode pointwise revision revises; off by default." },
		{ "set_ltl_compositional",
			&tau_api::set_ltl_compositional,
			"get_ltl_compositional", &tau_api::get_ltl_compositional,
			"Decide and run the parts of a conjunction that share no "
			"output each for itself (--ltl-compositional); off by "
			"default." },
		{ "set_ltl_minimize_strategy",
			&tau_api::set_ltl_minimize_strategy,
			"get_ltl_minimize_strategy",
			&tau_api::get_ltl_minimize_strategy,
			"Merge the bisimilar states of each strategy ltlsynt "
			"returns (--ltl-minimize-strategy); off by default." },
		{ "set_ltl_verify_strategy",
			&tau_api::set_ltl_verify_strategy,
			"get_ltl_verify_strategy", &tau_api::get_ltl_verify_strategy,
			"Check each strategy ltlsynt returns against its formula "
			"and ask its other constructions when it does not satisfy "
			"it (--ltl-verify-strategy); off by default." },
		{ "set_step_definitional_propagation",
			&tau_api::set_step_definitional_propagation,
			"get_step_definitional_propagation",
			&tau_api::get_step_definitional_propagation,
			"Propagate the constants a step formula determines "
			"before its paths are enumerated "
			"(--step-definitional-propagation); on by default." },
		{ "set_revision_by_rule",
			&tau_api::set_revision_by_rule,
			"get_revision_by_rule",
			&tau_api::get_revision_by_rule,
			"Let an update take the place of the rules of the outputs "
			"it speaks of alone, in a specification that defines its "
			"outputs one after the other (--revision-by-rule); off by "
			"default." },
	};
	for (const flag_setter& s : flag_setters) {
		m.def(s.name, [set = s.set](bool state) {
			engine_section([&] { set(state); }); }, "state"_a, s.doc);
		m.def(s.get_name, s.get, s.doc);
	}

	m.def("set_gc_growth_factor", [](double f) {
			engine_section([f] { tau_api::set_gc_growth_factor(f); }); },
		"factor"_a, "Growth factor of the interpreter's gc trigger "
		"(--gc-growth-factor); default 1.5, <= 0 turns off the "
		"growth-triggered sweeps (a store near the memory limit still "
		"sweeps).");
	m.def("set_ltl_algorithm", [](const std::string& name) {
			engine_section([&] { tau_api::set_ltl_algorithm(name); }); },
		"algorithm"_a, "Deprecated synthesis algorithm choice: A, B, D or "
		"auto (--ltl-alg); the empty string reads as auto. A, B and D "
		"warn once and have no effect.");
	m.def("set_ltl_propositions",
		[](const std::string& mode) {
			raise_if_init_failed();
			return engine_call(nullptr, [&] {
				return tau_api::set_ltl_propositions(mode); });
		}, "mode"_a,
		"What one proposition of an LTL skeleton stands for "
		"(--ltl-propositions): atoms, one comparison over a stream; "
		"subformulas, one data subformula; or hybrid, a data subformula "
		"that shares no comparison with another proposition and its "
		"comparisons otherwise. Returns a result; any other word is an "
		"error that leaves the mode as it was.");
	m.def("tref_count", &tau_api::tref_count,
		"Live interned tree node count; the store counts under the "
		"memory limit.");

	// Every option of the options repository, core and BA, by the name
	// it has on the command line (time-limit, bv-widening).
	m.def("option_names", []() {
			return engine_section([] {
				return idni::options().names(); });
		},
		"Names of every option this build declares.");
	m.def("set_option",
		[](const std::string& name, const std::string& text) {
			raise_if_init_failed();
			return engine_call(nullptr,
				[&] { return set_option_text(name, text); });
		}, "name"_a, "text"_a,
		"Set an option from its text, as on the command line. Returns "
		"a result carrying the text the option reads afterwards "
		"(nlang-api-key reads 'set' or 'unset'); no value, and the "
		"reason in the report, for an unknown name or a bad text.");
	m.def("get_option",
		[](const std::string& name) {
			raise_if_init_failed();
			return engine_call(nullptr,
				[&] { return idni::options().get_text(name); });
		}, "name"_a,
		"The text an option reads, or no value for an unknown name.");

	// Stream at
	nb::class_<stream_at>(m, "stream_at")
		.def(nb::init<const std::string&, size_t>())
		.def_rw("name", &stream_at::name)
		.def_rw("time_point", &stream_at::time_point);

	// Serialized constant input stream
	nb::class_<serialized_constant_input_stream>(m,
		"serialized_constant_input_stream");

	// Serialized constant output stream
	nb::class_<serialized_constant_output_stream>(m,
		"serialized_constant_output_stream");

	// Console input stream
	nb::class_<console_input_stream, serialized_constant_input_stream>(
						m, "console_input_stream")
		.def(nb::init<>());

	// Console output stream
	nb::class_<console_output_stream,
		serialized_constant_output_stream>(m, "console_output_stream")
		.def(nb::init<>());

	// Console prompt input stream
	nb::class_<console_prompt_input_stream,
		console_input_stream>(m, "console_prompt_input_stream")
		.def(nb::init<const std::string&>());

	// Console prompt output stream
	nb::class_<console_prompt_output_stream,
		console_output_stream>(m, "console_prompt_output_stream")
		.def(nb::init<const std::string&>());

	// File input stream
	//
	// make() reports a failed open; the binding raises it at this boundary
	// the way py_result::unwrap does, so a missing file is not a silent
	// end-of-stream.
	nb::class_<file_input_stream,
		serialized_constant_input_stream>(m, "file_input_stream")
		.def_static("make", [](const std::string& filename) {
			auto r = file_input_stream::make(filename);
			if (!r.has_value())
				throw std::runtime_error(
					make_py_report(r.report()).text);
			return r.value();
		}, "filename"_a);

	// File output stream
	nb::class_<file_output_stream,
		serialized_constant_output_stream>(m, "file_output_stream")
		.def_static("make", [](const std::string& filename) {
			auto r = file_output_stream::make(filename);
			if (!r.has_value())
				throw std::runtime_error(
					make_py_report(r.report()).text);
			return r.value();
		}, "filename"_a);

	// Vector input stream
	nb::class_<vector_input_stream,
		serialized_constant_input_stream>(m, "vector_input_stream")
		.def(nb::init<>())
		.def(nb::init<const std::vector<std::string>&>())
		.def("put", [](vector_input_stream& i, const std::string& value) {
			return engine_section([&] { return i.put(value); });
		});

	// Vector output stream
	nb::class_<vector_output_stream,
		serialized_constant_output_stream>(m, "vector_output_stream")
		.def(nb::init<>())
		.def("get_values", [](vector_output_stream& o) {
			return engine_section([&] { return o.get_values(); }); })
		.def("get", [](vector_output_stream& o) {
			return engine_section([&] { return o.get(); }); })
		.def("clear", [](vector_output_stream& o) {
			engine_section([&] { o.clear(); }); });

	// Input streams remap
	nb::bind_map<input_streams_remap>(m, "input_streams_remap");

	// Output streams remap
	nb::bind_map<output_streams_remap>(m, "output_streams_remap");

	nb::class_<cancel_token>(m, "CancelToken",
		"Ends the calls it is given to (Limits), from any thread. One token "
		"can serve several calls, and a cancelled one stays cancelled.")
		.def(nb::init<>())
		.def("cancel", &cancel_token::cancel,
			"Ask the calls that hold this token to end. Each ends with "
			"an error, 'the call was cancelled', and no value.")
		.def_prop_ro("cancelled", &cancel_token::is_cancelled,
			"Whether cancel() was called.");
	nb::class_<py_limits>(m, "Limits",
		"The limits of one call, given as its limits argument: time in "
		"seconds, memory in MB, 0 for none, and a CancelToken. A limit left "
		"out is the one set_time_limit or set_memory_limit set.")
		.def("__init__", [](py_limits* l, std::optional<double> time,
			std::optional<size_t> memory,
			std::shared_ptr<cancel_token> cancel) {
				new (l) py_limits{ time, memory, std::move(cancel) };
			}, "time"_a.none() = nb::none(),
			"memory"_a.none() = nb::none(),
			"cancel"_a.none() = nb::none())
		.def_ro("time", &py_limits::time)
		.def_ro("memory", &py_limits::memory);

	nb::class_<py_update>(m, "update_result",
		"What became of the update a step, update() or can_extend() was "
		"given.")
		.def_ro("status", &py_update::status,
			"'none', 'applied', 'unchanged' (the running specification "
			"already implied it) or 'refused'.")
		.def_ro("reason", &py_update::reason,
			"Why the update is refused: 'unsat', 'restricts-inputs', "
			"'unrealizable', 'type', 'open-time', 'free-variable', "
			"'history', 'constant', 'not-taken', 'parse' or 'failed'; "
			"None for any other status.")
		.def_ro("revision", &py_update::revision,
			"The revision (spec_revision) before the update and after it.")
		.def("__repr__", [](const py_update& u) {
			return "<tau.update_result " + u.status + (u.reason
				? " " + *u.reason : "") + ">";
		});
	nb::class_<py_value>(m, "value",
		"An output of a step: str() gives its text, which reads back as "
		"the same value, and int() the number of a bitvector. Of a value "
		"of the type str, str() gives the string, bytes() its bytes, which "
		"need not be UTF-8, and text the literal Tau writes.")
		.def_ro("text", &py_value::text)
		.def_ro("type", &py_value::type, "The name of its type: 'bv[24]'.")
		.def("__str__", &py_value::python_str)
		.def("__bytes__", &py_value::python_bytes)
		.def("__int__", &py_value::number)
		.def("__repr__", [](const py_value& v) {
			return "<tau.value " + v.text + ":" + v.type + ">"; });
	nb::class_<py_step>(m, "step_outcome", "What interpreter.step() did.")
		.def_ro("outputs", &py_step::outputs,
			"The value of each output, by the name of its stream.")
		.def_ro("missing", &py_step::missing,
			"The inputs the step reads that were not given. When there "
			"are any, no step was taken and nothing changed.")
		.def_ro("update", &py_step::update,
			"What became of the update the step carried.");

	nb::class_<tau_api::lost_statement>(m, "lost_statement",
		"A statement an update would take something from.")
		.def_ro("statement", &tau_api::lost_statement::statement)
		.def_ro("since", &tau_api::lost_statement::since,
			"The step it holds from.")
		.def_ro("held", &tau_api::lost_statement::held,
			"Whether it holds as a whole today; if not, an earlier update "
			"has taken some of its steps.")
		.def_ro("where", &tau_api::lost_statement::where,
			"The condition under which it could be broken after the update "
			"and cannot today; 'T' for any step, '' where a goal is "
			"involved.");
	nb::class_<py_preview>(m, "update_preview",
		"What interpreter.update() would do.")
		.def_ro("update", &py_preview::update,
			"What would become of the update.")
		.def_ro("lost", &py_preview::lost,
			"The statements it would take something from.");

	// Interpreter options
	auto opts_class = nb::class_<interpreter_options>(
						m, "interpreter_options");
	opts_class.def(nb::init<>());
	opts_class.def_prop_ro("input_remaps",
		[](interpreter_options& self) -> auto& {
			return self.input_remaps;
		}, nb::rv_policy::reference_internal);
	opts_class.def_prop_ro("output_remaps",
		[](interpreter_options& self) -> auto& {
			return self.output_remaps;
		}, nb::rv_policy::reference_internal);

	// HOA edge / automaton — exposed for visualise_mealy_dot, determinise,
	// boundary_traces consumers on the Python side.
	using HoaEdge = idni::tau_lang::hoa_edge;
	using HoaAutomaton = idni::tau_lang::hoa_automaton;
	nb::class_<HoaEdge>(m, "HoaEdge")
		.def_ro("guard_label", &HoaEdge::guard_label)
		.def_ro("dst", &HoaEdge::dst)
		.def_ro("accepting", &HoaEdge::accepting);
	nb::class_<HoaAutomaton>(m, "HoaAutomaton")
		.def_ro("num_states", &HoaAutomaton::num_states)
		.def_ro("initial_state", &HoaAutomaton::initial_state)
		.def_ro("aps", &HoaAutomaton::aps)
		.def_ro("edges", &HoaAutomaton::edges)
		.def_ro("state_accepting", &HoaAutomaton::state_accepting);

	// Operator-preference types.
	using PreferenceEntry = idni::tau_lang::preference_entry;
	using PreferenceOrder = idni::tau_lang::preference_order;
	nb::class_<PreferenceEntry>(m, "PreferenceEntry")
		.def(nb::init<>())
		.def_rw("var_name", &PreferenceEntry::var_name)
		.def_rw("preferred_value", &PreferenceEntry::preferred_value);
	nb::class_<PreferenceOrder>(m, "PreferenceOrder")
		.def(nb::init<>())
		.def_rw("entries", &PreferenceOrder::entries);

	// Helper: serialise an assignment<node> to a Python-friendly
	// {var_name[t]: value_string} dict.
	auto assignment_to_dict =
		[](interpreter_t& i,
		   const idni::tau_lang::assignment<node_t>& a)
		-> std::map<std::string, std::string>
	{
		(void)i;  // not currently used; reserved for ctype-aware paths
		using tau_t = idni::tau_lang::tree<node_t>;
		std::map<std::string, std::string> out;
		for (const auto& [var, val] : a) {
			idni::tref trimmed = tau_t::trim(var);
			std::string name = idni::tau_lang::get_var_name<node_t>(
				trimmed);
			idni::int_t t = idni::tau_lang::get_io_time_point<node_t>(
				trimmed);
			std::string key = name + "[" + std::to_string(t) + "]";
			// TAU_TO_STR macro uses unqualified `tree<node>` — only
			// works inside idni::tau_lang::. From this lambda
			// (file-scope), spell out the fully-qualified call.
			out[key] = tau_t::get(val).to_str();
		}
		return out;
	};

	nb::class_<py_checkpoint>(m, "checkpoint",
		"The state of an interpreter at one step, from "
		"interpreter.checkpoint().")
		.def_prop_ro("time_point", [](const py_checkpoint& self) {
			return self.engine->time_point();
		}, "The step the interpreter was about to take.")
		.def_prop_ro("spec_revision", [](const py_checkpoint& self) {
			return self.engine->spec_revision();
		}, "The revision of its specification.");

	// The clone of an interpreter, with the streams of @p options.
	auto clone_of = [](py_interpreter& self,
		const interpreter_options* options, const py_limits* limits)
	{
		return interpreter_call(self, limits, [&](interpreter_t& i) {
			return tau_api::clone(i, options ? *options
				: interpreter_options{}).transform([](interpreter_t&& c) {
					return py_interpreter(std::move(c)); });
		});
	};

	// Interpreter bindings.
	// No constructor: an interpreter comes from get_interpreter. One bound
	// from another interpreter would move it out and leave that one empty.
	nb::class_<py_interpreter>(m, "interpreter")
		.def_prop_ro("time_point", [](const py_interpreter& self) {
			return self.engine->time_point; })
		.def_prop_ro("released", [](const py_interpreter& self) {
			return tau_api::released(*self.engine);
		}, "True when reset() ran after this interpreter was built.")
		.def_prop_ro("spec_revision", [](const py_interpreter& self) {
			return interpreter_value(self, [](const interpreter_t& i) {
				return tau_api::spec_revision(i); });
		}, "Counts the updates that changed the running specification.")
		.def("current_spec", [](const py_interpreter& self) {
			return interpreter_value(self, [](const interpreter_t& i) {
				return tau_api::current_spec(i); });
		}, "The interpreter's current specification as a string. "
		"Follows every applied update; not the `u` stream, which "
		"carries the incoming revision rather than the merged result.")
		.def_prop_ro("last_update", [](const py_interpreter& self) {
			return py_update(interpreter_value(self,
				[](const interpreter_t& i) {
					return tau_api::last_update(i); }));
		}, "What became of the update the last step, update() or "
		"can_extend() was given: its status, the reason of a refusal and "
		"the revision before and after it.")

		// ── Execution ───────────────────────────────────────────────
		.def("step",
			[](py_interpreter& self, nb::dict inputs, const py_limits* limits)
			{
				if (tau_api::released(*self.engine)) return error_result(
					code_t::invalid_argument, released_message);
				const auto texts = input_texts<std::string>(self, inputs);
				return interpreter_call(self, limits,
					[&](interpreter_t& i) {
						return tau_api::take_step(i, texts).transform(
							step_for_python);
					});
			}, "inputs"_a = nb::dict(), nb::kw_only(), "limits"_a.none() = nb::none(),
			"Take one step. inputs maps the name of an input stream to its "
			"value: the text of a value, a number for a bitvector stream "
			"(1 is the number one), or True and False. Returns a result "
			"whose value has the outputs by name, the inputs that are "
			"missing (then no step was taken), and the result of the "
			"update the step carried. After an error, a limit or a "
			"cancellation the interpreter is as it was before the call.")
		.def("query",
			[](py_interpreter& self, nb::dict inputs, const py_limits* limits)
			{
				if (tau_api::released(*self.engine)) return error_result(
					code_t::invalid_argument, released_message);
				const auto texts = input_texts<std::string>(self, inputs);
				return interpreter_call(self, limits,
					[&](interpreter_t& i) {
						return tau_api::query(i, texts).transform(
							step_for_python);
					});
			}, "inputs"_a = nb::dict(), nb::kw_only(), "limits"_a.none() = nb::none(),
			"What step() would do with these inputs, without taking the "
			"step: the interpreter stays as it is. Returns what step() "
			"returns.")

		// ── Copies ──────────────────────────────────────────────────
		.def("clone",
			[clone_of](py_interpreter& self, const interpreter_options* options,
				const py_limits* limits)
			{
				return unwrapped(clone_of(self, options, limits));
			}, "options"_a.none() = nb::none(), nb::kw_only(),
			"limits"_a.none() = nb::none(),
			"A second interpreter that goes on from the same step. Nothing "
			"done to one changes the other. It has no streams but those of "
			"options: its inputs are given to step(), which returns its "
			"outputs. Returns the interpreter, or raises RuntimeError with "
			"the report. copy.copy() and copy.deepcopy() give the same.")
		.def("__copy__", [clone_of](py_interpreter& self) {
				return unwrapped(clone_of(self, nullptr, nullptr));
			})
		.def("__deepcopy__", [clone_of](py_interpreter& self, nb::handle) {
				return unwrapped(clone_of(self, nullptr, nullptr));
			}, "memo"_a)
		.def("checkpoint",
			[](py_interpreter& self, const py_limits* limits) {
				return unwrapped(interpreter_call(self, limits,
					[](interpreter_t& i) {
						return tau_api::checkpoint_of(i).transform(
							[](checkpoint_t&& at) {
								return py_checkpoint(std::move(at)); });
					}));
			}, nb::kw_only(), "limits"_a.none() = nb::none(),
			"The state the interpreter is in, for restore(); it does not "
			"change when the interpreter goes on. Raises RuntimeError with "
			"the report when it cannot be taken.")
		.def("restore",
			[](py_interpreter& self, const py_checkpoint& at,
				const py_limits* limits)
			{
				return interpreter_call(self, limits,
					[&](interpreter_t& i) {
						return tau_api::restore(i, *at.engine); });
			}, "checkpoint"_a, nb::kw_only(), "limits"_a.none() = nb::none(),
			"Go back to a checkpoint of this interpreter or of a clone of "
			"it, any number of times. The streams stay: what was written "
			"stays written. Returns a result; on an error the interpreter "
			"is as it was.")

		// ── Inspection ──────────────────────────────────────────────
		.def("reset",
			[](py_interpreter& self, const py_limits* limits) {
				return interpreter_call(self, limits,
					[](interpreter_t& i) {
						return tau_api::reset_interpreter(i); });
			}, nb::kw_only(), "limits"_a.none() = nb::none(),
			"Reset the interpreter to time t=0 (preserving spec / streams / cached_solution).")
		.def("current_state",
			[](py_interpreter& self, const py_limits* limits) {
				return interpreter_call(self, limits,
					[](interpreter_t& i) {
						return tau_api::current_state(i); });
			}, nb::kw_only(), "limits"_a.none() = nb::none(),
			"The name of the place of the strategy that the run stands at, 0 at "
			"the start; of two names only the same or different means something. "
			"Returns a result carrying the value and the report.")
		.def("accumulator_state",
			[](py_interpreter& self, const std::string& name,
				const py_limits* limits)
			{
				return interpreter_call(self, limits,
					[&](interpreter_t& i) {
						return tau_api::accumulator_state(i, name); });
			},
			"name"_a, nb::kw_only(), "limits"_a.none() = nb::none(),
			"Read-only observability of a Def 5.7 accumulator by name.")
		.def("committed_approval_hash",
			[](const py_interpreter& self) {
				return interpreter_value(self, [](const interpreter_t& i) {
					return tau_api::approval_hash(i); });
			},
			"Operator-approval hash recorded by commit_realiser (empty if no commit).")

		// ── Mealy-strategy introspection ─────────────────────────────
		.def("visualise_mealy_dot",
			[](const py_interpreter& self) {
				return interpreter_value(self, [](const interpreter_t& i) {
					return i.visualise_mealy_dot(); });
			},
			"Emit the cached Mealy strategy as a Graphviz DOT graph.")
		.def("determinise",
			[](const py_interpreter& self) {
				return interpreter_value(self, [](const interpreter_t& i) {
					return i.determinise(); });
			},
			"Return the cached deterministic Mealy strategy automaton.")
		.def("boundary_traces",
			[](py_interpreter& self, int n, int max_length,
				const py_limits* limits)
			{
				return interpreter_call(self, limits,
					[&](interpreter_t& i) {
						return tau_api::boundary_traces(i, n, max_length);
					});
			},
			"n"_a, "max_length"_a = 100, nb::kw_only(), "limits"_a.none() = nb::none(),
			"Extract up to n simple paths from the initial Mealy state, longest first. "
			"Returns a result carrying the paths and the report; a time or memory "
			"limit stops the search with an error and no value.")
		.def("commit_realiser",
			[](py_interpreter& self, const std::string& approval_hash) {
				interpreter_t& i = *self.engine;
				return interpreter_value(self, [&](const interpreter_t&) {
					return i.commit_realiser(approval_hash); });
			},
			"approval_hash"_a,
			"Record an operator-approval hash on the interpreter (Approach A3).")

		// ── PWR / runtime methods ────────────────────────────────────
		.def("can_extend",
			[](py_interpreter& self, const std::string& psi_str,
				const py_limits* limits)
			{
				return interpreter_call(self, limits,
					[&](interpreter_t& i) {
						return tau_api::can_extend(i, psi_str); });
			}, "psi"_a, nb::kw_only(), "limits"_a.none() = nb::none(),
			"Per-revision realisability pre-check via syntactic PWR. "
			"Returns a result carrying the verdict and the report; "
			"last_update says what update() would do, and why it would "
			"refuse.")
		.def("preview",
			[](py_interpreter& self, const std::string& psi_str,
				const py_limits* limits)
			{
				return interpreter_call(self, limits,
					[&](interpreter_t& i) {
						return tau_api::preview(i, psi_str).transform(
							[](auto&& told) {
								return py_preview{
									py_update(told.update),
									std::move(told.lost) }; });
					});
			}, "psi"_a, nb::kw_only(), "limits"_a.none() = nb::none(),
			"What update() would do with this update, without applying it: "
			"what would become of it, and the statements given so far "
			"that it would take something from.")
		.def("admissible_outputs",
			[assignment_to_dict](py_interpreter& self, size_t max_results,
				const py_limits* limits)
			{
				return interpreter_call(self, limits,
					[&](interpreter_t& i) {
						return tau_api::admissible_outputs(i, max_results)
							.transform([&assignment_to_dict, &i](
								std::vector<idni::tau_lang::assignment<
									node_t>>&& outputs)
							{
								std::vector<std::map<std::string,
									std::string>> out;
								out.reserve(outputs.size());
								for (const auto& asgn : outputs)
									out.push_back(
										assignment_to_dict(i, asgn));
								return out;
							});
					});
			}, "max_results"_a = 1024, nb::kw_only(), "limits"_a.none() = nb::none(),
			"Enumerate output assignments admissible at the current step (non-advancing).")

		// PWR update: pass the running-spec revision formula `psi`. F6:
		// fires between turns (via the user's call cadence), never mid-token.
		.def("update",
			[](py_interpreter& self, const std::string& psi_str,
				const py_limits* limits)
			{
				// The interpreter's own verdict travels through: a
				// rejected (unsat or ill-typed) revision reads False.
				return interpreter_call(self, limits,
					[&](interpreter_t& i) {
						return tau_api::update(i, psi_str); });
			}, "psi"_a, nb::kw_only(), "limits"_a.none() = nb::none(),
			"Apply pointwise revision: merge the running spec with `psi`. "
			"Returns a result carrying the interpreter's verdict and "
			"the report; the value is False when the revision was "
			"rejected and the running spec is left unchanged. "
			"last_update has the reason.");

	// Decision procedures over a full spec, parsed as get_interpreter
	// parses it. A backend failure (ltlsynt missing or timed out, a
	// budget, an undecidable shape) is not a verdict: the result stays
	// valueless instead of degrading to False, and its report says why
	// (code_names: parse_error / invalid_argument for bad input,
	// solver_error for UNKNOWN).
	auto decide = [](const std::string& spec_str, const py_limits* limits,
		auto&& procedure)
	{
		raise_if_init_failed();
		return engine_call(limits, [&] {
			idni::tau_lang::result<bool> r;
			// the question types no stream for a later specification
			idni::tau_lang::definitions_scope<node_t> session;
			if (auto fm = r.merge_take(
				tau_api::get_spec_as_written(spec_str)))
					if (auto v = r.merge_take(procedure(*fm))) r = *v;
			return r;
		});
	};
#define TAU_VERDICT_DOC " Returns a result whose value is the verdict, " \
	"or None (with the reason in the report) when the spec does not " \
	"parse or gets no verdict."

	m.def("sat", [decide](const std::string& spec, const py_limits* limits) {
			return decide(spec, limits, [](idni::tref fm) {
				return tau_api::sat(fm); });
		}, "spec"_a, nb::kw_only(), "limits"_a.none() = nb::none(), "Tau satisfiability: for every input sequence "
		"there are outputs, step by step and not depending on future "
		"inputs, that satisfy the spec. A spec that some input makes "
		"contradictory is unsat. unsat implies unrealizable; realizable "
		"also decides the full-LTL operators as a game." TAU_VERDICT_DOC);
	m.def("unsat", [decide](const std::string& spec, const py_limits* limits) {
			return decide(spec, limits, [](idni::tref fm) {
				return tau_api::unsat(fm); });
		}, "spec"_a, nb::kw_only(), "limits"_a.none() = nb::none(), "Negation of sat." TAU_VERDICT_DOC);
	m.def("valid", [decide](const std::string& spec, const py_limits* limits) {
			return decide(spec, limits, [](idni::tref fm) {
				return tau_api::valid(fm); });
		}, "spec"_a, nb::kw_only(), "limits"_a.none() = nb::none(), "Does every trace satisfy the spec?" TAU_VERDICT_DOC);
	// realizable and unrealizable take the string API's own entry, which
	// adds the overflow warnings of the operations a run reaches (README,
	// "Overflow warnings"), as the REPL does; the tree entry has none.
	m.def("realizable", [](const std::string& spec, const py_limits* limits) {
			raise_if_init_failed();
			return engine_call(limits,
				[&] { return tau_api::realizable(spec); });
		}, "spec"_a, nb::kw_only(), "limits"_a.none() = nb::none(), "Can the outputs be chosen, step by "
		"step, so that the spec holds for every input sequence? "
		"get_interpreter rejects an unrealizable spec." TAU_VERDICT_DOC);
	m.def("unrealizable", [](const std::string& spec, const py_limits* limits) {
			raise_if_init_failed();
			return engine_call(limits,
				[&] { return tau_api::unrealizable(spec); });
		}, "spec"_a, nb::kw_only(), "limits"_a.none() = nb::none(), "Negation of realizable." TAU_VERDICT_DOC);
	m.def("realizable_after", [](const std::string& spec,
			const std::string& played, const py_limits* limits)
		{
			raise_if_init_failed();
			return engine_call(limits,
				[&] { return tau_api::realizable_after(spec, played); });
		}, "spec"_a, "played"_a, nb::kw_only(), "limits"_a.none() = nb::none(),
		"Is the spec realizable from the step after those whose values "
		"`played` gives, as in \"i1[0] = 1 && o1[0] = 0\"? The spec is read "
		"as an update that takes effect there: its o1[t-1] and o1[-1] read "
		"the given values. An error when it can depend on a value that is "
		"not given." TAU_VERDICT_DOC);
	// The historical name of realizable.
	m.def("is_realizable", [](const std::string& spec, const py_limits* limits) {
			raise_if_init_failed();
			return engine_call(limits,
				[&] { return tau_api::realizable(spec); });
		}, "spec"_a, nb::kw_only(), "limits"_a.none() = nb::none(), "Alias of realizable." TAU_VERDICT_DOC);

	m.def("unsat_core",
		[](const std::string& spec, bool realizability,
			const py_limits* limits)
		{
			raise_if_init_failed();
			return engine_call(limits, [&] {
				return tau_api::unsat_core(spec, realizability); });
		}, "spec"_a, "realizability"_a = true, nb::kw_only(), "limits"_a.none() = nb::none(),
		"A subset-minimal list of the spec's top-level conjuncts "
		"(always (A && B) split into always A, always B) that is "
		"already unrealizable (realizability=True) or unsatisfiable "
		"(False). An empty list when the spec has no conflict; None "
		"when the spec gets no verdict. A warning in the report means "
		"a sub-check got no verdict and the core may not be minimal.");
#undef TAU_VERDICT_DOC

	// Free function: apply_preferences.
	m.def("apply_preferences",
		[](const std::string& spec_str, const PreferenceOrder& po,
			const py_limits* limits)
		{
			raise_if_init_failed();
			return engine_call(limits, [&] {
				return tau_api::apply_preferences(spec_str, po); });
		}, "spec"_a, "po"_a, nb::kw_only(), "limits"_a.none() = nb::none(),
		"Strengthen a spec with operator preferences (lex-priority). "
		"Returns a result carrying the strengthened spec and the report.");

	// Diagnostics
	nb::class_<py_report>(m, "report",
		"Structured diagnostics for one api call: the three display "
		"bands kept apart, plus the raw code tags.")
		.def_ro("errors", &py_report::errors)
		.def_ro("warnings", &py_report::warnings)
		.def_ro("infos", &py_report::infos)
		.def_ro("codes", &py_report::codes)
		.def_ro("code_names", &py_report::code_names)
		.def_ro("has_error", &py_report::has_error)
		.def_ro("awaiting_input", &py_report::awaiting_input,
			"True when the call stopped because a step needs an "
			"input value (code::invalid_state).")
		.def("__str__", [](const py_report& r) { return r.text; })
		.def("__repr__", [](const py_report& r) {
			return "<tau.report errors=" +
				std::to_string(r.errors.size()) + " warnings=" +
				std::to_string(r.warnings.size()) + ">";
		});

	nb::class_<py_result>(m, "result",
		"What an api call produced plus its diagnostics report. "
		"Falsy when there is no value; `value` is None then.")
		.def_ro("value", &py_result::value)
		.def_ro("report", &py_result::report)
		.def("__bool__", [](const py_result& r) { return r.has_value; })
		.def("unwrap", [](const py_result& r) {
			if (!r.has_value)
				throw std::runtime_error(r.report.text);
			return r.value;
		}, "The value, or raise RuntimeError with the report.")
		.def("__repr__", [](const py_result& r) {
			return std::string("<tau.result ") + (r.has_value
				? "ok" : "empty") + " errors=" +
				std::to_string(r.report.errors.size()) + ">";
		});

	// API functions
	auto interpreter_from = [](idni::tau_lang::result<interpreter_t>&& r) {
		return std::move(r).transform([](interpreter_t&& i) {
			return py_interpreter(std::move(i)); });
	};
	m.def("get_interpreter",
		[interpreter_from](const std::string& spec, const py_limits* limits) {
			raise_if_init_failed();
			return engine_call(limits, [&] {
				return interpreter_from(tau_api::get_interpreter(spec)); });
		}, "specification"_a, nb::kw_only(), "limits"_a.none() = nb::none(),
		"Create an interpreter from a specification string. "
		"Returns a result carrying the value and report.");

	m.def("get_interpreter",
		[interpreter_from](const std::string& spec, interpreter_options& opts,
			const py_limits* limits)
		{
			raise_if_init_failed();
			return engine_call(limits, [&] {
				return interpreter_from(
					tau_api::get_interpreter(spec, opts)); });
		}, "specification"_a, "options"_a, nb::kw_only(), "limits"_a.none() = nb::none(),
		"Create an interpreter from a specification string with "
		"options. Returns a result carrying the value and report.");

	m.def("get_inputs_for_step",
		[](py_interpreter& i, const py_limits* limits) {
			return interpreter_call(i, limits, [](interpreter_t& e) {
				return tau_api::get_inputs_for_step(e); });
		}, "interpreter"_a, nb::kw_only(), "limits"_a.none() = nb::none(),
		"Get the inputs needed for the next step. "
		"Returns a result carrying the value and report.");

	m.def("step",
		[](py_interpreter& i, nb::dict inputs, const py_limits* limits) {
			raise_if_init_failed();
			if (tau_api::released(*i.engine)) return error_result(
				code_t::invalid_argument, released_message);
			const auto texts = input_texts<stream_at>(i, inputs);
			// interactive=false, as the ctypes and JS bindings pass: the
			// pause when auto_continue is off is for the CLI's prompt. A
			// caller of this binding runs its own loop, and the paused
			// step had advanced time and dropped its outputs.
			return interpreter_call(i, limits, [&](interpreter_t& e) {
				return tau_api::step(e, texts, /*interactive=*/false); });
		}, "interpreter"_a, "inputs"_a, nb::kw_only(), "limits"_a.none() = nb::none(),
		"Step the interpreter with given inputs, a map of stream_at to a "
		"value: text, a number for a bitvector stream, True or False. "
		"Returns a result carrying the value and report.");

	m.def("step",
		[](py_interpreter& i, const py_limits* limits) {
			// noninteractive, as the overload with inputs: it reads the
			// inputs from the remapped streams, and a pause would drop
			// the outputs of a step that had advanced time
			return interpreter_call(i, limits, [](interpreter_t& e) {
				return tau_api::step_noninteractive(e); });
		}, "interpreter"_a, nb::kw_only(), "limits"_a.none() = nb::none(),
		"Step the interpreter without inputs (uses remapped streams). "
		"Returns a result carrying the value and report.");

}
