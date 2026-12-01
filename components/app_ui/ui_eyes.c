#include "lvgl.h"

#include "ui_eyes.h"
#include "app_fsm.h"


static lv_obj_t *s_eye_left = NULL;
static lv_obj_t *s_eye_right = NULL;

static volatile bot_state_t s_target_state = BOT_STATE_IDLE;
static bot_state_t s_rendered_state = BOT_STATE_IDLE;

//眨眼基础参数
#define EYE_WIDTH         64
#define EYE_HEIGTH_NORMAL 84
#define EYE_GAP           36
#define EYE_COLOR         lv_color_hex(0x00E5FF)


//通用属性动画辅助函数
static void anim_set_height(void *obj, int32_t v)
{
    lv_obj_set_height((lv_obj_t *)obj, v);
}

static void start_height_anim(lv_obj_t *obj, int32_t start_h, int32_t end_h, uint32_t time_ms, bool playback)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, start_h, end_h);
    lv_anim_set_time(&a,time_ms);
    lv_anim_set_exec_cb(&a, anim_set_height);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    if(playback)
    {
        lv_anim_set_playback_delay(&a, time_ms);
    }
    lv_anim_start(&a);
}

//执行一次眨眼
static void trigger_blink(void)
{
    int32_t cur_h = lv_obj_get_height(s_eye_left);
    start_height_anim(s_eye_left, cur_h, 6, 110, true);
    start_height_anim(s_eye_right, cur_h, 6, 110, true);
}

//应用不同状态的表情样式
static void apply_eye_style(bot_state_t state)
{
    int32_t cur_h = lv_obj_get_height(s_eye_left);

    switch(state){
        case BOT_STATE_IDLE:
            lv_obj_set_style_bg_color(s_eye_left, EYE_COLOR, 0);
            lv_obj_set_style_bg_color(s_eye_right, EYE_COLOR, 0);
            lv_obj_set_style_radius(s_eye_left, 22, 0);
            lv_obj_set_style_radius(s_eye_right, 22, 0);
            start_height_anim(s_eye_left, cur_h, EYE_HEIGTH_NORMAL, 250, false);
            start_height_anim(s_eye_right, cur_h, EYE_HEIGTH_NORMAL, 250, false);
            break;
        case BOT_STATE_LISTENING: //睁大眼睛，变亮绿色
            lv_obj_set_style_bg_color(s_eye_left, lv_color_hex(0x00FF88), 0);
            lv_obj_set_style_bg_color(s_eye_right, lv_color_hex(0x00FF88), 0);
            start_height_anim(s_eye_left, cur_h, 110, 200, false);
            start_height_anim(s_eye_right, cur_h, 110, 200, false);
            break;
        case BOT_STATE_THINKING: //眯起眼睛，琥珀色思考
            lv_obj_set_style_bg_color(s_eye_left, lv_color_hex(0xFFB300), 0);
            lv_obj_set_style_bg_color(s_eye_right, lv_color_hex(0xFFB300), 0);
            start_height_anim(s_eye_left, cur_h, 32, 250, false);
            start_height_anim(s_eye_right, cur_h, 32, 250, false);
            break;
        case BOT_STATE_SPEAKING: //活力青色，略扁圆
            lv_obj_set_style_bg_color(s_eye_left, EYE_COLOR, 0);
            lv_obj_set_style_bg_color(s_eye_right, EYE_COLOR, 0);
            start_height_anim(s_eye_left, cur_h, 70, 200, false);
            start_height_anim(s_eye_right, cur_h, 70, 200, false);
            break;
        case BOT_STATE_HAPPY: //开行眯眯眼，暖黄色
            lv_obj_set_style_bg_color(s_eye_left, lv_color_hex(0xFFE066), 0);
            lv_obj_set_style_bg_color(s_eye_right, lv_color_hex(0xFFE066), 0);
            lv_obj_set_style_radius(s_eye_left, 34, 0);
            lv_obj_set_style_radius(s_eye_right, 34, 0);
            start_height_anim(s_eye_left, cur_h, 24, 200, false);
            start_height_anim(s_eye_right, cur_h, 24, 200, false);
            break;
    }
}

//每100ms检查一次状态变换(在LVGL线程内安全执行)
static void ui_state_poll_cb(lv_timer_t *timer)
{
    if(s_rendered_state != s_target_state)
    {
        s_rendered_state = s_target_state;
        apply_eye_style(s_rendered_state);
    }
}

//每3.5秒自动眨眼一次
static void ui_blink_timer_cb(lv_timer_t *timer)
{
    if(s_rendered_state == BOT_STATE_IDLE || s_rendered_state == BOT_STATE_LISTENING)
    {
        trigger_blink();
    }
}

static lv_obj_t *create_eye(lv_obj_t *parent, int32_t x_ofs)
{
    lv_obj_t *eye = lv_obj_create(parent);
    lv_obj_remove_style_all(eye);
    lv_obj_set_size(eye, EYE_WIDTH, EYE_HEIGTH_NORMAL);
    lv_obj_set_style_bg_color(eye, EYE_COLOR, 0);
    lv_obj_set_style_bg_opa(eye, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(eye, 22, 0);
    lv_obj_align(eye, LV_ALIGN_CENTER, x_ofs, 0);
    return eye;
}

void ui_eyes_init(void)
{
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    int32_t offset = (EYE_WIDTH + EYE_GAP) / 2;
    s_eye_left = create_eye(scr, -offset);
    s_eye_right = create_eye(scr, +offset);

    lv_timer_create(ui_state_poll_cb, 100, NULL);
    lv_timer_create(ui_blink_timer_cb, 3500, NULL);
}

void ui_eyes_set_state(bot_state_t state)
{
    s_target_state = state;
}


