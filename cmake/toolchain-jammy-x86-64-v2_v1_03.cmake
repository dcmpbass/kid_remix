# v1.03 — Refresh public release comments.
# v1.02 — Resolve default host compilers to absolute paths.
# v1.01 (12-05): drop compile-time -stdlib=libc++ (unused with -nostdinc++ + explicit libc++ include; broke -Werror PCH); -stdlib=libc++ moved to the linker flags.
# v1.00 — Clang 21/LLD 20.1.8 with Jammy headers, libraries and x86-64-v2.
set(CMAKE_SYSTEM_PROCESSOR x86_64)
if(NOT IS_ABSOLUTE "${CMAKE_C_COMPILER}")
    unset(CMAKE_C_COMPILER CACHE)
    unset(CMAKE_C_COMPILER)
    find_program(CMAKE_C_COMPILER NAMES clang-21 REQUIRED NO_CMAKE_FIND_ROOT_PATH)
endif()
if(NOT IS_ABSOLUTE "${CMAKE_CXX_COMPILER}")
    unset(CMAKE_CXX_COMPILER CACHE)
    unset(CMAKE_CXX_COMPILER)
    find_program(CMAKE_CXX_COMPILER NAMES clang++-21 REQUIRED NO_CMAKE_FIND_ROOT_PATH)
endif()
set(CMAKE_C_COMPILER_TARGET x86_64-linux-gnu)
set(CMAKE_CXX_COMPILER_TARGET x86_64-linux-gnu)

set(JAMMY_SYSROOT "$ENV{JAMMY_SYSROOT}" CACHE PATH "Assembled Jammy sysroot")
set(JAMMY_LIBCXX_PREFIX "$ENV{JAMMY_LIBCXX_PREFIX}" CACHE PATH "LLVM 21 C++ runtimes built against Jammy")
set(JAMMY_SDK_PREFIX "$ENV{JAMMY_SDK_PREFIX}" CACHE PATH "Installed Jammy SDK for title builds")
set(REXGLUE_LLD "$ENV{REXGLUE_LLD}" CACHE FILEPATH "LLD 20.1.8 wrapper")
if(NOT IS_ABSOLUTE "${JAMMY_SYSROOT}" OR NOT EXISTS "${JAMMY_SYSROOT}/usr/include/stdio.h"
   OR NOT EXISTS "${JAMMY_SYSROOT}/usr/lib/gcc/x86_64-linux-gnu/12/crtbegin.o")
    message(FATAL_ERROR "Set JAMMY_SYSROOT to the assembled Jammy sysroot")
endif()
if(NOT IS_ABSOLUTE "${REXGLUE_LLD}" OR NOT EXISTS "${REXGLUE_LLD}")
    message(FATAL_ERROR "Set REXGLUE_LLD to the absolute LLD 20.1.8 wrapper path")
endif()
execute_process(COMMAND "${REXGLUE_LLD}" --version RESULT_VARIABLE lld_status
                OUTPUT_VARIABLE lld_version OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT lld_status EQUAL 0 OR NOT lld_version MATCHES "^LLD 20\\.1\\.8([^0-9.]|$)")
    message(FATAL_ERROR "LLD 20.1.8 is required")
endif()

list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES
     JAMMY_SYSROOT JAMMY_LIBCXX_PREFIX JAMMY_SDK_PREFIX REXGLUE_LLD)
set(CMAKE_SYSROOT "${JAMMY_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH "${JAMMY_SYSROOT}")
if(JAMMY_SDK_PREFIX)
    list(APPEND CMAKE_FIND_ROOT_PATH "${JAMMY_SDK_PREFIX}")
endif()
if(JAMMY_LIBCXX_PREFIX)
    list(APPEND CMAKE_FIND_ROOT_PATH "${JAMMY_LIBCXX_PREFIX}")
endif()
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_FIND_USE_PACKAGE_REGISTRY OFF)
set(CMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY OFF)

set(PKG_CONFIG_USE_CMAKE_PREFIX_PATH FALSE)
set(ENV{PKG_CONFIG_PATH} "")
set(ENV{PKG_CONFIG_LIBDIR}
    "${JAMMY_SYSROOT}/usr/lib/x86_64-linux-gnu/pkgconfig:${JAMMY_SYSROOT}/usr/lib/pkgconfig:${JAMMY_SYSROOT}/usr/share/pkgconfig")
set(ENV{PKG_CONFIG_SYSROOT_DIR} "${JAMMY_SYSROOT}")

set(jammy_flags "-march=x86-64-v2 --gcc-install-dir=\"${JAMMY_SYSROOT}/usr/lib/gcc/x86_64-linux-gnu/12\"")
set(jammy_link "--ld-path=\"${REXGLUE_LLD}\" -Wl,-rpath-link,\"${JAMMY_SYSROOT}/usr/lib/x86_64-linux-gnu\" -Wl,-rpath-link,\"${JAMMY_SYSROOT}/lib/x86_64-linux-gnu\"")
# The release bootstrap adds prefix maps through CFLAGS and CXXFLAGS.
string(APPEND CMAKE_C_FLAGS_INIT " ${jammy_flags}")
string(APPEND CMAKE_CXX_FLAGS_INIT " ${jammy_flags}")
foreach(kind EXE SHARED MODULE)
    string(APPEND CMAKE_${kind}_LINKER_FLAGS_INIT " ${jammy_link}")
endforeach()
if(JAMMY_LIBCXX_PREFIX)
    if(NOT IS_ABSOLUTE "${JAMMY_LIBCXX_PREFIX}"
       OR NOT EXISTS "${JAMMY_LIBCXX_PREFIX}/include/c++/v1/format"
       OR NOT EXISTS "${JAMMY_LIBCXX_PREFIX}/lib/libc++.so")
        message(FATAL_ERROR "JAMMY_LIBCXX_PREFIX requires libc++ 21 headers and shared libraries")
    endif()
    string(APPEND CMAKE_CXX_FLAGS_INIT
           " -nostdinc++ -isystem \"${JAMMY_LIBCXX_PREFIX}/include/c++/v1\"")
    foreach(kind EXE SHARED MODULE)
        string(APPEND CMAKE_${kind}_LINKER_FLAGS_INIT
               " -stdlib=libc++ -L\"${JAMMY_LIBCXX_PREFIX}/lib\" -Wl,-rpath-link,\"${JAMMY_LIBCXX_PREFIX}/lib\"")
    endforeach()
endif()
