#ifndef TLINK_PROJECT_DIAGNOSTICS_H
#define TLINK_PROJECT_DIAGNOSTICS_H
#include "TLinkUTF8TailWindow.h"
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace TLinkProjectDiagnostics {
constexpr size_t MaxPathBytes=1024,MaxNameBytes=255,MaxComponents=8,MaxEntries=256,MaxDepth=4,MaxPlistBytes=16384;
constexpr uint64_t MaxLogicalBytes=UINT64_C(1073741824);
inline bool utf8(const std::string &s){return TLinkUTF8TailWindow::validUTF8(reinterpret_cast<const uint8_t *>(s.data()),s.size());}
inline bool component(const std::string &s){
    if(s.empty()||s.size()>MaxNameBytes||s.front()=='.'||!utf8(s))return false;
    for(unsigned char c:s)if(c<32||c==127||c=='/'||c=='\\'||c==':')return false;
    return true;
}
inline bool suffix(const std::string &s,const char *end){
    const size_t n=std::strlen(end);if(s.size()<=n)return false;
    for(size_t i=0;i<n;++i){
        unsigned char c=static_cast<unsigned char>(s[s.size()-n+i]);if(c>='A'&&c<='Z')c=static_cast<unsigned char>(c-'A'+'a');
        if(c!=static_cast<unsigned char>(end[i]))return false;
    }
    return true;
}
inline bool relative(const std::string &path,std::vector<std::string> &out){
    if(path.empty()||path.size()>MaxPathBytes||path.back()=='/')return false;
    std::vector<std::string> candidate;
    for(size_t start=0;start<path.size();){
        const size_t end=path.find('/',start);
        const std::string part=path.substr(start,end==std::string::npos?end:end-start);
        if(!component(part)||candidate.size()>=MaxComponents)return false;
        candidate.push_back(part);if(end==std::string::npos)break;
        start=end+1;
    }
    if(candidate.empty())return false;
    out.swap(candidate);return true;
}
struct Selection {std::vector<std::string> parts;};
inline bool validSelection(const Selection &s){
    if(s.parts.empty()||s.parts.size()>MaxComponents||!suffix(s.parts.back(),".tl"))return false;
    size_t bytes=0;
    for(size_t i=0;i<s.parts.size();++i){
        const auto &part=s.parts[i];if(!component(part)||(i+1<s.parts.size()&&suffix(part,".tl")))return false;
        if(part.size()+1>MaxPathBytes-bytes)return false;
        bytes+=part.size()+1;
    }
    return true;
}
// Only the two known spellings of the existing managed scripts root. The
// canonical descriptor opener uses /private/var; no user path is resolved.
inline bool selected(const std::string &path,Selection &out){
    static const char *const roots[]={"/var/mobile/Library/TLinkauto/scripts/","/private/var/mobile/Library/TLinkauto/scripts/"};
    if(path.size()>MaxPathBytes)return false;
    for(const char *root:roots){
        const size_t n=std::strlen(root);
        if(path.compare(0,n,root)!=0)continue;
        Selection candidate;
        if(!relative(path.substr(n),candidate.parts)||!validSelection(candidate))return false;
        out.parts.swap(candidate.parts);return true;
    }
    return false;
}
enum class Error {None,InvalidSelection,RootUnavailable,UnsafeRoot,Changed,Cancelled,Unreadable,Failed};
enum class PlistState {Missing,Parsed,Invalid,Unsupported,Unsafe,TooLarge,Unreadable};
enum class Field {Missing,Invalid,Valid};
enum class EntryKind {Unknown,MainJS,JavaScript,RawRecording,Other};
inline const char *name(Error v){switch(v){case Error::None:return "none";case Error::InvalidSelection:return "invalid_selection";case Error::RootUnavailable:return "root_unavailable";case Error::UnsafeRoot:return "unsafe_root";case Error::Changed:return "changed_during_observation";case Error::Cancelled:return "cancelled_or_timed_out";case Error::Unreadable:return "unreadable";default:return "failed";}}
inline const char *name(PlistState v){switch(v){case PlistState::Parsed:return "parsed";case PlistState::Invalid:return "invalid";case PlistState::Unsupported:return "unsupported_format_or_shape";case PlistState::Unsafe:return "unsafe";case PlistState::TooLarge:return "too_large";case PlistState::Unreadable:return "unreadable";default:return "missing";}}
inline const char *name(Field v){switch(v){case Field::Valid:return "valid";case Field::Invalid:return "invalid";default:return "missing";}}
inline const char *name(EntryKind v){switch(v){case EntryKind::MainJS:return "main_js";case EntryKind::JavaScript:return "javascript";case EntryKind::RawRecording:return "raw_recording";case EntryKind::Other:return "other_relative_entry";default:return "unknown";}}
struct Plist {PlistState state=PlistState::Missing;Field entry=Field::Missing,orientation=Field::Missing;EntryKind entryKind=EntryKind::Unknown;unsigned orientationCode=0;};
struct Counts {
    size_t visited=0,files=0,directories=0,unsafe=0,hidden=0,nested=0,depthSkipped=0,maxDepth=0;
    uint64_t logicalBytes=0;bool entryLimit=false,byteLimit=false;
    bool admit(){if(visited>=MaxEntries){entryLimit=true;return false;}++visited;return true;}
    void file(uint64_t bytes){++files;if(bytes>MaxLogicalBytes-logicalBytes){logicalBytes=MaxLogicalBytes;byteLimit=true;}else logicalBytes+=bytes;}
    bool partial()const{return unsafe||hidden||nested||depthSkipped||entryLimit||byteLimit;}
};
struct Result {Error error=Error::None;Counts counts;Plist plist;};
inline std::atomic<unsigned> &active(){static std::atomic<unsigned> v{0};return v;}
class Admission {
    std::atomic_bool held_{false};
public:
    Admission(){unsigned n=active().load();while(n<2)if(active().compare_exchange_weak(n,n+1)){held_.store(true);break;}}
    ~Admission(){release();}
    void release(){if(held_.exchange(false))active().fetch_sub(1);}
    explicit operator bool()const{return held_.load();}
    Admission(const Admission &)=delete;Admission &operator=(const Admission &)=delete;
};
// Small XML-only parser for the known ptios-owned info.plist shape. No
// Foundation/XML parser, DTD resolution, entity expansion or binary nesting.
// All strings remain local and are reduced to fixed typed fields.
class XML {
    const std::string &text_;size_t at_=0;
public:
    explicit XML(const std::string &s):text_(s){}
    bool starts(const char *s)const{return text_.compare(at_,std::strlen(s),s)==0;}
    bool take(const char *s){if(!starts(s))return false;at_+=std::strlen(s);return true;}
    void spaces(){while(at_<text_.size()&&(text_[at_]==' '||text_[at_]=='\t'||text_[at_]=='\r'||text_[at_]=='\n'))++at_;}
    bool end()const{return at_==text_.size();}
    bool text(const char *closing,size_t limit,std::string &out){
        out.clear();while(at_<text_.size()&&!starts(closing)){
            const unsigned char c=static_cast<unsigned char>(text_[at_]);
            if(c=='<'||starts("]]>") )return false;
            if(c=='&'){
                char decoded=0;
                if(take("&amp;"))decoded='&';else if(take("&lt;"))decoded='<';else if(take("&gt;"))decoded='>';
                else if(take("&quot;"))decoded='"';else if(take("&apos;"))decoded='\'';
                else return false;
                if(out.size()>=limit)return false;
                out.push_back(decoded);
            }else{
                if(out.size()>=limit)return false;
                out.push_back(text_[at_++]);
            }
        }
        return take(closing)&&utf8(out);
    }
};
inline Plist state(PlistState v){Plist out;out.state=v;return out;}
inline Plist parsePlist(const std::string &bytes){
    if(bytes.empty())return state(PlistState::Invalid);
    if(bytes.size()>MaxPlistBytes)return state(PlistState::TooLarge);
    if(bytes.compare(0,8,"bplist00")==0)return state(PlistState::Unsupported);
    if(!utf8(bytes)||bytes.find("\xef\xbf\xbe")!=std::string::npos||bytes.find("\xef\xbf\xbf")!=std::string::npos)return state(PlistState::Invalid);
    for(unsigned char c:bytes)if(c<32&&c!='\t'&&c!='\r'&&c!='\n')return state(PlistState::Invalid);
    XML x(bytes);x.take("\xef\xbb\xbf");x.spaces();
    if(x.starts("<?xml")&&!x.take("<?xml version=\"1.0\" encoding=\"UTF-8\"?>"))return state(PlistState::Unsupported);
    x.spaces();
    if(x.starts("<!DOCTYPE")&&!x.take("<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"))
        return state(PlistState::Unsupported);
    x.spaces();
    if(!x.take("<plist version=\"1.0\">"))return state(PlistState::Unsupported);
    x.spaces();
    if(!x.take("<dict>"))return state(PlistState::Unsupported);
    Plist result;result.state=PlistState::Parsed;std::vector<std::string> keys;
    for(;;){
        x.spaces();if(x.take("</dict>"))break;
        std::string key,value;if(keys.size()>=32||!x.take("<key>")||!x.text("</key>",64,key)||key.empty())return state(PlistState::Invalid);
        for(const auto &old:keys)if(old==key)return state(PlistState::Invalid);
        keys.push_back(key);x.spaces();
        if(x.end())return state(PlistState::Invalid);
        enum class Type{String,Integer,Boolean};Type type=Type::String;
        if(x.take("<string>")){if(!x.text("</string>",1024,value))return state(PlistState::Invalid);}
        else if(x.take("<string/>")||x.take("<string />")){}
        else if(x.take("<integer>")){type=Type::Integer;if(!x.text("</integer>",32,value))return state(PlistState::Invalid);}
        else if(x.take("<true/>")||x.take("<false/>")||x.take("<true />")||x.take("<false />")){type=Type::Boolean;}
        else return state(PlistState::Unsupported);
        if(type==Type::Integer){
            size_t first=!value.empty()&&value[0]=='-'?1:0;
            if(first==value.size())return state(PlistState::Invalid);
            for(size_t i=first;i<value.size();++i)if(value[i]<'0'||value[i]>'9')return state(PlistState::Invalid);
        }
        if(key=="Entry"){
            result.entry=Field::Invalid;std::vector<std::string> parts;
            if(type==Type::String&&value.size()<=MaxNameBytes&&relative(value,parts)){
                result.entry=Field::Valid;
                if(value=="main.js")result.entryKind=EntryKind::MainJS;
                else if(suffix(parts.back(),".js"))result.entryKind=EntryKind::JavaScript;
                else if(suffix(parts.back(),".raw"))result.entryKind=EntryKind::RawRecording;
                else result.entryKind=EntryKind::Other;
            }
        }else if(key=="Orientation"){
            result.orientation=Field::Invalid;
            if((type==Type::String||type==Type::Integer)&&value.size()==1&&value[0]>='1'&&value[0]<='4'){
                result.orientation=Field::Valid;result.orientationCode=unsigned(value[0]-'0');
            }
        }
        // FrontApp and every other key/value are never copied to the result.
    }
    x.spaces();if(!x.take("</plist>"))return state(PlistState::Invalid);
    x.spaces();if(!x.end())return state(PlistState::Invalid);
    return result;
}
}
#endif
