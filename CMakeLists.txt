cmake_minimum_required(VERSION 3.24)
project(cpp_hash_append LANGUAGES CXX)

add_library(cpp_hash_append INTERFACE)
add_library(cpp_hash_append::cpp_hash_append ALIAS cpp_hash_append)
target_include_directories(cpp_hash_append INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_compile_features(cpp_hash_append INTERFACE cxx_std_23)

option(CPP_HASH_APPEND_BUILD_TESTS "Build unit tests" ${PROJECT_IS_TOP_LEVEL})
option(CPP_HASH_APPEND_BUILD_EXAMPLES "Build usage examples" ${PROJECT_IS_TOP_LEVEL})

if(CPP_HASH_APPEND_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(CPP_HASH_APPEND_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
