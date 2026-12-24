/* Single-driver Vulkan loader for the Nano process only. */
#include <vulkan/vulkan.h>
#include <string.h>
extern PFN_vkVoidFunction vk_icdGetInstanceProcAddr(VkInstance,const char*);
VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateInstanceLayerProperties(uint32_t *n,VkLayerProperties *p) {
    (void)p;
    *n=0;
    return VK_SUCCESS;
}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance i,const char *name) {
    if(!strcmp(name,"vkEnumerateInstanceLayerProperties")) return (PFN_vkVoidFunction)vkEnumerateInstanceLayerProperties;
    if(!strcmp(name,"vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)vkGetInstanceProcAddr;
    return vk_icdGetInstanceProcAddr(i,name);
}
VKAPI_ATTR VkResult VKAPI_CALL vkCreateInstance(const VkInstanceCreateInfo *info,const VkAllocationCallbacks *alloc,VkInstance *out) {
    PFN_vkCreateInstance fn=(PFN_vkCreateInstance)vk_icdGetInstanceProcAddr(NULL,"vkCreateInstance");
    return fn(info,alloc,out);
}
VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateInstanceExtensionProperties(const char *layer,uint32_t *n,VkExtensionProperties *p) {
    PFN_vkEnumerateInstanceExtensionProperties fn=(PFN_vkEnumerateInstanceExtensionProperties)vk_icdGetInstanceProcAddr(NULL,"vkEnumerateInstanceExtensionProperties");
    return fn(layer,n,p);
}
