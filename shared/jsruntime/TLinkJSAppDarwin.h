#pragma once
#include "TLinkJSAppCore.h"
#include "TLinkJSAppInfoDarwin.h"
#include "TLinkJSAppStateDarwin.h"
#include "TLinkJSAppListDarwin.h"
#include "TLinkJSAppFrontmostDarwin.h"
#include "../TLinkAppQueriesDarwin.h"
#include "../TLinkLicenseVerifier.h"

namespace TLinkJSSDK { namespace App {
// Register only callbacks at load time. Discovery runs inside the admitted
// query's caller/permission/deadline scope, using the existing A2 provider.
// Binding creates no positive authorization cache and performs no discovery.
// Only an exact native script run may receive an automation read guard.
inline Stop bindAutomationReadGuard(const std::string &run){
    @try{try{
        if(!validObservationOwner(run))return {};
        NSString *owner=[[NSString alloc] initWithBytes:run.data() length:run.size() encoding:NSUTF8StringEncoding];
        if(!owner)return {};
        TLinkLicenseAutomationAuthorization guard=TLinkLicenseAutomationAuthorizationForOwner(owner);
        if(!guard)return {};
        return [owner,guard]{
            @try{return guard(owner)?Code::OK:Code::LicenseRequired;}
            @catch(__unused NSException *exception){return Code::BackendUnavailable;}
        };
    }catch(...){return {};}}
    @catch(__unused NSException *exception){return {};}
}
inline void registerDarwinEndpoint(Platform platform,Stop authorize,Stop authorizeInfo={},Stop authorizeState={},Stop authorizeList={},Stop authorizeFrontmost={},
    std::function<Code(Operation)> activateLive={}){
    Endpoint endpoint;endpoint.platform=platform;endpoint.authorize=std::move(authorize);
    endpoint.authorizeInfo=std::move(authorizeInfo);endpoint.info=Darwin::readInfo;
    endpoint.authorizeState=std::move(authorizeState);endpoint.state=Darwin::readState;
    endpoint.authorizeList=std::move(authorizeList);endpoint.list=Darwin::readList;
    endpoint.authorizeFrontmost=std::move(authorizeFrontmost);
    if(platform==Platform::Rootfull){
        endpoint.frontmostSupport=Darwin::rootFrontmostSupport;endpoint.frontmost=Darwin::readRootFrontmost;
    }else if(platform==Platform::TrollStore){
        endpoint.frontmostSupport=Darwin::trollFrontmostSupport;endpoint.frontmost=Darwin::readTrollFrontmost;
    }
    endpoint.support=Darwin::support;
    if(activateLive){
        endpoint.activateLiveAuthorization=std::move(activateLive);
        endpoint.bindLiveAuthorization=bindAutomationReadGuard;
    }
    endpoint.running=[](TLinkAppQueries::RunningObservation &out,const std::function<bool()> &stop){
        const auto provider=TLinkDarwinAppQueryProvider();
        out.support=provider.runningSupport;
        if(provider.running&&out.support==TLinkAppQueries::Support::Reported)provider.running(provider.context,out,stop);
        else if(out.support==TLinkAppQueries::Support::Reported)out.support=TLinkAppQueries::Support::Unavailable;
    };
    installEndpoint(std::move(endpoint));
}
}}
