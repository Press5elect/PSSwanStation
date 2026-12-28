# Building PSSwanStation

The build needs four checkouts beside this repository and a `deps-src/` folder of libraries.
The PS5_Mesa, PS5_Vulkan and PS5_VKHomebrewUI revisions are ours, kept as patches in
[`../../patches`](../../patches/README.md) on revisions GitHub has; everything else is a public
revision or release. The layout, all in one parent folder:

```
PSSwanStation/       this repository, branch ps5-port
PS5_Mesa/            mihawk-99/PS5_Mesa + ps5/patches/PS5_Mesa
PS5_Vulkan/          mihawk-99/PS5_Vulkan + ps5/patches/PS5_Vulkan (its .deps/ holds the SDK and RADV)
PS5_PayloadSDK/      mihawk-99/PS5_PayloadSDK (PS5_Vulkan's setup exports its pin from here)
PS5_VKHomebrewUI/    mihawk-99/PS5_VKHomebrewUI + ps5/patches/PS5_VKHomebrewUI
deps-src/            the libraries below
```

## The pins (build 33)

| Part | Revision | From |
| --- | --- | --- |
| PS5_Mesa | `75238ae4db32` + 27 patches = `b13a4c0b3e6a` | PS5_Mesa main of 2026-12-22, Crux2's RADV patches (to its 0024), OGBox's HDR10 framebuffers, Mesa main of 2026-11-20 and 20 later upstream fixes (OGBox's 0025), the video-out open timed (OGBox's 0026), Mesa main `06936322792` (2026-12-28; the folders RADV is built from), the waits for the GPU and the thread that calls AGC (Cemu-PS5's 0039, 0005, 0031; OGBox's 0027-0029) |
| PS5_Vulkan | `7f492b4c6f67` + 9 patches = `7b4e18d09ab8` | Its Mesa pin is the revision above; the payload SDK at `88d6e41` (PS5_PayloadSDK main) |
| PS5_PayloadSDK | `88d6e41ec7ee` + 1 patch, for the two helpers' start-up code only | Firmware 14.23 to 14.42, three faults (upstream's `ca939c8`); `ps5/tools/helper-sdk.sh` makes it, the title keeps the SDK as it is |
| PS5_VKHomebrewUI | `2188642afbcc` + 1 patch = `b05fe83e74f4` | `ps5/tools/build.sh` checks this revision |
| libsmb2 | `e2ee5c9` | sahlberg/libsmb2 master (2026-12-23) |
| libnfs | `b66a925` | sahlberg/libnfs master (2026-12-22) |
| rcheevos | `v12.5.0` | RetroAchievements/rcheevos |
| glslang | `16.7.0` | KhronosGroup/glslang (the in-title compiler for shader presets) |
| mbedTLS | `v3.6.8`, folder `mbedtls-3.6.8`, with submodules | Mbed-TLS/mbedtls (3.6 LTS; 4.x changes the API) |
| FFmpeg | `n9.1`, folder `ffmpeg-n9.1` | github.com/FFmpeg/FFmpeg |
| slang-shaders | `3f4b8a3`, master | libretro/slang-shaders (crt-guest-advanced) |
| libretro-database | `f673228`, master, sparse: `metadat/developer metadat/redump "cht/Sony - PlayStation"` (cone mode keeps `metadat/`'s own files, where the PS1 details list is since 2026-11-07) | libretro/libretro-database |

When a pin moves, change this table, `ps5/patches/README.md` and the CHANGELOG in the same commit.

## Setting it up from nothing

```bash
git clone -b ps5-port https://github.com/Press5elect/PSSwanStation
git clone https://github.com/mihawk-99/PS5_Mesa        # a full clone: blob:none fails git am
git clone https://github.com/mihawk-99/PS5_Vulkan
git clone https://github.com/mihawk-99/PS5_PayloadSDK
git clone https://github.com/mihawk-99/PS5_VKHomebrewUI
```

Each patched part, the same way (the identity and flag give the exact revisions named above):

```bash
cd PS5_Mesa && git checkout -b ours "$(cat ../PSSwanStation/ps5/patches/PS5_Mesa/BASE)" &&
  git -c user.name=Claude -c user.email=noreply@anthropic.com am --committer-date-is-author-date \
  ../PSSwanStation/ps5/patches/PS5_Mesa/*.patch
```

(and the same for `PS5_Vulkan` and `PS5_VKHomebrewUI` with their folders.)

The tools RADV's build needs (Ubuntu 24.04):

```bash
pip install --break-system-packages meson mako
apt-get install rsync bison flex llvm-18-dev libclang-18-dev libclang-cpp18-dev libclc-18-dev libclc-18 libllvmspirvlib-18-dev spirv-tools glslang-tools libpolly-18-dev libclang-rt-18-dev pkg-config libdrm-dev libelf-dev libexpat1-dev zlib1g-dev
```

Then, in `PS5_Vulkan`:

```bash
bash tools/setup-native-dependencies.sh      # the payload SDK at its pin, zlib
bash tools/rebuild-libc.sh                   # sce_module/libc.prx
PS5_MESA_REVISION=$(git -C ../PS5_Mesa rev-parse ours) bash tools/build-radv.sh release
```

The RADV build takes a few minutes; `.deps/native/radv-release/PROVENANCE.txt` names the Mesa
revision and the SDK it was built with.

## A build

```bash
bash ps5/tools/build.sh                                   # build-ps5/dist/PPSA99248
bash ps5/tools/package.sh build-ps5/PSSwanStation-PS5-PPSA99248-build27-testN.zip
```

- A test build is named `build<N>-test<M>`; `BuildNumber` in `ps5/src/main.cpp` is the build.
- A release is built with `RELEASE=1` from committed source only ([`releasing.md`](releasing.md)).
- Shaders of the title's own (`ps5/shaders`) are compiled into `ps5/src/*_spirv.inc` by
  `ps5/tools/make-shaders.sh`, which are committed: run it after changing a shader, and check
  that the other `.inc` files didn't change.
