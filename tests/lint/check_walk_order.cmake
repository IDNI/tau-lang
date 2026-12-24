# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
#
# scripts/check-walk-order.py finds what it is there to find, on samples, and
# then nothing new in src (docs/design/same_answer.md).
#
# usage: cmake -DPYTHON=... -DROOT=<source tree> -DWORK=<scratch> -P <this file>

set(script "${ROOT}/scripts/check-walk-order.py")

# Runs the check over a tree whose only source is @p code; @p kinds is what it
# has to list, in order, and an empty list where the code is fine.
function(sample name code kinds)
	file(REMOVE_RECURSE "${WORK}/${name}")
	file(WRITE "${WORK}/${name}/src/sample.h" "${code}\n")
	execute_process(COMMAND "${PYTHON}" -I "${script}" "${WORK}/${name}" --list
		OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE code_of)
	if (NOT code_of EQUAL 0)
		message(FATAL_ERROR "sample ${name}: the check failed: ${err}")
	endif ()
	string(REGEX MATCHALL "(^|\n)[A-Z]+\t" found "${out}")
	string(REGEX REPLACE "[\n\t]" "" found "${found}")
	if (NOT "${found}" STREQUAL "${kinds}")
		message(FATAL_ERROR
			"sample ${name}: found \"${found}\", expected \"${kinds}\"")
	endif ()
endfunction()

sample(address_set
	"void f(std::set<tref> s) {\n\tfor (tref x : s) g(x);\n}" "ADDR")
sample(address_map
	"std::unordered_map<tref, int> m;\nauto i = m.begin();" "ADDR")
sample(address_sort
	"void f(trefs& v) {\n\tstd::sort(v.begin(), v.end());\n\tstd::ranges::sort(v, std::less<>{});\n}"
	"ADDR;ADDR")
sample(address_sort_after_return
	"trefs f(bool b) {\n\ttrefs v;\n\tif (b) return v;\n\tstd::sort(v.begin(), v.end());\n\treturn v;\n}"
	"ADDR")
sample(content_sort
	"void f(trefs& v, std::vector<int>& w) {\n\tstd::sort(v.begin(), v.end(), tau::subtree_less);\n\tstd::sort(w.begin(), w.end());\n}"
	"")
sample(alias
	"using seen_t = std::unordered_set<htref>;\nseen_t seen;\nvoid f() { for (auto& x : seen) g(x); }"
	"ADDR")
sample(hash
	"void f(const std::unordered_map<std::string, int>& m) {\n\tfor (auto& [k, v] : m) g(k);\n}"
	"HASH")
sample(counter
	"static size_t next = 0;\nstd::string name() { return std::to_string(next++); }"
	"COUNTER")
sample(clock "auto t = std::chrono::steady_clock::now();" "CLOCK")
sample(random "std::random_device d;" "RANDOM")
sample(string_hash "auto h = std::hash<std::string>{}(s);" "STDHASH")
sample(content_order
	"void f(subtree_set<node> s, std::map<std::string, tref> m) {\n\tfor (tref x : s) g(x);\n\tfor (auto& [k, v] : m) g(v);\n}"
	"")
sample(other_name
	"void f(std::set<tref> s) { h(s); }\nvoid k(const trefs& s) {\n\tfor (tref x : s) g(x);\n}"
	"")
sample(comment "// for (tref x : std::set<tref>())\nstatic const size_t limit = 3;" "")

# A place without a row fails, and so does a row without a place.
file(WRITE "${WORK}/clock/tests/lint/walk_order.txt" "# none\n")
execute_process(COMMAND "${PYTHON}" -I "${script}" "${WORK}/clock"
	OUTPUT_QUIET RESULT_VARIABLE missed)
file(WRITE "${WORK}/comment/tests/lint/walk_order.txt"
	"CLOCK\t1\tsrc/sample.h\t-\ta reason\n")
execute_process(COMMAND "${PYTHON}" -I "${script}" "${WORK}/comment"
	OUTPUT_QUIET RESULT_VARIABLE stale)
if (NOT missed EQUAL 1 OR NOT stale EQUAL 1)
	message(FATAL_ERROR "a new place gave ${missed}, a stale row ${stale}")
endif ()

execute_process(COMMAND "${PYTHON}" -I "${script}" "${ROOT}"
	OUTPUT_VARIABLE out RESULT_VARIABLE failed)
message(STATUS "${out}")
if (failed)
	message(FATAL_ERROR "see docs/design/same_answer.md, \"The check\"")
endif ()
