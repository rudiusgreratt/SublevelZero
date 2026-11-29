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
uniform int   uFogMode;     // 0 = 线性雾，1 = 指数雾，2 = 指数平方雾（默认）
uniform float uFogNear;     // 线性雾的起点，米
uniform float uFogFar;      // 线性雾的终点，米

// 距离 -> 雾浓度（0 无雾，1 完全被雾吃掉）。三种模型共用这一个入口，
// 场景、光柱薄片与地面光斑都按同一份浓度衰减，切换模式时不会出现"几何与空气对不上"。
float fogAmount(float d)
{
    if (uFogMode == 0)
        return clamp((d - uFogNear) / max(0.001, uFogFar - uFogNear), 0.0, 1.0);
    if (uFogMode == 1)
        return 1.0 - exp(-max(d, 0.0) * uFogDensity);
    return 1.0 - exp(-pow(max(d, 0.0) * uFogDensity, 2.0));
}
uniform float uAmbient;

uniform int   uLightCount;
uniform vec3  uLightPos[16];
uniform vec3  uLightColor[16];
uniform float uLightInt[16];
uniform float uLightRadius[16];
uniform int   uDebugMode;   // 调试：按材质着色（默认 0 关闭）
uniform int   uTheme;       // 0 = 后室，1 = 密林
uniform vec3  uAmbTint;     // 环境光色调（随主题切换）
uniform vec3  uSunDir;      // 指向太阳的方向
uniform vec3  uSunColor;
uniform float uSunStrength;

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

// ------------------------ 密林主题的四种材质 ----------------------
// 叶簇：把 uv 切成网格，每格里放一片随机旋转、压扁的椭圆叶。
// 先用噪声扰动格坐标，避免出现规则的点阵感。
vec4 leafCell(vec2 p, float scale, float seed, vec3 colA, vec3 colB)
{
    vec2 g = p * scale + seed;
    g += (vec2(vnoise(g * 0.8 + 5.0), vnoise(g * 0.8 + 17.0)) - 0.5) * 0.45;
    vec2 id = floor(g);
    vec2 f  = fract(g) - 0.5;
    float r1 = hash21(id + seed);
    float r2 = hash21(id + seed + 3.7);
    float r3 = hash21(id + seed + 9.1);
    float a  = r3 * 6.2831;
    float cs = cos(a), sn = sin(a);
    vec2  d  = vec2(f.x * cs - f.y * sn, f.x * sn + f.y * cs);
    d.x *= 1.85;
    d.y *= 1.15;
    float len  = length(d);
    float mask = smoothstep(0.385, 0.335, len);   // 边缘更硬，叶片轮廓更清楚
    vec3  col  = mix(colA, colB, r2) * (0.80 + 0.45 * r1);
    // 叶片中间受光、边缘压暗，叠起来才有层次
    col *= 0.55 + 0.62 * (1.0 - smoothstep(0.0, 0.40, len));
    // 叶脉：沿叶片长轴压一条更暗的细线
    float vein = smoothstep(0.055, 0.0, abs(d.y * 2.6));
    col *= 1.0 - vein * 0.45;
    return vec4(col, mask);
}

vec3 matForestFloor(vec2 uv)
{
    // 地板：藤蔓在下面铺成一张湿漉漉的网，树叶从上面压下来，土只在缝里露一点
    vec2  p = uv;
    float soil = fbm(p * 0.55 + 3.2);
    vec3  soilCol = mix(vec3(0.020, 0.018, 0.011), vec3(0.050, 0.034, 0.018),
                        smoothstep(0.35, 0.85, soil));

    // 两组被噪声扭曲的藤：不规则，不是规整的正弦栅格
    float w1 = p.x * 2.6 + 1.15 * fbm(p * 0.45 + 1.3) + 0.55 * sin(p.y * 1.7 + 0.4);
    float w2 = p.y * 2.9 + 1.10 * fbm(p * 0.50 + 7.1) + 0.55 * sin(p.x * 1.4 + 2.0);
    float v1 = smoothstep(0.098, 0.028, abs(sin(w1)));
    float v2 = smoothstep(0.098, 0.028, abs(sin(w2)));
    float vine = max(v1, v2);

    // 藤的节与湿痕：暗褐偏绿，只在边缘有一点高光
    float seg  = 0.5 + 0.5 * sin(w1 * 9.0 + w2 * 5.0);
    vec3  vineCol = mix(vec3(0.042, 0.038, 0.020), vec3(0.085, 0.072, 0.034), seg);
    vineCol *= 0.70 + 0.40 * vnoise(p * 24.0);

    // 三层叶：由大到小压下来，边缘硬一点，叶脉清楚
    vec4 l1 = leafCell(p, 4.2, 1.0, vec3(0.098, 0.118, 0.046), vec3(0.050, 0.074, 0.030));
    vec4 l2 = leafCell(p + 4.4, 7.6, 2.0, vec3(0.078, 0.094, 0.040), vec3(0.042, 0.060, 0.028));
    vec4 l3 = leafCell(p + 8.8, 13.2, 3.0, vec3(0.060, 0.070, 0.032), vec3(0.032, 0.046, 0.024));

    vec3 col = soilCol;
    col = mix(col, vineCol, vine * 0.92);
    // 叶片优先长在藤上，别处稀疏一些
    float onVine = 0.35 + 0.55 * vine;
    col = mix(col, l1.rgb, l1.a * (0.55 + 0.40 * onVine));
    col = mix(col, l2.rgb, l2.a * (0.30 + 0.45 * onVine));
    col = mix(col, l3.rgb, l3.a * 0.28);

    col += (vnoise(p * 70.0) - 0.5) * 0.012;
    return col * 1.16;
}

vec3 matCanopy(vec2 uv, out float glow, out float sunSpot)
{
    // 头顶的树冠：层层叠叠的暗叶，只在极少数窄缝里漏下雾光
    vec2 p = uv;
    vec4 c1 = leafCell(p, 0.95, 3.0, vec3(0.022, 0.038, 0.020), vec3(0.008, 0.016, 0.010));
    vec4 c2 = leafCell(p + 3.3, 1.85, 4.0, vec3(0.030, 0.050, 0.026), vec3(0.012, 0.022, 0.014));
    vec4 c3 = leafCell(p + 6.1, 3.40, 8.0, vec3(0.045, 0.064, 0.030), vec3(0.018, 0.026, 0.014));
    vec3 col = vec3(0.006, 0.010, 0.007);
    col = mix(col, c1.rgb, c1.a);
    col = mix(col, c2.rgb, c2.a * 0.90);
    col = mix(col, c3.rgb, c3.a * 0.60);

    float ridge = fbm(p * 1.35 + 8.0);
    float seam  = smoothstep(0.030, 0.0, abs(fract(p.x * 0.55 + ridge * 1.2) - 0.5) - 0.44);
    float gap   = seam * smoothstep(0.62, 0.82, ridge) * smoothstep(0.30, 0.65, vnoise(p * 3.2 + 4.0));
    col  = mix(col, vec3(0.26, 0.31, 0.22), gap);
    glow = gap * 0.30;

    // 阳光从树冠的破口漏下来：低频噪声的一个大亮斑
    float sunHole = smoothstep(0.64, 0.88, fbm(p * 0.30 + 27.0));
    col     = mix(col, vec3(1.0, 0.86, 0.56) * 1.45, sunHole);
    sunSpot = sunHole;
    return col * 1.85;
}

vec3 matFoliageWall(vec2 uv)
{
    // 被植被吃掉的墙：深绿底 + 竖向藤茎 + 成片叶簇 + 底部苔藓
    float s = uv.x, h = uv.y;
    vec3  base = vec3(0.012, 0.018, 0.012);
    base *= 0.65 + 0.55 * fbm(vec2(s * 1.1, h * 1.3) + 2.0);

    // 三根贴墙藤茎，随高度轻微摆动
    float stems = 0.0;
    for (int i = 0; i < 3; ++i)
    {
        float fi = float(i);
        float sx = 0.55 + fi * 1.15 + 0.26 * sin(h * 0.85 + fi * 1.9);
        stems = max(stems, smoothstep(0.048, 0.004, abs(s - sx)));
    }
    vec3 stemCol = vec3(0.070, 0.060, 0.036) * (0.75 + 0.5 * vnoise(vec2(s * 40.0, h * 3.0)));
    base = mix(base, stemCol, stems * 0.85);

    // 叶簇只长在少数斑块上
    float clump = smoothstep(0.28, 0.70, fbm(vec2(s * 0.85, h * 0.60) + 7.0));
    vec4 l1 = leafCell(vec2(s, h), 1.25, 5.0, vec3(0.042, 0.072, 0.028), vec3(0.016, 0.030, 0.016));
    vec4 l2 = leafCell(vec2(s * 1.05, h * 0.95) + 9.1, 2.30, 6.0, vec3(0.075, 0.105, 0.042), vec3(0.028, 0.050, 0.022));
    vec4 l3 = leafCell(vec2(s * 0.7, h * 0.7) + 13.3, 4.10, 7.0, vec3(0.100, 0.130, 0.050), vec3(0.040, 0.070, 0.030));
    base = mix(base, l1.rgb, l1.a * (0.50 + 0.45  * clump));
    base = mix(base, l2.rgb, l2.a  * clump * 0.85);
    base = mix(base, l3.rgb, l3.a  * clump * 0.40);

    // 稀疏垂藤
    float vx   = s * 1.6 + 0.50 * sin(h * 1.2 + s * 0.7);
    float band = abs(fract(vx) - 0.5);
    float vine = smoothstep(0.030, 0.006, band) * smoothstep(0.45, 0.85, fbm(vec2(s * 2.0, h * 0.4) + 21.0));
    base = mix(base, vec3(0.052, 0.072, 0.030), vine * 0.70);

    float bottom = smoothstep(0.9, 0.0, h);
    base = mix(base, vec3(0.030, 0.048, 0.022), bottom * 0.45);
    float top = smoothstep(1.8, 3.35, h);
    base *= 0.82 + 0.65 * top;
    return base * 1.85;
}

vec3 matBark(vec2 uv)
{
    // 树皮：深褐底，竖向沟槽带断口，潮湿处爬苔
    float s = uv.x, h = uv.y;
    float ridgeN = fbm(vec2(s * 16.0, h * 1.6));
    float ridge  = 0.5 + 0.5 * sin(s * 21.0 + ridgeN * 9.0 + h * 1.2);
    ridge = smoothstep(0.15, 0.95, ridge);
    vec3  col = mix(vec3(0.040, 0.030, 0.021), vec3(0.105, 0.078, 0.050), ridge);
    col *= 0.72 + 0.42 * fbm(vec2(s * 3.0, h * 2.6) + 4.0);

    // 横向断口与裂缝
    float crack = smoothstep(0.62, 0.92, fbm(vec2(s * 2.2, h * 9.0) + 17.0));
    col *= 1.0 - crack * 0.55;

    float moss = smoothstep(0.48, 0.85, fbm(vec2(s * 1.4, h * 0.8) + 12.0));
    moss *= smoothstep(1.1, 0.2, h);   // 越靠近根部越多苔
    col = mix(col, vec3(0.050, 0.095, 0.038), moss * 0.65);
    return col * 1.70;
}

// ------------------------------ lighting -------------------------
void main()
{
    // 树干与光柱只属于密林主题，切回后室时直接丢弃这部分几何
    if (vMat > 5.5 && uTheme < 0.5)
        discard;

    vec3 N = normalize(vNrm);
    vec3 V = normalize(uCamPos - vPos);

    vec3 albedo;
    vec3 emissive = vec3(0.0);
    float gloss = 0.0;
    float canopyGlow = 0.0;
    float canopySun  = 0.0;

    if (uTheme > 0.5)
    {
        // 密林主题：藤叶交织的地面、头顶树冠、被植被吞掉的墙、树皮
        if (vMat < 0.5)
            albedo = matForestFloor(vUV);
        else if (vMat < 1.5)
            albedo = matCanopy(vUV, canopyGlow, canopySun);
        else if (vMat < 2.5)
            albedo = matFoliageWall(vUV);
        else if (vMat < 3.5)
        {
            albedo   = vec3(0.34, 0.30, 0.22);
            emissive = matLamp(vUV, vAux) * vec3(0.86, 0.72, 0.48);   // 林间作业灯，比后室略暗仍能压住画面
        }
        else if (vMat < 4.5)
        {
            albedo = matWood(vUV) * 0.8;
            gloss  = 0.18;
        }
        else if (vMat < 5.5)
        {
            albedo = matDark(vUV);
            gloss  = 0.45;
        }
        else if (vMat < 6.5)
        {
            albedo = matBark(vUV);
            gloss  = 0.10;
        }
        else if (vMat < 7.5)
        {
            // 光柱：附加混合的薄片，越靠上越亮，边缘柔化，带空气里的浮尘
            float up   = smoothstep(0.0, 1.0, vUV.y);
            float edge = smoothstep(0.0, 0.68, 1.0 - abs(vUV.x * 2.0 - 1.0));
            float dust = 0.70 + 0.45 * vnoise(vUV * vec2(3.0, 7.0) + uTime * 0.06);
            vec3  sunC = vec3(1.0, 0.85, 0.55);
            float d    = length(uCamPos - vPos);
            float fogT = 1.0 - exp(-pow(d * uFogDensity, 2.0));
            // 贴脸的薄片会糊成一团白雾，近处淡出，只留下远处的柱形
            float nearFade = smoothstep(4.5, 12.0, d);
            float s    = up * edge * dust * 0.62 * nearFade;
            FragColor  = vec4(sunC * s * (1.0 - fogT * 0.55), 1.0);
            return;
        }
        else
        {
            // 地面阳光斑：光柱落地后摊开的一片暖光，边缘散开、中间有叶影
            float rr   = length(vUV - vec2(0.5)) * 2.0;
            float edge = smoothstep(1.0, 0.06, rr);
            float dap  = 0.50 + 0.50 * vnoise(vUV * 4.0 + 2.0);
            float d    = length(uCamPos - vPos);
            float sg   = edge * dap * 0.45 * smoothstep(0.5, 3.6, d);
            float fogT = fogAmount(d);
            FragColor  = vec4(vec3(1.0, 0.80, 0.46) * sg * (1.0 - fogT * 0.55), 1.0);
            return;
        }
    }
    else if (vMat < 0.5)       // carpet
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
    vec3 ambient = uAmbTint * uAmbient * (0.78 + 0.42 * max(N.y, 0.0));
    vec3 lit = albedo * ambient;
    // 恒定地面反弹项（非常弱，只为托住暗部）
    lit += albedo * vec3(0.055, 0.048, 0.034);
    // 树冠缝隙里漏下来的天光
    lit += vec3(0.42, 0.50, 0.34) * canopyGlow * 0.55;

    // 阳光：只有朝上的面（地面）拿得到，墙面只吃一点掠射光；斑驳由低频噪声决定
    if (uSunStrength > 0.001)
    {
        float ndl    = max(dot(N, uSunDir), 0.0);
        float dapple = 0.58 + 0.42 * fbm(vUV * 0.85 + 5.0);
        lit += albedo * uSunColor * (uSunStrength * ndl * dapple * 1.55);
    }
    // 树冠破口的太阳斑，作为自发光进入泛光
    lit += vec3(1.0, 0.92, 0.66) * canopySun * 1.6;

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

    // 雾：线性 / 指数 / 指数平方三种模型，密度与远近由 CPU 每帧给出
    float d = length(uCamPos - vPos);
    float fog = clamp(fogAmount(d), 0.0, 1.0);
    vec3 col = mix(lit, uFogColor, fog);

    FragColor = vec4(col, 1.0);
}




















