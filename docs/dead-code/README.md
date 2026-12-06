# Dead code / reference

This folder is **not part of the build**. It keeps code that is no longer wired
into the application but is still useful as a reference.

## `CpuSimulator.cpp` / `CpuSimulator.h`

The original CPU Barnes–Hut simulator. The active simulation path lives in
`src/Simulation/` (`Simulator` + `TreeBuilder`, running on the GPU).

The files are kept for reference only and will not compile as-is: helper files
that were used exclusively by the CPU simulator (e.g. `InOutPutManager`) have
been removed from the project.
