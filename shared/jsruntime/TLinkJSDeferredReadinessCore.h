#pragma once
#include "TLinkJSContract.h"
#include <cstddef>

// Typed admission prerequisites for the eight deliberately unavailable SDK v2
// operations. A readiness contract describes necessary evidence, not a grant
// or a provider. No entry can be opened by a script, a missing adapter, or a
// synthetic fixture. Future production wiring must explicitly change this gate
// only after an independently established implementation and qualification.
namespace TLinkJSSDK { namespace DeferredReadiness {
enum class Family {UI,StorageRemoval,ClipboardMetadata};
struct Gate {
    Operation operation;
    const char *contract;
    const char *prerequisite;
    const char *const *proofs;
    size_t proofCount;
    Family family;
};
inline const Gate *gates(size_t &count){
    static const char *const snapshot[]={"explicit_target","exact_run_owner","foreground_scene_and_process_generation",
        "read_only_authority_and_privacy_epochs","secure_class_before_attributes","bounded_sanitized_geometry"};
    static const char *const query[]={"trusted_sanitized_snapshot","exact_run_owner","current_provider_and_geometry_generation","current_authority_and_privacy_epochs",
        "bounded_role_selector","no_unverified_hit"};
    static const char *const point[]={"trusted_sanitized_snapshot","exact_run_owner","current_provider_and_geometry_generation","current_authority_and_privacy_epochs",
        "explicit_ui_point_space","ambiguous_geometry_is_not_hit"};
    static const char *const tap[]={"exact_run_owner","independent_live_element_hit","foreground_scene_and_process_generation",
        "current_geometry_and_input_binding","independent_input_space_mapping","current_authority_and_privacy_epochs","live_automation_authority","one_attempt_no_fallback"};
    static const char *const waitPositive[]={"trusted_sanitized_snapshot","exact_run_owner","live_foreground_generation","current_authority_and_privacy_epochs",
        "bounded_absolute_deadline","affirmative_match_only","provider_failure_is_not_miss"};
    static const char *const waitGone[]={"trusted_sanitized_snapshot","exact_run_owner","live_foreground_generation","current_authority_and_privacy_epochs",
        "bounded_absolute_deadline","complete_selector_coverage","partial_or_unknown_is_not_absence"};
    static const char *const removal[]={"exact_owned_create_receipt","pinned_parent_and_object_identity","live_run_write_authority",
        "atomic_expected_object_delete","no_path_unlink_fallback","uncertain_effect_never_retried"};
    static const char *const clipboard[]={"exact_run_owner","trusted_app_owned_named_context","foreground_scene_and_permission_epoch",
        "explicit_metadata_authority","no_system_board_acquisition","aggregate_metadata_only"};
#define TLINK_READINESS_GATE(symbol,contract,prerequisite,proofs,family) \
    {Operation::symbol,contract,prerequisite,proofs,sizeof(proofs)/sizeof(proofs[0]),Family::family}
    static const Gate entries[]={
        TLINK_READINESS_GATE(UISnapshot,"ui_owner_sanitized_snapshot_v1","trusted_sanitized_foreground_provider",snapshot,UI),
        TLINK_READINESS_GATE(UIFind,"ui_owned_snapshot_query_v1","trusted_current_immutable_snapshot",query,UI),
        TLINK_READINESS_GATE(UIAt,"ui_owned_geometry_candidate_v1","trusted_current_immutable_snapshot",point,UI),
        TLINK_READINESS_GATE(UITap,"ui_live_effect_admission_v1","independent_live_hit_and_input_binding",tap,UI),
        TLINK_READINESS_GATE(WaitElement,"ui_element_observation_wait_v1","trusted_foreground_selector_observation",waitPositive,UI),
        TLINK_READINESS_GATE(WaitElementGone,"ui_element_absence_wait_v1","trusted_complete_selector_scope",waitGone,UI),
        TLINK_READINESS_GATE(StorageRemove,"storage_owned_atomic_removal_v1","atomic_expected_object_delete_provider",removal,StorageRemoval),
        TLINK_READINESS_GATE(ClipboardMetadata,"clipboard_owner_metadata_receipt_v1","trusted_app_owned_foreground_metadata_provider",clipboard,ClipboardMetadata)
    };
#undef TLINK_READINESS_GATE
    count=sizeof(entries)/sizeof(entries[0]);return entries;
}
inline const Gate *closedGate(Operation operation){
    size_t count=0;const Gate *all=gates(count);
    for(size_t i=0;i<count;++i){if(all[i].operation==operation)return all+i;}
    return nullptr;
}
}}
