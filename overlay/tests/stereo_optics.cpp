#include "../src/gpu/ng2_stereo.h"
#include <array>
#include <cassert>
#include <cmath>

using ng2::vr::Eye;
using ng2::vr::EyeTransform;
using ng2::vr::Lens;
constexpr float quarterTurn=0.785398163f;

Eye View(float x) {
  return {{0,0,0,1},{x,0,0},-quarterTurn,quarterTurn,quarterTurn,-quarterTurn,3840,2160};
}

std::array<float,4> Point(const Eye& eye,float x,float y,float z) {
  // A translated object's fourth row, with a 16:9 source lens and reverse Z.
  float matrix[16]={};
  Lens lens{1.125f,2.0f,0.03f,-0.04f,-0.001f};
  matrix[12]=x*lens.x+z*lens.offsetX;
  matrix[13]=y*lens.y+z*lens.offsetY;
  matrix[14]=0.1f+z*lens.depthSlope;
  matrix[15]=z;
  EyeTransform(eye,1.0f).Project(matrix,lens);
  return {matrix[12]/matrix[15],matrix[13]/matrix[15],matrix[14],matrix[15]};
}

bool Close(float a,float b) {return std::abs(a-b)<1e-5f;}

XrQuaternionf Yaw(float angle) {return {0,std::sin(angle/2),0,std::cos(angle/2)};}
XrQuaternionf Pitch(float angle) {return {std::sin(angle/2),0,0,std::cos(angle/2)};}
XrQuaternionf Roll(float angle) {return {0,0,std::sin(angle/2),std::cos(angle/2)};}

bool SameRotation(XrQuaternionf a,XrQuaternionf b) {
  return Close(std::abs(a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w),1);
}

Eye ViewAt(XrPosef pose) {
  Eye eye=View(0);
  const auto q=pose.orientation;
  eye.orientation[0]=q.x; eye.orientation[1]=q.y;
  eye.orientation[2]=q.z; eye.orientation[3]=q.w;
  eye.position[0]=pose.position.x; eye.position[1]=pose.position.y; eye.position[2]=pose.position.z;
  return eye;
}

void TestLevelRecenter() {
  using namespace ng2::vr;
  const float yaw=0.7f, pitch=-0.30f, roll=0.42f;
  XrPosef head{MultiplyRotations(Yaw(yaw),MultiplyRotations(Pitch(pitch),Roll(roll))),
               {0.4f,1.7f,-0.8f}};
  const auto center=LevelTrackingOrigin(head);
  assert(SameRotation(center.orientation,Yaw(yaw)));
  assert(Close(center.position.x,head.position.x) && Close(center.position.y,head.position.y)
         && Close(center.position.z,head.position.z));
  assert(SameRotation(PoseInSpace(center,head).orientation,MultiplyRotations(Pitch(pitch),Roll(roll))));

  // Straightening the headset after tilted activation returns the virtual horizon to level.
  head.orientation=Yaw(yaw);
  auto upright=ViewAt(PoseInSpace(center,head));
  assert(Close(Point(upright,-1,0,2)[1],0) && Close(Point(upright,1,0,2)[1],0));
  head.orientation=MultiplyRotations(Yaw(yaw),Roll(roll));
  auto rolled=ViewAt(PoseInSpace(center,head));
  auto right=Point(rolled,1,0,1);
  assert(Close(right[0],std::cos(roll)) && Close(right[1],-std::sin(roll)));
  head.orientation=MultiplyRotations(Yaw(yaw),Pitch(pitch));
  auto pitched=ViewAt(PoseInSpace(center,head));
  assert(Close(Point(pitched,0,0,1)[1],-std::tan(pitch)));

  for (float vertical : {-2*quarterTurn,2*quarterTurn}) {
    head.orientation=MultiplyRotations(Yaw(yaw),Pitch(vertical));
    assert(SameRotation(LevelTrackingOrigin(head).orientation,Yaw(yaw)));
  }
}

void TestCantedEyesInLiveHead() {
  using namespace ng2::vr;
  const float angle=0.47f, cant=0.09f;
  const XrPosef head{Roll(angle),{0.31f,1.5f,-0.29f}};
  for (float side : {-1.0f,1.0f}) {
    const float x=side*0.032f;
    // Independent rotation of the physical eye baseline about the local Z axis.
    const XrPosef eye{MultiplyRotations(head.orientation,Yaw(side*cant)),
                      {head.position.x+std::cos(angle)*x,head.position.y+std::sin(angle)*x,
                       head.position.z-0.008f}};
    const auto relative=PoseInSpace(head,eye);
    assert(SameRotation(relative.orientation,Yaw(side*cant)));
    assert(Close(relative.position.x,x) && Close(relative.position.y,0) && Close(relative.position.z,-0.008f));
    auto canted=ViewAt(relative);
    // A point one metre along the optical axis lies at the centre of a symmetric lens.
    auto result=Point(canted,x-std::sin(side*cant),0,0.008f+std::cos(side*cant));
    assert(Close(result[0],0) && Close(result[1],0) && Close(result[3],1));
  }
}

int main() {
  TestLevelRecenter();
  TestCantedEyesInLiveHead();
  Eye left=View(-0.032f),right=View(0.032f);
  auto ln=Point(left,0,0,1),rn=Point(right,0,0,1);
  auto lf=Point(left,0,0,4),rf=Point(right,0,0,4);
  assert(Close(ln[0]-rn[0],0.064f));
  assert(Close(lf[0]-rf[0],0.016f));
  assert(Close(ln[1],rn[1]) && Close(ln[2],0.099f));

  auto angled=View(0);
  angled.angleRight=std::atan(2.0f);
  assert(Close(Point(angled,-1,0,1)[0],-1));
  assert(Close(Point(angled, 2,0,1)[0], 1));
  auto turned=View(0);
  turned.orientation[1]=std::sin(quarterTurn*0.5f);
  turned.orientation[3]=std::cos(quarterTurn*0.5f);
  assert(Close(Point(turned,-1,0,1)[0],0));
  auto moved=View(0);
  moved.position[2]=-0.5f;
  auto closer=Point(moved,0,0,2);
  assert(Close(closer[3],1.5f) && Close(closer[2],0.0985f));
}
