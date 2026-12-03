cmake_minimum_required(VERSION 3.20)

project(mini_nad_clion
        VERSION 1.0.0
        DESCRIPTION "Mini NAD pour BeagleBone Black"
        LANGUAGES CXX)

# --- Standard C++ ---
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# --- Type de build par défaut ---
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Type de build" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release RelWithDebInfo MinSizeRel)
endif()

# --- Options ---
option(ENABLE_WARNINGS_AS_ERRORS "Traiter les warnings comme des erreurs" ON)
option(ENABLE_SANITIZERS "Activer ASan/UBSan (Debug, hors cross-compilation)" ON)
option(ENABLE_TSAN "Créer la cible *_tsan (ThreadSanitizer, hors cross-compilation)" ON)

# --- Threads ---
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

# --- Bibliothèque (tout sauf main, réutilisée par l'exécutable et les tests) ---
set(LIB_SOURCES
        src/NetworkInterface.cpp
        src/FileDescriptor.cpp
        src/NetworkMonitor.cpp
        src/FileDescriptor.cpp
        src/NetlinkParser.cpp
)

set(LIB_HEADERS
        src/NetworkInterface.h
        src/FileDescriptor.h
        src/NetworkMonitor.h
        src/LinkEvent.h
        src/NetlinkParser.h
)

add_library(${PROJECT_NAME}_lib STATIC ${LIB_SOURCES} ${LIB_HEADERS}
        src/FileDescriptor.cpp
        src/FileDescriptor.h)

target_include_directories(${PROJECT_NAME}_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(${PROJECT_NAME}_lib PUBLIC cxx_std_17)
target_link_libraries(${PROJECT_NAME}_lib PUBLIC Threads::Threads)
target_compile_definitions(${PROJECT_NAME}_lib PUBLIC
        PROJECT_VERSION="${PROJECT_VERSION}"
        $<$<CONFIG:Debug>:DEBUG_BUILD>)

# --- Warnings ---
target_compile_options(${PROJECT_NAME}_lib PRIVATE
        -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wnon-virtual-dtor
        $<$<BOOL:${ENABLE_WARNINGS_AS_ERRORS}>:-Werror>)

# --- Exécutable ---
add_executable(${PROJECT_NAME} src/main.cpp
        src/FileDescriptor.cpp
        src/FileDescriptor.h)
target_link_libraries(${PROJECT_NAME} PRIVATE ${PROJECT_NAME}_lib)
target_compile_options(${PROJECT_NAME} PRIVATE
        -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wnon-virtual-dtor
        $<$<BOOL:${ENABLE_WARNINGS_AS_ERRORS}>:-Werror>)

# --- Sanitizers (natif uniquement) ---
# ASan et TSan sont incompatibles dans un même binaire : une cible dédiée par sanitizer.
function(add_sanitizer_variant suffix flags)
    add_executable(${PROJECT_NAME}_${suffix} EXCLUDE_FROM_ALL ${LIB_SOURCES} src/main.cpp)
    target_include_directories(${PROJECT_NAME}_${suffix} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_features(${PROJECT_NAME}_${suffix} PRIVATE cxx_std_17)
    target_link_libraries(${PROJECT_NAME}_${suffix} PRIVATE Threads::Threads)
    target_compile_definitions(${PROJECT_NAME}_${suffix} PRIVATE PROJECT_VERSION="${PROJECT_VERSION}" DEBUG_BUILD)
    target_compile_options(${PROJECT_NAME}_${suffix} PRIVATE -g -O1 -fno-omit-frame-pointer ${flags})
    target_link_options(${PROJECT_NAME}_${suffix} PRIVATE ${flags})
endfunction()

if(NOT CMAKE_CROSSCOMPILING)
    if(ENABLE_SANITIZERS)
        add_sanitizer_variant(asan "-fsanitize=address,undefined")
    endif()
    if(ENABLE_TSAN)
        add_sanitizer_variant(tsan "-fsanitize=thread")
    endif()
endif()

# --- Tests unitaires (GoogleTest + CTest) ---
# Les tests s'exécutent sur la machine hôte : désactivés par défaut en cross-compilation.
if(CMAKE_CROSSCOMPILING)
    set(_build_tests_default OFF)
else()
    set(_build_tests_default ON)
endif()
option(BUILD_TESTING_BBB "Compiler les tests unitaires" ${_build_tests_default})

if(BUILD_TESTING_BBB)
    enable_testing()
    add_subdirectory(tests)
endif()

# --- Installation ---
include(GNUInstallDirs)
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
