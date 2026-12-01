# Checks the configure options of the cvc5 store recipe, from its text:
#
#   cmake -DRECIPE=<scripts/dep/common/cvc5.sh> -P check_cvc5_recipe_args.cmake
#
# - The options the producer hands to cvc5's configure.sh are the options the
#   identity of the package records (_DEP_CVC5_CONFIGURE_ARGS). The recipe
#   writes them twice, and an option in one place only gives a package whose
#   key does not say how it was built.
# - The package installs its libraries under lib on every host. The recipe
#   reads <prefix>/lib, while cvc5's GNUInstallDirs default is lib64 on 64-bit
#   Linux hosts that are neither Debian-based nor Arch.

cmake_minimum_required(VERSION 3.22)

if(NOT DEFINED RECIPE)
	message(FATAL_ERROR "check_cvc5_recipe_args: RECIPE is not set")
endif()
if(NOT EXISTS "${RECIPE}")
	message(FATAL_ERROR "check_cvc5_recipe_args: no recipe at ${RECIPE}")
endif()
file(READ "${RECIPE}" _text)

# The options of a piece of the recipe: its words that start with a dash,
# without the words of a shell expansion. Sorted, one per line.
function(options_of out piece)
	string(REGEX REPLACE "\\\\\n" " " piece "${piece}")
	string(REGEX REPLACE "[ \t\n]+" ";" _words "${piece}")
	set(_opts "")
	foreach(_w IN LISTS _words)
		if(_w MATCHES "^-[-A-Za-z]")
			list(APPEND _opts "${_w}")
		endif()
	endforeach()
	list(SORT _opts)
	list(JOIN _opts "\n" _joined)
	set(${out} "${_joined}" PARENT_SCOPE)
endfunction()

# the producer's call: from ./configure.sh to the build name, which with the
# prefix is added there and is no part of the recorded options
string(FIND "${_text}" "./configure.sh " _call_at)
if(_call_at EQUAL -1)
	message(FATAL_ERROR "check_cvc5_recipe_args: the recipe calls no ./configure.sh")
endif()
string(SUBSTRING "${_text}" ${_call_at} -1 _call)
string(FIND "${_call}" "--name=build" _call_end)
if(_call_end EQUAL -1)
	message(FATAL_ERROR "check_cvc5_recipe_args: the configure call names no build")
endif()
string(SUBSTRING "${_call}" 0 ${_call_end} _call)
string(REPLACE "./configure.sh " "" _call "${_call}")

# the recorded options: the body of the array
string(FIND "${_text}" "\n_DEP_CVC5_CONFIGURE_ARGS=(" _rec_at)
if(_rec_at EQUAL -1)
	message(FATAL_ERROR "check_cvc5_recipe_args: the recipe records no _DEP_CVC5_CONFIGURE_ARGS")
endif()
string(SUBSTRING "${_text}" ${_rec_at} -1 _rec)
string(FIND "${_rec}" "\n)" _rec_end)
if(_rec_end EQUAL -1)
	message(FATAL_ERROR "check_cvc5_recipe_args: _DEP_CVC5_CONFIGURE_ARGS does not end")
endif()
string(SUBSTRING "${_rec}" 0 ${_rec_end} _rec)
string(REPLACE "_DEP_CVC5_CONFIGURE_ARGS=(" "" _rec "${_rec}")

options_of(_called "${_call}")
options_of(_recorded "${_rec}")
if(_called STREQUAL "")
	message(FATAL_ERROR "check_cvc5_recipe_args: no option read from the configure call")
endif()
if(NOT _called STREQUAL _recorded)
	message(FATAL_ERROR "check_cvc5_recipe_args: the producer's configure "
		"options differ from the recorded ones.\nproducer:\n${_called}\n"
		"recorded:\n${_recorded}")
endif()

string(REPLACE "\n" ";" _list "${_called}")
if(NOT "-DCMAKE_INSTALL_LIBDIR=lib" IN_LIST _list)
	message(FATAL_ERROR "check_cvc5_recipe_args: the configure options lack "
		"-DCMAKE_INSTALL_LIBDIR=lib, so a lib64 host installs the package "
		"under lib64, where the recipe does not read it.\noptions:\n${_called}")
endif()
