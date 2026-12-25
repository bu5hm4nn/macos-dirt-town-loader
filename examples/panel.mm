#import <AppKit/AppKit.h>
#include "modloader.h"

// A child window, not a Metal/ImGui draw callback. Only touch AppKit on the
// main queue after the game has displayed its window. Never activate the panel.
static void attach(const MLApi* api, int attempts) {
    NSWindow* game = NSApp.mainWindow ?: NSApp.keyWindow;
    if (!game.visible || game.contentView.bounds.size.width < 400 || [game isKindOfClass:NSPanel.class]) {
        if (attempts > 0) {
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 250 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
                attach(api, attempts - 1);
            });
        } else api->Log("hello", "no visible game window for status panel");
        return;
    }
    NSRect rect = NSMakeRect(0, 0, 326, 50);
    NSPanel* panel = [[NSPanel alloc] initWithContentRect:rect
        styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
        backing:NSBackingStoreBuffered defer:NO];
    panel.releasedWhenClosed = NO;
    panel.opaque = NO;
    panel.backgroundColor = [NSColor colorWithWhite:0.06 alpha:0.85];
    panel.ignoresMouseEvents = YES;
    panel.hidesOnDeactivate = YES;
    panel.collectionBehavior = NSWindowCollectionBehaviorFullScreenAuxiliary | NSWindowCollectionBehaviorIgnoresCycle;
    NSString* text = [NSString stringWithFormat:@"DTM  •  Dirt Town %s  [%s]\nNo game callbacks · Vehicle unavailable", api->game_version, api->game_id];
    NSTextField* label = [NSTextField labelWithString:text];
    label.font = [NSFont monospacedSystemFontOfSize:12 weight:NSFontWeightMedium];
    label.textColor = NSColor.whiteColor;
    label.maximumNumberOfLines = 2;
    label.frame = NSInsetRect(rect, 12, 8);
    [panel.contentView addSubview:label];
    void (^position)(void) = ^{
        NSRect area = [game convertRectToScreen:game.contentLayoutRect];
        [panel setFrameTopLeftPoint:NSMakePoint(NSMinX(area) + 16, NSMaxY(area) - 16)];
    };
    position();
    [game addChildWindow:panel ordered:NSWindowAbove];
    [panel orderFront:nil];
    __weak NSNotificationCenter* center = NSNotificationCenter.defaultCenter;
    id resize = [center addObserverForName:NSWindowDidResizeNotification object:game queue:nil
                               usingBlock:^(NSNotification*) { position(); }];
    __block id close;
    close = [center addObserverForName:NSWindowWillCloseNotification object:game queue:nil usingBlock:^(NSNotification*) {
        [center removeObserver:resize];
        [center removeObserver:close];
        close = nil;
        [game removeChildWindow:panel];
        [panel orderOut:nil];
    }];
    api->Log("hello", "AppKit panel attached; visible=%d", (int)panel.visible);
}

void showDiagnostics(const MLApi* api) {
    if (!api->game_id[0]) return;
    // Request Apple's own GPU HUD before device creation. No fabricated FPS.
    if (!getenv("MTL_HUD_ENABLED")) setenv("MTL_HUD_ENABLED", "1", 0);
    api->Log("hello", "Metal HUD requested: %s", getenv("MTL_HUD_ENABLED") ?: "unset");
    dispatch_async(dispatch_get_main_queue(), ^{ attach(api, 120); });
}
