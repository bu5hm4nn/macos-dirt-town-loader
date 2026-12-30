#import <AppKit/AppKit.h>
#include "input.hpp"
#include "settings.hpp"
#include <array>

namespace {
using dtm::Input;
Input& input() { static Input buttons; return buttons; }
// Physical macOS virtual key positions, US layout. Function and navigation keys
// use hardware codes too, so no text entered in the game is inspected.
const char* button(NSEvent* e) {
    if (e.type == NSEventTypeOtherMouseDown || e.type == NSEventTypeOtherMouseUp) {
        switch (e.buttonNumber) {
            case 2: return "Mouse3";
            case 3: return "Mouse4";
            case 4: return "Mouse5";
            default: return nullptr;
        }
    }
    static const std::array<const char*, 128> codes = {
        "A","S","D","F","H","G","Z","X","C","V",nullptr,"B","Q","W","E","R",
        "Y","T","1","2","3","4","6","5","=","9","7","-","8","0","]","O",
        "U","[","I","P","Enter","L","J","'","K",";","\\",",","/","N","M",".",
        "Tab","Space","`","Bksp",nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,
        "F17","Num.",nullptr,"Num*",nullptr,"Num+",nullptr,nullptr,nullptr,nullptr,nullptr,"Num/","Enter",nullptr,"Num-","F18",
        "F19","=","Num0","Num1","Num2","Num3","Num4","Num5","Num6","Num7","F20","Num8","Num9",nullptr,nullptr,nullptr,
        "F5","F6","F7","F3","F8","F9",nullptr,"F11",nullptr,"F13","F16","F14",nullptr,"F10",nullptr,"F12",
        nullptr,"F15","Ins","Home","PgUp","Del","F4","End","F2","PgDn","F1","Left","Right","Down","Up",nullptr
    };
    return e.keyCode < codes.size() ? codes[e.keyCode] : nullptr;
}
unsigned modifiers(NSEventModifierFlags flags) {
    return ((flags & NSEventModifierFlagControl) ? Input::Ctrl : 0) |
           ((flags & NSEventModifierFlagOption) ? Input::Alt : 0) |
           ((flags & NSEventModifierFlagShift) ? Input::Shift : 0) |
           ((flags & NSEventModifierFlagCommand) ? Input::Command : 0);
}
int query(const char* mod, const char* name, bool edge) {
    if (!NSThread.isMainThread || !mod || !name || !NSApp.active || !NSApp.keyWindow) return 0;
    if (input().held.empty()) {
        if (edge) input().previous.erase({mod,name});
        return 0;
    }
    return input().query(mod,name,dtm::settings::hotkeys(mod,name),edge);
}
}
bool matchesSpawnerShortcut(NSEvent* event) {
    auto key=button(event);
    if (!key) return false;
    Input snapshot;
    snapshot.held.insert(key);
    snapshot.modifiers=modifiers(event.modifierFlags);
    auto keys=dtm::settings::hotkeys("mod_loader","spawner menu");
    static const auto alternative=dtm::parseKey("Ctrl+Shift+F");
    return dtm::pressed(snapshot,keys,false) ||
           (keys.n==1 && cfg::Name(keys)=="F10" && dtm::pressed(snapshot,alternative,false));
}
void setupMacInput(MLApi& table) {
    table.KeyHeld = [](const char* m, const char* k) { return query(m,k,false); };
    table.KeyPressed = [](const char* m, const char* k) { return query(m,k,true); };
    dispatch_async(dispatch_get_main_queue(), ^{
        auto center = NSNotificationCenter.defaultCenter;
        for (NSNotificationName event in @[NSApplicationDidResignActiveNotification, NSWindowDidResignKeyNotification]) {
            [center addObserverForName:event object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification*) { input().reset(); }];
        }
        auto mask = NSEventMaskKeyDown | NSEventMaskKeyUp | NSEventMaskFlagsChanged |
                    NSEventMaskOtherMouseDown | NSEventMaskOtherMouseUp;
        [NSEvent addLocalMonitorForEventsMatchingMask:mask handler:^NSEvent*(NSEvent* e) {
            if (!NSApp.active || !NSApp.keyWindow) return e;
            auto& in = input();
            in.modifiers=modifiers(e.modifierFlags);
            if (e.type == NSEventTypeFlagsChanged) return e;
            if (auto key = button(e)) {
                if (e.type == NSEventTypeKeyDown || e.type == NSEventTypeOtherMouseDown) in.held.insert(key);
                else in.held.erase(key);
            }
            return e;
        }];
    });
}
