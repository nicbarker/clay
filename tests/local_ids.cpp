#include <cassert>
#include <vector>
#define CLAY_IMPLEMENTATION
#include "../clay.h"

int main() {
    std::vector<char> memory(Clay_MinMemorySize());
    Clay_Initialize(Clay_CreateArenaWithCapacityAndMemory(memory.size(), memory.data()), {640, 480}, {});

    Clay_BeginLayout();
    for (uint32_t i = 0; i < 2; ++i) {
        float width = 100.0f + i;
        CLAY(CLAY_IDI("node", i), {}) {
            CLAY(CLAY_ID_LOCAL("header"), { .layout = { .sizing = { CLAY_SIZING_FIXED(width), CLAY_SIZING_FIXED(20) } } }) {}
            CLAY(CLAY_IDI_LOCAL("item", 1), {}) {}
        }
    }
    Clay_EndLayout(0);

    for (uint32_t i = 0; i < 2; ++i) {
        uint32_t parent = CLAY_IDI("node", i).id;
        Clay_ElementId header = CLAY_ID_LOCAL_TO_PARENT("header", parent);
        Clay_ElementData data = Clay_GetElementData(header);
        assert(data.found && data.boundingBox.width == 100.0f + i);
        assert(header.id == CLAY_SID_LOCAL_TO_PARENT(CLAY_STRING("header"), parent).id);

        Clay_ElementId item = CLAY_IDI_LOCAL_TO_PARENT("item", 1, parent);
        assert(Clay_GetElementData(item).found);
        assert(item.id == CLAY_SIDI_LOCAL_TO_PARENT(CLAY_STRING("item"), 1, parent).id);
        assert(!Clay_GetElementData(CLAY_IDI_LOCAL_TO_PARENT("item", 2, parent)).found);
    }
}
