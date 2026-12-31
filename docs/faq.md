---
title: FAQ
description: Answers about afmf-linux, the open AMD Fluid Motion Frames for Linux - latency, multi-frame generation, Proton, GPUs, HDR, Gamescope, the licence and why the frame rate is not exactly double.
faq:
  - q: Is afmf-linux really AMD Fluid Motion Frames?
    a: It is the same idea built the same way, driver-level frame generation from the colour buffer at present time using AMD's FidelityFX Optical Flow for the motion and an interpolation pass, applied to any game. It is not AMD's code for the interpolation and it is not affiliated with AMD.
  - q: Does it add latency?
    a: Not noticeably, as with AFMF on Windows. The pacing holds the real frame back by half a frame time so the generated one lands in between, the same thing AMD's implementation does. AFMF_MULTIPLIER=3 and 4 hold it longer, two thirds and three quarters of a frame; at 60 real fps that is 8.3, 11.1 and 12.5 ms at 2x, 3x and 4x, plus the wait for the generated frame on the GPU. AFMF_PACING=0 removes the hold at the cost of an uneven cadence.
  - q: Can it generate more than one frame per real one?
    a: Yes. AFMF_MULTIPLIER=3 or 4 puts two or three generated frames between two real ones, all from one optical flow per real frame. Each further frame costs about 100 microseconds of GPU time at 3440x1440 on an RX 9070 XT and one more swapchain image, and the real frame is held back two thirds or three quarters of a frame instead of half. In MAILBOX the presents above the display's refresh rate are dropped, so the higher values pay off where the real frame rate is low. Under GPU contention the governor takes the extra generated frames away one at a time. The default is 2.
  - q: Does it work with Proton and DirectX games?
    a: Yes. DXVK and vkd3d-proton present through Vulkan, which is where the layer sits.
  - q: Does it need an AMD GPU?
    a: No. It needs a Vulkan 1.1 driver with subgroup basic, arithmetic and quad operations in compute, 32-bit image atomics and r8ui/rg16i storage images; every Mesa driver has them, and a device without them gets a log line and no generation. Tuned on RDNA4 and verified on RDNA3, both with RADV; a user reports it working on an NVIDIA GTX 1050 Ti. RDNA2 and Intel are untested.
  - q: Does it work with the game's own frame generation (FSR 3/4 FG)?
    a: Yes, and keep it on. The layer multiplies whatever the game presents; in Cyberpunk 2077 under vkd3d-proton it only produced companions with the game's frame generation enabled. Leave the in-game setting as you would on Windows with AFMF.
  - q: Can I use it together with lsfg-vk or OptiScaler?
    a: No. Two frame generation layers fight over the same presents. With the lsfg-vk implicit layer installed, Vulkan presentation on our RDNA3 test system hung even with afmf-linux disabled (uninstall it or set DISABLE_LSFGVK=1), and OptiScaler, which replaces the game's upscaler and frame generation inside the game process, does not work together with afmf-linux either.
  - q: Does it work on RDNA3?
    a: Yes. Verified on an RX 7800 XT with the same tests and in Cyberpunk 2077, at about three times the GPU cost per frame of an RX 9070 XT (1.2 ms at 3440x1440), so the gain is smaller when the game already saturates the GPU.
  - q: Does it work with HDR?
    a: HDR10 and scRGB swapchains are interpolated. Whether the game gets HDR at all is decided between Wine, the compositor and Mesa, not by the layer.
  - q: Why is my frame rate not exactly double?
    a: The ceiling is the base the game reaches on Linux without the layer times AFMF_MULTIPLIER (twice by default), minus GPU contention when the game already saturates the GPU. In FIFO at the display's refresh rate there is no free image for companions.
  - q: Does it work with Gamescope?
    a: Yes, with AFMF_GAMESCOPE=1 next to AFMF_ENABLE=1. Gamescope keeps more swapchain images in flight than a desktop compositor, so with the default 2 extra images most presents find no free image for the companion (31 percent generated in a test with gamescope 3.16 at 165 Hz); AFMF_GAMESCOPE=1 asks for 5, which gave every present one, and keeps the layer passive inside the gamescope process itself. The Steam Deck itself (RDNA2, Gamescope as the session) is untested; reports welcome.
  - q: What licence is it under?
    a: The GNU General Public License, version 3 only (GPL-3.0-only), from version 2.1.0 on. You may use, redistribute and modify it under those terms; it comes with no warranty. The releases up to 1.3.2 were published under MIT and remain under it. The vendored FidelityFX Optical Flow shaders keep AMD's MIT licence.
  - q: Is it safe? It loads into every Vulkan process.
    a: It is mapped into every Vulkan process but does nothing unless AFMF_ENABLE=1 is set. It reads only AFMF_* variables, writes files only when AFMF_DUMP_DIR is set, opens no sockets and spawns nothing. See SECURITY.md.
---

# FAQ

{% for item in page.faq %}
## {{ item.q }}

{{ item.a }}
{% endfor %}

## Which games and GPUs has it been tried with?

The [tested hardware and games]({{ '/tested/' | relative_url }}) page lists every case, ours and
users', with the result. Reports from other games, GPUs and compositors are welcome as issues; the
template asks for the log.

## What does the log's "no free image" mean?

The presentation engine had no image to give for the companion, so that real frame went out
alone. It is normal for a game in FIFO that already runs at the display's refresh rate (every slot
is taken) and otherwise rare; a steady count usually means `AFMF_EXTRA_IMAGES` is too low for that
compositor (Gamescope: `AFMF_GAMESCOPE=1`).

## Why 64-bit only?

The layer casts handles to pointers for logging and is built for x86_64. A 32-bit build for
32-bit DXVK titles is possible but not provided.
