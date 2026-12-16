// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BACKENDS__BDDS__VAR_DICT_H__
#define __IDNI__TAU__BACKENDS__BDDS__VAR_DICT_H__

#include <cstddef>
#include <string>

#include "defs.h"
#include "tau_diagnostics.h"

namespace idni::tau_lang {

using sym_t = int_t;

// Global dictionary mapping BDD variable names to their numeric
// symbols and back (definitions in var_dict.cpp). The table is process
// global and not synchronized.

/**
 * @brief The symbol for slot @p index of the name table.
 * @param index Position of a name in the table; the first real name is 1.
 * @return @p index as a symbol.
 * @throws std::bad_alloc When @p index is past the largest symbol (the
 *         table would need more names than a symbol can number, about
 *         2^31, which is a memory limit, as the table of names is held in
 *         memory); never a wrapped, negative symbol.
 */
sym_t var_dict_symbol(size_t index);
/**
 * @brief Intern a variable name.
 * @param s Null-terminated variable name.
 * @return The symbol of @p s; a fresh symbol (starting at 1) is allocated
 *         and registered the first time the name is seen.
 * @throws std::bad_alloc When the table is full (see var_dict_symbol), as
 *         when memory for the name is not there; the table is unchanged.
 */
sym_t var_dict(const char*);
/// @brief std::string overload of var_dict(const char*).
sym_t var_dict(const std::string&);
/**
 * @brief Name of a symbol.
 * @param n Symbol id. When @p n is one past the last known symbol, a fresh
 *          name `x<k>` (the first k >= n not yet registered) is generated
 *          and registered.
 * @return The name; an out-of-range error when @p n is more than one past
 *         the last known symbol.
 */
result<std::string> var_dict(sym_t);

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BACKENDS__BDDS__VAR_DICT_H__
