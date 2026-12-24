





#pragma once
#include <string>

void AutoBrainInit();                  
void AutoBrainLoadPet(int petId);      
void AutoBrainStopPet(int petId);      
bool AutoBrainMode(int petId = 1);
void AutoBrainSetMode(bool on, int petId = 1);   
void AutoBrainTick(float dt);          
void SetAutoInterval(float sec, int petId = 1);  
void AutoBrainInterrupt(int petId = 1);          

bool AutoBrainThinking(int petId);


bool AutoBrainSocialReply(int petId, int fromId, const std::wstring& fromName,
                          const std::wstring& heard, bool targeted, int parentDepth);



bool AutoBrainSocialInitiate(int petId, int targetId, bool toAll, const std::string& scene);
