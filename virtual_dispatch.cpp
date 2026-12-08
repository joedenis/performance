// Measuring virtual dispatch: what costs more, cache misses or branch mispredictions?
//
// Each benchmark sums area() over N shapes (50/50 Circle/Rectangle) and varies one thing:
//
//                     types sorted (BTB predicts)   types random (BTB mispredicts)
//   contiguous        BM_ContigSorted               BM_ContigRandom
//   scattered heap    BM_HeapSorted                 BM_HeapRandom
//
//   BM_DODVectors: no virtual call at all (one vector per type) - the floor.
//
// N sweeps 64 -> 2M (x2 each step) so the working set grows past L1 (32 KiB), L2 (256 KiB) and L3 (6 MiB).
// Build: CMake target `virtual_dispatch` (-O3 -march=native). Plot: ./virtual_dispatch --benchmark_format=csv > results.csv && python3 plot_dispatch.py results.csv

#include <benchmark/benchmark.h>
#include <algorithm>
#include <memory>
#include <numbers>
#include <random>
#include <typeinfo>
#include <vector>

class Shape {
public:
    virtual ~Shape() = default;
    virtual double area() const = 0;
};

// `final` lets the compiler fully devirtualize calls on a concrete Rectangle&/Circle&
// (BM_DODVectors). Without it GCC still loads the vptr and compares it per object.
class Rectangle final : public Shape {
private:
    double width;
    double height;
public:
    Rectangle(double w, double h) : width(w), height(h) {}
    double area() const override { return width * height; }
};

class Circle final : public Shape {
private:
    double radius;
public:
    explicit Circle(double r) : radius(r) {}
    double area() const override { return radius * radius * std::numbers::pi; }
};

static void BM_HeapRandom(benchmark::State& state) {
    const std::size_t n = state.range(0);
    std::mt19937 rng(42);
    std::bernoulli_distribution dist(0.5);

    std::vector<std::unique_ptr<Shape>> shapes;
    shapes.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        if (dist(rng)) shapes.push_back(std::make_unique<Circle>(5.0));
        else           shapes.push_back(std::make_unique<Rectangle>(4.0, 5.0));
    }
    // Scatter: consecutive pointers now hit random heap addresses (defeats the prefetcher)
    std::shuffle(shapes.begin(), shapes.end(), rng);

    for (auto _ : state) {
        double total = 0.0;
        for (const auto& s : shapes) {
            total += s->area();  // vptr load (cache) + indirect call (BTB)
        }
        benchmark::DoNotOptimize(total);
    }
    state.SetItemsProcessed(state.iterations() * n);
}

static void BM_HeapSorted(benchmark::State& state) {
    const std::size_t n = state.range(0);
    std::mt19937 rng(42);
    std::bernoulli_distribution dist(0.5);

    std::vector<std::unique_ptr<Shape>> shapes;
    shapes.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        if (dist(rng)) shapes.push_back(std::make_unique<Circle>(5.0));
        else           shapes.push_back(std::make_unique<Rectangle>(4.0, 5.0));
    }
    // Memory stays scattered, but all Circles come first, then all Rectangles,
    // so the indirect-call target only changes once (BTB predicts almost perfectly)
    std::shuffle(shapes.begin(), shapes.end(), rng);
    std::partition(shapes.begin(), shapes.end(), [](const auto& s) {
        return typeid(*s) == typeid(Circle);
    });

    for (auto _ : state) {
        double total = 0.0;
        for (const auto& s : shapes) {
            total += s->area();
        }
        benchmark::DoNotOptimize(total);
    }
    state.SetItemsProcessed(state.iterations() * n);
}

static void BM_ContigRandom(benchmark::State& state) {
    const std::size_t n = state.range(0);
    std::mt19937 rng(42);
    std::bernoulli_distribution dist(0.5);

    std::vector<Circle> circles;
    std::vector<Rectangle> rects;
    std::vector<Shape*> ptrs;
    circles.reserve(n);
    rects.reserve(n);
    ptrs.reserve(n);

    // Objects packed in two arrays; pointers interleave them in random type order
    for (std::size_t i = 0; i < n; ++i) {
        if (dist(rng)) {
            circles.emplace_back(5.0);
            ptrs.push_back(&circles.back());
        } else {
            rects.emplace_back(4.0, 5.0);
            ptrs.push_back(&rects.back());
        }
    }

    for (auto _ : state) {
        double total = 0.0;
        for (const Shape* s : ptrs) {
            total += s->area();
        }
        benchmark::DoNotOptimize(total);
    }
    state.SetItemsProcessed(state.iterations() * n);
}

static void BM_ContigSorted(benchmark::State& state) {
    const std::size_t n = state.range(0);
    std::mt19937 rng(42);
    std::bernoulli_distribution dist(0.5);

    std::vector<Circle> circles;
    std::vector<Rectangle> rects;
    std::vector<Shape*> ptrs;
    circles.reserve(n);
    rects.reserve(n);
    ptrs.reserve(n);

    for (std::size_t i = 0; i < n; ++i) {
        if (dist(rng)) circles.emplace_back(5.0);
        else           rects.emplace_back(4.0, 5.0);
    }
    // All Circles, then all Rectangles: sequential memory AND predictable types
    for (auto& c : circles) ptrs.push_back(&c);
    for (auto& r : rects)   ptrs.push_back(&r);

    for (auto _ : state) {
        double total = 0.0;
        for (const Shape* s : ptrs) {
            total += s->area();
        }
        benchmark::DoNotOptimize(total);
    }
    state.SetItemsProcessed(state.iterations() * n);
}

static void BM_DODVectors(benchmark::State& state) {
    const std::size_t n = state.range(0);
    std::mt19937 rng(42);
    std::bernoulli_distribution dist(0.5);

    std::vector<Circle> circles;
    std::vector<Rectangle> rects;
    circles.reserve(n);
    rects.reserve(n);

    for (std::size_t i = 0; i < n; ++i) {
        if (dist(rng)) circles.emplace_back(5.0);
        else           rects.emplace_back(4.0, 5.0);
    }

    for (auto _ : state) {
        double total = 0.0;
        // Direct (inlined, vectorised) calls - no vptr, no indirect branch
        for (const auto& c : circles) total += c.area();
        for (const auto& r : rects)   total += r.area();
        benchmark::DoNotOptimize(total);
    }
    state.SetItemsProcessed(state.iterations() * n);
}

BENCHMARK(BM_HeapRandom)->RangeMultiplier(2)->Range(64, 1 << 21);
BENCHMARK(BM_HeapSorted)->RangeMultiplier(2)->Range(64, 1 << 21);
BENCHMARK(BM_ContigRandom)->RangeMultiplier(2)->Range(64, 1 << 21);
BENCHMARK(BM_ContigSorted)->RangeMultiplier(2)->Range(64, 1 << 21);
BENCHMARK(BM_DODVectors)->RangeMultiplier(2)->Range(64, 1 << 21);

BENCHMARK_MAIN();