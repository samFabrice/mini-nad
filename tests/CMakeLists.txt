include(FetchContent)
include(GoogleTest)

# Utilise GoogleTest installé sur le système, sinon le télécharge
find_package(GTest QUIET)
if(NOT GTest_FOUND)
    FetchContent_Declare(googletest
            URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

set(TEST_SOURCES
        test_networkInterface.cpp
        test_fileDescriptor.cpp
)

add_executable(unit_tests ${TEST_SOURCES})
target_link_libraries(unit_tests PRIVATE ${PROJECT_NAME}_lib GTest::gtest_main)
target_compile_options(unit_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)

# Chaque TEST() devient un test CTest distinct
gtest_discover_tests(unit_tests)

# Variantes sanitizers des tests (ex : TSan pour les tests multithread)
function(add_sanitized_tests suffix flags)
    add_executable(unit_tests_${suffix} EXCLUDE_FROM_ALL
            ${TEST_SOURCES} ${LIB_SOURCES_ABS})
    target_include_directories(unit_tests_${suffix} PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_compile_features(unit_tests_${suffix} PRIVATE cxx_std_17)
    target_link_libraries(unit_tests_${suffix} PRIVATE GTest::gtest_main Threads::Threads)
    target_compile_options(unit_tests_${suffix} PRIVATE -g -O1 -fno-omit-frame-pointer ${flags})
    target_link_options(unit_tests_${suffix} PRIVATE ${flags})
endfunction()

if(NOT CMAKE_CROSSCOMPILING)
    set(LIB_SOURCES_ABS "")
    foreach(f IN LISTS LIB_SOURCES)
        list(APPEND LIB_SOURCES_ABS ${CMAKE_SOURCE_DIR}/${f})
    endforeach()
    if(ENABLE_SANITIZERS)
        add_sanitized_tests(asan "-fsanitize=address,undefined")
    endif()
    if(ENABLE_TSAN)
        add_sanitized_tests(tsan "-fsanitize=thread")
    endif()
endif()
