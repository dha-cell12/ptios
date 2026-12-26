#include "../shared/TLinkProjectDiagnostics.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <thread>
#include <vector>
using namespace TLinkProjectDiagnostics;
static const char *root="/var/mobile/Library/TLinkauto/scripts/";
static std::string xml(const std::string &body){
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\"><dict>"+body+"</dict></plist>";
}
static std::string item(const char *key,const std::string &value){return std::string("<key>")+key+"</key>"+value;}
static void selectionCases(){
    Selection s;assert(selected(std::string(root)+"Group/Example.tl",s)&&s.parts.size()==2&&s.parts.back()=="Example.tl");
    assert(selected(u8"/private/var/mobile/Library/TLinkauto/scripts/Nhom/Vi\u1ec7t.TL",s)&&s.parts.size()==2);
    const auto saved=s.parts;
    for(const char *bad:{"/var/mobile/Library/TLinkauto/scriptsEvil/Example.tl","/var/mobile/Library/TLinkauto/scripts/","/var/mobile/Library/TLinkauto/scripts/../Example.tl",
        "/var/mobile/Library/TLinkauto/scripts/./Example.tl","/var/mobile/Library/TLinkauto/scripts//Example.tl","/var/mobile/Library/TLinkauto/scripts/Example.tl/",
        "/var/mobile/Library/TLinkauto/scripts/.hidden/Example.tl","/var/mobile/Library/TLinkauto/scripts/One.tl/Nested.tl","/var/mobile/Library/TLinkauto/scripts/foo:bar.tl",
        "/var/mobile/Library/TLinkauto/scripts/foo\\bar.tl","/var/mobile/Library/TLinkauto/scripts/foo.js","/tmp/Example.tl","Example.tl"})
        assert(!selected(bad,s)&&s.parts==saved);
    assert(!selected(std::string(root)+std::string(260,'a')+".tl",s)&&s.parts==saved);
    assert(!selected(std::string(root)+"a/b/c/d/e/f/g/h/i.tl",s));
    assert(!selected(std::string(root)+std::string("a\0b.tl",6),s)&&s.parts==saved);
    assert(!selected(std::string(root)+std::string("\xc0\xaf",2)+".tl",s)&&s.parts==saved);
    Selection forged;forged.parts={"..","bad.tl"};assert(!validSelection(forged));
}
static void plistCases(){
    auto p=parsePlist(xml(item("Entry","<string>main.js</string>")+item("FrontApp","<string>com.private.app</string>")+item("Orientation","<string>1</string>")));
    assert(p.state==PlistState::Parsed&&p.entry==Field::Valid&&p.entryKind==EntryKind::MainJS&&p.orientation==Field::Valid&&p.orientationCode==1);
    p=parsePlist(xml(item("Entry","<string>210102110339.raw</string>")+item("Orientation","<integer>4</integer>")));
    assert(p.state==PlistState::Parsed&&p.entryKind==EntryKind::RawRecording&&p.orientationCode==4);
    p=parsePlist(xml(item("Entry",u8"<string>lib/Vi\u1ec7t&amp;Name.JS</string>")));
    assert(p.state==PlistState::Parsed&&p.entryKind==EntryKind::JavaScript&&p.orientation==Field::Missing);
    p=parsePlist(xml(item("Entry","<string>legacy.lua</string>")));assert(p.entry==Field::Valid&&p.entryKind==EntryKind::Other);
    for(const char *bad:{"<string/>","<string>/outside.js</string>","<string>../outside.js</string>","<string>a//b.js</string>","<integer>17</integer>","<true/>"})
        {p=parsePlist(xml(item("Entry",bad)));assert(p.state==PlistState::Parsed&&p.entry==Field::Invalid&&p.entryKind==EntryKind::Unknown);}
    for(const char *bad:{"<string>0</string>","<string>5</string>","<string>01</string>","<string>-1</string>","<string>1.0</string>","<integer>0</integer>","<false/>"})
        {p=parsePlist(xml(item("Orientation",bad)));assert(p.state==PlistState::Parsed&&p.orientation==Field::Invalid&&!p.orientationCode);}
    p=parsePlist(xml(""));assert(p.state==PlistState::Parsed&&p.entry==Field::Missing&&p.orientation==Field::Missing);
    p=parsePlist(xml(item("Entry","<string>main.js</string>")+item("Entry","<string>other.js</string>")));assert(p.state==PlistState::Invalid&&p.entry==Field::Missing);
    p=parsePlist(xml(item("Entry","<string>&evil;</string>")));assert(p.state==PlistState::Invalid);
    p=parsePlist(xml(item("Other","<integer>not_integer</integer>")));assert(p.state==PlistState::Invalid);
    p=parsePlist(xml(item("Entry","<array><string>x</string></array>")));assert(p.state==PlistState::Unsupported);
    assert(parsePlist("<!DOCTYPE plist [<!ENTITY e SYSTEM 'file:///private/secret'>]><plist version=\"1.0\"><dict/></plist>").state==PlistState::Unsupported);
    assert(parsePlist("bplist00anything").state==PlistState::Unsupported);
    assert(parsePlist(xml("")+"trailing").state==PlistState::Invalid);
    assert(parsePlist(xml(item("Entry","<string>]]></string>"))).state==PlistState::Invalid);
    assert(parsePlist(xml(item("Entry",std::string("<string>\xff</string>")))).state==PlistState::Invalid);
    assert(parsePlist(xml(item("Other",std::string("<string>\xef\xbf\xbe</string>")))).state==PlistState::Invalid);
    assert(parsePlist(xml(item("Other","<string>"+std::string(1025,'x')+"</string>"))).state==PlistState::Invalid);
    assert(parsePlist(std::string(MaxPlistBytes+1,'x')).state==PlistState::TooLarge);
    std::string many;for(unsigned n=0;n<33;++n)many+=item(std::to_string(n).c_str(),"<true/>");
    assert(parsePlist(xml(many)).state==PlistState::Invalid);
    std::mt19937 random(0x4d3162);
    for(unsigned n=0;n<100000;++n){
        std::string bytes;for(unsigned i=0;i<n%96;++i)bytes.push_back(static_cast<char>(random()%256));
        p=parsePlist(bytes);if(p.state!=PlistState::Parsed)assert(p.entry==Field::Missing&&p.orientation==Field::Missing&&!p.orientationCode);
        Selection f;if(selected(std::string(root)+bytes,f))assert(validSelection(f));
    }
}
int main(){
    selectionCases();plistCases();
    Counts c;for(size_t n=0;n<MaxEntries;++n)assert(c.admit());assert(!c.admit()&&c.entryLimit&&c.visited==MaxEntries);
    Counts b;b.file(MaxLogicalBytes);assert(b.logicalBytes==MaxLogicalBytes&&!b.byteLimit);b.file(UINT64_MAX);assert(b.logicalBytes==MaxLogicalBytes&&b.byteLimit&&b.partial());
    {Admission first,second,third;assert(first&&second&&!third&&active()==2);}
    assert(!active());
    std::vector<std::thread> workers;for(unsigned k=0;k<8;++k)workers.emplace_back([]{
        for(unsigned n=0;n<10000;++n){Admission a;assert(active()<=2);}
    });
    for(auto &w:workers){w.join();}
    assert(!active());
    puts("M1b portable passed: fixed .tl selection and strict XML fields, invalid/unsupported/fuzz inputs, aggregate caps, 80k admission attempts, zero final admissions.");
}
