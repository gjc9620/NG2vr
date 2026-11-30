#pragma once
#include "ng2_stereo.h"
#include <array>

namespace ng2::vr {

// Project a centered, head-relative panel. Input is the authored picture in
// NDC (+Y up). Output is homogeneous eye clip X, Y, W, before Vulkan Y flip.
struct HudPlane {
  float rows[3][4]{{1,0,0,0}, {0,1,0,0}, {0,0,1,0}};

  static HudPlane InEye(const Eye& eye, float halfTangent, float aspect) {
    Eye local = eye;
    std::copy_n(eye.orientationInHead, 4, local.orientation);
    std::copy_n(eye.positionInHead, 3, local.position);
    EyeTransform transform(local, 1.0f);
    constexpr float depth = 2.0f;
    HudPlane plane{};
    for (int col = 0; col < 3; ++col) {
      float v[3]{};
      if (col == 0) v[0] = depth * halfTangent;
      if (col == 1) v[1] = depth * halfTangent / std::max(aspect, 0.25f);
      if (col == 2) {
        for (int k = 0; k < 3; ++k) v[k] = -local.position[k];
        v[2] -= depth;
      }
      auto dot = [&](int i) {
        const auto& r = transform.worldToEye[i];
        return r[0]*v[0] + r[1]*v[1] + r[2]*v[2];
      };
      float w = -dot(2);
      plane.rows[0][col] = transform.scaleX*dot(0) + transform.centerX*w;
      plane.rows[1][col] = transform.scaleY*dot(1) + transform.centerY*w;
      plane.rows[2][col] = w;
    }
    return plane;
  }
};

// Bound the full panel in the binocular field, including the eye translations
// and cant. Each side of an eye frustum gives a linear bound on half-width.
// Reserve 8% of each edge for lens distortion and imperfect headset placement.
inline float FitMenuPanel(const Eye (&eyes)[2], float aspect, float requestedTangent) {
  constexpr float margin = 0.84f;
  float tangent = requestedTangent;
  for (const auto& eye : eyes) {
    const auto unit = HudPlane::InEye(eye, 1.0f, aspect);
    const auto& w = unit.rows[2];
    for (int axis = 0; axis < 2; ++axis) {
      const auto& p = unit.rows[axis];
      for (float sign : {-1.f, 1.f}) {
        float span = std::abs(margin*w[0] - sign*p[0]) + std::abs(margin*w[1] - sign*p[1]);
        if (span > 0)
          tangent = std::min(tangent, (margin*w[2] - sign*p[2]) / span);
      }
    }
  }
  return std::max(tangent, 0.001f);
}

struct HudRegion {
  float width, height, x, y, viewportWidth, viewportHeight;
  int32_t left, top, right, bottom;
};

struct HudParams {
  HudPlane plane;
  float edges[4][4]{};
};

inline HudParams MapHudRegion(const HudPlane& plane, const HudRegion& region) {
  HudParams result{};
  // First convert the guest viewport's clip space to the entire authored picture.
  float sx = region.viewportWidth / region.width, sy = region.viewportHeight / region.height;
  float tx = 2*region.x/region.width + sx - 1, ty = 1 - 2*region.y/region.height - sy;
  for (int i = 0; i < 3; ++i) {
    auto& r = result.plane.rows[i];
    const auto& p = plane.rows[i];
    r[0] = p[0]*sx;
    r[1] = p[1]*sy;
    r[2] = p[0]*tx + p[1]*ty + p[2];
  }
  // A canted lens projects a rectangle to a quadrilateral. Transform its
  // four boundaries in homogeneous coordinates so gauges retain their clips.
  float x0 = std::max(region.x, float(region.left));
  float x1 = std::min(region.x + region.viewportWidth, float(region.right));
  float y0 = std::max(region.y, float(region.top));
  float y1 = std::min(region.y + region.viewportHeight, float(region.bottom));
  if (x0 >= x1 || y0 >= y1) {
    result.edges[0][2] = -1;
    return result;
  }
  auto pixel = [&](float x, float y) -> std::array<float,3> {
    float u = 2*x/region.width - 1, v = 1 - 2*y/region.height;
    auto row = [&](int i) {
      const auto& r = plane.rows[i];
      return r[0]*u + r[1]*v + r[2];
    };
    float w = row(2);
    return {(w + row(0))*region.width/2, (w - row(1))*region.height/2, w};
  };
  std::array corners{pixel(x0,y0),pixel(x1,y0),pixel(x1,y1),pixel(x0,y1)};
  for (int i = 0; i < 4; ++i) {
    auto& a = corners[i];
    auto& b = corners[(i+1)%4];
    result.edges[i][0] = a[1]*b[2] - b[1]*a[2];
    result.edges[i][1] = a[2]*b[0] - b[2]*a[0];
    result.edges[i][2] = a[0]*b[1] - b[0]*a[1];
  }
  return result;
}
static_assert(sizeof(HudParams) == 7*16);
}  // namespace ng2::vr
