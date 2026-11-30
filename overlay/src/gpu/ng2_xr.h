#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <vulkan/vulkan_core.h>

namespace ng2::vr {
struct Eye {
  // OpenXR metres, +Y up and -Z forward, relative to the level tracking origin.
  float orientation[4], position[3];
  float angleLeft, angleRight, angleUp, angleDown;
  uint32_t width, height;
  // Same eye relative to the current VIEW space at predicted display time.
  float orientationInHead[4]{0, 0, 0, 1}, positionInHead[3]{};
};

bool Requested();
bool Initialize();
const std::vector<std::string>& InstanceExtensions();
const std::vector<std::string>& DeviceExtensions();
bool SupportsVulkanVersion(uint32_t apiVersion);
VkPhysicalDevice PhysicalDevice(VkInstance instance);
bool Bind(VkInstance instance, VkPhysicalDevice physical, VkDevice device, uint32_t family,
          uint32_t queueIndex, PFN_vkGetInstanceProcAddr getProc);
// Actual per-eye swapchain size, available after Bind succeeds and until Shutdown.
// Returns {0,0} outside this interval or for an invalid eye.
VkExtent2D EyeExtent(uint32_t eye);

// Called on one render thread. BeginFrame handles non-rendering frames internally.
bool BeginFrame(Eye (&eyes)[2]);
int64_t PeriodNs();
// Source must be single-sampled, in TRANSFER_SRC_OPTIMAL and support TRANSFER_SRC.
// Record both blits, submit the commands on the bound queue, then call EndFrame.
bool BlitEye(uint32_t eye, VkCommandBuffer commands, VkImage source, VkFormat format, uint32_t width,
             uint32_t height);
// True only if a complete stereo projection layer was submitted successfully.
bool EndFrame();
void Shutdown();
}  // namespace ng2::vr
