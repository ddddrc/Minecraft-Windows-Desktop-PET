cmake_minimum_required(VERSION 3.20)
project(Pet C CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(pet WIN32
    src/main.cpp
    src/log.cpp
    src/json_text.cpp
    src/mc_files.cpp
    src/registry.cpp
    src/inventory.cpp
    src/recipe.cpp
    src/furnace.cpp
    src/chest.cpp
    src/falling_blocks.cpp
    src/menu.cpp
    src/container_view.cpp
    src/session_codec.cpp
    src/mining.cpp
    src/survival.cpp
    src/lighting.cpp
    src/pick.cpp
    src/particles.cpp
    src/dropitems.cpp
    src/arrows.cpp
    src/mobs.cpp
    src/brain.cpp
    src/skill.cpp
    src/skills_nav.cpp
    src/skills_build.cpp
    src/skills_social.cpp
    src/skills_survival.cpp
    src/skills_desktop.cpp
    src/skills_fallback.cpp
    src/skills_phase0.cpp
    src/camp.cpp
    src/uia.cpp
    src/overlay.cpp
    src/mcchat.cpp
    src/skillmem.cpp
    src/autobrain.cpp
    src/llm.cpp
    src/unifont.cpp
    src/petcfg.cpp
    src/renderer.cpp
    src/skin.cpp
    src/player.cpp
    src/model.cpp
    src/sound.cpp
    src/stb_vorbis_impl.c
    src/miniz.c
    src/pet.rc
)

target_link_libraries(pet PRIVATE
    user32 gdi32 shell32 ole32 comctl32 dwmapi uiautomationcore
    windowscodecs winhttp
    d3d11 dxgi dcomp d2d1 dwrite d3dcompiler
)

target_compile_definitions(pet PRIVATE UNICODE _UNICODE NOMINMAX)

if (MSVC)
    target_compile_options(pet PRIVATE /W3 /utf-8 /EHsc)
endif()

add_executable(petctl WIN32
    src/petctl.cpp
    src/chatcore.cpp
    src/llm.cpp
    src/petcfg.cpp
)

target_link_libraries(petctl PRIVATE
    user32 gdi32 shell32 ole32 comctl32 uuid winhttp dwmapi
)

target_compile_definitions(petctl PRIVATE UNICODE _UNICODE NOMINMAX)

if (MSVC)
    target_compile_options(petctl PRIVATE /W3 /utf-8 /EHsc)
endif()

add_executable(petchat src/petchat.cpp src/llm.cpp src/chatcore.cpp src/petcfg.cpp)

target_link_libraries(petchat PRIVATE user32 winhttp shell32 dwmapi)

target_compile_definitions(petchat PRIVATE UNICODE _UNICODE NOMINMAX)

if (MSVC)
    target_compile_options(petchat PRIVATE /W3 /utf-8 /EHsc)
endif()

target_include_directories(pet PRIVATE third_party/unifont)
set_property(SOURCE src/pet.rc PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/unifont/unifont_cjk.hex")
