// Handles: SDL's opaque pointers and releasable ids as y-- objects.
#include "rt.hpp"
#include <unordered_map>

namespace ysdl {
Class *kindClass[K_COUNT];
const char *kindName[K_COUNT] = {"Window", "Renderer", "Texture", "Surface", "IOStream", "Gamepad", "Joystick", "Haptic", "Sensor", "Camera",
                                 "AudioStream", "Cursor", "Palette", "Storage", "Process", "Tray", "TrayMenu", "TrayEntry", "HidDevice", "AsyncIO",
                                 "AsyncIOQueue", "AudioDevice", "Properties", "Timer", "GLContext",
                                 "GPUDevice", "GPUBuffer", "GPUTransferBuffer", "GPUTexture", "GPUSampler", "GPUShader", "GPUComputePipeline", "GPUGraphicsPipeline",
                                 "GPUFence", "GPUCommandBuffer", "GPURenderPass", "GPUComputePass", "GPUCopyPass", "GPURenderState"};
static const char *kindDoc[K_COUNT] = {
	"A window (SDL_CreateWindow). Destroyed when the last reference and every renderer of it are gone.",
	"A 2D rendering context for a window or surface. Keeps its window alive; its textures keep it alive.",
	"A texture of a renderer. Fields w, h, format.",
	"Pixels in memory. Fields w, h, pitch, format, flags; read and write the pixels with ReadSurfacePixel, WriteSurfacePixel or GetSurfaceBytes.",
	"A stream of bytes: a file, memory, or a process pipe.",
	"An opened gamepad.",
	"An opened joystick.",
	"An opened haptic (force feedback) device.",
	"An opened sensor.",
	"An opened camera.",
	"An audio stream: put samples in, get converted samples out; bound to a device it plays or records.",
	"A mouse cursor.",
	"A color palette.",
	"A storage container (title or user data).",
	"A child process.",
	"A system tray icon. Its menus and entries keep it alive.",
	"A menu of a tray icon or of a submenu entry.",
	"An entry of a tray menu.",
	"An opened HID device.",
	"A file opened for asynchronous reads and writes.",
	"A queue that collects the results of asynchronous I/O.",
	"An opened audio device (SDL_OpenAudioDevice). Closed when the last reference and every stream bound to it are gone.",
	"A group of properties created with CreateProperties (destroyed with the object), or one SDL owns (a window's).",
	"A timer (AddTimer); removed when the object goes.",
	"An OpenGL context of a window.",
	"A GPU device (CreateGPUDevice). Its resources keep it alive; windows it claimed are released from it when it goes.",
	"A GPU buffer (vertices, indices, storage, indirect commands).",
	"A buffer to move data between the CPU and the GPU: WriteGPUTransferBuffer, ReadGPUTransferBuffer.",
	"A GPU texture. A swapchain texture belongs to its window and is never released by the program.",
	"A GPU sampler.",
	"A GPU shader.",
	"A GPU compute pipeline.",
	"A GPU graphics pipeline.",
	"A fence to wait for submitted GPU work.",
	"A GPU command buffer: valid until SubmitGPUCommandBuffer or CancelGPUCommandBuffer.",
	"A GPU render pass: valid until EndGPURenderPass.",
	"A GPU compute pass: valid until EndGPUComputePass.",
	"A GPU copy pass: valid until EndGPUCopyPass.",
	"A custom GPU render state for a 2D renderer.",
};

void releaseClaims(SDL_GPUDevice *dev); // gpu.cpp
static void destroyKind(int kind, void *p, void *owner) {
	auto *dev = (SDL_GPUDevice *)owner;
	switch (kind) {
	case K_GPUDevice: releaseClaims((SDL_GPUDevice *)p); SDL_DestroyGPUDevice((SDL_GPUDevice *)p); break;
	case K_GPUBuffer: SDL_ReleaseGPUBuffer(dev, (SDL_GPUBuffer *)p); break;
	case K_GPUTransferBuffer: SDL_ReleaseGPUTransferBuffer(dev, (SDL_GPUTransferBuffer *)p); break;
	case K_GPUTexture: SDL_ReleaseGPUTexture(dev, (SDL_GPUTexture *)p); break;
	case K_GPUSampler: SDL_ReleaseGPUSampler(dev, (SDL_GPUSampler *)p); break;
	case K_GPUShader: SDL_ReleaseGPUShader(dev, (SDL_GPUShader *)p); break;
	case K_GPUComputePipeline: SDL_ReleaseGPUComputePipeline(dev, (SDL_GPUComputePipeline *)p); break;
	case K_GPUGraphicsPipeline: SDL_ReleaseGPUGraphicsPipeline(dev, (SDL_GPUGraphicsPipeline *)p); break;
	case K_GPUFence: SDL_ReleaseGPUFence(dev, (SDL_GPUFence *)p); break;
	case K_GPURenderState: SDL_DestroyGPURenderState((SDL_GPURenderState *)p); break;
	case K_Window: SDL_DestroyWindow((SDL_Window *)p); break;
	case K_Renderer: SDL_DestroyRenderer((SDL_Renderer *)p); break;
	case K_Texture: SDL_DestroyTexture((SDL_Texture *)p); break;
	case K_Surface: SDL_DestroySurface((SDL_Surface *)p); break;
	case K_IOStream: SDL_CloseIO((SDL_IOStream *)p); break;
	case K_Gamepad: SDL_CloseGamepad((SDL_Gamepad *)p); break;
	case K_Joystick: SDL_CloseJoystick((SDL_Joystick *)p); break;
	case K_Haptic: SDL_CloseHaptic((SDL_Haptic *)p); break;
	case K_Sensor: SDL_CloseSensor((SDL_Sensor *)p); break;
	case K_Camera: SDL_CloseCamera((SDL_Camera *)p); break;
	case K_AudioStream: SDL_DestroyAudioStream((SDL_AudioStream *)p); break;
	case K_Cursor: SDL_DestroyCursor((SDL_Cursor *)p); break;
	case K_Palette: SDL_DestroyPalette((SDL_Palette *)p); break;
	case K_Storage: SDL_CloseStorage((SDL_Storage *)p); break;
	case K_Process: SDL_DestroyProcess((SDL_Process *)p); break;
	case K_Tray: SDL_DestroyTray((SDL_Tray *)p); break;
	case K_HidDevice: SDL_hid_close((SDL_hid_device *)p); break;
	case K_AsyncIO: { // never closed with CloseAsyncIO: close it (with flush) and wait for the result
		SDL_AsyncIOQueue *q = SDL_CreateAsyncIOQueue();
		if (q && SDL_CloseAsyncIO((SDL_AsyncIO *)p, true, q, nullptr)) {
			SDL_AsyncIOOutcome o;
			SDL_WaitAsyncIOResult(q, &o, -1);
		}
		if (q)
			SDL_DestroyAsyncIOQueue(q);
		break;
	}
	case K_AsyncIOQueue: SDL_DestroyAsyncIOQueue((SDL_AsyncIOQueue *)p); break;
	case K_AudioDevice: SDL_CloseAudioDevice((SDL_AudioDeviceID)(uintptr_t)p); break;
	case K_Properties: SDL_DestroyProperties((SDL_PropertiesID)(uintptr_t)p); break;
	case K_Timer: SDL_RemoveTimer((SDL_TimerID)(uintptr_t)p); break;
	case K_GLContext: SDL_GL_DestroyContext((SDL_GLContext)p); break;
	default: break; // menus and entries belong to their tray
	}
}

// registry: pointer -> the live handle, so SDL returning a pointer again gives the same handle
static std::unordered_map<void *, std::weak_ptr<Handle>> &registry(int kind) {
	static auto *r = new std::unordered_map<void *, std::weak_ptr<Handle>>[K_COUNT]; // never destroyed: objects may go at exit
	return r[kind];
}
Handle::~Handle() {
	if (p) {
		auto &r = registry(kind);
		auto it = r.find(p);
		if (it != r.end() && it->second.expired())
			r.erase(it);
		if (owned)
			destroyKind(kind, p, owner);
	}
}
static Value wrap(int kind, HandleP h) {
	Value v = kindClass[kind]->make(new std::shared_ptr<Res>(h));
	if (kind == K_Surface)
		refreshSurface(v);
	else if (kind == K_Texture) {
		auto *t = (SDL_Texture *)h->p;
		setField(v, "w", Value::Int(t->w));
		setField(v, "h", Value::Int(t->h));
		setField(v, "format", Value::Int(t->format));
	}
	return v;
}
Value own(int kind, void *p, std::vector<std::shared_ptr<void>> deps, void *owner) {
	if (!p)
		return Value::None();
	auto h = std::make_shared<Handle>();
	h->p = p;
	h->owner = owner;
	h->kind = kind;
	h->owned = true;
	h->deps = std::move(deps);
	registry(kind)[p] = h;
	return wrap(kind, h);
}
Value borrow(int kind, void *p, std::shared_ptr<void> parent) {
	if (!p)
		return Value::None();
	auto &r = registry(kind);
	auto it = r.find(p);
	if (it != r.end())
		if (auto h = it->second.lock())
			return wrap(kind, h);
	auto h = std::make_shared<Handle>();
	h->p = p;
	h->kind = kind;
	if (parent)
		h->deps.push_back(parent);
	registry(kind)[p] = h;
	return wrap(kind, h);
}
HandleP handleOf(const Value &v, int kind, int l, int c) {
	if (!isA(v, kindClass[kind]))
		throw TypeError(std::string("SDL: expected a ") + kindName[kind], l, c);
	auto r = *static_cast<std::shared_ptr<Res> *>(kindClass[kind]->handleOf(v, l, c));
	auto h = std::static_pointer_cast<Handle>(r);
	if (!h->p)
		throw ValueError(std::string("SDL: this ") + kindName[kind] + " is closed (ended, submitted, or handed to SDL)", l, c);
	return h;
}
void *ptrOf(const Value &v, int kind, int l, int c) { return handleOf(v, kind, l, c)->p; }
void *ptrOrNull(const Value &v, int kind, int l, int c) { return v.type == ValueType::NONE ? nullptr : ptrOf(v, kind, l, c); }
void released(const Value &v, int kind, int l, int c) {
	auto h = handleOf(v, kind, l, c);
	registry(kind).erase(h->p);
	h->p = nullptr;
	h->owned = false;
}
void refreshSurface(const Value &inst) {
	auto r = *static_cast<std::shared_ptr<Res> *>(kindClass[K_Surface]->handleOf(inst, 0, 0));
	auto *s = (SDL_Surface *)std::static_pointer_cast<Handle>(r)->p;
	if (!s)
		return;
	setField(inst, "w", Value::Int(s->w));
	setField(inst, "h", Value::Int(s->h));
	setField(inst, "pitch", Value::Int(s->pitch));
	setField(inst, "format", Value::Int(s->format));
	setField(inst, "flags", Value::Int(s->flags));
}
static std::map<std::string, std::shared_ptr<void>> &holds() {
	static auto *h = new std::map<std::string, std::shared_ptr<void>>();
	return *h;
}
void hold(const std::string &slot, std::shared_ptr<void> p) {
	if (p)
		holds()[slot] = std::move(p);
	else
		holds().erase(slot);
}

[[noreturn]] void fail(const std::string &fn, int l, int c) {
	const char *e = SDL_GetError();
	throw IOError(fn + ": " + (e && *e ? e : "failed"), l, c);
}
void ensure(Uint32 subsystem, const char *fn, int l, int c) {
	if ((SDL_WasInit(subsystem) & subsystem) == subsystem)
		return;
	if (!SDL_InitSubSystem(subsystem))
		fail(fn, l, c);
}

void registerHandles(Module &m) {
	for (int k = 0; k < K_COUNT; k++) {
		Class &C = m.cls(kindName[k], kindDoc[k]);
		C.resource([](void *p) { delete static_cast<std::shared_ptr<Res> *>(p); });
		kindClass[k] = &C;
	}
	for (const char *f : {"w", "h", "format"}) kindClass[K_Texture]->property(f, "int", "");
	for (const char *f : {"w", "h", "pitch", "format", "flags"}) kindClass[K_Surface]->property(f, "int", "");
	// the numeric id of an id kind (an AudioDevice, Properties or Timer object), for functions that print or compare ids
	for (int k : {K_AudioDevice, K_Properties, K_Timer})
		kindClass[k]->method("id", {}, "int", "The id SDL uses for this object.", [k](Args &a) { return Value::Int((long long)(uintptr_t)ptrOf(a.all[0], k, a.line, a.col)); });
}
} // namespace ysdl
