#pragma once
#include "TLinkJSAppCore.h"
#import <Foundation/Foundation.h>

namespace TLinkJSSDK { namespace App { namespace Darwin {
// Implemented beside the existing A2 registration reader. Classes and paths
// come from the native registry; JS supplies only a validated bundle ID.
Code readInfo(const std::string &,Info &,const std::function<bool()> &);
Code readInfoWithProxyClass(Class,const std::string &,Info &,const std::function<bool()> &);
}}}
