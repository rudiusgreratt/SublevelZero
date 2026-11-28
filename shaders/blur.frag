#version 330 core
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uSource;
uniform vec2  uTexel;      // 1 / 源纹理尺寸
uniform vec2  uDir;        // 模糊方向
uniform int   uMode;       // 0 = 亮度提取 + 降采样, 1 = 高斯模糊
uniform float uThreshold;

void main()
{
    if (uMode == 0)
    {
        // 2x2 盒式降采样，同时只保留高亮部分
        vec2 o = uTexel * 0.5;
        vec3 c = (texture(uSource, vUV + vec2(-o.x, -o.y)).rgb +
                  texture(uSource, vUV + vec2( o.x, -o.y)).rgb +
                  texture(uSource, vUV + vec2(-o.x,  o.y)).rgb +
                  texture(uSource, vUV + vec2( o.x,  o.y)).rgb) * 0.25;
        float l = max(c.r, max(c.g, c.b));
        float keep = smoothstep(uThreshold, uThreshold + 0.45, l);
        FragColor = vec4(c * keep, 1.0);
    }
    else
    {
        // 9 抽头高斯（分离卷积）
        vec3 c = vec3(0.0);
        float wsum = 0.0;
        for (int i = -4; i <= 4; ++i)
        {
            float w = exp(-0.5 * float(i * i) / 6.0);
            vec2 off = uDir * uTexel * float(i);
            c += texture(uSource, vUV + off).rgb * w;
            wsum += w;
        }
        FragColor = vec4(c / wsum, 1.0);
    }
}
