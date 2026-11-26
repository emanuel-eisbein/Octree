# Vulkan Qt Tutorial - Performance Optimization

## GUI Blocking Issue

When running with large atom counts (e.g., 100,000+ atoms), the GUI becomes unresponsive during initialization because:

1. The `genNormalDistribution()` method in `Inizialiser.cpp` performs computationally expensive random number generation
2. This operation runs synchronously on the main thread
3. With many atoms, the loop processing time increases significantly

## Solutions

1. **Move initialization to background thread** - Ensure all simulation setup runs asynchronously
2. **Parallelize atom generation** - Use multi-threading for atom creation
3. **Add progress indicators** - Show initialization status to users

## Code Changes Required

Modify `Simulator.cpp` to ensure `genNormalDistribution()` is called from a separate thread context, and consider adding async processing in `Inizialiser.cpp`.