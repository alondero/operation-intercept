#pragma once
// =============================================================================
// resources.h — Mac resource ID → asset file path mapping
//
// Replaces Mac Resource Manager (_GetResource) calls with direct file loads.
// All assets were pre-converted during Phase 1 extraction:
//   - PICT/PIC4/PIC1 → assets/images/ID.name.png
//   - snd            → assets/audio/ID.name.wav
//
// Usage:
//   std::string path = resource_path(ResourceType::PICT, 130);
//   // → "assets/images/130.4-bitpictures.png"
// =============================================================================
#include <string>
#include <unordered_map>
#include <cstdint>
#include <stdexcept>

enum class ResourceType { PICT, PIC4, PIC1, SND, STR, DATA, SPRITE, UNKNOWN };

// ── Image resources ───────────────────────────────────────────────────────────
// PIC4 = 4-bit color sprites (gameplay sprites, enemies, powerups)
// PIC1 = 1-bit monochrome sprites (same set, B&W)
// PICT = full PICT screens (title, overview, UI backgrounds)
inline const std::unordered_map<int, std::string>& pic4_paths() {
    static const std::unordered_map<int, std::string> m = {
        {128, "assets/images/128.4-bitpictures.png"},
        {129, "assets/images/129.4-bitlogo.png"},
        {130, "assets/images/130.4-bittitle.png"},
        {131, "assets/images/131.4-bitoverview.png"},
        {132, "assets/images/132.4-bitkeyboard.png"},
        {133, "assets/images/133.4-bitmouse.png"},
        {134, "assets/images/134.4-bitsettings.png"},
        {135, "assets/images/135.4-bitupgrade.png"},
        {136, "assets/images/136.4-bitslider.png"},
        {137, "assets/images/137.4-bitLRsliderbox.png"},
        {138, "assets/images/138.4-bitUDsliderbox.png"},
        {139, "assets/images/139.4-bitshipselection.png"},
        {140, "assets/images/140.4-bitstatschoices.png"},
        {141, "assets/images/141.4-bitKeyboardII.png"},
        {142, "assets/images/142.4-bitExtendedKeyboard.png"},
        {143, "assets/images/143.4-bitSelectedkeys.png"},
        {144, "assets/images/144.4-bitPowerBookKeyboard.png"},
        {145, "assets/images/145.4-bitSoftStream.png"},
    };
    return m;
}

inline const std::unordered_map<int, std::string>& pic1_paths() {
    static const std::unordered_map<int, std::string> m = {
        {1128, "assets/images/1128.1-bitpictures.png"},
        {1129, "assets/images/1129.1-bitlogo.png"},
        {1130, "assets/images/1130.1-bittitle.png"},
        {1131, "assets/images/1131.1-bitoverview.png"},
        {1132, "assets/images/1132.1-bitkeyboard.png"},
        {1133, "assets/images/1133.1-bitmouse.png"},
        {1134, "assets/images/1134.1-bitsettings.png"},
        {1135, "assets/images/1135.1-bitupgrade.png"},
        {1136, "assets/images/1136.1-bitslider.png"},
        {1137, "assets/images/1137.1-bitLRsliderbox.png"},
        {1138, "assets/images/1138.1-bitUDsliderbox.png"},
        {1139, "assets/images/1139.1-bitshipselection.png"},
        {1140, "assets/images/1140.1-bitstatschoices.png"},
        {1141, "assets/images/1141.1-bitKeyboardII.png"},
        {1142, "assets/images/1142.1-bitExtendedKeyboard.png"},
        {1143, "assets/images/1143.1-bitselectedkeys.png"},
        {1144, "assets/images/1144.1-bitPowerBookkeyboard.png"},
        {1145, "assets/images/1145.1-bitSoftStream.png"},
    };
    return m;
}

// ── Game sprite resources (PIC4 format, decoded to PNG) ──────────────────────
// PICT IDs 128–232 (sparse). Formula: PICT_ID = sprite_table_index + 127.
// Files live in assets/images/sprites/PIC4_NNN_<name>.png.
inline const std::unordered_map<int, std::string>& sprite_paths() {
    static const std::unordered_map<int, std::string> m = {
        {128, "assets/images/sprites/PIC4_128_Player_1_ship.png"},
        {129, "assets/images/sprites/PIC4_129_Player_2_ship.png"},
        {130, "assets/images/sprites/PIC4_130_Enemy_1.png"},
        {131, "assets/images/sprites/PIC4_131_Player_shot.png"},
        {132, "assets/images/sprites/PIC4_132_Multidirectional_shot.png"},
        {133, "assets/images/sprites/PIC4_133_Enemy_explosion_frame__1.png"},
        {134, "assets/images/sprites/PIC4_134_Enemy_explosion_frame__2.png"},
        {135, "assets/images/sprites/PIC4_135_Enemy_explosion_frame__3.png"},
        {136, "assets/images/sprites/PIC4_136_Enemy_explosion_frame__4.png"},
        {137, "assets/images/sprites/PIC4_137_Enemy_explosion_frame__5.png"},
        {138, "assets/images/sprites/PIC4_138_Double_shot_item.png"},
        {139, "assets/images/sprites/PIC4_139_Triple_shot_item.png"},
        {140, "assets/images/sprites/PIC4_140_Enemy_2.png"},
        {141, "assets/images/sprites/PIC4_141_Fuel_item.png"},
        {142, "assets/images/sprites/PIC4_142_Enemy_3.png"},
        {143, "assets/images/sprites/PIC4_143_Enemy_shot.png"},
        {144, "assets/images/sprites/PIC4_144_Enemy_4.png"},
        {145, "assets/images/sprites/PIC4_145_Enemy_5.png"},
        {146, "assets/images/sprites/PIC4_146_Enemy_6.png"},
        {147, "assets/images/sprites/PIC4_147_Enemy_7.png"},
        {148, "assets/images/sprites/PIC4_148_Enemy_8.png"},
        {149, "assets/images/sprites/PIC4_149_Enemy_9.png"},
        {150, "assets/images/sprites/PIC4_150_Player_explosion_frame__1.png"},
        {151, "assets/images/sprites/PIC4_151_Player_explosion_frame__2.png"},
        {152, "assets/images/sprites/PIC4_152_Player_explosion_frame__3.png"},
        {153, "assets/images/sprites/PIC4_153_Player_explosion_frame__4.png"},
        {154, "assets/images/sprites/PIC4_154_Player_explosion_frame__5.png"},
        {155, "assets/images/sprites/PIC4_155_Player_explosion_frame__6.png"},
        {156, "assets/images/sprites/PIC4_156_Player_explosion_frame__7.png"},
        {157, "assets/images/sprites/PIC4_157_Enemy_10.png"},
        {158, "assets/images/sprites/PIC4_158_Bonus_1.png"},
        {159, "assets/images/sprites/PIC4_159_Bonus_2.png"},
        {160, "assets/images/sprites/PIC4_160_Enemy_11.png"},
        {161, "assets/images/sprites/PIC4_161_Enemy_12.png"},
        {162, "assets/images/sprites/PIC4_162_Enemy_13.png"},
        {163, "assets/images/sprites/PIC4_163_Enemy_14.png"},
        {164, "assets/images/sprites/PIC4_164_Enemy_15.png"},
        {165, "assets/images/sprites/PIC4_165_Enemy_16.png"},
        {166, "assets/images/sprites/PIC4_166_Enemy_17.png"},
        {167, "assets/images/sprites/PIC4_167_Enemy_18.png"},
        {168, "assets/images/sprites/PIC4_168_Enemy_19.png"},
        {169, "assets/images/sprites/PIC4_169_Enemy_20.png"},
        {170, "assets/images/sprites/PIC4_170_Player_1_w__wing_armor.png"},
        {171, "assets/images/sprites/PIC4_171_Player_1_w__body_armor.png"},
        {172, "assets/images/sprites/PIC4_172_Player_1_w__wing_body_armor.png"},
        {173, "assets/images/sprites/PIC4_173_Player_2_w__wing_armor.png"},
        {174, "assets/images/sprites/PIC4_174_Player_2_w__body_armor.png"},
        {175, "assets/images/sprites/PIC4_175_Player_2_w__wing_body_armor.png"},
        {176, "assets/images/sprites/PIC4_176_Spawn_shot_item.png"},
        {177, "assets/images/sprites/PIC4_177_Enemy_20_after_1_hit.png"},
        {178, "assets/images/sprites/PIC4_178_Enemy_19_after_1_hit.png"},
        {179, "assets/images/sprites/PIC4_179_Player_1_invulnerable.png"},
        {180, "assets/images/sprites/PIC4_180_Player_2_invulnerable.png"},
        {181, "assets/images/sprites/PIC4_181_Back_shot_item.png"},
        {198, "assets/images/sprites/PIC4_198_Enemy_21_frame_1.png"},
        {199, "assets/images/sprites/PIC4_199_Enemy_21_frame_2.png"},
        {200, "assets/images/sprites/PIC4_200_Enemy_21_frame_3.png"},
        {201, "assets/images/sprites/PIC4_201_Enemy_21_frame_4.png"},
        {202, "assets/images/sprites/PIC4_202_Enemy_22.png"},
        {203, "assets/images/sprites/PIC4_203_Enemy_23.png"},
        {204, "assets/images/sprites/PIC4_204_Enemy_23_damaged_1.png"},
        {205, "assets/images/sprites/PIC4_205_Enemy_23_damaged_2.png"},
        {206, "assets/images/sprites/PIC4_206_Enemy_24_frame_1.png"},
        {207, "assets/images/sprites/PIC4_207_Enemy_24_frame_2.png"},
        {208, "assets/images/sprites/PIC4_208_Enemy_24_frame_3.png"},
        {209, "assets/images/sprites/PIC4_209_Enemy_24_frame_4.png"},
        {210, "assets/images/sprites/PIC4_210_Enemy_24_frame_5.png"},
        {211, "assets/images/sprites/PIC4_211_Enemy_24_frame_6.png"},
        {212, "assets/images/sprites/PIC4_212_Enemy_25.png"},
        {213, "assets/images/sprites/PIC4_213_Enemy_26.png"},
        {214, "assets/images/sprites/PIC4_214_Enemy_26_damaged.png"},
        {215, "assets/images/sprites/PIC4_215_Enemy_27.png"},
        {216, "assets/images/sprites/PIC4_216_Enemy_28_shield_off.png"},
        {217, "assets/images/sprites/PIC4_217_Enemy_28_shield_on.png"},
        {218, "assets/images/sprites/PIC4_218_Enemy_29.png"},
        {221, "assets/images/sprites/PIC4_221_Player_1_ship_2_armor_on.png"},
        {222, "assets/images/sprites/PIC4_222_Player_2_ship_2_armor_on.png"},
        {231, "assets/images/sprites/PIC4_231_Player_1_ship_3.png"},
        {232, "assets/images/sprites/PIC4_232_Player_2_ship_3.png"},
    };
    return m;
}

// ── Audio resources ───────────────────────────────────────────────────────────
inline const std::unordered_map<int, std::string>& snd_paths() {
    static const std::unordered_map<int, std::string> m = {
        {4096, "assets/audio/4096.enemykill.wav"},
        {4097, "assets/audio/4097.newlevel.wav"},
        {4098, "assets/audio/4098.lowfuel.wav"},
        {4099, "assets/audio/4099.pickup.wav"},
        {4100, "assets/audio/4100.playerkill.wav"},
        {4101, "assets/audio/4101.part1.wav"},
        {4102, "assets/audio/4102.part2.wav"},
        {4103, "assets/audio/4103.part3.wav"},
        {4104, "assets/audio/4104.transition.wav"},
        {4105, "assets/audio/4105.Shieldhit.wav"},
    };
    return m;
}

// ── Lookup helper ─────────────────────────────────────────────────────────────
inline std::string resource_path(ResourceType type, int resID) {
    switch (type) {
        case ResourceType::PIC4: {
            auto& m = pic4_paths();
            auto it = m.find(resID);
            if (it != m.end()) return it->second;
            break;
        }
        case ResourceType::PIC1: {
            auto& m = pic1_paths();
            auto it = m.find(resID);
            if (it != m.end()) return it->second;
            break;
        }
        case ResourceType::SND: {
            auto& m = snd_paths();
            auto it = m.find(resID);
            if (it != m.end()) return it->second;
            break;
        }
        case ResourceType::SPRITE: {
            auto& m = sprite_paths();
            auto it = m.find(resID);
            if (it != m.end()) return it->second;
            break;
        }
        default: break;
    }
    return "";  // Not found — caller should handle gracefully
}
