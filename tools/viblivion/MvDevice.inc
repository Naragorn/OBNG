#include "MvCapture.h"
#include "MultiviewShader.h"
#include "MvEye.h"
#include "GrassDepth.h"
namespace rhi::vk::mv {
bool eyeCost();
thread_local VkPipelineLayout building = VK_NULL_HANDLE;

bool available(VulkanDevice& d) {
    if (!requested()) return false;
    VkPhysicalDeviceMultiviewFeatures mv{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES};
    VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    features.pNext = &mv;
    vkGetPhysicalDeviceFeatures2(d.m_hPhysical,&features);
    VkPhysicalDeviceMultiviewProperties caps{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_PROPERTIES};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    props.pNext = &caps;
    vkGetPhysicalDeviceProperties2(d.m_hPhysical,&props);
    const auto& l = props.properties.limits;
    stereo_plan::Limits limits{mv.multiview == VK_TRUE,caps.maxMultiviewViewCount,l.maxBoundDescriptorSets,
        l.maxDescriptorSetUniformBuffersDynamic,l.maxPerStageDescriptorUniformBuffers,l.maxDescriptorSetUniformBuffers,
        l.maxPushConstantsSize};
    if (limits.supported() && features.features.shaderCullDistance &&
        l.maxCullDistances >= 1 && l.maxCombinedClipAndCullDistances >= 7) return true;
    Log("Multiview: missing features or descriptor limits, keeping dual pass");
    return false;
}

void start(VulkanDevice& d) {
    std::unique_ptr<Context> c(new (std::nothrow) Context);
    if (!c) return;
    c->list.reset(new (std::nothrow) Sequence);
    if (!c->list) return;
    c->verify = proof();
    VkDescriptorSetLayout sets[] = {d.m_hSetLayout,d.m_hUboSetLayout,d.m_hUboSetLayout};
    VkPushConstantRange mask = {VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(uint32_t)};
    VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    info.setLayoutCount = 3;
    info.pSetLayouts = sets;
    info.pushConstantRangeCount = 1;
    info.pPushConstantRanges = &mask;
    if (vkCreatePipelineLayout(d.m_hDevice,&info,nullptr,&c->layout) != VK_SUCCESS) {
        Log("Multiview: layout unavailable, keeping dual pass");
        return;
    }
    d.mvContext = c.release();
    if (tracing()) openTrace();
    Log("Multiview: enabled mask=3 proof=%u",unsigned(d.mvContext->verify));
}

struct Features : VkPhysicalDeviceFeatures2 {
    VkPhysicalDeviceMultiviewFeatures stereo{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES};
    Features(VulkanDevice& d, VkPhysicalDeviceVulkan12Features& v12)
        : VkPhysicalDeviceFeatures2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2} {
        pNext = &v12;
        if (!available(d)) return;
        features.shaderCullDistance = stereo.multiview = VK_TRUE;
        stereo.pNext = v12.pNext;
        v12.pNext = &stereo;
    }
    void initialize(VulkanDevice& d) const {
        if (stereo.multiview) start(d);
        d.ProfInit();
        if (d.m_bProfile && eyeCost()) eye_cost::init();
    }
};

// Device shutdown also has a direct path for still-live texture storage.
void releaseViews(VulkanDevice& d, const GpuImage& image) {
    for (auto view : {image.mvArray,image.mvLeft,image.mvSample})
        if (view) vkDestroyImageView(d.m_hDevice,view,nullptr);
}

void stop(VulkanDevice& d) {
    auto* c = d.mvContext;
    if (!c) return;
    for (auto& it : c->pipelines)
        if (it.second) vkDestroyPipeline(d.m_hDevice,it.second,nullptr);
    for (auto module : c->shaders) vkDestroyShaderModule(d.m_hDevice,module,nullptr);
    vkDestroyPipelineLayout(d.m_hDevice,c->layout,nullptr);
    delete c;
    d.mvContext = nullptr;
}

bool layered(VulkanDevice& d, const GpuImage& img) {
    if (!d.mvContext || img.type != VK_IMAGE_TYPE_2D || img.samples != 1 || img.layers != 1 ||
        img.levels != 1 || img.width != d.m_kParams.BackBufferWidth || img.height != d.m_kParams.BackBufferHeight)
        return false;
    return (img.usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) ||
           ((img.usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) && img.format == VK_FORMAT_R16G16B16A16_SFLOAT);
}

void views(VulkanDevice& d, GpuImage& img, const FormatInfo& fmt) {
    img.mvArray = d.CreateView(img,VK_IMAGE_VIEW_TYPE_2D_ARRAY,0,1,0,2,false,nullptr);
    img.mvLeft = d.CreateView(img,VK_IMAGE_VIEW_TYPE_2D,0,1,1,1,false,nullptr);
    if (img.sampledView) img.mvSample = d.CreateView(img,VK_IMAGE_VIEW_TYPE_2D,0,1,1,1,true,&fmt);
}

// Owned handles keep pipeline keys unique even if a mod reloads a shader.
// Decline new variants at the budget and let the normal pipeline handle them.
static void retain(VulkanDevice& d, VkShaderModule& output, const VkShaderModuleCreateInfo& info) {
    auto& c = *d.mvContext;
    VkShaderModule module{};
    if (vkCreateShaderModule(d.m_hDevice,&info,nullptr,&module) != VK_SUCCESS) return;
    std::lock_guard<std::mutex> hold(c.guard);
    if (c.shaders.size() >= 8192) {
        vkDestroyShaderModule(d.m_hDevice,module,nullptr);
        return;
    }
    c.shaders.push_back(module);
    output = module;
}

static void vertex(VulkanDevice& d, VkShaderModule& output, const std::string& glsl) {
    auto source = stereo_shader::variant(glsl);
    std::vector<uint32_t> code;
    std::string error;
    if (source.empty() || !d.m_kCompiler.Compile(source,false,"mv_vs",code,error)) {
        Log("Multiview: vertex variant declined %.240s",error.c_str());
        return;
    }
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = code.size()*sizeof(uint32_t);
    info.pCode = code.data();
    retain(d,output,info);
}

static void seedModule(VulkanDevice& d, ShaderModule& shader, const std::string& glsl) {
    if (shader.bench!=::benchgeo::Shader::GrassPS || !::grassdepth::enabled()) return;
    const auto source = ::grassdepth::build(glsl,::grassdepth::equal());
    if (source.empty()) return;
    std::vector<uint32_t> code;
    std::string error;
    if (!d.m_kCompiler.Compile(source,true,"depth-grass",code,error)) {
        Log("Grass depth module unavailable: %.240s",error.c_str());
        return;
    }
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = code.size()*sizeof(uint32_t);
    info.pCode = code.data();
    if (vkCreateShaderModule(d.m_hDevice,&info,nullptr,&shader.seed)!=VK_SUCCESS)
        shader.seed=VK_NULL_HANDLE;
}

// Only vertex modules get eye selection. Use the existing fragment SPIR-V
// verbatim and fuse only draws with identical fragment-visible inputs.
void shaders(VulkanDevice& d, ShaderModule& shader, const VkShaderModuleCreateInfo& original,
             const std::string& glsl, const std::string& noClip, bool pixel) {
    if (pixel && !d.mvContext) seedModule(d,shader,glsl);
    if (!d.mvContext) return;
    shader.mvModule = shader.mvNoClip = VK_NULL_HANDLE;
    if (pixel) {
        if (glsl.find("vsc.") != glsl.npos || glsl.find("rs.clipPlanes") != glsl.npos) return;
        shader.mvInputs = stereo_shader::pixelInputs(glsl);
        retain(d,shader.mvModule,original);
        return;
    }
    vertex(d,shader.mvModule,glsl);
    if (shader.moduleNoClip) vertex(d,shader.mvNoClip,noClip);
}
} // namespace rhi::vk::mv
