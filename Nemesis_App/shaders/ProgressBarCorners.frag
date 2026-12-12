#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec4 solidColor;
    float radius;
    float itemWidth;
    float itemHeight;
    float timing;
    float fadeLength;
};

void main() {
    if (itemWidth <= 0.0 || itemHeight <= 0.0 || fadeLength <= 0.0) {
        discard;
    }

    vec2 fragPos = qt_TexCoord0 * vec2(itemWidth, itemHeight);
    vec2 halfSize = vec2(itemWidth, itemHeight) * 0.5;
    float r = clamp(radius, 0.0, min(halfSize.x, halfSize.y));

    vec2 p = abs(fragPos - halfSize) - (halfSize - vec2(r));
    float dist = length(max(p, 0.0)) + min(max(p.x, p.y), 0.0) - r;

    float mask = 1.0 - smoothstep(-0.75, 0.25, dist);
    if (mask <= 0.001) {
        discard;
    }

    float startX = timing * (1.0 + fadeLength) - fadeLength;
    float endX = startX + fadeLength;
    float x = qt_TexCoord0.x;

    if (x <= startX || x >= endX) {
        discard;
    }

    float t = (x - startX) / fadeLength;
    float a = t * mask * solidColor.a * qt_Opacity;
    fragColor = vec4(solidColor.rgb * a, a);
}
