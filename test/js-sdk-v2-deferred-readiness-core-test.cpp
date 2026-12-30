#include "../shared/jsruntime/TLinkJSDeferredReadinessCore.h"
#include <cassert>
#include <cstring>
#include <set>
#include <string>
#include <cstdio>
namespace D=TLinkJSSDK::DeferredReadiness;
using TLinkJSSDK::Operation;
int main(){
    struct Expected {Operation op;const char *name;const char *contract;D::Family family;};
    const Expected expected[]={
        {Operation::UISnapshot,"ui.snapshot","ui_owner_sanitized_snapshot_v1",D::Family::UI},
        {Operation::UIFind,"ui.find","ui_owned_snapshot_query_v1",D::Family::UI},
        {Operation::UIAt,"ui.at","ui_owned_geometry_candidate_v1",D::Family::UI},
        {Operation::UITap,"ui.tap","ui_live_effect_admission_v1",D::Family::UI},
        {Operation::WaitElement,"wait.element","ui_element_observation_wait_v1",D::Family::UI},
        {Operation::WaitElementGone,"wait.elementGone","ui_element_absence_wait_v1",D::Family::UI},
        {Operation::StorageRemove,"storage.remove","storage_owned_atomic_removal_v1",D::Family::StorageRemoval},
        {Operation::ClipboardMetadata,"clipboard.metadata","clipboard_owner_metadata_receipt_v1",D::Family::ClipboardMetadata}};
    size_t n=0,count=0;
    const D::Gate *gates=D::gates(n);const auto *registry=TLinkJSSDK::Contracts(count);
    assert(n==sizeof(expected)/sizeof(expected[0])&&n==8&&count==68);
    std::set<Operation> seen;
    for(size_t i=0;i<n;++i){
        const auto &gate=gates[i];assert(gate.operation==expected[i].op&&seen.insert(gate.operation).second);
        assert(std::strcmp(expected[i].contract,gate.contract)==0&&gate.family==expected[i].family&&D::closedGate(gate.operation)==&gate);
        assert(gate.prerequisite&&std::strlen(gate.prerequisite)>0&&gate.proofCount>=5);
        std::set<std::string> proofs;for(size_t p=0;p<gate.proofCount;++p){
            assert(gate.proofs[p]&&std::strlen(gate.proofs[p])>0&&proofs.insert(gate.proofs[p]).second);
        }
        bool found=false;for(size_t j=0;j<count;++j){if(registry[j].operation==gate.operation){
            assert(std::strcmp(registry[j].name,expected[i].name)==0&&std::strcmp(registry[j].capability,expected[i].name)==0);found=true;
        }}assert(found);
    }
    size_t closed=0;for(size_t i=0;i<count;++i){const auto *gate=D::closedGate(registry[i].operation);if(gate){++closed;assert(seen.count(gate->operation)==1);}}
    assert(closed==8&&count-closed==60&&!D::closedGate(static_cast<Operation>(65535)));
    std::puts("SDK v2 deferred readiness PASS: exact eight closed registry IDs, distinct evidence contracts, no production grant or provider dispatch.");
}
