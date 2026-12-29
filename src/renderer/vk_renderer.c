#include "gpui/renderer.h"

#include <string.h>

#if GPUI_HAS_VULKAN && (defined(__unix__) || defined(__APPLE__))
#  include <dlfcn.h>
#  include <vulkan/vulkan.h>
#endif

bool gpui_vulkan_is_available(char *out_device_name, size_t name_cap) {
#if GPUI_HAS_VULKAN && (defined(__unix__) || defined(__APPLE__))
    void *lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (lib == nullptr) {
        return false;
    }
    PFN_vkGetInstanceProcAddr get_proc = nullptr;
    void *sym = dlsym(lib, "vkGetInstanceProcAddr");
    memcpy(&get_proc, &sym, sizeof(get_proc));
    if (get_proc == nullptr) {
        dlclose(lib);
        return false;
    }

    PFN_vkCreateInstance create_inst = (PFN_vkCreateInstance)get_proc(VK_NULL_HANDLE, "vkCreateInstance");
    if (create_inst == nullptr) {
        dlclose(lib);
        return false;
    }

    VkApplicationInfo app_info = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "gpui-c",
        .applicationVersion = VK_MAKE_VERSION(0, 1, 0),
        .pEngineName = "gpui-c",
        .engineVersion = VK_MAKE_VERSION(0, 1, 0),
        .apiVersion = VK_API_VERSION_1_0,
    };
    VkInstanceCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app_info,
    };

    VkInstance inst = VK_NULL_HANDLE;
    if (create_inst(&ci, nullptr, &inst) != VK_SUCCESS || inst == VK_NULL_HANDLE) {
        dlclose(lib);
        return false;
    }

    PFN_vkEnumeratePhysicalDevices enum_devs =
        (PFN_vkEnumeratePhysicalDevices)get_proc(inst, "vkEnumeratePhysicalDevices");
    PFN_vkGetPhysicalDeviceProperties get_props =
        (PFN_vkGetPhysicalDeviceProperties)get_proc(inst, "vkGetPhysicalDeviceProperties");
    PFN_vkDestroyInstance destroy_inst =
        (PFN_vkDestroyInstance)get_proc(inst, "vkDestroyInstance");

    bool found = false;
    uint32_t dev_count = 0U;
    if (enum_devs != nullptr && enum_devs(inst, &dev_count, nullptr) == VK_SUCCESS && dev_count > 0U) {
        VkPhysicalDevice dev = VK_NULL_HANDLE;
        uint32_t one = 1U;
        VkResult result = enum_devs(inst, &one, &dev);
        if ((result == VK_SUCCESS || result == VK_INCOMPLETE) && one && dev != VK_NULL_HANDLE) {
            found = true;
            if (get_props != nullptr && out_device_name != nullptr && name_cap > 0U) {
                VkPhysicalDeviceProperties props;
                memset(&props, 0, sizeof(props));
                get_props(dev, &props);
                size_t len = strlen(props.deviceName);
                if (len >= name_cap) {
                    len = name_cap - 1U;
                }
                memcpy(out_device_name, props.deviceName, len);
                out_device_name[len] = '\0';
            }
        }
    }

    if (destroy_inst != nullptr) {
        destroy_inst(inst, nullptr);
    }
    dlclose(lib);
    return found;
#else
    (void)out_device_name;
    (void)name_cap;
    return false;
#endif
}
