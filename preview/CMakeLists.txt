# SPDX-License-Identifier: GPL-3.0-or-later
# Desktop preview of Sensus TV at 768x1024: the app's QML with stand-ins for the head unit.
cmake_minimum_required(VERSION 3.16)
project(sensus-tv-preview LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt5 5.12 REQUIRED COMPONENTS Gui Quick Network)
find_package(OpenSSL REQUIRED)

add_executable(sensus-tv-preview main.cpp bridge.cpp bridge.h)
target_compile_definitions(sensus-tv-preview PRIVATE SENSUS_TV_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(sensus-tv-preview PRIVATE Qt5::Gui Qt5::Quick Qt5::Network OpenSSL::Crypto)
