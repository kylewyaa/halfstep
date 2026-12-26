// Runs the detector on raw mono float files: detect <rate> <seconds or 0> file...
#include "../Source/Analyser.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include <algorithm>

int main (int argc, char** argv)
{
    const char* names[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    const double rate = std::atof (argv[1]), limit = std::atof (argv[2]);
    for (int i = 3; i < argc; ++i)
    {
        std::ifstream f (argv[i], std::ios::binary);
        std::vector<char> bytes ((std::istreambuf_iterator<char> (f)), {});
        auto* x = reinterpret_cast<const float*> (bytes.data());
        size_t n = bytes.size() / 4;
        if (limit > 0) n = std::min (n, (size_t) (limit * rate));

        Analyser a;
        a.prepare (rate, limit > 0 ? 60.0f : 0.0f);
        for (size_t p = 0; p < n; p += 512) a.push (x + p, (int) std::min<size_t> (512, n - p));
        const auto r = a.analyse();
        auto name = [&] (Analyser::Key k) { return k.tonic < 0 ? std::string ("-") : names[k.tonic] + std::string (k.minor ? " minor" : " major"); };
        std::printf ("%s\t%s\t%s\t%d\t%.2f\t%.1f\t%d\t%.2f\n", argv[i], name (r.key).c_str(), name (r.runnerUp).c_str(),
                     (int) r.keyIsClose, r.bpm, r.cents, (int) r.tuningKnown, r.focus);
    }
}
