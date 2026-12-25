#ifndef TLINK_SETTING_MUTATION_NATIVE_H
#define TLINK_SETTING_MUTATION_NATIVE_H
#import <Foundation/Foundation.h>
#include <functional>
// S2b1 native candidate only: no JS/task/remote binding. Production qualification
// is denied in this candidate. Callers need an explicit parent native budget
// and an actor-stop callback; an empty callback is rejected.
// The callback must be thread-safe and bind a caller identity whose lifetime
// covers this synchronous call. No owner/session is inferred by the candidate.
NSDictionary *TLinkSettingMutationCapabilities(void);
NSDictionary *TLinkRunSettingMutation(NSDictionary *request,const std::function<bool()> &actorStopped);
#endif
