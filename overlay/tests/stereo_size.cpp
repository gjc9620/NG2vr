#include "../src/gpu/ng2_xr_size.h"
#include <cassert>

using ng2::vr::ParseEyeScale;
using ng2::vr::ScaledEyeDimension;

int main() {
  double scale = 1.0;
  for (auto invalid : {"", "0.24", "1.51", "nan", "inf", "1.0px", "1,25", "1e999"}) {
    assert(!ParseEyeScale(invalid, scale));
    assert(scale == 1.0);
  }
  assert(ParseEyeScale("0.25", scale) && scale == 0.25);
  assert(ParseEyeScale("1.5", scale) && scale == 1.5);
  assert(ParseEyeScale("0.75", scale) && scale == 0.75);
  uint64_t requested = 0;
  assert(ScaledEyeDimension(2000, 2048, 8192, 16384, 1.0, requested) == 2000);
  assert(ScaledEyeDimension(2049, 4096, 8192, 16384, scale, requested) == 1537);
  assert(ScaledEyeDimension(1902, 4096, 8192, 16384, scale, requested) == 1427);
  assert(ScaledEyeDimension(2000, 2100, 8192, 16384, 1.5, requested) == 2100 && requested == 3000);
  assert(ScaledEyeDimension(2000, 4096, 2100, 16384, 1.5, requested) == 2100);
  assert(ScaledEyeDimension(2000, 4096, 8192, 2100, 1.5, requested) == 2100);
  assert(ScaledEyeDimension(1, 1, 1, 1, 0.25, requested) == 1);
  assert(ScaledEyeDimension(0, 4096, 8192, 16384, 1.0, requested) == 0);
  assert(ScaledEyeDimension(2000, 0, 8192, 16384, 1.0, requested) == 0);
  assert(ScaledEyeDimension(UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX, 1.5, requested) == INT32_MAX);
  assert(requested == 6442450943ull);
}
