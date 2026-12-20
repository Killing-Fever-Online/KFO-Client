cmake_minimum_required(VERSION 3.21)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(KfoClientTests LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_AUTOMOC ON)
  enable_testing()
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Test)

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
