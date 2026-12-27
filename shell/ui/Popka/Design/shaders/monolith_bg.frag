#version 440
// Solaris Monolith background shader for 8-bit IPS LCD (Xiaomi Pad 6, 2880x1800 @ 144 Hz).
// Blending MUST be disabled on the ShaderEffect (blending: false) for maximum Adreno 650 fill-rate.
// Uses pure-float Interleaved Gradient Noise (IGN) +/- 0.5/255 dithering to eliminate 8-bit banding
// and interpolates Night/Day palettes via uThemeMix with zero crossfade FBOs.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 uResolution;
    float uThemeMix;
    vec4 uNightBg;
    vec4 uDayBg;
    vec4 uArcNight;
    vec4 uArcDay;
    vec2 uArcCenter;
    float uArcRadius;
};

// Pure-float Interleaved Gradient Noise (Jimenez 2014): deterministic, zero integer ops, Adreno-friendly.
float ign(vec2 pixelPos) {
    vec3 magic = vec3(0.06711056, 0.00583715, 52.9829189);
    return fract(magic.z * fract(dot(pixelPos, magic.xy)));
}

void main() {
    float mixT = clamp(uThemeMix, 0.0, 1.0);
    vec2 uv = qt_TexCoord0;
    vec2 res = max(uResolution, vec2(1.0));
    float aspect = res.x / res.y;

    // Base vertical depth gradient (slightly deeper at top, warmer/lifted toward bottom).
    vec3 nightBase = mix(uNightBg.rgb * 0.92, uNightBg.rgb * 1.14, clamp(uv.y * 0.85 + 0.10, 0.0, 1.0));
    vec3 dayBase = mix(uDayBg.rgb * 1.015, uDayBg.rgb * 0.965, clamp(uv.y * 0.90, 0.0, 1.0));
    vec3 baseCol = mix(nightBase, dayBase, mixT);

    // Subtle warm solaris glow near top-right & cool counter-glow near bottom-left.
    vec2 warmDelta = vec2((uv.x - 0.78) * aspect, uv.y - 0.16);
    float warmGlow = exp(-dot(warmDelta, warmDelta) * 2.4);
    vec2 coolDelta = vec2((uv.x - 0.18) * aspect, uv.y - 0.86);
    float coolGlow = exp(-dot(coolDelta, coolDelta) * 2.8);

    vec3 warmTint = mix(vec3(0.898, 0.282, 0.149) * 0.095, vec3(0.898, 0.282, 0.149) * 0.055, mixT);
    vec3 coolTint = mix(vec3(0.408, 0.710, 1.000) * 0.065, vec3(0.145, 0.388, 0.922) * 0.038, mixT);

    // Architectural Solaris horizon arc centered near bottom edge (uArcCenter, uArcRadius).
    vec2 arcDelta = vec2((uv.x - uArcCenter.x) * aspect * 0.62, uv.y - uArcCenter.y);
    float arcDist = length(arcDelta);
    float arcFill = smoothstep(uArcRadius * 1.18, uArcRadius * 0.28, arcDist);
    float arcRing = exp(-pow((arcDist - uArcRadius * 0.82) * 18.0, 2.0));

    vec3 arcCol = mix(uArcNight.rgb, uArcDay.rgb, mixT);
    vec3 col = mix(baseCol, arcCol, arcFill * mix(0.55, 0.38, mixT));
    col += warmTint * warmGlow + coolTint * coolGlow;
    col += mix(vec3(0.898, 0.282, 0.149) * 0.075, vec3(0.898, 0.282, 0.149) * 0.045, mixT) * arcRing;

    // 8-bit IPS LCD triangular-like IGN dither (+/- 0.5 / 255) to prevent gradient banding.
    float dither = (ign(uv * res) - 0.5) / 255.0;
    col = clamp(col + vec3(dither), 0.0, 1.0);

    fragColor = vec4(col, 1.0) * qt_Opacity;
}
