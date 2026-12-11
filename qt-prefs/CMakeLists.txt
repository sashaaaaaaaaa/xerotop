cmake_minimum_required(VERSION 3.21)
project(xerotop-prefs LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets DBus Svg)
find_package(Threads REQUIRED)
find_program(CARGO cargo REQUIRED)

# ---- Rust core (staticlib + generated cxx header) --------------------------

set(XEROTOP_CARGO_TARGET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../target"
    CACHE PATH "Cargo target directory shared with the bar")

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(XEROTOP_CARGO_PROFILE debug)
else()
    set(XEROTOP_CARGO_PROFILE release)
endif()

set(RUST_LIB "${XEROTOP_CARGO_TARGET_DIR}/${XEROTOP_CARGO_PROFILE}/libxerotop_prefs_core.a")
set(BRIDGE_INCLUDE "${XEROTOP_CARGO_TARGET_DIR}/${XEROTOP_CARGO_PROFILE}/prefs-bridge/include")
set(BRIDGE_HEADER "${BRIDGE_INCLUDE}/xerotop-prefs-core/src/lib.rs.h")

file(GLOB_RECURSE XEROTOP_RUST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/../crates/xerotop-prefs-core/src/*.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/../crates/xerotop-common/src/*.rs")

add_custom_command(
    OUTPUT "${RUST_LIB}" "${BRIDGE_HEADER}"
    COMMAND ${CMAKE_COMMAND} -E env "CARGO_TARGET_DIR=${XEROTOP_CARGO_TARGET_DIR}"
            "${CARGO}" build -p xerotop-prefs-core
            --profile "${XEROTOP_CARGO_PROFILE}"
            --manifest-path "${CMAKE_CURRENT_SOURCE_DIR}/../Cargo.toml"
    DEPENDS ${XEROTOP_RUST_SOURCES}
            "${CMAKE_CURRENT_SOURCE_DIR}/../crates/xerotop-prefs-core/Cargo.toml"
            "${CMAKE_CURRENT_SOURCE_DIR}/../crates/xerotop-prefs-core/build.rs"
            "${CMAKE_CURRENT_SOURCE_DIR}/../crates/xerotop-common/Cargo.toml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.."
    COMMENT "Building xerotop-prefs-core (cargo)"
    VERBATIM)

add_custom_target(xerotop_prefs_core DEPENDS "${RUST_LIB}")

# ---- Qt application --------------------------------------------------------

add_executable(xerotop-prefs
    main.cpp
    client.cpp
    client.h
    document.cpp
    document.h
    prefs_window.cpp
    prefs_window.h
    bindings.cpp
    bindings.h
    widgets.cpp
    widgets.h
    pages/page.h
    pages/general.cpp
    pages/general.h
    pages/layout.cpp
    pages/layout.h
    pages/theme.cpp
    pages/theme.h
    pages/panels.cpp
    pages/panels.h
    pages/detail.cpp
    pages/detail.h
    pages/detail_helpers.cpp
    pages/detail_helpers.h
    pages/detail_sensors.cpp
    "${BRIDGE_HEADER}")

target_include_directories(xerotop-prefs PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party"
    "${BRIDGE_INCLUDE}")

target_compile_options(xerotop-prefs PRIVATE -Wall -Wextra)

target_link_libraries(xerotop-prefs PRIVATE
    Qt6::Widgets
    Qt6::DBus
    Qt6::Svg
    Threads::Threads
    "${RUST_LIB}"
    ${CMAKE_DL_LIBS}
    m)

install(TARGETS xerotop-prefs RUNTIME DESTINATION bin)
