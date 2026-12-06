@echo off
setlocal
if not exist build mkdir build

set SOURCES=^
 src/sokol_impl.c^
 src/main.c^
 src/shader_hotreload.c^
 src/camera_rig.c^
 src/mesh_primitives.c^
 src/asset_loader.c^
 src/ui_panel.c^
 src/render_passes.c^
 src/vfx_compute.c^
 src/preset_io.c^
 REM [[ANCHOR:BAT_SOURCES]]

REM Fast Windows MSVC build (run from x64 Native Tools Command Prompt)
cl /nologo /W3 /Zi /Od /DSOKOL_GLCORE /D_CRT_SECURE_NO_WARNINGS ^
 /Isrc /Ivendor /Ivendor/sokol /Ivendor/nuklear /Ivendor/cglm/include /Ivendor/cgltf /Ivendor/stb ^
 %SOURCES% ^
 /Fe:build\toon_sandbox.exe /Fo:build\ ^
 /link opengl32.lib gdi32.lib user32.lib shell32.lib kernel32.lib

if %errorlevel% neq 0 (
    echo [BUILD FAILED]
    exit /b %errorlevel%
)
echo [BUILD OK] build\toon_sandbox.exe