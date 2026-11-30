#pragma once

#include "ng2_xr.h"
#include <algorithm>
#include <cmath>
#include <openxr/openxr.h>

namespace ng2::vr {

inline XrQuaternionf MultiplyRotations(XrQuaternionf a, XrQuaternionf b) {
  return {a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
          a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
          a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
          a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z};
}

inline XrPosef PoseInSpace(XrPosef base, XrPosef target) {
  const auto q = base.orientation;
  const XrQuaternionf inverse{-q.x, -q.y, -q.z, q.w};
  const XrQuaternionf delta{target.position.x - base.position.x,
                            target.position.y - base.position.y,
                            target.position.z - base.position.z, 0};
  const auto v = MultiplyRotations(MultiplyRotations(inverse, delta), q);
  return {MultiplyRotations(inverse, target.orientation), {v.x, v.y, v.z}};
}

inline XrPosef LevelTrackingOrigin(XrPosef head) {
  const auto q = head.orientation;
  // Heading of the headset's -Z axis projected onto the LOCAL XZ plane.
  float sinHeading = 2 * (q.x*q.z + q.w*q.y);
  float cosHeading = 1 - 2 * (q.x*q.x + q.y*q.y);
  if (sinHeading*sinHeading + cosHeading*cosHeading < 1e-6f) {
    // When looking straight up or down the right axis still defines a heading.
    sinHeading = 2 * (q.w*q.y - q.x*q.z);
    cosHeading = 1 - 2 * (q.y*q.y + q.z*q.z);
  }
  const float halfYaw = 0.5f * std::atan2(sinHeading, cosHeading);
  return {{0, std::sin(halfYaw), 0, std::cos(halfYaw)}, head.position};
}

// The console shaders use row vectors. Preserve the game's own near/far
// mapping (including reverse Z); apply the tracked pose before projection.
struct Lens {
  float x, y, offsetX, offsetY, depthSlope;
};
struct EyeTransform {
  float worldToEye[3][3];
  float origin[3];
  float scaleX, scaleY, centerX, centerY;

  EyeTransform(const Eye& eye, float unitsPerMeter) {
    const auto* q = eye.orientation;
    const float x=q[0], y=q[1], z=q[2], w=q[3];
    // Rows of inverse rotation, from reference space to this eye's basis.
    float rows[3][3] = {{1-2*(y*y+z*z),2*(x*y+z*w),2*(x*z-y*w)},
                         {2*(x*y-z*w),1-2*(x*x+z*z),2*(y*z+x*w)},
                         {2*(x*z+y*w),2*(y*z-x*w),1-2*(x*x+y*y)}};
    for (int i=0;i<3;i++) {
      std::copy_n(rows[i],3,worldToEye[i]);
      origin[i]=eye.position[i]*unitsPerMeter;
    }
    const float l=std::tan(eye.angleLeft), r=std::tan(eye.angleRight);
    const float b=std::tan(eye.angleDown), t=std::tan(eye.angleUp);
    scaleX=2/(r-l); scaleY=2/(t-b);
    centerX=-(r+l)/(r-l); centerY=-(t+b)/(t-b);
  }

  void Project(float* matrix, const Lens& lens) const {
    for (int row=0;row<4;row++) {
      auto* v=matrix+row*4;
      const float w=v[3];
      float p[3]={(v[0]-lens.offsetX*w)/lens.x,
                  (v[1]-lens.offsetY*w)/lens.y,-w};
      if (row==3)
        for (int i=0;i<3;i++) p[i]-=origin[i];
      auto dot=[&](int i) {
        const float* a=worldToEye[i];
        return a[0]*p[0]+a[1]*p[1]+a[2]*p[2];
      };
      const float depth=-dot(2);
      v[0]=scaleX*dot(0)+centerX*depth;
      v[1]=scaleY*dot(1)+centerY*depth;
      v[2]+=lens.depthSlope*(depth-w);
      v[3]=depth;
    }
  }
};
} // namespace ng2::vr
