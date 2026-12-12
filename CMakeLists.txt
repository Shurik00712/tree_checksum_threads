cmake_minimum_required(VERSION 3.16)
project(tree_checksum LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

option(ENABLE_TSAN "Enable ThreadSanitizer" OFF)
option(ENABLE_ASAN "Enable AddressSanitizer" OFF)
option(BUILD_TESTING "Build tests" ON)

if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
    if(ENABLE_ASAN)
        add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address)
    endif()
    if(ENABLE_TSAN)
        add_compile_options(-fsanitize=thread)
        add_link_options(-fsanitize=thread)
    endif()
endif()

add_library(checksum_core src/Sha256.cpp src/ConsumerGroup.cpp)
target_include_directories(checksum_core PUBLIC include)
target_link_libraries(checksum_core PUBLIC Threads::Threads)

add_executable(tree_checksum src/tree_checksum.cpp)
target_link_libraries(tree_checksum PRIVATE checksum_core)

add_executable(producer_consumer_demo src/producer_consumer_demo.cpp)
target_link_libraries(producer_consumer_demo PRIVATE checksum_core)

if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()
