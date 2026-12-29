#include "Ai.h"
#include <unordered_map>
#if PF_WITH_AI
 #include <onnxruntime_cxx_api.h>
#endif

namespace pf
{
struct Ai::Impl
{
    std::unordered_map<std::string, int> words;
   #if PF_WITH_AI
    Ort::Env env { ORT_LOGGING_LEVEL_ERROR, "PictureForge" };
    std::unique_ptr<Ort::Session> vision, text;
    static std::unique_ptr<Ort::Session> open (Ort::Env& env, const juce::File& f)
    {
        Ort::SessionOptions o;
        o.SetIntraOpNumThreads (juce::jlimit (1, 4, juce::SystemStats::getNumPhysicalCpus() - 1));
        o.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_ALL);
        o.AddConfigEntry ("session.intra_op.allow_spinning", "0");
       #if JUCE_WINDOWS
        return std::make_unique<Ort::Session> (env, f.getFullPathName().toWideCharPointer(), o);
       #else
        return std::make_unique<Ort::Session> (env, f.getFullPathName().toRawUTF8(), o);
       #endif
    }
    static Embedding run (Ort::Session& s, const std::vector<const char*>& names, const std::vector<Ort::Value>& in)
    {
        const char* out[] { "sens" };
        auto r = s.Run (Ort::RunOptions { nullptr }, names.data(), in.data(), in.size(), out, 1);
        const auto n = r[0].GetTensorTypeAndShapeInfo().GetElementCount();
        const float* d = r[0].GetTensorData<float>();
        Embedding e (d, d + n);
        normalise (e);
        return e;
    }
   #endif
};

Ai::Ai() : impl (std::make_unique<Impl>()) {}
Ai::~Ai() = default;

bool Ai::ready() const
{
   #if PF_WITH_AI
    return impl->vision != nullptr && impl->text != nullptr;
   #else
    return false;
   #endif
}

bool Ai::load (const juce::File& folder)
{
    const juce::ScopedLock sl (lock);
   #if PF_WITH_AI
    const auto v = folder.getChildFile ("images.onnx"), t = folder.getChildFile ("texte.onnx"), w = folder.getChildFile ("mots.txt");
    if (! v.existsAsFile() || ! t.existsAsFile() || ! w.existsAsFile())
    {
        problem = tr ("Le dossier IA manque à côté du programme");
        return false;
    }
    juce::MemoryBlock data;
    w.loadFileAsData (data);
    const std::string all (static_cast<const char*> (data.getData()), data.getSize());
    int id = 0;
    for (size_t a = 0; a < all.size();)
    {
        auto b = all.find ('\n', a);
        if (b == std::string::npos) b = all.size();
        auto word = all.substr (a, b - a);
        if (! word.empty() && word.back() == '\r') word.pop_back();
        impl->words[word] = id++;
        a = b + 1;
    }
    try
    {
        impl->vision = Impl::open (impl->env, v);
        impl->text = Impl::open (impl->env, t);
        problem.clear();
    }
    catch (const std::exception& e)
    {
        impl->vision.reset();
        impl->text.reset();
        problem = tr ("L'IA n'a pas pu démarrer : ") + e.what();
    }
   #else
    juce::ignoreUnused (folder);
    problem = tr ("Version sans IA");
   #endif
    return ready();
}

Embedding Ai::image (const juce::uint8* bgr, int w, int h, int stride)
{
   #if PF_WITH_AI
    if (! ready()) return {};
    constexpr int n = 224;
    static const float mean[3] { 0.48145466f, 0.4578275f, 0.40821073f }, dev[3] { 0.26862954f, 0.26130258f, 0.27577711f };
    std::vector<float> x (3 * n * n);
    // Carre central, reduit par moyenne de surface (propre et rapide)
    const float side = (float) juce::jmin (w, h), left = (w - side) / 2, top = (h - side) / 2, k = side / n;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i)
        {
            const int x0 = (int) (left + i * k), x1 = juce::jmin (w, juce::jmax (x0 + 1, (int) std::ceil (left + (i + 1) * k)));
            const int y0 = (int) (top + j * k), y1 = juce::jmin (h, juce::jmax (y0 + 1, (int) std::ceil (top + (j + 1) * k)));
            int s[3] { 0, 0, 0 };
            for (int yy = y0; yy < y1; ++yy)
                for (int xx = x0; xx < x1; ++xx)
                {
                    const auto* p = bgr + yy * stride + xx * 3;
                    s[0] += p[2]; s[1] += p[1]; s[2] += p[0];
                }
            const float inv = 1.0f / (255.0f * (float) ((x1 - x0) * (y1 - y0)));
            for (int c = 0; c < 3; ++c) x[(size_t) (c * n * n + j * n + i)] = (s[c] * inv - mean[c]) / dev[c];
        }
    try
    {
        auto mem = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
        const juce::int64 shape[] { 1, 3, n, n };
        std::vector<Ort::Value> in;
        in.push_back (Ort::Value::CreateTensor<float> (mem, x.data(), x.size(), reinterpret_cast<const int64_t*> (shape), 4));
        return Impl::run (*impl->vision, { "image" }, in);
    }
    catch (const std::exception&) { return {}; }
   #else
    juce::ignoreUnused (bgr, w, h, stride);
    return {};
   #endif
}

// Decoupage en morceaux de mots (WordPiece multilingue, majuscules et accents gardes)
std::vector<juce::int64> Ai::tokens (const juce::String& phrase) const
{
    std::vector<juce::int64> ids { 101 };
    juce::StringArray parts;
    juce::String current;
    auto flush = [&] { if (current.isNotEmpty()) parts.add (current); current.clear(); };
    for (auto c : phrase)
    {
        const bool punct = (c >= 33 && c <= 47) || (c >= 58 && c <= 64) || (c >= 91 && c <= 96) || (c >= 123 && c <= 126)
                           || c == 0xab || c == 0xbb || c == 0xa1 || c == 0xbf || c == 0xa7 || c == 0xb6 || c == 0xb7 || (c >= 0x2010 && c <= 0x2027) || (c >= 0x2030 && c <= 0x205e);
        if (juce::CharacterFunctions::isWhitespace (c) || c == 0xa0 || c == 0x202f || c < 32) flush();
        else if (punct) { flush(); parts.add (juce::String::charToString (c)); }
        else current += juce::String::charToString (c);
    }
    flush();
    for (auto& w : parts)
    {
        std::vector<juce::int64> pieces;
        int a = 0;
        const int n = w.length();
        while (a < n)
        {
            int b = n, found = -1;
            for (; b > a; --b)
            {
                const auto it = impl->words.find (((a > 0 ? "##" : "") + w.substring (a, b)).toStdString());
                if (it != impl->words.end()) { found = it->second; break; }
            }
            if (found < 0) { pieces = { 100 }; break; }
            pieces.push_back (found);
            a = b;
        }
        ids.insert (ids.end(), pieces.begin(), pieces.end());
        if (ids.size() > 120) break;
    }
    ids.push_back (102);
    return ids;
}

Embedding Ai::text (const juce::String& phrase)
{
   #if PF_WITH_AI
    const juce::ScopedLock sl (lock);
    if (! ready() || phrase.trim().isEmpty()) return {};
    const auto known = memory.find (phrase);
    if (known != memory.end()) return known->second;
    auto ids = tokens (phrase);
    std::vector<juce::int64> mask (ids.size(), 1);
    const int64_t shape[] { 1, (int64_t) ids.size() };
    try
    {
        auto mem = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
        std::vector<Ort::Value> in;
        in.push_back (Ort::Value::CreateTensor<int64_t> (mem, reinterpret_cast<int64_t*> (ids.data()), ids.size(), shape, 2));
        in.push_back (Ort::Value::CreateTensor<int64_t> (mem, reinterpret_cast<int64_t*> (mask.data()), mask.size(), shape, 2));
        auto e = Impl::run (*impl->text, { "mots", "masque" }, in);
        if (memory.size() > 2000) memory.clear();
        memory[phrase] = e;
        return e;
    }
    catch (const std::exception&) { return {}; }
   #else
    juce::ignoreUnused (phrase);
    return {};
   #endif
}
}
