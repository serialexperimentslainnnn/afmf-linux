---
title: AMD Fluid Motion Frames for Linux
description: Open-source AFMF for Linux. A Vulkan frame generation layer that doubles, triples or quadruples the frame rate of any game, Proton or native, on AMD RDNA GPUs with RADV.
permalink: /
faq:
  - q: Is afmf-linux really AMD Fluid Motion Frames?
    a: It is the same idea built the same way, driver-level frame generation from the colour buffer at present time using AMD's FidelityFX Optical Flow for the motion and an interpolation pass, applied to any game. It is not AMD's code for the interpolation and it is not affiliated with AMD.
  - q: Does it add latency?
    a: Not noticeably, as with AFMF on Windows. The pacing holds the real frame back by half a frame time so the generated one lands in between, the same thing AMD's implementation does. AFMF_MULTIPLIER=3 and 4 hold it longer, two thirds and three quarters of a frame; at 60 real fps that is 8.3, 11.1 and 12.5 ms at 2x, 3x and 4x, plus the wait for the generated frame on the GPU. AFMF_PACING=0 removes the hold at the cost of an uneven cadence.
  - q: Can it generate more than one frame per real one?
    a: Yes. AFMF_MULTIPLIER=3 or 4 puts two or three generated frames between two real ones, all from one optical flow per real frame. Each further frame costs about 100 microseconds of GPU time at 3440x1440 on an RX 9070 XT, one more swapchain image, and a longer hold of the real frame, two thirds and three quarters of a frame instead of half. The default is 2.
  - q: Does it work with Proton and DirectX games?
    a: Yes. DXVK and vkd3d-proton present through Vulkan, which is where the layer sits. It has been measured with DirectX 12 titles under Proton.
  - q: What licence is it under?
    a: The GNU General Public License, version 3 only (GPL-3.0-only), from version 2.1.0 on. The releases up to 1.3.2 were published under MIT and remain under it. The vendored FidelityFX Optical Flow shaders keep AMD's MIT licence.
  - q: Does it need an AMD GPU?
    a: No. It needs a Vulkan 1.1 driver with subgroup basic, arithmetic and quad operations in compute, 32-bit image atomics and r8ui/rg16i storage images; every Mesa driver has them, and a device without them gets a log line and no generation. Tuned on RDNA4 and verified on RDNA3, both with RADV; a user reports it working on an NVIDIA GTX 1050 Ti. RDNA2 and Intel are untested.
  - q: Is it a kernel module or a Mesa patch?
    a: Neither. It is a Vulkan implicit layer, installed like MangoHud, enabled per game with AFMF_ENABLE=1.
---

# AMD Fluid Motion Frames for Linux

<p class="lead">afmf-linux is an open-source frame generation layer for Linux gaming: the
equivalent of AMD Fluid Motion Frames (AFMF) as a Vulkan implicit layer. It generates one
interpolated frame between every two frames a game presents, so the frame rate on screen doubles;
<code>AFMF_MULTIPLIER</code> makes it two or three, for 3&times; or 4&times;. Any game, Proton or
native. No kernel module, no driver patch. Free software under the GPL, version 3.</p>

<a class="cta" href="{{ '/install/' | relative_url }}">Install</a>
<a class="cta secondary" href="https://github.com/{{ site.repository }}" rel="noopener">Source on GitHub</a>

<div class="numbers">
  <div><strong>2&times;-4&times;</strong><span>frames on screen: one generated for every real frame by default, two or three with <code>AFMF_MULTIPLIER</code></span></div>
  <div><strong>0.7 ms</strong><span>GPU time per frame at 3440&times;1440 on an RX 9070 XT, flow at full resolution, off the game's queue</span></div>
  <div><strong>~10 &micro;s</strong><span>of the game's thread per frame; the rest runs on the layer's own threads</span></div>
  <div><strong>1:1</strong><span>pacing: each generated frame lands halfway between two real ones, as with AMD's AFMF</span></div>
</div>

## What it does

AMD's AFMF is not a hardware feature: on Windows it is compute-shader work the Radeon driver inserts
at present time, for any game, from the colour buffer alone. afmf-linux does the same on Linux:

1. It hooks swapchain creation and asks for a few extra images.
2. On every present it runs **FidelityFX Optical Flow** (AMD's own shaders, vendored under MIT)
   between the previous frame and the new one, once, and synthesises the frame in between, or
   two or three of them with `AFMF_MULTIPLIER=3` and `4`.
3. A presentation thread of the layer shows the generated frames and then the real one an even
   share of the frame apart (half a frame with one generated frame), so all land evenly spaced. The game's own thread only queues the frame; a work
   thread of the layer records and submits, and the GPU work runs on a compute queue of the
   layer's own.

It works with **DirectX games under Proton** (DXVK, vkd3d-proton) and native Vulkan titles, on
**RADV / AMD RDNA** GPUs and, in principle, any Vulkan 1.1 driver.

## Get started

```sh
# Fedora
sudo dnf install ./afmf-linux-2.1.0-1.fc44.x86_64.rpm
# Steam launch options for the game
AFMF_ENABLE=1 %command%
```

DEB, Arch and a plain tarball are on the [release page](https://github.com/{{ site.repository }}/releases/latest);
the [install guide]({{ '/install/' | relative_url }}) covers every route, including building from source.

## Tested hardware

**AMD Radeon RX 9070 XT (RDNA4)** and **RX 7800 XT (RDNA3)**, Mesa 26.1.8 RADV, KDE Plasma
Wayland, 3440&times;1440 at 165 Hz, with five games under vkd3d-proton, DXVK and native Vulkan.
Users have reported it working on an **NVIDIA GTX 1050 Ti** with The Witcher 3 (DXVK). Every case,
ours and theirs, with its result: [tested hardware and games]({{ '/tested/' | relative_url }}).
Other GPUs and compositors: reports welcome.

## In games

<figure style="margin:1.5rem 0">
  {% include shot.html file="cyberpunk-2077-rt-ultra-fsr-quality-5" alt="Cyberpunk 2077 with ray tracing on Linux: MangoHud shows 243 fps on screen with afmf-linux while the game's own counter shows 116 real frames per second" %}
  <figcaption style="color:var(--muted);font-size:.9em">Cyberpunk 2077, RT Ultra, FSR 4 Quality: the game's own counter (top centre) says 116 real frames per second; MangoHud (top left) counts what reaches the screen, 243. Click to open at 3440&times;1440.</figcaption>
</figure>

| Game (RX 9070 XT, 3440&times;1440, 21:9) | On screen with afmf-linux |
|---|---|
| Monster Hunter Wilds, max settings + RT, Native AA (vkd3d-proton) | **265 fps** (120 without the layer) |
| Cyberpunk 2077, RT Ultra, FSR 4 Quality (vkd3d-proton) | **243 fps** (116 real, per the game's counter) |
| DOOM: The Dark Ages, Ultra Nightmare, FSR Quality (native Vulkan) | **268 fps** |
| DOOM: The Dark Ages, Ultra Nightmare, Native AA + VRS (native Vulkan) | **255 fps** |
| Overwatch 2, Epic, FidelityFX Quality, Reduced Buffering (DXVK) | **449 fps** (223 real, per the game's counter) |
| Borderlands 4, Badass, FSR Quality (vkd3d-proton) | **125 fps** |
| Cyberpunk 2077 on an RX 7800 XT (RDNA3), same settings | ~120-220 fps (60-110 real) |

Every capture with its graphics settings and the exact launch options: [screenshots]({{ '/screenshots/' | relative_url }}).

<div class="shots">
{% include shot.html file="monster-hunter-wilds-max-rt-native-aa" alt="Monster Hunter Wilds at max settings with ray tracing and Native AA on Linux, 265 fps with afmf-linux" %}
{% include shot.html file="doom-the-dark-ages-ultra-nightmare-fsr-quality" alt="DOOM: The Dark Ages at Ultra Nightmare with FSR Quality on Linux, 268 fps with afmf-linux" %}
{% include shot.html file="borderlands-4-badass-fsr-quality" alt="Borderlands 4 at Badass settings with FSR Quality on Linux, 125 fps with afmf-linux" %}
{% include shot.html file="overwatch-2-epic-fidelityfx-quality" alt="Overwatch 2 at Epic with FidelityFX Quality on Linux: 449 fps on screen with afmf-linux, 223 real per the game's counter" %}
</div>

The numbers above are at the default 2&times;. The ceiling is the base the game reaches on Linux
without the layer times `AFMF_MULTIPLIER`; the layer costs 0.7 ms of GPU time per frame at
2&times;, about 0.1 ms more for each further generated frame, and about 10 &micro;s of the game's thread. Details, per-stage numbers
and how they were measured: [performance]({{ '/performance/' | relative_url }}).

## FAQ

{% for item in page.faq %}
**{{ item.q }}** {{ item.a }}
{% endfor %}

More in the [full FAQ]({{ '/faq/' | relative_url }}).
