// Calling y-- functions from SDL callbacks: only on the program's thread (see events.cpp).
#pragma once
#include "rt.hpp"
#include <atomic>
#include <functional>
#include <thread>

namespace ysdl {
bool onProgramThread();
intptr_t keepFn(const Value &fn); // keep a y-- function; the id travels as C userdata
Value fnOf(intptr_t id);
void dropFn(intptr_t id);
Value call(const Value &fn, const std::vector<Value> &args);
void post(std::function<void()> f); // run on the program's thread at the next event poll
void runQueued();
} // namespace ysdl
