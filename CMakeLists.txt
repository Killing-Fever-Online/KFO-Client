cmake_minimum_required(VERSION 3.21)

project(Attorney_Online VERSION 2.10.1.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(AO_ENABLE_DISCORD_RPC "Enable Discord Rich Presence" ON)

find_package(QT NAMES Qt6 Core Gui MultimediaWidgets Network Widgets Concurrent WebSockets UiTools)
find_package(Qt6 REQUIRED COMPONENTS Core Gui MultimediaWidgets Network Widgets Concurrent WebSockets UiTools)
find_package(LibArchive REQUIRED)

# aolib-cpp: the AO2 protocol library (vendored submodule, see CUSTOM_PACKETS.md).
add_subdirectory(lib/aolib/cpp)

# ---------------------------------------------------------------------------
# Wire tests (no Qt): pin the standard frames plus the KFO JSON/custom
# behaviour so the AO spec cannot drift unnoticed.
# ---------------------------------------------------------------------------
enable_testing()
add_executable(kfo-wire-tests
  src/network/aolib_core.cpp
  tests/wire_conformance.cpp
)
target_include_directories(kfo-wire-tests PRIVATE
  src
  ${CMAKE_CURRENT_SOURCE_DIR}/lib/aolib/cpp/third_party)
target_link_libraries(kfo-wire-tests PRIVATE aolib-cpp)
add_test(NAME kfo-wire-tests COMMAND kfo-wire-tests)
set_tests_properties(kfo-wire-tests PROPERTIES
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# End-to-end session simulation (no Qt, no sockets): the real client bridge
# against a mimic of the KFO server - join over JSON and every KFO packet.
add_executable(kfo-session-sim
  src/network/aolib_core.cpp
  tests/kfo_session_sim.cpp
)
target_include_directories(kfo-session-sim PRIVATE
  src
  ${CMAKE_CURRENT_SOURCE_DIR}/lib/aolib/cpp/third_party)
target_link_libraries(kfo-session-sim PRIVATE aolib-cpp)
add_test(NAME kfo-session-sim COMMAND kfo-session-sim)
set_tests_properties(kfo-session-sim PROPERTIES
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# The vendored aolib suite looks for conformance/ and spec/ directories
# relative to its working directory; mirror them next to its build dir so
# ctest runs the suite unmodified (ctest executes tests from the directory
# that registered them).
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/lib/aolib/conformance
          ${CMAKE_CURRENT_SOURCE_DIR}/lib/aolib/spec
     DESTINATION ${CMAKE_BINARY_DIR}/lib/aolib/cpp)

qt_add_executable(Attorney_Online
  src/main.cpp
  src/aoapplication.h
  src/archive_drop_handler.h
  src/archive_extractor.h
  src/aoblipplayer.h
  src/aobutton.h
  src/aocharbutton.h
  src/aoclocklabel.h
  src/aoemotebutton.h
  src/aoemotepreview.h
  src/aoevidencebutton.h
  src/aoevidencedisplay.h
  src/aoevidencetextedit.h
  src/aographicsview.h
  src/aoimage.h
  src/aolayer.h
  src/aomusicplayer.h
  src/network/aolib_core.h
  src/network/ms_legacy.h
  src/aosfxplayer.h
  src/aotextarea.h
  src/aoutils.h
  src/chatlogpiece.h
  src/courtroom.h
  src/datatypes.h
  src/debug_functions.h
  src/demoserver.h
  src/eventfilters.h
  src/file_functions.h
  src/hardware_functions.h
  src/lobby.h
  src/mediatester.h
  src/misc_functions.h
  src/moderation_functions.h
  src/mount_manager.h
  src/networkmanager.h
  src/options.h
  src/package_installer.h
  src/package_metadata.h
  src/scrolltext.h
  src/text_file_functions.h
  src/interfaces/server_dialog.h
  src/video/videoscreen.h
  src/widgets/add_server_dialog.h
  src/widgets/aooptionsdialog.h
  src/widgets/direct_connect_dialog.h
  src/widgets/edit_server_dialog.h
  src/widgets/moderator_dialog.h
  src/widgets/playerlistwidget.h
src/aoapplication.cpp
  src/archive_drop_handler.cpp
  src/archive_extractor.cpp
  src/aoblipplayer.cpp
  src/aobutton.cpp
  src/aocharbutton.cpp
  src/aoclocklabel.cpp
  src/aoemotebutton.cpp
  src/aoemotepreview.cpp
  src/aoevidencebutton.cpp
  src/aoevidencedisplay.cpp
  src/aoevidencetextedit.cpp
  src/aographicsview.cpp
  src/aoimage.cpp
  src/aolayer.cpp
  src/aomusicplayer.cpp
  src/network/aolib_core.cpp
  src/aosfxplayer.cpp
  src/aotextarea.cpp
  src/aoutils.cpp
  src/charselect.cpp
  src/chatlogpiece.cpp
  src/courtroom.cpp
  src/debug_functions.cpp
  src/demoserver.cpp
  src/discord_rich_presence.cpp
  src/emotes.cpp
  src/evidence.cpp
  src/file_functions.cpp
  src/hardware_functions.cpp
  src/lobby.cpp
  src/mediatester.cpp
  src/misc_functions.cpp
  src/moderation_functions.cpp
  src/mount_manager.cpp
  src/networkmanager.cpp
  src/options.cpp
  src/package_installer.cpp
  src/package_metadata.cpp
  src/packet_distribution.cpp
  src/path_functions.cpp
  src/scrolltext.cpp
  src/text_file_functions.cpp
  src/video/videoscreen.cpp
  src/widgets/add_server_dialog.cpp
  src/widgets/aooptionsdialog.cpp
  src/widgets/direct_connect_dialog.cpp
  src/widgets/edit_server_dialog.cpp
  src/widgets/moderator_dialog.cpp
  src/widgets/playerlistwidget.cpp
  resources.qrc
)

target_include_directories(Attorney_Online PRIVATE src lib)
target_link_directories(Attorney_Online PRIVATE lib)
target_link_libraries(Attorney_Online PRIVATE
  Qt${QT_VERSION_MAJOR}::Core
  Qt${QT_VERSION_MAJOR}::Gui
  Qt${QT_VERSION_MAJOR}::MultimediaWidgets
  Qt${QT_VERSION_MAJOR}::Network
  Qt${QT_VERSION_MAJOR}::Widgets
  Qt${QT_VERSION_MAJOR}::Concurrent
  Qt${QT_VERSION_MAJOR}::WebSockets
  Qt${QT_VERSION_MAJOR}::UiTools
  LibArchive::LibArchive
  aolib-cpp
  bass
  bassopus
  bassmidi
)

if(AO_ENABLE_DISCORD_RPC)
  target_compile_definitions(Attorney_Online PRIVATE AO_ENABLE_DISCORD_RPC)
  target_link_libraries(Attorney_Online PRIVATE discord-rpc)
endif()

set_target_properties(Attorney_Online PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")

if(WIN32)
  if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set_property(TARGET Attorney_Online PROPERTY WIN32_EXECUTABLE true)
    set(APP_ICON_RESOURCE_WINDOWS "${CMAKE_CURRENT_SOURCE_DIR}/resource/logo-client.rc")
    target_sources(Attorney_Online PRIVATE ${APP_ICON_RESOURCE_WINDOWS})
  endif()
endif()

if(APPLE)
    set(MACOSX_BUNDLE_ICON "${CMAKE_CURRENT_LIST_DIR}/resource/logo_kfo.icns")
    target_sources(Attorney_Online PRIVATE ${MACOSX_BUNDLE_ICON})
    set_source_files_properties(${MACOSX_BUNDLE_ICON} PROPERTIES
        MACOSX_PACKAGE_LOCATION Resources)

    set_target_properties(Attorney_Online PROPERTIES
        OUTPUT_NAME "Attorney Online"
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "Attorney Online"
        MACOSX_BUNDLE_GUI_IDENTIFIER "org.attorneyonline.AttorneyOnline"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_ICON_FILE "logo_kfo.icns"
    )

    # Copy necessary resources/plugins into the bundle
    if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/bin/imageformats/libqapng.dylib")
        add_custom_command(TARGET Attorney_Online POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_DIR:Attorney_Online>/Contents/PlugIns/imageformats"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_LIST_DIR}/bin/imageformats/libqapng.dylib"
                "$<TARGET_BUNDLE_DIR:Attorney_Online>/Contents/PlugIns/imageformats/"
            VERBATIM
        )
    endif()

    if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/bin/base")
        add_custom_command(TARGET Attorney_Online POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_LIST_DIR}/bin/base"
                "$<TARGET_BUNDLE_DIR:Attorney_Online>/Contents/Resources/base"
            VERBATIM
        )
    endif()
endif()
