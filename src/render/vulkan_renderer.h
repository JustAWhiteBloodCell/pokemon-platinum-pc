#pragma once

#include <deque>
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
	// A key only the class can make: its factory constructs through make_unique, which needs a public constructor.
	struct Made {
		explicit Made() = default;
	};

public:
	VulkanRenderer(Made, const VulkanDevice &device) : device_(&device) {}
	// So many draws can be under way at a time: more than one picture's at 10x (10 steps drawn for each one shown), so
	// that a draw rarely waits for the device, only endPicture for the picture before. Through a virtual GPU (Venus)
	// 3 held Vulkan to 11x, each draw waiting on one three back; 12 gives 42x (play.md, R1).
	static constexpr std::size_t kFrames = 12;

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
	[[nodiscard]] std::expected<void, Error> makePipelines();
	// The pass of edge marking and fog (types.h): its layout and set, which read `ids_`, `depth_`, `behind_` and `fogs_`, and its
	// pipeline.
	[[nodiscard]] std::expected<void, Error> makeEdgeLayout();
	[[nodiscard]] std::expected<void, Error> makeEdgePass();
	// Draws them with the pipelines from `firstPipeline` on, by Blend.
	void recordBatches(VkCommandBuffer commands, std::span<const Batch> batches, std::size_t firstPipeline);
	// Edge marking, fog and the shake over what `record` drew, for the screens that have one.
	void recordEdges(VkCommandBuffer commands, const Scene &scene, VkBuffer vertices, VkBuffer indices);
	void recordOver(VkCommandBuffer commands, const Scene &scene, VkBuffer vertices, VkBuffer indices);
	void record(VkCommandBuffer commands, const Scene &scene, VkBuffer vertices, VkBuffer indices);
	// Records with the function, submits, and waits for the device.
	[[nodiscard]] std::expected<void, Error> run(const std::function<void(VkCommandBuffer)> &recorder);
	// Room for `size` bytes in the staging ring, waiting only for copies that still read that room; its offset.
	[[nodiscard]] std::expected<VkDeviceSize, Error> stage(VkDeviceSize size);
	// Records with the function and submits, not waiting: a texture's copy from the staging ring.
	[[nodiscard]] std::expected<void, Error> submitCopy(const std::function<void(VkCommandBuffer)> &recorder,
														VkDeviceSize begin, VkDeviceSize end);
	// Lets go of the copies the device is done with.
	[[nodiscard]] std::expected<void, Error> retireCopies();

	const VulkanDevice *device_;
	Settings settings_;
	Extent extent_;
	VkFormat depthFormat_ = VK_FORMAT_D16_UNORM;
	Image color_;
	Image depth_;
	Image ids_;  // the polygon IDs drawn (Material::polygonId)
	Image fogs_;  // where the picture has fog (Material::fogged)
	Image behind_;  // a copy of color_ before edge marking, whose marked pixels mix with the color behind
	SetLayoutHandle setLayout_;
	LayoutHandle layout_;
	// By Blend: for a scene without fog, for one with, and for what is over the finished picture.
	static constexpr std::size_t kOverPipelines = 2 * kBlends;
	std::array<PipelineHandle, 3 * kBlends> pipelines_;
	SetLayoutHandle edgeSetLayout_;
	LayoutHandle edgeLayout_;
	std::array<PipelineHandle, 2> edgePipelines_;  // the second blends the picture over what is under it (Screen)
	SamplerHandle edgeSampler_;
	SetPoolHandle edgePool_;
	VkDescriptorSet edgeSet_ = VK_NULL_HANDLE;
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
	// Textures are copied from one staging ring, each copy submitted without a wait: through a virtual GPU (Venus)
	// a host buffer costs some 140 ms to make and a wait for the device some 90 ms (play.md, R1).
	static constexpr VkDeviceSize kStaging = VkDeviceSize{16} << 20;
	struct Copy {
		VkCommandBuffer commands = VK_NULL_HANDLE;
		FenceHandle done;
		VkDeviceSize begin = 0, end = 0;  // of the ring, read by the copy
	};
	std::optional<Buffer> staging_;
	VkDeviceSize head_ = 0;
	std::deque<Copy> copies_;  // oldest first
	std::vector<FenceHandle> spareFences_;
	PoolHandle copyPool_;
	std::unique_ptr<TextureData> white_;
};

}  // namespace pt::render
