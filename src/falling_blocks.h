


#pragma once
#include <string>
#include <vector>

class Renderer;

namespace falling {

using BreakBridge = bool (*)(int col, int row, bool isBg);


void SetBreakCallback(BreakBridge fn);


void ResetAll();

bool IsGravityBlock(int id);




bool TorchSupported(int col, int row, int band);
bool TorchAttachSupported(int col, int row, int band, int attach);
int TorchAttachForPlacement(int col, int row, int band);   
int TorchAttachAt(int col, int row, int band);              
void SetTorchAttach(int col, int row, int band, int attach);


void NotifyCellChanged(int col, int row, int band);


void SetSimulationEnabled(bool enabled);
void Tick20();
void SetRenderAlpha(float alpha);
void RenderWorld(Renderer& r, float bs);


void SaveLines(std::vector<std::string>& out);
void LoadLines(const std::vector<std::string>& lines);

}   
