



#pragma once
#include <string>
#include <memory>
#include <deque>

struct Goal {
    virtual ~Goal() = default;
    virtual const char* name() const = 0;
    virtual void start() {}
    virtual bool tick(float dt) = 0;    
    virtual void stop() {}              
    virtual void input(struct ManualInput& in) const { (void)in; }   
};

class Brain {
public:
    void enqueue(Goal* g);              
    void clear();                       
    void tick(float dt);                
    void applyInput(struct ManualInput& in) const;   
    bool busy() const { return !!cur_ || !queue_.empty(); }
    const char* curName() const { return cur_ ? cur_->name() : ""; }   
    size_t queued() const { return queue_.size(); }                    
private:
    std::unique_ptr<Goal> cur_;
    std::deque<std::unique_ptr<Goal>> queue_;
    void next();                        
};





void BrainSay(const std::wstring& text, float dur = 0.0f, int depth = 0);





void OpenIconIdleTick(float dt);
