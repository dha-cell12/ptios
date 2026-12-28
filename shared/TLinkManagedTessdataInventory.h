#pragma once
#include <cstddef>

namespace TLinkManagedTessdata {
constexpr char ModelRelease[]="4.1.0";
constexpr char ModelCommit[]="65727574dfcd264acbb0c3e07860e4e9e9b22185";
struct Model {const char *language;const char *filename;size_t bytes;const char *sha256;};
constexpr Model Models[]={
    {"eng","eng.traineddata",4113088,"7d4322bd2a7749724879683fc3912cb542f19906c83bcc1a52132556427170b2"},
    {"vie","vie.traineddata",531275,"79df64caf7bcfb2a27df5042ecb6121e196eada34da774956995747636d5bfa1"}
};
constexpr size_t ModelCount=sizeof(Models)/sizeof(Models[0]);
enum class Status {Ready,Missing,Corrupt,UnsupportedLanguage,Stopped,Unavailable};
inline const char *name(Status status){
    switch(status){
        case Status::Ready:return "ok";
        case Status::Missing:return "ocr_model_missing";
        case Status::Corrupt:return "ocr_model_corrupt";
        case Status::UnsupportedLanguage:return "ocr_language_unsupported";
        case Status::Stopped:return "ocr_cancelled_or_timed_out";
        case Status::Unavailable:return "backend_unavailable";
    }
    return "backend_unavailable";
}
}
