# populates TAU_GIT_DESCRIBED, TAU_GIT_BRANCH and TAU_GIT_COMMIT_HASH variables

# Skip outside a git checkout (a tau-compiled spec's emitted project has none).
# A container build without .git supplies the same three values as env vars.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
execute_process(
	COMMAND git describe --tags --always --dirty
	WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
	OUTPUT_VARIABLE TAU_GIT_DESCRIBED
	OUTPUT_STRIP_TRAILING_WHITESPACE
)
execute_process(
	COMMAND git rev-parse --abbrev-ref HEAD
	WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
	OUTPUT_VARIABLE TAU_GIT_BRANCH
	OUTPUT_STRIP_TRAILING_WHITESPACE
)
execute_process(
	COMMAND git log -1 --format=%h
	WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
	OUTPUT_VARIABLE TAU_GIT_COMMIT_HASH
	OUTPUT_STRIP_TRAILING_WHITESPACE
)
# A commit or a checkout changes the values above, so the files that git
# moves with the head are configure dependencies: HEAD, its reflog and the
# branch HEAD names. git rev-parse --git-path finds them in a worktree too,
# where .git is a file.
execute_process(
	COMMAND git symbolic-ref -q HEAD
	WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
	OUTPUT_VARIABLE _tau_git_head_ref
	OUTPUT_STRIP_TRAILING_WHITESPACE
	ERROR_QUIET
)
foreach(_tau_git_path HEAD logs/HEAD ${_tau_git_head_ref})
	execute_process(
		COMMAND git rev-parse --git-path ${_tau_git_path}
		WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
		OUTPUT_VARIABLE _tau_git_file
		OUTPUT_STRIP_TRAILING_WHITESPACE
		ERROR_QUIET
	)
	if(_tau_git_file)
		get_filename_component(_tau_git_file "${_tau_git_file}" ABSOLUTE
			BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
		if(EXISTS "${_tau_git_file}")
			set_property(DIRECTORY APPEND PROPERTY
				CMAKE_CONFIGURE_DEPENDS "${_tau_git_file}")
		endif()
	endif()
endforeach()
else()
	set(TAU_GIT_DESCRIBED "$ENV{TAU_GIT_DESCRIBED}")
	set(TAU_GIT_BRANCH "$ENV{TAU_GIT_BRANCH}")
	set(TAU_GIT_COMMIT_HASH "$ENV{TAU_GIT_COMMIT_HASH}")
endif()
