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
// with the family's reference model, and each parametric instance's condition
// with it at every value of the parameter. --parametric runs the parametric
// instances: the engine's answer, a formula over the parameter, is correct
// when the solver finds it equivalent to the expected condition over the
// parameter's range, and the solver checks the generated formula against
// that condition the same way first. On the tiny tier the answer must also
// be equivalent to the generated formula at every value of the parameter,
// outside the range too (full_check). The exit code is 1 when some answer is
// WRONG or GENERATOR?, or some closed form or condition disagrees, 2 on a bad
// command line, 0 otherwise.

#include "backends/cvc5/cvc5_options.h"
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
	const char* parameter;   // the free constant, nullptr for none
	std::vector<knob> knobs;
	std::vector<instance> (*instances)(const grid&);
	std::vector<validation> (*validate)(const grid&);
};

const std::vector<family_entry> families = {
	{ "A1", "thermostat", "hi",
		{ { "k", "rooms" },
		  { "edge", "the threshold of the one-room R and S points: 0 band "
			"width, 1 heating drift, 2 cooling drift" } },
		family_a1, validate_a1 },
	{ "A2", "reservoir chain", "W",
		{ { "k", "tanks" }, { "m", "the weak tank, 0 for none" } },
		family_a2, validate_a2 },
	{ "A3", "pursuit", "D",
		{ { "k", "coordinates" },
		  { "metric", "0 the distance per coordinate, 1 the L1 distance "
			"(k = 2)" } },
		family_a3, validate_a3 },
	{ "B1", "deadline scheduler", "C",
		{ { "k", "clients" }, { "d", "deadline" },
		  { "R", "the request clamp" } },
		family_b1, validate_b1 },
	{ "B2", "inventory with lead time", "Cap",
		{ { "L", "lead time" } },
		family_b2, validate_b2 },
	{ "C1", "sequence windows", "W",
		{ { "k", "packets per step" },
		  { "state", "1 for a receiver that keeps its expected number" } },
		family_c1, validate_c1 },
	{ "D1", "signal processing", nullptr,
		{ { "sub", "1 to 5: a moving sum, b CIC, c smoothing, d Fletcher, "
			"e bit growth" },
		  { "D", "window or lag" }, { "N", "CIC stages" },
		  { "b", "input bits" }, { "k", "smoothing shift" } },
		family_d1, validate_d1 },
	{ "D2", "mixed bitwise and arithmetic", nullptr,
		{ { "m", "inputs" }, { "terms", "random terms" },
		  { "coef", "0 small coefficients, 1 up to 2^(n-1)" },
		  { "seed", "the generator's seed" } },
		family_d2, validate_d2 },
	{ "M0", "ledger core", nullptr,
		{ { "k", "accounts" }, { "m", "transactions per block" } },
		family_m0, validate_m0 },
	{ "M1", "spending caps", "L",
		{ { "vest", "0 the window limit, 1 vesting" }, { "k", "accounts" },
		  { "d", "window" }, { "D", "deadline" },
		  { "R", "the request clamp" }, { "cliff", "the vesting cliff" } },
		family_m1, validate_m1 },
	{ "M2", "multisig quorum", "q",
		{ { "k", "signers" }, { "f", "byzantine signers" },
		  { "weights", "0 unit, 1 random from 1 to 3" },
		  { "seed", "the weights' seed" },
		  { "acc", "1 for approvals that accumulate over the blocks, "
			"execution final" } },
		family_m2, validate_m2 },
	{ "M4", "batch auction", nullptr,
		{ { "k", "orders per side" }, { "Q", "the quantity clamp" },
		  { "carry", "1 for slots that keep an order while it is open" } },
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
  --timeout SECONDS      wall-clock limit per instance, counted from the
                         end of its formula's parse (default 60)
  --parse-timeout SECONDS
                         wall-clock limit on that parse (default 120)
  --mem-mb MB            memory per instance beyond its parsed input
                         (default 12288)
  --check-timeout SECONDS
                         wall-clock limit of the solver check on the tiny
                         tier (default 10)
  --instances LIST       only the instances with these indices, the first
                         CSV column, within each family
  --check-only           ask the solver for every instance, not the engine
  --cvc5-options N       the cvc5 option set, 0 to 12, of every solver
                         question (default 10, backends/cvc5/cvc5_options.h)
  --print-formula        print each formula as a `#` line before its row,
                         and the engine's answer after it
  --parametric           the parametric instances of A1 (hi), A2 (W),
                         A3 (D), B1 (C), B2 (Cap), C1 (W), M1 (L) and
                         M2 (q): one constant left free
  --validate             compare every closed form, and every parametric
                         condition at each value of its parameter, with the
                         reference model instead of running the engine;
                         with --parametric, the conditions alone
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
	limits lim{ 60, 12288, 120 };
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
		else if (flag == "--parse-timeout")
			opt.lim.parse_timeout_s = to_seconds(value(), flag);
		else if (flag == "--mem-mb") opt.lim.mem_mb = to_unsigned(value(), flag);
		else if (flag == "--check-timeout")
			opt.check_timeout_s = to_seconds(value(), flag);
		else if (flag == "--instances") opt.picked = to_list(value(), flag);
		else if (flag == "--check-only") opt.check_only = true;
		else if (flag == "--cvc5-options") {
			const unsigned set = to_unsigned(value(), flag);
			if (set > static_cast<unsigned>(
				idni::tau_lang::cvc5_option_set::nested_qe))
				throw std::invalid_argument(
					"--cvc5-options must be between 0 and 12");
			idni::tau_lang::cvc5_options =
				static_cast<idni::tau_lang::cvc5_option_set>(set);
		}
		else if (flag == "--print-formula") opt.print_formula = true;
		else if (flag == "--parametric") opt.g.parametric = true;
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
	if (opt.g.parametric) {
		for (const family_entry* f : opt.selected)
			if (!f->parameter && !family_list.empty())
				throw std::invalid_argument("family " + std::string(f->id)
					+ " has no parametric instances");
		std::erase_if(opt.selected, [](const family_entry* f) {
			return !f->parameter; });
	}
	check_knobs(opt.g.given, opt.selected);
	return opt;
}

struct row {
	std::string oracle = "-";
	std::string engine;
	std::string check = "-";   // the solver on a parametric answer
	std::string full = "-";    // the same against the formula, every value
	std::string outcome;
	double ms = 0;         // the engine's, or the solver's under --check-only
	double parse_ms = 0;   // the same child's parse
	std::string binders;
	std::string residual;  // the engine's answer as text
};

// `all p (range -> (a <-> b))`, the question whether the formulas a and b,
// open in the parameter p, agree over the range, or at every value of p for
// an empty range.
std::string equivalence(const std::string& p, const std::string& range,
	const std::string& a, const std::string& b)
{
	std::string body = "(" + a + ") <-> (" + b + ")";
	if (!range.empty()) body = range + " -> (" + body + ")";
	return "all " + p + " (" + body + ").";
}

// The solver on `question` under the check timeout.
child_run ask_solver(const std::string& question, const options& opt) {
	return run_in_child({ opt.check_timeout_s, opt.lim.mem_mb,
		opt.lim.parse_timeout_s }, [&] { return oracle_verdict(question); });
}

row judge(const instance& in, const options& opt) {
	row r;
	const bool open = !in.parameter.empty();
	// A parametric formula's solver word is T when it is the condition.
	const char expected = open ? 'T' : in.expected;
	// A parametric formula without its closing `.`, to quantify over.
	const std::string phi = open
		? in.formula.substr(0, in.formula.size() - 1) : "";
	if (opt.check_only || opt.g.level == tier::tiny) {
		const child_run oracle = ask_solver(open ? equivalence(in.parameter,
			in.range, phi, in.condition) : in.formula, opt);
		r.oracle = word(oracle);
		r.ms = oracle.how == child_run::end::answered
			? oracle.answer.ms : oracle.ms;
		r.parse_ms = oracle.parse_ms;
	}
	if (opt.check_only) {
		r.engine = "-";
		r.outcome = r.oracle != "T" && r.oracle != "F" ? "unchecked"
			: r.oracle == std::string(1, expected) ? "checked"
			: "GENERATOR?";
		return r;
	}
	const child_run engine = run_in_child(opt.lim, [&] {
		return engine_verdict(in.formula, opt.lim.timeout_s,
			open || opt.print_formula);
	});
	const bool answered = engine.how == child_run::end::answered;
	r.engine = word(engine);
	r.ms = answered ? engine.answer.ms : engine.ms;
	r.parse_ms = engine.parse_ms;
	if (answered) {
		r.binders = std::to_string(engine.answer.binders);
		r.residual = engine.answer.text;
	}
	r.outcome = outcome(r.oracle, engine, expected);
	// A parametric answer is judged by the solver, unless the generator is
	// in doubt or the engine ran out of time.
	if (!open || !answered || r.outcome == "GENERATOR?"
		|| r.outcome == "timeout") return r;
	r.check = word(ask_solver(equivalence(in.parameter, in.range,
		r.residual, in.condition), opt));
	if (opt.g.level == tier::tiny) r.full = word(ask_solver(
		equivalence(in.parameter, "", r.residual, phi), opt));
	r.outcome = r.check == "F" || r.full == "F" ? "WRONG"
		: r.check == "T" && (r.full == "T" || r.full == "-") ? "correct"
		: "unchecked";
	return r;
}

// Prints each disagreement and each differing shape, then a count; says
// whether every closed form of the family agrees.
bool closed_forms_agree(const family_entry* f, const options& opt) {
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
	return disagreements == 0;
}

// Prints each disagreement, then a count, one entry per value of a
// parameter; says whether every parametric condition of the family agrees.
bool conditions_agree(const family_entry* f, const options& opt) {
	grid g = opt.g;
	g.parametric = true;
	std::vector<validation> values;
	try { values = f->validate(g); }
	catch (const std::exception& e) { help.fail(e.what()); }
	size_t holds = 0, tabulated = 0, disagreements = 0;
	for (const validation& v : values) {
		holds += v.reference == 'T';
		tabulated += v.tabulated;
		if (v.claim == v.reference) continue;
		++disagreements;
		std::cout << "# disagreement " << f->id << ',' << name(v.reading)
			<< ',' << v.knobs << ",T=" << v.steps << ": condition "
			<< v.claim << ", reference model " << v.reference << '\n';
	}
	std::cout << "# validate parametric family " << f->id << " ("
		<< f->name << ", " << f->parameter << "): values=" << values.size()
		<< " reference T=" << holds << " F=" << values.size() - holds
		<< " decided=" << values.size() - tabulated << " tabulated="
		<< tabulated << " disagreements=" << disagreements << std::endl;
	return disagreements == 0;
}

bool validate(const options& opt) {
	bool agree = true;
	for (const family_entry* f : opt.selected) {
		if (!opt.g.parametric) agree &= closed_forms_agree(f, opt);
		if (f->parameter) agree &= conditions_agree(f, opt);
	}
	return agree;
}

} // namespace

int main(int argc, char** argv) {
	options opt;
	try { opt = parse_options(argc, argv); }
	catch (const std::invalid_argument& e) { help.fail(e.what()); }
	if (opt.validate) return validate(opt) ? 0 : 1;
	std::cout << std::fixed << std::setprecision(1) << (opt.g.parametric
		? "index,family,reading,knobs,width,steps,parameter,range,expected,"
		  "oracle,engine,check,full_check,outcome,ms,binders_left,parse_ms\n"
		: "index,family,reading,knobs,width,steps,expected,oracle,engine,"
		  "outcome,ms,binders_left,parse_ms\n");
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
				<< in.knobs << ',' << in.width << ',' << in.steps << ',';
			if (opt.g.parametric) std::cout << in.parameter << ",0.."
				<< in.top << ',' << csv_safe(in.condition) << ','
				<< r.oracle << ',' << r.engine << ',' << r.check << ','
				<< r.full;
			else std::cout << in.expected << ',' << r.oracle << ','
				<< r.engine;
			std::cout << ',' << r.outcome << ',' << r.ms << ',' << r.binders
				<< ',' << r.parse_ms << std::endl;
			if (!r.residual.empty()
				&& (opt.print_formula || r.outcome == "WRONG")) {
				std::cout << "# answer " << i << ": " << r.residual << '\n';
				if (!in.parameter.empty()) std::cout << "# expected " << i
					<< ": " << in.condition << '\n';
			}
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
