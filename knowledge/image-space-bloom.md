# Image-space bloom (the blur shader, HDR off)

Written 2026-12-01 from OBVR's shimmer hunt (OBVR branch shimmer-1201, docs/next-up.md "A constant shimmer on all
textures"). Marks: [R] read in the EXE or the shaders, [M] measured in the game, [D] derived, [G] unverified.

## What the engine does [R]

- With `[BlurShader] bUseBlurShader=1` and HDR off, `BlurShader_P20::Render` (0x007E9DB0, tes4decomp
  src/BSShader/BlurShader_P20.cpp) makes the bloom from the finished frame (`*appSource`, frame-sized):
  1. **First pass** (uiMode 0, ISBLUR2000.pso/vso in shaderpackage004.sdp): one full-screen quad into a square buffer
     of `iBlurTexSize` texels a side (BSTextureManager type 16 = `g_uiBlurTexSize` 0x00B2C2B8, default 256). The
     pixel shader takes ONE bilinear tap per buffer texel at `uv * texRatio0.xy + texRatio0.zw` (c6; the global
     `g_afBlurP20Constant0` 0x00B2D898 = frame/source ratio, then 0.5/source width and height) and writes
     `colour * ((sat(dot(colour, (0.6, 0.73, 0.8))) * alphaAdd.y)^2 + alpha * alphaAdd.z + alphaAdd.x)`.
     The draw is `call 0x00709C60` at 0x007EA198 (thiscall: ecx the screen quad, the renderer pushed).
  2. **Blur**, `iNumBlurpasses` times: ISBLUR2002.pso, 9 taps along one axis spaced `blurParams * 0.111`
     (`blurParams` = 2 x `fBlurRadius` in UV, so 0.06 UV wide at the default 0.03), weights 0.025 .. 0.3; vertical
     into a second buffer, horizontal back.
  3. **Composite** (ISBLUR2003): buffer x blendW.x + frame x blendW.y onto the target.
- The blur's width is in UV of the whole frame: on a side-by-side stereo frame it spans 6 % of the frame's width,
  12 % of one eye's, twice its share on a one-eye frame [D].

## Why it shimmers in VR [R][D][M]

- A buffer texel stands for `source / iBlurTexSize` pixels: 5 x 4 on a 1280 x 1024 monitor, 31.5 x 13.2 on OBVR's
  8072 x 3376 side-by-side frame (Pimax Dream Air, 4036 x 3376 an eye). The single bilinear tap reads 4 of ~416
  pixels: the glow comes from ~1 % of the picture. A still camera reads the same pixels every frame; a turning one
  reads different ones every frame, so a highlight is in the glow or not and the whole picture's brightness pulses.
- [M] 2026-12-01, Windows, 90 Hz, MSAA 2, films of the right eye under a 0.4-degree-a-frame yaw sweep; the second
  temporal difference of 64 x 64 film-pixel block means (grey levels): the harbour by day 1.39 with the bloom, 0.56
  without; the meadow at noon 0.81 / 0.40; an interior 0.36 / 0.24; head still 0.01 to 0.05. Fine detail (4 x 4
  blocks) unchanged by the bloom. Runs: D:\Modding\OBVR-run-logs\2026-12-01-shimmer.

## The fix OBVR made [M]

- The first pass's draw redirected (0x007EA198): drawn with the engine's own shader and constants into a target half
  the frame's size with texRatio0.zw = one source texel (each tap on the corner of a 2 x 2 block, under either pixel
  centre convention), then halved by linear StretchRect copies until each side is at most twice the buffer's, the
  last copy into the buffer. On 8072 x 3376: 4036 x 1688, 2018 x 844, 1009 x 422, 505 x 422, 256 x 256.
- Same game, the switch flipped at marks: the harbour sweep 1.29 -> 0.73, the meadow 0.71 -> 0.43; still pictures
  as bright as before (131.4 against 131.8 mean grey). 75 to 80 % of the bloom's own shimmer gone; frame cost below
  the run-to-run noise (frame GPU median 11.99 -> 11.88 ms).

## What a modern engine does instead

- A mip chain or a 13-tap "dual filter" downsample (Jimenez, "Next Generation Post Processing in Call of Duty:
  Advanced Warfare", SIGGRAPH 2014) with a Karis average on the first step against fireflies, and a tent upsample:
  every pixel reaches the bloom and a bright pixel cannot flicker it [G - from memory of the talk, not re-read].
- Per-eye bloom on a stereo frame (or a blur radius in eye UV), so the halo has the same size as on a monitor.
