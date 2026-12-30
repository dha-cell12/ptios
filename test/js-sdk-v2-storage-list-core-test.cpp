#include "../shared/jsruntime/TLinkJSStorageListCore.h"
#include <cassert>
#include <cstdio>
namespace L=TLinkJSSDK::Storage::Listing;
static L::Stamp file(){
    L::Stamp s;s.device=1;s.inode=2;s.size=3;s.links=1;s.mode=4;s.mtimeSec=5;s.mtimeNs=6;
    s.ctimeSec=7;s.ctimeNs=8;s.kind=L::Kind::File;s.nonnegativeSize=true;return s;
}
int main(){
    const auto original=file();assert(L::same(original,original));
    auto changed=original;changed.inode++;assert(!L::same(original,changed));
    changed=original;changed.device++;assert(!L::same(original,changed));
    changed=original;changed.size++;assert(!L::same(original,changed));
    changed=original;changed.links++;assert(!changed.valid()&&!L::same(original,changed));
    changed=original;changed.mode++;assert(!L::same(original,changed));
    changed=original;changed.mtimeSec++;assert(!L::same(original,changed));
    changed=original;changed.mtimeNs++;assert(!L::same(original,changed));
    changed=original;changed.ctimeSec++;assert(!L::same(original,changed));
    changed=original;changed.ctimeNs++;assert(!L::same(original,changed));
    changed=original;changed.nonnegativeSize=false;assert(!changed.valid());
    changed=original;changed.inode=0;assert(!changed.valid());
    changed=original;changed.kind=L::Kind::Directory;changed.links=3;assert(changed.valid()&&!L::same(original,changed));
    changed.links=0;assert(!changed.valid());
    assert(L::validName("hello")&&L::validName(".hidden")&&L::validName("\xe4\xb8\xad\xe6\x96\x87"));
    assert(L::validName(std::string(255,'a'))&&!L::validName(std::string(256,'a')));
    for(const char *bad:{"",".","..","a/b","a\\b","a:b",".ptios-sdk-stage-AbC",".PTIOS-SDK-STAGE-a","a\n","\x7f",
        "\xc0\x80","\xc2\x80","\xe0\x80\x80","\xed\xa0\x80","\xf4\x90\x80\x80","\xf0\x9f","\x80"}){
        assert(!L::validName(bad));
    }
    assert(!L::validName(std::string("a\0b",3)));
    assert(L::byteLess("z","\xc3\xa9")&&L::byteLess("a","aa"));
    L::Entries rows;
    assert(rows.add({"z",original})==L::Add::Accepted);
    assert(rows.add({"a",original})==L::Add::Accepted);
    assert(rows.add({"\xc3\xa9",original})==L::Add::Accepted);
    assert(rows.add({"bad/escape",original})==L::Add::Invalid);
    assert(rows.sort()==L::Add::Accepted&&rows.rows()[0].name=="a"&&rows.rows()[1].name=="z");
    assert(rows.total()==3&&rows.returned(1)==1&&rows.truncated(1)&&rows.returned(3)==3&&!rows.truncated(3));
    assert(rows.add({"a",original})==L::Add::Accepted&&rows.sort()==L::Add::Duplicate);
    L::Entries bounded;
    for(size_t i=0;i<L::MaxEntries;++i)assert(bounded.add({std::to_string(i),original})==L::Add::Accepted);
    assert(bounded.add({"last",original})==L::Add::Limit&&bounded.total()==L::MaxEntries);
    assert(bounded.sort()==L::Add::Accepted&&bounded.returned(L::MaxLimit)==L::MaxLimit&&bounded.truncated(L::MaxLimit));
    puts("Storage list exact stamp/UTF8 bounds, reserved names, byte sorting, scan/return caps and duplicate refusal PASS.");
}
