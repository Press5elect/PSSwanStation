/*
 * PSSwanStation - frame generation's still guard (fg_blend.frag) on the PC, on lavapipe.
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later
 * (The Vulkan scaffolding is the hdr test's, ps5/tests/hdr.)
 *
 * fg_blend.frag is drawn as display.cpp's generation draws it (a linear sampler, the four
 * pictures: the frame before, this one, the chosen movement, the cut) over made pictures:
 *   - a still, dithered picture (a ramp with the PS1's 4x4 dither, this frame one code off the
 *     frame before here and there) under a false movement of a fraction of a pixel, as the
 *     movement search finds in dither: with the guard the made picture is the two mixed in place;
 *     without it, it is fetched from in between pixels, and two made pictures with two different
 *     false movements differ from each other (the shimmer). The guard must take both away;
 *   - a real move of 8 pixels, a move of one pixel of a checked pattern, the debug view, and the
 *     still picture with the movement not believed: the guard must change nothing there;
 *   - a picture ahead of this frame (phase 1.5) over the still picture: this frame.
 *   fg_still_test <folder with fsr_vertex.spv and fg_blend.spv>
 */
#include <vulkan/vulkan.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#define VKC(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) { std::fprintf(stderr, "%s: %d\n", #x, (int)r_); std::exit(2); } } while (0)

static const uint32_t W = 256, H = 64;

static VkInstance instance;
static VkPhysicalDevice gpu;
static VkDevice device;
static VkQueue queue;

static uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags want)
{
	VkPhysicalDeviceMemoryProperties p;
	vkGetPhysicalDeviceMemoryProperties(gpu, &p);
	for (uint32_t i = 0; i < p.memoryTypeCount; i++)
		if ((bits & (1u << i)) && (p.memoryTypes[i].propertyFlags & want) == want)
			return i;
	std::fprintf(stderr, "no memory type\n");
	std::exit(2);
}

struct Image
{
	VkImage image;
	VkDeviceMemory memory;
	VkImageView view;
	uint32_t w, h;
	size_t texel;
};

static Image makeImage(VkFormat format, uint32_t w, uint32_t h, size_t texel, VkImageUsageFlags usage)
{
	Image im{};
	im.w = w;
	im.h = h;
	im.texel = texel;
	VkImageCreateInfo ci{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
	ci.imageType = VK_IMAGE_TYPE_2D;
	ci.format = format;
	ci.extent = { w, h, 1 };
	ci.mipLevels = 1;
	ci.arrayLayers = 1;
	ci.samples = VK_SAMPLE_COUNT_1_BIT;
	ci.tiling = VK_IMAGE_TILING_OPTIMAL;
	ci.usage = usage;
	VKC(vkCreateImage(device, &ci, nullptr, &im.image));
	VkMemoryRequirements req;
	vkGetImageMemoryRequirements(device, im.image, &req);
	VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
	ai.allocationSize = req.size;
	ai.memoryTypeIndex = memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
	VKC(vkAllocateMemory(device, &ai, nullptr, &im.memory));
	VKC(vkBindImageMemory(device, im.image, im.memory, 0));
	VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
	vi.image = im.image;
	vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
	vi.format = format;
	vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
	VKC(vkCreateImageView(device, &vi, nullptr, &im.view));
	return im;
}

struct Buffer
{
	VkBuffer buffer;
	VkDeviceMemory memory;
	void *mapped;
};

static Buffer makeBuffer(VkDeviceSize size, VkBufferUsageFlags usage)
{
	Buffer b{};
	VkBufferCreateInfo ci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
	ci.size = size;
	ci.usage = usage;
	VKC(vkCreateBuffer(device, &ci, nullptr, &b.buffer));
	VkMemoryRequirements req;
	vkGetBufferMemoryRequirements(device, b.buffer, &req);
	VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
	ai.allocationSize = req.size;
	ai.memoryTypeIndex = memoryType(req.memoryTypeBits,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
	VKC(vkAllocateMemory(device, &ai, nullptr, &b.memory));
	VKC(vkBindBufferMemory(device, b.buffer, b.memory, 0));
	VKC(vkMapMemory(device, b.memory, 0, size, 0, &b.mapped));
	return b;
}

static void barrier(VkCommandBuffer cmd, VkImage image, VkAccessFlags srcAccess, VkAccessFlags dstAccess,
		VkImageLayout from, VkImageLayout to, VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage)
{
	VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
	b.srcAccessMask = srcAccess;
	b.dstAccessMask = dstAccess;
	b.oldLayout = from;
	b.newLayout = to;
	b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	b.image = image;
	b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
	vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

static VkShaderModule shader(const std::string& path)
{
	std::ifstream f(path, std::ios::binary);
	std::vector<char> code((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	if (code.empty())
	{
		std::fprintf(stderr, "no %s\n", path.c_str());
		std::exit(2);
	}
	VkShaderModuleCreateInfo ci{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
	ci.codeSize = code.size();
	ci.pCode = reinterpret_cast<const uint32_t *>(code.data());
	VkShaderModule m;
	VKC(vkCreateShaderModule(device, &ci, nullptr, &m));
	return m;
}

struct Push
{
	float size[4];
	float blend[4];	// phase, debug view, cut known, still limit
};

static VkCommandBuffer cmd;
static VkPipeline pipeline;
static VkPipelineLayout layout;
static VkDescriptorSet set;
static Image before, now, chosen, cut, target;
static Buffer up, down;

static void upload(Image& im, const void *data)
{
	const size_t bytes = (size_t)im.w * im.h * im.texel;
	std::memcpy(up.mapped, data, bytes);
	VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
	VKC(vkResetCommandBuffer(cmd, 0));
	VKC(vkBeginCommandBuffer(cmd, &bi));
	barrier(cmd, im.image, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
			VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
	VkBufferImageCopy region{};
	region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
	region.imageExtent = { im.w, im.h, 1 };
	vkCmdCopyBufferToImage(cmd, up.buffer, im.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
	barrier(cmd, im.image, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
			VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
	VKC(vkEndCommandBuffer(cmd));
	VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
	si.commandBufferCount = 1;
	si.pCommandBuffers = &cmd;
	VKC(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
	VKC(vkQueueWaitIdle(queue));
}

// fg_blend.frag drawn once: the made picture, RGBA bytes.
static std::vector<uint8_t> draw(float phase, float debug, float limit)
{
	VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
	VKC(vkResetCommandBuffer(cmd, 0));
	VKC(vkBeginCommandBuffer(cmd, &bi));
	barrier(cmd, target.image, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
			VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
			VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
	VkRenderingAttachmentInfo att{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
	att.imageView = target.view;
	att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
	ri.renderArea = { { 0, 0 }, { W, H } };
	ri.layerCount = 1;
	ri.colorAttachmentCount = 1;
	ri.pColorAttachments = &att;
	vkCmdBeginRendering(cmd, &ri);
	VkViewport viewport{ 0, 0, float(W), float(H), 0, 1 };
	VkRect2D scissor{ { 0, 0 }, { W, H } };
	vkCmdSetViewport(cmd, 0, 1, &viewport);
	vkCmdSetScissor(cmd, 0, 1, &scissor);
	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
	vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
	const Push push = { { 1.f / W, 1.f / H, 0, 0 }, { phase, debug, 1.f, limit } };
	vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
	vkCmdDraw(cmd, 3, 1, 0, 0);
	vkCmdEndRendering(cmd);
	barrier(cmd, target.image, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
			VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
			VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
	VkBufferImageCopy region{};
	region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
	region.imageExtent = { W, H, 1 };
	vkCmdCopyImageToBuffer(cmd, target.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, down.buffer, 1, &region);
	VKC(vkEndCommandBuffer(cmd));
	VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
	si.commandBufferCount = 1;
	si.pCommandBuffers = &cmd;
	VKC(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
	VKC(vkQueueWaitIdle(queue));
	const uint8_t *p = static_cast<const uint8_t *>(down.mapped);
	return std::vector<uint8_t>(p, p + W * H * 4);
}

// The PS1's dither (4x4, -4 to +3) over a ramp: the still picture's pixel.
static uint8_t dithered(uint32_t x, uint32_t y, int channel)
{
	static const int table[4][4] = { { -4, 0, -3, 1 }, { 2, -2, 3, -1 }, { -3, 1, -4, 0 }, { 3, -1, 2, -2 } };
	const int base = (int)(x * 255 / (W - 1)) / 8 * 8 + 4 + channel * 16;	// 5-bit steps, as the PS1 draws
	return (uint8_t)std::clamp(base + table[y & 3][x & 3], 0, 255);
}

// A checked pattern (4x4 squares of 40 and 200): a move of one pixel changes it a lot.
static uint8_t checked(int x, int y)
{
	return ((x >> 2) + (y >> 2)) & 1 ? 200 : 40;
}

static void setMovement(float vx, float vy, float believed, bool alternate)
{
	std::vector<float> m(W * H * 4);
	for (uint32_t y = 0; y < H; y++)
		for (uint32_t x = 0; x < W; x++)
		{
			// The false movement in dither: a fraction of a pixel, its way changing from place to place.
			const float flip = alternate && ((x / 3 + y / 5) & 1) ? -1.f : 1.f;
			float *p = &m[(y * W + x) * 4];
			p[0] = flip * vx / W;
			p[1] = flip * vy / H;
			p[2] = believed;
			p[3] = 0;
		}
	upload(chosen, m.data());
}

static int failures = 0;
static void check(bool ok, const char *what)
{
	std::printf("  %-78s %s\n", what, ok ? "ok" : "FAIL");
	failures += !ok;
}

struct Diff
{
	int most;
	double mean;
};

static Diff compare(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, uint32_t margin = 3)
{
	Diff d{ 0, 0 };
	size_t n = 0;
	for (uint32_t y = margin; y < H - margin; y++)
		for (uint32_t x = margin; x < W - margin; x++)
			for (int c = 0; c < 3; c++)
			{
				const int v = std::abs((int)a[(y * W + x) * 4 + c] - (int)b[(y * W + x) * 4 + c]);
				d.most = std::max(d.most, v);
				d.mean += v;
				n++;
			}
	d.mean /= (double)n;
	return d;
}

int main(int argc, char **argv)
{
	const std::string dir = argc > 1 ? argv[1] : "./";
	VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO };
	app.apiVersion = VK_API_VERSION_1_3;
	VkInstanceCreateInfo ici{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
	ici.pApplicationInfo = &app;
	const char *validation = "VK_LAYER_KHRONOS_validation";
	uint32_t layerCount = 0;
	vkEnumerateInstanceLayerProperties(&layerCount, nullptr);
	std::vector<VkLayerProperties> layers(layerCount);
	vkEnumerateInstanceLayerProperties(&layerCount, layers.data());
	bool validate = false;
	for (const auto& l : layers)
		validate = validate || std::strcmp(l.layerName, validation) == 0;
	if (validate)
	{
		ici.enabledLayerCount = 1;
		ici.ppEnabledLayerNames = &validation;
	}
	std::printf("fg-still on the PC: the validation layer %s\n", validate ? "on" : "not installed");
	VKC(vkCreateInstance(&ici, nullptr, &instance));
	uint32_t n = 1;
	vkEnumeratePhysicalDevices(instance, &n, &gpu);
	if (n == 0)
	{
		std::printf("fg-still on the PC: NOT RUN (no Vulkan device)\n");
		return 0;
	}
	float priority = 1.0f;
	VkDeviceQueueCreateInfo qci{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
	qci.queueFamilyIndex = 0;
	qci.queueCount = 1;
	qci.pQueuePriorities = &priority;
	VkPhysicalDeviceVulkan13Features f13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
	f13.dynamicRendering = VK_TRUE;
	VkDeviceCreateInfo dci{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
	dci.pNext = &f13;
	dci.queueCreateInfoCount = 1;
	dci.pQueueCreateInfos = &qci;
	VKC(vkCreateDevice(gpu, &dci, nullptr, &device));
	vkGetDeviceQueue(device, 0, 0, &queue);

	const VkImageUsageFlags sampled = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	before = makeImage(VK_FORMAT_R8G8B8A8_UNORM, W, H, 4, sampled);
	now = makeImage(VK_FORMAT_R8G8B8A8_UNORM, W, H, 4, sampled);
	chosen = makeImage(VK_FORMAT_R32G32B32A32_SFLOAT, W, H, 16, sampled);
	cut = makeImage(VK_FORMAT_R8G8B8A8_UNORM, 1, 1, 4, sampled);
	target = makeImage(VK_FORMAT_R8G8B8A8_UNORM, W, H, 4,
			VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
	up = makeBuffer(W * H * 16, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
	down = makeBuffer(W * H * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT);

	// As display.cpp's generation: linear, clamped.
	VkSamplerCreateInfo sci{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
	sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
	sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sci.maxAnisotropy = 1.f;
	VkSampler sampler;
	VKC(vkCreateSampler(device, &sci, nullptr, &sampler));
	VkDescriptorSetLayoutBinding bindings[4];
	for (uint32_t i = 0; i < 4; i++)
		bindings[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
	VkDescriptorSetLayoutCreateInfo dlci{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
	dlci.bindingCount = 4;
	dlci.pBindings = bindings;
	VkDescriptorSetLayout setLayout;
	VKC(vkCreateDescriptorSetLayout(device, &dlci, nullptr, &setLayout));
	VkPushConstantRange push{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push) };
	VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
	plci.setLayoutCount = 1;
	plci.pSetLayouts = &setLayout;
	plci.pushConstantRangeCount = 1;
	plci.pPushConstantRanges = &push;
	VKC(vkCreatePipelineLayout(device, &plci, nullptr, &layout));
	VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 };
	VkDescriptorPoolCreateInfo dpci{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
	dpci.maxSets = 1;
	dpci.poolSizeCount = 1;
	dpci.pPoolSizes = &ps;
	VkDescriptorPool pool;
	VKC(vkCreateDescriptorPool(device, &dpci, nullptr, &pool));
	VkDescriptorSetAllocateInfo dsai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
	dsai.descriptorPool = pool;
	dsai.descriptorSetCount = 1;
	dsai.pSetLayouts = &setLayout;
	VKC(vkAllocateDescriptorSets(device, &dsai, &set));
	const Image *images[4] = { &before, &now, &chosen, &cut };
	VkDescriptorImageInfo infos[4];
	VkWriteDescriptorSet writes[4] = {};
	for (int i = 0; i < 4; i++)
	{
		infos[i] = { sampler, images[i]->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
		writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[i].dstSet = set;
		writes[i].dstBinding = (uint32_t)i;
		writes[i].descriptorCount = 1;
		writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		writes[i].pImageInfo = &infos[i];
	}
	vkUpdateDescriptorSets(device, 4, writes, 0, nullptr);

	VkPipelineShaderStageCreateInfo stages[2] = {
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT,
				shader(dir + "fsr_vertex.spv"), "main", nullptr },
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT,
				shader(dir + "fg_blend.spv"), "main", nullptr },
	};
	VkPipelineVertexInputStateCreateInfo vin{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
	VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
	ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkPipelineViewportStateCreateInfo vp{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
	vp.viewportCount = vp.scissorCount = 1;
	VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
	rs.cullMode = VK_CULL_MODE_NONE;
	rs.lineWidth = 1.0f;
	VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
	ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	VkPipelineColorBlendAttachmentState cba{};
	cba.colorWriteMask = 0xF;
	VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
	cb.attachmentCount = 1;
	cb.pAttachments = &cba;
	VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
	VkPipelineDynamicStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
	ds.dynamicStateCount = 2;
	ds.pDynamicStates = dyn;
	const VkFormat out = VK_FORMAT_R8G8B8A8_UNORM;
	VkPipelineRenderingCreateInfo rci{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
	rci.colorAttachmentCount = 1;
	rci.pColorAttachmentFormats = &out;
	VkGraphicsPipelineCreateInfo gci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
	gci.pNext = &rci;
	gci.stageCount = 2;
	gci.pStages = stages;
	gci.pVertexInputState = &vin;
	gci.pInputAssemblyState = &ia;
	gci.pViewportState = &vp;
	gci.pRasterizationState = &rs;
	gci.pMultisampleState = &ms;
	gci.pColorBlendState = &cb;
	gci.pDynamicState = &ds;
	gci.layout = layout;
	VKC(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gci, nullptr, &pipeline));
	VkCommandPoolCreateInfo cpci{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
	cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
	VkCommandPool cmdPool;
	VKC(vkCreateCommandPool(device, &cpci, nullptr, &cmdPool));
	VkCommandBufferAllocateInfo cbai{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
	cbai.commandPool = cmdPool;
	cbai.commandBufferCount = 1;
	VKC(vkAllocateCommandBuffers(device, &cbai, &cmd));

	const float limit = 6.f / 255.f;	// display.cpp's stillGuardLimit()
	const uint8_t noCut[4] = { 0, 0, 0, 255 };
	upload(cut, noCut);

	// The still, dithered picture; this frame one code off here and there (the GPU's rounding).
	std::vector<uint8_t> a(W * H * 4), b(W * H * 4), ideal(W * H * 4);
	for (uint32_t y = 0; y < H; y++)
		for (uint32_t x = 0; x < W; x++)
			for (int c = 0; c < 4; c++)
			{
				const uint8_t v = c == 3 ? 255 : dithered(x, y, c);
				a[(y * W + x) * 4 + c] = v;
				b[(y * W + x) * 4 + c] = c < 3 && ((x * 7 + y * 13 + c) % 11) == 0 ? (uint8_t)std::min(v + 1, 255) : v;
				ideal[(y * W + x) * 4 + c] = (uint8_t)std::lround((a[(y * W + x) * 4 + c] + b[(y * W + x) * 4 + c]) / 2.0);
			}
	upload(before, a.data());
	upload(now, b.data());

	std::printf("a still, dithered picture under a false movement (0.6 px, its way changing from place to place)\n");
	setMovement(0.6f, 0.3f, 1.f, true);
	const std::vector<uint8_t> offOne = draw(0.5f, 0.f, 0.f), onOne = draw(0.5f, 0.f, limit);
	setMovement(-0.4f, 0.5f, 1.f, true);
	const std::vector<uint8_t> offTwo = draw(0.5f, 0.f, 0.f), onTwo = draw(0.5f, 0.f, limit);
	const Diff offIdeal = compare(offOne, ideal), onIdeal = compare(onOne, ideal);
	const Diff offShimmer = compare(offOne, offTwo), onShimmer = compare(onOne, onTwo);
	std::printf("    against the two mixed in place: without the guard most %d, mean %.3f; with it most %d, mean %.3f\n",
			offIdeal.most, offIdeal.mean, onIdeal.most, onIdeal.mean);
	std::printf("    two made pictures, two false movements: without the guard most %d, mean %.3f; with it most %d, mean %.3f\n",
			offShimmer.most, offShimmer.mean, onShimmer.most, onShimmer.mean);
	check(onIdeal.most <= 1, "with the guard: the two mixed in place, within a code");
	check(onShimmer.most == 0, "with the guard: no shimmer between made pictures");
	check(offShimmer.mean > onShimmer.mean && offIdeal.mean > onIdeal.mean,
			"without the guard the same pictures are worse (the test sees the problem)");

	std::printf("a picture ahead of this frame (phase 1.5) over the still picture\n");
	setMovement(0.6f, 0.3f, 1.f, true);
	check(compare(draw(1.5f, 0.f, limit), b).most == 0, "with the guard: this frame as it is");

	std::printf("the guard changes nothing where it must not\n");
	setMovement(0.6f, 0.3f, 1.f, true);
	check(compare(draw(0.5f, 1.f, 0.f), draw(0.5f, 1.f, limit)).most == 0, "the debug view: as without the guard");
	// A real move of 8 pixels: the picture moved, the movement known.
	std::vector<uint8_t> moved(W * H * 4);
	for (uint32_t y = 0; y < H; y++)
		for (uint32_t x = 0; x < W; x++)
			for (int c = 0; c < 4; c++)
				moved[(y * W + x) * 4 + c] = a[(y * W + std::min<uint32_t>(x >= 8 ? x - 8 : 0, W - 1)) * 4 + c];
	upload(now, moved.data());
	setMovement(8.f, 0.f, 1.f, false);
	check(compare(draw(0.5f, 0.f, 0.f), draw(0.5f, 0.f, limit), 0).most == 0, "a move of 8 pixels: as without the guard");
	// A checked pattern moved by one pixel: small enough for the guard's movement, but the pixels change.
	std::vector<uint8_t> c0(W * H * 4), c1(W * H * 4);
	for (uint32_t y = 0; y < H; y++)
		for (uint32_t x = 0; x < W; x++)
			for (int c = 0; c < 4; c++)
			{
				c0[(y * W + x) * 4 + c] = c == 3 ? 255 : checked((int)x, (int)y);
				c1[(y * W + x) * 4 + c] = c == 3 ? 255 : checked((int)x - 1, (int)y);
			}
	upload(before, c0.data());
	upload(now, c1.data());
	setMovement(1.f, 0.f, 1.f, false);
	check(compare(draw(0.5f, 0.f, 0.f), draw(0.5f, 0.f, limit), 0).most == 0,
			"a checked pattern moved by one pixel: as without the guard");
	// The still picture with the movement not believed: the guard mixes in place, within a code of
	// the nearer frame (the two differ by one code at most).
	upload(before, a.data());
	upload(now, b.data());
	setMovement(0.f, 0.f, 0.f, false);
	check(compare(draw(0.25f, 0.f, limit), a).most <= 1, "the still picture, nothing believed: within a code of the nearer frame");

	std::printf("fg-still on the PC: %s\n", failures ? "FAILED" : "PASS");
	return failures ? 1 : 0;
}
