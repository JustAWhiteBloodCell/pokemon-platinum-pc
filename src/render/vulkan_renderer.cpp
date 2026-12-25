#include "render/vulkan_renderer.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

#include "render/vulkan_renderer_parts.h"

namespace pt::render {

namespace {

using vulkan_parts::kColor;
using vulkan_parts::kIds;

// 32 bits where it can be drawn into and sampled (by edge marking), which is nearly everywhere; 16 always can.
VkFormat depthFormat(const VulkanDevice &device) {
	VkFormatProperties properties;
	vkGetPhysicalDeviceFormatProperties(device.physical(), VK_FORMAT_D32_SFLOAT, &properties);
	constexpr VkFormatFeatureFlags kNeeded =
		VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
	return (properties.optimalTilingFeatures & kNeeded) == kNeeded
			   ? VK_FORMAT_D32_SFLOAT
			   : VK_FORMAT_D16_UNORM;
}

constexpr VkDeviceSize kLeastBuffer = 64 * 1024;  // bytes

// Replaces the buffer if it is too small, and copies the data in.
std::expected<void, Error> upload(const VulkanDevice &device, std::optional<Buffer> &buffer,
								  std::span<const std::byte> data, VkBufferUsageFlags usage) {
	if (!buffer || buffer->size < data.size()) {
		// With room, as the next picture may need a little more.
		auto made = makeHostBuffer(device, std::max<VkDeviceSize>(data.size() + data.size() / 2, kLeastBuffer), usage);
		if (!made) {
			return std::unexpected(made.error());
		}
		buffer = std::move(*made);
	}
	std::memcpy(buffer->mapped, data.data(), data.size());
	return {};
}

}  // namespace

std::expected<std::unique_ptr<Backend>, Error> VulkanDevice::makeBackend(const Settings &settings) const {
	return VulkanRenderer::make(*this, settings);
}

std::expected<std::unique_ptr<VulkanRenderer>, Error> VulkanRenderer::make(const VulkanDevice &device,
																			const Settings &settings) {
	auto made = std::make_unique<VulkanRenderer>(Made{}, device);
	VulkanRenderer &renderer = *made;
	renderer.settings_ = settings;
	renderer.extent_ = extentOf(settings);
	renderer.depthFormat_ = depthFormat(device);
	auto color = makeImage(device, renderer.extent_, kColor,
						   VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
	auto depth = makeImage(device, renderer.extent_, renderer.depthFormat_,
						   VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
	auto ids = makeImage(device, renderer.extent_, kIds, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
						 VK_IMAGE_ASPECT_COLOR_BIT);
	auto fogs = makeImage(device, renderer.extent_, kIds, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
						  VK_IMAGE_ASPECT_COLOR_BIT);
	auto behind = makeImage(device, renderer.extent_, kColor, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
							VK_IMAGE_ASPECT_COLOR_BIT);
	for (const auto *image : {&color, &depth, &ids, &fogs, &behind}) {
		if (!*image) {
			return std::unexpected(image->error());
		}
	}
	renderer.color_ = std::move(*color);
	renderer.depth_ = std::move(*depth);
	renderer.ids_ = std::move(*ids);
	renderer.fogs_ = std::move(*fogs);
	renderer.behind_ = std::move(*behind);
	if (auto done = renderer.makePipelines(); !done) {
		return std::unexpected(done.error());
	}
	if (auto done = renderer.makeEdgePass(); !done) {
		return std::unexpected(done.error());
	}

	const auto makePool = [&](PoolHandle &handle, VkCommandPoolCreateFlags flags) -> std::expected<void, Error> {
		VkCommandPoolCreateInfo info{};
		info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
		info.flags = flags;
		info.queueFamilyIndex = device.family();
		VkCommandPool pool = VK_NULL_HANDLE;
		if (const VkResult r = vkCreateCommandPool(device.get(), &info, nullptr, &pool); r != VK_SUCCESS) {
			return failed("vkCreateCommandPool", r);
		}
		handle = PoolHandle(device.get(), pool);
		return {};
	};
	const auto makeFence = [&](FenceHandle &handle, VkFenceCreateFlags flags) -> std::expected<void, Error> {
		VkFenceCreateInfo info{};
		info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
		info.flags = flags;
		VkFence fence = VK_NULL_HANDLE;
		if (const VkResult r = vkCreateFence(device.get(), &info, nullptr, &fence); r != VK_SUCCESS) {
			return failed("vkCreateFence", r);
		}
		handle = FenceHandle(device.get(), fence);
		return {};
	};
	if (auto done = makePool(renderer.pool_, 0); !done) {
		return std::unexpected(done.error());
	}
	if (auto done = makePool(renderer.framePool_, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT); !done) {
		return std::unexpected(done.error());
	}
	if (auto done = makeFence(renderer.fence_, 0); !done) {
		return std::unexpected(done.error());
	}
	if (auto done = makePool(renderer.copyPool_, 0); !done) {
		return std::unexpected(done.error());
	}
	auto staging = makeHostBuffer(device, kStaging, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
	if (!staging) {
		return std::unexpected(staging.error());
	}
	renderer.staging_ = std::move(*staging);
	for (Frame &frame : renderer.frames_) {
		if (auto done = makeFence(frame.done, VK_FENCE_CREATE_SIGNALED_BIT); !done) {
			return std::unexpected(done.error());
		}
		VkCommandBufferAllocateInfo allocate{};
		allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
		allocate.commandPool = renderer.framePool_.get();
		allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		allocate.commandBufferCount = 1;
		if (const VkResult r = vkAllocateCommandBuffers(device.get(), &allocate, &frame.commands); r != VK_SUCCESS) {
			return failed("vkAllocateCommandBuffers", r);
		}
	}
	auto white = renderer.makeTexture({{1, 1}, {kOpaque, kOpaque, kOpaque, kOpaque}}, {});
	if (!white) {
		return std::unexpected(white.error());
	}
	renderer.white_ = std::move(*white);
	return made;
}


std::expected<void, Error> VulkanRenderer::draw(const Scene &scene) {
	Frame &frame = frames_[next_];
	const VkFence fence = frame.done.get();
	if (const VkResult r = vkWaitForFences(device_->get(), 1, &fence, VK_TRUE, UINT64_MAX); r != VK_SUCCESS) {
		return failed("vkWaitForFences", r);
	}
	VkBuffer vertices = VK_NULL_HANDLE, indices = VK_NULL_HANDLE;
	if (!scene.indices.empty()) {
		auto sent = upload(*device_, frame.vertices, std::as_bytes(scene.vertices), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
		if (!sent) {
			return sent;
		}
		sent = upload(*device_, frame.indices, std::as_bytes(scene.indices), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
		if (!sent) {
			return sent;
		}
		vertices = frame.vertices->handle.get();
		indices = frame.indices->handle.get();
	}
	if (const VkResult r = vkResetCommandBuffer(frame.commands, 0); r != VK_SUCCESS) {
		return failed("vkResetCommandBuffer", r);
	}
	VkCommandBufferBeginInfo begin{};
	begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (const VkResult r = vkBeginCommandBuffer(frame.commands, &begin); r != VK_SUCCESS) {
		return failed("vkBeginCommandBuffer", r);
	}
	record(frame.commands, scene, vertices, indices);
	if (const VkResult r = vkEndCommandBuffer(frame.commands); r != VK_SUCCESS) {
		return failed("vkEndCommandBuffer", r);
	}
	VkSubmitInfo submit{};
	submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submit.commandBufferCount = 1;
	submit.pCommandBuffers = &frame.commands;
	// Only now, so that what fails before leaves the frame free.
	vkResetFences(device_->get(), 1, &fence);
	device_->submitted();
	if (const VkResult r = vkQueueSubmit(device_->queue(), 1, &submit, fence); r != VK_SUCCESS) {
		return failed("vkQueueSubmit", r);
	}
	next_ = (next_ + 1) % frames_.size();
	++drawsSince_;
	drawn_ = true;
	return {};
}

std::expected<void, Error> VulkanRenderer::endPicture() {
	// After as many draws as there are frames, each frame was waited for before it was used again: the last picture's
	// draws are done already, and its frame holds a newer one.
	if (pictured_ && drawsSince_ < kFrames) {
		const VkFence fence = frames_[*pictured_].done.get();
		if (const VkResult r = vkWaitForFences(device_->get(), 1, &fence, VK_TRUE, UINT64_MAX); r != VK_SUCCESS) {
			return failed("vkWaitForFences", r);
		}
	}
	if (drawsSince_ > 0) {
		pictured_ = (next_ + kFrames - 1) % kFrames;
	}
	drawsSince_ = 0;
	return {};
}

std::expected<void, Error> VulkanRenderer::wait() {
	std::array<VkFence, kFrames> fences{};
	std::ranges::transform(frames_, fences.begin(), [](const Frame &frame) { return frame.done.get(); });
	if (const VkResult r = vkWaitForFences(device_->get(), kFrames, fences.data(), VK_TRUE, UINT64_MAX); r != VK_SUCCESS) {
		return failed("vkWaitForFences", r);
	}
	return {};
}


std::expected<Picture, Error> VulkanRenderer::read() {
	if (!drawn_) {
		return std::unexpected(Error{"nothing has been drawn to read"});
	}
	Picture picture{extent_, std::vector<std::uint8_t>(std::size_t{extent_.width} * extent_.height * kRgbaBytes)};
	auto readback = makeHostBuffer(*device_, picture.rgba.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT);
	if (!readback) {
		return std::unexpected(readback.error());
	}
	// Submitted after every draw, on the same queue: the barrier waits for them.
	const auto done = run([&](VkCommandBuffer commands) {
		transition(commands, color_.handle.get(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
				   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
		VkBufferImageCopy region{};
		region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
		region.imageExtent = {extent_.width, extent_.height, 1};
		vkCmdCopyImageToBuffer(commands, color_.handle.get(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
							   readback->handle.get(), 1, &region);
		VkMemoryBarrier2 toHost{};
		toHost.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
		toHost.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
		toHost.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
		toHost.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
		toHost.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
		VkDependencyInfo dependency{};
		dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
		dependency.memoryBarrierCount = 1;
		dependency.pMemoryBarriers = &toHost;
		vkCmdPipelineBarrier2(commands, &dependency);
	});
	if (!done) {
		return std::unexpected(done.error());
	}
	std::memcpy(picture.rgba.data(), readback->mapped, picture.rgba.size());
	return picture;
}

}  // namespace pt::render
