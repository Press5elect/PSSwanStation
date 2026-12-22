/*
 * PSSwanStation - frame generation (optical flow, MihawkGen) through changes of the picture's size, on the PC.
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Drives third_party/ps5-framegen and third_party/mihawkgen as display.cpp does: pictures of one
 * size, then of another, and back, their shaders made through one pipeline cache that is kept. The
 * pictures must be exactly those made without a cache, frame for frame; how long each took to make
 * ready is printed. Then the cache's data as a file would hold it: whole, cut short, overwritten.
 *   fg_resize_test <network.fgw>
 */
#include "ps5_framegen.h"
#include "framegen.h"
#include <vulkan/vulkan.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#define VKC(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) { std::fprintf(stderr, "%s: %d\n", #x, (int)r_); std::exit(2); } } while (0)
using ps5::framegen::interpolator;

static VkInstance instance;
static VkPhysicalDevice gpu;
static VkDevice device;
static VkQueue queue;
static VkCommandPool pool;
static int validationErrors = 0;

static VKAPI_ATTR VkBool32 VKAPI_CALL said(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT,
		const VkDebugUtilsMessengerCallbackDataEXT *data, void *)
{
	// ps5-framegen's prepare() names shader reads in a barrier for transfers, as it came: harmless, and not ours.
	if (std::strstr(data->pMessage, "VUID-vkCmdPipelineBarrier-dstAccessMask-02816") && std::strstr(data->pMessage, "SHADER_READ"))
		return VK_FALSE;
	if (validationErrors++ < 5)
		std::fprintf(stderr, "validation: %s\n", data->pMessage);
	return VK_FALSE;
}

static void start()
{
	VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO };
	app.apiVersion = VK_API_VERSION_1_3;
	uint32_t n = 0;
	vkEnumerateInstanceLayerProperties(&n, nullptr);
	std::vector<VkLayerProperties> layers(n);
	vkEnumerateInstanceLayerProperties(&n, layers.data());
	bool have = false;
	for (const auto& l : layers)
		have |= !std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation");
	const char *layer = "VK_LAYER_KHRONOS_validation", *ext = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
	VkDebugUtilsMessengerCreateInfoEXT messenger{ VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT };
	messenger.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
	messenger.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
	messenger.pfnUserCallback = said;
	VkInstanceCreateInfo ii{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
	ii.pApplicationInfo = &app;
	if (have)
	{
		ii.enabledLayerCount = 1;
		ii.ppEnabledLayerNames = &layer;
		ii.enabledExtensionCount = 1;
		ii.ppEnabledExtensionNames = &ext;
	}
	VKC(vkCreateInstance(&ii, nullptr, &instance));
	if (have)
	{
		VkDebugUtilsMessengerEXT m;
		VKC(((PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"))(
				instance, &messenger, nullptr, &m));
	}
	n = 1;
	vkEnumeratePhysicalDevices(instance, &n, &gpu);
	if (n == 0) { std::puts("no Vulkan device"); std::exit(2); }
	VkPhysicalDeviceProperties props;
	vkGetPhysicalDeviceProperties(gpu, &props);
	std::printf("%s, validation %s\n", props.deviceName, have ? "on" : "off");
	const float one = 1.f;
	VkDeviceQueueCreateInfo qi{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
	qi.queueCount = 1;
	qi.pQueuePriorities = &one;
	VkPhysicalDeviceVulkan13Features f13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
	VkPhysicalDeviceVulkan12Features f12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &f13 };
	VkPhysicalDeviceFeatures2 f{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &f12 };
	vkGetPhysicalDeviceFeatures2(gpu, &f);
	VkDeviceCreateInfo di{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f };
	di.queueCreateInfoCount = 1;
	di.pQueueCreateInfos = &qi;
	VKC(vkCreateDevice(gpu, &di, nullptr, &device));
	vkGetDeviceQueue(device, 0, 0, &queue);
	VkCommandPoolCreateInfo pi{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
	VKC(vkCreateCommandPool(device, &pi, nullptr, &pool));
}

static double make(interpolator& fg, uint32_t w, uint32_t h, VkPipelineCache cache)
{
	std::string error;
	const auto t0 = std::chrono::steady_clock::now();
	if (!fg.create(gpu, device, w, h, error, interpolator::k_format, cache))
	{
		std::printf("create %u x %u: %s\n", w, h, error.c_str());
		std::exit(1);
	}
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

static VkBuffer buffer;
static VkDeviceMemory bufferMemory;
static uint8_t *bytes;

static void makeBuffer(VkDeviceSize size)
{
	VkBufferCreateInfo bi{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
	bi.size = size;
	bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	VKC(vkCreateBuffer(device, &bi, nullptr, &buffer));
	VkMemoryRequirements req;
	vkGetBufferMemoryRequirements(device, buffer, &req);
	VkPhysicalDeviceMemoryProperties mp;
	vkGetPhysicalDeviceMemoryProperties(gpu, &mp);
	const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
	ai.allocationSize = req.size;
	for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
		if ((req.memoryTypeBits >> i & 1) && (mp.memoryTypes[i].propertyFlags & want) == want)
			ai.memoryTypeIndex = i;
	VKC(vkAllocateMemory(device, &ai, nullptr, &bufferMemory));
	VKC(vkBindBufferMemory(device, buffer, bufferMemory, 0));
	VKC(vkMapMemory(device, bufferMemory, 0, VK_WHOLE_SIZE, 0, (void **)&bytes));
}

// Six frames of a scene that moves 6 pixels a frame over a still one; the made pictures, one after another.
static std::vector<uint8_t> run(interpolator& fg, uint32_t w, uint32_t h)
{
	std::vector<uint8_t> all;
	const size_t size = size_t(w) * h * 4;
	fg.set_generated(2);
	for (int frame = 0; frame < 6; frame++)
	{
		for (uint32_t y = 0; y < h; y++)
			for (uint32_t x = 0; x < w; x++)
			{
				uint8_t *p = bytes + (size_t(y) * w + x) * 4;
				const uint32_t mx = x + 6 * frame;
				const bool moving = y > h / 3;
				const uint32_t v = moving ? ((mx / 9 * 7919u) ^ (y / 7 * 104729u)) : (x / 5 * 31u + y / 3 * 17u);
				p[0] = uint8_t(v * 13); p[1] = uint8_t(v >> 2); p[2] = uint8_t(v * 5 + 40); p[3] = 255;
			}
		VkCommandBufferAllocateInfo ai{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
		ai.commandPool = pool;
		ai.commandBufferCount = 1;
		VkCommandBuffer cmd;
		VKC(vkAllocateCommandBuffers(device, &ai, &cmd));
		VkCommandBufferBeginInfo begin{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
		VKC(vkBeginCommandBuffer(cmd, &begin));
		fg.prepare(cmd);
		VkBufferImageCopy copy{};
		copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
		copy.imageExtent = { w, h, 1 };
		vkCmdCopyBufferToImage(cmd, buffer, fg.frame_image(), VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
		const bool made = fg.record(cmd, frame == 0);
		if (made != (frame != 0)) { std::printf("record() said %d at frame %d\n", made, frame); std::exit(1); }
		auto keep = [&](int i) {
			copy.bufferOffset = size * (1 + i);
			vkCmdCopyImageToBuffer(cmd, fg.output_image(), VK_IMAGE_LAYOUT_GENERAL, buffer, 1, &copy);
		};
		if (made)
		{
			keep(0);
			if (!fg.interpolate_next(cmd, 1)) { std::puts("no second picture"); std::exit(1); }
			keep(1);
		}
		VKC(vkEndCommandBuffer(cmd));
		VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
		si.commandBufferCount = 1;
		si.pCommandBuffers = &cmd;
		VKC(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
		VKC(vkQueueWaitIdle(queue));
		if (made)
			all.insert(all.end(), bytes + size, bytes + size * 3);
		fg.advance();
		vkFreeCommandBuffers(device, pool, 1, &cmd);
	}
	return all;
}

static std::vector<char> network;

struct Image { VkImage image; VkDeviceMemory memory; VkImageView view; };

static Image makeImage(uint32_t w, uint32_t h)
{
	Image i{};
	VkImageCreateInfo ii{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
	ii.imageType = VK_IMAGE_TYPE_2D;
	ii.format = VK_FORMAT_R8G8B8A8_UNORM;
	ii.extent = { w, h, 1 };
	ii.mipLevels = ii.arrayLayers = 1;
	ii.samples = VK_SAMPLE_COUNT_1_BIT;
	ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	VKC(vkCreateImage(device, &ii, nullptr, &i.image));
	VkMemoryRequirements req;
	vkGetImageMemoryRequirements(device, i.image, &req);
	VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
	ai.allocationSize = req.size;
	while (!(req.memoryTypeBits >> ai.memoryTypeIndex & 1))
		ai.memoryTypeIndex++;
	VKC(vkAllocateMemory(device, &ai, nullptr, &i.memory));
	VKC(vkBindImageMemory(device, i.image, i.memory, 0));
	VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
	vi.image = i.image;
	vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
	vi.format = ii.format;
	vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
	VKC(vkCreateImageView(device, &vi, nullptr, &i.view));
	return i;
}

static void barrier(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to)
{
	VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
	b.srcAccessMask = b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
	b.oldLayout = from;
	b.newLayout = to;
	b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	b.image = image;
	b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
	vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}

// MihawkGen: one picture between two of a moving scene; how long its context took.
static std::vector<uint8_t> mihawk(uint32_t w, uint32_t h, VkPipelineCache cache, double& ms)
{
	fg_create_info info{};
	info.device = device;
	info.physical_device = gpu;
	info.width = w;
	info.height = h;
	info.slots = 2;
	info.output_format = VK_FORMAT_R8G8B8A8_UNORM;
	info.pipeline_cache = cache;
	char error[256] = {};
	fg_context *ctx = nullptr;
	const auto t0 = std::chrono::steady_clock::now();
	if (fg_context_create(&info, &ctx, error, sizeof(error)) != VK_SUCCESS
			|| fg_context_load_network(ctx, network.data(), network.size(), error, sizeof(error)) != VK_SUCCESS)
	{
		std::printf("MihawkGen %u x %u: %s\n", w, h, error);
		std::exit(1);
	}
	ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	Image in[2] = { makeImage(w, h), makeImage(w, h) }, out = makeImage(w, h);
	const size_t size = size_t(w) * h * 4;
	for (int k = 0; k < 2; k++)
		for (uint32_t y = 0; y < h; y++)
			for (uint32_t x = 0; x < w; x++)
			{
				uint8_t *p = bytes + size * k + (size_t(y) * w + x) * 4;
				const bool inside = x > 40u + 8 * k && x < 120u + 8 * k && y > 40 && y < 110;
				p[0] = inside ? 220 : uint8_t(x); p[1] = inside ? uint8_t(y * 3) : uint8_t(y); p[2] = 90; p[3] = 255;
			}
	VkCommandBufferAllocateInfo ai{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
	ai.commandPool = pool;
	ai.commandBufferCount = 1;
	VkCommandBuffer cmd;
	VKC(vkAllocateCommandBuffers(device, &ai, &cmd));
	VkCommandBufferBeginInfo begin{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
	VKC(vkBeginCommandBuffer(cmd, &begin));
	VkBufferImageCopy copy{};
	copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
	copy.imageExtent = { w, h, 1 };
	for (int k = 0; k < 2; k++)
	{
		copy.bufferOffset = size * k;
		barrier(cmd, in[k].image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		vkCmdCopyBufferToImage(cmd, buffer, in[k].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
		barrier(cmd, in[k].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	}
	barrier(cmd, out.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
	fg_frame_pair pair{};
	pair.prev_color = in[0].view;
	pair.next_color = in[1].view;
	pair.t = 0.5f;
	fg_record_generate(ctx, cmd, 0, FG_METHOD_NEURAL, &pair, out.view);
	barrier(cmd, out.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	copy.bufferOffset = size * 2;
	vkCmdCopyImageToBuffer(cmd, out.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &copy);
	VKC(vkEndCommandBuffer(cmd));
	VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
	si.commandBufferCount = 1;
	si.pCommandBuffers = &cmd;
	VKC(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
	VKC(vkQueueWaitIdle(queue));
	std::vector<uint8_t> made(bytes + size * 2, bytes + size * 3);
	vkFreeCommandBuffers(device, pool, 1, &cmd);
	for (Image *i : { &in[0], &in[1], &out })
	{
		vkDestroyImageView(device, i->view, nullptr);
		vkDestroyImage(device, i->image, nullptr);
		vkFreeMemory(device, i->memory, nullptr);
	}
	fg_context_destroy(ctx);
	return made;
}

static VkPipelineCache makeCache(const std::vector<uint8_t>& data)
{
	VkPipelineCacheCreateInfo ci{ VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
	ci.initialDataSize = data.size();
	ci.pInitialData = data.empty() ? nullptr : data.data();
	VkPipelineCache cache = VK_NULL_HANDLE;
	VKC(vkCreatePipelineCache(device, &ci, nullptr, &cache));
	return cache;
}

int main(int argc, char **argv)
{
	if (argc < 2)
		return 2;
	std::ifstream file(argv[1], std::ios::binary);
	network.assign(std::istreambuf_iterator<char>(file), {});
	start();
	int bad = 0;
	makeBuffer(VkDeviceSize(640) * 448 * 4 * 3);
	const uint32_t sizes[][2] = { { 320, 240 }, { 368, 240 }, { 640, 448 }, { 257, 131 }, { 320, 240 } };
	VkPipelineCache cache = makeCache({});
	std::vector<uint8_t> first;
	interpolator kept;
	for (const auto& s : sizes)
	{
		const double again = make(kept, s[0], s[1], cache);
		interpolator anew;
		const double without = make(anew, s[0], s[1], VK_NULL_HANDLE);
		const std::vector<uint8_t> a = run(kept, s[0], s[1]), b = run(anew, s[0], s[1]);
		// Something was drawn, and it moves.
		const size_t size = size_t(s[0]) * s[1] * 4;
		const bool alive = std::memcmp(b.data(), b.data() + size, size) && std::memcmp(b.data(), b.data() + 4 * size, size);
		bad += (a != b) + !alive;
		if (first.empty())
			first = b;
		std::printf("optical flow %u x %u: %s%s; %.1f ms with the cache, %.1f without\n", s[0], s[1],
				a == b ? "the same pictures" : "DIFFERENT", alive ? "" : ", NOTHING MADE", again, without);
	}
	for (const auto& s : sizes)
	{
		double with = 0, without = 0;
		const std::vector<uint8_t> a = mihawk(s[0], s[1], cache, with), b = mihawk(s[0], s[1], VK_NULL_HANDLE, without);
		const bool alive = std::memcmp(b.data(), bytes, b.size()) != 0;
		bad += (a != b) + !alive;
		std::printf("MihawkGen %u x %u: %s%s; %.1f ms with the cache, %.1f without\n", s[0], s[1],
				a == b ? "the same picture" : "DIFFERENT", alive ? "" : ", NOTHING MADE", with, without);
	}
	kept.destroy();
	size_t size = 0;
	VKC(vkGetPipelineCacheData(device, cache, &size, nullptr));
	std::vector<uint8_t> whole(size);
	VKC(vkGetPipelineCacheData(device, cache, &size, whole.data()));
	vkDestroyPipelineCache(device, cache, nullptr);
	for (int kind = 0; kind < 4; kind++)
	{
		std::vector<uint8_t> data = whole;
		if (kind == 1)
			data.resize(data.size() / 2);
		if (kind == 2)
			for (size_t i = 16; i < 32 && i < data.size(); i++)
				data[i] ^= 0x5a;	// another driver's
		if (kind == 3)
			data.assign(10, 7);
		VkPipelineCache from = makeCache(data);
		interpolator fg;
		const double ms = make(fg, 320, 240, from);
		const bool same = run(fg, 320, 240) == first;
		bad += !same;
		static const char *const names[] = { "the saved data", "cut in half", "another driver's", "ten bytes of nothing" };
		std::printf("%s (%zu bytes): %s, %.1f ms\n", names[kind], data.size(), same ? "the same pictures" : "DIFFERENT", ms);
		fg.destroy();
		vkDestroyPipelineCache(device, from, nullptr);
	}
	vkDestroyBuffer(device, buffer, nullptr);
	vkFreeMemory(device, bufferMemory, nullptr);
	vkDestroyCommandPool(device, pool, nullptr);
	vkDestroyDevice(device, nullptr);
	bad += validationErrors != 0;
	std::printf("fg-resize on the PC: %s (%d validation errors)\n", bad ? "FAILED" : "passed", validationErrors);
	return bad != 0;
}
