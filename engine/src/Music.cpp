#include "pt/Music.h"

namespace pt
{
Triad triadOn (int scale, int degree, int keyRoot)
{
    const Scale& s = kScales[scale];
    return { (keyRoot + s.step[degree % s.size]) % 12,
             (keyRoot + s.step[(degree + 2) % s.size]) % 12,
             (keyRoot + s.step[(degree + 4) % s.size]) % 12 };
}

int dominantDegree (int scale)
{
    const Scale& s = kScales[scale];
    int best = 0;
    for (int d = 1; d < s.size; ++d)
    {
        const int here = s.step[d] > 7 ? s.step[d] - 7 : 7 - s.step[d], there = s.step[best] > 7 ? s.step[best] - 7 : 7 - s.step[best];
        if (here < there) best = d;
    }
    return best;
}

int shifted (int pitch, int octaves)
{
    int p = pitch + 12 * octaves;
    while (p > 127) p -= 12;
    while (p < 0) p += 12;
    return p;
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
