cmake_minimum_required(VERSION 3.22.1)
project(rowlet_face_jni LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(rowlet_face_jni SHARED
    rowlet_face_jni.cpp
)

target_compile_definitions(rowlet_face_jni PRIVATE ROWLET_SCALE=8)
target_compile_options(rowlet_face_jni PRIVATE -O3 -fno-exceptions -fno-rtti)
target_include_directories(rowlet_face_jni PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/rowlet_face)

find_library(jnigraphics-lib jnigraphics)
target_link_libraries(rowlet_face_jni ${jnigraphics-lib})
