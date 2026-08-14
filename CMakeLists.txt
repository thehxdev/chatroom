cmake_minimum_required(VERSION 3.25)

project(
    chatroom
    VERSION 0.0.1
    LANGUAGES C
)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON CACHE INTERNAL "")
if(CMAKE_EXPORT_COMPILE_COMMANDS)
    set(CMAKE_C_STANDARD_INCLUDE_DIRECTORIES
        ${CMAKE_C_IMPLICIT_INCLUDE_DIRECTORIES})
endif()

set(SRCDIR "${CMAKE_CURRENT_SOURCE_DIR}/src")
set(LIBEV "${CMAKE_CURRENT_SOURCE_DIR}/libev")

add_library(chatroom-interface INTERFACE)
target_include_directories(chatroom-interface INTERFACE "${SRCDIR}" "${LIBEV}/include")
target_link_directories(chatroom-interface INTERFACE "${SRCDIR}" "${LIBEV}/lib")
target_link_libraries(chatroom-interface INTERFACE ev)
target_compile_options(chatroom-interface INTERFACE -g3)
set_property(TARGET chatroom-interface PROPERTY C_STANDARD 11)

add_executable(server "${SRCDIR}/server.c")
target_link_libraries(server PRIVATE chatroom-interface)

add_executable(client "${SRCDIR}/client.c")
target_link_libraries(client PRIVATE chatroom-interface)
