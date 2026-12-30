// A separate translation unit with no Luau headers or VM calls. A cooperative
// owner provides the opaque stack and index of a new, writable globals table.
#include "../src/luau-bindings.hpp"
#include <cassert>

bool installMachineLibraries(void* state,int globals,const MLApi* api,bool trusted) {
    using namespace dtm::vm;
    return installEnvironment(state,globals,api,trusted ? Access::queries : Access::disabled);
}
