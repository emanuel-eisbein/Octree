# Vulkan mit Qt 6 – ein Einstieg für Metal-Umsteiger

Dieses Tutorial ist der deutschsprachige Gegenentwurf zum englischen
[Metal Tutorial](https://metaltutorial.com/). Es folgt derselben Lernkurve
(Setup → Fenster → Dreieck → Texturen → 3D), verwendet aber statt
Metal/metal-cpp/Xcode die Kombination **Vulkan + Qt 6**. Beim Bauen und Testen
kam Linux mit Mesa/RADV zum Einsatz.

Alle Texte hier sind eigenständig geschrieben; als Inspiration für Reihenfolge
und Themen dienen ausschließlich das öffentliche Curriculum und die
allgemeinen Konzepte der Grafikprogrammierung.

---

## Inhalt

1. [Worum es geht](#worum-es-geht)
2. [Metal → Vulkan/Qt: die Übersetzungstabelle](#metal--vulkanqt-die-übersetzungstabelle)
3. [Kapitel 0: Setup](#kapitel-0-setup)
4. [Kapitel 1.1: Ein Fenster, in dem Vulkan zeichnet](#kapitel-11-ein-fenster-in-dem-vulkan-zeichnet)
5. [Kapitel 1.2: Das Dreieck](#kapitel-12-das-dreieck)
6. [Kapitel 1.2.5: Indiziertes Zeichnen – Dreieck und Viereck](#kapitel-125-indiziertes-zeichnen--dreieck-und-viereck)
7. [Kapitel 1.3: Texturen](#kapitel-13-texturen)
8. [Kapitel 2: Ab in die dritte Dimension (Bauplan)](#kapitel-2-ab-in-die-dritte-dimension-bauplan)
9. [Kapitel 3: Compute-Shader (Bauplan)](#kapitel-3-compute-shader-bauplan)
10. [Kapitel 4: Compute in der Praxis – Push-Constants und Dispatch-Architektur](#kapitel-4-compute-in-der-praxis--push-constants-und-dispatch-architektur)
11. [Anhang: Resize, Farbraum, Fehlersuche](#anhang-resize-farbraum-fehlersuche)

**Status:** Kapitel 0–1.3 sind vollständig implementiert und auf diesem System
(AMD Radeon, RADV/Mesa) gebaut, gestartet und per Screenshot geprüft – inklusive
Resize und ohne Warnungen des Vulkan-Validation-Layers. Kapitel 2 und 3 sind
bewusst als Bauplan formuliert: Sie beschreiben die nächsten Schritte, ohne
Code zu behaupten, der nicht verifiziert wurde. Kapitel 4.1 beschreibt das
implementierte Push-Constant-Layout der Simulation. Der Dispatch-Boilerplate
aus 4.2 ist inzwischen in `Gpu::ComputeContext` gekapselt; das Bündeln mehrerer
Dispatches pro Command-Buffer ist dort noch ein Plan.

Der lauffähige Stand dieses Tutorials liegt im Unterverzeichnis
[`tutorial/`](../tutorial/README.md) – als eigenständiges CMake-Projekt, getrennt
von der Anwendung im Wurzelverzeichnis. Alle Codeblöcke unten lassen sich dort
1:1 nachvollziehen.

---

## Worum es geht

Das Original-Tutorial beginnt bei Null: ein Fenster, ein Dreieck, eine Textur.
Genau das ist auch hier das Ziel. Der wesentliche Unterschied liegt darin,
**wer die langweilige Verwaltung übernimmt**:

| Aufgabe | Metal-Tutorial | hier |
| --- | --- | --- |
| Fenster | GLFW | `QMainWindow` / `QWidget` |
| Vulkan-Instanz | – | `QVulkanInstance` (in `main.cpp`) |
| Surface, Swapchain, Present | CAMetalLayer von GLFW | `QVulkanWindow` |
| Command-Buffer, Fences, Semaphores | selbst | `QVulkanWindow` pro Frame |
| Renderpass, Framebuffer, MSAA-Auflösung | `MTLRenderPassDescriptor` | `QVulkanWindow::defaultRenderPass()` |
| Shader | Metal Shading Language | GLSL → SPIR-V (`glslc`) |

Das ist keine Abkürzung, die einem später im Weg steht: Alles, was man für
eigene Renderer wirklich wissen muss – Pipelines, Buffer, Descriptors,
Barriers –, macht man weiterhin selbst. Man schreibt nur nicht bei jedem
Projekt neu, wie man ein Fenster mit einem Swapchain verbindet.

Voraussetzungen:

- Linux mit Vulkan-Treiber (AMD/Mesa, NVIDIA oder Intel; Software-Rendering
  via `lavapipe` funktioniert für die ersten Kapitel ebenfalls)
- Qt 6 (getestet mit 6.8) inklusive `Widgets` und `Gui`
- Vulkan-Loader + Header (`libvulkan-dev`)
- `glslc` (aus `glslang-tools`/`shaderc`) zum Übersetzen der Shader;
  `glslangValidator` wird als Fallback ebenfalls akzeptiert
- optional: `vulkan-validationlayers` und `vulkan-tools` (`vulkaninfo`)

```bash
sudo apt install build-essential cmake ninja-build \
                 qt6-base-dev libvulkan-dev \
                 glslang-tools vulkan-validationlayers vulkan-tools
```

Qt 6 bringt **kein** Shader-Tooling mit, sofern `qt6-shadertools` nicht
installiert ist. Wir kompilieren GLSL deshalb direkt mit `glslc`. Wer
`qsb`/Qt Shader Tools zur Hand hat, kann später darauf umsteigen – die
SPIR-V-Dateien sind identisch.

---

## Metal → Vulkan/Qt: die Übersetzungstabelle

Wenn man vom Metal-Tutorial kommt, hilft diese Zuordnung am meisten:

| Metal | Vulkan | Qt-Ansprechpartner |
| --- | --- | --- |
| `MTLDevice` | `VkInstance` + `VkPhysicalDevice` | `QVulkanInstance` |
| `MTLCommandQueue` | `VkQueue` | `QVulkanWindow::graphicsQueue()` |
| `MTLCommandBuffer` | `VkCommandBuffer` | `QVulkanWindow::currentCommandBuffer()` |
| `MTLRenderCommandEncoder` | `VkRenderPass` + `vkCmdBeginRenderPass` | `QVulkanWindow::defaultRenderPass()` |
| `MTLRenderPipelineState` | `VkPipeline` | selbst bauen |
| `MTLBuffer` | `VkBuffer` + `VkDeviceMemory` | selbst bauen |
| `MTLTexture` + `MTLSamplerState` | `VkImage` + `VkImageView` + `VkSampler` | selbst bauen |
| `setVertexBytes` | Push Constants oder UBO | `VkPipelineLayout` |
| `MTLBlitCommandEncoder` | `vkCmdCopyBufferToImage` | selbst bauen |
| `presentDrawable` | `vkQueuePresentKHR` | `QVulkanWindow::frameReady()` |
| `MTKTextureLoader` | `QImage` + Staging-Buffer | `QImage` |
| MSL | GLSL/SPIR-V | `glslc` |
| ARC / `NS::TransferPtr` | RAII-Klassen in C++ | eigene `Buffer`-Structs |

Zwei Eigenheiten von `QVulkanWindow`, die anfangs überraschen:

1. **Es gibt genau einen Frame pro Aufruf von `startNextFrame()`.** Der
   Renderer zeichnet, ruft am Ende `frameReady()` und bekommt beim nächsten
   Frame einen frischen Command-Buffer. Synchronisation (Fences, Semaphores,
   Image-Layout des Swapchain-Images) ist bereits erledigt.
2. **Swapchain-Neuaufbau ist Chefsache.** Bei einem Resize darf man *nicht*
   selbst Frames aufnehmen oder die Swapchain neu bauen. Es reicht,
   `requestUpdate()` anzustoßen; alles Weitere passiert beim nächsten Frame.

---

## Kapitel 0: Setup

### Projektstruktur

Die Aufteilung trennt GUI und GPU klar:

```
vulkanQtTutorial/
├── CMakeLists.txt               # Hauptanwendung (Clear-Renderer)
├── docs/
│   └── vulkan-qt-tutorial.md    # dieses Tutorial
├── tutorial/                    # vollständiger Stand Kapitel 0–1.3
│   ├── CMakeLists.txt
│   └── src/
│       ├── main.cpp             # QVulkanInstance + QApplication
│       ├── Gui/
│       │   ├── MainWindow.h/.cpp
│       │   └── GpuView.h/.cpp
│       └── Gpu/
│           ├── VulkanWindow.h/.cpp
│           ├── VulkanRenderer.h/.cpp
│           └── shaders/
│               ├── triangle.vert
│               └── triangle.frag
└── build/
```

Die Pfade in den Codeblöcken unten sind relativ zu `tutorial/`.

### CMake

Zwei Dinge kommen gegenüber einem reinen Qt-Projekt dazu: Vulkan einbinden
(Header und Loader) und GLSL zur Build-Zeit nach SPIR-V übersetzen. Die
`.spv`-Dateien landen danach per `qt_add_resources()` in der Binary – die
Anwendung muss also keine Shader-Dateien neben dem Executable mit sich
herumtragen.

```cmake
cmake_minimum_required(VERSION 3.24)
project(VulkanQt VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)   # für clangd/IntelliSense
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Gui)

# --- Vulkan-Backend ---------------------------------------------------------
# Qt bringt keinen eigenen Loader mit: Header und libvulkan kommen aus dem
# Vulkan-SDK des Systems, find_package liefert beides. Zur Laufzeit laedt Qt
# den Loader (unter Windows vulkan-1.dll).
find_package(Vulkan REQUIRED)
set(VULKAN_INCLUDE_DIRS "${Vulkan_INCLUDE_DIRS}")

# --- Shader: GLSL -> SPIR-V -------------------------------------------------
# glslc kommt mit shaderc bzw. dem LunarG SDK. Fehlt es, tut es
# glslangValidator genauso.
find_program(GLSLC NAMES glslc)
if(GLSLC)
    set(SHADER_COMPILER "${GLSLC}")
    set(SHADER_COMPILE_ARGS --target-env=vulkan1.2 -O)
    set(SHADER_COMPILER_NAME "glslc")
else()
    find_program(GLSLANG_VALIDATOR NAMES glslangValidator)
    if(NOT GLSLANG_VALIDATOR)
        message(FATAL_ERROR
            "No GLSL compiler found. Install shaderc (glslc) or glslang\n"
            "(glslangValidator), or the LunarG SDK."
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
        COMMAND ${SHADER_COMPILER} ${SHADER_COMPILE_ARGS}
                -o "${out}" "${SHADER_SRC_DIR}/${shader}"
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
```

Bauen und starten (im Verzeichnis `tutorial/`):

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/VulkanQt
```

`find_package(Vulkan REQUIRED)` setzt `Vulkan::Vulkan` (Loader) und
`Vulkan_INCLUDE_DIRS`. Gegen den Loader wird gelinkt; die Implementierung
dahinter (Mesa/RADV, NVIDIA, Intel, lavapipe …) wählt der Loader zur Laufzeit
anhand der installierten ICDs. Deshalb braucht der Code dafür keine
Sonderfälle.

**Wichtig:** `--target-env` muss zur Vulkan-API-Version passen, die die
Instanz anfordert. Wir setzen beides auf 1.2 (siehe Kapitel 1.1). Bei
`--target-env=vulkan1.0` erzeugt `glslc` SPIR-V 1.0; bei `vulkan1.2` SPIR-V 1.5.
`glslangValidator` verhält sich genauso (geprüft: `version 0x010500`).
Passt es nicht, meldet die Validierung
`Invalid SPIR-V binary version 1.5 for target environment SPIR-V 1.0`.

---

## Kapitel 1.1: Ein Fenster, in dem Vulkan zeichnet

### Die Instance gehört dem Programm, nicht dem Fenster

`QVulkanInstance` muss alle Fenster überleben. Deshalb legen wir sie in
`main.cpp` **vor** dem Hauptfenster als Stack-Objekt an – dadurch wird sie
nach dem Fenster zerstört.

```cpp
#include "Gui/MainWindow.h"

#include <QApplication>
#include <QVulkanInstance>
#include <QtGui/qtguiglobal.h>

// Qt ohne Vulkan-Support bricht hier mit einer klaren Meldung ab statt mit
// "unbekannter Typ" irgendwo im Code.
#if !QT_CONFIG(vulkan)
#  error "This Qt build has no Vulkan support. Use a Qt build with Vulkan enabled."
#endif

int main(int argc, char* argv[])
{
#if defined(Q_OS_LINUX)
    // Wayland kann fremde Oberflächen nicht einbetten
    // (QWidget::createWindowContainer) -> über X11/XWayland laufen.
    qputenv("QT_QPA_PLATFORM", "xcb");
#endif

    QApplication app(argc, argv);

    QVulkanInstance instance;
    instance.setApiVersion(QVersionNumber(1, 2));   // muss zu --target-env passen

    // Validation Layer nur aktivieren, wenn er installiert ist.
    if (instance.supportedLayers().contains(QByteArrayLiteral("VK_LAYER_KHRONOS_validation")))
        instance.setLayers({ QByteArrayLiteral("VK_LAYER_KHRONOS_validation") });

    if (!instance.create())
        qFatal("Could not create the Vulkan instance (error %d)", int(instance.errorCode()));

    Gui::MainWindow window(&instance);
    window.show();

    return app.exec();
}
```

Der Validation Layer ist beim Lernen Gold wert: Er prüft fast jede
`Vk…`-Struktur gegen die Spezifikation und nennt die verletzte Regel samt
Link. In Release-Builds schaltet man ihn ab (`QT_NO_DEBUG` oder einfach die
`setLayers`-Zeile weglassen).

### Die `QVulkanWindow`-Subklasse

`QVulkanWindow` ist ein `QWindow` – also ein **natives** Fenster, kein Widget.
Die Subklasse liefert nur den Renderer und stößt beim Resize den nächsten
Frame an:

```cpp
// src/Gpu/VulkanWindow.h
#pragma once

#include <QVulkanWindow>

namespace Gpu {

class VulkanWindow : public QVulkanWindow
{
    public:
        VulkanWindow();

    protected:
        QVulkanWindowRenderer* createRenderer() override;
        void resizeEvent(QResizeEvent* event) override;
};

} // namespace Gpu
```

```cpp
// src/Gpu/VulkanWindow.cpp
#include "VulkanWindow.h"
#include "Gpu/VulkanRenderer.h"

using namespace Gpu;

VulkanWindow::VulkanWindow()
{
}

QVulkanWindowRenderer* VulkanWindow::createRenderer()
{
    return new VulkanRenderer(this);
}

void VulkanWindow::resizeEvent(QResizeEvent* event)
{
    // Swapchain bewusst NICHT hier neu bauen: QVulkanWindow erledigt das beim
    // Start des nächsten Frames, wenn swapChainImageSize() nicht mehr passt.
    // Hier nur den Frame sofort anstoßen, damit beim Ziehen kein altes Bild
    // stehen bleibt.
    QVulkanWindow::resizeEvent(event);
    requestUpdate();
}
```

Wer hier eine eigene Swapchain-Verwaltung einbaut, bekommt genau die
Resize-Artefakte (schwarze Ränder, eingefrorenes Bild, Absturz beim
Minimieren), die man aus vielen Vulkan-Beispielen kennt. `QVulkanWindow`
macht das bereits richtig.

### Das Widget, das das native Fenster einbettet

Ein `QWindow` kann nicht in ein Layout gehängt werden. Dafür gibt es
`QWidget::createWindowContainer()`. Nach außen ist `GpuView` dann ein ganz
normales Widget:

```cpp
// src/Gui/GpuView.cpp
#include "GpuView.h"
#include "Gpu/VulkanWindow.h"

#include <QPalette>
#include <QVBoxLayout>
#include <QVulkanInstance>

using namespace Gui;

GpuView::GpuView(QVulkanInstance* instance, QWidget* parent) : QWidget(parent)
{
    Q_ASSERT(instance);

    auto* vulkanWindow = new Gpu::VulkanWindow;
    vulkanWindow->setVulkanInstance(instance);
    mVulkanWindow = vulkanWindow;

    // Der Container steuert Geometrie und Sichtbarkeit des QWindow.
    auto* container = QWidget::createWindowContainer(vulkanWindow, this);
    container->setMinimumSize(320, 240);
    container->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    // Ohne Focus-Policy bekommt das native Fenster keine Tastatur-Events.
    container->setFocusPolicy(Qt::StrongFocus);

    // Start ohne Aufblitzen: Container-Hintergrund = Clear-Farbe des Renderers.
    container->setAutoFillBackground(true);
    QPalette palette = container->palette();
    palette.setColor(QPalette::Window, QColor(0x29, 0x2A, 0x30));
    container->setPalette(palette);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(container);
}
```

Der Palette-Trick verhindert ein kurzes Aufblitzen einer andersfarbigen Fläche,
bevor der erste Vulkan-Frame da ist. Die Farbe muss deshalb exakt der
Clear-Farbe entsprechen.

### Der erste Renderer: nur leeren

```cpp
// src/Gpu/VulkanRenderer.h
#pragma once

#include <QVulkanWindow>

namespace Gpu {

class VulkanRenderer : public QVulkanWindowRenderer
{
    public:
        explicit VulkanRenderer(QVulkanWindow* window);

        void initResources() override;
        void releaseResources() override;
        void startNextFrame() override;

    private:
        QVulkanWindow* m_window = nullptr;
        QVulkanDeviceFunctions* m_deviceFunctions = nullptr;
};

} // namespace Gpu
```

```cpp
// src/Gpu/VulkanRenderer.cpp
#include "VulkanRenderer.h"

#include <QSize>
#include <QVulkanDeviceFunctions>
#include <QVulkanInstance>

using namespace Gpu;

namespace {

// Lineare Werte zu sRGB #292A30 - die Swapchain ist *_SRGB, also muss der
// Shader/Clear linear rechnen (Details im Anhang).
constexpr float kClearColor[4] = { 0.0223f, 0.0234f, 0.0295f, 1.0f };

} // namespace

VulkanRenderer::VulkanRenderer(QVulkanWindow* window) : m_window(window)
{
}

void VulkanRenderer::initResources()
{
    m_deviceFunctions = m_window->vulkanInstance()->deviceFunctions(m_window->device());
}

void VulkanRenderer::releaseResources()
{
    m_deviceFunctions = nullptr;
}

void VulkanRenderer::startNextFrame()
{
    const QSize size = m_window->swapChainImageSize();
    VkCommandBuffer commandBuffer = m_window->currentCommandBuffer();

    VkClearValue clearValues[2] = {};
    clearValues[0].color = {{ kClearColor[0], kClearColor[1], kClearColor[2], kClearColor[3] }};
    clearValues[1].depthStencil = { 1.0f, 0 };

    VkRenderPassBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    beginInfo.renderPass = m_window->defaultRenderPass();
    beginInfo.framebuffer = m_window->currentFramebuffer();
    beginInfo.renderArea.extent = { uint32_t(size.width()), uint32_t(size.height()) };
    // Der Default-Renderpass hat MSAA: Farbe + Resolve + Tiefe = 3 Anhänge,
    // ohne MSAA nur Farbe + Tiefe = 2.
    beginInfo.clearValueCount = m_window->sampleCountFlagBits() > VK_SAMPLE_COUNT_1_BIT ? 3 : 2;
    beginInfo.pClearValues = clearValues;

    m_deviceFunctions->vkCmdBeginRenderPass(commandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);
    m_deviceFunctions->vkCmdEndRenderPass(commandBuffer);

    m_window->frameReady();   // Present anstoßen
}
```

`initResources()` läuft, sobald Gerät und Swapchain bereit sind;
`releaseResources()` bevor Gerät/Swapchain abgebaut werden. Alles, was an
Vulkan-Objekten erzeugt wird, gehört in dieses Paar – dann klappt es auch mit
Minimieren/Wiederherstellen und sauberem Beenden.

---

## Kapitel 1.2: Das Dreieck

Jetzt kommt der Teil, der in Metal ein `MTLRenderPipelineState` und ein paar
Buffer wäre – in Vulkan sind es mehr Strukturen, aber jede hat eine klare
Aufgabe.

### Die Shader

`triangle.vert` – Position kommt als Attribut, Ausgabe geht nach
`gl_Position`:

```glsl
#version 450

layout(location = 0) in vec3 aPosition;

void main()
{
    gl_Position = vec4(aPosition, 1.0);
}
```

`triangle.frag` – konstante Farbe. Weil die Swapchain ein `*_SRGB`-Format hat,
wird die gewünschte sRGB-Farbe vorher nach linear umgerechnet:

```glsl
#version 450

layout(location = 0) out vec4 fragColor;

vec3 srgbToLinear(vec3 c)
{
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

void main()
{
    const vec3 color = vec3(182.0, 240.0, 228.0) / 255.0;   // #B6F0E4
    fragColor = vec4(srgbToLinear(color), 1.0);
}
```

Warum der Umweg? Vulkan schreibt bei einem `_SRGB`-Swapchain-Format die
Shader-Ausgabe als *linear* interpretierte Werte und kodiert sie beim
Schreiben nach sRGB. Schreibt man die sRGB-Werte direkt, kommt die Farbe zu
hell heraus. Clear-Werte sind ebenfalls linear.

### Speichertypen richtig auswählen

Vulkan kennt zwei Ebenen: **Heaps** (der tatsächliche physische Speicher,
z. B. VRAM oder ein Host-Heap über PCIe) und **Speichertypen** innerhalb dieser
Heaps. Jeder Typ trägt Flags, die sagen, wer darauf zugreifen darf und wie
schnell das ist. `vkGetBufferMemoryRequirements()` liefert in `typeBits`, welche
Typen für eine konkrete Ressource überhaupt zulässig sind – daraus wählt man
den passenden aus.

#### Die Flags im Überblick

| Flag | Bedeutung | Typischer Einsatz |
| --- | --- | --- |
| `DEVICE_LOCAL_BIT` | liegt auf der GPU (VRAM), schnellste Anbindung für die GPU; ob die CPU mappen darf, sagt `HOST_VISIBLE` | Texturen, Vertex-/Index-/Uniform-Buffer, die die GPU liest |
| `HOST_VISIBLE_BIT` | CPU darf den Speicher mappen (`vkMapMemory`) | Upload, Readback, Daten, die pro Frame von der CPU kommen |
| `HOST_COHERENT_BIT` | CPU-Schreiben sind ohne `vkFlushMappedMemoryRanges()` für die GPU sichtbar | fast immer zusammen mit `HOST_VISIBLE` |
| `HOST_CACHED_BIT` | CPU liest über den Cache (schnell); Schreiben brauchen ggf. einen Flush | Readback von Ergebnissen |
| `LAZILY_ALLOCATED_BIT` | Speicher wird erst bei Bedarf belegt (mobile/tiled) | auf dem Desktop selten |
| `PROTECTED_BIT` | geschützter Inhalt (DRM/Video) | Spezialfall |
| `DEVICE_COHERENT_BIT_AMD` | Herstellerspezifisch: GPU-kohärent | nur mit aktiviertem Feature zulässig – für uns tabu |
| `DEVICE_UNCACHED_BIT_AMD` | Herstellerspezifisch: ungecachter Zugriff | Spezialfall |

Die drei wichtigen Kombinationen:

| Ziel | Flags |
| --- | --- |
| **Schnell, nur GPU** | `DEVICE_LOCAL_BIT` (ohne `HOST_VISIBLE_BIT`) |
| **Upload/Staging** | `HOST_VISIBLE_BIT \| HOST_COHERENT_BIT` |
| **Readback** | `HOST_VISIBLE_BIT \| HOST_CACHED_BIT` (+ Flush/Invalidate) |

Auf integrierten GPUs (und mit Resizable BAR) kann derselbe Typ **beides**
sein: `DEVICE_LOCAL | HOST_VISIBLE`. Dann darf man direkt schreiben, ohne
Staging – auf einer diskreten Karte ist der host-sichtbare Heap dagegen über
PCIe angebunden und deutlich langsamer als VRAM.

Die Indizes sind treiberabhängig. Weder „Typ 0 ist VRAM” noch „Typ 10 ist
host-visible” sind garantiert – deshalb prüft man Flags, nicht Nummern. Zum
Nachsehen eignet sich `vulkaninfo` (Abschnitt „Memory Heaps/Types”) oder eine
kurze Debug-Ausgabe (Include: `<QDebug>`):

```cpp
for (uint32_t i = 0; i < m_memoryProperties.memoryTypeCount; ++i)
{
    const VkMemoryType& type = m_memoryProperties.memoryTypes[i];
    const VkMemoryHeap& heap = m_memoryProperties.memoryHeaps[type.heapIndex];
    qDebug("Typ %2u: flags=0x%03x heap=%u (%s, %llu MiB)", i, type.propertyFlags,
           type.heapIndex,
           (heap.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) ? "device-local" : "host",
           static_cast<unsigned long long>(heap.size / (1024 * 1024)));
}
```

Auf einer AMD RX 6900 XT (RADV) sieht die Ausgabe auszugsweise so aus
(Indizes sind treiberabhängig!):

```
Typ  0: flags=0x001 heap=0 (device-local, 16128 MiB)   -> reines VRAM, schnell
Typ  2: flags=0x006 heap=1 (host,         32063 MiB)   -> HOST_VISIBLE|HOST_COHERENT: Staging
Typ 10: flags=0x0ce heap=1 (host,         32063 MiB)   -> zusätzlich DEVICE_COHERENT_AMD
```

Genau dieser Typ 10 ist es, den `hostVisibleMemoryIndex()` hier liefert – und
der ohne aktiviertes AMD-Feature nicht benutzt werden darf. Unser
`findMemoryType()` nimmt für `DEVICE_LOCAL` den Typ 0 (VRAM) und für Staging
den Typ 2 (ohne AMD-Flags).

#### Warum nicht einfach `hostVisibleMemoryIndex()`?

`QVulkanWindow` bietet `hostVisibleMemoryIndex()`, aber der gewählte Typ kann
auf AMD die Property `VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD` tragen. Ohne
aktiviertes `deviceCoherentMemory`-Feature ist die Nutzung unzulässig, und die
Validierung beschwert sich:

```
vkAllocateMemory(): pAllocateInfo->memoryTypeIndex 10 includes the
VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD memory property ...
```

Dazu kommt: Der Typ ist host-sichtbar, also nicht der schnellste Speicher für
Daten, die sich nie ändern. Wir suchen den Typ deshalb selbst – mit einer
kleinen Hilfsfunktion. Dafür braucht man die Speicher-Eigenschaften des
Physical Device. `QVulkanWindow` gibt das Gerät nicht heraus, also holen wir es
uns über die Instance; Qt verwendet standardmäßig das erste Gerät:

```cpp
void VulkanRenderer::queryMemoryProperties()
{
    if (m_memoryPropertiesQueried)
        return;

    QVulkanInstance* instance = m_window->vulkanInstance();
    QVulkanFunctions* instanceFunctions = instance->functions();

    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    uint32_t deviceCount = 0;
    if (instanceFunctions->vkEnumeratePhysicalDevices(instance->vkInstance(), &deviceCount, nullptr) == VK_SUCCESS
        && deviceCount > 0)
    {
        std::vector<VkPhysicalDevice> devices(deviceCount);
        if (instanceFunctions->vkEnumeratePhysicalDevices(instance->vkInstance(), &deviceCount, devices.data()) == VK_SUCCESS)
            physicalDevice = devices.front();
    }

    if (physicalDevice != VK_NULL_HANDLE)
        instanceFunctions->vkGetPhysicalDeviceMemoryProperties(physicalDevice, &m_memoryProperties);
    else
        qWarning("No physical device found - memory types are left empty");

    m_memoryPropertiesQueried = true;
}

std::optional<uint32_t> VulkanRenderer::findMemoryType(uint32_t typeBits,
                                                      VkMemoryPropertyFlags required,
                                                      VkMemoryPropertyFlags forbidden)
{
    for (uint32_t i = 0; i < m_memoryProperties.memoryTypeCount; ++i)
    {
        const VkMemoryPropertyFlags flags = m_memoryProperties.memoryTypes[i].propertyFlags;
        if ((typeBits & (1u << i)) != 0
            && (flags & required) == required
            && (flags & forbidden) == 0)
            return i;
    }

    return std::nullopt;
}
```

`required` ist ein Mindest-Satz (alle Flags müssen gesetzt sein), `forbidden`
schließt Typen aus. Wer `setPhysicalDeviceIndex()` benutzt, muss den Index hier
entsprechend mitziehen.

**Warum `std::optional` statt `return 0`?** Fehlt ein passender Typ, ist `0`
kein harmloser Ersatz: Index 0 muss nicht in `typeBits` stehen und darf dann
gar nicht für diese Ressource verwendet werden. `vkAllocateMemory()` lehnt das
entweder ab oder – schlimmer – die Validierung meldet es erst später an ganz
anderer Stelle. `std::optional` macht den Fehlerfall Teil des Rückgabetyps, und
weil sich ein `std::optional<uint32_t>` nicht stillschweigend in einen
`uint32_t` umwandeln lässt, fällt das Vergessen bereits beim Kompilieren auf:

```cpp
// allocateInfo.memoryTypeIndex = memoryIndex;   // Fehler: optional -> uint32_t
allocateInfo.memoryTypeIndex = *memoryIndex;     // nur nach der Prüfung
```

Der Aufrufer muss also entscheiden. In diesem Projekt ist ein fehlender
Speichertyp ein Abbruchgrund – ohne Speicher keine Ressource:

```cpp
const std::optional<uint32_t> memoryIndex = findMemoryType(requirements.memoryTypeBits,
                                                           memoryProperties,
                                                           VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD);
if (!memoryIndex.has_value())
    qFatal("No matching memory type (typeBits=0x%x, required=0x%x)",
           requirements.memoryTypeBits, unsigned(memoryProperties));

allocateInfo.memoryTypeIndex = *memoryIndex;
```

`qFatal()` beendet das Programm mit einer klaren Meldung. Für eine Anwendung,
die ohne den Buffer nicht zeichnen kann, ist das ehrlicher als ein späterer
Validierungsfehler oder ein zufällig funktionierender Index.

Im Header kommt `#include <optional>` dazu; der Rückgabetyp der Deklaration
lautet genauso `std::optional<uint32_t>`.

#### Schneller GPU-Speicher für das Dreieck

Der einfache Weg – Vertex-Daten host-sichtbar ablegen – funktioniert, lässt
die GPU aber bei jedem Draw über PCIe lesen. Für Daten, die sich nicht ändern,
ist das verschenkte Bandbreite. Besser: einmal über einen Staging-Buffer in
`DEVICE_LOCAL`-Speicher kopieren und danach nur noch von dort zeichnen.

```cpp
void VulkanRenderer::createVertexBuffer()
{
    // 1. Staging: host-sichtbar, nur als Zwischenstation.
    Buffer staging;
    createBuffer(sizeof(kTriangle), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                 &staging, kTriangle, sizeof(kTriangle));

    // 2. Ziel: schneller Device-Speicher (VRAM), nur für die GPU.
    m_vertexBuffer = {};
    createBuffer(sizeof(kTriangle),
                 VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &m_vertexBuffer);

    // 3. Kopieren und Staging wieder freigeben.
    copyBuffer(staging.buffer, m_vertexBuffer.buffer, sizeof(kTriangle));
    destroyBuffer(&staging);
}
```

Wichtig sind die Usage-Flags: Der Ziel-Buffer braucht zusätzlich
`VK_BUFFER_USAGE_TRANSFER_DST_BIT`, sonst darf nicht hineinkopiert werden.

Die Kopie läuft über einen einmaligen Command-Buffer. Der Barrier danach macht
die geschriebenen Daten für den Vertex-Fetch sichtbar:

```cpp
void VulkanRenderer::copyBuffer(VkBuffer source, VkBuffer destination, VkDeviceSize size)
{
    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = m_window->graphicsCommandPool();
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    m_deviceFunctions->vkAllocateCommandBuffers(m_device, &allocInfo, &commandBuffer);

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;   // nur einmal nutzen
    m_deviceFunctions->vkBeginCommandBuffer(commandBuffer, &beginInfo);

    VkBufferCopy region = {};
    region.size = size;
    m_deviceFunctions->vkCmdCopyBuffer(commandBuffer, source, destination, 1, &region);

    // Kopie -> Vertex-Fetch: Verfügbarkeit + Sichtbarkeit sicherstellen.
    VkBufferMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = destination;
    barrier.offset = 0;
    barrier.size = size;
    m_deviceFunctions->vkCmdPipelineBarrier(commandBuffer,
                                            VK_PIPELINE_STAGE_TRANSFER_BIT,
                                            VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                                            0, 0, nullptr, 1, &barrier, 0, nullptr);

    m_deviceFunctions->vkEndCommandBuffer(commandBuffer);

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    m_deviceFunctions->vkQueueSubmit(m_window->graphicsQueue(), 1, &submitInfo, VK_NULL_HANDLE);
    m_deviceFunctions->vkQueueWaitIdle(m_window->graphicsQueue());   // einmalig beim Start ok

    m_deviceFunctions->vkFreeCommandBuffers(m_device, m_window->graphicsCommandPool(), 1, &commandBuffer);
}
```

Im Header kommt die Deklaration dazu:

```cpp
void copyBuffer(VkBuffer source, VkBuffer destination, VkDeviceSize size);
```

Dasselbe Muster gilt für den Index-Buffer (Kapitel 1.3) und für Texturen
(`vkCmdCopyBufferToImage`, dort mit Bild-Layout-Übergängen). `vkQueueWaitIdle`
ist beim einmaligen Upload während `initResources()` vertretbar; für Uploads
mitten im Frame nimmt man Fences.

Für Daten, die sich **jeden Frame** ändern (MVP-Matrix, Lichtparameter), lohnt
der Umweg nicht: Sie bleiben in host-sichtbarem, kohärentem Speicher (oder
werden als Push Constants übergeben). Das Muster lautet also:

- **statisch** → einmal per Staging nach `DEVICE_LOCAL`
- **pro Frame, klein** → host-visible/coherent oder Push Constants
- **Readback** → host-visible + `HOST_CACHED`, danach `vkInvalidateMappedMemoryRanges`

### Buffer anlegen

`createBuffer()` ist der gemeinsame Helfer für alle Buffer. Er bekommt die
gewünschten Speicher-Flags übergeben und sucht sich den Typ selbst – so legt
derselbe Code host-sichtbare Staging-Buffer und Device-lokale Ziel-Buffer an.

```cpp
void VulkanRenderer::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                  VkMemoryPropertyFlags memoryProperties, Buffer* out,
                                  const void* data, VkDeviceSize dataSize)
{
    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    m_deviceFunctions->vkCreateBuffer(m_device, &bufferInfo, nullptr, &out->buffer);

    VkMemoryRequirements requirements = {};
    m_deviceFunctions->vkGetBufferMemoryRequirements(m_device, out->buffer, &requirements);

    // DEVICE_COHERENT (AMD) ausschließen, siehe oben.
    const std::optional<uint32_t> memoryIndex = findMemoryType(requirements.memoryTypeBits,
                                                               memoryProperties,
                                                               VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD);
    if (!memoryIndex.has_value())
        qFatal("No matching memory type (typeBits=0x%x, required=0x%x)",
               requirements.memoryTypeBits, unsigned(memoryProperties));

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.allocationSize = requirements.size;
    allocateInfo.memoryTypeIndex = *memoryIndex;
    m_deviceFunctions->vkAllocateMemory(m_device, &allocateInfo, nullptr, &out->memory);
    m_deviceFunctions->vkBindBufferMemory(m_device, out->buffer, out->memory, 0);

    if (data != nullptr)
    {
        void* mapped = nullptr;
        m_deviceFunctions->vkMapMemory(m_device, out->memory, 0, dataSize, 0, &mapped);
        std::memcpy(mapped, data, size_t(dataSize));
        m_deviceFunctions->vkUnmapMemory(m_device, out->memory);
    }
}
```

Die Vertex-Daten selbst:

```cpp
struct Vertex
{
    float position[3];
};

constexpr Vertex kTriangle[] = {
    { {  0.0f, -0.5f, 0.0f } },
    { {  0.5f,  0.5f, 0.0f } },
    { { -0.5f,  0.5f, 0.0f } },
};
```

### Shader-Module laden

Die `.spv`-Dateien liegen dank `qt_add_resources` unter `:/shaders/…`:

```cpp
VkShaderModule VulkanRenderer::createShaderModule(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        qWarning("Could not load shader %s", qPrintable(path));
        return VK_NULL_HANDLE;
    }

    const QByteArray blob = file.readAll();

    VkShaderModuleCreateInfo shaderInfo = {};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = size_t(blob.size());
    shaderInfo.pCode = reinterpret_cast<const uint32_t*>(blob.constData());

    VkShaderModule module = VK_NULL_HANDLE;
    m_deviceFunctions->vkCreateShaderModule(m_device, &shaderInfo, nullptr, &module);
    return module;
}
```

Ein `VkShaderModule` ist nur ein Container für SPIR-V; erst die Pipeline
verknüpft das Modul mit Stages, Vertex-Layout und Renderpass.

### Der Renderer-Header

Damit die folgenden Ausschnitte zusammenpassen, hier der vollständige Stand
für dieses Kapitel (Kapitel 1.3 erweitert ihn um Textur- und
Descriptor-Member):

```cpp
// src/Gpu/VulkanRenderer.h
#pragma once

#include <QVulkanWindow>

namespace Gpu {

class VulkanRenderer : public QVulkanWindowRenderer
{
    public:
        explicit VulkanRenderer(QVulkanWindow* window);

        void initResources() override;
        void releaseResources() override;
        void startNextFrame() override;

    private:
        struct Buffer
        {
            VkBuffer buffer = VK_NULL_HANDLE;
            VkDeviceMemory memory = VK_NULL_HANDLE;
        };

        void createVertexBuffer();
        void createPipeline();
        VkShaderModule createShaderModule(const QString& path);
        void createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                          VkMemoryPropertyFlags memoryProperties, Buffer* out,
                          const void* data = nullptr, VkDeviceSize dataSize = 0);
        void copyBuffer(VkBuffer source, VkBuffer destination, VkDeviceSize size);
        void destroyBuffer(Buffer* buffer);
        void queryMemoryProperties();
        std::optional<uint32_t> findMemoryType(uint32_t typeBits,
                                               VkMemoryPropertyFlags required,
                                               VkMemoryPropertyFlags forbidden);

        QVulkanWindow* m_window = nullptr;
        QVulkanDeviceFunctions* m_deviceFunctions = nullptr;
        VkDevice m_device = VK_NULL_HANDLE;

        VkPhysicalDeviceMemoryProperties m_memoryProperties = {};
        bool m_memoryPropertiesQueried = false;

        Buffer m_vertexBuffer;
        VkPipelineLayout m_pipelineLayout = VK_NULL_HANDLE;
        VkPipeline m_pipeline = VK_NULL_HANDLE;
};

} // namespace Gpu
```

Die CPP-Datei braucht diese Includes:

```cpp
#include "VulkanRenderer.h"

#include <QFile>
#include <QSize>
#include <QVulkanDeviceFunctions>
#include <QVulkanFunctions>
#include <QVulkanInstance>

#include <cstring>
#include <vector>
```

### Die Grafik-Pipeline

Das ist der längste Teil, aber er ist schema F. Wichtig sind drei Punkte, die
in Vulkan-Beispielen gern fehlen:

1. **Viewport und Scissor dynamisch** machen. Dann überlebt die Pipeline jedes
   Resize, und man muss sie nicht neu bauen.
2. **`pDepthStencilState` setzen**, auch wenn kein Tiefentest aktiv ist – der
   Default-Renderpass von `QVulkanWindow` hat einen Depth-Anhang, und die
   Validierung verlangt den State.
3. **`rasterizationSamples`** an `sampleCountFlagBits()` des Fensters hängen,
   sonst passt die Pipeline nicht zum MSAA-Renderpass.

```cpp
void VulkanRenderer::createPipeline()
{
    const VkShaderModule vertexModule = createShaderModule(QStringLiteral(":/shaders/triangle.vert.spv"));
    const VkShaderModule fragmentModule = createShaderModule(QStringLiteral(":/shaders/triangle.frag.spv"));

    // Ohne Module keine Pipeline: mit VK_NULL_HANDLE stürzt der Treiber ab.
    if (vertexModule == VK_NULL_HANDLE || fragmentModule == VK_NULL_HANDLE)
    {
        qWarning("Could not create the shader modules - nothing will be drawn");
        return;
    }

    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertexModule;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragmentModule;
    stages[1].pName = "main";

    VkVertexInputBindingDescription binding = {};
    binding.binding = 0;
    binding.stride = sizeof(Vertex);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    VkVertexInputAttributeDescription attribute = {};
    attribute.location = 0;              // entspricht layout(location = 0) im Shader
    attribute.binding = 0;
    attribute.format = VK_FORMAT_R32G32B32_SFLOAT;
    attribute.offset = offsetof(Vertex, position);

    VkPipelineVertexInputStateCreateInfo vertexInput = {};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &binding;
    vertexInput.vertexAttributeDescriptionCount = 1;
    vertexInput.pVertexAttributeDescriptions = &attribute;

    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewportState = {};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizer = {};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.cullMode = VK_CULL_MODE_NONE;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampling = {};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = m_window->sampleCountFlagBits();

    // Pflicht, sobald der Renderpass einen Depth-Anhang hat - auch ohne Test.
    VkPipelineDepthStencilStateCreateInfo depthStencil = {};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_FALSE;
    depthStencil.depthWriteEnable = VK_FALSE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_ALWAYS;

    VkPipelineColorBlendAttachmentState blendAttachment = {};
    blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT
                                     | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    blendAttachment.blendEnable = VK_FALSE;

    VkPipelineColorBlendStateCreateInfo colorBlend = {};
    colorBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlend.attachmentCount = 1;
    colorBlend.pAttachments = &blendAttachment;

    const VkDynamicState dynamicStates[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dynamicState = {};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = 2;
    dynamicState.pDynamicStates = dynamicStates;

    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    m_deviceFunctions->vkCreatePipelineLayout(m_device, &layoutInfo, nullptr, &m_pipelineLayout);

    VkGraphicsPipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlend;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = m_pipelineLayout;
    pipelineInfo.renderPass = m_window->defaultRenderPass();
    pipelineInfo.subpass = 0;

    const VkResult result = m_deviceFunctions->vkCreateGraphicsPipelines(
        m_device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &m_pipeline);

    if (result != VK_SUCCESS)
        qWarning("vkCreateGraphicsPipelines failed: %d", int(result));

    m_deviceFunctions->vkDestroyShaderModule(m_device, vertexModule, nullptr);
    m_deviceFunctions->vkDestroyShaderModule(m_device, fragmentModule, nullptr);
}
```

### Zeichnen

Der Frame-Aufbau ist überschaubar: Renderpass beginnen, Pipeline binden,
dynamischen Viewport setzen, Buffer binden, `vkCmdDraw`, Renderpass beenden,
`frameReady()`.

```cpp
void VulkanRenderer::startNextFrame()
{
    const QSize size = m_window->swapChainImageSize();
    VkCommandBuffer commandBuffer = m_window->currentCommandBuffer();

    VkClearValue clearValues[2] = {};
    clearValues[0].color = {{ kClearColor[0], kClearColor[1], kClearColor[2], kClearColor[3] }};
    clearValues[1].depthStencil = { 1.0f, 0 };

    VkRenderPassBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    beginInfo.renderPass = m_window->defaultRenderPass();
    beginInfo.framebuffer = m_window->currentFramebuffer();
    beginInfo.renderArea.extent = { uint32_t(size.width()), uint32_t(size.height()) };
    beginInfo.clearValueCount = m_window->sampleCountFlagBits() > VK_SAMPLE_COUNT_1_BIT ? 3 : 2;
    beginInfo.pClearValues = clearValues;

    m_deviceFunctions->vkCmdBeginRenderPass(commandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);
    m_deviceFunctions->vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline);

    VkViewport viewport = { 0.0f, 0.0f, float(size.width()), float(size.height()), 0.0f, 1.0f };
    VkRect2D scissor = { { 0, 0 }, { uint32_t(size.width()), uint32_t(size.height()) } };
    m_deviceFunctions->vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
    m_deviceFunctions->vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

    VkDeviceSize offset = 0;
    const VkBuffer vertexBuffer = m_vertexBuffer.buffer;
    m_deviceFunctions->vkCmdBindVertexBuffers(commandBuffer, 0, 1, &vertexBuffer, &offset);
    m_deviceFunctions->vkCmdDraw(commandBuffer, 3, 1, 0, 0);

    m_deviceFunctions->vkCmdEndRenderPass(commandBuffer);

    m_window->frameReady();
}
```

`initResources()` ruft in dieser Ausbaustufe nur
`queryMemoryProperties(); createVertexBuffer(); createPipeline();` auf,
`releaseResources()` zerstört Pipeline, Layout und Buffer in umgekehrter
Reihenfolge.

### Variante A: Farbe fest im Shader

Bevor Daten durch Vertex-Attribute wandern, lohnt der einfachste Fall: Die
Farbe steht im Shader, und jede Ecke bekommt eine andere. Dafür braucht es
**keine** Änderung an Buffer, Pipeline oder Vertex-Layout – nur zwei neue
Shader.

`triangle.vert`:

```glsl
#version 450

layout(location = 0) in vec3 aPosition;

// Ausgabe an den Fragment-Shader; wird über das Dreieck interpoliert.
layout(location = 0) out vec3 vColor;

vec3 srgbToLinear(vec3 c)
{
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

void main()
{
    // gl_VertexIndex ist das Gegenstück zu [[vertex_id]] in Metal.
    const vec3 cornerColors[3] = vec3[3](
        vec3(0.90, 0.20, 0.25),   // Ecke 0: rot
        vec3(0.20, 0.80, 0.45),   // Ecke 1: grün
        vec3(0.25, 0.45, 0.95)    // Ecke 2: blau
    );

    gl_Position = vec4(aPosition, 1.0);
    vColor = srgbToLinear(cornerColors[gl_VertexIndex]);
}
```

`triangle.frag`:

```glsl
#version 450

layout(location = 0) in vec3 vColor;
layout(location = 0) out vec4 fragColor;

void main()
{
    fragColor = vec4(vColor, 1.0);
}
```

Was passiert:

- Der Vertex-Shader läuft dreimal (einmal pro Ecke) und schreibt jeweils eine
  andere Farbe in `vColor`.
- Die Rasterisierung interpoliert `vColor` über die Dreiecksfläche – standardmäßig
  perspektivkorrekt (`smooth`). In der Mitte entsteht automatisch die
  Mischfarbe.
- Der Fragment-Shader bekommt den interpolierten Wert und gibt ihn aus.

Die Umrechnung sRGB→linear passiert **vor** der Interpolation, also im
Vertex-Shader. Das ist genauer, als erst die sRGB-Werte zu mischen und
anschließend umzurechnen; bei großen Farbunterschieden sieht man den
Unterschied in der Mitte des Verlaufs.

Drei Stolpersteine, die man hier kennen sollte:

1. **`gl_VertexIndex` ist nicht „der wievielte Vertex”.** Bei
   `vkCmdDrawIndexed()` steht dort der Wert aus dem Index-Buffer, nicht die
   laufende Nummer. Wer beides mischt, landet schnell außerhalb des Arrays –
   dann ist das Ergebnis undefiniert. Entweder nicht indiziert zeichnen
   (`vkCmdDraw`) oder mit `switch (gl_VertexIndex)` bzw. Modulo arbeiten.
2. **Attribute, die der Shader nicht liest, sind ein Validierungsfehler.**
   Wer aus Kapitel 1.3 kommt und das Vertex-Layout mit Texturkoordinaten
   weiterverwendet, bekommt:
   `Vertex attribute at location 1 not consumed by vertex shader`.
   Lösung: Attribut aus der Pipeline entfernen oder im Shader deklarieren.
3. **Farben sind Geschmackssache, aber Farbraum nicht.** Die Werte oben sind
   sRGB-Werte (so, wie man sie aus einem Farbwähler bekommt). Ohne
   `srgbToLinear()` erscheint der Verlauf zu hell.

In Metal entspricht das fast 1:1: `[[vertex_id]]` im Vertex-Shader, ein
`[[stage_in]]`-Struct bzw. eine interpolierte Variable im Fragment-Shader.
Vulkan nennt die Schnittstelle `gl_VertexIndex` und verlangt lediglich
passende `layout(location = …)`-Nummern auf beiden Seiten.

### Variante B: Farbe als Vertex-Attribut

Jetzt dahin, wo Metal einen `MTLVertexDescriptor` hätte: Die Farbe steht pro
Ecke in der Vertex-Struktur und wird als zweites Attribut durch die Pipeline
gereicht. Das ist das Muster, mit dem später Normals, UVs und Tangenten
dazukommen.

Zuerst die Daten – `Vertex` wächst um drei Floats:

```cpp
struct Vertex
{
    float position[3];   // Offset  0
    float color[3];      // Offset 12
};

constexpr Vertex kTriangle[] = {
    { {  0.0f, -0.5f, 0.0f }, { 0.90f, 0.20f, 0.25f } },   // rot
    { {  0.5f,  0.5f, 0.0f }, { 0.20f, 0.80f, 0.45f } },   // grün
    { { -0.5f,  0.5f, 0.0f }, { 0.25f, 0.45f, 0.95f } },   // blau
};
```

`sizeof(Vertex)` ist damit 24 Byte (2 × `vec3`, keine versteckten Lücken).
Das ist gleichzeitig der `stride` im Vertex-Binding.

Der Vertex-Shader liest das Attribut über seine Location:

```glsl
#version 450

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aColor;     // muss zur Pipeline passen

layout(location = 0) out vec3 vColor;

vec3 srgbToLinear(vec3 c)
{
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

void main()
{
    gl_Position = vec4(aPosition, 1.0);
    vColor = srgbToLinear(aColor);
}
```

Der Fragment-Shader bleibt identisch zu Variante A (`vColor` → `fragColor`).

In `createPipeline()` kommt ein zweites Attribut dazu:

```cpp
VkVertexInputAttributeDescription attributes[2] = {};

attributes[0].location = 0;
attributes[0].binding  = 0;
attributes[0].format   = VK_FORMAT_R32G32B32_SFLOAT;
attributes[0].offset   = offsetof(Vertex, position);

attributes[1].location = 1;                                // layout(location = 1)
attributes[1].binding  = 0;
attributes[1].format   = VK_FORMAT_R32G32B32_SFLOAT;       // 3 × float
attributes[1].offset   = offsetof(Vertex, color);

VkPipelineVertexInputStateCreateInfo vertexInput = {};
vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
vertexInput.vertexBindingDescriptionCount   = 1;
vertexInput.pVertexBindingDescriptions      = &binding;    // stride = sizeof(Vertex)
vertexInput.vertexAttributeDescriptionCount = 2;
vertexInput.pVertexAttributeDescriptions    = attributes;
```

Alles andere bleibt: ein Buffer, ein Binding, `stride = sizeof(Vertex)`,
`inputRate = VK_VERTEX_INPUT_RATE_VERTEX`, und `vkCmdDraw(cmd, 3, 1, 0, 0)`.

Der Vergleich mit Metal macht die Struktur klar:

| Metal | Vulkan |
| --- | --- |
| `[[stage_in]] VertexIn` | `in`-Variablen mit `layout(location = …)` |
| `MTLVertexDescriptor.attributes[0].format = .float3` | `VkVertexInputAttributeDescription.format = VK_FORMAT_R32G32B32_SFLOAT` |
| `attributes[0].offset = 0` | `offset = offsetof(Vertex, position)` |
| `attributes[1].offset = 12` | `offset = offsetof(Vertex, color)` |
| `layouts[0].stride = MemoryLayout<Vertex>.stride` | `VkVertexInputBindingDescription.stride = sizeof(Vertex)` |
| `setVertexBuffer(buffer, offset: 0, index: 0)` | `vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &offset)` |
| `[[vertex_id]]` | `gl_VertexIndex` |
| `[[instance_id]]` | `gl_InstanceIndex` |
| Standard: perspektivkorrekte Interpolation | Standard: `smooth` |
| `[[flat]]` | `flat` (kein Interpolieren) |
| `[[center_no_perspective]]` | `noperspective` |

Wichtig ist, dass **drei Nummern zusammenpassen**: die `location` im Shader,
die `location` in der Attribut-Beschreibung und der `offset` in der Struktur.
Ein falscher Offset liefert keine Fehlermeldung, sondern lustige Farben –
die GPU liest dann einfach benachbarte Bytes.

Zwei Feinheiten:

- **`vec3` ist 12 Byte, nicht 16.** Das gilt im Vertex-Buffer (im Gegensatz
  zu Uniform-Blöcken mit `std140`, wo `vec3` auf 16 Byte ausgerichtet wird).
  Wer die Struktur später um `vec4`-Felder erweitert, sollte die Offsets
  trotzdem immer mit `offsetof` berechnen statt sie zu raten.
- **Vertex-Formate sind Features.** `VK_FORMAT_R32G32B32_SFLOAT` unterstützen
  praktisch alle Desktop-GPUs als Vertex-Format
  (`VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT`). Wer exotische Formate nutzt, sollte
  das via `vkGetPhysicalDeviceFormatProperties()` prüfen.

### Kontrolle

Läuft alles, zeigt sich – je nach Variante – ein einfarbiges mintgrünes
Dreieck (`#B6F0E4`, Ausgangsstand) oder ein Verlauf rot → grün → blau über
die drei Ecken, auf `#292A30`. Im Terminal steht nichts vom Validation Layer.
Der Vertex-Buffer liegt in device-lokalem Speicher; der Staging-Buffer
existiert nur während des Uploads. Prüfen lässt sich das auch nicht-interaktiv,
z. B. mit ImageMagick:

```bash
import -window "$(xwininfo -root -tree | awk '/"VulkanQt"/ {print $1; exit}')" shot.png
convert shot.png -format %c histogram:info:- | sort -rn | head
```

Typische Stolpersteine, die wir beim Bau dieses Kapitels tatsächlich hatten:

| Meldung | Ursache | Lösung |
| --- | --- | --- |
| `Invalid SPIR-V binary version 1.5 for target environment SPIR-V 1.0` | `glslc --target-env=vulkan1.2`, Instanz aber 1.0 | `instance.setApiVersion(1.2)` **und** `--target-env=vulkan1.2` |
| `pDepthStencilState is NULL when rasterization is enabled…` | Depth-Anhang im Renderpass, State fehlt | `VkPipelineDepthStencilStateCreateInfo` setzen |
| `memoryTypeIndex 10 includes … DEVICE_COHERENT_BIT_AMD` | `hostVisibleMemoryIndex()` auf AMD | eigener `findMemoryType()`-Filter |
| Dreieck unsichtbar, sonst keine Fehler | `cullMode` / Wickelrichtung oder Viewport vergessen | `VK_CULL_MODE_NONE` zum Testen, dynamischen Viewport setzen |
| Farben zu hell | sRGB-Werte linear geschrieben | sRGB→linear im Shader und für Clear |

---

## Kapitel 1.2.5: Indiziertes Zeichnen – Dreieck und Viereck

Bis hierher war der Vertex-Buffer deckungsgleich mit dem, was gezeichnet
wurde: drei Vertices, ein Aufruf `vkCmdDraw(cmd, 3, 1, 0, 0)`. Ein Viereck
lässt sich so nicht sauber beschreiben, denn ein Viereck besteht aus zwei
Dreiecken – also aus sechs Ecken. Zwei davon sind Kopien: Die Diagonale
berührt zwei Ecken, die beide Dreiecke gemeinsam haben.

Der Ausweg heißt **Index-Buffer**. Man lädt jede Ecke genau einmal hoch und
beschreibt die Dreiecke über Nummern in diese Eckenliste. Das Dreieck bleibt
dabei als eigener, nicht indizierter Buffer erhalten – es zeigt den
einfacheren Weg und wird links neben dem Viereck gezeichnet.

### Warum Indizes?

Für unser Viereck mit `Vertex = { position[3], color[3] }` (24 Byte pro Ecke):

| | ohne Indizes | mit Indizes |
| --- | --- | --- |
| Vertices im Buffer | 6 | 4 |
| Vertex-Daten | 144 B | 96 B |
| Index-Daten (`uint16_t`) | 0 B | 12 B |
| Vertex-Shader-Aufrufe pro Frame | 6 | 4 |

Die Bytes sind der kleinere Gewinn. Wichtiger ist, dass der Vertex-Shader nur
viermal läuft. Bei einem Viereck ist das noch harmlos; bei einem Würfel mit
hunderten Dreiecken und echten Vertex-Shadern (Beleuchtung, Animation) ist es
der Unterschied zwischen „läuft“ und „läuft nicht“. Moderne GPUs haben
zusätzlich einen Cache für bereits verarbeitete Vertices (Post-Transform-Cache):
Ein Vertex, der kurz zuvor schon transformiert wurde, wird wiederverwendet,
statt erneut durch den Vertex-Shader zu laufen. Damit das greift, müssen die
Indizes die Ecken in sinnvoller Reihenfolge ansprechen – die GPU schaut sich
nur ein kleines Fenster von Indizes an, nicht den ganzen Buffer.

Sobald Texturkoordinaten dazukommen (Kapitel 1.3), kommen pro Ecke weitere
Bytes dazu – mit jedem zusätzlichen Attribut wächst der Vorteil.

### Vier Ecken, sechs Indizes

```cpp
struct Vertex
{
    // Offset  0
    float position[3];

    // Offset 12
    float color[3];
};

constexpr Vertex kQuad[] =
{
    { { -0.7f, -0.7f, 0.0f }, {1.0f, 0.0f, 0.0f} },   // 0: oben links (rot)
    { {  0.7f, -0.7f, 0.0f }, {0.0f, 1.0f, 0.0f} },   // 1: oben rechts (grün)
    { {  0.7f,  0.7f, 0.0f }, {0.0f, 0.0f, 1.0f} },   // 2: unten rechts (blau)
    { { -0.7f,  0.7f, 0.0f }, {1.0f, 1.0f, 0.0f} }    // 3: unten links (gelb)
};

// Zwei Dreiecke: 0-1-2 und 2-3-0. Die Diagonale verläuft von Ecke 0 nach
// Ecke 2 und wird von beiden Dreiecken gemeinsam benutzt.
constexpr uint16_t kQuadIndices[] =
{
    0, 1, 2,
    2, 3, 0
};
```

Die Kommentare beschreiben das **Bild**, nicht die Mathematik: In Vulkan zeigt
die NDC-Y-Achse nach unten, `-0.7` landet also am oberen Fensterrand. Wer von
OpenGL kommt, hat das genau andersherum im Kopf – und wundert sich, warum sein
„unten links“ oben links erscheint.

Das zweite Dreieck könnte genauso gut `0, 2, 3` heißen – dieselbe Fläche,
nur ein anderer Startpunkt. Wichtig ist, dass beide Dreiecke **gleich herum**
laufen. Solange `cullMode` auf `VK_CULL_MODE_NONE` steht (so ist unsere
Pipeline eingestellt), ist die Wickelrichtung egal. Wer später Rückseiten
wegcullt, muss darauf achten: Im Framebuffer zeigt die Y-Achse nach unten,
deshalb erscheint ein in NDC gegen den Uhrzeigersinn laufendes Dreieck auf dem
Bildschirm im Uhrzeigersinn. Beide Dreiecke unseres Vierecks verhalten sich
hier gleich – das ist der Punkt.

`uint16_t` reicht bis 65535 Ecken. Für unsere vier ist das reichlich; der
Vorteil gegenüber `uint32_t` ist der halbierte Index-Verbrauch. Wer mehr als
65535 Vertices in einem Buffer hat, muss auf `VK_INDEX_TYPE_UINT32` wechseln.

### Der Index-Buffer

Anlegen läuft exakt wie beim Vertex-Buffer: Staging-Buffer füllen, in
device-lokalen Speicher kopieren, Staging freigeben. Nur die Usage-Flags
unterscheiden sich.

```cpp
void VulkanRenderer::createIndexBuffer()
{
    // 1. Staging-Buffer: host-sichtbar, nur als Zwischenstation.
    Buffer staging;

    createBuffer
    (
        sizeof(kQuadIndices),
        // Staging ist die QUELLE der Kopie, deshalb TRANSFER_SRC. Das Flag
        // INDEX_BUFFER gehört an den Ziel-Buffer, nicht hierher.
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &staging,
        kQuadIndices,
        sizeof(kQuadIndices)
    );

    // 2. Ziel: schneller Device-Speicher (VRAM), spaeter vom Index-Fetch
    //    gelesen, deshalb INDEX_BUFFER | TRANSFER_DST.
    m_indexBuffer = {};
    createBuffer
    (
        sizeof(kQuadIndices),
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        &m_indexBuffer
    );

    // 3. Kopieren und Staging wieder freigeben.
    copyBuffer(staging.buffer, m_indexBuffer.buffer, sizeof(kQuadIndices));
    destroyBuffer(&staging);
}
```

Diese Usage-Flags sind eine echte Stolperfalle, und wir sind beim Bau dieses
Kapitels direkt hineingelaufen: Im Staging-Buffer stand zuerst
`VK_BUFFER_USAGE_INDEX_BUFFER_BIT`. Das klingt logisch („es ist doch ein
Index-Buffer“), ist aber falsch. Die Validation Layer meldet dann:

```text
vkCmdCopyBuffer(): srcBuffer ... requires VK_BUFFER_USAGE_TRANSFER_SRC_BIT
```

Die Regel ist simpel: **Jeder Buffer, der kopiert wird, braucht zusätzlich
`TRANSFER_SRC` (als Quelle) oder `TRANSFER_DST` (als Ziel), passend zur
Richtung.** Dass der Ziel-Buffer ein Index-Buffer ist, ändert daran nichts.

Nebenbei: Für ein paar Dutzend Indizes könnte man den Staging-Buffer auch
weglassen und direkt host-sichtbaren Speicher mit `INDEX_BUFFER`-Usage
benutzen. Der Umweg über device-lokalen Speicher ist trotzdem das Muster, das
man behalten will – bei großen Meshes ist er deutlich schneller.

Der Header bekommt dazu `m_indexBuffer` und `createIndexBuffer()`; die
Reihenfolge in `initResources()` ist:

```cpp
queryMemoryProperties();
createTriangleBuffer();
createVertexBuffer();
createIndexBuffer();
createPipeline();
```

`createIndexBuffer()` darf vor oder nach dem Vertex-Buffer laufen – die beiden
kennen sich nicht. Erst beim Zeichnen müssen beide gebunden sein.

### Binden und zeichnen

```cpp
VkDeviceSize offset = 0;

const VkBuffer vertexBuffer = m_vertexBuffer.buffer;
m_deviceFunctions->vkCmdBindVertexBuffers(commandBuffer, 0, 1, &vertexBuffer, &offset);

// Der Index-Buffer muss vor dem Draw gebunden sein. Offset 0 ist der Start
// im Buffer, UINT16 passt zu unserem uint16_t-Array.
m_deviceFunctions->vkCmdBindIndexBuffer(commandBuffer,
                                        m_indexBuffer.buffer,
                                        0,
                                        VK_INDEX_TYPE_UINT16);

m_deviceFunctions->vkCmdDrawIndexed
(
    commandBuffer,
    uint32_t(std::size(kQuadIndices)),  // indexCount
    1,                                  // instanceCount
    0,                                  // firstIndex
    0,                                  // vertexOffset
    0                                   // firstInstance
);
```

Die Parameter von `vkCmdDrawIndexed()`:

| Parameter | Bedeutung |
| --- | --- |
| `indexCount` | Wie viele Indizes gelesen werden (6, nicht 2 Dreiecke) |
| `instanceCount` | Anzahl Instanzen; 1 = kein Instancing |
| `firstIndex` | Startposition im Index-Buffer, **in Indizes**, nicht in Bytes |
| `vertexOffset` | Wird auf jeden gelesenen Index addiert |
| `firstInstance` | Erste Instanz-ID (`gl_InstanceIndex`) |

`std::size()` kommt aus `<iterator>` und liefert die Elementzahl des Arrays –
robuster als ein hartkodiertes `6`, das nach dem Ergänzen einer Ecke still
falsch wäre.

**Der Fehler, den wir gemacht haben:** Der Index-Buffer war gebunden, aber im
Draw stand weiterhin `vkCmdDraw(commandBuffer, 3, 1, 0, 0)`. Das kompiliert,
läuft ohne Validation-Meldung und zeichnet … ein Dreieck. `vkCmdDraw()` liest
die Vertices schlicht der Reihe nach aus dem Vertex-Buffer und ignoriert den
Index-Buffer vollständig. Gebunden zu haben reicht nicht – es muss auch der
passende Draw-Befehl sein. Merksatz: **`vkCmdDrawIndexed()` ohne gebundenen
Index-Buffer ist ein Fehler; `vkCmdDraw()` mit gebundenem Index-Buffer ist
kein Fehler, benutzt ihn aber nicht.**

### Zwei Objekte, eine Pipeline: Viewport und Scissor

Dreieck und Viereck sollen nebeneinander erscheinen. Dafür gibt es mehrere
Wege (zwei Vertex-Buffer in einem großen Buffer mit `vertexOffset`, zwei
Pipelines, zwei Renderpass-Durchläufe). Der billigste: beide Objekte benutzen
dieselbe Pipeline, und wir setzen vor jedem Draw **Viewport und Scissor** neu.

Das funktioniert nur, weil beide Zustände in der Pipeline als *dynamisch*
deklariert sind (`VK_DYNAMIC_STATE_VIEWPORT`, `VK_DYNAMIC_STATE_SCISSOR`).
Wären sie statisch, müsste für jede Aufteilung eine eigene Pipeline gebaut
werden.

Der Viewport bildet NDC auf Fensterkoordinaten ab:

```text
x_fenster = viewport.x + (x_ndc + 1) * viewport.width  / 2
y_fenster = viewport.y + (y_ndc + 1) * viewport.height / 2
```

Ein Viewport mit halber Breite und halber Höhe bildet NDC also auf ein
Rechteck ab, das ein Viertel der Fensterfläche groß ist. Wird nur die Breite
halbiert, bleibt die Höhe voll – die Formen werden horizontal gestaucht.
Deshalb werden **beide** Dimensionen halbiert, und die Viewports liegen
vertikal mittig:

```cpp
const uint32_t width  = uint32_t(size.width());
const uint32_t height = uint32_t(size.height());
const float halfWidth  = float(width) * 0.5f;
const float halfHeight = float(height) * 0.5f;
const float halfTop    = halfHeight * 0.5f;

// --- links: Dreieck, nicht indiziert -------------------------------------
VkViewport leftViewport = { 0.0f, halfTop, halfWidth, halfHeight, 0.0f, 1.0f };
VkRect2D   leftScissor  = { { 0, 0 }, { width / 2, height } };
m_deviceFunctions->vkCmdSetViewport(commandBuffer, 0, 1, &leftViewport);
m_deviceFunctions->vkCmdSetScissor(commandBuffer, 0, 1, &leftScissor);

VkDeviceSize offset = 0;
const VkBuffer triangleBuffer = m_triangleBuffer.buffer;
m_deviceFunctions->vkCmdBindVertexBuffers(commandBuffer, 0, 1, &triangleBuffer, &offset);
m_deviceFunctions->vkCmdDraw(commandBuffer, 3, 1, 0, 0);

// --- rechts: Viereck, indiziert -----------------------------------------
VkViewport rightViewport = { halfWidth, halfTop, halfWidth, halfHeight, 0.0f, 1.0f };
VkRect2D   rightScissor  = { { int32_t(width / 2), 0 },
                             { width - width / 2, height } };
m_deviceFunctions->vkCmdSetViewport(commandBuffer, 0, 1, &rightViewport);
m_deviceFunctions->vkCmdSetScissor(commandBuffer, 0, 1, &rightScissor);

const VkBuffer quadBuffer = m_vertexBuffer.buffer;
m_deviceFunctions->vkCmdBindVertexBuffers(commandBuffer, 0, 1, &quadBuffer, &offset);
m_deviceFunctions->vkCmdBindIndexBuffer(commandBuffer, m_indexBuffer.buffer, 0,
                                        VK_INDEX_TYPE_UINT16);
m_deviceFunctions->vkCmdDrawIndexed(commandBuffer,
                                    uint32_t(std::size(kQuadIndices)),
                                    1, 0, 0, 0);
```

Ein paar Details:

- `VkViewport.y` ist die **obere** Kante im Framebuffer (Y zeigt nach unten).
  `halfTop = height / 4` zentriert den Ausschnitt vertikal.
- Der Scissor ist ein hartes Rechteck in Fensterkoordinaten. Für diese
  Aufteilung würde der Viewport allein reichen, denn NDC-Geometrie landet
  immer innerhalb des Viewport-Rechtecks. Der Scissor macht die Absicht
  explizit und ist dann nötig, wenn sich mehrere Draws einen großen Viewport
  teilen und nur Ausschnitte sichtbar sein sollen (etwa bei UI-Clipbereichen).
- `width - width / 2` statt `width / 2` fängt ungerade Breiten ab. Bei
  ungeraden Zahlen bleibt sonst eine Spalte unbedeckt.
- `vkCmdSetViewport()` und `vkCmdSetScissor()` gelten ab dem Aufruf für alle
  folgenden Draws im Command-Buffer – die Reihenfolge *setzen, dann zeichnen*
  ist also wesentlich. Ein späteres `vkCmdDraw()` ohne erneutes Setzen würde
  den zuletzt gesetzten Viewport benutzen.
- Das Binden von Vertex- und Index-Buffer ist unabhängig; beide müssen vor dem
  Draw aktuell sein. Ein nicht gebundener Vertex-Buffer ist ein
  Validation-Fehler, kein stilles Nichts.

### Header und Lebenszyklus

```cpp
// Drei Puffer, drei Wege:
//   m_triangleBuffer: 3 Vertices, nicht indiziert (vkCmdDraw)
//   m_vertexBuffer + m_indexBuffer: 4 Vertices + 6 Indizes (vkCmdDrawIndexed)
Buffer m_triangleBuffer;
Buffer m_vertexBuffer;
Buffer m_indexBuffer;

void createTriangleBuffer();
void createVertexBuffer();
void createIndexBuffer();
```

`releaseResources()` muss alle drei freigeben. Weil `destroyBuffer()` den
Buffer zurücksetzt, ist die Reihenfolge egal, aber vollständig muss sie sein:

```cpp
destroyBuffer(&m_triangleBuffer);
destroyBuffer(&m_vertexBuffer);
destroyBuffer(&m_indexBuffer);
```

Der Grund, warum das Dreieck nicht einfach durch das Viereck ersetzt wird:
Der nicht indizierte Pfad ist eigenständiger Code, der später in der kleinen
Bibliothek gebraucht wird (und beim Würfel wieder auftaucht, wenn Vertices
absichtlich ohne Index-Buffer gezeichnet werden). Außerdem ist es der
Vergleich, der den Unterschied erklärt.

### Kontrolle

Erwartetes Bild: links ein Dreieck mit Farbverlauf rot (Spitze oben) → grün
(unten rechts) → blau (unten links), rechts ein Viereck mit Farbverlauf rot
(oben links) → grün (oben rechts) → blau (unten rechts) → gelb (unten links),
auf schwarzem Hintergrund. Beide Formen sind gleich skaliert – ein NDC-Schritt
ist in beiden Hälften gleich viele Pixel – und sitzen mittig in ihrer Hälfte.
Im Terminal steht nichts vom Validation Layer.

Zwei Beobachtungen, die zunächst wie Fehler aussehen:

**Entlang der Diagonale des Vierecks ist eine sichtbare Farbkante.** Das ist
kein Geometriefehler, sondern Mathematik. Innerhalb eines Dreiecks werden die
Eckfarben baryzentrisch interpoliert, also linear. Eine lineare Funktion ist
durch drei Werte eindeutig bestimmt – die vierte Ecke bleibt außen vor. Für
das linke Dreieck (0-1-2) ergibt sich eine andere lineare Funktion als für das
rechte (2-3-0). Beide stimmen nur auf der gemeinsamen Kante überein. Der
Farbverlauf ist damit stetig (C0), aber seine Ableitung springt (C1) – man
sieht einen Knick. Wer einen glatten Verlauf will, berechnet die Farbe im
Fragment-Shader aus der Position statt sie zu interpolieren.

**Das Dreieck sitzt woanders.** Dadurch, dass der Viewport halbiert ist, sind
die Formen im Verhältnis zum Fenster kleiner und sitzen in der jeweiligen
Mitte. Das Dreieck liegt jetzt in der linken Hälfte, nicht mehr in der
Fenstermitte. Wer das alte Bild erwartet, sucht an der falschen Stelle.

### `gl_VertexIndex` ist jetzt ein Index

In Kapitel 1.2 („Variante A“) hat der Vertex-Shader `gl_VertexIndex` als
Eckennummer benutzt, um drei Farben aus einem Array zu holen. Mit einem
Index-Buffer ändert sich die Bedeutung: `gl_VertexIndex` enthält den **Wert
aus dem Index-Buffer**, nicht einen laufenden Zähler von 0 bis `indexCount-1`.

Für das Dreieck ist das noch identisch (0, 1, 2). Beim Viereck lauten die
Werte 0, 1, 2, 2, 3, 0 – dieselbe Ecke 2 erscheint zweimal mit demselben
Index. Genau das will man: Die Farbe hängt an der Ecke, nicht an der
Position im Draw-Aufruf.

`vertexOffset` aus `vkCmdDrawIndexed()` wird auf jeden gelesenen Index
addiert, bevor der Vertex geholt wird. Damit lassen sich mehrere Objekte in
einem gemeinsamen Vertex-Buffer unterbringen: Objekt A bei Offset 0, Objekt B
bei Offset 4, und der Index-Buffer enthält für beide dieselben lokalen
Nummern. Das ist der Weg, den wir beim Würfel gehen werden.

### Ausblick: der Würfel

Ein Würfel hat 8 Ecken und 12 Dreiecke, also 36 Indizes. Ohne Index-Buffer
wären es 36 Vertices mit je 24 Byte (864 B) statt 8 Vertices (192 B) plus
36 Indizes (72 B). Der Vertex-Shader liefe 36-mal statt 8-mal. Sobald jede
Fläche eigene Normalen und Texturkoordinaten bekommt (Kapitel 2.1), werden
daraus 24 Ecken – der Index-Buffer bleibt trotzdem sinnvoll, weil sonst 36
Vertices nötig wären. Das ist der Grund, warum indiziertes Zeichnen nicht „die
kompliziertere Variante“ ist, sondern der Normalfall – und warum das Dreieck
im Projekt bleibt: als Referenz für den einfachen Fall.

---

## Kapitel 1.3: Texturen

Aus dem Dreieck wird ein texturiertes Quad. Die Technik dahinter – Index-Buffer
plus `vkCmdDrawIndexed()` – ist seit Kapitel 1.2.5 bekannt. Dazu kommen drei
Dinge: Texturkoordinaten im Vertex, ein Bild im Device-Speicher (über einen
Staging-Buffer gefüllt) und ein Descriptor-Set, das Bild und Sampler an den
Fragment-Shader bindet.

Im Header kommen dafür `m_indexBuffer`, `m_textureImage`, `m_textureMemory`,
`m_textureView`, `m_sampler`, `m_descriptorSetLayout`, `m_descriptorPool`,
`m_descriptorSet` sowie die Methoden `createIndexBuffer()`, `createTexture()`,
`createDescriptorSet()` und `transitionImageLayout()` hinzu.

### Shader

```glsl
// triangle.vert
#version 450

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec2 aTexCoord;

layout(location = 0) out vec2 vTexCoord;

void main()
{
    gl_Position = vec4(aPosition, 1.0);
    vTexCoord = aTexCoord;
}
```

```glsl
// triangle.frag
#version 450

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 fragColor;

layout(binding = 0) uniform sampler2D uTexture;

void main()
{
    // Texturformat ist *_SRGB -> texture() liefert lineare Werte.
    fragColor = texture(uTexture, vTexCoord);
}
```

### Quad und Index-Buffer

```cpp
struct Vertex
{
    float position[3];
    float texCoord[2];
};

constexpr Vertex kQuad[] = {
    { { -0.7f, -0.7f, 0.0f }, { 0.0f, 1.0f } },
    { {  0.7f, -0.7f, 0.0f }, { 1.0f, 1.0f } },
    { {  0.7f,  0.7f, 0.0f }, { 1.0f, 0.0f } },
    { { -0.7f,  0.7f, 0.0f }, { 0.0f, 0.0f } },
};

// Zwei Dreiecke: 0-1-2 und 0-2-3
constexpr uint16_t kIndices[] = { 0, 1, 2, 0, 2, 3 };
```

Der Index-Buffer entsteht mit demselben `createBuffer()`-Helfer, nur mit
`VK_BUFFER_USAGE_INDEX_BUFFER_BIT`. Zusätzliche Includes in der CPP-Datei:
`<QColor>` (für das Testbild) und `<iterator>` (für `std::size`). Beim Zeichnen:

```cpp
m_deviceFunctions->vkCmdBindIndexBuffer(commandBuffer, m_indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT16);
m_deviceFunctions->vkCmdDrawIndexed(commandBuffer, uint32_t(std::size(kIndices)), 1, 0, 0, 0);
```

Im Vertex-Layout kommt ein zweites Attribut hinzu
(`VK_FORMAT_R32G32_SFLOAT`, Location 1, Offset `offsetof(Vertex, texCoord)`),
und `vertexAttributeDescriptionCount` wird 2.

### Das Bild erzeugen

Das Testbild entsteht zur Laufzeit als `QImage` – kein Asset, keine
Dateipfade, kein Texture-Loader nötig:

```cpp
QImage VulkanRenderer::createCheckerboardImage()
{
    constexpr int kSize = 64;
    constexpr int kCell = 8;

    QImage image(kSize, kSize, QImage::Format_RGBA8888);
    for (int y = 0; y < kSize; ++y)
    {
        for (int x = 0; x < kSize; ++x)
        {
            const bool even = ((x / kCell) + (y / kCell)) % 2 == 0;
            image.setPixelColor(x, y, even ? QColor(0xB6, 0xF0, 0xE4) : QColor(0x3A, 0x8C, 0x7A));
        }
    }
    return image;
}
```

Dann der Upload in fünf Schritten:

1. Staging-Buffer (host-sichtbar) mit den Bilddaten füllen.
2. `VkImage` anlegen – Format `VK_FORMAT_R8G8B8A8_SRGB`, Nutzung
   `TRANSFER_DST | SAMPLED`, `initialLayout = UNDEFINED`.
3. Device-lokalen Speicher allozieren und binden.
4. Einmaliger Command-Buffer: Layout `UNDEFINED → TRANSFER_DST_OPTIMAL`,
   `vkCmdCopyBufferToImage`, Layout `TRANSFER_DST_OPTIMAL →
   SHADER_READ_ONLY_OPTIMAL`; submitten und auf die Queue warten.
5. Image-View und Sampler erzeugen, Staging-Buffer freigeben.

```cpp
void VulkanRenderer::createTexture()
{
    const QImage image = createCheckerboardImage();
    const uint32_t width = uint32_t(image.width());
    const uint32_t height = uint32_t(image.height());
    const VkDeviceSize imageSize = VkDeviceSize(image.sizeInBytes());

    // 1. Staging-Buffer
    Buffer staging;
    createBuffer(imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                 &staging, image.constBits(), imageSize);

    // 2. Bild im Device-Speicher
    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = VK_FORMAT_R8G8B8A8_SRGB;
    imageInfo.extent = { width, height, 1 };
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    m_deviceFunctions->vkCreateImage(m_device, &imageInfo, nullptr, &m_textureImage);

    VkMemoryRequirements requirements = {};
    m_deviceFunctions->vkGetImageMemoryRequirements(m_device, m_textureImage, &requirements);

    const std::optional<uint32_t> memoryIndex = findMemoryType(requirements.memoryTypeBits,
                                                               VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                                                               VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD);
    if (!memoryIndex.has_value())
        qFatal("No matching memory type for the texture (typeBits=0x%x)", requirements.memoryTypeBits);

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.allocationSize = requirements.size;
    allocateInfo.memoryTypeIndex = *memoryIndex;
    m_deviceFunctions->vkAllocateMemory(m_device, &allocateInfo, nullptr, &m_textureMemory);
    m_deviceFunctions->vkBindImageMemory(m_device, m_textureImage, m_textureMemory, 0);

    // 3. Einmaliger Command-Buffer für Layoutwechsel + Kopie
    VkCommandBufferAllocateInfo commandInfo = {};
    commandInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    commandInfo.commandPool = m_window->graphicsCommandPool();
    commandInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commandInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    m_deviceFunctions->vkAllocateCommandBuffers(m_device, &commandInfo, &commandBuffer);

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    m_deviceFunctions->vkBeginCommandBuffer(commandBuffer, &beginInfo);

    transitionImageLayout(commandBuffer, m_textureImage,
                          VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkBufferImageCopy region = {};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { width, height, 1 };
    m_deviceFunctions->vkCmdCopyBufferToImage(commandBuffer, staging.buffer, m_textureImage,
                                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    transitionImageLayout(commandBuffer, m_textureImage,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    m_deviceFunctions->vkEndCommandBuffer(commandBuffer);

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    m_deviceFunctions->vkQueueSubmit(m_window->graphicsQueue(), 1, &submitInfo, VK_NULL_HANDLE);
    m_deviceFunctions->vkQueueWaitIdle(m_window->graphicsQueue());

    m_deviceFunctions->vkFreeCommandBuffers(m_device, m_window->graphicsCommandPool(), 1, &commandBuffer);
    destroyBuffer(&staging);

    // 4. Image-View
    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = m_textureImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = imageInfo.format;
    viewInfo.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    m_deviceFunctions->vkCreateImageView(m_device, &viewInfo, nullptr, &m_textureView);

    // 5. Sampler
    VkSamplerCreateInfo samplerInfo = {};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.maxAnisotropy = 1.0f;
    m_deviceFunctions->vkCreateSampler(m_device, &samplerInfo, nullptr, &m_sampler);
}
```

Der Layoutwechsel ist der Teil, den Metal einem mit
`MTLTexture.replaceRegion` erspart. In Vulkan muss jedes Bild vor der ersten
Nutzung in einen passenden `VkImageLayout` gebracht werden; `UNDEFINED`
bedeutet „Inhalt ist egal, ich überschreibe ihn sowieso“.

```cpp
void VulkanRenderer::transitionImageLayout(VkCommandBuffer commandBuffer, VkImage image,
                                           VkImageLayout oldLayout, VkImageLayout newLayout)
{
    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

    VkPipelineStageFlags sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    VkPipelineStageFlags destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;

    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED
        && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
    {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    }
    else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
             && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
    {
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        sourceStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        destinationStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    }

    m_deviceFunctions->vkCmdPipelineBarrier(commandBuffer, sourceStage, destinationStage, 0,
                                            0, nullptr, 0, nullptr, 1, &barrier);
}
```

### Descriptor-Set

Ein Descriptor-Set ist die Verbindung zwischen Shader-Binding und echten
Ressourcen. Für eine Textur reicht ein kombiniertes Bild-Sampler-Binding:

```cpp
void VulkanRenderer::createDescriptorSet()
{
    VkDescriptorSetLayoutBinding binding = {};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 1;
    layoutInfo.pBindings = &binding;
    m_deviceFunctions->vkCreateDescriptorSetLayout(m_device, &layoutInfo, nullptr, &m_descriptorSetLayout);

    VkDescriptorPoolSize poolSize = {};
    poolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSize.descriptorCount = 1;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;
    m_deviceFunctions->vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_descriptorPool);

    VkDescriptorSetAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocateInfo.descriptorPool = m_descriptorPool;
    allocateInfo.descriptorSetCount = 1;
    allocateInfo.pSetLayouts = &m_descriptorSetLayout;
    m_deviceFunctions->vkAllocateDescriptorSets(m_device, &allocateInfo, &m_descriptorSet);

    VkDescriptorImageInfo imageInfo = {};
    imageInfo.sampler = m_sampler;
    imageInfo.imageView = m_textureView;
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet write = {};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = m_descriptorSet;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &imageInfo;
    m_deviceFunctions->vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);
}
```

Das Layout wandert in die Pipeline-Layout-Struktur:

```cpp
layoutInfo.setLayoutCount = 1;
layoutInfo.pSetLayouts = &m_descriptorSetLayout;
```

und im Frame wird das Set gebunden, bevor `vkCmdDrawIndexed()` kommt:

```cpp
m_deviceFunctions->vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                           m_pipelineLayout, 0, 1, &m_descriptorSet, 0, nullptr);
```

Reihenfolge in `initResources()`:
`queryMemoryProperties(); createVertexBuffer(); createIndexBuffer();
createTexture(); createDescriptorSet(); createPipeline();`

In `releaseResources()` gibt es entsprechend mehr aufzuräumen – Pipeline,
Pipeline-Layout, Descriptor-Pool, Descriptor-Set-Layout, Sampler, Image-View,
Image, Image-Speicher, dann die Buffer. Reihenfolge: erst alles, was auf die
Ressourcen verweist, dann die Ressourcen selbst.

### Kontrolle

Ergebnis: ein Schachbrett aus `#B6F0E4` und `#3A8C7A` auf `#292A30`, mit
sauberen Kanten (lineare Filterung). Wird das Fenster größer gezogen, bleibt
das Bild korrekt – dank dynamischem Viewport ohne Pipeline-Neuaufbau.

Häufige Fehler in diesem Kapitel:

| Symptom | Ursache |
| --- | --- |
| Bild komplett schwarz, kein Fehler | Bild wurde nie aus `TRANSFER_DST_OPTIMAL` nach `SHADER_READ_ONLY_OPTIMAL` gebracht, oder Descriptor nicht gebunden |
| Textur wirkt „verschoben“ / gespiegelt | UV-Zuordnung; Vulkan hat (0,0) links oben, `QImage` ebenfalls |
| Farben zu hell | Bildformat `_UNORM` statt `_SRGB` verwendet |
| Absturz beim Kopieren | `image.sizeInBytes()` enthält Zeilen-Padding; bei Breiten, die nicht durch 4 teilbar sind, `bytesPerLine()` beachten |
| `vkQueueWaitIdle` fehlt | Staging-Buffer wird freigegeben, bevor die GPU ihn gelesen hat |

---

## Kapitel 2: Ab in die dritte Dimension (Bauplan)

Die nächsten Schritte im Original sind Würfel, Beleuchtung und Modelle. In
Vulkan/Qt ändert sich dafür erfreulich wenig – der Rahmen bleibt, es kommen
Daten und Matrizen dazu.

### 2.1 3D-Würfel

Was dazukommt:

- **24 statt 8 Vertices**, damit jede Fläche eigene Normals und UVs hat.
- **Tiefentest**: im `VkPipelineDepthStencilStateCreateInfo`
  `depthTestEnable = VK_TRUE`, `depthWriteEnable = VK_TRUE`,
  `depthCompareOp = VK_COMPARE_OP_LESS`. Beim Clear bleibt
  `clearValues[1].depthStencil = { 1.0f, 0 }`.
- **MVP-Matrix**: `QMatrix4x4` aus `QtGui` (perspective, lookAt, rotate) und
  pro Frame in einen Uniform-Buffer schreiben. Für kleine Daten reichen
  **Push Constants** (bis 128 Byte garantiert), z. B. eine `mat4` plus
  `vec4` Farbe – kein Descriptor-Set nötig.
- **Culling**: `cullMode = VK_CULL_MODE_BACK_BIT`,
  `frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE` – und die Wickelrichtung der
  Dreiecke entsprechend definieren.

Rotation ohne Timer-Philosophie: `QElapsedTimer` in `initResources()` starten
und in `startNextFrame()` den Winkel daraus berechnen; anschließend
`requestUpdate()` erneut aufrufen, wenn eine Animation laufen soll. (Ohne
`requestUpdate()` rendert `QVulkanWindow` nur bei Bedarf.)

### 2.2 Beleuchtung

- Normale als drittes Vertex-Attribut (`VK_FORMAT_R32G32B32_SFLOAT`, `location = 2`).
- Im Fragment-Shader: Lambert (`max(dot(N, L), 0.0)`), optional Blinn-Phong.
- Uniform-Block mit `layout(std140, binding = 0) uniform …` für Lichtposition,
  -farbe und Kameraposition; UBO-Größe an `minUniformBufferOffsetAlignment`
  ausrichten, sobald mehrere Objekte pro Frame zeichnen.
- Wichtig bleibt der Farbraum: Lichtrechnung linear, Ausgabe linear, sRGB
  kommt erst durch das Swapchain-Format.

### 2.3 Modelle laden

- `tinyobjloader` (Header-only) oder `assimp` einbinden.
- Meshdaten in Device-lokale Buffer hochladen (Staging-Buffer-Muster aus
  Kapitel 1.3).
- Materialien als Texturen + Sampler; pro Material ein Descriptor-Set.
- Index-Typ dynamisch wählen (`uint16_t` bis 65535 Vertices, sonst `uint32_t`).

---

## Kapitel 3: Compute-Shader (Bauplan)

Compute ist in Vulkan ein eigener Pipeline-Typ, aber dieselbe Infrastruktur:

1. `VkComputePipelineCreateInfo` mit einem GLSL-Compute-Shader
   (`layout(local_size_x = 64) in;`).
2. Storage-Buffer (`VK_BUFFER_USAGE_STORAGE_BUFFER_BIT`) als Ein-/Ausgabe,
   per Descriptor-Set gebunden.
3. `vkCmdBindPipeline(VK_PIPELINE_BIND_POINT_COMPUTE)`,
   `vkCmdBindDescriptorSets`, `vkCmdDispatch(groups, 1, 1)`.
4. `VkBufferMemoryBarrier` zwischen Compute und Grafik (oder
   `vkCmdPipelineBarrier` mit `COMPUTE_SHADER` → `VERTEX_SHADER`).
5. Ergebnis testen: in einen host-sichtbaren Buffer kopieren und mappen –
   oder direkt als Vertex-Buffer weiterverwenden (Partikel, instancing).

Da `QVulkanWindow` pro Frame nur einen Grafik-Command-Buffer liefert, lohnt
sich für Compute ein eigener Command-Buffer aus `graphicsCommandPool()`, der
vor dem Frame submittet und per Fence abgewartet wird – das Muster ist
dasselbe wie beim Textur-Upload in Kapitel 1.3.

---

## Kapitel 4: Compute in der Praxis – Push-Constants und Dispatch-Architektur

Dieses Kapitel hält den aktuellen Stand der Simulation fest: das Layout der
Push-Constants für `publish.comp` und einen Vorschlag, wie mehrere
Compute-Dispatches organisiert werden, ohne dass jeder Aufruf dieselben
150 Zeilen Boilerplate mitschleppt.

### 4.1 Push-Constants: Box und Anzahl

`publish.comp` kopiert pro Atom `pos`, `vel` und `acc` in den Output-Buffer.
Zusätzlich braucht der Shader die Simulationsbox und die Atomzahl. Beides geht
als Push-Constant mit – 16 Byte, kein zusätzlicher Uniform-Buffer.

Der GLSL-Block:

```glsl
layout(push_constant) uniform PushConstants
{
    vec3 box;    // Offset  0
    uint count;  // Offset 12
} pc;
```

**Warum diese Reihenfolge?** In std430 hat ein `vec3` ein 16-Byte-Alignment,
belegt aber nur 12 Byte. Steht es am Anfang, passt `count` direkt dahinter bei
Offset 12; der Block ist 16 Byte groß. Stünde `count` zuerst, müsste die Box
wegen des Alignments bei Offset 16 beginnen – der Block wäre 28 Byte groß und
zwischen beiden Feldern läge unsichtbares Padding.

Am kompilierten SPIR-V lässt sich das prüfen:

```bash
spirv-dis build/shaders/publish.comp.spv | grep 'OpMemberDecorate %_struct_19'
# OpMemberDecorate %_struct_19 0 Offset 0
# OpMemberDecorate %_struct_19 1 Offset 12
```

Die Pipeline deklariert den Range mit derselben Größe:

```cpp
mPublishPipeline = mEngine->pipelineFactory()->createComputePipeline
(
    mEngine->renderShaderDir() + "publish.comp.spv",
    bindings,
    2,
    sizeof(Math::vec3) + sizeof(uint32_t)   // 16 Byte
);
```

Gepusht wird in derselben Reihenfolge, ohne Padding-Struct:

```cpp
vkCmdPushConstants
(
    commandBuffer,
    mPublishPipeline->layout(),
    VK_SHADER_STAGE_COMPUTE_BIT,
    0,
    sizeof(box),
    &box
);

vkCmdPushConstants
(
    commandBuffer,
    mPublishPipeline->layout(),
    VK_SHADER_STAGE_COMPUTE_BIT,
    sizeof(box),          // 12
    sizeof(mAtomCount),   // 4
    &mAtomCount
);
```

`sizeof(box)` ist 12, also landet `count` exakt bei Offset 12. Der deklarierte
Push-Range muss beide Felder abdecken, deshalb 16 Byte und nicht nur
`sizeof(uint32_t)`.

**Merksatz:** Die Reihenfolge im GLSL-Block ist das Layout. Wer `vec3` und
`float`/`uint` kombiniert, stellt den `vec3` nach vorn – dann bleibt der Block
dicht und es braucht kein Padding.

### 4.2 Der Copy-Dispatch ist zu groß

`Simulator::puplishOutPut()` ist rund 160 Zeilen lang. Simulationsspezifisch
sind davon nur wenige:

- Box und Atomzahl holen,
- zwei Buffer in das Descriptor-Set schreiben,
- `vkCmdDispatch` mit der Gruppenzahl aufrufen.

Der Rest ist bei jedem Dispatch identisch:

1. Validieren (Device, Pipeline, Buffer vorhanden).
2. `VkDescriptorBufferInfo` und `VkWriteDescriptorSet` aufbauen.
3. Command-Pool auf der richtigen Queue-Familie anlegen.
4. Command-Buffer allozieren, `vkBeginCommandBuffer`.
5. Pipeline und Descriptor-Set binden, Push-Constants setzen, dispatchen.
6. `vkEndCommandBuffer`, `vkQueueSubmit`, `vkQueueWaitIdle`.
7. Pool wieder zerstören.

Das ist der Grund, warum die Funktion so lang wirkt: **Wie** ein Dispatch
abläuft, ist mit **was** berechnet wird, vermischt. Die Pipeline-Erzeugung
selbst ist dagegen schon kompakt und muss nicht angefasst werden.

**Stand der Umsetzung:** Der Boilerplate steckt jetzt in `Gpu::ComputeContext`
(`src/Gpu/ComputeContext.h`). Der Context besitzt Command-Pool, Command-Buffer
und Fence, schreibt Storage-Buffer in das Descriptor-Set und kapselt
`begin()`, `bind()`, `push()`, `dispatch()` und `submitAndWait()`. Der unten
skizzierte `ComputeDispatcher` heißt in der Umsetzung also `ComputeContext` und
deckt die Bausteine A und B ab. `puplishOutPut()` enthält nur noch die
simulationsspezifischen Zeilen; Pool und Command-Buffer werden nicht mehr pro
Dispatch neu angelegt. Das Bündeln mehrerer Dispatches (Baustein C) bleibt der
nächste Schritt.

#### Zielbild: drei kleine Bausteine

Keine generische Engine, keine Reflection, kein neues Framework – nur drei
Bausteine, die den immer gleichen Ablauf einmal kapseln.

**A) `ComputePipeline` bindet Buffer selbst**

Statt in jedem Job `VkDescriptorBufferInfo` und `VkWriteDescriptorSet` von Hand
zu bauen, bekommt die Pipeline eine kleine Methode:

```cpp
// Gpu/Pipeline/ComputePipeline.h
bool setStorageBuffer(uint32_t binding, VkBuffer buffer);
```

Sie merkt sich die Buffer pro Binding und schreibt das Descriptor-Set nur dann
neu, wenn sich etwas geändert hat. Dafür muss die Klasse das `VkDevice` (oder
den `Engine*`) aus dem Konstruktor behalten. Der Aufrufer sagt danach nur noch,
*welcher* Buffer an *welchem* Binding liegt.

**B) `ComputeDispatcher` kapselt Pool, Command-Buffer und Submit**

Ein Objekt pro Queue-Familie, einmal angelegt und wiederverwendet:

```cpp
// Gpu/ComputeDispatcher.h
class ComputeDispatcher
{
    public:
        ComputeDispatcher(VkDevice device, uint32_t queueFamilyIndex);
        ~ComputeDispatcher();

        bool begin();
        void bind(const ComputePipeline& pipeline);
        void push(const void* data, uint32_t size);
        void dispatch(uint32_t groupCountX,
                      uint32_t groupCountY = 1,
                      uint32_t groupCountZ = 1);
        bool submitAndWait(VkQueue queue);
};
```

Der Pool bleibt bestehen; pro Dispatch wird nur der Command-Buffer
zurückgesetzt. `bind()` setzt den Push-Offset auf 0, `push()` hängt an und
zählt ihn weiter. Damit verschwinden die Schritte 3, 4 und 7 aus jedem Job.

**C) Mehrere Dispatches bündeln**

Wenn es nicht bei einem Copy bleibt, ist der wichtigste Hebel: **ein
Command-Buffer, viele Dispatches, ein Submit, ein Fence**.

```cpp
dispatcher.begin();

dispatcher.bind(publishPipeline);
dispatcher.push(&publishConstants, sizeof(publishConstants));
dispatcher.dispatch(groupCount);

dispatcher.bind(integratePipeline);
dispatcher.push(&integrateConstants, sizeof(integrateConstants));
dispatcher.dispatch(groupCount);

dispatcher.submitAndWait(computeQueue);
```

Zwischen den Dispatches braucht es nur dann eine Barrier, wenn ein Shader
liest, was der vorherige geschrieben hat – nicht pauschal nach jedem Job.

#### Beispiel: `puplishOutPut()` danach

Der simulationsspezifische Teil bleibt, der Boilerplate verschwindet:

```cpp
bool Simulator::puplishOutPut()
{
    const Math::vec3 box = mParameter->box.load(std::memory_order_relaxed);

    if (mPublishPipeline == nullptr ||
        mAtoms.buffer == VK_NULL_HANDLE ||
        mOutput.buffer == VK_NULL_HANDLE ||
        mAtomCount == 0)
    {
        return false;
    }

    mPublishPipeline->setStorageBuffer(0, mAtoms.buffer);
    mPublishPipeline->setStorageBuffer(1, mOutput.buffer);

    const uint32_t groups = (mAtomCount + kLocalSize - 1) / kLocalSize;

    mDispatcher.begin();
    mDispatcher.bind(*mPublishPipeline);
    mDispatcher.push(&box, sizeof(box));
    mDispatcher.push(&mAtomCount, sizeof(mAtomCount));
    mDispatcher.dispatch(groups);

    return mDispatcher.submitAndWait(mEngine->computeQueue());
}
```

Das ist der ganze Job. Pool, Command-Buffer, Binden, Submit und Aufräumen leben
einmalig im Dispatcher; die Buffer-Zuordnung lebt in der Pipeline.

#### Lebensdauer und Besitz

- `ComputeDispatcher` gehört dem `Simulator` (oder später der `VulkanEngine`,
  wenn mehrere Systeme ihn brauchen) und lebt so lange wie das Device.
- Die `ComputePipeline` muss länger leben als jeder Job; sie gehört weiterhin
  der `PipelineFactory`.
- Das Descriptor-Set gehört der Pipeline. `setStorageBuffer()` schreibt es neu,
  legt es aber nicht pro Dispatch neu an.
- Der Command-Pool gehört dem Dispatcher und wird erst in dessen Destruktor
  zerstört.

#### Wann man *nicht* abstrahieren sollte

- Bei genau einem Dispatch und absehbar keinem zweiten: die langen 160 Zeilen
  sind dann ehrlicher als eine Abstraktion, die nur einen Aufrufer hat.
- Keine `VkWriteDescriptorSet`-Reflection und keine generische „Render
  Graph“-Schicht. Die drei Bausteine decken den Bedarf der Simulation ab.
- Barrieren bleiben explizit. Ein Dispatcher, der automatisch synchronisiert,
  versteckt genau die Stelle, an der man später Fehler sucht.

#### Migrationsreihenfolge

1. `ComputePipeline::setStorageBuffer()` ergänzen – klein, sofort nutzbar.
2. `ComputeDispatcher` aus dem bestehenden Code herausziehen und
   `puplishOutPut()` darauf umstellen.
3. Erst wenn ein zweiter oder dritter Dispatch dazukommt: Jobs in einem
   Command-Buffer bündeln und nur einmal submitten.
4. Barrieren pro Abhängigkeit setzen, nicht pro Dispatch.

---

## Anhang: Resize, Farbraum, Fehlersuche

### Warum es hier keine Resize-Artefakte gibt

Ein klassisches Vulkan-Beispiel baut die Swapchain im Resize-Handler neu und
zeichnet gleichzeitig weiter – dabei entstehen schwarze Streifen, falsche
Seitenverhältnisse oder Abstürze, weil Images noch in Benutzung sind.
`QVulkanWindow` löst das anders:

- Beim nächsten `startNextFrame()` prüft es, ob `swapChainImageSize()` noch zur
  Fenstergröße passt, und baut die Swapchain sonst inklusive Framebuffern neu.
- Das Image-Layout und die Synchronisation des Swapchain-Images sind bereits
  gesetzt; der Renderer sieht nur „aktueller Command-Buffer, aktueller
  Framebuffer, aktuelle Größe“.
- Deshalb: **kein** eigenes Swapchain-Rebuild, **kein** `vkDeviceWaitIdle` im
  Resize-Handler. Nur `requestUpdate()` anstoßen – mehr nicht.

Voraussetzung ist, dass die Pipeline nicht von der Fenstergröße abhängt:
Viewport und Scissor sind dynamisch (`VK_DYNAMIC_STATE_VIEWPORT`,
`VK_DYNAMIC_STATE_SCISSOR`) und werden pro Frame gesetzt.

### sRGB in drei Sätzen

Die Swapchain nutzt ein `*_SRGB`-Format. Shader-Ausgabe und Clear-Werte sind
damit **linear**; die Hardware kodiert beim Schreiben nach sRGB. Wer eine
Wunschfarbe als Hex-Wert hat, rechnet sie vorher nach linear um (Formel im
Fragment-Shader oben, Clear-Wert: `#292A30` → `{0.0223, 0.0234, 0.0295}`).
Texturen im Format `*_SRGB` liefern beim Sampling automatisch lineare Werte.

### Validation Layer richtig lesen

Die Meldungen nennen immer die verletzte Regel (`VUID-…`) und einen Link in
die Spezifikation. Praktisch sind drei Kategorien:

1. **Struktur unvollständig** (`pDepthStencilState is NULL`, fehlende
   `sType`): Feld ergänzen.
2. **Ressource falsch benutzt** (falsches Image-Layout, Buffer ohne
   passendes Usage-Flag): Übergang bzw. Flag korrigieren.
3. **Umgebung passt nicht** (SPIR-V-Version, nicht aktiviertes Feature):
   `--target-env` und `setApiVersion()` angleichen oder Feature aktivieren.

### Debug-Checkliste

- Bleibt das Fenster schwarz? `initResources()` prüfen: Wird die Pipeline
  wirklich erzeugt (`VkResult` loggen)?
- Wird nichts gezeichnet? Renderpass begonnen, Pipeline gebunden, Viewport
  gesetzt, Buffer gebunden, `frameReady()` aufgerufen?
- Sieht alles „verkehrt“ aus? Wickelrichtung/Culling, UV-Ursprung, fehlender
  Tiefentest.
- Ist es zu hell/dunkel? sRGB vs. linear.
- **Fehlt `QVulkanWindow` im Build?** Dann wurde Qt ohne Vulkan gebaut
  (`QT_CONFIG(vulkan)`); ein Qt-Build mit Vulkan-Unterstützung verwenden.
- Hängt die App beim Beenden? `releaseResources()` muss alle Objekte
  freigeben, die die GPU noch benutzen könnte – vorher `vkQueueWaitIdle`
  bzw. auf Fences warten.

### Referenzen

- Khronos: Vulkan Specification & Validation Layer Dokumentation
- Qt: `QVulkanInstance`, `QVulkanWindow`, `QVulkanWindowRenderer`
- Das Metal Tutorial (metaltutorial.com) als thematische Vorlage
