#!/bin/bash
# The flags of tau that print information or change how it prints: --help,
# --version, --license, -b, --print-types, -I and -x; a specification read
# from standard input with -; and tau codegen, which writes the C++ project
# of a specification and builds nothing.
#
# Run from the demos folder with a Release build:  ./demo_8.4-command_line_flags.sh
# Set TAU to use another binary.

TAU="${TAU:-$(pwd)/../build/release/tau}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# --help (-h) lists every global option with its default, and the commands.
# Here only the lines of the flags this demo shows:
"$TAU" --help | grep -E -e '--(help|version|license|benchmarks|print-types|indenting|experimental)[[:space:]]'

# tau <command> -h lists the options of a command:
"$TAU" codegen -h

# --version (-v) prints the version, the commit tau was built from and the
# algebras of its pack, as the REPL command version does:
"$TAU" --version

# --license (-l) prints the license. Its title:
"$TAU" --license | grep -m 1 -E '[^[:space:]]'

# -b (--benchmarks), on by default, prints the time each part of a command
# took before its answer. -b false prints the answer alone:
"$TAU" --color false -e "n x:sbf & y = 0" </dev/null
"$TAU" --color false -b false -e "n x:sbf & y = 0" </dev/null

# --print-types prints the type of every variable and constant that is not
# tau, so that the printed text reads back with the types it has. The same
# formula as above:
"$TAU" --color false -b false --print-types -e "n x:sbf & y = 0" </dev/null

# -I (--indenting) prints a formula over several lines, indented by its
# structure:
"$TAU" --color false -b false -I -e "n (o1[t] = 0 || o2[t] = 1) && (o3[t] = 0 || i1[t] = 1)" </dev/null

# -x (--experimental) prints the experimental-features warning at the start.
# No feature depends on it at present:
"$TAU" --color false -b false -x -e "n x & y" </dev/null

# A specification file named - is read from standard input. This one
# complements a file of three bits into the console, and its run ends at
# step 3, where the file has no row left:
printf '1\n0\n1\n' > "$work/bits.in"
printf 'i1:bv[1] := in file("%s").\no1:bv[1] := out console.\nalways o1[t]:bv[1] = i1[t]:bv[1]'"'"'.\n' "$work/bits.in" \
	| "$TAU" --color false - 2>&1 | grep -E 'Execution step|:='

# tau codegen is another name for tau gen. It writes the C++ project of each
# spec file it is given, into <spec>.build, and builds nothing: tau compile
# builds it (demo_8.1). With two spec files it writes two projects:
cd "$work" || exit 1
echo 'G(o1[t]:bv[1] = i1[t]:bv[1]).' > mirror.tau
echo 'G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1]).' > delay.tau
"$TAU" codegen mirror.tau delay.tau | grep -E '^(tau codegen|generated):'

# A project holds main.cpp, the program that runs the spec, a CMakeLists.txt
# that finds the tau SDK, a preset per platform in CMakePresets.json, the
# platforms.json it includes, the toolchain files of cmake/toolchains that
# platforms.json names, and the .tau-artifact marker:
ls -A mirror.tau.build

# A spec read from standard input (-) goes to a.build. main.cpp embeds the
# text of the spec:
printf 'G(o1[t]:bv[1] = 1).\n' | "$TAU" codegen - | grep -E '^generated:'
grep -m 1 -A 1 'spec_src()' a.build/main.cpp

# -o (--output-dir) names the output directory, for one spec file only:
"$TAU" codegen -o delay_project delay.tau | grep -E '^generated:'
ls -A delay_project
