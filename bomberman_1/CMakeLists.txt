cmake_minimum_required(VERSION 3.14)
project(bomberman LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    ftxui
    GIT_REPOSITORY https://github.com/ArthurSonzogni/FTXUI
    GIT_TAG v6.1.9
)
set(FETCHCONTENT_UPDATES_DISCONNECTED TRUE)
FetchContent_MakeAvailable(ftxui)

add_executable(bomberman
    src/main.cpp
)
target_link_libraries(bomberman
    PRIVATE ftxui::screen
    PRIVATE ftxui::dom
    PRIVATE ftxui::component
)

if(WIN32)
    set_target_properties(bomberman PROPERTIES
        WIN32_EXECUTABLE FALSE
    )
    target_link_libraries(bomberman PRIVATE winmm)
    target_link_options(bomberman PRIVATE -static)
endif()
