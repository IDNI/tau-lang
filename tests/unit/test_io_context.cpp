// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for the I/O stream implementations in src/io_context.tmpl.h.
//
// Coverage measurement (2026-08-01) showed 98 of 215 lines in that file cold
// (54.4% covered) -- the thinnest substantial file in src/ after main.cpp.
// io_context<node> itself and its operator<< were already covered through the
// interpreter tests; what had no test anywhere were the concrete stream
// classes: console_input/output_stream, console_prompt_input/output_stream,
// repl_pending_input_stream, file_input/output_stream, and the get/put/clear/
// rebuild members of vector_input/output_stream.
//
// The console streams are exercised by swapping std::cin / std::cout rdbufs.
// term::enable_getline_mode() early-returns when no terminal is open, so this
// is safe under ctest.

#include "test_init.h"
#include "test_tau_helpers.h"

#include "io_context.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#ifdef __linux__
#include <unistd.h> // pipe, write, close
#endif

namespace {

// This suite's scratch directory; the same name gives the same path in one
// process. tau_test_tmp removes it when the process exits.
static const std::filesystem::path& suite_scratch_dir() {
	static const std::filesystem::path dir = tau_test_tmp("test_io_context");
	return dir;
}

// --- stdin/stdout redirection helpers -------------------------------------

struct cin_redirect {
	std::istringstream iss;
	std::streambuf* saved;
	explicit cin_redirect(const std::string& text)
		: iss(text), saved(std::cin.rdbuf(iss.rdbuf())) {}
	~cin_redirect() { std::cin.rdbuf(saved); }
};

// Debug and trace lines go to std::cout too, so a capture holds the severity
// at info: it keeps only what the stream under test writes.
struct cout_capture {
	boost::log::trivial::severity_level saved_level = logging::level();
	std::ostringstream oss;
	std::streambuf* saved;
	cout_capture() : saved(std::cout.rdbuf(oss.rdbuf())) {
		if (saved_level < boost::log::trivial::info) logging::info();
	}
	~cout_capture() {
		std::cout.rdbuf(saved);
		logging::set_filter(saved_level);
	}
	std::string str() const { return oss.str(); }
};

// A stdout whose every write fails, like a closed pipe or a full disk.
struct failing_cout {
	struct failing_buf : std::streambuf {
		int_type overflow(int_type) override { return traits_type::eof(); }
		std::streamsize xsputn(const char*, std::streamsize) override {
			return 0;
		}
	} buf;
	std::streambuf* saved;
	failing_cout() : saved(std::cout.rdbuf(&buf)) {}
	// rdbuf() also clears the stream state the failure left behind
	~failing_cout() { std::cout.rdbuf(saved); }
};

struct cerr_capture {
	std::ostringstream oss;
	std::streambuf* saved;
	cerr_capture() : saved(std::cerr.rdbuf(oss.rdbuf())) {}
	~cerr_capture() { std::cerr.rdbuf(saved); }
	std::string str() const { return oss.str(); }
};

// --- temporary path helper -------------------------------------------------

// Unique path under the system temp dir, removed on scope exit.
struct temp_path {
	std::filesystem::path path;
	explicit temp_path(const std::string& tag)
		: path(suite_scratch_dir() / ("tau_test_io_context_" + tag)) {
		std::error_code ec;
		std::filesystem::remove(path, ec);
	}
	~temp_path() {
		std::error_code ec;
		std::filesystem::remove(path, ec);
	}
	std::string str() const { return path.string(); }
};

std::vector<std::string> read_lines(const std::filesystem::path& p) {
	std::vector<std::string> out;
	std::ifstream in(p);
	for (std::string line; std::getline(in, line); ) out.push_back(line);
	return out;
}

} // namespace

// ---------------------------------------------------------------------------
// vector_input_stream
// ---------------------------------------------------------------------------

TEST_SUITE("vector_input_stream") {

	TEST_CASE("reads pre-loaded values in order") {
		vector_input_stream s(std::vector<std::string>{"a", "b", "c"});
		CHECK(s.get() == std::optional<std::string>("a"));
		CHECK(s.get() == std::optional<std::string>("b"));
		CHECK(s.get() == std::optional<std::string>("c"));
	}

	// Deliberate design choice, documented in the implementation: exhaustion
	// yields an EMPTY STRING rather than nullopt, because running out of a
	// finite pre-supplied input list is the graceful end of a scripted run,
	// not a broken stream. Contrast vector_output_stream::get() below, which
	// returns nullopt. Pinning both so the asymmetry cannot drift silently.
	TEST_CASE("exhaustion yields an empty string, not nullopt") {
		vector_input_stream s(std::vector<std::string>{"only"});
		CHECK(s.get() == std::optional<std::string>("only"));
		CHECK(s.get() == std::optional<std::string>(std::string{}));
		CHECK(s.get().has_value());          // NOT nullopt
	}

	TEST_CASE("default-constructed stream is immediately exhausted") {
		vector_input_stream s;
		CHECK(s.get() == std::optional<std::string>(std::string{}));
	}

	TEST_CASE("put appends a readable value") {
		vector_input_stream s;
		s.put("x");
		s.put("y");
		CHECK(s.get() == std::optional<std::string>("x"));
		CHECK(s.get() == std::optional<std::string>("y"));
		CHECK(s.get() == std::optional<std::string>(std::string{}));
	}

	TEST_CASE("shared values and cursor constructor") {
		auto values = std::make_shared<std::vector<std::string>>(
			std::vector<std::string>{"p", "q"});
		auto current = std::make_shared<size_t>(1);
		vector_input_stream s(values, current);
		CHECK(s.get() == std::optional<std::string>("q"));  // starts at index 1
		CHECK(*current == 2);
	}

	// rebuild() semantics are INCONSISTENT across the stream implementations,
	// and the documented contract conflicts with one of its two call sites.
	//
	//   - The doc comments say "Produce a fresh, rewound copy of this stream"
	//     (base) and "Rebuild by resetting the cursor to the beginning"
	//     (vector_input_stream), i.e. rewind.
	//   - vector_input_stream::rebuild() passes the SAME shared_ptr<size_t>
	//     cursor, so it CONTINUES where it left off (asserted below).
	//   - file_input_stream::rebuild() reopens the file, so it REWINDS.
	//
	// The two call sites want different things. interpreter::make_interpreter()
	// rebuilds once at construction, where the cursor is 0 and both behaviours
	// coincide. But interpreter::update() (src/interpreter.tmpl.h:1014, reached
	// from run() when the tau-typed `u` output carries a pointwise spec
	// revision) rebuilds MID-RUN at time_point > 0 -- there, continuing is the
	// sensible behaviour and rewinding would replay already-consumed inputs.
	//
	// So vector_input_stream matches the mid-run call site while contradicting
	// its own doc, and file_input_stream matches the doc while looking wrong
	// for the mid-run update. One of the two must be wrong; the contract as
	// written does not settle which. Both behaviours are pinned by tests (see
	// also "file_input_stream rebuild rereads from the beginning" below) so
	// that whichever way the contract is resolved, the disagreement surfaces.
	TEST_CASE("rebuild CONTINUES from the cursor (shares it) -- see comment") {
		vector_input_stream s(std::vector<std::string>{"first", "second"});
		CHECK(s.get() == std::optional<std::string>("first"));
		auto rebuilt = s.rebuild();
		// The doc comments would give "first" here; the implementation
		// continues and gives "second".
		CHECK(rebuilt->get() == std::optional<std::string>("second"));
	}

	TEST_CASE("rebuild shares the backing values") {
		vector_input_stream s(std::vector<std::string>{"v"});
		auto rebuilt = s.rebuild();
		REQUIRE(rebuilt != nullptr);
		// Cursor is shared, so the original is advanced by the rebuilt read.
		CHECK(rebuilt->get() == std::optional<std::string>("v"));
		CHECK(s.get() == std::optional<std::string>(std::string{}));
	}

	// A step entered again (another stream had no value yet) reads its
	// value again; the next step gets the next value.
	TEST_CASE("a time point read again gets the value it took") {
		vector_input_stream s(std::vector<std::string>{"1", "0"});
		CHECK(s.get(0) == std::optional<std::string>("1"));
		CHECK(s.get(0) == std::optional<std::string>("1"));
		CHECK(s.get(1) == std::optional<std::string>("0"));
		CHECK(s.get(1) == std::optional<std::string>("0"));
		CHECK(s.get(2) == std::optional<std::string>(std::string{}));
	}

	TEST_CASE("a time point that is not read keeps its value") {
		vector_input_stream s(std::vector<std::string>{"a", "b", "c", "d"});
		CHECK(s.get(0) == std::optional<std::string>("a"));
		CHECK(s.get(3) == std::optional<std::string>("d"));
		CHECK(s.get(4) == std::optional<std::string>(std::string{}));
		CHECK(s.get(5) == std::optional<std::string>(std::string{}));
		s.put("e");
		CHECK(s.get(4) == std::optional<std::string>("e"));
	}

	TEST_CASE("a list begins at the first time point that is asked for") {
		vector_input_stream s(std::vector<std::string>{"a", "b", "c", "d"});
		CHECK(s.get(2) == std::optional<std::string>("a"));
		CHECK(s.get(3) == std::optional<std::string>("b"));
		CHECK(s.get(5) == std::optional<std::string>("d"));
	}

	TEST_CASE("a copy rebuilt in the middle of a run goes on with the next value") {
		vector_input_stream s(std::vector<std::string>{"a", "b", "c"});
		CHECK(s.get(0) == std::optional<std::string>("a"));
		CHECK(s.get(1) == std::optional<std::string>("b"));
		CHECK(s.rebuild()->get(2) == std::optional<std::string>("c"));
	}

	TEST_CASE("an exhausted time point takes a value put later") {
		vector_input_stream s;
		CHECK(s.get(0) == std::optional<std::string>(std::string{}));
		s.put("x");
		CHECK(s.get(0) == std::optional<std::string>("x"));
		CHECK(s.get(0) == std::optional<std::string>("x"));
	}

	// A refused value is not read again: the time point takes the next
	// one, a correction; refusing another time point keeps the value.
	TEST_CASE("a refused value gives way to the next one") {
		vector_input_stream s(std::vector<std::string>{"x", "1", "0"});
		CHECK(s.get(0) == std::optional<std::string>("x"));
		s.reject(1);
		CHECK(s.get(0) == std::optional<std::string>("x"));
		s.reject(0);
		CHECK(s.get(0) == std::optional<std::string>("1"));
		CHECK(s.get(0) == std::optional<std::string>("1"));
		CHECK(s.get(1) == std::optional<std::string>("0"));
	}

	// The kept value serves a step entered again within one run. A copy
	// rebuilt for a new run shares the cursor and continues at it: the step
	// numbering restarts there, and the earlier run's last value must not
	// come back for the step that happens to have the same number.
	TEST_CASE("a rebuilt copy continues instead of replaying the last value") {
		vector_input_stream s(std::vector<std::string>{"a", "b", "c"});
		CHECK(s.get(0) == std::optional<std::string>("a"));
		auto rebuilt = s.rebuild();
		CHECK(rebuilt->get(0) == std::optional<std::string>("b"));
		CHECK(rebuilt->get(1) == std::optional<std::string>("c"));
	}

	// Control: within the rebuilt copy a step entered again still reads
	// its value again.
	TEST_CASE("a rebuilt copy reads its own time point again") {
		vector_input_stream s(std::vector<std::string>{"a", "b", "c"});
		CHECK(s.get(0) == std::optional<std::string>("a"));
		auto rebuilt = s.rebuild();
		CHECK(rebuilt->get(0) == std::optional<std::string>("b"));
		CHECK(rebuilt->get(0) == std::optional<std::string>("b"));
		CHECK(rebuilt->get(1) == std::optional<std::string>("c"));
	}
}

// ---------------------------------------------------------------------------
// vector_output_stream
// ---------------------------------------------------------------------------

TEST_SUITE("vector_output_stream") {

	TEST_CASE("put accumulates values") {
		vector_output_stream s;
		CHECK(s.put("one"));
		CHECK(s.put("two"));
		CHECK(s.get_values() == std::vector<std::string>{"one", "two"});
	}

	// Contrast with vector_input_stream::get(): this one returns nullopt.
	TEST_CASE("get reads back in order and returns nullopt when exhausted") {
		vector_output_stream s;
		s.put("a");
		s.put("b");
		CHECK(s.get() == std::optional<std::string>("a"));
		CHECK(s.get() == std::optional<std::string>("b"));
		CHECK(s.get() == std::nullopt);
	}

	TEST_CASE("get on an empty stream is nullopt") {
		vector_output_stream s;
		CHECK(s.get() == std::nullopt);
	}

	TEST_CASE("clear empties the store and resets the cursor") {
		vector_output_stream s;
		s.put("a");
		s.put("b");
		CHECK(s.get() == std::optional<std::string>("a"));
		s.clear();
		CHECK(s.get_values().empty());
		s.put("fresh");
		// Cursor was reset, so the newly put value is readable.
		CHECK(s.get() == std::optional<std::string>("fresh"));
	}

	TEST_CASE("shared-values constructor writes through") {
		auto values = std::make_shared<std::vector<std::string>>();
		vector_output_stream s(values);
		s.put("shared");
		CHECK(values->size() == 1);
		CHECK(values->at(0) == "shared");
	}

	// Unlike the input stream, this rebuild DOES reset the cursor (it builds a
	// fresh current), while sharing the values -- matching the contract.
	TEST_CASE("rebuild shares values but resets the cursor") {
		auto values = std::make_shared<std::vector<std::string>>();
		vector_output_stream s(values);
		s.put("x");
		CHECK(s.get() == std::optional<std::string>("x"));
		CHECK(s.get() == std::nullopt);
		auto rebuilt = s.rebuild();
		REQUIRE(rebuilt != nullptr);
		// Rebuilt stream sees the same values from the start again.
		auto* vos = dynamic_cast<vector_output_stream*>(rebuilt.get());
		REQUIRE(vos != nullptr);
		CHECK(vos->get() == std::optional<std::string>("x"));
	}

	// The time-point overload lives only on the base class: overriding
	// put(const string&) here HIDES the inherited put(value, time_point), so
	// it must be reached through a base reference. (console_prompt_output_stream
	// avoids this with `using console_output_stream::put;`, but
	// vector_output_stream and file_output_stream do not -- a usability trap
	// for direct users, though harmless for the interpreter, which always
	// holds these as shared_ptr<serialized_constant_output_stream>.)
	TEST_CASE("put via the base time-point overload delegates to put") {
		vector_output_stream s;
		serialized_constant_output_stream& base = s;
		CHECK(base.put("val", 7));
		CHECK(s.get_values() == std::vector<std::string>{"val"});
	}
}

// ---------------------------------------------------------------------------
// file_output_stream / file_input_stream
// ---------------------------------------------------------------------------

TEST_SUITE("file streams") {

	TEST_CASE("written values round-trip through a file") {
		temp_path tf("roundtrip");
		{
			auto out_r = file_output_stream::make(tf.str());
			REQUIRE(out_r.has_value());
			auto& out = out_r.value();
			CHECK(out->put("line one"));
			CHECK(out->put("line two"));
		}   // the last reference closes the file
		CHECK(read_lines(tf.path)
			== std::vector<std::string>{"line one", "line two"});

		auto in_r = file_input_stream::make(tf.str());
		REQUIRE(in_r.has_value());
		auto& in = in_r.value();
		CHECK(in->get() == std::optional<std::string>("line one"));
		CHECK(in->get() == std::optional<std::string>("line two"));
	}

	// The end of a file is the quiet end of the run, as for the console
	// and vector streams: an empty string, not the read-failure nullopt.
	TEST_CASE("reading past the end yields an empty string") {
		temp_path tf("eof");
		{
			auto out_r = file_output_stream::make(tf.str());
			REQUIRE(out_r.has_value());
			CHECK(out_r.value()->put("only"));
		}
		auto in_r = file_input_stream::make(tf.str());
		REQUIRE(in_r.has_value());
		CHECK(in_r.value()->get() == std::optional<std::string>("only"));
		CHECK(in_r.value()->get() == std::optional<std::string>(""));
		CHECK(in_r.value()->get() == std::optional<std::string>(""));
	}

	// A stream whose file never opened is a read failure on every get(),
	// never a run of empty lines.
	TEST_CASE("a file that never opened yields nullopt") {
		const std::string missing = (suite_scratch_dir()
			/ "tau_test_io_context_never_opened.in").string();
		std::error_code ec;
		std::filesystem::remove(missing, ec);
		file_input_stream in(missing);
		CHECK(!in.get().has_value());
		CHECK(!in.get().has_value());
	}

	TEST_CASE("a failed read after blank rows leaves an I/O error") {
		// Supply blank rows, then fail on the read that would normally
		// establish EOF. The first getline must succeed.
		struct failing_buffer : std::stringbuf {
			std::istream& input;
			explicit failing_buffer(std::istream& in)
				: std::stringbuf(" \r\n\t\n", std::ios::in), input(in) {}
			int_type underflow() override {
				input.setstate(std::ios::badbit);
				return traits_type::eof();
			}
		};
		struct reader : file_input_stream {
			using file_input_stream::file_input_stream;
			std::istream& input() { return file; }
		};
		temp_path tf("failed_lookahead");
		std::ofstream(tf.path).close();
		reader in(tf.str());
		REQUIRE(in.input().good());
		failing_buffer buf(in.input());
		auto* original = in.input().rdbuf(&buf);
		(void)take_pending_report();
		auto value = in.get();
		in.input().rdbuf(original);
		report rep = take_pending_report();
		CHECK_FALSE(value.has_value());
		CHECK(report_has_code(rep, code::io_error));
		std::stringstream os;
		rep.print(os);
		CHECK(os.str().find("failed to read file") != std::string::npos);
		CHECK(os.str().find("failed_lookahead") != std::string::npos);
	}

	TEST_CASE("only trailing blank rows end input quietly") {
		temp_path tf("trailing_blanks");
		std::ofstream(tf.path) << " \n\t\n";
		file_input_stream in(tf.str());
		(void)take_pending_report();
		CHECK(in.get() == std::optional<std::string>(""));
		CHECK(!report_has_code(take_pending_report(), code::io_error));
	}

	// The error for a blank row looks ahead to the value row after it. That is
	// the row of the next step, and the blank one stays that of its own step,
	// also when the step is asked for again.
	TEST_CASE("a blank row error keeps the value row after it") {
		temp_path tf("blank_keeps_next");
		std::ofstream(tf.path) << "1\n\n0\n1\n";
		file_input_stream in(tf.str());
		(void)take_pending_report();
		CHECK(in.get(0) == std::optional<std::string>("1"));
		CHECK(!in.get(1).has_value());
		// a row with no value, not a failure to read the file
		report rep = take_pending_report();
		CHECK(report_has_code(rep, code::parse_error));
		CHECK(!report_has_code(rep, code::io_error));
		CHECK(!in.get(1).has_value());
		CHECK(report_has_code(take_pending_report(), code::parse_error));
		CHECK(in.get(2) == std::optional<std::string>("0"));
		CHECK(in.get(3) == std::optional<std::string>("1"));
		CHECK(in.get(4) == std::optional<std::string>(""));
	}

	TEST_CASE("each blank row is a row") {
		temp_path tf("two_blank_rows");
		std::ofstream(tf.path) << "a\n\n\nd\n";
		file_input_stream in(tf.str());
		(void)take_pending_report();
		CHECK(in.get(0) == std::optional<std::string>("a"));
		CHECK(!in.get(1).has_value());
		CHECK(!in.get(2).has_value());
		CHECK(in.get(3) == std::optional<std::string>("d"));
		(void)take_pending_report();
	}

	// Control: without a blank row every row is read in order.
	TEST_CASE("rows without a blank row are read in order") {
		temp_path tf("no_blank_in_order");
		std::ofstream(tf.path) << "1\n0\n1\n";
		file_input_stream in(tf.str());
		(void)take_pending_report();
		CHECK(in.get(0) == std::optional<std::string>("1"));
		CHECK(in.get(1) == std::optional<std::string>("0"));
		CHECK(in.get(2) == std::optional<std::string>("1"));
		CHECK(!report_has_code(take_pending_report(), code::io_error));
	}

	// Row k belongs to step k, also for the first read.
	TEST_CASE("the first read of a file takes the row of its step") {
		temp_path tf("first_read_late");
		std::ofstream(tf.path) << "a\nb\nc\nd\n";
		file_input_stream in(tf.str());
		CHECK(in.get(2) == std::optional<std::string>("c"));
		CHECK(in.get(2) == std::optional<std::string>("c"));
		CHECK(in.get(3) == std::optional<std::string>("d"));
		CHECK(in.get(4) == std::optional<std::string>(""));
	}

	TEST_CASE("a first read past the last row ends the input") {
		temp_path tf("first_read_past_end");
		std::ofstream(tf.path) << "a\nb\n";
		file_input_stream in(tf.str());
		(void)take_pending_report();
		CHECK(in.get(5) == std::optional<std::string>(""));
		CHECK(!report_has_code(take_pending_report(), code::io_error));
	}

	// A run put back to an earlier step reads the row of that step, also
	// after the end of the file; the byte order mark is dropped again.
	TEST_CASE("an earlier step reads its own row again") {
		temp_path tf("earlier_step");
		std::ofstream(tf.path) << "\xEF\xBB\xBF" "a\nb\nc\n";
		file_input_stream in(tf.str());
		CHECK(in.get(0) == std::optional<std::string>("a"));
		CHECK(in.get(2) == std::optional<std::string>("c"));
		CHECK(in.get(3) == std::optional<std::string>(""));
		CHECK(in.get(1) == std::optional<std::string>("b"));
		CHECK(in.get(2) == std::optional<std::string>("c"));
		CHECK(in.get(0) == std::optional<std::string>("a"));
		CHECK(in.get(1) == std::optional<std::string>("b"));
	}

#if defined(__linux__) && defined(__GLIBCXX__)
	// A pipe is read once: an earlier step is an error, not another row.
	TEST_CASE("an earlier step of a pipe is an error") {
		int fd[2];
		REQUIRE(::pipe(fd) == 0);
		const std::string rows = "a\nb\nc\n";
		REQUIRE(::write(fd[1], rows.data(), rows.size())
			== static_cast<ssize_t>(rows.size()));
		::close(fd[1]);
		{
			file_input_stream in("/dev/fd/" + std::to_string(fd[0]));
			(void)take_pending_report();
			CHECK(in.get(1) == std::optional<std::string>("b"));
			CHECK(!in.get(0).has_value());
			CHECK(report_has_code(take_pending_report(), code::io_error));
			CHECK(in.get(2) == std::optional<std::string>("c"));
		}
		::close(fd[0]);
	}

	// A read that fails answers nullopt with a pending report naming the
	// file, as get() promises. A directory opens here, and reading it sets
	// badbit: get() left no report, and a run said only "failed to read
	// from the input stream", without the cause.
	TEST_CASE("a failed read leaves a report naming the file") {
		const auto dir = suite_scratch_dir()
			/ "tau_test_io_context_directory_input";
		std::filesystem::create_directories(dir);
		auto in = file_input_stream::make(dir.string());
		REQUIRE(in.has_value());
		(void)take_pending_report();
		CHECK(!in.value()->get().has_value());
		report rep = take_pending_report();
		CHECK(report_has_code(rep, code::io_error));
		std::stringstream os;
		rep.print(os);
		CHECK(os.str().find("failed to read file") != std::string::npos);
	}
#endif

	// The failure branch of the file_output_stream constructor: a path whose
	// parent directory does not exist cannot be opened for writing. make()
	// reports it rather than throwing, and no stream is handed back.
	TEST_CASE("opening an unwritable output path does not throw") {
		const std::string bad =
			(suite_scratch_dir() / "tau_test_io_context_absent_dir"
				/ "out.txt").string();
		REQUIRE(!std::filesystem::exists(
			std::filesystem::path(bad).parent_path()));
		auto out = file_output_stream::make(bad);
		REQUIRE(out.has_error());
		CHECK(report_has_code(out.report(), code::io_error));
	}

	// Opening a missing file reports the failure rather than throwing; no
	// stream is handed back, so get() cannot supply an endless run of empty
	// lines (AP2-6). This is the failure branch of the constructor.
	TEST_CASE("opening a missing file does not throw") {
		const std::string missing =
			(suite_scratch_dir() / "tau_test_io_context_definitely_absent")
				.string();
		std::error_code ec;
		std::filesystem::remove(missing, ec);
		auto in = file_input_stream::make(missing);
		REQUIRE(in.has_error());
		CHECK(report_has_code(in.report(), code::io_error));
	}

	TEST_CASE("file_input_stream rebuild rereads from the beginning") {
		temp_path tf("in_rebuild");
		{
			auto out_r = file_output_stream::make(tf.str());
			REQUIRE(out_r.has_value());
			CHECK(out_r.value()->put("alpha"));
			CHECK(out_r.value()->put("beta"));
		}
		auto in_r = file_input_stream::make(tf.str());
		REQUIRE(in_r.has_value());
		auto& in = in_r.value();
		CHECK(in->get() == std::optional<std::string>("alpha"));
		auto rebuilt = in->rebuild();
		REQUIRE(rebuilt != nullptr);
		// Contrast with vector_input_stream::rebuild(), which continues from
		// the cursor: this one REWINDS. See the long comment on
		// "rebuild CONTINUES from the cursor" above -- these two
		// implementations of the same virtual disagree, and a mid-run
		// interpreter::update() would replay inputs through this one.
		CHECK(rebuilt->get() == std::optional<std::string>("alpha"));
	}

	TEST_CASE("file_output_stream rebuild reopens the file") {
		temp_path tf("out_rebuild");
		auto out_r = file_output_stream::make(tf.str());
		REQUIRE(out_r.has_value());
		CHECK(out_r.value()->put("first"));
		auto rebuilt = out_r.value()->rebuild();
		REQUIRE(rebuilt != nullptr);
		CHECK(rebuilt->put("second"));
	}

	// As with vector_output_stream, the time-point overload is hidden by the
	// put(const string&) override and must be reached via the base class.
	TEST_CASE("put through the base time-point overload writes the value") {
		temp_path tf("tp");
		{
			auto out_r = file_output_stream::make(tf.str());
			REQUIRE(out_r.has_value());
			serialized_constant_output_stream& base = *out_r.value();
			CHECK(base.put("tpvalue", 3));
		}
		CHECK(read_lines(tf.path) == std::vector<std::string>{"tpvalue"});
	}

	// Regression guard for an ordinary NAMED output file: a fresh open must
	// still start from a clean, truncated file -- this is the behaviour the
	// /dev/stdout fix below deliberately leaves untouched (a fresh `run`
	// should not accumulate a previous run's leftover content). Pinning it
	// explicitly since the /dev/stdout fix lives in the very same
	// constructor/put() this exercises.
	TEST_CASE("a fresh open of an ordinary named file truncates prior content") {
		temp_path tf("truncate");
		{
			auto out_r = file_output_stream::make(tf.str());
			REQUIRE(out_r.has_value());
			CHECK(out_r.value()->put("stale"));
			CHECK(out_r.value()->put("content"));
		}
		CHECK(read_lines(tf.path)
			== std::vector<std::string>{"stale", "content"});
		{
			// Re-open the SAME path fresh (same as a new `run` would): the
			// old two lines must be gone, not appended to.
			auto out_r = file_output_stream::make(tf.str());
			REQUIRE(out_r.has_value());
			CHECK(out_r.value()->put("fresh"));
		}
		CHECK(read_lines(tf.path) == std::vector<std::string>{"fresh"});
	}

	// Opening "/dev/stdout" as an ordinary named file creates a SECOND,
	// independent file description on the same underlying file std::cout
	// already writes to (fd 1); the two descriptions' independently-tracked
	// offsets, combined with the default open mode's truncation, produced
	// NUL-byte holes once both were flushed to a regular (seekable) file
	// (144 NUL bytes reproduced against the pre-fix binaries; zero on a
	// pipe, since a pipe has no offset concept to corrupt). The fix routes
	// "/dev/stdout"/"/dev/stderr" through the process's own
	// std::cout/std::cerr instead of opening a private ofstream on the same
	// path, sidestepping the dual-description problem entirely rather than
	// trying to make two independent descriptions agree on a shared offset.
	// Directly testable via rdbuf redirection. A temp regular file
	// exercising the same write path does not apply here: the fix does NOT
	// touch how ordinary named files are opened at all, only these two
	// specific paths -- see the truncation regression guard above for that
	// unchanged path instead.
	TEST_CASE("\"/dev/stdout\" writes through std::cout, not a private file") {
		cout_capture out;
		auto s_r = file_output_stream::make("/dev/stdout");
		REQUIRE(s_r.has_value());
		CHECK(s_r.value()->put("hello"));
		CHECK(out.str() == "hello\n");
	}
	TEST_CASE("\"/dev/stderr\" writes through std::cerr, not a private file") {
		cerr_capture err;
		auto s_r = file_output_stream::make("/dev/stderr");
		REQUIRE(s_r.has_value());
		CHECK(s_r.value()->put("world"));
		CHECK(err.str() == "world\n");
	}
}

// ---------------------------------------------------------------------------
// repl_pending_input_stream
// ---------------------------------------------------------------------------

TEST_SUITE("repl_pending_input_stream") {

	TEST_CASE("a fresh stream is not awaiting") {
		repl_pending_input_stream s;
		CHECK(!s.awaiting());
	}

	// With no value set, get() flags the stream as awaiting and returns "" so
	// the interpreter step stops cleanly (no exceptions, for WASM).
	TEST_CASE("get with no pending value flags awaiting and returns empty") {
		repl_pending_input_stream s;
		CHECK(s.get() == std::optional<std::string>(std::string{}));
		CHECK(s.awaiting());
		CHECK(s.awaiting_time_point() == 0);
	}

	TEST_CASE("the awaited time point is recorded") {
		repl_pending_input_stream s;
		CHECK(s.get(42) == std::optional<std::string>(std::string{}));
		CHECK(s.awaiting());
		CHECK(s.awaiting_time_point() == 42);
	}

	TEST_CASE("set then get returns the value and clears awaiting") {
		repl_pending_input_stream s;
		CHECK(s.get() == std::optional<std::string>(std::string{}));
		CHECK(s.awaiting());
		s.set("supplied");
		CHECK(!s.awaiting());                     // set() clears the flag
		CHECK(s.get() == std::optional<std::string>("supplied"));
		CHECK(!s.awaiting());
	}

	// A step needing several console inputs is entered once per value the
	// REPL collects (interpreter::read() stops at the first stream without
	// one), so every attempt re-reads the streams that already answered.
	// The value therefore stays available for the whole time point.
	TEST_CASE("the value is re-delivered within the same time point") {
		repl_pending_input_stream s;
		s.set("once");
		CHECK(s.get(3) == std::optional<std::string>("once"));
		CHECK(s.get(3) == std::optional<std::string>("once"));
		CHECK(!s.awaiting());
	}

	// ... and is gone once the step that asked for it has completed.
	TEST_CASE("the value does not carry over to the next time point") {
		repl_pending_input_stream s;
		s.set("once");
		CHECK(s.get(3) == std::optional<std::string>("once"));
		CHECK(s.get(4) == std::optional<std::string>(std::string{}));
		CHECK(s.awaiting());
		CHECK(s.awaiting_time_point() == 4);
	}

	TEST_CASE("rebuild yields a fresh, non-awaiting stream") {
		repl_pending_input_stream s;
		CHECK(s.get() == std::optional<std::string>(std::string{}));
		CHECK(s.awaiting());
		auto rebuilt = s.rebuild();
		REQUIRE(rebuilt != nullptr);
		auto* r = dynamic_cast<repl_pending_input_stream*>(rebuilt.get());
		REQUIRE(r != nullptr);
		CHECK(!r->awaiting());
	}
}

// ---------------------------------------------------------------------------
// console streams
// ---------------------------------------------------------------------------

TEST_SUITE("console_input_stream") {

	TEST_CASE("get reads one line from stdin") {
		cin_redirect in("hello\nworld\n");
		console_input_stream s;
		CHECK(s.get() == std::optional<std::string>("hello"));
		CHECK(s.get() == std::optional<std::string>("world"));
	}

	TEST_CASE("get at end of input yields an empty string") {
		cin_redirect in("");
		console_input_stream s;
		CHECK(s.get() == std::optional<std::string>(std::string{}));
	}

	// A read that fails is no end of input: get() answers nullopt with a
	// pending report, so a run says why it stopped instead of ending quietly.
	TEST_CASE("a failed read leaves a report") {
		struct failing_buffer : std::streambuf {
			int_type underflow() override {
				throw std::ios_base::failure("read error");
			}
		};
		failing_buffer buf;
		auto* saved = std::cin.rdbuf(&buf);
		(void)take_pending_report();
		console_input_stream s;
		auto value = s.get();
		std::cin.clear();
		std::cin.rdbuf(saved);
		report rep = take_pending_report();
		CHECK_FALSE(value.has_value());
		CHECK(report_has_code(rep, code::io_error));
		std::stringstream os;
		rep.print(os);
		CHECK(os.str().find("failed to read from the standard input")
			!= std::string::npos);
	}

	TEST_CASE("rebuild yields a usable stream") {
		console_input_stream s;
		auto rebuilt = s.rebuild();
		REQUIRE(rebuilt != nullptr);
		cin_redirect in("via rebuild\n");
		CHECK(rebuilt->get() == std::optional<std::string>("via rebuild"));
	}
}

TEST_SUITE("console_output_stream") {

	TEST_CASE("put writes the value and a newline to stdout") {
		cout_capture out;
		console_output_stream s;
		CHECK(s.put("printed"));
		CHECK(out.str() == "printed\n");
	}

	TEST_CASE("put reports a failing stdout") {
		failing_cout out;
		console_output_stream s;
		CHECK_FALSE(s.put("lost"));
	}

	TEST_CASE("rebuild yields a usable stream") {
		console_output_stream s;
		auto rebuilt = s.rebuild();
		REQUIRE(rebuilt != nullptr);
		cout_capture out;
		CHECK(rebuilt->put("from rebuild"));
		CHECK(out.str() == "from rebuild\n");
	}
}

TEST_SUITE("console_prompt_input_stream") {

	// The prompt is "<name>[<time_point>]<spacing> := "; the spacing pads
	// the name to the width given at construction (none by default).
	TEST_CASE("get prompts with name and time point, then reads") {
		cin_redirect in("42\n");
		cout_capture out;
		console_prompt_input_stream s("myvar");
		CHECK(s.get(7) == std::optional<std::string>("42"));
		const std::string prompt = out.str();
		CHECK(prompt.find("myvar[7]") != std::string::npos);
		CHECK(prompt.find(":=") != std::string::npos);
	}

	TEST_CASE("the prompt is padded to the given width, not to earlier streams") {
		console_prompt_input_stream wide("a_very_long_prompt_name");
		cin_redirect in("1\n2\n");
		cout_capture out;
		console_prompt_input_stream s("v");
		// a terminal shows the line that is typed itself
		const bool typed = idni::term::is_tty(stdin);
		const std::string first = typed ? "v[0] := " : "v[0] := 1\n";
		CHECK(s.get(0) == std::optional<std::string>("1"));
		CHECK(out.str() == first);
		console_prompt_input_stream padded("v", 3);
		CHECK(padded.get(1) == std::optional<std::string>("2"));
		CHECK(out.str() == first + (typed ? "v[1]   := "
			: "v[1]   := 2\n"));
	}

	TEST_CASE("an empty read ends the prompt line once") {
		cin_redirect in("\n");
		cout_capture out;
		console_prompt_input_stream s("v");
		CHECK(s.get(0) == std::optional<std::string>(""));
		CHECK(out.str() == "v[0] := \n");
	}

	TEST_CASE("the inherited no-prompt get does not print") {
		cin_redirect in("plain\n");
		cout_capture out;
		console_prompt_input_stream s("v");
		CHECK(s.get() == std::optional<std::string>("plain"));
		CHECK(out.str().empty());
	}

	TEST_CASE("rebuild preserves the prompt name") {
		console_prompt_input_stream s("kept");
		auto rebuilt = s.rebuild();
		REQUIRE(rebuilt != nullptr);
		cin_redirect in("v\n");
		cout_capture out;
		CHECK(rebuilt->get(1) == std::optional<std::string>("v"));
		CHECK(out.str().find("kept[1]") != std::string::npos);
	}
}

// ---------------------------------------------------------------------------
// ADT tuple streams (adt_tuple_reader / adt_tuple_writer)
// ---------------------------------------------------------------------------

namespace {

// component.io_var/base_type are unused by adt_tuple_reader/adt_tuple_writer
// (both only ever consult component.path -- see adt_build_shape and
// adt_tuple_writer::format in io_context.tmpl.h), so these tests leave them
// default (null) and only fill in the paths that actually drive behaviour.
adt_stream_component<node_t> adt_test_component(std::vector<std::string> path) {
	adt_stream_component<node_t> c;
	for (const auto& p : path) c.path.push_back(dict(p));
	c.io_var = htref{};
	c.base_type = nullptr;
	return c;
}

// layout: { a }, { p, x } -- matches the "a"/"p.x" shape used throughout
// this suite (mirrors the brief's own sketch).
adt_stream_layout<node_t> adt_test_layout() {
	adt_stream_layout<node_t> layout;
	layout.root_name_sid = dict("root");
	layout.is_input = true;
	layout.stream_id = 0;
	layout.components = {
		adt_test_component({"a"}),
		adt_test_component({"p", "x"}),
	};
	return layout;
}

// The leaf as a member stream answers it: nullopt on a failure.
std::optional<std::string> leaf_of(adt_tuple_reader<node_t>& reader,
	size_t time_point, const std::vector<size_t>& path)
{
	auto leaf = reader.leaf(time_point, path);
	if (!leaf.has_value()) return std::nullopt;
	return leaf.value();
}

// Whether an error or a warning of @p rep carries @p text in its message.
bool report_mentions(const report& rep, std::string_view text) {
	for (const auto& n : rep.nodes())
		if (!diag::is_info(n.tag)
			&& std::string_view(rep.str(n.key)).find(text)
				!= std::string_view::npos) return true;
	return false;
}

} // namespace

TEST_SUITE("adt tuple streams") {

	TEST_CASE("reader routes leaves") {
		// Also exercises per-time-point memoization: the vector stream
		// supplies only ONE line, so if leaf() re-read the physical stream
		// for the second member instead of reusing the first parse, the
		// sequential vector_input_stream would already be exhausted and the
		// second leaf() call below would fail.
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"{ a: \"0\", p: { x: \"1\" } }"
			}), layout);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::optional<std::string>("0"));
		CHECK(leaf_of(reader, 0, { dict("p"), dict("x") }) == std::optional<std::string>("1"));
	}

	// Regression test for a Critical review finding on the REPL `run`
	// integration (repl_evaluator.tmpl.h/interpreter.tmpl.h): an empty
	// physical read (the REPL's non-blocking repl_pending_input_stream
	// "awaiting" a value, or a plain exhausted vector_input_stream/
	// file_input_stream/EOF console) used to make leaf() return nullopt --
	// the SAME thing a genuine parse/validation failure returns -- so
	// interpreter::read() took its noisy `!maybe_line.has_value()`
	// LOG_ERROR branch on every single awaiting/EOF cycle, not just on an
	// actual failure. A plain (non-tuple) stream's own get() never has
	// this problem: it already returns a PRESENT-but-empty string for
	// exactly this case ("exhaustion yields an empty string, not nullopt",
	// vector_input_stream suite above) which read() treats as its quiet
	// `line.empty()` end-of-input path. leaf() must mirror that contract.
	TEST_CASE("reader propagates an empty physical read as an empty leaf, "
		  "not an error")
	{
		auto layout = adt_test_layout();
		// A default-constructed vector_input_stream is immediately
		// exhausted: get() returns std::optional<std::string>("").
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(), layout);
		auto leaf = leaf_of(reader, 0, { dict("a") });
		CHECK(leaf.has_value());             // NOT nullopt/an error
		CHECK(*leaf == "");
	}

	// Two calls for the SAME time point, both empty: the empty result must
	// not be memoized as a permanent failure (unlike a genuine parse
	// failure, see "reader rejects malformed wire input" below) -- a later
	// call for the same time point (the REPL re-driving this reader's
	// physical stream after the user answers) has to re-consult the
	// physical stream each time, not get stuck on a stale "no value yet".
	TEST_CASE("an empty read is not memoized as a failure") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(), layout);
		CHECK(leaf_of(reader, 0, { dict("a") }).has_value());
		CHECK(*leaf_of(reader, 0, { dict("a") }) == "");
		CHECK(*leaf_of(reader, 0, { dict("p"), dict("x") }) == "");
	}

	TEST_CASE("reader rejects missing key") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"{ a: \"0\" }"
			}), layout);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::nullopt);
	}

	TEST_CASE("reader rejects unknown key") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"{ a: \"0\", z: \"1\" }"
			}), layout);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::nullopt);
	}

	TEST_CASE("reader rejects duplicate key") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"{ a: \"0\", a: \"1\", p: { x: \"1\" } }"
			}), layout);
		auto leaf = reader.leaf(0, { dict("a") });
		CHECK(!leaf.has_value());
		CHECK(report_mentions(leaf.report(), "duplicate key"));
	}

	TEST_CASE("reader rejects a leaf where an object is expected") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"{ a: \"0\", p: \"1\" }"
			}), layout);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::nullopt);
	}

	// A literal nested far deeper than the type is refused up front instead
	// of being parsed recursively (which overflowed the native stack).
	TEST_CASE("reader rejects a literal nested deeper than the type") {
		auto layout = adt_test_layout();
		std::string deep;
		for (int i = 0; i < 100000; ++i) deep += "{ a: ";
		deep += "\"1\"";
		for (int i = 0; i < 100000; ++i) deep += " }";
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(
				std::vector<std::string>{ deep }), layout);
		auto leaf = reader.leaf(0, { dict("a") });
		CHECK(!leaf.has_value());
		CHECK(report_mentions(leaf.report(), "nested deeper"));
	}

	// Braces inside a quoted leaf are text, not nesting.
	TEST_CASE("reader does not count braces inside a quoted leaf") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"{ a: \"{{{{{\", p: { x: \"0\" } }"
			}), layout);
		CHECK(leaf_of(reader, 0, { dict("a") })
			== std::optional<std::string>("{{{{{"));
	}

	TEST_CASE("reader rejects malformed wire input") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"not a tuple literal"
			}), layout);
		auto leaf = reader.leaf(0, { dict("a") });
		CHECK(!leaf.has_value());
		CHECK(report_mentions(leaf.report(), "tuple value"));
	}

	// Regression test for a High review finding: read_time_point used to
	// latch memo_ok=false permanently the first time a malformed line was
	// read for a time point, short-circuiting on every later call WITHOUT
	// ever consulting the physical stream again -- so a corrected value the
	// REPL's user submitted after a bad attempt (continue_running
	// re-entering the SAME time point via repl_pending_input_stream::set())
	// was silently discarded and the stream stayed stuck failing that time
	// point forever, with no escape short of aborting the whole run (a
	// plain, non-tuple stream re-parses fresh on every retry and has no
	// such trap). A vector_input_stream simulates the two successive user
	// attempts as two queued lines: leaf() is called once per attempt here,
	// exactly like continue_running calls it once per resumed step.
	TEST_CASE("a corrected line after a failed one for the SAME time point "
		  "succeeds")
	{
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"not a tuple literal",             // attempt 1: malformed
				"{ a: \"1\", p: { x: \"0\" } }"     // attempt 2: corrected
			}), layout);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::nullopt);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::optional<std::string>("1"));
		CHECK(leaf_of(reader, 0, { dict("p"), dict("x") })
			== std::optional<std::string>("0"));
	}

	// Contrast case: the SAME malformed text resubmitted (not a
	// correction -- e.g. the user retypes the identical mistake) must keep
	// failing, not spuriously succeed from a stale memo. Queues the
	// identical malformed line TWICE, so the second leaf() call's re-read
	// of the physical stream (necessary to tell "same line" from "a
	// correction arrived" apart in the first place) hands back the exact
	// same text; the raw-line comparison then reuses the cached failure
	// instead of re-parsing it. (An empty THIRD read here -- vector_input_
	// stream's own exhaustion-yields-"" contract -- would take the
	// unrelated `empty` path, not `failed`, which is why this only queues
	// and calls leaf() exactly twice.)
	TEST_CASE("resubmitting the exact same malformed line still fails") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"not a tuple literal",
				"not a tuple literal"
			}), layout);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::nullopt);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::nullopt);
	}

	TEST_CASE("writer formats when complete") {
		auto layout = adt_test_layout();
		auto values = std::make_shared<std::vector<std::string>>();
		adt_tuple_writer<node_t> writer(
			std::make_unique<vector_output_stream>(values), layout);
		auto buffering = writer.collect(0, { dict("a") }, "0");
		REQUIRE(buffering.has_value());                     // still buffering
		auto complete = writer.collect(0, { dict("p"), dict("x") }, "1");
		REQUIRE(complete.has_value());                      // completes the record
		REQUIRE(values->size() == 1);
		CHECK(values->at(0) == "{ a: \"0\", p: { x: \"1\" } }");
	}

	TEST_CASE("tuple leaves preserve quotes and literal backslashes") {
		auto layout = adt_test_layout();
		auto lines = std::make_shared<std::vector<std::string>>();
		adt_tuple_writer<node_t> writer(
			std::make_unique<vector_output_stream>(lines), layout);
		// no empty leaf: the reader refuses one (below)
		const std::vector<std::string> text{
			R"(say "yes")", R"(\)", R"(\\)", R"(\n)", R"(")", R"("")",
			R"(a\")", R"("}, b: ")", R"(no quotes)"
		};
		for (size_t i = 0; i < text.size(); ++i) {
			REQUIRE(writer.collect(i, { dict("a") }, text[i]).has_value());
			REQUIRE(writer.collect(i, { dict("p"), dict("x") }, text[i])
				.has_value());
		}
		REQUIRE(lines->size() == text.size());
		CHECK(lines->front() == R"({ a: "say ""yes""", p: { x: "say ""yes""" } })");
		CHECK(lines->at(1) == R"({ a: "\", p: { x: "\" } })");
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(*lines), layout);
		for (size_t i = 0; i < text.size(); ++i) {
			CAPTURE(i);
			CHECK(leaf_of(reader, i, { dict("a") }) == text[i]);
			CHECK(leaf_of(reader, i, { dict("p"), dict("x") }) == text[i]);
		}
	}

	TEST_CASE("a lone interior quote cannot end a tuple leaf early") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				R"({ a: "bad"quote", p: { x: "tail" } })"
			}), layout);
		CHECK_FALSE(leaf_of(reader, 0, { dict("a") }).has_value());
	}

	TEST_CASE("writer keeps separate time points separate") {
		auto layout = adt_test_layout();
		auto values = std::make_shared<std::vector<std::string>>();
		adt_tuple_writer<node_t> writer(
			std::make_unique<vector_output_stream>(values), layout);
		REQUIRE(writer.collect(0, { dict("a") }, "0").has_value());
		REQUIRE(writer.collect(1, { dict("a") }, "10").has_value());
		CHECK(values->empty()); // neither time point complete yet
		REQUIRE(writer.collect(0, { dict("p"), dict("x") }, "1").has_value());
		REQUIRE(writer.collect(1, { dict("p"), dict("x") }, "11").has_value());
		REQUIRE(values->size() == 2);
		CHECK(values->at(0) == "{ a: \"0\", p: { x: \"1\" } }");
		CHECK(values->at(1) == "{ a: \"10\", p: { x: \"11\" } }");
	}

	TEST_CASE("writer rejects a repeated write to the same path at the same time point") {
		// Semantics implemented: a repeat is treated as record corruption --
		// the ENTIRE pending record for that time point is discarded (not
		// just the repeated path), so the record can never complete
		// afterward, even once the genuinely-missing member arrives (it
		// starts a fresh record missing the contributions lost when the
		// duplicate discarded the old one). See adt_tuple_writer::collect's
		// comment (io_context.tmpl.h) for the full rationale.
		auto layout = adt_test_layout();
		auto values = std::make_shared<std::vector<std::string>>();
		adt_tuple_writer<node_t> writer(
			std::make_unique<vector_output_stream>(values), layout);
		auto first = writer.collect(0, { dict("a") }, "0");
		REQUIRE(first.has_value());                         // first write: buffers
		auto repeat = writer.collect(0, { dict("a") }, "1");
		REQUIRE(repeat.has_error());                        // repeat: hard error
		CHECK(report_has_code(repeat.report(), code::runtime_error));
		// The genuinely-missing member arriving afterward starts a FRESH
		// record (still buffering, since it's the only entry so far) that
		// can never complete: "a" was lost when the repeat discarded the
		// old record, and nothing collects it again in this test.
		REQUIRE(writer.collect(0, { dict("p"), dict("x") }, "1").has_value());
		CHECK(values->empty());
	}

	// An empty quoted value must not reach interpreter::read() as a leaf: an
	// empty leaf there means the end of the input. The refused row gives way
	// to the next row, a correction, for every member: no member of the
	// refused row is read.
	TEST_CASE("reader rejects an empty leaf value") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"{ a: \"\", p: { x: \"1\" } }",
				"{ a: \"0\", p: { x: \"2\" } }"
			}), layout);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::nullopt);
		CHECK(leaf_of(reader, 0, { dict("p"), dict("x") })
			== std::optional<std::string>("2"));
		CHECK(leaf_of(reader, 0, { dict("a") })
			== std::optional<std::string>("0"));
	}

	TEST_CASE("reader rejects an empty nested leaf value") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"{ a: \"0\", p: { x: \"\" } }"
			}), layout);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::nullopt);
	}

	TEST_CASE("reader rejects an unknown key at a nested level") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"{ a: \"0\", p: { y: \"1\" } }" // p.y unknown; p.x missing
			}), layout);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::nullopt);
	}

	TEST_CASE("wire hint renders the layout's shape with empty leaves") {
		// The whole-tuple prompt the REPL's continue_running shows for an
		// awaiting tuple console stream (repl_evaluator.tmpl.h).
		auto layout = adt_test_layout();
		CHECK(adt_wire_hint<node_t>(layout) == "{ a: \"\", p: { x: \"\" } }");
	}

	TEST_CASE("reader rejects a nested object where a leaf is expected") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"{ a: { z: \"0\" }, p: { x: \"1\" } }"
			}), layout);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::nullopt);
	}

	TEST_CASE("reader answers nullopt for a path outside the layout") {
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"{ a: \"0\", p: { x: \"1\" } }"
			}), layout);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::optional<std::string>("0"));
		CHECK(leaf_of(reader, 0, { dict("p") }) == std::nullopt);
	}

	TEST_CASE("reader reports a failed physical read") {
		// A file stream whose open failed reports end-of-stream as
		// nullopt, unlike an exhausted vector stream's empty string.
		const std::string missing =
			(suite_scratch_dir() / "tau_test_io_context_adt_absent").string();
		std::error_code ec;
		std::filesystem::remove(missing, ec);
		auto layout = adt_test_layout();
		adt_tuple_reader<node_t> reader(
			std::make_unique<file_input_stream>(missing), layout);
		CHECK(leaf_of(reader, 0, { dict("a") }) == std::nullopt);
	}

	TEST_CASE("a foreign path cannot stand in for a missing tuple member") {
		auto layout = adt_test_layout();
		auto lines = std::make_shared<std::vector<std::string>>();
		adt_tuple_writer<node_t> writer(
			std::make_unique<vector_output_stream>(lines), layout);
		const std::vector<std::vector<size_t>> bad{
			{}, { dict("other") }, { dict("p") },
			{ dict("p"), dict("other") }, { dict("a"), dict("x") }
		};
		for (size_t i = 0; i < bad.size(); ++i) {
			CAPTURE(i);
			REQUIRE(writer.collect(i, { dict("a") }, "old").has_value());
			auto rejected = writer.collect(i, bad[i], "unrelated");
			CHECK(rejected.has_error());
			CHECK(lines->size() == i);
			REQUIRE(writer.collect(i, { dict("p"), dict("x") }, "1")
				.has_value());
			CHECK(lines->size() == i);
			REQUIRE(writer.collect(i, { dict("a") }, "0").has_value());
			REQUIRE(lines->size() == i + 1);
			CHECK(lines->back() == R"({ a: "0", p: { x: "1" } })");
		}
	}

	TEST_CASE("writer reports a failed physical write") {
		const std::string bad =
			(suite_scratch_dir() / "tau_test_io_context_adt_absent_dir"
				/ "out.txt").string();
		REQUIRE(!std::filesystem::exists(
			std::filesystem::path(bad).parent_path()));
		auto layout = adt_test_layout();
		adt_tuple_writer<node_t> writer(
			std::make_unique<file_output_stream>(bad), layout);
		REQUIRE(writer.collect(0, { dict("a") }, "0").has_value());
		auto complete = writer.collect(0, { dict("p"), dict("x") }, "1");
		REQUIRE(complete.has_error());
		CHECK(report_has_code(complete.report(), code::io_error));
	}

	TEST_CASE("member input adapters read their own leaf, sequentially and "
		"after rebuild")
	{
		auto layout = adt_test_layout();
		auto reader = std::make_shared<adt_tuple_reader<node_t>>(
			std::make_unique<vector_input_stream>(std::vector<std::string>{
				"{ a: \"0\", p: { x: \"1\" } }",
				"{ a: \"10\", p: { x: \"11\" } }"
			}), layout);
		auto a = std::make_shared<adt_member_input_stream<node_t>>();
		a->reader = reader;
		a->path = { dict("a") };
		auto x = std::make_shared<adt_member_input_stream<node_t>>();
		x->reader = reader;
		x->path = { dict("p"), dict("x") };
		CHECK(a->get() == std::optional<std::string>("0"));
		CHECK(x->get() == std::optional<std::string>("1"));
		CHECK(a->get() == std::optional<std::string>("10"));
		// The rebuilt adapter shares the reader and keeps the path; its
		// sequential cursor starts again at time point 0, which the
		// reader no longer holds.
		auto rebuilt = x->rebuild();
		REQUIRE(rebuilt != nullptr);
		CHECK(rebuilt->get(1) == std::optional<std::string>("11"));
		auto rm = std::dynamic_pointer_cast<adt_member_input_stream<node_t>>(
			rebuilt);
		REQUIRE(rm != nullptr);
		CHECK(rm->reader == reader);
		CHECK(rm->path == x->path);
	}

	TEST_CASE("a tuple with an unconnected member retains no partial rows") {
		auto layout = adt_test_layout();
		layout.is_input = false;
		tref a = build_canonized_io_var<node_t>("root.a");
		tref x = build_canonized_io_var<node_t>("root.p.x");
		layout.components[0].io_var = tau::geth(a);
		layout.components[1].io_var = tau::geth(x);
		subtree_map<node_t, size_t> connected;
		connected[a] = 0;
		auto lines = std::make_shared<std::vector<std::string>>();
		adt_tuple_writer<node_t> partial(
			std::make_unique<vector_output_stream>(lines), layout, connected);
		for (size_t i = 0; i < 128; ++i)
			REQUIRE(partial.collect(i, { dict("a") }, "0").has_value());
		// A repeat would collide with any retained partial record.
		for (size_t i = 0; i < 128; ++i)
			REQUIRE(partial.collect(i, { dict("a") }, "1").has_value());
		CHECK(lines->empty());

		// A new plan wires both members and can write complete tuples.
		connected[x] = 0;
		adt_tuple_writer<node_t> full(
			std::make_unique<vector_output_stream>(lines), layout, connected);
		REQUIRE(full.collect(0, { dict("p"), dict("x") }, "1").has_value());
		CHECK(lines->empty());
		REQUIRE(full.collect(0, { dict("a") }, "0").has_value());
		REQUIRE(lines->size() == 1);
		CHECK(lines->front() == R"({ a: "0", p: { x: "1" } })");
	}

	TEST_CASE("member output adapters complete a record, sequentially and "
		"after rebuild")
	{
		auto layout = adt_test_layout();
		auto values = std::make_shared<std::vector<std::string>>();
		auto writer = std::make_shared<adt_tuple_writer<node_t>>(
			std::make_unique<vector_output_stream>(values), layout);
		auto a = std::make_shared<adt_member_output_stream<node_t>>();
		a->writer = writer;
		a->path = { dict("a") };
		auto x = std::make_shared<adt_member_output_stream<node_t>>();
		x->writer = writer;
		x->path = { dict("p"), dict("x") };
		CHECK(a->put("0"));
		CHECK(x->put("1"));
		REQUIRE(values->size() == 1);
		CHECK(values->at(0) == "{ a: \"0\", p: { x: \"1\" } }");
		// a's cursor is at time point 1 now; the rebuilt x starts at 0
		// again, whose record is already written, so it is put by time.
		CHECK(a->put("10"));
		auto rebuilt = x->rebuild();
		REQUIRE(rebuilt != nullptr);
		CHECK(rebuilt->put("11", 1));
		REQUIRE(values->size() == 2);
		CHECK(values->at(1) == "{ a: \"10\", p: { x: \"11\" } }");
		// A repeated member at a pending time point fails the put.
		CHECK(a->put("20"));
		CHECK_FALSE(a->put("21", 2));
	}

	TEST_CASE("find_adt_stream_for_member resolves members and rejects strangers") {
		// Built through the real registration path (a tuple io def flattened
		// into ctx), not a hand-rolled layout: the lookup compares against
		// the CANONIZED member io vars the flattener registers.
		io_context<node_t> ctx;
		REQUIRE(tau::get("type Point = {a: sbf, b: sbf}. p:Point := in console. "
			"always p[t] = 0.", { .infer_ba_types = false, .context = &ctx })
			.value_or(nullptr) != nullptr);
		tref member = build_canonized_io_var<node_t>("p.a");
		const adt_stream_layout<node_t>* l =
			find_adt_stream_for_member<node_t>(ctx, member);
		REQUIRE(l != nullptr);
		CHECK(l->root_name_sid == dict("p"));
		tref stranger = build_canonized_io_var<node_t>("q");
		CHECK(find_adt_stream_for_member<node_t>(ctx, stranger) == nullptr);
		ctx.clear();
		CHECK(ctx.adt_streams.empty());
	}
}

TEST_SUITE("io_context registration") {

	TEST_CASE("add_output_file registers an output bound to its file") {
		io_context<node_t> ctx;
		tref var = ctx.add_output_file("o7", tau_type_id<node_t>(),
			"some_output_file.txt");
		REQUIRE(var != nullptr);
		htref h = tree<node_t>::geth(var);
		REQUIRE(ctx.outputs.contains(h));
		CHECK(ctx.outputs.at(h) == dict("some_output_file.txt"));
		CHECK(ctx.type_of(var) == tau_type_id<node_t>());
		CHECK_FALSE(ctx.inputs.contains(h));
	}

	TEST_CASE("a stream named neither as an input nor as an output is "
		"rejected")
	{
		io_context<node_t> ctx;
		auto parsed = tau::get("always zzz[t] = 0.", { .context = &ctx });
		CHECK_FALSE(parsed.has_value());
		CHECK(report_has_code(parsed.report(), code::invalid_input_stream));
		std::ostringstream oss;
		parsed.print(oss);
		CHECK(oss.str().find("zzz") != std::string::npos);
	}
}

TEST_SUITE("console_prompt_output_stream") {

	TEST_CASE("put prints the labelled value") {
		cout_capture out;
		console_prompt_output_stream s("outvar");
		CHECK(s.put("val", 3));
		const std::string printed = out.str();
		CHECK(printed.find("outvar[3]") != std::string::npos);
		CHECK(printed.find(":=") != std::string::npos);
		CHECK(printed.find("val") != std::string::npos);
	}

	TEST_CASE("the inherited no-label put prints only the value") {
		cout_capture out;
		console_prompt_output_stream s("v");
		CHECK(s.put("bare"));
		CHECK(out.str() == "bare\n");
	}

	TEST_CASE("put reports a failing stdout") {
		failing_cout out;
		console_prompt_output_stream s("outvar");
		CHECK_FALSE(s.put("lost", 3));
	}

	TEST_CASE("the label is padded to the given width, not to earlier streams") {
		console_prompt_output_stream wide("a_very_long_label_name");
		cout_capture out;
		console_prompt_output_stream s("o1");
		CHECK(s.put("v", 2));
		CHECK(out.str() == "o1[2] := v\n");
		console_prompt_output_stream padded("o1", 4);
		CHECK(padded.put("v", 3));
		CHECK(out.str() == "o1[2] := v\no1[3]   := v\n");
		CHECK(padded.rebuild()->put("w", 4));
		CHECK(out.str().ends_with("o1[4]   := w\n"));
	}

	TEST_CASE("rebuild preserves the label name") {
		console_prompt_output_stream s("label");
		auto rebuilt = s.rebuild();
		REQUIRE(rebuilt != nullptr);
		cout_capture out;
		CHECK(rebuilt->put("v", 2));
		CHECK(out.str().find("label[2]") != std::string::npos);
	}
}

// From feature/ltl-rebased: the only io_context entry point the suites above
// do not reach directly. `spacing` is what pads the REPL prompt built in
// console_prompt_input_stream, so its three branches are worth pinning on
// their own rather than through a prompt string.
TEST_SUITE("spacing") {

	TEST_CASE("name shorter than max_length pads with the difference in spaces") {
		CHECK(spacing("abc", 5) == "  ");
	}

	TEST_CASE("name exactly max_length long pads with nothing") {
		CHECK(spacing("abcde", 5) == "");
	}

	TEST_CASE("name longer than max_length pads with nothing") {
		CHECK(spacing("abcdefg", 5) == "");
	}
}

// A line that names its stream and step is the value of that read alone.
TEST_SUITE("named input lines") {

	static std::string read(const std::string& line) {
		auto r = read_named_input_line(line);
		return !r ? "none" : r->stream + "|" + std::to_string(r->step) + "|"
			+ r->value;
	}

	TEST_CASE("what is one") {
		CHECK(read("i2[0] := {3}") == "i2|0|{3}");
		CHECK(read("  i2[12]   : bv[3]  :=  {3}:bv[3] ") == "i2|12|{3}:bv[3]");
		CHECK(read("p.x[1]:=1") == "p.x|1|1");
		CHECK(read("i1[2] := always o1[t] = 0.") == "i1|2|always o1[t] = 0.");
		CHECK(read("i1[2] := f(x) := x'. always o1[t] = f(o1[t]).")
			== "i1|2|f(x) := x'. always o1[t] = f(o1[t]).");
		CHECK(read("i1[2] :=") == "i1|2|");
	}

	TEST_CASE("what is none") {
		for (const char* line : { "", "3", "{3}:bv[3]", "always o1[0] = 1",
			"o1[0] = 1 && o2[t] = 1", "f(x) := x'. always o1[t] = 0",
			"f[0](x) := x", "i1 : tau := in console", "i1[t] := 1",
			"i1[] := 1", "2[0] := 1", "i1[0]", "i1[-1] := 0",
			"i1[12345678901] := 0", "{ i1[0] := 1 }" })
		{
			CAPTURE(line);
			CHECK(read(line) == "none");
		}
	}

	TEST_CASE("the console stream keeps a line for the read it names") {
		stdin_named_lines().clear();
		console_prompt_input_stream one("nl1"), two("nl2");
		// step 0 reads nl1 only: the line for nl2[0] is left unused
		cin_redirect in("nl2[0] := 7\nnl1[0] := 5\nnl2[1] := 6\nnl1[1] := 8\n9\n");
		cout_capture out;
		CHECK(one.get(0) == std::optional<std::string>("5"));
		CHECK(one.get(1) == std::optional<std::string>("8"));
		CHECK(two.get(1) == std::optional<std::string>("6"));
		// a bare line is the value asked for
		CHECK(one.get(2) == std::optional<std::string>("9"));
		CHECK(out.str().find("nl2[1] := 6\n") != std::string::npos);
		// and the end of the input ends it
		CHECK(one.get(3) == std::optional<std::string>(""));
		stdin_named_lines().clear();
	}

	TEST_CASE("a name that is no input stream is no name") {
		console_prompt_input_stream s("nl3");
		cin_redirect in("other[0] := 1\n");
		cout_capture out;
		CHECK(s.get(0) == std::optional<std::string>("other[0] := 1"));
	}
}
