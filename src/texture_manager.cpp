// texture_manager.cpp — PNG loading via stb_image + SDL texture creation

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "texture_manager.h"
#include "resources.h"
#include "mac_compat.h"   // OI_TRACE startup diagnostics
#include <SDL.h>

TextureManager g_textures;

// Helper: warn once per resource ID, with shared state across all blit_sub overloads
static void warn_once_for_resource(int resID) {
    static bool warned_for_id[10000] = {};

    if (resID >= 0 && resID < 10000) {
        if (!warned_for_id[resID]) {
            SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "TextureManager::blit_sub: failed to load resource %d", resID);
            warned_for_id[resID] = true;
        }
    } else {
        // Out-of-range ID: always log since we can't track it
        SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "TextureManager::blit_sub: failed to load resource %d (out of range)", resID);
    }
}

void TextureManager::init(SDL_Renderer* r) {
    renderer = r;
}

void TextureManager::shutdown() {
    for (auto& [id, tex] : textures) {
        if (tex) SDL_DestroyTexture(tex);
    }
    textures.clear();
    for (auto& [id, tex] : sprites) {
        if (tex) SDL_DestroyTexture(tex);
    }
    sprites.clear();
    renderer = nullptr;
}

// Load a PNG from path into an SDL_Texture. color_key=true makes pure white transparent
// (used for PIC4 sprites which use white=0xFF as their mask color).
static SDL_Texture* load_png_texture(SDL_Renderer* renderer, const char* path, bool color_key) {
    // Guard against NULL renderer (asm-diff test harness, headless build).
    // SDL_CreateTextureFromSurface with NULL renderer is undefined behavior
    // and crashes on Win64. The cpp side's `if (tex && g_sdl_renderer)` guard
    // after the call would skip the blit, but the crashed call happens BEFORE
    // the guard, so we must no-op it here.
    if (!renderer) return nullptr;
    OI_TRACE("load_png: pre stbi_load");
    {
        char label[1024];
        std::snprintf(label, sizeof(label), "load_png: path=%s", path);
        OI_TRACE(label);
    }
    int w, h, channels;
    unsigned char* pixels = stbi_load(path, &w, &h, &channels, 4);
    if (!pixels) { OI_TRACE("load_png: stbi_load returned NULL"); return nullptr; }

    OI_TRACE("load_png: pre CreateRGBSurfaceWithFormatFrom");
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(
        pixels, w, h, 32, w * 4, SDL_PIXELFORMAT_RGBA32);
    if (!surface) {
        stbi_image_free(pixels);
        return nullptr;
    }

    if (color_key)
        SDL_SetColorKey(surface, SDL_TRUE, SDL_MapRGB(surface->format, 255, 255, 255));

    OI_TRACE("load_png: pre CreateTextureFromSurface");
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surface);
    OI_TRACE("load_png: post CreateTextureFromSurface");
    SDL_FreeSurface(surface);
    stbi_image_free(pixels);
    return tex;
}

SDL_Texture* TextureManager::load(int resourceID) {
    auto it = textures.find(resourceID);
    if (it != textures.end()) return it->second;

    std::string path = resource_path(ResourceType::PIC4, resourceID);
    if (path.empty()) path = resource_path(ResourceType::PIC1, resourceID);
    if (path.empty()) {
        SDL_Log("TextureManager: no path for resource %d", resourceID);
        return nullptr;
    }

    SDL_Texture* tex = load_png_texture(renderer, path.c_str(), false);
    if (!tex) {
        SDL_Log("TextureManager: failed to load resource %d from '%s': %s",
                resourceID, path.c_str(), SDL_GetError());
        return nullptr;
    }

    int w, h;
    SDL_QueryTexture(tex, nullptr, nullptr, &w, &h);
    SDL_Log("TextureManager: loaded resource %d (%dx%d) from '%s'", resourceID, w, h, path.c_str());
    textures[resourceID] = tex;
    return tex;
}

SDL_Texture* TextureManager::get(int resourceID) const {
    auto it = textures.find(resourceID);
    return (it != textures.end()) ? it->second : nullptr;
}

SDL_Texture* TextureManager::load_sprite(int pict_id) {
    auto it = sprites.find(pict_id);
    if (it != sprites.end()) return it->second;

    std::string path = resource_path(ResourceType::SPRITE, pict_id);
    if (path.empty()) return nullptr;  // sparse table — ID not in game

    SDL_Texture* tex = load_png_texture(renderer, path.c_str(), true);
    if (!tex) {
        SDL_Log("TextureManager: sprite %d failed from '%s': %s", pict_id, path.c_str(), SDL_GetError());
        sprites[pict_id] = nullptr;  // cache miss to avoid retrying missing files
        return nullptr;
    }

    int w, h;
    SDL_QueryTexture(tex, nullptr, nullptr, &w, &h);
    SDL_Log("TextureManager: sprite %d (%dx%d) loaded", pict_id, w, h);
    sprites[pict_id] = tex;
    return tex;
}

SDL_Texture* TextureManager::get_sprite(int pict_id) const {
    auto it = sprites.find(pict_id);
    if (it != sprites.end()) return it->second;
    return const_cast<TextureManager*>(this)->load_sprite(pict_id);
}

void TextureManager::getSize(int resourceID, int* w, int* h) const {
    auto* tex = get(resourceID);
    if (!tex) {
        tex = const_cast<TextureManager*>(this)->load(resourceID);  // auto-load fallback
    }
    if (tex) {
        SDL_QueryTexture(tex, nullptr, nullptr, w, h);
    } else {
        if (w) *w = 0;
        if (h) *h = 0;
    }
}

void TextureManager::blit_sub(int resID, const SDL_Rect& src, int dx, int dy) {
    // Auto-load if not cached
    SDL_Texture* tex = get(resID);
    if (!tex) {
        tex = load(resID);
    }

    if (!tex) {
        // Warn once per resource ID (shared state across all blit_sub overloads)
        warn_once_for_resource(resID);
        return;
    }

    // Create destination rect at (dx, dy) with src dimensions
    SDL_Rect dst = { dx, dy, src.w, src.h };
    SDL_RenderCopy(renderer, tex, &src, &dst);
}

void TextureManager::blit_sub(int resID, const SDL_Rect& src, const SDL_Rect& dst) {
    // Auto-load if not cached
    SDL_Texture* tex = get(resID);
    if (!tex) {
        tex = load(resID);
    }

    if (!tex) {
        // Warn once per resource ID (shared state across all blit_sub overloads)
        warn_once_for_resource(resID);
        return;
    }

    SDL_RenderCopy(renderer, tex, &src, &dst);
}
