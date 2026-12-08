cmake_minimum_required(VERSION 3.20)
project(toon_sandbox C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(SANDBOX_SOURCES
    src/sokol_impl.c
    src/main.c
    src/shader_hotreload.c
    src/camera_rig.c
    src/mesh_primitives.c
    src/asset_loader.c
    src/gltf_model.c
    src/toon_vfx.c
    src/ui_panel.c
    src/render_passes.c
    src/vfx_compute.c
    src/preset_io.c
    # [[ANCHOR:CMAKE_SOURCES]]
)

add_executable(toon_sandbox ${SANDBOX_SOURCES})

target_include_directories(toon_sandbox PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/vendor
    ${CMAKE_SOURCE_DIR}/vendor/sokol
    ${CMAKE_SOURCE_DIR}/vendor/nuklear
    ${CMAKE_SOURCE_DIR}/vendor/cglm/include
    ${CMAKE_SOURCE_DIR}/vendor/cgltf
    ${CMAKE_SOURCE_DIR}/vendor/stb
)

if (WIN32)
    target_compile_definitions(toon_sandbox PRIVATE
        SOKOL_GLCORE
        _CRT_SECURE_NO_WARNINGS
    )
    target_link_libraries(toon_sandbox PRIVATE
        opengl32
        gdi32
        user32
        shell32
        kernel32
    )
endif()

if (MINGW)
    get_filename_component(MINGW_BIN_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
    foreach(MINGW_DLL libwinpthread-1.dll libgcc_s_seh-1.dll)
        if (EXISTS "${MINGW_BIN_DIR}/${MINGW_DLL}")
            add_custom_command(TARGET toon_sandbox POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${MINGW_BIN_DIR}/${MINGW_DLL}"
                    "$<TARGET_FILE_DIR:toon_sandbox>"
            )
        endif()
    endforeach()
endif()
