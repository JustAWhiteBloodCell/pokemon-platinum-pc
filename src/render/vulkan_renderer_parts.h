#pragma once

#include "render/vulkan.h"

// What the Vulkan renderer's files share: vulkan_renderer.cpp, its pipelines and its copies.
namespace pt::render::vulkan_parts {

// Plain UNORM: the picture's values are blended and stored as they are, without gamma.
inline constexpr VkFormat kColor = VK_FORMAT_R8G8B8A8_UNORM;
// The polygon IDs edge marking compares (types.h, EdgeMarking), as ID / 255.
inline constexpr VkFormat kIds = VK_FORMAT_R8_UNORM;

}  // namespace pt::render::vulkan_parts
