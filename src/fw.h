#pragma once

#include <stdbool.h>
#include <SDL3/SDL.h>

#include <vulkan/vulkan.h>
#include "vulkanx.h"
#include "HandmadeMath.h"

typedef uint32_t FW_Bool;

typedef struct
{
    VkImage img;
    VkImageView view;
    VkRect2D rect;
    VmaAllocation allocation;
    uint32_t mip_count;
    VkSampleCountFlagBits samples;
} FW_Texture;

typedef struct
{
    float r;
    float g;
    float b;
    float a;
} FW_ClearColor;

typedef enum
{
    FW_MeshType_Model,
    FW_MeshType_Skybox,
    FW_MeshType_COUNT
} FW_MeshType;

typedef struct
{
    VkxBuffer vbo;
    VkxBuffer ibo;
    uint32_t num_indices;
    FW_Texture texture;
    VkSampler tex_sampler;
    VkDescriptorSet set;
    HMM_Mat4 mesh_matrix;
    FW_MeshType type;
} FW_Mesh;

typedef struct
{
    FW_ClearColor clearcol;
    FW_Texture *rndtex;
    FW_Texture *depthtex;
    FW_Bool use_depth;
} FW_DrawingInfo;

typedef struct
{
    VkPipeline pipeline;
    VkPipelineLayout layout;
} FW_Pipeline;

typedef struct
{
    SDL_Window *window;
    VkInstance inst;
    VkSurfaceKHR surf;
    VkxDevice devx;
    VkxSwapchain swapx;
    VkxCommandStructs cmdx;

    VkSampleCountFlagBits _max_sample_cnt;
    VkFormat _render_tgt_fmt;
    FW_Texture _render_tex;
    FW_Texture _resolve_tex;
    VkFormat _depth_tgt_fmt;
    FW_Texture _depth_tex;

    VkDescriptorPool _render_pool;
    
    FW_Pipeline _mesh_pipeline;
    VkDescriptorSetLayout _mesh_set_layout;

    int _vp_width; int _vp_height;
} FW_Renderer;

FW_Renderer fw_renderer_new(int width, int height, const char *window_name);
void fw_resize_window(FW_Renderer *renderer);
void fw_set_window_relative_mouse_mode(FW_Renderer *renderer, bool toggle);

FW_Texture fw_texture_new(FW_Renderer *renderer, VkFormat format, VkImageUsageFlags usage, int width, int height, int mip_count, int array_layers, VkSampleCountFlagBits samples);
FW_Texture fw_texture_load_from_dds(FW_Renderer *renderer, const char **texpaths, int ntextures);
void fw_texture_destroy(FW_Renderer *renderer, FW_Texture *texture);
FW_Mesh fw_load_mesh_from_cmdl(FW_Renderer *renderer, const char *meshpath, const char *texturepath);

void fw_begin_command(FW_Renderer *renderer);
void fw_end_command(FW_Renderer *renderer);
void fw_begin_draw(FW_Renderer *renderer, FW_DrawingInfo draw_info);
void fw_end_draw(FW_Renderer *renderer);
void fw_blit_to_window(FW_Renderer *renderer, FW_Texture *render_tex, FW_Texture *resolve_tex);
void fw_draw_mesh(FW_Renderer *renderer, FW_Mesh mesh, HMM_Mat4 transform);
