#include "../src/flow.h"
#include <cassert>
#include <cstdio>
int main(){
 Cycle c;
 // The native selector consumed A to open details.
 c.pressed=true;
 auto tick=[&](bool a,bool b=false,int dir=0){return c.advance(c.edge(a),b,dir);};
 auto press=[&](){tick(false);return tick(true);};
 assert(c.step==Step::Details && c.focus==2);
 for(int i=0;i<60;i++) assert(tick(true)==Action::Stay && c.step==Step::Details);
 assert(press()==Action::Stay && c.step==Step::Question && !c.no);
 for(int i=0;i<60;i++) assert(tick(true)==Action::Stay && c.step==Step::Question);
 assert(press()==Action::Stay && c.step==Step::Setup && c.focus==2);
 for(int i=0;i<60;i++) assert(tick(true)==Action::Stay && c.step==Step::Setup);
 assert(press()==Action::Launch);
 c={}; press(); tick(false,false,1);assert(c.no);
 assert(press()==Action::Stay && c.step==Step::Details);
 press();assert(!c.no);tick(false,true);assert(c.step==Step::Details);
 press();press();tick(false,true);assert(c.step==Step::Details);
 assert(tick(false,true)==Action::Back);
 c={};tick(false,false,1);assert(press()==Action::Customize);
 tick(false,false,1);assert(press()==Action::Video);
 puts("PASS: default path, held input, No, Back, secondary actions");
}
