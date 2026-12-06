// SDL for y--: SDL 3.4 as objects: SDL.Window(...), win.create_renderer(), renderer.fill_rect(...), SDL.EventType.QUIT.
#include "src/rt.hpp"

extern "C" void YlangLoadModule(std::shared_ptr<Env> env, const std::vector<std::string> &symbols) {
	using namespace ysdl;
	ymmlib::Module m(env, symbols, "SDL", "SDL 3.4 for y--: windows, 2D rendering, surfaces, events, keyboard, mouse, touch, pens, gamepads, joysticks, haptics, sensors, audio streams and devices, cameras, clipboard, dialogs, message boxes, tray icons, files, storage, processes, HID devices, time, timers, hints, logs and properties. Functions are methods of the objects they act on, with snake_case names; C enums are y-- enums. Objects release what they hold when they go; subsystems start on first use.");
	registerHandles(m);
	registerStructs(m);
	registerObjects(m);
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
