cmake_minimum_required(VERSION 3.21)
enable_language(C)
include(FetchContent)

if(WIN32)
    enable_language(RC)
    set(CEF_PLATFORM windows64)
    set(CEF_HASH 1aaa6f741402f2abea0f6a7d36779fec3c734398)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    set(CEF_PLATFORM linuxarm64)
    set(CEF_HASH eecd5c6c97a326c36b2d9664a8ab9381e424d807)
else()
    set(CEF_PLATFORM linux64)
    set(CEF_HASH 8653327ec3e8addc6b8fbbf649001002c58046e2)
endif()

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
FetchContent_Declare(sdl3
    URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
    URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
)
FetchContent_Declare(cef
    URL https://cef-builds.spotifycdn.com/cef_binary_150.0.26%2Bg3457369%2Bchromium-150.0.7871.323_${CEF_PLATFORM}_minimal.tar.xz
    URL_HASH SHA1=${CEF_HASH}
    SOURCE_SUBDIR none
)
FetchContent_MakeAvailable(sdl3 cef)

file(GLOB_RECURSE CEF_WRAPPER_SOURCES ${cef_SOURCE_DIR}/libcef_dll/*.cc)
list(FILTER CEF_WRAPPER_SOURCES EXCLUDE REGEX "(_mac|_dylib|/test/.*)\\.cc$")
if(NOT WIN32)
    list(FILTER CEF_WRAPPER_SOURCES EXCLUDE REGEX "_win\\.cc$")
endif()
add_library(beamng_cef STATIC ${CEF_WRAPPER_SOURCES})
target_compile_features(beamng_cef PUBLIC cxx_std_20)
target_include_directories(beamng_cef SYSTEM PUBLIC ${cef_SOURCE_DIR})
target_compile_definitions(beamng_cef PRIVATE WRAPPING_CEF_SHARED)
target_compile_options(beamng_cef PRIVATE -w)
if(WIN32)
    target_compile_definitions(beamng_cef PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00 NTDDI_VERSION=NTDDI_WIN10_FE)
    target_link_libraries(beamng_cef PUBLIC ${cef_SOURCE_DIR}/Release/libcef.lib)
else()
    target_link_libraries(beamng_cef PUBLIC ${cef_SOURCE_DIR}/Release/libcef.so ${CMAKE_DL_LIBS} pthread)
endif()

set(SOURCE_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
add_executable(beamng_desktop WIN32
    application.cpp
    axis_names.cpp
    controllers.cpp
    desktop_window.cpp
    file_response.cpp
    key_names.cpp
    main.cpp
    page_overlay.cpp
    ${SOURCE_ROOT}/app/frame_pacer.cpp
    ${SOURCE_ROOT}/app/page_bridge.cpp
    ${SOURCE_ROOT}/audio/sdl_audio_output.cpp
    ${SOURCE_ROOT}/audio/sound_file.cpp
    ${SOURCE_ROOT}/audio/sound_placement.cpp
    ${SOURCE_ROOT}/audio/vorbis_decoder.cpp
    ${SOURCE_ROOT}/render/gl/gl_frame_allocator.cpp
    ${SOURCE_ROOT}/render/gl/gl_functions.cpp
    ${SOURCE_ROOT}/render/gl/gl_material_binder.cpp
    ${SOURCE_ROOT}/render/gl/gl_objects.cpp
    ${SOURCE_ROOT}/render/gl/gl_post_effects.cpp
    ${SOURCE_ROOT}/render/gl/gl_programs.cpp
    ${SOURCE_ROOT}/render/gl/gl_renderer.cpp
    ${SOURCE_ROOT}/render/gl/gl_samplers.cpp
    ${SOURCE_ROOT}/render/gl/gl_texture_cache.cpp
    ${SOURCE_ROOT}/render/gl/gl_water.cpp
)
target_compile_options(beamng_desktop PRIVATE -Wall -Wextra)
target_link_libraries(beamng_desktop PRIVATE beamng_game beamng_cef SDL3::SDL3-static)

set(PROGRAM_DIRECTORY ${CMAKE_BINARY_DIR}/BeamNG-Techdemo)
set_target_properties(beamng_desktop PROPERTIES
    OUTPUT_NAME "BeamNG Techdemo"
    RUNTIME_OUTPUT_DIRECTORY ${PROGRAM_DIRECTORY}
)
if(WIN32)
    target_sources(beamng_desktop PRIVATE program.rc)
    target_link_libraries(beamng_desktop PRIVATE hid opengl32)
    target_link_options(beamng_desktop PRIVATE -static -municode)
else()
    find_package(OpenGL REQUIRED COMPONENTS OpenGL)
    target_link_libraries(beamng_desktop PRIVATE OpenGL::OpenGL)
    set_target_properties(beamng_desktop PROPERTIES BUILD_RPATH_USE_ORIGIN ON BUILD_RPATH "$ORIGIN" SKIP_BUILD_RPATH OFF)
endif()

set(COPY_GAME)
foreach(folder ${GAME_FOLDERS})
    get_filename_component(name ${folder} NAME)
    list(APPEND COPY_GAME COMMAND ${CMAKE_COMMAND} -E copy_directory ${folder} ${PROGRAM_DIRECTORY}/game/${name})
endforeach()
add_custom_command(TARGET beamng_desktop POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${cef_SOURCE_DIR}/Release ${PROGRAM_DIRECTORY}
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${cef_SOURCE_DIR}/Resources ${PROGRAM_DIRECTORY}
    COMMAND ${CMAKE_COMMAND} -E rm -f ${PROGRAM_DIRECTORY}/libcef.lib ${PROGRAM_DIRECTORY}/bootstrap.exe ${PROGRAM_DIRECTORY}/bootstrapc.exe ${PROGRAM_DIRECTORY}/chrome-sandbox
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${SOURCE_ROOT}/render/gl/shaders ${PROGRAM_DIRECTORY}/shaders
    COMMAND ${CMAKE_COMMAND} -E copy ${SOURCE_ROOT}/render/shader_types.h ${PROGRAM_DIRECTORY}/shaders
    ${COPY_GAME}
    VERBATIM
)
