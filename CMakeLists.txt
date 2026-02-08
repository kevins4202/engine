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

# Core + protocol tests (no networking dependency)
add_executable(tests
    test/test_types.cpp
    test/test_price_level.cpp
    test/test_order_book.cpp
    test/test_matching.cpp
    test/test_protocol.cpp
    test/test_request_queue.cpp
)
target_link_libraries(tests PRIVATE engine_core GTest::gtest_main)
set_project_warnings(tests)
enable_sanitizers(tests)

include(GoogleTest)
gtest_discover_tests(tests)
