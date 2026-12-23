// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <filesystem>
#include <fstream>

#include "test_integration-interpreter_helper.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

// Pointwise revision rebuilds the interpreter's stream maps after every
// accepted update (interpreter::update -> rebuild_inputs/rebuild_outputs).
// A file-backed stream's position is execution state: rebuilding used to
// construct fresh file streams, which reopened inputs at line 1 (so a
// file-driven update stream re-proposed its first update forever) and
// truncated outputs. These cases drive a real file_input_stream (declared
// in the spec itself, not a vector-stream remap -- remaps preserve their
// cursor through rebuild(), which is exactly why they never caught this).
// Revises by alternatives also what is kept as rules or choices otherwise.
struct alternatives_only {
	bool saved = interpreter<node_t>::revision_by_rules;
	alternatives_only() { interpreter<node_t>::revision_by_rules = false; }
	~alternatives_only() { interpreter<node_t>::revision_by_rules = saved; }
};

TEST_SUITE("Execution: revision stream continuity") {

	TEST_CASE("revision keeps file input stream position") {
		std::string in_file = random_file(".in");
		{
			std::ofstream f(in_file);
			f << "always o1[t] = 1.\n" << "always o2[t] = 1.\n" << "always o3[t] = 1.\n";
		}
		// The parse must see the ctx for the spec's file() definition to
		// register its stream (see the ADT file-stream test).
		io_context<node_t> ctx;
		auto u_out = std::make_shared<vector_output_stream>();
		ctx.add_output("u", tau_type_id<node_t>(), u_out);
		std::string sample = "i1 : tau := in file(\"" + in_file + "\").\n"
			"always u[t] = i1[t].";
		tref parsed = tau::get(sample, { .context = &ctx }).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		tref spec = get_nso_rr<node_t>(ctx, parsed).value().main->get();
		// run() both writes the output streams and drives revision, as
		// the REPL does (raw step() does neither).
		auto maybe_i = run<node_t>(spec, ctx, 3);
		REQUIRE( maybe_i.has_value() );
		// The three proposals are all satisfiable and mutually
		// compatible, so u must carry them in file order; with the
		// rewind bug every step re-read the first line and o2/o3 never
		// appeared in any u value.
		auto values = u_out->get_values();
		// Drop file handles before unlink (Windows cannot delete open files).
		maybe_i = result<interpreter<node_t>>{};
		ctx = io_context<node_t>{};
		remove_temp(in_file);
		REQUIRE( values.size() == 3 );
		CHECK( values[1].find("o2") != std::string::npos );
		CHECK( values[2].find("o3") != std::string::npos );
	}

	TEST_CASE("revision keeps file output stream content") {
		std::string in_file = random_file(".in");
		std::string out_file = random_file(".out");
		{
			std::ofstream f(in_file);
			// Only the middle step performs a (spec-changing) update;
			// a T proposal changes nothing and skips the rebuild.
			f << "T.\n" << "always o2[t] = 1.\n" << "T.\n";
		}
		io_context<node_t> ctx;
		std::string sample = "i1 : tau := in file(\"" + in_file + "\").\n"
			"o1 : tau := out file(\"" + out_file + "\").\n"
			"always (o1[t] = i1[t] && u[t] = i1[t]).";
		tref parsed = tau::get(sample, { .context = &ctx }).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		tref spec = get_nso_rr<node_t>(ctx, parsed).value().main->get();
		auto maybe_i = run<node_t>(spec, ctx, 3);
		REQUIRE( maybe_i.has_value() );
		// o1 echoes i1, one line per step. The update at step 1 used to
		// reopen (and thereby truncate) the output file, losing the
		// line step 0 had written.
		size_t lines = 0;
		{
			std::ifstream f(out_file);
			std::string line;
			while (std::getline(f, line)) if (!line.empty()) ++lines;
		}
		maybe_i = result<interpreter<node_t>>{};
		ctx = io_context<node_t>{};
		remove_temp(in_file);
		remove_temp(out_file);
		CHECK( lines == 3 );
	}

	// i1 is read at the steps after i2 was 1 only, here at step 3 alone; its
	// rows are those of steps 1, 2 and 3 all the same, since the specification
	// can read it from step 1 on.
	TEST_CASE("the rows of an input file do not depend on another input") {
		std::string file_1 = random_file(".in");
		std::string file_2 = random_file(".in");
		{
			std::ofstream f(file_1);
			f << "0\n" << "0\n" << "1\n";
		}
		{
			std::ofstream f(file_2);
			f << "0\n" << "0\n" << "1\n" << "1\n";
		}
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", sbf_type_id<node_t>(), o1);
		std::string sample = "i1 : sbf := in file(\"" + file_1 + "\").\n"
			"i2 : sbf := in file(\"" + file_2 + "\").\n"
			"always ([t >= 1] -> (i2[t-1]:sbf = 1 -> o1[t]:sbf = i1[t]:sbf)"
			" && (i2[t-1]:sbf = 0 -> o1[t]:sbf = 0)).";
		tref parsed = tau::get(sample, { .context = &ctx }).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		tref spec = get_nso_rr<node_t>(ctx, parsed).value().main->get();
		auto maybe_i = run<node_t>(spec, ctx, 4);
		REQUIRE( maybe_i.has_value() );
		auto values = o1->get_values();
		maybe_i = result<interpreter<node_t>>{};
		ctx = io_context<node_t>{};
		remove_temp(file_1);
		remove_temp(file_2);
		REQUIRE( values.size() == 4 );
		CHECK( values[3] == "1" );
	}

	// can_extend is a dry run of plan_update: it must decide realizability
	// without touching the interpreter. build_inputs/build_outputs used to
	// write their continuity bookkeeping (input_stream_sources /
	// output_stream_sources) onto `this` even when their result was only
	// ever a candidate plan, so a candidate that routed a variable through
	// a different file left that file id behind -- corrupting the record
	// a later, real update() consults to decide whether it may keep
	// reading its actual, unrelated file from its current position.
	TEST_CASE("can_extend leaves file input stream continuity untouched for a later update") {
		std::string file_a = random_file(".in");
		std::string file_b = random_file(".in");
		{
			std::ofstream f(file_a);
			f << "o1[t] = 1.\n" << "o2[t] = 1.\n" << "o3[t] = 1.\n";
		}
		{
			std::ofstream f(file_b);
			f << "z1[t] = 1.\n" << "z2[t] = 1.\n" << "z3[t] = 1.\n";
		}
		tref spec = spec_or_fail("u[t] = i1[t].");
		io_context<node_t> ctx;
		tref i1_var = ctx.add_input_file("i1", tau_type_id<node_t>(), file_a);
		htref i1_h = tree<node_t>::geth(i1_var);
		auto maybe_i = interpreter<node_t>::make_interpreter(spec, ctx);
		REQUIRE( maybe_i.has_value() );
		auto& i = maybe_i.value();

		// Consume line 1 of file_a, so i1's live stream sits mid-file.
		// write() is private (nothing here needs the output on a real
		// stream), so the produced value is read straight off step()'s
		// own assignment instead.
		auto step1 = i.step();
		REQUIRE( step1.has_value() );
		REQUIRE( step1.value().first.has_value() );
		REQUIRE( step1.value().first.value().size() == 1 );
		std::string u1 = tree<node_t>::get(
			step1.value().first.value().begin()->second).to_str();
		CHECK( u1.find("o1") != std::string::npos );

		// A strengthening of the running part itself (mirrors
		// [IAX-PWR-06]'s proven-compatible "always x = <same value>"
		// shape) -- reaches plan_update's build_inputs/build_outputs
		// for i1, exactly where the corrupting write used to happen.
		auto psi_r = api<node_t>::get_formula("always u[t]:tau = i1[t]:tau");
		REQUIRE( psi_r.has_value() );
		tref psi = psi_r.value();
		REQUIRE( psi != nullptr );

		// Simulate a candidate that would route i1 through file_b: point
		// ctx at it, ask can_extend, then put the real binding back --
		// mirroring a caller trying alternatives before committing one.
		i.ctx.inputs[i1_h] = dict(file_b);
		(void)i.can_extend(psi);
		i.ctx.inputs[i1_h] = dict(file_a);

		// The real update must still recognize file_a as unchanged and
		// keep reading it from line 2, not reopen it at line 1.
		auto update_r = i.update(psi);
		REQUIRE( update_r.has_value() );
		REQUIRE( update_r.value() );
		auto step2 = i.step();
		REQUIRE( step2.has_value() );
		REQUIRE( step2.value().first.has_value() );
		REQUIRE( step2.value().first.value().size() == 1 );
		std::string u2 = tree<node_t>::get(
			step2.value().first.value().begin()->second).to_str();

		maybe_i = result<interpreter<node_t>>{};
		ctx = io_context<node_t>{};
		remove_temp(file_a);
		remove_temp(file_b);
		CHECK( u2.find("o2") != std::string::npos );
	}

	// The end of an input file is the end of the run, the same quiet stop
	// the console and vector streams give: the step waits for input and
	// reports no read failure.
	TEST_CASE("the end of an input file ends the run without an io error") {
		std::string in_file = random_file(".in");
		{
			std::ofstream f(in_file);
			f << "T.\n";
		}
		tref spec = spec_or_fail("o1[t] = i1[t].");
		io_context<node_t> ctx;
		ctx.add_input_file("i1", tau_type_id<node_t>(), in_file);
		ctx.add_output("o1", tau_type_id<node_t>(),
			std::make_shared<vector_output_stream>());
		auto maybe_i = interpreter<node_t>::make_interpreter(spec, ctx);
		REQUIRE( maybe_i.has_value() );
		auto& i = maybe_i.value();
		auto step1 = i.step();
		REQUIRE( step1.has_value() );
		auto step2 = i.step();
		const bool has_value = step2.has_value();
		const bool awaiting = step_awaiting_input(step2.report());
		const bool io_error = report_has_code(step2.report(), code::io_error);
		maybe_i = result<interpreter<node_t>>{};
		ctx = io_context<node_t>{};
		remove_temp(in_file);
		CHECK( !has_value );
		CHECK( awaiting );
		CHECK( !io_error );
	}

	// The tuple streams of an ADT group share one physical stream; an
	// accepted revision rebuilds the stream maps, and that physical stream
	// (with its position) must carry over, both for a file declared in the
	// spec and for a caller-supplied stream.
	TEST_CASE("revision keeps a tuple file stream's position and content") {
		std::string pt_in = random_file(".in");
		std::string pt_out = random_file(".out");
		std::string upd_in = random_file(".in");
		{
			std::ofstream f(pt_in);
			f << "{ a: \"0\", b: \"1\" }\n" << "{ a: \"1\", b: \"0\" }\n"
				<< "{ a: \"1\", b: \"1\" }\n";
		}
		{
			std::ofstream f(upd_in);
			f << "T.\n" << "always o2[t] = 1.\n" << "T.\n";
		}
		io_context<node_t> ctx;
		std::string sample = "type Point = {a: sbf, b: sbf}.\n"
			"p:Point := in file(\"" + pt_in + "\").\n"
			"q:Point := out file(\"" + pt_out + "\").\n"
			"i1 : tau := in file(\"" + upd_in + "\").\n"
			"always (q[t] = p[t] && u[t] = i1[t]).";
		tref parsed = tau::get(sample, { .context = &ctx }).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		tref spec = get_nso_rr<node_t>(ctx, parsed).value().main->get();
		auto maybe_i = run<node_t>(spec, ctx, 3);
		CHECK( maybe_i.has_value() );
		std::vector<std::string> lines;
		{
			std::ifstream f(pt_out);
			for (std::string l; std::getline(f, l);)
				if (!l.empty()) lines.push_back(l);
		}
		maybe_i = result<interpreter<node_t>>{};
		ctx = io_context<node_t>{};
		remove_temp(pt_in);
		remove_temp(pt_out);
		remove_temp(upd_in);
		REQUIRE( lines.size() == 3 );
		CHECK( lines[0] == "{ a: \"0\", b: \"1\" }" );
		CHECK( lines[1] == "{ a: \"1\", b: \"0\" }" );
		CHECK( lines[2] == "{ a: \"1\", b: \"1\" }" );
	}

	TEST_CASE("revision keeps a caller-supplied tuple stream's position") {
		io_context<node_t> ctx;
		tref parsed = tau::get(
			"type Point = {a: sbf, b: sbf}. "
			"p:Point := in console. q:Point := out console. "
			"always (q[t] = p[t] && u[t] = i1[t]).",
			{ .context = &ctx }).value_or(nullptr);
		REQUIRE( parsed != nullptr );
		strings p_values = {
			"{ a: \"0\", b: \"1\" }",
			"{ a: \"1\", b: \"0\" }",
			"{ a: \"1\", b: \"1\" }"
		};
		ctx.add_input("p", tau_type_id<node_t>(),
			std::make_shared<vector_input_stream>(p_values));
		auto q = std::make_shared<vector_output_stream>();
		ctx.add_output("q", tau_type_id<node_t>(), q);
		ctx.add_input("i1", tau_type_id<node_t>(),
			std::make_shared<vector_input_stream>(
				strings{ "T.", "always o2[t] = 1.", "T." }));
		ctx.add_output("u", tau_type_id<node_t>(),
			std::make_shared<vector_output_stream>());
		tref spec = get_nso_rr<node_t>(ctx, parsed).value().main->get();
		auto maybe_i = run<node_t>(spec, ctx, 3);
		CHECK( maybe_i.has_value() );
		CHECK( q->get_values() == p_values );
	}
}

TEST_SUITE("Execution") {

	// Pins on printed formulas must be order-insensitive
	// (values_match_mod_and_or compares trees modulo AND/OR order),
	// never a single exact string, whenever the printed
	// formula conjoins two or more commutative parts. Parser
	// regeneration (`./dev regen`) renumbers grammar nonterminals
	// globally, which can change subtree interning order and flip which
	// order commutative conjuncts print in -- confirmed by bisection
	// against commit 8f1a74c1 (2026-08-18): HEAD src rebuilt against the
	// OLD pinned parser generator passes these cases unchanged, while
	// HEAD src rebuilt against the regenerated (HEAD) parser fails them
	// deterministically on conjunct order alone. This is not a defect in
	// interpreter.tmpl.h; it is a property of the parser's subtree
	// interning that these tests must tolerate.

	// The values of u are compared by values_match_normalized: either
	// spelling of an update matches, a different update does not.
	TEST_CASE("the comparison of updates reads both spellings of one") {
		CHECK( values_match_normalized({ "always o1[t]:tau' = 0" },
			{ "always o1[t]:tau = 1" }) );
		CHECK( values_match_normalized({ "F", "always o1[-1]:tau = 1" },
			{ "F", "always o1[-1]:tau' = 0" }) );
		CHECK_FALSE( values_match_normalized({ "always o1[t]:tau = 0" },
			{ "always o1[t]:tau = 1" }) );
		CHECK_FALSE( values_match_normalized({ "F" }, { "F", "F" }) );
	}

	TEST_CASE("o1[t] = i1[t]") {
		auto spec = spec_or_fail("always (o1[t] = i1[t]).");
		io_context<node_t> ctx;
		strings i1_values = {"<:x> = 0", "<:y> = 0", "<:z> = 0"};
		ctx.add_input( "i1", tau_type_id<node_t>(), std::make_shared<vector_input_stream>(i1_values));
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		auto maybe_i = run<node_t>(spec, ctx, 3);
		CHECK( maybe_i.has_value() );
		auto o1_values = o1->get_values();
		CHECK( o1_values == i1_values );
	}

	// The run keeps the text of each input that names a constant, for the
	// order of the values of its updates. An input read again at every
	// step used to add one entry per step, so the list (and the scan of
	// every update over it) grew with the length of the run.
	TEST_CASE("an input read again at every step is kept once") {
		auto spec = spec_or_fail("always o1[t] = i1[t].");
		io_context<node_t> ctx;
		strings i1_values(6, "<:x> = 0");
		ctx.add_input( "i1", tau_type_id<node_t>(), std::make_shared<vector_input_stream>(i1_values));
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		auto maybe_i = run<node_t>(spec, ctx, 6);
		REQUIRE( maybe_i.has_value() );
		CHECK( maybe_i.value().run_input_texts_size() == 1 );
	}

	// control: inputs that differ are all kept, in the order they came
	TEST_CASE("different inputs are each kept") {
		auto spec = spec_or_fail("always o1[t] = i1[t].");
		io_context<node_t> ctx;
		strings i1_values = {"<:x> = 0", "<:y> = 0", "<:z> = 0"};
		ctx.add_input( "i1", tau_type_id<node_t>(), std::make_shared<vector_input_stream>(i1_values));
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		auto maybe_i = run<node_t>(spec, ctx, 3);
		REQUIRE( maybe_i.has_value() );
		CHECK( maybe_i.value().run_input_texts_size() == 3 );
	}

	// The update holds from step 2, its step 0, where o1[0] = 1 starts the
	// sequence; [t > 0] keeps the recurrence from reading the step before.
	TEST_CASE("u[t] = i1[t]: dec_seq") {
		auto spec = spec_or_fail("always (u[t] = i1[t]).");
		strings i1_values = {
			"F", "always (([t > 0] -> o1[t] = o1[t-1]&i2[t]) && o1[0] = 1)",
			"F", "F", "F", "F"
		};
		strings i2_values = {
			"<:x> = 0", "<:y> = 0", "<:z> = 0"
		};
		strings u_expected = {
			"F",
			"always (([t > 0] -> o1[t]:tau = o1[t-1]:tau i2[t]:tau) "
			"&& o1[0]:tau = 1)",
			"F", "F", "F", "F"
		};
		std::vector<strings> o1_expected = {
			{ "T" }, { "<:x> = 0" },
			{
				"<:y> = 0 && <:x> = 0",
				"<:x> = 0 && <:y> = 0",
			},
			{
				"<:y> = 0 && <:z> = 0 && <:x> = 0",
				"<:z> = 0 && <:x> = 0 && <:y> = 0",
				"<:x> = 0 && <:z> = 0 && <:y> = 0",
				"<:x> = 0 && <:y> = 0 && <:z> = 0",
				"<:y> = 0 && <:x> = 0 && <:z> = 0",
			}
		};
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto i2 = std::make_shared<vector_input_stream>(i2_values);
		auto o1 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_input( "i2", tau_type_id<node_t>(), i2);
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("u", tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 6);
		CHECK( maybe_i.has_value() );
		auto o1_values = o1->get_values();
		CHECK( values_match_mod_and_or(o1_values, o1_expected) );
		auto u_values = u->get_values();
		CHECK( values_match_normalized(u_values, u_expected) );
	}

	TEST_CASE("u[t] = i1[t]: negative_rel_pos") {
		auto spec = spec_or_fail(
			"always (u[t] = i1[t] && o1[2] = { <:x> = 0 } && o2[1] = { <:y> = 0 }).");
		strings i1_values = {
			"F", "F", "always o3[t] = o1[-1] & o2[-2]", "F", "F"
		};
		std::vector<strings> u_expected = {
			{ "F" }, { "F" }, {
				"always o3[t]:tau = o1[-1]:tau o2[-2]:tau",
				"always o3[t]:tau = o2[-2]:tau o1[-1]:tau",
			}, { "F" }, { "F" }
		};
		// A block that reads only constants is 1 or 0 by their values (one
		// value of a constant in the whole formula): o1[2] = { <:x> = 0 }
		// is a condition on x, the run takes x := 0 and y := 0 (the least
		// values), and both blocks are 1. On devel o3 was the block
		// `<:y> = 0 && <:x> = 0`, each constant read apart from the run.
		std::vector<strings> o3_expected = { { "T" }, { "T" } };
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto o3 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_output("o3", tau_type_id<node_t>(), o3);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 5);
		CHECK( maybe_i.has_value() );
		auto o3_values = o3->get_values();
		std::stringstream o3_text;
		for (const auto& v : o3_values) o3_text << v << " | ";
		INFO("o3: " << o3_text.str());
		CHECK( values_match_mod_and_or(o3_values, o3_expected) );
		auto u_values = u->get_values();
		CHECK( values_match_mod_and_or(u_values, u_expected) );
	}

	TEST_CASE("u[t] = i1[t]: 2_clauses") {
		auto spec = spec_or_fail("always (u[t] = i1[t] && o2[t] = 0).");
		strings i1_values = {
			"(G o2[-1] = 1) || (G o3[t] = 1)", "F", "F", "F"
		};
		strings u_expected = {
			"always o2[-1]:tau = 1 || always o3[t]:tau = 1", "F", "F", "F"
		};
		strings o2_expected = {
			"F", "F", "F", "F",
		};
		strings o3_expected = {
			"T", "T", "T"
		};
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto o2 = std::make_shared<vector_output_stream>();
		auto o3 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_output("o2", tau_type_id<node_t>(), o2);
		ctx.add_output("o3", tau_type_id<node_t>(), o3);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 4);
		CHECK( maybe_i.has_value() );
		auto o2_values = o2->get_values();
		CHECK( o2_values == o2_expected );
		auto o3_values = o3->get_values();
		CHECK( o3_values == o3_expected );
		auto u_values = u->get_values();
		CHECK( values_match_normalized(u_values, u_expected) );
	}

	TEST_CASE("u[t] = i1[t]: history_unsat") {
		auto spec = spec_or_fail("always (u[t] = i1[t] && o1[t] = 0).");
		strings i1_values = {
			"F", "o1[-1] = 1", "F", "F"
		};
		strings u_expected = {
			"F", "always o1[-1]:tau = 1", "F", "F"
		};
		strings o1_expected = {
			"F", "F", "F", "F",
		};
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto o1 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 4);
		CHECK( maybe_i.has_value() );
		auto o1_values = o1->get_values();
		CHECK( o1_values == o1_expected );
		auto u_values = u->get_values();
		CHECK( values_match_normalized(u_values, u_expected) );
	}

	TEST_CASE("u[t] = i1[t]: spec_replace") {
		auto spec = spec_or_fail("always (u[t] = i1[t] && o1[t] = 0).");
		strings i1_values = {
			"F", "always o1[t] = 1", "F", "F"
		};
		strings u_expected = {
			"F", "always o1[t]:tau = 1", "F", "F"
		};
		strings o1_expected = {
			"F", "F", "T", "T",
		};
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto o1 = std::make_shared<vector_output_stream>();
		auto u = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		ctx.add_input("this", tau_type_id<node_t>(), std::make_shared<console_input_stream>());
		auto maybe_i = run<node_t>(spec, ctx, 4);
		CHECK( maybe_i.has_value() );
		auto o1_values = o1->get_values();
		CHECK( o1_values == o1_expected );
		auto u_values = u->get_values();
		CHECK( values_match_normalized(u_values, u_expected) );
	}

	// An update bridging two previously independent spec parts merges them;
	// the merged part's continuation must be recomputed, not conjoined from
	// the parts' continuations.
	//
	// u's printed conjunct order ("o2 && o3" vs "o3 && o2") depends on
	// parser subtree interning order -- see the order-insensitivity note
	// at the top of this suite (8f1a74c1 bisection) -- so order is
	// absorbed by values_match_mod_and_or instead of pinned.
	TEST_CASE("u[t] = i1[t]: merge_parts") {
		auto spec = spec_or_fail(
			"always (u[t] = i1[t] && o2[t] = 0 && o3[t] = 0).");
		strings i1_values = {
			"F", "always (o2[t] = 0 && o3[t] = 0)", "F", "F"
		};
		std::vector<strings> u_expected = {
			{ "F" }, {
				"always (o3[t]:tau = 0 && o2[t]:tau = 0)",
				"always (o2[t]:tau = 0 && o3[t]:tau = 0)",
			}, { "F" }, { "F" }
		};
		strings o2_expected = { "F", "F", "F", "F" };
		strings o3_expected = { "F", "F", "F", "F" };
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto o2 = std::make_shared<vector_output_stream>();
		auto o3 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_output("o2", tau_type_id<node_t>(), o2);
		ctx.add_output("o3", tau_type_id<node_t>(), o3);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 4);
		CHECK( maybe_i.has_value() );
		CHECK( o2->get_values() == o2_expected );
		CHECK( o3->get_values() == o3_expected );
		auto u_values = u->get_values();
		CHECK( values_match_mod_and_or(u_values, u_expected) );
	}

	// An update already implied by the running spec must leave the spec
	// unchanged and keep behaving identically afterwards.
	TEST_CASE("u[t] = i1[t]: implied_update") {
		auto spec = spec_or_fail("always (u[t] = i1[t] && o1[t] = 0).");
		strings i1_values = {
			"F", "always o1[t] = 0", "F", "F"
		};
		strings u_expected = {
			"F", "always o1[t]:tau = 0", "F", "F"
		};
		strings o1_expected = {
			"F", "F", "F", "F",
		};
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto o1 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 4);
		CHECK( maybe_i.has_value() );
		auto o1_values = o1->get_values();
		CHECK( o1_values == o1_expected );
		auto u_values = u->get_values();
		CHECK( values_match_normalized(u_values, u_expected) );
	}

	struct sbf_update_run {
		strings o0;
		size_t spec_revision = 0;
		std::string spec;
		bool has_error = true;
		std::string warnings;
	};

	// Runs "o0 = i0' & i1'" under an update stream u: step 0 delivers
	// update, steps 1 and 2 deliver F, i0 and i1 keep the given values.
	static sbf_update_run run_sbf_update(const std::string& update,
		const std::string& i0, const std::string& i1)
	{
		auto spec = spec_or_fail("always (u[t]:tau = i2[t]:tau "
			"&& o0[t]:sbf = (i0[t]:sbf' & i1[t]:sbf')).");
		io_context<node_t> ctx;
		ctx.add_input("i0", sbf_type_id<node_t>(),
			std::make_shared<vector_input_stream>(strings{ i0, i0, i0 }));
		ctx.add_input("i1", sbf_type_id<node_t>(),
			std::make_shared<vector_input_stream>(strings{ i1, i1, i1 }));
		ctx.add_input("i2", tau_type_id<node_t>(),
			std::make_shared<vector_input_stream>(
				strings{ update, "F", "F" }));
		auto o0 = std::make_shared<vector_output_stream>();
		ctx.add_output("o0", sbf_type_id<node_t>(), o0);
		ctx.add_output("u", tau_type_id<node_t>(),
			std::make_shared<vector_output_stream>());
		auto maybe_i = run<node_t>(spec, ctx, 3);
		REQUIRE( maybe_i.has_value() );
		sbf_update_run res;
		res.o0 = o0->get_values();
		res.spec_revision = api<node_t>::spec_revision(maybe_i.value());
		res.spec = maybe_i.value().current_spec();
		res.has_error = maybe_i.report().has_error();
		std::ostringstream warnings;
		maybe_i.report().print(idni::diagnostics::sinks{
			.error = {}, .warning = &warnings, .info = {} },
			term::colors(false));
		// An update with no future operator is warned about
		// (warn_implicit_always); the cases compare the other warnings.
		std::istringstream lines(warnings.str());
		for (std::string line; std::getline(lines, line); )
			if (line.find("no future temporal operator")
				== std::string::npos) res.warnings += line + "\n";
		return res;
	}

	// An update that differs from the spec only for some input values is
	// not implied by it: the revised relation must take over (#210).
	TEST_CASE("u[t] = i1[t]: input_dependent_update") {
		const std::string update = "always o0[t]:sbf = i1[t]:sbf'";
		const std::string original = run_sbf_update("F", "1", "0").spec;
		// o0 = i0' & i1' at the delivery step, o0 = i1' afterwards
		const std::vector<std::pair<strings, strings>> cases = {
			{ { "0", "0" }, { "1", "1", "1" } },
			{ { "1", "0" }, { "0", "1", "1" } },
			{ { "0", "1" }, { "0", "0", "0" } },
			{ { "1", "1" }, { "0", "0", "0" } },
		};
		for (const auto& [in, o0_expected] : cases) {
			const std::string inputs = "i0 = " + in[0] + ", i1 = " + in[1];
			INFO( inputs );
			auto res = run_sbf_update(update, in[0], in[1]);
			CHECK( res.o0 == o0_expected );
			CHECK( res.spec_revision == 1 );
			CHECK( res.spec != original );
			// The conjunction of the old and the new relation is kept
			// as a conditional alternative: the executability check
			// rejects it at delivery, and it loses to the update at
			// each step where the inputs tell the relations apart.
			// Keeping it is no failure, and a step that lost it found
			// its values all the same, so both go to the debug log only.
			CHECK_FALSE( res.has_error );
			CHECK( res.warnings.empty() );
		}
	}

	// An update implied on every trace keeps the old relation and leaves
	// the spec as it was.
	TEST_CASE("u[t] = i1[t]: input_dependent_implied_update") {
		const std::string update = "always o0[t]:sbf & i1[t]:sbf = 0";
		const std::string original = run_sbf_update("F", "1", "0").spec;
		const std::vector<std::pair<strings, strings>> cases = {
			{ { "0", "0" }, { "1", "1", "1" } },
			{ { "1", "0" }, { "0", "0", "0" } },
			{ { "0", "1" }, { "0", "0", "0" } },
			{ { "1", "1" }, { "0", "0", "0" } },
		};
		for (const auto& [in, o0_expected] : cases) {
			const std::string inputs = "i0 = " + in[0] + ", i1 = " + in[1];
			INFO( inputs );
			auto res = run_sbf_update(update, in[0], in[1]);
			CHECK( res.o0 == o0_expected );
			CHECK( res.spec == original );
			CHECK_FALSE( res.has_error );
			CHECK( res.warnings.empty() );
		}
	}

	// A conflicting update against a lookback-carrying spec drives the
	// ¬∃-fallback with a shifted output instance in scope; only the
	// current-time o1[t] may be quantified there, never o1[t-1] or the u
	// stream itself.
	TEST_CASE("u[t] = i1[t]: lookback_fallback") {
		auto spec = spec_or_fail(
			"always (u[t] = i1[t] && o1[t] = o1[t-1] && o1[0] = 0).");
		strings i1_values = {
			"F", "always o1[t] = 1", "F", "F"
		};
		// The spec starts at its lookback and reads i1 from step 1 on,
		// so the update is written at step 2 and holds from step 3, where
		// the running o1[t] = o1[t-1] gives way: o1[2] is F.
		strings u_expected = {
			"F", "F", "always o1[t]:tau = 1", "F"
		};
		strings o1_expected = {
			"F", "F", "F", "T",
		};
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto o1 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 4);
		CHECK( maybe_i.has_value() );
		auto o1_values = o1->get_values();
		CHECK( o1_values == o1_expected );
		auto u_values = u->get_values();
		CHECK( values_match_normalized(u_values, u_expected) );
	}

	// An update with no always part: the running always-spec contradicts the
	// sometimes clause, so revision discards the spec and keeps the clause
	// (pointwise_revision's upd_always == nullptr arm).
	TEST_CASE("u[t] = i1[t]: sometimes_update") {
		auto spec = spec_or_fail("always (u[t] = i1[t] && o1[t] = 0).");
		strings i1_values = {
			"F", "F o1[t] = 1", "F", "F"
		};
		strings u_expected = {
			"F", "F o1[t]:tau = 1", "F", "F"
		};
		// The sometimes clause is discharged at step 2 (o1 = T), after
		// which o1 is unconstrained and solves to 0.
		strings o1_expected = {
			"F", "F", "T", "F",
		};
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto o1 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 4);
		CHECK( maybe_i.has_value() );
		auto o1_values = o1->get_values();
		CHECK( o1_values == o1_expected );
		auto u_values = u->get_values();
		CHECK( values_match_normalized(u_values, u_expected) );
	}

	TEST_CASE("this_stream") {
		auto spec = spec_or_fail("always (u[t] = i1[t] && this[t] = o1[t]).");
		strings i1_values = {
			"always o2[t] = 0", "F", "always o3[t] = 0", "F"
		};
		strings u_expected = {
			"always o2[t]:tau = 0", "F", "always o3[t]:tau = 0", "F"
		};
		// One shape per position is enough: values_match_mod_and_or
		// compares trees modulo AND/OR order.
		std::vector<strings> o1_expected = {
			{ "always (o1[t]:tau = this[t]:tau && u[t]:tau = i1[t]:tau)" },
			{ "always (o1[t]:tau = this[t]:tau && u[t]:tau = i1[t]:tau && o2[t]:tau = 0)" },
			{ "always (o1[t]:tau = this[t]:tau && u[t]:tau = i1[t]:tau && o2[t]:tau = 0)" },
			{ "always (o1[t]:tau = this[t]:tau && u[t]:tau = i1[t]:tau && o2[t]:tau = 0 && o3[t]:tau = 0)" },
		};
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto o1 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 4);
		CHECK( maybe_i.has_value() );
		auto o1_values = o1->get_values();
		CHECK( values_match_mod_and_or(o1_values, o1_expected) );
		auto u_values = u->get_values();
		CHECK( values_match_normalized(u_values, u_expected) );
	}

	// An update bridging two parts that BOTH already carry a fallback
	// alternative (from earlier input-conflicting updates) merges them via
	// the cross product of their alternative lists, deduplicated -- the
	// `merged`/`seen` block of interpreter::update. Each update bounds o2 or o3
	// by i4 where the rule before bounds it by i2 or i3: `o2 = 0` alone would
	// leave one alternative, since it says all of `i2 & o2' = 0 && o2 = 0`
	// wherever that has a solution.
	TEST_CASE("u[t] = i1[t]: merge_parts_with_alternatives") {
		// the alternatives are the subject
		alternatives_only guard;
		auto spec = spec_or_fail("always (u[t] = i1[t]"
			" && i2[t] & o2[t]' = 0 && i3[t] & o3[t]' = 0).");
		strings i1_values = { "F", "always i4[t] & o2[t] = 0",
			"always i4[t] & o3[t] = 0", "always o2[t] = o3[t]", "F" };
		strings i2_values = { "F", "F", "F", "F", "F" };
		strings i3_values = { "F", "F", "F", "F", "F" };
		strings i4_values = { "T", "T", "T", "T", "T" };
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto i2 = std::make_shared<vector_input_stream>(i2_values);
		auto i3 = std::make_shared<vector_input_stream>(i3_values);
		auto i4 = std::make_shared<vector_input_stream>(i4_values);
		auto o2 = std::make_shared<vector_output_stream>();
		auto o3 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_input( "i2", tau_type_id<node_t>(), i2);
		ctx.add_input( "i3", tau_type_id<node_t>(), i3);
		ctx.add_input( "i4", tau_type_id<node_t>(), i4);
		ctx.add_output("o2", tau_type_id<node_t>(), o2);
		ctx.add_output("o3", tau_type_id<node_t>(), o3);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 5);
		REQUIRE( maybe_i.has_value() );
		strings all_f = { "F", "F", "F", "F", "F" };
		CHECK( o2->get_values() == all_f );
		CHECK( o3->get_values() == all_f );
		// each accepted update echoes on u
		auto u_values = u->get_values();
		REQUIRE( u_values.size() == 5 );
		CHECK( matches_wff_str_mod_and_or(u_values[1],
			"always i4[t]:tau & o2[t]:tau = 0") );
		CHECK( matches_wff_str_mod_and_or(u_values[2],
			"always i4[t]:tau & o3[t]:tau = 0") );
		CHECK( matches_wff_str_mod_and_or(u_values[3],
			"always o2[t]:tau = o3[t]:tau") );
		// the o2 and o3 parts (2 alternatives each) merged into one part
		// holding the 2x2 cross product of their alternatives
		const auto& parts = maybe_i.value().original_spec;
		REQUIRE( parts.size() == 2 );
		size_t max_alts = 0;
		for (const auto& [alts, _] : parts)
			max_alts = std::max(max_alts, alts.size());
		CHECK( max_alts == 4 );
	}

	// I1 (factored spec storage): an update that conflicts with the spec
	// for SOME inputs only (the plain-conjunction sat check treats inputs
	// universally) appends the update clause as a last-resort alternative
	// instead of embedding the guarded ¬∃outs.(S∧U) ∨ (S∧U) disjunction
	// into one stored formula. The stored alternatives must stay
	// quantifier-free (no embedded guard), the strong S∧U alternative must
	// fire when the inputs allow it and the update-only alternative when
	// they do not.
	TEST_CASE("u[t] = i1[t]: factored_fallback_storage") {
		// the alternatives are the subject
		alternatives_only guard;
		auto spec = spec_or_fail("always (u[t] = i1[t] && i2[t] & o1[t]' = 0).");
		strings i1_values = { "F", "always i3[t] & o1[t] = 0", "F", "F" };
		strings i2_values = { "F", "F", "T", "F" };
		strings i3_values = { "T", "T", "T", "T" };
		// Pre-update o1 covers i2; post-update the S∧U alternative
		// (i2 <= o1 && i3 & o1 = 0) fires at step 3 (i2 = F) and the
		// update-only alternative (i3 & o1 = 0) at step 2 (i2 = T).
		strings o1_expected = { "F", "F", "F", "F" };
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto i2 = std::make_shared<vector_input_stream>(i2_values);
		auto i3 = std::make_shared<vector_input_stream>(i3_values);
		auto o1 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_input( "i2", tau_type_id<node_t>(), i2);
		ctx.add_input( "i3", tau_type_id<node_t>(), i3);
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 4);
		CHECK( maybe_i.has_value() );
		CHECK( o1->get_values() == o1_expected );
		size_t max_alts = 0;
		bool has_quantifier = false;
		for (const auto& [alts, _] : maybe_i.value().original_spec) {
			max_alts = std::max(max_alts, alts.size());
			for (const auto& h : alts)
				if (tau::get(h->get()).find_top(
						is<node_t, tau::wff_ex>)
					|| tau::get(h->get()).find_top(
						is<node_t, tau::wff_all>))
					has_quantifier = true;
		}
		CHECK( max_alts >= 2 );
		CHECK( !has_quantifier );
	}

	// I1: repeated input-conflicting updates keep the stored specification
	// bounded -- per-part alternatives grow by at most one per update and
	// dead or duplicate alternatives are dropped, where the old
	// guarded-disjunction embedding doubled the stored formula on every
	// conflicting update.
	TEST_CASE("u[t] = i1[t]: additive_revision_growth") {
		auto spec = spec_or_fail("always (u[t] = i1[t] && o1[t] = i2[t]).");
		strings i1_values = { "F", "always o1[t] = 1", "F", "always o1[t] = i2[t]'",
			"F", "always o1[t] = 1", "F", "F" };
		strings i2_values = { "F", "F", "T", "F", "F", "T", "F", "F" };
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto i2 = std::make_shared<vector_input_stream>(i2_values);
		auto o1 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_input( "i2", tau_type_id<node_t>(), i2);
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 8);
		CHECK( maybe_i.has_value() );
		CHECK( o1->get_values().size() == 8 );
		size_t spec_size = 0;
		for (const auto& [alts, _] : maybe_i.value().original_spec) {
			CHECK( alts.size() <= 3 );
			for (const auto& h : alts)
				spec_size += tau::get(h->get()).to_str().size();
		}
		CHECK( spec_size < 1000 );
	}

	// Every preference tier of a revised part is kept: no option drops
	// one, since a dropped tier makes the run play another program. On
	// this conflicting-update workload one update clause appends a
	// last-resort alternative (1 -> 2), the next one is revised with both
	// and with the guards after them, and the run keeps them through its
	// eight steps.
	TEST_CASE("u[t] = i1[t]: every revision alternative is kept") {
		// the alternatives are the subject
		alternatives_only guard;
		auto spec = spec_or_fail("always (u[t] = i1[t] && i2[t] & o1[t]' = 0).");
		strings i1_values = { "F", "always i3[t] & o1[t] = 0", "F",
			"always i3[t] & o1[t] = i3[t] & i2[t]'",
			"F", "always i3[t] & o1[t] = 0", "F", "F" };
		strings i2_values = { "F", "F", "T", "F", "F", "T", "F", "F" };
		strings i3_values = { "T", "T", "T", "T", "T", "T", "T", "T" };
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto i2 = std::make_shared<vector_input_stream>(i2_values);
		auto i3 = std::make_shared<vector_input_stream>(i3_values);
		auto o1 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_input( "i2", tau_type_id<node_t>(), i2);
		ctx.add_input( "i3", tau_type_id<node_t>(), i3);
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 8);
		REQUIRE( maybe_i.has_value() );
		CHECK( o1->get_values().size() == 8 );
		size_t max_alts = 0;
		for (const auto& [alts, _] : maybe_i.value().original_spec)
			max_alts = std::max(max_alts, alts.size());
		CHECK( max_alts >= 2 );
	}

	// The gc knobs must never change observable behavior: an
	// aggressive sweep-every-step configuration and a disabled gc must
	// produce identical streams (I/gc review; knobs runtime-set per the
	// runtime-not-hardcoded policy).
	TEST_CASE("gc knobs preserve semantics") {
		// RAII restore: run_with's REQUIRE can throw past a trailing
		// plain-assignment restore, leaking both knobs into every
		// later case -- restore unconditionally in ~dtor instead.
		struct gc_guard {
			size_t saved_min = interpreter<node_t>::gc_min_size;
			double saved_gf = interpreter<node_t>::gc_growth_factor;
			~gc_guard() {
				interpreter<node_t>::gc_min_size = saved_min;
				interpreter<node_t>::gc_growth_factor = saved_gf;
			}
		} guard;
		auto run_with = [&](size_t min_sz, double growth) {
			interpreter<node_t>::gc_min_size = min_sz;
			interpreter<node_t>::gc_growth_factor = growth;
			auto spec = spec_or_fail(
				"always (u[t] = i1[t] && o1[t] = 0).");
			strings i1_values = { "F", "always o1[t] = 0", "F", "F" };
			io_context<node_t> ctx;
			auto i1 = std::make_shared<vector_input_stream>(
				i1_values);
			auto o1 = std::make_shared<vector_output_stream>();
			auto u  = std::make_shared<vector_output_stream>();
			ctx.add_input( "i1", tau_type_id<node_t>(), i1);
			ctx.add_output("o1", tau_type_id<node_t>(), o1);
			ctx.add_output("u",  tau_type_id<node_t>(), u);
			auto maybe_i = run<node_t>(spec, ctx, 4);
			REQUIRE( maybe_i.has_value() );
			return std::pair{ o1->get_values(), u->get_values() };
		};
		auto aggressive = run_with(1, 0.1);   // sweep on every step
		auto disabled   = run_with(1, 0.0);   // gc off entirely
		CHECK( aggressive.first  == disabled.first );
		CHECK( aggressive.second == disabled.second );
	}

	// interpreter.tmpl.h:1203-1222 -- stream-collection rejection. The
	// revised specification is built from the whole current_spec
	// (original parts plus the new update partition), and BEFORE it is
	// committed, update() collects every output/input stream referenced
	// by it. collect_output_streams (interpreter.tmpl.h:1826-1860)
	// rejects a variable whose ba_type is still 0 -- unlike "o1", which
	// is already registered on ctx as an output stream (and therefore
	// carries an established tau type), "o9" is never registered at
	// all, so its io_var stays untyped when the update value is parsed
	// and the collection step fails with "No update performed: stream
	// collection failed" before ubt_ctn/original_spec/output_partition
	// are swapped in. We do not pin down the exact echoed string on the
	// u stream for the rejected step (its shape depends on how far the
	// untyped-variable formula gets normalized before rejection is
	// detected); what the B1 guard actually promises, and what we can
	// assert robustly, is that a failed collection leaves the committed
	// specification completely untouched: every part still holds
	// exactly the single alternative it was constructed with, and o1
	// keeps solving to its original forced value throughout.
	TEST_CASE("u[t] = i1[t]: stream_collection_rejection") {
		auto spec = spec_or_fail("always (u[t] = i1[t] && o1[t] = 0).");
		strings i1_values = { "F", "always o9[t] = 0", "F", "F" };
		strings o1_expected = { "F", "F", "F", "F" };
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto o1 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 4);
		CHECK( maybe_i.has_value() );
		CHECK( o1->get_values() == o1_expected );
		for (const auto& [alts, _] : maybe_i.value().original_spec)
			CHECK( alts.size() == 1 );
	}

	// interpreter.tmpl.h:1335-1348 -- the !any_always arm. The
	// "sometimes_update" case above (:295) already drives the B8
	// fallback (upd_always == nullptr, plain conjunction unsat) that
	// discards the accumulated always-spec and stores just the bare
	// sometimes clause as the part's only alternative -- an
	// alternative with no always body. A SECOND update fed while that
	// sometimes-only alternative is still the stored spec makes
	// any_always false for every alternative on this part, taking the
	// !any_always branch: since n == 1 the loop runs exactly once,
	// conjoining the new clause with the old alternative's own
	// sometimes clauses when compatible (with_spec_sometimes) instead
	// of appending a second, growing entry. The new update
	// ("o1[t] = 1") is compatible with the retained "sometimes
	// o1[t] = 1" clause, so the part ends up with exactly one
	// alternative -- a clean replacement, not accumulation.
	TEST_CASE("u[t] = i1[t]: not_any_always_replacement") {
		auto spec = spec_or_fail("always (u[t] = i1[t] && o1[t] = 0).");
		strings i1_values = {
			"F", "F o1[t] = 1", "F", "always o1[t] = 1", "F"
		};
		strings u_expected = {
			"F", "F o1[t]:tau = 1", "F",
			"always o1[t]:tau = 1", "F"
		};
		// Steps 0-2 replay "sometimes_update": the sometimes clause
		// is discharged opportunistically at step 2 (o1 = T), after
		// which o1 is unconstrained and solves to 0. Step 3's own
		// output is still computed from the pre-update (sometimes-
		// only) spec, so o1 stays unconstrained there too (F); the
		// second update only takes effect from step 4 onward, where
		// it forces o1 = 1.
		strings o1_expected = { "F", "F", "T", "F", "T" };
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto o1 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 5);
		CHECK( maybe_i.has_value() );
		auto o1_values = o1->get_values();
		CHECK( o1_values == o1_expected );
		auto u_values = u->get_values();
		CHECK( values_match_normalized(u_values, u_expected) );
		for (const auto& [alts, _] : maybe_i.value().original_spec)
			CHECK( alts.size() == 1 );
	}

	// interpreter.tmpl.h:1663-1666 (warn_if_update_dropped, called from
	// run() at :1773) -- a rule-bearing value fed on a tau-typed input
	// stream while the update stream u solves to 0 is silently
	// dropped: the LOG_WARNING at those lines is the only trace. Here
	// u[t] is forced to the constant 0 unconditionally (u[t] = 0), so
	// run()'s "!equals_0()" guard (interpreter.tmpl.h:1763) never calls
	// update() at all, while o1[t] = i1[t] is a plain passthrough
	// independent of u. Feeding i1 a formula that itself references an
	// io_var ("o1[t] = 1") makes it a "rule" by warn_if_update_dropped's
	// own definition (unpack_tau_constant's result contains an io_var),
	// so the diagnostic path executes; since it is diagnostic-only, the
	// passthrough must be entirely unaffected -- o1 keeps solving to
	// whatever i1 fed it and u keeps reporting the constant F every
	// step. o1[t] = i1[t] stores the value as a proper part of the spec
	// (not a raw echo of the input string), so the printed stream is the
	// solved wff constant: "o1[t] = 1" comes back as `always o1[t] = 1`,
	// which the printer may spell "always o1[t]:tau' = 0" or
	// "always o1[t]:tau = 1", so o1 is compared by meaning
	// (values_match_normalized); "F" and "<:x> = 0" come back as they
	// were given.
	TEST_CASE("u[t] = 0: rule_dropped_while_u_is_zero") {
		auto spec = spec_or_fail("always (u[t] = 0 && o1[t] = i1[t]).");
		strings i1_values = { "o1[t] = 1", "F", "<:x> = 0" };
		strings o1_expected = {
			"always o1[t]:tau = 1", "F", "<:x> = 0"
		};
		strings u_expected = { "F", "F", "F" };
		io_context<node_t> ctx;
		auto i1 = std::make_shared<vector_input_stream>(i1_values);
		auto o1 = std::make_shared<vector_output_stream>();
		auto u  = std::make_shared<vector_output_stream>();
		ctx.add_input( "i1", tau_type_id<node_t>(), i1);
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("u",  tau_type_id<node_t>(), u);
		auto maybe_i = run<node_t>(spec, ctx, 3);
		CHECK( maybe_i.has_value() );
		auto o1_values = o1->get_values();
		CHECK( values_match_normalized(o1_values, o1_expected) );
		auto u_values = u->get_values();
		CHECK( values_match_normalized(u_values, u_expected) );
		for (const auto& [alts, _] : maybe_i.value().original_spec)
			CHECK( alts.size() == 1 );
	}
}

TEST_SUITE("only outputs") {

	// In this test suite we test the interpreter with only outputs in the Tau
	// specifications, no inputs are provided at all. The outputs are written
	// to the console.

	// coonstant test cases

	TEST_CASE("o1[t] = 0") {
		const char* sample = "o1[t] = 0.";
		auto memory = run_test(sample, 2);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	TEST_CASE("o1[t] = {a}:sbf") {
		const char* sample = "o1[t] = {a}:sbf.";
		auto memory = run_test(sample, 2);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	TEST_CASE("o1[0] = 1") {
		const char* sample = "o1[0] = 1.";
		auto memory = run_test(sample, 3);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	TEST_CASE("o1[1] = 1") {
		const char* sample = "o1[1] = 1.";
		auto memory = run_test(sample, 3);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	TEST_CASE("o1[0] = {a}:sbf") {
		const char* sample = "o1[0] = {a}:sbf.";
		auto memory = run_test(sample, 3);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	TEST_CASE("o1[1] = {a}:sbf") {
		const char* sample = "o1[1] = {a}:sbf.";
		auto memory = run_test(sample, 3);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	// TODO (HIGH) check with Ohad the proper output in this case.
	// The spec is T, i.e. all outputs are valid. However, due to our inner
	// implementation, we are not defining outputs as we have T in the spec.
	// and hence, we are not able to provide outputs.
	// One possibility is return an optional instead of an assignment and
	// return an optional with an empty assigment in this case.
	TEST_CASE("o1[t] & o1[t]'= 0") {
		const char* sample = "o1[t] & o1[t]' = 0.";
		auto memory = run_test(sample, 2);
		REQUIRE ( memory.has_value() );
		CHECK ( memory.value().empty() );
	}

	TEST_CASE("o1[0] = 1 && o1[t] = o1[t-1]") {
		const char* sample = "o1[0] = 1 && o1[t] = o1[t-1].";
		auto memory = run_test(sample, 2);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	TEST_CASE("o1[0] = 1 && o1[t] = o1[t-1]: memory stays bounded (AP-21)") {
		// Regression test: interpreter::memory used to grow by one entry
		// per executed step forever. Only a bounded window around the
		// current time point (plus the permanent o1[0] anchor, needed for
		// the lifetime of the run) is ever read again, so memory size
		// after many steps must stay close to memory size after few steps
		// instead of growing with the step count.
		const char* sample = "o1[0] = 1 && o1[t] = o1[t-1].";
		auto short_run = run_test(sample, 3);
		auto long_run = run_test(sample, 60);
		REQUIRE( short_run.has_value() );
		REQUIRE( long_run.has_value() );
		CHECK( long_run.value().size() <= short_run.value().size() + 2 );
	}

	TEST_CASE("o1[0] = {a}:sbf && o1[t] = o1[t-1]") {
		const char* sample = "o1[0] = {a}:sbf && o1[t] = o1[t-1].";
		auto memory = run_test(sample, 3);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	TEST_CASE("o1[0] = {a}:sbf && o1[t] != o1[t-1]") {
		const char* sample = "o1[0] = {a}:sbf && o1[t] != o1[t-1].";
		auto memory = run_test(sample, 3);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	TEST_CASE("o1[t] | o2[t]= 0") {
		const char* sample = "o1[t] | o2[t]= 0.";
		io_context<node_t> ctx;
		auto memory = run_test(sample, ctx, 2);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	TEST_CASE("o1[t] & o1[t-1] = 1") {
		const char* sample = "o1[t] & o1[t-1] = 1.";
		auto memory = run_test(sample, 2);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	TEST_CASE("o1[t] ^ o1[t-1] = 1") {
		const char* sample = "o1[t] ^ o1[t-1] = 1.";
		auto memory = run_test(sample, 2);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	TEST_CASE("o1[0] = {a}:sbf && o1[t] < o1[t-1] && o1[t] != 0") {
		const char* sample = "o1[0] = {a}:sbf && o1[t] < o1[t-1] && o1[t] != 0.";
		auto memory = run_test(sample, 4);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	// increasing monotonicity (2)
	TEST_CASE("o1[0] = {a}:sbf && o1[t] > o1[t-1] && o1[t] != 1") {
		const char* sample = "o1[0] = {a}:sbf && o1[t] > o1[t-1] && o1[t] != 1.";
		auto memory = run_test(sample, 4);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	// increasing monotonicity (3)
	TEST_CASE("o1[0] = 0 && o1[t] > o1[t-1] && o1[t] != 1") {
		const char* sample = "o1[0] = 0 && o1[t] > o1[t-1] && o1[t] != 1.";
		auto memory = run_test(sample, 4);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	// increasing monotonicity (4)
	TEST_CASE("o1[t] > o1[t-1] && o1[t] != 1") {
		const char* sample = "o1[t] > o1[t-1] && o1[t] != 1.";
		auto memory = run_test(sample, 4);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	// increasing monotonicity (5)
	TEST_CASE("o1[t] > o1[t-1]") {
		const char* sample = "o1[t] > o1[t-1].";
		auto memory = run_test(sample, 4);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	TEST_CASE("<:a> o1[t] ^ <:b> o1[t]' = 0") {
		const char* sample = "<:a> o1[t] ^ <:b> o1[t]' = 0.";
		auto memory = run_test(sample, 8);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	TEST_CASE("o1[0] = <:c> && o1[t] = <:a> o1[t-1] ^ <:b> o1[t-1]'") {
		const char* sample = "o1[0] = <:c> && o1[t] = <:a> o1[t-1] ^ <:b> o1[t-1]'.";
		auto memory = run_test(sample, 8);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	// f(f(f(x))) = f(x) using uninterpreted constants
	TEST_CASE("o1[t] = <:a> o1[t-1] ^ <:b> o1[t-1]'") {
		const char* sample = "o1[t] = <:a> o1[t-1] ^ <:b> o1[t-1]'.";
		auto memory = run_test(sample, 8);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	// f(f(f(x))) = f(x) using constants
	TEST_CASE("o1[t] = {a}:sbf o1[t-1] ^ {b}:sbf o1[t-1]'") {
		// TODO (CHECK this one too
		// const char* sample = "o1[t] = {a}:sbf o1[t-1] ^ {b}:sbf o1[t-1]'.";
		const char* sample = "o1[t] = {a}:sbf o1[t-1] ^ {b}:sbf o1[t-1]'.";
		auto memory = run_test(sample, 8);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	// Fibonacci like sequence with BA constants (0 or 1)
	TEST_CASE("o1[0] = 1 && o1[1] = 1 && o1[t] = o1[t-1] ^ o1[t-2]") {
		const char* sample = "o1[0] = 1 && o1[1] = 1 && o1[t] = o1[t-1] ^ o1[t-2].";
		auto memory = run_test(sample, 8);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	// Fibonacci like sequence with SBFs
	TEST_CASE("o1[0] = {a}:sbf && o1[1] = {a}:sbf && o1[t] = o1[t-1] ^ o1[t-2]") {
		const char* sample = "o1[0] =  {a}:sbf && o1[1] =  {a}:sbf && o1[t] = o1[t-1] ^ o1[t-2].";
		auto memory = run_test(sample, 8);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	// Fibonacci like sequence with sample Tau syntax
	TEST_CASE("o1[0] = {<:x> = 0.} && o1[1] = {<:x> = 0.} && o1[t] = o1[t-1] ^ o1[t-2]") {
		const char* sample = "o1[0] =  {<:x> = 0.} && o1[1] =  {<:x> = 0.} && o1[t] = o1[t-1] ^ o1[t-2].";
		auto memory = run_test(sample, 8);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	// Fibonacci like sequence with sample Tau programs
	TEST_CASE("o1[0] = {o1[0] = 0.} && o1[1] = {o1[0] = 0.} && o1[t] = o1[t-1] ^ o1[t-2]") {
		const char* sample = "o1[0] =  {o1[0] = 0.} && o1[1] =  {o1[0] = 0.} && o1[t] = o1[t-1] ^ o1[t-2].";
		auto memory = run_test(sample, 8);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}
}


namespace {
// Runs `sample` for `steps` steps, feeding the input stream i1 (of BA type
// `i1_type`) from `i1_values`, and returns the values written to the
// sbf-typed output o1 -- or nullopt when the interpreter rejects the spec as
// unsat. `o2` optionally collects a second sbf-typed output and `i2_values`
// optionally feeds a second, sbf-typed input stream i2.
std::optional<strings> run_latch(const char* sample, const strings& i1_values,
	size_t i1_type, size_t steps,
	std::shared_ptr<vector_output_stream> o2 = nullptr,
	const strings* i2_values = nullptr)
{
	bdd_init<Bool>(); // every case of this file initialises the BDD library itself
	io_context<node_t> ctx;
	ctx.add_input("i1", i1_type,
		std::make_shared<vector_input_stream>(i1_values));
	if (i2_values) ctx.add_input("i2", sbf_type_id<node_t>(),
		std::make_shared<vector_input_stream>(*i2_values));
	auto o1 = std::make_shared<vector_output_stream>();
	ctx.add_output("o1", sbf_type_id<node_t>(), o1);
	if (o2) ctx.add_output("o2", sbf_type_id<node_t>(), o2);
	tref spec = create_spec(ctx, sample);
	auto maybe_i = run<node_t>(spec, ctx, steps);
	if (!maybe_i.has_value()) return std::nullopt;
	return o1->get_values();
}
} // namespace

TEST_SUITE("with inputs and outputs") {

	TEST_CASE("i1[t] = o1[t]") {
		const char* sample = "i1[t] = o1[t].";
		io_context<node_t> ctx;
		strings i1_values = { "T", "F", "F" };
		ctx.add_input("i1", tau_type_id<node_t>(),
			std::make_shared<vector_input_stream>(i1_values));
		auto memory = run_test(sample, ctx, 3);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	// In this case, we get an error as the output should be equal to the
	// input all the time, but the output is set to 0 at the beginning.
	//
	// Note that this specification is unsat because i1[0] = 0 is deduced
	// which is an assumption on an input stream
	TEST_CASE("i1[t] = o1[t] && o1[0] = 0") {
		const char* sample = "i1[t] = o1[t] && o1[0] = 0.";
		io_context<node_t> ctx;
		strings i1_values = { "T", "T", "T" };
		ctx.add_input("i1", tau_type_id<node_t>(),
			std::make_shared<vector_input_stream>(i1_values));
		auto memory = run_test(sample, ctx, 3);
		CHECK ( !memory.has_value() );
		CHECK ( report_fails_only_with(memory.report(), code::unsat) );
	}

	// In this case we get the sequence 0, 1, 1 as the output is set to 1
	// at the beginning.
	TEST_CASE("i1[t-1] = o1[t] && o1[0] = 0") {
		const char* sample = "i1[t-1] = o1[t] && o1[0] = 0.";
		io_context<node_t> ctx;
		strings i1_values = { "T", "T", "T" };
		ctx.add_input("i1", tau_type_id<node_t>(),
			std::make_shared<vector_input_stream>(i1_values));
		auto memory = run_test(sample, ctx, 2);
		REQUIRE ( memory.has_value() );
		CHECK ( !memory.value().empty() );
	}

	// Regression tests for GitHub #100: a guarded update with an initial
	// condition was reported unsat. create_spec_partition splits the single
	// always body into one always per clause and unsqueeze_always re-folded
	// them with a shift, which moved the clause with the
	// smaller lookback (the set branch, lookback 0) one step into the past.
	// Instantiated at the start point, that clause constrained the input at
	// time 0 -- an input the run never reads -- and for-all-inputs collapsed
	// to F (or, with an init the shifted clause happened to satisfy, the
	// solver assigned the unread input and step 1 failed). unsqueeze_always
	// now folds the bodies verbatim. Every "(#100)" case below was wrong on
	// main before the fix; the "stays unsat" cases guard against
	// over-correcting. Each case checks the exact output sequence, so a
	// spurious verdict at any step is caught, not only the initial unsat.
	TEST_CASE("guarded latch with init 0 is satisfiable (#100)") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && ((i1[t]:sbf = 1)"
			" ? (o1[t]:sbf = o1[t-1]:sbf | 1) : (o1[t]:sbf = o1[t-1]:sbf))).",
			{ "0", "1", "0" }, sbf_type_id<node_t>(), 4);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "0", "1", "1" } );
	}

	// With init 1 the same spec used to pass the fixpoint but fail at step 1
	// with "Failed to find output stream for stream 'i1'".
	TEST_CASE("guarded latch with init 1 is satisfiable (#100)") {
		auto o1 = run_latch("always ((o1[0]:sbf = 1) && ((i1[t]:sbf = 1)"
			" ? (o1[t]:sbf = o1[t-1]:sbf | 1) : (o1[t]:sbf = o1[t-1]:sbf))).",
			{ "0", "1", "0" }, sbf_type_id<node_t>(), 4);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "1", "1", "1", "1" } );
	}

	// The equation form of the same latch never had the problem (a single
	// clause has nothing to re-align); it is the control for the two above.
	TEST_CASE("equation form of the guarded latch runs (#100 control)") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0)"
			" && (o1[t]:sbf = o1[t-1]:sbf | i1[t]:sbf)).",
			{ "0", "1", "0" }, sbf_type_id<node_t>(), 4);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "0", "1", "1" } );
	}

	// Nested conditionals: a set/hold/clear update selected by the input.
	TEST_CASE("three-way guarded update with init is satisfiable (#100)") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && ((i1[t]:sbf = 1)"
			" ? (o1[t]:sbf = 1) : ((i1[t]:sbf = 0)"
			" ? (o1[t]:sbf = o1[t-1]:sbf) : (o1[t]:sbf = 0)))).",
			{ "0", "1", "0" }, sbf_type_id<node_t>(), 4);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "0", "1", "1" } );
	}

	// Three levels of nesting, the innermost guard on the previous state.
	TEST_CASE("three-level guarded update with init is satisfiable (#100)") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && ((i1[t]:sbf = 1)"
			" ? (o1[t]:sbf = 1) : ((i1[t]:sbf = 0)"
			" ? ((o1[t-1]:sbf = 1) ? (o1[t]:sbf = 0)"
			" : (o1[t]:sbf = o1[t-1]:sbf)) : (o1[t]:sbf = 0)))).",
			{ "0", "1", "0", "1" }, sbf_type_id<node_t>(), 5);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "0", "1", "0", "1" } );
	}

	// A nested update on o1 next to a second output that reads the previous
	// state (a result register). The fixpoint-side filter proposed in PR 103
	// did not cover this shape; the verbatim fold does.
	TEST_CASE("guarded update coupled with a previous-state register (#100)") {
		auto o2 = std::make_shared<vector_output_stream>();
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && (o2[0]:sbf = 1)"
			" && ((i1[t]:sbf = 1) ? (o1[t]:sbf = o1[t-1]:sbf | 1)"
			" : ((i1[t]:sbf = 0) ? (o1[t]:sbf = o1[t-1]:sbf)"
			" : (o1[t]:sbf = o2[t-1]:sbf))) && (o2[t]:sbf = o1[t-1]:sbf)).",
			{ "0", "1", "0", "1" }, sbf_type_id<node_t>(), 5, o2);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "0", "1", "1", "1" } );
		CHECK ( o2->get_values() == strings{ "1", "0", "0", "1", "1" } );
	}

	// A set branch that also asserts the previous state. With init 1 every
	// input has a run (o1 is 1 at all times); with init 0 an input of 1 at
	// t = 1 demands o1[0] = 1, so the spec is genuinely unsat.
	TEST_CASE("set branch asserting the previous state, init 1 runs (#100)") {
		auto o1 = run_latch("always ((o1[0]:sbf = 1) && ((i1[t]:sbf = 1)"
			" ? (o1[t-1]:sbf = 1 && o1[t]:sbf = 1) : (o1[t]:sbf = 1))).",
			{ "0", "1", "0", "1" }, sbf_type_id<node_t>(), 5);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "1", "1", "1", "1", "1" } );
	}
	TEST_CASE("set branch asserting the previous state, init 0 stays unsat") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && ((i1[t]:sbf = 1)"
			" ? (o1[t-1]:sbf = 1 && o1[t]:sbf = 1) : (o1[t]:sbf = 1))).",
			{ "0", "1", "0", "1" }, sbf_type_id<node_t>(), 5);
		CHECK ( !o1.has_value() );
	}

	// Lookback 2 with two initial conditions: the guarded update reads two
	// steps back, so the fixpoint still takes a step after the fix.
	TEST_CASE("guarded latch with lookback 2 and two inits (#100)") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && (o1[1]:sbf = 1)"
			" && ((i1[t]:sbf = 1) ? (o1[t]:sbf = o1[t-2]:sbf | 1)"
			" : (o1[t]:sbf = o1[t-2]:sbf))).",
			{ "0", "1", "0" }, sbf_type_id<node_t>(), 5);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "1", "0", "1", "1" } );
	}

	// A toggle in the else branch.
	TEST_CASE("guarded set with toggle-else and init is satisfiable (#100)") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && ((i1[t]:sbf = 1)"
			" ? (o1[t]:sbf = 1) : (o1[t]:sbf = o1[t-1]:sbf'))).",
			{ "0", "1", "0", "1" }, sbf_type_id<node_t>(), 5);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "1", "0", "1", "1" } );
	}

	// A bitvector command selecting the update of an sbf-typed state.
#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("bitvector command three-way update with init (#100)") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && ((i1[t]:bv[2] = { 1 }:bv[2])"
			" ? (o1[t]:sbf = 1) : ((i1[t]:bv[2] = { 2 }:bv[2])"
			" ? (o1[t]:sbf = o1[t-1]:sbf) : (o1[t]:sbf = 0)))).",
			{ "0", "{ 1 }", "2", "3" }, bv_type_id<node_t>(2), 5);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "0", "1", "1", "0" } );
	}
#endif // TAU_PACK_HAS_BA_BV

	// Guards against over-correcting: an EXPLICITLY written shifted clause
	// next to its original deliberately governs one step below the start;
	// with the init contradicting it at time 0 the spec is unsat and must
	// stay so (only the interpreter's own re-alignment was wrong).
	TEST_CASE("deliberate shifted twin with init stays unsat") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && (o1[t]:sbf = i1[t]:sbf)"
			" && (o1[t-1]:sbf = i1[t-1]:sbf)).",
			{ "1", "0" }, sbf_type_id<node_t>(), 3);
		CHECK ( !o1.has_value() );
	}

	// An init at time 1 on the guarded latch: an input of 1 at t = 1 forces
	// o1[1] = 1, contradicting the init, so for-all-inputs is unsat.
	TEST_CASE("guarded latch with init at time 1 stays unsat") {
		auto o1 = run_latch("always ((o1[1]:sbf = 0) && ((i1[t]:sbf = 1)"
			" ? (o1[t]:sbf = o1[t-1]:sbf | 1) : (o1[t]:sbf = o1[t-1]:sbf))).",
			{ "0", "1", "0" }, sbf_type_id<node_t>(), 4);
		CHECK ( !o1.has_value() );
	}

	// Two inits that contradict a pure hold stay unsat.
	TEST_CASE("inits contradicting a guarded hold stay unsat") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && (o1[1]:sbf = 1)"
			" && ((i1[t]:sbf = 1) ? (o1[t]:sbf = o1[t-1]:sbf)"
			" : (o1[t]:sbf = o1[t-1]:sbf))).",
			{ "0", "1", "0" }, sbf_type_id<node_t>(), 4);
		CHECK ( !o1.has_value() );
	}

	// Deeper shapes for the same defect: more levels of `?:` and initial
	// conditions at positions other than 0. The "(#100)" cases were wrong
	// on main before the fix (unsat, or the solver assigning the unread
	// input); the others pin behaviour that was already right.

	// Depth 3 on two inputs.
	TEST_CASE("depth-3 conditional on two inputs with init") {
		strings i2_values = { "1", "1", "0", "0" };
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && ((i1[t]:sbf = 1)"
			" ? ((i2[t]:sbf = 1) ? (o1[t]:sbf = 1) : (o1[t]:sbf = o1[t-1]:sbf))"
			" : ((i2[t]:sbf = 1) ? ((o1[t-1]:sbf = 1) ? (o1[t]:sbf = 0)"
			" : (o1[t]:sbf = 1)) : (o1[t]:sbf = o1[t-1]:sbf)))).",
			{ "0", "1", "1", "0" }, sbf_type_id<node_t>(), 5, nullptr, &i2_values);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "1", "0", "0", "0" } );
	}

	// Depth 5: a five-way chain on a bv[3] command (set, hold, clear,
	// toggle, otherwise hold).
#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("depth-5 command chain with init (#100)") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && ((i1[t]:bv[3] = { 0 }:bv[3])"
			" ? (o1[t]:sbf = 1) : ((i1[t]:bv[3] = { 1 }:bv[3])"
			" ? (o1[t]:sbf = o1[t-1]:sbf) : ((i1[t]:bv[3] = { 2 }:bv[3])"
			" ? (o1[t]:sbf = 0) : ((i1[t]:bv[3] = { 3 }:bv[3])"
			" ? (o1[t]:sbf = o1[t-1]:sbf') : (o1[t]:sbf = o1[t-1]:sbf)))))).",
			{ "{ 1 }", "0", "3", "2", "4", "3" }, bv_type_id<node_t>(3), 7);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "0", "1", "0", "0", "0", "1" } );
	}
#endif // TAU_PACK_HAS_BA_BV

	// Depth 3 on the state history with lookback 3 and inits at 0, 1, 2.
	// Twelve steps: GitHub #115 -- the step after the initial segment used
	// to enumerate the DNF paths of the raw continuation (with its absolute
	// run prefix) before substituting memory, and took tens of seconds at
	// step 5 and minutes at step 6. Input 0 holds; input 1 clears when the
	// two previous values are 1, sets when only the previous one is, and
	// copies o1[t-3] when the previous is 0. An input is read only at a step
	// where the branches give different values, so later inputs shift.
	TEST_CASE("depth-3 guard on the history, lookback 3, three inits (#100, #115)") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && (o1[1]:sbf = 0) && (o1[2]:sbf = 1)"
			" && ((i1[t]:sbf = 1) ? ((o1[t-1]:sbf = 1) ? ((o1[t-2]:sbf = 1)"
			" ? (o1[t]:sbf = 0) : (o1[t]:sbf = 1)) : (o1[t]:sbf = o1[t-3]:sbf))"
			" : (o1[t]:sbf = o1[t-1]:sbf))).",
			{ "0", "1", "0", "1", "0", "1", "0", "1", "0", "1", "0", "1" },
			sbf_type_id<node_t>(), 12);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "0", "1", "1", "1", "0",
			"0", "1", "1", "1", "0", "0" } );
	}

	// An init at position 2 only. i1[1] = 1 makes o1[1] = o1[0] | 1 = 1
	// whatever o1[0] is, and t >= 2 follows from it, so 1..4 are forced.
	// o1[0] is free: i1[0] = 0 takes the else branch, leaving it o1[-1].
	TEST_CASE("guarded latch with an init at position 2 only (#100)") {
		auto o1 = run_latch("always ((o1[2]:sbf = 1) && ((i1[t]:sbf = 1)"
			" ? (o1[t]:sbf = o1[t-1]:sbf | 1) : (o1[t]:sbf = o1[t-1]:sbf))).",
			{ "0", "1", "0", "1" }, sbf_type_id<node_t>(), 5);
		REQUIRE ( o1.has_value() );
		REQUIRE ( o1.value().size() == 5 );
		CHECK ( strings(o1.value().begin() + 1, o1.value().end())
			== strings{ "1", "1", "1", "1" } );
	}

	// Inits at 0 and 2 with a gap: inputs (0, 0) at t = 1, 2 would force
	// o1[2] = o1[0] = 0 against the init, so for-all-inputs is unsat.
	TEST_CASE("guarded latch with inits at 0 and 2 stays unsat") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && (o1[2]:sbf = 1) && ((i1[t]:sbf = 1)"
			" ? (o1[t]:sbf = o1[t-1]:sbf | 1) : (o1[t]:sbf = o1[t-1]:sbf))).",
			{ "0", "1", "0", "1" }, sbf_type_id<node_t>(), 5);
		CHECK ( !o1.has_value() );
	}

	// A constant position on an INPUT stream is an assumption on the
	// input and stays unsat (same convention as "i1[t] = o1[t] && o1[0] = 0"
	// above).
	TEST_CASE("guarded latch with a constant on the input stays unsat") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && (i1[1]:sbf = 1) && ((i1[t]:sbf = 1)"
			" ? (o1[t]:sbf = o1[t-1]:sbf | 1) : (o1[t]:sbf = o1[t-1]:sbf))).",
			{ "0", "1", "0", "1" }, sbf_type_id<node_t>(), 5);
		CHECK ( !o1.has_value() );
	}

	// Two outputs initialised at different positions: o2[1] = o1[0] is
	// forced by the register clause, so o2[1] = 1 contradicts o1[0] = 0
	// and o2[1] = 0 agrees with it.
	TEST_CASE("register init at position 1 contradicting o1[0] stays unsat") {
		auto o2 = std::make_shared<vector_output_stream>();
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && (o2[1]:sbf = 1) && ((i1[t]:sbf = 1)"
			" ? (o1[t]:sbf = o1[t-1]:sbf | 1) : (o1[t]:sbf = o1[t-1]:sbf))"
			" && (o2[t]:sbf = o1[t-1]:sbf)).",
			{ "0", "1", "0", "1" }, sbf_type_id<node_t>(), 5, o2);
		CHECK ( !o1.has_value() );
	}
	TEST_CASE("register init at position 1 agreeing with o1[0] runs (#100)") {
		auto o2 = std::make_shared<vector_output_stream>();
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && (o2[1]:sbf = 0) && ((i1[t]:sbf = 1)"
			" ? (o1[t]:sbf = o1[t-1]:sbf | 1) : (o1[t]:sbf = o1[t-1]:sbf))"
			" && (o2[t]:sbf = o1[t-1]:sbf)).",
			{ "0", "1", "0", "1" }, sbf_type_id<node_t>(), 5, o2);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "0", "1", "1", "1" } );
		// o2[0] lies before the register clause's first governed point and
		// is the solver's choice; from position 1 on it mirrors o1[t-1].
		strings o2_values = o2->get_values();
		REQUIRE ( o2_values.size() == 5 );
		CHECK ( strings(o2_values.begin() + 1, o2_values.end())
			== strings{ "0", "0", "1", "1" } );
	}

	// Depth 4 on a bv[2] command plus a lookback-2 register, inits on both
	// outputs at positions 0 and 1.
#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("depth-4 command with a lookback-2 register and four inits (#100)") {
		auto o2 = std::make_shared<vector_output_stream>();
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && (o1[1]:sbf = 1) && (o2[0]:sbf = 0)"
			" && (o2[1]:sbf = 0) && ((i1[t]:bv[2] = { 1 }:bv[2]) ? (o1[t]:sbf = 1)"
			" : ((i1[t]:bv[2] = { 0 }:bv[2]) ? (o1[t]:sbf = o1[t-1]:sbf)"
			" : ((i1[t]:bv[2] = { 2 }:bv[2]) ? (o1[t]:sbf = o1[t-2]:sbf)"
			" : (o1[t]:sbf = 0)))) && (o2[t]:sbf = o1[t-2]:sbf)).",
			{ "2", "{ 1 }", "0", "3" }, bv_type_id<node_t>(2), 6, o2);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "1", "0", "1", "1", "0" } );
		CHECK ( o2->get_values() == strings{ "0", "0", "0", "1", "0", "1" } );
	}
#endif // TAU_PACK_HAS_BA_BV

	// A conditional nested in the else branch whose innermost guard reads
	// two steps back; the third branch is reached by a non-constant sbf
	// input.
	TEST_CASE("nested else branch with a lookback-2 guard, two inits (#100)") {
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && (o1[1]:sbf = 0) && ((i1[t]:sbf = 1)"
			" ? (o1[t]:sbf = 1) : ((i1[t]:sbf = 0) ? ((o1[t-2]:sbf = 1)"
			" ? (o1[t]:sbf = 0) : (o1[t]:sbf = o1[t-1]:sbf))"
			" : (o1[t]:sbf = o1[t-2]:sbf)))).",
			{ "0", "1", "x", "1", "0" }, sbf_type_id<node_t>(), 7);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "0", "0", "1", "0", "1", "1" } );
	}

	// A two-bit state machine: depth 4 over the input and both state bits,
	// both bits initialised.
	TEST_CASE("two-bit state machine with depth-4 transitions") {
		auto o2 = std::make_shared<vector_output_stream>();
		auto o1 = run_latch("always ((o1[0]:sbf = 0) && (o2[0]:sbf = 0) && ((i1[t]:sbf = 1)"
			" ? ((o1[t-1]:sbf = 0) ? ((o2[t-1]:sbf = 0)"
			" ? ((o1[t]:sbf = 0) && (o2[t]:sbf = 1))"
			" : ((o1[t]:sbf = 1) && (o2[t]:sbf = 0)))"
			" : ((o1[t]:sbf = 1) && (o2[t]:sbf = 1)))"
			" : ((o1[t]:sbf = o1[t-1]:sbf) && (o2[t]:sbf = o2[t-1]:sbf)))).",
			{ "1", "1", "0", "1" }, sbf_type_id<node_t>(), 5, o2);
		REQUIRE ( o1.has_value() );
		CHECK ( o1.value() == strings{ "0", "0", "1", "1", "1" } );
		CHECK ( o2->get_values() == strings{ "0", "1", "0", "0", "1" } );
	}

#ifdef TAU_PACK_HAS_BA_BV
	// always parts over different algebras are normalized one by one,
	// since merging them into one always body would mix the types.
	TEST_CASE("always parts over different algebras run side by side") {
		auto spec = spec_or_fail(
			"(always o1[t]:sbf = {a}:sbf) && (always o2[t]:bv[8] = 1).");
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		auto o2 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", sbf_type_id<node_t>(), o1);
		ctx.add_output("o2", bv_type_id<node_t>(8), o2);
		auto maybe_i = run<node_t>(spec, ctx, 2);
		CHECK( maybe_i.has_value() );
		CHECK ( o1->get_values() == strings{ "a", "a" } );
		// 1 is the top of bv[8], all bits set
		CHECK ( o2->get_values() == strings{ "255", "255" } );
	}

	// A conjunct that is no always part runs beside them: o3 is b at
	// step 1.
	TEST_CASE("always parts over different algebras keep a fixed-step "
		"conjunct")
	{
		auto spec = spec_or_fail("(always o1[t]:sbf = {a}:sbf) "
			"&& (always o2[t]:bv[8] = 1) && (o3[1]:sbf = {b}:sbf).");
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		auto o2 = std::make_shared<vector_output_stream>();
		auto o3 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", sbf_type_id<node_t>(), o1);
		ctx.add_output("o2", bv_type_id<node_t>(8), o2);
		ctx.add_output("o3", sbf_type_id<node_t>(), o3);
		auto maybe_i = run<node_t>(spec, ctx, 2);
		CHECK( maybe_i.has_value() );
		CHECK ( o1->get_values() == strings{ "a", "a" } );
		CHECK ( o2->get_values() == strings{ "255", "255" } );
		auto v3 = o3->get_values();
		REQUIRE ( v3.size() == 2 );
		CHECK ( v3[1] == "b" );
	}
#endif // TAU_PACK_HAS_BA_BV

}

// A step over tau values chooses an output by testing which of its
// candidate parts overlap. Of two values that are one formula over parameters
// each, that is decided on their atoms, with no intersection built. A value
// that is a union or a complement stays an expression, and its tests build
// the intersection.
TEST_SUITE("overlap tests of tau values") {

	struct run_result {
		strings out;
		size_t built, decided, disagreements;
	};

	static run_result run_steps(const strings& inputs, bool check) {
		auto spec = spec_or_fail("always ([t > 0] -> (o1[t] != o1[t-1] "
			"&& o1[t] != 0 && o1[t] != 1 && o1[t] != i1[t])).");
		io_context<node_t> ctx;
		ctx.add_input("i1", tau_type_id<node_t>(),
			std::make_shared<vector_input_stream>(inputs));
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		check_overlap_bdd = check;
		overlap_intersections_built = overlap_bdd_decisions
			= overlap_bdd_disagreements = 0;
		auto maybe_i = run<node_t>(spec, ctx, inputs.size() + 1);
		check_overlap_bdd = false;
		CHECK( maybe_i.has_value() );
		return { o1->get_values(), overlap_intersections_built,
			overlap_bdd_decisions, overlap_bdd_disagreements };
	}

	TEST_CASE("a splitter may change between two temporal witnesses") {
		const size_t tid = tau_type_id<node_t>();
		auto element = [tid](tref fm) -> tref {
			auto packed = node_t::ba::pack_tau_ba(fm);
			REQUIRE(packed.has_value());
			return build_bf_ba_constant<node_t>(*packed, tid, nullptr);
		};
		const tref x = build_out_var_at_t<node_t>(
			tau::build_var_name("o__split1"), tid);
		const tref zero = tau::build_bf_eq_0(x);
		const tref nonzero = tau::build_bf_neq_0(x);
		const tref sometime = element(tau::build_wff_sometimes(zero));
		const tref other = element(tau::build_wff_sometimes(nonzero));
		const tref always = element(tau::build_wff_always(zero));
		overlap_bdd<node_t> test;
		CHECK(test.meet_is_zero(sometime, other) == false);
		CHECK(test.meet_is_zero(always, other) == true);
		// A fixed step is outside this fragment. It must retain the
		// general intersection check even with a splitter's name.
		const tref fixed = build_out_var_at_n<node_t>("o__split1", 1, tid);
		CHECK_FALSE(test.meet_is_zero(element(tau::build_bf_eq_0(fixed)),
			other).has_value());
	}

	TEST_CASE("the overlap tests of a run are decided on atoms where they can be") {
		const strings in{ "<:a1> != 0", "<:a2> != 0", "<:a3> != 0" };
		auto r = run_steps(in, false);
		CHECK( r.out.size() == 4 );
		CHECK( r.decided > 0 );
		// each step differs from the one before it
		for (size_t i = 1; i < r.out.size(); ++i)
			CHECK( r.out[i] != r.out[i - 1] );
	}

	// Decided both ways, the answers agree; the tests decided on atoms are
	// among those built.
	TEST_CASE("the atoms decide as the built intersections do") {
		for (const strings& in : { strings{ "<:a1> != 0", "<:a2> != 0",
				"<:a3> != 0" },
			strings{ "<:a1> != 0", "<:a1> != 0", "<:a1> != 0" },
			strings{ "<:a1> = 0", "<:a2> != 0 && <:a1> = 0",
				"<:a2> = 0 || <:a3> != 0" } })
		{
			auto r = run_steps(in, true);
			CHECK( r.disagreements == 0 );
			CHECK( r.built >= r.decided );
			CHECK( r.decided > 0 );
		}
	}
}
