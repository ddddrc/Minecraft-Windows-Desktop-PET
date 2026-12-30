
#include "globals.h"
#include "log.h"
#include "lighting.h"
#include "registry.h"
#include "furnace.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <vector>

std::unordered_map<long long, CellLight> g_lightFg, g_lightBg;
bool g_lightDirty = true;
void MarkLightDirty() { g_lightDirty = true; }

namespace {

constexpr int kBlockBedFoot = 131;
constexpr int kBlockBedHead = 132;
constexpr int kBlockFurnace = 124;


struct LightLattice {
    int x0 = 0;
    int y0 = 0;
    int w = 0;
    int h = 0;
    size_t cells = 0;
    std::vector<uint8_t> rendered[3];
    std::vector<uint8_t> solid[3];
    std::vector<uint8_t> sky[3];
    std::vector<uint8_t> block[3];
    std::vector<uint8_t> fullbright[3];   

    LightLattice(int minX, int minY, int width, int height)
        : x0(minX), y0(minY), w(width), h(height), cells((size_t)width * height) {
        for (int z = 0; z < 3; ++z) {
            rendered[z].assign(cells, 0);
            solid[z].assign(cells, 0);
            sky[z].assign(cells, 0);
            block[z].assign(cells, 0);
            fullbright[z].assign(cells, 0);
        }
    }

    bool Contains(int c, int r) const {
        return c >= x0 && c < x0 + w && r >= y0 && r < y0 + h;
    }
    size_t Index(int c, int r) const { return (size_t)(r - y0) * (size_t)w + (size_t)(c - x0); }
};

struct SeedCell {
    uint8_t layer;
    int c;
    int r;
};


struct Probe {
    uint8_t sky = 0;
    uint8_t block = 0;
    bool occluded = false;
};

Probe SampleAt(const LightLattice& lat, int layer, int c, int r) {
    if (r < 0) return Probe{ 0, 0, true };
    if (layer >= 3) return Probe{ 0, 0, true };
    if (!lat.Contains(c, r)) return Probe{ 15, 0, false };
    if (layer == 0) return Probe{ 15, 0, false };
    const size_t i = lat.Index(c, r);
    return Probe{ lat.sky[layer][i], lat.block[layer][i], lat.solid[layer][i] != 0 };
}

}   

int LightEmit(int id) {
    
    
    const mc::BlockProps* bp = mc::BlockById(id);
    if (!bp || bp->lightEmit == 0) return 0;
    if (bp->lightLitOnly) return 0;
    return bp->lightEmit;
}

void LightColor(float skyL, float blockL, float out[3]) {
    
    
    
    const float sky = std::clamp(skyL, 0.0f, 15.0f) / 15.0f;
    const float blk = std::clamp(blockL, 0.0f, 15.0f) / 15.0f;
    const float skyBrightness = (sky / (4.0f - 3.0f * sky)) * 1.0f;
    const float blockBrightness = (blk / (4.0f - 3.0f * blk)) * 1.4f;
    const float p = 2.0f * blk - 1.0f;
    const float whiteMix = 0.9f * p * p;   
    const float tint[3] = { 1.0f, 216.0f / 255.0f, 140.0f / 255.0f };
    const float amb = 10.0f / 255.0f;
    for (int ch = 0; ch < 3; ++ch) {
        const float blockColor = tint[ch] + (1.0f - tint[ch]) * whiteMix;
        float c = amb + 1.0f * skyBrightness + blockColor * blockBrightness;
        out[ch] = std::clamp(c, 0.0f, 1.0f);
    }
    
    const float maxC = std::max(out[0], std::max(out[1], out[2]));
    if (maxC > 1e-5f) {
        const float inv = 1.0f - maxC;
        const float maxScaled = 1.0f - inv * inv * inv * inv;
        const float scale = maxScaled / maxC;
        for (int ch = 0; ch < 3; ++ch) {
            const float ng = out[ch] * scale;
            out[ch] = out[ch] + (ng - out[ch]) * 0.5f;
        }
    }
}

void ComputeLightField() {
    g_lightDirty = false;
    g_lightFg.clear();
    g_lightBg.clear();

    int minX = INT_MAX, maxX = INT_MIN, minY = INT_MAX, maxY = INT_MIN;
    auto collectBounds = [&](const std::unordered_map<long long, int>& world) {
        for (const auto& cell : world) {
            int c = (int)(cell.first >> 32);
            int r = (int)(cell.first & 0xffffffffLL);
            minX = std::min(minX, c);
            maxX = std::max(maxX, c);
            minY = std::min(minY, r);
            maxY = std::max(maxY, r);
        }
    };
    collectBounds(g_world);
    collectBounds(g_worldBg);
    if (minX > maxX) return;
    minX -= 16;
    maxX += 16;
    minY -= 8;
    maxY += 16;

    LightLattice lat(minX, minY, maxX - minX + 1, maxY - minY + 1);

    auto loadWorldLayer = [&](const std::unordered_map<long long, int>& world, int layer) {
        for (const auto& cell : world) {
            int c = (int)(cell.first >> 32);
            int r = (int)(cell.first & 0xffffffffLL);
            if (!lat.Contains(c, r)) continue;
            const size_t i = lat.Index(c, r);
            lat.rendered[layer][i] = 1;
            const mc::BlockProps* bp = mc::BlockById(cell.second);
            
            const bool nonOccluding = cell.second == kBlockBedFoot || cell.second == kBlockBedHead ||
                                      (bp && bp->noCollision);
            if (!nonOccluding) lat.solid[layer][i] = 1;
            int emit = LightEmit(cell.second);
            if (cell.second == kBlockFurnace && bp && furnace::IsLitAt(layer - 1, c, r))
                emit = bp->lightEmit;   
            if (emit) lat.block[layer][i] = (uint8_t)emit;
            
            
            if (cell.second == 71) lat.fullbright[layer][i] = 1;
        }
    };
    loadWorldLayer(g_world, 1);
    loadWorldLayer(g_worldBg, 2);

    std::vector<SeedCell> skyQueue;
    std::vector<SeedCell> blockQueue;
    for (int layer = 0; layer < 3; ++layer) {
        for (int c = lat.x0; c < lat.x0 + lat.w; ++c) {
            for (int r = lat.y0 + lat.h - 1; r >= lat.y0; --r) {
                if (r < 0) break;
                const size_t i = lat.Index(c, r);
                if (lat.solid[layer][i]) break;
                lat.sky[layer][i] = 15;
                skyQueue.push_back(SeedCell{ (uint8_t)layer, c, r });
            }
        }
    }
    for (int layer = 1; layer < 3; ++layer) {
        for (int c = lat.x0; c < lat.x0 + lat.w; ++c)
            for (int r = lat.y0; r < lat.y0 + lat.h; ++r) {
                const size_t i = lat.Index(c, r);
                if (lat.block[layer][i]) blockQueue.push_back(SeedCell{ (uint8_t)layer, c, r });
            }
    }

    auto diffuse = [&](std::vector<uint8_t>* values, std::vector<SeedCell>& queue, bool sunlight) {
        auto offer = [&](int layer, int c, int r, int level) {
            if (r < 0 || !lat.Contains(c, r)) return;
            const size_t i = lat.Index(c, r);
            if (lat.solid[layer][i]) return;
            if (level > values[layer][i]) {
                values[layer][i] = (uint8_t)level;
                queue.push_back(SeedCell{ (uint8_t)layer, c, r });
            }
        };
        while (!queue.empty()) {
            const SeedCell cur = queue.back();
            queue.pop_back();
            const int level = values[cur.layer][lat.Index(cur.c, cur.r)];
            if (level <= 1) continue;
            const int next = level - 1;
            offer(cur.layer, cur.c - 1, cur.r, next);
            offer(cur.layer, cur.c + 1, cur.r, next);
            offer(cur.layer, cur.c, cur.r + 1, next);
            offer(cur.layer, cur.c, cur.r - 1, (sunlight && level == 15) ? 15 : next);
            if (cur.layer > 0) offer(cur.layer - 1, cur.c, cur.r, next);
            if (cur.layer < 2) offer(cur.layer + 1, cur.c, cur.r, next);
        }
    };
    diffuse(lat.sky, skyQueue, true);
    diffuse(lat.block, blockQueue, false);

    auto airVertexColor = [&](int layer, int cc, int rr, int dx, int dy, int minBlock, float out[3]) {
        Probe side1 = SampleAt(lat, layer, cc + dx, rr);
        Probe side2 = SampleAt(lat, layer, cc, rr + dy);
        Probe corner = SampleAt(lat, layer, cc + dx, rr + dy);
        Probe centre = SampleAt(lat, layer, cc, rr);
        uint8_t sSky[3] = { side1.sky, side2.sky, corner.sky };
        uint8_t sBlk[3] = { side1.block, side2.block, corner.block };
        if (centre.sky > 2 || centre.block > 2) {
            for (int k = 0; k < 3; ++k) {
                if (sSky[k] == 0) sSky[k] = centre.sky;
                if (sBlk[k] == 0) sBlk[k] = centre.block;
            }
        }
        if (side1.occluded && side2.occluded) {
            sSky[2] = sSky[0];
            sBlk[2] = sBlk[0];
        }
        const float occ1 = side1.occluded ? 0.2f : 1.0f;
        const float occ2 = side2.occluded ? 0.2f : 1.0f;
        const float occD = corner.occluded ? 0.2f : 1.0f;
        const float dTerm = (side1.occluded && side2.occluded) ? 0.2f : occD;
        const float ao = (1.0f + occ1 + occ2 + dTerm) * 0.25f;
        const float blkAvg = std::max(
            (float)(sBlk[0] + sBlk[1] + sBlk[2] + centre.block) * 0.25f,
            (float)minBlock);   
        float col[3];
        LightColor((float)(sSky[0] + sSky[1] + sSky[2] + centre.sky) * 0.25f, blkAvg, col);
        out[0] = col[0] * ao;
        out[1] = col[1] * ao;
        out[2] = col[2] * ao;
    };

    auto shadedAirColor = [&](int layer, int c, int r, int dx, int dy, int minBlock, float out[3]) {
        
        
        airVertexColor(layer, c, r, dx, dy, minBlock, out);
    };

    static const int kCornerX[4] = { -1, 1, 1, -1 };
    static const int kCornerY[4] = { -1, -1, 1, 1 };
    static const int kNeighborX[4] = { -1, 1, 0, 0 };
    static const int kNeighborY[4] = { 0, 0, -1, 1 };

    
    static const int kFaceDx[6][4] = {
        { -1, 1, 1, -1 }, { -1, 1, 1, -1 }, { 0, 0, 0, 0 },
        { 1, -1, -1, 1 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
    static const int kFaceDy[6][4] = {
        { 1, 1, 1, 1 }, { -1, -1, -1, -1 }, { 0, 0, 0, 0 },
        { -1, -1, 1, 1 }, { -1, -1, 1, 1 }, { -1, -1, 1, 1 } };
    static const int kFaceCentreDx[6][4] = {
        { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 },
        { 0, 0, 0, 0 }, { 1, 1, 1, 1 }, { -1, -1, -1, -1 } };
    static const int kFaceCentreDy[6][4] = {
        { 1, 1, 1, 1 }, { -1, -1, -1, -1 }, { 0, 0, 0, 0 },
        { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };

    for (int layer = 1; layer <= 2; ++layer) {
        const int renderLayer = layer - 1;
        auto& target = renderLayer ? g_lightBg : g_lightFg;
        target.reserve(lat.cells);
        for (int c = lat.x0; c < lat.x0 + lat.w; ++c) {
            for (int r = lat.y0; r < lat.y0 + lat.h; ++r) {
                const size_t i = lat.Index(c, r);
                CellLight cl;
                const Probe self = SampleAt(lat, layer, c, r);
                cl.sky = self.sky;
                cl.block = self.block;
                cl.solid = self.occluded;
                cl.nSky = self.sky;
                cl.nBlock = self.block;

                if (lat.rendered[layer][i]) {
                    if (!self.occluded) {
                        
                        float col[3];
                        LightColor((float)self.sky, (float)self.block, col);
                        for (int f = 0; f < 6; ++f)
                            for (int k = 0; k < 4; ++k)
                                for (int ch = 0; ch < 3; ++ch) cl.vc[f][k][ch] = col[ch];
                        for (int k = 0; k < 4; ++k)
                            for (int ch = 0; ch < 3; ++ch) cl.vCol[k][ch] = col[ch];
                        cl.fCol[0] = col[0];
                        cl.fCol[1] = col[1];
                        cl.fCol[2] = col[2];
                    } else {
                        uint8_t maxSky = 0, maxBlk = 0;
                        for (int k = 0; k < 4; ++k) {
                            Probe nb = SampleAt(lat, layer, c + kNeighborX[k], r + kNeighborY[k]);
                            maxSky = std::max(maxSky, nb.sky);
                            maxBlk = std::max(maxBlk, nb.block);
                        }
                        cl.nSky = maxSky;
                        cl.nBlock = maxBlk;
                        const int selfEmit = (int)lat.block[layer][i];   

                        for (int k = 0; k < 4; ++k)
                            shadedAirColor(layer, c, r, kCornerX[k], kCornerY[k], selfEmit, cl.vCol[k]);
                        LightColor((float)self.sky, (float)self.block, cl.fCol);

                        for (int f = 0; f < 6; ++f) {
                            if (f == 3) {
                                
                                
                                
                                
                                const int sLayer = layer - 1;
                                auto shadeAt = [&](int cc, int rr) -> float {
                                    return SampleAt(lat, sLayer, cc, rr).occluded ? 0.2f : 1.0f;
                                };
                                const Probe pC = SampleAt(lat, sLayer, c, r);
                                const Probe pUp = SampleAt(lat, sLayer, c, r + 1);
                                const Probe pDown = SampleAt(lat, sLayer, c, r - 1);
                                const Probe pEast = SampleAt(lat, sLayer, c + 1, r);
                                const Probe pWest = SampleAt(lat, sLayer, c - 1, r);
                                const Probe pNE = SampleAt(lat, sLayer, c + 1, r + 1);
                                const Probe pNW = SampleAt(lat, sLayer, c - 1, r + 1);
                                const Probe pSE = SampleAt(lat, sLayer, c + 1, r - 1);
                                const Probe pSW = SampleAt(lat, sLayer, c - 1, r - 1);
                                const float shUp = shadeAt(c, r + 1);
                                const float shDown = shadeAt(c, r - 1);
                                const float shEast = shadeAt(c + 1, r);
                                const float shWest = shadeAt(c - 1, r);
                                const float shCenter = shadeAt(c, r);
                                auto cornerShade = [&](const Probe& a, const Probe& b, int dc, int dr) -> float {
                                    
                                    if (a.occluded && b.occluded) return 0.2f;
                                    return shadeAt(dc, dr);
                                };
                                const float scNE = cornerShade(pUp, pEast, c + 1, r + 1);     
                                const float scNW = cornerShade(pUp, pWest, c - 1, r + 1);     
                                const float scSE = cornerShade(pDown, pEast, c + 1, r - 1);   
                                const float scSW = cornerShade(pDown, pWest, c - 1, r - 1);   
                                const float lvlNW = (shWest + shUp + scNW + shCenter) * 0.25f;   
                                const float lvlNE = (shEast + shUp + scNE + shCenter) * 0.25f;   
                                const float lvlSE = (shEast + shDown + scSE + shCenter) * 0.25f; 
                                const float lvlSW = (shWest + shDown + scSW + shCenter) * 0.25f; 
                                auto blend4 = [&](const Probe& n1, const Probe& n2, const Probe& n3,
                                                  int& outSky, int& outBlk) {
                                    int s1 = n1.sky, s2 = n2.sky, s3 = n3.sky, sc = pC.sky;
                                    int b1 = n1.block, b2 = n2.block, b3 = n3.block, bc = pC.block;
                                    
                                    if (sc > 2 || bc > 2) {
                                        if (s1 == 0) s1 = sc;
                                        if (s2 == 0) s2 = sc;
                                        if (s3 == 0) s3 = sc;
                                        if (b1 == 0) b1 = bc;
                                        if (b2 == 0) b2 = bc;
                                        if (b3 == 0) b3 = bc;
                                    }
                                    outSky = (s1 + s2 + s3 + sc) >> 2;
                                    outBlk = (b1 + b2 + b3 + bc) >> 2;
                                };
                                auto setFrontVert = [&](int k, const Probe& n1, const Probe& n2, const Probe& n3,
                                                        float shade) {
                                    int skyV = 0, blkV = 0;
                                    blend4(n1, n2, n3, skyV, blkV);
                                    float blkF = std::max((float)blkV, (float)selfEmit);
                                    float col[3];
                                    LightColor((float)skyV, blkF, col);
                                    cl.vc[3][k][0] = col[0] * shade;
                                    cl.vc[3][k][1] = col[1] * shade;
                                    cl.vc[3][k][2] = col[2] * shade;
                                };
                                
                                
                                setFrontVert(0, pEast, pDown, pSE, lvlSE);
                                setFrontVert(1, pWest, pDown, pSW, lvlSW);
                                setFrontVert(2, pWest, pUp, pNW, lvlNW);
                                setFrontVert(3, pEast, pUp, pNE, lvlNE);
                                continue;
                            }
                            const int sampleLayer = (f == 2) ? (layer + 1) : layer;
                            Probe adj = SampleAt(lat, sampleLayer,
                                                 c + kFaceCentreDx[f][0], r + kFaceCentreDy[f][0]);
                            if (adj.occluded) {
                                for (int k = 0; k < 4; ++k) cl.vc[f][k][0] = -1.0f;
                                continue;
                            }
                            for (int k = 0; k < 4; ++k) {
                                airVertexColor(sampleLayer,
                                               c + kFaceCentreDx[f][k], r + kFaceCentreDy[f][k],
                                               kFaceDx[f][k], kFaceDy[f][k], selfEmit, cl.vc[f][k]);
                            }
                        }
                    }
                    if (lat.fullbright[layer][i]) {
                        float fb[3];
                        LightColor(15.0f, 15.0f, fb);
                        for (int f = 0; f < 6; ++f)
                            for (int k = 0; k < 4; ++k)
                                for (int ch = 0; ch < 3; ++ch) cl.vc[f][k][ch] = fb[ch];
                        for (int k = 0; k < 4; ++k)
                            for (int ch = 0; ch < 3; ++ch) cl.vCol[k][ch] = fb[ch];
                        cl.fCol[0] = fb[0]; cl.fCol[1] = fb[1]; cl.fCol[2] = fb[2];
                        cl.sky = cl.nSky = 15;
                        cl.block = cl.nBlock = 15;
                    }
                }
                target.emplace(CellKey(c, r), cl);
            }
        }
    }
}

void CellLightRGB(float x, float y, int layer, float out[3]) {
    const float bs = BLOCK_PX * g_scale;
    const int c = (int)std::floor((x - g_worldOx) / bs);
    const int r = (int)std::floor((g_worldGround - y) / bs);
    auto& table = layer ? g_lightBg : g_lightFg;
    auto it = table.find(CellKey(c, r));
    float sky = 15.0f, block = 0.0f;
    if (it != table.end()) {
        if (it->second.solid) {
            sky = it->second.nSky;
            block = it->second.nBlock;
        } else {
            sky = it->second.sky;
            block = it->second.block;
        }
    }
    LightColor(sky, block, out);
}
