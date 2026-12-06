"""Where each SDL function lives in the y-- API: a method of an object, a static function of a class, a constructor
or a module function. Rules first, OVERRIDES for what the rules get wrong.

target(f) -> (kind, owner, name, self_index)
"""
import re

# handle classes: C type -> (class, tokens removed from the C name to make the method name, longest first)
HANDLE = {
    'SDL_Window': ('Window', ['Window']), 'SDL_Renderer': ('Renderer', ['Renderer', 'Render']), 'SDL_Texture': ('Texture', ['Texture']),
    'SDL_Surface': ('Surface', ['Surface']), 'SDL_IOStream': ('IOStream', ['IO']), 'SDL_Gamepad': ('Gamepad', ['Gamepad']),
    'SDL_Joystick': ('Joystick', ['Joystick']), 'SDL_Haptic': ('Haptic', ['Haptic']), 'SDL_Sensor': ('Sensor', ['Sensor']),
    'SDL_Camera': ('Camera', ['Camera']), 'SDL_AudioStream': ('AudioStream', ['AudioStream']), 'SDL_Cursor': ('Cursor', ['Cursor']),
    'SDL_Palette': ('Palette', ['Palette']), 'SDL_Storage': ('Storage', ['Storage']), 'SDL_Process': ('Process', ['Process']),
    'SDL_Tray': ('Tray', ['Tray']), 'SDL_TrayMenu': ('TrayMenu', ['TrayMenu']), 'SDL_TrayEntry': ('TrayEntry', ['TrayEntry']),
    'SDL_hid_device': ('HidDevice', ['hid_']), 'SDL_AsyncIO': ('AsyncIO', ['AsyncIO']), 'SDL_AsyncIOQueue': ('AsyncIOQueue', ['AsyncIOQueue', 'AsyncIO']),
    'SDL_AudioDeviceID': ('AudioDevice', ['AudioDevice']), 'SDL_PropertiesID': ('Properties', ['Properties', 'Property']),
    'SDL_GLContext': ('GLContext', ['GL_']), 'SDL_GPUDevice': ('GPUDevice', ['GPUDevice', 'GPU']),
    'SDL_GPUCommandBuffer': ('GPUCommandBuffer', ['GPUCommandBuffer', 'GPU']), 'SDL_GPURenderPass': ('GPURenderPass', ['GPURenderPass', 'GPU']),
    'SDL_GPUComputePass': ('GPUComputePass', ['GPUComputePass', 'GPU']), 'SDL_GPUCopyPass': ('GPUCopyPass', ['GPUCopyPass', 'GPU']),
    'SDL_GPUTransferBuffer': ('GPUTransferBuffer', ['GPUTransferBuffer', 'GPU']), 'SDL_GPUTexture': ('GPUTexture', ['GPUTexture', 'GPU']),
    'SDL_GPUBuffer': ('GPUBuffer', ['GPUBuffer', 'GPU']), 'SDL_GPUFence': ('GPUFence', ['GPUFence', 'GPU']),
    'SDL_GPURenderState': ('GPURenderState', ['GPURenderState', 'GPU']), 'SDL_DisplayID': ('Display', ['Display']),
    'SDL_Event': ('Event', ['Event']),
}
# value classes that get methods
VALUE = {'SDL_Rect': 'Rect', 'SDL_FRect': 'FRect'}
# id types of devices not yet opened: functions on them are static functions of the device class
IDS = {'SDL_JoystickID': 'Joystick', 'SDL_SensorID': 'Sensor', 'SDL_HapticID': 'Haptic', 'SDL_CameraID': 'Camera', 'SDL_KeyboardID': 'Keyboard',
       'SDL_MouseID': 'Mouse', 'SDL_TouchID': 'Touch', 'SDL_PenID': 'Pen'}
# id kinds passed as plain numbers: the object keeps the id in a field
ID_FIELD = {'Display': 'id'}

CTOR = {'SDL_CreateWindow': 'Window', 'SDL_CreateSurface': 'Surface', 'SDL_CreatePalette': 'Palette', 'SDL_CreateProperties': 'Properties',
        'SDL_CreateAudioStream': 'AudioStream', 'SDL_CreateProcess': 'Process', 'SDL_CreateAsyncIOQueue': 'AsyncIOQueue', 'SDL_CreateCursor': 'Cursor',
        'SDL_CreateGPUDevice': 'GPUDevice', 'SDL_IOFromFile': 'IOStream', 'SDL_OpenGamepad': 'Gamepad', 'SDL_OpenJoystick': 'Joystick',
        'SDL_OpenHaptic': 'Haptic', 'SDL_OpenSensor': 'Sensor', 'SDL_OpenCamera': 'Camera', 'SDL_OpenAudioDevice': 'AudioDevice',
        'SDL_hid_open': 'HidDevice', 'SDL_AsyncIOFromFile': 'AsyncIO', 'SDL_CreateTray': 'Tray', 'SDL_AddTimer': 'Timer'}

OVERRIDES = {
    # windows and renderers
    'SDL_CreateRenderer': ('method', 'Window', 'create_renderer', 0), 'SDL_GetRenderer': ('method', 'Window', 'renderer', 0),
    'SDL_CreateWindowAndRenderer': ('static', 'Window', 'with_renderer'), 'SDL_CreatePopupWindow': ('method', 'Window', 'create_popup', 0),
    'SDL_CreateWindowWithProperties': ('static', 'Window', 'with_properties'), 'SDL_CreateRendererWithProperties': ('static', 'Renderer', 'with_properties'),
    'SDL_CreateSoftwareRenderer': ('method', 'Surface', 'create_renderer', 0), 'SDL_CreateGPURenderer': ('method', 'GPUDevice', 'create_renderer', 0),
    'SDL_GetRenderWindow': ('method', 'Renderer', 'window', 0), 'SDL_GetWindowFromID': ('static', 'Window', 'from_id'),
    'SDL_GetWindows': ('static', 'Window', 'all'), 'SDL_GetGrabbedWindow': ('static', 'Window', 'grabbed'),
    'SDL_GetKeyboardFocus': ('static', 'Window', 'keyboard_focus'), 'SDL_GetMouseFocus': ('static', 'Window', 'mouse_focus'),
    'SDL_GL_CreateContext': ('method', 'Window', 'gl_create_context', 0), 'SDL_GL_MakeCurrent': ('method', 'Window', 'gl_make_current', 0),
    'SDL_GL_SwapWindow': ('method', 'Window', 'gl_swap', 0), 'SDL_GL_GetCurrentWindow': ('static', 'Window', 'gl_current'),
    'SDL_GL_GetCurrentContext': ('static', 'GLContext', 'current'), 'SDL_GL_DestroyContext': None,
    'SDL_CreateTexture': ('method', 'Renderer', 'create_texture', 0), 'SDL_CreateTextureFromSurface': ('method', 'Renderer', 'create_texture_from_surface', 0),
    'SDL_CreateTextureWithProperties': ('method', 'Renderer', 'create_texture_with_properties', 0),
    'SDL_GetRendererFromTexture': ('method', 'Texture', 'renderer', 0), 'SDL_GetRenderTarget': ('method', 'Renderer', 'target', 0),
    'SDL_SetRenderTarget': ('method', 'Renderer', 'set_target', 0), 'SDL_RenderReadPixels': ('method', 'Renderer', 'read_pixels', 0),
    'SDL_RenderTexture': ('method', 'Renderer', 'draw_texture', 0), 'SDL_RenderTextureRotated': ('method', 'Renderer', 'draw_texture_rotated', 0),
    'SDL_RenderTextureAffine': ('method', 'Renderer', 'draw_texture_affine', 0), 'SDL_RenderTextureTiled': ('method', 'Renderer', 'draw_texture_tiled', 0),
    'SDL_RenderTexture9Grid': ('method', 'Renderer', 'draw_texture_9grid', 0), 'SDL_RenderTexture9GridTiled': ('method', 'Renderer', 'draw_texture_9grid_tiled', 0),
    'SDL_GetWindowSurface': ('method', 'Window', 'surface', 0), 'SDL_GetWindowProperties': ('method', 'Window', 'properties', 0),
    # surfaces
    'SDL_LoadBMP': ('static', 'Surface', 'load_bmp'), 'SDL_LoadBMP_IO': ('method', 'IOStream', 'load_bmp', 0), 'SDL_LoadPNG': ('static', 'Surface', 'load_png'),
    'SDL_LoadPNG_IO': ('method', 'IOStream', 'load_png', 0), 'SDL_LoadSurface': ('static', 'Surface', 'load'), 'SDL_LoadSurface_IO': ('method', 'IOStream', 'load_surface', 0),
    'SDL_SaveBMP_IO': ('method', 'Surface', 'save_bmp_io', 0), 'SDL_SavePNG_IO': ('method', 'Surface', 'save_png_io', 0),
    'SDL_CreateSurfaceFrom': ('static', 'Surface', 'from_pixels'), 'SDL_CreateSurfacePalette': ('method', 'Surface', 'create_palette', 0),
    'SDL_CreateColorCursor': ('method', 'Surface', 'create_cursor', 0), 'SDL_CreateAnimatedCursor': ('static', 'Cursor', 'animated'),
    'SDL_CreateSystemCursor': ('static', 'Cursor', 'system'), 'SDL_GetCursor': ('static', 'Cursor', 'current'),
    'SDL_GetDefaultCursor': ('static', 'Cursor', 'default_cursor'), 'SDL_SetCursor': ('method', 'Cursor', 'use', 0),
    'SDL_GetSurfacePixels': ('method', 'Surface', 'pixels', 0), 'SDL_SetSurfacePixels': ('method', 'Surface', 'set_pixels', 0),
    'SDL_ConvertPixels': ('module', None, 'convert_pixels'), 'SDL_ConvertPixelsAndColorspace': ('module', None, 'convert_pixels_and_colorspace'),
    'SDL_PremultiplyAlpha': ('module', None, 'premultiply_alpha'),
    # streams
    'SDL_IOFromMem': ('static', 'IOStream', 'from_mem'), 'SDL_IOFromConstMem': ('static', 'IOStream', 'from_const_mem'),
    'SDL_IOFromDynamicMem': ('static', 'IOStream', 'from_dynamic_mem'), 'SDL_IOprintf': ('method', 'IOStream', 'printf', 0),
    'SDL_LoadFile_IO': ('method', 'IOStream', 'load_all', 0), 'SDL_SaveFile_IO': ('method', 'IOStream', 'save_all', 0),
    'SDL_LoadWAV_IO': ('method', 'IOStream', 'load_wav', 0), 'SDL_LoadWAV': ('static', 'AudioStream', 'load_wav'),
    # audio
    'SDL_OpenAudioDeviceStream': ('static', 'AudioStream', 'open_device'), 'SDL_BindAudioStream': ('method', 'AudioDevice', 'bind', 0),
    'SDL_BindAudioStreams': ('method', 'AudioDevice', 'bind_all', 0), 'SDL_UnbindAudioStreams': ('static', 'AudioStream', 'unbind_all'),
    'SDL_GetAudioPlaybackDevices': ('static', 'AudioDevice', 'playback_devices'), 'SDL_GetAudioRecordingDevices': ('static', 'AudioDevice', 'recording_devices'),
    'SDL_GetNumAudioDrivers': ('static', 'AudioDevice', 'num_drivers'), 'SDL_GetAudioDriver': ('static', 'AudioDevice', 'driver'),
    'SDL_GetCurrentAudioDriver': ('static', 'AudioDevice', 'current_driver'), 'SDL_MixAudio': ('module', None, 'mix_audio'),
    'SDL_ConvertAudioSamples': ('module', None, 'convert_audio_samples'), 'SDL_GetAudioFormatName': ('module', None, 'get_audio_format_name'),
    'SDL_GetSilenceValueForFormat': ('module', None, 'get_silence_value_for_format'),
    # devices by id
    'SDL_GetGamepadFromID': ('static', 'Gamepad', 'from_id'), 'SDL_GetJoystickFromID': ('static', 'Joystick', 'from_id'),
    'SDL_GetHapticFromID': ('static', 'Haptic', 'from_id'), 'SDL_GetSensorFromID': ('static', 'Sensor', 'from_id'),
    'SDL_OpenHapticFromJoystick': ('method', 'Joystick', 'open_haptic', 0), 'SDL_OpenHapticFromMouse': ('static', 'Haptic', 'from_mouse'),
    'SDL_GetGamepadJoystick': ('method', 'Gamepad', 'joystick', 0), 'SDL_GetGamepadFromPlayerIndex': ('static', 'Gamepad', 'from_player_index'),
    'SDL_GetJoystickFromPlayerIndex': ('static', 'Joystick', 'from_player_index'), 'SDL_hid_open_path': ('static', 'HidDevice', 'open_path'),
    'SDL_AttachVirtualJoystick': ('static', 'Joystick', 'attach_virtual'), 'SDL_DetachVirtualJoystick': ('static', 'Joystick', 'detach_virtual'),
    'SDL_GetTrayEntries': ('method', 'TrayMenu', 'entries', 0), 'SDL_GetTraySubmenu': ('method', 'TrayEntry', 'submenu', 0),
    'SDL_IsJoystickVirtual': ('static', 'Joystick', 'is_virtual'), 'SDL_IsGamepad': ('static', 'Gamepad', 'is_gamepad'),
    # storage, trays, processes
    'SDL_OpenTitleStorage': ('static', 'Storage', 'title'), 'SDL_OpenUserStorage': ('static', 'Storage', 'user'), 'SDL_OpenFileStorage': ('static', 'Storage', 'file'),
    'SDL_CreateProcessWithProperties': ('static', 'Process', 'with_properties'), 'SDL_CreateTrayMenu': ('method', 'Tray', 'create_menu', 0),
    'SDL_CreateTraySubmenu': ('method', 'TrayEntry', 'create_submenu', 0), 'SDL_InsertTrayEntryAt': ('method', 'TrayMenu', 'insert_entry', 0),
    'SDL_LoadFileAsync': ('method', 'AsyncIOQueue', 'load_file', 1), 'SDL_AddTimerNS': ('static', 'Timer', 'ns'),
    # events: functions of the event queue
    'SDL_PollEvent': ('module', None, 'poll_event'), 'SDL_WaitEvent': ('module', None, 'wait_event'), 'SDL_WaitEventTimeout': ('module', None, 'wait_event_timeout'),
    'SDL_PushEvent': ('method', 'Event', 'push', 0), 'SDL_PeepEvents': ('module', None, 'peep_events'),
    'SDL_GetWindowFromEvent': ('method', 'Event', 'window', 0), 'SDL_GetEventDescription': ('method', 'Event', 'description', 0),
    'SDL_ConvertEventToRenderCoordinates': ('method', 'Renderer', 'convert_event_coordinates', 0),
    # clipboard, hints, logs
    'SDL_SetClipboardText': ('static', 'Clipboard', 'set_text'), 'SDL_GetClipboardText': ('static', 'Clipboard', 'text'),
    'SDL_HasClipboardText': ('static', 'Clipboard', 'has_text'), 'SDL_SetPrimarySelectionText': ('static', 'Clipboard', 'set_primary_selection_text'),
    'SDL_GetPrimarySelectionText': ('static', 'Clipboard', 'primary_selection_text'), 'SDL_HasPrimarySelectionText': ('static', 'Clipboard', 'has_primary_selection_text'),
    'SDL_SetClipboardData': ('static', 'Clipboard', 'set_data'), 'SDL_GetClipboardData': ('static', 'Clipboard', 'data'),
    'SDL_ClearClipboardData': ('static', 'Clipboard', 'clear'), 'SDL_HasClipboardData': ('static', 'Clipboard', 'has_data'),
    'SDL_GetClipboardMimeTypes': ('static', 'Clipboard', 'mime_types'),
    'SDL_SetHint': ('static', 'Hint', 'set'), 'SDL_SetHintWithPriority': ('static', 'Hint', 'set_with_priority'), 'SDL_GetHint': ('static', 'Hint', 'get'),
    'SDL_GetHintBoolean': ('static', 'Hint', 'get_boolean'), 'SDL_ResetHint': ('static', 'Hint', 'reset'), 'SDL_ResetHints': ('static', 'Hint', 'reset_all'),
    'SDL_AddHintCallback': ('static', 'Hint', 'add_callback'), 'SDL_RemoveHintCallback': ('static', 'Hint', 'remove_callback'),
    'SDL_Log': ('static', 'Log', 'log'), 'SDL_LogTrace': ('static', 'Log', 'trace'), 'SDL_LogVerbose': ('static', 'Log', 'verbose'),
    'SDL_LogDebug': ('static', 'Log', 'debug'), 'SDL_LogInfo': ('static', 'Log', 'info'), 'SDL_LogWarn': ('static', 'Log', 'warn'),
    'SDL_LogError': ('static', 'Log', 'error'), 'SDL_LogCritical': ('static', 'Log', 'critical'), 'SDL_LogMessage': ('static', 'Log', 'message'),
    'SDL_SetLogPriorities': ('static', 'Log', 'set_priorities'), 'SDL_SetLogPriority': ('static', 'Log', 'set_priority'),
    'SDL_GetLogPriority': ('static', 'Log', 'priority'), 'SDL_ResetLogPriorities': ('static', 'Log', 'reset_priorities'),
    'SDL_SetLogPriorityPrefix': ('static', 'Log', 'set_priority_prefix'), 'SDL_SetLogOutputFunction': ('static', 'Log', 'set_output_function'),
    'SDL_GetLogOutputFunction': ('static', 'Log', 'output_function'),
    # GPU
    'SDL_ClaimWindowForGPUDevice': ('method', 'GPUDevice', 'claim_window', 0), 'SDL_ReleaseWindowFromGPUDevice': ('method', 'GPUDevice', 'release_window', 0),
    'SDL_WriteGPUTransferBuffer': ('method', 'GPUTransferBuffer', 'write', 1), 'SDL_ReadGPUTransferBuffer': ('method', 'GPUTransferBuffer', 'read', 1),
    'SDL_MapGPUTransferBuffer': ('method', 'GPUTransferBuffer', 'map', 1), 'SDL_UnmapGPUTransferBuffer': ('method', 'GPUTransferBuffer', 'unmap', 1),
    'SDL_AcquireGPUCommandBuffer': ('method', 'GPUDevice', 'acquire_command_buffer', 0),
    'SDL_SubmitGPUCommandBufferAndAcquireFence': ('method', 'GPUCommandBuffer', 'submit_and_acquire_fence', 0),
    'SDL_SubmitGPUCommandBuffer': ('method', 'GPUCommandBuffer', 'submit', 0), 'SDL_CancelGPUCommandBuffer': ('method', 'GPUCommandBuffer', 'cancel', 0),
    'SDL_QueryGPUFence': ('method', 'GPUFence', 'query', 1), 'SDL_WaitForGPUFences': ('method', 'GPUDevice', 'wait_for_fences', 0),
    'SDL_PackData': ('module', None, 'pack_data'), 'SDL_UnpackData': ('module', None, 'unpack_data'),
    'SDL_GetGPUTextureFormatFromPixelFormat': ('module', None, 'gpu_texture_format_from_pixel_format'),
    'SDL_GetPixelFormatFromGPUTextureFormat': ('module', None, 'pixel_format_from_gpu_texture_format'),
    'SDL_GPUTextureFormatTexelBlockSize': ('module', None, 'gpu_texture_format_texel_block_size'),
    'SDL_CalculateGPUTextureFormatSize': ('module', None, 'calculate_gpu_texture_format_size'),
    'SDL_GPUSupportsShaderFormats': ('static', 'GPUDevice', 'supports_shader_formats'), 'SDL_GPUSupportsProperties': ('static', 'GPUDevice', 'supports_properties'),
    'SDL_GetNumGPUDrivers': ('static', 'GPUDevice', 'num_drivers'), 'SDL_GetGPUDriver': ('static', 'GPUDevice', 'driver'),
    'SDL_CreateGPUDeviceWithProperties': ('static', 'GPUDevice', 'with_properties'),
    # rects
    'SDL_HasRectIntersection': ('method', 'Rect', 'has_intersection', 0), 'SDL_GetRectIntersection': ('method', 'Rect', 'intersection', 0),
    'SDL_GetRectUnion': ('method', 'Rect', 'union', 0), 'SDL_GetRectAndLineIntersection': ('method', 'Rect', 'line_intersection', 0),
    'SDL_GetRectEnclosingPoints': ('static', 'Rect', 'enclosing'), 'SDL_HasRectIntersectionFloat': ('method', 'FRect', 'has_intersection', 0),
    'SDL_GetRectIntersectionFloat': ('method', 'FRect', 'intersection', 0), 'SDL_GetRectUnionFloat': ('method', 'FRect', 'union', 0),
    'SDL_GetRectAndLineIntersectionFloat': ('method', 'FRect', 'line_intersection', 0), 'SDL_GetRectEnclosingPointsFloat': ('static', 'FRect', 'enclosing'),
    # displays
    'SDL_GetDisplays': ('static', 'Display', 'all'), 'SDL_GetPrimaryDisplay': ('static', 'Display', 'primary'),
    'SDL_GetDisplayForWindow': ('method', 'Window', 'display', 0), 'SDL_GetDisplayForPoint': ('static', 'Display', 'for_point'),
    'SDL_GetDisplayForRect': ('static', 'Display', 'for_rect'),
}
# input devices without handles: functions used through the class
STATIC_PREFIX = [('Keyboard', 'Keyboard'), ('Key', 'Keyboard'), ('Scancode', 'Keyboard'), ('ModState', 'Keyboard'), ('TextInput', 'Keyboard'),
                 ('ScreenKeyboard', 'Keyboard'), ('Mouse', 'Mouse'), ('RelativeMouse', 'Mouse'), ('Cursor', 'Mouse'), ('Touch', 'Touch'),
                 ('Finger', 'Touch'), ('Pen', 'Pen'), ('Gamepad', 'Gamepad'), ('Joystick', 'Joystick'), ('Haptic', 'Haptic'),
                 ('Sensor', 'Sensor'), ('Camera', 'Camera'), ('Display', 'Display'), ('Tray', 'Tray')]


def snake(n):
    n = n.replace('VSync', 'Vsync')
    n = re.sub(r'([A-Z]+)([A-Z][a-z])', r'\1_\2', n)
    n = re.sub(r'([a-z0-9])([A-Z])', r'\1_\2', n)
    n = n.replace('2_D', '2D').replace('3_D', '3D').replace('9_Grid', '9grid')
    return n.lower().strip('_')


def drop_get(m):
    return m[4:] if m.startswith('get_') and len(m) > 4 else m


def strip(name, tokens):
    for t in tokens:
        for tt in (t + 'es', t + 's', t) if not t.endswith('_') else (t,):
            if tt in name and not (tt != t and name.find(tt) + len(tt) < len(name) and name[name.find(tt) + len(tt)].islower()):
                return name.replace(tt, '', 1)
    return name


def base(t):
    return t.replace('const ', '').replace('*', '').strip()


def target0(f):
    n = f['name']
    c = n[4:]
    ps = f['params']
    if n in OVERRIDES:
        return OVERRIDES[n]
    if n in CTOR:
        return ('ctor', CTOR[n], None)
    first = base(ps[0]['type']) if ps else None
    if first in HANDLE and (ps[0]['type'].count('*') <= 1):
        cls, toks = HANDLE[first]
        if first == 'SDL_Event' and ps[0]['type'].strip().endswith('**'):
            pass
        else:
            return ('method', cls, snake(strip(c, toks)) or 'value')
    if first in VALUE:
        return ('method', VALUE[first], snake(strip(c, ['Rect'])))
    if first in IDS:
        cls = 'Gamepad' if 'Gamepad' in c else IDS[first]
        return ('static', cls, snake(strip(c, [cls])))
    for pre, cls in STATIC_PREFIX:
        if pre in c and not c.startswith(('Create', 'Open', 'Load')):
            return ('static', cls, snake(strip(c, [pre])) if pre not in ('Key', 'Scancode', 'ModState', 'TextInput', 'Cursor') else snake(c))
    if 'GPU' in c:
        return ('static', 'GPUDevice', snake(strip(c, ['GPU'])))
    return ('module', None, snake(c))


DRAW = ('Point', 'Points', 'Line', 'Lines', 'Rect', 'Rects', 'Geometry', 'GeometryRaw', 'DebugText', 'DebugTextFormat')


def target(f):
    t = target0(f)
    if t is None:
        return None
    kind, owner, name = t[0], t[1], t[2]
    if kind in ('method', 'static') and f['name'] not in OVERRIDES and owner != 'Properties':
        name = drop_get(name or '')
        if name in ('', 'get'):
            name = 'all'
    if owner == 'Renderer' and f['name'][4:].startswith('Render') and f['name'][10:] in DRAW:
        name = 'draw_' + snake(f['name'][10:])
    if kind == 'method':
        if len(t) > 3:
            idx = t[3]
        else:
            idx = -1
            for i, p in enumerate(f['params']):
                b = base(p['type'])
                if (b in HANDLE and HANDLE[b][0] == owner) or (b in VALUE and VALUE[b] == owner):
                    idx = i
                    break
        return (kind, owner, name, idx)
    return (kind, owner, name, -1)


def display(f):
    t = target(f)
    if t is None:
        return 'SDL.' + f['name'][4:]
    kind, owner, name = t[0], t[1], t[2]
    if kind == 'ctor':
        return 'SDL.' + owner
    if kind in ('method', 'static'):
        return owner + '.' + name
    return 'SDL.' + name
