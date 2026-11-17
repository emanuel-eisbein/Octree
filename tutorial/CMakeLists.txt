cmake_minimum_required(VERSION 3.24)

# Eigenständiges Beispielprojekt zu docs/vulkan-qt-tutorial.md (Kapitel 0-1.3).
# Bewusst getrennt vom Hauptprojekt im Wurzelverzeichnis:
#   cmake -S tutorial -B tutorial/build -G Ninja
#   cmake --build tutorial/build
#   ./tutorial/build/VulkanQt
#
# macOS: Vulkan laeuft dort ueber MoltenVK. Voraussetzung ist ein Qt-Build mit
# Vulkan-Unterstuetzung (z. B. Homebrew qtbase, nicht die offiziellen
# Installer-Binaries). Naeheres in docs/vulkan-qt-tutorial.md und README.md.
project(VulkanQt VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Gui)

# --- Vulkan-Backend ---------------------------------------------------------
# Auf Linux/Windows gibt es einen nativen Vulkan-Loader (libvulkan.so bzw.
# vulkan-1.dll). Auf macOS gibt es keinen nativen Vulkan-Treiber: MoltenVK
# uebersetzt die Vulkan-Aufrufe zur Laufzeit nach Metal. Ein eigener Loader ist
# dafuer nicht noetig - Qt kann MoltenVK direkt laden, wenn es den Pfad kennt.
# Genau den reichen wir als Kompilierdefinition an src/main.cpp weiter, das
# daraus QT_VULKAN_LIB setzt (siehe setupVulkanBackend()).
option(VULKAN_MOLTENVK
    "Vulkan on macOS via MoltenVK (Vulkan -> Metal)"
    ${APPLE}
)

if(VULKAN_MOLTENVK)
    # Suchreihenfolge: LunarG SDK (VULKAN_SDK), Homebrew auf Apple Silicon,
    # Homebrew auf Intel. Die Standardpfade von CMake werden zusaetzlich
    # durchsucht, PATH ebenfalls.
    set(VULKAN_SEARCH_DIRS
        "$ENV{VULKAN_SDK}"
        "/opt/homebrew"
        "/usr/local"
    )

    find_path(VULKAN_INCLUDE_DIR
        NAMES vulkan/vulkan.h
        HINTS ${VULKAN_SEARCH_DIRS}
        PATH_SUFFIXES include
    )

    find_library(MOLTENVK_LIBRARY
        NAMES MoltenVK
        HINTS ${VULKAN_SEARCH_DIRS}
        PATH_SUFFIXES lib
    )

    if(NOT VULKAN_INCLUDE_DIR OR NOT MOLTENVK_LIBRARY)
        message(FATAL_ERROR
            "VULKAN_MOLTENVK=ON, but the Vulkan headers and/or MoltenVK were not found.\n"
            "Install them with Homebrew:\n"
            "    brew install qtbase vulkan-headers molten-vk shaderc\n"
            "or install the LunarG Vulkan SDK and point VULKAN_SDK at it."
        )
    endif()

    message(STATUS "Vulkan backend: MoltenVK (${MOLTENVK_LIBRARY})")
    message(STATUS "Vulkan headers: ${VULKAN_INCLUDE_DIR}")

    # Bewusst nicht gegen MoltenVK linken: Qt laedt die Bibliothek zur
    # Laufzeit. Wir brauchen sie hier nur fuer die Header und den Pfad.
    set(VULKAN_INCLUDE_DIRS "${VULKAN_INCLUDE_DIR}")
else()
    find_package(Vulkan REQUIRED)
    set(VULKAN_INCLUDE_DIRS "${Vulkan_INCLUDE_DIRS}")
endif()

# --- Shader-Kompilierung: GLSL -> SPIR-V ------------------------------------
# Bevorzugt glslc (Teil von shaderc und des LunarG SDK). Fehlt es - z. B. weil
# Homebrew's molten-vk-Formel keinen Compiler mitbringt -, nehmen wir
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
            "Install shaderc (glslc) or glslang (glslangValidator), e.g.\n"
            "    brew install shaderc\n"
            "or install the LunarG Vulkan SDK."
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
)

if(VULKAN_MOLTENVK)
    # Der Pfad wird in main.cpp zu QT_VULKAN_LIB. Die Anfuehrungszeichen sind
    # Teil der Definition, damit der Compiler einen String-Literal sieht.
    target_compile_definitions(${PROJECT_NAME} PRIVATE
        "VULKAN_MOLTENVK_LIBRARY=\"${MOLTENVK_LIBRARY}\""
    )
else()
    target_link_libraries(${PROJECT_NAME} PRIVATE Vulkan::Vulkan)
endif()
