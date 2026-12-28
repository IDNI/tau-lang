// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file program_main.h
 * @brief What the main.cpp of a generated program is written in: its data,
 * and the two functions of the tau library that run it.
 *
 * This header includes no other header of tau: a program that included tau.h
 * would compile the engine again (docs/design/generated_programs.md).
 *
 * The type ids the builders take are those of the process that generated the
 * program; table::types makes them valid here before the first term is built.
 */

#ifndef __IDNI__TAU__PROGRAM_MAIN_H__
#define __IDNI__TAU__PROGRAM_MAIN_H__

#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace idni {

/// A tree reference, as the parser library declares it (tree_types.h). A
/// second declaration of the same alias is allowed and checked: a unit that
/// includes both, as program_main.cpp does, compiles only while they agree.
using tref = const int64_t*;

} // namespace idni

namespace idni::tau_lang::program {

/// @brief A static array of the program and its length; empty by default,
/// since C++ has no array of no elements.
template <typename T>
struct list {
	const T* data = nullptr;
	std::size_t size = 0;
	constexpr list() = default;
	template <std::size_t N>
	constexpr list(const T (&items)[N]) : data(items), size(N) {}
	constexpr const T* begin() const { return data; }
	constexpr const T* end() const { return data + size; }
	constexpr const T& operator[](std::size_t i) const { return data[i]; }
};

/// @brief An option the specification was generated under, and its value.
struct option {
	const char* name;
	const char* value;
};

/// @brief What every generated program has: its specification and the
/// options it was read under, which reading it again needs.
struct settings {
	const char* spec = "";
	list<option> options;
	bool charvar = true;
};

/// @brief One type of the generating process, in the order of its id
/// (ba_type_entry of cpp_codegen.h, which names the three kinds).
struct ba_type {
	enum recipe { reserved, family, syntactic };
	recipe kind;
	const char* name;
	int param; ///< the parameter of a family's instance, -1 for none
	std::size_t id;
};

/// @brief One stream the program reads or writes.
struct stream {
	const char* name;
	std::size_t type;
	const char* file; ///< nullptr for the console
};

/// @brief One flattened member of a tuple-typed stream.
struct tuple_member {
	list<const char*> path; ///< member names, outer to inner
	const char* name;       ///< the stream of the member, `root.a.b`
	std::size_t type;
};

/// @brief A tuple-typed stream: one tuple per step, as in `run`.
struct tuple_stream {
	const char* root;
	const char* type;
	bool is_input;
	const char* file; ///< nullptr for the console
	list<tuple_member> members;
};

struct term_content;

/// @brief The terms of a table program, filled by table::terms once the
/// types are there. An edge names an atom and a value by the order in which
/// they were added here, from 0.
class term_table {
public:
	/// @brief The atom of the proposition @p prop.
	void atom(const char* prop, tref formula);
	/// @brief A value an edge gives the output @p name.
	void value(const char* name, tref constant);
	/// @brief A condition on the steps before 0 a strategy starts from.
	void history(tref formula);
	/// @brief The value of the uninterpreted constant `<@p name>`, as `run`
	/// chose it; added in the order the specification names them.
	void constant(const char* name, std::size_t type, tref value);
private:
	friend struct term_content;
	explicit term_table(term_content* content) : content_(content) {}
	term_content* content_;
};

/**
 * @brief A strategy and its streams.
 *
 * `edges` holds the outgoing edges of every state, one after the other in the
 * order they are tried, each as this run of numbers:
 *   - the state it leaves and the state it leads to;
 *   - its guard, `inputs + step_guards + flag_outputs` entries, laid out as
 *     codegen_strategy.h says (1 true, -1 false, 0 either);
 *   - the number of its values, then the index of each in term_table::value;
 *   - the number of the atoms solved at the step, then for each its index in
 *     term_table::atom times 4, plus 1 when the edge asks for its negation,
 *     plus 2 when it reads the step counter's own step.
 * One array of numbers, not a statement per edge: compilers optimize a
 * function of thousands of statements for minutes.
 */
struct table {
	list<ba_type> types;
	std::size_t bool_carrier = 0; ///< the type of the flag outputs
	void (*terms)(term_table&) = nullptr;
	std::size_t states = 0, initial_state = 0;
	list<std::int32_t> edges;
	list<const char*> inputs;       ///< the propositions of the inputs
	list<std::int32_t> step_guards; ///< k of each guard "from step k on"
	list<const char*> flag_outputs; ///< the output each flag slot writes
	list<stream> input_streams, output_streams;
	list<tuple_stream> tuple_streams;
	int lookback = 0, highest_initial_pos = 0;
	/// a strategy of the data game, whose atoms are read at the step played
	bool from_start = false;
	/// what `run` says about the specification before its first step: a table
	/// is not read from it, so the program has the words of the generator
	list<const char*> warnings;
};

/// @brief Plays @p t as `run` plays its strategy and ends the process with the
/// exit code of `run`, or with 2 when the program does not fit the library.
int run_table(int argc, char** argv, const settings& s, const table& t);

/// @brief Runs the specification of @p s as `run` does, solving each step, and
/// ends the process as @ref run_table does.
int run_spec(int argc, char** argv, const settings& s);

// ── Terms ────────────────────────────────────────────────────────────────────
// Each is the builder of the same name of tau_tree_builders.tmpl.h, for the
// node type of the library's pack.

/// @brief The constant of the type @p family, of parameter @p param unless -1,
/// that the algebra owning the type wrote as @p text
/// (pack_codegen_constant_text). A text it does not read, which only a library
/// of another version than the generator's meets, ends the process with 2.
tref constant(const char* family, int param, const char* text);

tref build_true();
tref build_false();

// List the builders once. A generated program sees declarations.
// The library supplies the two forwarding bodies for its own pack.
#ifndef TAU_PROGRAM_UNARY
#define TAU_PROGRAM_UNARY(name) tref name(tref x);
#define TAU_PROGRAM_BINARY(name) tref name(tref l, tref r);
#endif

TAU_PROGRAM_UNARY(build_wff_neg)
TAU_PROGRAM_BINARY(build_wff_and)
TAU_PROGRAM_BINARY(build_wff_or)
TAU_PROGRAM_BINARY(build_bf_eq)
TAU_PROGRAM_BINARY(build_bf_neq)
TAU_PROGRAM_BINARY(build_bf_lt)
TAU_PROGRAM_BINARY(build_bf_nlt)
TAU_PROGRAM_BINARY(build_bf_lteq)
TAU_PROGRAM_BINARY(build_bf_nlteq)
TAU_PROGRAM_BINARY(build_bf_gt)
TAU_PROGRAM_BINARY(build_bf_ngt)
TAU_PROGRAM_BINARY(build_bf_gteq)
TAU_PROGRAM_BINARY(build_bf_ngteq)
TAU_PROGRAM_UNARY(build_bf_neg)
TAU_PROGRAM_BINARY(build_bf_and)
TAU_PROGRAM_BINARY(build_bf_or)
TAU_PROGRAM_BINARY(build_bf_xor)
TAU_PROGRAM_BINARY(build_bf_nand)
TAU_PROGRAM_BINARY(build_bf_nor)
TAU_PROGRAM_BINARY(build_bf_xnor)
TAU_PROGRAM_BINARY(build_bf_shl)
TAU_PROGRAM_BINARY(build_bf_shr)
TAU_PROGRAM_BINARY(build_bf_add)
TAU_PROGRAM_BINARY(build_bf_sub)
TAU_PROGRAM_BINARY(build_bf_mul)
TAU_PROGRAM_BINARY(build_bf_div)
TAU_PROGRAM_BINARY(build_bf_mod)
TAU_PROGRAM_BINARY(build_bf_min)
TAU_PROGRAM_BINARY(build_bf_max)

#undef TAU_PROGRAM_UNARY
#undef TAU_PROGRAM_BINARY

tref build_bf_t_type(std::size_t type);
tref build_bf_f_type(std::size_t type);
tref build_bf_cast(tref x, std::size_t type);
tref build_bf_float_op(std::uint64_t data, std::initializer_list<tref> xs,
	std::size_t type);

/// @brief The stream @p name at the fixed step @p step, at the current step
/// t, and at t - @p shift.
tref build_in_var_at_n(const char* name, int step, std::size_t type);
tref build_in_var_at_t(const char* name, std::size_t type);
tref build_in_var_at_t_minus(const char* name, std::size_t shift,
	std::size_t type);
tref build_out_var_at_n(const char* name, int step, std::size_t type);
tref build_out_var_at_t(const char* name, std::size_t type);
tref build_out_var_at_t_minus(const char* name, std::size_t shift,
	std::size_t type);

} // namespace idni::tau_lang::program

#endif // __IDNI__TAU__PROGRAM_MAIN_H__
