#include <gtest/gtest.h>

#include <containers/LFUCache.h>
#include <cstdlib>
#include <cstring>
#include <string>

template <typename T, typename V> using TestLFUCache = LFUCache<T, V>;

namespace test_support
{

// NOTE on probing: the cache exposes no size()/contains(), so presence is probed with
// get(). get() on a PRESENT key touches it (frequency +1, recency refreshed); get() on
// an ABSENT key returns nullopt before touching anything. So absence probes are
// side-effect free and may appear mid-test, while presence probes are deferred to the
// end of each scenario unless the touch is itself the thing under test.

// ---------------------------------------------------------------------------
// Group A: basic semantics
// ---------------------------------------------------------------------------

// An empty cache has no entries: any lookup must miss.
TEST(LFUCacheTest, BasicGetOnEmptyReturnsNullopt)
{
    TestLFUCache<std::string, int> cache(4);

    EXPECT_FALSE(cache.get("absent").has_value());
}

// The most basic round-trip: a stored value comes back unchanged.
TEST(LFUCacheTest, BasicSetThenGetReturnsStoredValue)
{
    TestLFUCache<std::string, int> cache(4);

    cache.set("a", 42, 1);

    auto found = cache.get("a");
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->get(), 42);
}

// A miss is keyed, not global: unrelated live entries must not make a lookup succeed.
TEST(LFUCacheTest, BasicGetOnUnknownKeyReturnsNulloptWhileOthersExist)
{
    TestLFUCache<std::string, int> cache(10);

    cache.set("a", 1, 2);
    cache.set("b", 2, 2);

    EXPECT_FALSE(cache.get("never_inserted").has_value());

    EXPECT_TRUE(cache.get("a").has_value());
    EXPECT_TRUE(cache.get("b").has_value());
}

// set on an existing key updates in place rather than inserting a duplicate:
// the later value wins.
TEST(LFUCacheTest, BasicSetExistingKeyOverwritesValue)
{
    TestLFUCache<std::string, int> cache(10);

    cache.set("k", 1, 2);
    cache.set("k", 99, 2);

    auto found = cache.get("k");
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->get(), 99);
}

// An item too heavy to ever fit is rejected outright. Crucially the rejection is a
// pure no-op: it must not evict or otherwise disturb entries already resident.
TEST(LFUCacheTest, BasicOversizedItemRejectedAndLeavesExistingEntriesIntact)
{
    TestLFUCache<std::string, int> cache(10);

    cache.set("small", 7, 5);
    cache.set("huge", 123, 11);

    EXPECT_FALSE(cache.get("huge").has_value());

    auto survivor = cache.get("small");
    ASSERT_TRUE(survivor.has_value());
    EXPECT_EQ(survivor->get(), 7);
}

// The capacity guard is inclusive: an item weighing exactly the capacity fits.
TEST(LFUCacheTest, BasicItemOfExactlyCapacityIsAccepted)
{
    TestLFUCache<std::string, int> cache(5);

    cache.set("exact", 55, 5);

    auto found = cache.get("exact");
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->get(), 55);
}

// Weight, not entry count, is what capacity bounds: while total weight stays within
// capacity every key coexists.
TEST(LFUCacheTest, BasicMultipleKeysCoexistWhenTotalWeightFits)
{
    TestLFUCache<std::string, int> cache(10);

    cache.set("a", 1, 2);
    cache.set("b", 2, 3);
    cache.set("c", 3, 4);

    auto a = cache.get("a");
    ASSERT_TRUE(a.has_value());
    EXPECT_EQ(a->get(), 1);

    auto b = cache.get("b");
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(b->get(), 2);

    auto c = cache.get("c");
    ASSERT_TRUE(c.has_value());
    EXPECT_EQ(c->get(), 3);
}

// get hands back a genuine reference into the cache, not a copy: writing through it
// mutates the stored value, as observed by an independent later lookup.
TEST(LFUCacheTest, BasicGetReturnsLiveReferenceIntoCache)
{
    TestLFUCache<std::string, int> cache(10);

    cache.set("ref", 10, 3);

    auto handle = cache.get("ref");
    ASSERT_TRUE(handle.has_value());
    handle->get() = 777;

    auto reread = cache.get("ref");
    ASSERT_TRUE(reread.has_value());
    EXPECT_EQ(reread->get(), 777);
}

// Weight zero is a legal weight, not a sentinel for "don't store": a weightless item
// is inserted and retrievable, and it consumes none of the capacity shared with others.
TEST(LFUCacheTest, BasicZeroWeightItemIsStoredAndRetrievable)
{
    TestLFUCache<std::string, int> cache(4);

    cache.set("free", 5, 0);
    cache.set("paid", 6, 4);

    auto free = cache.get("free");
    ASSERT_TRUE(free.has_value());
    EXPECT_EQ(free->get(), 5);

    auto paid = cache.get("paid");
    ASSERT_TRUE(paid.has_value());
    EXPECT_EQ(paid->get(), 6);
}

// ---------------------------------------------------------------------------
// Group B: frequency-based eviction
// ---------------------------------------------------------------------------

// Cold vs. warm at equal weight.
// At the decisive set("hot"): cold=1, warm=3 -> the freq-1 entry must go.
TEST(LFUCacheTest, FreqColdEntryEvictedFirst)
{
    TestLFUCache<std::string, int> cache(2);

    cache.set("cold", 1, 1); // cold: freq 1
    cache.set("warm", 2, 1); // warm: freq 1

    ASSERT_TRUE(cache.get("warm").has_value()); // warm: freq 2
    ASSERT_TRUE(cache.get("warm").has_value()); // warm: freq 3

    // size 2 + 1 > capacity 2 -> evict lowest freq == "cold" (1) vs "warm" (3)
    cache.set("hot", 3, 1); // hot: freq 1

    EXPECT_FALSE(cache.get("cold").has_value());

    auto warm = cache.get("warm");
    ASSERT_TRUE(warm.has_value());
    EXPECT_EQ(warm.value().get(), 2);

    auto hot = cache.get("hot");
    ASSERT_TRUE(hot.has_value());
    EXPECT_EQ(hot.value().get(), 3);
}

// Frequency accumulates: three reads beat one read. Both entries are warmed, so this
// is not merely "read vs. never read".
// At the decisive set("c"): a=4 (1 insert + 3 gets), b=2 (1 insert + 1 get).
TEST(LFUCacheTest, FreqAccumulatesAcrossMultipleGets)
{
    TestLFUCache<std::string, int> cache(2);

    cache.set("a", 10, 1); // a: freq 1
    cache.set("b", 20, 1); // b: freq 1

    ASSERT_TRUE(cache.get("a").has_value()); // a: freq 2
    ASSERT_TRUE(cache.get("a").has_value()); // a: freq 3
    ASSERT_TRUE(cache.get("a").has_value()); // a: freq 4
    ASSERT_TRUE(cache.get("b").has_value()); // b: freq 2

    // size 2 + 1 > capacity 2 -> evict lowest freq == "b" (2) vs "a" (4)
    cache.set("c", 30, 1); // c: freq 1

    EXPECT_FALSE(cache.get("b").has_value());

    auto a = cache.get("a");
    ASSERT_TRUE(a.has_value());
    EXPECT_EQ(a.value().get(), 10);

    auto c = cache.get("c");
    ASSERT_TRUE(c.has_value());
    EXPECT_EQ(c.value().get(), 30);
}

// set() on an existing key bumps its frequency (setImpl touches before updating).
// "a" is never read, only re-set; that single update lifts it from freq 1 to freq 2.
// At the decisive set("c"): a=2 (insert + update), b=1 (insert only).
TEST(LFUCacheTest, FreqSetOnExistingKeyBumpsFrequency)
{
    TestLFUCache<std::string, int> cache(2);

    cache.set("a", 1, 1); // a: freq 1
    cache.set("b", 2, 1); // b: freq 1

    cache.set("a", 99, 1); // a: freq 2 (touch, then value/size update; no eviction)

    // size 2 + 1 > capacity 2 -> evict lowest freq == "b" (1) vs "a" (2)
    cache.set("c", 3, 1); // c: freq 1

    EXPECT_FALSE(cache.get("b").has_value());

    auto a = cache.get("a");
    ASSERT_TRUE(a.has_value());
    EXPECT_EQ(a.value().get(), 99); // updated value survived along with the history

    auto c = cache.get("c");
    ASSERT_TRUE(c.has_value());
    EXPECT_EQ(c.value().get(), 3);
}

// An in-place update PRESERVES accumulated history (freq becomes old + 1, it is not
// reset to 1 as if the key were new).
// At the decisive set("n"): h=4, m=3 -> m loses. Had the update reset h to 1, h would
// have been the lowest-frequency entry and would have been evicted instead.
TEST(LFUCacheTest, FreqNotResetByInPlaceUpdate)
{
    TestLFUCache<std::string, int> cache(2);

    cache.set("h", 1, 1);                    // h: freq 1
    ASSERT_TRUE(cache.get("h").has_value()); // h: freq 2
    ASSERT_TRUE(cache.get("h").has_value()); // h: freq 3
    cache.set("h", 100, 1);                  // h: freq 4 (update, history kept)

    cache.set("m", 2, 1);                    // m: freq 1
    ASSERT_TRUE(cache.get("m").has_value()); // m: freq 2
    ASSERT_TRUE(cache.get("m").has_value()); // m: freq 3

    // size 2 + 1 > capacity 2 -> evict lowest freq == "m" (3) vs "h" (4)
    cache.set("n", 3, 1); // n: freq 1

    EXPECT_FALSE(cache.get("m").has_value());

    auto h = cache.get("h");
    ASSERT_TRUE(h.has_value());
    EXPECT_EQ(h.value().get(), 100);

    auto n = cache.get("n");
    ASSERT_TRUE(n.has_value());
    EXPECT_EQ(n.value().get(), 3);
}

// Multi-level: two successive evictions must remove entries in ascending frequency
// order.
//   Before eviction #1: low=1, mid=2, high=4 -> "low" (freq 1) goes.
//   Before eviction #2: mid=2, x=3, high=4   -> "mid" (freq 2) goes.
TEST(LFUCacheTest, FreqEvictionsHappenInAscendingFrequencyOrder)
{
    TestLFUCache<std::string, int> cache(3);

    cache.set("low", 1, 1); // low: freq 1

    cache.set("mid", 2, 1);                    // mid: freq 1
    ASSERT_TRUE(cache.get("mid").has_value()); // mid: freq 2

    cache.set("high", 3, 1);                    // high: freq 1
    ASSERT_TRUE(cache.get("high").has_value()); // high: freq 2
    ASSERT_TRUE(cache.get("high").has_value()); // high: freq 3
    ASSERT_TRUE(cache.get("high").has_value()); // high: freq 4

    // eviction #1: size 3 + 1 > capacity 3 -> lowest freq is "low" (1)
    cache.set("x", 4, 1);                    // x: freq 1
    ASSERT_TRUE(cache.get("x").has_value()); // x: freq 2
    ASSERT_TRUE(cache.get("x").has_value()); // x: freq 3

    // eviction #2: size 3 + 1 > capacity 3 -> lowest freq is now "mid" (2)
    cache.set("y", 5, 1); // y: freq 1

    EXPECT_FALSE(cache.get("low").has_value());
    EXPECT_FALSE(cache.get("mid").has_value());

    auto high = cache.get("high");
    ASSERT_TRUE(high.has_value());
    EXPECT_EQ(high.value().get(), 3);

    auto x = cache.get("x");
    ASSERT_TRUE(x.has_value());
    EXPECT_EQ(x.value().get(), 4);

    auto y = cache.get("y");
    ASSERT_TRUE(y.has_value());
    EXPECT_EQ(y.value().get(), 5);
}

// An evicted key that is later re-inserted starts over at freq 1; it does NOT retain
// the history it had before eviction.
// At the decisive set("q"): a=1 (fresh), z=2, t=5, w=6 -> "a" is the victim. If the
// re-inserted "a" had kept its old freq 4, "z" (2) would have been evicted instead.
TEST(LFUCacheTest, FreqReinsertedEntryRestartsAtFrequencyOne)
{
    TestLFUCache<std::string, int> cache(5);

    cache.set("w", 9, 1);                    // w: freq 1, total weight 1
    ASSERT_TRUE(cache.get("w").has_value()); // w: freq 2
    ASSERT_TRUE(cache.get("w").has_value()); // w: freq 3
    ASSERT_TRUE(cache.get("w").has_value()); // w: freq 4
    ASSERT_TRUE(cache.get("w").has_value()); // w: freq 5
    ASSERT_TRUE(cache.get("w").has_value()); // w: freq 6

    cache.set("t", 5, 1);                    // t: freq 1, total weight 2
    ASSERT_TRUE(cache.get("t").has_value()); // t: freq 2
    ASSERT_TRUE(cache.get("t").has_value()); // t: freq 3
    ASSERT_TRUE(cache.get("t").has_value()); // t: freq 4
    ASSERT_TRUE(cache.get("t").has_value()); // t: freq 5

    cache.set("a", 1, 3);                    // a: freq 1, weight 3, total weight 5
    ASSERT_TRUE(cache.get("a").has_value()); // a: freq 2
    ASSERT_TRUE(cache.get("a").has_value()); // a: freq 3
    ASSERT_TRUE(cache.get("a").has_value()); // a: freq 4

    // 5 + 1 > 5 -> evict lowest freq == "a" (4) vs "t" (5), "w" (6).
    // Frees weight 3, so total weight drops to 2, then 3 after inserting "z".
    cache.set("z", 8, 1);                    // z: freq 1
    ASSERT_TRUE(cache.get("z").has_value()); // z: freq 2

    // Re-insert the evicted key: 3 + 1 <= 5, so nothing is evicted here.
    cache.set("a", 77, 1); // a: freq 1 again (fresh entry), total weight 4

    // 4 + 2 > 5 -> evict lowest freq. a=1, z=2, t=5, w=6 -> "a" goes.
    cache.set("q", 0, 2); // q: freq 1

    EXPECT_FALSE(cache.get("a").has_value());

    auto z = cache.get("z");
    ASSERT_TRUE(z.has_value());
    EXPECT_EQ(z.value().get(), 8);

    auto t = cache.get("t");
    ASSERT_TRUE(t.has_value());
    EXPECT_EQ(t.value().get(), 5);

    auto w = cache.get("w");
    ASSERT_TRUE(w.has_value());
    EXPECT_EQ(w.value().get(), 9);

    auto q = cache.get("q");
    ASSERT_TRUE(q.has_value());
    EXPECT_EQ(q.value().get(), 0);
}

// ---------------------------------------------------------------------------
// Group C: LRU tie-break within one frequency bucket
// ---------------------------------------------------------------------------

// Decisive moment (just before "d" is inserted):
//   freq 1 bucket, newest -> oldest: c, b, a   (all freq 1, never touched)
// "a" is the LRU of the only bucket, so it is the victim.
TEST(LFUCacheTest, LruOldestEvictedAmongEqualFreq)
{
    TestLFUCache<std::string, int> cache(3);

    cache.set("a", 10, 1);
    cache.set("b", 20, 1);
    cache.set("c", 30, 1);

    // Total weight would become 4 > 3, forcing exactly one eviction.
    cache.set("d", 40, 1);

    EXPECT_FALSE(cache.get("a").has_value());

    auto b = cache.get("b");
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(b.value().get(), 20);

    auto c = cache.get("c");
    ASSERT_TRUE(c.has_value());
    EXPECT_EQ(c.value().get(), 30);

    auto d = cache.get("d");
    ASSERT_TRUE(d.has_value());
    EXPECT_EQ(d.value().get(), 40);
}

// Two successive evictions, one per insert.
//   Before "d": freq 1, newest -> oldest: c, b, a -> evicts "a"
//   Before "e": freq 1, newest -> oldest: d, c, b -> evicts "b"
TEST(LFUCacheTest, LruSuccessiveEvictionsFollowInsertionOrder)
{
    TestLFUCache<std::string, int> cache(3);

    cache.set("a", 10, 1);
    cache.set("b", 20, 1);
    cache.set("c", 30, 1);

    cache.set("d", 40, 1);
    // Oldest insert leaves first. Absent-probe: no side effect on the survivors.
    EXPECT_FALSE(cache.get("a").has_value());

    cache.set("e", 50, 1);
    // Second-oldest leaves next.
    EXPECT_FALSE(cache.get("b").has_value());

    auto c = cache.get("c");
    ASSERT_TRUE(c.has_value());
    EXPECT_EQ(c.value().get(), 30);

    auto d = cache.get("d");
    ASSERT_TRUE(d.has_value());
    EXPECT_EQ(d.value().get(), 40);

    auto e = cache.get("e");
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e.value().get(), 50);
}

// Two evictions triggered inside a SINGLE set() by a heavy item.
// Decisive moment (inserting "d" with weight 2 into a full cap-3 cache):
//   freq 1, newest -> oldest: c, b, a
// The evict loop pops the oldest twice: "a", then "b". "c" survives.
TEST(LFUCacheTest, LruHeavyInsertEvictsTwoOldestInOrder)
{
    TestLFUCache<std::string, int> cache(3);

    cache.set("a", 10, 1);
    cache.set("b", 20, 1);
    cache.set("c", 30, 1);

    cache.set("d", 40, 2);

    EXPECT_FALSE(cache.get("a").has_value());
    EXPECT_FALSE(cache.get("b").has_value());

    auto c = cache.get("c");
    ASSERT_TRUE(c.has_value());
    EXPECT_EQ(c.value().get(), 30);

    auto d = cache.get("d");
    ASSERT_TRUE(d.has_value());
    EXPECT_EQ(d.value().get(), 40);
}

// Both keys raised to the same frequency, so only recency breaks the tie.
// Decisive moment (just before "c" is inserted):
//   freq 1 bucket: empty (both keys moved out)
//   freq 2 bucket, newest -> oldest: b, a
// "a" was touched EARLIER, so it sits at the LRU end and is evicted.
TEST(LFUCacheTest, LruEarlierTouchedEvictedWithinSameFreqBucket)
{
    TestLFUCache<std::string, int> cache(2);

    cache.set("a", 10, 1);
    cache.set("b", 20, 1);

    // Controlled touch order: "a" first, then "b". Both end at frequency 2.
    auto touchA = cache.get("a");
    ASSERT_TRUE(touchA.has_value());
    EXPECT_EQ(touchA.value().get(), 10);

    auto touchB = cache.get("b");
    ASSERT_TRUE(touchB.has_value());
    EXPECT_EQ(touchB.value().get(), 20);

    cache.set("c", 30, 1);

    EXPECT_FALSE(cache.get("a").has_value());

    auto b = cache.get("b");
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(b.value().get(), 20);

    auto c = cache.get("c");
    ASSERT_TRUE(c.has_value());
    EXPECT_EQ(c.value().get(), 30);
}

// Same keys, same frequencies (all 1, untouched), only insertion order differs.
//   cache "ab" (a then b): freq 1, newest -> oldest: b, a -> evicts "a"
//   cache "ba" (b then a): freq 1, newest -> oldest: a, b -> evicts "b"
TEST(LFUCacheTest, LruInsertionOrderAloneDeterminesVictim)
{
    TestLFUCache<std::string, int> cacheAB(2);
    cacheAB.set("a", 10, 1);
    cacheAB.set("b", 20, 1);
    cacheAB.set("c", 30, 1);

    TestLFUCache<std::string, int> cacheBA(2);
    cacheBA.set("b", 20, 1);
    cacheBA.set("a", 10, 1);
    cacheBA.set("c", 30, 1);

    // Reversing the insertion order reverses the victim.
    EXPECT_FALSE(cacheAB.get("a").has_value());
    auto abB = cacheAB.get("b");
    ASSERT_TRUE(abB.has_value());
    EXPECT_EQ(abB.value().get(), 20);

    EXPECT_FALSE(cacheBA.get("b").has_value());
    auto baA = cacheBA.get("a");
    ASSERT_TRUE(baA.has_value());
    EXPECT_EQ(baA.value().get(), 10);
}

// A fresh insert enters at the NEWEST end of the frequency-1 bucket, so the very next
// eviction skips it.
// Decisive moment (just before "d" is inserted):
//   freq 1, newest -> oldest: c, b   ("c" is the newest arrival, "a" already evicted)
TEST(LFUCacheTest, LruFreshInsertIsNewestAndNotImmediateVictim)
{
    TestLFUCache<std::string, int> cache(2);

    cache.set("a", 10, 1);
    cache.set("b", 20, 1);

    // Evicts "a" (oldest) and puts "c" at the newest end of the freq 1 bucket.
    cache.set("c", 30, 1);
    EXPECT_FALSE(cache.get("a").has_value());

    // "c" is freq 1 just like "b", but newer, so "b" must go instead.
    cache.set("d", 40, 1);
    EXPECT_FALSE(cache.get("b").has_value());

    auto c = cache.get("c");
    ASSERT_TRUE(c.has_value());
    EXPECT_EQ(c.value().get(), 30);

    auto d = cache.get("d");
    ASSERT_TRUE(d.has_value());
    EXPECT_EQ(d.value().get(), 40);
}

// ---------------------------------------------------------------------------
// Group D: weighted size accounting and the update path
// ---------------------------------------------------------------------------

// capacity = 100. Weights a=30, b=30, c=20, d=10 -> total 90. All freq 1.
// Insert e (weight 60): the loop evicts LRU-of-freq-1 = a (total 60), then b
// (total 30); 30 + 60 == 100 is not > 100, so the loop STOPS.
// Two evictions, no more: c (20) and d (10) still fit and survive.
TEST(LFUCacheTest, WeightLargeInsertEvictsMultipleButNoMoreThanNeeded)
{
    TestLFUCache<std::string, int> cache(100);
    cache.set("a", 1, 30);
    cache.set("b", 2, 30);
    cache.set("c", 3, 20);
    cache.set("d", 4, 10);

    cache.set("e", 5, 60);

    EXPECT_FALSE(cache.get("a").has_value());
    EXPECT_FALSE(cache.get("b").has_value());
    ASSERT_TRUE(cache.get("c").has_value());
    EXPECT_EQ(cache.get("c")->get(), 3);
    ASSERT_TRUE(cache.get("d").has_value());
    EXPECT_EQ(cache.get("d")->get(), 4);
    ASSERT_TRUE(cache.get("e").has_value());
    EXPECT_EQ(cache.get("e")->get(), 5);
}

// capacity = 100. Ten entries of weight 5 -> total 50 (entry count is irrelevant).
// Insert heavy h (weight 60): evicts k0 (total 45), then k1 (total 40);
// 40 + 60 == 100 is not > 100 -> stop. One heavy item displaces exactly two tiny ones.
TEST(LFUCacheTest, WeightNotEntryCountDrivesEviction)
{
    TestLFUCache<std::string, int> cache(100);
    const std::string keys[10] = {"k0", "k1", "k2", "k3", "k4", "k5", "k6", "k7", "k8", "k9"};
    for (int i = 0; i < 10; ++i) {
        cache.set(keys[i], i, 5);
    }

    cache.set("h", 100, 60);

    EXPECT_FALSE(cache.get("k0").has_value());
    EXPECT_FALSE(cache.get("k1").has_value());
    for (int i = 2; i < 10; ++i) {
        ASSERT_TRUE(cache.get(keys[i]).has_value()) << "expected key " << keys[i] << " to survive";
        EXPECT_EQ(cache.get(keys[i])->get(), i);
    }
    ASSERT_TRUE(cache.get("h").has_value());
    EXPECT_EQ(cache.get("h")->get(), 100);
}

// ignoreKey self-skip. capacity = 100. Weights a=20, b=20, c=20 -> total 60, all freq 1.
// set("a", 99, 70) takes the UPDATE branch: touch(a) -> a freq 2; total = 60 - 20 + 70
// = 110 > 100. evict(ignoreKey="a"): lowest bucket is freq 1, its LRU is b, so b goes.
// The key being grown must never evict itself.
TEST(LFUCacheTest, WeightUpdateToLargerWeightEvictsOthersAndKeyItselfSurvives)
{
    TestLFUCache<std::string, int> cache(100);
    cache.set("a", 1, 20);
    cache.set("b", 2, 20);
    cache.set("c", 3, 20);

    cache.set("a", 99, 70); // grows in place; must not evict itself

    ASSERT_TRUE(cache.get("a").has_value());
    EXPECT_EQ(cache.get("a")->get(), 99);
    EXPECT_FALSE(cache.get("b").has_value());
    ASSERT_TRUE(cache.get("c").has_value());
    EXPECT_EQ(cache.get("c")->get(), 3);
}

// ignoreKey self-skip while LOWEST frequency. capacity = 100, weights 10 each.
// After warming b and c to freq 3, buckets are {1: [a]}, {3: [c, b]}.
// set("a", 42, 90) -> touch(a) makes a freq 2, ALONE in the lowest bucket.
// total = 30 - 10 + 90 = 110 > 100. evict(ignoreKey="a"): the lowest bucket's LRU IS
// "a" and it is also begin(), so evict must advance to the freq-3 bucket and take b.
// The lowest-frequency key survives; a higher-frequency one does not.
TEST(LFUCacheTest, WeightUpdateSelfSkipSurvivesEvenWhenLowestFrequency)
{
    TestLFUCache<std::string, int> cache(100);
    cache.set("a", 1, 10);
    cache.set("b", 2, 10);
    cache.set("c", 3, 10);

    // Raise b and c to frequency 3 so "a" is alone in the lowest bucket after its touch.
    ASSERT_TRUE(cache.get("b").has_value());
    ASSERT_TRUE(cache.get("b").has_value());
    ASSERT_TRUE(cache.get("c").has_value());
    ASSERT_TRUE(cache.get("c").has_value());

    cache.set("a", 42, 90); // a is freq 2 here: lowest bucket, alone -> must skip itself

    ASSERT_TRUE(cache.get("a").has_value());
    EXPECT_EQ(cache.get("a")->get(), 42);
    EXPECT_FALSE(cache.get("b").has_value()); // higher frequency, but evicted instead of "a"
    ASSERT_TRUE(cache.get("c").has_value());
    EXPECT_EQ(cache.get("c")->get(), 3);
}

// capacity = 100. Weights a=60, b=30 -> total 90.
// set("a", 7, 20) shrinks a in place: total = 90 - 60 + 20 = 50 -> NO eviction.
// Then insert c (weight 50): 50 + 50 == 100 is not > 100 -> NO eviction either.
// Before the shrink, a 50-weight insert would have had to evict.
TEST(LFUCacheTest, WeightUpdateToSmallerWeightFreesSpaceForLaterInsert)
{
    TestLFUCache<std::string, int> cache(100);
    cache.set("a", 1, 60);
    cache.set("b", 2, 30);

    cache.set("a", 7, 20); // frees 40 units of weight
    cache.set("c", 3, 50); // now fits without evicting anything

    ASSERT_TRUE(cache.get("a").has_value());
    EXPECT_EQ(cache.get("a")->get(), 7);
    ASSERT_TRUE(cache.get("b").has_value()); // untouched by the insert -> nothing was evicted
    EXPECT_EQ(cache.get("b")->get(), 2);
    ASSERT_TRUE(cache.get("c").has_value());
    EXPECT_EQ(cache.get("c")->get(), 3);
}

// capacity = 100. Weights a=10, b=20, c=30 -> total 60, all freq 1, LRU order a, b, c.
// set("b", 5, 100): touch(b) -> b freq 2; total = 60 - 20 + 100 = 140 > 100.
// evict(ignoreKey="b") -> a (total 130); still > 100 -> evict -> c (total 100); stop.
// The updated key alone fills the cache.
TEST(LFUCacheTest, WeightUpdateToCapacitySizedWeightEvictsEverythingElse)
{
    TestLFUCache<std::string, int> cache(100);
    cache.set("a", 1, 10);
    cache.set("b", 2, 20);
    cache.set("c", 3, 30);

    cache.set("b", 5, 100); // b alone now fills the whole cache

    ASSERT_TRUE(cache.get("b").has_value());
    EXPECT_EQ(cache.get("b")->get(), 5);
    EXPECT_FALSE(cache.get("a").has_value());
    EXPECT_FALSE(cache.get("c").has_value());
}

// Regression: use-after-free on repeated get of the same key. capacity = 30, weights 10.
// Repeated get("a") walks a up through freq 2, 3, 4, ... each step creating a new bucket
// and erasing the emptied one, which is where the stale bucket iterator used to bite.
TEST(LFUCacheTest, WeightRepeatedGetOnSameKeyIsStableNoUseAfterFree)
{
    TestLFUCache<std::string, int> cache(30);
    cache.set("a", 5, 10);
    cache.set("b", 6, 10);
    cache.set("c", 7, 10);

    // Same key, many times in a row.
    for (int i = 0; i < 5; ++i) {
        ASSERT_TRUE(cache.get("a").has_value()) << "iteration " << i;
        EXPECT_EQ(cache.get("a")->get(), 5) << "iteration " << i;
    }

    // Interleaved with an insert that forces an eviction, then more repeated gets.
    cache.set("d", 8, 10);
    for (int i = 0; i < 3; ++i) {
        ASSERT_TRUE(cache.get("a").has_value()) << "post-eviction iteration " << i;
        EXPECT_EQ(cache.get("a")->get(), 5) << "post-eviction iteration " << i;
    }

    // Interleaved with an in-place update of that same key, then more repeated gets.
    cache.set("a", 50, 10);
    for (int i = 0; i < 3; ++i) {
        ASSERT_TRUE(cache.get("a").has_value()) << "post-update iteration " << i;
        EXPECT_EQ(cache.get("a")->get(), 50) << "post-update iteration " << i;
    }

    ASSERT_TRUE(cache.get("c").has_value());
    EXPECT_EQ(cache.get("c")->get(), 7);
    ASSERT_TRUE(cache.get("d").has_value());
    EXPECT_EQ(cache.get("d")->get(), 8);
    EXPECT_FALSE(cache.get("b").has_value());
}

// capacity = 50. Weights a=25, b=25 -> cache exactly full, both freq 1, a is LRU.
// Insert c (weight 25): evict a (total 25); 25 + 25 == 50 is not > 50 -> stop.
// The brand-new key must be fully installed: present AND readable with its value.
TEST(LFUCacheTest, WeightNewKeyIsRetrievableAfterEvictionFreesSpace)
{
    TestLFUCache<std::string, int> cache(50);
    cache.set("a", 1, 25);
    cache.set("b", 2, 25);

    cache.set("c", 3, 25);

    ASSERT_TRUE(cache.get("c").has_value());
    EXPECT_EQ(cache.get("c")->get(), 3);
    ASSERT_TRUE(cache.get("b").has_value());
    EXPECT_EQ(cache.get("b")->get(), 2);
    EXPECT_FALSE(cache.get("a").has_value());
}

// capacity = 50. Weights a=20, b=20 -> total 40. Both oversized sets hit the
// `size > capacity_` guard and are rejected outright: no touch, no delta, no eviction.
// Proof that nothing leaked into the running total: a later insert of weight 10
// (40 + 10 == 50) fits with no eviction at all.
TEST(LFUCacheTest, WeightOversizedSetIsRejectedAndLeavesTotalUnchanged)
{
    TestLFUCache<std::string, int> cache(50);
    cache.set("a", 1, 20);
    cache.set("b", 2, 20);

    cache.set("z", 3, 51);   // new key, too big -> rejected
    cache.set("a", 999, 60); // existing key, too big -> rejected before any mutation

    cache.set("c", 4, 10); // fits exactly iff the running total is still 40

    EXPECT_FALSE(cache.get("z").has_value());
    ASSERT_TRUE(cache.get("a").has_value());
    EXPECT_EQ(cache.get("a")->get(), 1); // value NOT updated by the rejected set
    ASSERT_TRUE(cache.get("b").has_value());
    EXPECT_EQ(cache.get("b")->get(), 2);
    ASSERT_TRUE(cache.get("c").has_value());
    EXPECT_EQ(cache.get("c")->get(), 4);
}

} // namespace test_support
