#include "display/driver/framebuffer.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>

extern "C" {
void sim_init();
void sim_tick(std::uint64_t nowMs);
int sim_select(std::size_t index);
void sim_input(int input, std::uint64_t nowMs);
std::uint32_t sim_framebuffer_hash();
int sim_push_notification(const char*, const char*, const char*, int);
}

int main() {
    sim_init();
    for (std::size_t mode = 0; mode < 6; ++mode) {
        sim_select(mode);
        if (mode == 3 || mode == 4) sim_input(1, 1000);
        if (mode == 5) sim_push_notification("ALERT", "BACKEND RESTORED",
                                               "12:35", 1);
        sim_tick(2000);
        std::printf("%u\n", static_cast<unsigned>(sim_framebuffer_hash()));
    }
}
