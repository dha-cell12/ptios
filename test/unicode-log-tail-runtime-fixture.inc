// L1 intentional policy: execute the actual current Foundation/POSIX fallback.
// C03x remains a separate unchanged oracle for the exact preceding function.
static NSMutableData *historyUnicodeWindow(const uint8_t *head,NSUInteger width,NSUInteger cut,NSString *suffix){
    const NSUInteger length=262144+cut;
    NSData *tail=[suffix dataUsingEncoding:NSUTF8StringEncoding];
    assert(head&&width&&width+tail.length<length);
    NSMutableData *data=[NSMutableData dataWithLength:length];memset(data.mutableBytes,'x',length);
    memcpy(data.mutableBytes,head,width);memcpy((uint8_t *)data.mutableBytes+length-tail.length,tail.bytes,tail.length);
    return data;
}
static NSMutableData *historyUnicodeWindow(NSString *prefix,NSUInteger cut,NSString *suffix){
    NSData *head=[prefix dataUsingEncoding:NSUTF8StringEncoding];
    return historyUnicodeWindow((const uint8_t *)head.bytes,head.length,cut,suffix);
}
static NSArray *historyUnicodeReference(NSString *text){
    return Legacy::TLinkRunHistoryBoundedLogTail([(text?:@"") componentsSeparatedByCharactersInSet:[NSCharacterSet newlineCharacterSet]]);
}
static void historyUnicodeLogTailCases(){
    fputs("L1 Unicode console tail Foundation: current fallback and intentional pre-L1 difference\n",stderr);
    NSString *path=[historyTestRoot stringByAppendingPathComponent:@"unicode-console.log"];
    NSString *marker=@"Lỗi thử nghiệm 🚦",*suffix=[@"\r\nlicense_key=l1-hidden\nBearer l1-token\n" stringByAppendingString:marker];
    struct ScalarCase {const char *label;std::vector<uint8_t> bytes;};
    for(const auto &scalar:std::vector<ScalarCase>{
        {"U+00E9",{0xc3,0xa9}},{"U+1EBF",{0xe1,0xba,0xbf}},{"U+1F6A6",{0xf0,0x9f,0x9a,0xa6}}}){
        const NSUInteger width=scalar.bytes.size();
        for(NSUInteger cut=0;cut<=width;++cut){
            // Raw canonical scalar bytes make width, every cut, and absence of
            // any encoder-added prefix/BOM unambiguous. Read back actual file.
            NSData *data=historyUnicodeWindow(scalar.bytes.data(),width,cut,suffix);
            assert([data writeToFile:path atomically:YES]);NSData *written=[NSData dataWithContentsOfFile:path];
            fprintf(stderr,"L1 %s cut=%zu/%zu raw window first=0x%02x\n",
                scalar.label,size_t(cut),size_t(width),unsigned(((const uint8_t *)data.bytes)[cut]));fflush(stderr);
            assert(written&&[written isEqual:data]&&written.length==262144+cut);
            assert(!memcmp(written.bytes,scalar.bytes.data(),width));
            NSData *raw=[written subdataWithRange:NSMakeRange(cut,262144)];
            const auto *bytes=(const uint8_t *)raw.bytes;
            const bool split=cut>0&&cut<width;
            const NSUInteger skip=split?width-cut:0;
            if(cut){
                for(NSUInteger n=0;n<skip;++n)assert((bytes[n]&0xc0)==0x80);
                assert(bytes[skip]=='x');
            }
            assert(TLinkUTF8TailWindow::validUTF8(bytes,raw.length)==!split);
            const auto range=TLinkUTF8TailWindow::align(bytes,raw.length,cut>0);
            assert(range.valid&&range.offset==skip&&range.length==262144-skip);

            // Legacy Foundation initWithData behavior on a malformed leading
            // byte can vary by OS. Keep both frozen implementations against
            // the exact raw decoder/formatter behavior; don't demand nil from
            // that platform API. Current MUST match the independently aligned
            // bytes and retain marker, bounded redaction, and exact read cap.
            // Mirror the two frozen entry points' actual NSData kinds and
            // verify the legacy file-handle read addresses the same window.
            NSMutableData *rawMutable=[NSMutableData dataWithLength:raw.length];
            memcpy(rawMutable.mutableBytes,raw.bytes,raw.length);
            NSFileHandle *handle=[NSFileHandle fileHandleForReadingAtPath:path];assert(handle);
            [handle seekToFileOffset:cut];NSData *legacyRaw=[handle readDataToEndOfFile];[handle closeFile];
            assert([legacyRaw isEqual:raw]&&[rawMutable isEqual:raw]);
            NSString *rawText=[[NSString alloc] initWithData:rawMutable encoding:NSUTF8StringEncoding];
            NSString *legacyText=[[NSString alloc] initWithData:legacyRaw encoding:NSUTF8StringEncoding];
            NSString *alignedText=[[NSString alloc] initWithBytes:bytes+skip length:raw.length-skip encoding:NSUTF8StringEncoding];
            assert(alignedText);
            NSArray *rawExpected=historyUnicodeReference(rawText),*legacyExpected=historyUnicodeReference(legacyText),*alignedExpected=historyUnicodeReference(alignedText);
            uint64_t before=historyConsoleBytes;
            NSArray *actual=Current::TLinkRunHistoryTailFromConsoleFile(path);
            assert(historyConsoleBytes-before==262144);
            before=historyConsoleBytes;NSArray *previous=BeforeUnicode::TLinkRunHistoryTailFromConsoleFile(path);
            assert(historyConsoleBytes-before==262144);
            NSArray *legacy=Legacy::TLinkRunHistoryTailFromConsoleFile(path);
            fprintf(stderr,"L1 %s cut=%zu: skip=%zu raw mutable/file Foundation=%s/%s frozen rows=%zu/%zu expected=%zu/%zu current rows=%zu expected=%zu\n",
                scalar.label,size_t(cut),size_t(skip),rawText?"decoded":"nil",legacyText?"decoded":"nil",
                size_t(previous.count),size_t(legacy.count),size_t(rawExpected.count),size_t(legacyExpected.count),size_t(actual.count),size_t(alignedExpected.count));fflush(stderr);
            assert([previous isEqual:rawExpected]&&[legacy isEqual:legacyExpected]);
            if([rawExpected isEqual:legacyExpected])assert([previous isEqual:legacy]);
            assert([actual isEqual:alignedExpected]&&[actual.lastObject isEqual:marker]);
            if(!split)assert(rawText&&legacyText&&[actual isEqual:previous]&&[actual isEqual:legacy]);
            else {if(!rawText)assert(!previous.count);if(!legacyText)assert(!legacy.count);}
            for(NSString *line in actual)assert(line.length<=1000&&![line containsString:@"l1-hidden"]&&![line containsString:@"l1-token"]);
            assert(historyConsoleFds.empty()&&historyLocks.empty());
        }
    }
    // File offset zero never discards an invalid prefix; a truncated window may
    // skip only 1..3 initial continuation bytes, not invalid leaders/interiors.
    for(const std::vector<uint8_t> &bad:std::vector<std::vector<uint8_t>>{
        {0x80},{0xbf,0x80},{0x80,0x80,0x80,0x80},{0xc0,0xaf},{0xff},
        {0xed,0xa0,0x80},{0xf4,0x90,0x80,0x80},{'a',0x80,'b'},{0xe1,0xba},{0xf0,0x9f,0x9a}}){
        NSMutableData *data=[NSMutableData dataWithBytes:bad.data() length:bad.size()];
        fprintf(stderr,"L1 malformed whole file first=0x%02x length=%zu\n",unsigned(bad[0]),bad.size());fflush(stderr);
        assert([data writeToFile:path atomically:YES]);assert(!Current::TLinkRunHistoryTailFromConsoleFile(path).count);
        // Put the same malformed suffix/window prefix after an excluded byte.
        // Pure continuation prefixes of <=3 bytes are the explicit L1 allowance.
        if((bad[0]!=0x80&&bad[0]!=0xbf)||bad.size()>3){
            NSMutableData *window=historyUnicodeWindow(@"x",1,@"\nmarker");
            memcpy((uint8_t *)window.mutableBytes+1,bad.data(),bad.size());
            fprintf(stderr,"L1 malformed truncated prefix first=0x%02x length=%zu\n",unsigned(bad[0]),bad.size());fflush(stderr);
            assert([window writeToFile:path atomically:YES]);assert(!Current::TLinkRunHistoryTailFromConsoleFile(path).count);
        }
    }
    // The left-edge policy alone may discard 1..3 continuations from a
    // truncated window (no lookbehind is needed to prove the excluded scalar).
    for(NSUInteger n=1;n<=3;++n){
        NSMutableData *window=historyUnicodeWindow(@"x",1,@"\nmarker");
        memset((uint8_t *)window.mutableBytes+1,0x80,n);
        assert([window writeToFile:path atomically:YES]);
        assert([Current::TLinkRunHistoryTailFromConsoleFile(path).lastObject isEqual:@"marker"]);
    }
    // A real BOM (U+FEFF) and literal U+FFFD are VALID UTF-8, not malformed
    // placeholders. Keep all valid whole-file formatting on the same OS.
    for(const auto &bytes:std::vector<std::vector<uint8_t>>{{0xef,0xbb,0xbf},{0xef,0xbf,0xbd}}){
        NSMutableData *data=[NSMutableData dataWithBytes:bytes.data() length:bytes.size()];
        [data appendData:[@"first\nmarker" dataUsingEncoding:NSUTF8StringEncoding]];
        assert(TLinkUTF8TailWindow::validUTF8((const uint8_t *)data.bytes,data.length));
        assert([data writeToFile:path atomically:YES]);
        NSArray *actual=Current::TLinkRunHistoryTailFromConsoleFile(path);
        assert([actual.lastObject isEqual:@"marker"]&&[actual isEqual:BeforeUnicode::TLinkRunHistoryTailFromConsoleFile(path)]);
    }
    for(NSString *text in @[@"",@"\r\n\n",@"first\r\nlast",@"\nế\n🚦\n",@"incomplete final line"]){
        assert([[text dataUsingEncoding:NSUTF8StringEncoding] writeToFile:path atomically:YES]);
        assert([Current::TLinkRunHistoryTailFromConsoleFile(path) isEqual:BeforeUnicode::TLinkRunHistoryTailFromConsoleFile(path)]);
    }
    // Incomplete UTF-8 at the right edge is never repaired, even with a valid
    // marker earlier in the file or a permitted left-edge alignment.
    NSMutableData *end=historyUnicodeWindow(@"ế",1,suffix);((uint8_t *)end.mutableBytes)[end.length-1]=0xe1;
    fputs("L1 malformed final byte after allowed left alignment\n",stderr);fflush(stderr);
    assert([end writeToFile:path atomically:YES]);assert(!Current::TLinkRunHistoryTailFromConsoleFile(path).count);

    NSData *ordinary=[@"first\nlicense_key=l1-hidden\nlast\n" dataUsingEncoding:NSUTF8StringEncoding];
    assert([ordinary writeToFile:path atomically:YES]);NSArray *ordinaryTail=Current::TLinkRunHistoryTailFromConsoleFile(path);
    for(unsigned fault=1;fault<=10;++fault){
        historyConsoleFault=fault;bool threw=false;NSArray *actual=nil;
        @try{try{actual=Current::TLinkRunHistoryTailFromConsoleFile(path);}catch(const std::runtime_error &){threw=true;}}
        @catch(__unused NSException *exception){assert(false);}
        historyConsoleFault=0;
        if(fault==3||fault==7)assert(!threw&&[actual isEqual:ordinaryTail]);
        else if(fault==9||fault==10)assert(threw);
        else assert(!threw&&!actual.count);
        assert(historyConsoleFds.empty()&&historyLocks.empty());
    }
    NSData *window=historyUnicodeWindow(@"ế",1,suffix);assert([window writeToFile:path atomically:YES]);
    NSArray *expected=Current::TLinkRunHistoryTailFromConsoleFile(path);
    NSData *replacement=[@"replacement must not become the admitted tail" dataUsingEncoding:NSUTF8StringEncoding];
    for(unsigned race=0;race<3;++race){
        assert([window writeToFile:path atomically:YES]);NSString *saved=[path stringByAppendingString:@".saved"];
        historyConsoleAfterStat=[path,saved,replacement,race](int){
            if(race==1){assert(::rename(path.fileSystemRepresentation,saved.fileSystemRepresentation)==0);assert([replacement writeToFile:path atomically:YES]);return;}
            int fd=::open(path.fileSystemRepresentation,race==0?O_WRONLY|O_APPEND:O_WRONLY);assert(fd>=0);
            if(race==0){size_t offset=0;while(offset<replacement.length){
                ssize_t got=::write(fd,(const uint8_t *)replacement.bytes+offset,replacement.length-offset);
                if(got<0&&errno==EINTR)continue;assert(got>0);offset+=(size_t)got;
            }}else assert(::ftruncate(fd,0)==0);
            assert(::close(fd)==0);
        };
        const uint64_t before=historyConsoleBytes;NSArray *actual=Current::TLinkRunHistoryTailFromConsoleFile(path);historyConsoleAfterStat={};
        if(race<2)assert([actual isEqual:expected]&&historyConsoleBytes-before==262144);else assert(!actual.count);
        if(race==1)assert(::unlink(saved.fileSystemRepresentation)==0);
        assert(historyConsoleFds.empty()&&historyLocks.empty());
    }
    NSFileManager *fm=[NSFileManager defaultManager];NSString *target=[path stringByAppendingString:@".target"];
    assert([ordinary writeToFile:target atomically:YES]);
    for(unsigned kind=0;kind<4;++kind){
        assert([fm removeItemAtPath:path error:nil]);
        if(kind==0)assert(::symlink(target.fileSystemRepresentation,path.fileSystemRepresentation)==0);
        if(kind==1)assert(::mkfifo(path.fileSystemRepresentation,0600)==0);
        if(kind==2)assert([fm createDirectoryAtPath:path withIntermediateDirectories:NO attributes:nil error:nil]);
        const size_t reads=historyConsoleReads,allocations=historyConsoleAllocations;
        assert(!Current::TLinkRunHistoryTailFromConsoleFile(path).count&&historyConsoleReads==reads&&historyConsoleAllocations==allocations&&historyConsoleFds.empty());
        if(kind<3)assert([fm removeItemAtPath:path error:nil]);
        assert([ordinary writeToFile:path atomically:YES]);
    }
    // Public failed finish exercises the real empty-memory-tail preparation,
    // persistence, redaction and original-error retention, rather than a decoder.
    NSString *savedRoot=Current::fixtureRoot;const BOOL savedReady=Current::sTLinkRunHistoryRecovered;
    Current::fixtureRoot=[historyTestRoot stringByAppendingPathComponent:@"unicode-tail-history"];
    NSMutableString *lines=[NSMutableString stringWithString:@"\n"];
    for(unsigned n=0;n<70;++n)[lines appendFormat:@"license_key=l1-hidden %@\r\n",[@"x" stringByPaddingToLength:1100 withString:@"x" startingAtIndex:0]];
    [lines appendString:marker];NSData *large=historyUnicodeWindow(@"ế",1,lines);assert([large writeToFile:path atomically:YES]);
    NSDictionary *done=Current::TLinkRunHistoryFinish(@"unicode-tail",@"failed",@"original L1 error",@[],path,@"",nil,@{});
    NSArray *tail=done[@"failure_evidence"][@"log_tail"];
    assert(done.count&&tail.count<=50&&[tail.lastObject isEqual:marker]&&[done[@"error"] isEqual:@"original L1 error"]);
    for(NSString *line in tail)assert(line.length<=1000&&![line containsString:@"l1-hidden"]);
    NSDictionary *persisted=historyReadJSON(done[@"failure_evidence"][@"metadata_path"]);
    assert([persisted[@"log_tail"] isEqual:tail]);
    NSDictionary *snapshot=Current::TLinkRunHistorySnapshot(20);NSArray *rows=snapshot[@"runs"];
    assert(rows.count);NSArray *projected=rows[0][@"failure_evidence"][@"log_tail"];
    assert(projected.count<=3&&[projected.lastObject isEqual:marker]);
    for(NSString *line in projected)assert(line.length<=240&&![line containsString:@"l1-hidden"]);
    const uint8_t invalid[]={0xff};assert([[NSData dataWithBytes:invalid length:1] writeToFile:path atomically:YES]);
    NSDictionary *empty=Current::TLinkRunHistoryFinish(@"unicode-invalid",@"failed",@"original failure survives",@[],path,@"",nil,@{});
    assert(empty.count&&![empty[@"failure_evidence"][@"log_tail"] count]&&[empty[@"error"] isEqual:@"original failure survives"]);
    const size_t reads=historyConsoleReads;
    assert(Current::TLinkRunHistoryFinish(@"unicode-supplied",@"failed",@"failure",@[@"supplied"],path,@"",nil,@{}).count&&historyConsoleReads==reads);
    Current::fixtureRoot=savedRoot;Current::sTLinkRunHistoryRecovered=savedReady;
    assert(historyConsoleFds.empty()&&historyLocks.empty());
    puts("L1 current Foundation passed: exact raw 2/3/4-byte cuts and host Foundation frozen parity, strict malformed/interior/end refusal, valid BOM/U+FFFD, unchanged limits/redaction/original failure, <=256-KiB same-descriptor IO, EINTR/short/EOF/exception cleanup, append/replace/truncate and special-leaf refusal. Device IO unqualified.");
}
