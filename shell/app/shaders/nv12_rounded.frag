#version 440
// NV12 video plane with optional G2 superellipse rounded corners (PopkaLink PiP / Freeform).
// When cornerRadiusPx <= 0.0, exits immediately with zero SDF cost (120 fps fullscreen path).
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    mat4 colorMatrix;
    vec2 sizePx;
    float cornerRadiusPx;
};

layout(binding = 1) uniform sampler2D luma;
layout(binding = 2) uniform sampler2D chroma;

void main() {
    vec4 yuv = vec4(texture(luma, qt_TexCoord0).r, texture(chroma, qt_TexCoord0).rg, 1.0);
    vec3 rgb = clamp((colorMatrix * yuv).rgb, 0.0, 1.0);
    if (cornerRadiusPx <= 0.0) {
        fragColor = vec4(rgb, 1.0) * qt_Opacity;
        return;
    }

    vec2 halfSize = max(sizePx * 0.5, vec2(1.0));
    float r = min(cornerRadiusPx, min(halfSize.x, halfSize.y));
    vec2 p = abs(qt_TexCoord0 * sizePx - halfSize);
    vec2 q = max(p - (halfSize - vec2(r)), vec2(0.0));

    float alpha = 1.0;
    if (q.x > 0.0 && q.y > 0.0) {
        vec2 u = q / max(r, 1.0);
        float g2 = pow(abs(u.x), 5.0) + pow(abs(u.y), 5.0);
        float gradLen = 5.0 * sqrt(pow(u.x, 8.0) + pow(u.y, 8.0));
        float distPx = (g2 - 1.0) * r / max(gradLen, 1e-4);
        alpha = clamp(0.5 - distPx, 0.0, 1.0);
    }

    fragColor = vec4(rgb * alpha, alpha) * qt_Opacity;
}
