#include "ng2_stereo.h"
#include "ng2_xr_size.h"

#define XR_USE_GRAPHICS_API_VULKAN
#include <openxr/openxr_platform.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace ng2::vr {
namespace {
constexpr auto stereo = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
constexpr XrQuaternionf identity{0, 0, 0, 1};
struct Chain {
  XrSwapchain handle = XR_NULL_HANDLE;
  std::vector<XrSwapchainImageVulkanKHR> images;
  uint32_t index = 0, width = 0, height = 0;
  bool writable = false, recorded = false;
};

struct State {
  XrInstance instance = XR_NULL_HANDLE;
  XrSystemId system = XR_NULL_SYSTEM_ID;
  XrGraphicsRequirementsVulkanKHR requirements{XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN_KHR};
  std::vector<std::string> instanceExts, deviceExts;
  PFN_xrGetVulkanGraphicsDeviceKHR getPhysical = nullptr;
  PFN_xrRequestDisplayRefreshRateFB requestRate = nullptr;
  PFN_xrEnumerateDisplayRefreshRatesFB enumerateRates = nullptr;
  PFN_xrGetDisplayRefreshRateFB currentRate = nullptr;
  XrSession session = XR_NULL_HANDLE;
  XrSpace local = XR_NULL_HANDLE, head = XR_NULL_HANDLE;
  XrEnvironmentBlendMode blend = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
  XrFrameState frame{XR_TYPE_FRAME_STATE};
  XrView views[2]{{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
  Chain chains[2];
  std::array<VkExtent2D, 2> eyeExtents{};
  bool running = false, lost = false, open = false, centered = false;
  XrTime recenterAt = 0;
  XrPosef center{identity, {}};
  VkFormat format = VK_FORMAT_UNDEFINED;
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  PFN_vkGetPhysicalDeviceFormatProperties formatProperties = nullptr;
  PFN_vkCmdPipelineBarrier barrier = nullptr;
  PFN_vkCmdCopyImage copy = nullptr;
  PFN_vkCmdBlitImage blit = nullptr;
  VkFormat lastFormat = VK_FORMAT_UNDEFINED;
  VkFormatFeatureFlags srcFeatures = 0;
  std::chrono::steady_clock::time_point sampleStart{}, lastPair{};
  using Clock = std::chrono::steady_clock;
  Clock::time_point waitStart{}, waitEnd{}, imageReady{};
  std::array<Clock::duration, 5> stageTimes{};
  uint64_t timedPairs = 0;
  uint64_t pairs = 0, emptyFrames = 0;
  std::array<double, 2048> intervals{};
  size_t intervalCount = 0;
} s;

bool Check(XrResult result, const char* call) {
  if (result == XR_ERROR_SESSION_LOST || result == XR_ERROR_INSTANCE_LOST ||
      result == XR_SESSION_LOSS_PENDING)
    s.lost = true;
  if (XR_SUCCEEDED(result)) return true;
  char error[XR_MAX_RESULT_STRING_SIZE]{};
  if (s.instance && result != XR_ERROR_INSTANCE_LOST) xrResultToString(s.instance, result, error);
  std::fprintf(stderr, "OpenXR: %s failed: %s (%d)\n", call, error, int(result));
  return false;
}

template <class T>
bool LoadXr(const char* name, T& function) {
  PFN_xrVoidFunction address = nullptr;
  if (!Check(xrGetInstanceProcAddr(s.instance, name, &address), name)) return false;
  function = reinterpret_cast<T>(address);
  return function != nullptr;
}

using ExtensionQuery = PFN_xrGetVulkanInstanceExtensionsKHR;
bool RequiredExtensions(const char* name, std::vector<std::string>& out) {
  ExtensionQuery query;
  uint32_t count = 0;
  if (!LoadXr(name, query) || !Check(query(s.instance, s.system, 0, &count, nullptr), name)) return false;
  if (!count) return true;
  std::vector<char> buffer(count);
  if (!Check(query(s.instance, s.system, count, &count, buffer.data()), name)) return false;
  std::istringstream stream(buffer.data());
  for (std::string word; stream >> word;) out.push_back(word);
  return true;
}

bool ChooseFormat() {
  uint32_t count = 0;
  if (!Check(xrEnumerateSwapchainFormats(s.session, 0, &count, nullptr), "enumerate formats")) return false;
  std::vector<int64_t> formats(count);
  if (!Check(xrEnumerateSwapchainFormats(s.session, count, &count, formats.data()), "enumerate formats"))
    return false;
  // The game's present pass writes display-encoded RGBA. Prefer a matching
  // 8-bit transfer; identical-sized BGRA UNORM to BGRA sRGB is a bit copy.
  for (VkFormat f : {VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM,
                     VK_FORMAT_R8G8B8A8_SRGB}) {
    VkFormatProperties props{};
    s.formatProperties(s.physical, f, &props);
    if (std::find(formats.begin(), formats.end(), f) != formats.end() &&
        (props.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT)) {
      s.format = f;
      return true;
    }
  }
  std::fprintf(stderr, "OpenXR: runtime has no supported 8-bit color swapchain format\n");
  return false;
}
bool CreateChain(uint32_t eye, const XrViewConfigurationView& config, const XrSystemGraphicsProperties& system,
                 const VkPhysicalDeviceLimits& device, double scale) {
  auto& c = s.chains[eye];
  XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
  info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
  info.format = s.format;
  uint64_t requestedWidth, requestedHeight;
  info.width = c.width = ScaledEyeDimension(config.recommendedImageRectWidth, config.maxImageRectWidth,
      system.maxSwapchainImageWidth, std::min(device.maxImageDimension2D, device.maxFramebufferWidth), scale,
      requestedWidth);
  info.height = c.height = ScaledEyeDimension(config.recommendedImageRectHeight, config.maxImageRectHeight,
      system.maxSwapchainImageHeight, std::min(device.maxImageDimension2D, device.maxFramebufferHeight), scale,
      requestedHeight);
  const char* label = eye == 0 ? "left" : "right";
  if (!c.width || !c.height) {
    std::fprintf(stderr, "OpenXR: invalid recommended extent or image limit for %s eye\n", label);
    return false;
  }
  info.arraySize = info.mipCount = info.faceCount = info.sampleCount = 1;
  if (!Check(xrCreateSwapchain(s.session, &info, &c.handle), "create swapchain")) return false;
  std::fprintf(stderr, "OpenXR: eye %s recommended %ux%u, scale %.6g, requested %llux%llu, actual %ux%u\n",
               label, config.recommendedImageRectWidth, config.recommendedImageRectHeight, scale,
               static_cast<unsigned long long>(requestedWidth), static_cast<unsigned long long>(requestedHeight),
               c.width, c.height);
  uint32_t count = 0;
  if (!Check(xrEnumerateSwapchainImages(c.handle, 0, &count, nullptr), "enumerate images") || !count)
    return false;
  c.images.resize(count, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
  return Check(xrEnumerateSwapchainImages(c.handle, count, &count,
                                          reinterpret_cast<XrSwapchainImageBaseHeader*>(c.images.data())),
               "enumerate images");
}
void RequestRefresh() {
  if (!s.requestRate || !s.enumerateRates) {
    std::fprintf(stderr, "OpenXR: headset manages refresh rate; see runtime period in frame timings\n");
    return;
  }
  float current = 0.f;
  if (s.currentRate && Check(s.currentRate(s.session, &current), "get headset refresh"))
    std::fprintf(stderr, "OpenXR: headset refresh %.2f Hz\n", current);
  uint32_t count = 0;
  if (!Check(s.enumerateRates(s.session, 0, &count, nullptr), "enumerate refresh rates") || !count) return;
  std::vector<float> rates(count);
  if (!Check(s.enumerateRates(s.session, count, &count, rates.data()), "enumerate refresh rates")) return;
  bool supports120 = false;
  std::ostringstream list;
  for (float rate : rates) {
    list << ' ' << rate;
    if (std::abs(rate - 120.f) < 0.1f) {
      supports120 = true;
      if (std::abs(current - rate) >= 0.1f && Check(s.requestRate(s.session, rate), "request 120 Hz"))
        std::fprintf(stderr, "OpenXR: requested %.2f Hz\n", rate);
    }
  }
  std::fprintf(stderr, "OpenXR: supported headset rates (Hz):%s%s\n", list.str().c_str(),
               supports120 ? "" : "; 120 Hz unavailable");
}
void PollEvents() {
  while (!s.lost) {
    XrEventDataBuffer e{XR_TYPE_EVENT_DATA_BUFFER};
    auto r = xrPollEvent(s.instance, &e);
    if (r == XR_EVENT_UNAVAILABLE || !Check(r, "poll event")) break;
    if (e.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
      const auto& change = reinterpret_cast<const XrEventDataSessionStateChanged&>(e);
      if (change.session != s.session) continue;
      std::fprintf(stderr, "OpenXR: session state %d, focused %s\n", int(change.state),
                   change.state == XR_SESSION_STATE_FOCUSED ? "yes" : "no");
      if (change.state == XR_SESSION_STATE_READY && !s.running) {
        XrSessionBeginInfo info{XR_TYPE_SESSION_BEGIN_INFO};
        info.primaryViewConfigurationType = stereo;
        s.running = Check(xrBeginSession(s.session, &info), "begin session");
        s.centered = false;
      } else if (change.state == XR_SESSION_STATE_FOCUSED) {
        RequestRefresh();
      } else if (change.state == XR_SESSION_STATE_STOPPING && s.running) {
        Check(xrEndSession(s.session), "end session");
        s.running = false;
      } else if (change.state == XR_SESSION_STATE_EXITING || change.state == XR_SESSION_STATE_LOSS_PENDING) {
        s.lost = true;
      }
    } else if (e.type == XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB) {
      const auto& change = reinterpret_cast<const XrEventDataDisplayRefreshRateChangedFB&>(e);
      std::fprintf(stderr, "OpenXR: runtime changed refresh to %.2f Hz\n", change.toDisplayRefreshRate);
    } else if (e.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
      auto& change = reinterpret_cast<const XrEventDataReferenceSpaceChangePending&>(e);
      if (change.referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL) s.recenterAt = change.changeTime;
    } else if (e.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)
      s.lost = true;
  }
}
void RecordTiming(bool submitted) {
  using namespace std::chrono;
  const auto now = steady_clock::now();
  if (s.sampleStart == steady_clock::time_point{}) s.sampleStart = now;
  if (submitted) {
    if (s.lastPair != steady_clock::time_point{} && s.intervalCount < s.intervals.size())
      s.intervals[s.intervalCount++] = duration<double, std::milli>(now - s.lastPair).count();
    s.lastPair = now;
    ++s.pairs;
  } else
    ++s.emptyFrames;
  double seconds = duration<double>(now - s.sampleStart).count();
  if (seconds < 5.0) return;
  auto end = s.intervals.begin() + s.intervalCount;
  auto p95 = s.intervals.begin() + (s.intervalCount ? (s.intervalCount - 1) * 95 / 100 : 0);
  if (s.intervalCount) std::nth_element(s.intervals.begin(), p95, end);
  std::fprintf(stderr,
               "OpenXR: stereo %.2f pairs/s, submit interval p95 %.2f ms, "
               "empty %llu, runtime period %.3f ms\n",
               s.pairs / seconds, s.intervalCount ? *p95 : 0., static_cast<unsigned long long>(s.emptyFrames),
               s.frame.predictedDisplayPeriod / 1e6);
  if (s.timedPairs) {
    auto ms = [](State::Clock::duration total) {
      return duration<double, std::milli>(total).count() / double(s.timedPairs);
    };
    std::fprintf(stderr,
                 "OpenXR: mean ms per pair: wait frame %.2f, begin/locate/acquire %.2f, "
                 "record/submit %.2f, release %.2f, end frame %.2f\n",
                 ms(s.stageTimes[0]), ms(s.stageTimes[1]), ms(s.stageTimes[2]),
                 ms(s.stageTimes[3]), ms(s.stageTimes[4]));
    s.stageTimes = {};
    s.timedPairs = 0;
  }
  s.pairs = s.emptyFrames = s.intervalCount = 0;
  s.sampleStart = now;
}
}  // namespace

bool Requested() {
  // Queried by the draw path; the launcher sets this before process startup.
  static const bool requested = [] {
    const char* value = std::getenv("NG2_VR");
    return value && std::strcmp(value, "1") == 0;
  }();
  return requested;
}

bool Initialize() {
  if (s.instance) return false;
  uint32_t count = 0;
  if (!Check(xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr), "enumerate extensions"))
    return false;
  std::vector<XrExtensionProperties> extensions(count, {XR_TYPE_EXTENSION_PROPERTIES});
  if (!Check(xrEnumerateInstanceExtensionProperties(nullptr, count, &count, extensions.data()),
             "enumerate extensions"))
    return false;
  auto has = [&](const char* name) {
    return std::any_of(extensions.begin(), extensions.end(),
                       [&](auto& e) { return !std::strcmp(name, e.extensionName); });
  };
  const char* enabled[] = {XR_KHR_VULKAN_ENABLE_EXTENSION_NAME, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME};
  if (!has(enabled[0])) {
    std::fprintf(stderr, "OpenXR: runtime lacks XR_KHR_vulkan_enable\n");
    return false;
  }
  XrInstanceCreateInfo info{XR_TYPE_INSTANCE_CREATE_INFO};
  info.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
  std::strcpy(info.applicationInfo.applicationName, "Ninja Gaiden II VR");
  info.enabledExtensionNames = enabled;
  info.enabledExtensionCount = has(enabled[1]) ? 2 : 1;
  if (!Check(xrCreateInstance(&info, &s.instance), "create instance")) return false;
  XrSystemGetInfo get{XR_TYPE_SYSTEM_GET_INFO};
  get.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
  PFN_xrGetVulkanGraphicsRequirementsKHR requirements;
  if (!Check(xrGetSystem(s.instance, &get, &s.system), "get HMD") ||
      !LoadXr("xrGetVulkanGraphicsRequirementsKHR", requirements) ||
      !Check(requirements(s.instance, s.system, &s.requirements), "get Vulkan requirements") ||
      !RequiredExtensions("xrGetVulkanInstanceExtensionsKHR", s.instanceExts) ||
      !RequiredExtensions("xrGetVulkanDeviceExtensionsKHR", s.deviceExts) ||
      !LoadXr("xrGetVulkanGraphicsDeviceKHR", s.getPhysical)) {
    Shutdown();
    return false;
  }
  if (info.enabledExtensionCount == 2) {
    LoadXr("xrRequestDisplayRefreshRateFB", s.requestRate);
    LoadXr("xrEnumerateDisplayRefreshRatesFB", s.enumerateRates);
    LoadXr("xrGetDisplayRefreshRateFB", s.currentRate);
  }
  return true;
}

const std::vector<std::string>& InstanceExtensions() { return s.instanceExts; }
const std::vector<std::string>& DeviceExtensions() { return s.deviceExts; }
bool SupportsVulkanVersion(uint32_t apiVersion) {
  auto v = XR_MAKE_VERSION(VK_VERSION_MAJOR(apiVersion), VK_VERSION_MINOR(apiVersion), 0);
  return v >= s.requirements.minApiVersionSupported && v <= s.requirements.maxApiVersionSupported;
}
VkPhysicalDevice PhysicalDevice(VkInstance instance) {
  VkPhysicalDevice result = VK_NULL_HANDLE;
  if (s.getPhysical) Check(s.getPhysical(s.instance, s.system, instance, &result), "select Vulkan adapter");
  return result;
}
bool Bind(VkInstance instance, VkPhysicalDevice physical, VkDevice device, uint32_t family,
          uint32_t queueIndex, PFN_vkGetInstanceProcAddr getProc) {
  if (!s.instance || s.session || physical != PhysicalDevice(instance) || !getProc) return false;
  s.physical = physical;
  s.formatProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(
      getProc(instance, "vkGetPhysicalDeviceFormatProperties"));
  auto devProc = reinterpret_cast<PFN_vkGetDeviceProcAddr>(getProc(instance, "vkGetDeviceProcAddr"));
  if (!devProc || !s.formatProperties) return false;
  s.barrier = reinterpret_cast<PFN_vkCmdPipelineBarrier>(devProc(device, "vkCmdPipelineBarrier"));
  s.copy = reinterpret_cast<PFN_vkCmdCopyImage>(devProc(device, "vkCmdCopyImage"));
  s.blit = reinterpret_cast<PFN_vkCmdBlitImage>(devProc(device, "vkCmdBlitImage"));
  if (!s.barrier || !s.copy || !s.blit) return false;
  XrGraphicsBindingVulkanKHR vk{XR_TYPE_GRAPHICS_BINDING_VULKAN_KHR};
  vk.instance = instance;
  vk.physicalDevice = physical;
  vk.device = device;
  vk.queueFamilyIndex = family;
  vk.queueIndex = queueIndex;
  XrSessionCreateInfo session{XR_TYPE_SESSION_CREATE_INFO};
  session.next = &vk;
  session.systemId = s.system;
  if (!Check(xrCreateSession(s.instance, &session, &s.session), "create Vulkan session")) return false;
  uint32_t count = 0;
  if (!Check(xrEnumerateEnvironmentBlendModes(s.instance, s.system, stereo, 0, &count, nullptr),
             "enumerate blends") ||
      !count)
    return false;
  std::vector<XrEnvironmentBlendMode> blends(count);
  if (!Check(xrEnumerateEnvironmentBlendModes(s.instance, s.system, stereo, count, &count, blends.data()),
             "enumerate blends"))
    return false;
  if (std::find(blends.begin(), blends.end(), s.blend) == blends.end()) s.blend = blends[0];
  XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
  space.poseInReferenceSpace.orientation = identity;
  space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
  if (!Check(xrCreateReferenceSpace(s.session, &space, &s.local), "create LOCAL space")) return false;
  space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
  if (!Check(xrCreateReferenceSpace(s.session, &space, &s.head), "create VIEW space")) return false;
  XrViewConfigurationView views[2]{{XR_TYPE_VIEW_CONFIGURATION_VIEW}, {XR_TYPE_VIEW_CONFIGURATION_VIEW}};
  if (!Check(xrEnumerateViewConfigurationViews(s.instance, s.system, stereo, 2, &count, views),
             "get stereo configuration") ||
      count != 2 || !ChooseFormat())
    return false;
  XrSystemProperties system{XR_TYPE_SYSTEM_PROPERTIES};
  auto getProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
      getProc(instance, "vkGetPhysicalDeviceProperties"));
  if (!getProperties || !Check(xrGetSystemProperties(s.instance, s.system, &system), "get system properties"))
    return false;
  VkPhysicalDeviceProperties deviceProperties;
  getProperties(physical, &deviceProperties);
  double scale = 1.0;
  if (const char* setting = std::getenv("NG2_VR_SCALE"); setting && !ParseEyeScale(setting, scale))
    std::fprintf(stderr, "OpenXR: invalid NG2_VR_SCALE; using 1.0 (valid range 0.25 to 1.5)\n");
  for (uint32_t i = 0; i < 2; ++i)
    if (!CreateChain(i, views[i], system.graphicsProperties, deviceProperties.limits, scale)) return false;
  for (uint32_t i = 0; i < 2; ++i)
    s.eyeExtents[i] = {s.chains[i].width, s.chains[i].height};
  std::fprintf(stderr, "OpenXR: Vulkan stereo %ux%u / %ux%u, format %d\n", s.chains[0].width,
               s.chains[0].height, s.chains[1].width, s.chains[1].height, int(s.format));
  return true;
}

VkExtent2D EyeExtent(uint32_t eye) {
  return eye < s.eyeExtents.size() ? s.eyeExtents[eye] : VkExtent2D{};
}

int64_t PeriodNs() { return s.frame.predictedDisplayPeriod; }
bool BeginFrame(Eye (&eyes)[2]) {
  if (!s.session || s.open || s.lost) return false;
  PollEvents();
  if (!s.running || s.lost) return false;
  XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO};
  XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};
  s.waitStart = State::Clock::now();
  if (!Check(xrWaitFrame(s.session, &wait, &s.frame), "wait frame")) return false;
  s.waitEnd = State::Clock::now();
  if (!Check(xrBeginFrame(s.session, &begin), "begin frame"))
    return false;
  s.open = true;
  auto skip = [] {
    EndFrame();
    return false;
  };
  if (!s.frame.shouldRender) return skip();
  XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};
  locate.displayTime = s.frame.predictedDisplayTime;
  locate.space = s.local;
  locate.viewConfigurationType = stereo;
  XrViewState status{XR_TYPE_VIEW_STATE};
  uint32_t count = 0;
  constexpr auto valid = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;
  if (!Check(xrLocateViews(s.session, &locate, &status, 2, &count, s.views), "locate stereo views") ||
      count != 2 || (status.viewStateFlags & valid) != valid)
    return skip();
  XrSpaceLocation head{XR_TYPE_SPACE_LOCATION};
  constexpr auto poseValid = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
  if (!Check(xrLocateSpace(s.head, s.local, locate.displayTime, &head), "locate head") ||
      (head.locationFlags & poseValid) != poseValid)
    return skip();
  if (!s.centered || (s.recenterAt && locate.displayTime >= s.recenterAt)) {
    s.center = LevelTrackingOrigin(head.pose);
    s.centered = true;
    s.recenterAt = 0;
  }
  for (uint32_t i = 0; i < 2; ++i) {
    auto& c = s.chains[i];
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    XrSwapchainImageWaitInfo waitImage{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    waitImage.timeout = XR_INFINITE_DURATION;
    if (!Check(xrAcquireSwapchainImage(c.handle, &acquire, &c.index), "acquire image")) return skip();
    auto waited = xrWaitSwapchainImage(c.handle, &waitImage);
    if (waited != XR_SUCCESS) {
      Check(waited, "wait image");
      s.lost = true;
      return skip();
    }
    c.writable = true;
    if (c.index >= c.images.size()) return skip();
    const auto p = PoseInSpace(s.center, s.views[i].pose);
    const auto inHead = PoseInSpace(head.pose, s.views[i].pose);
    auto f = s.views[i].fov;
    eyes[i] = {{p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w},
               {p.position.x, p.position.y, p.position.z},
               f.angleLeft,
               f.angleRight,
               f.angleUp,
               f.angleDown,
               c.width,
               c.height,
               {inHead.orientation.x, inHead.orientation.y, inHead.orientation.z, inHead.orientation.w},
               {inHead.position.x, inHead.position.y, inHead.position.z}};
  }
  s.imageReady = State::Clock::now();
  return true;
}

bool BlitEye(uint32_t eye, VkCommandBuffer commands, VkImage source, VkFormat format, uint32_t width,
             uint32_t height) {
  if (!s.open || eye >= 2 || !commands || !source || !width || !height) return false;
  auto& c = s.chains[eye];
  if (!c.writable || c.recorded) return false;
  if (format != s.lastFormat) {
    VkFormatProperties p{};
    s.formatProperties(s.physical, format, &p);
    s.srcFeatures = p.optimalTilingFeatures;
    s.lastFormat = format;
  }
  const bool bgra = (format == VK_FORMAT_B8G8R8A8_UNORM || format == VK_FORMAT_B8G8R8A8_SRGB) &&
                    (s.format == VK_FORMAT_B8G8R8A8_UNORM || s.format == VK_FORMAT_B8G8R8A8_SRGB);
  const bool rgba = (format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_R8G8B8A8_SRGB) &&
                    (s.format == VK_FORMAT_R8G8B8A8_UNORM || s.format == VK_FORMAT_R8G8B8A8_SRGB);
  const bool copy = (bgra || rgba || format == s.format) && width == c.width && height == c.height;
  if (!copy && !(s.srcFeatures & VK_FORMAT_FEATURE_BLIT_SRC_BIT)) return false;
  VkImageMemoryBarrier transition{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  transition.image = c.images[c.index].image;
  transition.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  transition.srcQueueFamilyIndex = transition.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  transition.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  transition.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  transition.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  s.barrier(commands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
            nullptr, 1, &transition);
  VkImageSubresourceLayers layers{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  if (copy) {
    VkImageCopy region{layers, {}, layers, {}, {width, height, 1}};
    s.copy(commands, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, transition.image, transition.newLayout, 1,
           &region);
  } else {
    VkImageBlit region{};
    region.srcSubresource = region.dstSubresource = layers;
    region.srcOffsets[1] = {int32_t(width), int32_t(height), 1};
    region.dstOffsets[1] = {int32_t(c.width), int32_t(c.height), 1};
    auto filter = (s.srcFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) ? VK_FILTER_LINEAR
                                                                                      : VK_FILTER_NEAREST;
    s.blit(commands, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, transition.image, transition.newLayout, 1,
           &region, filter);
  }
  transition.oldLayout = transition.newLayout;
  transition.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  transition.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  transition.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  s.barrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0,
            nullptr, 0, nullptr, 1, &transition);
  c.recorded = true;
  return true;
}

bool EndFrame() {
  if (!s.open) return false;
  const auto releaseStart = State::Clock::now();
  XrCompositionLayerProjectionView views[2]{{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},
                                            {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
  bool complete = true;
  for (unsigned i = 0; i < 2; ++i) {
    auto& c = s.chains[i];
    complete = complete && c.recorded;
    if (c.writable) {
      XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
      if (!Check(xrReleaseSwapchainImage(c.handle, &release), "release eye image")) complete = false;
    }
    c.writable = c.recorded = false;
    views[i].pose = s.views[i].pose;
    views[i].fov = s.views[i].fov;
    views[i].subImage.swapchain = c.handle;
    views[i].subImage.imageRect.extent = {int32_t(c.width), int32_t(c.height)};
  }
  XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
  layer.space = s.local;
  layer.viewCount = 2;
  layer.views = views;
  auto* header = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
  XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
  end.displayTime = s.frame.predictedDisplayTime;
  end.environmentBlendMode = s.blend;
  if (complete) {
    end.layerCount = 1;
    end.layers = &header;
  }
  const auto endStart = State::Clock::now();
  const bool success = Check(xrEndFrame(s.session, &end), "end frame");
  if (complete && success) {
    s.stageTimes[0] += s.waitEnd - s.waitStart;
    s.stageTimes[1] += s.imageReady - s.waitEnd;
    s.stageTimes[2] += releaseStart - s.imageReady;
    s.stageTimes[3] += endStart - releaseStart;
    s.stageTimes[4] += State::Clock::now() - endStart;
    ++s.timedPairs;
  }
  s.open = false;
  RecordTiming(complete && success);
  return complete && success;
}

void Shutdown() {
  EndFrame();
  for (auto& c : s.chains)
    if (c.handle) xrDestroySwapchain(c.handle);
  if (s.head) xrDestroySpace(s.head);
  if (s.local) xrDestroySpace(s.local);
  if (s.session) xrDestroySession(s.session);
  if (s.instance) xrDestroyInstance(s.instance);
  s = State{};
}
}  // namespace ng2::vr
