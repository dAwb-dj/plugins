#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace limaille
{
/** Passe un objet tout fait au thread audio, sans attente de son côté. L'ancien n'est libéré qu'une fois deux blocs passés. */
template <typename T>
class Handoff
{
public:
    void publish (std::shared_ptr<const T> next)
    { const std::lock_guard<std::mutex> l (lock); if (own != nullptr) old.emplace_back (blocks.load (std::memory_order_acquire), std::move (own)); own = std::move (next); shown.store (own.get(), std::memory_order_release); }
    std::shared_ptr<const T> hold() const { const std::lock_guard<std::mutex> l (lock); return own; }
    const T* read() const { return shown.load (std::memory_order_acquire); } // thread audio
    void passed() { blocks.fetch_add (1, std::memory_order_release); }
    void sweep (bool idle)
    {
        std::vector<std::shared_ptr<const T>> gone; const std::lock_guard<std::mutex> l (lock); const auto now = blocks.load (std::memory_order_acquire);
        for (size_t i = 0; i < old.size();) if (idle || now - old[i].first > 2) { gone.push_back (std::move (old[i].second)); old.erase (old.begin() + (long) i); } else ++i;
    }
private:
    mutable std::mutex lock; std::shared_ptr<const T> own; std::atomic<const T*> shown { nullptr }; std::vector<std::pair<uint32_t, std::shared_ptr<const T>>> old; std::atomic<uint32_t> blocks { 0 };
};
}
