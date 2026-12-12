find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Gui Network)

add_executable(xerotop-qt
    main.cpp
    single_instance.cpp
    single_instance.h)

set_target_properties(xerotop-qt PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON)

target_link_libraries(xerotop-qt PRIVATE
    xerotop_bar
    xerotop_prefs
    Qt6::Network)

target_compile_options(xerotop-qt PRIVATE -Wall -Wextra -Wpedantic)

install(TARGETS xerotop-qt RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
