#pragma once
// =============================================================================
// texture_manager.h — Simple texture cache keyed by resource ID
//
// Loads PNG files via stb_image and creates SDL textures.
// Uses resource_path() from resources.h to map IDs to file paths.
// =============================================================================

#include <SDL.h>
#include <unordered_map>
#include <string>

struct TextureManager {
    SDL_Renderer* renderer = nullptr;
    std::unordered_map<int, SDL_Texture*> textures;
    std::unordered_map<int, SDL_Texture*> sprites;  // PIC4 game sprites, keyed by PICT ID

    void init(SDL_Renderer* r);
    void shutdown();

    // Load a PNG by resource ID (tries PIC4 first, then PIC1)
    SDL_Texture* load(int resourceID);

    // Get previously loaded texture (returns nullptr if not loaded)
    SDL_Texture* get(int resourceID) const;

    // Load/get a PIC4 game sprite by PICT ID (128-232, sparse).
    // Returns nullptr for unknown or missing IDs — caller should handle gracefully.
    SDL_Texture* load_sprite(int pict_id);
    SDL_Texture* get_sprite(int pict_id) const;

    // Query texture dimensions
    void getSize(int resourceID, int* w, int* h) const;

    // Blit sub-rectangle: 1:1 size (src dimensions match dst dimensions)
    // Auto-loads resource if not cached. No error log on success; warns once on failure.
    void blit_sub(int resID, const SDL_Rect& src, int dx, int dy);

    // Blit sub-rectangle: scaled (dst dimensions may differ from src)
    // Auto-loads resource if not cached. No error log on success; warns once on failure.
    void blit_sub(int resID, const SDL_Rect& src, const SDL_Rect& dst);
};

extern TextureManager g_textures;
