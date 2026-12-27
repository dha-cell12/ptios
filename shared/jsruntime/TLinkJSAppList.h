#pragma once
#include "../TLinkAppQueriesBackend.h"
#include <functional>

namespace TLinkJSSDK { namespace App {
struct Catalog {
    std::vector<std::string> bundles;
    size_t rejected=0,ambiguous=0;
    bool truncated=false;
};
inline bool valid(const Catalog &value,size_t limit){
    if(limit<1||limit>TLinkAppQueries::MaxItems||value.bundles.size()>limit||
        value.rejected>TLinkAppQueries::MaxCandidates||value.ambiguous>TLinkAppQueries::MaxCandidates||
        value.rejected>TLinkAppQueries::MaxCandidates-value.ambiguous||
        (value.truncated&&value.bundles.size()!=limit))return false;
    std::string prior;
    for(const auto &bid:value.bundles){if(!TLinkAppQueries::bundle(bid)||(!prior.empty()&&bid<=prior))return false;prior=bid;}
    return true;
}
enum class CatalogOutcome {Reported,Invalid,Unsupported,Unavailable,Changed,Stopped};
// Registry rows are observations, not a complete installed-app inventory. A
// selected row is rechecked through its registered identity before publication.
template<class Backend>CatalogOutcome observeCatalog(Backend &backend,size_t limit,Catalog &out,const std::function<bool()> &stop){
    namespace Q=TLinkAppQueries;namespace B=TLinkAppQueriesBackend;
    out={};if(limit<1||limit>Q::MaxItems)return CatalogOutcome::Invalid;
    if(!stop||stop())return CatalogOutcome::Stopped;
    const auto reject=[&](CatalogOutcome code){return stop()?CatalogOutcome::Stopped:code;};
    std::vector<B::Registration> raw;const auto support=backend.registry(raw,stop);
    if(stop())return CatalogOutcome::Stopped;
    if(support==Q::Support::Unsupported)return CatalogOutcome::Unsupported;
    if(support!=Q::Support::Reported||raw.size()>Q::MaxCandidates)return CatalogOutcome::Unavailable;
    Catalog result;std::vector<const B::Registration *> rows;
    for(const auto &row:raw){if(stop())return CatalogOutcome::Stopped;if(row.valid())rows.push_back(&row);else ++result.rejected;}
    std::sort(rows.begin(),rows.end(),[](const B::Registration *a,const B::Registration *b){return a->bundleId<b->bundleId;});
    for(size_t i=0;i<rows.size();){
        if(stop())return CatalogOutcome::Stopped;
        const auto &row=*rows[i];size_t end=i+1;bool conflict=false;
        while(end<rows.size()&&rows[end]->bundleId==row.bundleId){if(!B::sameRegistration(row,*rows[end]))conflict=true;++end;}
        for(const auto *other:rows)if(other->bundleId!=row.bundleId&&other->directory==row.directory){conflict=true;break;}
        if(conflict)result.ambiguous+=end-i;
        else if(result.bundles.size()==limit)result.truncated=true;
        else {
            B::Registration fresh;
            // Registry discovery reports support; an individual identity recheck
            // is a boolean read (the same Darwin backend used by running apps).
            if(!backend.registration(row.bundleId,fresh,stop)||!B::sameRegistration(row,fresh))return reject(CatalogOutcome::Changed);
            if(stop())return CatalogOutcome::Stopped;
            result.bundles.push_back(row.bundleId);
        }
        i=end;
    }
    if(stop())return CatalogOutcome::Stopped;
    out=std::move(result);return CatalogOutcome::Reported;
}
}}
