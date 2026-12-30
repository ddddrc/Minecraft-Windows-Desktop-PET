

#pragma once
#include <string>
#include <vector>

struct Pet;


void ItemEntsClear();


void ItemEntsTick(float dt);


int ItemEntsCount();



bool ItemEntsFindNearestPickup(const Pet& pt, float maxHorizontalBlocks,
                               float* outScreenX, int* outBand, int* outItem, int* outCount);


void ItemEntsSaveLines(std::vector<std::string>& out);
void ItemEntsLoadLines(const std::vector<std::string>& lines);


void PushItemEntsWorld(class Renderer& r, float bs);










void SpawnBlockLoot(int col, int row, int id, bool isBg, float explosionRadius = 0.0f,
                    bool headPart = false);



void SpawnBlockDrop(int col, int row, int id, bool isBg, float surviveChance = 1.0f);



void DropStackAtCell(int col, int row, int band, int item, int count);


void DropBlockItemAt(int col, int row, int band, int item, int count);



void DropMobLootAt(float screenFeetX, float screenFeetY, float heightPx, float bs,
                   int band, int item, int count);



void DropItemFromPet(int petId);




bool DropItemFromPetHand(int petSlot, bool all);


void RequestPetDropSlot(int petSlot);






bool DropStackFromPet(Pet& pt, int item, int count, bool thrownFromHand = true, bool randomly = false);
