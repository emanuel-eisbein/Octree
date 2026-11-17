# Tutorial-Beispielprojekt

Eigenständiges Qt-6/Vulkan-Projekt zu **[`docs/vulkan-qt-tutorial.md`](../docs/vulkan-qt-tutorial.md)**.
Es enthält den kompletten, getesteten Stand bis Kapitel 1.3: texturiertes Quad
mit Index-Buffer, Staging-Upload, Sampler und Descriptor-Set.

Es liegt bewusst in einem Unterverzeichnis und ist vom Hauptprojekt im
Wurzelverzeichnis unabhängig – die Anwendung dort bleibt ein reiner
Clear-Renderer.

## Bauen und starten

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/VulkanQt
```

Voraussetzungen unter Linux: Qt 6 (Widgets/Gui) mit Vulkan-Support,
Vulkan-Loader + Header, `glslc` (`glslang-tools`), optional
`vulkan-validationlayers`. Fehlt `glslc`, nimmt das CMake automatisch
`glslangValidator`.

Der Shader-Build läuft automatisch: `glslc` (oder `glslangValidator`) erzeugt
`build/shaders/*.spv`, `qt_add_resources()` bettet sie als
`:/shaders/triangle.vert.spv` bzw. `:/shaders/triangle.frag.spv` ein.

### macOS (Apple Silicon)

macOS hat kein natives Vulkan; die Anwendung läuft über **MoltenVK**
(Vulkan → Metal). Wichtig:

- Qt muss mit Vulkan gebaut sein. Die offiziellen Qt-Installer-Binaries
  enthalten es **nicht**; Homebrew's `qtbase` schon.
- Der Build sucht Header und `libMoltenVK.dylib` und setzt daraus
  `QT_VULKAN_LIB` (CMake-Option `VULKAN_MOLTENVK`, unter Apple automatisch
  `ON`).

```bash
brew install qtbase vulkan-headers molten-vk shaderc
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/VulkanQt
```

Alternativ das LunarG Vulkan SDK installieren und `VULKAN_SDK` setzen. Wer
statt des direkten MoltenVK-Ladens den Loader benutzen will:
`brew install vulkan-loader`, mit `-DVULKAN_MOLTENVK=OFF` bauen und
`VK_ICD_FILENAMES=/opt/homebrew/etc/vulkan/icd.d/MoltenVK_icd.json` setzen.
Details und Stolpersteine stehen im macOS-Abschnitt von
[`docs/vulkan-qt-tutorial.md`](../docs/vulkan-qt-tutorial.md).

## Dateien

```
src/
├── main.cpp                 QVulkanInstance (API 1.2) + QApplication
├── Gui/
│   ├── MainWindow.*         Fenster mit GPU-Ansicht + Side-Panel
│   └── GpuView.*            QWidget, das das QVulkanWindow einbettet
└── Gpu/
    ├── VulkanWindow.*       QVulkanWindow-Subklasse (Renderer, Resize)
    ├── VulkanRenderer.*     Pipeline, Buffer, Textur, Descriptors
    └── shaders/             GLSL-Quellen
```

## Erwartetes Bild

Mintgrünes/smaragdgrünes Schachbrett auf `#292A30`. Beim Resize wird die
Swapchain von `QVulkanWindow` neu aufgebaut; Viewport und Scissor sind
dynamisch, deshalb bleibt das Bild ohne Artefakte.

Vertex-Daten werden beim Start über einen Staging-Buffer in device-lokalen
Speicher (VRAM; auf Apple Silicon Unified Memory) kopiert; die Textur macht
das in `createTexture()` genauso.

Läuft der Validation Layer (sofern installiert), sollte die Konsole leer
bleiben. Typische Fehler und ihre Ursachen stehen im Anhang des Tutorials.
