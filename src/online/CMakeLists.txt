# Online play without okplay.dll. A folder of its own, added before posix.cmake: this code talks to the
# system's own sockets and must not see the Win32 names the game is built against.
set(enet "${PROJECT_SOURCE_DIR}/third_party/enet")
add_library(rr95_oknative STATIC oknative.cpp "${PROJECT_SOURCE_DIR}/third_party/okplay/rr_fix.c"
    "${enet}/callbacks.c" "${enet}/compress.c" "${enet}/host.c" "${enet}/list.c" "${enet}/packet.c"
    "${enet}/peer.c" "${enet}/protocol.c" "${enet}/unix.c")
target_include_directories(rr95_oknative PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(rr95_oknative PRIVATE "${enet}/include")
target_compile_definitions(rr95_oknative PRIVATE RRF_SIM $<$<COMPILE_LANGUAGE:C>:_GNU_SOURCE> HAS_FCNTL=1 HAS_POLL=1 HAS_GETADDRINFO=1 HAS_GETNAMEINFO=1
    HAS_INET_PTON=1 HAS_INET_NTOP=1 HAS_MSGHDR_FLAGS=1 HAS_SOCKLEN_T=1)
target_compile_options(rr95_oknative PRIVATE -fsigned-char)
# Its threads run until the process ends, so nothing they use may be destroyed at exit.
target_compile_options(rr95_oknative PRIVATE $<$<COMPILE_LANG_AND_ID:CXX,Clang>:-fno-c++-static-destructors>)
find_package(Threads REQUIRED)
target_link_libraries(rr95_oknative PUBLIC Threads::Threads)

# Only the Android app plays online with this; other systems test it.
if(NOT ANDROID)
    add_executable(rr95_rrsim "${PROJECT_SOURCE_DIR}/tests/oknative/rrsim.c")
    target_include_directories(rr95_rrsim PRIVATE "${PROJECT_SOURCE_DIR}/tests/oknative")
    target_compile_definitions(rr95_rrsim PRIVATE _GNU_SOURCE)
    target_link_libraries(rr95_rrsim PRIVATE rr95_oknative)
endif()
