


#pragma once
#include <string>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace llm {

struct Msg { std::string role, content; };



void Lock();
void Unlock();

bool Init(int petId = 1);                       
void UsePet(int petId);                         
int  PetId();                                   
bool HaveKey();
const std::string& Key();
const std::string& Model();
const std::string& Base();
const std::string& ChatDir();

const std::string& Persona();                   
void AppendPersona(const std::string& utf8);    

const std::vector<std::string>& Memory();
void AddMemory(const std::string& m);           
bool DelMemory(const std::string& subUtf8);     
void ClearMemory();


std::string Complete(const std::vector<Msg>& msgs, int maxTokens = 300, float temp = 0.8f);
std::string LastError();                  
void SetModel(const std::string& utf8);   
void SetKey(const std::string& utf8);     
void SetBase(const std::string& utf8);    
void SetThinking(bool on);                
void ClearMemory();                       
std::string JsonEsc(const std::string& s);
std::string Utf8Fix(const std::string& s);  


void HistAppend(const char* which, const char* role, const std::string& content);
std::vector<Msg> HistLoad(const char* which, int max);


std::wstring Utf8ToWide(const std::string& s);
std::string WideToUtf8(const std::wstring& w);


struct SeenWin { std::wstring exe, title; RECT rc; };
std::vector<SeenWin> SeeWindows();

std::string SeenText(const std::string& facingUtf8, long petX);

}  
