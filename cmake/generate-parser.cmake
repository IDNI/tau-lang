cmake_minimum_required(VERSION 3.28 FATAL_ERROR)

# Generate one grammar's parser into the build tree.
#
# A build rule rather than a configure-time step, so only a grammar whose .tgf
# changed is regenerated, and whatever includes the header waits for it. The
# outputs live in the build tree, so nothing is written into the source tree and
# each build directory keeps its own copy.
#
# `--header-only false` puts the grammar table in a .cpp compiled once, instead
# of in the header where every including TU pays for it, and
# parser-tables.cmake moves the names, options and the grammar there too.
function(generate_parser tgf_filename out_dir)
	get_filename_component(_stem "${tgf_filename}" NAME_WE)
	set(_header "${out_dir}/${_stem}_parser.generated.h")
	set(_source "${out_dir}/${_stem}_parser.generated.cpp")

	set(_tables "")
	if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
		set(_tables COMMAND ${CMAKE_COMMAND} -DHEADER=${_header} -DSOURCE=${_source}
			-P "${PROJECT_SOURCE_DIR}/cmake/parser-tables.cmake")
	endif()

	add_custom_command(
		OUTPUT "${_header}" "${_source}"
		COMMAND ${CMAKE_COMMAND} -E make_directory "${out_dir}"
		COMMAND ${TAU_TGF_EXECUTABLE} "${tgf_filename}" gen
			--header-only false --output-dir "${out_dir}"
		COMMAND ${CMAKE_COMMAND} -DHEADER=${_header}
			-P "${PROJECT_SOURCE_DIR}/cmake/sanitize-generated.cmake"
		${_tables}
		DEPENDS ${TAU_TGF_DEPEND} "${tgf_filename}"
			"${PROJECT_SOURCE_DIR}/cmake/parser-tables.cmake"
		COMMENT "Generating parser from ${_stem}.tgf"
		VERBATIM)

	list(APPEND TAU_GENERATED_PARSER_HEADERS "${_header}")
	list(APPEND TAU_GENERATED_PARSER_SOURCES "${_source}")
	set(TAU_GENERATED_PARSER_HEADERS "${TAU_GENERATED_PARSER_HEADERS}"
		PARENT_SCOPE)
	set(TAU_GENERATED_PARSER_SOURCES "${TAU_GENERATED_PARSER_SOURCES}"
		PARENT_SCOPE)
endfunction(generate_parser)
