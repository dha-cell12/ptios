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
    namespace P=TLinkAppQueryProfile;
    std::vector<B::Registration> raw;Q::Support support;
    {P::Span span(P::Stage::Registry);support=backend.registry(raw,stop);}
    P::add(P::Counter::RegistryRows,raw.size());
    if(stop())return CatalogOutcome::Stopped;
    if(support==Q::Support::Unsupported)return CatalogOutcome::Unsupported;
    if(support!=Q::Support::Reported||raw.size()>Q::MaxCandidates)return CatalogOutcome::Unavailable;
    P::Span indexProfile(P::Stage::Index);
    Catalog result;std::vector<const B::Registration *> rows;rows.reserve(raw.size());
    Q::CrossOwnerIndex<const std::string *,Q::StringPointerLess> directoryOwners;
    for(const auto &row:raw){
        if(stop())return CatalogOutcome::Stopped;
        if(row.valid()){rows.push_back(&row);directoryOwners.add(&row.directory,row.bundleId);}
        else ++result.rejected;
    }
    P::add(P::Counter::CatalogRows,rows.size());
    P::add(P::Counter::RejectedRows,result.rejected);
    std::sort(rows.begin(),rows.end(),[](const B::Registration *a,const B::Registration *b){return a->bundleId<b->bundleId;});
    for(size_t i=0;i<rows.size();){
        if(stop())return CatalogOutcome::Stopped;
        const auto &row=*rows[i];size_t end=i+1;bool conflict=false;
        while(end<rows.size()&&rows[end]->bundleId==row.bundleId){if(!B::sameRegistration(row,*rows[end]))conflict=true;++end;}
        if(directoryOwners.conflict(&row.directory))conflict=true;
        if(conflict)result.ambiguous+=end-i;
        else if(result.bundles.size()==limit)result.truncated=true;
        else {
            B::Registration fresh;
            // Registry discovery reports support; an individual identity recheck
            // is a boolean read (the same Darwin backend used by running apps).
            bool freshRead;
            {P::Span span(P::Stage::RegistrationRecheck);P::add(P::Counter::RegistrationRechecks);freshRead=backend.registration(row.bundleId,fresh,stop);}
            if(!freshRead||!B::sameRegistration(row,fresh))return reject(CatalogOutcome::Changed);
            if(stop())return CatalogOutcome::Stopped;
            result.bundles.push_back(row.bundleId);
        }
        i=end;
    }
    if(stop())return CatalogOutcome::Stopped;
    out=std::move(result);return CatalogOutcome::Reported;
}
}}
