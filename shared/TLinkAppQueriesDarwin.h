#ifndef TLINK_APP_QUERIES_DARWIN_H
#define TLINK_APP_QUERIES_DARWIN_H
#include "TLinkAppQueriesNative.h"
#include "TLinkAppQueriesBackend.h"
#import <Foundation/Foundation.h>

// Unbound candidate factory. Discovery happens only inside the validated native
// call's budget/actor scope, never at construction. URL/foreground unsupported.
TLinkAppQueryProvider TLinkDarwinAppQueryProvider(void);

namespace TLinkAppQueriesDarwin {
using Stop=std::function<bool()>;
// Internal seams shared by the actual provider and Apple fixtures. Paths may
// only come from the app registry, never from a task/request/JS caller.
bool ReadRegistration(NSString *bundleId,NSURL *bundleURL,TLinkAppQueriesBackend::Registration &out,const Stop &stop);
bool ReadProcess(int64_t pid,TLinkAppQueriesBackend::Process &out,const Stop &stop);
bool ReadPIDs(std::vector<int64_t> &out,const Stop &stop);
bool ReadProxyRegistration(id proxy,TLinkAppQueriesBackend::Registration &out,const Stop &stop);
void ReadRunningWithRegistryClasses(Class workspace,Class proxy,TLinkAppQueries::RunningObservation &out,const Stop &stop);
}
#endif
