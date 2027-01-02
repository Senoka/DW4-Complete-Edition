# The graphics library

The game draws through [wgpu-native](https://github.com/gfx-rs/wgpu-native) v29.0.1.1 (MIT or Apache 2.0, both texts are in `native/licenses`), changed in two places.

It asks the graphics card for memory in blocks, for buffers, for textures and for render targets apart. As it comes, a block has 128 MB and the next one 256. Our main menu held 741 MB that way,
which is a lot for a card with 2 GB. With `memory-blocks.patch` a block has 4 to 16 MB.

`host-blocks.patch` keeps the blocks in the computer's own memory, which pictures are sent through, as large as they were (64 to 128 MB). They would shrink along
with the others, and a picture of a very large crowd may not fit into them any more.

To build it yourself: fetch the tag `v29.0.1.1`, `git apply memory-blocks.patch`. Put the sources of `wgpu-hal` 29.0.3 beside it, apply
`host-blocks.patch` there and name that folder in `Cargo.toml` (`[patch.crates-io]`, `wgpu-hal = { path = "../wgpu-hal" }`). Then
`cargo build --release --target x86_64-pc-windows-gnullvm` with llvm-mingw as the linker, and put `libwgpu_native.a` into
`native/ps2-native-recomp/third_party/wgpu-native/lib`. The unchanged library works as well, the game only takes more memory then.

For tests: `PS2_GPU_BLOCKS=0` takes blocks as the unchanged library does, `PS2_GPU_BLOCKS=8-32` blocks of 8 to 32 MB, `PS2_GPU_HOST_BLOCKS=2-8` the
same for the computer's own memory.
