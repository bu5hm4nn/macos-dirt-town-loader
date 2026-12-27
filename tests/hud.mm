#import <AppKit/AppKit.h>
#include "hud.hpp"
#include <cassert>

// Standalone visual integration test. No Steam, game or external app involved.
int main() {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,640,420)
            styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
        window.title = @"DTM HUD test";
        [window center];
        MLApi api{};
        setupHud(api);
        dispatch_async(dispatch_get_main_queue(), ^{
            [window makeKeyAndOrderFront:nil];
            [NSApp activateIgnoringOtherApps:YES];
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 500*NSEC_PER_MSEC),dispatch_get_main_queue(), ^{
                assert(NSApp.active && window.keyWindow);
                MLCard card{};
                card.title = "Dirt Town Mod Loader";
                card.state = "Keyboard and card display active";
                card.keys = 1;
                card.key[0] = "Ctrl+Shift+H";
                card.what[0] = "Release to dismiss";
                api.Card(&card);
                api.Toast("Dirt Town · Native HUD test");
                dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 120*NSEC_PER_MSEC),dispatch_get_main_queue(), ^{
                    assert(window.keyWindow && window.childWindows.count == 2 && api.NoticeBottom() > 0);
                    for (NSWindow* child in window.childWindows) {
                        assert(child.visible && child.ignoresMouseEvents && !child.keyWindow);
                        assert(NSContainsRect(window.frame, child.frame));
                        NSView* view = child.contentView;
                        NSBitmapImageRep* bitmap = [view bitmapImageRepForCachingDisplayInRect:view.bounds];
                        [view cacheDisplayInRect:view.bounds toBitmapImageRep:bitmap];
                        NSColor* stripe = [[bitmap colorAtX:1 y:bitmap.pixelsHigh/2] colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
                        // Allow for color conversion through the display's ICC profile.
                        assert(stripe && stripe.redComponent > 0.6 && stripe.redComponent - stripe.greenComponent > 0.25);
                        NSColor* paper = [[bitmap colorAtX:bitmap.pixelsWide-4 y:bitmap.pixelsHigh/2] colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
                        assert(paper && paper.redComponent > 0.8 && paper.greenComponent > 0.7 && paper.blueComponent < 0.8);
                        NSString* path = NSMidY(child.frame) > NSMidY(window.frame) ? @"build/toast.png" : @"build/card.png";
                        [[bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:path atomically:YES];
                    }
                });
                dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 600*NSEC_PER_MSEC),dispatch_get_main_queue(), ^{
                    assert(window.childWindows.count == 1 && api.NoticeBottom() > 0);
                });
                dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 2700*NSEC_PER_MSEC),dispatch_get_main_queue(), ^{
                    assert(window.childWindows.count == 0 && api.NoticeBottom() == 0);
                    puts("PASS: AppKit HUD visibility, focus, click-through and expiry");
                    [NSApp terminate:nil];
                });
            });
        });
        [NSApp run];
    }
}
