// Events, and every callback that SDL may call: y-- code runs only on the program's thread. A callback SDL calls on
// that thread runs at once; one it calls on another thread (timers, dialogs, events pushed by other threads) is queued
// and runs at the next PollEvent, WaitEvent, WaitEventTimeout, PeepEvents or PumpEvents.
#include "callbacks.hpp"
#include <cstring>
#include <mutex>

namespace ysdl {
std::unique_ptr<Caller> caller;
static std::thread::id programThread;
bool onProgramThread() { return std::this_thread::get_id() == programThread; }

// functions kept by id: C callbacks get the id as userdata, never a y-- value
static std::map<intptr_t, Value> &fns() {
	static auto *m = new std::map<intptr_t, Value>();
	return *m;
}
static intptr_t nextId = 1;
intptr_t keepFn(const Value &fn) {
	intptr_t id = nextId++;
	fns()[id] = fn;
	return id;
}
Value fnOf(intptr_t id) {
	auto it = fns().find(id);
	return it == fns().end() ? Value::None() : it->second;
}
void dropFn(intptr_t id) { fns().erase(id); }
Value call(const Value &fn, const std::vector<Value> &args) { return (*caller)(fn, args, 0, 0); }

static std::mutex qmutex;
static std::vector<std::function<void()>> pending;
void post(std::function<void()> f) {
	std::lock_guard<std::mutex> g(qmutex);
	pending.push_back(std::move(f));
}
void runQueued() {
	std::vector<std::function<void()>> now;
	{
		std::lock_guard<std::mutex> g(qmutex);
		now.swap(pending);
	}
	for (auto &f : now)
		f();
}

// ------------------------------------------------------------------------------------------ filters and watches
static intptr_t filterId = 0;
static bool SDLCALL filterCb(void *, SDL_Event *e) {
	if (!onProgramThread() || !filterId)
		return true; // pushed from another thread: kept (y-- code cannot run there)
	Value r = call(fnOf(filterId), {Event_out(*e)});
	return r.type != ValueType::BOOL || r.asBool();
}
static bool SDLCALL watchCb(void *ud, SDL_Event *e) {
	intptr_t id = (intptr_t)ud;
	if (onProgramThread()) {
		call(fnOf(id), {Event_out(*e)});
		return true;
	}
	SDL_Event copy = *e;
	post([id, copy] {
		Value fn = fnOf(id);
		if (fn.type != ValueType::NONE)
			call(fn, {Event_out(copy)});
	});
	return true;
}
static std::map<std::string, intptr_t> watchIds; // by the function object's identity
static std::string fnKey(const Value &fn) { return std::to_string((uintptr_t)fn.ref.get()); }

// ----------------------------------------------------------------------------------------------- timers
struct TimerState {
	intptr_t fn;
	std::atomic<Uint64> interval{0};
	SDL_TimerID id = 0;
};
static std::mutex tmutex;
static std::map<SDL_TimerID, std::weak_ptr<TimerState>> &timers() {
	static auto *m = new std::map<SDL_TimerID, std::weak_ptr<TimerState>>();
	return *m;
}
static void fireTimer(std::weak_ptr<TimerState> w) {
	auto t = w.lock();
	if (!t)
		return;
	Value fn = fnOf(t->fn);
	if (fn.type == ValueType::NONE || t->interval.load() == 0)
		return;
	Value r = call(fn, {Value::Int(t->id), Value::Int((long long)t->interval.load())});
	long long next = r.type == ValueType::INT ? r.asInt() : (long long)t->interval.load();
	if (next <= 0) {
		SDL_RemoveTimer(t->id);
		t->interval = 0;
	} else
		t->interval = (Uint64)next;
}
static std::weak_ptr<TimerState> timerRef(SDL_TimerID id) {
	std::lock_guard<std::mutex> g(tmutex);
	auto it = timers().find(id);
	return it == timers().end() ? std::weak_ptr<TimerState>() : it->second;
}
static Uint32 SDLCALL timerCb(void *ud, SDL_TimerID id, Uint32) {
	auto w = timerRef(id);
	post([w] { fireTimer(w); });
	return (Uint32)((TimerState *)ud)->interval.load();
}
static Uint64 SDLCALL timerNsCb(void *ud, SDL_TimerID id, Uint64) {
	auto w = timerRef(id);
	post([w] { fireTimer(w); });
	return ((TimerState *)ud)->interval.load();
}
// the Timer object: removes the timer and forgets the function when it goes
struct TimerHandle : Res {
	std::shared_ptr<TimerState> t;
	~TimerHandle() override {
		SDL_RemoveTimer(t->id);
		{
			std::lock_guard<std::mutex> g(tmutex);
			timers().erase(t->id);
		}
		dropFn(t->fn);
	}
};

// ------------------------------------------------------------------------------------------------- hints
struct HintWatch {
	std::string name;
	intptr_t fn;
};
static std::vector<std::unique_ptr<HintWatch>> hintWatches;
static void SDLCALL hintCb(void *ud, const char *name, const char *oldValue, const char *newValue) {
	auto *h = (HintWatch *)ud;
	std::string n = name ? name : "";
	Value o = str(oldValue), v = str(newValue);
	intptr_t id = h->fn;
	if (onProgramThread())
		call(fnOf(id), {Value::String(n), o, v});
	else
		post([id, n, o, v] { call(fnOf(id), {Value::String(n), o, v}); });
}

// --------------------------------------------------------------------------------------------------- logs
static intptr_t logFn = 0;
static SDL_LogOutputFunction defaultLog = nullptr;
static void *defaultLogData = nullptr;
static void SDLCALL logCb(void *, int category, SDL_LogPriority priority, const char *message) {
	if (!onProgramThread() || !logFn) {
		if (defaultLog)
			defaultLog(defaultLogData, category, priority, message);
		return;
	}
	call(fnOf(logFn), {Value::Int(category), Value::Int(priority), Value::String(message ? message : "")});
}

// -------------------------------------------------------------------------------------- window hit test etc.
static std::map<SDL_Window *, intptr_t> hitTests;
static SDL_HitTestResult SDLCALL hitTestCb(SDL_Window *win, const SDL_Point *area, void *ud) {
	if (!onProgramThread())
		return SDL_HITTEST_NORMAL;
	Value r = call(fnOf((intptr_t)ud), {borrow(K_Window, win), Point_out(*area)});
	return r.type == ValueType::INT ? (SDL_HitTestResult)r.asInt() : SDL_HITTEST_NORMAL;
}
static intptr_t mouseTransformFn = 0;
static void SDLCALL mouseTransformCb(void *, Uint64 timestamp, SDL_Window *win, SDL_MouseID mouse, float *x, float *y) {
	if (!onProgramThread() || !mouseTransformFn)
		return;
	Value r = call(fnOf(mouseTransformFn), {Value::Int((long long)timestamp), borrow(K_Window, win), Value::Int(mouse), Value::Float(*x), Value::Float(*y)});
	if (r.type == ValueType::LIST) {
		const auto &e = listOf(r, "mouse transform result", 0, 0);
		if (e.size() == 2) {
			*x = (float)num(e[0], "mouse transform result", "", 0, 0);
			*y = (float)num(e[1], "mouse transform result", "", 0, 0);
		}
	}
}

#define L a.line, a.col
static Value eventArg(Args &a, size_t i, SDL_Event &e, bool ok) {
	Value ev = ok ? Event_out(e) : Value::None();
	if (i < a.size() && a.v(i).type == ValueType::REFERENCE)
		writeBack(a.v(i), ev);
	return ev;
}

void registerEvents(Module &m) {
	caller.reset(new Caller(m.caller()));
	programThread = std::this_thread::get_id();
	SDL_GetLogOutputFunction(&defaultLog, &defaultLogData);

	bindAs(m, "SDL_PollEvent", {{"event?", "any"}}, "Event | bool | None", "Poll for currently pending events. With a reference (@e) it fills the variable and returns true when there was an event, as in C; without an argument it returns the Event, or None. Queued callbacks run here.", [](Args &a) -> Value {
		ensure(SDL_INIT_EVENTS, "SDL.poll_event", L);
		runQueued();
		SDL_Event e;
		bool ok = SDL_PollEvent(&e);
		Value ev = eventArg(a, 0, e, ok);
		return a.size() > 0 ? Value::Bool(ok) : ev;
	});
	bindAs(m, "SDL_WaitEvent", {{"event?", "any"}}, "Event | bool", "Wait indefinitely for the next available event (fills @e and returns true, or returns the Event).", [](Args &a) -> Value {
		ensure(SDL_INIT_EVENTS, "SDL.wait_event", L);
		runQueued();
		SDL_Event e;
		if (!SDL_WaitEvent(&e))
			fail("SDL.wait_event", L);
		runQueued();
		Value ev = eventArg(a, 0, e, true);
		return a.size() > 0 ? Value::Bool(true) : ev;
	});
	bindAs(m, "SDL_WaitEventTimeout", {{"event", "any"}, {"timeoutMS", "int"}}, "Event | bool | None", "Wait until the timeout for the next available event: with @e it fills it and returns true or false; with None it returns the Event or None.", [](Args &a) -> Value {
		ensure(SDL_INIT_EVENTS, "SDL.wait_event_timeout", L);
		runQueued();
		SDL_Event e;
		bool ok = SDL_WaitEventTimeout(&e, (Sint32)a.i(1));
		runQueued();
		Value ev = eventArg(a, 0, e, ok);
		return a.v(0).type == ValueType::REFERENCE ? Value::Bool(ok) : ev;
	});
	bindAs(m, "SDL_PumpEvents", {}, "None", "Pump the event loop, gathering events from the input devices. Queued callbacks run here.", [](Args &a) -> Value {
		ensure(SDL_INIT_EVENTS, "SDL.pump_events", L);
		SDL_PumpEvents();
		runQueued();
		return Value::None();
	});
	bindAs(m, "SDL_PushEvent", {{"event", "Event"}}, "bool", "Add an event to the event queue (an Event object: type plus the member for that type). Returns false when the event was filtered.", [](Args &a) -> Value {
		ensure(SDL_INIT_EVENTS, "Event.push", L);
		SDL_Event e = Event_in(a.v(0), L);
		SDL_ClearError();
		bool ok = SDL_PushEvent(&e);
		if (!ok && *SDL_GetError())
			fail("Event.push", L);
		return Value::Bool(ok);
	});
	bindAs(m, "SDL_PeepEvents", {{"events", "list[Event] | None"}, {"numevents", "int"}, {"action", "int"}, {"minType", "int"}, {"maxType", "int"}}, "list[Event]", "Check the event queue for messages: action GETEVENT or PEEKEVENT returns up to numevents events; ADDEVENT adds the given events (and returns them).", [](Args &a) -> Value {
		ensure(SDL_INIT_EVENTS, "SDL.peep_events", L);
		runQueued();
		int n = (int)a.i(1);
		if (n < 0)
			throw ValueError("SDL.peep_events: numevents must not be negative", L);
		std::vector<SDL_Event> evs;
		if (a.i(2) == SDL_ADDEVENT) {
			for (const auto &v : listOf(a.v(0), "events", L))
				evs.push_back(Event_in(v, L));
			n = (int)evs.size();
		} else
			evs.resize(n);
		int got = SDL_PeepEvents(evs.data(), n, (SDL_EventAction)a.i(2), (Uint32)a.i(3), (Uint32)a.i(4));
		if (got < 0)
			fail("SDL.peep_events", L);
		std::vector<Value> out;
		for (int k = 0; k < got; k++)
			out.push_back(Event_out(evs[k]));
		return Value::List(out);
	});
	bindAs(m, "SDL_SetEventFilter", {{"filter", "function | None"}}, "None", "Set up a filter to process all events before they are added to the queue: filter(event) returns true to keep it. Events pushed from other threads are kept without calling it.", [](Args &a) -> Value {
		ensure(SDL_INIT_EVENTS, "SDL.set_event_filter", L);
		if (filterId)
			dropFn(filterId);
		filterId = a.has(0) ? keepFn(a.v(0)) : 0;
		SDL_SetEventFilter(filterId ? filterCb : nullptr, nullptr);
		return Value::None();
	});
	bindAs(m, "SDL_GetEventFilter", {}, "function | None", "Query the current event filter.", [](Args &) -> Value { return filterId ? fnOf(filterId) : Value::None(); });
	bindAs(m, "SDL_AddEventWatch", {{"filter", "function"}}, "None", "Add a callback to be triggered when an event is added to the event queue: filter(event). Events added on other threads reach it at the next PollEvent.", [](Args &a) -> Value {
		ensure(SDL_INIT_EVENTS, "SDL.add_event_watch", L);
		intptr_t id = keepFn(a.v(0));
		watchIds[fnKey(a.v(0))] = id;
		if (!SDL_AddEventWatch(watchCb, (void *)id))
			fail("SDL.add_event_watch", L);
		return Value::None();
	});
	bindAs(m, "SDL_RemoveEventWatch", {{"filter", "function"}}, "None", "Remove an event watch callback added with AddEventWatch.", [](Args &a) -> Value {
		auto it = watchIds.find(fnKey(a.v(0)));
		if (it == watchIds.end())
			return Value::None();
		SDL_RemoveEventWatch(watchCb, (void *)it->second);
		dropFn(it->second);
		watchIds.erase(it);
		return Value::None();
	});
	bindAs(m, "SDL_FilterEvents", {{"filter", "function"}}, "None", "Run a specific filter function on the current event queue, removing any events for which the filter returns false.", [](Args &a) -> Value {
		ensure(SDL_INIT_EVENTS, "SDL.filter_events", L);
		intptr_t id = keepFn(a.v(0));
		SDL_FilterEvents([](void *ud, SDL_Event *e) -> bool {
			Value r = call(fnOf((intptr_t)ud), {Event_out(*e)});
			return r.type != ValueType::BOOL || r.asBool();
		}, (void *)id);
		dropFn(id);
		return Value::None();
	});
	bindAs(m, "SDL_GetWindowFromEvent", {{"event", "Event"}}, "Window | None", "Get window associated with an event.", [](Args &a) -> Value {
		ensure(SDL_INIT_VIDEO, "Event.window", L);
		SDL_Event e = Event_in(a.v(0), L);
		return borrow(K_Window, SDL_GetWindowFromEvent(&e));
	});
	bindAs(m, "SDL_GetEventDescription", {{"event", "Event"}}, "str", "Generate a human-readable description of an event.", [](Args &a) -> Value {
		SDL_Event e = Event_in(a.v(0), L);
		char buf[512];
		SDL_GetEventDescription(&e, buf, sizeof buf);
		return Value::String(buf);
	});
	bindAs(m, "SDL_ConvertEventToRenderCoordinates", {{"renderer", "Renderer"}, {"event", "Event"}}, "None", "Convert the coordinates in an event to render coordinates; the Event object is changed in place.", [](Args &a) -> Value {
		SDL_Event e = Event_in(a.v(1), L);
		if (!SDL_ConvertEventToRenderCoordinates((SDL_Renderer *)ptrOf(a.v(0), K_Renderer, L), &e))
			fail("Renderer.convert_event_coordinates", L);
		Value fresh = Event_out(e);
		for (auto &kv : static_cast<InstanceObject *>(fresh.ref.get())->fields)
			setField(a.v(1), kv.first.c_str(), kv.second);
		return Value::None();
	});

	// timers
	auto addTimer = [](Args &a, bool ns) -> Value {
		if (a.i(0) <= 0)
			throw ValueError("SDL.Timer: the interval must be positive", L);
		auto t = std::make_shared<TimerState>();
		t->fn = keepFn(a.v(1));
		t->interval = (Uint64)a.i(0);
		{
			std::lock_guard<std::mutex> g(tmutex); // the callback cannot look the timer up before it is listed
			t->id = ns ? SDL_AddTimerNS((Uint64)a.i(0), timerNsCb, t.get()) : SDL_AddTimer((Uint32)a.i(0), timerCb, t.get());
			if (t->id)
				timers()[t->id] = t;
		}
		if (!t->id) {
			dropFn(t->fn);
			fail("SDL.Timer", L);
		}
		auto h = std::make_shared<TimerHandle>();
		h->t = t;
		return kindClass[K_Timer]->make(new std::shared_ptr<Res>(h));
	};
	bindAs(m, "SDL_AddTimer", {{"interval", "int"}, {"callback", "function"}}, "Timer", "Call a function at an interval in milliseconds: callback(timerID, interval) returns the next interval, or 0 to stop. It runs on the program's thread at the next PollEvent or PumpEvents. The timer stops when the Timer object goes.", [addTimer](Args &a) { return addTimer(a, false); });
	bindAs(m, "SDL_AddTimerNS", {{"interval", "int"}, {"callback", "function"}}, "Timer", "As AddTimer, with the interval in nanoseconds.", [addTimer](Args &a) { return addTimer(a, true); });

	// hints
	bindAs(m, "SDL_AddHintCallback", {{"name", "str"}, {"callback", "function"}}, "None", "Add a function to watch a particular hint: callback(name, oldValue, newValue). It is called at once with the current value.", [](Args &a) -> Value {
		auto h = std::make_unique<HintWatch>();
		h->name = a.s(0);
		h->fn = keepFn(a.v(1));
		HintWatch *p = h.get();
		hintWatches.push_back(std::move(h));
		if (!SDL_AddHintCallback(p->name.c_str(), hintCb, p))
			fail("Hint.add_callback", L);
		return Value::None();
	});
	bindAs(m, "SDL_RemoveHintCallback", {{"name", "str"}, {"callback", "function"}}, "None", "Remove a function watching a particular hint.", [](Args &a) -> Value {
		for (auto it = hintWatches.begin(); it != hintWatches.end(); ++it)
			if ((*it)->name == a.s(0) && fnOf((*it)->fn).ref.get() == a.v(1).ref.get()) {
				SDL_RemoveHintCallback((*it)->name.c_str(), hintCb, it->get());
				dropFn((*it)->fn);
				hintWatches.erase(it);
				break;
			}
		return Value::None();
	});

	// logs: the message is formatted in y--
	auto logAt = [&m](const char *name, SDL_LogPriority pri, const char *doc) {
		bindAs(m, std::string("SDL_") + name, {{"category", "int"}, {"text", "str"}}, "None", doc, [pri](Args &a) -> Value {
			SDL_LogMessage((int)a.i(0), pri, "%s", a.s(1).c_str());
			return Value::None();
		});
	};
	bindAs(m, "SDL_Log", {{"text", "str"}}, "None", "Log a message with LOG_CATEGORY_APPLICATION and LOG_PRIORITY_INFO.", [](Args &a) -> Value {
		SDL_Log("%s", a.s(0).c_str());
		return Value::None();
	});
	logAt("LogTrace", SDL_LOG_PRIORITY_TRACE, "Log a message with LOG_PRIORITY_TRACE.");
	logAt("LogVerbose", SDL_LOG_PRIORITY_VERBOSE, "Log a message with LOG_PRIORITY_VERBOSE.");
	logAt("LogDebug", SDL_LOG_PRIORITY_DEBUG, "Log a message with LOG_PRIORITY_DEBUG.");
	logAt("LogInfo", SDL_LOG_PRIORITY_INFO, "Log a message with LOG_PRIORITY_INFO.");
	logAt("LogWarn", SDL_LOG_PRIORITY_WARN, "Log a message with LOG_PRIORITY_WARN.");
	logAt("LogError", SDL_LOG_PRIORITY_ERROR, "Log a message with LOG_PRIORITY_ERROR.");
	logAt("LogCritical", SDL_LOG_PRIORITY_CRITICAL, "Log a message with LOG_PRIORITY_CRITICAL.");
	bindAs(m, "SDL_LogMessage", {{"category", "int"}, {"priority", "int"}, {"text", "str"}}, "None", "Log a message with the specified category and priority.", [](Args &a) -> Value {
		SDL_LogMessage((int)a.i(0), (SDL_LogPriority)a.i(1), "%s", a.s(2).c_str());
		return Value::None();
	});
	bindAs(m, "SDL_SetLogOutputFunction", {{"callback", "function | None"}}, "None", "Replace the default log output function: callback(category, priority, message). None restores SDL's. Messages from other threads go to SDL's own output.", [](Args &a) -> Value {
		if (logFn)
			dropFn(logFn);
		logFn = a.has(0) ? keepFn(a.v(0)) : 0;
		if (logFn)
			SDL_SetLogOutputFunction(logCb, nullptr);
		else
			SDL_SetLogOutputFunction(defaultLog, defaultLogData);
		return Value::None();
	});
	bindAs(m, "SDL_GetLogOutputFunction", {}, "function | None", "Get the y-- log output function, or None when SDL's own is in use.", [](Args &) -> Value { return logFn ? fnOf(logFn) : Value::None(); });
	bindAs(m, "SDL_SetError", {{"text", "str"}}, "bool", "Set the SDL error message for the current thread (always returns false, as in C).", [](Args &a) -> Value { return Value::Bool(SDL_SetError("%s", a.s(0).c_str())); });

	// window and mouse callbacks
	bindAs(m, "SDL_SetWindowHitTest", {{"window", "Window"}, {"callback", "function | None"}}, "None", "Provide a callback that decides if a window region has special properties: callback(window, area: Point) returns HITTEST_*.", [](Args &a) -> Value {
		auto *w = (SDL_Window *)ptrOf(a.v(0), K_Window, L);
		auto it = hitTests.find(w);
		if (it != hitTests.end()) {
			dropFn(it->second);
			hitTests.erase(it);
		}
		intptr_t id = a.has(1) ? keepFn(a.v(1)) : 0;
		if (id)
			hitTests[w] = id;
		if (!SDL_SetWindowHitTest(w, id ? hitTestCb : nullptr, (void *)id))
			fail("Window.set_hit_test", L);
		return Value::None();
	});
	bindAs(m, "SDL_SetRelativeMouseTransform", {{"callback", "function | None"}}, "None", "Set a user-defined function by which to transform relative mouse inputs: callback(timestamp, window, mouseID, x, y) returns [x, y].", [](Args &a) -> Value {
		if (mouseTransformFn)
			dropFn(mouseTransformFn);
		mouseTransformFn = a.has(0) ? keepFn(a.v(0)) : 0;
		if (!SDL_SetRelativeMouseTransform(mouseTransformFn ? mouseTransformCb : nullptr, nullptr))
			fail("Mouse.set_relative_transform", L);
		return Value::None();
	});
}
} // namespace ysdl
