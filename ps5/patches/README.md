# Patches to the PS5 stack this title is built on

PSSwanStation is built from four parts whose newest changes are not on their own
GitHub repositories yet. Their source is kept here instead, as each part's
commits on top of a revision its repository has (`BASE` in each folder), in
`git format-patch` form. Applied in order with `git am`, they give exactly the
tree this title was built from, and with
`git -c user.name=Claude -c user.email=noreply@anthropic.com am --committer-date-is-author-date`
the very revisions named below:

| Folder | Repository and base | Gives (the revision `licenses/components.json` names) |
| --- | --- | --- |
| `PS5_Mesa/` | [mihawk-99/PS5_Mesa](https://github.com/mihawk-99/PS5_Mesa) at `75238ae4db32` | `b13a4c0b3e6a`: PS5_Mesa main of 2026-11-17 (Mesa 27.0.0-devel, its buffers kept until the GPU is done with them, a cached pipeline that lost a stage compiled again, VK_EXT_memory_budget from what the whole process holds of the pool) with Crux2's patches 0001-0004, 0010-0017 and 0021-0024 (Crux2's `ps5/patches/mesa-27`): the GFX10.1 workarounds, 119.88 Hz on a VRR display, variable refresh on request, new buffers zeroed with non-temporal stores on request (`RADV_PS5_STREAM_ZERO`), the acquire wait statistics, direct memory from the top of the pool on request (`RADV_PS5_TOP_DOWN`), what the GPU is done with given back before a buffer is made (0024's first half; its wait after a failed allocation PS5_Mesa main already has); OGBox's HDR10 framebuffers on request; then OGBox's 0025 (OGBox by Press5elect), Mesa main merged up to `05eb1dc97c0` (2026-11-20) with 20 later upstream fixes picked one by one (up to `afec8ff3038`, 2026-11-28), OGBox's 0026, the video-out open and the 119.88 Hz configure timed in the log; then PS5_Mesa main's two commits of after 2026-11-17 (Mihawk's: GC 10.1.3's NGG and compute geometry shader faults, geometry shader scratch in video memory) and 0023, Mesa main up to `7f2a03c1b5e` (2026-12-22) in the folders RADV is built from, with what the console needs kept (its message says what); 0024, Mesa main up to `06936322792` (2026-12-28) in the same way; then, from Cemu-PS5 and OGBox (Press5elect): 0025, "completed" can't run ahead of the GPU, 0026, a wait ends soon after the GPU does, 0027, AGC is called from a thread of its own (`RADV_PS5_SUBMIT_THREAD=0` calls it in place) |
| `PS5_Vulkan/` | [mihawk-99/PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan) at `7f492b4c6f67` | `7b4e18d09ab8`: its Mesa pin moved to the revision above, the payload SDK pinned at `88d6e41`, Mesa's `amd-options` |
| `PS5_PayloadSDK/` | [mihawk-99/PS5_PayloadSDK](https://github.com/mihawk-99/PS5_PayloadSDK) at `88d6e41ec7ee` | no revision: a patch to `crt/`, applied by `ps5/tools/helper-sdk.sh` for the start-up code of the two helpers (`sandbox-elevator.elf`, `notify-relay.elf`): firmware 14.23 to 14.42 and three faults, from the upstream SDK. Not in `git am` form |
| `PS5_VKHomebrewUI/` | [mihawk-99/PS5_VKHomebrewUI](https://github.com/mihawk-99/PS5_VKHomebrewUI) at `2188642afbcc` | `b05fe83e74f4`: an image may turn inside its rect |

```sh
git clone https://github.com/mihawk-99/PS5_Mesa && cd PS5_Mesa
git checkout "$(cat ../PSSwanStation/ps5/patches/PS5_Mesa/BASE)"
git am ../PSSwanStation/ps5/patches/PS5_Mesa/*.patch
```

Mesa's licences apply to the Mesa patches (its PS5 winsys is MIT); two of
Crux2's come from PS5CEMU-HAR under GPL-3.0, and HDR10
framebuffers on request is OGBox's (Press5elect), after VLC for PS5's
`patches/mesa/0001-videoout-hdr10.patch` (ZiZc3, GPL-3.0). The PS5_Vulkan and
PS5_VKHomebrewUI patches are GPL-3.0-or-later. Crux2's own changes: Crux2 by
Press5elect.
