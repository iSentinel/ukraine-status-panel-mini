#pragma once
#include <type_traits>
namespace uspmini {
// Construct and initialize one optional display owner. Publish neither
// pointer until the concrete panel has successfully initialized.
// Both factories must return concrete typed pointers; the panel does
// not own its bus. No retry or fallback driver is attempted here.
template<class Bus,class Panel,class MakeBus,class MakePanel>
bool initDisplayOwner(Bus*& bus,Panel*& panel,MakeBus makeBus,MakePanel makePanel){
    static_assert(std::is_final<Bus>::value&&std::is_final<Panel>::value,
                  "Display owner requires final concrete types");
    if(bus||panel)return false;
    auto* b=makeBus();
    if(!b)return false;
    auto* p=makePanel(b);
    if(!p){delete b;return false;}
    if(!p->begin()){delete p;delete b;return false;}
    bus=b;panel=p;return true;
}
}
