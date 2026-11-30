#include "../src/gpu/ng2_hud.h"
#include <array>
#include <cassert>
#include <cmath>

using ng2::vr::Eye;
using ng2::vr::HudParams;
using ng2::vr::HudPlane;
using ng2::vr::HudRegion;
using ng2::vr::MapHudRegion;

namespace {
constexpr double halfTangent = 0.69, panelAspect = 16.0 / 9.0;
struct Projection { double x, y, w; };

// Angle-based reference independent of EyeTransform and HudPlane.
Projection TracePanelRay(const Eye& eye, double yaw, double roll, double u, double v,
                         double tangent = halfTangent) {
  const double x = 2 * tangent * u - eye.positionInHead[0];
  const double y = 2 * tangent / panelAspect * v - eye.positionInHead[1];
  const double z = -2 - eye.positionInHead[2];
  const double localX = x * std::cos(yaw) - z * std::sin(yaw);
  const double depth = -(x * std::sin(yaw) + z * std::cos(yaw));
  const double tangentX = (localX * std::cos(roll) + y * std::sin(roll)) / depth;
  const double tangentY = (-localX * std::sin(roll) + y * std::cos(roll)) / depth;
  const double left = std::tan(eye.angleLeft), right = std::tan(eye.angleRight);
  const double bottom = std::tan(eye.angleDown), top = std::tan(eye.angleUp);
  return {2 * (tangentX - left) / (right - left) - 1,
          2 * (tangentY - bottom) / (top - bottom) - 1, depth};
}

Projection FromRows(const HudPlane& plane, double x, double y, double w = 1) {
  auto dot = [&](const float* row) { return x*row[0] + y*row[1] + w*row[2]; };
  const double depth = dot(plane.rows[2]);
  return {dot(plane.rows[0]) / depth, dot(plane.rows[1]) / depth, depth};
}

void CheckProjection(Projection actual, Projection expected, double clipW = 1) {
  assert(std::abs(actual.x - expected.x) < 1e-5);
  assert(std::abs(actual.y - expected.y) < 1e-5);
  assert(std::abs(actual.w - clipW*expected.w) < 1e-5);
}

bool InsideEdges(const HudParams& params, double rasterX, double rasterY) {
  for (const auto& edge : params.edges)
    if (edge[0]*rasterX + edge[1]*rasterY + edge[2] < 0) return false;
  return true;
}

Eye CantedEye(int side, double yaw, double roll) {
  const double sy = std::sin(yaw/2), cy = std::cos(yaw/2);
  const double sr = std::sin(roll/2), cr = std::cos(roll/2);
  return {{0.5f,0.5f,0.5f,0.5f},{1.2f,-0.7f,0.4f},
          side > 0 ? -0.73f : -0.94f, side > 0 ? 0.88f : 0.77f,
          0.72f,-0.79f,1232,896,
          {float(sy*sr),float(sy*cr),float(cy*sr),float(cy*cr)},
          {float(side*0.032),float(side*0.001),0.009f}};
}

void TestEye(int side) {
  const double yaw = side > 0 ? -0.13 : 0.10, roll = side*0.035;
  Eye eye = CantedEye(side,yaw,roll);
  auto plane = HudPlane::InEye(eye, float(halfTangent), float(panelAspect));
  for (double v : {-1.0, -0.27, 0.0, 1.0})
    for (double u : {-1.0, 0.0, 0.63, 1.0})
      CheckProjection(FromRows(plane,u,v), TracePanelRay(eye,yaw,roll,u,v));

  const HudRegion region{1232,896,100,80,670,420,120,100,1100,350};
  auto mapped = MapHudRegion(plane,region);
  auto referenceAtPixel = [&](double x, double y) {
    return TracePanelRay(eye,yaw,roll,2*x/region.width-1,1-2*y/region.height);
  };
  for (double v : {-1.0, -0.28, 1.0}) {
    for (double u : {-1.0, 0.35, 1.0}) {
      double x = region.x + (u+1)*region.viewportWidth/2;
      double y = region.y + (1-v)*region.viewportHeight/2;
      for (double w : {0.6, 1.0, 3.4})
        CheckProjection(FromRows(mapped.plane,u*w,v*w,w),referenceAtPixel(x,y),w);
    }
  }

  auto covered = [&](const HudParams& params, double x, double y) {
    const auto p = referenceAtPixel(x,y);
    return InsideEdges(params,(p.x+1)*region.width/2,(1-p.y)*region.height/2);
  };
  // The effective crop is [120,770] x [100,350] after intersecting the viewport.
  // Probe both sides of every edge; all samples are in original picture pixels.
  for (double x : {105.0,119.0,121.0,450.0,769.0,771.0,800.0})
    for (double y : {91.0,99.0,101.0,220.0,349.0,351.0,490.0})
      assert(covered(mapped,x,y) == (x>120 && x<770 && y>100 && y<350));

  auto empty = region;
  for (int right : {119,120}) {
    empty.right = right;
    const auto clipped = MapHudRegion(plane,empty);
    assert(!covered(clipped,120,150) && !covered(clipped,420,220));
  }
  empty = region;
  empty.top = 501;
  assert(!covered(MapHudRegion(plane,empty),500,510));
}

void TestBinocularPanelLimit() {
  using ng2::vr::FitMenuPanel;
  const float fortyDegrees = std::tan(20.0f * std::acos(-1.0f) / 180.0f);
  Eye eyes[2]{};
  for (int i = 0; i < 2; ++i) {
    // One eye has a narrower lens and the 64 mm IPD shifts its outer corner.
    const float halfAngle = std::atan(i == 0 ? 1.3f : 0.55f);
    eyes[i].angleLeft = -halfAngle; eyes[i].angleRight = halfAngle;
    eyes[i].angleDown = -0.9f; eyes[i].angleUp = 0.9f;
    eyes[i].positionInHead[0] = i == 0 ? -0.032f : 0.032f;
  }
  const float exact = 0.84f*0.55f - 0.032f/2;
  assert(std::abs(FitMenuPanel(eyes,panelAspect,1.0f) - exact) < 1e-5f);
  assert(FitMenuPanel(eyes,panelAspect,fortyDegrees) == fortyDegrees);
  std::swap(eyes[0],eyes[1]);
  assert(std::abs(FitMenuPanel(eyes,panelAspect,1.0f) - exact) < 1e-5f);

  const double yaw[]{0.10,-0.13}, roll[]{-0.035,0.035};
  eyes[0] = CantedEye(-1,yaw[0],roll[0]);
  eyes[1] = CantedEye(1,yaw[1],roll[1]);
  const float fitted = FitMenuPanel(eyes,panelAspect,1.5f);
  assert(fitted > fortyDegrees && fitted < 1.5f);
  assert(FitMenuPanel(eyes,panelAspect,fortyDegrees) == fortyDegrees);
  double outermost = 0;
  for (int i = 0; i < 2; ++i) {
    for (double x : {-1.0,1.0}) {
      for (double y : {-1.0,1.0}) {
        const auto ray = TracePanelRay(eyes[i],yaw[i],roll[i],x,y,fitted);
        assert(ray.w > 0 && std::abs(ray.x) <= 0.840001 && std::abs(ray.y) <= 0.840001);
        outermost = std::max({outermost,std::abs(ray.x),std::abs(ray.y)});
      }
    }
  }
  // Tight bound: at least one actual corner touches the requested safety margin.
  assert(outermost >= 0.839999);
}
}

int main() {
  TestEye(-1);
  TestEye(1);
  TestBinocularPanelLimit();
}
