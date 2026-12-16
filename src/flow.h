#pragma once
enum class Step { Details, Question, Setup };
enum class Action { Stay, Back, Customize, Video, Launch };
struct Cycle {
    Step step=Step::Details;
    int focus=2;
    bool no=false;
    bool pressed=false;
    bool edge(bool down) {
        bool result=down && !pressed;
        pressed=down;
        return result;
    }
    Action advance(bool ok,bool back,int direction) {
        if(step==Step::Question) {
            if(back || (ok && no)) step=Step::Details;
            else if(ok) {step=Step::Setup;focus=2;}
            else if(direction) no=!no;
        } else if(back) {
            if(step==Step::Details) return Action::Back;
            step=Step::Details; focus=2;
        } else if(direction) focus=(focus+direction+3)%3;
        else if(ok) {
            if(step==Step::Setup) return Action::Launch;
            if(focus==0) return Action::Customize;
            if(focus==1) return Action::Video;
            step=Step::Question;no=false;
        }
        return Action::Stay;
    }
};
