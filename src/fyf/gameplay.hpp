#pragma once
#include <istream>
#include <string>
namespace dtm {
// An additional gate for opt-in tools, not evidence of simulation ownership.
// A menu has a real site and a controller too. Require a completed non-menu
// world build in this process, and stop on transitions or networking.
inline bool gameplay(std::istream& run,unsigned* epoch=nullptr) {
    unsigned builds=0;
    bool building=false, loaded=false, ready=false;
    std::string line;
    while (std::getline(run,line)) {
        if (line.find("world build begins")!=line.npos) {
            ++builds; building=true; loaded=ready=false;
        } else if (line.rfind("site '",0)==0 && line.find("' loaded in ")!=line.npos) {
            loaded=building && line.rfind("site 'start' loaded in ",0)!=0;
            ready=false;
        } else if (line.find("world build ends")!=line.npos) {
            ready=building && loaded; building=false;
        } else if (line.rfind("net:",0)==0 || line.rfind("main menu:",0)==0 ||
                   line.rfind("exit:",0)==0 || line.rfind("quit:",0)==0 ||
                   (line.rfind("walker ",0)==0 && line.find(" player(s)")!=line.npos && line.find(", 1 player(s)")==line.npos)) {
            building=ready=false;
        }
    }
    if (epoch) *epoch=builds;
    return run.eof() && !run.bad() && ready;
}
}
