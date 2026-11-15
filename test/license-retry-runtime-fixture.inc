@interface RetryClockLifecycle : CurrentLifecycle
@property(nonatomic,assign) uint64_t wallClock;
@property(nonatomic,assign) uint64_t continuousClock;
@end
@implementation RetryClockLifecycle
- (uint64_t)nowMilliseconds{return self.wallClock;}
- (uint64_t)monotonicMilliseconds{return self.continuousClock;}
@end

static RetryClockLifecycle *retryCoordinator(uint64_t wall,uint64_t continuous){
    RetryClockLifecycle *value=[RetryClockLifecycle new];value.wallClock=wall;value.continuousClock=continuous;
    [value setValue:managerFor(0) forKey:@"manager"];return value;
}
static void retryPersist(uint64_t next,NSInteger failures=1){
    NSMutableDictionary *state=[fileState(NO) mutableCopy];state[@"next_attempt_at_ms"]=@(next);state[@"consecutive_failures"]=@(failures);
    assert([state writeToFile:currentPath atomically:YES]);
}
static void licenseRetryClockCases(){
    @autoreleasepool {
    puts("License retry Foundation: actual coordinator, controlled wall/continuous clocks and real diagnostics files");
    prepare(NO,NO);RetryClockLifecycle *local=retryCoordinator(1000000,1000);
    [local recordRefreshFailure:@"offline" trigger:@"fixture" historyEvent:nil];
    assert([fileState(NO)[@"next_attempt_at_ms"] unsignedLongLongValue]==1060000);
    NSString *reason=nil;const unsigned writes=currentDiagnosticWrites.load(),reads=currentDiagnosticReads.load();
    local.wallClock=1000000000;local.continuousClock=60999;
    assert(![local backoffAllowsAttempt:&reason]&&[reason isEqualToString:@"refresh_backoff_until_1060000"]);
    local.wallClock=0;local.continuousClock=61000;assert([local backoffAllowsAttempt:nullptr]);
    local.continuousClock=61001;assert([local backoffAllowsAttempt:nullptr]);
    assert(currentDiagnosticReads==reads+3&&currentDiagnosticWrites==writes);

    RetryClockLifecycle *restart=retryCoordinator(1030000,2000);
    assert(![restart backoffAllowsAttempt:nullptr]);
    restart.wallClock=1000000000;restart.continuousClock=31999;assert(![restart backoffAllowsAttempt:nullptr]);
    restart.wallClock=0;restart.continuousClock=32000;assert([restart backoffAllowsAttempt:nullptr]);
    restart.continuousClock=32001;assert([restart backoffAllowsAttempt:nullptr]);
    retryPersist(2060000);restart.wallClock=2000000;restart.continuousClock=50000;
    assert(![restart backoffAllowsAttempt:nullptr]);
    restart.wallClock=1000000000;restart.continuousClock=109999;assert(![restart backoffAllowsAttempt:nullptr]);
    restart.wallClock=0;restart.continuousClock=110000;assert([restart backoffAllowsAttempt:nullptr]);
    assert([[NSFileManager defaultManager] removeItemAtPath:currentPath error:nil]);
    assert([restart backoffAllowsAttempt:nullptr]);
    retryPersist(2070000);restart.wallClock=2000000;restart.continuousClock=110001;assert(![restart backoffAllowsAttempt:nullptr]);
    retryPersist(0);assert([restart backoffAllowsAttempt:nullptr]);

    retryPersist(1060000);RetryClockLifecycle *invalid=retryCoordinator(1000000,TLinkLicenseRetry::Window::Invalid);
    assert(![invalid backoffAllowsAttempt:nullptr]);invalid.wallClock=1060000;assert([invalid backoffAllowsAttempt:nullptr]);
    invalid.wallClock=1000000;invalid.continuousClock=5000;assert(![invalid backoffAllowsAttempt:nullptr]);
    invalid.continuousClock=4999;assert(![invalid backoffAllowsAttempt:nullptr]); // wall fallback after clock regression
    invalid.wallClock=1060000;assert([invalid backoffAllowsAttempt:nullptr]);

    prepare(NO,NO);retryPersist(0,std::numeric_limits<NSInteger>::max());
    RetryClockLifecycle *edge=retryCoordinator(UINT64_MAX-1,1000);
    [edge recordRefreshFailure:@"overflow" trigger:@"fixture" historyEvent:nil];
    assert([fileState(NO)[@"consecutive_failures"] integerValue]==16);
    assert([fileState(NO)[@"next_attempt_at_ms"] unsignedLongLongValue]==UINT64_MAX);
    edge.wallClock=0;edge.continuousClock=15360999;assert(![edge backoffAllowsAttempt:nullptr]);
    edge.continuousClock=15361000;assert([edge backoffAllowsAttempt:nullptr]);

    // An uncommitted local plan never replaces the next fresh zero deadline.
    for(int fault=1;fault<=3;++fault){
        prepare(NO,NO);RetryClockLifecycle *value=retryCoordinator(1000000,1000);batchWriteFault=fault;
        @try {try {[value recordRefreshFailure:@"fault" trigger:@"fixture" historyEvent:nil];}catch(const std::runtime_error &) {}}
        @catch(NSException *exception){(void)exception;}
        batchWriteFault=0;assert([fileState(NO)[@"next_attempt_at_ms"] unsignedLongLongValue]==0);
        assert([value backoffAllowsAttempt:nullptr]);
    }
    prepare(NO,NO);RetryClockLifecycle *value=retryCoordinator(1000000,1000);
    FixtureManager *manager=(FixtureManager *)[value valueForKey:@"manager"];
    manager.after=manager.before; // Every skipped decision still receives an eligible signed-status fixture.
    [value recordRefreshFailure:@"offline" trigger:@"fixture" historyEvent:nil];value.wallClock=1000000000;
    auto foreground=std::make_shared<Reply>();[value refreshForTrigger:@"foreground" force:NO completion:completionFor(foreground)];
    await([&]{return foreground->calls.load()==1;});[value drainRefreshDecisions];
    assert(manager.requests==0&&[foreground->message hasPrefix:@"refresh_backoff_until_"]);
    auto background=std::make_shared<Reply>();[value performBackgroundRefreshWithCompletion:completionFor(background)];
    await([&]{return background->calls.load()==1;});[value drainRefreshDecisions];[value drainRefreshSubscribers];
    assert(manager.requests==0&&[background->message hasPrefix:@"refresh_backoff_until_"]);
    auto forced=std::make_shared<Reply>();[value refreshForTrigger:@"manual" force:YES completion:completionFor(forced)];
    await([&]{return manager.requests==1;});manager.reply(YES,@"manual_ok");
    await([&]{return forced->calls.load()==1;});[value drainRefreshDecisions];
    assert(forced->success&&[fileState(NO)[@"next_attempt_at_ms"] unsignedLongLongValue]==0);
    assert([value backoffAllowsAttempt:nullptr]);manager.reply=nil;
    prepare(NO,NO);
    puts("License retry Foundation passed: local/import/restart wall jumps, fresh reads/external replacement/zero/missing state, invalid/regressed clocks, INT64/UINT64 boundaries, failed writes, foreground/background suppression and forced recovery. HTTP/signed persistence/device qualification pending.");
    }
}
