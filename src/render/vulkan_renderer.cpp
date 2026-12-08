#include "render/vulkan_renderer.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace pt::render {

namespace {

// Plain UNORM: the picture's values are blended and stored as they are, without gamma.
constexpr VkFormat kColor = VK_FORMAT_R8G8B8A8_UNORM;

constexpr std::uint32_t kVertexCode[] =
#include "color.vert.inc"
	;
constexpr std::uint32_t kFragmentCode[] =
#include "color.frag.inc"
	;

// 32 bits where it can be drawn into, which is nearly everywhere; 16 always can.
VkFormat depthFormat(const VulkanDevice &device) {
	VkFormatProperties properties;
	vkGetPhysicalDeviceFormatProperties(device.physical(), VK_FORMAT_D32_SFLOAT, &properties);
	return (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0
			   ? VK_FORMAT_D32_SFLOAT
			   : VK_FORMAT_D16_UNORM;
}

std::expected<ShaderHandle, Error> makeShader(const VulkanDevice &device, std::span<const std::uint32_t> code) {
	VkShaderModuleCreateInfo info{};
	info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	info.codeSize = code.size_bytes();
	info.pCode = code.data();
	VkShaderModule shader = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateShaderModule(device.get(), &info, nullptr, &shader); r != VK_SUCCESS) {
		return failed("vkCreateShaderModule", r);
	}
	return ShaderHandle(device.get(), shader);
}

constexpr VkDeviceSize kLeastBuffer = 64 * 1024;  // bytes
constexpr VkDeviceSize kCopyAlign = 16;  // a copy's offset must be a multiple of the texel size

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
	std::unique_ptr<VulkanRenderer> made(new VulkanRenderer(device));
	VulkanRenderer &renderer = *made;
	renderer.settings_ = settings;
	renderer.extent_ = extentOf(settings);
	renderer.depthFormat_ = depthFormat(device);
	auto color = makeImage(device, renderer.extent_, kColor,
						   VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
	auto depth = makeImage(device, renderer.extent_, renderer.depthFormat_, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
						   VK_IMAGE_ASPECT_DEPTH_BIT);
	if (!color || !depth) {
		return std::unexpected(!color ? color.error() : depth.error());
	}
	renderer.color_ = std::move(*color);
	renderer.depth_ = std::move(*depth);
	if (auto done = renderer.makePipelines(); !done) {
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

std::expected<void, Error> VulkanRenderer::makePipelines() {
	auto vertex = makeShader(*device_, kVertexCode);
	auto fragment = makeShader(*device_, kFragmentCode);
	if (!vertex || !fragment) {
		return std::unexpected(!vertex ? vertex.error() : fragment.error());
	}
	VkDescriptorSetLayoutBinding slot{};
	slot.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	slot.descriptorCount = 1;
	slot.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	VkDescriptorSetLayoutCreateInfo setInfo{};
	setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	setInfo.bindingCount = 1;
	setInfo.pBindings = &slot;
	VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateDescriptorSetLayout(device_->get(), &setInfo, nullptr, &setLayout); r != VK_SUCCESS) {
		return failed("vkCreateDescriptorSetLayout", r);
	}
	setLayout_ = SetLayoutHandle(device_->get(), setLayout);
	const VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Matrix)};
	VkPipelineLayoutCreateInfo layoutInfo{};
	layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	layoutInfo.setLayoutCount = 1;
	layoutInfo.pSetLayouts = &setLayout;
	layoutInfo.pushConstantRangeCount = 1;
	layoutInfo.pPushConstantRanges = &push;
	VkPipelineLayout layout = VK_NULL_HANDLE;
	if (const VkResult r = vkCreatePipelineLayout(device_->get(), &layoutInfo, nullptr, &layout); r != VK_SUCCESS) {
		return failed("vkCreatePipelineLayout", r);
	}
	layout_ = LayoutHandle(device_->get(), layout);

	std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
	for (auto &stage : stages) {
		stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stage.pName = "main";
	}
	stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	stages[0].module = vertex->get();
	stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	stages[1].module = fragment->get();
	const VkVertexInputBindingDescription binding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
	const std::array<VkVertexInputAttributeDescription, 3> attributes{{
		{kPositionInput, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
		{kColorInput, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, color)},
		{kUvInput, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)},
	}};
	VkPipelineVertexInputStateCreateInfo input{};
	input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
	input.vertexBindingDescriptionCount = 1;
	input.pVertexBindingDescriptions = &binding;
	input.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(attributes.size());
	input.pVertexAttributeDescriptions = attributes.data();
	VkPipelineInputAssemblyStateCreateInfo assembly{};
	assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
	assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkPipelineViewportStateCreateInfo view{};
	view.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
	view.viewportCount = view.scissorCount = 1;
	VkPipelineRasterizationStateCreateInfo raster{};
	raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
	raster.polygonMode = VK_POLYGON_MODE_FILL;
	raster.cullMode = VK_CULL_MODE_NONE;
	raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
	raster.lineWidth = 1;
	VkPipelineMultisampleStateCreateInfo multisample{};
	multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	VkPipelineDepthStencilStateCreateInfo depth{};
	depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
	depth.depthTestEnable = depth.depthWriteEnable = VK_TRUE;
	depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
	VkPipelineColorBlendAttachmentState attachment{};
	attachment.colorWriteMask =
		VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
	// Blending leaves the picture's alpha alone.
	attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
	attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	attachment.colorBlendOp = VK_BLEND_OP_ADD;
	attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
	attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
	attachment.alphaBlendOp = VK_BLEND_OP_ADD;
	VkPipelineColorBlendStateCreateInfo blend{};
	blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	blend.attachmentCount = 1;
	blend.pAttachments = &attachment;
	const std::array<VkDynamicState, 2> dynamicStates{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
	VkPipelineDynamicStateCreateInfo dynamic{};
	dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
	dynamic.dynamicStateCount = static_cast<std::uint32_t>(dynamicStates.size());
	dynamic.pDynamicStates = dynamicStates.data();
	VkPipelineRenderingCreateInfo rendering{};
	rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
	rendering.colorAttachmentCount = 1;
	rendering.pColorAttachmentFormats = &kColor;
	rendering.depthAttachmentFormat = depthFormat_;

	VkGraphicsPipelineCreateInfo info{};
	info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
	info.pNext = &rendering;
	info.stageCount = static_cast<std::uint32_t>(stages.size());
	info.pStages = stages.data();
	info.pVertexInputState = &input;
	info.pInputAssemblyState = &assembly;
	info.pViewportState = &view;
	info.pRasterizationState = &raster;
	info.pMultisampleState = &multisample;
	info.pDepthStencilState = &depth;
	info.pColorBlendState = &blend;
	info.pDynamicState = &dynamic;
	info.layout = layout;
	for (std::size_t mode = 0; mode < kBlends; ++mode) {
		attachment.blendEnable = static_cast<Blend>(mode) == Blend::None ? VK_FALSE : VK_TRUE;
		VkPipeline pipeline = VK_NULL_HANDLE;
		if (const VkResult r = vkCreateGraphicsPipelines(device_->get(), VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);
			r != VK_SUCCESS) {
			return failed("vkCreateGraphicsPipelines", r);
		}
		pipelines_[mode] = PipelineHandle(device_->get(), pipeline);
	}
	return {};
}

void VulkanRenderer::record(VkCommandBuffer commands, const Scene &scene, VkBuffer vertices, VkBuffer indices) {
	transition(commands, color_.handle.get(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	transition(commands, depth_.handle.get(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
			   VK_IMAGE_ASPECT_DEPTH_BIT);
	VkRenderingAttachmentInfo color{};
	color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
	color.imageView = color_.view.get();
	color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;  // each screen is cleared below
	color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	VkRenderingAttachmentInfo depth{};
	depth.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
	depth.imageView = depth_.view.get();
	depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
	depth.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	VkRenderingInfo info{};
	info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
	info.renderArea = {{0, 0}, {extent_.width, extent_.height}};
	info.layerCount = 1;
	info.colorAttachmentCount = 1;
	info.pColorAttachments = &color;
	info.pDepthAttachment = &depth;
	vkCmdBeginRendering(commands, &info);
	if (vertices != VK_NULL_HANDLE) {
		const VkDeviceSize offset = 0;
		vkCmdBindVertexBuffers(commands, 0, 1, &vertices, &offset);
		vkCmdBindIndexBuffer(commands, indices, 0, VK_INDEX_TYPE_UINT32);
	}
	const std::uint32_t width = extent_.width, height = kDsScreen.height * settings_.scale;
	const std::size_t screens = screensOf(settings_.layout);
	for (std::size_t s = 0; s < screens; ++s) {
		const Screen &screen = s == 0 ? scene.main : scene.other;
		const auto top = static_cast<std::int32_t>(height * s);
		const VkViewport viewport{0, static_cast<float>(top), static_cast<float>(width), static_cast<float>(height), 0, 1};
		const VkRect2D rect{{0, top}, {width, height}};
		vkCmdSetViewport(commands, 0, 1, &viewport);
		vkCmdSetScissor(commands, 0, 1, &rect);
		std::array<VkClearAttachment, 2> clears{};
		clears[0].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		std::memcpy(clears[0].clearValue.color.float32, screen.clear.data(), sizeof(screen.clear));
		clears[1].aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
		clears[1].clearValue.depthStencil.depth = 1;
		const VkClearRect area{rect, 0, 1};
		vkCmdClearAttachments(commands, static_cast<std::uint32_t>(clears.size()), clears.data(), 1, &area);
		vkCmdPushConstants(commands, layout_.get(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Matrix), screen.transform.data());
		// Only what is not as in the batch before.
		const Material *last = nullptr;
		for (const Batch &batch : screen.batches) {
			if (batch.count == 0) {
				continue;
			}
			const Material &material = batch.material;
			if (last == nullptr || last->blend != material.blend) {
				vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
								  pipelines_[static_cast<std::size_t>(material.blend)].get());
			}
			if (last == nullptr || last->texture != material.texture) {
				const TextureData &texture = material.texture != nullptr ? material.texture->data() : *white_;
				const VkDescriptorSet set = static_cast<const VulkanTexture &>(texture).set;
				vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_.get(), 0, 1, &set, 0, nullptr);
			}
			vkCmdDrawIndexed(commands, batch.count, 1, batch.first, 0, 0);
			last = &material;
		}
	}
	vkCmdEndRendering(commands);
	transition(commands, color_.handle.get(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
			   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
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
