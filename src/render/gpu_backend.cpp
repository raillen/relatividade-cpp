// Backend principal: SDL_GPU (Vulkan, Direct3D 12, Metal).
//
// A cena e a interface sao desenhadas numa textura propria ("alvo"), e so no
// fim o alvo e copiado para a tela. Isso permite tirar print do quadro (teste de
// fumaca) e, no futuro, desenhar em resolucao baixa e ampliar (visual PS1).

#include "render/backend.h"

#include <RmlUi_Renderer_SDL_GPU.h>

#include <cstring>
#include <vector>

namespace rel {

namespace {

struct GpuMesh {
    SDL_GPUBuffer* vertices = nullptr;
    SDL_GPUBuffer* indices = nullptr;
    uint32_t index_count = 0;
};

class SdlGpuBackend final : public RenderBackend {
public:
    BackendKind kind() const override { return BackendKind::SdlGpu; }

    bool init(SDL_Window* window, const std::filesystem::path& shader_dir) override;
    void shutdown() override;
    MeshHandle upload_mesh(const ModelData& model) override;
    void release_mesh(MeshHandle mesh) override;
    Rml::RenderInterface* ui_render_interface() override { return ui_.get(); }

    bool begin_frame() override;
    void draw_scene(const SceneFrame& frame) override;
    void begin_ui() override { ui_->BeginFrame(cmd_, color_target_, target_w_, target_h_); }
    void end_ui() override { ui_->EndFrame(); }
    bool end_frame(const std::filesystem::path& screenshot) override;

    std::string description() const override {
        const char* driver = device_ ? SDL_GetGPUDeviceDriver(device_) : nullptr;
        return std::string("SDL_GPU (") + (driver ? driver : "?") + ")";
    }

private:
    SDL_GPUShader* load_shader(const std::filesystem::path& path, SDL_GPUShaderStage stage);
    bool ensure_targets(uint32_t width, uint32_t height);

    SDL_Window* window_ = nullptr;
    SDL_GPUDevice* device_ = nullptr;
    std::unique_ptr<RenderInterface_SDL_GPU> ui_;
    SDL_GPUGraphicsPipeline* pipeline_ = nullptr;
    std::vector<GpuMesh> meshes_;

    SDL_GPUTextureFormat color_format_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTextureFormat depth_format_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTexture* color_target_ = nullptr;
    SDL_GPUTexture* depth_target_ = nullptr;
    uint32_t target_w_ = 0;
    uint32_t target_h_ = 0;

    // Estado do quadro atual.
    SDL_GPUCommandBuffer* cmd_ = nullptr;
    SDL_GPUTexture* swapchain_ = nullptr;
};

bool SdlGpuBackend::init(SDL_Window* window, const std::filesystem::path& shader_dir) {
    window_ = window;

    // Pedimos SPIR-V porque e o que o build gera hoje. Quando o SDL_shadercross
    // entrar no build, acrescentar DXIL e MSL aqui.
    device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, /*debug_mode=*/false, nullptr);
    if (!device_) {
        SDL_Log("SDL_GPU indisponivel: %s", SDL_GetError());
        return false;
    }
    if (!SDL_ClaimWindowForGPUDevice(device_, window_)) {
        SDL_Log("SDL_ClaimWindowForGPUDevice falhou: %s", SDL_GetError());
        window_ = nullptr;
        return false;
    }

    color_format_ = SDL_GetGPUSwapchainTextureFormat(device_, window_);
    depth_format_ = SDL_GPU_TEXTUREFORMAT_D24_UNORM;
    if (!SDL_GPUTextureSupportsFormat(device_, depth_format_, SDL_GPU_TEXTURETYPE_2D,
                                      SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET))
        depth_format_ = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;

    SDL_GPUShader* vs = load_shader(shader_dir / "spirv" / "mesh.vert.spv", SDL_GPU_SHADERSTAGE_VERTEX);
    SDL_GPUShader* fs = load_shader(shader_dir / "spirv" / "mesh.frag.spv", SDL_GPU_SHADERSTAGE_FRAGMENT);
    if (!vs || !fs) return false;

    SDL_GPUVertexBufferDescription vb_desc{};
    vb_desc.slot = 0;
    vb_desc.pitch = sizeof(MeshVertex);
    vb_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

    SDL_GPUVertexAttribute attrs[3]{};
    attrs[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(MeshVertex, position)};
    attrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(MeshVertex, normal)};
    attrs[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(MeshVertex, color)};

    SDL_GPUColorTargetDescription color_desc{};
    color_desc.format = color_format_;

    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vs;
    info.fragment_shader = fs;
    info.vertex_input_state.vertex_buffer_descriptions = &vb_desc;
    info.vertex_input_state.num_vertex_buffers = 1;
    info.vertex_input_state.vertex_attributes = attrs;
    info.vertex_input_state.num_vertex_attributes = 3;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    // Sem descarte de faces: modelos de geradores as vezes tem faces de um lado so,
    // e no jogo a camera vai ver as coisas de todos os lados.
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write = true;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    info.target_info.color_target_descriptions = &color_desc;
    info.target_info.num_color_targets = 1;
    info.target_info.has_depth_stencil_target = true;
    info.target_info.depth_stencil_format = depth_format_;

    pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &info);
    SDL_ReleaseGPUShader(device_, vs);
    SDL_ReleaseGPUShader(device_, fs);
    if (!pipeline_) {
        SDL_Log("Pipeline falhou: %s", SDL_GetError());
        return false;
    }

    ui_ = std::make_unique<RenderInterface_SDL_GPU>(device_, window_);
    return true;
}

SDL_GPUShader* SdlGpuBackend::load_shader(const std::filesystem::path& path, SDL_GPUShaderStage stage) {
    size_t size = 0;
    void* code = SDL_LoadFile(path.string().c_str(), &size);
    if (!code) {
        SDL_Log("Shader nao encontrado: %s (%s)", path.string().c_str(), SDL_GetError());
        return nullptr;
    }
    SDL_GPUShaderCreateInfo info{};
    info.code = static_cast<const Uint8*>(code);
    info.code_size = size;
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_uniform_buffers = 1;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device_, &info);
    SDL_free(code);
    if (!shader) SDL_Log("SDL_CreateGPUShader falhou (%s): %s", path.string().c_str(), SDL_GetError());
    return shader;
}

void SdlGpuBackend::release_mesh(MeshHandle mesh) {
    if (mesh < 0 || mesh >= static_cast<MeshHandle>(meshes_.size())) return;
    GpuMesh& m = meshes_[static_cast<std::size_t>(mesh)];
    if (!m.vertices) return;
    SDL_ReleaseGPUBuffer(device_, m.vertices);
    SDL_ReleaseGPUBuffer(device_, m.indices);
    m = GpuMesh{};
}

MeshHandle SdlGpuBackend::upload_mesh(const ModelData& model) {
    if (model.vertices.empty() || model.indices.empty()) return kNoMesh;
    const auto vb_size = static_cast<Uint32>(model.vertices.size() * sizeof(MeshVertex));
    const auto ib_size = static_cast<Uint32>(model.indices.size() * sizeof(uint32_t));

    GpuMesh mesh;
    SDL_GPUBufferCreateInfo vb_info{SDL_GPU_BUFFERUSAGE_VERTEX, vb_size, 0};
    SDL_GPUBufferCreateInfo ib_info{SDL_GPU_BUFFERUSAGE_INDEX, ib_size, 0};
    mesh.vertices = SDL_CreateGPUBuffer(device_, &vb_info);
    mesh.indices = SDL_CreateGPUBuffer(device_, &ib_info);

    SDL_GPUTransferBufferCreateInfo tb_info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, vb_size + ib_size, 0};
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device_, &tb_info);
    if (!mesh.vertices || !mesh.indices || !transfer) {
        SDL_Log("Falha ao criar buffers: %s", SDL_GetError());
        if (mesh.vertices) SDL_ReleaseGPUBuffer(device_, mesh.vertices);
        if (mesh.indices) SDL_ReleaseGPUBuffer(device_, mesh.indices);
        if (transfer) SDL_ReleaseGPUTransferBuffer(device_, transfer);
        return kNoMesh;
    }
    auto* mapped = static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(device_, transfer, false));
    std::memcpy(mapped, model.vertices.data(), vb_size);
    std::memcpy(mapped + vb_size, model.indices.data(), ib_size);
    SDL_UnmapGPUTransferBuffer(device_, transfer);

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTransferBufferLocation src{transfer, 0};
    SDL_GPUBufferRegion dst{mesh.vertices, 0, vb_size};
    SDL_UploadToGPUBuffer(copy, &src, &dst, false);
    src.offset = vb_size;
    dst = {mesh.indices, 0, ib_size};
    SDL_UploadToGPUBuffer(copy, &src, &dst, false);
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(device_, transfer);

    mesh.index_count = static_cast<uint32_t>(model.indices.size());
    meshes_.push_back(mesh);
    return static_cast<MeshHandle>(meshes_.size() - 1);
}

bool SdlGpuBackend::ensure_targets(uint32_t width, uint32_t height) {
    if (color_target_ && width == target_w_ && height == target_h_) return true;
    if (color_target_) SDL_ReleaseGPUTexture(device_, color_target_);
    if (depth_target_) SDL_ReleaseGPUTexture(device_, depth_target_);

    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;

    info.format = color_format_;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    color_target_ = SDL_CreateGPUTexture(device_, &info);

    info.format = depth_format_;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    depth_target_ = SDL_CreateGPUTexture(device_, &info);

    target_w_ = width;
    target_h_ = height;
    return color_target_ && depth_target_;
}

bool SdlGpuBackend::begin_frame() {
    cmd_ = SDL_AcquireGPUCommandBuffer(device_);
    Uint32 w = 0, h = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd_, window_, &swapchain_, &w, &h)) {
        SDL_Log("Swapchain: %s", SDL_GetError());
        SDL_CancelGPUCommandBuffer(cmd_);
        cmd_ = nullptr;
        return false;
    }
    if (!swapchain_) {  // janela minimizada
        SDL_SubmitGPUCommandBuffer(cmd_);
        cmd_ = nullptr;
        return false;
    }
    return ensure_targets(w, h);
}

void SdlGpuBackend::draw_scene(const SceneFrame& frame) {
    const glm::vec3 sky = frame.lighting.sky_color;
    SDL_GPUColorTargetInfo color{};
    color.texture = color_target_;
    color.clear_color = {sky.r, sky.g, sky.b, 1.0f};
    color.load_op = SDL_GPU_LOADOP_CLEAR;
    color.store_op = SDL_GPU_STOREOP_STORE;

    SDL_GPUDepthStencilTargetInfo depth{};
    depth.texture = depth_target_;
    depth.clear_depth = 1.0f;
    depth.load_op = SDL_GPU_LOADOP_CLEAR;
    depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;

    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd_, &color, 1, &depth);
    SDL_BindGPUGraphicsPipeline(pass, pipeline_);
    const MeshFragmentUniforms light = fragment_uniforms(frame.lighting);
    SDL_PushGPUFragmentUniformData(cmd_, 0, &light, sizeof(light));
    MeshVertexUniforms vu{};
    vu.view_proj = view_projection(frame.camera, static_cast<float>(target_w_) / static_cast<float>(target_h_));
    for (const DrawItem& item : frame.items) {
        if (item.mesh < 0 || item.mesh >= static_cast<MeshHandle>(meshes_.size())) continue;
        const GpuMesh& mesh = meshes_[static_cast<std::size_t>(item.mesh)];
        if (!mesh.vertices) continue;
        vu.model = item.transform;
        vu.tint = item.tint;
        SDL_PushGPUVertexUniformData(cmd_, 0, &vu, sizeof(vu));
        SDL_GPUBufferBinding vb{mesh.vertices, 0};
        SDL_GPUBufferBinding ib{mesh.indices, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        SDL_DrawGPUIndexedPrimitives(pass, mesh.index_count, 1, 0, 0, 0);
    }
    SDL_EndGPURenderPass(pass);
}

bool SdlGpuBackend::end_frame(const std::filesystem::path& screenshot) {
    SDL_GPUTransferBuffer* readback = nullptr;
    if (!screenshot.empty()) {
        SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, target_w_ * target_h_ * 4, 0};
        readback = SDL_CreateGPUTransferBuffer(device_, &info);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd_);
        SDL_GPUTextureRegion src{};
        src.texture = color_target_;
        src.w = target_w_;
        src.h = target_h_;
        src.d = 1;
        SDL_GPUTextureTransferInfo dst{};
        dst.transfer_buffer = readback;
        SDL_DownloadFromGPUTexture(copy, &src, &dst);
        SDL_EndGPUCopyPass(copy);
    }

    // Copia o alvo para a tela. Nearest: pixels nitidos quando ampliar uma resolucao baixa.
    SDL_GPUBlitInfo blit{};
    blit.source.texture = color_target_;
    blit.source.w = target_w_;
    blit.source.h = target_h_;
    blit.destination.texture = swapchain_;
    blit.destination.w = target_w_;
    blit.destination.h = target_h_;
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_NEAREST;
    SDL_BlitGPUTexture(cmd_, &blit);
    SDL_SubmitGPUCommandBuffer(cmd_);
    cmd_ = nullptr;

    if (!readback) return true;
    SDL_WaitForGPUIdle(device_);
    SDL_PixelFormat format = SDL_PIXELFORMAT_UNKNOWN;
    if (color_format_ == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM) format = SDL_PIXELFORMAT_BGRA32;
    if (color_format_ == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM) format = SDL_PIXELFORMAT_RGBA32;
    bool ok = false;
    if (format != SDL_PIXELFORMAT_UNKNOWN) {
        const void* pixels = SDL_MapGPUTransferBuffer(device_, readback, false);
        ok = save_png_rgba(screenshot, pixels, static_cast<int>(target_w_), static_cast<int>(target_h_), format);
        SDL_UnmapGPUTransferBuffer(device_, readback);
    } else {
        SDL_Log("Formato da tela nao suportado no print: %d", static_cast<int>(color_format_));
    }
    SDL_ReleaseGPUTransferBuffer(device_, readback);
    return ok;
}

void SdlGpuBackend::shutdown() {
    if (!device_) return;
    SDL_WaitForGPUIdle(device_);
    if (ui_) ui_->Shutdown();
    ui_.reset();
    for (const GpuMesh& m : meshes_) {
        if (!m.vertices) continue;
        SDL_ReleaseGPUBuffer(device_, m.vertices);
        SDL_ReleaseGPUBuffer(device_, m.indices);
    }
    meshes_.clear();
    if (color_target_) SDL_ReleaseGPUTexture(device_, color_target_);
    if (depth_target_) SDL_ReleaseGPUTexture(device_, depth_target_);
    if (pipeline_) SDL_ReleaseGPUGraphicsPipeline(device_, pipeline_);
    if (window_) SDL_ReleaseWindowFromGPUDevice(device_, window_);
    SDL_DestroyGPUDevice(device_);
    device_ = nullptr;
}

}  // namespace

std::unique_ptr<RenderBackend> make_sdl_gpu_backend() { return std::make_unique<SdlGpuBackend>(); }

}  // namespace rel
