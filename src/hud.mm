#import <AppKit/AppKit.h>
#include "hud.hpp"
#include <atomic>
#include <mutex>

using Cards = std::vector<dtm::Hud::Card>;
CGFloat drawSlip(NSWindow*, NSPanel* __strong&, const std::string&, const Cards&);
namespace {
struct Overlay {
    std::mutex lock;
    dtm::Hud hud;
    bool scheduled = false;
    std::atomic<float> bottom{0};
};
Overlay& overlay() { static Overlay o; return o; }
uint64_t millis() { return clock_gettime_nsec_np(CLOCK_MONOTONIC) / 1000000; }

// Only the main queue owns AppKit objects. Never activate or take input.
void refresh() {
    static NSPanel *toast, *cards;
    auto& o = overlay();
    std::string text;
    Cards stack;
    bool active;
    {
        std::lock_guard lock(o.lock);
        auto now = millis();
        if (now < o.hud.toastUntil) text = o.hud.toast;
        stack = o.hud.cards(now);
        active = o.scheduled = !text.empty() || !stack.empty();
    }
    NSWindow* game = NSApp.mainWindow ?: NSApp.keyWindow;
    if (!NSApp.active || !game.visible || [game isKindOfClass:NSPanel.class]) game = nil;
    o.bottom = float(drawSlip(game,toast,text,{}));
    drawSlip(game,cards,{},stack);
    if (active) dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 33*NSEC_PER_MSEC),dispatch_get_main_queue(),^{ refresh(); });
}
void schedule(Overlay& o) {
    if (o.scheduled) return;
    o.scheduled = true;
    dispatch_async(dispatch_get_main_queue(), ^{ refresh(); });
}
}
void setupHud(MLApi& api) {
    api.Card = [](const MLCard* c) {
        if (!c || !c->title) return;
        auto& o = overlay();
        std::lock_guard lock(o.lock);
        o.hud.card(c, millis());
        schedule(o);
    };
    api.Toast = [](const char* text) {
        if (!text || !*text) return;
        auto& o = overlay();
        std::lock_guard lock(o.lock);
        o.hud.notice(text, millis());
        schedule(o);
    };
    api.NoticeBottom = [] { return overlay().bottom.load(); };
}
