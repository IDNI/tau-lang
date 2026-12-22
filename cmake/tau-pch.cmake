# Precompiled headers that ccache can cache.
#
# ccache leaves a compile that reads a precompiled header uncached unless it is
# told that the header's macros and time stamps are safe to ignore
# (sloppiness pch_defines and time_macros), and clang writes the time stamps of
# the included files into the header unless -fno-pch-timestamp is given, so
# that the same sources would give a new header, and a miss, in every build.
include_guard(GLOBAL)

if(TAU_HEAVY_JOBS_RESOLVED GREATER 0)
	set_property(GLOBAL APPEND PROPERTY JOB_POOLS tau_pch=1)
endif()

# Making one takes about 2 GB, more than any unit that uses it, so they are made
# one at a time. The pool is their own: in the heavy pool
# (cmake/tau-heavy-pool.cmake) the header of the suites would wait for the
# library's shards, and all suites with it.
#
# tau_pch_cacheable(<target>): call for the target that owns a precompiled
# header and for every target that reuses it.
function(tau_pch_cacheable target)
	if(TAU_HEAVY_JOBS_RESOLVED GREATER 0)
		set_property(TARGET ${target} PROPERTY
			JOB_POOL_PRECOMPILE_HEADER tau_pch)
	endif()
	if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND NOT MSVC)
		target_compile_options(${target} PRIVATE
			"SHELL:-Xclang -fno-pch-timestamp")
	endif()
	if(CMAKE_CXX_COMPILER_LAUNCHER)
		set_target_properties(${target} PROPERTIES CXX_COMPILER_LAUNCHER
			"${CMAKE_COMMAND};-E;env;CCACHE_SLOPPINESS=pch_defines,time_macros;${CMAKE_CXX_COMPILER_LAUNCHER}")
	endif()
endfunction()
