#include "fw.h"
#include <stdint.h>
#include <windows.h>
#include <SDL3/SDL_vulkan.h>

const int NUM_CUBEMAP_FACES = 6;

typedef struct
{
    uint32_t size;
    uint32_t flags;
    uint32_t four_cc;
    uint32_t rgb_bit_count;
    uint32_t r_bit_mask;
    uint32_t g_bit_mask;
    uint32_t b_bit_mask;
    uint32_t a_bit_mask;
} FW_DDSPixelFormat;

typedef struct
{
    uint32_t size;
    uint32_t flags;
    uint32_t height;
    uint32_t width;
    uint32_t pitch_or_linear_size;
    uint32_t depth;
    uint32_t mip_map_count;
    uint32_t reserved1[11];
    FW_DDSPixelFormat ddspf;
    uint32_t caps;
    uint32_t caps2;
    uint32_t caps3;
    uint32_t caps4;
    uint32_t reserved;
} FW_DDSHeader;

typedef struct
{
    uint8_t magic[4];
    FW_DDSHeader header;
    uint8_t data_begin;
} FW_DDSFile;

typedef struct
{
    uint32_t vertex_size;
    uint32_t index_size;
    uint8_t data_begin;
} FW_CompiledModel;

typedef struct
{
    const char *vert_path;
    const char *frag_path;
    uint32_t binding_cnt;
    VkVertexInputBindingDescription *bindings;
    uint32_t attrib_cnt;    
    VkVertexInputAttributeDescription *attribs;
    VkPipelineLayout layout;
    VkPrimitiveTopology topology;
    VkPolygonMode polygon_mode;
    VkCullModeFlags cull_mode;
    VkFrontFace front_face;
    VkBool32 depth_test;
    VkBool32 depth_write;
    VkCompareOp depth_func;
    uint32_t color_attachment_cnt;
    VkFormat *color_attachments;
    VkFormat depth_attachment;
    VkSampleCountFlagBits sample_cnt;
} FW_GraphicsPipelineConfig;

typedef struct
{
    void *data;
    size_t nbytes;
    HANDLE file;
    HANDLE mapping;
} FW_MappedFile;

FW_MappedFile fw_load_file(const char *filepath)
{
    FW_MappedFile result = {0};

    HANDLE file = CreateFileA(filepath, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (file == INVALID_HANDLE_VALUE) return result;

    LARGE_INTEGER filesize;
    if (!GetFileSizeEx(file, &filesize)) {
        CloseHandle(file);
        return result;
    }

    HANDLE mapping = CreateFileMappingA(file, 0, PAGE_READONLY, 0, 0, 0);
    if (!mapping) {
        CloseHandle(file);
        return result;
    }

    void* data = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    if (!data) {
        CloseHandle(mapping);
        CloseHandle(file);
        return result;
    }

    result.data = data;
    result.nbytes = (size_t)filesize.QuadPart;
    result.file = file;
    result.mapping = mapping;
    return result;
}

void fw_close_file(FW_MappedFile *filemap)
{
    if (!filemap || !filemap->data) return;
    UnmapViewOfFile(filemap->data);
    CloseHandle(filemap->mapping);
    CloseHandle(filemap->file);
    filemap->data = 0;
}

VkPipelineShaderStageCreateInfo shader_stage(VkShaderModule shader, VkShaderStageFlagBits stage) {
    return (VkPipelineShaderStageCreateInfo){
        .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
        .stage = stage,
        .module = shader,
        .pName = "main"
    };
}

const VkPipelineViewportStateCreateInfo viewport_state = {
    .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
    .viewportCount = 1,
    .scissorCount = 1
};

const VkDynamicState dyn_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
const VkPipelineDynamicStateCreateInfo dynamic_state = {
    .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
    .dynamicStateCount = 2,
    .pDynamicStates = dyn_states
};

const VkPipelineColorBlendAttachmentState blend_attach_alpha = {
    .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    .blendEnable = VK_TRUE,
    .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
    .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
    .colorBlendOp = VK_BLEND_OP_ADD,
    .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
    .dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO,
    .alphaBlendOp = VK_BLEND_OP_ADD
};

const VkPipelineColorBlendStateCreateInfo blend_alpha = {
    .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
    .attachmentCount = 1,
    .pAttachments = &blend_attach_alpha
};

VKAPI_ATTR VkResult VKAPI_CALL vkCreateShaderModuleFromFile(VkDevice device, const char *pFilePath, VkShaderModule *pShaderModule)
{
    FW_MappedFile shadermap = fw_load_file(pFilePath);
    void *shader_code = shadermap.data;
    size_t code_size = shadermap.nbytes;
        
    VkShaderModuleCreateInfo shader_info = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = code_size,
        .pCode = (uint32_t *)shader_code
    };

    VkResult res = vkCreateShaderModule(device, &shader_info, 0, pShaderModule);
    if(res == VK_SUCCESS)
    {
        fw_close_file(&shadermap);
    }

    return res;
}

FW_Pipeline fw_new_graphics_pipeline(FW_Renderer *renderer, FW_GraphicsPipelineConfig cfg)
{
    VkShaderModule vs, fs;
    vkCreateShaderModuleFromFile(renderer->devx.device, cfg.vert_path, &vs);
    vkCreateShaderModuleFromFile(renderer->devx.device, cfg.frag_path, &fs);

    VkGraphicsPipelineCreateInfo pipe = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .layout = cfg.layout,
        .pNext = &(VkPipelineRenderingCreateInfo){
            .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
            .colorAttachmentCount = cfg.color_attachment_cnt,
            .pColorAttachmentFormats = cfg.color_attachments,
            .depthAttachmentFormat = cfg.depth_attachment
        },
        .stageCount = 2,
        .pStages = (VkPipelineShaderStageCreateInfo[]){
            shader_stage(vs, VK_SHADER_STAGE_VERTEX_BIT),
            shader_stage(fs, VK_SHADER_STAGE_FRAGMENT_BIT)
        },
        .pVertexInputState = &(VkPipelineVertexInputStateCreateInfo){
            .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
            .vertexBindingDescriptionCount = cfg.binding_cnt,
            .pVertexBindingDescriptions = cfg.bindings,
            .vertexAttributeDescriptionCount = cfg.attrib_cnt,
            .pVertexAttributeDescriptions = cfg.attribs
        },
        .pInputAssemblyState = &(VkPipelineInputAssemblyStateCreateInfo){
            .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
            .topology = cfg.topology
        },
        .pViewportState = &viewport_state,
        .pRasterizationState = &(VkPipelineRasterizationStateCreateInfo){
            .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
            .polygonMode = cfg.polygon_mode,
            .cullMode = cfg.cull_mode,
            .frontFace = cfg.front_face,
            .lineWidth = 1.0f
        },
        .pMultisampleState = &(VkPipelineMultisampleStateCreateInfo){
            .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
            .rasterizationSamples = cfg.sample_cnt
        },
        .pDepthStencilState = &(VkPipelineDepthStencilStateCreateInfo){
            .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
            .depthTestEnable = cfg.depth_test,
            .depthWriteEnable = cfg.depth_write,
            .depthCompareOp = cfg.depth_func
        },
        .pColorBlendState = &blend_alpha,
        .pDynamicState = &dynamic_state
    };

    FW_Pipeline out = { .layout = cfg.layout };
    vkCreateGraphicsPipelines(renderer->devx.device, renderer->devx.pipeCache, 1, &pipe, 0, &out.pipeline);

    vkDestroyShaderModule(renderer->devx.device, vs, 0);
    vkDestroyShaderModule(renderer->devx.device, fs, 0);

    return out;
}

FW_Texture fw_texture_new(FW_Renderer *renderer, VkFormat format, VkImageUsageFlags usage, int width, int height, int mip_count, int array_layers, VkSampleCountFlagBits samples)
{
    FW_Texture texture = {
        .rect.extent.width = width,
        .rect.extent.height = height,
        .mip_count = mip_count,
        .samples = array_layers > 1 ? VK_SAMPLE_COUNT_1_BIT : samples
    };
    
    VkImageCreateInfo image_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = format,
        .extent = {
            .width = (uint32_t)width,
            .height = (uint32_t)height,
            .depth=1
        },
        .mipLevels = (uint32_t)mip_count,
        .arrayLayers = (uint32_t)array_layers,
        .samples = array_layers > 1 ? VK_SAMPLE_COUNT_1_BIT : samples,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE
    };

    if(array_layers == NUM_CUBEMAP_FACES)
        image_info.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
    
    VmaAllocationCreateInfo allocation_info = {
        .usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE
    };

    vmaCreateImage(renderer->devx.memAlloc, &image_info, &allocation_info, &texture.img, &texture.allocation, 0);

    bool is_depth = usage == VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    VkImageAspectFlags aspect_mask = is_depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;

    VkImageViewCreateInfo view_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = texture.img,
        .format = image_info.format,
        .subresourceRange = {
            .aspectMask = aspect_mask,
            .levelCount = (uint32_t)mip_count,
            .layerCount = (uint32_t)array_layers
        }
    };
    
    if(array_layers == NUM_CUBEMAP_FACES)
    {
        view_info.viewType = VK_IMAGE_VIEW_TYPE_CUBE;
    }

    else
    {
        view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    }

    vkCreateImageView(renderer->devx.device, &view_info, 0, &texture.view);
    return texture;
}

FW_Texture fw_texture_load_from_dds(FW_Renderer *renderer, const char **texpaths, int ntextures)
{
    FW_Texture texture = {0};

    bool is_texture_created = false;
    for(int i = 0; i < ntextures; i++)
    {
        const char *file_path = texpaths[i];

        FW_MappedFile texfmap = fw_load_file(file_path);
        FW_DDSFile *buffer = texfmap.data;

        VkDeviceSize buffer_size = 0;
        int w = buffer->header.width;
        int h = buffer->header.height;
        int mip_count = buffer->header.mip_map_count;
        int block_size = 8;
        for(int j = 0; j < buffer->header.mip_map_count; j++)
        {
            int size = (((w >> j) + 3) / 4) * (((h >> j) + 3) / 4) * block_size;
            buffer_size += size;
        }

        VkxBufferCreateInfo staging_info = {
            .size = buffer_size,
            .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            .hostVisible = VK_TRUE
        };
        
        VkxBuffer staging;
        vkxCreateBuffer(renderer->devx, &staging_info, &staging);
        memcpy(staging.data, &buffer->data_begin, buffer_size);

        if(!is_texture_created)
        {
            VkFormat tex_format = VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
            VkImageUsageFlags tex_usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            texture = fw_texture_new(renderer, tex_format, tex_usage, w, h, mip_count, ntextures, VK_SAMPLE_COUNT_1_BIT);
            is_texture_created = true;
        }

        VkCommandBufferBeginInfo begin = {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO
        };

        VkCommandBuffer cmd_buff;
        vkxGetRawCommandBuffer(renderer->cmdx, &cmd_buff);
        vkBeginCommandBuffer(cmd_buff, &begin);

        VkxImageTransitionInfo trans_info = {
            .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            .image = texture.img
        };

        vkxCmdTransitionImage(cmd_buff, &trans_info);

        int offset = 0;
        for(int j = 0; j < mip_count; j++)
        {
            int size = (((w >> j) + 3) / 4) * (((h >> j) + 3) / 4) * block_size;

            VkBufferImageCopy region = {
                .bufferOffset = (VkDeviceSize)offset,
                .imageSubresource = (VkImageSubresourceLayers){
                    .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                    .mipLevel = (uint32_t)j,
                    .baseArrayLayer = (uint32_t)i,
                    .layerCount = 1,
                },
                .imageExtent = (VkExtent3D){
                    .width = (uint32_t)(w >> j),
                    .height = (uint32_t)(h >> j),
                    .depth = 1,
                },
            };

            offset += size;

            vkCmdCopyBufferToImage(cmd_buff, staging.buffer, texture.img,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        }

        trans_info.oldLayout = trans_info.newLayout;
        trans_info.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        vkxCmdTransitionImage(cmd_buff, &trans_info);
        vkEndCommandBuffer(cmd_buff);

        VkSubmitInfo submit = {
            .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
            .commandBufferCount = 1,
            .pCommandBuffers = &cmd_buff
        };

        vkQueueSubmit(renderer->devx.queue, 1, &submit, 0);
        vkQueueWaitIdle(renderer->devx.queue);
        vkxDestroyBuffer(renderer->devx, staging);
        fw_close_file(&texfmap);
    }

    return texture;
}


FW_Texture fw_texture_generate_grid(FW_Renderer *renderer, int width, int height)
{
    const int SUBDIV_COUNT = 9;
    const int CELL_SIZE = width / 4;

    const uint8_t COLOR_WHITE_LIGHT[4] = {250, 250, 250, 255};
    const uint8_t COLOR_WHITE_DARK[4]  = {210, 210, 210, 255};
    const uint8_t COLOR_GREY_LIGHT[4]  = {160, 160, 160, 255};
    const uint8_t COLOR_GREY_DARK[4]   = {190, 190, 190, 255};

    // Allocate staging buffer first, so we can write directly into it
    VkxBufferCreateInfo staging_info = {
        .size = width * height * 4,
        .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        .hostVisible = VK_TRUE
    };

    VkxBuffer staging;
    vkxCreateBuffer(renderer->devx, &staging_info, &staging);

    uint8_t *img = (uint8_t *)staging.data;

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            size_t idx = ((size_t)y * width + x) * 4;

            int cx = x / CELL_SIZE;
            int cy = y / CELL_SIZE;
            int top_is_white = (cx + cy) & 1;

            int scx = (x % CELL_SIZE) * SUBDIV_COUNT / CELL_SIZE;
            int scy = (y % CELL_SIZE) * SUBDIV_COUNT / CELL_SIZE;
            int sub_alt = (scx + scy) & 1;

            const uint8_t *color;
            if (top_is_white)
                color = sub_alt ? COLOR_WHITE_DARK : COLOR_WHITE_LIGHT;
            else
                color = sub_alt ? COLOR_GREY_DARK : COLOR_GREY_LIGHT;

            img[idx + 0] = color[0];
            img[idx + 1] = color[1];
            img[idx + 2] = color[2];
            img[idx + 3] = color[3];
        }
    }

    FW_Texture tex = fw_texture_new(renderer, 
        VK_FORMAT_R8G8B8A8_UNORM,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        width, height, 1, 1, VK_SAMPLE_COUNT_1_BIT);

    VkCommandBuffer cmdbuff;
    vkxGetRawCommandBuffer(renderer->cmdx, &cmdbuff);

    VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(cmdbuff, &begin);

    VkxImageTransitionInfo trans_info = {
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .image = tex.img
    };
    vkxCmdTransitionImage(cmdbuff, &trans_info);

    VkBufferImageCopy region = {
        .imageSubresource = (VkImageSubresourceLayers){
            .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
            .layerCount = 1
        },
        .imageExtent = (VkExtent3D){
            .width = width,
            .height = height,
            .depth = 1
        }
    };

    vkCmdCopyBufferToImage(cmdbuff,
        staging.buffer,
        tex.img,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1, &region);

    trans_info.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    trans_info.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    vkxCmdTransitionImage(cmdbuff, &trans_info);

    vkEndCommandBuffer(cmdbuff);

    VkSubmitInfo submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &cmdbuff
    };

    vkQueueSubmit(renderer->devx.queue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle(renderer->devx.queue);

    vkxDestroyBuffer(renderer->devx, staging);

    return tex;
}

void fw_texture_destroy(FW_Renderer *renderer, FW_Texture *texture)
{
    vkDestroyImageView(renderer->devx.device, texture->view, 0);
    vmaDestroyImage(renderer->devx.memAlloc, texture->img, texture->allocation);
}

VkDescriptorSet fw_allocate_descriptor_sets(FW_Renderer *renderer, VkDescriptorPool pool, int set_count, VkDescriptorSetLayout *set_layouts)
{
    VkDescriptorSet set;
    VkDescriptorSetAllocateInfo set_alloc_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = pool,
        .descriptorSetCount = (uint32_t)set_count,
        .pSetLayouts = set_layouts
    };
    
    vkAllocateDescriptorSets(renderer->devx.device, &set_alloc_info, &set);
    return set;
}

VkSampler fw_create_texture_sampler(FW_Renderer *renderer, FW_Texture *texture)
{
    VkSampler sampler;

    VkSamplerCreateInfo sampler_info = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE
    };

    if(texture) sampler_info.maxLod = (float)texture->mip_count;
    
    vkCreateSampler(renderer->devx.device, &sampler_info, 0, &sampler);

    return sampler;
}

void fw_create_mesh_pipeline(FW_Renderer *renderer)
{
    VkDescriptorSetLayoutBinding sampler_binding = {
        .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT
    };
    
    VkDescriptorSetLayoutCreateInfo ds_layout_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1,
        .pBindings = &sampler_binding
    };

    vkCreateDescriptorSetLayout(renderer->devx.device, &ds_layout_info, 0, &renderer->_mesh_set_layout);

    VkPushConstantRange push_constant = {
        .size = sizeof(HMM_Mat4) * 2,
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT
    };

    VkPipelineLayoutCreateInfo pipeline_layout_info = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1,
        .pSetLayouts = &renderer->_mesh_set_layout,
        .pushConstantRangeCount = 1,
        .pPushConstantRanges = &push_constant
    };

    VkPipelineLayout pipe_layout;
    vkCreatePipelineLayout(renderer->devx.device, &pipeline_layout_info, 0, &pipe_layout);
    
    VkVertexInputBindingDescription binding = {
        .binding = 0,
        .stride = 16,
        .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
    };

    VkVertexInputAttributeDescription attr[3] = {0};
    attr[0].location = 0;
    attr[0].binding = 0;
    attr[0].format = VK_FORMAT_R16G16B16A16_SFLOAT;
    attr[0].offset = 0;

    attr[1].location = 1;
    attr[1].binding = 0;
    attr[1].format = VK_FORMAT_R8G8B8A8_SNORM;
    attr[1].offset = 8;
    
    attr[2].location = 2;
    attr[2].binding = 0;
    attr[2].format = VK_FORMAT_R16G16_SFLOAT;
    attr[2].offset = 12;
    
    FW_GraphicsPipelineConfig mesh_pl_config = {
        .vert_path = "compiled/mesh.vert.spv",
        .frag_path = "compiled/mesh.frag.spv",
        .attrib_cnt = 3, .attribs = attr,
        .binding_cnt = 1, .bindings = &binding,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        .polygon_mode = VK_POLYGON_MODE_FILL,
        .cull_mode = VK_CULL_MODE_BACK_BIT,
        .front_face = VK_FRONT_FACE_COUNTER_CLOCKWISE,
        .depth_test = VK_TRUE,
        .depth_write = VK_TRUE,
        .depth_func = VK_COMPARE_OP_GREATER_OR_EQUAL,
        .color_attachment_cnt = 1,
        .color_attachments = &renderer->_render_tgt_fmt,
        .depth_attachment = renderer->_depth_tgt_fmt,
        .layout = pipe_layout,
        .sample_cnt = renderer->_max_sample_cnt
    };

    renderer->_mesh_pipeline = fw_new_graphics_pipeline(renderer, mesh_pl_config);
}

FW_Mesh fw_load_mesh_from_cmdl(FW_Renderer *renderer, const char *meshpath, const char *texturepath)
{
    FW_Mesh mesh = {.type = FW_MeshType_Model};

    FW_MappedFile mesh_fmap = fw_load_file(meshpath);
    FW_CompiledModel *buffer = mesh_fmap.data;
    
    uint32_t vertex_size = buffer->vertex_size;
    uint32_t index_size = buffer->index_size;
    mesh.num_indices = index_size / sizeof(uint32_t);
    
    uint8_t *vertex_data = &buffer->data_begin;
    uint8_t *index_data = vertex_data + vertex_size;
    
    VkxBufferCreateInfo buffer_info = {
        .size = vertex_size,
        .usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        .hostVisible = VK_TRUE
    };
    
    vkxCreateBuffer(renderer->devx, &buffer_info, &mesh.vbo);
    memcpy(mesh.vbo.data, vertex_data, vertex_size);

    buffer_info.size = index_size;
    buffer_info.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    buffer_info.hostVisible = VK_TRUE;
    
    vkxCreateBuffer(renderer->devx, &buffer_info, &mesh.ibo);
    memcpy(mesh.ibo.data, index_data, index_size);
    
    fw_close_file(&mesh_fmap);
    
    //mesh.texture = fw_texture_load_from_dds(renderer, &texturepath, 1);
    mesh.texture = fw_texture_generate_grid(renderer, 1024, 1024);
    mesh.set = fw_allocate_descriptor_sets(renderer, renderer->_render_pool, 1, &renderer->_mesh_set_layout);
    mesh.tex_sampler = fw_create_texture_sampler(renderer, &mesh.texture);
    
    VkDescriptorImageInfo img_info = {
        .sampler = mesh.tex_sampler,
        .imageView = mesh.texture.view,
        .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    };

    VkWriteDescriptorSet write = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = mesh.set,
        .dstBinding = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .pImageInfo = &img_info
    };

    vkUpdateDescriptorSets(renderer->devx.device, 1, &write, 0, 0);
    
    mesh.mesh_matrix = HMM_M4D(1.f);

    return mesh;
}

VkSampleCountFlagBits fw_get_max_usable_sample_count(VkPhysicalDevice phys)
{
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(phys, &props);
    VkSampleCountFlags counts = props.limits.framebufferColorSampleCounts &
                                props.limits.framebufferDepthSampleCounts;

    /*if (counts & VK_SAMPLE_COUNT_64_BIT) return VK_SAMPLE_COUNT_64_BIT;
    if (counts & VK_SAMPLE_COUNT_32_BIT) return VK_SAMPLE_COUNT_32_BIT;
    if (counts & VK_SAMPLE_COUNT_16_BIT) return VK_SAMPLE_COUNT_16_BIT;
    if (counts & VK_SAMPLE_COUNT_8_BIT)  return VK_SAMPLE_COUNT_8_BIT;
    Who even needs all of the above? 4x is good enough.
    */
    if (counts & VK_SAMPLE_COUNT_4_BIT)  return VK_SAMPLE_COUNT_4_BIT;
    if (counts & VK_SAMPLE_COUNT_2_BIT)  return VK_SAMPLE_COUNT_2_BIT;
    return VK_SAMPLE_COUNT_1_BIT;
}

FW_Renderer fw_renderer_new(int width, int height, const char *window_name)
{
    FW_Renderer renderer = {0};
    renderer.window = SDL_CreateWindow(window_name, width, height, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
    
    VkApplicationInfo app_info = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .apiVersion = VK_API_VERSION_1_3
    };

    uint32_t enabled_extension_count = 0;
    const char * const *enabled_extensions = SDL_Vulkan_GetInstanceExtensions(&enabled_extension_count);
    const char *enabled_layers[1] = {"VK_LAYER_KHRONOS_validation"};

    VkInstanceCreateInfo inst_info = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app_info,
        .enabledLayerCount = 1,
        .ppEnabledLayerNames = enabled_layers,
        .enabledExtensionCount = enabled_extension_count,
        .ppEnabledExtensionNames = enabled_extensions
    };

    vkCreateInstance(&inst_info, 0, &renderer.inst);
    SDL_Vulkan_CreateSurface(renderer.window, renderer.inst, 0, &renderer.surf);

    VkxDeviceCreateInfo dev_info = {
        .physicalDeviceType = VKX_PHYSICAL_DEVICE_TYPE_DEFAULT,
        .surface = renderer.surf
    };
    
    vkxCreateDevice(renderer.inst, &dev_info, &renderer.devx);
    vkxCreateSwapchain(renderer.devx, renderer.surf, &renderer.swapx);
    vkxCreateCommandStructs(renderer.devx, &renderer.cmdx);

    renderer._max_sample_cnt = fw_get_max_usable_sample_count(renderer.devx.physicalDevice);
    renderer._render_tgt_fmt = VK_FORMAT_R16G16B16A16_SFLOAT;
    renderer._depth_tgt_fmt = VK_FORMAT_D16_UNORM;

    renderer._render_tex = fw_texture_new(
        &renderer,
        renderer._render_tgt_fmt,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | 
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT,
        renderer.swapx.extent.width,
        renderer.swapx.extent.height,
        1,
        1, renderer._max_sample_cnt);
    
    renderer._resolve_tex = fw_texture_new(
        &renderer,
        renderer._render_tgt_fmt,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | 
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
        VK_IMAGE_USAGE_TRANSFER_DST_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT,
        renderer.swapx.extent.width,
        renderer.swapx.extent.height,
        1,
        1, VK_SAMPLE_COUNT_1_BIT);
    
    renderer._depth_tex = fw_texture_new(
        &renderer,
        renderer._depth_tgt_fmt,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
        renderer.swapx.extent.width,
        renderer.swapx.extent.height,
        1,
        1, renderer._max_sample_cnt);
    
     VkDescriptorPoolSize pool_sizes[] = {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,        1024 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 256 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,        256 },
        { VK_DESCRIPTOR_TYPE_SAMPLER,               256 },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2048 },
        { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,         1024 },
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,          256 },
        { VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,       128 },
    };

    VkDescriptorPoolCreateInfo pool_info = {
        .sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets       = 4096, // total number of descriptor sets that can be allocated
        .poolSizeCount = sizeof(pool_sizes) / sizeof(pool_sizes[0]),
        .pPoolSizes    = pool_sizes,
    };

    vkCreateDescriptorPool(renderer.devx.device, &pool_info, 0, &renderer._render_pool);
    
    fw_create_mesh_pipeline(&renderer);

    return renderer;
}

void fw_resize_window(FW_Renderer *renderer)
{
    vkQueueWaitIdle(renderer->devx.queue);
    vkDestroySwapchainKHR(renderer->devx.device, renderer->swapx.swapchain, 0);
    vkxCreateSwapchain(renderer->devx, renderer->surf, &renderer->swapx);

    fw_texture_destroy(renderer, &renderer->_render_tex);
    fw_texture_destroy(renderer, &renderer->_depth_tex);
    
    renderer->_render_tex = fw_texture_new(
        renderer,
        renderer->_render_tgt_fmt,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | 
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT,
        renderer->swapx.extent.width,
        renderer->swapx.extent.height,
        1,
        1, renderer->_max_sample_cnt);
    
    renderer->_resolve_tex = fw_texture_new(
        renderer,
        renderer->_render_tgt_fmt,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | 
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
        VK_IMAGE_USAGE_TRANSFER_DST_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT,
        renderer->swapx.extent.width,
        renderer->swapx.extent.height,
        1,
        1, VK_SAMPLE_COUNT_1_BIT);
    
    renderer->_depth_tex = fw_texture_new(
        renderer,
        renderer->_depth_tgt_fmt,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
        renderer->swapx.extent.width,
        renderer->swapx.extent.height,
        1,
        1, renderer->_max_sample_cnt);
}

void fw_set_window_relative_mouse_mode(FW_Renderer *renderer, bool toggle)
{
    SDL_SetWindowMouseGrab(renderer->window, toggle);
    SDL_SetWindowRelativeMouseMode(renderer->window, toggle);
}

void fw_begin_command(FW_Renderer *renderer)
{
    vkxResetFences(renderer->devx, renderer->cmdx);
    VkCommandBuffer cmdbuff;
    vkxGetRawCommandBuffer(renderer->cmdx, &cmdbuff);
    vkxBeginCommandBuffer(cmdbuff);
}

void fw_end_command(FW_Renderer *renderer)
{
    vkxIncrementCommandStructs(&renderer->cmdx);
}

void fw_begin_draw(FW_Renderer *renderer, FW_DrawingInfo draw_info)
{
    if(draw_info.rndtex == 0) draw_info.rndtex = &renderer->_render_tex;
    if(draw_info.use_depth && !draw_info.depthtex)
    {
        draw_info.depthtex = &renderer->_depth_tex;
    }

    renderer->_vp_width = draw_info.rndtex->rect.extent.width;
    renderer->_vp_height = draw_info.rndtex->rect.extent.height;
    
    VkCommandBuffer cmdbuff;
    vkxGetRawCommandBuffer(renderer->cmdx, &cmdbuff);

    VkxImageTransitionInfo trans_info = {
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .image = draw_info.rndtex->img,
    };

    vkxCmdTransitionImage(cmdbuff, &trans_info);
    VkClearValue clear_val = {
        .color = {
            draw_info.clearcol.r,
            draw_info.clearcol.g,
            draw_info.clearcol.b,
            draw_info.clearcol.a
        }
    };

    VkRenderingAttachmentInfo color_attr = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = draw_info.rndtex->view,
        .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .clearValue = clear_val
    };

    VkRenderingAttachmentInfo *depth_attachment = 0;
    VkRenderingAttachmentInfo _depth_attachment;
    if(draw_info.use_depth && draw_info.depthtex)
    {
        _depth_attachment = (VkRenderingAttachmentInfo){
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .imageView = draw_info.depthtex->view,
            .imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE
        };
        
        depth_attachment = &_depth_attachment;
    }
    
    VkRenderingInfo rnd_info = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea = draw_info.rndtex->rect,
        .layerCount = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments = &color_attr,
        .pDepthAttachment = depth_attachment
    };

    vkCmdBeginRendering(cmdbuff, &rnd_info);
}

void fw_end_draw(FW_Renderer *renderer)
{
    VkCommandBuffer cmdbuff;
    vkxGetRawCommandBuffer(renderer->cmdx, &cmdbuff);
    vkCmdEndRendering(cmdbuff);
}

void fw_blit_to_window(FW_Renderer *renderer, FW_Texture *render_tex, FW_Texture *resolve_tex)
{
    if(render_tex == 0) render_tex = &renderer->_render_tex;
    if(resolve_tex == 0 && render_tex->samples != VK_SAMPLE_COUNT_1_BIT) resolve_tex = &renderer->_resolve_tex;
    
    VkCommandBuffer cmdbuff;
    vkxGetRawCommandBuffer(renderer->cmdx, &cmdbuff);
    
    uint32_t swapidx = -1;
    vkxAcquireNextImage(renderer->devx, renderer->cmdx, renderer->swapx, &swapidx);

    VkxImageTransitionInfo trans_info = {0};

    trans_info.image         = renderer->swapx.swapchainImages[swapidx];
    trans_info.oldLayout     = VK_IMAGE_LAYOUT_UNDEFINED; // fresh from acquire
    trans_info.newLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    vkxCmdTransitionImage(cmdbuff, &trans_info);

    trans_info.image         = render_tex->img;
    trans_info.oldLayout     = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    trans_info.newLayout     = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    vkxCmdTransitionImage(cmdbuff, &trans_info);

    FW_Texture *blit_tex = render_tex;
    if(render_tex->samples != VK_SAMPLE_COUNT_1_BIT)
    {
        trans_info.image         = resolve_tex->img;
        trans_info.oldLayout     = VK_IMAGE_LAYOUT_UNDEFINED; // fresh from acquire
        trans_info.newLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        vkxCmdTransitionImage(cmdbuff, &trans_info);
        
        VkImageResolve resolve_region = {
            .srcSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .layerCount = 1},
            .extent = {.width = render_tex->rect.extent.width, .height = render_tex->rect.extent.height, .depth=1},
            .dstSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .layerCount = 1}
        };

        vkCmdResolveImage(cmdbuff,
            render_tex->img,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            resolve_tex->img,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            1, &resolve_region);
        
        trans_info.image         = resolve_tex->img;
        trans_info.oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; // fresh from acquire
        trans_info.newLayout     = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        vkxCmdTransitionImage(cmdbuff, &trans_info);
        
        blit_tex = resolve_tex;
    }

    VkImageBlit region = {
        .srcSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .layerCount = 1},
        .srcOffsets[1].x = render_tex->rect.extent.width,
        .srcOffsets[1].y = render_tex->rect.extent.height,
        .srcOffsets[1].z = 1,
        .dstSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .layerCount = 1},
        .dstOffsets[1].x = renderer->swapx.extent.width,
        .dstOffsets[1].y = renderer->swapx.extent.height,
        .dstOffsets[1].z = 1,
    };

    vkCmdBlitImage(cmdbuff,
        blit_tex->img,
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        renderer->swapx.swapchainImages[swapidx],
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1, &region, VK_FILTER_NEAREST);

    trans_info.image         = renderer->swapx.swapchainImages[swapidx];
    trans_info.oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    trans_info.newLayout     = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    vkxCmdTransitionImage(cmdbuff, &trans_info);

    vkxEndCommandBuffer(cmdbuff);

    VkPipelineStageFlags wait_dst_stage[1] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
    VkSubmitInfo submit = {
        .sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount   = 1,
        .pWaitSemaphores      = &renderer->devx.acqSemas[renderer->cmdx.frameIndex],
        .pWaitDstStageMask    = wait_dst_stage,
        .commandBufferCount   = 1,
        .pCommandBuffers      = &cmdbuff,
        .signalSemaphoreCount = 1,
        .pSignalSemaphores    = &renderer->devx.presSemas[renderer->cmdx.frameIndex]
    };

    vkQueueSubmit(renderer->devx.queue, 1, &submit, renderer->devx.fences[renderer->cmdx.frameIndex]);

    VkPresentInfoKHR pres_info = {
        .sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores    = &renderer->devx.presSemas[renderer->cmdx.frameIndex],
        .swapchainCount     = 1,
        .pSwapchains        = &renderer->swapx.swapchain,
        .pImageIndices      = &swapidx
    };

    vkQueuePresentKHR(renderer->devx.queue, &pres_info);
}

void fw_draw_mesh(FW_Renderer *renderer, FW_Mesh mesh, HMM_Mat4 transform)
{
    VkCommandBuffer cmd;
    vkxGetRawCommandBuffer(renderer->cmdx, &cmd);
    
    VkPipeline pipeline;
    VkPipelineLayout pipe_layout;

    HMM_Mat4 push_constants[2];
    int push_constant_cnt;
    
    switch(mesh.type)
    {
        case FW_MeshType_Model:
        {
            pipeline = renderer->_mesh_pipeline.pipeline;
            pipe_layout = renderer->_mesh_pipeline.layout;
            
            push_constants[0] = mesh.mesh_matrix;
            push_constants[1] = transform;
            push_constant_cnt = 2;
        } break;

        /*case FW_MeshType_skybox:
        {
            pipeline = skybox_pipeline;
            pipe_layout = skybox_pipe_layout;
            
            push_constants[0] = transform;
            push_constant_cnt = 1;
        } break;*/

        default:
            break;
    }
    
    VkViewport viewport = {
        .width = renderer->_vp_width,
        .height = renderer->_vp_height,
        .maxDepth = 1.0f
    };

    VkRect2D render_area = {
        .extent.width = renderer->_vp_width,
        .extent.height = renderer->_vp_height
    };
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &render_area);
    
    vkCmdPushConstants(cmd, pipe_layout, VK_SHADER_STAGE_VERTEX_BIT, 0,
                       push_constant_cnt * sizeof(HMM_Mat4), push_constants);
    
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout,
                            0, 1, &mesh.set, 0, 0);

    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &mesh.vbo.buffer, &offset);
    vkCmdBindIndexBuffer(cmd, mesh.ibo.buffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, mesh.num_indices, 1, 0, 0, 0);
}
