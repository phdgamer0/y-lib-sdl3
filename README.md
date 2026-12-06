# SDL for y--

[SDL](https://libsdl.org) 3.4.22 in one module, `SDL`, under SDL's names without the `SDL_` prefix:
`SDL.CreateWindow`, `SDL.RenderFillRect`, `SDL.INIT_VIDEO`, `SDL.EVENT_QUIT`; key codes `SDLK_a` are `SDL.K_a`. The
build fetches SDL at a pinned version and links it statically into `liby-sdl.so`.

928 functions are bound (814 generated from SDL's headers, 114 written by hand), the GPU API included; 343 are
left out on purpose, each with its reason in `src_gen/coverage.txt`. Most of those are `SDL_stdinc` (C library
replacements), threads, mutexes and atomics (the planned threads library), the destroy and release functions
(objects do that) and platform plumbing (Android, iOS, Windows hooks, Xbox).

```ymm
import SDL

define function main(): {
    let win = SDL.CreateWindow("hello", 640, 480, 0)
    let ren = SDL.CreateRenderer(win, None)
    let running = true
    let e = None
    while running do: {
        while SDL.PollEvent(@e) do: {
            if e.type === SDL.EVENT_QUIT: { running = false }
            if e.type === SDL.EVENT_KEY_DOWN and e.key.key === SDL.K_ESCAPE: { running = false }
        }
        SDL.SetRenderDrawColor(ren, 30, 30, 60, 255)
        SDL.RenderClear(ren)
        SDL.SetRenderDrawColor(ren, 255, 200, 0, 255)
        SDL.RenderFillRect(ren, [270, 190, 100, 100])
        SDL.RenderPresent(ren)
    }
}
```

## No init, no quit, no destroy

- Subsystems start on first use: a window starts video, `OpenGamepad` the gamepad subsystem, `PollEvent` events,
  an audio function audio. They stay up until the program ends. There is no `Init` or `Quit`.
- Every SDL object (Window, Renderer, Texture, Surface, IOStream, Gamepad, Joystick, Haptic, Sensor, Camera,
  AudioStream, AudioDevice, Cursor, Palette, Storage, Process, Tray, HidDevice, AsyncIO, AsyncIOQueue, Properties,
  Timer, GLContext) is released when its last reference goes, or with `close()`.
- An object keeps alive what must outlive it: a texture its renderer, a renderer its window, a popup its parent, a
  window surface its window, a gamepad's joystick its gamepad, a tray menu its tray, a bound stream its device.
- A pointer SDL returns again gives an object sharing the same handle: `SDL.GetRenderer(win)` is the renderer you
  made. Passing `closeio = true` hands the stream to SDL; the IOStream object then reports that it is closed.

## How C things look in y--

- **Structs** (Rect, FRect, Point, FPoint, Color, FColor, Vertex, AudioSpec, CameraSpec, DateTime, DisplayMode,
  Finger, PathInfo, Locale, GUID, PixelFormatDetails, MessageBoxColor and every event struct) are objects with
  fields; a list in field order works wherever one is asked: `SDL.RenderFillRect(ren, [10, 10, 50, 50])`.
- **Out-parameters**: a pointer to a number is a reference, `SDL.GetWindowSize(win, @w, @h)`; a pointer to a struct
  takes an object to fill, `SDL.GetDisplayBounds(id, rect)`, or a reference that receives a new one (`@rect`).
- **Errors**: a function that returns false or NULL on failure raises an IOError with `SDL_GetError()`'s text.
- **Arrays** come back as lists (`GetDisplays`, `GetJoysticks`, `GetWindows`, `GlobDirectory`) and go in as lists
  (`RenderLines(ren, points)`; the count is the list's length).
- **Bytes** are `list[int]` (a str is accepted as its bytes): `ReadIO`, `LoadFile`, `GetClipboardData`, pixels,
  HID reports. `PutAudioStreamData` also takes floats from -1 to 1 and converts them to the stream's format.
  `GetSurfacePixels` and `SetSurfacePixels` read and write a surface's pixel bytes (C reads the field directly).
- **Events**: `SDL.PollEvent(@e)` as in C, or `SDL.PollEvent()` returning the Event or None. An Event has `type`,
  `timestamp` and one field named as SDL_Event's member for that type: `e.key.key`, `e.motion.x`, `e.window.data1`.
  `PushEvent` takes such an object.
- **Varargs**: `Log`, `LogWarn`, `SetError`, `IOprintf`, `RenderDebugTextFormat` take text formatted in y--.
- **Callbacks** run only on the program's thread. Those SDL calls on it run at once (event filters, enumerations,
  hit tests, log output); those it may call on another thread run at the next `PollEvent`, `WaitEvent` or
  `PumpEvents` (timers, file dialogs, events added from other threads). A Timer object stops its timer when it goes.
- **Clipboard data** is offered as a dict from mime type to bytes: `SDL.SetClipboardData({"text/plain": "hi"})`.
- **Haptic effects** and **virtual joysticks** are described with dicts that use the C struct's field names.

## The GPU API

- `CreateGPUDevice` gives a GPUDevice; every buffer, texture, sampler, shader, pipeline and fence made from it is
  released through it when its object goes, and keeps the device alive. Windows the device claimed are released
  from it before it goes.
- Create-info and binding structs are dicts with the C field names, or objects of the same name (`GPUColorTargetInfo`,
  `GPUTextureCreateInfo`, ...); nested structs are dicts too, arrays are lists, shader code is bytes
  (`SDL.LoadFile("shader.spv")`): `SDL.CreateGPUBuffer(dev, {"usage": SDL.GPU_BUFFERUSAGE_VERTEX, "size": 1024})`.
- A command buffer is usable until it is submitted or cancelled, a pass until it ends; after that its object reports
  that it is closed.
- Transfer buffers: `WriteGPUTransferBuffer(dev, tb, data)` and `ReadGPUTransferBuffer(dev, tb)` map, copy and
  unmap (C writes through the mapped pointer). Data given as floats is stored as 32-bit floats;
  `PackData(values, layout)` and `UnpackData(bytes, layout)` convert other layouts ("f32", "i32", "u16", "u8", ...).
- Uniform data (`PushGPUVertexUniformData` and the like) takes floats or bytes.
- `AcquireGPUSwapchainTexture(cmd, window)` returns the texture (or None this frame) and also fills references.

## Building and testing

With `y---lang` and `y-lib-kit` next to this folder: `bash ../y-lib-kit/libtest.sh . ../y---lang` builds the
library, runs `tests/` on the VM, from `.ymc` and as a native executable, and writes `docs/` (`sdl.txt`, `sdl.man`,
`sdl.json`). The tests use the offscreen video driver and the dummy audio driver, so they need no display or sound
card: properties, surfaces, BMP files, streams, events, timers, rendering read back pixel by pixel, textures, audio
stream conversion and devices, a child process, asynchronous I/O, a virtual gamepad, event filters and watches, hint
and log callbacks, enumerations and storage; and on the GPU (Vulkan, shaders compiled with glslc in
`tests/shaders/`), a compute shader that scales a buffer and a triangle drawn into a texture, both read back. All
pass under AddressSanitizer (the binding's code instrumented).

The bindings are generated: `python3 gen/parse.py <SDL source>` reads SDL's headers into `gen/api.json`, and
`python3 gen/generate.py` writes `src_gen/`. Do not edit `src_gen/`; change the generator, or the hand-written
files in `src/` (`events.cpp` callbacks and events, `data.cpp` buffers, `ui.cpp` dialogs and structs with pointers,
`handles.cpp` object lifetimes, `gpu.cpp` transfer buffers, swapchain and fences).

## Not covered

- `SDL_GPUVulkanOptions` (native Vulkan feature pointers) and `GDKSuspendGPU`/`GDKResumeGPU` (Xbox).
- Audio callbacks (stream get/put, postmix) and `PutAudioStreamDataNoCopy`: they run on the audio thread, where y--
  code never runs. Streams are fed with `PutAudioStreamData` and read with `GetAudioStreamData` instead.
- Streams and storage implemented in y-- (`OpenIO`, `OpenStorage`): SDL may call them from any thread.
- Not run here: a real window with input, real gamepads, haptics, sensors, cameras, file dialogs, message boxes,
  tray icons, audio you can hear, a GPU swapchain on a visible window, and the GPU 2D renderer (the offscreen video
  driver needs `VK_EXT_headless_surface`, which this machine's NVIDIA driver lacks).
