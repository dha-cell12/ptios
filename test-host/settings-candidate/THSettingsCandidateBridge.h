#ifndef TH_SETTINGS_CANDIDATE_BRIDGE_H
#define TH_SETTINGS_CANDIDATE_BRIDGE_H
#if !defined(TH_SETTINGS_CANDIDATE_APP) || TH_SETTINGS_CANDIDATE_APP != 1
#error This bridge belongs only to the separate manually operated TestHost target.
#endif
#include "../../shared/TLinkSettingMutationNative.h"
// Implemented by the dedicated UI. False outside a durable, confirmed,
// foreground call scope; this never overrides the production translation unit.
bool THSettingsCandidateExecutionAllowed(void);
NSDictionary *THSettingsCandidateCapabilities(void);
NSDictionary *THSettingsCandidateRun(NSDictionary *request,const std::function<bool()> &actorStopped);
#endif
