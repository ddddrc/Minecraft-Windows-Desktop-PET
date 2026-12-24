



#pragma once
#include <string>
#include "brain.h"

using SkillMakeFn = Goal* (*)(const wchar_t* arg);  

struct SkillDef {
    const char* name;    
    const char* desc;    
    const char* args;    
    const char* tags;    
    SkillMakeFn make;    
};

bool            SkillAdd(const SkillDef* def);                        
const SkillDef* SkillFind(const char* name);                          
bool            SkillDispatch(const char* name, const wchar_t* arg);  
std::string     SkillPromptUtf8(const char* wantTags);                


#define PET_SKILL(var, NAME, DESC, ARGS, TAGS, MAKE) \
    static const SkillDef s_skill_##var = { NAME, DESC, ARGS, TAGS, MAKE }; \
    static const bool s_reg_##var = SkillAdd(&s_skill_##var);
