// AppKit rendering of the MIT-licensed veilednet v4.1.7 paper HUD.
// Palette, proportions and placement: src/kit_spawner.cpp (upstream/LICENSE).
#import <AppKit/AppKit.h>
#include "hud.hpp"

namespace {
using Cards = std::vector<dtm::Hud::Card>;
NSColor* rgb(int r, int g, int b, CGFloat alpha = 1) {
    return [NSColor colorWithSRGBRed:r/255.0 green:g/255.0 blue:b/255.0 alpha:alpha];
}
CGFloat scaleFor(CGFloat height) {
    return height < 800 ? 0.8 : height < 1300 ? 1 : height < 1700 ? 1.25 : height < 2000 ? 1.5 : 2;
}
NSAttributedString* label(const std::string& value, CGFloat size, NSColor* color, bool caps = false) {
    NSString* text = [NSString stringWithUTF8String:value.c_str()] ?: @"�";
    if (caps) text = [text componentsSeparatedByString:@"##"].firstObject.uppercaseString;
    NSFont* font = [NSFont fontWithName:caps ? @"Roboto-Bold" : @"Roboto-Regular" size:size];
    if (!font) font = [NSFont systemFontOfSize:size weight:caps ? NSFontWeightBold : NSFontWeightRegular];
    return [[NSAttributedString alloc] initWithString:text attributes:@{NSFontAttributeName:font, NSForegroundColorAttributeName:color}];
}
}

@interface DTMPaperView : NSView {
    std::string _toast;
    Cards _cards;
    CGFloat _scale, _limit;
    NSSize _measured;
}
- (NSSize)measure:(const std::string&)toast cards:(const Cards&)cards area:(NSSize)area;
@end

@implementation DTMPaperView
- (BOOL)isFlipped { return YES; }
- (NSSize)layoutSlip:(BOOL)draw {
    const CGFloat k = _scale, edge = floor(6*k);
    const CGFloat pad = _toast.empty() ? floor(22*k) : (floor(44*k)-edge)/2;
    const CGFloat left = pad+edge;
    NSColor *ink = rgb(42,35,22), *muted = rgb(112,98,62);
    CGFloat available = std::max<CGFloat>(24, _limit - 2*pad - edge);
    CGFloat width = _toast.empty() ? std::min<CGFloat>(220*k,available) : 0;
    CGFloat y = floor((_toast.empty() ? 12 : 13)*k);
    auto line = [&](NSAttributedString* s, CGFloat indent = 0) {
        CGFloat maxWidth = std::max<CGFloat>(1, available-indent);
        auto options = NSStringDrawingUsesLineFragmentOrigin | NSStringDrawingUsesFontLeading;
        auto sz = [s boundingRectWithSize:NSMakeSize(maxWidth,CGFLOAT_MAX) options:options].size;
        CGFloat h = ceil(sz.height);
        if (draw) [s drawWithRect:NSMakeRect(left+indent,y,maxWidth,h) options:options];
        width = std::max(width, indent + ceil(sz.width));
        y += h;
    };
    if (!_toast.empty()) {
        line(label(_toast,13.5*k,ink,true));
        return NSMakeSize(width+2*pad+edge, y+floor(13*k));
    }
    for (size_t i = 0; i < _cards.size(); ++i) {
        const auto& card = _cards[i];
        if (i) {
            if (draw) { [rgb(170,150,96) setFill]; NSRectFill(NSMakeRect(left,y+floor(6*k),NSWidth(self.bounds)-left-pad,ceil(k))); }
            y += floor(14*k);
        }
        line(label(card.title,13.5*k,muted,true));
        if (!card.state.empty()) { y += 2*k; line(label(card.state,17*k,ink)); }
        CGFloat x = 0, chipH = floor(24*k);
        for (const auto& pair : card.keys) {
            if (pair.first.empty() && pair.second.empty()) continue;
            auto key = label(pair.first,13.5*k*0.92,rgb(236,220,160),true);
            auto desc = label(pair.second,17*k*0.95,ink);
            CGFloat chipW = std::min(available,std::max(chipH,ceil(key.size.width+14*k)));
            CGFloat row = chipW+8*k+ceil(desc.size.width);
            if (x && x+row > available) { x = 0; y += chipH+6*k; }
            if (draw) {
                auto box = NSMakeRect(left+x,y+3*k,chipW,chipH);
                [ink setFill];
                [[NSBezierPath bezierPathWithRoundedRect:box xRadius:3*k yRadius:3*k] fill];
                [key drawAtPoint:NSMakePoint(floor(NSMidX(box)-key.size.width/2),floor(NSMidY(box)-key.size.height/2))];
            }
            if (row > available) {
                y += chipH+6*k;
                width = std::max(width,chipW);
                line(desc);
                x = 0;
                continue;
            }
            if (draw) [desc drawAtPoint:NSMakePoint(left+x+chipW+8*k,floor(y+3*k+(chipH-desc.size.height)/2))];
            width = std::max(width,x+row);
            x += row+floor(18*k);
        }
        if (x) y += chipH+6*k;
        if (!card.hint.empty()) { y += 2*k; line(label(card.hint,13*k,muted)); }
    }
    return NSMakeSize(ceil(width+2*pad+edge),ceil(y+floor(12*k)));
}
- (NSSize)measure:(const std::string&)toast cards:(const Cards&)cards area:(NSSize)area {
    CGFloat limit = std::max<CGFloat>(96, floor(area.width-32));
    CGFloat scale = scaleFor(area.height);
    if (_limit != limit || _scale != scale || _toast != toast || _cards != cards) {
        _limit = limit; _scale = scale; _toast = toast; _cards = cards;
        _measured = [self layoutSlip:NO];
        self.needsDisplay = YES;
    }
    return _measured;
}
- (void)drawRect:(NSRect)dirty {
    NSRect b = self.bounds;
    NSGradient* gradient = [[NSGradient alloc] initWithStartingColor:rgb(240,224,166) endingColor:rgb(222,202,130)];
    [gradient drawInRect:b angle:90];
    [rgb(120,96,30,13.0/255) setFill];
    for (CGFloat x = 21*_scale; x < NSWidth(b)-2; x += 21*_scale)
        NSRectFillUsingOperation(NSMakeRect(floor(x),0,1,NSHeight(b)), NSCompositingOperationSourceOver);
    [rgb(178,59,40) setFill];
    NSRectFill(NSMakeRect(0,0,floor(6*_scale),NSHeight(b)));
    [self layoutSlip:YES];
}
@end

CGFloat drawSlip(NSWindow* window, NSPanel* __strong& panel, const std::string& toast, const Cards& cards) {
    if (!window || (toast.empty() && cards.empty())) {
        if (panel) {
            [panel.parentWindow removeChildWindow:panel];
            [panel orderOut:nil];
            panel = nil;
        }
        return 0;
    }
    if (!panel) {
        panel = [[NSPanel alloc] initWithContentRect:NSMakeRect(0,0,100,30)
           styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
           backing:NSBackingStoreBuffered defer:NO];
        panel.releasedWhenClosed = NO;
        panel.ignoresMouseEvents = YES;
        panel.hidesOnDeactivate = YES;
        panel.hasShadow = YES;
        panel.collectionBehavior = NSWindowCollectionBehaviorFullScreenAuxiliary | NSWindowCollectionBehaviorIgnoresCycle;
        panel.contentView = [[DTMPaperView alloc] initWithFrame:panel.contentView.bounds];
    }
    NSRect area = [window convertRectToScreen:window.contentLayoutRect];
    auto view = (DTMPaperView*)panel.contentView;
    NSSize size = [view measure:toast cards:cards area:area.size];
    CGFloat offset = toast.empty() ? floor(area.size.height*0.135) : floor(90*scaleFor(area.size.height));
    CGFloat y = toast.empty() ? NSMinY(area)+offset : NSMaxY(area)-offset-size.height;
    NSRect frame = NSMakeRect(floor(NSMidX(area)-size.width/2),y,size.width,size.height);
    if (!NSEqualRects(panel.frame,frame)) [panel setFrame:frame display:YES];
    if (panel.parentWindow != window) {
        [panel.parentWindow removeChildWindow:panel];
        [window addChildWindow:panel ordered:NSWindowAbove];
    }
    if (!panel.visible) [panel orderFront:nil];
    return offset+size.height;
}
