# What SteamVR's compositor tells a VR renderer about its frame, and how it differs by headset

Status: knowledge, written 2026-10-26 from OBVR (`../OBVR`,
docs/performance-spec.md section 7; the captures
`artifacts/nadi-win-live/20261025-211700` and
`artifacts/hand-script/script-clock/20261025-200103`). Nothing of this is
built in OBNG.

Marks: **read** = read in a binary or a header, **measured** = measured in
the game, **derived** = follows from the two, **unverified** = not checked.

## The compositor's frame timing (read: openvr.h Compositor_FrameTiming)

- `WaitGetPoses` returns when the compositor hands out the poses for the
  next frame. How long before that frame's vsync it does so is reported
  afterwards for every finished frame as `m_flNewPosesReadyMs` (negative =
  before the vsync).
- `m_flPreSubmitGpuMs` spans the application's GPU work between
  WaitGetPoses and the second Submit on the GPU's timeline; it is not GPU
  busy time, gaps count (read from the field's comment; the Windows numbers
  below bear it out).
- `m_nNumFramePresents` 2 means the frame was shown twice: the compositor
  ran the application at half rate (interleaved reprojection on Linux,
  motion smoothing on Windows). `m_nReprojectionFlags` bit 0x100 (the
  throttle count) says the compositor held the application back.

## The running start differs by headset (measured)

| Headset, system | `newPosesReadyMs` on every frame | period |
|---|---|---|
| Bigscreen Beyond, 75 Hz, Linux SteamVR | -2.99 ms (7226 of 7342 frames) | 13.33 ms |
| Pimax Dream Air, 90 Hz, Windows SteamVR | -10.97 ms (5234 of 5234 frames) | 11.11 ms |

- The Beyond's compositor wakes the application about 3 ms before the vsync,
  Valve's "running start". The Pimax's wakes it right after the previous
  vsync, a whole period before the next one (measured). Why the Pimax's
  does so (its own runtime behind SteamVR, a setting) is unverified.
- Derived: a renderer that paces itself on "the poses come 3 ms before the
  vsync" is wrong by a period on the Pimax. OBVR held every frame until the
  vsync it had computed from that number - 9.3 ms a frame - and its frames
  grew from 4 ms of work to 13 ms; the compositor then throttled the game to
  half rate for 90 % of a 37-minute session (measured). The fix was to trust
  only a running start well below the period and to hold at most 4 ms.

## What a renderer should do (derived)

- Read the headset's refresh (`Prop_DisplayFrequency_Float`) and judge every
  compositor timing number against the period, never against a constant.
- Treat `newPosesReadyMs` near the period as "the compositor's frame starts
  at the vsync": the application has the whole period, and submitting early
  is right.
- Measure GPU cost with the application's own timestamp queries where they
  work (DXVK's did; the native D3D9 driver's returned 1 µs for a whole
  scene pass - measured, cause unverified), and take the compositor's
  pre-submit number as wall time between two markers, not as GPU load.

## 2026-11-20: the hitch on opening and closing a menu is OBVR's frame flow, not the engine (read in OBVR's captures)

OBVR's runs `tablet-open-hitch/20261120-111035-slot1` and `tablet-open-hitch-off/20261120-111245-slot1` (OBVR repo,
artifacts/hand-script; Linux, the stand-in Dream Air at 72 Hz), read with `tools/re/frame-gap-samples.py` and the
capture's cpu_events (no run of OBNG's):

- **Closing a menu, one frame of 24.6 - 26.6 ms every time:** the frame holds two pose waits - one of about 10 ms
  inside OBVR's present / frame-end callback and the regular one of about 11.5 ms - after a frame of 1.5 ms without
  any (the switch from the live menu to the world). The samples there are ntdll's ZwDelayExecution under
  openvr_mock (the stand-in's WaitGetPoses).
- **Opening one, a frame of 17 - 23 ms:** 3.1 - 5.6 ms in OBVR's span between the passes (OBVR.dll, D3D9, d3dx9) and
  2.5 - 3.0 ms between the pose's end and the scene pass with ZwOpenFile / ZwReadFile under OBVR.dll.
- The capture's stack words (w0..w7) showed Havok's 0x00893B90 chain in these frames; they are stale, as in the
  ride's frames of 2026-11-19. The eip is what a sample was doing.
Told to OBVR; nothing in the engine to rebuild here.

## 2026-12-03: when a frame is lit, and what a renderer that predicts its own poses must aim at (OBVR)

Nadi's Windows capture of Anvil's harbour (the Pimax Dream Air at 90 Hz,
`artifacts/windows/2026-12-03-harbour/OBVR-performance-2026-12-03_14-37-55-2`,
904 frames with OBVR's late pose wait) and openvr.h (ValveSoftware/openvr,
headers/openvr.h, read 2026-12-03). OBVR's docs/late-pose-wait.md has the fix;
OBVR's tools/perf-pose-prediction.py plays any such capture.

- **The reprojection flags** (read, openvr.h): `VRCompositor_ThrottleMask`
  0xF00 is how many frames the compositor holds the application back
  (`VR_COMPOSITOR_NUMBER_OF_THROTTLED_FRAMES`), `VRCompositor_PredictionMask`
  0xF0 how many frames further the runtime predicts "if it detects the
  application is taking too long to render"
  (`VR_COMPOSITOR_ADDITIONAL_PREDICTED_FRAMES`), 0x08 motion smoothing
  triggered, 0x04 asynchronous reprojection on. Measured: every half-rate
  frame of the capture carries 0x11C (throttle 1, one frame further, motion
  smoothing, async), the full-rate ones 0x0C.
- **When a frame is lit** (measured, the rows matched to OBVR's waits by the
  wait's return, the clocks 432.4948 s apart, residual p5/p50/p95 -0.06 /
  0.00 / 2.06 ms): the frame's vsync is `m_flSystemTimeInSeconds`, its poses
  are handed out `-m_flNewPosesReadyMs` before it (10.98 ms on the Dream Air -
  a whole period), and it is first seen `m_nNumVSyncsToFirstView` periods
  after the vsync: 1 at full rate, 2 at half rate (with `m_nNumFramePresents`
  2: again a period later). Lit the display's
  `Prop_SecondsFromVsyncToPhotons_Float` later (7.00 ms on the Dream Air).
- **What WaitGetPoses predicts to** (derived): the first view's photons -
  `vsync + (1 + frames predicted further) periods + vsync-to-photons`, 29.1 ms
  after the wait's end at full rate on the Dream Air, 40.2 at half rate. The
  hands' lead OBVR logged before its late wait (25.7 to 27.5 ms ahead of a
  moment a little after the wait) agrees.
- **A late call** (measured): a WaitGetPoses called after the beat its frame
  would have had but before that beat's vsync returns at once, on that beat
  (46 of 55 such calls at full rate); throttled, the waits end every second
  beat (379 of 385). Such a return is not a beat: a renderer that counts the
  next frame's beat from it is off by however late the call was - 74 of the
  904 frames 0.2 to 5.5 ms (derived); counting from the last wait that
  blocked, a grid of beats, 5.
- **What goes wrong when a renderer predicts by itself and misses** (measured
  in OBVR, derived for the eye): OBVR's late wait predicted the head and the
  hands without the long running start and without the throttle - 11.0 ms
  short at full rate, 22.1 / 33.2 ms short at the first / second view at half
  rate, jumping by a period from frame to frame in 3.9 % / 10.0 % of the
  frames. The frame is submitted with the pose it was drawn with
  (`Submit_TextureWithPose`), so the compositor turns the world right; the
  hands are not turned, they stay where the controllers were - Nadi saw the
  arms flicker in heavy scenes only.
- **What a modern engine does instead** (derived): poses for the frame are
  taken from the runtime's own frame prediction, as late as possible
  (OpenXR's `xrWaitFrame` gives `predictedDisplayTime`, and the views and the
  controllers' spaces are located at that time - KhronosGroup/OpenXR-SDK-Source,
  hello_xr's RenderFrame/RenderLayer, read through DeepWiki 2026-12-03). A renderer that splits the update from the wait has
  to predict to the same moment: the running start as reported, the throttle,
  the frames predicted further. Things held in the hands cannot be corrected
  by the compositor, so they are the first to show a wrong target.
