// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// linear_arith_bench: closed formulas unrolled from bitvector programs with
// linear arithmetic, read as R (realizable), S (exists everything) or V (for
// all, a controller implying the specification), each run through
// anti_prenexing::anti_prenex in its own child, one after the other, and
// judged against the family's closed form. On the tiny tier the solver is
// asked first; when it disagrees with the closed form the row is GENERATOR?
// and the engine is not judged on it. --check-only asks the solver alone.
// CSV on stdout, one row per instance, then a summary line per family and
// reading. --validate runs no engine either: it compares each closed form
// with the family's reference model. The exit code is 1 when some answer is
// WRONG or GENERATOR?, or some comparison disagrees, 2 on a bad command line,
// 0 otherwise.

#include "common/engine.h"
#include "common/runner.h"
#include "families.h"

#include <algorithm>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>

using namespace bench;
using namespace la_bench;

namespace {

struct knob {
	std::string name;
	std::string meaning;
};

struct family_entry {
	const char* id;
	const char* name;
	std::vector<knob> knobs;
	std::vector<instance> (*instances)(const grid&);
	std::vector<validation> (*validate)(const grid&);
};

const std::vector<family_entry> families = {
	{ "A2", "reservoir chain",
		{ { "k", "tanks" }, { "m", "the weak tank, 0 for none" } },
		family_a2, validate_a2 },
};

const char* const usage =
R"(usage: linear_arith_bench [options]
  --family LIST          families to run, from A2 (default: all of them)
  --tier NAME            tiny or small (default tiny; small under --validate)
  --reading LIST         readings from R,S,V (default all of them)
  --widths LIST          bv widths n (default: each point's least width
                         and 8)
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

void print_usage(std::ostream& os) {
	os << usage;
	for (const family_entry& f : families) {
		os << "Family " << f.id << " knobs:";
		const char* sep = " ";
		for (const knob& k : f.knobs) {
			os << sep << k.name << " (" << k.meaning << ')';
			sep = ", ";
		}
		os << '\n';
	}
}

[[noreturn]] void usage_error(const std::string& msg) {
	std::cerr << "linear_arith_bench: " << msg << "\n\n";
	print_usage(std::cerr);
	std::exit(2);
}

unsigned to_unsigned(const std::string& s, const std::string& flag) {
	if (s.empty() || s.find_first_not_of("0123456789") != std::string::npos
		|| s.size() > 9)
			usage_error(flag + ": not an unsigned integer: '" + s + "'");
	return static_cast<unsigned>(std::stoul(s));
}

double to_seconds(const std::string& s, const std::string& flag) {
	char* end = nullptr;
	const double v = std::strtod(s.c_str(), &end);
	if (*end || !(v > 0))
		usage_error(flag + ": not a positive number: '" + s + "'");
	return v;
}

std::vector<std::string> to_items(const std::string& s,
	const std::string& flag)
{
	std::vector<std::string> out;
	std::istringstream is(s);
	for (std::string item; std::getline(is, item, ',');)
		out.push_back(item);
	if (out.empty()) usage_error(flag + ": empty list");
	return out;
}

std::vector<unsigned> to_list(const std::string& s, const std::string& flag) {
	std::vector<unsigned> out;
	for (const std::string& item : to_items(s, flag))
		out.push_back(to_unsigned(item, flag));
	return out;
}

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
			if (a + 1 >= argc) usage_error(flag + " needs a value");
			return argv[++a];
		};
		if (flag == "--family") family_list = value();
		else if (flag == "--tier") {
			const std::string t = value();
			if (t == "tiny") opt.g.level = tier::tiny;
			else if (t == "small") opt.g.level = tier::small;
			else usage_error("unknown tier '" + t + "'");
			tier_given = true;
		}
		else if (flag == "--reading") {
			opt.g.readings.clear();
			for (const std::string& r : to_items(value(), flag)) {
				if (r == "R") opt.g.readings.push_back(reading::R);
				else if (r == "S") opt.g.readings.push_back(reading::S);
				else if (r == "V") opt.g.readings.push_back(reading::V);
				else usage_error("unknown reading '" + r + "'");
			}
		}
		else if (flag == "--widths") opt.g.given["width"] = to_list(value(), flag);
		else if (flag == "--steps") opt.g.given["steps"] = to_list(value(), flag);
		else if (flag == "--knob") {
			const std::string kv = value();
			const size_t eq = kv.find('=');
			if (eq == std::string::npos || eq == 0)
				usage_error("--knob wants NAME=LIST, got '" + kv + "'");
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
			print_usage(std::cout);
			std::exit(0);
		}
		else usage_error("unknown option '" + flag + "'");
	}
	if (opt.lim.mem_mb == 0) usage_error("--mem-mb must be at least 1");
	if (opt.validate && !tier_given) opt.g.level = tier::small;

	if (family_list.empty()) {
		for (const family_entry& f : families) opt.selected.push_back(&f);
	} else {
		for (const std::string& id : to_items(family_list, "--family")) {
			const family_entry* found = nullptr;
			for (const family_entry& f : families)
				if (id == f.id) found = &f;
			if (!found) usage_error("unknown family '" + id + "'");
			opt.selected.push_back(found);
		}
	}
	for (const auto& [knob_name, values] : opt.g.given) {
		if (knob_name == "width" || knob_name == "steps") continue;
		bool known = false;
		for (const family_entry* f : opt.selected)
			for (const knob& k : f->knobs) known |= k.name == knob_name;
		if (!known) usage_error("no selected family has the knob '"
			+ knob_name + "'");
	}
	return opt;
}

std::string csv_safe(std::string s) {
	for (char& c : s) if (c == ',' || c == '\n') c = ';';
	return s;
}

std::string word(const child_run& r) {
	switch (r.how) {
	case child_run::end::answered:      return r.answer.value;
	case child_run::end::timeout:       return "timeout";
	case child_run::end::out_of_memory: return "out-of-memory";
	case child_run::end::error:         break;
	}
	return "error(" + csv_safe(r.reason) + ")";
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
	const std::string expected(1, in.expected);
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
			: r.oracle == expected ? "checked" : "GENERATOR?";
		return r;
	}
	const child_run engine = run_in_child(opt.lim,
		[&] { return engine_verdict(in.formula); });
	const bool answered = engine.how == child_run::end::answered;
	r.engine = word(engine);
	r.ms = answered ? engine.answer.ms : engine.ms;
	if (answered) r.binders = std::to_string(engine.answer.binders);
	if ((r.oracle == "T" || r.oracle == "F") && r.oracle != expected)
		r.outcome = "GENERATOR?";
	else if (r.engine == "T" || r.engine == "F")
		r.outcome = r.engine == expected ? "correct" : "WRONG";
	else switch (engine.how) {
	case child_run::end::answered:      r.outcome = "undecided"; break;
	case child_run::end::timeout:       r.outcome = "timeout"; break;
	case child_run::end::out_of_memory: r.outcome = "out-of-memory"; break;
	case child_run::end::error:         r.outcome = "error"; break;
	}
	return r;
}

const char* const outcomes[] = { "correct", "WRONG", "undecided", "timeout",
	"out-of-memory", "GENERATOR?", "error", "checked", "unchecked" };

// Prints each disagreement and a count per family; says whether all agree.
bool validate(const options& opt) {
	bool agree = true;
	for (const family_entry* f : opt.selected) {
		std::vector<validation> checks;
		try { checks = f->validate(opt.g); }
		catch (const std::exception& e) { usage_error(e.what()); }
		size_t disagreements = 0, holds = 0;
		for (const validation& v : checks) {
			holds += v.closed_form == 'T';
			if (v.closed_form == v.reference) continue;
			++disagreements;
			std::cout << "# disagreement " << f->id << ',' << name(v.reading)
				<< ',' << v.knobs << ",T=" << v.steps << ": closed form "
				<< v.closed_form << ", reference model " << v.reference
				<< '\n';
		}
		std::cout << "# validate family " << f->id << " (" << f->name
			<< "): points=" << checks.size() << " T=" << holds << " F="
			<< checks.size() - holds << " disagreements=" << disagreements
			<< std::endl;
		agree &= disagreements == 0;
	}
	return agree;
}

} // namespace

int main(int argc, char** argv) {
	const options opt = parse_options(argc, argv);
	if (opt.validate) return validate(opt) ? 0 : 1;
	std::cout << std::fixed << std::setprecision(1)
		<< "index,family,reading,knobs,width,steps,expected,oracle,engine,"
		   "outcome,ms,binders_left\n";
	bool wrong = false;
	for (const family_entry* f : opt.selected) {
		std::vector<instance> instances;
		try { instances = f->instances(opt.g); }
		catch (const std::exception& e) { usage_error(e.what()); }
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
			std::cout << " ms=" << total_ms[rd] << std::endl;
		}
	}
	return wrong ? 1 : 0;
}
