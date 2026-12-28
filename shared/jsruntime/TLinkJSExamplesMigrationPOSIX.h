#pragma once
#include "TLinkJSExamplesImportPOSIX.h"
#include "TLinkJSRetiredExamplesInventory.h"

namespace TLinkJSSDK { namespace ExamplesMigration {
using namespace ExamplesImport;
using namespace ExamplesImport::POSIX;
struct MigrationResult {
    Code code=Code::IOError;
    size_t removed=0,preserved=0;
    bool alreadyInstalled=false,cleanupPending=false;
};
struct LegacySnapshot {
    Dir directory;
    std::map<std::string,struct stat> files;
};
using LegacyFiles=std::map<std::string,std::vector<const RetiredFile*>>;
inline LegacyFiles legacyInventory(){
    size_t count=0;const auto *rows=retiredFiles(count);LegacyFiles result;
    for(size_t i=0;i<count;++i)result[rows[i].bundle].push_back(rows+i);
    return result;
}
inline bool snapshotLegacy(int parent,const std::string&bundle,const std::vector<const RetiredFile*>&files,
    LegacySnapshot&out,uid_t owner,dev_t device,const Stop&stop,const Hash&hash){
    if(stopped(stop)||!exactNamedDir(parent,bundle,out.directory)||out.directory.state.st_dev!=device||
       out.directory.state.st_uid!=owner||(out.directory.state.st_mode&S_IWOTH))return false;
    std::set<std::string> expected,actual;
    for(const auto *f:files)expected.insert(f->file);
    if(!list(out.directory.fd.get(),actual)||actual!=expected)return false;
    for(const auto *f:files){
        const Row row{f->file,f->bytes,f->sha256};Entry entry;entry.row=&row;struct stat state{};
        if(!readExact(out.directory.fd.get(),f->file,state,out.directory.state,entry,stop,hash,true)||state.st_uid!=owner)return false;
        out.files.emplace(f->file,state);
    }
    return true;
}
inline bool joinedLegacy(const Chain&scripts,int parent,const std::string&name,const LegacySnapshot&snapshot,const Stop&stop){
    if(!scripts.verify(stop))return false;
    struct stat held{},entry{};
    if(fstat(snapshot.directory.fd.get(),&held)||!stamp(held,snapshot.directory.state)||
       !named(parent,name,entry)||!stamp(entry,held))return false;
    std::set<std::string> expected,actual;
    for(const auto&f:snapshot.files){
        expected.insert(f.first);
        if(!named(snapshot.directory.fd.get(),f.first,entry)||!stamp(entry,f.second))return false;
    }
    return list(snapshot.directory.fd.get(),actual)&&expected==actual&&!stopped(stop);
}
inline bool installedSuite(const std::string&path,const Stop&stop,const Hash&hash){
    Chain chain;Inventory inventory;Tree tree;
    return chain.open(path,stop)&&inventory.load()&&sourceTree(chain,inventory,tree,stop,hash)&&
        verifySource(chain,inventory,tree,stop);
}
// The installer is the only automatic caller. Publish all v2 bytes first;
// only then remove untouched, exact-hash historical bundles from examples/.
inline MigrationResult installAndRetire(const std::string&source,const std::string&destination,
    uid_t owner,gid_t group,const Stop&stop,const Hash&hash){
    MigrationResult result;
    auto imported=importSuite(source,destination,owner,group,stop,hash);
    result.code=imported.code;result.cleanupPending=imported.cleanupPending;
    if(imported.code==Code::DestinationExists){
        if(!installedSuite(source,stop,hash)||!installedSuite(destination+"/"+DestinationName,stop,hash))return result;
        result.alreadyInstalled=true;result.code=Code::OK;
    }else if(imported.code!=Code::OK)return result;
    Chain scripts;
    if(!scripts.open(destination,stop)||!scripts.managed(owner,group)){result.code=Code::ContextChanged;return result;}
    struct stat old{};
    if(!named(scripts.fd(),"examples",old)){
        if(errno!=ENOENT)result.code=Code::IOError;
        return result;
    }
    Dir legacy;
    if(!exactNamedDir(scripts.fd(),"examples",legacy)||legacy.state.st_dev!=scripts.leaf().st_dev||legacy.state.st_uid!=owner||
       (legacy.state.st_mode&S_IWOTH)||((legacy.state.st_mode&S_IWGRP)&&legacy.state.st_gid!=group)){
        result.code=Code::ContextChanged;return result;
    }
    const auto parentJoined=[&]{
        struct stat state{};
        return scripts.verify(stop)&&named(scripts.fd(),"examples",state)&&same(state,legacy.state)&&
            state.st_uid==owner&&state.st_mode==legacy.state.st_mode;
    };
    for(const auto&bundle:legacyInventory()){
        if(stopped(stop)||!parentJoined()){result.code=Code::ContextChanged;break;}
        struct stat existing{};
        if(!named(legacy.fd.get(),bundle.first,existing)){if(errno!=ENOENT){result.code=Code::IOError;break;}continue;}
        LegacySnapshot snapshot;
        if(!snapshotLegacy(legacy.fd.get(),bundle.first,bundle.second,snapshot,owner,scripts.leaf().st_dev,stop,hash)){
            ++result.preserved;continue;
        }
        if(!parentJoined()||!joinedLegacy(scripts,legacy.fd.get(),bundle.first,snapshot,stop)){
            result.code=Code::ContextChanged;break;
        }
#if defined(__APPLE__) && defined(RENAME_EXCL)
        // Isolate the verified bundle before unlinking any contents. Unknown
        // entries/edits after the snapshot leave this private quarantine intact.
        const std::string quarantine=".ptios-retired-v1-"+stageName();
        if(renameatx_np(legacy.fd.get(),bundle.first.c_str(),scripts.fd(),quarantine.c_str(),RENAME_EXCL)){
            result.code=Code::IOError;break;
        }
        result.cleanupPending=true;
        struct stat renamed{},entry{};
        if(fstat(snapshot.directory.fd.get(),&renamed)||!same(renamed,snapshot.directory.state)||
           !named(scripts.fd(),quarantine,entry)||!stamp(entry,renamed)){result.code=Code::ContextChanged;break;}
        snapshot.directory.state=renamed;
        if(!joinedLegacy(scripts,scripts.fd(),quarantine,snapshot,stop)){result.code=Code::ContextChanged;break;}
        bool removed=true;
        for(const auto&f:snapshot.files){
            if(!scripts.verify(stop)||!named(scripts.fd(),quarantine,entry)||!same(entry,renamed)||
               !named(snapshot.directory.fd.get(),f.first,entry)||!stamp(entry,f.second)||
               unlinkat(snapshot.directory.fd.get(),f.first.c_str(),0)){removed=false;break;}
        }
        if(!removed||!scripts.verify(stop)||!named(scripts.fd(),quarantine,entry)||!same(entry,renamed)||
           unlinkat(scripts.fd(),quarantine.c_str(),AT_REMOVEDIR)){result.code=Code::ContextChanged;break;}
        result.cleanupPending=false;++result.removed;
#else
        result.code=Code::Unsupported;break;
#endif
    }
    // Remove only an empty examples folder. Native RAW/user content remains.
    std::set<std::string> remaining;
    if(result.code==Code::OK&&parentJoined()&&list(legacy.fd.get(),remaining)&&remaining.empty()){
        if(unlinkat(scripts.fd(),"examples",AT_REMOVEDIR))result.code=Code::IOError;
    }
    return result;
}
}}
