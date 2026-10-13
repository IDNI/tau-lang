// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// linear_arith_bench: closed formulas unrolled from bitvector programs with
// linear arithmetic, read as R (realizable), S (exists everything) or V (for
// all, a controller implying the specification), each run through
// anti_prenexing::anti_prenex in its own child, one after the other, and
// judged against the family's expected answer. On the tiny tier the solver is
// asked first; when it disagrees with the expected answer the row is
// GENERATOR? and the engine is not judged on it. --check-only asks the solver
// alone. CSV on stdout, one row per instance, then a summary line per family
// and reading. --validate runs no engine either: it compares each closed form
// with the family's reference model. The exit code is 1 when some answer is
// WRONG or GENERATOR?, or some closed form disagrees, 2 on a bad command
// line, 0 otherwise.

#include "common/cli.h"
#include "common/engine.h"
#include "common/runner.h"
#include "families.h"

#include <algorithm>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <map>

using namespace bench;
using namespace la_bench;

namespace {

struct family_entry {
	const char* id;
	const char* name;
	std::vector<knob> knobs;
	std::vector<instance> (*instances)(const grid&);
	std::vector<validation> (*validate)(const grid&);
};

const std::vector<family_entry> families = {
	{ "A1", "thermostat",
		{ { "k", "rooms" },
		  { "edge", "the threshold of the one-room R and S points: 0 band "
			"width, 1 heating drift, 2 cooling drift" } },
		family_a1, validate_a1 },
	{ "A2", "reservoir chain",
		{ { "k", "tanks" }, { "m", "the weak tank, 0 for none" } },
		family_a2, validate_a2 },
	{ "A3", "pursuit",
		{ { "k", "coordinates" },
		  { "metric", "0 the distance per coordinate, 1 the L1 distance "
			"(k = 2)" } },
		family_a3, validate_a3 },
	{ "B1", "deadline scheduler",
		{ { "k", "clients" }, { "d", "deadline" },
		  { "R", "the request clamp" } },
		family_b1, validate_b1 },
	{ "B2", "inventory with lead time", { { "L", "lead time" } },
		family_b2, validate_b2 },
	{ "C1", "sequence windows",
		{ { "k", "packets per step" },
		  { "state", "1 for a receiver that keeps its expected number" } },
		family_c1, validate_c1 },
	{ "D1", "signal processing",
		{ { "sub", "1 to 5: a moving sum, b CIC, c smoothing, d Fletcher, "
			"e bit growth" },
		  { "D", "window or lag" }, { "N", "CIC stages" },
		  { "b", "input bits" }, { "k", "smoothing shift" } },
		family_d1, validate_d1 },
	{ "D2", "mixed bitwise and arithmetic",
		{ { "m", "inputs" }, { "terms", "random terms" },
		  { "coef", "0 small coefficients, 1 up to 2^(n-1)" },
		  { "seed", "the generator's seed" } },
		family_d2, validate_d2 },
	{ "M0", "ledger core",
		{ { "k", "accounts" }, { "m", "transactions per block" } },
		family_m0, validate_m0 },
	{ "M1", "spending caps",
		{ { "vest", "0 the window limit, 1 vesting" }, { "k", "accounts" },
		  { "d", "window" }, { "D", "deadline" },
		  { "R", "the request clamp" }, { "cliff", "the vesting cliff" } },
		family_m1, validate_m1 },
	{ "M2", "multisig quorum",
		{ { "k", "signers" }, { "f", "byzantine signers" },
		  { "weights", "0 unit, 1 random from 1 to 3" },
		  { "seed", "the weights' seed" } },
		family_m2, validate_m2 },
	{ "M4", "batch auction",
		{ { "k", "orders per side" }, { "Q", "the quantity clamp" } },
		family_m4, validate_m4 },
};

const char* const options_text =
R"(usage: linear_arith_bench [options]
  --family LIST          families to run, from A1,A2,A3,B1,B2,C1,D1,D2,
                         M0,M1,M2,M4 (default: all of them)
  --tier NAME            tiny or small (default tiny; small under --validate)
  --reading LIST         readings from R,S,V (default all of them)
  --widths LIST          bv widths n (default: each point's least width
                         and 8, or the family's own list where the answer
                         depends on the width)
  --steps LIST           horizons T; a formula covers the steps 0..T
  --knob NAME=LIST       a family knob, e.g. --knob k=1,2 (repeatable)
  --timeout SECONDS      wall-clock limit per instance (default 60)
  --mem-mb MB            memory per instance beyond its parsed input
                         (default 12288)
  --check-timeout SECONDS
                         wall-clock limit of the solver check on the tiny
                         tier (default 10)
  --instances LIST       only the instances with these indices, the first
                         CSV column, within each family
  --check-only           ask the solver for every instance, not the engine
  --print-formula        print each formula as a `#` line before its row
  --validate             compare every closed form with the reference model
                         instead of running the engine
A LIST is comma-separated; a list or knob not given takes the tier's default.
)";

const usage<family_entry> help{ "linear_arith_bench", options_text,
	families };

const char* name(reading r) {
	switch (r) {
	case reading::R: return "R";
	case reading::S: return "S";
	case reading::V: return "V";
	}
	return "?";
}

struct options {
	std::vector<const family_entry*> selected;
	grid g;
	limits lim{ 60, 12288 };
	double check_timeout_s = 10;
	std::vector<unsigned> picked;
	bool check_only = false;
	bool print_formula = false;
	bool validate = false;
};

options parse_options(int argc, char** argv) {
	options opt;
	std::string family_list;
	bool tier_given = false;
	for (int a = 1; a < argc; ++a) {
		const std::string flag = argv[a];
		auto value = [&]() -> std::string {
			if (a + 1 >= argc)
				throw std::invalid_argument(flag + " needs a value");
			return argv[++a];
		};
		if (flag == "--family") family_list = value();
		else if (flag == "--tier") {
			const std::string t = value();
			if (t == "tiny") opt.g.level = tier::tiny;
			else if (t == "small") opt.g.level = tier::small;
			else throw std::invalid_argument("unknown tier '" + t + "'");
			tier_given = true;
		}
		else if (flag == "--reading") {
			opt.g.readings.clear();
			for (const std::string& r : to_items(value(), flag)) {
				if (r == "R") opt.g.readings.push_back(reading::R);
				else if (r == "S") opt.g.readings.push_back(reading::S);
				else if (r == "V") opt.g.readings.push_back(reading::V);
				else throw std::invalid_argument(
					"unknown reading '" + r + "'");
			}
		}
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
		else if (flag == "--mem-mb") opt.lim.mem_mb = to_unsigned(value(), flag);
		else if (flag == "--check-timeout")
			opt.check_timeout_s = to_seconds(value(), flag);
		else if (flag == "--instances") opt.picked = to_list(value(), flag);
		else if (flag == "--check-only") opt.check_only = true;
		else if (flag == "--print-formula") opt.print_formula = true;
		else if (flag == "--validate") opt.validate = true;
		else if (flag == "--help" || flag == "-h") {
			help.print(std::cout);
			std::exit(0);
		}
		else throw std::invalid_argument("unknown option '" + flag + "'");
	}
	if (opt.lim.mem_mb == 0)
		throw std::invalid_argument("--mem-mb must be at least 1");
	if (opt.validate && !tier_given) opt.g.level = tier::small;
	opt.selected = select_families(family_list, families);
	check_knobs(opt.g.given, opt.selected);
	return opt;
}

struct row {
	std::string oracle = "-";
	std::string engine;
	std::string outcome;
	double ms = 0;         // the engine's, or the solver's under --check-only
	std::string binders;
};

row judge(const instance& in, const options& opt) {
	row r;
	if (opt.check_only || opt.g.level == tier::tiny) {
		const child_run oracle = run_in_child(
			{ opt.check_timeout_s, opt.lim.mem_mb },
			[&] { return oracle_verdict(in.formula); });
		r.oracle = word(oracle);
		r.ms = oracle.how == child_run::end::answered
			? oracle.answer.ms : oracle.ms;
	}
	if (opt.check_only) {
		r.engine = "-";
		r.outcome = r.oracle != "T" && r.oracle != "F" ? "unchecked"
			: r.oracle == std::string(1, in.expected) ? "checked"
			: "GENERATOR?";
		return r;
	}
	const child_run engine = run_in_child(opt.lim,
		[&] { return engine_verdict(in.formula); });
	const bool answered = engine.how == child_run::end::answered;
	r.engine = word(engine);
	r.ms = answered ? engine.answer.ms : engine.ms;
	if (answered) r.binders = std::to_string(engine.answer.binders);
	r.outcome = outcome(r.oracle, engine, in.expected);
	return r;
}

// Prints each disagreement and each differing shape, then a count per
// family; says whether every closed form agrees.
bool validate(const options& opt) {
	bool agree = true;
	for (const family_entry* f : opt.selected) {
		std::vector<validation> checks;
		try { checks = f->validate(opt.g); }
		catch (const std::exception& e) { help.fail(e.what()); }
		size_t decided = 0, holds = 0, disagreements = 0, shapes = 0;
		for (const validation& v : checks) {
			holds += v.reference == 'T';
			if (v.claim == '?') continue;
			if (!v.shape) ++decided;
			if (v.claim == v.reference) continue;
			++(v.shape ? shapes : disagreements);
			std::cout << (v.shape ? "# shape differs " : "# disagreement ")
				<< f->id << ',' << name(v.reading) << ',' << v.knobs
				<< ",T=" << v.steps << ": " << (v.shape ? "shape "
					: "closed form ") << v.claim << ", reference model "
				<< v.reference << '\n';
		}
		std::cout << "# validate family " << f->id << " (" << f->name
			<< "): points=" << checks.size() << " reference T=" << holds
			<< " F=" << checks.size() - holds << " decided=" << decided
			<< " disagreements=" << disagreements << " shape_differs="
			<< shapes << std::endl;
		agree &= disagreements == 0;
	}
	return agree;
}

} // namespace

int main(int argc, char** argv) {
	options opt;
	try { opt = parse_options(argc, argv); }
	catch (const std::invalid_argument& e) { help.fail(e.what()); }
	if (opt.validate) return validate(opt) ? 0 : 1;
	std::cout << std::fixed << std::setprecision(1)
		<< "index,family,reading,knobs,width,steps,expected,oracle,engine,"
		   "outcome,ms,binders_left\n";
	bool wrong = false;
	for (const family_entry* f : opt.selected) {
		std::vector<instance> instances;
		try { instances = f->instances(opt.g); }
		catch (const std::exception& e) { help.fail(e.what()); }
		std::map<reading, std::map<std::string, size_t>> tally;
		std::map<reading, size_t> count;
		std::map<reading, double> total_ms;
		for (unsigned i = 0; i < instances.size(); ++i) {
			if (!opt.picked.empty() && !std::ranges::count(opt.picked, i))
				continue;
			const instance& in = instances[i];
			if (opt.print_formula) std::cout << "# formula " << i << ','
				<< f->id << ',' << name(in.reading) << ',' << in.knobs
				<< ',' << in.width << ',' << in.steps << ": " << in.formula
				<< '\n';
			const row r = judge(in, opt);
			std::cout << i << ',' << f->id << ',' << name(in.reading) << ','
				<< in.knobs << ',' << in.width << ',' << in.steps << ','
				<< in.expected << ',' << r.oracle << ',' << r.engine
				<< ',' << r.outcome << ',' << r.ms << ',' << r.binders
				<< std::endl;
			++tally[in.reading][r.outcome];
			++count[in.reading];
			total_ms[in.reading] += r.ms;
			wrong |= r.outcome == "WRONG" || r.outcome == "GENERATOR?";
		}
		for (const auto& [rd, n] : count) {
			std::cout << "# summary family " << f->id << " (" << f->name
				<< ") reading " << name(rd) << ": instances=" << n;
			for (const char* s : outcomes) std::cout << ' ' << s << '='
				<< tally[rd][s];
			for (const char* s : { "checked", "unchecked" })
				std::cout << ' ' << s << '=' << tally[rd][s];
			std::cout << " ms=" << total_ms[rd] << std::endl;
		}
	}
	return wrong ? 1 : 0;
}
