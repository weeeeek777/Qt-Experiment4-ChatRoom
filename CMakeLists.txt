cmake_minimum_required(VERSION 3.21)

project(ChatRoom VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Network Test)

if(MSVC)
    add_compile_options(/utf-8 /W3 /permissive-)
else()
    add_compile_options(-Wall -Wextra)
endif()

add_subdirectory(shared)
add_subdirectory(server)
add_subdirectory(client)
add_subdirectory(tests)
add_subdirectory(tools)
