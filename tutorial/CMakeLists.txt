cmake_minimum_required(VERSION 3.24)

# Eigenständiges Beispielprojekt zu docs/vulkan-qt-tutorial.md (Kapitel 0-1.3).
# Bewusst getrennt vom Hauptprojekt im Wurzelverzeichnis:
#   cmake -S tutorial -B tutorial/build -G Ninja
#   cmake --build tutorial/build
#   ./tutorial/build/VulkanQt
project(VulkanQt VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Gui)
find_package(Vulkan REQUIRED)

# Shader-Kompilierung: GLSL -> SPIR-V
find_program(GLSLC glslc REQUIRED)
set(SHADER_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/Gpu/shaders")
set(SHADER_OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${SHADER_OUT_DIR}")

set(SHADER_NAMES triangle.vert triangle.frag)
set(SPIRV_FILES "")
foreach(shader IN LISTS SHADER_NAMES)
    set(out "${SHADER_OUT_DIR}/${shader}.spv")
    add_custom_command(
        OUTPUT "${out}"
        COMMAND ${GLSLC} --target-env=vulkan1.2 -O "${SHADER_SRC_DIR}/${shader}" -o "${out}"
        DEPENDS "${SHADER_SRC_DIR}/${shader}"
        COMMENT "glslc ${shader}"
        VERBATIM
    )
    list(APPEND SPIRV_FILES "${out}")
endforeach()

# --- Anwendung --------------------------------------------------------------
set(SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")

add_executable(${PROJECT_NAME}
    "${SOURCE_DIR}/main.cpp"
    "${SOURCE_DIR}/Gui/MainWindow.cpp"
    "${SOURCE_DIR}/Gui/GpuView.cpp"
    "${SOURCE_DIR}/Gpu/VulkanWindow.cpp"
    "${SOURCE_DIR}/Gpu/VulkanRenderer.cpp"
    ${SPIRV_FILES}
)

# SPIR-V in die Binary einbetten: erreichbar als ":/shaders/triangle.vert.spv"
qt_add_resources(${PROJECT_NAME} "shaders"
    PREFIX "/shaders"
    BASE "${SHADER_OUT_DIR}"
    FILES ${SPIRV_FILES}
)

target_include_directories(${PROJECT_NAME} PRIVATE ${SOURCE_DIR})
target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt6::Widgets
    Qt6::Gui
    Vulkan::Vulkan
)
