cmake_minimum_required(VERSION 3.16)
project(vcpe_server VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(vcpe-server src/main.cpp)

if(WIN32)
    target_link_libraries(vcpe-server PRIVATE ws2_32)
    if(MINGW)
        target_link_options(vcpe-server PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
else()
    target_compile_options(vcpe-server PRIVATE -Wall -Wextra -O2)
endif()
