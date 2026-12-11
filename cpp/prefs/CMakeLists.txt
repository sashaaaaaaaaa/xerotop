find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Gui)

add_library(xerotop_prefs STATIC
    prefs_window.cpp
    prefs_window.h)

set_target_properties(xerotop_prefs PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON)

target_include_directories(xerotop_prefs PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(xerotop_prefs PUBLIC
    xerotop_bar
    Qt6::Widgets
    Qt6::Gui)
target_compile_options(xerotop_prefs PRIVATE -Wall -Wextra -Wpedantic)
