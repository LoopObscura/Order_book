cmake_minimum_required(VERSION 3.16)
project(OrderBookEngine VERSION 1.0.0 LANGUAGES CXX)

# ---- C++ Standard ----
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---- Build type default ----
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# ---- Compiler flags ----
set(COMMON_FLAGS "-Wall -Wextra -Wpedantic -Wshadow -Wno-unused-parameter")
set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} ${COMMON_FLAGS} -O3 -march=native")
set(CMAKE_CXX_FLAGS_DEBUG   "${CMAKE_CXX_FLAGS_DEBUG}   ${COMMON_FLAGS} -g -fsanitize=address,undefined")

# ---- Source files ----
set(ENGINE_SOURCES
    src/OrderBook.cpp
    src/MatchingEngine.cpp
    src/MarketSimulator.cpp
    src/StatsTracker.cpp
    src/Logger.cpp
)

set(ENGINE_HEADERS
    include/Order.h
    include/Trade.h
    include/OrderBook.h
    include/MatchingEngine.h
    include/MarketSimulator.h
    include/StatsTracker.h
    include/Logger.h
)

# ---- Engine static library ----
add_library(engine_lib STATIC ${ENGINE_SOURCES} ${ENGINE_HEADERS})
target_include_directories(engine_lib PUBLIC include)

# Link pthreads (required for std::thread on Linux/macOS)
find_package(Threads REQUIRED)
target_link_libraries(engine_lib PUBLIC Threads::Threads)

# ---- Main simulation executable ----
add_executable(orderbook_sim src/main.cpp)
target_link_libraries(orderbook_sim PRIVATE engine_lib)

# ---- Tests (optional: requires Catch2) ----
option(BUILD_TESTS "Build unit tests (requires Catch2)" OFF)

if(BUILD_TESTS)
    # Attempt to find Catch2 via package manager or FetchContent
    find_package(Catch2 3 QUIET)

    if(NOT Catch2_FOUND)
        include(FetchContent)
        FetchContent_Declare(
            Catch2
            GIT_REPOSITORY https://github.com/catchorg/Catch2.git
            GIT_TAG        v3.5.2
        )
        FetchContent_MakeAvailable(Catch2)
    endif()

    add_executable(run_tests tests/tests.cpp)
    target_link_libraries(run_tests PRIVATE engine_lib Catch2::Catch2WithMain)
    target_include_directories(run_tests PRIVATE include)

    enable_testing()
    add_test(NAME unit_tests COMMAND run_tests)
endif()

# ---- Install targets ----
install(TARGETS orderbook_sim DESTINATION bin)
install(TARGETS engine_lib    DESTINATION lib)
install(FILES ${ENGINE_HEADERS} DESTINATION include/orderbook)

message(STATUS "Build type   : ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ standard : ${CMAKE_CXX_STANDARD}")
message(STATUS "Tests        : ${BUILD_TESTS}")
