# XOpenGLDrv in engine-ut99

`XOpenGLDrv.XOpenGLRenderDevice` is OldUnreal's OpenGL 3.3 / GLES 3 renderer. The source is fetched from the fork
[10-p/XOpenGLDrv](https://github.com/10-p/XOpenGLDrv) (`XOPENGL_GIT_REPOSITORY`, `XOPENGL_GIT_TAG`, branch
`ufront`), which also carries its `XOpenGLDrv.int`; this folder holds the build glue (`CMakeLists.txt`) and
these notes. `BUILD_XOPENGLDRV` builds it (on in the native, Windows and web builds); `-XOPENGLRENDERER` selects
it. The web path: `WEB_INTEGRATION.md`.

## Build glue

- Compiles every fetched `Src/*.cpp` (a `file(GLOB)`: re-run the configure when the fork adds or removes a source),
  with the fork's own `Inc/` (its desktop-GL `glad.h`) and `glm/`, not the engine's `Thirdparty/`.
- Defines `UPACKAGE_NAME=XOpenGLDrv` (the static build's package symbols; it must match `IMPLEMENT_PACKAGE`, the `.int`
  and the ini's `XOpenGLDrv.XOpenGLRenderDevice`) and `SDLBUILD=1 SDL2BUILD=1 SDL3BUILD=0`, since the fork's header
  picks its SDL flavour from macros this engine does not define. It needs `USE_SDL`.
- Fetches etcpak and ARM astc-encoder at pinned commits and compiles only their codec sources into the device
  (etcpak's `ProcessRGB`, `Tables`, `Dither`; astc-encoder's `Source/astcenc_*.cpp`), on every target, with
  `XOPENGL_TRANSCODE=1`. Each picks its SIMD paths from the compiler's target macros (astc-encoder: NEON on arm64,
  SSE2 on x86_64, scalar on 32-bit ARM and wasm without SIMD).

## What the fork changes for this engine

The fork's version matrix keys on `ENGINE_VERSION`. `Core/Inc/UnObjVer.h` defines 436 on this branch, and the build
glue compiles the driver with `ENGINE_VERSION=400` (v400's render headers); most of the fork's changes for this engine
are under `#if ENGINE_VERSION==400`:

- The device creates no GL context: it adopts the one NSDLViewport made current (on the threaded web build through
  `emscripten_webgl_get_current_context`, since SDL does not own it), `Unlock` does not swap and `Exit` does not
  delete it.
- Init fails, before its first GL 3 call, on a context it cannot use (none current, one the loader cannot read, or
  one below OpenGL 3.3, ES 3.0 on an ES profile), so NSDLViewport's SoftDrv fallback takes over.
- v400's three-argument `DECLARE_CLASS` and package registration; `RenderPrivate.h` instead of a second `UnRender.h`;
  shims for what v400's Core lacks (`BOOL`, `PF_None`, `NAME_DevGraphics`, `appMsgf`, `FTime`, `GUglyHackFlags`); the
  UT469 texture-format and poly-flag names mapped to v400's values (`TEXF_BC1` is `TEXF_DXT1`; `PF_AlphaBlend` is 0,
  since 469's value is v400's `PF_CloudWavy`); `Viewport->SizeX/Y` for 469's physical size; the hardware-light
  gather reads v400's light fields.
- TCHAR is narrow on v400: format strings use `%s`, literals use `TEXT()`, and the shader dump logs each line
  directly (v400's `TArray<FString>::AddItem` assigns onto unconstructed memory).
- The `DistanceFogParams` uniform block is declared only with `OPT_DistanceFog`, so no shader carries an unbound block.
- `SetGamma` substitutes the retail defaults when the config loads zero: brightness 0.5 and `GammaMultiplier` 1.75.
- DXT1 is uploaded through `glCompressedTexImage2D` with its size computed directly (8 bytes per 4x4 block).
- `ReadPixels` reads the resolved frame when `UseAA` is on.
- The engine's shader file cache (`UseShaderCache`) and the bindless, persistent-buffer, shader-storage and indirect-draw
  paths are OldUnreal's for 227 and 469 and compile out or stay off here; no ini key of theirs exists on this engine.
- On an OpenGL ES context (`IsES()`; Android) each batch fills the vertex and parameter buffers whole
  (`glBufferData`) and rotates them after every flush, as OldUnreal does on macOS and ARM Linux: those drivers copy
  a buffer, or wait, on a `glBufferSubData` into it while queued draws still read it. The web build keeps the
  partial updates: WebGL refuses a draw whose uniform buffer is smaller than the block.

## Textures

The engine hands a device the DXT1 copy of an S3TC texture only when the device sets `SupportsTC`, else its P8
mips; for the high-res S3TC set the P8 mips are a quarter to an eighth of the DXT1 size (`UTcrypt.nuwood`: 128x128
P8, 1024x1024 DXT1). `CheckExtensions` picks from the context's formats, the same way on every platform:

| The context has | DXT1 mips are | Bits a texel |
|---|---|---|
| S3TC (`GL_EXT_texture_compression_s3tc`, `WEBGL_compressed_texture_s3tc`) | uploaded as they are | 4 |
| ASTC (`GL_KHR_texture_compression_astc_ldr`, `WEBGL_compressed_texture_astc`) | transcoded to ASTC 4x4 at upload (astc-encoder, fastest preset) | 8 |
| ETC2 (an ES 3 context, desktop GL with `GL_ARB_ES3_compatibility`, `WEBGL_compressed_texture_etc`) | transcoded to ETC2 RGB at upload (etcpak) | 4 |
| none of them | not used: the engine keeps the P8 mips | 8 (palette) |

A transcode decodes each mip with the fork's gl4es block decoder (`Src/decompress.cpp`) and encodes it, at the
texture's first upload: in the precache after a level loads (`UsePrecache`, on by default; `PrecacheTexture` takes a
program for the upload, since the engine precaches between frames), else when it first comes into view. ASTC 4x4
holds a DXT1 block's four colours almost exactly, at twice the memory, and is decoded at 8-bit precision where the
context has `GL_EXT_texture_compression_astc_decode_mode`; ETC2 keeps the size but quantizes colour per 2x4
sub-block, which shows on dark, low-contrast surfaces. The ASTC encoder (`Src/ASTCEncoder.cpp`) shares a texture of
256x256 and up among one thread a core, up to 8; it is the slower of the two encoders, most without SIMD (32-bit
ARM, wasm). `Init` logs the choice (`XOpenGL: no S3TC: DXT1 textures ...`).

## Shader variants

The BSP, mesh and tile shaders are specialized: a surface's texture layers (light map, fog map, detail, macro) and its
masked, modulated or alpha-blended drawing are compile-time options (`OPT_Has...`, `OPT_Is...`), so a fragment runs no
code for a layer the surface does not have. Draws of several variants wait in the same vertex and parameter buffers and
go out together; a translucent draw flushes them first, so the order on the screen holds. The variants most maps use
are started when the device starts (`StartCommonSpecializations`), all before the first is waited for: a driver with
compiler threads, or a browser, builds them side by side. They are finished while the first level comes up
(`FinishShaders`), not in play. Any other variant is built at its first draw. With
`-UFRONTLOG` every build is logged (`XOpenGL: No compiler messages for DrawComplex Fragment Shader (Options ...)`), else
only the one each shader starts with.

## Lightmap filter

`UseBicubicLightmaps` in `[XOpenGLDrv.XOpenGLRenderDevice]` is read at start-up and is True when the key is absent; no
shipped ini sets it. True: the BSP shader samples each lightmap with a cubic B-spline filter built from four bilinear
taps over the lightmap's written texels (`UClamp` x `VClamp` of its power-of-two texture), so static lighting shows no
texel lattice; False: one bilinear tap. With `NoFiltering` lightmaps are unfiltered either way. `Init` logs the filter
in use, `XOpenGL: lightmap filter bicubic|bilinear|unfiltered (UseBicubicLightmaps=True|False)`. Light and fog maps
clamp to their edge (on their sampler objects). The same code runs on every build: native, Windows, Android and web.
