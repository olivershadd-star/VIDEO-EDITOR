#include "Ai.h"
#include "Card.h"
#include <mutex>
#include <unordered_map>
#if PF_WITH_AI
 #if JUCE_WINDOWS && PF_WITH_CARD
  #ifndef NOMINMAX
   #define NOMINMAX
  #endif
  #include <d3d12.h>
  #include <dxgi1_6.h>
  #include <wrl/client.h>
  #include <DirectML.h>
  #include <dml_provider_factory.h>
  #pragma comment (lib, "d3d12.lib")
  #pragma comment (lib, "dxgi.lib")
 #endif
 #include <onnxruntime_cxx_api.h>
#endif

namespace pf
{
static const char* netFile (int n)
{
    static const char* names[] { "images.onnx", "texte.onnx", "visages.onnx", "detourage.onnx", "personnes.onnx", "detourage_fin.onnx", "coupes.onnx" };
    return names[n];
}
static int taskOf (int net)
{
    static const int t[] { Card::tSort, -1, Card::tFaces, -1, Card::tPeople, Card::tFine, Card::tCuts };
    return t[net];
}

#if PF_WITH_AI && JUCE_WINDOWS && PF_WITH_CARD
// La carte, vue par DirectX 12 : marche avec toutes les marques
struct Dx
{
    Microsoft::WRL::ComPtr<ID3D12Device> device;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue;
    Microsoft::WRL::ComPtr<IDMLDevice> dml;
    juce::String error;
    static Dx& get() { static Dx d; return d; }
    Dx()
    {
        using Microsoft::WRL::ComPtr;
        ComPtr<IDXGIFactory6> factory;
        ComPtr<IDXGIAdapter1> adapter;
        if (FAILED (CreateDXGIFactory1 (IID_PPV_ARGS (&factory)))) { error = "DirectX 12 absent"; return; }
        if (juce::SystemStats::getEnvironmentVariable ("PICTUREFORGE_CARTE", {}) == "logicielle") factory->EnumWarpAdapter (IID_PPV_ARGS (&adapter));
        else
            for (UINT i = 0; factory->EnumAdapterByGpuPreference (i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS (&adapter)) != DXGI_ERROR_NOT_FOUND; ++i, adapter.Reset())
            {
                DXGI_ADAPTER_DESC1 d {};
                if (SUCCEEDED (adapter->GetDesc1 (&d)) && (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0) break;
            }
        if (adapter == nullptr) { error = "pas de carte"; return; }
        if (FAILED (D3D12CreateDevice (adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS (&device)))) { error = tr ("DirectX 12 refusé par la carte"); return; }
        D3D12_COMMAND_QUEUE_DESC q {};
        q.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;
        q.Flags = D3D12_COMMAND_QUEUE_FLAG_DISABLE_GPU_TIMEOUT;
        if (FAILED (device->CreateCommandQueue (&q, IID_PPV_ARGS (&queue)))) { q.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE; if (FAILED (device->CreateCommandQueue (&q, IID_PPV_ARGS (&queue)))) { error = "file de travail DirectX"; return; } }
        // DirectML.dll est livre a cote du programme
        const auto lib = LoadLibraryW (appFolder().getChildFile ("DirectML.dll").getFullPathName().toWideCharPointer());
        using Make = HRESULT (WINAPI*) (ID3D12Device*, DML_CREATE_DEVICE_FLAGS, DML_FEATURE_LEVEL, REFIID, void**);
        const auto make = lib ? reinterpret_cast<Make> (GetProcAddress (lib, "DMLCreateDevice1")) : nullptr;
        if (make == nullptr) { error = "DirectML.dll absent"; return; }
        if (FAILED (make (device.Get(), DML_CREATE_DEVICE_FLAG_NONE, DML_FEATURE_LEVEL_5_0, IID_PPV_ARGS (&dml)))) error = tr ("DirectML refusé par la carte");
    }
};
#endif

struct Ai::Impl
{
    std::unordered_map<std::string, int> words;
   #if PF_WITH_AI
    Ort::Env env { ORT_LOGGING_LEVEL_ERROR, "PictureForge" };
    struct Loaded { std::unique_ptr<Ort::Session> s; bool card = false; std::mutex one; };
    std::shared_ptr<Loaded> nets[numNets];
    std::mutex door, opening[numNets];

    static std::unique_ptr<Ort::Session> open (Ort::Env& env, const juce::File& f, bool onCard)
    {
        Ort::SessionOptions o;
        o.SetIntraOpNumThreads (juce::jlimit (1, 4, juce::SystemStats::getNumPhysicalCpus() - 1));
        o.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_ALL);
        o.AddConfigEntry ("session.intra_op.allow_spinning", "0");
        if (f.getFileName() == netFile (nFine)) { o.DisableCpuMemArena(); o.DisableMemPattern(); }        // gros modele : rend la memoire apres chaque image
        if (onCard && ! Card::get().rehearsing())
        {
           #if JUCE_WINDOWS && PF_WITH_CARD
            auto& dx = Dx::get();
            if (dx.error.isNotEmpty()) throw std::runtime_error (dx.error.toStdString());
            o.DisableMemPattern();
            o.SetExecutionMode (ORT_SEQUENTIAL);
            const OrtDmlApi* api = nullptr;
            Ort::ThrowOnError (Ort::GetApi().GetExecutionProviderApi ("DML", ORT_API_VERSION, reinterpret_cast<const void**> (&api)));
            Ort::ThrowOnError (api->SessionOptionsAppendExecutionProvider_DML1 (o, dx.dml.Get(), dx.queue.Get()));
           #else
            throw std::runtime_error ("pas de carte sur ce systeme");
           #endif
        }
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
    static Ort::MemoryInfo memory() { return Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault); }
    static Ort::Value tensor (std::vector<float>& x, std::initializer_list<int64_t> shape) { return Ort::Value::CreateTensor<float> (memory(), x.data(), x.size(), shape.begin(), shape.size()); }

    std::shared_ptr<Loaded> get (int n, const juce::File& folder, juce::String* why = nullptr)
    {
        { std::lock_guard<std::mutex> l (door); if (nets[n]) return nets[n]; }
        std::lock_guard<std::mutex> l (opening[n]);
        { std::lock_guard<std::mutex> q (door); if (nets[n]) return nets[n]; }
        const auto f = folder.getChildFile (netFile (n));
        if (! f.existsAsFile()) return nullptr;
        for (bool onCard : { taskOf (n) >= 0 && Card::get().on (taskOf (n)), false })
        {
            try
            {
                auto z = std::make_shared<Loaded>();
                z->s = open (env, f, onCard);
                z->card = onCard;
                std::lock_guard<std::mutex> q (door);
                return nets[n] = z;
            }
            catch (const std::exception& e)
            {
                if (why) *why = e.what();
                if (! onCard) break;
                Card::get().failed (taskOf (n), e.what());
                if (Card::get().where (taskOf (n)) == Card::off) break;
            }
        }
        return nullptr;
    }
    // Se sert d'un modele. Si la carte lache, on recommence sur le processeur : rien n'est perdu
    template <class F> bool use (int n, const juce::File& folder, F&& work)
    {
        for (int turn = 0; turn < 2; ++turn)
        {
            const auto net = get (n, folder);
            if (net == nullptr) return false;
            try
            {
                std::unique_lock<std::mutex> l (net->one, std::defer_lock);
                if (net->card) l.lock();                    // la carte ne fait qu'une chose a la fois par modele
                work (*net->s);
                return true;
            }
            catch (const std::exception& e)
            {
                if (! net->card) return false;
                Card::get().failed (taskOf (n), e.what());
                std::lock_guard<std::mutex> l (door);
                if (nets[n] == net) nets[n] = nullptr;
                if (Card::get().where (taskOf (n)) == Card::off) return false;
            }
        }
        return false;
    }
    bool opened (int n) { std::lock_guard<std::mutex> l (door); return nets[n] != nullptr; }
    void forget (int n) { std::lock_guard<std::mutex> l (door); nets[n] = nullptr; }
   #endif
};

Ai::Ai() : impl (std::make_unique<Impl>()) {}
Ai::~Ai() = default;

bool Ai::ready() const
{
   #if PF_WITH_AI
    return impl->opened (nVision) && impl->opened (nText);
   #else
    return false;
   #endif
}
bool Ai::folderHas (int n) const { return PF_WITH_AI != 0 && folder != juce::File() && folder.getChildFile (netFile (n)).existsAsFile(); }
bool Ai::has (int n) const
{
   #if PF_WITH_AI
    return folderHas (n) && (taskOf (n) < 0 || Card::get().where (taskOf (n)) != Card::off);
   #else
    juce::ignoreUnused (n);
    return false;
   #endif
}
void Ai::arrange()
{
   #if PF_WITH_AI
    for (int n = 0; n < numNets; ++n)
    {
        std::shared_ptr<Impl::Loaded> z;
        { std::lock_guard<std::mutex> l (impl->door); z = impl->nets[n]; }
        if (z == nullptr || taskOf (n) < 0 || z->card == Card::get().on (taskOf (n))) continue;
        if (Card::get().where (taskOf (n)) == Card::off) { impl->forget (n); continue; }
        // le nouveau est ouvert avant de lacher l'ancien : ceux qui travaillent ne voient rien
        try
        {
            auto q = std::make_shared<Impl::Loaded>();
            q->card = Card::get().on (taskOf (n));
            q->s = Impl::open (impl->env, folder.getChildFile (netFile (n)), q->card);
            std::lock_guard<std::mutex> l (impl->door);
            impl->nets[n] = q;
        }
        catch (const std::exception& e) { if (Card::get().on (taskOf (n))) Card::get().failed (taskOf (n), e.what()); }
    }
   #endif
}

bool Ai::load (const juce::File& where)
{
    const juce::ScopedLock sl (lock);
    folder = where;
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
    juce::String why;
    if (impl->get (nVision, folder, &why) && impl->get (nText, folder, &why)) problem.clear();
    else
    {
        impl->forget (nVision); impl->forget (nText);
        problem = tr ("L'IA n'a pas pu démarrer : ") + why;
    }
   #else
    problem = tr ("Version sans IA");
   #endif
    return ready();
}

bool Ai::seesFaces() const
{
   #if PF_WITH_AI
    return impl->opened (nFace);
   #else
    return false;
   #endif
}
bool Ai::cuts() const
{
   #if PF_WITH_AI
    return impl->opened (nCut);
   #else
    return false;
   #endif
}
bool Ai::loadEyes (const juce::File& where)
{
    const juce::ScopedLock sl (lock);
    folder = where;
   #if PF_WITH_AI
    impl->get (nFace, folder);
    impl->get (nCut, folder);
   #endif
    return seesFaces() || cuts();
}

#if PF_WITH_AI
// Image reduite (ou agrandie) en nombres separes par couleur ; order : quelle couleur dans quel plan
static void spread (const juce::uint8* bgr, int w, int h, int stride, int tw, int th, int rowLength, std::vector<float>& x, size_t plane, const int* order, float gain, const float* mean, const float* dev)
{
    for (int j = 0; j < th; ++j)
    {
        const float fy = juce::jlimit (0.0f, (float) h - 1, ((float) j + .5f) * (float) h / (float) th - .5f);
        const int y0 = (int) fy, y1 = juce::jmin (h - 1, y0 + 1);
        for (int i = 0; i < tw; ++i)
        {
            const float fx = juce::jlimit (0.0f, (float) w - 1, ((float) i + .5f) * (float) w / (float) tw - .5f);
            const int x0 = (int) fx, x1 = juce::jmin (w - 1, x0 + 1);
            const float u = fx - (float) x0, v = fy - (float) y0;
            for (int c = 0; c < 3; ++c)
            {
                const int k = order[c];
                const float a = bgr[y0 * stride + x0 * 3 + k] * (1 - u) + bgr[y0 * stride + x1 * 3 + k] * u, b = bgr[y1 * stride + x0 * 3 + k] * (1 - u) + bgr[y1 * stride + x1 * 3 + k] * u;
                x[(size_t) c * plane + (size_t) (j * rowLength + i)] = ((a * (1 - v) + b * v) * gain - mean[c]) / dev[c];
            }
        }
    }
}
#endif

// Visages : YuNet
std::vector<Ai::Face> Ai::faces (const juce::uint8* bgr, int w, int h, int stride)
{
    std::vector<Face> found;
   #if PF_WITH_AI
    if (! seesFaces() || w < 8 || h < 8) return found;
    const bool ok = impl->use (nFace, folder, [&] (Ort::Session& s)
    {
        found.clear();
        auto shape = s.GetInputTypeInfo (0).GetTensorTypeAndShapeInfo().GetShape();
        const int H = shape.size() == 4 && shape[2] > 0 ? (int) shape[2] : 640, W = shape.size() == 4 && shape[3] > 0 ? (int) shape[3] : 640;
        const float k = juce::jmin ((float) W / (float) w, (float) H / (float) h);
        const int tw = juce::jmin (W, (int) ((float) w * k)), th = juce::jmin (H, (int) ((float) h * k));
        std::vector<float> x ((size_t) (3 * W * H), 0.0f);
        static const int order[3] { 0, 1, 2 };
        static const float zero[3] {}, one[3] { 1, 1, 1 };
        spread (bgr, w, h, stride, tw, th, W, x, (size_t) (W * H), order, 1.0f, zero, one);
        const int64_t dims[] { 1, 3, H, W };
        auto mem = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
        auto in = Ort::Value::CreateTensor<float> (mem, x.data(), x.size(), dims, 4);
        Ort::AllocatorWithDefaultOptions al;
        const auto name = s.GetInputNameAllocated (0, al);
        const char* inName[] { name.get() };
        static const char* outs[] { "cls_8", "cls_16", "cls_32", "obj_8", "obj_16", "obj_32", "bbox_8", "bbox_16", "bbox_32" };
        auto r = s.Run (Ort::RunOptions { nullptr }, inName, &in, 1, outs, 9);
        for (int level = 0; level < 3; ++level)
        {
            const int step = 8 << level, cols = W / step, rows = H / step;
            const auto *c = r[(size_t) level].GetTensorData<float>(), *o = r[(size_t) level + 3].GetTensorData<float>(), *b = r[(size_t) level + 6].GetTensorData<float>();
            if (r[(size_t) level].GetTensorTypeAndShapeInfo().GetElementCount() < (size_t) (cols * rows)) continue;
            for (int i = 0; i < cols * rows; ++i)
            {
                const float score = std::sqrt (juce::jlimit (0.0f, 1.0f, c[i]) * juce::jlimit (0.0f, 1.0f, o[i]));
                if (score < .72f) continue;
                found.push_back ({ ((float) (i % cols) + b[i * 4]) * (float) step / (float) tw, ((float) (i / cols) + b[i * 4 + 1]) * (float) step / (float) th,
                                   std::exp (b[i * 4 + 2]) * (float) step / (float) tw, std::exp (b[i * 4 + 3]) * (float) step / (float) th, score });
            }
        }
        // un visage repere plusieurs fois ne compte qu'une fois
        std::sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.score > b.score; });
        std::vector<Face> keep;
        for (auto& f : found) if (std::none_of (keep.begin(), keep.end(), [&] (auto& q) { return std::abs (q.x - f.x) < (q.w + f.w) * .3f && std::abs (q.y - f.y) < (q.h + f.h) * .3f; })) keep.push_back (f);
        found = std::move (keep);
    });
    if (! ok) found.clear();
   #else
    juce::ignoreUnused (bgr, w, h, stride);
   #endif
    return found;
}

// Detourage : U2-Net, version legere
bool Ai::mask (const juce::uint8* bgr, int w, int h, int stride, std::vector<juce::uint8>& out)
{
   #if PF_WITH_AI
    if (! cuts()) return false;
    constexpr int n = 320;
    static const int order[3] { 2, 1, 0 };
    static const float mean[3] { .485f, .456f, .406f }, dev[3] { .229f, .224f, .225f };
    std::vector<float> x (3 * n * n);
    int top = 1;
    for (int y = 0; y < h; y += 3) for (int i = 0; i < w * 3; i += 5) top = juce::jmax (top, (int) bgr[y * stride + i]);
    spread (bgr, w, h, stride, n, n, n, x, n * n, order, 1.0f / (float) juce::jmax (40, top), mean, dev);
    return impl->use (nCut, folder, [&] (Ort::Session& s)
    {
        const int64_t dims[] { 1, 3, n, n };
        auto mem = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
        auto in = Ort::Value::CreateTensor<float> (mem, x.data(), x.size(), dims, 4);
        Ort::AllocatorWithDefaultOptions al;
        const auto a = s.GetInputNameAllocated (0, al), b = s.GetOutputNameAllocated (0, al);
        const char *inName[] { a.get() }, *outName[] { b.get() };
        auto r = s.Run (Ort::RunOptions { nullptr }, inName, &in, 1, outName, 1);
        const auto* d = r[0].GetTensorData<float>();
        float best = 0;
        for (int i = 0; i < n * n; ++i) best = juce::jmax (best, d[i]);
        const float gain = best > .35f ? 1 / best : 1.0f;       // rien de net : pas de sujet invente
        out.resize (maskW * maskH);
        for (int y = 0; y < maskH; ++y)
            for (int X = 0; X < maskW; ++X)
            {
                float t = 0; int c = 0;
                for (int v = y * n / maskH; v < juce::jmax (y * n / maskH + 1, (y + 1) * n / maskH); ++v)
                    for (int u = X * n / maskW; u < (X + 1) * n / maskW; ++u, ++c) t += d[v * n + u];
                out[(size_t) (y * maskW + X)] = (juce::uint8) juce::jlimit (0, 255, (int) (t / (float) juce::jmax (1, c) * gain * 255));
            }
    });
   #else
    juce::ignoreUnused (bgr, w, h, stride, out);
    return false;
   #endif
}

// Personnes : Robust Video Matting. Il se souvient des images d'avant, le contour ne tremble pas
bool Ai::people (const juce::uint8* bgr, int w, int h, int stride, bool big, Memory& mem, std::vector<juce::uint8>& out, int& ow, int& oh)
{
   #if PF_WITH_AI
    if (! has (nPeople)) return false;
    ow = big ? 1024 : 512; oh = big ? 576 : 288;
    static const int order[3] { 2, 1, 0 };
    static const float zero[3] {}, one[3] { 1, 1, 1 };
    std::vector<float> x ((size_t) (3 * ow * oh)), part { big ? .5f : 1.0f };
    spread (bgr, w, h, stride, ow, oh, ow, x, (size_t) (ow * oh), order, 1.0f / 255, zero, one);
    static const int64_t shape[4][4] { { 1, 16, 144, 256 }, { 1, 20, 72, 128 }, { 1, 40, 36, 64 }, { 1, 64, 18, 32 } };
    const bool fresh = ! mem.started;
    return impl->use (nPeople, folder, [&] (Ort::Session& s)
    {
        for (int turn = 0; turn < (fresh ? 3 : 1); ++turn)              // premiere image : on la regarde plusieurs fois pour se mettre en route
        {
            const char *in[] { "src", "r1i", "r2i", "r3i", "r4i", "downsample_ratio" }, *names[] { "pha", "r1o", "r2o", "r3o", "r4o" };
            std::vector<Ort::Value> v;
            v.push_back (Impl::tensor (x, { 1, 3, oh, ow }));
            for (int k = 0; k < 4; ++k)
            {
                if (fresh && turn == 0) mem.r[k].assign ((size_t) (shape[k][1] * shape[k][2] * shape[k][3]), 0.0f);
                v.push_back (Impl::tensor (mem.r[k], { shape[k][0], shape[k][1], shape[k][2], shape[k][3] }));
            }
            v.push_back (Impl::tensor (part, { 1 }));
            auto r = s.Run (Ort::RunOptions { nullptr }, in, v.data(), v.size(), names, 5);
            for (int k = 0; k < 4; ++k) { const auto* d = r[(size_t) k + 1].GetTensorData<float>(); std::copy (d, d + mem.r[k].size(), mem.r[k].begin()); }
            const auto* d = r[0].GetTensorData<float>();
            out.resize ((size_t) (ow * oh));
            for (size_t i = 0; i < out.size(); ++i) out[i] = (juce::uint8) juce::jlimit (0, 255, (int) (d[i] * 255 + .5f));
        }
        mem.started = true;
    });
   #else
    juce::ignoreUnused (bgr, w, h, stride, big, mem, out, ow, oh);
    return false;
   #endif
}

// Tout le reste : BiRefNet
bool Ai::subject (const juce::uint8* bgr, int w, int h, int stride, bool big, std::vector<juce::uint8>& out, int& ow, int& oh)
{
   #if PF_WITH_AI
    if (! has (nFine)) return false;
    ow = big ? 1024 : 512; oh = big ? 576 : 288;
    constexpr int n = 1024;
    static const int order[3] { 2, 1, 0 };
    static const float mean[3] { .485f, .456f, .406f }, dev[3] { .229f, .224f, .225f };
    std::vector<float> x (3 * n * n);
    spread (bgr, w, h, stride, n, n, n, x, n * n, order, 1.0f / 255, mean, dev);
    return impl->use (nFine, folder, [&] (Ort::Session& s)
    {
        const char *in[] { "input_image" }, *names[] { "output_image" };
        auto v = Impl::tensor (x, { 1, 3, n, n });
        auto r = s.Run (Ort::RunOptions { nullptr }, in, &v, 1, names, 1);
        const auto* d = r[0].GetTensorData<float>();
        out.resize ((size_t) (ow * oh));
        for (int y = 0; y < oh; ++y)
            for (int X = 0; X < ow; ++X)
            {
                float t = 0; int c = 0;
                for (int j = y * n / oh; j < juce::jmax (y * n / oh + 1, (y + 1) * n / oh); ++j)
                    for (int i = X * n / ow; i < juce::jmax (X * n / ow + 1, (X + 1) * n / ow); ++i, ++c) t += 1 / (1 + std::exp (-d[j * n + i]));
                out[(size_t) (y * ow + X)] = (juce::uint8) juce::jlimit (0, 255, (int) (t / (float) c * 255 + .5f));
            }
    });
   #else
    juce::ignoreUnused (bgr, w, h, stride, big, out, ow, oh);
    return false;
   #endif
}

bool Ai::cutsIn (std::vector<float>& pictures, std::vector<float>& colours, std::vector<float>& out)
{
   #if PF_WITH_AI
    if (! has (nCuts) || pictures.size() != 3 * cutWindow * 27 * 48 || colours.size() != cutWindow * cutAround) return false;
    return impl->use (nCuts, folder, [&] (Ort::Session& s)
    {
        const char *in[] { "images", "couleurs" }, *names[] { "coupes" };
        std::vector<Ort::Value> v;
        v.push_back (Impl::tensor (pictures, { 1, 3, cutWindow, 27, 48 }));
        v.push_back (Impl::tensor (colours, { 1, cutWindow, cutAround }));
        auto r = s.Run (Ort::RunOptions { nullptr }, in, v.data(), 2, names, 1);
        const auto* d = r[0].GetTensorData<float>();
        out.assign (d, d + cutWindow);
    });
   #else
    juce::ignoreUnused (pictures, colours, out);
    return false;
   #endif
}

// Le meme calcul par le processeur puis par la carte : duree de chacun, et est-ce que le resultat est le meme
Ai::Bench Ai::bench (int task, bool withCard)
{
    Bench b;
   #if PF_WITH_AI
    int net = -1;
    for (int n = 0; n < numNets; ++n) if (taskOf (n) == task) net = n;
    if (net < 0) return b;
    const auto f = folder.getChildFile (netFile (net));
    if (! f.existsAsFile()) { b.missing = true; return b; }
    std::vector<float> want;
    for (bool onCard : { false, true })
    {
        if (onCard && ! withCard) break;
        try
        {
            auto s = Impl::open (impl->env, f, onCard);
            std::vector<std::vector<float>> data;
            std::vector<std::vector<int64_t>> shapes;
            std::vector<std::string> in, out;
            Ort::AllocatorWithDefaultOptions al;
            Dice d (3);
            for (size_t i = 0; i < s->GetInputCount(); ++i)
            {
                in.push_back (s->GetInputNameAllocated (i, al).get());
                auto q = s->GetInputTypeInfo (i).GetTensorTypeAndShapeInfo().GetShape();
                static const int64_t rvm[6][4] { { 1, 3, 288, 512 }, { 1, 16, 144, 256 }, { 1, 20, 72, 128 }, { 1, 40, 36, 64 }, { 1, 64, 18, 32 }, { 1, 0, 0, 0 } };
                if (net == nPeople) q = i == 5 ? std::vector<int64_t> { 1 } : std::vector<int64_t> (rvm[i], rvm[i] + 4);
                size_t n = 1;
                for (auto& z : q) { if (z < 1) z = net == nFace && &z - q.data() > 1 ? 640 : (net == nVision && &z - q.data() > 1 ? 224 : (net == nVision && &z - q.data() == 1 ? 3 : 1)); n *= (size_t) z; }
                std::vector<float> x (n, 0.0f);
                const auto H = q.size() > 2 ? (size_t) q[q.size() - 2] : 1, W = (size_t) q.back();
                if (net == nPeople && i == 5) x[0] = 1;
                else if (! (net == nPeople && i > 0))
                    for (size_t k = 0; k < n; ++k)
                    {   // une forme ronde devant un degrade, un peu de grain
                        const float u = (float) (k % W) / (float) W - .5f, v = (float) (k / W % H) / (float) H - .5f;
                        x[k] = (u * u + v * v < .08f ? .85f : .25f + .3f * u) + d.range (-.04f, .04f);
                        if (net == nFace) x[k] *= 255;
                    }
                data.push_back (std::move (x)); shapes.push_back (q);
            }
            for (size_t i = 0; i < s->GetOutputCount(); ++i) out.push_back (s->GetOutputNameAllocated (i, al).get());
            std::vector<const char*> inNames, outNames;
            for (auto& z : in) inNames.push_back (z.c_str());
            for (auto& z : out) outNames.push_back (z.c_str());
            std::vector<Ort::Value> v;
            for (size_t i = 0; i < data.size(); ++i) v.push_back (Ort::Value::CreateTensor<float> (Impl::memory(), data[i].data(), data[i].size(), shapes[i].data(), shapes[i].size()));
            std::vector<float> got;
            double ms = 0;
            int runs = 0;
            for (int turn = 0; turn < 7; ++turn)
            {
                const double t = juce::Time::getMillisecondCounterHiRes();
                auto r = s->Run (Ort::RunOptions { nullptr }, inNames.data(), v.data(), v.size(), outNames.data(), outNames.size());
                if (got.empty())
                    for (auto& z : r) { const auto n = z.GetTensorTypeAndShapeInfo().GetElementCount(); const auto* p = z.GetTensorData<float>(); got.insert (got.end(), p, p + n); }
                const double e = juce::Time::getMillisecondCounterHiRes() - t;
                if (turn == 0 && e < 3000) continue;              // la premiere fois ne compte pas : tout se met en place
                ms += e; ++runs;
                if (ms > 1500) break;
            }
            (onCard ? b.cardMs : b.cpuMs) = ms / juce::jmax (1, runs);
            if (! onCard) { want = std::move (got); continue; }
            double gap = 0, size = 0;
            const bool same = want.size() == got.size();
            for (size_t i = 0; same && i < want.size(); ++i) { if (! std::isfinite (got[i])) gap += 1e9; gap += std::abs (want[i] - got[i]); size += std::abs (want[i]); }
            b.gap = same ? gap / juce::jmax (1e-9, size) : 1;
            b.cardOk = same && gap <= size * (net == nVision ? .1 : .04) + 1e-6;
            if (! b.cardOk) b.why = tr ("la carte ne donne pas le même résultat");
        }
        catch (const std::exception& e) { if (onCard) b.why = juce::String (e.what()); else b.cpuMs = -1; }
    }
   #else
    juce::ignoreUnused (task, withCard);
    b.missing = true;
   #endif
    return b;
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
    Embedding e;
    impl->use (nVision, folder, [&] (Ort::Session& z)
    {
        std::vector<Ort::Value> in;
        in.push_back (Impl::tensor (x, { 1, 3, n, n }));
        e = Impl::run (z, { "image" }, in);
    });
    return e;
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
    Embedding e;
    impl->use (nText, folder, [&] (Ort::Session& z)
    {
        auto mem = Impl::memory();
        std::vector<Ort::Value> in;
        in.push_back (Ort::Value::CreateTensor<int64_t> (mem, reinterpret_cast<int64_t*> (ids.data()), ids.size(), shape, 2));
        in.push_back (Ort::Value::CreateTensor<int64_t> (mem, reinterpret_cast<int64_t*> (mask.data()), mask.size(), shape, 2));
        e = Impl::run (z, { "mots", "masque" }, in);
    });
    if (e.empty()) return e;
    if (memory.size() > 2000) memory.clear();
    memory[phrase] = e;
    return e;
   #else
    juce::ignoreUnused (phrase);
    return {};
   #endif
}
}
