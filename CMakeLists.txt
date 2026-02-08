cmake_minimum_required(VERSION 3.20)
project(order_matching_engine VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Include custom cmake modules
list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(Sanitizers)

# Enable testing
enable_testing()

# Fetch GoogleTest
include(FetchContent)
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.14.0
)
FetchContent_MakeAvailable(googletest)

# Fetch Google Benchmark
FetchContent_Declare(
    googlebenchmark
    GIT_REPOSITORY https://github.com/google/benchmark.git
    GIT_TAG v1.8.3
)
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googlebenchmark)

# Fetch standalone ASIO (no Boost)
FetchContent_Declare(
    asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG asio-1-30-2
)
FetchContent_MakeAvailable(asio)

# Core library (header-only)
add_library(engine_core INTERFACE)
target_include_directories(engine_core INTERFACE ${CMAKE_SOURCE_DIR}/src)
target_compile_features(engine_core INTERFACE cxx_std_20)

# ASIO library target (header-only)
add_library(asio_lib INTERFACE)
target_include_directories(asio_lib INTERFACE ${asio_SOURCE_DIR}/asio/include)
target_compile_definitions(asio_lib INTERFACE ASIO_STANDALONE ASIO_NO_DEPRECATED)

# Tests
add_executable(tests
    test/test_types.cpp
    test/test_price_level.cpp
    test/test_order_book.cpp
    test/test_matching.cpp
    test/test_protocol.cpp
    test/test_request_queue.cpp
    test/test_integration.cpp
)
target_link_libraries(tests PRIVATE engine_core GTest::gtest_main)
set_project_warnings(tests)
enable_sanitizers(tests)

include(GoogleTest)
gtest_discover_tests(tests)

# Exchange server
add_executable(exchange src/main.cpp)
target_link_libraries(exchange PRIVATE engine_core asio_lib)

# CLI client
add_executable(client tools/client/client.cpp)
target_link_libraries(client PRIVATE engine_core asio_lib)

# Load generator
add_executable(load_generator tools/load_generator/load_generator.cpp)
target_link_libraries(load_generator PRIVATE engine_core asio_lib)

# Benchmarks (built in Release mode for accurate measurements)
add_executable(bench_orderbook bench/bench_orderbook.cpp)
target_link_libraries(bench_orderbook PRIVATE engine_core benchmark::benchmark)

add_executable(bench_matching bench/bench_matching.cpp)
target_link_libraries(bench_matching PRIVATE engine_core benchmark::benchmark)
