#pragma once
// Factory presets. One line per effect used: '.' = off, 1-9 = step height, then that effect's knobs and its mix.
// Effects that aren't listed stay empty at their default settings.
#include "RiotProcessor.h"

namespace riot
{
    using P = GritRiotProcessor;
    struct Row { int lane; const char* steps; float k[3]; float mix; };
    // chain: 0 = one pattern, 1 = A B, 2 = A A A B, 3 = A B C D.  fill: pattern B gets a fill on its last four steps
    struct Preset { const char* group; const char* name; int rate; float swing, mix, low; int chain; bool fill; std::vector<Row> rows; };

    inline const std::vector<Preset>& presets()
    {
        static const std::vector<Preset> list {
            { "Full beat", "Hit the Corners", 2, 0, 100, 120, 2, true, {
                { P::stutter, "...............9", { 4, 0, 0 }, 100 }, { P::crush, "....9.......9...", { 5, 6, 0 }, 100 }, { P::gate, "......9.........", { 3, 45, 10 }, 100 } } },
            { "Full beat", "Rage Chops", 2, 0, 100, 120, 2, true, {
                { P::stutter, "...9......9.....", { 4, 0, 0 }, 100 }, { P::wreck, "9999999999999999", { 22, 35, 70 }, 80 }, { P::gate, "9.99.9999.99.99.", { 2, 60, 5 }, 100 } } },
            { "Full beat", "Tape Drop", 2, 0, 100, 0, 2, false, {
                { P::tape, "............9999", { 100, 35, 0 }, 100 } } },
            { "Full beat", "Slow Motion Drop", 2, 0, 100, 0, 2, false, {
                { P::half, "........99999999", { 50, 8, 0 }, 100 }, { P::filter, "........66666666", { -60, 20, 0 }, 100 } } },
            { "Full beat", "Drag Down", 2, 0, 100, 120, 2, true, {
                { P::tape, "......99......99", { 100, 60, 0 }, 100 }, { P::pitch, "9999............", { -5, 80, 0 }, 100 }, { P::wreck, "....99......99..", { 26, 50, 60 }, 100 } } },
            { "Full beat", "Full Riot", 2, 0, 100, 120, 2, true, {
                { P::stutter, "...9.......7....", { 8, 0, 0 }, 100 }, { P::reverse, ".......9........", { 1, 0, 0 }, 100 }, { P::tape, "..............99", { 100, 40, 0 }, 100 },
                { P::pitch, "..9...9...9.....", { 12, 0, 0 }, 100 }, { P::crush, "9...7...9...7...", { 5, 6, 0 }, 100 }, { P::wreck, "7999.799.999.79.", { 26, 45, 65 }, 100 },
                { P::filter, "....9.......9...", { -70, 45, 0 }, 100 }, { P::gate, ".9...9...9......", { 4, 50, 8 }, 100 } } },

            { "Melody", "Backwards Bells", 2, 0, 100, 0, 2, true, {
                { P::reverse, "..99....99....99", { 2, 30, 0 }, 100 }, { P::pitch, "......9.......9.", { 12, 0, 0 }, 100 }, { P::echo, "...............9", { 2, 45, 45 }, 45 } } },
            { "Melody", "Octave Glitch", 2, 0, 100, 0, 2, true, {
                { P::stutter, ".......9.......6", { 8, 20, 0 }, 100 }, { P::pitch, "..9..9....9..9..", { 12, 0, 0 }, 100 }, { P::crush, "..9..9....9..9..", { 7, 9, 0 }, 80 } } },
            { "Melody", "Half-Time Haze", 2, 0, 100, 0, 0, false, {
                { P::half, "9999999999999999", { 50, 8, 0 }, 100 }, { P::filter, "5555555555555555", { -55, 15, 0 }, 100 }, { P::echo, ".......8.......8", { 3, 50, 35 }, 40 } } },
            { "Melody", "Dusty Loop", 2, 18, 100, 0, 0, false, {
                { P::pitch, "..............9.", { -12, 60, 0 }, 100 }, { P::crush, "7777777777777777", { 9, 11, 0 }, 70 }, { P::filter, "5555455555554555", { -50, 10, 0 }, 100 } } },
            { "Melody", "Underwater Bounce", 1, 0, 100, 0, 0, false, {
                { P::filter, "9.7.9.5.9.7.9.3.", { -80, 55, 60 }, 100 }, { P::echo, ".......9.......9", { 2, 50, 30 }, 50 } } },
            { "Melody", "Plugg Skips", 2, 12, 100, 0, 2, true, {
                { P::pitch, "......9......9..", { 12, 0, 0 }, 100 }, { P::gate, "9.99.99.9.99.999", { 1, 65, 20 }, 100 }, { P::echo, "...9.......9....", { 1, 40, 60 }, 40 } } },
            { "Melody", "Reverse Swells", 2, 0, 100, 0, 1, false, {
                { P::reverse, "....9999....9999", { 4, 90, 0 }, 100 }, { P::filter, "....7777....7777", { 45, 20, 50 }, 100 } } },

            { "Drums", "Hat Rolls", 2, 0, 100, 200, 2, true, {
                { P::stutter, "..4...6...4..669", { 8, 15, 0 }, 100 } } },
            { "Drums", "Machine Gun", 3, 0, 100, 120, 1, false, {
                { P::stutter, "........57995799", { 8, 10, 0 }, 100 }, { P::pitch, "............5799", { 12, 30, 0 }, 100 }, { P::wreck, "........99999999", { 16, 30, 80 }, 80 } } },
            { "Drums", "Busted Sampler", 2, 20, 85, 100, 0, false, {
                { P::stutter, "..............9.", { 6, 30, 0 }, 100 }, { P::crush, "7575757575757575", { 7, 6, 0 }, 100 }, { P::wreck, "3333333333333333", { 16, 10, 55 }, 70 } } },
            { "Drums", "Crushed Backbeat", 2, 0, 100, 120, 0, false, {
                { P::crush, "....9.......9...", { 4, 5, 0 }, 90 }, { P::wreck, "....7.......7...", { 24, 20, 70 }, 90 }, { P::echo, "............7...", { 1, 35, 50 }, 35 } } },

            { "808 and bass", "808 Rip", 2, 0, 100, 0, 0, false, {
                { P::wreck, "9977997799779977", { 28, 30, 45 }, 55 } } },
            { "808 and bass", "808 Pump", 2, 0, 100, 0, 0, false, {
                { P::wreck, "6666666666666666", { 18, 15, 50 }, 50 }, { P::gate, "...9..9....9..9.", { 1, 55, 45 }, 80 } } },

            { "Fills and transitions", "Stutter Riser", 2, 0, 100, 150, 0, false, {
                { P::stutter, "4444555566669999", { 16, 0, 3 }, 100 }, { P::filter, "1122334455667788", { 60, 30, 0 }, 100 } } },
            { "Fills and transitions", "Filter Build", 2, 0, 100, 0, 0, false, {
                { P::filter, "9999999999999999", { 80, 40, 100 }, 100 }, { P::gate, "........33557799", { 2, 50, 10 }, 100 } } },
            { "Fills and transitions", "Power Down", 2, 0, 100, 0, 0, false, {
                { P::tape, "........99999999", { 100, 25, 0 }, 100 }, { P::filter, "........99999999", { -70, 20, 100 }, 100 }, { P::crush, "........34455667", { 5, 5, 0 }, 100 } } },
            { "Fills and transitions", "Dub Throw", 2, 0, 100, 0, 0, false, {
                { P::gate, ".............999", { 1, 5, 20 }, 100 }, { P::echo, "............9...", { 3, 70, 35 }, 75 } } },

            { "", "Empty", 2, 0, 100, 120, 0, false, {} },
        };
        return list;
    }
}
