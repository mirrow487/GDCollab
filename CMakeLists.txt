cmake_minimum_required(VERSION 3.21)
project(GDCollab VERSION 0.5.0)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_library(GDCollab SHARED src/main.cpp)
add_subdirectory("$ENV{GEODE_SDK}" ${CMAKE_CURRENT_BINARY_DIR}/geode)
setup_geode_mod(GDCollab)
CPMAddPackage(NAME collab_zlib GITHUB_REPOSITORY madler/zlib GIT_TAG v1.3.1 DOWNLOAD_ONLY YES)
add_library(collab_codec STATIC
    ${collab_zlib_SOURCE_DIR}/adler32.c ${collab_zlib_SOURCE_DIR}/crc32.c
    ${collab_zlib_SOURCE_DIR}/compress.c ${collab_zlib_SOURCE_DIR}/uncompr.c
    ${collab_zlib_SOURCE_DIR}/deflate.c ${collab_zlib_SOURCE_DIR}/trees.c
    ${collab_zlib_SOURCE_DIR}/inflate.c ${collab_zlib_SOURCE_DIR}/inftrees.c
    ${collab_zlib_SOURCE_DIR}/inffast.c ${collab_zlib_SOURCE_DIR}/zutil.c)
target_include_directories(collab_codec PUBLIC ${collab_zlib_SOURCE_DIR})
target_link_libraries(GDCollab collab_codec)
