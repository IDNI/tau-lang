# Rejects the fold shapes AGENTS.md forbids in the C++ of src/, tests/ and
# bindings/:
#  - a lambda expression called in a fold pattern, `(([&] { ... })(), ...)`,
#    which crashes clang 17 and 19;
#  - a conditional operator folded over a pack,
#    `((c ? (out = x, true) : false) || ...)`, which instantiates both arms for
#    every BA;
#  - a requires-expression in the body of a per-element lambda, the
#    `[&]<typename BA>() { ... }` that pack_visit_all and pack_owner_apply call
#    once per BA, which crashes gcc 13.
# The conditional is matched line by line; the other two over the body of
# each lambda expression and what follows it. Line comments do not count.
# Samples of each shape, and of code that only looks like one, are checked
# first, so a pattern that stops matching fails the test too.
#
# Run as: cmake -DROOT=<source dir> -DWORK=<scratch dir> -P check_fold_shapes.cmake

# Script mode reads no project minimum.
cmake_minimum_required(VERSION 3.22.1)

if(NOT ROOT OR NOT WORK)
	message(FATAL_ERROR
		"usage: cmake -DROOT=<source dir> -DWORK=<scratch dir> -P ${CMAKE_CURRENT_LIST_FILE}")
endif()

# `: false) || ...`: the last arm of a conditional as the pattern of a fold. A
# single colon, so `std::string::npos) && ...` does not count.
set(_conditional "[^:]:[ \t]*[A-Za-z0-9_]+\\)[ \t]*(\\|\\||&&|,|\\+)[ \t]*\\.\\.\\.")
# `[&]<typename BA>()`: a lambda of one type or index and no argument, the
# shape of a fold's per-element lambda.
set(_per_element
	"\\[[&=A-Za-z0-9_, ]*\\][ \t]*<[ \t]*(typename|std::size_t|size_t)[ \t]+[A-Za-z_][A-Za-z0-9_]*[ \t]*>[ \t]*\\([ \t]*\\)")
# `[&](auto x) -> T {`: any other lambda expression, up to the brace of its
# body. The introducer is the first group, the rest of the head the second.
set(_lambda
	"(\\[[&=A-Za-z0-9_, ]*\\])([ \t\n]*(<[^<>{};]*>)?[ \t\n]*(\\([^(){};]*\\))?[ \t\n]*(mutable[ \t\n]*)?(->[^{};]*)?{)")
# `)(), ...`: what follows the body of a lambda expression called as the
# pattern of a fold.
set(_called_in_fold
	"^[ \t\n]*\\)?[ \t\n]*\\([^()]*\\)[ \t\n]*(,|&&|\\|\\||\\+|\\*)[ \t\n]*\\.\\.\\.")
set(_requires "(^|[^A-Za-z0-9_])requires([^A-Za-z0-9_]|$)")

# Sets <out> to one "<name>:<line>: <shape>" item per forbidden shape of
# <file>.
function(fold_shape_hits out file name)
	set(hits "")
	file(READ "${file}" text)
	string(REGEX REPLACE "//[^\n]*" "" text "${text}")
	# Each lambda expression starts with a marker of its kind.
	string(REGEX REPLACE "${_per_element}" "@PER_ELEMENT@" text "${text}")
	string(REGEX REPLACE "${_lambda}" "@LAMBDA@\\2" text "${text}")
	# What would split or glue the items of a CMake list goes next.
	string(REPLACE "\\" "/" text "${text}")
	string(REPLACE ";" "#" text "${text}")
	string(REPLACE "[" "(" text "${text}")
	string(REPLACE "]" ")" text "${text}")

	if(text MATCHES "${_conditional}")
		string(REPLACE "\n" ";" lines "${text}")
		set(n 0)
		foreach(line IN LISTS lines)
			math(EXPR n "${n} + 1")
			if(" ${line}" MATCHES "${_conditional}")
				list(APPEND hits "${name}:${n}: a conditional operator in a fold")
			endif()
		endforeach()
	endif()

	if(NOT text MATCHES "@PER_ELEMENT@|@LAMBDA@")
		set(${out} "${hits}" PARENT_SCOPE)
		return()
	endif()
	string(REPLACE "@PER_ELEMENT@" ";@PER_ELEMENT@" text "${text}")
	string(REPLACE "@LAMBDA@" ";@LAMBDA@" text "${text}")
	set(pieces "${text}")
	list(LENGTH pieces count)
	list(GET pieces 0 before)
	string(REGEX MATCHALL "\n" newlines "${before}")
	list(LENGTH newlines line)
	math(EXPR line "${line} + 1")
	math(EXPR last "${count} - 1")
	foreach(i RANGE 1 ${last})
		list(GET pieces ${i} piece)
		# a lambda's body may hold lambdas of its own, so it is read from
		# its own piece on, across the next ones
		list(SUBLIST pieces ${i} 16 window)
		list(JOIN window "" window)
		string(FIND "${window}" "{" open)
		if(open GREATER_EQUAL 0)
			string(SUBSTRING "${window}" ${open} -1 rest)
			string(REGEX REPLACE "([{}])" ";\\1;" tokens "${rest}")
			set(depth 0)
			set(body "")
			set(after "")
			set(closed FALSE)
			foreach(token IN LISTS tokens)
				if(closed)
					set(after "${token}")
					break()
				elseif(token STREQUAL "{")
					math(EXPR depth "${depth} + 1")
				elseif(token STREQUAL "}")
					math(EXPR depth "${depth} - 1")
					if(depth EQUAL 0)
						set(closed TRUE)
					endif()
				else()
					string(APPEND body " ${token}")
				endif()
			endforeach()
			if(closed AND after MATCHES "${_called_in_fold}")
				list(APPEND hits "${name}:${line}: a lambda expression called in a fold pattern")
			endif()
			if(piece MATCHES "^@PER_ELEMENT@" AND body MATCHES "${_requires}")
				list(APPEND hits "${name}:${line}: a requires-expression in a per-element lambda")
			endif()
		endif()
		string(REGEX MATCHALL "\n" newlines "${piece}")
		list(LENGTH newlines n)
		math(EXPR line "${line} + ${n}")
	endforeach()
	set(${out} "${hits}" PARENT_SCOPE)
endfunction()

# The samples: three forbidden shapes, and code that only looks like them.
file(MAKE_DIRECTORY "${WORK}")
file(WRITE "${WORK}/forbidden.h" [=[
void f() {
	(([&] { g(); })(), ...);
	(void)((c ? (out = x, true) : false) || ...);
	auto l = [&]<typename BA>() {
		if constexpr (requires { h<BA>(); }) h<BA>();
	};
	([&](auto v) {
		h(v);
	}(vs), ...);
}
]=])
file(WRITE "${WORK}/allowed.h" [=[
bool f() {
	pack_visit_all<N>([&]<typename BA>() {
		// a requires-expression would not belong here
		if constexpr (ba_has_x<N, BA>) h<BA>();
	});
	(F<Ts>{}(), ...);
	auto one = [&] { return 1; }();
	std::visit([](const auto& x) { if constexpr (requires { x.f(); }) x.f(); }, v);
	[&]<std::size_t... Is>(std::index_sequence<Is...>) {
		(g<Is>(), ...);
	}(std::make_index_sequence<3>{});
	return ((s.find(t) != std::string::npos) && ...);
}
]=])
fold_shape_hits(_forbidden "${WORK}/forbidden.h" forbidden.h)
fold_shape_hits(_allowed "${WORK}/allowed.h" allowed.h)
list(SORT _forbidden)
set(_want
	"forbidden.h:2: a lambda expression called in a fold pattern"
	"forbidden.h:3: a conditional operator in a fold"
	"forbidden.h:4: a requires-expression in a per-element lambda"
	"forbidden.h:7: a lambda expression called in a fold pattern")
if(NOT "${_forbidden}" STREQUAL "${_want}" OR _allowed)
	list(JOIN _forbidden "\n" _forbidden)
	list(JOIN _allowed "\n" _allowed)
	message(FATAL_ERROR "the fold shape patterns no longer match their samples\n"
		"forbidden sample:\n${_forbidden}\nallowed sample:\n${_allowed}")
endif()

file(GLOB_RECURSE _files LIST_DIRECTORIES false
	"${ROOT}/src/*.h" "${ROOT}/src/*.cpp"
	"${ROOT}/tests/*.h" "${ROOT}/tests/*.cpp"
	"${ROOT}/bindings/*.h" "${ROOT}/bindings/*.cpp")
# the header the build generates from the others, and doctest's own
list(REMOVE_ITEM _files "${ROOT}/src/tau.h" "${ROOT}/src/doctest.h")
set(_all_hits "")
foreach(_file IN LISTS _files)
	file(RELATIVE_PATH _name "${ROOT}" "${_file}")
	fold_shape_hits(_hits "${_file}" "${_name}")
	list(APPEND _all_hits ${_hits})
endforeach()
list(LENGTH _files _count)
if(_all_hits)
	list(LENGTH _all_hits _n)
	list(JOIN _all_hits "\n" _all_hits)
	message(FATAL_ERROR "${_n} fold shapes AGENTS.md forbids:\n${_all_hits}")
endif()
message(STATUS "no fold shape AGENTS.md forbids in ${_count} files")
