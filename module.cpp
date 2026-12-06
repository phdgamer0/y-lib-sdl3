// SDL for y--: SDL 3.4 under SDL's names without the SDL_ prefix (SDL.CreateWindow, SDL.INIT_VIDEO, SDL.K_a).
#include "src/rt.hpp"

extern "C" void YlangLoadModule(std::shared_ptr<Env> env, const std::vector<std::string> &symbols) {
	using namespace ysdl;
	ymmlib::Module m(env, symbols, "SDL", "SDL 3.4 for y--: windows, 2D rendering, surfaces, events, keyboard, mouse, touch, pens, gamepads, joysticks, haptics, sensors, audio streams and devices, cameras, clipboard, dialogs, message boxes, tray icons, files, storage, processes, HID devices, time, timers, hints, logs and properties. Names are SDL's without the SDL_ prefix. Objects release what they hold when they go; subsystems start on first use.");
	registerHandles(m);
	registerStructs(m);
	registerConstants(m);
	registerGenerated0(m);
	registerGenerated1(m);
	registerGenerated2(m);
	registerGenerated3(m);
	registerEvents(m);
	registerData(m);
	registerUi(m);
	registerGpuStructs(m);
	registerGpu(m);
	registerSpecial(m);
	m.finish();
}
