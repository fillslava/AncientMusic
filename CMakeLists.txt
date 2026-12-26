cmake_minimum_required(VERSION 3.24)
project(AncientTempleSynth VERSION 0.5.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS)
    add_compile_options(/utf-8 /W3 /permissive-)
endif()

include(FetchContent)

# 1. nlohmann/json
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
)

# 2. GLM
FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.1
    GIT_SHALLOW TRUE
)

# 3. GLFW
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE
)

# 4. Dear ImGui
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.5
    GIT_SHALLOW TRUE
)

# 5. miniaudio (single header)
FetchContent_Declare(
    miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG 0.11.21
    GIT_SHALLOW TRUE
)

# 6. stb (stb_image_write.h)
FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG master
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(nlohmann_json glm glfw imgui miniaudio stb)

# Build Dear ImGui static library (GLFW + OpenGL3 backend)
add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui_lib PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui_lib PUBLIC glfw)

# ==============================================================================
# temple_core (Shared DSP, 3D Acoustics, Temple Geometry, Tuning, Sequencer)
# ==============================================================================
add_library(temple_core STATIC
    src/core/TempleModel.cpp
    src/core/PillarShape.cpp
    src/core/MusicLab.cpp
    src/core/Sequencer.cpp
    src/core/Score.cpp
    src/core/Patch.cpp
    src/live/LiveLink.cpp
    src/dsp/PillarVoice.cpp
    src/dsp/TempleAcoustics3D.cpp
    src/dsp/MicResonator.cpp
    src/dsp/AudioEngine.cpp
)
target_include_directories(temple_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${miniaudio_SOURCE_DIR}
    ${stb_SOURCE_DIR}
)
target_link_libraries(temple_core PUBLIC
    nlohmann_json::nlohmann_json
    glm::glm
)
if(WIN32)
    target_link_libraries(temple_core PUBLIC ole32 uuid advapi32)
endif()

# ==============================================================================
# temple_app (Interactive 3D OpenGL + ImGui Offline Desktop Application)
# ==============================================================================
add_executable(temple_app
    src/render/TempleRenderer.cpp
    src/render/Architecture.cpp
    src/app/UiPanels.cpp
    src/app/Performance.cpp
    src/app/Inspector.cpp
    src/app/main_app.cpp
)
target_link_libraries(temple_app PRIVATE
    temple_core
    glfw
    imgui_lib
    opengl32
)

# ==============================================================================
# temple_mcp (Offline Headless MCP Server over stdio JSON-RPC 2.0)
# ==============================================================================
add_executable(temple_mcp
    src/mcp/McpServer.cpp
    src/mcp/main_mcp.cpp
)
target_link_libraries(temple_mcp PRIVATE
    temple_core
)

# ==============================================================================
# temple_tests (Automated Unit & DSP Acoustic Verification Suite)
# ==============================================================================
add_executable(temple_tests
    tests/test_core.cpp
)
target_link_libraries(temple_tests PRIVATE
    temple_core
)

# Track edited scores even when no C++ source changed.
foreach(datafile IN ITEMS belur-42-pillars.json temples.json river-of-steps.json first-phrase.json)
    configure_file(data/${datafile} data/${datafile} COPYONLY)
endforeach()
file(GLOB PATCH_FILES CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} data/patches/*.json)
foreach(patchfile IN LISTS PATCH_FILES)
    configure_file(${patchfile} ${patchfile} COPYONLY)
endforeach()

enable_testing()
add_test(NAME temple_hall_checks COMMAND temple_tests hall)
add_test(NAME temple_lab_checks COMMAND temple_tests lab)
add_test(NAME temple_block_checks COMMAND temple_tests blocks)
find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME temple_mcp_checks COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mcp.py -v)
    set_tests_properties(temple_mcp_checks PROPERTIES
        ENVIRONMENT "TEMPLE_MCP_EXE=$<TARGET_FILE:temple_mcp>")
endif()
