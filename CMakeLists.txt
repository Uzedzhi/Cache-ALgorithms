cmake_minimum_required(VERSION 3.14)    # минимальная необходимая версия (нужна для gtest_discover_tests)
project("cache_sim")                    # название проекта

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

SET(SRCS                                # файлы для компиляции
    src/CacheTypes.cpp
    src/InputReader.cpp)

add_library(lclib STATIC ${SRCS})
target_include_directories(lclib PUBLIC "include")

add_executable(cache_sim src/Main.cpp)
add_executable(research src/Research.cpp)

target_link_libraries(cache_sim lclib)
target_link_libraries(research lclib)


enable_testing()
find_package(GTest REQUIRED)
include(GoogleTest)

add_executable(maintest src/Gtest.cpp)
target_link_libraries(maintest lclib GTest::gtest_main)
gtest_discover_tests(maintest)
