/***************************************************************************
 * GNU General Public License (version 2+)
 *
 * Full-screen horizontal Brightness and Volume slider screens (iPod Classic
 * style, themed for Scrim).
 ****************************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "config.h"
#include "kernel.h"
#include "lcd.h"
#include "font.h"
#include "lang.h"
#include "sound.h"
#include "backlight.h"
#include "draw/color.h"
#include "draw/viewport.h"
#include "input/action.h"
#include "metadata/album_palette.h"
#include "settings/settings.h"
#include "system/app_util.h"
#include "system/shutdown.h"
#include "system/volume.h"
#include "ui/frame.h"
#include "ui/native_theme.h"
#include "ui/native_theme_runtime.h"
#include "ui/scene.h"
#include "ui/statusbar.h"
#include "widgets/menu.h"
#include "screens/fruit_menu.h"
#include "screens/settings/eq_settings.h"

/* Draw a crisp stock-iPod-style sun glyph centred at (cx, cy). */
static void draw_sun_glyph_col(int cx, int cy, bool bright, unsigned col)
{
    lcd_set_drawmode(DRMODE_FG);
    lcd_set_foreground(col);
    int r = bright ? 4 : 3;
    lcd_fillrect(cx - r + 1, cy - r, 2 * r - 1, 2 * r + 1);
    lcd_fillrect(cx - r, cy - r + 1, 2 * r + 1, 2 * r - 1);
    if (bright)
    {
        int d1 = r + 2, d2 = r + 4;
        lcd_vline(cx, cy - d2, cy - d1);
        lcd_vline(cx, cy + d1, cy + d2);
        lcd_hline(cx - d2, cx - d1, cy);
        lcd_hline(cx + d1, cx + d2, cy);
        for (int k = 0; k < 2; k++)
        {
            int o = r + 1 + k;
            lcd_drawpixel(cx - o, cy - o);
            lcd_drawpixel(cx + o, cy - o);
            lcd_drawpixel(cx - o, cy + o);
            lcd_drawpixel(cx + o, cy + o);
        }
    }
    else
    {
        int d = r + 2;
        lcd_drawpixel(cx, cy - d);
        lcd_drawpixel(cx, cy + d);
        lcd_drawpixel(cx - d, cy);
        lcd_drawpixel(cx + d, cy);
        lcd_drawpixel(cx - d + 1, cy - d + 1);
        lcd_drawpixel(cx + d - 1, cy - d + 1);
        lcd_drawpixel(cx - d + 1, cy + d - 1);
        lcd_drawpixel(cx + d - 1, cy + d - 1);
    }
}

static unsigned rgb24_to_565(uint32_t rgb)
{
    return LCD_RGBPACK((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
}

static void draw_speaker_glyph_col(int cx, int cy, bool loud, unsigned col)
{
    lcd_set_drawmode(DRMODE_FG);
    lcd_set_foreground(col);
    /* Speaker body + cone */
    lcd_fillrect(cx - 5, cy - 2, 3, 5);
    lcd_vline(cx - 2, cy - 3, cy + 3);
    lcd_vline(cx - 1, cy - 4, cy + 4);
    lcd_vline(cx,     cy - 5, cy + 5);
    if (loud)
    {
        /* Two sound waves */
        lcd_vline(cx + 3, cy - 2, cy + 2);
        lcd_drawpixel(cx + 2, cy - 3);
        lcd_drawpixel(cx + 2, cy + 3);
        lcd_vline(cx + 6, cy - 4, cy + 4);
        lcd_drawpixel(cx + 5, cy - 5);
        lcd_drawpixel(cx + 5, cy + 5);
    }
}

static void paint_slider(int val, int min_v, int max_v, bool is_volume)
{
    struct viewport vp;
    viewport_set_defaults(&vp, SCREEN_MAIN);
    int top_y = vp.y;
    int body_h = MAX(1, LCD_HEIGHT - top_y);
    struct viewport *prev = lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);

    int bar_w = 216;
    int bar_h = 28;
    int bar_x = (LCD_WIDTH - bar_w) / 2;
    int bar_y = top_y + (body_h - bar_h) / 2;
    int span = MAX(1, max_v - min_v);
    int filled = (val - min_v) * bar_w / span;
    if (filled < 0) filled = 0;
    if (filled > bar_w) filled = bar_w;
    int cy = bar_y + bar_h / 2;

    struct ui_theme theme;
    struct ui_album_palette palette;
    ui_theme_snapshot(&theme);
    album_palette_snapshot(&palette);

    unsigned bg = rgb24_to_565(ui_theme_color(&theme, UI_COLOR_BACKGROUND, &palette));
    unsigned accent = rgb24_to_565(ui_theme_color(&theme, UI_COLOR_ACCENT, &palette));
    unsigned fg = rgb24_to_565(ui_theme_color(&theme, UI_COLOR_FOREGROUND, &palette));
    unsigned muted = rgb24_to_565(ui_theme_color(&theme, UI_COLOR_MUTED, &palette));

    lcd_set_foreground(bg);
    lcd_fillrect(0, top_y, LCD_WIDTH, body_h);

    /* Scrim themed horizontal bar */
    int track_h = 18;
    int track_y = cy - track_h / 2;
    unsigned border = color_blend(bg, fg, 95);
    unsigned track_top = color_blend(bg, LCD_BLACK, 110);
    unsigned track_bot = color_blend(bg, fg, 35);
    lcd_set_foreground(border);
    lcd_drawrect(bar_x - 1, track_y - 1, bar_w + 2, track_h + 2);
    for (int row = 0; row < track_h; row++)
    {
        unsigned a = (unsigned)(row * 255 / MAX(1, track_h - 1));
        lcd_set_foreground(color_blend(track_top, track_bot, a));
        lcd_hline(bar_x, bar_x + bar_w - 1, track_y + row);
    }
    if (filled > 0)
    {
        unsigned fill_hi = color_blend(accent, LCD_WHITE, 70);
        unsigned fill_lo = color_blend(accent, bg, 55);
        for (int row = 0; row < track_h; row++)
        {
            unsigned a = (unsigned)(row * 255 / MAX(1, track_h - 1));
            lcd_set_foreground(color_blend(fill_hi, fill_lo, a));
            lcd_hline(bar_x, bar_x + filled - 1, track_y + row);
        }
    }
    if (is_volume)
    {
        draw_speaker_glyph_col(bar_x - 20, cy, false, muted);
        draw_speaker_glyph_col(bar_x + bar_w + 20, cy, true, fg);
    }
    else
    {
        draw_sun_glyph_col(bar_x - 20, cy, false, muted);
        draw_sun_glyph_col(bar_x + bar_w + 20, cy, true, fg);
    }

    lcd_set_viewport(prev);
    sb_update(SCREEN_MAIN, true);
    ui_mark_dirty(SCREEN_MAIN);
    ui_flush_dirty();
}

int fruit_brightness_screen(void)
{
    int val = global_settings.brightness;
    int min_v = MIN_BRIGHTNESS_SETTING;
    int max_v = MAX_BRIGHTNESS_SETTING;
    if (val < min_v) val = min_v;
    if (val > max_v) val = max_v;

    char prev_title[MAX_PATH];
    enum themable_icons prev_icon = Icon_NOICON;
    bool had_title = sb_get_persistent_title(SCREEN_MAIN, prev_title,
                                             sizeof(prev_title), &prev_icon);
    sb_set_persistent_title(str(LANG_BRIGHTNESS), Icon_NOICON, SCREEN_MAIN);

    bool prev_menu_back = action_set_menu_back(true);
    struct ui_scene scene = {0};
    ui_scene_open_page(&scene, "stock-brightness-push");
    paint_slider(val, min_v, max_v, false);

    int ret = 0;
    bool done = false;
    bool changed = false;
    while (!done)
    {
        int action = get_action(CONTEXT_SETTINGS, lcd_active() ? HZ : TIMEOUT_BLOCK);
        switch (action)
        {
            case ACTION_SETTINGS_INC:
            case ACTION_SETTINGS_INCREPEAT:
            case ACTION_SETTINGS_INCBIGSTEP:
            case ACTION_STD_NEXT:
            case ACTION_STD_NEXTREPEAT:
                if (val < max_v)
                {
                    val++;
                    global_settings.brightness = val;
                    backlight_set_brightness(val);
                    changed = true;
                    paint_slider(val, min_v, max_v, false);
                }
                break;
            case ACTION_SETTINGS_DEC:
            case ACTION_SETTINGS_DECREPEAT:
            case ACTION_SETTINGS_DECBIGSTEP:
            case ACTION_STD_PREV:
            case ACTION_STD_PREVREPEAT:
                if (val > min_v)
                {
                    val--;
                    global_settings.brightness = val;
                    backlight_set_brightness(val);
                    changed = true;
                    paint_slider(val, min_v, max_v, false);
                }
                break;
            case ACTION_STD_OK:
            case ACTION_STD_CANCEL:
            case ACTION_STD_MENU:
                if (changed)
                    settings_save();
                done = true;
                break;
            case ACTION_REDRAW:
                paint_slider(val, min_v, max_v, false);
                break;
            case ACTION_NONE:
                if (lcd_active())
                {
                    sb_update(SCREEN_MAIN, false);
                    ui_flush_dirty();
                }
                break;
            default:
                if (default_event_handler(action) == SYS_USB_CONNECTED)
                {
                    if (changed)
                        settings_save();
                    ret = MENU_ATTACHED_USB;
                    done = true;
                }
                break;
        }
    }

    sb_set_persistent_title(had_title ? prev_title : NULL, prev_icon, SCREEN_MAIN);
    ui_scene_close_modal(&scene, ret != MENU_ATTACHED_USB, "stock-brightness-pop");
    action_set_menu_back(prev_menu_back);
    return ret;
}

int fruit_volume_screen(void)
{
    int min_v = sound_min(SOUND_VOLUME);
    int max_v = MIN(sound_max(SOUND_VOLUME), global_settings.volume_limit);
    if (max_v < min_v) max_v = min_v;
    int step = MAX(1, sound_steps(SOUND_VOLUME));
    int val = global_status.volume;
    if (val < min_v) val = min_v;
    if (val > max_v) val = max_v;

    char prev_title[MAX_PATH];
    enum themable_icons prev_icon = Icon_NOICON;
    bool had_title = sb_get_persistent_title(SCREEN_MAIN, prev_title,
                                             sizeof(prev_title), &prev_icon);
    sb_set_persistent_title(str(LANG_VOLUME), Icon_NOICON, SCREEN_MAIN);

    bool prev_menu_back = action_set_menu_back(true);
    struct ui_scene scene = {0};
    ui_scene_open_page(&scene, "stock-volume-push");
    paint_slider(val, min_v, max_v, true);

    int ret = 0;
    bool done = false;
    bool changed = false;
    while (!done)
    {
        int action = get_action(CONTEXT_SETTINGS, lcd_active() ? HZ : TIMEOUT_BLOCK);
        switch (action)
        {
            case ACTION_SETTINGS_INC:
            case ACTION_SETTINGS_INCREPEAT:
            case ACTION_SETTINGS_INCBIGSTEP:
            case ACTION_STD_NEXT:
            case ACTION_STD_NEXTREPEAT:
                if (val < max_v)
                {
                    val = MIN(max_v, val + step);
                    global_status.volume = val;
                    setvol();
                    changed = true;
                    paint_slider(val, min_v, max_v, true);
                }
                break;
            case ACTION_SETTINGS_DEC:
            case ACTION_SETTINGS_DECREPEAT:
            case ACTION_SETTINGS_DECBIGSTEP:
            case ACTION_STD_PREV:
            case ACTION_STD_PREVREPEAT:
                if (val > min_v)
                {
                    val = MAX(min_v, val - step);
                    global_status.volume = val;
                    setvol();
                    changed = true;
                    paint_slider(val, min_v, max_v, true);
                }
                break;
            case ACTION_STD_OK:
            case ACTION_STD_CANCEL:
            case ACTION_STD_MENU:
                if (changed)
                {
                    global_status.last_volume_change = 0;
                    status_save(true);
                }
                done = true;
                break;
            case ACTION_REDRAW:
                paint_slider(val, min_v, max_v, true);
                break;
            case ACTION_NONE:
                if (lcd_active())
                {
                    sb_update(SCREEN_MAIN, false);
                    ui_flush_dirty();
                }
                break;
            default:
                if (default_event_handler(action) == SYS_USB_CONNECTED)
                {
                    if (changed)
                    {
                        global_status.last_volume_change = 0;
                        status_save(true);
                    }
                    ret = MENU_ATTACHED_USB;
                    done = true;
                }
                break;
        }
    }

    global_status.last_volume_change = 0;
    sb_set_persistent_title(had_title ? prev_title : NULL, prev_icon, SCREEN_MAIN);
    ui_scene_close_modal(&scene, ret != MENU_ATTACHED_USB, "stock-volume-pop");
    action_set_menu_back(prev_menu_back);
    return ret;
}

/* --- 10-Band Vertical Scrim EQ Slider Screen --- */

static const int eq_std_freqs[EQ_NUM_BANDS] = {
    31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000
};

#define EQ_SLIDER_MIN_GAIN (-120) /* -12.0 dB */
#define EQ_SLIDER_MAX_GAIN ( 120) /* +12.0 dB */
#define EQ_SLIDER_STEP     (   5) /*   0.5 dB */

static void paint_eq_sliders(int focus, bool editing_gain)
{
    struct viewport vp;
    viewport_set_defaults(&vp, SCREEN_MAIN);
    const int sb_h = vp.y;
    struct viewport *prev = lcd_set_viewport(NULL);
    struct ui_theme theme;
    struct ui_album_palette palette;
    ui_theme_snapshot(&theme);
    album_palette_snapshot(&palette);

    const unsigned bg = rgb24_to_565(ui_theme_color(&theme, UI_COLOR_BACKGROUND, &palette));
    const unsigned accent = rgb24_to_565(ui_theme_color(&theme, UI_COLOR_ACCENT, &palette));
    const unsigned fg = rgb24_to_565(ui_theme_color(&theme, UI_COLOR_FOREGROUND, &palette));
    const unsigned muted = rgb24_to_565(ui_theme_color(&theme, UI_COLOR_MUTED, &palette));
    const unsigned border_dim = color_blend(bg, fg, 95);
    const unsigned track_left = color_blend(bg, LCD_BLACK, 110);
    const unsigned track_right = color_blend(bg, fg, 35);
    const unsigned fill_hi = color_blend(accent, LCD_WHITE, 70);
    const unsigned fill_lo = color_blend(accent, bg, 55);
    const unsigned dim_hi = color_blend(muted, fg, 60);
    const unsigned dim_lo = color_blend(muted, bg, 80);

    lcd_set_drawmode(DRMODE_SOLID);
    lcd_set_foreground(bg);
    lcd_fillrect(0, sb_h, LCD_WIDTH, LCD_HEIGHT - sb_h);

    /* 1. Top live Precut Gain preview (applied on exit with analog vol comp) */
    const int row_y = sb_h + 6;
    const int row_h = 24;
    int pre = eq_compute_precut();
    char pbuf[32];
    if (pre > 0)
        snprintf(pbuf, sizeof(pbuf), "Precut: -%d.%d", pre / 10, pre % 10);
    else
        snprintf(pbuf, sizeof(pbuf), "Precut: 0.0");
    lcd_setfont(FONT_UI);
    int pw = 0, ph = 0;
    lcd_getstringsize(pbuf, &pw, &ph);
    lcd_set_drawmode(DRMODE_FG);
    lcd_set_foreground(muted);
    lcd_putsxy((LCD_WIDTH - pw) / 2, row_y + (row_h - ph) / 2, pbuf);

    /* 2. Ten 90-degree rotated Scrim vertical slider bars (no Hz labels) */
    const int bar_w = 16;
    const int bar_gap = 12;
    const int total_w = EQ_NUM_BANDS * bar_w + (EQ_NUM_BANDS - 1) * bar_gap;
    const int x0 = (LCD_WIDTH - total_w) / 2;
    const int bar_y = sb_h + 38;
    const int bar_h = 136;
    const int mid_y = bar_y + bar_h / 2;
    const int inner_h = bar_h - 2;
    const int half_h = inner_h / 2;

    /* Subtle 0.0 center reference line behind bars */
    lcd_set_drawmode(DRMODE_SOLID);
    lcd_set_foreground(color_blend(bg, fg, 45));
    lcd_hline(x0 - 8, x0 + total_w + 7, mid_y);

    for (int i = 0; i < EQ_NUM_BANDS; i++)
    {
        int bx = x0 + i * (bar_w + bar_gap);
        bool is_sel = (focus == i);
        bool is_edit = (is_sel && editing_gain);
        int gain = global_settings.eq_band_settings[i].gain;
        if (gain < EQ_SLIDER_MIN_GAIN) gain = EQ_SLIDER_MIN_GAIN;
        if (gain > EQ_SLIDER_MAX_GAIN) gain = EQ_SLIDER_MAX_GAIN;

        /* Dark inset vertical track (90-deg rotated Scrim trough) */
        for (int col = 1; col < bar_w - 1; col++)
        {
            unsigned a = (unsigned)((col - 1) * 255 / MAX(1, bar_w - 3));
            lcd_set_foreground(color_blend(track_left, track_right, a));
            lcd_vline(bx + col, bar_y + 1, bar_y + bar_h - 2);
        }

        /* Vertical fill from center (up for +gain, down for -gain) */
        if (gain != 0)
        {
            int px = (abs(gain) * half_h + EQ_SLIDER_MAX_GAIN / 2) / EQ_SLIDER_MAX_GAIN;
            if (px < 1) px = 1;
            if (px > half_h) px = half_h;
            int fy0 = (gain > 0) ? (mid_y - px) : mid_y;
            int fy1 = (gain > 0) ? (mid_y - 1) : (mid_y + px - 1);

            for (int col = 1; col < bar_w - 1; col++)
            {
                unsigned a = (unsigned)((col - 1) * 255 / MAX(1, bar_w - 3));
                unsigned fill_col = is_sel ? color_blend(fill_hi, fill_lo, a)
                                           : color_blend(dim_hi, dim_lo, a);
                lcd_set_foreground(fill_col);
                lcd_vline(bx + col, fy0, fy1);
            }
        }
        else
        {
            /* 0.0 center marker inside bar */
            lcd_set_foreground(is_sel ? fg : muted);
            lcd_hline(bx + 2, bx + bar_w - 3, mid_y);
        }

        /* Outer border: dim unfocused, bright white focused, double-ring editing */
        lcd_set_foreground(is_edit ? accent : (is_sel ? fg : border_dim));
        lcd_drawrect(bx, bar_y, bar_w, bar_h);
        if (is_edit)
        {
            lcd_set_foreground(fg);
            lcd_drawrect(bx - 1, bar_y - 1, bar_w + 2, bar_h + 2);
        }
    }

    /* 3. Bottom live Gain value: only shown when a band is hovered (focus >= 0) */
    if (focus >= 0)
    {
        int g = global_settings.eq_band_settings[focus].gain;
        int ag = abs(g);
        char gbuf[16];
        if (g > 0)
            snprintf(gbuf, sizeof(gbuf), "+%d.%d", ag / 10, ag % 10);
        else if (g < 0)
            snprintf(gbuf, sizeof(gbuf), "-%d.%d", ag / 10, ag % 10);
        else
            snprintf(gbuf, sizeof(gbuf), "0.0");

        lcd_setfont(FONT_UI);
        int gw = 0, gh = 0;
        lcd_getstringsize(gbuf, &gw, &gh);
        lcd_set_drawmode(DRMODE_FG);
        lcd_set_foreground(fg);
        int gx = x0 + focus * (bar_w + bar_gap) + (bar_w - gw) / 2;
        if (gx < 8) gx = 8;
        if (gx + gw > LCD_WIDTH - 8) gx = LCD_WIDTH - 8 - gw;
        lcd_putsxy(gx, bar_y + bar_h + 6, gbuf);
    }

    lcd_set_viewport(prev);
    sb_update(SCREEN_MAIN, true);
    ui_mark_dirty(SCREEN_MAIN);
    ui_flush_dirty();
}

int eq_slider_screen(void)
{
    /* Peak-only 10-band EQ with standard frequencies and Auto Precut */
    global_settings.eq_auto_headroom = true;
    for (int i = 0; i < EQ_NUM_BANDS; i++)
    {
        global_settings.eq_band_settings[i].type = EQ_FILTER_PEAK;
        if (global_settings.eq_band_settings[i].cutoff <= 0)
            global_settings.eq_band_settings[i].cutoff = eq_std_freqs[i];
        if (global_settings.eq_band_settings[i].q <= 0)
            global_settings.eq_band_settings[i].q = 10;
    }

    /* Bypass digital precut & analog compensation during live editing so
     * boosting a band never drops overall perceived volume mid-edit. */
    eq_set_editing_bypass_precut(true);
    eq_apply();

    char prev_title[MAX_PATH];
    enum themable_icons prev_icon = Icon_NOICON;
    bool had_title = sb_get_persistent_title(SCREEN_MAIN, prev_title,
                                             sizeof(prev_title), &prev_icon);
    sb_set_persistent_title(str(LANG_EQUALIZER), Icon_NOICON, SCREEN_MAIN);

    bool prev_menu_back = action_set_menu_back(true);
    struct ui_scene scene = {0};
    ui_scene_open_page(&scene, "stock-eq-push");

    /* Start un-hovered (-1); clockwise scroll hovers band 0..9 and reveals value */
    int focus = -1;
    bool editing_gain = false;
    bool changed = false;
    paint_eq_sliders(focus, editing_gain);

    int ret = 0;
    bool done = false;
    while (!done)
    {
        int action = get_action(CONTEXT_SETTINGS, lcd_active() ? HZ : TIMEOUT_BLOCK);
        switch (action)
        {
            case ACTION_SETTINGS_INC:
            case ACTION_SETTINGS_INCREPEAT:
            case ACTION_SETTINGS_INCBIGSTEP:
                if (editing_gain && focus >= 0)
                {
                    int g = global_settings.eq_band_settings[focus].gain;
                    if (g < EQ_SLIDER_MAX_GAIN)
                    {
                        g = MIN(EQ_SLIDER_MAX_GAIN, g + EQ_SLIDER_STEP);
                        global_settings.eq_band_settings[focus].gain = g;
                        global_settings.eq_enabled = true;
                        eq_apply();
                        changed = true;
                        paint_eq_sliders(focus, editing_gain);
                    }
                }
                else if (focus < EQ_NUM_BANDS - 1)
                {
                    focus++;
                    paint_eq_sliders(focus, editing_gain);
                }
                break;

            case ACTION_SETTINGS_DEC:
            case ACTION_SETTINGS_DECREPEAT:
            case ACTION_SETTINGS_DECBIGSTEP:
                if (editing_gain && focus >= 0)
                {
                    int g = global_settings.eq_band_settings[focus].gain;
                    if (g > EQ_SLIDER_MIN_GAIN)
                    {
                        g = MAX(EQ_SLIDER_MIN_GAIN, g - EQ_SLIDER_STEP);
                        global_settings.eq_band_settings[focus].gain = g;
                        global_settings.eq_enabled = true;
                        eq_apply();
                        changed = true;
                        paint_eq_sliders(focus, editing_gain);
                    }
                }
                else if (focus > -1)
                {
                    focus--;
                    paint_eq_sliders(focus, editing_gain);
                }
                break;

            case ACTION_STD_OK:
                if (focus >= 0)
                {
                    editing_gain = !editing_gain;
                    paint_eq_sliders(focus, editing_gain);
                }
                break;

            case ACTION_STD_PREV:
            case ACTION_STD_PREVREPEAT:
                if (editing_gain)
                {
                    /* Previous unlocks Gain editing back to band selection */
                    editing_gain = false;
                    paint_eq_sliders(focus, editing_gain);
                }
                else if (focus > -1)
                {
                    focus--;
                    paint_eq_sliders(focus, editing_gain);
                }
                break;

            case ACTION_STD_NEXT:
            case ACTION_STD_NEXTREPEAT:
                if (!editing_gain && focus < EQ_NUM_BANDS - 1)
                {
                    focus++;
                    paint_eq_sliders(focus, editing_gain);
                }
                break;

            case ACTION_STD_CONTEXT:
            {
                action_wait_for_release();
                MENUITEM_STRINGLIST(eq_ctx_menu, ID2P(LANG_ONPLAY_MENU_TITLE),
                                    NULL, "Save EQ");
                int choice = do_menu(&eq_ctx_menu, NULL, NULL, false);
                if (choice == 0)
                {
                    char path[MAX_PATH];
                    eq_save_preset(path, sizeof(path));
                }
                else if (choice == MENU_ATTACHED_USB)
                {
                    ret = MENU_ATTACHED_USB;
                    done = true;
                    break;
                }
                paint_eq_sliders(focus, editing_gain);
                break;
            }

            case ACTION_STD_CANCEL:
            case ACTION_STD_MENU:
                done = true;
                break;

            case ACTION_REDRAW:
                paint_eq_sliders(focus, editing_gain);
                break;

            case ACTION_NONE:
                if (lcd_active())
                {
                    sb_update(SCREEN_MAIN, false);
                    ui_flush_dirty();
                }
                break;

            default:
                if (default_event_handler(action) == SYS_USB_CONNECTED)
                {
                    ret = MENU_ATTACHED_USB;
                    done = true;
                }
                break;
        }
    }

    /* Re-enable digital Precut + automatic analog volume compensation on exit */
    eq_set_editing_bypass_precut(false);
    eq_apply();
    if (changed)
    {
        settings_save();
        status_save(true);
    }

    sb_set_persistent_title(had_title ? prev_title : NULL, prev_icon, SCREEN_MAIN);
    ui_scene_close_modal(&scene, ret != MENU_ATTACHED_USB, "stock-eq-pop");
    action_set_menu_back(prev_menu_back);
    return ret;
}
