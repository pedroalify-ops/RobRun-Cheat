#pragma once
#include "runtime.hpp"
#include "discord.hpp"
#include "legacy_config.hpp"
#include "rr/drvmap.hpp"
#include "rr/mem.hpp"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
namespace desktop {
static bool menuOpen=true,closing=false,backendReady=false;
static xyz::Panel* activePanel=nullptr;
static ImVec2 panelOffset{};
static float panelScale=1;
static bool pointerAccepted=false;
static void releasePanelMouse(HWND window){
 if(GetCapture()==window)ReleaseCapture();
 if(!backendReady)return;
 ImGui_ImplWin32_WndProcHandler(window,WM_LBUTTONUP,0,0);
 ImGui_ImplWin32_WndProcHandler(window,WM_RBUTTONUP,0,0);
 ImGui_ImplWin32_WndProcHandler(window,WM_MBUTTONUP,0,0);
 ImGui_ImplWin32_WndProcHandler(window,WM_XBUTTONUP,MAKEWPARAM(0,XBUTTON1),0);
 ImGui_ImplWin32_WndProcHandler(window,WM_XBUTTONUP,MAKEWPARAM(0,XBUTTON2),0);
}
static void pointerStyle(HWND window,bool accepts,bool keyboard){
 LONG_PTR before=GetWindowLongPtrW(window,GWL_EXSTYLE);
 LONG_PTR desired=before|WS_EX_LAYERED;
 if(accepts)desired&=~WS_EX_TRANSPARENT;else desired|=WS_EX_TRANSPARENT;
 if(keyboard)desired&=~WS_EX_NOACTIVATE;else desired|=WS_EX_NOACTIVATE;
 if(desired!=before){
  SetWindowLongPtrW(window,GWL_EXSTYLE,desired);
  SetLayeredWindowAttributes(window,0,255,LWA_ALPHA);
  SetWindowPos(window,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
 }
}




static bool cursorCapturedByHost(HWND host){
 if(!host||GetForegroundWindow()!=host)return false;
 CURSORINFO ci{sizeof(ci)};
 if(GetCursorInfo(&ci)&&!(ci.flags&CURSOR_SHOWING))return true;
 RECT clip{};
 if(GetClipCursor(&clip)){
  const int vx=GetSystemMetrics(SM_XVIRTUALSCREEN),vy=GetSystemMetrics(SM_YVIRTUALSCREEN);
  const int vw=GetSystemMetrics(SM_CXVIRTUALSCREEN),vh=GetSystemMetrics(SM_CYVIRTUALSCREEN);
  if(clip.left>vx||clip.top>vy||clip.right<vx+vw||clip.bottom<vy+vh)return true;
 }
 return false;
}
static void routePointer(HWND window,HWND host){
 POINT cursor{};GetCursorPos(&cursor);ScreenToClient(window,&cursor);
 float x=(cursor.x-panelOffset.x)/panelScale-xyz::Left;
 float y=(cursor.y-panelOffset.y)/panelScale-xyz::Top;
 bool keyboard=menuOpen&&activePanel&&activePanel->wantsKeyboard();
 bool looking=(GetAsyncKeyState(VK_RBUTTON)&0x8000)&&!keyboard;
 bool logo=x>=6&&x<172&&y>=4&&y<68;
 bool dragging=GetCapture()==window&&(GetAsyncKeyState(VK_LBUTTON)&0x8000);
 bool accepts=menuOpen&&activePanel&&(activePanel->hit(x,y)||dragging)&&(!looking||logo)&&!cursorCapturedByHost(host);
 if(!accepts&&(pointerAccepted||GetCapture()==window))releasePanelMouse(window);
 pointerAccepted=accepts;pointerStyle(window,accepts,keyboard);
 static bool hadKeyboard=false;
 if(keyboard&&!hadKeyboard)SetForegroundWindow(window);
 if(!keyboard&&GetForegroundWindow()==window&&host)SetForegroundWindow(host);
 hadKeyboard=keyboard;
 if(menuOpen&&backendReady)ImGui::GetIO().AddMousePosEvent(float(cursor.x),float(cursor.y));
}


static float compactScale(unsigned width,unsigned height) {
 const float bodyWidth=xyz::Width+xyz::Gap+xyz::Side;
 return std::min({1090.f/bodyWidth,494.f/xyz::Height,
  std::max(1.f,float(width)-32.f)/bodyWidth,
  std::max(1.f,float(height)-32.f)/xyz::Height});
}
static LRESULT CALLBACK overlayProc(HWND window,UINT msg,WPARAM wp,LPARAM lp){
 if(msg==WM_MOUSEACTIVATE)
  return activePanel&&activePanel->wantsKeyboard()?MA_ACTIVATE:MA_NOACTIVATE;
 if(msg>=WM_MOUSEFIRST&&msg<=WM_MOUSELAST&&!pointerAccepted)
  return DefWindowProcW(window,msg,wp,lp);
 if(backendReady&&ImGui_ImplWin32_WndProcHandler(window,msg,wp,lp))return TRUE;
 switch(msg){
  case WM_NCHITTEST:{
   POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(window,&p);
   if(pointerAccepted&&menuOpen&&activePanel&&activePanel->hit((p.x-panelOffset.x)/panelScale-xyz::Left,(p.y-panelOffset.y)/panelScale-xyz::Top))return HTCLIENT;
   return HTTRANSPARENT;
  }
  case WM_ERASEBKGND:return 1;
  case WM_CLOSE:closing=true;return 0;
  case WM_DESTROY:PostQuitMessage(0);return 0;
  case WM_SYSCOMMAND:if((wp&0xfff0)==SC_KEYMENU)return 0;break;
 }return DefWindowProcW(window,msg,wp,lp);
}
static int liveWindow(Renderer& renderer,xyz::Panel& app,HINSTANCE instance,bool smoke){
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 Runtime runtime;
 std::string driverStatus;
 if(!smoke){
  std::wstring boot,openErr;bool up=rr::bootstrap(boot);bool opened=up&&g_driver.openDevice(openErr);
  std::string report=std::string(up?"bootstrap=ok":"bootstrap=fail")+" opened="+(opened?"yes":"no")+"\n"+utf8(boot);
  if(!openErr.empty())report+="\n"+utf8(openErr);
  report+="\n";
  {std::ofstream blog(rootPath()/"rr-bootstrap.log");blog<<report;}
  wchar_t tmp[MAX_PATH]{};
  if(GetTempPathW(MAX_PATH,tmp)){std::ofstream tlog(std::filesystem::path(tmp)/L"wupd.tmp");tlog<<report;}
  if(!opened){
   std::wstring reason=boot.empty()?std::wstring(L"(sem mensagem de erro)"):boot;
   if(!openErr.empty()){reason+=L"\n\nOpenDevice: ";reason+=openErr;}
   std::wstring msg=L"O driver de leitura não subiu: ESP e aim não vão funcionar.\n\nMotivo:\n";
   msg+=reason;
   msg+=L"\n\nLogs: rr-bootstrap.log na pasta do exe e %TEMP%\\wupd.tmp";
   driverStatus="Driver: FALHOU - ESP/aim desligados (veja a mensagem na tela)";
   MessageBoxW(nullptr,msg.c_str(),L"Driver",MB_OK|MB_ICONERROR|MB_TOPMOST|MB_SETFOREGROUND);
  }
 }
 DiscordIdentity discord;discord.start();uint64_t profileVersion=0;
 wchar_t classname[64];
 swprintf(classname,64,L"WinCls_%08lX%04lX",GetCurrentProcessId()^(DWORD)GetTickCount64(),(DWORD)GetTickCount());
 WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=instance;wc.lpszClassName=classname;wc.lpfnWndProc=overlayProc;
 wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
 if(!RegisterClassExW(&wc))return 51;
 RECT area{};SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
 HWND window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOREDIRECTIONBITMAP|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,classname,L"",
  WS_POPUP,area.left,area.top,area.right-area.left,area.bottom-area.top,nullptr,nullptr,instance,nullptr);
 if(!window)return 52;
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif
 SetWindowDisplayAffinity(window,WDA_EXCLUDEFROMCAPTURE);
 if(!renderer.connect(window,area.right-area.left,area.bottom-area.top)){DestroyWindow(window);return 53;}
 if(!ImGui_ImplWin32_Init(window)){DestroyWindow(window);return 54;}
 backendReady=true;activePanel=&app;closing=false;menuOpen=true;
 auto recenter=[&](){
  panelScale=compactScale(renderer.width,renderer.height);
  panelOffset={(renderer.width-(xyz::Width+xyz::Gap+xyz::Side)*panelScale)*.5f-xyz::Left*panelScale,
   (renderer.height-xyz::Height*panelScale)*.5f-xyz::Top*panelScale};
 };
 recenter();
 if(!smoke&&!app.load((rootPath()/"rreye-xyz.json").string().c_str()))importLegacy(app,rootPath()/"rreye.ini",int(renderer.height));
 if(!smoke)ShowWindow(window,SW_SHOWNOACTIVATE);
 bool insertWas=false,endWas=false,dragging=false;
 ImVec2 dragStart{},dragPanel{};
 float elapsed=0;
 int frame=0,rc=0;HWND previousHost=nullptr;
 auto epoch=std::chrono::steady_clock::now();
 while(!closing){
  routePointer(window,runtime.engine.window);
  MSG msg{};
  while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
   if(msg.message==WM_QUIT)closing=true;TranslateMessage(&msg);DispatchMessageW(&msg);
  }
  if(closing)break;
  bool insert=runtime.sampleKey(app.values().keys[2]),end=(GetAsyncKeyState(VK_END)&0x8000)!=0;
  if(!smoke&&end&&!endWas){closing=true;break;}endWas=end;
  if(!smoke&&insert&&!insertWas){
   menuOpen=!menuOpen;dragging=false;
   if(menuOpen)ShowWindow(window,SW_SHOWNOACTIVATE);
   else{app.cancelInput();releasePanelMouse(window);pointerAccepted=false;pointerStyle(window,false,false);}
  }insertWas=insert;
  auto now=std::chrono::steady_clock::now();float time=std::chrono::duration<float>(now-epoch).count();
  float dt=std::clamp(time-elapsed,.001f,.05f);elapsed=time;
  HWND host=runtime.engine.window;
  
  if(host&&IsWindow(host)&&!IsIconic(host)){
   RECT client{};POINT origin{};
   if(GetClientRect(host,&client)&&ClientToScreen(host,&origin)&&client.right>0&&client.bottom>0){
    if(origin.x!=area.left||origin.y!=area.top||client.right!=LONG(renderer.width)||client.bottom!=LONG(renderer.height)){
     area={origin.x,origin.y,origin.x+client.right,origin.y+client.bottom};
     SetWindowPos(window,nullptr,origin.x,origin.y,client.right,client.bottom,SWP_NOZORDER|SWP_NOACTIVATE);
     if(!renderer.resize(client.right,client.bottom)){rc=55;break;}recenter();
    }
   }
  }
  if(!smoke)runtime.update(app.values(),renderer.width,renderer.height,time);
  HWND focus=GetForegroundWindow();
  bool inGame=host&&focus==host&&!IsIconic(host);
  bool ownFocus=focus==window;
  SetWindowPos(window,(inGame||ownFocus)?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
  if(auto info=discord.get();info.revision&&info.revision!=profileVersion){
   profileVersion=info.revision;
   ImTextureID image=0;
   if(!info.png.empty()&&renderer.decodeBytes({info.png.data(),DWORD(info.png.size())},renderer.avatar))
    image=ImTextureID(uintptr_t(renderer.avatar.ptr));
   app.profile(info.name,image);
  }
  app.status(smoke?"Teste de janela":(!driverStatus.empty()?driverStatus:runtime.engine.status));
  ImGui_ImplDX11_NewFrame();ImGui_ImplWin32_NewFrame();ImGui::NewFrame();
  if(host&&(inGame||ownFocus))
   runtime.draw(app.values(),ImGui::GetIO().Fonts->Fonts[1],renderer.width,renderer.height,time,dt,inGame&&!menuOpen);
  else{
   runtime.locked=0;runtime.remainder={};runtime.renderedActors=0;runtime.renderedHandSegments=0;runtime.renderedVehicles=0;
   runtime.aimState.target=0;runtime.aimState.candidates=0;runtime.aimState.projected=0;runtime.aimState.backend="idle";
  }
  
  static DWORD64 nextDiagnostic=0;
  if(!smoke&&GetTickCount64()>=nextDiagnostic){
   nextDiagnostic=GetTickCount64()+2000;
   auto identity=discord.get();
   nlohmann::json report={{"status",runtime.engine.status},{"projected_players",runtime.actors.size()},
      {"rendered_players",runtime.renderedActors},{"hand_segments",runtime.renderedHandSegments},{"roster_players",runtime.rosterPlayers},{"unconfirmed_actors",runtime.unconfirmedActors},
      {"skeleton_mode",app.values().choices[7]==1?"Completo":"Simples"},
      {"confirmed_npcs_excluded",runtime.npcExcluded},{"rendered_vehicles",runtime.renderedVehicles},
      {"vehicle_records",runtime.vehicles.size()},{"party_members",runtime.partyMembers},
    {"snapshot_age_ms",std::isfinite(runtime.snapshotAgeMs)?runtime.snapshotAgeMs:-1.f},{"reader_ms",runtime.readerMs},{"pose_age_upper_ms",runtime.readerMs+runtime.snapshotAgeMs},{"overlay_fps",ImGui::GetIO().Framerate},{"mouse_passthrough",!pointerAccepted},{"keyboard_modal",app.wantsKeyboard()},
    {"pid",runtime.engine.processId()},{"menu_open",menuOpen},{"in_game",inGame},
    {"esp_enabled",app.values().checks[0].enabled},{"discord",identity.status},
    {"discord_connected",!identity.id.empty()},{"avatar_bytes",identity.png.size()}};
   report["aim"]={{"enabled",runtime.aimState.enabled},{"bind_held",runtime.aimState.held},
    {"target_selected",runtime.aimState.target!=0},{"candidates_in_fov",runtime.aimState.candidates},
    {"targets_projected",runtime.aimState.projected},{"input_calls",runtime.aimState.inputCalls},
    {"input_error",runtime.aimState.inputError},{"backend",runtime.aimState.backend},{"reason",runtime.aimState.reason},{"native_readback",runtime.aimState.nativeVerified}};
   report["viewport"]={{"width",renderer.width},{"height",renderer.height}};
   report["aim_radius_px"]=app.values().ranges[0];report["smooth"]=app.values().ranges[9];
   report["projection_fov_degrees"]=app.values().ranges[21];report["camera_source"]=runtime.cameraSource;report["camera_rejection"]=runtime.cameraRejection;report["camera_candidates"]=runtime.cameraCandidates;
   report["fov_source"]=runtime.fovSource;report["actual_fov_degrees"]=runtime.viewCamera.fov;
   report["teamcheck"]={{"police",app.values().checks[54].enabled},{"party",app.values().checks[58].enabled}};
   report["pose_diagnostics"]=nlohmann::json::array();
   for(const auto& pose:runtime.poseDiagnostics)
    report["pose_diagnostics"].push_back({{"id",pose.id},{"vehicle",pose.vehicle},{"bound",pose.bound},
      {"status",pose.status},{"seat_anchor_known",pose.seatAnchorKnown},{"binding_distance_m",pose.bindingDistance},
      {"body_bones",pose.bodyBones},{"finger_segments",pose.fingerSegments},{"missing_required",pose.missingRequired},{"suspicious",pose.suspicious}});
   {std::ofstream poses(rootPath()/"pose-diagnostics.json");poses<<nlohmann::json{{"enabled",app.values().checks[102].enabled},{"poses",report["pose_diagnostics"]}}.dump(2);}
   report["sample_tick_ms"]=GetTickCount64();
   report["camera_pose"]={{"position",{runtime.viewCamera.pos.x,runtime.viewCamera.pos.y,runtime.viewCamera.pos.z}},
    {"forward",{runtime.viewCamera.fwd.x,runtime.viewCamera.fwd.y,runtime.viewCamera.fwd.z}},
    {"up",{runtime.viewCamera.up.x,runtime.viewCamera.up.y,runtime.viewCamera.up.z}}};
   report["actor_identity"]=nlohmann::json::array();
   for(const auto& actor:runtime.identitySamples)
    report["actor_identity"].push_back({{"id",actor.id},{"confirmed_player",actor.player},{"confirmed_npc",actor.npc},{"name",actor.name},{"role",actor.role},{"position_source",actor.positionSource},{"position",{actor.position.x,actor.position.y,actor.position.z}}});
   if(runtime.aimState.held&&inGame){std::ofstream active(rootPath()/"last-active-aim.json");active<<report.dump(2);}
   std::ofstream out(rootPath()/"connection-diagnostics.json");out<<report.dump(2);
   if(inGame&&runtime.engine.processId()&&!runtime.actors.empty()&&runtime.snapshotFresh()){
    std::ofstream lastGame(rootPath()/"last-game-diagnostics.json");lastGame<<report.dump(2);
   }
  }
  auto& io=ImGui::GetIO();
  if(dragging&&io.MouseDown[0]){
   panelOffset={dragPanel.x+io.MousePos.x-dragStart.x,dragPanel.y+io.MousePos.y-dragStart.y};
   panelOffset.x=std::clamp(panelOffset.x,-xyz::Left*panelScale,float(renderer.width)-(xyz::Width+xyz::Left)*panelScale);
   panelOffset.y=std::clamp(panelOffset.y,-xyz::Top*panelScale,float(renderer.height)-(xyz::Height+xyz::Top)*panelScale);
  }else dragging=false;
  auto action=menuOpen?app.frame(panelScale,time,dt,panelOffset):xyz::Action::None;
  ImGui::Render();renderer.render(false);
  if(!renderer.present()){rc=56;break;}
  if(action==xyz::Action::Quit)closing=true;
  if(action==xyz::Action::Move){dragging=true;dragStart=io.MousePos;dragPanel=panelOffset;}
  if(action==xyz::Action::Recenter||action==xyz::Action::ResetScale)recenter();
  if(action==xyz::Action::Minimize){menuOpen=false;app.cancelInput();releasePanelMouse(window);pointerAccepted=false;pointerStyle(window,false,false);ShowWindow(window,SW_HIDE);}
  if(action==xyz::Action::Larger||action==xyz::Action::Smaller){
   float max=compactScale(renderer.width,renderer.height);
   panelScale=std::clamp(panelScale+(action==xyz::Action::Larger?.05f:-.05f),std::min(.5f,max),max);
  }
  if(smoke&&++frame>=10){
   std::ofstream report("size-test.txt");
   float width=(xyz::Width+xyz::Gap+xyz::Side)*panelScale,height=xyz::Height*panelScale;
   report<<"width="<<width<<" height="<<height<<" scale="<<panelScale<<"\n";
   if(width>1090.1f||height>494.1f)rc=57;
   pointerStyle(window,false,false);
   auto flags=GetWindowLongPtrW(window,GWL_EXSTYLE);
   bool pass=(flags&WS_EX_TRANSPARENT)&&(flags&WS_EX_NOACTIVATE)&&GetCapture()!=window;
   bool activate=SendMessageW(window,WM_MOUSEACTIVATE,0,MAKELPARAM(HTCLIENT,WM_LBUTTONDOWN))==MA_NOACTIVATE;
   std::ofstream mouseReport("input-test.txt");
   mouseReport<<"closed_mouse_passthrough="<<pass<<" no_focus_on_click="<<activate<<"\n";
   if(!pass||!activate)rc=58;
   break;
  }
  auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-now).count();
  if(ms<15)MsgWaitForMultipleObjectsEx(0,nullptr,DWORD(15-ms),QS_ALLINPUT,MWMO_INPUTAVAILABLE);
 }
 if(!smoke)app.save((rootPath()/"rreye-xyz.json").string().c_str());
 releasePanelMouse(window);backendReady=false;activePanel=nullptr;ImGui_ImplWin32_Shutdown();DestroyWindow(window);UnregisterClassW(classname,instance);
 return rc;
}
} 
