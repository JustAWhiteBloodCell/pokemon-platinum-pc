#include "render/vulkan_renderer.h"

#include <algorithm>
#include <cstring>

#include "render/vulkan_renderer_parts.h"

namespace pt::render {

namespace {

using vulkan_parts::kColor;
using vulkan_parts::kIds;
constexpr float kIdScale = 255;

constexpr std::uint32_t kVertexCode[] =
#include "color.vert.inc"
	;
constexpr std::uint32_t kFragmentCode[] =
#include "color.frag.inc"
	;
constexpr std::uint32_t kEdgeVertexCode[] =
#include "edge.vert.inc"
	;
constexpr std::uint32_t kEdgeFragmentCode[] =
#include "edge.frag.inc"
	;
// The color shaders' push constants: the vertex shader's transform, then the fragment shader's (shaders/color.frag).
struct MaterialPush {
	std::uint32_t polygonId = 0, fogged = 0;
};
constexpr std::uint32_t kMaterialOffset = sizeof(Matrix);
// The finishing pass's (shaders/edge.frag).
struct EdgePush {
	std::array<std::uint32_t, kEdgeColors> colors{};
	std::int32_t dsPixel = 1, top = 0, bottom = 0;
	std::uint32_t marksEdges = 0, hasFog = 0;
	std::array<std::uint32_t, kFogEntries / 4> fogDensity{};
	std::int32_t fogOffset = 0, fogSlope = 0;
	std::uint32_t fogColor = 0;
	std::uint32_t laidOver = 0;
	std::int32_t shakeLines = 0, shakePixels = 0;
};
static_assert(sizeof(EdgePush) <= 128);  // what every Vulkan device takes
constexpr std::uint32_t kPlainTargets = 2;  // the color and the IDs; fog's flags are one more
constexpr std::uint32_t kEdgeCorners = 3;
constexpr std::uint32_t kEdgeInputs = 4;  // the IDs, depths, colors and fog flags edge.frag reads

EdgePush edgePushOf(const Screen &screen, std::uint32_t scale, std::int32_t top, std::uint32_t height) {
	EdgePush push;
	if (screen.edges) {
		push.marksEdges = 1;
		std::ranges::transform(screen.edges->colors, push.colors.begin(), packed);
	}
	if (screen.fog) {
		push.hasFog = 1;
		push.fogDensity = packedDensity(*screen.fog);
		push.fogOffset = screen.fog->offset;
		push.fogSlope = screen.fog->slope;
		push.fogColor = packedColor(*screen.fog);
	}
	push.laidOver = isLaidOver(screen) ? 1 : 0;
	push.shakeLines = isShaken(screen) ? screen.shake.lines : 0;
	push.shakePixels = screen.shake.pixels;
	push.dsPixel = static_cast<std::int32_t>(scale);
	push.top = top;
	push.bottom = top + static_cast<std::int32_t>(height);
	return push;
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

}  // namespace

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
	const std::array<VkPushConstantRange, 2> push{{{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Matrix)},
												  {VK_SHADER_STAGE_FRAGMENT_BIT, kMaterialOffset, sizeof(MaterialPush)}}};
	VkPipelineLayoutCreateInfo layoutInfo{};
	layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	layoutInfo.setLayoutCount = 1;
	layoutInfo.pSetLayouts = &setLayout;
	layoutInfo.pushConstantRangeCount = static_cast<std::uint32_t>(push.size());
	layoutInfo.pPushConstantRanges = push.data();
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
	// The polygon ID and the fog's flag, always blended: the shader's alpha tells which are kept beneath a pixel.
	VkPipelineColorBlendAttachmentState kept = attachment;
	kept.colorWriteMask = VK_COLOR_COMPONENT_R_BIT;
	kept.blendEnable = VK_TRUE;
	std::array<VkPipelineColorBlendAttachmentState, 3> attachments{attachment, kept, kept};
	VkPipelineColorBlendStateCreateInfo blend{};
	blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	blend.attachmentCount = static_cast<std::uint32_t>(attachments.size());
	blend.pAttachments = attachments.data();
	const std::array<VkDynamicState, 2> dynamicStates{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
	VkPipelineDynamicStateCreateInfo dynamic{};
	dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
	dynamic.dynamicStateCount = static_cast<std::uint32_t>(dynamicStates.size());
	dynamic.pDynamicStates = dynamicStates.data();
	VkPipelineRenderingCreateInfo rendering{};
	rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
	const std::array<VkFormat, 3> formats{kColor, kIds, kIds};
	rendering.colorAttachmentCount = static_cast<std::uint32_t>(formats.size());
	rendering.pColorAttachmentFormats = formats.data();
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
	for (std::size_t i = 0; i < pipelines_.size(); ++i) {
		const auto how = static_cast<Blend>(i % kBlends);
		attachments[0].blendEnable = how == Blend::None ? VK_FALSE : VK_TRUE;
		attachments[0].dstColorBlendFactor =
			how == Blend::Add ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		// The color added leaves the ID and the fog's flag beneath.
		attachments[1].colorWriteMask = attachments[2].colorWriteMask = how == Blend::Add ? 0 : VK_COLOR_COMPONENT_R_BIT;
		// A scene without fog has no target for its flags; what is over the finished picture has only the colors.
		const bool over = i >= kOverPipelines;
		blend.attachmentCount = rendering.colorAttachmentCount =
			over ? 1 : i < kBlends ? kPlainTargets : kPlainTargets + 1;
		depth.depthTestEnable = depth.depthWriteEnable = over ? VK_FALSE : VK_TRUE;
		rendering.depthAttachmentFormat = over ? VK_FORMAT_UNDEFINED : depthFormat_;
		VkPipeline pipeline = VK_NULL_HANDLE;
		if (const VkResult r = vkCreateGraphicsPipelines(device_->get(), VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);
			r != VK_SUCCESS) {
			return failed("vkCreateGraphicsPipelines", r);
		}
		pipelines_[i] = PipelineHandle(device_->get(), pipeline);
	}
	return {};
}

std::expected<void, Error> VulkanRenderer::makeEdgeLayout() {
	std::array<VkDescriptorSetLayoutBinding, kEdgeInputs> slots{};
	for (std::uint32_t i = 0; i < slots.size(); ++i) {
		slots[i].binding = i;
		slots[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		slots[i].descriptorCount = 1;
		slots[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	}
	VkDescriptorSetLayoutCreateInfo setInfo{};
	setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	setInfo.bindingCount = static_cast<std::uint32_t>(slots.size());
	setInfo.pBindings = slots.data();
	VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateDescriptorSetLayout(device_->get(), &setInfo, nullptr, &setLayout); r != VK_SUCCESS) {
		return failed("vkCreateDescriptorSetLayout", r);
	}
	edgeSetLayout_ = SetLayoutHandle(device_->get(), setLayout);
	const VkPushConstantRange push{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(EdgePush)};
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
	edgeLayout_ = LayoutHandle(device_->get(), layout);

	VkSamplerCreateInfo samplerInfo{};
	samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	samplerInfo.magFilter = samplerInfo.minFilter = VK_FILTER_NEAREST;
	samplerInfo.addressModeU = samplerInfo.addressModeV = samplerInfo.addressModeW =
		VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	VkSampler sampler = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateSampler(device_->get(), &samplerInfo, nullptr, &sampler); r != VK_SUCCESS) {
		return failed("vkCreateSampler", r);
	}
	edgeSampler_ = SamplerHandle(device_->get(), sampler);
	const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kEdgeInputs};
	VkDescriptorPoolCreateInfo poolInfo{};
	poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	poolInfo.maxSets = 1;
	poolInfo.poolSizeCount = 1;
	poolInfo.pPoolSizes = &size;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	if (const VkResult r = vkCreateDescriptorPool(device_->get(), &poolInfo, nullptr, &pool); r != VK_SUCCESS) {
		return failed("vkCreateDescriptorPool", r);
	}
	edgePool_ = SetPoolHandle(device_->get(), pool);
	VkDescriptorSetAllocateInfo allocate{};
	allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	allocate.descriptorPool = pool;
	allocate.descriptorSetCount = 1;
	allocate.pSetLayouts = &setLayout;
	if (const VkResult r = vkAllocateDescriptorSets(device_->get(), &allocate, &edgeSet_); r != VK_SUCCESS) {
		return failed("vkAllocateDescriptorSets", r);
	}
	const std::array<VkDescriptorImageInfo, kEdgeInputs> bound{{
		{sampler, ids_.view.get(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
		{sampler, depth_.view.get(), VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL},
		{sampler, behind_.view.get(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
		{sampler, fogs_.view.get(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
	}};
	std::array<VkWriteDescriptorSet, kEdgeInputs> writes{};
	for (std::uint32_t i = 0; i < writes.size(); ++i) {
		writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[i].dstSet = edgeSet_;
		writes[i].dstBinding = i;
		writes[i].descriptorCount = 1;
		writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		writes[i].pImageInfo = &bound[i];
	}
	vkUpdateDescriptorSets(device_->get(), static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
	return {};
}

std::expected<void, Error> VulkanRenderer::makeEdgePass() {
	if (auto made = makeEdgeLayout(); !made) {
		return made;
	}
	auto vertex = makeShader(*device_, kEdgeVertexCode);
	auto fragment = makeShader(*device_, kEdgeFragmentCode);
	if (!vertex || !fragment) {
		return std::unexpected(!vertex ? vertex.error() : fragment.error());
	}
	std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
	for (auto &stage : stages) {
		stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stage.pName = "main";
	}
	stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	stages[0].module = vertex->get();
	stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	stages[1].module = fragment->get();
	VkPipelineVertexInputStateCreateInfo input{};
	input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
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
	raster.lineWidth = 1;
	VkPipelineMultisampleStateCreateInfo multisample{};
	multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	VkPipelineColorBlendAttachmentState attachment{};
	attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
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
	info.pColorBlendState = &blend;
	info.pDynamicState = &dynamic;
	info.layout = edgeLayout_.get();
	attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
	attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	for (std::size_t i = 0; i < edgePipelines_.size(); ++i) {
		attachment.blendEnable = i == 0 ? VK_FALSE : VK_TRUE;
		VkPipeline pipeline = VK_NULL_HANDLE;
		if (const VkResult r = vkCreateGraphicsPipelines(device_->get(), VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);
			r != VK_SUCCESS) {
			return failed("vkCreateGraphicsPipelines", r);
		}
		edgePipelines_[i] = PipelineHandle(device_->get(), pipeline);
	}
	return {};
}

void VulkanRenderer::record(VkCommandBuffer commands, const Scene &scene, VkBuffer vertices, VkBuffer indices) {
	transition(commands, color_.handle.get(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	transition(commands, ids_.handle.get(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	const bool fog = hasFog(scene, settings_.layout);
	if (fog) {
		transition(commands, fogs_.handle.get(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	}
	transition(commands, depth_.handle.get(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
			   VK_IMAGE_ASPECT_DEPTH_BIT);
	const std::array<const Image *, 3> drawn{&color_, &ids_, &fogs_};
	std::array<VkRenderingAttachmentInfo, 3> colors{};
	for (std::size_t i = 0; i < colors.size(); ++i) {
		colors[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
		colors[i].imageView = drawn[i]->view.get();
		colors[i].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		colors[i].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;  // each screen is cleared below
		colors[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	}
	VkRenderingAttachmentInfo depth{};
	depth.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
	depth.imageView = depth_.view.get();
	depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
	depth.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;  // for edge marking and fog
	VkRenderingInfo info{};
	info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
	info.renderArea = {{0, 0}, {extent_.width, extent_.height}};
	info.layerCount = 1;
	info.colorAttachmentCount = fog ? kPlainTargets + 1 : kPlainTargets;
	info.pColorAttachments = colors.data();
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
		std::array<VkClearAttachment, 4> clears{};
		clears[0].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		std::memcpy(clears[0].clearValue.color.float32, screen.clear.data(), sizeof(screen.clear));
		clears[1].aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
		clears[1].clearValue.depthStencil.depth = 1;
		clears[2].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		clears[2].colorAttachment = 1;
		clears[2].clearValue.color.float32[0] = screen.edges ? screen.edges->clearId / kIdScale : 0;
		clears[3].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;  // no fog
		clears[3].colorAttachment = 2;
		const VkClearRect area{rect, 0, 1};
		vkCmdClearAttachments(commands, static_cast<std::uint32_t>(fog ? clears.size() : clears.size() - 1), clears.data(), 1,
							  &area);
		vkCmdPushConstants(commands, layout_.get(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Matrix), screen.transform.data());
		recordBatches(commands, screen.batches, fog ? kBlends : 0);
	}
	vkCmdEndRendering(commands);
	recordEdges(commands, scene, vertices, indices);
	recordOver(commands, scene, vertices, indices);
	transition(commands, color_.handle.get(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
			   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
}

void VulkanRenderer::recordBatches(VkCommandBuffer commands, std::span<const Batch> batches, std::size_t firstPipeline) {
	// Only what is not as in the batch before.
	const Material *last = nullptr;
	for (const Batch &batch : batches) {
		if (batch.count == 0) {
			continue;
		}
		const Material &material = batch.material;
		if (last == nullptr || last->blend != material.blend) {
			vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
							  pipelines_[static_cast<std::size_t>(material.blend) + firstPipeline].get());
		}
		if (last == nullptr || last->texture != material.texture) {
			const TextureData &texture = material.texture != nullptr ? material.texture->data() : *white_;
			const VkDescriptorSet set = static_cast<const VulkanTexture &>(texture).set;
			vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_.get(), 0, 1, &set, 0, nullptr);
		}
		if (last == nullptr || last->polygonId != material.polygonId || last->fogged != material.fogged) {
			const MaterialPush push{material.polygonId, material.fogged ? 1u : 0u};
			vkCmdPushConstants(commands, layout_.get(), VK_SHADER_STAGE_FRAGMENT_BIT, kMaterialOffset, sizeof push, &push);
		}
		vkCmdDrawIndexed(commands, batch.count, 1, batch.first, 0, 0);
		last = &material;
	}
}

void VulkanRenderer::recordOver(VkCommandBuffer commands, const Scene &scene, VkBuffer vertices, VkBuffer indices) {
	if (!hasOver(scene, settings_.layout) || vertices == VK_NULL_HANDLE) {
		return;
	}
	// After what was drawn before into the same picture.
	transition(commands, color_.handle.get(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
			   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	VkRenderingAttachmentInfo color{};
	color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
	color.imageView = color_.view.get();
	color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	VkRenderingInfo info{};
	info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
	info.renderArea = {{0, 0}, {extent_.width, extent_.height}};
	info.layerCount = 1;
	info.colorAttachmentCount = 1;
	info.pColorAttachments = &color;
	vkCmdBeginRendering(commands, &info);
	const VkDeviceSize offset = 0;
	vkCmdBindVertexBuffers(commands, 0, 1, &vertices, &offset);
	vkCmdBindIndexBuffer(commands, indices, 0, VK_INDEX_TYPE_UINT32);
	const std::uint32_t width = extent_.width, height = kDsScreen.height * settings_.scale;
	for (std::size_t s = 0; s < screensOf(settings_.layout); ++s) {
		const Screen &screen = s == 0 ? scene.main : scene.other;
		const auto top = static_cast<std::int32_t>(height * s);
		const VkViewport viewport{0, static_cast<float>(top), static_cast<float>(width), static_cast<float>(height), 0, 1};
		const VkRect2D rect{{0, top}, {width, height}};
		vkCmdSetViewport(commands, 0, 1, &viewport);
		vkCmdSetScissor(commands, 0, 1, &rect);
		vkCmdPushConstants(commands, layout_.get(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Matrix), screen.transform.data());
		recordBatches(commands, screen.over, kOverPipelines);
	}
	vkCmdEndRendering(commands);
}

void VulkanRenderer::recordEdges(VkCommandBuffer commands, const Scene &scene, VkBuffer vertices, VkBuffer indices) {
	const std::size_t screens = screensOf(settings_.layout);
	if (!isFinished(scene.main) && (screens < 2 || !isFinished(scene.other))) {
		return;
	}
	transition(commands, ids_.handle.get(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
			   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	transition(commands, fogs_.handle.get(),
			   hasFog(scene, settings_.layout) ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
			   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	transition(commands, depth_.handle.get(), VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
			   VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
	// The pass reads the colors drawn from a copy, as it writes over them.
	transition(commands, color_.handle.get(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
			   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	transition(commands, behind_.handle.get(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	VkImageCopy copy{};
	copy.srcSubresource = copy.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
	copy.extent = {extent_.width, extent_.height, 1};
	vkCmdCopyImage(commands, color_.handle.get(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, behind_.handle.get(),
				   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
	transition(commands, behind_.handle.get(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
			   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	transition(commands, color_.handle.get(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
			   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	VkRenderingAttachmentInfo color{};
	color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
	color.imageView = color_.view.get();
	color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	VkRenderingInfo info{};
	info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
	info.renderArea = {{0, 0}, {extent_.width, extent_.height}};
	info.layerCount = 1;
	info.colorAttachmentCount = 1;
	info.pColorAttachments = &color;
	vkCmdBeginRendering(commands, &info);
	const std::uint32_t width = extent_.width, height = kDsScreen.height * settings_.scale;
	for (std::size_t s = 0; s < screens; ++s) {
		const Screen &screen = s == 0 ? scene.main : scene.other;
		if (!isFinished(screen)) {
			continue;
		}
		const auto top = static_cast<std::int32_t>(height * s);
		const VkViewport viewport{0, static_cast<float>(top), static_cast<float>(width), static_cast<float>(height), 0, 1};
		const VkRect2D rect{{0, top}, {width, height}};
		vkCmdSetViewport(commands, 0, 1, &viewport);
		vkCmdSetScissor(commands, 0, 1, &rect);
		const bool laidOver = isLaidOver(screen);
		if (laidOver) {
			// The picture is in the copy: what is under it takes its place, and the pass blends it over that.
			VkClearAttachment clear{};
			clear.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			std::memcpy(clear.clearValue.color.float32, screen.clear.data(), sizeof(screen.clear));
			const VkClearRect area{rect, 0, 1};
			vkCmdClearAttachments(commands, 1, &clear, 1, &area);
			if (vertices != VK_NULL_HANDLE) {
				const VkDeviceSize offset = 0;
				vkCmdBindVertexBuffers(commands, 0, 1, &vertices, &offset);
				vkCmdBindIndexBuffer(commands, indices, 0, VK_INDEX_TYPE_UINT32);
				vkCmdPushConstants(commands, layout_.get(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Matrix),
								   screen.transform.data());
				recordBatches(commands, screen.under, kOverPipelines);
			}
		}
		vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, edgePipelines_[laidOver ? 1 : 0].get());
		vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, edgeLayout_.get(), 0, 1, &edgeSet_, 0,
								nullptr);
		const EdgePush push = edgePushOf(screen, settings_.scale, top, height);
		vkCmdPushConstants(commands, edgeLayout_.get(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push);
		vkCmdDraw(commands, kEdgeCorners, 1, 0, 0);
	}
	vkCmdEndRendering(commands);
}


}  // namespace pt::render
