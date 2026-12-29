cmake_minimum_required(VERSION 3.25)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(ClaudesPlan VERSION 1.4.0)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)
add_library(${PROJECT_NAME} SHARED ${SOURCES})
target_include_directories(${PROJECT_NAME} PRIVATE src)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK is not set. Run build.ps1, which sets it for you.")
endif()
add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

# This is a mod menu, so it should draw on top of everything else
set(IMGUI_HOOK_EARLY OFF CACHE BOOL "" FORCE)
CPMAddPackage("gh:matcool/gd-imgui-cocos#934958c")
target_link_libraries(${PROJECT_NAME} imgui-cocos)

# The multiplayer editor. Everything in online/ knows nothing about the game, and is kept apart from
# the game's headers because those clash with the ones for networking.
CPMAddPackage(NAME enet-source GITHUB_REPOSITORY lsalzman/enet GIT_TAG v1.3.18 DOWNLOAD_ONLY YES)
set(ENET_FILES callbacks compress host list packet peer protocol win32)
list(TRANSFORM ENET_FILES PREPEND ${enet-source_SOURCE_DIR}/)
list(TRANSFORM ENET_FILES APPEND .c)
file(GLOB ONLINE_FILES CONFIGURE_DEPENDS online/*.cpp)
add_library(claudes-online STATIC ${ONLINE_FILES} ${ENET_FILES})
target_include_directories(claudes-online PUBLIC online PRIVATE ${enet-source_SOURCE_DIR}/include)
target_compile_definitions(claudes-online PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(claudes-online PRIVATE ws2_32 winmm winhttp bcrypt)
target_link_libraries(${PROJECT_NAME} claudes-online)

setup_geode_mod(${PROJECT_NAME})
