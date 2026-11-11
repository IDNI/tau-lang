// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// bv_no_arith_bench: closed formulas unrolled from bitvector programs without
// arithmetic, each run through anti_prenexing::anti_prenex in its own child
// and judged against the answer its generator argues for. Up to
// --check-max-width the solver is asked first; when it disagrees with that
// answer the row is GENERATOR? and the engine is not judged on it. CSV on
// stdout, one row per instance, then a summary line per family. The exit code
// is 1 when some answer is WRONG, 2 on a bad command line, 0 otherwise.

#include "common/cli.h"
#include "common/engine.h"
#include "common/runner.h"
#include "families.h"

#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <map>

using namespace bench;
using namespace bv_bench;

namespace {

struct family_entry {
	const char* id;
	const char* name;
	std::vector<knob> knobs;
	std::vector<instance> (*instances)(const grid&);
};

const std::vector<family_entry> families = {
	{ "7",  "prediction",
		{ { "k", "lookback" }, { "m", "streams" } }, family_7 },
	{ "8",  "round-robin arbiter",
		{ { "k", "clients" }, { "d", "lookback" } }, family_8 },
	{ "1",  "width thresholds",
		{ { "k", "W1 outputs" }, { "m", "W2 lookback" } }, family_1 },
	{ "2",  "pigeonhole", { { "k", "holes" } }, family_2 },
	{ "4a", "sim generator port",
		{ { "config", "grid row: 0-3 small; 4-6 medium; 7-9 practical" },
		  { "inputs", "input streams" }, { "outputs", "output streams" },
		  { "lookback", "largest lag drawn" },
		  { "lags", "lags drawn from 1..lookback" },
		  { "depth", "decision-tree depth" },
		  { "params", "free parameters" },
		  { "sabotage", "0 none (T); 1 input (F); 2 conflict (F)" } },
		family_4a },
	{ "4b", "templates",
		{ { "template", "0 access control; 1 accumulator; 2 work queue" },
		  { "variant", "0 T; 1 F; the work queue keeps the widths with "
			"that verdict" },
		  { "copies", "independent copies side by side" },
		  { "d", "work-queue lookback" } },
		family_4b },
};

const char* const options_text =
R"(usage: bv_no_arith_bench [options]
  --family LIST          families to run, from 7,8,1,2,4a,4b
                         (default: all of them)
  --widths LIST          bv widths n
  --steps LIST           horizons T; a formula covers the steps 0..T
  --knob NAME=LIST       a family knob, e.g. --knob k=1,2 (repeatable)
  --timeout SECONDS      wall-clock limit per child, counted from the end of
                         its formula's parse (default 60)
  --parse-timeout SECONDS
                         wall-clock limit on that parse (default 120)
  --mem MB               memory per child beyond its parsed input (default 4096)
  --check-max-width N    the solver checks the expected answer up to this
                         width (default 4)
  --check-timeout SECONDS
                         wall-clock limit for that solver check (default 5)
  --seed S, --count N    seed and programs per point, for generated families
  --print-formula        print each formula as a `#` line before its row
  --smoke                the smoke sweep; also what no option at all runs
A LIST is comma-separated unsigned integers. A list or knob not given takes
the family's full default, or its smoke default under --smoke.
)";

const usage<family_entry> help{ "bv_no_arith_bench", options_text,
	families };

struct options {
	std::vector<const family_entry*> selected;
	grid g;
	limits lim{ 60, 4096, 120 };
	unsigned check_max_width = 4;
	double check_timeout_s = 5;
	bool print_formula = false;
};

options parse_options(int argc, char** argv) {
	options opt;
	opt.g.smoke = argc == 1;
	std::string family_list;
	for (int a = 1; a < argc; ++a) {
		const std::string flag = argv[a];
		auto value = [&]() -> std::string {
			if (a + 1 >= argc)
				throw std::invalid_argument(flag + " needs a value");
			return argv[++a];
		};
		if (flag == "--family") family_list = value();
		else if (flag == "--widths") opt.g.given["width"] = to_list(value(), flag);
		else if (flag == "--steps") opt.g.given["steps"] = to_list(value(), flag);
		else if (flag == "--knob") {
			const std::string kv = value();
			const size_t eq = kv.find('=');
			if (eq == std::string::npos || eq == 0)
				throw std::invalid_argument(
					"--knob wants NAME=LIST, got '" + kv + "'");
			opt.g.given[kv.substr(0, eq)] = to_list(kv.substr(eq + 1), flag);
		}
		else if (flag == "--timeout") opt.lim.timeout_s = to_seconds(value(), flag);
		else if (flag == "--parse-timeout")
			opt.lim.parse_timeout_s = to_seconds(value(), flag);
		else if (flag == "--mem") opt.lim.mem_mb = to_unsigned(value(), flag);
		else if (flag == "--check-max-width")
			opt.check_max_width = to_unsigned(value(), flag);
		else if (flag == "--check-timeout")
			opt.check_timeout_s = to_seconds(value(), flag);
		else if (flag == "--seed") opt.g.seed = to_unsigned(value(), flag);
		else if (flag == "--count") opt.g.count = to_unsigned(value(), flag);
		else if (flag == "--print-formula") opt.print_formula = true;
		else if (flag == "--smoke") opt.g.smoke = true;
		else if (flag == "--help" || flag == "-h") {
			help.print(std::cout);
			std::exit(0);
		}
		else throw std::invalid_argument("unknown option '" + flag + "'");
	}
	if (opt.lim.mem_mb == 0)
		throw std::invalid_argument("--mem must be at least 1");

	opt.selected = select_families(family_list, families);
	check_knobs(opt.g.given, opt.selected);
	return opt;
}

struct row {
	std::string oracle = "-";
	std::string result;
	std::string status;
	double ms;
	double parse_ms;
	std::string binders;
};

row judge(const instance& in, const options& opt) {
	row r;
	if (in.width <= opt.check_max_width)
		r.oracle = word(run_in_child({ opt.check_timeout_s, opt.lim.mem_mb,
			opt.lim.parse_timeout_s },
			[&] { return oracle_verdict(in.formula); }));
	const child_run engine = run_in_child(opt.lim,
		[&] { return engine_verdict(in.formula, opt.lim.timeout_s); });
	const bool answered = engine.how == child_run::end::answered;
	r.result = word(engine);
	r.ms = answered ? engine.answer.ms : engine.ms;
	r.parse_ms = engine.parse_ms;
	if (answered) r.binders = std::to_string(engine.answer.binders);
	r.status = outcome(r.oracle, engine, in.expected);
	return r;
}

} // namespace

int main(int argc, char** argv) {
	options opt;
	try { opt = parse_options(argc, argv); }
	catch (const std::invalid_argument& e) { help.fail(e.what()); }
	std::cout << std::fixed << std::setprecision(1)
		<< "family,variant,params,width,steps,expected,oracle,result,"
		   "status,ms,binders_left,parse_ms\n";
	bool wrong = false;
	for (const family_entry* f : opt.selected) {
		std::vector<instance> instances;
		try { instances = f->instances(opt.g); }
		catch (const std::exception& e) { help.fail(e.what()); }
		std::map<std::string, size_t> tally;
		double total_ms = 0;
		for (const instance& in : instances) {
			if (opt.print_formula) std::cout << "# formula " << f->id
				<< ',' << in.variant << ',' << in.params << ','
				<< in.width << ',' << in.steps << ": " << in.formula
				<< '\n';
			const row r = judge(in, opt);
			std::cout << f->id << ',' << in.variant << ',' << in.params
				<< ',' << in.width << ',' << in.steps << ','
				<< in.expected << ',' << r.oracle << ',' << r.result
				<< ',' << r.status << ',' << r.ms << ',' << r.binders
				<< ',' << r.parse_ms << std::endl;
			++tally[r.status];
			total_ms += r.ms;
			wrong |= r.status == "WRONG";
		}
		std::cout << "# summary family " << f->id << " (" << f->name
			<< "): instances=" << instances.size();
		for (const char* s : outcomes) std::cout << ' ' << s << '='
			<< tally[s];
		std::cout << " ms=" << total_ms << std::endl;
	}
	return wrong ? 1 : 0;
}
