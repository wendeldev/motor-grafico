#include "AssetLoader.h"

#include <chrono>

#include "Model3D.h"

namespace mg {

namespace {
// Limite de pixels decodificados esperando a GPU (o resto é decodificado quando for usado).
constexpr size_t kMaxReadyBytes = 192u * 1024u * 1024u;
}

AssetLoader& AssetLoader::get() {
    static AssetLoader a;
    return a;
}

AssetLoader::AssetLoader() {
#ifdef __EMSCRIPTEN__
    threaded_ = false;   // a página Web é compilada sem threads: pump() faz o trabalho aos poucos
#endif
}

AssetLoader::~AssetLoader() { stopThread(); }

void AssetLoader::stopThread() {
    {
        std::lock_guard<std::mutex> l(m_);
        quit_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
    quit_ = false;
}

void AssetLoader::setThreaded(bool on) {
#ifdef __EMSCRIPTEN__
    on = false;
#endif
    if (on == threaded_) return;
    if (!on) stopThread();
    threaded_ = on;
}

void AssetLoader::request(const std::vector<std::string>& images, const std::vector<std::string>& models) {
    std::unique_lock<std::mutex> l(m_);
    if (queue_.empty() && working_ == 0) batchTotal_ = batchDone_ = 0;
    // Modelos primeiro: as texturas embutidas deles só existem depois que o arquivo foi lido.
    for (auto& p : models)
        if (!p.empty() && known_.insert("M" + p).second) { queue_.push_back({p, true}); ++batchTotal_; }
    for (auto& p : images)
        if (!p.empty() && known_.insert("I" + p).second) { queue_.push_back({p, false}); ++batchTotal_; }
    if (threaded_ && !queue_.empty() && !thread_.joinable()) {
        try {
            thread_ = std::thread([this] { worker(); });
        } catch (...) {
            threaded_ = false;   // sem threads no aparelho: faz pelo pump
        }
    }
    l.unlock();
    cv_.notify_one();
}

bool AssetLoader::runOne(std::unique_lock<std::mutex>& l) {
    if (queue_.empty()) return false;
    Job j = queue_.front();
    queue_.pop_front();
    ++working_;
    l.unlock();
    std::vector<std::string> extra;
    std::shared_ptr<Image> img;
    if (j.model) {
        std::shared_ptr<const Model3D> m = loadModel(j.path);   // fica no cache de modelos
        for (auto& p : m->parts) {
            extra.push_back(p.texture);
            extra.push_back(p.mat.normalTexture);
            extra.push_back(p.mat.mrTexture);
            extra.push_back(p.mat.emissiveTexture);
            extra.push_back(p.mat.occlusionTexture);
        }
    } else {
        img = std::make_shared<Image>();
        loadImage(j.path, *img);
    }
    l.lock();
    --working_;
    ++batchDone_;
    if (j.model) ++statModels_;
    else {
        ++statImages_;
        size_t bytes = img->rgba.size();
        if (readyBytes_ + bytes <= kMaxReadyBytes) {
            readyBytes_ += bytes;
            ready_["I" + j.path] = img;
        } else {
            known_.erase("I" + j.path);   // sem espaço: será lida quando for usada
        }
    }
    for (auto& p : extra)
        if (!p.empty() && known_.insert("I" + p).second) { queue_.push_back({p, false}); ++batchTotal_; }
    if (queue_.empty() && working_ == 0) idleCv_.notify_all();
    return true;
}

void AssetLoader::worker() {
    std::unique_lock<std::mutex> l(m_);
    while (!quit_) {
        if (!runOne(l)) cv_.wait(l, [this] { return quit_ || !queue_.empty(); });
    }
}

void AssetLoader::pump(float budgetMs) {
    if (threaded_) return;
    auto t0 = std::chrono::steady_clock::now();
    std::unique_lock<std::mutex> l(m_);
    while (runOne(l)) {
        float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (ms >= budgetMs) break;
    }
}

bool AssetLoader::takeImage(const std::string& path, Image& out) {
    std::lock_guard<std::mutex> l(m_);
    auto it = ready_.find("I" + path);
    if (it == ready_.end()) return false;
    readyBytes_ -= it->second->rgba.size();
    out = std::move(*it->second);
    ready_.erase(it);
    known_.erase("I" + path);   // a GPU tem; se a textura for liberada, pode ser pedida de novo
    return true;
}

float AssetLoader::progress() const {
    std::lock_guard<std::mutex> l(m_);
    if (batchTotal_ <= 0 || (queue_.empty() && working_ == 0)) return 1.f;
    return (float)batchDone_ / (float)batchTotal_;
}

bool AssetLoader::busy() const {
    std::lock_guard<std::mutex> l(m_);
    return !queue_.empty() || working_ > 0;
}

int AssetLoader::pending() const {
    std::lock_guard<std::mutex> l(m_);
    return (int)queue_.size() + working_;
}

void AssetLoader::clear() {
    std::unique_lock<std::mutex> l(m_);
    queue_.clear();
    idleCv_.wait(l, [this] { return working_ == 0; });
    ready_.clear();
    known_.clear();
    readyBytes_ = 0;
    batchTotal_ = batchDone_ = 0;
}

void AssetLoader::waitIdle() {
    std::unique_lock<std::mutex> l(m_);
    if (!threaded_) {
        while (runOne(l)) {}
        return;
    }
    idleCv_.wait(l, [this] { return queue_.empty() && working_ == 0; });
}

} // namespace mg
