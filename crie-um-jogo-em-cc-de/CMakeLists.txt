cmake_minimum_required(VERSION 3.20)

project(ZombieDeadlineFPS LANGUAGES CXX)

add_executable(ZombieDeadlineFPS WIN32
    src/main.cpp
)

target_compile_features(ZombieDeadlineFPS PRIVATE cxx_std_20)
target_compile_definitions(ZombieDeadlineFPS PRIVATE UNICODE _UNICODE)

if(MSVC)
    target_compile_options(ZombieDeadlineFPS PRIVATE /W4 /permissive- /EHsc)
else()
    target_compile_options(ZombieDeadlineFPS PRIVATE -Wall -Wextra -pedantic)
endif()

if(MINGW)
    target_link_options(ZombieDeadlineFPS PRIVATE -municode)
endif()

target_link_libraries(ZombieDeadlineFPS PRIVATE user32 gdi32 winmm)
