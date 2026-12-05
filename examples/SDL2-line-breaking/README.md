Clay_SetTextBreakFunction Demo
====================================================

This example shows how to use Clay_SetTextBreakFunction for custom text breaking behaviour. It uses the SDL2 renderer and
[kb_text_shape](https://github.com/JimmyLefevre/kb) for text breaking.

The text breaking tests are all copied from the [web platform tests](https://web-platform-tests.org/) which has a lot of useful examples for this kind of stuff
 - [line-break-normal-011](https://wpt.live/css/css-text/line-break/line-break-normal-011.xht)
 - [-012](https://wpt.live/css/css-text/line-break/line-break-normal-012.xht)
 - [-015a](https://wpt.live/css/css-text/line-break/line-break-normal-015a.xht)
 - [-016a](https://wpt.live/css/css-text/line-break/line-break-normal-016a.xht)

Each test box is sized from the measured width of 10 full-width characters plus a bit of headroom, and must wrap exactly like the manually split (by using 2 Text elements) version below it.

Fonts: Roboto and Zen Kaku Gothic New ([SIL Open Font License 1.1](https://openfontlicense.org))

How to build it with CMake?
---------------------------

    mkdir build
    cmake -S . -B ./build
    cmake --build ./build
    ./build/SDL2_line_breaking
