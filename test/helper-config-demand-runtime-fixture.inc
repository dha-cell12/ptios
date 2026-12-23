// Actual demand-driven policy versus the complete preceding eager policy.
static void demandPolicyCases(){
    fputs("Helper config demand: full policy replies, zero ordinary checks and fresh admin admission\n",stderr);
    NSMutableArray *methods=[[TLinkautoJSHelperRPCAllowlist() allObjects] mutableCopy];
    [methods addObjectsFromArray:@[@"",@"unknown",@42,[NSNull null],TLinkJSNativeMethodRawTask]];
    NSArray *argumentSets=@[@[],@[@0],@[@0,@0],@[@0,@0,[NSNull null]],@[@0,@0,@0],@[@0,@0,@1],@[@0,@0,@""],@[@0,@0,@{}]];
    for(id raw in methods){
        for(NSArray *arguments in argumentSets){
            for(unsigned enabled=0;enabled<2;++enabled){
                @autoreleasepool {
                    NSString *method=(NSString *)raw;NSDictionary *config=@{@"allowAdminRPC":@(enabled)};
                    __block unsigned calls=0;
                    NSDictionary *actual=TLinkautoJSHelperRPCPolicy(method,arguments,^NSDictionary *{++calls;return config;});
                    NSDictionary *expected=BeforeDemandTLinkautoJSHelperRPCPolicy(method,arguments,config);
                    assert([actual isEqual:expected]);
                    const BOOL eligible=[method isKindOfClass:[NSString class]]&&method.length&&
                        [BeforeDemandTLinkautoJSHelperRPCAllowlist() containsObject:method];
                    const BOOL admin=eligible&&BeforeDemandTLinkautoJSHelperRPCMethodIsAdmin(method,arguments);
                    assert(calls==(admin?1U:0U));
                }
            }
        }
    }
    assert([TLinkautoJSHelperRPCPolicy(nil,@[],nil) isEqual:BeforeDemandTLinkautoJSHelperRPCPolicy(nil,@[],nil)]);
    assert(![TLinkautoJSHelperRPCPolicy(TLinkJSNativeMethodRunShell,@[],nil)[@"allowed"] boolValue]);
    resetFaults();writeConfig(flags(1));TLinkHelperConfigSnapshot config(kTLinkautoJSHelperConfigPath,ops());
    // Policy invokes this provider synchronously; config outlives every call.
    // Capture its pointer rather than copying the noncopyable snapshot into a block.
    TLinkHelperConfigSnapshot *const configReader=&config;
    NSDictionary *(^readConfig)(void)=^NSDictionary *{return configReader->read();};
    const unsigned initialOpens=opens.load(),initialReads=reads.load();
    for(unsigned n=0;n<1000;++n){
        NSDictionary *result=TLinkautoJSHelperRPCPolicy(TLinkJSNativeMethodTap,@[],readConfig);
        assert([result[@"allowed"] boolValue]&&config.stats().checks==0);
    }
    assert(opens==initialOpens&&reads==initialReads);
    auto request=[&]()->NSDictionary *{return TLinkautoJSHelperRPCPolicy(TLinkJSNativeMethodRunShell,@[],readConfig);};
    assert([request()[@"allowed"] boolValue]&&config.stats().checks==1);
    writeConfig(flags(0));assert(![request()[@"allowed"] boolValue]&&config.stats().checks==2);
    writeConfig(flags(1));assert([request()[@"allowed"] boolValue]&&config.stats().checks==3);
    assert(unlink(kTLinkautoJSHelperConfigPath.fileSystemRepresentation)==0);
    assert(![request()[@"allowed"] boolValue]&&config.stats().checks==4);
    assert([TLinkautoJSHelperRPCPolicy(TLinkJSNativeMethodTap,@[],readConfig)[@"allowed"] boolValue]);
    assert(config.stats().checks==4);
    for(unsigned kind=1;kind<=2;++kind){
        __block unsigned calls=0;
        NSDictionary *(^provider)(void)=^NSDictionary *{
            ++calls;if(kind==1)[NSException raise:@"FixtureConfig" format:@"policy"];
            throw std::runtime_error("policy");
        };
        assert([TLinkautoJSHelperRPCPolicy(TLinkJSNativeMethodTap,@[],provider)[@"allowed"] boolValue]&&calls==0);
        bool caught=false;
        @try{try{(void)TLinkautoJSHelperRPCPolicy(TLinkJSNativeMethodRunShell,@[],provider);}
            catch(const std::runtime_error &){caught=true;}}
        @catch(__unused NSException *exception){caught=true;}
        assert(caught&&calls==1);
    }
    resetFaults();noFDs();
    puts("Helper demand policy passed: complete preceding method/admin/connectivity/reason parity, no provider for ordinary/invalid requests, one synchronous fresh provider for admin, 1000 ordinary calls without config IO, live deny/delete/recovery and NS/C++ boundaries.");
}
static BeforeDemandTLinkHelperConfigOps precedingOps(){
    BeforeDemandTLinkHelperConfigOps io;io.statPath=fixtureStat;io.openFile=fixtureOpen;
    io.statFile=fixtureFstat;io.readFile=fixtureRead;io.closeFile=fixtureClose;return io;
}
static void directConfigParityCases(){
    for(unsigned n=0;n<128;++n){
        @autoreleasepool {
            resetFaults();NSMutableData *input=[flags(n%2) mutableCopy];
            const size_t padding=n*79;std::vector<uint8_t> spaces(padding,' ');[input appendBytes:spaces.data() length:spaces.size()];writeConfig(input);
            chunkBytes=n%17+1;interruptions=n%4;
            BeforeDemandTLinkHelperConfigSnapshot before(kTLinkautoJSHelperConfigPath,precedingOps());
            NSDictionary *expected=before.read();const auto requests=readRequests;readRequests.clear();interruptions=n%4;
            TLinkHelperConfigSnapshot current(kTLinkautoJSHelperConfigPath,ops());NSDictionary *actual=current.read();
            assert([actual isEqual:expected]&&readRequests==requests);
            const auto a=current.stats();const auto b=before.stats();
            assert(a.checks==b.checks&&a.hits==b.hits&&a.reloads==b.reloads&&a.parses==b.parses&&a.failures==b.failures);
        }
        noFDs();
    }
    for(unsigned n=0;n<5;++n){
        resetFaults();writeConfig(flags(1));
        auto setFault=[n]{if(n==0)failRead=true;if(n==1)failClose=true;if(n==2)interruptions=33;if(n==3)overRead=true;if(n==4)readThrows=2;};
        setFault();BeforeDemandTLinkHelperConfigSnapshot before(kTLinkautoJSHelperConfigPath,precedingOps());NSDictionary *expected=before.read();
        resetFaults();setFault();TLinkHelperConfigSnapshot current(kTLinkautoJSHelperConfigPath,ops());NSDictionary *actual=current.read();
        assert([actual isEqual:expected]);denied(actual);noFDs();
    }
    resetFaults();
    puts("Helper config direct Foundation passed: 128 complete prior/current loader replies, syscall request sequences, counters and read/EINTR/over-return/close/exception failure parity.");
}
struct ConfigReadTrace {
    std::map<void *,size_t> live;unsigned allocations=0,failAt=0;bool throws=false;
    static void *resize(void *context,void *old,size_t size){
        auto &trace=*static_cast<ConfigReadTrace *>(context);++trace.allocations;
        if(trace.allocations==trace.failAt){if(trace.throws)throw std::runtime_error("resize");return nullptr;}
        void *next=std::malloc(size);assert(next);std::memset(next,0xa5,size);
        if(old){auto found=trace.live.find(old);assert(found!=trace.live.end());std::memcpy(next,old,std::min(size,found->second));
            std::free(old);trace.live.erase(found);}
        assert(trace.live.emplace(next,size).second);return next;
    }
    static void destroy(void *context,void *bytes){auto &trace=*static_cast<ConfigReadTrace *>(context);assert(trace.live.erase(bytes)==1);std::free(bytes);}
    TLinkPersistenceJSONStorage::Allocator allocator(){return {this,resize,destroy};}
};
static unsigned configDataFault=0;static bool configRetainData=false;
static bool configDataBorrowed=false;
static NSData *configHeldData;static std::weak_ptr<TLinkJSFileReadStorage::Buffer> configWeakOwner;
static NSData *configReadData(const TLinkHelperConfigReadOwner &owner){
    noFDs();configWeakOwner=owner;
    if(configDataFault==1)return nil;
    if(configDataFault==2)return [NSData data];
    if(configDataFault==3)[NSException raise:@"FixtureConfig" format:@"data factory"];
    if(configDataFault==4)throw std::runtime_error("data factory");
    NSData *result=TLinkHelperConfigReadData(owner);assert(result.length==owner->size());
    assert(!result.length||std::memcmp(result.bytes,owner->data(),result.length)==0);
    configDataBorrowed=result.bytes==owner->data();
    if(configRetainData)configHeldData=result;return result;
}
static void directConfigOwnershipCases(){
    fputs("Helper config owners: real NSData deallocator, allocation/factory/close unwind and recovery\n",stderr);
    resetFaults();ConfigReadTrace trace;NSDictionary *heldFlags=nil;configRetainData=true;
    @autoreleasepool {
        writeConfig(flags(1));TLinkHelperConfigOps io=ops();io.allocator=trace.allocator();io.makeData=configReadData;
        TLinkHelperConfigSnapshot config(kTLinkautoJSHelperConfigPath,io);heldFlags=config.read();
        assert([heldFlags[@"allowAdminRPC"] boolValue]&&configHeldData);
    }
    if(configDataBorrowed)assert(!trace.live.empty()&&!configWeakOwner.expired());
    @autoreleasepool {
        assert([[NSJSONSerialization JSONObjectWithData:configHeldData options:0 error:nil][@"javascript_helper_allow_admin_rpc"] boolValue]);
    }
    @autoreleasepool {configHeldData=nil;}
    assert(configWeakOwner.expired()&&trace.live.empty()&&[heldFlags[@"allowAdminRPC"] boolValue]);configRetainData=false;
    for(unsigned fault=1;fault<=4;++fault){
        ConfigReadTrace owned;
        @autoreleasepool {
            writeConfig(flags(1));TLinkHelperConfigOps io=ops();io.allocator=owned.allocator();io.makeData=configReadData;
            TLinkHelperConfigSnapshot config(kTLinkautoJSHelperConfigPath,io);configDataFault=fault;denied(config.read());
            configDataFault=0;assert([config.read()[@"allowAdminRPC"] boolValue]);noFDs();
        }
        assert(owned.live.empty()&&configWeakOwner.expired());
    }
    for(unsigned kind=0;kind<2;++kind){
        ConfigReadTrace owned;owned.failAt=1;owned.throws=kind!=0;
        @autoreleasepool {
            writeConfig(flags(1));TLinkHelperConfigOps io=ops();io.allocator=owned.allocator();
            TLinkHelperConfigSnapshot config(kTLinkautoJSHelperConfigPath,io);denied(config.read());
            owned.failAt=0;assert([config.read()[@"allowAdminRPC"] boolValue]);noFDs();
        }
        assert(owned.live.empty());
    }
    for(unsigned kind=1;kind<=2;++kind){
        for(bool early:{false,true}){
            resetFaults();writeConfig(flags(1));TLinkHelperConfigSnapshot config(kTLinkautoJSHelperConfigPath,ops());
            closeThrows=kind;failRead=early;denied(config.read());noFDs();
            resetFaults();assert([config.read()[@"allowAdminRPC"] boolValue]);noFDs();
        }
    }
    resetFaults();configDataFault=0;configHeldData=nil;
    puts("Helper config ownership passed: real owner-backed no-copy NSData across caller pools/cache destruction, immutable flags, poisoned allocations, nil/wrong/NS/C++ factory and allocator faults, explicit/unwind after-close throws without double close and recovery; no live fixture blocks/FDs.");
}
