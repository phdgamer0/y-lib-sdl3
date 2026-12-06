// GPU API functions written by hand: window claims, transfer buffer contents, swapchain textures, fences, and
// PackData (numbers to bytes in a chosen layout, for vertex, index and uniform data).
#include "rt.hpp"
#include <cstring>
#include <set>

namespace ysdl {
#define L a.line, a.col
// windows each device claimed: released from the device before it is destroyed
static std::map<SDL_GPUDevice *, std::set<SDL_Window *>> &claims() {
	static auto *m = new std::map<SDL_GPUDevice *, std::set<SDL_Window *>>();
	return *m;
}
void releaseClaims(SDL_GPUDevice *dev) {
	auto it = claims().find(dev);
	if (it == claims().end())
		return;
	SDL_WaitForGPUIdle(dev);
	for (SDL_Window *w : it->second)
		SDL_ReleaseWindowFromGPUDevice(dev, w);
	claims().erase(it);
}
static Uint32 transferSize(const Value &tb, int l, int c) {
	auto h = handleOf(tb, K_GPUTransferBuffer, l, c);
	auto it = h->held.find("size");
	return it == h->held.end() ? 0 : *std::static_pointer_cast<Uint32>(it->second);
}
static SDL_GPUDevice *deviceOfCommandBuffer(const Value &cb, int l, int c) {
	auto h = handleOf(cb, K_GPUCommandBuffer, l, c);
	for (auto &d : h->deps) {
		auto dh = std::static_pointer_cast<Handle>(d);
		if (dh->kind == K_GPUDevice)
			return (SDL_GPUDevice *)dh->p;
	}
	return nullptr;
}
static Value swapchain(Args &a, bool wait) {
	auto *cb = (SDL_GPUCommandBuffer *)ptrOf(a.v(0), K_GPUCommandBuffer, L);
	auto *win = (SDL_Window *)ptrOf(a.v(1), K_Window, L);
	SDL_GPUTexture *t = nullptr;
	Uint32 w = 0, h = 0;
	bool ok = wait ? SDL_WaitAndAcquireGPUSwapchainTexture(cb, win, &t, &w, &h) : SDL_AcquireGPUSwapchainTexture(cb, win, &t, &w, &h);
	if (!ok)
		fail(wait ? "GPUCommandBuffer.wait_and_acquire_swapchain_texture" : "GPUCommandBuffer.acquire_swapchain_texture", L);
	Value tex = t ? borrow(K_GPUTexture, t, handleOf(a.v(1), K_Window, L)) : Value::None();
	if (2 < a.size())
		writeBack(a.v(2), tex);
	if (3 < a.size())
		writeBack(a.v(3), Value::Int(w));
	if (4 < a.size())
		writeBack(a.v(4), Value::Int(h));
	return tex;
}

void registerGpu(Module &m) {
	bindAs(m, "SDL_ClaimWindowForGPUDevice", {{"device", "GPUDevice"}, {"window", "Window"}}, "None", "Claim a window, creating a swapchain structure for it. The device keeps the window alive and releases it before it goes.", [](Args &a) -> Value {
		auto *dev = (SDL_GPUDevice *)ptrOf(a.v(0), K_GPUDevice, L);
		auto *win = (SDL_Window *)ptrOf(a.v(1), K_Window, L);
		if (!SDL_ClaimWindowForGPUDevice(dev, win))
			fail("GPUDevice.claim_window", L);
		claims()[dev].insert(win);
		handleOf(a.v(0), K_GPUDevice, L)->held["window:" + std::to_string((uintptr_t)win)] = handleOf(a.v(1), K_Window, L);
		return Value::None();
	});
	bindAs(m, "SDL_ReleaseWindowFromGPUDevice", {{"device", "GPUDevice"}, {"window", "Window"}}, "None", "Unclaim a window, destroying its swapchain structure.", [](Args &a) -> Value {
		auto *dev = (SDL_GPUDevice *)ptrOf(a.v(0), K_GPUDevice, L);
		auto *win = (SDL_Window *)ptrOf(a.v(1), K_Window, L);
		SDL_ReleaseWindowFromGPUDevice(dev, win);
		claims()[dev].erase(win);
		handleOf(a.v(0), K_GPUDevice, L)->held.erase("window:" + std::to_string((uintptr_t)win));
		return Value::None();
	});
	bindAs(m, "SDL_CreateGPUTransferBuffer", {{"device", "GPUDevice"}, {"createinfo", "dict | GPUTransferBufferCreateInfo"}}, "GPUTransferBuffer", "Create a transfer buffer to be used when uploading to or downloading from graphics resources: {\"usage\": GPU_TRANSFERBUFFERUSAGE_UPLOAD or _DOWNLOAD, \"size\": bytes}.", [](Args &a) -> Value {
		Keep keep;
		SDL_GPUTransferBufferCreateInfo ci = GPUTransferBufferCreateInfo_from(a.v(1), keep, "createinfo", L);
		auto dh = handleOf(a.v(0), K_GPUDevice, L);
		auto *tb = SDL_CreateGPUTransferBuffer((SDL_GPUDevice *)dh->p, &ci);
		if (!tb)
			fail("GPUDevice.create_transfer_buffer", L);
		Value v = own(K_GPUTransferBuffer, tb, {dh}, dh->p);
		handleOf(v, K_GPUTransferBuffer, L)->held["size"] = std::make_shared<Uint32>(ci.size);
		return v;
	});
	bindAs(m, "SDL_MapGPUTransferBuffer", {{"device", "GPUDevice"}, {"transfer_buffer", "GPUTransferBuffer"}, {"cycle", "bool"}}, "list[int]", "Map a transfer buffer: returns a copy of its bytes; the buffer stays mapped until UnmapGPUTransferBuffer. To change its contents use WriteGPUTransferBuffer.", [](Args &a) -> Value {
		auto *dev = (SDL_GPUDevice *)ptrOf(a.v(0), K_GPUDevice, L);
		void *p = SDL_MapGPUTransferBuffer(dev, (SDL_GPUTransferBuffer *)ptrOf(a.v(1), K_GPUTransferBuffer, L), a.b(2));
		if (!p)
			fail("GPUTransferBuffer.map", L);
		return bytesValue(std::string((const char *)p, transferSize(a.v(1), L)));
	});
	bindAs(m, "SDL_WriteGPUTransferBuffer", {{"device", "GPUDevice"}, {"transfer_buffer", "GPUTransferBuffer"}, {"data", "list | str"}, {"offset?", "int"}, {"cycle?", "bool"}}, "None", "Write bytes into a transfer buffer at offset (maps, copies, unmaps). Not in C, where the mapped pointer is written. data: bytes, or floats stored as 32-bit floats (see PackData for other layouts).", [](Args &a) -> Value {
		auto *dev = (SDL_GPUDevice *)ptrOf(a.v(0), K_GPUDevice, L);
		auto *tb = (SDL_GPUTransferBuffer *)ptrOf(a.v(1), K_GPUTransferBuffer, L);
		std::string d = bytesArg(a.v(2), "data", L);
		long long off = a.has(3) ? a.i(3) : 0;
		if (off < 0 || off + (long long)d.size() > transferSize(a.v(1), L))
			throw ValueError("GPUTransferBuffer.write: the data does not fit in the buffer (" + std::to_string(transferSize(a.v(1), L)) + " bytes)", L);
		void *p = SDL_MapGPUTransferBuffer(dev, tb, a.has(4) && a.b(4));
		if (!p)
			fail("GPUTransferBuffer.write", L);
		memcpy((char *)p + off, d.data(), d.size());
		SDL_UnmapGPUTransferBuffer(dev, tb);
		return Value::None();
	});
	bindAs(m, "SDL_ReadGPUTransferBuffer", {{"device", "GPUDevice"}, {"transfer_buffer", "GPUTransferBuffer"}, {"offset?", "int"}, {"size?", "int"}}, "list[int]", "Read bytes from a (download) transfer buffer (maps, copies, unmaps); size defaults to the rest of the buffer. Wait for the copy first (WaitForGPUFences or WaitForGPUIdle).", [](Args &a) -> Value {
		auto *dev = (SDL_GPUDevice *)ptrOf(a.v(0), K_GPUDevice, L);
		auto *tb = (SDL_GPUTransferBuffer *)ptrOf(a.v(1), K_GPUTransferBuffer, L);
		long long total = transferSize(a.v(1), L), off = a.has(2) ? a.i(2) : 0, n = a.has(3) ? a.i(3) : total - off;
		if (off < 0 || n < 0 || off + n > total)
			throw ValueError("GPUTransferBuffer.read: offset and size go past the buffer (" + std::to_string(total) + " bytes)", L);
		void *p = SDL_MapGPUTransferBuffer(dev, tb, false);
		if (!p)
			fail("GPUTransferBuffer.read", L);
		std::string out((const char *)p + off, (size_t)n);
		SDL_UnmapGPUTransferBuffer(dev, tb);
		return bytesValue(out);
	});
	bindAs(m, "SDL_AcquireGPUSwapchainTexture", {{"command_buffer", "GPUCommandBuffer"}, {"window", "Window"}, {"swapchain_texture?", "any"}, {"swapchain_texture_width?", "any"}, {"swapchain_texture_height?", "any"}}, "GPUTexture | None", "Acquire a texture to use in presentation: returned (None when no texture is available this frame) and written to @swapchain_texture; the size goes to the references after it.", [](Args &a) { return swapchain(a, false); });
	bindAs(m, "SDL_WaitAndAcquireGPUSwapchainTexture", {{"command_buffer", "GPUCommandBuffer"}, {"window", "Window"}, {"swapchain_texture?", "any"}, {"swapchain_texture_width?", "any"}, {"swapchain_texture_height?", "any"}}, "GPUTexture | None", "Block until a swapchain texture is available, then acquire it (as AcquireGPUSwapchainTexture).", [](Args &a) { return swapchain(a, true); });
	bindAs(m, "SDL_SubmitGPUCommandBufferAndAcquireFence", {{"command_buffer", "GPUCommandBuffer"}}, "GPUFence", "Submit a command buffer and acquire a fence to wait on (WaitForGPUFences, QueryGPUFence). The command buffer cannot be used after this.", [](Args &a) -> Value {
		SDL_GPUDevice *dev = deviceOfCommandBuffer(a.v(0), L);
		auto devHandle = handleOf(a.v(0), K_GPUCommandBuffer, L)->deps;
		SDL_GPUFence *f = SDL_SubmitGPUCommandBufferAndAcquireFence((SDL_GPUCommandBuffer *)ptrOf(a.v(0), K_GPUCommandBuffer, L));
		released(a.v(0), K_GPUCommandBuffer, L);
		if (!f)
			fail("GPUCommandBuffer.submit_and_acquire_fence", L);
		return own(K_GPUFence, f, devHandle, dev);
	});
	bindAs(m, "SDL_PackData", {{"values", "list"}, {"layout", "str | list[str]"}}, "list[int]", "Not in C: numbers as bytes in a layout, for vertex, index and uniform data. layout: one of \"f32\", \"i32\", \"u32\", \"i16\", \"u16\", \"i8\", \"u8\" for every value, or a list of them used in turn (\"f32\", \"f32\", \"u8\", ... for an interleaved vertex).", [](Args &a) -> Value {
		std::vector<std::string> lay;
		if (a.v(1).type == ValueType::STRING)
			lay.push_back(a.s(1));
		else
			for (const auto &e : listOf(a.v(1), "layout", L))
				lay.push_back(e.type == ValueType::STRING ? e.asString() : "");
		if (lay.empty())
			throw ValueError("SDL.pack_data: give a layout", L);
		std::string out;
		const auto &vs = listOf(a.v(0), "values", L);
		for (size_t i = 0; i < vs.size(); i++) {
			const std::string &k = lay[i % lay.size()];
			double x = num(vs[i], "values", "", L);
			auto put = [&](auto v) { out.append((const char *)&v, sizeof v); };
			if (k == "f32") put((float)x);
			else if (k == "i32") put((Sint32)x);
			else if (k == "u32") put((Uint32)x);
			else if (k == "i16") put((Sint16)x);
			else if (k == "u16") put((Uint16)x);
			else if (k == "i8") put((Sint8)x);
			else if (k == "u8") put((Uint8)x);
			else
				throw ValueError("SDL.pack_data: unknown layout '" + k + "' (f32, i32, u32, i16, u16, i8, u8)", L);
		}
		return bytesValue(out);
	});
	bindAs(m, "SDL_UnpackData", {{"data", "list[int] | str"}, {"layout", "str | list[str]"}}, "list", "Not in C: bytes read back as numbers in a layout (as PackData): floats for \"f32\", ints otherwise. Trailing bytes that do not fill a value are ignored.", [](Args &a) -> Value {
		std::string d = bytesArg(a.v(0), "data", L);
		std::vector<std::string> lay;
		if (a.v(1).type == ValueType::STRING)
			lay.push_back(a.s(1));
		else
			for (const auto &e : listOf(a.v(1), "layout", L))
				lay.push_back(e.type == ValueType::STRING ? e.asString() : "");
		if (lay.empty())
			throw ValueError("SDL.unpack_data: give a layout", L);
		std::vector<Value> out;
		size_t pos = 0;
		for (size_t i = 0;; i++) {
			const std::string &k = lay[i % lay.size()];
			size_t n = k == "f32" || k == "i32" || k == "u32" ? 4 : k == "i16" || k == "u16" ? 2 : k == "i8" || k == "u8" ? 1 : 0;
			if (!n)
				throw ValueError("SDL.unpack_data: unknown layout '" + k + "' (f32, i32, u32, i16, u16, i8, u8)", L);
			if (pos + n > d.size())
				break;
			const char *p = d.data() + pos;
			pos += n;
			auto get = [p](auto v) { memcpy(&v, p, sizeof v); return v; };
			if (k == "f32") out.push_back(Value::Float(get(0.0f)));
			else if (k == "i32") out.push_back(Value::Int(get((Sint32)0)));
			else if (k == "u32") out.push_back(Value::Int(get((Uint32)0)));
			else if (k == "i16") out.push_back(Value::Int(get((Sint16)0)));
			else if (k == "u16") out.push_back(Value::Int(get((Uint16)0)));
			else if (k == "i8") out.push_back(Value::Int(get((Sint8)0)));
			else out.push_back(Value::Int(get((Uint8)0)));
		}
		return Value::List(out);
	});
}
} // namespace ysdl
