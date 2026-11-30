#pragma once

#include <plume_vulkan.h>

namespace ng2::vr {

// Native commands must run outside Plume's lazily opened render pass.
inline VkCommandBuffer CommandBuffer(plume::RenderCommandList* commands) {
  auto* native = static_cast<plume::VulkanCommandList*>(commands);
  native->endActiveRenderPass();
  return native->vk;
}

inline VkImage Image(const plume::RenderTexture* texture) {
  return static_cast<const plume::VulkanTexture*>(texture)->vk;
}

}  // namespace ng2::vr
