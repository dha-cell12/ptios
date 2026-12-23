// Frozen from bcd6c623; arithmetic/error order are compatibility oracles.
static void preceding_zoomPoints(CGPoint *points,
                          int fingerCount,
                          double centerX,
                          double centerY,
                          double radius,
                          double angleDegrees)
{
    const double degreesToRadians = 3.14159265358979323846 / 180.0;
    double baseAngle = angleDegrees * degreesToRadians;
    for (int finger = 0; finger < fingerCount; finger++) {
        double angle = baseAngle + (2.0 * 3.14159265358979323846 * (double)finger / (double)fingerCount);
        points[finger] = CGPointMake((CGFloat)(centerX + cos(angle) * radius),
                                    (CGFloat)(centerY + sin(angle) * radius));
    }
}

static const char *precedingZoomError(const TLinkNativeZoom::Plan &p) {
    const int durationMs=p.durationMs,fingerCount=p.fingerCount,steps=p.steps,baseFinger=p.baseFinger;
    const double startRadius=p.startRadius,endRadius=p.endRadius,angleDegrees=p.angleDegrees;
    if (durationMs < 50 || durationMs > 5000) return "zoom_duration_out_of_range min=50 max=5000";
    if (fingerCount != 2 && fingerCount != 3) return "zoom_finger_count_unsupported allowed=2,3";
    if (steps < 2 || steps > 120) return "zoom_steps_out_of_range min=2 max=120";
    if (startRadius <= 0.0 || endRadius <= 0.0) return "zoom_radius_invalid positive_required=1";
    if (startRadius == endRadius) return "zoom_radius_unchanged";
    if (angleDegrees < -360.0 || angleDegrees > 360.0) return "zoom_angle_out_of_range min=-360 max=360";
    if (baseFinger < 0 || baseFinger > 20 - fingerCount) return "zoom_finger_range_invalid allowed=0..19";
    return nullptr;
}

static bool precedingZoomPreflight(const TLinkNativeZoom::Plan &p,double width,double height,TLinkNativeZoom::InvalidPoint &bad) {
    bad={-1,-1};
    CGPoint points[3];
    for(int step=0;step<p.steps;++step){
        double t=(double)step/(double)(p.steps-1);
        double radius=p.startRadius+(p.endRadius-p.startRadius)*t;
        preceding_zoomPoints(points,p.fingerCount,p.centerX,p.centerY,radius,p.angleDegrees);
        for(int finger=0;finger<p.fingerCount;++finger){
            if(points[finger].x<0.0||points[finger].x>=width||points[finger].y<0.0||points[finger].y>=height){
                bad={step,p.baseFinger+finger};return false;
            }
        }
    }
    return true;
}
