"""Generate only a renamed native TestHost candidate; never edit production."""
import hashlib

GATE = "static bool TLinkBrightnessMutationQualified(){return false;}"


def generate(source):
    source = source.replace("\r\n", "\n")
    if source.count(GATE) != 1:
        raise ValueError("Production gate changed: candidate generation requires review")
    generated = source.replace(GATE, "static bool TLinkBrightnessMutationQualified(){return THSettingsCandidateExecutionAllowed();}")
    for before, after in (
        ("TLinkBrightnessMutationBackend", "THCandidateBrightnessBackend"),
        ("TLinkMutationProviderFault", "THCandidateMutationProviderFault"),
        ("TLinkMutationScreen", "THCandidateMutationScreen"),
        ("TLinkSettingMutationCapabilities", "THSettingsCandidateCapabilities"),
        ("TLinkRunSettingMutation", "THSettingsCandidateRun"),
    ):
        generated = generated.replace(before, after)
    generated = '#include "THSettingsCandidateBridge.h"\n' + generated
    return generated, {
        "candidate_native_source_sha256": hashlib.sha256(source.encode()).hexdigest(),
        "candidate_generated_source_sha256": hashlib.sha256(generated.encode()).hexdigest(),
    }
