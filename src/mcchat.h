


#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace mcchat {

bool On();                                   
void Toggle(bool on);                        
void SetAsciiFont(const std::vector<uint8_t>& bgra, int w);   
void Tick(float dt);                         
void Shutdown();                             

void PushJoin(const std::wstring& name);                        
void PushLeave(const std::wstring& name, bool exiting = false); 
void PushChat(const std::wstring& name, const std::wstring& text);   
void PushSystem(const std::wstring& text);                      
void PushDeath(const std::wstring& text);                       
void PushRawText(const std::wstring& text);                     

bool Busy();                                 

}
