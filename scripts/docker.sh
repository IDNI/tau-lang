#!/bin/bash

CMD="${1:-help}"
PROGRESS="auto" # "auto" or "plain"

build() {
        local git_args=()
        if git rev-parse --is-inside-work-tree > /dev/null 2>&1; then
                git_args=(
                        --build-arg "TAU_GIT_DESCRIBED=$(git describe --tags --always)"
                        --build-arg "TAU_GIT_BRANCH=$(git rev-parse --abbrev-ref HEAD)"
                        --build-arg "TAU_GIT_COMMIT_HASH=$(git log -1 --format=%h)"
                )
        fi
        if git -C external/parser rev-parse --is-inside-work-tree > /dev/null 2>&1; then
                git_args+=(
                        --build-arg "TAU_PARSER_GIT_DESCRIBED=$(git -C external/parser describe --tags --always)"
                        --build-arg "TAU_PARSER_GIT_BRANCH=$(git -C external/parser rev-parse --abbrev-ref HEAD)"
                        --build-arg "TAU_PARSER_GIT_COMMIT_HASH=$(git -C external/parser log -1 --format=%h)"
                        --build-arg "TAU_PARSER_COMMIT=$(git -C external/parser rev-parse HEAD)"
                )
        fi
        echo "Building: '${@}'"
        docker buildx build --progress="${PROGRESS}" ${git_args[@]+"${git_args[@]}"} "$@" .
}

run() {
        echo "Running docker run --rm -it ${@}"
        docker run --rm -it "$@"
}

# Sets testnet_args: the commit of the tau-testnet ref goes into the layer
# key, so a move of main reruns the suite. A failed lookup keeps the default.
testnet_ref_args() {
        testnet_args=()
        local testnet_ref="${TAU_TESTNET_REF:-origin/main}"
        local testnet_hash
        if [[ $testnet_ref =~ ^[0-9a-f]{40}$ ]]; then
                testnet_hash="$testnet_ref"
        else
                testnet_hash="$(git ls-remote "${TAU_TESTNET_REPO:-https://github.com/IDNI/tau-testnet}" \
                        "refs/heads/${testnet_ref#origin/}" 2>/dev/null | cut -f1)"
        fi
        if [ -n "$testnet_hash" ]; then
                echo "tau-testnet ${testnet_ref}: ${testnet_hash}"
                testnet_args=(--build-arg "TAU_TESTNET_REF=${testnet_hash}")
        else
                echo "tau-testnet ${testnet_ref}: lookup failed, the image takes origin/main"
        fi
}

extract-packages() {
        echo "Extracting packages: ${@}"
        local IMAGE=$1
        CID=$(docker create $IMAGE)
        # Copy the contents: a missing ~/.tau would otherwise become the folder.
        mkdir -p ~/.tau/packages
        docker cp $CID:/root/.tau/packages/. ~/.tau/packages
        docker rm $CID
}

# Prints the actions: each is a case below, described by the "#:" line above
# its label.
usage() {
        echo "Usage: ./dev docker <ACTION> <DOCKER OPTIONS>"
        echo "Available actions:"
        awk '
                /^[ \t]*#: / { doc = $0; sub(/^[ \t]*#: /, "", doc); next }
                /^[ \t]*"[a-z0-9-]+"\)/ {
                        if (doc != "") {
                                name = $0
                                sub(/^[ \t]*"/, "", name)
                                sub(/"\).*$/, "", name)
                                printf "  %-26s - %s\n", name, doc
                        }
                        doc = ""
                        next
                }
                !/^[ \t]*#/ { doc = "" }
        ' "${BASH_SOURCE[0]}"
}

case "${CMD}" in
        "help")
                usage
                ;;
        #: default build
        "build")
                build "${@:2}"
                ;;
        #: run a container
        "run")
                run "${@:2}"
                ;;
        #: run bash in a container
        "bash")
                run --entrypoint "/bin/bash" "${@:2}"
                ;;
        #: build the deb runner image without the tests, and run it
        "tau")
                build --target runner --build-arg TESTS="no" -t tau "${@:2}" && \
                run -t tau
                ;;
        #: build the deb runner image, tests included, and run it
        "tau-runner")
                build --target runner -t tau:runner "${@:2}" && \
                run -t tau:runner
                ;;
        #: build the rpm runner image, tests included, and run it
        "tau-rpm-runner")
                build --target rpm-runner -t tau:rpm-runner "${@:2}" && \
                run -t tau:rpm-runner
                ;;
        #: build base image
        "base")
                build --target base -t tau:base "${@:2}"
                ;;
        #: build deps image
        "deps")
                build --target deps -t tau:deps "${@:2}"
                ;;
        #: resolve every Linux store package once
        "linux-resolve")
                build --target linux-resolve -t tau:linux-resolve "${@:2}"
                ;;
        #: build build image with debug tests
        "build-debug")
                build --target build --build-arg BUILD_PRESET="debug" -t tau:debug "${@:2}"
                ;;
        #: build build image with release tests
        "build-release")
                build --target build --build-arg BUILD_PRESET="release" -t tau:build "${@:2}"
                ;;
        #: build build-resolve image, release, configure only
        "build-release-resolve")
                build --target build-resolve --build-arg BUILD_PRESET="release" -t tau:build-resolve "${@:2}"
                ;;
        #: run the release tests measured, results into TAU_TEST_RESULTS_DIR (default build/test-results)
        # The exported ctest-status is the verdict: the layer never fails.
        "build-release-measured")
                results="${TAU_TEST_RESULTS_DIR:-build/test-results}"
                build --target test-results --build-arg BUILD_PRESET="release" \
                        --build-arg TAU_TEST_MEASURE=ON \
                        --output "type=local,dest=${results}" "${@:2}" || exit $?
                status="$(cat "${results}/ctest-status")"
                echo "ctest exit status: ${status} (results in ${results})"
                exit "${status}"
                ;;
        #: build the tau wheel into TAU_WHEEL_DIR (default build/tau-wheel)
        "tau-wheel")
                build --target tau-wheel \
                        --output "type=local,dest=${TAU_WHEEL_DIR:-build/tau-wheel}" "${@:2}"
                ;;
        #: run the tau-testnet suite on the wheel in TAU_WHEEL_DIR
        "test-with-testnet")
                testnet_ref_args
                build --target testnet \
                        --build-context "tau-wheel-dir=${TAU_WHEEL_DIR:-build/tau-wheel}" \
                        ${testnet_args[@]+"${testnet_args[@]}"} \
                        -t tau:testnet "${@:2}"
                ;;
        #: the same, measured, results into TAU_TESTNET_RESULTS_DIR (default build/testnet-results)
        # The exported status is the verdict: the layer never fails.
        "test-with-testnet-measured")
                testnet_ref_args
                results="${TAU_TESTNET_RESULTS_DIR:-build/testnet-results}"
                build --target testnet-results \
                        --build-context "tau-wheel-dir=${TAU_WHEEL_DIR:-build/tau-wheel}" \
                        ${testnet_args[@]+"${testnet_args[@]}"} \
                        --build-arg TAU_TESTNET_MEASURE=ON \
                        --output "type=local,dest=${results}" "${@:2}" || exit $?
                status="$(cat "${results}/status")"
                echo "pytest exit status: ${status} (results in ${results})"
                exit "${status}"
                ;;
        #: build and run the tests with the address sanitizer
        "asan")
                build --target asan -t tau:asan "${@:2}"
                ;;
        #: build and run the devel suite, with asserts live
        "linux-devel")
                build --target linux-devel -t tau:linux-devel "${@:2}"
                ;;
        #: build a pack with the out-of-tree BA of tests/external_ba and run its suites
        "linux-external-ba")
                build --target linux-external-ba -t tau:linux-external-ba "${@:2}"
                ;;
        #: resolve the gcc Linux store packages, configure only
        "linux-gcc-resolve")
                build --target linux-gcc-resolve -t tau:linux-gcc-resolve "${@:2}"
                ;;
        #: build the library with gcc
        "linux-gcc")
                build --target linux-gcc -t tau:linux-gcc "${@:2}"
                ;;
        #: build packages image
        "packages")
                build --target packages -t tau:packages "${@:2}" && \
                extract-packages tau:packages
                ;;
        #: build nightly packages image
        "nightly")
                build --target packages --build-arg NIGHTLY="yes" -t tau:packages "${@:2}" && \
                extract-packages tau:packages
                ;;
        #: build w64-deps image
        "w64-deps")
                build --target w64-deps -t tau:w64-deps "${@:2}"
                ;;
        #: build w64-build image, and (TESTS=yes) run the REPL suite under wine
        "w64-build")
                build --target w64-build -t tau:w64-build "${@:2}"
                ;;
        #: build w64-build-resolve image, configure only
        "w64-build-resolve")
                build --target w64-build-resolve -t tau:w64-build-resolve "${@:2}"
                ;;
        #: release packages (Windows)
        "w64-packages")
                build --target w64-packages -t tau:w64-packages "${@:2}" && \
                extract-packages tau:w64-packages
                ;;
        #: nightly release packages (Windows)
        "w64-nightly")
                build --target w64-packages --build-arg NIGHTLY="yes" -t tau:w64-packages "${@:2}" && \
                extract-packages tau:w64-packages
                ;;
        #: build wasm-deps image
        "wasm-deps")
                build --target wasm-deps -t tau:wasm-deps "${@:2}"
                ;;
        #: build wasm-node image, and (TESTS=yes) run the node suite
        "wasm-node")
                build --target wasm-node -t tau:wasm-node "${@:2}"
                ;;
        #: build wasm-node-resolve image, configure only
        "wasm-node-resolve")
                build --target wasm-node-resolve -t tau:wasm-node-resolve "${@:2}"
                ;;
        #: build wasm-browser-deps image (Chrome, npm packages)
        "wasm-browser-deps")
                build --target wasm-browser-deps -t tau:wasm-browser-deps "${@:2}"
                ;;
        #: build wasm-browser image, and (TESTS=yes) run the browser suite
        "wasm-browser")
                build --target wasm-browser -t tau:wasm-browser "${@:2}"
                ;;
        #: build the wasm SDK package (--build-arg SDK_FORMAT=deb|rpm) into TAU_PACKAGES_DIR (default build/wasm-sdk-packages)
        "wasm-sdk-packages")
                build --target wasm-sdk-packages \
                        --output "type=local,dest=${TAU_PACKAGES_DIR:-build/wasm-sdk-packages}" "${@:2}"
                ;;
        #: build the wasm npm package into TAU_NPM_DIR (default build/wasm-npm)
        "wasm-npm")
                build --target wasm-npm \
                        --output "type=local,dest=${TAU_NPM_DIR:-build/wasm-npm}" "${@:2}"
                ;;
        *)
                echo "Unknown docker action: ${CMD}"
                exit 1
                ;;
esac
