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

# _check_answer(<expected> <arg>...) runs ltlsynt --realizability with the
# arguments and fails unless it prints the expected answer first.
function(_check_answer _expected)
	execute_process(
		COMMAND "${PREFIX}/bin/ltlsynt${EXE_SUFFIX}" --realizability ${ARGN}
		OUTPUT_VARIABLE _out
		ERROR_VARIABLE _err
		TIMEOUT 120)
	if(NOT _out MATCHES "^${_expected}\n")
		string(JOIN " " _args ${ARGN})
		message(FATAL_ERROR "check_spot_package: ltlsynt ${_args} answers "
			"'${_out}', expected ${_expected}:\n${_err}")
	endif()
endfunction()

# 0002-obligation-synthesis-fold-constant-operands.patch: without it the
# on-the-fly construction for obligations answers UNREALIZABLE.
_check_answer(REALIZABLE --outs=a -f "Ga & !(XGa & XX(0))")
_check_answer(REALIZABLE --outs=a -f "Ga & !(XGa & XXa & XX!a)")
_check_answer(REALIZABLE --ins=s --outs=c3,c4
	-f "!(G(c3 <-> c4) -> (!s & XGs & XX(0)))")
# 0003-ltlsynt-decomposition-unrealizable-part.patch: without it the
# decomposition drops the assumption the controller falsifies and answers
# UNREALIZABLE. Under Moore semantics the controller cannot falsify it.
_check_answer(REALIZABLE --ins=i,j --outs=o -f "((i <-> o) & j) -> (Xj & XXj)")
_check_answer(REALIZABLE --ins=i,j --outs=o,a,b
	-f "(G(i <-> o) & GFj) -> ((a <-> Xj) & (b <-> j))")
_check_answer(UNREALIZABLE --ins=i,j --outs=o --semantics=Moore
	-f "((i <-> o) & j) -> (Xj & XXj)")
# 0004-ltlsynt-moore-direct-strategy.patch: without it the direct strategy
# of a Moore formula reads the inputs of its own step and the answer is
# REALIZABLE.
_check_answer(UNREALIZABLE --ins=i,j --outs=o --semantics=Moore
	--obligation-synthesis=no -f "G(o <-> (i & j))")
_check_answer(UNREALIZABLE --ins=i --outs=o --semantics=Moore
	--obligation-synthesis=no --global-equivalence=no -f "G(o <-> i)")
_check_answer(REALIZABLE --ins=i,j --outs=o --semantics=Moore
	--obligation-synthesis=no -f "G(o -> (i & j))")
# 0005-global-equivalence-disjunction-at-first-step.patch: without it the
# global equivalence reads the disjunctions of the first step as holding at
# every step and the answer is UNREALIZABLE.
_check_answer(REALIZABLE --ins=i --outs=p -f "Fp & (i | p) & (!i | !p)")
# 0006-ltlsynt-decomposition-equal-sides.patch: without it the decomposition
# hands on a part simplified to true and ltlsynt exits with "access to
# non-existing child".
_check_answer(REALIZABLE --ins=i --outs=q -f "G(i & q) -> (Gq & Gi)")

# The default construction gives up on this formula by an exception. tau asks
# another construction when it reads the message, so the tool must not crash.
execute_process(
	COMMAND "${PREFIX}/bin/ltlsynt${EXE_SUFFIX}" --realizability --outs=a,b,c
		-f "FGa | ((!GF!a | (Fb <-> Gc)) & (!(Fb <-> Gc) | GF!a))"
	RESULT_VARIABLE _rc
	OUTPUT_QUIET
	ERROR_VARIABLE _err
	TIMEOUT 120)
if(NOT _rc EQUAL 2 OR NOT _err MATCHES "Too many acceptance sets used")
	message(FATAL_ERROR "check_spot_package: ltlsynt ended with '${_rc}' where "
		"its default construction gives up, expected 2 and its message:\n${_err}")
endif()

# Spot recurses over the nesting of a formula. This one needs between 2 and
# 4 MiB of stack, more than the linker of a Windows tool reserves by default.
string(REPEAT "X(" 2000 _open)
string(REPEAT ")" 2000 _close)
_check_answer(UNREALIZABLE --ins=i --outs=o
	-f "${_open}G o${_close} & G(o -> X o) & !o & G F (i <-> o)")
