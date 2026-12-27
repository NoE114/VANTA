cmake_minimum_required(VERSION 3.15)
project(ValorantCheat)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(ValorantCheat
    src/loader.cpp
    src/injector.cpp
    src/scanner.cpp
    src/vanguard_bypass.cpp
    src/auth.cpp
    src/esp.cpp
)

target_link_libraries(ValorantCheat PRIVATE
    user32
    kernel32
    advapi32
)

add_executable(VantaRecon
    src/recon_reader.cpp
)

target_link_libraries(VantaRecon PRIVATE
    user32
    kernel32
    psapi
)
