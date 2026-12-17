# check_readme_text.cmake -DFILE=<markdown> -DMUST=<text> | -DMUST_NOT=<text>:
# the file holds MUST (collapsed over line breaks) or, with MUST_NOT, does not
# hold it. Run with -P, without a shell, so that it runs on Windows as well.
file(READ "${FILE}" text)
# A sentence of the README is wrapped, so compare it on one line.
string(REGEX REPLACE "[ \t\r\n]+" " " text "${text}")
if(DEFINED MUST)
	string(FIND "${text}" "${MUST}" at)
	if(at EQUAL -1)
		message(FATAL_ERROR "${FILE} lacks: ${MUST}")
	endif()
endif()
if(DEFINED MUST_NOT)
	string(FIND "${text}" "${MUST_NOT}" at)
	if(NOT at EQUAL -1)
		message(FATAL_ERROR "${FILE} still holds: ${MUST_NOT}")
	endif()
endif()
