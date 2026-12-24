





#pragma once
#include <string>

namespace Sound {




bool Init(const std::wstring& mcRoot);


void Shutdown();


bool IsReady();





void PlayBlockSound(int defId, bool isBreak);




void PlayBlockHitSound(int defId);



void PlayEvent(const char* ev, float volume, float pitch);



void Update();

} 
