
#pragma once

class Renderer;
struct Pet;
struct ItemStack;

namespace containerview {


void DrawSlotDecor(Renderer& r, const ItemStack& st, float boxX, float boxY, float hs, float alpha);



void DrawContainerPanel(Renderer& r, Pet& pt, float px0, float py0, float py1, float hs, float alpha);

}   
