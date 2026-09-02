cmake_minimum_required(VERSION 3.20)

project(
    cpp-practice
    VERSION 0.0.1
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_library(practice_library INTERFACE)
target_include_directories(
    practice_library
    INTERFACE 
    ${PROJECT_SOURCE_DIR}/include
)
target_compile_features(
    practice_library
    INTERFACE
    cxx_std_23
)

enable_testing()
add_subdirectory(test)

