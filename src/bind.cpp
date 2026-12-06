// Puts every binding where the y-- API wants it: a method of an object, a static function of a class, a constructor
// or a module function (map in src_gen/map.cpp, made from gen/objects.py).
#include "rt.hpp"

namespace ysdl {
static std::map<std::string, Class *> &classes() {
	static auto *m = new std::map<std::string, Class *>();
	return *m;
}
void addClass(Class *c) { classes()[c->name()] = c; }
Class *classNamed(const std::string &name) {
	auto it = classes().find(name);
	if (it == classes().end())
		throw std::runtime_error("SDL: no class " + name + " for the API map");
	return it->second;
}
static Class *displayCls = nullptr;
static Value displayOf(const Value &id) {
	if (id.type != ValueType::INT || id.asInt() == 0)
		return id.type == ValueType::INT ? Value::None() : id;
	Value d = displayCls->make(nullptr);
	setField(d, "id", id);
	return d;
}
static Value wrapDisplays(const Value &r) {
	if (r.type == ValueType::LIST) {
		std::vector<Value> out;
		for (const auto &e : listOf(r, "displays", 0, 0))
			out.push_back(displayOf(e));
		return Value::List(out);
	}
	return displayOf(r);
}
// arguments in C order; a Display object stands for its id
static std::vector<Value> userArgs(Args &a) {
	std::vector<Value> v;
	v.reserve(a.size() + 1);
	for (size_t i = 0; i < a.size(); i++)
		v.push_back(displayCls && isA(a.v(i), displayCls) ? fieldOf(a.v(i), "id") : a.v(i));
	return v;
}
static void *adopt(const Value &made, Args &a, Class *c) {
	if (made.type != ValueType::INSTANCE)
		throw IOError(c->name() + ": nothing was made", a.line, a.col);
	for (const auto &kv : static_cast<InstanceObject *>(made.ref.get())->fields)
		if (kv.first != " handle")
			setField(a.all[0], kv.first.c_str(), kv.second);
	return new std::shared_ptr<Res>(*static_cast<std::shared_ptr<Res> *>(c->handleOf(made, a.line, a.col)));
}

// C parameter names in snake_case: centerX -> center_x, aBpp -> a_bpp, HTTPServer -> http_server, Rmask -> rmask
static std::string snakeName(const std::string &n) {
	auto up = [](char c) { return c >= 'A' && c <= 'Z'; };
	auto lowOrDigit = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
	std::string o;
	size_t i = 0;
	while (i < n.size() && (n[i] == '*' || n[i] == '@')) o += n[i++];
	size_t start = i;
	for (; i < n.size(); i++) {
		char c = n[i];
		if (!up(c)) { o += c; continue; }
		size_t run = 0; // capitals right before this one
		for (size_t k = i; k > start && up(n[k - 1]); k--) run++;
		bool nextLow = i + 1 < n.size() && n[i + 1] >= 'a' && n[i + 1] <= 'z';
		if (i > start && (lowOrDigit(n[i - 1]) || (run >= 2 && nextLow))) o += '_';
		o += (char)(c - 'A' + 'a');
	}
	return o;
}
static std::vector<Param> snakeParams(std::vector<Param> ps) {
	for (auto &p : ps) p.name = snakeName(p.name);
	return ps;
}

void bindAs(Module &m, const std::string &cname, std::vector<Param> params, const std::string &ret, const std::string &doc, Impl impl) {
	// a Display object is accepted wherever a display id is
	for (auto &p : params)
		if (p.type == "int" && (p.name.find("display") != std::string::npos || p.name == "displayID"))
			p.type = "Display | int";
	params = snakeParams(params);
	auto it = apiMap().find(cname);
	if (it == apiMap().end()) {
		m.fn(cname.substr(0, 4) == "SDL_" ? cname.substr(4) : cname, params, ret, doc, impl);
		return;
	}
	const MapEntry &e = it->second;
	std::string kind = e.kind, d = doc + " [SDL: " + cname + "]";
	bool wrap = e.display;
	auto call = [impl, wrap](Args &b) { Value r = impl(b); return wrap ? wrapDisplays(r) : r; };
	if (kind == "module")
		m.fn(e.name, params, ret, d, [call](Args &a) { std::vector<Value> v = userArgs(a); Args b{v, 0, a.line, a.col, a.cls}; return call(b); });
	else if (kind == "static")
		classNamed(e.owner)->staticFn(e.name, params, ret, d, [call](Args &a) { std::vector<Value> v = userArgs(a); Args b{v, 0, a.line, a.col, a.cls}; return call(b); });
	else if (kind == "method") {
		Class *c = classNamed(e.owner);
		int s = e.self;
		std::vector<Param> ps = params;
		if (s >= 0 && s < (int)ps.size())
			ps.erase(ps.begin() + s);
		bool byId = std::string(e.owner) == "Display";
		c->method(e.name, ps, ret, d, [call, s, byId](Args &a) {
			std::vector<Value> v = userArgs(a);
			if (s >= 0)
				v.insert(v.begin() + std::min((size_t)s, v.size()), byId ? fieldOf(a.all[0], "id") : a.all[0]);
			Args b{v, 0, a.line, a.col, a.cls};
			return call(b);
		});
	} else if (kind == "ctor") {
		Class *c = classNamed(e.owner);
		c->ctor(params, d, [impl, c](Args &a) -> void * {
			std::vector<Value> v = userArgs(a);
			Args b{v, 0, a.line, a.col, a.cls};
			return adopt(impl(b), a, c);
		});
	} else
		m.fn(cname, params, ret, doc, impl);
}

void registerObjects(Module &m) {
	for (int k = 0; k < K_COUNT; k++)
		addClass(kindClass[k]);
	auto ns = [&m](const char *name, const char *doc) { addClass(&m.cls(name, doc)); };
	ns("Keyboard", "The keyboard: Keyboard.state(), Keyboard.mod_state(), Keyboard.key_name(key), Keyboard.all().");
	ns("Mouse", "The mouse: Mouse.state(@x, @y), Mouse.global_state(...), Mouse.show_cursor(), Mouse.all().");
	ns("Touch", "Touch devices: Touch.devices(), Touch.fingers(id).");
	ns("Pen", "Pens: Pen.device_type(id).");
	ns("Clipboard", "The clipboard: Clipboard.set_text(t), Clipboard.text(), Clipboard.set_data({mime: bytes}).");
	ns("Hint", "Hints: Hint.set(Hint.VIDEO_DRIVER, \"x11\"), Hint.get(name); the hint names are its constants.");
	ns("Log", "Logging: Log.info(category, text), Log.warn(...), Log.set_priorities(priority), Log.set_output_function(fn).");
	Class &D = m.cls("Display", "A display by id: Display.primary(), Display.all(); display.name(), display.bounds(rect), display.current_mode().");
	addClass(&D);
	displayCls = &D;
	D.ctor({{"id", "int"}}, "The display with this id (from Display.all() or Display.primary()).", [](Args &a) -> void * {
		setField(a.all[0], "id", Value::Int(a.i(0)));
		return nullptr;
	});
	D.method("__to_string__", {}, "str", "Display(id)", [](Args &a) { return Value::String("Display(" + std::to_string(fieldOf(a.all[0], "id").asInt()) + ")"); });
	D.method("__equals__", {{"other", "any"}}, "bool", "Same display.", [](Args &a) {
		const Value &o = a.v(0);
		long long id = fieldOf(a.all[0], "id").asInt();
		return Value::Bool((o.type == ValueType::INT && o.asInt() == id) || (o.type == ValueType::INSTANCE && fieldOf(o, "id").type == ValueType::INT && fieldOf(o, "id").asInt() == id));
	});
}
} // namespace ysdl
