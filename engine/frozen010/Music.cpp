#include "pt010/Music.h"

namespace pt010
{
Triad triadOn (int scale, int degree, int keyRoot)
{
    const Scale& s = kScales[scale];
    return { (keyRoot + s.step[degree % s.size]) % 12,
             (keyRoot + s.step[(degree + 2) % s.size]) % 12,
             (keyRoot + s.step[(degree + 4) % s.size]) % 12 };
}

Quality qualityOf (const Triad& t)
{
    const int third = (t.third - t.root + 12) % 12, fifth = (t.fifth - t.root + 12) % 12;
    if (third == 4 && fifth == 7) return Quality::Major;
    if (third == 3 && fifth == 7) return Quality::Minor;
    if (third == 3 && fifth == 6) return Quality::Diminished;
    if (third == 4 && fifth == 8) return Quality::Augmented;
    return Quality::Other;
}
}
