#include "World.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <queue>

namespace
{
const int   DIR_X[4] = { 1, 0, -1, 0 };
const int   DIR_Z[4] = { 0, 1, 0, -1 };
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
} // namespace

// --------------------------------------------------------------------------
bool World::isOpen(int ix, int iz) const
{
    if (!inBounds(ix, iz))
        return false;
    return open_[idx(ix, iz)] != 0;
}

int World::levelAt(int ix, int iz) const
{
    if (!inBounds(ix, iz))
        return 0;
    return level_[idx(ix, iz)];
}

float World::nodeHeight(int nx, int nz) const
{
    if (nx < 0 || nz < 0 || nx > cellsX || nz > cellsZ)
        return 0.0f;
    return nodeH_[(size_t)nz * (cellsX + 1) + nx];
}

glm::vec2 World::cellCenter(int ix, int iz) const
{
    return glm::vec2(nodeX(ix) + CELL * 0.5f, nodeZ(iz) + CELL * 0.5f);
}

glm::ivec2 World::worldToCell(float wx, float wz) const
{
    int ix = int(std::floor(wx / CELL + cellsX * 0.5f));
    int iz = int(std::floor(wz / CELL + cellsZ * 0.5f));
    return glm::ivec2(ix, iz);
}

float World::floorHeightAt(float wx, float wz) const
{
    float fx = wx / CELL + cellsX * 0.5f;
    float fz = wz / CELL + cellsZ * 0.5f;
    int   ix = int(std::floor(fx));
    int   iz = int(std::floor(fz));
    float tx = fx - ix;
    float tz = fz - iz;
    float h00 = nodeHeight(ix, iz);
    float h10 = nodeHeight(ix + 1, iz);
    float h01 = nodeHeight(ix, iz + 1);
    float h11 = nodeHeight(ix + 1, iz + 1);
    float a = h00 + (h10 - h00) * tx;
    float b = h01 + (h11 - h01) * tx;
    return a + (b - a) * tz;
}

float World::ceilingHeightAt(float wx, float wz) const
{
    return floorHeightAt(wx, wz) + CEIL_H;
}

bool World::canStand(float wx, float wz, float radius) const
{
    static const float kOffsets[8][2] = {
        { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f },
        { 0.707f, 0.707f }, { -0.707f, 0.707f }, { 0.707f, -0.707f }, { -0.707f, -0.707f }
    };
    glm::ivec2 c = worldToCell(wx, wz);
    if (!isOpen(c.x, c.y))
        return false;
    for (int i = 0; i < 8; ++i)
    {
        glm::ivec2 n = worldToCell(wx + kOffsets[i][0] * radius, wz + kOffsets[i][1] * radius);
        if (!isOpen(n.x, n.y))
            return false;
    }
    return true;
}

int World::openNeighbourCount(int ix, int iz) const
{
    int n = 0;
    for (int d = 0; d < 4; ++d)
        if (isOpen(ix + DIR_X[d], iz + DIR_Z[d]))
            ++n;
    return n;
}

bool World::hasOpenNeighbour(int ix, int iz) const { return openNeighbourCount(ix, iz) > 0; }

// --------------------------------------------------------------------------
void World::carve(int ix, int iz)
{
    if (inBounds(ix, iz))
        open_[idx(ix, iz)] = 1;
}

void World::carveRun(int& x, int& z, int dir, int len, bool branch)
{
    Run r;
    r.x0   = x;
    r.z0   = z;
    r.dir  = dir;
    r.len  = len;
    r.branch = branch;
    runs_.push_back(r);

    for (int k = 0; k < len; ++k)
        carve(x + DIR_X[dir] * k, z + DIR_Z[dir] * k);

    x = x + DIR_X[dir] * (len - 1);
    z = z + DIR_Z[dir] * (len - 1);
    if (branch)
        ++branchCount_;
    else
        ++corridorCount_;
}

void World::carveRoom(int cx, int cz, int w, int h)
{
    for (int dz = 0; dz < h; ++dz)
        for (int dx = 0; dx < w; ++dx)
        {
            int ix = cx + dx - w / 2;
            int iz = cz + dz - h / 2;
            if (ix >= 1 && iz >= 1 && ix < cellsX - 1 && iz < cellsZ - 1)
                carve(ix, iz);
        }
}

// --------------------------------------------------------------------------
void World::generate(int seedValue)
{
    seed = seedValue;
    rng_.seed(unsigned(seedValue));

    open_.assign(size_t(cellsX) * cellsZ, 0);
    level_.assign(size_t(cellsX) * cellsZ, 0);
    hasLamp_.assign(size_t(cellsX) * cellsZ, 0);
    runs_.clear();
    props_.clear();
    vertices_.clear();
    lamps_.clear();
    spots_.clear();
    lampCell_.clear();
    corridorCount_ = branchCount_ = 0;

    // ---------- 1) 主脊：长走廊 + 连续转弯 ----------
    int x = cellsX / 2, z = cellsZ / 2;
    carve(x, z);
    int dir = rnd(4);

    std::vector<glm::ivec2> spineCells;
    spineCells.push_back(glm::ivec2(x, z));

    int spineRuns = 10 + rnd(5); // 8..11 段主走廊（33×33 的更大地块）
    for (int r = 0; r < spineRuns; ++r)
    {
        int len = 10 + rnd(10); // 8..16 格 → 30..61m
        bool placed = false;
        for (int attempt = 0; attempt < 10 && !placed; ++attempt)
        {
            if (attempt >= 4 && !spineCells.empty())
            {
                // 走到边界了：换一段已有走廊重新起头，让网络铺满整块地
                glm::ivec2 b = spineCells[rnd((int)spineCells.size())];
                x = b.x;
                z = b.y;
                dir = rnd(4);
            }
            int dx = DIR_X[dir], dz = DIR_Z[dir];
            int sxp = x + dx, szp = z + dz;
            int ex = sxp + dx * (len - 1);
            int ez = szp + dz * (len - 1);
            if (sxp >= 1 && szp >= 1 && ex >= 1 && ez >= 1 && ex < cellsX - 1 && ez < cellsZ - 1)
            {
                x = sxp;
                z = szp;
                carveRun(x, z, dir, len, false);
                for (int k = 0; k < len; ++k)
                    spineCells.push_back(glm::ivec2(x - DIR_X[dir] * (len - 1 - k),
                                                    z - DIR_Z[dir] * (len - 1 - k)));
                placed = true;
            }
            else
            {
                dir = (dir + 1 + rnd(2)) % 4;
            }
        }
        if (!placed)
            continue;
        if (rnd(100) < 28)
            dir = (dir + (rnd(2) ? 1 : 3)) % 4; // 转弯（少一些，让走廊能走得更远）
    }

    // ---------- 2) 支线：从主脊任意点分叉 ----------
    int branches = 6 + rnd(5);
    for (int b = 0; b < branches && !spineCells.empty(); ++b)
    {
        glm::ivec2 base = spineCells[rnd((int)spineCells.size())];
        int bdir = rnd(4);
        int blen = 9 + rnd(10);
        bool placed = false;
        for (int attempt = 0; attempt < 10 && !placed; ++attempt)
        {
            if (attempt >= 5)
            {
                base = spineCells[rnd((int)spineCells.size())];
                bdir = rnd(4);
            }
            int dx = DIR_X[bdir], dz = DIR_Z[bdir];
            int sxp = base.x + dx, szp = base.y + dz;
            int ex = sxp + dx * (blen - 1);
            int ez = szp + dz * (blen - 1);
            if (sxp >= 1 && szp >= 1 && ex >= 1 && ez >= 1 && ex < cellsX - 1 && ez < cellsZ - 1)
            {
                x = sxp;
                z = szp;
                carveRun(x, z, bdir, blen, true);
                spineCells.push_back(glm::ivec2(x, z));
                placed = true;
                // 支线再拐一次，制造 “转角”
                if (rnd(100) < 60)
                {
                    int ndir = (bdir + (rnd(2) ? 1 : 3)) % 4;
                    int nlen = 4 + rnd(6);
                    int nx = x + DIR_X[ndir] * 1, nz = z + DIR_Z[ndir] * 1;
                    int ex2 = nx + DIR_X[ndir] * (nlen - 1);
                    int ez2 = nz + DIR_Z[ndir] * (nlen - 1);
                    if (nx >= 1 && nz >= 1 && ex2 >= 1 && ez2 >= 1 && ex2 < cellsX - 1 && ez2 < cellsZ - 1)
                    {
                        int bx = nx, bz = nz;
                        carveRun(bx, bz, ndir, nlen, true);
                        x = bx;
                        z = bz;
                        spineCells.push_back(glm::ivec2(x, z));
                    }
                }
                // 支线尽头开一个小房间
                if (rnd(100) < 65)
                {
                    int w = 2 + rnd(2), h = 2 + rnd(2);
                    carveRoom(x + DIR_X[bdir], z + DIR_Z[bdir], w, h);
                }
            }
            else
            {
                bdir = (bdir + 1 + rnd(2)) % 4;
            }
        }
    }

    // 保证主脊两侧也有分叉：至少一条明确的支路
    if (branchCount_ == 0)
    {
        int cx = cellsX / 2, cz = cellsZ / 2;
        for (int d = 0; d < 4; ++d)
        {
            int nx = cx + DIR_X[d] * 2, nz = cz + DIR_Z[d] * 2;
            if (inBounds(nx, nz))
            {
                int bx = nx, bz = nz;
                if (isOpen(bx, bz))
                {
                    carveRun(bx, bz, d, 5, true);
                    break;
                }
            }
        }
    }

    // ---------- 2b) 补铺：地块要足够大，就从已有走廊各处继续长出新段 ----------
    //      （种子不同时前面几步可能走得比较挤，这一遍把开放格补到 240 个以上）
    int guard = 0;
    while (openCount_ < 230 && guard < 16 && !spineCells.empty())
    {
        ++guard;
        bool carved = false;
        for (int attempt = 0; attempt < 8 && !carved; ++attempt)
        {
            glm::ivec2 base = spineCells[rnd((int)spineCells.size())];
            int bdir = rnd(4);
            int blen = 8 + rnd(8);
            int dx = DIR_X[bdir], dz = DIR_Z[bdir];
            int sxp = base.x + dx, szp = base.y + dz;
            int ex = sxp + dx * (blen - 1), ez = szp + dz * (blen - 1);
            if (sxp >= 1 && szp >= 1 && ex >= 1 && ez >= 1 && ex < cellsX - 1 && ez < cellsZ - 1)
            {
                carveRun(sxp, szp, bdir, blen, true);
                spineCells.push_back(glm::ivec2(ex, ez));
                carved = true;
                if (rnd(100) < 55)
                    carveRoom(ex + DIR_X[bdir], ez + DIR_Z[bdir], 2 + rnd(2), 2 + rnd(2));
            }
        }
    }

    // ---------- 3) 只保留与出生点连通的部分 ----------
    glm::ivec2 spawnCell(cellsX / 2, cellsZ / 2);
    pruneUnreachable();

    // ---------- 4) 分配层高（产生上坡 / 下坡 / 平地） ----------
    assignLevels();

    // ---------- 5) 节点高度场 ----------
    buildNodeHeights();

    // ---------- 6) 出生点 ----------
    glm::vec2 c0 = cellCenter(spawnCell.x, spawnCell.y);
    spawnPos_ = glm::vec3(c0.x, floorHeightAt(c0.x, c0.y) + EYE_H, c0.y);
    {
        // 朝最开阔的一侧
        int bestDir = 0, bestLen = -1;
        for (int d = 0; d < 4; ++d)
        {
            int len = 0;
            for (int k = 1; k <= 12; ++k)
            {
                if (!isOpen(spawnCell.x + DIR_X[d] * k, spawnCell.y + DIR_Z[d] * k))
                    break;
                ++len;
            }
            if (len > bestLen)
            {
                bestLen = len;
                bestDir  = d;
            }
        }
        spawnYaw_ = std::atan2(float(DIR_Z[bestDir]), float(DIR_X[bestDir])) * 180.0f / 3.14159265f;
    }

    // ---------- 7) 道具 / 灯 / 几何 / 巡场机位 ----------
    placeProps();
    placeLamps();
    buildMesh();
    buildSpots();

    openCount_ = 0;
    minLevel_ = 0;
    maxLevel_ = 0;
    for (int iz = 0; iz < cellsZ; ++iz)
        for (int ix = 0; ix < cellsX; ++ix)
            if (isOpen(ix, iz))
            {
                ++openCount_;
                int lv = levelAt(ix, iz);
                minLevel_ = std::min(minLevel_, lv);
                maxLevel_ = std::max(maxLevel_, lv);
            }

    int minX = cellsX, maxX = -1, minZ = cellsZ, maxZ = -1;
    for (int iz = 0; iz < cellsZ; ++iz)
        for (int ix = 0; ix < cellsX; ++ix)
            if (isOpen(ix, iz))
            {
                minX = std::min(minX, ix);
                maxX = std::max(maxX, ix);
                minZ = std::min(minZ, iz);
                maxZ = std::max(maxZ, iz);
            }

    fogDensity_ = 0.050f + 0.004f * rndf();

    std::cout << "[World] seed=" << seed << "  corridors=" << corridorCount_
              << "  branches=" << branchCount_ << "  cells=" << openCount_
              << "  levels=[" << minLevel_ << "," << maxLevel_ << "]"
              << "  verts=" << vertices_.size() << "  lamps=" << lamps_.size()
              << "  extent=" << (maxX - minX + 1) << "x" << (maxZ - minZ + 1) << "\n";
}

// --------------------------------------------------------------------------
void World::pruneUnreachable()
{
    std::vector<uint8_t> reach(size_t(cellsX) * cellsZ, 0);
    std::queue<glm::ivec2> q;
    glm::ivec2 s(cellsX / 2, cellsZ / 2);
    if (isOpen(s.x, s.y))
    {
        reach[idx(s.x, s.y)] = 1;
        q.push(s);
    }
    while (!q.empty())
    {
        glm::ivec2 c = q.front();
        q.pop();
        for (int d = 0; d < 4; ++d)
        {
            int nx = c.x + DIR_X[d], nz = c.y + DIR_Z[d];
            if (isOpen(nx, nz) && !reach[idx(nx, nz)])
            {
                reach[idx(nx, nz)] = 1;
                q.push(glm::ivec2(nx, nz));
            }
        }
    }
    for (size_t i = 0; i < open_.size(); ++i)
        if (open_[i] && !reach[i])
            open_[i] = 0; // 孤岛直接封掉，保证整片空间可走通
}

// --------------------------------------------------------------------------
void World::assignLevels()
{
    std::vector<uint8_t> assigned(size_t(cellsX) * cellsZ, 0);
    float lvlF = 0.0f;

    // 主脊：每段走廊决定一个层高增量，段内线性插值 → 坡道
    for (const Run& r : runs_)
    {
        if (r.branch)
            continue;
        int steps = std::max(1, r.len - 1);
        int delta = 0;
        if (r.len >= 6 && rnd(100) < 52)
        {
            if (lvlF <= 0.0f)
                delta = (lvlF <= -1.0f && rnd(100) < 50) ? +1 : -1;
            else
                delta = -1;
        }
        // 第一段保持平地，先给玩家一个“平坦的走廊起点”
        if (r.x0 == cellsX / 2 && r.z0 == cellsZ / 2)
            delta = 0;

        for (int k = 0; k < r.len; ++k)
        {
            int ix = r.x0 + DIR_X[r.dir] * k;
            int iz = r.z0 + DIR_Z[r.dir] * k;
            if (!isOpen(ix, iz))
                continue;
            int lv = int(std::lround(lvlF + delta * float(k) / float(steps)));
            lv = std::max(-2, std::min(2, lv));
            if (!assigned[idx(ix, iz)])
            {
                level_[idx(ix, iz)] = lv;
                assigned[idx(ix, iz)] = 1;
            }
        }
        lvlF = clampf(lvlF + float(delta), -2.0f, 1.0f);
        if (lvlF <= -2.0f)
            lvlF = 0.0f; // 触底后重新回到 0 层，形成 “下去再上来”
    }

    // 支线：继承分叉点层高，再给一个增量
    for (const Run& r : runs_)
    {
        if (!r.branch)
            continue;
        int ax = r.x0 - DIR_X[r.dir];
        int az = r.z0 - DIR_Z[r.dir];
        int baseLv = isOpen(ax, az) ? level_[idx(ax, az)] : 0;
        int steps = std::max(1, r.len - 1);
        int delta = 0;
        if (r.len >= 6 && rnd(100) < 45)
            delta = (baseLv <= 0 && rnd(100) < 60) ? -1 : 1;

        for (int k = 0; k < r.len; ++k)
        {
            int ix = r.x0 + DIR_X[r.dir] * k;
            int iz = r.z0 + DIR_Z[r.dir] * k;
            if (!isOpen(ix, iz) || assigned[idx(ix, iz)])
                continue;
            int lv = int(std::lround(baseLv + delta * float(k) / float(steps)));
            level_[idx(ix, iz)] = std::max(-2, std::min(2, lv));
            assigned[idx(ix, iz)] = 1;
        }
    }

    // 房间 / 交叉处的单元格：从已分配邻居扩散
    std::queue<glm::ivec2> q;
    for (int iz = 0; iz < cellsZ; ++iz)
        for (int ix = 0; ix < cellsX; ++ix)
            if (isOpen(ix, iz) && assigned[idx(ix, iz)])
                q.push(glm::ivec2(ix, iz));
    while (!q.empty())
    {
        glm::ivec2 c = q.front();
        q.pop();
        for (int d = 0; d < 4; ++d)
        {
            int nx = c.x + DIR_X[d], nz = c.y + DIR_Z[d];
            if (isOpen(nx, nz) && !assigned[idx(nx, nz)])
            {
                level_[idx(nx, nz)] = level_[idx(c.x, c.y)];
                assigned[idx(nx, nz)]   = 1;
                q.push(glm::ivec2(nx, nz));
            }
        }
    }
    // 仍然没有层高的格子（理论上不存在）→ 0
    for (int iz = 0; iz < cellsZ; ++iz)
        for (int ix = 0; ix < cellsX; ++ix)
            if (isOpen(ix, iz) && !assigned[idx(ix, iz)])
                level_[idx(ix, iz)] = 0;

    // 平滑：消除相邻格之间大于 1 层的台阶（保证坡度可走）
    for (int pass = 0; pass < 3; ++pass)
    {
        for (int iz = 0; iz < cellsZ; ++iz)
            for (int ix = 0; ix < cellsX; ++ix)
            {
                if (!isOpen(ix, iz))
                    continue;
                int mn = 99, mx = -99;
                for (int d = 0; d < 4; ++d)
                {
                    int nx = ix + DIR_X[d], nz = iz + DIR_Z[d];
                    if (isOpen(nx, nz))
                    {
                        mn = std::min(mn, level_[idx(nx, nz)]);
                        mx = std::max(mx, level_[idx(nx, nz)]);
                    }
                }
                if (mn == 99)
                    continue;
                int& L = level_[idx(ix, iz)];
                if (L > mx + 1)
                    L = mx + 1;
                if (L < mn - 1)
                    L = mn + 1;
            }
    }
}

// --------------------------------------------------------------------------
void World::buildNodeHeights()
{
    nodeH_.assign(size_t(cellsX + 1) * (cellsZ + 1), 0.0f);
    for (int nz = 0; nz <= cellsZ; ++nz)
        for (int nx = 0; nx <= cellsX; ++nx)
        {
            float sum = 0.0f;
            int   cnt = 0;
            for (int dz = -1; dz <= 0; ++dz)
                for (int dx = -1; dx <= 0; ++dx)
                {
                    int ix = nx + dx, iz = nz + dz;
                    if (isOpen(ix, iz))
                    {
                        sum += float(level_[idx(ix, iz)]);
                        ++cnt;
                    }
                }
            nodeH_[(size_t)nz * (cellsX + 1) + nx] = cnt ? (sum / float(cnt)) * LEVEL_H : 0.0f;
        }
}

// --------------------------------------------------------------------------
void World::placeLamps()
{
    auto addLamp = [&](int ix, int iz, int state, float phase)
    {
        if (!isOpen(ix, iz) || hasLamp_[idx(ix, iz)])
            return;
        hasLamp_[idx(ix, iz)] = 1;

        glm::vec2 c   = cellCenter(ix, iz);
        float     flr = float(level_[idx(ix, iz)]) * LEVEL_H;
        float     cy  = flr + CEIL_H - 0.10f;

        LampInfo L;
        L.pos       = glm::vec3(c.x, cy, c.y);
        L.phase     = phase;
        L.state     = state;
        L.cellIdx   = idx(ix, iz);
        int lv      = level_[idx(ix, iz)];
        L.color     = (lv <= -1) ? glm::vec3(0.80f, 0.90f, 1.0f) : glm::vec3(1.0f, 0.945f, 0.79f);
        L.intensity = (lv <= -1) ? 4.2f : 5.0f;
        L.radius    = (lv <= -1) ? 9.0f : 10.5f;
        if (state == 2)
        {
            L.intensity = 0.0f;
            L.radius    = 1.0f;
        }
        if (state == 1)
            L.intensity *= 1.05f;
        lamps_.push_back(L);
    };

    for (const Run& r : runs_)
    {
        for (int k = 0; k < r.len; ++k)
        {
            if (k % 3 != 2)
                continue;
            int ix = r.x0 + DIR_X[r.dir] * k;
            int iz = r.z0 + DIR_Z[r.dir] * k;
            int roll = rnd(100);
            int state = 0;
            if (roll < 12)
                state = 2; // 灯管坏了
            else if (roll < 36)
                state = 1; // 接触不良
            addLamp(ix, iz, state, rndf());
        }
    }
    // 房间中心补灯
    for (int iz = 1; iz < cellsZ - 1; iz += 3)
        for (int ix = 1; ix < cellsX - 1; ix += 3)
            if (isOpen(ix, iz) && openNeighbourCount(ix, iz) >= 3 && rnd(100) < 45)
                addLamp(ix, iz, rnd(100) < 15 ? 1 : 0, rndf());

    // 最深处的应急红灯
    if (!lamps_.empty())
    {
        int   best = -1;
        int   bestLv = 99;
        for (size_t i = 0; i < lamps_.size(); ++i)
        {
            int lv = level_[size_t(lamps_[i].cellIdx)];
            if (lv < bestLv)
            {
                bestLv = lv;
                best   = int(i);
            }
        }
        if (best >= 0 && bestLv <= -1)
        {
            LampInfo& L = lamps_[best];
            L.state     = 3;
            L.color     = glm::vec3(1.0f, 0.20f, 0.14f);
            L.intensity = 3.6f;
            L.radius    = 14.0f;
        }
    }

    // 椅子正上方留一盏还亮着的灯：空房间 + 孤椅 + 顶灯，是最“无人”的画面
    for (const Prop& p : props_)
        if (p.kind == 0)
            addLamp(p.ix, p.iz, 0, 0.62f);

    // 保证至少两盏灯（约束要求 ≥2 个点光源）
    if (lamps_.size() < 2)
        addLamp(cellsX / 2, cellsZ / 2, 0, 0.3f);
}

// --------------------------------------------------------------------------
void World::placeProps()
{
    // 死路：放一把孤零零的折叠椅（低恐的“人刚刚离开”感）
    struct DeadEnd { int ix, iz, openDir; };
    std::vector<DeadEnd> deadEnds;
    for (int iz = 1; iz < cellsZ - 1; ++iz)
        for (int ix = 1; ix < cellsX - 1; ++ix)
        {
            if (!isOpen(ix, iz) || openNeighbourCount(ix, iz) != 1)
                continue;
            for (int d = 0; d < 4; ++d)
                if (isOpen(ix + DIR_X[d], iz + DIR_Z[d]))
                    deadEnds.push_back({ ix, iz, d });
        }
    if (!deadEnds.empty())
    {
        DeadEnd de = deadEnds[rnd((int)deadEnds.size())];
        props_.push_back({ de.ix, de.iz, de.openDir, 0 });
    }
    else
    {
        // 没有绝对死路时，退而求其次：支线末端（只有 2 个通口）也放一把椅子
        for (const Run& r : runs_)
        {
            if (!r.branch)
                continue;
            int ix = r.x0 + DIR_X[r.dir] * (r.len - 1);
            int iz = r.z0 + DIR_Z[r.dir] * (r.len - 1);
            if (!isOpen(ix, iz))
                continue;
            int openDir = 0;
            for (int d = 0; d < 4; ++d)
                if (isOpen(ix + DIR_X[d], iz + DIR_Z[d]))
                    openDir = d;
            props_.push_back({ ix, iz, openDir, 0 });
            break;
        }
    }
    // 另一处死路：一扇通往“不存在房间”的门
    if (deadEnds.size() >= 2)
    {
        DeadEnd de = deadEnds[rnd((int)deadEnds.size())];
        // 门开在死路尽头的墙上（正对走廊），这样玩家是正面看见它的
        int closedDir = (de.openDir + 2) % 4;
        props_.push_back({ de.ix, de.iz, closedDir, 1 });
    }

    // 兜底：这一局没有第二处死路时，在支线末端房间的侧墙上补一扇门
    bool hasDoor = false;
    for (const Prop& p : props_)
        if (p.kind == 1)
            hasDoor = true;
    if (!hasDoor)
    {
        int chairX = -999, chairZ = -999;
        for (const Prop& p : props_)
            if (p.kind == 0)
            {
                chairX = p.ix;
                chairZ = p.iz;
            }
        for (const Run& r : runs_)
        {
            if (!r.branch || r.len < 3)
                continue;
            int ix = r.x0 + DIR_X[r.dir] * (r.len - 1);
            int iz = r.z0 + DIR_Z[r.dir] * (r.len - 1);
            if (!isOpen(ix, iz) || (ix == chairX && iz == chairZ))
                continue;
            // 支线末端的出口方向（r.dir）就是房间的“尽头墙”，门开在这里正对来路
            int doorDir = r.dir;
            if (isOpen(ix + DIR_X[doorDir], iz + DIR_Z[doorDir]))
            {
                doorDir = -1;
                for (int k = 1; k <= 3 && doorDir < 0; ++k)
                {
                    int d = (r.dir + k) % 4;
                    if (!isOpen(ix + DIR_X[d], iz + DIR_Z[d]))
                        doorDir = d;
                }
                if (doorDir < 0)
                    continue;
            }
            props_.push_back({ ix, iz, doorDir, 1 });
            break;
        }
    }
}

// --------------------------------------------------------------------------
void World::addQuad(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3,
                    const glm::vec3& n, const glm::vec2& uv0, const glm::vec2& uv1,
                    const glm::vec2& uv2, const glm::vec2& uv3, float mat, float aux)
{
    auto push = [&](const glm::vec3& p, const glm::vec2& uv)
    {
        WorldVertex v;
        v.pos = p;
        v.nrm = n;
        v.uv  = uv;
        v.mat = mat;
        v.aux = aux;
        vertices_.push_back(v);
    };
    push(p0, uv0);
    push(p1, uv1);
    push(p2, uv2);
    push(p0, uv0);
    push(p2, uv2);
    push(p3, uv3);
}

// --------------------------------------------------------------------------
void World::addBox(const glm::vec3& center, const glm::vec3& half, float yaw,
                   float matSeat, float matLegs, float aux)
{
    float s = std::sin(yaw), c = std::cos(yaw);
    auto rot = [&](glm::vec3 v) -> glm::vec3
    {
        return glm::vec3(v.x * c + v.z * s, v.y, -v.x * s + v.z * c);
    };
    // 6 个面
    struct Face { glm::vec3 n; glm::vec3 a, b; };
    // 以局部坐标定义：n 为面法线，a/b 为面内两轴
    Face faces[6] = {
        { { 1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } },
        { { -1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } },
        { { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } },
        { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } },
        { { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 } },
        { { 0, 0, -1 }, { 1, 0, 0 }, { 0, 1, 0 } },
    };
    for (int i = 0; i < 6; ++i)
    {
        const Face& f  = faces[i];
        float       m  = (i == 2) ? matSeat : (i == 3 ? matLegs : matSeat);
        glm::vec3   nn = rot(f.n);
        glm::vec3   hf = glm::vec3(std::abs(f.n.x) * half.x, std::abs(f.n.y) * half.y, std::abs(f.n.z) * half.z);
        glm::vec3   base = rot(f.n * hf);
        glm::vec3   a = rot(f.a * half), b = rot(f.b * half);

        float su = (i < 2) ? half.z : half.x;
        float sv = (i < 2) ? half.y : (i < 4 ? half.z : half.y);

        glm::vec3 p0 = center + base - a - b;
        glm::vec3 p1 = center + base + a - b;
        glm::vec3 p2 = center + base + a + b;
        glm::vec3 p3 = center + base - a + b;
        glm::vec2 uv0(0, 0), uv1(su * 2, 0), uv2(su * 2, sv * 2), uv3(0, sv * 2);
        addQuad(p0, p1, p2, p3, nn, uv0, uv1, uv2, uv3, m, aux);
    }
}

// --------------------------------------------------------------------------
void World::addWall(int ix, int iz, int d, float aux)
{
    int anx = 0, anz = 0, bnx = 0, bnz = 0;
    switch (d)
    {
    case 0: anx = ix + 1; anz = iz; bnx = ix + 1; bnz = iz + 1; break; // +x
    case 1: anx = ix + 1; anz = iz + 1; bnx = ix; bnz = iz + 1; break; // +z
    case 2: anx = ix; anz = iz + 1; bnx = ix; bnz = iz; break;         // -x
    default: anx = ix; anz = iz; bnx = ix + 1; bnz = iz; break;        // -z
    }

    glm::vec3 n;
    switch (d)
    {
    case 0: n = glm::vec3(-1, 0, 0); break;
    case 1: n = glm::vec3(0, 0, -1); break;
    case 2: n = glm::vec3(1, 0, 0); break;
    default: n = glm::vec3(0, 0, 1); break;
    }

    float ax = nodeX(anx), az = nodeZ(anz);
    float bx = nodeX(bnx), bz = nodeZ(bnz);
    float ha = nodeHeight(anx, anz);
    float hb = nodeHeight(bnx, bnz);

    const float ext = 0.30f;
    glm::vec3 p0(ax, ha - ext, az);
    glm::vec3 p1(ax, ha + CEIL_H + 0.06f, az);
    glm::vec3 p2(bx, hb + CEIL_H + 0.06f, bz);
    glm::vec3 p3(bx, hb - ext, bz);

    glm::vec2 uv0(0.0f, -ext);
    glm::vec2 uv1(0.0f, CEIL_H + 0.06f);
    glm::vec2 uv2(CELL, CEIL_H + 0.06f - (hb - ha));
    glm::vec2 uv3(CELL, -ext - (hb - ha));

    addQuad(p0, p1, p2, p3, n, uv0, uv1, uv2, uv3, 2.0f, aux);
}

// --------------------------------------------------------------------------
void World::buildMesh()
{
    vertices_.clear();
    vertices_.reserve(4096);

    // ---- 地面 / 吊顶（连续高度场，坡道天然连续） ----
    for (int iz = 0; iz < cellsZ; ++iz)
        for (int ix = 0; ix < cellsX; ++ix)
        {
            if (!isOpen(ix, iz))
                continue;
            float x0 = nodeX(ix), x1 = nodeX(ix + 1);
            float z0 = nodeZ(iz), z1 = nodeZ(iz + 1);
            float h00 = nodeHeight(ix, iz), h10 = nodeHeight(ix + 1, iz);
            float h01 = nodeHeight(ix, iz + 1), h11 = nodeHeight(ix + 1, iz + 1);

            glm::vec3 f0(x0, h00, z0), f1(x1, h10, z0), f2(x1, h11, z1), f3(x0, h01, z1);
            float tint = 0.90f + 0.20f * rndf();
            addQuad(f0, f1, f2, f3, glm::vec3(0, 1, 0),
                    glm::vec2(x0, z0), glm::vec2(x1, z0), glm::vec2(x1, z1), glm::vec2(x0, z1),
                    0.0f, tint);

            glm::vec3 c0(x0, h00 + CEIL_H, z0), c1(x1, h10 + CEIL_H, z0);
            glm::vec3 c2(x1, h11 + CEIL_H, z1), c3(x0, h01 + CEIL_H, z1);
            addQuad(c0, c1, c2, c3, glm::vec3(0, -1, 0),
                    glm::vec2(x0, z0), glm::vec2(x1, z0), glm::vec2(x1, z1), glm::vec2(x0, z1),
                    1.0f, 0.92f + 0.16f * rndf());

            // ---- 墙面 ----
            for (int d = 0; d < 4; ++d)
            {
                int nx = ix + DIR_X[d], nz = iz + DIR_Z[d];
                if (!isOpen(nx, nz))
                    addWall(ix, iz, d, 0.88f + 0.22f * rndf());
            }
        }

    // ---- 密林主题：贴墙的树干（半嵌进墙里，外露约 0.16 米，不挡行走） ----
    for (int iz = 1; iz < cellsZ - 1; ++iz)
        for (int ix = 1; ix < cellsX - 1; ++ix)
        {
            if (!isOpen(ix, iz))
                continue;
            glm::vec2 c  = cellCenter(ix, iz);
            float     fl = float(level_[idx(ix, iz)]) * LEVEL_H;
            for (int d = 0; d < 4; ++d)
            {
                if (isOpen(ix + DIR_X[d], iz + DIR_Z[d]))
                    continue;
                if (rndf() > 0.50f)
                    continue;
                // 沿墙切向偏移，避开正中的门洞
                float tx  = float(DIR_Z[d]), tz = -float(DIR_X[d]);
                float off = (rndf() < 0.5f ? -1.0f : 1.0f) * CELL * 0.30f;
                float cx  = c.x + float(DIR_X[d]) * (CELL * 0.5f + 0.02f) + tx * off;
                float cz  = c.y + float(DIR_Z[d]) * (CELL * 0.5f + 0.02f) + tz * off;
                float yaw = 0.785f + rndf() * 0.35f;
                // 半嵌在墙里：外露 0.22 米，小于碰撞半径 0.34，不会被镜头切穿
                addBox(glm::vec3(cx, fl + CEIL_H * 0.5f, cz),
                       glm::vec3(0.24f, CEIL_H * 0.5f + 0.02f, 0.24f), yaw, 6.0f, 6.0f, 1.0f);

                // 树干根部的隆起（低于膝盖、外露 0.18 米，镜头贴不到）
                addBox(glm::vec3(cx, fl + 0.22f, cz),
                       glm::vec3(0.36f, 0.22f, 0.36f), yaw, 6.0f, 6.0f, 1.0f);
            }
        }

    // ---- 阳光光柱：从树冠缝里斜插下来的两道交叉薄片（附加混合，单列绘制） ----
    shaftStart_ = (int)vertices_.size();
    for (int iz = 1; iz < cellsZ - 1; ++iz)
        for (int ix = 1; ix < cellsX - 1; ++ix)
        {
            if (!isOpen(ix, iz))
                continue;
            if (rndf() > 0.34f)
                continue;
            glm::vec2 c = cellCenter(ix, iz);
            float x = c.x + (rndf() - 0.5f) * CELL * 0.42f;
            float z = c.y + (rndf() - 0.5f) * CELL * 0.42f;
            float y0 = floorHeightAt(x, z) + 0.02f;
            float y1 = ceilingHeightAt(x, z) - 0.04f;
            float w  = 0.58f + rndf() * 0.36f;
            glm::vec3 sun(0.22f, 1.0f, 0.14f);   // 光柱朝太阳方向轻微倾斜
            glm::normalize(sun);
            float tilt = 1.35f;
            glm::vec3 off = sun * tilt;          // 顶部相对底部的水平偏移
            // 面 A（法线沿 Z）
            addQuad(glm::vec3(x - w, y0, z), glm::vec3(x + w, y0, z),
                    glm::vec3(x + w + off.x, y1, z + off.z), glm::vec3(x - w + off.x, y1, z + off.z),
                    glm::vec3(0.0f, 0.0f, 1.0f),
                    glm::vec2(0.0f, 0.0f), glm::vec2(1.0f, 0.0f), glm::vec2(1.0f, 1.0f), glm::vec2(0.0f, 1.0f),
                    7.0f, 0.0f);
            // 面 B（法线沿 X）
            addQuad(glm::vec3(x, y0, z - w), glm::vec3(x, y0, z + w),
                    glm::vec3(x + off.x, y1, z + w + off.z), glm::vec3(x + off.x, y1, z - w + off.z),
                    glm::vec3(1.0f, 0.0f, 0.0f),
                    glm::vec2(0.0f, 0.0f), glm::vec2(1.0f, 0.0f), glm::vec2(1.0f, 1.0f), glm::vec2(0.0f, 1.0f),
                    7.0f, 1.0f);
            // 面 C（法线沿斜对角，保证任何视角都能看到一片）
            glm::vec3 dxz = glm::normalize(glm::vec3(0.7071f, 0.0f, 0.7071f));
            glm::vec3 pxz = glm::normalize(glm::vec3(0.7071f, 0.0f, -0.7071f));
            addQuad(glm::vec3(x, y0, z) - dxz * w, glm::vec3(x, y0, z) + dxz * w,
                    glm::vec3(x, y1, z) + dxz * w + off, glm::vec3(x, y1, z) - dxz * w + off,
                    pxz, glm::vec2(0.0f, 0.0f), glm::vec2(1.0f, 0.0f), glm::vec2(1.0f, 1.0f), glm::vec2(0.0f, 1.0f),
                    7.0f, 0.0f);
            // 地面的阳光斑：光柱落地后摊开的一小片暖色。按地面高度切成 4×4 小片，
            // 让它贴着坡道和台阶铺开，而不是一块悬空的平片被地面切掉
            float pr = 0.95f + rndf() * 0.55f;
            for (int gz = 0; gz < 4; ++gz)
                for (int gx = 0; gx < 4; ++gx)
                {
                    float u0 = gx * 0.25f, u1 = (gx + 1) * 0.25f;
                    float v0 = gz * 0.25f, v1 = (gz + 1) * 0.25f;
                    float x0 = x - pr + 2.0f * pr * u0, x1 = x - pr + 2.0f * pr * u1;
                    float z0 = z - pr + 2.0f * pr * v0, z1 = z - pr + 2.0f * pr * v1;
                    addQuad(glm::vec3(x0, floorHeightAt(x0, z0) + 0.04f, z0),
                            glm::vec3(x1, floorHeightAt(x1, z0) + 0.04f, z0),
                            glm::vec3(x1, floorHeightAt(x1, z1) + 0.04f, z1),
                            glm::vec3(x0, floorHeightAt(x0, z1) + 0.04f, z1),
                            glm::vec3(0.0f, 1.0f, 0.0f),
                            glm::vec2(u0, v0), glm::vec2(u1, v0), glm::vec2(u1, v1), glm::vec2(u0, v1),
                            8.0f, 0.0f);
                }
        }

    // ---- 荧光灯板 ----
    for (const LampInfo& L : lamps_)
    {
        glm::ivec2 c = worldToCell(L.pos.x, L.pos.z);
        float flr = float(level_[idx(c.x, c.y)]) * LEVEL_H;
        float y   = flr + CEIL_H - 0.06f;
        glm::vec2 ctr = cellCenter(c.x, c.y);

        // 走廊走向决定灯管朝向
        bool alongX = isOpen(c.x - 1, c.y) && isOpen(c.x + 1, c.y);
        float hl = 1.25f, hw = 0.28f;
        float ax = alongX ? hl : hw;
        float az = alongX ? hw : hl;

        float strength = (L.state == 2) ? 0.12f : (L.state == 3 ? 1.0f : 1.0f);
        if (L.state == 1)
            strength = 0.92f;

        glm::vec3 p0(ctr.x - ax, y, ctr.y - az);
        glm::vec3 p1(ctr.x + ax, y, ctr.y - az);
        glm::vec3 p2(ctr.x + ax, y, ctr.y + az);
        glm::vec3 p3(ctr.x - ax, y, ctr.y + az);
        addQuad(p0, p1, p2, p3, glm::vec3(0, -1, 0),
                glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(1, 1), glm::vec2(0, 1),
                3.0f, strength);
        (void)L.intensity;
    }

    // ---- 道具 ----
    for (const Prop& p : props_)
    {
        glm::vec2 c = cellCenter(p.ix, p.iz);
        float     f = float(level_[idx(p.ix, p.iz)]) * LEVEL_H;
        if (p.kind == 0)
        {
            // 折叠椅：座面 + 靠背 + 四条金属腿
            float yaw = std::atan2(float(DIR_Z[p.dir]), float(DIR_X[p.dir]));
            addBox(glm::vec3(c.x, f + 0.45f, c.y), glm::vec3(0.22f, 0.025f, 0.22f), yaw, 4.0f, 5.0f, 1.0f);
            addBox(glm::vec3(c.x - std::sin(yaw) * 0.20f, f + 0.72f, c.y - std::cos(yaw) * 0.20f),
                   glm::vec3(0.22f, 0.22f, 0.02f), yaw, 4.0f, 5.0f, 0.9f);
            for (int sx = -1; sx <= 1; sx += 2)
                for (int sz = -1; sz <= 1; sz += 2)
                    addBox(glm::vec3(c.x + sx * 0.17f, f + 0.22f, c.y + sz * 0.17f),
                           glm::vec3(0.018f, 0.22f, 0.018f), yaw, 5.0f, 5.0f, 0.8f);
        }
        else if (p.kind == 1)
        {
            // 门洞：墙面上一个纯黑的洞 + 木质门框
            int d = p.dir;
            glm::vec2 n(DIR_X[d], DIR_Z[d]);
            glm::vec2 edge(c.x + n.x * CELL * 0.5f, c.y + n.y * CELL * 0.5f);
            glm::vec3 inward(-n.x, 0.0f, -n.y);
            glm::vec2 tangent(-n.y, n.x);

            float w = 0.52f, hgt = 2.02f;
            glm::vec3 p0(edge.x + tangent.x * (-w) + inward.x * 0.03f, f + 0.02f, edge.y + tangent.y * (-w) + inward.z * 0.03f);
            glm::vec3 p1(edge.x + tangent.x * (-w) + inward.x * 0.03f, f + hgt, edge.y + tangent.y * (-w) + inward.z * 0.03f);
            glm::vec3 p2(edge.x + tangent.x * (w) + inward.x * 0.03f, f + hgt, edge.y + tangent.y * (w) + inward.z * 0.03f);
            glm::vec3 p3(edge.x + tangent.x * (w) + inward.x * 0.03f, f + 0.02f, edge.y + tangent.y * (w) + inward.z * 0.03f);
            addQuad(p0, p1, p2, p3, inward,
                    glm::vec2(0, 0), glm::vec2(0, hgt), glm::vec2(w * 2, hgt), glm::vec2(w * 2, 0),
                    5.0f, 1.0f);

            // 门框三根木条
            for (int s = -1; s <= 1; s += 2)
            {
                glm::vec3 ctr(edge.x + tangent.x * (s * (w + 0.05f)) + inward.x * 0.05f, f + hgt * 0.5f,
                              edge.y + tangent.y * (s * (w + 0.05f)) + inward.z * 0.05f);
                float yaw = std::atan2(tangent.y, tangent.x);
                addBox(ctr, glm::vec3(0.05f, hgt * 0.5f, 0.025f), yaw, 4.0f, 4.0f, 1.0f);
            }
            glm::vec3 lint(edge.x + inward.x * 0.05f, f + hgt + 0.05f, edge.y + inward.z * 0.05f);
            float yaw = std::atan2(tangent.y, tangent.x);
            addBox(lint, glm::vec3(w + 0.10f, 0.05f, 0.025f), yaw, 4.0f, 4.0f, 1.0f);
        }
    }
}

// --------------------------------------------------------------------------
namespace
{
float yawTo(float dx, float dz)
{
    return std::atan2(dz, dx) * 180.0f / 3.14159265f;
}
} // namespace

void World::buildSpots()
{
    spots_.clear();
    auto addSpot = [&](const std::string& id, const std::string& label, int ix, int iz, float yaw, float pitch)
    {
        if (!isOpen(ix, iz))
            return;
        glm::vec2 c = cellCenter(ix, iz);
        glm::vec3 p(c.x, floorHeightAt(c.x, c.y) + EYE_H, c.y);
        spots_.push_back({ id, label, p, yaw, pitch });
    };

    // 1) 起点：正对最长的一条走廊
    {
        glm::ivec2 s(cellsX / 2, cellsZ / 2);
        addSpot("01_entrance", "起点：走廊的入口，只有一排灯在头顶", s.x, s.y, spawnYaw_, -0.03f);
    }

    // 2) 最长主走廊的中段
    //     优先挑中段附近有灯的长走廊，避免整段落在两盏灯之间的黑段里
    int bestRun = -1;
    float bestScore = -1e9f;
    for (size_t i = 0; i < runs_.size(); ++i)
    {
        if (runs_[i].branch)
            continue;
        const Run& r = runs_[i];
        int mix = r.x0 + DIR_X[r.dir] * (r.len / 2);
        int miz = r.z0 + DIR_Z[r.dir] * (r.len / 2);
        glm::vec2 mc = cellCenter(mix, miz);
        float nearest = 1e9f;
        for (const auto& lp : lamps_)
        {
            float dx = lp.pos.x - mc.x, dz = lp.pos.z - mc.y;
            nearest = std::min(nearest, std::sqrt(dx * dx + dz * dz));
        }
        // 长度重要，但中段是否被灯照到更重要
        float score = float(r.len) * 1.0f - std::min(nearest, 12.0f) * 2.2f;
        if (score > bestScore)
        {
            bestScore = score;
            bestRun = int(i);
        }
    }
    if (bestRun >= 0)
    {
        const Run& r = runs_[bestRun];
        int ix = r.x0 + DIR_X[r.dir] * (r.len / 2);
        int iz = r.z0 + DIR_Z[r.dir] * (r.len / 2);
        addSpot("02_long_hall", "长走廊：重复的灯距与消失点", ix, iz,
                yawTo(float(DIR_X[r.dir]), float(DIR_Z[r.dir])), 0.0f);
    }

    // 3) 下坡 4) 上坡
    for (int iz = 1; iz < cellsZ - 1; ++iz)
        for (int ix = 1; ix < cellsX - 1; ++ix)
        {
            if (!isOpen(ix, iz))
                continue;
            for (int d = 0; d < 4; ++d)
            {
                int nx = ix + DIR_X[d], nz = iz + DIR_Z[d];
                if (!isOpen(nx, nz))
                    continue;
                int dl = level_[idx(nx, nz)] - level_[idx(ix, iz)];
                if (dl == -1 && spots_.size() == 2)
                {
                    glm::ivec2 back(ix - DIR_X[d], iz - DIR_Z[d]);
                    int bx = isOpen(back.x, back.y) ? back.x : ix;
                    int bz = isOpen(back.x, back.y) ? back.y : iz;
                    addSpot("03_ramp_down", "下行坡道：视觉尽头的低处", bx, bz,
                            yawTo(float(DIR_X[d]), float(DIR_Z[d])), -0.10f);
                    break;
                }
            }
        }
    for (int iz = 1; iz < cellsZ - 1; ++iz)
        for (int ix = 1; ix < cellsX - 1; ++ix)
        {
            if (!isOpen(ix, iz))
                continue;
            for (int d = 0; d < 4; ++d)
            {
                int nx = ix + DIR_X[d], nz = iz + DIR_Z[d];
                if (!isOpen(nx, nz))
                    continue;
                if (level_[idx(nx, nz)] - level_[idx(ix, iz)] == 1 && spots_.size() == 3)
                {
                    addSpot("04_ramp_up", "上行坡道：被抬高的树冠", ix, iz,
                            yawTo(float(DIR_X[d]), float(DIR_Z[d])), 0.12f);
                    break;
                }
            }
        }

    // 5) 熄灯走廊：挑一盏“周围最久没有别的灯”的坏灯，退两格回望
    {
        int   bestLamp  = -1;
        float bestScore = -1.0f;
        for (size_t i = 0; i < lamps_.size(); ++i)
        {
            if (lamps_[i].state != 2)
                continue;
            glm::ivec2 a = worldToCell(lamps_[i].pos.x, lamps_[i].pos.z);
            float nearest = 1e9f;
            for (size_t j = 0; j < lamps_.size(); ++j)
            {
                if (lamps_[j].state == 2)
                    continue;
                glm::ivec2 b = worldToCell(lamps_[j].pos.x, lamps_[j].pos.z);
                float d2 = float((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
                nearest = std::min(nearest, d2);
            }
            if (nearest > bestScore)
            {
                bestScore = nearest;
                bestLamp  = int(i);
            }
        }
        if (bestLamp >= 0)
        {
            glm::ivec2 target = worldToCell(lamps_[bestLamp].pos.x, lamps_[bestLamp].pos.z);
            for (int d = 0; d < 4; ++d)
            {
                int ix = target.x, iz = target.y;
                for (int k = 1; k <= 2; ++k)
                {
                    int px = target.x - DIR_X[d] * k, pz = target.y - DIR_Z[d] * k;
                    if (!isOpen(px, pz))
                        break;
                    ix = px;
                    iz = pz;
                }
                if (ix != target.x || iz != target.y)
                {
                    addSpot("05_deadlight", "坏掉的灯：一条失去光源的走廊",
                            ix, iz, yawTo(float(target.x - ix), float(target.y - iz)), 0.06f);
                    break;
                }
            }
        }
    }

    // 6) 应急红灯（最深层）
    {
        int rookX = -1, rookZ = -1;
        for (const LampInfo& L : lamps_)
            if (L.state == 3)
            {
                glm::ivec2 c = worldToCell(L.pos.x, L.pos.z);
                rookX = c.x;
                rookZ = c.y;
            }
        if (rookX >= 0)
            addSpot("06_sublevel", "下层：唯一一盏红灯", rookX, rookZ,
                    yawTo(1.0f, 0.0f), 0.02f);
        if (rookX >= 0)
        {
            // 后退几格，让红灯成为雾中的一个点
            for (int d = 0; d < 4; ++d)
            {
                int px = rookX - DIR_X[d] * 2, pz = rookZ - DIR_Z[d] * 2;
                if (isOpen(px, pz))
                {
                    spots_.back().pos = glm::vec3(cellCenter(px, pz).x,
                                                  floorHeightAt(cellCenter(px, pz).x, cellCenter(px, pz).y) + EYE_H,
                                                  cellCenter(px, pz).y);
                    spots_.back().yaw = yawTo(float(rookX - px), float(rookZ - pz));
                    break;
                }
            }
        }
    }

    // 7) 空房间里的椅子
    for (const Prop& p : props_)
    {
        if (p.kind != 0)
            continue;
        int ix = p.ix, iz = p.iz;
        int px = ix, pz = iz;
        for (int k = 0; k < 1; ++k)
        {
            int nx = px + DIR_X[p.dir], nz = pz + DIR_Z[p.dir];
            if (!isOpen(nx, nz))
                break;
            px = nx;
            pz = nz;
        }
        if (px == ix && pz == iz)
            continue;
        addSpot("07_chair", "尽头房间：一把不该出现的椅子", px, pz,
                yawTo(float(ix - px), float(iz - pz)), -0.06f);
    }

    // 8) 死路墙上的门：站在走廊里，望着那扇通往“不存在房间”的黑色门洞
    for (const Prop& p : props_)
    {
        if (p.kind != 1)
            continue;
        // 门所在格的唯一开口方向就是玩家能站的方向
        int openDir = -1;
        for (int d = 0; d < 4; ++d)
            if (isOpen(p.ix + DIR_X[d], p.iz + DIR_Z[d]))
            {
                openDir = d;
                break;
            }
        if (openDir < 0)
            continue;
        int px = p.ix + DIR_X[openDir] * 2, pz = p.iz + DIR_Z[openDir] * 2;
        if (!isOpen(px, pz))
        {
            px = p.ix + DIR_X[openDir];
            pz = p.iz + DIR_Z[openDir];
            if (!isOpen(px, pz))
                continue;
        }
        // 门洞位于 p.ix/p.iz 格朝 p.dir 的那面墙上
        glm::vec2 cam = cellCenter(px, pz);
        glm::vec2 doorPos = cellCenter(p.ix, p.iz);
        doorPos.x += float(DIR_X[p.dir]) * (CELL * 0.5f);
        doorPos.y += float(DIR_Z[p.dir]) * (CELL * 0.5f);
        addSpot("08_door", "尽头墙上的门：门缝里没有任何光", px, pz,
                yawTo(float(doorPos.x - cam.x), float(doorPos.y - cam.y)), -0.04f);
        break;
    }
}

// --------------------------------------------------------------------------
float World::flicker(int lampIndex, double time) const
{
    if (lampIndex < 0 || lampIndex >= (int)lamps_.size())
        return 1.0f;
    const LampInfo& L = lamps_[lampIndex];
    if (L.state == 2)
        return 0.0f;
    if (L.state == 3)
        return 1.0f + 0.02f * float(std::sin(time * 1.1 + L.phase * 6.0));

    double ph = double(L.phase);
    float  a  = 0.035f * float(std::sin(time * 0.8 + ph * 6.28));
    float  micro = (L.state == 1) ? 0.03f * float(std::sin(time * 19.0 + ph * 30.0)) : 0.008f;
    float  dip = 0.0f;
    double v   = std::sin(time * 0.45 + ph * 9.0);
    if (v > 0.90)
    {
        float k = float((v - 0.90) / 0.10);
        dip = k * k * 0.55f;
    }
    return clampf(1.0f + a + micro - dip, 0.10f, 1.06f);
}

float World::fogDensityAt(float camY) const
{
    // 越往下走，雾越厚（下层几乎看不到尽头）
    if (camY < -LEVEL_H * 0.5f)
        return fogDensity_ + 0.014f;
    return fogDensity_;
}








