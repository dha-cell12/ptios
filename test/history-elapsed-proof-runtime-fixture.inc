// C03bf: only these cases enable real optional record metadata; all prior matrices keep their oracle.
static void historyElapsedProofFallback(NSDictionary *start,uint64_t wall,uint64_t mono,uint64_t expected){
    NSDictionary *done=historyElapsedFinish(start,wall,mono);
    const uint64_t ended=[done[@"ended_at_ms"] unsignedLongLongValue];
    const uint64_t duration=[done[@"duration_ms"] unsignedLongLongValue];
    const bool matches=done.count&&ended==wall&&duration==expected;
    if(!matches){
        fprintf(stdout,"History elapsed fallback failure: requested wall=%llu, persisted end=%llu, expected duration=%llu, actual=%llu, mono=%llu, fault=%u\n",
            (unsigned long long)wall,(unsigned long long)ended,(unsigned long long)expected,
            (unsigned long long)duration,(unsigned long long)mono,historyElapsedProofFault);
        fflush(stdout);
    }
    assert(matches);
}
static void historyElapsedProofCases(const char *executable){
    fputs("History elapsed supplement: real record xattr, missing local owner, unchanged JSON/ACK and optional faults\n",stderr);
    NSString *savedRoot=Current::fixtureRoot;const uint64_t savedClock=historyClockMs.load();
    const BOOL savedReady=Current::sTLinkRunHistoryRecovered;
    const uint64_t savedFailures=Current::sTLinkRunHistoryPersistenceFailures;
    NSDictionary *savedLast=Current::sTLinkRunHistoryLastPersistenceFailure;
    TLinkRunElapsed<50> savedElapsed=Current::sTLinkRunHistoryElapsed;
    Current::fixtureRoot=[historyTestRoot stringByAppendingPathComponent:@"elapsed-proof-history"];
    Current::sTLinkRunHistoryElapsed=TLinkRunElapsed<50>{};Current::sTLinkRunHistoryRecovered=NO;
    historyMonotonicOverride=true;historyElapsedProofEnabled=true;
    for(unsigned n=0;n<128;++n){
        NSDictionary *start=historyElapsedBegin();
        const unsigned loads=historyElapsedProofLoads;
        if(n&1)Current::sTLinkRunHistoryElapsed=TLinkRunElapsed<50>{};
        NSDictionary *done=historyElapsedFinish(start,n%3==0?5000:(n%3==1?900000:10000),350);
        assert(done.count&&[done[@"duration_ms"] unsignedLongLongValue]==250);
        assert(historyElapsedProofLoads==loads+(n&1));
        assert([historyReadJSON(done[@"record_path"])[@"duration_ms"] unsignedLongLongValue]==250);
        assert([Current::TLinkRunHistorySnapshot(0)[@"runs"][0][@"duration_ms"] unsignedLongLongValue]==250);
        assert([historyEvents.lastObject[@"payload"][@"duration_ms"] unsignedLongLongValue]==250);
        assert(!done[@"monotonic_started_ms"]&&!done[@"boot_id"]&&Current::sTLinkRunHistoryElapsed.size()==0);
    }
    // Execute the complete public finish in an independent process with an empty local tracker.
    NSDictionary *cross=historyElapsedBegin();
    char *args[]={const_cast<char *>(executable),const_cast<char *>(historyTestRoot.UTF8String),
        const_cast<char *>("--elapsed-proof"),const_cast<char *>(Current::fixtureRoot.UTF8String),
        const_cast<char *>([cross[@"run_id"] UTF8String]),nullptr};
    pid_t child=-1;assert(posix_spawn(&child,executable,nullptr,nullptr,args,environ)==0);
    int status=0;pid_t waited;do{waited=waitpid(child,&status,0);}while(waited<0&&errno==EINTR);
    assert(waited==child&&WIFEXITED(status)&&WEXITSTATUS(status)==0);
    assert([historyReadJSON(cross[@"record_path"])[@"duration_ms"] unsignedLongLongValue]==250);
    assert([Current::TLinkRunHistorySnapshot(0)[@"runs"][0][@"duration_ms"] unsignedLongLongValue]==250);
    Current::TLinkRunHistoryForgetElapsed(cross[@"run_id"]);
    // Read refusal, Objective-C and C++ faults stay auxiliary and preserve fallback/diagnostics.
    for(unsigned fault=1;fault<=3;++fault){
        NSDictionary *start=historyElapsedBegin();Current::sTLinkRunHistoryElapsed=TLinkRunElapsed<50>{};
        const uint64_t failures=Current::sTLinkRunHistoryPersistenceFailures;
        historyElapsedProofFault=fault;NSDictionary *done=historyElapsedFinish(start,10250,900000);historyElapsedProofFault=0;
        assert(done.count&&[done[@"duration_ms"] unsignedLongLongValue]==250&&Current::sTLinkRunHistoryPersistenceFailures==failures);
        // Failure to publish the optional start cannot reject an acknowledged begin.
        historyElapsedProofFault=fault;start=historyElapsedBegin();historyElapsedProofFault=0;
        Current::sTLinkRunHistoryElapsed=TLinkRunElapsed<50>{};
        historyElapsedProofFallback(start,10300,900000,300);
    }
    for(unsigned kind=0;kind<5;++kind){
        NSDictionary *start=historyElapsedBegin();Current::sTLinkRunHistoryElapsed=TLinkRunElapsed<50>{};
        int fd=open([start[@"record_path"] fileSystemRepresentation],O_RDWR|O_NOFOLLOW);assert(fd>=0);
        const char *tag=TLinkHistoryElapsedPOSIX::attribute();
        if(kind==0)assert(fremovexattr(fd,tag,0)==0);
        else {
            TLinkHistoryElapsedProof::Wire wire{};
            assert(fgetxattr(fd,tag,wire.data(),wire.size(),0,0)==(ssize_t)wire.size());
            if(kind==1)wire[0]^=1;
            else if(kind==2){auto boot=historyElapsedBoot();boot[1]=1;struct stat info{};assert(fstat(fd,&info)==0);
                assert(TLinkHistoryElapsedProof::encode(wire,boot,[start[@"run_id"] UTF8String],10000,100,(uint64_t)info.st_dev,(uint64_t)info.st_ino));}
            else if(kind==3){struct stat info{};assert(fstat(fd,&info)==0);
                assert(TLinkHistoryElapsedProof::encode(wire,historyElapsedBoot(),[start[@"run_id"] UTF8String],9999,100,(uint64_t)info.st_dev,(uint64_t)info.st_ino));}
            assert(fsetxattr(fd,tag,wire.data(),kind==4?wire.size()-1:wire.size(),0,0)==0);
        }
        assert(close(fd)==0);
        historyElapsedProofFallback(start,10300,900000,300);
    }
    NSDictionary *start=historyElapsedBegin();Current::sTLinkRunHistoryElapsed=TLinkRunElapsed<50>{};
    historyElapsedProofFallback(start,10300,99,300);
    start=historyElapsedBegin();Current::sTLinkRunHistoryElapsed=TLinkRunElapsed<50>{};
    historyElapsedProofFallback(start,10300,UINT64_MAX,300);
    const unsigned stores=historyElapsedProofStores;
    historyWriteStage=@"index";historyWriteFault=1;historyClockMs.store(10000);historyMonotonicMs=100;
    assert(!Current::TLinkRunHistoryBegin(@"rootfull",@"bundle",@"rejected-proof.js",@{}).count);
    historyWriteStage=nil;historyWriteFault=0;assert(historyElapsedProofStores==stores);
    historyElapsedProofEnabled=false;historyElapsedProofFault=0;historyMonotonicOverride=false;
    Current::sTLinkRunHistoryElapsed=std::move(savedElapsed);historyClockMs.store(savedClock);
    Current::fixtureRoot=savedRoot;Current::sTLinkRunHistoryRecovered=savedReady;
    Current::sTLinkRunHistoryPersistenceFailures=savedFailures;Current::sTLinkRunHistoryLastPersistenceFailure=savedLast;
    assert(historyLocks.empty()&&historyLockFds.empty());
    puts("History elapsed supplement passed: independent-process public finish, 128 artifact/status/event comparisons with and without local owners, no local-hit reads, wall jumps, missing/corrupt/boot/start/clock metadata fallback, NS/C++/NO optional faults and failed-begin ACK fence. Device xattr/boot/sleep qualification pending.");
}
