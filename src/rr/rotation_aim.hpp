#pragma once
#include "math.hpp"
#include <optional>
#include <cstddef>

namespace rotation_aim {
constexpr float radians=3.14159265358979323846f/180.f;
struct Quaternion {float x=0,y=0,z=0,w=1;};
inline bool basis(Quaternion q,Camera& camera){
 const float norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
 if(!std::isfinite(norm)||norm<.8f||norm>1.2f)return false;
 const float factor=1/std::sqrt(norm);q.x*=factor;q.y*=factor;q.z*=factor;q.w*=factor;
 camera.right={1-2*(q.y*q.y+q.z*q.z),2*(q.x*q.y+q.w*q.z),2*(q.x*q.z-q.w*q.y)};
 camera.up={2*(q.x*q.y-q.w*q.z),1-2*(q.x*q.x+q.z*q.z),2*(q.y*q.z+q.w*q.x)};
 camera.fwd={2*(q.x*q.z+q.w*q.y),2*(q.y*q.z-q.w*q.x),1-2*(q.x*q.x+q.y*q.y)};
 return camera_basis_valid(camera);
}
struct Angles {float yaw=0,pitch=0;bool radian=false,pitchUpPositive=false;};
inline std::optional<Angles> calculate(float yaw,float pitch,const Camera& camera,
 float dx,float dy,int height,float smooth,float dt){
 if(!camera.valid||!camera_basis_valid(camera)||!std::isfinite(yaw+pitch+dx+dy+smooth+dt)||
    height<=0||std::fabs(yaw)>10000||std::fabs(pitch)>180)return {};
 const float referenceYaw=std::atan2(camera.fwd.x,camera.fwd.z);
 const float degreeError=std::fabs(std::remainder(yaw*radians-referenceYaw,2*3.14159265358979323846f));
 const float radianError=std::fabs(std::remainder(yaw-referenceYaw,2*3.14159265358979323846f));
 if(std::min(degreeError,radianError)>.25f)return {};
 const bool radian=radianError+.025f<degreeError;
 const float pitchRad=pitch*(radian?1.f:radians);
 const float cameraPitch=std::asin(std::clamp(camera.fwd.y,-1.f,1.f));
 if(std::min(std::fabs(pitchRad-cameraPitch),std::fabs(pitchRad+cameraPitch))>.25f)return {};
 const bool upPositive=std::fabs(camera.fwd.y)>.05f&&pitch*camera.fwd.y>0;
 const float amount=std::clamp(smooth,0.f,40.f),scale=std::clamp(dt*60.f,.1f,3.f);
 float yawStep,pitchStep;
 if(amount==0){
  const float focal=float(height)*.5f/std::tan(camera.fov*radians*.5f);
  yawStep=std::atan2(dx,focal)/radians;pitchStep=std::atan2(dy,focal)/radians;
 }else{
  
  
  const float gain=.012f/std::max(amount,1.f)*scale,limit=1.5f*scale;
  yawStep=std::clamp(dx*gain,-limit,limit);pitchStep=std::clamp(dy*gain,-limit,limit);
 }
 const float unit=radian?radians:1.f;
 const float fullTurn=radian?2*3.14159265358979323846f:360.f;
 return Angles{std::remainder(yaw+yawStep*unit,fullTurn),
  std::clamp(pitch+(upPositive?-pitchStep:pitchStep)*unit,-89.f*unit,89.f*unit),radian,upPositive};
}


struct InputState {float yaw=0;Quaternion rotation{};float pitch=0,roll=0;};
static_assert(sizeof(InputState)==28);
static_assert(offsetof(InputState,rotation)==4&&offsetof(InputState,pitch)==20&&offsetof(InputState,roll)==24);
inline Quaternion compose(const Angles& angles,float roll){
 const float unit=angles.radian?1.f:radians;
 const float hx=(angles.pitchUpPositive?-angles.pitch:angles.pitch)*unit*.5f;
 const float hy=angles.yaw*unit*.5f,hz=roll*unit*.5f;
 const float cx=std::cos(hx),sx=std::sin(hx),cy=std::cos(hy),sy=std::sin(hy),cz=std::cos(hz),sz=std::sin(hz);
 return {cy*sx*cz+sy*cx*sz,sy*cx*cz-cy*sx*sz,cy*cx*sz-sy*sx*cz,cy*cx*cz+sy*sx*sz};
}
struct DirectOutput {Quaternion rotation{};float yaw=0,pitch=0;};




struct RotationBlock {Quaternion rotation{};float yaw=0,pitch=0;};
static_assert(sizeof(RotationBlock)==24);
inline void rotateVector(const Quaternion& q,const float v[3],float out[3],bool inverse=false){
 const float qx=inverse?-q.x:q.x,qy=inverse?-q.y:q.y,qz=inverse?-q.z:q.z,qw=q.w;
 const float tx=2.f*(qy*v[2]-qz*v[1]),ty=2.f*(qz*v[0]-qx*v[2]),tz=2.f*(qx*v[1]-qy*v[0]);
 out[0]=v[0]+qw*tx+(qy*tz-qz*ty);
 out[1]=v[1]+qw*ty+(qz*tx-qx*tz);
 out[2]=v[2]+qw*tz+(qx*ty-qy*tx);
}




inline std::optional<DirectOutput> aimStep(float roll,float yaw,float pitch,
 float tx,float ty,float tz,float lx,float ly,float lz,float cx,float cy,float cz,
 float smooth,float dt){
 if(!std::isfinite(roll+yaw+pitch+tx+ty+tz+lx+ly+lz+cx+cy+cz+smooth+dt)||
    std::fabs(roll)>10.f||std::fabs(yaw)>1e6f||std::fabs(pitch)>100.f)return {};
 const float maxPitch=89.f*radians;
 Quaternion current=compose(Angles{yaw,pitch,true,false},roll);
 const float offsetWorld[3]={cx-lx,cy-ly,cz-lz};
 float offsetLocal[3];
 rotateVector(current,offsetWorld,offsetLocal,true);
 float desiredYaw=yaw,desiredPitch=pitch;
 bool solved=false;
 for(int i=0;i<6;i++){
  Angles candidate{desiredYaw,desiredPitch,true,false};
  const Quaternion q=compose(candidate,roll);
  float rotated[3];rotateVector(q,offsetLocal,rotated,false);
  const float dirX=tx-(lx+rotated[0]),dirY=ty-(ly+rotated[1]),dirZ=tz-(lz+rotated[2]);
  const float len=std::sqrt(dirX*dirX+dirY*dirY+dirZ*dirZ);
  if(!(len>1e-3f)||!std::isfinite(len))break;
  const float nextYaw=desiredYaw+std::remainder(std::atan2(dirX,dirZ)-desiredYaw,2.f*3.14159265358979323846f);
  const float nextPitch=std::clamp(-std::asin(std::clamp(dirY/len,-1.f,1.f)),-maxPitch,maxPitch);
  const bool converged=std::fabs(nextYaw-desiredYaw)+std::fabs(nextPitch-desiredPitch)<1e-5f;
  desiredYaw=nextYaw;desiredPitch=nextPitch;solved=true;
  if(converged)break;
 }
 if(!solved)return {};
 const float fullDeltaYaw=std::remainder(desiredYaw-yaw,2.f*3.14159265358979323846f);
 const float fullDeltaPitch=desiredPitch-pitch;
 
 if(std::fabs(fullDeltaYaw)+std::fabs(fullDeltaPitch)<.0006f){
  Angles hold{yaw,pitch,true,false};
  return DirectOutput{compose(hold,roll),yaw,pitch};
 }
 const float amount=std::clamp(smooth,0.f,40.f);
 const float step=std::clamp(dt>0.f?dt:1.f/60.f,.001f,.05f);
 
 const float alpha=amount<=1.f?1.f:1.f-std::exp(-180.f*step/amount);
 const float nextYaw=yaw+fullDeltaYaw*alpha;
 const float nextPitch=std::clamp(pitch+fullDeltaPitch*alpha,-maxPitch,maxPitch);
 Angles angles{nextYaw,nextPitch,true,false};
 return DirectOutput{compose(angles,roll),nextYaw,nextPitch};
}
inline std::optional<InputState> prepare(InputState current,Camera camera,float dx,float dy,int height,float smooth,float dt){
 if(!camera.valid||height<=0||!std::isfinite(current.roll+current.yaw+current.pitch+dx+dy+smooth+dt)||std::fabs(current.roll)>10000)return {};
 camera.valid=basis(current.rotation,camera);
 if(!camera.valid)return {};
 
 
 Angles next;float best=-1;
 for(bool radian:{false,true})for(bool upPositive:{false,true}){
  if(std::fabs(current.pitch)>(radian?1.57f:90.f))continue;
  Angles candidate{current.yaw,current.pitch,radian,upPositive};
  auto q=compose(candidate,current.roll);
  const float dot=std::fabs(q.x*current.rotation.x+q.y*current.rotation.y+q.z*current.rotation.z+q.w*current.rotation.w);
  if(dot>best+.00001f){best=dot;next=candidate;}
 }
 if(best<.995f||best>1.03f)return {};
 const float focal=float(height)*.5f/std::tan(camera.fov*radians*.5f);
 const float amount=std::clamp(smooth,0.f,40.f);
 const float alpha=amount<=1?1.f:1.f-std::exp(-180.f*std::clamp(dt,0.f,.05f)/amount);
 const float yawStep=std::atan2(dx,focal)/radians*alpha,pitchStep=std::atan2(dy,focal)/radians*alpha;
 const float unit=next.radian?radians:1.f,turn=next.radian?2*3.14159265358979323846f:360.f;
 next.yaw=std::remainder(current.yaw+yawStep*unit,turn);
 next.pitch=std::clamp(current.pitch+(next.pitchUpPositive?-pitchStep:pitchStep)*unit,-89.f*unit,89.f*unit);
 current.yaw=next.yaw;current.pitch=next.pitch;current.rotation=compose(next,current.roll);
 return current;
}
}
