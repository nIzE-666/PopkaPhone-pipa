#version 440
// Premultiplied-alpha fragment shader for MonolithSurface (avoids light halos on AA edges).
layout(location = 0) in vec4 vColor;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
};

void main() {
    fragColor = vec4(vColor.rgb * vColor.a, vColor.a) * qt_Opacity;
}
