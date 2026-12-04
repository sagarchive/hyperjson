cmake_minimum_required(VERSION 3.20)
project(hyperjson VERSION 1.0.0 DESCRIPTION "SIMD JSON for C++20" LANGUAGES CXX C)

option(HYPERJSON_BUILD_TESTS "Build the test suites (needs third_party/yyjson.c: make fetch-real)" OFF)
option(HYPERJSON_BUILD_C_LIBRARY "Build the C interface as a shared library" OFF)
set(HYPERJSON_MARCH "" CACHE STRING
    "Instruction set flags added to targets built here, e.g. -march=native or -mavx2 -mpclmul. The headers pick the SIMD kernels at compile time from the flags the compiler receives; a consumer of the installed headers passes its own.")

# Header-only: consumers link hyperjson::hyperjson.
add_library(hyperjson INTERFACE)
add_library(hyperjson::hyperjson ALIAS hyperjson)
target_compile_features(hyperjson INTERFACE cxx_std_20)
target_include_directories(hyperjson INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

include(GNUInstallDirs)
set(HYPERJSON_HEADERS hyperjson.hpp hyperjson_parallel.hpp hyperjson_write.hpp hyperjson_dom.hpp hyperjson_mut.hpp
    hyperjson_edit.hpp hyperjson_stream.hpp hyperjson_serde.hpp hyperjson_c.h)

if(HYPERJSON_BUILD_C_LIBRARY)
  add_library(hyperjson_c SHARED hyperjson_c.cpp)
  target_compile_definitions(hyperjson_c PRIVATE HJ_BUILDING)
  target_link_libraries(hyperjson_c PRIVATE hyperjson)
  set_target_properties(hyperjson_c PROPERTIES OUTPUT_NAME hyperjson CXX_VISIBILITY_PRESET hidden)
  if(HYPERJSON_MARCH)
    separate_arguments(_m UNIX_COMMAND "${HYPERJSON_MARCH}")
    target_compile_options(hyperjson_c PRIVATE ${_m})
  endif()
  install(TARGETS hyperjson_c)
endif()

if(HYPERJSON_BUILD_TESTS)
  enable_testing()
  add_library(yyjson_ref STATIC third_party/yyjson.c)
  target_include_directories(yyjson_ref PUBLIC third_party)
  set(_data ${CMAKE_CURRENT_SOURCE_DIR}/data)
  set(_suites tests_hyperjson tests_write tests_dom tests_mut tests_edit tests_stream tests_serde)
  set(ARGS_tests_dom ${_data})
  set(ARGS_tests_mut ${_data} ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jsonpatch)
  set(ARGS_tests_stream ${_data} ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jsontestsuite)
  foreach(t ${_suites})
    add_executable(${t} ${t}.cpp)
    target_link_libraries(${t} PRIVATE hyperjson yyjson_ref)
    if(HYPERJSON_MARCH)
      separate_arguments(_m UNIX_COMMAND "${HYPERJSON_MARCH}")
      target_compile_options(${t} PRIVATE ${_m})
    endif()
    if(MSVC)
      # /Zc:preprocessor: the traditional preprocessor misreads raw strings inside macro arguments
      target_compile_options(${t} PRIVATE /W4 /utf-8 /Zc:__cplusplus $<$<NOT:$<CXX_COMPILER_ID:Clang>>:/Zc:preprocessor>)
    else()
      target_compile_options(${t} PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME ${t} COMMAND ${t} ${ARGS_${t}})
  endforeach()
  add_executable(tests_c tests_c.c hyperjson_c.cpp)
  target_link_libraries(tests_c PRIVATE hyperjson)
  target_compile_definitions(tests_c PRIVATE HJ_STATIC)
  set_target_properties(tests_c PROPERTIES LINKER_LANGUAGE CXX)
  add_test(NAME tests_c COMMAND tests_c)
endif()

# Install and export, so find_package(hyperjson) works.
install(FILES ${HYPERJSON_HEADERS} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(TARGETS hyperjson EXPORT hyperjsonTargets)
install(EXPORT hyperjsonTargets NAMESPACE hyperjson:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/hyperjson)
include(CMakePackageConfigHelpers)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/hyperjson-config-version.cmake
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion ARCH_INDEPENDENT)
configure_package_config_file(cmake/hyperjson-config.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/hyperjson-config.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/hyperjson)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/hyperjson-config.cmake ${CMAKE_CURRENT_BINARY_DIR}/hyperjson-config-version.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/hyperjson)
configure_file(hyperjson.pc.in ${CMAKE_CURRENT_BINARY_DIR}/hyperjson.pc @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/hyperjson.pc DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
