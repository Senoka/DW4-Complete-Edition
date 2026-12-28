#pragma once

#include "gs.hpp"

#include "ps2/memory.hpp"
#include "ps2/ui.hpp"

#include <cstdint>
#include <vector>

namespace ps2::gs { void film_over(); }

namespace ps2::gs::ui {

bool wanted();                     // shapes are to be kept and placed (16:9, and somebody who decides)
void screen(std::uint64_t value);  // drawing thread

// Reads packets as the GS would and notes the shapes in them, without drawing: another sink for gif.cpp's walk(). It starts from the GS's state.
struct Reader {
    Reader();
    template <typename P>
    void tag(const P &p, const Reg128 &q) {
        q_ = 1.0f;
        if (((q.d[0] >> 46) & 1u) && p.flg == 0) write(0x00, (q.d[0] >> 47) & 0x7FFu);
    }
    void packed(std::uint32_t reg, const Reg128 &q);
    static bool runs(std::uint64_t, std::uint32_t) { return false; }
    void packed_run(const std::uint8_t *, std::uint32_t, std::uint64_t, std::uint32_t, std::uint32_t) {}
    void reglist(std::uint32_t reg, std::uint64_t value) { write(reg, value); }
    void image(const std::uint8_t *, std::uint32_t) {}
    void write(std::uint32_t reg, std::uint64_t value);
    std::uint32_t path = 0;

private:
    void vertex(std::uint32_t x, std::uint32_t y, std::uint32_t z, bool draw);
    std::uint64_t prim_, prmode_, prmodecont_, uv_, st_, tex0_[2], offset_[2], frame_[2];
    std::uint32_t rgba_;
    float q_;
    struct Corner { float x, y, u, v; std::uint32_t z; } queue_[3];
    int count_;
    bool fresh_ = true;            // the next triangle is the first of its PRIM
};

struct Kept {                      // where the shapes of a message go, for a picture that is drawn more than once (between.inl)
    std::vector<ps2::ui::Place> places;
    std::vector<std::uint32_t> shape_of;
};
void ask();                        // drawing thread: where the Reader's shapes belong
void keep(Kept &k);                // that, taken out
void use(const Kept &k);           // and in again
void begin();                      // what is drawn from here on goes there
void end();
extern bool g_placing;             // between the two; gs.cpp's kick() looks at it
void draw(State &s, int needed, void (*now)(State &, int));

}
