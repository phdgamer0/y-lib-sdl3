// Dialogs, message boxes, tray callbacks, enumerations, haptic effects, virtual joysticks, processes, animated
// cursors, clipboard data and gamepad bindings: the functions whose C structs hold pointers or callbacks.
#include "callbacks.hpp"
#include <cstring>

namespace ysdl {
#define L a.line, a.col
// a dict (or an object with fields) read field by field
struct Fields {
	Value v;
	const char *what;
	int l, c;
	Value get(const char *k) const {
		if (v.type == ValueType::DICT) {
			for (const auto &e : static_cast<DictObject *>(v.ref.get())->items)
				if (e.first.type == ValueType::STRING && e.first.asString() == k)
					return e.second;
			return Value::None();
		}
		if (v.type == ValueType::INSTANCE)
			return fieldOf(v, k);
		throw TypeError(std::string(what) + " must be a dict", l, c);
	}
	long long i(const char *k, long long def = 0) const {
		Value x = get(k);
		if (x.type == ValueType::LIST || x.type == ValueType::TUPLE) // flags as a list of members
			return flagsOf(x, std::string(what) + "." + k, l, c);
		return x.type == ValueType::NONE ? def : (long long)num(x, what, k, l, c);
	}
	double f(const char *k, double def = 0) const {
		Value x = get(k);
		return x.type == ValueType::NONE ? def : num(x, what, k, l, c);
	}
	std::string s(const char *k, const std::string &def = "") const {
		Value x = get(k);
		return x.type == ValueType::STRING ? x.asString() : def;
	}
	template <class T, size_t N> void arr(const char *k, T (&out)[N]) const {
		Value x = get(k);
		if (x.type == ValueType::NONE)
			return;
		const auto &e = listOf(x, k, l, c);
		if (e.size() != N)
			throw ValueError(std::string(what) + "." + k + " needs " + std::to_string(N) + " numbers", l, c);
		for (size_t n = 0; n < N; n++)
			out[n] = (T)num(e[n], what, k, l, c);
	}
};

// ----------------------------------------------------------------------------------------------- dialogs
static void SDLCALL dialogCb(void *ud, const char *const *filelist, int filter) {
	intptr_t id = (intptr_t)ud;
	bool error = filelist == nullptr;
	std::vector<std::string> files;
	std::string err = error ? SDL_GetError() : "";
	for (int k = 0; filelist && filelist[k]; k++)
		files.push_back(filelist[k]);
	post([id, error, files, filter, err] {
		Value fn = fnOf(id);
		dropFn(id);
		if (fn.type == ValueType::NONE)
			return;
		std::vector<Value> fs;
		for (auto &f : files)
			fs.push_back(Value::String(f));
		call(fn, {error ? Value::None() : Value::List(fs), Value::Int(filter), Value::String(err)});
	});
}
struct Filters {
	std::vector<std::string> text;
	std::vector<SDL_DialogFileFilter> f;
	Filters(const Value &v, int l, int c) {
		if (v.type == ValueType::NONE)
			return;
		const auto &e = listOf(v, "filters", l, c);
		text.reserve(e.size() * 2);
		for (const auto &x : e) {
			std::string n, p;
			if (x.type == ValueType::LIST || x.type == ValueType::TUPLE) {
				const auto &pair = listOf(x, "filter", l, c);
				if (pair.size() != 2 || pair[0].type != ValueType::STRING || pair[1].type != ValueType::STRING)
					throw ValueError("a dialog filter is [name, pattern]", l, c);
				n = pair[0].asString(), p = pair[1].asString();
			} else {
				Fields d{x, "filter", l, c};
				n = d.s("name"), p = d.s("pattern");
			}
			text.push_back(n);
			text.push_back(p);
		}
		for (size_t k = 0; k < text.size(); k += 2)
			f.push_back({text[k].c_str(), text[k + 1].c_str()});
	}
};
static const char *DIALOG_DOC = " callback(filelist, filter, error) runs on the program's thread at the next PollEvent: filelist is a list of paths (empty when canceled) or None on an error.";

// ---------------------------------------------------------------------------------------------- tray
static std::map<SDL_TrayEntry *, intptr_t> trayFns;
static void SDLCALL trayCb(void *ud, SDL_TrayEntry *entry) {
	intptr_t id = (intptr_t)ud;
	auto run = [id, entry] {
		Value fn = fnOf(id);
		if (fn.type != ValueType::NONE)
			call(fn, {borrow(K_TrayEntry, entry)});
	};
	if (onProgramThread())
		run();
	else
		post(run);
}

// ----------------------------------------------------------------------------------------- enumerations
static SDL_EnumerationResult SDLCALL enumDirCb(void *ud, const char *dirname, const char *fname) {
	Value r = call(fnOf((intptr_t)ud), {str(dirname), str(fname)});
	return r.type == ValueType::INT ? (SDL_EnumerationResult)r.asInt() : SDL_ENUM_CONTINUE;
}

// -------------------------------------------------------------------------------------------- haptics
static SDL_HapticDirection direction(const Fields &d) {
	SDL_HapticDirection dir;
	memset(&dir, 0, sizeof dir);
	Value v = d.get("direction");
	if (v.type == ValueType::NONE)
		return dir;
	Fields f{v, "direction", d.l, d.c};
	dir.type = (SDL_HapticDirectionType)f.i("type");
	f.arr("dir", dir.dir);
	return dir;
}
struct Effect {
	SDL_HapticEffect e;
	std::vector<Uint16> custom;
};
static Effect effectOf(const Value &v, int l, int c) {
	Effect out;
	memset(&out.e, 0, sizeof out.e);
	Fields d{v, "HapticEffect", l, c};
	Uint16 t = (Uint16)d.i("type");
	out.e.type = t;
#define COMMON(s) s.type = t, s.direction = direction(d), s.length = (Uint32)d.i("length"), s.delay = (Uint16)d.i("delay"), s.button = (Uint16)d.i("button"), s.interval = (Uint16)d.i("interval")
#define ENVELOPE(s) s.attack_length = (Uint16)d.i("attack_length"), s.attack_level = (Uint16)d.i("attack_level"), s.fade_length = (Uint16)d.i("fade_length"), s.fade_level = (Uint16)d.i("fade_level")
	switch (t) {
	case SDL_HAPTIC_CONSTANT: COMMON(out.e.constant), ENVELOPE(out.e.constant), out.e.constant.level = (Sint16)d.i("level"); break;
	case SDL_HAPTIC_SINE: case SDL_HAPTIC_SQUARE: case SDL_HAPTIC_TRIANGLE: case SDL_HAPTIC_SAWTOOTHUP: case SDL_HAPTIC_SAWTOOTHDOWN:
		COMMON(out.e.periodic), ENVELOPE(out.e.periodic);
		out.e.periodic.period = (Uint16)d.i("period"), out.e.periodic.magnitude = (Sint16)d.i("magnitude"), out.e.periodic.offset = (Sint16)d.i("offset"), out.e.periodic.phase = (Uint16)d.i("phase");
		break;
	case SDL_HAPTIC_SPRING: case SDL_HAPTIC_DAMPER: case SDL_HAPTIC_INERTIA: case SDL_HAPTIC_FRICTION:
		COMMON(out.e.condition);
		d.arr("right_sat", out.e.condition.right_sat), d.arr("left_sat", out.e.condition.left_sat), d.arr("right_coeff", out.e.condition.right_coeff);
		d.arr("left_coeff", out.e.condition.left_coeff), d.arr("deadband", out.e.condition.deadband), d.arr("center", out.e.condition.center);
		break;
	case SDL_HAPTIC_RAMP: COMMON(out.e.ramp), ENVELOPE(out.e.ramp), out.e.ramp.start = (Sint16)d.i("start"), out.e.ramp.end = (Sint16)d.i("end"); break;
	case SDL_HAPTIC_LEFTRIGHT: out.e.leftright.type = t, out.e.leftright.length = (Uint32)d.i("length"), out.e.leftright.large_magnitude = (Uint16)d.i("large_magnitude"), out.e.leftright.small_magnitude = (Uint16)d.i("small_magnitude"); break;
	case SDL_HAPTIC_CUSTOM: {
		COMMON(out.e.custom), ENVELOPE(out.e.custom);
		out.e.custom.channels = (Uint8)d.i("channels", 1), out.e.custom.period = (Uint16)d.i("period");
		for (int x : intsOf(d.get("data"), "HapticEffect.data", l, c))
			out.custom.push_back((Uint16)x);
		if (out.e.custom.channels == 0 || out.custom.size() % out.e.custom.channels)
			throw ValueError("HapticEffect: data must hold samples * channels values", l, c);
		out.e.custom.samples = (Uint16)(out.custom.size() / out.e.custom.channels);
		out.e.custom.data = out.custom.data();
		break;
	}
	default: throw ValueError("HapticEffect: unknown type " + std::to_string(t) + " (use HAPTIC_CONSTANT, HAPTIC_SINE, ...)", l, c);
	}
#undef COMMON
#undef ENVELOPE
	return out;
}
static const char *EFFECT_DOC = " effect: a dict with \"type\" (HAPTIC_CONSTANT, HAPTIC_SINE, HAPTIC_SQUARE, HAPTIC_TRIANGLE, HAPTIC_SAWTOOTHUP, HAPTIC_SAWTOOTHDOWN, HAPTIC_SPRING, HAPTIC_DAMPER, HAPTIC_INERTIA, HAPTIC_FRICTION, HAPTIC_RAMP, HAPTIC_LEFTRIGHT, HAPTIC_CUSTOM) and the fields of that effect's C struct (direction as {\"type\", \"dir\": [3 ints]}, length, delay, level, period, magnitude, ...; condition arrays as lists of 3; custom data as a list of ints).";

// ----------------------------------------------------------------------------------------- clipboard data
static std::map<std::string, std::string> clipData;
static const void *SDLCALL clipDataCb(void *, const char *mime, size_t *size) {
	auto it = clipData.find(mime ? mime : "");
	if (it == clipData.end()) {
		*size = 0;
		return nullptr;
	}
	*size = it->second.size();
	return it->second.data();
}

extern Class *GamepadBinding_cls;

void registerUi(Module &m) {
	bindAs(m, "SDL_ShowOpenFileDialog", {{"callback", "function"}, {"window", "Window | None"}, {"filters", "list | None"}, {"default_location", "str | None"}, {"allow_many", "bool"}}, "None", std::string("Display a dialog that lets the user select a file. filters: a list of [name, pattern] (\"PNG images\", \"png;jpg\").") + DIALOG_DOC, [](Args &a) -> Value {
		ensure(SDL_INIT_VIDEO, "SDL.show_open_file_dialog", L);
		Filters f(a.v(2), L);
		std::string loc = a.has(3) ? a.s(3) : "";
		SDL_ShowOpenFileDialog(dialogCb, (void *)keepFn(a.v(0)), (SDL_Window *)ptrOrNull(a.v(1), K_Window, L), f.f.data(), (int)f.f.size(), a.has(3) ? loc.c_str() : nullptr, a.b(4));
		return Value::None();
	});
	bindAs(m, "SDL_ShowSaveFileDialog", {{"callback", "function"}, {"window", "Window | None"}, {"filters", "list | None"}, {"default_location", "str | None"}}, "None", std::string("Display a dialog that lets the user choose a new or existing file.") + DIALOG_DOC, [](Args &a) -> Value {
		ensure(SDL_INIT_VIDEO, "SDL.show_save_file_dialog", L);
		Filters f(a.v(2), L);
		std::string loc = a.has(3) ? a.s(3) : "";
		SDL_ShowSaveFileDialog(dialogCb, (void *)keepFn(a.v(0)), (SDL_Window *)ptrOrNull(a.v(1), K_Window, L), f.f.data(), (int)f.f.size(), a.has(3) ? loc.c_str() : nullptr);
		return Value::None();
	});
	bindAs(m, "SDL_ShowOpenFolderDialog", {{"callback", "function"}, {"window", "Window | None"}, {"default_location", "str | None"}, {"allow_many", "bool"}}, "None", std::string("Display a dialog that lets the user select a folder.") + DIALOG_DOC, [](Args &a) -> Value {
		ensure(SDL_INIT_VIDEO, "SDL.show_open_folder_dialog", L);
		std::string loc = a.has(2) ? a.s(2) : "";
		SDL_ShowOpenFolderDialog(dialogCb, (void *)keepFn(a.v(0)), (SDL_Window *)ptrOrNull(a.v(1), K_Window, L), a.has(2) ? loc.c_str() : nullptr, a.b(3));
		return Value::None();
	});
	bindAs(m, "SDL_ShowFileDialogWithProperties", {{"type", "int"}, {"callback", "function"}, {"props", "Properties | int"}}, "None", std::string("Create and launch a file dialog with the specified properties (PROP_FILE_DIALOG_*; filters through the properties are not available: use the other dialog functions).") + DIALOG_DOC, [](Args &a) -> Value {
		ensure(SDL_INIT_VIDEO, "SDL.show_file_dialog_with_properties", L);
		SDL_ShowFileDialogWithProperties((SDL_FileDialogType)a.i(0), dialogCb, (void *)keepFn(a.v(1)), idOf(a.v(2), K_Properties, L));
		return Value::None();
	});
	bindAs(m, "SDL_ShowMessageBox", {{"messageboxdata", "dict"}, {"buttonid?", "any"}}, "int", "Create a modal message box: {\"flags\", \"window\", \"title\", \"message\", \"buttons\": [{\"flags\", \"buttonID\", \"text\"}], \"colorScheme\": [5 Colors] (optional)}. Returns the id of the button pressed (also written to @buttonid), -1 when the box was closed.", [](Args &a) -> Value {
		Fields d{a.v(0), "messageboxdata", L};
		std::string title = d.s("title"), msg = d.s("message");
		std::vector<std::string> texts;
		std::vector<SDL_MessageBoxButtonData> buttons;
		Value bs = d.get("buttons");
		if (bs.type != ValueType::NONE) {
			const auto &e = listOf(bs, "buttons", L);
			texts.reserve(e.size());
			for (const auto &b : e) {
				Fields bf{b, "button", L};
				texts.push_back(bf.s("text"));
				buttons.push_back({(SDL_MessageBoxButtonFlags)bf.i("flags"), (int)bf.i("buttonID"), nullptr});
			}
			for (size_t k = 0; k < buttons.size(); k++)
				buttons[k].text = texts[k].c_str();
		}
		SDL_MessageBoxColorScheme scheme;
		Value cs = d.get("colorScheme");
		if (cs.type != ValueType::NONE) {
			const auto &e = listOf(cs, "colorScheme", L);
			if (e.size() != SDL_MESSAGEBOX_COLOR_COUNT)
				throw ValueError("SDL.show_message_box: colorScheme holds 5 colors (background, text, button border, button background, button selected)", L);
			for (int k = 0; k < SDL_MESSAGEBOX_COLOR_COUNT; k++) {
				SDL_Color col = Color_in(e[k], "colorScheme", L);
				scheme.colors[k] = {col.r, col.g, col.b};
			}
		}
		SDL_MessageBoxData data{(SDL_MessageBoxFlags)d.i("flags"), (SDL_Window *)ptrOrNull(d.get("window"), K_Window, L), title.c_str(), msg.c_str(), (int)buttons.size(), buttons.data(), cs.type == ValueType::NONE ? nullptr : &scheme};
		int id = -1;
		if (!SDL_ShowMessageBox(&data, &id))
			fail("SDL.show_message_box", L);
		if (1 < a.size())
			writeBack(a.v(1), Value::Int(id));
		return Value::Int(id);
	});
	bindAs(m, "SDL_SetTrayEntryCallback", {{"entry", "TrayEntry"}, {"callback", "function | None"}}, "None", "Set a callback to be invoked when the entry is selected: callback(entry).", [](Args &a) -> Value {
		auto *e = (SDL_TrayEntry *)ptrOf(a.v(0), K_TrayEntry, L);
		auto it = trayFns.find(e);
		if (it != trayFns.end()) {
			dropFn(it->second);
			trayFns.erase(it);
		}
		intptr_t id = a.has(1) ? keepFn(a.v(1)) : 0;
		if (id)
			trayFns[e] = id;
		SDL_SetTrayEntryCallback(e, id ? trayCb : nullptr, (void *)id);
		return Value::None();
	});
	bindAs(m, "SDL_EnumerateDirectory", {{"path", "str"}, {"callback", "function"}}, "None", "Enumerate a directory through a callback function: callback(dirname, fname) returns ENUM_CONTINUE (or None), ENUM_SUCCESS to stop, or ENUM_FAILURE.", [](Args &a) -> Value {
		intptr_t id = keepFn(a.v(1));
		bool ok = SDL_EnumerateDirectory(a.s(0).c_str(), enumDirCb, (void *)id);
		dropFn(id);
		if (!ok)
			fail("SDL.enumerate_directory", L);
		return Value::None();
	});
	bindAs(m, "SDL_EnumerateStorageDirectory", {{"storage", "Storage"}, {"path", "str | None"}, {"callback", "function"}}, "None", "Enumerate a directory in a storage container through a callback function, as EnumerateDirectory.", [](Args &a) -> Value {
		intptr_t id = keepFn(a.v(2));
		std::string p = a.has(1) ? a.s(1) : "";
		bool ok = SDL_EnumerateStorageDirectory((SDL_Storage *)ptrOf(a.v(0), K_Storage, L), a.has(1) ? p.c_str() : nullptr, enumDirCb, (void *)id);
		dropFn(id);
		if (!ok)
			fail("Storage.enumerate_directory", L);
		return Value::None();
	});
	bindAs(m, "SDL_EnumerateProperties", {{"props", "Properties | int"}, {"callback", "function"}}, "None", "Enumerate the properties contained in a group of properties: callback(props, name).", [](Args &a) -> Value {
		intptr_t id = keepFn(a.v(1));
		bool ok = SDL_EnumerateProperties(idOf(a.v(0), K_Properties, L), [](void *ud, SDL_PropertiesID p, const char *name) { call(fnOf((intptr_t)ud), {Value::Int(p), str(name)}); }, (void *)id);
		dropFn(id);
		if (!ok)
			fail("Properties.enumerate", L);
		return Value::None();
	});
	bindAs(m, "SDL_HapticEffectSupported", {{"haptic", "Haptic"}, {"effect", "dict"}}, "bool", std::string("Check to see if an effect is supported by a haptic device.") + EFFECT_DOC, [](Args &a) -> Value {
		Effect e = effectOf(a.v(1), L);
		return Value::Bool(SDL_HapticEffectSupported((SDL_Haptic *)ptrOf(a.v(0), K_Haptic, L), &e.e));
	});
	bindAs(m, "SDL_CreateHapticEffect", {{"haptic", "Haptic"}, {"effect", "dict"}}, "int", std::string("Create a new haptic effect on a specified device; returns its id.") + EFFECT_DOC, [](Args &a) -> Value {
		Effect e = effectOf(a.v(1), L);
		int id = SDL_CreateHapticEffect((SDL_Haptic *)ptrOf(a.v(0), K_Haptic, L), &e.e);
		if (id < 0)
			fail("Haptic.create_effect", L);
		return Value::Int(id);
	});
	bindAs(m, "SDL_UpdateHapticEffect", {{"haptic", "Haptic"}, {"effect", "int"}, {"data", "dict"}}, "None", std::string("Update the properties of an effect (the type cannot change).") + EFFECT_DOC, [](Args &a) -> Value {
		Effect e = effectOf(a.v(2), L);
		if (!SDL_UpdateHapticEffect((SDL_Haptic *)ptrOf(a.v(0), K_Haptic, L), (SDL_HapticEffectID)a.i(1), &e.e))
			fail("Haptic.update_effect", L);
		return Value::None();
	});
	bindAs(m, "SDL_AttachVirtualJoystick", {{"desc", "dict"}}, "int", "Attach a new virtual joystick: {\"type\" (JOYSTICK_TYPE_*), \"vendor_id\", \"product_id\", \"naxes\", \"nbuttons\", \"nballs\", \"nhats\", \"button_mask\", \"axis_mask\", \"name\", \"touchpads\": [nfingers...], \"sensors\": [[type, rate]...]}. Returns the joystick id; drive it with SetJoystickVirtualAxis and the like, and remove it with DetachVirtualJoystick.", [](Args &a) -> Value {
		ensure(SDL_INIT_JOYSTICK, "Joystick.attach_virtual", L);
		Fields d{a.v(0), "desc", L};
		SDL_VirtualJoystickDesc desc;
		SDL_INIT_INTERFACE(&desc);
		std::string name = d.s("name");
		desc.type = (Uint16)d.i("type", SDL_JOYSTICK_TYPE_GAMEPAD);
		desc.vendor_id = (Uint16)d.i("vendor_id"), desc.product_id = (Uint16)d.i("product_id");
		desc.naxes = (Uint16)d.i("naxes"), desc.nbuttons = (Uint16)d.i("nbuttons"), desc.nballs = (Uint16)d.i("nballs"), desc.nhats = (Uint16)d.i("nhats");
		desc.button_mask = (Uint32)d.i("button_mask"), desc.axis_mask = (Uint32)d.i("axis_mask");
		desc.name = name.empty() ? nullptr : name.c_str();
		std::vector<SDL_VirtualJoystickTouchpadDesc> pads;
		Value tp = d.get("touchpads");
		if (tp.type != ValueType::NONE)
			for (const auto &e : listOf(tp, "touchpads", L)) {
				SDL_VirtualJoystickTouchpadDesc t;
				memset(&t, 0, sizeof t);
				t.nfingers = (Uint16)num(e, "touchpads", "", L);
				pads.push_back(t);
			}
		std::vector<SDL_VirtualJoystickSensorDesc> sens;
		Value sv = d.get("sensors");
		if (sv.type != ValueType::NONE)
			for (const auto &e : listOf(sv, "sensors", L)) {
				const auto &p = listOf(e, "sensor", L);
				if (p.size() != 2)
					throw ValueError("Joystick.attach_virtual: a sensor is [type, rate]", L);
				sens.push_back({(SDL_SensorType)num(p[0], "sensor", "type", L), (float)num(p[1], "sensor", "rate", L)});
			}
		desc.ntouchpads = (Uint16)pads.size(), desc.touchpads = pads.empty() ? nullptr : pads.data();
		desc.nsensors = (Uint16)sens.size(), desc.sensors = sens.empty() ? nullptr : sens.data();
		SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
		if (!id)
			fail("Joystick.attach_virtual", L);
		return Value::Int(id);
	});
	bindAs(m, "SDL_CreateProcess", {{"args", "list[str]"}, {"pipe_stdio", "bool"}}, "Process", "Create a new process: args[0] is the program. With pipe_stdio, read its output with ReadProcess or GetProcessOutput.", [](Args &a) -> Value {
		std::vector<std::string> s;
		for (const auto &e : listOf(a.v(0), "args", L)) {
			if (e.type != ValueType::STRING)
				throw TypeError("SDL.Process: args is a list of str", L);
			s.push_back(e.asString());
		}
		if (s.empty())
			throw ValueError("SDL.Process: give at least the program", L);
		std::vector<const char *> p;
		for (auto &x : s)
			p.push_back(x.c_str());
		p.push_back(nullptr);
		SDL_Process *pr = SDL_CreateProcess(p.data(), a.b(1));
		if (!pr)
			fail("SDL.Process", L);
		return own(K_Process, pr);
	});
	bindAs(m, "SDL_CreateAnimatedCursor", {{"frames", "list"}, {"hot_x", "int"}, {"hot_y", "int"}}, "Cursor", "Create an animated color cursor: frames is a list of [surface, duration in ms].", [](Args &a) -> Value {
		ensure(SDL_INIT_VIDEO, "Cursor.animated", L);
		std::vector<SDL_CursorFrameInfo> fr;
		for (const auto &e : listOf(a.v(0), "frames", L)) {
			const auto &p = listOf(e, "frame", L);
			if (p.size() != 2)
				throw ValueError("Cursor.animated: a frame is [surface, duration]", L);
			fr.push_back({(SDL_Surface *)ptrOf(p[0], K_Surface, L), (Uint32)num(p[1], "frame", "duration", L)});
		}
		SDL_Cursor *c = SDL_CreateAnimatedCursor(fr.data(), (int)fr.size(), (int)a.i(1), (int)a.i(2));
		if (!c)
			fail("Cursor.animated", L);
		return own(K_Cursor, c);
	});
	bindAs(m, "SDL_SetClipboardData", {{"data", "dict | None"}}, "None", "Offer clipboard data: a dict from mime type to bytes or str (the data is kept until the clipboard changes). None clears the clipboard.", [](Args &a) -> Value {
		ensure(SDL_INIT_VIDEO, "Clipboard.set_data", L);
		if (!a.has(0)) {
			if (!SDL_ClearClipboardData())
				fail("Clipboard.set_data", L);
			clipData.clear();
			return Value::None();
		}
		std::map<std::string, std::string> fresh;
		for (const auto &e : static_cast<DictObject *>(a.v(0).ref.get())->items) {
			if (e.first.type != ValueType::STRING)
				throw TypeError("Clipboard.set_data: keys are mime types (str)", L);
			fresh[e.first.asString()] = bytesArg(e.second, "clipboard data", L);
		}
		clipData = fresh;
		std::vector<const char *> mimes;
		for (auto &kv : clipData)
			mimes.push_back(kv.first.c_str());
		if (!SDL_SetClipboardData(clipDataCb, nullptr, nullptr, mimes.data(), mimes.size()))
			fail("Clipboard.set_data", L);
		return Value::None();
	});
	Class &GB = m.cls("GamepadBinding", "One binding of a gamepad mapping: input_type (GAMEPAD_BINDTYPE_*) with input_button, input_axis, input_axis_min, input_axis_max, input_hat, input_hat_mask; output_type with output_button, output_axis, output_axis_min, output_axis_max.");
	GamepadBinding_cls = &GB;
	for (const char *f : {"input_type", "input_button", "input_axis", "input_axis_min", "input_axis_max", "input_hat", "input_hat_mask", "output_type", "output_button", "output_axis", "output_axis_min", "output_axis_max"}) GB.property(f, "int", "");
	bindAs(m, "SDL_GetGamepadBindings", {{"gamepad", "Gamepad"}}, "list[GamepadBinding]", "Get the SDL joystick layer bindings for a gamepad.", [](Args &a) -> Value {
		int n = 0;
		SDL_GamepadBinding **b = SDL_GetGamepadBindings((SDL_Gamepad *)ptrOf(a.v(0), K_Gamepad, L), &n);
		if (!b)
			fail("Gamepad.bindings", L);
		std::vector<Value> out;
		for (int k = 0; k < n; k++) {
			Value r = newObject(GamepadBinding_cls);
			auto &x = *b[k];
			setField(r, "input_type", Value::Int(x.input_type));
			setField(r, "input_button", Value::Int(x.input.button));
			setField(r, "input_axis", Value::Int(x.input.axis.axis));
			setField(r, "input_axis_min", Value::Int(x.input.axis.axis_min));
			setField(r, "input_axis_max", Value::Int(x.input.axis.axis_max));
			setField(r, "input_hat", Value::Int(x.input.hat.hat));
			setField(r, "input_hat_mask", Value::Int(x.input.hat.hat_mask));
			setField(r, "output_type", Value::Int(x.output_type));
			setField(r, "output_button", Value::Int(x.output.button));
			setField(r, "output_axis", Value::Int(x.output.axis.axis));
			setField(r, "output_axis_min", Value::Int(x.output.axis.axis_min));
			setField(r, "output_axis_max", Value::Int(x.output.axis.axis_max));
			out.push_back(r);
		}
		SDL_free(b);
		return Value::List(out);
	});
}
} // namespace ysdl
