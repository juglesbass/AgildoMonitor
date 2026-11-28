cmake_minimum_required(VERSION 3.16)
project(agildomonitor VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_compile_options(
        -Wall -Wextra -Wshadow -Wcast-align -Wunused -Wnull-dereference -Wformat=2
        $<$<COMPILE_LANGUAGE:CXX>:-Wnon-virtual-dtor>
        $<$<COMPILE_LANGUAGE:CXX>:-Woverloaded-virtual>
    )
    include(CheckIPOSupported)
    check_ipo_supported(RESULT _am_ipo_supported OUTPUT _am_ipo_error)
    if(_am_ipo_supported)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    endif()
    add_compile_options($<$<CONFIG:Release>:-ffunction-sections> $<$<CONFIG:Release>:-fdata-sections>)
    add_link_options($<$<CONFIG:Release>:-Wl,--gc-sections>)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Concurrent Network Test)
qt_policy(SET QTP0001 NEW)
if(POLICY QTP0004)
    qt_policy(SET QTP0004 NEW)
endif()
find_package(KF6WindowSystem REQUIRED)
find_package(KF6Kirigami REQUIRED)

add_library(agildomonitor_core STATIC
    src/system_monitor_backend.cpp
)

target_include_directories(agildomonitor_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_definitions(agildomonitor_core PRIVATE
    AGILDO_MONITOR_VERSION="${PROJECT_VERSION}"
)

target_link_libraries(agildomonitor_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Concurrent
    Qt6::Network
    KF6::WindowSystem
    KF6::Kirigami
)

add_executable(agildomonitor src/main.cpp)
target_link_libraries(agildomonitor PRIVATE agildomonitor_core)
target_compile_definitions(agildomonitor PRIVATE
    AGILDO_MONITOR_VERSION="${PROJECT_VERSION}"
)

set(AGILDO_MONITOR_QML_FILES
    qml/Main.qml
    qml/MetricCard.qml
    qml/CoreGridCard.qml
    qml/ProcessManagerCard.qml
)

foreach(_qml_file IN LISTS AGILDO_MONITOR_QML_FILES)
    get_filename_component(_qml_alias "${_qml_file}" NAME)
    set_source_files_properties("${_qml_file}" PROPERTIES QT_RESOURCE_ALIAS "${_qml_alias}")
endforeach()

qt6_add_qml_module(agildomonitor
    URI AgildoMonitor
    VERSION 2.0
    QML_FILES ${AGILDO_MONITOR_QML_FILES}
)

set(_am_icon_png "${CMAKE_CURRENT_SOURCE_DIR}/data/icons/agildomonitor.png")
set_source_files_properties("${_am_icon_png}" PROPERTIES QT_RESOURCE_ALIAS "agildomonitor.png")
qt_add_resources(agildomonitor "agildomonitor_assets"
    PREFIX "/icons"
    FILES "${_am_icon_png}"
)

include(GNUInstallDirs)
install(TARGETS agildomonitor
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/data/agildomonitor.desktop"
    DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/applications")

install(FILES "${_am_icon_png}"
    DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/256x256/apps")

install(FILES "${_am_icon_png}"
    DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/pixmaps")

install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
    DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/${PROJECT_NAME}")

include(CTest)
enable_testing()

add_test(NAME agildomonitor_version COMMAND $<TARGET_FILE:agildomonitor> --version)
set_tests_properties(agildomonitor_version PROPERTIES
    PASS_REGULAR_EXPRESSION "AgildoMonitor ${PROJECT_VERSION}")

add_executable(test_monitor_backend tests/test_monitor_backend.cpp)
target_link_libraries(test_monitor_backend PRIVATE agildomonitor_core Qt6::Test)
add_test(NAME monitor_backend COMMAND test_monitor_backend)
set_tests_properties(monitor_backend PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
