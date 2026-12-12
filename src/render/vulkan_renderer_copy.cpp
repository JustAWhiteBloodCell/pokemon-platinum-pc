#include "render/vulkan_renderer.h"

#include <algorithm>
#include <cstring>

#include "render/vulkan_renderer_parts.h"

namespace pt::render {

namespace {

using vulkan_parts::kColor;
constexpr VkDeviceSize kCopyAlign = 16;  // a copy's offset must be a multiple of the texel size

}  // namespace

std::expected<void, Error> VulkanRenderer::run(const std::function<void(VkCommandBuffer)> &recorder) {
	if (const VkResult r = vkResetCommandPool(device_->get(), pool_.get(), 0); r != VK_SUCCESS) {
		return failed("vkResetCommandPool", r);
	}
	VkCommandBufferAllocateInfo allocate{};
	allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	allocate.commandPool = pool_.get();
	allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	allocate.commandBufferCount = 1;
	VkCommandBuffer commands = VK_NULL_HANDLE;
	if (const VkResult r = vkAllocateCommandBuffers(device_->get(), &allocate, &commands); r != VK_SUCCESS) {
		return failed("vkAllocateCommandBuffers", r);
	}
	const auto finish = [&]() -> std::expected<void, Error> {
		VkCommandBufferBeginInfo begin{};
		begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
		begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
		if (const VkResult r = vkBeginCommandBuffer(commands, &begin); r != VK_SUCCESS) {
			return failed("vkBeginCommandBuffer", r);
		}
		recorder(commands);
		if (const VkResult r = vkEndCommandBuffer(commands); r != VK_SUCCESS) {
			return failed("vkEndCommandBuffer", r);
		}
		VkSubmitInfo submit{};
		submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
		submit.commandBufferCount = 1;
		submit.pCommandBuffers = &commands;
		if (const VkResult r = vkQueueSubmit(device_->queue(), 1, &submit, fence_.get()); r != VK_SUCCESS) {
			return failed("vkQueueSubmit", r);
		}
		const VkFence fence = fence_.get();
		const VkResult waited = vkWaitForFences(device_->get(), 1, &fence, VK_TRUE, UINT64_MAX);
		vkResetFences(device_->get(), 1, &fence);
		return waited == VK_SUCCESS ? std::expected<void, Error>{} : failed("vkWaitForFences", waited);
	};
	const auto done = finish();
	vkFreeCommandBuffers(device_->get(), pool_.get(), 1, &commands);
	return done;
}

std::expected<VkDeviceSize, Error> VulkanRenderer::stage(VkDeviceSize size) {
	const VkDeviceSize need = (size + kCopyAlign - 1) / kCopyAlign * kCopyAlign;
	if (head_ + need > kStaging) {
		head_ = 0;
	}
	const auto overlaps = [&] {
		return std::ranges::any_of(copies_, [&](const Copy &c) { return c.begin < head_ + need && head_ < c.end; });
	};
	while (overlaps()) {
		const VkFence fence = copies_.front().done.get();
		if (const VkResult r = vkWaitForFences(device_->get(), 1, &fence, VK_TRUE, UINT64_MAX); r != VK_SUCCESS) {
			return failed("vkWaitForFences", r);
		}
		if (auto retired = retireCopies(); !retired) {
			return std::unexpected(retired.error());
		}
	}
	const VkDeviceSize at = head_;
	head_ += need;
	return at;
}

std::expected<void, Error> VulkanRenderer::retireCopies() {
	while (!copies_.empty()) {
		Copy &oldest = copies_.front();
		const VkFence fence = oldest.done.get();
		const VkResult r = vkGetFenceStatus(device_->get(), fence);
		if (r == VK_NOT_READY) {
			break;
		}
		if (r != VK_SUCCESS) {
			return failed("vkGetFenceStatus", r);
		}
		vkFreeCommandBuffers(device_->get(), copyPool_.get(), 1, &oldest.commands);
		vkResetFences(device_->get(), 1, &fence);
		spareFences_.push_back(std::move(oldest.done));
		copies_.pop_front();
	}
	return {};
}

std::expected<void, Error> VulkanRenderer::submitCopy(const std::function<void(VkCommandBuffer)> &recorder,
													   VkDeviceSize begin, VkDeviceSize end) {
	if (auto retired = retireCopies(); !retired) {
		return retired;
	}
	Copy copy;
	copy.begin = begin;
	copy.end = end;
	if (spareFences_.empty()) {
		VkFenceCreateInfo info{};
		info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
		VkFence fence = VK_NULL_HANDLE;
		if (const VkResult r = vkCreateFence(device_->get(), &info, nullptr, &fence); r != VK_SUCCESS) {
			return failed("vkCreateFence", r);
		}
		copy.done = FenceHandle(device_->get(), fence);
	} else {
		copy.done = std::move(spareFences_.back());
		spareFences_.pop_back();
	}
	VkCommandBufferAllocateInfo allocate{};
	allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	allocate.commandPool = copyPool_.get();
	allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	allocate.commandBufferCount = 1;
	if (const VkResult r = vkAllocateCommandBuffers(device_->get(), &allocate, &copy.commands); r != VK_SUCCESS) {
		spareFences_.push_back(std::move(copy.done));
		return failed("vkAllocateCommandBuffers", r);
	}
	const auto fail = [&](const char *what, VkResult r) {
		vkFreeCommandBuffers(device_->get(), copyPool_.get(), 1, &copy.commands);
		spareFences_.push_back(std::move(copy.done));
		return failed(what, r);
	};
	VkCommandBufferBeginInfo info{};
	info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (const VkResult r = vkBeginCommandBuffer(copy.commands, &info); r != VK_SUCCESS) {
		return fail("vkBeginCommandBuffer", r);
	}
	recorder(copy.commands);
	if (const VkResult r = vkEndCommandBuffer(copy.commands); r != VK_SUCCESS) {
		return fail("vkEndCommandBuffer", r);
	}
	VkSubmitInfo submit{};
	submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submit.commandBufferCount = 1;
	submit.pCommandBuffers = &copy.commands;
	device_->submitted();
	if (const VkResult r = vkQueueSubmit(device_->queue(), 1, &submit, copy.done.get()); r != VK_SUCCESS) {
		return fail("vkQueueSubmit", r);
	}
	copies_.push_back(std::move(copy));
	return {};
}

std::expected<std::unique_ptr<TextureData>, Error> VulkanRenderer::makeTexture(const Picture &picture,
																			   const Sampling &sampling) {
	const auto [width, height] = picture.extent;
	auto made = std::make_unique<VulkanTexture>(*device_);
	VulkanTexture &texture = *made;
	auto image = makeImage(*device_, picture.extent, kColor, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
						   VK_IMAGE_ASPECT_COLOR_BIT);
	if (!image) {
		return std::unexpected(image.error());
	}
	texture.image = std::move(*image);
	const VkImage handle = texture.image.handle.get();
	const auto record = [&](VkBuffer from, VkDeviceSize offset) {
		return [&, from, offset](VkCommandBuffer commands) {
			transition(commands, handle, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
			VkBufferImageCopy region{};
			region.bufferOffset = offset;
			region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
			region.imageExtent = {width, height, 1};
			vkCmdCopyBufferToImage(commands, from, handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
			transition(commands, handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
		};
	};
	std::expected<void, Error> copied;
	if (picture.rgba.size() <= kStaging && staging_) {
		auto offset = stage(picture.rgba.size());
		if (!offset) {
			return std::unexpected(offset.error());
		}
		std::memcpy(static_cast<std::byte *>(staging_->mapped) + *offset, picture.rgba.data(), picture.rgba.size());
		copied = submitCopy(record(staging_->handle.get(), *offset), *offset, *offset + picture.rgba.size());
	} else {
		// Larger than the ring (or the ring itself not made yet): a buffer of its own, waited for.
		auto staging = makeHostBuffer(*device_, picture.rgba.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
		if (!staging) {
			return std::unexpected(staging.error());
		}
		std::memcpy(staging->mapped, picture.rgba.data(), picture.rgba.size());
		copied = run(record(staging->handle.get(), 0));
	}
	if (!copied) {
		return std::unexpected(copied.error());
	}

	VkSamplerCreateInfo samplerInfo{};
	samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	samplerInfo.magFilter = samplerInfo.minFilter =
		sampling.filter == Filter::Linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
	samplerInfo.addressModeU = samplerInfo.addressModeV = samplerInfo.addressModeW =
		sampling.clamp ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
	VkSampler sampler = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateSampler(device_->get(), &samplerInfo, nullptr, &sampler); r != VK_SUCCESS) {
		return failed("vkCreateSampler", r);
	}
	texture.sampler = SamplerHandle(device_->get(), sampler);
	const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
	VkDescriptorPoolCreateInfo poolInfo{};
	poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	poolInfo.maxSets = 1;
	poolInfo.poolSizeCount = 1;
	poolInfo.pPoolSizes = &size;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateDescriptorPool(device_->get(), &poolInfo, nullptr, &pool); r != VK_SUCCESS) {
		return failed("vkCreateDescriptorPool", r);
	}
	texture.pool = SetPoolHandle(device_->get(), pool);
	const VkDescriptorSetLayout layout = setLayout_.get();
	VkDescriptorSetAllocateInfo allocate{};
	allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	allocate.descriptorPool = pool;
	allocate.descriptorSetCount = 1;
	allocate.pSetLayouts = &layout;
	if (const VkResult r = vkAllocateDescriptorSets(device_->get(), &allocate, &texture.set); r != VK_SUCCESS) {
		return failed("vkAllocateDescriptorSets", r);
	}
	const VkDescriptorImageInfo bound{sampler, texture.image.view.get(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
	VkWriteDescriptorSet write{};
	write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	write.dstSet = texture.set;
	write.descriptorCount = 1;
	write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	write.pImageInfo = &bound;
	vkUpdateDescriptorSets(device_->get(), 1, &write, 0, nullptr);
	return made;
}

}  // namespace pt::render
