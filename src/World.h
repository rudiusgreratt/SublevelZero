#pragma once
// ---------------------------------------------------------------------------
// Sublevel Zero - 程序化“后室”世界
// 负责：随机布局（走廊/坡道/分支/房间）、高度场、碰撞、灯光布置、
//       顶点数据生成、巡场相机预设。
// ---------------------------------------------------------------------------
#include <glm/glm.hpp>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

struct WorldVertex
{
    glm::vec3 pos;
    glm::vec3 nrm;
    glm::vec2 uv;
    float     mat;   // 0 地毯 1 吊顶 2 墙纸 3 灯管 4 木器 5 深色
    float     aux;   // 表面色差 / 灯管亮度
};

struct LampInfo
{
    glm::vec3 pos;
    glm::vec3 color;
    float     intensity;
    float     radius;
    float     phase;
    int       state;   // 0 常亮 1 闪烁 2 熄灭 3 应急红
    int       cellIdx;
};

struct TourSpot
{
    std::string id;
    std::string label;
    glm::vec3   pos;
    float       yaw;     // 角度制
    float       pitch;
};

class World
{
public:
    // 尺寸约定：一格 3.8m，层高 3.35m，层差 1.55m
    static constexpr float CELL    = 3.8f;
    static constexpr float CEIL_H  = 3.35f;
    static constexpr float LEVEL_H = 1.55f;
    static constexpr float EYE_H   = 1.62f;

    int cellsX = 33;
    int cellsZ = 33;
    int seed   = 0;

    void generate(int seedValue);

    // ---- 查询 ----
    int   idx(int ix, int iz) const { return iz * cellsX + ix; }
    bool  inBounds(int ix, int iz) const { return ix >= 0 && iz >= 0 && ix < cellsX && iz < cellsZ; }
    bool  isOpen(int ix, int iz) const;
    int   levelAt(int ix, int iz) const;
    float nodeHeight(int nx, int nz) const;
    float floorHeightAt(float wx, float wz) const;
    float ceilingHeightAt(float wx, float wz) const;
    bool  canStand(float wx, float wz, float radius) const;
    glm::vec2 cellCenter(int ix, int iz) const;
    glm::ivec2 worldToCell(float wx, float wz) const;
    float     nodeX(int nx) const { return (float(nx) - cellsX * 0.5f) * CELL; }
    float     nodeZ(int nz) const { return (float(nz) - cellsZ * 0.5f) * CELL; }

    // ---- 输出 ----
    const std::vector<WorldVertex>& mesh() const { return vertices_; }
    const std::vector<LampInfo>&    lamps() const { return lamps_; }
    const std::vector<TourSpot>&    spots() const { return spots_; }
    // 光柱（附加混合）在世界网格中的起始顶点下标，-1 表示没有光柱
    int shaftVertStart() const { return shaftStart_; }
    int shaftVertCount() const { return shaftStart_ < 0 ? 0 : (int)vertices_.size() - shaftStart_; }
    glm::vec3 spawnPos() const { return spawnPos_; }
    float     spawnYaw() const { return spawnYaw_; }

    int   corridorCount() const { return corridorCount_; }
    int   branchCount() const { return branchCount_; }
    int   openCellCount() const { return openCount_; }
    int   minLevel() const { return minLevel_; }
    int   maxLevel() const { return maxLevel_; }
    int   lampCount() const { return (int)lamps_.size(); }
    float flicker(int lampIndex, double time) const;
    float fogDensityAt(float camY) const;

private:
    struct Run { int x0, z0, dir, len; bool branch; };
    struct Prop { int ix, iz, dir; int kind; };   // kind 0 椅子 1 门洞

    std::vector<uint8_t> open_;
    std::vector<int>     level_;
    std::vector<float>   nodeH_;
    std::vector<Run>     runs_;
    std::vector<Prop>    props_;
    std::vector<WorldVertex> vertices_;
    std::vector<LampInfo>    lamps_;
    std::vector<TourSpot>    spots_;
    std::vector<int>         lampCell_;
    std::vector<uint8_t>     hasLamp_;

    glm::vec3 spawnPos_ = glm::vec3(0.0f);
    float     spawnYaw_ = 0.0f;
    int corridorCount_ = 0, branchCount_ = 0, openCount_ = 0;
    int shaftStart_ = -1;
    int minLevel_ = 0, maxLevel_ = 0;
    float fogDensity_ = 0.052f;

    std::mt19937 rng_;
    int rnd(int n) { return n <= 0 ? 0 : int(rng_() % unsigned(n)); }
    float rndf() { return float(rng_() % 100000u) / 100000.0f; }

    void carve(int ix, int iz);
    void carveRun(int& x, int& z, int dir, int len, bool branch);
    void carveRoom(int cx, int cz, int w, int h);
    void assignLevels();
    void buildNodeHeights();
    void placeLamps();
    void placeProps();
    void buildMesh();
    void buildSpots();
    void pruneUnreachable();

    void addQuad(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3,
                 const glm::vec3& n, const glm::vec2& uv0, const glm::vec2& uv1,
                 const glm::vec2& uv2, const glm::vec2& uv3, float mat, float aux);
    void addBox(const glm::vec3& center, const glm::vec3& halfSize, float yaw,
                float matSeat, float matLegs, float aux);
    void addWall(int ix, int iz, int dir, float aux);
    bool hasOpenNeighbour(int ix, int iz) const;
    int  openNeighbourCount(int ix, int iz) const;
};

