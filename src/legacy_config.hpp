#pragma once
#include "interface.hpp"
#include <fstream>
#include <sstream>
#include <unordered_map>


inline bool importLegacy(xyz::Panel& panel,const std::filesystem::path& path,int viewportHeight){
 std::ifstream input(path);if(!input)return false;
 std::unordered_map<std::string,std::string> fields;std::string line;
 while(std::getline(input,line)){
  if(line.empty()||line[0]==';'||line[0]=='#')continue;
  auto equals=line.find('=');if(equals==std::string::npos)continue;
  auto value=line.substr(equals+1);while(!value.empty()&&(value.back()=='\r'||value.back()==' '))value.pop_back();
  fields[line.substr(0,equals)]=value;
 }
 if(fields.empty())return false;
 auto& s=panel.values();
 auto number=[&](const char* name,float fallback){
  auto it=fields.find(name);if(it==fields.end())return fallback;
  try{float v=std::stof(it->second);return std::isfinite(v)?v:fallback;}catch(...){return fallback;}
 };
 for(auto [name,id]:std::initializer_list<std::pair<const char*,int>>{
  {"show_players",0},{"show_local",1},{"show_skeleton",7},{"show_health",13},
  {"show_armor",14},{"show_names",15},{"show_distance",16},{"show_box",17},
  {"show_weapon",21},{"aim_enabled",35},{"aim_draw_fov",36},{"aim_fov_rgb",37}})
  if(fields.count(name))s.checks[id].set(number(name,0)!=0);
 s.ranges[4]=std::clamp(number("max_player_distance",s.ranges[4]),1.f,3000.f);
 s.ranges[5]=std::clamp(number("skeleton_thickness",s.ranges[5]),.5f,6.f);
 s.ranges[9]=std::clamp(number("aim_smooth",s.ranges[9]),1.f,30.f);
 s.ranges[21]=std::clamp(number("camera_fov",60),20.f,150.f);
 float degrees=std::clamp(number("aim_fov",10),.1f,90.f);
 float radius=viewportHeight*.5f*std::tan(degrees*3.14159265358979323846f/180)/
              std::tan(s.ranges[21]*3.14159265358979323846f/360);
 s.ranges[0]=std::clamp(radius,10.f,600.f);
 int bone=int(number("aim_bone",0));s.choices[0]=bone==0?0:bone==3?2:1;
 int vk=int(number("aim_key",VK_RBUTTON));
 if(vk==VK_RBUTTON)s.keys[0]="Mouse Dir.";
 else if(vk==VK_LBUTTON)s.keys[0]="Mouse Esq.";
 else if(vk==VK_MBUTTON)s.keys[0]="Mouse Meio";
 else if(vk==VK_XBUTTON1)s.keys[0]="Mouse 4";
 else if(vk==VK_XBUTTON2)s.keys[0]="Mouse 5";
 s.checks[54].set(number("aim_target_team",0)==0);
 for(auto [name,id]:std::initializer_list<std::pair<const char*,int>>{
  {"col_enemy",2},{"col_text",20},{"col_health",17},{"aim_fov_color",26}}){
  auto it=fields.find(name);if(it==fields.end())continue;
  std::string value=it->second;std::replace(value.begin(),value.end(),',',' ');
  std::istringstream parts(value);float r,g,b,a;
  if(parts>>r>>g>>b>>a&&std::isfinite(r+g+b+a))s.colors[id]=ImGui::ColorConvertFloat4ToU32(
   {std::clamp(r,0.f,1.f),std::clamp(g,0.f,1.f),std::clamp(b,0.f,1.f),std::clamp(a,0.f,1.f)});
 }
 return true;
}
