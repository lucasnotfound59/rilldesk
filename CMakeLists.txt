cmake_minimum_required(VERSION 3.22)
project(Relay VERSION 0.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/utf-8 /permissive- /Zc:__cplusplus)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Sql Concurrent Network LinguistTools)
qt_standard_project_setup(REQUIRES 6.8)

add_library(relay_text STATIC
    src/review.cpp src/review.h
    src/codeformat.cpp src/codeformat_p.h
    src/transcript.cpp src/transcript.h
)
target_include_directories(relay_text PUBLIC src)
target_link_libraries(relay_text PUBLIC Qt6::Gui)

option(RELAY_USE_CMARK "Prefer cmark-gfm with extensions for GitHub Markdown" ON)
if(RELAY_USE_CMARK)
    find_path(CMARK_GFM_INCLUDE_DIR cmark-gfm.h PATH_SUFFIXES cmark-gfm)
    find_path(CMARK_EXTENSIONS_INCLUDE_DIR cmark-gfm-core-extensions.h PATH_SUFFIXES cmark-gfm)
    find_library(CMARK_GFM_LIBRARY NAMES cmark-gfm)
    find_library(CMARK_EXTENSIONS_LIBRARY NAMES cmark-gfm-extensions)
    if(CMARK_GFM_INCLUDE_DIR AND CMARK_EXTENSIONS_INCLUDE_DIR AND CMARK_GFM_LIBRARY AND CMARK_EXTENSIONS_LIBRARY)
        target_compile_definitions(relay_text PRIVATE RELAY_HAS_CMARK)
        target_include_directories(relay_text PRIVATE ${CMARK_GFM_INCLUDE_DIR} ${CMARK_EXTENSIONS_INCLUDE_DIR})
        target_link_libraries(relay_text PRIVATE ${CMARK_EXTENSIONS_LIBRARY} ${CMARK_GFM_LIBRARY})
    else()
        message(STATUS "cmark-gfm with extensions unavailable, using Qt Markdown")
    endif()
endif()

option(RELAY_USE_KSYNTAX "Prefer KF6 syntax definitions for code and diffs" ON)
if(RELAY_USE_KSYNTAX)
    find_package(KF6SyntaxHighlighting QUIET)
    if(TARGET KF6::SyntaxHighlighting)
        target_compile_definitions(relay_text PRIVATE RELAY_HAS_KSYNTAX)
        target_link_libraries(relay_text PRIVATE KF6::SyntaxHighlighting)
    else()
        message(STATUS "KF6SyntaxHighlighting unavailable, using language-neutral highlighting")
    endif()
endif()

add_library(relay_core STATIC
    src/agent.h src/demo.h src/demo.cpp
    src/codex.cpp src/codex.h
    src/agentregistry.h src/agentregistry.cpp
    src/stdioagent.h src/stdioagent.cpp
    src/taskprocess.h src/taskprocess.cpp
    src/jsonrpcagent.h src/jsonrpcagent.cpp
    src/pi.h src/pi.cpp
    src/acp.h src/acp.cpp
    src/store.cpp src/store.h src/examples.cpp src/history.cpp
    src/language.cpp src/language.h
    src/conversations.cpp src/conversations.h
    src/sessiondiff.cpp src/sessiondiff.h
    src/profiles.cpp src/profiles.h
    src/command.cpp src/command.h
    src/instance.cpp src/instance.h
    src/repository.h src/repository.cpp
    src/filetree.cpp src/filetree.h
    src/messages.cpp src/messages.h
    src/workbench.cpp src/workbench.h
)
target_include_directories(relay_core PUBLIC src)
target_link_libraries(relay_core PUBLIC Qt6::Sql Qt6::Gui Qt6::Concurrent Qt6::Network relay_text)

qt_add_executable(relay WIN32 MACOSX_BUNDLE src/main.cpp)
target_compile_definitions(relay PRIVATE RELAY_VERSION="${PROJECT_VERSION}")
set_target_properties(relay PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "Relay"
    MACOSX_BUNDLE_GUI_IDENTIFIER "dev.relay.workbench"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
)
target_link_libraries(relay PRIVATE relay_core)
# The dynamic Qt runtime resolves the packaged imports. Avoid scanning the whole workspace.
get_target_property(qt_kind Qt6::Core TYPE)
if(qt_kind STREQUAL "SHARED_LIBRARY")
    set_property(TARGET relay PROPERTY QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
endif()
file(GLOB ui_files RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS qml/*.qml qml/*.js assets/*.svg)
file(GLOB font_files RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS assets/fonts/*.ttf)
add_library(relay_ui OBJECT)
target_link_libraries(relay_ui PUBLIC Qt6::Quick Qt6::QuickControls2)
target_link_libraries(relay PRIVATE relay_ui)
qt_add_translations(TARGETS relay_ui
    TS_FILES i18n/relay_en.ts
    SOURCE_TARGETS relay_core relay_ui relay
    SOURCES ${ui_files}
    LRELEASE_OPTIONS -nounfinished
    LUPDATE_OPTIONS -locations none -no-obsolete -source-language zh_CN
    RESOURCE_PREFIX "/i18n"
)
qt_add_resources(relay_ui fonts PREFIX "/" FILES ${font_files})
qt_add_resources(relay_ui ui PREFIX "/" FILES ${ui_files} qml/qmldir)
include(GNUInstallDirs)
install(TARGETS relay BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY assets/fonts/ DESTINATION ${CMAKE_INSTALL_DATADIR}/relay/licenses
        FILES_MATCHING PATTERN "*.txt")

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
