






#pragma once
#include <string>
#include <functional>

namespace chatcore {

enum class Kind { Reply, Info };   
using DisplayFn = std::function<void(Kind, const char* utf8)>;   

bool Init();        
void Turn(const std::string& userUtf8, const DisplayFn& display);   

void NotifyUserChat(const std::string& userUtf8);
bool PetAlive();    

void SetPet(int petId);
int  Pet();


void SetExtraContext(const std::string& text);



void SetEphemeral(bool on);
bool Ephemeral();

bool NewSession(const DisplayFn& display);

}
