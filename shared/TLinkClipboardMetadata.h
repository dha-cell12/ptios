#ifndef TLINK_CLIPBOARD_METADATA_H
#define TLINK_CLIPBOARD_METADATA_H
#include <atomic>
#include <cstdint>
#include <cstddef>
#include <string>

// C1a candidate: metadata categories only. No clipboard content/type identifier
// is retained in a snapshot or promoted to independent write verification.
namespace TLinkClipboardMetadata {
constexpr size_t MaxTypes=64,MaxTypeLength=128;
constexpr int64_t MaxItems=1024;
enum class Access {Unsupported,Unavailable,Denied,Allowed};
enum class State {Unsupported,Unavailable,Denied,Unknown,Inconsistent,Available};
inline const char *name(State s){switch(s){case State::Unsupported:return "unsupported";case State::Unavailable:return "unavailable";
    case State::Denied:return "denied";case State::Inconsistent:return "inconsistent";case State::Available:return "available";default:return "unknown";}}
inline State state(Access access){switch(access){case Access::Allowed:return State::Available;case Access::Denied:return State::Denied;
    case Access::Unavailable:return State::Unavailable;default:return State::Unsupported;}}
enum Kind:uint32_t {Text=1,Image=2,URL=4,RichText=8,FileURL=16,PDF=32,Data=64,Other=128};
constexpr uint32_t AllKinds=Text|Image|URL|RichText|FileURL|PDF|Data|Other;
struct Type {const char *identifier;Kind kind;};
struct Label {uint32_t bit;const char *name;};
inline const Label *labels(size_t &count){static const Label entries[]={{Text,"text"},{Image,"image"},{URL,"url"},{RichText,"rich_text"},
    {FileURL,"file_url"},{PDF,"pdf"},{Data,"data"},{Other,"other"}};count=sizeof(entries)/sizeof(entries[0]);return entries;}
inline const Type *types(size_t &count){
    static const Type entries[]={{"public.text",Text},{"public.plain-text",Text},{"public.utf8-plain-text",Text},{"public.utf16-plain-text",Text},
        {"public.image",Image},{"public.png",Image},{"public.jpeg",Image},{"com.compuserve.gif",Image},{"public.tiff",Image},{"com.apple.uikit.image",Image},
        {"public.url",URL},{"public.file-url",FileURL},{"public.html",RichText},{"public.rtf",RichText},{"com.adobe.pdf",PDF},{"public.data",Data}};
    count=sizeof(entries)/sizeof(entries[0]);return entries;
}
inline Kind classify(const std::string &type){if(type.empty()||type.size()>MaxTypeLength)return Other;
    size_t count=0;const auto entries=types(count);for(size_t i=0;i<count;++i)if(type==entries[i].identifier)return entries[i].kind;return Other;}
struct Raw {
    State availability=State::Unknown;
    bool observed=false,generationKnown=false,typesKnown=false;
    int64_t generationBefore=-1,generationAfter=-1,itemsBefore=-1,itemsAfter=-1;
    size_t typeCount=0;uint32_t kinds=0;
};
struct Snapshot {
    State availability=State::Unknown;
    bool observed=false,metadataKnown=false,kindsKnown=false;
    uint64_t generation=0,items=0;uint32_t kinds=0;
};
inline Snapshot normalize(const Raw &raw){
    Snapshot result;result.availability=raw.availability;result.observed=raw.observed;
    if(raw.availability!=State::Available)return result;
    if(!raw.observed||!raw.generationKnown){result.availability=State::Unknown;return result;}
    size_t categories=0;for(uint32_t bits=raw.kinds;bits;bits>>=1)categories+=bits&1;
    if(raw.generationBefore<0||raw.generationAfter<0||raw.itemsBefore<0||raw.itemsAfter<0||raw.itemsBefore>MaxItems||raw.itemsAfter>MaxItems||
        !raw.typesKnown||raw.typeCount>MaxTypes||(raw.kinds&~AllKinds)||categories>raw.typeCount||(raw.typeCount==0&&raw.kinds)||(raw.typeCount>0&&!raw.kinds)){
        result.availability=State::Unavailable;return result;
    }
    if(raw.generationBefore!=raw.generationAfter||raw.itemsBefore!=raw.itemsAfter||(raw.itemsAfter==0&&raw.typeCount!=0)){
        result.availability=State::Inconsistent;return result;
    }
    result.metadataKnown=true;result.kindsKnown=raw.typeCount!=0||raw.itemsAfter==0;
    result.generation=uint64_t(raw.generationAfter);result.items=uint64_t(raw.itemsAfter);result.kinds=raw.kinds;return result;
}
struct ReaderDomain {};struct BindingDomain {};
template<class Domain>inline std::atomic<unsigned> &domainPending(){static std::atomic<unsigned> value{0};return value;}
inline std::atomic<unsigned> &pending(){return domainPending<ReaderDomain>();}
inline std::atomic<unsigned> &bindingPending(){return domainPending<BindingDomain>();}
template<class Domain>class GateAdmission {
    bool held_=false;
public:
    GateAdmission(){unsigned n=domainPending<Domain>().load();while(n<2)if(domainPending<Domain>().compare_exchange_weak(n,n+1)){held_=true;break;}}
    ~GateAdmission(){if(held_)domainPending<Domain>().fetch_sub(1);}
    explicit operator bool()const{return held_;}
    GateAdmission(const GateAdmission &)=delete;GateAdmission &operator=(const GateAdmission &)=delete;
};
using Admission=GateAdmission<ReaderDomain>;
using BindingAdmission=GateAdmission<BindingDomain>;
}
#endif
