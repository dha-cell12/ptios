// Stop-safe rollback of the exact adopted object, never a later reused ID.
bool TLinkReleaseDescribeFrame(uint32_t frameId,const std::shared_ptr<const void> &snapshot){
    __block bool oursOrMissing=true;
    TLinkNativeDispatchSync(zx_imageQueue(),^{
        auto found=gFrameStore.find(frameId);
        if(found!=gFrameStore.end()){
            if(found->second.get()==snapshot.get())gFrameStore.erase(found);
            else oursOrMissing=false;
        }
        zx_rearmFrameExpiryLocked();
    });
    return oursOrMissing;
}
