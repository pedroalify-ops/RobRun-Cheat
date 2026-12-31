#include <cstring>
#include <chrono>
#include "platform.hpp"
#include "overlay.hpp"
#include "review.hpp"
#include "rr/drvmap.hpp"
#ifdef XYZ_TELEMETRY
#include "telemetry.hpp"
#endif
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
namespace desktop {



static std::filesystem::path tempLogPath(const wchar_t* name){
    wchar_t tmp[MAX_PATH]{};
    if(!GetTempPathW(MAX_PATH,tmp))return {};
    return std::filesystem::path(tmp)/name;
}
static void startupLog(const std::string& line){
    auto path=tempLogPath(L"wlog.tmp");
    if(path.empty())return;
    std::ofstream out(path,std::ios::app);out<<line<<"\n";
}
static std::string readTail(const std::filesystem::path& path){
    std::ifstream in(path,std::ios::binary);if(!in)return {};
    std::string text((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
    return text;
}
static void errorBox(const std::wstring& text){
    MessageBoxW(nullptr,text.c_str(),L"Erro",MB_OK|MB_ICONERROR|MB_TOPMOST|MB_SETFOREGROUND);
}
static int start(HINSTANCE instance,const char* cmd) {
#ifdef XYZ_TELEMETRY
    if(cmd&&std::strcmp(cmd,"--telemetry-verify")==0){
        std::string result=telemetry::runOnce();
        return (result=="http-204"||result=="http-200")?0:9;
    }
#endif
    if(std::strcmp(cmd,"--inspect-camera-readonly")==0){
        
        std::wstring transportStatus;g_driver.openDevice(transportStatus);
        Engine source;for(int i=0;i<25;i++){source.read(1920,1080,69.5f,0,false,true,false,false);if(i<24)Sleep(90);}
        std::ofstream out("camera-readonly.json");out<<source.inspectCamera().dump(2);
        return source.processId()?0:2;
    }
    bool profileCapture=std::strcmp(cmd,"--snapshots-discord")==0;
    bool snapshots=profileCapture||std::strcmp(cmd,"--snapshots")==0;
    bool verify=std::strcmp(cmd,"--test")==0;
    bool smoke=std::strcmp(cmd,"--smoke")==0;
    bool liveCheck=std::strcmp(cmd,"--live-check")==0;
    bool migrate=std::strcmp(cmd,"--migrate")==0;
    bool offline=snapshots||verify||liveCheck||migrate;
    if(std::strcmp(cmd,"--discord")==0){
        DiscordIdentity identity;identity.pollOnce();auto v=identity.get();
        nlohmann::json result={{"connected",!v.id.empty()},{"display_name",v.name},{"avatar_bytes",v.png.size()}};
        std::ofstream file("discord-test.json");file<<result.dump(2);
        return v.id.empty()?61:0;
    }
    Renderer renderer;
    if(!renderer.init(offline))return 2;
    IMGUI_CHECKVERSION();ImGui::CreateContext();
    ImGui::GetIO().IniFilename=nullptr;ImGui::GetIO().LogFilename=nullptr;
    ImGui::GetIO().ConfigFlags|=ImGuiConfigFlags_NoMouseCursorChange;
    ImGui::GetStyle().AntiAliasedLines=true;
    ImGui::GetStyle().AntiAliasedFill=true;
    xyz::Resources assets;
    if(!renderer.load(assets)){ImGui::DestroyContext();return 3;}
    if(!ImGui_ImplDX11_Init(renderer.device.ptr,renderer.context.ptr)) {ImGui::DestroyContext();return 4;}
    if(!ImGui_ImplDX11_CreateDeviceObjects()){
        ImGui_ImplDX11_Shutdown();ImGui::DestroyContext();return 5;
    }
    if(!offline)ImGui::GetIO().ConfigFlags&=~ImGuiConfigFlags_NoMouseCursorChange;
    xyz::Panel app(assets);
    app.directory(rootPath()/"rr-profiles");
    if(profileCapture){
        DiscordIdentity identity;identity.pollOnce();auto info=identity.get();
        ImTextureID picture=0;
        if(!info.png.empty()&&renderer.decodeBytes({info.png.data(),DWORD(info.png.size())},renderer.avatar))
            picture=ImTextureID(uintptr_t(renderer.avatar.ptr));
        app.profile(info.name,picture);
    }
    int code=0;
    if(migrate){code=importLegacy(app,rootPath()/"rreye.ini",1080)?0:88;if(code==0)app.save((rootPath()/"rreye-xyz.json").string().c_str());}
    else if(liveCheck)code=review::liveCheck(renderer,app);
    else if(snapshots)code=review::snapshots(renderer,app);
    else if(verify)code=review::test(renderer,app);
    else code=liveWindow(renderer,app,instance,smoke);
    if(smoke) {
        auto f=std::fopen("window-test.txt","wb");
        if(f){std::fprintf(f,"result=%d device=%s present=%s\n",code,renderer.software?"WARP":"hardware",renderer.swap?"DirectComposition":"layered");std::fclose(f);}
    }
    ImGui_ImplDX11_Shutdown();ImGui::DestroyContext();
    return code;
}
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR cmd,int) {
    
    
    char trimmed[512];std::size_t tn=cmd?std::strlen(cmd):0;
    while(tn&&(cmd[tn-1]==' '||cmd[tn-1]=='\t'))--tn;
    if(tn>=sizeof(trimmed))tn=sizeof(trimmed)-1;
    if(cmd){std::memcpy(trimmed,cmd,tn);}trimmed[tn]='\0';cmd=trimmed;
    
    if(cmd&&std::strncmp(cmd,"--rr-worker",11)==0&&(cmd[11]=='\0'||cmd[11]==' '))return rr::worker_main(cmd);
    if(std::strcmp(cmd,"--rr-map")==0){
        std::wstring report;bool ok=rr::bootstrap(report);
        std::string text=std::string(ok?"OK":"FAIL")+"\n"+utf8(report)+"\n";
        std::ofstream log(rootPath()/"rr-map.log");log<<text;
        auto temp=desktop::tempLogPath(L"wupd-map.tmp");
        if(!temp.empty()){std::ofstream t(temp);t<<text;}
        desktop::startupLog(text);
        return ok?0:1;
    }
    if(std::strcmp(cmd,"--rr-selftest")==0){
        std::wstring report;bool ok=rr::self_test(report);
        std::ofstream log(rootPath()/"rr-selftest.log");log<<(ok?"OK":"FAIL")<<"\n"<<utf8(report);
        return ok?0:1;
    }
    if(std::strcmp(cmd,"--rr-probe")==0){
        std::ofstream log(rootPath()/"rr-probe.log");
        std::wstring boot;bool mapped=rr::bootstrap(boot);
        std::wstring path=mapped?L"\\\\.\\"+rr::device_name():std::wstring();
        HANDLE d=(mapped&&!path.empty())?CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr):INVALID_HANDLE_VALUE;
        DWORD oerr=GetLastError();
        log<<"mapped="<<mapped<<" open="<<(d!=INVALID_HANDLE_VALUE)<<" err="<<oerr<<"\n";
        if(d!=INVALID_HANDLE_VALUE){
            struct Req{uint32_t pid;uint32_t size;uint64_t addr;};
            for(DWORD code: {0x00220001u,0x00220000u}){
                uint64_t arr[4]={0x1111111111111111ull,0x2222222222222222ull,0x3333333333333333ull,0x4444444444444444ull};
                uint64_t out[4]={0,0,0,0};DWORD ret=0;
                Req rq{GetCurrentProcessId(),32,reinterpret_cast<uint64_t>(arr)};
                SetLastError(0xDEAD);
                BOOL ok=DeviceIoControl(d,code,&rq,sizeof(rq),out,sizeof(out),&ret,nullptr);
                log<<"READ code="<<std::hex<<code<<std::dec<<" ok="<<ok<<" err="<<GetLastError()<<" ret="<<ret
                   <<" out="<<std::hex<<out[0]<<" "<<out[1]<<" "<<out[2]<<" "<<out[3]<<std::dec<<"\n";
            }
            for(DWORD code: {0x00220003u,0x00220008u}){
                uint32_t pid=GetCurrentProcessId();uint64_t peb=0;DWORD ret=0;
                SetLastError(0xDEAD);
                BOOL ok=DeviceIoControl(d,code,&pid,sizeof(pid),&peb,sizeof(peb),&ret,nullptr);
                log<<"PEB code="<<std::hex<<code<<std::dec<<" ok="<<ok<<" err="<<GetLastError()<<" ret="<<ret
                   <<" peb="<<std::hex<<peb<<std::dec<<"\n";
            }
            for(DWORD code: {0x00220002u,0x00220004u}){
                uint64_t target=0,val=0xAABBCCDDEEFF0011ull;DWORD ret=0;
                struct {Req r;uint64_t v;} in{{GetCurrentProcessId(),8,reinterpret_cast<uint64_t>(&target)},val};
                SetLastError(0xDEAD);
                BOOL ok=DeviceIoControl(d,code,&in,sizeof(in),nullptr,0,&ret,nullptr);
                log<<"WRITE code="<<std::hex<<code<<std::dec<<" ok="<<ok<<" err="<<GetLastError()<<" ret="<<ret
                   <<" target="<<std::hex<<target<<std::dec<<" expect="<<std::hex<<val<<std::dec<<"\n";
            }
            CloseHandle(d);
        }
        return 0;
    }
#ifdef XYZ_TELEMETRY
    
    if(*cmd=='\0') telemetry::sendStartupAsync();
#endif
    desktop::startupLog(std::string("start cmd=")+(cmd?cmd:"")+" pid="+std::to_string(GetCurrentProcessId()));
    
    HANDLE single=nullptr;
    if(!*cmd){
        single=CreateMutexW(nullptr,FALSE,L"Local\\{4E9B2C7A-8D31-4F6E-B2A5-9C0D7E1F3A64}");
        if(single&&GetLastError()==ERROR_ALREADY_EXISTS){
            desktop::startupLog("startup=blocked reason=already-running");
#ifdef XYZ_TELEMETRY
            telemetry::waitStartup(15000);
#endif
            MessageBoxW(nullptr,
                L"Este aplicativo já está aberto nesta sessão do Windows.\n\n"
                L"Se você não está vendo a janela, uma instância antiga ficou rodando em segundo plano.\n"
                L"Abra o Gerenciador de Tarefas, encerre o processo antigo e abra este exe de novo.",
                L"Aviso",MB_OK|MB_ICONWARNING|MB_TOPMOST|MB_SETFOREGROUND);
            CloseHandle(single);return 0;}
    }
    auto result=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(FAILED(result))return 1;
    int rc=0;
    try {rc=desktop::start(instance,cmd);}
    catch(const std::exception& e){rc=70;std::ofstream log("error.log");log<<e.what();}
    CoUninitialize();
    if(rc) {
        char err[768];std::snprintf(err,sizeof(err),"Erro | %d (0x%08lX)\n%s",rc,
            static_cast<unsigned long>(desktop::lastResult),desktop::lastStep);
        desktop::startupLog(std::string("exit rc=")+std::to_string(rc)+" step="+desktop::lastStep);
        if(!*cmd)desktop::errorBox(L"Falha ao iniciar a interface:\n\n"+utf16(std::string(err))+
            L"\n\nDetalhes em %TEMP%\\wlog.tmp");
        else if(auto log=std::fopen("preview-error.txt","wb")){std::fputs(err,log);std::fclose(log);}
    }
    if(single)CloseHandle(single);
    return rc;
}
