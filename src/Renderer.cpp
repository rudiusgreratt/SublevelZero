#include "Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>

#include "Font5x7.h"
#include "PngWriter.h"

namespace
{
GLuint makeTexture(int w, int h, GLint internalFormat, GLenum format, GLenum type, const void* data, bool linear)
{
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, w, h, 0, format, type, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return id;
}

float dist2(const glm::vec3& a, const glm::vec3& b)
{
    glm::vec3 d = a - b;
    return d.x * d.x + d.y * d.y + d.z * d.z;
}
} // namespace

Renderer::Renderer() {}
Renderer::~Renderer() { shutdown(); }

bool Renderer::init(const std::string& shaderDir)
{
    try
    {
        worldShader_ = std::make_unique<Shader>((shaderDir + "/world.vert").c_str(),
                                                (shaderDir + "/world.frag").c_str());
        postShader_  = std::make_unique<Shader>((shaderDir + "/post.vert").c_str(),
                                                (shaderDir + "/post.frag").c_str());
        blurShader_  = std::make_unique<Shader>((shaderDir + "/post.vert").c_str(),
                                                (shaderDir + "/blur.frag").c_str());
        uiShader_    = std::make_unique<Shader>((shaderDir + "/ui.vert").c_str(),
                                                (shaderDir + "/ui.frag").c_str());
    }
    catch (const std::exception& e)
    {
        std::cerr << "[Renderer] shader load failed: " << e.what() << "\n";
        return false;
    }

    // 世界几何
    glGenVertexArrays(1, &worldVAO_);
    glGenBuffers(1, &worldVBO_);
    glBindVertexArray(worldVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, worldVBO_);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(WorldVertex), (void*)offsetof(WorldVertex, pos));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(WorldVertex), (void*)offsetof(WorldVertex, nrm));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(WorldVertex), (void*)offsetof(WorldVertex, uv));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(WorldVertex), (void*)offsetof(WorldVertex, mat));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, sizeof(WorldVertex), (void*)offsetof(WorldVertex, aux));
    glEnableVertexAttribArray(4);
    glBindVertexArray(0);

    // 全屏三角
    glGenVertexArrays(1, &emptyVAO_);

    // HUD
    glGenVertexArrays(1, &uiVAO_);
    glGenBuffers(1, &uiVBO_);
    glBindVertexArray(uiVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, uiVBO_);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(UiVertex), (void*)offsetof(UiVertex, pos));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(UiVertex), (void*)offsetof(UiVertex, uv));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(UiVertex), (void*)offsetof(UiVertex, color));
    glEnableVertexAttribArray(2);
    glBindVertexArray(0);

    createFontTexture();

    if (const char* dbg = std::getenv("SZ_DEBUG"))
        debugMode_ = std::atoi(dbg);

    glDisable(GL_CULL_FACE);
    ready_ = true;
    return true;
}

void Renderer::shutdown()
{
    if (sceneFBO_)
        destroyTargets();
    if (fontTex_)
        glDeleteTextures(1, &fontTex_);
    if (uiVBO_)
        glDeleteBuffers(1, &uiVBO_);
    if (uiVAO_)
        glDeleteVertexArrays(1, &uiVAO_);
    if (worldVBO_)
        glDeleteBuffers(1, &worldVBO_);
    if (worldVAO_)
        glDeleteVertexArrays(1, &worldVAO_);
    if (emptyVAO_)
        glDeleteVertexArrays(1, &emptyVAO_);
    fontTex_ = uiVBO_ = uiVAO_ = worldVBO_ = worldVAO_ = emptyVAO_ = sceneFBO_ = 0;
    ready_ = false;
}

void Renderer::createFontTexture()
{
    const int cols = 16, rows = 8, cell = 8;
    const int W = cols * cell, H = rows * cell;
    std::vector<unsigned char> data(size_t(W) * H, 0);

    int count = font5x7::LAST - font5x7::FIRST + 1;
    for (int i = 0; i < count; ++i)
    {
        int cx = (i % cols) * cell;
        int cy = (i / cols) * cell;
        for (int gy = 0; gy < font5x7::HEIGHT; ++gy)
        {
            unsigned char bits = font5x7::GLYPHS[i][gy];
            for (int gx = 0; gx < font5x7::WIDTH; ++gx)
            {
                if (bits & (1u << (4 - gx)))
                {
                    int ty = H - 1 - (cy + gy);   // 纹理坐标原点在左下
                    data[size_t(ty) * W + (cx + gx)] = 255;
                }
            }
        }
    }
    // 最后一个单元格铺满白色，供纯色矩形采样
    for (int y = 0; y < cell; ++y)
        for (int x = 0; x < cell; ++x)
            data[size_t(rows - 1) * cell * W + (cols - 1) * cell + y * W + x] = 255;

    fontTex_ = makeTexture(W, H, GL_R8, GL_RED, GL_UNSIGNED_BYTE, data.data(), false);
}

void Renderer::destroyTargets()
{
    glDeleteFramebuffers(1, &sceneFBO_);
    glDeleteTextures(1, &sceneColor_);
    glDeleteRenderbuffers(1, &sceneDepth_);
    for (int i = 0; i < 2; ++i)
    {
        if (bloomFBO_[i])
            glDeleteFramebuffers(1, &bloomFBO_[i]);
        if (bloomTex_[i])
            glDeleteTextures(1, &bloomTex_[i]);
        bloomFBO_[i] = bloomTex_[i] = 0;
    }
    sceneFBO_ = sceneColor_ = sceneDepth_ = 0;
}

void Renderer::createTargets(int w, int h)
{
    if (w <= 0 || h <= 0)
        return;
    destroyTargets();

    sceneW_ = std::max(1, int(w * renderScale_));
    sceneH_ = std::max(1, int(h * renderScale_));

    sceneColor_ = makeTexture(sceneW_, sceneH_, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, true);
    glGenRenderbuffers(1, &sceneDepth_);
    glBindRenderbuffer(GL_RENDERBUFFER, sceneDepth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, sceneW_, sceneH_);

    glGenFramebuffers(1, &sceneFBO_);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFBO_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneColor_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, sceneDepth_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "[Renderer] scene FBO incomplete\n";

    bloomW_ = std::max(1, sceneW_ / 4);
    bloomH_ = std::max(1, sceneH_ / 4);
    for (int i = 0; i < 2; ++i)
    {
        bloomTex_[i] = makeTexture(bloomW_, bloomH_, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, true);
        glGenFramebuffers(1, &bloomFBO_[i]);
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFBO_[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloomTex_[i], 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            std::cerr << "[Renderer] bloom FBO incomplete\n";
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::resize(int w, int h)
{
    width_  = w;
    height_ = h;
    createTargets(w, h);
}

void Renderer::setRenderScale(float s)
{
    s = std::min(1.0f, std::max(0.5f, s));
    if (std::abs(s - renderScale_) < 0.004f)
        return;
    renderScale_ = s;
    if (width_ > 0 && height_ > 0)
        createTargets(width_, height_);
}

void Renderer::uploadWorld(const World& world)
{
    worldCount_ = (GLsizei)world.mesh().size();
    glBindBuffer(GL_ARRAY_BUFFER, worldVBO_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(WorldVertex) * world.mesh().size(),
                 world.mesh().empty() ? nullptr : world.mesh().data(), GL_STATIC_DRAW);
}

void Renderer::beginScene(const glm::vec3& clearColor)
{
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFBO_);
    glViewport(0, 0, sceneW_, sceneH_);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glClearColor(clearColor.r, clearColor.g, clearColor.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Renderer::drawWorld(const World& world, const glm::mat4& viewProj,
                         const glm::vec3& camPos, double time, float fogDensity)
{
    if (worldCount_ == 0)
        return;

    worldShader_->use();
    worldShader_->setMat4("uViewProj", viewProj);
    worldShader_->setVec3("uCamPos", camPos);
    worldShader_->setFloat("uTime", float(time));
    worldShader_->setFloat("uFogDensity", fogDensity);
    // 线性雾的起止距离按密度反推：密度 0.05 时约 1.2 米起、35 米到头，
    // 与指数平方雾在半程处的浓度大体对齐，切换时只是曲线形状变化，不是整幅变灰。
    float fogNear = 0.06f / std::max(0.004f, fogDensity);
    float fogFar  = 1.75f / std::max(0.004f, fogDensity);
    worldShader_->setInt("uFogMode", fogMode_);
    worldShader_->setFloat("uFogNear", fogNear);
    worldShader_->setFloat("uFogFar", fogFar);
    worldShader_->setInt("uTheme", theme_);

    float baseFog = std::min(0.36f, 0.02f + fogDensity * 2.0f);
    if (theme_ == 0)
    {
        worldShader_->setFloat("uAmbient", 0.145f);
        worldShader_->setVec3("uAmbTint", glm::vec3(0.86f, 0.84f, 0.76f));
        worldShader_->setVec3("uFogColor", glm::vec3(baseFog * 0.98f, baseFog * 0.94f, baseFog * 0.80f));
    }
    else
    {
        worldShader_->setFloat("uAmbient", 0.450f);
        worldShader_->setVec3("uAmbTint", glm::vec3(0.62f, 0.70f, 0.56f));
        worldShader_->setVec3("uFogColor", glm::vec3(baseFog * 0.60f, baseFog * 0.70f, baseFog * 0.50f));
    }
    worldShader_->setInt("uDebugMode", debugMode_);
    // 阳光：方向指向太阳，密林从树冠缝里漏下来；后室主题把它压到 0
    worldShader_->setVec3("uSunDir", glm::vec3(0.22f, 1.0f, 0.14f));
    worldShader_->setVec3("uSunColor", glm::vec3(1.0f, 0.88f, 0.62f));
    worldShader_->setFloat("uSunStrength", theme_ == 0 ? 0.0f : 1.0f);

    // 只把离相机最近的若干盏灯送进 shader（点光源按距离衰减）
    struct Cand { float d2; int idx; };
    std::vector<Cand> cands;
    cands.reserve(world.lamps().size());
    for (int i = 0; i < (int)world.lamps().size(); ++i)
    {
        float d = dist2(world.lamps()[i].pos, camPos);
        if (d > 42.0f * 42.0f)
            continue;
        cands.push_back({ d, i });
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d2 < b.d2; });

    const int kMax = 12;
    int count = std::min<int>(kMax, (int)cands.size());
    float posArr[kMax * 3], colArr[kMax * 3], intArr[kMax], radArr[kMax];
    for (int i = 0; i < count; ++i)
    {
        const LampInfo& L = world.lamps()[cands[i].idx];
        posArr[i * 3 + 0] = L.pos.x;
        posArr[i * 3 + 1] = L.pos.y;
        posArr[i * 3 + 2] = L.pos.z;
        colArr[i * 3 + 0] = L.color.r;
        colArr[i * 3 + 1] = L.color.g;
        colArr[i * 3 + 2] = L.color.b;
        float f = (L.state == 2) ? 0.0f : world.flicker(cands[i].idx, time);
        intArr[i] = L.intensity * f;
        radArr[i] = L.radius;
    }
    worldShader_->setInt("uLightCount", count);
    if (count > 0)
    {
        glUniform3fv(glGetUniformLocation(worldShader_->ID, "uLightPos"), count, posArr);
        glUniform3fv(glGetUniformLocation(worldShader_->ID, "uLightColor"), count, colArr);
        glUniform1fv(glGetUniformLocation(worldShader_->ID, "uLightInt"), count, intArr);
        glUniform1fv(glGetUniformLocation(worldShader_->ID, "uLightRadius"), count, radArr);
    }

    glBindVertexArray(worldVAO_);
    int shaftStart = world.shaftVertStart();
    int shaftCount = world.shaftVertCount();
    int opaqueCount = (shaftStart >= 0) ? shaftStart : worldCount_;
    glDrawArrays(GL_TRIANGLES, 0, opaqueCount);
    ++drawCalls_;

    // 光柱：附加混合、不写深度，放在不透明几何之后画
    if (shaftCount > 0)
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDepthMask(GL_FALSE);
        glDrawArrays(GL_TRIANGLES, shaftStart, shaftCount);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        ++drawCalls_;
    }
    glBindVertexArray(0);
}

void Renderer::endSceneAndPost(double time, float exposure, float bloomAmount, float grain, float vignette)
{
    // ---- 泛光：亮部提取 → 横向模糊 → 纵向模糊 ----
    glDisable(GL_DEPTH_TEST);
    blurShader_->use();
    glBindVertexArray(emptyVAO_);

    glBindFramebuffer(GL_FRAMEBUFFER, bloomFBO_[0]);
    glViewport(0, 0, bloomW_, bloomH_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneColor_);
    blurShader_->setInt("uSource", 0);
    blurShader_->setVec2("uTexel", glm::vec2(1.0f / sceneW_, 1.0f / sceneH_));
    blurShader_->setVec2("uDir", glm::vec2(1.0f, 0.0f));
    blurShader_->setInt("uMode", 0);
    blurShader_->setFloat("uThreshold", 0.78f);
    fullscreenTriangle();

    blurShader_->setVec2("uTexel", glm::vec2(1.0f / bloomW_, 1.0f / bloomH_));
    glBindFramebuffer(GL_FRAMEBUFFER, bloomFBO_[1]);
    glBindTexture(GL_TEXTURE_2D, bloomTex_[0]);
    blurShader_->setVec2("uDir", glm::vec2(1.0f, 0.0f));
    blurShader_->setInt("uMode", 1);
    fullscreenTriangle();

    glBindFramebuffer(GL_FRAMEBUFFER, bloomFBO_[0]);
    glBindTexture(GL_TEXTURE_2D, bloomTex_[1]);
    blurShader_->setVec2("uDir", glm::vec2(0.0f, 1.0f));
    fullscreenTriangle();

    // ---- 合成 ----
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width_, height_);
    postShader_->use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneColor_);
    postShader_->setInt("uScene", 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloomTex_[0]);
    postShader_->setInt("uBloom", 1);
    postShader_->setFloat("uExposure", exposure);
    postShader_->setFloat("uBloomAmount", bloomAmount);
    postShader_->setFloat("uTime", float(time));
    postShader_->setFloat("uGrain", grain);
    postShader_->setFloat("uVignette", vignette);
    postShader_->setVec2("uRes", glm::vec2(float(width_), float(height_)));
    fullscreenTriangle();

    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
}

void Renderer::fullscreenTriangle()
{
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

// ------------------------------- HUD --------------------------------------
void Renderer::uiRect(float x, float y, float w, float h, const glm::vec4& color)
{
    if (width_ <= 0 || height_ <= 0)
        return;
    float x0 = x / width_ * 2.0f - 1.0f;
    float y0 = 1.0f - y / height_ * 2.0f;
    float x1 = (x + w) / width_ * 2.0f - 1.0f;
    float y1 = 1.0f - (y + h) / height_ * 2.0f;
    glm::vec2 uv(whiteU(), whiteV());

    UiVertex v;
    v.color = color;
    v.uv    = uv;
    v.pos   = glm::vec2(x0, y0); uiVerts_.push_back(v);
    v.pos   = glm::vec2(x1, y0); uiVerts_.push_back(v);
    v.pos   = glm::vec2(x1, y1); uiVerts_.push_back(v);
    v.pos   = glm::vec2(x0, y0); uiVerts_.push_back(v);
    v.pos   = glm::vec2(x1, y1); uiVerts_.push_back(v);
    v.pos   = glm::vec2(x0, y1); uiVerts_.push_back(v);
}

void Renderer::uiRectOutlined(float x, float y, float w, float h, float t,
                              const glm::vec4& fill, const glm::vec4& edge)
{
    uiRect(x, y, w, h, edge);
    uiRect(x + t, y + t, w - t * 2, h - t * 2, fill);
}

void Renderer::uiTriangle(const glm::vec2& a, const glm::vec2& b, const glm::vec2& c, const glm::vec4& color)
{
    auto toNdc = [&](const glm::vec2& p)
    {
        return glm::vec2(p.x / width_ * 2.0f - 1.0f, 1.0f - p.y / height_ * 2.0f);
    };
    glm::vec2 uv(whiteU(), whiteV());
    UiVertex v;
    v.color = color;
    v.uv    = uv;
    v.pos   = toNdc(a); uiVerts_.push_back(v);
    v.pos   = toNdc(b); uiVerts_.push_back(v);
    v.pos   = toNdc(c); uiVerts_.push_back(v);
}

float Renderer::uiTextWidth(const std::string& text, float scale) const
{
    return text.empty() ? 0.0f : (float(text.size()) * 6.0f * scale - scale);
}

void Renderer::uiText(const std::string& text, float x, float y, float scale, const glm::vec4& color)
{
    const int cols = 16;
    const float cell = 8.0f;
    const float atlasW = 128.0f, atlasH = 64.0f;

    float cursor = x;
    for (char ch : text)
    {
        if (ch == ' ')
        {
            cursor += 6.0f * scale;
            continue;
        }
        int index = (ch < font5x7::FIRST || ch > font5x7::LAST) ? 0 : (ch - font5x7::FIRST);
        int cx = (index % cols) * 8;
        int cy = (index / cols) * 8;

        float u0 = float(cx) / atlasW;
        float u1 = float(cx + font5x7::WIDTH) / atlasW;
        float v1 = float(64 - cy) / atlasH;
        float v0 = float(64 - (cy + font5x7::HEIGHT)) / atlasH;

        float w = font5x7::WIDTH * scale;
        float h = font5x7::HEIGHT * scale;

        auto toNdc = [&](float px, float py)
        {
            return glm::vec2(px / width_ * 2.0f - 1.0f, 1.0f - py / height_ * 2.0f);
        };
        glm::vec2 p0 = toNdc(cursor, y);
        glm::vec2 p1 = toNdc(cursor + w, y);
        glm::vec2 p2 = toNdc(cursor + w, y + h);
        glm::vec2 p3 = toNdc(cursor, y + h);

        UiVertex v;
        v.color = color;
        v.pos = p0; v.uv = glm::vec2(u0, v1); uiVerts_.push_back(v);
        v.pos = p1; v.uv = glm::vec2(u1, v1); uiVerts_.push_back(v);
        v.pos = p2; v.uv = glm::vec2(u1, v0); uiVerts_.push_back(v);
        v.pos = p0; v.uv = glm::vec2(u0, v1); uiVerts_.push_back(v);
        v.pos = p2; v.uv = glm::vec2(u1, v0); uiVerts_.push_back(v);
        v.pos = p3; v.uv = glm::vec2(u0, v0); uiVerts_.push_back(v);

        cursor += 6.0f * scale;
    }
}

void Renderer::drawUi()
{
    if (uiVerts_.empty())
        return;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width_, height_);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    uiShader_->use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fontTex_);
    uiShader_->setInt("uFont", 0);

    glBindVertexArray(uiVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, uiVBO_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(UiVertex) * uiVerts_.size(), uiVerts_.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)uiVerts_.size());
    glBindVertexArray(0);

    glDisable(GL_BLEND);
}

bool Renderer::capturePng(const std::string& path)
{
    std::vector<unsigned char> pixels(size_t(width_) * height_ * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, width_, height_, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    return minipng::writeRGBA(path, pixels.data(), width_, height_, true);
}


