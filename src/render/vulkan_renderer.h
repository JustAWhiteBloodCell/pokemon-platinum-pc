#pragma once

#include <functional>
#include <optional>

#include "render/vulkan.h"

namespace pt::render {

struct VulkanTexture final : TextureData {
	explicit VulkanTexture(const VulkanDevice &made) : device(&made) {}
	VulkanTexture(const VulkanTexture &) = delete;
	VulkanTexture &operator=(const VulkanTexture &) = delete;
	// A picture that is still being drawn may use it.
	~VulkanTexture() override { device->settle(); }
	const VulkanDevice *device;
	Image image;
	SamplerHandle sampler;
	SetPoolHandle pool;
	VkDescriptorSet set = VK_NULL_HANDLE;
};

class VulkanRenderer final : public Backend {
public:
	// So many pictures can be under way at a time. At 10x, several steps are drawn for each one shown.
	static constexpr std::size_t kFrames = 3;

	~VulkanRenderer() override { device_->settle(); }
	[[nodiscard]] static std::expected<std::unique_ptr<VulkanRenderer>, Error> make(const VulkanDevice &device,
																				  const Settings &settings);

	[[nodiscard]] std::expected<std::unique_ptr<TextureData>, Error> makeTexture(const Picture &picture,
																				 const Sampling &sampling) override;
	[[nodiscard]] std::expected<void, Error> draw(const Scene &scene) override;
	[[nodiscard]] std::expected<Picture, Error> read() override;
	[[nodiscard]] std::expected<void, Error> wait() override;
	[[nodiscard]] std::expected<void, Error> endPicture() override;

	// What was drawn last, in TRANSFER_SRC layout once the commands submitted so far are done. Commands submitted
	// after a draw on the same queue may read it after a barrier.
	VkImage image() const { return color_.handle.get(); }
	bool drawn() const { return drawn_; }

private:
	explicit VulkanRenderer(const VulkanDevice &device) : device_(&device) {}
	[[nodiscard]] std::expected<void, Error> makePipelines();
	void record(VkCommandBuffer commands, const Scene &scene, VkBuffer vertices, VkBuffer indices);
	// Records with the function, submits, and waits for the device.
	[[nodiscard]] std::expected<void, Error> run(const std::function<void(VkCommandBuffer)> &recorder);

	const VulkanDevice *device_;
	Settings settings_;
	Extent extent_;
	VkFormat depthFormat_ = VK_FORMAT_D16_UNORM;
	Image color_;
	Image depth_;
	SetLayoutHandle setLayout_;
	LayoutHandle layout_;
	std::array<PipelineHandle, kBlends> pipelines_;
	// What is sent for each picture, and what says that the device is done with it.
	struct Frame {
		std::optional<Buffer> vertices, indices;
		VkCommandBuffer commands = VK_NULL_HANDLE;
		FenceHandle done;  // signalled when it is free
	};
	std::array<Frame, kFrames> frames_;
	std::size_t next_ = 0;
	// The frame of the last draw of the last picture ended, and how many draws came since.
	std::optional<std::size_t> pictured_;
	std::size_t drawsSince_ = 0;
	bool drawn_ = false;  // else the image holds nothing, in no layout
	PoolHandle framePool_;
	PoolHandle pool_;  // for run
	FenceHandle fence_;
	std::unique_ptr<TextureData> white_;
};

}  // namespace pt::render
