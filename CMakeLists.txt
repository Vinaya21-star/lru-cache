cmake_minimum_required(VERSION 3.20)
project(lru_cache CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -Wpedantic)

option(ASAN "Address and undefined behaviour checks" OFF)
option(TSAN "Data race checks" OFF)
if(ASAN)
  add_compile_options(-fsanitize=address,undefined -g)
  add_link_options(-fsanitize=address,undefined)
endif()
if(TSAN)
  add_compile_options(-fsanitize=thread -g)
  add_link_options(-fsanitize=thread)
endif()

include(FetchContent)
FetchContent_Declare(googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.14.0)
FetchContent_MakeAvailable(googletest)

enable_testing()
find_package(Threads REQUIRED)
add_executable(tests
  tests/lru_cache_test.cpp
  tests/random_operations_test.cpp
  tests/thread_safe_lru_cache_test.cpp)
target_include_directories(tests PRIVATE include)
target_link_libraries(tests PRIVATE GTest::gtest_main Threads::Threads)
include(GoogleTest)
gtest_discover_tests(tests)

add_executable(benchmark bench/benchmark.cpp)
target_include_directories(benchmark PRIVATE include)
target_link_libraries(benchmark PRIVATE Threads::Threads)
