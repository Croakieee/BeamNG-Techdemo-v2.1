cmake_minimum_required(VERSION 3.16)
project(BeamNGTechdemo CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES ${CMAKE_HOST_SYSTEM_PROCESSOR})
endif()

add_library(beamng_physics STATIC
    physics/aerodynamics.cpp
    physics/beam_object.cpp
    physics/beam_queries.cpp
    physics/beam_solver.cpp
    physics/ground_contact.cpp
    physics/node_broadphase.cpp
    physics/physics_world.cpp
    physics/slidenodes.cpp
    physics/spatial_tree.cpp
    physics/static_collision.cpp
    physics/terrain.cpp
    physics/triangle_contact.cpp
    physics/wheels.cpp
)

target_include_directories(beamng_physics PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

set(LUAJIT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/luajit)
set(LUAJIT_BUILD ${CMAKE_CURRENT_BINARY_DIR}/luajit)
set(LUAJIT_LIBRARY ${LUAJIT_BUILD}/src/libluajit.a)
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0)
endif()
set(LUAJIT_FLAGS "XCFLAGS=-DLUAJIT_SECURITY_STRHASH=0 -DLUAJIT_SECURITY_STRID=0")
if(APPLE)
    set(LUAJIT_SLICES)
    foreach(architecture ${CMAKE_OSX_ARCHITECTURES})
        set(SLICE_BUILD ${CMAKE_CURRENT_BINARY_DIR}/luajit-${architecture})
        set(SLICE ${SLICE_BUILD}/src/libluajit.a)
        add_custom_command(
            OUTPUT ${SLICE}
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${LUAJIT_DIR} ${SLICE_BUILD}
            COMMAND ${CMAKE_COMMAND} -E env MACOSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}
                    make -s -C ${SLICE_BUILD}/src HOST_CC=clang TARGET_SYS=Darwin "TARGET_FLAGS=-arch ${architecture}" ${LUAJIT_FLAGS} libluajit.a
            COMMENT "Building LuaJIT for ${architecture}"
            VERBATIM
        )
        list(APPEND LUAJIT_SLICES ${SLICE})
        set(LUAJIT_HEADERS ${SLICE_BUILD}/src)
    endforeach()
    add_custom_command(
        OUTPUT ${LUAJIT_LIBRARY}
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${LUAJIT_HEADERS} ${LUAJIT_BUILD}/src
        COMMAND lipo -create ${LUAJIT_SLICES} -output ${LUAJIT_LIBRARY}
        DEPENDS ${LUAJIT_SLICES}
        VERBATIM
    )
else()
    set(LUAJIT_TARGET)
    if(WIN32)
        set(LUAJIT_TARGET TARGET_SYS=Windows "CROSS=${LUAJIT_CROSS}")
    endif()
    find_program(MAKE_PROGRAM NAMES make mingw32-make gmake REQUIRED)
    add_custom_command(
        OUTPUT ${LUAJIT_LIBRARY}
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${LUAJIT_DIR} ${LUAJIT_BUILD}
        COMMAND ${MAKE_PROGRAM} -s -C ${LUAJIT_BUILD}/src ${LUAJIT_TARGET} ${LUAJIT_FLAGS} libluajit.a
        COMMENT "Building LuaJIT"
        VERBATIM
    )
endif()
add_custom_target(luajit_build DEPENDS ${LUAJIT_LIBRARY})

add_library(beamng_game STATIC
    engine/beam_engine.cpp
    game/environment.cpp
    game/free_camera.cpp
    game/game.cpp
    game/graphics_settings.cpp
    game/input_device.cpp
    game/input_map.cpp
    game/particle_system.cpp
    game/settings_functions.cpp
    game/trigger.cpp
    platform/file_system.cpp
    platform/log.cpp
    platform/sockets.cpp
    platform/wildcard.cpp
    render/dds_image.cpp
    render/effect_geometry.cpp
    render/effect_uniforms.cpp
    render/frame_setup.cpp
    render/level_geometry.cpp
    render/material_uniforms.cpp
    render/view_math.cpp
    render/water_uniforms.cpp
    resources/collada.cpp
    resources/collada_library.cpp
    resources/xml.cpp
    scripting/common_bindings.cpp
    scripting/engine_bindings.cpp
    scripting/lua_binding.cpp
    scripting/lua_state.cpp
    scripting/math_bindings.cpp
    scripting/socket_bindings.cpp
    torque/core_functions.cpp
    torque/interpreter.cpp
    torque/lexer.cpp
    torque/parser.cpp
    torque/sim_object.cpp
    vehicle/debug_drawer.cpp
    vehicle/flex_mesh.cpp
    vehicle/mesh_container.cpp
    vehicle/prop.cpp
    vehicle/vehicle.cpp
    vehicle/vehicle_camera.cpp
    world/level.cpp
    world/material_library.cpp
    world/shape.cpp
    world/sky_model.cpp
)
add_dependencies(beamng_game luajit_build)
target_include_directories(beamng_game PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(beamng_game SYSTEM PUBLIC ${LUAJIT_BUILD}/src)
target_link_libraries(beamng_game PUBLIC beamng_physics ${LUAJIT_LIBRARY})
target_compile_options(beamng_game PRIVATE -Wall -Wextra)
if(NOT APPLE)
    target_include_directories(beamng_game PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/portable)
endif()
if(WIN32)
    target_compile_definitions(beamng_game PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
    target_link_libraries(beamng_game PUBLIC ws2_32)
endif()

if(MSVC)
    target_compile_options(beamng_physics PRIVATE /W4 /fp:precise)
else()
    target_compile_options(beamng_physics PRIVATE -Wall -Wextra -ffp-contract=off)
endif()

set(GAME_FOLDERS)
foreach(folder art core html levels lua scripts vehicles)
    list(APPEND GAME_FOLDERS ${CMAKE_CURRENT_SOURCE_DIR}/../${folder})
endforeach()

if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 17)
    add_executable(beamng_app MACOSX_BUNDLE
        app/AppIcon.icns
        app/app_delegate.mm
        app/display_timer.mm
        app/gamepad.mm
        app/joysticks.mm
        app/key_names.mm
        app/frame_pacer.cpp
        app/mac_game_window.mm
        app/main.mm
        app/overlay_mirror.mm
        app/page_bridge.cpp
        app/video_modes.mm
        app/web_overlay.mm
        audio/mac_audio_output.mm
        audio/output_devices.mm
        audio/sound_mixer.mm
        audio/sound_placement.cpp
        render/frame_allocator.mm
        render/material_binder.mm
        render/metal_renderer.mm
        render/post_effects.mm
        render/texture_cache.mm
        render/water_renderer.mm
    )
    set_target_properties(beamng_app PROPERTIES
        OUTPUT_NAME "BeamNG Techdemo"
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/app/Info.plist.in
    )
    set_source_files_properties(app/AppIcon.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_compile_options(beamng_app PRIVATE -Wall -Wextra -Wno-unused-parameter -fobjc-arc)
    target_link_libraries(beamng_app PRIVATE beamng_game
        "-framework AppKit" "-framework AVFoundation" "-framework AudioToolbox" "-framework CoreAudio" "-framework Carbon" "-framework GameController" "-framework IOKit"
        "-framework Metal" "-framework MetalKit" "-framework QuartzCore" "-framework WebKit"
    )
    set(APP_RESOURCES "$<TARGET_BUNDLE_CONTENT_DIR:beamng_app>/Resources")
    add_custom_command(TARGET beamng_app POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory ${APP_RESOURCES}/game ${APP_RESOURCES}/shaders
        COMMAND rsync -a --delete ${GAME_FOLDERS} ${APP_RESOURCES}/game/
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/render/shader_types.h ${CMAKE_CURRENT_SOURCE_DIR}/render/shaders.metal ${CMAKE_CURRENT_SOURCE_DIR}/render/post_effects.metal ${CMAKE_CURRENT_SOURCE_DIR}/render/water.metal ${APP_RESOURCES}/shaders
        COMMAND xattr -cr "$<TARGET_BUNDLE_DIR:beamng_app>"
        COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:beamng_app>"
        VERBATIM
    )
else()
    add_subdirectory(desktop)
endif()
