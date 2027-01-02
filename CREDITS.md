# Credits

- **Samir Nuri**: [ps2-web-recomp](https://github.com/snuri00/ps2-web-recomp), the recompiler and the runtime this began with (MIT).
- **exoteric33**: [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp), the native version this project is built on (MIT,
  commit `041bc89`; what was changed since is in this repository).
- **Michael** of the Musou Warriors Discord: the PCSX2 patches for Xtreme Legends showed the way. "Load original" without the original
  disc in the tray uses the address from those patches, and they showed where the game decides about names and life bars, the pause of a
  Musou attack, the kills of the lightning orb, the computer's parry and the charging of the gauge.
- **jpd002**: the VLC tables of the film decoder come from [Play!](https://github.com/jpd002/Play-) (BSD 2-clause, notice in
  `native/ps2-native-recomp/runtime/src/ipu/NOTICE`).
- **AMD**: the upscaling is written after [FidelityFX Super Resolution 1.0](https://github.com/GPUOpen-Effects/FidelityFX-FSR) (MIT, notice in
  `native/licenses/fidelityfx-fsr.txt`).
- **Claude** (Anthropic) and **Codex** (OpenAI) wrote much of the code and the patches, directed and tested by the project's owner.

In the ready-made zip, each under its own licence (the texts are in `native/licenses`, Python's is in its folder):
[llvm-mingw](https://github.com/mstorsjo/llvm-mingw) with [LLVM](https://llvm.org) and the [mingw-w64](https://www.mingw-w64.org) runtime,
[Python](https://www.python.org), [SDL2](https://www.libsdl.org), [wgpu-native](https://github.com/gfx-rs/wgpu-native) and the
[DirectX Shader Compiler](https://github.com/microsoft/DirectXShaderCompiler). Of the compiler only the parts a game needs are there.
wgpu-native was changed in two places, so that it takes less of the graphics card's memory (`native/graphics-library`); none of the others was changed.

Dynasty Warriors 4, Xtreme Legends and Empires were made by Omega Force and published by Koei.

The pictures, the lettering and the font of the launcher are the game's own. They are read from your disc when the launcher opens and are not in this download.
