// Run the packaged adapter's layout code against controlled UIKit getters on macOS.
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include "shared/jsruntime/TLinkJSUIReadinessCore.h"
#include <cassert>

@protocol UITextInput @end
typedef uint64_t UIAccessibilityTraits;
enum : UIAccessibilityTraits {
    UIAccessibilityTraitButton = 1, UIAccessibilityTraitStaticText = 2,
    UIAccessibilityTraitSelected = 4, UIAccessibilityTraitNotEnabled = 8
};
@class UIWindow;
@interface UIScreen : NSObject
@property(nonatomic,strong) NSObject *coordinateSpace;
@end
@implementation UIScreen @end

@interface UIView : NSObject
@property(nonatomic,weak) UIWindow *window;
@property(nonatomic,weak) UIView *superview;
@property(nonatomic) BOOL hidden, accessibilityElementsHidden, isAccessibilityElement;
@property(nonatomic) CGFloat alpha;
@property(nonatomic) CGAffineTransform transform;
@property(nonatomic) CGRect bounds, reportedFrame;
@property(nonatomic) UIAccessibilityTraits reportedTraits;
@property(nonatomic) NSUInteger traitReads, frameReads;
@property(nonatomic,copy) void (^onTraits)(void);
- (BOOL)isDescendantOfView:(UIView *)ancestor;
- (CGRect)convertRect:(CGRect)rect toView:(UIView *)view;
- (CGRect)accessibilityFrame;
- (UIAccessibilityTraits)accessibilityTraits;
@end
@implementation UIView
- (instancetype)init {
    if ((self=[super init])) {
        self.alpha=1; self.transform=CGAffineTransformIdentity;
        self.bounds=CGRectMake(0,0,300,200);
    }
    return self;
}
- (BOOL)isDescendantOfView:(UIView *)ancestor {
    for (UIView *v=self; v; v=v.superview) if (v==ancestor) return YES;
    return NO;
}
- (CGRect)convertRect:(CGRect)rect toView:(UIView *)view {
    return view==self ? rect : CGRectOffset(rect,20,10);
}
- (CGRect)accessibilityFrame { self.frameReads++; return self.reportedFrame; }
- (UIAccessibilityTraits)accessibilityTraits {
    self.traitReads++;
    if (self.onTraits) self.onTraits();
    return self.reportedTraits;
}
@end
@interface UILabel : UIView @end
@implementation UILabel @end
@interface UIButton : UIView @end
@implementation UIButton @end
@interface UIWindow : UIView
@property(nonatomic,strong) UIScreen *screen;
- (CGRect)convertRect:(CGRect)rect fromCoordinateSpace:(NSObject *)space;
@end
@implementation UIWindow
- (CGRect)convertRect:(CGRect)rect fromCoordinateSpace:(NSObject *)space {
    assert(space && space==self.screen.coordinateSpace);
    return CGRectOffset(rect,-100,-200);
}
@end

namespace U=TLinkJSSDK::UIReady;
using PublicClass=BOOL (^)(UIView *);
constexpr size_t MaxDepth=32;
#include "PackagedControlLayout.inc"

int main() { @autoreleasepool {
    UIWindow *window=[UIWindow new];
    window.screen=[UIScreen new]; window.screen.coordinateSpace=[NSObject new];
    UIView *root=[UIView new]; root.window=window; root.superview=window;
    UIButton *button=[UIButton new]; button.window=window; button.superview=root;
    button.bounds=CGRectMake(0,0,80,50);
    button.isAccessibilityElement=YES;
    button.reportedTraits=UIAccessibilityTraitButton|UIAccessibilityTraitSelected;
    button.reportedFrame=CGRectMake(131,217,20,12);
    __block BOOL approved=YES;
    PublicClass classify=^BOOL(UIView *view){return approved && view==button;};
    ViewLayout row;
    const auto read=[&](ControlSource source){
        return layoutForPublicView(button,root,window,classify,[]{return true;},row,source);
    };
    assert(read(ControlSource::View) && U::sameRect(row.rect,{20,10,80,50}));
    assert(button.traitReads==0 && button.frameReads==0);
    assert(read(ControlSource::Accessibility) && row.visible && row.role==U::Role::Button);
    assert(U::sameRect(row.rect,{31,17,20,12}));
    approved=NO;
    button.traitReads=0; button.frameReads=0;
    assert(!read(ControlSource::Accessibility) && !button.traitReads && !button.frameReads);
    approved=YES;
    root.accessibilityElementsHidden=YES;
    assert(read(ControlSource::Accessibility) && !row.visible && !button.traitReads && !button.frameReads);
    root.accessibilityElementsHidden=NO;
    root.isAccessibilityElement=YES;
    assert(!read(ControlSource::Accessibility) && !button.traitReads && !button.frameReads);
    root.isAccessibilityElement=NO;
    button.isAccessibilityElement=NO;
    assert(read(ControlSource::Accessibility) && !row.visible && !button.traitReads && !button.frameReads);
    button.isAccessibilityElement=YES;
    button.reportedTraits=UIAccessibilityTraitButton|UIAccessibilityTraitStaticText;
    assert(!read(ControlSource::Accessibility) && button.traitReads && !button.frameReads);
    button.reportedTraits=UIAccessibilityTraitButton;
    button.onTraits=^{approved=NO;};
    assert(!read(ControlSource::Accessibility) && !button.frameReads);
    button.onTraits=nil; approved=YES;
    button.reportedFrame=CGRectMake(1,1,20,12);
    assert(!read(ControlSource::Accessibility) && button.frameReads);
} }
