# cmake/tau-deps.cmake
# Store packages are content-addressed by the preset's compiler and flags; a
# missing one is built from the preset, never a hand-picked mode.

include_guard(GLOBAL)

# The store module owns the on-disk layout and the eviction rules; this file only
# decides when a producer runs.
include("${CMAKE_CURRENT_LIST_DIR}/../external/parser/cmake/tau-store.cmake")

# Compiler and flag arguments every producer receives, so no producer reads a
# compiler from the environment. Every build type passes the release flags, so
# a devel or debug configure uses the packages of the release one. An optional
# target names the store target of the package, and defaults to TAU_DEPS_TARGET.
function(_tau_deps_toolchain_args out)
	set(_target "${TAU_DEPS_TARGET}")
	if(ARGC GREATER 1)
		set(_target "${ARGV1}")
	endif()
	# Stripped, so an empty CMAKE_<LANG>_FLAGS gives the same flag string, and the
	# same store id, as the host producer command.
	string(STRIP "${CMAKE_C_FLAGS} ${CMAKE_C_FLAGS_RELEASE}" _cflags)
	string(STRIP "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_RELEASE}" _cxxflags)
	set(_args
		"-DTAU_DEP_CC=${CMAKE_C_COMPILER}"
		"-DTAU_DEP_CXX=${CMAKE_CXX_COMPILER}"
		"-DTAU_DEP_CFLAGS=${_cflags}"
		"-DTAU_DEP_CXXFLAGS=${_cxxflags}"
		"-DTAU_DEP_TARGET=${_target}")
	# A cross toolchain travels as a file; macOS and MSVC build with the host
	# compiler the preset picked and pass none.
	if(CMAKE_TOOLCHAIN_FILE)
		list(APPEND _args "-DTAU_DEP_TOOLCHAIN=${CMAKE_TOOLCHAIN_FILE}")
	endif()
	set(${out} "${_args}" PARENT_SCOPE)
endfunction()

# A cross-toolchain target builds the host tgf natively, because the target
# compiler cannot produce a binary this build host can run. A native arm64
# build is not cross and keeps the target compiler.
function(_tau_deps_target_is_cross_toolchain out)
	if(CMAKE_CROSSCOMPILING
			OR TAU_DEPS_TARGET STREQUAL "windows-x86_64-mingw"
			OR TAU_DEPS_TARGET STREQUAL "wasm32-emscripten")
		set(${out} TRUE PARENT_SCOPE)
	else()
		set(${out} FALSE PARENT_SCOPE)
	endif()
endfunction()

# The host tool tgf must run on the build machine, so it is built with native
# clang and the release flags, as every package; the target's global flags may
# carry wasm-only options native clang rejects.
function(_tau_deps_host_toolchain_args out)
	string(STRIP "${CMAKE_C_FLAGS_RELEASE}" _cflags)
	string(STRIP "${CMAKE_CXX_FLAGS_RELEASE}" _cxxflags)
	set(_args
		"-DTAU_DEP_CC=${TAU_HOST_C_COMPILER}"
		"-DTAU_DEP_CXX=${TAU_HOST_CXX_COMPILER}"
		"-DTAU_DEP_CFLAGS=${_cflags}"
		"-DTAU_DEP_CXXFLAGS=${_cxxflags}")
	set(${out} "${_args}" PARENT_SCOPE)
endfunction()

# The store target of the build machine, by the same rule as devrc's
# dep_host_target. A host producer builds for it.
function(_tau_deps_host_target out)
	set(_t "")
	if(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
		set(_arch "arm64")
	elseif(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
		set(_arch "x86_64")
	else()
		set(_arch "")
	endif()
	if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND _arch)
		set(_t "linux-${_arch}")
	elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin" AND _arch)
		set(_t "darwin-${_arch}")
	elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows" AND _arch STREQUAL "x86_64")
		set(_t "windows-x86_64-mingw")
	endif()
	set(${out} "${_t}" PARENT_SCOPE)
endfunction()

# The producer of <dep> under <root>, scripts/dep/<target>/<dep>.sh, by the same
# rule as devrc's dep_producer_script. The target defaults to TAU_DEPS_TARGET.
function(tau_deps_producer_script out root dep)
	set(_target "${TAU_DEPS_TARGET}")
	if(ARGC GREATER 3)
		set(_target "${ARGV3}")
	endif()
	set(_script "${root}/scripts/dep/${_target}/${dep}.sh")
	if(_target STREQUAL "" OR NOT EXISTS "${_script}")
		file(GLOB _scripts "${root}/scripts/dep/*/${dep}.sh")
		set(_targets "")
		foreach(_s IN LISTS _scripts)
			get_filename_component(_d "${_s}" DIRECTORY)
			get_filename_component(_d "${_d}" NAME)
			if(NOT _d STREQUAL "common")
				list(APPEND _targets "${_d}")
			endif()
		endforeach()
		list(SORT _targets)
		string(REPLACE ";" " " _targets "${_targets}")
		if(_targets STREQUAL "")
			set(_targets "none")
		endif()
		message(FATAL_ERROR "dep-${dep}: no producer for target '${_target}'. Targets with a producer: ${_targets}.")
	endif()
	set(${out} "${_script}" PARENT_SCOPE)
endfunction()

# The command that runs a target producer with the flag environment cleared and
# this configure's compiler and flags. Callers append package-specific options.
# An optional target overrides the store target, as in _tau_deps_toolchain_args.
# A leading HOST after the script gives the producer of a host tool, built with
# the host compiler (_tau_deps_host_toolchain_args), and takes no target.
function(tau_deps_producer_command out script)
	if(NOT TAU_BASH)
		message(FATAL_ERROR "running a dependency producer needs bash")
	endif()
	if(ARGC GREATER 2 AND ARGV2 STREQUAL "HOST")
		_tau_deps_host_toolchain_args(_toolchain)
	else()
		_tau_deps_toolchain_args(_toolchain ${ARGN})
	endif()
	# Git Bash rewrites an argument that starts with / as a path, which mangles
	# the /D flags in TAU_DEP_CFLAGS when a producer starts the nested cmake.
	# Exclude the flag arguments only: a real path, such as the toolchain file,
	# must still convert.
	# Git Bash also rewrites the CFLAGS and CXXFLAGS that a producer exports.
	# A producer resolves its own job count as -D > env > auto, so hand it this
	# configure's resolved value as the -D the environment cannot shadow.
	set(${out}
		"${CMAKE_COMMAND}" -E env
			--unset=CPPFLAGS --unset=CFLAGS --unset=CXXFLAGS --unset=LDFLAGS
			"MSYS2_ARG_CONV_EXCL=-DTAU_DEP_CFLAGS=\;-DTAU_DEP_CXXFLAGS=\;-DCMAKE_C_FLAGS=\;-DCMAKE_CXX_FLAGS="
			"MSYS2_ENV_CONV_EXCL=CXXFLAGS\;CFLAGS"
			"TAU_SHARED_PREFIX=${TAU_SHARED_PREFIX_RESOLVED}"
			"TAU_BUILD_JOBS=${TAU_BUILD_JOBS_RESOLVED}"
			"${TAU_BASH}" "${script}" ${_toolchain}
				"-DTAU_BUILD_JOBS=${TAU_BUILD_JOBS_RESOLVED}"
		PARENT_SCOPE)
endfunction()

# On GitHub Actions, drop each producer claim of the store that another host
# owns or that has no owner. A runner is one host with a store of its own, so
# such a claim came with the restored store cache, saved by a job cancelled
# while it built that package. dep_ensure waits for a foreign claim as for a
# live one and gives up after TAU_DEP_CLAIM_TIMEOUT, so the package could never
# be built again from that cache. Runs once per configure. A local store may be
# shared between hosts, so it is left alone.
function(_tau_deps_drop_foreign_claims)
	get_property(_done GLOBAL PROPERTY TAU_DEPS_FOREIGN_CLAIMS_DROPPED)
	if(_done OR NOT "$ENV{GITHUB_ACTIONS}" STREQUAL "true"
			OR NOT TAU_SHARED_PREFIX_RESOLVED)
		return()
	endif()
	set_property(GLOBAL PROPERTY TAU_DEPS_FOREIGN_CLAIMS_DROPPED TRUE)
	# The host name dep_ensure writes into the owner file is `uname -n`.
	# Windows host names are case-insensitive.
	cmake_host_system_information(RESULT _host QUERY HOSTNAME)
	string(TOLOWER "${_host}" _host)
	file(GLOB _claims LIST_DIRECTORIES true
		"${TAU_SHARED_PREFIX_RESOLVED}/store/*/*.claim")
	foreach(_claim IN LISTS _claims)
		set(_owner_host "")
		if(EXISTS "${_claim}/owner")
			file(STRINGS "${_claim}/owner" _owner LIMIT_COUNT 1)
			string(REGEX REPLACE " .*" "" _owner_host "${_owner}")
			string(TOLOWER "${_owner_host}" _owner_host)
		endif()
		if(NOT _owner_host STREQUAL _host)
			message(STATUS "dropping the stale producer claim ${_claim} "
				"(owner host '${_owner_host}', this host '${_host}')")
			file(REMOVE_RECURSE "${_claim}")
		endif()
	endforeach()
endfunction()

# Run one producer and set <out_var> to its printed prefix. Extra arguments are
# appended to the producer command line. A leading OPTIONAL turns a producer
# failure into a warning and an empty <out_var>.
function(_tau_deps_run_producer dep producer_cmd out_var)
	_tau_deps_drop_foreign_claims()
	set(_args ${ARGN})
	set(_optional FALSE)
	if(_args)
		list(GET _args 0 _first)
		if(_first STREQUAL "OPTIONAL")
			set(_optional TRUE)
			list(REMOVE_AT _args 0)
		endif()
	endif()
	# The producer output streams live on stderr, and the entry log keeps a copy.
	execute_process(
		COMMAND ${producer_cmd} ${_args}
		RESULT_VARIABLE _rc
		OUTPUT_VARIABLE _out
		ERROR_VARIABLE _err
		ECHO_ERROR_VARIABLE)
	if(NOT _rc EQUAL 0)
		if(_optional)
			message(WARNING "cannot resolve the optional ${dep} package; see the output and the entry log above.\n${_out}")
			set(${out_var} "" PARENT_SCOPE)
			return()
		endif()
		message(FATAL_ERROR "cannot resolve the ${dep} package; see the output and the entry log above.\n${_out}")
	endif()
	if(NOT _out MATCHES "package prefix: (.*)")
		message(FATAL_ERROR "no prefix in the ${dep} producer output:\n${_out}")
	endif()
	set(_prefix "${CMAKE_MATCH_1}")
	string(STRIP "${_prefix}" _prefix)
	if(NOT IS_DIRECTORY "${_prefix}")
		message(FATAL_ERROR "the ${dep} prefix is not a directory: '${_prefix}'")
	endif()
	get_filename_component(_entry "${_prefix}" DIRECTORY)
	tau_store_use("${_entry}")
	set(${out_var} "${_prefix}" PARENT_SCOPE)
endfunction()

function(tau_deps_ensure_prefix dep script out_prefix)
	tau_deps_producer_command(_cmd "${script}")
	_tau_deps_run_producer("${dep}" "${_cmd}" _prefix ${ARGN})
	set(${out_prefix} "${_prefix}" PARENT_SCOPE)
endfunction()

# As tau_deps_ensure_prefix, but the package takes the store id of <target>.
function(tau_deps_ensure_prefix_as dep script target out_prefix)
	tau_deps_producer_command(_cmd "${script}" "${target}")
	_tau_deps_run_producer("${dep}" "${_cmd}" _prefix ${ARGN})
	set(${out_prefix} "${_prefix}" PARENT_SCOPE)
endfunction()

function(tau_deps_ensure_host_prefix dep script out_prefix)
	tau_deps_producer_command(_cmd "${script}" HOST)
	_tau_deps_run_producer("${dep}" "${_cmd}" _prefix ${ARGN})
	set(${out_prefix} "${_prefix}" PARENT_SCOPE)
endfunction()

# The share/licenses folders of the store packages whose prefix variables are
# given and set. A set prefix without that folder is a fatal error.
function(tau_deps_license_dirs out)
	set(_dirs "")
	foreach(_prefix_var IN LISTS ARGN)
		if(NOT ${_prefix_var})
			continue()
		endif()
		if(NOT IS_DIRECTORY "${${_prefix_var}}/share/licenses")
			message(FATAL_ERROR "no share/licenses in ${${_prefix_var}}")
		endif()
		list(APPEND _dirs "${${_prefix_var}}/share/licenses")
	endforeach()
	set(${out} "${_dirs}" PARENT_SCOPE)
endfunction()

# find_package takes a cached <pkg>_DIR first, and a kept cache names an older package.
function(tau_deps_drop_stale_dirs prefix regex)
	get_cmake_property(_vars CACHE_VARIABLES)
	foreach(_var IN LISTS _vars)
		if(NOT _var MATCHES "${regex}")
			continue()
		endif()
		cmake_path(IS_PREFIX prefix "$CACHE{${_var}}" NORMALIZE _inside)
		if(NOT _inside)
			unset(${_var} CACHE)
		endif()
	endforeach()
endfunction()

# Resolve the parser-side dependencies in order and publish the prefixes Tau
# needs. unordered_dense and ftxui first: the parser SDK id embeds their ids.
function(tau_deps_resolve_parser)
	set(_root "${PROJECT_SOURCE_DIR}/external/parser")
	tau_deps_producer_script(_parser "${_root}" parser-sdk)
	tau_deps_producer_script(_unordered_dense "${_root}" unordered-dense)
	tau_deps_producer_script(_ftxui "${_root}" ftxui)
	tau_deps_ensure_prefix(unordered_dense
		"${_unordered_dense}" TAU_UNORDERED_DENSE_PREFIX)
	tau_deps_ensure_prefix(ftxui "${_ftxui}" TAU_FTXUI_PREFIX)
	list(APPEND CMAKE_PREFIX_PATH "${TAU_FTXUI_PREFIX}")
	_tau_deps_target_is_cross_toolchain(_cross)
	if(_cross)
		find_program(TAU_HOST_C_COMPILER clang NO_CACHE)
		find_program(TAU_HOST_CXX_COMPILER clang++ NO_CACHE)
		if(NOT TAU_HOST_C_COMPILER OR NOT TAU_HOST_CXX_COMPILER)
			message(FATAL_ERROR "the native host tgf needs clang and clang++")
		endif()
	endif()
	set(_parser_args "-DTAU_PARSER_PACKAGE=sdk"
		"-DTAU_PARSER_LTO=${TAU_LTO}" "-DTAU_PARSER_LTO_FAT=ON")
	if(_cross)
		list(APPEND _parser_args
			"-DTAU_PARSER_HOST_C_COMPILER=${TAU_HOST_C_COMPILER}"
			"-DTAU_PARSER_HOST_CXX_COMPILER=${TAU_HOST_CXX_COMPILER}")
	endif()
	tau_deps_ensure_prefix(parser-sdk "${_parser}" TAU_PARSER_SDK_PREFIX
		${_parser_args})
	# tgf only runs on the build machine, so its LTO does not follow TAU_LTO: one
	# id serves every target preset of a host.
	if(_cross)
		_tau_deps_host_target(_host_target)
		tau_deps_producer_script(_host_parser "${_root}" parser-sdk "${_host_target}")
		tau_deps_ensure_host_prefix(tgf "${_host_parser}" TAU_TGF_PACKAGE_PREFIX
			"-DTAU_PARSER_PACKAGE=tgf"
			"-DTAU_PARSER_LTO=ON" "-DTAU_PARSER_LTO_FAT=ON")
	else()
		tau_deps_ensure_prefix(tgf "${_parser}" TAU_TGF_PACKAGE_PREFIX
			"-DTAU_PARSER_PACKAGE=tgf"
			"-DTAU_PARSER_LTO=ON" "-DTAU_PARSER_LTO_FAT=ON")
	endif()
	set(CMAKE_PREFIX_PATH "${CMAKE_PREFIX_PATH}" PARENT_SCOPE)
	set(TAU_UNORDERED_DENSE_PREFIX "${TAU_UNORDERED_DENSE_PREFIX}" PARENT_SCOPE)
	set(TAU_FTXUI_PREFIX "${TAU_FTXUI_PREFIX}" PARENT_SCOPE)
	set(TAU_PARSER_SDK_PREFIX "${TAU_PARSER_SDK_PREFIX}" PARENT_SCOPE)
	set(TAU_TGF_PACKAGE_PREFIX "${TAU_TGF_PACKAGE_PREFIX}" PARENT_SCOPE)
endfunction()

# Curl is a system package on native Linux and macOS, which both ship
# libcurl. The three Windows targets have none, so they build the pinned static
# curl and define CURL::libcurl for nlang.
function(tau_deps_resolve_curl)
	if(NOT "CURL" IN_LIST TAU_BA_REQUIRED_PACKAGES)
		return()
	endif()
	if(NOT TAU_DEPS_TARGET MATCHES "^windows-")
		return()
	endif()
	tau_deps_producer_script(_curl_producer "${PROJECT_SOURCE_DIR}" curl)
	tau_deps_ensure_prefix(curl "${_curl_producer}" TAU_CURL_PREFIX)
	if(NOT TARGET CURL::libcurl)
		add_library(CURL::libcurl STATIC IMPORTED)
		# MSVC names its import/static library .lib; MinGW names it .a.
		set(_curl_lib "${TAU_CURL_PREFIX}/lib/libcurl.a")
		if(TAU_DEPS_TARGET MATCHES "^windows-.*-msvc$")
			set(_curl_lib "${TAU_CURL_PREFIX}/lib/libcurl.lib")
		endif()
		set_target_properties(CURL::libcurl PROPERTIES
			IMPORTED_LOCATION "${_curl_lib}"
			INTERFACE_INCLUDE_DIRECTORIES "${TAU_CURL_PREFIX}/include"
			INTERFACE_COMPILE_DEFINITIONS "CURL_STATICLIB"
			INTERFACE_LINK_LIBRARIES
				"ws2_32;crypt32;secur32;bcrypt;iphlpapi")
	endif()
	set(TAU_CURL_PREFIX "${TAU_CURL_PREFIX}" PARENT_SCOPE)
	set(TAU_HAVE_STORE_CURL TRUE PARENT_SCOPE)
endfunction()

# Spot is a host tool Tau only execs (ltlsynt, autfilt, ltlfilt, ltl2tgba); nothing
# links it. A host ltlsynt on PATH -- apt, brew, conda -- is kept when it is
# Spot 2.16 or later and passes the probes of the defects that the store
# package is patched for (scripts/dep/common/spot/patches), except in a
# package build. Otherwise the store
# package supplies the tools, and configure publishes its bin directory as
# TAU_SPOT_BIN, which tau searches before PATH. The Windows targets always take
# the package: a host PATH tool cannot carry the runtime DLLs of the PE, and wine
# cannot load an ELF.
#
# windows-x86_64-mingw takes the windows-x86_64-msvc entry, the Windows PE a
# MinGW tau execs. Every other target builds its own package. Under that id the
# producer applies the msvc host guard before it reads any store, so a configure
# on a Linux host always misses. A miss warns and leaves TAU_SPOT_BIN empty, and
# the LTL suites skip, because spot is an optional test-time tool. Do not fall
# back to a host ltlsynt: an ELF under an .exe name would make the suites run
# and fail instead of skip.
function(tau_deps_resolve_spot)
	# A wasm module cannot exec a host process, so no spot package serves it.
	# The LTL suites skip there through ltlsynt_available().
	if(TAU_DEPS_TARGET STREQUAL "wasm32-emscripten")
		message(STATUS "Spot not used on ${TAU_DEPS_TARGET}")
		return()
	endif()
	set(_windows_targets "windows-x86_64-msvc" "windows-arm64-msvc"
		"windows-x86_64-mingw")
	# A package ships the store tools: a host ltlsynt loads the host's Spot
	# libraries, which a package cannot carry.
	set(_package_ships_spot OFF)
	if(TAU_BUILD_EXECUTABLE AND (TAU_DEB_PACKAGE OR TAU_RPM_PACKAGE
			OR TAU_MACOS_PACKAGE OR TAU_WINDOWS_PACKAGE OR TAU_WINDOWS_ZIP_PACKAGE))
		set(_package_ships_spot ON)
	endif()
	find_program(TAU_HOST_LTLSYNT ltlsynt NO_CACHE)
	if(TAU_HOST_LTLSYNT AND NOT TAU_DEPS_TARGET IN_LIST _windows_targets
			AND NOT _package_ships_spot)
		# The ltl-witness game runs `--semantics=Moore`, which Spot has since
		# 2.16. --verify exits with 2 on the first probe formula when
		# to_parity() has the defect that
		# 0001-to_parity-prefix-after-degeneralization.patch fixes.
		set(_spot_min_version 2.16)
		set(_host_spot_refused "")
		execute_process(COMMAND "${TAU_HOST_LTLSYNT}" --version
			OUTPUT_VARIABLE _ltlsynt_version ERROR_QUIET
			RESULT_VARIABLE _ltlsynt_rc)
		if(NOT _ltlsynt_rc EQUAL 0
				OR NOT _ltlsynt_version MATCHES "\\(spot\\) ([0-9]+\\.[0-9]+(\\.[0-9]+)?)")
			set(_host_spot_refused "gives no Spot version")
		elseif(CMAKE_MATCH_1 VERSION_LESS _spot_min_version)
			set(_host_spot_refused "is Spot ${CMAKE_MATCH_1}, older than ${_spot_min_version}")
		else()
			set(_host_spot_version "${CMAKE_MATCH_1}")
			execute_process(COMMAND "${TAU_HOST_LTLSYNT}"
					-f "!b & (FGb | (GFc & FG!a) | G(Fa & F!c))" --outs=a,b,c --verify
				OUTPUT_QUIET ERROR_QUIET TIMEOUT 60
				RESULT_VARIABLE _ltlsynt_verify_rc)
			if(NOT _ltlsynt_verify_rc EQUAL 0)
				set(_host_spot_refused "is Spot ${_host_spot_version}, whose to_parity() returns a strategy that breaks its formula")
			else()
				# Each probe gives the wrong answer without the patch of
				# the same number: 0002 (obligations), 0003
				# (decomposition), 0004 (Moore direct strategy).
				foreach(_probe
						"REALIZABLE|--outs=a|-f|Ga & !(XGa & XX(0))"
						"REALIZABLE|--ins=i,j|--outs=o|-f|((i <-> o) & j) -> (Xj & XXj)"
						"UNREALIZABLE|--ins=i,j|--outs=o|--semantics=Moore|--obligation-synthesis=no|-f|G(o <-> (i & j))")
					string(REPLACE "|" ";" _probe "${_probe}")
					list(POP_FRONT _probe _probe_expected)
					execute_process(COMMAND "${TAU_HOST_LTLSYNT}" --realizability ${_probe}
						OUTPUT_VARIABLE _probe_out ERROR_QUIET TIMEOUT 60)
					if(NOT _probe_out MATCHES "^${_probe_expected}\n")
						set(_host_spot_refused "is Spot ${_host_spot_version}, which gives a wrong realizability answer that the store package is patched for")
						break()
					endif()
				endforeach()
			endif()
		endif()
		if(NOT _host_spot_refused)
			message(STATUS "Spot ${_host_spot_version} from PATH: ${TAU_HOST_LTLSYNT}")
			return()
		endif()
		message(STATUS "${TAU_HOST_LTLSYNT} ${_host_spot_refused}: taking the store package")
	endif()
	if(TAU_DEPS_TARGET STREQUAL "windows-x86_64-mingw")
		tau_deps_producer_script(_spot_producer "${PROJECT_SOURCE_DIR}" spot
			"windows-x86_64-msvc")
		tau_deps_ensure_prefix_as(spot "${_spot_producer}"
			"windows-x86_64-msvc" TAU_SPOT_PREFIX OPTIONAL)
		if(NOT TAU_SPOT_PREFIX)
			message(STATUS "Spot not resolved: the LTL suites skip")
			return()
		endif()
	else()
		tau_deps_producer_script(_spot_producer "${PROJECT_SOURCE_DIR}" spot)
		tau_deps_ensure_prefix(spot "${_spot_producer}" TAU_SPOT_PREFIX)
	endif()
	set(TAU_SPOT_PREFIX "${TAU_SPOT_PREFIX}" PARENT_SCOPE)
	set(TAU_SPOT_BIN "${TAU_SPOT_PREFIX}/bin" PARENT_SCOPE)
	message(STATUS "Spot from store: TAU_SPOT_BIN=${TAU_SPOT_PREFIX}/bin")
endfunction()

# Evict stale store entries once every dependency this configure needs is
# resolved. The resolved entries are in use and are never evicted.
function(tau_deps_evict_store)
	if(NOT DEFINED TAU_STORE_KEEP OR TAU_STORE_KEEP EQUAL 0)
		return()
	endif()
	set(_in_use "")
	foreach(_var TAU_PARSER_SDK_PREFIX TAU_TGF_PACKAGE_PREFIX
			TAU_UNORDERED_DENSE_PREFIX TAU_FTXUI_PREFIX
			CVC5_STORE_PREFIX BOOST_STORE_PREFIX TAU_CURL_PREFIX
			TAU_SPOT_PREFIX)
		if(DEFINED ${_var} AND NOT "${${_var}}" STREQUAL "")
			get_filename_component(_entry "${${_var}}" DIRECTORY)
			list(APPEND _in_use "${_entry}")
		endif()
	endforeach()
	tau_store_evict("${TAU_SHARED_PREFIX_RESOLVED}" "${TAU_STORE_KEEP}"
		${_in_use})
endfunction()
