cmake_minimum_required(VERSION 3.20)
project(SentinelDNS VERSION 0.1.0 LANGUAGES CXX)

option(SENTINELDNS_BUILD_TESTS "Build scaffold tests" ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(core)
