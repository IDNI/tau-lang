# The zero test of a constant of type tau is realizability: `{ S }:tau = 0`
# says that no program meets S on every input, the inputs chosen by the
# environment, and an empty trace set is another question. The code and the
# tests of the tau algebra name that test realizability, never satisfiability:
# a name or a comment that says sat, unsat or satisfiable there tells a reader
# the opposite verdict over an input. This checks the source text of the tau
# algebra and of its integration tests for those words.
#
# Four names keep the word: is_tau_formula_sat, the decision procedure of the
# whole library, which the zero test calls (despite its name it decides this
# realizability), sat_prepared, the same question at the API,
# simp_tau_unsat_valid, the simplifier of the `sat` pipeline that normalize_tau
# runs, and is_non_temp_nso_unsat, which asks a formula without temporal
# operators, where satisfiability is the question. Renaming one of them would
# ripple through the library and its API. "satisfies" (a program satisfies S)
# stays allowed: it says what a program does, not which test decides a constant.
#
# Samples of the words, and of text that only looks like them, are checked
# first, so a pattern that stops matching fails the test too.
#
# Run as: cmake -DROOT=<source dir> -P check_tau_zero_wording.cmake

# Script mode reads no project minimum.
cmake_minimum_required(VERSION 3.22.1)

if(NOT ROOT)
	message(FATAL_ERROR
		"usage: cmake -DROOT=<source dir> -P ${CMAKE_CURRENT_LIST_FILE}")
endif()

# sat as a word or as the last part of a name, unsat anywhere, and the
# adjective and noun satisfiable, satisfiability.
set(_sat_word "(^|[^A-Za-z])sat([^A-Za-z]|$)")
set(_sat_suffix "_sat([^A-Za-z0-9]|$)")
set(_unsat "[Uu]nsat")
set(_satisfiab "[Ss]atisfiab")

# Sets <out> to one "<name>:<line>: <text>" item per line of <text> that names
# the zero test of a constant with a word of satisfiability.
function(zero_wording_hits out text name)
	set(hits "")
	string(REPLACE "is_tau_formula_sat" "is_tau_formula_decision" text "${text}")
	string(REPLACE "sat_prepared" "decision_prepared" text "${text}")
	string(REPLACE "simp_tau_unsat_valid" "simp_tau_zero_valid" text "${text}")
	string(REPLACE "is_non_temp_nso_unsat" "is_non_temp_nso_impossible" text "${text}")
	# What would split or glue the items of a CMake list goes first.
	string(REPLACE "\\" "/" text "${text}")
	string(REPLACE ";" "#" text "${text}")
	string(REPLACE "[" "(" text "${text}")
	string(REPLACE "]" ")" text "${text}")
	string(REPLACE "\n" ";" lines "${text}")
	set(n 0)
	foreach(line IN LISTS lines)
		math(EXPR n "${n} + 1")
		if(line MATCHES "${_sat_word}" OR line MATCHES "${_sat_suffix}"
			OR line MATCHES "${_unsat}" OR line MATCHES "${_satisfiab}")
			string(STRIP "${line}" shown)
			list(APPEND hits "${name}:${n}: ${shown}")
		endif()
	endforeach()
	set(${out} "${hits}" PARENT_SCOPE)
endfunction()

# The samples: each forbidden line is a hit, and no allowed line is.
set(_forbidden
	"// Component-wise satisfiability of the constant"
	"static result<int> factored_tau_sat(tref fm) {"
	"	bool all_sat = true#"
	"	LOG_DEBUG << \"Satisfiability of the whole constant: \""
	"	 * @brief Checks if the tau_ba is zero, i.e. its spec is unsatisfiable"
	"	TEST_CASE(\"implication chain is unsat\") {"
	"	auto sat = r.merge_take(g(f))#")
set(_allowed
	"	auto realizable = r.merge_take(is_tau_formula_sat<node>(f))#"
	"	TAU_TRY(tref s, simp_tau_unsat_valid<node>(applied, 0))#"
	"	TAU_TRY(bool witness, api<node>::sat_prepared(part))#"
	"	if (is_non_temp_nso_unsat<node>(steps).value_or(false)) return true#"
	"// the programs that satisfy S on every input; a trace satisfies it"
	"// a saturated count, a satellite, the Saturday build"
	"static result<int> factored_tau_realizable(tref fm) {")
foreach(_sample IN LISTS _forbidden)
	zero_wording_hits(_hits "${_sample}" sample)
	if(NOT _hits)
		message(FATAL_ERROR "the check misses the forbidden sample: ${_sample}")
	endif()
endforeach()
foreach(_sample IN LISTS _allowed)
	zero_wording_hits(_hits "${_sample}" sample)
	if(_hits)
		message(FATAL_ERROR "the check refuses the allowed sample: ${_sample}")
	endif()
endforeach()

set(_files
	src/boolean_algebras/tau/tau_ba.h
	src/boolean_algebras/tau/tau_ba.tmpl.h
	src/boolean_algebras/tau/tau_descriptor.tmpl.h
	tests/integration/test_integration-tau_ba1.cpp)
set(_all "")
foreach(_file IN LISTS _files)
	if(NOT EXISTS "${ROOT}/${_file}")
		message(FATAL_ERROR "${_file} is not in the source tree: update the list "
			"of ${CMAKE_CURRENT_LIST_FILE}")
	endif()
	file(READ "${ROOT}/${_file}" _text)
	zero_wording_hits(_hits "${_text}" "${_file}")
	list(APPEND _all ${_hits})
endforeach()
if(_all)
	list(LENGTH _all _n)
	list(JOIN _all "\n" _all)
	message(FATAL_ERROR "${_n} lines of the tau algebra call the zero test of "
		"a constant satisfiability; it is realizability:\n${_all}")
endif()
list(LENGTH _files _n)
message(STATUS "the ${_n} files of the tau algebra name its zero test realizability")
