#include "../shared/jsruntime/TLinkJSExamplesImportPolicy.h"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>
using namespace TLinkJSSDK::ExamplesImport;
int main(){
    assert(validInventory());
    size_t count=0;const auto *table=rows(count);
    assert(count==FileCount&&FileCount==121&&BundleCount==45&&AutoBundleCount==10);
    assert(validDigest(InventorySHA256));
    assert(std::strcmp(DestinationName,"SDK v2 Examples")==0);
    size_t total=0;
    for(size_t n=0;n<count;++n){
        assert(validRelative(table[n].path)&&validDigest(table[n].sha256));
        total+=table[n].bytes;
    }assert(total<=MaxSuiteBytes);
    for(const char *path:{"","main.js","/A.tl/main.js","../A.tl/main.js","A.tl/../main.js",
        "A.tl/.hidden","A.tl/a//b","A.tl/a/","A.tl","A.tl/a/b/c","A.tl/a\\b","A.tl/a:b",
        "A.TL/main.js","A.tl/a b","A.tl/\n","A.tl/%2e","x.txt/main.js","README.md/anything"}){
        assert(!validRelative(path));
    }
    // The read-only StorageList example uses flat managed fixtures; do not
    // relax the canonical import depth to package an arbitrary nested tree.
    assert(validRelative("StorageList.tl/storage/beta.txt"));
    assert(!validRelative("StorageList.tl/storage/nested/beta.txt"));
    assert(!validRelative(nullptr));assert(!validDigest(nullptr));assert(!validDigest("short"));
    assert(!validRelative(("A.tl/"+std::string(65,'a')).c_str()));
    assert(validRelative(("A.tl/"+std::string(64,'a')).c_str()));
    auto copied=std::vector<Row>(table,table+count);
    auto fails=[&](Row change){auto bad=copied;bad[0]=change;return !validateRows(bad.data(),bad.size(),BundleCount);};
    assert(fails({"../AppInfo.tl/bundle.json",table[0].bytes,table[0].sha256}));
    assert(fails({table[0].path,0,table[0].sha256}));
    assert(fails({table[0].path,MaxFileBytes+1,table[0].sha256}));
    assert(fails({table[0].path,table[0].bytes,"g"}));
    auto bad=copied;bad[0]=bad[1];assert(!validateRows(bad.data(),bad.size(),BundleCount));
    bad=copied;std::swap(bad[0],bad[1]);assert(!validateRows(bad.data(),bad.size(),BundleCount));
    for(const char *missing:{"README.md","AppInfo.tl/main.js","AppInfo.tl/manifest.json"}){
        bad.clear();for(const auto &row:copied)if(std::strcmp(row.path,missing)!=0)bad.push_back(row);
        assert(!validateRows(bad.data(),bad.size(),BundleCount));
    }
    assert(!validateRows(table,count,BundleCount+1));
    const std::string uid="01234567-89AB-cdef-AB12-3456789abcde";
    const std::string base="/private/var/containers/Bundle/Application/";
    const std::string alias="/var/containers/Bundle/Application/";
    const std::string expected=base+uid+"/StreamControl.app/Examples-JavaScript-v2";
    std::string value;
    assert(trollSource(base+uid+"/StreamControl.app",value)&&value==expected);
    assert(trollSource(alias+uid+"/StreamControl.app",value)&&value==expected);
    for(const std::string &path:std::vector<std::string>{
        "", "/Applications/StreamControl.app", "/private/var/mobile/Containers/Bundle/Application/"+uid+"/StreamControl.app",
        base+"../StreamControl.app", base+uid+"/../StreamControl.app", base+uid+"/Other.app",base+uid+"/StreamControl.app/",
        base+"G1234567-89AB-cdef-AB12-3456789abcde/StreamControl.app",
        base+"0123456789AB-cdef-AB12-3456789abcde/StreamControl.app",
        base+uid+"/StreamControl.app"+std::string(1,'\0')}){
        value="sentinel";assert(!trollSource(path,value)&&value=="sentinel");
    }
    assert(std::strcmp(name(Code::OutcomeUncertain),"outcome_uncertain")==0);
    assert(std::strcmp(name(Code::DestinationExists),"destination_exists")==0);
    std::cout<<"SDK v2 example import inventory/path policy PASS (portable; no filesystem publication)."<<std::endl;
}
