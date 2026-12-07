# VulkanQt

A C++20 / Qt 6 / Vulkan desktop application that simulates an N-body system
with a Barnes–Hut octree and renders it as instanced spheres. The complete
per-step simulation — tree build, centre-of-mass reduction, force evaluation,
predictor–corrector integration, periodic wrapping and render-instance
publication — runs on the GPU.

The project started as a hands-on Vulkan/Qt port of a Metal tutorial and grew
into a GPU compute playground. The German companion documents live in
[`docs/`](docs/).

> **Branch note:** This is the Linux/Vulkan implementation (`linux-vulkan`).
> Linux is the primary development platform; the same sources also produce the
> packaged Windows build (see [Windows](#windows)). The early macOS/Metal
> prototypes are not part of this repository.

## Features

- **GPU-resident Barnes–Hut simulation** with a BFS octree built entirely in
  compute shaders.
- **Predictor–corrector integrator** with a configurable Barnes–Hut opening
  angle (`theta`).
- **Adaptive timestep** driven by the maximum acceleration and the number of
  corrector passes.
- **Instanced rendering** of all atoms as spheres (100,096 atoms by default).
- **Separate compute queue** so simulation and rendering can submit without a
  shared lock.
- **MSAA** (4× on the test system), depth testing and Blinn–Phong-style
  lighting.
- **Runtime controls** for sphere scale, light/material colours and lighting
  intensities.
- **xyz import/export** through *File > Open…* and *File > Save…*.
- **Linux and Windows packages**: a native Linux build plus an MSVC `.exe`
  with Qt and Vulkan DLLs, shaders and example data, built by GitHub Actions.
- **Vulkan validation layer** enabled automatically when available.

## Requirements

| Dependency | Notes |
| --- | --- |
| CMake | ≥ 3.24 |
| C++ compiler | C++20 |
| Qt 6 | `Widgets` and `Gui`, built with Vulkan support |
| Vulkan | loader + headers, Vulkan 1.2-capable driver |
| GLM | header-only matrix/vector maths |
| stb_image | header-only image loader (`stb/stb_image.h`) |
| GLSL compiler | `glslc` (preferred) or `glslangValidator` |

On Debian/Ubuntu the packages are roughly:

```sh
sudo apt install cmake g++ qt6-base-dev libvulkan-dev vulkan-tools \
                 glslc libglm-dev libstb-dev
```

The application has been built and tested on Linux with Mesa/RADV. It uses
`QT_QPA_PLATFORM=xcb` because native Wayland cannot embed the `QWindow` used
by `QVulkanWindow` inside a widget.

## Build

```sh
cmake -S . -B build
cmake --build build -j
```

Shaders are compiled to `build/shaders/*.spv` and loaded relative to the
executable, so keep the `shaders/` folder next to the binary. The build also
copies `src/resources/` to `build/resources/`.

### Windows

A ready-to-run Windows package is built by GitHub Actions on every push
(`.github/workflows/build.yml`). The latest package can be downloaded without a
GitHub login:

**https://github.com/emanuel-eisbein/Octree/releases/download/latest-build/VulkanQt-windows-x64.zip**

The same release also contains `VulkanQt-linux-x64.tar.gz`. The `latest-build`
release is replaced on every successful build. The Actions artifacts are still
available, but GitHub requires a login to download those.

The zip contains `VulkanQt.exe`, the Qt, Vulkan and MSVC runtime DLLs, the
shaders, `resources/` and the example configuration `default.xyz`. Unpack it
anywhere and start `VulkanQt.exe`; the target machine only needs Windows 10/11
x64 and a Vulkan-capable graphics driver. No Visual C++ redistributable has to
be installed.

The CI also runs a smoke test on the GPU-less runner: SwiftShader provides a
software Vulkan device, the packaged executable is started, and the step fails
if the process exits during startup or the window never appears. Details are in
the `Smoke test` step of the workflow.

For a local Windows build use the *x64 Native Tools Command Prompt for VS 2022*
and Ninja (single-config, so the executable sits next to `shaders/`):

```bat
cmake -S . -B build-win -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_PREFIX_PATH=C:/Qt/6.8.0/msvc2022_64
cmake --build build-win
```

Qt 6 for MSVC 2022, the Vulkan SDK, GLM and stb_image must be installed; the
Vulkan SDK has to be in `PATH` so that `glslc` is found. The application is
linked as a GUI application, so no console window appears. Pass
`-DVULKANQT_CONSOLE=ON` to keep the console with the timing and validation
output. `default.xyz` is generated in the build directory as an example
configuration; load it with **File > Open**.

## Run

```sh
./build/VulkanQt
```

On launch a single sphere is shown. Press **Start** in the *Main Control*
panel to initialise the simulation and switch to the instanced atom scene.
Press **Stop** to halt it.

Without an input file the start state is generated procedurally: a thin disc
rotating around the z axis, controlled by `Atoms`, `Mean free path` and
`Angular Momentum`. *File > Open…* replaces it with positions, velocities and
box size from an xyz file; *File > Save…* writes the last simulated state in
the same format. Both actions are disabled while the simulation runs.

## Controls

| Input | Action |
| --- | --- |
| Left mouse drag | Rotate the scene |
| Right mouse drag | Roll around the view axis |
| Mouse wheel | Change the field of view |
| `F11` | Toggle fullscreen |
| `Ctrl` + `\` | Show/hide the side panel |
| `Ctrl` + `O` / `Ctrl` + `S` | Open / save an xyz configuration (disabled while running) |
| **Start / Stop** | Start or stop the simulation worker |
| **Sphere scale** | Scale the rendered atom radius |

The **View → Main Control / Light Control** menu switches the side panel.
The light panel exposes base/light/ambient colours plus light, ambient,
diffuse and specular intensity and shininess.

## Simulation pipeline

Each simulation step is a sequence of compute dispatches. Intermediate data
stays in device-local buffers; the host only reads small scalars (the maximum
corrector error and the maximum acceleration) from host-visible buffers.

1. **`wrapPositions.comp`** — fold positions back into the periodic box
   (`p -= box * floor(p / box + 0.5)`).
2. **`TreeBuilder`** — build the BFS octree level by level on the GPU, then
   sort the atoms into tree order.
3. **`firstIntegral.comp`** — predictor step for positions.
4. **`Averager`** — centre of mass and total mass per branch.
5. **Corrector loop**
   - **`enerGrad.comp`** — Barnes–Hut force and potential per atom.
   - **`secondIntegral.comp`** — corrector update and per-atom error.
   - **`Averager`** — refresh branch centres of mass.
   - **`reduceMaxError.comp`** — maximum corrector error.
6. **`reduceMaxAcceleration.comp`** — maximum acceleration magnitude, used by
   the adaptive timestep controller.
7. **`integrateVelocities.comp`** — velocity update.
8. **`updateInstances.comp`** — publish positions/velocities/accelerations
   into the render instance buffer.

### Adaptive timestep

The controller keeps the average number of corrector passes in the range
**2–4**:

- a single pass above 4 reduces `dt` by 10 %, above 10 by 25 %, above 20 by
  50 %;
- a smoothed average below 2 increases `dt` by 5 %;
- an acceleration-based safety limit caps the step:
  `dt ≤ 0.5 * sqrt(dtAccelerationTolerance / aMax)`.

The parameters live in [`src/Simulation/Parameter.h`](src/Simulation/Parameter.h):
`dt` (start value), `adaptiveDt`, `dtMin`, `dtMax`,
`dtAccelerationTolerance` and the read-only `currentDt`.

### Data layout

[`src/Simulation/Structures.h`](src/Simulation/Structures.h) is the single
source of truth for the data shared between C++ and GLSL. The GLSL side uses
only scalar `float`/`uint` members so the `std430` layout is dense and
predictable; `static_assert`s pin down sizes and offsets on the C++ side.

## Configuration

Most simulation parameters are compile-time defaults in
`src/Simulation/Parameter.h`:

| Field | Default | Meaning |
| --- | --- | --- |
| `nAtoms` | `100096` | number of particles |
| `freelength` | `100` | mean spacing used to size the box |
| `angularMomentum` | `0.028` | rotation speed of the procedural start disc |
| `theta` | `1.0` | Barnes–Hut opening criterion |
| `dt` | `5e-4` | initial/base timestep |
| `adaptiveDt` | `true` | enable adaptive timestep |
| `dtMin` / `dtMax` | `1e-6` / `1e-1` | timestep bounds |
| `dtAccelerationTolerance` | `1e-1` | acceleration-based step limit |

The *Main Control* panel exposes atom count, mean free path, angular momentum,
base timestep, sphere scale and the record options; the remaining parameters
are edited in the header. Changing atom count, mean free path or angular
momentum discards a loaded input file, so the next **Start** generates the
start state procedurally again.

The build generates `build/default.xyz` as an example configuration
(100,096 uniformly distributed atoms, mean spacing 100, zero velocity). It is
not loaded automatically.

## Project layout

```
src/
  Gpu/            Vulkan engine, buffer/pipeline factories, compute context,
                  renderer, meshes and textures
  Graphics/       scenes, render objects, geometry and vertex formats
  Gui/            Qt widgets: main window, embedded Vulkan window,
                  control panels and camera transform
  Simulation/     parameter block, shared structures, GPU tree builder,
                  averager, force pass, simulator and compute shaders
  Math/           GLM-based helpers
tools/
  generate_default_atoms.py   example xyz generator (build/default.xyz)
.github/
  workflows/build.yml         Linux + Windows CI and Windows deployment
docs/
  vulkan-qt-tutorial.md      German Vulkan/Qt tutorial
  gpu-simulation-guide.md    German guide to the GPU Barnes–Hut port
```

## Documentation

- [`docs/vulkan-qt-tutorial.md`](docs/vulkan-qt-tutorial.md) — a German
  Vulkan + Qt 6 tutorial aimed at developers coming from Metal.
- [`docs/gpu-simulation-guide.md`](docs/gpu-simulation-guide.md) — a German
  walkthrough of porting the CPU Barnes–Hut simulator to the GPU.

## Notes and limitations

- Linux is the primary target; the Windows x64 package is built by CI and has
  seen less testing on real hardware and driver combinations.
- The startup disc and the example file `default.xyz` are two separate things:
  the disc is generated at runtime, the file is only an import example.
- Simulation data is single precision (FP32) with 32-bit atomics for broad
  desktop-GPU compatibility.
- `CpuSimulator` is kept as a non-built reference implementation under
  `docs/dead-code/` and is not wired into the application.
- No license file is currently included.
