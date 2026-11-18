cmake_minimum_required(VERSION 3.24)

# Eigenständiges Beispielprojekt zu docs/vulkan-qt-tutorial.md (Kapitel 0-1.3).
# Bewusst getrennt vom Hauptprojekt im Wurzelverzeichnis:
#   cmake -S tutorial -B tutorial/build -G Ninja
#   cmake --build tutorial/build
#   ./tutorial/build/VulkanQt
#
# Das Projekt setzt einen Vulkan-Loader mit Headern voraus (z. B. das
# Vulkan-SDK der Distribution) und ein Qt-Build mit Vulkan-Unterstuetzung.
# Naeheres in docs/vulkan-qt-tutorial.md und README.md.
project(VulkanQt VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Gui)

# --- Vulkan-Backend ---------------------------------------------------------
# Qt bringt keinen eigenen Vulkan-Loader mit. Der System-Loader (libvulkan.so
# bzw. vulkan-1.dll) und die Header kommen aus dem Vulkan-SDK des Systems;
# find_package liefert beides.
find_package(Vulkan REQUIRED)
set(VULKAN_INCLUDE_DIRS "${Vulkan_INCLUDE_DIRS}")

# --- Shader-Kompilierung: GLSL -> SPIR-V ------------------------------------
# Bevorzugt glslc (Teil von shaderc und des LunarG SDK). Fehlt es, nehmen wir
# glslangValidator. Beide erzeugen SPIR-V; die Optionen unterscheiden sich nur
# im Namen der Zielumgebung.
find_program(GLSLC NAMES glslc)
if(GLSLC)
    set(SHADER_COMPILER "${GLSLC}")
    set(SHADER_COMPILE_ARGS --target-env=vulkan1.2 -O)
    set(SHADER_COMPILER_NAME "glslc")
else()
    find_program(GLSLANG_VALIDATOR NAMES glslangValidator)
    if(NOT GLSLANG_VALIDATOR)
        message(FATAL_ERROR
            "No GLSL compiler found.\n"
            "Install shaderc (glslc) or glslang (glslangValidator), or the\n"
            "LunarG Vulkan SDK."
        )
    endif()
    set(SHADER_COMPILER "${GLSLANG_VALIDATOR}")
    set(SHADER_COMPILE_ARGS -V --target-env vulkan1.2)
    set(SHADER_COMPILER_NAME "glslangValidator")
endif()

set(SHADER_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/Gpu/shaders")
set(SHADER_OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${SHADER_OUT_DIR}")

set(SHADER_NAMES triangle.vert triangle.frag)
set(SPIRV_FILES "")
foreach(shader IN LISTS SHADER_NAMES)
    set(out "${SHADER_OUT_DIR}/${shader}.spv")
    add_custom_command(
        OUTPUT "${out}"
        COMMAND ${SHADER_COMPILER} ${SHADER_COMPILE_ARGS} -o "${out}" "${SHADER_SRC_DIR}/${shader}"
        DEPENDS "${SHADER_SRC_DIR}/${shader}"
        COMMENT "${SHADER_COMPILER_NAME} ${shader}"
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

target_include_directories(${PROJECT_NAME} PRIVATE
    ${SOURCE_DIR}
    ${VULKAN_INCLUDE_DIRS}
)
target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt6::Widgets
    Qt6::Gui
    Vulkan::Vulkan
)
