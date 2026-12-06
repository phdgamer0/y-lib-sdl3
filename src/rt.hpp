// Runtime shared by the generated bindings (src_gen/) and the hand-written parts (src/).
//
// SDL hands out opaque pointers (SDL_Window *, SDL_Texture *, ...) and a few ids that must be released
// (SDL_AudioDeviceID, SDL_PropertiesID, SDL_TimerID). Each is a y-- object that releases it when the last reference
// goes. An object keeps alive what must outlive it: a texture its renderer, a renderer its window, a menu its tray.
// A pointer SDL returns again (SDL_GetRenderer(window)) gives an object sharing the same handle.
//
// Subsystems start on first use (a window starts video, a gamepad the gamepad subsystem, PollEvent events) and stay up
// until the program ends: no SDL_Init or SDL_Quit is needed.
//
// Plain structs (SDL_Rect, SDL_Color, SDL_AudioSpec, events, ...) are y-- objects with fields.
#pragma once
#include "ymmlib.hpp"
#include <SDL3/SDL.h>
#include <map>
#include <memory>

namespace ysdl {
using namespace ymmlib;

// ------------------------------------------------------------------------------------------------- values
double num(const Value &v, const char *what, const char *field, int l, int c);
unsigned char byteOf(const Value &v, const char *what, const char *field, int l, int c);
bool truth(const Value &v, const char *what, const char *field, int l, int c);
void textInto(char *dst, int n, const Value &v, const char *what, const char *field, int l, int c);
void numsInto(float *dst, int n, const Value &v, const char *what, const char *field, int l, int c);
void numsInto(int *dst, int n, const Value &v, const char *what, const char *field, int l, int c);
Value fieldOf(const Value &inst, const char *name);
void setField(const Value &inst, const char *name, const Value &v);
Value newObject(Class *cls);
bool isA(const Value &v, Class *cls);
const std::vector<Value> &listOf(const Value &v, const char *what, int l, int c);
Value floats(const float *p, size_t n);
Value ints(const int *p, size_t n);
std::vector<float> floatsOf(const Value &v, const char *what, int l, int c);
std::vector<int> intsOf(const Value &v, const char *what, int l, int c);
std::string bytesArg(const Value &v, const char *what, int l, int c);
Value strings(char **p, int n);
Value deref(const Value &v);
void writeBack(const Value &v, const Value &result);
inline Value str(const char *s) { return s ? Value::String(s) : Value::None(); }

// ------------------------------------------------------------------------------------------------ errors
[[noreturn]] void fail(const std::string &fn, int l, int c); // raises IOError with SDL_GetError()
void ensure(Uint32 subsystem, const char *fn, int l, int c);

// ----------------------------------------------------------------------------------------------- handles
struct Res {
	std::vector<std::shared_ptr<void>> deps;
	std::map<std::string, std::shared_ptr<void>> held;
	virtual ~Res() {}
};
enum Kind {
	K_Window, K_Renderer, K_Texture, K_Surface, K_IOStream, K_Gamepad, K_Joystick, K_Haptic, K_Sensor, K_Camera, K_AudioStream,
	K_Cursor, K_Palette, K_Storage, K_Process, K_Tray, K_TrayMenu, K_TrayEntry, K_HidDevice, K_AsyncIO, K_AsyncIOQueue,
	K_AudioDevice, K_Properties, K_Timer, K_GLContext, K_COUNT
};
struct Handle : Res {
	void *p = nullptr;
	int kind = 0;
	bool owned = false;
	~Handle() override;
};
using HandleP = std::shared_ptr<Handle>;
extern Class *kindClass[K_COUNT];
extern const char *kindName[K_COUNT];
// a new object owning p (registered so that SDL returning p again finds it); deps outlive it
Value own(int kind, void *p, std::vector<std::shared_ptr<void>> deps = {});
// an object for a pointer SDL owns or that exists already: the existing one, or a view kept with parent
Value borrow(int kind, void *p, std::shared_ptr<void> parent = nullptr);
HandleP handleOf(const Value &v, int kind, int l, int c);
void *ptrOf(const Value &v, int kind, int l, int c);            // the pointer of an object (raises when closed)
void *ptrOrNull(const Value &v, int kind, int l, int c);        // None gives NULL
inline Uint32 idOf(const Value &v, int kind, int l, int c) {    // an id kind: an object or a plain int
	if (v.type == ValueType::INT)
		return (Uint32)v.asInt();
	return (Uint32)(uintptr_t)ptrOf(v, kind, l, c);
}
void released(const Value &v, int kind, int l, int c); // SDL took the handle (closeio = true): the object lets go
void refreshSurface(const Value &inst);
void hold(const std::string &slot, std::shared_ptr<void> p);

void registerHandles(Module &m);
void registerStructs(Module &m);
void registerConstants(Module &m);
void registerGenerated0(Module &m);
void registerGenerated1(Module &m);
void registerGenerated2(Module &m);
void registerGenerated3(Module &m);
void registerSpecial(Module &m);
void registerEvents(Module &m);
void registerData(Module &m);
void registerUi(Module &m);
} // namespace ysdl

#include "../src_gen/structs.hpp"
