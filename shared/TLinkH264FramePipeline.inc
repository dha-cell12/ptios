static inline void appendAnnexBHeaderToCF(CFMutableDataRef data) {
    static const uint8_t header[] = {0x00, 0x00, 0x00, 0x01};
    CFDataAppendBytes(data, header, 4);
}

static bool sendAll(TLinkH264Socket &writer, const uint8_t *buf, size_t len) {
    return writer.send(buf, len);
}

static uint64_t zx_htonll(uint64_t v) {
    uint32_t hi = htonl((uint32_t)(v >> 32));
    uint32_t lo = htonl((uint32_t)(v & 0xFFFFFFFFULL));
    return ((uint64_t)lo << 32) | hi;
}

static uint64_t zx_now_us(void) {
    return (uint64_t)(CFAbsoluteTimeGetCurrent() * 1000000.0);
}

static bool writeRawAnnexBFrame(TLinkH264Socket &writer,
                                const uint8_t *payload,
                                size_t len,
                                bool key,
                                uint32_t frameId,
                                uint64_t captureStartUs,
                                uint64_t captureDoneUs,
                                uint64_t encodeDoneUs) {
    if (len > UINT32_MAX) return false;

    uint8_t header[52] = {0};
    header[0] = 'Z';
    header[1] = 'X';
    header[2] = 'H';
    header[3] = '2';
    header[4] = key ? 1 : 0;

    uint32_t frameNet = htonl(frameId);
    uint64_t captureStartNet = zx_htonll(captureStartUs);
    uint64_t captureDoneNet = zx_htonll(captureDoneUs);
    uint64_t encodeDoneNet = zx_htonll(encodeDoneUs);
    uint64_t deviceSendNet = zx_htonll(zx_now_us());
    uint32_t lenNet = htonl((uint32_t)len);
    memcpy(header + 8, &frameNet, sizeof(frameNet));
    memcpy(header + 16, &captureStartNet, sizeof(captureStartNet));
    memcpy(header + 24, &captureDoneNet, sizeof(captureDoneNet));
    memcpy(header + 32, &encodeDoneNet, sizeof(encodeDoneNet));
    memcpy(header + 40, &deviceSendNet, sizeof(deviceSendNet));
    memcpy(header + 48, &lenNet, sizeof(lenNet));

    return sendAll(writer, header, sizeof(header)) && sendAll(writer, payload, len);
}

static uint32_t mpegCrc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i] << 24;
        for (int b = 0; b < 8; b++) {
            crc = (crc & 0x80000000) ? ((crc << 1) ^ 0x04C11DB7) : (crc << 1);
        }
    }
    return crc;
}

static void setClientSocketOptions(int fd) {
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
#ifdef SO_NOSIGPIPE
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
}

#pragma mark - PAT / PMT

static NSData *buildPAT(uint8_t cc) {
    uint8_t sec[16] = {0};
    size_t i = 0;

    sec[i++] = 0x00; // table_id
    sec[i++] = 0xB0; // section_syntax + reserved + section_length hi (fill later)
    sec[i++] = 0x00; // section_length lo (fill later)

    sec[i++] = 0x00; // tsid hi
    sec[i++] = 0x01; // tsid lo
    sec[i++] = 0xC1; // version + current_next
    sec[i++] = 0x00; // section_number
    sec[i++] = 0x00; // last_section_number

    sec[i++] = (kTSProgramNumber >> 8) & 0xFF;
    sec[i++] = kTSProgramNumber & 0xFF;
    sec[i++] = 0xE0 | ((kTSPmtPid >> 8) & 0x1F);
    sec[i++] = (uint8_t)(kTSPmtPid & 0xFF);

    size_t slen = (i - 3) + 4;
    sec[1] = 0xB0 | ((slen >> 8) & 0x0F);
    sec[2] = (uint8_t)(slen & 0xFF);

    uint32_t crc = mpegCrc32(sec, i);
    sec[i++] = (uint8_t)(crc >> 24);
    sec[i++] = (uint8_t)(crc >> 16);
    sec[i++] = (uint8_t)(crc >> 8);
    sec[i++] = (uint8_t)(crc);

    uint8_t pkt[188] = {0};
    pkt[0] = 0x47;
    pkt[1] = 0x40 | ((kTSPatPid >> 8) & 0x1F);
    pkt[2] = (uint8_t)(kTSPatPid & 0xFF);
    pkt[3] = 0x10 | (cc & 0x0F);
    pkt[4] = 0x00; // pointer_field
    memcpy(pkt + 5, sec, i);
    memset(pkt + 5 + i, 0xFF, 188 - 5 - i);

    return [NSData dataWithBytes:pkt length:188];
}

static NSData *buildPMT(uint8_t cc) {
    uint8_t sec[32] = {0};
    size_t i = 0;

    sec[i++] = 0x02; // table_id
    sec[i++] = 0xB0; // section_syntax + reserved + section_length hi (fill later)
    sec[i++] = 0x00; // section_length lo (fill later)

    sec[i++] = (kTSProgramNumber >> 8) & 0xFF;
    sec[i++] = (uint8_t)(kTSProgramNumber & 0xFF);
    sec[i++] = 0xC1;
    sec[i++] = 0x00;
    sec[i++] = 0x00;

    // PCR PID = video PID
    sec[i++] = 0xE0 | ((kTSVideoPid >> 8) & 0x1F);
    sec[i++] = (uint8_t)(kTSVideoPid & 0xFF);

    // program_info_length
    sec[i++] = 0xF0; sec[i++] = 0x00;

    // stream: H.264
    sec[i++] = 0x1B;
    sec[i++] = 0xE0 | ((kTSVideoPid >> 8) & 0x1F);
    sec[i++] = (uint8_t)(kTSVideoPid & 0xFF);
    sec[i++] = 0xF0; sec[i++] = 0x00;

    size_t slen = (i - 3) + 4;
    sec[1] = 0xB0 | ((slen >> 8) & 0x0F);
    sec[2] = (uint8_t)(slen & 0xFF);

    uint32_t crc = mpegCrc32(sec, i);
    sec[i++] = (uint8_t)(crc >> 24);
    sec[i++] = (uint8_t)(crc >> 16);
    sec[i++] = (uint8_t)(crc >> 8);
    sec[i++] = (uint8_t)(crc);

    uint8_t pkt[188] = {0};
    pkt[0] = 0x47;
    pkt[1] = 0x40 | ((kTSPmtPid >> 8) & 0x1F);
    pkt[2] = (uint8_t)(kTSPmtPid & 0xFF);
    pkt[3] = 0x10 | (cc & 0x0F);
    pkt[4] = 0x00; // pointer_field
    memcpy(pkt + 5, sec, i);
    memset(pkt + 5 + i, 0xFF, 188 - 5 - i);

    return [NSData dataWithBytes:pkt length:188];
}

#pragma mark - TS packet writer

static bool writeTSPackets(TLinkH264Socket &writer,
                           uint16_t pid,
                           const uint8_t *payload,
                           size_t len,
                           bool start,
                           bool addPCR,
                           uint64_t pts90k,
                           uint8_t *cc) {
    size_t off = 0;
    uint8_t batch[64 * 188];
    size_t buffered = 0;

    while (off < len) {
        uint8_t pkt[188] = {0};
        bool first = start && (off == 0);
        bool pcrHere = addPCR && first;

        pkt[0] = 0x47;
        pkt[1] = (uint8_t)(((first ? 0x40 : 0x00) | ((pid >> 8) & 0x1F)));
        pkt[2] = (uint8_t)(pid & 0xFF);
        pkt[3] = (uint8_t)(*cc & 0x0F);
        *cc = (uint8_t)((*cc + 1) & 0x0F);

        const size_t payloadMax = 184;
        size_t remain = len - off;
        size_t copy = (remain < payloadMax) ? remain : payloadMax;

        if (pcrHere || copy < payloadMax) {
            pkt[3] |= 0x30; // adaptation + payload
            uint8_t *ad = pkt + 4;
            size_t ai = 2;

            ad[1] = pcrHere ? 0x10 : 0x00; // PCR flag

            if (pcrHere) {
                // PCR_base = pts90k (90kHz). PCR_ext = 0.
                uint64_t base = pts90k & ((1ULL << 33) - 1);
                ad[2] = (uint8_t)((base >> 25) & 0xFF);
                ad[3] = (uint8_t)((base >> 17) & 0xFF);
                ad[4] = (uint8_t)((base >> 9) & 0xFF);
                ad[5] = (uint8_t)((base >> 1) & 0xFF);
                ad[6] = (uint8_t)(((base & 1) << 7) | 0x7E);
                ad[7] = 0x00;
                ai = 8;
            }

            size_t payloadRoom = payloadMax - ai;
            if (copy > payloadRoom) {
                copy = payloadRoom;
            }
            size_t adaptLen = ai - 1;
            size_t stuff = payloadMax - (ai + copy);
            adaptLen += stuff;

            ad[0] = (uint8_t)adaptLen;
            memset(ad + ai, 0xFF, stuff);

            memcpy(pkt + 4 + 1 + adaptLen, payload + off, copy);
        } else {
            pkt[3] |= 0x10; // payload only
            memcpy(pkt + 4, payload + off, copy);
        }

        memcpy(batch + buffered, pkt, sizeof(pkt));
        buffered += sizeof(pkt);
        if (buffered == sizeof(batch)) {
            if (!sendAll(writer, batch, buffered)) return false;
            buffered = 0;
        }
        off += copy;
    }

    return buffered == 0 || sendAll(writer, batch, buffered);
}

#pragma mark - Per-frame C context (NO ObjC bridging)

typedef struct {
    dispatch_semaphore_t sem;
    CFMutableDataRef data;   // Annex-B H264 (CF-only)
    bool key;
    int poolIndex;
    uint64_t encodeDoneUs;
} FrameCtx;

// Frame pool to avoid per-frame allocations.
#define ZX_FRAME_POOL_SIZE 6
static FrameCtx gFramePool[ZX_FRAME_POOL_SIZE];
static int gFramePoolStack[ZX_FRAME_POOL_SIZE];
static int gFramePoolTop = 0;
static dispatch_semaphore_t gFramePoolSem = NULL;
static os_unfair_lock gFramePoolLock = OS_UNFAIR_LOCK_INIT;

static void initFramePoolOnce(void)
{
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        gFramePoolSem = dispatch_semaphore_create(ZX_FRAME_POOL_SIZE);
        gFramePoolTop = 0;
        for (int i = 0; i < ZX_FRAME_POOL_SIZE; i++) {
            gFramePool[i].sem = dispatch_semaphore_create(0);
            // Pre-allocate capacity to reduce growth reallocations.
            gFramePool[i].data = CFDataCreateMutable(kCFAllocatorDefault, 512 * 1024);
            gFramePool[i].key = false;
            gFramePool[i].poolIndex = i;
            gFramePool[i].encodeDoneUs = 0;
            gFramePoolStack[gFramePoolTop++] = i;
        }
    });
}

static FrameCtx *acquireFrameCtx(void)
{
    initFramePoolOnce();
    if (dispatch_semaphore_wait(gFramePoolSem, DISPATCH_TIME_NOW) != 0) {
        return NULL; // drop frame when pool exhausted
    }
    os_unfair_lock_lock(&gFramePoolLock);
    int idx = -1;
    if (gFramePoolTop > 0) {
        idx = gFramePoolStack[--gFramePoolTop];
    }
    os_unfair_lock_unlock(&gFramePoolLock);

    if (idx < 0) {
        dispatch_semaphore_signal(gFramePoolSem);
        return NULL;
    }

    FrameCtx *f = &gFramePool[idx];
    if (f->data) {
        CFDataSetLength(f->data, 0);
    }
    f->key = false;
    f->encodeDoneUs = 0;
    return f;
}

static void releaseFrameCtx(FrameCtx *f)
{
    if (!f) return;
    os_unfair_lock_lock(&gFramePoolLock);
    if (gFramePoolTop < ZX_FRAME_POOL_SIZE) {
        gFramePoolStack[gFramePoolTop++] = f->poolIndex;
    }
    os_unfair_lock_unlock(&gFramePoolLock);
    dispatch_semaphore_signal(gFramePoolSem);
}

#pragma mark - Encoder callback

static void H264OutputCallback(void *outputCallbackRefCon,
                              void *sourceFrameRefCon,
                              OSStatus status,
                              VTEncodeInfoFlags infoFlags,
                              CMSampleBufferRef sb) {
    (void)outputCallbackRefCon;
    (void)infoFlags;

    FrameCtx *f = (FrameCtx *)sourceFrameRefCon;
    if (!f) return;

    if (status != noErr || !sb || !CMSampleBufferDataIsReady(sb)) {
        dispatch_semaphore_signal(f->sem);
        return;
    }

    bool key = false;
    CFArrayRef atts = CMSampleBufferGetSampleAttachmentsArray(sb, false);
    if (atts && CFArrayGetCount(atts) > 0) {
        CFDictionaryRef a = (CFDictionaryRef)CFArrayGetValueAtIndex(atts, 0);
        key = !CFDictionaryContainsKey(a, kCMSampleAttachmentKey_NotSync);
    }
    f->key = key;

    CMFormatDescriptionRef fmt = CMSampleBufferGetFormatDescription(sb);
    if (key && fmt) {
        const uint8_t *sps = NULL, *pps = NULL;
        size_t spsSz = 0, ppsSz = 0;
        if (CMVideoFormatDescriptionGetH264ParameterSetAtIndex(fmt, 0, &sps, &spsSz, NULL, NULL) == noErr &&
            CMVideoFormatDescriptionGetH264ParameterSetAtIndex(fmt, 1, &pps, &ppsSz, NULL, NULL) == noErr) {
            appendAnnexBHeaderToCF(f->data);
            CFDataAppendBytes(f->data, sps, (CFIndex)spsSz);
            appendAnnexBHeaderToCF(f->data);
            CFDataAppendBytes(f->data, pps, (CFIndex)ppsSz);
        }
    }

    CMBlockBufferRef bb = CMSampleBufferGetDataBuffer(sb);
    size_t totalLen = 0;
    char *ptr = NULL;

    if (bb && CMBlockBufferGetDataPointer(bb, 0, NULL, &totalLen, &ptr) == noErr) {
        size_t off = 0;
        while (off + 4 <= totalLen) {
            uint32_t nalLen = 0;
            memcpy(&nalLen, ptr + off, 4);
            nalLen = CFSwapInt32BigToHost(nalLen);
            off += 4;
            if (off + nalLen > totalLen) break;

            appendAnnexBHeaderToCF(f->data);
            CFDataAppendBytes(f->data, (const UInt8 *)(ptr + off), (CFIndex)nalLen);
            off += nalLen;
        }
    }

    f->encodeDoneUs = zx_now_us();
    dispatch_semaphore_signal(f->sem);
}

