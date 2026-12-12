# Phase 10: Core Game Logic Implementation Plan

## Objective
Implement Phase 10 of the Operation Intercept reverse-engineering project, focusing on core game logic: entity data structures, individual sprite rendering, enemy movement/AI, collision detection, and player input handling.

## Key Files & Context
- `src/globals.h`: Needs `Entity` struct definitions and new A5 global mappings for entity data.
- `src/seg8.cpp`: Contains the game loop (`func_jt087`), rendering (`func_seg8_0x25E0`), enemy AI (`func_seg8_0x22A2`), and collision (`func_seg8_0x0A7C`).
- `src/sprite_defs.h`: Contains bounding boxes for individual sprites (`SPRITE_RECTS`), to be used by the rendering loops.
- `disassembly/annotated/CODE_8.asm`: Assembly reference for all `seg8` functions.

## Implementation Steps

### 1. Entity Data Structure Translation
- **Define `Entity` Struct:** Create a C++ struct representing the 250-byte entity record in `src/globals.h` (or a new `entities.h` file). Start with a raw byte array `uint8_t raw[250]` and map known fields (position, velocity, sprite ID, type) as they are discovered.
- **Map A5 Variables:** Add `kBlankEntityTemplate = -0x572` to `A5World` which serves as the source for initializing entities. Document `kSpriteDataPtr = -0x1586` as the handle/pointer to the entity buffer.
- **Translate `_BlockMoveData`:** In `func_jt087`, translate the `_BlockMoveData` loop (around 0x36EA). It loops 20 times, copying 250 bytes from the blank template (`-$572(a5)`) into the allocated entity array slots (`*kSpriteDataPtr + i * 0x100`).

### 2. Individual Sprite Rendering (`func_seg8_0x25E0`)
- **Remove Full Sheet Rendering:** Remove the temporary code in `func_seg8_0x25E0` that blits the entire sprite sheet to the screen.
- **Translate Rendering Loops:** Translate the 3 actual rendering loops from the assembly of `func_seg8_0x25E0`:
  - Player rendering loop (2 iterations).
  - Secondary rendering loop (9 iterations).
  - Entity rendering loop (20 iterations with type dispatch).
- **Use `sprite_defs.h`:** Use the `SPRITE_RECTS` array to get the `SDL_Rect` for the source image, and use the mapped `Entity` position fields for the destination `SDL_Rect`. Call `SDL_RenderCopy`.

### 3. Enemy Movement and AI
- **Translate `func_seg8_0x22A2`:** This is the main entity update function. It iterates over entities and dispatches to specific behavior functions based on entity type.
- **Translate Sub-functions:**
  - `func_seg8_0x0656`
  - `func_seg8_0x1ABA`
  - `func_seg8_0x180A`
  These functions contain the movement and AI logic for enemies and projectiles. Extract the state/position mutations and apply them to the C++ `Entity` structures.

### 4. Collision Detection
- **Translate `func_seg8_0x0A7C`:** This function handles region-based collision using Mac QuickDraw toolbox calls (`_PtInRgn`, `_RectInRgn`).
- **Adapt to SDL:** Replace the region-based checks with AABB (Axis-Aligned Bounding Box) intersection checks using `SDL_HasIntersection` or custom point-in-rect math, since we are working with SDL rects.

### 5. Player Input & Actions
- **Wire Input in Game Loop (`func_jt087`):** The input logic uses `func_jt085` to query `_GetKeys`. Translate the branches for keycodes 0x7B (Left), 0x7C (Right), 0x7D (Down), 0x7E (Up), and 0x31 (Space).
- **Apply Velocity/Position:** Update the player entity's position or velocity fields based on the pressed keys. Implement projectile spawning when the spacebar is pressed.

## Verification & Testing
1. Compile the native executable.
2. Launch the game and navigate through the menus to the main game view.
3. **Verify Rendering:** Individual sprites (player ship, enemies) should be drawn on the screen at correct coordinates, rather than the raw sprite sheet.
4. **Verify Input:** The player ship should respond to arrow keys.
5. **Verify AI & Collision:** Enemies should move according to their original logic, and collisions (player vs enemy, bullet vs enemy) should register.