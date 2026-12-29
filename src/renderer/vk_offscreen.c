#include "gpui/vk_offscreen.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

struct gpui_vk_surface {
    VkInstance instance;
    VkDevice device;
    VkQueue queue;
    VkCommandPool pool;
    VkQueryPool queries;
    uint32_t timestamp_bits;
    float timestamp_period;
    VkCommandBuffer cmd;
    VkImage image;
    VkImageView view;
    VkDeviceMemory image_memory;
    VkBuffer buffer;
    VkDeviceMemory buffer_memory;
    void *pixels;
    VkExtent2D extent;
    char name[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE];
    bool failed;
};

void gpui_vk_surface_destroy(gpui_vk_surface_t *s) {
    if (!s) return;
    if (s->device) {
        (void)vkDeviceWaitIdle(s->device);
        vkDestroyQueryPool(s->device, s->queries, nullptr);
        vkDestroyCommandPool(s->device, s->pool, nullptr);
        if (s->pixels) vkUnmapMemory(s->device, s->buffer_memory);
        vkDestroyBuffer(s->device, s->buffer, nullptr);
        vkFreeMemory(s->device, s->buffer_memory, nullptr);
        vkDestroyImageView(s->device, s->view, nullptr);
        vkDestroyImage(s->device, s->image, nullptr);
        vkFreeMemory(s->device, s->image_memory, nullptr);
        vkDestroyDevice(s->device, nullptr);
    }
    if (s->instance) vkDestroyInstance(s->instance, nullptr);
    free(s);
}

const char *gpui_vk_surface_device(const gpui_vk_surface_t *s) {
    return s ? s->name : nullptr;
}

/* Integer channels keep clear values exact, without float or sRGB conversion. */
static const VkFormat format = VK_FORMAT_R8G8B8A8_UINT;
static const VkImageSubresourceRange color_range = {
    .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .levelCount = 1, .layerCount = 1
};

static bool select_device(gpui_vk_surface_t *s, VkPhysicalDevice gpu, uint32_t *family) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(gpu, &props);
    if (props.apiVersion < VK_API_VERSION_1_3 ||
        s->extent.width > props.limits.maxFramebufferWidth ||
        s->extent.height > props.limits.maxFramebufferHeight) return false;

    VkPhysicalDeviceDynamicRenderingFeatures dynamic = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES
    };
    VkPhysicalDeviceFeatures2 features = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &dynamic
    };
    vkGetPhysicalDeviceFeatures2(gpu, &features);
    if (!dynamic.dynamicRendering) return false;

    VkImageFormatProperties image_props;
    if (vkGetPhysicalDeviceImageFormatProperties(gpu, format, VK_IMAGE_TYPE_2D,
            VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
            0, &image_props) != VK_SUCCESS ||
        s->extent.width > image_props.maxExtent.width ||
        s->extent.height > image_props.maxExtent.height) return false;

    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, nullptr);
    VkQueueFamilyProperties *queues = calloc(count, sizeof(*queues));
    if (!queues) return false;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, queues);
    uint32_t i = 0;
    while (i < count && !(queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) ++i;
    if (i < count) {
        s->timestamp_bits = queues[i].timestampValidBits;
        s->timestamp_period = props.limits.timestampPeriod;
    }
    free(queues);
    if (i == count) return false;

    float priority = 1.0f;
    VkDeviceQueueCreateInfo queue = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = i, .queueCount = 1, .pQueuePriorities = &priority
    };
    VkDeviceCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &dynamic,
        .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue
    };
    VkDevice device;
    if (vkCreateDevice(gpu, &info, nullptr, &device) != VK_SUCCESS) return false;
    s->device = device;
    *family = i;
    vkGetDeviceQueue(device, i, 0, &s->queue);
    memcpy(s->name, props.deviceName, sizeof(s->name));
    return true;
}

static bool allocate_memory(VkDevice device, const VkPhysicalDeviceMemoryProperties *props,
                            VkMemoryRequirements req, VkMemoryPropertyFlags flags, VkDeviceMemory *out) {
    for (uint32_t i = 0; i < props->memoryTypeCount; ++i) {
        if (!(req.memoryTypeBits & (1U << i)) ||
            (props->memoryTypes[i].propertyFlags & flags) != flags) continue;
        VkMemoryAllocateInfo info = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .allocationSize = req.size, .memoryTypeIndex = i
        };
        VkDeviceMemory memory;
        if (vkAllocateMemory(device, &info, nullptr, &memory) == VK_SUCCESS) {
            *out = memory;
            return true;
        }
    }
    return false;
}

static bool init_resources(gpui_vk_surface_t *s, VkPhysicalDevice gpu, uint32_t family) {
    VkDevice d = s->device;
    VkPhysicalDeviceMemoryProperties props;
    vkGetPhysicalDeviceMemoryProperties(gpu, &props);
    VkMemoryRequirements req;
    VkImageCreateInfo image = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D, .format = format,
        .extent = {s->extent.width, s->extent.height, 1},
        .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT
    };
    VkImage image_handle;
    if (vkCreateImage(d, &image, nullptr, &image_handle) != VK_SUCCESS) return false;
    s->image = image_handle;
    vkGetImageMemoryRequirements(d, s->image, &req);
    if (!allocate_memory(d, &props, req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &s->image_memory) ||
        vkBindImageMemory(d, s->image, s->image_memory, 0) != VK_SUCCESS) return false;
    VkImageViewCreateInfo view = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = s->image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = format, .subresourceRange = color_range
    };
    VkImageView view_handle;
    if (vkCreateImageView(d, &view, nullptr, &view_handle) != VK_SUCCESS) return false;
    s->view = view_handle;

    VkBufferCreateInfo buffer = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = (VkDeviceSize)s->extent.width * s->extent.height * 4,
        .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT
    };
    VkBuffer buffer_handle;
    if (vkCreateBuffer(d, &buffer, nullptr, &buffer_handle) != VK_SUCCESS) return false;
    s->buffer = buffer_handle;
    vkGetBufferMemoryRequirements(d, s->buffer, &req);
    VkMemoryPropertyFlags flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    void *mapped;
    if (!allocate_memory(d, &props, req, flags, &s->buffer_memory) ||
        vkBindBufferMemory(d, s->buffer, s->buffer_memory, 0) != VK_SUCCESS ||
        vkMapMemory(d, s->buffer_memory, 0, VK_WHOLE_SIZE, 0, &mapped) != VK_SUCCESS) return false;
    s->pixels = mapped;

    VkCommandPoolCreateInfo pool = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = family
    };
    VkCommandPool pool_handle;
    if (vkCreateCommandPool(d, &pool, nullptr, &pool_handle) != VK_SUCCESS) return false;
    s->pool = pool_handle;
    VkCommandBufferAllocateInfo command = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = s->pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1
    };
    return vkAllocateCommandBuffers(d, &command, &s->cmd) == VK_SUCCESS;
}

gpui_vk_surface_t *gpui_vk_surface_create(uint32_t width, uint32_t height) {
    if (!width || !height || width > INT32_MAX || height > INT32_MAX ||
        (uint64_t)width * height > SIZE_MAX / 4U) return nullptr;
    gpui_vk_surface_t *s = calloc(1, sizeof(*s));
    if (!s) return nullptr;
    s->extent = (VkExtent2D){width, height};
    VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "gpui-c",
        .apiVersion = VK_API_VERSION_1_3
    };
    VkInstanceCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app
    };
    uint32_t count = 0;
    VkInstance instance;
    if (vkCreateInstance(&info, nullptr, &instance) != VK_SUCCESS) goto fail;
    s->instance = instance;
    if (vkEnumeratePhysicalDevices(s->instance, &count, nullptr) != VK_SUCCESS || !count) goto fail;
    VkPhysicalDevice *gpus = calloc(count, sizeof(*gpus));
    if (!gpus) goto fail;
    bool ready = false;
    if (vkEnumeratePhysicalDevices(s->instance, &count, gpus) == VK_SUCCESS) {
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t family;
            if (select_device(s, gpus[i], &family)) {
                ready = init_resources(s, gpus[i], family);
                break;
            }
        }
    }
    free(gpus);
    if (ready) return s;
fail:
    gpui_vk_surface_destroy(s);
    return nullptr;
}

static bool integral_rect(gpui_rect_f_t r) {
    return isfinite(r.x) && isfinite(r.y) && isfinite(r.w) && isfinite(r.h) &&
           r.w >= 0 && r.h >= 0 && truncf(r.x) == r.x && truncf(r.y) == r.y &&
           truncf(r.w) == r.w && truncf(r.h) == r.h;
}

static bool supported(const gpui_scene_t *scene) {
    if (!scene || scene->cmd_count > scene->cmd_cap || scene->quad_count > scene->quad_cap ||
        (scene->cmd_count && (!scene->commands || !scene->quads))) return false;
    for (uint32_t i = 0; i < scene->cmd_count; ++i) {
        const gpui_scene_cmd_t *cmd = &scene->commands[i];
        if (cmd->kind != GPUI_PRIM_QUAD || cmd->index >= scene->quad_count) return false;
        const gpui_quad_t *q = &scene->quads[cmd->index];
        if (q->corner_radius != 0 || q->border_width != 0 || (q->bg_rgba >> 24) != 255 ||
            !integral_rect(q->bounds) || !integral_rect(q->clip)) return false;
    }
    return true;
}

static void clear_quad(gpui_vk_surface_t *s, const gpui_quad_t *q) {
    gpui_rect_f_t b = q->bounds, c = q->clip;
    /* Clip before converting to Vulkan offsets, even for far offscreen quads. */
    double x = fmax(0, fmax((double)b.x, (double)c.x));
    double y = fmax(0, fmax((double)b.y, (double)c.y));
    double right = fmin(s->extent.width, fmin((double)b.x + (double)b.w, (double)c.x + (double)c.w));
    double bottom = fmin(s->extent.height, fmin((double)b.y + (double)b.h, (double)c.y + (double)c.h));
    if (x >= right || y >= bottom) return;
    VkClearRect rect = {
        .rect = {{(int32_t)x, (int32_t)y}, {(uint32_t)(right - x), (uint32_t)(bottom - y)}},
        .layerCount = 1
    };
    uint32_t rgb = q->bg_rgba;
    VkClearAttachment clear = {
        .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
        .clearValue.color.uint32 = {rgb & 255, (rgb >> 8) & 255, (rgb >> 16) & 255, 255}
    };
    vkCmdClearAttachments(s->cmd, 1, &clear, 1, &rect);
}

static bool draw(gpui_vk_surface_t *s, const gpui_scene_t *scene, bool profile) {
    VkCommandBuffer cmd = s->cmd;
    VkCommandBufferBeginInfo begin = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT
    };
    if (vkResetCommandPool(s->device, s->pool, 0) != VK_SUCCESS ||
        vkBeginCommandBuffer(cmd, &begin) != VK_SUCCESS) return false;

    /* Each prior submission has finished, and the full image is discarded. */
    VkImageMemoryBarrier barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = s->image, .subresourceRange = color_range,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, .newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT
    };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    VkRenderingAttachmentInfo color = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = s->view,
        .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .clearValue.color.uint32 = {0, 0, 0, 255}
    };
    VkRenderingInfo render = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea.extent = s->extent,
        .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &color
    };
    if (profile) {
        vkCmdResetQueryPool(cmd, s->queries, 0, 2);
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, s->queries, 0);
    }
    vkCmdBeginRendering(cmd, &render);
    for (uint32_t i = 0; i < scene->cmd_count; ++i) {
        clear_quad(s, &scene->quads[scene->commands[i].index]);
    }
    vkCmdEndRendering(cmd);

    if (profile) {
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, s->queries, 1);
    } else {
        barrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
        VkBufferImageCopy copy = {
            .imageSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .layerCount = 1},
            .imageExtent = {s->extent.width, s->extent.height, 1}
        };
        vkCmdCopyImageToBuffer(cmd, s->image, barrier.newLayout, s->buffer, 1, &copy);
        VkMemoryBarrier host = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT
        };
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                             0, 1, &host, 0, nullptr, 0, nullptr);
    }
    VkSubmitInfo submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd
    };
    return vkEndCommandBuffer(cmd) == VK_SUCCESS &&
           vkQueueSubmit(s->queue, 1, &submit, VK_NULL_HANDLE) == VK_SUCCESS &&
           vkQueueWaitIdle(s->queue) == VK_SUCCESS;
}

const uint32_t *gpui_vk_surface_draw(gpui_vk_surface_t *s, const gpui_scene_t *scene) {
    if (!s || s->failed || !supported(scene)) return nullptr;
    s->failed = !draw(s, scene, false);
    return s->failed ? nullptr : s->pixels;
}

bool gpui_vk_surface_profile(gpui_vk_surface_t *s, const gpui_scene_t *scene, uint64_t *ns) {
    if (!s || !ns || s->failed || !s->timestamp_bits || !supported(scene)) return false;
    if (!s->queries) {
        VkQueryPoolCreateInfo info = {
            .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
            .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2
        };
        VkQueryPool queries;
        if (vkCreateQueryPool(s->device, &info, nullptr, &queries) != VK_SUCCESS) return false;
        s->queries = queries;
    }
    s->failed = !draw(s, scene, true);
    uint64_t ticks[2];
    if (s->failed || vkGetQueryPoolResults(s->device, s->queries, 0, 2, sizeof(ticks),
            ticks, sizeof(*ticks), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT) != VK_SUCCESS) return false;
    uint64_t mask = UINT64_MAX >> (64U - s->timestamp_bits);
    double elapsed = (double)((ticks[1] - ticks[0]) & mask) * (double)s->timestamp_period;
    if (!(elapsed >= 0 && elapsed < 0x1p64)) return false;
    *ns = (uint64_t)elapsed;
    return true;
}
