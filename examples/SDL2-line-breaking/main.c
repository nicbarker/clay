#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define CLAY_IMPLEMENTATION
#include "../../clay.h"
#include "../../renderers/SDL2/clay_renderer_SDL2.c"

#define KB_TEXT_SHAPE_IMPLEMENTATION
#include "kb_text_shape.h"

#include "SDL.h"
#include "SDL_ttf.h"

enum
{
    FONT_ID_LATIN = 0,
    FONT_ID_CJK = 1,
    FONT_ID_COUNT = 2,
};

static bool g_customBreakingEnabled = true;
static bool g_pendingToggleTextBreakFunction = false;

static void HandleClayErrors(Clay_ErrorData errorData)
{
    printf("[Clay Error] %.*s\n", (int)errorData.errorText.length, errorData.errorText.chars);
}

static int32_t decodeUtf8(const char *s, int32_t remaining, int32_t *consumed)
{
    const unsigned char *p = (const unsigned char *)s;
    unsigned char c = p[0];
    if (c < 0x80)
    {
        *consumed = 1;
        return c;
    }
    if ((c & 0xE0) == 0xC0 && remaining >= 2)
    {
        *consumed = 2;
        return ((c & 0x1F) << 6) | (p[1] & 0x3F);
    }
    if ((c & 0xF0) == 0xE0 && remaining >= 3)
    {
        *consumed = 3;
        return ((c & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    }
    if ((c & 0xF8) == 0xF0 && remaining >= 4)
    {
        *consumed = 4;
        return ((c & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F);
    }
    *consumed = 1;
    return 0xFFFD;
}

static Clay_TextBreak textBreakCallback(const Clay_String *text, int32_t pos, Clay_TextElementConfig *config, void *userData)
{
    (void)config;
    (void)userData;

    kbts_break_state breakState;
    kbts_BreakBegin(&breakState, KBTS_DIRECTION_DONT_KNOW, KBTS_JAPANESE_LINE_BREAK_STYLE_NORMAL, KBTS_BREAK_CONFIG_FLAG_NONE);

    int32_t i = pos;
    while (i < text->length)
    {
        int32_t consumed = 0;
        int32_t codepoint = decodeUtf8(text->chars + i, text->length - i, &consumed);
        kbts_BreakAddCodepoint(&breakState, codepoint, consumed, i + consumed >= text->length ? 1 : 0);
        i += consumed;

        kbts_break kbreak;
        while (kbts_Break(&breakState, &kbreak))
        {
            // skip word, grapheme, script and direction boundaries
            if (!(kbreak.Flags & (KBTS_BREAK_FLAG_LINE_HARD | KBTS_BREAK_FLAG_LINE_SOFT)))
            {
                continue;
            }

            int32_t breakPos = pos + kbreak.Position;
            if (kbreak.Flags & KBTS_BREAK_FLAG_LINE_HARD)
            {
                // The reported position is at the end of the break, so need to rewind to the start
                breakPos -= 1;
                while (breakPos > 0 && ((unsigned char)text->chars[breakPos] & 0xC0) == 0x80)
                {
                    breakPos -= 1;
                }
                return (Clay_TextBreak){ .type = CLAY_TEXT_BREAK_HARD, .pos = breakPos, .length = (pos + kbreak.Position) - breakPos };
            }

            return (Clay_TextBreak){ .type = CLAY_TEXT_BREAK_SOFT, .pos = breakPos, .length = 0 };
        }
    }
    return (Clay_TextBreak){ .type = CLAY_TEXT_BREAK_NONE, .pos = text->length, .length = 0 };
}

static const Clay_String WPT_TEN_CHARS = CLAY_STRING("サンプル文サンプル文");
typedef struct WptCase
{
    // auto-wrapped box
    Clay_String test;

    // manually split at the expected break
    Clay_String controlTop;
    Clay_String controlBottom;
} WptCase;

typedef struct WptGroup
{
    Clay_String label;
    const WptCase *cases;
    int caseCount;
} WptGroup;

static const WptCase WPT_CASES_011[] = {
    { CLAY_STRING("サンプル文サンプル文ぁサンプル文"), CLAY_STRING("サンプル文サンプル文"), CLAY_STRING("ぁサンプル文") },
    { CLAY_STRING("サンプル文サンプル文ぃサンプル文"), CLAY_STRING("サンプル文サンプル文"), CLAY_STRING("ぃサンプル文") },
    { CLAY_STRING("サンプル文サンプル文ぅサンプル文"), CLAY_STRING("サンプル文サンプル文"), CLAY_STRING("ぅサンプル文") },
    { CLAY_STRING("サンプル文サンプル文ぇサンプル文"), CLAY_STRING("サンプル文サンプル文"), CLAY_STRING("ぇサンプル文") },
    { CLAY_STRING("サンプル文サンプル文ぉサンプル文"), CLAY_STRING("サンプル文サンプル文"), CLAY_STRING("ぉサンプル文") },
};

static const WptCase WPT_CASES_012[] = {
    { CLAY_STRING("サンプル文サンプル文ーサンプル文"), CLAY_STRING("サンプル文サンプル文"), CLAY_STRING("ーサンプル文") },
    { CLAY_STRING("サンプル文サンプル文ｰサンプル文"), CLAY_STRING("サンプル文サンプル文"), CLAY_STRING("ｰサンプル文") },
};

static const WptCase WPT_CASES_015A[] = {
    { CLAY_STRING("サンプルサンプル文‥‥サンプル文"), CLAY_STRING("サンプルサンプル"), CLAY_STRING("文‥‥サンプル文") },
    { CLAY_STRING("サンプルサンプル文……サンプル文"), CLAY_STRING("サンプルサンプル"), CLAY_STRING("文……サンプル文") },
};

static const WptCase WPT_CASES_016A[] = {
    { CLAY_STRING("サンプル文サンプル文・サンプル文"), CLAY_STRING("サンプル文サンプル"), CLAY_STRING("文・サンプル文") },
    { CLAY_STRING("サンプル文サンプル文：サンプル文"), CLAY_STRING("サンプル文サンプル"), CLAY_STRING("文：サンプル文") },
    { CLAY_STRING("サンプル文サンプル文；サンプル文"), CLAY_STRING("サンプル文サンプル"), CLAY_STRING("文；サンプル文") },
    { CLAY_STRING("サンプル文サンプル文･サンプル文"), CLAY_STRING("サンプル文サンプル"), CLAY_STRING("文･サンプル文") },
};

static const WptCase WPT_CASES_2028[] = {
    { CLAY_STRING("サンプル文" "\xe2\x80\xa8" "サンプル文"), CLAY_STRING("サンプル文"), CLAY_STRING("サンプル文") },
};

static const WptGroup WPT_GROUPS[] = {
    { CLAY_STRING("line-break-normal-011 — small kana may start a line\nhttps://wpt.live/css/css-text/line-break/line-break-normal-011.xht"), WPT_CASES_011, (int)(sizeof(WPT_CASES_011) / sizeof(WPT_CASES_011[0])) },
    { CLAY_STRING("line-break-normal-012 — prolonged sound marks may start a line\nhttps://wpt.live/css/css-text/line-break/line-break-normal-012.xht"), WPT_CASES_012, (int)(sizeof(WPT_CASES_012) / sizeof(WPT_CASES_012[0])) },
    { CLAY_STRING("line-break-normal-015a — inseparable characters stay together\nhttps://wpt.live/css/css-text/line-break/line-break-normal-015a.xht"), WPT_CASES_015A, (int)(sizeof(WPT_CASES_015A) / sizeof(WPT_CASES_015A[0])) },
    { CLAY_STRING("line-break-normal-016a — centered punctuation cannot start a line\nhttps://wpt.live/css/css-text/line-break/line-break-normal-016a.xht"), WPT_CASES_016A, (int)(sizeof(WPT_CASES_016A) / sizeof(WPT_CASES_016A[0])) },
    { CLAY_STRING("U+2028 hard line break (3-byte separator)"), WPT_CASES_2028, (int)(sizeof(WPT_CASES_2028) / sizeof(WPT_CASES_2028[0])) },
};

static const Clay_String TOGGLE_LABEL_ON = CLAY_STRING("Custom line breaking: ON");
static const Clay_String TOGGLE_LABEL_OFF = CLAY_STRING("Custom line breaking: OFF");

#define COLOR_ROOT { 43, 41, 51, 255 }
#define COLOR_PANEL { 90, 90, 90, 255 }
#define COLOR_TEST_BOX { 40, 40, 40, 255 }
#define COLOR_CONTROL_BOX { 120, 120, 120, 255 }
#define COLOR_TEXT { 255, 255, 255, 255 }
#define COLOR_TEXT_DIM { 230, 230, 230, 255 }
#define COLOR_CONTROL_TEXT { 43, 41, 51, 255 }

static Clay_RenderCommandArray layout(SDL2_Font *fonts, bool mouseClicked, float dpiScale)
{
    Clay_BeginLayout();

    uint16_t titleSize = (uint16_t)(28 * dpiScale);
    uint16_t introSize = (uint16_t)(16 * dpiScale);
    uint16_t labelSize = (uint16_t)(16 * dpiScale);
    uint16_t kanaSize = (uint16_t)(16 * dpiScale);

    Clay_TextElementConfig wptConfig = {
        .fontId = FONT_ID_CJK,
        .fontSize = kanaSize,
        .textColor = {0},
        .wrapMode = CLAY_TEXT_WRAP_WORDS,
    };
    Clay_Dimensions tenChars = SDL2_MeasureText(
        (Clay_StringSlice){ .length = WPT_TEN_CHARS.length, .chars = WPT_TEN_CHARS.chars, .baseChars = WPT_TEN_CHARS.chars },
        &wptConfig,
        fonts
    );
    uint16_t wptBoxWidth = (uint16_t)(tenChars.width * 1.02f);

    CLAY(CLAY_ID("Root"), {
        .layout = {
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
            .padding = CLAY_PADDING_ALL(24),
            .childGap = 20,
        },
        .backgroundColor = COLOR_ROOT,
        .clip = { .vertical = true, .childOffset = Clay_GetScrollOffset() },
    }) {
        CLAY_TEXT(CLAY_STRING("TextBreakFunction demo"), CLAY_TEXT_CONFIG({
            .fontId = FONT_ID_LATIN,
            .fontSize = titleSize,
            .textColor = COLOR_TEXT,
        }));

        CLAY_TEXT(
            CLAY_STRING("You can use Clay_SetTextBreakFunction to override Clay's default text breaking behaviour (spaces and newlines only)."
                        " This example uses kb_text_shape which can handle text breaks in many different languages!"
                        " You can use the button below to toggle between kb_text_shape and clay linebreaking"),
            CLAY_TEXT_CONFIG({
                .fontId = FONT_ID_LATIN,
                .fontSize = introSize,
                .textColor = COLOR_TEXT_DIM,
                .wrapMode = CLAY_TEXT_WRAP_WORDS,
            })
        );

        CLAY(CLAY_ID("BreakToggle"), {
            .layout = {
                .padding = { 16, 16, 8, 8 },
                .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0) },
            },
            .backgroundColor = Clay_Hovered() ? (Clay_Color){ 120, 120, 120, 255 } : (Clay_Color){ 40, 40, 40, 255 },
            .cornerRadius = CLAY_CORNER_RADIUS(8),
            .border = { .width = CLAY_BORDER_ALL(1), .color = {128, 128, 128, 255} },
        }) {
            CLAY_TEXT(g_customBreakingEnabled ? TOGGLE_LABEL_ON : TOGGLE_LABEL_OFF, CLAY_TEXT_CONFIG({
                .fontId = FONT_ID_LATIN,
                .fontSize = labelSize,
                .textColor = COLOR_TEXT,
            }));
            if (Clay_Hovered() && mouseClicked) {
                g_pendingToggleTextBreakFunction = true;
            }
        }

        CLAY(CLAY_ID("WptLineBreakPanel"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                .padding = CLAY_PADDING_ALL(16),
                .childGap = 12,
            },
            .backgroundColor = COLOR_PANEL,
            .cornerRadius = CLAY_CORNER_RADIUS(8),
        }) {
            CLAY_TEXT(CLAY_STRING("Each test box must wrap exactly like the control below it"), CLAY_TEXT_CONFIG({
                .fontId = FONT_ID_LATIN,
                .fontSize = labelSize,
                .textColor = COLOR_TEXT,
            }));
            for (int g = 0; g < (int)(sizeof(WPT_GROUPS) / sizeof(WPT_GROUPS[0])); g++)
            {
                const WptGroup *group = &WPT_GROUPS[g];
                CLAY_TEXT(group->label, CLAY_TEXT_CONFIG({
                    .fontId = FONT_ID_LATIN,
                    .fontSize = labelSize,
                    .textColor = COLOR_TEXT_DIM,
                    .wrapMode = CLAY_TEXT_WRAP_WORDS,
                }));
                CLAY(CLAY_IDI("WptRow", g), {
                    .layout = {
                        .layoutDirection = CLAY_LEFT_TO_RIGHT,
                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                        .childGap = 16,
                    },
                }) {
                    for (int i = 0; i < group->caseCount; i++)
                    {
                        const WptCase *wptCase = &group->cases[i];
                        CLAY(CLAY_IDI("WptCase", g * 16 + i), {
                            .layout = {
                                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                                .sizing = { CLAY_SIZING_FIXED(wptBoxWidth), CLAY_SIZING_FIT(0) },
                                .childGap = 8,
                            },
                        }) {
                            CLAY(CLAY_IDI("WptTest", g * 16 + i), {
                                .layout = {
                                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                                },
                                .backgroundColor = COLOR_TEST_BOX,
                                .border = { .width = CLAY_BORDER_ALL(1), .color = {128, 128, 128, 255} },
                            }) {
                                CLAY_TEXT(wptCase->test, CLAY_TEXT_CONFIG({
                                    .fontId = FONT_ID_CJK,
                                    .fontSize = kanaSize,
                                    .textColor = COLOR_TEXT,
                                    .wrapMode = CLAY_TEXT_WRAP_WORDS,
                                }));
                            }
                            CLAY(CLAY_IDI("WptControl", g * 16 + i), {
                                .layout = {
                                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                                    .childGap = 0,
                                },
                                .backgroundColor = COLOR_CONTROL_BOX,
                                .border = { .width = CLAY_BORDER_ALL(1), .color = COLOR_CONTROL_BOX },
                            }) {
                                CLAY_TEXT(wptCase->controlTop, CLAY_TEXT_CONFIG({
                                    .fontId = FONT_ID_CJK,
                                    .fontSize = kanaSize,
                                    .textColor = COLOR_CONTROL_TEXT,
                                }));
                                CLAY_TEXT(wptCase->controlBottom, CLAY_TEXT_CONFIG({
                                    .fontId = FONT_ID_CJK,
                                    .fontSize = kanaSize,
                                    .textColor = COLOR_CONTROL_TEXT,
                                }));
                            }
                        }
                    }
                }
            }
        }
    }

    return Clay_EndLayout(0);
}

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    if (SDL_Init(SDL_INIT_VIDEO) < 0)
    {
        fprintf(stderr, "Error: could not initialize SDL: %s\n", SDL_GetError());
        return 1;
    }
    if (TTF_Init() < 0)
    {
        fprintf(stderr, "Error: could not initialize TTF: %s\n", TTF_GetError());
        return 1;
    }

    SDL2_Font fonts[FONT_ID_COUNT] = {};
    TTF_Font *latinFont = TTF_OpenFont("resources/Roboto-Regular.ttf", 16);
    TTF_Font *cjkFont = TTF_OpenFont("resources/ZenKakuGothicNew-Regular.ttf", 16);
    if (!latinFont || !cjkFont)
    {
        fprintf(stderr, "Error: could not load fonts: %s\n", TTF_GetError());
        return 1;
    }
    fonts[FONT_ID_LATIN] = (SDL2_Font){ .fontId = FONT_ID_LATIN, .font = latinFont };
    fonts[FONT_ID_CJK] = (SDL2_Font){ .fontId = FONT_ID_CJK, .font = cjkFont };

    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    if (SDL_CreateWindowAndRenderer(1280, 720, SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI, &window, &renderer) < 0)
    {
        fprintf(stderr, "Error: could not create window or renderer: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetWindowTitle(window, "Clay_SetTextBreakFunction demo");

    uint64_t totalMemorySize = Clay_MinMemorySize();
    Clay_Arena clayMemory = Clay_CreateArenaWithCapacityAndMemory(totalMemorySize, malloc(totalMemorySize));

    int outputWidth = 0, outputHeight = 0;
    SDL_GetRendererOutputSize(renderer, &outputWidth, &outputHeight);
    Clay_Initialize(
        clayMemory,
        (Clay_Dimensions){ (float)outputWidth, (float)outputHeight },
        (Clay_ErrorHandler){ .errorHandlerFunction = HandleClayErrors }
    );

    Clay_SetMeasureTextFunction(SDL2_MeasureText, fonts);
    Clay_SetTextBreakFunction(textBreakCallback, NULL);

    bool mouseWasDown = false;
    bool running = true;
    Uint64 lastTime = SDL_GetPerformanceCounter();
    while (running)
    {
        Clay_Vector2 scrollDelta = { 0 };
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            if (event.type == SDL_QUIT)
            {
                running = false;
            }
            if (event.type == SDL_MOUSEWHEEL)
            {
                scrollDelta.x = (float)event.wheel.x;
                scrollDelta.y = (float)event.wheel.y;
            }
        }

        int windowWidth = 0;
        int windowHeight = 0;
        SDL_GetWindowSize(window, &windowWidth, &windowHeight);

        int outputWidth = 0;
        int outputHeight = 0;
        SDL_GetRendererOutputSize(renderer, &outputWidth, &outputHeight);

        float dpiScale = windowWidth > 0 ? (float)outputWidth / (float)windowWidth : 1.0f;

        int mouseX = 0;
        int mouseY = 0;
        Uint32 mouseState = SDL_GetMouseState(&mouseX, &mouseY);
        bool mouseDown = (mouseState & SDL_BUTTON(1)) != 0;
        Clay_Vector2 mousePosition = { (float)mouseX * dpiScale, (float)mouseY * dpiScale };
        Clay_SetPointerState(mousePosition, mouseDown);

        Uint64 now = SDL_GetPerformanceCounter();
        double deltaTime = (double)(now - lastTime) / (double)SDL_GetPerformanceFrequency();
        lastTime = now;
        Clay_UpdateScrollContainers(true, scrollDelta, deltaTime);

        bool clicked = mouseDown && !mouseWasDown;
        mouseWasDown = mouseDown;

        if (g_pendingToggleTextBreakFunction)
        {
            g_pendingToggleTextBreakFunction = false;
            g_customBreakingEnabled = !g_customBreakingEnabled;
            Clay_Initialize(
                clayMemory,
                (Clay_Dimensions){ (float)outputWidth, (float)outputHeight },
                (Clay_ErrorHandler){ .errorHandlerFunction = HandleClayErrors }
            );
            Clay_SetMeasureTextFunction(SDL2_MeasureText, fonts);
            Clay_SetTextBreakFunction(g_customBreakingEnabled ? textBreakCallback : NULL, NULL);
            Clay_SetPointerState(mousePosition, mouseDown);
        }

        Clay_SetLayoutDimensions((Clay_Dimensions){ (float)outputWidth, (float)outputHeight });

        SDL_RenderClear(renderer);
        Clay_RenderCommandArray renderCommands = layout(fonts, clicked, dpiScale);
        Clay_SDL2_Render(renderer, renderCommands, fonts);
        SDL_RenderPresent(renderer);
    }

    return 0;
}
