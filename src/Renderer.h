#pragma once
// ---------------------------------------------------------------------------
// Renderer：几何上传、点光源选择、HDR 渲染、泛光、后期、程序化 HUD、截图
// ---------------------------------------------------------------------------
#include <glad/glad.h>
#include <glm/glm.hpp>

#include <memory>
#include <string>
#include <vector>

#include "Shader.h"
#include "World.h"

struct UiVertex
{
    glm::vec2 pos;    // NDC
    glm::vec2 uv;
    glm::vec4 color;
};

class Renderer
{
public:
    Renderer();
    ~Renderer();

    bool init(const std::string& shaderDir);
    void shutdown();

    void resize(int w, int h);
    void uploadWorld(const World& world);

    void beginScene(const glm::vec3& clearColor);
    void drawWorld(const World& world, const glm::mat4& viewProj,
                   const glm::vec3& camPos, double time, float fogDensity);
    void endSceneAndPost(double time, float exposure, float bloomAmount, float grain, float vignette);

    // ---- HUD（像素坐标，左上原点） ----
    void uiClear() { uiVerts_.clear(); }
    void uiRect(float x, float y, float w, float h, const glm::vec4& color);
    void uiRectOutlined(float x, float y, float w, float h, float thickness, const glm::vec4& fill, const glm::vec4& edge);
    void uiTriangle(const glm::vec2& a, const glm::vec2& b, const glm::vec2& c, const glm::vec4& color);
    void uiText(const std::string& text, float x, float y, float scale, const glm::vec4& color);
    float uiTextWidth(const std::string& text, float scale) const;
    void drawUi();

    bool capturePng(const std::string& path);
    int  width() const { return width_; }
    int  height() const { return height_; }
    int  drawCalls() const { return drawCalls_; }

    // 主题：0 = 后室（默认），1 = 密林
    void setTheme(int t) { theme_ = t; }
    int  theme() const { return theme_; }

    // 雾模型：0 = 线性雾，1 = 指数雾，2 = 指数平方雾（默认）
    void setFogMode(int m) { fogMode_ = m; }
    int  fogMode() const { return fogMode_; }

    // 动态分辨率：场景以 renderScale 倍渲染，再在后期的全屏三角里线性放大
    void  setRenderScale(float s);
    float renderScale() const { return renderScale_; }

private:
    void createFontTexture();
    void createTargets(int w, int h);
    void destroyTargets();
    void fullscreenTriangle();

    // 字体图集中最后一个 8x8 单元格是纯白，用于纯色矩形
    float whiteU() const { return (15.0f * 8.0f + 4.0f) / 128.0f; }
    float whiteV() const { return (7.0f * 8.0f + 4.0f) / 64.0f; }

    std::unique_ptr<Shader> worldShader_;
    std::unique_ptr<Shader> postShader_;
    std::unique_ptr<Shader> blurShader_;
    std::unique_ptr<Shader> uiShader_;

    GLuint worldVAO_ = 0;
    GLuint worldVBO_ = 0;
    GLsizei worldCount_ = 0;

    GLuint sceneFBO_ = 0;
    GLuint sceneColor_ = 0;
    GLuint sceneDepth_ = 0;

    GLuint bloomFBO_[2] = { 0, 0 };
    GLuint bloomTex_[2] = { 0, 0 };
    int    bloomW_ = 0, bloomH_ = 0;

    GLuint emptyVAO_ = 0;

    GLuint fontTex_ = 0;
    GLuint uiVAO_ = 0;
    GLuint uiVBO_ = 0;
    std::vector<UiVertex> uiVerts_;

    int width_ = 0, height_ = 0;
    int sceneW_ = 0, sceneH_ = 0;      // 实际渲染尺寸（动态分辨率）
    float renderScale_ = 1.0f;
    int theme_ = 0;
    int fogMode_ = 2;     // 0 = 线性，1 = 指数，2 = 指数平方（默认）
    int drawCalls_ = 0;
    int debugMode_ = 0;   // 环境变量 SZ_DEBUG=1 时按材质着色，便于排查几何
    bool ready_ = false;
};
