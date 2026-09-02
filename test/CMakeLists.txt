include(FetchContent)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.17.0
)

set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

function(add_test test_category test_name test_source)
    set(target_name "${test_category}_${test_name}_tests")

    add_executable(
        ${target_name}
        "${test_category}/${test_source}"
    )

    target_link_libraries(
        ${target_name}
        PRIVATE
        practice_library
        GTest::gtest_main
    )

    gtest_discover_tests(
        ${target_name}
        TEST_PREFIX "${test_category}."
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    )
endfunction()

add_test(containers vector         VectorTest.cpp)
add_test(containers lfu_cache      LFUCacheTest.cpp)
add_test(containers unique_pointer UniquePointerTest.cpp)
add_test(containers shared_pointer SharedPointerTest.cpp)
add_test(containers expected       ExpectedTest.cpp)
add_test(idioms     shape          type_erasure/ShapeTest.cpp)
add_test(idioms     crtp           CRTP/CRTPTest.cpp)