#pragma once
#include "../TLinkAppQueries.h"

namespace TLinkJSSDK { namespace App {
struct InfoField {bool known=false;std::string value;};
struct Info {std::string bundleId;InfoField name,shortVersion,bundleVersion;};
inline bool equal(const InfoField &a,const InfoField &b){return a.known==b.known&&a.value==b.value;}
inline bool equal(const Info &a,const Info &b){return a.bundleId==b.bundleId&&equal(a.name,b.name)&&
    equal(a.shortVersion,b.shortVersion)&&equal(a.bundleVersion,b.bundleVersion);}
inline bool infoText(const std::string &text,size_t limit){
    if(text.size()>limit)return false;
    for(size_t i=0;i<text.size();){
        const auto first=static_cast<unsigned char>(text[i++]);if(!first)return false;
        if(first<0x80)continue;
        unsigned remaining=0;uint32_t point=0,minimum=0;
        if(first>=0xc2&&first<=0xdf){remaining=1;point=first&0x1f;minimum=0x80;}
        else if(first>=0xe0&&first<=0xef){remaining=2;point=first&0x0f;minimum=0x800;}
        else if(first>=0xf0&&first<=0xf4){remaining=3;point=first&7;minimum=0x10000;}
        else return false;
        if(remaining>text.size()-i)return false;
        while(remaining--){const auto byte=static_cast<unsigned char>(text[i++]);if((byte&0xc0)!=0x80)return false;point=(point<<6)|(byte&0x3f);}
        if(point<minimum||point>0x10ffff||(point>=0xd800&&point<=0xdfff))return false;
    }return true;
}
inline bool valid(const InfoField &field,size_t limit){return field.known?infoText(field.value,limit):field.value.empty();}
inline bool valid(const Info &info){return TLinkAppQueries::bundle(info.bundleId)&&valid(info.name,1024)&&
    valid(info.shortVersion,256)&&valid(info.bundleVersion,256);}
}}
