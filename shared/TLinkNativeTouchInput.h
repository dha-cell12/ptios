#ifndef TLINK_NATIVE_TOUCH_INPUT_H
#define TLINK_NATIVE_TOUCH_INPUT_H

#import <Foundation/Foundation.h>
#include <climits>
#include <cmath>

namespace TLinkNativeTouchInput {
// Gesture coordinates historically use permissive floatValue conversion;
// zoom fields use strict scanners. Preserve these distinct public contracts.
template<class Scalar>
bool gesturePoint(NSString *text, Scalar *x, Scalar *y) {
    NSArray<NSString *> *xy = [text componentsSeparatedByString:@","];
    if (xy.count != 2) return false;
    if (x) *x = [xy[0] floatValue];
    if (y) *y = [xy[1] floatValue];
    return true;
}
inline bool zoomNumber(NSString *text, double *value) {
    if (![text isKindOfClass:[NSString class]] || text.length == 0) return false;
    NSScanner *scanner = [NSScanner scannerWithString:text];
    double parsed = 0.0;
    if (![scanner scanDouble:&parsed] || !scanner.isAtEnd || !std::isfinite(parsed)) return false;
    if (value) *value = parsed;
    return true;
}
inline bool zoomInteger(NSString *text, int *value) {
    if (![text isKindOfClass:[NSString class]] || text.length == 0) return false;
    NSScanner *scanner = [NSScanner scannerWithString:text];
    long long parsed = 0;
    if (![scanner scanLongLong:&parsed] || !scanner.isAtEnd || parsed < INT_MIN || parsed > INT_MAX) return false;
    if (value) *value = (int)parsed;
    return true;
}
}
#endif
