#version 440
// Per-vertex RGBA shader for MonolithSurface opaque core and 1-2 px AA/highlight rim.
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec4 aColor;
layout(location = 0) out vec4 vColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
};

void main() {
    vColor = aColor;
    gl_Position = qt_Matrix * vec4(aPos, 0.0, 1.0);
}
