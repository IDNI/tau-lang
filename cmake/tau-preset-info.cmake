# The facts ./dev needs about a preset of CMakePresets.json and the files it
# includes, which CMake prints for no preset without a configured build folder:
#
#   cmake -DTAU_PRESET=<name> -P cmake/tau-preset-info.cmake
#
# prints one line each:
#
#   binary_dir=<build folder relative to the source dir; empty for no preset>
#   test_preset=<1 when a test preset of that name exists, else 0>
#   toolchain=<file name of the toolchain file; empty for none>
#
# A field a preset does not set comes from its parents in the order of
# "inherits", each resolved the same way, as CMake resolves it. Included, it
# gives the same lookups to a CMake script.
include_guard(GLOBAL)
cmake_policy(PUSH)
cmake_policy(VERSION 3.10...3.31)

# Records every configure preset of <file> and of the files it includes as the
# global property _tau_preset_<name>, and appends the name of every test preset
# to the global property _tau_test_presets.
function(_tau_presets_load_file file)
	file(READ "${file}" json)
	get_filename_component(dir "${file}" DIRECTORY)
	string(JSON n ERROR_VARIABLE err LENGTH "${json}" include)
	if(NOT err AND n GREATER 0)
		math(EXPR last "${n} - 1")
		foreach(i RANGE ${last})
			string(JSON inc GET "${json}" include ${i})
			_tau_presets_load_file("${dir}/${inc}")
		endforeach()
	endif()
	string(JSON n ERROR_VARIABLE err LENGTH "${json}" configurePresets)
	if(NOT err AND n GREATER 0)
		math(EXPR last "${n} - 1")
		foreach(i RANGE ${last})
			string(JSON p GET "${json}" configurePresets ${i})
			string(JSON name GET "${p}" name)
			set_property(GLOBAL PROPERTY _tau_preset_${name} "${p}")
			set_property(GLOBAL APPEND PROPERTY _tau_configure_presets "${name}")
		endforeach()
	endif()
	string(JSON n ERROR_VARIABLE err LENGTH "${json}" testPresets)
	if(NOT err AND n GREATER 0)
		math(EXPR last "${n} - 1")
		foreach(i RANGE ${last})
			string(JSON name GET "${json}" testPresets ${i} name)
			set_property(GLOBAL APPEND PROPERTY _tau_test_presets "${name}")
		endforeach()
	endif()
endfunction()

# Loads the CMakePresets.json of the source tree this file is in, once.
function(tau_presets_load)
	get_property(done GLOBAL PROPERTY _tau_presets_loaded)
	if(done)
		return()
	endif()
	set_property(GLOBAL PROPERTY _tau_presets_loaded TRUE)
	_tau_presets_load_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../CMakePresets.json")
endfunction()

# The names configure preset <name> inherits from, in order; "inherits" is a
# single name or an array of them.
function(_tau_preset_parents name out)
	get_property(p GLOBAL PROPERTY _tau_preset_${name})
	set(parents "")
	if(p)
		string(JSON n ERROR_VARIABLE err LENGTH "${p}" inherits)
		if(NOT err)
			if(n GREATER 0)
				math(EXPR last "${n} - 1")
				foreach(i RANGE ${last})
					string(JSON parent GET "${p}" inherits ${i})
					list(APPEND parents "${parent}")
				endforeach()
			endif()
		else()
			string(JSON parent ERROR_VARIABLE err GET "${p}" inherits)
			if(NOT err)
				set(parents "${parent}")
			endif()
		endif()
	endif()
	set(${out} "${parents}" PARENT_SCOPE)
endfunction()

# The string field <field> of configure preset <name>, "" when neither it nor
# a parent sets it.
function(tau_preset_field name field out)
	get_property(p GLOBAL PROPERTY _tau_preset_${name})
	set(value "")
	if(p)
		string(JSON value ERROR_VARIABLE err GET "${p}" ${field})
		if(err)
			set(value "")
			_tau_preset_parents("${name}" parents)
			foreach(parent IN LISTS parents)
				tau_preset_field("${parent}" "${field}" value)
				if(NOT value STREQUAL "")
					break()
				endif()
			endforeach()
		endif()
	endif()
	set(${out} "${value}" PARENT_SCOPE)
endfunction()

# The value of cache variable <var> in configure preset <name>, "" when
# neither it nor a parent sets it. A {"type", "value"} entry gives its value.
function(tau_preset_cache_value name var out)
	get_property(p GLOBAL PROPERTY _tau_preset_${name})
	set(value "")
	if(p)
		string(JSON value ERROR_VARIABLE err GET "${p}" cacheVariables ${var})
		if(err)
			set(value "")
			_tau_preset_parents("${name}" parents)
			foreach(parent IN LISTS parents)
				tau_preset_cache_value("${parent}" "${var}" value)
				if(NOT value STREQUAL "")
					break()
				endif()
			endforeach()
		elseif(value MATCHES "^{")
			string(JSON value GET "${value}" value)
		endif()
	endif()
	set(${out} "${value}" PARENT_SCOPE)
endfunction()

# The build folder of configure preset <name>, relative to the source dir; ""
# for a name no preset has. Every binaryDir of the tree starts with
# ${sourceDir}/, and any other is an error rather than a folder guessed.
function(tau_preset_binary_dir name out)
	tau_preset_field("${name}" binaryDir dir)
	if(NOT dir STREQUAL "")
		if(NOT dir MATCHES "^\\$\\{sourceDir\\}/(.+)$")
			message(FATAL_ERROR
				"preset ${name}: binaryDir '${dir}' is not under \${sourceDir}")
		endif()
		set(dir "${CMAKE_MATCH_1}")
	endif()
	set(${out} "${dir}" PARENT_SCOPE)
endfunction()

# TRUE when a test preset is named <name>.
function(tau_preset_has_test_preset name out)
	get_property(names GLOBAL PROPERTY _tau_test_presets)
	if(name IN_LIST names)
		set(${out} TRUE PARENT_SCOPE)
	else()
		set(${out} FALSE PARENT_SCOPE)
	endif()
endfunction()

if(CMAKE_SCRIPT_MODE_FILE STREQUAL CMAKE_CURRENT_LIST_FILE)
	if(NOT DEFINED TAU_PRESET OR TAU_PRESET STREQUAL "")
		message(FATAL_ERROR
			"usage: cmake -DTAU_PRESET=<name> -P ${CMAKE_CURRENT_LIST_FILE}")
	endif()
	tau_presets_load()
	tau_preset_binary_dir("${TAU_PRESET}" _tau_dir)
	tau_preset_has_test_preset("${TAU_PRESET}" _tau_tests)
	if(_tau_tests)
		set(_tau_tests 1)
	else()
		set(_tau_tests 0)
	endif()
	tau_preset_field("${TAU_PRESET}" toolchainFile _tau_toolchain)
	if(NOT _tau_toolchain STREQUAL "")
		get_filename_component(_tau_toolchain "${_tau_toolchain}" NAME)
	endif()
	# message() writes "-- " before a STATUS line and every other mode to
	# stderr; cmake -E echo is the plain stdout the scripts read.
	execute_process(COMMAND "${CMAKE_COMMAND}" -E echo
		"binary_dir=${_tau_dir}\ntest_preset=${_tau_tests}\ntoolchain=${_tau_toolchain}")
endif()

cmake_policy(POP)
