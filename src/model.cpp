#include "model.h"



static void PushQuad(PartMesh& out, const float p[4][3],
                     float a0, float b0, float a1, float b1,
                     float shade, float invU, float invV, bool reverse = false) {
    const float uv[4][2] = { { a1, b0 }, { a0, b0 }, { a0, b1 }, { a1, b1 } };
    const int idxF[6] = { 0, 1, 2, 0, 2, 3 };
    const int idxR[6] = { 3, 2, 1, 3, 1, 0 };
    const int* idx = reverse ? idxR : idxF;
    for (int i = 0; i < 6; ++i) {
        int k = idx[i];
        out.verts.push_back({ p[k][0], p[k][1], p[k][2], uv[k][0] * invU, uv[k][1] * invV, shade });
    }
}






PartMesh BuildBox(int u, int v, float x0, float y0, float z0,
                  float w, float h, float d, bool mirror,
                  float invU, float invV,
                  float uvW, float uvH, float uvD) {
    PartMesh out;
    out.verts.reserve(36);
    float uw = uvW > 0.0f ? uvW : w;
    float uh = uvH > 0.0f ? uvH : h;
    float ud = uvD > 0.0f ? uvD : d;
    float x1 = x0 + w, y1 = y0 + h, z1 = z0 + d;
    float X0 = mirror ? x1 : x0;   
    float X1 = mirror ? x0 : x1;   
    float u0 = (float)u, u1 = u0 + ud, u2 = u1 + uw, u22 = u2 + uw, u3 = u2 + ud, u4 = u3 + uw;
    float v0 = (float)v, v1 = v0 + ud, v2 = v1 + uh;

    
    { const float p[4][3] = { { X1,y0,z1 },{ X0,y0,z1 },{ X0,y0,z0 },{ X1,y0,z0 } };  
      PushQuad(out, p, u1, v0, u2, v1, 1.0f, invU, invV, mirror); }
    { const float p[4][3] = { { X1,y1,z0 },{ X0,y1,z0 },{ X0,y1,z1 },{ X1,y1,z1 } };  
      PushQuad(out, p, u2, v1, u22, v0, 0.5f, invU, invV, mirror); }
    { const float p[4][3] = { { X0,y0,z0 },{ X0,y0,z1 },{ X0,y1,z1 },{ X0,y1,z0 } };  
      PushQuad(out, p, u0, v1, u1, v2, 0.6f, invU, invV, mirror); }
    { const float p[4][3] = { { X1,y0,z0 },{ X0,y0,z0 },{ X0,y1,z0 },{ X1,y1,z0 } };  
      PushQuad(out, p, u1, v1, u2, v2, 0.8f, invU, invV, mirror); }
    { const float p[4][3] = { { X1,y0,z1 },{ X1,y0,z0 },{ X1,y1,z0 },{ X1,y1,z1 } };  
      PushQuad(out, p, u2, v1, u3, v2, 0.6f, invU, invV, mirror); }
    { const float p[4][3] = { { X0,y0,z1 },{ X1,y0,z1 },{ X1,y1,z1 },{ X0,y1,z1 } };  
      PushQuad(out, p, u3, v1, u4, v2, 0.8f, invU, invV, mirror); }
    return out;
}


PlayerModel BuildPlayerModel(bool slim, int texW, int texH) {
    PlayerModel m;
    float iu = 1.0f / (float)texW, iv = 1.0f / (float)texH;
    bool old = texH < 64;   
    float aw = slim ? 3.0f : 4.0f;

    m.head = BuildBox(0, 0,   -4.0f, -8.0f, -4.0f, 8, 8, 8, false, iu, iv);
    
    
    m.hat  = BuildBox(32, 0,  -4.5f, -8.5f, -4.5f, 9, 9, 9, false, iu, iv, 8, 8, 8);
    m.body = BuildBox(16, 16, -4.0f, 0.0f, -2.0f, 8, 12, 4, false, iu, iv);
    m.armR = BuildBox(40, 16, slim ? -2.0f : -3.0f, -2.0f, -2.0f, aw, 12, 4, false, iu, iv);
    m.armL = old ? BuildBox(40, 16, -1.0f, -2.0f, -2.0f, aw, 12, 4, true, iu, iv)
                 : BuildBox(32, 48, -1.0f, -2.0f, -2.0f, aw, 12, 4, false, iu, iv);
    m.legR = BuildBox(0, 16,  -2.0f, 0.0f, -2.0f, 4, 12, 4, false, iu, iv);
    m.legL = old ? BuildBox(0, 16, -2.0f, 0.0f, -2.0f, 4, 12, 4, true, iu, iv)
                 : BuildBox(16, 48, -2.0f, 0.0f, -2.0f, 4, 12, 4, false, iu, iv);
    m.armPivotX = 5.0f;
    m.legPivotX = 1.9f;

    
    
    if (!old) {
        m.jacket  = BuildBox(16, 32, -4.25f, -0.25f, -2.25f, 8.5f, 12.5f, 4.5f, false, iu, iv, 8, 12, 4);
        m.sleeveR = BuildBox(40, 32, slim ? -2.25f : -3.25f, -2.25f, -2.25f,
                             slim ? 3.5f : 4.5f, 12.5f, 4.5f, false, iu, iv, slim ? 3.0f : 4.0f, 12, 4);
        m.sleeveL = BuildBox(48, 48, -1.25f, -2.25f, -2.25f,
                             slim ? 3.5f : 4.5f, 12.5f, 4.5f, false, iu, iv, slim ? 3.0f : 4.0f, 12, 4);
        m.pantsR  = BuildBox(0, 32, -2.25f, -0.25f, -2.25f, 4.5f, 12.5f, 4.5f, false, iu, iv, 4, 12, 4);
        m.pantsL  = BuildBox(0, 48, -2.25f, -0.25f, -2.25f, 4.5f, 12.5f, 4.5f, false, iu, iv, 4, 12, 4);
    }

    
    
    m.cape = BuildBox(0, 0, -5.0f, 0.0f, -1.0f, 10, 16, 1, false, 1.0f / 64.0f, 1.0f / 32.0f);
    return m;
}




PartMesh BuildCapeMeshOF(int texW, int texH) {
    PartMesh out;
    out.verts.reserve(36);
    float k = (float)texW / 46.0f;
    float iu = 1.0f / (float)texW, iv = 1.0f / (float)texH;
    float X0 = -5.0f, X1 = 5.0f, y0 = 0.0f, y1 = 16.0f, z0 = -1.0f, z1 = 0.0f;
    auto q = [&](const float p[4][3], float a, float b, float c, float d, float shade) {
        PushQuad(out, p, a * iu, b * iv, c * iu, d * iv, shade, 1.0f, 1.0f);
    };
    { const float p[4][3] = { { X1,y0,z1 },{ X0,y0,z1 },{ X0,y0,z0 },{ X1,y0,z0 } };  
      q(p, k, 0, 11 * k, k, 1.0f); }
    { const float p[4][3] = { { X1,y1,z0 },{ X0,y1,z0 },{ X0,y1,z1 },{ X1,y1,z1 } };  
      q(p, 12 * k, 17 * k, 22 * k, 18 * k, 0.5f); }
    { const float p[4][3] = { { X0,y0,z0 },{ X0,y0,z1 },{ X0,y1,z1 },{ X0,y1,z0 } };  
      q(p, 0, k, k, 17 * k, 0.6f); }
    { const float p[4][3] = { { X1,y0,z0 },{ X0,y0,z0 },{ X0,y1,z0 },{ X1,y1,z0 } };  
      q(p, k, k, 11 * k, 17 * k, 0.8f); }
    { const float p[4][3] = { { X1,y0,z1 },{ X1,y0,z0 },{ X1,y1,z0 },{ X1,y1,z1 } };  
      q(p, 11 * k, k, 12 * k, 17 * k, 0.6f); }
    { const float p[4][3] = { { X0,y0,z1 },{ X1,y0,z1 },{ X1,y1,z1 },{ X0,y1,z1 } };  
      q(p, 12 * k, k, 22 * k, 17 * k, 0.8f); }
    return out;
}
