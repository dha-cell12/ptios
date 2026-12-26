#pragma once
#include "TLinkJSAppCore.h"
#import <Foundation/Foundation.h>

namespace TLinkJSSDK { namespace App { namespace Darwin {
using StatePIDReader=bool(*)(std::vector<int64_t> &,const std::function<bool()> &);
using StateProcessReader=bool(*)(int64_t,TLinkAppQueriesBackend::Process &,const std::function<bool()> &);
Code support(Operation);
Code supportWithClasses(Operation,Class proxy,Class workspace,bool processPathAvailable);
Code readState(const std::string &,State &,const std::function<bool()> &);
// Native test seam only. No class, process reader or path can come from JS.
Code readStateWithProxyClass(Class,const std::string &,State &,const std::function<bool()> &,
    StatePIDReader,StateProcessReader);
}}}
