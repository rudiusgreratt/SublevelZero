#version 330 core
// ------------------------------------------------------------------
// Sublevel Zero - world fragment stage
// 所有材质（墙纸 / 潮湿地毯 / 吊顶板 / 灯管 / 木器）均在此文件内以
// 周期函数、值噪声、哈希随机、条纹与网格在运行时生成，无任何外部贴图。
// ------------------------------------------------------------------

in vec3  vPos;
in vec3  vNrm;
in vec2  vUV;
in float vMat;
in float vAux;

out vec4 FragColor;

uniform vec3  uCamPos;
uniform float uTime;
uniform vec3  uFogColor;
uniform float uFogDensity;
uniform float uAmbient;

uniform int   uLightCount;
uniform vec3  uLightPos[16];
uniform vec3  uLightColor[16];
uniform float uLightInt[16];
uniform float uLightRadius[16];
uniform int   uDebugMode;   // 调试：按材质着色（默认 0 关闭）

// ----------------------------- noise -----------------------------
float hash21(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float vnoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p)
{
    float s = 0.0;
    float a = 0.5;
    for (int i = 0; i < 4; ++i)
    {
        s += a * vnoise(p);
        p = p * 2.03 + 17.1;
        a *= 0.5;
    }
    return s;
}

// ---------------------------- materials ---------------------------
vec3 matCarpet(vec2 uv)
{
    // 潮湿的芥末色地毯：纤维条纹 + 磨损暗斑 + 回潮色块
    float fiber  = fbm(uv * vec2(24.0, 6.5));
    float grit   = vnoise(uv * 92.0);
    float wet    = smoothstep(0.52, 0.82, fbm(uv * 1.15 + 13.7));
    float wear   = smoothstep(0.58, 0.92, fbm(uv * 3.6 + 4.2));

    vec3 dry = vec3(0.455, 0.395, 0.225);
    vec3 damp = vec3(0.255, 0.235, 0.150);
    vec3 base = mix(dry, damp, wet);

    base *= 0.82 + 0.30 * fiber;
    base += (grit - 0.5) * 0.030;
    base *= 1.0 - 0.30 * wear;
    return base;
}

vec3 matCeiling(vec2 uv)
{
    // 0.61m 见方的矿棉吊顶板，板缝 + 逐板色差 + 泛黄水渍
    vec2 g = uv / 0.61;
    vec2 f = fract(g);
    vec2 id = floor(g);
    float edge = min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y));
    float tile = smoothstep(0.020, 0.055, edge);

    vec3 seam = vec3(0.30, 0.29, 0.26);
    vec3 body = vec3(0.815, 0.795, 0.715);
    vec3 col = mix(seam, body, tile);

    col *= 0.90 + 0.16 * hash21(id);
    col += (vnoise(uv * 120.0) - 0.5) * 0.035;                // 板面孔隙
    float stain = fbm(uv * 0.75 + 3.1);
    col *= 1.0 - 0.30 * smoothstep(0.48, 0.88, stain);        // 泛黄水渍
    col *= 1.0 - 0.10 * (1.0 - tile);                          // 板缝阴影
    return col;
}

vec3 matWall(vec2 uv, float seedVar)
{
    // 单色黄墙纸：0.42m 竖向条带 + 细纹 + 自上而下的水流污渍 + 贴脚线
    float h = uv.y;          // 距地高度
    float s = uv.x;          // 沿墙米数

    float band = 0.5 + 0.5 * sin(s * 6.2831 / 0.42);
    float fine = 0.5 + 0.5 * sin(s * 6.2831 / 0.038);

    vec3 paper = vec3(0.760, 0.690, 0.415);
    vec3 shade = vec3(0.600, 0.535, 0.300);
    vec3 col = mix(paper, shade, 0.16 * smoothstep(0.35, 0.92, band) + 0.035 * fine);

    float vertical = fbm(vec2(s * 7.0, h * 0.45) + 41.0);
    col *= 0.88 + 0.16 * vertical;
    col *= 0.94 + 0.10 * fbm(vec2(s * 1.6, h * 1.6) + 12.0);
    col += (vnoise(vec2(s * 70.0, h * 70.0)) - 0.5) * 0.020;

    float stain = smoothstep(0.52, 0.85, fbm(vec2(s * 0.33, h * 0.30) + 7.3));
    col *= 1.0 - 0.30 * stain;

    float damp = smoothstep(1.0, 0.0, h);
    col = mix(col, col * vec3(0.78, 0.83, 0.72), damp * 0.42);

    // 贴脚线
    col = mix(vec3(0.175, 0.150, 0.110), col, smoothstep(0.115, 0.145, h));
    // 顶部压条
    float crown = smoothstep(2.86, 2.90, h);
    col = mix(col, vec3(0.620, 0.570, 0.380), crown * 0.55);
    col *= 1.0 - 0.25 * smoothstep(3.02, 3.16, h);

    return col * seedVar;
}

vec3 matLamp(vec2 uv, float strength)
{
    float edge = 1.0 - 0.38 * pow(length(uv * 2.0 - 1.0) / 1.4142, 2.0);
    float shimmer = 0.97 + 0.03 * sin(uTime * 6.7 + uv.x * 11.0 + uv.y * 4.0);
    vec3 warm = vec3(1.0, 0.965, 0.86);
    vec3 dead = vec3(0.55, 0.55, 0.52);
    if (strength < 0.2)
        return dead * (0.60 + 0.10 * vnoise(uv * 30.0));
    return warm * (2.75 * strength) * edge * shimmer;
}

vec3 matWood(vec2 uv)
{
    float grain = fbm(vec2(uv.x * 2.5, uv.y * 34.0));
    float ring  = 0.5 + 0.5 * sin(uv.y * 46.0 + fbm(vec2(uv.x * 4.0, uv.y * 9.0)) * 6.0);
    vec3 col = vec3(0.355, 0.245, 0.140) * (0.64 + 0.40 * grain + 0.12 * ring);
    return col;
}

vec3 matDark(vec2 uv)
{
    return vec3(0.045, 0.045, 0.050) * (0.88 + 0.12 * vnoise(uv * 18.0));
}

// ------------------------------ lighting -------------------------
void main()
{
    vec3 N = normalize(vNrm);
    vec3 V = normalize(uCamPos - vPos);

    vec3 albedo;
    vec3 emissive = vec3(0.0);
    float gloss = 0.0;

    if (vMat < 0.5)            // carpet
    {
        albedo = matCarpet(vUV);
        gloss  = 0.12 + 0.35 * smoothstep(0.55, 0.9, fbm(vUV * 1.15 + 13.7));
    }
    else if (vMat < 1.5)       // ceiling tiles
    {
        albedo = matCeiling(vUV);
    }
    else if (vMat < 2.5)       // wallpaper
    {
        albedo = matWall(vUV, vAux);
    }
    else if (vMat < 3.5)       // lamp panel
    {
        albedo = vec3(0.55, 0.53, 0.47);
        emissive = matLamp(vUV, vAux);
    }
    else if (vMat < 4.5)       // wood
    {
        albedo = matWood(vUV);
        gloss = 0.25;
    }
    else                       // dark (doorway / metal)
    {
        albedo = matDark(vUV);
        gloss = 0.45;
    }

    // 环境：顶亮底暗的半球形常量项
    vec3 ambient = vec3(0.86, 0.84, 0.76) * uAmbient * (0.78 + 0.42 * max(N.y, 0.0));
    vec3 lit = albedo * ambient;
    // 恒定地面反弹项（非常弱，只为托住暗部）
    lit += albedo * vec3(0.055, 0.048, 0.034);

    for (int i = 0; i < 16; ++i)
    {
        if (i >= uLightCount)
            break;

        vec3  toL = uLightPos[i] - vPos;
        float dist = length(toL);
        if (dist > uLightRadius[i])
            continue;

        float win = clamp(1.0 - dist / uLightRadius[i], 0.0, 1.0);
        // 按距离衰减：窗函数平方 / 近场软化，避免近距离爆亮
        float att = win * win / (1.0 + 0.32 * dist * dist);
        vec3  L = toL / max(dist, 0.0001);

        // 包裹式漫反射：吊灯下墙面不会出现硬边
        float wrap = max((dot(N, L) + 0.30) / 1.30, 0.0);
        lit += albedo * uLightColor[i] * uLightInt[i] * att * wrap;

        // 地面/天花板的相互反弹：让贴脚线不至于死黑（近似次表面补光）
        lit += albedo * uLightColor[i] * uLightInt[i] * att * 0.11;

        if (gloss > 0.001)
        {
            vec3 H = normalize(L + V);
            float sp = pow(max(dot(N, H), 0.0), 48.0) * gloss;
            lit += uLightColor[i] * uLightInt[i] * att * sp * 0.9;
        }
    }

    // 灯管自身的辉光
    lit += emissive;

    if (uDebugMode > 0)
    {
        vec3 code = vec3(0.5, 0.1, 0.1);
        if (vMat > 0.5 && vMat < 1.5) code = vec3(0.1, 0.5, 0.1);
        else if (vMat > 1.5 && vMat < 2.5) code = vec3(0.2, 0.2, 0.9);
        else if (vMat > 2.5 && vMat < 3.5) code = vec3(1.0, 1.0, 0.2);
        else if (vMat > 3.5 && vMat < 4.5) code = vec3(0.9, 0.3, 0.9);
        else if (vMat > 4.5) code = vec3(1.0, 1.0, 1.0);
        FragColor = vec4(code, 1.0);
        return;
    }

    // 雾：指数雾（exp2），墙角的密度由 CPU 每帧给出
    float d = length(uCamPos - vPos);
    float fog = 1.0 - exp(-pow(d * uFogDensity, 2.0));
    vec3 col = mix(lit, uFogColor, clamp(fog, 0.0, 1.0));

    FragColor = vec4(col, 1.0);
}
