# Which VR runtime API a rebuilt engine should speak, and what the choice unlocks

Status: knowledge, written 2026-11-03 from OBVR (`../OBVR`,
docs/vr-modding/architecture.md "Why OpenVR and not OpenXR",
docs/vr-modding/ecosystem-and-prior-art.md). Nothing of this is built in
OBNG. The trigger was a Discord question (333hronos, 2026-11-03) whether OBVR
could move to OpenXR to use the OFXR Bridge / VectorXR frame generation.

Marks: **read** = read in a binary or a header, **measured** = measured in
the game, **derived** = follows from the two, **unverified** = not checked.

## What Oblivion's shape forces today (read)

- Oblivion.exe is a 32-bit D3D9 process. OBVR is a 32-bit xOBSE plugin in
  that process; it speaks OpenVR (`openvr_api.dll` ships for x86) and hands
  the eyes to the compositor as Vulkan images it gets from DXVK's
  `ID3D9VkInteropTexture` (`src/render/EyeMirror.cpp`,
  `src/vr/OpenVRBackend.cpp`, texture type Vulkan). DXVK is a requirement.
- SteamVR's OpenXR runtime took 32-bit applications only since beta 2.17.2
  (2026-06-11), stable with 2.17 on 2026-09-10; beta 2.19.1 (2026-11-02)
  added a symlink for the 32-bit runtime "which can also be used by Proton"
  (Steam announcements for app 250820).
- The OpenXR loader keeps 32-bit and 64-bit runtimes and API layers in
  separate registry silos (`Wow6432Node`) and never crosses them
  (KhronosGroup/OpenXR-SDK-Source `src/loader/manifest_file.cpp`,
  CHANGELOG "Don't cross 32/64 registry silos"). A layer DLL must match the
  application's bitness.

## Update 2026-12-19: OpenVR takes depth and motion vectors, also from 32 bits

Corrects "for OBVR itself the only road ... is a 64-bit host process" further down and
the sentence that frame generation needs OpenXR. The synthesis can run in
SteamVR's own 64-bit compositor; the 32-bit game only hands over inputs.

- **Read** (openvr.h 2.18.4; OpenVR SDK 2.15.6 release notes, 2026-03-27):
  `IVRCompositor::Submit` accepts `VRTextureWithMotion_t` with
  `Submit_TextureWithMotion` (0x200 | pose | depth), in IVRCompositor_029, the
  version OBVR already speaks. Per eye: colour, pose, depth image + projection,
  an optional motion image (RGBA16F, NDC, previous to current) and
  `mDeltaPose`, the movement the game gave the player. `Submit_FrameDiscontinuity`
  (0x20) marks a cut.
  https://partner.steamgames.com/doc/steamhardware/steamframe/reprojection
- **Read**: Proton's vrclient forwards it since commit e36a8d3 (2026-03-30).
- **Measured** (OBVR docs/performance-spec.md section 7): SteamVR's Motion
  Smoothing already works with this 32-bit game on Windows, from colour alone.
- **Read**: Linux SteamVR (branch "previous", build 25998080) carries motion
  smoothing code with NvOpticalFlow and appMotionVectors in its vrcompositor.
  **Unverified** whether it is enabled on NVIDIA; the open issue
  ValveSoftware/SteamVR-for-Linux#214 says it is not.
- **Read**: AeonSR 1.3.2 (2026-10-18, MIT) runs DLSS-G, FSR and XeSS frame
  generation for 32-bit games through a 64-bit host process
  (`AeonSR.addon32` -> `AeonSRHost.exe`), on a flat window, experimental. The
  host-process route is therefore proven in general, not for VR.
- **Not read or tried**: getting Oblivion's depth out of DXVK as a Vulkan image
  (MSAA resolve, the first-person pass clears depth), and how much depth and
  delta pose improve the picture over colour alone.

### OFXR Bridge has 32-bit layers again (read 2026-12-19)

The table below is out of date for OFXR: the release notes of 0.5.0
(2026-12-10) say "restored 32-bit OpenXR and Vulkan layer support", and the
README lists "Vulkan games (64-bit and 32-bit)". The DLLs themselves were not
opened. VectorXR 0.21.0 still ships only an x64 setup.

- It still needs an OpenXR game. For an OpenVR game the README points to
  OpenComposite, whose `openxr` branch (last commit 2025-07-21) builds a Win32
  `openvr_api.dll`.
- OpenComposite's newest interfaces are IVRSystem_022, IVRCompositor_028,
  IVRInput_010 and IVROverlay_027 (OpenVR 2.5.1). OBVR asks for System_026,
  Compositor_029, Input_011 and Overlay_028, so it would not start on it as it
  is (derived, not tried).
- Windows only: Proton has no 32-bit wineopenxr (ValveSoftware/Proton#6808,
  #9966, both open as far as read).
- For this game it would work from colour alone: Hybrid, FSR and DLSS-G take
  their motion from the game's DLSS.

## The frame-generation layers are x64 only (read 2026-11-03)

| Layer | Release read | Binaries | PE machine |
|---|---|---|---|
| OFXR Bridge (tig3rmast3r) | 0.3.2 v773, 2026-11-02, `OFXR-BRIDGE-0.3.2-v773.zip` | all 7 DLLs and the tray EXE | 0x8664 (x64) |
| VectorXR (DienerTech) | 0.20.0, 2026-10-30, `VectorXR-0.20.0-windows-x64-setup.exe` | `XR_APILAYER_DIENERTECH_VECTORXR.dll`, `vectorxr-app.exe` | 0x8664 (x64) |

Both are OpenXR API layers; OFXR's README: "Games built on OpenVR ... are
not supported ... the bridge never loads in them." Both do colour-only
optical flow by default (no game motion vectors needed); OFXR 0.3.x adds
DLSS-G and FSR 3.1 routes that need the game's own D3D12 DLSS motion vectors
and depth, VectorXR uses depth where the game sends it (D3D12, Vulkan).

## What follows for a rebuilt engine (derived)

- A 64-bit OpenXR-native renderer gets these layers, VDXR without SteamVR,
  and SteamVR's own path for free: no bridge, no second process. This is one
  more reason the renderer rewrite pays (beside single-pass stereo, see
  OBVR docs/performance-spec.md section 2).
- Motion vectors and depth should be first-class outputs of the renderer
  from day one: `XR_KHR_composition_layer_depth` and `XR_FB_space_warp`
  exist (OpenXR 1.1 registry), and every better frame-generation route
  above wants them. OBVR cannot provide them: the D3D9 engine writes no
  motion vectors.
- For OBVR itself the only road to those layers is a 64-bit host process
  that is the OpenXR application and receives the frames across processes
  (praydog/FEAR2VR's `xr64.exe` shared-memory publisher is the precedent).
  **Unverified** whether DXVK's 32-bit Vulkan images can be exported as
  Win32 external-memory handles for that; rejected in OBVR as oversized
  (docs/vr-modding/failed-approaches.md).

## Not measured

No frame-rate numbers for any of this; the "~15 % from OpenXR" figure in
the Discord question has no source and was not checked. DLSS stays out for
Oblivion regardless of the runtime API: NGX is x64 only and has no D3D9
path (OBVR memory of 2026-08-28, deepwiki NVIDIA/DLSS).
