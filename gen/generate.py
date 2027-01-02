#!/usr/bin/env python3
"""Generate the SDL module's bindings from gen/api.json (written by gen/parse.py from SDL3's headers).

Writes src_gen/structs.hpp and structs.cpp (plain structs and events), constants.cpp, functions_<n>.cpp and
coverage.txt. Functions the rules cannot bind are written by hand in src/special.cpp (SPECIAL) or left out on
purpose (SKIP and SKIP_HEADERS, with the reason). Do not edit src_gen/: change this file and run it again.
"""
import json, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import objects

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.dirname(HERE), 'src_gen')
API = json.load(open(os.path.join(HERE, 'api.json')))
STRUCTS = {s['name']: s for s in API['structs']}
TYPEDEFS = {t['name']: t['type'] for t in API['typedefs']}
ENUMS = {e['name'] for e in API['enums']}

SKIP_HEADERS = {
    'SDL_stdinc': 'C library replacements (memory, strings, math, iconv, sorting): y-- has its own',
    'SDL_mutex': 'threads: a library never runs y-- code on another thread (see the planned threads library)',
    'SDL_atomic': 'threads: see SDL_mutex', 'SDL_thread': 'threads: see SDL_mutex',
    'SDL_main': 'application entry plumbing for C programs', 'SDL_vulkan': 'native Vulkan handles',
    'SDL_metal': 'native Metal handles', 'SDL_loadso': 'loading shared objects belongs to an FFI library',
    'SDL_assert': 'C assertion machinery',
}
SKIP = {}
for n in ['Init', 'InitSubSystem', 'Quit', 'QuitSubSystem', 'SetMainReady']:
    SKIP['SDL_' + n] = 'subsystems start on first use and stop when the program ends'
for n in ['DestroyWindow', 'DestroyRenderer', 'DestroyTexture', 'DestroySurface', 'CloseIO', 'CloseGamepad', 'CloseJoystick', 'CloseHaptic',
          'CloseSensor', 'CloseCamera', 'DestroyAudioStream', 'DestroyCursor', 'DestroyPalette', 'CloseStorage', 'DestroyProcess', 'DestroyTray',
          'hid_close', 'DestroyAsyncIOQueue', 'CloseAudioDevice', 'DestroyProperties', 'RemoveTimer', 'GL_DestroyContext', 'RemoveTrayEntry',
          'DestroyGPUDevice', 'ReleaseGPUTexture', 'ReleaseGPUSampler', 'ReleaseGPUBuffer', 'ReleaseGPUTransferBuffer', 'ReleaseGPUComputePipeline',
          'ReleaseGPUShader', 'ReleaseGPUGraphicsPipeline', 'ReleaseGPUFence', 'DestroyGPURenderState']:
    SKIP['SDL_' + n] = 'the object releases itself when it goes (or with close())'
SKIP['SDL_RemoveTrayEntry'] = 'hand-written as RemoveTrayEntry is not a release: see special.cpp'
del SKIP['SDL_RemoveTrayEntry']
for n, why in {'SDL_free': 'memory is managed by the objects',
               'SDL_GL_GetProcAddress': 'native pointer', 'SDL_EGL_GetProcAddress': 'native pointer', 'SDL_EGL_GetCurrentDisplay': 'native handle',
               'SDL_EGL_GetCurrentConfig': 'native handle', 'SDL_EGL_GetWindowSurface': 'native handle', 'SDL_EGL_SetAttributeCallbacks': 'native callbacks',
               'SDL_GL_LoadLibrary': 'OpenGL loader plumbing', 'SDL_GL_UnloadLibrary': 'OpenGL loader plumbing',
               'SDL_GetRenderMetalLayer': 'native handle', 'SDL_GetRenderMetalCommandEncoder': 'native handle',
               'SDL_AddVulkanRenderSemaphores': 'native handle', 'SDL_SetWindowsMessageHook': 'Windows only, native',
               'SDL_SetX11EventHook': 'native X11 events', 'SDL_GetDirect3D9AdapterIndex': 'Windows only', 'SDL_GetDXGIOutputInfo': 'Windows only',
               'SDL_SetiOSAnimationCallback': 'iOS only', 'SDL_SetiOSEventPump': 'iOS only', 'SDL_OnApplicationWillTerminate': 'mobile app plumbing',
               'SDL_OnApplicationDidReceiveMemoryWarning': 'mobile app plumbing', 'SDL_OnApplicationWillEnterBackground': 'mobile app plumbing',
               'SDL_OnApplicationDidEnterBackground': 'mobile app plumbing', 'SDL_OnApplicationWillEnterForeground': 'mobile app plumbing',
               'SDL_OnApplicationDidEnterForeground': 'mobile app plumbing', 'SDL_OnApplicationDidChangeStatusBarOrientation': 'mobile app plumbing',
               'SDL_GetGDKTaskQueue': 'Xbox only', 'SDL_GetGDKDefaultUser': 'Xbox only', 'SDL_GetAndroidJNIEnv': 'Android only',
               'SDL_GetAndroidActivity': 'Android only', 'SDL_GetAndroidSDKVersion': 'Android only', 'SDL_IsChromebook': 'Android only',
               'SDL_IsDeXMode': 'Android only', 'SDL_SendAndroidBackButton': 'Android only', 'SDL_GetAndroidInternalStoragePath': 'Android only',
               'SDL_GetAndroidExternalStorageState': 'Android only', 'SDL_GetAndroidExternalStoragePath': 'Android only',
               'SDL_GetAndroidCachePath': 'Android only', 'SDL_RequestAndroidPermission': 'Android only', 'SDL_ShowAndroidToast': 'Android only',
               'SDL_SendAndroidMessage': 'Android only', 'SDL_SetLinuxThreadPriority': 'thread plumbing', 'SDL_SetLinuxThreadPriorityAndPolicy': 'thread plumbing',
               'SDL_GetWindowsMessageHook': 'Windows only', 'SDL_SetWindowsMessageHook': 'Windows only', 'SDL_GetPointerProperty': 'native pointers',
               'SDL_SetPointerProperty': 'native pointers', 'SDL_SetPointerPropertyWithCleanup': 'native pointers',
               'SDL_GetIOProperties': None, 'SDL_ReportAssertion': 'assertions', 'SDL_GetMemoryFunctions': 'memory', 'SDL_SetMemoryFunctions': 'memory',
               'SDL_aligned_alloc': 'memory', 'SDL_aligned_free': 'memory', 'SDL_SetX11EventHook': 'native X11 events',
               'SDL_GetJoystickGUIDInfo': None, 'SDL_RunOnMainThread': 'the program runs on the main thread already',
               'SDL_IsMainThread': None,
               'SDL_GDKSuspendGPU': 'Xbox only', 'SDL_GDKResumeGPU': 'Xbox only',
               'SDL_SetAudioStreamGetCallback': 'runs on the audio thread, where y-- code never runs (put data with PutAudioStreamData)',
               'SDL_SetAudioStreamPutCallback': 'runs on the audio thread, where y-- code never runs (read data with GetAudioStreamData)',
               'SDL_SetAudioPostmixCallback': 'runs on the audio thread, where y-- code never runs',
               'SDL_PutAudioStreamDataNoCopy': 'its completion callback runs on the audio thread; PutAudioStreamData copies instead',
               'SDL_OpenIO': 'a stream implemented in y-- would be called by SDL from any thread', 'SDL_OpenStorage': 'a storage implemented in y-- would be called by SDL from any thread',
               'SDL_SetErrorV': 'va_list form of SetError', 'SDL_LogMessageV': 'va_list form of LogMessage', 'SDL_IOvprintf': 'va_list form of IOprintf',
               'SDL_hid_free_enumeration': 'hid_enumerate returns a y-- list', 'SDL_GetDefaultLogOutputFunction': 'a native function pointer (SetLogOutputFunction(None) restores it)'}.items():
    if why:
        SKIP[n] = why

# functions written by hand: every m.fn("Name", ...) in src/*.cpp
SPECIAL = set()
SRC = os.path.join(os.path.dirname(HERE), 'src')
for fn in os.listdir(SRC):
    if fn.endswith('.cpp'):
        text = open(os.path.join(SRC, fn)).read()
        SPECIAL |= {'SDL_' + n for n in re.findall(r'bindAs\(m, "SDL_(\w+)"', text)}
        SPECIAL |= {'SDL_' + n for n in re.findall(r'\b(?:hidRead|hidStr|logAt)\("(\w+)"', text)}

# ------------------------------------------------------------------------------------------------ types
INT_BASE = {'int', 'Uint8', 'Uint16', 'Uint32', 'Uint64', 'Sint8', 'Sint16', 'Sint32', 'Sint64', 'size_t', 'unsigned short', 'unsigned int',
            'short', 'long', 'unsigned char', 'char', 'wchar_t'}


def resolve(t):
    t = t.replace('const ', '').strip()
    seen = 0
    while t in TYPEDEFS and seen < 5:
        t = TYPEDEFS[t].replace('const ', '').strip()
        seen += 1
    return t


def is_int(t):
    t = t.replace('const ', '').strip()
    return t in INT_BASE or t in ENUMS or resolve(t) in INT_BASE


HANDLES = {'SDL_Window': 'K_Window', 'SDL_Renderer': 'K_Renderer', 'SDL_Texture': 'K_Texture', 'SDL_Surface': 'K_Surface',
           'SDL_IOStream': 'K_IOStream', 'SDL_Gamepad': 'K_Gamepad', 'SDL_Joystick': 'K_Joystick', 'SDL_Haptic': 'K_Haptic',
           'SDL_Sensor': 'K_Sensor', 'SDL_Camera': 'K_Camera', 'SDL_AudioStream': 'K_AudioStream', 'SDL_Cursor': 'K_Cursor',
           'SDL_Palette': 'K_Palette', 'SDL_Storage': 'K_Storage', 'SDL_Process': 'K_Process', 'SDL_Tray': 'K_Tray',
           'SDL_TrayMenu': 'K_TrayMenu', 'SDL_TrayEntry': 'K_TrayEntry', 'SDL_hid_device': 'K_HidDevice', 'SDL_AsyncIO': 'K_AsyncIO',
           'SDL_AsyncIOQueue': 'K_AsyncIOQueue', 'SDL_GPUDevice': 'K_GPUDevice', 'SDL_GPUBuffer': 'K_GPUBuffer',
           'SDL_GPUTransferBuffer': 'K_GPUTransferBuffer', 'SDL_GPUTexture': 'K_GPUTexture', 'SDL_GPUSampler': 'K_GPUSampler',
           'SDL_GPUShader': 'K_GPUShader', 'SDL_GPUComputePipeline': 'K_GPUComputePipeline', 'SDL_GPUGraphicsPipeline': 'K_GPUGraphicsPipeline',
           'SDL_GPUFence': 'K_GPUFence', 'SDL_GPUCommandBuffer': 'K_GPUCommandBuffer', 'SDL_GPURenderPass': 'K_GPURenderPass',
           'SDL_GPUComputePass': 'K_GPUComputePass', 'SDL_GPUCopyPass': 'K_GPUCopyPass', 'SDL_GPURenderState': 'K_GPURenderState'}
GPU_STRUCTS = [s['name'] for s in API['structs'] if s['name'].startswith('SDL_GPU') and s['name'] != 'SDL_GPUVulkanOptions']
# arrays inside GPU structs: pointer field -> its count field
GPU_ARRAYS = {'vertex_buffer_descriptions': 'num_vertex_buffers', 'vertex_attributes': 'num_vertex_attributes',
              'color_target_descriptions': 'num_color_targets', 'sampler_bindings': 'num_sampler_bindings',
              'storage_textures': 'num_storage_textures', 'storage_buffers': 'num_storage_buffers'}
# the object stops being usable after these calls
ENDS = {'SDL_SubmitGPUCommandBuffer': (0, 'K_GPUCommandBuffer'), 'SDL_CancelGPUCommandBuffer': (0, 'K_GPUCommandBuffer'),
        'SDL_EndGPURenderPass': (0, 'K_GPURenderPass'), 'SDL_EndGPUComputePass': (0, 'K_GPUComputePass'), 'SDL_EndGPUCopyPass': (0, 'K_GPUCopyPass')}
IDS = {'SDL_AudioDeviceID': 'K_AudioDevice', 'SDL_PropertiesID': 'K_Properties', 'SDL_TimerID': 'K_Timer'}
KIND_NAME = {v: k[4:] if k.startswith('SDL_') else k for k, v in list(HANDLES.items()) + list(IDS.items())}
KIND_NAME['K_HidDevice'] = 'HidDevice'
KIND_NAME['K_GLContext'] = 'GLContext'
KIND_NAME.update({'K_AudioDevice': 'AudioDevice', 'K_Properties': 'Properties', 'K_Timer': 'Timer'})

VALUES = ['SDL_Point', 'SDL_FPoint', 'SDL_Rect', 'SDL_FRect', 'SDL_Color', 'SDL_FColor', 'SDL_Vertex', 'SDL_AudioSpec', 'SDL_CameraSpec',
          'SDL_DateTime', 'SDL_Finger', 'SDL_PathInfo', 'SDL_DisplayMode', 'SDL_PixelFormatDetails', 'SDL_Locale', 'SDL_GUID',
          'SDL_MessageBoxColor']
EVENT_UNION = STRUCTS['SDL_Event']
EVENTS = [f['type'] for f in EVENT_UNION['fields'] if f['type'].startswith('SDL_') and f['type'] in STRUCTS]


def short(n):
    return n[4:] if n.startswith('SDL_') else n


def field_kind(t):
    m = re.match(r'^(.*)\[(\w+)\]$', t)
    if m:
        et = m.group(1).strip()
        return ('array', 'float' if et == 'float' else ('char' if et == 'char' else 'int'), m.group(2))
    tt = t.replace('const ', '').strip()
    if tt in ('float', 'double'):
        return ('float',)
    if tt == 'bool':
        return ('bool',)
    if is_int(tt):
        return ('int', tt)
    if tt in VALUES or tt in EVENTS:
        return ('value', tt)
    if tt == 'char *':
        return ('text',)
    return ('skip',)


def yfield(n):
    return re.sub(r'([a-z0-9])([A-Z])', r'\1_\2', n).replace('ID', '_id').replace('__', '_').lower().strip('_')


# texts SDL always gives (the others, such as Locale.country and DropEvent.source, can be None)
TEXTS = {('SDL_TextInputEvent', 'text'), ('SDL_TextEditingEvent', 'text'), ('SDL_Locale', 'language')}


def field_out(v, f):
    e = 'x.' + f['name']
    return f'str({e} ? {e} : "")' if (v, f['name']) in TEXTS else out_expr(field_kind(f['type']), e)


def gen_structs():
    names = VALUES + EVENTS
    h = ['// generated by gen/generate.py: do not edit', '#pragma once', 'namespace ysdl {']
    for v in names:
        s = short(v)
        h += [f'extern Class *{s}_cls;', f'{v} {s}_in(const Value &v, const char *what, int l, int c);', f'Value {s}_out(const {v} &x);',
              f'void {s}_back(const Value &inst, const {v} &x);']
    h.append('Value Event_out(const SDL_Event &e);')
    h.append('SDL_Event Event_in(const Value &v, int l, int c); // the member that matches the type; the rest zero')
    h.append('} // namespace ysdl')
    o = ['// generated by gen/generate.py: do not edit', '#include "../src/rt.hpp"', '#include <cstring>', '', 'namespace ysdl {']
    for v in names:
        o.append(f'Class *{short(v)}_cls = nullptr;')
    for v in names:
        s = short(v)
        fs = [f for f in STRUCTS[v]['fields'] if f['type'] != 'UNION' and field_kind(f['type'])[0] != 'skip' and not f['name'].startswith('padding') and f['name'] != 'reserved']
        o.append(f'Value {s}_out(const {v} &x) {{\n\tValue r = newObject({s}_cls);')
        for f in fs:
            o.append(f'\tsetField(r, "{yfield(f["name"])}", {field_out(v, f)});')
        o.append('\treturn r;\n}')
        o.append(f'void {s}_back(const Value &r, const {v} &x) {{')
        for f in fs:
            o.append(f'\tsetField(r, "{yfield(f["name"])}", {field_out(v, f)});')
        o.append('}')
        ins = [f for f in fs if field_kind(f['type'])[0] != 'text']
        o.append(f'{v} {s}_in(const Value &v, const char *what, int l, int c) {{\n\t{v} x;\n\tmemset(&x, 0, sizeof x);')
        o.append(f'\tif (isA(v, {s}_cls)) {{')
        for f in ins:
            o.append('\t\t' + in_stmt(field_kind(f['type']), 'x.' + f['name'], f'fieldOf(v, "{yfield(f["name"])}")', yfield(f['name'])))
        o.append('\t\treturn x;\n\t}')
        o.append('\tif (v.type == ValueType::LIST || v.type == ValueType::TUPLE || v.type == ValueType::VECTOR) {\n\t\tconst auto &e = listOf(v, what, l, c);')
        o.append(f'\t\tif (e.size() != {len(ins)})\n\t\t\tthrow ValueError(std::string(what) + ": a {s} as a list has {len(ins)} elements ({", ".join(f["name"] for f in ins)})", l, c);')
        for i, f in enumerate(ins):
            o.append('\t\t' + in_stmt(field_kind(f['type']), 'x.' + f['name'], f'e[{i}]', f['name']))
        o.append(f'\t\treturn x;\n\t}}\n\tthrow TypeError(std::string(what) + ": expected a {s}", l, c);\n}}')
    # events: the union member that matches the type
    o.append('Value Event_out(const SDL_Event &e) {\n\tValue r = newObject(Event_cls);\n\tsetField(r, "type", Value::Int(e.type));\n\tsetField(r, "timestamp", Value::Int((long long)e.common.timestamp));\n\tswitch (e.type) {')
    for etype, member in EVENT_MAP:
        st = next(f['type'] for f in EVENT_UNION['fields'] if f['name'] == member)
        o.append(f'\tcase {etype}: setField(r, "{member}", {short(st)}_out(e.{member})); break;')
    o.append('\tdefault:\n\t\tif (e.type >= SDL_EVENT_USER && e.type <= SDL_EVENT_LAST) setField(r, "user", UserEvent_out(e.user));\n\t\telse setField(r, "common", CommonEvent_out(e.common));\n\t\tbreak;\n\t}\n\treturn r;\n}')
    o.append('SDL_Event Event_in(const Value &v, int l, int c) {\n\tSDL_Event e;\n\tmemset(&e, 0, sizeof e);\n\tif (!isA(v, Event_cls))\n\t\tthrow TypeError("SDL: expected an Event", l, c);\n\te.type = (Uint32)num(fieldOf(v, "type"), "Event", "type", l, c);\n\tswitch (e.type) {')
    for etype, member in EVENT_MAP:
        st = next(f['type'] for f in EVENT_UNION['fields'] if f['name'] == member)
        o.append(f'\tcase {etype}: if (isA(fieldOf(v, "{member}"), {short(st)}_cls)) e.{member} = {short(st)}_in(fieldOf(v, "{member}"), "Event.{member}", l, c); break;')
    o.append('\tdefault:\n\t\tif (isA(fieldOf(v, "user"), UserEvent_cls)) e.user = UserEvent_in(fieldOf(v, "user"), "Event.user", l, c);\n\t\tbreak;\n\t}\n\te.type = (Uint32)num(fieldOf(v, "type"), "Event", "type", l, c);\n\treturn e;\n}')
    o.append('Class *Event_cls = nullptr;')
    o.append('void registerStructs(Module &m) {')
    for v in names:
        s = short(v)
        fs = [f for f in STRUCTS[v]['fields'] if f['type'] != 'UNION' and field_kind(f['type'])[0] not in ('skip', 'text') and not f['name'].startswith('padding') and f['name'] != 'reserved']
        params = ', '.join('{"%s?", "%s"}' % (yfield(f['name']), ytype_field(field_kind(f['type']))) for f in fs)
        doc = ('An event of SDL (fields as in ' + v + ')') if v in EVENTS else (v + ': a value with fields ' + ', '.join(f['name'] for f in fs) + '; a list in this order is accepted wherever one is asked')
        o.append(f'\t{{\n\t\tClass &C = m.cls("{s}", {json.dumps(doc)});\n\t\t{s}_cls = &C;\n\t\taddClass(&C);')
        for f in STRUCTS[v]['fields']: # the fields that always hold one type: a struct field takes a vector or a list too
            k = field_kind(f['type']) if f['type'] != 'UNION' else ('skip',)
            y = ('str' if (v, f['name']) in TEXTS else '') if k == ('text',) else ytype_field(k) if k[0] != 'skip' else ''
            if y in ('float', 'int', 'bool', 'str') and not f['name'].startswith('padding') and f['name'] != 'reserved':
                o.append(f'\t\tC.property("{yfield(f["name"])}", "{y}", "");')
        o.append(f'\t\tC.ctor({{{params}}}, "Every field is optional and starts at zero.", [](Args &a) -> void * {{\n\t\t\t{v} x;\n\t\t\tmemset(&x, 0, sizeof x);')
        for i, f in enumerate(fs):
            o.append(f'\t\t\tif (a.has({i})) ' + in_stmt(field_kind(f['type']), 'x.' + f['name'], f'a.v({i})', f['name'], f'"{s}"', 'a.line', 'a.col'))
        o.append(f'\t\t\t{s}_back(a.all[0], x);\n\t\t\treturn nullptr;\n\t\t}});\n\t}}')
    o.append('\tEvent_cls = &m.cls("Event", "An event from PollEvent or WaitEvent: type, timestamp, and one field named as the member of SDL_Event its type uses (key, motion, button, window, ...), holding that event\'s fields.");')
    o.append('\taddClass(Event_cls);')
    o.append('\tEvent_cls->ctor({}, "An event to fill and push.", [](Args &a) -> void * {\n\t\tsetField(a.all[0], "type", Value::Int(0));\n\t\tsetField(a.all[0], "timestamp", Value::Int(0));\n\t\treturn nullptr;\n\t});')
    o.append('\tEvent_cls->property("type", "int", "An EventType.");\n\tEvent_cls->property("timestamp", "int", "Nanoseconds since the start of SDL.");')
    members = {m: next(f['type'] for f in EVENT_UNION['fields'] if f['name'] == m) for _, m in EVENT_MAP}
    for member, st in {**members, 'user': 'SDL_UserEvent', 'common': 'SDL_CommonEvent'}.items():
        o.append(f'\tEvent_cls->property("{member}", "{short(st)}", "There for the event types that use it.");')
    o.append('}\n} // namespace ysdl')
    h.insert(3, 'extern Class *Event_cls;')
    return '\n'.join(h) + '\n', '\n'.join(o) + '\n'


EVENT_MAP = []


def build_event_map():
    groups = {'QUIT': 'quit', 'TERMINATING': 'common', 'LOW_MEMORY': 'common', 'WILL_ENTER_BACKGROUND': 'common', 'DID_ENTER_BACKGROUND': 'common',
              'WILL_ENTER_FOREGROUND': 'common', 'DID_ENTER_FOREGROUND': 'common', 'LOCALE_CHANGED': 'common', 'SYSTEM_THEME_CHANGED': 'common',
              'KEY_DOWN': 'key', 'KEY_UP': 'key', 'TEXT_EDITING': 'edit', 'TEXT_INPUT': 'text', 'KEYMAP_CHANGED': 'common', 'KEYBOARD_ADDED': 'kdevice',
              'KEYBOARD_REMOVED': 'kdevice', 'TEXT_EDITING_CANDIDATES': 'edit_candidates', 'SCREEN_KEYBOARD_SHOWN': 'common', 'SCREEN_KEYBOARD_HIDDEN': 'common',
              'MOUSE_MOTION': 'motion', 'MOUSE_BUTTON_DOWN': 'button', 'MOUSE_BUTTON_UP': 'button', 'MOUSE_WHEEL': 'wheel', 'MOUSE_ADDED': 'mdevice',
              'MOUSE_REMOVED': 'mdevice', 'JOYSTICK_AXIS_MOTION': 'jaxis', 'JOYSTICK_BALL_MOTION': 'jball', 'JOYSTICK_HAT_MOTION': 'jhat',
              'JOYSTICK_BUTTON_DOWN': 'jbutton', 'JOYSTICK_BUTTON_UP': 'jbutton', 'JOYSTICK_ADDED': 'jdevice', 'JOYSTICK_REMOVED': 'jdevice',
              'JOYSTICK_BATTERY_UPDATED': 'jbattery', 'JOYSTICK_UPDATE_COMPLETE': 'jdevice', 'GAMEPAD_AXIS_MOTION': 'gaxis', 'GAMEPAD_BUTTON_DOWN': 'gbutton',
              'GAMEPAD_BUTTON_UP': 'gbutton', 'GAMEPAD_ADDED': 'gdevice', 'GAMEPAD_REMOVED': 'gdevice', 'GAMEPAD_REMAPPED': 'gdevice',
              'GAMEPAD_TOUCHPAD_DOWN': 'gtouchpad', 'GAMEPAD_TOUCHPAD_MOTION': 'gtouchpad', 'GAMEPAD_TOUCHPAD_UP': 'gtouchpad',
              'GAMEPAD_SENSOR_UPDATE': 'gsensor', 'GAMEPAD_UPDATE_COMPLETE': 'gdevice', 'GAMEPAD_STEAM_HANDLE_UPDATED': 'gdevice',
              'FINGER_DOWN': 'tfinger', 'FINGER_UP': 'tfinger', 'FINGER_MOTION': 'tfinger', 'FINGER_CANCELED': 'tfinger', 'PINCH_BEGIN': 'pinch',
              'PINCH_UPDATE': 'pinch', 'PINCH_END': 'pinch', 'CLIPBOARD_UPDATE': 'clipboard', 'DROP_FILE': 'drop', 'DROP_TEXT': 'drop',
              'DROP_BEGIN': 'drop', 'DROP_COMPLETE': 'drop', 'DROP_POSITION': 'drop', 'AUDIO_DEVICE_ADDED': 'adevice', 'AUDIO_DEVICE_REMOVED': 'adevice',
              'AUDIO_DEVICE_FORMAT_CHANGED': 'adevice', 'SENSOR_UPDATE': 'sensor', 'PEN_PROXIMITY_IN': 'pproximity', 'PEN_PROXIMITY_OUT': 'pproximity',
              'PEN_DOWN': 'ptouch', 'PEN_UP': 'ptouch', 'PEN_BUTTON_DOWN': 'pbutton', 'PEN_BUTTON_UP': 'pbutton', 'PEN_MOTION': 'pmotion',
              'PEN_AXIS': 'paxis', 'CAMERA_DEVICE_ADDED': 'cdevice', 'CAMERA_DEVICE_REMOVED': 'cdevice', 'CAMERA_DEVICE_APPROVED': 'cdevice',
              'CAMERA_DEVICE_DENIED': 'cdevice', 'RENDER_TARGETS_RESET': 'render', 'RENDER_DEVICE_RESET': 'render', 'RENDER_DEVICE_LOST': 'render'}
    et = next(e for e in API['enums'] if e['name'] == 'SDL_EventType')
    seen = set()
    for v in et['values']:
        k = v[len('SDL_EVENT_'):]
        if v in seen:
            continue
        seen.add(v)
        if k.startswith('DISPLAY_') and k not in ('DISPLAY_FIRST', 'DISPLAY_LAST'):
            EVENT_MAP.append((v, 'display'))
        elif k.startswith('WINDOW_') and k not in ('WINDOW_FIRST', 'WINDOW_LAST'):
            EVENT_MAP.append((v, 'window'))
        elif k in groups:
            EVENT_MAP.append((v, groups[k]))
    # the same value may appear under two names (DISPLAY_FIRST): keep the first of each value is done by the C switch: names are unique here


def ytype_field(k):
    return {'float': 'float', 'int': 'int', 'bool': 'bool'}.get(k[0]) or (short(k[1]) + ' | vector | list' if k[0] == 'value' else ('str' if k[0] == 'array' and k[1] == 'char' else 'list'))


def out_expr(k, e):
    if k[0] == 'float':
        return f'Value::Float({e})'
    if k[0] == 'int':
        return f'Value::Int((long long){e})'
    if k[0] == 'bool':
        return f'Value::Bool({e})'
    if k[0] == 'value':
        return f'{short(k[1])}_out({e})'
    if k[0] == 'text':
        return f'str({e})'
    _, et, n = k
    if et == 'char':
        return f'Value::String(std::string({e}, strnlen({e}, sizeof {e})))'
    if et == 'float':
        return f'floats({e}, sizeof {e} / sizeof {e}[0])'
    return f'[&]{{ std::vector<Value> xs; for (size_t i = 0; i < sizeof {e} / sizeof {e}[0]; i++) xs.push_back(Value::Int((long long){e}[i])); return Value::List(xs); }}()'


def in_stmt(k, dst, src, field, what='what', l='l', c='c'):
    W = f'{what}, "{field}"'
    if k[0] == 'float':
        return f'{dst} = (float)num({src}, {W}, {l}, {c});'
    if k[0] == 'int':
        return f'{dst} = ({k[1]})num({src}, {W}, {l}, {c});'
    if k[0] == 'bool':
        return f'{dst} = truth({src}, {W}, {l}, {c});'
    if k[0] == 'value':
        return f'{dst} = {short(k[1])}_in({src}, {what}, {l}, {c});'
    _, et, n = k
    if et == 'char':
        return f'textInto({dst}, sizeof {dst}, {src}, {W}, {l}, {c});'
    return f'{{ const Value held = {src}; const auto &xs = listOf(held, {what}, {l}, {c}); if (xs.size() != sizeof {dst} / sizeof {dst}[0]) throw ValueError(std::string({what}) + ".{field}: wrong number of elements", {l}, {c}); for (size_t i = 0; i < xs.size(); i++) {dst}[i] = (std::remove_reference<decltype({dst}[0])>::type)num(xs[i], {W}, {l}, {c}); }}'


# ------------------------------------------------------------------------------------- GPU struct readers
def gen_gpu_structs():
    h = ['// generated by gen/generate.py: do not edit', '#pragma once', 'namespace ysdl {']
    o = ['// generated by gen/generate.py: do not edit', '#include "../src/rt.hpp"', '#include <cstring>', '', 'namespace ysdl {']
    for n in GPU_STRUCTS:
        h.append(f'{n} {short(n)}_from(const Value &v, Keep &keep, const char *what, int l, int c);')
    for n in GPU_STRUCTS:
        st = STRUCTS[n]
        names = {f['name'] for f in st['fields']}
        o.append(f'{n} {short(n)}_from(const Value &v, Keep &keep, const char *what, int l, int c) {{')
        o.append(f'\t{n} x;\n\tmemset(&x, 0, sizeof x);\n\t(void)keep;\n\tValue f;')
        counts = {GPU_ARRAYS[k] for k in names if k in GPU_ARRAYS}
        for fd in st['fields']:
            t, fn = fd['type'], fd['name']
            tt = t.replace('const ', '').strip()
            if fn.startswith('padding') or fn in counts or fn == 'code_size':
                continue
            get = f'f = field(v, "{fn}", what, l, c);'
            if fn in GPU_ARRAYS:
                cnt = GPU_ARRAYS[fn]
                if tt.endswith('* const *') or tt.endswith('**') or tt.endswith('* *'):
                    base = tt.split('*')[0].strip()
                    k = HANDLES[base]
                    o.append(f'\t{get}\n\tif (f.type != ValueType::NONE) {{\n\t\tauto vec = std::make_shared<std::vector<{base} *>>();\n\t\tfor (const auto &e : listOf(f, "{fn}", l, c)) vec->push_back(({base} *)ptrOf(e, {k}, l, c));\n\t\tx.{fn} = keep.add(vec)->data();\n\t\tx.{cnt} = (decltype(x.{cnt}))vec->size();\n\t}}')
                else:
                    base = tt[:-2].strip()
                    o.append(f'\t{get}\n\tif (f.type != ValueType::NONE) {{\n\t\tauto vec = std::make_shared<std::vector<{base}>>();\n\t\tfor (const auto &e : listOf(f, "{fn}", l, c)) vec->push_back({short(base)}_from(e, keep, "{fn}", l, c));\n\t\tx.{fn} = keep.add(vec)->data();\n\t\tx.{cnt} = (decltype(x.{cnt}))vec->size();\n\t}}')
            elif fn == 'code':
                o.append(f'\t{get}\n\tif (f.type != ValueType::NONE) {{\n\t\tauto b = keep.add(std::make_shared<std::string>(bytesArg(f, "code", l, c)));\n\t\tx.code = (const Uint8 *)b->data();\n\t\tx.code_size = b->size();\n\t}}')
            elif tt == 'char *':
                o.append(f'\t{get}\n\t{{\n\t\tauto t = keep.add(std::make_shared<std::string>(f.type == ValueType::STRING ? f.asString() : std::string("main")));\n\t\tx.{fn} = t->c_str();\n\t}}')
            elif tt.endswith(' *') and tt[:-2] in HANDLES:
                o.append(f'\t{get}\n\tx.{fn} = ({tt})ptrOrNull(f, {HANDLES[tt[:-2]]}, l, c);')
            elif tt == 'SDL_PropertiesID':
                o.append(f'\t{get}\n\tif (f.type != ValueType::NONE) x.{fn} = idOf(f, K_Properties, l, c);')
            elif tt in ('float', 'double'):
                o.append(f'\t{get}\n\tif (f.type != ValueType::NONE) x.{fn} = (float)num(f, what, "{fn}", l, c);')
            elif tt == 'bool':
                o.append(f'\t{get}\n\tif (f.type != ValueType::NONE) x.{fn} = truth(f, what, "{fn}", l, c);')
            elif tt in GPU_STRUCTS:
                o.append(f'\t{get}\n\tif (f.type != ValueType::NONE) x.{fn} = {short(tt)}_from(f, keep, "{fn}", l, c);')
            elif tt in VALUES:
                o.append(f'\t{get}\n\tif (f.type != ValueType::NONE) x.{fn} = {short(tt)}_in(f, "{fn}", l, c);')
            elif tt in FLAG_TYPES:
                o.append(f'\t{get}\n\tif (f.type != ValueType::NONE) x.{fn} = ({tt})flagsOf(f, what, l, c);')
            elif is_int(tt):
                o.append(f'\t{get}\n\tif (f.type != ValueType::NONE) x.{fn} = ({tt})num(f, what, "{fn}", l, c);')
            else:
                raise SystemExit(f'GPU field {n}.{fn}: {t}')
        o.append('\treturn x;\n}')
    o.append('void registerGpuStructs(Module &m) {')
    for n in GPU_STRUCTS:
        fs = [f['name'] for f in STRUCTS[n]['fields'] if not f['name'].startswith('padding') and f['name'] != 'code_size' and f['name'] not in {GPU_ARRAYS[k] for k in GPU_ARRAYS}]
        params = ', '.join('{"%s?", "any"}' % f for f in fs)
        o.append(f'\t{{\n\t\tClass &C = m.cls("{short(n)}", {json.dumps(n + ": fields " + ", ".join(fs) + ". A dict with these keys works wherever one is asked; arrays are lists, shader code is bytes.")});')
        o.append(f'\t\tC.ctor({{{params}}}, "Every field is optional.", [](Args &a) -> void * {{')
        o.append(f'\t\t\tstatic const char *names[] = {{{", ".join(json.dumps(f) for f in fs)}}};')
        o.append(f'\t\t\tfor (size_t i = 0; i < {len(fs)}; i++) setField(a.all[0], names[i], a.has(i) ? a.v(i) : Value::None());')
        o.append('\t\t\treturn nullptr;\n\t\t});\n\t}')
    o.append('}\n} // namespace ysdl')
    h.append('} // namespace ysdl')
    return '\n'.join(h) + '\n', '\n'.join(o) + '\n'


# --------------------------------------------------------------------------------------------- constants
# families of #define constants that become one y-- enum (longest prefix first), and string constants on a class
DEFINE_ENUMS = [('SDL_GPU_TEXTUREUSAGE_', 'GPUTextureUsage'), ('SDL_GPU_BUFFERUSAGE_', 'GPUBufferUsage'), ('SDL_GPU_SHADERFORMAT_', 'GPUShaderFormat'),
                ('SDL_GPU_COLORCOMPONENT_', 'GPUColorComponent'), ('SDL_AUDIO_DEVICE_DEFAULT_', 'AudioDeviceDefault'), ('SDL_WINDOWPOS_', 'WindowPos'),
                ('SDL_WINDOW_SURFACE_VSYNC_', 'SurfaceVsync'), ('SDL_RENDERER_VSYNC_', 'RendererVsync'), ('SDL_WINDOW_', 'WindowFlags'),
                ('SDLK_', 'Keycode'), ('SDL_KMOD_', 'Keymod'), ('SDL_INIT_', 'InitFlags'), ('SDL_BUTTON_', 'MouseButton'), ('SDL_HAT_', 'Hat'),
                ('SDL_BLENDMODE_', 'BlendMode'), ('SDL_MESSAGEBOX_', 'MessageBoxFlags'), ('SDL_TRAYENTRY_', 'TrayEntryFlags'),
                ('SDL_SURFACE_', 'SurfaceFlags'), ('SDL_HAPTIC_', 'HapticType'), ('SDL_PEN_INPUT_', 'PenInput'), ('SDL_GLOB_', 'GlobFlags')]
STRING_CLASSES = [('SDL_HINT_', 'Hint'), ('SDL_PROP_', 'Prop')]
INT_VALUE = [r'^\(?\s*(0x[0-9A-Fa-f]+|\d+)u?L{0,2}[uU]?\s*\)?$', r'^\(?SDL_UINT64_C\(0x[0-9A-Fa-f]+\)\)?$', r'^\(?\s*1u?\s*<<\s*\d+\s*\)?$',
             r'^\(\s*\(\s*\w+\s*\)\s*(0x[0-9A-Fa-f]+|\d+)u?\s*\)$', r'^\(?\s*(SDL_\w+|SDLK_\w+|\'.\')(\s*\|\s*(SDL_\w+|SDLK_\w+))*\s*\)?$',
             r'^\(?0x[0-9A-Fa-f]+u?\s*\|\s*SDLK_\w+\)?$']


def member(n, prefix):
    m = n[len(prefix):] if prefix and n.startswith(prefix) else n
    return 'N' + m if m and m[0].isdigit() else m


def enum_prefix(names):
    p = names[0]
    for n in names[1:]:
        while not n.startswith(p):
            p = p[:-1]
    return p[:p.rfind('_') + 1] if '_' in p else ''


def gen_constants():
    o = ['// generated by gen/generate.py: do not edit', '#include "../src/rt.hpp"', '', 'namespace ysdl {', 'void registerConstants(Module &m) {',
         '\tClass &Prop = m.cls("Prop", "Names of SDL properties (Prop.WINDOW_CREATE_TITLE_STRING, ...), for Properties and the *_with_properties functions.");',
         '\taddClass(&Prop);']
    for e in API['enums']:
        if e['header'] in SKIP_HEADERS:
            continue
        vals = [v for v in e['values'] if not v.endswith('_ENUM_PADDING')]
        if not vals:
            continue
        pre = enum_prefix(vals) if len(vals) > 1 else vals[0][:vals[0].rfind('_') + 1]
        if pre in ('SDL_', ''):
            pre = 'SDL_'
        ms = ', '.join('{"%s", (long long)%s}' % (member(v, pre), v) for v in vals)
        o.append(f'\tm.enumeration("{short(e["name"])}", "{short(e["name"])}", {{{ms}}});')
    groups = {name: [] for _, name in DEFINE_ENUMS}
    strings = {name: [] for _, name in STRING_CLASSES}
    for d in API['defines']:
        n, val = d['name'], d['value']
        if d['header'] in SKIP_HEADERS or '(' in n or n.startswith('SDL_ANDROID_') or n.endswith('_H_'):
            continue
        sp = next((cls for pre, cls in STRING_CLASSES if n.startswith(pre)), None)
        if sp and re.match(r'^"[^"]*"$', val):
            strings[sp].append((member(n, next(pre for pre, c in STRING_CLASSES if c == sp)), n))
            continue
        if not any(re.match(rx, val) for rx in INT_VALUE):
            if re.match(r'^\(?\s*[\d.]+f?\s*\)?$', val) and not n.startswith(('SDL_FUNCTION', 'SDL_PRI', 'SDL_SCN')):
                o.append(f'\tm.value("{short(n)}", Value::Float((double)({n})), "float", "{short(d["header"])}");')
            continue
        if n.startswith(('SDL_FUNCTION', 'SDL_PRI', 'SDL_SCN', 'SDL_PLATFORM', 'SDL_DECLSPEC', 'SDLCALL', 'SDL_DEPRECATED')):
            continue
        g = next((cls for pre, cls in DEFINE_ENUMS if n.startswith(pre)), None)
        if g:
            pre = next(pre for pre, c in DEFINE_ENUMS if c == g)
            groups[g].append((member(n, pre), n))
        else:
            o.append(f'\tm.value("{short(n)}", Value::Int((long long)({n})), "int", "{short(d["header"])}");')
    for g, ms in groups.items():
        if ms:
            o.append(f'\tm.enumeration("{g}", "{g}", {{{", ".join(chr(123) + json.dumps(a) + ", (long long)(" + c + ")" + chr(125) for a, c in ms)}}});')
    for cls, ms in strings.items():
        o.append(f'\t{{\n\t\tClass *C = classNamed("{cls}");')
        for a, c in ms:
            o.append(f'\t\tC->constant("{a}", Value::String({c}), "str", {json.dumps(c)});')
        o.append('\t}')
    o.append('}\n} // namespace ysdl')
    return '\n'.join(o) + '\n'


# --------------------------------------------------------------------------------------------- functions
class Unhandled(Exception):
    pass


# typedefs of OR-able flags -> the y-- enum of their members. A last parameter of one of these becomes '*name'
# (any number of members); every flag parameter and struct field also takes one int or a list of members
FLAG_TYPES = {'SDL_WindowFlags': 'WindowFlags', 'SDL_InitFlags': 'InitFlags', 'SDL_GPUShaderFormat': 'GPUShaderFormat', 'SDL_GlobFlags': 'GlobFlags',
              'SDL_MessageBoxFlags': 'MessageBoxFlags', 'SDL_TrayEntryFlags': 'TrayEntryFlags', 'SDL_Keymod': 'Keymod',
              'SDL_GPUTextureUsageFlags': 'GPUTextureUsage', 'SDL_GPUBufferUsageFlags': 'GPUBufferUsage', 'SDL_SurfaceFlags': 'SurfaceFlags',
              'SDL_GPUColorComponentFlags': 'GPUColorComponent', 'SDL_MessageBoxButtonFlags': 'MessageBoxFlags'}


SUBSYSTEM = {'SDL_video': 'SDL_INIT_VIDEO', 'SDL_render': 'SDL_INIT_VIDEO', 'SDL_keyboard': 'SDL_INIT_VIDEO', 'SDL_mouse': 'SDL_INIT_VIDEO',
             'SDL_touch': 'SDL_INIT_VIDEO', 'SDL_pen': 'SDL_INIT_VIDEO', 'SDL_clipboard': 'SDL_INIT_VIDEO', 'SDL_dialog': 'SDL_INIT_VIDEO',
             'SDL_tray': 'SDL_INIT_VIDEO', 'SDL_gpu': 'SDL_INIT_VIDEO', 'SDL_events': 'SDL_INIT_EVENTS', 'SDL_audio': 'SDL_INIT_AUDIO', 'SDL_joystick': 'SDL_INIT_JOYSTICK',
             'SDL_gamepad': 'SDL_INIT_GAMEPAD', 'SDL_haptic': 'SDL_INIT_HAPTIC', 'SDL_sensor': 'SDL_INIT_SENSOR', 'SDL_camera': 'SDL_INIT_CAMERA'}
OWN_PREFIX = ('Create', 'Open', 'Load', 'IOFrom', 'AsyncIOFrom', 'Duplicate', 'Scale', 'Rotate', 'Convert', 'RenderReadPixels', 'GL_CreateContext', 'hid_open')
BORROW_ALWAYS = {'SDL_CreateSurfacePalette', 'SDL_CreateTrayMenu', 'SDL_CreateTraySubmenu', 'SDL_InsertTrayEntryAt'}
SCALAR_PTR = {'int *', 'float *', 'bool *', 'Uint8 *', 'Uint16 *', 'Uint32 *', 'Uint64 *', 'Sint8 *', 'Sint16 *', 'Sint32 *', 'Sint64 *',
              'size_t *', 'double *'}


def scalar_ptr(t):
    t = t.strip()
    if t in SCALAR_PTR:
        return t[:-2]
    if t.endswith(' *') and not t.startswith('const ') and (t[:-2] in ENUMS or (t[:-2] in TYPEDEFS and is_int(t[:-2]))):
        return t[:-2]
    return None


def fails_on(f, what):
    r = f['doc']['returns'].lower()
    return what in r


def bind(f):
    name = f['name']
    disp = objects.display(f)
    params = f['params']
    ps, pre, call, post = [], [], [], []
    loc = 'a.line, a.col'
    rt = f['returnType']
    count_param = None
    if rt.endswith('*') and rt not in ('const char *', 'char *') and not any(rt.replace('const ', '').strip() == h + ' *' for h in HANDLES):
        for i, p in enumerate(params):
            if p['type'] == 'int *' and p['name'] in ('count', 'num_devices', 'num_formats', 'num_modes', 'num_items', 'num_keys', 'num_touches', 'num_fingers', 'num_gamepads', 'num_joysticks', 'num_sensors', 'num_haptics', 'numkeys', 'num_displays', 'num_locales', 'num_entries'):
                count_param = i
    first_handle = None
    i = ai = 0
    while i < len(params):
        p = params[i]
        t, pn = p['type'].strip(), p['name']
        tt = t.replace('const ', '').strip()
        nxt = params[i + 1] if i + 1 < len(params) else None
        if i == count_param:
            pre.append(f'int n{i} = 0;')
            call.append(f'&n{i}')
            i += 1
            continue
        harr = re.match(r'^(\w+) \* const \*$', t)
        if harr and harr.group(1) in HANDLES and nxt and is_int(nxt['type']):
            k = HANDLES[harr.group(1)]
            ps.append((pn, f'list[{KIND_NAME[k]}]'))
            pre.append(f'std::vector<{harr.group(1)} *> p{i}; for (const auto &e : listOf(a.v({ai}), "{pn}", {loc})) p{i}.push_back(({harr.group(1)} *)ptrOf(e, {k}, {loc}));')
            call += [f'p{i}.data()', f'({nxt["type"]})p{i}.size()']
            i += 2
            ai += 1
            continue
        garr = re.match(r'^const (SDL_GPU\w+) \*$', t)
        if garr and garr.group(1) in GPU_STRUCTS:
            g = garr.group(1)
            if nxt and is_int(nxt['type']) and re.search(r'(count|num_\w+)$', nxt['name']):
                ps.append((pn, f'list'))
                pre.append(f'std::vector<{g}> p{i}; for (const auto &e : listOf(a.v({ai}), "{pn}", {loc})) p{i}.push_back({short(g)}_from(e, keep, "{pn}", {loc}));')
                call += [f'p{i}.data()', f'({nxt["type"]})p{i}.size()']
                i += 2
            else:
                ps.append((pn, f'dict | {short(g)} | None'))
                pre.append(f'{g} p{i}; if (a.has({ai})) p{i} = {short(g)}_from(a.v({ai}), keep, "{pn}", {loc});')
                call.append(f'(a.has({ai}) ? &p{i} : nullptr)')
                i += 1
            ai += 1
            continue
        arr = re.match(r'^const (\w[\w ]*?) \*$', t)
        if arr and nxt and is_int(nxt['type']) and re.search(r'(count|num_\w+|len|size|length)$', nxt['name'], re.I):
            et = arr.group(1)
            nt = nxt['type']
            if et in VALUES:
                ps.append((pn, f'list[{short(et)}] | list | None'))
                pre.append(f'std::vector<{et}> p{i}; if (a.has({ai})) for (const auto &e : listOf(a.v({ai}), "{pn}", {loc})) p{i}.push_back({short(et)}_in(e, "{pn}", {loc}));')
            elif et in ('void', 'Uint8', 'unsigned char'):
                ps.append((pn, 'list | str | None'))
                pre.append(f'std::string p{i} = a.has({ai}) ? bytesArg(a.v({ai}), "{pn}", {loc}) : std::string();')
            elif et == 'float':
                ps.append((pn, 'list[float] | None'))
                pre.append(f'std::vector<float> p{i}; if (a.has({ai})) p{i} = floatsOf(a.v({ai}), "{pn}", {loc});')
            elif et == 'int' or is_int(et):
                ps.append((pn, 'list[int] | None'))
                pre.append(f'std::vector<{et}> p{i}; if (a.has({ai})) for (int x : intsOf(a.v({ai}), "{pn}", {loc})) p{i}.push_back(({et})x);')
            else:
                raise Unhandled(t)
            call += [f'(p{i}.empty() ? nullptr : ({t})p{i}.data())', f'({nt})p{i}.size()']
            i += 2
            ai += 1
            continue
        if t == 'const char *':
            ps.append((pn, 'str | None'))
            pre.append(f'std::string s{i} = a.has({ai}) ? a.s({ai}) : std::string();')
            call.append(f'(a.has({ai}) ? s{i}.c_str() : nullptr)')
        elif tt in ('float', 'double'):
            ps.append((pn, 'float'))
            call.append(f'({tt})a.f({ai})')
        elif tt == 'bool':
            ps.append((pn, 'bool'))
            call.append(f'a.b({ai})')
            if pn in ('closeio', 'closedst', 'closesrc'):
                post.append(f'if (a.b({ai})) for (size_t k = 0; k < a.size(); k++) if (isA(a.v(k), kindClass[K_IOStream])) released(a.v(k), K_IOStream, {loc});')
        elif tt in FLAG_TYPES:
            en = FLAG_TYPES[tt]
            if i == len(params) - 1:
                ps.append(('*' + pn, f'{en} | list | int'))
                call.append(f'({tt})a.flags({ai}, "{pn}")')
            else:
                ps.append((pn, f'{en} | list | int'))
                call.append(f'({tt})flagsOf(a.v({ai}), "{pn}", {loc})')
        elif tt in IDS:
            k = IDS[tt]
            ps.append((pn, f'{KIND_NAME[k]} | int'))
            call.append(f'({tt})idOf(a.v({ai}), {k}, {loc})')
        elif is_int(tt):
            ps.append((pn, 'int'))
            call.append(f'({tt})a.i({ai})')
        elif tt.endswith(' *') and tt[:-2] in HANDLES:
            k = HANDLES[tt[:-2]]
            ps.append((pn, f'{KIND_NAME[k]} | None'))
            pre.append(f'auto *p{i} = ({tt})ptrOrNull(a.v({ai}), {k}, {loc});')
            call.append(f'p{i}')
            if first_handle is None:
                first_handle = (ai, k)
            if k == 'K_Surface':
                post.append(f'if (a.has({ai})) refreshSurface(a.v({ai}));')
        elif tt == 'SDL_GLContext':
            ps.append((pn, 'GLContext | None'))
            call.append(f'(SDL_GLContext)ptrOrNull(a.v({ai}), K_GLContext, {loc})')
        elif tt in VALUES:
            ps.append((pn, f'{short(tt)} | vector | list'))
            pre.append(f'{tt} p{i} = {short(tt)}_in(a.v({ai}), "{pn}", {loc});')
            call.append(f'p{i}')
        elif t.startswith('const ') and tt.endswith(' *') and tt[:-2] in VALUES:
            vt = tt[:-2]
            ps.append((pn, f'{short(vt)} | vector | list | None'))
            pre.append(f'{vt} p{i}; if (a.has({ai})) p{i} = {short(vt)}_in(a.v({ai}), "{pn}", {loc});')
            call.append(f'(a.has({ai}) ? &p{i} : nullptr)')
        elif tt.endswith(' *') and tt[:-2] in VALUES:
            vt = tt[:-2]
            ps.append((pn + '?', 'any'))
            pre.append(f'{vt} p{i}; memset(&p{i}, 0, sizeof p{i}); if (a.has({ai}) && isA(deref(a.v({ai})), {short(vt)}_cls)) p{i} = {short(vt)}_in(deref(a.v({ai})), "{pn}", {loc});')
            call.append(f'&p{i}')
            post.append(f'if ({ai} < a.size()) {{ if (a.v({ai}).type == ValueType::REFERENCE) writeBack(a.v({ai}), {short(vt)}_out(p{i})); else if (isA(a.v({ai}), {short(vt)}_cls)) {short(vt)}_back(a.v({ai}), p{i}); }}')
        elif scalar_ptr(t):
            st = scalar_ptr(t)
            ps.append((pn + '?', 'any'))
            if st == 'bool':
                pre.append(f'bool p{i} = a.has({ai}) && truth(deref(a.v({ai})), "{pn}", "", {loc});')
                post.append(f'if ({ai} < a.size()) writeBack(a.v({ai}), Value::Bool(p{i}));')
            elif st in ('float', 'double'):
                pre.append(f'{st} p{i} = a.has({ai}) ? ({st})num(deref(a.v({ai})), "{pn}", "", {loc}) : 0;')
                post.append(f'if ({ai} < a.size()) writeBack(a.v({ai}), Value::Float(p{i}));')
            else:
                pre.append(f'{st} p{i} = a.has({ai}) ? ({st})num(deref(a.v({ai})), "{pn}", "", {loc}) : ({st})0;')
                post.append(f'if ({ai} < a.size()) writeBack(a.v({ai}), Value::Int((long long)p{i}));')
            call.append(f'&p{i}')
        else:
            raise Unhandled(t)
        i += 1
        ai += 1
    # optional parameters must come last: a required one after an optional one makes the earlier ones required
    seen_req = False
    for k in range(len(ps) - 1, -1, -1):
        n, ty = ps[k]
        if n.endswith('?'):
            if seen_req:
                ps[k] = (n[:-1], ty)
        else:
            seen_req = True
    c = f'::{name}({", ".join(call)})'
    rtt = rt.replace('const ', '').strip()
    r = f['doc']['returns'].lower()
    body = []
    if rt == 'void':
        ret = 'None'
        body = [c + ';', *post, 'return Value::None();']
    elif rt == 'bool':
        if 'on success or false' in r or 'true on success' in r:
            ret = 'None'
            body = [f'if (!{c}) fail("{disp}", {loc});', *post, 'return Value::None();']
        else:
            ret = 'bool'
            body = [f'bool r = {c};', *post, 'return Value::Bool(r);']
    elif count_param is not None:
        et = rtt[:-2].strip() if rtt.endswith('*') else rtt
        n = f'n{count_param}'
        ret = 'list'
        body = [f'auto *r = {c};', f'if (!r) fail("{disp}", {loc});', 'std::vector<Value> out;']
        if rtt.endswith('**') or et.endswith('*'):
            inner = et.rstrip('*').strip()
            if inner == 'char':
                body.append(f'for (int k = 0; k < {n}; k++) out.push_back(str(r[k]));')
            elif inner in VALUES:
                body.append(f'for (int k = 0; k < {n}; k++) out.push_back({short(inner)}_out(*r[k]));')
            else:
                raise Unhandled('return ' + rt)
        elif is_int(et):
            body.append(f'for (int k = 0; k < {n}; k++) out.push_back(Value::Int((long long)r[k]));')
        elif et in VALUES:
            body.append(f'for (int k = 0; k < {n}; k++) out.push_back({short(et)}_out(r[k]));')
        else:
            raise Unhandled('return ' + rt)
        body += ['SDL_free((void *)r);', *post, 'return Value::List(out);']
    elif rtt in ('float', 'double'):
        ret = 'float'
        body = [f'double r = {c};', *post, 'return Value::Float(r);']
    elif rtt in IDS:
        k = IDS[rtt]
        ret = f'{KIND_NAME[k]} | None'
        mk = 'own' if short(name).startswith(OWN_PREFIX) else 'borrow'
        parent = f', handleOf(a.v({first_handle[0]}), {first_handle[1]}, {loc})' if (mk == 'borrow' and first_handle) else ''
        body = [f'auto r = {c};', f'if (!r) {{ {"fail(" + chr(34) + disp + chr(34) + ", " + loc + ");" if "on failure" in r or "error" in r else "return Value::None();"} }}', *post,
                f'return {mk}({k}, (void *)(uintptr_t)r{parent});']
    elif is_int(rtt):
        ret = 'int'
        body = [f'long long r = (long long){c};']
        if 'on failure' in r and ('-1' in r or 'negative' in r):
            body.append(f'if (r < 0) fail("{disp}", {loc});')
        body += [*post, 'return Value::Int(r);']
    elif rt in ('const char *', 'char *'):
        ret = 'str | None'
        body = [f'{rt}r = {c};'.replace('char *r', 'char *r '), ]
        if 'null on failure' in r or 'null if an error' in r or 'null on error' in r:
            body.append(f'if (!r) fail("{disp}", {loc});')
        body.append('Value out = str(r);')
        if rt == 'char *' or 'sdl_free' in r:
            body.append('SDL_free((void *)r);')
        body += [*post, 'return out;']
    elif rtt.endswith(' *') and rtt[:-2] in HANDLES:
        k = HANDLES[rtt[:-2]]
        ret = f'{KIND_NAME[k]} | None'
        own = short(name).startswith(OWN_PREFIX) and name not in BORROW_ALWAYS
        must = 'null on failure' in r or 'null if there was an error' in r or 'null if an error' in r or 'null on error' in r
        body = [f'auto *r = {c};', f'if (!r) {{ {"fail(" + chr(34) + disp + chr(34) + ", " + loc + ");" if must else "return Value::None();"} }}', *post]
        dep = ''
        if first_handle and first_handle[1] != k:
            dep = f'handleOf(a.v({first_handle[0]}), {first_handle[1]}, {loc})'
        elif first_handle and name in BORROW_ALWAYS:
            dep = f'handleOf(a.v({first_handle[0]}), {first_handle[1]}, {loc})'
        if own and k.startswith('K_GPU') and k != 'K_GPUDevice' and first_handle and first_handle[1] == 'K_GPUDevice':
            body.append(f'return own({k}, r, {{handleOf(a.v({first_handle[0]}), K_GPUDevice, {loc})}}, handleOf(a.v({first_handle[0]}), K_GPUDevice, {loc})->p);')
        elif own:
            body.append(f'return own({k}, r{", {" + dep + "}" if dep else ""});')
        else:
            body.append(f'return borrow({k}, r{", " + dep if dep else ""});')
    elif rtt == 'SDL_GLContext':
        ret = 'GLContext | None'
        own = name == 'SDL_GL_CreateContext'
        dep = f', {{handleOf(a.v({first_handle[0]}), {first_handle[1]}, {loc})}}' if (own and first_handle) else ''
        body = [f'auto r = {c};', f'if (!r) {{ {"fail(" + chr(34) + disp + chr(34) + ", " + loc + ");" if own else "return Value::None();"} }}', *post,
                f'return {"own" if own else "borrow"}(K_GLContext, (void *)r{dep});']
    elif rtt in VALUES:
        ret = short(rtt)
        body = [f'{rtt} r = {c};', *post, f'return {short(rtt)}_out(r);']
    elif rt.startswith('const ') and rtt.endswith(' *') and rtt[:-2] in VALUES:
        vt = rtt[:-2]
        ret = f'{short(vt)} | None'
        body = [f'auto *r = {c};', f'if (!r) {{ {"fail(" + chr(34) + disp + chr(34) + ", " + loc + ");" if "on failure" in r else "return Value::None();"} }}', *post, f'return {short(vt)}_out(*r);']
    else:
        raise Unhandled('return ' + rt)
    if name in ENDS:
        ix, kk = ENDS[name]
        body.insert(len(body) - 1, f'released(a.v({ix}), {kk}, {loc});')
    head = ['Keep keep;'] if 'keep' in ' '.join(pre) else []
    if f['header'] in SUBSYSTEM:
        head.append(f'ensure({SUBSYSTEM[f["header"]]}, "{disp}", {loc});')
    return ps, ret, head + pre + body


def doc_of(f):
    d = f['doc']['brief']
    for k, v in f['doc']['params'].items():
        d += f' {k}: {v}'
    if f['doc']['returns']:
        d += ' Returns ' + f['doc']['returns']
    return d


def gen_functions():
    entries, cover = [], []
    for f in API['functions']:
        n, h = f['name'], f['header']
        if h in SKIP_HEADERS:
            cover.append(f'{h}\t{n}\tleft out: {SKIP_HEADERS[h]}')
            continue
        if n in SKIP:
            cover.append(f'{h}\t{n}\tleft out: {SKIP[n]}')
            continue
        if n in SPECIAL:
            cover.append(f'{h}\t{n}\thand-written (src/special.cpp)')
            continue
        try:
            ps, ret, lines = bind(f)
        except Unhandled as e:
            cover.append(f'{h}\t{n}\tUNHANDLED {e}')
            continue
        cover.append(f'{h}\t{n}\tgenerated')
        pj = ', '.join('{"%s", "%s"}' % p for p in ps)
        body = '\n'.join('\t\t' + l for l in lines)
        entries.append(f'\tbindAs(m, "{n}", {{{pj}}}, "{ret}", {json.dumps(doc_of(f))}, []([[maybe_unused]] Args &a) -> Value {{\n{body}\n\t}});')
    files = []
    per = (len(entries) + 3) // 4
    for k in range(4):
        files.append('\n'.join(['// generated by gen/generate.py: do not edit', '#include "../src/rt.hpp"', '#include <cstring>', '',
                                'namespace ysdl {', f'void registerGenerated{k}(Module &m) {{', *entries[k * per:(k + 1) * per], '}', '} // namespace ysdl']) + '\n')
    return files, cover


KEYWORDS = set('let define function return if elif else for while do then break continue skip delete true false and or not xor nand nor nxor cached lambda omit is in const try catch throw finally assert switch case default import from class inherits public private protected'.split())
FIELDS = {'Surface': 'w h pitch format flags', 'Texture': 'w h format', 'Display': 'id'}


def gen_map():
    rows = []
    done = set()
    funcs = [f for f in API['functions'] if f['header'] not in SKIP_HEADERS and f['name'] not in SKIP]
    # functions that exist only here (not in SDL): placed by their override
    for n, t in objects.OVERRIDES.items():
        if t and not any(f['name'] == n for f in API['functions']):
            funcs.append({'name': n, 'params': [], 'returnType': 'void', 'header': ''})
    for f in funcs:
        n = f['name']
        if n in done:
            continue
        done.add(n)
        t = objects.target(f)
        if t is None:
            continue
        kind, owner, meth, selfi = t[0], t[1] or '', t[2] or '', t[3]
        if meth in KEYWORDS:
            raise SystemExit(f'{n}: y-- name {meth} is a keyword; rename it in gen/objects.py')
        if kind in ('method', 'static') and meth in FIELDS.get(owner, '').split():
            raise SystemExit(f'{n}: {owner}.{meth} would hide the field of the same name; rename it in gen/objects.py')
        wrap = 1 if f['returnType'].replace('const ', '').strip() in ('SDL_DisplayID', 'SDL_DisplayID *') else 0
        rows.append(f'\t\t{{"{n}", {{"{kind}", "{owner}", "{meth}", {selfi}, {wrap}}}}},')
    return '\n'.join(['// generated by gen/generate.py: where each SDL function lives in the y-- API (gen/objects.py)', '#include "../src/rt.hpp"',
                      '', 'namespace ysdl {', 'const std::unordered_map<std::string, MapEntry> &apiMap() {',
                      '\tstatic const std::unordered_map<std::string, MapEntry> m = {', *rows, '\t};', '\treturn m;', '}', '} // namespace ysdl']) + '\n'


def main():
    os.makedirs(OUT, exist_ok=True)
    build_event_map()
    h, c = gen_structs()
    open(os.path.join(OUT, 'structs.hpp'), 'w').write(h)
    open(os.path.join(OUT, 'structs.cpp'), 'w').write(c)
    open(os.path.join(OUT, 'constants.cpp'), 'w').write(gen_constants())
    open(os.path.join(OUT, 'map.cpp'), 'w').write(gen_map())
    gh, gc = gen_gpu_structs()
    open(os.path.join(OUT, 'gpu_structs.hpp'), 'w').write(gh)
    open(os.path.join(OUT, 'gpu_structs.cpp'), 'w').write(gc)
    files, cover = gen_functions()
    for k, s in enumerate(files):
        open(os.path.join(OUT, f'functions_{k}.cpp'), 'w').write(s)
    cnt = lambda w: sum(1 for x in cover if w in x)
    head = f'# {len(cover)} functions: {cnt(chr(9) + "generated")} generated, {cnt("hand-written")} hand-written, {cnt("left out")} left out on purpose, {cnt("UNHANDLED")} not bound\n'
    open(os.path.join(OUT, 'coverage.txt'), 'w').write(head + '\n'.join(cover) + '\n')
    print(head.strip())
    import collections
    bad = collections.Counter(x.split('UNHANDLED ')[1] for x in cover if 'UNHANDLED' in x)
    print(bad.most_common())


if __name__ == '__main__':
    main()
