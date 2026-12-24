// Keyboard_Class methods copied from M5Cardputer (MIT, M5Stack) except begin(): the key list comes from the browser (web_keyboard).
#include "Keyboard.h"
#include <cstring>

uint8_t Keyboard_Class::getKey(Point2D_t keyCoor)
{
    uint8_t ret = 0;

    if ((keyCoor.x < 0) || (keyCoor.y < 0)) {
        return 0;
    }
    if (_keys_state_buffer.ctrl || _keys_state_buffer.shift || _is_caps_locked) {
        ret = _key_value_map[keyCoor.y][keyCoor.x].value_second;
    } else {
        ret = _key_value_map[keyCoor.y][keyCoor.x].value_first;
    }
    return ret;
}

void Keyboard_Class::updateKeyList()
{
    if (_keyboard_reader) {
        _keyboard_reader->update();
    }
}

uint8_t Keyboard_Class::isPressed()
{
    return keyList().size();
}

bool Keyboard_Class::isChange()
{
    uint8_t current_size = keyList().size();
    if (_last_key_size != current_size) {
        _last_key_size = current_size;
        return true;
    } else {
        return false;
    }
}

bool Keyboard_Class::isKeyPressed(char c)
{
    const auto& keys = keyList();
    if (keys.size()) {
        for (const auto& i : keys) {
            if (getKey(i) == c) return true;
        }
    }
    return false;
}

#include <cstring>

void Keyboard_Class::updateKeysState()
{
    // printf("-------------------\n");

    _keys_state_buffer.reset();
    _key_pos_print_keys.clear();
    _key_pos_hid_keys.clear();
    _key_pos_modifier_keys.clear();

    const auto& keys       = keyList();
    const size_t key_count = keys.size();

    // Pre-allocate containers to avoid re-allocation
    if (key_count > 0) {
        _key_pos_print_keys.reserve(key_count);
        _key_pos_hid_keys.reserve(key_count);
        _key_pos_modifier_keys.reserve(8);
        _keys_state_buffer.modifier_keys.reserve(8);
        _keys_state_buffer.hid_keys.reserve(key_count);
        _keys_state_buffer.word.reserve(key_count);
    }

    // =================================================================
    // PASS 1: Identify all active modifier keys first.
    // This ensures their state is known before processing other keys.
    // =================================================================
    for (const auto& key_pos : keys) {
        const uint8_t key_code = getKeyValue(key_pos).value_first;
        switch (key_code) {
            case KEY_FN:
                _keys_state_buffer.fn = true;
                break;
            case KEY_OPT:
                _keys_state_buffer.opt = true;
                break;
            case KEY_LEFT_CTRL:
                _keys_state_buffer.ctrl = true;
                _keys_state_buffer.modifiers |= (1 << (key_code - 0x80));
                _key_pos_modifier_keys.push_back(key_pos);
                _keys_state_buffer.modifier_keys.push_back(key_code);
                break;
            case KEY_LEFT_SHIFT:
                _keys_state_buffer.shift = true;
                _keys_state_buffer.modifiers |= (1 << (key_code - 0x80));
                _key_pos_modifier_keys.push_back(key_pos);
                _keys_state_buffer.modifier_keys.push_back(key_code);
                break;
            case KEY_LEFT_ALT:
                _keys_state_buffer.alt = true;
                _keys_state_buffer.modifiers |= (1 << (key_code - 0x80));
                _key_pos_modifier_keys.push_back(key_pos);
                _keys_state_buffer.modifier_keys.push_back(key_code);
                break;
                // Note: We only handle modifiers in this pass.
        }
    }

    // =================================================================
    // PASS 2: Process all non-modifier keys.
    // Now the modifier state is correct, regardless of key order.
    // =================================================================
    for (const auto& key_pos : keys) {
        const KeyValue_t key_value = getKeyValue(key_pos);
        const uint8_t key_code     = key_value.value_first;

        // printf("%d\n", key_code);

        // Skip modifier keys as they were handled in the first pass
        switch (key_code) {
            case KEY_FN:
            case KEY_OPT:
            case KEY_LEFT_CTRL:
            case KEY_LEFT_SHIFT:
            case KEY_LEFT_ALT:
                continue;  // Already processed
        }

        // Handle other special keys
        switch (key_code) {
            case KEY_TAB:
                _keys_state_buffer.tab = true;
                _key_pos_hid_keys.push_back(key_pos);
                _keys_state_buffer.hid_keys.push_back(key_code);
                continue;  // Skip further processing for this key
            case KEY_BACKSPACE:
                _keys_state_buffer.del = true;
                _key_pos_hid_keys.push_back(key_pos);
                _keys_state_buffer.hid_keys.push_back(key_code);
                continue;  // Skip further processing for this key
            case KEY_ENTER:
                _keys_state_buffer.enter = true;
                _key_pos_hid_keys.push_back(key_pos);
                _keys_state_buffer.hid_keys.push_back(key_code);
                continue;  // Skip further processing for this key
        }

        // Handle printable keys (including space)
        if (key_code == ' ') {
            _keys_state_buffer.space = true;
        }

        _key_pos_hid_keys.push_back(key_pos);
        _key_pos_print_keys.push_back(key_pos);

        // Add HID key to the list
        const uint8_t hid_key = _kb_asciimap[key_code];
        if (hid_key) {
            _keys_state_buffer.hid_keys.push_back(hid_key);
        }

        // Add character to the word buffer, now with the correct modifier state
        // printf("%d %d %d\n", _keys_state_buffer.ctrl, _keys_state_buffer.shift, _is_caps_locked);
        if (_keys_state_buffer.ctrl || _keys_state_buffer.shift || _is_caps_locked) {
            // printf("push_back %c\n", key_value.value_second);
            _keys_state_buffer.word.push_back(key_value.value_second);
        } else {
            // printf("push_back %c\n", key_value.value_first);
            _keys_state_buffer.word.push_back(key_value.value_first);
        }
    }
}

// ---- web: the keyboard matrix comes from the page (physical keys, on-screen keys) ----
extern "C" int cp_keys_read(int* out, int max);   // defined in web_platform.cpp: pairs x,y of the pressed matrix positions

namespace {
struct WebKeyboardReader : KeyboardReader {
    void update() override
    {
        int buf[32];
        int n = cp_keys_read(buf, 16);
        _key_list.clear();
        for (int i = 0; i < n; i++) _key_list.push_back(Point2D_t{buf[2 * i], buf[2 * i + 1]});
    }
};
}  // namespace

void Keyboard_Class::begin()
{
    _keyboard_reader = std::make_unique<WebKeyboardReader>();
    _keyboard_reader->begin();
}

void Keyboard_Class::begin(std::unique_ptr<KeyboardReader> reader)
{
    _keyboard_reader = std::move(reader);
    _keyboard_reader->begin();
}
