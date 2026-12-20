// Backend de reserva: OpenGL 3.3 core.
//
// Entra quando o SDL_GPU nao consegue abrir (sem Vulkan/D3D12/Metal funcionando)
// ou quando o jogador pede --renderer opengl. Desenha a mesma cena com os
// mesmos valores de luz e neblina, e usa o renderizador OpenGL 3 oficial do
// RmlUi, que e o mais completo dele (sombras, filtros, gradientes, mascaras).
//
// As funcoes do OpenGL vem do carregador glad que o proprio RmlUi traz
// (RmlUi_Include_GL3.h, implementado dentro de RmlUi_Renderer_GL3.cpp).

#include "render/backend.h"

#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>  // WebGL2
#else
#include <RmlUi_Include_GL3.h>
#endif
#include <RmlUi_Renderer_GL3.h>

#include <glm/gtc/type_ptr.hpp>

#include <string>
#include <vector>

namespace rel {

namespace {

class GlBackend final : public RenderBackend {
public:
    BackendKind kind() const override { return BackendKind::OpenGL; }

    void before_window_created() override {
#ifdef __EMSCRIPTEN__
        // No navegador: OpenGL ES 3.0, que o Emscripten entrega como WebGL2.
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
#endif
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
        SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);  // o RmlUi GL3 usa stencil para recortes
    }
    SDL_WindowFlags window_flags() const override { return SDL_WINDOW_OPENGL; }

    bool init(SDL_Window* window, const std::filesystem::path& shader_dir) override;
    void shutdown() override;
    MeshHandle upload_mesh(const ModelData& model) override;
    void release_mesh(MeshHandle mesh) override;
    Rml::RenderInterface* ui_render_interface() override { return ui_.get(); }

    bool begin_frame() override;
    void draw_scene(const SceneFrame& frame) override;
    void begin_ui() override {
        ui_->SetViewport(width_, height_);
        ui_->BeginFrame();
    }
    void end_ui() override { ui_->EndFrame(); }
    bool end_frame(const std::filesystem::path& screenshot) override;

    std::string description() const override { return description_; }

private:
    GLuint compile_program(const std::filesystem::path& vert, const std::filesystem::path& frag);

    SDL_Window* window_ = nullptr;
    SDL_GLContext context_ = nullptr;
    bool glad_loaded_ = false;
    std::unique_ptr<RenderInterface_GL3> ui_;
    GLuint program_ = 0;
    GLint loc_view_proj_ = -1, loc_model_ = -1, loc_tint_ = -1;
    GLint loc_sun_ = -1, loc_fill_ = -1, loc_hemi_sky_ = -1, loc_hemi_ground_ = -1, loc_fog_ = -1, loc_fog_range_ = -1;
    struct GlMesh {
        GLuint vao = 0, vbo = 0, ebo = 0;
        GLsizei index_count = 0;
    };
    std::vector<GlMesh> meshes_;
    int width_ = 0, height_ = 0;
    std::string description_ = "OpenGL";
};

std::string read_text(const std::filesystem::path& path) {
    size_t size = 0;
    void* data = SDL_LoadFile(path.string().c_str(), &size);
    if (!data) return {};
    std::string text(static_cast<const char*>(data), size);
    SDL_free(data);
#ifdef __EMSCRIPTEN__
    // WebGL2 usa GLSL ES 3.00: troca so a primeira linha e define a precisao.
    const auto eol = text.find('\n');
    if (text.rfind("#version 330 core", 0) == 0 && eol != std::string::npos)
        text = "#version 300 es\nprecision highp float;\n" + text.substr(eol + 1);
#endif
    return text;
}

GLuint compile_stage(GLenum stage, const std::string& source, const std::string& name) {
    GLuint shader = glCreateShader(stage);
    const char* src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        SDL_Log("Erro no shader %s: %s", name.c_str(), log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint GlBackend::compile_program(const std::filesystem::path& vert, const std::filesystem::path& frag) {
    const std::string vs_src = read_text(vert), fs_src = read_text(frag);
    if (vs_src.empty() || fs_src.empty()) {
        SDL_Log("Shaders OpenGL nao encontrados em %s", vert.parent_path().string().c_str());
        return 0;
    }
    GLuint vs = compile_stage(GL_VERTEX_SHADER, vs_src, vert.filename().string());
    GLuint fs = compile_stage(GL_FRAGMENT_SHADER, fs_src, frag.filename().string());
    if (!vs || !fs) return 0;
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glBindAttribLocation(program, 0, "in_position");
    glBindAttribLocation(program, 1, "in_normal");
    glBindAttribLocation(program, 2, "in_color");
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        SDL_Log("Erro ao ligar o programa OpenGL: %s", log);
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

bool GlBackend::init(SDL_Window* window, const std::filesystem::path& shader_dir) {
    window_ = window;
    context_ = SDL_GL_CreateContext(window_);
    if (!context_) {
        SDL_Log("OpenGL 3.3 indisponivel: %s", SDL_GetError());
        return false;
    }
    SDL_GL_MakeCurrent(window_, context_);
    SDL_GL_SetSwapInterval(1);

    Rml::String message;
    if (!RmlGL3::Initialize(&message)) {
        SDL_Log("Carregador OpenGL falhou: %s", message.c_str());
        return false;
    }
    glad_loaded_ = true;

    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const auto* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    // Texto curto para a tela: "OpenGL 4.5 (llvmpipe)".
    std::string v = version ? version : "?", r = renderer ? renderer : "?";
    v = v.substr(0, v.find(' '));
    r = r.substr(0, r.find(" ("));
    description_ = "OpenGL " + v + " (" + r + ")";

    program_ = compile_program(shader_dir / "gl" / "mesh.vert", shader_dir / "gl" / "mesh.frag");
    if (!program_) return false;
    loc_view_proj_ = glGetUniformLocation(program_, "view_proj");
    loc_model_ = glGetUniformLocation(program_, "model");
    loc_tint_ = glGetUniformLocation(program_, "tint");
    loc_sun_ = glGetUniformLocation(program_, "sun");
    loc_fill_ = glGetUniformLocation(program_, "fill");
    loc_hemi_sky_ = glGetUniformLocation(program_, "hemi_sky");
    loc_hemi_ground_ = glGetUniformLocation(program_, "hemi_ground");
    loc_fog_ = glGetUniformLocation(program_, "fog_color");
    loc_fog_range_ = glGetUniformLocation(program_, "fog_range");

    ui_ = std::make_unique<RenderInterface_GL3>();
    if (!*ui_) {
        SDL_Log("Renderizador OpenGL do RmlUi nao iniciou");
        return false;
    }
    return true;
}

void GlBackend::release_mesh(MeshHandle mesh) {
    if (mesh < 0 || mesh >= static_cast<MeshHandle>(meshes_.size())) return;
    GlMesh& m = meshes_[static_cast<std::size_t>(mesh)];
    if (m.vao == 0) return;
    glDeleteBuffers(1, &m.vbo);
    glDeleteBuffers(1, &m.ebo);
    glDeleteVertexArrays(1, &m.vao);
    m = GlMesh{};
}

MeshHandle GlBackend::upload_mesh(const ModelData& model) {
    if (model.vertices.empty() || model.indices.empty()) return kNoMesh;
    GlMesh m;
    glGenVertexArrays(1, &m.vao);
    glGenBuffers(1, &m.vbo);
    glGenBuffers(1, &m.ebo);
    glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(model.vertices.size() * sizeof(MeshVertex)),
                 model.vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(model.indices.size() * sizeof(uint32_t)),
                 model.indices.data(), GL_STATIC_DRAW);
    const auto stride = static_cast<GLsizei>(sizeof(MeshVertex));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(MeshVertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(MeshVertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(MeshVertex, color)));
    glBindVertexArray(0);
    m.index_count = static_cast<GLsizei>(model.indices.size());
    if (glGetError() != GL_NO_ERROR) return kNoMesh;
    meshes_.push_back(m);
    return static_cast<MeshHandle>(meshes_.size() - 1);
}

bool GlBackend::begin_frame() {
    SDL_GetWindowSizeInPixels(window_, &width_, &height_);
    return width_ > 0 && height_ > 0;
}

void GlBackend::draw_scene(const SceneFrame& frame) {
    const glm::vec3 sky = frame.lighting.sky_color;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width_, height_);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(sky.r, sky.g, sky.b, 1.0f);
#ifdef __EMSCRIPTEN__
    glClearDepthf(1.0f);
#else
    glClearDepth(1.0);
#endif
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    // A projecao do projeto da profundidade 0..1; o OpenGL quer -1..1.
    // Esta matriz faz z' = 2z - w, sem precisar de glClipControl (GL 4.5).
    glm::mat4 to_gl_depth(1.0f);
    to_gl_depth[2][2] = 2.0f;
    to_gl_depth[3][2] = -1.0f;
    const glm::mat4 vp =
        to_gl_depth * view_projection(frame.camera, static_cast<float>(width_) / static_cast<float>(height_));
    const MeshFragmentUniforms l = fragment_uniforms(frame.lighting);

    glUseProgram(program_);
    glUniformMatrix4fv(loc_view_proj_, 1, GL_FALSE, glm::value_ptr(vp));
    glUniform4fv(loc_sun_, 1, glm::value_ptr(l.sun));
    glUniform4fv(loc_fill_, 1, glm::value_ptr(l.fill));
    glUniform4fv(loc_hemi_sky_, 1, glm::value_ptr(l.hemi_sky));
    glUniform4fv(loc_hemi_ground_, 1, glm::value_ptr(l.hemi_ground));
    glUniform4fv(loc_fog_, 1, glm::value_ptr(l.fog));
    glUniform4fv(loc_fog_range_, 1, glm::value_ptr(l.fog_range));
    for (const DrawItem& item : frame.items) {
        if (item.mesh < 0 || item.mesh >= static_cast<MeshHandle>(meshes_.size())) continue;
        const GlMesh& m = meshes_[static_cast<std::size_t>(item.mesh)];
        if (m.vao == 0) continue;
        glUniformMatrix4fv(loc_model_, 1, GL_FALSE, glm::value_ptr(item.transform));
        glUniform4fv(loc_tint_, 1, glm::value_ptr(item.tint));
        glBindVertexArray(m.vao);
        glDrawElements(GL_TRIANGLES, m.index_count, GL_UNSIGNED_INT, nullptr);
    }
    glBindVertexArray(0);
    glUseProgram(0);
    glDisable(GL_DEPTH_TEST);
}

bool GlBackend::end_frame(const std::filesystem::path& screenshot) {
    bool ok = true;
    if (!screenshot.empty()) {
        // Le o quadro de tras (ainda nao mostrado). O OpenGL guarda de baixo para cima.
        std::vector<uint8_t> pixels(static_cast<size_t>(width_) * height_ * 4);
        std::vector<uint8_t> flipped(pixels.size());
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glReadBuffer(GL_BACK);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, width_, height_, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        const size_t row = static_cast<size_t>(width_) * 4;
        for (int y = 0; y < height_; ++y)
            std::copy_n(pixels.data() + (height_ - 1 - y) * row, row, flipped.data() + y * row);
        ok = save_png_rgba(screenshot, flipped.data(), width_, height_, SDL_PIXELFORMAT_RGBA32);
    }
    SDL_GL_SwapWindow(window_);
    return ok;
}

void GlBackend::shutdown() {
    if (!context_) return;
    ui_.reset();
    if (glad_loaded_) {
        for (const GlMesh& m : meshes_) {
            if (m.vao == 0) continue;
            glDeleteBuffers(1, &m.vbo);
            glDeleteBuffers(1, &m.ebo);
            glDeleteVertexArrays(1, &m.vao);
        }
        meshes_.clear();
        if (program_) glDeleteProgram(program_);
        RmlGL3::Shutdown();
    }
    SDL_GL_DestroyContext(context_);
    context_ = nullptr;
}

}  // namespace

std::unique_ptr<RenderBackend> make_gl_backend() { return std::make_unique<GlBackend>(); }

}  // namespace rel
