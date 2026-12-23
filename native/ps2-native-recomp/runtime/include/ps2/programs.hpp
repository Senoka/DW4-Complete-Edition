#pragma once

#include <string>

// More than one whole program in one build (the Complete Edition: Xtreme Legends' program and Empires' in one executable).
//
// Every program has its own translated code: the units of its file and the modules of its code windows. Both programs sit at the same
// addresses, so only one set serves at a time. The boot program's set has the name "", any other the name the engine gives a program of
// the disc (prog_ and the file name, system.cpp program_module_name).
namespace ps2 {

// What register_units and register_modules are given between the two calls belongs to this program and waits until it runs.
void begin_built_program(const std::string &name);
void end_built_program();
bool has_built_program(const std::string &name);
// This program's code serves from now on; false when the build does not have it.
bool use_built_program(const std::string &name);

// Starts another program the way a console does that is switched off and on with another disc in it: the memory card is written, picture,
// sound and both processors start afresh, and user memory is empty. `path` is the program on the disc (cdrom0:\...), or empty for the boot
// program; `disc` the disc that goes into the drive first (0 the first, 1 the second, 2 the third). It happens at the emulation loop's next
// safe point, a moment after the call.
//
// With `park` the program that runs now is not lost: its whole machine is kept in memory, and when it is asked for again it goes on from this
// moment instead of starting. Only the memory card is the one of now, and the program finds it newly plugged in.
void request_program(const std::string &path, int disc, bool park = false);

}
