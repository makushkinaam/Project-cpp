cmake_minimum_required(VERSION 3.21)
project(Podgoraet VERSION 1.3 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)

qt_add_executable(Podgoraet WIN32 MACOSX_BUNDLE
    src/main.cpp
    src/calendar.cpp
    src/deadlines.cpp
)
set_target_properties(Podgoraet PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
    MACOSX_BUNDLE_BUNDLE_NAME "Подгорает"
    MACOSX_BUNDLE_GUI_IDENTIFIER "local.podgoraet.calendar"
    MACOSX_BUNDLE_ICON_FILE "podgoraet.icns"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
)
if(APPLE)
    target_sources(Podgoraet PRIVATE assets/podgoraet.icns)
    set_source_files_properties(assets/podgoraet.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
elseif(WIN32)
    enable_language(RC)
    target_sources(Podgoraet PRIVATE assets/app.rc)
    target_include_directories(Podgoraet PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/assets")
endif()
qt_add_resources(Podgoraet "app_icon" PREFIX "/" FILES assets/podgoraet.png)
target_link_libraries(Podgoraet PRIVATE Qt6::Widgets)
if(MSVC)
    target_compile_options(Podgoraet PRIVATE /utf-8)
endif()
