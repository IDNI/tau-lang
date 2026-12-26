# The step at which a formula reads a stream, `x[t-k]`, `x[t+k]` or `x[k]`, is taken
# apart and put together in src/steps.h alone. Every other source asks the functions
# there (io_var_node gives the node that holds the step). Exempt are the builders and
# the index of a recurrence relation in nso_rr.tmpl.h, which is no read of a stream.
#
# Run as: cmake -DROOT=<source dir> -P check_read_steps.cmake

# Script mode reads no project minimum.
cmake_minimum_required(VERSION 3.22.1)

if(NOT ROOT)
	message(FATAL_ERROR
		"usage: cmake -DROOT=<source dir> -P ${CMAKE_CURRENT_LIST_FILE}")
endif()

set(_apart "io_var_node<|get\\(tau::(fwd_)?shift,")

# A pattern that stops matching fails the test too.
file(STRINGS "${ROOT}/src/steps.h" own REGEX "${_apart}")
if(NOT own)
	message(FATAL_ERROR "src/steps.h does not match ${_apart}")
endif()

file(GLOB_RECURSE sources "${ROOT}/src/*.h" "${ROOT}/src/*.cpp")
list(FILTER sources EXCLUDE REGEX
	"/src/(steps|tau_tree_builders\\.tmpl|nso_rr\\.tmpl)\\.h$")
foreach(source IN LISTS sources)
	file(STRINGS "${source}" hits REGEX "${_apart}")
	if(hits)
		message(SEND_ERROR
			"${source} takes the step of a read apart, use src/steps.h:\n${hits}")
	endif()
endforeach()
