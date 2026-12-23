// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// What the Spot backend (spot.cpp) shares with its own suite,
// tests/unit/test_parse_hoa.cpp: the steps between a request and what the
// tools print. Each function is documented at its definition.

#ifndef __IDNI__TAU__BACKENDS__SPOT__SPOT_DETAIL_H__
#define __IDNI__TAU__BACKENDS__SPOT__SPOT_DETAIL_H__

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "backends/spot/spot.h"

namespace idni::tau_lang {

// The longest command line, in characters, that the proposition lists may
// take: Linux caps one argument at MAX_ARG_STRLEN (32 pages, 131072 bytes
// with its NUL), Windows a whole command line at 32767 characters.
#ifdef _WIN32
inline constexpr size_t ltlsynt_max_list_chars = 30000;
#else
inline constexpr size_t ltlsynt_max_list_chars = 131000;
#endif

// What ltlsynt is given for a formula and its propositions.
struct ltlsynt_names {
	std::string formula;
	std::vector<std::string> ins, outs, unobservable;
	// The name each short name stands for; empty when no name was changed.
	std::map<std::string, std::string> original;
};

// A verdict line is "REALIZABLE\n<hoa>" or "UNREALIZABLE\n", anywhere else
// there is no verdict. Used only by `synthesize`.
struct verdict_line { bool realizable; std::string body; };

result<void> add_proposition_lists(std::vector<std::string>& argv,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, size_t reserved = 0);

result<void> add_ltlsynt_propositions(std::vector<std::string>& argv,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs,
	const std::vector<std::string>& unobservable = {});

std::string rename_spot_names(const std::string& text,
	const std::map<std::string, std::string>& to,
	std::set<std::string>* seen = nullptr);

result<ltlsynt_names> ltlsynt_names_for(const std::string& formula,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs,
	const std::vector<std::string>& unobservable);

result<std::string> restore_hoa_names(const std::string& hoa,
	const std::map<std::string, std::string>& original);

std::string restore_aiger_names(const std::string& aag,
	const std::map<std::string, std::string>& original);

std::optional<verdict_line> parse_verdict_line(const std::string& out);

bool cut_at_note(std::string& text, std::string_view note);

result<void> check_ltlsynt(int timeout_sec);

std::vector<std::string> lbt_tokens(const std::string& text);

std::optional<std::vector<std::string>> violation_formulas(
	const std::vector<std::string>& tokens);

std::vector<std::string> remove_ap_arguments(
	const std::vector<std::string>& names,
	size_t max_chars = ltlsynt_max_list_chars);

result<bool> strategy_answers_every_input(const std::string& hoa,
	const std::vector<std::string>& outs, int timeout_sec,
	size_t max_chars);

std::vector<std::string> strategy_constructions(
	const std::string& first);

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BACKENDS__SPOT__SPOT_DETAIL_H__
