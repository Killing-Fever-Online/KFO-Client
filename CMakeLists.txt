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

qt_add_executable(Attorney_Online
  src/main.cpp
  src/assetformats.h
  src/assetlookupcache.h
  src/assetpath.h
  src/backgroundpending.h
  src/backgroundpositions.h
  src/charicondisplay.h
  src/downloadscheduler.h
  src/emotepage.h
  src/inifilecache.h
  src/pendingcharselection.h
  src/aoapplication.h
  src/appinfo.h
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
  src/aoevidencepicker.h
  src/evidenceimageutils.h
  src/aoevidencetextedit.h
  src/aographicsview.h
  src/aoimage.h
  src/aolayer.h
  src/aomusicplayer.h
  src/aopacket.h
  src/aosfxplayer.h
  src/aotextarea.h
  src/aoutils.h
  src/chatlogpiece.h
  src/courtroom.h
  src/datatypes.h
  src/directorylisting.h
  src/debug_functions.h
  src/demobookmark.h
  src/demoplayer.h
  src/demoserver.h
  src/demosnapshot.h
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
  src/updatechecker.h
  src/interfaces/server_dialog.h
  src/video/videoscreen.h
  src/widgets/add_server_dialog.h
  src/widgets/aooptionsdialog.h
  src/widgets/demo_control_window.h
  src/widgets/direct_connect_dialog.h
  src/widgets/edit_server_dialog.h
  src/widgets/moderator_dialog.h
  src/widgets/playerlistwidget.h
  src/webcache.h
  src/webcacheworker.h
  src/webcacheretry.h
  src/spriteanimation.h
  src/assetformats.cpp
  src/assetlookupcache.cpp
  src/assetpath.cpp
  src/backgroundpending.cpp
  src/backgroundpositions.cpp
  src/charicondisplay.cpp
  src/downloadscheduler.cpp
  src/emotepage.cpp
  src/inifilecache.cpp
  src/pendingcharselection.cpp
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
  src/aoevidencepicker.cpp
  src/aoevidencetextedit.cpp
  src/aographicsview.cpp
  src/aoimage.cpp
  src/aolayer.cpp
  src/aomusicplayer.cpp
  src/aopacket.cpp
  src/aosfxplayer.cpp
  src/aotextarea.cpp
  src/aoutils.cpp
  src/charselect.cpp
  src/chatlogpiece.cpp
  src/courtroom.cpp
  src/debug_functions.cpp
  src/demobookmark.cpp
  src/demoplayer.cpp
  src/demoserver.cpp
  src/demosnapshot.cpp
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
  src/updatechecker.cpp
  src/video/videoscreen.cpp
  src/widgets/add_server_dialog.cpp
  src/widgets/aooptionsdialog.cpp
  src/widgets/demo_control_window.cpp
  src/widgets/direct_connect_dialog.cpp
  src/widgets/edit_server_dialog.cpp
  src/widgets/moderator_dialog.cpp
  src/widgets/playerlistwidget.cpp
  src/webcache.cpp
  src/webcacheworker.cpp
  src/webcacheretry.cpp
  src/spriteanimation.cpp
  resources.qrc
)

set(KFO_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(KFO_BUILD_INFO_HEADER "${KFO_GENERATED_DIR}/buildinfo.h")
add_custom_target(kfo_build_info
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${KFO_GENERATED_DIR}"
  COMMAND "${CMAKE_COMMAND}"
    "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
    "-DOUTPUT_FILE=${KFO_BUILD_INFO_HEADER}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/generate_build_info.cmake"
  BYPRODUCTS "${KFO_BUILD_INFO_HEADER}"
  COMMENT "Generating build identity"
  VERBATIM
)
add_dependencies(Attorney_Online kfo_build_info)

target_include_directories(Attorney_Online PRIVATE src lib "${KFO_GENERATED_DIR}")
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

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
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
