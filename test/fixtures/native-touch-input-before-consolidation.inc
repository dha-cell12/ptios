// Frozen from bcd6c623, before shared touch input parsing.
static bool preceding_zx_parseGesturePoint(NSString *text, CGFloat *x, CGFloat *y)
{
    NSArray<NSString *> *xy = [text componentsSeparatedByString:@","];
    if (xy.count != 2) return false;
    if (x) *x = [xy[0] floatValue];
    if (y) *y = [xy[1] floatValue];
    return true;
}
static bool preceding_zx_parseZoomNumber(NSString *text, double *value)
{
    if (![text isKindOfClass:[NSString class]] || text.length == 0) return false;
    NSScanner *scanner = [NSScanner scannerWithString:text];
    double parsed = 0.0;
    if (![scanner scanDouble:&parsed] || !scanner.isAtEnd || !isfinite(parsed)) return false;
    if (value) *value = parsed;
    return true;
}
static bool preceding_zx_parseZoomInteger(NSString *text, int *value)
{
    if (![text isKindOfClass:[NSString class]] || text.length == 0) return false;
    NSScanner *scanner = [NSScanner scannerWithString:text];
    long long parsed = 0;
    if (![scanner scanLongLong:&parsed] || !scanner.isAtEnd || parsed < INT_MIN || parsed > INT_MAX) return false;
    if (value) *value = (int)parsed;
    return true;
}
