#include "Music.h"

namespace pf
{
void measureBands (const juce::AudioBuffer<float>& a, double rate, Project& p)
{
    p.bass.clear(); p.treble.clear();
    const int n = a.getNumSamples(), cell = (int) (rate / fps);
    if (n < cell || a.getNumChannels() < 1) return;
    for (auto* out : { &p.bass, &p.treble })
    {
        juce::IIRFilter f, g;
        const auto k = out == &p.bass ? juce::IIRCoefficients::makeLowPass (rate, 140) : juce::IIRCoefficients::makeHighPass (rate, 5000);
        f.setCoefficients (k); g.setCoefficients (k);
        std::vector<float> chunk ((size_t) cell);
        for (int i = 0; i + cell <= n; i += cell)
        {
            for (int j = 0; j < cell; ++j) { float s = 0; for (int c = 0; c < a.getNumChannels(); ++c) s += a.getSample (c, i + j); chunk[(size_t) j] = s / (float) a.getNumChannels(); }
            f.processSamples (chunk.data(), cell); g.processSamples (chunk.data(), cell);
            double e = 0;
            for (auto v : chunk) e += v * v;
            out->push_back ((float) std::sqrt (e / cell));
        }
        auto order = *out;
        std::sort (order.begin(), order.end());
        const float top = juce::jmax (1.0e-5f, order[order.size() * 97 / 100]), floor = order[order.size() / 10];
        float held = 0;
        for (auto& v : *out)
        {   // monte tout de suite, redescend en douceur
            const float x = juce::jlimit (0.0f, 1.0f, (v - floor) / juce::jmax (top * 0.2f, top - floor));
            held = juce::jmax (x, held * 0.72f);
            v = held;
        }
    }
}

bool readAudio (const juce::File& file, juce::AudioBuffer<float>& out, juce::String& error)
{
    Proc p;
    if (! p.start ({ ffmpegFile().getFullPathName(), "-hide_banner", "-nostdin", "-loglevel", "error", "-i", file.getFullPathName(), "-vn", "-ac", "2", "-ar", "44100", "-f", "f32le", "-" }, Proc::read))
    {
        error = tr ("FFmpeg est introuvable (dossier Outils)");
        return false;
    }
    juce::MemoryOutputStream m;
    std::vector<char> buf (1 << 18);
    for (int n; (n = p.readSome (buf.data(), (int) buf.size())) > 0;) m.write (buf.data(), (size_t) n);
    p.wait();
    const int n = (int) (m.getDataSize() / 8);
    if (n < 44100) { error = tr ("ce fichier ne contient pas de son lisible"); return false; }
    out.setSize (2, n);
    const auto* d = static_cast<const float*> (m.getData());
    for (int c = 0; c < 2; ++c)
    {
        auto* w = out.getWritePointer (c);
        for (int i = 0; i < n; ++i) w[i] = d[i * 2 + c];
    }
    return true;
}

namespace
{
constexpr int hop = 512, order = 11;                       // une mesure toutes les 11,6 ms
constexpr double rate = 44100.0 / hop;

struct Features
{
    std::vector<float> low, flux, lowFlux, loud;
    std::vector<std::array<float, 8>> bands;
};

Features features (const juce::AudioBuffer<float>& a)
{
    constexpr int size = 1 << order;
    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> window ((size_t) size, juce::dsp::WindowingFunction<float>::hann);
    const int frames = juce::jmax (1, (a.getNumSamples() - size) / hop);
    Features f;
    std::vector<float> x ((size_t) size * 2), last ((size_t) size / 2, 0.0f);
    const float edges[9] { 30, 110, 250, 500, 1000, 2200, 4500, 9000, 16000 };
    const auto *l = a.getReadPointer (0), *r = a.getReadPointer (juce::jmin (1, a.getNumChannels() - 1));
    for (int k = 0; k < frames; ++k)
    {
        for (int i = 0; i < size; ++i) x[(size_t) i] = 0.5f * (l[k * hop + i] + r[k * hop + i]);
        std::fill (x.begin() + size, x.end(), 0.0f);
        window.multiplyWithWindowingTable (x.data(), (size_t) size);
        fft.performFrequencyOnlyForwardTransform (x.data(), true);
        std::array<float, 8> e {};
        float flux = 0, lowFlux = 0, total = 0;
        int band = 0;
        for (int b = 1; b < size / 2; ++b)
        {
            const float hz = (float) b * 44100.0f / size;
            const float m = std::log1p (x[(size_t) b] * 0.6f);
            const float up = juce::jmax (0.0f, m - last[(size_t) b]);
            last[(size_t) b] = m;
            flux += up;
            if (hz > 30 && hz < 125) lowFlux += up;
            while (band < 7 && hz >= edges[band + 1]) ++band;
            if (hz >= edges[0] && hz < edges[8]) { e[(size_t) band] += x[(size_t) b] * x[(size_t) b]; total += x[(size_t) b] * x[(size_t) b]; }
        }
        f.low.push_back (e[0]);
        f.flux.push_back (flux);
        f.lowFlux.push_back (lowFlux);
        f.loud.push_back (total);
        f.bands.push_back (e);
    }
    return f;
}

// Enleve la moyenne locale : il ne reste que les attaques
std::vector<float> attacks (const std::vector<float>& v, int radius)
{
    std::vector<double> sum (v.size() + 1, 0.0);
    for (size_t i = 0; i < v.size(); ++i) sum[i + 1] = sum[i] + v[i];
    std::vector<float> o (v.size());
    double energy = 0;
    for (int i = 0; i < (int) v.size(); ++i)
    {
        const int a = juce::jmax (0, i - radius), b = juce::jmin ((int) v.size(), i + radius + 1);
        o[(size_t) i] = juce::jmax (0.0f, v[(size_t) i] - (float) ((sum[(size_t) b] - sum[(size_t) a]) / (b - a)));
        energy += o[(size_t) i] * o[(size_t) i];
    }
    const float k = energy > 0 ? (float) (1.0 / std::sqrt (energy / (double) v.size())) : 0.0f;
    for (auto& x : o) x = juce::jmin (6.0f, x * k);
    return o;
}

float at (const std::vector<float>& v, double i)
{
    const int a = (int) std::floor (i);
    if (a < 0 || a + 1 >= (int) v.size()) return 0;
    const float t = (float) (i - a);
    return v[(size_t) a] * (1 - t) + v[(size_t) a + 1] * t;
}

// Accord d'une grille reguliere avec les attaques ; rend la meilleure phase
float gridScore (const std::vector<float>& o, double period, double& phase)
{
    const int steps = juce::jmax (8, (int) std::ceil (period));
    float best = -1;
    for (int s = 0; s < steps; ++s)
    {
        const double p = period * s / steps;
        float sum = 0;
        int n = 0;
        for (double x = p; x < (double) o.size(); x += period, ++n) sum += at (o, x);
        sum /= (float) juce::jmax (1, n);
        if (sum > best) { best = sum; phase = p; }
    }
    return best;
}

void findTempo (const std::vector<float>& o, double& bpm, double& first)
{
    // 1. periode grossiere par auto-ressemblance
    double bestBpm = 120;
    float best = -1;
    for (double b = 70; b < 190; b += 0.5)
    {
        const double p = rate * 60.0 / b;
        double s = 0;
        for (int mult : { 1, 2, 4 })
        {
            double q = 0;
            int n = 0;
            for (size_t i = 0; i + (size_t) (p * mult) + 2 < o.size(); i += 2, ++n) q += o[i] * at (o, (double) i + p * mult);
            s += q / juce::jmax (1, n);
        }
        const float prior = (float) std::exp (-0.5 * std::pow (std::log2 (b / 128.0) / 0.55, 2.0));   // autour de 128, sans l'imposer
        const float v = (float) s * (0.35f + 0.65f * prior);
        if (v > best) { best = v; bestBpm = b; }
    }
    // 2. reglage fin sur tout le morceau
    double phase = 0, bb = bestBpm, pp = 0;
    float top = -1;
    auto refine = [&] (double centre, double width, double step)
    {
        for (double b = centre - width; b <= centre + width + 1e-9; b += step)
        {
            const float v = gridScore (o, rate * 60.0 / b, phase);
            if (v > top) { top = v; bb = b; pp = phase; }
        }
    };
    refine (bestBpm, 1.0, 0.1);
    top = -1;
    refine (bb, 0.1, 0.01);
    if (std::abs (bb - std::round (bb)) < 0.035)
    {   // les morceaux faits sur ordinateur ont presque toujours un tempo rond
        const double whole = std::round (bb);
        const float v = gridScore (o, rate * 60.0 / whole, phase);
        if (v > top * 0.94f) { bb = whole; pp = phase; }
    }
    bpm = bb;
    first = pp / rate;
}
}

static int chooseType (int i, int n, float energy, float before, float kick, float topEnergy, bool rising)
{
    if (i == 0 && (energy < topEnergy * 0.8f || kick < 0.3f)) return bIntro;
    if (i == n - 1 && n > 2 && (energy < topEnergy * 0.85f || kick < 0.3f)) return bEnd;
    if (rising) return bRise;
    if ((kick < 0.25f && energy < topEnergy * 0.8f) || (kick < 0.6f && energy < topEnergy * 0.3f)) return bBreak;       // un break, c'est d'abord le pied qui s'en va
    if (energy > topEnergy * 0.86f) return before < topEnergy * 0.45f && i > 1 ? bDrop : bChorus;
    return bVerse;
}

void analyseMusic (const juce::AudioBuffer<float>& a, double sampleRate, Project& p)
{
    juce::ignoreUnused (sampleRate);
    p.duration = a.getNumSamples() / 44100.0;
    measureBands (a, 44100, p);
    p.wave.clear();
    const int cell = 44100 / 50;
    for (int i = 0; i + cell <= a.getNumSamples(); i += cell)
        p.wave.push_back (juce::jmin (1.0f, juce::jmax (a.getMagnitude (0, i, cell), a.getMagnitude (1, i, cell))));

    const auto f = features (a);
    const auto on = attacks (f.flux, 12), lowOn = attacks (f.lowFlux, 14);
    std::vector<float> mix (on.size());
    for (size_t i = 0; i < mix.size(); ++i) mix[i] = 0.4f * on[i] + 0.6f * lowOn[i];
    findTempo (mix, p.bpm, p.firstBeat);
    constexpr double late = 1024.0 / 44100.0;              // milieu de la fenetre d'analyse
    // Kicks : attaques graves franches, avec assez de grave derriere
    p.kicks.clear();
    auto sorted = f.low;
    std::nth_element (sorted.begin(), sorted.begin() + (long) (sorted.size() * 95 / 100), sorted.end());
    const float loudLow = sorted[sorted.size() * 95 / 100];
    for (int i = 2; i + 3 < (int) lowOn.size(); ++i)
    {
        const float v = lowOn[(size_t) i];
        if (v < 1.1f || v < lowOn[(size_t) i - 1] || v <= lowOn[(size_t) i + 1]) continue;
        const float e = juce::jmax (f.low[(size_t) i], f.low[(size_t) i + 1], f.low[(size_t) i + 2]);
        if (e < loudLow * 0.12f) continue;
        const double t = i / rate + late;
        if (! p.kicks.empty() && t - p.kicks.back() < 0.13) continue;
        p.kicks.push_back (t);
    }
    // La grille est posee sur les kicks quand ils tombent dessus (le pied fait foi)
    const double beat = 60.0 / p.bpm;
    p.firstBeat = std::fmod (p.firstBeat + late, beat);
    {
        std::vector<double> gaps;
        for (auto k : p.kicks)
        {
            double d = std::fmod (k - p.firstBeat, beat);
            if (d > beat / 2) d -= beat;
            if (d < -beat / 2) d += beat;
            if (std::abs (d) < beat * 0.2) gaps.push_back (d);
        }
        if (gaps.size() > 8)
        {
            std::nth_element (gaps.begin(), gaps.begin() + (long) gaps.size() / 2, gaps.end());
            p.firstBeat += gaps[gaps.size() / 2];
        }
        while (p.firstBeat < 0) p.firstBeat += beat;
        while (p.firstBeat >= beat) p.firstBeat -= beat;
    }

    // Portrait de chaque temps, puis de chaque mesure
    const int beats = juce::jmax (1, (int) ((p.duration - p.firstBeat) / beat));
    std::vector<std::array<float, 10>> look ((size_t) beats);
    for (int b = 0; b < beats; ++b)
    {
        const int i0 = juce::jmax (0, (int) ((p.firstBeat + b * beat - late) * rate)), i1 = juce::jmin ((int) f.loud.size(), (int) ((p.firstBeat + (b + 1) * beat - late) * rate));
        auto& q = look[(size_t) b];
        q.fill (0);
        for (int i = i0; i < i1; ++i)
        {
            for (size_t k = 0; k < 8; ++k) q[k] += f.bands[(size_t) i][k];
            q[8] += on[(size_t) i];
        }
        for (size_t k = 0; k < 9; ++k) q[k] /= (float) juce::jmax (1, i1 - i0);
        for (size_t k = 0; k < 8; ++k) q[k] = std::log10 (q[k] + 1e-3f);
        for (auto t : p.kicks) if (t >= p.firstBeat + b * beat - 0.05 && t < p.firstBeat + (b + 1) * beat - 0.05) { q[9] = 1; break; }
    }
    // mise a l'echelle de chaque colonne
    for (size_t k = 0; k < 10; ++k)
    {
        double m = 0, v = 0;
        for (auto& q : look) m += q[k];
        m /= beats;
        for (auto& q : look) v += (q[k] - m) * (q[k] - m);
        const float d = (float) std::sqrt (v / beats) + 0.05f;
        for (auto& q : look) q[k] = (q[k] - (float) m) / d;
    }
    // Nouveaute : 8 temps avant contre 8 temps apres
    auto change = [&] (int b, int w)
    {
        if (b < 2 || b > beats - 2) return 0.0f;
        std::array<float, 10> l {}, r {};
        int nl = 0, nr = 0;
        for (int i = juce::jmax (0, b - w); i < b; ++i, ++nl) for (size_t k = 0; k < 10; ++k) l[k] += look[(size_t) i][k];
        for (int i = b; i < juce::jmin (beats, b + w); ++i, ++nr) for (size_t k = 0; k < 10; ++k) r[k] += look[(size_t) i][k];
        float s = 0;
        for (size_t k = 0; k < 10; ++k) { const float d = l[k] / (float) nl - r[k] / (float) nr; s += d * d; }
        return std::sqrt (s / 10.0f);
    };
    std::vector<float> nov ((size_t) beats, 0.0f);
    for (int b = 0; b < beats; ++b) nov[(size_t) b] = change (b, 16) * 0.6f + change (b, 8) * 0.4f;
    // Debut de mesure : la position, sur 4, qui recoit les plus gros changements
    float phaseScore[4] {};
    for (int b = 1; b + 1 < beats; ++b)
        if (nov[(size_t) b] >= nov[(size_t) b - 1] && nov[(size_t) b] > nov[(size_t) b + 1]) phaseScore[b % 4] += nov[(size_t) b] * nov[(size_t) b] * nov[(size_t) b];
    p.barPhase = (int) (std::max_element (phaseScore, phaseScore + 4) - phaseScore);

    struct Peak { int b; float v; };
    std::vector<Peak> peaks;
    for (int b = p.barPhase; b < beats; b += 4)
    {
        float v = 0;
        for (int k = -1; k <= 1; ++k) if (b + k >= 0 && b + k < beats) v = juce::jmax (v, nov[(size_t) (b + k)]);
        peaks.push_back ({ b, v });
    }
    std::sort (peaks.begin(), peaks.end(), [] (auto& x, auto& y) { return x.v > y.v; });
    std::vector<int> bounds { 0, beats };
    const int minBeats = juce::jmax (8, (int) (6.0 / beat) / 4 * 4);
    const int most = juce::jlimit (3, 18, 2 + (int) (p.duration / 10.0));
    const float strongest = peaks.empty() ? 0 : peaks.front().v;
    for (auto& k : peaks)
    {
        if ((int) bounds.size() > most || k.v < juce::jmax (0.42f, strongest * 0.33f)) break;
        if (std::any_of (bounds.begin(), bounds.end(), [&] (int o) { return std::abs (o - k.b) < minBeats; })) continue;
        bounds.push_back (k.b);
    }
    std::sort (bounds.begin(), bounds.end());

    // Nom et intensite de chaque bloc
    const int n = (int) bounds.size() - 1;
    std::vector<float> energy ((size_t) n), kick ((size_t) n), slope ((size_t) n);
    std::array<double, 8> full {};
    for (size_t q = 0; q < 8; ++q)
    {
        std::vector<float> v;
        for (size_t i = 0; i < f.bands.size(); i += 4) v.push_back (std::sqrt (f.bands[i][q]));
        std::nth_element (v.begin(), v.begin() + (long) (v.size() * 9 / 10), v.end());
        full[q] = v[v.size() * 9 / 10] + 1e-3;
    }
    for (int i = 0; i < n; ++i)
    {
        const int i0 = juce::jmax (0, (int) ((p.firstBeat + bounds[(size_t) i] * beat) * rate)), i1 = juce::jmin ((int) f.loud.size(), (int) ((p.firstBeat + bounds[(size_t) i + 1] * beat) * rate));
        double e = 0, h1 = 0, h2 = 0;
        for (int k = i0; k < i1; ++k)
        {
            double v = on[(size_t) k] * 0.05;                 // chaque registre compte autant : un refrain est plein partout, pas seulement dans le grave
            for (size_t q = 0; q < 8; ++q) v += std::sqrt (f.bands[(size_t) k][q]) / full[q];
            e += v;
            (k < (i0 + i1) / 2 ? h1 : h2) += std::sqrt (f.loud[(size_t) k]) + f.flux[(size_t) k] * 0.05;
        }
        energy[(size_t) i] = (float) (e / juce::jmax (1, i1 - i0));
        slope[(size_t) i] = (float) (h2 / juce::jmax (1e-6, h1));
        const double t0 = p.firstBeat + bounds[(size_t) i] * beat, t1 = p.firstBeat + bounds[(size_t) i + 1] * beat;
        int c = 0;
        for (auto t : p.kicks) c += t >= t0 - 0.05 && t < t1 - 0.05;
        kick[(size_t) i] = (float) c / (float) juce::jmax (1, bounds[(size_t) i + 1] - bounds[(size_t) i]);
    }
    const float top = *std::max_element (energy.begin(), energy.end());
    p.blocks.clear();
    for (int i = 0; i < n; ++i)
    {
        Block b;
        b.t0 = i == 0 ? 0.0 : p.firstBeat + bounds[(size_t) i] * beat;
        b.t1 = i == n - 1 ? p.duration : p.firstBeat + bounds[(size_t) i + 1] * beat;
        const auto k = (size_t) i;
        const bool rising = i > 0 && i + 1 < n && slope[k] > 1.35f && energy[k + 1] > energy[k] * 1.15f && b.t1 - b.t0 < 40;
        b.type = chooseType (i, n, energy[k], i > 0 ? energy[k - 1] : 0, kick[k], top, rising);
        b.intensity = juce::jlimit (0.05f, 1.0f, std::pow (energy[k] / juce::jmax (1e-6f, top), 0.6f) * (0.75f + 0.25f * juce::jmin (1.0f, kick[k])));
        p.blocks.push_back (b);
    }
}

void rebuildGrid (Project& p, double bpm)
{
    p.bpm = juce::jlimit (30.0, 300.0, bpm);
    const double beat = p.beatLength();
    // meilleure phase pour ce tempo, d'apres les kicks
    double best = -1, phase = p.firstBeat;
    for (int s = 0; s < 64 && ! p.kicks.empty(); ++s)
    {
        const double q = beat * s / 64;
        double sum = 0;
        for (auto k : p.kicks)
        {
            double d = std::fmod (k - q + beat * 1000, beat);
            d = juce::jmin (d, beat - d);
            sum += std::exp (-d * d / 0.0008);
        }
        if (sum > best) { best = sum; phase = q; }
    }
    p.firstBeat = phase;
    for (size_t i = 1; i < p.blocks.size(); ++i) p.blocks[i].t0 = p.blocks[i - 1].t1 = p.snapToBeat (p.blocks[i].t0);
}
}
