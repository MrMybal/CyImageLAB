#include <cyimagelab/gpu.hpp>

#ifdef CYIMAGELAB_WITH_VULKAN

#include <vulkan/vulkan.h>

#if defined(_WIN32) && defined(_MSC_VER)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <mutex>

namespace cyimagelab {
namespace {

void check(VkResult code, std::string_view action, ErrorCode error = ErrorCode::io) {
    if (code != VK_SUCCESS) {
        throw Error(error, std::string(action) + " (Vulkan result " + std::to_string(code) + ").");
    }
}

template<class Handle, auto destroy>
struct DeviceObject {
    VkDevice device;
    Handle handle = VK_NULL_HANDLE;
    explicit DeviceObject(VkDevice owner) : device(owner) {}
    DeviceObject(const DeviceObject&) = delete;
    DeviceObject& operator=(const DeviceObject&) = delete;
    ~DeviceObject() { if (handle) destroy(device, handle, nullptr); }
};

struct Candidate {
    VkPhysicalDevice physical;
    std::uint32_t family;
    VkPhysicalDeviceProperties properties;
    int rank;
};

std::optional<Candidate> candidate(VkPhysicalDevice physical) {
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(physical, &props);
    std::uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
    std::vector<VkQueueFamilyProperties> queues(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, queues.data());
    std::optional<std::uint32_t> index;
    bool dedicated = false;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (!queues[i].queueCount || !(queues[i].queueFlags & VK_QUEUE_COMPUTE_BIT)) continue;
        if (!index || !(queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) index = i;
        if (!(queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
            dedicated = true;
            break;
        }
    }
    if (!index) return {};
    const int device_rank = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 6 :
                            props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 4 :
                            props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? 0 : 2;
    return Candidate{physical, *index, props, device_rank + dedicated};
}

bool instance_extension(std::string_view desired) {
    std::uint32_t count = 0;
    check(vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr), "Cannot enumerate Vulkan instance extensions");
    std::vector<VkExtensionProperties> extensions(count);
    check(vkEnumerateInstanceExtensionProperties(nullptr, &count, extensions.data()), "Cannot read Vulkan instance extensions");
    return std::ranges::any_of(extensions, [&](const auto& item) { return desired == item.extensionName; });
}

bool device_extension(VkPhysicalDevice physical, std::string_view desired) {
    std::uint32_t count = 0;
    check(vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, nullptr), "Cannot enumerate Vulkan device extensions");
    std::vector<VkExtensionProperties> extensions(count);
    check(vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, extensions.data()), "Cannot read Vulkan device extensions");
    return std::ranges::any_of(extensions, [&](const auto& item) { return desired == item.extensionName; });
}

struct State {
    VkInstance instance = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    VkCommandPool commands = VK_NULL_HANDLE;
    VkDescriptorSetLayout bindings = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memory{};
    VkPhysicalDeviceProperties properties{};
    std::size_t byte_limit = 0;
    std::mutex mutex;

    State() = default;
    State(const State&) = delete;
    State& operator=(const State&) = delete;
    ~State() {
        if (commands) vkDestroyCommandPool(device, commands, nullptr);
        if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
        if (bindings) vkDestroyDescriptorSetLayout(device, bindings, nullptr);
        if (device) vkDestroyDevice(device, nullptr);
        if (instance) vkDestroyInstance(instance, nullptr);
    }

    void open(VulkanGpuOptions options) {
        if (options.max_dispatch_bytes < 3 * sizeof(float) || options.max_dispatch_bytes > (std::size_t{1} << 30)) {
            throw Error(ErrorCode::invalid_argument, "Invalid Vulkan dispatch byte budget.");
        }
        byte_limit = options.max_dispatch_bytes;

        VkApplicationInfo app{};
        app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        app.pApplicationName = "CyImageLab";
        app.apiVersion = VK_API_VERSION_1_0;
        VkInstanceCreateInfo create{};
        create.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        create.pApplicationInfo = &app;
        const std::array instance_extensions{"VK_KHR_portability_enumeration", "VK_KHR_get_physical_device_properties2"};
#ifdef VK_KHR_portability_enumeration
        if (instance_extension(instance_extensions[0])) {
            create.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
            create.enabledExtensionCount = instance_extension(instance_extensions[1]) ? 2u : 1u;
            create.ppEnabledExtensionNames = instance_extensions.data();
        }
#else
        (void)instance_extensions;
#endif
        check(vkCreateInstance(&create, nullptr, &instance), "Cannot create Vulkan instance", ErrorCode::unavailable);

        std::uint32_t count = 0;
        check(vkEnumeratePhysicalDevices(instance, &count, nullptr), "Cannot enumerate Vulkan devices", ErrorCode::unavailable);
        if (!count) throw Error(ErrorCode::unavailable, "No Vulkan device is available.");
        std::vector<VkPhysicalDevice> devices(count);
        check(vkEnumeratePhysicalDevices(instance, &count, devices.data()), "Cannot read Vulkan devices", ErrorCode::unavailable);
        if (options.device_index && *options.device_index >= count) {
            throw Error(ErrorCode::invalid_argument, "Vulkan device index is out of range.");
        }
        std::optional<Candidate> chosen;
        for (std::size_t i = 0; i < count; ++i) {
            if (options.device_index && *options.device_index != i) continue;
            const auto current = candidate(devices[i]);
            if (current && (!chosen || chosen->rank < current->rank)) chosen = current;
        }
        if (!chosen) throw Error(ErrorCode::unavailable, "No Vulkan compute device matches the selection.");
        properties = chosen->properties;
        vkGetPhysicalDeviceMemoryProperties(chosen->physical, &memory);

        const float priority = 1.0f;
        VkDeviceQueueCreateInfo queue_info{};
        queue_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queue_info.queueFamilyIndex = chosen->family;
        queue_info.queueCount = 1;
        queue_info.pQueuePriorities = &priority;
        VkDeviceCreateInfo device_info{};
        device_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        device_info.queueCreateInfoCount = 1;
        device_info.pQueueCreateInfos = &queue_info;
        VkPhysicalDeviceFeatures available{}, enabled{};
        vkGetPhysicalDeviceFeatures(chosen->physical, &available);
        enabled.robustBufferAccess = available.robustBufferAccess;
        device_info.pEnabledFeatures = &enabled;
        const char* subset = "VK_KHR_portability_subset";
        if (device_extension(chosen->physical, subset)) {
            device_info.enabledExtensionCount = 1;
            device_info.ppEnabledExtensionNames = &subset;
        }
        check(vkCreateDevice(chosen->physical, &device_info, nullptr, &device), "Cannot create Vulkan device", ErrorCode::unavailable);
        vkGetDeviceQueue(device, chosen->family, 0, &queue);

        const std::array<VkDescriptorSetLayoutBinding, 3> slots{{
            {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}
        }};
        VkDescriptorSetLayoutCreateInfo set_info{};
        set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        set_info.bindingCount = static_cast<std::uint32_t>(slots.size());
        set_info.pBindings = slots.data();
        check(vkCreateDescriptorSetLayout(device, &set_info, nullptr, &bindings), "Cannot create Vulkan bindings");

        const VkPushConstantRange constants{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(GpuDispatch::constants)};
        VkPipelineLayoutCreateInfo layout_info{};
        layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layout_info.setLayoutCount = 1;
        layout_info.pSetLayouts = &bindings;
        layout_info.pushConstantRangeCount = 1;
        layout_info.pPushConstantRanges = &constants;
        check(vkCreatePipelineLayout(device, &layout_info, nullptr, &layout), "Cannot create Vulkan pipeline layout");

        VkCommandPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        pool_info.queueFamilyIndex = chosen->family;
        check(vkCreateCommandPool(device, &pool_info, nullptr, &commands), "Cannot create Vulkan command pool");
    }
};

struct Buffer {
    const State& state;
    VkBuffer handle = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size{};
    void* data = nullptr;

    explicit Buffer(const State& owner) : state(owner) {}
    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    ~Buffer() {
        if (data) vkUnmapMemory(state.device, memory);
        if (handle) vkDestroyBuffer(state.device, handle, nullptr);
        if (memory) vkFreeMemory(state.device, memory, nullptr);
    }

    void open(std::size_t count, std::span<const float> initialize = {}) {
        size = std::max<std::size_t>(1, count) * sizeof(float);
        VkBufferCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size = size;
        info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        check(vkCreateBuffer(state.device, &info, nullptr, &handle), "Cannot create Vulkan image buffer");
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements(state.device, handle, &requirements);
        constexpr auto required = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        std::optional<std::uint32_t> type;
        for (std::uint32_t i = 0; i < state.memory.memoryTypeCount; ++i) {
            if ((requirements.memoryTypeBits & (1u << i)) &&
                (state.memory.memoryTypes[i].propertyFlags & required) == required) {
                type = i;
                break;
            }
        }
        if (!type) throw Error(ErrorCode::unavailable, "No compatible host-coherent Vulkan buffer memory.");
        VkMemoryAllocateInfo allocation{};
        allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocation.allocationSize = requirements.size;
        allocation.memoryTypeIndex = *type;
        check(vkAllocateMemory(state.device, &allocation, nullptr, &memory), "Cannot allocate Vulkan buffer memory");
        check(vkBindBufferMemory(state.device, handle, memory, 0), "Cannot bind Vulkan buffer memory");
        check(vkMapMemory(state.device, memory, 0, size, 0, &data), "Cannot map Vulkan buffer");
        if (initialize.empty()) std::memset(data, 0, static_cast<std::size_t>(size));
        else std::memcpy(data, initialize.data(), initialize.size_bytes());
    }

    VkDescriptorBufferInfo descriptor() const { return {handle, 0, size}; }
};

struct Command {
    const State& state;
    VkCommandBuffer handle = VK_NULL_HANDLE;
    ~Command() { if (handle) vkFreeCommandBuffers(state.device, state.commands, 1, &handle); }
};

void validate_spirv(std::span<const std::uint32_t> words) {
    if (words.size() < 6 || words.size() > 1024 * 1024 || words[0] != 0x07230203u ||
        words[1] != 0x00010000u || words[3] == 0 || words[4] != 0) {
        throw Error(ErrorCode::malformed, "A SPIR-V 1.0 compute module is required.");
    }
    bool main = false;
    for (std::size_t i = 5; i < words.size();) {
        const auto n = words[i] >> 16;
        const auto op = words[i] & 0xffffu;
        if (!n || n > words.size() - i) throw Error(ErrorCode::malformed, "Truncated SPIR-V instruction.");
        if (op == 15 && n >= 5 && words[i + 1] == 5 && words[i + 3] == 0x6e69616du && words[i + 4] == 0) {
            main = true; // OpEntryPoint GLCompute "main"
        }
        i += n;
    }
    if (!main) throw Error(ErrorCode::malformed, "SPIR-V compute entry point main is missing.");
}

class VulkanProgram final : public GpuProgram {
public:
    explicit VulkanProgram(std::shared_ptr<State> state) : state_(std::move(state)), pipeline_(state_->device) {}

    void create(std::span<const std::uint32_t> words) {
        validate_spirv(words);
        DeviceObject<VkShaderModule, vkDestroyShaderModule> shader(state_->device);
        VkShaderModuleCreateInfo module{};
        module.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        module.codeSize = words.size_bytes();
        module.pCode = words.data();
        check(vkCreateShaderModule(state_->device, &module, nullptr, &shader.handle), "Cannot create Vulkan shader", ErrorCode::malformed);
        VkComputePipelineCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        info.layout = state_->layout;
        info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        info.stage.module = shader.handle;
        info.stage.pName = "main";
        check(vkCreateComputePipelines(state_->device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline_.handle),
              "Cannot create compute pipeline", ErrorCode::unsupported);
    }

    std::vector<float> dispatch(const GpuDispatch& request) const override {
        const auto& limits = state_->properties.limits;
        for (std::size_t i = 0; i < 3; ++i) {
            if (!request.workgroups[i] || request.workgroups[i] > limits.maxComputeWorkGroupCount[i]) {
                throw Error(ErrorCode::limit, "Vulkan workgroup count is outside device limits.");
            }
        }
        if (!request.output_floats) throw Error(ErrorCode::invalid_argument, "GPU output must have at least one float.");
        auto remaining = state_->byte_limit / sizeof(float);
        for (const auto count : {request.input0.size(), request.input1.size(), request.output_floats}) {
            const auto occupied = std::max<std::size_t>(1, count);
            if (occupied > remaining || occupied > limits.maxStorageBufferRange / sizeof(float)) {
                throw Error(ErrorCode::limit, "Vulkan buffer or dispatch exceeds its byte budget.");
            }
            remaining -= occupied;
        }
        const std::lock_guard lock(state_->mutex);
        const auto device = state_->device;
        Buffer first(*state_), second(*state_), output(*state_);
        first.open(request.input0.size(), request.input0);
        second.open(request.input1.size(), request.input1);
        output.open(request.output_floats);

        DeviceObject<VkDescriptorPool, vkDestroyDescriptorPool> descriptors(device);
        const VkDescriptorPoolSize pool_size{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3};
        VkDescriptorPoolCreateInfo pool{};
        pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool.maxSets = 1;
        pool.poolSizeCount = 1;
        pool.pPoolSizes = &pool_size;
        check(vkCreateDescriptorPool(device, &pool, nullptr, &descriptors.handle), "Cannot create Vulkan descriptor pool");
        VkDescriptorSetAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        alloc.descriptorPool = descriptors.handle;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &state_->bindings;
        VkDescriptorSet set = VK_NULL_HANDLE;
        check(vkAllocateDescriptorSets(device, &alloc, &set), "Cannot allocate Vulkan descriptors");
        const std::array buffers{first.descriptor(), second.descriptor(), output.descriptor()};
        std::array<VkWriteDescriptorSet, 3> writes{};
        for (std::uint32_t i = 0; i < writes.size(); ++i) {
            writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[i].dstSet = set;
            writes[i].dstBinding = i;
            writes[i].descriptorCount = 1;
            writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            writes[i].pBufferInfo = &buffers[i];
        }
        vkUpdateDescriptorSets(device, static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);

        Command command{*state_};
        VkCommandBufferAllocateInfo cmd_alloc{};
        cmd_alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cmd_alloc.commandPool = state_->commands;
        cmd_alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cmd_alloc.commandBufferCount = 1;
        check(vkAllocateCommandBuffers(device, &cmd_alloc, &command.handle), "Cannot allocate Vulkan command buffer");
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(command.handle, &begin), "Cannot begin Vulkan command buffer");
        vkCmdBindPipeline(command.handle, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_.handle);
        vkCmdBindDescriptorSets(command.handle, VK_PIPELINE_BIND_POINT_COMPUTE, state_->layout, 0, 1, &set, 0, nullptr);
        vkCmdPushConstants(command.handle, state_->layout, VK_SHADER_STAGE_COMPUTE_BIT, 0,
                           sizeof(request.constants), request.constants.data());
        vkCmdDispatch(command.handle, request.workgroups[0], request.workgroups[1], request.workgroups[2]);
        VkMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(command.handle, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                             0, 1, &barrier, 0, nullptr, 0, nullptr);
        check(vkEndCommandBuffer(command.handle), "Cannot complete Vulkan command buffer");
        DeviceObject<VkFence, vkDestroyFence> fence(device);
        VkFenceCreateInfo fence_info{};
        fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        check(vkCreateFence(device, &fence_info, nullptr, &fence.handle), "Cannot create Vulkan fence");
        VkSubmitInfo submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &command.handle;
        check(vkQueueSubmit(state_->queue, 1, &submit, fence.handle), "Vulkan compute submission failed");
        const auto wait = vkWaitForFences(device, 1, &fence.handle, VK_TRUE, std::numeric_limits<std::uint64_t>::max());
        if (wait != VK_SUCCESS) (void)vkDeviceWaitIdle(device);
        check(wait, "Vulkan compute did not complete");
        const auto* result = static_cast<const float*>(output.data);
        return {result, result + request.output_floats};
    }

private:
    std::shared_ptr<State> state_;
    DeviceObject<VkPipeline, vkDestroyPipeline> pipeline_;
};

class VulkanDevice final : public GpuDevice {
public:
    explicit VulkanDevice(VulkanGpuOptions options) : state_(std::make_shared<State>()) { state_->open(options); }
    std::string_view name() const noexcept override { return state_->properties.deviceName; }
    std::shared_ptr<const GpuProgram> create_program(std::span<const std::uint32_t> words) const override {
        auto program = std::make_shared<VulkanProgram>(state_);
        program->create(words);
        return program;
    }
private:
    std::shared_ptr<State> state_;
};

} // namespace

std::shared_ptr<const GpuDevice> make_vulkan_gpu(VulkanGpuOptions options) {
#if defined(_WIN32) && defined(_MSC_VER)
    // Keep the system loader available for the delay imports for the lifetime of the process.
    static const auto loader = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!loader) throw Error(ErrorCode::unavailable, "The Windows Vulkan loader is not installed.");
#endif
    return std::make_shared<VulkanDevice>(options);
}

} // namespace cyimagelab

#else
namespace cyimagelab {
std::shared_ptr<const GpuDevice> make_vulkan_gpu(VulkanGpuOptions) {
    throw Error(ErrorCode::unavailable, "Build with CYIMAGELAB_WITH_VULKAN to enable GPU compute.");
}
} // namespace cyimagelab
#endif
