#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ps2::disc {

inline constexpr std::uint32_t kSector = 2048;

struct Entry {
    std::uint32_t sector;
    std::uint32_t size;
    bool directory;
};

using Reader = std::function<std::size_t(std::uint64_t offset, void *out, std::size_t size)>;
using Probe = std::function<bool(std::uint64_t offset, std::size_t size)>;

bool open(const std::string &path);
bool open(const std::string &name, std::uint64_t size, Reader reader, Probe probe = {});
bool is_open();
// More discs, which stay open beside the first one. Number 1 is the disc a game asks the player for (Xtreme Legends' LOAD ORIGINAL),
// number 2 the disc of another game of the same build (ps2/programs.hpp). insert_disc() puts a disc in the drive; every read and search then
// goes to that one. swap_disc() changes between the first and the second and leaves the third alone.
inline constexpr int kDiscs = 3;
bool add_disc(int number, const std::string &path);
bool has_disc(int number);
int disc_in_drive();
bool insert_disc(int number);
inline bool add_second(const std::string &path) { return add_disc(1, path); }
inline bool has_second() { return has_disc(1); }
inline bool second_in_drive() { return disc_in_drive() == 1; }
void swap_disc();
bool read(std::uint32_t sector, std::uint32_t count, void *out);
bool ready(std::uint32_t sector, std::uint32_t count);
// Sectors that are on none of the discs: what a host adds to a game is read like a piece of the disc from this sector on, whichever disc is in the
// drive. The number must be past the end of any disc.
void add_extra(std::uint32_t first_sector, std::vector<std::uint8_t> data);
std::optional<Entry> find(const std::string &path);  // layer 0's file system first, as cdvdman's sceCdSearchFile
std::optional<Entry> find(const std::string &path, int layer);  // sceCdLayerSearchFile: layer 1's entry when it has one
std::uint32_t layer1_start();
std::uint64_t sector_count();

// Read SYSTEM.CNF's BOOT2 file from the open ISO without extracting it. Returns its guest path and exact ELF bytes.
// Host allocation limits: 64 KiB for SYSTEM.CNF and 128 MiB for the ELF (including non-loadable/debug data).
// On failure outputs are cleared and why explains the problem.
bool read_boot_elf(std::string &program, std::vector<std::uint8_t> &elf, std::string &why);

}
