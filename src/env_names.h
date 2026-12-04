// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file env_names.h
 * @brief The names of the environment variables of the process, and the
 * warning about a variable of the options that no option reads.
 */

#ifndef __IDNI__TAU__ENV_NAMES_H__
#define __IDNI__TAU__ENV_NAMES_H__

#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#if defined(_WIN32) && !defined(__CYGWIN__)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
extern char** environ;
#endif

#include "utility/options.h"
#include "parse_error_hint.h"
#include "tau_diagnostics.h"

namespace idni::tau_lang {

/// The names of the environment variables of the process that start with
/// @p prefix.
inline std::vector<std::string> env_names(std::string_view prefix) {
	std::vector<std::string> names;
	auto add = [&](std::string_view entry) {
		// the Windows block also holds entries such as `=C:=C:\`, whose
		// name is empty
		const size_t eq = entry.find('=');
		if (eq == std::string_view::npos || eq == 0) return;
		const std::string_view name = entry.substr(0, eq);
		if (name.substr(0, prefix.size()) == prefix) names.emplace_back(name);
	};
#if defined(_WIN32) && !defined(__CYGWIN__)
	if (char* block = GetEnvironmentStringsA()) {
		for (const char* e = block; *e; e += std::strlen(e) + 1) add(e);
		FreeEnvironmentStringsA(block);
	}
#else
	for (char** e = environ; e && *e; ++e) add(*e);
#endif
	return names;
}

/// One warning for each environment variable of @p prefix that is the
/// variable of no option of @p repo and is one edit away from the variable
/// of an option that reads the environment: a misspelled
/// `TAU_MAX_FIXPOINT_STEP` is read by nothing, and names
/// `TAU_MAX_FIXPOINT_STEPS`.
inline result<void> misspelled_option_variables(
	const idni::options_repository& repo, std::string_view prefix)
{
	result<void> r;
	std::vector<std::string> variables, read;
	for (const std::string& name : repo.names()) {
		std::string var = idni::detail::option_env_name(prefix, name);
		if (auto spec = repo.find(name); spec && spec->from_env)
			read.push_back(var);
		variables.push_back(std::move(var));
	}
	for (const std::string& var : env_names(prefix)) {
		if (std::ranges::find(variables, var) != variables.end()) continue;
		for (const std::string& known : read)
			if (one_edit_apart(var, known)) {
				r.warning(messages::env_variable_of_no_option,
					{ { label::name, var },
					  { label::expected, known } });
				break;
			}
	}
	return r;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__ENV_NAMES_H__
