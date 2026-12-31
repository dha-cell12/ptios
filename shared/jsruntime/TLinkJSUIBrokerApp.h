#pragma once
#include "TLinkJSUIBrokerCore.h"
#include "TLinkJSOwnAppReadSession.h"

namespace TLinkJSSDK { namespace UIBroker {
// App-side adapter of an already-approved scoped public-control registry.
// It uses the same Session quota, classify-before-read and final rejoin as
// own-app SDK consumers. This adapter cannot discover or activate other apps.
inline Reply respond(OwnAppRead::Session &session,const Request &request,const U::Context &context,
    const std::vector<OwnAppRead::DeclaredFields> &declared,const S::MatchText &compare){
    if(!session.matchesScope(context))return error(request,U::Code::OwnerMismatch);
    const auto geometry=context.geometry;
    if(!validRequest(request,geometry))return error(request,U::Code::InvalidArgument);
    Reply result=error(request,U::Code::OK);
    U::Code code=U::Code::BackendUnavailable;
    if(selectorOp(request.op)){
        code=session.select(request.selector,declared,compare,[&](const S::Result &found,const U::Context &,
            const U::EndpointPtr &,const U::Stop &,const U::Clock &){
            result.complete=found.countComplete;
            result.state=found.state==S::State::Present?State::Present:
                found.state==S::State::AbsentInCompleteScope?State::Absent:State::Unknown;
            if(request.op==Op::Find&&found.selectedRow!=U::MaxRows){
                if(found.selectedRow>=found.snapshot->rows().size())return U::Code::Unverified;
                result.rows.push_back(found.snapshot->rows()[found.selectedRow]);
            }
            return U::Code::OK;
        });
    }else{
        const auto query=request.op==Op::Snapshot?OwnAppRead::Query::Snapshot:OwnAppRead::Query::At;
        code=session.read(query,U::Role::Invalid,request.point,[&](const OwnAppRead::Result &read){
            result.complete=read.snapshot->complete();
            if(request.op==Op::Snapshot){result.state=State::Snapshot;result.rows=read.snapshot->rows();}
            else{
                result.state=read.match==U::MatchState::Candidate?State::Present:
                    read.match==U::MatchState::Ambiguous?State::Ambiguous:
                    read.match==U::MatchState::NoCandidate?State::Absent:State::Unknown;
                for(size_t n:read.indexes){
                    if(n>=read.snapshot->rows().size())return U::Code::Unverified;
                    result.rows.push_back(read.snapshot->rows()[n]);
                }
            }
            return U::Code::OK;
        });
    }
    if(code!=U::Code::OK)return error(request,code);
    return validReply(result,request,geometry)?result:error(request,U::Code::Unverified);
}
}}
