#pragma once
#include <algorithm>
#include <cstddef>
#include <utility>
#include <cstdint>
#include <string>
#include <vector>

namespace TLinkJSSDK { namespace Storage { namespace Listing {
constexpr size_t MaxEntries=512,MaxLimit=128,MaxNameBytes=255,MaxReplyBytes=128*1024;
enum class Kind {Invalid,File,Directory};
struct Stamp {
    uint64_t device=0,inode=0,size=0,links=0,mode=0;
    int64_t mtimeSec=0,mtimeNs=0,ctimeSec=0,ctimeNs=0;
    Kind kind=Kind::Invalid;
    bool nonnegativeSize=false;
    bool valid()const{
        return inode!=0&&nonnegativeSize&&mtimeNs>=0&&mtimeNs<1000000000&&ctimeNs>=0&&ctimeNs<1000000000&&
            ((kind==Kind::File&&links==1)||(kind==Kind::Directory&&links>0));
    }
};
inline bool same(const Stamp &a,const Stamp &b){
    return a.valid()&&b.valid()&&a.device==b.device&&a.inode==b.inode&&a.size==b.size&&a.links==b.links&&a.mode==b.mode&&
        a.mtimeSec==b.mtimeSec&&a.mtimeNs==b.mtimeNs&&a.ctimeSec==b.ctimeSec&&a.ctimeNs==b.ctimeNs&&a.kind==b.kind;
}
inline bool reserved(const std::string &name){
    constexpr char prefix[]=".ptios-sdk-stage-";
    if(name.size()<sizeof(prefix)-1)return false;
    for(size_t i=0;i<sizeof(prefix)-1;++i){
        char c=name[i];if(c>='A'&&c<='Z')c=char(c-'A'+'a');
        if(c!=prefix[i])return false;
    }
    return true;
}
// Exact UTF-8 scalar encoding. Foundation then independently checks the
// existing full relative-path policy and round-trips the actual bytes.
inline bool validName(const std::string &name){
    if(name.empty()||name.size()>MaxNameBytes||name=="."||name==".."||reserved(name))return false;
    for(size_t i=0;i<name.size();){
        const auto first=static_cast<uint8_t>(name[i++]);
        uint32_t cp=0,min=0;unsigned count=0;
        if(first<0x80)cp=first;
        else if(first>=0xc2&&first<=0xdf){cp=first&31;count=1;min=0x80;}
        else if(first>=0xe0&&first<=0xef){cp=first&15;count=2;min=0x800;}
        else if(first>=0xf0&&first<=0xf4){cp=first&7;count=3;min=0x10000;}
        else return false;
        if(count>name.size()-i)return false;
        while(count--){
            const auto next=static_cast<uint8_t>(name[i++]);if((next&0xc0)!=0x80)return false;
            cp=(cp<<6)|(next&63);
        }
        if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)||cp<0x20||(cp>=0x7f&&cp<=0x9f)||
            cp=='/'||cp=='\\'||cp==':')return false;
    }
    return true;
}
struct Entry {std::string name;Stamp stamp;};
inline bool byteLess(const std::string &a,const std::string &b){
    return std::lexicographical_compare(a.begin(),a.end(),b.begin(),b.end(),
        [](char x,char y){return static_cast<uint8_t>(x)<static_cast<uint8_t>(y);});
}
enum class Add {Accepted,Invalid,Limit,Duplicate};
class Entries {
    std::vector<Entry> rows_;
public:
    Add add(Entry value){
        if(rows_.size()>=MaxEntries)return Add::Limit;
        if(!validName(value.name)||!value.stamp.valid())return Add::Invalid;
        rows_.push_back(std::move(value));return Add::Accepted;
    }
    Add sort(){
        std::sort(rows_.begin(),rows_.end(),[](const Entry &a,const Entry &b){return byteLess(a.name,b.name);});
        for(size_t i=1;i<rows_.size();++i)if(rows_[i-1].name==rows_[i].name)return Add::Duplicate;
        return Add::Accepted;
    }
    const std::vector<Entry> &rows()const{return rows_;}
    size_t total()const{return rows_.size();}
    size_t returned(size_t limit)const{return limit>=1&&limit<=MaxLimit?std::min(rows_.size(),limit):0;}
    bool truncated(size_t limit)const{return returned(limit)<total();}
};
}}}
