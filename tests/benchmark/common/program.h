// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A Tau program over bitvector streams, bv[n] unless a stream has a width of
// its own, unrolled into one closed formula over the steps 0..T. Each
// `always` part has its own lookback d, the largest k of the `s[t-k]` its
// body reads: its instances run from t = d to t = T, so no index is negative
// and no value before step 0 is assumed. A constraint at one step
// has that single instance. The prefix binds the variables some instance
// mentions: the parameters up front, then in time order, per step the inputs
// before the outputs. A free parameter stays unbound: the formula is open in
// it and closed otherwise. The reading picks the quantifiers and the matrix:
//   R  `all` over parameters and inputs, `ex` over outputs; the specification;
//   S  `ex` over everything; the specification and the scenario parts;
//   V  `all` over everything; the controller parts imply the specification.
// The result is the text `tau::get` parses, ending in `.`.

#ifndef __IDNI__TAU__BENCHMARK__COMMON__PROGRAM_H__
#define __IDNI__TAU__BENCHMARK__COMMON__PROGRAM_H__

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace bench {

using stream_id = size_t;

class program;

/// What a part's body writes with while one instance, at step t, is built.
class instance_writer {
public:
	/// `s[t - back]` as a typed variable, e.g. `i1_3:bv[8]`; a parameter,
	/// bound or free, has no step, `p1:bv[8]`, and is read with back 0.
	std::string at(stream_id s, unsigned back);
	/// at(s, back) in the type of stream `as`, through a cast where the two
	/// widths differ, e.g. `((bv[8]) i1_3:bv[4])`.
	std::string at(stream_id s, unsigned back, stream_id as);
	/// A binder name for this instance, `x_3`, unused anywhere else in the
	/// formula. A quantifier inside a rule needs one per instance.
	std::string fresh(const std::string& base);
	/// An occurrence of a binder from fresh(), typed.
	std::string typed(const std::string& binder) const;
	/// The constant `value` of the program's type, e.g. `{ 0 }:bv[8]`.
	std::string constant(unsigned long long value) const;
	/// The constant `value` of stream s's type.
	std::string constant(unsigned long long value, stream_id s) const;

private:
	friend class program;
	instance_writer(const program& p, unsigned t,
		std::vector<std::vector<char>>& used,
		std::unordered_map<std::string, unsigned>& binders);
	const program& p;
	const unsigned t;
	std::vector<std::vector<char>>& used;
	std::unordered_map<std::string, unsigned>& binders;
	unsigned deepest = 0;
};

using rule_body = std::function<std::string(instance_writer&)>;

enum class reading { R, S, V };

/// Where a part goes: the specification into every reading, a scenario part
/// into S only, a controller part into V only, as the antecedent.
enum class part_of { spec, scenario, controller };

/// `h` holds at most one element, for a variable `h` from at():
/// `all x (x & h' = 0 -> (x = 0 || x = h))` with a fresh x.
std::string at_most_one(instance_writer& w, const std::string& h);

/// a <= b in the Boolean-algebra order: `(a & (b)' = 0)`.
std::string included(const std::string& a, const std::string& b,
	const instance_writer& w);

/// `(s[t-d] | ... | s[t])`.
std::string window(instance_writer& w, stream_id s, unsigned d);

/// `part(1) sep ... sep part(k)`, e.g. with `sep` " && " or " + ".
std::string join(unsigned k, const std::string& sep,
	const std::function<std::string(unsigned)>& part);

class program {
public:
	/// bv[width] is the type of every stream declared without a width, of
	/// the binders and of constant(value).
	explicit program(unsigned width);
	/// Stream and binder names: a letter other than `T` or `F`, then letters
	/// and digits; the step is appended after `_`. A stream is of type
	/// bv[width], the program's width when none is given.
	stream_id input(const std::string& name,
		std::optional<unsigned> width = std::nullopt);
	stream_id output(const std::string& name,
		std::optional<unsigned> width = std::nullopt);
	/// One value for all steps, bound in front of the whole ladder.
	stream_id parameter(const std::string& name,
		std::optional<unsigned> width = std::nullopt);
	/// One value for all steps, bound nowhere.
	stream_id free_parameter(const std::string& name,
		std::optional<unsigned> width = std::nullopt);
	/// `always body`, whose body reads exactly back to `s[t - lookback]`.
	void always(unsigned lookback, rule_body body,
		part_of where = part_of::spec);
	/// `body` at the single step `step` only; it may read back to step 0.
	void at_step(unsigned step, rule_body body,
		part_of where = part_of::spec);
	/// The formula over steps 0..T, closed but for the free parameters;
	/// throws if no specification part has an instance or a constraint lies
	/// beyond step T.
	std::string formula(unsigned T, reading r = reading::R) const;

private:
	friend class instance_writer;
	enum class role { input, output, parameter, free_parameter };
	struct stream {
		std::string name;
		role r;
		unsigned width;
		std::string type;   // `:bv[width]`
	};
	// An `always` part when `step` is empty.
	struct part {
		unsigned lookback;
		rule_body body;
		std::optional<unsigned> step;
		part_of where;
	};
	stream_id add(const std::string& name, role r,
		std::optional<unsigned> width);
	const unsigned width;
	const std::string type;
	std::vector<stream> streams;
	std::vector<part> parts;
};

} // namespace bench

#endif // __IDNI__TAU__BENCHMARK__COMMON__PROGRAM_H__
