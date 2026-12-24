#pragma once
#include <cstdint>
#include <vector>


struct MeshVert {
    float x, y, z;
    float u, v;    
    float shade;   
};

struct PartMesh {
    std::vector<MeshVert> verts; 
};




PartMesh BuildBox(int u, int v, float x0, float y0, float z0,
                  float w, float h, float d, bool mirror,
                  float invU, float invV,
                  float uvW = 0.0f, float uvH = 0.0f, float uvD = 0.0f);

struct PlayerModel {
    PartMesh head, hat, body, armR, armL, legR, legL;
    PartMesh jacket, sleeveR, sleeveL, pantsR, pantsL;   
    PartMesh cape;                                       
    float armPivotX = 5.0f;   
    float legPivotX = 1.9f;
};


PlayerModel BuildPlayerModel(bool slim, int texW, int texH);


PartMesh BuildCapeMeshOF(int texW, int texH);
