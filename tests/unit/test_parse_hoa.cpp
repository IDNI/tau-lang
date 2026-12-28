// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// parse_hoa: the HOA strategy parser behind every REALIZABLE verdict.
//
// LA-8 / SY-1 / SY-R3 / SY-4: a malformed or truncated strategy (timed-out
// ltlsynt, a stub on PATH, a garbled header) used to parse to the EMPTY
// automaton, which is_ltl_aba_realizable reads as trivially REALIZABLE with
// the ABA oracle skipped. It is now refused via an error on the returned
// result, with no value.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "backends/spot/spot_detail.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>
#include <thread>
#include <utility>

using namespace idni::tau_lang;

// These cases are about the LTL pipeline. The environment can run them on the
// direct fixpoint route instead.
[[maybe_unused]] static const int pipeline_by_default =
	setenv("TAU_LTL_FIXPOINT_ROUTE", "off", 0);

static const char* good_hoa =
	"HOA: v1\n"
	"States: 2\n"
	"Start: 0\n"
	"AP: 2 \"p0\" \"p1\"\n"
	"acc-name: all\n"
	"Acceptance: 0 t\n"
	"--BODY--\n"
	"State: 0\n"
	"[0&1] 1\n"
	"[!0] 0\n"
	"State: 1 {0}\n"
	"[t] 1\n"
	"--END--\n";

TEST_SUITE("parse_hoa") {

	TEST_CASE("[HOA-01] a well-formed strategy parses") {
		auto r = parse_hoa(good_hoa);
		REQUIRE(r.has_value());
		hoa_automaton aut = r.value();
		CHECK(aut.num_states == 2);
		CHECK(aut.initial_state == 0);
		REQUIRE(aut.aps.size() == 2);
		CHECK(aut.aps[0] == "p0");
		CHECK(aut.aps[1] == "p1");
		REQUIRE(aut.edges.size() == 2);
		CHECK(aut.edges[0].size() == 2);
		CHECK(aut.edges[0][0].guard_label == "0&1");
		CHECK(aut.edges[0][0].dst == 1);
		CHECK(aut.edges[1].size() == 1);
		// state 1 carries the acceptance mark: its incoming edges inherit it
		CHECK(aut.edges[0][0].accepting);
		CHECK(aut.state_accepting[1]);
	}

	TEST_CASE("[HOA-02] text after --END-- is refused, not spliced in (SY-4)") {
		std::string two = std::string(good_hoa)
			+ "HOA: v1\nStates: 7\n--BODY--\nState: 0\n[t] 0\n--END--\n";
		CHECK(parse_hoa(two).has_error());
		// blank text after it is no text
		auto blank = parse_hoa(std::string(good_hoa) + "\n \t\r\n");
		REQUIRE(blank.has_value());
		CHECK(blank.value().num_states == 2);
	}

	TEST_CASE("[HOA-03] garbage state count is refused") {
		auto r = parse_hoa("HOA: v1\nStates: garbage\n--BODY--\n--END--\n");
		CHECK(r.has_error());
		CHECK(!r.has_value());
	}

	TEST_CASE("[HOA-04] negative and zero state counts are refused") {
		auto r1 = parse_hoa("HOA: v1\nStates: -2\n--BODY--\n--END--\n");
		CHECK(r1.has_error());
		CHECK(!r1.has_value());
		auto r2 = parse_hoa("HOA: v1\nStates: 0\n--BODY--\n--END--\n");
		CHECK(r2.has_error());
		CHECK(!r2.has_value());
	}

	TEST_CASE("[HOA-05] an absurd state count is refused instead of resized (SY-R3)") {
		auto r1 = parse_hoa("HOA: v1\nStates: 99999999999\n--BODY--\n--END--\n");
		CHECK(r1.has_error());
		CHECK(!r1.has_value());
		auto r2 = parse_hoa("HOA: v1\nStates: 2000000000\n--BODY--\n--END--\n");
		CHECK(r2.has_error());
		CHECK(!r2.has_value());
		// a strategy tau cannot read is an internal error, not UNKNOWN
		CHECK(report_has_code(r1.report(), code::internal_error));
		CHECK(report_has_code(r2.report(), code::internal_error));
	}

	TEST_CASE("[HOA-16] no state count decides what is read") {
		auto r = parse_hoa(good_hoa);
		REQUIRE(r.has_value());
		CHECK(r.value().num_states == 2);
	}

	TEST_CASE("[HOA-06] no States: header is refused") {
		auto r1 = parse_hoa(
			"HOA: v1\nStart: 0\n--BODY--\nState: 0\n[t] 0\n--END--\n");
		CHECK(r1.has_error());
		CHECK(!r1.has_value());
		auto r2 = parse_hoa("");
		CHECK(r2.has_error());
		CHECK(!r2.has_value());
		auto r3 = parse_hoa("this is not a verdict\n");
		CHECK(r3.has_error());
		CHECK(!r3.has_value());
	}

	TEST_CASE("[HOA-07] header without --BODY-- (truncated) is refused") {
		auto r = parse_hoa("HOA: v1\nStates: 1\nStart: 0\n");
		CHECK(r.has_error());
		CHECK(!r.has_value());
	}

	TEST_CASE("[HOA-08] out-of-range states and edges are refused (LT-10)") {
		// An edge to a state outside the table is a fault of the tool,
		// not a reason to drop the edge silently.
		CHECK(parse_hoa(
			"HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"p0\"\n--BODY--\n"
			"State: 0\n[0] 5\n--END--\n").has_error());
		CHECK(parse_hoa(
			"HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"p0\"\n--BODY--\n"
			"State: 3\n[t] 0\n--END--\n").has_error());
	}

	TEST_CASE("[HOA-09] a 1-state strategy with no edge is not executable (LA-R6)") {
		// parse_hoa accepts it (it is a well-formed header + body); the
		// encoder must refuse to execute it as `always T`.
		auto r = parse_hoa(
			"HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"p0\"\n--BODY--\nState: 0\n--END--\n");
		REQUIRE(r.has_value());
		hoa_automaton aut = r.value();
		CHECK(aut.num_states == 1);
		CHECK(aut.edges[0].empty());
	}

	TEST_CASE("[HOA-10] a guard keeps its text, blanks and parentheses included") {
		auto r = parse_hoa(
			"HOA: v1\nStates: 1\nStart: 0\nAP: 3 \"p0\" p1 \"p 2\"\n"
			"--BODY--\nState: 0 {0}\n[ (0 | !1) & 2 ]0 {1}\n[]0\n--END--\n");
		REQUIRE(r.has_value());
		hoa_automaton aut = r.value();
		REQUIRE(aut.aps.size() == 3);
		CHECK(aut.aps[1] == "p1");
		CHECK(aut.aps[2] == "p 2");
		REQUIRE(aut.edges[0].size() == 2);
		CHECK(aut.edges[0][0].guard_label == " (0 | !1) & 2 ");
		CHECK(aut.edges[0][0].accepting);
		CHECK(aut.edges[0][1].guard_label == "");
	}

	// The header may hold items the reader does not take; in the body every
	// line is a state or an edge, so a line that is neither is refused.
	TEST_CASE("[HOA-11] unknown header lines are skipped, unknown body lines, malformed edges and markers refused") {
		// an unknown header line and an empty one
		CHECK(parse_hoa("HOA: v1\nStates: 1\nStart: 0\nname: \"x\"\n\n--BODY--\n"
			"State: 0\n[t] 0\n--END--\n").has_value());
		auto bad = [](const char* body) {
			return parse_hoa(std::string("HOA: v1\nStates: 1\nStart: 0\n"
				"--BODY--\nState: 0\n") + body + "--END--\n").has_error();
		};
		CHECK(bad("weird\n[t] 0\n"));
		// a blank label is `t`, like an empty one
		CHECK_FALSE(bad("[ ] 0\n"));
		CHECK_FALSE(bad("[!t] 0\n"));
		// no `AP:` header: an AP index names no proposition
		CHECK(bad("[!(0)] 0\n"));
		CHECK(bad("[0 &] 0\n"));
		CHECK(bad("[t] x\n"));
		CHECK(bad("--BODY--\n"));
		CHECK(bad("-x\n"));
		CHECK(parse_hoa("HOA: v1\n-x\nStates: 1\n--BODY--\n--END--\n")
			.has_error());
		// every line ends with '\n', up to --END--
		CHECK(parse_hoa("HOA: v1\nStates: 1\n--BODY--\nState: 0")
			.has_error());
		CHECK(parse_hoa("HOA: v1\nStates: 1\nStart: 0\n--BODY--\n--END--")
			.has_error());
		// an AP count above the names listed, a start outside the states
		CHECK(parse_hoa("HOA: v1\nStates: 1\nStart: 0\nAP: 2 \"p0\"\n--BODY--\n"
			"State: 0\n--END--\n").has_error());
		CHECK(parse_hoa("HOA: v1\nStates: 1\nStart: 1\n--BODY--\n"
			"State: 0\n--END--\n").has_error());
	}

	TEST_CASE("[HOA-18] a text with no Start: header is refused, not started at state 0") {
		const std::string body = "--BODY--\nState: 0\n[t] 1\nState: 1\n[t] 1\n--END--\n";
		const std::string head = "HOA: v1\nStates: 2\nAP: 0\nAcceptance: 0 t\n";
		// the lost `Start:` line: no initial state is named
		auto lost = parse_hoa(head + body);
		REQUIRE(lost.has_error());
		auto scanned = hoa_scan::scan(head + body, "the HOA strategy");
		REQUIRE(scanned.has_error());
		std::string said;
		for (size_t i = 0; i < scanned.report().nodes().size(); ++i)
			said += scanned.report().format_message(i) + "\n";
		CHECK(said.find("`Start:`") != std::string::npos);
		// the control: the same text with its `Start: 1` is read from 1
		auto kept = parse_hoa("HOA: v1\nStates: 2\nStart: 1\nAP: 0\n"
			"Acceptance: 0 t\n" + body);
		REQUIRE(kept.has_value());
		CHECK(kept.value().initial_state == 1);
	}

	// A strategy of a few thousand states runs to megabytes, and the reader
	// is linear in it. The case compares the time per byte of such a text
	// with that of a text an eighth as long: a linear reader takes about
	// the same for both, a quadratic one eight times as long for the long
	// text. A bound in seconds on the long text alone depended on the
	// build (Debug, an emulator) and on the load of the machine (ctest -j),
	// and failed now and then; a load slows both texts alike. Each time is
	// the least of five reads, so that a pause of the process counts in
	// neither. The memo of parse_hoa, which keeps the text it read last, is
	// reset before each timed read, outside the timed window, so that it
	// answers no read and its release is not timed.
	TEST_CASE("[HOA-12] a strategy of megabytes is read in linear time") {
		std::string guard = "0";
		for (size_t i = 1; i < 60; ++i)
			guard += (i % 2 ? " & !" : " | ") + std::to_string(i % 12);
		auto strategy = [&guard](size_t states) {
			std::string hoa = "HOA: v1\nStates: " + std::to_string(states)
				+ "\nStart: 0\nAP: 12";
			for (size_t i = 0; i < 12; ++i)
				hoa += " \"p" + std::to_string(i) + "\"";
			hoa += "\n--BODY--\n";
			for (size_t s = 0; s < states; ++s) {
				hoa += "State: " + std::to_string(s) + "\n";
				for (size_t e = 0; e < 3; ++e)
					hoa += "[" + guard + "] "
						+ std::to_string((s + e) % states) + "\n";
			}
			hoa += "--END--\n";
			return hoa;
		};
		const size_t states = 3000;
		const std::string long_text = strategy(states);
		const std::string short_text = strategy(states / 8);
		REQUIRE(long_text.size() > 2'000'000);
		auto r = parse_hoa(long_text);
		REQUIRE(r.has_value());
		CHECK(r.value().num_states == states);
		CHECK(r.value().edges[states - 1].size() == 3);
		// the seconds per byte one read of @p hoa takes
		auto per_byte = [](const std::string& hoa) {
			last_hoa_parse.reset();
			const auto t0 = std::chrono::steady_clock::now();
			const bool ok = parse_hoa(hoa).has_value();
			const std::chrono::duration<double> took =
				std::chrono::steady_clock::now() - t0;
			CHECK(ok);
			return took.count() / static_cast<double>(hoa.size());
		};
		double long_time = std::numeric_limits<double>::infinity();
		double short_time = long_time;
		for (int i = 0; i < 5; ++i)
			short_time = std::min(short_time, per_byte(short_text));
		for (int i = 0; i < 5; ++i)
			long_time = std::min(long_time, per_byte(long_text));
		INFO("seconds per byte: " << long_time << " for "
			<< long_text.size() << " bytes, " << short_time << " for "
			<< short_text.size() << " bytes");
		CHECK(long_time < 4 * short_time);
	}

	TEST_CASE("[HOA-13] a line a reader takes must be well formed, an unknown one printable") {
		const std::string head = "HOA: v1\nStates: 1\nStart: 0\n";
		// an unterminated AP name and an AP count that is no number
		CHECK(parse_hoa(head + "AP: 1 \"p0\n--BODY--\nState: 0\n[t] 0\n--END--\n").has_error());
		CHECK(parse_hoa(head + "AP: x\n--BODY--\nState: 0\n[t] 0\n--END--\n").has_error());
		// a start that is no number
		CHECK(parse_hoa("HOA: v1\nStates: 1\nStart: x\n--BODY--\n--END--\n").has_error());
		// a state line with an unclosed mark, a trailing word or a
		// negative number, and an edge before any state
		for (const char* st : { "State: 0 {0\n", "State: 0 x\n", "State: -1\n",
			"State: 0 {x}\n" })
		{
			CAPTURE(st);
			CHECK(parse_hoa(head + "--BODY--\n" + st + "[t] 0\n--END--\n").has_error());
		}
		CHECK(parse_hoa(head + "--BODY--\n[t] 0\nState: 0\n--END--\n").has_error());
		// a header line with a control byte, and one after --END--
		CHECK(parse_hoa(head + "name: \x01\n--BODY--\nState: 0\n--END--\n").has_error());
		CHECK(parse_hoa(std::string(good_hoa) + "\x01\n").has_error());
	}

	// Malformed tool output is an error that names the problem; the old
	// reader took the first of these and ignored the rest.
	TEST_CASE("[HOA-17] a strategy with a missing --END--, a repeated Start: or extra AP names is refused") {
		const std::string body = "--BODY--\nState: 0\n[0] 0\n";
		auto parse = [&](const std::string& head, const std::string& tail) {
			return parse_hoa("HOA: v1\nStates: 1\n" + head + body + tail);
		};
		auto refused = [&](const std::string& head, const std::string& tail,
			const char* named)
		{
			CAPTURE(head);
			CAPTURE(tail);
			auto r = parse(head, tail);
			REQUIRE(r.has_error());
			// the scanner's message names the problem
			auto scanned = hoa_scan::scan("HOA: v1\nStates: 1\n" + head
				+ body + tail, "the HOA strategy");
			REQUIRE(scanned.has_error());
			std::string said;
			for (size_t i = 0; i < scanned.report().nodes().size(); ++i)
				said += scanned.report().format_message(i) + "\n";
			CHECK(said.find(named) != std::string::npos);
		};
		// the control: one Start:, as many names as the count, an --END--
		auto ok = parse("Start: 0\nAP: 1 \"p0\"\n", "--END--\n");
		REQUIRE(ok.has_value());
		CHECK(ok.value().aps.size() == 1);
		CHECK(ok.value().initial_state == 0);
		// no --END--: the output was cut short
		refused("Start: 0\nAP: 1 \"p0\"\n", "", "not a HOA automaton");
		// text after --END--
		refused("Start: 0\nAP: 1 \"p0\"\n", "--END--\nnote\n",
			"text after `--END--`");
		// a second Start: line, equal or not
		refused("Start: 0\nStart: 0\nAP: 1 \"p0\"\n", "--END--\n",
			"`Start:`");
		// more names than the count
		refused("Start: 0\nAP: 1 \"p0\" \"p1\"\n", "--END--\n",
			"AP count");
		refused("Start: 0\nAP: 0 p0\n", "--END--\n", "AP count");
	}

	// A repeated States: or AP: header used to let the last one win, so
	// the edge labels were silently re-bound to other propositions.
	TEST_CASE("[HOA-17b] a repeated States: or AP: header is refused") {
		const std::string tail = "--BODY--\nState: 0\n[0] 0\n--END--\n";
		auto said = [&](const std::string& text) {
			auto scanned = hoa_scan::scan(text, "the HOA strategy");
			REQUIRE(scanned.has_error());
			std::string out;
			for (size_t i = 0; i < scanned.report().nodes().size(); ++i)
				out += scanned.report().format_message(i) + "\n";
			return out;
		};
		// the control: one States:, one AP:
		auto ok = parse_hoa("HOA: v1\nStates: 1\nStart: 0\nAP: 2 \"a\" \"b\"\n"
			+ tail);
		REQUIRE(ok.has_value());
		CHECK(ok.value().aps[0] == "a");
		const std::string two_ap = "HOA: v1\nStates: 1\nStart: 0\n"
			"AP: 2 \"a\" \"b\"\nAP: 2 \"b\" \"a\"\n" + tail;
		CHECK(parse_hoa(two_ap).has_error());
		CHECK(said(two_ap).find("`AP:`") != std::string::npos);
		const std::string two_states = "HOA: v1\nStates: 2\nStates: 1\n"
			"Start: 0\nAP: 1 \"a\"\n" + tail;
		CHECK(parse_hoa(two_states).has_error());
		CHECK(said(two_states).find("`States:`") != std::string::npos);
	}

	TEST_CASE("[HOA-15] CRLF line ends are read, and a wrapped header line is joined") {
		auto crlf = parse_hoa("HOA: v1\r\nStates: 1\r\nStart: 0\r\nAP: 1 \"p0\"\r\n"
			"--BODY--\r\nState: 0 {0}\r\n[0] 0\r\n--END--\r\n");
		REQUIRE(crlf.has_value());
		REQUIRE(crlf.value().edges[0].size() == 1u);
		CHECK(crlf.value().edges[0][0].guard_label == "0");
		CHECK(crlf.value().state_accepting[0]);
		auto wrapped = parse_hoa("HOA: v1\nStates: 1\nStart: 0\nAP: 2 \"p0\"\n"
			"   \"p 1\"\n--BODY--\nState: 0\n[0&1] 0\n--END--\n");
		REQUIRE(wrapped.has_value());
		REQUIRE(wrapped.value().aps.size() == 2u);
		CHECK(wrapped.value().aps[1] == "p 1");
		// an indented line that starts with a header item name is an item
		// of its own, not more of the item before it
		auto indented = parse_hoa("HOA: v1\r\nStates: 1\r\nStart: 0\r\n"
			"AP: 2 \"i\"\r\n \"o\"\r\n Acceptance: 0 t\r\n--BODY--\r\n"
			"State: 0\r\n[0&1] 0\r\n[!0&!1] 0\r\n--END--\r\n");
		REQUIRE(indented.has_value());
		REQUIRE(indented.value().aps.size() == 2u);
		CHECK(indented.value().aps[0] == "i");
		CHECK(indented.value().aps[1] == "o");
	}

	TEST_CASE("[HOA-14] a malformed edge is refused, a mark may hold a tab") {
		auto edge = [](const char* e) {
			return parse_hoa(std::string("HOA: v1\nStates: 1\nStart: 0\n"
				"--BODY--\nState: 0\n") + e + "--END--\n");
		};
		CHECK(edge("[t] 0 {0\n").has_error());
		CHECK(edge("[t] 0 x\n").has_error());
		CHECK(edge("[(0 | 1] 0\n").has_error());
		CHECK(edge("[t] 99999999999999999999\n").has_error());
		auto tab = edge("[t] 0 {0\t1}\n");
		REQUIRE(tab.has_value());
		REQUIRE(tab.value().edges[0].size() == 1u);
		CHECK(tab.value().edges[0][0].accepting);
	}

	// An edge line without a label of its own takes it from the order of
	// the letters (implicit labels, `autfilt -Hi`) or from its state (state
	// labels). The reader reads neither, so it refuses the text rather than
	// lose the transitions.
	TEST_CASE("[HOA-16] an edge without a label of its own is refused") {
		// `autfilt -C -Hi` of the automaton of G(a -> X b)
		CHECK(parse_hoa("HOA: v1\nStates: 3\nStart: 0\nAP: 2 \"a\" \"b\"\n"
			"acc-name: Buchi\nAcceptance: 1 Inf(0)\nproperties: "
			"implicit-labels state-acc complete deterministic weak\n"
			"--BODY--\nState: 0 {0}\n0 1 0 1\nState: 1 {0}\n2 2 0 1\n"
			"State: 2\n2 2 2 2\n--END--\n").has_error());
		CHECK(parse_hoa("HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"a\"\n"
			"--BODY--\nState: 0\n0\n--END--\n").has_error());
		// a blank line, or one of blanks, is no edge
		auto blank = parse_hoa("HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"a\"\n"
			"--BODY--\nState: 0\n\n[0] 0\n \t\n[!0] 0\n--END--\n");
		REQUIRE(blank.has_value());
		CHECK(blank.value().edges[0].size() == 2u);
	}
}

// ── ltlsynt --verify: the note after a verified strategy ───────────────────

TEST_SUITE("ltlsynt verification note") {

	TEST_CASE("[VERIFY-01] the last line that is exactly the note is cut with what follows") {
		std::string hoa = "HOA: v1\n--END--\n/*Strategy was verified*/\n";
		REQUIRE(cut_at_note(hoa, "/*Strategy was verified*/"));
		CHECK(hoa == "HOA: v1\n--END--\n");
		std::string aag = "aag 1 1 0 1 0\n2\n2\nc\nCircuit was verified\r\n";
		REQUIRE(cut_at_note(aag, "Circuit was verified"));
		CHECK(aag == "aag 1 1 0 1 0\n2\n2\nc\n");
		// the note inside a line, or no note, is not a verification
		std::string inside = "name: \"Circuit was verified\"\n";
		CHECK_FALSE(cut_at_note(inside, "Circuit was verified"));
		CHECK(inside == "name: \"Circuit was verified\"\n");
		std::string none = "HOA: v1\n--END--\n";
		CHECK_FALSE(cut_at_note(none, "/*Strategy was verified*/"));
	}

	// a first line that only starts with a verdict word is a diagnostic,
	// and decides nothing
	TEST_CASE("[VERIFY-03] the verdict is the whole first line") {
		CHECK_FALSE(parse_verdict_line("UNREALIZABLE?\n").has_value());
		CHECK_FALSE(parse_verdict_line("REALIZABLE strategy unavailable\n")
			.has_value());
		CHECK_FALSE(parse_verdict_line("REALIZABLEX").has_value());
		CHECK_FALSE(parse_verdict_line(" REALIZABLE\n").has_value());
		CHECK_FALSE(parse_verdict_line("").has_value());
		auto negative = parse_verdict_line("UNREALIZABLE\r\n");
		REQUIRE(negative.has_value());
		CHECK_FALSE(negative->realizable);
		CHECK(negative->body.empty());
		auto bare = parse_verdict_line("UNREALIZABLE");
		REQUIRE(bare.has_value());
		CHECK_FALSE(bare->realizable);
		auto positive = parse_verdict_line("REALIZABLE\nHOA: v1\n");
		REQUIRE(positive.has_value());
		CHECK(positive->realizable);
		CHECK(positive->body == "HOA: v1\n");
	}

	TEST_CASE("[VERIFY-02] a verified strategy and circuit come without the note" * doctest::skip(!ltlsynt_available())) {
		synthesis_options opts;
		opts.verify = true;
		auto m = synthesize("G(i <-> X o)", {"i"}, {"o"}, 60, opts);
		REQUIRE(m.has_value());
		REQUIRE(m.value().realizable);
		CHECK(m.value().hoa.find("verified") == std::string::npos);
		CHECK(parse_hoa(m.value().hoa).has_value());
		opts.aiger = true;
		auto c = synthesize("G(i <-> X o)", {"i"}, {"o"}, 60, opts);
		REQUIRE(c.has_value());
		REQUIRE(c.value().realizable);
		CHECK(c.value().hoa.rfind("aag ", 0) == 0);
		CHECK(c.value().hoa.find("verified") == std::string::npos);
	}
}

// ── the AIGER circuit of ltlsynt: the outputs a controller keeps ───────────

TEST_SUITE("ltlsynt AIGER circuit") {

	// One input, which the one output repeats.
	const std::string head = "aag 1 1 0 1 0\n2\n2\ni0 i\n";

	TEST_CASE("a malformed output symbol is an error, not an exception") {
		for (const std::string symbol : { "ox o\n", "o o\n", "o0\n",
			"o99999999999999999999999 o\n", "o-1 o\n", "o5 o\n" })
		{
			CAPTURE(symbol);
			std::optional<result<std::string>> r;
			CHECK_NOTHROW(r.emplace(aiger_detail::keep_outputs(
				head + symbol, { "o" })));
			REQUIRE(r.has_value());
			CHECK_FALSE(r->has_value());
		}
	}

	// The comment section starts at the line `c`: what follows it names no
	// input, latch or output.
	TEST_CASE("a comment line is no symbol") {
		const std::string aag = head + "o0 o\nc\no0 x\ni0 y\n";
		auto r = aiger_detail::keep_outputs(aag, { "o" });
		REQUIRE(r.has_value());
		CHECK(r.value() == aag);
	}

	// A controller has one value for each of its outputs.
	TEST_CASE("an output without a value, or with two, is an error") {
		CHECK_FALSE(aiger_detail::keep_outputs(head + "o0 o\n",
			{ "o", "p" }).has_value());
		CHECK_FALSE(aiger_detail::keep_outputs(
			"aag 1 1 0 2 0\n2\n2\n3\ni0 i\no0 o\no1 o\n", { "o" })
				.has_value());
		CHECK(aiger_detail::keep_outputs(head + "o0 o\n", { "o" })
			.has_value());
	}

	TEST_CASE("a header count larger than the text is a truncated circuit") {
		std::optional<result<std::string>> r;
		CHECK_NOTHROW(r.emplace(aiger_detail::keep_outputs(
			"aag 1 1 0 18446744073709551615 0\n2\n", { "o" })));
		REQUIRE(r.has_value());
		CHECK_FALSE(r->has_value());
	}
}

// ── a strategy is checked against its formula ──────────────────────────────

TEST_SUITE("ltlsynt strategy check") {

	using v = std::vector<std::string>;

	TEST_CASE("[CHECK-01] the formulas a strategy must not satisfy") {
		auto of = [](const std::string& lbt) {
			return violation_formulas(lbt_tokens(lbt));
		};
		// a conjunction gives one formula per conjunct, in order
		CHECK(of("& \"a\" & \"b\" p0")
			== v{ "! \"a\"", "! \"b\"", "! p0" });
		// a G over a conjunction gives a G per conjunct
		CHECK(of("G & \"a\" G \"b\"\n")
			== v{ "! G \"a\"", "! G G \"b\"" });
		// the assumptions of the leading implications stay
		CHECK(of("i \"x\" i \"y\" & \"a\" \"b\"")
			== v{ "& \"x\" & \"y\" ! \"a\"",
				"& \"x\" & \"y\" ! \"b\"" });
		// any other formula is one conjunct, an equal conjunct once
		CHECK(of("| F G \"a b\" t") == v{ "! | F G \"a b\" t" });
		CHECK(of("& \"a\" \"a\"") == v{ "! \"a\"" });
		// no formula, two formulas, or an unknown token
		CHECK_FALSE(of(""));
		CHECK_FALSE(of("& \"a\""));
		CHECK_FALSE(of("\"a\" \"b\""));
		CHECK_FALSE(of("0 "));
		CHECK_FALSE(of("\""));
	}

	TEST_CASE("[CHECK-02] the construction of the call goes first, then the others") {
		CHECK(strategy_constructions("")
			== v{ "", "acd", "ps", "ds", "sd", "lar.old" });
		CHECK(strategy_constructions("lar")
			== v{ "lar", "acd", "ps", "ds", "sd", "lar.old" });
		CHECK(strategy_constructions("acd")
			== v{ "acd", "ps", "ds", "sd", "lar.old", "lar" });
		CHECK(strategy_constructions("lar.old")
			== v{ "lar.old", "acd", "ps", "ds", "sd", "lar" });
	}

	TEST_CASE("[CHECK-03] a strategy that violates its formula is told apart" * doctest::skip(!ltlsynt_available())) {
		const std::string any = "HOA: v1\nStates: 1\nStart: 0\n"
			"AP: 1 \"a\"\nacc-name: all\nAcceptance: 0 t\n"
			"--BODY--\nState: 0\n[t] 0\n--END--\n";
		const std::string always = "HOA: v1\nStates: 1\nStart: 0\n"
			"AP: 1 \"a\"\nacc-name: all\nAcceptance: 0 t\n"
			"--BODY--\nState: 0\n[0] 0\n--END--\n";
		auto holds = [](const std::string& f, const std::string& hoa) {
			auto r = strategy_satisfies(f, hoa, 60);
			REQUIRE(r.has_value());
			return r.value();
		};
		CHECK(holds("G a", always));
		CHECK_FALSE(holds("G a", any));
		CHECK(holds("G (a | !a)", any));
		CHECK(holds("GF a & FG a & G a", always));
		CHECK_FALSE(holds("G a & FG !a", always));
		CHECK(holds("G a -> G a", any));
		CHECK_FALSE(strategy_satisfies("G a", "not an automaton", 60)
			.has_value());
	}

	TEST_CASE("[CHECK-05] a strategy without an answer to an input is told apart" * doctest::skip(!ltlsynt_available())) {
		// G(i <-> o): one state whose only transition is !i & !o. Every
		// run it has satisfies the formula, and it has none for i.
		const std::string partial = "HOA: v1\nStates: 1\nStart: 0\n"
			"AP: 2 \"i\" \"o\"\nacc-name: all\nAcceptance: 0 t\n"
			"--BODY--\nState: 0\n[!0&!1] 0\n--END--\n";
		const std::string whole = "HOA: v1\nStates: 1\nStart: 0\n"
			"AP: 2 \"i\" \"o\"\nacc-name: all\nAcceptance: 0 t\n"
			"--BODY--\nState: 0\n[!0&!1] 0\n[0&1] 0\n--END--\n";
		auto satisfies = strategy_satisfies("G (i <-> o)", partial, 60);
		REQUIRE(satisfies.has_value());
		CHECK(satisfies.value());
		auto answers = strategy_answers_every_input(partial, { "o" }, 60);
		REQUIRE(answers.has_value());
		CHECK_FALSE(answers.value());
		auto both = strategy_answers_every_input(whole, { "o" }, 60);
		REQUIRE(both.has_value());
		CHECK(both.value());
		// an unreachable state does not count
		const std::string unreachable = "HOA: v1\nStates: 2\nStart: 0\n"
			"AP: 2 \"i\" \"o\"\nacc-name: all\nAcceptance: 0 t\n"
			"--BODY--\nState: 0\n[!0&!1] 0\n[0&1] 0\nState: 1\n"
			"[!0&!1] 1\n--END--\n";
		auto reach = strategy_answers_every_input(unreachable, { "o" }, 60);
		REQUIRE(reach.has_value());
		CHECK(reach.value());
	}

	// tau runs a strategy as its graph: parse_hoa reads no `Acceptance:`
	// line and the executed formula follows every edge. The machine
	// `forced` has one state over the input p0 and the output p1: p0 with
	// !p1, or !p0 with p1 on a marked edge, under `Inf(0)`. Spot accepts
	// only its runs that take the marked edge again and again, which all
	// satisfy G(p0 | p1) & F p1; with p0 held true the only transition
	// there is never gives p1. `harmless` has the same condition, which
	// rejects its runs with p0 for ever too, and every run of its graph
	// satisfies the formula.
	TEST_CASE("[CHECK-06] a run the acceptance condition rejects is still a run" * doctest::skip(!ltlsynt_available())) {
		const std::string head = "HOA: v1\nStates: 1\nStart: 0\n"
			"AP: 2 \"p0\" \"p1\"\nacc-name: Buchi\n"
			"Acceptance: 1 Inf(0)\n--BODY--\nState: 0\n";
		const std::string forced = head
			+ "[0&!1] 0\n[!0&1] 0 {0}\n--END--\n";
		const std::string harmless = head
			+ "[0&1] 0\n[!0&1] 0 {0}\n--END--\n";
		const std::string f = "(G((p0 | p1))) & (F(p1))";
		// the reader takes both edges of either machine
		auto read = parse_hoa(forced);
		REQUIRE(read.has_value());
		CHECK(read.value().edges[0].size() == 2);
		for (const auto& hoa : { forced, harmless }) {
			auto answers = strategy_answers_every_input(hoa, { "p1" }, 60);
			REQUIRE(answers.has_value());
			CHECK(answers.value());
		}
		auto bad = strategy_satisfies(f, forced, 60);
		REQUIRE(bad.has_value());
		CHECK_FALSE(bad.value());
		auto good = strategy_satisfies(f, harmless, 60);
		REQUIRE(good.has_value());
		CHECK(good.value());
		// a state-based mark is no different
		const std::string state_marks = "HOA: v1\nStates: 2\nStart: 0\n"
			"AP: 2 \"p0\" \"p1\"\nacc-name: Buchi\n"
			"Acceptance: 1 Inf(0)\n--BODY--\nState: 0\n[0&!1] 0\n"
			"[!0&1] 1\nState: 1 {0}\n[1] 1\n--END--\n";
		auto marks = strategy_satisfies(f, state_marks, 60);
		REQUIRE(marks.has_value());
		CHECK_FALSE(marks.value());
	}

	// The check reads the graph Tau runs: the transitions hoa_scan::scan
	// keeps, which parse_hoa gives the interpreter. Spot reads some valid
	// HOA differently.
	TEST_CASE("the check uses the transitions the Tau scanner kept" * doctest::skip(!ltlsynt_available())) {
		const std::string head = "HOA: v1\nStates: 1\nStart: 0\n"
			"AP: 1 \"p0\"\nAcceptance: 0 t\n--BODY--\nState: 0\n";
		// A body line that is no state and no edge with a label is refused
		// by the Tau scanner (hoa_scan), so the check of such a text gives
		// no verdict, where Spot would read a graph Tau does not run.
		SUBCASE("an edge between comment delimiters") {
			// Spot skips the comment; Tau refuses its lines
			const auto commented = head + "[0] 0\n/*\n[!0] 0\n*/\n--END--\n";
			CHECK(parse_hoa(commented).has_error());
			CHECK(strategy_satisfies("G p0", commented, 60).has_error());
		}
		SUBCASE("an indented edge") {
			// an edge for Spot, a refused body line for Tau
			const auto indent = head + "[0] 0\n [!0] 0\n--END--\n";
			CHECK(parse_hoa(indent).has_error());
			CHECK(strategy_answers_every_input(indent, {}, 60).has_error());
		}
		SUBCASE("an empty guard") {
			// true for Tau, a malformed label for Spot
			const auto empty_guard = head + "[ ] 0\n--END--\n";
			auto unconstrained = strategy_satisfies("G p0", empty_guard, 60);
			REQUIRE(unconstrained.has_value());
			CHECK_FALSE(unconstrained.value());
		}
	}

	TEST_CASE("projection preserves the graph when the output list is absent or wrapped" * doctest::skip(!ltlsynt_available())) {
		const std::string head = "HOA: v1\r\nStates: 1\r\nStart: 0\r\n";
		SUBCASE("an indented header after a wrapped AP item") {
			// the renaming took ` Acceptance: 0 t` into the AP item and
			// dropped it, and Spot refused the text
			const auto wrapped = head + "AP: 2 \"i\"\r\n \"o\"\r\n Acceptance: 0 t\r\n"
				"--BODY--\r\nState: 0\r\n[0&1] 0\r\n[!0&!1] 0\r\n--END--\r\n";
			auto ok = strategy_answers_every_input(wrapped, { "o" }, 60);
			REQUIRE(ok.has_value());
			CHECK(ok.value());
		}
		SUBCASE("no AP item and an output name longer than an argument") {
			// every requested output was projected, in one argument
			// above MAX_ARG_STRLEN on Linux
			const auto no_aps = head + "Acceptance: 0 t\n--BODY--\nState: 0\n[t] 0\n--END--\n";
			auto absent = strategy_answers_every_input(no_aps, { std::string(160000, 'o') }, 60);
			REQUIRE(absent.has_value());
			CHECK(absent.value());
		}
		SUBCASE("duplicate AP names") {
			// Renaming must never turn two references to the same
			// proposition into independent variables. Duplicate
			// declarations are invalid HOA.
			const auto duplicate = head + "AP: 2 \"o\" \"o\"\nAcceptance: 0 t\n"
				"--BODY--\nState: 0\n[0&!1] 0\n--END--\n";
			auto duplicated = strategy_answers_every_input(duplicate, { "o" }, 60);
			CHECK_FALSE(duplicated.has_value());
		}
	}

	// For this formula the default construction of Spot 2.16 answers
	// REALIZABLE with a strategy that keeps b false and leaves a and c
	// free, whose run !a !b !c for ever violates it; Spot 2.16.3 gives a
	// strategy that satisfies it. Which construction gives the strategy
	// depends on the Spot version, so the case asserts what Tau guarantees:
	// the strategy synthesize returns under the check satisfies the formula.
	TEST_CASE("[CHECK-04] a formula whose default strategy is wrong" * doctest::skip(!ltlsynt_available())) {
		const std::string f = "((F G b | (G F c & F G !a)) | "
			"G(F a & F !c)) & (b -> i)";
		const v ins{ "i" }, outs{ "a", "b", "c" };
		synthesis_options opts;
		opts.check = true;
		auto checked = synthesize(f, ins, outs, 60, opts);
		REQUIRE(checked.has_value());
		REQUIRE(checked.value().realizable);
		auto again = strategy_satisfies(f, checked.value().hoa, 60);
		REQUIRE(again.has_value());
		CHECK(again.value());
	}
}

// ── ltlsynt --ins= / --outs= within one command line ───────────────────────

TEST_SUITE("ltlsynt probes") {

	// The probes judge an ltlsynt as it answers now: one that failed them
	// is probed again at the next call, so a tool that answers later in
	// the same process, its file unchanged, is run then. The stub, a
	// program so that it runs on every host, fails every call until the
	// file `ready` is in its folder, and then answers the probes as a
	// correct ltlsynt does.
	TEST_CASE("[PROBE-01] an ltlsynt that failed the probes is probed again"
		* doctest::skip(!tau_test_cxx_available(tau_test_cxx())))
	{
		const auto dir = tau_test_tmp("ltlsynt_probed_again");
		const std::string ready = (dir / "ready").generic_string();
		const auto src = dir / "ltlsynt_stub.cpp";
		std::ofstream(src) << "#include <cstdio>\n#include <cstring>\n"
			"#include <fstream>\n"
			"int main(int argc, char** argv) {\n"
			"\tif (!std::ifstream(R\"(" << ready << ")\")) return 2;\n"
			"\tbool moore = false, verify = false;\n"
			"\tfor (int i = 1; i < argc; ++i) {\n"
			"\t\tif (!std::strcmp(argv[i], \"--semantics=Moore\")) moore = true;\n"
			"\t\tif (!std::strcmp(argv[i], \"--verify\")) verify = true;\n"
			"\t}\n"
			"\tif (moore) { std::puts(\"UNREALIZABLE\"); return 1; }\n"
			"\tstd::puts(\"REALIZABLE\");\n"
			"\tif (verify) std::puts(\"/*Strategy was verified*/\");\n"
			"\treturn 0;\n"
			"}\n";
		const std::string exe = (dir / (std::string("ltlsynt")
			+ tau_test_exe_suffix())).string();
		const auto built = tau_test_compile(exe, { src.string() }, "");
		INFO(built.out);
		REQUIRE(built.ok);
		struct restore_spot_bin {
			std::string p;
			~restore_spot_bin() { spot_bin_param = p; }
		} restore{spot_bin_param};
		spot_bin_param = dir.string();

		auto failed = check_ltlsynt(60);
		CHECK_FALSE(failed.has_value());
		CHECK(report_has_code(failed.report(), code::not_found));
		std::ofstream(ready).put('\n');
		CHECK(check_ltlsynt(60).has_value());
	}
}

TEST_SUITE("ltlsynt proposition lists") {

	auto names = [](size_t n, const std::string& prefix) {
		std::vector<std::string> v;
		for (size_t i = 0; i < n; ++i) v.push_back(prefix + std::to_string(i));
		return v;
	};

	TEST_CASE("short lists both go") {
		std::vector<std::string> argv;
		REQUIRE(add_proposition_lists(argv, {"i0", "i1"}, {"o0"}).has_value());
		CHECK(argv == std::vector<std::string>{ "--ins=i0,i1", "--outs=o0" });
		argv.clear();
		REQUIRE(add_proposition_lists(argv, {}, {"o0"}).has_value());
		CHECK(argv == std::vector<std::string>{ "--outs=o0" });
	}

	TEST_CASE("only the shorter list goes when both do not fit") {
		std::vector<std::string> argv;
		const auto outs = names(ltlsynt_max_list_chars / 4, "o");
		REQUIRE(add_proposition_lists(argv, {"i0"}, outs).has_value());
		CHECK(argv == std::vector<std::string>{ "--ins=i0" });
	}

	// The lists as add_proposition_lists writes them: a list that does not
	// fit alone is an error here. Propositions are given short names before
	// this layer is reached (the cases on short names below), so the error
	// is met only by lists that are long under short names too.
	TEST_CASE("a list that does not fit alone is an error before the spawn") {
		std::vector<std::string> argv;
		const auto ins = names(ltlsynt_max_list_chars / 4, "i");
		const auto outs = names(ltlsynt_max_list_chars / 4, "o");
		auto r = add_proposition_lists(argv, ins, outs);
		REQUIRE(r.has_error());
		CHECK(argv.empty());
		std::ostringstream os;
		os << r.report();
		CHECK(os.str().find("too many propositions for ltlsynt")
			!= std::string::npos);
	}

	// A refusal the backend names itself (a list over the command-line
	// limit, a proposition given as two kinds) is no ltlsynt that gave no
	// verdict: the callers add no internal error to it.
	TEST_CASE("a refused proposition list is a named failure") {
		std::vector<std::string> argv;
		const auto ins = names(ltlsynt_max_list_chars / 4, "i");
		const auto outs = names(ltlsynt_max_list_chars / 4, "o");
		auto limit = add_proposition_lists(argv, ins, outs);
		REQUIRE(limit.has_error());
		CHECK_FALSE(ltlsynt_failure_unnamed(limit.report()));

		// both kinds hold "shared", and the lists are too long to be
		// given as they are, so that short names are made
		auto both_ins = ins, both_outs = outs;
		both_ins.push_back("shared");
		both_outs.push_back("shared");
		auto twice = ltlsynt_names_for("G(shared)", both_ins, both_outs, {});
		REQUIRE(twice.has_error());
		CHECK_FALSE(ltlsynt_failure_unnamed(twice.report()));

		// control: a solver error that names no cause still gets the
		// internal error of the callers
		result<void> bare;
		bare.error(code::solver_error, "ltlsynt printed nothing");
		CHECK(ltlsynt_failure_unnamed(bare.report()));
	}

	// names of ten characters with their comma, so that a list of k of them
	// takes 10 k - 1 characters after its flag
	auto sized = [](size_t n, const std::string& prefix) {
		std::vector<std::string> v;
		for (size_t i = 0; i < n; ++i) {
			std::string d = std::to_string(i);
			v.push_back(prefix + std::string(9 - prefix.size() - d.size(),
				'0') + d);
		}
		return v;
	};

	// --ins= (53%) and --outs= (46%) fit together, the hidden inputs (2%)
	// do not fit beside both, and do beside --outs= alone: --ins= is left
	// out, as ltlsynt reads the other propositions as inputs.
	TEST_CASE("the hidden inputs count before the longer list is left out") {
		const size_t n = ltlsynt_max_list_chars;
		const auto ins = sized(n * 53 / 1000, "i");
		const auto outs = sized(n * 46 / 1000, "o");
		std::vector<std::string> hidden;
		for (size_t i = 0; i < n * 2 / 1000; ++i)
			hidden.push_back("__hidden_" + std::to_string(100000 + i));
		std::vector<std::string> all = ins;
		all.insert(all.end(), hidden.begin(), hidden.end());
		std::vector<std::string> argv;
		auto r = add_ltlsynt_propositions(argv, all, outs, hidden);
		REQUIRE(r.has_value());
		std::string o = "--outs=", u = "--unobservable-ins=";
		for (size_t i = 0; i < outs.size(); ++i)
			o += (i ? "," : "") + outs[i];
		for (size_t i = 0; i < hidden.size(); ++i)
			u += (i ? "," : "") + hidden[i];
		CHECK(argv == std::vector<std::string>{ o, u });
	}

	// The backend hides only the inputs its caller names: an input whose
	// name starts with `__hidden_` is an input like any other.
	TEST_CASE("an input is seen whatever its name" * doctest::skip(!ltlsynt_available())) {
		std::vector<std::string> argv;
		REQUIRE(add_ltlsynt_propositions(argv, { "__hidden_x", "i0" },
			{ "o0" }).has_value());
		CHECK(argv == std::vector<std::string>{ "--ins=__hidden_x,i0",
			"--outs=o0" });
		auto v = synthesize("G(o0 <-> __hidden_x)", { "__hidden_x" },
			{ "o0" }, 60);
		REQUIRE(v.has_value());
		CHECK(v.value().realizable);
		// named in unobservable_ins, an input is hidden: o0 cannot copy it
		argv.clear();
		REQUIRE(add_ltlsynt_propositions(argv, { "h", "i0" }, { "o0" },
			{ "h" }).has_value());
		CHECK(argv == std::vector<std::string>{ "--ins=i0", "--outs=o0",
			"--unobservable-ins=h" });
		synthesis_options hidden;
		hidden.unobservable_ins = { "h" };
		auto u = synthesize("G(o0 <-> h)", { "h" }, { "o0" }, 60, hidden);
		REQUIRE(u.has_value());
		CHECK_FALSE(u.value().realizable);
	}

	// With neither list ltlsynt sorts the propositions by their first
	// letter, so an empty list cannot stand for one that does not fit.
	TEST_CASE("an empty list does not take the place of one that does not fit") {
		const auto many = names(ltlsynt_max_list_chars / 4, "p");
		std::vector<std::string> argv;
		CHECK(add_proposition_lists(argv, {}, many).has_error());
		CHECK(argv.empty());
		CHECK(add_proposition_lists(argv, many, {}).has_error());
		CHECK(argv.empty());
	}

	// ── short names for propositions that do not fit ──────────────────

	// many_props_count inputs and as many outputs, of about 28 characters
	// each, and a formula over them. Each list is far longer than a
	// command line and fits one under the short names (`i1234,` takes 6
	// characters). A Windows command line holds fewer than a Linux one.
	constexpr size_t many_props_count = std::min<size_t>(10000,
		ltlsynt_max_list_chars / 7);
	struct many_props {
		std::vector<std::string> ins, outs;
		std::string formula;
		many_props(size_t n = many_props_count) {
			for (size_t k = 0; k < n; ++k) {
				ins.push_back("input_proposition_of_k_" + std::to_string(k));
				outs.push_back("output_proposition_of_k_" + std::to_string(k));
			}
			formula = "G(" + ins[0] + " <-> X " + outs[0] + ")";
			for (size_t k = 1; k < n; ++k)
				formula += " & G(" + ins[k] + " -> F " + outs[k] + ")";
		}
	};

	TEST_CASE("propositions that fit keep their names") {
		auto r = ltlsynt_names_for("G(a <-> X b)", { "a" }, { "b" }, {});
		REQUIRE(r.has_value());
		CHECK(r.value().original.empty());
		CHECK(r.value().formula == "G(a <-> X b)");
		CHECK(r.value().ins == std::vector<std::string>{ "a" });
		CHECK(r.value().outs == std::vector<std::string>{ "b" });
		// and a spec that does not fit is renamed
		many_props big;
		std::vector<std::string> argv;
		CHECK(add_ltlsynt_propositions(argv, big.ins, big.outs).has_error());
	}

	TEST_CASE("thousands of propositions of each kind are renamed to lists that fit") {
		const many_props big;
		auto r = ltlsynt_names_for(big.formula, big.ins, big.outs, {});
		REQUIRE(r.has_value());
		const auto& n = r.value();
		REQUIRE(n.ins.size() == big.ins.size());
		REQUIRE(n.outs.size() == big.outs.size());
		std::vector<std::string> argv;
		REQUIRE(add_ltlsynt_propositions(argv, n.ins, n.outs).has_value());
		for (const auto& a : argv) CHECK(a.size() <= ltlsynt_max_list_chars);
		REQUIRE_FALSE(argv.empty());
		// every input is an `i<k>` and every output an `o<k>`, each one
		// standing for the proposition at its place in the list it came from
		std::set<std::string> all;
		for (size_t k = 0; k < big.ins.size(); ++k) {
			CHECK(n.ins[k] == "i" + std::to_string(k));
			CHECK(n.outs[k] == "o" + std::to_string(k));
			CHECK(n.original.at(n.ins[k]) == big.ins[k]);
			CHECK(n.original.at(n.outs[k]) == big.outs[k]);
			all.insert(n.ins[k]);
			all.insert(n.outs[k]);
		}
		CHECK(all.size() == big.ins.size() + big.outs.size());
		CHECK(n.original.size() == all.size());
		// the formula says the same with the short names: the direction of
		// the first conjunct is the one of the input, not the output
		CHECK(n.formula.rfind("G(i0 <-> X o0) & G(i1 -> F o1) & ", 0) == 0);
		CHECK(n.formula.size() < big.formula.size());
		// and put back, it is the formula that was given
		std::map<std::string, std::string> back;
		for (const auto& [s, o] : n.original) back.emplace(s, o);
		CHECK(rename_spot_names(n.formula, back) == big.formula);
	}

	TEST_CASE("a proposition of the formula that is in no list keeps its name") {
		// the formula reads `i0` and `o0`, the names of the first short
		// names, in no list
		const many_props big(7000);
		const std::string formula = "G(" + big.ins[0] + " <-> X " + big.outs[0]
			+ ") & G(\"i0\" -> F o0) & G(i1 -> X \"two words\")";
		auto r = ltlsynt_names_for(formula, big.ins, big.outs, {});
		REQUIRE(r.has_value());
		const auto& n = r.value();
		for (const auto& [s, o] : n.original) {
			CHECK(s != "i0");
			CHECK(s != "o0");
			CHECK(s != "i1");
			CHECK(o != "i0");
		}
		CHECK(n.ins[0] == "i2");
		CHECK(n.outs[0] == "o1");
		// a quoted name that is no proposition of a list is left as it was
		CHECK(n.formula == "G(i2 <-> X o1) & G(\"i0\" -> F o0) & G(i1 -> X "
			"\"two words\")");
	}

	TEST_CASE("quoted names are renamed, and operator words are not") {
		std::vector<std::string> ins, outs;
		for (size_t k = 0; k < 4000; ++k) {
			ins.push_back(std::string(30, 'a') + " in " + std::to_string(k));
			outs.push_back(std::string(30, 'b') + " out \"" + std::to_string(k)
				+ "\"");
		}
		// `\"` is a quote inside a quoted name; U, G, X and F are operators
		auto quote = [](const std::string& s) {
			std::string q = "\"";
			for (char c : s) { if (c == '"' || c == '\\') q += '\\'; q += c; }
			return q + "\"";
		};
		const std::string formula = "G(" + quote(ins[0]) + " U X "
			+ quote(outs[0]) + ") & F G " + quote(outs[1]) + " & X G(\""
			+ ins[1] + "\" xor true)";
		auto r = ltlsynt_names_for(formula, ins, outs, {});
		REQUIRE(r.has_value());
		CHECK(r.value().formula == "G(i0 U X o0) & F G o1 & X G(i1 xor true)");
	}

	TEST_CASE("hidden inputs get names of their own, and are not inputs twice") {
		many_props big;
		const std::vector<std::string> hidden{ big.ins[2], big.ins[5] };
		auto r = ltlsynt_names_for(big.formula, big.ins, big.outs, hidden);
		REQUIRE(r.has_value());
		const auto& n = r.value();
		CHECK(n.unobservable == std::vector<std::string>{ "u0", "u1" });
		CHECK(n.original.at("u0") == big.ins[2]);
		CHECK(n.original.at("u1") == big.ins[5]);
		CHECK(n.ins.size() == big.ins.size() - 2);
		for (const auto& i : n.ins) CHECK(n.original.at(i) != big.ins[2]);
		std::vector<std::string> argv;
		REQUIRE(add_ltlsynt_propositions(argv, n.ins, n.outs, n.unobservable)
			.has_value());
		CHECK(argv.back() == "--unobservable-ins=u0,u1");
		// an input in the list of hidden inputs only is a hidden one too
		auto only = ltlsynt_names_for(big.formula, { big.ins.begin() + 2,
			big.ins.end() }, big.outs, { big.ins[0] });
		REQUIRE(only.has_value());
		CHECK(only.value().unobservable == std::vector<std::string>{ "u0" });
	}

	TEST_CASE("a proposition of two kinds is refused, not given a direction") {
		many_props big(6000);
		auto both = big.outs;
		both.push_back(big.ins[3]);
		auto r = ltlsynt_names_for(big.formula, big.ins, both, {});
		REQUIRE(r.has_error());
		std::ostringstream os;
		os << r.report();
		CHECK(os.str().find("more than one kind") != std::string::npos);
		// one that is hidden and an output too
		auto h = ltlsynt_names_for(big.formula, big.ins, big.outs,
			{ big.outs[4] });
		CHECK(h.has_error());
		// the same name twice in one list is one proposition
		auto twice = big.ins;
		twice.push_back(big.ins[0]);
		auto ok = ltlsynt_names_for(big.formula, twice, big.outs, {});
		REQUIRE(ok.has_value());
		CHECK(ok.value().ins.size() == big.ins.size());
	}

	TEST_CASE("the strategy comes back under the names that were given") {
		const std::map<std::string, std::string> original{
			{ "i0", "request" }, { "o0", "grant \"now\"" },
			{ "u0", "secret" } };
		const std::string body = "acc-name: all\nAcceptance: 0 t\n--BODY--\n"
			"State: 0\n[0&!1] 0\n[!0&1] 0\n--END--\n";
		const std::string hoa = "HOA: v1\nStates: 1\nStart: 0\n"
			"AP: 4 \"i0\" \"o0\"\n \"u0\" \"unlisted\"\n" + body;
		auto r = restore_hoa_names(hoa, original);
		REQUIRE(r.has_value());
		CHECK(r.value() == "HOA: v1\nStates: 1\nStart: 0\n"
			"AP: 4 \"request\" \"grant \\\"now\\\"\" \"secret\" "
			"\"unlisted\"\n" + body);
		// a HOA that names no short name, and the text with no change
		auto same = restore_hoa_names(hoa, {});
		REQUIRE(same.has_value());
		CHECK(same.value() == hoa);
		// the scanner reads the names the caller gave
		auto plain = restore_hoa_names("HOA: v1\nStates: 1\nStart: 0\n"
			"AP: 2 \"i0\" \"o0\"\n" + body, { { "i0", "a_b" }, { "o0", "c" } });
		REQUIRE(plain.has_value());
		auto scanned = hoa_scan::scan(plain.value(), "the strategy");
		REQUIRE(scanned.has_value());
		CHECK(scanned.value().aps == std::vector<std::string>{ "a_b", "c" });
		// an AP item that cannot be read is an error, not a guess
		CHECK(restore_hoa_names("HOA: v1\nAP: 2 \"i0\"\n--BODY--\n--END--\n",
			original).has_error());
		// the AP item of the body is not the header's
		auto late = restore_hoa_names("HOA: v1\n--BODY--\nAP: 1 \"i0\"\n"
			"--END--\n", original);
		REQUIRE(late.has_value());
		CHECK(late.value() == "HOA: v1\n--BODY--\nAP: 1 \"i0\"\n--END--\n");
	}

	TEST_CASE("the circuit comes back under the names that were given") {
		const std::map<std::string, std::string> original{
			{ "i0", "request" }, { "o0", "grant" } };
		const std::string aag = "aag 2 1 0 1 0\n2\n2\ni0 i0\ni1 o0x\n"
			"o0 o0\nc\ni0 i0\nthe comment names i0\n";
		CHECK(restore_aiger_names(aag, original)
			== "aag 2 1 0 1 0\n2\n2\ni0 request\ni1 o0x\no0 grant\nc\n"
				"i0 i0\nthe comment names i0\n");
		CHECK(restore_aiger_names(aag, {}) == aag);
	}

	// One realizable and one unrealizable specification that differ in the
	// direction of two propositions only: a swap of inputs and outputs
	// would exchange the verdicts. The names are longer than the half of
	// a command line, so the lists do not fit under their names.
	TEST_CASE("long proposition lists reach ltlsynt under short names" * doctest::skip(!ltlsynt_available())) {
		std::vector<std::string> ins, outs;
		for (size_t k = 0; k < 6; ++k) {
			ins.push_back("in_" + std::to_string(k)
				+ std::string(ltlsynt_max_list_chars / 5, 'x'));
			outs.push_back("out_" + std::to_string(k)
				+ std::string(ltlsynt_max_list_chars / 5, 'y'));
		}
		std::vector<std::string> argv;
		REQUIRE(add_ltlsynt_propositions(argv, ins, outs).has_error());
		auto spec = [&](const std::string& first) {
			std::string f = first;
			for (size_t k = 1; k < ins.size(); ++k)
				f += " & G(" + ins[k] + " <-> " + outs[k] + ")";
			return f;
		};
		// the output copies the input of the step before: realizable
		auto real = synthesize(spec("G(" + ins[0] + " <-> X " + outs[0] + ")"),
			ins, outs, 120);
		REQUIRE(real.has_value());
		CHECK(real.value().realizable);
		auto scanned = hoa_scan::scan(real.value().hoa, "the strategy");
		REQUIRE(scanned.has_value());
		const auto& aps = scanned.value().aps;
		CHECK(std::find(aps.begin(), aps.end(), ins[0]) != aps.end());
		CHECK(std::find(aps.begin(), aps.end(), outs[0]) != aps.end());
		// the output of a step cannot copy the input of the step after
		auto unreal = synthesize(spec("G(" + outs[0] + " <-> X " + ins[0] + ")"),
			ins, outs, 120);
		REQUIRE(unreal.has_value());
		CHECK_FALSE(unreal.value().realizable);
		// the lists the other way round give the verdicts the other way
		auto swapped = synthesize(spec("G(" + ins[0] + " <-> X " + outs[0] + ")"),
			outs, ins, 120);
		REQUIRE(swapped.has_value());
		CHECK_FALSE(swapped.value().realizable);
	}

	// The check that a strategy answers every input names the outputs on
	// the command line of autfilt. Pure parts first: the names autfilt is
	// given and the arguments that hold them.
	TEST_CASE("the outputs of a strategy check go under short names, in lists that fit") {
		using v = std::vector<std::string>;
		CHECK(remove_ap_arguments({}).empty());
		CHECK(remove_ap_arguments({ "a1", "a2", "a3" }, 18)
			== v{ "--remove-ap=a1,a2", "--remove-ap=a3" });
		CHECK(remove_ap_arguments({ "a1", "a2", "a3" }, 1)
			== v{ "--remove-ap=a1", "--remove-ap=a2", "--remove-ap=a3" });
		// the many outputs of the test above, had a strategy them all
		const auto args = remove_ap_arguments(
			names(ltlsynt_max_list_chars / 4, "a"));
		CHECK(args.size() > 1);
		for (const auto& a : args) CHECK(a.size() <= ltlsynt_max_list_chars);
	}

	// One `--remove-ap=` argument with every output name did not start on
	// Linux (E2BIG) once the names took more than MAX_ARG_STRLEN, and the
	// strategy that synthesis had found was lost to UNKNOWN.
	TEST_CASE("many or long output names do not keep a strategy from being checked" * doctest::skip(!ltlsynt_available())) {
		auto machine = [](const std::string& out, bool whole) {
			return "HOA: v1\nStates: 1\nStart: 0\nAP: 2 \"i0\" \"" + out
				+ "\"\nacc-name: all\nAcceptance: 0 t\n--BODY--\n"
				"State: 0\n[!0&!1] 0\n" + (whole ? "[0&1] 0\n" : "")
				+ "--END--\n";
		};
		// the many outputs of the test above, one of them in the strategy
		const auto outs = names(ltlsynt_max_list_chars / 4, "o");
		auto many = strategy_answers_every_input(machine("o0", true),
			outs, 60);
		REQUIRE(many.has_value());
		CHECK(many.value());
		auto partial = strategy_answers_every_input(machine("o0", false),
			outs, 60);
		REQUIRE(partial.has_value());
		CHECK_FALSE(partial.value());
		// one output with a name longer than an argument may be
		const std::string long_name(ltlsynt_max_list_chars + 1000, 'o');
		auto one = strategy_answers_every_input(machine(long_name, true),
			{ long_name }, 60);
		REQUIRE(one.has_value());
		CHECK(one.value());
		auto one_partial = strategy_answers_every_input(
			machine(long_name, false), { long_name }, 60);
		REQUIRE(one_partial.has_value());
		CHECK_FALSE(one_partial.value());
		// a list that takes several calls: 40 outputs, 20 characters each
		const auto forty = names(40, "o");
		std::string ap = "AP: 41 \"i0\"", all = "0", no = "!0";
		for (size_t k = 0; k < forty.size(); ++k) {
			ap += " \"" + forty[k] + "\"";
			all += "&" + std::to_string(k + 1);
			no += "&!" + std::to_string(k + 1);
		}
		const std::string head = "HOA: v1\nStates: 1\nStart: 0\n" + ap
			+ "\nacc-name: all\nAcceptance: 0 t\n--BODY--\nState: 0\n";
		auto calls = strategy_answers_every_input(head + "[" + all
			+ "] 0\n[" + no + "] 0\n--END--\n", forty, 60, 20);
		REQUIRE(calls.has_value());
		CHECK(calls.value());
		auto calls_partial = strategy_answers_every_input(head + "[" + all
			+ "] 0\n--END--\n", forty, 60, 20);
		REQUIRE(calls_partial.has_value());
		CHECK_FALSE(calls_partial.value());
		// an output left in the graph is an input no edge answers
		auto left = strategy_answers_every_input(head + "[" + all
			+ "] 0\n[" + no + "] 0\n--END--\n", names(39, "o"), 60, 20);
		REQUIRE(left.has_value());
		CHECK_FALSE(left.value());
		// and the whole call: synthesis gets the shorter list, the check
		// the outputs the strategy has
		synthesis_options opts;
		opts.check = true;
		auto got = synthesize("G (i0 <-> o0)", { "i0" }, outs, 60, opts);
		REQUIRE(got.has_value());
		CHECK(got.value().realizable);
	}
}

// ── SY-RT2: spawn_capture contract ──────────────────────────────────────────
//
// The exit code and its meaning are decided inside spawn_capture itself and
// never cross back out as a raw int; these tests check the report instead
// of a returned exit code. The pipe drain must also outrun a child that
// writes more than the pipe buffer.

TEST_SUITE("spawn_capture") {

	struct EnvGuard {
		std::string key;
		std::string old_val;
		bool had;
		EnvGuard(const char* k, const char* v) : key(k) {
			auto c = test_env(k);
			c.print_pending();
			REQUIRE(c.has_value());
			had = c.value().has_value();
			if (had) old_val = *c.value();
			setenv(k, v, 1);
		}
		~EnvGuard() {
			if (had) setenv(key.c_str(), old_val.c_str(), 1);
			else unsetenv(key.c_str());
		}
	};

	// The child would run a minute; the watchdog ends it after a second.
	// The time checked only tells the two apart, so a loaded machine or an
	// emulator, which slows the spawn and the kill, does not fail it.
	TEST_CASE("[SPAWN-01] the timeout watchdog is a runtime_error with a timeout attr" * doctest::skip(!can_spawn_subprocess())) {
		auto t0 = std::chrono::steady_clock::now();
#ifdef _WIN32
		auto r = spawn_capture({"ping", "-n", "61", "127.0.0.1"}, 1);
#else
		auto r = spawn_capture({"sleep", "60"}, 1);
#endif
		auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
			std::chrono::steady_clock::now() - t0).count();
		CHECK(elapsed < 20);
		CHECK(r.has_error());
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::runtime_error));
		CHECK(report_has_attr(r.report(), tau_lang::label::timeout));
	}

	// The caller joins the watchdog before it reaps the child, so every spawn
	// with a timeout waits until the watchdog has noticed that the child is
	// done. The watchdog waits on a spawn_watchdog_stop, and stop() ends
	// that wait by a notification, where a poll would add up to its interval
	// to every spawn.
	//
	// These two cases check that mechanism and bound no latency. On a loaded
	// machine the scheduling of the watchdog thread alone can take as long
	// as a poll interval, so a bound that tells the two apart also fails
	// there. Each wait gets a deadline it must not reach. The one time that
	// is checked tells a wait that stop() ended from a wait that the
	// deadline ended: a stop() that sets its flag and wakes nobody also
	// answers "stopped", but only once the deadline is over.
	TEST_CASE("[SPAWN-08] stop() ends the watchdog's wait, before it or during it" * doctest::skip(!can_spawn_subprocess())) {
		using namespace std::chrono;
		const seconds deadline(60);
		const long long hang_ms = 20'000;
		// { the wait ran out, the milliseconds it took }
		auto wait = [&](spawn_watchdog_stop& s) {
			const auto t0 = steady_clock::now();
			const bool timed_out = s.wait_for(deadline);
			return std::pair<bool, long long>(timed_out,
				duration_cast<milliseconds>(
					steady_clock::now() - t0).count());
		};
		// with no stop() the wait runs out: the answer nothing below may get
		{
			spawn_watchdog_stop idle;
			CHECK(idle.wait_for(milliseconds(1)));
		}
		// stop() before the wait: the wait does not start
		{
			spawn_watchdog_stop done;
			done.stop();
			const auto first = wait(done);
			CHECK_FALSE(first.first);
			CHECK(first.second < hang_ms);
			// It stays stopped. The POSIX watchdog waits a second time,
			// between SIGTERM and SIGKILL.
			const auto second = wait(done);
			CHECK_FALSE(second.first);
			CHECK(second.second < hang_ms);
		}
		// stop() during the wait: the waiter wakes
		{
			spawn_watchdog_stop done;
			std::atomic<bool> started{false};
			std::pair<bool, long long> waited{true, 0};
			std::thread waiter([&] {
				started.store(true);
				waited = wait(done);
			});
			while (!started.load()) std::this_thread::yield();
			// Time for the waiter to block. When stop() still comes first,
			// this is the case above again, and the checks are the same.
			std::this_thread::sleep_for(milliseconds(50));
			done.stop();
			waiter.join();
			CHECK_FALSE(waited.first);
			CHECK(waited.second < hang_ms);
		}
	}

	// The whole path once: a child that exits at once, under a watchdog whose
	// deadline is a minute away, hands back its result long before that
	// deadline. A watchdog that nothing stopped would hold the caller until
	// the deadline and then report a timeout.
	TEST_CASE("[SPAWN-09] a fast child does not wait out its watchdog" * doctest::skip(!can_spawn_subprocess())) {
#ifdef _WIN32
		const std::vector<std::string> cmd{"cmd", "/c", "exit", "0"};
#else
		const std::vector<std::string> cmd{"true"};
#endif
		const auto t0 = std::chrono::steady_clock::now();
		auto r = spawn_capture(cmd, 60);
		const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
			std::chrono::steady_clock::now() - t0).count();
		CHECK(r.has_value());
		CHECK_FALSE(report_has_attr(r.report(), tau_lang::label::timeout));
		CHECK(elapsed < 20);
	}

	TEST_CASE("[SPAWN-02] a nonexistent binary is not_found") {
		auto r = spawn_capture({"definitely_not_a_binary_xyz_12345"});
		CHECK(r.has_error());
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::not_found));
	}

	// A missing backend is no verdict -- call_ltlsynt
	// returns a result<T> error instead of answering {false, ""} (= UNREALIZABLE).
	TEST_CASE("[SPAWN-03] call_ltlsynt without Spot returns an error result") {
		EnvGuard g_path("PATH", "C:\\nonexistent_tau_spot_path");
		option_text_guard g_bin("spot-bin", "C:\\nonexistent_tau_spot_bin");
		EnvGuard g_pfx("TAU_SHARED_PREFIX", "C:\\nonexistent_tau_prefix");
		EnvGuard g_up("USERPROFILE", "C:\\nonexistent_tau_home");
		EnvGuard g_home("HOME", "C:\\nonexistent_tau_home");
		auto r = call_ltlsynt("F(p0)", {}, {"p0"});
		CHECK(r.has_error());
		CHECK(!r.has_value());
	}

	TEST_CASE("[SPAWN-04] 70KB of child output round-trips through the pipe" * doctest::skip(!can_spawn_subprocess())) {
#ifdef _WIN32
		auto path = std::filesystem::temp_directory_path()
			/ "tau_spawn04.txt";
		{
			std::ofstream f(path, std::ios::binary);
			std::string data(70000, 'A');
			f.write(data.data(), (std::streamsize)data.size());
			REQUIRE(f.good());
		}
		// Separate argv words: cmd's /c quote-eating breaks nested
		// `type "path"` when the whole command is one CreateProcess arg.
		auto r = spawn_capture({"cmd", "/c", "type", path.string()});
		std::filesystem::remove(path);
#else
		auto r = spawn_capture({"dd", "if=/dev/zero", "bs=70000", "count=1"});
#endif
		CHECK(r.has_value());
		CHECK(r.value().size() == 70000);
	}

	TEST_CASE("[SPAWN-05] empty argv is invalid_argument" * doctest::skip(!can_spawn_subprocess())) {
		auto r = spawn_capture({});
		CHECK(r.has_error());
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::invalid_argument));
	}

#ifdef __linux__
	// Linux caps one argument at MAX_ARG_STRLEN, 131072 bytes
	TEST_CASE("an argument too long to spawn names E2BIG" * doctest::skip(!can_spawn_subprocess())) {
		auto r = spawn_capture({"true", std::string(200000, 'x')});
		REQUIRE(r.has_error());
		CHECK(report_has_code(r.report(), code::io_error));
		std::ostringstream os;
		os << r.report();
		CHECK(os.str().find("E2BIG") != std::string::npos);
	}
#endif

	TEST_CASE("[SPAWN-06] a signal death is a runtime_error" * doctest::skip(!can_spawn_subprocess())) {
#ifdef _WIN32
		auto r = spawn_capture({"ping", "-n", "20", "127.0.0.1"}, 1);
#else
		auto r = spawn_capture({"sh", "-c", "kill -TERM $$"});
#endif
		CHECK(r.has_error());
		CHECK(report_has_code(r.report(), code::runtime_error));
	}

	TEST_CASE("[SPAWN-07] a usage/internal error exit is a runtime_error" * doctest::skip(!can_spawn_subprocess())) {
#ifdef _WIN32
		auto r = spawn_capture({"cmd", "/c", "exit", "2"}, 0,
			[](int c) { return c == 0 || c == 1; });
#else
		auto r = spawn_capture({"sh", "-c", "exit 2"}, 0,
			[](int c) { return c == 0 || c == 1; });
#endif
		CHECK(r.has_error());
		CHECK(report_has_code(r.report(), code::runtime_error));
	}

	// TAU_TIME_LIMIT, read as the time-limit option. The limit after the
	// environment is loaded with TAU_TIME_LIMIT=v, or nullopt when the
	// option refuses the text.
	static std::optional<size_t> time_limit_from_env(const char* v) {
		EnvGuard g("TAU_TIME_LIMIT", v);
		const size_t saved = time_limit_param;
		auto r = idni::options().load_env("TAU_");
		std::optional<size_t> out;
		if (r.has_value()) out = time_limit_param;
		time_limit_param = saved;
		return out;
	}
	TEST_CASE("[TIMEOUT-01] unset keeps no time limit") {
		unsetenv("TAU_TIME_LIMIT");
		CHECK(time_limit_param == 0);
	}
	TEST_CASE("[TIMEOUT-02] a number is taken verbatim; 0 is no limit") {
		CHECK(time_limit_from_env("5") == 5u);
		CHECK(time_limit_from_env("0") == 0u);
	}
	TEST_CASE("[TIMEOUT-03] text garbage and negatives are an error") {
		CHECK(!time_limit_from_env("abc"));
		CHECK(!time_limit_from_env("12x"));
		CHECK(!time_limit_from_env("-3"));
		// blank, not empty: an empty value removes the variable on Windows
		CHECK(!time_limit_from_env(" "));
		CHECK(time_limit_param == 0);
	}
	// A value past the maximum is clamped. A value that does not fit size_t
	// is an error.
	TEST_CASE("[TIMEOUT-04] range garbage is clamped, never truncated to 0") {
		if constexpr (sizeof(std::size_t) < 8) {
			CHECK(!time_limit_from_env("4294967296"));
		} else {
			CHECK(time_limit_from_env("4294967296") == time_limit_max);
		}
		CHECK(time_limit_from_env("2147483648") == time_limit_max);
		CHECK(!time_limit_from_env("99999999999999999999"));
		CHECK(time_limit_from_env("86400") == 86400u);
	}

} // TEST_SUITE("spawn_capture")

// ── the gate of the cases that need ltlsynt ────────────────────────────────

// Whether ltlsynt runs, as a case that needs it sees it: while the cases
// register, before main() binds the options from the environment.
static const bool ltlsynt_gate = ltlsynt_available();

TEST_SUITE("ltlsynt gate") {

	// A case that needs ltlsynt skips when the gate says no, so the gate
	// must find the Spot that the options name (TAU_SPOT_BIN).
	TEST_CASE("a case that needs ltlsynt sees the Spot of the options") {
		CHECK(ltlsynt_gate == ltlsynt_available());
	}
}


