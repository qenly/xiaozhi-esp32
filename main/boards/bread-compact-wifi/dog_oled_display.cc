#include "dog_oled_display.h"

#include <esp_log.h>

#include <cstring>

#define TAG "DogOledDisplay"

// 狗狗小智：把 128x32 单色 OLED 的默认机器人图标替换为可随情绪变化的狗脸。

namespace {

// ---------------------------------------------------------------------------
// 狗脸几何（坐标系是 32x32 像素的表情区，左上角为 0,0）
// lv_line 会直接持有传入的点数组指针，所以这些数组必须是静态、长期有效的。
// ---------------------------------------------------------------------------

// 两只立耳（三角形，首尾点重合以闭合）
static const lv_point_precise_t kEarLeft[]  = {{5, 11}, {7, 2}, {13, 9}, {5, 11}};
static const lv_point_precise_t kEarRight[] = {{27, 11}, {25, 2}, {19, 9}, {27, 11}};

// 嘴（不同情绪用不同曲线）
static const lv_point_precise_t kMouthSmile[]   = {{9, 26}, {12, 28}, {16, 29}, {20, 28}, {23, 26}};
static const lv_point_precise_t kMouthBigSmile[] = {{8, 24}, {11, 28}, {16, 30}, {21, 28}, {24, 24}};
static const lv_point_precise_t kMouthFlat[]    = {{11, 27}, {16, 27}, {21, 27}};
static const lv_point_precise_t kMouthFrown[]   = {{9, 29}, {12, 26}, {16, 25}, {20, 26}, {23, 29}};

// 眉毛
static const lv_point_precise_t kBrowNormalL[] = {{8, 13}, {14, 12}};
static const lv_point_precise_t kBrowNormalR[] = {{24, 13}, {18, 12}};
static const lv_point_precise_t kBrowAngryL[]  = {{8, 11}, {14, 15}};
static const lv_point_precise_t kBrowAngryR[]  = {{24, 11}, {18, 15}};
static const lv_point_precise_t kBrowSadL[]    = {{8, 15}, {14, 12}};
static const lv_point_precise_t kBrowSadR[]    = {{24, 15}, {18, 12}};

lv_obj_t* MakeLine(lv_obj_t* parent, const lv_point_precise_t* pts, uint32_t n, lv_color_t color) {
    lv_obj_t* line = lv_line_create(parent);
    lv_obj_set_size(line, 32, 32);
    lv_obj_set_pos(line, 0, 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_TRANSP, 0);
    lv_obj_set_style_line_color(line, color, 0);
    lv_obj_set_style_line_width(line, 2, 0);
    lv_obj_set_style_line_rounded(line, true, 0);
    lv_line_set_points(line, pts, n);
    return line;
}

lv_obj_t* MakeFill(lv_obj_t* parent, lv_color_t color) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_style_radius(o, 0, 0);
    lv_obj_set_style_shadow_width(o, 0, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(o, color, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

void Show(lv_obj_t* o, bool visible) {
    if (o == nullptr) {
        return;
    }
    if (visible) {
        lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}

}  // namespace

DogOledDisplay::DogOledDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel,
                               int width, int height, bool mirror_x, bool mirror_y)
    : OledDisplay(panel_io, panel, width, height, mirror_x, mirror_y) {}

DogOledDisplay::~DogOledDisplay() {
    // 狗脸对象都是基类 content_ 的子对象，基类析构时会一并删除，这里无需处理。
}

DogOledDisplay::Face DogOledDisplay::MapEmotion(const char* emotion) {
    if (emotion == nullptr) {
        return Face::Neutral;
    }
    struct Entry {
        const char* key;
        Face face;
    };
    static const Entry kMap[] = {
        {"happy", Face::Happy},     {"laughing", Face::Happy},  {"funny", Face::Happy},
        {"loving", Face::Happy},    {"kissy", Face::Happy},     {"winking", Face::Happy},
        {"cool", Face::Happy},      {"relaxed", Face::Happy},   {"delicious", Face::Happy},
        {"silly", Face::Happy},     {"sad", Face::Sad},         {"crying", Face::Sad},
        {"angry", Face::Angry},     {"shocked", Face::Surprised}, {"surprised", Face::Surprised},
        {"confused", Face::Surprised}, {"sleepy", Face::Sleepy}, {"thinking", Face::Thinking},
    };
    for (const auto& e : kMap) {
        if (std::strcmp(emotion, e.key) == 0) {
            return e.face;
        }
    }
    return Face::Neutral;
}

void DogOledDisplay::SetupUI() {
    if (IsSetupUICalled()) {
        return;
    }
    OledDisplay::SetupUI();  // 先让基类把容器 / 状态栏 / 字幕 / 机器人图标建好

    DisplayLockGuard lock(this);

    // 顺着对象树找到那块 32x32 表情区（内含写死的机器人图标）。
    lv_obj_t* area = nullptr;
    lv_obj_t* container = lv_obj_get_child(lv_screen_active(), 0);
    if (container != nullptr) {
        if (height_ >= 64) {
            // 128x64: container -> [top_bar, content], content -> [content_left, content_right]
            lv_obj_t* content = lv_obj_get_child(container, 1);
            area = (content != nullptr) ? lv_obj_get_child(content, 0) : nullptr;
        } else {
            // 128x32: container -> [content(32x32), side_bar]
            area = lv_obj_get_child(container, 0);
        }
    }

    lv_obj_t* emotion = (area != nullptr) ? lv_obj_get_child(area, 0) : nullptr;
    if (emotion == nullptr || !lv_obj_check_type(emotion, &lv_label_class)) {
        ESP_LOGW(TAG, "未找到基类表情图标，保持原样");
        return;
    }

    // 用机器人图标实际使用的颜色作为“点亮色”，保证在单色屏上显色一致。
    lit_ = lv_obj_get_style_text_color(emotion, LV_PART_MAIN);
    lv_obj_add_flag(emotion, LV_OBJ_FLAG_HIDDEN);  // 隐藏机器人图标

    face_area_ = area;
    BuildDogFaceLocked();
    ApplyFaceLocked(Face::Neutral);
}

void DogOledDisplay::BuildDogFaceLocked() {
    if (face_area_ == nullptr) {
        return;
    }

    face_root_ = lv_obj_create(face_area_);
    lv_obj_set_size(face_root_, 32, 32);
    lv_obj_set_pos(face_root_, 0, 0);
    lv_obj_set_style_pad_all(face_root_, 0, 0);
    lv_obj_set_style_border_width(face_root_, 0, 0);
    lv_obj_set_style_radius(face_root_, 0, 0);
    lv_obj_set_style_bg_opa(face_root_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(face_root_, 0, 0);
    lv_obj_clear_flag(face_root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(face_root_, LV_SCROLLBAR_MODE_OFF);

    // 头部轮廓
    lv_obj_t* head = lv_obj_create(face_root_);
    lv_obj_set_size(head, 24, 23);
    lv_obj_set_pos(head, 4, 8);
    lv_obj_set_style_radius(head, 10, 0);
    lv_obj_set_style_bg_opa(head, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(head, 2, 0);
    lv_obj_set_style_border_color(head, lit_, 0);
    lv_obj_set_style_shadow_width(head, 0, 0);
    lv_obj_clear_flag(head, LV_OBJ_FLAG_SCROLLABLE);

    // 耳朵
    ear_left_ = MakeLine(face_root_, kEarLeft, 4, lit_);
    ear_right_ = MakeLine(face_root_, kEarRight, 4, lit_);

    // 眼睛
    eye_left_ = MakeFill(face_root_, lit_);
    eye_right_ = MakeFill(face_root_, lit_);

    // 眉毛（默认隐藏，只有部分情绪才显示）
    brow_left_ = MakeLine(face_root_, kBrowNormalL, 2, lit_);
    brow_right_ = MakeLine(face_root_, kBrowNormalR, 2, lit_);

    // 鼻子
    nose_ = MakeFill(face_root_, lit_);
    lv_obj_set_size(nose_, 4, 3);
    lv_obj_set_pos(nose_, 14, 21);
    lv_obj_set_style_radius(nose_, 1, 0);

    // 嘴（曲线）
    mouth_ = MakeLine(face_root_, kMouthSmile, 5, lit_);

    // 圆嘴（惊讶时用）
    mouth_o_ = MakeFill(face_root_, lit_);
    lv_obj_set_size(mouth_o_, 4, 4);
    lv_obj_set_pos(mouth_o_, 14, 25);
    lv_obj_set_style_radius(mouth_o_, LV_RADIUS_CIRCLE, 0);
}

void DogOledDisplay::ApplyFaceLocked(Face face) {
    if (face_root_ == nullptr) {
        return;
    }

    // 先复位到中性默认：显示眼/鼻/嘴，隐藏眉毛与圆嘴
    Show(brow_left_, false);
    Show(brow_right_, false);
    Show(eye_left_, true);
    Show(eye_right_, true);
    Show(nose_, true);
    Show(mouth_, true);
    Show(mouth_o_, false);

    int eye_w = 4;
    int eye_h = 4;
    int eye_y = 16;

    switch (face) {
        case Face::Happy:
            eye_y = 15;
            lv_line_set_points(mouth_, kMouthBigSmile, 5);
            break;

        case Face::Sad:
            eye_y = 17;
            Show(brow_left_, true);
            Show(brow_right_, true);
            lv_line_set_points(brow_left_, kBrowSadL, 2);
            lv_line_set_points(brow_right_, kBrowSadR, 2);
            lv_line_set_points(mouth_, kMouthFrown, 5);
            break;

        case Face::Angry:
            Show(brow_left_, true);
            Show(brow_right_, true);
            lv_line_set_points(brow_left_, kBrowAngryL, 2);
            lv_line_set_points(brow_right_, kBrowAngryR, 2);
            lv_line_set_points(mouth_, kMouthFrown, 5);
            break;

        case Face::Sleepy:
            eye_w = 6;
            eye_h = 2;
            eye_y = 18;
            lv_line_set_points(mouth_, kMouthFlat, 3);
            break;

        case Face::Surprised:
            eye_w = 6;
            eye_h = 6;
            eye_y = 15;
            Show(mouth_, false);
            Show(mouth_o_, true);
            break;

        case Face::Thinking:
            eye_y = 16;
            Show(brow_left_, true);
            lv_line_set_points(brow_left_, kBrowNormalL, 2);
            lv_line_set_points(mouth_, kMouthFlat, 3);
            break;

        case Face::Neutral:
        default:
            lv_line_set_points(mouth_, kMouthSmile, 5);
            break;
    }

    // 眼睛尺寸 / 位置（左右对称）
    lv_obj_set_size(eye_left_, eye_w, eye_h);
    lv_obj_set_pos(eye_left_, 9, eye_y);
    lv_obj_set_size(eye_right_, eye_w, eye_h);
    lv_obj_set_pos(eye_right_, 23 - eye_w, eye_y);

    // 闭眼那种扁平状态不要圆角，其余用圆形
    int radius = (eye_h <= 2) ? 0 : LV_RADIUS_CIRCLE;
    lv_obj_set_style_radius(eye_left_, radius, 0);
    lv_obj_set_style_radius(eye_right_, radius, 0);
}

bool DogOledDisplay::SetEmotion(const char* emotion) {
    Face face = MapEmotion(emotion);
    DisplayLockGuard lock(this);
    if (face_root_ == nullptr) {
        return false;
    }
    ApplyFaceLocked(face);
    return true;
}
