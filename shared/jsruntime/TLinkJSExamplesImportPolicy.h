#pragma once
#include "TLinkJSExamplesInventory.h"
#include <cstring>
#include <string>

namespace TLinkJSSDK { namespace ExamplesImport {
enum class Code {OK,InvalidArgument,Unsupported,Busy,PermissionDenied,SourceUnavailable,
    SourceInvalid,DestinationUnavailable,DestinationExists,ContextChanged,Timeout,IOError,OutcomeUncertain};
struct Result {Code code=Code::IOError;bool cleanupPending=false;};
constexpr char DestinationName[]="SDK v2 Examples";
inline const char *name(Code code){
    switch(code){
    case Code::OK:return "ok";case Code::InvalidArgument:return "invalid_argument";
    case Code::Unsupported:return "unsupported";case Code::Busy:return "busy";
    case Code::PermissionDenied:return "permission_denied";case Code::SourceUnavailable:return "source_unavailable";
    case Code::SourceInvalid:return "source_invalid";case Code::DestinationUnavailable:return "destination_unavailable";
    case Code::DestinationExists:return "destination_exists";case Code::ContextChanged:return "context_changed";
    case Code::Timeout:return "timeout";case Code::IOError:return "io_error";
    case Code::OutcomeUncertain:return "outcome_uncertain";
    }return "io_error";
}
inline bool safeChar(char c){
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.';
}
inline bool validRelative(const char *path){
    if(!path)return false;
    if(std::strcmp(path,"README.md")==0)return true;
    size_t count=0,component=0,depth=0;
    for(const char *p=path;;++p){
        const char c=*p;
        if(c=='/'||c=='\0'){
            if(component==0||component>64||p[-static_cast<std::ptrdiff_t>(component)]=='.')return false;
            if(depth==0&&(component<=3||p[-3]!='.'||p[-2]!='t'||p[-1]!='l'||c=='\0'))return false;
            ++depth;component=0;
            if(c=='\0')return depth>=2&&depth<=3;
            if(depth>=3)return false;
        }else{
            if(!safeChar(c)||++component>64)return false;
        }
        if(++count>192)return false;
    }
}
inline bool validDigest(const char *value){
    if(!value)return false;
    for(size_t i=0;i<64;++i){
        const char c=value[i];
        if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    }
    return value[64]=='\0';
}
inline bool validateRows(const Row *table,size_t count,size_t expectedBundles){
    if(!table||count==0||count>256||expectedBundles==0||expectedBundles>128)return false;
    size_t total=0,bundles=0;bool readme=false,manifest=false,main=false;
    const char *previous=nullptr,*bundle=nullptr;size_t bundleLength=0;
    for(size_t i=0;i<count;++i){
        const Row &row=table[i];
        if(!validRelative(row.path)||row.bytes==0||row.bytes>MaxFileBytes||
            total>MaxSuiteBytes-row.bytes||!validDigest(row.sha256)||(previous&&std::strcmp(previous,row.path)>=0))return false;
        previous=row.path;total+=row.bytes;
        if(std::strcmp(row.path,"README.md")==0){
            if(readme)return false;
            readme=true;continue;
        }
        const char *slash=std::strchr(row.path,'/');
        const size_t prefix=static_cast<size_t>(slash-row.path);
        if(!bundle||prefix!=bundleLength||std::strncmp(bundle,row.path,prefix)!=0){
            if(bundle&&(!manifest||!main))return false;
            bundle=row.path;bundleLength=prefix;manifest=false;main=false;++bundles;
        }
        if(std::strcmp(slash+1,"manifest.json")==0)manifest=true;
        if(std::strcmp(slash+1,"main.js")==0)main=true;
    }
    return readme&&bundle&&manifest&&main&&bundles==expectedBundles;
}
// Bundle metadata only. The explicit stock /var alias is the only rewrite;
// the subsequent POSIX descriptor walk does not follow links.
inline bool trollSource(const std::string &bundle,std::string &source){
    const std::string canonical="/private/var/containers/Bundle/Application/";
    const std::string alias="/var/containers/Bundle/Application/";
    const std::string suffix="/StreamControl.app";
    const bool privatePath=bundle.compare(0,canonical.size(),canonical)==0;
    const bool varPath=bundle.compare(0,alias.size(),alias)==0;
    if(!privatePath&&!varPath)return false;
    const size_t prefix=privatePath?canonical.size():alias.size();
    if(bundle.size()!=prefix+36+suffix.size()||bundle.compare(prefix+36,suffix.size(),suffix)!=0)return false;
    for(size_t i=0;i<36;++i){
        const char c=bundle[prefix+i];
        if(i==8||i==13||i==18||i==23){if(c!='-')return false;}
        else if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return false;
    }
    source=canonical+bundle.substr(prefix)+"/Examples-JavaScript-v2";return true;
}
inline bool validInventory(){
    size_t n=0;const auto *table=rows(n);
    return n==FileCount&&validateRows(table,n,BundleCount);
}
}}
