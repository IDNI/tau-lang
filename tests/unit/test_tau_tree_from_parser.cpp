// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_bool_only_helpers.h"

#include <algorithm>
#include <chrono>
#include <functional>
#include <sstream>
// threads with a stack of a chosen size, for the depth limit that follows it
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <pthread.h>
#define TAU_TEST_STACK_OF_THREAD
#endif

// The following test suites represent correct sentences of a tau nso_rr or
// library and as such must be parsed correctly and satisfy the structural checks
// we perform on the parsed nso_rr (as the rest of the code assumes such structure).

// TODO (LOW) why "$X := { : src_code } bf_and { bool : src_code }." is parsed
//
// improperly? bf | ba_constant | ...
//
// Check if still hapopens after the latest changes to the grammar.

tt get_main(const char* sample) {
	tau::get_options opts = { .reget_with_hooks = false };
	return tt(tau::get(sample, opts).value_or(nullptr)) | tau::spec | tau::main;
}

tt get_bf(const char* sample) {
	tau::get_options opts = {
		.parse = { .start = tau::bf },
		.reget_with_hooks = false
	};
	return tt(tau::get(sample, opts).value_or(nullptr));

}

tt get_rec_relation(const char* sample) {
	tau::get_options opts = {
		.reget_with_hooks = false
	};
	tref n = tau::get(sample, opts).value_or(nullptr);
	return tt(n) | tau::spec | tau::definitions | tau::rec_relation;
}


// Parse the same text with all expression productions enabled, independently
// of the choices made for text and streams by parse_tau_text.
static tref full_parse(const std::string& text, tau::get_options opts) {
	tau_dynamic_context names;
	opts.parse.dynamic_ctx = &names;
	auto guards = tau_guards::configured();
	if (opts.parse.start == tau::cli) {
		guards.erase("loosedot");
		guards.insert("strictdot");
	}
	tau_guards::use(guards);
	auto parsed = tau_parser::instance().parse(text.c_str(), text.size(),
		opts.parse);
	REQUIRE(parsed.found);
	tref written = nullptr;
	opts.as_written = &written;
	REQUIRE(tau::get(parsed, opts).has_value());
	return written;
}

TEST_SUITE("function type grammar") {
	TEST_CASE("operators beside a function type keep their own tokens") {
		tau_guards::use_configured();
		auto check = [](const std::string& text, size_t start, size_t op) {
			CAPTURE(text);
			tau_dynamic_context names;
			tau_parser::parse_options opts{ .start = start };
			opts.dynamic_ctx = &names;
			auto parsed = tau_parser::instance().parse(text.c_str(), text.size(), opts);
			REQUIRE(parsed.found);
			bool function = false, operation = false;
			auto visit = [&](tref n) {
				const auto& p = tau_parser::tree::get(n);
				if (p.is_nt()) {
					if (p.is(tau_parser::fn_type)) function = true;
					if (p.get_nt() == op) operation = true;
				}
				return true;
			};
			post_order<tau_parser::pnode>(parsed.get_shaped_tree2()).search(visit);
			CHECK(function);
			CHECK(operation);
		};
		check("x:bf<sbf>[1->1] < y", tau::wff, tau::bf_lt);
		check("x:bf<sbf>[1->1]<y", tau::wff, tau::bf_lt);
		check("x:bf<sbf>[1->1]>y", tau::wff, tau::bf_gt);
		check("x:bf<sbf>[1->1]<=y", tau::wff, tau::bf_lteq);
		check("x:bf<sbf>[1->1]>=y", tau::wff, tau::bf_gteq);
		check("x:bf<sbf> > y", tau::wff, tau::bf_gt);
		check("x:bf<sbf>=y", tau::wff, tau::bf_eq);
		check("x:bf<sbf>[1->1]<<y", tau::bf, tau::bf_shl);
		check("x:bf<sbf>[1->1]>>y", tau::bf, tau::bf_shr);
		check("f:bf<sbf>[1->1](x) -> g", tau::op_pair, tau::op_pair);
		check("f:bf<sbf>[1->1](x) = 0 -> g = 1", tau::wff, tau::wff_imply);
		check("x = y:bf<sbf>[1->1]<->x = y", tau::wff, tau::wff_equiv);
		check("x = y:bf<sbf>[1->1]<-x = y", tau::wff, tau::wff_rimply);
		check("f:bf<bv[8]>[2->1](x[t],y)", tau::bf, tau::io_var);
		check("f:bf[1->1](x) = <:c>", tau::wff, tau::uconst_name);
		check("h:hemi<bf<sbf>[1->1],sbf> = g", tau::wff, tau::op_type);
		check("f:bf<sbf>[1->1](g[2](x))", tau::bf, tau::offsets);
		check("ex f:bf<sbf>[1->1] [t > 0]", tau::wff, tau::constraint);
		check("subst f:bf<sbf>[1->1][f/g]", tau::cli, tau::subst_group);
		check("inst f:bf<sbf>[1->1][f/g]", tau::cli, tau::inst_group);
	}

	TEST_CASE("only bf takes an arrow") {
		tau_guards::use_configured();
		for (std::string type : { "sbf[2->1]", "bv[2->1]", "A[2->1]" }) {
			CAPTURE(type);
			tau_parser::parse_options opts{ .start = tau::type_ref };
			auto parsed = tau_parser::instance().parse(type.c_str(), type.size(), opts);
			CHECK_FALSE(parsed.found);
		}
	}

	TEST_CASE("function types print and read back with the same parameters") {
		for (std::string type : { "bf", "bf<sbf>", "bf[2->1]", "bf<sbf>[2->1]",
			"bf<bv[8]>[2->1]", "bf<bf<sbf>[1->1]>[1->1]", "bf<bf<sbf>>[2->1]",
			"bf<sbf[2]>[1->1]", "sbf[2]" })
		{
			CAPTURE(type);
			tau::get_options opts{ .parse = { .start = tau::type_def },
				.infer_ba_types = false, .flatten_adts = false,
				.reget_with_hooks = false };
			const std::string text = "type A = " + type;
			auto first = tau::get(text, opts);
			REQUIRE(first.has_value());
			const auto printed = tau::get(first.value()).to_str();
			CHECK(printed == text);
			auto second = tau::get(printed, opts);
			REQUIRE(second.has_value());
			CHECK(tau::subtree_equals(first.value(), second.value()));
		}
	}
}

TEST_SUITE("command grammar") {
	TEST_CASE("declarations and option commands keep their full parse") {
		const auto guards = tau_guards::configured();
		for (std::string src : { "type A = sbf.", " type B is A",
			"type Tuple = {a:sbf,b:sbf}", "get time-limit.",
			"set time-limit 2", "set gc-growth-factor 1.5",
			"set x .", "set time-limit\t.", "set x=.", "set x 1.",
			"get = 0", "set = 0", "type = 0", "get time-limit. sat T" }) {
			CAPTURE(src);
			tref written = nullptr, expected = nullptr;
			tau::get_options opts{ .parse = { .start = tau::cli },
				.infer_ba_types = false, .flatten_adts = false,
				.reget_with_hooks = false, .as_written = &written };
			REQUIRE(tau::get(src, opts).has_value());
			REQUIRE(written);
			CHECK(tau_guards::configured() == guards);
			std::istringstream input(src);
			opts.as_written = &expected;
			REQUIRE(tau::get(input, opts).has_value());
			CHECK(written == expected);
			CHECK(written == full_parse(src, opts));
		}
	}
}

TEST_SUITE("guards of the grammar") {
	static tref written_as(const std::string& src, size_t start) {
		tref written = nullptr;
		tau::get_options opts{ .parse = { .start = start },
			.infer_ba_types = false, .flatten_adts = false,
			.reget_with_hooks = false, .as_written = &written };
		REQUIRE(tau::get(src, opts).has_value());
		REQUIRE(written);
		return written;
	}

	TEST_CASE("lines of one kind keep the guards of the first one") {
		const auto configured = tau_guards::configured();
		written_as("sat x = 0", tau::cli);
		const auto line = tau_guards::in_force();
		CHECK(line.contains("strictdot"));
		CHECK_FALSE(line.contains("loosedot"));
		written_as("sat y = 0 && x = 1", tau::cli);
		CHECK(tau_guards::in_force() == line);
		CHECK(tau_guards::configured() == configured);
		tau_guards::use_configured();
		CHECK(tau_guards::in_force() == configured);
		CHECK(tau_guards::configured() == configured);
	}

	// The guards that a text needs do not depend on the text before it.
	TEST_CASE("a text reads the same after a text of another kind") {
		const std::string word(80, 'x');
		std::string chain = "sat x = 0";
		for (int i = 0; i < 33; ++i) chain += " && x = 0";
		const std::vector<std::pair<std::string, size_t>> texts{
			{ "sat x = 0. sat y = 0", tau::cli },
			// read with loosedot only
			{ "f(x) := x.g(y) := y.f(z)", tau::spec },
			{ "set time-limit 2", tau::cli },
			{ "x = 0.", tau::spec },
			{ "sat " + word + " = 0", tau::cli },
			{ chain, tau::cli },
			{ "f(" + word + ") = o1[t].", tau::spec },
			{ "f(x) = 0", tau::cli } };
		std::vector<tref> alone;
		for (const auto& [src, start] : texts) {
			CAPTURE(src);
			tau_guards::use_configured();
			alone.push_back(written_as(src, start));
		}
		for (size_t i = 0; i != texts.size(); ++i)
			for (size_t j = 0; j != texts.size(); ++j) {
				CAPTURE(texts[i].first);
				CAPTURE(texts[j].first);
				written_as(texts[i].first, texts[i].second);
				CHECK(written_as(texts[j].first, texts[j].second)
					== alone[j]);
			}
	}

	TEST_CASE("a file reads the same after a line") {
		auto file = tau_test_tmp("from_parser") / "guards.tau";
		{
			std::ofstream os(file);
			// read with loosedot only
			os << "f(x) := x.g(y) := y.f(z)";
		}
		written_as("sat x = 0", tau::cli);
		CHECK(tau::get_from_file(file.string(), tau::get_options{
			.infer_ba_types = false, .reget_with_hooks = false })
				.has_value());
	}

	TEST_CASE("the configured guards hold after a line") {
		const auto before = tau_guards::configured();
		written_as("sat x = 0", tau::cli);
		auto guards = before;
		guards.erase("charvar");
		guards.insert("var");
		tau_guards::configure(guards);
		CHECK(tau_guards::configured() == guards);
		written_as("sat abc = 0", tau::cli);
		CHECK(tau_guards::in_force().contains("var"));
		CHECK(tau_guards::configured() == guards);
		tau_guards::configure(before);
		CHECK(tau_guards::in_force() == before);
		written_as("sat x = 0", tau::cli);
		tau_guards::configure(tau_guards::configured());
		CHECK(tau_guards::in_force() == before);
	}
}

TEST_SUITE("stream input") {
	TEST_CASE("a nonseekable declaration can be read back by the parser") {
		struct pipe_buffer : std::streambuf {
			explicit pipe_buffer(std::string& s) {
				setg(s.data(), s.data(), s.data() + s.size());
			}
		};
		std::string text = "type Point = {a:sbf,b:sbf}. ex x:Point (x.a = x.b).";
		pipe_buffer buf(text);
		std::istream input(&buf);
		tau::get_options opts{ .infer_ba_types = false, .flatten_adts = false,
			.reget_with_hooks = false };
		auto parsed = tau::get(input, opts);
		REQUIRE(parsed.has_value());
		auto expected = tau::get(text, opts);
		REQUIRE(expected.has_value());
		CHECK(parsed.value() == expected.value());
	}

	TEST_CASE("a deadline preserves string length and delimiter boundaries") {
		const auto expected = tau::get(std::string("T."));
		REQUIRE(expected.has_value());
		limits_scope command(limits_state::clock::now()
			+ std::chrono::seconds(10));
		REQUIRE(limits_bound());
		tau::get_options opts{ .parse = { .max_length = 2 } };
		auto check = [&](const std::string& text) {
			CAPTURE(text);
			auto parsed = tau::get(text, opts);
			REQUIRE(parsed.has_value());
			CHECK(parsed.value() == expected.value());
		};
		check("T.F.");
		opts.parse.eof = ';';
		check("T.F.;");
		opts.parse.max_length = 0;
		check("T.;F.");
		check("T.");
		CHECK(opts.parse.eof == ';');
	}

	TEST_CASE("a stream starts at its cursor and stops before the next input") {
		std::istringstream input("skipT.F.;T.");
		input.ignore(4);
		tau::get_options opts{ .parse = { .max_length = 2 } };
		auto first = tau::get(input, opts);
		REQUIRE(first.has_value());
		CHECK(input.peek() == 'F');
		opts.parse.max_length = 0;
		opts.parse.eof = ';';
		auto second = tau::get(input, opts);
		REQUIRE(second.has_value());
		CHECK(input.get() == ';');
		CHECK(first.value() != second.value());
		CHECK(input.peek() == 'T');
		// With a deadline the buffered text is itself read as a stream.
		limits_scope command(limits_state::clock::now()
			+ std::chrono::seconds(10));
		REQUIRE(limits_bound());
		std::istringstream bounded("T.;F.");
		auto third = tau::get(bounded, opts);
		REQUIRE(third.has_value());
		CHECK(third.value() == first.value());
		CHECK(bounded.peek() == ';');
		CHECK(opts.parse.eof == ';');
	}
}

TEST_SUITE("long chains") {
	TEST_CASE("a later temporal operator excludes the whole chain") {
		std::string prefix = "sat ";
		for (int i = 0; i < 34; ++i) prefix += "x:sbf = 0 && ";
		CHECK(try_chain_grammar(prefix + "x = y.", true));
		CHECK(try_chain_grammar(prefix + "(ex v0:sbf v0 = 0)", true));
		CHECK_FALSE(try_chain_grammar(prefix + "x=yUT.", true));
		CHECK_FALSE(try_chain_grammar(prefix + "x=yreleaseT.", true));
		CHECK_FALSE(try_chain_grammar(prefix + "x=y. sat T.", true));
	}


	// Compare the list grammar with the full grammar before any rewrites.
	TEST_CASE("list operands group to the right and keep their scopes") {
		const auto guards = tau_guards::configured();
		for (std::string operand : { "x = 0", "(ex x x = 0)", "x | y = z",
			"x", "!(x = 0)", "Gx = 0" }) {
			CAPTURE(operand);
			bool term = operand == "x";
			std::string src = operand;
			for (int i = 0; i < 34; ++i)
				src += (term ? " | " : " && ") + operand;
			src += term ? " | y = 0." : " && y = 1.";
			tref written = nullptr;
			tau::get_options opts{ .infer_ba_types = false,
				.reget_with_hooks = false, .as_written = &written };
			REQUIRE(tau::get(src, opts).has_value());
			REQUIRE(written);
			CHECK(tau_guards::configured() == guards);
			CHECK(written == full_parse(src, opts));
		}
	}
}

TEST_SUITE("parsing only main") {

	TEST_CASE("nso_rr main") {
		const char* sample = " Z = 0 .";
		CHECK( get_main(sample).has_value() );
	}
}

TEST_SUITE("parsing basic wff nso_rr") {

	TEST_CASE("nso_rr wff_rec_relation y1") {
		const char* sample =
			"g[0](Y) := T."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y3") {
		const char* sample =
			"g[N](Y) := T."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y5") {
		const char* sample =
			"g[N - 1](Y) := T."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y6") {
		const char* sample =
			"h[0](Y) := T."
			"g[0](Y) := h[0](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y8") {
		const char* sample =
			"h[0](Y) := T."
			"g[0](Y) := h[N](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y10") {
		const char* sample =
			"h[0](Y) := T."
			"g[0](Y) := h[N - 1](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}
}

TEST_SUITE("parsing basic bf nso_rr") {

	TEST_CASE("nso_rr bf_rec_relation y1") {
		const char* sample =
			"g[0](Y):tau := 1."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y3") {
		const char* sample =
			"g[N](Y):tau := 1."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y5") {
		const char* sample =
			"g[N - 1](Y):tau := 1."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y6") {
		const char* sample =
			"h[0](Y):tau := 1."
			"g[0](Y):tau := h[0](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y8") {
		const char* sample =
			"h[0](Y):tau := 1."
			"g[0](Y):tau := h[N](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y10") {
		const char* sample =
			"h[0](Y):tau := 1."
			"g[0](Y):tau := h[N - 1](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}
}

TEST_SUITE("parsing basic wff nso_rr in main") {

	TEST_CASE("nso_rr wff_rec_relation in main y1") {
		const char* sample =
			"g[0](Y) := T."
			"g[0](Y).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation in main y3") {
		const char* sample =
			"g[0](Y) := T."
			"g[N](Y).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation in main y5") {
		const char* sample =
			"g[0](Y) := T."
			"g[N - 1](Y).";
		CHECK( get_main(sample).has_value() );
	}
}

TEST_SUITE("parsing basic bf nso_rr in main") {

	TEST_CASE("nso_rr bf_rec_relation in main y1") {
		const char* sample =
			"(g[0, 0](Y) = 0:tau).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation in main y3") {
		const char* sample =
			"(g[N, 0](Y) = 0:tau).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation in main y5") {
		const char* sample =
			"(g[N - 1](Y) = 0:tau).";
		CHECK( get_main(sample).has_value() );
	}

}

TEST_SUITE("parsing basic wff nso_rr (2d): 1th var check") {

	TEST_CASE("nso_rr wff_rec_relation y1") {
		const char* sample =
			"g[0, 0](Y) := T."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y3") {
		const char* sample =
			"g[N, 0](Y) := T."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y5") {
		const char* sample =
			"g[N - 1, 0](Y) := T."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y6") {
		const char* sample =
			"h[0](Y)    := T."
			"g[0, 0](Y) := h[0](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y8") {
		const char* sample =
			"h[0](Y)    := T."
			"g[0, 0](Y) := h[N](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y10") {
		const char* sample =
			"h[0](Y)    := T."
			"g[0, 0](Y) := h[N - 1](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}
}

TEST_SUITE("parsing basic bf nso_rr (2d): 1th var check") {

	TEST_CASE("nso_rr bf_rec_relation y1") {
		const char* sample =
			"g[0, 0](Y):tau := 1."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y3") {
		const char* sample =
			"g[N, 0](Y):tau := 1."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y5") {
		const char* sample =
			"g[N - 1, 0](Y):tau := 1."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y6") {
		const char* sample =
			"h[0](Y):tau    := 1."
			"g[0, 0](Y):tau := h[0](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y8") {
		const char* sample =
			"h[0](Y):tau    := 1."
			"g[0, 0](Y):tau := h[N](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y10") {
		const char* sample =
			"h[0](Y):tau    := 1."
			"g[0, 0](Y):tau := h[N - 1](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}
}

TEST_SUITE("parsing inputs") {

	TEST_CASE("fix lookback") {
		const char* sample = "( i1[0] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("capture lookback") {
		const char* sample = "( i1[n] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("variable lookback") {
		const char* sample = "( i1[t] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("shift capture lookback") {
		const char* sample = "( i1[n - 1] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("shift variable lookback") {
		const char* sample = "( i1[t - 1] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}
}

TEST_SUITE("parsing outputs") {

	TEST_CASE("fix lookback") {
		const char* sample = "( o1[0] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("capture lookback") {
		const char* sample = "( o1[n] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("variable lookback") {
		const char* sample = "( o1[t] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("shift capture lookback") {
		const char* sample = "( o1[n - 1] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("shift variable lookback") {
		const char* sample = "( o1[t - 1] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}
}

TEST_SUITE("a member before a parenthesis") {
	static tref term(const std::string& text) {
		CAPTURE(text);
		auto read = tau::get(text, tau::get_options{ .parse = { .start = tau::bf },
			.infer_ba_types = false, .flatten_adts = false,
			.reget_with_hooks = false });
		REQUIRE(read.has_value());
		return read.value();
	}
	static void same(const std::string& text, const std::string& written_out) {
		CAPTURE(text);
		CAPTURE(written_out);
		CHECK(tau::subtree_equals(term(text), term(written_out)));
	}

	// With parentheses around the member there is one reading. Letters and whole
	// words for names, and a file, where a '.' can end a definition, all agree.
	TEST_CASE("its name is read whole") {
		const auto before = tau_guards::configured();
		for (bool letters : { true, false }) {
			CAPTURE(letters);
			auto guards = before;
			guards.erase(letters ? "var" : "charvar");
			guards.insert(letters ? "charvar" : "var");
			tau_guards::configure(guards);
			for (std::string member : { "s.p", "s.price", "s.a.price", "s.price.a",
				"o1[t].price", "o1[t-1].price", "<:c>.price" })
			{
				const std::string apart = "(" + member + ")";
				for (std::string argument : { "(1)", "(x)", "(0 | x)", "( x )",
					"(y.a)", "(rice(1))", "(1)'", "(x)''", "(1)(x)" })
						same(member + argument, apart + argument);
				same(member + "(1)x", "(" + apart + "(1))x");
				same("-" + member + "(1)", "(-" + member + ")(1)");
				same("y & " + member + "(1) | x", "(y & (" + apart + "(1))) | x");
			}
		}
		tau_guards::configure(before);
	}

	// The name ends where a sign, a space or a type does.
	TEST_CASE("a call after it stands apart") {
		same("x.a b(y)", "x.a & b(y)");
		same("x.a & b(y)", "(x.a) & b(y)");
		CHECK_FALSE(tau::subtree_equals(term("x.ab(y)"), term("x.a & b(y)")));
		CHECK(tau::get(term("b(y)"))[0].is(tau::bf_ref));
	}

	// With its type the member is a call at once, and nothing is left for the linker.
	TEST_CASE("with its type it is a call") {
		tau_guards::use_configured();
		const std::string text = "x.ab:bf<sbf>[1->1](y)";
		tau_dynamic_context names;
		tau_parser::parse_options opts{ .start = tau::bf };
		opts.dynamic_ctx = &names;
		auto parsed = tau_parser::instance().parse(text.c_str(), text.size(), opts);
		REQUIRE(parsed.found);
		size_t calls = 0, products = 0;
		auto visit = [&](tref n) {
			const auto& p = tau_parser::tree::get(n);
			if (!p.is_nt()) return true;
			calls += p.is(tau_parser::bf_ref);
			products += p.is(tau_parser::bf_and_nosep) || p.is(tau_parser::member_applied);
			return true;
		};
		post_order<tau_parser::pnode>(parsed.get_shaped_tree2()).search(visit);
		CHECK(calls == 1);
		CHECK(products == 0);
	}
}

TEST_SUITE("parsing wwf formulas ") {

	TEST_CASE("!") {
		const char* sample = "! ( Z = 0 ).";
		auto neg_formula = get_main(sample) | tau::wff | tau::wff_neg;
		CHECK( neg_formula.has_value() );
	}

	TEST_CASE("&&") {
		const char* sample = "( Z = 0 ) && ( X = 0 ).";
		auto and_formula = get_main(sample) | tau::wff | tau::wff_and;
		CHECK( and_formula.has_value() );
	}

	TEST_CASE("||") {
		const char* sample = "( Z = 0 ) || ( X = 0 ).";
		auto or_formula = get_main(sample) | tau::wff | tau::wff_or;
		CHECK( or_formula.has_value() );
	}

	TEST_CASE("^^") {
		const char* sample = "( Z = 0 ) ^^ ( X = 0 ).";
		auto xor_formula = get_main(sample) | tau::wff | tau::wff_xor;
		CHECK( xor_formula.has_value() );
	}

	TEST_CASE("?") {
		const char* sample = "$X ? $Y : $Z.";
		auto cond_formula = get_main(sample) | tau::wff | tau::wff_conditional;
		CHECK( cond_formula.has_value() );
	}

	TEST_CASE("= 0") {
		const char* sample = " Z = 0 .";
		auto eq_formula = get_main(sample) | tau::wff | tau::bf_eq;
		CHECK( eq_formula.has_value() );
	}

	TEST_CASE("!= 0") {
		const char* sample = " Z != 0 .";
		auto neq_formula = get_main(sample) | tau::wff | tau::bf_neq;
		CHECK( neq_formula.has_value() );
	}

	TEST_CASE("<") {
		const char* sample = " X < Y .";
		auto lt_formula = get_main(sample) | tau::wff | tau::bf_lt;
		CHECK( lt_formula.has_value() );
	}

	TEST_CASE("<=") {
		const char* sample = " X <= Y .";
		auto lteq_formula = get_main(sample) | tau::wff | tau::bf_lteq;
		CHECK( lteq_formula.has_value() );
	}

	TEST_CASE(">") {
		const char* sample = "X > Y.";
		auto gt_formula = get_main(sample) | tau::wff | tau::bf_gt;
		CHECK( gt_formula.has_value() );
	}

	TEST_CASE("all") {
		const char* sample =
			"all Z ( Z = 0 ) .";
		auto all_formula = get_main(sample) | tau::wff 	| tau::wff_all;
		CHECK( all_formula.has_value() );
	}

	TEST_CASE("ex") {
		const char* sample =
			"ex Z ( Z = 0 ) .";
		auto ex_formula = get_main(sample) | tau::wff 	| tau::wff_ex;
		CHECK( ex_formula.has_value() );
	}
}

TEST_SUITE("parsing bf formulas ") {

	TEST_CASE("fall") {
		const char* sample =
			"fall x, y x & y";
		auto fall_formula = get_bf(sample) | tau::bf_fall;
		CHECK( fall_formula.has_value() );
	}

	TEST_CASE("fex") {
		const char* sample =
			"fex x, y x | y";
		auto fex_formula = get_bf(sample) | tau::bf_fex;
		CHECK( fex_formula.has_value() );
	}
}

TEST_SUITE("regression/disallow T and F as variables") {

	TEST_CASE("T is not a variable") {
		const char* sample =
			"T = 0.";
		auto src = tau::get(sample).value_or(nullptr);
		CHECK( src == nullptr );
	}

	TEST_CASE("F is not a variable") {
		const char* sample =
			"F = 0.";
		auto src = tau::get(sample).value_or(nullptr);
		CHECK( src == nullptr );
	}

}

TEST_SUITE("regression/oversized numeric literals") {

	// TT1-1: the `digits` terminal was converted with a bare
	// `std::stoul(ptr.get_terminals())`. Nothing on the parse path caught
	// the `std::out_of_range` it throws for a literal above 2^64-1, so
	// such an input terminated the process.
	//
	// This case is a regression guard, not a reproduction: the throw was
	// never observed through this carrier. It pins the contract the fix
	// establishes -- an out-of-range literal is a parse failure and never
	// an exception escaping tree<node>::get().
	TEST_CASE("a literal above 2^64-1 fails the parse instead of throwing") {
		const char* sample =
			"g[99999999999999999999999999](Y) := T."
			"T.";
		CHECK( tau::get(sample).value_or(nullptr) == nullptr );
	}

	// TT1-1: node::data is a 54-bit bitfield, so a literal in
	// [2^54, 2^64) was accepted by stoul and then silently truncated by
	// the node constructor. 2^54 truncates to 0, which is why this used to
	// parse successfully -- as the *wrong* definition `g[0](Y) := T.`
	TEST_CASE("a literal that does not fit node::data fails the parse") {
		const char* sample =
			"g[18014398509481984](Y) := T." // 2^54
			"T.";
		CHECK( tau::get(sample).value_or(nullptr) == nullptr );
	}

	// Node data is read back as size_t. On wasm32 that has 32 bits, and
	// 2^32 read into it wrapped to 0, so the spec parsed as `g[0](Y) := T.`
	// On a 64-bit target 2^32 fits and the case has nothing to check.
	TEST_CASE("a literal that does not fit size_t fails the parse"
		* doctest::skip(sizeof(size_t) >= 8))
	{
		const char* sample =
			"g[4294967296](Y) := T." // 2^32
			"T.";
		CHECK( tau::get(sample).value_or(nullptr) == nullptr );
	}

	// ...while an ordinary literal must keep parsing.
	//
	// The exact boundary (2^54-1, the largest value node::data holds) is
	// deliberately not asserted here: an offset that large is already
	// rejected further down the spec machinery, independently of this
	// range check, so it cannot distinguish the two behaviours.
	TEST_CASE("an ordinary literal still parses") {
		const char* sample =
			"g[3](Y) := T."
			"T.";
		CHECK( tau::get(sample).value_or(nullptr) != nullptr );
	}
}

TEST_SUITE("regression/get_options reused across calls") {

	// tree<node>::get(const std::string&, get_options&).value_or(nullptr) pointed
	// options.parse.dynamic_ctx at a function-local fallback container
	// without resetting it before returning. A caller reusing one
	// get_options lvalue for a second call then read a dangling pointer
	// and segfaulted instead of taking the null-dynamic_ctx fallback path
	// again.
	TEST_CASE("one shared get_options lvalue survives two calls") {
		tau::get_options opts = {
			.parse = { .start = tau::wff },
			.infer_ba_types = false, .reget_with_hooks = false
		};
		tref a = tau::get("T", opts).value_or(nullptr);
		tref b = tau::get("F", opts).value_or(nullptr);
		CHECK( a != nullptr );
		CHECK( b != nullptr );
		CHECK( opts.parse.dynamic_ctx == nullptr );
	}
}

TEST_SUITE("tree::get from a stream, a file and a parse result") {

	static bool has_main(tref n) {
		return (tt(n) | tau::spec | tau::main).has_value();
	}

	TEST_CASE("a spec read from a stream") {
		std::istringstream is("x = 0.");
		auto r = tau::get(is, tau::get_options{});
		REQUIRE( r.has_value() );
		CHECK( has_main(r.value()) );
	}

	TEST_CASE("a spec read from a file") {
		auto file = tau_test_tmp("from_parser") / "spec.tau";
		{
			std::ofstream os(file);
			os << "x = 0.";
		}
		auto r = tau::get_from_file(file.string(), tau::get_options{});
		REQUIRE( r.has_value() );
		CHECK( has_main(r.value()) );
	}

	TEST_CASE("a parse result and its shaped tree") {
		const std::string src = "x = 0.";
		tau_guards::use_configured();
		auto presult = tau_parser::instance().parse(src.c_str(), src.size());
		REQUIRE( presult.found );
		auto r = tau::get(presult, tau::get_options{});
		REQUIRE( r.has_value() );
		CHECK( has_main(r.value()) );
		const auto& pt = tau_parser::tree::get(presult.get_shaped_tree2());
		auto r2 = tau::get(pt, tau::get_options{});
		REQUIRE( r2.has_value() );
		CHECK( has_main(r2.value()) );
	}
}

#ifdef TAU_TEST_STACK_OF_THREAD
// Runs f on a thread whose stack has `bytes` and waits for it; false when the
// thread could not be made.
static bool run_on_stack_of(size_t bytes, std::function<void()> f) {
	pthread_attr_t attr;
	if (pthread_attr_init(&attr) != 0) return false;
	pthread_t t{};
	const bool started = pthread_attr_setstacksize(&attr, bytes) == 0
		&& pthread_create(&t, &attr, [](void* p) -> void* {
			(*static_cast<std::function<void()>*>(p))();
			return nullptr;
		}, &f) == 0;
	pthread_attr_destroy(&attr);
	if (started) pthread_join(t, nullptr);
	return started;
}

// The text of the errors of r, one per line.
static std::string error_text(const idni::tau_lang::result<tref>& r) {
	std::string out;
	const auto& rep = r.report();
	for (size_t k = 0; k < rep.nodes().size(); ++k)
		if (is_error(rep.nodes()[k].tag))
			out += rep.format_message(k) + "\n";
	return out;
}

// A term reads as the precedence of its operators groups it (README,
// "Precedence of term operations"), whatever operators stand beside them.
TEST_SUITE("parsing chains of term operators") {

	// The levels from the loosest to the tightest. Up to !& an operator
	// groups to the left, from | on to the right. A space is a conjunction.
	static const std::vector<std::vector<std::string>> levels{
		{ ">>", "<<" }, { "+", "-" }, { "%", "*", "/" }, { "!|" },
		{ "!^" }, { "!&" }, { "|" }, { "^" }, { "&", " " } };
	static constexpr size_t left_levels = 6;

	static size_t level_of(const std::string& op) {
		size_t l = 0;
		while (std::ranges::find(levels[l], op) == levels[l].end()) ++l;
		return l;
	}

	static std::string operand(size_t i) {
		return std::string(1, static_cast<char>('a' + i));
	}

	static std::string chain(const std::vector<std::string>& ops) {
		std::string s = operand(0);
		for (size_t i = 0; i < ops.size(); ++i)
			s += (ops[i] == " " ? " " : " " + ops[i] + " ") + operand(i + 1);
		return s;
	}

	// The operands from @p b to @p e, each operator in its parentheses.
	static std::string grouped(const std::vector<std::string>& ops,
		size_t b, size_t e)
	{
		if (b == e) return operand(b);
		size_t at = b;
		for (size_t i = b + 1; i < e; ++i) {
			const size_t l = level_of(ops[i]), m = level_of(ops[at]);
			if (l < m || (l == m && l < left_levels)) at = i;
		}
		return "(" + grouped(ops, b, at) + (ops[at] == " " ? " "
			: " " + ops[at] + " ") + grouped(ops, at + 1, e) + ")";
	}

	static tref read(const std::string& src, size_t start) {
		return tau::get(src, tau::get_options{
			.parse = { .start = start },
			.infer_ba_types = false,
			.reget_with_hooks = false }).value_or(nullptr);
	}

	static bool same(const std::string& a, const std::string& b,
		size_t start = tau::bf)
	{
		tref l = read(a, start), r = read(b, start);
		INFO(a << "  as  " << b);
		REQUIRE( l != nullptr );
		REQUIRE( r != nullptr );
		return tau::get(l) == tau::get(r);
	}

	static void check_chain(const std::vector<std::string>& ops) {
		const std::string written = chain(ops),
			as = grouped(ops, 0, ops.size());
		INFO(written);
		CHECK( same(written, as) );
		CHECK( same(written + " = 0.", as + " = 0.", tau::spec) );
	}

	TEST_CASE("three operators of any levels") {
		const std::vector<std::string> ops{ ">>", "+", "*", "!|", "!^",
			"!&", "|", "^", "&", " " };
		for (const auto& a : ops) for (const auto& b : ops)
			for (const auto& c : ops) check_chain({ a, b, c });
	}

	// a + b + c * d * e is (a + b) + ((c * d) * e): a chain of one level goes
	// on after two operators of a looser one.
	TEST_CASE("two operators of a level before two of a tighter one") {
		for (size_t l = 0; l < left_levels; ++l)
			for (size_t m = l + 1; m < levels.size(); ++m)
				for (const auto& a : levels[l])
					for (const auto& b : levels[l])
						for (const auto& c : levels[m])
							for (const auto& d : levels[m])
								check_chain({ a, b, c, d });
	}

	TEST_CASE("two operators of a level before two of any tighter ones") {
		for (size_t l = 0; l < left_levels; ++l)
			for (size_t m = l + 1; m < levels.size(); ++m)
				for (size_t n = l + 1; n < levels.size(); ++n)
					check_chain({ levels[l].front(), levels[l].back(),
						levels[m].back(), levels[n].front() });
	}

	// the body of a quantified term goes on as far as it can: up to an
	// operator looser than the one before the term, or to one of the same
	// level where operators group to the left
	TEST_CASE("a quantified term in a chain") {
		CHECK( same("a | fex x b | c", "a | (fex x (b | c))") );
		CHECK( same("a + fex x b | c", "a + (fex x (b | c))") );
		CHECK( same("a + fex x b + c", "(a + (fex x b)) + c") );
		CHECK( same("a & fex x b | c", "(a & (fex x b)) | c") );
		CHECK( same("fex x a + b | c", "fex x (a + (b | c))") );
		CHECK( same("a + fex x b + c & d & e",
			"(a + (fex x b)) + (c & (d & e))") );
		CHECK( same("a - fall x b - c ^ d & e",
			"(a - (fall x b)) - (c ^ (d & e))") );
	}

	// a quantified term, a call with a fallback and a cast of one take all
	// that follows, up to the next operator of their level, and so does what
	// ends with one
	TEST_CASE("an open term before two tighter operators") {
		const auto with = [](std::string s, const std::string& b) {
			return s.replace(s.find('b'), 1, b);
		};
		for (const std::string open : { "fex x b", "f(x) fallback b",
			"(tau) fex x b", "c'f(x) fallback b", "d | fex x b" })
		for (size_t l = 0; l < left_levels; ++l)
			for (size_t m = l + 1; m < levels.size(); ++m)
				for (size_t n = l + 1; n < levels.size(); ++n)
		{
			const std::vector<std::string> ops{ levels[l].front(),
				levels[l].back(), levels[m].back(), levels[n].front() };
			const std::string written = with(chain(ops), open);
			INFO(written);
			CHECK( same(written, with(grouped(ops, 0, ops.size()),
				"(" + open + ")")) );
		}
	}

	TEST_CASE("an open term ends at an operator of a looser level too") {
		CHECK( same("a * fex x b - c", "(a * (fex x b)) - c") );
		CHECK( same("a - b * f(x) fallback c - d",
			"(a - (b * (f(x) fallback c))) - d") );
		CHECK( same("a - b | fex x c - d e | f",
			"(a - (b | (fex x c))) - ((d e) | f)") );
	}

	// "end of file" instead would make the REPL wait for the rest of a line
	// that nothing can complete
	TEST_CASE("a syntax error after an operator is reported in its place") {
		auto r = tau::get("a - (tau) xy:tau", tau::get_options{
			.parse = { .start = tau::bf } });
		REQUIRE( !r.has_value() );
		std::ostringstream message;
		r.print(message);
		INFO(message.str());
		CHECK( message.str().find("Unexpected ':' at 1:13")
			!= std::string::npos );
	}

	TEST_CASE("what a juxtaposition, a complement and a cast bind") {
		CHECK( same("a b' | c d", "(a (b')) | (c d)") );
		CHECK( same("ab | c", "(a b) | c") );
		CHECK( same("f(a) b + c", "((f(a)) b) + c") );
		CHECK( same("a + b + (tau) c d e", "(a + b) + (((tau) c) (d e))") );
		CHECK( same("a + min(b, c | d) * e", "a + ((min(b, (c | d))) * e)") );
	}
}

// The parser shapes a parse tree with a stack frame per level, so a tree
// deeper than the stack of the reading thread holds is refused before it is
// shaped. The limit was a fixed 10000 levels, sized for a stack of 8 MiB,
// which refused input that the CLI's stack of 1 GiB reads. It now follows
// the stack the reading thread has left, and never falls below 10000.
TEST_SUITE("the depth limit of a parse tree follows the stack") {

	// 3000 nested negations: a tree of more than 12000 levels, which a
	// stack of 8 MiB still parses before the check (the extraction of the
	// tree from the forest recurses too)
	static std::string nested_negations(size_t n) {
		std::string s;
		for (size_t i = 0; i < n; ++i) s += "!(";
		s += "x = 0";
		s += std::string(n, ')');
		return s + ".";
	}

	TEST_CASE("a small stack keeps the limit of 10000 levels") {
		size_t limit = 0;
		REQUIRE( run_on_stack_of(size_t{ 1 } << 20,
			[&] { limit = parse_tree_max_depth(); }) );
		CHECK( limit == parse_tree_min_max_depth );
	}

	TEST_CASE("a large stack raises the limit") {
		size_t limit = 0;
		REQUIRE( run_on_stack_of(size_t{ 256 } << 20,
			[&] { limit = parse_tree_max_depth(); }) );
		// half of 256 MiB at 400 bytes a level is 335544 levels
		CHECK( limit > 300000 );
		CHECK( limit <= parse_tree_max_depth_cap );
	}

	TEST_CASE("a tree deeper than a stack of 8 MiB holds is refused with "
		"the limit of that thread")
	{
		const std::string src = nested_negations(3000);
		bool read = true;
		std::string errors;
		REQUIRE( run_on_stack_of(size_t{ 8 } << 20, [&] {
			auto r = tau::get(src, tau::get_options{});
			read = r.has_value();
			errors = error_text(r);
		}) );
		CHECK( !read );
		CHECK( errors.find("too deep to be read") != std::string::npos );
		// the message names the limit the thread had: at least 10000,
		// and below the depth of the tree
		const std::string lead = "has more than ";
		const size_t at = errors.find(lead);
		REQUIRE( at != std::string::npos );
		const size_t named = std::stoul(errors.substr(at + lead.size()));
		CHECK( named >= parse_tree_min_max_depth );
		CHECK( named < 12000 );
	}

	// control: on a stack of 256 MiB the same tree is read, where the fixed
	// limit refused it
	TEST_CASE("the same tree is read on a stack of 256 MiB") {
		const std::string src = nested_negations(3000);
		bool read = false;
		std::string errors;
		REQUIRE( run_on_stack_of(size_t{ 256 } << 20, [&] {
			auto r = tau::get(src, tau::get_options{});
			read = r.has_value();
			errors = error_text(r);
		}) );
		CHECK( read );
		CHECK( errors.find("too deep to be read") == std::string::npos );
	}
}
#endif
