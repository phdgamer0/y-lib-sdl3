// Functions that move raw data (bytes, pixels, samples) or return arrays SDL allocates. Bytes are list[int]
// (a str is accepted as its bytes); SDL's buffers are copied and freed at once.
#include "callbacks.hpp"
#include <cstring>

namespace ysdl {
#define L a.line, a.col
static Value bytesOut(const void *p, size_t n) { return bytesValue(std::string((const char *)p, p ? n : 0)); }
static std::string wide(const wchar_t *w) {
	if (!w)
		return "";
	std::string out;
	for (; *w; w++) { // UTF-8 from UCS-4 (wchar_t is 32 bits on Linux and macOS)
		unsigned int c = (unsigned int)*w;
		if (c < 0x80) out += (char)c;
		else if (c < 0x800) out += (char)(0xC0 | (c >> 6)), out += (char)(0x80 | (c & 0x3F));
		else if (c < 0x10000) out += (char)(0xE0 | (c >> 12)), out += (char)(0x80 | ((c >> 6) & 0x3F)), out += (char)(0x80 | (c & 0x3F));
		else out += (char)(0xF0 | (c >> 18)), out += (char)(0x80 | ((c >> 12) & 0x3F)), out += (char)(0x80 | ((c >> 6) & 0x3F)), out += (char)(0x80 | (c & 0x3F));
	}
	return out;
}
static std::wstring toWide(const std::string &s) {
	std::wstring out;
	for (size_t i = 0; i < s.size();) {
		unsigned char c = s[i];
		unsigned int cp = c;
		int n = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
		if (n) cp = c & (0x3F >> n);
		for (int k = 1; k <= n && i + k < s.size(); k++)
			cp = (cp << 6) | (s[i + k] & 0x3F);
		out += (wchar_t)cp;
		i += n + 1;
	}
	return out;
}
// samples given as floats become the bytes of a format
static std::string samplesAs(const Value &v, SDL_AudioFormat fmt, int l, int c) {
	if (v.type == ValueType::STRING)
		return v.asString();
	const auto &e = listOf(v, "data", l, c);
	bool floatsGiven = !e.empty() && e[0].type == ValueType::FLOAT;
	if (!floatsGiven)
		return bytesOf(v, "data", l, c);
	std::vector<float> f = floatsOf(v, "data", l, c);
	SDL_AudioSpec src{SDL_AUDIO_F32, 1, 48000}, dst{fmt, 1, 48000};
	Uint8 *out = nullptr;
	int n = 0;
	if (!SDL_ConvertAudioSamples(&src, (const Uint8 *)f.data(), (int)(f.size() * 4), &dst, &out, &n))
		fail("SDL audio samples", l, c);
	std::string s((const char *)out, n);
	SDL_free(out);
	return s;
}
static Value hidInfo(SDL_hid_device_info *d);
extern Class *HidDeviceInfo_cls, *GamepadBinding_cls, *AsyncIOOutcome_cls;
Class *HidDeviceInfo_cls, *GamepadBinding_cls, *AsyncIOOutcome_cls;

// async I/O: buffers and userdata live until the result arrives
struct AsyncTask {
	std::string buffer;
	Value userdata;
	std::shared_ptr<Res> io;
	bool sdlBuffer = false; // LoadFileAsync: SDL allocates the buffer
};
static std::map<void *, std::unique_ptr<AsyncTask>> &tasks() {
	static auto *m = new std::map<void *, std::unique_ptr<AsyncTask>>();
	return *m;
}
static Value outcomeValue(SDL_AsyncIOOutcome &o) {
	Value r = newObject(AsyncIOOutcome_cls);
	auto it = tasks().find(o.userdata);
	Value ud = Value::None();
	std::string buf;
	bool sdlBuf = it == tasks().end() || it->second->sdlBuffer;
	if (it != tasks().end()) {
		ud = it->second->userdata;
		if (o.type == SDL_ASYNCIO_TASK_READ && !sdlBuf)
			buf.assign(it->second->buffer.data(), (size_t)o.bytes_transferred);
	}
	if (o.type == SDL_ASYNCIO_TASK_READ && sdlBuf && o.buffer) { // LoadFileAsync: SDL's buffer
		buf.assign((const char *)o.buffer, (size_t)o.bytes_transferred);
		SDL_free(o.buffer);
	}
	setField(r, "type", Value::Int(o.type));
	setField(r, "result", Value::Int(o.result));
	setField(r, "buffer", o.type == SDL_ASYNCIO_TASK_READ ? bytesValue(buf) : Value::None());
	setField(r, "offset", Value::Int((long long)o.offset));
	setField(r, "bytes_requested", Value::Int((long long)o.bytes_requested));
	setField(r, "bytes_transferred", Value::Int((long long)o.bytes_transferred));
	setField(r, "userdata", ud);
	setField(r, "asyncio", o.asyncio ? borrow(K_AsyncIO, o.asyncio) : Value::None());
	if (it != tasks().end())
		tasks().erase(it);
	return r;
}
static void *newTask(const Value &ud, std::shared_ptr<Res> io, size_t size) {
	auto t = std::make_unique<AsyncTask>();
	t->buffer.resize(size);
	t->userdata = ud;
	t->io = std::move(io);
	void *key = t.get();
	tasks()[key] = std::move(t);
	return key;
}

void registerData(Module &m) {
	// ------------------------------------------------------------------------------------------- IOStream
	bindAs(m, "SDL_IOFromMem", {{"mem", "list[int] | str"}}, "IOStream", "Use memory as a stream for reading and writing: a copy of the bytes, kept by the stream.", [](Args &a) -> Value {
		auto buf = std::make_shared<std::string>(bytesArg(a.v(0), "IOStream.from_mem", L));
		SDL_IOStream *s = SDL_IOFromMem(buf->empty() ? nullptr : buf->data(), buf->size());
		if (!s)
			fail("IOStream.from_mem", L);
		Value v = own(K_IOStream, s);
		handleOf(v, K_IOStream, L)->held["memory"] = buf;
		return v;
	});
	bindAs(m, "SDL_ReadIO", {{"context", "IOStream"}, {"size", "int"}}, "list[int]", "Read up to size bytes from a data source (fewer at the end; see GetIOStatus).", [](Args &a) -> Value {
		if (a.i(1) < 0)
			throw ValueError("IOStream.read: size must not be negative", L);
		std::string buf((size_t)a.i(1), '\0');
		size_t n = SDL_ReadIO((SDL_IOStream *)ptrOf(a.v(0), K_IOStream, L), buf.data(), buf.size());
		return bytesOut(buf.data(), n);
	});
	bindAs(m, "SDL_IOprintf", {{"context", "IOStream"}, {"text", "str"}}, "int", "Write text to a stream (format it in y--); returns the bytes written.", [](Args &a) -> Value {
		return Value::Int((long long)SDL_IOprintf((SDL_IOStream *)ptrOf(a.v(0), K_IOStream, L), "%s", a.s(1).c_str()));
	});
	bindAs(m, "SDL_LoadFile_IO", {{"src", "IOStream"}, {"closeio", "bool"}}, "list[int]", "Load all the data from a stream.", [](Args &a) -> Value {
		size_t n = 0;
		void *p = SDL_LoadFile_IO((SDL_IOStream *)ptrOf(a.v(0), K_IOStream, L), &n, a.b(1));
		if (a.b(1))
			released(a.v(0), K_IOStream, L);
		if (!p)
			fail("IOStream.load_all", L);
		Value r = bytesOut(p, n);
		SDL_free(p);
		return r;
	});
	bindAs(m, "SDL_LoadFile", {{"file", "str"}}, "list[int]", "Load all the data from a file path.", [](Args &a) -> Value {
		size_t n = 0;
		void *p = SDL_LoadFile(a.s(0).c_str(), &n);
		if (!p)
			fail("SDL.load_file", L);
		Value r = bytesOut(p, n);
		SDL_free(p);
		return r;
	});

	// ---------------------------------------------------------------------------------------------- audio
	bindAs(m, "SDL_OpenAudioDeviceStream", {{"devid", "AudioDevice | int"}, {"spec", "AudioSpec | list | None"}}, "AudioStream", "Open a device and an audio stream bound to it in one step (paused: ResumeAudioStreamDevice starts it). The device closes with the stream. Feed it with PutAudioStreamData (playback) or read it with GetAudioStreamData (recording).", [](Args &a) -> Value {
		ensure(SDL_INIT_AUDIO, "AudioStream.open_device", L);
		SDL_AudioSpec spec;
		if (a.has(1))
			spec = AudioSpec_in(a.v(1), "spec", L);
		SDL_AudioStream *s = SDL_OpenAudioDeviceStream(idOf(a.v(0), K_AudioDevice, L), a.has(1) ? &spec : nullptr, nullptr, nullptr);
		if (!s)
			fail("AudioStream.open_device", L);
		return own(K_AudioStream, s);
	});
	bindAs(m, "SDL_PutAudioStreamData", {{"stream", "AudioStream"}, {"buf", "list | str"}}, "None", "Add data to the stream: bytes in the stream's input format, or floats (samples from -1 to 1) converted to it.", [](Args &a) -> Value {
		auto *s = (SDL_AudioStream *)ptrOf(a.v(0), K_AudioStream, L);
		SDL_AudioSpec in;
		if (!SDL_GetAudioStreamFormat(s, &in, nullptr))
			fail("AudioStream.put_data", L);
		std::string d = samplesAs(a.v(1), in.format, L);
		if (!SDL_PutAudioStreamData(s, d.data(), (int)d.size()))
			fail("AudioStream.put_data", L);
		return Value::None();
	});
	bindAs(m, "SDL_PutAudioStreamPlanarData", {{"stream", "AudioStream"}, {"channel_buffers", "list"}, {"num_samples", "int"}}, "None", "Add data to the stream with each channel in a separate buffer: one list per channel, bytes in the input format or floats.", [](Args &a) -> Value {
		auto *s = (SDL_AudioStream *)ptrOf(a.v(0), K_AudioStream, L);
		SDL_AudioSpec in;
		if (!SDL_GetAudioStreamFormat(s, &in, nullptr))
			fail("AudioStream.put_planar_data", L);
		std::vector<std::string> bufs;
		for (const auto &ch : listOf(a.v(1), "channel_buffers", L))
			bufs.push_back(samplesAs(ch, in.format, L));
		std::vector<const void *> ptrs;
		size_t need = (size_t)a.i(2) * SDL_AUDIO_BYTESIZE(in.format);
		for (auto &b : bufs) {
			if (b.size() < need)
				throw ValueError("AudioStream.put_planar_data: a channel has fewer than num_samples samples", L);
			ptrs.push_back(b.data());
		}
		if (!SDL_PutAudioStreamPlanarData(s, ptrs.data(), (int)ptrs.size(), (int)a.i(2)))
			fail("AudioStream.put_planar_data", L);
		return Value::None();
	});
	bindAs(m, "SDL_GetAudioStreamData", {{"stream", "AudioStream"}, {"len", "int"}}, "list[int]", "Get up to len bytes of converted audio from the stream (in its output format).", [](Args &a) -> Value {
		if (a.i(1) < 0)
			throw ValueError("AudioStream.data: len must not be negative", L);
		std::string buf((size_t)a.i(1), '\0');
		int n = SDL_GetAudioStreamData((SDL_AudioStream *)ptrOf(a.v(0), K_AudioStream, L), buf.data(), (int)buf.size());
		if (n < 0)
			fail("AudioStream.data", L);
		return bytesOut(buf.data(), n);
	});
	auto bindMany = [](Args &a, bool bind) -> Value {
		std::vector<SDL_AudioStream *> ss;
		size_t idx = bind ? 1 : 0;
		for (const auto &v : listOf(a.v(idx), "streams", L))
			ss.push_back((SDL_AudioStream *)ptrOf(v, K_AudioStream, L));
		if (bind) {
			if (!SDL_BindAudioStreams(idOf(a.v(0), K_AudioDevice, L), ss.data(), (int)ss.size()))
				fail("AudioDevice.bind_all", L);
			if (a.v(0).type == ValueType::INSTANCE) // a bound stream keeps its device open
				for (const auto &v : listOf(a.v(1), "streams", L))
					handleOf(v, K_AudioStream, L)->held["device"] = handleOf(a.v(0), K_AudioDevice, L);
		} else {
			SDL_UnbindAudioStreams(ss.data(), (int)ss.size());
			for (const auto &v : listOf(a.v(0), "streams", L))
				handleOf(v, K_AudioStream, L)->held.erase("device");
		}
		return Value::None();
	};
	bindAs(m, "SDL_BindAudioStreams", {{"devid", "AudioDevice | int"}, {"streams", "list[AudioStream]"}}, "None", "Bind a list of audio streams to an audio device; each stream keeps the device open.", [bindMany](Args &a) { return bindMany(a, true); });
	bindAs(m, "SDL_UnbindAudioStreams", {{"streams", "list[AudioStream]"}}, "None", "Unbind a list of audio streams from their audio devices.", [bindMany](Args &a) { return bindMany(a, false); });
	bindAs(m, "SDL_BindAudioStream", {{"devid", "AudioDevice | int"}, {"stream", "AudioStream"}}, "None", "Bind a single audio stream to an audio device; the stream keeps the device open.", [](Args &a) -> Value {
		if (!SDL_BindAudioStream(idOf(a.v(0), K_AudioDevice, L), (SDL_AudioStream *)ptrOf(a.v(1), K_AudioStream, L)))
			fail("AudioDevice.bind", L);
		if (a.v(0).type == ValueType::INSTANCE)
			handleOf(a.v(1), K_AudioStream, L)->held["device"] = handleOf(a.v(0), K_AudioDevice, L);
		return Value::None();
	});
	bindAs(m, "SDL_UnbindAudioStream", {{"stream", "AudioStream"}}, "None", "Unbind a single audio stream from its audio device.", [](Args &a) -> Value {
		SDL_UnbindAudioStream((SDL_AudioStream *)ptrOf(a.v(0), K_AudioStream, L));
		handleOf(a.v(0), K_AudioStream, L)->held.erase("device");
		return Value::None();
	});
	auto wav = [](Args &a, SDL_AudioSpec &spec, Uint8 *buf, Uint32 len, size_t specArg) -> Value {
		Value r = bytesOut(buf, len);
		SDL_free(buf);
		if (specArg < a.size()) {
			if (a.v(specArg).type == ValueType::REFERENCE)
				writeBack(a.v(specArg), AudioSpec_out(spec));
			else if (isA(a.v(specArg), AudioSpec_cls))
				AudioSpec_back(a.v(specArg), spec);
		}
		return r;
	};
	bindAs(m, "SDL_LoadWAV", {{"path", "str"}, {"spec?", "any"}}, "list[int]", "Load a WAV from a file path; returns the audio bytes, and the format goes into spec (an AudioSpec object, or @var).", [wav](Args &a) -> Value {
		SDL_AudioSpec spec;
		Uint8 *buf = nullptr;
		Uint32 len = 0;
		if (!SDL_LoadWAV(a.s(0).c_str(), &spec, &buf, &len))
			fail("AudioStream.load_wav", L);
		return wav(a, spec, buf, len, 1);
	});
	bindAs(m, "SDL_LoadWAV_IO", {{"src", "IOStream"}, {"closeio", "bool"}, {"spec?", "any"}}, "list[int]", "Load the audio data of a WAVE file from a stream; the format goes into spec.", [wav](Args &a) -> Value {
		SDL_AudioSpec spec;
		Uint8 *buf = nullptr;
		Uint32 len = 0;
		bool ok = SDL_LoadWAV_IO((SDL_IOStream *)ptrOf(a.v(0), K_IOStream, L), a.b(1), &spec, &buf, &len);
		if (a.b(1))
			released(a.v(0), K_IOStream, L);
		if (!ok)
			fail("IOStream.load_wav", L);
		return wav(a, spec, buf, len, 2);
	});
	bindAs(m, "SDL_MixAudio", {{"dst", "list[int] | str"}, {"src", "list[int] | str"}, {"format", "int"}, {"volume", "float"}}, "list[int]", "Mix audio data in a specified format: src is mixed into a copy of dst, which is returned.", [](Args &a) -> Value {
		std::string d = bytesArg(a.v(0), "dst", L), s = bytesArg(a.v(1), "src", L);
		if (s.size() > d.size())
			throw ValueError("SDL.mix_audio: src is longer than dst", L);
		if (!SDL_MixAudio((Uint8 *)d.data(), (const Uint8 *)s.data(), (SDL_AudioFormat)a.i(2), (Uint32)s.size(), (float)a.f(3)))
			fail("SDL.mix_audio", L);
		return bytesValue(d);
	});
	bindAs(m, "SDL_ConvertAudioSamples", {{"src_spec", "AudioSpec | list"}, {"src_data", "list[int] | str"}, {"dst_spec", "AudioSpec | list"}}, "list[int]", "Convert some audio data of one format to another format.", [](Args &a) -> Value {
		SDL_AudioSpec s = AudioSpec_in(a.v(0), "src_spec", L), d = AudioSpec_in(a.v(2), "dst_spec", L);
		std::string src = bytesArg(a.v(1), "src_data", L);
		Uint8 *out = nullptr;
		int n = 0;
		if (!SDL_ConvertAudioSamples(&s, (const Uint8 *)src.data(), (int)src.size(), &d, &out, &n))
			fail("SDL.convert_audio_samples", L);
		Value r = bytesOut(out, n);
		SDL_free(out);
		return r;
	});

	// -------------------------------------------------------------------------------------------- clipboard
	bindAs(m, "SDL_GetClipboardData", {{"mime_type", "str"}}, "list[int] | None", "Get the data from the clipboard for a given mime type (None when there is none).", [](Args &a) -> Value {
		ensure(SDL_INIT_VIDEO, "Clipboard.data", L);
		size_t n = 0;
		void *p = SDL_GetClipboardData(a.s(0).c_str(), &n);
		if (!p)
			return Value::None();
		Value r = bytesOut(p, n);
		SDL_free(p);
		return r;
	});
	bindAs(m, "SDL_GetClipboardMimeTypes", {}, "list[str]", "Retrieve the list of mime types available in the clipboard.", [](Args &a) -> Value {
		ensure(SDL_INIT_VIDEO, "Clipboard.mime_types", L);
		size_t n = 0;
		char **p = SDL_GetClipboardMimeTypes(&n);
		Value r = strings(p, (int)n);
		SDL_free(p);
		return r;
	});

	// --------------------------------------------------------------------------------- surfaces and pixels
	bindAs(m, "SDL_CreateSurfaceFrom", {{"width", "int"}, {"height", "int"}, {"format", "int"}, {"pixels", "list[int] | str"}, {"pitch", "int"}}, "Surface", "Allocate a new surface with a specific pixel format and existing pixel data: a copy of the bytes, kept by the surface.", [](Args &a) -> Value {
		auto buf = std::make_shared<std::string>(bytesArg(a.v(3), "pixels", L));
		if ((long long)buf->size() < a.i(4) * a.i(1))
			throw ValueError("Surface.from_pixels: pixels has fewer than pitch * height bytes", L);
		SDL_Surface *s = SDL_CreateSurfaceFrom((int)a.i(0), (int)a.i(1), (SDL_PixelFormat)a.i(2), buf->data(), (int)a.i(4));
		if (!s)
			fail("Surface.from_pixels", L);
		Value v = own(K_Surface, s);
		handleOf(v, K_Surface, L)->held["pixels"] = buf;
		return v;
	});
	bindAs(m, "SDL_GetSurfaceImages", {{"surface", "Surface"}}, "list[Surface]", "Get an array including all versions of a surface (the surface and its alternate images).", [](Args &a) -> Value {
		int n = 0;
		SDL_Surface **p = SDL_GetSurfaceImages((SDL_Surface *)ptrOf(a.v(0), K_Surface, L), &n);
		if (!p)
			fail("Surface.images", L);
		std::vector<Value> out;
		for (int k = 0; k < n; k++)
			out.push_back(borrow(K_Surface, p[k], handleOf(a.v(0), K_Surface, L)));
		SDL_free(p);
		return Value::List(out);
	});
	bindAs(m, "SDL_GetSurfacePixels", {{"surface", "Surface"}}, "list[int]", "The surface's pixel bytes (pitch * h), locking it if needed. Not in C, where the pixels field is read directly.", [](Args &a) -> Value {
		auto *s = (SDL_Surface *)ptrOf(a.v(0), K_Surface, L);
		if (!SDL_LockSurface(s))
			fail("Surface.pixels", L);
		Value r = bytesOut(s->pixels, (size_t)s->pitch * s->h);
		SDL_UnlockSurface(s);
		return r;
	});
	bindAs(m, "SDL_SetSurfacePixels", {{"surface", "Surface"}, {"pixels", "list[int] | str"}}, "None", "Replace the surface's pixel bytes (pitch * h). Not in C, where the pixels field is written directly.", [](Args &a) -> Value {
		auto *s = (SDL_Surface *)ptrOf(a.v(0), K_Surface, L);
		std::string d = bytesArg(a.v(1), "pixels", L);
		if (d.size() != (size_t)s->pitch * s->h)
			throw ValueError("Surface.set_pixels: give pitch * h = " + std::to_string((size_t)s->pitch * s->h) + " bytes", L);
		if (!SDL_LockSurface(s))
			fail("Surface.set_pixels", L);
		memcpy(s->pixels, d.data(), d.size());
		SDL_UnlockSurface(s);
		return Value::None();
	});
	auto pixelsJob = [](const char *fn, int w, int h, int dstFmt, int dstPitch, std::function<bool(void *)> job, int l, int c) -> Value {
		if (w < 0 || h < 0 || dstPitch < 0)
			throw ValueError(std::string(fn) + ": sizes must not be negative", l, c);
		(void)dstFmt;
		std::string out((size_t)dstPitch * h, '\0');
		if (!job(out.data()))
			fail(fn, l, c);
		return bytesValue(out);
	};
	bindAs(m, "SDL_ConvertPixels", {{"width", "int"}, {"height", "int"}, {"src_format", "int"}, {"src", "list[int] | str"}, {"src_pitch", "int"}, {"dst_format", "int"}, {"dst_pitch", "int"}}, "list[int]", "Copy a block of pixels of one format to another format; returns the new bytes.", [pixelsJob](Args &a) -> Value {
		std::string src = bytesArg(a.v(3), "src", L);
		if ((long long)src.size() < a.i(4) * a.i(1))
			throw ValueError("SDL.convert_pixels: src has fewer than src_pitch * height bytes", L);
		return pixelsJob("SDL.convert_pixels", (int)a.i(0), (int)a.i(1), (int)a.i(5), (int)a.i(6), [&](void *dst) {
			return SDL_ConvertPixels((int)a.i(0), (int)a.i(1), (SDL_PixelFormat)a.i(2), src.data(), (int)a.i(4), (SDL_PixelFormat)a.i(5), dst, (int)a.i(6));
		}, L);
	});
	bindAs(m, "SDL_ConvertPixelsAndColorspace", {{"width", "int"}, {"height", "int"}, {"src_format", "int"}, {"src_colorspace", "int"}, {"src_properties", "Properties | int"}, {"src", "list[int] | str"}, {"src_pitch", "int"}, {"dst_format", "int"}, {"dst_colorspace", "int"}, {"dst_properties", "Properties | int"}, {"dst_pitch", "int"}}, "list[int]", "Copy a block of pixels of one format and colorspace to another; returns the new bytes.", [pixelsJob](Args &a) -> Value {
		std::string src = bytesArg(a.v(5), "src", L);
		if ((long long)src.size() < a.i(6) * a.i(1))
			throw ValueError("SDL.convert_pixels_and_colorspace: src has fewer than src_pitch * height bytes", L);
		return pixelsJob("SDL.convert_pixels_and_colorspace", (int)a.i(0), (int)a.i(1), (int)a.i(7), (int)a.i(10), [&](void *dst) {
			return SDL_ConvertPixelsAndColorspace((int)a.i(0), (int)a.i(1), (SDL_PixelFormat)a.i(2), (SDL_Colorspace)a.i(3), idOf(a.v(4), K_Properties, L), src.data(), (int)a.i(6),
			                                      (SDL_PixelFormat)a.i(7), (SDL_Colorspace)a.i(8), idOf(a.v(9), K_Properties, L), dst, (int)a.i(10));
		}, L);
	});
	bindAs(m, "SDL_PremultiplyAlpha", {{"width", "int"}, {"height", "int"}, {"src_format", "int"}, {"src", "list[int] | str"}, {"src_pitch", "int"}, {"dst_format", "int"}, {"dst_pitch", "int"}, {"linear", "bool"}}, "list[int]", "Premultiply the alpha on a block of pixels; returns the new bytes.", [pixelsJob](Args &a) -> Value {
		std::string src = bytesArg(a.v(3), "src", L);
		if ((long long)src.size() < a.i(4) * a.i(1))
			throw ValueError("SDL.premultiply_alpha: src has fewer than src_pitch * height bytes", L);
		return pixelsJob("SDL.premultiply_alpha", (int)a.i(0), (int)a.i(1), (int)a.i(5), (int)a.i(6), [&](void *dst) {
			return SDL_PremultiplyAlpha((int)a.i(0), (int)a.i(1), (SDL_PixelFormat)a.i(2), src.data(), (int)a.i(4), (SDL_PixelFormat)a.i(5), dst, (int)a.i(6), a.b(7));
		}, L);
	});

	// ---------------------------------------------------------------------------------------------- textures
	bindAs(m, "SDL_UpdateTexture", {{"texture", "Texture"}, {"rect", "Rect | list | None"}, {"pixels", "list[int] | str"}, {"pitch", "int"}}, "None", "Update the given texture rectangle with new pixel data (bytes in the texture's format).", [](Args &a) -> Value {
		auto *t = (SDL_Texture *)ptrOf(a.v(0), K_Texture, L);
		SDL_Rect r;
		if (a.has(1))
			r = Rect_in(a.v(1), "rect", L);
		std::string d = bytesArg(a.v(2), "pixels", L);
		long long rows = a.has(1) ? r.h : t->h;
		if ((long long)d.size() < a.i(3) * rows)
			throw ValueError("Texture.update: pixels has fewer than pitch * height bytes", L);
		if (!SDL_UpdateTexture(t, a.has(1) ? &r : nullptr, d.data(), (int)a.i(3)))
			fail("Texture.update", L);
		return Value::None();
	});
	bindAs(m, "SDL_UpdateYUVTexture", {{"texture", "Texture"}, {"rect", "Rect | list | None"}, {"Yplane", "list[int] | str"}, {"Ypitch", "int"}, {"Uplane", "list[int] | str"}, {"Upitch", "int"}, {"Vplane", "list[int] | str"}, {"Vpitch", "int"}}, "None", "Update a rectangle within a planar YV12 or IYUV texture with new pixel data.", [](Args &a) -> Value {
		auto *t = (SDL_Texture *)ptrOf(a.v(0), K_Texture, L);
		SDL_Rect r;
		if (a.has(1))
			r = Rect_in(a.v(1), "rect", L);
		int h = a.has(1) ? r.h : t->h;
		std::string y = bytesArg(a.v(2), "Yplane", L), u = bytesArg(a.v(4), "Uplane", L), v = bytesArg(a.v(6), "Vplane", L);
		if ((long long)y.size() < a.i(3) * h || (long long)u.size() < a.i(5) * ((h + 1) / 2) || (long long)v.size() < a.i(7) * ((h + 1) / 2))
			throw ValueError("Texture.update_yuv: a plane is shorter than its pitch times its rows", L);
		if (!SDL_UpdateYUVTexture(t, a.has(1) ? &r : nullptr, (const Uint8 *)y.data(), (int)a.i(3), (const Uint8 *)u.data(), (int)a.i(5), (const Uint8 *)v.data(), (int)a.i(7)))
			fail("Texture.update_yuv", L);
		return Value::None();
	});
	bindAs(m, "SDL_UpdateNVTexture", {{"texture", "Texture"}, {"rect", "Rect | list | None"}, {"Yplane", "list[int] | str"}, {"Ypitch", "int"}, {"UVplane", "list[int] | str"}, {"UVpitch", "int"}}, "None", "Update a rectangle within a planar NV12 or NV21 texture with new pixels.", [](Args &a) -> Value {
		auto *t = (SDL_Texture *)ptrOf(a.v(0), K_Texture, L);
		SDL_Rect r;
		if (a.has(1))
			r = Rect_in(a.v(1), "rect", L);
		int h = a.has(1) ? r.h : t->h;
		std::string y = bytesArg(a.v(2), "Yplane", L), uv = bytesArg(a.v(4), "UVplane", L);
		if ((long long)y.size() < a.i(3) * h || (long long)uv.size() < a.i(5) * ((h + 1) / 2))
			throw ValueError("Texture.update_nv: a plane is shorter than its pitch times its rows", L);
		if (!SDL_UpdateNVTexture(t, a.has(1) ? &r : nullptr, (const Uint8 *)y.data(), (int)a.i(3), (const Uint8 *)uv.data(), (int)a.i(5)))
			fail("Texture.update_nv", L);
		return Value::None();
	});
	bindAs(m, "SDL_LockTexture", {{"texture", "Texture"}, {"rect", "Rect | list | None"}, {"pitch?", "any"}}, "list[int]", "Lock a streaming texture for write-only pixel access: returns the current bytes of the locked area (pitch to @pitch). Write pixels with LockTextureToSurface, or with UpdateTexture after UnlockTexture.", [](Args &a) -> Value {
		auto *t = (SDL_Texture *)ptrOf(a.v(0), K_Texture, L);
		SDL_Rect r;
		if (a.has(1))
			r = Rect_in(a.v(1), "rect", L);
		void *px = nullptr;
		int pitch = 0;
		if (!SDL_LockTexture(t, a.has(1) ? &r : nullptr, &px, &pitch))
			fail("Texture.lock", L);
		if (2 < a.size())
			writeBack(a.v(2), Value::Int(pitch));
		return bytesOut(px, (size_t)pitch * (a.has(1) ? r.h : t->h));
	});
	bindAs(m, "SDL_LockTextureToSurface", {{"texture", "Texture"}, {"rect", "Rect | list | None"}, {"surface?", "any"}}, "Surface", "Lock a streaming texture as a surface for writing (WriteSurfacePixel, FillSurfaceRect, BlitSurface...); valid until UnlockTexture. Returned, and written to @surface when given.", [](Args &a) -> Value {
		auto *t = (SDL_Texture *)ptrOf(a.v(0), K_Texture, L);
		SDL_Rect r;
		if (a.has(1))
			r = Rect_in(a.v(1), "rect", L);
		SDL_Surface *s = nullptr;
		if (!SDL_LockTextureToSurface(t, a.has(1) ? &r : nullptr, &s))
			fail("Texture.lock_to_surface", L);
		Value v = borrow(K_Surface, s, handleOf(a.v(0), K_Texture, L));
		if (2 < a.size())
			writeBack(a.v(2), v);
		return v;
	});
	bindAs(m, "SDL_RenderGeometryRaw", {{"renderer", "Renderer"}, {"texture", "Texture | None"}, {"xy", "list[float]"}, {"color", "list[FColor] | list"}, {"uv", "list[float] | None"}, {"indices", "list[int] | None"}}, "None", "Render a list of triangles from separate arrays: xy (2 floats per vertex), one FColor per vertex, uv (2 floats per vertex, or None), indices (or None).", [](Args &a) -> Value {
		std::vector<float> xy = floatsOf(a.v(2), "xy", L);
		if (xy.size() % 2)
			throw ValueError("Renderer.draw_geometry_raw: xy holds 2 floats per vertex", L);
		int n = (int)(xy.size() / 2);
		std::vector<SDL_FColor> col;
		for (const auto &e : listOf(a.v(3), "color", L))
			col.push_back(FColor_in(e, "color", L));
		if ((int)col.size() != n)
			throw ValueError("Renderer.draw_geometry_raw: give one color per vertex", L);
		std::vector<float> uv;
		if (a.has(4)) {
			uv = floatsOf(a.v(4), "uv", L);
			if ((int)uv.size() != 2 * n)
				throw ValueError("Renderer.draw_geometry_raw: uv holds 2 floats per vertex", L);
		}
		std::vector<int> idx;
		if (a.has(5)) {
			idx = intsOf(a.v(5), "indices", L);
			for (int k : idx)
				if (k < 0 || k >= n)
					throw ValueError("Renderer.draw_geometry_raw: an index is not a vertex", L);
		}
		if (!SDL_RenderGeometryRaw((SDL_Renderer *)ptrOf(a.v(0), K_Renderer, L), (SDL_Texture *)ptrOrNull(a.v(1), K_Texture, L), xy.data(), 8, col.data(), sizeof(SDL_FColor),
		                           a.has(4) ? uv.data() : nullptr, 8, n, a.has(5) ? idx.data() : nullptr, (int)idx.size(), 4))
			fail("Renderer.draw_geometry_raw", L);
		return Value::None();
	});
	bindAs(m, "SDL_RenderDebugTextFormat", {{"renderer", "Renderer"}, {"x", "float"}, {"y", "float"}, {"text", "str"}}, "None", "Draw debug text (format it in y--).", [](Args &a) -> Value {
		if (!SDL_RenderDebugText((SDL_Renderer *)ptrOf(a.v(0), K_Renderer, L), (float)a.f(1), (float)a.f(2), a.s(3).c_str()))
			fail("Renderer.draw_debug_text_format", L);
		return Value::None();
	});
	bindAs(m, "SDL_CreateWindowAndRenderer", {{"title", "str"}, {"width", "int"}, {"height", "int"}, {"window_flags", "int"}, {"window", "any"}, {"renderer", "any"}}, "None", "Create a window and default renderer: they go to the references @window and @renderer.", [](Args &a) -> Value {
		ensure(SDL_INIT_VIDEO, "Window.with_renderer", L);
		SDL_Window *w = nullptr;
		SDL_Renderer *r = nullptr;
		if (!SDL_CreateWindowAndRenderer(a.s(0).c_str(), (int)a.i(1), (int)a.i(2), (SDL_WindowFlags)a.i(3), &w, &r))
			fail("Window.with_renderer", L);
		Value wv = own(K_Window, w);
		Value rv = own(K_Renderer, r, {handleOf(wv, K_Window, L)});
		writeBack(a.v(4), wv);
		writeBack(a.v(5), rv);
		return Value::None();
	});
	bindAs(m, "SDL_GetWindowICCProfile", {{"window", "Window"}}, "list[int]", "Get the raw ICC profile data for the screen the window is currently on.", [](Args &a) -> Value {
		size_t n = 0;
		void *p = SDL_GetWindowICCProfile((SDL_Window *)ptrOf(a.v(0), K_Window, L), &n);
		if (!p)
			fail("Window.icc_profile", L);
		Value r = bytesOut(p, n);
		SDL_free(p);
		return r;
	});
	bindAs(m, "SDL_GetWindows", {}, "list[Window]", "Get a list of valid windows.", [](Args &a) -> Value {
		ensure(SDL_INIT_VIDEO, "Window.all", L);
		int n = 0;
		SDL_Window **p = SDL_GetWindows(&n);
		if (!p)
			fail("Window.all", L);
		std::vector<Value> out;
		for (int k = 0; k < n; k++)
			out.push_back(borrow(K_Window, p[k]));
		SDL_free(p);
		return Value::List(out);
	});
	bindAs(m, "SDL_GetKeyboardState", {}, "list[bool]", "Get a snapshot of the current state of the keyboard, indexed by SCANCODE_* values.", [](Args &a) -> Value {
		ensure(SDL_INIT_VIDEO, "Keyboard.state", L);
		int n = 0;
		const bool *s = SDL_GetKeyboardState(&n);
		std::vector<Value> out;
		for (int k = 0; k < n; k++)
			out.push_back(Value::Bool(s[k]));
		return Value::List(out);
	});
	bindAs(m, "SDL_GUIDToString", {{"guid", "GUID | list"}}, "str", "Get an ASCII string representation for a given GUID.", [](Args &a) -> Value {
		char buf[33];
		SDL_GUIDToString(GUID_in(a.v(0), "guid", L), buf, sizeof buf);
		return Value::String(buf);
	});
	bindAs(m, "SDL_ReadStorageFile", {{"storage", "Storage"}, {"path", "str"}}, "list[int]", "Synchronously read a file from a storage container.", [](Args &a) -> Value {
		auto *s = (SDL_Storage *)ptrOf(a.v(0), K_Storage, L);
		Uint64 n = 0;
		if (!SDL_GetStorageFileSize(s, a.s(1).c_str(), &n))
			fail("Storage.read_file", L);
		std::string buf((size_t)n, '\0');
		if (n && !SDL_ReadStorageFile(s, a.s(1).c_str(), buf.data(), n))
			fail("Storage.read_file", L);
		return bytesValue(buf);
	});
	bindAs(m, "SDL_ReadProcess", {{"process", "Process"}, {"exitcode?", "any"}}, "list[int]", "Read all the output from a process (created with pipe_stdio); the exit code goes to @exitcode.", [](Args &a) -> Value {
		size_t n = 0;
		int code = 0;
		void *p = SDL_ReadProcess((SDL_Process *)ptrOf(a.v(0), K_Process, L), &n, &code);
		if (!p)
			fail("Process.read", L);
		Value r = bytesOut(p, n);
		SDL_free(p);
		if (1 < a.size())
			writeBack(a.v(1), Value::Int(code));
		return r;
	});
	bindAs(m, "SDL_CreateCursor", {{"data", "list[int] | str"}, {"mask", "list[int] | str"}, {"w", "int"}, {"h", "int"}, {"hot_x", "int"}, {"hot_y", "int"}}, "Cursor", "Create a cursor using the specified bitmap data and mask (in MSB format; w a multiple of 8).", [](Args &a) -> Value {
		ensure(SDL_INIT_VIDEO, "SDL.Cursor", L);
		std::string d = bytesArg(a.v(0), "data", L), mk = bytesArg(a.v(1), "mask", L);
		size_t need = (size_t)(a.i(2) / 8) * a.i(3);
		if (a.i(2) % 8 || d.size() < need || mk.size() < need)
			throw ValueError("SDL.Cursor: w must be a multiple of 8 and data and mask hold w / 8 * h bytes", L);
		SDL_Cursor *c = SDL_CreateCursor((const Uint8 *)d.data(), (const Uint8 *)mk.data(), (int)a.i(2), (int)a.i(3), (int)a.i(4), (int)a.i(5));
		if (!c)
			fail("SDL.Cursor", L);
		return own(K_Cursor, c);
	});
	bindAs(m, "SDL_GetTrayEntries", {{"menu", "TrayMenu"}}, "list[TrayEntry]", "Return a list of entries in the menu, in order.", [](Args &a) -> Value {
		int n = 0;
		const SDL_TrayEntry **p = SDL_GetTrayEntries((SDL_TrayMenu *)ptrOf(a.v(0), K_TrayMenu, L), &n);
		std::vector<Value> out;
		for (int k = 0; p && k < n; k++)
			out.push_back(borrow(K_TrayEntry, const_cast<SDL_TrayEntry *>(p[k]), handleOf(a.v(0), K_TrayMenu, L)));
		return Value::List(out);
	});

	// ----------------------------------------------------------------------------------------------- HID
	Class &HI = m.cls("HidDeviceInfo", "Information about a HID device: path, vendor_id, product_id, serial_number, release_number, manufacturer_string, product_string, usage_page, usage, interface_number, interface_class, interface_subclass, interface_protocol, bus_type.");
	HidDeviceInfo_cls = &HI;
	for (const char *f : {"path", "serial_number", "manufacturer_string", "product_string"}) HI.property(f, "str", "");
	for (const char *f : {"vendor_id", "product_id", "release_number", "usage_page", "usage", "interface_number", "interface_class", "interface_subclass", "interface_protocol", "bus_type"}) HI.property(f, "int", "");
	bindAs(m, "SDL_hid_enumerate", {{"vendor_id", "int"}, {"product_id", "int"}}, "list[HidDeviceInfo]", "Enumerate the HID devices (0 matches any vendor or product).", [](Args &a) -> Value {
		SDL_hid_device_info *d = SDL_hid_enumerate((unsigned short)a.i(0), (unsigned short)a.i(1));
		std::vector<Value> out;
		for (auto *p = d; p; p = p->next)
			out.push_back(hidInfo(p));
		SDL_hid_free_enumeration(d);
		return Value::List(out);
	});
	bindAs(m, "SDL_hid_get_device_info", {{"dev", "HidDevice"}}, "HidDeviceInfo", "Get the device info from a HID device.", [](Args &a) -> Value {
		SDL_hid_device_info *d = SDL_hid_get_device_info((SDL_hid_device *)ptrOf(a.v(0), K_HidDevice, L));
		if (!d)
			fail("HidDevice.device_info", L);
		return hidInfo(d);
	});
	bindAs(m, "SDL_hid_open", {{"vendor_id", "int"}, {"product_id", "int"}, {"serial_number", "str | None"}}, "HidDevice", "Open a HID device using a Vendor ID, Product ID and optionally a serial number.", [](Args &a) -> Value {
		std::wstring sn = a.has(2) ? toWide(a.s(2)) : std::wstring();
		SDL_hid_device *d = SDL_hid_open((unsigned short)a.i(0), (unsigned short)a.i(1), a.has(2) ? sn.c_str() : nullptr);
		if (!d)
			fail("SDL.HidDevice", L);
		return own(K_HidDevice, d);
	});
	auto hidRead = [&m](const char *name, const char *doc, int (*f)(SDL_hid_device *, unsigned char *, size_t), bool reportId) {
		std::vector<Param> ps = {{"dev", "HidDevice"}};
		if (reportId)
			ps.push_back({"report_id", "int"});
		ps.push_back({"length", "int"});
		bindAs(m, std::string("SDL_") + name, ps, "list[int]", doc, [name, f, reportId](Args &a) -> Value {
			size_t li = reportId ? 2 : 1;
			if (a.i(li) < 1 || a.i(li) > 1 << 20)
				throw ValueError(std::string(name) + ": length must be from 1 to 1048576", L);
			std::string buf((size_t)a.i(li), '\0');
			if (reportId)
				buf[0] = (char)a.i(1);
			int n = f((SDL_hid_device *)ptrOf(a.v(0), K_HidDevice, L), (unsigned char *)buf.data(), buf.size());
			if (n < 0)
				fail(name, L);
			return bytesOut(buf.data(), n);
		});
	};
	hidRead("hid_read", "Read an Input report from a HID device (blocking unless hid_set_nonblocking): up to length bytes; empty when nothing came.", SDL_hid_read, false);
	hidRead("hid_get_feature_report", "Get a feature report from a HID device: the first byte of the result is the report id.", SDL_hid_get_feature_report, true);
	hidRead("hid_get_input_report", "Get an input report from a HID device: the first byte of the result is the report id.", SDL_hid_get_input_report, true);
	hidRead("hid_get_report_descriptor", "Get a report descriptor from a HID device (up to length bytes).", SDL_hid_get_report_descriptor, false);
	bindAs(m, "SDL_hid_read_timeout", {{"dev", "HidDevice"}, {"length", "int"}, {"milliseconds", "int"}}, "list[int]", "Read an Input report from a HID device with timeout (-1 waits forever).", [](Args &a) -> Value {
		if (a.i(1) < 1 || a.i(1) > 1 << 20)
			throw ValueError("HidDevice.read_timeout: length must be from 1 to 1048576", L);
		std::string buf((size_t)a.i(1), '\0');
		int n = SDL_hid_read_timeout((SDL_hid_device *)ptrOf(a.v(0), K_HidDevice, L), (unsigned char *)buf.data(), buf.size(), (int)a.i(2));
		if (n < 0)
			fail("HidDevice.read_timeout", L);
		return bytesOut(buf.data(), n);
	});
	auto hidStr = [&m](const char *name, const char *doc, int (*f)(SDL_hid_device *, wchar_t *, size_t)) {
		bindAs(m, std::string("SDL_") + name, {{"dev", "HidDevice"}}, "str", doc, [name, f](Args &a) -> Value {
			wchar_t buf[256] = {0};
			if (f((SDL_hid_device *)ptrOf(a.v(0), K_HidDevice, L), buf, 255) < 0)
				fail(name, L);
			return Value::String(wide(buf));
		});
	};
	hidStr("hid_get_manufacturer_string", "Get The Manufacturer String from a HID device.", SDL_hid_get_manufacturer_string);
	hidStr("hid_get_product_string", "Get The Product String from a HID device.", SDL_hid_get_product_string);
	hidStr("hid_get_serial_number_string", "Get The Serial Number String from a HID device.", SDL_hid_get_serial_number_string);
	bindAs(m, "SDL_hid_get_indexed_string", {{"dev", "HidDevice"}, {"string_index", "int"}}, "str", "Get a string from a HID device, based on its string index.", [](Args &a) -> Value {
		wchar_t buf[256] = {0};
		if (SDL_hid_get_indexed_string((SDL_hid_device *)ptrOf(a.v(0), K_HidDevice, L), (int)a.i(1), buf, 255) < 0)
			fail("HidDevice.indexed_string", L);
		return Value::String(wide(buf));
	});

	// -------------------------------------------------------------------------------------------- async I/O
	Class &AO = m.cls("AsyncIOOutcome", "The result of an asynchronous I/O task: asyncio, type (ASYNCIO_TASK_*), result (ASYNCIO_*), buffer (the bytes read, or None), offset, bytes_requested, bytes_transferred, userdata.");
	AsyncIOOutcome_cls = &AO;
	for (const char *f : {"type", "result", "offset", "bytes_requested", "bytes_transferred"}) AO.property(f, "int", "");
	bindAs(m, "SDL_ReadAsyncIO", {{"asyncio", "AsyncIO"}, {"offset", "int"}, {"size", "int"}, {"queue", "AsyncIOQueue"}, {"userdata?", "any"}}, "None", "Start an async read of size bytes at offset; the bytes come in the outcome's buffer.", [](Args &a) -> Value {
		if (a.i(1) < 0 || a.i(2) < 0 || a.i(2) > (1LL << 31))
			throw ValueError("AsyncIO.read: offset and size must not be negative (size at most 2 GiB)", L);
		void *key = newTask(a.has(4) ? a.v(4) : Value::None(), handleOf(a.v(0), K_AsyncIO, L), (size_t)a.i(2));
		if (!SDL_ReadAsyncIO((SDL_AsyncIO *)ptrOf(a.v(0), K_AsyncIO, L), tasks()[key]->buffer.data(), (Uint64)a.i(1), (Uint64)a.i(2), (SDL_AsyncIOQueue *)ptrOf(a.v(3), K_AsyncIOQueue, L), key)) {
			tasks().erase(key);
			fail("AsyncIO.read", L);
		}
		return Value::None();
	});
	bindAs(m, "SDL_WriteAsyncIO", {{"asyncio", "AsyncIO"}, {"data", "list[int] | str"}, {"offset", "int"}, {"queue", "AsyncIOQueue"}, {"userdata?", "any"}}, "None", "Start an async write of the bytes at offset.", [](Args &a) -> Value {
		std::string d = bytesArg(a.v(1), "data", L);
		void *key = newTask(a.has(4) ? a.v(4) : Value::None(), handleOf(a.v(0), K_AsyncIO, L), 0);
		tasks()[key]->buffer = d;
		if (!SDL_WriteAsyncIO((SDL_AsyncIO *)ptrOf(a.v(0), K_AsyncIO, L), tasks()[key]->buffer.data(), (Uint64)a.i(2), (Uint64)d.size(), (SDL_AsyncIOQueue *)ptrOf(a.v(3), K_AsyncIOQueue, L), key)) {
			tasks().erase(key);
			fail("AsyncIO.write", L);
		}
		return Value::None();
	});
	bindAs(m, "SDL_CloseAsyncIO", {{"asyncio", "AsyncIO"}, {"flush", "bool"}, {"queue", "AsyncIOQueue"}, {"userdata?", "any"}}, "None", "Close an async file; the result arrives on the queue. An AsyncIO object never closed this way is closed (with flush) when it goes.", [](Args &a) -> Value {
		void *key = newTask(a.has(3) ? a.v(3) : Value::None(), handleOf(a.v(0), K_AsyncIO, L), 0);
		auto *io = (SDL_AsyncIO *)ptrOf(a.v(0), K_AsyncIO, L);
		released(a.v(0), K_AsyncIO, L);
		if (!SDL_CloseAsyncIO(io, a.b(1), (SDL_AsyncIOQueue *)ptrOf(a.v(2), K_AsyncIOQueue, L), key)) {
			tasks().erase(key);
			fail("AsyncIO.close", L);
		}
		return Value::None();
	});
	bindAs(m, "SDL_GetAsyncIOResult", {{"queue", "AsyncIOQueue"}}, "AsyncIOOutcome | None", "Query an async I/O task queue for completed tasks: the next outcome, or None.", [](Args &a) -> Value {
		SDL_AsyncIOOutcome o;
		if (!SDL_GetAsyncIOResult((SDL_AsyncIOQueue *)ptrOf(a.v(0), K_AsyncIOQueue, L), &o))
			return Value::None();
		return outcomeValue(o);
	});
	bindAs(m, "SDL_WaitAsyncIOResult", {{"queue", "AsyncIOQueue"}, {"timeoutMS", "int"}}, "AsyncIOOutcome | None", "Block until an async I/O task queue has a completed task (-1 waits forever); None on timeout.", [](Args &a) -> Value {
		SDL_AsyncIOOutcome o;
		if (!SDL_WaitAsyncIOResult((SDL_AsyncIOQueue *)ptrOf(a.v(0), K_AsyncIOQueue, L), &o, (Sint32)a.i(1)))
			return Value::None();
		return outcomeValue(o);
	});
	bindAs(m, "SDL_LoadFileAsync", {{"file", "str"}, {"queue", "AsyncIOQueue"}, {"userdata?", "any"}}, "None", "Load all the data from a file path, asynchronously: the bytes come in the outcome's buffer.", [](Args &a) -> Value {
		auto t = std::make_unique<AsyncTask>();
		t->userdata = a.has(2) ? a.v(2) : Value::None();
		t->sdlBuffer = true;
		void *key = t.get();
		if (!SDL_LoadFileAsync(a.s(0).c_str(), (SDL_AsyncIOQueue *)ptrOf(a.v(1), K_AsyncIOQueue, L), key))
			fail("AsyncIOQueue.load_file", L);
		t->sdlBuffer = true;
		tasks()[key] = std::move(t);
		return Value::None();
	});
}

static Value hidInfo(SDL_hid_device_info *d) {
	Value r = newObject(HidDeviceInfo_cls);
	setField(r, "path", str(d->path ? d->path : ""));
	setField(r, "vendor_id", Value::Int(d->vendor_id));
	setField(r, "product_id", Value::Int(d->product_id));
	setField(r, "serial_number", Value::String(wide(d->serial_number)));
	setField(r, "release_number", Value::Int(d->release_number));
	setField(r, "manufacturer_string", Value::String(wide(d->manufacturer_string)));
	setField(r, "product_string", Value::String(wide(d->product_string)));
	setField(r, "usage_page", Value::Int(d->usage_page));
	setField(r, "usage", Value::Int(d->usage));
	setField(r, "interface_number", Value::Int(d->interface_number));
	setField(r, "interface_class", Value::Int(d->interface_class));
	setField(r, "interface_subclass", Value::Int(d->interface_subclass));
	setField(r, "interface_protocol", Value::Int(d->interface_protocol));
	setField(r, "bus_type", Value::Int(d->bus_type));
	return r;
}
} // namespace ysdl
