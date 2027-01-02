# SDL for y--

[SDL](https://libsdl.org) 3.4.22 as y-- objects, the GPU API included. The build fetches SDL at a pinned version
and links it statically into `liby-sdl.so`.

```ymm
import SDL

define function main(): {
    let win = SDL.Window("hello", 640, 480, SDL.WindowFlags.RESIZABLE)
    let ren = win.create_renderer(None)
    let running = true
    let e = None
    while running do: {
        while SDL.poll_event(@e) do: {
            if e.type === SDL.EventType.QUIT: { running = false }
            if e.type === SDL.EventType.KEY_DOWN and e.key.key === SDL.Keycode.ESCAPE: { running = false }
        }
        ren.set_draw_color(30, 30, 60, 255)
        ren.clear()
        ren.set_draw_color(255, 200, 0, 255)
        ren.fill_rect([270, 190, 100, 100])
        ren.draw_line(0.0, 0.0, 640.0, 480.0)
        ren.present()
    }
}
```

## The objects

| Object | Made with | Some of its methods |
|---|---|---|
| `Window` | `SDL.Window(title, w, h, flags)` | `create_renderer`, `renderer`, `size`, `set_title`, `show`, `hide`, `maximize`, `set_fullscreen`, `surface`, `display`, `start_text_input`, `gl_create_context` |
| `Renderer` | `win.create_renderer(name)` | `clear`, `present`, `set_draw_color`, `fill_rect`, `draw_line`, `draw_rect`, `draw_point`, `draw_geometry`, `draw_texture`, `create_texture`, `set_target`, `read_pixels`, `set_logical_presentation` |
| `Texture` | `ren.create_texture(...)`, `ren.create_texture_from_surface(s)` | `update`, `lock`, `lock_to_surface`, `set_blend_mode`, `set_color_mod`, `size`; fields `w`, `h`, `format` |
| `Surface` | `SDL.Surface(w, h, format)`, `Surface.load_bmp(path)`, `Surface.load_png(path)` | `fill_rect`, `blit`, `scale`, `convert`, `read_pixel`, `write_pixel`, `pixels`, `set_pixels`, `save_bmp`, `save_png`, `map_rgba`; fields `w`, `h`, `pitch`, `format` |
| `Event` | `SDL.poll_event(@e)`, `SDL.wait_event()`, `SDL.Event()` | fields `type`, `timestamp` and the member for the type (`e.key`, `e.motion`, `e.button`, `e.window`, ...); `push`, `window`, `description` |
| `AudioStream`, `AudioDevice` | `SDL.AudioStream(src_spec, dst_spec)`, `AudioStream.open_device(id, spec)`, `SDL.AudioDevice(id, spec)` | `put_data` (floats or bytes), `data`, `flush`, `available`, `set_gain`; `dev.bind(stream)`, `dev.pause`, `dev.resume` |
| `Gamepad`, `Joystick`, `Haptic`, `Sensor`, `Camera` | `SDL.Gamepad(id)`, `SDL.Joystick(id)`, `joy.open_haptic()` | `button`, `axis`, `name`, `rumble`, `bindings`; `Gamepad.all()`, `Gamepad.name_for_id(id)` |
| `Display` | `SDL.Display.primary()`, `SDL.Display.all()`, `win.display()` | `name`, `bounds`, `usable_bounds`, `current_mode`, `desktop_mode`, `content_scale` |
| `IOStream` | `SDL.IOStream(path, mode)`, `IOStream.from_mem(bytes)` | `read`, `write`, `seek`, `tell`, `size`, `printf`, `load_all`, `read_u32_le`, ... |
| `Properties` | `SDL.Properties()`, `win.properties()` | `set_number`, `get_number`, `set_string`, `get_string`, `has`, `enumerate` |
| `Process`, `Storage`, `AsyncIO`, `AsyncIOQueue`, `Tray`, `Cursor`, `Palette`, `HidDevice`, `Timer`, `GLContext` | `SDL.Process(args, pipe)`, `Storage.file(path)`, `SDL.AsyncIO(path, mode)`, `SDL.Tray(icon, tooltip)`, `Cursor.system(id)`, `SDL.Timer(ms, fn)` | `read`, `kill`, `wait`; `read_file`, `write_file`; `read`, `write`; `create_menu`; `use`; ... |
| `GPUDevice` and its objects | `SDL.GPUDevice(formats, debug, name)` | `create_buffer`, `create_texture`, `create_shader`, `create_graphics_pipeline`, `create_compute_pipeline`, `acquire_command_buffer`, `claim_window`; `cmd.begin_render_pass`, `pass.bind_graphics_pipeline`, `pass.draw_primitives`, `copy.upload_to_buffer`, `transfer.write(dev, data)` |
| `Keyboard`, `Mouse`, `Touch`, `Pen`, `Clipboard`, `Hint`, `Log` | used through the class | `Keyboard.state()`, `Mouse.state(@x, @y)`, `Clipboard.set_text(t)`, `Hint.set(Hint.VIDEO_DRIVER, "x11")`, `Log.info(category, text)` |
| `Rect`, `FRect`, `Point`, `FPoint`, `Color`, `FColor`, `Vertex`, `AudioSpec`, ... | `SDL.Rect(x, y, w, h)` or a list or vector | `rect.has_intersection(other)`, `rect.intersection(other, result)`, `rect.union(other, result)` |

Functions that belong to no object are module functions with snake_case names: the event queue
(`SDL.poll_event`, `SDL.wait_event`, `SDL.peep_events`, `SDL.set_event_filter`; an event is pushed with `event.push()`), time
(`SDL.get_ticks`, `SDL.delay`), files (`SDL.load_file`, `SDL.get_base_path`, `SDL.glob_directory`), dialogs
(`SDL.show_open_file_dialog`), CPU and power information, errors, pixel and audio conversions.

C enums and flag families are y-- enums without their prefix: `SDL.EventType.QUIT`, `SDL.Scancode.SPACE`,
`SDL.Keycode.A`, `SDL.Keymod.CTRL`, `SDL.WindowFlags.RESIZABLE`, `SDL.PixelFormat.RGBA32`, `SDL.AudioFormat.F32`,
`SDL.GPUTextureFormat.R8G8B8A8_UNORM`, `SDL.GPUBufferUsage.VERTEX`, with `names()`, `name(v)` and the other Enum
methods. A member that would start with a digit gets an `N` in front (`SDL.GPUTextureType.N2D`, `SDL.Scancode.N1`).
Hint and property names are constants of `SDL.Hint` and `SDL.Prop`.

## No init, no quit, no destroy

- Subsystems start on first use (a window starts video, a gamepad the gamepad subsystem, `poll_event` events) and
  stay up until the program ends. There is no `Init` or `Quit`.
- Every object is released when its last reference goes, or with `close()`. An object keeps alive what must outlive
  it: a texture its renderer, a renderer its window, a popup its parent, a window surface its window, a gamepad's
  joystick its gamepad, a tray menu its tray, a bound stream its device, a GPU resource its device.
- A command buffer is usable until submitted or cancelled, a pass until it ends; after that the object reports that
  it is closed. Passing `closeio = true` hands a stream to SDL in the same way.

## How C things look in y--

- Structs (`Rect`, `FRect`, `Point`, `FPoint`, `Color`, `Vertex`, `AudioSpec`, `DisplayMode`, events, ...) are objects
  with snake_case fields (`e.window.window_id`); wherever one is asked, a list or a built-in vector `<x, y>` in field
  order works too. In `#mode=strict` files the fields have their types (`rect.x` is an `int`, `frect.x` a `float`, `e.key` a
  `KeyboardEvent`).
- Flags are enum members given one after another, or as a list: `SDL.Window("t", 640, 480, SDL.WindowFlags.RESIZABLE,
  SDL.WindowFlags.HIGH_PIXEL_DENSITY)`, `SDL.Keyboard.set_mod_state(SDL.Keymod.LSHIFT, SDL.Keymod.LCTRL)`; in GPU dicts
  `"usage": [SDL.GPUBufferUsage.VERTEX, SDL.GPUBufferUsage.INDEX]`. (To combine flags by hand, y-- spells bitwise or `||`
  and bitwise and `&&`; single `|` and `&` are logical.)
- A pointer to a number is a reference: `win.size(@w, @h)`. A pointer to a struct takes an object to fill
  (`display.bounds(rect)`) or a reference that receives a new one (`@rect`).
- A function that fails raises an IOError with SDL's message (`SDL.Window: ...`, `Surface.from_pixels: ...`).
- Bytes are lists of ints (a str is accepted as its bytes); a list with floats in it is stored as 32-bit floats
  (uniforms, vertex data, audio samples). `SDL.pack_data(values, layout)` and `SDL.unpack_data(bytes, layout)` convert
  other layouts.
- GPU create-info structs are dicts with the C field names, or objects of the same name (`GPUColorTargetInfo`).
- Callbacks run only on the program's thread: event filters, enumerations, hit tests and log output at once; timers,
  file dialogs and events added from other threads at the next `poll_event`, `wait_event` or `pump_events`.

## Building and testing

With `y---lang` and `y-lib-kit` next to this folder: `bash ../y-lib-kit/libtest.sh . ../y---lang` builds the
library, runs `tests/` on the VM, from `.ymc` and as a native executable, and writes `docs/` (`sdl.txt`, `sdl.man`,
`sdl.json`).

- `core.ymm` (offscreen video, dummy audio): properties, surfaces, BMP files, streams, events, timers, a window and
  renderer read back pixel by pixel, textures, audio streams and devices, a child process, asynchronous I/O, errors.
- `input.ymm`: a virtual gamepad, event filters and watches, hint and log callbacks, enumerations, storage.
- `gpu.ymm` (Vulkan; shaders compiled with glslc in `tests/shaders/`): a compute shader that scales a buffer and a
  triangle drawn into a texture, both read back, and the device's lifetime.

`gpu.ymm` needs a Vulkan driver. On a machine without one (a CI runner) the test prints `SKIP` and the reason and stops.

All three pass under AddressSanitizer.

The bindings are generated: `gen/parse.py <SDL source>` reads SDL's headers into `gen/api.json`;
`gen/generate.py` writes `src_gen/`, and `gen/objects.py` decides which object or class each function belongs to
and its y-- name. Do not edit `src_gen/`. `src_gen/coverage.txt` lists all 1271 functions (928 bound, 343 left out on
purpose with the reason) and `src_gen/map.cpp` where each went; SDL's name is also in each function's doc. The
hand-written parts are in `src/` (`events.cpp` events and callbacks, `data.cpp` buffers, `ui.cpp` dialogs and
structs with pointers, `gpu.cpp` transfer buffers, swapchain and fences, `handles.cpp` lifetimes, `bind.cpp` the
placement of every binding).

## Not covered

- `SDL_stdinc` (C library replacements), threads, mutexes and atomics (the planned threads library), platform
  plumbing (Android, iOS, Windows hooks, Xbox), `SDL_GPUVulkanOptions`.
- Audio callbacks (stream get/put, postmix) and `PutAudioStreamDataNoCopy`: they run on the audio thread.
- Streams and storage implemented in y-- (`OpenIO`, `OpenStorage`): SDL may call them from any thread.
- Not run here: a real window with input, real gamepads, haptics, sensors, cameras, file dialogs, message boxes, tray
  icons, audio you can hear, a GPU swapchain on a visible window, and the GPU 2D renderer (needs
  `VK_EXT_headless_surface`, missing from this machine's driver).

## Code of other projects

The library file contains SDL 3.4.22 on every system, linked statically. CMake downloads it and checks its SHA-256.

- SDL 3.4.22. zlib licence: [LICENSE.txt](https://github.com/libsdl-org/SDL/blob/release-3.4.22/LICENSE.txt).
