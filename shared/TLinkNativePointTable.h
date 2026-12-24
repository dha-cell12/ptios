#ifndef TLINK_NATIVE_POINT_TABLE_H
#define TLINK_NATIVE_POINT_TABLE_H
#include "TLinkBoundedSize.h"
#include <cstddef>
#include <vector>

// Count the complete input while retaining only the existing 512-entry prefix.
// Preserve update order: bytes first, vector publication, then point count. If
// push_back throws, callers retain the same partial accounting as before.
template<size_t TableLimit,class Point,class Allocator>
inline void TLinkNativeAppendPoint(std::vector<Point,Allocator> &points,size_t &pointCount,
                            size_t &tableUnits,const Point &point,size_t extra) {
    static_assert(TableLimit<size_t(-1),"point table needs a saturation sentinel");
    tableUnits=TLinkSaturatedSizeAdd<TableLimit>(tableUnits,extra);
    if(points.size()<512)points.push_back(point);
    if(pointCount<513)++pointCount;
}
#endif
