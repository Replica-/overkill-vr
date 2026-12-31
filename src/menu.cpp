#include "menu.h"
#include <stdio.h>
#include <string.h>

enum { PAGE_MAIN, PAGE_BUTTONS };
enum {
    ROW_RELOAD, ROW_CROSS, ROW_FLASH, ROW_STEADY, ROW_HAND, ROW_WAIST, ROW_DISTANCE, ROW_LINES, ROW_VIBRATION, ROW_BUTTONS,
    ROW_RECENTRE, ROW_BACK, MAIN_ROWS
};
enum { ROW_DEFAULTS = ACT_COUNT, ROW_RETURN, BUTTON_ROWS };

static bool g_open;
static RawButtons g_before;    // as they were a frame ago
static int g_page, g_hover = -1, g_waiting = -1;  // waiting: action that wants a new button
static Pose g_pose;
static float g_x, g_y;        // where the hand points on the panel, pixels
static DWORD *g_pixels;
static HDC g_dc;
static HFONT g_title, g_text, g_small;

static int Rows() { return g_page == PAGE_MAIN ? MAIN_ROWS : BUTTON_ROWS; }
static RECT RowBox(int i)
{
    const int h = 60;
    return { 40, 140 + i * h, kMenuW - 40, 140 + (i + 1) * h - 8 };
}

void MenuOpen(const Pose &head)
{
    if (!g_dc) {
        BITMAPINFO bi = {};
        bi.bmiHeader = { sizeof(BITMAPINFOHEADER), kMenuW, -kMenuH, 1, 32 };
        g_dc = CreateCompatibleDC(nullptr);
        SelectObject(g_dc, CreateDIBSection(g_dc, &bi, DIB_RGB_COLORS, (void **)&g_pixels, nullptr, 0));
        auto font = [](int size, int weight) {
            return CreateFontA(-size, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Segoe UI");
        };
        g_title = font(58, FW_BLACK);
        g_text = font(34, FW_SEMIBOLD);
        g_small = font(25, FW_NORMAL);
        SetBkMode(g_dc, TRANSPARENT);
    }
    // Straight ahead of the face, a little low, upright.
    Vec3 f = Rotate(head.q, { 0, 0, -1 });
    float half = atan2f(-f.x, -f.z) / 2;
    Quat q = { 0, sinf(half), 0, cosf(half) };
    g_pose = { q, head.p + Rotate(q, { 0, -0.1f, -1.4f }) };
    g_open = true;
    memset(&g_before, 1, sizeof g_before);  // what is down already does not count
    g_page = PAGE_MAIN;
    g_hover = g_waiting = -1;
}

bool MenuIsOpen() { return g_open; }
const Pose &MenuPose() { return g_pose; }

static void Fill(RECT r, COLORREF c)
{
    SetDCBrushColor(g_dc, c);
    FillRect(g_dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}

static void Text(HFONT font, COLORREF colour, RECT r, UINT how, const char *text)
{
    SelectObject(g_dc, font);
    SetTextColor(g_dc, colour);
    DrawTextA(g_dc, text, -1, &r, how | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
}

static void Row(int i, const char *name, const char *value)
{
    RECT r = RowBox(i);
    bool hot = i == g_hover || (g_page == PAGE_BUTTONS && i == g_waiting);
    Fill(r, hot ? RGB(150, 24, 18) : RGB(44, 40, 38));
    RECT in = { r.left + 24, r.top, r.right - 24, r.bottom };
    Text(g_text, RGB(245, 235, 215), in, DT_LEFT, name);
    if (value) Text(g_text, hot ? RGB(255, 236, 160) : RGB(236, 184, 60), in, DT_RIGHT, value);
}

static void Paint()
{
    static const char *const hands[] = { "Left", "Right", "The one that fires" };
    const Settings &s = g_settings;
    char text[64];
    Fill({ 0, 0, kMenuW, kMenuH }, RGB(20, 17, 16));
    Fill({ 0, 0, kMenuW, 10 }, RGB(170, 28, 20));
    Text(g_title, RGB(214, 44, 32), { 44, 26, kMenuW, 116 }, DT_LEFT, g_page == PAGE_MAIN ? "VR OPTIONS" : "CONTROLS");
    const char *hint = "Trigger: choose.   B: back.";
    if (g_page == PAGE_MAIN) {
        static const char *const crosses[] = { "Normal", "On the target", "Laser pointer", "Off" };
        Row(ROW_RELOAD, "Reload", s.reload == RELOAD_HANDS ? "Realistic" : "Arcade");
        Row(ROW_CROSS, "Crosshair", crosses[s.crosshair]);
        Row(ROW_FLASH, "Muzzle flash", s.flash ? "On" : "Off");
        Row(ROW_STEADY, "Steady camera", s.steady ? "On" : "Off");
        Row(ROW_HAND, "Gun hand", hands[s.gunHand]);
        snprintf(text, sizeof text, "-    %+d cm    +", s.waist);
        Row(ROW_WAIST, "Belt height", s.waist ? text : "-    Normal    +");
        snprintf(text, sizeof text, "-    %d m    +", s.distance);
        Row(ROW_DISTANCE, "In-game display distance", text);
        snprintf(text, sizeof text, "%dp", s.lines);
        Row(ROW_LINES, "Menu and display resolution", text);
        Row(ROW_VIBRATION, "Vibration", s.vibration ? "On" : "Off");
        Row(ROW_BUTTONS, "Controls", ">");
        Row(ROW_RECENTRE, "Recentre view", nullptr);
        Row(ROW_BACK, "Back to the game", nullptr);
        switch (g_hover) {
        case ROW_RELOAD:
            hint = s.reload == RELOAD_HANDS ? "Reload drops the clip; your other hand grabs one at the belt. Empty? Pull the slide."
                                            : "Aim outside the picture and press fire or reload.";
            break;
        case ROW_CROSS: {
            static const char *const about[] = { "The game's own crosshair.", "A crosshair that sits on whatever you aim at.",
                                                 "A laser beam from the gun to whatever you aim at.", "No crosshair at all." };
            hint = about[s.crosshair];
            break;
        }
        case ROW_STEADY: hint = "Takes out the shaking, swaying and bouncing of the game's camera."; break;
        case ROW_DISTANCE: hint = "How far away score, ammo and subtitles float."; break;
        case ROW_LINES: hint = "Changes the next time you start the game."; break;
        case ROW_WAIST: hint = "Where fresh magazines hang. Click the left or right half."; break;
        case ROW_BUTTONS: hint = "Choose the button for every action."; break;
        }
    } else {
        for (int i = 0; i < ACT_COUNT; i++) {
            BindingName(s.bind[i], text, sizeof text);
            Row(i, kActionNames[i], i == g_waiting ? "press a button..." : text);
        }
        Row(ROW_DEFAULTS, "Restore the usual buttons", nullptr);
        Row(ROW_RETURN, "Back", nullptr);
        hint = g_waiting >= 0 ? "If the button is taken, the two actions swap." : "Trigger: choose an action, then press its new button.   B: back.";
    }
    Text(g_small, RGB(190, 180, 165), { 44, kMenuH - 70, kMenuW - 30, kMenuH - 20 }, DT_LEFT, hint);
    if (g_x >= 0 && g_x < kMenuW && g_y >= 0 && g_y < kMenuH && g_waiting < 0) {
        SelectObject(g_dc, GetStockObject(DC_BRUSH));
        SelectObject(g_dc, GetStockObject(NULL_PEN));
        SetDCBrushColor(g_dc, RGB(255, 240, 200));
        Ellipse(g_dc, (int)g_x - 9, (int)g_y - 9, (int)g_x + 10, (int)g_y + 10);
    }
    GdiFlush();
    for (int i = 0; i < kMenuW * kMenuH; i++) g_pixels[i] |= 0xFF000000;
}

static MenuResult Click(int row)
{
    Settings &s = g_settings;
    if (g_page == PAGE_BUTTONS) {
        if (row < ACT_COUNT) g_waiting = row;
        else if (row == ROW_DEFAULTS) SettingsDefaultButtons();
        else g_page = PAGE_MAIN;
        SettingsSave();
        return MENU_NOTHING;
    }
    switch (row) {
    case ROW_RELOAD: s.reload = !s.reload; break;
    case ROW_CROSS: s.crosshair = (s.crosshair + 1) % 4; break;
    case ROW_FLASH: s.flash = !s.flash; break;
    case ROW_STEADY: s.steady = !s.steady; break;
    case ROW_DISTANCE: {
        int d = s.distance + (g_x < kMenuW * 0.78f ? -1 : 1);
        if (d >= 2 && d <= 12) s.distance = d;
        break;
    }
    case ROW_LINES: s.lines = s.lines == 1080 ? 1440 : 1080; break;
    case ROW_HAND: s.gunHand = (s.gunHand + 1) % 3; break;
    case ROW_WAIST: {
        int w = s.waist + (g_x < kMenuW * 0.78f ? -5 : 5);
        if (w >= -40 && w <= 40) s.waist = w;
        break;
    }
    case ROW_VIBRATION: s.vibration = !s.vibration; break;
    case ROW_BUTTONS: g_page = PAGE_BUTTONS; break;
    case ROW_RECENTRE: g_open = false; return MENU_RECENTRE;
    case ROW_BACK: g_open = false; return MENU_CLOSE;
    }
    SettingsSave();
    return MENU_NOTHING;
}

MenuResult MenuUpdate(const Pose &aim, const RawButtons &raw, int gunHand)
{
    // Only what goes down now counts, each button for itself: fingers resting on an Index controller
    // can keep others down all the time.
    RawButtons now = Newly(raw, g_before);
    g_before = raw;
    bool any = false;
    for (auto &hand : now.down)
        for (bool b : hand) any |= b;

    Vec3 dir = Rotate(Conj(g_pose.q), Rotate(aim.q, { 0, 0, -1 })), from = Rotate(Conj(g_pose.q), aim.p - g_pose.p);
    g_x = g_y = -100;
    if (dir.z < -0.05f && from.z > 0) {
        Vec3 hit = from + dir * (from.z / -dir.z);
        g_x = (0.5f + 0.5f * hit.x / kMenuHalfWidth) * kMenuW;
        g_y = (0.5f - 0.5f * hit.y / kMenuHalfHeight) * kMenuH;
    }
    g_hover = -1;
    POINT at = { (LONG)g_x, (LONG)g_y };
    for (int i = 0; i < Rows() && g_waiting < 0; i++) {
        RECT r = RowBox(i);
        if (PtInRect(&r, at)) g_hover = i;
    }

    MenuResult result = MENU_NOTHING;
    if (any) {
        Log("menu press, row %d at %.0f, %.0f\n", g_hover, g_x, g_y);
        if (g_waiting >= 0) {
            for (int h = 0; h < 2; h++)
                for (int b = 0; b < B_COUNT; b++)
                    if (now.down[h][b] && g_waiting >= 0) {
                        SettingsBind(g_waiting, (h == gunHand ? 0 : B_COUNT) + b);
                        g_waiting = -1;
                        SettingsSave();
                    }
        } else if (Pressed(now, ACT_MENU, gunHand) || Pressed(now, ACT_PAUSE, gunHand)) {  // one step back
            if (g_page == PAGE_BUTTONS) {
                g_page = PAGE_MAIN;
            } else {
                g_open = false;
                result = MENU_CLOSE;
            }
        } else if ((now.down[0][B_TRIGGER] || now.down[1][B_TRIGGER]) && g_hover >= 0) {
            result = Click(g_hover);
        }
    }
    if (g_open) Paint();
    return result;
}

const DWORD *MenuPixels() { return g_pixels; }

const DWORD *LoadingPixels()
{
    static DWORD *pixels;
    if (pixels) return pixels;
    BITMAPINFO bi = {};
    bi.bmiHeader = { sizeof(BITMAPINFOHEADER), kLoadW, -kLoadH, 1, 32 };
    HDC dc = CreateCompatibleDC(nullptr);
    SelectObject(dc, CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&pixels, nullptr, 0));
    SetBkMode(dc, TRANSPARENT);
    auto line = [&](int size, int weight, COLORREF colour, RECT r, const char *text) {
        SelectObject(dc, CreateFontA(-size, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Segoe UI"));
        SetTextColor(dc, colour);
        DrawTextA(dc, text, -1, &r, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    };
    line(92, FW_BLACK, RGB(214, 44, 32), { 0, 10, kLoadW, 150 }, "OVERKILL VR");
    line(44, FW_SEMIBOLD, RGB(236, 184, 60), { 0, 160, kLoadW, 240 }, "Loading...");
    GdiFlush();
    for (int i = 0; i < kLoadW * kLoadH; i++) pixels[i] |= 0xFF000000;
    return pixels;
}

const DWORD *HintPixels()
{
    static HDC dc;
    static DWORD *pixels;
    static int shown = -1;
    if (!dc) {
        BITMAPINFO bi = {};
        bi.bmiHeader = { sizeof(BITMAPINFOHEADER), kHintW, -kHintH, 1, 32 };
        dc = CreateCompatibleDC(nullptr);
        SelectObject(dc, CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&pixels, nullptr, 0));
        SelectObject(dc, CreateFontA(-34, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Segoe UI"));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(236, 184, 60));
    }
    int bind = g_settings.bind[ACT_MENU];
    if (bind != shown) {
        shown = bind;
        char button[48], text[96];
        BindingName(bind, button, sizeof button);
        snprintf(text, sizeof text, "VR options: %s", button);
        RECT r = { 0, 0, kHintW, kHintH };
        FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
        DrawTextA(dc, text, -1, &r, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        GdiFlush();
        for (int i = 0; i < kHintW * kHintH; i++) pixels[i] |= 0xFF000000;
    }
    return pixels;
}
