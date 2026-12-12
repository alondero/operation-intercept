static int16_t seg5_menu_read16(const uint8_t* p) {
    return (int16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}
static int32_t seg5_menu_read32(const uint8_t* p) {
    return (int32_t)(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                     ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}
static void seg5_menu_write16(uint8_t* p, int16_t value) {
    p[0] = (uint8_t)((uint16_t)value >> 8);
    p[1] = (uint8_t)value;
}
static void seg5_menu_write32(uint8_t* p, int32_t value) {
    p[0] = (uint8_t)((uint32_t)value >> 24);
    p[1] = (uint8_t)((uint32_t)value >> 16);
    p[2] = (uint8_t)((uint32_t)value >> 8);
    p[3] = (uint8_t)value;
}

struct Seg5MenuFrame {
    std::array<uint8_t, 0x2a0> storage{};
    uint8_t* base() { return storage.data() + 0x274; }
    uint8_t* at(int32_t offset) { return base() + offset; }
    int16_t word(int32_t offset) const {
        const uint8_t* p = storage.data() + 0x274 + offset;
        return (int16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
    }
    uint8_t byte(int32_t offset) const { return storage[0x274 + offset]; }
    void set_word(int32_t offset, int16_t value) {
        uint8_t* p = storage.data() + 0x274 + offset;
        p[0] = (uint8_t)((uint16_t)value >> 8);
        p[1] = (uint8_t)value;
    }
    void set_byte(int32_t offset, uint8_t value) { storage[0x274 + offset] = value; }
};

// ASM-SRC: CODE_5.asm:0x468A-0x5266 -- menu/ship-selection state machine.
// Host keyboard, mouse, cursor, rectangle, text, picture, and pixel services remain
// narrow seams; the original frame layout, copied-key transformation, validation
// matrix, hit testing, state transitions, redraw ordering, final writeback, and
// JT066 epilogue composition are translated here.
void func_jt062() {
    Seg5MenuFrame frame;
    const HudRuntime* draw = g_hud_runtime;

    std::memcpy(frame.at(-0xaa), g_a5.a5_ptr(-0x568), 12);
    std::memcpy(frame.at(-0x122), g_a5.a5_ptr(-0x55c), 120);

    if ((int16_t)g_a5.read16(-0x2d80) <= 0 &&
        (int16_t)g_a5.read16(-0x2d0a) <= 0) {
        return;
    }

    uint8_t* record = g_a5.a5_ptr(-0x2d84);
    for(int16_t entry = 1; entry <= 2; entry++) {
        const uint8_t* availability_word = record + 0x74;
        for(int16_t field = 1; field <= 5; field++) {
            uint8_t* state = frame.at(-0x26 + 6 * field + 2 * entry);
            seg5_menu_write16(state, 1);
            const uint8_t* copied_key = frame.at(-0x12e + 2 * field);
            if(seg5_menu_read16(copied_key) == 6 &&
               seg5_menu_read16(availability_word) == 2) {
                seg5_menu_write16(state, -1);
            }
        }
        record += 0x76;
    }

    int16_t key_source_selector = 0;
    for(int16_t field = 1; field <= 5; field++) {
        const uint8_t* source = frame.at(-0x122) + 2 * field;
        uint8_t* destination = frame.at(-0x12e + 2 * field);
        int16_t copied = seg5_menu_read16(source);
        seg5_menu_write16(destination, copied);
        key_source_selector = copied;
        if(copied != 4 && copied != 2 && copied < 0x63) {
            copied = (int16_t)(copied + 0x63);
            seg5_menu_write16(destination, copied);
        }
        if(seg5_menu_read16(destination) >= 0x63) {
            seg5_menu_write16(destination,
                (int16_t)(seg5_menu_read16(destination) - 0x63));
            seg5_menu_write16(frame.at(-0x26 + 6 * field + 2), 0);
            seg5_menu_write16(frame.at(-0x26 + 6 * field + 4), 0);
        }
    }

    for(int row = 0; row <= 9; row++) {
        for(int word = 1; word <= 3; word++)
            seg5_menu_write16(frame.at(-0x76 + 8 * row + 2 * word), -1);
    }

    frame.set_word(-0x6c, 0);
    frame.set_word(-0x6a, 7);
    frame.set_word(-0x68, 8);
    frame.set_word(-0x74, 1);
    frame.set_word(-0x72, 8);
    frame.set_word(-0x3c, 1);
    seg5_menu_write32(frame.at(-0x96), 3);
    seg5_menu_write32(frame.at(-0x8e), 2);
    seg5_menu_write32(frame.at(-0x9e), 4);
    seg5_menu_write32(frame.at(-0x9a), 5);
    seg5_menu_write32(frame.at(-0x92), 9);
    seg5_menu_write32(frame.at(-0x8a), 4);
    seg5_menu_write32(frame.at(-0x86), 5);
    seg5_menu_write32(frame.at(-0x82), 3);
    seg5_menu_write32(frame.at(-0x7e), 5);

    const int16_t record_count = (int16_t)g_a5.read16(-0x2c98);
    int16_t positive_count = 0;
    const uint8_t* scan_record = g_a5.a5_ptr(-0x2d84);
    for(int16_t index = 1; index <= record_count; index++) {
        if(seg5_menu_read16(scan_record + 4) > 0) positive_count++;
        scan_record += 0x76;
    }

    const int16_t first_index = g_a5.read16(-0x2d28) == 0 ? 1 : 2;
    const int16_t second_index = g_a5.read16(-0x2d28) == 1 ? 1 : 2;
    frame.set_word(-0x272, first_index);
    frame.set_word(-0x25c, second_index);
    auto availability = [&](int16_t index)->uint8_t {
        if(index > record_count) return 0;
        const int32_t offset = -0x2df6 + 0x76 * (int32_t)index;
        return seg5_menu_read16(g_a5.a5_ptr(offset)) > 0 ? 1 : 0;
    };
    frame.set_byte(-0x25d, availability(second_index));
    frame.set_byte(-0x25e, availability(first_index));

    Rect screen_rect{(int16_t)g_a5.read16(-0x2e0a), (int16_t)g_a5.read16(-0x2e08),
        (int16_t)g_a5.read16(-0x2e06), (int16_t)g_a5.read16(-0x2e04)};
    if(draw) {
        draw->fore_color(0x21);
        draw->paint_rect(&screen_rect);
    }

    const int16_t panel_height = record_count == 2 ? 0x142 : 0x92;
    const int16_t vertical_center = (int16_t)(
        ((int32_t)(int16_t)(g_a5.read16(-0x2e06) - g_a5.read16(-0x2e0a) - panel_height)) / 2 +
        (int16_t)g_a5.read16(-0x2e0a));
    frame.set_word(-0x260, vertical_center);
    const int16_t panel_x = (int16_t)(
        ((int32_t)(int16_t)(g_a5.read16(-0x2e04) - g_a5.read16(-0x2e08) - 0x1b8)) / 2 +
        (int16_t)g_a5.read16(-0x2e08));
    const uint32_t graphics_port = g_a5.read32(-0x2c94);
    const int16_t picture_id = (int16_t)(g_a5.read16(-0x155c) + 0x87);
    func_jt048((uint16_t)picture_id, graphics_port, panel_x, vertical_center);

    if(positive_count == 2) {
        const int16_t second_y = (int16_t)(vertical_center + 0xb0);
        frame.set_word(-0x266, second_y);
        func_jt048((uint16_t)picture_id, graphics_port, panel_x, second_y);
        frame.set_word(-0x268, second_index == 1 ? vertical_center : second_y);
        frame.set_word(-0x26a, first_index == 1 ? vertical_center : second_y);
    } else {
        if(frame.byte(-0x25d) != 0) frame.set_word(-0x268, vertical_center);
        else frame.set_word(-0x26a, vertical_center);
    }

    std::memmove(frame.at(-0x23a), g_a5.a5_ptr(-0x204), 250);
    if(draw) {
        draw->text_size(12);
        draw->text_face(0);
        draw->text_font(2);
        const int16_t width = draw->string_width((const uint8_t*)frame.at(-0x23a));
        const int16_t title_x = (int16_t)(
            ((int32_t)(int16_t)(g_a5.read16(-0x2e04) - g_a5.read16(-0x2e08) - width)) / 2 +
            (int16_t)g_a5.read16(-0x2e08));
        draw->move_to(title_x, (int16_t)(vertical_center + 0xa6));
        draw->fore_color(0x1e);
        draw->back_color(0x21);
        draw->draw_string((const uint8_t*)frame.at(-0x23a));
        draw->text_size(10);
        draw->text_face(1);
        draw->text_font(3);
    }

    int16_t entry_or_y = (int16_t)(g_a5.read16(-0x2d80) != 0 ? 1 : 2);
    frame.set_word(-0x266, entry_or_y);
    func_seg5_0x54FE(vertical_center, panel_x, entry_or_y);
    for(int16_t field = 1; field <= 5; field++) {
        const int16_t key = frame.word(-0x12c + 2 * (field - 1));
        const int32_t number = seg5_menu_read32(frame.at(-0x9e + 4 * (int32_t)key));
        func_seg5_0x5266(entry_or_y, panel_x, vertical_center,
                         field, key, number);
        const int16_t state = frame.word(-0x20 + 6 * (field - 1) + 2);
        func_seg5_0x5426(panel_x, vertical_center, field, state);
    }

    if(positive_count == 2) {
        const int16_t second_y = (int16_t)(vertical_center + 0xb0);
        frame.set_word(-0x266, second_y);
        func_seg5_0x54FE(second_y, panel_x, 2);
        for(int16_t field = 1; field <= 5; field++) {
            const int16_t key = frame.word(-0x12c + 2 * (field - 1));
            const int32_t number = seg5_menu_read32(frame.at(-0x9e + 4 * (int32_t)key));
            func_seg5_0x5266(2, panel_x, second_y, field, key, number);
            const int16_t state = frame.word(-0x20 + 6 * (field - 1) + 2);
            func_seg5_0x5426(panel_x, second_y, field, state);
        }
    }

    if((int16_t)g_a5.read16(-0x2d80) > 0)
        func_seg5_0x4620(panel_x, vertical_center, 1);
    else if((int16_t)g_a5.read16(-0x2d0a) > 0)
        func_seg5_0x4620(panel_x, vertical_center, 2);
    if(positive_count == 2)
        func_seg5_0x4620(panel_x, (int16_t)(vertical_center + 0xb0), 2);

    const int16_t first = frame.word(-0x272);
    const int16_t second = frame.word(-0x25c);
    if(second <= record_count && frame.byte(-0x25d) != 0 && draw)
        draw->show_cursor();
    frame.set_word(-0x260, (int16_t)(panel_x + 0x1a));
    frame.set_word(-0x266, (int16_t)(frame.word(-0x268) + 0x39));
    frame.set_word(-0x26c, (int16_t)(panel_x + 0x60));
    frame.set_word(-0x26e, (int16_t)(frame.word(-0x268) + 0x6e));

    uint8_t* const first_record = g_a5.a5_ptr(-0x2d98 + 0x76 * (int32_t)first);
    uint8_t* const second_record = g_a5.a5_ptr(-0x2d98 + 0x76 * (int32_t)second);
    const int16_t first_panel_y = frame.word(-0x26a);
    const int16_t second_panel_y = frame.word(-0x268);
    auto matrix_state = [&](int16_t field, int16_t entry)->uint8_t* {
        return frame.at(-0x26 + 6 * (int32_t)field + 2 * (int32_t)entry);
    };
    auto field_action = [&](int16_t field)->int16_t {
        return frame.word(-0x12e + 2 * (int32_t)field);
    };
    auto action_cost = [&](int16_t action)->int16_t {
        return frame.word(-0x9c + 4 * (int32_t)action);
    };
    auto action_limit = [&](int16_t action)->int32_t {
        return seg5_menu_read32(frame.at(-0x9e + 4 * (int32_t)action));
    };
    auto companion_action = [&](int16_t action, int16_t slot)->int16_t {
        return frame.word(-0x76 + 8 * (int32_t)action + 2 * (int32_t)slot);
    };
    int16_t interaction_d6 = 0;
    auto redraw_matching = [&](int16_t action, int16_t entry, int16_t y_base,
                               int16_t value) {
        for(int16_t slot = 1; slot <= 3; slot++) {
            const int16_t companion = companion_action(action, slot);
            for(int16_t scan_field = 1; scan_field <= 5; scan_field++) {
                if(field_action(scan_field) != companion) continue;
                uint8_t* const state = matrix_state(scan_field, entry);
                seg5_menu_write16(state, value);
                func_seg5_0x5426(panel_x, y_base, scan_field, value);
            }
        }
        interaction_d6 = 6;
    };
    auto pressed_field_edit = [&](int16_t field, int16_t entry, int16_t y_base,
                                  uint8_t* control_record, bool mouse_input) {
        uint8_t* const state_ptr = matrix_state(field, entry);
        const int16_t prior_state = seg5_menu_read16(state_ptr);
        if(prior_state == 0 || prior_state == -1) return;
        frame.set_word(-0x270, prior_state);
        const int16_t action = field_action(field);
        bool redraw_current = true;

        if(prior_state == 2) {
            seg5_menu_write16(state_ptr, 1);
            seg5_menu_write16(control_record,
                (int16_t)(seg5_menu_read16(control_record) + action_cost(action)));
            redraw_matching(action, entry, y_base, 1);
            if(!mouse_input) {
                func_seg5_0x5426(panel_x, y_base, field,
                                 seg5_menu_read16(state_ptr));
            }
        } else {
            frame.set_byte(-0x273, 1);
            for(int16_t slot = 1; slot <= 3; slot++) {
                const int16_t companion = companion_action(action, slot);
                for(int16_t scan_field = 1; scan_field <= 5; scan_field++) {
                    if(field_action(scan_field) == companion &&
                       seg5_menu_read16(matrix_state(scan_field, entry)) == 2) {
                        frame.set_byte(-0x273, 0);
                    }
                }
            }
            interaction_d6 = 6;
            const int32_t current_value = (int16_t)seg5_menu_read16(control_record);
            if(current_value < action_limit(action)) frame.set_byte(-0x273, 0);
            const bool valid = frame.byte(-0x273) != 0;

            if(prior_state == 1 && valid) {
                seg5_menu_write16(state_ptr, 2);
                seg5_menu_write16(control_record,
                    (int16_t)(seg5_menu_read16(control_record) - action_cost(action)));
                redraw_matching(action, entry, y_base, -1);
            }
            redraw_current = valid;
            if(valid && !mouse_input) {
                func_seg5_0x5426(panel_x, y_base, field,
                                 seg5_menu_read16(state_ptr));
            }
        }
        (void)redraw_current;
        func_seg5_0x4620(panel_x, y_base, entry);
        if(mouse_input && frame.byte(-0x273) != 0) {
            func_seg5_0x5426(panel_x, y_base, field,
                             seg5_menu_read16(state_ptr));
        }
    };

    for(;;) {
        func_jt078();
        if(first <= record_count && frame.byte(-0x25e) != 0) {
            for(int16_t field = 1; field <= 5; field++) {
                const int16_t key = frame.word(-0xa8 + 2 * (field - 1));
                if(func_jt085((uint16_t)key)) {
                    pressed_field_edit(field, first, first_panel_y, first_record, false);
                    while(func_jt085((uint16_t)key)) {
                    }
                }
            }
        }

        if(Mac_GameplayButton() && second <= record_count && frame.byte(-0x25d) != 0) {
            const Point mouse = Mac_GameplayGetMouse();
            for(int16_t field = 1; field <= 5; field++) {
                const int16_t column_offset = (int16_t)((int16_t)(field - 1) * 0x50);
                Rect hit{};
                const int16_t left = (int16_t)(frame.word(-0x260) + column_offset);
                const int16_t top = frame.word(-0x266);
                const int16_t right = (int16_t)(frame.word(-0x26c) + column_offset);
                const int16_t bottom = frame.word(-0x26e);
                if(draw) draw->set_rect(&hit, left, top, right, bottom);
                else {
                    hit.left = left; hit.top = top; hit.right = right; hit.bottom = bottom;
                }
                const bool inside = draw ? draw->pt_in_rect(mouse, &hit) :
                    (mouse.h >= hit.left && mouse.h < hit.right &&
                     mouse.v >= hit.top && mouse.v < hit.bottom);
                if(!inside) continue;
                pressed_field_edit(field, second, second_panel_y, second_record, true);
                while(Mac_GameplayButton()) {
                }
            }
        }
        if(func_jt085(0x24)) break;
    }

    if(second <= record_count && frame.byte(-0x25d) != 0 && draw)
        draw->hide_cursor();

    uint8_t* write_record = g_a5.a5_ptr(-0x2d84);
    for(int16_t entry = 1; entry <= record_count; entry++) {
        uint8_t* const p252 = write_record + 0x12;
        uint8_t* const p23e = write_record + 0x0a;
        uint8_t* const p242 = write_record + 0x6c;
        uint8_t* const p246 = write_record + 0x54;
        uint8_t* const p25a = write_record + 0x56;
        uint8_t* const p264 = write_record + 0x4e;
        uint8_t* const p256 = write_record + 0x68;
        uint8_t* const p24a = write_record + 0x6a;
        for(int16_t field = 1; field <= 5; field++) {
            uint8_t* const state = frame.at(-0x26 + 6 * field + 2 * entry);
            if(seg5_menu_read16(state) != 2) continue;
            const int16_t action = frame.word(-0x12e + 2 * field);
            frame.set_word(-0x272, action);
            if(action == 2) {
                seg5_menu_write32(p252, (int32_t)((uint32_t)seg5_menu_read32(p252) + 4u));
            } else if(action == 3) {
                seg5_menu_write16(write_record + 4,
                    (int16_t)(seg5_menu_read16(write_record + 4) + 1));
            } else if(action == 4) {
                seg5_menu_write32(p23e, 0x64);
            } else if(action == 7) {
                p242[0] = 1;
                seg5_menu_write16(p246, -1);
            } else if(action == 0) {
                seg5_menu_write16(p25a, 2);
                seg5_menu_write16(p264, 2);
            } else if(action == 1) {
                seg5_menu_write16(p25a, 3);
                seg5_menu_write16(p264, 3);
            } else if(action == 5) {
                seg5_menu_write16(p256, (int16_t)(seg5_menu_read16(p256) + 1));
            } else if(action == 6) {
                seg5_menu_write16(p24a, (int16_t)(seg5_menu_read16(p24a) + 1));
            }
        }
        write_record += 0x76;
    }

    for(int16_t index = 1; index <= record_count; index++)
        func_jt066(index, interaction_d6);

    if(draw) {
        draw->fore_color(0x21);
        draw->paint_rect(&screen_rect);
        draw->back_color(0x1e);
    }
}
