// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Guarded, as a unit that includes this header twice would define its
// inline helpers twice.
#ifndef __IDNI__TAU__TESTS__TEST_HELPERS_H__
#define __IDNI__TAU__TESTS__TEST_HELPERS_H__

#ifdef DEBUG
// including instead of #include "tau.h" to avoid errors pointing to the generated tau.h
// tau_pack.h brings tau_tree.h and the header of every configured BA, so no BA
// is named here.
#	include "tau_pack.h"
#	include "boolean_algebras/nso_ba.h"
#	include "boolean_algebras/variant_ba.h"
#	include "ba_constants.h"
#	include "base_ba_dispatcher.h"
#	include "api.h"
#else
#	include "tau.h"
#endif // DEBUG

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <cerrno>
#include <csignal>
#include <cstring>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

namespace idni::tau_lang {

using strings = std::vector<std::string>;

using node_t = tau_lang::node<bas_pack>;

namespace test_init_detail {
	// The constructor only stores a pointer -- it must never touch the
	// grammar or build a tree node, since static init order across
	// translation units is unordered; main() calls it once that ends.
	struct _tau_init_registrar {
		_tau_init_registrar() {
			test_tau_init_hook = &tau_init<node_t>;
			test_tau_cleanup_hook = &ba_constants<node_t>::cleanup;
		}
	};
	inline _tau_init_registrar _tau_init_registrar_instance;

	// A case that needs ltlsynt decides whether to skip while it
	// registers, before main() binds the options from the environment,
	// and the Spot of the store package is named by TAU_SPOT_BIN alone.
	// So spot-bin is bound here first, in a repository of its own that
	// reads the environment; main() binds every option again.
	struct _spot_bin_registrar {
		_spot_bin_registrar() {
			// A set of its own, not tau_core_option_set: that set is an
			// inline variable, which the MSVC ABI may initialize after
			// this object, and an empty set binds nothing.
			const idni::option_set spot_bin_only{ {
				{ "spot-bin", "ltl", std::string(),
					"directory searched for the Spot tools before "
					"PATH (empty = off)" } } };
			idni::options_repository repo;
			if (!repo.declare(spot_bin_only).has_value()) return;
			if (!repo.bind("spot-bin", spot_bin_param).has_value()) return;
			// a bad value of another variable is main()'s to report
			auto env = repo.load_env("TAU_");
			(void) env;
		}
	};
	// One instance per unit, not one inline instance: a unit initializes
	// its own static objects in the order it defines them, so the binding
	// comes before the cases it registers below this header. The MSVC ABI,
	// which clang-cl follows, does not keep that order for an inline
	// variable, and the gates were probed before the binding there. Each
	// unit binds the same value again, which is cheap.
	static _spot_bin_registrar _spot_bin_registrar_instance;
}

using tau = tree<node_t>;
using tt = tau::traverser;
using bac = ba_constants<node_t>;

/// Sets an option by name for one scope and restores its previous text. The
/// environment is read once at start, so a case sets the option instead.
struct option_text_guard {
	std::string name;
	std::string saved;
	option_text_guard(std::string n, std::string_view text)
		: name(std::move(n))
	{
		auto old = idni::options().get_text(name);
		REQUIRE(old.has_value());
		saved = old.value();
		REQUIRE(idni::options().set_text(name, text).has_value());
	}
	~option_text_guard() {
		CHECK(idni::options().set_text(name, saved).has_value());
	}
	option_text_guard(const option_text_guard&) = delete;
	option_text_guard& operator=(const option_text_guard&) = delete;
};

/// @brief Whether @p rep carries an error tagged @p c and no error of any
/// other code, so a check expecting that one failure cannot pass on another.
inline bool report_fails_only_with(const report& rep, code c) {
	bool found = false;
	for (const auto& n : rep.nodes()) {
		if (!diag::is_error(n.tag)) continue;
		if (n.tag != c) return false;
		found = true;
	}
	return found;
}

inline tau::get_options parse_bf() {
	static tau::get_options opts{ .parse = { .start = tau::bf } };
	return opts;
}

inline tau::get_options parse_wff() {
	static tau::get_options opts{ .parse = { .start = tau::wff } };
	return opts;
}

// @p s parsed with @p opts; a sample that does not parse fails the test.
inline tref parse_or_fail(const std::string& s, tau::get_options opts) {
	auto r = tau::get(s, opts);
	if (!r.has_value()) r.print();
	REQUIRE( r.has_value() );
	tref t = r.value();
	REQUIRE( t != nullptr );
	return t;
}

// @p s parsed as a wff, through the hooks unless @p hooks is false; a sample
// that does not parse fails the test.
inline tref parse_wff_or_fail(const std::string& s, bool hooks = true) {
	return parse_or_fail(s, { .parse = { .start = tau::wff },
		.reget_with_hooks = hooks });
}

// @p s parsed as a bf, through the hooks unless @p hooks is false; a sample
// that does not parse fails the test.
inline tref parse_bf_or_fail(const std::string& s, bool hooks = true) {
	return parse_or_fail(s, { .parse = { .start = tau::bf },
		.reget_with_hooks = hooks });
}

inline tau::get_options parse_rec_relations() {
	static tau::get_options opts{ .parse = { .start = tau::definitions } };
	return opts;
}

inline std::optional<rr<node_t>> get_bf_nso_rr(const char* rec, const char* sample) {
	auto prr = parse_rec_relations();
	auto rec_r = tau::get(rec, prr);
	// "" is the documented no-extra-relations idiom: definitions is
	// one-or-more, so it always fails to parse; get_rec_relations tolerates
	// a null tref. A non-empty rec that still fails is a real bug in the
	// caller's input, so its report is printed rather than dropped, but the
	// helper stays tolerant (matching pre-refactor behavior) and falls back
	// to an empty rule set either way.
	if (!rec_r.has_value() && rec && *rec) rec_r.print();
	rewriter::rules rrs = get_rec_relations<node_t>(
		rec_r.has_value() ? rec_r.value() : nullptr);
	auto pbf = parse_bf();
	auto main_fm_r = tau::get(sample, pbf);
	if (!main_fm_r.has_value()) return {};
	tref main_fm = main_fm_r.value();
	if (!main_fm) return {};
	return rr<node_t>(rrs, tau::geth(main_fm));
}

inline result<rr<node_t>> get_nso_rr(const char* sample)
{
	// DBG(TAU_LOG_TRACE << "get_nso_rr: " << sample;)
	auto spec_r = tau::get(sample);
	if (!spec_r.has_value()) return {};
	tref spec = spec_r.value();
	if (!spec) return {};
	return get_nso_rr<node_t>(spec);
}

// The main formula of spec @p s, or nullptr when it does not parse.
inline tref spec_main(const std::string& s) {
	auto nso_rr = get_nso_rr<node_t>(tau::get(s).value_or(nullptr));
	if (!nso_rr.has_value()) return nullptr;
	return nso_rr.value().main->get();
}

// ── comparing a result with what a case expects ────────────────────────────

/// The outcome of comparing a result with what a case expects. It converts
/// to bool, so a check reads it as it read a bool, and doctest prints it when
/// the check fails: `detail` names the actual result and what was expected,
/// and for a comparison of trees the keys compared.
struct match_result {
	bool ok = false;
	std::string detail;
	operator bool() const { return ok; }
};

inline std::ostream& operator<<(std::ostream& os, const match_result& m) {
	os << (m.ok ? "match" : "no match");
	if (!m.detail.empty()) os << "\n" << m.detail;
	return os;
}

/// The printed form of @p t, or "null".
inline std::string printed_or_null(tref t) {
	return t ? tau::get(t).to_str() : std::string("null");
}

/// One line per expected text.
inline std::string expected_lines(const strings& expected) {
	if (expected.empty()) return "\nexpected: nothing";
	std::string s;
	for (const auto& e : expected) s += "\nexpected: " + e;
	return s;
}

/// The report of @p r as it prints.
template <typename T>
std::string report_text_of(const result<T>& r) {
	std::ostringstream os;
	r.print(os);
	return os.str();
}

/// The values a run wrote, when their count is not the one expected.
inline std::string value_count_mismatch(const strings& values,
	size_t expected)
{
	std::string s = std::to_string(values.size()) + " values where "
		+ std::to_string(expected) + " are expected";
	for (const auto& v : values) s += "\nvalue: " + v;
	return s;
}

inline match_result get_nso_rr_and_check(const char* sample,
	typename node_t::type nt)
{
	auto nso_rr = get_nso_rr(sample);
	if (!nso_rr.has_value())
		return { false, std::string("the sample does not parse: ")
			+ sample };
	auto x = tt(nso_rr.value().main) | nt;
	return { x.has_value(), "main: "
		+ printed_or_null(nso_rr.value().main->get())
		+ "\nexpected a child " + node_t::name(nt) };
}

inline match_result normalize_and_check(const char* sample,
	typename node_t::type nt, bool expect_fail = false)
{
	using node = node_t;
	const std::string want = std::string(expect_fail
		? "\nexpected no " : "\nexpected a ") + node::name(nt)
		+ " at the top of the normal form of " + sample;
	auto nso_rr = get_nso_rr(sample);
	if (!nso_rr.has_value())
		return { expect_fail, "the sample does not parse" + want };

	DBG(TAU_LOG_DEBUG << "(T) nso_rr: " << to_str<node>(nso_rr.value());)

	auto normalized = normalizer<node>(nso_rr.value());
	if (!normalized.has_value())
		return { expect_fail, "the normalization failed: "
			+ report_text_of(normalized) + want };
	tref result = normalized.value();
	if (!result)
		return { expect_fail, "the normalization gave no formula" + want };

	DBG(TAU_LOG_DEBUG << "(T) Normalized result: " << TAU_LOG_FM(result);)

	return { tau::get(result).child_is(nt) != expect_fail,
		"normalized: " + tau::get(result).to_str() + want };
}

inline match_result normalize_and_expect_fail(const char* sample,
	typename node_t::type nt)
{
	return normalize_and_check(sample, nt, true);
}

inline match_result matches_to_any_of(const std::string& fm_str,
	const strings& expected)
{
#ifdef DEBUG // report noncanonicality, never gate the result on expected[0]
	if (!expected.empty()) {
		if (fm_str != expected[0]) TAU_LOG_INFO << "expression: "
			<< fm_str << " is not canonical. expected: "
			<< expected[0];
		else TAU_LOG_TRACE << "expression: " << fm_str;
	}
#endif // DEBUG
	for (const auto& e : expected) if (fm_str == e) {
		DBG(TAU_LOG_TRACE << "found in expected: " << fm_str;)
		return { true, "actual:   " + fm_str };
	}
	return { false, "actual:   " + fm_str + expected_lines(expected) };
}

inline match_result matches_to_str_to_any_of(tref fm, const strings& expected) {
	return matches_to_any_of(tau::get(fm).to_str(), expected);
}

inline match_result values_matches_any_of(const strings& values,
	const std::vector<strings>& expected)
{
	if (values.size() != expected.size())
		return { false, value_count_mismatch(values, expected.size()) };
	for (size_t i = 0; i < values.size(); i++) {
#ifdef DEBUG
		std::stringstream ss; ss << "\nvalues[" << i << "]:\n\t"
			<< values[i] << "\nexpected[" << i << "]:\n";
		for (const auto& e : expected[i]) ss << "\t" << e << "\n";
		TAU_LOG_TRACE << ss.str();
#endif
		auto m = matches_to_any_of(values[i], expected[i]);
		if (!m) return { false, "value " + std::to_string(i) + ":\n"
			+ m.detail };
		DBG(TAU_LOG_TRACE << "found in expected: " << values[i];)
	}
	return { true, {} };
}

/// @brief Conjuncts of @p s, without any leading `always`, sorted.
inline strings sorted_conjuncts(const std::string& s) {
	static const std::string always = "always ", sep = " && ";
	std::string body = s.starts_with(always) ? s.substr(always.size()) : s;
	strings out;
	for (size_t p = 0, q; ; p = q + sep.size()) {
		q = body.find(sep, p);
		if (q == std::string::npos) { out.push_back(body.substr(p)); break; }
		out.push_back(body.substr(p, q - p));
	}
	std::sort(out.begin(), out.end());
	return out;
}

/// @brief `true` when each of @p values carries exactly the conjuncts listed
/// at its position in @p expected, in any order.
inline match_result values_match_conjunct_sets(const strings& values,
	const std::vector<strings>& expected)
{
	if (values.size() != expected.size())
		return { false, value_count_mismatch(values, expected.size()) };
	for (size_t i = 0; i < values.size(); i++) {
		strings want = expected[i];
		std::sort(want.begin(), want.end());
		if (sorted_conjuncts(values[i]) != want) {
			DBG(TAU_LOG_TRACE << "conjuncts differ at " << i << ": "
				<< values[i];)
			std::string why = "value " + std::to_string(i) + ": "
				+ values[i] + "\nexpected the conjuncts:";
			for (const auto& w : want) why += "\n  " + w;
			return { false, why };
		}
	}
	return { true, {} };
}

inline strings split_str(const std::string& s, const std::string& sep) {
	strings parts;
	size_t pos = 0, next;
	while ((next = s.find(sep, pos)) != std::string::npos) {
		parts.push_back(s.substr(pos, next - pos));
		pos = next + sep.size();
	}
	parts.push_back(s.substr(pos));
	return parts;
}

// Sorts s's operands, split on sep, and rejoins them with sep. A no-op
// when s does not contain sep.
inline std::string sort_join(const std::string& s, const std::string& sep) {
	strings parts = split_str(s, sep);
	if (parts.size() < 2) return s;
	std::sort(parts.begin(), parts.end());
	std::string result;
	for (size_t i = 0; i < parts.size(); i++) {
		if (i) result += sep;
		result += parts[i];
	}
	return result;
}

// Sorts fm_str's top-level " && " conjuncts, and within each conjunct the
// space-joined operands of its bf "and" (printed with no operator) on
// either side of its " = ", so two orderings of the same conjunction
// compare equal regardless of which of its commutative operators reordered.
// A leading "always " applies to the whole formula, not to the first
// conjunct, so it is set aside and restored afterwards. A no-op when
// fm_str has no " && ".
inline std::string canonical_conjunct_order(const std::string& fm_str) {
	static const std::string always_prefix = "always ";
	static const std::string and_sep = " && ";
	static const std::string eq_sep = " = ";
	const bool has_always = fm_str.starts_with(always_prefix);
	const std::string body = has_always
		? fm_str.substr(always_prefix.size()) : fm_str;
	strings conjuncts = split_str(body, and_sep);
	if (conjuncts.size() < 2) return fm_str;
	for (auto& conjunct : conjuncts) {
		strings sides = split_str(conjunct, eq_sep);
		for (auto& side : sides) side = sort_join(side, " ");
		std::string rebuilt;
		for (size_t i = 0; i < sides.size(); i++) {
			if (i) rebuilt += eq_sep;
			rebuilt += sides[i];
		}
		conjunct = rebuilt;
	}
	std::sort(conjuncts.begin(), conjuncts.end());
	std::string result = has_always ? always_prefix : "";
	for (size_t i = 0; i < conjuncts.size(); i++) {
		if (i) result += and_sep;
		result += conjuncts[i];
	}
	return result;
}

inline match_result matches_to_any_of_canonical_conjuncts(
	const std::string& fm_str, const strings& expected)
{
	const std::string canon = canonical_conjunct_order(fm_str);
	for (const auto& e : expected)
		if (canon == canonical_conjunct_order(e))
			return { true, "actual:   " + fm_str };
	return { false, "actual:   " + fm_str + expected_lines(expected) };
}

inline match_result values_matches_any_of_canonical_conjuncts(
	const strings& values, const std::vector<strings>& expected)
{
	if (values.size() != expected.size())
		return { false, value_count_mismatch(values, expected.size()) };
	for (size_t i = 0; i < values.size(); i++) {
		auto m = matches_to_any_of_canonical_conjuncts(values[i],
			expected[i]);
		if (!m) return { false, "value " + std::to_string(i) + ":\n"
			+ m.detail };
	}
	return { true, {} };
}

// ── tree comparison modulo AND/OR commutativity ─────────────────────────────
//
// canonical_conjunct_order (above) sorts substrings of the *printed* form,
// so it only sees a top-level " && " split and nothing where bf_and prints
// as juxtaposition or "&" (tau_tree_printers.tmpl.h). The helpers below
// compare the *tree* instead, so they reach commutativity nested at any
// depth and printed forms with no delimiter at all.

// True for the associative-commutative Boolean connectives only. Every
// other operator -- crucially bf_eq, whose operand orientation is meant to
// be canonical -- is left untouched by the functions below. bf_eq gets its
// own, narrower exception: see is_bare_variable_operand.
inline bool is_and_or_nt(size_t nt) {
	return nt == tau::wff_and || nt == tau::wff_or
		|| nt == tau::bf_and  || nt == tau::bf_or;
}

// True for a bf_eq operand that is a plain variable -- neither an
// uninterpreted constant, nor an input or output stream variable.
// simplify_using_equality_term_comp (src/heuristics/simplify_using_equality.tmpl.h)
// gives every other category a canonical priority order; only this one
// falls through to tau::subtree_less, a content-hash tie-break.
// simplify_using_equality_dnf::term_comp (normal_forms_bf.tmpl.h)
// implements the same order on the DNF path. op is a bf-typed bf_eq child,
// as build_bf_eq requires.
inline bool is_bare_variable_operand(tref op) {
	const auto& o = tau::get(op);
	if (o.children_size() != 1) return false;
	const auto& v = o[0];
	if (!v.is(tau::variable)) return false;
	if (v.is_input_variable() || v.is_output_variable()) return false;
	if (v.children_size() && v[0].is(tau::uconst_name)) return false;
	return true;
}

// The single-child nonterminal ("wff" or "bf") that wraps every operand of
// nt, and sits between one wff_and/bf_and (etc.) node and the next link of
// the same chain. build_wff_and/build_bf_and (tau_tree_builders.tmpl.h)
// build exactly `get(wrapper, get(nt, l, r))`.
inline size_t and_or_wrapper_nt(size_t nt) {
	return (nt == tau::wff_and || nt == tau::wff_or) ? tau::wff : tau::bf;
}

// Structural key for t. At an and/or node, operands sort at every nesting
// level, since their order carries no meaning, and an operand of the same
// connective splices its own operands in (associativity); an operand of the
// other connective keeps its key, so nesting across the two connectives
// counts. A bf_eq between two bare variables (is_bare_variable_operand)
// sorts its pair the same way, since that orientation is only a
// content-hash tie-break. Every other node keeps its child order, since
// there the orientation is canonical and a violation of it must still fail.
// Each node enters the key as the tree identifies it (node::operator<=>):
// its nonterminal, its type, its ext bit and its data, so two trees whose
// types differ do not match. Post-order, so every child key is ready when
// its parent is visited.
inline std::string canonicalize_tref(tref t) {
	if (!t) return "-";
	std::unordered_map<tref, std::string> key;
	std::unordered_map<tref, strings> chain;
	auto join = [](const strings& v, const char* open, const char* close) {
		std::string r = open;
		for (size_t i = 0; i < v.size(); i++) {
			if (i) r += ",";
			r += v[i];
		}
		return r + close;
	};
	// The data of a stream is its direction as the engine reads it
	// (io_var_direction), so a stream a bare parse leaves unresolved matches
	// the resolved stream of the same name; a leaf's data is its printed
	// text, below.
	auto label = [](tref n) {
		const auto& nd = tau::get(n);
		std::string l = std::to_string(nd.value.nt);
		if (nd.value.ba_type) l += "<"
			+ ba_types<node_t>::name_or_invalid(nd.value.ba_type) + ">";
		if (nd.value.ext) l += "^";
		if (nd.is(tau::io_var)) l += "@"
			+ std::to_string(io_var_direction<node_t>(n));
		else if (nd.children_size() && nd.value.data) l += "#"
			+ std::to_string(static_cast<uint64_t>(nd.value.data));
		return l;
	};
	auto visit = [&](tref n) {
		const auto& nd = tau::get(n);
		const size_t nt = nd.value.nt;
		const size_t cs = nd.children_size();
		const std::string tag = label(n);
		if (is_and_or_nt(nt)) {
			const size_t wrapper = and_or_wrapper_nt(nt);
			strings ops;
			for (size_t i = 0; i < cs; i++) {
				tref c = nd[i].get();
				const auto& cd = tau::get(c);
				// operands sit under a single-child
				// wrapper; a nested chain of the same
				// connective splices in
				if (cd.value.nt == wrapper
					&& cd.children_size() == 1)
						c = cd.only_child();
				auto it = chain.find(c);
				if (it != chain.end() && tau::get(c).value.nt == nt)
					ops.insert(ops.end(),
						it->second.begin(),
						it->second.end());
				else ops.push_back(key[c]);
			}
			std::sort(ops.begin(), ops.end());
			chain[n] = ops;
			key[n] = tag + join(ops, "[", "]");
			return true;
		}
		if (nt == tau::bf_eq && cs == 2
			&& is_bare_variable_operand(nd[0].get())
			&& is_bare_variable_operand(nd[1].get()))
		{
			strings p{ key[nd[0].get()], key[nd[1].get()] };
			std::sort(p.begin(), p.end());
			key[n] = tag + join(p, "(", ")");
			return true;
		}
		if (cs == 0) { key[n] = tag + ":" + nd.to_str(); return true; }
		strings ch;
		for (size_t i = 0; i < cs; i++) ch.push_back(key[nd[i].get()]);
		key[n] = tag + join(ch, "(", ")");
		return true;
	};
	post_order<node_t>(t).search(visit);
	return key[t];
}

// The actual tree, the expected one and the key of each.
inline std::string tree_comparison_text(tref actual, tref expected,
	const std::string& actual_key, const std::string& expected_key)
{
	return "actual:   " + printed_or_null(actual)
		+ "\nexpected: " + printed_or_null(expected)
		+ "\nkey of the actual:   " + actual_key
		+ "\nkey of the expected: " + expected_key;
}

inline match_result matches_tree_mod_and_or(tref result, tref expected) {
	const std::string actual_key = canonicalize_tref(result);
	const std::string expected_key = canonicalize_tref(expected);
	return { actual_key == expected_key,
		tree_comparison_text(result, expected, actual_key, expected_key) };
}

// @p text parsed with @p opts, or null and the reason it gave no tree.
inline std::pair<tref, std::string> parse_expected(const std::string& text,
	tau::get_options opts)
{
	auto r = tau::get(text, opts);
	if (!r.has_value()) return { nullptr, "the expected text does not "
		"parse: " + text + "\n" + report_text_of(r) };
	if (!r.value()) return { nullptr, "the expected text gives no tree: "
		+ text };
	return { r.value(), {} };
}

// Parses expected_bf with the bf grammar (as get_bf_nso_rr's sample
// argument does) and compares under matches_tree_mod_and_or.
inline match_result matches_bf_mod_and_or(tref result,
	const char* expected_bf)
{
	auto [expected, why] = parse_expected(expected_bf, parse_bf());
	if (!expected) return { false, "actual:   " + printed_or_null(result)
		+ "\n" + why };
	return matches_tree_mod_and_or(result, expected);
}

// Parses expected_wff with the wff grammar and compares under
// matches_tree_mod_and_or.
inline match_result matches_wff_mod_and_or(tref result,
	const char* expected_wff)
{
	auto [expected, why] = parse_expected(expected_wff, parse_wff());
	if (!expected) return { false, "actual:   " + printed_or_null(result)
		+ "\n" + why };
	return matches_tree_mod_and_or(result, expected);
}

// Whether result matches one of the expected texts, each parsed with opts,
// under matches_tree_mod_and_or; on a mismatch, every candidate and its key.
inline match_result matches_mod_and_or_any_of(tref result,
	const strings& expected, tau::get_options opts)
{
	const std::string actual_key = canonicalize_tref(result);
	std::string detail = "actual:   " + printed_or_null(result)
		+ "\nkey of the actual: " + actual_key;
	for (const auto& e : expected) {
		auto [candidate, why] = parse_expected(e, opts);
		if (!candidate) { detail += "\n" + why; continue; }
		const std::string key = canonicalize_tref(candidate);
		if (key == actual_key) return { true, tree_comparison_text(
			result, candidate, actual_key, key) };
		detail += "\nexpected: " + e + "\nkey of the expected: " + key;
	}
	return { false, detail };
}

// True if result matches any one of several structurally distinct expected
// shapes, each up to AND/OR commutativity -- for a formula an algorithm may
// legitimately return in more than one equivalent tree shape, only one of
// which the hash order of a given build actually prints.
inline match_result matches_wff_mod_and_or_any_of(tref result,
	const strings& expected_wffs)
{
	return matches_mod_and_or_any_of(result, expected_wffs, parse_wff());
}

// Parses actual_wff (a printed result, e.g. an output stream value) with the
// wff grammar and compares against expected_wff under matches_wff_mod_and_or.
// No match if actual_wff fails to parse.
inline match_result matches_wff_str_mod_and_or(const std::string& actual_wff,
	const char* expected_wff)
{
	auto actual_r = tau::get(actual_wff, parse_wff());
	if (!actual_r.has_value() || !actual_r.value())
		return { false, "the actual value does not parse: " + actual_wff
			+ "\n" + report_text_of(actual_r) };
	return matches_wff_mod_and_or(actual_r.value(), expected_wff);
}

inline match_result normalize_and_check(const char* sample,
	const strings& expected)
{
	auto nso_rr = get_nso_rr(sample);
	if (!nso_rr.has_value())
		return { false, std::string("the sample does not parse: ")
			+ sample };

	auto normalized = normalizer<node_t>(nso_rr.value());
	if (!normalized.has_value())
		return { false, std::string("the normalization of ") + sample
			+ " failed: " + report_text_of(normalized) };
	tref result = normalized.value();
	if (!result)
		return { false, std::string("the normalization of ") + sample
			+ " gave no formula" };

	return matches_to_str_to_any_of(result, expected);
}

inline match_result normalize_and_check(const char* sample,
	const std::string& expected)
{
	return normalize_and_check(sample, strings{ expected });
}

inline match_result matches_bf_mod_and_or_any_of(tref fm,
	const strings& expected)
{
	return matches_mod_and_or_any_of(fm, expected, parse_bf());
}

// values_matches_any_of, but comparing trees modulo AND/OR order rather
// than printed strings. The per-position candidate list is kept: it also
// holds genuinely different results, not just reorderings. The values
// arrive printed, so each is parsed back before comparing.
inline match_result values_match_mod_and_or(const strings& values,
	const std::vector<strings>& expected)
{
	if (values.size() != expected.size())
		return { false, value_count_mismatch(values, expected.size()) };
	for (size_t i = 0; i < values.size(); i++) {
		auto v_r = tau::get(values[i], parse_wff());
		if (!v_r.has_value() || !v_r.value())
			return { false, "value " + std::to_string(i)
				+ " does not parse: " + values[i] + "\n"
				+ report_text_of(v_r) };
		auto m = matches_wff_mod_and_or_any_of(v_r.value(), expected[i]);
		if (!m) return { false, "value " + std::to_string(i) + ":\n"
			+ m.detail };
	}
	return { true, {} };
}

inline match_result normalize_and_check_mod_and_or(const char* sample,
	const char* expected_wff)
{
	auto nso_rr = get_nso_rr(sample);
	if (!nso_rr.has_value())
		return { false, std::string("the sample does not parse: ")
			+ sample };
	auto result = normalizer<node_t>(nso_rr.value());
	if (!result.has_value())
		return { false, std::string("the normalization of ") + sample
			+ " failed: " + report_text_of(result) };
	return matches_wff_mod_and_or(result.value(), expected_wff);
}

// ── portable subprocess, scratch-dir and host-compiler helpers ──────────────
//
// The codegen, blasting and revision suites drive a child process, a scratch
// directory or a host C++ compiler. These wrap the platform differences once,
// so a suite stays free of /tmp, popen and mkdtemp -- none of which MinGW or
// MSVC has.

/// Every directory tau_test_tmp made, removed when the test process exits.
/// Only a tau_test_ name is ever removed.
struct tau_test_tmp_registry {
	std::vector<std::filesystem::path> dirs;
	~tau_test_tmp_registry() {
		std::error_code ec;
		for (const auto& dir : dirs)
			if (dir.filename().string().starts_with("tau_test_"))
				std::filesystem::remove_all(dir, ec);
	}
};

inline tau_test_tmp_registry& tau_test_tmp_dirs() {
	static tau_test_tmp_registry registry;
	return registry;
}

/// A fresh scratch directory under the platform temp directory. The suffix is
/// random, not the pid, so two checkouts sharing a temp directory never
/// collide; a collision retries instead of reusing a live directory.
inline std::filesystem::path tau_test_tmp(const std::string& name) {
	namespace fs = std::filesystem;
	static std::mt19937_64 rng{ std::random_device{}() };
	static unsigned long long counter = 0;
	std::error_code ec;
	fs::path base = fs::temp_directory_path(ec);
	if (ec) base = ".";
	for (int attempt = 0; attempt < 64; ++attempt) {
		const fs::path dir = base / ("tau_test_" + name + "_"
			+ std::to_string(rng()) + "_"
			+ std::to_string(counter++));
		if (fs::create_directory(dir, ec)) {
			tau_test_tmp_dirs().dirs.push_back(dir);
			return dir;
		}
	}
	// Only reachable when the temp directory itself is unusable; every
	// caller then fails on its first write instead of sharing a directory.
	return base / ("tau_test_" + name + "_unavailable");
}

/// The platform's executable suffix, for a path built by hand.
inline const char* tau_test_exe_suffix() {
#ifdef _WIN32
	return ".exe";
#else
	return "";
#endif
}

/// This test binary's own path, baked in by CMake as TAU_TEST_EXE_PATH. A
/// suite that re-executes itself as a worker needs it; empty when the
/// definition is absent, so the suite can fall back to running inline.
inline std::string tau_test_exe_path() {
#ifdef TAU_TEST_EXE_PATH
	return TAU_TEST_EXE_PATH;
#else
	return "";
#endif
}

/// The exit code a std::system() status carries: the raw value on Windows,
/// WEXITSTATUS elsewhere (a signal death maps to the shell's 128+signal).
inline int exit_code_of(int status) {
#if defined(_WIN32) || defined(__EMSCRIPTEN__)
	return status;
#else
	return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
#endif
}

/// Outcome of tau_test_run. `exit_code` is 0 when the child exited 0, else
/// the code its spawn report names: the child's own code, or 128 plus the
/// signal that killed it (POSIX); -1 when the report names none, as for a
/// program that was not found. `err` holds the separately captured stderr,
/// followed by the rendered spawn report when the run failed.
struct tau_test_run_result {
	std::string out;
	std::string err;
	int exit_code = -1;
	bool timed_out = false;
};

/// Run `argv` directly, with `stdin_data` on its stdin, capturing stdout and
/// stderr.
inline tau_test_run_result tau_test_run(const std::vector<std::string>& argv,
	const std::string& stdin_data = "", int timeout_sec = 0)
{
	tau_test_run_result r;
	namespace fs = std::filesystem;
	const fs::path dir = tau_test_tmp("run");
	const fs::path in_path = dir / "stdin";
	const fs::path err_path = dir / "stderr";
	{
		std::ofstream in(in_path, std::ios::binary);
		in.write(stdin_data.data(),
			static_cast<std::streamsize>(stdin_data.size()));
	}
	spawn_options opts;
	opts.stdin_path = in_path.string();
	opts.stderr_path = err_path.string();
	auto res = spawn_capture(argv, timeout_sec,
		[](int c) { return c == 0; }, opts);
	std::error_code ec;
	if (fs::exists(err_path, ec)) {
		std::ifstream err(err_path, std::ios::binary);
		std::ostringstream buf;
		buf << err.rdbuf();
		r.err = buf.str();
	}
#ifdef _WIN32
	r.err.erase(std::remove(r.err.begin(), r.err.end(), '\r'),
		r.err.end());
#endif
	fs::remove_all(dir, ec);
	if (res.has_value()) {
		r.out = std::move(res.value());
		r.exit_code = 0;
		return r;
	}
	// A failed run still produced output: the report carries the captured
	// stdout under label::value. Keeping it is what lets a caller tell two
	// failed runs apart instead of comparing two empty bodies.
	for (const auto& n : res.report().nodes())
		if (auto v = node_attr_text(res.report(), n, label::value)) {
			r.out = *v;
			break;
		}
	if (auto code_v = report_attr_value(res.report(), label::exit_code))
		r.exit_code = static_cast<int>(*code_v);
	std::ostringstream why;
	res.print(why);
	r.err += why.str();
	r.timed_out = report_has_attr(res.report(), label::timeout);
	return r;
}

/// True when `cxx` can be spawned at all. Deliberately not "exits 0": MSVC's
/// cl rejects an unknown flag, and a compiler that runs is what a test needs.
/// Only a not-found report means it is absent.
inline bool tau_test_cxx_available(const std::string& cxx) {
	auto probe = spawn_capture({ cxx, "--version" }, 30,
		[](int) { return true; });
	return probe.has_value()
		|| !report_has_code(probe.report(), code::not_found);
}

/// The host C++ compiler a codegen suite compiles its driver with: the
/// TAU_TEST_CXX override, else the first of g++, clang++ and cl that runs.
inline const std::string& tau_test_cxx() {
	static const std::string cxx = []() -> std::string {
		// a skip decorator can call this before main, where no case can fail
		auto v = test_env("TAU_TEST_CXX");
		v.print_pending();
		if (v.has_value() && v.value() && !v.value()->empty())
			return *v.value();
		for (const char* name : { "g++", "clang++", "cl" })
			if (tau_test_cxx_available(name)) return name;
		return "g++";
	}();
	return cxx;
}

/// True when the compiler's flags have MSVC's shape (/O2, /Fe:), not gcc's.
inline bool tau_test_cxx_is_msvc(const std::string& cxx) {
	std::string base = cxx;
	if (auto sep = base.find_last_of("/\\"); sep != std::string::npos)
		base = base.substr(sep + 1);
	if (base.size() > 4
		&& (base.ends_with(".exe") || base.ends_with(".EXE")))
		base.resize(base.size() - 4);
	return base == "cl";
}

struct tau_test_compile_result { bool ok = false; std::string out; };

/// Compile and link `sources` into the executable `exe` (the caller supplies
/// the platform suffix) with tau_test_cxx(). The flag table covers g++,
/// clang++ and cl; `ndebug` adds the customer build's -DNDEBUG.
inline tau_test_compile_result tau_test_compile(const std::string& exe,
	const std::vector<std::string>& sources, const std::string& include_dir,
	int std_year = 17, bool ndebug = false, bool lto = false)
{
	const std::string& cxx = tau_test_cxx();
	std::vector<std::string> argv{ cxx };
	if (tau_test_cxx_is_msvc(cxx)) {
		argv.push_back("/nologo");
		argv.push_back("/O2");
		if (lto) argv.push_back("/GL");
		// cl has no /std:c++23; c++latest is its C++23 mode.
		argv.push_back(std_year >= 23
			? std::string("/std:c++latest")
			: "/std:c++" + std::to_string(std_year));
		argv.push_back("/EHsc");
		if (ndebug) argv.push_back("/DNDEBUG");
		if (!include_dir.empty()) argv.push_back("/I" + include_dir);
		argv.push_back("/Fe:" + exe);
		// cl writes .obj beside the source unless /Fo names a directory;
		// the executable's own scratch dir keeps the source tree clean.
		std::filesystem::path exe_dir =
			std::filesystem::path(exe).parent_path();
		if (!exe_dir.empty()) {
			std::string fo = exe_dir.string();
			fo += std::filesystem::path::preferred_separator;
			argv.push_back("/Fo" + fo);
		}
	} else {
		argv.push_back(lto ? "-O3" : "-O2");
		if (lto) argv.push_back("-flto");
#ifdef _WIN32
		// clang++ for the MSVC target links LTO objects only with lld.
		if (lto && cxx.find("clang") != std::string::npos)
			argv.push_back("-fuse-ld=lld");
#endif
		argv.push_back("-std=c++" + std::to_string(std_year));
		if (ndebug) argv.push_back("-DNDEBUG");
		if (!include_dir.empty()) argv.push_back("-I" + include_dir);
		argv.push_back("-o");
		argv.push_back(exe);
	}
	for (const auto& s : sources) argv.push_back(s);
	auto run = tau_test_run(argv);
	return { run.exit_code == 0, run.out + run.err };
}

// Probes spawn_capture() itself (the primitive ltlsynt/ltlfilt use) rather
// than checking the platform, so this tracks real subprocess capability
// wherever it changes.
inline bool can_spawn_subprocess() {
	static const bool available = [] {
		// spawn_capture decides the exit code itself, so a successful
		// probe is a value and every failure is an error. Windows has no
		// `true`, so probe a command every install ships.
#ifdef _WIN32
		return spawn_capture({"cmd", "/c", "exit", "0"}).has_value();
#else
		return spawn_capture({"true"}).has_value();
#endif
	}();
	return available;
}

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
// A live assert(false) raises SIGABRT, which doctest's own handler would
// turn into a normal exit; run op() in a fork with the default disposition
// restored, and _exit before any teardown or atexit runs twice. A fork or a
// wait that fails fails the check and names the call.
template<typename F>
inline bool dies_by_sigabrt(F op) {
	pid_t pid = fork();
	if (pid < 0) {
		const std::string why = std::string("fork() failed: ")
			+ std::strerror(errno);
		FAIL_CHECK(why);
		return false;
	}
	if (pid == 0) {
		std::signal(SIGABRT, SIG_DFL);
		op();
		_exit(0);
	}
	int status = 0;
	while (waitpid(pid, &status, 0) < 0) {
		if (errno == EINTR) continue;
		const std::string why = std::string("waitpid() failed: ")
			+ std::strerror(errno);
		FAIL_CHECK(why);
		return false;
	}
	return WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT;
}
#endif

} // namespace idni::tau_lang

// ── per-test GC listener ──────────────────────────────────────────────────────
// Optional per-test GC listener. Keep disabled by default: several test cases
// retain trefs across doctest callbacks, so automatic GC before each TEST_CASE
// can invalidate cached trees. Heavy suites should call do_gc() explicitly at
// safe points instead.
#if !defined(IDNI_TAU_TESTS_GC_LISTENER_REGISTERED) && defined(DOCTEST_LIBRARY_INCLUDED) && defined(TAU_ENABLE_TEST_GC_LISTENER)
#define IDNI_TAU_TESTS_GC_LISTENER_REGISTERED

#include <algorithm>
#include <unordered_set>

struct tau_test_gc_listener : doctest::IReporter {
	using tau_ = idni::tau_lang::tau;
	tau_test_gc_listener(const doctest::ContextOptions&) {}
	void report_query(const doctest::QueryData&) override {}
	void test_run_start() override {}
	void test_run_end(const doctest::TestRunStats&) override {}
	void test_case_start(const doctest::TestCaseData&) override {
		std::unordered_set<tref> keep;
		tau_::gc(keep);
	}
	void test_case_reenter(const doctest::TestCaseData&) override {}
	void test_case_end(const doctest::CurrentTestCaseStats&) override {}
	void test_case_exception(const doctest::TestCaseException&) override {}
	void subcase_start(const doctest::SubcaseSignature&) override {}
	void subcase_end() override {}
	void log_assert(const doctest::AssertData&) override {}
	void log_message(const doctest::MessageData&) override {}
	void test_case_skipped(const doctest::TestCaseData&) override {}
};
REGISTER_LISTENER("tau_gc", 1, tau_test_gc_listener);

#endif // IDNI_TAU_TESTS_GC_LISTENER_REGISTERED

#endif // __IDNI__TAU__TESTS__TEST_HELPERS_H__
