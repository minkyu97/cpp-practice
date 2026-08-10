include(FetchContent)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.17.0
)

set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

function(add_container_test test_name test_source)
    set(target_name "containers_${test_name}_tests")

    add_executable(
        ${target_name}
        ${test_source}
    )

    target_link_libraries(
        ${target_name}
        PRIVATE
        containers
        GTest::gtest_main
    )

    gtest_discover_tests(
        ${target_name}
        TEST_PREFIX "containers."
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    )
endfunction()

add_container_test(vector         containers/VectorTest.cpp)
add_container_test(lfu_cache      containers/LFUCacheTest.cpp)
add_container_test(unique_pointer containers/UniquePointerTest.cpp)
add_container_test(shared_pointer containers/SharedPointerTest.cpp)
