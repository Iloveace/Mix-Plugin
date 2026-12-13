if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libebur128/CMakeLists.txt")
    message(FATAL_ERROR "libebur128 is missing. Run: git submodule update --init --recursive")
endif()

function(juice_add_libebur128)
    # Scope upstream's generic build options to this dependency. v1.2.6 uses
    # an older CMake minimum; the policy floor also allows CMake 4 to build it.
    set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    set(BUILD_SHARED_LIBS OFF)
    set(ENABLE_TESTS OFF)
    set(ENABLE_FUZZER OFF)
    add_subdirectory(libebur128)
endfunction()

juice_add_libebur128()
set_target_properties(ebur128 PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(ebur128 INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/libebur128/ebur128")
add_library(ebur128::ebur128 ALIAS ebur128)
