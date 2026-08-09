#pragma once

#include <concepts>
#include <functional>
#include <list>
#include <optional>
#include <unordered_map>
#include <utility>

namespace Practice::Containers {
template <typename KeyT, typename ValueT>
class LFUCache {
    struct Entry;
    struct FreqBucket;

public:
    using key_type = KeyT;
    using value_type = ValueT;
    using size_type = std::size_t;
    using freq_type = std::size_t;

private:
    using RecencyList = std::list<key_type>;
    using DataTable = std::unordered_map<key_type, Entry>;
    using FreqBucketList = std::list<FreqBucket>;

    struct Entry {
        value_type value;
        size_type size;
        FreqBucketList::iterator freqBucket;
        RecencyList::iterator recencyNode;
    };

    struct FreqBucket {
        const freq_type freq;
        RecencyList recencyList;
    };

public:
    LFUCache(size_type capacity): capacity_(capacity), size_(0) {}

    LFUCache(const LFUCache& other) = delete;

    LFUCache(LFUCache&& other) = delete;

    ~LFUCache() = default;

    template <typename K, typename V>
        requires std::convertible_to<K&&, key_type> && std::convertible_to<V&&, value_type>
    void set(K&& key, V&& value, size_type size) {
        setImpl(std::forward<K>(key), std::forward<V>(value), size);
    }

    std::optional<std::reference_wrapper<value_type>> get(const key_type& key) {
        auto it = dataTable_.find(key);
        if (it == dataTable_.end()) return std::nullopt;
        touch(it);
        return it->second.value;
    }

private:
    template <typename K, typename V>
    void setImpl(K&& key, V&& value, size_type size) {
        if (size > capacity_) return;

        auto it = dataTable_.find(key);
        if (it != dataTable_.end()) {
            touch(it);
            auto& entry = it->second;
            entry.value = std::forward<V>(value);
            size_ = size_ - entry.size + size;
            entry.size = size;
            while (size_ > capacity_) {
                evict(it->first);
            }
        } else {
            while (size_ + size > capacity_) {
                evict();
            }

            auto bucket = freqBuckets_.begin();
            if (bucket == freqBuckets_.end() || bucket->freq != 1) {
                bucket = freqBuckets_.emplace(freqBuckets_.begin(), 1);
            }

            bucket->recencyList.emplace_front(key);
            dataTable_.try_emplace(std::forward<K>(key), std::forward<V>(value), size, bucket,
                                   bucket->recencyList.begin());
            size_ += size;
        }
    }

    void evict(std::optional<std::reference_wrapper<const key_type>> ignoreKey = std::nullopt) {
        for (auto& bucket : freqBuckets_) {
            for (auto node = bucket.recencyList.rbegin(); node != bucket.recencyList.rend();
                 ++node) {
                if (ignoreKey && *node == ignoreKey->get()) {
                    continue;
                }
                remove(*node);
                return;
            }
        }
    }

    void remove(const key_type& key) {
        auto it = dataTable_.find(key);
        auto& entry = it->second;
        auto bucket = entry.freqBucket;
        auto node = entry.recencyNode;

        size_ -= entry.size;
        bucket->recencyList.erase(node);
        if (bucket->recencyList.empty()) {
            freqBuckets_.erase(bucket);
        }
        dataTable_.erase(it);
    }

    void touch(DataTable::iterator it) {
        if (it == dataTable_.end()) return;

        Entry& entry = it->second;
        auto bucket = entry.freqBucket;
        auto nextBucket = std::next(bucket);
        if (nextBucket == freqBuckets_.end() || nextBucket->freq != bucket->freq + 1) {
            nextBucket = freqBuckets_.emplace(nextBucket, bucket->freq + 1);
        }
        nextBucket->recencyList.splice(nextBucket->recencyList.begin(), bucket->recencyList,
                                       entry.recencyNode);
        if (bucket->recencyList.empty()) {
            freqBuckets_.erase(bucket);
        }
        entry.freqBucket = nextBucket;
    }

    DataTable dataTable_;
    FreqBucketList freqBuckets_;
    size_type capacity_;
    size_type size_;
};
} // namespace Practice::Containers