// Run the production resolver against inert fixtures. Local game files are
// optional: map their PE sections read-only, with no executable permissions.
#include "../src/vehicle.cpp"
#include <chrono>
#include <iostream>
#include <string_view>

namespace {
using namespace vi_stance;
void check(bool ok,const char* why) { if(!ok)throw std::runtime_error(why); }

struct Mapping {
    void* view{};
    explicit Mapping(const wchar_t* path) {
        const auto file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        check(file!=INVALID_HANDLE_VALUE,"Cannot open local fixture");
        const auto mapping=CreateFileMappingW(file,nullptr,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,nullptr);
        CloseHandle(file);
        check(mapping!=nullptr,"Cannot map fixture as a non-executable image");
        view=MapViewOfFile(mapping,FILE_MAP_READ,0,0,0);
        CloseHandle(mapping);
        check(view!=nullptr,"Cannot read fixture");
    }
    ~Mapping(){UnmapViewOfFile(view);}
    std::uintptr_t base() const {return reinterpret_cast<std::uintptr_t>(view);}
};

void rejected_images(){
    struct FakeImage { IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{}; } fake;
    fake.dos.e_magic=IMAGE_DOS_SIGNATURE;
    fake.dos.e_lfanew=offsetof(FakeImage,nt);
    fake.nt.Signature=IMAGE_NT_SIGNATURE;
    fake.nt.FileHeader.Machine=IMAGE_FILE_MACHINE_AMD64;
    fake.nt.OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    const auto base=reinterpret_cast<std::uintptr_t>(&fake);
    for(const DWORD size:{classic_size,moonshot_size,tequila_size}){
        fake.nt.OptionalHeader.SizeOfImage=size;
        fake.nt.FileHeader.TimeDateStamp=0;
        check(image_kind(base)==GeometryBackend::Unsupported,"Wrong timestamp accepted");
        fake.nt.FileHeader.TimeDateStamp=title_timestamp;
        check(image_kind(base)==(size==classic_size?GeometryBackend::Classic:GeometryBackend::Native),
              "Known header misclassified");
        GameImage missing_code(base);
        for(unsigned n=0;n<10000;++n)
            check(missing_code.poll()==GeometryBackend::Unsupported && !missing_code.current(),
                  "A header without geometry guards allowed access");
    }
    fake.nt.OptionalHeader.SizeOfImage=tequila_size+4096;
    check(image_kind(base)==GeometryBackend::Unsupported,"Unverified native size accepted");
    check(GameImage(0).current()==0,"Empty image accepted");
}

void local_image(std::wstring_view mode,const wchar_t* path){
    if(mode==L"CLASSIC"){
        GameImage launcher(reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr)));
        check(!launcher.current(),"Unexpected game in test host");
        {
            Mapping mapped(path);
            check(image_kind(mapped.base())==GeometryBackend::Classic,"Unexpected classic header");
            for(unsigned n=0;n<1024 && launcher.poll()==GeometryBackend::Searching;++n){}
            check(launcher.current()==mapped.base(),"Classic image not discovered or guards failed");
            check(launcher.poll()==GeometryBackend::Classic,"Classic image not retained");
        }
        check(!launcher.current() && launcher.poll()==GeometryBackend::Searching,"Stale classic mapping retained");
        std::cout<<"Classic mapping, geometry guards and unload passed\n";
        return;
    }
    check(mode==L"TEQUILA" || mode==L"MOONSHOT","Expected CLASSIC, TEQUILA or MOONSHOT");
    Mapping mapped(path);
    check(image_kind(mapped.base())==GeometryBackend::Native,"Unexpected native header");
    GameImage title(mapped.base());
    check(title.poll()==GeometryBackend::Native && title.current()==mapped.base(),"Native geometry checks failed");
    const auto start=std::chrono::steady_clock::now();
    for(unsigned n=0;n<100000;++n)
        check(title.poll()==GeometryBackend::Native && title.current()==mapped.base(),"Native cache lost");
    const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    std::cout<<"Native geometry guards passed; 100000 cached lookups: "<<ms<<" ms\n";
}
}
int wmain(int argc,wchar_t** argv){
    try{
        rejected_images();
        if(argc==3)local_image(argv[1],argv[2]);
        else check(argc==1,"Expected a mode and local game file");
        std::cout<<"Unsupported image checks passed\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
