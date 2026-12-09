# Knight Lore: Vulkan 1.3 Edition

A complete, high-craft 3D isometric reimagining of the classic ZX Spectrum masterpiece **Knight Lore**, built from the ground up using **Vulkan 1.3 Core** and modern GPU-driven rendering techniques.

## Features
- **Vulkan 1.3 Core & Modern Architecture**: Dynamic Rendering (`vkCmdBeginRendering`), Synchronization2 (`vkCmdPipelineBarrier2`), Extended Dynamic State, and Buffer Device Address.
- **Procedural PBR Synthesizer**: Runtime procedural generation of Albedo, Normal, ORM, and Emissive textures into a Bindless Texture Array.
- **The Castle & Quest**: 16+ interconnected Gothic chambers, dynamic Day/Night 40-day cycle, Sabreman / Werewolf transformation mechanics, and the Wizard's Cauldron artifact collection quest.
- **Advanced GPU Rendering**: Shadow Atlas, G-Buffer MRT, Screen-Space GTAO, Deferred Cook-Torrance GGX PBR, Volumetric God Rays, Multi-Mip Bloom, and Retro ZX Spectrum CRT/Attribute mode.

## Controls
- **Movement**: `WASD` or Arrow Keys (Isometric directions)
- **Jump**: `Space`
- **Pickup / Drop**: `E` or `Enter`
- **Toggle Debug & Graphics Panel**: `F1`
- **Restart Game**: `R`

## Build Instructions
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/app
```

## License
MIT License (derived from Sascha Willems Vulkan samples).
