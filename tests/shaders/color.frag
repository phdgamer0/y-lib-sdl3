#version 450
layout(set = 3, binding = 0) uniform U { vec4 color; };
layout(location = 0) out vec4 o;
void main() { o = color; }
