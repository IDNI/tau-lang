// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ba_descriptor_named.h
 * @brief Opt-in descriptor members for a BA with one named type.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BA_DESCRIPTOR_NAMED_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BA_DESCRIPTOR_NAMED_H__

#include "boolean_algebras/ba_descriptor.h"
#include "ba_types.h"

namespace idni::tau_lang {

/**
 * @brief The members a descriptor of an unparameterized BA writes the same
 * way: `matches_type`, `type_tree` and `owns_type` from
 * `Descriptor::type_name`, and `is_closed` answering `true` for an algebra
 * whose constants have no free symbol (declare it in the descriptor
 * otherwise). `bf_constant` wraps a value as a bf constant of the type.
 *
 * Derive the descriptor from it, naming the descriptor itself as
 * @p Descriptor. It must declare no optional capability: a `ba_has_*` probe
 * would then find that capability in every algebra deriving from it.
 */
template <typename Descriptor, typename BA, typename Node>
struct ba_descriptor_named {
	using node_t = Node;
	using tau = tree<Node>;
	using named = ba_descriptor_named;

	/// Whether type tree @p type_tree names the type.
	static bool matches_type(tref type_tree) {
		return ba_types_detail::type_tree_name_is<BA, Node>(
			type_tree, Descriptor::type_name);
	}

	/// The type tree `:type_name`.
	static tref type_tree() {
		return ba_types_detail::make_syntactic_type_tree<Node>(
			Descriptor::type_name);
	}

	/// Whether type id @p ba_type_id names the type; false for an invalid id.
	static bool owns_type(size_t ba_type_id) {
		return ba_types_detail::type_tree_name_is<BA, Node>(
			ba_type_id, Descriptor::type_name);
	}

	/// Always `true`: a constant has no free symbol.
	static result<bool> is_closed(const BA&) { return result<bool>{true}; }

	/// @p value as a bf constant of the type.
	static tref bf_constant(const BA& value) {
		return tau::get(tau::bf, tau::get_ba_constant(
			typename tau::constant(value), type_tree()));
	}
};

struct ba_atomless {
	static constexpr bool atomless = true;
	static constexpr bool non_aba_omcat = false;
};

struct ba_non_aba_omcat {
	static constexpr bool atomless = false;
	static constexpr bool non_aba_omcat = true;
};

// Leave constant_form absent when the algebra supplies no hint.
#define TAU_BA_LITERALS(name, one, zero, ...) \
	static constexpr const char* type_name = name; \
	static std::string literal_one(tref) { return one; } \
	static std::string literal_zero(tref) { return zero; } \
	__VA_OPT__(static std::string constant_form(tref) { return __VA_ARGS__; })

// Direct initialization wraps a plain value and preserves an existing result
// including its report.
template <typename BA, auto Normalize, auto Split>
struct ba_value_operations {
	static result<BA> normalize(const BA& x) {
		return result<BA>(Normalize(x));
	}
	static result<BA> splitter(const BA& x, splitter_type st) {
		return result<BA>(Split(x, st));
	}
};

template <typename BA, typename Node, BA (*Seed)()>
struct ba_splitter_of_one {
	static tref splitter_one(tref) {
		return ba_descriptor<BA, Node>::bf_constant(Seed());
	}
};

// Taking the address of a pack-specific binder would instantiate it even
// in packs that only ask for the type name.
#define TAU_BA_OPTIONS(Options, Bind) \
	static const option_set& declared_options() { return Options; } \
	static result<void> bind_options(options_repository& repo) { return Bind(repo); }

// For generated constants whose text determines the value without a type parameter.
template <typename BA, auto Write, auto Read>
struct ba_codegen_constants {
	static result<std::optional<std::string>> codegen_constant_text(const BA& x) {
		return result<std::optional<std::string>>(Write(x));
	}
	static std::optional<BA> codegen_constant(tref, const std::string& text) {
		return Read(text);
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BA_DESCRIPTOR_NAMED_H__
