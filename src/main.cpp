#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#endif

#include <glad/glad.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdlib>
#include <random>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#include "Camera.h"
#include "Renderer.h"
#include "World.h"

namespace
{
// --------------------------------------------------------------------------
std::string exeDirectory()
{
#ifdef _WIN32
    char buf[MAX_PATH * 2] = { 0 };
    GetModuleFileNameA(nullptr, buf, (DWORD)(sizeof(buf) - 1));
    std::string p(buf);
    size_t pos = p.find_last_of("\\/");
    return pos == std::string::npos ? "." : p.substr(0, pos);
#else
    return ".";
#endif
}

bool fileExists(const std::string& p)
{
    std::filesystem::path path(p);
    return std::filesystem::exists(path) && std::filesystem::is_regular_file(path);
}

std::string resolveShaderDir()
{
    std::vector<std::string> cands;
    std::string exe = exeDirectory();
    cands.push_back(exe + "/shaders");
    cands.push_back(exe + "/../../shaders");
    cands.push_back("./shaders");
    cands.push_back("../shaders");
    cands.push_back("../../shaders");
    cands.push_back("../../../shaders");
    for (const std::string& c : cands)
        if (fileExists(c + "/world.vert"))
            return c;
    return cands.front();
}

// --------------------------------------------------------------------------
void framebufferSizeCallback(GLFWwindow* win, int w, int h)
{
    Renderer* r = static_cast<Renderer*>(glfwGetWindowUserPointer(win));
    if (r && w > 0 && h > 0)
        r->resize(w, h);
}

// --------------------------------------------------------------------------
void drawMinimap(Renderer& r, const World& world, const glm::vec3& camPos, float yawDeg)
{
    int w = r.width(), h = r.height();
    // 常规尺寸给到接近半屏高，按 M 切换成整幅地图（0.86×屏高）
    float gridSize = std::min(float(w), float(h)) * 0.285f;
    float header = 22.0f;
    float pad = 6.0f;
    float panelW = gridSize + pad * 2.0f;
    float panelH = gridSize + pad * 2.0f + header;
    float margin = 20.0f;
    float mapX = float(w) - margin - panelW;
    float mapY = margin;

    glm::vec4 edge(0.60f, 0.56f, 0.34f, 0.85f);
    glm::vec4 bg(0.035f, 0.035f, 0.030f, 0.78f);
    r.uiRectOutlined(mapX, mapY, panelW, panelH, 2.0f, bg, edge);

    // 标题条
    r.uiRect(mapX + 2.0f, mapY + 2.0f, panelW - 4.0f, header - 4.0f, glm::vec4(0.09f, 0.085f, 0.06f, 0.55f));
    r.uiText("MAP", mapX + 8.0f, mapY + 6.0f, 1.55f, glm::vec4(0.88f, 0.83f, 0.55f, 0.92f));
    {
        char buf[48];
        int  ix = world.worldToCell(camPos.x, camPos.z).x;
        int  iz = world.worldToCell(camPos.x, camPos.z).y;
        std::snprintf(buf, sizeof(buf), "LVL %d", world.levelAt(ix, iz));
        float tw = r.uiTextWidth(buf, 1.35f);
        r.uiText(buf, mapX + panelW - 8.0f - tw, mapY + 7.0f, 1.35f, glm::vec4(0.72f, 0.69f, 0.48f, 0.8f));
    }

    float gridX = mapX + pad;
    float gridY = mapY + header + pad;
    float cellPx = gridSize / float(world.cellsX);
    r.uiRect(gridX, gridY, gridSize, gridSize, glm::vec4(0.0f, 0.0f, 0.0f, 0.25f));

    for (int iz = 0; iz < world.cellsZ; ++iz)
        for (int ix = 0; ix < world.cellsX; ++ix)
        {
            if (!world.isOpen(ix, iz))
                continue;
            int lv = world.levelAt(ix, iz);
            glm::vec4 c;
            if (lv >= 1)
                c = glm::vec4(0.96f, 0.91f, 0.62f, 0.95f);
            else if (lv == 0)
                c = glm::vec4(0.78f, 0.72f, 0.44f, 0.92f);
            else
                c = glm::vec4(0.42f, 0.48f, 0.47f, 0.90f);

            float px = gridX + float(ix) * cellPx;
            float py = gridY + float(iz) * cellPx;
            r.uiRect(px, py, cellPx - 0.7f, cellPx - 0.7f, c);
        }

    // 玩家位置与朝向
    float fx = camPos.x / World::CELL + float(world.cellsX) * 0.5f;
    float fz = camPos.z / World::CELL + float(world.cellsZ) * 0.5f;
    float px = gridX + fx * cellPx;
    float py = gridY + fz * cellPx;

    float rad = yawDeg * 3.14159265f / 180.0f;
    glm::vec2 fwd(std::cos(rad), std::sin(rad));
    glm::vec2 side(-fwd.y, fwd.x);
    float s = cellPx * 0.8f;
    glm::vec2 tip(px + fwd.x * s * 1.25f, py + fwd.y * s * 1.25f);
    glm::vec2 l(px - fwd.x * s * 0.35f + side.x * s * 0.65f, py - fwd.y * s * 0.35f + side.y * s * 0.65f);
    glm::vec2 rr(px - fwd.x * s * 0.35f - side.x * s * 0.65f, py - fwd.y * s * 0.35f - side.y * s * 0.65f);
    r.uiTriangle(tip, l, rr, glm::vec4(1.0f, 0.48f, 0.18f, 0.95f));
}

// --------------------------------------------------------------------------
const char* fogModeName(int m)
{
    return m == 0 ? "LINEAR" : (m == 1 ? "EXP" : "EXP2");
}

void drawHud(Renderer& r, const World& world, const glm::vec3& camPos, float yaw,
             float fps, float exposureHint, int theme, int fogMode)
{
    float s = 2.6f;
    glm::vec4 c(0.95f, 0.92f, 0.71f, 0.92f);
    glm::vec4 dim(0.78f, 0.74f, 0.55f, 0.88f);

    char l1[80], l2[80], l3[128];
    std::snprintf(l1, sizeof(l1), "FPS %d", int(fps + 0.5f));
    std::snprintf(l2, sizeof(l2), "POS %.1f  %.2f  %.1f", camPos.x, camPos.y, camPos.z);
    int cx = world.worldToCell(camPos.x, camPos.z).x;
    int cz = world.worldToCell(camPos.x, camPos.z).y;
    std::snprintf(l3, sizeof(l3), "SEED %d   LVL %d   CORR %d   BRANCH %d",
                  world.seed, world.levelAt(cx, cz), world.corridorCount(), world.branchCount());

    // 半透明底衬，保证在白墙前也能读清
    float panelW = std::max(r.uiTextWidth(l2, s), r.uiTextWidth(l3, s * 0.85f)) + 26.0f;
    r.uiRect(12.0f, 8.0f, panelW, 96.0f, glm::vec4(0.02f, 0.02f, 0.014f, 0.34f));
    r.uiRect(12.0f, 8.0f, 2.0f, 96.0f, glm::vec4(0.85f, 0.75f, 0.35f, 0.55f));

    r.uiText(l1, 22.0f, 18.0f, s, c);
    r.uiText(l2, 22.0f, 18.0f + 11.0f * s, s, c);
    r.uiText(l3, 22.0f, 18.0f + 22.0f * s, s * 0.85f, dim);

    // 底部操作提示
    r.uiText("WASD MOVE   SHIFT RUN   MOUSE LOOK   -/+ SENS   F2 THEME   F12 SHOT   R REBUILD   ESC EXIT",
             22.0f, float(r.height()) - 26.0f, 1.9f, glm::vec4(0.82f, 0.78f, 0.58f, 0.70f));

    // 右下角一行小字：当前主题与曝光，说明这是 HDR + 后期的画面
    char exp[64];
    std::snprintf(exp, sizeof(exp), "%s  FOG %s  EXP %.2f",
                  theme == 0 ? "BACKROOMS" : "FOREST", fogModeName(fogMode), exposureHint);
    float tw = r.uiTextWidth(exp, 1.5f);
    // 放在操作提示的上一行右对齐，窗口变窄时也不会和提示文字撞在一起
    r.uiText(exp, float(r.width()) - 20.0f - tw, float(r.height()) - 50.0f, 1.5f,
             glm::vec4(0.65f, 0.62f, 0.48f, 0.55f));

    (void)yaw;
}

// --------------------------------------------------------------------------
struct App
{
    World    world;
    Renderer renderer;
    Camera   camera;
    glm::vec3 pos = glm::vec3(0.0f);
    float    yaw = 0.0f, pitch = 0.0f;      // 当前（平滑后）的视角
    float    yawT = 0.0f, pitchT = 0.0f;    // 鼠标累加出来的目标视角
    float    velF = 0.0f, velR = 0.0f;
    float    bobPhase = 0.0f;
    bool     cursorCaptured = true;
    int      seed = 0;
    std::vector<uint8_t> shotPending;
};

// --------------------------------------------------------------------------
void applyCamera(App& app, const glm::vec3& pos, float yaw, float pitch)
{
    app.pos   = pos;
    app.yaw   = yaw;
    app.pitch = pitch;
    app.yawT  = yaw;
    app.pitchT = pitch;
    app.camera = Camera(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), yaw, pitch);
    app.camera.Position = pos;
}
} // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    int         seed      = -1;
    bool        shotMode  = false;
    std::string shotDir   = "screenshots";
    int         winW = 1600, winH = 900;
    int         theme = 1;              // 0 = 后室，1 = 密林（默认）
    int         fogMode = 2;            // 0 = 线性雾，1 = 指数雾，2 = 指数平方雾（默认）
    float       sens  = 0.032f;          // 度 / 像素

    for (int i = 1; i < argc; ++i)
    {
        std::string a = argv[i];
        if (a == "--shots")
        {
            shotMode = true;
            if (i + 1 < argc && argv[i + 1][0] != '-')
                shotDir = argv[++i];
        }
        else if (a == "--seed" && i + 1 < argc)
            seed = std::atoi(argv[++i]);
        else if (a == "--theme" && i + 1 < argc)
        {
            std::string t = argv[++i];
            theme = (t == "backrooms" || t == "0") ? 0 : 1;
        }
        else if (a == "--fog" && i + 1 < argc)
        {
            std::string m = argv[++i];
            if (m == "linear" || m == "0")      fogMode = 0;
            else if (m == "exp" || m == "1")    fogMode = 1;
            else                                 fogMode = 2;
        }
        else if (a == "--sens" && i + 1 < argc)
            sens = float(atof(argv[++i]));
        else if (a == "--size" && i + 1 < argc)
        {
            std::sscanf(argv[++i], "%dx%d", &winW, &winH);
        }
        else if (a == "--help" || a == "-h")
        {
            std::cout << "Sublevel Zero\n"
                         "  --seed <n>          指定随机种子\n"
                         "  --theme <name>      forest（默认）| backrooms\n"
                         "  --fog <model>       exp2（默认）| exp | linear\n"
                         "  --sens <deg/px>     鼠标灵敏度，默认 0.032\n"
                         "  --shots [dir]       巡场截图模式（无交互，输出 8 张 PNG 后退出）\n"
                         "  --size <WxH>        窗口尺寸，默认 1600x900\n";
            return 0;
        }
    }

    if (!glfwInit())
    {
        std::cerr << "glfwInit failed\n";
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 0);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
    if (shotMode)
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

    GLFWwindow* window = glfwCreateWindow(winW, winH, "Sublevel Zero", nullptr, nullptr);
    if (!window)
    {
        std::cerr << "Failed to create GLFW window\n";
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(shotMode ? 0 : 1);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cerr << "Failed to initialize GLAD\n";
        return 1;
    }
    std::cout << "[GL] " << glGetString(GL_VERSION) << " | " << glGetString(GL_RENDERER) << "\n";

    App app;
    app.seed = (seed >= 0) ? seed : int(std::random_device{}());
    app.world.generate(app.seed);

    std::string shaderDir = resolveShaderDir();
    if (!app.renderer.init(shaderDir))
    {
        std::cerr << "Renderer init failed (shaders: " << shaderDir << ")\n";
        return 1;
    }
    int fbw = 0, fbh = 0;
    glfwGetFramebufferSize(window, &fbw, &fbh);
    app.renderer.resize(fbw, fbh);
    app.renderer.setTheme(theme);
    app.renderer.setFogMode(fogMode);
    app.renderer.uploadWorld(app.world);
    glfwSetWindowUserPointer(window, &app.renderer);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);

    applyCamera(app, app.world.spawnPos(), app.world.spawnYaw(), -0.02f);

    // ------------------------- 巡场截图模式 -------------------------
    if (shotMode)
    {
        std::filesystem::create_directories(shotDir);
        glfwPollEvents();
        int aspectW = fbw, aspectH = fbh;
        for (const TourSpot& spot : app.world.spots())
        {
            applyCamera(app, spot.pos, spot.yaw, spot.pitch);
            glm::mat4 proj = glm::perspective(glm::radians(64.0f),
                                             float(aspectW) / float(std::max(1, aspectH)), 0.05f, 400.0f);
            glm::mat4 view = app.camera.GetViewMatrix();
            glm::mat4 vp   = proj * view;

            app.renderer.beginScene(theme == 0 ? glm::vec3(0.02f, 0.02f, 0.018f) : glm::vec3(0.008f, 0.012f, 0.008f));
            app.renderer.drawWorld(app.world, vp, app.pos, 4.0, app.world.fogDensityAt(app.pos.y));
            app.renderer.endSceneAndPost(4.0, 1.30f, 0.42f, 0.042f, 0.85f);

            app.renderer.uiClear();
            drawHud(app.renderer, app.world, app.pos, app.yaw, 60.0f, 1.30f, theme, fogMode);
            drawMinimap(app.renderer, app.world, app.pos, app.yaw);
            app.renderer.drawUi();

            std::string path = shotDir + "/" + spot.id + ".png";
            bool ok = app.renderer.capturePng(path);
            std::cout << "[Shot] " << (ok ? "OK  " : "FAIL") << path << "  (" << spot.label << ")\n";
            glfwSwapBuffers(window);
        }
        app.renderer.shutdown();
        glfwDestroyWindow(window);
        glfwTerminate();
        return 0;
    }

    // ------------------------- 交互模式 -------------------------
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    if (glfwRawMouseMotionSupported())
        glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    app.camera.MouseSensitivity = 1.0f;   // 角度由下面的目标角 + 平滑统一换算
    double lastMouseX = 0.0, lastMouseY = 0.0;
    glfwGetCursorPos(window, &lastMouseX, &lastMouseY);

    double lastTime = glfwGetTime();
    double fpsAvg = 60.0;
    double titleTimer = 0.0;
    double hudTimer = 0.0;
    double scaleTimer = 0.0;
    float  shownFps = 60.0f;
    float  shownX = app.pos.x, shownY = app.pos.y, shownZ = app.pos.z;
    bool   escPrev = false;
    bool   f12Prev = false, rPrev = false, f2Prev = false;
    bool   sensDownPrev = false, sensUpPrev = false;

    while (!glfwWindowShouldClose(window))
    {
        double now = glfwGetTime();
        float  dt  = float(std::min(0.05, now - lastTime));
        lastTime = now;

        glfwPollEvents();

        // ---- 输入 ----
        bool esc = glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS;
        if (esc && !escPrev)
        {
            if (app.cursorCaptured)
            {
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                app.cursorCaptured = false;
            }
            else
                glfwSetWindowShouldClose(window, true);
        }
        escPrev = esc;

        bool rKey = glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS;
        if (rKey && !rPrev)
        {
            app.seed = int(std::random_device{}());
            app.world.generate(app.seed);
            app.renderer.uploadWorld(app.world);
            applyCamera(app, app.world.spawnPos(), app.world.spawnYaw(), -0.02f);
            app.velF = app.velR = 0.0f;
            std::cout << "[World] rebuilt with seed " << app.seed << "\n";
        }
        rPrev = rKey;

        bool f12 = glfwGetKey(window, GLFW_KEY_F12) == GLFW_PRESS;
        if (f12 && !f12Prev)
        {
            std::filesystem::create_directories("screenshots");
            char name[256];
            std::snprintf(name, sizeof(name), "screenshots/frame_%03d.png", int(glfwGetTime()) % 1000);
            std::cout << "[Shot] " << (app.renderer.capturePng(name) ? "saved " : "failed ") << name << "\n";
        }
        f12Prev = f12;

        // 释放鼠标后，点击窗口重新捕获
        if (!app.cursorCaptured && glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS)
        {
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            if (glfwRawMouseMotionSupported())
                glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
            app.cursorCaptured = true;
            glfwGetCursorPos(window, &lastMouseX, &lastMouseY);
        }

        // 灵敏度微调：- 降 25%，= 升 25%（不用重开程序）
        bool sensDown = glfwGetKey(window, GLFW_KEY_MINUS) == GLFW_PRESS;
        bool sensUp   = glfwGetKey(window, GLFW_KEY_EQUAL) == GLFW_PRESS;
        if (sensDown && !sensDownPrev)
        {
            sens = std::max(0.006f, sens * 0.75f);
            std::cout << "[Input] sensitivity = " << sens << " deg/px\n";
        }
        if (sensUp && !sensUpPrev)
        {
            sens = std::min(0.120f, sens * 1.25f);
            std::cout << "[Input] sensitivity = " << sens << " deg/px\n";
        }
        sensDownPrev = sensDown;
        sensUpPrev   = sensUp;

        // F2 在“密林 / 后室”两种主题之间切换
        bool f2 = glfwGetKey(window, GLFW_KEY_F2) == GLFW_PRESS;
        if (f2 && !f2Prev)
            app.renderer.setTheme(app.renderer.theme() == 0 ? 1 : 0);
        f2Prev = f2;


        if (app.cursorCaptured)
        {
            double mx, my;
            glfwGetCursorPos(window, &mx, &my);
            float dx = float(mx - lastMouseX);
            float dy = float(my - lastMouseY);
            lastMouseX = mx;
            lastMouseY = my;
            // 原生鼠标事件下，只有光标被窗口切换等情况才会出现巨大跳变，直接丢弃
            if (std::abs(dx) < 1200.0f && std::abs(dy) < 1200.0f)
            {
                // 只累加“目标视角”：鼠标上推视角上抬（dy 取反），真正的转动交给下面的平滑
                app.yawT += dx * sens;
                app.pitchT = std::clamp(app.pitchT - dy * sens, -89.0f, 89.0f);
            };
        }

        // ---- 视角平滑：目标角以 45 毫秒的时间常数逼近，抵消帧时间抖动与指针突跳 ----
        {
            float k = 1.0f - std::exp(-dt / 0.020f);
            float dyaw = app.yawT - app.yaw;
            if (dyaw > 180.0f)  dyaw -= 360.0f;
            if (dyaw < -180.0f) dyaw += 360.0f;
            app.yaw   += dyaw * k;      // 不做 180 度包裹，避免相机角度差出 360 度
            app.pitch += (app.pitchT - app.pitch) * k;
            app.camera.ProcessMouseMovement(app.yaw - app.camera.Yaw, app.pitch - app.camera.Pitch);
        }

        // ---- 移动 ----
        float speed = 3.0f;
        if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS)
            speed = 5.1f;
        float targetF = 0.0f, targetR = 0.0f;
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) targetF += 1.0f;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) targetF -= 1.0f;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) targetR -= 1.0f;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) targetR += 1.0f;
        float len = std::sqrt(targetF * targetF + targetR * targetR);
        if (len > 0.001f)
        {
            targetF /= len;
            targetR /= len;
        }
        float accel = 12.0f;
        app.velF += (targetF * speed - app.velF) * std::min(1.0f, accel * dt);
        app.velR += (targetR * speed - app.velR) * std::min(1.0f, accel * dt);

        float rad = app.camera.Yaw * 3.14159265f / 180.0f;
        glm::vec3 fwd(std::cos(rad), 0.0f, std::sin(rad));
        glm::vec3 rgt(-fwd.z, 0.0f, fwd.x);

        glm::vec3 delta = (fwd * app.velF + rgt * app.velR) * dt;
        const float radius = 0.34f;

        float nx = app.pos.x + delta.x;
        if (app.world.canStand(nx, app.pos.z, radius))
            app.pos.x = nx;
        else
            app.velF *= 0.4f, app.velR *= 0.4f;

        float nz = app.pos.z + delta.z;
        if (app.world.canStand(app.pos.x, nz, radius))
            app.pos.z = nz;
        else
            app.velF *= 0.4f, app.velR *= 0.4f;

        // 贴合地面高度（坡道自动上下），并做头部浮动
        float floorY = app.world.floorHeightAt(app.pos.x, app.pos.z);
        float speedNow = std::sqrt(app.velF * app.velF + app.velR * app.velR);
        app.bobPhase += dt * speedNow * 3.4f;
        float bob = std::sin(app.bobPhase) * 0.017f * std::min(1.0f, speedNow / 3.0f);
        float breathe = std::sin(float(now) * 1.25f) * 0.006f;

        app.camera.Position = glm::vec3(app.pos.x, floorY + World::EYE_H + bob + breathe, app.pos.z);
        app.camera.Front = glm::normalize(glm::vec3(
            std::cos(glm::radians(app.camera.Yaw)) * std::cos(glm::radians(app.camera.Pitch)),
            std::sin(glm::radians(app.camera.Pitch)),
            std::sin(glm::radians(app.camera.Yaw)) * std::cos(glm::radians(app.camera.Pitch))));

        // ---- 统计 ----
        double inst = 1.0 / std::max(1e-6, double(dt));
        fpsAvg = fpsAvg * 0.92 + inst * 0.08;
        titleTimer += dt;
        hudTimer += dt;
        if (hudTimer > 0.25)
        {
            hudTimer = 0.0;
            shownFps = float(fpsAvg);
            shownX = app.camera.Position.x;
            shownY = app.camera.Position.y;
            shownZ = app.camera.Position.z;
        }
        if (titleTimer > 0.4)
        {
            titleTimer = 0.0;
            char title[256];
            std::snprintf(title, sizeof(title),
                          "Sublevel Zero  |  %s  |  FPS %.0f  |  POS %.2f, %.2f, %.2f  |  SEED %d  |  RES %d%%  |  SENS %.3f",
                          app.renderer.theme() == 0 ? "BACKROOMS" : "FOREST",
                          fpsAvg, app.camera.Position.x, app.camera.Position.y, app.camera.Position.z, app.seed,
                          int(app.renderer.renderScale() * 100.0f + 0.5f), sens);
            glfwSetWindowTitle(window, title);
        }

        // ---- 动态分辨率：掉帧就降内部分辨率，缓过来再慢慢升回去 ----
        scaleTimer += dt;
        if (scaleTimer > 0.7)
        {
            float rs = app.renderer.renderScale();
            if (fpsAvg < 50.0 && rs > 0.70f)
            {
                app.renderer.setRenderScale(rs - 0.06f);
                scaleTimer = 0.0;
            }
            else if (fpsAvg > 57.5 && rs < 1.0f)
            {
                app.renderer.setRenderScale(rs + 0.03f);
                scaleTimer = 0.0;
            }
        }

        // ---- 渲染 ----
        int w = 0, h = 0;
        glfwGetFramebufferSize(window, &w, &h);
        if (w != app.renderer.width() || h != app.renderer.height())
            app.renderer.resize(w, h);

        glm::mat4 proj = glm::perspective(glm::radians(64.0f), float(w) / float(std::max(1, h)), 0.05f, 400.0f);
        glm::mat4 view = app.camera.GetViewMatrix();
        glm::mat4 vp   = proj * view;

        float fog = app.world.fogDensityAt(app.camera.Position.y);
        glm::vec3 clearCol = (app.renderer.theme() == 0) ? glm::vec3(0.015f, 0.015f, 0.013f)
                                                         : glm::vec3(0.006f, 0.010f, 0.007f);
        app.renderer.beginScene(clearCol);
        app.renderer.drawWorld(app.world, vp, app.camera.Position, now, fog);
        app.renderer.endSceneAndPost(now, 1.30f, 0.42f, 0.042f, 0.85f);

        app.renderer.uiClear();
        drawHud(app.renderer, app.world, glm::vec3(shownX, shownY, shownZ), app.camera.Yaw, shownFps, 1.30f,
                app.renderer.theme(), fogMode);
        drawMinimap(app.renderer, app.world, app.camera.Position, app.camera.Yaw);
        app.renderer.drawUi();

        glfwSwapBuffers(window);
    }

    app.renderer.shutdown();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}






