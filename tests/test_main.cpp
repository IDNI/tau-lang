// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// main() of every C++ suite, with the implementation half of doctest and the
// benchmark listener: compiled once, into the static library TAU_test_main.
// A suite that defines its own main() links none of it.

#define DOCTEST_CONFIG_IMPLEMENT

#include "test_init.h"
#include "benchmark_listener.h"

// Experiment overrides for the preprocessing/solver placement parameters;
// every variable left unset keeps the shipped default, so an unset
// environment is exactly today's behaviour. Applied from main() rather than
// from a file-scope object with a constructor: main() lives here, it is the
// one-time setup this header already owns, and it runs before doctest
// registers or executes anything -- no inline-variable-per-TU question
// arises at all.
//
// A value that is not a whole number in range is an error: main() prints it
// and exits with 1 before any case runs, so an experiment never measures the
// default in place of the value it names. The labels are named in full: the
// macOS <sys/ucred.h> declares a global struct label, which the
// using-directive above makes ambiguous.
inline idni::diagnostics::result<void> apply_tau_experiment_env() {
	idni::diagnostics::result<void> r;
	auto env_int = [&r](const char* name, int lo, int hi, int fallback) {
		auto v = test_env(name);
		const bool read = v.has_value();
		const std::optional<std::string> text =
			read ? v.value() : std::nullopt;
		r.merge(std::move(v));
		if (!read || !text) return fallback;
		int i = 0;
		const char* first = text->data();
		const char* last = first + text->size();
		const auto [end, ec] = std::from_chars(first, last, i);
		if (ec != std::errc{} || end != last || i < lo || i > hi) {
			r.error(idni::diagnostics::code::invalid_argument,
				idni::parser_strings::messages::option_env_bad_value,
				{ { idni::parser_strings::label::name, name },
				  { idni::parser_strings::label::value, *text } });
			return fallback;
		}
		return i;
	};
	preprocess_placement = static_cast<preprocess_site>(
		env_int("TAU_PREPROCESS_PLACEMENT", 0, 2,
			static_cast<int>(preprocess_placement)));
	preprocess_method = static_cast<preprocess_mode>(
		env_int("TAU_PREPROCESS_METHOD", 0, 1,
			static_cast<int>(preprocess_method)));
	solver_placement = static_cast<solver_site>(
		env_int("TAU_SOLVER_PLACEMENT", 0, 2,
			static_cast<int>(solver_placement)));
	cvc5_options = static_cast<cvc5_option_set>(
		env_int("TAU_CVC5_OPTIONS", 0,
			static_cast<int>(cvc5_option_set::nested_qe),
			static_cast<int>(cvc5_options)));
	return r;
}

int main(int argc, char** argv) {
	// ctest reads a pipe, which stdio buffers, and a crash loses that buffer
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	if (int rc = bounded_child_main(argc, argv); rc >= 0) return rc;
	enable_bounded_children();
	// A worker testing first use must run before tau_init.
	if (test_child_hook)
		if (int rc = test_child_hook(argc, argv); rc >= 0) return rc;
	auto experiment = apply_tau_experiment_env();
	experiment.print_pending();
	if (experiment.has_error()) return 1;
	DBG(std::cout << "Logging severity level: " << logging::level() << "\n";)
#ifdef TAU_LOG_TRACE_TESTS
	logging::trace();
	std::cout << "Logging severity level set: " << logging::level() << "\n";
#endif // TAU_LOG_TRACE_TESTS

	if (test_tau_init_hook) {
		auto init = test_tau_init_hook();
		init.print_pending();
		if (!init.has_value()) return 1;
		auto env = idni::options().load_env("TAU_");
		env.print_pending();
		if (!env.has_value()) return 1;
	}
	const int rc = doctest::Context(argc, argv).run();
	if (test_tau_cleanup_hook) test_tau_cleanup_hook();
	return rc;
}
