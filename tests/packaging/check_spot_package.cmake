# Checks the Spot store package at PREFIX: its ltlsynt is built with the
# patches of PATCH_DIR, and the package carries them and names them.
#
#   cmake -DPREFIX=<spot package prefix> -DPATCH_DIR=<repo>/scripts/dep/common/spot/patches \
#         -DEXE_SUFFIX=<"" or .exe> -P check_spot_package.cmake

cmake_minimum_required(VERSION 3.22)

foreach(_var PREFIX PATCH_DIR EXE_SUFFIX)
	if(NOT DEFINED ${_var})
		message(FATAL_ERROR "check_spot_package: ${_var} is not set")
	endif()
endforeach()

file(GLOB _patches "${PATCH_DIR}/*.patch")
if(NOT _patches)
	message(FATAL_ERROR "check_spot_package: no patch in ${PATCH_DIR}")
endif()
set(_notice "${PREFIX}/share/licenses/spot/PATCHES.md")
if(NOT EXISTS "${_notice}")
	message(FATAL_ERROR "check_spot_package: ${_notice} is missing")
endif()
file(READ "${_notice}" _notice_text)
foreach(_patch ${_patches})
	get_filename_component(_name "${_patch}" NAME)
	set(_kept "${PREFIX}/src/patches/${_name}")
	if(NOT EXISTS "${_kept}")
		message(FATAL_ERROR "check_spot_package: ${_kept} is missing")
	endif()
	file(SHA256 "${_patch}" _want)
	file(SHA256 "${_kept}" _got)
	if(NOT _want STREQUAL _got)
		message(FATAL_ERROR "check_spot_package: ${_kept} is not ${_patch}")
	endif()
	string(FIND "${_notice_text}" "${_name}" _named)
	string(FIND "${_notice_text}" "${_want}" _hashed)
	if(_named EQUAL -1 OR _hashed EQUAL -1)
		message(FATAL_ERROR "check_spot_package: ${_notice} does not name ${_name}")
	endif()
endforeach()

# The tools of a Linux package are stripped. With its debug information
# ltlsynt alone is 69 MB from clang and 131 MB from gcc, and the 18 tools are
# 1 to 2 GB; stripped it is about 7 MB.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND EXE_SUFFIX STREQUAL "")
	file(SIZE "${PREFIX}/bin/ltlsynt" _ltlsynt_size)
	if(_ltlsynt_size GREATER 33554432)
		message(FATAL_ERROR "check_spot_package: ${PREFIX}/bin/ltlsynt is "
			"${_ltlsynt_size} bytes, more than 32 MB: the package's tools "
			"are not stripped")
	endif()
endif()

# 0001-to_parity-prefix-after-degeneralization.patch: without it the default
# construction returns a strategy that --verify rejects (exit code 2) for the
# first two formulas, and no verdict for the third ("Too many acceptance sets
# used").
set(_formulas
	"!b & (FGb | (GFc & FG!a) | G(Fa & F!c))"
	"(!b U a) & ((GFd & GF!d) | (GF!b & (FG!a & GF!d)) | FGb)"
	"(d U d) & (G(Fb&F!c)|(GFc&GFa)|(FGd&(G(F!c&F!b)&GF!a))|FG!d)")
foreach(_formula ${_formulas})
	execute_process(
		COMMAND "${PREFIX}/bin/ltlsynt${EXE_SUFFIX}" -f "${_formula}"
			--outs=a,b,c,d --verify
		RESULT_VARIABLE _rc
		OUTPUT_VARIABLE _out
		ERROR_VARIABLE _err
		TIMEOUT 120)
	if(NOT _rc EQUAL 0 OR NOT _out MATCHES "^REALIZABLE")
		message(FATAL_ERROR "check_spot_package: ltlsynt --verify failed "
			"(${_rc}) for ${_formula}:\n${_err}")
	endif()
endforeach()
