#include "render/backend.h"

#include <SDL3_image/SDL_image.h>
#include <glm/gtc/matrix_transform.hpp>

namespace rel {

glm::mat4 view_projection(const Camera& camera, float aspect) {
    // GLM_FORCE_DEPTH_ZERO_TO_ONE esta ligado no projeto: profundidade 0..1.
    return glm::perspective(glm::radians(camera.fov_y_degrees), aspect, camera.near_plane, camera.far_plane) *
           glm::lookAt(camera.eye, camera.target, camera.up);
}

bool save_png_rgba(const std::filesystem::path& path, const void* pixels, int width, int height,
                   SDL_PixelFormat format) {
    SDL_Surface* surface = SDL_CreateSurfaceFrom(width, height, format, const_cast<void*>(pixels), width * 4);
    if (!surface) return false;
    // A tela nao tem transparencia: grava RGB sem alfa.
    SDL_Surface* opaque = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGB24);
    const bool ok = opaque && IMG_SavePNG(opaque, path.string().c_str());
    if (!ok) SDL_Log("Nao consegui salvar %s: %s", path.string().c_str(), SDL_GetError());
    SDL_DestroySurface(opaque);
    SDL_DestroySurface(surface);
    return ok;
}

}  // namespace rel
