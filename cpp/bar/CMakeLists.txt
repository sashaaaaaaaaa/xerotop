find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Gui)
find_package(LayerShellQt REQUIRED)

add_library(xerotop_bar STATIC
    bar_controller.cpp
    bar_controller.h
    bar_window.cpp
    bar_window.h
    scheduler.cpp
    scheduler.h
    style.cpp
    style.h
    panels/panel.h
    panels/panels.cpp
    panels/header_panel.cpp
    panels/header_panel.h
    platform/power.cpp
    platform/power.h)

set_target_properties(xerotop_bar PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON)

target_include_directories(xerotop_bar PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(xerotop_bar PUBLIC
    xerotop_common
    Qt6::Widgets
    Qt6::Gui
    LayerShellQt::Interface)
target_compile_options(xerotop_bar PRIVATE -Wall -Wextra -Wpedantic)

if(XEROTOP_BUILD_TESTS)
    add_executable(xerotop_bar_tests tests/test_bar_controller.cpp)
    target_link_libraries(xerotop_bar_tests PRIVATE xerotop_bar Qt6::Core)
    target_compile_options(xerotop_bar_tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME xerotop_bar_tests COMMAND xerotop_bar_tests)
endif()
