// Value helpers shared by every file of the SDL library (the same as in the Raylib library).
#include "rt.hpp"
#include <cstring>

namespace ysdl {
// ------------------------------------------------------------------------------------------------- values
static std::string where(const char *what, const char *field) {
	return field && *field ? std::string(what) + "." + field : std::string(what);
}
double num(const Value &v, const char *what, const char *field, int l, int c) {
	switch (v.type) {
	case ValueType::INT: return (double)v.asInt();
	case ValueType::FLOAT: return v.asFloat();
	case ValueType::BOOL: return v.asBool() ? 1 : 0;
	default: throw TypeError(where(what, field) + " must be a number", l, c);
	}
}
unsigned char byteOf(const Value &v, const char *what, const char *field, int l, int c) {
	double n = num(v, what, field, l, c);
	if (n < 0 || n > 255)
		throw ValueError(where(what, field) + " must be from 0 to 255", l, c);
	return (unsigned char)n;
}
bool truth(const Value &v, const char *what, const char *field, int l, int c) {
	return v.type == ValueType::BOOL ? v.asBool() : num(v, what, field, l, c) != 0;
}
void textInto(char *dst, int n, const Value &v, const char *what, const char *field, int l, int c) {
	if (v.type != ValueType::STRING)
		throw TypeError(where(what, field) + " must be a str", l, c);
	std::string t = v.asString();
	if ((int)t.size() >= n)
		throw ValueError(where(what, field) + " is longer than " + std::to_string(n - 1) + " bytes", l, c);
	memset(dst, 0, n);
	memcpy(dst, t.data(), t.size());
}
template <class T> static void numsIntoT(T *dst, int n, const Value &v, const char *what, const char *field, int l, int c) {
	const auto &xs = listOf(v, what, l, c);
	if ((int)xs.size() != n)
		throw ValueError(where(what, field) + " needs " + std::to_string(n) + " numbers", l, c);
	for (int i = 0; i < n; i++)
		dst[i] = (T)num(xs[i], what, field, l, c);
}
void numsInto(float *dst, int n, const Value &v, const char *what, const char *field, int l, int c) { numsIntoT(dst, n, v, what, field, l, c); }
void numsInto(int *dst, int n, const Value &v, const char *what, const char *field, int l, int c) { numsIntoT(dst, n, v, what, field, l, c); }

Value field(const Value &v, const char *name, const char *what, int l, int c) {
	if (v.type == ValueType::DICT) {
		for (const auto &e : static_cast<DictObject *>(v.ref.get())->items)
			if (e.first.type == ValueType::STRING && e.first.asString() == name)
				return e.second;
		return Value::None();
	}
	if (v.type == ValueType::INSTANCE)
		return fieldOf(v, name);
	throw TypeError(std::string(what) + " must be a dict or an object with its fields", l, c);
}
Value fieldOf(const Value &inst, const char *name) {
	auto *o = static_cast<InstanceObject *>(inst.ref.get());
	auto it = o->fields.find(name);
	return it == o->fields.end() ? Value::None() : it->second;
}
void setField(const Value &inst, const char *name, const Value &v) { static_cast<InstanceObject *>(inst.ref.get())->fields[name] = v; }
Value newObject(Class *cls) { return cls->make(nullptr); }
bool isA(const Value &v, Class *cls) {
	if (v.type != ValueType::INSTANCE)
		return false;
	for (auto *k : static_cast<InstanceObject *>(v.ref.get())->klass->mro)
		if (k == cls->klass.get())
			return true;
	return false;
}
const std::vector<Value> &listOf(const Value &v, const char *what, int l, int c) {
	if (v.type == ValueType::LIST)
		return static_cast<ListObject *>(v.ref.get())->elements;
	if (v.type == ValueType::TUPLE)
		return static_cast<TupleObject *>(v.ref.get())->elements;
	if (v.type == ValueType::VECTOR)
		return static_cast<VectorObject *>(v.ref.get())->elements;
	throw TypeError(std::string(what) + " must be a list", l, c);
}
Value floats(const float *p, size_t n) {
	std::vector<Value> v;
	v.reserve(n);
	for (size_t i = 0; i < n; i++)
		v.push_back(Value::Float(p[i]));
	return Value::List(v);
}
Value ints(const int *p, size_t n) {
	std::vector<Value> v;
	v.reserve(n);
	for (size_t i = 0; i < n; i++)
		v.push_back(Value::Int(p[i]));
	return Value::List(v);
}
std::vector<float> floatsOf(const Value &v, const char *what, int l, int c) {
	std::vector<float> out;
	for (const auto &e : listOf(v, what, l, c))
		out.push_back((float)num(e, what, "", l, c));
	return out;
}
std::vector<int> intsOf(const Value &v, const char *what, int l, int c) {
	std::vector<int> out;
	for (const auto &e : listOf(v, what, l, c)) {
		if (e.type != ValueType::INT)
			throw TypeError(std::string(what) + " must be a list of ints", l, c);
		out.push_back((int)e.asInt());
	}
	return out;
}
// bytes: a str, a list of ints from 0 to 255, or a list with floats in it (every number stored as a 32-bit float)
std::string bytesArg(const Value &v, const char *what, int l, int c) {
	if (v.type == ValueType::STRING)
		return v.asString();
	const auto &e = listOf(v, what, l, c);
	bool anyFloat = false;
	for (const auto &x : e)
		if (x.type == ValueType::FLOAT) {
			anyFloat = true;
			break;
		}
	if (!anyFloat)
		return bytesOf(v, what, l, c);
	std::string out(e.size() * 4, '\0');
	for (size_t i = 0; i < e.size(); i++) {
		float f = (float)num(e[i], what, "", l, c);
		memcpy(&out[i * 4], &f, 4);
	}
	return out;
}
Value strings(char **p, int n) {
	std::vector<Value> v;
	for (int i = 0; i < n; i++)
		v.push_back(Value::String(p[i] ? p[i] : ""));
	return Value::List(v);
}
Value deref(const Value &v) {
	Value x = v;
	while (x.type == ValueType::REFERENCE && x.get_ptr_safe())
		x = *x.get_ptr_safe();
	return x;
}
void writeBack(const Value &v, const Value &result) {
	if (v.type != ValueType::REFERENCE)
		return;
	Value *p = v.get_ptr_safe();
	while (p && p->type == ValueType::REFERENCE && p->get_ptr_safe())
		p = p->get_ptr_safe();
	if (p)
		*p = result;
}

} // namespace ysdl
