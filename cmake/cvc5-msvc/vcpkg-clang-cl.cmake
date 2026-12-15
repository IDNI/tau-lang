# The chainloaded toolchain of the vcpkg triplets in triplets/: GMP builds
# with the clang-cl of the Visual Studio install, the compiler of cvc5 and of
# tau, since gmpxx is C++. vcpkg loads the developer environment of the
# triplet first, so VCINSTALLDIR names that install.
if(VCPKG_TARGET_ARCHITECTURE STREQUAL "arm64")
	set(_tau_llvm_arch ARM64)
else()
	set(_tau_llvm_arch x64)
endif()
file(TO_CMAKE_PATH "$ENV{VCINSTALLDIR}" _tau_vc_dir)
set(CMAKE_C_COMPILER "${_tau_vc_dir}/Tools/Llvm/${_tau_llvm_arch}/bin/clang-cl.exe")
set(CMAKE_CXX_COMPILER "${CMAKE_C_COMPILER}")
# The flags and runtime of vcpkg's own Windows toolchain, which a chainloaded
# toolchain replaces.
if(DEFINED Z_VCPKG_ROOT_DIR)
	include("${Z_VCPKG_ROOT_DIR}/scripts/toolchains/windows.cmake")
endif()
