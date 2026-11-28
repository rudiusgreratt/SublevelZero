#version 330 core
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uScene;
uniform sampler2D uBloom;
uniform float uExposure;
uniform float uBloomAmount;
uniform float uTime;
uniform float uGrain;
uniform float uVignette;
uniform vec2  uRes;

float hash21(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void main()
{
    vec2 uv = vUV;

    // 轻微色散：越靠边缘，红蓝通道分离越明显（模拟廉价监控镜头）
    vec2 q = uv - 0.5;
    float r2 = dot(q, q);
    vec2 ca = q * (0.0016 * r2);
    vec3 hdr;
    hdr.r = texture(uScene, uv + ca).r;
    hdr.g = texture(uScene, uv).g;
    hdr.b = texture(uScene, uv - ca).b;

    hdr += texture(uBloom, uv).rgb * uBloomAmount;

    // 轻锐化（4 邻域反锐化）：让叶缘、藤条与树皮沟槽更清楚一点
    vec2 texel = 1.0 / max(uRes, vec2(1.0));
    vec3 nb = (texture(uScene, uv + vec2(texel.x, 0.0)).rgb
             + texture(uScene, uv - vec2(texel.x, 0.0)).rgb
             + texture(uScene, uv + vec2(0.0, texel.y)).rgb
             + texture(uScene, uv - vec2(0.0, texel.y)).rgb) * 0.25;
    hdr += (hdr - nb - texture(uBloom, uv).rgb * uBloomAmount) * 0.20;

    // 曝光 + ACES 近似
    vec3 c = hdr * uExposure;
    c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);

    // 统一调色：压一点蓝、抬一点绿黄，让画面保持“单色黄 + 阴影偏橄榄”
    c = pow(max(c, 0.0), vec3(0.97, 1.00, 1.07));
    float lum = dot(c, vec3(0.299, 0.587, 0.114));
    c = mix(vec3(lum) * vec3(0.98, 0.99, 0.94), c, 0.88);

    // 暗部偏冷绿，高光偏暖黄 —— 分离开 "灯下" 与 "灯外"
    c += vec3(0.010, 0.009, 0.004);

    // 暗角
    float vig = 1.0 - smoothstep(0.34, 0.86, length(q * vec2(1.18, 1.0)));
    c *= mix(1.0, 0.30, (1.0 - vig) * uVignette);

    // 颗粒（静态噪声 + 缓慢滚动的低频带）
    float grain = hash21(uv * uRes + uTime * 37.0) - 0.5;
    float band = sin(uv.y * 420.0 + uTime * 1.3) * 0.004;
    c += (grain * uGrain + band) * (0.6 + 0.4 * (1.0 - lum));

    FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
