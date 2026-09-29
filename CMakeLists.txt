cmake_minimum_required(VERSION 3.20)
project(SentinelDNS VERSION 0.1.0 LANGUAGES CXX)

option(SENTINELDNS_BUILD_TESTS "Build core test suites" ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Must be enabled at the top level as well as in core/, otherwise ctest finds no
# CTestTestfile.cmake at the build root and reports zero tests while exiting 0.
if(SENTINELDNS_BUILD_TESTS)
  enable_testing()
endif()

add_subdirectory(core)
