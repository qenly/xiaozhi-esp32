#ifndef DOG_OLED_DISPLAY_H
#define DOG_OLED_DISPLAY_H

#include "display/oled_display.h"

#include <lvgl.h>

// 狗狗小智专用显示：把 ESP32 小智的 128x32 单色 OLED 改成“狗脸皮肤”。
// 继承 OledDisplay，复用它的状态栏与字幕；仅把左侧 32x32 表情区
// 从写死的机器人图标换成一只会随小智情绪变表情的狗头。
//
// 注意：基类 OledDisplay 的 content_/emotion_label_ 是私有的，这里不改基类，
// 而是在基类建好 UI 之后，顺着 LVGL 对象树找到那块 32x32 表情区并接管它。
// 这样所有改动都留在板子目录内，CI 只会编译 bread-compact-wifi 这一块板。
class DogOledDisplay : public OledDisplay {
public:
    DogOledDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel, int width,
                   int height, bool mirror_x, bool mirror_y);
    ~DogOledDisplay() override;

    void SetupUI() override;
    bool SetEmotion(const char* emotion) override;

private:
    enum class Face {
        Neutral,
        Happy,
        Sad,
        Angry,
        Sleepy,
        Surprised,
        Thinking,
    };

    static Face MapEmotion(const char* emotion);

    void BuildDogFaceLocked();       // 以下 Locked 后缀的接口都要求在持锁状态下调用
    void ApplyFaceLocked(Face face);

    lv_obj_t* face_area_ = nullptr;  // 复用基类的 32x32 表情区
    lv_obj_t* face_root_ = nullptr;
    lv_obj_t* ear_left_ = nullptr;
    lv_obj_t* ear_right_ = nullptr;
    lv_obj_t* eye_left_ = nullptr;
    lv_obj_t* eye_right_ = nullptr;
    lv_obj_t* brow_left_ = nullptr;
    lv_obj_t* brow_right_ = nullptr;
    lv_obj_t* nose_ = nullptr;
    lv_obj_t* mouth_ = nullptr;
    lv_obj_t* mouth_o_ = nullptr;

    // 点亮色。取自原来的机器人表情字形所用的文字颜色，保证在这块单色屏上
    // 一定与既有 UI 的显色一致，不用猜测屏的黑白映射。
    lv_color_t lit_;
};

#endif  // DOG_OLED_DISPLAY_H
