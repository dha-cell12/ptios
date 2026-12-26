#pragma once
#include "TLinkJSAppCore.h"
#include "TLinkJSAppInfoDarwin.h"
#include "TLinkJSAppStateDarwin.h"
#include "TLinkJSAppListDarwin.h"
#include "../TLinkAppQueriesDarwin.h"

namespace TLinkJSSDK { namespace App {
// Register only callbacks at load time. Discovery runs inside the admitted
// query's caller/permission/deadline scope, using the existing A2 provider.
inline void registerDarwinEndpoint(Platform platform,Stop authorize,Stop authorizeInfo={},Stop authorizeState={},Stop authorizeList={}){
    Endpoint endpoint;endpoint.platform=platform;endpoint.authorize=std::move(authorize);
    endpoint.authorizeInfo=std::move(authorizeInfo);endpoint.info=Darwin::readInfo;
    endpoint.authorizeState=std::move(authorizeState);endpoint.state=Darwin::readState;
    endpoint.authorizeList=std::move(authorizeList);endpoint.list=Darwin::readList;
    endpoint.support=Darwin::support;
    endpoint.running=[](TLinkAppQueries::RunningObservation &out,const std::function<bool()> &stop){
        const auto provider=TLinkDarwinAppQueryProvider();
        out.support=provider.runningSupport;
        if(provider.running&&out.support==TLinkAppQueries::Support::Reported)provider.running(provider.context,out,stop);
        else if(out.support==TLinkAppQueries::Support::Reported)out.support=TLinkAppQueries::Support::Unavailable;
    };
    installEndpoint(std::move(endpoint));
}
}}
