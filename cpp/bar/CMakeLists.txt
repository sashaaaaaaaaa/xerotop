find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Gui Network)
find_package(LayerShellQt REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)

add_library(xerotop_bar STATIC
    bar_controller.cpp
    bar_controller.h
    bar_window.cpp
    bar_window.h
    scheduler.cpp
    scheduler.h
    style.cpp
    style.h
    metrics/metrics.cpp
    metrics/metrics.h
    metrics/mail_sampler.cpp
    metrics/mail_sampler.h
    metrics/temp_sampler.cpp
    metrics/temp_sampler.h
    metrics/weather_sampler.cpp
    metrics/weather_sampler.h
    widgets/meter_widgets.cpp
    widgets/meter_widgets.h
    panels/panel.h
    panels/panels.cpp
    panels/panel_util.cpp
    panels/panel_util.h
    panels/metric_panels.cpp
    panels/metric_panels.h
    panels/info_panels.cpp
    panels/info_panels.h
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
    Qt6::Network
    LayerShellQt::Interface
    PkgConfig::ALSA)
target_compile_options(xerotop_bar PRIVATE -Wall -Wextra -Wpedantic)

if(XEROTOP_BUILD_TESTS)
    add_executable(xerotop_bar_tests tests/test_bar_controller.cpp)
    target_link_libraries(xerotop_bar_tests PRIVATE xerotop_bar Qt6::Core)
    target_compile_options(xerotop_bar_tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME xerotop_bar_tests COMMAND xerotop_bar_tests)

    add_executable(xerotop_metrics_tests tests/test_metrics.cpp)
    target_link_libraries(xerotop_metrics_tests PRIVATE xerotop_bar Qt6::Core)
    target_compile_options(xerotop_metrics_tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME xerotop_metrics_tests COMMAND xerotop_metrics_tests)
endif()
