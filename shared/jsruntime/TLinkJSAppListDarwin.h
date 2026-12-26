#pragma once
#include "TLinkJSAppCore.h"
#import <Foundation/Foundation.h>

namespace TLinkJSSDK { namespace App { namespace Darwin {
Code readList(size_t,Catalog &,const std::function<bool()> &);
// Trusted native seam for owned fixtures; no class/path input is exposed to JS.
Code readListWithClasses(Class workspace,Class proxy,size_t,Catalog &,const std::function<bool()> &);
}}}
