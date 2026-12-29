cmake_minimum_required(VERSION 3.21)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(KfoClientTests LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_AUTOMOC ON)
  enable_testing()
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Test)

qt_add_executable(tst_assetformats
  tst_assetformats.cpp
  ../src/assetformats.cpp
  ../src/assetformats.h
)

target_include_directories(tst_assetformats PRIVATE ../src)
target_link_libraries(tst_assetformats PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_assetformats COMMAND tst_assetformats)

qt_add_executable(tst_evidenceimageutils
  tst_evidenceimageutils.cpp
  ../src/evidenceimageutils.h
)

target_include_directories(tst_evidenceimageutils PRIVATE ../src)
target_link_libraries(tst_evidenceimageutils PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_evidenceimageutils COMMAND tst_evidenceimageutils)

qt_add_executable(tst_directorylisting
  tst_directorylisting.cpp
  ../src/directorylisting.h
)

target_include_directories(tst_directorylisting PRIVATE ../src)
target_link_libraries(tst_directorylisting PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_directorylisting COMMAND tst_directorylisting)

qt_add_executable(tst_webcacheretry
  tst_webcacheretry.cpp
  ../src/webcacheretry.cpp
  ../src/webcacheretry.h
)

target_include_directories(tst_webcacheretry PRIVATE ../src)
target_link_libraries(tst_webcacheretry PRIVATE Qt6::Core Qt6::Network Qt6::Test)

add_test(NAME tst_webcacheretry COMMAND tst_webcacheretry)

qt_add_executable(tst_webcacheworker
  tst_webcacheworker.cpp
  ../src/webcacheworker.cpp
  ../src/webcacheworker.h
)

target_include_directories(tst_webcacheworker PRIVATE ../src)
target_link_libraries(tst_webcacheworker PRIVATE Qt6::Core Qt6::Network Qt6::Test)

add_test(NAME tst_webcacheworker COMMAND tst_webcacheworker)

qt_add_executable(tst_spriteanimation
  tst_spriteanimation.cpp
  ../src/spriteanimation.cpp
  ../src/spriteanimation.h
)

target_include_directories(tst_spriteanimation PRIVATE ../src)
target_link_libraries(tst_spriteanimation PRIVATE Qt6::Core Qt6::Gui Qt6::Test)

add_test(NAME tst_spriteanimation COMMAND tst_spriteanimation)

qt_add_executable(tst_assetpath
  tst_assetpath.cpp
  ../src/assetpath.cpp
  ../src/assetpath.h
)

target_include_directories(tst_assetpath PRIVATE ../src)
target_link_libraries(tst_assetpath PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_assetpath COMMAND tst_assetpath)

qt_add_executable(tst_backgroundpending
  tst_backgroundpending.cpp
  ../src/backgroundpending.cpp
  ../src/backgroundpending.h
)

target_include_directories(tst_backgroundpending PRIVATE ../src)
target_link_libraries(tst_backgroundpending PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_backgroundpending COMMAND tst_backgroundpending)

qt_add_executable(tst_backgroundpositions
  tst_backgroundpositions.cpp
  ../src/backgroundpositions.cpp
  ../src/backgroundpositions.h
)

target_include_directories(tst_backgroundpositions PRIVATE ../src)
target_link_libraries(tst_backgroundpositions PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_backgroundpositions COMMAND tst_backgroundpositions)

qt_add_executable(tst_blippaths
  tst_blippaths.cpp
  ../src/blippaths.h
)

target_include_directories(tst_blippaths PRIVATE ../src)
target_link_libraries(tst_blippaths PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_blippaths COMMAND tst_blippaths)

qt_add_executable(tst_emotepage
  tst_emotepage.cpp
  ../src/emotepage.cpp
  ../src/emotepage.h
)

target_include_directories(tst_emotepage PRIVATE ../src)
target_link_libraries(tst_emotepage PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_emotepage COMMAND tst_emotepage)

qt_add_executable(tst_assetlookupcache
  tst_assetlookupcache.cpp
  ../src/assetlookupcache.cpp
  ../src/assetlookupcache.h
  ../src/assetpath.cpp
  ../src/assetpath.h
)

target_include_directories(tst_assetlookupcache PRIVATE ../src)
target_link_libraries(tst_assetlookupcache PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_assetlookupcache COMMAND tst_assetlookupcache)

qt_add_executable(tst_inifilecache
  tst_inifilecache.cpp
  ../src/inifilecache.cpp
  ../src/inifilecache.h
)

target_include_directories(tst_inifilecache PRIVATE ../src)
target_link_libraries(tst_inifilecache PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_inifilecache COMMAND tst_inifilecache)

qt_add_executable(tst_pendingcharselection
  tst_pendingcharselection.cpp
  ../src/pendingcharselection.cpp
  ../src/pendingcharselection.h
  ../src/assetpath.cpp
  ../src/assetpath.h
)

target_include_directories(tst_pendingcharselection PRIVATE ../src)
target_link_libraries(tst_pendingcharselection PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_pendingcharselection COMMAND tst_pendingcharselection)

qt_add_executable(tst_charicondisplay
  tst_charicondisplay.cpp
  ../src/charicondisplay.cpp
  ../src/charicondisplay.h
)

target_include_directories(tst_charicondisplay PRIVATE ../src)
target_link_libraries(tst_charicondisplay PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_charicondisplay COMMAND tst_charicondisplay)

qt_add_executable(tst_downloadscheduler
  tst_downloadscheduler.cpp
  ../src/downloadscheduler.cpp
  ../src/downloadscheduler.h
)

target_include_directories(tst_downloadscheduler PRIVATE ../src)
target_link_libraries(tst_downloadscheduler PRIVATE Qt6::Core Qt6::Network Qt6::Test)

add_test(NAME tst_downloadscheduler COMMAND tst_downloadscheduler)

qt_add_executable(tst_webcache
  tst_webcache.cpp
  testhttpserver.h
  ../src/webcache.cpp
  ../src/webcache.h
  ../src/webcacheworker.cpp
  ../src/webcacheworker.h
  ../src/webcacheretry.cpp
  ../src/webcacheretry.h
  ../src/assetformats.cpp
  ../src/assetformats.h
  ../src/assetpath.cpp
  ../src/assetpath.h
  ../src/downloadscheduler.cpp
  ../src/downloadscheduler.h
  ../src/options.cpp
  ../src/options.h
  ../src/file_functions.cpp
  ../src/file_functions.h
  ../src/directorylisting.h
)

target_include_directories(tst_webcache PRIVATE ../src)
target_link_libraries(tst_webcache PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::Test)

add_test(NAME tst_webcache COMMAND tst_webcache)

qt_add_executable(tst_updatechecker
  tst_updatechecker.cpp
  testhttpserver.h
  ../src/updatechecker.cpp
  ../src/updatechecker.h
  ../src/appinfo.h
)

target_include_directories(tst_updatechecker PRIVATE ../src)
target_link_libraries(tst_updatechecker PRIVATE Qt6::Core Qt6::Network Qt6::Test)

add_test(NAME tst_updatechecker COMMAND tst_updatechecker)
