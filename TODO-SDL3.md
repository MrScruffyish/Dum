# TODO: migrate Dum from SDL2 to SDL3

Status: **complete**. The game builds and runs on SDL3 (Linux and Windows cross-build
verified), including interactive input, text entry, key rebinding and resizing.

## Current state

- `src/main.cpp:14-15` includes `<SDL.h>` and `<SDL_image.h>`.
- `CMakeLists.txt:21-33` resolves `sdl2` + `SDL2_image` through pkg-config on Linux and
  the SDL2 CMake config packages elsewhere.
- `tools/build-windows.sh:9-10,36` downloads SDL2 2.30.9 / SDL2_image 2.8.2 MinGW
  development packages and copies `SDL2.dll` + `SDL2_image.dll` into the Windows package.
- `README.md:23,44-49` and `THIRD_PARTY_NOTICES.md:9-11` document the SDL2 dependencies.
- This machine currently has sdl2 2.30.0 / SDL2_image 2.8.2 only; SDL3 dev packages are
  not installed (`pkg-config --exists sdl3` fails).

SDL3 is not a drop-in upgrade: headers are namespaced, event names and fields changed,
the audio API was redesigned, and several renderer/GL helpers were removed. This is a
source migration, not a library swap.

## Scope

SDL-using files (game logic, ENet networking, server, headless self-test and `dum_tool`
are SDL-free and need no changes):

- `src/main.cpp` — window/renderer setup, main loop, events, screenshots, data dir
- `src/client/client.cpp`, `src/client/client.h` — input events, key handling
- `src/client/keys.h` — scancode bindings, saved as key names in settings.txt
- `src/client/sound.cpp`, `src/client/sound.h` — procedural audio (biggest piece of work)
- `src/client/textures.cpp` — PNG overrides/export (`IMG_Load`, `IMG_SavePNG`, surfaces)
- `src/client/gpu.cpp`, `src/client/gpu.h` — OpenGL context, drawable size
- `CMakeLists.txt`, `tools/build-windows.sh`, `README.md`, `THIRD_PARTY_NOTICES.md`

## Checklist

### 1. Dependencies and build

- [x] SDL3 3.4.2 + SDL3_image 3.4.0 were used for local testing (staged under
      `/tmp/opencode/sdl3-dev/root`; distro `libsdl3-image-dev` was unavailable).
- [x] Includes: `<SDL3/SDL.h>`, `<SDL3_image/SDL_image.h>`; add `<SDL3/SDL_main.h>`
      if the platform needs it.
- [x] CMake: `find_package(SDL3 REQUIRED CONFIG COMPONENTS SDL3)` and
      `find_package(SDL3_image REQUIRED CONFIG)`; pkg-config names are `sdl3`, `sdl3-image`.
      Link `SDL3::SDL3` and `SDL3_image::SDL3_image` (no `SDL3main` library).
- [x] Windows script: download SDL3/SDL3_image MinGW packages, update paths and copy
      `SDL3.dll` + `SDL3_image.dll` instead of the SDL2 DLLs.
- [x] Update README apt/macOS/vcpkg instructions and third-party notices/licences.

### 2. Audio (`sound.cpp`, `sound.h`)

- [x] Replace SDL2 callback/open with `SDL_OpenAudioDeviceStream` (or stream + callback).
      Use `SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK`; `SDL_AUDIO_F32` replaces `AUDIO_F32SYS`.
- [x] Resume with `SDL_ResumeAudioDevice(SDL_GetAudioStreamDevice(stream))`.
- [x] Remove device locks (`SDL_LockAudioDevice`/`SDL_UnlockAudioDevice`); audio streams
      are thread-safe. Replace `SDL_PauseAudioDevice(dev, 0)` with the resume call.
- [x] Replace `SDL_BuildAudioCVT`/`SDL_ConvertAudio` with `SDL_ConvertAudioSamples`.
- [x] `SDL_LoadWAV` now returns bool; `SDL_FreeWAV` → `SDL_free`.
- [x] Decide whether to store an `SDL_AudioStream*` (instead of `SDL_AudioDeviceID`)
      and keep `init`/`shutdown`/`play`/`loadOverrides` behaviour identical.

### 3. Events and input (`main.cpp`, `client.cpp`, `keys.h`)

- [x] Event constants: `SDL_QUIT`→`SDL_EVENT_QUIT`, `SDL_KEYDOWN`→`SDL_EVENT_KEY_DOWN`,
      `SDL_MOUSEMOTION`→`SDL_EVENT_MOUSE_MOTION`, etc. Window events are top-level
      (`SDL_EVENT_WINDOW_RESIZED` replaces checking `SDL_WINDOWEVENT` +
      `SDL_WINDOWEVENT_SIZE_CHANGED`).
- [x] `e.key.keysym.sym` → `e.key.key`, `.scancode` → `.scancode` (no `keysym` struct);
      `KMOD_ALT`/`KMOD_SHIFT` → `SDL_KMOD_ALT`/`SDL_KMOD_SHIFT`.
- [x] Mouse coordinates and `xrel`/`yrel` are floats now; adapt `mapMouse`, `uiScale`
      conversion and `turnAccum_`.
- [x] Double-click handling: SDL3 3.4.x still provides `e.button.clicks`, so the existing
      inventory/shop/spellbook checks were kept (no manual detection needed).
- [x] `SDL_GetKeyboardState` still works; verify scancode name round-trip used by
      `KeyBinds::save`/`loadLine` (settings.txt compatibility).
- [x] `SDL_HINT_MOUSE_RELATIVE_SCALING` was removed (`main.cpp:941`); SDL3 no longer
      scales mouse coordinates automatically, so the renderer-to-view mapping must be
      done explicitly for both CPU and GPU paths.

### 4. Video, renderer, GL (`main.cpp`, `gpu.cpp`)

- [x] `SDL_WINDOW_FULLSCREEN_DESKTOP` removed: create with `SDL_WINDOW_FULLSCREEN` and
      call `SDL_SetWindowFullscreen(win, true/false)`; `SDL_GetDesktopDisplayMode`
      returns a pointer.
- [x] `SDL_CreateRenderer(win, name_or_NULL)` — flags parameter removed; choose vsync
      via renderer creation properties (`SDL_PROP_RENDERER_CREATE_PRESENT_VSYNC_NUMBER`
      or `SDL_SetRenderVSync`) and software renderer by name (`SDL_SOFTWARE_RENDERER`).
- [x] `SDL_RenderCopy` → `SDL_RenderTexture`; `SDL_RenderSetLogicalSize` →
      `SDL_SetRenderLogicalPresentation`; `SDL_HINT_RENDER_SCALE_QUALITY` removed —
      use `SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST)` for crisp pixels.
- [x] `SDL_GL_GetDrawableSize` → `SDL_GetWindowSizeInPixels`;
      `SDL_GL_DeleteContext` → `SDL_GL_DestroyContext`.
- [x] Check `SDL_opengl.h` availability in SDL3; if it is gone, include platform
      OpenGL headers while keeping the `SDL_GL_GetProcAddress` dynamic loading.
- [x] `--gpu`/`--cpu`, `--screenshot`, `--export-art`, art/sound overrides verified headless.
      Fullscreen toggle (F11), resolution switching and window resizing still need a desktop check.

### 5. SDL_image and cleanup

- [x] `IMG_Init`/`IMG_Quit` are no longer needed; remove from `main.cpp`.
- [x] `IMG_GetError` → `SDL_GetError` (`textures.cpp:1600`).
- [x] Verify `IMG_Load`, `IMG_SavePNG`, `SDL_CreateRGBSurfaceWithFormat(From)`,
      `SDL_ConvertSurfaceFormat` still behave as expected for art overrides/export.
- [x] Remove any remaining `SDL2`/`SDL2_image` references from docs and CI.

## Verification

- [x] `make` / `cmake --build build` clean (no warnings from migrated code).
- [x] `dum_selftest` and `dum_tool` still build (they are SDL-free).
- [x] `dum --cpu --screenshot /tmp/cpu.png --frames 90` matches the SDL2 output.
- [x] `dum --gpu --screenshot /tmp/gpu.png --frames 90` matches the SDL2 output.
- [x] Mouse look, double-click inventory actions, text input (name/address/chat),
      key rebinding persistence and window resizing work (confirmed in a desktop session).
- [x] `tools/build-windows.sh` produces a working package with the new DLLs.

## References

- SDL3 migration guide: https://github.com/libsdl-org/SDL/blob/main/docs/README-migration.md
- SDL_image 3 migration guide: https://github.com/libsdl-org/SDL_image/blob/main/docs/README-migration.md
- SDL upstream rename helper scripts (`rename_headers.py`, `rename_symbols.py`,
  `rename_macros.py`) are mentioned in the migration guide and can handle most of the
  mechanical renames.

## Possible alternative

Instead of a hard switch, hide the SDL2/SDL3 differences behind a small compatibility
header and select the backend at CMake configure time, so both versions can be built
from the same source during the transition.
