#!/bin/bash

source "$(dirname "${BASH_SOURCE[0]}")/env"

cd "${REPO_ROOT}"

normalize_args "$@"
[[ -z $PRESET ]] && PRESET="release"

# -v: cmake --build reads VERBOSE and prints every command of the build.
if [[ $VERBOSE == 1 ]]; then
	export VERBOSE
fi

# The build, heavy and test jobs, from the cores and the memory
# (cmake/tau-jobs.cmake); a -D on the command line or the environment variable
# keeps its value, and the compiler of the preset picks the per-job figures.
# The build jobs reach devrc through TAU_BUILD_JOBS and the configure computes
# the same heavy jobs from them; the test jobs run ctest below.
jobs_args=()
for arg in "$@"; do
	[[ $arg == -- ]] && break
	case "$arg" in
		-DTAU_BUILD_JOBS=*|-DTAU_HEAVY_JOBS=*|-DTAU_TEST_JOBS=*) jobs_args+=("$arg") ;;
	esac
done
read -r build_jobs heavy_jobs test_jobs < <(cmake "-DTAU_JOBS_PRESET=${PRESET}" \
	${jobs_args[@]+"${jobs_args[@]}"} \
	-P "${REPO_ROOT}/cmake/tau-jobs.cmake")
if [[ -z ${test_jobs:-} ]]; then
	echo "cmake/tau-jobs.cmake gave no job counts" >&2
	exit 1
fi
echo "Jobs: build ${build_jobs}, heavy ${heavy_jobs}, test ${test_jobs}"
export TAU_BUILD_JOBS="${build_jobs}"

# What `run` runs comes from CMakePresets.json: the tests, with the test jobs,
# when a test preset of this name exists, else the tau of the preset's build
# folder. A package preset runs cpack (preset_entry), and `run` adds nothing.
preset_info="$(tau_preset_info "${PRESET}")"
run_mode=""
if [[ $RUN == run && $PRESET != *package* ]]; then
	if [[ $(tau_preset_value "$preset_info" test_preset) == 1 ]]; then
		run_mode=tests
	else
		run_mode=program
	fi
fi

# An arm64 cross preset builds the binding for its target, so it takes the
# target venv ./dev dep-python-venv -DTAU_PYTHON_ARCH=aarch64 makes; without
# one TAU_PYTHON stays empty, and cmake/toolchains/aarch64-linux-gnu.cmake
# takes the interpreter of the multiarch layout.
if [[ -z ${TAU_PYTHON:-} \
		&& $(tau_preset_value "$preset_info" toolchain) == aarch64-linux-gnu.cmake ]]; then
	case "$(uname -m)" in
		aarch64|arm64) ;;
		*)
			dep_python() {
				local version python
				version="$(tau_python_version)"
				python="${TAU_SHARED_PREFIX:-${HOME}/.tau}/py${version%%.*}${version#*.}-aarch64/bin/python3"
				if [ -x "$python" ]; then
					printf '%s' "$python"
				fi
			}
			;;
	esac
fi

# The build jobs printed above are the ones devrc and the configure take.
# resolve_jobs drops -DTAU_BUILD_JOBS from the configure arguments and exports
# it instead; a positive count also reaches the configure cache in the typed
# spelling, which survives that drop. Any other -DTAU_BUILD_JOBS, 0 among them,
# asked for the computed count, so it is left out, and the typed spelling
# empties a cached count, so the configure reads the exported one.
# `run` is taken out here and handled below.
jobs_cached="-DTAU_BUILD_JOBS:STRING="
preset_args=()
after_dashes=0
for arg in "$@"; do
	if [[ $arg == -- ]]; then
		after_dashes=1
	elif [[ $after_dashes == 0 ]]; then
		case "$arg" in
			run)
				continue
				;;
			-DTAU_BUILD_JOBS=*)
				if [[ ${arg#-DTAU_BUILD_JOBS=} =~ ^[1-9][0-9]*$ ]]; then
					jobs_cached="-DTAU_BUILD_JOBS:STRING=${arg#-DTAU_BUILD_JOBS=}"
					preset_args+=("$arg")
				fi
				continue
				;;
		esac
	fi
	preset_args+=("$arg")
done
preset_entry "$jobs_cached" ${preset_args[@]+"${preset_args[@]}"} || exit $?

case "$run_mode" in
	tests)
		echo "Running tests (${test_jobs} jobs)"
		ctest --preset "${PRESET}" -j "${test_jobs}" --output-on-failure
		status=$?
		if [[ $status -ne 0 ]]; then
			echo "Running tests failed"
			exit $status
		fi
		echo "All tests passed"
		;;
	program)
		build_dir="$(tau_preset_value "$preset_info" binary_dir)"
		program_args=(${DEV_PROGRAM[@]+"${DEV_PROGRAM[@]}"})
		if [[ ${program_args[0]:-} == -- ]]; then
			program_args=("${program_args[@]:1}")
		fi
		echo "Running ${build_dir}/tau"
		"./${build_dir}/tau" ${program_args[@]+"${program_args[@]}"}
		exit $?
		;;
esac
