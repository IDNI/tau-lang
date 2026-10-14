// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unrolling a program into its closed formula; see program.h.

#include "program.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <stdexcept>
#include <string_view>

namespace bench {

namespace {

constexpr std::array<std::string_view, 5> prefix_operators {
	"A", "E", "G", "always", "sometimes" };

// The parser's multi-letter variable names: no `T` or `F` up front, since
// those are the formula constants. A prefix operator takes its operand with
// optional whitespace, so a name opening with one and a letter reads as it.
void check_name(const std::string& name) {
	const bool ok = !name.empty()
		&& std::isalpha(static_cast<unsigned char>(name[0]))
		&& name[0] != 'T' && name[0] != 'F'
		&& std::all_of(name.begin() + 1, name.end(), [](unsigned char c) {
			return std::isalnum(c) != 0; })
		&& std::ranges::none_of(prefix_operators, [&](std::string_view op) {
			return name.size() > op.size() && name.starts_with(op)
				&& std::isalpha(static_cast<unsigned char>(name[op.size()]));
		});
	if (!ok) throw std::invalid_argument(
		"not a stream or binder name: '" + name + "'");
}

} // namespace

instance_writer::instance_writer(const program& p, unsigned t,
	std::vector<std::vector<char>>& used,
	std::unordered_map<std::string, unsigned>& binders)
	: p(p), t(t), used(used), binders(binders) {}

std::string instance_writer::at(stream_id s, unsigned back) {
	const program::stream& st = p.streams.at(s);
	if (st.r == program::role::parameter
		|| st.r == program::role::free_parameter)
	{
		if (back != 0) throw std::logic_error("parameter " + st.name
			+ " read with a step offset");
		used[s][0] = 1;
		return st.name + st.type;
	}
	if (back > t) throw std::logic_error(st.name + "[t-"
		+ std::to_string(back) + "] read at step "
		+ std::to_string(t) + ", before step 0");
	const unsigned u = t - back;
	used[s][u] = 1;
	deepest = std::max(deepest, back);
	return st.name + "_" + std::to_string(u) + st.type;
}

std::string instance_writer::at(stream_id s, unsigned back, stream_id as) {
	const program::stream& to = p.streams.at(as);
	if (p.streams.at(s).width == to.width) return at(s, back);
	return "((" + to.type.substr(1) + ") " + at(s, back) + ")";
}

std::string instance_writer::fresh(const std::string& base) {
	check_name(base);
	for (const program::stream& st : p.streams)
		if (st.name == base) throw std::invalid_argument(
			"binder base '" + base + "' is a stream name");
	// A repeat in the same step gets a second `_`, which no first use has.
	std::string name = base + "_" + std::to_string(t);
	if (const unsigned n = ++binders[name]; n > 1)
		name += "_" + std::to_string(n);
	return name;
}

std::string instance_writer::typed(const std::string& binder) const {
	return binder + p.type;
}

std::string instance_writer::constant(unsigned long long value) const {
	return "{ " + std::to_string(value) + " }" + p.type;
}

std::string instance_writer::constant(unsigned long long value,
	stream_id s) const
{
	return "{ " + std::to_string(value) + " }" + p.streams.at(s).type;
}

std::string at_most_one(instance_writer& w, const std::string& h) {
	const std::string binder = w.fresh("x");
	const std::string x = w.typed(binder);
	const std::string zero = w.constant(0);
	return "(all " + binder + " ((" + x + " & " + h + "' = " + zero
		+ ") -> ((" + x + " = " + zero + ") || (" + x + " = " + h + "))))";
}

std::string included(const std::string& a, const std::string& b,
	const instance_writer& w)
{
	return "(" + a + " & (" + b + ")' = " + w.constant(0) + ")";
}

std::string window(instance_writer& w, stream_id s, unsigned d) {
	std::string u = "(" + w.at(s, d);
	for (unsigned back = d; back-- > 0;) u += " | " + w.at(s, back);
	return u + ")";
}

std::string join(unsigned k, const std::string& sep,
	const std::function<std::string(unsigned)>& part)
{
	std::string out;
	for (unsigned i = 1; i <= k; ++i) {
		if (i > 1) out += sep;
		out += part(i);
	}
	return out;
}

program::program(unsigned width)
	: width(width), type(":bv[" + std::to_string(width) + "]")
{
	if (width == 0) throw std::invalid_argument("bv width must be at least 1");
}

stream_id program::add(const std::string& name, role r,
	std::optional<unsigned> width)
{
	check_name(name);
	for (const stream& st : streams)
		if (st.name == name) throw std::invalid_argument(
			"stream '" + name + "' declared twice");
	if (!width) streams.push_back({ name, r, this->width, type });
	else if (*width == 0) throw std::invalid_argument(
		"bv width must be at least 1");
	else streams.push_back({ name, r, *width,
		":bv[" + std::to_string(*width) + "]" });
	return streams.size() - 1;
}

stream_id program::input(const std::string& name,
	std::optional<unsigned> width)
{
	return add(name, role::input, width);
}

stream_id program::output(const std::string& name,
	std::optional<unsigned> width)
{
	return add(name, role::output, width);
}

stream_id program::parameter(const std::string& name,
	std::optional<unsigned> width)
{
	return add(name, role::parameter, width);
}

stream_id program::free_parameter(const std::string& name,
	std::optional<unsigned> width)
{
	return add(name, role::free_parameter, width);
}

void program::always(unsigned lookback, rule_body body, part_of where) {
	parts.push_back({ lookback, std::move(body), std::nullopt, where });
}

void program::at_step(unsigned step, rule_body body, part_of where) {
	parts.push_back({ 0, std::move(body), step, where });
}

std::string program::formula(unsigned T, reading rd) const {
	for (const part& r : parts)
		if (r.step && *r.step > T) throw std::invalid_argument(
			"a constraint at step " + std::to_string(*r.step)
			+ " lies beyond step " + std::to_string(T));
	std::vector<std::vector<char>> used(streams.size(),
		std::vector<char>(T + 1, 0));
	std::unordered_map<std::string, unsigned> binders;
	auto conjunction = [&](part_of where) {
		std::string matrix;
		for (unsigned t = 0; t <= T; ++t)
			for (const part& r : parts) {
				if (r.where != where
					|| (r.step ? *r.step != t : r.lookback > t)) continue;
				instance_writer w(*this, t, used, binders);
				const std::string instance = r.body(w);
				if (!r.step && w.deepest != r.lookback)
					throw std::logic_error(
						"a part declared with lookback "
						+ std::to_string(r.lookback) + " reads back to t-"
						+ std::to_string(w.deepest));
				if (!matrix.empty()) matrix += " && ";
				matrix += '(';
				matrix += instance;
				matrix += ')';
			}
		return matrix;
	};
	std::string matrix = conjunction(part_of::spec);
	if (matrix.empty()) throw std::invalid_argument(
		"no part has an instance up to step " + std::to_string(T));
	if (rd == reading::S)
		if (const std::string s = conjunction(part_of::scenario); !s.empty())
			matrix += " && " + s;
	if (rd == reading::V)
		if (const std::string k = conjunction(part_of::controller); !k.empty())
			matrix = "(" + k + ") -> (" + matrix + ")";

	std::string prefix;
	auto quantifier = [rd](role r) {
		if (rd == reading::S) return "ex";
		if (rd == reading::V) return "all";
		return r == role::output ? "ex" : "all";
	};
	auto block = [&](role r, unsigned u) {
		const char* q = quantifier(r);
		bool first = true;
		for (stream_id s = 0; s < streams.size(); ++s) {
			if (streams[s].r != r || !used[s][u]) continue;
			prefix += first ? q : ",";
			prefix += ' ';
			prefix += streams[s].name;
			if (r != role::parameter) {
				prefix += '_';
				prefix += std::to_string(u);
			}
			first = false;
		}
		if (!first) prefix += ' ';
	};
	block(role::parameter, 0);
	for (unsigned u = 0; u <= T; ++u) {
		block(role::input, u);
		block(role::output, u);
	}
	return prefix + "(" + matrix + ").";
}

} // namespace bench
