// Put in front of every translated unit of Samurai Warriors (setup.py, CMakeLists.txt: ps2swfx): the code of its effects runs beside DW4's, on a memory of its own (kBase in ours,
// so a saved state has it too) and with answers of its own (host/dw4ce_swfx.cpp).
#pragma once
#include "ps2/generated.hpp"

namespace ps2::swfx {

// Its program and what it writes to end at 6BB000; below 100000 it has nothing, there its scratchpad lies and what the engine keeps for it
inline constexpr std::uint32_t kSize = 0x6C0000u, kBase = 0x0FE80000u - kSize, kScratch = kBase + 0x4000u;
std::uint32_t odd(std::uint32_t a);  // the scratchpad, or none of its memory
inline std::uint32_t at(std::uint32_t a) { return a < kSize ? kBase + a : odd(a); }

inline std::uint8_t ld8(std::uint32_t a) { return ps2::ld8(at(a)); }
inline std::uint16_t ld16(std::uint32_t a) { return ps2::ld16(at(a)); }
inline std::uint32_t ld32(std::uint32_t a) { return ps2::ld32(at(a)); }
inline std::uint64_t ld64(std::uint32_t a) { return ps2::ld64(at(a)); }
inline void ld128(std::uint32_t a, Reg128 &out) { ps2::ld128(at(a), out); }
inline void st8(std::uint32_t a, std::uint8_t v) { ps2::st8(at(a), v); }
inline void st16(std::uint32_t a, std::uint16_t v) { ps2::st16(at(a), v); }
inline void st32(std::uint32_t a, std::uint32_t v) { ps2::st32(at(a), v); }
inline void st64(std::uint32_t a, std::uint64_t v) { ps2::st64(at(a), v); }
inline void st128(std::uint32_t a, const Reg128 &v) { ps2::st128(at(a), v); }
inline void lwl(Reg128 &r, std::uint32_t a) { ps2::lwl(r, at(a)); }
inline void lwr(Reg128 &r, std::uint32_t a) { ps2::lwr(r, at(a)); }
inline void ldl(Reg128 &r, std::uint32_t a) { ps2::ldl(r, at(a)); }
inline void ldr(Reg128 &r, std::uint32_t a) { ps2::ldr(r, at(a)); }
inline void swl(const Reg128 &r, std::uint32_t a) { ps2::swl(r, at(a)); }
inline void swr(const Reg128 &r, std::uint32_t a) { ps2::swr(r, at(a)); }
inline void sdl(const Reg128 &r, std::uint32_t a) { ps2::sdl(r, at(a)); }
inline void sdr(const Reg128 &r, std::uint32_t a) { ps2::sdr(r, at(a)); }

void register_units(const UnitInfo *units, std::uint32_t count);
void register_modules(const ModuleInfo *modules, std::uint32_t count);
void dispatch(Cpu &c, std::uint32_t entry, std::uint32_t depth);
void call(Cpu &c, std::uint32_t target, std::uint32_t depth);
void bad_entry(Cpu &c, std::uint32_t unit_base);
bool preempt(Cpu &c);
void syscall(Cpu &c, std::uint32_t pc);
void breakpoint(Cpu &c, std::uint32_t pc);
void trap(Cpu &c, std::uint32_t pc);
void stop(Cpu &c, std::uint32_t pc, const char *what);
std::uint32_t mfc0(Cpu &c, std::uint32_t reg, std::uint32_t sel);
void mtc0(Cpu &c, std::uint32_t reg, std::uint32_t value);
void set_interrupts(Cpu &c, bool enabled);
std::uint32_t eret(Cpu &c);
bool cpcond0(Cpu &c);
void vcallms(Cpu &c, std::uint32_t address);

}

#ifdef PS2_SWFX_UNIT
#define gen gen_swfx
#define register_generated_code register_swfx_code
#define ld8 swfx::ld8
#define ld16 swfx::ld16
#define ld32 swfx::ld32
#define ld64 swfx::ld64
#define ld128 swfx::ld128
#define st8 swfx::st8
#define st16 swfx::st16
#define st32 swfx::st32
#define st64 swfx::st64
#define st128 swfx::st128
#define lwl swfx::lwl
#define lwr swfx::lwr
#define ldl swfx::ldl
#define ldr swfx::ldr
#define swl swfx::swl
#define swr swfx::swr
#define sdl swfx::sdl
#define sdr swfx::sdr
#define register_units swfx::register_units
#define register_modules swfx::register_modules
#define dispatch swfx::dispatch
#define call swfx::call
#define bad_entry swfx::bad_entry
#define preempt swfx::preempt
#define syscall swfx::syscall
#define breakpoint swfx::breakpoint
#define trap swfx::trap
#define stop swfx::stop
#define mfc0 swfx::mfc0
#define mtc0 swfx::mtc0
#define set_interrupts swfx::set_interrupts
#define eret swfx::eret
#define cpcond0 swfx::cpcond0
#define vcallms swfx::vcallms
#endif
