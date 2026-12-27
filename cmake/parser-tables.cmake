# cmake/parser-tables.cmake
#
# Moves the tables of a generated parser from its header to its source file, as
# the generator does with the grammar's rules (--header-only false). They are
# inline variables that are filled at start, so every translation unit that
# includes the header would compile the filling, and the grammar class with it:
# about 15 seconds for each unit of the engine and each suite.
#
# A program may use a parser while its own global variables are initialized, so
# the tables have to be there before those: init_priority sees to it, which gcc
# and clang have on Linux. Elsewhere cmake/generate-parser.cmake does not run this.
#
# Run after the header and the source are generated. A file that does not have the
# expected form stays as it is.
#
#   cmake -DHEADER=<generated header> -DSOURCE=<generated source> -P parser-tables.cmake

file(READ "${HEADER}" _h)
file(READ "${SOURCE}" _s)

# the text from the first line that starts with `from` up to the line that starts with `to`
macro(_cut out from to)
	string(FIND "${_h}" "\n${from}" _a)
	string(FIND "${_h}" "\n${to}" _b)
	if(_a LESS 0 OR _b LESS_EQUAL _a)
		message(STATUS "parser-tables: ${HEADER} keeps its tables: no '${from}' before '${to}'")
		return()
	endif()
	math(EXPR _n "${_b} - ${_a}")
	string(SUBSTRING "${_h}" ${_a} ${_n} ${out})
endmacro()

_cut(_tables "inline const std::vector<std::string> symbol_names{" "inline auto make_parser_options()")
_cut(_start "inline ::idni::prods<char_type, terminal_type> start_symbol{" "#ifdef TAU_PARSER_BUILD_HEADER_ONLY")
_cut(_grammar "inline ::idni::grammar<char_type, terminal_type> grammar(" "} // namespace")
string(FIND "${_s}" "\n#ifndef TAU_PARSER_BUILD_HEADER_ONLY\n" _p)
string(FIND "${_s}" "\n#endif" _q REVERSE)
if(_p LESS 0 OR _q LESS _p)
	message(STATUS "parser-tables: ${SOURCE} keeps its form")
	return()
endif()

# the header: the tables as before in a header-only build, else declared
string(REPLACE "${_tables}" "
#ifdef TAU_PARSER_BUILD_HEADER_ONLY${_tables}
#else
extern const std::vector<std::string> symbol_names;
extern ::idni::nonterminals<char_type, terminal_type> nts;
extern std::vector<terminal_type> terminals;
extern ::idni::char_class_fns<terminal_type> char_classes;
extern struct ::idni::grammar<char_type, terminal_type>::options grammar_options;
extern ::idni::prods<char_type, terminal_type> start_symbol;
extern ::idni::grammar<char_type, terminal_type> grammar;
#endif
" _h "${_h}")
foreach(_t _start _grammar)
	string(REPLACE "${${_t}}" "
#ifdef TAU_PARSER_BUILD_HEADER_ONLY${${_t}}
#endif
" _h "${_h}")
endforeach()

# the source: defined in the order of the header, the rules between
foreach(_t _tables _start _grammar)
	string(REPLACE "\ninline " "\n__attribute__((init_priority(101))) " ${_t} "${${_t}}")
endforeach()
# One call for each of thousands of rules: optimized, it takes minutes to compile
# and fills the tables no faster.
set(_rules "\nidni::prods<char_type, terminal_type>& productions() {")
string(FIND "${_s}" "${_rules}" _at)
if(_at LESS 0)
	message(FATAL_ERROR "parser-tables: ${SOURCE} has no function productions() with the expected first line: it would be optimized, which takes minutes")
endif()
string(REPLACE "${_rules}" "
#ifdef __clang__
__attribute__((optnone))
#else
__attribute__((optimize(0)))
#endif${_rules}" _s "${_s}")
string(FIND "${_s}" "\n#endif" _q REVERSE)
string(SUBSTRING "${_s}" 0 ${_q} _s1)
string(SUBSTRING "${_s}" ${_q} -1 _s2)
string(REPLACE "\n#ifndef TAU_PARSER_BUILD_HEADER_ONLY\n" "\n#ifndef TAU_PARSER_BUILD_HEADER_ONLY\n${_tables}${_start}\n" _s1 "${_s1}")
file(WRITE "${HEADER}" "${_h}")
file(WRITE "${SOURCE}" "${_s1}\n${_grammar}\n${_s2}")
