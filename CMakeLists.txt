cmake_minimum_required(VERSION 3.24)

project(VulkanQt VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")

# Qt automoc
set(CMAKE_AUTOMOC ON)

# C++ sources
set(APP_SOURCES
    "${SOURCE_DIR}/Gpu/Meshes/Mesh.cpp"
    "${SOURCE_DIR}/Gpu/Meshes/QuadMesh.cpp"
    "${SOURCE_DIR}/Gpu/Meshes/CubeMesh.cpp"
    "${SOURCE_DIR}/Gpu/Meshes/IcosphereMesh.cpp"
    "${SOURCE_DIR}/Gpu/Pipeline/ComputePipeline.cpp"
    "${SOURCE_DIR}/Gpu/Pipeline/RenderPipeline.cpp"
    "${SOURCE_DIR}/Gpu/Pipeline/PipelineFactory.cpp"
    "${SOURCE_DIR}/Gpu/Rendering/Texture.cpp"
    "${SOURCE_DIR}/Gpu/Rendering/VulkanRenderer.cpp"
    "${SOURCE_DIR}/Gpu/VulkanEngine.cpp"
    "${SOURCE_DIR}/Gpu/BufferFactory.cpp"
    "${SOURCE_DIR}/Gpu/ComputeContext.cpp"
    "${SOURCE_DIR}/Graphics/RenderObject.cpp"
    "${SOURCE_DIR}/Graphics/Scene.cpp"
    "${SOURCE_DIR}/Graphics/Geometry/Icosphere.cpp"
    "${SOURCE_DIR}/Gui/Controler/TransformController.cpp"
    "${SOURCE_DIR}/Gui/Controler/CustomSlider.cpp"
    "${SOURCE_DIR}/Gui/GpuView.cpp"
    "${SOURCE_DIR}/Gui/MainWindow.cpp"
    "${SOURCE_DIR}/Gui/VulkanWindow.cpp"
    "${SOURCE_DIR}/Gui/MainControlPanel.cpp"
    "${SOURCE_DIR}/Gui/LightView.cpp"
    "${SOURCE_DIR}/Math/Math.cpp"
    "${SOURCE_DIR}/Simulation/Averager.cpp"
    "${SOURCE_DIR}/Simulation/Simulator.cpp"
    "${SOURCE_DIR}/Simulation/EnerGrad.cpp"
    "${SOURCE_DIR}/Simulation/InputOutputManager.cpp"
    "${SOURCE_DIR}/Simulation/TreeBuilder.cpp"
    "${SOURCE_DIR}/MainApp.cpp"
    "${SOURCE_DIR}/main.cpp"
)

# header
set(APP_HEADERS
    "${SOURCE_DIR}/Gpu/Meshes/Mesh.h"
    "${SOURCE_DIR}/Gpu/Meshes/QuadMesh.h"
    "${SOURCE_DIR}/Gpu/Meshes/CubeMesh.h"
    "${SOURCE_DIR}/Gpu/Meshes/IcosphereMesh.h"
    "${SOURCE_DIR}/Gpu/Pipeline/ComputePipeline.h"
    "${SOURCE_DIR}/Gpu/Pipeline/RenderPipeline.h"
    "${SOURCE_DIR}/Gpu/Pipeline/PipelineFactory.h"
    "${SOURCE_DIR}/Gpu/Rendering/Texture.h"
    "${SOURCE_DIR}/Gpu/Rendering/VulkanRenderer.h"
    "${SOURCE_DIR}/Gpu/VulkanEngine.h"
    "${SOURCE_DIR}/Gpu/Buffer.h"
    "${SOURCE_DIR}/Gpu/BufferFactory.h"
    "${SOURCE_DIR}/Gpu/ComputeContext.h"
    "${SOURCE_DIR}/Gpu/GpuArray.hpp"
    "${SOURCE_DIR}/Graphics/RenderObject.h"
    "${SOURCE_DIR}/Graphics/Scene.h"
    "${SOURCE_DIR}/Graphics/Vertices.h"
    "${SOURCE_DIR}/Graphics/Geometry/Cube.h"
    "${SOURCE_DIR}/Graphics/Geometry/Quad.h"
    "${SOURCE_DIR}/Graphics/Geometry/Icosphere.h"
    "${SOURCE_DIR}/Graphics/Geometry/GeometryDiscriptor.h"
    "${SOURCE_DIR}/Gui/Controler/TransformController.h"
    "${SOURCE_DIR}/Gui/Controler/CustomSlider.h"
    "${SOURCE_DIR}/Gui/GpuView.h"
    "${SOURCE_DIR}/Gui/MainWindow.h"
    "${SOURCE_DIR}/Gui/VulkanWindow.h"
    "${SOURCE_DIR}/Gui/MainControlPanel.h"
    "${SOURCE_DIR}/Gui/GuiParameter.h"
    "${SOURCE_DIR}/Gui/LightView.h"
    "${SOURCE_DIR}/Math/Math.h"
    "${SOURCE_DIR}/Simulation/Parameter.h"
    "${SOURCE_DIR}/Simulation/Structures.h"
    "${SOURCE_DIR}/Simulation/Averager.h"
    "${SOURCE_DIR}/Simulation/Simulator.h"
    "${SOURCE_DIR}/Simulation/EnerGrad.h"
    "${SOURCE_DIR}/Simulation/InputOutputManager.h"
    "${SOURCE_DIR}/Simulation/TreeBuilder.h"
    "${SOURCE_DIR}/MainApp.h"
)

# libraies
find_package(Qt6 REQUIRED COMPONENTS
    Widgets
    Gui
)

# OpenMP wird derzeit in keinem Quelltext benutzt und ist unter MSVC nur
# eingeschraenkt verfuegbar. Nur dort suchen, wo es ohnehin vorhanden ist;
# so haengt der Windows-Build nicht von OpenMP ab.
if(NOT WIN32)
    find_package(OpenMP REQUIRED)
endif()

# --- Vulkan-Backend ---------------------------------------------------------
# Qt bringt keinen eigenen Vulkan-Loader mit. Der System-Loader (libvulkan.so
# bzw. vulkan-1.dll) und die Header kommen aus dem Vulkan-SDK des Systems;
# find_package liefert beides.
find_package(Vulkan REQUIRED)
########################################################################################################################

set(VULKAN_INCLUDE_DIRS "${Vulkan_INCLUDE_DIRS}")

# --- Bilddekodierung ---------------------------------------------------------
# stb_image ist ein Header-only-C-Loader (public domain). Er wird nur fuer das
# Laden der Texturen benutzt, damit Gpu ohne Qt auskommt.
find_path(STB_INCLUDE_DIR NAMES stb/stb_image.h)
if(NOT STB_INCLUDE_DIR)
    message(FATAL_ERROR
        "stb_image.h not found.\n"
        "Install the stb headers (e.g. libstb-dev) or put stb_image.h into\n"
        "an include path."
    )
endif()

# --- Matrizen ----------------------------------------------------------------
# GLM ist Header-only und liefert die Matrix-Mathematik fuer Objekt-, View- und
# Projektionsmatrix. Bewusst nicht QMatrix4x4: Die Gpu-Schicht soll ohne Qt
# auskommen.
find_path(GLM_INCLUDE_DIR NAMES glm/glm.hpp)
if(NOT GLM_INCLUDE_DIR)
    message(FATAL_ERROR
        "glm/glm.hpp not found.\n"
        "Install the GLM headers (e.g. libglm-dev) or put them into an\n"
        "include path."
    )
endif()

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

set(SHADER_SRC_DIR "${SOURCE_DIR}")
set(SHADER_OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${SHADER_OUT_DIR}")

set(SHADER_NAMES
    "Gpu/shaders/renderPN.vert"
    "Gpu/shaders/renderPN.frag"
    "Gpu/shaders/renderInstance.vert"
    "Simulation/shaders/treeBuildLevel.comp"
    "Simulation/shaders/treePrepareLevel.comp"
    "Simulation/shaders/treeSortAtoms.comp"
    "Simulation/shaders/averager.comp"
    "Simulation/shaders/enerGrad.comp"
    "Simulation/shaders/firstIntegral.comp"
    "Simulation/shaders/secondIntegral.comp"
    "Simulation/shaders/reduceMaxError.comp"
    "Simulation/shaders/reduceMaxAcceleration.comp"
    "Simulation/shaders/integrateVelocities.comp"
    "Simulation/shaders/wrapPositions.comp"
    "Simulation/shaders/updateInstances.comp"
)

set(SPIRV_FILES "")

# Header, die in mehrere Shader inkludiert werden. Aendert sich einer davon,
# muessen alle Shader neu uebersetzt werden; ohne diesen Eintrag wuerde ninja
# nur die .comp-Dateien betrachten und das neue Layout ignorieren.
set(SHADER_DEPENDS
    "${SHADER_SRC_DIR}/Simulation/Structures.h"
)

foreach(shader IN LISTS SHADER_NAMES)
    # Nur der Dateiname: Die Shader werden zur Laufzeit flach unter
    # build/shaders/<name>.spv gesucht (VulkanEngine::renderShaderDir()).
    # Mit dem vollen relativen Pfad landeten sie unter
    # build/shaders/Gpu/shaders/... und wuerden nicht gefunden.
    get_filename_component(shader_file "${shader}" NAME)
    set(out "${SHADER_OUT_DIR}/${shader_file}.spv")

    add_custom_command(
        OUTPUT "${out}"
        COMMAND ${SHADER_COMPILER} ${SHADER_COMPILE_ARGS}
                -I${SHADER_SRC_DIR}
                -o "${out}" "${SHADER_SRC_DIR}/${shader}"
        DEPENDS "${SHADER_SRC_DIR}/${shader}" ${SHADER_DEPENDS}
        COMMENT "${SHADER_COMPILER_NAME} ${shader}"
        VERBATIM
    )

    list(APPEND SPIRV_FILES "${out}")
endforeach()

# Executable
add_executable(${PROJECT_NAME}
    ${APP_SOURCES}
    ${APP_HEADERS}
    ${SPIRV_FILES}
)

# Die SPIR-V-Dateien liegen bereits in ${SHADER_OUT_DIR}, also neben der
# Binary. PipelineFactory liest sie zur Laufzeit von dort (std::ifstream); eine
# Einbettung in die Binary per qt_add_resources gibt es deshalb nicht mehr.
# Wer das Programm woanders startet, muss den shaders/-Ordner mitnehmen.

# --- Texturen ---------------------------------------------------------------
# Die Beispieltexturen liegen unter src/resources und werden neben die Binary
# kopiert. Der Renderer laedt sie zur Laufzeit ueber applicationDirPath().
# copy_if_different haengt an der Quelldatei: Aendert sich das Bild, wird es
# beim naechsten Build erneut kopiert.
set(RESOURCE_SRC_DIR "${SOURCE_DIR}/resources")
set(RESOURCE_OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/resources")
file(MAKE_DIRECTORY "${RESOURCE_OUT_DIR}")

file(GLOB RESOURCE_FILES CONFIGURE_DEPENDS "${RESOURCE_SRC_DIR}/*")

set(RESOURCE_OUTPUTS "")
foreach(resource IN LISTS RESOURCE_FILES)
    get_filename_component(name "${resource}" NAME)
    set(out "${RESOURCE_OUT_DIR}/${name}")

    add_custom_command(
        OUTPUT "${out}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${resource}" "${out}"
        DEPENDS "${resource}"
        COMMENT "Copying ${name}"
        VERBATIM
    )

    list(APPEND RESOURCE_OUTPUTS "${out}")
endforeach()

add_custom_target(copy_resources ALL DEPENDS ${RESOURCE_OUTPUTS})
add_dependencies(${PROJECT_NAME} copy_resources)

# --- Beispiel-Atomkonfiguration ---------------------------------------------
# Eine gleichverteilte Beispielkonfiguration (100096 Atome, mittlerer Abstand
# 100, Geschwindigkeit 0) wird im Build-Ordner erzeugt. Sie wird bewusst nicht
# automatisch geladen: Der Startzustand entsteht prozedural (rotierende
# Scheibe), die Datei dient zum Ausprobieren von File > Open.
set(DEFAULT_XYZ          "${CMAKE_CURRENT_BINARY_DIR}/default.xyz")
set(DEFAULT_XYZ_SCRIPT   "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate_default_atoms.py")

find_package(Python3 COMPONENTS Interpreter QUIET)

if(Python3_Interpreter_FOUND)
    add_custom_command(
        OUTPUT "${DEFAULT_XYZ}"
        COMMAND "${Python3_EXECUTABLE}" "${DEFAULT_XYZ_SCRIPT}" "${DEFAULT_XYZ}"
        DEPENDS "${DEFAULT_XYZ_SCRIPT}"
        COMMENT "Generating default atom configuration"
        VERBATIM
    )

    add_custom_target(default_atoms ALL DEPENDS "${DEFAULT_XYZ}")
    add_dependencies(${PROJECT_NAME} default_atoms)
else()
    message(WARNING
        "Python3 not found: ${DEFAULT_XYZ} must be created manually for the "
        "default simulation configuration."
    )
endif()

########################################################################################################################

# Metal backen #########################################################################################################
# Not implemted yet!
########################################################################################################################


# includes
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${VULKAN_INCLUDE_DIRS}
    ${STB_INCLUDE_DIR}
    ${GLM_INCLUDE_DIR}
)

# compile
target_compile_definitions(${PROJECT_NAME} PRIVATE
    $<$<CONFIG:Debug>:DEBUG>
    # M_PI, M_PI_4 & Co. sind unter MSVC nur mit diesem Schalter sichtbar.
    $<$<CXX_COMPILER_ID:MSVC>:_USE_MATH_DEFINES>
    $<$<CXX_COMPILER_ID:MSVC>:NOMINMAX>
    $<$<CXX_COMPILER_ID:MSVC>:WIN32_LEAN_AND_MEAN>
)

# Die Quelltexte sind UTF-8 (Umlaute in Kommentaren). Ohne diesen Schalter
# interpretiert MSVC sie in der System-Codepage und warnt bei jedem Vorkommen.
target_compile_options(${PROJECT_NAME} PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/utf-8>
)

# linking
set(PLATFORM_LIBS "")

if(NOT WIN32)
    # libatomic gibt es nur mit GCC/Clang; MSVC bringt die Atomics selbst mit.
    list(APPEND PLATFORM_LIBS OpenMP::OpenMP_CXX atomic)
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt6::Widgets
    Qt6::Gui
    Vulkan::Vulkan
    ${PLATFORM_LIBS}
)

# Unter Windows standardmaessig als GUI-Anwendung linken, damit beim Start kein
# Konsolenfenster erscheint. Fuer Diagnoseausgaben (Timing, Validierung) laesst
# sich das per -DVULKANQT_CONSOLE=ON abschalten.
option(VULKANQT_CONSOLE "Keep the console window on Windows" OFF)

if(WIN32 AND NOT VULKANQT_CONSOLE)
    set_target_properties(${PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE TRUE)

    # Qt bildet unter Windows WinMain auf main() ab. Je nach Qt-Version wird
    # das Entrypoint-Objekt bereits ueber Qt6::Core eingebunden; der
    # TARGET-Check haelt den Build auch mit Paketen ohne diesen Namen stabil.
    if(TARGET Qt6::EntryPointPrivate)
        target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::EntryPointPrivate)
    endif()
endif()
