#include "nv12_pack.h"

#include <algorithm>
#include <cstdio>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

const char kVertex[] = R"(#version 300 es
void main() {
    // треугольник на весь кадр
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Общая часть фрагментных шейдеров (8-bit NV12 и 10-bit P010 / QP10, быстрый и общий пути):
// - 1:1 натив: точный texelFetch без FP-размытия (включая поворот 90°);
// - 2:1 даунскейл: 4-tap 2×2 box в линейном свете (c*c -> avg -> sqrt);
// - дробный даунскейл (2160×1350, 1920×1200): 5-tap Catmull-Rom в линейном свете;
// - цветность 4:2:0: фаза HEVC/D3D11 Left cosited-even (px + 0.5, фильтр [1/4, 1/2, 1/4] × [1/2, 1/2]);
// - BT.709 Limited (16..235 / 64..940) и Full Range (0..255 / 0..1023).
const char kCommon[] = R"(#version 300 es
precision highp float;
precision highp int;
uniform highp sampler2D src;
uniform vec2 dstSize;    // размер кадра потока (w, h)
uniform vec2 inv;        // 1.0 / dstSize
uniform float yScan;     // начало цветности, строк
uniform bool flipY;
uniform int rotation;
uniform bool fullRange;
out vec4 o;

vec2 mapUv(float x, float y) {
    vec2 uv = vec2(x, y) * inv;
    if (rotation == 90) uv = vec2(1.0 - uv.y, uv.x);
    else if (rotation == 180) uv = 1.0 - uv;
    else if (rotation == 270) uv = vec2(uv.y, 1.0 - uv.x);
    if (flipY) uv.y = 1.0 - uv.y;
    return uv;
}

vec3 toLin(vec3 c) { return c * c; }
vec3 fromLin(vec3 c) { return sqrt(max(c, vec3(0.0))); }

vec3 sampleCatmullRom(vec2 uv, vec2 srcSize) {
    vec2 pos = uv * srcSize;
    vec2 tc = floor(pos - 0.5) + 0.5;
    vec2 f = pos - tc;
    vec2 f2 = f * f;
    vec2 f3 = f2 * f;
    vec2 w0 = f2 - 0.5 * (f3 + f);
    vec2 w1 = 1.5 * f3 - 2.5 * f2 + 1.0;
    vec2 w3 = 0.5 * (f3 - f2);
    vec2 w2 = 1.0 - w0 - w1 - w3;
    vec2 w12 = w1 + w2;
    vec2 invSrc = 1.0 / srcSize;
    vec2 tc0 = (tc - 1.0) * invSrc;
    vec2 tc3 = (tc + 2.0) * invSrc;
    vec2 tc12 = (tc + w2 / w12) * invSrc;
    vec3 c = toLin(texture(src, vec2(tc12.x, tc0.y)).rgb)  * (w12.x * w0.y)
           + toLin(texture(src, vec2(tc0.x,  tc12.y)).rgb) * (w0.x  * w12.y)
           + toLin(texture(src, vec2(tc12.x, tc12.y)).rgb) * (w12.x * w12.y)
           + toLin(texture(src, vec2(tc3.x,  tc12.y)).rgb) * (w3.x  * w12.y)
           + toLin(texture(src, vec2(tc12.x, tc3.y)).rgb)  * (w12.x * w3.y);
    float norm = (w12.x * w0.y) + (w0.x * w12.y) + (w12.x * w12.y) + (w3.x * w12.y) + (w12.x * w3.y);
    return fromLin(clamp(c / norm, 0.0, 1.0));
}

vec3 rgbLuma(float x, float y) {
    ivec2 srcSizeI = textureSize(src, 0);
    vec2 srcSize = vec2(srcSizeI);
    vec2 orientedSrc = (rotation == 90 || rotation == 270) ? srcSize.yx : srcSize;
    vec2 uv = mapUv(x, y);
    if (abs(orientedSrc.x - dstSize.x) < 0.5 && abs(orientedSrc.y - dstSize.y) < 0.5) {
        ivec2 tc = clamp(ivec2(floor(uv * srcSize)), ivec2(0), srcSizeI - ivec2(1));
        return texelFetch(src, tc, 0).rgb;
    }
    if (abs(orientedSrc.x - dstSize.x * 2.0) < 0.5 && abs(orientedSrc.y - dstSize.y * 2.0) < 0.5) {
        ivec2 p0 = clamp(ivec2(floor(uv * srcSize + 0.5)) - ivec2(1), ivec2(0), srcSizeI - ivec2(1));
        ivec2 p1 = min(p0 + ivec2(1), srcSizeI - ivec2(1));
        vec3 s00 = toLin(texelFetch(src, ivec2(p0.x, p0.y), 0).rgb);
        vec3 s10 = toLin(texelFetch(src, ivec2(p1.x, p0.y), 0).rgb);
        vec3 s01 = toLin(texelFetch(src, ivec2(p0.x, p1.y), 0).rgb);
        vec3 s11 = toLin(texelFetch(src, ivec2(p1.x, p1.y), 0).rgb);
        return fromLin(0.25 * (s00 + s10 + s01 + s11));
    }
    vec2 ratio = orientedSrc / dstSize;
    if (max(ratio.x, ratio.y) > 1.85) {
        vec3 s0 = toLin(texture(src, mapUv(x - 0.25, y - 0.25)).rgb);
        vec3 s1 = toLin(texture(src, mapUv(x + 0.25, y - 0.25)).rgb);
        vec3 s2 = toLin(texture(src, mapUv(x - 0.25, y + 0.25)).rgb);
        vec3 s3 = toLin(texture(src, mapUv(x + 0.25, y + 0.25)).rgb);
        return fromLin(0.25 * (s0 + s1 + s2 + s3));
    }
    return sampleCatmullRom(uv, srcSize);
}

// Фаза цветности HEVC/D3D11 Left cosited-even: центр по горизонтали в px + 0.5 ([1/4, 1/2, 1/4]),
// по вертикали — середина строк y = 2*cy + 1.0 ([1/2, 1/2]).
vec3 rgbChroma(float px, float y) {
    vec3 s0 = toLin(texture(src, mapUv(px,       y - 0.5)).rgb);
    vec3 s1 = toLin(texture(src, mapUv(px + 1.0, y - 0.5)).rgb);
    vec3 s2 = toLin(texture(src, mapUv(px,       y + 0.5)).rgb);
    vec3 s3 = toLin(texture(src, mapUv(px + 1.0, y + 0.5)).rgb);
    return fromLin(0.25 * (s0 + s1 + s2 + s3));
}

float luma8(vec3 c) {
    float y = dot(c, vec3(0.2126, 0.7152, 0.0722));
    return fullRange ? clamp(y, 0.0, 1.0) : (16.0 + 219.0 * y) / 255.0;
}
vec2 chroma8(vec3 c) {
    vec2 uv = vec2(dot(c, vec3(-0.114572, -0.385428, 0.5)),
                   dot(c, vec3(0.5, -0.454153, -0.045847)));
    return fullRange ? clamp((128.0 + 255.0 * uv) / 255.0, 0.0, 1.0)
                     : (128.0 + 224.0 * uv) / 255.0;
}

float luma10(vec3 c) {
    float y = dot(c, vec3(0.2126, 0.7152, 0.0722));
    return fullRange ? clamp(1023.0 * y, 0.0, 1023.0) : (64.0 + 876.0 * y);
}
vec2 chroma10(vec3 c) {
    vec2 uv = vec2(dot(c, vec3(-0.114572, -0.385428, 0.5)),
                   dot(c, vec3(0.5, -0.454153, -0.045847)));
    return fullRange ? clamp(512.0 + 1023.0 * uv, 0.0, 1023.0)
                     : (512.0 + 896.0 * uv);
}

// Упаковка двух 10-битных значений [0..1023] в один пиксель RGBA8 (P010 little-endian: u16 = u10 << 6)
vec4 packP010(float a, float b) {
    uint ua = uint(clamp(floor(a + 0.5), 0.0, 1023.0)) << 6u;
    uint ub = uint(clamp(floor(b + 0.5), 0.0, 1023.0)) << 6u;
    return vec4(float(ua & 255u), float((ua >> 8u) & 255u),
                float(ub & 255u), float((ub >> 8u) & 255u)) / 255.0;
}
)";

// Быстрый путь 8-bit NV12 (строка цели = строка NV12): пиксель RGBA8 = 4 яркости или 2 пары (U, V)
const char kLuma[] = R"(
void main() {
    float px = floor(gl_FragCoord.x) * 4.0, y = floor(gl_FragCoord.y) + 0.5;
    o = vec4(luma8(rgbLuma(px + 0.5, y)), luma8(rgbLuma(px + 1.5, y)),
             luma8(rgbLuma(px + 2.5, y)), luma8(rgbLuma(px + 3.5, y)));
}
)";
const char kChroma[] = R"(
void main() {
    float px = floor(gl_FragCoord.x) * 4.0, y = (floor(gl_FragCoord.y) - yScan) * 2.0 + 1.0;
    o = vec4(chroma8(rgbChroma(px, y)), chroma8(rgbChroma(px + 2.0, y)));
}
)";

// Быстрый путь 10-bit P010 / QP10 (строка цели = строка P010): пиксель RGBA8 = 2 яркости (u16×2) или 1 пара (U16, V16)
const char kLuma10[] = R"(
void main() {
    float px = floor(gl_FragCoord.x) * 2.0, y = floor(gl_FragCoord.y) + 0.5;
    o = packP010(luma10(rgbLuma(px + 0.5, y)), luma10(rgbLuma(px + 1.5, y)));
}
)";
const char kChroma10[] = R"(
void main() {
    float px = floor(gl_FragCoord.x) * 2.0, y = (floor(gl_FragCoord.y) - yScan) * 2.0 + 1.0;
    vec2 c = chroma10(rgbChroma(px, y));
    o = packP010(c.x, c.y);
}
)";

// Общий путь 8-bit NV12 (когда строка gralloc-буфера не совпадает со строкой NV12)
const char kGeneral8[] = R"(
uniform ivec2 size;
uniform int nvStride;
uniform int yScanI;
uniform int pitch;
void main() {
    int b = int(gl_FragCoord.y) * pitch + int(gl_FragCoord.x) * 4;
    int row = b / nvStride;
    int px = b - row * nvStride;
    if (row < size.y) {
        float y = float(row) + 0.5;
        o = vec4(px < size.x ? luma8(rgbLuma(float(px) + 0.5, y)) : 0.0,
                 px + 1 < size.x ? luma8(rgbLuma(float(px) + 1.5, y)) : 0.0,
                 px + 2 < size.x ? luma8(rgbLuma(float(px) + 2.5, y)) : 0.0,
                 px + 3 < size.x ? luma8(rgbLuma(float(px) + 3.5, y)) : 0.0);
    } else if (row >= yScanI && row < yScanI + size.y / 2) {
        float y = float((row - yScanI) * 2 + 1);
        o = vec4(px < size.x ? chroma8(rgbChroma(float(px), y)) : vec2(128.0 / 255.0),
                 px + 2 < size.x ? chroma8(rgbChroma(float(px) + 2.0, y)) : vec2(128.0 / 255.0));
    } else {
        o = vec4(0.0);
    }
}
)";

// Общий путь 10-bit P010 / QP10 (когда строка gralloc-буфера не совпадает со строкой P010)
const char kGeneral10[] = R"(
uniform ivec2 size;
uniform int nvStride;
uniform int yScanI;
uniform int pitch;
void main() {
    int b = int(gl_FragCoord.y) * pitch + int(gl_FragCoord.x) * 4;
    int row = b / nvStride;
    int col = b - row * nvStride;
    int px = col / 2;
    if (row < size.y) {
        float y = float(row) + 0.5;
        float y0 = px < size.x ? luma10(rgbLuma(float(px) + 0.5, y)) : 0.0;
        float y1 = px + 1 < size.x ? luma10(rgbLuma(float(px) + 1.5, y)) : 0.0;
        o = packP010(y0, y1);
    } else if (row >= yScanI && row < yScanI + size.y / 2) {
        float y = float((row - yScanI) * 2 + 1);
        vec2 c = px < size.x ? chroma10(rgbChroma(float(px), y)) : vec2(512.0);
        o = packP010(c.x, c.y);
    } else {
        o = vec4(0.0);
    }
}
)";

GLuint compile(GLenum type, const char *source)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &source, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        fprintf(stderr, "nv12: шейдер не собран: %s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

} // namespace

// программа из общего вершинного шейдера и фрагментного из частей; 0 — не собрана
static GLuint build(const char *fragment, const char *tail = nullptr)
{
    const std::string source = tail ? std::string(fragment) + tail : std::string(fragment);
    GLuint vs = compile(GL_VERTEX_SHADER, kVertex), fs = compile(GL_FRAGMENT_SHADER, source.c_str());
    if (!vs || !fs)
        return 0;
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        fprintf(stderr, "nv12: программа не собрана\n");
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

bool Nv12Packer::init(int w, int h, int nvStride, int yScan, size_t size, int pitch, int rotation,
                      bool fullRange, bool p010)
{
    release();
    m_pitch = pitch;
    m_rows = int((size + size_t(pitch) * 4 - 1) / (size_t(pitch) * 4));   // строк цели под весь кадр NV12/P010
    m_w = w;
    m_h = h;
    m_yScan = yScan;
    m_p010 = p010;
    m_program = build(kCommon, p010 ? kGeneral10 : kGeneral8);
    if (!m_program)
        return false;
    const auto setCommonUniforms = [&](GLuint program) {
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program, "src"), 0);
        glUniform2f(glGetUniformLocation(program, "dstSize"), float(w), float(h));
        glUniform2f(glGetUniformLocation(program, "inv"), 1.0f / float(w), 1.0f / float(h));
        glUniform1f(glGetUniformLocation(program, "yScan"), float(yScan));
        glUniform1i(glGetUniformLocation(program, "rotation"), rotation);
        glUniform1i(glGetUniformLocation(program, "fullRange"), fullRange ? 1 : 0);
    };
    const char *mode = getenv("NAOMI_STREAM_PACK");
    if (pitch * 4 == nvStride && !(mode && !strcmp(mode, "old"))) {
        m_luma = build(kCommon, p010 ? kLuma10 : kLuma);
        m_chroma = build(kCommon, p010 ? kChroma10 : kChroma);
        if (!m_luma || !m_chroma) {
            if (m_luma)
                glDeleteProgram(m_luma);
            if (m_chroma)
                glDeleteProgram(m_chroma);
            m_luma = m_chroma = 0;   // остаётся общий шейдер
        } else {
            for (GLuint program : {m_luma, m_chroma})
                setCommonUniforms(program);
            m_lumaFlip = glGetUniformLocation(m_luma, "flipY");
            m_chromaFlip = glGetUniformLocation(m_chroma, "flipY");
        }
    }
    setCommonUniforms(m_program);
    glUniform2i(glGetUniformLocation(m_program, "size"), w, h);
    glUniform1i(glGetUniformLocation(m_program, "nvStride"), nvStride);
    glUniform1i(glGetUniformLocation(m_program, "yScanI"), yScan);
    glUniform1i(glGetUniformLocation(m_program, "pitch"), pitch * 4);
    m_uFlip = glGetUniformLocation(m_program, "flipY");
    glUseProgram(0);
    glGenVertexArrays(1, &m_vao);
    return true;
}

void Nv12Packer::pack(GLuint src, bool flipY, GLuint dstFbo)
{
    glBindFramebuffer(GL_FRAMEBUFFER, dstFbo);
    glViewport(0, 0, m_pitch, m_rows);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, src);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindVertexArray(m_vao);
    if (m_luma) {
        // буфер впервые — очистить целиком (выравнивание потом не трогаем); дальше прежнее содержимое не нужно
        if (std::find(m_cleared.begin(), m_cleared.end(), dstFbo) == m_cleared.end()) {
            m_cleared.push_back(dstFbo);
            glClearColor(0, 0, 0, 0);
            glClear(GL_COLOR_BUFFER_BIT);
        } else {
            const GLenum color = GL_COLOR_ATTACHMENT0;
            glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &color);
        }
        // 8-bit NV12: 4 байта (4 яркости / 2 пары UV) на пиксель RGBA8 -> (w+3)/4 столбцов;
        // 10-bit P010: 4 байта (2 яркости u16 / 1 пара U16+V16) на пиксель RGBA8 -> (w+1)/2 столбцов.
        const int columns = m_p010 ? (m_w + 1) / 2 : (m_w + 3) / 4;
        glEnable(GL_SCISSOR_TEST);
        glUseProgram(m_luma);
        glUniform1i(m_lumaFlip, flipY ? 1 : 0);
        glScissor(0, 0, columns, m_h);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glUseProgram(m_chroma);
        glUniform1i(m_chromaFlip, flipY ? 1 : 0);
        glScissor(0, m_yScan, columns, m_h / 2);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDisable(GL_SCISSOR_TEST);
    } else {
        glUseProgram(m_program);
        glUniform1i(m_uFlip, flipY ? 1 : 0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glBindVertexArray(0);
    glUseProgram(0);
}

void Nv12Packer::release()
{
    if (m_vao)
        glDeleteVertexArrays(1, &m_vao);
    for (GLuint program : {m_program, m_luma, m_chroma})
        if (program)
            glDeleteProgram(program);
    m_vao = m_program = m_luma = m_chroma = 0;
    m_p010 = false;
    m_cleared.clear();
}
